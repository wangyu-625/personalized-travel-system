# 成员 B · 索引与存储（数据层 + 四类算法）

> 版本 v2.0（2026-12-31），取代《分工与提交计划.md》。三份清单中的第 2 份。
> 同目录另两份：`A-图与路径.md`、`C-界面与集成.md`（含"数据前置"）。
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/index-store`。总工时约 **68 h**。
> 你的特点：**不写界面，但写"所有数据库 + 所有查找/排序/压缩"**；A 和 C 都大量消费你的接口，**你的交付日期比他们早 1–2 天**。

---

## 0. 通用规则（三份清单一致）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/index-store` 提交；**永不直接 push 到 main** |
| commit | 一个任务一条 commit，格式 `type(scope): 说明`，如 `feat(index): 拉链哈希表与动态扩容` |
| push | **每天收工前必须 push 一次自己的分支** |
| PR | 每周门禁：**D1 契约冻结**、**D5 → v0.1**、**D12 → v0.2**、**D18 → v1.0**；每次 PR 由另一人 review |
| 提交前 | `cmake --build` 必过；自己的测试必过；不提交 `build/`、`*.db` 临时副本 |
| 红线 | 禁止 SQL `LIKE '%kw%'` 做检索；禁止 `std::unordered_map / std::map / std::sort` 代替自研哈希与堆；`zlib` 只能用于对比不能用于业务；Huffman 输出是二进制，**不能当 TEXT 存** |

---

## 1. 角色定位与职责边界

**你负责"数据怎么进、怎么查、怎么排、怎么压"。** 三个关键词：**唯一真相源（SQLite）**、**启动重建的内存索引**、**增量维护**。

**你独占的文件**：

```
data/schema.sql                                  data/seed/README.md
src/data_import/import_to_sqlite.c               src/core/graph_io.c
include/index.h        include/topk.h            include/compress.h
src/core/index.c       src/core/topk.c           src/core/text_search.c   src/core/compress.c
src/app/dbmanager.cpp  src/app/dbmanager.h
tests/test_index.c     tests/test_topk.c         tests/test_compress.c
tests/bench_index.c    tools/check_scale.py
```

**你会消费别人的东西**：A 的 `types.h`（`Graph` 结构）、`heap.h`（Top-K 用 A 的手写堆）；用户交付的 `data/raw/*.json` 与 `data/seed/*.json`。

**绝对不能做的两件事**：
1. 在 `src/core/*`（算法层）里 `#include <sqlite3.h>` 或 `QString`——**算法层只认 C 数组**，SQL 只在 `import_to_sqlite.c`、`graph_io.c`、`dbmanager.cpp` 三个文件里出现；
2. 改 `types.h`（A 的文件）。需要加字段就提 PR 让 A 改。

---

## 2. 对外接口契约（D1 冻结）

### 2.1 数据库表（`data/schema.sql`）

```sql
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS sites (
  id INTEGER PRIMARY KEY, name TEXT NOT NULL, type TEXT NOT NULL,      -- scenic / campus
  region TEXT, heat REAL DEFAULT 0, rating REAL DEFAULT 0, tags TEXT, x REAL, y REAL
);
CREATE TABLE IF NOT EXISTS vertices (
  id INTEGER PRIMARY KEY, site_id INTEGER NOT NULL,
  name TEXT NOT NULL DEFAULT '', vtype INTEGER NOT NULL,                -- 0 路口 1 建筑 2 设施 3 出入口
  category TEXT DEFAULT '', x REAL NOT NULL, y REAL NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_vertices_site ON vertices(site_id);
CREATE INDEX IF NOT EXISTS idx_vertices_cat  ON vertices(site_id, category);

CREATE TABLE IF NOT EXISTS edges (
  id INTEGER PRIMARY KEY, site_id INTEGER NOT NULL,
  from_v INTEGER NOT NULL, to_v INTEGER NOT NULL,
  length REAL NOT NULL, ideal_speed REAL NOT NULL,
  modes INTEGER NOT NULL, road_type INTEGER DEFAULT 0,
  UNIQUE(site_id, from_v, to_v)
);
CREATE INDEX IF NOT EXISTS idx_edges_site ON edges(site_id);

CREATE TABLE IF NOT EXISTS users (
  id INTEGER PRIMARY KEY, username TEXT UNIQUE NOT NULL,
  password_hash TEXT NOT NULL, salt TEXT NOT NULL, interests TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS diaries (
  id INTEGER PRIMARY KEY, author_id INTEGER NOT NULL, title TEXT NOT NULL,
  site_id INTEGER, tags TEXT DEFAULT '', content TEXT NOT NULL,
  media_json TEXT DEFAULT '[]', views INTEGER DEFAULT 0,
  rating_sum REAL DEFAULT 0, rating_cnt INTEGER DEFAULT 0,
  created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS diary_ratings (
  diary_id INTEGER NOT NULL, user_id INTEGER NOT NULL,
  score INTEGER NOT NULL, PRIMARY KEY(diary_id, user_id)
);
```

### 2.2 算法层头文件（纯 C，不含 SQLite/Qt 类型）

```c
/* ============ include/index.h ============ */
typedef struct HashMap HashMap;
HashMap *ht_create(int bucket_cap);                 /* 初始桶数，负载因子 0.75 扩容 */
int      ht_put(HashMap *m, const char *key, int value);   /* 允许同名多值 */
int      ht_get(const HashMap *m, const char *key, int *out, int max); /* 返回命中条数 */
int      ht_remove(HashMap *m, const char *key, int value);
int      ht_count(const HashMap *m);
void     ht_free(HashMap *m);

typedef struct InvertedIndex InvertedIndex;
InvertedIndex *ii_create(void);
int  ii_add_doc(InvertedIndex *idx, int docid, const char *text);   /* 正文：中文 bigram 切词 */
int  ii_add_term(InvertedIndex *idx, int docid, const char *term);  /* 单条附加词（标签/类别） */
int  ii_remove_doc(InvertedIndex *idx, int docid);
/* op_and=1 求交，0 求并；按相关性降序写回 out_ids，最多 k 条；返回条数 */
int  ii_query(const InvertedIndex *idx, const char *const *terms, int n_terms,
              int op_and, int k, int *out_ids, double *out_score);
void ii_free(InvertedIndex *idx);

/* ============ include/topk.h ============ */
typedef struct { int id; double score; } RankItem;
/* 不全排序，O(n log k)：返回实际条数（<=k），结果按 score 降序写入 out */
int topk_select(const double *score, const int *ids, int n, int k, RankItem *out);
/* 增量：堆未满则插入，满了且 score>堆顶才替换堆顶；O(log k) */
int topk_update(RankItem *heap, int k, int *filled, int id, double score);

/* ============ include/compress.h ============ */
/* 返回 0 表示成功；out 由函数分配，调用方 free */
int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
```

```c
/* ============ src/core/graph_io.h（B 提供，A 与 C 消费） ============ */
#include <sqlite3.h>
#include "types.h"
/* 从 SQLite 加载一个 site 为前向星图；成功返回 0，并把 *out 指向新分配的 Graph */
int graph_load_from_db(sqlite3 *db, int site_id, Graph **out);
```

**单位与约定**：`length` 米、`ideal_speed` 米每秒、`modes` 位掩码（bit0 步行 / bit1 自行车 / bit2 电瓶车）；顶点 `id` 是稀疏 id，**加载器内部必须建 `id→idx` 映射**，交给 A 的图里只有 `0..n-1` 的局部下标。

---

## 3. 任务总览（12 项 / 68 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| B0 | 建表 SQL | `data/schema.sql` | 4h | D1 | — |
| B1 | cJSON 批量导入 + 校验 | `src/data_import/import_to_sqlite.c` | 7h | D2 | B0 |
| B2 | SQLite → 前向星加载器 | `src/core/graph_io.c`、`graph_io.h` | 5h | D3 | B0、A0 |
| B3 | 拉链哈希表 + 动态扩容 | `index.h`、`index.c` | 6h | D4 | — |
| B4 | 倒排索引 + 多词交并 | `index.c` | 7h | D5 | B3 |
| B5 | 全文检索相关性排序 | `text_search.c` | 6h | D6 | B4 |
| B6 | Top-K 部分排序 + 增量更新 | `topk.h`、`topk.c` | 5h | D7 | A1 |
| B7 | Huffman 压缩/解压 | `compress.h`、`compress.c` | 8h | D9 | — |
| B8 | 日记压缩存储 + 索引增量维护 | `dbmanager.h/.cpp`、`index.c` | 6h | D11 | B3、B4、B7 |
| B9 | 索引/压缩基准对比 | `tests/bench_index.c` | 6h | D12 | B6、B7 |
| B10 | 规模校验脚本 | `tools/check_scale.py` | 3h | D13 | 用户数据 |
| B11 | 模块设计说明 | `document/模块设计-B.md` | 5h | D14 | B9 |

> 缓冲日：D8、D10。**B2 是三人并行的咽喉**：D3 前必须能加载真实 site，否则 A 与 C 只能用假图。
> **你交付接口的先后顺序就是 D3 → D7 → D9 → D11，每一次都要在群里通知**。

---

## 4. 逐任务说明

### B0 · 建表 SQL（D1，4h）
- 产出 `data/schema.sql`（上面 2.1 全文）+ `data/schema.md` 一页数据字典（字段含义 / 单位 / 取值范围）。
- 自测：`sqlite3 test.db < data/schema.sql` 通过；`PRAGMA table_info(vertices);` 与文档一致。
- **commit**：`feat(db): 数据表 DDL 与索引`
- **当天动作**：push + 与 A 的 `types.h` 一起 review，**D1 双方都合入 main 才算契约冻结**。

### B1 · cJSON 批量导入（D2，7h）
**目标**：`import_to_sqlite.exe data/raw/site_007.json` 一键入库，重复跑结果一致。
- 用 `cJSON_Parse` 读文件；`cJSON_GetObjectItem*` 逐字段取值（数值用 `valueint`/`valuedouble`，字符串 `valuestring`）；
- **整个文件包在 `BEGIN; ... COMMIT;` 一个事务里**，语句 `sqlite3_prepare_v2` 一次后 `bind → step → reset` 复用；
- `INSERT OR REPLACE` + 导入前 `DELETE FROM edges WHERE site_id=?; DELETE FROM vertices WHERE site_id=?` 保证幂等；
- **三道校验**（写清楚错误行号，跳过坏行不崩）：① 边端点必须在同一 site 的顶点表中；② `length>0 && ideal_speed>0 && modes!=0`；③ `UNIQUE(site_id,from_v,to_v)` 冲突时覆盖而非报错；
- 退出码：全部成功 0，有跳过行返回 1（脚本可判断）。

**测试**（`tests/test_import.sh`）：导 `site_007.json` → `SELECT count(*)` 与源文件条数一致；连导两次行数不变。
**commit**：`feat(import): cJSON 解析与事务批量导入`

### B2 · 表 → 前向星加载器（D3，5h）
**目标**：`graph_load_from_db(db, site_id, &g)` 把表变成 A 的 `Graph`（**A0 交付的 `types.h` 就是输入约束**）。
- 步骤：① `SELECT count(*)` 两表得 `n / m`，`graph_create(site_id, n, m+8)`；② 顺序读 `vertices ORDER BY id`，填 `vx/vy/vtype`，同时用**开放寻址或拉链哈希**建 `id → 0..n-1` 映射（稀疏 id 不能直接当数组下标）；③ 逐条读 `edges`，`graph_add_edge(g, u, v, length, ideal_speed, modes, eid)`，`eid` 存原始边 id；
- 返回前校验 `m` 与实际边数一致；`site_id` 不存在返回负值；
- 复杂度 O(V+E)，**不要为每条边再查一次顶点表**（先建映射再流式读边）。

**验收**：导 `site_000.json` 后加载，`g->n / g->m` 与 `SELECT count(*)` 一致；抽查 3 条边的 `to` 与原始 `to_v` 对应正确；重复调用无泄漏（ASan）。
**commit**：`feat(graph): 从 SQLite 加载为前向星图`
**完成后动作**：写一个 `tests/demo_load.c` 打印顶点数/边数，D3 收工前通知 A 与 C。

### B3 · 拉链哈希表（D4，6h）
- 结构：`HashMap{ Node **buckets; int cap, size; }`，`Node{ char *key; int value; Node *next; }`；**冲突用桶内单链表，允许同名多值**（重名日记、同名景点都要支持）；
- 哈希：`djb2` 或 `BKDR` 这类手写整数字符串哈希，**不要用 `std::hash`**；坏哈希时退化为 O(n) 也是要讲的风险点；
- 扩容：`size / cap > 0.75` 时 `cap *= 2` 并 rehash 所有节点；删除时释放 key；
- `ht_get` 返回命中条数，调用方传入 `max` 防越界。

**验收**：1 万随机字符串插入/查询/删除与朴素数组对照完全一致；扩容前后 `ht_get` 结果不变；ASan 无泄漏；测出负载因子 1.0 与 0.75 的查询耗时差异（写进报告）。
**commit**：`feat(index): 拉链哈希表与动态扩容`

### B4 · 倒排索引（D5，7h）
- **中文 bigram**：对 UTF-8 中文句子按相邻两字切分（"旅游攻略" → 旅游/游攻/攻略），英文按单词切并转小写；切词函数 `tokenize()` 与 `ii_add_doc` 复用；
- 倒排项：`term → Posting{docid, tf, next}`；**posting 用数组块或链表均可，但要在文档里说明**；
- `ii_query`：先取各词 posting，`op_and=1` 求交，`op_and=0` 求并（用临时 `int[]` 做累加计数，不要每轮排序）；
- **`ii_remove_doc` 必须实现**（日记删除/修改要用），删除后空 term 可保留（清空 bucket 更保险）。

**验收**：3 篇手工文本，`ii_query({"食堂"}, 1)` 命中正确；`{"食堂","超市"}` AND 与 OR 结果正确；删掉一篇后不再命中；查询时间不随文档数线性增长（打印 100 篇 vs 1000 篇的耗时）。
**commit**：`feat(index): 倒排索引与多关键字交并查询`

### B5 · 全文检索相关性排序（D6，6h）
- `text_search.c` 基于 B4：`score(d, q) = Σ_{t∈q} tf(t,d) * idf(t)`，`idf = log(N / df(t) + 1)`；需要记录每个文档的长度或做长度归一化（TF-IDF 或 BM25 任选，**选哪个在文档里说明理由**）；
- `ii_query` 排序用结果数组上的小规模排序（`qsort` 在这里是"结果相关性排序"，**可以**用标准库；但 Top-K 那部分必须用自写堆——报告里要讲清两者的区别，别被抓住"用了 qsort"）。
- **验收**：10 篇日记搜同一词，排序符合直觉；同一查询两次结果稳定（分数相同时按 docid 升序）；打印 top-5 分数。
**commit**：`feat(search): TF-IDF 全文检索排序`

### B6 · Top-K 部分排序（D7，5h）
- 用 **A 的 `heap.h`**（`heap_create/push/pop/replace_root`）：维护容量 k 的**最小堆**，遍历一遍 `score[]`：未满就 push，满了且 `score > heap[0].key` 才 `replace_root`；最后 `pop` 出来反序即降序；
- 复杂度 O(n log k)，**不允许调用 `qsort` 先全排**（这就是题目"不经过完全排序排出 Top-10"的考点）；
- `topk_update` 是"数据动态变化"的接口：新数据进来 O(log k) 增量维护，**不要重算全表**。

**验收**：1 万条随机分数取 k=10，与 `qsort` 全排后前 10 名**完全一致**；测 n=1e4/1e5/1e6 下 Top-K 与全排序耗时比（存 CSV 给报告）；连续 `topk_update` 500 次后结果仍正确。
**commit**：`feat(topk): 最小堆 Top-K 与增量更新`
**完成后动作**：通知 C「Top-K 可用」，C4 推荐页 D8 接入你。

### B7 · Huffman 无损压缩（D9，8h）
- `huff_encode`：① 统计 256 字节频次；② 用自写最小堆建 Huffman 树；③ 生成 `code[256]` 码表；④ 位流打包（**边生成边 `malloc` 扩容，不足就翻倍**）；
- 文件格式：`magic(4B) + 原始长度(8B) + 码表(256×2B) + 位流`，并做**字节对齐填充**——不写长度就解不出来，这是常见坑；
- `huff_decode`：读头 → 重建树 → 逐位走到叶子 → 输出原始长度的字节；
- **自测**：随机二进制、纯英文、中文 UTF-8 三类各 3 个样本，压缩再解压**逐字节相等**；打印压缩率。

**验收**：全部样本往返一致；纯中文文本压缩率优于不压缩（< 1.0），循环文本压缩率明显 < 1；单字节输入不崩。
**commit**：`feat(compress): Huffman 无损压缩与校验`

### B8 · 日记压缩存储 + 索引增量维护（D11，6h）
**这是"双写一致"的落地点，写库永远先于改内存。**
- `dbmanager` 提供：`diary_create(...)`、`diary_update(...)`、`diary_delete(id)`、`diary_open(id, char **content)`、`diary_add_view(id)`、`diary_rate(id, user_id, score)`；
- `diary_create` 顺序：**① `huff_encode(content)` → 写 `data/diary/comp/<id>.huff`；② `BEGIN` 插 `diaries` 拿 `rowid`；③ `COMMIT` 成功后；④ 才 `ht_put(title)`、`ii_add_doc(id, content)`**；
- `diary_open`：读 `content` 或从 `.huff` 解压（二选一存，别两处不同步；建议库里存正文原文、压缩文件只做"归档/提交压缩率"用途，或反过来——**在文档里明确选哪种并说明原因**）；
- `diary_delete`：删库成功 → `ht_remove` / `ii_remove_doc` → 删压缩文件；
- 浏览计数 `update diaries set views=views+1`，评分：先 `diary_ratings` 去重（同用户重复评分覆盖），再重算 `rating_sum/rating_cnt`——**都在一个事务里**。

**验收**：新建日记后 ① 标题精确查命中 ② 全文检索命中 ③ 重启程序仍能查到；删除后两处索引都查不到；`views` 加 1 后热度分变化。
**commit**：`feat(diary): 日记压缩存储与索引增量维护`

### B9 · 索引/压缩基准对比（D12，6h）
| 实验 | 对比 | 指标 |
|---|---|---|
| 查找 | 哈希 vs 线性扫描 | 1e4/1e5/1e6 条下单次查询耗时 |
| 检索 | 倒排+TF-IDF vs `LIKE '%kw%'` | 100/1000/5000 篇下查询耗时与结果一致性 |
| 排序 | 堆 Top-K vs `qsort` 全排序 vs 选择前 K | 耗时、比较次数 |
| 压缩 | 自研 Huffman vs `zlib`（仅对比） | 压缩率、压缩/解压耗时 |

**验收**：`tests/bench_index.c` 输出 `tests/out/bench_index.csv`（有表头、可复现）；报告能贴表。
**commit**：`test(bench): 索引/压缩对比实验输出 CSV`

### B10 · 规模校验脚本（D13，3h）
`tools/check_scale.py`（Python 只作校验工具，不算核心代码）：读 `data/raw/*.json` 统计并断言 —— 景区/校园 ≥200、每个 site 顶点 ≥20、设施 ≥10 类且 ≥50 个、边 ≥200、系统用户 ≥10；不达标打印哪个文件差多少，退出码非 0。
**验收**：故意删掉一个 site 的边，脚本必须报错。
**commit**：`chore(data): 规模校验脚本与测试用户说明`

### B11 · 模块设计说明（D13–D14，5h）
`document/模块设计-B.md`：哈希表/倒排/堆/Top-K/Huffman 的数据结构设计、复杂度、冲突与扩容策略、为什么不全排序、为什么不用 `LIKE`、为什么自研压缩；附 B9 的表格。
**commit**：`docs(design): 索引与存储模块设计说明`

---

## 5. 每日节奏与交付节点

```
每天 09:30 站会：昨天 push、今天提交哪条、卡在哪
每天收工：cmake --build → commit → push（feature/index-store）
D1  B0 完成 → push → 与 A 的 types.h 一起 PR 合 main（契约冻结）
D3  B2 加载器可跑 → 通知 A/C（咽喉节点，务必当天）
D7  B6 Top-K 可跑 → 通知 C
D9  B7 压缩可跑 → 通知 C 日记页可接
D11 B8 日记存取 + 索引增量可跑 → 通知 C
D12 PR（v0.2）；D18 与全组打 v1.0
```

**必须主动通知别人的时点**：D1（DDL 冻结）、D3（加载器可用）、D7（Top-K 可用）、D11（日记存储可用）。

---

## 6. 答辩你必须能讲清的 6 件事

1. 哈希表为什么拉链而不用开放寻址？负载因子 0.75 扩容怎么算摊销 O(1)？冲突最坏 O(n) 时怎么兜底。
2. 倒排索引长什么样（term → posting list），为什么中文要 bigram，`ii_query` 的交并怎么做。
3. 为什么 Top-K 用最小堆是 O(n log k) 而不是 O(n log n)；**数据动态变化时为什么只更新堆顶**；堆里 10 个元素的空间复杂度。
4. 为什么日记标题**精确查询**不用 `SELECT ... WHERE title=?` 一遍遍扫（虽然 SQLite 也能建索引，但题目要的是自研结构，说清"数据库索引也是 B 树，但我们用哈希做到均摊 O(1)"）。
5. Huffman 为什么无损？码表与位流怎么存？为什么不用 `TEXT` 列存压缩结果。
6. 索引与数据库的**双写顺序**为什么必须先库后内存？讲清"先改内存再写库"会产生什么脏数据。

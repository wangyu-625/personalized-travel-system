# 成员 B · 哈希 · 倒排 · 文本搜索 · Top-K · 自写排序

> 版本 **v7.0**（2026-12-31，**最终期限 1 月 6 日**）。三人分工清单 · 成员 B 的任务书。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`A-图-最短路-分层图.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：**D1 = 1 月 1 日，D6 = 1 月 6 日（最终交付）**。分支：`feature/algo-index`。
> **工时**：净算法 **31 h**（哈希 7 + 倒排 8 + KMP/BM 6 + Top-K 6 + 自写排序 4）+ 对拍 4 h + 基线 2 h + 设计 4 h = **41 h**；另加导入工具 4 h + 规模校验 1 h + 帮校 2 篇文档 2 h = **48 h**。
> **B 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**（另接的导入工具是纯 C + cJSON）。SQLite 建表/CRUD、Qt 界面、文档初稿、打包都由 C 用 AI 产出，B **不写一行 Qt**。
> **v7.0 变化（6 天工期）**：① **K2 自写排序（`sort.c`，4 h）从 C 转给 B**——排序就是"查询结果排序"，与索引/检索一条线；② **砍掉 B5 TSP 分支限界（6 h）**——6 天工期首批砍掉项，改由 A 的 `tsp_approx.c`（最近邻+2-opt）承担 K9，报告把精确解写成"改进方向 + 复杂度/状态数分析"；③ 新增 **B9 导入工具**（原 C 的 S3，4 h，纯 C + cJSON）、**B10 `check_scale.py`**（原 C 的 T4，1 h）、**B11 帮 C 校 2 篇文档**；④ 完成日按 D1–D6 重排，B 在 D4 前是三人中最紧的（B2→B3→B5→B4 连续）。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-index` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(index): 拉链哈希表与动态扩容` |
| push | **每天 21:00 前 push 一次自己的分支** |
| PR | 门禁：D1 契约冻结、D5 → v0.2、D6 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::unordered_map / std::map / std::set / std::sort`、`qsort`（业务路径）、**`strstr` / `memmem`（K5 必须自己写 KMP/BM）**；**不能用 SQL `LIKE '%kw%'` 做检索**；这些模块必须自己敲，AI 只能帮查错 |

---

## 1. B 的职责与文件

**B 负责 K3 / K4 / K5 / K1 / K2（对照 `01-核心算法清单.md` 的编号）**：
- **S3 + K3** 拉链哈希表 → 景点名 / 日记名**精确查找**（均摊 O(1)，重名多值、动态增删）；
- **S4 + K4** 倒排索引 → 中文 bigram 切词、posting 增删、**多关键字交并**、**结果内继续查询**；
- **K5** 文本搜索 → 手写 **KMP 或 BM** 模式匹配，倒排缩候选 + 匹配确认 + 按命中排序（全文检索）；
- **K1** Top-K 部分排序（最小堆）与**动态增量更新**；
- **K2** 自写排序（堆排序 + 快排，多关键字比较器）→ 推荐/查询/场所/列表的结果排序。

**独占文件**：

```
include/index.h       include/text_search.h   include/topk.h    include/sort.h
src/core/index.c      src/core/text_search.c  src/core/topk.c   src/core/sort.c
src/data_import/import_to_sqlite.c
tests/test_hash.c     tests/test_index.c      tests/test_topk.c tests/test_sort.c
tools/check_scale.py
document/模块设计-B.md
```

**不在 B 名下、但 B 会用到**：
- A 的 `include/heap.h`（D2）：**K1 的 Top-K 必须用 A 的手写堆**，不要自己再写一个；`sort.c` 的堆排序也按同一份堆序定义（可复用 A 的实现或按同一规则自写，说明即可）；
- A 的 `include/types.h`（D1）若 import 工具要用到常量定义；
- **`tsp_exact.c` 已砍**：B 不再有分支限界任务，`D1` 也**不要**落 `tsp_exact.h`；
- C 的 `include/tsp.h` 的 `build_distance_matrix`（D4）——B 的对比表会用到它的输出，但**不是 B 的依赖**；
- B 的 `sort.h` 被 C 的 `nearby.c`（D5）与 C 的界面（D4 推荐页）使用，**D4 必须交**。

**谁在等 B**：
- **C 的 `nearby.c`（D5）等 B 的 `sort.h`（`SORT_DIST_ASC`，D4）与 `index.h` 的类别候选（D3）**；
- **C 的推荐页（D4）等 B 的 `topk.h`（D5 交，D4 先给 stub 签名）与 `sort.h`（D4）**；
- **C 的日记页（D5–D6）等 B 的 `text_search.h`（D4）与 `index.h`（D2）**；
- **C 的导入/数据（D2）等 B 的 `import_to_sqlite`（D2 完成并跑完 200 site）**。

---

## 2. 接口契约（D1 冻结）

```c
/* ============ include/index.h ============ */
#ifndef INDEX_H
#define INDEX_H

/* ---- S3 拉链哈希表：精确查找，允许同名多值 ---- */
typedef struct HashMap HashMap;
HashMap *ht_create(int bucket_cap);                              /* 建议初值 1024，负载因子 0.75 扩容 */
int  ht_put(HashMap *m, const char *key, int value);             /* 1=新增 0=已存在(追加) <0=失败 */
int  ht_get(const HashMap *m, const char *key, int *out, int max);/* 返回命中条数 */
int  ht_remove(HashMap *m, const char *key, int value);
int  ht_count(const HashMap *m);
void ht_free(HashMap *m);

/* ---- S4 倒排索引：term -> posting(docid, tf)；同时保存正文供 K5 复核 ---- */
typedef struct InvertedIndex InvertedIndex;
InvertedIndex *ii_create(void);

/* 中文按相邻两字切 bigram，英文按单词小写切分；out 由调用方逐项 free */
int  ii_tokenize(const char *text, char ***out_terms, int *out_n);

int  ii_add_doc(InvertedIndex *ii, int docid, const char *text); /* 建索引并保存正文副本 */
int  ii_add_term(InvertedIndex *ii, int docid, const char *term);/* 标签/类别/目的地等单条词 */
int  ii_remove_doc(InvertedIndex *ii, int docid);
const char *ii_doc_text(const InvertedIndex *ii, int docid);      /* 供 ts_query 用；不存在返回 NULL */
int  ii_doc_count(const InvertedIndex *ii);
int  ii_term_count(const InvertedIndex *ii);

/* 多关键字取候选：op_and=1 求交、0 求并；只做集合运算，不打分、不排序。
   out_ids 由调用方按 max 分配，返回候选条数（未排序） */
int  ii_candidates(const InvertedIndex *ii, const char *const *terms, int n_terms,
                   int op_and, int *out_ids, int max);
void ii_free(InvertedIndex *ii);
#endif
```

```c
/* ============ include/text_search.h ============ */
/* 手写单模式匹配（不得用 strstr/memmem）：返回命中次数；命中位置写入 out_pos（最多 max 个） */
int kmp_find(const char *text, const char *pat, int *out_pos, int max);
int bm_find (const char *text, const char *pat, int *out_pos, int max);

/* 全文检索：ii_candidates 取候选 → 用 KMP/BM 在正文上确认并计命中数 → 按命中降序（同分 docid 升序）
   取前 k 条；out_ids/out_hits 长度由调用方按 k 分配；返回实际条数 */
int ts_query(const InvertedIndex *ii, const char *const *terms, int n_terms,
             int op_and, int *out_ids, int *out_hits, int k);

/* 在已有结果中继续查询：只保留 cur_ids 中也命中 term 的；out_ids 由调用方分配，返回条数 */
int ts_refine(const InvertedIndex *ii, const int *cur_ids, int cur_n,
              const char *term, int *out_ids);
```

```c
/* ============ include/topk.h ============ */
typedef struct { int id; double score; } RankItem;
/* K1：不全排序 O(n log k)；结果按 score 降序写入 out（<= k 条），返回实际条数 */
int topk_select(const double *score, const int *ids, int n, int k, RankItem *out);
/* K1 增量：heap 是容量 k 的最小堆（按 score 升序），*filled 记录已用条数；返回 1=堆发生了变化 */
int topk_update(RankItem *heap, int k, int *filled, int id, double score);
```

```c
/* ============ include/sort.h（v7.0：从 C 转给 B，K2） ============ */
#ifndef SORT_H
#define SORT_H

typedef enum {
    SORT_HEAT_DESC,     /* 热度（浏览量）降序 */
    SORT_RATING_DESC,   /* 评分降序 */
    SORT_DIST_ASC,      /* 路径距离升序（场所查询用） */
    SORT_SCORE_DESC,    /* 综合分/相关度降序（推荐、全文检索用） */
    SORT_NAME_ASC       /* 名称字典序升序 */
} SortKey;

typedef struct {
    int    id;
    double heat, rating, dist, score;
    const char *name;   /* 可为 NULL */
} SortItem;

/* 按 key 排序（手写堆排序）；同键按 id 升序保证稳定；n<=1 直接返回 */
void sort_items(SortItem *a, int n, SortKey key);
/* 纯整数升序（手写快排），供 rank/索引/候选集排序复用 */
void sort_ints_asc(int *a, int n);
#endif
```

**约定**：`ht_get(key,out,max)` 的 `max` 防越界；中文一律 **UTF-8**；正文以 `\0` 结尾；`ii_tokenize` 对空串返回 0 个词；`ts_query` 在 `k` 大于候选数时返回实际条数；`sort_items` 必须**同键按 id 升序**（golden 与界面演示都靠它可复现）。

---

## 3. 任务总览（11 项 / 48 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| B1 | S3 + K3 | 拉链哈希表 + 扩容 | `index.h`、`index.c`、`tests/test_hash.c` | 7h | **D2** | — |
| B2 | S4 + K4 | bigram 切词 + 倒排索引增删 + 多关键字候选 | `index.c`、`tests/test_index.c` | 8h | **D4** | B1 |
| B3 | K5 | 手写 KMP/BM + 全文检索 `ts_query` / `ts_refine` | `text_search.h`、`text_search.c` | 6h | **D4** | B2（可并行：先写匹配、再接倒排） |
| B4 | K1 | Top-K 部分排序 + 动态增量 | `topk.h`、`topk.c`、`tests/test_topk.c` | 6h | **D5** | A2（`heap.h`，D2） |
| B5 | K2 | 自写排序（堆排序 + 快排 + 多关键字比较器） | `sort.h`、`sort.c`、`tests/test_sort.c` | 4h | **D4** | — |
| B6 | — | 对拍与边界测试收尾 | `tests/*` | 4h | D5–D6 | B1–B5 |
| B7 | 对照组 | 暴力基线（`qsort` 全排序 + `strstr` 全文扫描） | `experiments/baseline/sort_scan.c` | 2h | D5 | B3、B4、B5 |
| B8 | — | 模块设计说明 | `document/模块设计-B.md` | 4h | **D6** | B6 |
| B9 | — | `import_to_sqlite`（原 C 的 S3，纯 C + cJSON） | `src/data_import/import_to_sqlite.c` | 4h | **D2** | A1（`types` 常量） |
| B10 | — | 规模校验脚本 + 一键跑测试（原 C 的 T4） | `tools/check_scale.py` | 1h | D5 | B9、C 的数据 |
| B11 | — | 帮 C 校 2 篇文档（功能需求 / 测试情况） | `document/` 对应章节 | 2h | D6 | — |

> **净算法 31 h**（B1–B5：7+8+6+6+4），加测试 4 h、基线 2 h、文档 4 h = **41 h**，再加 B9–B11 共 7 h = **48 h**。
> **没有缓冲日**：B 的 D2→D4 三天排得最满（哈希 → 导入工具 → 倒排 → KMP/BM → 排序），19:00 前清不掉就立刻在站会说。
> **四个硬交付点**：**B1（D2，C 要用哈希做名称精确查询）**、**B9（D2，导入 200 site）**、**B3 + B5（D4，检索页/推荐页/场所页要用）**、**B4（D5，推荐页 Top-10）**。

---

## 4. 逐任务说明

### B1 · 拉链哈希表（D1–D2，7h）— S3 / K3
- 结构：`HashMap{ Node **buckets; int cap, size; }`，`Node{ char *key; int value; Node *next; }`；**桶内单链表，允许同名多值**；
- 哈希：手写 `djb2`（`h = 5381; h = h*33 ^ c`）或 BKDR，**不用任何库的 hash**；
- 扩容：`size/cap > 0.75` 时 `cap *= 2` 并 rehash（先分配新桶再搬，不要就地改）；
- `ht_remove` 释放 key 与节点；`ht_free` 清理所有节点与桶；
- 同键多值用"追加到链表尾/头"都行，但 `ht_get` 的返回顺序要固定（便于对拍）。

**验收**：1 万随机字符串增/查/删与朴素数组对照一致；扩容前后 `ht_get` 结果不变；同名 3 个值全返回；ASan 无泄漏；打印 `cap` 与 `size` 记录扩容次数。
**commit**：`feat(index): 拉链哈希表与动态扩容`
**D2 动作**：push + 通知 C「哈希可用，可做名称精确查询」。

### B9 · 导入工具（D2，4h，原 C 的 S3）
- `src/data_import/import_to_sqlite.c`：用 cJSON 读 `data/raw/*.json`，按 `data/schema.sql` 的列插 `sites / vertices / edges / users / diaries`；
- 三道校验：边端点存在、`length > 0`、同表唯一键不重复（`INSERT OR REPLACE`）；错误行打印文件名+行号并跳过；
- 整个文件包在一个事务里（`BEGIN/COMMIT`），失败回滚；
- 数据生成脚本由 C 的 AI 线产出（`tools/gen_sites.py`），B 只负责"把 JSON 灌进 SQLite"。

**验收**：导 `site_000.json` 后 `SELECT count(*)` 与源一致；连导两次不重复；故意删掉一个边端点会被拦并打印。
**commit**：`feat(import): cJSON 批量导入与三道校验`
**D2 动作**：push + 通知 C「导入工具可用，200 site 已入库」。

### B2 · 切词 + 倒排索引（D3–D4，8h）— S4 / K4
- `ii_tokenize`：UTF-8 中文按相邻两字切 bigram（"旅游攻略" → 旅游/游攻/攻略），英文按空白与标点切词并转小写，标点丢弃；
- posting：`term → Posting{docid, tf, next}`；每个 term 记录 `df`；每篇文档记录长度 `doc_len[]`（给"改进"里的 TF-IDF 留口）；
- `ii_add_doc` 存正文副本（供 K5 复核），先 `ii_tokenize` 再逐词插入；`ii_add_term` 供标签/类别/目的地这种整词；
- **同一词在 doc 中多次出现只保留一个 posting 并累加 `tf`**；
- `ii_candidates`：取各词 posting，`op_and=1` 计数 == n_terms 才命中，`0` 计数 ≥ 1；**只做集合运算，不打分不排序**；
- `ii_remove_doc` 必须真删（遍历该 doc 的 term 或整体重建，方案写进设计说明）。

**验收**：3 篇手工文本 `ii_candidates({"食堂"},1)` 命中正确；AND / OR 正确；删一篇后不再命中；100 篇 vs 1000 篇候选耗时**不是线性增长**（打印两组）。
**commit**：`feat(index): 倒排索引与多关键字候选`
**D4 动作**：push + 通知 C「倒排可用，类别候选与检索页可接」。

### B3 · 手写 KMP/BM + 全文检索（D3–D4，6h）— K5
- **必须自己实现**至少一种（建议两种都写，报告里对比"最坏 O(n+m) vs 平均次线性"）：
  - `kmp_find`：求 `next[]`（或 `lps[]`）→ 主循环不回溯 → 返回所有命中位置；
  - `bm_find`：坏字符表（256 项）→ 从右向左比较 → 右移 `max(1, 坏字符位移)`；
- `ts_query`：`ii_candidates` 取候选 → 对每个候选 `ii_doc_text` → KMP/BM **再确认一次**（bigram 倒排可能"拼字误命中"）→ 命中次数累加 → 按命中降序、同分按 docid 升序，取前 k；
- `ts_refine`：在当前结果集上再做一次单关键词过滤；
- **不用 `strstr`/`memmem`**；**不引入 TF-IDF 作为核心**（命中次数即可，TF-IDF 放"改进意见"）。

**验收**：`kmp_find/bm_find` 与 `strstr`（仅测试里允许）在 1000 组随机串上命中位置完全一致；空模式、模式长于文本、单字符、全同字符（KMP 退化用例）不崩；对 50 篇中文日记搜"银杏大道"结果与"逐篇 strstr 全扫描"一致，且耗时对比打印。
**commit**：`feat(search): 手写 KMP/BM 与全文检索`
**D4 动作**：push + 通知 C「全文检索可用，可接检索页」。

### B5 · 自写排序（D3–D4，4h）— K2
- `sort_items` 用**手写堆排序**（先建堆再逐个取顶，最坏也是 O(n log n)），`sort_ints_asc` 用**手写快排**（三数取中 + 小区间插入排序），都不许调 `qsort`/`std::sort`；
- 比较器按 `key` 切换字段；**同键按 `id` 升序**，让结果可复现；
- `SORT_NAME_ASC` 用 `strcmp` 即可（字典序）；**多关键字策略**：界面层"先按评分、评分相同按热度"由调用方先设好字段再调一次即可（设计说明写清"为什么一次排序 + 比较器，而不是排两遍"）。

**验收**：随机 1 万条 `SortItem` 五种 key 与 `qsort` 对照一致；稳定性（同 key 按 id 升序）成立；n=0/1/2、全等 key、比较器全反序不崩；打印 1e5 耗时与 `qsort` 对照。
**commit**：`feat(sort): 手写堆排序/快排与多关键字排序策略`
**D4 动作**：push + 通知 C「`sort.h` 可用，推荐页与场所页可接」。

### B4 · Top-K（D4–D5，6h）— K1
- 用 A 的 `heap.h`（`heap_create/push/pop/replace_root`）：维护容量 `k` 的**最小堆**，遍历 `score[]`，满且 `score > 堆顶` 才 `replace_root`，最后 `pop` 反序输出；
- 复杂度 **O(n log k)**、空间 **O(k)**；**禁止**先全排再取前 k（p11 考点："不经过完全排序排出前 10"）；
- `topk_update` 给"数据动态变化"用（p11 原文）：堆未满就插入，满了只有 `score > heap[0]` 才替换，**不重算全表**；
- `k` 边界：`k > n` 返回 n 条；`k <= 0` 返回 0；分数相等按 id 小者优先。

**验收**：1 万随机分数取 k=10 与 `qsort` 全排前 10 **完全一致**；连续 `topk_update` 500 次后仍正确；打印 n=1e4/1e5 下 Top-K 与全排耗时对比。
**commit**：`feat(topk): 最小堆 Top-K 与增量更新`
**D5 动作**：push + 通知 C「Top-K 可用，推荐页可以接」。

### B6 · 对拍与边界（D5–D6，4h）
- 哈希 vs 朴素数组；倒排 + KMP vs 逐篇 `strstr`；Top-K vs `qsort`；排序 vs `qsort`；
- 边界：空串 / 纯标点 / 单字 / 超长文本（>64 KB）/ `remove` 后再 `add` 同 docid / 中文 UTF-8 被截断 / `k` 为 0、`k>n`。

**commit**：`test(index): 边界用例与暴力实现对拍`

### B7 · 暴力基线（D5，2h，放 `experiments/baseline/`）
- `sort_scan.c`：`qsort` 全排序取 Top-10、`strstr` 逐篇扫描找关键字——**只为 B3/B4/B5 当对照组**；目录独立、文件头写"仅对照，不进业务"。
**commit**：`test(baseline): qsort 全排序与 strstr 线性扫描对照实现`

### B8 · 模块设计说明（D6，4h）
`document/模块设计-B.md`：哈希表与倒排的结构图、冲突/扩容策略、bigram 为什么适合中文、AND/OR 的复杂度、**KMP 的 next 数组与 BM 的坏字符表怎么算**、堆排序/快排的思想与"一次排序+比较器"如何满足 p18 的"不同关键字不同排序策略"、为什么不倒排/不全表扫描；附 B6 的耗时数据。

**commit**：`docs(design): 索引与检索模块设计说明`

### B10 · 规模校验脚本（D5，1h，原 C 的 T4）
- `tools/check_scale.py`：连 `data/travel.db`，断言 `sites >= 200`、每 site `vertices >= 20`、设施类别 `>= 10` 且设施数 `>= 50`、`edges >= 200`、`users >= 10`、`diaries >= 50`；一条不满足就 `exit(1)`；
- 故意删一行数据必须能报错（自测）。

**commit**：`test(scale): 规模断言脚本`

### B11 · 帮 C 校 2 篇文档（D6，2h）
- 从 C 的 AI 初稿里接手 **功能需求与分析**、**测试情况** 两章：核对编号、把 B5/B9/B10 的结果写进去、删掉与实现不符的句子（例如"分支限界"必须写成"改进方向"、不能写成已实现）。

**commit**：`docs(report): 功能需求与测试情况章节`

---

## 5. 节奏与交付节点（D1–D6）

```
D1 开分支、写 B1（哈希）——不依赖任何人，别等；同时看 A 的 heap.h 签名
D2 上午 B1 完成 → push + 通知 C；下午 B9 导入工具完成 → 跑 200 site 入库 → push
D3 B2 倒排（切词 + posting + 多关键字）；晚上开始 B3 KMP / B5 排序
D4 B2 完成 → push；B3 KMP/BM + 全文检索完成 → push；B5 sort.c 完成 → push
D5 上午 B4 Top-K 完成 → push；下午 B6 对拍 + B7 基线 + B10 规模校验
D6 B8 模块设计定稿 + B11 校 2 篇文档 + 整理对比表（TSP 三方 / 检索 vs strstr）
每天 21:00 前：build → 跑测试 → commit → push（feature/algo-index）
```

---

## 6. 答辩 B 要能讲清的 5 件事

1. 为什么拉链法、为什么负载因子 0.75 扩容、摊销 O(1) 怎么算、最坏 O(n) 怎么兜底。
2. 倒排索引长什么样（`term → posting list`），中文为什么用 bigram，AND/OR 怎么求，删除文档后索引怎么保持干净。
3. **KMP 的 `next` 数组 / BM 的坏字符表**各自怎么构造、为什么 KMP 是 O(n+m)；为什么 bigram 候选还要用 KMP 再确认（误命中）。
4. Top-K 为什么用最小堆是 O(n log k) 而非 O(n log n)，数据动态变化时只换堆顶为什么对；自写堆排序/快排与 `qsort` 的差距怎么解释。
5. 为什么日记标题精确查询用哈希（p16「数量大、变化快」→ 均摊 O(1)）而不是扫表；为什么全文检索不能用 SQL `LIKE '%kw%'`（每次全表、无法排序）；以及为什么 TSP 精确解这版没做、理论上限是多少（2ⁿ·n 状态、下界怎么来）。

# 成员 B · 哈希 · 倒排 · 文本搜索 · Top-K · 分支限界

> 版本 **v6.0**（2026-12-31，按 PPT 原文重列核心算法）。三人分工清单 · 成员 B 的任务书。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`A-图-最短路-分层图.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-index`。
> **工时**：净算法 **33 h** + 对拍 4 h + 基线 2 h + 设计 4 h = **43 h**。
> **B 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**。SQLite 建表/导入/CRUD、界面、文档初稿、打包都由 C 用 AI 产出，B **不写一行 Qt、不碰 SQL**。
> **v6.0 变化**：① 删掉 TF-IDF 作为"核心"的定位——K5 只要求"文本搜索"，**必须自己手写 KMP 或 BM**（不用 `strstr`），相关性用命中次数/词频即可，TF-IDF 只写进"改进"；② `ii_query` 拆为 `index.c` 的 `ii_candidates`（取候选）与 `text_search.c` 的 `ts_query`（匹配 + 排序）；③ §7 的"交叉验收 + golden"移交 A，B 只保留配合项。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-index` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(index): 拉链哈希表与动态扩容` |
| push | **每天收工前 push 一次自己的分支** |
| PR | 门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::unordered_map / std::map / std::set / std::sort`、`qsort`（业务路径）、**`strstr` / `memmem`（K5 必须自己写 KMP/BM）**；**不能用 SQL `LIKE '%kw%'` 做检索**（C 若这么写，B 要指出）；这些模块必须自己敲，AI 只能帮查错 |

---

## 1. B 的职责与文件

**B 负责 K3 / K4 / K5 / K1 / K9 的精确解（对照 `01-核心算法清单.md` 的编号）**：
- **S3 + K3** 拉链哈希表 → 景点名 / 日记名**精确查找**（均摊 O(1)，重名多值、动态增删）；
- **S4 + K4** 倒排索引 → 中文 bigram 切词、posting 增删、**多关键字交并**、**结果内继续查询**；
- **K5** 文本搜索 → 手写 **KMP 或 BM** 模式匹配，倒排缩候选 + 匹配确认 + 按命中排序（全文检索）；
- **K1** Top-K 部分排序（最小堆）与**动态增量更新**；
- **K9 精确解** TSP 回溯 / 分支限界（n ≤ 8）。

**独占文件**：

```
include/index.h        include/text_search.h   include/topk.h     include/tsp_exact.h
src/core/index.c       src/core/text_search.c  src/core/topk.c    src/core/tsp_exact.c
tests/test_hash.c      tests/test_index.c      tests/test_topk.c  tests/test_tsp_exact.c
document/模块设计-B.md
```

**B 会用到别人给的东西**：
- A 的 `include/heap.h`（D2）：**K1 的 Top-K 必须用 A 的手写堆**，不要自己再写一个；K9 的分支限界若用优先队列也用同一个；
- C 的 `include/tsp.h` 的 `build_distance_matrix`（**D8 交付**）：**K9 只吃 `mat`，不建图、不碰 `Graph`**；
- C（AI 线）的 `CMakeLists.txt`（D1）与 `dbmanager`：C 负责"读库 → 调 B 的 `ht_put` / `ii_add_doc` 建索引"和"写库成功后再调 B 的增删"——**B 不碰 SQL**；
- B 的接口从 D3 起被 C 拿去接界面（D13 检索页），所以 `index.h`、`text_search.h`、`topk.h` 的签名**定了就别改**。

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
/* ============ include/tsp_exact.h ============ */
/* K9 精确解：n<=8 回溯/分支限界；mat 为 n×n 行主序（来自 C 的 build_distance_matrix）。
   order 输出长度 n（order[0]==0，回路按闭合算）；*out_len 最优长度；
   *out_nodes 扩展节点数（可为 NULL）。返回 0 成功、<0 失败（n>8 或参数非法） */
int tsp_branch_bound(const double *mat, int n, int *order, double *out_len, long *out_nodes);
```

**约定**：`ht_get(key,out,max)` 的 `max` 防越界；中文一律 **UTF-8**；正文以 `\0` 结尾；`ii_tokenize` 对空串返回 0 个词；`ts_query` 在 `k` 大于候选数时返回实际条数。

---

## 3. 任务总览（8 项 / 43 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| B1 | S3 + K3 | 拉链哈希表 + 扩容 | `index.h`、`index.c`、`tests/test_hash.c` | 7h | **D3** | — |
| B2 | S4 + K4 | bigram 切词 + 倒排索引增删 + 多关键字候选 | `index.c`、`tests/test_index.c` | 8h | **D5** | B1 |
| B3 | K5 | 手写 KMP/BM + 全文检索 `ts_query` / `ts_refine` | `text_search.h`、`text_search.c` | 6h | **D7** | B2 |
| B4 | K1 | Top-K 部分排序 + 动态增量 | `topk.h`、`topk.c`、`tests/test_topk.c` | 6h | **D8** | A2（`heap.h`） |
| B5 | K9（精确） | TSP 回溯 / 分支限界（n ≤ 8） | `tsp_exact.h`、`tsp_exact.c`、`tests/test_tsp_exact.c` | 6h | D11 | C3（`mat`，D8） |
| B6 | — | 对拍与边界测试收尾 | `tests/*` | 4h | D9 | B1–B4 |
| B7 | 对照组 | 暴力基线（`qsort` 全排序 + `strstr` 全文扫描） | `experiments/baseline/sort_scan.c` | 2h | D9 | B3、B4 |
| B8 | — | 模块设计说明 | `document/模块设计-B.md` | 4h | D13 | B6 |

> **净算法 33 h**（B1–B5：7+8+6+6+6），加测试 4 h、基线 2 h、文档 4 h = **43 h**。
> 缓冲日 D1–D2（B 正在写 B1）、D4、D6、D10、D12、D14。
> **B 开始得最早（D1 就能做 B1）**，因为哈希表不依赖任何人。
> 三个硬交付点：**B1（D3，C 要拿它做名称精确查询）**、**B3（D7，检索页要全文检索）**、**B4（D8，C 要拿它做推荐页 Top-10）**；**B5 从 D10 开工**（等 C 的矩阵 D8）。

---

## 4. 逐任务说明

### B1 · 拉链哈希表（D1–D3，7h）— S3 / K3
- 结构：`HashMap{ Node **buckets; int cap, size; }`，`Node{ char *key; int value; Node *next; }`；**桶内单链表，允许同名多值**；
- 哈希：手写 `djb2`（`h = 5381; h = h*33 ^ c`）或 BKDR，**不用任何库的 hash**；
- 扩容：`size/cap > 0.75` 时 `cap *= 2` 并 rehash（先分配新桶再搬，不要就地改）；
- `ht_remove` 释放 key 与节点；`ht_free` 清理所有节点与桶；
- 同键多值用"追加到链表尾/头"都行，但 `ht_get` 的返回顺序要固定（便于对拍）。

**验收**：1 万随机字符串增/查/删与朴素数组对照一致；扩容前后 `ht_get` 结果不变；同名 3 个值全返回；ASan 无泄漏；打印 `cap` 与 `size` 记录扩容次数。
**commit**：`feat(index): 拉链哈希表与动态扩容`
**D3 动作**：push + 通知 C「哈希可用，可做名称精确查询」。

### B2 · 切词 + 倒排索引（D4–D5，8h）— S4 / K4
- `ii_tokenize`：UTF-8 中文按相邻两字切 bigram（"旅游攻略" → 旅游/游攻/攻略），英文按空白与标点切词并转小写，标点丢弃；
- posting：`term → Posting{docid, tf, next}`；每个 term 记录 `df`；每篇文档记录长度 `doc_len[]`（给"改进"里的 TF-IDF 留口）；
- `ii_add_doc` 存正文副本（供 K5 复核），先 `ii_tokenize` 再逐词插入；`ii_add_term` 供标签/类别/目的地这种整词；
- **同一词在 doc 中多次出现只保留一个 posting 并累加 `tf`**；
- `ii_candidates`：取各词 posting，`op_and=1` 计数 == n_terms 才命中，`0` 计数 ≥ 1；**只做集合运算，不打分不排序**；
- `ii_remove_doc` 必须真删（遍历该 doc 的 term 或整体重建，方案写进设计说明）。

**验收**：3 篇手工文本 `ii_candidates({"食堂"},1)` 命中正确；AND / OR 正确；删一篇后不再命中；100 篇 vs 1000 篇候选耗时**不是线性增长**（打印两组）。
**commit**：`feat(index): 倒排索引与多关键字候选`

### B3 · 手写 KMP/BM + 全文检索（D6–D7，6h）— K5
- **必须自己实现**至少一种（建议两种都写，报告里对比"最坏 O(n+m) vs 平均次线性"）：
  - `kmp_find`：求 `next[]`（或 `lps[]`）→ 主循环不回溯 → 返回所有命中位置；
  - `bm_find`：坏字符表（256 项）→ 从右向左比较 → 右移 `max(1, 坏字符位移)`；
- `ts_query`：`ii_candidates` 取候选 → 对每个候选 `ii_doc_text` → KMP/BM **再确认一次**（bigram 倒排可能"拼字误命中"，例如"旅游"切出的 bigram 组合并不构成原词，这一步正是文本搜索的价值）→ 命中次数累加 → 按命中降序、同分按 docid 升序，取前 k；
- `ts_refine`：在当前结果集上再做一次单关键词过滤；
- **不用 `strstr`/`memmem`**；**不引入 TF-IDF 作为核心**（命中次数即可，TF-IDF 放"改进意见"）。

**验收**：`kmp_find/bm_find` 与 `strstr`（仅测试里允许）在 1000 组随机串上命中位置完全一致；空模式、模式长于文本、单字符、全同字符（KMP 退化用例）不崩；对 50 篇中文日记搜"银杏大道"结果与"逐篇 strstr 全扫描"一致，且耗时对比打印（这是 K5 的对照组数据）。
**commit**：`feat(search): 手写 KMP/BM 与全文检索`
**D7 动作**：push + 通知 C「全文检索可用，可接检索页」。

### B4 · Top-K（D8，6h）— K1
- 用 A 的 `heap.h`（`heap_create/push/pop/replace_root`）：维护容量 `k` 的**最小堆**，遍历 `score[]`，满且 `score > 堆顶` 才 `replace_root`，最后 `pop` 反序输出；
- 复杂度 **O(n log k)**、空间 **O(k)**；**禁止**先全排再取前 k（p11 考点："不经过完全排序排出前 10"）；
- `topk_update` 给"数据动态变化"用（p11 原文）：堆未满就插入，满了只有 `score > heap[0]` 才替换，**不重算全表**；
- `k` 边界：`k > n` 返回 n 条；`k <= 0` 返回 0；分数相等按 id 小者优先。

**验收**：1 万随机分数取 k=10 与 `qsort` 全排前 10 **完全一致**；连续 `topk_update` 500 次后仍正确（与全排结果一致）；打印 n=1e4/1e5/1e6 下 Top-K 与全排耗时对比。
**commit**：`feat(topk): 最小堆 Top-K 与增量更新`
**D8 动作**：push + 通知 C「Top-K 可用，推荐页可以接」。

### B5 · TSP 分支限界（D10–D11，6h）— K9 精确解
- 状态 `(已访问 bitmask, 当前点)`；递归 DFS + 剪枝（或显式优先队列，都用 A 的堆，**不许 `std::priority_queue`**），报告里说明选了哪种；
- 剪枝：`cur + lb >= best` 砍掉；`lb` 取"未访问点（含回起点）最小出边之和"（每个点只算其最小入/出边的一半）或"剩余点最小出边之和"，**写明用哪一种、为什么是下界**；
- 闭合：`mask` 全满时 `best = min(best, cur + mat[cur][0])`；`out_nodes` 记扩展节点数（对比实验要用）；
- 起点固定为 0，**不做全起点枚举**；
- 保护：扩展节点超过 500 万就停并返回当前最优；`n>8` 直接返回 `<0`（近似解由 C 的 `tsp.c` 负责）。

**验收**：n=5/6/7 随机矩阵与 `tsp_perm` 全排列最优**完全一致**（`|差| < 1e-9`）；n=8 单次 < 2 s；20 组随机满足 `精确 ≤ 2-opt ≤ 最近邻`；`out_nodes` 随 n 增长但不爆。
**commit**：`feat(tsp): 回溯/分支限界精确解（n≤8）`
**D11 动作**：push + 通知 A/C「精确解可接多点页/报告对比」。

### B6 · 对拍与边界（D9，4h）
- 哈希 vs 朴素数组；倒排 + KMP vs 逐篇 `strstr`；Top-K vs `qsort`；分支限界（D12 前补）vs 全排列；
- 边界：空串 / 纯标点 / 单字 / 超长文本（>64 KB）/ `remove` 后再 `add` 同 docid / 中文 UTF-8 被截断 / `n=1,8,9`。
**commit**：`test(index): 边界用例与暴力实现对拍`

### B7 · 暴力基线（D9，2h，放 `experiments/baseline/`）
- `sort_scan.c`：`qsort` 全排序取 Top-10、`strstr` 逐篇扫描找关键字——**只为 B3/B4 当对照组**；目录独立、文件头写"仅对照，不进业务"。
**commit**：`test(baseline): qsort 全排序与 strstr 线性扫描对照实现`

### B8 · 模块设计说明（D13，4h）
`document/模块设计-B.md`：哈希表与倒排的结构图、冲突/扩容策略、bigram 为什么适合中文、AND/OR 的复杂度、**KMP 的 next 数组与 BM 的坏字符表怎么算**、为什么不倒排/不全表扫描、分支限界的状态表示与下界、扩展节点数与 n 的关系；附 B6 的耗时数据。
**commit**：`docs(design): 索引与检索模块设计说明`

---

## 5. 节奏与交付节点

```
D1  开分支、写 B1（哈希）— 不依赖任何人，别等
D2  A 交 heap.h，先看签名（B4 要用）
D3  B1 完成 → push + 通知 C
D4–D5  B2（切词 + 倒排 + 候选）→ D7 前 push → 本周 PR（v0.1）
D6–D7  B3（KMP/BM + 全文检索）→ push + 通知 C「检索页可接」
D8  B4 完成 → push + 通知 C「Top-K 可接推荐页」
D9  B6 对拍 + B7 基线
D10–D11  B5 分支限界（吃 C 的 mat，D8 已交）→ D11 push
D13 B8 定稿；D12 每周 PR（v0.2）；D18 合 v1.0
每天收工：build → 跑测试 → commit → push（feature/algo-index）
```

---

## 6. 答辩 B 要能讲清的 6 件事

1. 为什么拉链法、为什么负载因子 0.75 扩容、摊销 O(1) 怎么算、最坏 O(n) 怎么兜底。
2. 倒排索引长什么样（`term → posting list`），中文为什么用 bigram，AND/OR 怎么求，删除文档后索引怎么保持干净。
3. **KMP 的 `next` 数组 / BM 的坏字符表**各自怎么构造、为什么 KMP 是 O(n+m)；为什么 bigram 候选还要用 KMP 再确认（误命中）。
4. Top-K 为什么用最小堆是 O(n log k) 而非 O(n log n)，数据动态变化时只换堆顶为什么对。
5. 为什么日记标题精确查询用哈希（p16「数量大、变化快」→ 均摊 O(1)）而不是扫表；为什么全文检索不能用 SQL `LIKE '%kw%'`（每次全表、无法排序）。
6. 分支限界为什么比全排列快、又为什么只做到 n≤8（2ⁿ·n 状态数、下界怎么来的、扩展节点数随 n 的增长）；C 在 `src/app` 里"先写库、再改内存索引"的顺序为什么不能反。

---

## 7. D12 之后：B 的配合项（轻量，不再承担交叉验收）

> v6.0 起"交叉验收界面 + golden 回归"移交 A（A 的净算法最少、D9 后最空）。B 在 D11 之后只做两件轻活，避免与 43 h 的算法线抢时间。

| 优先级 | 时间 | 做什么 |
|---|---|---|
| 1 | D12–D13 | 给 A 的回归用例提供**索引/检索侧期望值**（如"搜'银杏'命中 7 篇、首位 docid=12"），由 A 落进 `tests/golden/` |
| 2 | D14–D15 | 整理 **TSP 四方对比表**（全排列 / 分支限界 / 2-opt / 最近邻，n=5..10）与**检索对比表**（倒排+KMP vs `strstr` 全扫描），交给 C 出图 |

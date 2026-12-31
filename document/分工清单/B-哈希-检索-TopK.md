# 成员 B · 哈希 · 倒排与全文 · Top-K · TSP 分支限界

> 版本 v5.0（2026-12-31，算法再平衡）。三人分工清单 · 成员 B 的任务书。全文只用 A / B / C 三个角色名，不出现"你/我"。
> 同目录：`00-三人节点总表.md`（三人共读，先看它）、`A-图-最短路-分层图.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-index`。工时 **46 h**（算法净 36 h + 对拍 4 h + 模块设计 4 h + 对照基线 2 h；另加 §7 的 D11–D14 交叉验收与回归用例）。
> **B 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**。SQLite 建表/导入/CRUD、界面、文档初稿、打包都由 C 用 AI 产出，B **不写一行 Qt、不碰 SQL**——B 只提供"内存里的哈希表 / 倒排 / 堆 / 分支限界搜索"。
> **C 是谁**：C 是组长，同时兼两条线——AI 线（81 h）与算法线（Huffman / A\* / 评分 / 场所查询 / TSP 启发式，40 h）。C 是 B 的接口消费者（读库建索引、写库后调 `ht_put / ii_add_doc`），也是 B 的 reviewer。
> **v5.0 变化**：新增 **B8 · TSP 分支限界（n≤8，7 h）**——原属 A 的 `tsp_branch_bound` 划给 B（B 在 D9 之后最空、而该函数只吃距离矩阵，与 B 现有模块零耦合）。B 的净算法工时 29 h → **36 h**。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-index` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(index): 拉链哈希表与动态扩容` |
| push | **每天收工前 push 一次自己的分支** |
| PR | 每周门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::unordered_map / std::map / std::sort` 代替自研结构；**不能用 SQL `LIKE '%kw%'` 做检索**（C 若这么写，B 要指出）；这些模块必须自己敲，AI 只能帮查错 |

---

## 1. B 的职责与文件

**B 负责"怎么查、怎么排、怎么搜"**：拉链哈希表（精确查找）、倒排索引（中文 bigram + 多关键字交并 + 结果中继续查）、TF-IDF 相关性排序、手写最小堆上的 Top-K 与动态增量、**以及 TSP 的精确解（分支限界，n≤8）**。

**独占文件**：

```
include/index.h      include/topk.h        include/tsp_exact.h
src/core/index.c     src/core/text_search.c  src/core/topk.c   src/core/tsp_exact.c
tests/test_hash.c    tests/test_index.c      tests/test_topk.c  tests/test_tsp_exact.c
document/模块设计-B.md
```

**B 会用到别人给的东西**：
- A 的 `include/heap.h`（`heap_push/heap_pop/heap_replace_root`）：**Top-K 必须用 A 的手写堆**，不要自己再写一个堆（D2 交付）；
- A 的 `build_distance_matrix`（D8 交付）：**B8 分支限界只吃 `mat`，不建图、不碰 `Graph`**——这是它最省事的地方；
- C （AI 代做）的 `CMakeLists.txt`（D1）与 `dbmanager`：C 负责"读库 → 调 B 的 `ht_put` / `ii_add_doc` 建索引"和"写库成功后再调 B 的增删"——**B 不碰 SQL，也不碰 `dbmanager`**；
- B 的接口 D3 起被 C 拿去接界面（D13 检索页），所以 `index.h`、`topk.h` 的签名**定了就别改**。

---

## 2. 接口契约（D1 冻结）

```c
/* ============ include/index.h ============ */
#ifndef INDEX_H
#define INDEX_H

/* ---- 拉链哈希表：精确查找，允许同名多值（重名标题/同名景点） ---- */
typedef struct HashMap HashMap;
HashMap *ht_create(int bucket_cap);                 /* 建议初值 1024，负载因子 0.75 扩容 */
int  ht_put(HashMap *m, const char *key, int value);      /* 返回 1=新增 0=已存在(追加) <0=失败 */
int  ht_get(const HashMap *m, const char *key, int *out, int max); /* 返回命中条数 */
int  ht_remove(HashMap *m, const char *key, int value);
int  ht_count(const HashMap *m);
void ht_free(HashMap *m);

/* ---- 倒排索引：词项 → posting list（docid, tf, next） ---- */
typedef struct InvertedIndex InvertedIndex;
InvertedIndex *ii_create(void);

/* 中文 bigram 切词 + 英文按单词小写切分；out 由调用方 free（逐项 free） */
int ii_tokenize(const char *text, char ***out_terms, int *out_n);

int ii_add_doc(InvertedIndex *ii, int docid, const char *text);   /* 正文建索引 */
int ii_add_term(InvertedIndex *ii, int docid, const char *term);  /* 标签/类别等单条词 */
int ii_remove_doc(InvertedIndex *ii, int docid);
int ii_doc_count(const InvertedIndex *ii);
int ii_term_count(const InvertedIndex *ii);

/* 多词查询：op_and=1 求交，0 求并；按相关性降序写回 out_ids/out_score，最多 k 条；返回条数 */
int ii_query(const InvertedIndex *ii, const char *const *terms, int n_terms,
             int op_and, int *out_ids, double *out_score, int k);

/* 在已有结果中继续查询（关键字的二次收窄）：只保留 cur_ids 也命中 term 的 */
int ii_refine(const InvertedIndex *ii, const int *cur_ids, int cur_n,
              const char *term, int *out_ids, int *out_n);

void ii_free(InvertedIndex *ii);
#endif
```

```c
/* ============ include/topk.h ============ */
typedef struct { int id; double score; } RankItem;
/* 不全排序 O(n log k)：结果按 score 降序写入 out（长度 <= k），返回实际条数 */
int topk_select(const double *score, const int *ids, int n, int k, RankItem *out);
/* 增量维护：heap 是容量 k 的最小堆数组（按 score 升序），*filled 记录已用条数 */
int topk_update(RankItem *heap, int k, int *filled, int id, double score);
```

```c
/* ============ include/tsp_exact.h ============ */
/* n<=8 的精确解（分支限界）；mat 为 n×n 行主序，来自 A 的 build_distance_matrix，调用方分配。
   order 输出长度 n（order[0]==起点 0，回路按闭合算），*out_len 输出最优回路长度。
   返回 0 成功、<0 失败（n>8 或参数非法）；*out_nodes 输出扩展节点数（对比实验用，可为 NULL） */
int tsp_branch_bound(const double *mat, int n, int *order, double *out_len, long *out_nodes);
```

**约定**：`ht_get(key,out,max)` 的 `max` 防越界；`out_ids` 长度由调用方按 `k` 分配；中文输入一律 **UTF-8**；文档正文以 `\0` 结尾；**`tsp_branch_bound` 的 `n` 含起点，`n>8` 直接返回 `<0`**（不做兜底近似，近似解由 C 的 `tsp.c` 负责）。

---

## 3. 任务总览（8 项 / 46 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| B1 | 拉链哈希表 + 扩容 | `index.h`、`index.c`、`tests/test_hash.c` | 7h | **D3** | — |
| B2 | 切词 + 倒排索引增删 | `index.c`、`tests/test_index.c` | 8h | D5 | B1 |
| B3 | 多词交并 + 结果中继续查 + TF-IDF 排序 | `text_search.c` | 8h | D7 | B2 |
| B4 | Top-K 部分排序 + 增量 | `topk.h`、`topk.c`、`tests/test_topk.c` | 6h | **D8** | A2（`heap.h`） |
| B8 | **TSP 分支限界（n≤8）** | `tsp_exact.h`、`tsp_exact.c`、`tests/test_tsp_exact.c` | 7h | D11 | A6（`mat`，D8） |
| B5 | 对拍与边界测试收尾 | `tests/*` | 4h | D9–D12 | B1–B4、B8 |
| B6 | 模块设计说明 | `document/模块设计-B.md` | 4h | D13 | B5 |
| B7 | 暴力基线（`qsort` 全排序 + `strstr` 全文扫描） | `experiments/baseline/{sort_scan}.c` | 2h | D9 | B3 |

> **净算法工时 36 h**（B1–B4 的 29 h + B8 的 7 h），加对拍 4 h、文档 4 h、基线 2 h = **46 h**。
> 缓冲日 D1–D2、D4、D6。**B 开始得最早（D1 就能做 B1）**，因为哈希表不依赖任何人。
> 两个强制交付点：**B1（D3，C 要拿它做名称精确查询）**、**B4（D8，C 要拿它做推荐页）**；**B8 从 D10 开工（等 A 的矩阵 D8）**。

---

## 4. 逐任务说明

### B1 · 拉链哈希表（D1–D3，7h）
- 结构：`HashMap{ Node **buckets; int cap, size; }`，`Node{ char *key; int value; Node *next; }`；**桶内单链表，允许同名多值**；
- 哈希：手写 `djb2`（`hash = 5381; hash = hash*33 ^ c`）或 BKDR，**不用 `std::hash`**；坏哈希退化 O(n) 要写进报告的风险段；
- 扩容：`size/cap > 0.75` 时 `cap *= 2` 并 rehash（不要就地改，先分配新桶再搬）；
- `ht_remove` 释放 key（strdup 得到的必须 free，避免泄漏）；`ht_free` 清理所有节点与桶。

**验收**：1 万随机字符串增/查/删与朴素数组对照一致；扩容前后 `ht_get` 结果不变；同名 3 个值全返回；ASan 无泄漏；打印 `cap` 与 `size` 记录扩容次数。
**commit**：`feat(index): 拉链哈希表与动态扩容`
**D3 动作**：push + 通知 C「哈希可用，可做标题精确查询」。

### B2 · 切词 + 倒排索引（D5，8h）
- `ii_tokenize`：UTF-8 中文按相邻两字切 bigram（"旅游攻略" → 旅游/游攻/攻略），英文按空白与标点切词并转小写；标点丢弃；返回词数组，调用方负责释放；
- posting：`term → Posting{docid, tf, next}`；**每个 term 记录 `df`（多少文档含它）**，全文排序要用；同时记录每篇文档的长度 `doc_len[]`（TF-IDF 归一化用）；
- `ii_add_doc` 内部先 `ii_tokenize` 再逐词插入；`ii_add_term` 供标签/类别这种整词用；
- `ii_remove_doc` 必须能彻底删除（遍历所有 term 的 postings 找该 docid；文档数少时直接重建也行，但要写明）；
- 想清楚"同一个词在 doc 里出现多次"怎么只保留一个 posting 并把 `tf` 加一。

**验收**：3 篇手工文本，`ii_query({"食堂"}, 1)` 命中正确；`ii_query({"食堂","超市"}, 1)` 与 OR 结果正确；删除一篇后不再命中；100 篇 vs 1000 篇查询耗时**不是线性增长**（打印两组耗时）。
**commit**：`feat(index): 倒排索引与多关键字交并查询`

### B3 · 排序与继续查询（D7，8h）
- `ii_query`：先取各词 posting → `op_and=1` 求交（计数 == n_terms 才算命中）、`0` 求并（计数 ≥1）；对命中文档算 `score = Σ tf*idf`，`idf = log(N/df + 1)`；按 `score` 降序取前 `k`（**这里对结果集排序可以用 `qsort`，因为题目要求的是"结果排序"，不是全表排序；但 Top-K 那部分必须用堆——报告里要讲清两者区别**）；
- `ii_refine`：在当前结果集上继续与某词求交——这是题目明确要求的"在查询结果中继续查询"；
- 多关键字不同排序策略：`ii_query` 允许调用方传 `terms`，顺序不同 → 可以按首词 IDF 加权做"主关键字优先"变体（可选，写清）。

**验收**：10 篇日记搜同一词排序合理；两次查询结果稳定（同分按 docid 升序）；`ii_refine` 后结果集 ⊆ 原结果集；打印 top-5 分数。
**commit**：`feat(search): TF-IDF 全文检索排序与结果内续查`

### B4 · Top-K（D8，6h）
- 先用 A 的 `heap.h`（`heap_create/push/pop/replace_root`）实现 `topk_select`：维护容量 `k` 的**最小堆**，遍历 `score[]`，满且 `score > 堆顶` 才 `replace_root`，最后 `pop` 反序输出；
- 复杂度 **O(n log k)**，空间 **O(k)**；**禁止**先 `qsort` 全排再取前 k（这正是题目考点"不经过完全排序排出 Top-10"）；
- `topk_update`：给"数据动态变化"用，堆未满就插入，满了只有 `score > heap[0]` 才替换；**不要重算全表**；
- `k` 的边界：`k > n` 时返回 n 条；`k <= 0` 返回 0；分数相等时按 id 小者优先。

**验收**：1 万随机分数取 k=10，与 `qsort` 全排前 10 **完全一致**；`k > n`；连续 `topk_update` 500 次后仍正确；打印 n=1e4/1e5/1e6 下 Top-K 与全排耗时对比。
**commit**：`feat(topk): 最小堆 Top-K 与增量更新`
**D8 动作**：push + 通知 C「Top-K 可用，推荐页可以接」。

### B5 · 对拍与边界（D9–D12，4h）
- 哈希 vs 朴素数组、倒排 vs `strstr` 暴力扫描（C T1 有基线，也可自己写一份 20 行 `strstr` 对照）、Top-K vs `qsort`、**分支限界 vs C 的 `tsp_perm` 全排列（n≤7 必须完全一致）**；
- 边界：空串/纯标点/单字/超长文本（>64 KB）、`remove` 后再 `add` 同 docid、中文词中间截断（UTF-8 不完整）、`n=1`、`n=8`、`n=9`（应返回 `<0`）。
**commit**：`test(index): 边界用例与暴力实现对拍`

### B6 · 模块设计说明（D13，4h）
`document/模块设计-B.md`：哈希表与倒排的结构图、冲突/扩容策略、bigram 为什么适合中文、TF-IDF 公式与符号、为什么不全排序、为什么不用 SQL `LIKE`；**分支限界的状态表示（bitmask, cur）、剪枝条件与下界、扩展节点数与 n 的关系**；附 B5 的耗时数据。

**commit**：`docs(design): 索引与检索模块设计说明`

---

### B7 · 暴力基线（D9，2h，放 `experiments/baseline/`，B 的对比章节要用）
- `qsort` 全排序取 Top-10、`strstr` 逐篇扫描找关键字 —— **只为给 B4 / B3 当对照组**；目录独立、文件头写明“仅对照，不进业务”；
- 这 2 h 换来的是 B 报告里“索引 vs 线性扫描”“Top-K vs 全排序”两条曲线的真实数据，别省。
**commit**：`test(baseline): qsort 全排序与 strstr 线性扫描对照实现`

### B8 · TSP 分支限界（D10–D11，7h）★ 新增，v5.0
- 状态 `(已访问 bitmask, 当前点)`；用**自己的**或 C 的（不许用 `std::priority_queue`）小顶堆按 `cur + lb` 出队，或者写递归 DFS + 剪枝，两种都行，报告里说明选了哪种；
- 剪枝：`cur + lb >= best` 就砍；`lb` 取"每个未访问点（含回起点）最小出边之和的一半"或"剩余点最小出边之和"，**写明用哪一种、为什么是下界**；
- 闭合：`mask` 全满时 `best = min(best, cur + mat[cur][0])`；`extend` 计数给 `out_nodes`（对比实验要用，别忘）；
- 只有 `start=0` 的情况（起点固定），**不要**做全起点枚举；
- 上限保护：扩展节点超过 500 万就停并返回当前最优 + 标记（防止 n=8 卡死）；`n>8` 直接 `<0`。

**验收**：n=5/6/7 随机矩阵与 C 的全排列最优**完全一致**（`|len 差| < 1e-9`）；n=8 单次 < 2 s；20 组随机满足 `精确 <= 2-opt <= 最近邻`；`out_nodes` 随 n 明显增长但不爆。
**commit**：`feat(tsp): 分支限界精确解（n≤8）`
**D11 动作**：push + 通知 C「精确解可接多点页/报告对比」。

---

## 5. 节奏与交付节点

```
D1  开分支、写 B1（哈希）— 不依赖任何人，别等
D2  借用 A 的 heap.h 先看签名（他 D2 交）
D3  B1 完成 → push + 通知 C
D5  B2 完成 → push（本周 PR v0.1）
D7  B3 完成 → 通知 C「摘要/全文可搜」
D8  B4 完成 → push + 通知 C「Top-K 可接推荐页」；同时记下 A 的 build_distance_matrix 是否已推
D9  B5 第一轮 + B7 基线
D10 B8 分支限界开工（吃 A 的 mat）
D11 B8 完成 → push + 通知 C
D12 B5 收尾；D13 B6 定稿；每周 PR v0.2；D18 合 v1.0
每天收工：build → 跑测试 → commit → push（feature/algo-index）
```

---

## 6. 答辩 B 要能讲清的 6 件事

1. 为什么拉链法、为什么负载因子 0.75 扩容、摊销 O(1) 怎么算、最坏 O(n) 怎么兜底。
2. 倒排索引长什么样（`term → posting list`），中文为什么用 bigram，`ii_query` 的交并怎么做；删除文档后索引怎么保持干净。
3. Top-K 为什么用最小堆是 O(n log k) 而非 O(n log n)，**数据动态变化时只换堆顶**为什么对。
4. 为什么日记标题**精确查询**用哈希（均摊 O(1)）而不一遍遍扫表；为什么全文检索不能用 SQL `LIKE '%kw%'`（每次全表、无法排序、无相关性）。
5. C 在 `src/app` 里读库建索引、写库后调 B 的 `ht_put/ii_add_doc`——**"先库后内存"**的顺序为什么不能反（反了查得到但库里没有）。
6. **分支限界为什么比全排列快、又为什么只敢做到 n≤8**：bitmask 状态数 2ⁿ·n、下界怎么来的、`扩展节点数` 随 n 的增长、为什么 n≥10 要让位给 C 的 2-opt（精确解与近似解的取舍）。

---

## 7. D11 之后：B 的交叉验收与回归用例（原属 C 的空档任务）

> C 同时兼着算法线与全部界面，"验收界面"不能再由他做——自己审自己没有意义。这两件交给 B（B 在 D11 交完 B8 之后时间最宽）。

| 优先级 | 时间 | 做什么 | 为什么 |
|---|---|---|---|
| 1 | D12–D13 | **交叉验收 C 生成的界面**：按 `C-AI工作与数据.md` §1.3 的验收表逐条点，用真数据找 bug（"切策略后数字不变""场所页表头写成直线距离""同一用户重复评分被计两次"） | C 一人盯全部界面必漏；B 是索引与检索的消费者，最清楚检索页对不对 |
| 2 | D13–D14 | **补 `tests/` 的 golden 回归用例**：把"直线 80 m 但绕路 400 m""早高峰拥堵改道""同名多值""结果内继续查询""分支限界 vs 2-opt"做成固定用例，一键回归 | 答辩演示必须稳定复现，演示前不跑回归是事故源头 |
| 3 | D15–D16 | 帮 A / C 复盘讲稿（分层状态图与 TSP 最绕）；整理 `experiments/` 对比表 | 不抢别人模块，但能兜住答辩风险 |

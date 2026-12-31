# 成员 B · 哈希 · 倒排与全文 · Top-K（中等）

> 版本 v3.0（2026-12-31）。四份清单中的第 2 份。
> 同目录：`00-AI部分与数据（你）.md`、`A-图-最短路-TSP.md`、`C-压缩-A星-场所查询.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-index`。工时约 **39 h**（含 B7 的 2 h 对照基线；另加 §7 的 D9–D16 交叉验收与回归用例）。
> **你只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**。SQLite 建表/导入/CRUD、界面、文档初稿、打包都由组长用 AI 产出，你**不写一行 Qt、不碰 SQL**——你只提供"内存里的哈希表 / 倒排 / 堆"。

---

## 0. 规则（四份一致）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-index` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(index): 拉链哈希表与动态扩容` |
| push | **每天收工前 push 一次自己的分支** |
| PR | 每周门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::unordered_map / std::map / std::sort` 代替自研结构；**不能用 SQL `LIKE '%kw%'` 做检索**（组长若这么写，你要指出）；这些模块必须自己敲，AI 只能帮查错 |

---

## 1. 你的职责与文件

**你负责"怎么查、怎么排"**：拉链哈希表（精确查找）、倒排索引（中文 bigram + 多关键字交并 + 结果中继续查）、TF-IDF 相关性排序、手写最小堆上的 Top-K 与动态增量。

**独占文件**：

```
include/index.h      include/topk.h
src/core/index.c     src/core/text_search.c     src/core/topk.c
tests/test_hash.c    tests/test_index.c          tests/test_topk.c
document/模块设计-B.md
```

**你会用到别人给的东西**：
- A 的 `include/heap.h`（`heap_push/heap_pop/heap_replace_root`）：**Top-K 必须用 A 的手写堆**，不要自己再写一个堆（D2 交付）；
- 组长（AI 代做）的 `CMakeLists.txt`（D1）与 `dbmanager`：组长负责"读库 → 调你的 `ht_put` / `ii_add_doc` 建索引"和"写库成功后再调你的增删"——**你不碰 SQL，也不碰 `dbmanager`**；
- 你的接口 D3 起被组长拿去接界面（D13 检索页），所以 `index.h` 的签名**定了就别改**。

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

**约定**：`ht_get(key,out,max)` 的 `max` 防越界；`out_ids` 长度由调用方按 `k` 分配；中文输入一律 **UTF-8**；文档正文以 `\0` 结尾。

---

## 3. 任务总览（6 项 / 37 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| B1 | 拉链哈希表 + 扩容 | `index.h`、`index.c`、`tests/test_hash.c` | 7h | **D3** | — |
| B2 | 切词 + 倒排索引增删 | `index.c`、`tests/test_index.c` | 8h | D5 | B1 |
| B3 | 多词交并 + 结果中继续查 + TF-IDF 排序 | `text_search.c` | 8h | D7 | B2 |
| B4 | Top-K 部分排序 + 增量 | `topk.h`、`topk.c`、`tests/test_topk.c` | 6h | **D8** | A2（`heap.h`） |
| B5 | 对拍与边界测试收尾 | `tests/*` | 4h | D9 | B1–B4 |
| B6 | 模块设计说明 | `document/模块设计-B.md` | 4h | D13 | B5 |
| B7 | 暴力基线（`qsort` 全排序 + `strstr` 全文扫描） | `experiments/baseline/{sort_scan}.c` | 2h | D9 | B3 |

> 缓冲日 D1–D2、D4、D6、D10–D12。**你开始得最早（D1 就能做 B1）**，因为哈希表不依赖任何人。
> 两个强制交付点：**B1（D3，组长要拿它做名称精确查询）**、**B4（D8，组长要拿它做推荐页）**。

---

## 4. 逐任务说明

### B1 · 拉链哈希表（D1–D3，7h）
- 结构：`HashMap{ Node **buckets; int cap, size; }`，`Node{ char *key; int value; Node *next; }`；**桶内单链表，允许同名多值**；
- 哈希：手写 `djb2`（`hash = 5381; hash = hash*33 ^ c`）或 BKDR，**不用 `std::hash`**；坏哈希退化 O(n) 要写进报告的风险段；
- 扩容：`size/cap > 0.75` 时 `cap *= 2` 并 rehash（不要就地改，先分配新桶再搬）；
- `ht_remove` 释放 key（strdup 得到的必须 free，避免泄漏）；`ht_free` 清理所有节点与桶。

**验收**：1 万随机字符串增/查/删与朴素数组对照一致；扩容前后 `ht_get` 结果不变；同名 3 个值全返回；ASan 无泄漏；打印 `cap` 与 `size` 记录扩容次数。
**commit**：`feat(index): 拉链哈希表与动态扩容`
**D3 动作**：push + 通知组长「哈希可用，可做标题精确查询」。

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
**D8 动作**：push + 通知组长「Top-K 可用，推荐页可以接」。

### B5 · 对拍与边界（D9，4h）
- 哈希 vs 朴素数组、倒排 vs `strstr` 暴力扫描（组长 T1 有基线，也可自己写一份 20 行 `strstr` 对照）、Top-K vs `qsort`；
- 边界：空串/纯标点/单字/超长文本（>64 KB）、`remove` 后再 `add` 同 docid、中文词中间截断（UTF-8 不完整）。
**commit**：`test(index): 边界用例与暴力实现对拍`

### B6 · 模块设计说明（D13，4h）
`document/模块设计-B.md`：哈希表与倒排的结构图、冲突/扩容策略、bigram 为什么适合中文、TF-IDF 公式与符号、为什么不全排序、为什么不用 SQL `LIKE`；附 B5 的耗时数据。

**commit**：`docs(design): 索引与检索模块设计说明`

---

### B7 · 暴力基线（D9，2h，放 `experiments/baseline/`，你的对比章节要用）
- `qsort` 全排序取 Top-10、`strstr` 逐篇扫描找关键字 —— **只为给 B4 / B3 当对照组**；目录独立、文件头写明“仅对照，不进业务”；
- 这 2 h 换来的是你报告里“索引 vs 线性扫描”“Top-K vs 全排序”两条曲线的真实数据，别省。
**commit**：`test(baseline): qsort 全排序与 strstr 线性扫描对照实现`

---

## 5. 节奏与交付节点

```
D1  开分支、写 B1（哈希）— 不依赖任何人，别等
D2  借用 A 的 heap.h 先看签名（他 D2 交）
D3  B1 完成 → push + 通知组长
D5  B2 完成 → push（本周 PR v0.1）
D7  B3 完成 → 通知组长「摘要/全文可搜」
D8  B4 完成 → push + 通知组长「Top-K 可接推荐页」
D9  B5 完成；D13 B6 定稿；D12 每周 PR v0.2；D18 合 v1.0
每天收工：build → 跑测试 → commit → push（feature/algo-index）
```

---

## 6. 答辩你要能讲清的 5 件事

1. 为什么拉链法、为什么负载因子 0.75 扩容、摊销 O(1) 怎么算、最坏 O(n) 怎么兜底。
2. 倒排索引长什么样（`term → posting list`），中文为什么用 bigram，`ii_query` 的交并怎么做；删除文档后索引怎么保持干净。
3. Top-K 为什么用最小堆是 O(n log k) 而非 O(n log n)，**数据动态变化时只换堆顶**为什么对。
4. 为什么日记标题**精确查询**用哈希（均摊 O(1)）而不一遍遍扫表；为什么全文检索不能用 SQL `LIKE '%kw%'`（每次全表、无法排序、无相关性）。
5. 组长在 `src/app` 里读库建索引、写库后调你的 `ht_put/ii_add_doc`——**"先库后内存"**的顺序为什么不能反（反了查得到但库里没有）。

---

## 7. D9 之后：你最早收工，接这两件事（原属角色 C 的空档任务，现已转给你）

> 组长本人改任角色 C（算法 + 全部界面都归他），“验收界面”不能再由他做——自己审自己没有意义。这两件交给时间最宽的 B。

| 优先级 | 时间 | 做什么 | 为什么 |
|---|---|---|---|
| 1 | D9–D11 | **交叉验收组长生成的界面**：按 `00` 文件 §1.3 的验收表逐条点，用真数据找 bug（“切策略后数字不变”“场所页表头写成直线距离”“同一用户重复评分被计两次”） | 组长一人盯全部界面必漏；你是索引与检索的消费者，最清楚检索页对不对 |
| 2 | D11–D13 | **补 `tests/` 的 golden 回归用例**：把“直线 80 m 但绕路 400 m”“早高峰拥堵改道”“同名多值”“结果内继续查询”做成固定用例，一键回归 | 答辩演示必须稳定复现，演示前不跑回归是事故源头 |
| 3 | D14–D16 | 帮 A 复盘他的讲稿（分层状态图与 TSP 最绕）；若 D12 站会说 A 落后，**接 `tsp_branch_bound`（7 h）** | 不抢别人的核心模块，但能兜住最大风险 |

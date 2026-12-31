# 成员 C · 自研算法：Huffman · 自写排序 · 距离矩阵 · 场所查询 · TSP 近似

> 版本 **v9.0**（取消日期节点 + 算法回到平均分配）。三人分工清单 · 成员 C 的任务书（算法线）。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-交付顺序总表.md`、`C-AI工作与数据.md`（C 的另一条线：AI 工作 34 h）、`A-图-最短路-分层图.md`、`B-哈希-检索-TopK.md`
> **顺序盘**：W1 → W6 六个交付波次（只排先后，不绑日期）；你的逐项顺序见 `00-交付顺序总表.md` §4.3。分支：`feature/algo-compress-astar`。**算法线 35 h**（净算法 29 h + 对拍 3 h + 设计 3 h；另加 AI 线 34 h = **69 h**）。
> **v9.0 变化（算法回到平均分配）**：① **`sort.c`（K2 自写排序，4 h）回到 C**；② **`tsp_nearest_neighbor + tsp_2opt`（7 h）回到 C 的 `tsp.c`**；③ `tsp_exact.c`（分支限界）归 B；④ 保留 **Huffman（8 h）**、**距离矩阵 + 路线展开（5 h）**、**场所查询（5 h）**；⑤ 净算法回到 **29 h**（A 28 / B 33 / C 29）。
> **红线（对 C 尤其重要）**：这 **4 个** `.c`（`compress.c / sort.c / tsp.c / nearby.c`）必须**C 本人手写**，AI 只能查错、审边界、解释报错。C 是唯一有能力让 AI 代写核心代码的人，一旦让 AI 写了，C 就失去"自己写的核心算法"这一整块答辩依据，`git log` 也会露。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 算法线只在 `feature/algo-compress-astar` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(compress): Huffman 无损压缩与校验` |
| push | **每波收工前 push 一次自己的分支**（AI 线与算法线各一条） |
| PR | 门禁：W1 契约冻结、W5 → v0.2、W6 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的测试通过 |
| 红线 | 压缩：不许调 `zlib`（只能在 `experiments/baseline` 里做对照）；排序：不许用 `qsort` / `std::sort`；TSP：最近邻 / 2-opt 不许调求解库；场所查询：**不许用直线距离**、排序必须走自己的 `sort_items`；必须自己敲、能讲清 |

---

## 1. C 的职责与文件

**C 负责 K11 / K2 / K9 配套与近似 / K10（对照 `01-核心算法清单.md` 的编号）**：

1. **K11 无损压缩**（S5 Huffman：建树、前缀码、位流、解码）→ 日记正文压缩存储；
2. **K2 自写排序**（堆排序 + 快排 + 多关键字比较器）→ 推荐/查询/场所/列表的结果排序；
3. **K9 配套与近似**：`build_distance_matrix`（n 次 Dijkstra）+ `tour_length` + `tsp_expand_route`（访问序列 → 合并的实际路径）+ **最近邻点法 + 2-opt 途程改善**；
4. **K10 场所查询**：一次 Dijkstra → 半径/类别过滤 → **按路径距离**排序（不许直线距离）。

**独占文件**：

```
include/compress.h   include/sort.h     include/tsp.h      include/nearby.h
src/core/compress.c  src/core/sort.c    src/core/tsp.c     src/core/nearby.c
tests/test_compress.c  tests/test_sort.c  tests/test_tsp.c  tests/test_nearby.c
document/模块设计-C.md
```

**不在 C 这里、但 C 会用到**：
- A 的 `include/types.h`（`Graph` / `Path` / `MODE_*`，W1）、`include/heap.h`（Huffman 建树与堆排序可用，W2）、`include/sp.h` 的 `dijkstra_dist / dijkstra_time / path_reconstruct`（W3）；
- B 的 `include/index.h`（类别索引的候选集来源，W4）；B 的 `tsp_exact.c`（分支限界）只吃 C 的 `mat`，不影响 C；
- C 自己的 `CMakeLists.txt`（W1）与界面：`compress.h` 被日记存储用（W5–W6）、`sort.h` 被推荐页（W4）与场所页（W5）用、`tsp.h` 被导航页多点模式用（W5）、`nearby.h` 被场所页用（W5）——**同一双手先写算法后写界面，务必先落头文件**，界面才不会等算法。

**已移出 C 算法线**：`score.c`（余弦/加权评分，降级为 Service 层几行辅助函数）；`astar.c`（A\*，删除）；`tsp_exact.c` 分支限界（归 B）。

---

## 2. 接口契约（W1 冻结）

```c
/* ============ include/compress.h ============ */
#ifndef COMPRESS_H
#define COMPRESS_H
#include <stddef.h>
/* 成功 0；失败 <0。out 由本函数 malloc，调用方 free */
int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
#endif
```

```c
/* ============ include/sort.h（K2，归 C） ============ */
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

```c
/* ============ include/tsp.h（K9 配套 + 近似，归 C） ============ */
#ifndef TSP_H
#define TSP_H
#include "types.h"
/* K9 配套：对 targets[0..n-1] 各跑一次 dijkstra（use_time 决定权重，hour 为出发时刻），
   填 mat[i*n+j]；mat 由调用方分配（n*n） */
int    build_distance_matrix(const Graph *g, const int *targets, int n, int hour,
                             int use_time, double *mat);

/* 闭合回路长度（order 长度 n，按 (i+1)%n 闭合） */
double tour_length(const double *mat, int n, const int *order);
/* 最近邻点法：order 长度 n，order[0]==start */
int    tsp_nearest_neighbor(const double *mat, int n, int start, int *order);
/* 2-opt 途程改善：就地修改 order，*out_len 输出改进后回路长度 */
int    tsp_2opt(const double *mat, int n, int *order, double *out_len);
/* 把访问序列展开成一条合并 Path（相邻段重复顶点去重，边数 = 顶点数-1） */
int    tsp_expand_route(const Graph *g, const int *order, int n, int hour,
                        int use_time, Path *out);
#endif
```

```c
/* ============ include/nearby.h ============ */
#include "types.h"
typedef struct { int vid; double dist; double time; } NearbyItem;
/* 按路径距离升序取 k 个；cand_vids 为候选（来自类别索引，NULL 时退化为全图扫描）；radius<=0 表示不限 */
int nearby_query(const Graph *g, int src, int hour, int use_time,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out);
```

**约定**：`huff_encode` 的输出**自包含**（含码表与原始长度），解码不需要额外传树；`tsp.c` 的 `n` 含起点，`n<=2` 时回路就是往返；所有距离单位为米、时间单位为秒；`sort_items` 必须**同键按 id 升序**（golden 与界面演示都靠它可复现）；`nearby_query` 的排序必须调自己的 `sort_items(..., SORT_DIST_ASC)`（或按同一比较规则的小顶堆，须在设计说明写明）。

---

## 3. 任务总览（7 项 / 35 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 波次 | 依赖 |
|---|---|---|---|---|---|---|
| C1 | S5 + K11 | Huffman 编码 / 解码 | `compress.h`、`compress.c`、`tests/test_compress.c` | 8h | **W2** | —（可用 A 的 `heap.h`，W2；如未就绪先用栈上数组） |
| C2 | K2 | 自写排序（堆排序 + 快排 + 多关键字比较器） | `sort.h`、`sort.c`、`tests/test_sort.c` | 4h | **W3** | — |
| C3 | K9 配套 | 距离矩阵 + `tour_length` + 路线展开 | `tsp.h`、`tsp.c`、`tests/test_tsp.c` | 5h | **W4** | A3/A4（`dijkstra_*` / `path_reconstruct`，W3） |
| C4 | K10 | 场所查询（路径距离排序 + 类别过滤） | `nearby.h`、`nearby.c`、`tests/test_nearby.c` | 5h | **W5** | A3（W3）、B1/B2（类别索引，W4）、C2（`sort.h`，W3） |
| C5 | K9 近似 | TSP 最近邻 + 2-opt 途程改善 | `tsp.c`、`tests/test_tsp.c` | 7h | **W5** | C3（`mat`，W4） |
| C6 | — | 对拍与边界测试收尾 | `tests/*` | 3h | W5–W6 | C1–C5 |
| C7 | — | 模块设计说明 | `document/模块设计-C.md` | 3h | **W6** | C6 |

> **净算法 29 h**（C1–C5：8+4+5+5+7），加对拍 3 h、设计 3 h = **35 h**（另加 AI 线 34 h = **69 h**）。
> **W1 只落头文件签名 + 空实现**（`compress.h`/`sort.h`/`tsp.h`/`nearby.h`），W2 才动 Huffman。
> **四个硬交付点**：**W2 `compress.c`（日记存储用）**、**W3 `sort.c`（推荐页/场所页/导航页排序都要用）**、**W4 `build_distance_matrix`（B 的 B5 分支限界与 C 的 C5 近似都只吃它）**、**W5 `nearby.c` + `tsp.c` 全部（场所页与导航页多点模式要用）**。

---

## 4. 逐任务说明

### C1 · Huffman（W1–W2，8h）— S5 / K11
- `huff_encode`：① 统计 256 字节频次；② 用 A 的 `heap.h` 建 Huffman 树（**别用 `std::priority_queue`**；若 W2 时 `heap.h` 未就绪，先用一个 256 元素数组每次线性取最小——只需 O(σ²)，σ≤256，写进设计说明即可）；③ 从根 DFS 生成 `code[256]` 码表（记录码长）；④ 位流打包，容量不足翻倍；
- **输出格式自包含**：`magic(4B) + in_len(8B) + 码表(256 项，含码长/码字) + 位流`，末尾补 0 对齐；不存 `in_len` 是经典坑；
- `huff_decode`：读头重建树 → 逐位走到叶子 → 输出恰好 `in_len` 字节；
- 边界：`in_len==0` 返回空；**单一字符**（树退化成链）要正确；全部 256 种字节值各一次。

**验收**：随机二进制 / 纯英文 / 中文 UTF-8 各 3 个样本，压缩→解压**逐字节相等**；打印压缩率；单字节、空输入不崩；ASan 无泄漏。
**commit**：`feat(compress): Huffman 无损压缩与校验`
**W2 动作**：push + 通知 B/界面「压缩可用，日记存储可接」。

### C2 · 自写排序（W3，4h）— K2
- `sort_items` 用**手写堆排序**（先建堆再逐个取顶，最坏也是 O(n log n)），`sort_ints_asc` 用**手写快排**（三数取中 + 小区间插入排序），都不许调 `qsort`/`std::sort`；
- 比较器按 `key` 切换字段；**同键按 `id` 升序**，让结果可复现；
- `SORT_NAME_ASC` 用 `strcmp` 即可（字典序）；**多关键字策略**：界面层"先按评分、评分相同按热度"由调用方先设好字段再调一次即可（设计说明写清"为什么一次排序 + 比较器，而不是排两遍"）。

**验收**：随机 1 万条 `SortItem` 五种 key 与 `qsort` 对照一致；稳定性（同 key 按 id 升序）成立；n=0/1/2、全等 key、比较器全反序不崩；打印 1e5 耗时与 `qsort` 对照。
**commit**：`feat(sort): 手写堆排序/快排与多关键字排序策略`
**W3 动作**：push + 通知界面「`sort.h` 可用，推荐页与列表排序可接」。

### C3 · 距离矩阵 + 路线展开（W3–W4，5h）— K9 配套
- `build_distance_matrix`：对 `targets[0..n-1]` 各跑一次 `dijkstra_dist`（`use_time` 时用 `dijkstra_time`），填 `mat[i*n+j]`；n 通常 ≤ 10；
- 不可达填 `INF`（`1e18`），TSP 侧遇到 `INF` 要能判无解（返回 `<0`）；
- `tsp_expand_route`：按 `order` 逐段 `dijkstra + path_reconstruct`，把各段拼成**一条合并 `Path`**（相邻段重复的中间顶点要去重，边数 = 顶点数 − 1，`total_dist/time` 累加）；
- 复杂度 O(n·(V+E) log V)；调用方缓存矩阵，别每点一次按钮就重跑。

**验收**：`mat[i*n+i]==0`；无向数据下对称 `mat[i*n+j]==mat[j*n+i]`；合并 `Path` 的总长 == `Σ mat[order[k]][order[(k+1)%n]]`（误差 < 1e-6）；不可达返回 `<0` 且不崩。
**commit**：`feat(tsp): 距离矩阵构建与访问序列的路线展开`
**W4 动作（关键）**：push + 通知 A/B「`mat` 可吃，B5 分支限界与 C5 最近邻/2-opt 可开工」。

### C4 · 场所查询（W4–W5，5h）— K10
- 一次 `dijkstra_dist(g, src, ...)`（`use_time` 用 `dijkstra_time`）得全图路径距离；
- 遍历 `cand_vids`（来自 B 的 `index.h` 类别候选；`NULL` 时退化为全图扫描，仅测试用）；过滤 `dist <= radius`；
- 用 `sort_items`（`SORT_DIST_ASC`）排序后取前 `k` 个（或直接用小顶堆取 k，两者都行，说明复杂度）→ 输出 `NearbyItem{vid, dist, time}` 升序；
- `time` **必须来自 `dijkstra_time`**（或另一种权重的 Dijkstra 结果），**不能拿直线距离折算**；
- 复杂度 O((V+E) log V + |C| log k)；`src` 本身不算"附近设施"（或按 `dist==0` 自然排第一，接口约定写清）。

**验收**：手工图"直线 80 m 但绕路 400 m"——结果按 400 m 排后面（截图/表进报告，这是 p14 的硬证据）；`k > 候选数` 返回实际条数；`radius=0`、`cand_vids` 空不崩；`use_time=1` 时按时间升序。
**commit**：`feat(query): 按路径距离的附近设施查询`
**W5 动作**：push + 通知界面「场所页可用」。

### C5 · TSP 最近邻 + 2-opt（W4–W5，7h）— K9 近似
- 只吃 `mat`（C3 的 `build_distance_matrix`，n×n 行主序），**不要把 `Graph` 传进来**，也**不要自己再求最短路**；
- `tour_length`：按 `(i+1)%n` 闭合累加（已在 C3 交）；
- `tsp_nearest_neighbor`：从 `start` 每步选最近的未访问点，最后回 `start`；O(n²)；
- `tsp_2opt`：反复尝试翻转 `order[i..j]`（`1<=i<j<=n-1`），有改进就接受，直到一轮无改进或迭代上限（2000）；**注意回路闭合**——增量公式要按"跨首尾的边"成立；
- `order` 就地修改；调用方先拷一份 NN 结果，方便对比"改善前 / 改善后"。

**验收**：n=10 随机矩阵 `2-opt ≤ 最近邻`；`order` 是合法排列且 `order[0]==start`；n=5/6/7 与全排列一致（误差 < 1e-9）；n≥12 时 2-opt 明显优于 NN 且耗时 < 1 s；**三方对照（全排列 A / 分支限界 B / 最近邻+2-opt C）数据交给报告**。
**commit**：`feat(tsp): 最近邻构造 + 2-opt 途程改善`
**W5 动作**：push + 通知界面「`tsp.h` 全部可用，导航页多点模式可接」。

### C6 · 对拍与边界（W5–W6，3h）
- 压缩：Huffman 与"不压缩直接存"往返一致；排序：与 `qsort` 一致且稳定；矩阵：与逐对 Dijkstra 手算一致；场所：与"全扫描 + 排序"结果集合一致；近似：`2-opt ≤ NN` 且 n≤7 与全排列一致；
- 边界：起点=终点、不可达、单点图、空候选、`n=1/2`、`radius` 为 0 或负、全零距离。

**commit**：`test(query): 与朴素实现的对拍与边界`

### C7 · 模块设计说明（W6，3h）
`document/模块设计-C.md`：Huffman 树/码表/位流格式、为什么无损、压缩率数据；堆排序/快排与"一次排序 + 比较器"如何满足 p18 的"不同关键字不同排序策略"；距离矩阵为什么是 n 次 Dijkstra、路线展开怎么去重；TSP 最近邻的贪心陷阱与 2-opt 的邻域/局部最优；场所查询为什么必须路径距离、复杂度；`cand_vids` 为什么由外部传入（类别索引缩候选）。

**commit**：`docs(design): 压缩/排序/矩阵/TSP 近似/场所查询模块设计说明`

---

## 5. C 的交付顺序（C 同时背着 `C-AI工作与数据.md` 的 34 h AI 工作）

- **W1**：`CMakeLists.txt` + `main.cpp` 空壳 → `SCHEMA.md` → `schema.sql` → 落 `compress.h`/`sort.h`/`tsp.h`/`nearby.h` 签名 + 空实现 → Huffman 开工；
- **W2**：Huffman 收尾（push）→ 跑生成脚本（200 site + 种子用户/日记）→ `dbmanager` 开工；
- **W3**：`sort.c` 完成（push）→ `dbmanager` 收尾 → Service 壳 → U1 主框架 → Huffman 对拍 → 等 A 的 `dijkstra_*`；
- **W4**：`tsp.c` 矩阵与展开（push，通知 A/B）→ U2 地图画布 → U3 推荐页；
- **W5**：`nearby.c`（push）→ `tsp.c` 最近邻 + 2-opt（push）→ U4 导航页 → U5 场所页 → U6 日记+检索页；
- **W6**：C6 对拍 → C7 设计说明 → 八项文档与 `report.doc` → 打包。

**如果 W4 结束时 C 的算法线落后**：按 `00-交付顺序总表.md` §6 砍范围（先砍界面美化、再砍大模型对比实验、再砍图表美化），**不要动 C 的 4 个核心 `.c`**——它们是 C 答辩的全部依据。

---

## 6. 答辩 C 要能讲清的 5 件事

1. **Huffman 为什么无损**：前缀码、码表从哪来（自包含头）、位流怎么对齐、单字符退化怎么处理、压缩率怎么算；与 zlib 的差距来自哪（字节频率 vs LZ77 重复串）。
2. **自写排序 K2**：堆排序与快排的思想、为什么最坏都是 O(n log n)、同键按 id 升序为什么必要、"一次排序 + 比较器"如何满足 p18「不同关键字的不同排序策略」，以及与 `qsort` 的实测差距。
3. **距离矩阵为什么是 n 次 Dijkstra**：为什么不在图上直接跑 TSP；矩阵缓存的意义；`tour_length` 的闭合回路的定义；路线展开时相邻段重复顶点怎么去重。
4. **TSP 的三条路线与取舍**：`n!` 撑不住（10 点 362.88 万条，A 的全排列基线实测）；最近邻的贪心陷阱与 2-opt 的邻域 / 局部最优（C）；分支限界的 `2ⁿ·n` 状态数、下界与剪枝（B，n≤8）；为什么近似与精确各做一半。
5. **场所查询为什么不能用直线距离**：举手工图"直线 80 m、路径 400 m"；`cand_vids` 为什么要外部传入（靠类别索引缩小候选，避免全图扫描）；`sort_items` 的 `SORT_DIST_ASC` 与同键 id 升序。

# 成员 C · 自研算法：Huffman · 自写排序 · 场所查询 · TSP

> 版本 **v6.0**（2026-12-31，按 PPT 原文重列核心算法）。三人分工清单 · 成员 C 的任务书（算法线）。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`C-AI工作与数据.md`（C 的另一条线：AI 工作 81 h）、`A-图-最短路-分层图.md`、`B-哈希-检索-TopK.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-compress-astar`。**工时 35 h**（净算法 29 h + 对拍 3 h + 设计 3 h；另加 AI 线 81 h = 116 h）。
> **v6.0 变化**：① **删除 `score.c`（余弦/加权评分）与 `astar.c`（A\*）**——PPT 没有这两项要求，详见 `01-核心算法清单.md` §3；② **新增 `sort.c`（K2 自写排序 + 多关键字策略）**，对上 p11/p14/p16「排序算法」与 p18「不同关键字不同排序策略」；③ **接收 `build_distance_matrix` + `tsp_expand_route`**（原 A6，与 K9 同属 TSP 配套）。
> **红线（对 C 尤其重要）**：这 **4 个** `.c`（`compress.c / sort.c / nearby.c / tsp.c`）必须**C 本人手写**，AI 只能查错、审边界、解释报错。C 是唯一有能力让 AI 代写核心代码的人，一旦让 AI 写了，C 就失去"自己写的核心算法"这一整块答辩依据，`git log` 也会露。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-compress-astar` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(compress): Huffman 无损压缩与校验` |
| push | **每天收工前 push 一次自己的分支** |
| PR | 门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的测试通过 |
| 红线 | 压缩：不许调 `zlib`（只能在 `experiments/baseline` 里做对照）；排序：不许用 `qsort`/`std::sort`；TSP：不许用全排列（那是 A 的基线）、不许调任何求解库；场所查询：不许用直线距离；必须自己敲、能讲清 |

---

## 1. C 的职责与文件

**C 负责 K2 / K9（近似与配套）/ K10 / K11（对照 `01-核心算法清单.md` 的编号）**：

1. **K11 无损压缩**（S5 Huffman：建树、前缀码、位流、解码）→ 日记正文压缩存储；
2. **K2 自写排序**（堆排序 + 快排，多关键字比较器）→ 推荐/查询/场所/列表的“结果排序”，所有 `SortItem` 排序都走它；
3. **K9 配套**：`build_distance_matrix`（n 次 Dijkstra）+ `tsp_expand_route`（访问序列 → 合并的实际路径）；
4. **K10 场所查询**：一次 Dijkstra → 半径/类别过滤 → **按路径距离**排序（不许直线距离）；
5. **K9 近似**：最近邻点法 + 2-opt 途程改善（精确解由 B 的 `tsp_exact.c` 负责）。

**独占文件**：

```
include/compress.h   include/sort.h    include/tsp.h      include/nearby.h
src/core/compress.c  src/core/sort.c   src/core/tsp.c     src/core/nearby.c
tests/test_compress.c  tests/test_sort.c  tests/test_tsp.c  tests/test_nearby.c
document/模块设计-C.md
```

**不在 C 这里、但 C 会用到**：
- A 的 `include/types.h`（`Graph` / `Path` / `MODE_*`）、`include/heap.h`（Huffman 建树可用，D2 交付）、`include/sp.h` 的 `dijkstra_dist / dijkstra_time / path_reconstruct`（D4/D5 交付）；
- B 的 `include/index.h`（类别索引的候选集来源，D5 交付）；
- C 自己的 `CMakeLists.txt`（D1）与界面：`sort.h` 被推荐页用（D9）、`nearby.h` 被场所页用（D12）、`tsp.h` 被导航页多点模式用（D11）、`compress.h` 被日记存储用（D13）——**同一双手先写算法后写界面，务必先落头文件**，界面才不会等算法。

**已从 C 移除、不再写**：`score.c`（余弦/加权评分）→ 降级为 Service 层几行辅助函数；`astar.c` → 删除（PPT 无 A\* 要求，若要对比可作 K7 的可选扩展写进"改进意见"）。

---

## 2. 接口契约（D1 冻结）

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
/* ============ include/sort.h ============ */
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
/* 纯整数升序（手写快排），供 rank/索引等复用 */
void sort_ints_asc(int *a, int n);
#endif
```

```c
/* ============ include/tsp.h ============ */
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
```

```c
/* ============ include/nearby.h ============ */
#include "types.h"
typedef struct { int vid; double dist; double time; } NearbyItem;
/* 按路径距离升序取 k 个；cand_vids 为候选（来自类别索引，NULL 时退化为全图扫描）；radius<=0 表示不限 */
int nearby_query(const Graph *g, int src, int hour, int use_time,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out);
```

**约定**：`huff_encode` 的输出**自包含**（含码表与原始长度），解码不需要额外传树；`tsp.c` 的 `n` 含起点，`n<=2` 时回路就是往返；所有距离单位为米、时间单位为秒。

---

## 3. 任务总览（7 项 / 35 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| C1 | S5 + K11 | Huffman 编码 / 解码 | `compress.h`、`compress.c`、`tests/test_compress.c` | 8h | **D4** | —（可用 A 的 `heap.h`） |
| C2 | K2 | 自写排序（堆排序 + 快排 + 多关键字比较器） | `sort.h`、`sort.c`、`tests/test_sort.c` | 4h | **D6** | — |
| C3 | K9 配套 | 距离矩阵 + 路线展开 | `tsp.h`、`tsp.c`（部分）、`tests/test_tsp.c` | 5h | **D8** | A3（`dijkstra_*`，D4） |
| C4 | K10 | 场所查询（路径距离排序 + 类别过滤） | `nearby.h`、`nearby.c`、`tests/test_nearby.c` | 5h | **D10** | A3（D4）、B1/B2（类别索引，D5） |
| C5 | K9 近似 | TSP 最近邻 + 2-opt 途程改善 | `tsp.c`（续）、`tests/test_tsp.c` | 7h | **D11** | C3（`mat`） |
| C6 | — | 对拍与边界测试收尾 | `tests/*` | 3h | D12 | C1–C5 |
| C7 | — | 模块设计说明 | `document/模块设计-C.md` | 3h | D13 | C6 |

> **净算法 29 h**（8+4+5+5+7），加对拍 3 h、设计 3 h = **35 h**（另加 AI 线 81 h = 116 h）。
> 缓冲日 D1（只落头文件签名）、D7、D9、D14–D18（转 AI 线）。
> **四个硬交付点**：D4 `compress.h`（D13 日记页要用）、D6 `sort.h`（D9 推荐页要用）、D8 `build_distance_matrix`（**B 的 B5 在 D10 开工全靠它**）、D10 `nearby.h`（D12 场所页要用）、D11 `tsp.h` 全部（D11 导航页多点模式要用）——**建议先用空实现（stub）把界面跑通、再回头填算法**。

---

## 4. 逐任务说明

### C1 · Huffman（D2–D4，8h）— S5 / K11
- `huff_encode`：① 统计 256 字节频次；② 用 A 的 `heap.h` 建 Huffman 树（**别用 `std::priority_queue`**）；③ 从根 DFS 生成 `code[256]` 码表（记录码长）；④ 位流打包，容量不足翻倍；
- **输出格式自包含**：`magic(4B) + in_len(8B) + 码表(256 项，含码长/码字) + 位流`，末尾补 0 对齐；不存 `in_len` 是经典坑；
- `huff_decode`：读头重建树 → 逐位走到叶子 → 输出恰好 `in_len` 字节；
- 边界：`in_len==0` 返回空；**单一字符**（树退化成链）要正确；全部 256 种字节值各一次。

**验收**：随机二进制 / 纯英文 / 中文 UTF-8 各 3 个样本，压缩→解压**逐字节相等**；打印压缩率（循环文本明显 < 1）；单字节、空输入不崩；ASan 无泄漏。
**commit**：`feat(compress): Huffman 无损压缩与校验`
**D4 动作**：push + 通知 B「压缩可用」。

### C2 · 自写排序（D5–D6，4h）— K2
- `sort_items` 用**手写堆排序**（先建堆再逐个取顶，O(n log n) 且最坏也是 O(n log n)），`sort_ints_asc` 用**手写快排**（三数取中 + 小区间插入排序），都不许调 `qsort`/`std::sort`；
- 比较器按 `key` 切换字段；**同键按 `id` 升序**，让结果可复现（答辩演示和 golden 都要靠这个）；
- `SORT_NAME_ASC` 用 `strcmp` 即可（字典序）；**多关键字策略**：界面层需要"先按评分、评分相同按热度"时，调用方先设好字段再调一次即可（设计说明里写清"为什么用一次排序 + 比较器，而不是排两遍"）。

**验收**：随机 1 万条 `SortItem` 五种 key 与 `qsort` 对照一致；稳定性（同 key 按 id 升序）成立；n=0/1/2、全等 key、比较器全反序不崩；打印 1e5/1e6 耗时与 `qsort` 对照（这就是 K2 的对照组数据）。
**commit**：`feat(sort): 手写堆排序/快排与多关键字排序策略`

### C3 · 距离矩阵 + 路线展开（D7–D8，5h）— K9 配套
- `build_distance_matrix`：对 `targets[0..n-1]` 各跑一次 `dijkstra_dist`（`use_time` 时用 `dijkstra_time`），填 `mat[i*n+j]`；n 通常 ≤ 10；
- 不可达填 `INF`（`1e18`），TSP 侧遇到 `INF` 要能判无解（返回 `<0`）；
- `tsp_expand_route`：按 `order` 逐段 `dijkstra + path_reconstruct`，把各段拼成**一条合并 `Path`**（相邻段重复的中间顶点要去重，边数 = 顶点数 − 1，`total_dist/time` 累加）；
- 复杂度 O(n·(V+E) log V)；调用方缓存矩阵，别每点一次按钮就重跑。

**验收**：`mat[i*n+i]==0`；对称性 `mat[i*n+j]==mat[j*n+i]`（无向数据时）；合并 `Path` 的总长 == `Σ mat[order[k]][order[(k+1)%n]]`（误差 < 1e-6）；不可达目标返回 `<0` 且不崩。
**commit**：`feat(tsp): 距离矩阵构建与访问序列的路线展开`
**D8 动作（关键）**：push + 通知 B「`mat` 可吃，分支限界可以开工」。

### C4 · 场所查询（D9–D10，5h）— K10
- 一次 `dijkstra_dist(g, src, ...)`（`use_time` 用 `dijkstra_time`）得全图路径距离；
- 遍历 `cand_vids`（来自类别索引；`NULL` 时退化为全图扫描，仅测试用）；过滤 `dist <= radius`；
- 用 `sort_items`（`SORT_DIST_ASC`）排序后取前 `k` 个（或直接用小顶堆取 k，两者都行，说明复杂度）→ 输出 `NearbyItem{vid, dist, time}` 升序；
- `time` **必须来自 `dijkstra_time`**（或另一种权重的 Dijkstra 结果），**不能拿直线距离折算**；
- 复杂度 O((V+E) log V + |C| log k)；注意 `src` 本身不算"附近设施"（或按 `dist==0` 自然排在第一，接口约定写清）。

**验收**：手工图"直线 80 m 但绕路 400 m"——结果按 400 m 排后面（这是 p14"不能根据直线距离"的硬证据，需截图/表进报告）；`k > 候选数` 返回实际条数；`radius=0`、`cand_vids` 空不崩；`use_time=1` 时按时间升序而非距离。
**commit**：`feat(query): 按路径距离的附近设施查询`

### C5 · TSP 最近邻 + 2-opt（D10–D11，7h）— K9 近似
- 只吃 `mat`，**不要把 `Graph` 传进来**（纯函数好测），也**不要自己求最短路**；
- `tour_length`：按 `(i+1)%n` 闭合累加；
- `tsp_nearest_neighbor`：从 `start` 每步选最近的未访问点，最后回 `start`；O(n²)；
- `tsp_2opt`：反复尝试翻转 `order[i..j]`（`1<=i<j<=n-1`），有改进就接受，直到一轮无改进或迭代上限（2000）；**注意回路是闭合的**——增量公式要按"跨首尾的边"成立，别照搬开放路径版；
- `order` 就地修改；调用方先拷一份 NN 结果，方便对比"改善前 / 改善后"；
- 复杂度：一次扫描 O(n²)，整体 O(迭代 × n²)。

**验收**：n=10 随机矩阵 `2-opt ≤ 最近邻`；`order` 是合法排列且 `order[0]==start`；n=5/6/7 与 B 的分支限界一致（2-opt 允许更大，但不超过其 1.2 倍）；n≥12 时 2-opt 明显优于 NN 且耗时 < 1 s；**四方对照（全排列 / 分支限界 / 2-opt / NN）数据交给报告**。
**commit**：`feat(tsp): 最近邻构造 + 2-opt 途程改善`
**D11 动作**：push + 通知 B「`tsp.h` 全部可用」+ 多点页可接。

### C6 · 对拍与边界（D12，3h）
- 压缩：Huffman 与"不压缩直接存"往返一致；排序：与 `qsort` 对照；矩阵：与逐对 Dijkstra 手算一致；场所：与"全扫描 + 排序"结果集合一致；TSP：与全排列（n≤7）、与 B 的分支限界比对；
- 边界：起点=终点、不可达、单点图、空候选、`n=1/2`、全零矩阵、镜像对称矩阵（2-opt 易在这里死循环）。

**commit**：`test(query): 与朴素实现的对拍与边界`

### C7 · 模块设计说明（D13，3h）
`document/模块设计-C.md`：Huffman 树/码表/位流格式、为什么无损、压缩率数据；**堆排序/快排的思想与复杂度、为什么用一次排序 + 比较器**；距离矩阵为什么是 n 次 Dijkstra；场所查询为什么必须路径距离、复杂度；**2-opt 的邻域、增量公式、为什么局部最优 ≠ 全局最优、与分支限界/全排列的复杂度对照表**。

**commit**：`docs(design): 压缩/排序/场所查询/TSP 模块设计说明`

---

## 5. C 的时间怎么排（C 同时背着 `C-AI工作与数据.md` 的 81 h AI 工作）

C 的 4 个模块被刻意设计成**按依赖分成三段**，能塞进 C 的空档：

- **D1–D6（纯函数段，不依赖任何人）**：`compress.c`（D2–D4，8 h）与 `sort.c`（D5–D6，4 h）。输入是字节流/数组，放"等 AI 出稿、等编译、等导入跑完"的碎片时间写完；
- **D7–D8（依赖 A 的 dijkstra）**：`tsp.c` 的矩阵与展开（5 h）。A 在 D4 交 `dijkstra_*`，正好接上；
- **D9–D11（必须预留）**：`nearby.c`（5 h）与 `tsp.c` 的 NN+2-opt（7 h）。这两天 AI 线的 U4/U5 界面也在这，**能交给 AI 的代码先让 AI 出、C 只 review**。

**如果 D8 时 A 落后**：按 `00-三人节点总表.md` §5 砍范围（先砍 AIGC，再砍 B 的分支限界），**不要再往 C 身上加活**。

---

## 6. 答辩 C 要能讲清的 5 件事

1. **Huffman 为什么无损**：前缀码、码表从哪来（自包含头）、位流怎么对齐、单字符退化怎么处理、压缩率怎么算。
2. **排序为什么自己写**：堆排序 vs 快排的最坏/平均复杂度、为什么同键按 id 升序、为什么"一次排序 + 比较器"能实现 p18 要求的"不同关键字不同排序策略"。
3. **场所查询为什么不能用直线距离**：举手工图"直线 80 m、路径 400 m"；`cand_vids` 为什么要外部传入（靠类别索引缩小候选，避免全图扫描）。
4. **TSP 的三类方法怎么分工**：n! 撑不住（10 点 362.88 万条）、最近邻的贪心陷阱、2-opt 的邻域与局部最优、分支限界为什么只敢 n≤8；距离矩阵为什么是 n 次 Dijkstra。
5. **压缩 vs 排序 vs 图算法的取舍**：为什么 Huffman 对短日记收益有限仍要做（p16 明确要求），以及 zlib 对照数据的差距来自哪里（LZ77 的重复串匹配 vs Huffman 的字节频率）。

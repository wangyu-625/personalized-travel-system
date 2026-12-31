# 成员 A · 图 · 堆 · Dijkstra · 分层状态图 · TSP 近似

> 版本 **v7.0**（2026-12-31，**最终期限 1 月 6 日**）。三人分工清单 · 成员 A 的任务书。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`B-哈希-检索-TopK.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：**D1 = 1 月 1 日，D6 = 1 月 6 日（最终交付）**。分支：`feature/algo-graph`。
> **工时**：净算法 **35 h**（含 K9 最近邻+2-opt 7 h）+ 对拍 4 h + 基线 2 h + 设计 4 h = **45 h**；另加 `graph_io` 3 h + 计时框架 3 h + 交叉验收/golden 5 h = **56 h**。
> **A 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**；另接的 `graph_io` 与计时框架也是纯 C。界面（Qt）、SQLite 建表/CRUD、文档初稿、打包都由 C 用 AI 产出——A **不写一行 Qt**。
> **v7.0 变化（6 天工期）**：① 新增 **A6 TSP 最近邻 + 2-opt**（原属 C，7 h）——解 `mat` 由 C 的 `tsp.c` 给出；② 新增 **A10 `graph_io`**（原属 C，3 h，A 自己的 `Graph` 自己加载最顺）；③ 新增 **A11 计时框架**（原属 C，3 h）；④ **A12 交叉验收/golden 压到 5 h（D5–D6）**；⑤ 所有完成日按 D1–D6 重排；⑥ 距离矩阵与路线展开仍归 C（`tsp.h`），A 只写 `tsp_approx.h`。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-graph` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(sp): Dijkstra 最短距离（手写堆）`；禁止 `更新`/`wip` 进 main |
| push | **每天 21:00 前 push 一次自己的分支** |
| PR | 门禁：D1 契约冻结、D5 → v0.2、D6 → v1.0；由另两人之一 review |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::priority_queue`、`std::vector` 做图、`std::sort`、`qsort`、Boost、任何图算法库；**这些模块必须 A 自己敲**，AI 只能帮 A 查错/解释报错，不能整段生成后粘贴；每段代码要能在答辩时讲清 |

---

## 1. A 的职责与文件

**A 负责 K6 / K7 / K8 / K9 近似（对照 `01-核心算法清单.md` 的编号）**：有向图建模（S1）、二叉堆（S2）、Dijkstra 距离与时间策略（K7）、路径重构、分层状态图多交通（K8）、TSP 最近邻与 2-opt（K9 近似）；另接 `graph_io`（SQLite → `Graph`）、计时框架、交叉验收/golden。

**独占文件（别人不改，A 也别改别人的）**：

```
include/types.h        include/graph.h      include/heap.h     include/sp.h
include/tsp_approx.h   include/graph_io.h
src/core/graph.c       src/core/heap.c      src/core/shortest_path.c
src/core/tsp_approx.c  src/core/graph_io.c
tests/test_heap.c      tests/test_sp.c      tests/test_tsp_approx.c
tests/bench_harness.c
document/模块设计-A.md   document/验收记录-A.md
```

**不在 A 名下的相关文件**：
- `tsp.c` / `tsp.h` = 距离矩阵 + 路线展开 + `tour_length` → **C**；
- `tsp_exact.c`（分支限界）→ **v7.0 已砍**；
- `compress.c` / `nearby.c` → **C**；`index.c` / `text_search.c` / `topk.c` / `sort.c` → **B**；`import_to_sqlite.c` → **B**。

**A 会用到别人给的东西**：
- C 的 `CMakeLists.txt`（D1）把 A 的 `.c` 加进 `algo_core`；
- B 的 `include/sort.h`（D4）——A 的测试/golden 若要与界面排序一致时用；
- C 的 `include/tsp.h` 的 `build_distance_matrix`（D4）——A 的 TSP 近似只吃 `mat`，**不建图、不碰 `Graph`**。

**谁在等 A**：
- **B 的 K1（Top-K）等 A 的 `heap.h`（D2）**——不许 B 自己再写一个堆；
- **B 的 `tsp_exact` 已砍**，不再等矩阵；
- **C 的 `tsp.c`（矩阵，D4）、`nearby.c`（D5）等 A 的 `dijkstra_dist / dijkstra_time`（D3）与 `path_reconstruct`（D3）**；
- **C 的导航页（D5）等 A 的分层状态图（D4）与 TSP 近似（D5）**；
- 全组等 A 的 `types.h`（**D1 当天不推 = 三人停摆**）。

所以 `heap.h`、`sp.h`、`tsp_approx.h` 的签名 **D1 定完不许再改**；`dijkstra_dist/time` 的签名 D1 就写进 `sp.h`。

---

## 2. 接口契约（D1 冻结，B / C 依赖它们）

```c
/* ============ include/types.h ============ */
#ifndef TYPES_H
#define TYPES_H
#include <stddef.h>

#define MODE_WALK    0
#define MODE_BICYCLE 1
#define MODE_EBIKE   2
#define MODE_COUNT   3

/* 前向星有向图（扁平数组，无指针链表） */
typedef struct {
    int site_id;
    int n, m, cap_m;
    int *head;              /* [n] 每个顶点第一条边下标，-1 表示无边 */
    int *to;                /* [m] 边终点：0..n-1 局部下标 */
    int *next;              /* [m] 同起点的下一条边 */
    double *wlen;           /* [m] 长度（米） */
    double *wtime;          /* [m] 基础时间 = wlen / ideal_speed（秒） */
    unsigned char *modes;   /* [m] 位掩码 bit0 步行 / bit1 自行车 / bit2 电瓶车 */
    int *eid;               /* [m] 数据库原始边 id */
    double *vx, *vy;        /* [n] 米制局部坐标 */
    int *vtype;             /* [n] 0 路口 1 建筑 2 设施 3 出入口 */
} Graph;

/* 一次规划结果，交给 C 转成 QVector<PathPoint> */
typedef struct {
    int *vids; int *eids; int len;
    double total_dist;      /* 米 */
    double total_time;      /* 秒（按查询时刻拥挤度） */
} Path;
#endif
```

```c
/* ============ include/graph.h ============ */
Graph *graph_create(int site_id, int n_vertex, int n_edge_cap);
void   graph_free(Graph *g);
int    graph_add_edge(Graph *g, int u, int v, double length,
                      double ideal_speed, unsigned char modes, int eid); /* 0 成功 */
double graph_congestion(const Graph *g, int edge_idx, int hour);          /* ∈ (0,1] */
double graph_edge_time(const Graph *g, int edge_idx, int hour);           /* 秒 */
int    graph_edge_allowed(const Graph *g, int edge_idx, int mode);        /* 0/1 */

/* ============ include/heap.h ============ */
typedef struct { int id; double key; } HeapNode;
typedef struct Heap Heap;
Heap *heap_create(int cap);
void  heap_free(Heap *h);
int   heap_push(Heap *h, int id, double key);
int   heap_pop(Heap *h, HeapNode *out);
int   heap_replace_root(Heap *h, int id, double key);
int   heap_size(const Heap *h);

/* ============ include/sp.h ============ */
int  dijkstra_dist(const Graph *g, int src, double *dist, int *prev_v, int *prev_e);
int  dijkstra_time(const Graph *g, int src, int hour, double *dist, int *prev_v, int *prev_e);
int  dijkstra_multimodal(const Graph *g, int src, int hour, double *dist, int *prev_state);
     /* 状态号 s = v * MODE_COUNT + mode；dist/prev_state 长度 = n * MODE_COUNT，调用方分配 */
int  path_reconstruct(const Graph *g, const int *prev_v, const int *prev_e,
                      int src, int dst, Path *out);   /* out 由本函数分配 vids/eids */
void path_free(Path *p);
```

```c
/* ============ include/tsp_approx.h（v7.0：从 C 的 tsp.h 拆出，归 A） ============ */
#ifndef TSP_APPROX_H
#define TSP_APPROX_H
/* 闭合回路长度（order 长度 n，按 (i+1)%n 闭合） */
double tour_length(const double *mat, int n, const int *order);
/* 最近邻点法：order 长度 n，order[0]==start */
int    tsp_nearest_neighbor(const double *mat, int n, int start, int *order);
/* 2-opt 途程改善：就地修改 order，*out_len 输出改进后回路长度 */
int    tsp_2opt(const double *mat, int n, int *order, double *out_len);
#endif
```

```c
/* ============ include/graph_io.h（v7.0：从 C 的 AI 线转给 A） ============ */
#ifndef GRAPH_IO_H
#define GRAPH_IO_H
#include "types.h"
/* 从 SQLite 读 site_id 的顶点与边，建 id->idx 映射，逐边 graph_add_edge；
   成功返回 0，并在 *out 写出（由调用方 graph_free） */
int graph_load_from_db(void *sqlite3_db, int site_id, Graph **out);
#endif
```

> `prev_v/prev_e` 允许传 `NULL`（只求距离时）。`dijkstra_multimodal` 只输出状态层的 `prev_state`，换乘点的判定规则见 §4 A5。

**统一约定**（写进 A 每个函数的头注释里）：
1. 长度 **米**、时间 **秒**、坐标 **米**；
2. 返回 `int`：`>=0` 成功，`<0` 失败（不可达 / 参数非法）；
3. 输出数组由**调用方分配**（`dist`/`prev_*` 长度 = `g->n`、多交通 = `g->n * MODE_COUNT`）；只有 `Path.vids/eids` 由 `path_reconstruct` 分配，调用方 `path_free`。

---

## 3. 任务总览（12 项 / 56 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| A1 | S1 + K6 | `types.h` + 前向星有向图 | `types.h`、`graph.h`、`graph.c` | 6h | **D1** | — |
| A2 | S2 | 手写二叉最小堆 | `heap.h`、`heap.c`、`tests/test_heap.c` | 4h | **D2** | A1 |
| A3 | K7 | Dijkstra 距离 + 时间 + 拥挤度函数 | `graph.c`、`shortest_path.c`、`tests/test_sp.c` | 8h | **D3** | A2 |
| A4 | K7 配套 | 路径重构 `Path` | `shortest_path.c` | 2h | **D3** | A3 |
| A5 | K8 | 分层状态图多交通最短时间 | `shortest_path.c` | 8h | **D4** | A3、A4 |
| A6 | K9 近似 | TSP 最近邻 + 2-opt（吃 C 的 `mat`） | `tsp_approx.h`、`tsp_approx.c`、`tests/test_tsp_approx.c` | 7h | **D5** | C2（`mat`，D4） |
| A7 | — | 对拍测试收尾 + 边界用例 | `tests/test_sp.c`、`tests/test_tsp_approx.c` | 4h | D5–D6 | A1–A6 |
| A8 | 对照组 | 暴力基线（Floyd + 全排列 TSP） | `experiments/baseline/{floyd,tsp_perm}.c` | 2h | D5 | A4 |
| A9 | — | 模块设计说明 | `document/模块设计-A.md` | 4h | **D6** | A7 |
| A10 | — | `graph_io`：SQLite → 前向星加载（原 C 的 AI 线） | `graph_io.h`、`graph_io.c` | 3h | **D3** | A1、B9 导入 |
| A11 | — | 计时框架 + 对比数据表（原 C 的 T2） | `tests/bench_harness.c` | 3h | D5–D6 | A3–A6 |
| A12 | — | 交叉验收界面 + golden 回归（D5–D6） | `tests/golden/`、`document/验收记录-A.md` | 5h | **D6** | D5 演示 |

> **净算法 35 h**（A1–A6：6+4+8+2+8+7），加测试 4 h、基线 2 h、文档 4 h = **45 h**，再加 A10–A12 共 11 h = **56 h**。
> **没有缓冲日**：D1–D4 每天都有硬交付；D5 必须交 A6 + A7 + A8；D6 只留文档、计时、验收与打包验证。
> **A1 若 D1 没推，全组三人停摆**（B 的 Top-K、C 的矩阵与场所查询全要 `types.h`/`heap.h`/`dijkstra_*`）。
> **A8 说明**：`src/core` 里 A 只写 Dijkstra/分层图/TSP 近似；Floyd 与全排列放 `experiments/baseline/`，只作对照、不进业务。

---

## 4. 逐任务说明

### A1 · `types.h` + 前向星图（D1，6h）— S1 / K6
- `graph_create` 按 `n_edge_cap`（建议 `8*n`，不足则 `realloc` 翻倍）分配边数组；`graph_add_edge` 做 `u,v ∈ [0,n)` 检查；
- 遍历：`for (int e = g->head[u]; e != -1; e = g->next[e])`；
- `graph_free` 逐字段 free 再 free 结构体；`g->m` 为实际边数。

**验收**：5 顶点 6 边小图打印每个顶点的出边与手算一致；ASan 无泄漏。
**commit**：`feat(graph): 前向星有向图与增删边`
**D1 动作**：push → 群里喊「`types.h` / `graph.h` / `heap.h` / `sp.h` / `tsp_approx.h` 签名冻结，B 请对照写 topk/sort，C 请对照写矩阵与 nearby」→ **当天 PR 合 main**。

### A2 · 手写二叉最小堆（D2，4h）— S2
- 0 下标数组堆，`push` 上浮、`pop` 尾换顶+下沉、`replace_root` 换顶再下沉，均 **O(log n)**；
- `key` 相等按 `id` 小者优先（结果确定，便于对拍）。

**验收**：1 万随机 `(id,key)` 的 `pop` 序列 == `qsort` 升序（此处允许 `qsort` 作对照）；无泄漏。
**commit**：`feat(heap): 手写二叉最小堆 push/pop/replace_root`
**D2 动作**：push + 通知 B「heap 可用，Top-K 与 sort 可开工」。

### A3 · Dijkstra（距离 / 时间）+ 拥挤度（D2–D3，8h）— K7
- `dist` 初值 `INF`，`visited[]` 用 `char`，堆里存 `(vid, d)`，弹出时 `d > dist[vid]` 跳过（惰性删除）；复杂度 O((V+E) log V)；
- **不要**用每轮线性找最小（那是 O(V²) 版本，只许写在 `tests/` 做对照）；
- `graph_congestion` 分段：早高峰 7–9 点 0.55、晚高峰 17–19 点 0.6、平峰 0.9、夜间 1.0，再按 `road_type` 微调；时间紧**不做插值**（写进"改进"）；
- `dijkstra_time` 与 `dijkstra_dist` 只差边权：抽一个静态 `run_dijkstra(g, src, hour, use_time, ...)` 复用；
- 时间权重 `wtime / congestion(hour)`。

**验收**：小图手算一致；50 个随机图上与朴素 O(V²) 版本 `dist` 完全一致；`hour=8` 与 `hour=14` 结果不同且高峰更慢。
**commit**：`feat(sp): Dijkstra 最短距离（手写堆）` + `feat(sp): 时间权重、拥挤度函数与出发时刻`
**D3 动作**：push + 通知 C「`dijkstra_dist/time` 可用，矩阵与场所查询可以开工」。

### A4 · 路径重构（D3，2h）— K7 配套
- 由 `prev_v/prev_e` 回溯到 `src` 后反转；`total_dist` 累加 `wlen`、`total_time` 按 `edge_time` 累加（额外提供 `path_reconstruct_at(g, prev_v, prev_e, src, dst, hour, &out)`）；
- `src == dst` → `len==1`、无边；不可达返回 `<0` 且不破坏 `out`。

**验收**：`Σ wlen[eids] == total_dist`（误差 < 1e-6）；`len == 顶点数`。
**commit**：`feat(sp): 路径重构 Path{vids,eids}`
**D3 动作**：push + 通知 C「单点路径可接导航页」。

### A5 · 分层状态图多交通（D4 上午到晚上，8h）— K8
- **不显式建 3 倍图**：状态 `s = v*MODE_COUNT + mode`，状态数 `n*MODE_COUNT`；
- 同层转移：`if (modes[e] & (1<<mode)) relax( (u,mode) → (v,mode) )`；
- **换乘边**：同顶点 `(u, mode1) → (u, mode2)`：步行↔自行车代价 0（p13「默认自行车在校区任何地点都有」）；步行↔电瓶车代价 0（p13「默认上车即走」，路线固定的含义是电瓶车**只能走**固定的电瓶车线路边）——为什么都取 0 要在设计说明里写清；
- 起点 `src*MODE_COUNT + MODE_WALK`；终点取 `dst*MODE_COUNT + mode` 中最小；
- 电瓶车固定线路：只允许 `modes` 含 bit2 的边走该模式（数据侧对 `road_type == EBUS_LINE` 的边打位，见 `SCHEMA.md`）；
- C 的导航页要区分换乘点 → A 提供 `prev_state` 就够（相邻两状态 `s/MODE_COUNT` 变化即换乘）。

**验收**：① 纯步行层结果 == `dijkstra_time`；② 混合时间 ≤ 纯步行；③ 自行车道不连通时该模式不可达而不是给错路；④ 路径里出现至少一次 mode 变化。
**commit**：`feat(sp): 分层状态图多交通方式最短时间`
**D4 动作**：push + 通知 C「多交通可接导航页」。

### A6 · TSP 最近邻 + 2-opt（D4–D5，7h）— K9 近似
- 只吃 `mat`（C 的 `build_distance_matrix`，n×n 行主序，D4 交），**不要把 `Graph` 传进来**，也**不要自己求最短路**；
- `tour_length`：按 `(i+1)%n` 闭合累加；
- `tsp_nearest_neighbor`：从 `start` 每步选最近的未访问点，最后回 `start`；O(n²)；
- `tsp_2opt`：反复尝试翻转 `order[i..j]`（`1<=i<j<=n-1`），有改进就接受，直到一轮无改进或迭代上限（2000）；**注意回路闭合**——增量公式要按"跨首尾的边"成立；
- `order` 就地修改；调用方先拷一份 NN 结果，方便对比"改善前 / 改善后"。

**验收**：n=10 随机矩阵 `2-opt ≤ 最近邻`；`order` 是合法排列且 `order[0]==start`；n=5/6/7 与全排列一致（误差 < 1e-9）；n≥12 时 2-opt 明显优于 NN 且耗时 < 1 s；**三方对照（全排列 / 2-opt / NN）数据交给报告**。
**commit**：`feat(tsp): 最近邻构造 + 2-opt 途程改善`
**D5 动作**：push + 通知 C「`tsp_approx.h` 可用，导航页多点模式可接」。

### A7 · 对拍测试收尾（D5–D6，4h）
- 每个函数的最小对拍 + 边界：空图 / 单点图 / 不可达 / 平局 / 负权（不应出现）/ `hour` 越界 / `n=1,2,3`；
- 测试可执行文件用 `assert` + 打印失败行号；`tests/out/*.log` 留着。

**commit**：`test(sp): 边界用例与朴素实现对拍`

### A8 · 暴力基线（D5，2h，放 `experiments/baseline/`）
- `floyd.c`（O(V³) 全源最短路）、`tsp_perm.c`（n! 全排列枚举）；
- 只作对照：目录独立、文件头写明"仅对照，不进业务"；
- 产出表：同图同规模下 `Floyd vs Dijkstra`、`全排列 vs 最近邻 / 2-opt` 的耗时与解质量。

**commit**：`test(baseline): Floyd 与全排列 TSP 对照实现`

### A9 · 模块设计说明（D6，4h）
`document/模块设计-A.md`：前向星布局图；每个算法的**思想 / 伪码 / 复杂度 / 选型理由 / 与替代方案对比**（为何堆、为何不建 3 倍图、为何两种权重共用一次 Dijkstra、2-opt 的邻域与局部最优）；A 跑的对比数据（与 A11 的计时框架对齐）。

**commit**：`docs(design): 图与路径模块设计说明`

### A10 · `graph_io`（D3，3h，原 C 的 S5）
- `int graph_load_from_db(void *db, int site_id, Graph **out)`：`SELECT` 该 site 的顶点与边 → 建 `id → 0..n-1` 的映射（数据库 id 稀疏，不能直接当数组下标）→ 逐边 `graph_add_edge`；
- 边方向：库里一条有向边=`一条记录`（双向路已拆两条），`modes/length/ideal_speed` 直接传；
- 失败（site 不存在、边端点悬空）返回 `<0` 并释放半成品。

**验收**：载入 `site_000`，`n/m` 与 `SELECT count(*)` 一致；空 site 不崩。
**commit**：`feat(io): SQLite 图加载到前向星`
**D3 动作**：push + 通知 C「真实图可加载，界面可接真实 site」。

### A11 · 计时框架 + 对比数据（D5–D6，3h，原 C 的 T2）
- `bench_harness.c`（纯 C）：`clock_gettime`（或 `QueryPerformanceCounter`）、每组 5 次取中位数、输出 CSV 到 `tests/out/`；
- 只跑 4 张必要对比表：Top-K vs `qsort`、Dijkstra vs Floyd、TSP 三方、Huffman vs zlib（zlib 由 C 的 T1 给）；
- 不做图美化，**表格数字进报告**即可。

**commit**：`test(bench): 计时框架与对比数据`

### A12 · 交叉验收 + golden 回归（D5–D6，5h）

> "验收界面的人不能是写界面的人"，C 不得自审；6 天工期下压到 5 h，只在 D5 演示后与 D6 上午各做一轮。

| 时间 | 做什么 | 验收动作（可打勾） |
|---|---|---|
| D5 晚 | **交叉验收 C 生成的界面**（按 `C-AI工作与数据.md` §1.3 验收表逐条点） | 推荐页：候选数→Top-10 条数对、三策略首位不同；导航页：同一对起终点切"距离/时间/多交通"三个数字**互不相同**，改出发时刻路径会变，多点模式闭环且换乘有标注；场所页：表头写「路径距离（米）」、升序、与导航页距离一致；日记页：新建后立刻可查、重复打开 `views` 递增、同一用户重复评分不重复计数 |
| D6 上午 | **补 `tests/golden/` 一键回归** | 至少 6 个固定用例：直线 80 m 但绕路 400 m；早高峰拥堵改道；同名多值；结果内继续查询；n=6 时 NN / 2-opt / 全排列三值关系成立；Huffman 往返逐字节相等 |
| D6 下午 | 把验收结论写成 `document/验收记录-A.md`（每条：现象 / 是否通过 / 谁修的） | 验收记录进 `document/`，答辩时作为"测试情况"附件 |

**发现 bug 的处理**：界面 bug 记给 C（C 用 AI 改），算法 bug 记给对应模块负责人；A 只记录、不代改别人的 `src/core/*.c`。
**commit**：`test(regression): golden 回归用例与界面验收记录`

---

## 5. 节奏与交付节点（D1–D6）

```
每天 09:30 站会 10 分钟：昨天 push 了什么、今天交哪条、卡在哪
每天 21:00 前收工：cmake --build 通过 → 跑自己的测试 → commit → push（feature/algo-graph）
D1  A1 完成 → push + 喊 B/C「types.h / graph.h / heap.h / sp.h / tsp_approx.h 签名冻结」
D2  A2 完成 → push + 通知 B「heap 可用，Top-K / sort 可写」；A3 开工
D3  A3 + A4 + A10 完成 → push + 通知 C「dijkstra / path 可用，矩阵与场所查询可开工；graph_io 可载真实 site」
D4  A5 完成 → push + 通知 C「多交通可接导航页」；等 C 的 mat（D4 晚）→ A6 开工
D5  A6 + A7(一半) + A8 完成 → push；晚：交叉验收界面（第 1 轮）
D6  A7 收尾 + A9 定稿 + A11 计时数据 + A12 golden/验收记录 + 干净机验 run.exe → 合 v1.0
```

---

## 6. 答辩 A 要能讲清的 5 件事

1. 为什么**前向星**而不是指针链表 / `vector<vector<Edge>>`：连续性、O(1) 加边、遍历缓存友好；与邻接矩阵的空间/时间对比。
2. Dijkstra 为什么必须配堆（对比 A 自己写的 O(V²) 版本）；惰性删除；为什么有负权就失效。
3. 分层状态图怎么把"多交通混合换乘"化归成最短路；状态数从 V 到 V×3 的代价；换乘代价取 0 为什么合理（p13 的"随处可取 / 上车即走"）。
4. 为什么**同一份 Dijkstra** 只换边权就能同时支持"最短距离"和"最短时间"，而"拥挤度随时间变化"只需把 `hour` 作为参数传入。
5. TSP 的近似与精确：最近邻的贪心陷阱、2-opt 的邻域与局部最优、n! 为何撑不住（10 点 362.88 万条）、为什么 6 天工期下只做近似（精确解放进"改进"）；结合 C 的场所查询讲**为什么不能按直线距离排序**（"直线 80 m、绕路 400 m"的图）。

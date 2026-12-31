# 成员 A · 图与路径（算法主力）

> 版本 v2.0（2026-12-31），取代《分工与提交计划.md》。三份清单中的第 1 份。
> 同目录另两份：`B-索引与存储.md`、`C-界面与集成.md`（含"数据前置"）。
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日，D19–D20 缓冲。分支：`feature/graph-algo`。总工时约 **68 h**（三人中算法最重、工程最轻）。

---

## 0. 通用规则（三份清单一致，照做即可）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/graph-algo` 提交；**永不直接 push 到 main** |
| commit | 一个任务一条 commit，格式 `type(scope): 说明`，如 `feat(sp): Dijkstra 最短距离（手写堆）`；禁止 `更新`/`aaa`/`wip` 进 main |
| push | **每天收工前必须 push 一次自己的分支**（不是里程碑才 push） |
| PR | 每周门禁：**D1 契约冻结**、**D5 → v0.1**、**D12 → v0.2**、**D18 → v1.0**；每次 PR 由另一人 review |
| 提交前 | `cmake --build` 必过；自己的小测试必过；不提交 `build/`、`*.db` 临时副本 |
| 红线 | 核心算法禁 `std::sort / priority_queue / unordered_map / vector 图结构 / Boost.Graph`；`networkx` 类库一个都不许引；zlib 只能做对比不参与业务 |

---

## 1. 角色定位与职责边界

**你负责整个"图"这块：数据结构 + 全部路径类算法 + 对应对比实验。** 你是全组的关键路径，因此你的原则是：**先让最小版本能跑，再优化、再对比**；任何算法都先在 5 顶点手工图上对拍，再上真实数据。

**你独占的文件**（别人不改，你也别改别人的）：

```
include/types.h          include/graph.h        include/sp.h         include/tsp.h
src/core/graph.c         src/core/heap.c        src/core/shortest_path.c
src/core/tsp.c           src/core/nearby.c      tests/test_heap.c
tests/test_sp.c          tests/test_tsp.c       tests/bench_graph.c
```

**你会消费别人的东西**：
- B 的 `data/schema.sql`、`src/core/graph_io.c`（SQLite → 前向星，`graph_load_from_db(site_id)`）；
- B 的 `src/core/index.c` 哈希表（可选：用于 `id→idx` 映射，也可自己写）；
- C 的 `CMakeLists.txt`（把你的 `.c` 加进 `algo_core` 静态库）。

---

## 2. 对外接口契约（你承诺给别人的东西，D1 必须冻结）

```c
/* ============ include/types.h ============ */
#ifndef TYPES_H
#define TYPES_H
#include <stddef.h>

#define MODE_WALK    0
#define MODE_BICYCLE 1
#define MODE_EBIKE   2
#define MODE_COUNT   3

/* 前向星有向图：全部扁平数组，无指针链表 */
typedef struct {
    int site_id;
    int n, m, cap_m;
    int *head;              /* [n]  每个顶点第一条边下标，-1 表示无边 */
    int *to;                /* [m]  边终点（0..n-1 局部下标） */
    int *next;              /* [m]  同起点下一条边 */
    double *wlen;           /* [m]  长度（米） */
    double *wtime;          /* [m]  基础时间 = wlen / ideal_speed（秒） */
    unsigned char *modes;   /* [m]  位掩码 bit0 步行 / bit1 自行车 / bit2 电瓶车 */
    int *eid;               /* [m]  原始边 id（回写数据库、展开路径用） */
    double *vx, *vy;        /* [n]  米制局部坐标（画图 + A* 启发式） */
    int *vtype;             /* [n]  0 路口 1 建筑 2 设施 3 出入口 */
} Graph;

/* 一次路径规划的结果，统一用它传回给 Service 层 */
typedef struct {
    int *vids;              /* 依次经过的顶点局部下标 */
    int *eids;              /* 依次经过的边下标，len = 顶点数 - 1 */
    int len;                /* 顶点个数 */
    double total_dist;      /* 米 */
    double total_time;      /* 秒（按查询时刻的拥挤度算） */
} Path;

typedef struct { int vid; double dist; double time; } NearbyItem;
#endif
```

```c
/* ============ include/graph.h ============ */
Graph *graph_create(int site_id, int n_vertex, int n_edge_cap);
void   graph_free(Graph *g);
int    graph_add_edge(Graph *g, int u, int v, double length,
                      double ideal_speed, unsigned char modes, int eid);
double graph_congestion(const Graph *g, int edge_idx, int hour); /* ∈ (0,1] 按时刻变化 */
double graph_edge_time(const Graph *g, int edge_idx, int hour);  /* 秒 */

/* ============ include/heap.h ============ */
typedef struct { int id; double key; } HeapNode;
typedef struct Heap Heap;
Heap *heap_create(int cap);
void  heap_free(Heap *h);
int   heap_push(Heap *h, int id, double key);
int   heap_pop(Heap *h, HeapNode *out);
int   heap_replace_root(Heap *h, int id, double key);
int   heap_size(const Heap *h);
int   heap_full(const Heap *h);

/* ============ include/sp.h ============ */
int  dijkstra_dist(const Graph *g, int src, double *dist, int *prev_v, int *prev_e);
int  dijkstra_time(const Graph *g, int src, int hour, double *dist, int *prev_v, int *prev_e);
int  astar_dist(const Graph *g, int src, int dst, int hour,
                double *dist, int *prev_v, int *prev_e, int *expanded);
int  dijkstra_multimodal(const Graph *g, int src, int hour,
                         double *dist, int *prev_state);   /* 状态号 = v * MODE_COUNT + mode */
int  path_reconstruct(const Graph *g, const int *prev_v, const int *prev_e,
                      int src, int dst, Path *out);
void path_free(Path *p);

/* ============ include/tsp.h ============ */
double tour_length(const double *mat, int n, const int *order);
int  tsp_nearest_neighbor(const double *mat, int n, int start, int *order);
int  tsp_2opt(const double *mat, int n, int *order, double *out_len);
int  tsp_branch_bound(const double *mat, int n, int *order, double *out_len); /* n<=8 */

/* ============ nearby.c ============ */
int nearby_query(const Graph *g, int src, int hour,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out);
```

**给 C 的使用约定**（写进你的函数注释里）：

1. 所有长度单位**米**，时间单位**秒**，坐标单位**米**（局部平面系）；
2. 返回 `int` 的函数：`>=0` 表示成功（或结果条数），`<0` 表示失败（如源点不可达、参数非法）；
3. `dist`、`prev_*` 数组由**调用方分配**（长度 = `g->n`），函数内部不 `malloc` 大数组；`Path` 内部由 `path_reconstruct` 分配、调用方用 `path_free` 释放；
4. `dijkstra_multimodal` 的输出数组长度是 `g->n * MODE_COUNT`，调用方也按这个长度分配。

---

## 3. 任务总览（12 项 / 68 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| A0 | 公共类型 + 前向星图 | `types.h`、`graph.h`、`graph.c` | 6h | D1 | — |
| A1 | 手写二叉最小堆 | `heap.h`、`heap.c`、`tests/test_heap.c` | 4h | D2 | A0 |
| A2 | Dijkstra（距离权重） | `shortest_path.c`、`tests/test_sp.c` | 6h | D3 | A1 |
| A3 | 时间权重 + 拥挤度函数 | `graph.c`、`shortest_path.c` | 5h | D4 | A2 |
| A4 | A* 启发式 + 扩展节点计数 | `shortest_path.c` | 4h | D5 | A3 |
| A5 | 路径重构 `Path` | `shortest_path.c` | 3h | D5 | A2 |
| A6 | 分层状态图多交通方式 | `shortest_path.c` | 8h | D7 | A3、A5 |
| A7 | TSP 最近邻 + 2-opt | `tsp.c`、`tests/test_tsp.c` | 8h | D9 | A5 |
| A9 | 场所查询：路径距离 Top-K | `nearby.c` | 6h | D10 | A5、A1 |
| A8 | TSP 分支限界精确解（n≤8） | `tsp.c` | 7h | D11 | A7 |
| A10 | 图类算法对比实验 | `tests/bench_graph.c` | 6h | D12 | A2–A9 |
| A11 | 模块设计说明（报告用） | `document/模块设计-A.md` | 5h | D14 | A10 |

> 缓冲日：D6、D8、D13。A5 若卡住，A6 最多推迟 1 天（C 的导航页已改为 D10 接入）。
> **A9 排在 A8 前面**，因为 C 的场所查询页 D11 要接，而分支限界只有报告用。

---

## 4. 逐任务说明

### A0 · 公共类型 + 前向星图（D1，6h）
**目标**：三人共用的 `types.h` 一次定死；图结构支持 O(1) 加边、O(V+E) 遍历与释放。

**实现要点**
- `graph_create` 先按 `n_edge_cap`（建议 8×n）分配边数组，`cap_m` 不够时 `realloc` 翻倍；
- `graph_add_edge` 做边界检查（`u、v ∈ [0,n)`），返回 `-1` 表示失败；
- 遍历：`for (int e = g->head[u]; e != -1; e = g->next[e])`；
- 所有字段一次 `free`（写一个 `graph_free`，内部逐字段 free 后 free 结构体）。

**验收**：5 顶点 6 边小图，打印每个顶点的全部出边，与手算一致；ASan/Valgrind 无泄漏、无越界。
**commit**：`feat(graph): 前向星有向图与增删边` + `feat(types): 冻结公共结构体与 Path`
**完成后动作**：**立刻 push + 在群里喊"types.h 冻结，请 A/B/C 各 review 一遍"**，当天开 PR 合 main（D1 门禁）。

**自测片段**
```c
Graph *g = graph_create(7, 5, 16);
graph_add_edge(g, 0, 1, 42.0, 1.2, 3, 1001);
/* 断言 head[0] != -1、to[head[0]] == 1、wtime 约 35.0 */
```

---

### A1 · 手写二叉最小堆（D2，4h）
**目标**：一个堆同时服务三处——Dijkstra 优先队列、Top-K（B 用）、场所查询取最近 k 个。

**实现要点**
- 数组实现 `HeapNode *a`（下标 0 为堆顶，子节点 2i+1 / 2i+2）；
- `heap_push`：尾部插入 + 上浮；`heap_pop`：堆顶与尾交换 + 下沉；
- `heap_replace_root`：只换堆顶值再下沉，**O(log k)**，这是 Top-K 增量更新的关键；
- 比较：`key` 小者优先；`key` 相等按 `id` 小者优先（保证结果确定性，方便对拍）。

**验收**：随机 1 万个 `(id, key)`，`pop` 序列 == `qsort` 后序列；`replace_root` 后仍满足堆序；ASan 无泄漏。
**commit**：`feat(heap): 手写二叉最小堆 push/pop/replace_root`

---

### A2 · Dijkstra 最短距离（D3，6h）
**目标**：`dijkstra_dist(g, src, dist[], prev_v[], prev_e[])` 给出到所有点的最短距离与路径前驱。

**实现要点**
- `dist` 初始 `INF`，`visited[]` 用 `char` 数组，堆里存 `(vid, d)`，弹出时若 `d > dist[vid]` 则跳过（惰性删除）；
- 复杂度 O((V+E) log V)，**不要**写成每轮线性找最小的 O(V²) 版本（报告里要对比，但正式实现必须用堆）；
- 只遍历 `g->head[]` 链，边权取 `g->wlen[e]`。

**验收**：5 顶点手工图与手算一致；随机生成 50 个图，与 O(V²) 朴素版本逐一对比 `dist` 完全一致；单源不可达点保持 `INF`。
**commit**：`feat(sp): Dijkstra 最短距离（手写堆）`

**注意**：`prev_v[src] = -1`，`prev_e[src] = -1`，否则 `path_reconstruct` 会死循环。

---

### A3 · 时间权重 + 拥挤度函数（D4，5h）
**目标**：满足 PPT「每条道路拥挤度 ≤ 1，真实速度 = 拥挤度 × 理想速度，拥挤度可随时间变化」。

**实现要点**
- `graph_congestion(g, e, hour)`：返回 ∈ (0,1] 的系数，按 `hour`（0–23）给分段函数，例如
  `早高峰 7–9 点 0.55、晚高峰 17–19 点 0.6、平峰 0.9、夜间 1.0`，再按 `road_type` 微调（主干道更堵）；
  为了平滑，可在整点前后做 ±1 小时的线性插值（加分项）；
- `graph_edge_time(g, e, hour) = g->wtime[e] / graph_congestion(g, e, hour)`；
- `dijkstra_time` 与 `dijkstra_dist` 仅边权取法不同，**复用同一份 Dijkstra 代码**（抽一个 `run_dijkstra(g, src, hour, use_time, ...)` 静态函数）。

**验收**：同一对起终点，`hour=8` 与 `hour=14` 的路线或耗时不同且方向合理（高峰更慢）；步行速度 1.2 m/s 时 42 m 边长耗时 ≈ 35 s（平峰）。
**commit**：`feat(sp): 时间权重、拥挤度函数与出发时刻`

---

### A4 · A* 启发式（D5，4h）
**目标**：报告要对比「Dijkstra vs A*」的扩展节点数，所以 A\* 必须统计 `expanded`。

**实现要点**
- `f = g_score + h`，`h` 用欧氏距离 `hypot(vx[u]-vx[dst], vy[u]-vy[dst]) / max_speed`；
- `max_speed` 取该图允许的最大理想速度（如电瓶车 6 m/s 或步行 1.2 m/s，按模式取），**h 必须可采纳**（不高估）否则结果错；
- 用同一个手写堆，`expanded++` 在每次真实出堆时加一；
- 返回 `expanded` 供 benchmark 统计。

**验收**：与 `dijkstra_dist` 在 20 个随机起终点上 `dist` 完全一致；`expanded` 普遍不大于 Dijkstra（否则检查 h 是否被高估）。
**commit**：`feat(sp): A* 启发式搜索并统计扩展节点数`

---

### A5 · 路径重构 `Path`（D5，3h）
**目标**：把 `prev_v/prev_e` 还原成顶点序列 + 边序列，并算出总距离、总时间。

**实现要点**
- 从 `dst` 沿 `prev_v` 回溯到 `src`，压入临时数组后**反转**；
- `eids[i]` 取 `prev_e[当前节点]`；`total_dist` 累加 `wlen`；`total_time` 用 `edge_time(hour)` 累加；
- `src == dst` 时 `len == 1`、无边；不可达返回 `-1` 且不写坏 `out`。

**验收**：任取一条路径，`Σ wlen[eids]` == `total_dist`（误差 < 1e-6）；`len = 顶点数`、`边数 = len-1`。
**commit**：`feat(sp): 路径重构 Path{vids,eids}`

**完成后动作**：D5 打 `v0.1` 前，把 `dijkstra_dist + path_reconstruct` 的**可运行示例**（`tests/demo_path.c` 打印 `A→B` 的顶点名与总距离）交给 C 接导航页。

---

### A6 · 分层状态图多交通方式（D7，8h）
**目标**：校园（步行/自行车，自行车只走自行车道）与景区（步行/电瓶车，电瓶车只走固定线路且上车即走）**允许混合换乘**的最短时间。

**实现要点**
- **不显式建 2 倍图**：把状态编号为 `s = v * MODE_COUNT + mode`，状态数 `n * MODE_COUNT`；
- 从状态 `(u, mode)` 出发：`while (e = head[u]) { if (modes[e] & (1<<mode)) relax(s -> v*MODE_COUNT+mode) }`；
- **换乘边**：同一顶点 `(u, mode1) -> (u, mode2)` 代价 0（步行↔自行车）或换乘耗时（步行↔电瓶车，如 60 秒候车）；只在允许该模式的图上生成；
- 从 `src*MODE_COUNT + MODE_WALK` 起步，**终点**是 `dst*MODE_COUNT + mode` 三者中的最小值；
- 输出 `dist[]`（长度 `n*MODE_COUNT`）与 `prev_state[]`；展开路径时按状态链走，同一顶点连续不同 mode 的跳转即为换乘点；
- 电瓶车线路的建模：`modes` 位为电瓶车的边即成网；若要"固定线路"，在 `road_type` 上区分，只允许 `road_type == EBUS_LINE` 的边走电瓶车（在 `graph_edge_allowed` 里判断）。

**验收**：① 纯步行图结果 == `dijkstra_time`；② 步行+自行车混合的 `total_time` < 纯步行；③ 自行车道不连通时自行车模式不可达而不是给错路；④ 路径中能看到换乘点（mode 变化）。
**commit**：`feat(sp): 分层状态图多交通方式最短时间`
**完成后动作**：通知 C「多交通可用」，并在 `document/模块设计-A.md` 里画一张「(顶点, 模式) 分层示意图」。

---

### A7 · TSP 最近邻 + 2-opt（D9，8h）
**目标**：从当前位置出发，参观 n 个目标后**回到起点**的近似最优回路。

**约定**：`mat` 是 n×n 的对称/非对称距离矩阵，**n 已包含起点**（即"n-1 个目标 + 1 个起点"）；`order` 长度 n，满足 `order[0] == start`，回路视为 `order[0] → order[1] → … → order[n-1] → order[0]`，`tour_length` 按此计算。

**实现要点**
- 距离矩阵 `mat` 由调用方（C/Service）用 n 次 `dijkstra_dist` 算好，你只吃矩阵（**不要把图传进来**，保持纯函数好测）；
- `tsp_nearest_neighbor`：从 `order[0]=start` 出发，每次选最近的未访问点填后续位置；
- `tsp_2opt`：对回路反复尝试翻转 `order[i..j]`（`1 <= i < j <= n-1`，不翻起点），有改进就接受，直到无改进或达到迭代上限（如 2000 次），返回新长度；
- `tsp_branch_bound`：见 A8，同样是"含起点"的 n 个点。

**验收**：n=10 随机矩阵，`2-opt 结果 <= 最近邻结果`，`order[0]==start` 且为 0..n-1 的排列；与暴力全排列（n≤7）比，2-opt 不超过暴力最优的 1.2 倍。
**commit**：`feat(tsp): 最近邻构造 + 2-opt 途程改善`

---

### A9 · 场所查询：路径距离 Top-K（D10，6h）
**目标**：以某顶点为源，在半径 `radius` 内按**路径距离**（不是直线距离！）升序返回最多 `k` 个设施。

**实现要点**
- 一次 `dijkstra_dist`（或 `dijkstra_time`）得到到所有点的距离；
- **候选集由调用方传入**（来自 B 的类别倒排索引，避免全图扫描）；你只负责：遍历 `cand_vids`、过滤 `dist <= radius`、用小顶堆或排序取前 `k` 个；
- 输出 `NearbyItem{vid, dist, time}`，`time` 用 `dijkstra_time` 或 `dist / speed(hour)` 折算；
- 复杂度 O((V+E)logV + |C| log k)。

**验收**：手工图上构造"直线近但绕路远"的例子，确认结果按绕路距离排序；`k` 大于候选数时返回实际条数；非法参数返回 `<0`。
**commit**：`feat(query): 按路径距离的附近设施查询`

---

### A8 · TSP 分支限界精确解（D11，7h）
**目标**：n ≤ 8 时给出精确最优回路，用于报告里算"近似比 = 2-opt 长度 / 精确长度"。

**实现要点**
- 状态：`(已访问集合 bitmask, 当前所在点, 当前长度)`，用简单数组或手写队列做 priority 搜索（不必用复杂结构，n≤8 规模很小）；
- 剪枝：`当前长度 + 最小出边下界 >= best_len` 则剪；`已访问 == 全` 时闭合回起点更新 `best`；
- 加上限保护（如扩展节点数 > 500 万就返回当前最好解并标记 `is_exact=0`）。

**验收**：n=5/6/7 与暴力全排列结果完全一致；n=8 单次 < 2 秒；对 20 组随机矩阵都满足 `精确 <= 2-opt <= 最近邻`。
**commit**：`feat(tsp): 分支限界精确解（n≤8）`

---

### A10 · 图类算法对比实验（D12，6h）
**目标**：出报告里图相关部分的**全部数据**（CSV + 一张图）。

**要跑的三组实验**（每组 3 档规模，如 V=50/200/1000 或 n=6/8/10）：

| 实验 | 对比 | 指标 |
|---|---|---|
| 最短路 | 朴素 O(V²) Dijkstra vs 堆 Dijkstra vs A\* | 耗时（ms）、扩展节点数、是否一致 |
| 多点路径 | 最近邻 vs 2-opt vs 分支限界 vs 暴力(仅 n≤7) | 回路长度、近似比、耗时 |
| 多交通 | 单层图（只步行）vs 分层状态图 | 是否支持换乘、总时间 |

**实现**：`tests/bench_graph.c`，用 `clock_gettime`（或 `QueryPerformanceCounter`）计时，重复 5 次取中位数；输出 `tests/out/bench_graph.csv`。
**验收**：CSV 有表头、每组 ≥3 行，报告里能直接贴表；数字可复现（重跑一致）。
**commit**：`test(bench): Dijkstra/A*/TSP 多交通对比实验输出 CSV`

---

### A11 · 模块设计说明（D13–D14，5h）
**产出**：`document/模块设计-A.md`，含：数据结构说明（题目要求的"数据结构说明与数据字典"中属于你的部分）、每个算法的**思想 / 伪代码 / 复杂度 / 为什么选它 / 与替代方案对比**、对比实验表格与结论。
**commit**：`docs(design): 图与路径模块设计说明`

---

## 5. 你的每日节奏与交付节点

```
每天 09:30 站会 10 分钟：昨天 push 了什么、今天要提交哪条、卡在哪
每天收工前：cmake --build 通过 → git commit → git push（到 feature/graph-algo）
每周门禁：
  D1  未来 (types.h + graph.c) → push → 开 PR「契约冻结」→ 合 main
  D5  单点路径 demo 可跑 → push → 每周 PR（v0.1）
  D12 全部算法 + benchmark CSV → push → 每周 PR（v0.2）
  D18 与全组一起打 v1.0
```

**你必须主动通知别人的三个时点**：D1（`types.h` 冻结）、D5（单点路径可用）、D7（多交通可用）、D10（场所查询可用）。

---

## 6. 答辩你必须能讲清的 5 件事

1. 为什么用**前向星**而不是 `vector<vector<Edge>>` 或指针链表？（连续内存、O(1) 加边、遍历缓存友好）
2. Dijkstra 为什么必须配堆、为什么需要惰性删除；A\* 的启发式**为什么可采纳**（欧氏距离/最大速度不高估）。
3. 分层状态图怎么把"多交通工具混合换乘"化归成最短路；状态数从 V 变成 V×3 的代价；换乘边为什么是 0 或候车时间。
4. TSP 为什么不能全排列（n=10 是 362.88 万条、n=12 是 4.79 亿条）；最近邻 + 2-opt 的复杂度；分支限界在小规模上的精确性与剪枝条件。
5. 场所查询为什么不能用直线距离——举你手工图里"直线 80 米、实际绕路 400 米"的例子。

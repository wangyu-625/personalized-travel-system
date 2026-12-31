# 成员 A · 图 · 堆 · Dijkstra · 分层状态图 · 距离矩阵

> 版本 v5.0（2026-12-31，算法再平衡）。三人分工清单 · 成员 A 的任务书。全文只用 A / B / C 三个角色名，不出现"你/我"。
> 同目录：`00-三人节点总表.md`（三人共读，先看它）、`B-哈希-检索-TopK.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-graph`。工时 **47 h**（算法净 35 h + 对拍测试 4 h + 模块设计 5 h + 对照基线 3 h）。
> **A 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**。数据、CMake、SQLite、界面、文档初稿、打包全部由 C 用 AI 产出并交给 A——A **不写一行 Qt、不碰 SQL**。
> **C 是谁**：C 是组长，同时兼两条线——AI 线（数据/工程/界面/工具/文档，81 h）与算法线（Huffman / A\* / 评分 / 场所查询 / TSP 启发式，40 h）。所以 **C 既是 A 的接口消费者，也是 `types.h` 的第二个阅读者**：A 的接口一改，C 第一个撞上。
> **v5.0 变化**：TSP 的两个算法块已从 A 移出——**最近邻 + 2-opt 归 C、分支限界归 B**；A 保留 `build_distance_matrix` 与 `tsp_expand_route`（矩阵与展开都在 A 的 `sp.h`/`shortest_path.c` 里）。A 的净算法工时 50 h → **35 h**。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-graph` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(sp): Dijkstra 最短距离（手写堆）`；禁止 `更新`/`wip` 进 main |
| push | **每天收工前 push 一次自己的分支** |
| PR | 每周门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0；由另两人之一 review |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::priority_queue`、`std::vector` 做图、`std::sort`、Boost、任何图算法库；**这些模块必须 A 自己敲，AI 只能帮 A 查错/解释报错，不能整段生成后粘贴**；每段代码要能在答辩时讲清 |

---

## 1. A 的职责与文件

**A 负责图的"地基 + 单点/换乘最短路"**：前向星图、手写堆、Dijkstra（距离/时间）、分层状态图多交通、路径重构、距离矩阵与路线展开。

**独占文件（别人不改，A 也别改别人的）**：

```
include/types.h        include/graph.h      include/heap.h     include/sp.h
src/core/graph.c       src/core/heap.c      src/core/shortest_path.c
tests/test_heap.c      tests/test_sp.c
document/模块设计-A.md
```

**v5.0 起不在 A 名下的文件**（避免重复实现，也避免 merge 冲突）：
- `tsp.c` / `tsp.h` = `tour_length` + 最近邻 + 2-opt → **C**；
- `tsp_exact.c` / `tsp_exact.h` = 分支限界 → **B**；
- `astar.c`、`nearby.c` → **C**。

**A 会用到别人给的东西**：
- C （AI 代做）的 `src/core/graph_io.c`：`graph_load_from_db(db, site_id, &g)` 把真实数据填进**A 的 `Graph`**，D5 给 A；
- C （AI 代做）的 `CMakeLists.txt`：把 A `.c` 加进 `algo_core`，D1 就有；
- **谁在等 A**：B 的 Top-K 等 A 的 `heap.h`（D2）；C 的 A\* 等 `heap.h`（D2）、`nearby.c` 等 `dijkstra_dist`（D4）；**C 的 TSP（D9 开工）与 B 的分支限界（D10 开工）都等 A 的 `build_distance_matrix`（D8）**——所以 `heap.h`、`sp.h` 的签名 **D1–D2 定完不许再改**，A6 的日期不许挪到 D8 之后。

---

## 2. 接口契约（D1 冻结，C / B 依赖它们）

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
int  build_distance_matrix(const Graph *g, const int *targets, int n, int hour,
                           int use_time, double *mat);  /* n×n 行主序，调用方分配 */
int  tsp_expand_route(const Graph *g, const int *order, int n, int hour,
                      int use_time, Path *out);         /* 展开成一条合并 Path */
```

> `include/tsp.h`（`tour_length` / `tsp_nearest_neighbor` / `tsp_2opt`）归 C，`include/tsp_exact.h`（`tsp_branch_bound`）归 B，见各自任务书；两份头都只吃 `mat`，**不认识 `Graph`**。

**统一约定**（写进 A 每个函数的头注释里）：
1. 长度 **米**、时间 **秒**、坐标 **米**；`order` 含起点（`order[0]==start`），尺寸 `n`，回路按 `order[0]→…→order[n-1]→order[0]`；
2. 返回 `int`：`>=0` 成功，`<0` 失败（源不可达/参数非法）；
3. 输出数组由**调用方分配**（`dist`/`prev_*` 长度 = `g->n`、`mat` 长度 = `n*n`）；只有 `Path.vids/eids` 由 `path_reconstruct` / `tsp_expand_route` 分配，调用方 `path_free`。

---

## 3. 任务总览（9 项 / 47 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| A1 | `types.h` + 前向星图 | `types.h`、`graph.h`、`graph.c` | 6h | **D1** | — |
| A2 | 手写二叉最小堆 | `heap.h`、`heap.c`、`tests/test_heap.c` | 4h | D2 | A1 |
| A3 | Dijkstra 距离 + 时间 + 拥挤度 | `graph.c`、`shortest_path.c`、`tests/test_sp.c` | 9h | D4 | A2 |
| A4 | 路径重构 `Path` | `shortest_path.c` | 3h | D5 | A3 |
| A5 | 分层状态图多交通 | `shortest_path.c` | 8h | D7 | A3、A4 |
| A6 | 距离矩阵 + 路线展开 | `shortest_path.c` | 5h | **D8** | A4 |
| A7 | 对拍测试收尾 + 边界用例 | `tests/test_sp.c` | 4h | D12 | A1–A6 |
| A8 | 模块设计说明 | `document/模块设计-A.md` | 5h | D14 | A7 |
| A9 | 暴力基线（Floyd + 全排列 TSP） | `experiments/baseline/{floyd,tsp_perm}.c` | 3h | D9 | A4 |

> **净算法工时 35 h**（A1–A6），加测试 4 h、文档 5 h、基线 3 h = **47 h**。缓冲日 D3、D6、D10–D11、D13。
> **A1 若 D1 没推，全组三人停摆**（C 的 A\*、B 的 Top-K 要用 `types.h`/`heap.h`）。
> **A9 说明**：`src/core` 里 A 只写 Dijkstra/分层图；Floyd 和全排列放在 `experiments/baseline/`，只作对照、不进业务——但 A 报告里"Dijkstra vs Floyd""启发式 TSP vs n!"两组数据要本人跑，故归 A。

---

## 4. 逐任务说明

### A1 · `types.h` + 前向星图（D1，6h）
- `graph_create` 按 `n_edge_cap`（建议 `8*n`，不足则 `realloc` 翻倍）分配边数组；`graph_add_edge` 做 `u,v ∈ [0,n)` 检查；
- 遍历：`for (int e = g->head[u]; e != -1; e = g->next[e])`；
- `graph_free` 逐字段 free 再 free 结构体；`g->m` 为实际边数。

**验收**：5 顶点 6 边小图打印每个顶点的出边与手算一致；ASan/Valgrind 无泄漏。
**commit**：`feat(graph): 前向星有向图与增删边`（如改类型再单独 `feat(types): 冻结公共结构体与 Path`）
**D1 动作**：push → 群里喊「`types.h`/`graph.h` 冻结，C 请对照 `heap.h`/`sp.h` 签名」→ 当天 PR 合 main。

### A2 · 手写二叉最小堆（D2，4h）
- 0 下标数组堆，`push` 上浮、`pop` 尾换顶+下沉、`replace_root` 换顶再下沉 **O(log k)**；
- `key` 相等按 `id` 小者优先（结果确定，便于对拍）。

**验收**：1 万随机 `(id,key)` 的 `pop` 序列 == `qsort` 升序；`replace_root` 后仍满足堆序；无泄漏。
**commit**：`feat(heap): 手写二叉最小堆 push/pop/replace_root`

### A3 · Dijkstra（距离 / 时间）+ 拥挤度（D3–D4，9h）
- `dist` 初值 `INF`，`visited[]` 用 `char`，堆里存 `(vid, d)`，弹出时 `d > dist[vid]` 跳过（惰性删除）；复杂度 O((V+E) log V)；
- **不要**用每轮线性找最小（那是 O(V²) 版本，只许写在 `tests/` 做对照）；
- `graph_congestion` 分段：早高峰 7–9 点 0.55、晚高峰 17–19 点 0.6、平峰 0.9、夜间 1.0，再按 `road_type` 微调（主干道更堵）；可做整点前后线性插值（加分项）；
- `dijkstra_time` 与 `dijkstra_dist` 只差边权：抽一个静态 `run_dijkstra(g, src, hour, use_time, ...)` 复用。

**验收**：小图手算一致；50 个随机图上与朴素 O(V²) 版本 `dist` 完全一致；`hour=8` 与 `hour=14` 结果不同且高峰更慢。
**commit**：`feat(sp): Dijkstra 最短距离（手写堆）` + `feat(sp): 时间权重、拥挤度函数与出发时刻`

### A4 · 路径重构（D5，3h）
- 由 `prev_v/prev_e` 回溯到 `src` 后反转；`total_dist` 累加 `wlen`、`total_time` 用 `edge_time(hour)`；
- `src == dst` → `len==1`、无边；不可达返回 `<0` 且不破坏 `out`。

**验收**：`Σ wlen[eids] == total_dist`（误差 < 1e-6）；`len == 顶点数`。
**commit**：`feat(sp): 路径重构 Path{vids,eids}`
**D5 动作**：push + 通知 C「单点路径可接导航页」——C D11 要演示。

### A5 · 分层状态图多交通（D7，8h）
- **不显式建 2 倍图**：状态 `s = v*MODE_COUNT + mode`，状态数 `n*MODE_COUNT`；
- 同层转移：`if (modes[e] & (1<<mode)) relax( (u,mode) → (v,mode) )`；
- **换乘边**：同顶点 `(u, mode1) → (u, mode2)`，步行↔自行车代价 0，步行↔电瓶车代价 60 s（候车）；只在允许该模式的图上生成；
- 起点 `src*MODE_COUNT + MODE_WALK`；终点取 `dst*MODE_COUNT + mode` 中最小；
- 电瓶车固定线路：只允许 `road_type == EBUS_LINE` 的边走该模式（与 `road_type` 约定见 `SCHEMA.md`）；
- **C 的 `nearby.c` 不依赖 A**，但 C 的导航页要区分换乘点 → A 提供 `prev_state` 就够（`s/MODE_COUNT` 变化即换乘）。

**验收**：① 纯步行层结果 == `dijkstra_time`；② 混合时间 < 纯步行；③ 自行车道不连通时该模式不可达而不是给错路；④ 路径里出现至少一次 mode 变化。
**commit**：`feat(sp): 分层状态图多交通方式最短时间`

### A6 · 距离矩阵 + 路线展开（D8，5h）★ 上游关键件
- `build_distance_matrix`：对 `targets[0..n-1]` 各跑一次 `dijkstra_dist`（或 `_time`，按 `use_time`），填 `mat[i*n+j]`；
- `tsp_expand_route`：按 `order` 逐段 `dijkstra + path_reconstruct`，把各段拼成**一条合并 `Path`**（相邻段重复的中间顶点要去重，边数 = 顶点数-1）；
- 复杂度 O(n·(V+E) log V)，n 取 10 以内、只跑一次，调用方缓存。

**验收**：`mat[i*n+i]==0`；对 10 个目标 5 分钟内的图上，与逐对 Dijkstra 手算一致；合并 `Path` 的总长 == `Σ mat[order[k]][order[(k+1)%n]]`（误差 < 1e-6）。
**commit**：`feat(sp): 目标点距离矩阵与访问序列的路线展开`
**D8 动作（关键）**：push + 同时通知 C 与 B「`mat` 可吃，`tsp.h` 可以开工」——**C 的 C7 与 B 的 B8 全部卡在这一天**。

### A7 · 对拍测试收尾（D12，4h）
- 每个模块的最小对拍 + 边界：空图/单点图/不可达、`k>n`、重名、平局、负数（不应出现）；
- 测试可执行文件用 `assert` + 打印失败行号；把 `tests/out/*.log` 留着。

**commit**：`test(sp): 边界用例与朴素实现对拍`

### A8 · 模块设计说明（D13–D14，5h）
`document/模块设计-A.md`：A 要写自己的**数据结构说明**（前向星布局图）、**每个算法的思想/伪代码/复杂度/选型理由/与替代方案对比**（为何堆、为何不建 2 倍图、为何矩阵要先跑 n 次 Dijkstra）、以及 A 跑的对比数据（与 C 的 `bench_harness` 对齐）。

**commit**：`docs(design): 图与路径模块设计说明`

### A9 · 暴力基线（D9，3h，放 `experiments/baseline/`）
- `floyd.c`（O(V³) 全源最短路）、`tsp_perm.c`（n! 全排列枚举）；
- 只作对照：目录独立、文件头写明"仅对照，不进业务"；
- 产出表：同图同规模下 `Floyd vs Dijkstra`、`全排列 vs 最近邻/2-opt/分支限界` 的耗时与解质量。

**commit**：`test(baseline): Floyd 与全排列 TSP 对照实现`

---

## 5. 节奏与交付节点

```
每天 09:30 站会：昨天 push 了什么、今天交哪条、卡在哪
每天收工：cmake --build 通过 → 跑自己的测试 → commit → push（feature/algo-graph）
D1  A1 完成 → push + 喊 C（他要照 heap.h/sp.h 写 astar.c）
D4  A3 完成 → push + 通知 C「dijkstra_dist/time 可用」（C 的 nearby 要用）
D5  A4 完成 → push + 通知 C「单点路径可接界面」→ 本周 PR（v0.1）
D7  A5 完成 → 通知 C「多交通可接」
D8  A6 完成 → **同时通知 C 与 B「距离矩阵可吃，TSP 可以开工」**
D9  A9 基线（Floyd + 全排列）→ 放 `experiments/baseline/`
D12 全算法 + 测试完成 → 本周 PR（v0.2）
D14 模块设计定稿
D18 跟全组打 v1.0
```

---

## 6. 答辩 A 要能讲清的 5 件事

1. 为什么**前向星**而不是指针链表 / `vector<vector<Edge>>`：连续性、O(1) 加边、遍历缓存友好。
2. Dijkstra 为什么必须配堆（对比 A 写的 O(V²) 版本）；惰性删除；A\*（C 写的）的启发式**为什么可采纳**（A 来 review 它，因为它和 A 的 Dijkstra 对拍）。
3. 分层状态图怎么把"多交通混合换乘"化归成最短路；状态数从 V 到 V×3 的代价；换乘边 0 / 候车 60 s 为什么合理。
4. 距离矩阵为什么就是"n 次 Dijkstra"（O(n(V+E) log V)），以及它为什么把 TSP 变成**纯矩阵题**（这也是 C 的 2-opt、B 的分支限界能独立实现的前提）；A 的全排列基线给出 n=10 → 362.88 万、n=12 → 4.79 亿的量级对比。
5. 结合 C 的场所查询讲：**为什么不能按直线距离排序**（A 的 Dijkstra 给的是路径距离）。

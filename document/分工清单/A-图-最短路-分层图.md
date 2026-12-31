# 成员 A · 图 · 堆 · Dijkstra · 分层状态图

> 版本 **v6.0**（2026-12-31，按 PPT 原文重列核心算法）。三人分工清单 · 成员 A 的任务书。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`B-哈希-检索-TopK.md`、`C-AI工作与数据.md`、`C-自研算法.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-graph`。
> **工时**：净算法 **28 h** + 对拍 4 h + 基线 2 h + 设计 4 h = **38 h**；另加 D11–D14 交叉验收界面与 golden 回归（约 8 h，见 §7）。
> **A 只写纯 C 算法 + 自己的测试 + 自己模块的算法说明**。数据、CMake、SQLite、界面、文档初稿、打包都由 C 用 AI 产出——A **不写一行 Qt、不碰 SQL**。
> **v6.0 变化**：① 距离矩阵与路线展开（原 A6，5 h）移交 C（它与 K9 同属 TSP 配套）；② 原 A\* 相关引用全部删除（PPT 无此要求）；③ 新增 §7：交叉验收界面与 golden 回归（原属 B，因 B 现为最重的 33 h、A 为最轻的 28 h，改由 A 承担）。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-graph` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(sp): Dijkstra 最短距离（手写堆）`；禁止 `更新`/`wip` 进 main |
| push | **每天收工前 push 一次自己的分支** |
| PR | 门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0；由另两人之一 review |
| 提交前 | `cmake --build` 通过；自己的对拍测试通过 |
| 红线 | 禁用 `std::priority_queue`、`std::vector` 做图、`std::sort`、`qsort`、Boost、任何图算法库；**这些模块必须 A 自己敲**，AI 只能帮 A 查错/解释报错，不能整段生成后粘贴；每段代码要能在答辩时讲清 |

---

## 1. A 的职责与文件

**A 负责 K6 / K7 / K8（对照 `01-核心算法清单.md` 的编号）**：有向图建模（S1）、二叉堆（S2）、Dijkstra 距离与时间策略（K7）、路径重构、分层状态图多交通（K8）。

**独占文件（别人不改，A 也别改别人的）**：

```
include/types.h        include/graph.h      include/heap.h     include/sp.h
src/core/graph.c       src/core/heap.c      src/core/shortest_path.c
tests/test_heap.c      tests/test_sp.c
document/模块设计-A.md
```

**不在 A 名下的相关文件**：
- `tsp.c` / `tsp.h` = 距离矩阵 + 路线展开 + 最近邻 + 2-opt → **C**；
- `tsp_exact.c` / `tsp_exact.h` = 分支限界精确解 → **B**；
- `compress.c` / `sort.c` / `nearby.c` → **C**；`index.c` / `text_search.c` / `topk.c` → **B**；`graph_io.c` → **C（AI 线）**。

**A 会用到别人给的东西**：
- C（AI 线）的 `src/core/graph_io.c`：`graph_load_from_db(db, site_id, &g)` 把真实数据填进 **A 的 `Graph`**，D5 给 A；
- C（AI 线）的 `CMakeLists.txt`：把 A 的 `.c` 加进 `algo_core`，D1 就有。

**谁在等 A**：
- **B 的 K1（Top-K）等 A 的 `heap.h`（D2）**——不许 B 自己再写一个堆；
- **C 的 `tsp.c`（D7 建矩阵）、`nearby.c`（D9）等 A 的 `dijkstra_dist / dijkstra_time`（D4）**；
- **C 的 `sort.c` 不依赖 A**，C 的 `compress.c` 不依赖 A（Huffman 用自己栈上的小堆或 A 的 `heap.h`，D2 后可用）。

所以 `heap.h`、`sp.h` 的签名 **D1–D2 定完不许再改**；`dijkstra_dist/time` 的签名 D1 就写进 `sp.h`。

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

> `prev_v/prev_e` 允许传 `NULL`（只求距离时）。`dijkstra_multimodal` 只输出状态层的 `prev_state`，换乘点的判定规则见 §4 A5。

**统一约定**（写进 A 每个函数的头注释里）：
1. 长度 **米**、时间 **秒**、坐标 **米**；
2. 返回 `int`：`>=0` 成功，`<0` 失败（不可达 / 参数非法）；
3. 输出数组由**调用方分配**（`dist`/`prev_*` 长度 = `g->n`、多交通 = `g->n * MODE_COUNT`）；只有 `Path.vids/eids` 由 `path_reconstruct` 分配，调用方 `path_free`。

---

## 3. 任务总览（8 项 / 38 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| A1 | S1 + K6 | `types.h` + 前向星有向图 | `types.h`、`graph.h`、`graph.c` | 6h | **D1** | — |
| A2 | S2 | 手写二叉最小堆 | `heap.h`、`heap.c`、`tests/test_heap.c` | 4h | **D2** | A1 |
| A3 | K7 | Dijkstra 距离 + 时间 + 拥挤度函数 | `graph.c`、`shortest_path.c`、`tests/test_sp.c` | 8h | **D4** | A2 |
| A4 | K7 配套 | 路径重构 `Path` | `shortest_path.c` | 2h | D5 | A3 |
| A5 | K8 | 分层状态图多交通最短时间 | `shortest_path.c` | 8h | **D7** | A3、A4 |
| A6 | — | 对拍测试收尾 + 边界用例 | `tests/test_sp.c` | 4h | D9 | A1–A5 |
| A7 | 对照组 | 暴力基线（Floyd + 全排列 TSP） | `experiments/baseline/{floyd,tsp_perm}.c` | 2h | D9 | A4 |
| A8 | — | 模块设计说明 | `document/模块设计-A.md` | 4h | D13 | A6 |

> **净算法 28 h**（A1–A5：6+4+8+2+8），加测试 4 h、基线 2 h、文档 4 h = **38 h**。缓冲日 D3、D6、D8、D10、D12、D14–D18（其中 D11–D14 用于 §7）。
> **A1 若 D1 没推，全组三人停摆**（B 的 Top-K、C 的矩阵与场所查询全要 `types.h`/`heap.h`/`dijkstra_*`）。
> **A7 说明**：`src/core` 里 A 只写 Dijkstra/分层图；Floyd 与全排列放 `experiments/baseline/`，只作对照、不进业务。

---

## 4. 逐任务说明

### A1 · `types.h` + 前向星图（D1，6h）— S1 / K6
- `graph_create` 按 `n_edge_cap`（建议 `8*n`，不足则 `realloc` 翻倍）分配边数组；`graph_add_edge` 做 `u,v ∈ [0,n)` 检查；
- 遍历：`for (int e = g->head[u]; e != -1; e = g->next[e])`；
- `graph_free` 逐字段 free 再 free 结构体；`g->m` 为实际边数。

**验收**：5 顶点 6 边小图打印每个顶点的出边与手算一致；ASan/Valgrind 无泄漏。
**commit**：`feat(graph): 前向星有向图与增删边`
**D1 动作**：push → 群里喊「`types.h` / `graph.h` / `heap.h` / `sp.h` 签名冻结，B 请对照写 topk，C 请对照写矩阵与 nearby」→ 当天 PR 合 main。

### A2 · 手写二叉最小堆（D2，4h）— S2
- 0 下标数组堆，`push` 上浮、`pop` 尾换顶+下沉、`replace_root` 换顶再下沉，均 **O(log n)**；
- `key` 相等按 `id` 小者优先（结果确定，便于对拍）。

**验收**：1 万随机 `(id,key)` 的 `pop` 序列 == `qsort` 升序（此处允许 `qsort` 作对照）；`replace_root` 后仍满足堆序；无泄漏。
**commit**：`feat(heap): 手写二叉最小堆 push/pop/replace_root`

### A3 · Dijkstra（距离 / 时间）+ 拥挤度（D3–D4，8h）— K7
- `dist` 初值 `INF`，`visited[]` 用 `char`，堆里存 `(vid, d)`，弹出时 `d > dist[vid]` 跳过（惰性删除）；复杂度 O((V+E) log V)；
- **不要**用每轮线性找最小（那是 O(V²) 版本，只许写在 `tests/` 做对照）；
- `graph_congestion` 分段：早高峰 7–9 点 0.55、晚高峰 17–19 点 0.6、平峰 0.9、夜间 1.0，再按 `road_type` 微调（主干道更堵）；可做整点前后线性插值（加分项）；
- `dijkstra_time` 与 `dijkstra_dist` 只差边权：抽一个静态 `run_dijkstra(g, src, hour, use_time, ...)` 复用；
- 时间权重 `wtime / congestion(hour)`（`wtime` 已是 `wlen / ideal_speed`）。

**验收**：小图手算一致；50 个随机图上与朴素 O(V²) 版本 `dist` 完全一致；`hour=8` 与 `hour=14` 结果不同且高峰更慢。
**commit**：`feat(sp): Dijkstra 最短距离（手写堆）` + `feat(sp): 时间权重、拥挤度函数与出发时刻`
**D4 动作**：push + 通知 C「`dijkstra_dist/time` 可用，矩阵与场所查询可以开工」。

### A4 · 路径重构（D5，2h）— K7 配套
- 由 `prev_v/prev_e` 回溯到 `src` 后反转；`total_dist` 累加 `wlen`、`total_time` 按 `edge_time` 累加（由调用方传 `hour`，或额外提供 `path_reconstruct_at(g, prev_v, prev_e, src, dst, hour, &out)`）；
- `src == dst` → `len==1`、无边；不可达返回 `<0` 且不破坏 `out`。

**验收**：`Σ wlen[eids] == total_dist`（误差 < 1e-6）；`len == 顶点数`。
**commit**：`feat(sp): 路径重构 Path{vids,eids}`
**D5 动作**：push + 通知 C「单点路径可接导航页」。

### A5 · 分层状态图多交通（D6–D7，8h）— K8
- **不显式建 3 倍图**：状态 `s = v*MODE_COUNT + mode`，状态数 `n*MODE_COUNT`；
- 同层转移：`if (modes[e] & (1<<mode)) relax( (u,mode) → (v,mode) )`；
- **换乘边**：同顶点 `(u, mode1) → (u, mode2)`：步行↔自行车代价 0（p13「默认自行车在校区任何地点都有」）；步行↔电瓶车代价 0（p13「默认上车即走」，路线固定的含义是电瓶车**只能走**固定的电瓶车线路边，不是要等车）——两者为什么都取 0 要在设计说明里写清；
- 起点 `src*MODE_COUNT + MODE_WALK`；终点取 `dst*MODE_COUNT + mode` 中最小；
- 电瓶车固定线路：只允许 `modes` 含 bit2 的边走该模式（`road_type == EBUS_LINE` 的边由数据侧打位，见 `SCHEMA.md`）；
- C 的导航页要区分换乘点 → A 提供 `prev_state` 就够（相邻两状态 `s/MODE_COUNT` 变化即换乘，输出换乘顶点与换乘后方式）。

**验收**：① 纯步行层结果 == `dijkstra_time`；② 混合时间 ≤ 纯步行；③ 自行车道不连通时该模式不可达而不是给错路；④ 路径里出现至少一次 mode 变化。
**commit**：`feat(sp): 分层状态图多交通方式最短时间`

### A6 · 对拍测试收尾（D9，4h）
- 每个函数的最小对拍 + 边界：空图 / 单点图 / 不可达 / 平局 / 负权（不应出现）/ `hour` 越界；
- 测试可执行文件用 `assert` + 打印失败行号；`tests/out/*.log` 留着。

**commit**：`test(sp): 边界用例与朴素实现对拍`

### A7 · 暴力基线（D9，2h，放 `experiments/baseline/`）
- `floyd.c`（O(V³) 全源最短路）、`tsp_perm.c`（n! 全排列枚举）；
- 只作对照：目录独立、文件头写明"仅对照，不进业务"；
- 产出表：同图同规模下 `Floyd vs Dijkstra`、`全排列 vs 最近邻 / 2-opt / 分支限界` 的耗时与解质量（后两组的对比数据与 B、C 交换）。

**commit**：`test(baseline): Floyd 与全排列 TSP 对照实现`

### A8 · 模块设计说明（D13，4h）
`document/模块设计-A.md`：前向星布局图；每个算法的**思想 / 伪码 / 复杂度 / 选型理由 / 与替代方案对比**（为何堆、为何不建 3 倍图、为何两种权重共用一次 Dijkstra）；A 跑的对比数据（与 C 的 `bench_harness` 对齐）。

**commit**：`docs(design): 图与路径模块设计说明`

---

## 5. 节奏与交付节点

```
每天 09:30 站会：昨天 push 了什么、今天交哪条、卡在哪
每天收工：cmake --build 通过 → 跑自己的测试 → commit → push（feature/algo-graph）
D1  A1 完成 → push + 喊 B/C「types.h / graph.h / heap.h / sp.h 签名冻结」
D2  A2 完成 → 通知 B「heap 可用，可写 topk」、C「矩阵与场所查询可用 heap」
D4  A3 完成 → 通知 C「dijkstra_dist/time 可用」
D5  A4 完成 → 通知 C「单点路径可接界面」→ 本周 PR（v0.1）
D7  A5 完成 → 通知 C「多交通可接」
D9  A6 + A7 完成 → 本周 PR（v0.2 前）
D11–D14  §7 交叉验收与 golden 回归
D13  A8 定稿
D18  跟全组打 v1.0
```

---

## 6. 答辩 A 要能讲清的 5 件事

1. 为什么**前向星**而不是指针链表 / `vector<vector<Edge>>`：连续性、O(1) 加边、遍历缓存友好；与邻接矩阵的空间/时间对比。
2. Dijkstra 为什么必须配堆（对比 A 自己写的 O(V²) 版本）；惰性删除；为什么有负权就失效。
3. 分层状态图怎么把"多交通混合换乘"化归成最短路；状态数从 V 到 V×3 的代价；换乘代价取 0 为什么合理（p13 的"随处可取 / 上车即走"）。
4. 为什么**同一份 Dijkstra** 只换边权就能同时支持"最短距离"和"最短时间"，而"拥挤度随时间变化"只需把 `hour` 作为参数传入（不是动态图最短路）。
5. 结合 C 的场所查询讲：**为什么不能按直线距离排序**（A 的 Dijkstra 给的是路径距离；举"直线 80 m、绕路 400 m"的图）。

---

## 7. D11–D14：交叉验收界面 + golden 回归（原属 B，v6.0 移交 A）

> 移交原因：A 的净算法 28 h 是三人中最少、D9 之后最空；B 已是 33 h 最重。另外"验收界面的人不能是写界面的人"，C 仍不得自审。

| 优先级 | 时间 | 做什么 | 验收动作（可打勾） |
|---|---|---|---|
| 1 | D11–D12 | **交叉验收 C 生成的界面**（按 `C-AI工作与数据.md` §1.3 的验收表逐条点） | 推荐页：候选数→Top-10 条数对、三策略首位不同；导航页：同一对起终点切"距离/时间/多交通"三个数字**互不相同**，改出发时刻路径会变，多点模式换乘点有标注；场所页：表头写「路径距离（米）」、结果升序、与导航页距离一致；日记页：新建后立刻可查、重复打开 `views` 递增、同一用户重复评分不重复计数 |
| 2 | D12–D13 | **补 `tests/` 的 golden 回归用例**（写成"一键回归"脚本） | 至少包含：直线 80 m 但绕路 400 m；早高峰拥堵改道；`hour` 跨高峰；同名多值；结果内继续查询；n=6 时最近邻/2-opt/分支限界/全排列四值一致；Huffman 往返逐字节相等 |
| 3 | D13–D14 | 把 §1 的验收结论写成 `document/验收记录-A.md`（每条：现象 / 是否通过 / 谁修的） | 验收记录进 `document/`，答辩时作为"测试情况"一节的附件 |

**发现 bug 的处理**：界面 bug 记给 C（C 用 AI 改），算法 bug 记给对应模块负责人；A 只记录、不代改别人的 `src/core/*.c`。
**commit**：`test(regression): golden 回归用例与界面验收记录`

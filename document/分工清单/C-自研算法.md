# 成员 C · 自研算法：Huffman · 距离矩阵 · 场所查询

> 版本 **v7.0**（2026-12-31，**最终期限 1 月 6 日**）。三人分工清单 · 成员 C 的任务书（算法线）。全文只用 A / B / C 三个角色名。
> 同目录：`01-核心算法清单.md`（**先读它**）、`00-三人节点总表.md`、`C-AI工作与数据.md`（C 的另一条线：AI 工作 34 h）、`A-图-最短路-分层图.md`、`B-哈希-检索-TopK.md`
> **时间盘**：**D1 = 1 月 1 日，D6 = 1 月 6 日（最终交付）**。分支：`feature/algo-compress-astar`。**算法线 24 h**（净算法 18 h + 对拍 3 h + 设计 3 h；另加 AI 线 34 h = **58 h**）。
> **v7.0 变化（6 天工期）**：① `sort.c`（K2，4 h）转给 **B**；② `tsp_nearest_neighbor + tsp_2opt`（7 h）转给 **A**（`tsp_approx.c`），C 只保留 `build_distance_matrix + tour_length + tsp_expand_route`（5 h）；③ 保留 **C1 Huffman（8 h）**、**C3 场所查询（5 h）**；④ 完成日压到 D2 / D4 / D5，D6 只做测试收尾与模块设计。
> **红线（对 C 尤其重要）**：这 **3 个** `.c`（`compress.c / tsp.c / nearby.c`）必须**C 本人手写**，AI 只能查错、审边界、解释报错。C 是唯一有能力让 AI 代写核心代码的人，一旦让 AI 写了，C 就失去"自己写的核心算法"这一整块答辩依据，`git log` 也会露。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 算法线只在 `feature/algo-compress-astar` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(compress): Huffman 无损压缩与校验` |
| push | **每天 21:00 前 push 一次自己的分支**（AI 线与算法线各一条） |
| PR | 门禁：D1 契约冻结、D5 → v0.2、D6 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的测试通过 |
| 红线 | 压缩：不许调 `zlib`（只能在 `experiments/baseline` 里做对照）；场所查询：**不许用直线距离**、排序必须走 B 的 `sort_items`（不许 `qsort`）；TSP 配套：不许调任何求解库；必须自己敲、能讲清 |

---

## 1. C 的职责与文件

**C 负责 K11 / K9 配套 / K10（对照 `01-核心算法清单.md` 的编号）**：

1. **K11 无损压缩**（S5 Huffman：建树、前缀码、位流、解码）→ 日记正文压缩存储；
2. **K9 配套**：`build_distance_matrix`（n 次 Dijkstra）+ `tour_length` + `tsp_expand_route`（访问序列 → 合并的实际路径）；
3. **K10 场所查询**：一次 Dijkstra → 半径/类别过滤 → **按路径距离**排序（不许直线距离）。

**独占文件**：

```
include/compress.h   include/tsp.h      include/nearby.h
src/core/compress.c  src/core/tsp.c     src/core/nearby.c
tests/test_compress.c  tests/test_tsp.c  tests/test_nearby.c
document/模块设计-C.md
```

**不在 C 这里、但 C 会用到**：
- A 的 `include/types.h`（`Graph` / `Path` / `MODE_*`，D1）、`include/heap.h`（Huffman 建树可用，D2）、`include/sp.h` 的 `dijkstra_dist / dijkstra_time / path_reconstruct`（D3）、`include/tsp_approx.h`（最近邻+2-opt，D5；导航页多点模式调用）；
- B 的 `include/index.h`（类别索引的候选集来源，D4）、`include/sort.h`（`SORT_DIST_ASC`，D4；`nearby.c` 必须用它排序）；
- C 自己的 `CMakeLists.txt`（D1）与界面：`compress.h` 被日记存储用（D5–D6）、`tsp.h` 被导航页多点模式用（D5）、`nearby.h` 被场所页用（D5）——**同一双手先写算法后写界面，务必先落头文件**，界面才不会等算法。

**已移出 C 算法线**：`score.c`（余弦/加权评分，降级为 Service 层几行辅助函数）；`astar.c`（A\*，删除）；`sort.c`（转 B）；`tsp_approx.c` 最近邻+2-opt（转 A）；`tsp_exact.c` 分支限界（砍）。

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
/* ============ include/tsp.h（v7.0：只剩 K9 配套；NN/2-opt 已拆到 A 的 tsp_approx.h） ============ */
#ifndef TSP_H
#define TSP_H
#include "types.h"
/* K9 配套：对 targets[0..n-1] 各跑一次 dijkstra（use_time 决定权重，hour 为出发时刻），
   填 mat[i*n+j]；mat 由调用方分配（n*n） */
int    build_distance_matrix(const Graph *g, const int *targets, int n, int hour,
                             int use_time, double *mat);

/* 闭合回路长度（order 长度 n，按 (i+1)%n 闭合） */
double tour_length(const double *mat, int n, const int *order);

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

**约定**：`huff_encode` 的输出**自包含**（含码表与原始长度），解码不需要额外传树；`tsp.c` 的 `n` 含起点，`n<=2` 时回路就是往返；所有距离单位为米、时间单位为秒；`nearby_query` 的排序必须调 B 的 `sort_items(..., SORT_DIST_ASC)`（或按同一比较规则的小顶堆，须在设计说明写明）。

---

## 3. 任务总览（5 项 / 24 h）

| 编号 | 对应核心算法 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|---|
| C1 | S5 + K11 | Huffman 编码 / 解码 | `compress.h`、`compress.c`、`tests/test_compress.c` | 8h | **D2** | —（可用 A 的 `heap.h`，D2；如未就绪先用栈上数组） |
| C2 | K9 配套 | 距离矩阵 + `tour_length` + 路线展开 | `tsp.h`、`tsp.c`、`tests/test_tsp.c` | 5h | **D4** | A3/A4（`dijkstra_*` / `path_reconstruct`，D3） |
| C3 | K10 | 场所查询（路径距离排序 + 类别过滤） | `nearby.h`、`nearby.c`、`tests/test_nearby.c` | 5h | **D5** | A3（D3）、B1/B2（类别索引，D4）、B5（`sort.h`，D4） |
| C4 | — | 对拍与边界测试收尾 | `tests/*` | 3h | D5–D6 | C1–C3 |
| C5 | — | 模块设计说明 | `document/模块设计-C.md` | 3h | **D6** | C4 |

> **净算法 18 h**（C1–C3：8+5+5），加对拍 3 h、设计 3 h = **24 h**（另加 AI 线 34 h = **58 h**）。
> **D1 只落头文件签名 + 空实现**（`compress.h`/`tsp.h`/`nearby.h`），D2 才动 Huffman。
> **三个硬交付点**：**D2 `compress.c`（日记存储用）**、**D4 `build_distance_matrix`（A 的 TSP 近似 D4 晚开工、D5 交全靠它；也是 C 自己 `tsp_expand_route` 的前提）**、**D5 `nearby.h`（场所页 D5 用）**。

---

## 4. 逐任务说明

### C1 · Huffman（D1 晚–D2，8h）— S5 / K11
- `huff_encode`：① 统计 256 字节频次；② 用 A 的 `heap.h` 建 Huffman 树（**别用 `std::priority_queue`**；若 D2 早上 `heap.h` 未就绪，先用一个 256 元素数组每次线性取最小——只需 O(σ²)，σ≤256，写进设计说明即可）；③ 从根 DFS 生成 `code[256]` 码表（记录码长）；④ 位流打包，容量不足翻倍；
- **输出格式自包含**：`magic(4B) + in_len(8B) + 码表(256 项，含码长/码字) + 位流`，末尾补 0 对齐；不存 `in_len` 是经典坑；
- `huff_decode`：读头重建树 → 逐位走到叶子 → 输出恰好 `in_len` 字节；
- 边界：`in_len==0` 返回空；**单一字符**（树退化成链）要正确；全部 256 种字节值各一次。

**验收**：随机二进制 / 纯英文 / 中文 UTF-8 各 3 个样本，压缩→解压**逐字节相等**；打印压缩率；单字节、空输入不崩；ASan 无泄漏。
**commit**：`feat(compress): Huffman 无损压缩与校验`
**D2 动作**：push + 通知 B「压缩可用，日记存储可接」。

### C2 · 距离矩阵 + 路线展开（D3 晚–D4，5h）— K9 配套
- `build_distance_matrix`：对 `targets[0..n-1]` 各跑一次 `dijkstra_dist`（`use_time` 时用 `dijkstra_time`），填 `mat[i*n+j]`；n 通常 ≤ 10；
- 不可达填 `INF`（`1e18`），TSP 侧遇到 `INF` 要能判无解（返回 `<0`）；
- `tsp_expand_route`：按 `order` 逐段 `dijkstra + path_reconstruct`，把各段拼成**一条合并 `Path`**（相邻段重复的中间顶点要去重，边数 = 顶点数 − 1，`total_dist/time` 累加）；
- 复杂度 O(n·(V+E) log V)；调用方缓存矩阵，别每点一次按钮就重跑。

**验收**：`mat[i*n+i]==0`；无向数据下对称 `mat[i*n+j]==mat[j*n+i]`；合并 `Path` 的总长 == `Σ mat[order[k]][order[(k+1)%n]]`（误差 < 1e-6）；不可达返回 `<0` 且不崩。
**commit**：`feat(tsp): 距离矩阵构建与访问序列的路线展开`
**D4 动作（关键）**：push + 通知 A「`mat` 可吃，TSP 近似（A6）今晚/明天开工」。

### C3 · 场所查询（D4 晚–D5，5h）— K10
- 一次 `dijkstra_dist(g, src, ...)`（`use_time` 用 `dijkstra_time`）得全图路径距离；
- 遍历 `cand_vids`（来自 B 的 `index.h` 类别候选；`NULL` 时退化为全图扫描，仅测试用）；过滤 `dist <= radius`；
- 用 B 的 `sort_items`（`SORT_DIST_ASC`）排序后取前 `k` 个（或直接用小顶堆取 k，两者都行，说明复杂度）→ 输出 `NearbyItem{vid, dist, time}` 升序；
- `time` **必须来自 `dijkstra_time`**（或另一种权重的 Dijkstra 结果），**不能拿直线距离折算**；
- 复杂度 O((V+E) log V + |C| log k)；`src` 本身不算"附近设施"（或按 `dist==0` 自然排第一，接口约定写清）。

**验收**：手工图"直线 80 m 但绕路 400 m"——结果按 400 m 排后面（截图/表进报告，这是 p14 的硬证据）；`k > 候选数` 返回实际条数；`radius=0`、`cand_vids` 空不崩；`use_time=1` 时按时间升序。
**commit**：`feat(query): 按路径距离的附近设施查询`
**D5 动作**：push + 通知 A「场所页可用，D5 可演示」。

### C4 · 对拍与边界（D5–D6，3h）
- 压缩：Huffman 与"不压缩直接存"往返一致；矩阵：与逐对 Dijkstra 手算一致；场所：与"全扫描 + 排序"结果集合一致；
- 边界：起点=终点、不可达、单点图、空候选、`n=1/2`、`radius` 为 0 或负、全零距离。

**commit**：`test(query): 与朴素实现的对拍与边界`

### C5 · 模块设计说明（D6，3h）
`document/模块设计-C.md`：Huffman 树/码表/位流格式、为什么无损、压缩率数据；距离矩阵为什么是 n 次 Dijkstra、路线展开怎么去重；场所查询为什么必须路径距离、复杂度；`cand_vids` 为什么由外部传入（类别索引缩候选）。

**commit**：`docs(design): 压缩/矩阵/场所查询模块设计说明`

---

## 5. C 的时间怎么排（C 同时背着 `C-AI工作与数据.md` 的 34 h AI 工作）

- **D1（8 h）**：`CMakeLists.txt` + `main.cpp` 空壳（2 h）→ `SCHEMA.md`（1 h）→ `schema.sql`（1 h）→ 落 `compress.h`/`tsp.h`/`nearby.h` 签名 + 空实现（0.5 h）→ Huffman 开工（3.5 h）；
- **D2（~10 h）**：Huffman 收尾（4.5 h）→ push；跑生成脚本（200 site + 种子用户/日记，3 h）；`dbmanager` 开工（2.5 h）；
- **D3（~8.5 h）**：`dbmanager` 收尾（1.5 h）→ Service 壳（1.5 h）→ U1 主框架（2 h）→ Huffman 对拍（1 h）→ 等 A 的 `dijkstra_*` 推送；
- **D4（~10 h）**：`tsp.c` 矩阵与展开（5 h，push）→ U2 地图画布（3 h）→ U3 推荐页（2 h）；
- **D5（~11 h）**：`nearby.c`（5 h，push）→ U4 导航页（3 h）→ U5 场所页（1 h）→ U6 日记+检索页（2 h）；
- **D6（~8 h）**：C4 对拍（2 h）→ C5 设计说明（3 h）→ 八项文档与 `report.doc`（2 h）→ 打包（1 h）。

**如果 D4 时 A 落后**：按 `00-三人节点总表.md` §5 砍范围（先砍 AIGC 云端、再砍图表美化、再砍界面美化），**不要再往 C 身上加核心算法**——C 的 6 天已经按小时排满。

---

## 6. 答辩 C 要能讲清的 4 件事

1. **Huffman 为什么无损**：前缀码、码表从哪来（自包含头）、位流怎么对齐、单字符退化怎么处理、压缩率怎么算；与 zlib 的差距来自哪（字节频率 vs LZ77 重复串）。
2. **距离矩阵为什么是 n 次 Dijkstra**：为什么不在图上直接跑 TSP；矩阵缓存的意义；`tour_length` 的闭合回路的定义；路线展开时相邻段重复顶点怎么去重。
3. **场所查询为什么不能用直线距离**：举手工图"直线 80 m、路径 400 m"；`cand_vids` 为什么要外部传入（靠类别索引缩小候选，避免全图扫描）；`sort_items` 的 `SORT_DIST_ASC` 与同键 id 升序。
4. **TSP 三类方法的分工与取舍**：n! 撑不住（10 点 362.88 万条）、最近邻的贪心陷阱、2-opt 的邻域与局部最优（在 A 的 `tsp_approx.c`）、为什么 6 天工期砍掉分支限界精确解（2ⁿ·n 状态数、下界怎么来、扩展节点数随 n 增长）。

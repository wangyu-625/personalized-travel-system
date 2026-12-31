# 成员 C · 自研算法：Huffman · A\* · 评分 · 场所查询

> 版本 v4.0（2026-12-31）。三人分工清单 · 成员 C 的任务书（算法线）。全文只用 A / B / C 三个角色名，不出现"你/我"。
> 同目录：`00-三人节点总表.md`（三人共读，先看它）、`C-AI工作与数据.md`（C 的另一条线：AI 工作 81 h）、`A-图-最短路-TSP.md`、`B-哈希-检索-TopK.md`
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/algo-compress-astar`。工时约 **30 h**（另加 `C-AI工作与数据.md` 的 81 h AI 工作）。
> 这 4 个模块互不依赖 A/B 的实现（只用 A 的 `Graph` 结构定义与 `heap.h` 接口），**D8 前后就能把主算法交付完**；**§5 说的"D9 之后的空档"已整体移交给 B**（见 `00-三人节点总表.md` §4 与 `C-AI工作与数据.md` §1.4），因为交叉验收界面的人不能是写界面的人。
> **红线提醒（对 C 尤其重要）**：这 4 个 `.c` 必须**C 本人手写**。C 是唯一有能力让 AI 代写核心代码的人，一旦让 AI 写了 `compress.c / astar.c / score.c / nearby.c`，C 就失去了"自己写的核心算法"这一整块答辩依据；`C-AI工作与数据.md` §2 的三件套验收对 C 同样生效。

---

## 0. 规则（五份一致，三人共用）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/algo-compress-astar` 提交；**永不直接 push main** |
| commit | 一任务一 commit，格式 `type(scope): 说明`，如 `feat(compress): Huffman 无损压缩与校验` |
| push | **每天收工前 push 一次自己的分支** |
| PR | 每周门禁：D1 契约冻结、D5 → v0.1、D12 → v0.2、D18 → v1.0 |
| 提交前 | `cmake --build` 通过；自己的测试通过 |
| 红线 | 压缩：不许调 zlib（只能 C 在 `experiments/baseline` 里拿它做对照数据）；A\*：不许调任何图库；评分：不许用 `std::sort`；必须自己敲、能讲清 |

---

## 1. C 的职责与文件

**C 负责四块彼此独立的算法**：
1. **Huffman 无损压缩**（日记正文压缩存储）——唯一一套压缩，LZ77 已砍；
2. **A\* 启发式最短路**（与 A 的 Dijkstra 对拍，用于报告"扩展节点数"对比）；
3. **综合评分 + 兴趣余弦相似度**（推荐页排序分数）；
4. **场所查询**（按**路径距离**排序，吃 A 的 Dijkstra 输出）。

**独占文件**：

```
include/compress.h   include/astar.h    include/score.h    include/nearby.h
src/core/compress.c  src/core/astar.c   src/core/score.c   src/core/nearby.c
tests/test_compress.c  tests/test_astar.c  tests/test_nearby.c  tests/test_score.c
document/模块设计-C.md
```

**C 会用到别人给的东西**：
- A 的 `include/types.h`（`Graph`/`Path`、`MODE_*`）与 `include/sp.h` 的 `dijkstra_dist`（C 的 `nearby.c` 要调它；D4 交付）；`include/heap.h`（C 的 A\* 用它的堆；D2 交付）；
- C 自己的 `CMakeLists.txt`（D1）与界面：C 的 `score.h` 被推荐页用（D10 前必须给）、`nearby.h` 被场所页用（D12 前给）、`compress.h` 被日记存储用（D13 前给）——这里是**同一双手先写算法、后写界面**，所以务必先交付头文件，别让 UI 反过来等算法。

**注意**：A\* 和场所查询不放在 A 那里，是刻意让**C 也有图上的算法**，答辩时不是"只做了压缩"。

---

## 2. 接口契约（D1 冻结）

```c
/* ============ include/compress.h ============ */
#ifndef COMPRESS_H
#define COMPRESS_H
#include <stddef.h>
/* 成功 0；失败 < 0。out 由本函数 malloc，调用方 free */
int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len);
#endif
```

```c
/* ============ include/astar.h ============ */
#include "types.h"
/* 返回 0 成功；dst 不可达 <0。dist/prev_v/prev_e 由调用方分配（长度 g->n）；
   out_expanded 输出真实出堆次数（对比实验用）；out_cost 输出到 dst 的最短距离/时间 */
int astar_search(const Graph *g, int src, int dst, int hour, int use_time,
                 double *dist, int *prev_v, int *prev_e,
                 int *out_expanded, double *out_cost);

/* ============ include/score.h ============ */
double score_cosine(const double *a, const double *b, int dim);       /* ∈ [0,1]，零向量返回 0 */
double score_place(double norm_heat, double norm_rating, double sim); /* 加权综合分，权重可配 */

/* ============ include/nearby.h ============ */
#include "types.h"
typedef struct { int vid; double dist; double time; } NearbyItem;
/* 按路径距离升序取 k 个；cand_vids 为候选（来自类别索引，避免全图扫描） */
int nearby_query(const Graph *g, int src, int hour, int use_time,
                 const int *cand_vids, int n_cand, double radius, int k, NearbyItem *out);
```

**约定**：`huff_encode` 的输出是**自包含**的（内含码表与原始长度），`huff_decode` 不需要额外传树。

---

## 3. 任务总览（6 项 / 30 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| C2 | 评分 + 余弦相似度（小，先做） | `score.h`、`score.c`、`tests/test_score.c` | 4h | **D3** | — |
| C1 | Huffman 编码/解码 | `compress.h`、`compress.c`、`tests/test_compress.c` | 8h | D5 | — |
| C3 | A\* 启发式 + 扩展节点计数 | `astar.h`、`astar.c`、`tests/test_astar.c` | 6h | D6 | A2（堆）、A1（类型） |
| C4 | 场所查询（路径距离排序） | `nearby.h`、`nearby.c`、`tests/test_nearby.c` | 6h | **D8** | A3（`dijkstra_dist`） |
| C5 | 对拍与边界测试收尾 | `tests/*` | 3h | D9 | C1–C4 |
| C6 | 模块设计说明 | `document/模块设计-C.md` | 3h | D13 | C5 |

> 缓冲日 D1–D2、D4、D7、D10–D12。
> **三个硬交付点**：D3 `score.h`（自己 D10 推荐页要用）、D5 `compress.h`（自己 D13 日记页）、D8 `nearby.h`（自己 D12 场所页）。因为算法和界面都归 C，**建议先用空实现把界面跑通、再回头填算法**，否则界面会一直等 C。

---

## 4. 逐任务说明

### C2 · 评分 + 余弦相似度（D1–D3，4h）
- `score_cosine(a,b,dim) = dot / (|a||b|)`，`|a|==0` 返回 0，结果钳到 [0,1]；输入是用户兴趣向量与景点/日记标签向量（0/1 或权重）；
- `score_place`：`w1*norm_heat + w2*norm_rating + w3*sim`，建议权重 0.4/0.3/0.3，由调用方归一化后传入；
- 为什么推荐分**先 O(N) 算分、再交给 Top-K 堆**：整体 `O(N log 10)`，不需要全排序。

**验收**：两组手算样本与程序一致；余弦 ∈ [0,1]；零向量不崩；`score_place` 随三项单调。
**commit**：`feat(score): 综合评分与兴趣余弦相似度`

### C1 · Huffman（D4–D5，8h）
- `huff_encode`：① 统计 256 字节频次；② 手写最小堆建 Huffman 树（可复用 A 的 `heap.h`，也可自己写 10 行小堆——**别用 `std::priority_queue`**）；③ 从根 DFS 生成 `code[256]` 码表（记录码长）；④ 位流打包，`malloc` 不够就翻倍；
- **输出格式必须自包含**：`magic(4B) + in_len(8B) + 码表(256×(code,byte)) + 位流`，末尾补 0 对齐；不存 `in_len` 解码多出字节是经典坑；
- `huff_decode`：读头重建树 → 逐位走到叶子 → 输出恰好 `in_len` 字节；
- 边界：`in_len==0` 返回空；单一字符（树退化成链）要正确；全部 256 种字节值。
- **不写 LZ77**（已从范围里砍掉），zlib 的对比数据由 C 的 `experiments/baseline` 出。

**验收**：随机二进制 / 纯英文 / 中文 UTF-8 各 3 个样本，压缩→解压**逐字节相等**；打印压缩率（循环文本明显 < 1）；单字节、空输入不崩；ASan 无泄漏。
**commit**：`feat(compress): Huffman 无损压缩与校验`
**D5 动作**：push 到 `feature/algo-compress-astar` + 通知 B「压缩可用，回归用例可以照它写」。

### C3 · A\*（D6，6h）
- `f = g + h`；`h` 用欧氏距离 `hypot(vx[u]-vx[dst], vy[u]-vy[dst]) / max_speed`，`max_speed` 取 `use_time` 对应的最大理想速度（`g->wtime` 反推或按 `modes` 取 6 m/s），**h 绝不能高估**否则结果错；
- `expanded++` 在每次真实出堆时加一（不是入堆）；
- 返回 `out_cost`、`prev_v/prev_e`，让调用方可以 `path_reconstruct`（A 的）。
- 与 A 的 Dijkstra 用**同一个堆**（`heap.h`），只换排序键 → 对比才公平。

**验收**：20 组随机起终点与 `dijkstra_dist` 的 `dist` **完全一致**；`expanded` 普遍 ≤ Dijkstra（若更大就是 h 高估了）；`use_time=1` 时同样一致（对拍 `dijkstra_time`）。
**commit**：`feat(sp): A* 启发式搜索与扩展节点计数`

### C4 · 场所查询（D7–D8，6h）
- 一次 `dijkstra_dist(g, src, ...)`（`use_time` 时用 `dijkstra_time`）得全图距离；
- 遍历 `cand_vids`（由类别索引给出的候选，接口在 A/B 的索引层；`NULL` 时退化为全图扫描）；过滤 `dist <= radius`；用小顶堆或简单选择取前 `k` 个 → 输出 `NearbyItem{vid, dist, time}` 升序；
- `time` 用 `dijkstra_time` 的结果或 `dist / speed` 折算，**不能拿直线距离算时间**；
- 复杂度 O((V+E) log V + |C| log k)；`cand_vids == NULL` 时退化为全图扫描（仅测试用）。

**验收**：构造"直线 80 m 但绕路 400 m"的手工图，结果按 400 m 排在后面；`k > 候选数` 返回实际条数；`radius=0`、非法参数不崩返回空。
**commit**：`feat(query): 按路径距离的附近设施查询`
**D8 动作**：push + 通知 B「场所查询可用，可以按 C5 写对拍与回归」。

### C5 · 对拍与边界（D9，3h）
- A\* 对拍 A 的 Dijkstra（带 `use_time` 两种）；场所查询与"全扫描+排序"结果集合一致；Huffman 与"不压缩直接存"往返一致；评分与手算。
- 边界：起点=终点、不可达、单点图、空候选集。
**commit**：`test(query): 与朴素实现的对拍与边界`

### C6 · 模块设计说明（D13，3h）
`document/模块设计-C.md`：Huffman 树/码表/位流格式、`huffman 为什么无损`、压缩率数据；A\* 的 `f=g+h` 与可采纳性证明（欧氏/最大速度不高估）；余弦与加权评分公式；场所查询为什么必须路径距离、复杂度。
**commit**：`docs(design): 压缩/启发式/场所查询模块设计说明`

---

## 5. C 的时间怎么排（C 同时背着 `C-AI工作与数据.md` 的全部 AI 工作）

C 的 4 个模块被刻意设计成**两段、且能塞进 C 的空档**：

- **D1–D5（C 有空才动）**：`score.c`（4h）、`compress.c`（8h）。这两件是纯函数，输入是数组/字节流，**不依赖任何人的代码**，可以放在"等 AI 出稿/等编译/等导入跑完"的碎片时间写完；
- **D6–D8（必须预留）**：`astar.c`（6h）、`nearby.c`（6h）。它们依赖 A 的 `heap.h`（D2）和 `dijkstra_dist`（D4），正好在 C D5 交出 `graph_io` 之后——**顺序天然咬合**；
- **D9–D13**：`tests/*` 收尾（3h）+ `模块设计-C.md`（3h），写在 C 做 U3/U4/U5 界面的同一批产出里（写 `nearby.h` 时顺手就把"直线 80m 绕路 400m"的验收图做了）。

**原本 §5 里"交叉验收界面 + 补 golden 回归用例"这两件事已整体转给 B**（B 在 D9 之后只剩 39 h 的活、最早收工）：验收界面的人不能是写界面的人，否则等于自己审自己。

**如果 D8 时 A 落后**：把 A 的 `tsp_branch_bound`（7h，切片小、独立）交给 B 或 A 自己砍到只做 n≤6，**不要再往 C 身上加**——C D8–D12 正是导航页 + 场所页的高峰。

---

## 6. 答辩 C 要能讲清的 4 件事

1. **Huffman 为什么无损**：前缀码、码表从哪来（自包含头）、位流怎么对齐、单字符退化怎么处理；压缩率怎么算。
2. **A\* 为什么快**：`f=g+h`；**h 可采纳**（欧氏距离/最大速度不高估）；为什么"扩展节点数"是公平的对比指标；A\* 最坏情况为什么退化到 Dijkstra。
3. **余弦相似度与加权分**：为什么用余弦（对长度不敏感）、三项权重怎么定；为什么先算分再走 Top-K 堆。
4. **场所查询为什么不能用直线距离**：举 C 手工图里"直线 80 m、路径 400 m"的例子；`nearby_query` 为什么把 `cand_vids` 作为参数传入（靠类别索引缩小候选，避免全图扫描）。

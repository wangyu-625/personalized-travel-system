# 项目进度

> 项目：基于大模型的个性化旅游系统（数据结构大作业）
> 更新时间：2027-01-01 13:35
> 口径：`document/分工清单/00-交付顺序总表.md`（v9.0 六波 W1–W6）
> **一句话现状**：W0 已完成、W1 契约冻结进行中；C 的 AI 线 W0 文件与 200 site 数据已推送，正在准备写 Huffman；A 的 `types.h`+`graph.c`、B 的哈希表尚未推送。

当前分支与提交：

| 分支 | commit | 说明 |
|---|---|---|
| `main` | `7af6702` | v9.0 文档基线，**不直接 push**，待 W1 契约 PR |
| `feature/ai-data-ui` | `39ed62c` | W0 三项 + P2 生成脚本与 200 site（已推送） |
| `feature/algo-compress-astar` | `39ed62c` | **当前分支**，C 写 Huffman 的起点（已推送） |
| `feature/algo-graph` | `7af6702` | A 的分支，**尚未合入 W0 存根** |
| `feature/algo-index` | `7af6702` | B 的分支，**尚未合入 W0 存根** |

---

## 已完成

**W0（开工前准备，C 的 AI 线）**
- ✅ `source_code/CMakeLists.txt`：`algo_core` 静态库（`GLOB src/core/*.c` 自动纳入三人代码）+ `travel_app` 可执行（输出名 `run`）；`find_package(Qt6 QUIET)`，无 Qt6 时构建控制台空壳 — `caed35b`
- ✅ `source_code/src/app/main.cpp`：可执行空壳入口 — `caed35b`
- ✅ `source_code/include/types.h`：按 A 任务书 §2 落的 W1 契约草案（正式由 A 接管确认） — `caed35b`
- ✅ `source_code/include/{compress,sort,tsp,nearby}.h` + `src/core/{compress,sort,tsp,nearby}.c`：4 个算法接口签名冻结 + 空实现存根 — `caed35b`
- ✅ `data/raw/SCHEMA.md`：L1 JSON Schema（字段表 + 三处命名映射 + 规模硬指标），已发群 — `a55ce01`
- ✅ `data/schema.sql` + `data/schema.md`：SQLite DDL（6 张表 sites/vertices/edges/users/diaries/diary_ratings + 6 个索引）与数据字典 — `bb48801`
- ✅ 4 条功能分支建好并推送；`feature/algo-compress-astar` 已快进到含 W0 的 `39ed62c`

**P2（站点数据生成，AI 线）**
- ✅ `tools/gen_sites.py`：确定性生成（种子 `1000+site_id`，可复现），`--check` 只校验
- ✅ `data/raw/site_000..199.json`：200 个 site、约 9.4 MB，全部通过规模自检 — `39ed62c`

| 指标 | 最小 | 平均 | 最大 | 硬指标 |
|---|---|---|---|---|
| 顶点 | 106 | 111.4 | 118 | — |
| 建筑/景点 | 20 | 24.4 | 27 | ≥ 20 |
| 服务设施 | 52 | 54.1 | 59 | ≥ 50 |
| 设施类别 | 12 | 12 | 12 | ≥ 10 |
| 有向边 | 334 | 372.8 | 416 | ≥ 200 |

- 校园 = 步行 + 自行车；景区 = 步行 + 电瓶车固定线路；每 site 双向路拆两条反向边
- 每条边 `modes` 单 bit（walk=1 / bicycle=2 / ebike=4），同路段多方式拆平行边

**已做的编译/校验**
- ✅ 4 个 C 存根 `gcc -std=c11 -Wall -Wextra -fsyntax-only` 通过
- ✅ `main.cpp` `g++ -std=c++17 -Wall -Wextra -fsyntax-only` 通过
- ✅ `schema.sql` 在 `sqlite3 :memory:` 执行通过
- ⚠️ 本机无 cmake / Qt6，W1 门禁要求的 `cmake --build` **尚未实跑**

---

## 正在开发

**W1 契约冻结（当前波）**
- 🟡 **C1 Huffman（`compress.c`）** —— 即将开工；在 `feature/algo-compress-astar` 上把 `huff_encode` / `huff_decode` 存根换成实现，并新建 `tests/test_compress.c`
  - 输出自包含：`magic(4B) + in_len(8B) + 码表(256 项) + 位流`
  - 建树先用 256 元素数组线性取最小，不依赖 A 的 `heap.h`
  - 边界：`in_len==0`、单字符退化链、256 种字节值各一次
  - 目标 commit：`feat(compress): Huffman 无损压缩与校验`
- 🟡 **A1**：`include/types.h` + `graph.c`，另落 `graph.h`/`heap.h`/`sp.h` 签名（A 侧，未推送）
- 🟡 **B1**：`index.h` 哈希部分 + `index.c` + `tests/test_hash.c`，另落 `tsp_exact.h` stub（B 侧，未推送）
- 🟡 **W1 契约 PR**：等 A1/B1 到位后合入 `main`（只审两点：能编译、没过红线）

---

## 待完成

**W2 地基三件**
- ⬜ A2 `heap.h` + `heap.c`（二叉最小堆）+ `tests/test_heap.c`
- ⬜ B1 哈希表完成；B9 `import_to_sqlite.c` 导入 200 site；B2 倒排开工
- ⬜ C：`dbmanager` 开工（S4）；Huffman 单测与对拍

**W3 图与索引**
- ⬜ A3 Dijkstra（距离/时间 + 拥挤度）→ A4 路径重构 → A9 `graph_io`
- ⬜ B2 倒排完成 → B3 KMP/BM 开工
- ⬜ C：C2 自写排序 `sort.c`；S4 `dbmanager` 完成；S6 Service 壳；U1 主框架

**W4 算法齐套**
- ⬜ A5 分层状态图多交通最短时间
- ⬜ B3 KMP/BM 全文检索完成；B4 Top-K 开工
- ⬜ C：C3 距离矩阵 + 路线展开（`tsp.c`）；U2 地图画布；U3 推荐页

**W5 端到端可用 v0.2**
- ⬜ C4 场所查询 `nearby.c`；C5 TSP 最近邻 + 2-opt；U4 导航页；U5 场所页；U6 日记+检索页
- ⬜ A6 对拍；A7 Floyd / 全排列基线；A11 界面交叉验收
- ⬜ B4 Top-K；B5 分支限界；B6 对拍；B7 基线；B10 `check_scale.py`

**W6 收口交付 v1.0**
- ⬜ 八项文档 + `report.doc` + `windeployqt` 打包 + golden 回归 + 计时对比 + 答辩预演

**P2/P3 数据补全**
- ⬜ P3 种子数据：`data/seed/users.json`（≥10 人）、`diaries.json`（≥50 篇中文日记）
- ⬜ 3~5 个真实校园/景区样本（不阻塞，可先用生成数据）
- ⬜ 单 bit `modes` 约定补进 `SCHEMA.md` 并发群同步 A、B

---

## 当前问题

- 🔴 **A1 未推送 → 全组停摆**：`types.h` 未确认、`graph.c` 未落；A、B 分支还停在 `7af6702`，**没有 W0 存根/SCHEMA/CMake**，开工前需先 `git merge feature/ai-data-ui`（或等 W1 PR 合入 main）
- 🔴 **本机缺 cmake 与 Qt6**：W1 出口条件「`cmake --build` 通过」无法验证；需安装 cmake（Qt6 可后装，无 Qt6 会退化为控制台空壳 `run`）
- 🟡 **B1 未推送**：哈希表起步与 `tsp_exact.h` stub 未落
- 🟡 **GitHub 网页端设置未做**（需人工）：`main` 分支保护（Require PR before merging、禁止直接 push）、邀请 A/B 为 Collaborator、仓库建议设 Private
- 🟡 **W1 出口未过**：三处命名一致性（`SCHEMA.md` / `schema.sql` / `types.h`）仅 C 草案与 A 待确认；`cmake --build` 与「A1/B1/stub 编进库」未验证
- ⚪ **P3 种子用户/日记未生成**
- ⚪ **`modes` 单 bit 约定只写在 `gen_sites.py` docstring**，未进 `SCHEMA.md`
- ⚪ **文档未同步**：`00-交付顺序总表.md` §7 的 W0 复选框还没勾

**红线提醒（不变）**
1. 只在各自分支提交，**永不直接 push `main`**；一任务一 commit，用 §5 的 commit message
2. 核心算法（A 的 graph/heap/sp、B 的 index/search/topk/tsp_exact、C 的 compress/sort/tsp/nearby）**本人手写**，AI 只查错、解释报错，不代笔
3. `.env`、`*.key` 不进 git

---

## 技术栈

- **前端**：Qt6 Widgets（C++17）；QPainter 地图画布（U2）；AIGC 仅保留本地降级动画 + 开关（U7）
- **后端**：C11 自研算法库 `algo_core`（前向星图、二叉堆、Dijkstra/分层图、拉链哈希、倒排、KMP/BM、Top-K、分支限界、Huffman、自写排序、TSP 近似、场所查询）+ C++17 应用层（Service / UI）
- **数据库**：SQLite3（计划 `data/travel.db`），DDL 见 `data/schema.sql`（6 表 6 索引）；日记压缩后落盘（Huffman）
- **数据生成**：Python 3（`tools/gen_sites.py`，仅标准库，确定性可复现）
- **算法第三方依赖**：cJSON（JSON 解析，用于 B9 导入）
- **构建**：CMake ≥ 3.16（`find_package(Qt6 QUIET COMPONENTS Widgets Sql Network)`；无 Qt6 走控制台空壳）
- **测试**：C 自写测试程序（`tests/test_*.c`，gcc 手工编译）+ A 的计时框架 `bench_harness.c` + B 的 `check_scale.py`
- **版本控制**：Git + GitHub（`wangyu-625/personalized-travel-system`），5 分支（main + 4 功能分支），PR 合入
- **工具链**：Windows + Git Bash；本机已有 gcc / g++ / python / sqlite3，**缺 cmake、Qt6**

---

## 运行方式

```bash
# 0) 进入项目
cd "C:/Users/wangyu/Desktop/数据结构大作业/personalized-travel-system"

# 1) 生成 / 校验 200 个 site（P2）
python tools/gen_sites.py            # 重新生成 data/raw/site_000..199.json 并自检
python tools/gen_sites.py --check    # 只校验已有文件
python tools/gen_sites.py --count 5  # 只生成前 5 个（调试）

# 2) 构建（需先安装 cmake；有 Qt6 则出 GUI，否则控制台空壳）
cmake -S source_code -B build
cmake --build build --config Release
./build/run            # 控制台空壳：打印 "W0 stub (algo_core linked; Qt6 not found)."
                       # 装了 Qt6 则弹出标题为“基于大模型的个性化旅游系统”的窗口

# 3) 手工编译并运行 C 单元测试（本机无 cmake 时的临时方式）
mkdir -p tests/out
gcc -std=c11 -Wall -Wextra -Isource_code/include \
    source_code/src/core/compress.c tests/test_compress.c -o tests/out/test_compress.exe
./tests/out/test_compress.exe

# 4) 初始化 SQLite（schema 文件在 data/schema.sql）
sqlite3 data/travel.db < data/schema.sql

# 5) Git 协作流程（只在各自分支提交，不直接 push main）
git status -sb
git add <files> && git commit -m "<照抄 00-交付顺序总表.md §5 的 message>"
git push origin <自己的分支>
# 合入 W0 存根（A / B 开工前）
git merge feature/ai-data-ui
```

**当前可运行范围**：数据生成与校验可跑；C 存根/`main.cpp` 只能语法编译；`cmake --build`、GUI 与 `run.exe` 均未验证（无 cmake / Qt6）。

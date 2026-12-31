# 成员 C · 界面与集成（含"数据前置"）

> 版本 v2.0（2026-12-31），取代《分工与提交计划.md》。三份清单中的第 3 份。
> 同目录另两份：`A-图与路径.md`、`B-索引与存储.md`。
> **时间盘**：D1 = 1 月 1 日，D18 = 1 月 18 日。分支：`feature/ui-integration`。
> 你的总工时约 **83 h = 数据前置 20 h + 界面编码 63 h**，其中 60% 在 D1–D7 的双线并行期。
> 说明：**若爬数据由你负责（本文件第 0 部分），你接的这条线已经是"算法最少、工程最多"的一条**，所以给你配了 C2 这个小算法（`score.c`）保住答辩；若数据另有其人，你只做第 1–4 部分，63 h 偏轻，就自己补"可用性与测试用例"。

---

## 0. 通用规则（三份清单一致）

| 规则 | 内容 |
|---|---|
| 分支 | 只在 `feature/ui-integration` 提交；**永不直接 push 到 main** |
| commit | 一个任务一条 commit，格式 `type(scope): 说明`，如 `feat(ui): QPainter 绘制路网与路径高亮` |
| push | **每天收工前必须 push 一次自己的分支** |
| PR | 每周门禁：**D1 契约冻结**、**D5 → v0.1**、**D12 → v0.2**、**D18 → v1.0**；每次 PR 由另一人 review |
| 提交前 | `cmake --build` 必过；程序能起来；不提交 `build/`、个人 `*.db` |
| 红线 | **widget 里不许写 SQL**、**不许直接 `#include "graph.h"` 碰 Graph 结构体**（你只调 Service）；不许把假数据写死冒充数据库；不许用 `QMap` 充当业务索引（展示用容器可以）；不许用 `QString::fromLocal8Bit` 混编码（统一 UTF-8） |

---

## 0 部分：数据前置（D1–D7，约 20 h，由你负责）

> **为什么必须拆成四步而不是"全部爬完再开工"**：三人不能等你 5 天，所以 D1 先给"规矩"、D3 给"少量样本"、D7 给"全量"。你的交付顺序本身就是全组的开工信号。

| 编号 | 交付物 | 内容 | 完成标志 | 完成日 |
|---|---|---|---|---|
| P1 | `data/raw/SCHEMA.md` | 写死 L1 JSON Schema：`site/vertices/edges` 三数组、`vtype`（0 路口/1 建筑/2 设施/3 出入口）、`modes` 位掩码（bit0 步行/bit1 自行车/bit2 电瓶车）、`x,y` **米制局部坐标**（经纬度要投影）、双向路拆两条有向边 | 三人各回一句"确认"，**A、B 的 `types.h`、`schema.sql` 必须能对上** | D1 |
| P2 | `data/raw/site_000..009.json` | **10 个**真实校园/景区路网（OSM Overpass，或公开校园地图），每个 ≥20 顶点 / ≥200 有向边 / ≥10 类设施且 ≥50 个 | `python tools/check_scale.py --only 0..9` 全绿 | D3 |
| P3 | `data/raw/site_010..199.json` | 真实爬取 **20~30 个**（足够体现"接近实际"），其余用生成脚本**程序化补足到 200 个**；脚本 `tools/gen_sites.py` 放在 `data/` 下 | `python tools/check_scale.py` 全绿（找 B 要脚本） | D7 |
| P4 | `data/seed/users.json`、`data/seed/diaries.json` | ≥10 个测试用户（含兴趣标签）、≥50 篇中文日记（长文为主，供全文检索用例）；`diaries` 每条含 `site_id/title/tags/content/views` | 用 B 的导入工具能进库；搜索"食堂""银杏"能命中多篇 | D7 |

**爬取纪律**：只抓公开数据、遵守 robots 与限速、只做课程作业范围内使用；**爬虫脚本只是采集工具**（Python 可写），不参与评分考查，但**不要**把爬取数据里的脏字段直接塞进 JSON（缺 `length` 要用坐标算距离补齐，缺 `ideal_speed` 按道路类型给默认值并写进 SCHEMA.md）。

**节奏建议**：D1–D3 是数据最重的两天，先把 P1/P2 做扎实；D4–D7 只需跑脚本 + 补量。这周里你的编码只保 **C0（工程）和 C2（score.c）**，C1/C3 允许顺延 1–2 天。

---

## 1. 角色定位与职责边界

**你是"把算法变成能用程序的人"**：构建工程、写登录与四个功能界面、画地图、做类型转换、接入 AIGC、最终打包与统稿。你也是**第一个发现接口对不上的人**（因为所有模块都要在你这里拼起来），所以要尽早发现问题并推着 A/B 改。

**你独占的文件**：

```
source_code/CMakeLists.txt
src/app/main.cpp  loginwidget.*  mainwindow.*  mapcanvas.*
src/app/recommendwidget.*  navigationwidget.*  querywidget.*  diarywidget.*  aiwidget.*
src/app/services/*.{h,cpp}        ← 4 个 Service：推荐 / 路径 / 场所 / 日记
include/score.h   src/core/score.c
tests/test_score.c
run/（打包产物）  document/（统稿）  data/raw/、data/seed/、tools/gen_sites.py
```

**你会消费别人的东西**：A 的 `types.h/graph.h/sp.h/tsp.h/nearby.c`；B 的 `schema.sql/graph_io/import_to_sqlite/index.h/topk.h/compress.h/dbmanager`。

---

## 2. 对外接口契约（D1 冻结：Service 层是你与算法库之间的唯一桥）

```c
/* ============ include/score.h（你自己写的唯一算法模块） ============ */
double score_cosine(const double *a, const double *b, int dim);         /* 兴趣标签余弦 ∈ [0,1] */
double score_place(double norm_heat, double norm_rating, double sim);   /* 加权综合分 */
```

```cpp
/* ============ src/app/services/*.h（Qt 类型 ↔ C 结构的唯一转换点） ============ */
struct PlaceItem  { int vid; QString name, category; double heat, rating, score; };
struct PathPoint  { int vid; double x, y, t; QString name, mode; };  // mode: "walk"/"bike"/"ebike"

class RecommendService {                 // 用 B 的 topk + 你的 score.c
    QVector<PlaceItem> top10(int siteId, int userId, int strat);   // strat: 0 热度 1 评分 2 兴趣
    QVector<PlaceItem> searchByName(int siteId, const QString &kw);
    QVector<PlaceItem> searchByKeyword(int siteId, const QVector<QString> &kws, int strat);
};
class RouteService {                     // 用 A 的 dijkstra/astar/multimodal/tsp/nearby
    QVector<PathPoint> planSingle(int siteId, int srcVid, int dstVid, int strat, int hour);
        // strat: 0 最短距离 1 最短时间 2 多交通工具
    QVector<PathPoint> planMulti(int siteId, int srcVid, const QVector<int> &targets, int strat, int hour);
    QVector<PlaceItem> nearby(int siteId, int srcVid, const QString &category, double radius, int k);
};
class DiaryService {                     // 用 B 的 dbmanager + Huffman + 索引
    QVector<PlaceItem> listByView(int k);  QVector<PlaceItem> listByRating(int k);
    QVector<PlaceItem> searchExactTitle(const QString &title);
    QVector<PlaceItem> searchFullText(const QString &kw, int k);
    int  create(int userId, const QString &title, const QString &content, int siteId, const QString &tags);
    void view(int diaryId);  void rate(int diaryId, int userId, int score);
};
```

**转换铁律**：`QString → const char*` 用 `toUtf8().constData()`（**临时 QByteArray 要活过调用**）；`const char* → QString` 用 `QString::fromUtf8()`；`QVector<PathPoint>` 只在 Service 里生成，widget 只负责画。

---

## 3. 任务总览（12 项 / 63 h）

| 编号 | 任务 | 文件 | 工时 | 完成日 | 依赖 |
|---|---|---|---|---|---|
| C0 | CMake 工程 + 多用户登录 | `CMakeLists.txt`、`main.cpp`、`loginwidget.*` | 6h | D2 | P1 |
| C2 | 综合评分 + 余弦相似度 | `score.h`、`score.c`、`tests/test_score.c` | 4h | D3 | — |
| C1 | 主框架 + 四页签（桩数据） | `mainwindow.*`、四个空 widget | 6h | D4 | C0 |
| C3 | QPainter 地图画布 | `mapcanvas.*` | 6h | D6 | C1、B2 |
| C4 | 推荐页接入 Top-K | `recommendwidget.*`、`RecommendService` | 5h | D8 | C2、B6 |
| C5 | 导航页接入（单/多点/三策略） | `navigationwidget.*`、`RouteService` | 6h | D10 | C3、A5/A6/A7 |
| C6 | 场所查询页 | `querywidget.*` | 5h | D11 | C3、A9 |
| C7 | 日记撰写/浏览/评分/计数 | `diarywidget.*`、`DiaryService` | 6h | D12 | B8 |
| C8 | 日记精确查询 + 全文检索界面 | `diarywidget.*` | 5h | D13 | B3、B5 |
| C9 | AIGC 旅游动画（含本地降级） | `aiwidget.*` | 4h | D14 | C7 |
| C10 | 打包 `run.exe` + 提交包 | `run/`、`CMakeLists.txt` | 5h | D15 | 全部 |
| C11 | 文档统稿 + 答辩 PPT | `document/` | 5h | D18 | A11、B11 |

> 缓冲日：D5、D7、D16。
> **依赖都指向别人的截止日**，所以只要某天 18:00 你还没拿到接口，当天站会就提出来——不要自己憋着等。

---

## 4. 逐任务说明

### C0 · CMake 工程 + 多用户登录（D2，6h）
- 顶层 `CMakeLists.txt`：`algo_core` 静态库（A/B 的 `src/core/*.c`）+ `app` 可执行（Qt6 Widgets、Sql、Network），C++17；Windows 下用 MinGW 或 MSVC，`CMAKE_AUTOMOC ON`；
- 先把只有 `main.cpp + loginwidget` 的空壳编出来（哪怕算法库还是空的），**保证 `ctest`/编译随时是绿的**；
- `loginwidget`：用户名/密码输入 → `QCryptographicHash` 加盐哈希（salt 存 `users.salt`）→ 校验通过 `accept()`，否则提示；含"注册"按钮；
- 登录后把 `userId` 放进一个全局 `Session` 结构（或 `MainWindow` 构造函数传入），**不要用全局变量存密码**。

**验收**：`cmake -S . -B build && cmake --build build` 一步通过；用 `data/seed/users.json` 里的账号能登录；错密码被拒；密码在库里不是明文。
**commit**：`feat(ui): CMake 工程与多用户登录`

### C2 · 综合评分与余弦相似度（D3，4h）
**这是你唯一的手写算法，答辩要讲。**
- `score_cosine`：`dot(a,b) / (|a| |b|)`，`|a|==0` 返回 0；输入是用户兴趣标签向量与景点标签向量（One-hot 或 0/1 权重）；
- `score_place`：`w1*norm_heat + w2*norm_rating + w3*sim`，权重可配（如 0.4/0.3/0.3），并做归一化（热度按最大值除）；
- 为什么推荐分**先算分再交给 Top-K 堆**：评分 `O(N)` + 取 Top-10 `O(N log 10)`，整体不排序。

**验收**：手算 2 组样本与程序一致；余弦 ∈ [0,1]；空向量不崩。
**commit**：`feat(score): 综合评分与兴趣余弦相似度`

### C1 · 主框架 + 四页签（D4，6h）
- `QMainWindow` + `QTabWidget`：「旅游推荐 / 路线规划 / 场所查询 / 旅游日记」，顶部显示当前用户与当前景区下拉框；
- 四个页面先用**桩数据**（写死的 3 条）把界面与列表跑通，**不要等算法**；
- 状态栏显示当前景区与数据规模（`n 顶点 / m 条边`），后面排查问题靠它。

**验收**：程序起来、四个标签能切、切景区下拉框不崩。
**commit**：`feat(ui): 主框架与四大功能页签（桩数据）`

### C3 · QPainter 地图画布（D6，6h）
- `MapCanvas : QWidget`，重写 `paintEvent`；输入：当前 site 的顶点坐标（从 `graph_load_from_db` → `Graph` 的 `vx/vy`，或直接读 `vertices` 表，但通过 Service 传）；
- 坐标变换：`sx = margin + (x - minX) * s`，`sy = height - margin - (y - minY) * s`（**y 轴翻转**否则上下颠倒）；`s` 取能全部塞进画布的最大比例；
- 画：边（细灰线，按 `road_type` 区分步行/自行车道）、顶点（小圆点，建筑/设施不同颜色）、设施名（可开关）、高亮路径（粗线 + 沿边方向箭头）；
- 交互：点击顶点选中、滚轮缩放、拖拽平移（至少要有缩放与"适应窗口"按钮）；
- **路径高亮入口**：`void setPath(const QVector<PathPoint> &pts)`，`paintEvent` 里按 `vids` 顺序连线。

**验收**：1000+ 顶点画面不卡（<100ms 重绘）；缩放后点选位置仍准；传入路径能高亮成一条红色粗线。
**commit**：`feat(ui): QPainter 绘制路网与路径高亮`

### C4 · 推荐页接入 Top-K（D8，5h）
- `RecommendService::top10`：取当前 site 的景点（`vtype=1`），算 `score[]`（用 C2），调 `topk_select(score, ids, n, 10, out)`；**不要在 Qt 里写 `std::sort`**；
- 三枚按钮/下拉：按热度 / 按评分 / 按兴趣（兴趣取 `users.interests`）；
- 列表显示排名、名称、类别、分数；点击某行 → 触发跳转到导航页并设为终点（联动加分项）；
- 另加一个"关键字查询"输入框：调 B 的索引（类别/标签）后取 Top-10，**不同关键字可切换排序策略**（题目要求）。

**验收**：工具条显示"候选 120 个 → Top-10"；热度和评分榜不同；兴趣切换后首位变化合理。
**commit**：`feat(ui): 推荐页接入 Top-K 与排序策略切换`

### C5 · 导航页接入（D10，6h）
- 上半：策略单选（最短距离 / 最短时间 / 多交通工具）+ 出发时刻 `QSpinBox(0–23)` + 起点/终点下拉；
- 下半：`MapCanvas` + 路径详情表（第几步、顶点名、累计距离、累计时间）；
- 单点：`RouteService::planSingle` → `dijkstra_dist` / `dijkstra_time` / `dijkstra_multimodal` → `path_reconstruct`；
- 多点：`QListWidget` 勾选多个目标 + "返回起点" → 算 `mat` → `tsp_2opt` → 逐段 `path_reconstruct` → 在画布上画成**环线**；
- 时间策略要能看到"改变出发时刻路线变化"（题目要求：拥挤度随时间变化）；
- 多交通：路径详情里标出换乘点与交通方式（步行/自行车/电瓶车）。

**验收**：三个策略对同一对起终点都能出结果且距离/时间数字与 A 的 demo 一致；多交通路径里出现至少一次换乘（在允许的图上）；多点环线首尾都是起点。
**commit**：`feat(ui): 导航页接入算法与策略切换`
**完成后动作**：把截图贴进 `document/` 给报告用（至少 3 张：单点、多点、多交通）。

### C6 · 场所查询页（D11，5h）
- 选一个顶点（画布点选或下拉）+ 类别下拉（来自当前 site 的 `category` 去重）+ 半径滑块（100–1000 m）+ Top-K 数；
- `RouteService::nearby`：拉候选（类别索引/`SELECT id FROM vertices WHERE site_id=? AND category=?`）→ `nearby_query` → 表格显示 名称 / 类别 / **路径距离（米）** / 预计时间；
- 表头写"距离（路径）"，**不要叫"直线距离"**，报告里也要写清区别；
- 可在结果里点一行跳到导航。

**验收**：对"寝室"查"食堂"，返回按距离升序；把半径从 100 调大结果增多；路径距离与导航页出现的距离一致。
**commit**：`feat(ui): 场所查询页按类别过滤与路径距离展示`

### C7 · 日记撰写/浏览/评分/计数（D12，6h）
- 列表页：标题、作者、浏览量（热度）、平均分、标签；排序下拉（浏览量/评分/兴趣）；
- 撰写页：`QTextEdit` 正文 + 图片/视频添加（`QFileDialog` 复制到 `data/media/`，路径存 `media_json`）+ 关联景区/标签；
- 详情页：正文显示（走 `diary_open` 解压/读取）、评分（1–5 星按钮 → `diary_rate`）、**每打开一次 `views+1`**；
- 删除（仅作者本人可删，带确认框）。

**验收**：新建后立即出现在列表；重复打开同一篇 `views` 递增且排行榜变化；同一用户重复评分不重复计数（覆盖）。
**commit**：`feat(ui): 日记撰写、浏览、评分与热度`

### C8 · 精确查询 + 全文检索界面（D13，5h）
- 顶部搜索框，模式切换：「标题精确」→ `DiaryService::searchExactTitle`（B 的哈希，O(1)）；「全文检索」→ `searchFullText`（B 的倒排 + TF-IDF，按相关性排序）；
- 显示：结果条数、每条的相关性分数；高亮命中的词（可选加分）；
- 明确不许每次输入都 `SELECT ... LIKE`：**所有查询走 B 的索引**。

**验收**：标题精确搜"银杏大道"只命中 1 篇；全文搜"食堂"命中多篇且首条最相关；搜不存在的词返回 0 条不崩。
**commit**：`feat(ui): 日记标题精确查询与全文检索`

### C9 · AIGC 旅游动画（D14，4h）
- 入口：在日记详情页选"生成旅游动画"→ 用该日记的图片 + 标题/正文摘要组装 prompt → `QNetworkAccessManager` POST 到多模态大模型 API（key 存本地配置，**不进仓库**，`.env` 已在 `.gitignore`）；
- **必须做本地降级**：无网络/无 key/接口失败时，用 `QPropertyAnimation` 或定时器切换图片 + 字幕淡入做一段转场动画（保证 demo 一定播得出来）；
- 生成中显示进度条；结果视频存 `data/video/<diary_id>.mp4`，用 `QMediaPlayer` 播放。

**验收**：拔网线时能播降级动画；有 key 时能拿到视频或至少明确报错原因；key 没被提交到 git。
**commit**：`feat(ai): AIGC 动画生成与本地降级`

### C10 · 打包 + 提交包（D15，5h）
- `windeployqt --release build/app.exe` 收集 Qt DLL；把 `data/travel.db`（含 200 个 site 的库）、`data/media/` 一并放进 `run/`；
- 用 **Inno Setup 或压缩包**做成 `姓名1-姓名2-姓名3/` 目录：`report.doc`、`run/run.exe`（+ 依赖）、`source_code/`、`document/`、`data/`；
- 找一台**没装 Qt 的电脑**（或新用户账户）双击验证能起来；确认库是**带数据**的（不能空库）。

**验收**：干净机器双击 `run.exe` 能登录、能查推荐/路线/日记；`data/travel.db` 的 site 数 ≥200。
**commit**：`chore(release): windeployqt 打包 run.exe 与提交包`

### C11 · 文档统稿 + 答辩 PPT（D16–D18，5h）
八项文档的分工：任务描述/功能需求/总体方案（你统稿）、数据结构与数据字典（A+B 写，你合并）、各模块设计说明（三人各写自己那份，**你负责合并格式**）、执行结果与测试（A/B 的 CSV + 你的界面截图）、评价与改进（三人合写）、用户使用说明（你写）。PPT 按"演示两条完整链路 + 算法对比"组织。
**commit**：`docs: 统稿八项文档与答辩 PPT`

---

## 5. 每日节奏与交付节点

```
每天 09:30 站会：昨天 push、今天提交哪条、卡在哪；有接口没拿到就当场提
每天收工：cmake --build → 跑一遍程序不崩 → commit → push（feature/ui-integration）
D1  P1 SCHEMA.md 交付 + 三人确认 → push（数据契约冻结）
D3  P2 10 个样本 + C2 + C0 完成 → push（这是 A/B 能用真实数据调试的前提）
D4  数据 P3/P4 开始跑脚本；C1 主框架完成
D5  每周 PR（v0.1）：登录 + 推荐 + 单点路径可演示
D7  P3/P4 全量数据交付；C3 地图画布完成
D12 每周 PR（v0.2）：四大功能全部走通
D15 run.exe 打包完成 + 干净机验证
D18 合 main + tag v1.0 + 提交包
```

**必须主动通知别人的时点**：D1（Schema 冻结）、D3（10 个样本就绪，A/B 可改用真实数据）、D7（200 个 site + 种子数据就绪）。

---

## 6. 答辩你必须能讲清的 4 件事

1. **数据链路**：爬取 → 归一化 JSON → SQLite → 内存索引/前向星 → 算法 → 界面，以及为什么每一层都要有（别让"爬完直接进算法"的口头描述糊过去）。
2. **双写一致**：为什么必须先落库再改内存索引；新建日记后为什么能立刻被搜到。
3. **评分与排序策略**：`score_place` 的三项权重、余弦相似度怎么算、为什么推荐用堆 Top-K 而不是全排序。
4. **可用性设计**：为什么场所查询要显示"路径距离（米）"而不是直线距离、多交通工具下换乘点怎么在界面上标识、AIGC 断网时的降级方案是什么。

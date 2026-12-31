# P1 · L1 JSON Schema（W1 契约冻结）

> 本文件是 `site_000..199.json` 的结构契约，与 `data/schema.sql`、`source_code/include/types.h` **三处命名一致**，
> 是 W1 契约冻结的全部内容。A 据此写 `types.h`，C 据此写 `schema.sql`，B 据此写 `import_to_sqlite.c`。

## 1. 顶层结构

```json
{
  "site_id": 0,
  "name": "示例校园",
  "kind": "campus",
  "city": "北京",
  "vertices": [
    {"id": 0, "name": "南门", "vtype": 3, "category": "出入口", "x": 0.0, "y": 0.0},
    {"id": 1, "name": "图书馆", "vtype": 1, "category": "图书馆", "x": 35.5, "y": 120.0},
    {"id": 2, "name": "食堂", "vtype": 2, "category": "食堂", "x": 80.0, "y": 90.0}
  ],
  "edges": [
    {"id": 0, "from_v": 0, "to_v": 1, "length": 125.0, "ideal_speed": 1.2, "modes": 1, "road_type": "walk"},
    {"id": 1, "from_v": 1, "to_v": 0, "length": 125.0, "ideal_speed": 1.2, "modes": 1, "road_type": "walk"}
  ]
}
```

## 2. 字段契约（三处必须一字不差）

| 字段 | 所在层 | 类型 | 取值与语义 |
|---|---|---|---|
| `site_id` | 顶层 | int | 景区/校园编号，与 `sites.id`、`Graph.site_id` 一致 |
| `name` | 顶层 / vertex | string | 景区/校园名、顶点名 |
| `kind` | 顶层 | string | `campus`（校园）/ `scenic`（景区） |
| `vtype` | vertex | int | **0** 路口 / **1** 建筑（景点、教学楼等） / **2** 服务设施 / **3** 出入口 |
| `category` | vertex | string | 设施类别名（商店、饭店、洗手间、图书馆、食堂、超市、咖啡馆等，≥10 种） |
| `x`, `y` | vertex | double | **米制局部坐标**，单位米；仅用于绘图与可视化，排序禁止使用直线距离 |
| `length` | edge | double | 道路长度，单位**米**；双向道路必须拆为两条反向有向边 |
| `ideal_speed` | edge | double | 理想速度，单位**米/秒**（步行 1.2、自行车 4.5、电瓶车 6） |
| `modes` | edge | int | **位掩码**：bit0(`1`)=步行、bit1(`2`)=自行车、bit2(`4`)=电瓶车；可组合 |
| `from_v`, `to_v` | edge | int | 有向边起终点，指向 `vertices[].id`（局部下标 `0..n-1`） |
| `road_type` | edge | string | 道路类型辅助标注（`walk` / `bicycle` / `ebike` / `mixed`） |

**拥挤度约定**：`congestion(hour) ∈ (0, 1]`，由 `graph_congestion()` 按出发时刻计算，真实速度 = `congestion(hour) × ideal_speed`，边时间权 = `length / 真实速度`；不写进 JSON，由生成参数与图模块共同约定。

## 3. 三处命名映射（JSON / SQL / C 内存结构）

| JSON 字段 | SQLite 列 | `types.h` 成员 |
|---|---|---|
| `vtype` | `vertices.vtype` | `Graph.vtype[]` |
| `modes` | `edges.modes` | `Graph.modes[]` |
| `x`, `y` | `vertices.x`, `vertices.y` | `Graph.vx[]`, `Graph.vy[]` |
| `length` | `edges.length` | `Graph.wlen[]` |
| `ideal_speed` | `edges.ideal_speed` | 折算进 `Graph.wtime[] = wlen / ideal_speed` |
| `from_v`, `to_v` | `edges.from_v`, `edges.to_v` | `Graph.head[]` / `to[]` / `next[]`（前向星） |
| `id`（edge） | `edges.id` | `Graph.eid[]` |

## 4. 规模硬指标（PPT 第 9 页）

- 景区与校园 ≥ **200** 个（`site_000.json .. site_199.json`）
- 每 site 建筑物/景点 ≥ **20** 个；服务设施 ≥ **10 种、≥ 50 个**
- 每 site 内部道路图有向边 ≥ **200** 条（双向路拆两条）
- 系统用户 ≥ **10** 人；种子日记 ≥ **50** 篇

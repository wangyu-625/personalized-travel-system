# S2 · 数据字典（与 `data/schema.sql` 一一对应）

| 表名 | 用途 | 关键字段 | 规模下限 |
|---|---|---|---|
| `sites` | 景区与校园主表 | `id`, `name`, `kind`, `city`, `heat`, `rating` | 200 行 |
| `vertices` | 顶点：路口/建筑/设施/出入口 | `site_id`, `local_vid`, `vtype`, `category`, `x`, `y`（米制） | 每 site ≥20 建筑、≥10 类设施且 ≥50 个 |
| `edges` | 有向道路边（双向路两条） | `site_id`, `from_v`, `to_v`, `length`（米）, `ideal_speed`（米/秒）, `modes`（位掩码） | 每 site ≥200 条 |
| `users` | 多用户账号与兴趣标签 | `username`, `password_hash`, `salt`, `interest_tags` | ≥10 行 |
| `diaries` | 旅游日记（浏览量即热度） | `author_id`, `title`, `destination_id`, `content`, `views`, `avg_rating`, `compressed_path` | ≥50 行 |
| `diary_ratings` | 用户评分（主键去重） | `diary_id`, `user_id`, `score` (1–5) | 一行一人一日记 |

## 字段取值约定

- `vtype`：`0` 路口 / `1` 建筑 / `2` 服务设施 / `3` 出入口
- `modes` 位掩码：`1` 步行 / `2` 自行车 / `4` 电瓶车，可组合（如 `3` = 步行 + 自行车）
- `length` 单位米；`ideal_speed` 单位米/秒；真实速度 = `congestion(hour) × ideal_speed`
- `x, y` 为米制局部坐标，仅用于 QPainter 绘图，**场所查询排序严禁使用直线距离**
- `compressed_path` 指向 Huffman 压缩后的日记正文文件，读出时 `huff_decode` 还原

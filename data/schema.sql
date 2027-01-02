-- S2 · SQLite DDL（W1 契约冻结，与 data/raw/SCHEMA.md 字段一致）
PRAGMA foreign_keys = ON;

DROP TABLE IF EXISTS diary_ratings;
DROP TABLE IF EXISTS diaries;
DROP TABLE IF EXISTS users;
DROP TABLE IF EXISTS edges;
DROP TABLE IF EXISTS vertices;
DROP TABLE IF EXISTS sites;

-- 景区 / 校园
CREATE TABLE sites (
    id          INTEGER PRIMARY KEY,
    name        TEXT    NOT NULL,
    kind        TEXT    NOT NULL CHECK (kind IN ('campus', 'scenic')),
    city        TEXT    DEFAULT '',
    heat        INTEGER NOT NULL DEFAULT 0,
    rating      REAL    NOT NULL DEFAULT 0.0,
    created_at  TEXT    DEFAULT (datetime('now'))
);

-- 顶点：交叉口、建筑物、服务设施、出入口
CREATE TABLE vertices (
    id          INTEGER PRIMARY KEY,
    site_id     INTEGER NOT NULL REFERENCES sites(id) ON DELETE CASCADE,
    local_vid   INTEGER NOT NULL,          -- 对应 JSON vertices[].id，0..n-1
    name        TEXT    NOT NULL,
    vtype       INTEGER NOT NULL CHECK (vtype BETWEEN 0 AND 3),
                                           -- 0 路口 / 1 建筑 / 2 设施 / 3 出入口
    category    TEXT    DEFAULT '',
    x           REAL    NOT NULL,          -- 米制局部坐标
    y           REAL    NOT NULL,
    UNIQUE (site_id, local_vid)
);

-- 有向边：双向道路拆成两条反向记录
CREATE TABLE edges (
    id           INTEGER PRIMARY KEY,
    site_id      INTEGER NOT NULL REFERENCES sites(id) ON DELETE CASCADE,
    from_v       INTEGER NOT NULL,          -- 对应 vertices.local_vid
    to_v         INTEGER NOT NULL,          -- 对应 vertices.local_vid
    length       REAL    NOT NULL CHECK (length > 0),   -- 米
    ideal_speed  REAL    NOT NULL CHECK (ideal_speed > 0), -- 米/秒
    modes        INTEGER NOT NULL CHECK (modes BETWEEN 1 AND 7),
                                            -- bit0 步行 / bit1 自行车 / bit2 电瓶车
    road_type    TEXT    DEFAULT 'walk'
);

-- 多用户
CREATE TABLE users (
    id            INTEGER PRIMARY KEY,
    username      TEXT    NOT NULL UNIQUE,
    password_hash TEXT    NOT NULL,
    salt          TEXT    NOT NULL,
    interest_tags TEXT    DEFAULT '',       -- 逗号分隔兴趣标签
    created_at    TEXT    DEFAULT (datetime('now'))
);

-- 旅游日记
CREATE TABLE diaries (
    id               INTEGER PRIMARY KEY,
    author_id        INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    title            TEXT    NOT NULL,
    destination_id   INTEGER REFERENCES sites(id) ON DELETE SET NULL,
    tags             TEXT    DEFAULT '',
    content          TEXT    NOT NULL,
    media_paths      TEXT    DEFAULT '',
    views            INTEGER NOT NULL DEFAULT 0,   -- 浏览量即热度
    avg_rating       REAL    NOT NULL DEFAULT 0.0,
    compressed_path  TEXT    DEFAULT '',           -- Huffman 压缩落盘路径
    created_at       TEXT    DEFAULT (datetime('now'))
);

-- 评分去重：同一用户对同一篇日记只计一次
CREATE TABLE diary_ratings (
    diary_id   INTEGER NOT NULL REFERENCES diaries(id) ON DELETE CASCADE,
    user_id    INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    score      INTEGER NOT NULL CHECK (score BETWEEN 1 AND 5),
    created_at TEXT    DEFAULT (datetime('now')),
    PRIMARY KEY (diary_id, user_id)
);

-- 索引：支撑非 O(n) 查询与图加载
CREATE INDEX idx_vertices_site      ON vertices(site_id);
CREATE INDEX idx_vertices_category  ON vertices(site_id, category);
CREATE INDEX idx_edges_site_from    ON edges(site_id, from_v);
CREATE INDEX idx_diaries_dest       ON diaries(destination_id);
CREATE INDEX idx_diaries_author     ON diaries(author_id);
CREATE INDEX idx_diaries_title      ON diaries(title);

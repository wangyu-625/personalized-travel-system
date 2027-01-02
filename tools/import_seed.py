#!/usr/bin/env python3
"""把 data/raw/site_*.json、data/seed/users.json、diaries.json 导入 SQLite。

用法：python tools/import_seed.py [db_path]
默认库路径为 data/travel.db（需先应用 data/schema.sql）。
导入顺序 sites → users → diaries → diary_ratings（满足外键依赖）。
日记正文以原文存入 diaries.content（压缩落盘由应用层 dbmanager 负责，
种子数据保持明文便于直接查询与全文检索验收）。
"""
import json
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SEED = ROOT / "data" / "seed"
RAW = ROOT / "data" / "raw"


def load_sites():
    sites = []
    for p in sorted(RAW.glob("site_*.json")):
        s = json.loads(p.read_text(encoding="utf-8"))
        sites.append({
            "id": s["site_id"],
            "name": s["name"],
            "kind": s["kind"],
            "city": s.get("city", ""),
            "heat": 0,
            "rating": 0.0,
        })
    return sites


def main():
    db_path = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / "data" / "travel.db")
    conn = sqlite3.connect(db_path)
    conn.execute("PRAGMA foreign_keys = ON")
    cur = conn.cursor()

    sites = load_sites()
    users = json.loads((SEED / "users.json").read_text(encoding="utf-8"))
    diaries = json.loads((SEED / "diaries.json").read_text(encoding="utf-8"))

    cur.execute("DELETE FROM diary_ratings")
    cur.execute("DELETE FROM diaries")
    cur.execute("DELETE FROM users")
    cur.execute("DELETE FROM sites")

    for s in sites:
        cur.execute(
            "INSERT INTO sites (id, name, kind, city, heat, rating) "
            "VALUES (?,?,?,?,?,?)",
            (s["id"], s["name"], s["kind"], s["city"], s["heat"], s["rating"]),
        )

    for u in users:
        cur.execute(
            "INSERT INTO users (id, username, password_hash, salt, interest_tags, created_at) "
            "VALUES (?,?,?,?,?,?)",
            (u["id"], u["username"], u["password_hash"], u["salt"],
             u.get("interest_tags", ""), u.get("created_at")),
        )

    for d in diaries:
        cur.execute(
            "INSERT INTO diaries (id, author_id, title, destination_id, tags, content, "
            "media_paths, views, avg_rating, compressed_path, created_at) "
            "VALUES (?,?,?,?,?,?,?,?,?,?,?)",
            (d["id"], d["author_id"], d["title"], d["destination_id"],
             d.get("tags", ""), d["content"], d.get("media_paths", ""),
             d.get("views", 0), d.get("avg_rating", 0.0),
             d.get("compressed_path", ""), d.get("created_at")),
        )
        for r in d.get("ratings", []):
            cur.execute(
                "INSERT INTO diary_ratings (diary_id, user_id, score) VALUES (?,?,?)",
                (d["id"], r["user_id"], r["score"]),
            )

    conn.commit()

    ns = cur.execute("SELECT COUNT(*) FROM sites").fetchone()[0]
    nu = cur.execute("SELECT COUNT(*) FROM users").fetchone()[0]
    nd = cur.execute("SELECT COUNT(*) FROM diaries").fetchone()[0]
    nr = cur.execute("SELECT COUNT(*) FROM diary_ratings").fetchone()[0]
    conn.close()
    print(f"imported: sites={ns} users={nu} diaries={nd} ratings={nr} -> {db_path}")


if __name__ == "__main__":
    main()

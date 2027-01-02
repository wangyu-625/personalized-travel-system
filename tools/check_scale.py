#!/usr/bin/env python3
"""B10 · 数据规模断言脚本（任务书 B-哈希-检索-TopK.md §B10）

用法：
    python tools/check_scale.py [db_path]
默认检查 data/travel.db；全部指标达标退出码 0，任何一条不满足退出码 1。

硬指标（PPT 第 9 / 17 / 19 页 + 任务书 B10）：
    1. sites  >= 200
    2. 每个 site：vertices >= 20（其中 vtype=1 建筑/景点 >= 20）
    3. 每个 site：服务设施（vtype=2）>= 50 个，且设施类别（去重 category）>= 10 种
    4. 每个 site：有向边 edges >= 200 条
    5. users >= 10
    6. diaries >= 50
"""
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DB = ROOT / "data" / "travel.db"

MIN_SITES = 200
MIN_USERS = 10
MIN_DIARIES = 50
MIN_SITE_VERTICES = 20
MIN_SITE_BUILDINGS = 20
MIN_SITE_EDGES = 200
MIN_SITE_FACILITIES = 50
MIN_SITE_FACILITY_KINDS = 10


def main() -> int:
    db_path = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_DB
    if not db_path.is_file():
        print(f"[FAIL] 数据库不存在: {db_path}")
        print("       请先运行导入工具（B9 import_to_sqlite）或指定正确的 db_path。")
        return 1

    try:
        conn = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    except sqlite3.Error as exc:
        print(f"[FAIL] 无法打开数据库 {db_path}: {exc}")
        return 1

    errors = []

    def check_min(label: str, actual: int, minimum: int) -> None:
        ok = actual >= minimum
        print(f"[{'PASS' if ok else 'FAIL'}] {label}: {actual}（要求 >= {minimum}）")
        if not ok:
            errors.append(f"{label} 仅 {actual}，低于下限 {minimum}")

    try:
        cur = conn.cursor()

        # ---- 全局规模 ----
        n_sites = cur.execute("SELECT COUNT(*) FROM sites").fetchone()[0]
        n_users = cur.execute("SELECT COUNT(*) FROM users").fetchone()[0]
        n_diaries = cur.execute("SELECT COUNT(*) FROM diaries").fetchone()[0]
        n_vertices = cur.execute("SELECT COUNT(*) FROM vertices").fetchone()[0]
        n_edges = cur.execute("SELECT COUNT(*) FROM edges").fetchone()[0]
        print(f"[INFO] 数据库: {db_path}")
        print(f"[INFO] 总量: sites={n_sites} vertices={n_vertices} edges={n_edges} "
              f"users={n_users} diaries={n_diaries}")

        check_min("sites 总数", n_sites, MIN_SITES)
        check_min("users 总数", n_users, MIN_USERS)
        check_min("diaries 总数", n_diaries, MIN_DIARIES)

        # ---- 逐 site 规模 ----
        rows = cur.execute(
            """
            SELECT s.id,
                   (SELECT COUNT(*) FROM vertices v WHERE v.site_id = s.id) AS nv,
                   (SELECT COUNT(*) FROM vertices v
                     WHERE v.site_id = s.id AND v.vtype = 1) AS nb,
                   (SELECT COUNT(*) FROM vertices v
                     WHERE v.site_id = s.id AND v.vtype = 2) AS nf,
                   (SELECT COUNT(DISTINCT v.category) FROM vertices v
                     WHERE v.site_id = s.id AND v.vtype = 2
                       AND v.category <> '') AS ncat,
                   (SELECT COUNT(*) FROM edges e WHERE e.site_id = s.id) AS ne
            FROM sites s
            ORDER BY s.id
            """
        ).fetchall()
        conn.close()
    except sqlite3.Error as exc:
        print(f"[FAIL] 查询失败（表结构是否已按 data/schema.sql 建好？）: {exc}")
        conn.close()
        return 1

    if not rows:
        print("[FAIL] sites 表为空；无法检查逐 site 指标")
        return 1

    mins = {
        "nv": (None, None, "每 site 顶点数"),
        "nb": (None, None, "每 site 建筑/景点数(vtype=1)"),
        "nf": (None, None, "每 site 服务设施数(vtype=2)"),
        "ncat": (None, None, "每 site 设施类别数(distinct category)"),
        "ne": (None, None, "每 site 有向边数"),
    }
    bad = {k: [] for k in mins}
    limits = {
        "nv": MIN_SITE_VERTICES,
        "nb": MIN_SITE_BUILDINGS,
        "nf": MIN_SITE_FACILITIES,
        "ncat": MIN_SITE_FACILITY_KINDS,
        "ne": MIN_SITE_EDGES,
    }

    for site_id, nv, nb, nf, ncat, ne in rows:
        vals = {"nv": nv, "nb": nb, "nf": nf, "ncat": ncat, "ne": ne}
        for key, val in vals.items():
            if mins[key][0] is None or val < mins[key][0]:
                mins[key] = (val, site_id, mins[key][2])
            if val < limits[key]:
                bad[key].append((site_id, val))

    for key in ("nv", "nb", "nf", "ncat", "ne"):
        label = mins[key][2]
        mn, sid, _ = mins[key]
        limit = limits[key]
        ok = len(bad[key]) == 0
        print(f"[{'PASS' if ok else 'FAIL'}] {label}: 最小 {mn}（site_id={sid}，要求 >= {limit}）")
        if not ok:
            preview = ", ".join(f"site {s}:{v}" for s, v in bad[key][:8])
            more = "" if len(bad[key]) <= 8 else f" 等共 {len(bad[key])} 个"
            errors.append(f"{label} 有 {len(bad[key])} 个 site 不达标（{preview}{more}）")

    # 附加参考：外键完整性（不达标仅提示，不计入硬指标）
    try:
        conn2 = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
        fk_bad = conn2.execute("PRAGMA foreign_key_check").fetchall()
        conn2.close()
        if fk_bad:
            print(f"[INFO] 外键检查发现 {len(fk_bad)} 条异常（前 3 条: {fk_bad[:3]}）")
        else:
            print("[INFO] 外键检查通过（0 条异常）")
    except sqlite3.Error:
        pass

    if errors:
        print(f"\n[RESULT] 规模校验失败：共 {len(errors)} 类指标不达标")
        for e in errors:
            print(f"  - {e}")
        return 1

    print("\n[RESULT] 全部规模指标达标")
    return 0


if __name__ == "__main__":
    sys.exit(main())

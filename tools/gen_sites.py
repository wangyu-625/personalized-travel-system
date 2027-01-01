#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""P2 · 200 个景区/校园路网生成器（契约见 data/raw/SCHEMA.md）

用法：
    python tools/gen_sites.py              # 生成 data/raw/site_000..199.json 并自检
    python tools/gen_sites.py --count 5    # 只生成前 5 个（调试）
    python tools/gen_sites.py --check      # 只校验 data/raw 下已有 site_*.json

生成约定：
    - 每条边只标一个交通方式位（modes 单 bit）：walk=1 / bicycle=2 / ebike=4；
      同一路段允许多种方式时拆成平行边（同 from_v/to_v 各一条 walk 边与 bicycle/ebike 边），
      保证 ideal_speed 与 modes 一一对应，符合 graph_edge_time 按边计时的设定。
    - 双向道路拆两条反向有向边；length 为两端点欧氏距离（米，保留 1 位小数）。
    - x / y 为米制局部坐标，仅用于绘图，不可用于场所查询排序。
    - 校园（campus）：步行道 + 自行车道；景区（scenic）：步行道 + 电瓶车固定线路。
    - 结果完全确定（随机种子 = 1000 + site_id），重复运行逐字节一致。
"""

import argparse
import json
import math
import random
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RAW_DIR = ROOT / "data" / "raw"

COLS, ROWS = 6, 5                      # 路口网格 6×5 = 30 个
SPEED = {"walk": 1.2, "bicycle": 4.5, "ebike": 6.0}
MODE_BIT = {"walk": 1, "bicycle": 2, "ebike": 4}

CITIES = [
    "北京", "上海", "广州", "深圳", "杭州", "南京", "成都", "武汉",
    "西安", "重庆", "天津", "苏州", "青岛", "厦门", "长沙", "郑州",
    "昆明", "大连", "哈尔滨", "济南", "合肥", "福州", "南昌", "贵阳",
]
CAMPUS_PREFIX = [
    "星海", "明德", "博雅", "青梧", "云杉", "知行", "启明", "致远",
    "东华", "北辰", "南屏", "西岭", "松涛", "银杏", "白鹭", "丹霞",
    "翠微", "兰亭", "紫竹", "碧水",
]
CAMPUS_SUFFIX = [
    "大学", "学院", "理工大学", "师范大学", "科技大学", "财经大学",
    "外国语大学", "医科大学",
]
SCENIC_PREFIX = [
    "翠湖", "玉泉", "青峰", "云台", "松岭", "枫林", "灵谷", "碧云",
    "天目", "栖霞", "白鹿", "石林", "龙潭", "凤鸣", "燕山", "洞庭",
    "桃花", "竹海", "梅岭", "荷塘",
]
SCENIC_SUFFIX = [
    "公园", "景区", "风景区", "古镇", "森林公园", "旅游区", "文化园",
]

BUILDING_PLAN = {
    "campus": {
        "教学楼": 3, "实验楼": 3, "办公楼": 2, "宿舍楼": 4,
        "图书馆": 2, "体育馆": 2, "礼堂": 2, "艺术楼": 2,
    },  # 20 个起步
    "scenic": {
        "景点": 5, "观景台": 4, "古建筑": 4, "展馆": 3,
        "纪念堂": 2, "亭台": 4,
    },  # 22 个起步
}
FACILITY_CATS = [
    "商店", "饭店", "洗手间", "食堂", "超市", "咖啡馆",
    "医务室", "ATM", "充电桩", "售票处", "饮水处", "休息区",
]
FACILITY_MIN_TOTAL = 52                # 硬指标 ≥50，留 2 个余量


def _unique_site_name(rng, kind, used, city):
    prefix_pool, suffix_pool = (
        (CAMPUS_PREFIX, CAMPUS_SUFFIX) if kind == "campus" else (SCENIC_PREFIX, SCENIC_SUFFIX)
    )
    while True:
        name = city + rng.choice(prefix_pool) + rng.choice(suffix_pool)
        if name not in used:
            used.add(name)
            return name


def make_site(site_id, site_name, kind, city):
    rng = random.Random(1000 + site_id)
    cw = rng.uniform(85.0, 105.0)       # 网格单元宽（米）
    ch = rng.uniform(80.0, 100.0)       # 网格单元高（米）

    vertices = []
    roads = {}

    def add_vertex(name, vtype, category, x, y):
        vid = len(vertices)
        vertices.append({
            "id": vid, "name": name, "vtype": vtype,
            "category": category, "x": round(float(x), 1), "y": round(float(y), 1),
        })
        return vid

    # 1) 路口（vtype=0），轻微抖动避免横平竖直
    road_vid = {}
    for j in range(ROWS):
        for i in range(COLS):
            x = i * cw + rng.uniform(-0.10, 0.10) * cw
            y = j * ch + rng.uniform(-0.10, 0.10) * ch
            roads[(i, j)] = (x, y)
            road_vid[(i, j)] = add_vertex("交叉口%d-%d" % (i + 1, j + 1), 0, "", x, y)

    edges = []

    def add_arc(u, v, mode, road_type=None):
        dx = vertices[u]["x"] - vertices[v]["x"]
        dy = vertices[u]["y"] - vertices[v]["y"]
        length = max(round(math.hypot(dx, dy), 1), 0.5)
        edges.append({
            "id": len(edges), "from_v": u, "to_v": v,
            "length": length, "ideal_speed": SPEED[mode],
            "modes": MODE_BIT[mode], "road_type": road_type or mode,
        })

    def add_bidir(u, v, mode, road_type=None):
        add_arc(u, v, mode, road_type)
        add_arc(v, u, mode, road_type)

    # 2) 网格道路：步行道全程覆盖；校园加自行车道（全部网格边）；景区加电瓶车固定线路
    grid_undirected = []
    for j in range(ROWS):
        for i in range(COLS - 1):
            grid_undirected.append(((i, j), (i + 1, j)))
    for j in range(ROWS - 1):
        for i in range(COLS):
            grid_undirected.append(((i, j), (i, j + 1)))

    for a, b in grid_undirected:
        add_bidir(road_vid[a], road_vid[b], "walk")

    if kind == "campus":
        for a, b in grid_undirected:
            add_bidir(road_vid[a], road_vid[b], "bicycle")
    else:
        ebus_undirected = []
        for j in range(ROWS):
            for i in range(COLS - 1):
                if j in (0, ROWS // 2, ROWS - 1):
                    ebus_undirected.append(((i, j), (i + 1, j)))
        for j in range(ROWS - 1):
            for i in range(COLS):
                if i in (0, COLS // 2, COLS - 1):
                    ebus_undirected.append(((i, j), (i, j + 1)))
        for a, b in ebus_undirected:
            add_bidir(road_vid[a], road_vid[b], "ebike")

    # 3) 建筑（vtype=1）与设施（vtype=2）：撒在网格单元内，接到最近路口
    def scatter():
        ci = rng.randrange(COLS - 1)
        cj = rng.randrange(ROWS - 1)
        x = (ci + 0.5) * cw + rng.uniform(-0.32, 0.32) * cw
        y = (cj + 0.5) * ch + rng.uniform(-0.32, 0.32) * ch
        return x, y

    def attach(vid, allow_second=True):
        vx, vy = vertices[vid]["x"], vertices[vid]["y"]
        cand = sorted(
            ((math.hypot(vx - rx, vy - ry), key) for key, (rx, ry) in roads.items()),
            key=lambda t: (t[0], t[1]),
        )
        add_bidir(vid, road_vid[cand[0][1]], "walk")
        if (allow_second and len(cand) > 1
                and cand[1][0] <= cand[0][0] * 1.5 and rng.random() < 0.35):
            add_bidir(vid, road_vid[cand[1][1]], "walk")

    plan = BUILDING_PLAN[kind]
    for cat, base in plan.items():
        count = base + rng.randint(0, 1)
        for k in range(1, count + 1):
            x, y = scatter()
            attach(add_vertex("%s%d" % (cat, k), 1, cat, x, y))

    fac_counts = {c: rng.randint(4, 5) for c in FACILITY_CATS}
    total_fac = sum(fac_counts.values())
    while total_fac < FACILITY_MIN_TOTAL:
        c = rng.choice(FACILITY_CATS)
        fac_counts[c] += 1
        total_fac += 1
    for cat in FACILITY_CATS:
        for k in range(1, fac_counts[cat] + 1):
            x, y = scatter()
            attach(add_vertex("%s%d" % (cat, k), 2, cat, x, y))

    # 4) 出入口（vtype=3）：2~4 个，位于网格边界外侧
    gate_defs = {
        "南门": lambda: (roads[(COLS // 2, 0)][0], -18.0),
        "北门": lambda: (roads[(COLS // 2, ROWS - 1)][0], roads[(COLS // 2, ROWS - 1)][1] + 18.0),
        "西门": lambda: (-18.0, roads[(0, ROWS // 2)][1]),
        "东门": lambda: (roads[(COLS - 1, ROWS // 2)][0] + 18.0, roads[(0, ROWS // 2)][1]),
    }
    for gname in rng.sample(list(gate_defs), rng.randint(2, 4)):
        x, y = gate_defs[gname]()
        attach(add_vertex(gname, 3, "出入口", x, y), allow_second=False)

    return {
        "site_id": site_id,
        "name": site_name,
        "kind": kind,
        "city": city,
        "vertices": vertices,
        "edges": edges,
    }


# ---------------------------------------------------------------------------
# 校验：硬指标 + 结构合法性 + 连通性
# ---------------------------------------------------------------------------
def check_site(site):
    errs = []
    vertices = site.get("vertices", [])
    edges = site.get("edges", [])
    n = len(vertices)

    for idx, v in enumerate(vertices):
        if v.get("id") != idx:
            errs.append("vertex id mismatch at %d" % idx)
            break
        if v.get("vtype") not in (0, 1, 2, 3):
            errs.append("bad vtype at %d" % idx)
        if not isinstance(v.get("x"), (int, float)) or not isinstance(v.get("y"), (int, float)):
            errs.append("bad coord at %d" % idx)
        if abs(v["x"]) > 5000 or abs(v["y"]) > 5000:
            errs.append("coord out of range at %d" % idx)

    buildings = [v for v in vertices if v["vtype"] == 1]
    facilities = [v for v in vertices if v["vtype"] == 2]
    fac_cats = {v["category"] for v in facilities}
    if len(buildings) < 20:
        errs.append("buildings %d < 20" % len(buildings))
    if len(facilities) < 50:
        errs.append("facilities %d < 50" % len(facilities))
    if len(fac_cats) < 10:
        errs.append("facility categories %d < 10" % len(fac_cats))
    if len(edges) < 200:
        errs.append("edges %d < 200" % len(edges))

    adj = [[] for _ in range(n)]
    for idx, e in enumerate(edges):
        if e.get("id") != idx:
            errs.append("edge id mismatch at %d" % idx)
            break
        u, v = e.get("from_v"), e.get("to_v")
        if not (isinstance(u, int) and isinstance(v, int) and 0 <= u < n and 0 <= v < n):
            errs.append("bad endpoint at edge %d" % idx)
            continue
        if e.get("length", 0) <= 0 or e.get("ideal_speed", 0) <= 0:
            errs.append("bad weight at edge %d" % idx)
        if e.get("modes") not in (1, 2, 4):
            errs.append("modes not single-bit at edge %d" % idx)
        adj[u].append(v)
        adj[v].append(u)          # 连通性按无向判定即可（道路成对出现）

    seen = [False] * n
    if n:
        stack = [0]
        seen[0] = True
        while stack:
            cur = stack.pop()
            for nxt in adj[cur]:
                if not seen[nxt]:
                    seen[nxt] = True
                    stack.append(nxt)
        if not all(seen):
            errs.append("graph not connected (%d/%d reachable)" % (sum(seen), n))

    return errs


# ---------------------------------------------------------------------------
# 写出：一项一行，UTF-8 无 BOM，LF 换行
# ---------------------------------------------------------------------------
def dump_site(site, path):
    def dumps(obj):
        return json.dumps(obj, ensure_ascii=False, separators=(",", ":"))

    lines = [
        "{",
        '  "site_id": %d,' % site["site_id"],
        '  "name": %s,' % dumps(site["name"]),
        '  "kind": "%s",' % site["kind"],
        '  "city": %s,' % dumps(site["city"]),
        '  "vertices": [',
    ]
    for i, v in enumerate(site["vertices"]):
        lines.append("    " + dumps(v) + ("," if i + 1 < len(site["vertices"]) else ""))
    lines.append("  ],")
    lines.append('  "edges": [')
    for i, e in enumerate(site["edges"]):
        lines.append("    " + dumps(e) + ("," if i + 1 < len(site["edges"]) else ""))
    lines.append("  ]")
    lines.append("}")
    path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def summarize(sites):
    def stat(key_fn):
        vals = [key_fn(s) for s in sites]
        return min(vals), sum(vals) / len(vals), max(vals)

    def b_count(s):
        return sum(1 for v in s["vertices"] if v["vtype"] == 1)

    def f_count(s):
        return sum(1 for v in s["vertices"] if v["vtype"] == 2)

    def f_cat(s):
        return len({v["category"] for v in s["vertices"] if v["vtype"] == 2})

    rows = [
        ("vertices", stat(lambda s: len(s["vertices"]))),
        ("buildings", stat(b_count)),
        ("facilities", stat(f_count)),
        ("facility_cats", stat(f_cat)),
        ("edges", stat(lambda s: len(s["edges"]))),
    ]
    for name, (lo, avg, hi) in rows:
        print("  %-14s min=%d  avg=%.1f  max=%d" % (name, lo, avg, hi))


def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

    ap = argparse.ArgumentParser(description="Generate/validate site_*.json for SCHEMA.md")
    ap.add_argument("--count", type=int, default=200, help="number of sites to generate (default 200)")
    ap.add_argument("--check", action="store_true", help="only validate existing site_*.json")
    args = ap.parse_args()

    RAW_DIR.mkdir(parents=True, exist_ok=True)

    if args.check:
        files = sorted(RAW_DIR.glob("site_*.json"))
        if not files:
            print("no site_*.json found in %s" % RAW_DIR)
            return 1
        bad = 0
        sites = []
        for fp in files:
            with open(fp, "r", encoding="utf-8") as fh:
                site = json.load(fh)
            sites.append(site)
            errs = check_site(site)
            if errs:
                bad += 1
                print("[FAIL] %s: %s" % (fp.name, "; ".join(errs)))
        print("checked %d files, %d failed" % (len(files), bad))
        if bad == 0:
            summarize(sites)
        return 0 if bad == 0 else 1

    used_names = set()
    sites = []
    for sid in range(args.count):
        kind = "campus" if sid % 2 == 0 else "scenic"
        namer = random.Random(sid * 7919 + 17)
        city = CITIES[sid % len(CITIES)]
        name = _unique_site_name(namer, kind, used_names, city)
        site = make_site(sid, name, kind, city)
        errs = check_site(site)
        if errs:
            print("[FAIL] site_%03d: %s" % (sid, "; ".join(errs)))
            return 1
        dump_site(site, RAW_DIR / ("site_%03d.json" % sid))
        sites.append(site)

    print("generated %d sites -> %s" % (len(sites), RAW_DIR))
    summarize(sites)
    print("all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""P3 种子数据生成器（确定性：固定种子 20270102，可复现）。

生成 data/seed/users.json（>=10 用户）与 data/seed/diaries.json（>=50 篇中文日记）。
字段与 data/schema.sql 的 users / diaries / diary_ratings 三表一一对应；
目的地名称与 id 直接取自 data/raw/site_*.json，保证日记引用的景点真实存在。

用法：
    python tools/gen_seed.py            # 生成并自检
    python tools/gen_seed.py --check    # 只校验已有文件
"""
import hashlib
import json
import random
import sys
from datetime import datetime, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RAW_DIR = ROOT / "data" / "raw"
SEED_DIR = ROOT / "data" / "seed"
RNG = random.Random(20270102)

INTERESTS = ["摄影", "美食", "骑行", "徒步", "人文历史", "自然风光", "咖啡",
             "图书馆", "夜市", "古镇", "植物园", "观星"]
USER_NAMES = ["lin_yue", "chen_hao", "zhao_yu", "wang_fang", "liu_yang", "sun_qi",
              "zhou_yun", "wu_ming", "zheng_xin", "guo_le", "he_ping", "xu_tao"]

OPEN_CAMPUS = [
    "早上八点从{gate}进校，人还不多，空气很清爽。",
    "周末的{site}比想象中安静，适合慢慢逛。",
    "趁着没课来{site}转了一圈，把主要建筑都走了一遍。",
    "第一次来{site}，路线是朋友推荐的，果然没踩坑。",
]
CAMPUS_MID = [
    "在{place}门口拍了半天照，红砖墙配蓝天特别出片。",
    "{place}周围的绿荫道很适合散步，走到头正好一圈。",
    "在{place}里待了一下午，安静得能听见翻书声。",
    "绕着{place}走了一圈，内部布局比想象中大。",
]
FOOD = [
    "中午在食堂二楼吃了麻辣香锅，排队的人不少但翻台很快。",
    "食堂新开的窗口阿姨手不抖，给菜很实在。",
    "晚饭又去了食堂，糖醋排骨和番茄鸡蛋汤是标配。",
    "在食堂门口的小吃车买了杯豆浆，配两个包子刚好。",
]
GINKGO = [
    "图书馆前那排银杏全黄了，风一吹满地金叶，随手一拍就是壁纸。",
    "银杏道上人不多，阳光穿过树叶洒下来，坐了一下午都不腻。",
    "东门到主楼的这条银杏路是全校最美的路，深秋一定要来。",
]
CAMPUS_STUDY = [
    "下午在教学楼的自习室刷了三章题，效率意外地高。",
    "图书馆五楼靠窗的位置要早点去占，晚了就没了。",
    "傍晚的操场全是跑步的人，跟着跑了两圈很解压。",
]
SCENIC_EXTRA = [
    "下午沿湖边的栈道慢慢走，逆光拍剪影特别好看。",
    "山顶的风大，带了件外套完全正确。",
    "回程坐了段电瓶车，省下不少脚力。",
]
SCENIC_TOP = [
    "日落时整片山谷被镀上金色，大家都举着手机拍。",
    "观景台的风差点把帽子吹跑，好在眼疾手快捞了回来。",
    "山顶的小庙香火很旺，顺手许了个愿。",
    "清晨的云海从脚边翻过去，等日出的人都安静了下来。",
]
OPEN_SCENIC = [
    "坐大巴到{site}已经是上午十点，检票口排了二十分钟。",
    "{site}比照片里更壮观，进门就被山景震住了。",
    "跟朋友约好周末爬{site}，六点就出门了。",
]
SCENIC_MID = [
    "缆车排了半小时，上来之后视野一下子打开了。",
    "沿栈道走到观景台，台阶比较陡，记得穿运动鞋。",
    "半山的茶歇点东西偏贵，建议自己带水。",
    "导览图上的环线比想象中长，走了三个多小时。",
]
CLOSE = [
    "整体很推荐，下次还来。",
    "如果人多建议早点出发，避开高峰。",
    "这一趟值回票价，累但开心。",
    "把路线记下来了，下回带同学再来。",
]
CAMPUS_TITLES = ["在{site}的一天", "{site}逛吃记录", "周末打卡{site}", "{site}半日骑行记"]
SCENIC_TITLES = ["{site}两日游", "徒步{site}全记录", "{site}日出攻略", "带爸妈游{site}"]


def load_sites():
    sites = []
    for p in sorted(RAW_DIR.glob("site_*.json")):
        with p.open(encoding="utf-8") as f:
            s = json.load(f)
        sites.append({
            "id": s["site_id"],
            "name": s["name"],
            "kind": s["kind"],
            "buildings": [v["name"] for v in s["vertices"] if v["vtype"] == 1],
        })
    return sites


def make_users():
    users = []
    for i, name in enumerate(USER_NAMES, 1):
        salt = f"{name}_salt"
        users.append({
            "id": i,
            "username": name,
            "password_hash": hashlib.sha256(f"{salt}:123456".encode()).hexdigest(),
            "salt": salt,
            "interest_tags": ",".join(RNG.sample(INTERESTS, RNG.randint(2, 3))),
            "created_at": f"2026-11-{RNG.randint(1, 28):02d} 10:{RNG.randint(0, 59):02d}:00",
        })
    return users


def make_diaries(users, sites):
    campus = [s for s in sites if s["kind"] == "campus"]
    scenic = [s for s in sites if s["kind"] == "scenic"]
    campus_pick = RNG.sample(campus, min(9, len(campus)))
    scenic_pick = RNG.sample(scenic, min(9, len(scenic)))
    diaries = []
    ci = 0
    for i in range(50):
        pick = campus_pick if i % 18 < 9 else scenic_pick
        site = pick[i % 9]
        author = RNG.randrange(1, len(users) + 1)
        long_form = i % 5 == 2
        parts = []
        if site["kind"] == "campus":
            ci += 1
            parts.append(RNG.choice(OPEN_CAMPUS).format(
                site=site["name"], gate=RNG.choice(["南门", "东门", "北门"])))
            place = RNG.choice(site["buildings"]) if site["buildings"] else "主楼"
            parts.append(RNG.choice(CAMPUS_MID).format(place=place))
            if (ci - 1) % 2 == 0:
                parts.append(RNG.choice(FOOD))
            if (ci - 1) % 3 == 0:
                parts.append(RNG.choice(GINKGO))
            if long_form:
                parts.append(RNG.choice(CAMPUS_MID).format(place=place))
                parts.append(RNG.choice(CAMPUS_STUDY))
                parts.append(RNG.choice(CAMPUS_STUDY))
                parts.append(RNG.choice(SCENIC_EXTRA))
                parts.append(RNG.choice(SCENIC_TOP))
            title = RNG.choice(CAMPUS_TITLES).format(site=site["name"])
            tags = RNG.sample(["校园", "美食", "骑行", "自习", "银杏"], 2)
        else:
            parts.append(RNG.choice(OPEN_SCENIC).format(site=site["name"]))
            parts.append(RNG.choice(SCENIC_MID))
            if long_form:
                parts.append(RNG.choice(SCENIC_MID))
                parts.append(RNG.choice(SCENIC_EXTRA))
                parts.append(RNG.choice(SCENIC_TOP))
                parts.append(RNG.choice(SCENIC_EXTRA))
            title = RNG.choice(SCENIC_TITLES).format(site=site["name"])
            tags = RNG.sample(["景区", "徒步", "缆车", "观景", "亲子"], 2)
        parts.append(RNG.choice(CLOSE))
        raters = RNG.sample([u for u in range(1, len(users) + 1) if u != author],
                            RNG.randint(2, 5))
        scores = [RNG.choice([3, 4, 4, 5, 5, 4]) for _ in raters]
        when = datetime(2026, 12, 1) + timedelta(
            days=RNG.randint(0, 27), hours=RNG.randint(8, 21), minutes=RNG.randint(0, 59))
        diaries.append({
            "id": i + 1,
            "author_id": author,
            "destination_id": site["id"],
            "title": title,
            "tags": ",".join(tags),
            "content": "".join(parts),
            "media_paths": "",
            "views": RNG.randint(10, 900),
            "avg_rating": round(sum(scores) / len(scores), 1),
            "ratings": [{"user_id": u, "score": s} for u, s in zip(raters, scores)],
            "compressed_path": "",
            "created_at": when.strftime("%Y-%m-%d %H:%M:%S"),
        })
    return diaries


def validate(users, diaries, sites):
    problems = []
    if len(users) < 10:
        problems.append(f"用户数 {len(users)} < 10")
    if len(diaries) < 50:
        problems.append(f"日记数 {len(diaries)} < 50")
    site_ids = {s["id"] for s in sites}
    uid = {u["id"] for u in users}
    text = "".join(d["title"] + d["content"] for d in diaries)
    for kw, need in (("食堂", 3), ("银杏", 3)):
        if text.count(kw) < need:
            problems.append(f"关键词「{kw}」命中 {text.count(kw)} < {need}")
    lens = [len(d["content"]) for d in diaries] or [0]
    if min(lens) >= 120 or max(lens) <= 200:
        problems.append(f"长短混合不足：min={min(lens)} max={max(lens)}")
    for d in diaries:
        if d["author_id"] not in uid:
            problems.append(f"日记 {d['id']} author_id 非法")
        if d["destination_id"] not in site_ids:
            problems.append(f"日记 {d['id']} destination_id 非法")
        total = 0
        for r in d["ratings"]:
            if r["user_id"] not in uid or r["user_id"] == d["author_id"] or not 1 <= r["score"] <= 5:
                problems.append(f"日记 {d['id']} 评分记录非法")
                break
            total += r["score"]
        else:
            if abs(d["avg_rating"] - round(total / len(d["ratings"]), 1)) > 0.051:
                problems.append(f"日记 {d['id']} avg_rating 与评分不符")
    return problems


def main():
    sites = load_sites()
    if not sites:
        print("错误：data/raw 下没有 site_*.json，请先跑 tools/gen_sites.py")
        sys.exit(1)
    if "--check" in sys.argv:
        users = json.loads((SEED_DIR / "users.json").read_text(encoding="utf-8"))
        diaries = json.loads((SEED_DIR / "diaries.json").read_text(encoding="utf-8"))
    else:
        users = make_users()
        diaries = make_diaries(users, sites)
        SEED_DIR.mkdir(parents=True, exist_ok=True)
        (SEED_DIR / "users.json").write_text(
            json.dumps(users, ensure_ascii=False, indent=2), encoding="utf-8")
        (SEED_DIR / "diaries.json").write_text(
            json.dumps(diaries, ensure_ascii=False, indent=2), encoding="utf-8")
    problems = validate(users, diaries, sites)
    lens = sorted(len(d["content"]) for d in diaries)
    text = "".join(d["title"] + d["content"] for d in diaries)
    print(f"users={len(users)}  diaries={len(diaries)}  "
          f"目的地覆盖={len({d['destination_id'] for d in diaries})}")
    print(f"内容长度 min={lens[0]} avg={sum(lens) // len(lens)} max={lens[-1]}")
    print(f"关键词命中：食堂={text.count('食堂')}  银杏={text.count('银杏')}")
    if problems:
        print("自检未通过：")
        for p in problems:
            print("  -", p)
        sys.exit(1)
    print("自检全部通过")


if __name__ == "__main__":
    main()

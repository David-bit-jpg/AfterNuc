# 真实比例的火星：坐标、路、层、重力、帮派、改装。生成 planet.json、planet_tables.md、globe.html。运行：python planet.py
# 地名和坐标来自 USGS 地名库（gazetteer.json，2054 条）；半径和质量是实测值；内部分层按 2023–2025 的地震结果取整。
import json, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from places import PLACES
import flows
R = 3389.5                 # 平均半径，公里
MASS = 6.4171e23
GM = 6.6743e-11
GZ = {g[0]: g for g in json.load(open(os.path.join(HERE, "gazetteer.json"), encoding="utf-8"))}
# 站 → 地名库里的真名（取它的真坐标）
REAL = dict(奥林帕斯="Olympus Mons", 阿斯克劳="Ascraeus Mons", 帕弗尼斯="Pavonis Mons", 阿尔西亚="Arsia Mons", 阿尔巴="Alba Mons", 夜迷宫="Noctis Labyrinthus", 尤斯="Ius Chasma", 梅拉斯="Melas Chasma", 科普莱特="Coprates Chasma", 厄俄斯="Eos Chasma", 索利斯="Solis Planum", 克律塞="Chryse Planitia", 阿瑞斯谷="Ares Vallis", 阿西达利亚="Acidalia Planitia", 梅里迪亚="Meridiani Planum", 斯基亚帕="Schiaparelli", 阿拉伯="Becquerel", 德特罗="Deuteronilus Mensae", 大流沙="Syrtis Major Planum", 杰泽罗="Jezero", 伊希斯="Isidis Planitia", 乌托邦="Utopia Planitia", 埃律西昂="Elysium Mons", 盖尔="Gale", 古谢夫="Gusev", 阿卡迪亚="Arcadia Planitia", 亚马孙="Amazonis Planitia", 美杜莎="Medusae Fossae", 塞壬="Sirenum Fossae", 阿尔吉尔="Argyre Planitia", 诺亚="Noachis Terra", 惠更斯="Huygens", 希腊="Hellas Planitia", 提列纳="Tyrrhenus Mons", 辛梅里亚="Terra Cimmeria", 南冰缘="Promethei Planum", 南门="Aonia Planum")
C = []
for i, p in enumerate(PLACES):
    g = GZ[REAL[p["name"]]]
    k = 4 if p["kind"] == "地下" else 1          # 真实比例下，地下的站比旧图深四倍，正好落在地温合适的几公里
    C.append(dict(id=i, name=p["name"], real=g[0], lat=g[1], lon=g[2], depth=p["depth"] * k, kind=p["kind"], region=p["region"], trade=p["trade"], form=p["form"]))
NP = GZ["Planum Boreum"]
C.append(dict(id=37, name="北门", real=NP[0], lat=NP[1], lon=NP[2], depth=1200, kind="崖", region="北极", trade="冰场", form="螺旋冰谷"))
ID = {c["name"]: c["id"] for c in C}
# 地上还是地下：按真实的高度、气压、冷热、遮挡算，不凭感觉
MOVED = []
for c in C:
    q = flows.condition(c["name"], c["lat"])
    if q["kind"] != c["kind"]:
        MOVED.append((c["name"], c["kind"], q["kind"], q["why"]))
        if c["kind"] == "地下" and q["kind"] != "地下":
            c["depth"] = max(200, round(abs(q["elev"]) * 1000))      # 露天了：比四周低多少
        elif q["kind"] == "地下" and c["kind"] != "地下":
            c["depth"] = max(1200, c["depth"] * 8)
    c["kind"] = q["kind"]; c["cond"] = q


def dist(a, b):
    p, q = math.radians(a["lat"]), math.radians(b["lat"])
    h = math.sin((q - p) / 2) ** 2 + math.cos(p) * math.cos(q) * math.sin(math.radians(b["lon"] - a["lon"]) / 2) ** 2
    return 2 * R * math.asin(math.sqrt(h))


# ---- 里面 ---------------------------------------------------------------------------------------------------------------
# 名, 顶深, 底深（公里）, 密度, 顶温, 底温（开）。地壳 50、岩石圈到 500、熔硅层顶 1590、液核顶 1740（半径 1650）、内核半径 613 取自文献；
# 温度是游戏取值，量级合理。液核密度由总质量反推。
LAY = [["人壳", 0, 12, 2700, 215, 330], ["下壳", 12, 50, 2950, 330, 620], ["岩盖", 50, 500, 3430, 620, 1550], ["慢流", 500, 1000, 3580, 1550, 1800], ["蓝晶", 1000, 1589.5, 3860, 1800, 2150], ["熔海", 1589.5, 1739.5, 4250, 2150, 2400], ["铁海", 1739.5, 2776.5, None, 2400, 2550], ["铁心", 2776.5, 3389.5, 7000, 2550, 2600]]
vol = lambda a, b: 4 / 3 * math.pi * ((R - a) ** 3 - (R - b) ** 3) * 1e9
rest = MASS - sum(vol(a, b) * d for _, a, b, d, _, _ in LAY if d)
LAY[6][3] = rest / vol(1739.5, 2776.5)
assert 5500 < LAY[6][3] < 6900, LAY[6][3]


def inside(depth):
    """这一深度以内的质量（千克）。"""
    return sum(vol(max(a, depth), b) * d for _, a, b, d, _, _ in LAY if b > depth)


def g_at(depth):
    r = (R - depth) * 1e3
    return 0.0 if r < 1 else GM * inside(depth) / r ** 2


def p_at(depth, n=800):
    s, h = 0.0, depth / n
    for k in range(n):
        x = (k + 0.5) * h
        s += next(l for l in LAY if l[1] <= x <= l[2])[3] * g_at(x) * h * 1e3
    return s / 1e9


def t_at(depth):
    _, a, b, _, t0, t1 = next(l for l in LAY if l[1] <= depth <= l[2])
    return t0 + (t1 - t0) * (depth - a) / (b - a)


assert abs(g_at(0) - 3.72) < 0.03, g_at(0)
# ---- 路 -----------------------------------------------------------------------------------------------------------------
LOOPS = {
    "赤道环": ["美杜莎", "阿尔西亚", "夜迷宫", "尤斯", "梅拉斯", "科普莱特", "厄俄斯", "阿瑞斯谷", "梅里迪亚", "斯基亚帕", "大流沙", "伊希斯", "盖尔", "古谢夫", "美杜莎"],
    "北环": ["阿卡迪亚", "阿尔巴", "克律塞", "阿西达利亚", "德特罗", "乌托邦", "埃律西昂", "亚马孙", "阿卡迪亚"],
    "南环": ["塞壬", "索利斯", "阿尔吉尔", "诺亚", "希腊", "提列纳", "辛梅里亚", "塞壬"],
}
LINES = {
    "火山线": ["阿尔巴", "阿斯克劳", "帕弗尼斯", "阿尔西亚", "塞壬"],
    "大崖线": ["奥林帕斯", "帕弗尼斯", "夜迷宫"],
    "着陆线": ["克律塞", "阿瑞斯谷", "厄俄斯", "阿尔吉尔"],
    "中线": ["德特罗", "阿拉伯", "梅里迪亚", "诺亚"],
    "盆线": ["杰泽罗", "大流沙", "惠更斯", "希腊", "南冰缘"],
    "东线": ["乌托邦", "伊希斯", "提列纳"],
    "三山线": ["埃律西昂", "盖尔", "辛梅里亚"],
    "极线南": ["索利斯", "南门", "阿尔吉尔"],
    "极线北": ["阿西达利亚", "北门", "乌托邦"],
    "沙海线": ["美杜莎", "亚马孙", "奥林帕斯"],
    "湖线": ["伊希斯", "杰泽罗"],
}
DEEP = ["奥林帕斯", "帕弗尼斯", "梅拉斯", "梅里迪亚", "希腊", "乌托邦", "阿卡迪亚", "奥林帕斯"]     # 底环：只连深城，在地下七公里
# 类型：名, 时速, 谁修的, 样子
WAY = dict(管=["管道车", 3600, "旧时代留下的真空管，船整条装进去", "看不见外面，每隔一段有个小窗"], 轨=["地面轨", 900, "跑船工会", "高架在沙上，平板车驮着船，什么都看得见"], 道=["土道", 150, "行会和各镇自己撑的硬壁隧道", "灯一盏盏过去，十几公里一个歇脚的"], 井=["竖井", 60, "行会", "货梯，一格一格往下，每层开一次门"], 底=["底环", 6000, "没人知道谁修的", "地下七公里，直，热，只停七站"])
ROAD, seen = [], set()


def add(a, b, way, line):
    k = (min(a, b), max(a, b), way)
    if k in seen:
        return
    seen.add(k)
    d = dist(C[a], C[b]) * (1.0 if way in "管底" else 1.18)
    ROAD.append(dict(a=a, b=b, way=way, line=line, km=round(d), min=round(d / WAY[way][1] * 60)))


for n, l in LOOPS.items():
    for a, b in zip(l, l[1:]):
        add(ID[a], ID[b], "管", n)
for n, l in LINES.items():
    for a, b in zip(l, l[1:]):
        add(ID[a], ID[b], "轨" if C[ID[a]]["kind"] != "地下" or C[ID[b]]["kind"] != "地下" else "道", n)
for a, b in zip(DEEP, DEEP[1:]):
    add(ID[a], ID[b], "底", "底环")
reach, q = {ID["科普莱特"]}, [ID["科普莱特"]]
while q:
    x = q.pop()
    for r in ROAD:
        for u, v in ((r["a"], r["b"]), (r["b"], r["a"])):
            if u == x and v not in reach:
                reach.add(v); q.append(v)
assert len(reach) == len(C), [c["name"] for c in C if c["id"] not in reach]
# ---- 社会：谁管，谁在底下做事 ---------------------------------------------------------------------------------------------
BIG = [["气署", "管造气和气价", "#b9b2a4", ["希腊", "伊希斯", "阿西达利亚", "诺亚", "索利斯", "辛梅里亚"]], ["热井行会", "管热和竖井", "#d8743a", ["奥林帕斯", "帕弗尼斯", "阿尔西亚", "埃律西昂", "阿斯克劳"]], ["跑船工会", "管船坞、地面轨、派活", "#4f8f86", ["科普莱特", "美杜莎", "厄俄斯", "尤斯", "古谢夫"]], ["冰商", "管水和冰", "#8fc3e0", ["阿卡迪亚", "德特罗", "阿尔吉尔", "南冰缘", "北门"]], ["改造局余部", "管旧机器和活物", "#9a6fb0", ["梅里迪亚", "盖尔", "乌托邦"]], ["风民诸部", "管地表没有路的地方", "#cfae4e", ["阿尔巴", "亚马孙", "阿拉伯", "惠更斯", "塞壬"]], ["守台会", "管电台、书、地图", "#7f9c5a", ["杰泽罗", "南门", "斯基亚帕"]], ["梅拉斯市集", "谁都不归，只管买卖", "#c2557a", ["梅拉斯", "夜迷宫", "大流沙", "克律塞", "阿瑞斯谷", "提列纳"]]]
OWN = {ID[n]: b[0] for b in BIG for n in b[3]}
assert len(OWN) == len(C), [c["name"] for c in C if c["id"] not in OWN]
# 名, 老窝, 生意, 记号, 怪规矩, 死对头, 地盘（哪条线）
GANG = [["半口会", "科普莱特", "滤芯，只卖一半", "缺一半的圆", "另一半下季来拿", "足秤行", "赤道环"], ["足秤行", "梅拉斯", "放贷、过秤", "一杆平秤", "欠多欠少都要当面称", "半口会", "赤道环"], ["顶板帮", "阿斯克劳", "护井、救塌方", "肩上一道漆", "只认扛过板的人", "拆骨会", "火山线"], ["拆骨会", "美杜莎", "拆船、抢残骸", "一根肋骨", "拆之前敲三下", "顶板帮", "沙海线"], ["收声行", "厄俄斯", "收尸、认领", "一只闭着的耳朵", "死人剩下的气分给在场的人", "还魂铺", "着陆线"], ["还魂铺", "夜迷宫", "假证、换名、藏人", "灯下一只眼", "不问为什么，只问几天", "收声行", "大崖线"], ["冷手", "德特罗", "偷冰、凿冰里的东西", "一只白手套", "凿出来的先给大家看一眼", "白旗冰队", "北环"], ["白旗冰队", "阿卡迪亚", "替冰商押货", "白旗", "从不单独走", "冷手", "北环"], ["磁针党", "塞壬", "劫地面轨", "指南针，针是断的", "只劫货，不动人和气", "轨枕会", "南环"], ["轨枕会", "索利斯", "养路、收过路", "两横一竖", "交过一次，一年不再收", "磁针党", "极线南"], ["绿指", "伊希斯", "卖野氧", "一根绿指头", "踩坏一格赔一格", "气署", "湖线"], ["喂兽人", "盖尔", "驯活物、放活物", "一个牙印", "不许给它们起名", "改造局余部", "三山线"], ["空肚子", "希腊", "大城底层的挑夫", "一只空碗", "进了碗的归大家", "气署", "盆线"], ["倒着走的", "帕弗尼斯", "往深处跑，什么都敢带", "一个朝下的箭头", "下去多深，回来说话就有多响", "热井行会", "底环"]]
NAMES = {g[0] for g in GANG} | {b[0] for b in BIG}
for g in GANG:
    assert g[1] in ID and g[5] in NAMES and g[6] in list(LOOPS) + list(LINES) + ["底环"], g
# ---- 往球心：一层一层 ------------------------------------------------------------------------------------------------------
# 层, 看见什么, 拦你的是什么, 要的改装, 下去的速度 km/h, 这层带回什么（下一层要用）, 有谁, 下面引你的东西
DIVE = [
 ["人壳", "土、冰、盐、人", "塌和水", "原装船加厚壳", 25, "铁、盐、地热", "三十八座城和十四家帮派", "底环站台下面还有一段楼梯"],
 ["下壳", "整块黑岩，里面嵌着绿宝石一样的橄榄石；老岩浆凝成的大厅", "岩太硬，热", "热熔钻：不刨，化开", 60, "橄榄石晶，做耐热鳞", "倒着走的、行会的探井、走丢的机器", "雷达球最底下有一层亮，动也不动"],
 ["岩盖", "绿的。整片大晶体，船灯一照，光能传几十公里", "压力；回不来（气和料带不够）", "耐压肋；撑站（尾巴撑出能留下的营地）", 160, "石榴石，做压力窗", "前人撑下的空营地，一座比一座深", "地在很慢地呼吸"],
 ["慢流", "岩石是软的，红的，像很稠的蜜，一直在往一个方向走", "没有方向感，会被带走", "流翼：顺着流走，不是钻", 320, "流里冲来的、不知道哪来的东西", "没有人。大东西在这一层游", "往下看，红里透出蓝"],
 ["蓝晶", "同样的石头被压成了蓝的，整个世界是蓝宝石色", "越来越重、越硬，钻头只够一次", "蓝晶钻头：用这层自己的石头做", 420, "蓝晶", "当年放下来的最深的机器，还在干活", "脚下是橘红的光，从地平线这头到那头"],
 ["熔海", "一整个球壳那么大的岩浆海，天是蓝晶的顶，底是黑的铁", "烫，没有可以停的地方", "冷心：船自己冻一层壳，壳掉了再冻", 500, "能耐铁的壳", "顶上倒挂的石林", "海底是一面镜子"],
 ["铁海", "液态的铁。一片黑，雷达全是回声；铁在下雪，往中间落", "轻重反过来：越往下越轻；普通船会浮", "磁骨：抓着磁场走；配重", 650, "铁雪", "没有活的东西。有声音", "雪都落在同一个地方"],
 ["铁心", "一块铁晶体长成的星星，几百公里长的晶面", "硬；几乎没有重量，一撞就飞", "晶锉，和不靠重量走路的爪", 260, "一小块球心", "没有人来过。或者有", "所有方向都是上"],
]
assert [d[0] for d in DIVE] == [l[0] for l in LAY]
T = []
for l, d in zip(LAY, DIVE):
    T.append(dict(name=l[0], top=l[1], bottom=l[2], g0=round(g_at(l[1]), 2), g1=round(g_at(l[2]) if l[2] < R - 1 else 0, 2), p=round(p_at(min(l[2], R - 0.5)), 2), t0=round(l[4] - 273), t1=round(l[5] - 273), kmh=d[4], hours=round((l[2] - l[1]) / d[4], 2), see=d[1], stop=d[2], refit=d[3], take=d[5], who=d[6], lure=d[7]))
total = sum(x["hours"] for x in T)
AP = lambda c: (-c["lat"], c["lon"] - 180 if c["lon"] > 0 else c["lon"] + 180)


def near(lat, lon):
    o = dict(lat=lat, lon=lon)
    return min(GZ.values(), key=lambda g: dist(o, dict(lat=g[1], lon=g[2])))


for c in C:
    a = AP(c); n = near(*a); c["anti"] = [round(a[0], 1), round(a[1], 1), n[0]]
    c["own"] = OWN[c["id"]]; c["gangs"] = [g[0] for g in GANG if g[1] == c["name"]]
# 2054 个真地名都是能去的地方：按类型给一种地形。城 38，镇（直径 100 公里以上的）、点（其余）
KIND = dict(AA="坑", VA="干河", AL="亮暗斑", MO="山", FO="裂沟", MN="桌山", DO="穹丘", PM="高原", CH="乱山", PE="缺口坑", TH="尖山", CB="坑群", RU="崖", CM="峡谷", CO="丘群", CA="坑链", SU="槽", SC="崖坡", TA="大地", PL="平原", LA="熔岩管", UN="沙丘海", LB="迷宫", PA="舌地", SE="蛇沟", LN="舌地", FL="流", MA="斑", VS="荒原")
cnt = {}
for g in GZ.values():
    cnt[KIND.get(g[4], g[4])] = cnt.get(KIND.get(g[4], g[4]), 0) + 1
towns = [g for g in GZ.values() if g[3] >= 100 and g[0] not in {c["real"] for c in C}]
FLOW = flows.build(C, GZ, KIND, R, lambda i: [g[0] for g in GANG if g[1] == C[i]["name"] or g[6] in {x["line"] for x in ROAD if i in (x["a"], x["b"])}])
out = dict(flows=FLOW, moved=MOVED, radius_km=R, cities=C, roads=ROAD, ways=WAY, layers=T, big=BIG, gangs=GANG, towns=[t[0] for t in towns], kinds=cnt, dive_hours=round(total, 1))
json.dump(out, open(os.path.join(HERE, "planet.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
# ---- 表 -------------------------------------------------------------------------------------------------------------------
m = ["# 数据表（由 planet.py 生成，别手改）", "", "## 往球心的八层", "", "| 层 | 深（公里） | 重力 m/s² | 层底压力 GPa | 温度 ℃ | 全改装时速 | 穿过要 |", "|---|---|---|---|---|---|---|"]
m += ["| %s | %g–%g | %.2f → %.2f | %.2f | %d → %d | %d | %s |" % (x["name"], x["top"], x["bottom"], x["g0"], x["g1"], x["p"], x["t0"], x["t1"], x["kmh"], "%d 分" % round(x["hours"] * 60) if x["hours"] < 2 else "%.1f 小时" % x["hours"]) for x in T]
m += ["", "从地表到球心 %.1f 公里，全改装一路不停 %.1f 小时；穿到对面再加一倍。" % (R, total), "", "## 城（真实坐标）", "", "| 城 | 真地名 | 纬 | 经 | 深（米） | 谁管 | 帮派 | 正对面 |", "|---|---|---|---|---|---|---|---|"]
m += ["| %s | %s | %.1f | %.1f | %d | %s | %s | %.1f, %.1f（%s 附近） |" % (c["name"], c["real"], c["lat"], c["lon"], c["depth"], c["own"], "、".join(c["gangs"]) or "—", *c["anti"]) for c in C]
m += ["", "## 为什么在地上或地下", "", "| 城 | 住法 | 高度（公里） | 条件 |", "|---|---|---|---|"] + ["| %s | %s | %.1f | %s |" % (c["name"], c["kind"], c["cond"]["elev"], c["cond"]["why"]) for c in sorted(C, key=lambda c: c["cond"]["elev"])]
m += ["", "按条件改过的：" + "；".join("%s %s→%s" % x[:3] for x in MOVED) + "。"]
m += ["", "## 土流（%d 条，去和回不是同一条）" % len(FLOW), "", "| 流 | 从 | 到 | 公里 | 分钟 | 深（米） | 宽（公里） | 土 | 有什么活物 | 谁在吃 | 哪季断 | 死船 | 路过的回水 |", "|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
m += ["| %s | %s | %s | %d | %d | %d | %.1f | %s | %s | %s | %s | %d | %s |" % (f["name"], C[f["a"]]["name"], C[f["b"]]["name"], f["km"], f["min"], f["deep"], f["width"], f["bed"], "、".join(f["fauna"]), f["gang"] or "—", f["shut"] or "—", f["wrecks"], "、".join(x["name"] or "无名" for x in f["stops"])) for f in FLOW]
m += ["", "## 路", "", "| 种 | 时速 | 谁修的 | 样子 | 段数 | 总长（公里） |", "|---|---|---|---|---|---|"]
for k, w in WAY.items():
    rs = [r for r in ROAD if r["way"] == k]
    m.append("| %s | %d | %s | %s | %s | %s |" % (w[0], w[1], w[2], w[3], len(rs) or "每座深城一口", sum(r["km"] for r in rs) or round(sum(c["depth"] for c in C if c["kind"] == "地下") / 1000)))
m += ["", "| 线 | 从 | 到 | 种 | 公里 | 分钟 |", "|---|---|---|---|---|---|"] + ["| %s | %s | %s | %s | %d | %d |" % (r["line"], C[r["a"]]["name"], C[r["b"]]["name"], WAY[r["way"]][0], r["km"], r["min"]) for r in ROAD]
m += ["", "## 帮派", "", "| 帮 | 老窝 | 生意 | 记号 | 怪规矩 | 死对头 | 地盘 |", "|---|---|---|---|---|---|---|"] + ["| " + " | ".join(g) + " |" for g in GANG]
m += ["", "## 真地名", "", "共 %d 个：" % len(GZ) + "、".join("%s %d" % k for k in sorted(cnt.items(), key=lambda k: -k[1])) + "。其中 %d 个直径 100 公里以上、不是城的，作镇。" % len(towns)]
open(os.path.join(HERE, "planet_tables.md"), "w", encoding="utf-8").write("\n".join(m) + "\n")
if __name__ == "__main__":
    tp = os.path.join(HERE, "globe_template.html")
    if os.path.exists(tp):
        h = open(tp, encoding="utf-8").read()
        open(os.path.join(HERE, "globe.html"), "w", encoding="utf-8").write(h.replace("/*DATA*/null", json.dumps(out, ensure_ascii=False, separators=(",", ":"))).replace("/*GZ*/null", json.dumps([g for g in GZ.values() if g[3] > 12], ensure_ascii=False, separators=(",", ":"))))
    print("moved", MOVED)
    from collections import Counter
    print(Counter(c["kind"] for c in C), len(FLOW), "flows", sum(len(f["stops"]) for f in FLOW), "stops", len({x["name"] for f in FLOW for x in f["stops"] if x["name"]}), "named", "min", min(f["min"] for f in FLOW), max(f["min"] for f in FLOW))
    print(len(C), "cities", len(ROAD), "roads", len(towns), "towns", "core density", round(LAY[6][3]), "surface g", round(g_at(0), 3), "dive h", round(total, 1))
    for x in T:
        print(x["name"], x["top"], x["bottom"], "g", x["g0"], x["g1"], "P", x["p"], "T", x["t0"], x["t1"], "h", x["hours"])
    for k in WAY:
        print(k, sorted((r["min"], C[r["a"]]["name"] + "-" + C[r["b"]]["name"]) for r in ROAD if r["way"] == k)[:: max(1, len([r for r in ROAD if r["way"] == k]) - 1)])
    print(C[8]["anti"])

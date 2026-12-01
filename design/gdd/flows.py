# 站该在地上还是地下（按真实条件算），和土流（走法）。由 planet.py 读取。
import math
# 站址的真实高度（公里，相对火星基准面，取整，凭公开资料的记忆值，定稿前用高程图核）和挡风挡辐射的程度（0 平地，1 有坑沿或矮山，2 深谷、崖、高环山）
SITE = dict(奥林帕斯=(-0.5, 1), 阿斯克劳=(3.0, 1), 帕弗尼斯=(4.5, 1), 阿尔西亚=(4.0, 2), 阿尔巴=(1.5, 1), 夜迷宫=(1.0, 2), 尤斯=(-3.8, 2), 梅拉斯=(-4.8, 2), 科普莱特=(-4.6, 2), 厄俄斯=(-4.0, 2), 索利斯=(3.0, 0), 克律塞=(-3.7, 0), 阿瑞斯谷=(-3.2, 2), 阿西达利亚=(-4.6, 0), 梅里迪亚=(-1.4, 0), 斯基亚帕=(-1.6, 1), 阿拉伯=(-3.6, 2), 德特罗=(-3.4, 1), 大流沙=(1.0, 0), 杰泽罗=(-2.6, 2), 伊希斯=(-3.7, 1), 乌托邦=(-4.5, 0), 埃律西昂=(-1.5, 1), 盖尔=(-4.4, 2), 古谢夫=(-1.9, 2), 阿卡迪亚=(-3.9, 0), 亚马孙=(-4.0, 0), 美杜莎=(-1.5, 1), 塞壬=(1.5, 1), 阿尔吉尔=(-2.6, 2), 诺亚=(1.5, 1), 惠更斯=(0.5, 2), 希腊=(-7.1, 1), 提列纳=(2.5, 1), 辛梅里亚=(1.2, 0), 南冰缘=(1.0, 2), 南门=(1.6, 0), 北门=(-2.8, 2))
WALL = {"阿尔西亚", "夜迷宫", "尤斯", "科普莱特", "盖尔", "南冰缘", "北门"}      # 有现成的崖壁或洞口可以住进去


def condition(name, lat):
    z, shelter = SITE[name]
    pa = 610 * math.exp(-z / 11.1)                       # 气压，帕
    warm = 2 - 0.55 * abs(lat) - 1.5 * max(0, z)          # 夏天中午地面大约多少度
    cold = -62 - 0.75 * abs(lat)                         # 夜里
    s = (2 if pa > 820 else 1 if pa > 690 else 0) + (2 if warm > -12 else 1 if warm > -25 else 0) + shelter
    # 分够高就能住地上；差一点但有崖，就半开；再差就住地下。希腊的底气压全球最高，单凭这一条就够。
    k = "露天" if ((s >= 4 and pa > 690 and abs(lat) < 42) or pa > 1100) and name not in WALL else "崖" if name in WALL else "地下"
    why = "%d 帕，夏天正午约 %d 度，%s" % (round(pa, -1), round(warm), ("平地，没有遮挡", "有坑沿或矮山挡着", "深谷或高山围着")[shelter])
    return dict(elev=z, pa=round(pa), warm=round(warm), night=round(cold), shelter=shelter, score=s, kind=k, why=why)


EDGE = [[0,1],[0,2],[1,2],[2,3],[1,4],[3,5],[2,5],[5,6],[6,7],[7,8],[8,9],[7,10],[3,10],[9,12],[12,11],[12,14],[11,13],[13,17],[14,15],[14,16],[16,17],[16,18],[15,18],[15,31],[18,19],[19,20],[20,21],[17,21],[20,23],[21,22],[22,23],[23,24],[0,26],[26,25],[25,4],[27,3],[27,26],[27,28],[28,10],[10,36],[29,9],[29,36],[29,30],[30,31],[31,32],[32,33],[33,23],[33,34],[34,35],[32,35],[24,34],[18,33],[30,32],[24,27],[22,25],[37,13],[37,21]]
NAMED = {(7, 8): "吊篮流", (8, 9): "漂流", (6, 7): "长阶流", (5, 6): "岔口流", (16, 18): "黄水", (18, 33): "滚石流", (13, 17): "泡泡流", (21, 22): "铁流", (31, 32): "下盆", (30, 32): "崖盆流", (10, 36): "冷流", (34, 35): "白线", (0, 26): "山脚流", (25, 26): "沙海底", (27, 28): "磁流", (22, 25): "背面流", (24, 27): "边流", (2, 5): "玻璃流", (4, 25): "冰檐流", (13, 37): "北冰流", (21, 37): "螺旋流"}
MEET = {"坑": ["坑底的回水，漂来的东西堆在这里", "死船"], "干河": ["埋掉的河床，岔出一条旧河道", "搁浅的一串船"], "山": ["熔岩管的口，管里是空的", "废工地"], "裂沟": ["一道直裂缝，能一直下去", "塌方"], "桌山": ["冰，里面封着东西", "冻住的船"], "穹丘": ["热泉，有水有蘑菇，也有来喝水的", "营地"], "平原": ["平，一片旧着陆器", "坠落场"], "高原": ["什么都没有的大空泡", "信标"], "乱山": ["碎成几百块，雷达全是回声", "巢"], "缺口坑": ["坑套坑，一层层", "埋掉的穹顶"], "尖山": ["热，气孔会响", "废竖井"], "坑群": ["一串小回水", "一船人"], "崖": ["崖里嵌着旧房间", "吊着的船"], "峡谷": ["头顶忽然是天", "沉在谷底的集市"], "丘群": ["小丘底下全是洞", "假洞"], "坑链": ["一串竖井，底下相通", "丢下的货"], "槽": ["又长又直，适合甩开追的", "伏击"], "崖坡": ["塌坡，压着一截街", "死船"], "沙丘海": ["沙在动，站不住", "漏斗"], "迷宫": ["没有一条直的", "藏人的地方"], "舌地": ["冰舌底下的空隙", "冻住的营地"], "大地": ["老，硬，安静", "没人的站"], "荒原": ["龟甲地，缝里有冰", "气站的残骸"], "流": ["凝住的熔岩，壳下是空的", "废船"], "蛇沟": ["弯，看不见前面", "劫匪"], "熔岩管": ["空的，直的，黑玻璃", "住着人"], "斑": ["沙，沙，沙", "半埋的路牌"], "亮暗斑": ["地色忽然变了", "路标"]}
FAUNA = {"冰": ["冻住的东西化开后活过来的", "寄居怪"], "沙": ["沙下漏斗", "搬尸虫", "吃锈软虫"], "岩": ["盲听兽", "走尸架"], "热": ["恋灯飞虫（地下的一种）", "盲听兽群"]}


def hsh(*a):
    x = 2166136261
    for c in "|".join(map(str, a)):
        x = ((x ^ ord(c)) * 16777619) & 0xFFFFFFFF
    return x / 4294967296


def vec(la, lo):
    p, l = math.radians(la), math.radians(lo)
    return (math.cos(p) * math.cos(l), math.cos(p) * math.sin(l), math.sin(p))


def build(C, GZ, KIND, R, gangs_of):
    G = [(g, vec(g[1], g[2])) for g in GZ.values() if g[4] not in ("AL", "LN")]
    out = []
    for e, (a, b) in enumerate(EDGE):
        for back in (0, 1):
            # 去和回不是同一条流：各走一边，深浅不同，路过的地方也不同
            s, t = (b, a) if back else (a, b)
            u, v = vec(C[s]["lat"], C[s]["lon"]), vec(C[t]["lat"], C[t]["lon"])
            dot = max(-1, min(1, sum(x * y for x, y in zip(u, v))))
            d = math.acos(dot)
            n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
            l = math.sqrt(sum(x * x for x in n)) or 1
            n = tuple(x / l for x in n)
            bow = 0.10 + 0.10 * hsh(e, back)
            wig = hsh(e, back, "w") * 6.28
            pts, N = [], max(8, int(d * 40))
            for k in range(N + 1):
                f = k / N
                p, q = math.sin((1 - f) * d) / math.sin(d), math.sin(f * d) / math.sin(d)
                off = math.sin(math.pi * f) * d * (bow + 0.05 * math.sin(f * 9 + wig))
                w = [p * u[i] + q * v[i] + n[i] * off for i in range(3)]
                m = math.sqrt(sum(x * x for x in w))
                pts.append([x / m for x in w])
            km = round(sum(math.acos(min(1, sum(i * j for i, j in zip(x, y)))) for x, y in zip(pts, pts[1:])) * R)
            mins = round(max(8, min(20, 6 + km / 260)))
            # 回水：流经过的真地貌。每两三分钟一个，按顺序
            near = []
            for g, w in G:
                best, at = min((math.acos(max(-1, min(1, sum(i * j for i, j in zip(w, p))))), k) for k, p in enumerate(pts))
                off = best * R
                if off < max(60, g[3] * 0.6) and 0.06 < at / N < 0.94:
                    near.append((at / N, g, off))
            near.sort(key=lambda x: x[0])
            want = max(3, min(8, round(mins / 2.5)))
            stops = []
            for i in range(want):
                lo, hi = 0.06 + 0.88 * i / want, 0.06 + 0.88 * (i + 1) / want
                c = [x for x in near if lo <= x[0] < hi]
                if c:
                    x = max(c, key=lambda x: hsh(x[1][0], e, back) + min(x[1][3], 300) / 600)
                    k = KIND.get(x[1][4], "坑")
                    stops.append(dict(name=x[1][0], lat=x[1][1], lon=x[1][2], kind=k, at=round(x[0], 2), what=MEET[k][0], find=MEET[k][1]))
                else:      # 没有真地貌的地方：一片没名字的黑，谁先到谁起名
                    p = pts[int((lo + hi) / 2 * N)]
                    stops.append(dict(name="", lat=round(math.degrees(math.asin(p[2])), 1), lon=round(math.degrees(math.atan2(p[1], p[0])), 1), kind="无名", at=round((lo + hi) / 2, 2), what="图上没有的地方", find="你起名"))
            mid = pts[N // 2]
            la = math.degrees(math.asin(mid[2]))
            bed = "冰" if abs(la) > 42 else "热" if "塔尔西斯" in (C[s]["region"], C[t]["region"]) and abs(la) < 30 else "沙" if not back else "岩"
            deep = round(120 + 700 * hsh(e, back, "d") + (900 if back else 0), -1)
            nm = NAMED.get((min(a, b), max(a, b)), "")
            nm = (nm + ("（回）" if back else "")) if nm else "%s到%s" % (C[s]["name"], C[t]["name"])
            own = sorted(set(gangs_of(s) + gangs_of(t)))
            out.append(dict(a=s, b=t, name=nm, km=km, min=mins, deep=int(deep), bed=bed, width=round(1.2 + 4 * hsh(e, back, "b"), 1), fauna=FAUNA[bed], gang=own[int(hsh(e, back, "g") * len(own))] if own and hsh(e, "q") < 0.6 else "", shut=["霜季", "喷季", "尘季", ""][int(hsh(e, back, "s") * 4)], wrecks=int(2 + 5 * hsh(e, back, "k")), stops=stops,
                            path=[[round(math.degrees(math.asin(p[2])), 2), round(math.degrees(math.atan2(p[1], p[0])), 2)] for p in pts]))
    # 从任何一座城顺着流都能到任何一座城
    for st in range(len(C)):
        seen, q = {st}, [st]
        while q:
            x = q.pop()
            for f in out:
                if f["a"] == x and f["b"] not in seen:
                    seen.add(f["b"]); q.append(f["b"])
        assert len(seen) == len(C), C[st]["name"]
    return out

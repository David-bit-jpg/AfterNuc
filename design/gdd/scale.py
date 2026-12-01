# 比例：一切都和人（1.76 米）放在一张图上量。生成 scale.html。数字取自游戏里现在的真实尺寸。
import os
HERE = os.path.dirname(os.path.abspath(__file__))
ROWS = [("人", 1.76, "胶囊高 176 厘米，眼高 156"), ("人蹲着", 1.16, ""), ("舱门", 1.84, "人直着走得过去"), ("自己挖的洞", 2.24, "宽 1.36"), ("支柱", 2.08, ""), ("船舱里", 2.10, "地板到顶"), ("船身", 4.64, "直径；船长 14.4，连爪宽 6.4"), ("尾瓣撑开的洞", 5.4, "宽 6.4 深 7.4"), ("土屋", 5.5, "直径 6.6"), ("小洞", 12, ""), ("码头洞", 19, "宽 60 长 68"), ("死船", 4.6, "多半和你的船同型，长 14"), ("大船", 18, "长 90，帮派和工会的"), ("盲听兽", 3.2, "长 9，和船差不多"), ("沙下漏斗", 14, "口宽 14"), ("寄居怪", 9, "背着一条死船"), ("大城的穹顶", 620, "宽 2400"), ("大东西走过的隧道", 48, ""), ("科普莱特的山", 3900, "谷底到最高处；谷 16 公里 × 8 公里"), ("水手谷的崖", 7000, "真实"), ("奥林帕斯山脚的崖", 7000, "真实"), ("土流", 1200, "宽 1.2 到 5 公里，厚几百米")]
def panel(names, span, w=1160, h=330):
    rows = [r for r in ROWS if r[0] in names]; k = (h - 46) / span; x = 20; o = []
    step = (w - 40) / len(rows)
    for n, v, t in rows:
        bw = min(step * 0.6, max(3, v * k * {"人": .28, "人蹲着": .4, "船身": 3.1, "大船": 5, "死船": 3.1, "码头洞": 3.4, "盲听兽": 2.8}.get(n, 1.0)))
        o.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s"/><text x="%.1f" y="%d">%s</text><text class="s" x="%.1f" y="%d">%g 米</text>' % (x, h - 40 - v * k, bw, v * k, "var(--hi)" if n.startswith("人") else "var(--b)", x, h - 22, n, x, h - 6, v))
        x += step
    return '<svg viewBox="0 0 %d %d">%s</svg>' % (w, h, "".join(o))
P = [("人和船", ["人", "人蹲着", "舱门", "自己挖的洞", "支柱", "船舱里", "船身", "尾瓣撑开的洞", "土屋"], 6.2), ("船和土里的东西", ["人", "船身", "死船", "盲听兽", "寄居怪", "小洞", "沙下漏斗", "大船", "码头洞", "大东西走过的隧道"], 50), ("城和山", ["人", "大东西走过的隧道", "大城的穹顶", "土流", "科普莱特的山", "水手谷的崖"], 7200)]
h = "".join("<h2>%s</h2>%s" % (t, panel(n, s)) for t, n, s in P)
h += "<table>" + "".join("<tr><td>%s<td>%g 米<td>%s" % r for r in ROWS) + "</table>"
open(os.path.join(HERE, "scale.html"), "w", encoding="utf-8").write('<!doctype html><html lang="zh"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>比例</title><style>:root{--bg:#f3ede2;--ink:#2a221a;--soft:#6f6150;--b:#b98a62;--hi:#1f7f74}@media(prefers-color-scheme:dark){:root{--bg:#17120e;--ink:#ecdfcb;--soft:#a89680;--b:#8f6a4c;--hi:#4fc0b0}}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.6 "Noto Serif SC",SimSun,serif}main{max-width:1180px;margin:0 auto;padding:18px 16px 40px}svg{width:100%%;height:auto;display:block}text{font-size:15px;fill:var(--ink)}.s{fill:var(--soft);font-size:13px}td{padding:2px 22px 2px 0;vertical-align:top}</style><main><h1>比例：一切对着人量</h1>%s</main></html>' % h)

# 数据在 places.py（站）和本文件（路），生成三样：map.json（给游戏用）、atlas.md（给人读）、map.html（可点的地图）。改完运行：python build_atlas.py
import json, os, math
HERE = os.path.dirname(os.path.abspath(__file__))
# 名, 经, 纬, 深(米), 靠什么, 地区, 远看（雷达/前窗里先看到的）, 进去第一眼, 规矩, 附近能钻到什么
import sys
sys.path.insert(0, HERE)
from places import PLACES, BANDS, SOUTH, NORTH, band
S = PLACES
E = [[0,1],[0,2],[1,2],[2,3],[1,4],[3,5],[2,5],[5,6],[6,7],[7,8],[8,9],[7,10],[3,10],[9,12],[12,11],[12,14],[11,13],[13,17],[14,15],[14,16],[16,17],[16,18],[15,18],[15,31],[18,19],[19,20],[20,21],[17,21],[20,23],[21,22],[22,23],[23,24],[0,26],[26,25],[25,4],[27,3],[27,26],[27,28],[28,10],[10,36],[29,9],[29,36],[29,30],[30,31],[31,32],[32,33],[33,23],[33,34],[34,35],[32,35],[24,34],[18,33],[30,32]]
W = [[24, 27], [22, 25]]
# 有名字的路：两头, 名, 路上是什么样
ROADS = {(7, 8): ["吊篮路", "贴着崖壁往下，右手边一直是空的"], (8, 9): ["漂路", "沙流最宽，什么都往这里漂"], (6, 7): ["长阶", "一路岩阶，像有人修过"], (5, 6): ["岔口", "走错一个就要多走一天"], (16, 18): ["黄水", "细沙，流得快，停不住"], (18, 33): ["滚石道", "石头比船大，隔一会儿滚一个"], (13, 17): ["泡泡冰", "冰里全是气泡，敲着走"], (21, 22): ["铁路", "旧隧道的残段，直，响"], (31, 32): ["下盆", "一口气下两千多米，分三道壳"], (30, 32): ["崖盆路", "从废址直插大城，野路"], (10, 36): ["冷路", "越走越硬，越走越静"], (34, 35): ["白线", "一层薄干冰夹在土里，顺着它走"], (0, 26): ["山脚", "几乎贴着地皮"], (26, 25): ["沙海底", "平，看得远，没处躲"], (27, 28): ["磁道", "罗盘没用，数着走"], (22, 25): ["背面路", "绕过图边，最长的一条，没有站"], (24, 27): ["边路", "绕过图边，拆船场的船都从这来"], (2, 5): ["玻璃管", "黑得发亮的整段熔岩管"], (25, 4): ["冰檐", "冰盖的下沿，滴水"]}
KIND = {"地表": (0, 60), "沙层": (60, 300), "冻土": (300, 800), "盐水层": (800, 1500), "硬岩": (1500, 2300), "热岩": (2300, 3001)}
tier = lambda d: next(k for k, (a, b) in KIND.items() if a <= d < b)
road = lambda a, b: ROADS.get((a, b)) or ROADS.get((b, a))
OPEN = ("露天", "崖")
def way(a, b):
    """这段路能怎么走：两头都见天，就能在地上开轮子；否则只能钻。"""
    return "地上能开，土里也能钻" if S[a]["kind"] in OPEN and S[b]["kind"] in OPEN else "只能钻"
BN = lambda s: ("南" if s["lat"] < 0 else "北") + band(s["lat"])["name"] if abs(s["lat"]) >= 10 else "赤道带"
out = dict(note="由 build_atlas.py 生成。经纬度凭记忆且为排版挪过，定稿前核对。深度单位米：露天和崖的站是比四周山口低多少，地下的站是离地面多少。", bands=[{k: v for k, v in b.items() if k != "test"} for b in BANDS],
           stations=[dict(s, id=i, layer=tier(s["depth"]), band=BN(s)) for i, s in enumerate(S)],
           roads=[dict(a=a, b=b, wrap=w, deepest=max(S[a]["depth"], S[b]["depth"]), name=(road(a, b) or ["", ""])[0], look=(road(a, b) or ["", ""])[1], way=way(a, b)) for L, w in ((E, False), (W, True)) for a, b in L])
# 每个地方都不一样：地形、地上、地下、规矩、底色，没有两个相同
for k in ("name", "form", "up", "under", "above", "below", "far", "inside", "custom", "link", "ground"):
    v = [x[k] for x in S]
    assert len(set(v)) == len(v), (k, [x for x in v if v.count(x) > 1])
assert len({(r["a"], r["b"]) for r in out["roads"]}) == len(E) + len(W)
for k in ROADS:
    assert list(k) in E + W or list(k)[::-1] in E + W, k
# 每个站都走得到
seen, q = {8}, [8]
while q:
    x = q.pop()
    for a, b in E + W:
        for u, v in ((a, b), (b, a)):
            if u == x and v not in seen:
                seen.add(v); q.append(v)
assert len(seen) == len(S)
json.dump(out, open(os.path.join(HERE, "map.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
deg = [[(b if a == i else a) for a, b in E + W if i in (a, b)] for i in range(len(S))]
ABOUT = {"塔尔西斯": "火山。地上是山坡、塌坑、熔岩流，地下是黑玻璃一样的熔岩管，哪里都有热气和铜。", "水手谷": "一道几公里高的大崖。地上是谷、墙、迷宫，人住在崖上、崖里、谷底。", "乌托邦": "北边的平原、干河和着陆场。房子、墙、桌子都是旧着陆器拆来的，号码还在。", "阿卡迪亚": "冰浅的北方。地上看着是沙，扒开就是冰；地下的街整条发亮。", "希腊盆地": "南边的老山和大坑。山围着盆，盆里有镇；最低的地方有最大的城。", "南极": "干冰和喷柱。人少，灯少，路长，天上有光。"}
m = ["# 地图册", "", "由 `build_atlas.py` 生成，别手改；站的设定写在 `places.py`。火星展开的墨卡托图，左右相连。%d 个站，%d 条路。可点的图见 `map.html`。" % (len(S), len(E) + len(W)), "",
     "**每个地方都有地上和地下，两边都能去。** 露天 %d 个（人住在天底下，多是山围着的盆地和谷），崖 %d 个（半开，住在崖里和洞口），地下 %d 个（住在土里，头顶的地表另有东西）。" % tuple(sum(x["kind"] == k for x in S) for k in ("露天", "崖", "地下")),
     "数字：露天和崖的站，是比四周山口低多少；地下的站，是离地面多少。", "", "## 纬度", "", "纬度管天、地、冷热和一年怎么过。", "", "| 带 | 天 | 地 | 一年 | 去那里图什么 |", "|---|---|---|---|---|"]
m += ["| %s | %s | %s | %s | %s |" % (b["name"], b["sky"], b["ground"], b["day"], b["find"]) for b in BANDS] + ["", SOUTH, NORTH, ""]
for r, t in ABOUT.items():
    m += ["## " + r, "", t, ""]
    for i in sorted((i for i, x in enumerate(S) if x["region"] == r), key=lambda i: S[i]["depth"]):
        x = S[i]
        m += ["### %s −%d　%s" % (x["name"], x["depth"], x["trade"]), "**%s，%s**，%s，%s。通：%s" % (x["kind"], x["form"], BN(x), tier(x["depth"]), "、".join("%s%s" % (S[k]["name"], "（%s）" % road(i, k)[0] if road(i, k) else "") for k in deg[i])),
              "- 地上：" + x["above"], "- 地下：" + x["below"], "- 上下怎么通：" + x["link"], "- 远看：" + x["far"], "- 进去：" + x["inside"], "- 规矩：" + x["custom"], ""]
m += ["## 有名字的路", ""] + ["- **%s**（%s—%s，最深 −%d，%s）：%s" % (v[0], S[a]["name"], S[b]["name"], max(S[a]["depth"], S[b]["depth"]), way(a, b), v[1]) for (a, b), v in ROADS.items()] + [""]
open(os.path.join(HERE, "atlas.md"), "w", encoding="utf-8").write("\n".join(m))
# ---- 可点的图
CSS = """:root{--bg:#f3ede2;--ink:#2a221a;--soft:#6f6150;--line:#b8a68e;--land:#e7dccb;--a:#4f8f86;--b:#b4602f;--c:#6b2f4f;--hi:#1f7f74;--sky:#ecd9bd}
@media(prefers-color-scheme:dark){:root{--bg:#17120e;--ink:#ecdfcb;--soft:#a89680;--line:#4d4034;--land:#201914;--a:#6fbfb2;--b:#d98046;--c:#c07aa4;--hi:#4fc0b0;--sky:#3a2c22}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.6 "Noto Serif SC","Songti SC",SimSun,serif}
main{max-width:1180px;margin:0 auto;padding:20px 16px 40px}h1{font-size:22px;margin:0 0 2px}p{margin:0 0 10px;color:var(--soft)}
svg{display:block;width:100%;height:auto;border:1px solid var(--line)}#mp{background:var(--land)}text{fill:var(--ink);font-family:inherit}
.r{stroke:var(--line);stroke-width:1.4;fill:none}.r.g{stroke:var(--a);stroke-width:1.8}.w{stroke-dasharray:5 4}.s{cursor:pointer}.s:focus{outline:none}.s .d{stroke:var(--land);stroke-width:1.5}
.on .d{stroke:var(--ink);stroke-width:3}.r.on{stroke:var(--ink);stroke-width:2.6}.box{display:grid;grid-template-columns:1.1fr 1fr;gap:16px 28px;padding:6px 0}
@media(max-width:760px){.box{grid-template-columns:1fr}}h2{font-size:20px;margin:0}dl{margin:8px 0 0;display:grid;grid-template-columns:4.2em 1fr;gap:4px 8px}dt{color:var(--soft)}dd{margin:0}
label{color:var(--soft);display:flex;gap:10px;align-items:center;padding:10px 0}input[type=range]{flex:1;accent-color:var(--hi)}b.v{min-width:5em;color:var(--ink)}.key{display:flex;gap:18px;flex-wrap:wrap;padding:8px 0 0;color:var(--soft)}.key svg{border:0;display:inline-block;width:14px;height:14px;vertical-align:-2px;margin-right:5px}"""
JS = """const D=__D__,A=__A__,sv=document.getElementById('mp'),N='http://www.w3.org/2000/svg',$=i=>document.getElementById(i);
const X=l=>20+(l+180)/360*1140,Y=b=>330-Math.log(Math.tan(Math.PI/4+b*Math.PI/360))*212;
const el=(t,a,p)=>{const e=document.createElementNS(N,t);for(const k in a)e.setAttribute(k,a[k]);(p||sv).appendChild(e);return e};
[[10,'赤道带'],[-10,''],[20,'低纬'],[-20,'低纬'],[35,'中低纬'],[-35,'中低纬'],[45,'中纬'],[-45,'中纬'],[60,'高纬'],[-60,'高纬']].forEach(([b,n])=>{el('line',{x1:20,x2:1160,y1:Y(b),y2:Y(b),stroke:'var(--line)','stroke-width':.5});if(n){const t=el('text',{x:1156,y:Y(b)+(b>0?14:-5),'text-anchor':'end','font-size':11,style:'fill:var(--soft)'});t.textContent=n}});
const S=D.stations,R=[],C={'露天':'var(--a)','崖':'var(--b)','地下':'var(--c)'};
for(const r of D.roads){const a=S[r.a],b=S[r.b],c='r'+(r.way[0]=='地'?' g':'')+(r.wrap?' w':'');
if(!r.wrap)R.push([r,[el('line',{x1:X(a.lon),y1:Y(a.lat),x2:X(b.lon),y2:Y(b.lat),class:c})]]);
else{const[e,w]=a.lon>b.lon?[a,b]:[b,a],y=(Y(a.lat)+Y(b.lat))/2;R.push([r,[el('line',{x1:X(e.lon),y1:Y(e.lat),x2:1160,y2:y,class:c}),el('line',{x1:20,y1:y,x2:X(w.lon),y2:Y(w.lat),class:c})]])}}
const mark=(k,x,y,p)=>k=='露天'?el('circle',{cx:x,cy:y,r:8,fill:C[k],class:'d'},p):k=='崖'?el('path',{d:`M${x-9} ${y+7}L${x} ${y-9}L${x+9} ${y+7}Z`,fill:C[k],class:'d'},p):el('rect',{x:x-7.5,y:y-7.5,width:15,height:15,fill:C[k],class:'d'},p);
const G=S.map(s=>{const g=el('g',{class:'s',tabindex:0,role:'button','aria-label':s.name}),x=X(s.lon),y=Y(s.lat);mark(s.kind,x,y,g);el('circle',{cx:x,cy:y,r:19,fill:'transparent',style:'stroke:none'},g);
let t=el('text',{x,y:y-13,'text-anchor':'middle','font-size':14},g);t.textContent=s.name;t=el('text',{x,y:y+24,'text-anchor':'middle','font-size':12,style:'fill:var(--soft)'},g);t.textContent=s.depth;
g.onclick=()=>show(s.id);g.onkeydown=e=>{if(e.key=='Enter'||e.key==' '){e.preventDefault();show(s.id)}};return g});
document.querySelectorAll('.key [data-k]').forEach(k=>{const v=k.querySelector('svg');mark(k.dataset.k,9,9,v);v.setAttribute('viewBox','-1 -1 20 20')});
// ---- 剖面：上半是天和地表，下半是土和里面的空。一种地形一种画法。
const rnd=n=>{let a=n*9301+49297;return()=>(a=(a*9301+49297)%233280)/233280};
const bump=(x,c,w,h)=>h*Math.exp(-(((x-c)/w)**2)),st=(x,a,b)=>{const t=Math.min(1,Math.max(0,(x-a)/(b-a)));return t*t*(3-2*t)};
const U={volcano:x=>st(x,.15,.95)*120-st(.4-x,0,.06)*18,pits:x=>30-[.18,.36,.54,.72,.88].reduce((s,c)=>s+(Math.abs(x-c)<.035?58:0),0),caldera:x=>70-Math.abs(x-.5)*40+bump(x,.3,.1,40)+bump(x,.7,.1,40)-(Math.abs(x-.5)<.14?70:0)-(Math.abs(x-.56)<.06?16:0),skylights:x=>20+x*90-[.16,.27,.38,.49,.6,.71,.82].reduce((s,c)=>s+(Math.abs(x-c)<.012?60:0),0),graben:x=>20+x*22-(x*14%1<.22?16:0),
maze:x=>(x*9%1<.42?-40:52),wall:x=>x<.42?110-Math.floor(x*30)%2*2:x<.5?110-(x-.42)*1700:-26,lakebed:x=>100-st(x,.06,.24)*128+st(x,.76,.95)*128+(x>.24&&x<.76?Math.floor(Math.abs(x-.5)*20)*3:0),valley:x=>120*(1-st(x,.04,.3))+140*st(x,.68,.96)+Math.sin(x*40)*3-22,chaos:x=>Math.sin(x*47)>.1?26+Math.sin(x*9)*10:-24,crater:x=>18+bump(x,.28,.04,22)+bump(x,.72,.04,22)-(st(x,.28,.36)-st(x,.64,.72))*70,
floodplain:x=>[.22,.5,.8].reduce((s,c)=>s+Math.max(0,34-Math.abs(x-c)*(x<c?600:300)),0)-6,channel:x=>48-(st(x,.3,.36)-st(x,.66,.72))*78+(x>.36&&x<.66?Math.abs(Math.sin(x*70))*9:0),mudcones:x=>[.1,.24,.4,.55,.72,.9].reduce((s,c,i)=>s+Math.max(0,(22+i%3*12)-Math.abs(x-c)*800),0)-4,spherules:x=>Math.abs(Math.sin(x*260))*3+(Math.abs(x-.74)<.02?20:0),ringbasin:x=>70-(st(x,.02,.2)-st(x,.8,.98))*92+(x>.36&&x<.64?(Math.sin(x*120)>0?22:0):0),steps:x=>60-Math.min(8,Math.floor((.5-Math.abs(x-.5))*18))*12,mesas:x=>[[.1,.2],[.42,.56],[.8,.93]].some(([a,b])=>x>a&&x<b)?84:Math.max(-8,[.2,.56,.93].reduce((s,c)=>Math.max(s,x>c?34-(x-c)*200:-8),-8)),dunes:x=>{const t=x*5%1;return t<.75?t*54:40*(1-(t-.75)*4)},
delta:x=>92-(st(x,.03,.2)-st(x,.8,.98))*120+(x>.2&&x<.55?34-(x-.2)*30:0),bowl:x=>80*(1-st(x,.02,.3))-18+(x>.3?Math.sin(x*140)*2:0),scallops:x=>12-[.15,.4,.66,.88].reduce((s,c)=>s+Math.max(0,34-Math.abs(x-c)*(x<c?900:320)),0),cones:x=>bump(x,.2,.07,74)+bump(x,.52,.09,104)+bump(x,.84,.06,64)-8,moundcrater:x=>58-(st(x,.04,.2)-st(x,.8,.96))*92+bump(x,.5,.12,150),hills:x=>60-(st(x,.02,.14)-st(x,.86,.98))*70+bump(x,.34,.05,54)+bump(x,.66,.05,48),icesheet:x=>6+Math.sin(x*18)*3-(Math.abs(x-.62)<.05?34:0),flat:x=>(x*11%1<.12?9:0),
yardangs:x=>{const t=x*8%1;return Math.max(0,t<.2?t*230:46*(1-(t-.2)*1.2))},troughs:x=>54+Math.sin(x*13)*34-[.22,.5,.79].reduce((s,c)=>s+bump(x,c,.06,76),0),snowring:x=>bump(x,.1,.06,120)+bump(x,.2,.05,96)+bump(x,.82,.05,104)+bump(x,.92,.06,124)-14+Math.abs(Math.sin(x*34))*7,pocked:x=>44-[[.2,.16,40],[.2,.05,24],[.56,.2,56],[.62,.06,24],[.48,.04,16],[.88,.1,34]].reduce((s,[c,w,h])=>s+(Math.abs(x-c)<w?h*Math.sqrt(1-((x-c)/w)**2):0),0),tworing:x=>-20+[.08,.22,.36,.64,.78,.92].reduce((s,c,i)=>s+bump(x,c,.035,[118,82,50,50,82,118][i]),0),deepbasin:x=>150-(st(x,0,.22)-st(x,.78,1))*190+Math.sin(x*60)*3,petals:x=>44-Math.abs(x-.5)*76+Math.abs(Math.sin((x-.5)*24))*18-(Math.abs(x-.5)<.06?26:0),stripes:x=>20+Math.sin(x*62)*6,icecliff:x=>x<.5?-18:x<.56?-18+(x-.5)*2300:120,geysers:x=>4+Math.sin(x*9)*4};
function hole(k,s,q,y0){const d=[],E=(x,y,a,b)=>d.push(`M${x-a} ${y}A${a} ${b} 0 1 1 ${x+a} ${y}A${a} ${b} 0 1 1 ${x-a} ${y}Z`),B=(x,y,w,h)=>d.push(`M${x} ${y}h${w}v${h}h${-w}Z`),L=(a,b,c,e,w)=>{const n=Math.hypot(c-a,e-b),u=-(e-b)/n*w,v=(c-a)/n*w;d.push(`M${a+u} ${b+v}L${c+u} ${e+v}L${c-u} ${e-v}L${a-u} ${b-v}Z`)};const m=280,y=y0;
({shaft(){B(m-22,y-90,44,180);for(let i=0;i<5;i++)B(m-60,y-70+i*34,120,8)},hive(){for(let i=0;i<15;i++)E(150+i%5*64+(i/5|0)%2*32,y-34+(i/5|0)*38,24,15)},tube(){E(m,y,240,44)},tubes(){for(let i=0;i<7;i++)E(90+i*62,y-20-i*9,25,17);L(80,y,480,y-60,4)},dike(){for(let i=0;i<9;i++)L(70+i*52,y-60,90+i*52,y+60,6)},maze(){for(let i=0;i<9;i++)L(60+q()*440,y-55+q()*110,60+q()*440,y-55+q()*110,5)},ledges(){for(let i=0;i<6;i++)B(60,y-70+i*26,170-i*14,9)},cavern(){E(m,y,160,56)},dome(){d.push(`M36 ${y}A62 52 0 0 1 160 ${y}Z`);B(158,y-14,40,14);L(90,y,130,y+80,9)},glass(){for(let i=0;i<11;i++)L(130+i*30,y-40+q()*60,150+i*30+q()*24,y+10+q()*50,5+q()*7)},eddy(){for(let i=0;i<4;i++)E(m,y-36+i*26,170-i*36,8)},cell(){for(let i=0;i<8;i++)B(150+i*34,y-30,22,20);L(160,y-10,90,y+40,4);L(400,y-10,470,y+36,4)},lander(){L(230,y-80,330,y+80,34)},wells(){for(let i=0;i<6;i++)B(130+i*62,y-80,7,90);L(80,y+12,500,y+20,7)},bubbles(){for(let i=0;i<13;i++)E(90+q()*380,y-40+q()*90,14+q()*26,12+q()*18)},lab(){for(let i=0;i<4;i++)E(150+i*90,y,32,32);L(150,y,420,y,5)},ruins(){for(let k=0;k<3;k++)for(let i=0;i<9;i++)B(110+i*40,y-50+k*40,26,18+q()*12)},rings(){E(m,y-30,150,12);E(m,y+6,105,12);E(m,y+42,60,12);B(m-5,y-30,10,110)},glacier(){L(70,y-20,480,y+20,16);for(let i=0;i<5;i++)B(120+i*76,y-40,6,80)},quicksand(){for(let i=0;i<9;i++)E(90+q()*400,y-40+q()*80,20,12)},channels(){for(let k=0;k<4;k++)L(70,y-40+k*28,500,y-50+k*34,6)},oxfarm(){E(m,y,235,26)},bunker(){B(150,y-40,260,80);B(90,y-8,60,16)},springs(){E(150,y,40,52);E(280,y,40,52);E(410,y,40,52);E(m,y+30,200,20)},strata(){for(let k=0;k<6;k++)B(130+k*18,y-66+(5-k)*0+k*-18+60,300-k*36,9)},silica(){E(210,y,56,30);E(310,y+14,66,34);E(390,y-6,36,22)},icecity(){for(let k=0;k<3;k++)for(let i=0;i<10;i++)B(80+i*42,y-44+k*34,32,20)},voids(){for(let k=0;k<4;k++)E(180+k*66,y-40+k*26,110,8)},hulks(){for(let i=0;i<7;i++)E(130+i%4*96,y-34+(i/4|0)*46+i%2*8,44,13)},magnetite(){E(180,y,70,34);E(340,y+10,90,40);L(180,y,340,y+10,6)},lake(){d.push(`M70 ${y}A210 46 0 0 1 490 ${y}L440 ${y+34}L120 ${y+34}Z`)},drifts(){B(70,y-6,420,22);for(let i=0;i<8;i++)B(90+i*52,y-34,34,30)},greatdome(){d.push(`M70 ${y+30}A210 100 0 0 1 490 ${y+30}Z`);E(m,y+62,90,16)},sponge(){for(let i=0;i<46;i++)E(80+q()*400,y-55+q()*110,5+q()*9,4+q()*7)},corridor(){B(20,y-6,520,12);for(let i=0;i<24;i++)B(30+i*21,y-16+i%2*22,10,10)},layers(){for(let k=0;k<6;k++)B(310,y-70+k*24,200-k*12,8)},dryice(){E(m,y-20,180,30);E(m+60,y+26,110,16)}})[k]();return d.join('')}
function draw(s){const v=$('sec');v.innerHTML='';const g=x=>U[s.up](x),y0=190;let p='M0 '+(y0-g(0));for(let i=1;i<=280;i++)p+=`L${i*2} ${(y0-g(i/280)).toFixed(1)}`;
const df=el('defs',{},v),lg=el('linearGradient',{id:'sk',x1:0,y1:0,x2:0,y2:1},df);el('stop',{offset:0,'stop-color':s.light,'stop-opacity':.55},lg);el('stop',{offset:1,'stop-color':s.light,'stop-opacity':.95},lg);
el('rect',{x:0,y:0,width:560,height:400,fill:'var(--sky)'},v);el('rect',{x:0,y:0,width:560,height:400,fill:'url(#sk)'},v);el('circle',{cx:470,cy:30+Math.abs(s.lat)*1.1,r:11,fill:'#fff','fill-opacity':.85},v);
if(s.up=='geysers')for(let i=0;i<6;i++)el('path',{d:`M${60+i*88} 188q-4 -70 8 -120q14 50 4 120Z`,fill:s.ground,'fill-opacity':.6},v);if(s.up=='cones')for(const x of[112,291,470])el('ellipse',{cx:x+12,cy:y0-g(x/560)-12,rx:22,ry:9,fill:'#fff','fill-opacity':.55},v);
el('path',{d:p+'L560 400L0 400Z',fill:s.ground},v);el('path',{d:p+'L560 400L0 400Z',fill:'#000','fill-opacity':.18},v);el('path',{d:p,fill:'none',stroke:Math.abs(s.lat)>=42?'#f4f8ff':'#fff','stroke-opacity':Math.abs(s.lat)>=42?.95:.35,'stroke-width':Math.abs(s.lat)>=42?5:1.6},v);
if(s.up=='icecliff')for(let i=0;i<9;i++)el('line',{x1:318,x2:560,y1:86+i*14,y2:86+i*14,stroke:'#fff','stroke-opacity':i%2?.7:.25,'stroke-width':4},v);
const cp=el('clipPath',{id:'gd'},df);el('path',{d:p+'L560 400L0 400Z'},cp);const hy=s.kind=='地下'?318:s.kind=='崖'?(['ledges'].includes(s.under)?178:['strata'].includes(s.under)?200:['layers'].includes(s.under)?190:['dome'].includes(s.under)?206:['maze'].includes(s.under)?312:262):290;el('path',{d:hole(s.under,s,rnd(s.id+3),hy),fill:'#120c09','fill-opacity':.85,'clip-path':'url(#gd)'},v);el('path',{d:hole(s.under,s,rnd(s.id+3),hy),fill:s.light,'fill-opacity':.5,'clip-path':'url(#gd)'},v);
const t=el('text',{x:12,y:24,'font-size':15},v);t.textContent=s.form}
function show(i){const s=S[i];G.forEach((g,k)=>g.classList.toggle('on',k==i));let rs=[];for(const[r,l]of R){const on=r.a==i||r.b==i;l.forEach(e=>e.classList.toggle('on',on));if(on){const o=S[r.a==i?r.b:r.a];rs.push(`<dt>${r.name||'路'}</dt><dd>到 ${o.name}，${r.way}${r.look?'：'+r.look:''}</dd>`)}}
draw(s);const b=D.bands.find(b=>s.band.endsWith(b.name)&&(s.band.length-b.name.length<=1));
$('st').innerHTML=`<h2>${s.name} −${s.depth}</h2><div style="color:var(--soft)">${s.region}，${s.band}，${s.kind}，${s.trade}</div><dl><dt>地上</dt><dd>${s.above}</dd><dt>地下</dt><dd>${s.below}</dd><dt>怎么通</dt><dd>${s.link}</dd><dt>远看</dt><dd>${s.far}</dd><dt>进去</dt><dd>${s.inside}</dd><dt>规矩</dt><dd>${s.custom}</dd></dl>`;
$('rd').innerHTML=`<dl><dt>${s.band}</dt><dd>${b.sky}。${b.ground}。${b.day}。</dd><dt>这一片</dt><dd>${A[s.region]}</dd>${rs.join('')}</dl>`}
$('rg').oninput=e=>{const v=+e.target.value;$('ro').textContent='−'+v+' 米';const ok=s=>s.kind!='地下'||s.depth<=v;G.forEach((g,i)=>g.style.opacity=ok(S[i])?1:.18);R.forEach(([r,l])=>l.forEach(x=>x.style.opacity=ok(S[r.a])&&ok(S[r.b])?1:.15))};show(8);"""
JS = JS.replace("__D__", json.dumps(out, ensure_ascii=False)).replace("__A__", json.dumps(ABOUT, ensure_ascii=False))
KEY = "".join('<span data-k="%s"><svg></svg>%s</span>' % (k, t) for k, t in (("露天", "露天（盆地、谷、平原）"), ("崖", "崖（半开）"), ("地下", "地下"))) + '<span style="color:var(--a)">绿线：地上也能开</span>'
open(os.path.join(HERE, "map.html"), "w", encoding="utf-8").write('<!doctype html><html lang="zh"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>火星地图册</title><style>%s</style><main><h1>火星地图册</h1><p>每个地方都有地上和地下。点一个站看它的剖面；虚线绕过图边；横线是纬度带。</p><svg id="mp" viewBox="0 0 1180 700" aria-label="火星站点与路线"></svg><div class="key">%s</div><label>船的耐深<input id="rg" type="range" min="0" max="3000" step="50" value="3000"><b class="v" id="ro">−3000 米</b></label><div class="box"><section><svg id="sec" viewBox="0 0 560 400" role="img" aria-label="剖面"></svg></section><section id="st"></section></div><section id="rd"></section></main><script>%s</script></html>' % (CSS, KEY, JS))
print(len(S), "stations", len(E) + len(W), "roads; named", len(ROADS))

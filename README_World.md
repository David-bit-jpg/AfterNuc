# 开放世界模板（中世纪 × 现代废墟）

地图 `/Game/World/Maps/World_Main`，游戏模式 `OWGameMode`。玩法方向：俯视角探索、打怪收集、建设可移动的要塞基地。现代城镇和工厂像是"穿越"过来的，中世纪怪物从裂缝里冒出来。

## 怎么进
内容浏览器打开 `World/Maps/World_Main`，点 Play。（编辑器默认关卡仍是塔防的 `TD_Meadow`。）

## 操作
- WASD 或鼠标移到屏幕边缘：平移镜头；滚轮：缩放；F：回到要塞
- 右键地面：要塞开过去（没有动力就动不了）
- 1–6 选模块（动力舱、防御塔、仓库、工坊、兵营、城垛），左键点甲板建造；X 拆除模式
- P 或左键点动力舱：打开动力面板，给每个动力舱换动力来源

## 移动要塞（`OWFortress`）
- 一块 8×6 格的带轮甲板，模块按格子吸附。底座数据就是 `Modules` 数组，存档只需存这个数组
- **动力不一定是机器**：每个动力舱装一种动力来源——火炉（烧柴，⚡3）、骷髅苦力（⚡2）、史莱姆（⚡1）、吸血蝠（⚡2）、骷髅重甲兵（⚡4）、幼龙（⚡8）。怪物会在踏车里跑或扇动曲柄
- 怪物来自"俘虏栏"（`Captives`），换下来的回到俘虏栏。速度 = 总动力 × `SpeedPerPower`
- 防御塔会转向最近的敌人（开火留给战斗系统）

## 地图（`OWWorldMap`）
- 11 个区域：起点营地、橡溪村、渔歌湾、镜湖、低语森林、黑沼泽、断崖采石场、幽影裂隙、旧王城废墟，以及现代的锈港镇和灰烟工厂
- 30 个地点（`Places`）：NPC（酒馆老板、铁匠、商人、村长、渔夫、拾荒者）、3 个撤离驿站、匪营、怪物巢穴和裂缝、资源点、随机事件点、地标。小地图、地图界面、NPC 和随机事件系统以后直接读这份数据
- 道路分三种：石板路、土路、柏油路（柏油路带车道线、电线杆、路灯、废弃车辆）
- 地面材质 `M_OW_Ground` 用两张运行时生成的遮罩混 8 层：草、林地、泥、沙、石板、柏油、水泥、裂隙腐化
- 地形噪声用 **FastNoise2**（会话开始下载的 10 个开源库之一）：域扭曲分形噪声决定区域边界和地面斑块，细胞噪声决定树丛的聚集和林间空地。代码在 `OWNoise.cpp`，库编译好放在 `Source/ThirdParty/FastNoise2`
- 细节面板里 `WorldMap` 的 Rebuild 按钮重新生成；改 `Seed` 换一种摆法；`Reset To Default Layout` 恢复默认布局

## 美术素材（全部 CC0，原包在 `D:\GameDev\downloads`）
| 文件夹 | 来源 | 用在哪 |
|---|---|---|
| Hexagon | KayKit Medieval Hexagon | 村庄建筑（酒馆、铁匠铺、教堂、民居）、木桶水桶 |
| Forest | KayKit Forest Nature | 树、灌木、石头、草 |
| Resources | KayKit Resource Bits | 油桶、木料、石砖、零件堆、托盘 |
| Builder | KayKit Medieval Builder | 备用 |
| Survival | Kenney Survival Kit | 营地帐篷、工作台、铁砧、栅栏、铁皮墙 |
| Town | Kenney Fantasy Town | 摊位、路灯、推车、篱笆 |
| Suburban / Commercial / Industrial / Roads | Kenney City Kits | 锈港镇民房、商店、工厂、集装箱、水塔、电线杆、路牌 |
| Vehicles | Kenney Car Kit | 废弃汽车和卡车 |

导入：`Tools/td_import_art.py`（设 `PART="包名"`）；整理材质和法线：`Tools/td_fix_packs.py`。

## 工具脚本
- `ow_level.py`：重建整个关卡（灯光、地图、要塞）
- `ow_materials.py`：重建地面和水的材质
- `ow_capture.py`：后台截图，支持正交俯视（可当小地图底图）

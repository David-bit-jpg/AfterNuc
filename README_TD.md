# 中世纪塔防模板（UE 5.8）

俯视角 3D 塔防，玩法上融合了“凑羁绊”和“三选一强化”。画面用的是免费可商用（CC0）的低多边形素材包，见下面“美术素材”一节；素材缺失时代码会自动退回引擎基础几何体，游戏照样能玩。

## 怎么玩
- 打开项目会直接进入关卡 `/Game/TD/Maps/TD_Meadow`，点 Play 开始。
- 点空地上的石台建塔，点塔可以升级或出售。快捷键：1/2/3 建塔，U 升级。
- 空格开始下一波。提前开战会按剩余秒数给金币。F 切换 1 倍/2 倍速度。
- 镜头：WASD 或鼠标移到屏幕边缘平移，滚轮缩放，右键或 Esc 取消选择。
- 第 2、5、8 波结束后弹出“国王颁布诏令”，三选一，效果持续整局（相当于强化）。

## 系统
| 系统 | 内容 | 改哪里 |
|---|---|---|
| 塔 | 弓箭塔、火炮塔、法师塔，每种 3 级，模型会随等级变化 | `TDLibrary.cpp` 里的 `GetTowerStats`；外形在 `TDTower.cpp` |
| 敌人 | 8 种：骷髅小兵、骷髅斥候（快）、骷髅重甲兵（有护甲）、骷髅巫王（首领）、史莱姆（慢、成群）、吸血蝠（飞行、快）、亡骨（快、轻甲）、幼龙（飞行首领）。都有骨骼动画，受击闪白、减速变蓝 | `GetEnemyDef`；外形在 `TDEnemy.cpp` 的 `BuildSkeleton`（骷髅）和 `BuildMonster`（怪物）。骷髅的枚举名仍是 Goblin/Wolf/Orc/Ogre |
| 飞行单位 | 飞在路面上方，火炮塔打不到（只打地面），要靠弓箭塔和法师塔 | `FEnemyDef::bFlying` / `Hover`；`TDTower::FindTarget` |
| 波次 | 10 波，每波血量递增 | `TDGameMode.cpp` 里的 `BuildDefaultWaves`，也可以在编辑器里改 GameMode 的 `Waves` |
| 旗帜羁绊 | 每座塔带 2 面旗帜，同一旗帜的塔数量达到阈值就激活加成：游侠、炮兵、秘法、王庭、铁匠 | `TowerTraits` / `TraitThresholds` / `TraitEffect`，数值在 `GetEffectiveStats` |
| 王国诏令 | 12 种三选一强化，例如加伤害、加攻速、加射程、利息、减速、羁绊计数 +2 | `DecreeName` / `DecreeDesc`，效果在 `GetEffectiveStats` 和 `ChooseDecree` |
| 界面 | 全部用 Slate 写成，不依赖任何编辑器资产 | `TDHud.cpp` |
| 场景 | 道路由样条线生成，在编辑器里拖动样条点会自动重铺；树林、石头、花草、栅栏、城堡、传送门按随机种子摆放素材模型 | `TDPath`、`TDScenery`（细节面板里的 Rebuild 按钮可以重新生成，改 `Seed` 换一种摆法） |

## 美术素材
全部是 CC0（公有领域，可商用，不需要署名），原始下载在 `D:\GameDev\downloads`，导入后在 `Content/TD/Art`：

| 文件夹 | 来源 | 用在哪 |
|---|---|---|
| `TowerKit` | Kenney Tower Defense Kit（kenney.nl） | 三种塔的塔身、弩车/火炮/水晶、箭和炮弹、传送门水晶 |
| `CastleKit` | Kenney Castle Kit | 终点城堡、3 级塔上的旗子 |
| `NatureKit` | Kenney Nature Kit | 树、石头、灌木、花、草、栅栏、树桩、睡莲 |
| `Skeletons` | KayKit Skeletons（免费版）+ KayKit Character Animations（kaylousberg.itch.io） | 四种骷髅敌人、武器、骨骼动画 |
| `Creatures` | Quaternius Lowpoly Animated Monsters（quaternius.itch.io） | 史莱姆、吸血蝠、亡骨、幼龙（动画在各自文件里） |
| `Textures` | Poly Haven（polyhaven.com）：leafy_grass、dirt、cobblestone_floor_01 | 草地（`M_TD_Ground`，噪声混泥地）和石板路（`M_TD_Road`，按世界坐标平铺） |

- 塔的外形在 `TDTower.cpp` 的 `BuildFromKit` 里按“底座 + 中段 + 顶层 + 武器”叠起来，换零件只要改那几个名字。
- 所有素材共用一个材质 `M_TD_Atlas`（贴图 × 色调，外加自发光参数），受击闪白、减速变蓝、水晶发光都靠它。
- 重新导入：`Tools/td_import_art.py`（导入模型和动画），再跑 `Tools/td_art_materials.py`（建材质、改色调、修法线）。
- 原计划的 Quaternius Ultimate Monsters 在 Google Drive 上，下载配额已用完下不了，换成了同作者在 itch 上的免费怪物包；ambientCG 在这台机器的网络上连不上，贴图换成了同样是 CC0 的 Poly Haven。
- 已知坑：用旧版 FBX 导入器导入时，骨架和动画不一定会自动存盘，导入脚本最后会把整个文件夹强制保存一遍。
- 已知坑：这几套 FBX 走 UE 5.8 的 Interchange 导入时，自动重算的法线是反的，侧面会发黑。`td_art_materials.py` 会把法线改回用文件自带的。

## 加一种新塔
1. 在 `ETDTowerType` 里加一个枚举值。
2. 在 `GetTowerStats`、`TowerName`、`TowerBlurb`、`TowerTraits` 里各补一个分支。
3. 在 `TDTower.cpp` 里写一个 `BuildXxx()` 来拼外形。
4. 在 `TDHud.cpp` 的 `MakeBuildMenu` 里加一张建造卡片。

## 工具脚本（`Tools/`）
- `ue_exec.py`：往正在运行的编辑器发 Python 代码。
- `td_materials.py`：重建 3 个主材质。
- `td_import_art.py` / `td_art_materials.py`：导入 CC0 素材、建素材材质。
- `td_level.py`：重建整个关卡，包括灯光、道路、建塔石台和场景。
- `td_playtest.py`：脚本化试玩，可以开始、建塔、出波、截图。
- `cap_game.py` / `cap_wide.py`：在编辑器后台对场景截图。
- `grab_window.ps1`：截取编辑器窗口，带界面。

# 等距 2D 精灵 / 瓦片地图基础库（UE 5.8）

仿 Project Zomboid 的做法：所有东西都是**预先从 3D 模型烘焙出来的 2D 像素精灵**，按 1 m 网格拼地图，人物是 8 方向的帧动画。
示例关卡：`/Game/Sprites/Maps/Sprite_Town`（点 Play，WASD 走、Shift 跑、滚轮缩放 1–4 倍，默认 1 倍即 1 个精灵像素 = 1 个屏幕像素）。

## 核心思路（和普通 2D 引擎不同的地方）
- **固定视角**：2:1 等距，相机俯仰 -30°、偏航 45°。1 格 = 1 m = 菱形宽 128 像素，即 1 像素 = 1.1049 cm（11-29 从 64 像素提到 128，像素颗粒细一倍）。改精度只需同时改 `sprite_bake.py` 的 `PX_PER_M`、`IsoSpriteTypes.h` 的 `CmPerPx`、`sprite_materials.py` 的 `CM`，再全部重烘。
- **精灵画在"代理盒"上**：每张精灵都对应一个看不见的盒子，大小就是原来 3D 物体的包围盒。材质按屏幕位置算出该取精灵的哪个像素，所以：
  - 画面是像素级精确的 2D（不变形、不模糊）；
  - 遮挡用的是盒子的真实深度——人走到车后、墙后、屋檐下都会被逐像素正确挡住，不用手调绘制顺序。
- **像素相机**：按 1/Zoom 分辨率渲染再最近邻放大，相机位置吸附到像素格，画面不抖。后处理替换色调映射，精灵颜色原样显示。
- **视线（仿 Zomboid B42）**：`UIsoVisionComponent`（地图 Build 后在游戏里自动创建）。每次玩家移动，按挡视线的墙段算出真实可见区域（可见多边形），画进一张覆盖全图的俯视遮罩；GPU 上再做模糊 + 视野锥（身前亮、身后暗，身边 `NearRadius` 内不管朝向都看得见）+ 时间渐变，另一张图累计"看到过的地方"。精灵材质按像素世界坐标采样：屋外看不见 = `OutdoorHidden`（0.55，视锥看得出来）、屋内看过 = `IndoorRemembered`（0.35），没看过 = `IndoorUnseen`（0 = 纯黑，像 Zomboid；墙看外侧亮度，照常显示）。门洞、窗、玻璃店面不挡视线。编辑器视图不受影响。游戏逻辑用 `HasLineOfSight(A, B)`。
- **按格明暗**：地板每格只取格中心一点，墙每片取两侧各一点（取亮的），家具取摆放点——整块亮或暗，不会出现斜切的光斑。`SetSpriteVisionPoints` 设取样点；不设的精灵仍逐像素。
- **渐变**：切墙、揭顶、招牌隐藏都用 4×4 像素抖动溶解（`FadeTime` 0.25 秒），不再瞬间跳变。精灵每实例自定义数据：0/1 屏幕原点，2 亮度，3 是否受视线影响（屋顶为 0），4 不透明度。
- 揭顶条件：在房内、离房子 `RoofRevealMargin` 格内，或房子挡在镜头和玩家之间。
- **切墙（对照 Zomboid B42 录像）**：一面墙 = 同一栋、同一条线、隔开同样两块地方（房间|房间 或 房间|屋外）的首尾相连墙段。隐藏哪些：①玩家所在房间朝镜头的两面墙（-X/-Y 侧）；②任何挡住玩家的墙。人在屋外时房子不打开（只隐藏挡住人的墙；贴近或被房子挡住时揭屋顶）。被切的墙变成一面半透明的墙（`CutGlassOpacity`=0.3，用半透明材质 M_SpriteTrans 的真透明，不抖动）并留 42 cm 矮墙（`bShowCutStub`）；`CutGlassOpacity`=0 且关掉矮墙就是彻底隐形。`bCutOutline`（浅色细轮廓）保留但默认关。地板的视线明暗逐像素取样，光影平滑过渡，不再按格子跳变；墙和家具仍按整块取亮度。渐变 0.12 秒。
- 挂在外墙上的东西（招牌）用 `AddObjectOnBuilding`，房子切墙时一起隐藏。
- **墙在格子边上**（不是格子里），每面墙都烘焙了"矮墙"版本，用于 Zomboid 式的切墙。

## 自家画风（后处理 `SpritePost.cs` 的样式 2/3）
- **不加外描边**：不在轮廓外再套一圈黑线（旧做法会让边缘变粗）。改为把轮廓自身最外一圈像素重新上色：上沿提亮成一条细高光，左右下沿压暗成"同色系的深一号"，所以边缘只有 1 像素、而且带颜色。
- **直边**：烘焙时按 4 倍分辨率拍（`sprite_bake.py` 的 `SS`），后处理把每 4×4 块平均成 1 个像素，覆盖过半才算实心。这样直线边缘是规整的台阶，不会有一颗颗凸出来的像素，贴图细节也保留。
- 内部细线（`InnerLines`）和平滑+小调色板（`-Flat 1`）都做过，默认关：前者显得脏，后者丢细节。
- **调色**：暗部整体抬一点（黑色家具也能看出形状），饱和度略升，暗部偏蓝紫、亮部偏暖。
- **减色**：每通道 32 级。地板不做边缘处理（要无缝拼接）；墙、栅栏、树篱这类左右拼接的件只做上沿高光（样式 3），拼缝处不出线。
- `sprite_post.ps1 -Style 1` 可退回旧的黑描边。

## 代码结构（`Source/UE5Game/IsoSprite/`）
| 文件 | 作用 |
|---|---|
| `IsoSpriteTypes` | 视角常量、查精灵 `IsoSprite::Find(name)`、像素吸附、8 方向换算。清单文件变了会自动重载 |
| `UIsoSpriteLayerComponent` | 精灵批量渲染层：`AddSprite(名字, 世界坐标)` 返回句柄，`SetSpriteVisible`、`ClearSprites` |
| `UIsoTileMapComponent` | 瓦片地图：`ResetMap`、`SetFloor/FillFloor`、`SetWall`、`AddObjectAt`、`AddBuilding`，填完调 `Build()`；每帧 `UpdateCutaway(玩家脚下)`。自带墙和物件的碰撞、地图外围铺地面 |
| `UIsoSpriteAnimComponent` | 8 方向帧动画，挂在角色上按速度自动切 idle/walk/run；`ForcedAction` 播一次性动作 |
| `UIsoPixelCameraComponent` | 像素相机，`Zoom` 1–4，`Grade` 整体调色（昼夜/天气） |

全部是 `BlueprintCallable`，蓝图里也能直接用。示例游戏代码：`OWSpriteTown.cpp`（街区生成）、`OWSpriteSurvivor.cpp`（主角）。

### 最小用法（C++）
```cpp
UIsoTileMapComponent* Map = ...;            // 挂在任意 Actor 上
Map->ResetMap(FIntPoint(40, 30));
Map->FillFloor({0, 0}, {40, 30}, "grass");
Map->FillFloor({5, 5}, {15, 13}, "wood");
FIsoWall W; W.Cell = {5, 5}; W.Axis = EIsoWallAxis::X; W.Sprite = "wall_brick_x_n_window"; Map->SetWall(W);
Map->AddObjectAt("prop_sofa_1", FVector2D(8.5, 7.0), /*挡路*/ true);
FIsoBuilding B; B.Min = {5, 5}; B.Max = {15, 13}; B.RoofSprite = "roof_10x8_shingle_x"; Map->AddBuilding(B);
Map->Build();
// 每帧：Map->UpdateCutaway(玩家脚下坐标);
```

## 精灵命名约定
| 类型 | 名字 | 说明 |
|---|---|---|
| 地板 | `floor_<种类>_<0..2>` | 4×4 m 大块，地图每格取中间一块，3 个变体避免重复感 |
| 外墙 | `wall_<材质>_<x/y>_<n/s>_<plain/window/door>[_cut]` | x = 沿 X 的格边；n = 外墙面朝镜头一侧，s = 朝另一侧；`_cut` 是矮墙 |
| 内墙 | `wall_int_<x/y>_<plain/door>[_cut]` | 两面都是刷漆墙 |
| 物件 | `prop_<名字>[_<0..3>]` | 带朝向的物件 4 个方向（模型偏航 0/90/180/270） |
| 车 | `car_<型号>_<0..3>` | 同上 |
| 屋顶 | `roof_<宽>x<深>_<材质>_<x/y>` | 枢轴在房子最小角，x/y 是屋脊方向 |
| 人物 | `char_<动作>_<方向0..7>_<帧>` | 方向 = 面朝世界偏航 方向×45° |

## 美术管线（`Tools/`）
1. **烘焙** `sprite_bake.py`（在编辑器里跑，`BAKE = ["walls","floors","props","roofs"]`，可用 `BAKE_ONLY` 只烘几张）：在专用关卡 `SpriteBake` 里用平光把 3D 模型按固定比例拍成精灵，同时记录枢轴和包围盒。人物帧用 `char_bake.py`，一帧需要两次调用（摆姿势、拍照），用 shell 循环跑到输出 DONE。
2. **后处理** `sprite_post.ps1`：抠背景、裁边、加 1 像素深色描边（地板不加）、轻度减色。C# 实现在 `SpritePost.cs`。
2b. 烘焙有时第一次拍到空图（模型还没加载完）：后处理会对这种图输出 EMPTY，把这些名字用 `BAKE_ONLY` 再烘一次即可。烘焙时会自动关掉贴图流送（`r.TextureStreaming 0`），保证贴图是全分辨率。
3. **导入** `sprite_import.py`：导入为最近邻、无 mipmap、无损的贴图（`/Game/Sprites/Tex/S_<名字>`），写清单 `Content/Sprites/sprites.txt`。
4. 查看：`sprite_sheet.ps1` 把一批精灵拼成放大的预览图。
5. 材质：`sprite_materials.py` 生成 `M_Sprite`（屏幕投影取样）和 `M_SpritePost`（替换色调映射）。

**加一个新物件**：单个模型加进 `PROPS`；由几件拼成的（比如电视柜上放电视）加进 `PROPS2`（`sprite_bake.py`），写法见现有条目。在 `sprite_bake.py` 的 `PROPS` 里加一行（模型路径），要 4 个朝向就加进 `TURN4`，然后烘焙 → 后处理 → 导入，代码里直接 `AddObjectAt("prop_新名字", ...)`。

## 摆家具（示例 `OWSpriteTown.cpp` 的 `BuildHouse`）
- 每个模型在方向 0 时"正面"朝哪个世界方向要记下来（`Front0`，度数：+X=0，+Y=90，-X=180，-Y=-90）。想让它朝某方向时，方向号 d = round((目标偏航 - Front0)/90) mod 4。
- `Against(名字, Front0, 墙在哪一侧, 墙线坐标, 沿墙位置)`：自动选朝向（背靠墙、面朝屋内），并按清单里的包围盒把物件贴墙放，不会穿墙或悬空。
- 摆放时避开门洞所在的格子；椅子、地毯不挡路。

## 注意
- 编辑器刚启动时贴图还没加载，烘焙前会先"预热"一遍；如果烘出来是一片灰蓝，再跑一次。
- 新关卡记得在世界设置里用 `OWSpriteGameMode`（或你自己的、挂了 `UIsoPixelCameraComponent` 的角色）。
- 打包游戏时需要把 `Content/Sprites/sprites.txt` 加进 "Additional Non-Asset Directories to Package"。

## 商业建筑（示例）
- 南排十字路口两角：西边加油站（雨棚 + 两个加油岛 + 小卖部 + 价格牌 + 停车位），东边便利店（玻璃店面、停车场画线、三排货架、冷柜、收银台、后仓库、垃圾箱）。代码 `BuildGasStation` / `BuildStore`。
- 新墙种类 `shop`（落地玻璃）、`shopdoor`（玻璃门，可通行）；平屋顶 `roof_<宽>x<深>_flat_x`；雨棚 `roof_9x6_canopy_x` 作为没有墙的"房子"，人走到下面自动隐藏。

## 还没做的
- 人物只有一套衣服、没有攻击/受击动作；门是空门洞，不能开关。
- 没有昼夜灯光（`Grade` 只是整体调色），没有多层楼。
- 物件遮挡按包围盒，形状很不规则的物体（比如斜放的长桌）边缘会有轻微误差。

- **碰撞与流畅度（11-30）**：墙按 1 米一段的盒子挡（门洞两边各留 6 cm 门框）；物件 `bBlocksMovement` 时按精灵外框往里缩 6 cm 挡，细东西只挡着地那一截（`CollideSize`：树干 40 cm、路灯杆 24、消防栓 34、邮箱 24、衣帽架/落地灯 30、盆栽 42）。地毯、椅子、草丛、垃圾袋不挡。角色移动加减速 2600（几帧内起步/停下）。切墙渐变全部走半透明替身（真透明，不抖动出棋盘格）。视线遮罩用固定输出贴图 + 复制 pass（M_VisCopy），不再每帧给约 1000 个精灵材质换贴图：每帧视图更新从 2.0 ms 降到 0.19 ms；编辑器里实测 60 FPS 满帧、0 次卡顿（FPS chart，24 秒）。测试用：角色 `DebugWalkTurnRate` 不为 0 时自动绕圈走。
- **别家屋里是黑的（11-30）**：室内遮罩存的是"楼号 + 1"，材质参数 `CurBld` = 玩家所在的楼。只有玩家所在那栋的房间保留"看过"的记忆亮度；别的楼里只显示此刻视线（透过门窗、在视锥里）看到的部分，其余纯黑。屋顶：玩家身边 `RoofClearRadius`（4 米）内的地面被哪栋屋顶挡住就隐藏那栋屋顶（那栋自己脚下的地面不算）。

## 3D 像素风原型（11-30，可自由转视角）
- 关卡 `/Game/Pixel3D/Maps/Pixel_Town`，GameMode `AOWPixelGameMode`。
- 模型库：精灵烘焙脚本加 `MESHLIB = True` 时，不拍照，而是把每个部件合并成 `/Game/Pixel3D/Meshes/SM_<精灵名>`（枢轴 = 精灵锚点；四朝向的家具只存朝向 0，游戏里按 d×90° 旋转）。共 199 个。
- `AOWPixelTown`（继承 `AOWSpriteTown`）：同一套城镇生成数据，地板/墙/家具用实例化模型摆，屋顶单独组件；碰撞仍用地图的盒子。`UpdateView3D`：所在房子和贴近的房子揭顶；房子里时，靠相机一侧 7 米内的本屋墙降成 15% 高的矮墙；任何挡住玩家的墙同样处理。
- `AOWPixelSurvivor`：真 3D 角色（Manny + 牛仔裤/皮夹克材质 + ABP_Unarmed），正交俯视相机；按住 Q/E 或右键/中键拖动自由转，滚轮缩放；WASD 随相机方向。
- 像素感：`r.ScreenPercentage = 100/PixelSize`（默认 3）、关抗锯齿、最近邻放大；`M_PixelEdges` 后处理在低分辨率下描 1 像素外轮廓（深度跳变处压暗）和折角高光。
- 还没做：视锥/别家屋里黑（2D 版的视线遮罩），被切墙的半透明效果，窗户视线。
- **像素贴图（11-30 改）**：不再缩小画面（全分辨率渲染，走路不闪）。像素全部来自 `Art/PixelTex/tiles/*.png`：128 像素 = 1 米的无缝方块，共 27 块（砖、外墙板、木地板、瓷砖、草、沥青、瓦、木、金属、布……），全部用同一套色板（`Art/PixelTex/palette.json` / `palette.gpl`，每种材料 5 级色阶），索引色 PNG，可以直接在 Aseprite 里改。
  - 生成：`Tools/pixelart/build_tiles.py`（`px.py` 是绘图库：环绕画布、色板索引、噪声、抖动）。结构用代码画（砖缝、木板缝、瓷砖缝、瓦片行），本地 AI（`Tools/pixel_tiles_gen.py`，SDXL + pixel-art-xl LoRA，环形填充出无缝图）只当里面的细节来源。手改过的贴图不会被覆盖（`--force` 才覆盖）。`Art/PixelTex/preview.png` 是 3×3 平铺预览。
  - 上模型：`Tools/pixel_materials.ps1`（扫描材质 → `pixel_tints.py` 按表面/名字选方块并算色调保持原平均色 → 导入、建材质、换到 3D 模型上）。只改了 PNG 时用 `-NoBuild`。材质按世界坐标投影（全世界像素一样大），植物保留原模型的镂空，人物用 UV。母材质带版本号（`MASTER_VERSION`），改着色器要加版本号，不能原地重建（角色占用会触发引擎断言崩溃）。
  - 相机：整数缩放（滚轮 1–4），每个贴图像素正好占 Zoom 个屏幕像素，视野宽度按窗口大小自动算。
  - Retro Diffusion：`Tools/rd_tiles.py`（密钥在用户环境变量 `RD_API_KEY`），账户有余额后可以出同名方块到 `Art/PixelTex/tiles_rd/` 对比替换。
- **3D 版视线（11-30）**：沿用精灵版 `UIsoVisionComponent`（可见多边形 + 模糊 + 视锥 + 渐变 + 记忆），但输出写进固定资源 `/Game/Pixel3D/Vision/RT_Vis`、`RT_Seen`、`RT_Int`（室内图：楼号+1)/255），数值写进参数集合 `MPC_PixelVision`；所有像素母材质（世界投影、植物、玻璃，人物除外）直接采样它们。规则同精灵版：视线内全亮，屋外看不见 55%，所在房子看过的房间 35%，其余室内纯黑（透过门窗被视锥照到的除外）。竖直面沿法线往外 20 cm 采样，所以墙外面按屋外、里面按房间。屋顶材质设 `NoVis`=1 不受影响。
  - 屋顶：身边 4 米（`RoofClearRadius`）内的地面被哪栋屋顶挡住就隐藏那栋（不算那栋自己脚下）。挡人墙检测范围 10 米。被隐藏的墙透明度 18%。
  - 坑：参数集合一旦建好不能重建（参数 id 会变，材质里的参数节点就失效、整套材质编译失败变成灰格子）；换材质前先切到空关卡（正在渲染的材质被改父级会触发渲染线程断言崩溃）。母材质改着色器要加 `MASTER_VERSION`。模块已关 unity 编译（旧文件匿名命名空间里有同名函数）。
- **3D 相机操作（11-30）**：按住 Q/E 转视角，滚轮整数缩放。鼠标拖动（右键左右转 + 上下调俯角 -20°~-85°，中键只转）代码保留，默认关（`bMouseDragCamera`），留给以后的设置菜单。
- **防闪烁**：屋顶隐藏条件消失后等 0.6 秒才显示（`RoofHoldTime`），贴近距离 1.5 米隐藏、离开 2.5 米才算不贴近；被挡的墙保持 0.35 秒（`WallHoldTime`）。室内：所在房间所有不背对相机的墙都透明。
- **视角锁定（11-30）**：默认不转视角（`bAllowCameraTurn`=false，转动容易晕），Q/E 和鼠标拖动的代码都保留，留给设置菜单。
- **挡人墙提前透明**：判断"墙挡住玩家"不再只看身体一条线，而是从脚下 + 半径 `RevealRadius`（120 cm）一圈 8 个点、三个高度往相机方向打射线；任何一点被挡，那面整墙就透明。解决了"进门后前面房间的墙要走到墙角才隐藏"。

## 漫游车原型（11-30，Barotrauma 那一半）
- `AOWPixelRover`（Pixel_Town 里，北南向马路上 (5150,1600)）：8×3.6 米，三个舱室（驾驶室 / 生命维持 / 货舱+气闸），1 米面板拼成（引擎方块 + 像素贴图），能开、能在里面走。
- 操作：F 在驾驶座 = 坐下/起身，在车尾门 = 开关气闸；坐下后 W/S 油门、A/D 转向；按住 R 修旁边的破口（2 秒）；B 测试用打一个破口。左上角显示当前位置的空气/辐射和车外辐射。
- 模拟：每舱空气（0–100%）和辐射。车外空气 25%，辐射 = 底噪 2 + 热点（`Hotspots`，默认十字路口 (5150,3500) 半径 11 米，中心 92）。每个破口 / 开着的气闸大幅增加和车外的交换；相邻舱室通过门洞混合；生命维持舱造氧、过滤辐射。在辐射区开车会随机被打出破口。
- 呈现：人在车里时车顶消失、朝相机的车壳和隔墙降成 40 cm 矮墙（剖面）；每舱地面一层半透明颜色（绿→黄→红 = 辐射，越不透明 = 空气越差），上方浮着舱名和读数；破口处有红字标记。
- 碰撞：手动扫一个离地 35 cm 的盒子，只和静态场景（房子、栅栏、停的车）碰，不被人挡。测试用 `DebugThrottle`（不为 0 时覆盖键盘油门）。
- 还没做：地图边界、车辆物理（现在是简单的速度 + 转向）、变异体撞车、电力和线路。

## 地下分层原型（11-30，核心方向：地下世界 + 钻地车）
- 第 0 层 = 地面小镇；`AOWUnderground` 生成第 1、2 层，每层和地面同样大小（读小镇地图尺寸），地面 (x, y) 对应每层同一个 (x, y)。引擎里每层放在 +X 方向 200 米外（不是真的在下面），所以俯视相机永远看不到上一层。
- 地层：1 米石块，可钻。第 1 层泥土/石头 + 废铁矿脉 + 一条塌了一半的旧地铁隧道（混凝土墙，出钢筋）；第 2 层深层岩 + 放射性岩（同位素）+ 水晶 + 地下聚落"Ash Hollow"（混凝土地面、箱子、灯，被照到才显示）。洞穴用噪声生成，每层四周有一圈打不穿的边。
- 黑暗：每块石头/地面单独亮度（材质 `M_PixelRock_v1`，实例自定义数据 0）。光从钻地车透过空洞照 7 格（`LightRadius`），旁边的石壁也亮；去过的地方 28% 亮，没去过纯黑。
- 钻地车 `AOWDrillRig`（地面马路上 (5150,650)）：履带式，F 上下车；W/S 前后（顶着石头就是在钻，越硬越慢、车速降到 1/4），A/D 原地转；C 钻竖井下一层、X 往上一层（第 1 层往上回地面）。两层都留下竖井口标记。挖到的东西进货舱（废铁、同位素、水晶、钢筋，石头 1/4 概率）。左上角显示所在层、深度、货舱、操作。
- 材质：`Tools/pixel_rock.py`（导入 rock/deeprock/ore/radrock/crystal 等方块，建 `MI_PxR_*`）；方块配方在 `build_tiles.py` 末尾 `ROCKS`。
- 还没做：地面上的竖井出入口和地面城镇的对应关系（现在随处可以钻上下）、资源用途、车辆改装、怪、聚落里的人和交易。

## 模块化载具（侧视，当前主线）

- 地图 `/Game/Pixel3D/Maps/Rig_World`，用 `Tools/rig_level.py` 重建（土层材质先跑一次 `Tools/pixel_soil.py`）。
- `OWRig.h/.cpp`：格子载具。没有写死的车型，重量、重心、浮力、动力、推力、抓地都由部件算出来。
  加新部件：`ERigPart` 加一项，`Parts` 表加一行，`AddMesh` 画外观；要出力的在 `Step` 里写它在各介质中的力。
- `OWRigWorld.h/.cpp`：地形线、湖、土层、石头、矿、虫子。土是介质，钻过不留通道。
- 设计存在 `Saved/rig_design.txt`（每行：部件 x y 朝向）。
- 操作：Tab 改装；改装时左键放、右键拆、R 转向、1–4 载入示例。
  驾驶时 A/D、W/S、Q/E 倾斜，左键开火，空格声呐，Backspace 回起点。
- 旧原型（剖面鼹鼠车 `OWMole`/`OWSoil`、分层钻地车、漫游车）代码保留，不再继续。

## 第一人称移动的家（当前主线，11-30 起）

- 地图 `/Game/Pixel3D/Maps/Home_World`，用 `Tools/home_level.py` 重建。
- 设定与公式 `design/gdd/burrowing.md`，数值 `Data/burrow_soil.json`，代码 `OWSoilPhysics.h`，测试 `UE5Game.Burrowing.Formulas`（编辑器控制台 `Automation RunTests UE5Game.Burrowing`）。
- `OWHome.*`：家（房间格子、墙/窗/舱门、外挂、家具、驾驶、声呐桌）和第一人称玩家。车内的人在家的坐标系里走动。
- `OWHomeWorld.*`：土、空洞、石头、矿、地面。窗外的土是贴着车壳、按世界坐标投影的一层，车动它就流过去。
- 设计存在 `Saved/home_design.txt`，删掉就回到默认的家。

### 俯视版（11-30 下午起，当前主线）

`OWHome` / `OWHomeWorld` 改成俯视第三人称，地图仍是 `Home_World`。土按“屋顶”处理：`PlaneZ`（车地板上 45 厘米）以上全部切掉，
车停在一个坑里（`Shell`），四周是水平切面（`Level`），空洞就是切面上的洞。`Tools/xray_materials.py` 生成土和透视材质：
线框/点不做深度测试，按装了透视玻璃的方向（`PaneOn`）开扇区，车和人写 custom depth 防止被盖住。
搭建关着（`bAllowBuild`）；开局自带前窗透视玻璃，正式玩法是要自己做（`OWHome::BeginPlay` 里那行 `XRay.Add(0)`）。

## 土船 Earthship（11-30 下午起，当前主线；像素风、俯视版停用）

- 地图 `/Game/Earth/Maps/Earth_World`。模型全部用 Blender 脚本生成，不用外部素材：
  `Tools/earthship_concept.py`（船 + 概念图）、`earthship_export.py`（拆部件、驾驶舱、烘焙、导出）、`earth_rocks.py`（土块石头根）、
  `earth_ground.py`（翻土/沙地贴图）→ `Art/Earthship/export|ground` → 编辑器里跑 `Tools/earthship_import.py`（导入 + 材质 + 建图）。
- `OWEarthWorld.*`：沙漠、拱起的土（`RT_Heave` 贴图驱动顶点）、土层包络（`M_ES_Shell`，跟着船走，不留通道）、空洞、触须回波。
- `OWEarthship.*`：接入鼹鼠大脑的直接操控，第一人称默认，V 看外面；划土动作在 `Hands()`，土力学仍用 `OWSoilPhysics.h`。
- 改材质时把 `M_ES_*_vN` 的版本号加一（脚本和 C++ 两处），不要原地重建。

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

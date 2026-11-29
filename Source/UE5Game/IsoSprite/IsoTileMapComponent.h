#pragma once

// 等距瓦片地图：网格（1 格 = 1 m）上的三层内容——地板、墙（在格子边上）、物件，外加"建筑"区域。
// 用法：SetFloor / SetWall / AddObject / AddBuilding 填好数据 -> Build() 生成精灵和碰撞 -> 每帧 UpdateCutaway(玩家脚下)。
// 遮挡规则仿 Project Zomboid：在屋里时屋顶隐藏、本屋靠镜头一侧的墙变成矮墙；在屋外时，挡住玩家的近墙变矮。

#include "CoreMinimal.h"
#include "IsoSpriteLayerComponent.h"
#include "IsoTileMapComponent.generated.h"

class UInstancedStaticMeshComponent;
class UIsoVisionComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EIsoWallAxis : uint8
{
	X,  // 从 (x,y) 到 (x+1,y) 的格边
	Y   // 从 (x,y) 到 (x,y+1) 的格边
};

USTRUCT(BlueprintType)
struct FIsoWall
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint Cell = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EIsoWallAxis Axis = EIsoWallAxis::X;
	/** 完整精灵名；同名加 "_cut" 的精灵作为矮墙版本（没有就不切）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Sprite;
	/** 门：碰撞留出通道。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bDoorway = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Building = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FIsoObject
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Sprite;
	/** 格子坐标（米，可带小数）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Position = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bBlocksMovement = false;
	/** 碰撞箱边长（厘米，以摆放点为中心的方块）：树只挡树干、路灯只挡灯杆。0 = 按精灵外框（略缩一点）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float CollideSize = 0.f;
	/** 挂在某栋房子外墙上的东西（招牌等）：这栋房子揭顶切墙时一起隐藏。-1 = 不挂。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AttachBuilding = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FIsoBuilding
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint Min = FIntPoint::ZeroValue;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint Max = FIntPoint::ZeroValue;   // 不含
	/** 屋顶精灵，枢轴在 Min 角。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RoofSprite;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Kind = TEXT("House");
	/** 室内（视线外变黑）；雨棚这类没墙的设 false，按室外处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bIndoor = true;
};

UCLASS(ClassGroup = (IsoSprite), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UIsoTileMapComponent : public UIsoSpriteLayerComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") FIntPoint Size = FIntPoint(64, 64);
	/** 地图外围铺几格默认地面，避免看到黑边。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") int32 Margin = 24;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") FName DefaultFloor = TEXT("grass");
	/** 生成整张地图下面的地面碰撞（车辆内部这类小地图关掉）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") bool bGenerateGround = true;
	/** 游戏里自动创建视线遮罩（只给主世界地图开）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") bool bEnableVision = true;
	/** 地板变体数（floor_<kind>_<0..N-1>）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") int32 FloorVariants = 3;
	/** （旧参数，已不用）切墙现在只切：玩家所在房间靠镜头一侧的墙 + 真正挡住玩家的墙。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float CutRadius = 380.f;
	/** 离房子这么多格以内就揭掉屋顶、切掉挡住玩家的墙（不用等走进门）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float RoofRevealMargin = 1.5f;
	/** 玩家周围这么多米内的地面被哪栋房子的屋顶挡住，那栋的屋顶就隐藏（别家屋顶不挡你身边的东西）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float RoofClearRadius = 4.f;
	/** 视线：屋内格子看得见 = 1，看过但现在看不见 = 这个亮度，从没看过 = 0（全黑）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float RememberedBrightness = 0.35f;
	/** 揭顶、切墙的渐变时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float FadeTime = 0.12f;
	/** 被切的墙留一个半透明"虚影"（像素抖动），0 = 完全消失。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float GhostOpacity = 0.f;
	/** 被隐藏的墙是否留一截矮墙（false = 整面墙彻底消失，像模拟人生 / Zomboid）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") bool bShowCutStub = true;
	/** 以整面墙为单位隐藏：同一栋房子、同一条线上首尾相连的墙段算一面墙，任何一段挡住玩家整面一起消失。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") bool bHideWholeWalls = true;
	/** 被隐藏的墙留一条浅色细轮廓（Zomboid 的"玻璃墙"效果）；false = 彻底隐形。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") bool bCutOutline = false;
	/** 被隐藏的墙变成一面半透明的墙（真透明，不抖动），这是它的不透明度；0 = 彻底隐形。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float CutGlassOpacity = 0.3f;
	/** 判断"墙挡住玩家"时，玩家身体两侧额外放宽的距离（厘米）：越大，玩家周围切开的洞越宽。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoTileMap") float CutWidth = 45.f;

	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void ResetMap(FIntPoint NewSize);
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void SetFloor(int32 X, int32 Y, FName Kind);
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") FName GetFloor(int32 X, int32 Y) const;
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void FillFloor(FIntPoint Min, FIntPoint Max, FName Kind);
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void SetWall(const FIsoWall& Wall);
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void AddObject(const FIsoObject& Object);
	/** 只在精灵存在时放置；返回是否成功。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") bool AddObjectAt(FName Sprite, FVector2D Position, bool bBlocksMovement = false, float CollideSize = 0.f);
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") int32 AddBuilding(const FIsoBuilding& Building);
	/** 挂在房子外墙上的物件（招牌、空调外机），房子切墙时一起隐藏。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") bool AddObjectOnBuilding(FName Sprite, FVector2D Position, int32 Building);
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void SetBuildingRoof(int32 Building, FName RoofSprite) { if (Buildings.IsValidIndex(Building)) Buildings[Building].RoofSprite = RoofSprite; }
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") int32 FindBuildingAt(FVector World) const;
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") bool IsWalkableCell(int32 X, int32 Y) const;

	/** 视角转 90°（像饥荒的 Q/E）：Steps = +1 / -1。精灵是固定角度烘焙的，所以转的是地图数据：墙换方向和外侧、
	 *  物件换到下一个朝向、屋顶换 _x/_y，然后重建；已探索的记忆跟着一起转。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void RotateView(int32 Steps);
	/** 转之前调用：世界坐标 P 在转 Steps 次之后的位置（玩家、其他角色用它跟着转）。 */
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") FVector RotateWorldPoint(FVector P, int32 Steps) const;
	/** 当前视角（0..3，每格 90°）。 */
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") int32 GetViewRotation() const { return ViewRotation; }

	/** 根据数据生成全部精灵和碰撞。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void Build();
	/** 每帧传入玩家脚下的世界坐标。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void UpdateCutaway(FVector PlayerFeet);
	/** 每帧调用：切墙/揭顶的渐变 + 视线遮罩。FacingYaw = 玩家面朝的世界偏航（度）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoTileMap") void UpdateView(FVector PlayerFeet, float FacingYaw, float DeltaTime);
	/** 挡视线的墙段（厘米，x0 y0 x1 y1），同一条线上连续的墙已合并。 */
	void GetSightSegments(TArray<FVector4>& Out) const;
	UFUNCTION(BlueprintPure, Category = "IsoTileMap") UIsoVisionComponent* GetVision() const { return Vision; }

	const TArray<FIsoBuilding>& GetBuildings() const { return Buildings; }
	const TArray<FIsoObject>& GetObjects() const { return Objects; }
	const TMap<uint64, FIsoWall>& GetWalls() const { return Walls; }
	/** Build 之后：第 Index 个物件的精灵句柄（拾取后隐藏用）。 */
	FIsoSpriteHandle GetObjectHandle(int32 Index) const { return ObjectHandles.IsValidIndex(Index) ? ObjectHandles[Index] : FIsoSpriteHandle(); }
	virtual void SetLayerOffset(FVector Offset) override;

private:
	struct FBuiltWall { FIsoSpriteHandle Full, Cut; FVector Mid; FBox Box; int32 Building; int32 CellA = INDEX_NONE, CellB = INDEX_NONE; float FullOpacity = 1.f, CutOpacity = 0.f; int32 Run = INDEX_NONE; bool bOutline = false; FIsoSpriteHandle Glass; float GlassOpacity = 0.f; float GhostShown = 1.f; };
	double ViewTime = 0.0, VisTime = 0.0; int32 ViewFrames = 0;
	/** Groups wall pieces into whole walls (same building, axis and grid line, touching end to end). */
	void BuildWallRuns();
	int32 NumWallRuns = 0;
	/** Splits building cells into rooms: cells connected without crossing any wall edge (doorways included). */
	void BuildRooms();
	struct FAttached { FIsoSpriteHandle Handle; int32 Building; float Opacity = 1.f; };

	int32 CellIndex(int32 X, int32 Y) const { return (X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y) ? Y * Size.X + X : INDEX_NONE; }
	struct FBuiltRoof { FIsoSpriteHandle Roof; float Opacity = 1.f; };

	void Collider(const FVector& Center, const FVector& SizeCm);
	static uint64 EdgeKey(const FIsoWall& W) { return (uint64(uint32(W.Cell.X)) << 33) | (uint64(uint32(W.Cell.Y)) << 1) | uint64(W.Axis == EIsoWallAxis::Y); }

	void RotateDataOnce();   // +90° (X toward Y) about the map, Size swaps
	FName RotatedSprite(FName Sprite) const;
	int32 ViewRotation = 0;
	bool bKeepPoolsOnBuild = false;
	TArray<FName> Floors;
	TMap<uint64, FIsoWall> Walls;
	TArray<FIsoObject> Objects;
	TArray<FIsoBuilding> Buildings;
	TSet<int32> BlockedCells;

	TArray<FBuiltWall> BuiltWalls;
	TArray<FBuiltRoof> BuiltRoofs;
	TArray<int32> CellBuilding;          // building index per cell, -1 outside
	TArray<int32> CellRoom;              // room index per cell, -1 outside
	TArray<FAttached> AttachedSprites;
	TArray<FIsoSpriteHandle> ObjectHandles;   // signs etc. hidden with their building's walls
	TSet<uint64> SightBlockers;          // wall edges that block sight
	float LastFacingYaw = 0.f;
	UPROPERTY(Transient) TObjectPtr<UIsoVisionComponent> Vision;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Colliders;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Ground;
};

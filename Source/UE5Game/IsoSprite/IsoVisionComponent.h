#pragma once

// 视线遮罩（仿 Project Zomboid B42 的做法）：
//   1. 每次玩家移动，按挡视线的墙段算出玩家真实能看到的区域（可见多边形），画进一张俯视遮罩贴图（Raw）。
//   2. GPU 上做一遍模糊 + 视野锥（身后变暗、边缘柔和）+ 时间渐变（和上一帧插值），得到平滑的可见度（Vis）。
//   3. 另一张贴图累计"看到过的地方"（Seen），用来做"记忆"：看过的房间变暗但不全黑。
//   4. 精灵材质按像素的世界坐标去采这几张图：屋外看不见 = 稍暗，屋内看不见 = 看过则暗、没看过全黑。
// 所有贴图覆盖整张地图，1 米 = PixelsPerMeter 像素。

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IsoVisionComponent.generated.h"

class UIsoTileMapComponent;
class UTextureRenderTarget2D;
class UTexture2D;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;

UCLASS(ClassGroup = (IsoSprite), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UIsoVisionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 遮罩分辨率（像素/米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") int32 PixelsPerMeter = 8;
	/** 视线最远距离（米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float ViewRange = 30.f;
	/** 视野锥：正前方 ±InnerAngle 度全亮，到 ±OuterAngle 度渐暗到看不见。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float InnerAngle = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float OuterAngle = 110.f;
	/** 身边这么多米内不管朝向都看得见（"听得到"的范围）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float NearRadius = 1.5f;
	/** 渐变速度：每秒向目标靠近的比例系数（越大越快）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float FadeSpeed = 7.f;
	/** 模糊半径（遮罩像素）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float BlurRadius = 1.5f;
	/** 屋外看不见的地方的亮度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float OutdoorHidden = 0.55f;
	/** 屋内看过但现在看不见的亮度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float IndoorRemembered = 0.35f;
	/** 屋内从没看过的地方的亮度（0 = 全黑，和 Zomboid 一样：没探索过的房间是纯黑，墙照常显示）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoVision") float IndoorUnseen = 0.f;

	/** 3D 版用：可见度 / 看过 / 室内三张图写进这几张固定的渲染目标资源，材质直接引用它们；标量写进参数集合。
	 *  不设时（精灵版）照旧用临时贴图 + 精灵层共享参数。 */
	UPROPERTY(EditAnywhere, Category = "IsoVision") TObjectPtr<UTextureRenderTarget2D> TargetVis;
	UPROPERTY(EditAnywhere, Category = "IsoVision") TObjectPtr<UTextureRenderTarget2D> TargetSeen;
	UPROPERTY(EditAnywhere, Category = "IsoVision") TObjectPtr<UTextureRenderTarget2D> TargetInterior;
	UPROPERTY(EditAnywhere, Category = "IsoVision") TObjectPtr<UMaterialParameterCollection> ParamCollection;
	/** 地图转视角前调用：下一次 Init 把已探索的记忆（和当前可见度）按 K 个 90° 转过去，不会清空。 */
	void PrepareRotate(int32 K);
	/** 地图 Build 之后调用：建贴图、室内遮罩、材质参数。 */
	void Init(UIsoTileMapComponent* InMap);
	/** 每帧：玩家脚下位置、面朝的世界偏航（度）、帧时间。 */
	void UpdateView(const FVector& Feet, float FacingYaw, float DeltaTime);
	/** 游戏逻辑用：从 From 到 To（世界坐标）有没有视线（只看墙）。 */
	UFUNCTION(BlueprintPure, Category = "IsoVision") bool HasLineOfSight(FVector From, FVector To) const;

private:
	void BuildSegments();
	void ComputePolygon(const FVector2D& P, TArray<FVector2D>& Out) const;
	void DrawRaw(const FVector2D& P);
	FVector2D ToTex(const FVector2D& WorldCm) const;
	void SetParam(FName Name, float Value);

	TWeakObjectPtr<UIsoTileMapComponent> Map;
	FVector2D OriginCm = FVector2D::ZeroVector, ExtentCm = FVector2D(100.f);
	FIntPoint TexSize = FIntPoint(64);
	TArray<FVector4> Segments;            // sight-blocking wall segments in cm (x0, y0, x1, y1), merged
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Raw;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Vis[2];
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Seen[2];
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Interior;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BlendMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SeenMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CopyVisMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CopySeenMID;
	int32 Cur = 0;
	int32 CurBuildingId = -1;
	int32 PendingRotate = 0;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> OldVis;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> OldSeen;
	FVector2D LastP = FVector2D(1e9);
	float SmoothYaw = 0.f;
	bool bReady = false;
};

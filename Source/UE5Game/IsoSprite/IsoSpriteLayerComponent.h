#pragma once

// 精灵批量渲染层：每种精灵一个实例化组件，精灵画在看不见的代理盒上（材质按屏幕投影取样），
// 所以画面是像素级精确的 2D，而遮挡用的是真实的逐像素深度（人走到墙后、车后会被正确挡住）。

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "IsoSpriteLayerComponent.generated.h"

class UInstancedStaticMeshComponent;
class UTexture;

/** 一个已放置精灵的句柄。 */
USTRUCT(BlueprintType)
struct FIsoSpriteHandle
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 Pool = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly) int32 Instance = INDEX_NONE;
	FTransform Proxy;
	bool IsValid() const { return Pool != INDEX_NONE && Instance != INDEX_NONE; }
};

UCLASS(ClassGroup = (IsoSprite), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UIsoSpriteLayerComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	/** 把精灵的枢轴放在世界点 Anchor，代理盒用烘焙时记录的包围盒。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") FIsoSpriteHandle AddSprite(FName Sprite, FVector Anchor);
	/** 自定义代理盒：精灵按 UVAnchor 对齐，只在 [ProxyMin, ProxyMax] 盒内显示（地板格子取大图的一块就靠这个）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") FIsoSpriteHandle AddSpriteWithProxy(FName Sprite, FVector UVAnchor, FVector ProxyMin, FVector ProxyMax, bool bTranslucent = false);
	/** 半透明版本：不透明度是真正的透明度（不抖动），用于切掉的墙等。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") FIsoSpriteHandle AddTranslucentSprite(FName Sprite, FVector Anchor);
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteVisible(const FIsoSpriteHandle& Handle, bool bShow);
	/** 亮度乘数：1 = 原样，0 = 全黑。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteBrightness(const FIsoSpriteHandle& Handle, float Brightness);
	/** 是否受视线遮罩影响（屋顶、天空物件设 false）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteUsesVision(const FIsoSpriteHandle& Handle, bool bUses);
	/** 整块取样：这个精灵的视线亮度只看 A、B 两个世界点（取亮的那个），不再逐像素——墙、家具按"一块"亮或暗。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteVisionPoints(const FIsoSpriteHandle& Handle, FVector2D A, FVector2D B);
	/** 不透明度 0..1，用像素抖动溶解（切墙、揭顶的渐变）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteOpacity(const FIsoSpriteHandle& Handle, float Opacity);
	/** 轮廓模式 0..1：精灵的边缘像素不受不透明度影响、提亮成浅色细线（切掉的墙留一个"玻璃"轮廓，像 Zomboid）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetSpriteOutline(const FIsoSpriteHandle& Handle, float Strength);
	/** 整层平移（车辆这类会动的地图）：所有精灵和代理盒一起移动，按像素对齐。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") virtual void SetLayerOffset(FVector Offset);
	UFUNCTION(BlueprintPure, Category = "IsoSprite") FVector GetLayerOffset() const { return LayerOffset; }
	/** 所有精灵材质共用的参数（视线遮罩贴图等）；之后新建的精灵也会带上。 */
	void SetSharedTexture(FName Param, UTexture* Texture);
	void SetSharedScalar(FName Param, float Value);
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void ClearSprites();
	/** 只清空实例、保留每种精灵的实例池和材质（重新摆放整张图时快得多）。 */
	void ClearInstancesKeepPools();
	/** 批量修改可见性后调用一次，刷新渲染。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void FlushChanges();
	int32 NumSprites() const;

private:
	int32 PoolFor(FName Sprite, bool bTranslucent = false);
	void SetCustom(const FIsoSpriteHandle& Handle, int32 Index, float Value);

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;
	TMap<FName, int32> PoolBySprite, PoolBySpriteTrans;
	TSet<int32> Dirty;
	FVector LayerOffset = FVector::ZeroVector;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UTexture>> SharedTextures;
	TMap<FName, float> SharedScalars;
};

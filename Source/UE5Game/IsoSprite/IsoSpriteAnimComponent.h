#pragma once

// 8 方向精灵动画：精灵命名 <前缀>_<动作>_<方向0-7>_<帧>（如 char_walk_3_5）。
// 组件本身是一个代理盒，画在盒子上的精灵参与逐像素遮挡。挂在角色上，每帧根据速度自动切换 idle/walk/run 和朝向。

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "IsoSpriteAnimComponent.generated.h"

class UMaterialInstanceDynamic;

USTRUCT(BlueprintType)
struct FIsoAnimClip
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Action = TEXT("idle");
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Frames = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Fps = 4.f;
	/** 速度达到这个值（cm/s）以上才用这个动作；按从大到小挑选。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float MinSpeed = 0.f;
	/** 动作的参考速度，用来按实际速度调节播放速度（0 = 不调节）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ReferenceSpeed = 0.f;
};

UCLASS(ClassGroup = (IsoSprite), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UIsoSpriteAnimComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UIsoSpriteAnimComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** 整体染色（受击闪红等）。 */
	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetTint(FLinearColor Tint);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") FName Prefix = TEXT("char");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") TArray<FIsoAnimClip> Clips;
	/** 脚底相对组件拥有者原点的偏移（角色胶囊中心通常在脚上方 90 cm）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") FVector FeetOffset = FVector(0, 0, -90.f);
	/** 不为空时强制播放这个动作（攻击、受击等一次性动作由游戏代码设置）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") FName ForcedAction;
	UPROPERTY(BlueprintReadWrite, Category = "IsoSprite") int32 Facing = 1;

private:
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MID;
	float AnimTime = 0.f;
	FName LastFrame;
	FName LastAction;
};

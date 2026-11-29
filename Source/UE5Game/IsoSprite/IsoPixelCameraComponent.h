#pragma once

// 像素相机：固定 2:1 等距正交视角，按 1/Zoom 分辨率渲染再最近邻放大，1 个精灵像素 = Zoom×Zoom 个屏幕像素。
// 相机位置吸附到像素格，画面不抖；后处理替换色调映射，精灵颜色原样显示。Grade 参数可做昼夜/天气调色。

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "IsoPixelCameraComponent.generated.h"

class UMaterialInstanceDynamic;

UCLASS(ClassGroup = (IsoSprite), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UIsoPixelCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	UIsoPixelCameraComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 屏幕像素 / 精灵像素，1–4。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") int32 Zoom = 1;
	/** 跟随点相对拥有者的偏移（默认跟随脚下）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") FVector FollowOffset = FVector(0, 0, -90.f);
	/** 整体调色（乘法）：白天 (1,1,1)，夜晚偏暗蓝。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IsoSprite") FLinearColor Grade = FLinearColor::White;

	UFUNCTION(BlueprintCallable, Category = "IsoSprite") void SetZoom(int32 NewZoom);

private:
	void ApplyZoom();
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PostMID;
	int32 AppliedZoom = 0;
	FIntPoint AppliedViewport = FIntPoint::ZeroValue;
	FLinearColor AppliedGrade = FLinearColor(-1, -1, -1, -1);
};

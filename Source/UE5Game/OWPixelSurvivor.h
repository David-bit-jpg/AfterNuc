#pragma once

// Player for the 3D pixel-look prototype: a real 3D character, a top-down orthographic camera that turns freely
// (hold Q / E, or drag with the right or middle mouse button), and a low-resolution render scaled up with hard
// pixels so the 3D scene reads as pixel art.

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "OWPixelSurvivor.generated.h"

class USpringArmComponent;
class UCameraComponent;
class AOWPixelTown;

UCLASS()
class UE5GAME_API AOWPixelSurvivor : public ACharacter
{
	GENERATED_BODY()

public:
	AOWPixelSurvivor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pixel3D") TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pixel3D") TObjectPtr<UCameraComponent> Camera;
	/** 相机俯角（度，负数向下看）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float CameraPitch = -40.f;
	/** 当前相机水平朝向（度），Q/E 或鼠标拖动改变。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float CameraYaw = 45.f;
	/** 按住 Q/E 时每秒转多少度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float TurnRate = 110.f;
	/** 正交相机看到的宽度（厘米）；由整数缩放自动算出（每个贴图像素正好占 Zoom 个屏幕像素，像素永远清晰、等大）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pixel3D") float ViewWidth = 1400.f;
	/** 整数缩放：一个贴图像素占几个屏幕像素（滚轮 1..4）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") int32 Zoom = 1;
	/** 贴图密度（像素/米），和 Art/PixelTex 的贴图一致。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float TexelsPerMeter = 128.f;
	/** 渲染分辨率缩小倍数（1 = 全分辨率；像素感来自像素贴图，不靠缩小画面，否则走路会闪）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") int32 PixelSize = 1;
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float WalkSpeed = 220.f;
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float RunSpeed = 470.f;
	/** 测试用：不为 0 时相机自己转（度/秒）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Pixel3D") float DebugSpin = 0.f;

private:
	void ApplyPixelSettings();
	TWeakObjectPtr<AOWPixelTown> Town;
	float SmoothYaw = 45.f;
	int32 AppliedPixelSize = -1;
};

UCLASS()
class UE5GAME_API AOWPixelGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWPixelGameMode();
};

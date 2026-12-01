#pragma once

// Player for the 3D pixel-look prototype: a real 3D character, a top-down orthographic camera that turns freely
// (hold Q / E; mouse drag optional, off by default) with pixel-perfect integer zoom (mouse wheel). The pixel look
// comes from the pixel tiles on every surface, rendered at full resolution.

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "OWPixelSurvivor.generated.h"

class USpringArmComponent;
class UCameraComponent;
class AOWPixelTown;
class AOWPixelRover;
class AOWDrillRig;
class AOWMole;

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
	/** 俯角范围（右键上下拖动调整）：MinPitch 最贴近地面，MaxPitch 最接近正俯视。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float MinPitch = -20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float MaxPitch = -85.f;
	/** 鼠标拖动调相机（右键：左右转 + 上下调高度；中键：只转）。默认关，转视角用 Q/E；留给以后的设置菜单。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") bool bMouseDragCamera = false;
	/** 允许 Q/E 转视角。默认关：视角锁定在 CameraYaw（转动容易头晕），留给以后的设置菜单。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") bool bAllowCameraTurn = false;
	/** 右键拖动灵敏度（度 / 鼠标单位）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pixel3D") float DragSensitivity = 0.4f;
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
	TWeakObjectPtr<AOWPixelRover> Rover;
	TWeakObjectPtr<AOWDrillRig> Rig;
	TWeakObjectPtr<AOWMole> Mole;
	float SideBlend = 0.f, MoleWidth = 2400.f;   // 0 = top-down, 1 = the side view in soil
	bool bFUsed = false;
	bool DrillInput(APlayerController* PC, bool& bDriving);   // returns true if it used F this frame
	void RoverInput(APlayerController* PC, float DeltaSeconds, bool& bDriving);
	float SmoothYaw = 45.f;
	float SmoothPitch = -40.f;
	int32 AppliedPixelSize = -1;
};

UCLASS()
class UE5GAME_API AOWPixelGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWPixelGameMode();
};

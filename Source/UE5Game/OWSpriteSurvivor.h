#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "OWSpriteSurvivor.generated.h"

class UIsoPixelCameraComponent;
class UIsoSpriteAnimComponent;
class AOWSpriteTown;

/** Example player on the isometric sprite library: 8-direction sprite animation, pixel camera, screen-relative WASD. */
UCLASS()
class UE5GAME_API AOWSpriteSurvivor : public ACharacter
{
	GENERATED_BODY()

public:
	AOWSpriteSurvivor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Survivor") TObjectPtr<UIsoPixelCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Survivor") TObjectPtr<UIsoSpriteAnimComponent> Sprite;
	UPROPERTY(EditAnywhere, Category = "Survivor") float WalkSpeed = 220.f;
	UPROPERTY(EditAnywhere, Category = "Survivor") float RunSpeed = 470.f;
	/** 为 true 时不读 WASD（开车、菜单打开时）。 */
	UPROPERTY(BlueprintReadWrite, Category = "Survivor") bool bMoveLocked = false;
	/** 测试用：不为 0 时自动绕圈走（每秒转这么多度），用来测碰撞和帧时间。 */
	UPROPERTY(BlueprintReadWrite, Category = "Survivor") float DebugWalkTurnRate = 0.f;
	/** 转视角（Q = +1，E = -1，每次 90°）。 */
	UFUNCTION(BlueprintCallable, Category = "Survivor") void RotateView(int32 Steps);
	/** 按 Q/E 时：先极短地黑一下屏（盖住重建地图的那一下），再转，再亮回来。 */
	void RequestRotate(int32 Steps);
	UPROPERTY(EditAnywhere, Category = "Survivor") float RotateFadeOut = 0.07f;
	UPROPERTY(EditAnywhere, Category = "Survivor") float RotateFadeIn = 0.14f;

protected:
	TWeakObjectPtr<AOWSpriteTown> Town;
	int32 PendingRotate = 0;
	float Fade = 0.f;            // 0 = clear, 1 = black (drives the camera Grade)
	bool bFadingOut = false;
	FLinearColor BaseGrade = FLinearColor::White;
};

UCLASS()
class UE5GAME_API AOWSpriteGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWSpriteGameMode();
};

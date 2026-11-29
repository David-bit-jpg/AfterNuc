#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "OWSurvivor.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UAnimSequence;
class UMaterialParameterCollection;
class AOWTown;

/**
 * Player survivor for the 2.5D town: fixed isometric orthographic camera (Zomboid-like), WASD relative to the
 * screen, Shift to run, mouse wheel zoom. Every frame it feeds the cutaway material (MPC_Cutaway) with the
 * player position, camera direction and the footprint of the building the player is inside.
 */
UCLASS()
class UE5GAME_API AOWSurvivor : public ACharacter
{
	GENERATED_BODY()

public:
	AOWSurvivor();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Survivor") TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Survivor") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survivor") float WalkSpeed = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survivor") float RunSpeed = 520.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survivor") float OrthoWidth = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survivor") float CutRadius = 420.f;

private:
	void UpdateCutaway();
	void UpdateAnim(float Speed);

	UPROPERTY() TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY() TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY() TObjectPtr<UAnimSequence> RunAnim;
	UPROPERTY() TObjectPtr<UAnimSequence> CurrentAnim;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> Cutaway;
	TWeakObjectPtr<AOWTown> Town;
	float TargetOrtho = 2600.f;
};

UCLASS()
class UE5GAME_API AOWTownGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWTownGameMode();
};

UCLASS()
class UE5GAME_API AOWTownController : public APlayerController
{
	GENERATED_BODY()
public:
	AOWTownController();
	virtual void BeginPlay() override;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TDCameraPawn.generated.h"

class USpringArmComponent;
class UCameraComponent;

/** Angled top-down camera rig. Movement is driven by ATDPlayerController. */
UCLASS()
class UE5GAME_API ATDCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	ATDCameraPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TD") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TD") TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TD") TObjectPtr<UCameraComponent> Camera;
};

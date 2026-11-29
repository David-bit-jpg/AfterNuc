#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDEffect.generated.h"

class UStaticMeshComponent;

/** Cheap stylised burst: a glowing core that pops and fades, plus debris chunks under gravity. */
UCLASS()
class UE5GAME_API ATDEffect : public AActor
{
	GENERATED_BODY()

public:
	ATDEffect();
	virtual void Tick(float DeltaSeconds) override;

	static ATDEffect* Spawn(UWorld* World, const FVector& Location, const FLinearColor& Color, float Size, float Duration, int32 Debris, float Glow);

private:
	struct FChunk { TObjectPtr<UStaticMeshComponent> Comp; FVector Vel; FRotator Spin; float Scale; };
	struct FPuff { TObjectPtr<UStaticMeshComponent> Comp; FVector Offset; float Scale; float Delay; };

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
	TArray<FChunk> Chunks;
	TArray<FPuff> Puffs; // big blasts: a cluster of fire/smoke puffs instead of one solid dome
	FLinearColor Color;
	float Size = 1.f;
	float Duration = 0.5f;
	float Glow = 0.f;
	float Age = 0.f;
};

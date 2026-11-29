#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDTypes.h"
#include "TDProjectile.generated.h"

class ATDEnemy;

UCLASS()
class UE5GAME_API ATDProjectile : public AActor
{
	GENERATED_BODY()

public:
	ATDProjectile();
	virtual void Tick(float DeltaSeconds) override;

	void Init(ETDTowerType InType, ATDEnemy* InTarget, const FTDTowerLevelStats& InStats, int32 InLevel);

private:
	void Impact(const FVector& Where);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	TWeakObjectPtr<ATDEnemy> Target;
	ETDTowerType Type = ETDTowerType::Archer;
	FTDTowerLevelStats Stats;
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	float FlightTime = 0.5f;
	float Arc = 100.f;
	float Age = 0.f;
	float TrailTimer = 0.f;
	int32 Level = 1;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDTypes.h"
#include "TDTower.generated.h"

class ATDBuildSlot;
class ATDEnemy;
class UStaticMeshComponent;

UCLASS()
class UE5GAME_API ATDTower : public AActor
{
	GENERATED_BODY()

public:
	ATDTower();
	virtual void Tick(float DeltaSeconds) override;

	void Init(ETDTowerType InType, ATDBuildSlot* InSlot, int32 PaidCost);
	void Upgrade(int32 PaidCost);
	void ShowRange(bool bShow);

	UFUNCTION(BlueprintPure, Category = "TD") ETDTowerType GetTowerType() const { return Type; }
	UFUNCTION(BlueprintPure, Category = "TD") int32 GetTowerLevel() const { return Level; }
	UFUNCTION(BlueprintPure, Category = "TD") int32 GetInvested() const { return Invested; }
	UFUNCTION(BlueprintPure, Category = "TD") bool CanUpgrade() const { return Level < TD::MaxTowerLevel; }
	FTDTowerLevelStats GetStats() const;
	ATDBuildSlot* GetSlot() const { return Slot; }

private:
	void RebuildVisual();
	void BuildArcher();
	void BuildCannon();
	void BuildMage();
	bool BuildFromKit(); // Kenney tower-kit pieces; false if the art is not imported
	void Fire(ATDEnemy* Target, const FTDTowerLevelStats& S);
	ATDEnemy* FindTarget(float Range) const;
	void UpdateRangeRing(float Range);

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> Body;     // scaled for the build pop-in
	UPROPERTY() TObjectPtr<USceneComponent> Turret;   // yaws toward target
	UPROPERTY() TObjectPtr<USceneComponent> Barrel;   // recoil / pitch
	UPROPERTY() TObjectPtr<USceneComponent> Muzzle;
	UPROPERTY() TObjectPtr<USceneComponent> OrbPivot; // spins the small crystals (kit mage)
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Crystal;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Orbs;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Flags;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RangeDots;
	UPROPERTY() TObjectPtr<ATDBuildSlot> Slot;

	TWeakObjectPtr<ATDEnemy> Target;
	ETDTowerType Type = ETDTowerType::Archer;
	int32 Level = 1;
	int32 Invested = 0;
	float Cooldown = 0.f;
	float BuildAnim = 0.f;
	float Recoil = 0.f;
	float Time = 0.f;
	float RetargetTimer = 0.f;
	float RingRange = 0.f;
	bool bShowRange = false;
	bool bKitVisual = false;
	float TurretBaseZ = 0.f;
	FVector BarrelRest = FVector::ZeroVector;
	float RecoilDistance = 14.f;
};

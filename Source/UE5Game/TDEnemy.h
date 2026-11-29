#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDTypes.h"
#include "TDEnemy.generated.h"

class ATDPath;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimSequence;
class UMaterialInstanceDynamic;

UCLASS()
class UE5GAME_API ATDEnemy : public AActor
{
	GENERATED_BODY()

public:
	ATDEnemy();
	virtual void Tick(float DeltaSeconds) override;

	void Init(ETDEnemyKind InKind, ATDPath* InPath, float HealthScale, float InLateral);

	UFUNCTION(BlueprintCallable, Category = "TD") void ApplyDamage(float Amount, bool bMagic, float ArmorPierce = 0.f, float Slow = 0.f, float SlowDuration = 0.f);
	UFUNCTION(BlueprintPure, Category = "TD") bool IsSlowed() const { return SlowTime > 0.f; }
	UFUNCTION(BlueprintPure, Category = "TD") bool IsAlive() const { return !bDead && !bLeaked; }
	UFUNCTION(BlueprintPure, Category = "TD") float GetDistance() const { return Distance; }
	UFUNCTION(BlueprintPure, Category = "TD") float GetHealth() const { return Health; }
	UFUNCTION(BlueprintPure, Category = "TD") ETDEnemyKind GetKind() const { return Kind; }
	UFUNCTION(BlueprintPure, Category = "TD") bool IsFlying() const { return Def.bFlying; }

	FVector GetAimLocation() const;
	FVector PredictLocation(float Seconds) const;

private:
	void BuildBody();
	void BuildHumanoid(const FLinearColor& Skin, const FLinearColor& Cloth, bool bShield, bool bHelmet, bool bClub);
	void BuildWolf();
	bool BuildSkeleton(); // KayKit skeleton with real animations; false if the art is not imported
	bool BuildMonster();  // Quaternius monster (own skeleton, clips embedded); false if missing
	void SetSkeletonFx(const FLinearColor& Emissive, const FLinearColor& Tint);
	void UpdateHealthBar();

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<USceneComponent> Body;      // bobbing / death tilt
	UPROPERTY() TObjectPtr<USceneComponent> BarRoot;   // faces camera
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BarFill;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BarBack;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FlashParts;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> LegPivots;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> ArmPivots;
	TArray<FLinearColor> FlashBaseColors;
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Skel;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SkelMIDs; // body slots that flash / tint
	UPROPERTY() TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY() TObjectPtr<UAnimSequence> DeathAnim;
	float AnimBaseSpeed = 150.f; // walk speed at which the clip plays at 1x
	float AppliedPlayRate = -1.f;

	UPROPERTY() TObjectPtr<ATDPath> Path;

	ETDEnemyKind Kind = ETDEnemyKind::Goblin;
	TD::FEnemyDef Def;
	float Health = 1.f;
	float MaxHealth = 1.f;
	float Distance = 0.f;
	float Lateral = 0.f;
	float AnimTime = 0.f;
	float FlashTime = 0.f;
	float DeathTime = 0.f;
	float SlowTime = 0.f;
	float SlowAmount = 0.f;
	float HeadHeight = 120.f;
	bool bDead = false;
	bool bLeaked = false;
	bool bTinted = false;
	bool bTintDirty = false;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TDTypes.h"
#include "TDGameMode.generated.h"

class ATDPath;
class ATDEnemy;
class ATDTower;
class ATDBuildSlot;

struct FTDPopup
{
	FVector World;
	FText Text;
	FLinearColor Color;
	float Age = 0.f;
};

UCLASS()
class UE5GAME_API ATDGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATDGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// ---- Tuning ------------------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") int32 StartGold = 250;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") int32 StartLives = 20;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") float TimeBetweenWaves = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") float HealthGrowthPerWave = 0.1f;
	/** After these waves (1-based) the player picks a royal decree. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") TArray<int32> DecreeAfterWaves = { 2, 5, 8 };
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") TArray<FTDWave> Waves;

	// ---- Player actions ----------------------------------------------------------------------
	UFUNCTION(BlueprintCallable, Category = "TD") bool TryBuild(ATDBuildSlot* Slot, ETDTowerType Type);
	UFUNCTION(BlueprintCallable, Category = "TD") bool TryUpgrade(ATDTower* Tower);
	UFUNCTION(BlueprintCallable, Category = "TD") void Sell(ATDTower* Tower);
	UFUNCTION(BlueprintCallable, Category = "TD") void CallNextWave();
	UFUNCTION(BlueprintCallable, Category = "TD") void ChooseDecree(int32 Index);
	/** Renders the player's camera view to Saved/Captures/<FileName>.png (no UI). For debugging. */
	UFUNCTION(BlueprintCallable, Category = "TD") FString DebugCapture(const FString& FileName, int32 Width = 1600, int32 Height = 900);

	// ---- Queries -----------------------------------------------------------------------------
	int32 GetBuildCost(ETDTowerType Type) const;
	int32 GetUpgradeCost(const ATDTower* Tower) const;
	int32 GetSellValue(const ATDTower* Tower) const;
	FTDTowerLevelStats GetEffectiveStats(ETDTowerType Type, int32 Level) const;
	int32 GetTraitCount(ETDTrait Trait) const;
	int32 GetTraitTier(ETDTrait Trait) const; // 0 = inactive
	const TArray<ATDEnemy*>& GetLivingEnemies() const { return LivingCache; }
	const TArray<ETDDecree>& GetDecreeChoices() const { return DecreeChoices; }
	const TArray<ETDDecree>& GetOwnedDecrees() const { return OwnedDecrees; }
	TArray<FTDPopup>& GetPopups() { return Popups; }

	UFUNCTION(BlueprintPure, Category = "TD") int32 GetGold() const { return Gold; }
	UFUNCTION(BlueprintPure, Category = "TD") int32 GetLives() const { return Lives; }
	UFUNCTION(BlueprintPure, Category = "TD") int32 GetWaveNumber() const { return CurrentWave + 1; }
	UFUNCTION(BlueprintPure, Category = "TD") int32 GetWaveCount() const { return Waves.Num(); }
	UFUNCTION(BlueprintPure, Category = "TD") ETDPhase GetPhase() const { return Phase; }
	UFUNCTION(BlueprintPure, Category = "TD") float GetCountdown() const { return Countdown; }
	UFUNCTION(BlueprintPure, Category = "TD") bool IsChoosingDecree() const { return DecreeChoices.Num() > 0; }
	UFUNCTION(BlueprintPure, Category = "TD") bool HasStarted() const { return CurrentWave >= 0; }

	// ---- Events from actors ------------------------------------------------------------------
	void OnEnemyKilled(ATDEnemy* Enemy, int32 BaseGold);
	void OnEnemyLeaked(ATDEnemy* Enemy, int32 LivesCost);
	void AddPopup(const FVector& World, const FText& Text, const FLinearColor& Color);

private:
	struct FPendingSpawn { ETDEnemyKind Kind; float Time; };

	void StartWave(int32 Index);
	void SpawnEnemy(ETDEnemyKind Kind);
	void FinishWave();
	void RollDecrees();
	bool HasDecree(ETDDecree D) const { return OwnedDecrees.Contains(D); }
	float CostMultiplier() const { return HasDecree(ETDDecree::MasonGuild) ? 0.85f : 1.f; }
	void BuildDefaultWaves();

	UPROPERTY() TObjectPtr<ATDPath> Path;
	UPROPERTY() TArray<TObjectPtr<ATDEnemy>> Enemies;
	UPROPERTY() TArray<TObjectPtr<ATDTower>> Towers;
	TArray<ATDEnemy*> LivingCache;
	TArray<FPendingSpawn> Pending;
	TArray<ETDDecree> DecreeChoices;
	TArray<ETDDecree> OwnedDecrees;
	TArray<FTDPopup> Popups;

	int32 Gold = 0;
	int32 Lives = 0;
	int32 CurrentWave = -1;
	float WaveClock = 0.f;
	float Countdown = 0.f;
	ETDPhase Phase = ETDPhase::Building;
};

#pragma once

// 辐射场：全图有一个底噪（室外），再叠加若干辐射源（弹坑、泄漏油罐、废料桶），强度随距离平方衰减。
// 地堡这类密封掩体登记为 Shelter，里面辐射为 0。车厢的辐射由车自己算（看破口和污染度）。

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WLRadiation.generated.h"

UCLASS()
class UE5GAME_API UWLRadiationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 室外底噪（rad/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Radiation") float Ambient = 0.25f;

	UFUNCTION(BlueprintCallable, Category = "Radiation") void AddSource(FVector Center, float RadiusCm, float Peak);
	UFUNCTION(BlueprintCallable, Category = "Radiation") void AddShelter(FVector Min, FVector Max);
	UFUNCTION(BlueprintCallable, Category = "Radiation") void Clear() { Sources.Reset(); Shelters.Reset(); }
	/** 露天的辐射值（不考虑掩体）。 */
	UFUNCTION(BlueprintPure, Category = "Radiation") float GetOutdoorRadiation(FVector P) const;
	UFUNCTION(BlueprintPure, Category = "Radiation") bool IsSheltered(FVector P) const;
	/** 附近最强的辐射源：方向和它在玩家位置贡献的强度（"辐射感知"用）。 */
	bool StrongestNearby(const FVector& P, float RangeCm, FVector& OutCenter, float& OutPeak) const;

private:
	struct FSource { FVector2D C; float R; float Peak; };
	TArray<FSource> Sources;
	TArray<FBox2D> Shelters;
};

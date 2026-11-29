#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDPath.generated.h"

class USplineComponent;
class UInstancedStaticMeshComponent;

/** The road enemies walk along. Edit the spline points in the editor; the cobblestone road rebuilds itself. */
UCLASS()
class UE5GAME_API ATDPath : public AActor
{
	GENERATED_BODY()

public:
	ATDPath();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TD")
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(VisibleAnywhere, Category = "TD")
	TObjectPtr<UInstancedStaticMeshComponent> RoadBase;

	UPROPERTY(VisibleAnywhere, Category = "TD")
	TObjectPtr<UInstancedStaticMeshComponent> RoadStones;

	UPROPERTY(VisibleAnywhere, Category = "TD")
	TObjectPtr<UInstancedStaticMeshComponent> RoadPebbles;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD")
	float RoadWidth = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD")
	int32 Seed = 7;

	UFUNCTION(BlueprintCallable, Category = "TD") float GetLength() const;
	UFUNCTION(BlueprintCallable, Category = "TD") FVector GetLocationAt(float Distance) const;
	UFUNCTION(BlueprintCallable, Category = "TD") FVector GetDirectionAt(float Distance) const;
	UFUNCTION(BlueprintCallable, Category = "TD") FVector GetRightAt(float Distance) const;
	/** Horizontal distance from a world point to the road centre line. */
	UFUNCTION(BlueprintCallable, Category = "TD") float DistanceToRoad(const FVector& WorldPoint) const;

	void RebuildRoad();
};

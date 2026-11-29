#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDBuildSlot.generated.h"

class UInstancedStaticMeshComponent;
class ATDTower;

/** A stone plot where the player can build a tower. */
UCLASS()
class UE5GAME_API ATDBuildSlot : public AActor
{
	GENERATED_BODY()

public:
	ATDBuildSlot();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Cylinders;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Cubes;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "TD") TObjectPtr<ATDTower> Tower;

	UFUNCTION(BlueprintCallable, Category = "TD") bool IsEmpty() const { return Tower == nullptr; }

	void SetHovered(bool bInHovered) { bHovered = bInHovered; }
	void SetSelected(bool bInSelected) { bSelected = bInSelected; }
	void SetPlotVisible(bool bVisible);

private:
	void BuildVisual();
	int32 RimIndex = INDEX_NONE;
	bool bHovered = false;
	bool bSelected = false;
	float Glow = 0.f;
	float Time = 0.f;
};

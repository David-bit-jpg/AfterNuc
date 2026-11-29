#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TDScenery.generated.h"

class ATDPath;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;

/** Procedurally dresses the map: ground, forest, rocks, cottages, the castle and the enemy portal. */
UCLASS()
class UE5GAME_API ATDScenery : public AActor
{
	GENERATED_BODY()

public:
	ATDScenery();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") TObjectPtr<ATDPath> Path;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") int32 Seed = 42;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") FVector2D PlayArea = FVector2D(4200, 2800); // half extents
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TD") int32 TreeCount = 260;

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "TD") void Rebuild();

	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UStaticMeshComponent> Ground;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Cubes;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Cylinders;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Cones;
	UPROPERTY(VisibleAnywhere, Category = "TD") TObjectPtr<UInstancedStaticMeshComponent> Spheres;

private:
	bool IsFree(const FVector& P, float Radius) const;
	void Add(UInstancedStaticMeshComponent* ISM, const FVector& P, const FRotator& R, const FVector& S, const FLinearColor& C, float Emissive = 0.f);
	void AddPine(const FVector& P, float Size, FRandomStream& R);
	void AddRoundTree(const FVector& P, float Size, FRandomStream& R);
	void AddCottage(const FVector& P, float Yaw, FRandomStream& R);
	void AddCastle(const FVector& P, float Yaw);
	void AddPortal(const FVector& P, float Yaw);

	// Imported art: one instanced component per mesh, created on demand.
	UStaticMesh* Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const;
	void AddArt(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S);
	bool AddCastleArt(const FVector& P, float Yaw);
	bool AddPortalArt(const FVector& P, float Yaw);
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> ArtISMs;
	TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UInstancedStaticMeshComponent>> ArtByMesh;

	TArray<FVector4> Blockers; // xyz + radius
};

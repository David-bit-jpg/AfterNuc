#pragma once

// Side-view world for the modular vehicle: one vertical slice (X along, Z up) with hills, a lake and layered soil.
// Coordinates used by the physics are FVector2D(x, z) in cm. Soil is a medium, not a tunnel system: nothing is carved.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWRigWorld.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

enum class ERigMedium : uint8 { Air, Water, Soil };

struct FRigRock { FVector2D P; float R = 100.f, HP = 1.f; bool bGone = false; TArray<int32> Inst; };
struct FRigOre { FVector2D P; int32 Kind = 0; bool bGone = false; TArray<int32> Inst; };
struct FRigWorm { FVector2D Home, P, V; TArray<FVector2D> Trail; float HP = 60.f, Alert = 0.f, Retreat = 0.f, Phase = 0.f; TArray<UStaticMeshComponent*> Seg; };

UCLASS()
class UE5GAME_API AOWRigWorld : public AActor
{
	GENERATED_BODY()
public:
	AOWRigWorld();
	virtual void BeginPlay() override;

	static float Ground(float X);               // height of the ground line
	static FVector2D GroundNormal(float X);
	static float WaterLevel() { return -120.f; }
	static float MinX() { return -14000.f; }
	static float MaxX() { return 22000.f; }
	static float Bottom() { return -15000.f; }
	static ERigMedium Medium(const FVector2D& P);
	static int32 Stratum(const FVector2D& P);
	static const TCHAR* StratumName(int32 S);
	static float Looseness(int32 S);
	static const TCHAR* OreName(int32 K);

	void HideRock(FRigRock& R);
	void HideOre(FRigOre& O);
	void HurtWorm(int32 i, float Dmg);
	void UpdateLight(const FVector2D& C, float R, float Ping);
	/** Moves the worms; returns the index of one that bites this frame (or -1). Reach = radius of the vehicle. */
	int32 TickWorms(float Dt, const FVector2D& Rig, float Reach, float Noise);
	void TickClods(float Dt, const TArray<FVector2D>& Sources, const FVector2D& Vel);

	TArray<FRigRock> Rocks;
	TArray<FRigOre> Ores;
	TArray<FRigWorm> Worms;

private:
	UInstancedStaticMeshComponent* Pool(UStaticMesh* M, UMaterialInterface* Mat);
	UMaterialInstanceDynamic* ObjMat(const TCHAR* Tile, FLinearColor Tint, float Glow);
	UMaterialInstanceDynamic* Flat(FLinearColor C, float Opacity);
	struct FClod { FVector2D P, V; float Life = 0.f; };
	TArray<FClod> Clods;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> RockPool;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> OrePools;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ClodPool;
};

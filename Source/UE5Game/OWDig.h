#pragma once

// Earth that can be dug on foot, round a ship that has stopped in the ground and propped a chamber open with its tail.
// A sparse field of distances (cm, below zero is open) on a 25 cm lattice, drawn and collided with as naive surface nets.
// What nothing holds up comes down again after a while.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWDig.generated.h"

class UProceduralMeshComponent;

UCLASS()
class UE5GAME_API AOWDig : public AActor
{
	GENERATED_BODY()
public:
	AOWDig();
	virtual void Tick(float Dt) override;
	static constexpr float Cell = 25.f;
	static constexpr int32 N = 16;

	/** Distance into the earth at a point: above zero solid, below zero open. Far from any digging it is simply solid. */
	float At(const FVector& P) const;
	bool Solid(const FVector& P) const { return At(P) > 0.f; }
	/** Open everything where Sd (cm, negative inside) is below zero, within a box. */
	void Open(const FVector& C, float R, TFunctionRef<float(const FVector&)> Sd);
	/** A passage for a person: from one place to another (both at floor height), this wide and high, with a floor to walk on. */
	void Cut(const FVector& A, const FVector& B, float R, float H);
	void Dig(const FVector& P, float R);
	/** Everything closes. */
	void Clear();
	/** Its skin as a coarse net (every fourth point of the lattice), four corners at a time. */
	void Net(TFunctionRef<void(const FVector&, const FVector&, const FVector&, const FVector&)> Out) const;
	int32 Changes = 0;
	bool Any() const { return Chunks.Num() > 0; }

	/** What holds the earth up: places and how far each reaches. The first is the ship's chamber. */
	struct FHold { FVector P; float R; };
	TArray<FHold> Holds;
	/** How long unheld ground stands (s), and where it is about to come down. */
	float Stand = 75.f;
	TArray<FVector> Crumbling;
	int32 Dug = 0;

private:
	struct FChunk { TArray<int8> D; bool bDirty = false; };
	TMap<FIntVector, FChunk> Chunks;
	UPROPERTY(Transient) TMap<FIntVector, TObjectPtr<UProceduralMeshComponent>> Meshes;
	struct FNode { FVector P; float R; float Age; };
	TArray<FNode> Nodes;
	float SlowT = 0.f;
	int8 Get(const FIntVector& G) const;
	FChunk& Make(const FIntVector& K);
	void Touch(const FIntVector& G);
	void Mesh(const FIntVector& K);
	void Fill(const FVector& C, float R, float By);
};

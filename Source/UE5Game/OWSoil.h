#pragma once

// The soil as a medium: a vertical slice of loose earth (X = along, Z = depth) that the mole swims through. Nothing is
// carved out. Boulders are solid, ore is collected on contact, worms hunt by sound. Also owns the wasteland ground
// around the town and Haven Station (the underground base hall, a top-down place off to the side).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWSoil.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

struct FSoilRock { FVector2D P; float R = 100.f; float HP = 1.f; bool bGone = false; TArray<int32> Inst; };
struct FSoilOre { FVector2D P; int32 Kind = 0; bool bGone = false; TArray<int32> Inst; };
struct FSoilWorm
{
	FVector2D Home, P, V; TArray<FVector2D> Trail; int32 HP = 3; float Retreat = 0.f, Alert = 0.f, HitCool = 0.f, Phase = 0.f;
	TArray<UStaticMeshComponent*> Seg;
};

UCLASS()
class UE5GAME_API AOWSoil : public AActor
{
	GENERATED_BODY()
public:
	AOWSoil();
	virtual void BeginPlay() override;

	static constexpr float MinX = -15000.f;
	static constexpr float MaxX = 24600.f;
	static constexpr float Bottom = 16000.f;
	/** Dock in the soil slice (x, z) and the base hall (world). */
	const FVector2D Dock = FVector2D(7000.f, -6000.f);
	const FVector Base = FVector(0.f, -40000.f, 0.f);
	FVector BoardPos() const { return Base + FVector(-250.f, 450.f, 0.f); }
	FVector TraderPos() const { return Base + FVector(350.f, 450.f, 0.f); }
	FVector WorkshopPos() const { return Base + FVector(650.f, 0.f, 0.f); }
	FVector HatchPos() const { return Base + FVector(-650.f, 0.f, 0.f); }

	/** 0 topsoil, 1 clay, 2 gravel, 3 deep rock dust. */
	int32 Stratum(const FVector2D& P) const;
	static const TCHAR* StratumName(int32 S);
	static float Looseness(int32 S);
	static const TCHAR* KindName(int32 K);

	void SetSlice(float Y);
	void SetShown(bool bShow);
	void UpdateLight(const FVector& Center, float LightR, float Ping);
	/** Worms: move, and report a ram (true) with the hit point. bLoud = the mole just pinged. */
	bool TickWorms(float Dt, const FVector2D& Mole, const FVector2D& MoleVel, bool bLoud, FVector2D& OutHit);
	/** Loose earth thrown around the hull while moving; it settles and closes up again. */
	void TickClods(float Dt, const FVector2D& At, const FVector2D& Vel, float HalfLen, float HalfHgt);
	void HideRock(FSoilRock& R);
	void HideOre(FSoilOre& O);
	void KillWorm(int32 i);

	TArray<FSoilRock> Rocks;
	TArray<FSoilOre> Ores;
	TArray<FSoilWorm> Worms;

private:
	UInstancedStaticMeshComponent* Pool(UStaticMesh* M, UMaterialInterface* Mat, bool bSlice, bool bCollide);
	UMaterialInstanceDynamic* ObjMat(const TCHAR* Tile, FLinearColor Tint, float Glow);
	UStaticMeshComponent* Piece(UStaticMesh* M, UMaterialInterface* Mat, USceneComponent* Parent, FVector Loc, FVector Scale, bool bCollide);
	void Label(const FString& T, FVector At, FRotator Rot, USceneComponent* Parent, float Size);
	void BuildSlice();
	void BuildSurface();
	void BuildBase();

	struct FClod { FVector2D P, V; float Life = 0.f; };
	TArray<FClod> Clods;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Slice;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> RockPool;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> OrePools;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ClodPool;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Ball;
};

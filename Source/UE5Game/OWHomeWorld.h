#pragma once

// First-person world for the moving home: flat wasteland at z = 0, soil below it with caverns (air pockets), boulders
// and ore. Solid(P) is the one source of truth for what is soil; nothing is carved by driving through it.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWSoilPhysics.h"
#include "OWHomeWorld.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class ULightComponent;

struct FCavern { FString Name; FVector C, R; float Floor = 0.f; FLinearColor Light; bool bSeen = false; };
struct FHomeRock { FVector P; float R = 100.f; double Energy = 0; bool bGone = false; int32 Inst = 0; float bOn = 1.f; };
/** Something to pick up on foot. */
struct FHomePick { FVector P; FString What; UStaticMeshComponent* Mesh = nullptr; bool bGone = false; };
/** A creature that swims in the soil. Inside the earth it is only ever seen as points, through X-ray glass. */
struct FHomeBeast { FVector Home, P, V; float Phase = 0.f, Alert = 0.f, Cool = 0.f; int32 First = 0; TArray<FVector> Trail; };
struct FHomeOre { FVector P; int32 Kind = 0; bool bGone = false; int32 Inst = 0; float bOn = 1.f; };

UCLASS()
class UE5GAME_API AOWHomeWorld : public AActor
{
	GENERATED_BODY()
public:
	AOWHomeWorld();
	virtual void BeginPlay() override;

	static constexpr float Half = 18000.f;
	static constexpr float Deep = -16000.f;
	/** Inside soil (not cavern air, not open sky). */
	bool Solid(const FVector& P) const;
	int32 CavernAt(const FVector& P) const;
	/** Height of whatever the home or a person would stand on at P (surface or cavern floor). */
	float FloorAt(const FVector& P) const;
	const FSoilLayer& LayerAt(float Z) const;
	static const TCHAR* OreName(int32 K);
	void HideRock(int32 i);
	void HideOre(int32 i);
	/** Per frame: the home's box (so soil is never drawn inside it) and whether the eye is underground. */
	void UpdateView(const FTransform& Home, const FVector& Center, const FVector& Ext, bool bUnder);
	/** Sonar: straight rays; each returns the first change of material (0 air pocket, 1 boulder, 2 surface) or nothing. */
	struct FEcho { FVector P; int32 Kind; };
	void Sonar(const FVector& From, float Range, int32 Rays, TArray<FEcho>& Out) const;

	TArray<FCavern> Caverns;
	TArray<FHomeRock> Rocks;
	TArray<FHomeOre> Ores;
	TArray<FHomePick> Picks;
	TArray<FHomeBeast> Beasts;
	static constexpr int32 BeastSegs = 10;
	static constexpr int32 BeastPts = 14;
	/** Moves the creatures; index of one that rams the hull now, or -1. Noise = how far they hear (cm). */
	int32 TickBeasts(float Dt, const FVector& Home, float Reach, float Noise);
	float DrillSpin = 0.f;
	/** Which sides have X-ray glass; how high the earth is cut open. */
	bool PaneOn[4] = { false, false, false, false };
	float PlaneZ = 0.f;
	TArray<FSoilLayer> Layers;
	FBurrowMachine Machine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Shell;

	UMaterialInstanceDynamic* SoilMat(int32 Layer, bool bShell);
	UMaterialInstanceDynamic* UVMat(const TCHAR* Tile, FLinearColor Tint, float Tiling = 1.f);

private:
	void Pick(const TCHAR* What, FVector At, FLinearColor C);
	UMaterialInstanceDynamic* XMat(bool bWire, FLinearColor C, float Range, float Base);
	void XWire(UStaticMeshComponent* Of, UMaterialInterface* M);
	UInstancedStaticMeshComponent* XPoints(FLinearColor C, float Range);
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> XMats;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> WireThing;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> PtRock;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> PtOre;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> PtCav;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> PtBeast;
	static constexpr int32 RockPts = 42;
	float Sweep = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Level;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Above;   // hidden while underground
	bool bAboveShown = true;
	void LoadData();
	void BuildCavern(const FCavern& C, int32 Index);
	UStaticMeshComponent* Put(const TCHAR* Shape, UMaterialInterface* M, FVector L, FVector S, FRotator R = FRotator::ZeroRotator, bool bCollide = true);
	UStaticMeshComponent* Prop(const TCHAR* Name, FVector L, float Yaw);
	void Light(FVector L, FLinearColor C, float I, float R);
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Cut;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> ShellMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> RockPool;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> OrePools;
	TArray<TPair<TWeakObjectPtr<ULightComponent>, float>> SkyLights;
	float Day = 1.f;
};

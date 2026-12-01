#pragma once

// The earth the earthship swims in: a desert whose ground heaves over anything moving just under it, soil below with
// hollows and boulders, and what the star nose has felt. Soil is a medium: nothing is carved, it closes behind the ship.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWSoilPhysics.h"
#include "OWEarthWorld.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTextureRenderTarget2D;
class ULightComponent;

struct FEarthHollow { FVector C, R; float Floor = 0.f; FLinearColor Light; FString Name; bool bSeen = false; };
struct FEarthRock { FVector P; float R = 100.f; double Energy = 0; bool bGone = false; int32 Pool = 0, Inst = 0; };

class UStaticMesh;
class UStaticMeshComponent;
struct FEarthSalvage { FVector P; FString What; UStaticMeshComponent* Mesh = nullptr; bool bGone = false; bool bAboard = false; bool bModule = false, bWall = false, bBuried = false; int32 Sock = -1; float Turn = 1.f, Fall = 0.f; class UPointLightComponent* Light = nullptr; FVector In = FVector::ZeroVector; float Tall = 30.f; };

UCLASS()
class UE5GAME_API AOWEarthWorld : public AActor
{
	GENERATED_BODY()
public:
	AOWEarthWorld();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;

	static float Size() { return 6000.f; }
	/** The middle of the square that keeps prints: it goes along with whoever is there (TickGround). */
	FVector2D Org = FVector2D::ZeroVector;
	FVector PatchAt = FVector::ZeroVector, FocusAt = FVector::ZeroVector, SheetAt = FVector(1e9);
	/** The surveyed square, for asking quickly: the very numbers the ground is drawn from. */
	static double GroundMs;
	static const float* Grid;
	static FVector2D GridAt;
	class UTexture2D* HeightMap() const { return HTex; }
	class UTexture2D* PressMap() const { return DTex; }
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> PCol;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> PNrm;
	UMaterialInstanceDynamic* DustSkin() const { return DustM; }
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DustM;
	const TArray<TObjectPtr<UMaterialInstanceDynamic>>& PatchSkins() const { return SheetM; }
	UPROPERTY(Transient) TObjectPtr<class AOWMarsLand> Land;
	/** Height of the ground. */
	static float H(float X, float Y);
	static FVector Normal(float X, float Y);
	bool Solid(const FVector& P) const { return P.Z < H(P.X, P.Y) && HollowAt(P) == INDEX_NONE; }
	int32 HollowAt(const FVector& P) const;
	/** What weight has done to the surface (cm): below zero pressed in, above zero squeezed up beside it. */
	float Dep(float X, float Y) const;
	/** Press the ground in: flat-bottomed print of radius R, Depth cm deep; the earth it displaces rises round it. */
	void Stamp(const FVector& P, float R, float Depth);
	/** How much the ground here gives: loose sand 1, crusted soil about a half, stony ground little, bare rock nothing. */
	static float Soft(const FVector& P);
	/** The same with lugs across the way it rolls: a tyre. */
	void Tread(const FVector& P, const FVector& Along, float R, float Depth);
	/** A claw raking through: a furrow along the stroke, spoil at its lips and its end. */
	/** One stroke of a paw: the pad pressed in, five claws drawn back through the ground, what they moved heaped behind. */
	void Paw(const FVector& P, const FVector& Back, float R, float Depth);
	/** Where the ship breaks through the surface, going in or coming out: a hole, and what came out of it lying round. */
	void Breach(const FVector& P, float R, float Depth);
	void Gouge(const FVector& P, const FVector& Along, float Len, float Wd, float Depth);
	/** A boot: heel, sole and their bars. */
	void Boot(const FVector& P, float Yaw, float Side, float Depth);
	/** The finely divided piece of ground round whoever is looking; everything pressed since last time goes to the GPU. */
	void TickGround(const FVector& At, float Dt);
	/** Push the ground up for good: the ridge over something swimming just below. */
	void Raise(const FVector& P, float R, float Up);
	/** A puff of dust: where, how fast, how big (cm), how thick (0..1). */
	void Dust(const FVector& P, const FVector& V, float Size, float Thick);
	void TickDust(float Dt, const FVector& Eye, const FRotator& View);
	struct FStone { FVector P; float R; };
	TArray<FStone> Stones;   // boulders lying on the desert
	float FloorAt(const FVector& P) const;
	const FSoilLayer& LayerAt(const FVector& P) const;
	void HideRock(int32 i);
	/** Ground over a shallow ship rises: called every frame with how strongly (0..1) and how wide (cm). */
	void Heave(const FVector& At, float Amount, float Radius, float Dt);
	/** Loosened earth round the ship: follows it, open to hollows and to the sky. */
	void Envelope(const FTransform& Ship, bool bShow);
	/** While someone looks out from the cockpit: no earth, stone or root is drawn inside the hull. */
	void Inside(const FTransform& Ship, bool b);
	/** Star nose: feel outward along rays; points appear as the wave passes them and fade after. */
	void Feel(const FVector& From, float Range, bool bFine = true);
	/** The glass of the nose: where the ship is, where it was when the nose last looked, how long ago, how far it saw. */
	void SetSense(const FTransform& Now, const FTransform& Then, float Age, float MaxR);
	/** Things lie in the ground round a place: found once, the same for good. */
	void Bury(const FVector& C, float R0, float R1, const FTransform& Ship);
	TSet<FIntVector> BuriedAt;
	void TickWorld(float Dt, const FVector& Eye, bool bUnder);

	TArray<FEarthHollow> Hollows;
	TArray<FEarthRock> Rocks;
	TArray<FEarthSalvage> Salvage;
	TArray<FVector> Dangers;   // where things that would hurt the ship are
	void Take(FEarthSalvage& S);
	/** On foot: kept out of houses and inside hollows. */
	FVector Push(FVector P, float R, bool bHollowOnly = false) const;
	/** The ground as it lies under a point now: what weight has done to it, or the floor of the hollow it is in. */
	float Surface(const FVector& P) const;
	bool NearCounter(const FVector& P) const;
	FVector Home() const { return FVector(0, 0, H(0, 0) + 420.f); }      // on the open ground
	/** The structure that X-ray glass shows: a line or point copy of something. */
	UStaticMeshComponent* Ghost(UStaticMeshComponent* Of, FLinearColor C, float Range, bool bOwn = false);
	UMaterialInstanceDynamic* XMat(bool bWire, FLinearColor C, float Range, float Base);
	TArray<FSoilLayer> Layers;
	FBurrowMachine Machine;
	UMaterialInstanceDynamic* Mid(const TCHAR* Name);

private:
	void LoadData();
	void BuildGround();
	void BuildHollow(const FEarthHollow& C, int32 i);
	void BuildShell();
	void BuildWarren();
	void Wires();
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> XMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Owns;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Grain;
	float Sweep = 0.f;
	static constexpr int32 GN = 2048;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> HTex;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> DTex;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> SandMats;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Patch;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Sheets;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> SheetM;
	struct FPuff { FVector P, V; float Life = 0.f, Max = 1.f, Size = 100.f, Thick = 0.f, Spin = 0.f; };
	TArray<FPuff> Puffs;
	int32 PuffNext = 0;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> PuffPool;
	/** Loose ground slides until no slope is steeper than sand will stand (about 34 degrees). Works outward from what was just disturbed. */
	void Slump();
	TArray<int32> Loose;
	TBitArray<> InLoose;
	void Wake(int32 x, int32 y);
	TArray<float> Height, Press;
	void Send(class UTexture2D* T, const TArray<float>& A, const FIntRect& Rc);
public:
	FLinearColor OrgParam() const;
private:
	struct FNext { FVector2D Org, OldOrg; const float* Old = nullptr; TArray<float> H; TArray<FColor> Col, Nrm; FThreadSafeBool bDone = false; };
	TSharedPtr<FNext, ESPMode::ThreadSafe> Next;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PatchM;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> HomeOnly;
	static void Survey(FNext& N);
	void Shift(const FVector& At);
	FIntRect Dirty = FIntRect(0, 0, 0, 0);
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Shell;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShellMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FeltMat[2];
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Felt[2];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Brush;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> HeaveRT;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> RockPools;
	TArray<TPair<TWeakObjectPtr<ULightComponent>, float>> Sky;
	bool bWasUnder = false;
	float Day = 1.f, FeltT = -1.f, HeaveT = 0.f;
	FVector FeltFrom = FVector::ZeroVector;
};

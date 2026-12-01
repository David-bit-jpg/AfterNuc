#pragma once

// The moving home, first person. A floor plan of 2.4 m rooms that is always a sealed hull: every outer edge is a wall, a
// window or a hatch, and can carry something outside (drill, wheels, headlight). People inside live in the home's own
// space, so walking works while it moves and tilts. Soil physics: OWSoilPhysics.h / design/gdd/burrowing.md.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "OWDrillSound.h"
#include "OWHome.generated.h"

class AOWHomeWorld;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class USoundWaveProcedural;
class UAudioComponent;

UENUM(BlueprintType) enum class EHomeWall : uint8 { Wall, Window, Hatch };
UENUM(BlueprintType) enum class EHomeMount : uint8 { None, Drill, Wheels, Light };
UENUM(BlueprintType) enum class EHomeItem : uint8 { None, Helm, Sonar, Engine, Bed, Crate, Planter, Stove, Lamp, Ballast, Bench };
/** What the player can pick in build mode. */
UENUM(BlueprintType) enum class EHomeTool : uint8 { Room, Wall, Window, Hatch, Drill, Wheels, Light, Engine, Ballast, Bed, Crate, Planter, Stove, Lamp, Num };

struct FHomeEdge { EHomeWall Wall = EHomeWall::Wall; EHomeMount Mount = EHomeMount::None; };
struct FHomeBox { FBox B; FIntPoint Cell; int32 Dir = -1; EHomeItem Item = EHomeItem::None; bool bFloor = false; };

UCLASS()
class UE5GAME_API AOWHome : public AActor
{
	GENERATED_BODY()
public:
	AOWHome();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	static constexpr float Cell = 240.f;
	static constexpr float Height = 250.f;

	UFUNCTION(BlueprintCallable, Category = "Home") bool Build(EHomeTool T, int32 X, int32 Y, int32 Dir);
	UFUNCTION(BlueprintCallable, Category = "Home") bool Remove(int32 X, int32 Y, int32 Dir);
	UFUNCTION(BlueprintCallable, Category = "Home") void Ping();
	UFUNCTION(BlueprintCallable, Category = "Home") FString Status() const;
	UFUNCTION(BlueprintCallable, Category = "Home") void Place(FVector At, float Yaw);
	UFUNCTION(BlueprintCallable, Category = "Home") bool Save() const;
	UFUNCTION(BlueprintCallable, Category = "Home") bool Load();

	/** Helm: throttle -1..1, yaw, pitch. */
	UPROPERTY(BlueprintReadWrite, Category = "Home") FVector Helm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Home") bool bDebugHelm = false;   // test hook: nobody at the keyboard clears Helm
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Home") TMap<FString, int32> Cargo;

	const TArray<FHomeBox>& Boxes() const { return Solid; }
	/** Nearest box hit by a ray in home space. */
	int32 Trace(const FVector& From, const FVector& Dir, float Max, float& OutT) const;
	bool HatchClear(FIntPoint C, int32 Dir, FVector& OutWorld) const;
	FVector EdgePoint(FIntPoint C, int32 Dir, float Out, float Z) const;
	EHomeWall WallAt(FIntPoint C, int32 Dir) const { const FHomeEdge* E = Edges.Find(FIntVector(C.X, C.Y, Dir)); return E ? E->Wall : EHomeWall::Wall; }
	FVector CellCenter(FIntPoint C) const { return FVector(C.X * Cell, C.Y * Cell, 0.f); }
	int32 Count(EHomeItem I) const; int32 Count(EHomeMount M) const;
	bool InSoil() const { return SoilFrac > 0.5f; }
	FString Note; float NoteTime = 0.f;
	/** X-ray glass: made at the bench, fitted to a window by hand. Ordinary glass shows nothing but earth. */
	UFUNCTION(BlueprintCallable, Category = "Home") bool Craft();
	UFUNCTION(BlueprintCallable, Category = "Home") bool FitGlass(int32 Dir);
	UFUNCTION(BlueprintCallable, Category = "Home") bool HasXRay(int32 Dir) const { return XRay.Contains(Dir & 3); }
	UPROPERTY(BlueprintReadWrite, Category = "Home") int32 Panes = 0;
	static constexpr int32 CostCrystal = 3;
	static constexpr int32 CostScrap = 2;
	/** The drills only engage when the driver can see: the front window must be X-ray glass. */
	bool CanDig() const { return HasXRay(0); }
	float Heat = 0.f, Strain = 0.f, Jolt = 0.f;
	/** Cut the vehicle open for the top-down camera, as houses are: roof off, walls that face the camera down to a sill. */
	void CutAway(bool bInside, const FVector& CamForward);
	FVector HullCenter() const { return GetActorTransform().TransformPosition(Hull.GetCenter()); }
	bool bHot = false;
	void Say(const FString& S) { Note = S; NoteTime = 5.f; }
	float SpeedNow() const { return Speed; }
	static const TCHAR* ToolName(EHomeTool T);

private:
	void Rebuild();
	void Default();
	void Step(float Dt);
	void Holo(float Dt);
	bool Outer(FIntPoint C, int32 Dir) const;
	UStaticMeshComponent* Part(const TCHAR* Shape, const TCHAR* Tile, FLinearColor Tint, FVector L, FVector S, FRotator R = FRotator::ZeroRotator, float Tiling = 1.f, bool bBlock = false);
	TSet<FIntPoint> Cells;
	TMap<FIntVector, FHomeEdge> Edges;
	TMap<FIntPoint, TPair<EHomeItem, int32>> Items;
	TArray<FHomeBox> Solid;
	FBox Hull = FBox(ForceInit);
	TWeakObjectPtr<AOWHomeWorld> World;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Spinners;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> HoloPools;
	struct FHoloPoint { FVector P; int32 Kind; float D; int32 Inst; };
	TArray<FHoloPoint> HoloPts;
	float Speed = 0.f, Vz = 0.f, SoilFrac = 0.f, Power = 0.f, PingT = -1.f, SpinA = 0.f, YawRate = 0.f, Mass = 1.f, FaceA = 1.f, SideA = 1.f, Vol = 1.f;
	TArray<TWeakObjectPtr<USceneComponent>> RoofParts, WallParts[4];
	TSet<int32> XRay;
	struct FChip { FVector P, V; float Life = 0.f, Size = 0.1f; };
	TArray<FChip> Chips;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ChipPool;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> Cutter;
	UPROPERTY(Transient) TObjectPtr<USoundWaveProcedural> Wave;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Audio;
	FOWDrillSynth Synth;
	void Feel(float Dt);
	FVector PingFrom = FVector::ZeroVector;
	bool bMoving = false;
};

UCLASS()
class UE5GAME_API AOWHomePlayer : public ACharacter
{
	GENERATED_BODY()
public:
	AOWHomePlayer();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	UFUNCTION(BlueprintCallable, Category = "Home") void Use();
	UFUNCTION(BlueprintCallable, Category = "Home") void Look(float Yaw, float Pitch) { LookYaw = Yaw; LookPitch = Pitch; }
	UFUNCTION(BlueprintCallable, Category = "Home") void GoInside(FVector Local);
	/** Test hook: walk direction in home space / world while nobody is at the keyboard. */
	UPROPERTY(BlueprintReadWrite, Category = "Home") FVector DebugWalk = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Home") FVector Local = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Home") bool bInside = true;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Home") bool bHelm = false;
	bool bBuild = false;
	/** Building is parked for now: one fixed vehicle. */
	UPROPERTY(EditAnywhere, Category = "Home") bool bAllowBuild = false;
	EHomeTool Tool = EHomeTool::Room;
	FString Prompt;
	TWeakObjectPtr<AOWHome> Home;

private:
	const FHomeBox* Near() const;
	UPROPERTY(Transient) TObjectPtr<class UAnimSequence> IdleAnim;
	UPROPERTY(Transient) TObjectPtr<class UAnimSequence> WalkAnim;
	UPROPERTY(Transient) TObjectPtr<class UAnimSequence> Playing;
	float BodyYaw = 0.f, ViewW = 2400.f;
	FVector Focus = FVector::ZeroVector;
	void WalkInside(FVector Move, bool bJump, float Dt);
	bool Free(const FVector& P) const;
	const FHomeBox* Aim(float Max) const;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Cam;
	TWeakObjectPtr<AOWHomeWorld> World;
	float LookYaw = 0.f, LookPitch = 0.f, Vz = 0.f, Bob = 0.f;
	bool bGround = true, bInit = false;
};

UCLASS()
class UE5GAME_API AOWHomeHUD : public AHUD { GENERATED_BODY() public: virtual void DrawHUD() override; };

UCLASS()
class UE5GAME_API AOWHomeGameMode : public AGameModeBase { GENERATED_BODY() public: AOWHomeGameMode(); };

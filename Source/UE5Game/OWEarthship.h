#pragma once

// The earthship: a machine built like a mole. Two out-turned shovel hands sweep the earth aside by turning the upper
// arm, the star nose feels what is ahead. Third person (chase) or first person (cockpit, V).
// Meshes: Tools/earthship_export.py (Blender). Soil: OWSoilPhysics.h / design/gdd/burrowing.md.

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "OWDrillSound.h"
#include "ProceduralMeshComponent.h"
#include "OWEarthship.generated.h"

class AOWEarthWorld;
class UCameraComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class USpotLightComponent;
class USoundWaveProcedural;

class UTextRenderComponent;
class AOWMoleman;
class AOWDig;
/** What an instrument can do; better ones are bought, not found. Range cm, Period s between looks. */
USTRUCT(BlueprintType)
struct FOWSense
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sense") float Range = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sense") float Step = 300.f;
};
enum class ECrew : uint8 { Seat, Out, Foot, In, Cabin };   // In: sitting down

UCLASS()
class UE5GAME_API AOWEarthship : public APawn
{
	GENERATED_BODY()
public:
	AOWEarthship();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	UFUNCTION(BlueprintCallable, Category = "Earthship") FString Status() const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") void Place(FVector At, float Yaw) { SetActorLocationAndRotation(At, FRotator(0, Yaw, 0)); Speed = Vz = Wp = Wr = 0.f; CamAt = FVector::ZeroVector; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") void Feel();
	UFUNCTION(BlueprintCallable, Category = "Earthship") void SetFirst(bool b);
	UFUNCTION(BlueprintCallable, Category = "Earthship") void Look(float Yaw, float Pitch) { LookYaw = Yaw; LookPitch = Pitch; }
	/** Test hook: throttle, yaw, pitch. */
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") FVector DebugHelm = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") bool bTestHelm = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Earthship") float PowerMW = 90.f;
	FString Note; float NoteTime = 0.f;
	/** E: climb out or in, pick up, hand in. */
	UFUNCTION(BlueprintCallable, Category = "Earthship") void Use();
	UFUNCTION(BlueprintCallable, Category = "Earthship") FString Prompt() const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") void PutCabin(FVector P, float Yaw, float Pitch);
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector CabinAt() const { return CabPos; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector Foot() const { return FootPos; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") void PutFoot(FVector P, float Yaw);
	UFUNCTION(BlueprintCallable, Category = "Earthship") void SpringNow();
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector NearStone() const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") FString ManState() const;
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") bool bDebugCrouch = false;
	/** Test hook: look at the worker from outside, this far off (cm), from this yaw. */
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") FVector DebugCam = FVector::ZeroVector;
	virtual void CalcCamera(float Dt, struct FMinimalViewInfo& Out) override;
	UFUNCTION(BlueprintCallable, Category = "Earthship") int32 CrewState() const { return int32(Crew); }
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") FVector DebugWalk = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Earthship") int32 Hold = 0;
	UFUNCTION(BlueprintCallable, Category = "Earthship") float RampOpen() const { return RampA; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") float RampPitch() const { return RampP; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") int32 HeldItem() const { return Held; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector ItemAt(int32 i) const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") void FootLook(float Yaw, float Pitch) { FootYaw = Yaw; FootPitch = Pitch; }
	/** The radar: how far the globe in the wall reaches, and how fine its net is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Earthship") FOWSense Radar;
	UFUNCTION(BlueprintCallable, Category = "Earthship") FString DigState() const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") void SetProp();
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector SocketAt(int32 i) const;
	UFUNCTION(BlueprintCallable, Category = "Earthship") int32 SocketCount() const;
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") bool bDebugDig = false;
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") float DebugDigAt = -1.f;
	UFUNCTION(BlueprintCallable, Category = "Earthship") void SetThird(bool b) { bThird = b; }
	UFUNCTION(BlueprintCallable, Category = "Earthship") FVector ScopeSpot() const;
	/** Something dangerous is here, for the radar to find (until there are creatures to do it themselves). */
	UFUNCTION(BlueprintCallable, Category = "Earthship") void MarkDanger(FVector P);
	UFUNCTION(BlueprintCallable, Category = "Earthship") FString RadarState() const;
	float Fade = 0.f;
	ECrew Crew = ECrew::Seat;
	bool InSoil() const { return bSoil; }
	bool IsFirst() const { return bFirst; }

private:
	UStaticMeshComponent* Part(const TCHAR* Name, FVector At);
	void Move(float Dt);
	/** Weight on soil: sixteen-odd contacts, Bekker pressure-sinkage, hull free to heave, pitch and roll. Returns mean sinkage (m). */
	float Ground(FVector& L, FRotator& R, float Dt);
	struct FContact { FVector P; float Area, R; };
	TArray<FContact> Contacts;
	float Wp = 0.f, Wr = 0.f, Sink = 0.f, StepMark = 0.f;
	bool bStand = false, bWasSoil = false;
	void Hands(float Dt);
	void Clods(float Dt);
	/** At rest the machine idles: engine breath, feelers, tail, lamps, hydraulics. */
	void IdleLife(float Dt);
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> Living;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Panes;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Lamps;
	TArray<float> HullGlow;
	float Rest = 0.f, Sniff = 0.f, SniffIn = 4.f, Flick = 0.f, FlickIn = 6.f, Breath = 0.f, LifeT = 0.f;
	void Cameras(float Dt);
	/** How every petal lies when it is open. Straight, unless something is there: earth, the wall of a hollow, a rock, a house.
	    Then it bends along that. The lowest comes down to the ground and lies on it. */
	void LayPetals(float Dt);
	TArray<float> PetalTh[6], PetalAim[6], RampCross, CrossAim;
	float LayT = 0.f;
	int32 PetalHits = 0, PetalBent = 0;   // points of the petals inside something; how many petals had to bend
	/** The ramp at the stern: wheel first, then down until it meets the ground; it stays as it is left. */
	void Ramp(float Dt);
	void TurnWheel(int32 Which);
	/** Height (world) of the ramp under a point, or -1e6 when that point is not over it. */
	float RampFloor(const FVector& P) const;
	float RampA = 0.f, RampP = 0.f, RampGoal = 110.f, Spin = 0.f, Wheel = 0.f, Lean = 1.f;
	bool bRampWant = false, bRampDown = false;
	/** Salvage carried in the hands (index, or -1), and the piece being looked at. */
	int32 Held = INDEX_NONE;
	float Sway = 0.f;
	int32 ItemLookedAt() const;
	bool PutDown();
	void Eyes(FVector& E, FVector& F) const;
	bool AtOuterWheel() const;
	void Lift(int32 i);
	bool bShutKnock = false;
	/** The worker: a stock character. In the cabin or out, it moves itself; the ship only says which way. */
	UPROPERTY(Transient) TObjectPtr<AOWMoleman> Man;
	void BuildSense();
	void TickRadar(float Dt);
	/** The globe in the wall: the world round the ship, small, drawn in lines. Its shape is looked at again a few slices a tick. */
	/** [0] in the wall, the world as it lies; [1] on the desk, a map looked down on. */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mini[2];
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> MiniThings[2];
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> MiniDug[2];
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> MiniShip[2];
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> MiniMat[2];
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> ShipMat[2];
	void DrawDug();
	void BuildGauge();
	void TickGauge(float Dt);
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Digits;
	FString GaugeWas;
	float GaugeT = 0.f;
	void Give(TObjectPtr<UProceduralMeshComponent>* To, const struct FMiniMesh& M);
	FVector DugAt = FVector::ZeroVector;
	int32 DugWas = -1;
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> GlobeParts;
	TArray<float> MiniD;
	TArray<uint8> MiniK;
	TArray<float> MiniH;
	FVector MiniAt = FVector::ZeroVector, ThingsAt = FVector::ZeroVector;
	FIntVector MiniO = FIntVector::ZeroValue;   // corner of the lattice being looked at, in cells
	int32 MiniZ = -1;
	float ThingT = 0.f;
	void BuildMini();
	void DrawThings(const FVector& O);
	void Quad(struct FMiniMesh& M, const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& K);
	void BuildModules();
	void TickModules(float Dt);
	int32 SocketLookedAt(bool& bTaken) const;
	bool SocketWall(int32 i) const;
	bool FitModule();
	/** The chamber the tail props open in solid ground, and the digging that starts from it. */
	float ChamberSd(const FVector& W, float Grow) const;
	FString NoChamber() const;
	void TickDig(float Dt);
	void Work(float Dt);
	void Buried(float Dt);
	void BodyView(float Dt);
	UPROPERTY(Transient) TObjectPtr<AOWDig> Dug;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Props;
	int32 Refused = 0;
	bool bLowNow = false, bStruck[2] = { false, false };
	/** On foot: seen over the shoulder instead of through the eyes (V). */
	bool bThird = false; float ThirdD = 230.f, ThirdA = 0.f, DigAt = 0.f;
	/** Carrying things about is put off for now. */
	static constexpr bool bCarry = false;
	/** Nothing stands in the ship for now; the sockets wait. */
	static constexpr bool bFurnished = false;
	float ChamberFloor = 0.f, DigA = 0.f, DustT = 0.f, Bite = 0.f, BiteT = 0.f, BuriedT = 0.f;
	void OnFoot(float Dt);
	void SitDown(float Dt);
	void CrewCamera();
	/** Forward for someone looking along a yaw: the ship's own frame inside, the world's outside. */
	FVector Facing() const;
	/** The lowest petal hangs clear of the ground and the worker is under its tip: it can be climbed. */
	bool UnderRamp() const;
	void Hop();
	void GroundCol(float Dt);
	void PetalCols(float Dt);
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> SoilCol;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> PetalCol;
	TArray<float> SoilZ;
	FVector2D SoilAt = FVector2D(1e9, 1e9);
	bool bManIn = false;
	float SoilT = 0.f, PetalColT = 0.f, RollLean = 0.f;
	int32 SoilHollow = -2;
	TArray<FVector2D> PetalPath[6];
	TArray<FVector> PetalWas;
	/** Which thing in the cabin the worker is looking at (index, or -1). */
	int32 Looking() const;
	FVector CabPos = FVector::ZeroVector, CabV = FVector::ZeroVector, MoveFrom = FVector::ZeroVector;
	float CabYaw = 0.f, CabPitch = 0.f, MoveT = 1.f;
	bool bHelmet = false, bCabinDark = false;
	/** What is drawn: 1 the cockpit from inside, 2 the hull from outside. */
	void Show(int32 V) { if (View != V) SetView(V); }
	FVector FootPos = FVector::ZeroVector, FootV = FVector::ZeroVector;
	float FootYaw = 0.f, FootPitch = 0.f, FootVz = 0.f, Step = 0.f, Reach = 0.f, SeatA = 0.f;
	bool bFootGround = true;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CabinParts;
	/** The tail is the stern: six petals, each one unbroken skin, wrung together into a point. They unwring, then every one bends
	    outward in its own plane about a hinge on its outer skin; the lowest lies down as the ramp. Neighbours can never meet. */
	static FVector WheelOutPivot();
	void BuildPetals();
	void Petals();
	struct FPetalVert { FVector P, N; float U; FVector2D UV; };
	TArray<FPetalVert> PV;
	TArray<struct FProcMeshTangent> PetTan;
	UPROPERTY(Transient) TArray<TObjectPtr<class UProceduralMeshComponent>> Petal;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Hatch;
	float HatchA = 0.f, StepUp = 0.f, PetalT = -1.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WheelIn;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> WheelOut;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Pane;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Seat;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Yoke;
	UPROPERTY(Transient) TObjectPtr<UTextRenderComponent> Gauge;
	UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Torch;
	void Say(const FString& S) { Note = S; NoteTime = 5.f; }
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Cam;
	struct FArm { UStaticMeshComponent* PalmC = nullptr; UStaticMeshComponent* Fing[6]; UStaticMeshComponent* FA[6]; UStaticMeshComponent* FB[6]; UStaticMeshComponent* WA[2]; UStaticMeshComponent* WB[2]; UStaticMeshComponent* Hand = nullptr; UStaticMeshComponent* Drum = nullptr; UStaticMeshComponent* A[2]; UStaticMeshComponent* B[2]; FVector Shoulder, A0[2], B0[2]; float Side = 1.f, Push = 0.f; FVector Palm, PalmV; };
	FArm Arm[2];
	/** Everything of the limb beyond the arm: palm, fingers, rams. */
	TArray<UStaticMeshComponent*> LimbParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shoe;
	struct FRoll { UStaticMeshComponent* SA = nullptr; UStaticMeshComponent* SB = nullptr; UStaticMeshComponent* Arm = nullptr; UStaticMeshComponent* Wheel = nullptr; float A = 0.f, Spin = 0.f; };
	FRoll Roller[2];   // rear wheels
	void Rollers(float Dt);
	struct FClod { FVector P, V; float Life = 0.f, Size = 0.1f; FRotator R, W; };
	TArray<FClod> Dirt;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Nose;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cabin;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> DirtPool;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> CabinLights;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> HullLights;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> NoseLight;
	UPROPERTY(Transient) TObjectPtr<USoundWaveProcedural> Wave;
	TWeakObjectPtr<AOWEarthWorld> World;
	float BootD = 0.f, BootS = 1.f;
	bool bNoseWas = false;
	float ShedT = 0.f;
	friend class AOWEarthshipHUD;
	UPROPERTY(Transient) TObjectPtr<class AOWMars> Mars;   // the whole planet, on M
	FOWDrillSynth Synth;
	FVector Helm = FVector::ZeroVector, CamAt = FVector::ZeroVector, CamLook = FVector::ZeroVector;
	float Speed = 0.f, Vz = 0.f, YawRate = 0.f, Power = 0.f, Phase = 0.f, Strain = 0.f, Jolt = 0.f, LookYaw = 0.f, LookPitch = 0.f, Idle = 0.f, Dist = 2100.f, Depth = 0.f, Roll = 0.f;
	bool bStart = false;
	float Feeling = 0.f;
	bool bSoil = false, bFirst = false, bWoke = false;
	/** Cockpit view, kept for later: you are the animal, not its passenger. */
	UPROPERTY(EditAnywhere, Category = "Earthship") bool bAllowCockpit = false;
	float Burst = 0.f;
	bool bCockpit = false;
public:
	/** 0 the animal's own head (default), 1 cockpit, 2 from outside. */
	UFUNCTION(BlueprintCallable, Category = "Earthship") void SetView(int32 V) { bCockpit = V == 1; SetFirst(V == 1); View = V; }   // 1 at the helm, 2 from outside, 3 on foot: everything there is
	UPROPERTY(BlueprintReadWrite, Category = "Earthship") bool bDebugFreeze = false;
	UPROPERTY(BlueprintReadOnly, Category = "Earthship") int32 View = 0;
private:
};

UCLASS()
class UE5GAME_API AOWEarthshipHUD : public AHUD { GENERATED_BODY() public: virtual void DrawHUD() override; };

UCLASS()
class UE5GAME_API AOWEarthshipGameMode : public AGameModeBase { GENERATED_BODY() public: AOWEarthshipGameMode(); };

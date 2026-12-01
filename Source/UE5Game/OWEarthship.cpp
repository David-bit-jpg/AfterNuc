#include "OWEarthship.h"
#include "OWMars.h"
#include "OWMarsLand.h"
#include "OWEarthWorld.h"
#include "OWMoleman.h"
#include "OWEarthshipJoints.inl"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
	// Blender metres (x, y, z) -> centimetres here; y is mirrored.
	FVector B2U(float X, float Y, float Z) { return FVector(X, -Y, Z) * 100.f; }
	constexpr float Mid = 235.f;      // height of the hull's axis above its belly line
	constexpr float Face = 15.f, Side = 205.f;   // m2
	const FVector EyeAt(392.f, 0.f, 325.f);   // on the head, between your own hands
	const FVector SeatAt(292.f, 0.f, 272.f);  // in the cockpit, at the round eye
}

// surf(-5.35, -0.35) in earthship_concept.py and the outward direction there (it is printed as the part's pivot, too).
FVector AOWEarthship::WheelOutPivot() { return B2U(-5.35f, 1.8339f, 1.7098f); }

AOWEarthship::AOWEarthship()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(RootComponent);
	Cam->SetUsingAbsoluteLocation(true);
	Cam->SetUsingAbsoluteRotation(true);
	Cam->SetFieldOfView(72.f);
}

UStaticMeshComponent* AOWEarthship::Part(const TCHAR* N, FVector At)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Earth/Mesh/SM_ES_%s.SM_ES_%s"), N, N)));
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocation(At);
	C->RegisterComponent();
	Keep.Add(C);
	return C;
}

void AOWEarthship::BeginPlay()
{
	Super::BeginPlay();
	for (const TCHAR* C : { TEXT("r.ScreenPercentage 100"), TEXT("r.AntiAliasingMethod 4"), TEXT("r.MotionBlurQuality 2"), TEXT("r.Ortho.AllowNearPlaneCorrection 1") }) UKismetSystemLibrary::ExecuteConsoleCommand(this, C, nullptr);
	for (TActorIterator<AOWEarthWorld> It(GetWorld()); It; ++It) { World = *It; break; }
	Body = Part(TEXT("body"), FVector::ZeroVector);
	Nose = Part(TEXT("nose"), B2U(7.35f, 0, 2.07f));
	Cabin = Part(TEXT("cabin"), FVector::ZeroVector);
	BuildPetals();
	Hatch = Part(TEXT("hatch"), B2U(-5.83f, 0.60f, 2.36f));
	WheelIn = Part(TEXT("rampwheelin"), B2U(-5.812f, 0, 2.36f));
	WheelIn->AttachToComponent(Hatch, FAttachmentTransformRules::KeepRelativeTransform);
	WheelIn->SetRelativeLocation(B2U(-5.812f, 0, 2.36f) - B2U(-5.83f, 0.60f, 2.36f));
	WheelOut = Part(TEXT("rampwheelout"), WheelOutPivot());
	Seat = Part(TEXT("seat"), B2U(2.63f, 0, 1.41f));
	Yoke = Part(TEXT("helm"), B2U(3.43f, 0, 2.01f));
	Pane = Part(TEXT("eyepane"), B2U(4.36f, 0, 2.53f));
	Pane->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_XGlass_v1.M_ES_XGlass_v1")));
	Pane->SetRenderCustomDepth(true);
	Pane->SetCastShadow(false);
	CabinParts = { Cabin, Hatch, WheelIn, Seat, Yoke, Pane };
	for (auto& C : CabinParts) C->SetVisibility(false);
	Gauge = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
	Gauge->SetupAttachment(RootComponent);
	Gauge->SetRelativeLocationAndRotation(FVector(363.4f, 0, 197.6f), FRotator(53.f, 180.f, 0));
	Gauge->SetHorizontalAlignment(EHTA_Center); Gauge->SetVerticalAlignment(EVRTA_TextCenter);
	Gauge->SetWorldSize(2.7f); Gauge->SetTextRenderColor(FColor(255, 190, 90));
	Gauge->RegisterComponent(); Keep.Add(Gauge); Gauge->SetText(FText::GetEmpty());   // the figures are on the depth gauge now
	Torch = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
	Torch->SetupAttachment(Cam); Torch->SetRelativeLocation(FVector(6, 4, 9));
	Torch->SetIntensityUnits(ELightUnits::Unitless); Torch->SetIntensity(34000.f); Torch->SetAttenuationRadius(2600.f); Torch->SetOuterConeAngle(34.f); Torch->SetInnerConeAngle(10.f); Torch->SetLightColor(FLinearColor(1.f, 0.88f, 0.66f));
	Torch->RegisterComponent(); Torch->SetVisibility(false); Keep.Add(Torch);
	if (World.IsValid())   // the nose as the glass shows it: the same feelers, moving the same
		if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(World->Ghost(Nose, FLinearColor(0.1f, 1.f, 0.8f), 1500.f, true)->GetMaterial(0))) { M->SetScalarParameterValue(TEXT("Sway"), 1.f); Living.Add(M); }
	// Pivots are printed by earthship_export.py (Art/Earthship/export/earthship.json).
	FVector A0[2][2], B0[2][2];
	for (int32 k = 0; k < 2; ++k) for (int32 j = 0; j < 2; ++j) { const float Sy = k ? -1.f : 1.f; A0[k][j] = B2U(ESJ::RamA[j].X, Sy * ESJ::RamA[j].Y, ESJ::RamA[j].Z); B0[k][j] = B2U(ESJ::RamB[j].X, Sy * ESJ::RamB[j].Y, ESJ::RamB[j].Z); }
	for (int32 k = 0; k < 2; ++k)
	{
		const TCHAR* S = k ? TEXT("R") : TEXT("L");
		Arm[k].Side = k ? 1.f : -1.f;   // the left hand is at -Y here
		Arm[k].Shoulder = B2U(ESJ::Shoulder.X, (k ? -1 : 1) * ESJ::Shoulder.Y, ESJ::Shoulder.Z);
		Arm[k].Hand = Part(*FString::Printf(TEXT("hand%s"), S), Arm[k].Shoulder);
		Arm[k].Drum = Part(*FString::Printf(TEXT("shoulder%s"), S), Arm[k].Shoulder);
		if (World.IsValid()) World->Ghost(Arm[k].Hand, FLinearColor(0.75f, 0.5f, 0.2f), 1500.f, true);
		for (int32 j = 0; j < 2; ++j)
		{
			Arm[k].A0[j] = A0[k][j]; Arm[k].B0[j] = B0[k][j];
			Arm[k].A[j] = Part(*FString::Printf(TEXT("piston%s%da"), S, j), A0[k][j]);
			Arm[k].B[j] = Part(*FString::Printf(TEXT("piston%s%db"), S, j), B0[k][j]);
		}
	}
	for (int32 k = 0; k < 2; ++k)
	{
		Roller[k].Arm = Part(k ? TEXT("swingR") : TEXT("swingL"), B2U(-2.95f, k ? -2.24f : 2.24f, 1.10f));
		Roller[k].Wheel = Part(k ? TEXT("rollR") : TEXT("rollL"), B2U(-4.0f, k ? -2.54f : 2.54f, 0.70f));
	}
	for (int32 k = 0; k < 2; ++k)
	{
		FArm& A = Arm[k];
		auto More = [&](const TCHAR* N, float S) { UStaticMeshComponent* C = Part(N, FVector::ZeroVector); C->SetRelativeScale3D(FVector(S)); LimbParts.Add(C); return C; };
		A.PalmC = More(k ? TEXT("palmR") : TEXT("palmL"), 1.f);
		for (int32 i = 0; i < 6; ++i) { const float S = ESJ::Finger[i].S; A.Fing[i] = More(TEXT("finger"), S); A.FA[i] = More(TEXT("frama"), S); A.FB[i] = More(TEXT("framb"), S); if (World.IsValid()) World->Ghost(A.Fing[i], FLinearColor(0.75f, 0.5f, 0.2f), 1500.f, true); }
		for (int32 i = 0; i < 2; ++i) { A.WA[i] = More(TEXT("wrama"), 1.f); A.WB[i] = More(TEXT("wramb"), 1.f); }
		if (World.IsValid()) World->Ghost(A.PalmC, FLinearColor(0.75f, 0.5f, 0.2f), 1500.f, true);
		Roller[k].SA = Part(TEXT("shocka"), FVector::ZeroVector); Roller[k].SB = Part(TEXT("shockb"), FVector::ZeroVector);
	}
	BuildSense();
	if (World.IsValid()) BuildModules();
	for (int32 k = 0; k < 6; ++k) Shoe.Add(Part(TEXT("proot"), FVector::ZeroVector));
	// What a person bumps into.
	auto Hard = [&](UStaticMeshComponent* K) { K->SetCollisionProfileName(TEXT("BlockAllDynamic")); K->SetCollisionEnabled(ECollisionEnabled::QueryOnly); return K; };
	for (const TCHAR* N : { TEXT("colcabin"), TEXT("colbody") }) { UStaticMeshComponent* K = Hard(Part(N, FVector::ZeroVector)); K->SetVisibility(false); K->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase, 80.f)); }
	for (int32 k = 0; k < 2; ++k) { Hard(Arm[k].Hand); Hard(Arm[k].Drum); Hard(Arm[k].PalmC); for (auto* C : Arm[k].Fing) Hard(C); Hard(Roller[k].Arm); Hard(Roller[k].Wheel); }
	Body->SetCastHiddenShadow(true);   // the cabin is dark inside even when the hull round it is not drawn
	{
		FActorSpawnParameters Sp; Sp.Owner = this; Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Man = GetWorld()->SpawnActor<AOWMoleman>(AOWMoleman::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, Sp);
	}
	auto Pt = [&](FVector At, FLinearColor C, float I, float R) { UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient); P->SetupAttachment(RootComponent); P->SetRelativeLocation(At); P->SetIntensityUnits(ELightUnits::Unitless); P->SetIntensity(I); P->SetAttenuationRadius(R); P->SetLightColor(C); P->SetCastShadows(false); P->RegisterComponent(); Keep.Add(P); return P; };
	for (const float s : { -1.f, 1.f })
	{
		for (const float x : { 235.f, 85.f, -75.f, -235.f }) HullLights.Add(Pt(FVector(x, s * 275.f, 300.f), FLinearColor(1.f, 0.52f, 0.2f), 5000.f, 900.f));
		USpotLightComponent* L = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		L->SetupAttachment(RootComponent);
		L->SetRelativeLocationAndRotation(FVector(590, s * 120, 330), FRotator(-10, s * 9, 0));
		L->SetIntensityUnits(ELightUnits::Unitless); L->SetIntensity(260000.f); L->SetAttenuationRadius(4500.f); L->SetOuterConeAngle(40.f); L->SetInnerConeAngle(14.f);
		L->SetLightColor(FLinearColor(1.f, 0.84f, 0.6f)); L->SetVolumetricScatteringIntensity(0.5f); L->SetCastShadows(s > 0);
		L->RegisterComponent();
		Keep.Add(L);
		Lamps.Add(L);
		HullLights.Add(Pt(FVector(-600, s * 95, 400), FLinearColor(1.f, 0.66f, 0.36f), 4200.f, 700.f));
	}
	// A faint work light over the back, so the ship can be read in the dark behind the chase camera.
	HullLights.Add(Pt(FVector(-700, 0, 720), FLinearColor(1.f, 0.66f, 0.42f), 70000.f, 3200.f));
	for (const float s : { -1.f, 1.f }) HullLights.Add(Pt(FVector(300, s * 430, 120), FLinearColor(1.f, 0.62f, 0.36f), 15000.f, 1700.f));
	NoseLight = Pt(FVector(820, 0, 205), FLinearColor(0.12f, 0.95f, 0.8f), 6000.f, 1500.f);
	// One row of shaded lamps down each side: warm white, soft, nothing that glitters.
	for (const float x : { -520.f, -400.f, -260.f, -130.f, 0.f, 135.f, 270.f }) { UPointLightComponent* P = Pt(FVector(x, 0, 345), FLinearColor(1.f, 0.80f, 0.58f), 1500.f, 330.f); P->SetSourceRadius(22.f); P->SetSpecularScale(0.25f); P->SetCastShadows(x == -400.f || x == 0.f); CabinLights.Add(P); }
	CabinLights.Add(Pt(FVector(352, 0, 225), FLinearColor(1.f, 0.68f, 0.36f), 220.f, 120.f));
	CabinLights.Add(Pt(FVector(405, 0, 262), FLinearColor(0.12f, 0.9f, 0.7f), 160.f, 180.f));
	for (auto& L : CabinLights) L->SetVisibility(false);
	DirtPool = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	DirtPool->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Mars/Mesh/SM_MARS_clod0.SM_MARS_clod0")));
	DirtPool->SetMobility(EComponentMobility::Movable);
	DirtPool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DirtPool->SetUsingAbsoluteLocation(true); DirtPool->SetUsingAbsoluteRotation(true); DirtPool->SetUsingAbsoluteScale(true);
	DirtPool->SetupAttachment(RootComponent);
	DirtPool->RegisterComponent();
	DirtPool->SetBoundsScale(50.f);
	Dirt.SetNum(1300);
	TArray<FTransform> T; T.Init(FTransform(FQuat::Identity, FVector(0, 0, -900000), FVector(0.0001f)), Dirt.Num());
	DirtPool->AddInstances(T, false, true);
	Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(FOWDrillSynth::Rate); Wave->NumChannels = 1; Wave->Duration = INDEFINITELY_LOOPING_DURATION; Wave->SoundGroup = SOUNDGROUP_Default; Wave->bLooping = false;
	UGameplayStatics::SpawnSound2D(this, Wave, 0.7f);
	for (int32 i = 0; i < Nose->GetNumMaterials(); ++i) { UMaterialInstanceDynamic* M = Nose->CreateDynamicMaterialInstance(i); M->SetScalarParameterValue(TEXT("Sway"), 1.f); Living.Add(M); }
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
	{
		const FString N = Body->GetMaterial(i) ? Body->GetMaterial(i)->GetName() : FString();
		if (N.Contains(TEXT("baked"))) { UMaterialInstanceDynamic* M = Body->CreateDynamicMaterialInstance(i); M->SetScalarParameterValue(TEXT("Sway"), 0.f); Living.Add(M); }
		else if (N.Contains(TEXT("warm"))) Panes = Body->CreateDynamicMaterialInstance(i);
	}
	Body->SetBoundsScale(1.15f);
	for (auto& L : HullLights) HullGlow.Add(L->Intensity);
	bStart = true;
}

void AOWEarthship::SetFirst(bool b)
{
	bFirst = b;
	Body->SetVisibility(!b);
	for (FArm& A : Arm) { A.Drum->SetVisibility(!b); for (int32 j = 0; j < 2; ++j) { A.A[j]->SetVisibility(!b); A.B[j]->SetVisibility(!b); } }
	for (auto& C : CabinParts) C->SetVisibility(b && bCockpit);
	Gauge->SetVisibility(b && bCockpit);
	for (FArm& A : Arm) A.Hand->SetVisibility(!(b && bCockpit));
	for (auto* C : LimbParts) C->SetVisibility(!(b && bCockpit));
	for (auto& C : Shoe) C->SetVisibility(!b);
	Nose->SetVisibility(!(b && bCockpit));
	for (auto& L : CabinLights) L->SetVisibility(b && bCockpit);
	WheelOut->SetVisibility(!b);
	for (FRoll& K : Roller) { K.Arm->SetVisibility(!b); K.Wheel->SetVisibility(!b); K.SA->SetVisibility(!b); K.SB->SetVisibility(!b); }
	CamAt = FVector::ZeroVector;
	if (Crew == ECrew::Seat) Cam->SetFieldOfView(b ? (bCockpit ? 88.f : 98.f) : 72.f);
}

void AOWEarthship::Feel()
{
	World->Feel(GetActorTransform().TransformPosition(FVector(760, 0, 207)), 7500.f);
	Synth.Knock = 0.25f;
}

void AOWEarthship::Move(float Dt)
{
	const FTransform T = GetActorTransform();
	FRotator R = T.Rotator();
	FVector L = T.GetLocation();
	const FVector C = T.TransformPosition(FVector(60, 0, Mid));
	const float G = AOWEarthWorld::H(C.X, C.Y);
	const bool bWas = bSoil;
	bSoil = World->Solid(C);
	const bool bTailIn = World->Solid(T.TransformPosition(FVector(-600, 0, Mid)));
	const bool bEmerge = !bSoil && bWas && bTailIn && R.Pitch > 2.f;
	if (bEmerge) bSoil = true;
	const FVector NoseP = T.TransformPosition(FVector(760, 0, 200)); const bool bNoseIn = World->Solid(NoseP);
	if (ShedT > 0.f)
	{
		ShedT -= Dt; const float K = FMath::Clamp(ShedT / 3.2f, 0.f, 1.f);
		for (int32 n = FMath::RoundToInt(K * 3.f + FMath::FRand()); n > 0; --n)
		{
			const float X = FMath::FRandRange(-650.f, 700.f), A = FMath::FRandRange(-1.2f, 1.2f); const FVector P = T.TransformPosition(FVector(X, FMath::Sin(A) * 225.f, Mid + FMath::Cos(A) * 215.f));
			if (!World->Solid(P)) World->Dust(P, T.GetUnitAxis(EAxis::Y) * FMath::Sin(A) * 60.f + FVector(0, 0, -140.f), FMath::FRandRange(60.f, 130.f), 0.30f * K);
		}
		for (int32 i = 0, n = 0; i < Dirt.Num() && n < (FMath::FRand() < K * 0.7f ? 1 : 0); ++i) if (Dirt[i].Life <= 0.f)
		{
			++n; FClod& D = Dirt[i]; const float X = FMath::FRandRange(-600.f, 650.f), A = FMath::FRandRange(-1.3f, 1.3f);
			D.P = T.TransformPosition(FVector(X, FMath::Sin(A) * 230.f, Mid + FMath::Cos(A) * 220.f)); D.V = T.GetUnitAxis(EAxis::Y) * FMath::Sin(A) * 90.f + T.GetUnitAxis(EAxis::X) * Speed * 50.f;
			D.Size = FMath::Lerp(0.05f, 0.4f, FMath::Pow(FMath::FRand(), 3.f)); D.Life = FMath::FRandRange(15.f, 40.f); D.R = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0); D.W = FRotator(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-200.f, 200.f), 0);
		}
	}
	const bool bBroke = bNoseWas != bNoseIn; bNoseWas = bNoseIn;
	if (bBroke && FMath::Abs(AOWEarthWorld::H(NoseP.X, NoseP.Y) - NoseP.Z) < 500.f) { const FVector Np = NoseP; World->Breach(FVector(Np.X, Np.Y, AOWEarthWorld::H(Np.X, Np.Y)), 270.f, bSoil ? 55.f : 45.f);
		for (int32 i = 0, n = 0; i < Dirt.Num() && n < 220; ++i) if (Dirt[i].Life <= 0.f)
		{
			++n; FClod& D = Dirt[i]; const float A = FMath::FRand() * 2 * PI, Q = FMath::FRandRange(60.f, 300.f);
			D.P = FVector(Np.X + FMath::Cos(A) * Q, Np.Y + FMath::Sin(A) * Q, G + FMath::FRandRange(0.f, 60.f));
			D.V = FVector(FMath::Cos(A), FMath::Sin(A), 0) * FMath::FRandRange(60.f, 420.f) + FVector(0, 0, FMath::FRandRange(180.f, 620.f)) + T.GetUnitAxis(EAxis::X) * Speed * 40.f;
			D.Size = FMath::Lerp(0.06f, 0.9f, FMath::Pow(FMath::FRand(), 4.f)); D.Life = FMath::FRandRange(20.f, 60.f);
			D.R = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0); D.W = FRotator(FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f));
		}
		// a ring of dust running out along the ground, a column thrown up the way it is going, and a haze that hangs
		for (int32 i = 0; i < 44; ++i) { const float A = 2 * PI * i / 44 + FMath::FRandRange(-0.1f, 0.1f), Sp = FMath::FRandRange(260.f, 620.f); World->Dust(FVector(Np.X, Np.Y, G + 25) + FVector(FMath::Cos(A), FMath::Sin(A), 0) * 120.f, FVector(FMath::Cos(A) * Sp, FMath::Sin(A) * Sp, FMath::FRandRange(10.f, 70.f)), FMath::FRandRange(140.f, 300.f), 0.36f); }
		for (int32 i = 0; i < 18; ++i) World->Dust(FVector(Np.X, Np.Y, G + 40) + FMath::VRand() * 120.f, T.GetUnitAxis(EAxis::X) * FMath::FRandRange(80.f, 380.f) + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(220.f, 560.f)), FMath::FRandRange(160.f, 360.f), 0.42f);
		for (int32 i = 0; i < 10; ++i) World->Dust(FVector(Np.X, Np.Y, G + 120) + FMath::VRand() * 260.f, FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), 25.f), FMath::FRandRange(380.f, 620.f), 0.16f);
		ShedT = 3.2f;
		Jolt = FMath::Max(Jolt, 0.5f); }
	Depth = (G - C.Z) / 100.f;
	Power = FMath::FInterpTo(Power, Helm.X, Dt, 1.6f);
	const FVector NoseAt = T.TransformPosition(FVector(760, 0, 200));
	const bool bNose = World->Solid(NoseAt);
	const bool bDive = Helm.Z < -0.1f && Helm.X > 0.1f;
	const float Surge = 0.72f + 0.56f * FMath::Max(Arm[0].Push, Arm[1].Push);   // it moves in strokes, like the animal
	if (bSoil || bDive || (bNose && R.Pitch < -4.f && Power > 0.1f))
	{
		const FSoilLayer& Ly = World->LayerAt(C);
		const FBurrowMachine& Mc = World->Machine;
		const double Sv = OWSoil3::VerticalPressure(Ly, 4.6, Mc.K, FMath::Max(0.f, Depth)), S = OWSoil3::Strength(Ly, Sv, Mc.K), Sr = OWSoil3::Remoulded(Ly, S);
		const float Want = FMath::Sign(Power) * OWSoil3::Advance(PowerMW * (1.f + 0.8f * Burst) * 1e6 * FMath::Abs(Power), Mc.Eta, Ly, Face, Side, Sr, Mc.Cd) * (Power < 0 ? 0.35f : 1.f) * Surge;
		Speed = FMath::FInterpTo(Speed, Want, Dt, 2.2f);
		Strain = FMath::FInterpTo(Strain, FMath::Abs(Power) * (0.45f + 0.2f * float(Ly.Energy / 1e6)), Dt, 3.f);
		const float Turn = FMath::Min(1.f, 0.25f + FMath::Abs(Speed) / 3.f);
		R.Pitch = FMath::FInterpConstantTo(R.Pitch, Helm.Z * 34.f, Dt, 20.f * Turn);
		if (bEmerge) R.Pitch = FMath::FInterpTo(R.Pitch, 4.f, Dt, 1.6f * FMath::Clamp(float(C.Z - G) / 180.f, 0.f, 1.f));
		YawRate = FMath::FInterpTo(YawRate, Helm.Y * 26.f * Turn, Dt, 2.f);
		L += R.Vector() * Speed * 100.f * Dt;
		L.Z += OWSoil3::Drift(Ly, 190.0, 260000.0, Side, FMath::Abs(Power) > 0.05f ? Sr : S) * 100.f * Dt * (bSoil ? 1.f : 0.f);
		Vz = R.Vector().Z * Speed * 100.f;
		if (!bWas && bSoil && L.Z < G - 400.f) { Jolt = FMath::Max(Jolt, 0.6f); }
	}
	else
	{
		const float Fl = World->FloorAt(C);
		if (bWas && Vz > 250.f) Say(TEXT("The earth lets go of you."));
		if (bWas) { Wp = 0.f; Wr = 0.f; }
		Strain = FMath::FInterpTo(Strain, 0.f, Dt, 3.f);
		const float Fall = Vz;
		// Going deeper into soft ground costs speed (the hull pushes earth ahead of it), and so does a slope.
		const float Drag = 1.f / (1.f + 2.2f * Sink), Hill = FMath::Clamp(1.f - 0.016f * R.Pitch * FMath::Sign(Helm.X), 0.35f, 1.25f);
		Speed = FMath::FInterpTo(Speed, bStand ? (bNose && Power > 0.f && World->HollowAt(C) != INDEX_NONE ? 2.2f : Helm.X * (5.4f + 3.f * Burst) * Surge * Drag * Hill) : Speed, Dt, bStand ? 2.0f : 0.f);
		YawRate = FMath::FInterpTo(YawRate, bStand ? Helm.Y * 24.f * FMath::Min(1.f, 0.3f + FMath::Abs(Speed) / 3.f) : 0.f, Dt, 3.f);
		L += FRotator(0, R.Yaw, 0).Vector() * Speed * 100.f * Dt;
		if (Fl > -1e5f) Sink = FMath::FInterpTo(Sink, Ground(L, R, Dt), Dt, 6.f);
		else { Vz -= 371.f * Dt; L.Z += Vz * Dt; }
		if (Fall < -420.f && Vz > Fall + 260.f)
		{
			Jolt = FMath::Min(3.f, -Fall / 420.f); Synth.Knock = 1.f;
			for (int32 i = 0, n = 0; i < Dirt.Num() && n < 300; ++i) if (Dirt[i].Life <= 0.f) { ++n; FClod& D = Dirt[i]; const float A = FMath::FRand() * 2 * PI; D.P = L + FVector(FMath::Cos(A) * FMath::FRandRange(200.f, 600.f), FMath::Sin(A) * 350.f, 30.f); D.V = FVector(FMath::Cos(A), FMath::Sin(A), 1.2f) * FMath::FRandRange(150.f, 700.f); D.Life = FMath::FRandRange(3.f, 9.f); D.Size = FMath::Lerp(0.08f, 0.7f, FMath::Pow(FMath::FRand(), 4.f)); }
		}
		Roll = R.Roll;
	}
	if (bSoil) bStand = false;
	R.Yaw += YawRate * Dt;
	if (bSoil) { Roll = FMath::FInterpTo(Roll, YawRate * 0.35f + (Arm[1].Push - Arm[0].Push) * 3.2f, Dt, 3.f); R.Roll = Roll; }
	const float Lim = 4000000.f;   // forty kilometres; the planet is laid out afresh beyond that
	L.X = FMath::Clamp(L.X, -Lim, Lim); L.Y = FMath::Clamp(L.Y, -Lim, Lim); L.Z = FMath::Max(L.Z, FMath::Min(-13000.0, double(AOWEarthWorld::H(L.X, L.Y)) - 13000.0));
	// Boulders: the claws work them apart; the flanks slide off.
	for (int32 i = 0; i < World->Rocks.Num(); ++i)
	{
		FEarthRock& K = World->Rocks[i];
		if (K.bGone || FVector::DistSquared(K.P, L) > FMath::Square(K.R + 1200.f)) continue;
		const FVector Q = FTransform(R, L).InverseTransformPosition(K.P) - FVector(0, 0, Mid);
		const float X = FMath::Clamp(Q.X, -500.f, 480.f);
		const FVector D = FVector(X, 0, 0) - Q;
		const float Di = D.Size(), Pen = K.R + 225.f - Di;
		const bool bAhead = Q.X > 420.f;
		if (bAhead && Pen > -160.f && Helm.X > 0.f)
		{
			K.Energy -= PowerMW * 1e6 * 0.6 * Dt;
			Speed = FMath::Min(Speed, 0.7f); Strain = FMath::FInterpTo(Strain, 1.3f, Dt, 4.f);
			if (FMath::FRand() < Dt * 5.f) { Jolt = FMath::Max(Jolt, 0.7f); Synth.Knock = 0.6f; }
			if (K.Energy <= 0) { World->HideRock(i); Say(TEXT("The claws split the boulder.")); Jolt = 1.6f; Synth.Knock = 1.f; continue; }
		}
		if (Pen > 0.f && Di > 1.f) L += FRotationMatrix(R).TransformVector(D / Di) * Pen * FMath::Min(1.f, Dt * 6.f);
	}
	// Stones on the desert: the hull (a capsule 4.6 m across and 12 m long) comes up against them and slides off.
	if (!bSoil)
		for (const AOWEarthWorld::FStone& K : World->Stones)
		{
			if (FVector::DistSquared(K.P, L) > FMath::Square(K.R + 1300.f)) continue;
			const FTransform Tr(R, L);
			const FVector Q = Tr.InverseTransformPosition(K.P) - FVector(0, 0, 190);
			const FVector D = FVector(FMath::Clamp(Q.X, -520.f, 640.f), 0, 0) - Q;
			const float Pen = K.R + 232.f - FVector2D(D.X, D.Y).Size();
			if (Pen <= 0.f || FMath::Abs(D.Z) > K.R + 230.f) continue;
			const FVector Wd = FVector(Tr.TransformVectorNoScale(FVector(D.X, D.Y, 0)).GetSafeNormal2D());
			const float Into = -FVector::DotProduct(FRotator(0, R.Yaw, 0).Vector() * FMath::Sign(Speed), Wd);
			L += Wd * Pen;
			if (Into > 0.2f)
			{
				if (FMath::Abs(Speed) * Into > 1.2f) { Jolt = FMath::Max(Jolt, FMath::Min(1.6f, FMath::Abs(Speed) * Into * 0.3f)); Synth.Knock = 0.7f; }
				Speed *= 1.f - Into;
			}
		}
	SetActorLocationAndRotation(L, R);
	const int32 Hw = World->HollowAt(C);
	if (Hw != INDEX_NONE && !World->Hollows[Hw].bSeen) { World->Hollows[Hw].bSeen = true; Say(FString::Printf(TEXT("The earth falls away. You've come into %s."), *World->Hollows[Hw].Name)); }
}

float AOWEarthship::Ground(FVector& L, FRotator& R, float Dt)
{
	if (!Contacts.Num())
	{
		// The belly follows the hull's profile (PROF in earthship_concept.py); the animal also stands on hands and rear wheels.
		const float X[] = { -560, -420, -280, -140, 0, 140, 280, 420, 560 }, Rd[] = { 166, 207, 222, 231, 231, 228, 216, 180, 128 };
		for (int32 i = 0; i < 9; ++i) for (int32 k = -1; k <= 1; ++k) Contacts.Add({ FVector(X[i], k * 0.52f * Rd[i], Mid - 0.82f * Rd[i] * (k ? 0.87f : 1.f)), k ? 1.15f : 1.7f, 88.f });
		for (const float s : { -1.f, 1.f }) { Contacts.Add({ FVector(505, s * 318, 22), 0.85f, 62.f }); Contacts.Add({ FVector(-400, s * 254, 12), 0.8f, 30.f }); }
	}
	// Bekker: p = k z^n, dry sand (k 1.53 MN/m^(n+2), n 1.1); ground already pressed pushes back at once (plastic set).
	constexpr float Mass = 260000.f, Ip = Mass * 15.5f, Ir = Mass * 3.0f, Kb = 1.53e6f, Nb = 1.1f, Cd = 1.5e5f;
	const FVector Com(35, 0, 190);
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt * 360.f), 2, 16);
	const float h = Dt / N;
	float Mean = 0.f, Ar = 0.f;
	const bool bTop = World->HollowAt(L + FVector(0, 0, 150)) == INDEX_NONE;
	for (int32 s = 0; s < N; ++s)
	{
		float F = 0.f, Tp = 0.f, Tr = 0.f;
		const FTransform T(R, L);
		Mean = Ar = 0.f;
		for (int32 c = 0; c < Contacts.Num(); ++c)
		{
			const FContact& K = Contacts[c];
			const FVector W = T.TransformPosition(K.P);
			const float G0 = bTop ? AOWEarthWorld::H(W.X, W.Y) : World->FloorAt(W + FVector(0, 0, 120));
			const float Z = (G0 - W.Z) / 100.f;   // how far below the untouched ground (m)
			const float Set = bTop ? FMath::Max(0.f, -World->Dep(W.X, W.Y) / 100.f) : 0.f;
			if (Z <= Set - 0.03f || Z <= 0.f) continue;
			const float Zm = FMath::Max(Z, Set);
			const float P = Kb * FMath::Pow(Zm, Nb) * (Z >= Set ? 1.f : 1.f - (Set - Z) / 0.03f);
			const FVector A = (K.P - Com) / 100.f;
			const float V = Vz / 100.f + Wp * A.X - Wr * A.Y;
			const float Fc = FMath::Clamp(P - V * Cd * FMath::Min(1.f, Z / 0.05f), 0.f, 4.0e6f) * K.Area;
			F += Fc; Tp += Fc * A.X; Tr -= Fc * A.Y;
			Mean += Z * K.Area; Ar += K.Area;
		}
		// The stroke itself: a push of one arm lifts that shoulder a little.
		Tr += (Arm[0].Push - Arm[1].Push) * 2.6e5f * (Ar > 0.f ? 1.f : 0.f);
		Vz += (F / Mass * 100.f - 371.f) * h;      // Mars: 3.71 m/s2
		Wp += Tp / Ip * h; Wr += Tr / Ir * h;
		const float Ad = Ar > 0.f ? 2.2f : 0.25f;
		Wp *= FMath::Exp(-Ad * h); Wr *= FMath::Exp(-Ad * 1.3f * h);
		Vz = FMath::Clamp(Vz, -3000.f, 140.f);
		L.Z += Vz * h;
		R.Pitch = FMath::Clamp(R.Pitch + FMath::RadiansToDegrees(Wp) * h, -55.f, 55.f);
		R.Roll = FMath::Clamp(R.Roll + FMath::RadiansToDegrees(Wr) * h, -40.f, 40.f);
		// Never right through: a hard stop well under the belly.
		const float Deepest = (bTop ? AOWEarthWorld::H(L.X, L.Y) : World->FloorAt(L + FVector(0, 0, 150))) - 170.f;
		if (L.Z < Deepest) { L.Z = Deepest; Vz = FMath::Max(Vz, 0.f); }
	}
	bStand = Ar > 0.f;
	if (bTop && bStand)
	{
		const FTransform T(R, L);
		// A place already pressed this deep is not pressed again until the ship has moved on a little: pressing is the costly part.
		static TArray<FVector> Was; if (Was.Num() != Contacts.Num()) Was.Init(FVector(1e9), Contacts.Num());
		for (int32 ci = 0; ci < Contacts.Num(); ++ci)
		{
			const FContact& K = Contacts[ci];
			const FVector W = T.TransformPosition(K.P);
			const float In = FMath::Min(95.f, float(AOWEarthWorld::H(W.X, W.Y) - W.Z));
			if (FVector::DistSquared2D(W, Was[ci]) < FMath::Square(K.R * 0.22f) && In < Was[ci].Z + 1.5f) continue;
			Was[ci] = FVector(W.X, W.Y, In);
			if (FMath::Abs(K.P.Y) > 200.f && K.P.X > 0.f) { if (FMath::Abs(Speed) < 0.3f) World->Stamp(W, 34.f, FMath::Min(In, 10.f)); }      // the paws mark the ground by the stroke, below
			else if (FMath::Abs(K.P.Y) > 200.f) { World->Tread(W, T.GetUnitAxis(EAxis::X), K.R, FMath::Max(In, 7.f)); if (FMath::Abs(Speed) > 0.4f && FMath::FRand() < 0.10f) World->Dust(W + FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), 12), T.GetUnitAxis(EAxis::X) * -60.f * Speed + FVector(0, 0, 60), 70.f, 0.28f); }
			else World->Stamp(W, K.R, In);
		}
		for (int32 k = 0; k < 2; ++k)   // each stroke: the paw is set down, drawn back, and leaves its print with the earth it moved behind it
		{
			static bool bDown[2] = { false, false };
			if (Arm[k].Push > 0.45f && !bDown[k])
			{
				bDown[k] = true;
				FVector W = T.TransformPosition(FVector(505, Arm[k].Side * 318, 22)); W.Z = AOWEarthWorld::H(W.X, W.Y);
				World->Paw(W, T.GetUnitAxis(EAxis::X) * (Speed >= 0.f ? -0.72f : 0.72f) + T.GetUnitAxis(EAxis::Y) * (Arm[k].Side * 0.70f), 66.f, 28.f);
				for (int32 n = 0; n < 5; ++n) World->Dust(W + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 15), T.GetUnitAxis(EAxis::X) * -140.f + FVector(0, 0, 70), 60.f, 0.25f);
			}
			if (Arm[k].Push < 0.12f) bDown[k] = false;
		}
	}
	return Ar > 0.f ? Mean / Ar : 0.f;
}

void AOWEarthship::Hands(float Dt)
{
	// One stroke: reach forward beside the snout, then turn the upper arm and sweep the palm out and back. Alternating.
	Phase += Dt * (FMath::Abs(Power) * (bSoil ? 0.62f : 0.8f) * (1.f + 0.6f * Burst) + 0.02f) * (bSoil ? 1.f - 0.25f * FMath::Min(1.f, Strain) : 1.f);
	const FTransform T = GetActorTransform();
	for (int32 k = 0; k < 2; ++k)
	{
		FArm& A = Arm[k];
		const float P = FMath::Fmod(Phase + k * 0.5f, 1.f);
		const float Pw = P < 0.58f ? FMath::SmoothStep(0.f, 0.58f, P) : 1.f - FMath::SmoothStep(0.58f, 1.f, P);   // 0 reaching, 1 swept back
		const float Am = FMath::Min(1.f, FMath::Abs(Power) * 1.4f);
		A.Push = P < 0.58f ? FMath::Sin(P / 0.58f * PI) * Am : 0.f;
		const float Q0 = 1.f - Am;   // how much it is at rest
		float Yaw = A.Side * FMath::Lerp(-11.f, 43.f, Pw) * Am + A.Side * (4.f + 1.2f * FMath::Sin(LifeT * 0.45f + k * 2.1f)) * Q0;
		float Twist = FMath::Lerp(16.f, -30.f, Pw) * Am + 1.4f * FMath::Sin(LifeT * 0.6f + k * 1.7f) * Q0;
		float Lift = (P >= 0.58f ? FMath::Sin((P - 0.58f) / 0.42f * PI) * 11.f : 0.f) * Am;

		const FVector Ax(0.30f, A.Side * 0.94f, 0.02f);   // the upper arm's own axis
		const FQuat Q = FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)) * FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(-A.Side * Lift)) * FQuat(Ax.GetSafeNormal(), FMath::DegreesToRadians(Twist * A.Side));
		A.Hand->SetRelativeRotation(Q);
		A.Drum->SetRelativeRotation(FQuat(Ax.GetSafeNormal(), FMath::DegreesToRadians(Twist * A.Side)));
		// Seen from inside the head the arms are carried a little closer.
		const FVector Carry = bFirst ? (bCockpit ? FVector(60.f, -A.Side * 85.f, 42.f) : FVector(125.f, -A.Side * 62.f, 62.f)) : FVector::ZeroVector;
		A.Hand->SetRelativeLocation(A.Shoulder + Carry);
		for (int32 j = 0; j < 2; ++j)
		{
			const FVector B = A.Shoulder + Q.RotateVector(A.B0[j] - A.Shoulder);
			const FQuat Aim = FQuat::FindBetweenVectors(A.B0[j] - A.A0[j], B - A.A0[j]);
			A.A[j]->SetRelativeRotation(Aim);
			A.B[j]->SetRelativeLocationAndRotation(B + Carry, Aim);
		}
		// Beyond the arm: the wrist turns on its pin, the fingers on theirs, and each is driven by a ram that can be seen doing it.
		const float G = (P < 0.58f ? FMath::Sin(P / 0.58f * PI) : -0.85f * FMath::Sin((P - 0.58f) / 0.42f * PI)) * Am;
		auto Ang = [](float g, float Lo, float Hi) { return FMath::DegreesToRadians(g > 0.f ? g * Hi : -g * Lo); };
		const float Sy = k ? -1.f : 1.f;   // the drawing is of the left limb
		auto M = [Sy](const FVector& V) { return B2U(V.X, V.Y * Sy, V.Z); };
		auto D = [Sy](const FVector& V) { return FVector(V.X, -V.Y * Sy, V.Z); };
		auto Aim = [](const FVector& From, const FVector& To, const FVector& Z) { return FRotationMatrix::MakeFromXZ(To - From, Z).ToQuat(); };
		const FVector W0 = M(ESJ::Wrist), PinW = A.Shoulder + Q.RotateVector(W0 - A.Shoulder) + Carry;
		// A turn about an axis, seen in a mirror, is a turn the other way about the mirrored axis: once for the engine's y, once more for the right hand.
		const FQuat Qw = Q * FQuat(D(ESJ::WristAxis).GetSafeNormal(), -Sy * Ang(G, ESJ::WristMin, ESJ::WristMax));
		A.PalmC->SetRelativeLocationAndRotation(PinW, Qw);
		const float Fa = Ang(G, ESJ::FingMin, ESJ::FingMax);
		for (int32 i = 0; i < 6; ++i)
		{
			const ESJ::FFrame& F = ESJ::Finger[i];
			const FQuat Seat0 = Qw * FRotationMatrix::MakeFromXZ(D(F.X), D(F.Z)).ToQuat();
			const FQuat R = Seat0 * FQuat(FVector(0, 1, 0), Fa);
			const FVector At = PinW + Qw.RotateVector(M(F.P) - W0);
			const FVector Tip = At + R.RotateVector(FVector(ESJ::Tip.X, 0, ESJ::Tip.Y)) * 100.f * F.S, Anc = At + Seat0.RotateVector(FVector(ESJ::Anc.X, 0, ESJ::Anc.Y)) * 100.f * F.S;
			const FVector Z = Seat0.GetAxisZ();
			A.Fing[i]->SetRelativeLocationAndRotation(At, R);
			A.FA[i]->SetRelativeLocationAndRotation(Anc, Aim(Anc, Tip, Z));
			A.FB[i]->SetRelativeLocationAndRotation(Tip, Aim(Tip, Anc, Z));
		}
		for (int32 i = 0; i < 2; ++i)
		{
			const FVector a = A.Shoulder + Carry + Q.RotateVector(M(ESJ::WristA[i]) - A.Shoulder), b = PinW + Qw.RotateVector(M(ESJ::WristB[i]) - W0), Z = Q.RotateVector(-D(ESJ::PalmN));
			A.WA[i]->SetRelativeLocationAndRotation(a, Aim(a, b, Z));
			A.WB[i]->SetRelativeLocationAndRotation(b, Aim(b, a, Z));
		}
		const FVector Palm = T.TransformPosition(A.Shoulder + Q.RotateVector(FVector(207, A.Side * 110, -41)));
		A.PalmV = Dt > 0.f && !A.Palm.IsZero() ? (Palm - A.Palm) / Dt : FVector::ZeroVector;
		A.Palm = Palm;
	}
}

void AOWEarthship::Rollers(float Dt)
{
	// The arms let the wheels follow the ground; the wheels roll over it. Limits: Tools/earthship_jointcheck.py goes to 20 degrees.
	const FTransform T = GetActorTransform();
	for (int32 k = 0; k < 2; ++k)
	{
		const float Sd = k ? 1.f : -1.f;
		FRoll& K = Roller[k];
		const FVector P(-295, Sd * 224, 110), D(-105, Sd * 30, -40);
		float Want = 0.f;
		if (!bSoil && World.IsValid())
		{
			const FVector W = T.TransformPosition(P + D), F = T.TransformPosition(P + D + FVector(0, 0, -68));
			const bool bTop = World->HollowAt(W + FVector(0, 0, 80)) == INDEX_NONE;
			const float G = bTop ? AOWEarthWorld::H(W.X, W.Y) + World->Dep(W.X, W.Y) : World->FloorAt(W + FVector(0, 0, 60));
			Want = FMath::Clamp(FMath::RadiansToDegrees(float(G - F.Z) / 105.f), -8.f, 19.f);
		}
		K.A = FMath::FInterpTo(K.A, Want, Dt, 9.f);
		const float V = Speed - Sd * FMath::DegreesToRadians(YawRate) * 2.54f;
		K.Spin = FMath::Fmod(K.Spin + V / 0.68f * Dt, 2.f * PI);
		const FQuat A(FVector(0, 1, 0), FMath::DegreesToRadians(K.A));
		K.Arm->SetRelativeRotation(A);
		const FVector SA = B2U(ESJ::ShockA.X, -Sd * ESJ::ShockA.Y, ESJ::ShockA.Z), SB = P + A.RotateVector(B2U(ESJ::ShockB.X, -Sd * ESJ::ShockB.Y, ESJ::ShockB.Z) - P);
		K.SA->SetRelativeLocationAndRotation(SA, FRotationMatrix::MakeFromXZ(SB - SA, FVector::UpVector).ToQuat());
		K.SB->SetRelativeLocationAndRotation(SB, FRotationMatrix::MakeFromXZ(SA - SB, FVector::UpVector).ToQuat());
		K.Wheel->SetRelativeLocationAndRotation(P + A.RotateVector(D), A * FQuat(FVector(0, 1, 0), K.Spin));
	}
}

void AOWEarthship::IdleLife(float Dt)
{
	LifeT += Dt;
	const bool bStill = FMath::Abs(Power) < 0.06f && FMath::Abs(Speed) < 0.35f;
	Rest = FMath::FInterpTo(Rest, bStill ? 1.f : 0.f, Dt, bStill ? 0.9f : 4.f);
	const bool bOpen = !bSoil && bStand;
	// Breath: slow when it rests, and you can hear and see it.
	const float Was = FMath::Sin(Breath);
	Breath += Dt * FMath::Lerp(2.6f, 1.15f, Rest);
	const float Br = FMath::Sin(Breath);
	// The hull itself never swells: every joint in it is cut to a clearance (Tools/earthship_joints.py).
	if (Rest > 0.5f && bOpen && Was < 0.35f && Br >= 0.35f && World.IsValid())
		for (const float s : { -1.f, 1.f }) for (int32 i = 0; i < 3; ++i) World->Dust(GetActorTransform().TransformPosition(FVector(-392, s * 70, 590)) + FMath::VRand() * 12.f, GetActorTransform().TransformVector(FVector(-120, 0, 150)) * FMath::FRandRange(0.5f, 1.f), 34.f, 0.30f);
	// Sniffing: bursts of quick twitches; the snout swings toward whatever it is.
	SniffIn -= Dt * (Rest > 0.5f ? 1.f : 0.25f);
	if (SniffIn <= 0.f) { SniffIn = FMath::FRandRange(3.5f, 9.f); Sniff = 1.f; }
	Sniff = FMath::Max(0.f, Sniff - Dt * 0.55f);
	const float Look = FMath::Sin(LifeT * 0.31f) * 0.6f + FMath::Sin(LifeT * 0.73f + 1.f) * 0.4f;
	// The nose itself is still; only its feelers move (sway in the material).
	// Tail: the wave is in the material; now and then the tip flicks.
	FlickIn -= Dt * Rest;
	if (FlickIn <= 0.f) { FlickIn = FMath::FRandRange(5.f, 12.f); Flick = 1.f; }
	Flick = FMath::Max(0.f, Flick - Dt * 0.8f);
	// Feelers draw in when the snout is being driven into earth.
	const float Curl = bSoil ? 0.35f + 0.4f * FMath::Abs(Power) : 0.f;
	for (UMaterialInstanceDynamic* M : Living)
	{
		M->SetScalarParameterValue(TEXT("Clock"), LifeT);
		M->SetScalarParameterValue(TEXT("Sniff"), Sniff);
		M->SetScalarParameterValue(TEXT("Curl"), Curl);
		M->SetScalarParameterValue(TEXT("Flick"), Flick);
	}
	// Lamps: dimmed and looking about; the windows live by fire, not by current.
	for (int32 i = 0; i < Lamps.Num(); ++i)
	{
		const float s = i ? 1.f : -1.f;
		Lamps[i]->SetIntensity(FMath::Lerp(260000.f, 95000.f + 12000.f * Br, Rest));
		Lamps[i]->SetRelativeRotation(FRotator(-10.f + Rest * 4.f * FMath::Sin(LifeT * 0.5f + i), s * 9.f + Rest * (Look * 16.f + s * 5.f * FMath::Sin(LifeT * 0.41f + i * 2.f)), 0));
	}
	auto Fire = [&](float Q) { return 0.86f + 0.10f * FMath::PerlinNoise1D(LifeT * 3.1f + Q * 17.f) + 0.12f * FMath::PerlinNoise1D(LifeT * 9.7f + Q * 5.f); };
	for (int32 i = 0; i < HullLights.Num(); ++i) HullLights[i]->SetIntensity(HullGlow[i] * Fire(i));
	if (Panes) { const float F = Fire(3.f); Panes->SetVectorParameterValue(TEXT("Glow"), FLinearColor(6.f, 2.6f, 0.75f) * F); }
	NoseLight->SetIntensity((9000.f + 5000.f * FMath::Sin(LifeT * FMath::Lerp(5.f, 1.4f, Rest))) * (1.f + 1.2f * Sniff));
}

void AOWEarthship::Clods(float Dt)
{
	const FTransform T = GetActorTransform();
	float Spawn[2] = { 0, 0 };
	int32 Where[2] = { 0, 0 };
	for (int32 k = 0; k < 2; ++k)
	{
		const FVector P = Arm[k].Palm;
		const float D = AOWEarthWorld::H(P.X, P.Y) - P.Z;
		const bool bIn = World->Solid(P) || (D > -190.f && D < 400.f);
		if (bIn && Arm[k].Push > 0.1f) { Spawn[k] = Arm[k].Push * 360.f * Dt + FMath::FRand(); Where[k] = D < 420.f ? 1 : 2; }
	}
	// Breaking in or out, the rim of the hole crumbles too.
	const float Rim = bSoil || GetActorRotation().Pitch < -5.f || Vz > 100.f ? (FMath::Abs(Depth) < 5.5f ? FMath::Abs(Speed) * 26.f * Dt + FMath::FRand() * 0.6f : 0.f) : 0.f;
	float RimN = Rim;
	const FVector V0 = T.GetRotation().GetForwardVector() * Speed * 100.f;
	for (int32 i = 0; i < Dirt.Num(); ++i)
	{
		FClod& D = Dirt[i];
		if (D.Life <= 0.f)
		{
			int32 k = FMath::FRand() < 0.5f ? 0 : 1;
			if (Spawn[k] < 1.f) k = 1 - k;
			if (Spawn[k] >= 1.f)
			{
				Spawn[k] -= 1.f;
				D.P = Arm[k].Palm + FVector(FMath::FRandRange(-110.f, 110.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-120.f, 110.f));
				const FVector Out = T.GetRotation().RotateVector(FVector(-0.75f, Arm[k].Side, Where[k] == 1 ? 0.75f : 0.25f)).GetSafeNormal();
				D.V = Out * FMath::FRandRange(80.f, Where[k] == 1 ? 780.f : 420.f) + (Arm[k].PalmV - V0) * 0.25f + (Where[k] == 1 ? V0 * 0.4f : FVector::ZeroVector);
				D.Size = FMath::Lerp(0.05f, 0.62f, FMath::Pow(FMath::FRand(), 5.f));
				D.Life = Where[k] == 1 ? FMath::FRandRange(25.f, 70.f) : FMath::FRandRange(1.2f, 3.5f);      // what is thrown out lies where it falls for a good while
			}
			else if (RimN >= 1.f)
			{
				RimN -= 1.f;
				const float A = FMath::FRand() * 2 * PI;
				const FVector Pt = T.TransformPosition(FVector(FMath::FRandRange(-100.f, 560.f), 0, Mid));
				D.P = FVector(Pt.X + FMath::Cos(A) * FMath::FRandRange(220.f, 420.f), Pt.Y + FMath::Sin(A) * FMath::FRandRange(220.f, 420.f), 0);
				D.P.Z = AOWEarthWorld::H(D.P.X, D.P.Y) + FMath::FRandRange(20.f, 140.f);
				D.V = FVector(FMath::Cos(A), FMath::Sin(A), FMath::FRandRange(0.3f, 1.8f)) * FMath::FRandRange(40.f, 320.f);
				D.Size = FMath::Lerp(0.10f, 1.35f, FMath::Pow(FMath::FRand(), 4.f));
				D.Life = FMath::FRandRange(6.f, 16.f);
			}
			else { if (D.Size > 0.f) { D.Size = 0.f; DirtPool->UpdateInstanceTransform(i, FTransform(FQuat::Identity, FVector(0, 0, -900000), FVector(0.0001f)), true, false, true); } continue; }
			D.R = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0); D.W = FRotator(FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f), FMath::FRandRange(-260.f, 260.f));
		}
		D.Life -= Dt;
		const float G = AOWEarthWorld::H(D.P.X, D.P.Y);
		const bool bUnder = D.P.Z < G - 160.f;
		D.V.Z -= (bUnder ? 220.f : 371.f) * Dt;
		if (bUnder) { D.V *= FMath::Exp(-1.1f * Dt); }
		D.P += D.V * Dt;
		if (!bUnder && D.P.Z < G + D.Size * 18.f && D.V.Z < 0.f)
		{
			// On the ground: it bounces, rolls a little and lies there until it sinks in.
			D.P.Z = G + D.Size * 18.f;
			const FVector N = AOWEarthWorld::Normal(D.P.X, D.P.Y);
			D.V = (D.V - N * FVector::DotProduct(D.V, N) * 1.18f) * 0.55f;
			D.W = D.W * 0.6f;
		}
		if (D.V.SizeSquared() > 100.f) D.R += D.W * Dt;
		const float S = D.Size * FMath::Clamp(D.Life * 1.2f, 0.f, 1.f);
		DirtPool->UpdateInstanceTransform(i, FTransform(D.R, D.Life > 0.f ? D.P : FVector(0, 0, -900000), FVector(FMath::Max(S, 0.0001f))), true, false, true);
	}
	DirtPool->MarkRenderStateDirty();
	// Dust: from each clawful, from under the moving belly, and where the ground is being broken open.
	auto At = [&](const FVector& Q) { return FVector(Q.X, Q.Y, AOWEarthWorld::H(Q.X, Q.Y) + 15.f); };
	for (int32 k = 0; k < 2; ++k)
	{
		const float Dp = AOWEarthWorld::H(Arm[k].Palm.X, Arm[k].Palm.Y) - Arm[k].Palm.Z;
		if (Arm[k].Push > 0.2f && Dp > -200.f && Dp < 350.f && FMath::FRand() < Dt * 16.f)
			World->Dust(At(Arm[k].Palm) + FMath::VRand() * 60.f, T.GetRotation().RotateVector(FVector(-160, Arm[k].Side * 130, 150)) * FMath::FRandRange(0.5f, 1.3f), 150.f, 0.40f);
	}
	if (bStand && !bSoil && FMath::Abs(Speed) > 0.6f && World->HollowAt(T.GetLocation() + FVector(0, 0, 150)) == INDEX_NONE && FMath::FRand() < Dt * 5.f * FMath::Abs(Speed))
		World->Dust(At(T.TransformPosition(FVector(FMath::FRandRange(-560.f, 300.f), (FMath::FRand() < 0.5f ? -1 : 1) * 200.f, 0))), FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), 45.f), 130.f, 0.22f);
	if (Depth > -2.2f && Depth < 3.4f && FMath::Abs(Speed) > 0.5f && (bSoil || GetActorRotation().Pitch < -8.f))
	{
		const FVector Q = T.TransformPosition(FVector(FMath::FRandRange(0.f, 560.f), FMath::FRandRange(-260.f, 260.f), Mid));
		if (FMath::FRand() < Dt * 26.f) World->Dust(At(Q), FVector(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(60.f, 220.f)), 210.f, 0.45f);
	}
	// Where it goes through the surface a crater stays, with the broken earth thrown up round it.
	if (Depth > -0.6f && Depth < 1.6f && (bSoil || bWasSoil) && FMath::Abs(Speed) > 0.4f)
		World->Stamp(T.TransformPosition(FVector(60, 0, Mid)), 235.f, 34.f + 22.f * FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * 3.f));
	bWasSoil = bSoil;
	// Swimming shallow, it leaves a ridge that does not go away.
	if (bSoil && Depth > 1.6f && Depth < 6.5f && FMath::Abs(Speed) > 0.3f)
		World->Raise(T.TransformPosition(FVector(380, 0, Mid)), 300.f, FMath::Square(1.f - (Depth - 1.6f) / 4.9f) * 30.f * FMath::Abs(Speed) * Dt);
	// The ground over a shallow ship rises, and stays risen for a while.
	const float Top = (Depth - 2.1f) * 100.f;
	const float Am = bSoil || Depth > -1.5f ? FMath::Clamp(1.f - Top / 520.f, 0.f, 1.f) * FMath::Clamp(FMath::Abs(Speed) / 2.f + 0.2f, 0.f, 1.f) : 0.f;
	World->Heave(T.TransformPosition(FVector(Depth > 1.5f ? 420 : 480, 0, Mid)), Depth > -0.5f ? Am : 0.f, 620.f, Dt);
	Synth.Motor = 0.12f + 0.55f * FMath::Abs(Power);
	Synth.Load = FMath::Min(1.f, Strain) * (0.35f + 0.65f * FMath::Max(Arm[0].Push, Arm[1].Push));
	Synth.Grit = bSoil ? 0.5f : 0.15f;
	if (Wave)
	{
		const int32 Want = FOWDrillSynth::Rate / 8 - Wave->GetAvailableAudioByteCount() / 2;
		if (Want > 0) { TArray<int16> Buf; Synth.Fill(Buf, FMath::Min(Want, FOWDrillSynth::Rate / 4)); Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * 2); }
	}
}

void AOWEarthship::Cameras(float Dt)
{
	const FTransform T = GetActorTransform();
	const float Ti = GetWorld()->GetTimeSeconds();
	Jolt = FMath::Max(0.f, Jolt - Dt * 2.4f);
	const float Sh = 0.35f * FMath::Min(1.2f, Strain) + 2.2f * Jolt;
	const FRotator Kick(FMath::Sin(Ti * 53.f) * Sh * 0.32f, FMath::Sin(Ti * 41.f) * Sh * 0.2f, FMath::Sin(Ti * 61.f) * Sh * 0.35f);
	if (bFirst)
	{
		const FVector At = T.TransformPosition((bCockpit ? SeatAt : EyeAt) + FVector(0, FMath::Sin(Ti * 37.f) * Sh, FMath::Sin(Ti * 47.f) * Sh));
		// The neck only goes so far; the head leans with each stroke.
		const float Off = FMath::Clamp(FMath::FindDeltaAngleDegrees(T.Rotator().Yaw, LookYaw), -100.f, 100.f);
		LookYaw = T.Rotator().Yaw + Off;
		const float HeadLean = (Arm[1].Push - Arm[0].Push) * 1.6f;
		Cam->SetWorldLocationAndRotation(At, (FRotator(LookPitch - 2.f + FMath::Max(Arm[0].Push, Arm[1].Push) * 0.8f, LookYaw + HeadLean, T.Rotator().Roll * 0.6f) + Kick).Quaternion());
		return;
	}
	const bool bDeep = Depth > 1.f;
	const float D = bDeep ? Dist * 0.8f : Dist * 1.1f, Up = bDeep ? 210.f : 260.f;
	const FRotator Orbit(LookPitch, LookYaw, 0);
	const FVector Pivot = T.TransformPosition(FVector(180, 0, Mid));
	const FVector Want = Pivot - Orbit.Vector() * D + FVector(0, 0, Up);
	const FVector Look = Pivot + T.GetRotation().GetForwardVector() * 260.f;
	if (CamAt.IsZero() || FVector::Dist(CamAt, Want) > 6000.f) { CamAt = Want; CamLook = Look; }
	CamAt = FMath::VInterpTo(CamAt, Want, Dt, 5.f);
	CamLook = FMath::VInterpTo(CamLook, Pivot + Orbit.Vector() * 500.f, Dt, 7.f);
	// While the ship is still breaking in or out the camera stays in the open air and watches; then it follows it down.
	const float G = AOWEarthWorld::H(CamAt.X, CamAt.Y);
	FVector At = CamAt;
	if (Depth < 4.5f && World->HollowAt(CamAt) == INDEX_NONE) At.Z = FMath::Max(At.Z, G + FMath::Max(0.f, World->Dep(CamAt.X, CamAt.Y)) + 260.f);      // never inside the swell
	Cam->SetWorldLocationAndRotation(At, ((CamLook - At).Rotation() + Kick * 0.6f).Quaternion());
}

void AOWEarthship::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!World.IsValid() || !World->Layers.Num()) return;
	Dt = FMath::Min(Dt, 0.05f);
	if (bStart) { bStart = false; Place(World->Home() + FVector(250, 0, 0), 0.f); }
	if (!Mars) Mars = GetWorld()->SpawnActor<AOWMars>();
	if (Mars && World->Land)
	{
		FMarsLand::Get().Where(Crew == ECrew::Foot ? FootPos : GetActorLocation(), Mars->ShipLat, Mars->ShipLon);
		// the season runs whether or not one looks at the map
		if (Mars->IsOpen()) World->Land->Ls = Mars->Ls; else { World->Land->Ls = FMath::Fmod(World->Land->Ls + Dt * 360.f / (Mars->YearHours * 3600.f), 360.f); Mars->Ls = World->Land->Ls; }
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController())) if (Mars && PC->WasInputKeyJustPressed(EKeys::M)) Mars->Open(!Mars->IsOpen());
	if (Mars && Mars->IsOpen()) return;   // looking at the map: everything else waits
	NoteTime -= Dt;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		auto Dn = [&](const FKey& K) { return PC->IsInputKeyDown(K) ? 1.f : 0.f; };
		// You are wired into its brain: you don't steer it, you move. It goes where you look, with its whole body.
		FVector2D In(Dn(EKeys::W) - Dn(EKeys::S), Dn(EKeys::D) - Dn(EKeys::A));
		float Rise = Dn(EKeys::SpaceBar) - FMath::Max(Dn(EKeys::LeftControl), Dn(EKeys::C));
		if (bTestHelm) { In = FVector2D(DebugHelm.X, DebugHelm.Y); Rise = DebugHelm.Z; }
		Burst = FMath::FInterpTo(Burst, In.Size() > 0.1 ? Dn(EKeys::LeftShift) : 0.f, Dt, 3.f);
		const float Th = FMath::Min(1.f, float(In.Size()));
		const float Want = LookYaw + FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X));
		const float Off = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, Want);
		// A long body: it turns while it goes, slowing when it has to come right round.
		Helm.X = Th * FMath::GetMappedRangeValueClamped(FVector2D(60, 160), FVector2D(1, 0.45), FMath::Abs(Off));
		Helm.Y = Th > 0.05f ? FMath::Clamp(Off / 28.f, -1.f, 1.f) : 0.f;
		const float ByLook = In.X > 0.1f && bSoil ? FMath::Clamp((LookPitch + 9.f) / 34.f, -1.f, 1.f) : 0.f;
		Helm.Z = FMath::Abs(Rise) > 0.1f ? Rise : ByLook;
		if (Crew != ECrew::Seat) Rise = 0.f;
		if (Rise != 0.f && Th < 0.05f) Helm.X = 0.75f;   // diving or rising on the spot still takes strokes
		float MX = 0, MY = 0; PC->GetInputMouseDelta(MX, MY);
		if (FMath::Abs(MX) + FMath::Abs(MY) > 0.02f) Idle = 0.f; else Idle += Dt;
		if (Crew == ECrew::Foot && !bTestHelm) { FootYaw += MX * 2.2f; FootPitch = FMath::Clamp(FootPitch + MY * 2.f, -80.f, 80.f); MX = MY = 0; }
		if (Crew == ECrew::Cabin && !bTestHelm) { CabYaw += MX * 2.2f; CabPitch = FMath::Clamp(CabPitch + MY * 2.f, -80.f, 80.f); }
		if (Crew != ECrew::Seat) { Helm = FVector::ZeroVector; MX = MY = 0; }
		// Under way with the ramp down: it comes up first.
		if (Crew == ECrew::Seat && RampA > 0.f && !Helm.IsNearlyZero(0.05))
		{
			if (bRampWant) { bRampWant = false; Spin = 0.f; Say(bSoil ? TEXT("The tail draws in. The earth closes behind it.") : TEXT("The ramp comes up.")); Synth.Knock = 0.2f; }
			Helm = FVector::ZeroVector;
		}
		if (PC->WasInputKeyJustPressed(EKeys::E)) Use();
		LookYaw += MX * 2.2f;
		LookPitch = FMath::Clamp(LookPitch + MY * 2.f, -70.f, 60.f);
		if (PC->WasInputKeyJustPressed(EKeys::V)) { if (Crew == ECrew::Seat) SetView(View == 1 ? 2 : 1); else if (Crew != ECrew::In) bThird = !bThird; }
		if (!bWoke) { bWoke = true; SetView(1); LookPitch = -13.f; LookYaw = GetActorRotation().Yaw; Say(TEXT("Shift begins, mole-man. Go up, bring back what they left.")); }
		if (PC->WasInputKeyJustPressed(EKeys::BackSpace)) Place(World->Home() + FVector(250, 0, 0), 0.f);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Dist = FMath::Max(1300.f, Dist - 200.f);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Dist = FMath::Min(3600.f, Dist + 200.f);
	}
	if (!bDebugFreeze && !(bSoil && RampA > 0.f)) Move(Dt);   // propped open in the ground it stays where it is
	IdleLife(Dt);
	Hands(Dt);
	Rollers(Dt);
	Clods(Dt);
	Ramp(Dt);
	TickDig(Dt);
	TickRadar(Dt);
	TickModules(Dt);
	if (Crew == ECrew::Seat) Cameras(Dt);
	else if (Crew == ECrew::In) SitDown(Dt);
	else OnFoot(Dt);
	BodyView(Dt);
	if (Crew != ECrew::Seat) Cam->SetFieldOfView(FMath::FInterpTo(Cam->FieldOfView, 84.f, Dt, 6.f));
	// Seen from outside, the inside is there too whenever the ramp is not shut.
	const bool bShowIn = View == 1 || RampA > 0.f || Crew == ECrew::Cabin || Crew == ECrew::In;
	if (Cabin->IsVisible() != bShowIn || Gauge->IsVisible() != bShowIn)
	{
		for (auto& C : CabinParts) C->SetVisibility(bShowIn);
		for (auto& L : CabinLights) L->SetVisibility(bShowIn);
		Gauge->SetVisibility(bShowIn);
	}
	if (Digits)
	{
		const FVector Le = GetActorTransform().InverseTransformPosition(Cam->GetComponentLocation());
		const bool bSee = bShowIn && FMath::Abs(Le.X + 42.f) < 600.f && FVector2D(Le.Y, Le.Z - 248.f).Size() < 215.f && Le.X < 520.f;
		if (Digits->IsVisible() != bSee) Digits->SetVisibility(bSee);
	}
	if (Held != INDEX_NONE)
	{
		Sway = FMath::FInterpTo(Sway, float(Crew == ECrew::Foot ? FootV.Size() : CabV.Size()) / 300.f, Dt, 6.f);
		World->Salvage[Held].Mesh->SetRelativeLocation(FVector(96.f, 10.f + FMath::Sin(Step) * 2.2f * Sway, -60.f - World->Salvage[Held].Tall * 0.5f + FMath::Abs(FMath::Cos(Step)) * 2.f * Sway - Reach * 26.f));
	}
	Seat->SetRelativeRotation(FRotator(0, SeatA, 0));
	Yoke->SetRelativeRotation(FRotator(Helm.Z * -7.f, 0, Helm.Y * 34.f));
	if (Man && Man->IsOn() && ThirdA > 0.01f) Torch->SetWorldLocation(Man->Eye() + Cam->GetForwardVector() * 24.f); else Torch->SetRelativeLocation(FVector(6, 4, 9));   // it is worn on the head
	Torch->SetVisibility((bHelmet && (Crew == ECrew::Foot || Crew == ECrew::Cabin)) || Crew == ECrew::Foot && Cam->GetComponentLocation().Z < AOWEarthWorld::H(Cam->GetComponentLocation().X, Cam->GetComponentLocation().Y) - 100.f);
	
	const FVector Eye = Cam->GetComponentLocation();
	const bool bUnder = Eye.Z < AOWEarthWorld::H(Eye.X, Eye.Y) - 60.f;
	World->Envelope(GetActorTransform(), !(bSoil && RampA > 0.f) && Depth > 0.5f && (bUnder || bFirst || Crew == ECrew::Cabin || Depth > 4.f) && (bSoil || World->HollowAt(GetActorTransform().TransformPosition(FVector(0, 0, Mid))) != INDEX_NONE));
	// The lights that only serve the dark are off in the sun.
	for (int32 i = HullLights.Num() - 3; i < HullLights.Num(); ++i) HullLights[i]->SetVisibility(bUnder);
	World->Inside(GetActorTransform(), bFirst || Crew == ECrew::Cabin || Crew == ECrew::In);
	World->TickGround(Crew == ECrew::Foot ? FootPos : GetActorLocation(), Dt);
	if (World->Land) World->Land->Crush(GetActorTransform(), Dt, World.Get());
	World->TickDust(Dt, Cam->GetComponentLocation(), Cam->GetComponentRotation());
	World->TickWorld(Dt, Eye, bUnder);
}

FString AOWEarthship::Status() const
{
	if (!World.IsValid()) return FString();
	const FVector C = GetActorTransform().TransformPosition(FVector(60, 0, Mid));
	const FString W = bSoil ? FString::Printf(TEXT("%d m under, %s"), FMath::Max(0, FMath::RoundToInt(Depth)), *World->LayerAt(C).Name.ToLower()) : World->HollowAt(C) != INDEX_NONE ? FString::Printf(TEXT("a hollow, %d m under"), FMath::RoundToInt(Depth)) : FString(TEXT("on the ground"));
	return FString::Printf(TEXT("%s    %.1f m/s    tilt %d"), *W, Speed, FMath::RoundToInt(GetActorRotation().Pitch));
}

void AOWEarthshipHUD::DrawHUD()
{
	Super::DrawHUD();
	const AOWEarthship* P = Cast<AOWEarthship>(GetOwningPawn());
	if (!P || !Canvas) return;
	if (P->Mars && P->Mars->IsOpen()) { P->Mars->Draw(Canvas, GetOwningPlayerController()); return; }
	UFont* F = GEngine->GetMediumFont();
	const float W = Canvas->SizeX, H = Canvas->SizeY, Z = FMath::Clamp(H / 900.f, 1.f, 1.5f);
	auto Text = [&](const FString& S, FLinearColor C, float Y) { if (S.IsEmpty()) return; float TW = 0, TH = 0; GetTextSize(S, TW, TH, F, Z); DrawText(S, FLinearColor(0, 0, 0, 0.8f), (W - TW) * 0.5f + 1, Y + 1, F, Z); DrawText(S, C, (W - TW) * 0.5f, Y, F, Z); };
	if (P->NoteTime > 0.f) Text(P->Note, FLinearColor(1.f, 0.82f, 0.55f), H * 0.13f);
	if (P->Crew == ECrew::Cabin || P->Crew == ECrew::Foot) DrawRect(FLinearColor(1, 0.95f, 0.85f, 0.55f), W * 0.5f - 1.5f, H * 0.5f - 1.5f, 3, 3);
	if (P->Fade > 0.f) DrawRect(FLinearColor(0, 0, 0, P->Fade), 0, 0, W, H);
	Text(P->Prompt(), FLinearColor(0.95f, 0.9f, 0.8f), H * 0.66f);
	if (P->View != 1) Text(P->Crew == ECrew::Foot ? FString() : P->Crew == ECrew::Seat ? P->Status() : FString(), FLinearColor(0.85f, 0.8f, 0.7f), H - 34 * Z);
	if (GetWorld()->GetTimeSeconds() < 25.f) Text(TEXT("WASD move where you look   Ctrl or C dive   Space rise   Shift strain   E get up   V outside   M the planet   on foot: Space jump, climb; C crouch; Shift run; left button digs, R sets a prop   Backspace home"), FLinearColor(0.7f, 0.67f, 0.6f), H - 62 * Z);
}

AOWEarthshipGameMode::AOWEarthshipGameMode() { DefaultPawnClass = AOWEarthship::StaticClass(); HUDClass = AOWEarthshipHUD::StaticClass(); }

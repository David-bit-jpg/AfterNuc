#include "OWDrillRig.h"
#include "OWUnderground.h"
#include "OWFreeSpot.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float HalfLen = 160.f, HalfWid = 110.f;
}

AOWDrillRig::AOWDrillRig()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

UStaticMeshComponent* AOWDrillRig::Part(UStaticMesh* Mesh, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(Mesh);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_PixelUV_v7.M_PixelUV_v7")), this))
	{
		if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile)))
		{
			M->SetTextureParameterValue(TEXT("Tex"), T);
			M->SetScalarParameterValue(TEXT("TexSize"), T->GetSizeX());
		}
		M->SetScalarParameterValue(TEXT("Tiling"), FMath::Max(1.f, FMath::RoundToFloat(Scale.GetMax())));
		M->SetVectorParameterValue(TEXT("Tint"), Tint);
		C->SetMaterial(0, M);
	}
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	return C;
}

void AOWDrillRig::Build()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	const FLinearColor Body(0.85f, 0.6f, 0.25f), Dark(0.35f, 0.36f, 0.38f);
	// Tracks, hull, cab with a window, exhaust, cargo bin.
	for (const float y : { -HalfWid + 22.f, HalfWid - 22.f })
		Part(Cube, TEXT("rubber"), FLinearColor(1, 1, 1), FVector(-10, y, 32), FVector(2.9f, 0.44f, 0.64f));
	Part(Cube, TEXT("metal"), Body, FVector(-20, 0, 85), FVector(2.5f, 1.8f, 0.7f));
	Part(Cube, TEXT("metal"), Body, FVector(40, 0, 150), FVector(1.0f, 1.5f, 0.7f));
	Part(Cube, TEXT("plastic"), FLinearColor(0.45f, 0.65f, 0.75f), FVector(91, 0, 155), FVector(0.04f, 1.2f, 0.4f));
	Part(Cube, TEXT("steel"), Dark, FVector(-110, 0, 140), FVector(0.7f, 1.4f, 0.4f));
	Part(Cyl, TEXT("steel"), Dark, FVector(-60, 60, 175), FVector(0.18f, 0.18f, 0.6f));
	// Drill: a spinning cone in front.
	DrillHead = Part(Cone, TEXT("steel"), FLinearColor(0.8f, 0.82f, 0.85f), FVector(HalfLen + 20.f, 0, 80), FVector(1.3f, 1.3f, 1.1f), FRotator(-90.f, 0.f, 0.f));
	Part(Cube, TEXT("steel"), Dark, FVector(HalfLen - 15.f, 0, 80), FVector(0.4f, 1.6f, 1.0f));
	// Work light: real light for the surface at night later; underground the darkness is per block.
	Lamp = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetRelativeLocation(FVector(150, 0, 200));
	Lamp->SetIntensity(9000.f);
	Lamp->SetAttenuationRadius(900.f);
	Lamp->SetLightColor(FLinearColor(1.f, 0.85f, 0.6f));
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
}

void AOWDrillRig::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWUnderground> It(GetWorld()); It; ++It) { Under = *It; break; }
	Build();
}

bool AOWDrillRig::Interact(APawn* Who)
{
	if (IsDriver(Who)) { Driver = nullptr; return true; }
	if (FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < 260.f) { Driver = Who; return true; }
	return false;
}

FVector AOWDrillRig::ExitLocation()
{
	const FVector P = GetActorLocation() - GetActorForwardVector() * (HalfLen + 70.f);
	if (Under.IsValid() && Layer > 0) Under->OpenDisc(Layer, P, 90.f);
	// Behind the rig, or the nearest clear spot if a fence, wall or car is there.
	FVector Out = P + FVector(0, 0, 100.f);
	OWFreeSpot::Find(GetWorld(), Out, FQuat::Identity, FCollisionShape::MakeCapsule(32.f, 90.f), this, 600.f, Out);
	return Out;
}

bool AOWDrillRig::Descend()
{
	if (!Under.IsValid() || Layer >= Under->NumLayers) return false;
	FVector To = Under->ToLayer(GetActorLocation(), Layer, Layer + 1);
	// Keep the whole rig inside the layer's border.
	const FVector O = Under->LayerOrigin(Layer + 1);
	To.X = FMath::Clamp(To.X, O.X + 280.f, O.X + Under->Size.X * 100.f - 280.f);
	To.Y = FMath::Clamp(To.Y, O.Y + 280.f, O.Y + Under->Size.Y * 100.f - 280.f);
	Under->MarkShaft(Layer, GetActorLocation());
	Under->OpenDisc(Layer + 1, To, 260.f);
	Under->MarkShaft(Layer + 1, To);
	SetActorLocation(FVector(To.X, To.Y, 0.f));
	Layer++;
	Speed = 0.f;
	return true;
}

bool AOWDrillRig::Ascend()
{
	if (!Under.IsValid() || Layer <= 0) return false;
	const FVector To = Under->ToLayer(GetActorLocation(), Layer, Layer - 1);
	Under->MarkShaft(Layer, GetActorLocation());
	// Surfacing: only where the whole rig fits (the nearest clear place, never inside a fence or a house wall).
	FVector Clear = To + FVector(0, 0, 130.f);
	if (Layer == 1)
	{
		if (!OWFreeSpot::Find(GetWorld(), Clear, GetActorQuat(), FCollisionShape::MakeBox(FVector(HalfLen + 10.f, HalfWid + 10.f, 100.f)), this, 1500.f, Clear)) return false;
	}
	if (Layer - 1 > 0) { Under->OpenDisc(Layer - 1, To, 260.f); Under->MarkShaft(Layer - 1, To); }
	SetActorLocation(FVector(Clear.X, Clear.Y, 0.f));
	Layer--;
	Speed = 0.f;
	return true;
}

void AOWDrillRig::Drive(float Dt)
{
	const float Throttle = Driver.IsValid() ? (DebugThrottle != 0.f ? DebugThrottle : InThrottle) : 0.f;
	const float Steer = Driver.IsValid() ? InSteer : 0.f;
	// Tracked: turns in place too.
	FRotator Rot = GetActorRotation() + FRotator(0.f, Steer * TurnRate * Dt, 0.f);
	const float Target = Throttle * MaxSpeed * (bDrilling ? 0.25f : 1.f);
	Speed = FMath::FInterpConstantTo(Speed, Target, Dt, 600.f);
	bDrilling = false;
	TMap<FString, int32> Gains;
	// Turning never swings the hull into something solid; underground the hull grinds the rock away instead (slower),
	// so the rig can always turn round in its own tunnel.
	const FVector HullUp(0, 0, 130.f);
	const FCollisionShape Hull = FCollisionShape::MakeBox(FVector(HalfLen, HalfWid, 100.f));
	if (Steer != 0.f && GetWorld()->OverlapAnyTestByObjectType(GetActorLocation() + HullUp, Rot.Quaternion(), FCollisionObjectQueryParams(ECC_WorldStatic), Hull))
	{
		if (Under.IsValid() && Layer > 0) bDrilling = Under->Dig(Layer, GetActorLocation(), FVector2D(HalfLen + 35.f, HalfWid + 35.f), Rot.Yaw, DrillPower * Dt, Gains);
		Rot = GetActorRotation();
	}
	SetActorRotation(Rot);
	auto Collect = [&]()
	{
		for (const TPair<FString, int32>& G : Gains)
		{
			if (G.Key != TEXT("Stone") || FMath::FRand() < 0.25f) { Cargo.FindOrAdd(G.Key) += G.Value; LastGain = FString::Printf(TEXT("+%d %s"), G.Value, *G.Key); LastGainTime = GetWorld()->GetTimeSeconds(); }
		}
		Gains.Reset();
	};
	Collect();
	if (FMath::IsNearlyZero(Speed, 1.f) && FMath::IsNearlyZero(Throttle)) return;
	const FVector From = GetActorLocation(), To = From + Rot.Vector() * Speed * Dt;
	// Drill: anything solid in front of the head while pushing forward gets ground down.
	if (Throttle > 0.f && Under.IsValid() && Layer > 0)
	{
		const FVector Head = From + Rot.Vector() * (HalfLen + 45.f);
		bDrilling |= Under->Dig(Layer, Head, FVector2D(55.f, HalfWid + 5.f), Rot.Yaw, DrillPower * Dt, Gains);
		Collect();
	}
	// Move unless static scenery (rock, town walls, cars) is in the way; the sweep starts 30 cm up (above floors).
	const FVector Up(0, 0, 130.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DrillMove), false, this);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByObjectType(Hit, From + Up, To + Up, Rot.Quaternion(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(HalfLen, HalfWid, 100.f)), Q))
	{
		Speed = 0.f;
		return;
	}
	SetActorLocation(To);
}

void AOWDrillRig::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Drive(DeltaSeconds);
	if (Under.IsValid() && Layer > 0) Under->UpdateLight(Layer, GetActorLocation());
	Spin += DeltaSeconds * (bDrilling ? 900.f : (Driver.IsValid() ? 120.f : 0.f));
	if (DrillHead) DrillHead->SetRelativeRotation(FRotator(-90.f, 0.f, Spin));
	if (Lamp) Lamp->SetVisibility(Driver.IsValid() || Layer > 0);
}

FString AOWDrillRig::StatusText() const
{
	FString Cg;
	for (const TPair<FString, int32>& C : Cargo) Cg += FString::Printf(TEXT("%s %d   "), *C.Key, C.Value);
	const FString Name = Under.IsValid() ? Under->LayerName(Layer) : TEXT("Surface");
	const bool bGain = GetWorld() && GetWorld()->GetTimeSeconds() - LastGainTime < 1.5f;
	return FString::Printf(TEXT("%s%s   cargo: %s%s"), *Name, bDrilling ? TEXT("   DRILLING") : TEXT(""), Cg.IsEmpty() ? TEXT("empty") : *Cg, bGain ? *(TEXT("   ") + LastGain) : TEXT(""));
}

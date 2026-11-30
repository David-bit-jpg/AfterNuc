#include "OWPixelRover.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// Local layout (cm, X = forward): floor top at 20, walls 20..240 in three rows (40 cm stub, then 90 + 90).
	constexpr float FloorTop = 20.f, WallTop = 240.f, Thick = 10.f;
	const float RowZ[3][2] = { { 20.f, 60.f }, { 60.f, 150.f }, { 150.f, 240.f } };
	constexpr float HalfW = 180.f;
}

AOWPixelRover::AOWPixelRover()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	RootComponent = Body;
	// Sweeps against the town (walls, cars, fences); ignores pawns so people inside are not pushed out.
	Body->SetBoxExtent(FVector(410.f, HalfW + 10.f, 110.f));
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // movement sweeps are done by hand in Drive()
	Body->SetMobility(EComponentMobility::Movable);
	Hotspots = { FVector(5150.f, 3500.f, 1100.f) };   // x, y, radius (z) in cm: the crossroads straight ahead of the rover
}

UMaterialInstanceDynamic* AOWPixelRover::PixelMat(const TCHAR* Tile, FLinearColor Tint, bool bGlass, float Opacity)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, bGlass ? TEXT("/Game/Pixel3D/Mat/M_PixelGlass_v7.M_PixelGlass_v7") : TEXT("/Game/Pixel3D/Mat/M_PixelUV_v7.M_PixelUV_v7"));
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
	if (!M) return nullptr;
	if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile)))
	{
		M->SetTextureParameterValue(TEXT("Tex"), T);
		M->SetScalarParameterValue(TEXT("TexSize"), T->GetSizeX());
	}
	M->SetScalarParameterValue(TEXT("Tiling"), 1.f);   // cube faces are 0..1 in UV and our panels are ~1 m: one tile per metre
	M->SetScalarParameterValue(TEXT("TileCm"), 100.f);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	if (bGlass) { M->SetScalarParameterValue(TEXT("Opacity"), Opacity); M->SetScalarParameterValue(TEXT("NoVis"), 1.f); }
	return M;
}

UInstancedStaticMeshComponent* AOWPixelRover::NewPool(UMaterialInterface* Mat, bool bCollide)
{
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(Cube);
	P->SetMobility(EComponentMobility::Movable);
	P->SetMaterial(0, Mat);
	if (bCollide)
	{
		P->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		P->SetCollisionObjectType(ECC_WorldDynamic);
		P->SetCollisionResponseToAllChannels(ECR_Block);
		P->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	else P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P->SetupAttachment(RootComponent);
	P->RegisterComponent();
	Spawned.Add(P);
	return P;
}

int32 AOWPixelRover::AddPanel(UInstancedStaticMeshComponent* Pool, const FVector& Center, const FVector& Size, int32 Room, FVector OutN, int32 Row, bool bHull)
{
	FPanel P;
	P.Pool = Pool;
	P.T = FTransform(FQuat::Identity, Center, Size / 100.f);
	P.Index = Pool->AddInstance(P.T, false);
	if (Pool->NumCustomDataFloats > 0)   // glass: wall direction for the seamless-pane material (0 = along X, 1 = along Y)
		Pool->SetCustomDataValue(P.Index, 0, FMath::Abs(OutN.X) > 0.5f ? 1.f : 0.f, false);
	P.Room = Room; P.OutN = OutN; P.Row = Row; P.bHull = bHull;
	return Panels.Add(P);
}

void AOWPixelRover::AddWall(FVector A, FVector B, FVector OutN, int32 Room, bool bHull, int32 DoorFrom, bool bWindshield, bool bAirlock)
{
	// A wall line split into ~1 m pieces x three rows. DoorFrom >= 0: pieces DoorFrom and DoorFrom+1 are a doorway
	// (left open, or the airlock door).
	const FVector D = B - A;
	const int32 N = FMath::Max(1, FMath::RoundToInt(D.Size() / 95.f));
	const FVector Along = D / N;
	const FVector ThickV = FVector(FMath::Abs(OutN.X), FMath::Abs(OutN.Y), 0.f) * Thick;
	UInstancedStaticMeshComponent* Mat = bHull ? Spawned.IsValidIndex(0) ? Cast<UInstancedStaticMeshComponent>(Spawned[0]) : nullptr : Cast<UInstancedStaticMeshComponent>(Spawned[1]);
	for (int32 i = 0; i < N; ++i)
	{
		const bool bDoor = DoorFrom >= 0 && (i == DoorFrom || i == DoorFrom + 1);
		if (bDoor && !bAirlock) continue;
		const FVector C = A + Along * (i + 0.5f);
		const FVector Len = FVector(FMath::Abs(Along.X), FMath::Abs(Along.Y), 0.f) + ThickV;
		for (int32 r = 0; r < 3; ++r)
		{
			UInstancedStaticMeshComponent* Pool = Mat;
			const bool bGlass = bWindshield && r >= 1 && i > 0 && i < N - 1;
			if (bGlass) Pool = Cast<UInstancedStaticMeshComponent>(Spawned[4]);
			if (bDoor) Pool = Cast<UInstancedStaticMeshComponent>(Spawned[5]);
			const int32 Pi = AddPanel(Pool, FVector(C.X, C.Y, (RowZ[r][0] + RowZ[r][1]) * 0.5f), Len + FVector(0, 0, RowZ[r][1] - RowZ[r][0]), Room, OutN, r, bHull);
			Panels[Pi].bGlass = bGlass;
			if (bDoor) AirlockPanels.Add(Pi);
		}
	}
}

void AOWPixelRover::Build()
{
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	// Pools, in this order (AddWall looks them up by index).
	NewPool(PixelMat(TEXT("metal"), FLinearColor(0.55f, 0.62f, 0.42f)), true);    // 0 hull: olive drab painted metal
	NewPool(PixelMat(TEXT("plastic"), FLinearColor(0.78f, 0.8f, 0.76f)), true);    // 1 inner partitions
	UInstancedStaticMeshComponent* Floor = NewPool(PixelMat(TEXT("steel"), FLinearColor(0.7f, 0.72f, 0.75f)), true);   // 2
	UInstancedStaticMeshComponent* Roof = NewPool(PixelMat(TEXT("metal"), FLinearColor(0.45f, 0.5f, 0.35f)), false);  // 3
	NewPool(PixelMat(TEXT("plastic"), FLinearColor(0.55f, 0.75f, 0.85f), true, 0.35f), true)->SetNumCustomDataFloats(1);   // 4 windshield glass
	NewPool(PixelMat(TEXT("metal"), FLinearColor(0.85f, 0.45f, 0.15f)), true);     // 5 airlock door (orange)
	UInstancedStaticMeshComponent* Wheels = NewPool(PixelMat(TEXT("rubber"), FLinearColor(1, 1, 1)), false);
	UInstancedStaticMeshComponent* Gear = NewPool(PixelMat(TEXT("metal"), FLinearColor(0.75f, 0.78f, 0.8f)), true);
	UInstancedStaticMeshComponent* Seat = NewPool(PixelMat(TEXT("leather"), FLinearColor(0.6f, 0.45f, 0.35f)), true);
	UInstancedStaticMeshComponent* Crates = NewPool(PixelMat(TEXT("wood"), FLinearColor(0.85f, 0.75f, 0.6f)), true);
	RoofPools = { Roof };

	Rooms = { { TEXT("Cab"), FBox(FVector(200, -HalfW, 0), FVector(400, HalfW, 300)) },
	          { TEXT("Life support"), FBox(FVector(-100, -HalfW, 0), FVector(200, HalfW, 300)) },
	          { TEXT("Cargo / airlock"), FBox(FVector(-400, -HalfW, 0), FVector(-100, HalfW, 300)) } };
	// Floors and roof, 1 m panels.
	for (float x = -400.f; x < 400.f; x += 100.f)
		for (float y = -HalfW; y < HalfW - 1.f; y += 90.f)
		{
			Floor->AddInstance(FTransform(FQuat::Identity, FVector(x + 50.f, y + 45.f, FloorTop - 8.f), FVector(1.f, 0.9f, 0.16f)), false);
			Roof->AddInstance(FTransform(FQuat::Identity, FVector(x + 50.f, y + 45.f, WallTop + 5.f), FVector(1.f, 0.9f, 0.1f)), false);
		}
	// Hull: sides per compartment, windshield front, airlock rear. Partitions with open doorways.
	const struct { float X0, X1; int32 Room; } Seg[3] = { { 200, 400, 0 }, { -100, 200, 1 }, { -400, -100, 2 } };
	for (const auto& S : Seg)
	{
		AddWall(FVector(S.X0, -HalfW, 0), FVector(S.X1, -HalfW, 0), FVector(0, -1, 0), S.Room, true);
		AddWall(FVector(S.X0, HalfW, 0), FVector(S.X1, HalfW, 0), FVector(0, 1, 0), S.Room, true);
	}
	AddWall(FVector(400, -HalfW, 0), FVector(400, HalfW, 0), FVector(1, 0, 0), 0, true, -1, true);
	AddWall(FVector(-400, -HalfW, 0), FVector(-400, HalfW, 0), FVector(-1, 0, 0), 2, true, 1, false, true);
	AddWall(FVector(200, -HalfW, 0), FVector(200, HalfW, 0), FVector(1, 0, 0), 0, false, 1);
	AddWall(FVector(-100, -HalfW, 0), FVector(-100, HalfW, 0), FVector(1, 0, 0), 1, false, 1);
	// Wheels, driver's seat + dashboard, life-support machine, cargo crates.
	for (const float x : { -280.f, 280.f })
		for (const float y : { -HalfW - 25.f, HalfW + 25.f })
			Wheels->AddInstance(FTransform(FQuat::Identity, FVector(x, y, 45.f), FVector(1.f, 0.4f, 0.9f)), false);
	Seat->AddInstance(FTransform(FQuat::Identity, FVector(300, 0, 45), FVector(0.55f, 0.55f, 0.5f)), false);
	Seat->AddInstance(FTransform(FQuat::Identity, FVector(270, 0, 95), FVector(0.12f, 0.55f, 0.6f)), false);
	Gear->AddInstance(FTransform(FQuat::Identity, FVector(375, 0, 75), FVector(0.3f, 2.6f, 1.1f)), false);       // dashboard
	Gear->AddInstance(FTransform(FQuat::Identity, FVector(50, 130, 95), FVector(1.6f, 0.6f, 1.5f)), false);      // life support
	Gear->AddInstance(FTransform(FQuat::Identity, FVector(50, -140, 70), FVector(1.0f, 0.4f, 1.0f)), false);     // filters
	for (const FVector& C : { FVector(-330, -120, 55), FVector(-250, -130, 55), FVector(-330, -120, 125), FVector(-200, 125, 55) })
		Crates->AddInstance(FTransform(FQuat::Identity, C, FVector(0.6f, 0.6f, 0.7f)), false);
	// Per compartment: a tinted floor overlay and a floating readout.
	for (FRoom& R : Rooms)
	{
		R.Overlay = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		R.Overlay->SetStaticMesh(Cube);
		R.Overlay->SetMobility(EComponentMobility::Movable);
		R.Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		R.Overlay->SetCastShadow(false);
		R.OverlayMID = PixelMat(TEXT("plastic"), FLinearColor::Green, true, 0.3f);
		R.Overlay->SetMaterial(0, R.OverlayMID);
		R.Overlay->SetupAttachment(RootComponent);
		R.Overlay->SetRelativeLocation(FVector(R.Local.GetCenter().X, 0.f, FloorTop + 1.f));
		R.Overlay->SetRelativeScale3D(FVector(R.Local.GetSize().X / 100.f - 0.1f, HalfW * 2.f / 100.f - 0.1f, 0.01f));
		R.Overlay->RegisterComponent();
		Spawned.Add(R.Overlay);
		R.Text = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
		R.Text->SetHorizontalAlignment(EHTA_Center);
		R.Text->SetVerticalAlignment(EVRTA_TextCenter);
		R.Text->SetWorldSize(42.f);
		R.Text->SetTextRenderColor(FColor::White);
		R.Text->SetupAttachment(RootComponent);
		R.Text->SetRelativeLocation(FVector(R.Local.GetCenter().X, 0.f, 200.f));
		R.Text->SetUsingAbsoluteRotation(true);
		R.Text->RegisterComponent();
		Spawned.Add(R.Text);
	}
}

void AOWPixelRover::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

FVector AOWPixelRover::SeatLocation() const { return GetActorTransform().TransformPosition(FVector(300.f, 0.f, 120.f)); }

int32 AOWPixelRover::RoomAt(const FVector& World) const
{
	const FVector L = GetActorTransform().InverseTransformPosition(World);
	for (int32 i = 0; i < Rooms.Num(); ++i)
		if (L.X >= Rooms[i].Local.Min.X && L.X <= Rooms[i].Local.Max.X && L.Y >= -HalfW && L.Y <= HalfW && L.Z >= -50.f && L.Z <= 300.f) return i;
	return INDEX_NONE;
}

float AOWPixelRover::OutsideRadiation(const FVector& W) const
{
	float R = 2.f;   // background
	for (const FVector& H : Hotspots)
	{
		const float D = FVector2D::Distance(FVector2D(W), FVector2D(H.X, H.Y));
		R += 90.f * FMath::Square(FMath::Clamp(1.f - D / H.Z, 0.f, 1.f));
	}
	return R;
}

void AOWPixelRover::GetReadings(const FVector& World, float& Air, float& Rad, FString& Where) const
{
	const int32 R = RoomAt(World);
	if (R == INDEX_NONE) { Air = OutsideAir; Rad = OutsideRadiation(World); Where = TEXT("Outside"); return; }
	Air = Rooms[R].Air; Rad = Rooms[R].Rad; Where = Rooms[R].Name;
}

bool AOWPixelRover::Interact(APawn* Who)
{
	const FVector P = Who->GetActorLocation();
	if (IsDriver(Who)) { Driver = nullptr; return true; }
	if (FVector::Dist2D(P, SeatLocation()) < 130.f) { Driver = Who; return true; }
	const FVector Door = GetActorTransform().TransformPosition(FVector(-400.f, 0.f, 120.f));
	if (FVector::Dist2D(P, Door) < 170.f)
	{
		bAirlockOpen = !bAirlockOpen;
		for (const int32 i : AirlockPanels) SetPanelHidden(Panels[i], bAirlockOpen || Panels[i].bCut);
		return true;
	}
	return false;
}

void AOWPixelRover::SetPanelHidden(FPanel& P, bool bHide)
{
	FTransform T = P.T;
	if (bHide) T.SetScale3D(FVector(0.0001f));
	P.Pool->UpdateInstanceTransform(P.Index, T, false, true, true);
}

void AOWPixelRover::DebugBreach()
{
	TArray<int32> C;
	for (int32 i = 0; i < Panels.Num(); ++i)
		if (Panels[i].bHull && !Panels[i].bBreached && !Panels[i].bGlass && Panels[i].Row >= 1 && !AirlockPanels.Contains(i)) C.Add(i);
	if (!C.Num()) return;
	FPanel& P = Panels[C[FMath::RandHelper(C.Num())]];
	P.bBreached = true;
	SetPanelHidden(P, true);
	Rooms[P.Room].Breaches++;
	P.Marker = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
	P.Marker->SetText(FText::FromString(TEXT("BREACH")));
	P.Marker->SetTextRenderColor(FColor(255, 60, 40));
	P.Marker->SetWorldSize(40.f);
	P.Marker->SetHorizontalAlignment(EHTA_Center);
	P.Marker->SetupAttachment(RootComponent);
	P.Marker->SetRelativeLocation(P.T.GetLocation() * FVector(1, 1, 0) - P.OutN * 30.f + FVector(0, 0, 70.f));
	P.Marker->SetUsingAbsoluteRotation(true);
	P.Marker->RegisterComponent();
	Spawned.Add(P.Marker);
}

float AOWPixelRover::Repair(const FVector& Where, float DeltaTime)
{
	int32 Best = INDEX_NONE; float BestD = 170.f;
	for (int32 i = 0; i < Panels.Num(); ++i)
		if (Panels[i].bBreached)
		{
			const float D = FVector::Dist2D(Where, GetActorTransform().TransformPosition(Panels[i].T.GetLocation()));
			if (D < BestD) { BestD = D; Best = i; }
		}
	if (Best == INDEX_NONE) { RepairPanel = INDEX_NONE; RepairProgress = 0.f; return -1.f; }
	if (Best != RepairPanel) { RepairPanel = Best; RepairProgress = 0.f; }
	RepairProgress += DeltaTime / 2.f;
	if (RepairProgress >= 1.f)
	{
		FPanel& P = Panels[Best];
		P.bBreached = false;
		Rooms[P.Room].Breaches = FMath::Max(0, Rooms[P.Room].Breaches - 1);
		SetPanelHidden(P, P.bCut);
		if (P.Marker) { P.Marker->DestroyComponent(); P.Marker = nullptr; }
		RepairPanel = INDEX_NONE; RepairProgress = 0.f;
		return 1.f;
	}
	return RepairProgress;
}

void AOWPixelRover::Simulate(float Dt)
{
	const float OutRad = OutsideRadiation(GetActorLocation());
	for (int32 i = 0; i < Rooms.Num(); ++i)
	{
		FRoom& R = Rooms[i];
		// Exchange with the outside: a sealed hull barely leaks; each breach and the open airlock let a lot through.
		const float K = 0.01f + 0.25f * R.Breaches + ((i == 2 && bAirlockOpen) ? 0.6f : 0.f);
		R.Rad += (OutRad - R.Rad) * FMath::Min(1.f, K * Dt);
		R.Air += (OutsideAir - R.Air) * FMath::Min(1.f, K * Dt);
	}
	// Neighbouring compartments mix through their doorways.
	for (const TPair<int32, int32> Pr : { TPair<int32, int32>(0, 1), TPair<int32, int32>(1, 2) })
	{
		FRoom& A = Rooms[Pr.Key]; FRoom& B = Rooms[Pr.Value];
		const float F = FMath::Min(0.5f, 0.35f * Dt);
		const float DA = (B.Air - A.Air) * F, DR = (B.Rad - A.Rad) * F;
		A.Air += DA; B.Air -= DA; A.Rad += DR; B.Rad -= DR;
	}
	// Life support (middle compartment): makes air and filters radiation.
	Rooms[1].Air = FMath::Min(100.f, Rooms[1].Air + 6.f * Dt);
	Rooms[1].Rad -= Rooms[1].Rad * FMath::Min(1.f, 0.25f * Dt);
	for (FRoom& R : Rooms) { R.Air = FMath::Clamp(R.Air, 0.f, 100.f); R.Rad = FMath::Max(0.f, R.Rad); }
	// Driving through radiation now and then knocks a hole in the hull.
	if (FMath::Abs(Speed) > 150.f && OutRad > 15.f)
	{
		BreachTimer -= Dt;
		if (BreachTimer <= 0.f) { DebugBreach(); BreachTimer = FMath::FRandRange(15.f, 30.f); }
	}
}

void AOWPixelRover::Drive(float Dt)
{
	const float Target = Driver.IsValid() ? (DebugThrottle != 0.f ? DebugThrottle : InThrottle) * MaxSpeed : 0.f;
	const float Acc = (FMath::Abs(Target) > FMath::Abs(Speed) && Target * Speed >= 0.f) ? 350.f : 700.f;
	Speed = FMath::FInterpConstantTo(Speed, Target, Dt, Acc);
	if (FMath::IsNearlyZero(Speed, 1.f)) return;
	const float Yaw = (Driver.IsValid() ? InSteer : 0.f) * TurnRate * Dt * FMath::Clamp(FMath::Abs(Speed) / 200.f, 0.f, 1.f) * FMath::Sign(Speed);
	const FRotator Rot = GetActorRotation() + FRotator(0.f, Yaw, 0.f);
	// Collision: sweep a box that starts 30 cm above the ground (the hull, not the wheels), so the road never counts.
	const FVector From = GetActorLocation(), To = From + Rot.Vector() * Speed * Dt;
	const FVector Up(0.f, 0.f, 135.f);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(RoverMove), false, this);
	FHitResult Hit;
	// Static scenery only (town walls, fences, parked cars): people inside or around the rover never stop it.
	if (GetWorld()->SweepSingleByObjectType(Hit, From + Up, To + Up, Rot.Quaternion(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(400.f, HalfW + 5.f, 100.f)), Q))
	{
		Speed = 0.f;   // ran into something
		return;
	}
	SetActorLocationAndRotation(To, Rot, false, nullptr, ETeleportType::TeleportPhysics);
}

void AOWPixelRover::UpdateView()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !PC->PlayerCameraManager) return;
	const FVector CamF = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const FVector Flat = FVector(CamF.X, CamF.Y, 0.f).GetSafeNormal();
	const bool bInside = RoomAt(Pawn->GetActorLocation()) != INDEX_NONE;
	// Cutaway while inside: roof off, camera-facing hull walls and all partitions drop to the 40 cm stub.
	const bool bRoof = bInside || FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) < 520.f;
	if (bRoof != bRoofHidden)
	{
		bRoofHidden = bRoof;
		for (UInstancedStaticMeshComponent* R : RoofPools) R->SetVisibility(!bRoof);
	}
	const FTransform AT = GetActorTransform();
	for (int32 i = 0; i < Panels.Num(); ++i)
	{
		FPanel& P = Panels[i];
		if (P.Row == 0) continue;
		const FVector N = AT.TransformVectorNoScale(P.OutN);
		const bool bCut = bInside && (!P.bHull || FVector::DotProduct(N, -Flat) > 0.2f);
		if (bCut != P.bCut)
		{
			P.bCut = bCut;
			const bool bDoorOpen = bAirlockOpen && AirlockPanels.Contains(i);
			SetPanelHidden(P, bCut || P.bBreached || bDoorOpen);
		}
	}
	// Overlays and readouts.
	const FRotator Face = (-CamF).Rotation();
	for (FRoom& R : Rooms)
	{
		const float T = FMath::Clamp(R.Rad / 40.f, 0.f, 1.f);
		const FLinearColor C = T < 0.5f ? FMath::Lerp(FLinearColor(0.2f, 0.9f, 0.3f), FLinearColor(1.f, 0.85f, 0.1f), T * 2.f) : FMath::Lerp(FLinearColor(1.f, 0.85f, 0.1f), FLinearColor(1.f, 0.15f, 0.1f), T * 2.f - 1.f);
		R.OverlayMID->SetVectorParameterValue(TEXT("Tint"), C);
		R.OverlayMID->SetScalarParameterValue(TEXT("Opacity"), 0.22f + 0.25f * (1.f - R.Air / 100.f));
		R.Text->SetText(FText::FromString(FString::Printf(TEXT("%s\nRAD %.1f   AIR %d%%%s"), *R.Name, R.Rad, FMath::RoundToInt(R.Air), R.Breaches ? *FString::Printf(TEXT("\n%d BREACH"), R.Breaches) : TEXT(""))));
		R.Text->SetTextRenderColor(R.Breaches ? FColor(255, 120, 90) : FColor::White);
		R.Text->SetWorldRotation(Face);
	}
	for (FPanel& P : Panels) if (P.Marker) P.Marker->SetWorldRotation(Face);
}

void AOWPixelRover::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Drive(DeltaSeconds);
	Simulate(DeltaSeconds);
	UpdateView();
}

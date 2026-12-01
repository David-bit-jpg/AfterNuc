#include "OWMole.h"
#include "OWSoil.h"
#include "OWPixelSurvivor.h"
#include "OWFreeSpot.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float HL = 450.f, HH = 205.f, HW = 120.f;      // hull half length / height / width
	constexpr float Deck0 = -190.f, Deck1 = 10.f;            // floors
	constexpr float HelmX = 330.f, HatchX = 300.f, SurfaceZ = 245.f, TopZ = -260.f;
	struct FMission { const TCHAR* Res; int32 N; int32 Pay; const TCHAR* Text; };
	const FMission Missions[] = {
		{ TEXT("Scrap"), 4, 60, TEXT("Scrap run: 4 Scrap from the topsoil") },
		{ TEXT("Ore"), 5, 100, TEXT("Smelter order: 5 Ore from the clay") },
		{ TEXT("Biomass"), 1, 140, TEXT("Pest control: kill a worm, bring 1 Biomass") },
		{ TEXT("Isotope"), 4, 180, TEXT("Reactor fuel: 4 Isotope from the gravel") },
		{ TEXT("Crystal"), 3, 300, TEXT("Deep dive: 3 Crystal from the deep rock dust") },
	};
	const int32 NumMissions = UE_ARRAY_COUNT(Missions);
	int32 Price(const FString& R) { return R == TEXT("Crystal") ? 40 : R == TEXT("Isotope") ? 25 : R == TEXT("Biomass") ? 30 : R == TEXT("Ore") ? 10 : R == TEXT("Scrap") ? 6 : 1; }
	const FCollisionShape SurfBox = FCollisionShape::MakeBox(FVector(HL + 60.f, HW + 8.f, 95.f));
}

AOWMole::AOWMole()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

FVector AOWMole::BaseStart() const { return Soil.IsValid() ? Soil->HatchPos() + FVector(130.f, 0.f, 95.f) : FVector::ZeroVector; }

UStaticMeshComponent* AOWMole::Part(UStaticMesh* M, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(M);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_PixelUV_v7.M_PixelUV_v7")), this))
	{
		if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile)))
		{
			D->SetTextureParameterValue(TEXT("Tex"), T);
			D->SetScalarParameterValue(TEXT("TexSize"), T->GetSizeX());
		}
		D->SetScalarParameterValue(TEXT("Tiling"), FMath::Clamp(FMath::RoundToFloat(Scale.GetMax() * 0.5f), 1.f, 4.f));
		D->SetScalarParameterValue(TEXT("NoVis"), 1.f);
		D->SetVectorParameterValue(TEXT("Tint"), Tint);
		C->SetMaterial(0, D);
	}
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	return C;
}

void AOWMole::Build()
{
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	const FLinearColor Hull(0.85f, 0.58f, 0.22f), Dark(0.38f, 0.4f, 0.43f), In0(0.55f, 0.58f, 0.6f), White(0.8f, 0.8f, 0.78f);
	// Back wall, floors, ceiling, ends, partitions (with open doorways). The +Y side faces the camera.
	Part(Cube, TEXT("metal"), In0, FVector(0, -HW, 0), FVector(9.f, 0.1f, 4.1f));
	Part(Cube, TEXT("steel"), Dark, FVector(0, 0, Deck0 - 9), FVector(9.f, 2.4f, 0.18f));
	Part(Cube, TEXT("steel"), Dark, FVector(-245, 0, Deck1 - 6), FVector(4.1f, 2.4f, 0.12f));
	Part(Cube, TEXT("steel"), Dark, FVector(245, 0, Deck1 - 6), FVector(4.1f, 2.4f, 0.12f));
	Part(Cube, TEXT("metal"), Hull, FVector(0, 0, HH), FVector(9.f, 2.4f, 0.2f));
	for (const float s : { -1.f, 1.f })
	{
		Part(Cube, TEXT("metal"), Hull, FVector(s * HL, 0, 0), FVector(0.2f, 2.4f, 4.1f));
		Drills.Add(Part(Cone, TEXT("steel"), FLinearColor(0.8f, 0.82f, 0.85f), FVector(s * (HL + 80.f), 0, 0), FVector(3.4f, 2.2f, 1.5f), FRotator(-90.f * s, 0, 0)));
		Part(Cube, TEXT("rubber"), FLinearColor(1, 1, 1), FVector(0, s * (HW - 20), -HH - 18), FVector(8.f, 0.4f, 0.4f));
		Part(Cube, TEXT("plastic"), White, FVector(s * 150, 0, Deck1 - 32), FVector(0.1f, 2.3f, 0.4f));   // lower deck door headers
	}
	Part(Cube, TEXT("plastic"), White, FVector(0, 0, HH - 25), FVector(0.1f, 2.3f, 0.3f));
	Part(Cube, TEXT("steel"), FLinearColor(0.9f, 0.75f, 0.3f), FVector(-26, -70, -10), FVector(0.06f, 0.06f, 3.7f));   // ladder
	Part(Cube, TEXT("steel"), FLinearColor(0.9f, 0.75f, 0.3f), FVector(26, -70, -10), FVector(0.06f, 0.06f, 3.7f));
	for (int32 k = 0; k < 11; ++k) Part(Cube, TEXT("steel"), FLinearColor(0.9f, 0.75f, 0.3f), FVector(0, -70, Deck0 + 25 + k * 32), FVector(0.5f, 0.05f, 0.05f));
	// Bridge: console, seat, screen. Workshop: bench. Cargo: crates. Engine: block + pump. Airlock: orange hatch.
	Part(Cube, TEXT("plastic"), FLinearColor(0.35f, 0.5f, 0.55f), FVector(395, -20, Deck1 + 45), FVector(0.5f, 1.4f, 0.9f));
	Part(Cube, TEXT("plastic"), FLinearColor(0.3f, 1.f, 0.6f), FVector(400, -105, Deck1 + 130), FVector(0.7f, 0.1f, 0.5f));
	Part(Cube, TEXT("leather"), FLinearColor(0.6f, 0.4f, 0.3f), FVector(HelmX - 30, -60, Deck1 + 25), FVector(0.5f, 0.5f, 0.5f));
	Part(Cube, TEXT("wood"), FLinearColor(0.85f, 0.7f, 0.5f), FVector(-330, -70, Deck1 + 42), FVector(1.6f, 0.6f, 0.84f));
	Part(Cube, TEXT("metal"), FLinearColor(0.75f, 0.25f, 0.2f), FVector(-200, -85, Deck1 + 70), FVector(0.5f, 0.4f, 1.4f));
	for (int32 k = 0; k < 3; ++k) Part(Cube, TEXT("wood"), FLinearColor(0.8f, 0.65f, 0.45f), FVector(-400 + k * 75, -65, Deck0 + 32), FVector(0.62f));
	Part(Cube, TEXT("wood"), FLinearColor(0.75f, 0.6f, 0.4f), FVector(-365, -65, Deck0 + 92), FVector(0.55f));
	Part(Cube, TEXT("steel"), FLinearColor(0.5f, 0.6f, 0.55f), FVector(-85, -75, Deck0 + 55), FVector(0.9f, 0.6f, 1.1f));
	Part(Cube, TEXT("metal"), FLinearColor(0.3f, 0.6f, 0.75f), FVector(95, -75, Deck0 + 40), FVector(0.7f, 0.6f, 0.8f));
	Part(Cube, TEXT("metal"), FLinearColor(0.95f, 0.45f, 0.12f), FVector(HatchX + 40, -110, Deck0 + 90), FVector(1.f, 0.1f, 1.7f));
	// Near side of the hull, only seen from outside.
	Shell.Add(Part(Cube, TEXT("metal"), Hull, FVector(0, HW, 0), FVector(9.f, 0.1f, 4.1f)));
	Shell.Add(Part(Cube, TEXT("plastic"), FLinearColor(0.5f, 0.7f, 0.8f), FVector(330, HW + 4, 110), FVector(1.4f, 0.06f, 0.6f)));
	Shell.Add(Part(Cube, TEXT("metal"), FLinearColor(0.95f, 0.45f, 0.12f), FVector(HatchX, HW + 4, Deck0 + 90), FVector(1.f, 0.06f, 1.7f)));
	for (const FVector& L : { FVector(-300, 60, 150), FVector(0, 60, 150), FVector(300, 60, 150), FVector(-300, 60, -50), FVector(0, 60, -50), FVector(300, 60, -50) })
	{
		UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		P->SetupAttachment(RootComponent);
		P->SetRelativeLocation(L);
		P->SetIntensity(2600.f);
		P->SetAttenuationRadius(330.f);
		P->SetLightColor(FLinearColor(1.f, 0.86f, 0.66f));
		P->SetCastShadows(false);
		P->RegisterComponent();
	}
	Rooms.Add({ TEXT("Cargo hold"), -HL, -150, Deck0, Deck1 - 12 });
	Rooms.Add({ TEXT("Engine room"), -150, 150, Deck0, Deck1 - 12 });
	Rooms.Add({ TEXT("Airlock"), 150, HL, Deck0, Deck1 - 12 });
	Rooms.Add({ TEXT("Workshop"), -HL, 0, Deck1, HH - 10 });
	Rooms.Add({ TEXT("Bridge"), 0, HL, Deck1, HH - 10 });
	for (FRoom& R : Rooms)
	{
		R.Mud = Part(Cube, TEXT("dirt"), FLinearColor(1.f, 0.8f, 0.6f), FVector::ZeroVector, FVector(1.f));
		R.Mud->SetVisibility(false);
	}
}

void AOWMole::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWSoil> It(GetWorld()); It; ++It) { Soil = *It; break; }
	IdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	WalkAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	Build();
	if (Soil.IsValid()) SetActorLocationAndRotation(FVector(Soil->Dock.X, 3400.f, Soil->Dock.Y), FRotator::ZeroRotator);
}

int32 AOWMole::RoomAt(FVector2D P) const
{
	for (int32 i = 0; i < Rooms.Num(); ++i)
		if (P.X >= Rooms[i].X0 && P.X <= Rooms[i].X1 && P.Y >= Rooms[i].Z0 - 15.f && P.Y < Rooms[i].Z1) return i;
	return INDEX_NONE;
}

void AOWMole::PlayCrew(bool bWalk)
{
	UAnimSequence* A = bWalk ? WalkAnim : IdleAnim;
	if (!Crew.IsValid() || !A || PlayingAnim == A) return;
	PlayingAnim = A;
	Crew->GetMesh()->PlayAnimation(A, true);
}

void AOWMole::Board(AOWPixelSurvivor* Who, bool bToHelm)
{
	Crew = Who;
	bHelm = bToHelm;
	bInBase = false;
	CrewPos = FVector2D(bToHelm ? HelmX : HatchX, bToHelm ? Deck1 : Deck0);
	Who->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Who->GetCharacterMovement()->DisableMovement();
	Who->GetCharacterMovement()->StopMovementImmediately();
	PlayingAnim = nullptr;
	PlayCrew(false);
}

void AOWMole::Leave(FVector To)
{
	AOWPixelSurvivor* Who = Crew.Get();
	Crew = nullptr; bHelm = false; PlayingAnim = nullptr;
	if (!Who) return;
	Who->SetActorHiddenInGame(false);
	Who->GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Who->GetMesh()->InitAnim(true);
	Who->SetActorLocationAndRotation(To, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Who->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Who->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

FString AOWMole::MissionText(int32 i) const
{
	const FMission& M = Missions[i % NumMissions];
	return FString::Printf(TEXT("%s (reward %d credits)"), M.Text, M.Pay);
}

void AOWMole::Station(int32 Which)
{
	if (Which == 0)
	{
		if (Mission < 0) { Mission = NextMission % NumMissions; Say(FString::Printf(TEXT("Mission taken: %s"), *MissionText(Mission))); return; }
		const FMission& M = Missions[Mission];
		int32& Have = Cargo.FindOrAdd(M.Res);
		if (Have < M.N) { Say(FString::Printf(TEXT("Not done yet: %s, you have %d / %d"), M.Text, Have, M.N)); return; }
		Have -= M.N; Credits += M.Pay; NextMission = Mission + 1; Mission = -1;
		Say(FString::Printf(TEXT("Mission complete! +%d credits. Press F again for the next one."), M.Pay));
	}
	else if (Which == 1)
	{
		// Sells everything except what the current mission needs.
		int32 Sum = 0;
		for (TPair<FString, int32>& C : Cargo)
		{
			const int32 Keep = (Mission >= 0 && C.Key == Missions[Mission].Res) ? FMath::Min(C.Value, Missions[Mission].N) : 0;
			Sum += (C.Value - Keep) * Price(C.Key);
			C.Value = Keep;
		}
		Credits += Sum;
		Say(Sum ? FString::Printf(TEXT("Sold cargo for %d credits"), Sum) : FString(TEXT("Nothing to sell")));
	}
	else
	{
		const int32 Total = EngineLv + HullLv + DrillLv, Cost = 60 + 40 * Total;
		if (Credits < Cost) { Say(FString::Printf(TEXT("Next upgrade costs %d credits (you have %d)"), Cost, Credits)); return; }
		Credits -= Cost;
		const int32 k = Total % 3;
		(k == 0 ? EngineLv : k == 1 ? DrillLv : HullLv)++;
		Say(k == 0 ? TEXT("Engine upgraded: the mole moves faster") : k == 1 ? TEXT("Drill upgraded: rock breaks faster") : TEXT("Hull upgraded: takes harder knocks"));
	}
}

void AOWMole::Use(AOWPixelSurvivor* Who)
{
	if (!Soil.IsValid() || !Who) return;
	if (!Crew.IsValid())
	{
		const FVector P = Who->GetActorLocation();
		if (bInBase)
		{
			if (FVector::Dist2D(P, Soil->HatchPos()) < 260.f)
			{
				SetActorRotation(FRotator::ZeroRotator);
				Board(Who, false);
				Mode = EMoleMode::Soil; Vel = FVector2D::ZeroVector;
				Soil->SetSlice(GetActorLocation().Y);
				Soil->SetShown(true);
				for (UStaticMeshComponent* S : Shell) S->SetVisibility(false);
				Say(TEXT("Aboard. Climb the ladder (W) to the bridge and take the helm (F)."));
			}
			else if (FVector::Dist2D(P, Soil->BoardPos()) < 190.f) Station(0);
			else if (FVector::Dist2D(P, Soil->TraderPos()) < 190.f) Station(1);
			else if (FVector::Dist2D(P, Soil->WorkshopPos()) < 190.f) Station(2);
		}
		else if (Mode == EMoleMode::Surface && FVector::Dist2D(P, GetActorLocation()) < HL + 220.f) Board(Who, true);
		return;
	}
	if (bHelm && Mode == EMoleMode::Surface)
	{
		const FVector Want = GetActorLocation() + GetActorRightVector() * (HW + 90.f) + FVector(0, 0, 100.f - SurfaceZ);
		FVector Out = Want;
		if (!OWFreeSpot::Find(GetWorld(), Want, FQuat::Identity, FCollisionShape::MakeCapsule(32.f, 88.f), this, 900.f, Out)) { Say(TEXT("No room to get out here")); return; }
		Leave(Out);
		return;
	}
	if (Mode == EMoleMode::Soil)
	{
		const FVector2D At(GetActorLocation().X, GetActorLocation().Z);
		const bool bNearDock = FMath::Abs(At.X - Soil->Dock.X) < 650.f && FMath::Abs(At.Y - Soil->Dock.Y) < 350.f;
		if (bHelm && bNearDock)
		{
			Mode = EMoleMode::Docked; Vel = FVector2D::ZeroVector;
			SetActorLocationAndRotation(FVector(Soil->Dock.X, GetActorLocation().Y, Soil->Dock.Y), FRotator::ZeroRotator);
			Soil->SetShown(false);
			for (FRoom& R : Rooms) R.Fill = 0.f;
			for (FBreach& B : Breaches) B.Mark->DestroyComponent();
			Breaches.Reset();
			bInBase = true;
			Leave(BaseStart());
			Say(TEXT("Docked at Haven Station. The dock crew patched the hull."));
			return;
		}
		if (bHelm) { bHelm = false; return; }
		if (FMath::Abs(CrewPos.X - HelmX) < 90.f && CrewPos.Y > Deck1 - 10.f) { bHelm = true; CrewPos.X = HelmX; return; }
		if (FMath::Abs(CrewPos.X - HatchX) < 120.f && CrewPos.Y < Deck0 + 10.f) Say(TEXT("Solid earth outside. Only open the hatch at a dock or on the surface."));
	}
}

void AOWMole::Dive()
{
	if (Mode != EMoleMode::Surface || !Crew.IsValid()) return;
	Mode = EMoleMode::Diving;
	Speed = 0.f; Vel = FVector2D::ZeroVector;
	SetActorRotation(FRotator::ZeroRotator);
	SetActorLocation(FVector(FMath::Clamp(GetActorLocation().X, AOWSoil::MinX + 700.f, AOWSoil::MaxX - 700.f), GetActorLocation().Y, SurfaceZ));
	Soil->SetSlice(GetActorLocation().Y);
	Soil->SetShown(true);
	for (UStaticMeshComponent* S : Shell) S->SetVisibility(false);
}

void AOWMole::Ping()
{
	if (Mode == EMoleMode::Soil && (PingR < 0.f || PingR > 4000.f)) { PingR = 0.f; bPinged = true; }
}

void AOWMole::Breach(FVector2D At)
{
	const FVector2D L = At - FVector2D(GetActorLocation().X, GetActorLocation().Z);
	const FVector2D P(FMath::Clamp(L.X, -HL + 30.f, HL - 30.f), L.Y > 0.f ? HH - 60.f : Deck0 + 40.f);
	const int32 R = RoomAt(P);
	if (R == INDEX_NONE) return;
	for (const FBreach& B : Breaches) if (B.Room == R) return;   // one hole per cabin
	FBreach B; B.Room = R; B.P = P;
	B.Mark = Part(Cube, TEXT("dirt"), FLinearColor(0.35f, 0.2f, 0.12f), FVector(P.X, -HW + 12.f, P.Y + 20.f), FVector(0.5f, 0.15f, 0.5f), FRotator(35.f, 0, 0));
	Breaches.Add(B);
	Say(FString::Printf(TEXT("HULL BREACH in the %s! Leave the helm (F), go there and hold R."), *Rooms[R].Name));
}

void AOWMole::FloodTick(float Dt)
{
	for (int32 i = 0; i < Rooms.Num(); ++i)
	{
		FRoom& R = Rooms[i];
		const bool bOpen = Breaches.ContainsByPredicate([&](const FBreach& B) { return B.Room == i; });
		// Pumps clear it once it's patched; on the surface or in dock nothing pours in.
		R.Fill = FMath::Clamp(R.Fill + (bOpen && Mode == EMoleMode::Soil ? 0.035f : -0.05f) * Dt, 0.f, 1.f);
		R.Mud->SetVisibility(R.Fill > 0.01f);
		const float H = (R.Z1 - R.Z0) * FMath::Max(R.Fill, 0.01f);
		R.Mud->SetRelativeLocation(FVector((R.X0 + R.X1) * 0.5f, -35.f, R.Z0 + H * 0.5f));
		R.Mud->SetRelativeScale3D(FVector((R.X1 - R.X0 - 8.f) / 100.f, 1.7f, H / 100.f));
	}
}

void AOWMole::SwimTick(float Dt)
{
	FVector L = GetActorLocation();
	FVector2D P(L.X, L.Z);
	if (Mode == EMoleMode::Diving)
	{
		P.Y -= 260.f * Dt;
		Vel = FVector2D(0, -260.f);
		if (P.Y <= TopZ) { P.Y = TopZ; Mode = EMoleMode::Soil; Vel = FVector2D::ZeroVector; }
	}
	else if (Mode == EMoleMode::Surfacing)
	{
		P.Y += 260.f * Dt;
		Vel = FVector2D(0, 260.f);
		if (P.Y >= SurfaceZ)
		{
			P.Y = SurfaceZ; Mode = EMoleMode::Surface; Vel = FVector2D::ZeroVector;
			bHelm = true;
			CrewPos = FVector2D(HelmX, Deck1);
			Soil->SetShown(false);
			for (UStaticMeshComponent* S : Shell) S->SetVisibility(true);
		}
	}
	else
	{
		float Flood = 0.f;
		for (const FRoom& R : Rooms) Flood += R.Fill / Rooms.Num();
		const int32 S = Soil->Stratum(P);
		const float Max = 420.f * (1.f + 0.2f * EngineLv) * AOWSoil::Looseness(S) * (1.f - 0.5f * Flood);
		const FVector2D Want = (bHelm ? In.GetSafeNormal() : FVector2D::ZeroVector) * FVector2D(Max, Max * 0.75f) + FVector2D(0, -160.f * FMath::Max(0.f, Flood - 0.15f));
		Knock -= Dt;
		if (Knock <= 0.f) Vel = FMath::Vector2DInterpTo(Vel, Want, Dt, 1.6f);   // thick medium: builds up and bleeds off slowly
		P += Vel * Dt;
		P.X = FMath::Clamp(P.X, AOWSoil::MinX + 700.f, AOWSoil::MaxX - 700.f);
		P.Y = FMath::Max(P.Y, -AOWSoil::Bottom);
		// Boulders against the hull (a capsule along X).
		for (FSoilRock& K : Soil->Rocks)
		{
			if (K.bGone || FMath::Abs(K.P.X - P.X) > 1200.f || FMath::Abs(K.P.Y - P.Y) > 800.f) continue;
			const float Core = HL + 60.f - HH;
			const FVector2D Near(FMath::Clamp(K.P.X, P.X - Core, P.X + Core), P.Y);
			FVector2D D = Near - K.P;
			const float Dist = FMath::Max(D.Size(), 1.f), Pen = K.R + HH - Dist;
			if (Pen <= 0.f) continue;
			D /= Dist;
			P += D * Pen;
			const float Into = -FVector2D::DotProduct(Vel, D);
			// The drills (either end) grind what they push against; anything else is a knock on the hull.
			const bool bDrill = FMath::Abs(K.P.X - P.X) > Core && FMath::Abs(K.P.Y - P.Y) < K.R * 0.5f + 150.f;
			if (Into > 0.f) Vel += D * Into * (bDrill ? 1.f : 1.25f);
			if (bDrill && bHelm && FMath::Abs(In.X) > 0.1f && In.X * (K.P.X - P.X) > 0.f)
			{
				Spin += Dt * 900.f;
				K.HP -= Dt * (1.2f + 0.8f * DrillLv);
				if (K.HP <= 0.f) { Soil->HideRock(K); Cargo.FindOrAdd(TEXT("Stone")) += 1; Say(TEXT("+1 Stone")); }
			}
			else if (Into > 260.f + 70.f * HullLv) Breach(K.P);
		}
		for (FSoilOre& O : Soil->Ores)
			if (!O.bGone && FMath::Abs(O.P.X - P.X) < HL + 190.f && FMath::Abs(O.P.Y - P.Y) < HH + 45.f)
			{
				Soil->HideOre(O);
				Cargo.FindOrAdd(AOWSoil::KindName(O.Kind)) += 1;
				Say(FString::Printf(TEXT("+1 %s"), AOWSoil::KindName(O.Kind)));
			}
		FVector2D Hit;
		// A worm caught on a spinning drill is hurt; anywhere else it tears the hull.
		for (int32 i = 0; i < Soil->Worms.Num(); ++i)
		{
			FSoilWorm& W = Soil->Worms[i];
			const float DX = W.P.X - P.X;
			if (W.HP > 0 && W.HitCool <= 0.f && bHelm && In.X * DX > 0.f && FMath::Abs(DX) > HL - 60.f && FMath::Abs(DX) < HL + 330.f && FMath::Abs(W.P.Y - P.Y) < 180.f)
			{
				W.HP -= 1 + DrillLv; W.HitCool = 1.f; W.Retreat = 2.5f;
				if (W.HP <= 0) { Soil->KillWorm(i); Cargo.FindOrAdd(TEXT("Biomass")) += 1; Say(TEXT("Worm killed! +1 Biomass")); }
				else Say(TEXT("The drill bites into the worm"));
			}
		}
		if (Soil->TickWorms(Dt, P, Vel, bPinged, Hit))
		{
			Vel += (P - Hit).GetSafeNormal() * 260.f; Knock = 0.25f;
			Breach(Hit);
		}
		bPinged = false;
		// Going up: break the surface where the hull fits.
		if (P.Y > TopZ)
		{
			P.Y = TopZ; Vel.Y = FMath::Min(Vel.Y, 0.f);
			if (bHelm && In.Y > 0.5f)
			{
				const FVector At(P.X, L.Y, 130.f);
				if (OWFreeSpot::Blocked(GetWorld(), At, FQuat::Identity, SurfBox, this)) Say(TEXT("Something is standing above. Move along to find open ground."));
				else Mode = EMoleMode::Surfacing;
			}
		}
		if (Flood > 0.92f)
		{
			Cargo.Reset();
			for (FRoom& R : Rooms) R.Fill = 0.f;
			for (FBreach& B : Breaches) B.Mark->DestroyComponent();
			Breaches.Reset();
			Mode = EMoleMode::Docked; bInBase = true; Vel = FVector2D::ZeroVector;
			SetActorLocation(FVector(Soil->Dock.X, L.Y, Soil->Dock.Y));
			Soil->SetShown(false);
			Leave(BaseStart());
			Say(TEXT("The mole was buried. A rescue crew dragged it home; the cargo is gone."));
			return;
		}
	}
	const float Pitch = FMath::FInterpTo(GetActorRotation().Pitch, Mode == EMoleMode::Soil ? FMath::Clamp(Vel.Y / 420.f, -1.f, 1.f) * 10.f * (Vel.X >= 0.f ? 1.f : -1.f) * FMath::Min(1.f, FMath::Abs(Vel.X) / 150.f) : 0.f, Dt, 2.f);
	SetActorLocationAndRotation(FVector(P.X, L.Y, P.Y), FRotator(Pitch, 0, 0));
	if (PingR >= 0.f) { PingR += 3500.f * Dt; if (PingR > 12000.f) PingR = -9999.f; }
	Soil->TickClods(Dt, P, Vel, HL + 60.f, HH);
	Soil->UpdateLight(FVector(P.X, L.Y, P.Y), 2600.f, PingR);
}

void AOWMole::SurfaceTick(float Dt)
{
	const float Want = (bHelm ? In.Y : 0.f) * 420.f * (1.f + 0.2f * EngineLv);
	Speed = FMath::FInterpConstantTo(Speed, Want, Dt, 600.f);
	const FVector L = GetActorLocation(), Up(0, 0, 130.f - L.Z);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleDrive), false, this);
	const FCollisionObjectQueryParams O(ECC_WorldStatic);
	FRotator Rot = GetActorRotation();
	if (bHelm && In.X != 0.f)
	{
		const FRotator R2 = Rot + FRotator(0, In.X * 60.f * Dt, 0);
		if (!GetWorld()->OverlapAnyTestByObjectType(L + Up, R2.Quaternion(), O, SurfBox, Q)) Rot = R2;
	}
	Rot.Pitch = 0.f;
	FVector To = L + Rot.Vector() * Speed * Dt;
	FHitResult H;
	if (GetWorld()->SweepSingleByObjectType(H, L + Up, To + Up, Rot.Quaternion(), O, SurfBox, Q)) { Speed = 0.f; To = L; }
	To.X = FMath::Clamp(To.X, AOWSoil::MinX + 800.f, AOWSoil::MaxX - 800.f);
	SetActorLocationAndRotation(FVector(To.X, To.Y, SurfaceZ), Rot);
}

void AOWMole::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Soil.IsValid()) return;
	NoteTime -= Dt;
	Dt = FMath::Min(Dt, 0.05f);
	if (Mode == EMoleMode::Surface) SurfaceTick(Dt);
	else if (Mode != EMoleMode::Docked) SwimTick(Dt);
	FloodTick(Dt);
	Spin += Dt * (Mode == EMoleMode::Surface ? FMath::Abs(Speed) : Vel.Size()) * 1.2f;
	for (int32 i = 0; i < Drills.Num(); ++i)
		Drills[i]->SetRelativeRotation((FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(Spin)) * FRotator(i == 0 ? 90.f : -90.f, 0, 0).Quaternion()).Rotator());
	if (Crew.IsValid())
	{
		const FVector At = GetActorTransform().TransformPosition(FVector(CrewPos.X, 0.f, CrewPos.Y + 90.f));
		Crew->SetActorLocationAndRotation(At, FRotator(0, GetActorRotation().Yaw + CrewYaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
		Crew->SetActorHiddenInGame(Mode == EMoleMode::Surface);
	}
}

bool AOWMole::PlayerTick(AOWPixelSurvivor* Who, APlayerController* PC, float Dt)
{
	if (!Soil.IsValid()) return false;
	if (PC->WasInputKeyJustPressed(EKeys::F)) Use(Who);
	const bool bIn = Crew == Who;
	FString Help;
	if (bIn)
	{
		FVector2D K((PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f), (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
		if (!DebugMove.IsZero()) K = DebugMove;
		In = bHelm ? K : FVector2D::ZeroVector;
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) Ping();
		if (PC->WasInputKeyJustPressed(EKeys::C)) Dive();
		if (!bHelm && Mode == EMoleMode::Soil)
		{
			// Walking the cabins; the ladder is in the middle.
			const bool bOnFloor = FMath::IsNearlyEqual(CrewPos.Y, Deck0, 1.f) || FMath::IsNearlyEqual(CrewPos.Y, Deck1, 1.f);
			const int32 Rm = RoomAt(CrewPos);
			const float Slow = Rm != INDEX_NONE ? 1.f - 0.6f * Rooms[Rm].Fill : 1.f;
			if (FMath::Abs(CrewPos.X) < 45.f && K.Y != 0.f) { CrewPos.Y = FMath::Clamp(CrewPos.Y + K.Y * 170.f * Slow * Dt, Deck0, Deck1); CrewYaw = -90.f; }
			else if (bOnFloor) CrewPos.X = FMath::Clamp(CrewPos.X + K.X * 220.f * Slow * Dt, -HL + 45.f, HL - 45.f);
			if (bOnFloor && K.X != 0.f) CrewYaw = K.X > 0.f ? 0.f : 180.f;
			PlayCrew(!K.IsZero());
			const bool bFix = PC->IsInputKeyDown(EKeys::R) || bDebugRepair;
			for (int32 i = Breaches.Num() - 1; i >= 0; --i)
				if (Breaches[i].Room == Rm)
				{
					if (bFix) Breaches[i].Fix += Dt / 3.f;
					Help = FString::Printf(TEXT("Hold R: patch the breach  %d%%"), FMath::RoundToInt(FMath::Min(Breaches[i].Fix, 1.f) * 100.f));
					if (Breaches[i].Fix >= 1.f) { Breaches[i].Mark->DestroyComponent(); Breaches.RemoveAt(i); Say(TEXT("Breach patched, pumps are clearing the mud")); }
				}
			if (Help.IsEmpty())
				Help = (FMath::Abs(CrewPos.X - HelmX) < 90.f && CrewPos.Y > Deck1 - 10.f) ? TEXT("F: take the helm")
					: FMath::Abs(CrewPos.X) < 45.f ? TEXT("W/S: ladder") : TEXT("A/D: walk   ladder in the middle (W/S)   helm: upper right");
		}
		else
		{
			CrewYaw = 0.f;
			PlayCrew(false);
			const FVector2D At(GetActorLocation().X, GetActorLocation().Z);
			const bool bNearDock = FMath::Abs(At.X - Soil->Dock.X) < 650.f && FMath::Abs(At.Y - Soil->Dock.Y) < 350.f;
			Help = Mode == EMoleMode::Surface ? TEXT("W/S drive   A/D turn   C dive into the soil   F get out")
				: bNearDock ? TEXT("WASD swim   Space sonar   F: DOCK") : TEXT("WASD swim   Space sonar (worms hear it)   F leave the helm   hold W at the top to surface");
		}
	}
	else
	{
		const FVector P = Who->GetActorLocation();
		if (bInBase)
			Help = FVector::Dist2D(P, Soil->HatchPos()) < 260.f ? TEXT("F: board the mole")
				: FVector::Dist2D(P, Soil->BoardPos()) < 190.f ? (Mission < 0 ? FString(TEXT("F: take mission - ")) + MissionText(NextMission) : FString(TEXT("F: hand in mission")))
				: FVector::Dist2D(P, Soil->TraderPos()) < 190.f ? FString(TEXT("F: sell cargo"))
				: FVector::Dist2D(P, Soil->WorkshopPos()) < 190.f ? FString(TEXT("F: upgrade the mole")) : FString(TEXT("Haven Station: missions, trader, workshop, mole hatch"));
		else if (FVector::Dist2D(P, GetActorLocation()) < HL + 220.f) Help = TEXT("F: board the mole");
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9011, 0.f, FColor(200, 200, 200), Help);
		if (NoteTime > 0.f) GEngine->AddOnScreenDebugMessage(9012, 0.f, FColor(255, 190, 90), Note);
		GEngine->AddOnScreenDebugMessage(9013, 0.f, FColor(150, 255, 190), Status());
	}
	return bIn;
}

FString AOWMole::Status() const
{
	if (!Soil.IsValid()) return TEXT("");
	FString S;
	const FVector L = GetActorLocation();
	if (bInBase) S = TEXT("HAVEN STATION");
	else if (Mode == EMoleMode::Surface) S = TEXT("SURFACE");
	else S = FString::Printf(TEXT("DEPTH %d m   %s"), FMath::Max(0, FMath::RoundToInt(-L.Z / 100.f)), AOWSoil::StratumName(Soil->Stratum(FVector2D(L.X, L.Z))));
	if (!bInBase && Mode != EMoleMode::Surface)
	{
		const FVector2D D = Soil->Dock - FVector2D(L.X, L.Z);
		S += FString::Printf(TEXT("   station: %d m %s, %d m %s"), FMath::RoundToInt(FMath::Abs(D.X) / 100.f), D.X > 0 ? TEXT("right") : TEXT("left"), FMath::RoundToInt(FMath::Abs(D.Y) / 100.f), D.Y > 0 ? TEXT("up") : TEXT("down"));
	}
	for (const FBreach& B : Breaches) S += FString::Printf(TEXT("\nBREACH: %s, mud %d%%"), *Rooms[B.Room].Name, FMath::RoundToInt(Rooms[B.Room].Fill * 100.f));
	S += FString::Printf(TEXT("\ncredits %d   cargo:"), Credits);
	for (const TPair<FString, int32>& C : Cargo) if (C.Value) S += FString::Printf(TEXT(" %s %d"), *C.Key, C.Value);
	if (Mission >= 0) S += FString::Printf(TEXT("\nmission: %s"), *MissionText(Mission));
	return S;
}

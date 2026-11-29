#include "TDTower.h"
#include "TDBuildSlot.h"
#include "TDEnemy.h"
#include "TDProjectile.h"
#include "TDEffect.h"
#include "TDGameMode.h"
#include "Components/StaticMeshComponent.h"

namespace
{
	const FLinearColor Stone = TD::Hex(0x8E8678);
	const FLinearColor StoneLight = TD::Hex(0xC9C1B0);
	const FLinearColor Wood = TD::Hex(0x8A5A34);
	const FLinearColor WoodDark = TD::Hex(0x5E3B20);
	const FLinearColor RoofRed = TD::Hex(0xA8382C);
	const FLinearColor Iron = TD::Hex(0x3A3C40);
	const FLinearColor Purple = TD::Hex(0x5A3A8C);
	const FLinearColor Arcane = TD::Hex(0xB36BFF);
	const FLinearColor Gold = TD::Hex(0xE8B23A);

	void MakeClickable(UStaticMeshComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}

	USceneComponent* Pivot(AActor* Owner, USceneComponent* Parent, const FVector& Loc)
	{
		USceneComponent* P = NewObject<USceneComponent>(Owner, NAME_None, RF_Transient);
		P->SetupAttachment(Parent);
		P->SetRelativeLocation(Loc);
		P->RegisterComponent();
		Owner->AddInstanceComponent(P);
		return P;
	}
}

ATDTower::ATDTower()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
}

void ATDTower::Init(ETDTowerType InType, ATDBuildSlot* InSlot, int32 PaidCost)
{
	Type = InType;
	Slot = InSlot;
	Level = 1;
	Invested = PaidCost;
	RebuildVisual();
	BuildAnim = 0.f;
	ATDEffect::Spawn(GetWorld(), GetActorLocation() + FVector(0, 0, 20), TD::Hex(0xB59A74), 1.2f, 0.6f, 12, 0.f);

	// Range indicator: a ring of glowing studs.
	for (int32 i = 0; i < 48; ++i)
	{
		UStaticMeshComponent* Dot = TD::AddPart(this, Root, TD::Cylinder(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.16f, 0.16f, 0.03f), TD::Hex(0xFFE9A8), 2.5f);
		Dot->SetVisibility(false);
		RangeDots.Add(Dot);
	}
}

void ATDTower::Upgrade(int32 PaidCost)
{
	if (!CanUpgrade()) return;
	++Level;
	Invested += PaidCost;
	RebuildVisual();
	BuildAnim = 0.45f;
	ATDEffect::Spawn(GetWorld(), GetActorLocation() + FVector(0, 0, 150), Gold, 0.9f, 0.6f, 8, 5.f);
}

FTDTowerLevelStats ATDTower::GetStats() const
{
	if (const ATDGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ATDGameMode>() : nullptr)
	{
		return GM->GetEffectiveStats(Type, Level);
	}
	return TD::GetTowerStats(Type, Level);
}

void ATDTower::RebuildVisual()
{
	if (Body)
	{
		TArray<USceneComponent*> Kids;
		Body->GetChildrenComponents(true, Kids);
		for (USceneComponent* C : Kids) C->DestroyComponent();
		Body->DestroyComponent();
	}
	Orbs.Reset();
	Flags.Reset();
	Crystal = nullptr;
	Turret = Barrel = Muzzle = OrbPivot = nullptr;

	Body = Pivot(this, Root, FVector(0, 0, 8));
	bKitVisual = BuildFromKit();
	if (!bKitVisual)
	{
		switch (Type)
		{
		case ETDTowerType::Archer: BuildArcher(); break;
		case ETDTowerType::Cannon: BuildCannon(); break;
		case ETDTowerType::Mage:   BuildMage(); break;
		}
		TurretBaseZ = Turret ? Turret->GetRelativeLocation().Z : 0.f;
		BarrelRest = Barrel ? Barrel->GetRelativeLocation() : FVector::ZeroVector;
		RecoilDistance = Type == ETDTowerType::Cannon ? 14.f : 6.f;
	}
}

bool ATDTower::BuildFromKit()
{
	// Kenney tower-kit pieces are 100 units wide and stack from their base; 1.6x fills a build plot.
	constexpr float S = 1.6f;
	struct FPiece { const TCHAR* Name; float Height; };
	TArray<FPiece> Stack;
	const TCHAR* WeaponBase = nullptr;
	const TCHAR* WeaponMoving = nullptr;
	switch (Type)
	{
	case ETDTowerType::Archer: // round tower, ballista on top
		if (Level == 1) Stack = { {TEXT("tower-round-bottom-a"), 60}, {TEXT("tower-round-top-a"), 50} };
		else if (Level == 2) Stack = { {TEXT("tower-round-bottom-a"), 60}, {TEXT("tower-round-middle-a"), 60}, {TEXT("tower-round-top-b"), 50} };
		else Stack = { {TEXT("tower-round-bottom-b"), 60}, {TEXT("tower-round-middle-a"), 60}, {TEXT("tower-round-middle-b"), 60}, {TEXT("tower-round-top-c"), 53} };
		WeaponBase = TEXT("weapon-ballista"); WeaponMoving = TEXT("arrow");
		break;
	case ETDTowerType::Cannon: // square keep, cannon on top
		if (Level == 1) Stack = { {TEXT("tower-square-bottom-a"), 50}, {TEXT("tower-square-top-a"), 50} };
		else if (Level == 2) Stack = { {TEXT("tower-square-bottom-a"), 50}, {TEXT("tower-square-middle-a"), 50}, {TEXT("tower-square-top-a"), 50} };
		else Stack = { {TEXT("tower-square-bottom-c"), 50}, {TEXT("tower-square-middle-a"), 50}, {TEXT("tower-square-middle-c"), 50}, {TEXT("tower-square-top-c"), 50} };
		WeaponBase = TEXT("weapon-cannon"); WeaponMoving = TEXT("barrel");
		break;
	case ETDTowerType::Mage: // violet spire, floating crystal on top
		if (Level == 1) Stack = { {TEXT("tower-square-bottom-b"), 50}, {TEXT("tower-square-middle-b"), 50} };
		else if (Level == 2) Stack = { {TEXT("tower-square-bottom-b"), 50}, {TEXT("tower-square-middle-b"), 50}, {TEXT("tower-square-middle-b"), 50} };
		else Stack = { {TEXT("tower-square-bottom-b"), 50}, {TEXT("tower-square-middle-b"), 50}, {TEXT("tower-square-middle-c"), 50}, {TEXT("tower-square-middle-b"), 50} };
		Stack.Add({ TEXT("tower-round-crystals"), 21 });
		break;
	}

	for (const FPiece& P : Stack)
	{
		if (!TD::Art(TEXT("TowerKit"), P.Name)) return false;
	}

	float Z = 0.f;
	for (const FPiece& P : Stack)
	{
		TD::AddMesh(this, Body, TD::Art(TEXT("TowerKit"), P.Name), FVector(0, 0, Z), FRotator::ZeroRotator, FVector(S));
		Z += P.Height * S;
	}
	// Invisible hit box so the whole tower is clickable (the kit meshes have no collision).
	UStaticMeshComponent* Hit = TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, Z * 0.5f), FRotator::ZeroRotator, FVector(1.5f, 1.5f, Z / 100.f), FLinearColor::Black);
	MakeClickable(Hit);
	Hit->SetVisibility(false);

	if (Type == ETDTowerType::Mage)
	{
		// The platform's crystals are separate meshes in the kit; the big one floats and spins.
		TurretBaseZ = Z - 21.f * S - 6.f;
		Turret = Pivot(this, Body, FVector(0, 0, TurretBaseZ));
		Crystal = TD::AddMesh(this, Turret, TD::Art(TEXT("TowerKit"), TEXT("crystal")), FVector::ZeroVector, FRotator::ZeroRotator, FVector(S * (1.f + 0.12f * Level)));
		TD::SetArtGlow(Crystal, TD::Hex(0x9C5BFF) * 2.f);
		if (Level >= 2)
		{
			OrbPivot = Pivot(this, Body, FVector(0, 0, TurretBaseZ));
			for (const TCHAR* N : { TEXT("crystal-small"), TEXT("crystal-small_1"), TEXT("crystal-small_2"), TEXT("crystal-small_3") })
			{
				if (UStaticMesh* M = TD::Art(TEXT("TowerKit"), N))
				{
					UStaticMeshComponent* C = TD::AddMesh(this, OrbPivot, M, FVector::ZeroVector, FRotator::ZeroRotator, FVector(S));
					TD::SetArtGlow(C, TD::Hex(0x8FD3FF) * 1.5f);
				}
			}
		}
		if (Level >= 3)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				Orbs.Add(TD::AddPart(this, Turret, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.12f), TD::Hex(0x8FD3FF), 5.f));
			}
		}
		Muzzle = Pivot(this, Turret, FVector(0, 0, 55.f * S));
	}
	else
	{
		// Weapon models face +Y; the turret's forward is +X, so mount them yawed -90.
		const float FloorZ = Z - 30.f * S;
		TurretBaseZ = FloorZ;
		Turret = Pivot(this, Body, FVector(0, 0, FloorZ));
		USceneComponent* Mount = Pivot(this, Turret, FVector::ZeroVector);
		Mount->SetRelativeRotation(FRotator(0, -90, 0));
		const float WS = S * (Type == ETDTowerType::Cannon ? 1.25f : 1.35f);
		if (UStaticMesh* M = TD::Art(TEXT("TowerKit"), WeaponBase)) TD::AddMesh(this, Mount, M, FVector::ZeroVector, FRotator::ZeroRotator, FVector(WS));
		Barrel = Pivot(this, Turret, FVector::ZeroVector);
		BarrelRest = FVector::ZeroVector;
		RecoilDistance = Type == ETDTowerType::Cannon ? 16.f : 8.f;
		USceneComponent* BarrelMount = Pivot(this, Barrel, FVector::ZeroVector);
		BarrelMount->SetRelativeRotation(FRotator(0, -90, 0));
		if (UStaticMesh* M = TD::Art(TEXT("TowerKit"), WeaponMoving)) TD::AddMesh(this, BarrelMount, M, FVector::ZeroVector, FRotator::ZeroRotator, FVector(WS));
		Muzzle = Pivot(this, Turret, FVector(40.f * WS, 0, 40.f * WS));
	}

	if (Level >= 3)
	{
		if (UStaticMesh* Flag = TD::Art(TEXT("CastleKit"), TEXT("flag")))
		{
			Flags.Add(TD::AddMesh(this, Body, Flag, FVector(-38.f * S, 38.f * S, Z - 8.f), FRotator::ZeroRotator, FVector(S * 0.9f)));
		}
	}
	return true;
}

void ATDTower::BuildArcher()
{
	const float H = 150.f + 40.f * Level;   // wooden shaft height
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 18), FRotator::ZeroRotator, FVector(1.55f, 1.55f, 0.36f), Stone));
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 36 + H * 0.5f), FRotator::ZeroRotator, FVector(1.05f, 1.05f, H / 100.f), Wood));
	for (float Z = 70.f; Z < H; Z += 55.f)
	{
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 36 + Z), FRotator::ZeroRotator, FVector(1.1f, 1.1f, 0.06f), WoodDark);
	}
	// Corner stilts.
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector P = FRotator(0, 45 + i * 90, 0).Vector() * 62.f;
		TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, 36 + H * 0.5f), FRotator(0, 45 + i * 90, 0), FVector(0.14f, 0.14f, H / 100.f), WoodDark);
	}
	const float Top = 36 + H;
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, Top), FRotator::ZeroRotator, FVector(1.7f, 1.7f, 0.14f), WoodDark));
	const int32 Merlons = 8 + 2 * Level;
	for (int32 i = 0; i < Merlons; ++i)
	{
		const float A = i * 360.f / Merlons;
		const FVector P = FRotator(0, A, 0).Vector() * 76.f;
		TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, Top + 20), FRotator(0, A, 0), FVector(0.16f, 0.2f, 0.3f), Wood);
	}
	if (Level >= 2)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector P = FRotator(0, 45 + i * 90, 0).Vector() * 70.f;
			TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, Top + 70), FRotator::ZeroRotator, FVector(0.08f, 0.08f, 1.3f), WoodDark);
		}
		TD::AddPart(this, Body, TD::Cone(), FVector(0, 0, Top + 165), FRotator(0, 45, 0), FVector(2.1f, 2.1f, 0.95f), RoofRed);
		TD::AddPart(this, Body, TD::Sphere(), FVector(0, 0, Top + 215), FRotator::ZeroRotator, FVector(0.12f), Gold, 0.5f);
	}
	if (Level >= 3)
	{
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, Top + 250), FRotator::ZeroRotator, FVector(0.03f, 0.03f, 0.8f), WoodDark);
		Flags.Add(TD::AddPart(this, Body, TD::Cube(), FVector(0, 22, Top + 270), FRotator::ZeroRotator, FVector(0.02f, 0.42f, 0.26f), TD::Hex(0x2F6FBF)));
	}

	// The archer.
	Turret = Pivot(this, Body, FVector(0, 0, Top + 10));
	TD::AddPart(this, Turret, TD::Cylinder(), FVector(0, 0, 22), FRotator::ZeroRotator, FVector(0.26f, 0.26f, 0.42f), TD::Hex(0x3F7A3A));
	TD::AddPart(this, Turret, TD::Sphere(), FVector(0, 0, 54), FRotator::ZeroRotator, FVector(0.22f), TD::Hex(0xE2B48C));
	TD::AddPart(this, Turret, TD::Cone(), FVector(-2, 0, 66), FRotator::ZeroRotator, FVector(0.26f, 0.26f, 0.22f), TD::Hex(0x2E5C2B));
	Barrel = Pivot(this, Turret, FVector(18, 0, 34));
	TD::AddPart(this, Barrel, TD::Cylinder(), FVector(4, 0, 0), FRotator(0, 0, 0), FVector(0.03f, 0.03f, 0.62f), WoodDark);
	TD::AddPart(this, Barrel, TD::Cylinder(), FVector(-2, 0, 0), FRotator(0, 0, 0), FVector(0.008f, 0.008f, 0.58f), FLinearColor::White);
	Muzzle = Pivot(this, Turret, FVector(26, 0, 36));
}

void ATDTower::BuildCannon()
{
	const float H = 70.f + 22.f * Level;
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 22), FRotator::ZeroRotator, FVector(2.05f, 2.05f, 0.44f), Stone));
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 44 + H * 0.5f), FRotator::ZeroRotator, FVector(1.75f, 1.75f, H / 100.f), StoneLight));
	// Stone courses.
	for (float Z = 30.f; Z < H; Z += 30.f)
	{
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 44 + Z), FRotator::ZeroRotator, FVector(1.79f, 1.79f, 0.04f), Stone);
	}
	if (Level >= 2)
	{
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 44 + H * 0.2f), FRotator::ZeroRotator, FVector(1.8f, 1.8f, 0.08f), Iron);
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 44 + H * 0.8f), FRotator::ZeroRotator, FVector(1.8f, 1.8f, 0.08f), Iron);
	}
	if (Level >= 3)
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector P = FRotator(0, i * 90, 0).Vector() * 95.f;
			TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, 40 + H * 0.4f), FRotator(0, i * 90, 0), FVector(0.35f, 0.4f, (H * 0.8f + 40) / 100.f), Stone);
		}
	}
	const float Top = 44 + H;
	for (int32 i = 0; i < 10; ++i)
	{
		const float A = i * 36.f;
		const FVector P = FRotator(0, A, 0).Vector() * 80.f;
		TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, Top + 16), FRotator(0, A, 0), FVector(0.22f, 0.3f, 0.32f), StoneLight * 0.92f);
	}

	Turret = Pivot(this, Body, FVector(0, 0, Top + 4));
	TD::AddPart(this, Turret, TD::Cube(), FVector(0, 0, 14), FRotator::ZeroRotator, FVector(0.75f, 0.62f, 0.24f), Wood);
	for (int32 S = -1; S <= 1; S += 2)
	{
		TD::AddPart(this, Turret, TD::Cylinder(), FVector(-6, S * 34.f, 18), FRotator(0, 0, 90), FVector(0.42f, 0.42f, 0.08f), WoodDark);
		TD::AddPart(this, Turret, TD::Cylinder(), FVector(-6, S * 38.f, 18), FRotator(0, 0, 90), FVector(0.14f, 0.14f, 0.06f), Iron);
	}
	Barrel = Pivot(this, Turret, FVector(0, 0, 38));
	const int32 Barrels = Level >= 3 ? 2 : 1;
	for (int32 b = 0; b < Barrels; ++b)
	{
		const float Y = Barrels == 1 ? 0.f : (b == 0 ? -16.f : 16.f);
		const float W = 0.3f + 0.04f * Level;
		TD::AddPart(this, Barrel, TD::Cylinder(), FVector(30, Y, 0), FRotator(-90, 0, 0), FVector(W, W, 1.0f), Iron);
		TD::AddPart(this, Barrel, TD::Cylinder(), FVector(76, Y, 0), FRotator(-90, 0, 0), FVector(W + 0.07f, W + 0.07f, 0.1f), Iron * 1.4f);
		TD::AddPart(this, Barrel, TD::Sphere(), FVector(-22, Y, 0), FRotator::ZeroRotator, FVector(W + 0.05f), Iron);
	}
	Barrel->SetRelativeRotation(FRotator(18, 0, 0));
	Muzzle = Pivot(this, Barrel, FVector(85, 0, 0));
}

void ATDTower::BuildMage()
{
	const float H = 220.f + 50.f * Level;
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 16), FRotator::ZeroRotator, FVector(1.45f, 1.45f, 0.32f), Stone));
	MakeClickable(TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 32 + H * 0.5f), FRotator::ZeroRotator, FVector(0.92f, 0.92f, H / 100.f), StoneLight));
	TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 32 + H * 0.5f), FRotator::ZeroRotator, FVector(1.0f, 1.0f, 0.06f), Purple);
	TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 32 + H - 10), FRotator::ZeroRotator, FVector(1.02f, 1.02f, 0.08f), Purple);
	// Glowing windows facing the camera side.
	for (int32 i = 0; i < Level + 1; ++i)
	{
		const float A = 150.f + i * 30.f; // local 180 faces the camera (tower spawns at yaw -90)
		const FVector P = FRotator(0, A, 0).Vector() * 45.f;
		TD::AddPart(this, Body, TD::Cube(), FVector(P.X, P.Y, 80 + i * 55.f), FRotator(0, A, 0), FVector(0.08f, 0.14f, 0.24f), TD::Hex(0xFFC861), 3.f);
	}
	const float Top = 32 + H;
	TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, Top + 6), FRotator::ZeroRotator, FVector(1.35f, 1.35f, 0.14f), Purple);
	const int32 Spires = Level >= 2 ? 6 : 4;
	for (int32 i = 0; i < Spires; ++i)
	{
		const FVector P = FRotator(0, i * 360.f / Spires, 0).Vector() * 58.f;
		TD::AddPart(this, Body, TD::Cylinder(), FVector(P.X, P.Y, Top + 30), FRotator::ZeroRotator, FVector(0.14f, 0.14f, 0.4f), StoneLight);
		TD::AddPart(this, Body, TD::Cone(), FVector(P.X, P.Y, Top + 64), FRotator::ZeroRotator, FVector(0.2f, 0.2f, 0.32f), Purple);
	}

	Turret = Pivot(this, Body, FVector(0, 0, Top + 70));
	Crystal = TD::AddPart(this, Turret, TD::Cube(), FVector::ZeroVector, FRotator(45, 0, 45), FVector(0.32f + 0.04f * Level), Arcane, 3.f);
	if (Level >= 3)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			Orbs.Add(TD::AddPart(this, Turret, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.1f), TD::Hex(0x8FD3FF), 5.f));
		}
	}
	Muzzle = Turret;
}

ATDEnemy* ATDTower::FindTarget(float Range) const
{
	const ATDGameMode* GM = GetWorld()->GetAuthGameMode<ATDGameMode>();
	if (!GM) return nullptr;
	ATDEnemy* Best = nullptr;
	float BestDist = -1.f;
	const FVector Me = GetActorLocation();
	for (ATDEnemy* E : GM->GetLivingEnemies())
	{
		if (Type == ETDTowerType::Cannon && E->IsFlying()) continue; // artillery fires at the ground
		if (FVector::Dist2D(E->GetActorLocation(), Me) <= Range && E->GetDistance() > BestDist)
		{
			// Target the enemy furthest along the road.
			Best = E;
			BestDist = E->GetDistance();
		}
	}
	return Best;
}

void ATDTower::Fire(ATDEnemy* InTarget, const FTDTowerLevelStats& S)
{
	const FVector From = Muzzle ? Muzzle->GetComponentLocation() : GetActorLocation() + FVector(0, 0, 200);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ATDProjectile* Proj = GetWorld()->SpawnActor<ATDProjectile>(From, FRotator::ZeroRotator, P))
	{
		Proj->Init(Type, InTarget, S, Level);
	}
	Recoil = 1.f;
	if (Type == ETDTowerType::Cannon)
	{
		ATDEffect::Spawn(GetWorld(), From, TD::Hex(0xFFB347), 0.35f, 0.25f, 0, 6.f);
		ATDEffect::Spawn(GetWorld(), From + FVector(0, 0, 10), TD::Hex(0x9A948C), 0.5f, 0.6f, 0, 0.f);
	}
}

void ATDTower::UpdateRangeRing(float Range)
{
	RingRange = Range;
	for (int32 i = 0; i < RangeDots.Num(); ++i)
	{
		const FVector P = FRotator(0, i * 360.f / RangeDots.Num(), 0).Vector() * Range;
		RangeDots[i]->SetRelativeLocation(FVector(P.X, P.Y, 12.f));
	}
}

void ATDTower::ShowRange(bool bShow)
{
	bShowRange = bShow;
	if (bShow) UpdateRangeRing(GetStats().Range);
	for (UStaticMeshComponent* D : RangeDots) D->SetVisibility(bShow);
}

void ATDTower::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;

	// Pop-in when built or upgraded (ease-out-back).
	if (BuildAnim < 1.f)
	{
		BuildAnim = FMath::Min(1.f, BuildAnim + DeltaSeconds / 0.55f);
		const float T = BuildAnim - 1.f;
		const float S = 1.f + 2.70158f * T * T * T + 1.70158f * T * T;
		Body->SetRelativeScale3D(FVector(FMath::Lerp(0.6f, 1.f, BuildAnim), FMath::Lerp(0.6f, 1.f, BuildAnim), FMath::Max(0.02f, S)));
		return;
	}

	const FTDTowerLevelStats S = GetStats();
	if (bShowRange && !FMath::IsNearlyEqual(S.Range, RingRange, 1.f)) UpdateRangeRing(S.Range);

	// Idle animations.
	if (Crystal)
	{
		Turret->SetRelativeLocation(FVector(0, 0, TurretBaseZ + 8.f * FMath::Sin(Time * 2.f) + (bKitVisual ? 10.f : 0.f)));
		const float Flash = Recoil;
		if (bKitVisual)
		{
			Crystal->SetRelativeRotation(FRotator(0, Time * 60.f, 0));
			TD::SetArtGlow(Crystal, FMath::Lerp(TD::Hex(0x9C5BFF) * 2.f, FLinearColor(4.f, 3.f, 6.f), Flash));
		}
		else
		{
			Crystal->SetRelativeRotation(FRotator(45, Time * 60.f, 45));
			TD::SetPartColor(Crystal, FMath::Lerp(TD::Hex(0xB36BFF), FLinearColor::White, Flash * 0.6f), 3.f + 6.f * Flash);
		}
		for (int32 i = 0; i < Orbs.Num(); ++i)
		{
			const float A = Time * 2.2f + i * UE_TWO_PI / Orbs.Num();
			const float R = bKitVisual ? 75.f : 55.f;
			const float Up = bKitVisual ? 60.f : 0.f;
			Orbs[i]->SetRelativeLocation(FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Up + 10.f * FMath::Sin(A * 2.f)));
		}
	}
	if (OrbPivot)
	{
		OrbPivot->SetRelativeRotation(FRotator(0, -Time * 35.f, 0));
	}
	for (UStaticMeshComponent* F : Flags)
	{
		F->SetRelativeRotation(FRotator(0, 8.f * FMath::Sin(Time * 3.f), 0));
	}

	// Targeting.
	RetargetTimer -= DeltaSeconds;
	if (!Target.IsValid() || !Target->IsAlive() || FVector::Dist2D(Target->GetActorLocation(), GetActorLocation()) > S.Range || RetargetTimer <= 0.f)
	{
		Target = FindTarget(S.Range);
		RetargetTimer = 0.25f;
	}

	if (Turret && Target.IsValid() && Type != ETDTowerType::Mage)
	{
		const FVector To = Target->GetActorLocation() - Turret->GetComponentLocation();
		const float Yaw = To.Rotation().Yaw - GetActorRotation().Yaw;
		Turret->SetRelativeRotation(FMath::RInterpTo(Turret->GetRelativeRotation(), FRotator(0, Yaw, 0), DeltaSeconds, 10.f));
	}

	// Recoil.
	Recoil = FMath::Max(0.f, Recoil - DeltaSeconds * 4.f);
	if (Barrel)
	{
		Barrel->SetRelativeLocation(BarrelRest - FVector(RecoilDistance * Recoil, 0, 0));
	}

	Cooldown -= DeltaSeconds;
	if (Cooldown <= 0.f && Target.IsValid())
	{
		Fire(Target.Get(), S);
		Cooldown = S.Cooldown;
	}
}

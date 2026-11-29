#include "OWFortress.h"
#include "TDTypes.h"
#include "TDEnemy.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"

#define LOCTEXT_NAMESPACE "OW"

namespace
{
	const FLinearColor Plank = TD::Hex(0x8A5E38);
	const FLinearColor PlankDark = TD::Hex(0x5E3E24);
	const FLinearColor Iron = TD::Hex(0x3C3E44);
	const FLinearColor Brass = TD::Hex(0xB08A3E);
}

AOWFortress::AOWFortress()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
	Hull = CreateDefaultSubobject<USceneComponent>(TEXT("Hull"));
	Hull->SetupAttachment(Root);
	DeckHit = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeckHit"));
	DeckHit->SetupAttachment(Hull);
	DeckHit->SetHiddenInGame(true);
	DeckHit->SetVisibility(false);
	DeckHit->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	DeckHit->SetCollisionResponseToAllChannels(ECR_Ignore);
	DeckHit->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	// Starting layout: keep in the middle, one engine at the back, towers on the front corners.
	Modules = {
		{ EOWModule::Core, FIntPoint(3, 2) },
		{ EOWModule::Engine, FIntPoint(0, 0), EOWPowerSource::Minion },
		{ EOWModule::Engine, FIntPoint(0, 2), EOWPowerSource::Slime },
		{ EOWModule::Engine, FIntPoint(0, 4), EOWPowerSource::Furnace },
		{ EOWModule::Tower, FIntPoint(7, 0) },
		{ EOWModule::Tower, FIntPoint(7, 5) },
		{ EOWModule::Storage, FIntPoint(2, 0) },
		{ EOWModule::Workshop, FIntPoint(4, 5) },
	};
	Captives = { { EOWPowerSource::Minion, 3 }, { EOWPowerSource::Slime, 2 }, { EOWPowerSource::Bat, 2 }, { EOWPowerSource::Brute, 1 }, { EOWPowerSource::Dragon, 1 } };
}

void AOWFortress::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildVisuals();
}

// ---- Data -----------------------------------------------------------------------------------

FIntPoint AOWFortress::Footprint(EOWModule Type)
{
	switch (Type)
	{
	case EOWModule::Core:     return FIntPoint(2, 2);
	case EOWModule::Engine:   return FIntPoint(2, 2);
	case EOWModule::Workshop: return FIntPoint(2, 1);
	case EOWModule::Barracks: return FIntPoint(2, 1);
	default:                  return FIntPoint(1, 1);
	}
}

FText AOWFortress::ModuleName(EOWModule Type)
{
	switch (Type)
	{
	case EOWModule::Core:     return LOCTEXT("MCore", "核心堡");
	case EOWModule::Engine:   return LOCTEXT("MEngine", "动力舱");
	case EOWModule::Tower:    return LOCTEXT("MTower", "防御塔");
	case EOWModule::Storage:  return LOCTEXT("MStorage", "仓库");
	case EOWModule::Workshop: return LOCTEXT("MWorkshop", "工坊");
	case EOWModule::Barracks: return LOCTEXT("MBarracks", "兵营");
	case EOWModule::Rampart:  return LOCTEXT("MRampart", "城垛");
	default: return FText::GetEmpty();
	}
}

FText AOWFortress::PowerName(EOWPowerSource Source)
{
	switch (Source)
	{
	case EOWPowerSource::Furnace: return LOCTEXT("PFurnace", "火炉");
	case EOWPowerSource::Minion:  return LOCTEXT("PMinion", "骷髅苦力");
	case EOWPowerSource::Slime:   return LOCTEXT("PSlime", "史莱姆");
	case EOWPowerSource::Bat:     return LOCTEXT("PBat", "吸血蝠");
	case EOWPowerSource::Brute:   return LOCTEXT("PBrute", "骷髅重甲兵");
	case EOWPowerSource::Dragon:  return LOCTEXT("PDragon", "幼龙");
	default: return FText::GetEmpty();
	}
}

FText AOWFortress::PowerUpkeep(EOWPowerSource Source)
{
	switch (Source)
	{
	case EOWPowerSource::Furnace: return LOCTEXT("UFurnace", "木柴 2/分");
	case EOWPowerSource::Minion:  return LOCTEXT("UMinion", "骨粉 1/分");
	case EOWPowerSource::Slime:   return LOCTEXT("USlime", "杂草 1/分");
	case EOWPowerSource::Bat:     return LOCTEXT("UBat", "生肉 1/分");
	case EOWPowerSource::Brute:   return LOCTEXT("UBrute", "骨粉 2/分");
	case EOWPowerSource::Dragon:  return LOCTEXT("UDragon", "生肉 4/分");
	default: return FText::GetEmpty();
	}
}

int32 AOWFortress::PowerValue(EOWPowerSource Source)
{
	switch (Source)
	{
	case EOWPowerSource::Furnace: return 3;
	case EOWPowerSource::Minion:  return 2;
	case EOWPowerSource::Slime:   return 1;
	case EOWPowerSource::Bat:     return 2;
	case EOWPowerSource::Brute:   return 4;
	case EOWPowerSource::Dragon:  return 8;
	default: return 0;
	}
}

int32 AOWFortress::GetTotalPower() const
{
	int32 P = 0;
	for (const FOWPlacedModule& M : Modules) if (M.Type == EOWModule::Engine) P += PowerValue(M.Power);
	return P;
}

bool AOWFortress::SetPowerSource(int32 ModuleIndex, EOWPowerSource Source)
{
	if (!Modules.IsValidIndex(ModuleIndex) || Modules[ModuleIndex].Type != EOWModule::Engine) return false;
	FOWPlacedModule& M = Modules[ModuleIndex];
	if (M.Power == Source) return true;
	if (NeedsCaptive(Source) && GetCaptives(Source) <= 0) return false;
	if (NeedsCaptive(M.Power)) Captives.FindOrAdd(M.Power) += 1;   // old worker back to the pen
	if (NeedsCaptive(Source)) Captives.FindOrAdd(Source) -= 1;
	M.Power = Source;
	RebuildVisuals();
	return true;
}

int32 AOWFortress::CountModules(EOWModule Type) const
{
	int32 N = 0;
	for (const FOWPlacedModule& M : Modules) N += M.Type == Type;
	return N;
}

int32 AOWFortress::FindModuleAt(FIntPoint Cell) const
{
	for (int32 i = 0; i < Modules.Num(); ++i)
	{
		const FIntPoint F = Footprint(Modules[i].Type);
		const FIntPoint C = Modules[i].Cell;
		if (Cell.X >= C.X && Cell.X < C.X + F.X && Cell.Y >= C.Y && Cell.Y < C.Y + F.Y) return i;
	}
	return INDEX_NONE;
}

bool AOWFortress::CanPlace(EOWModule Type, FIntPoint Cell) const
{
	const FIntPoint F = Footprint(Type);
	if (Cell.X < 0 || Cell.Y < 0 || Cell.X + F.X > GridSize.X || Cell.Y + F.Y > GridSize.Y) return false;
	if (Type == EOWModule::Core && CountModules(EOWModule::Core) > 0) return false;
	for (int32 X = 0; X < F.X; ++X) for (int32 Y = 0; Y < F.Y; ++Y)
	{
		if (FindModuleAt(Cell + FIntPoint(X, Y)) != INDEX_NONE) return false;
	}
	return true;
}

bool AOWFortress::PlaceModule(EOWModule Type, FIntPoint Cell)
{
	if (!CanPlace(Type, Cell)) return false;
	Modules.Add({ Type, Cell });
	RebuildVisuals();
	return true;
}

bool AOWFortress::RemoveModuleAt(FIntPoint Cell)
{
	const int32 Idx = FindModuleAt(Cell);
	if (Idx == INDEX_NONE || Modules[Idx].Type == EOWModule::Core) return false;
	Modules.RemoveAt(Idx);
	RebuildVisuals();
	return true;
}

FVector AOWFortress::DeckLocal(FIntPoint Cell, FIntPoint Size) const
{
	// Grid X runs along the fortress's forward axis (+X), cell (0,0) at the back-left.
	const float X = (Cell.X + Size.X * 0.5f - GridSize.X * 0.5f) * CellSize;
	const float Y = (Cell.Y + Size.Y * 0.5f - GridSize.Y * 0.5f) * CellSize;
	return FVector(X, Y, DeckZ);
}

FVector AOWFortress::CellToWorld(FIntPoint Cell) const
{
	return Hull->GetComponentTransform().TransformPosition(DeckLocal(Cell, FIntPoint(1, 1)));
}

bool AOWFortress::WorldToCell(FVector World, FIntPoint& OutCell) const
{
	const FVector L = Hull->GetComponentTransform().InverseTransformPosition(World);
	const int32 X = FMath::FloorToInt(L.X / CellSize + GridSize.X * 0.5f);
	const int32 Y = FMath::FloorToInt(L.Y / CellSize + GridSize.Y * 0.5f);
	OutCell = FIntPoint(X, Y);
	return X >= 0 && Y >= 0 && X < GridSize.X && Y < GridSize.Y;
}

void AOWFortress::MoveTo(FVector InDestination)
{
	Destination = InDestination;
	bMoving = GetTotalPower() > 0;
}

// ---- Visuals --------------------------------------------------------------------------------

UStaticMeshComponent* AOWFortress::Part(UStaticMesh* Mesh, USceneComponent* Parent, const FVector& Loc, const FRotator& Rot, const FVector& Scale, bool bTinted, const FLinearColor& C, float Emissive)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* P = bTinted ? TD::AddPart(this, Parent, Mesh, Loc, Rot, Scale, C, Emissive) : TD::AddMesh(this, Parent, Mesh, Loc, Rot, Scale);
	Built.Add(P);
	return P;
}

void AOWFortress::RebuildVisuals()
{
	for (USceneComponent* C : Built) if (IsValid(C)) C->DestroyComponent();
	Built.Reset();
	Wheels.Reset();
	Turrets.Reset();
	Furnaces.Reset();
	Treadwheels.Reset();
	Workers.Reset();
	BuildHull();
	for (const FOWPlacedModule& M : Modules) BuildModule(M);
}

void AOWFortress::BuildHull()
{
	const float L = GridSize.X * CellSize, W = GridSize.Y * CellSize;
	// Deck: planks across the beam, with dark seams, on a heavy timber frame.
	for (int32 i = 0; i < GridSize.X * 3; ++i)
	{
		const float X = -L * 0.5f + (i + 0.5f) * (L / (GridSize.X * 3));
		Part(TD::Cube(), Hull, FVector(X, 0, DeckZ - 8), FRotator::ZeroRotator, FVector(L / (GridSize.X * 3) / 100.f * 0.96f, W / 100.f, 0.16f), true, i % 2 ? Plank : Plank * 0.9f);
	}
	Part(TD::Cube(), Hull, FVector(0, 0, DeckZ - 40), FRotator::ZeroRotator, FVector(L / 100.f + 0.2f, W / 100.f + 0.2f, 0.5f), true, PlankDark);
	// Hull sides with iron bands, and a prow ram at the front.
	for (int32 S = -1; S <= 1; S += 2)
	{
		Part(TD::Cube(), Hull, FVector(0, S * (W * 0.5f + 12.f), DeckZ - 30), FRotator::ZeroRotator, FVector(L / 100.f + 0.3f, 0.24f, 1.0f), true, PlankDark * 1.1f);
		for (int32 i = 0; i <= GridSize.X; i += 2)
		{
			Part(TD::Cube(), Hull, FVector(-L * 0.5f + i * CellSize, S * (W * 0.5f + 26.f), DeckZ - 30), FRotator::ZeroRotator, FVector(0.14f, 0.06f, 1.04f), true, Iron);
		}
	}
	Part(TD::Cube(), Hull, FVector(L * 0.5f + 60.f, 0, DeckZ - 50), FRotator(0, 45, 0), FVector(1.5f, 1.5f, 0.8f), true, PlankDark);
	Part(TD::Cone(), Hull, FVector(L * 0.5f + 150.f, 0, DeckZ - 50), FRotator(-90, 0, 0), FVector(0.7f, 0.7f, 1.2f), true, Iron);
	// Big spoked wheels.
	const int32 PerSide = FMath::Max(2, GridSize.X / 2);
	for (int32 S = -1; S <= 1; S += 2)
	{
		for (int32 i = 0; i < PerSide; ++i)
		{
			const float X = -L * 0.5f + (i + 0.5f) * (L / PerSide);
			USceneComponent* Axle = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
			Axle->SetupAttachment(Hull);
			Axle->SetRelativeLocation(FVector(X, S * (W * 0.5f + 70.f), 110.f));
			Axle->RegisterComponent();
			AddInstanceComponent(Axle);
			Built.Add(Axle);
			Wheels.Add(Axle);
			Part(TD::Cylinder(), Axle, FVector::ZeroVector, FRotator(0, 0, 90), FVector(2.2f, 2.2f, 0.32f), true, PlankDark);
			Part(TD::Cylinder(), Axle, FVector(0, S * 4.f, 0), FRotator(0, 0, 90), FVector(2.3f, 2.3f, 0.2f), true, Iron);
			Part(TD::Cylinder(), Axle, FVector(0, S * 18.f, 0), FRotator(0, 0, 90), FVector(0.5f, 0.5f, 0.16f), true, Brass);
			for (int32 k = 0; k < 4; ++k)
			{
				Part(TD::Cube(), Axle, FVector(0, S * 16.f, 0), FRotator(k * 45.f, 0, 0), FVector(0.14f, 0.06f, 2.0f), true, Plank);
			}
		}
	}
	// Invisible box over the deck for clicks.
	DeckHit->SetStaticMesh(TD::Cube());
	DeckHit->SetRelativeLocation(FVector(0, 0, DeckZ));
	DeckHit->SetRelativeScale3D(FVector(L / 100.f, W / 100.f, 0.3f));
}

void AOWFortress::BuildModule(const FOWPlacedModule& M)
{
	const FIntPoint F = Footprint(M.Type);
	const FVector C = DeckLocal(M.Cell, F);
	USceneComponent* Hold = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
	Hold->SetupAttachment(Hull);
	Hold->SetRelativeLocation(C);
	Hold->RegisterComponent();
	AddInstanceComponent(Hold);
	Built.Add(Hold);
	auto Art = [&](const TCHAR* Kit, const TCHAR* Name, const FVector& Loc, float Yaw, float Scale, USceneComponent* Parent = nullptr)
	{
		return Part(TD::Art(Kit, Name), Parent ? Parent : Hold, Loc, FRotator(0, Yaw, 0), FVector(Scale), false);
	};

	switch (M.Type)
	{
	case EOWModule::Core:
		Art(TEXT("CastleKit"), TEXT("tower-square-base"), FVector::ZeroVector, 0, 2.6f);
		Art(TEXT("CastleKit"), TEXT("tower-square-mid-windows"), FVector(0, 0, 101 * 2.6f), 0, 2.6f);
		Art(TEXT("CastleKit"), TEXT("tower-square-top-roof-high-windows"), FVector(0, 0, 202 * 2.6f), 0, 2.6f);
		Art(TEXT("CastleKit"), TEXT("flag-wide"), FVector(0, 0, 310 * 2.6f), 0, 2.f);
		break;
	case EOWModule::Engine:
		BuildPowerBay(Hold, M.Power);
		break;
	case EOWModule::Tower:
	{
		Art(TEXT("TowerKit"), TEXT("tower-round-bottom-a"), FVector::ZeroVector, 0, 1.5f);
		Art(TEXT("TowerKit"), TEXT("tower-round-top-b"), FVector(0, 0, 60 * 1.5f), 0, 1.5f);
		USceneComponent* Turret = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
		Turret->SetupAttachment(Hold);
		Turret->SetRelativeLocation(FVector(0, 0, 110 * 1.5f - 30.f));
		Turret->RegisterComponent();
		AddInstanceComponent(Turret);
		Built.Add(Turret);
		Turrets.Add(Turret);
		// Kit weapons face +Y; turn them onto the turret's +X.
		Part(TD::Art(TEXT("TowerKit"), TEXT("weapon-ballista")), Turret, FVector::ZeroVector, FRotator(0, -90, 0), FVector(2.f), false);
		Part(TD::Art(TEXT("TowerKit"), TEXT("arrow")), Turret, FVector::ZeroVector, FRotator(0, -90, 0), FVector(2.f), false);
		break;
	}
	case EOWModule::Storage:
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector P((i % 2 - 0.5f) * 80.f, (i / 2 - 0.5f) * 80.f, 35.f);
			Part(TD::Cube(), Hold, P, FRotator(0, i * 7.f, 0), FVector(0.7f), true, Plank * (i % 2 ? 1.f : 0.85f));
			Part(TD::Cube(), Hold, P, FRotator(0, i * 7.f, 0), FVector(0.72f, 0.72f, 0.1f), true, Iron);
		}
		Part(TD::Cube(), Hold, FVector(0, 0, 105), FRotator(0, 20, 0), FVector(0.6f), true, Plank * 0.95f);
		Art(TEXT("NatureKit"), TEXT("pot_large"), FVector(60, 70, 5), 0, 1.3f);
		break;
	case EOWModule::Workshop:
		Art(TEXT("NatureKit"), TEXT("tent_detailedOpen"), FVector(0, 0, 10), 90, 2.4f);
		Art(TEXT("NatureKit"), TEXT("log_stack"), FVector(-120, 60, 8), 0, 1.6f);
		Part(TD::Cube(), Hold, FVector(120, -40, 40), FRotator::ZeroRotator, FVector(0.5f, 0.3f, 0.5f), true, Iron); // anvil block
		break;
	case EOWModule::Barracks:
		Art(TEXT("NatureKit"), TEXT("tent_detailedClosed"), FVector(-60, 0, 10), 90, 2.4f);
		Art(TEXT("NatureKit"), TEXT("tent_smallClosed"), FVector(110, 0, 10), 90, 2.2f);
		Art(TEXT("CastleKit"), TEXT("flag-pennant"), FVector(0, 80, 0), 0, 1.6f);
		break;
	case EOWModule::Rampart:
		Art(TEXT("CastleKit"), TEXT("wall-narrow-wood"), FVector::ZeroVector, 0, 1.6f);
		break;
	default:
		break;
	}
}

void AOWFortress::BuildPowerBay(USceneComponent* Hold, EOWPowerSource Source)
{
	if (Source == EOWPowerSource::Furnace)
	{
		// Wood-fired boiler: iron drum, glowing firebox, twin smokestacks.
		Part(TD::Cylinder(), Hold, FVector(0, 0, 70), FRotator(90, 0, 0), FVector(1.8f, 1.8f, 2.8f), true, Iron);
		for (int32 i = -1; i <= 1; ++i) Part(TD::Cylinder(), Hold, FVector(i * 90.f, 0, 70), FRotator(90, 0, 0), FVector(1.9f, 1.9f, 0.12f), true, Brass);
		Furnaces.Add(Part(TD::Cube(), Hold, FVector(-150, 0, 50), FRotator::ZeroRotator, FVector(0.5f, 1.1f, 0.8f), true, TD::Hex(0xFF8A2A), 6.f));
		for (int32 S = -1; S <= 1; S += 2)
		{
			Part(TD::Cylinder(), Hold, FVector(60, S * 50.f, 200), FRotator::ZeroRotator, FVector(0.4f, 0.4f, 1.8f), true, Iron * 1.2f);
			Part(TD::Cylinder(), Hold, FVector(60, S * 50.f, 292), FRotator::ZeroRotator, FVector(0.55f, 0.55f, 0.1f), true, Brass);
		}
		return;
	}

	// Creature power: a tall wooden treadwheel on an A-frame (flyers hover above a crank).
	const bool bFlyer = Source == EOWPowerSource::Bat || Source == EOWPowerSource::Dragon;
	for (int32 S = -1; S <= 1; S += 2)
	{
		Part(TD::Cube(), Hold, FVector(-60, S * 120.f, 120), FRotator(0, 0, S * 8.f), FVector(0.16f, 0.16f, 2.4f), true, PlankDark);
		Part(TD::Cube(), Hold, FVector(60, S * 120.f, 120), FRotator(0, 0, S * 8.f), FVector(0.16f, 0.16f, 2.4f), true, PlankDark);
		Part(TD::Cube(), Hold, FVector(0, S * 120.f, 220), FRotator::ZeroRotator, FVector(1.4f, 0.14f, 0.14f), true, PlankDark);
	}
	USceneComponent* Wheel = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
	Wheel->SetupAttachment(Hold);
	Wheel->SetRelativeLocation(FVector(0, 0, bFlyer ? 70.f : 125.f));
	Wheel->RegisterComponent();
	AddInstanceComponent(Wheel);
	Built.Add(Wheel);
	Treadwheels.Add(Wheel);
	const float R = bFlyer ? 0.6f : 1.15f; // wheel radius in hundreds
	// Open rims (16 short planks per side) and spokes, so the worker inside stays visible.
	for (int32 S = -1; S <= 1; S += 2)
	{
		for (int32 k = 0; k < 16; ++k)
		{
			const float A = k * 22.5f;
			Part(TD::Cube(), Wheel, FRotator(A, 0, 0).RotateVector(FVector(0, 0, R * 100.f)) + FVector(0, S * 95.f, 0), FRotator(A, 0, 0), FVector(R * 0.42f, 0.1f, 0.12f), true, Plank);
		}
		for (int32 k = 0; k < 3; ++k)
		{
			Part(TD::Cube(), Wheel, FVector(0, S * 97.f, 0), FRotator(k * 60.f, 0, 0), FVector(0.08f, 0.06f, R * 2.f), true, PlankDark);
		}
		Part(TD::Cylinder(), Wheel, FVector(0, S * 100.f, 0), FRotator(0, 0, 90), FVector(0.35f, 0.35f, 0.1f), true, Iron);
	}
	for (int32 k = 0; k < 12; ++k)
	{
		const float A = k * 30.f;
		const FVector Rung = FRotator(A, 0, 0).RotateVector(FVector(0, 0, R * 95.f));
		Part(TD::Cube(), Wheel, Rung, FRotator(A, 0, 0), FVector(0.12f, 1.9f, 0.06f), true, Plank * 0.95f);
	}

	// The worker: a captured creature running (or flapping) in place.
	USkeletalMesh* Mesh = nullptr;
	UAnimSequence* Anim = nullptr;
	float Scale = 1.f, Z = 0.f;
	switch (Source)
	{
	case EOWPowerSource::Minion: Mesh = TD::ArtSkeletal(TEXT("Skeleton_Minion")); Anim = TD::ArtAnim(TEXT("Rig_Medium_MovementBasic_Anim_Running_A")); Scale = 40.f; Z = 30.f; break;
	case EOWPowerSource::Brute:  Mesh = TD::ArtSkeletal(TEXT("Skeleton_Warrior")); Anim = TD::ArtAnim(TEXT("Rig_Medium_MovementBasic_Anim_Walking_A")); Scale = 40.f; Z = 30.f; break;
	case EOWPowerSource::Slime:  Mesh = TD::ArtSkeletalAt(TEXT("Creatures/Slime/Slime")); Anim = TD::ArtAnimAt(TEXT("Creatures/Slime/Slime_Anim_Armature_Slime_Walk")); Scale = 0.45f; Z = 25.f; break;
	case EOWPowerSource::Bat:    Mesh = TD::ArtSkeletalAt(TEXT("Creatures/Bat/Bat")); Anim = TD::ArtAnimAt(TEXT("Creatures/Bat/Bat_Anim_BatArmature_Bat_Flying")); Scale = 0.3f; Z = 150.f; break;
	case EOWPowerSource::Dragon: Mesh = TD::ArtSkeletalAt(TEXT("Creatures/Dragon/Dragon")); Anim = TD::ArtAnimAt(TEXT("Creatures/Dragon/Dragon_Anim_DragonArmature_Dragon_Flying")); Scale = 0.42f; Z = 140.f; break;
	default: break;
	}
	if (Mesh && Anim)
	{
		USkeletalMeshComponent* W = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
		W->SetSkeletalMeshAsset(Mesh);
		W->SetupAttachment(Hold);
		W->SetRelativeLocation(FVector(0, 0, Z));
		W->SetRelativeRotation(FRotator(0, -90.f, 0)); // models face +Y; the wheel turns about Y so it runs toward +X
		W->SetRelativeScale3D(FVector(Scale));
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->RegisterComponent();
		AddInstanceComponent(W);
		W->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		W->PlayAnimation(Anim, true);
		Built.Add(W);
		Workers.Add(W);
	}
	if (bFlyer)
	{
		for (int32 S = -1; S <= 1; S += 2) Part(TD::Cylinder(), Hold, FVector(0, S * 30.f, 115), FRotator(0, 0, S * 12.f), FVector(0.04f, 0.04f, 0.9f), true, Iron);
	}
}

// ---- Tick -----------------------------------------------------------------------------------

void AOWFortress::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;

	float Moved = 0.f;
	if (bMoving)
	{
		const FVector To = (Destination - GetActorLocation()) * FVector(1, 1, 0);
		if (To.Size() < 60.f || GetTotalPower() == 0)
		{
			bMoving = false;
		}
		else
		{
			// Turn toward the target, then roll forward (slower while turning hard).
			const float TargetYaw = To.Rotation().Yaw;
			const float Delta = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, TargetYaw);
			SetActorRotation(FRotator(0, GetActorRotation().Yaw + FMath::Clamp(Delta, -40.f * DeltaSeconds, 40.f * DeltaSeconds), 0));
			const float Step = FMath::Min(To.Size(), GetSpeed() * DeltaSeconds * FMath::Clamp(1.f - FMath::Abs(Delta) / 120.f, 0.15f, 1.f));
			SetActorLocation(GetActorLocation() + GetActorForwardVector() * Step);
			Moved = Step;
		}
	}

	WheelAngle += Moved / 110.f * 57.3f;
	for (USceneComponent* W : Wheels) W->SetRelativeRotation(FRotator(-WheelAngle, 0, 0));
	Hull->SetRelativeLocation(FVector(0, 0, bMoving ? 4.f * FMath::Abs(FMath::Sin(Time * 6.f)) : 0.f));
	for (USceneComponent* T : Treadwheels) T->AddRelativeRotation(FRotator((bMoving ? -160.f : -25.f) * DeltaSeconds, 0, 0));
	for (USkeletalMeshComponent* W : Workers) W->SetPlayRate(bMoving ? 1.5f : 0.5f);
	for (UStaticMeshComponent* F : Furnaces)
	{
		TD::SetPartColor(F, TD::Hex(0xFF8A2A), (bMoving ? 9.f : 4.f) + 2.f * FMath::Sin(Time * 9.f));
	}

	// Towers track the nearest enemy (firing is left for the combat system).
	AActor* Nearest = nullptr;
	float Best = 1800.f;
	for (TActorIterator<ATDEnemy> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (It->IsAlive() && D < Best) { Best = D; Nearest = *It; }
	}
	for (USceneComponent* T : Turrets)
	{
		const float Yaw = Nearest ? (Nearest->GetActorLocation() - T->GetComponentLocation()).Rotation().Yaw - GetActorRotation().Yaw
		                          : 25.f * FMath::Sin(Time * 0.5f + T->GetRelativeLocation().Y);
		T->SetRelativeRotation(FMath::RInterpTo(T->GetRelativeRotation(), FRotator(0, Yaw, 0), DeltaSeconds, 4.f));
	}
}

#undef LOCTEXT_NAMESPACE

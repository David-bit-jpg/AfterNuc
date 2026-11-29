#include "WLRover.h"
#include "WLPlayer.h"
#include "WLRadiation.h"
#include "WLSurvivalComponent.h"
#include "WLData.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "IsoSprite/IsoSpriteTypes.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

AWLRover::AWLRover()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Map = CreateDefaultSubobject<UIsoTileMapComponent>(TEXT("Interior"));
	Map->SetupAttachment(RootComponent);
	Map->bGenerateGround = false;
	Map->bEnableVision = false;
	Map->Margin = 0;
	Map->DefaultFloor = NAME_None;
	Map->RoofRevealMargin = 1.2f;
	Deck = CreateDefaultSubobject<UBoxComponent>(TEXT("Deck"));
	Deck->SetupAttachment(RootComponent);
	Deck->SetBoxExtent(FVector(W * 50.f, D * 50.f, 6.f));
	Deck->SetRelativeLocation(FVector(W * 50.f, D * 50.f, DeckZ - 6.f));
	Deck->SetCollisionProfileName(TEXT("BlockAll"));
}

void AWLRover::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

bool AWLRover::Install(FName Part)
{
	if (Installed.Contains(Part)) return false;
	Installed.Add(Part);
	Rebuild();
	return true;
}

void AWLRover::Rebuild()
{
	using namespace IsoSprite;
	for (FBreach& B : Breaches) Map->SetSpriteVisible(B.Sprite, false);
	Breaches.Reset();
	HullEdges.Reset();
	Map->ResetMap(FIntPoint(W, D));
	for (int32 y = 0; y < D; ++y) for (int32 x = 0; x < W; ++x) Map->SetFloor(x, y, TEXT("metal"));
	auto Wall = [&](int32 X, int32 Y, bool bAxisX, const TCHAR* Side, const TCHAR* Kind, bool bInterior = false)
	{
		FIsoWall Wl;
		Wl.Cell = FIntPoint(X, Y);
		Wl.Axis = bAxisX ? EIsoWallAxis::X : EIsoWallAxis::Y;
		Wl.Sprite = bInterior ? FName(*FString::Printf(TEXT("wall_int_%s_%s"), bAxisX ? TEXT("x") : TEXT("y"), Kind))
			: FName(*FString::Printf(TEXT("wall_hull_%s_%s_%s"), bAxisX ? TEXT("x") : TEXT("y"), Side, Kind));
		Wl.bDoorway = FCString::Strcmp(Kind, TEXT("door")) == 0;
		Wl.Building = 0;
		Map->SetWall(Wl);
		if (!bInterior)
		{
			const FVector Mid = bAxisX ? FVector(X * 100.f + 50.f, Y * 100.f, 0) : FVector(X * 100.f, Y * 100.f + 50.f, 0);
			const FVector In = bAxisX ? FVector(0, Y == 0 ? 1 : -1, 0) : FVector(X == 0 ? 1 : -1, 0, 0);
			HullEdges.Add({ Mid, In });
		}
	};
	if (Has(TEXT("hull")))
	{
		for (int32 x = 0; x < W; ++x)
		{
			Wall(x, 0, true, TEXT("n"), (x >= 1 && x <= 3) ? TEXT("window") : TEXT("plain"));   // windscreen
			Wall(x, D, true, TEXT("s"), x == 2 ? TEXT("door") : TEXT("plain"));                  // rear hatch
			Wall(x, 3, true, TEXT("n"), x == 2 ? TEXT("door") : TEXT("plain"), true);            // cockpit bulkhead
		}
		for (int32 y = 0; y < D; ++y)
		{
			Wall(0, y, false, TEXT("n"), (y == 1 || y == 5) ? TEXT("window") : TEXT("plain"));
			Wall(W, y, false, TEXT("s"), (y == 1 || y == 5) ? TEXT("window") : TEXT("plain"));
		}
		FIsoBuilding B; B.Min = FIntPoint(0, 0); B.Max = FIntPoint(W, D); B.RoofSprite = TEXT("roof_5x8_hull_x"); B.Kind = TEXT("Rover");
		Map->AddBuilding(B);
	}
	Map->AddObjectAt(TEXT("prop_rovconsole_2"), FVector2D(2.5, 0.55), true);
	for (const FVector2D& P : { FVector2D(-0.25, 1.4), FVector2D(W + 0.25, 1.4), FVector2D(-0.25, D - 1.4), FVector2D(W + 0.25, D - 1.4) })
		Map->AddObjectAt(TEXT("prop_wheel_0"), P, false);
	if (Has(TEXT("engine"))) Map->AddObjectAt(TEXT("prop_engine_0"), FVector2D(1.1, D - 0.55), true);
	if (Has(TEXT("scrubber"))) Map->AddObjectAt(TEXT("prop_scrubber_0"), FVector2D(3.9, D - 0.35), true);
	if (Has(TEXT("storage"))) Map->AddObjectAt(TEXT("prop_storage_3"), FVector2D(W - 0.4, 4.2), true);
	if (Has(TEXT("bed"))) Map->AddObjectAt(TEXT("prop_bed_0"), FVector2D(0.55, 5.2), true);
	Map->Build();
	SyncMap();
}

void AWLRover::SyncMap() { Map->SetLayerOffset(GetActorLocation() + FVector(0, 0, DeckZ)); }

bool AWLRover::IsInside(const FVector& P) const
{
	const FVector L = P - GetActorLocation();
	return L.X > 0.f && L.Y > 0.f && L.X < W * 100.f && L.Y < D * 100.f;
}

float AWLRover::OutsideRadiation() const
{
	const UWLRadiationSubsystem* Rad = GetWorld() ? GetWorld()->GetSubsystem<UWLRadiationSubsystem>() : nullptr;
	return Rad ? Rad->GetOutdoorRadiation(Center()) : 0.f;
}

float AWLRover::InteriorRadiation() const
{
	const float Out = OutsideRadiation();
	return Has(TEXT("hull")) ? Out * Contamination : Out;
}

void AWLRover::Tick(float Dt)
{
	Super::Tick(Dt);
	DamageCooldown = FMath::Max(0.f, DamageCooldown - Dt);
	if (Has(TEXT("hull")))
	{
		// Breaches let outside air in; the scrubber (or slow natural settling) cleans it.
		const float Out = OutsideRadiation();
		Contamination += Breaches.Num() * 0.05f * Dt * FMath::Clamp(Out / 0.5f, 0.f, 1.f);
		float Clean = 0.004f;
		if (Has(TEXT("scrubber")))
		{
			Clean = 0.03f;
			if (AWLPlayer* P = AWLPlayer::Get(this)) if (P->Survival->HasEffect(TEXT("scrubber_mk2"))) Clean = 0.06f;
		}
		Contamination = FMath::Clamp(Contamination - Clean * Dt, 0.f, 1.f);
	}
	else Contamination = 1.f;
	// Cutaway and roof for the player (in rover-local coordinates).
	if (AWLPlayer* P = AWLPlayer::Get(this))
		Map->UpdateView(P->GetActorLocation() - FVector(0, 0, 90.f) - Map->GetLayerOffset(), 0.f, Dt);
}

FVector AWLRover::SeatLocation() const { return L2W(2.5f, 1.25f, 92.f); }

float AWLRover::Drive(const FVector& Dir, float Dt, AActor* Driver)
{
	if (!Has(TEXT("engine")) || Fuel <= 0.f || Dir.IsNearlyZero()) return 0.f;
	UWorld* World = GetWorld();
	const FVector Delta = Dir.GetSafeNormal2D() * Speed * Dt;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(RoverDrive), false, this);
	if (Driver) Q.AddIgnoredActor(Driver);
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(W * 50.f - 8.f, D * 50.f - 8.f, 110.f));
	const FVector Start = Center() + FVector(0, 0, DeckZ + 125.f);
	FVector Move = FVector::ZeroVector;
	for (const FVector& Try : { Delta, FVector(Delta.X, 0, 0), FVector(0, Delta.Y, 0) })
	{
		if (Try.IsNearlyZero()) continue;
		FHitResult Hit;
		if (!World->SweepSingleByChannel(Hit, Start, Start + Try, FQuat::Identity, ECC_Pawn, Shape, Q)) { Move = Try; break; }
	}
	if (Move.IsNearlyZero()) return 0.f;
	SetActorLocation(GetActorLocation() + Move);
	SyncMap();
	// Passengers ride along.
	if (AWLPlayer* P = AWLPlayer::Get(this))
		if (IsInside(P->GetActorLocation() - Move)) P->SetActorLocation(P->GetActorLocation() + Move, false, nullptr, ETeleportType::TeleportPhysics);
	const float Dist = Move.Size();
	Fuel = FMath::Max(0.f, Fuel - Dist / 100.f * FuelPerMeter);
	return Dist;
}

void AWLRover::DamageHull(const FVector& From, float Chance)
{
	if (!Has(TEXT("hull")) || DamageCooldown > 0.f || HullEdges.Num() == 0) return;
	DamageCooldown = 1.5f;
	if (AWLPlayer* P = AWLPlayer::Get(this)) if (P->Survival->HasEffect(TEXT("rune_plating"))) Chance *= 0.5f;
	if (FMath::FRand() > Chance) { if (AWLPlayer* P = AWLPlayer::Get(this)) P->AddMessage(TEXT("咚！有东西在撞车体……")); return; }
	const FVector L = From - GetActorLocation();
	int32 Best = INDEX_NONE; float BestD = 1e9f;
	for (int32 i = 0; i < HullEdges.Num(); ++i)
	{
		if (Breaches.ContainsByPredicate([i](const FBreach& B) { return B.Edge == i; })) continue;
		const float Dd = FVector::Dist2D(HullEdges[i].Mid, L);
		if (Dd < BestD) { BestD = Dd; Best = i; }
	}
	if (Best == INDEX_NONE) return;
	FBreach B;
	B.Edge = Best;
	B.Sprite = Map->AddSprite(TEXT("prop_breach"), HullEdges[Best].Mid + HullEdges[Best].Inward * 14.f);
	Map->FlushChanges();
	Breaches.Add(B);
	if (AWLPlayer* P = AWLPlayer::Get(this)) P->AddMessage(TEXT("车体被撞破了！辐射在漏进来——快去修补"), FColor(255, 120, 80));
}

void AWLRover::GatherInteractions(const FVector& Feet, TArray<FWLInteraction>& Out)
{
	if (FVector::Dist2D(Feet, Center()) > 900.f) return;
	auto AddI = [&](FName Kind, const FVector& Pos, const FString& Label, int32 Index = INDEX_NONE, float Hold = 0.f, float Range = 160.f)
	{
		FWLInteraction I; I.Kind = Kind; I.Pos = Pos; I.Label = Label; I.Index = Index; I.HoldTime = Hold; I.Range = Range; I.Host = this;
		Out.Add(I);
	};
	const AWLPlayer* P = AWLPlayer::Get(this);
	const bool bDriving = P && P->DrivenRover.Get() == this;
	AddI(TEXT("drive"), L2W(2.5f, 1.2f), bDriving ? TEXT("下车（停止驾驶）") : (Has(TEXT("engine")) ? (Fuel > 0.f ? TEXT("驾驶") : TEXT("驾驶（没油了）")) : TEXT("驾驶台（还没装发动机）")));
	AddI(TEXT("install"), L2W(2.5f, 5.0f), FString::Printf(TEXT("安装部件（已装 %d/%d）"), Installed.Num(), FWLDatabase::Get().RoverParts.Num()), INDEX_NONE, 0.f, 200.f);
	AddI(TEXT("refuel"), L2W(2.5f, D + 0.6f), FString::Printf(TEXT("加油（油量 %d%%）"), FMath::RoundToInt(Fuel)));
	const bool bWelder = P && P->Survival->HasEffect(TEXT("fusion_welder"));
	for (int32 i = 0; i < Breaches.Num(); ++i)
	{
		const FEdge& E = HullEdges[Breaches[i].Edge];
		AddI(TEXT("breach"), GetActorLocation() + E.Mid + E.Inward * 40.f + FVector(0, 0, DeckZ), bWelder ? TEXT("修补破口（聚变焊枪）") : TEXT("修补破口（废金属 ×1）"), i, bWelder ? 0.7f : 2.0f, 130.f);
	}
	if (Has(TEXT("bed"))) AddI(TEXT("rest"), L2W(1.1f, 5.2f), TEXT("休息"), INDEX_NONE, 3.f);
}

void AWLRover::Interact(const FWLInteraction& I, AWLPlayer* P)
{
	if (I.Kind == TEXT("drive")) P->ToggleDriving(this);
	else if (I.Kind == TEXT("install")) P->OpenMenu(EWLMenu::Install);
	else if (I.Kind == TEXT("refuel"))
	{
		if (Fuel >= 99.f) P->AddMessage(TEXT("油箱是满的"));
		else if (P->Survival->Remove(TEXT("fuel"))) { Fuel = FMath::Min(100.f, Fuel + 40.f); P->AddMessage(TEXT("加了一罐油")); }
		else P->AddMessage(TEXT("没有燃料罐——去拆车、去加油站找"));
	}
	else if (I.Kind == TEXT("breach") && Breaches.IsValidIndex(I.Index))
	{
		const bool bWelder = P->Survival->HasEffect(TEXT("fusion_welder"));
		if (!bWelder && !P->Survival->Remove(TEXT("scrap"))) { P->AddMessage(TEXT("需要废金属才能补")); return; }
		Map->SetSpriteVisible(Breaches[I.Index].Sprite, false);
		Map->FlushChanges();
		Breaches.RemoveAt(I.Index);
		P->AddMessage(TEXT("破口补上了"));
	}
	else if (I.Kind == TEXT("rest"))
	{
		P->Survival->Health = FMath::Min(P->Survival->MaxHealth(), P->Survival->Health + 30.f);
		P->AddMessage(TEXT("在车里歇了一会儿"));
	}
}

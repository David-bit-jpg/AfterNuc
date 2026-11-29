#include "WLWorld.h"
#include "WLData.h"
#include "WLMutant.h"
#include "WLPlayer.h"
#include "WLRadiation.h"
#include "WLRover.h"
#include "WLSurvivalComponent.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"

AWLWorld::AWLWorld()
{
	Size = FIntPoint(96, 100);
	Seed = 7;
}

AWLWorld* AWLWorld::Get(const UObject* Ctx)
{
	UWorld* W = Ctx ? Ctx->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<AWLWorld> It(W); It; ++It) return *It;
	return nullptr;
}

int32 AWLWorld::PropIndex(FName Sprite, const FVector2D& Cell, bool bCollide)
{
	return Map->AddObjectAt(Sprite, Cell, bCollide) ? Map->GetObjects().Num() - 1 : INDEX_NONE;
}

void AWLWorld::Generate()
{
	Spots.Reset(); LootSpots.Reset(); RadSpots.Reset(); MutantCells.Reset();
	bLockerUsed = false;
	Super::Generate();   // the old town (rows 0..63), now abandoned
	FRandomStream R(Seed * 31 + 5);
	GenerateWasteland(R);
}

void AWLWorld::GenerateWasteland(FRandomStream& R)
{
	// ---- ruin pass over the town: rubble in the streets, cracked dirt, toxic barrels ----
	for (int32 i = 0; i < 70; ++i)
	{
		const FVector2D C(R.FRandRange(1.f, Size.X - 1.f), R.FRandRange(1.f, 64.f));
		const FName F = Map->GetFloor(int32(C.X), int32(C.Y));
		if (F != TEXT("asphalt") && F != TEXT("sidewalk") && F != TEXT("grass")) continue;
		if (Map->FindBuildingAt(CellW(C)) != INDEX_NONE) continue;
		AddProp(FName(*FString::Printf(TEXT("prop_rubble_%d"), R.RandHelper(3))), C, true);
	}
	for (int32 i = 0; i < 40; ++i)
	{
		const int32 X = R.RandRange(0, Size.X - 3), Y = R.RandRange(0, 63);
		for (int32 y = Y; y < Y + 2; ++y) for (int32 x = X; x < X + 3; ++x)
			if (Map->GetFloor(x, y) == TEXT("grass") && R.FRand() < 0.7f) SetFloor(x, y, TEXT("dirt"));
	}
	for (int32 i = 0; i < 6; ++i)
	{
		const FVector2D C(R.FRandRange(4.f, Size.X - 4.f), R.FRandRange(4.f, 62.f));
		if (Map->FindBuildingAt(CellW(C)) != INDEX_NONE) continue;
		AddProp(TEXT("prop_radbarrel"), C, true);
		RadSpots.Add({ C, 4.5f, 1.8f });
	}
	RadSpots.Add({ FVector2D(38.5f, 46.f), 7.f, 1.2f });   // leaking tanks under the gas station

	// ---- the wasteland south of town ----
	for (int32 y = 66; y < Size.Y; ++y)
		for (int32 x = 0; x < Size.X; ++x)
			if (Map->GetFloor(x, y) == TEXT("grass") && R.FRand() < 0.35f) SetFloor(x, y, TEXT("dirt"));
	for (int32 i = 0; i < 26; ++i) AddProp(TEXT("prop_tree"), FVector2D(R.FRandRange(1.f, Size.X - 1.f), R.FRandRange(68.f, Size.Y - 1.f)), true);
	for (int32 i = 0; i < 30; ++i) AddProp(FName(*FString::Printf(TEXT("prop_rubble_%d"), R.RandHelper(3))), FVector2D(R.FRandRange(1.f, Size.X - 1.f), R.FRandRange(68.f, Size.Y - 1.f)), true);

	// ---- bunker: 10 x 8 concrete box, door facing the town ----
	const int32 BX = 12, BY = 80, BW = 10, BD = 8;
	for (int32 y = BY - 3; y < BY + BD + 2; ++y) for (int32 x = BX - 2; x < BX + BW + 2; ++x) SetFloor(x, y, TEXT("concrete"));
	FIsoBuilding Bunker; Bunker.Min = FIntPoint(BX, BY); Bunker.Max = FIntPoint(BX + BW, BY + BD); Bunker.RoofSprite = TEXT("roof_10x8_bunker_x"); Bunker.Kind = TEXT("Bunker");
	BunkerBuilding = Map->AddBuilding(Bunker);
	AddBox(BX, BY, BW, BD, TEXT("concrete"), BunkerBuilding, [](int32 Lx) { return Lx == 5 ? TEXT("door") : TEXT("plain"); });
	BunkerRect = FBox2D(FVector2D(BX * 100.f, BY * 100.f), FVector2D((BX + BW) * 100.f, (BY + BD) * 100.f));
	auto Station = [&](FName Kind, const TCHAR* Sprite, float X, float Y, FName Data = NAME_None)
	{
		FSpot S; S.Kind = Kind; S.Cell = FVector2D(X, Y); S.Data = Data; S.Object = PropIndex(Sprite, S.Cell, true);
		Spots.Add(S);
	};
	Station(TEXT("workbench"), TEXT("prop_workbench_0"), BX + 3.0f, BY + BD - 0.45f);
	Station(TEXT("terminal"), TEXT("prop_terminal_0"), BX + 6.6f, BY + BD - 0.42f);
	Station(TEXT("locker"), TEXT("prop_hazlocker_3"), BX + BW - 0.4f, BY + 4.5f);
	Station(TEXT("bed"), TEXT("prop_bed_0"), BX + 0.55f, BY + 2.2f);
	AddProp(TEXT("prop_storage_0"), FVector2D(BX + BW - 0.6f, BY + 1.0f), true);
	AddProp(TEXT("prop_radbarrel"), FVector2D(BX + BW + 1.2f, BY - 1.5f), true);   // decoration: spent filter drum outside
	{
		FSpot N; N.Kind = TEXT("note"); N.Cell = FVector2D(BX + 2.2f, BY + 6.6f); N.Data = TEXT("bunker_log"); N.Object = PropIndex(TEXT("prop_note"), N.Cell, false);
		Spots.Add(N);
	}
	RespawnPoint = CellW(FVector2D(BX + 4.5f, BY + 4.0f), 100.f);

	// ---- garage pad east of the bunker; the rover chassis waits there ----
	for (int32 y = BY - 4; y < BY + BD + 4; ++y) for (int32 x = BX + BW + 4; x < BX + BW + 15; ++x) SetFloor(x, y, TEXT("concrete"));
	RoverCell = FVector2D(BX + BW + 7, BY);
	AddProp(TEXT("prop_crate"), FVector2D(BX + BW + 5.f, BY - 2.5f), true);
	AddProp(TEXT("prop_barrel"), FVector2D(BX + BW + 5.f, BY + BD + 2.5f), true);

	// ---- the crater: strong radiation, aether shards, a nest of mutants ----
	const FVector2D Crater(76.f, 84.f);
	for (int32 y = 70; y < Size.Y; ++y)
		for (int32 x = 60; x < Size.X; ++x)
		{
			const float D = FVector2D::Distance(FVector2D(x + 0.5f, y + 0.5f), Crater);
			if (D < 11.f) SetFloor(x, y, D < 7.f || R.FRand() < 0.6f ? FName(TEXT("dirt")) : FName(TEXT("concrete")));
		}
	RadSpots.Add({ Crater, 14.f, 5.f });
	for (int32 i = 0; i < 9; ++i)
	{
		const float A = i / 9.f * 2.f * PI;
		AddProp(i % 3 ? FName(*FString::Printf(TEXT("prop_rubble_%d"), i % 3)) : FName(TEXT("prop_radbarrel")), Crater + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R.FRandRange(7.f, 10.f), true);
	}
	for (const FVector2D& Off : { FVector2D(0.f, 0.f), FVector2D(3.f, -2.f), FVector2D(-2.5f, 3.f) })
	{
		FSpot S; S.Kind = TEXT("artifact"); S.Cell = Crater + Off; S.Data = TEXT("aether_shard"); S.Object = PropIndex(TEXT("prop_artifact"), S.Cell, false);
		Spots.Add(S);
	}
	for (int32 i = 0; i < MutantsInCrater; ++i) MutantCells.Add(Crater + FVector2D(R.FRandRange(-6.f, 6.f), R.FRandRange(-6.f, 6.f)));
	for (int32 i = 0; i < MutantsInTown; ++i)
	{
		const bool bAlongX = R.FRand() < 0.5f;
		MutantCells.Add(bAlongX ? FVector2D(R.FRandRange(3.f, Size.X - 3.f), R.FRandRange(31.f, 37.f)) : FVector2D(R.FRandRange(48.f, 54.f), R.FRandRange(3.f, 62.f)));
	}

	// ---- documents scattered through the abandoned buildings ----
	const TArray<FIsoBuilding>& Blds = Map->GetBuildings();
	TArray<int32> Candidates;
	for (int32 i = 0; i < Blds.Num(); ++i) if (i != BunkerBuilding && Blds[i].bIndoor) Candidates.Add(i);
	int32 k = 0;
	for (const FWLLore& L : FWLDatabase::Get().Lore)
	{
		if (L.Id == TEXT("bunker_log") || Candidates.Num() == 0) continue;
		const FIsoBuilding& B = Blds[Candidates[(k++ * 7 + 3) % Candidates.Num()]];
		FSpot N; N.Kind = TEXT("note"); N.Data = L.Id;
		N.Cell = FVector2D(R.FRandRange(B.Min.X + 1.2f, B.Max.X - 1.2f), R.FRandRange(B.Min.Y + 1.2f, B.Max.Y - 1.2f));
		N.Object = PropIndex(TEXT("prop_note"), N.Cell, false);
		Spots.Add(N);
	}
}

void AWLWorld::PostBuild()
{
	// Every piece of furniture with a loot table becomes searchable.
	LootSpots.Reset();
	const TArray<FIsoObject>& Objs = Map->GetObjects();
	for (int32 i = 0; i < Objs.Num(); ++i)
	{
		if (!FWLDatabase::Get().FindLootFor(Objs[i].Sprite.ToString())) continue;
		FSpot S; S.Kind = TEXT("loot"); S.Cell = Objs[i].Position; S.Data = Objs[i].Sprite; S.Object = i;
		LootSpots.Add(S);
	}
}

void AWLWorld::BeginPlay()
{
	Super::BeginPlay();   // Rebuild() -> Generate + Build + PostBuild
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	if (UWLRadiationSubsystem* Rad = World->GetSubsystem<UWLRadiationSubsystem>())
	{
		Rad->Clear();
		Rad->Ambient = AmbientRadiation;
		for (const FRadSpot& S : RadSpots) Rad->AddSource(CellW(S.Cell), S.RadiusM * 100.f, S.Peak);
		Rad->AddShelter(FVector(BunkerRect.Min, 0.f), FVector(BunkerRect.Max, 0.f));
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Rover = World->SpawnActor<AWLRover>(AWLRover::StaticClass(), CellW(RoverCell), FRotator::ZeroRotator, P);
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	for (const FVector2D& C : MutantCells) World->SpawnActor<AWLMutant>(AWLMutant::StaticClass(), CellW(C, 100.f), FRotator::ZeroRotator, P);
}

float AWLWorld::ShelterFactor(const FVector& P) const
{
	if (BunkerRect.IsInside(FVector2D(P))) return 0.f;
	const int32 B = Map->FindBuildingAt(P);
	return (B != INDEX_NONE && Map->GetBuildings().IsValidIndex(B) && Map->GetBuildings()[B].bIndoor) ? 0.5f : 1.f;
}

void AWLWorld::GatherInteractions(const FVector& Feet, TArray<FWLInteraction>& Out)
{
	const FVector2D F(Feet.X / 100.f, Feet.Y / 100.f);
	auto AddI = [&](const FSpot& S, int32 Index, const FString& Label, float Hold = 0.f, float Range = 160.f)
	{
		FWLInteraction I; I.Kind = S.Kind; I.Pos = CellW(S.Cell, Feet.Z); I.Label = Label; I.Index = Index; I.HoldTime = Hold; I.Range = Range; I.Host = this;
		Out.Add(I);
	};
	const FWLDatabase& Db = FWLDatabase::Get();
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FSpot& S = Spots[i];
		if (S.bUsed || FVector2D::Distance(S.Cell, F) > 2.5f) continue;
		if (S.Kind == TEXT("workbench")) AddI(S, i, TEXT("工作台（制作）"));
		else if (S.Kind == TEXT("terminal")) AddI(S, i, TEXT("研究终端（解锁科技 / 魔法）"));
		else if (S.Kind == TEXT("locker")) AddI(S, i, bLockerUsed ? TEXT("防护服柜（空）") : TEXT("打开防护服柜"));
		else if (S.Kind == TEXT("bed")) AddI(S, i, TEXT("睡一觉（回血）"), 3.f, 200.f);
		else if (S.Kind == TEXT("note")) { const FWLLore* L = Db.FindLore(S.Data); AddI(S, i, FString::Printf(TEXT("阅读：%s"), L ? *L->Title : TEXT("纸条"))); }
		else if (S.Kind == TEXT("artifact")) AddI(S, i, TEXT("拾取发光的晶体"), 1.f);
	}
	for (int32 i = 0; i < LootSpots.Num(); ++i)
	{
		const FSpot& S = LootSpots[i];
		if (S.bUsed || FVector2D::Distance(S.Cell, F) > 2.2f) continue;
		const FWLLootTable* T = Db.FindLootFor(S.Data.ToString());
		AddI(S, i, T ? T->Verb : TEXT("搜刮"), 1.2f, 170.f);
	}
}

void AWLWorld::Interact(const FWLInteraction& I, AWLPlayer* P)
{
	UWLSurvivalComponent* Sv = P->Survival;
	const FWLDatabase& Db = FWLDatabase::Get();
	if (I.Kind == TEXT("loot") && LootSpots.IsValidIndex(I.Index))
	{
		FSpot& S = LootSpots[I.Index];
		S.bUsed = true;
		const FWLLootTable* T = Db.FindLootFor(S.Data.ToString());
		TArray<FString> Got;
		if (T)
			for (const FWLLootEntry& E : T->Entries)
				if (FMath::FRand() <= E.Chance) { const int32 N = FMath::RandRange(E.Min, E.Max); Sv->Add(E.Item, N); Got.Add(FString::Printf(TEXT("%s ×%d"), *Db.ItemName(E.Item), N)); }
		P->AddMessage(Got.Num() ? FString::Printf(TEXT("找到：%s"), *FString::Join(Got, TEXT("，"))) : TEXT("什么都没找到"));
		return;
	}
	if (!Spots.IsValidIndex(I.Index)) return;
	FSpot& S = Spots[I.Index];
	if (S.Kind == TEXT("workbench")) P->OpenMenu(EWLMenu::Craft);
	else if (S.Kind == TEXT("terminal")) P->OpenMenu(EWLMenu::Research);
	else if (S.Kind == TEXT("bed")) { Sv->Health = Sv->MaxHealth(); Sv->RadBuffer = 100.f; P->AddMessage(TEXT("睡了一觉，精神好多了")); }
	else if (S.Kind == TEXT("locker"))
	{
		if (bLockerUsed) { P->AddMessage(TEXT("柜子已经空了。滤芯可以在工作台用布料和化学品做")); return; }
		bLockerUsed = true;
		Sv->Add(TEXT("hazmat_suit")); Sv->Add(TEXT("filter"), 2);
		P->AddMessage(TEXT("拿到一套旧防护服和两个滤芯。按 G 穿上，F 换滤芯"), FColor(140, 255, 140));
	}
	else if (S.Kind == TEXT("note"))
	{
		S.bUsed = true;
		Map->SetSpriteVisible(Map->GetObjectHandle(S.Object), false);
		Map->FlushChanges();
		P->ReadLore(S.Data);
	}
	else if (S.Kind == TEXT("artifact"))
	{
		S.bUsed = true;
		Map->SetSpriteVisible(Map->GetObjectHandle(S.Object), false);
		Map->FlushChanges();
		Sv->Add(TEXT("aether_shard"));
		P->AddMessage(TEXT("拿到一块以太碎片。握着它，皮肤上的灼痛轻了一点"), FColor(120, 220, 255));
	}
}

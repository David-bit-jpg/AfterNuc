#include "OWUnderground.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "OWSpriteTown.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "EngineUtils.h"

namespace
{
	constexpr float CellCm = 100.f, RockH = 120.f;

	// Small periodic-free value noise for cave shapes and veins.
	float Hash(int32 X, int32 Y, int32 S) { uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + uint32(S) * 2246822519u; H = (H ^ (H >> 13)) * 1274126177u; return float(H & 0xFFFFFF) / float(0xFFFFFF); }
	float Noise(float X, float Y, int32 S)
	{
		const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
		float TX = X - X0, TY = Y - Y0; TX = TX * TX * (3 - 2 * TX); TY = TY * TY * (3 - 2 * TY);
		const float A = Hash(X0, Y0, S), B = Hash(X0 + 1, Y0, S), C = Hash(X0, Y0 + 1, S), D = Hash(X0 + 1, Y0 + 1, S);
		return FMath::Lerp(FMath::Lerp(A, B, TX), FMath::Lerp(C, D, TX), TY);
	}
	float Fbm(float X, float Y, int32 S) { return Noise(X, Y, S) * 0.6f + Noise(X * 2.f, Y * 2.f, S + 11) * 0.3f + Noise(X * 4.f, Y * 4.f, S + 23) * 0.1f; }
}

AOWUnderground::AOWUnderground()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float AOWUnderground::Hardness(ERockType T)
{
	switch (T)
	{
	case ERockType::Dirt: return 0.6f;
	case ERockType::Rock: case ERockType::Ore: return 1.2f;
	case ERockType::DeepRock: case ERockType::RadRock: return 2.0f;
	case ERockType::Crystal: return 2.6f;
	case ERockType::Concrete: return 3.0f;
	default: return 0.f;
	}
}

const TCHAR* AOWUnderground::Yield(ERockType T)
{
	switch (T)
	{
	case ERockType::Ore: return TEXT("Scrap");
	case ERockType::RadRock: return TEXT("Isotope");
	case ERockType::Crystal: return TEXT("Crystal");
	case ERockType::Concrete: return TEXT("Rebar");
	default: return TEXT("Stone");
	}
}

UInstancedStaticMeshComponent* AOWUnderground::NewPool(const TCHAR* Mat)
{
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(Cube);
	P->SetNumCustomDataFloats(1);   // brightness (0 = unseen black)
	P->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Mat/MI_PxR_%s.MI_PxR_%s"), Mat, Mat)));
	P->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	P->SetCollisionObjectType(ECC_WorldStatic);
	P->SetCollisionResponseToAllChannels(ECR_Block);
	P->SetCastShadow(false);
	P->SetupAttachment(RootComponent);
	P->SetUsingAbsoluteLocation(true); P->SetUsingAbsoluteRotation(true); P->SetUsingAbsoluteScale(true);
	P->RegisterComponent();
	Spawned.Add(P);
	return P;
}

void AOWUnderground::BeginPlay()
{
	Super::BeginPlay();
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	// Same footprint as the surface map, so surface (x, y) lines up with every layer.
	for (TActorIterator<AOWSpriteTown> It(GetWorld()); It; ++It) { if (It->Map) Size = It->Map->Size; break; }
	Layers.SetNum(NumLayers + 1);
	for (int32 k = 1; k <= NumLayers; ++k) Generate(k);
}

void AOWUnderground::Generate(int32 K)
{
	FLayer& L = Layers[K];
	const int32 N = Size.X * Size.Y;
	L.Cells.SetNum(N);
	L.Bright.Init(-1.f, N);
	static const TCHAR* Mats[] = { TEXT("dirt"), TEXT("dirt"), TEXT("rock"), TEXT("deeprock"), TEXT("ore"), TEXT("radrock"), TEXT("crystal"), TEXT("concrete") };
	for (int32 t = 0; t < int32(ERockType::Num); ++t) L.Pools.Add(t == 0 ? nullptr : NewPool(Mats[t]));
	L.Floor = NewPool(K == 1 ? TEXT("dirt") : TEXT("deeprock"));
	L.FloorConcrete = NewPool(TEXT("concrete"));
	const int32 S = Seed + K * 101;
	// Rock by depth: layer 1 dirt / rock with scrap veins; layer 2 deep rock with radioactive pockets and crystal.
	for (int32 Y = 0; Y < Size.Y; ++Y)
		for (int32 X = 0; X < Size.X; ++X)
		{
			FCell& C = L.Cells[Y * Size.X + X];
			const float Cave = Fbm(X * 0.09f, Y * 0.09f, S);
			const float Vein = Fbm(X * 0.18f, Y * 0.18f, S + 50);
			if (Cave > 0.64f) { C.Type = ERockType::Open; continue; }
			if (K == 1) C.Type = Vein > 0.66f ? ERockType::Ore : (Fbm(X * 0.05f, Y * 0.05f, S + 7) > 0.5f ? ERockType::Rock : ERockType::Dirt);
			else C.Type = Vein > 0.7f ? ERockType::RadRock : (Vein < 0.22f && Hash(X, Y, S) > 0.6f ? ERockType::Crystal : ERockType::DeepRock);
		}
	TArray<bool> Concrete; Concrete.Init(false, N);
	if (K == 1)
	{
		// Old subway tunnel: a 3 m corridor across the layer with concrete walls, half collapsed in the middle.
		const int32 TY = Size.Y / 3;
		for (int32 X = 2; X < Size.X - 2; ++X)
			for (int32 dy = -2; dy <= 2; ++dy)
			{
				const int32 C = Idx(X, TY + dy);
				if (C == INDEX_NONE) continue;
				const bool bWall = FMath::Abs(dy) == 2;
				const bool bCollapsed = X > Size.X * 0.42f && X < Size.X * 0.54f && Hash(X, dy, S) > 0.35f;
				L.Cells[C].Type = bWall ? ERockType::Concrete : (bCollapsed ? ERockType::Rock : ERockType::Open);
				Concrete[C] = !bWall;
			}
	}
	if (K == 2)
	{
		// Ash Hollow: a settlement cavern, concrete floor, crates and lamps.
		for (int32 Y = 0; Y < Size.Y; ++Y)
			for (int32 X = 0; X < Size.X; ++X)
			{
				const float D = FVector2D::Distance(FVector2D(X, Y), FVector2D(Size.X * 0.62f, Size.Y * 0.6f));
				if (D < 9.f + Noise(X * 0.4f, Y * 0.4f, S) * 2.f) { L.Cells[Idx(X, Y)].Type = ERockType::Open; Concrete[Idx(X, Y)] = D < 7.f; }
			}
		const struct { const TCHAR* M; float X, Y, Yaw; } P[] = {
			{ TEXT("prop_crate"), 56, 36, 0 }, { TEXT("prop_crate"), 57.2f, 36.1f, 20 }, { TEXT("prop_barrel"), 63, 37, 0 }, { TEXT("prop_barrel"), 63.8f, 37.5f, 0 },
			{ TEXT("prop_floorlamp"), 58, 42, 0 }, { TEXT("prop_floorlamp"), 63, 43, 0 }, { TEXT("prop_table_0"), 60, 40, 0 }, { TEXT("prop_chair_0"), 59, 40, 90 },
			{ TEXT("prop_chair_0"), 61.2f, 40, 270 }, { TEXT("prop_shelf_0"), 55, 41, 90 }, { TEXT("prop_box"), 64, 41, 0 }, { TEXT("prop_crate"), 62, 45, 45 } };
		const float CX = Size.X * 0.62f - 60.f, CY = Size.Y * 0.6f - 40.f;   // the list is written around (60, 40)
		for (const auto& Pp : P) AddProp(K, Pp.M, Pp.X + CX, Pp.Y + CY, Pp.Yaw);
		AddLabel(K, TEXT("ASH HOLLOW\nsettlement"), Size.X * 0.62f, Size.Y * 0.6f);
	}
	if (K == 1) AddLabel(K, TEXT("OLD METRO LINE 3"), 20, Size.Y / 3);
	UE_LOG(LogTemp, Log, TEXT("Underground layer %d: %d x %d cells"), K, Size.X, Size.Y);
	// Instances: floor everywhere, a rock block on every solid cell.
	const FVector O = LayerOrigin(K);
	L.FloorInst.SetNum(N);
	L.FloorIsConcrete = Concrete;
	for (int32 Y = 0; Y < Size.Y; ++Y)
		for (int32 X = 0; X < Size.X; ++X)
		{
			const int32 C = Y * Size.X + X;
			const FVector P = O + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, 0.f);
			L.FloorInst[C] = (Concrete[C] ? L.FloorConcrete : L.Floor)->AddInstance(FTransform(FQuat::Identity, P - FVector(0, 0, 5), FVector(1.f, 1.f, 0.1f)), true);
			FCell& Ce = L.Cells[C];
			Ce.HP = Hardness(Ce.Type);
			if (Ce.Type != ERockType::Open)
				Ce.Inst = L.Pools[int32(Ce.Type)]->AddInstance(FTransform(FQuat::Identity, P + FVector(0, 0, RockH * 0.5f), FVector(1.f, 1.f, RockH / 100.f)), true);
		}
	// Border: a frame of hard rock around the layer so nothing drives off the map.
	for (int32 X = -1; X <= Size.X; ++X)
		for (const int32 Y : { -1, Size.Y })
			L.Pools[int32(ERockType::Concrete)]->AddInstance(FTransform(FQuat::Identity, O + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, 150.f), FVector(1.f, 1.f, 3.f)), true);
	for (int32 Y = 0; Y < Size.Y; ++Y)
		for (const int32 X : { -1, Size.X })
			L.Pools[int32(ERockType::Concrete)]->AddInstance(FTransform(FQuat::Identity, O + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, 150.f), FVector(1.f, 1.f, 3.f)), true);
}

void AOWUnderground::AddProp(int32 K, const TCHAR* Mesh, float X, float Y, float Yaw)
{
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Meshes/SM_%s.SM_%s"), Mesh, Mesh));
	if (!M) return;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(M);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(RootComponent);
	C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true);
	C->SetWorldLocationAndRotation(LayerOrigin(K) + FVector(X * CellCm, Y * CellCm, 0.f), FRotator(0.f, Yaw, 0.f));
	C->SetVisibility(false);
	C->RegisterComponent();
	Spawned.Add(C);
	Layers[K].Props.Add({ Idx(int32(X), int32(Y)), C });
}

void AOWUnderground::AddLabel(int32 K, const FString& Text, float X, float Y)
{
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
	T->SetText(FText::FromString(Text));
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetWorldSize(60.f);
	T->SetTextRenderColor(FColor(255, 214, 140));
	T->SetupAttachment(RootComponent);
	T->SetUsingAbsoluteLocation(true); T->SetUsingAbsoluteRotation(true);
	T->SetWorldLocationAndRotation(LayerOrigin(K) + FVector(X * CellCm, Y * CellCm, 260.f), FRotator(40.f, 225.f, 0.f));   // faces the fixed camera
	T->SetVisibility(false);
	T->RegisterComponent();
	Spawned.Add(T);
	Layers[K].Props.Add({ Idx(int32(X), int32(Y)), T });
}

int32 AOWUnderground::LayerAt(const FVector& W) const
{
	const int32 K = FMath::FloorToInt((W.X + LayerSpacing * 0.25f) / LayerSpacing);
	return (K >= 1 && K <= NumLayers) ? K : 0;
}

bool AOWUnderground::CellOf(int32 K, const FVector& W, int32& X, int32& Y) const
{
	const FVector L = W - LayerOrigin(K);
	X = FMath::FloorToInt(L.X / CellCm); Y = FMath::FloorToInt(L.Y / CellCm);
	return Idx(X, Y) != INDEX_NONE;
}

void AOWUnderground::Remove(FLayer& L, int32 C)
{
	FCell& Ce = L.Cells[C];
	if (Ce.Type == ERockType::Open) return;
	if (Ce.Inst != INDEX_NONE)
	{
		UInstancedStaticMeshComponent* P = L.Pools[int32(Ce.Type)];
		FTransform T; P->GetInstanceTransform(Ce.Inst, T, true);
		T.SetScale3D(FVector(0.0001f));
		P->UpdateInstanceTransform(Ce.Inst, T, true, true, true);
	}
	Ce.Type = ERockType::Open;
	Ce.Inst = INDEX_NONE;
	L.bDirty = true;
}

bool AOWUnderground::Dig(int32 K, const FVector& Center, const FVector2D& Half, float Yaw, float Damage, TMap<FString, int32>& Gains)
{
	if (!Layers.IsValidIndex(K) || K == 0) return false;
	FLayer& L = Layers[K];
	const FVector F = FRotator(0.f, Yaw, 0.f).Vector(), R = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	int32 X0, Y0;
	CellOf(K, Center, X0, Y0);
	const int32 Reach = FMath::CeilToInt(Half.Size() / CellCm) + 1;
	bool bRock = false;
	for (int32 Y = Y0 - Reach; Y <= Y0 + Reach; ++Y)
		for (int32 X = X0 - Reach; X <= X0 + Reach; ++X)
		{
			const int32 C = Idx(X, Y);
			if (C == INDEX_NONE || L.Cells[C].Type == ERockType::Open) continue;
			const FVector P = LayerOrigin(K) + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, 0.f) - Center;
			if (FMath::Abs(FVector::DotProduct(P, F)) > Half.X + 45.f || FMath::Abs(FVector::DotProduct(P, R)) > Half.Y + 45.f) continue;
			FCell& Ce = L.Cells[C];
			bRock = true;
			Ce.HP -= Damage;
			if (Ce.HP <= 0.f)
			{
				Gains.FindOrAdd(Yield(Ce.Type)) += 1;
				Remove(L, C);
			}
		}
	return bRock;
}

void AOWUnderground::OpenDisc(int32 K, const FVector& Center, float Radius)
{
	if (!Layers.IsValidIndex(K) || K == 0) return;
	int32 X0, Y0;
	CellOf(K, Center, X0, Y0);
	const int32 R = FMath::CeilToInt(Radius / CellCm);
	for (int32 Y = Y0 - R; Y <= Y0 + R; ++Y)
		for (int32 X = X0 - R; X <= X0 + R; ++X)
		{
			const int32 C = Idx(X, Y);
			if (C == INDEX_NONE) continue;
			const FVector P = LayerOrigin(K) + FVector((X + 0.5f) * CellCm, (Y + 0.5f) * CellCm, 0.f);
			if (FVector::Dist2D(P, Center) <= Radius) Remove(Layers[K], C);
		}
}

void AOWUnderground::MarkShaft(int32 K, const FVector& At)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_PxR_steel.MI_PxR_steel")));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(RootComponent);
	C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteScale(true);
	C->SetWorldLocation(FVector(At.X, At.Y, 1.f));
	C->SetWorldScale3D(FVector(2.4f, 2.4f, 0.02f));
	C->RegisterComponent();
	C->SetCustomPrimitiveDataFloat(0, 0.25f);
	Spawned.Add(C);
}

void AOWUnderground::SetCellBright(FLayer& L, int32 C, float B)
{
	if (FMath::IsNearlyEqual(L.Bright[C], B, 0.02f)) return;
	L.Bright[C] = B;
	(L.FloorIsConcrete[C] ? L.FloorConcrete : L.Floor)->SetCustomDataValue(L.FloorInst[C], 0, B, false);
	const FCell& Ce = L.Cells[C];
	if (Ce.Inst != INDEX_NONE) L.Pools[int32(Ce.Type)]->SetCustomDataValue(Ce.Inst, 0, B, false);
}

void AOWUnderground::UpdateLight(int32 K, const FVector& Light)
{
	if (!Layers.IsValidIndex(K) || K == 0) return;
	FLayer& L = Layers[K];
	int32 PX, PY;
	if (!CellOf(K, Light, PX, PY)) return;
	if (!L.bDirty && L.LastLightCell == FIntPoint(PX, PY)) return;
	L.bDirty = false;
	L.LastLightCell = FIntPoint(PX, PY);
	// Light floods through open cells up to LightRadius; rock faces next to lit cells are lit too.
	TMap<int32, float> Lit;
	TArray<FIntPoint> Q;
	auto Push = [&](int32 X, int32 Y, float B) { const int32 C = Idx(X, Y); if (C != INDEX_NONE && !Lit.Contains(C)) { Lit.Add(C, B); if (L.Cells[C].Type == ERockType::Open) Q.Add(FIntPoint(X, Y)); } };
	Push(PX, PY, 1.f);
	for (int32 h = 0; h < Q.Num(); ++h)
	{
		const FIntPoint P = Q[h];
		for (const FIntPoint D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1), FIntPoint(1, 1), FIntPoint(-1, 1), FIntPoint(1, -1), FIntPoint(-1, -1) })
		{
			const float Dist = FVector2D::Distance(FVector2D(P + D), FVector2D(PX, PY));
			if (Dist > LightRadius) continue;
			Push(P.X + D.X, P.Y + D.Y, FMath::Clamp(1.15f - Dist / LightRadius * 0.6f, 0.45f, 1.f));
		}
	}
	// Write: lit cells by falloff; previously seen cells dim; never seen stay black.
	const int32 R = LightRadius + 2;
	for (int32 Y = PY - R - 8; Y <= PY + R + 8; ++Y)
		for (int32 X = PX - R - 8; X <= PX + R + 8; ++X)
		{
			const int32 C = Idx(X, Y);
			if (C == INDEX_NONE) continue;
			if (const float* B = Lit.Find(C)) { L.Cells[C].Seen = 1; SetCellBright(L, C, *B); }
			else SetCellBright(L, C, L.Cells[C].Seen ? 0.28f : 0.f);
		}
	for (UInstancedStaticMeshComponent* P : L.Pools) if (P) P->MarkRenderStateDirty();
	L.Floor->MarkRenderStateDirty();
	L.FloorConcrete->MarkRenderStateDirty();
	for (const TPair<int32, UActorComponent*>& Pr : L.Props)
		if (L.Cells.IsValidIndex(Pr.Key) && L.Cells[Pr.Key].Seen)
			if (USceneComponent* S = Cast<USceneComponent>(Pr.Value)) S->SetVisibility(true);
}

FString AOWUnderground::LayerName(int32 K) const
{
	return K == 0 ? TEXT("Surface") : FString::Printf(TEXT("Layer %d  (-%d m)"), K, K * 40);
}

FString AOWUnderground::RockName(int32 K, const FVector& W) const
{
	int32 X, Y;
	if (K == 0 || !Layers.IsValidIndex(K) || !CellOf(K, W, X, Y)) return TEXT("");
	static const TCHAR* N[] = { TEXT("open"), TEXT("dirt"), TEXT("rock"), TEXT("deep rock"), TEXT("scrap vein"), TEXT("radioactive rock"), TEXT("crystal"), TEXT("concrete") };
	return N[int32(Layers[K].Cells[Idx(X, Y)].Type)];
}

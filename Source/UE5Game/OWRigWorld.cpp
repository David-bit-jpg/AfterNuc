#include "OWRigWorld.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const FTransform Gone(FQuat::Identity, FVector(0, 0, -90000), FVector(0.0001f));
	const float Bands[3] = { 3500.f, 7500.f, 12000.f };
}

AOWRigWorld::AOWRigWorld()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

float AOWRigWorld::Ground(float X)
{
	// Rolling hills, flat around the start, a lake basin from x = 40 m to 100 m.
	const float Hills = 260.f * FMath::Sin(X / 1900.f + 0.6f) + 120.f * FMath::Sin(X / 730.f) + 45.f * FMath::Sin(X / 290.f + 1.f);
	const float Flat = FMath::SmoothStep(900.f, 3200.f, FMath::Abs(X));
	const float B = FMath::Clamp(1.f - FMath::Abs(X - 7000.f) / 3200.f, 0.f, 1.f);
	const float Basin = FMath::SmoothStep(0.f, 1.f, FMath::Min(1.f, B * 1.6f));
	return FMath::Lerp(Hills * Flat, -1900.f + 90.f * FMath::Sin(X / 340.f), Basin);
}

FVector2D AOWRigWorld::GroundNormal(float X)
{
	const float S = (Ground(X + 25.f) - Ground(X - 25.f)) / 50.f;
	return FVector2D(-S, 1.f).GetSafeNormal();
}

ERigMedium AOWRigWorld::Medium(const FVector2D& P)
{
	if (P.Y < Ground(P.X)) return ERigMedium::Soil;
	return (P.Y < WaterLevel() && P.X > 3500.f && P.X < 10500.f) ? ERigMedium::Water : ERigMedium::Air;
}

int32 AOWRigWorld::Stratum(const FVector2D& P)
{
	int32 S = 0;   // same curve as the M_Soil material
	for (int32 k = 0; k < 3; ++k)
		if (-P.Y > Bands[k] + 300.f * FMath::Sin(P.X / 1700.f + k * 2.f) + 150.f * FMath::Sin(P.X / 610.f + k)) S = k + 1;
	return S;
}
const TCHAR* AOWRigWorld::StratumName(int32 S) { const TCHAR* N[] = { TEXT("Topsoil"), TEXT("Clay"), TEXT("Gravel"), TEXT("Deep rock dust") }; return N[FMath::Clamp(S, 0, 3)]; }
float AOWRigWorld::Looseness(int32 S) { const float L[] = { 1.f, 0.8f, 0.62f, 0.48f }; return L[FMath::Clamp(S, 0, 3)]; }
const TCHAR* AOWRigWorld::OreName(int32 K) { const TCHAR* N[] = { TEXT("Scrap"), TEXT("Ore"), TEXT("Isotope"), TEXT("Crystal") }; return N[FMath::Clamp(K, 0, 3)]; }

UInstancedStaticMeshComponent* AOWRigWorld::Pool(UStaticMesh* M, UMaterialInterface* Mat)
{
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(M);
	P->SetMaterial(0, Mat);
	P->SetMobility(EComponentMobility::Movable);
	P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P->SetCastShadow(false);
	P->SetupAttachment(RootComponent);
	P->RegisterComponent();
	return P;
}

UMaterialInstanceDynamic* AOWRigWorld::ObjMat(const TCHAR* Tile, FLinearColor Tint, float Glow)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_SoilObj_v2.M_SoilObj_v2")), this);
	if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile))) M->SetTextureParameterValue(TEXT("T0"), T);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	M->SetScalarParameterValue(TEXT("Glow"), Glow);
	Mids.Add(M);
	return M;
}

UMaterialInstanceDynamic* AOWRigWorld::Flat(FLinearColor C, float Opacity)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, Opacity < 1.f ? TEXT("/Game/Pixel3D/Mat/M_RigWater_v1.M_RigWater_v1") : TEXT("/Game/Pixel3D/Mat/M_RigFlat_v1.M_RigFlat_v1")), this);
	M->SetVectorParameterValue(TEXT("Color"), C);
	if (Opacity < 1.f) M->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	return M;
}

void AOWRigWorld::BeginPlay()
{
	Super::BeginPlay();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	FRandomStream R(17);
	// Sky and two lines of far hills.
	const float X0 = MinX() - 4000.f, X1 = MaxX() + 4000.f;
	Pool(Cube, Flat(FLinearColor(0.30f, 0.36f, 0.38f), 1.f))->AddInstance(FTransform(FQuat::Identity, FVector(4000, -1500, 0), FVector(600.f, 0.1f, 500.f)));
	for (int32 k = 0; k < 2; ++k)
	{
		UInstancedStaticMeshComponent* Far = Pool(Cube, Flat(k ? FLinearColor(0.17f, 0.19f, 0.18f) : FLinearColor(0.23f, 0.27f, 0.28f), 1.f));
		for (float X = X0; X < X1; X += 200.f)
		{
			const float H = 900.f - k * 350.f + 380.f * FMath::Sin(X / (2300.f - k * 600.f) + k) + 160.f * FMath::Sin(X / 510.f + k * 2.f) + R.FRandRange(0.f, 60.f);
			Far->AddInstance(FTransform(FQuat::Identity, FVector(X, -1300.f + k * 100.f, H - 2000.f), FVector(2.f, 0.1f, 40.f)));
		}
	}
	// Soil columns (a stepped, pixel-like ground line) with a grass cap; sand where the lake is.
	UMaterialInstanceDynamic* SoilM = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_Soil_v2.M_Soil_v2")), this);
	Mids.Add(SoilM);
	UInstancedStaticMeshComponent* Soil = Pool(Cube, SoilM);
	UInstancedStaticMeshComponent* Grass = Pool(Cube, Flat(FLinearColor(0.16f, 0.20f, 0.07f), 1.f));
	UInstancedStaticMeshComponent* Sand = Pool(Cube, Flat(FLinearColor(0.30f, 0.23f, 0.12f), 1.f));
	const float Col = 25.f;
	TArray<FTransform> TS, TG, TSa;
	for (float X = X0; X < X1; X += Col)
	{
		const float H = FMath::FloorToFloat(Ground(X + Col * 0.5f) / 6.25f) * 6.25f, Len = H - Bottom() + 4000.f;
		TS.Add(FTransform(FQuat::Identity, FVector(X + Col * 0.5f, -200.f, H - Len * 0.5f), FVector(Col / 100.f, 0.5f, Len / 100.f)));
		const bool bSand = X > 3600.f && X < 10400.f && H < WaterLevel() + 60.f;
		(bSand ? TSa : TG).Add(FTransform(FQuat::Identity, FVector(X + Col * 0.5f, -170.f, H - 8.f + R.FRandRange(0.f, 7.f)), FVector(Col / 100.f, 0.12f, 0.22f)));
	}
	Soil->AddInstances(TS, false); Grass->AddInstances(TG, false); Sand->AddInstances(TSa, false);
	// Water: an opaque sheet behind the vehicle and a thin one in front of it.
	const float WC = 7000.f, WH = 2200.f;
	Pool(Cube, Flat(FLinearColor(0.05f, 0.13f, 0.17f), 1.f))->AddInstance(FTransform(FQuat::Identity, FVector(WC, -240.f, WaterLevel() - WH * 0.5f), FVector(64.f, 0.1f, WH / 100.f)));
	// (the front one follows the lake bed, so it never covers soil)
	UInstancedStaticMeshComponent* Front = Pool(Cube, Flat(FLinearColor(0.08f, 0.22f, 0.28f), 0.35f));
	for (float X = 3500.f; X < 10500.f; X += 25.f)
	{
		const float H = FMath::FloorToFloat(Ground(X + 12.5f) / 6.25f) * 6.25f, D = WaterLevel() - H;
		if (D > 0.f) Front->AddInstance(FTransform(FQuat::Identity, FVector(X + 12.5f, 200.f, H + D * 0.5f), FVector(0.25f, 0.02f, D / 100.f)));
	}
	// Dead trees on the hills.
	UStaticMesh* Tree = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Pixel3D/Meshes/SM_prop_tree.SM_prop_tree"));
	for (int32 i = 0; i < 70 && Tree; ++i)
	{
		const float X = R.FRandRange(MinX(), MaxX());
		if (X > 3400.f && X < 10600.f) continue;
		UStaticMeshComponent* T = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		T->SetStaticMesh(Tree);
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->SetupAttachment(RootComponent);
		T->SetRelativeLocationAndRotation(FVector(X, -400.f, Ground(X) - 15.f), FRotator(0, R.FRandRange(0, 360), 0));
		T->RegisterComponent();
	}
	RockPool = Pool(Ball, ObjMat(TEXT("rock"), FLinearColor(0.85f, 0.82f, 0.78f), 0.f));
	for (int32 Try = 0; Try < 5000 && Rocks.Num() < 320; ++Try)
	{
		FRigRock K;
		K.P = FVector2D(R.FRandRange(MinX(), MaxX()), R.FRandRange(Bottom(), -900.f));
		K.R = FMath::Lerp(80.f, 340.f, FMath::Pow(R.FRand(), 2.f) * (0.5f + 0.5f * (K.P.Y / Bottom())));
		if (K.P.Y > Ground(K.P.X) - K.R - 700.f) continue;
		if (Rocks.ContainsByPredicate([&](const FRigRock& O) { return FVector2D::Distance(O.P, K.P) < O.R + K.R + 700.f; })) continue;
		K.HP = K.R / 25.f;
		K.Inst.Add(RockPool->AddInstance(FTransform(FRotator(R.FRandRange(0, 360), 0, 0), FVector(K.P.X, 0, K.P.Y), FVector(K.R * 1.92f, K.R * 1.6f, K.R * 1.92f) / 100.f)));
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector2D D = FVector2D(1, 0).GetRotated(R.FRandRange(0, 360)) * K.R * 0.5f;
			K.Inst.Add(RockPool->AddInstance(FTransform(FRotator(R.FRandRange(0, 360), 0, 0), FVector(K.P.X + D.X, R.FRandRange(-30, 30), K.P.Y + D.Y), FVector(1.05f, 1.f, 0.9f) * K.R / 100.f)));
		}
		Rocks.Add(K);
	}
	const FLinearColor OreC[] = { FLinearColor(0.8f, 0.45f, 0.25f), FLinearColor(0.95f, 0.75f, 0.3f), FLinearColor(0.45f, 0.95f, 0.35f), FLinearColor(0.4f, 0.75f, 1.f) };
	const TCHAR* OreT[] = { TEXT("metal"), TEXT("ore"), TEXT("radrock"), TEXT("crystal") };
	for (int32 k = 0; k < 4; ++k) OrePools.Add(Pool(Cube, ObjMat(OreT[k], OreC[k], 0.35f)));
	for (int32 Try = 0; Try < 4000 && Ores.Num() < 280; ++Try)
	{
		FRigOre O;
		O.P = FVector2D(R.FRandRange(MinX(), MaxX()), R.FRandRange(Bottom() + 300.f, -300.f));
		if (O.P.Y > Ground(O.P.X) - 300.f) continue;
		if (Rocks.ContainsByPredicate([&](const FRigRock& K) { return FVector2D::Distance(K.P, O.P) < K.R + 70.f; })) continue;
		const int32 S = Stratum(O.P); const float Roll = R.FRand();
		O.Kind = S == 0 ? (Roll < 0.7f ? 0 : 1) : S == 1 ? (Roll < 0.25f ? 0 : 1) : S == 2 ? (Roll < 0.45f ? 1 : 2) : (Roll < 0.45f ? 2 : 3);
		for (int32 i = 0; i < 5; ++i)
			O.Inst.Add(OrePools[O.Kind]->AddInstance(FTransform(FRotator(R.FRandRange(0, 90), R.FRandRange(0, 90), 0), FVector(O.P.X + R.FRandRange(-40, 40), R.FRandRange(-30, 30), O.P.Y + R.FRandRange(-40, 40)), FVector(R.FRandRange(0.3f, 0.6f)))));
		Ores.Add(O);
	}
	UMaterialInstanceDynamic* Skin = ObjMat(TEXT("leather"), FLinearColor(0.95f, 0.5f, 0.45f), 0.25f);
	for (int32 i = 0; i < 12; ++i)
	{
		FRigWorm W;
		W.Home = W.P = FVector2D(R.FRandRange(MinX(), MaxX()), R.FRandRange(Bottom() + 800.f, -4200.f));
		W.Phase = R.FRand() * 6.f;
		for (int32 k = 0; k < 9; ++k)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
			C->SetStaticMesh(Ball); C->SetMaterial(0, Skin); C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetupAttachment(RootComponent);
			C->SetRelativeLocation(FVector(W.P.X, 0, W.P.Y));
			C->SetRelativeScale3D(FVector(k == 0 ? 1.15f : FMath::Lerp(1.f, 0.35f, k / 8.f)));
			C->RegisterComponent();
			W.Seg.Add(C);
		}
		Worms.Add(W);
	}
	ClodPool = Pool(Cube, ObjMat(TEXT("dirt"), FLinearColor(1.25f, 1.05f, 0.85f), 0.f));
	Clods.SetNum(110);
	for (int32 i = 0; i < Clods.Num(); ++i) ClodPool->AddInstance(Gone);
}

void AOWRigWorld::HideRock(FRigRock& R) { R.bGone = true; for (const int32 i : R.Inst) RockPool->UpdateInstanceTransform(i, Gone, false, true, true); }
void AOWRigWorld::HideOre(FRigOre& O) { O.bGone = true; for (const int32 i : O.Inst) OrePools[O.Kind]->UpdateInstanceTransform(i, Gone, false, true, true); }
void AOWRigWorld::HurtWorm(int32 i, float D)
{
	FRigWorm& W = Worms[i];
	if (W.HP <= 0.f) return;
	W.HP -= D; W.Alert = 8.f;
	if (W.HP <= 0.f) for (UStaticMeshComponent* S : W.Seg) S->SetVisibility(false);
}

void AOWRigWorld::UpdateLight(const FVector2D& C, float R, float Ping)
{
	for (UMaterialInstanceDynamic* M : Mids)
	{
		M->SetVectorParameterValue(TEXT("Center"), FLinearColor(C.X, 0.f, C.Y));
		M->SetScalarParameterValue(TEXT("LightR"), R);
		M->SetScalarParameterValue(TEXT("Ping"), Ping);
	}
}

int32 AOWRigWorld::TickWorms(float Dt, const FVector2D& Rig, float Reach, float Noise)
{
	int32 Bite = INDEX_NONE;
	for (int32 i = 0; i < Worms.Num(); ++i)
	{
		FRigWorm& W = Worms[i];
		if (W.HP <= 0.f) continue;
		W.Phase += Dt; W.Alert -= Dt; W.Retreat -= Dt;
		const float D = FVector2D::Distance(W.P, Rig);
		if (D < Noise && Medium(Rig) == ERigMedium::Soil) W.Alert = 6.f;
		FVector2D Want = W.Home + FVector2D(FMath::Cos(W.Phase * 0.35f), FMath::Sin(W.Phase * 0.5f)) * 700.f - W.P;
		float Sp = 160.f;
		if (W.Retreat > 0.f) { Want = W.P - Rig; Sp = 480.f; }
		else if (W.Alert > 0.f) { Want = Rig - W.P; Sp = 520.f; }
		const FVector2D Dir = Want.GetSafeNormal();
		W.V = FMath::Vector2DInterpTo(W.V, (Dir + FVector2D(-Dir.Y, Dir.X) * FMath::Sin(W.Phase * 5.f) * 0.5f) * Sp, Dt, 2.5f);
		W.P += W.V * Dt;
		W.P.Y = FMath::Min(W.P.Y, Ground(W.P.X) - 300.f);   // worms stay in the soil
		if (!W.Trail.Num() || FVector2D::Distance(W.Trail[0], W.P) > 12.f) { W.Trail.Insert(W.P, 0); if (W.Trail.Num() > 60) W.Trail.SetNum(60); }
		for (int32 k = 0; k < W.Seg.Num(); ++k) { const FVector2D S = W.Trail[FMath::Min(k * 5, W.Trail.Num() - 1)]; W.Seg[k]->SetRelativeLocation(FVector(S.X, 0, S.Y)); }
		if (W.Retreat <= 0.f && D < Reach + 70.f) { W.Retreat = 4.f; Bite = i; }
	}
	return Bite;
}

void AOWRigWorld::TickClods(float Dt, const TArray<FVector2D>& Src, const FVector2D& Vel)
{
	int32 Spawn = Src.Num() ? (FMath::FRand() < Dt * 45.f ? 2 : 0) : 0;
	for (int32 i = 0; i < Clods.Num(); ++i)
	{
		FClod& C = Clods[i];
		if (C.Life > 0.f) { C.Life -= Dt; C.V *= FMath::Exp(-1.5f * Dt); C.V.Y -= (Medium(C.P) == ERigMedium::Soil ? 100.f : 700.f) * Dt; C.P += C.V * Dt; }
		else if (Spawn > 0)
		{
			--Spawn;
			C.P = Src[FMath::RandHelper(Src.Num())] + FVector2D(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f));
			C.V = Vel * -0.25f + FVector2D(FMath::FRandRange(-200.f, 200.f), FMath::FRandRange(-120.f, 260.f));
			C.Life = FMath::FRandRange(0.4f, 1.2f);
		}
		ClodPool->UpdateInstanceTransform(i, C.Life > 0.f ? FTransform(FRotator(C.Life * 200.f, 0, 0), FVector(C.P.X, (i % 5) * 30.f - 60.f, C.P.Y), FVector(C.Life * 0.2f + 0.01f)) : Gone, false, i == Clods.Num() - 1, true);
	}
}

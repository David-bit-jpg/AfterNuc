#include "OWSoil.h"
#include "Animation/AnimSequence.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const float Bands[3] = { 3500.f, 7500.f, 12000.f };
	const FRotator TopDownText(40.f, 225.f, 0.f);
	UMaterialInterface* RockMI(const TCHAR* N) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Mat/MI_PxR_%s.MI_PxR_%s"), N, N)); }
	const FTransform Gone(FQuat::Identity, FVector(0, 0, -90000), FVector(0.0001f));
}

AOWSoil::AOWSoil()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

int32 AOWSoil::Stratum(const FVector2D& P) const
{
	int32 S = 0;   // same curve as M_Soil_v2
	for (int32 k = 0; k < 3; ++k)
		if (-P.Y > Bands[k] + 300.f * FMath::Sin(P.X / 1700.f + k * 2.f) + 150.f * FMath::Sin(P.X / 610.f + k)) S = k + 1;
	return S;
}
const TCHAR* AOWSoil::StratumName(int32 S) { const TCHAR* N[] = { TEXT("Topsoil"), TEXT("Clay"), TEXT("Gravel"), TEXT("Deep rock dust") }; return N[FMath::Clamp(S, 0, 3)]; }
float AOWSoil::Looseness(int32 S) { const float L[] = { 1.f, 0.78f, 0.6f, 0.45f }; return L[FMath::Clamp(S, 0, 3)]; }
const TCHAR* AOWSoil::KindName(int32 K) { const TCHAR* N[] = { TEXT("Scrap"), TEXT("Ore"), TEXT("Isotope"), TEXT("Crystal") }; return N[FMath::Clamp(K, 0, 3)]; }

UInstancedStaticMeshComponent* AOWSoil::Pool(UStaticMesh* M, UMaterialInterface* Mat, bool bSlice, bool bCollide)
{
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(M);
	P->SetMaterial(0, Mat);
	P->SetMobility(EComponentMobility::Movable);
	P->NumCustomDataFloats = 1;
	P->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollide) { P->SetCollisionObjectType(ECC_WorldStatic); P->SetCollisionResponseToAllChannels(ECR_Block); }
	P->SetCastShadow(!bSlice);
	P->SetupAttachment(bSlice ? Slice.Get() : RootComponent.Get());
	P->RegisterComponent();
	Pools.Add(P);
	return P;
}

UMaterialInstanceDynamic* AOWSoil::ObjMat(const TCHAR* Tile, FLinearColor Tint, float Glow)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_SoilObj_v2.M_SoilObj_v2")), this);
	if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile))) M->SetTextureParameterValue(TEXT("T0"), T);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	M->SetScalarParameterValue(TEXT("Glow"), Glow);
	Mids.Add(M);
	return M;
}

UStaticMeshComponent* AOWSoil::Piece(UStaticMesh* M, UMaterialInterface* Mat, USceneComponent* Parent, FVector Loc, FVector Scale, bool bCollide)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(M);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollide) { C->SetCollisionObjectType(ECC_WorldStatic); C->SetCollisionResponseToAllChannels(ECR_Block); }
	C->SetupAttachment(Parent);
	C->SetRelativeLocation(Loc);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	return C;
}

void AOWSoil::Label(const FString& T, FVector At, FRotator Rot, USceneComponent* Parent, float Size)
{
	UTextRenderComponent* C = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transient);
	C->SetText(FText::FromString(T));
	C->SetHorizontalAlignment(EHTA_Center);
	C->SetWorldSize(Size);
	C->SetTextRenderColor(FColor(255, 214, 140));
	C->SetupAttachment(Parent);
	C->SetRelativeLocationAndRotation(At, Rot);
	C->RegisterComponent();
}

void AOWSoil::BeginPlay()
{
	Super::BeginPlay();
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Slice = NewObject<USceneComponent>(this, TEXT("Slice"), RF_Transient);
	Slice->SetMobility(EComponentMobility::Movable);
	Slice->SetupAttachment(RootComponent);
	Slice->RegisterComponent();
	BuildSlice();
	BuildSurface();
	BuildBase();
	SetShown(false);
}

void AOWSoil::BuildSlice()
{
	FRandomStream R(11);
	UMaterialInstanceDynamic* Back = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_Soil_v2.M_Soil_v2")), this);
	Mids.Add(Back);
	// The backdrop goes past every edge of the playable slice, so its end is never seen.
	const float W = MaxX - MinX + 8000.f, H = Bottom + 4000.f;
	Piece(Cube, Back, Slice, FVector((MinX + MaxX) * 0.5f, -260.f, -H * 0.5f - 12.f), FVector(W / 100.f, 0.1f, H / 100.f), false)->SetCastShadow(false);

	RockPool = Pool(Ball, ObjMat(TEXT("rock"), FLinearColor(0.85f, 0.82f, 0.78f), 0.f), true, false);
	const FLinearColor OreC[] = { FLinearColor(0.8f, 0.45f, 0.25f), FLinearColor(0.95f, 0.75f, 0.3f), FLinearColor(0.45f, 0.95f, 0.35f), FLinearColor(0.4f, 0.75f, 1.f) };
	const TCHAR* OreT[] = { TEXT("metal"), TEXT("ore"), TEXT("radrock"), TEXT("crystal") };
	for (int32 k = 0; k < 4; ++k) OrePools.Add(Pool(Cube, ObjMat(OreT[k], OreC[k], 0.35f), true, false));
	auto Spot = [&](float Z0, float Z1) { return FVector2D(R.FRandRange(MinX + 600.f, MaxX - 600.f), -R.FRandRange(Z0, Z1)); };
	// Boulders: bigger and denser with depth, with room between them to swim through.
	for (int32 Try = 0; Try < 4000 && Rocks.Num() < 420; ++Try)
	{
		FSoilRock K;
		K.P = Spot(1400.f, Bottom);
		K.R = FMath::Lerp(90.f, 330.f, FMath::Pow(R.FRand(), 2.f) * (0.5f + 0.5f * (-K.P.Y / Bottom)));
		if (FVector2D::Distance(K.P, Dock) < K.R + 1700.f) continue;
		if (Rocks.ContainsByPredicate([&](const FSoilRock& O) { return FVector2D::Distance(O.P, K.P) < O.R + K.R + 560.f; })) continue;
		K.HP = K.R / 60.f;
		K.Inst.Add(RockPool->AddInstance(FTransform(FRotator(R.FRandRange(0, 360), R.FRandRange(0, 360), 0), FVector(K.P.X, 0, K.P.Y), FVector(K.R * 1.9f, K.R * 1.7f, K.R * 1.9f) / 100.f)));
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector2D D = FVector2D(1, 0).GetRotated(R.FRandRange(0, 360)) * K.R * 0.55f;
			K.Inst.Add(RockPool->AddInstance(FTransform(FRotator(R.FRandRange(0, 360), R.FRandRange(0, 360), 0), FVector(K.P.X + D.X, R.FRandRange(-40, 40), K.P.Y + D.Y), FVector(R.FRandRange(0.75f, 1.05f), 1.f, R.FRandRange(0.7f, 1.f)) * K.R / 100.f)));
		}
		Rocks.Add(K);
	}
	for (int32 Try = 0; Try < 4000 && Ores.Num() < 320; ++Try)
	{
		FSoilOre O;
		O.P = Spot(900.f, Bottom - 300.f);
		const int32 S = Stratum(O.P);
		const float Roll = R.FRand();
		O.Kind = S == 0 ? (Roll < 0.7f ? 0 : 1) : S == 1 ? (Roll < 0.25f ? 0 : 1) : S == 2 ? (Roll < 0.45f ? 1 : 2) : (Roll < 0.45f ? 2 : 3);
		if (FVector2D::Distance(O.P, Dock) < 1200.f) continue;
		if (Rocks.ContainsByPredicate([&](const FSoilRock& K) { return FVector2D::Distance(K.P, O.P) < K.R + 60.f; })) continue;
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector2D D = FVector2D(R.FRandRange(-45, 45), R.FRandRange(-45, 45));
			O.Inst.Add(OrePools[O.Kind]->AddInstance(FTransform(FRotator(R.FRandRange(0, 90), R.FRandRange(0, 90), R.FRandRange(0, 90)), FVector(O.P.X + D.X, R.FRandRange(-30, 30), O.P.Y + D.Y), FVector(R.FRandRange(0.3f, 0.6f)))));
		}
		Ores.Add(O);
	}
	UMaterialInstanceDynamic* Skin = ObjMat(TEXT("leather"), FLinearColor(0.95f, 0.5f, 0.45f), 0.25f);
	for (int32 i = 0; i < 12; ++i)
	{
		FSoilWorm Wm;
		Wm.Home = Wm.P = Spot(3800.f, Bottom - 800.f);
		if (FVector2D::Distance(Wm.P, Dock) < 4000.f) { Wm.Home.X += 6000.f * (Wm.P.X < Dock.X ? -1.f : 1.f); Wm.P = Wm.Home; }
		Wm.Phase = R.FRand() * 6.f;
		Wm.HP = 3;
		for (int32 k = 0; k < 9; ++k)
		{
			const float S = k == 0 ? 1.15f : FMath::Lerp(1.f, 0.35f, k / 8.f);
			Wm.Seg.Add(Piece(Ball, Skin, Slice, FVector(Wm.P.X, 0, Wm.P.Y), FVector(S * 1.1f, S, S), false));
		}
		Worms.Add(Wm);
	}
	ClodPool = Pool(Cube, ObjMat(TEXT("dirt"), FLinearColor(1.25f, 1.05f, 0.85f), 0.f), true, false);
	Clods.SetNum(90);
	for (int32 i = 0; i < Clods.Num(); ++i) ClodPool->AddInstance(Gone);
	// The dock: a steel gate with a lit sign, behind the slice so the mole parks in front of it.
	UMaterialInterface* Steel = ObjMat(TEXT("steel"), FLinearColor(0.9f, 0.92f, 0.95f), 0.12f);
	UMaterialInterface* Warm = ObjMat(TEXT("metal"), FLinearColor(1.f, 0.6f, 0.25f), 0.5f);
	const FVector D(Dock.X, 0, Dock.Y);
	Piece(Cube, Steel, Slice, D + FVector(0, -180, 0), FVector(15.f, 0.3f, 6.5f), false);
	for (const float s : { -1.f, 1.f })
	{
		Piece(Cube, Warm, Slice, D + FVector(0, -150, s * 310), FVector(15.f, 1.2f, 0.4f), false);
		Piece(Cube, Steel, Slice, D + FVector(s * 770, -150, 0), FVector(0.4f, 1.2f, 6.6f), false);
	}
	Label(TEXT("HAVEN STATION"), D + FVector(0, 60, 400), FRotator(0, 90, 0), Slice, 130.f);
}

void AOWSoil::BuildSurface()
{
	// Wasteland around the town, a little lower than its ground, with a wall of rock at the far edge.
	FRandomStream R(5);
	const float Y0 = -12000.f, Y1 = 18600.f;
	UStaticMeshComponent* G = Piece(Cube, nullptr, RootComponent, FVector((MinX + MaxX) * 0.5f, (Y0 + Y1) * 0.5f, -13.f), FVector((MaxX - MinX) / 100.f, (Y1 - Y0) / 100.f, 0.2f), true);
	G->SetMaterial(0, ObjMat(TEXT("dirt"), FLinearColor(1.f, 0.92f, 0.8f), 0.f));
	UInstancedStaticMeshComponent* GP = Pool(Cube, RockMI(TEXT("dirt")), false, false);
	GP->SetCustomDataValue(GP->AddInstance(FTransform(FQuat::Identity, FVector((MinX + MaxX) * 0.5f, (Y0 + Y1) * 0.5f, -10.f), FVector((MaxX - MinX) / 100.f, (Y1 - Y0) / 100.f, 0.16f))), 0, 1.f, true);
	G->SetVisibility(false);   // collision only; the lit pool above is what you see
	UInstancedStaticMeshComponent* Bo = Pool(Ball, RockMI(TEXT("rock")), false, true);
	for (int32 i = 0; i < 420; ++i)
	{
		const FVector P(R.FRandRange(MinX + 300, MaxX - 300), R.FRandRange(Y0 + 300, Y1 - 300), 0);
		if (P.X > -500 && P.X < 10100 && P.Y > -500 && P.Y < 7100) continue;
		const float S = FMath::Lerp(0.5f, 4.f, FMath::Pow(R.FRand(), 3.f));
		Bo->SetCustomDataValue(Bo->AddInstance(FTransform(FRotator(0, R.FRandRange(0, 360), 0), P, FVector(S, S * R.FRandRange(0.7f, 1.2f), S * 0.8f))), 0, 1.f, true);
	}
	for (const TCHAR* N : { TEXT("prop_tree"), TEXT("prop_weeds"), TEXT("prop_shrub_b"), TEXT("prop_grass_a") })
	{
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Meshes/SM_%s.SM_%s"), N, N));
		if (!M) continue;
		UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		P->SetStaticMesh(M);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetupAttachment(RootComponent);
		P->RegisterComponent();
		for (int32 i = 0; i < 220; ++i)
		{
			const FVector At(R.FRandRange(MinX, MaxX), R.FRandRange(Y0, Y1), 0);
			if (At.X > -100 && At.X < 9700 && At.Y > -100 && At.Y < 6700) continue;
			P->AddInstance(FTransform(FRotator(0, R.FRandRange(0, 360), 0), At));
		}
	}
	for (const float s : { 0.f, 1.f })
	{
		UStaticMeshComponent* A = Piece(Cube, RockMI(TEXT("rock")), RootComponent, FVector(FMath::Lerp(MinX, MaxX, s), (Y0 + Y1) * 0.5f, 150), FVector(2.f, (Y1 - Y0) / 100.f, 4.f), true);
		UStaticMeshComponent* B = Piece(Cube, RockMI(TEXT("rock")), RootComponent, FVector((MinX + MaxX) * 0.5f, FMath::Lerp(Y0, Y1, s), 150), FVector((MaxX - MinX) / 100.f, 2.f, 4.f), true);
		A->SetVisibility(false); B->SetVisibility(false);
	}
}

void AOWSoil::BuildBase()
{
	auto Add = [&](UInstancedStaticMeshComponent* P, FVector L, FVector S) { P->SetCustomDataValue(P->AddInstance(FTransform(FQuat::Identity, Base + L, S)), 0, 1.f, true); };
	UInstancedStaticMeshComponent* Floor = Pool(Cube, RockMI(TEXT("concrete")), false, true);
	UInstancedStaticMeshComponent* Wall = Pool(Cube, RockMI(TEXT("metal")), false, true);
	UInstancedStaticMeshComponent* Door = Pool(Cube, RockMI(TEXT("steel")), false, true);
	Add(Floor, FVector(0, 0, -10), FVector(17.f, 13.f, 0.2f));
	// Walls facing the camera stay low; the two far ones are full height.
	Add(Wall, FVector(0, 660, 130), FVector(17.f, 0.3f, 2.6f));
	Add(Wall, FVector(860, 0, 130), FVector(0.3f, 13.5f, 2.6f));
	Add(Wall, FVector(0, -660, 25), FVector(17.f, 0.3f, 0.5f));
	Add(Wall, FVector(-860, 0, 25), FVector(0.3f, 13.5f, 0.5f));
	for (const FVector& B : { FVector(0, -680, 150), FVector(-880, 0, 150) })   // invisible upper half: nobody climbs out
	{
		UStaticMeshComponent* C = Piece(Cube, nullptr, RootComponent, Base + B, B.X == 0 ? FVector(17.f, 0.3f, 3.f) : FVector(0.3f, 13.5f, 3.f), true);
		C->SetVisibility(false);
	}
	Add(Door, FVector(-790, 0, 60), FVector(0.6f, 2.2f, 1.2f));
	// A roof you never see, so the sun stays out.
	UStaticMeshComponent* Roof = Piece(Cube, RockMI(TEXT("concrete")), RootComponent, Base + FVector(0, 0, 400), FVector(60.f, 60.f, 0.2f), false);
	Roof->SetHiddenInGame(true);
	Roof->bCastHiddenShadow = true;
	Roof->MarkRenderStateDirty();
	auto Prop = [&](const TCHAR* N, FVector L, float Yaw = 0.f)
	{
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Meshes/SM_prop_%s.SM_prop_%s"), N, N)))
			Piece(M, nullptr, RootComponent, Base + L, FVector(1.f), false)->SetRelativeRotation(FRotator(0, Yaw, 0));
	};
	Prop(TEXT("bookshelf_0"), FVector(-250, 600, 0)); Prop(TEXT("deskpc_0"), FVector(-420, 590, 0));
	Prop(TEXT("checkout_0"), FVector(350, 560, 0)); Prop(TEXT("shelf_0"), FVector(550, 590, 0)); Prop(TEXT("crate"), FVector(180, 600, 0)); Prop(TEXT("box"), FVector(700, 560, 0));
	Prop(TEXT("barrel"), FVector(780, 300, 0)); Prop(TEXT("cabinet_0"), FVector(790, -250, 0)); Prop(TEXT("crate"), FVector(780, 180, 0));
	Prop(TEXT("table_0"), FVector(0, -250, 0)); Prop(TEXT("chair_0"), FVector(-110, -250, 0)); Prop(TEXT("chair_0"), FVector(110, -250, 0));
	Prop(TEXT("sofa_0"), FVector(380, -540, 0)); Prop(TEXT("bedsingle_0"), FVector(-450, -500, 0)); Prop(TEXT("plant"), FVector(-700, 560, 0)); Prop(TEXT("floorlamp"), FVector(640, -520, 0));
	for (const FVector& L : { FVector(-350, 250, 320), FVector(400, 250, 320), FVector(0, -350, 320) })
	{
		UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		P->SetupAttachment(RootComponent);
		P->SetRelativeLocation(Base + L);
		P->SetIntensity(16000.f);
		P->SetAttenuationRadius(1100.f);
		P->SetLightColor(FLinearColor(1.f, 0.82f, 0.58f));
		P->SetCastShadows(false);
		P->RegisterComponent();
	}
	USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	const struct { FVector L; float Yaw; const TCHAR* Name; } Npc[] = { { BoardPos() + FVector(0, 70, 0), 180, TEXT("MISSIONS") }, { TraderPos() + FVector(0, 50, 0), 180, TEXT("TRADER") }, { WorkshopPos() + FVector(70, 0, 0), 90, TEXT("WORKSHOP") } };
	for (const auto& N : Npc)
	{
		USkeletalMeshComponent* C = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
		C->SetSkeletalMesh(SK);
		C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_Px_Char0.MI_Px_Char0")));
		C->SetMaterial(1, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_Px_Char1.MI_Px_Char1")));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(RootComponent);
		C->SetRelativeLocationAndRotation(N.L, FRotator(0, N.Yaw, 0));
		C->RegisterComponent();
		if (Idle) C->PlayAnimation(Idle, true);
		Label(N.Name, N.L + FVector(0, 0, 225), TopDownText, RootComponent, 46.f);
	}
	Label(TEXT("MOLE HATCH"), HatchPos() + FVector(-100, 0, 170), TopDownText, RootComponent, 46.f);
}

void AOWSoil::SetSlice(float Y) { Slice->SetRelativeLocation(FVector(0, Y, 0)); }
void AOWSoil::SetShown(bool bShow) { Slice->SetVisibility(bShow, true); }

void AOWSoil::UpdateLight(const FVector& C, float LightR, float Ping)
{
	for (UMaterialInstanceDynamic* M : Mids)
	{
		M->SetVectorParameterValue(TEXT("Center"), FLinearColor(C.X, C.Y, C.Z));
		M->SetScalarParameterValue(TEXT("LightR"), LightR);
		M->SetScalarParameterValue(TEXT("Ping"), Ping);
	}
}

bool AOWSoil::TickWorms(float Dt, const FVector2D& Mole, const FVector2D& MoleVel, bool bLoud, FVector2D& OutHit)
{
	bool bHit = false;
	for (FSoilWorm& W : Worms)
	{
		if (W.HP <= 0) continue;
		const float Dist = FVector2D::Distance(W.P, Mole);
		W.Phase += Dt; W.HitCool -= Dt; W.Retreat -= Dt; W.Alert -= Dt;
		// They hear: a moving mole from 18 m, a sonar ping from 45 m.
		if ((Dist < 1800.f && MoleVel.Size() > 120.f) || (bLoud && Dist < 4500.f)) W.Alert = 8.f;
		FVector2D Want;
		float Sp = 160.f;
		if (W.Retreat > 0.f) { Want = W.P - Mole; Sp = 480.f; }
		else if (W.Alert > 0.f) { Want = Mole - W.P; Sp = 520.f; }
		else { Want = W.Home + FVector2D(FMath::Cos(W.Phase * 0.35f), FMath::Sin(W.Phase * 0.5f)) * 700.f - W.P; }
		const FVector2D Dir = Want.GetSafeNormal();
		const FVector2D Wiggle = FVector2D(-Dir.Y, Dir.X) * FMath::Sin(W.Phase * 5.f) * 0.5f;
		W.V = FMath::Vector2DInterpTo(W.V, (Dir + Wiggle) * Sp, Dt, 2.5f);
		W.P += W.V * Dt;
		W.P.Y = FMath::Min(W.P.Y, -700.f);   // they never surface
		if (Dist < 8000.f)
		{
			if (!W.Trail.Num() || FVector2D::Distance(W.Trail[0], W.P) > 12.f) { W.Trail.Insert(W.P, 0); if (W.Trail.Num() > 60) W.Trail.SetNum(60); }
			for (int32 k = 0; k < W.Seg.Num(); ++k)
			{
				const FVector2D S = W.Trail.Num() ? W.Trail[FMath::Min(k * 5, W.Trail.Num() - 1)] : W.P;
				W.Seg[k]->SetRelativeLocation(FVector(S.X, 0, S.Y));
			}
		}
		// Hull test: the mole is a 9.4 x 4.2 m capsule lying along X.
		const FVector2D Near(FMath::Clamp(W.P.X, Mole.X - 260.f, Mole.X + 260.f), Mole.Y);
		if (W.Retreat <= 0.f && W.HitCool <= 0.f && FVector2D::Distance(W.P, Near) < 280.f)
		{
			W.HitCool = 3.f; W.Retreat = 4.f; W.Alert = 8.f;
			OutHit = W.P; bHit = true;
		}
	}
	return bHit;
}

void AOWSoil::TickClods(float Dt, const FVector2D& At, const FVector2D& Vel, float HL, float HH)
{
	const float Sp = Vel.Size();
	float Spawn = Sp / 380.f * 75.f * Dt + (FMath::FRand() < 0.5f ? 0.f : 0.5f);
	if (Sp < 25.f) Spawn = 0.f;
	for (int32 i = 0; i < Clods.Num(); ++i)
	{
		FClod& C = Clods[i];
		if (C.Life > 0.f)
		{
			C.Life -= Dt; C.V *= FMath::Exp(-2.f * Dt); C.V.Y -= 120.f * Dt; C.P += C.V * Dt;
		}
		else if (Spawn >= 1.f)
		{
			Spawn -= 1.f;
			const FVector2D Dir = Vel / FMath::Max(Sp, 1.f);
			const float S = FMath::FRand() < 0.5f ? -1.f : 1.f;
			// Pushed aside along the hull, then falling back in behind it.
			C.P = At + FVector2D(Dir.X * HL * FMath::FRandRange(-0.9f, 1.1f) + FMath::FRandRange(-60.f, 60.f), Dir.Y * HH + S * (HH + FMath::FRandRange(0.f, 50.f)));
			C.V = FVector2D(-Dir.X * 90.f, S * FMath::FRandRange(20.f, 150.f) - Dir.Y * 60.f);
			C.Life = FMath::FRandRange(0.5f, 1.3f);
		}
		const float Sz = FMath::Max(C.Life, 0.f) * 0.2f + 0.0001f;
		ClodPool->UpdateInstanceTransform(i, C.Life > 0.f ? FTransform(FRotator(C.Life * 200.f, i * 37.f, 0), FVector(C.P.X, (i % 5) * 30.f - 60.f, C.P.Y), FVector(Sz)) : Gone, false, i == Clods.Num() - 1, true);
	}
}

void AOWSoil::HideRock(FSoilRock& R) { R.bGone = true; for (const int32 i : R.Inst) RockPool->UpdateInstanceTransform(i, Gone, false, true, true); }
void AOWSoil::HideOre(FSoilOre& O) { O.bGone = true; for (const int32 i : O.Inst) OrePools[O.Kind]->UpdateInstanceTransform(i, Gone, false, true, true); }
void AOWSoil::KillWorm(int32 i) { Worms[i].HP = 0; for (UStaticMeshComponent* S : Worms[i].Seg) S->SetWorldScale3D(FVector(0.0001f)); }

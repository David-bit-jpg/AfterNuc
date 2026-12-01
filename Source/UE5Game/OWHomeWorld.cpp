#include "OWHomeWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const FTransform GoneT(FQuat::Identity, FVector(0, 0, -900000), FVector(0.0001f));
	UStaticMesh* Shape3(const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), N, N)); }
	UTexture2D* Tile3(const TCHAR* N) { return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), N, N)); }
	const TCHAR* LayerTile[] = { TEXT("dirt"), TEXT("dirt"), TEXT("rock"), TEXT("deeprock") };
	const FLinearColor LayerTint[] = { FLinearColor(0.9f, 0.82f, 0.72f), FLinearColor(1.0f, 0.68f, 0.52f), FLinearColor(0.8f, 0.76f, 0.7f), FLinearColor(0.75f, 0.75f, 0.85f) };
}

AOWHomeWorld::AOWHomeWorld()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AOWHomeWorld::LoadData()
{
	FString S; TSharedPtr<FJsonObject> J;
	if (FFileHelper::LoadFileToString(S, *(FPaths::ProjectDir() / TEXT("Data/burrow_soil.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), J) && J)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J->TryGetArrayField(TEXT("layers"), A))
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O) continue;
				FSoilLayer L;
				L.Name = O->GetStringField(TEXT("name"));
				L.Bottom = O->GetNumberField(TEXT("bottom_m"));
				L.Gamma = O->GetNumberField(TEXT("unit_weight_kn_m3")) * 1000;
				L.Cohesion = O->GetNumberField(TEXT("cohesion_kpa")) * 1000;
				L.Phi = FMath::DegreesToRadians(O->GetNumberField(TEXT("friction_deg")));
				L.Sensitivity = O->GetNumberField(TEXT("sensitivity"));
				L.Energy = O->GetNumberField(TEXT("specific_energy_mj_m3")) * 1e6;
				L.Viscosity = O->GetNumberField(TEXT("viscosity_kpa_s_m")) * 1000;
				Layers.Add(L);
			}
		const TSharedPtr<FJsonObject>* M = nullptr;
		if (J->TryGetObjectField(TEXT("machine"), M))
		{
			Machine.EngineW = (*M)->GetNumberField(TEXT("engine_mw")) * 1e6;
			Machine.DrillW = (*M)->GetNumberField(TEXT("drill_mw")) * 1e6;
			Machine.Eta = (*M)->GetNumberField(TEXT("efficiency"));
			Machine.SpinUp = (*M)->GetNumberField(TEXT("spin_up_s"));
			Machine.Cd = (*M)->GetNumberField(TEXT("drag_coefficient"));
			Machine.K = (*M)->GetNumberField(TEXT("side_pressure_ratio"));
			Machine.BoulderEnergy = (*M)->GetNumberField(TEXT("boulder_specific_energy_mj_m3")) * 1e6;
		}
	}
	if (!Layers.Num()) { UE_LOG(LogTemp, Warning, TEXT("burrow_soil.json missing or broken: using clay everywhere")); Layers.Add(FSoilLayer()); Layers[0].Bottom = 1e6; }
}

bool AOWHomeWorld::Solid(const FVector& P) const { return P.Z < 0.f && CavernAt(P) == INDEX_NONE; }

int32 AOWHomeWorld::CavernAt(const FVector& P) const
{
	for (int32 i = 0; i < Caverns.Num(); ++i)
		if (P.Z > Caverns[i].Floor && ((P - Caverns[i].C) / Caverns[i].R).SizeSquared() < 1.f) return i;
	return INDEX_NONE;
}

float AOWHomeWorld::FloorAt(const FVector& P) const
{
	if (P.Z > -50.f) return 0.f;
	for (const FCavern& C : Caverns)
		if (FMath::Square((P.X - C.C.X) / C.R.X) + FMath::Square((P.Y - C.C.Y) / C.R.Y) < 1.f && P.Z > C.Floor - 150.f && P.Z < C.C.Z + C.R.Z) return C.Floor;
	return -1e6f;
}

const FSoilLayer& AOWHomeWorld::LayerAt(float Z) const
{
	for (const FSoilLayer& L : Layers) if (-Z / 100.f < L.Bottom) return L;
	return Layers.Last();
}

const TCHAR* AOWHomeWorld::OreName(int32 K) { const TCHAR* N[] = { TEXT("Scrap"), TEXT("Iron ore"), TEXT("Isotope"), TEXT("Crystal") }; return N[FMath::Clamp(K, 0, 3)]; }

UMaterialInstanceDynamic* AOWHomeWorld::SoilMat(int32 Layer, bool bShell)
{
	Layer = FMath::Clamp(Layer, 0, 3);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_FPSoil_v3.M_FPSoil_v3")), this);
	if (UTexture2D* T = Tile3(LayerTile[Layer])) M->SetTextureParameterValue(TEXT("Tex"), T);
	M->SetVectorParameterValue(TEXT("Tint"), LayerTint[Layer]);
	M->SetScalarParameterValue(TEXT("ShellOn"), bShell ? 1.f : 0.f);
	Cut.Add(M);
	if (bShell) ShellMats.Add(M);
	return M;
}

UMaterialInstanceDynamic* AOWHomeWorld::UVMat(const TCHAR* Tile, FLinearColor Tint, float Tiling)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_PixelUV_v7.M_PixelUV_v7")), this);
	if (UTexture2D* T = Tile3(Tile)) { M->SetTextureParameterValue(TEXT("Tex"), T); M->SetScalarParameterValue(TEXT("TexSize"), T->GetSizeX()); }
	M->SetScalarParameterValue(TEXT("Tiling"), Tiling);
	M->SetScalarParameterValue(TEXT("NoVis"), 1.f);
	M->SetVectorParameterValue(TEXT("Tint"), Tint);
	Keep.Add(M);
	return M;
}

UStaticMeshComponent* AOWHomeWorld::Put(const TCHAR* Sh, UMaterialInterface* M, FVector L, FVector S, FRotator R, bool bCollide)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(Shape3(Sh));
	if (M) C->SetMaterial(0, M);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	C->SetCollisionObjectType(ECC_WorldDynamic);   // things: the home bumps into these, never into the ground itself
	C->SetCollisionResponseToAllChannels(ECR_Block);
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(L, R);
	C->SetRelativeScale3D(S);
	C->RegisterComponent();
	Keep.Add(C);
	if (bCollide && L.Z < -300.f && M) XWire(C, WireThing);
	if (L.Z > -300.f) Above.Add(C);
	return C;
}

UMaterialInstanceDynamic* AOWHomeWorld::XMat(bool bWire, FLinearColor C, float Range, float Base)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, bWire ? TEXT("/Game/Pixel3D/Mat/M_XRayWire_v3.M_XRayWire_v3") : TEXT("/Game/Pixel3D/Mat/M_XRayPoint_v3.M_XRayPoint_v3")), this);
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Range"), Range);
	M->SetScalarParameterValue(TEXT("Base"), Base);
	XMats.Add(M);
	return M;
}

void AOWHomeWorld::XWire(UStaticMeshComponent* Of, UMaterialInterface* M)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(Of->GetStaticMesh());
	for (int32 i = 0; i < C->GetNumMaterials(); ++i) C->SetMaterial(i, M);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetupAttachment(Of);
	C->RegisterComponent();
	Keep.Add(C);
}

UInstancedStaticMeshComponent* AOWHomeWorld::XPoints(FLinearColor C, float Range)
{
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(Shape3(TEXT("Cube")));
	P->SetMaterial(0, XMat(false, C, Range, 0.9f));
	P->SetMobility(EComponentMobility::Movable);
	P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	P->SetCastShadow(false);
	P->SetupAttachment(RootComponent);
	P->RegisterComponent();
	Keep.Add(P);
	return P;
}

void AOWHomeWorld::Pick(const TCHAR* What, FVector At, FLinearColor C)
{
	FHomePick K; K.P = At; K.What = What;
	const bool bCrystal = K.What == TEXT("Crystal");
	K.Mesh = Put(bCrystal ? TEXT("Cone") : TEXT("Cube"), nullptr, At + FVector(0, 0, bCrystal ? 25 : 12), bCrystal ? FVector(0.22f, 0.22f, 0.55f) : FVector(0.45f, 0.3f, 0.24f), FRotator(bCrystal ? 8 : 12, At.X * 3.f, 0), false);
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_RigFlat_v1.M_RigFlat_v1")), this);
	M->SetVectorParameterValue(TEXT("Color"), C);
	K.Mesh->SetMaterial(0, bCrystal ? (UMaterialInterface*)M : UVMat(TEXT("metal"), FLinearColor(0.8f, 0.5f, 0.35f)));
	Light(At + FVector(0, 0, 60), C, bCrystal ? 0.6f : 0.25f, 260.f);
	Picks.Add(K);
}

int32 AOWHomeWorld::TickBeasts(float Dt, const FVector& Home, float Reach, float Noise)
{
	int32 Hit = INDEX_NONE;
	for (int32 i = 0; i < Beasts.Num(); ++i)
	{
		FHomeBeast& B = Beasts[i];
		B.Phase += Dt; B.Alert -= Dt; B.Cool -= Dt;
		const float D = FVector::Dist(B.P, Home);
		if (D < Noise) B.Alert = 7.f;
		FVector Want = B.Home + FVector(FMath::Cos(B.Phase * 0.21f) * 1500.f, FMath::Sin(B.Phase * 0.17f) * 1500.f, FMath::Sin(B.Phase * 0.3f) * 500.f) - B.P;
		float Sp = 230.f;
		if (B.Alert > 0.f)
		{
			// It circles first, and comes in when it has made up its mind.
			const float Ring = FMath::Fmod(B.Phase, 16.f) < 10.f ? 1500.f : 0.f;
			const FVector Out = (B.P - Home).GetSafeNormal();
			Want = B.Cool > 0.f ? Out * 100.f : Home + Out * Ring + FVector::CrossProduct(Out, FVector::UpVector) * Ring * 0.8f - B.P;
			Sp = Ring > 0.f ? 420.f : 620.f;
		}
		const FVector Dir = Want.GetSafeNormal();
		B.V = FMath::VInterpTo(B.V, (Dir + FVector::CrossProduct(Dir, FVector::UpVector) * FMath::Sin(B.Phase * 4.f) * 0.4f) * Sp, Dt, 1.8f);
		const FVector N = B.P + B.V * Dt;
		if (Solid(N + B.V.GetSafeNormal() * 120.f)) B.P = N; else B.V = -B.V * 0.6f;   // they never leave the soil
		if (!B.Trail.Num() || FVector::Dist(B.Trail[0], B.P) > 30.f) { B.Trail.Insert(B.P, 0); if (B.Trail.Num() > BeastSegs * 4) B.Trail.SetNum(BeastSegs * 4); }
		if (D < Reach && B.Cool <= 0.f) { B.Cool = 6.f; Hit = i; }
		if (D > 12000.f) continue;
		for (int32 s = 0; s < BeastSegs; ++s)
		{
			const FVector C = B.Trail[FMath::Min(s * 4, B.Trail.Num() - 1)];
			const float R = (s == 0 ? 70.f : FMath::Lerp(110.f, 22.f, float(s) / BeastSegs)) * (1.f + 0.06f * FMath::Sin(B.Phase * 5.f + s));
			const FVector F = B.V.GetSafeNormal(), U = FVector::CrossProduct(F, FVector::UpVector).GetSafeNormal(), W = FVector::CrossProduct(U, F);
			for (int32 k = 0; k < BeastPts; ++k)
			{
				const float A = 2 * PI * k / BeastPts;
				const float Spike = k % 5 == 0 ? 1.5f : 1.f;   // a fringe of something along its sides
				PtBeast->UpdateInstanceTransform(B.First + s * BeastPts + k, FTransform(FQuat::Identity, C + (U * FMath::Cos(A) + W * FMath::Sin(A)) * R * Spike + F * (k % 2) * 25.f, FVector(0.07f)), true, false, true);
			}
		}
	}
	if (Beasts.Num()) PtBeast->MarkRenderStateDirty();
	return Hit;
}

UStaticMeshComponent* AOWHomeWorld::Prop(const TCHAR* Name, FVector L, float Yaw)
{
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Meshes/SM_%s.SM_%s"), Name, Name));
	if (!M) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(M);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(L, FRotator(0, Yaw, 0));
	C->RegisterComponent();
	// The library's materials darken by the top-down view's line of sight; here they are always fully lit.
	for (int32 i = 0; i < C->GetNumMaterials(); ++i)
		if (UMaterialInstanceDynamic* D = C->CreateAndSetMaterialInstanceDynamic(i)) D->SetScalarParameterValue(TEXT("NoVis"), 1.f);
	Keep.Add(C);
	if (L.Z < -300.f) XWire(C, WireThing); else Above.Add(C);
	return C;
}

void AOWHomeWorld::Light(FVector L, FLinearColor C, float I, float R)
{
	UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	P->SetMobility(EComponentMobility::Movable);
	P->SetupAttachment(RootComponent);
	P->SetRelativeLocation(L);
	P->SetIntensityUnits(ELightUnits::Unitless);
	P->SetIntensity(I * 1200.f);
	P->SetAttenuationRadius(R);
	P->SetLightColor(C);
	P->SetCastShadows(false);
	P->RegisterComponent();
	Keep.Add(P);
}

void AOWHomeWorld::BuildCavern(const FCavern& C, int32 Index)
{
	// A rough sphere seen from inside, flattened at its floor.
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	const int32 NU = 56, NV = 28;
	for (int32 v = 0; v <= NV; ++v)
		for (int32 u = 0; u <= NU; ++u)
		{
			const float A = 2 * PI * (u % NU) / NU, B = PI * v / NV;
			const FVector D(FMath::Sin(B) * FMath::Cos(A), FMath::Sin(B) * FMath::Sin(A), FMath::Cos(B));
			const float Rough = 1.f + 0.05f * FMath::PerlinNoise3D(D * 4.f + FVector(Index * 7.3f)) + 0.03f * FMath::PerlinNoise3D(D * 11.f + FVector(Index * 3.1f));
			FVector P = C.C + D * C.R * Rough;
			P.Z = FMath::Max(P.Z, C.Floor + 14.f * FMath::PerlinNoise2D(FVector2D(P.X, P.Y) / 260.f) - 8.f);
			V.Add(P); N.Add(-D); UV.Add(FVector2D(u, v));
		}
	for (int32 v = 0; v < NV; ++v)
		for (int32 u = 0; u < NU; ++u)
		{
			const int32 a = v * (NU + 1) + u, b = a + 1, c = a + NU + 1, d = c + 1;
			T.Append({ a, c, b, b, c, d });
		}
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	M->SetMobility(EComponentMobility::Movable);
	M->SetupAttachment(RootComponent);
	M->bUseComplexAsSimpleCollision = true;
	M->RegisterComponent();
	// Flat-shaded: every triangle gets its own normal (from the material's screen derivatives), the pixel tiles do the rest.
	M->CreateMeshSection_LinearColor(0, V, T, N, UV, Col, Tan, true);
	int32 L = 0; for (int32 i = 0; i < Layers.Num(); ++i) if (&Layers[i] == &LayerAt(C.C.Z)) L = i;
	M->SetMaterial(0, SoilMat(L, false));
	M->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	M->SetCollisionObjectType(ECC_WorldStatic);
	M->SetCollisionResponseToAllChannels(ECR_Block);
	Keep.Add(M);
	// Its structure, for X-ray glass: lines, and a point on every second corner.
	UProceduralMeshComponent* X = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	X->SetMobility(EComponentMobility::Movable);
	X->SetupAttachment(RootComponent);
	X->RegisterComponent();
	X->CreateMeshSection_LinearColor(0, V, T, N, UV, Col, Tan, false);
	X->SetMaterial(0, XMat(true, FLinearColor(0.03f, 0.32f, 0.22f), 3200.f, 0.22f));
	X->SetCastShadow(false);
	Keep.Add(X);
	TArray<FTransform> Pts;
	for (int32 i = 0; i < V.Num(); ++i) if (i % 2 == 0) Pts.Add(FTransform(FQuat::Identity, V[i], FVector(0.08f)));
	PtCav->AddInstances(Pts, false, true);
	// A flat invisible floor: feet never fall through the rough mesh.
	UStaticMeshComponent* F = Put(TEXT("Cylinder"), nullptr, FVector(C.C.X, C.C.Y, C.Floor - 30.f), FVector(C.R.X / 50.f, C.R.Y / 50.f, 0.5f));
	F->SetVisibility(false);
	F->SetCollisionObjectType(ECC_WorldStatic);
	Light(FVector(C.C.X, C.C.Y, FMath::Lerp(C.Floor, C.C.Z + C.R.Z, 0.7f)), C.Light, 160.f, C.R.GetMax() * 1.6f);
}

void AOWHomeWorld::BeginPlay()
{
	Super::BeginPlay();
	LoadData();
	FRandomStream R(23);
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) SkyLights.Add({ It->GetLightComponent(), It->GetLightComponent()->Intensity });
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) SkyLights.Add({ nullptr, 0.f });

	WireThing = XMat(true, FLinearColor(0.25f, 0.4f, 0.45f), 2600.f, 0.5f);
	PtRock = XPoints(FLinearColor(0.35f, 0.33f, 0.3f), 2400.f);
	PtOre = XPoints(FLinearColor(0.9f, 0.65f, 0.12f), 3200.f);
	PtCav = XPoints(FLinearColor(0.05f, 0.6f, 0.4f), 3600.f);
	PtBeast = XPoints(FLinearColor(1.2f, 0.12f, 0.06f), 5000.f);
	auto Cav = [&](const TCHAR* N, FVector C, FVector Rad, FLinearColor L) { FCavern K; K.Name = N; K.C = C; K.R = Rad; K.Floor = C.Z - Rad.Z * 0.5f; K.Light = L; Caverns.Add(K); };
	Cav(TEXT("Haven"), FVector(0, 0, -3500), FVector(2300, 2000, 1200), FLinearColor(1.f, 0.78f, 0.5f));
	Cav(TEXT("Old metro platform"), FVector(5600, 1800, -2600), FVector(2600, 1200, 800), FLinearColor(0.6f, 0.75f, 0.8f));
	Cav(TEXT("Crystal hollow"), FVector(-5200, 4200, -7200), FVector(1700, 1700, 1300), FLinearColor(0.35f, 0.7f, 1.f));
	Cav(TEXT("The shelter"), FVector(2600, -5800, -4600), FVector(1400, 1100, 700), FLinearColor(1.f, 0.6f, 0.35f));
	Cav(TEXT("The long bones"), FVector(-4600, -5200, -9600), FVector(3000, 1800, 1500), FLinearColor(0.6f, 0.9f, 0.55f));
	Cav(TEXT("The circle"), FVector(4200, 5200, -13200), FVector(2400, 2400, 1900), FLinearColor(0.75f, 0.6f, 1.f));
	for (int32 i = 0; i < Caverns.Num(); ++i) BuildCavern(Caverns[i], i);

	// Surface: ground that is never drawn inside the home, ruins and dead trees.
	UStaticMeshComponent* G = Put(TEXT("Plane"), SoilMat(0, false), FVector(0, 0, 0), FVector(Half * 2.f / 100.f, Half * 2.f / 100.f, 1.f));
	G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UStaticMeshComponent* GC = Put(TEXT("Cube"), nullptr, FVector(0, 0, -50), FVector(Half * 2.f / 100.f, Half * 2.f / 100.f, 1.f));
	GC->SetVisibility(false);
	GC->ComponentTags.Add(TEXT("Never"));
	GC->SetCollisionObjectType(ECC_WorldStatic);
	UMaterialInterface* Conc = UVMat(TEXT("concrete"), FLinearColor(0.75f, 0.74f, 0.7f), 4.f);
	UMaterialInterface* Brick = UVMat(TEXT("brick"), FLinearColor(0.85f, 0.75f, 0.7f), 3.f);
	UMaterialInterface* Steel = UVMat(TEXT("steel"), FLinearColor(0.55f, 0.5f, 0.48f), 2.f);
	for (int32 i = 0; i < 26; ++i)
	{
		const FVector P(R.FRandRange(-9000, 9000), R.FRandRange(-9000, 9000), 0);
		if (P.Size2D() < 3200.f) continue;
		const float Yaw = R.RandHelper(4) * 90.f + R.FRandRange(-6, 6), W = R.FRandRange(600, 1200), D = R.FRandRange(500, 900);
		const FRotator Ro(0, Yaw, 0);
		for (int32 s = 0; s < 4; ++s)
			for (float t = -0.5f; t < 0.5f; t += 0.25f)
			{
				const float Len = s % 2 ? D : W, H = R.FRandRange(60.f, 420.f);
				const FVector Off = s % 2 ? FVector((s == 1 ? 1 : -1) * W * 0.5f, (t + 0.125f) * D, 0) : FVector((t + 0.125f) * W, (s == 0 ? 1 : -1) * D * 0.5f, 0);
				if (R.FRand() < 0.2f) continue;
				Put(TEXT("Cube"), i % 2 ? Conc : Brick, P + Ro.RotateVector(Off) + FVector(0, 0, H * 0.5f), (s % 2 ? FVector(0.3f, Len / 400.f, H / 100.f) : FVector(Len / 400.f, 0.3f, H / 100.f)), Ro);
			}
		if (i % 4 == 0) Put(TEXT("Cube"), Steel, P + FVector(0, 0, 500), FVector(0.4f, 0.4f, 10.f), FRotator(R.FRandRange(-12, 12), 0, 0));
		Prop(i % 3 ? TEXT("prop_crate") : TEXT("car_offroad_0"), P + FVector(R.FRandRange(-150, 150), R.FRandRange(-150, 150), 0), R.FRandRange(0, 360));
	}
	for (int32 i = 0; i < 260; ++i)
	{
		const TCHAR* N[] = { TEXT("prop_tree"), TEXT("prop_weeds"), TEXT("prop_shrub_b"), TEXT("prop_grass_a") };
		Prop(N[i % 4], FVector(R.FRandRange(-Half, Half), R.FRandRange(-Half, Half), 0) * 0.8f, R.FRandRange(0, 360));
	}
	for (const FVector& B : { FVector(Half, 0, 200), FVector(-Half, 0, 200), FVector(0, Half, 200), FVector(0, -Half, 200) })
		Put(TEXT("Cube"), Conc, B, B.X == 0 ? FVector(Half / 50.f, 3.f, 10.f) : FVector(3.f, Half / 50.f, 10.f));

	// What is in the caverns.
	auto In = [&](int32 k, float X, float Y, float Z = 0.f) { return FVector(Caverns[k].C.X + X, Caverns[k].C.Y + Y, Caverns[k].Floor + Z); };
	for (int32 k = 0; k < 5; ++k) { Prop(TEXT("prop_lamp_0"), In(0, -1300 + k * 650, 1000), 0); Light(In(0, -1300 + k * 650, 950, 300), FLinearColor(1.f, 0.7f, 0.4f), 12.f, 900.f); }
	Prop(TEXT("prop_table_0"), In(0, 300, 1100), 0); Prop(TEXT("prop_chair_0"), In(0, 420, 1100), 90); Prop(TEXT("prop_crate"), In(0, -300, 1150), 10); Prop(TEXT("prop_crate"), In(0, -190, 1180), 40);
	Prop(TEXT("prop_bedsingle_0"), In(0, 900, 1050), 0); Prop(TEXT("prop_barrel"), In(0, -600, 1100), 0); Prop(TEXT("prop_shelf_0"), In(0, 650, 1250), 0);
	UMaterialInterface* Rust = UVMat(TEXT("metal"), FLinearColor(0.75f, 0.42f, 0.28f), 4.f);
	UMaterialInterface* Glass = UVMat(TEXT("plastic"), FLinearColor(0.2f, 0.3f, 0.33f), 1.f);
	Put(TEXT("Cube"), Conc, In(1, 300, 840, 40), FVector(22.f, 4.f, 0.8f));
	for (int32 c = 0; c < 2; ++c)
	{
		Put(TEXT("Cube"), Rust, In(1, -500 + c * 1450, -680, 170), FVector(15.f, 2.8f, 2.8f), FRotator(0, c * 4.f, 0));
		for (int32 k = 0; k < 6; ++k) Put(TEXT("Cube"), Glass, In(1, -1100 + c * 1450 + k * 240, -530 + c * 5, 210), FVector(1.3f, 0.2f, 0.9f), FRotator(0, c * 4.f, 0), false);
	}
	for (int32 k = 0; k < 7; ++k) Prop(k % 2 ? TEXT("prop_box") : TEXT("prop_crate"), In(1, -600 + k * 280, 800 + (k % 3) * 50, 80), k * 31.f);
	UMaterialInterface* Cry = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_RigFlat_v1.M_RigFlat_v1"));
	auto FlatM = [&](FLinearColor C) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Cry, this); M->SetVectorParameterValue(TEXT("Color"), C); Keep.Add(M); return M; };
	UMaterialInterface* Blue = FlatM(FLinearColor(0.12f, 0.42f, 0.75f));
	for (int32 k = 0; k < 34; ++k)
	{
		const float A = R.FRandRange(0, 2 * PI), Q = R.FRandRange(500, 1250);
		const float H = R.FRandRange(0.8f, 4.5f);
		Put(TEXT("Cone"), Blue, In(2, FMath::Cos(A) * Q, FMath::Sin(A) * Q, H * 40.f), FVector(H * 0.25f, H * 0.25f, H), FRotator(R.FRandRange(-25, 25), R.FRandRange(0, 360), 0));
	}
	for (int32 k = 0; k < 3; ++k) Prop(TEXT("prop_bedsingle_0"), In(3, -300 + k * 260, 500), 0);
	Prop(TEXT("prop_table_0"), In(3, 0, 0), 0); Prop(TEXT("prop_chair_0"), In(3, 120, 0), 90); Prop(TEXT("prop_bookshelf_0"), In(3, 500, 300), 0); Prop(TEXT("prop_tv_0"), In(3, 0, 0, 78), 0); Prop(TEXT("prop_fridge_0"), In(3, -500, 300), 0);
	UMaterialInterface* Bone = UVMat(TEXT("plaster"), FLinearColor(0.95f, 0.9f, 0.76f), 2.f);
	for (int32 k = 0; k < 10; ++k)
		for (const float s : { -1.f, 1.f })
		{
			const float X = -1500 + k * 320.f, S = 1.f - FMath::Abs(k - 4.5f) / 8.f;
			Put(TEXT("Cylinder"), Bone, In(4, X, s * 560 * S, 330 * S), FVector(0.6f, 0.6f, 7.5f * S), FRotator(0, 0, s * 24.f));
			Put(TEXT("Cylinder"), Bone, In(4, X, s * 260 * S, 700 * S), FVector(0.5f, 0.5f, 5.f * S), FRotator(0, 0, s * 68.f));
		}
	for (int32 k = 0; k < 18; ++k) Put(TEXT("Sphere"), Bone, In(4, -1700 + k * 200.f, 0, 780 - FMath::Square(k - 8) * 6.f), FVector(1.6f, 1.1f, 1.1f));
	Put(TEXT("Sphere"), FlatM(FLinearColor(0.f, 0.f, 0.f)), In(5, 0, 0, 800), FVector(13.f));
	Put(TEXT("Cylinder"), FlatM(FLinearColor(0.5f, 0.35f, 0.9f)), In(5, 0, 0, 4), FVector(18.f, 18.f, 0.04f), FRotator::ZeroRotator, false);

	// Boulders and ore in the soil.
	auto Pool = [&](const TCHAR* Sh, UMaterialInterface* M) { UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient); P->SetStaticMesh(Shape3(Sh)); P->SetMaterial(0, M); P->SetMobility(EComponentMobility::Movable); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->NumCustomDataFloats = 1; P->SetupAttachment(RootComponent); P->RegisterComponent(); Keep.Add(P); return P; };
	RockPool = Pool(TEXT("Sphere"), LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_PxR_rock.MI_PxR_rock")));
	auto Clear = [&](const FVector& P, float Rad) { for (const FCavern& C : Caverns) if (((P - C.C) / (C.R + FVector(Rad))).SizeSquared() < 1.1f) return false; return true; };
	for (int32 Try = 0; Try < 6000 && Rocks.Num() < 900; ++Try)
	{
		FHomeRock K;
		K.P = FVector(R.FRandRange(-0.6f, 0.6f) * Half, R.FRandRange(-0.6f, 0.6f) * Half, R.FRandRange(Deep, -700.f));
		K.R = FMath::Lerp(60.f, 320.f, FMath::Pow(R.FRand(), 2.f));
		if (!Clear(K.P, K.R + 300.f)) continue;
		K.Energy = 4.0 / 3.0 * PI * FMath::Pow(K.R / 100.0, 3.0) * Machine.BoulderEnergy;
		K.Inst = RockPool->AddInstance(FTransform(FRotator(R.FRandRange(0, 360), R.FRandRange(0, 360), 0), K.P, FVector(K.R / 50.f)), true);
		RockPool->SetCustomDataValue(K.Inst, 0, 1.f);
		Rocks.Add(K);
		TArray<FTransform> Pts;
		for (int32 p = 0; p < RockPts; ++p) { const float Zz = 1.f - 2.f * (p + 0.5f) / RockPts, Aa = p * 2.399963f, Qq = FMath::Sqrt(1.f - Zz * Zz); Pts.Add(FTransform(FQuat::Identity, K.P + FVector(Qq * FMath::Cos(Aa), Qq * FMath::Sin(Aa), Zz) * K.R, FVector(0.06f))); }
		PtRock->AddInstances(Pts, false, true);
	}
	const FLinearColor OC[] = { FLinearColor(0.5f, 0.28f, 0.14f), FLinearColor(0.6f, 0.4f, 0.1f), FLinearColor(0.15f, 0.7f, 0.15f), FLinearColor(0.15f, 0.45f, 0.8f) };
	for (int32 k = 0; k < 4; ++k) OrePools.Add(Pool(TEXT("Cube"), FlatM(OC[k])));
	for (int32 i = 0; i < 900; ++i)
	{
		FHomeOre O;
		O.P = FVector(R.FRandRange(-0.6f, 0.6f) * Half, R.FRandRange(-0.6f, 0.6f) * Half, R.FRandRange(Deep, -400.f));
		if (!Clear(O.P, 150.f)) continue;
		O.Kind = O.P.Z > -1500 ? 0 : O.P.Z > -5500 ? 1 : O.P.Z > -10000 ? 2 : 3;
		O.Inst = OrePools[O.Kind]->AddInstance(FTransform(FRotator(R.FRandRange(0, 90), R.FRandRange(0, 90), 20), O.P, FVector(R.FRandRange(0.4f, 0.9f))), true);
		Ores.Add(O);
		TArray<FTransform> Pts;
		for (const FVector& Q : { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector(0, 0, -1) }) Pts.Add(FTransform(FQuat::Identity, O.P + Q * 45.f, FVector(0.09f)));
		PtOre->AddInstances(Pts, false, true);
	}
	for (int32 i = 0; i < 9; ++i)
	{
		FHomeBeast B; B.First = i * BeastSegs * BeastPts; B.Phase = R.FRand() * 20.f;
		do { B.Home = FVector(R.FRandRange(-9000, 9000), R.FRandRange(-9000, 9000), R.FRandRange(-13000, -2200)); } while (!Clear(B.Home, 900.f) || B.Home.Size2D() < 3500.f);
		B.P = B.Home; B.V = FVector(100, 0, 0);
		Beasts.Add(B);
		TArray<FTransform> Pts; Pts.Init(FTransform(FQuat::Identity, B.P, FVector(0.07f)), BeastSegs * BeastPts);
		PtBeast->AddInstances(Pts, false, true);
	}
	// Enough in Haven for the first pane of X-ray glass, if you look around; much more in the deep.
	const FLinearColor CryC(0.15f, 0.55f, 1.f), ScrC(1.f, 0.6f, 0.3f);
	Pick(TEXT("Crystal"), In(0, -1450, -300), CryC); Pick(TEXT("Crystal"), In(0, 1350, -700), CryC); Pick(TEXT("Crystal"), In(0, 300, -1250), CryC);
	Pick(TEXT("Scrap"), In(0, -300, 1000), ScrC); Pick(TEXT("Scrap"), In(0, 700, 1050), ScrC); Pick(TEXT("Scrap"), In(0, -900, -800), ScrC);
	for (int32 k = 0; k < 8; ++k) Pick(k % 2 ? TEXT("Scrap") : TEXT("Crystal"), In(1, -700 + k * 190, 1000 - (k % 3) * 70, 80), k % 2 ? ScrC : CryC);
	for (int32 k = 0; k < 8; ++k) Pick(TEXT("Crystal"), In(2, FMath::Cos(k * 0.8f) * 420.f, FMath::Sin(k * 0.8f) * 420.f), CryC);
	// The soil pressed against the hull; the home moves it along. World-projected, so it streams past the windows.
	Shell = Put(TEXT("Cube"), SoilMat(1, true), FVector(0, 0, -100000), FVector(1.f), FRotator::ZeroRotator, false);
	Shell->SetCastShadow(false);
	UMaterialInstanceDynamic* LM = SoilMat(1, true);
	LM->SetScalarParameterValue(TEXT("ShellOn"), 2.f);
	Level = Put(TEXT("Plane"), LM, FVector(0, 0, -100000), FVector(120.f, 120.f, 1.f), FRotator::ZeroRotator, false);
	Level->SetCastShadow(false);
}

void AOWHomeWorld::HideRock(int32 i) { for (int32 p = 0; p < RockPts; ++p) PtRock->UpdateInstanceTransform(i * RockPts + p, GoneT, true, p == RockPts - 1, true); Rocks[i].bGone = true; RockPool->UpdateInstanceTransform(Rocks[i].Inst, GoneT, true, true, true); }
void AOWHomeWorld::HideOre(int32 i) { for (int32 p = 0; p < 6; ++p) PtOre->UpdateInstanceTransform(i * 6 + p, GoneT, true, p == 5, true); Ores[i].bGone = true; OrePools[Ores[i].Kind]->UpdateInstanceTransform(Ores[i].Inst, GoneT, true, true, true); }

void AOWHomeWorld::UpdateView(const FTransform& Home, const FVector& Center, const FVector& Ext, bool bUnder)
{
	const FVector C = Home.TransformPosition(Center), X = Home.GetUnitAxis(EAxis::X), Y = Home.GetUnitAxis(EAxis::Y), Z = Home.GetUnitAxis(EAxis::Z);
	auto V = [](const FVector& Q) { return FLinearColor(Q.X, Q.Y, Q.Z); };
	for (UMaterialInstanceDynamic* M : Cut)
	{
		M->SetVectorParameterValue(TEXT("HomeC"), V(C));
		M->SetVectorParameterValue(TEXT("HomeX"), V(X));
		M->SetVectorParameterValue(TEXT("HomeY"), V(Y));
		M->SetVectorParameterValue(TEXT("HomeZ"), V(Z));
		M->SetVectorParameterValue(TEXT("HomeE"), V(Ext));
	}
	// Room in front for the cutter to turn in, less along the sides.
	constexpr float Fr = 300.f, Sd = 75.f;
	Shell->SetWorldLocationAndRotation(C + X * (Fr - Sd) * 0.5f, Home.GetRotation());
	Shell->SetWorldScale3D((Ext + FVector((Fr + Sd) * 0.5f, Sd, Sd)) / 50.f);
	// The earth is cut level a little above the vehicle's floor, as roofs and walls are cut for a house.
	PlaneZ = C.Z - Ext.Z + 45.f;
	Level->SetWorldLocation(FVector(C.X, C.Y, FMath::Min(PlaneZ, -3.f)));
	Level->SetVisibility(bUnder);
	for (UMaterialInstanceDynamic* M : Cut) { M->SetScalarParameterValue(TEXT("PlaneZ"), PlaneZ); M->SetScalarParameterValue(TEXT("Under"), bUnder ? 1.f : 0.f); }
	if (bAboveShown == bUnder) { bAboveShown = !bUnder; for (USceneComponent* A : Above) if (A) A->SetVisibility(bAboveShown && A->ComponentHasTag(TEXT("Never")) == false, true); }
	// Boulders and ore show where the cut runs through them; whatever is higher has been lifted off with the earth.
	for (FHomeRock& K : Rocks)
	{
		if (K.bGone || FVector::DistSquared2D(K.P, C) > FMath::Square(5000.f)) continue;
		const float On = !bUnder || K.P.Z < PlaneZ + K.R * 0.25f ? 1.f : 0.f;
		if (On != K.bOn) { K.bOn = On; RockPool->UpdateInstanceTransform(K.Inst, FTransform(FRotator::ZeroRotator, K.P, FVector(On > 0.f ? K.R / 50.f : 0.0001f)), true, true, true); }
	}
	for (FHomeOre& O : Ores)
	{
		if (O.bGone || FVector::DistSquared2D(O.P, C) > FMath::Square(5000.f)) continue;
		const float On = !bUnder || O.P.Z < PlaneZ + 45.f ? 1.f : 0.f;
		if (On != O.bOn) { O.bOn = On; OrePools[O.Kind]->UpdateInstanceTransform(O.Inst, FTransform(FRotator(20, 30, 20), O.P, FVector(On > 0.f ? 0.65f : 0.0001f)), true, true, true); }
	}
	for (UMaterialInstanceDynamic* M : XMats)
	{
		M->SetVectorParameterValue(TEXT("HomeX"), V(X)); M->SetVectorParameterValue(TEXT("HomeY"), V(Y));
		const TCHAR* N[] = { TEXT("G0"), TEXT("G1"), TEXT("G2"), TEXT("G3") };
		for (int32 k = 0; k < 4; ++k) M->SetScalarParameterValue(N[k], PaneOn[k] && bUnder ? 1.f : 0.f);
	}
	Sweep = FMath::Fmod(Sweep + GetWorld()->GetDeltaSeconds() * 3200.f, 9000.f);
	for (UMaterialInstanceDynamic* M : XMats) { M->SetVectorParameterValue(TEXT("HomeC"), V(C)); M->SetScalarParameterValue(TEXT("Sweep"), Sweep); }
	// The nearest cavern opens the shell; what the soil looks like follows the layer.
	int32 Best = 0; float BD = 1e12f;
	for (int32 i = 0; i < Caverns.Num(); ++i) { const float D = FVector::Dist(Caverns[i].C, C) - Caverns[i].R.GetMax(); if (D < BD) { BD = D; Best = i; } }
	int32 L = 0; for (int32 i = 0; i < Layers.Num(); ++i) if (&Layers[i] == &LayerAt(C.Z)) L = FMath::Min(i, 3);
	for (UMaterialInstanceDynamic* M : ShellMats)
	{
		M->SetScalarParameterValue(TEXT("Spin"), DrillSpin);
		M->SetVectorParameterValue(TEXT("CavC"), V(Caverns[Best].C));
		M->SetVectorParameterValue(TEXT("CavR"), FLinearColor(Caverns[Best].R.X, Caverns[Best].R.Y, Caverns[Best].R.Z, 0.f));
		M->SetScalarParameterValue(TEXT("CavFloor"), Caverns[Best].Floor);
		if (UTexture2D* T = Tile3(LayerTile[L])) M->SetTextureParameterValue(TEXT("Tex"), T);
		M->SetVectorParameterValue(TEXT("Tint"), LayerTint[L]);
	}
	Day = FMath::FInterpTo(Day, bUnder ? 0.f : 1.f, GetWorld()->GetDeltaSeconds(), 3.f);
	for (auto& S : SkyLights) if (S.Key.IsValid()) S.Key->SetIntensity(S.Value * Day);
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) It->GetLightComponent()->SetIntensity(FMath::Lerp(0.5f, 5.f, Day));
}

void AOWHomeWorld::Sonar(const FVector& From, float Range, int32 Rays, TArray<FEcho>& Out) const
{
	Out.Reset();
	TArray<int32> Near;
	for (int32 i = 0; i < Rocks.Num(); ++i) if (!Rocks[i].bGone && FVector::Dist(Rocks[i].P, From) < Range) Near.Add(i);
	const bool bStart = Solid(From);
	for (int32 r = 0; r < Rays; ++r)
	{
		const float Z = 1.f - 2.f * (r + 0.5f) / Rays, A = r * 2.399963f, Q = FMath::Sqrt(1.f - Z * Z);
		const FVector D(Q * FMath::Cos(A), Q * FMath::Sin(A), Z);
		bool bSolid = bStart;
		for (float t = 300.f; t < Range; t += 60.f)
		{
			const FVector P = From + D * t;
			bool bRock = false;
			for (const int32 i : Near) if (FVector::DistSquared(Rocks[i].P, P) < FMath::Square(Rocks[i].R)) { bRock = true; break; }
			if (bRock) { Out.Add({ P, 1 }); break; }
			const bool b = Solid(P);
			if (b == bSolid) continue;
			bSolid = b;
			if (P.Z > -60.f) { Out.Add({ P, 2 }); break; }
			Out.Add({ P, 0 });
			if (!b) break;   // sound that enters a hollow does not come back out
		}
	}
}

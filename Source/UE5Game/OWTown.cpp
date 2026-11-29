#include "OWTown.h"
#include "TDTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// Real-world measurements (cm).
	constexpr float WallH = 280.f;
	constexpr float WallT = 16.f;
	constexpr float FloorZ = 16.f;     // houses sit on a low foundation
	constexpr float DoorW = 95.f;
	constexpr float WindowW = 115.f;
	constexpr float SillZ = 90.f;
	constexpr float LintelZ = 215.f;
	constexpr float Furn = 0.215f;     // Kenney furniture kit: 1000-unit walls -> 2.15 m panels
	constexpr float CarScale = 1.75f;
	constexpr float RealFront = 180.f; // Poly Haven glTF fronts face -Y; turn them to the Put() convention  // Kenney car kit sedans are 255 long -> ~4.5 m

	// Surface types: index into MI_Real_<Name> (Poly Haven photo textures on M_OW_Real). Order matches real_materials.py.
	constexpr float SPaint = 0.f, SSiding = 1.f, SBrick = 2.f, SWood = 3.f, STile = 4.f, SCarpet = 5.f, SShingle = 6.f, SConcrete = 7.f,
		SFlat = 8.f, SPlanks = 9.f, SBathTile = 10.f, SClayRoof = 11.f, SBlock = 12.f, SPlaster = 13.f;
	const TCHAR* SurfaceNames[] = { TEXT("Paint"), TEXT("Siding"), TEXT("Brick"), TEXT("Wood"), TEXT("Tile"), TEXT("Carpet"), TEXT("Shingle"), TEXT("Concrete"),
		TEXT("Flat"), TEXT("Planks"), TEXT("BathTile"), TEXT("ClayRoof"), TEXT("Block"), TEXT("Plaster") };
	constexpr float PatPlain = SFlat, PatSiding = SSiding, PatWood = SWood, PatTile = STile, PatBrick = SBrick, PatShingle = SShingle;

	UMaterialInterface* LoadMat(const TCHAR* Path) { return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
	FLinearColor Jitter(const FLinearColor& C, FRandomStream& R, float Amt = 0.06f) { return C * R.FRandRange(1.f - Amt, 1.f + Amt); }
}

AOWTown::AOWTown()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);
}

void AOWTown::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AOWTown::BeginPlay()
{
	Super::BeginPlay();
	if (!MaskA || Pools.Num() == 0) Rebuild();
}

int32 AOWTown::FindBuildingAt(FVector World) const
{
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		const FOWBuilding& B = Buildings[i];
		if (World.X >= B.Min.X && World.X <= B.Max.X && World.Y >= B.Min.Y && World.Y <= B.Max.Y) return i;
	}
	return INDEX_NONE;
}

// ---- Instancing -----------------------------------------------------------------------------

UInstancedStaticMeshComponent* AOWTown::Pool(UStaticMesh* Mesh, int32 Kind)
{
	if (UInstancedStaticMeshComponent** Found = PoolByMesh.Find(TPair<UStaticMesh*, int32>(Mesh, Kind))) return *Found;
	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
	ISM->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	ISM->SetStaticMesh(Mesh);
	ISM->SetGenerateOverlapEvents(false);
	ISM->SetupAttachment(Root);
	if (Kind >= 1 && Kind % 16 == 2)
	{
		ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ISM->SetCollisionResponseToAllChannels(ECR_Block);
		ISM->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore); // clicks pass through walls
	}
	else
	{
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (Kind >= 1)
	{
		ISM->SetNumCustomDataFloats(4);
		const int32 Surf = FMath::Clamp(Kind / 16, 0, int32(UE_ARRAY_COUNT(SurfaceNames)) - 1);
		UMaterialInterface* M = LoadMat(*FString::Printf(TEXT("/Game/TD/Art/Real/MI_Real_%s.MI_Real_%s"), SurfaceNames[Surf], SurfaceNames[Surf]));
		if (!M) M = LoadMat(TEXT("/Game/World/Materials/M_OW_Cutaway.M_OW_Cutaway"));
		ISM->SetMaterial(0, M ? M : TD::InstancedMaterial());
	}
	ISM->RegisterComponent();
	AddInstanceComponent(ISM);
	Pools.Add(ISM);
	PoolByMesh.Add(TPair<UStaticMesh*, int32>(Mesh, Kind), ISM);
	return ISM;
}

void AOWTown::Box(const FVector& Center, const FRotator& Rot, const FVector& SizeCm, const FLinearColor& C, float Pattern, bool bCollide)
{
	UInstancedStaticMeshComponent* ISM = Pool(TD::Cube(), (bCollide ? 2 : 1) + 16 * FMath::RoundToInt(Pattern));
	const int32 Idx = ISM->AddInstance(FTransform(Rot, Center, SizeCm / 100.f) * GetActorTransform().Inverse(), false);
	const float Data[4] = { C.R, C.G, C.B, Pattern };
	ISM->SetCustomData(Idx, MakeArrayView(Data, 4), false);
}

void AOWTown::BoxIn(const FTransform& Frame, const FVector& LocalCenter, const FVector& SizeCm, const FLinearColor& C, float Pattern, bool bCollide, float LocalYaw)
{
	Box(Frame.TransformPosition(LocalCenter), (FRotator(0, LocalYaw, 0).Quaternion() * Frame.GetRotation()).Rotator() + FRotator::ZeroRotator, SizeCm, C, Pattern, bCollide);
}

void AOWTown::Art(UStaticMesh* Mesh, const FVector& Loc, float Yaw, float Scale)
{
	if (!Mesh) return;
	Pool(Mesh, 0)->AddInstance(FTransform(FRotator(0, Yaw, 0), Loc, FVector(Scale)) * GetActorTransform().Inverse(), false);
}

void AOWTown::ArtCentered(UStaticMesh* Mesh, const FVector& Loc, float Yaw, float Scale)
{
	if (!Mesh) return;
	const FBox B = Mesh->GetBoundingBox();
	const FVector C((B.Min.X + B.Max.X) * 0.5f, (B.Min.Y + B.Max.Y) * 0.5f, B.Min.Z);
	Art(Mesh, Loc - FRotator(0, Yaw, 0).RotateVector(C * Scale), Yaw, Scale);
}

void AOWTown::ArtGroup(const TCHAR* Model, std::initializer_list<const TCHAR*> Parts, const FVector& Loc, float Yaw, float Scale)
{
	// Parts of one glTF share a model space; centre the group on Loc (feet on the ground).
	const FString Kit = FString::Printf(TEXT("Real/Models/%s/%s_1k/StaticMeshes"), Model, Model); // Interchange glTF layout
	TArray<UStaticMesh*, TInlineAllocator<8>> Meshes;
	FBox Box(ForceInit);
	for (const TCHAR* N : Parts)
	{
		if (UStaticMesh* M = TD::Art(*Kit, N)) { Meshes.Add(M); Box += M->GetBoundingBox(); }
	}
	if (!Meshes.Num()) return;
	const FVector C((Box.Min.X + Box.Max.X) * 0.5f, (Box.Min.Y + Box.Max.Y) * 0.5f, Box.Min.Z);
	const FVector L = Loc - FRotator(0, Yaw, 0).RotateVector(C * Scale);
	for (UStaticMesh* M : Meshes) Art(M, L, Yaw, Scale);
}

void AOWTown::ArtPainted(UStaticMesh* Mesh, const FTransform& T, int32 Slot, const TCHAR* MaterialPath)
{
	if (!Mesh) return;
	UMaterialInterface* Mat = LoadMat(MaterialPath);
	const int32 Key = 1000 + (Mat ? GetTypeHash(FString(MaterialPath)) % 100000 : 0);
	UInstancedStaticMeshComponent* ISM = nullptr;
	if (UInstancedStaticMeshComponent** Found = PoolByMesh.Find(TPair<UStaticMesh*, int32>(Mesh, Key))) ISM = *Found;
	else
	{
		ISM = Pool(Mesh, 0);
		PoolByMesh.Remove(TPair<UStaticMesh*, int32>(Mesh, 0)); // the plain pool must stay unpainted
		if (Mat) ISM->SetMaterial(Slot, Mat);
		PoolByMesh.Add(TPair<UStaticMesh*, int32>(Mesh, Key), ISM);
	}
	ISM->AddInstance(T * GetActorTransform().Inverse(), false);
}

void AOWTown::PlaceCar(const FVector& Loc, float Heading, FRandomStream& R)
{
	// Epic's template cars: concept sedan (most common), sports coupe, off-road SUV. Paint from MI_Paint_<n>.
	const FRotator Rot(0, Heading, 0);
	auto At = [&](float X, float Y, float Z) { return Loc + Rot.RotateVector(FVector(X, Y, Z)); };
	const int32 Paint = R.RandHelper(8);
	const float Roll = R.FRand();
	if (Roll < 0.15f) // concept car is futuristic; keep it rare
	{
		ArtPainted(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/ConceptCar/Car/SM_AutomotiveTP_Car.SM_AutomotiveTP_Car")), FTransform(Rot, At(-12, 0, 0)), 1,
			*FString::Printf(TEXT("/Game/ConceptCar/Car/Assets/MI_Paint_%d.MI_Paint_%d"), Paint, Paint));
	}
	else if (Roll < 0.8f)
	{
		ArtPainted(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar")), FTransform(Rot, At(-12, 0, 2)), 1,
			*FString::Printf(TEXT("/Game/Vehicles/SportsCar/Materials/MI_Paint_%d.MI_Paint_%d"), Paint, Paint));
		Art(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Glass.SM_SportsCar_Glass")), At(-12, 0, 2), Heading, 1.f);
		UStaticMesh* Wheel = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"));
		for (int32 Ax = 0; Ax < 2; ++Ax) for (int32 Sd = -1; Sd <= 1; Sd += 2)
			Art(Wheel, At(Ax ? 145.f : -150.f, Sd * 78.f, 37.f), Heading + (Sd > 0 ? 0.f : 180.f), 1.f);
	}
	else
	{
		Art(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/OffroadCar/SM_Offroad_Body.SM_Offroad_Body")), At(-11, 0, 0), Heading, 1.f);
		UStaticMesh* Tire = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/OffroadCar/SM_Offroad_Tire.SM_Offroad_Tire"));
		for (int32 Ax = 0; Ax < 2; ++Ax) for (int32 Sd = -1; Sd <= 1; Sd += 2)
			Art(Tire, At(Ax ? 118.f : -125.f, Sd * 82.f, 50.f), Heading, 1.f);
	}
}

void AOWTown::Plant(const FVector& Loc, float Size, int32 Kind, FRandomStream& R)
{
	struct FP { const TCHAR* Model; const TCHAR* Mesh; };
	static const FP Shrubs[] = { {TEXT("wild_rooibos_bush"), TEXT("wild_rooibos_bush_a")}, {TEXT("wild_rooibos_bush"), TEXT("wild_rooibos_bush_b")}, {TEXT("wild_rooibos_bush"), TEXT("wild_rooibos_bush_c")},
		{TEXT("shrub_02"), TEXT("shrub_02_a")}, {TEXT("shrub_02"), TEXT("shrub_02_b")}, {TEXT("shrub_02"), TEXT("shrub_02_d")}, {TEXT("fern_02"), TEXT("fern_02_b")}, {TEXT("fern_02"), TEXT("fern_02_c")} };
	static const FP Grass[] = { {TEXT("grass_medium_02"), TEXT("grass_medium_02_c")}, {TEXT("grass_medium_02"), TEXT("grass_medium_02_d")}, {TEXT("grass_medium_02"), TEXT("grass_medium_02_e")},
		{TEXT("grass_medium_01"), TEXT("grass_medium_01_large_a_LOD0")}, {TEXT("grass_medium_01"), TEXT("grass_medium_01_mid_a_LOD0")}, {TEXT("grass_medium_01"), TEXT("grass_medium_01_large_b_LOD0")} };
	static const FP Weeds[] = { {TEXT("weed_plant_02"), TEXT("weed_plant_02_a_LOD0")}, {TEXT("weed_plant_02"), TEXT("weed_plant_02_b_LOD0")}, {TEXT("nettle_plant"), TEXT("nettle_plant_tall_a_LOD0")},
		{TEXT("nettle_plant"), TEXT("nettle_plant_medium_a_LOD0")}, {TEXT("shrub_03"), TEXT("shrub_03_a")}, {TEXT("shrub_03"), TEXT("shrub_03_b")} };
	const FP* Set = Kind == 0 ? Shrubs : (Kind == 1 ? Grass : Weeds);
	const int32 N = Kind == 0 ? UE_ARRAY_COUNT(Shrubs) : (Kind == 1 ? UE_ARRAY_COUNT(Grass) : UE_ARRAY_COUNT(Weeds));
	const FP& P = Set[R.RandHelper(N)];
	UStaticMesh* M = TD::Art(*FString::Printf(TEXT("Real/Models/%s/%s_1k/StaticMeshes"), P.Model, P.Model), P.Mesh);
	if (!M) return;
	const FBox B = M->GetBoundingBox();
	ArtCentered(M, Loc, R.FRandRange(0, 360), Size / FMath::Max(5.f, FMath::Max(B.Max.X - B.Min.X, B.Max.Y - B.Min.Y)));
}

UStaticMesh* AOWTown::Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const
{
	TArray<UStaticMesh*, TInlineAllocator<16>> Found;
	for (const TCHAR* N : Names) if (UStaticMesh* M = TD::Art(Kit, N)) Found.Add(M);
	return Found.Num() ? Found[R.RandHelper(Found.Num())] : nullptr;
}

// ---- Walls ----------------------------------------------------------------------------------

void AOWTown::BuildWall(const FTransform& Frame, const FVector2D& A, const FVector2D& B, const TArray<FOpening>& Openings, const FLinearColor& C, float Pattern, bool bExterior)
{
	// A wall from A to B (house-local), split around door and window openings. Openings: T = distance from A.
	const FVector2D D = B - A;
	const float Len = D.Size();
	const FVector2D Dir = D / FMath::Max(1.f, Len);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	TArray<FOpening> Ops = Openings;
	Ops.Sort([](const FOpening& X, const FOpening& Y) { return X.T < Y.T; });
	auto Seg = [&](float T0, float T1, float Z0, float Z1, const FLinearColor& Col, float Pat)
	{
		if (T1 - T0 < 1.f || Z1 - Z0 < 1.f) return;
		const FVector2D Mid = A + Dir * ((T0 + T1) * 0.5f);
		BoxIn(Frame, FVector(Mid.X, Mid.Y, FloorZ + (Z0 + Z1) * 0.5f), FVector(T1 - T0, WallT, Z1 - Z0), Col, Pat, true, Yaw);
	};
	float Cursor = 0.f;
	for (const FOpening& O : Ops)
	{
		const float T0 = O.T - O.Width * 0.5f, T1 = O.T + O.Width * 0.5f;
		Seg(Cursor, T0, 0.f, WallH, C, Pattern);
		Seg(T0, T1, LintelZ, WallH, C, Pattern);
		if (!O.bDoor)
		{
			Seg(T0, T1, 0.f, SillZ, C, Pattern);
			// Glass and a sill.
			const FVector2D Mid = A + Dir * O.T;
			BoxIn(Frame, FVector(Mid.X, Mid.Y, FloorZ + (SillZ + LintelZ) * 0.5f), FVector(O.Width, 3.f, LintelZ - SillZ), FLinearColor(0.35f, 0.55f, 0.65f), PatPlain, true, Yaw);
			if (bExterior) BoxIn(Frame, FVector(Mid.X, Mid.Y, FloorZ + SillZ), FVector(O.Width + 16.f, WallT + 10.f, 5.f), FLinearColor(0.9f, 0.88f, 0.84f), PatPlain, false, Yaw);
		}
		else if (bExterior)
		{
			// Door frame trim.
			const FVector2D Mid = A + Dir * O.T;
			BoxIn(Frame, FVector(Mid.X, Mid.Y, FloorZ + LintelZ + 4.f), FVector(O.Width + 14.f, WallT + 6.f, 8.f), FLinearColor(0.92f, 0.9f, 0.86f), PatPlain, false, Yaw);
		}
		Cursor = T1;
	}
	Seg(Cursor, Len, 0.f, WallH, C, Pattern);
}

// ---- Houses ---------------------------------------------------------------------------------

void AOWTown::BuildHouse(const FTransform& Frame, float W, float D, FRandomStream& R)
{
	// Frame: origin at the front-left corner, +X along the street, +Y away from the street.
	// Weathered paint colours for siding/plaster; brick and roof textures carry their own colour.
	static const FLinearColor Sidings[] = { TD::Hex(0xF2EEE4), TD::Hex(0xC9D6DC), TD::Hex(0xE6D9B8), TD::Hex(0xC2CDB4), TD::Hex(0xEBDDCB), TD::Hex(0xD8BFA6), TD::Hex(0xBFC6CA) };
	const float Roll = R.FRand();
	const float ExtPat = Roll < 0.25f ? SBrick : (Roll < 0.4f ? SPlaster : SSiding);
	const FLinearColor Ext = ExtPat == SBrick ? Jitter(FLinearColor::White, R, 0.08f) : Jitter(Sidings[R.RandHelper(UE_ARRAY_COUNT(Sidings))], R, 0.03f);
	const FLinearColor Paint = Jitter(R.FRand() < 0.5f ? TD::Hex(0xF4EEE2) : TD::Hex(0xE4EBE8), R, 0.03f);
	const float RoofSurf = R.FRand() < 0.35f ? SClayRoof : SShingle;
	const FLinearColor RoofC = Jitter(FLinearColor(0.9f, 0.9f, 0.9f), R, 0.1f);

	// Foundation and porch step.
	BoxIn(Frame, FVector(W * 0.5f, D * 0.5f, FloorZ * 0.5f), FVector(W + 24.f, D + 24.f, FloorZ), FLinearColor(0.8f, 0.8f, 0.8f), SConcrete, true);
	const float DoorX = W * 0.32f;
	BoxIn(Frame, FVector(DoorX, -70.f, FloorZ * 0.5f), FVector(180.f, 140.f, FloorZ), FLinearColor(0.9f, 0.9f, 0.9f), SConcrete, true);

	// Room layout: living + kitchen at the front, bedroom / bathroom / bedroom at the back.
	const float Df = D * 0.5f;
	const float Xk = W * 0.58f, Xb1 = W * 0.38f, Xb2 = W * 0.62f;
	const FRect Living{ {0, 0}, {Xk, Df} }, Kitchen{ {Xk, 0}, {W, Df} };
	const FRect Bed1{ {0, Df}, {Xb1, D} }, Bath{ {Xb1, Df}, {Xb2, D} }, Bed2{ {Xb2, Df}, {W, D} };
	const FLinearColor WoodC = Jitter(FLinearColor::White, R), TileC = Jitter(FLinearColor::White, R, 0.03f), CarpetC = Jitter(R.FRand() < 0.5f ? TD::Hex(0xC8CCE0) : TD::Hex(0xE0D2C0), R);
	auto Floor = [&](const FRect& Rm, const FLinearColor& C, float Pat)
	{
		BoxIn(Frame, FVector(Rm.Center().X, Rm.Center().Y, FloorZ + 1.f), FVector(Rm.Size().X, Rm.Size().Y, 2.f), C, Pat);
	};
	Floor(Living, WoodC, PatWood);
	Floor(Kitchen, TileC, PatTile);
	Floor(Bed1, CarpetC, SCarpet);
	Floor(Bath, TileC, SBathTile);
	Floor(Bed2, CarpetC * 0.95f, SCarpet);

	// Exterior walls.
	BuildWall(Frame, { 0, 0 }, { W, 0 }, { {DoorX, DoorW, true}, {W * 0.12f, WindowW, false}, {W * 0.79f, WindowW, false} }, Ext, ExtPat, true);
	BuildWall(Frame, { W, 0 }, { W, D }, { {Df * 0.5f, DoorW, true}, {Df + (D - Df) * 0.5f, WindowW, false} }, Ext, ExtPat, true);
	BuildWall(Frame, { W, D }, { 0, D }, { {(W - Bed2.Center().X), WindowW, false}, {(W - Bath.Center().X), 60.f, false}, {(W - Bed1.Center().X), WindowW, false} }, Ext, ExtPat, true);
	BuildWall(Frame, { 0, D }, { 0, 0 }, { {(D - Df) * 0.5f, WindowW, false}, {D - Df * 0.5f, WindowW, false} }, Ext, ExtPat, true);
	// Interior walls with doorways.
	BuildWall(Frame, { 0, Df }, { W, Df }, { {Bed1.Center().X, 85.f, true}, {Bath.Center().X, 80.f, true}, {Bed2.Center().X, 85.f, true} }, Paint, SPaint, false);
	BuildWall(Frame, { Xk, 0 }, { Xk, Df }, { {Df * 0.55f, 150.f, true} }, Paint, SPaint, false);
	BuildWall(Frame, { Xb1, Df }, { Xb1, D }, {}, Paint, SPaint, false);
	BuildWall(Frame, { Xb2, Df }, { Xb2, D }, {}, Paint, SPaint, false);
	// Skirting band outside.
	for (int32 S = 0; S < 2; ++S)
	{
		BoxIn(Frame, FVector(W * 0.5f, S ? D : 0.f, FloorZ + 8.f), FVector(W + 6.f, WallT + 6.f, 16.f), FLinearColor(0.75f, 0.75f, 0.75f), SConcrete);
		BoxIn(Frame, FVector(S ? W : 0.f, D * 0.5f, FloorZ + 8.f), FVector(WallT + 6.f, D + 6.f, 16.f), FLinearColor(0.75f, 0.75f, 0.75f), SConcrete);
	}

	// Gable roof (ridge along X) with stepped gable ends; the cutaway hides it when the player is inside.
	const float Pitch = 30.f, Over = 45.f;
	const float Top = FloorZ + WallH;
	const float Rise = (D * 0.5f) * FMath::Tan(FMath::DegreesToRadians(Pitch));
	const float SlabW = (D * 0.5f + Over) / FMath::Cos(FMath::DegreesToRadians(Pitch));
	for (int32 S = -1; S <= 1; S += 2)
	{
		const FVector C(W * 0.5f, D * 0.5f + S * (D * 0.25f + Over * 0.5f), Top + Rise * 0.5f - Over * 0.5f * FMath::Tan(FMath::DegreesToRadians(Pitch)) + 8.f);
		const FRotator Rot(0, 0, S * Pitch);
		Box(Frame.TransformPosition(C), (Frame.GetRotation() * Rot.Quaternion()).Rotator(), FVector(W + Over * 2.f, SlabW, 14.f), S > 0 ? RoofC : RoofC * 0.85f, RoofSurf);
	}
	BoxIn(Frame, FVector(W * 0.5f, D * 0.5f, Top + Rise + 10.f), FVector(W + Over * 2.f, 30.f, 12.f), RoofC * 0.7f, RoofSurf);
	constexpr int32 Steps = 12;
	for (int32 E = 0; E < 2; ++E)
	{
		for (int32 k = 0; k < Steps; ++k)
		{
			const float Hk = Rise / Steps;
			const float Wk = D * (1.f - (k + 0.5f) / Steps);
			BoxIn(Frame, FVector(E ? W : 0.f, D * 0.5f, Top + Hk * (k + 0.5f)), FVector(WallT, Wk, Hk), Ext, ExtPat);
		}
	}
	// Chimney.
	BoxIn(Frame, FVector(W * 0.8f, D * 0.62f, Top + Rise * 0.8f), FVector(55.f, 55.f, Rise * 1.2f), FLinearColor(0.85f, 0.85f, 0.85f), SBrick);

	// Furniture.
	Furnish(Frame, Living, TEXT("Living"), R);
	Furnish(Frame, Kitchen, TEXT("Kitchen"), R);
	Furnish(Frame, Bed1, TEXT("Bedroom"), R);
	Furnish(Frame, Bath, TEXT("Bath"), R);
	Furnish(Frame, Bed2, R.FRand() < 0.5f ? TEXT("Bedroom") : TEXT("Study"), R);

	// Register footprint (world space).
	FBox2D Fp(ForceInit);
	for (const FVector2D& P : { FVector2D(0, 0), FVector2D(W, 0), FVector2D(0, D), FVector2D(W, D) }) Fp += FVector2D(Frame.TransformPosition(FVector(P.X, P.Y, 0)));
	FOWBuilding B; B.Min = Fp.Min; B.Max = Fp.Max; B.Kind = TEXT("House");
	Buildings.Add(B);
}

void AOWTown::Furnish(const FTransform& Frame, const FRect& Room, FName Type, FRandomStream& R)
{
	// Kenney furniture faces local -Y... after placement each item is turned so its front faces into the room.
	// Put(Name, local x, local y, facing yaw in house space): 0 = facing +Y (away from the street).
	auto Put = [&](const TCHAR* Name, float X, float Y, float FaceYaw, float Scale = Furn)
	{
		UStaticMesh* M = TD::Art(TEXT("Furniture"), Name);
		if (!M) return;
		const FVector P = Frame.TransformPosition(FVector(X, Y, FloorZ + 2.f));
		ArtCentered(M, P, Frame.Rotator().Yaw + FaceYaw + 180.f, Scale);
	};
	const float X0 = Room.Min.X + 30.f, X1 = Room.Max.X - 30.f, Y0 = Room.Min.Y + 30.f, Y1 = Room.Max.Y - 30.f;
	const float Cx = Room.Center().X, Cy = Room.Center().Y;
	// Poly Haven pieces: G(model, parts, x, y, facing yaw in house space).
	auto G = [&](const TCHAR* Model, std::initializer_list<const TCHAR*> Parts, float X, float Y, float FaceYaw)
	{
		ArtGroup(Model, Parts, Frame.TransformPosition(FVector(X, Y, FloorZ + 2.f)), Frame.Rotator().Yaw + FaceYaw + RealFront);
	};
	if (Type == TEXT("Living"))
	{
		G(TEXT("sofa_02"), { TEXT("sofa_02_Base"), TEXT("sofa_02_Seat") }, Cx, Y1 - 50.f, 180.f);
		Put(TEXT("tableCoffee"), Cx, Cy + 20.f, 0.f);
		Put(TEXT("rugRectangle"), Cx, Cy + 10.f, 0.f);
		Put(TEXT("cabinetTelevision"), Cx, Y0 + 40.f, 0.f);
		Put(TEXT("televisionModern"), Cx, Y0 + 40.f, 0.f);
		G(TEXT("modern_arm_chair_01"), { TEXT("modern_arm_chair_01_1k") }, X0 + 55.f, Cy, 90.f);
		Put(TEXT("lampRoundFloor"), X0 + 20.f, Y1 - 20.f, 0.f);
		G(TEXT("potted_plant_01"), { TEXT("potted_plant_01_pot"), TEXT("potted_plant_01_pebbles"), TEXT("potted_plant_01_stem"), TEXT("potted_plant_01_leaves") }, X1 - 30.f, Y1 - 30.f, 0.f);
		if (R.FRand() < 0.6f) G(TEXT("wooden_bookshelf_worn"), { TEXT("wooden_bookshelf_worn_1k") }, X0 + 32.f, Y0 + 80.f, 90.f);
	}
	else if (Type == TEXT("Kitchen"))
	{
		// Counter run along the side wall.
		const TCHAR* Run[] = { TEXT("kitchenFridge"), TEXT("kitchenCabinet"), TEXT("kitchenSink"), TEXT("kitchenCabinetDrawer"), TEXT("kitchenStove"), TEXT("kitchenCabinet") };
		float Y = Y0 + 50.f;
		for (const TCHAR* N : Run)
		{
			if (Y > Y1 - 40.f) break;
			Put(N, X1 - 45.f, Y, -90.f);
			Y += 97.f;
		}
		G(TEXT("dining_table"), { TEXT("dining_table") }, Cx - 40.f, Cy + 20.f, 90.f);
		G(TEXT("painted_wooden_chair_01"), { TEXT("painted_wooden_chair_01_1k") }, Cx - 40.f, Cy - 85.f, 0.f);
		G(TEXT("painted_wooden_chair_01"), { TEXT("painted_wooden_chair_01_1k") }, Cx - 40.f, Cy + 125.f, 180.f);
		G(TEXT("metal_trash_can"), { TEXT("metal_trash_can"), TEXT("metal_trash_can_handle_left"), TEXT("metal_trash_can_handle_right") }, X0 + 30.f, Y0 + 30.f, 0.f);
	}
	else if (Type == TEXT("Bedroom"))
	{
		G(TEXT("old_bed_frame"), { TEXT("old_bed_frame_1k") }, Cx, Y1 - 105.f, 180.f);
		Put(TEXT("cabinetBedDrawerTable"), Cx - 140.f, Y1 - 25.f, 180.f);
		Put(TEXT("cabinetBedDrawerTable"), Cx + 140.f, Y1 - 25.f, 180.f);
		G(TEXT("drawer_cabinet"), { TEXT("drawer_cabinet"), TEXT("drawer_cabinet_drawer_01"), TEXT("drawer_cabinet_drawer_02"), TEXT("drawer_cabinet_drawer_03"), TEXT("drawer_cabinet_drawer_04") }, X0 + 30.f, Y0 + 80.f, 90.f);
		Put(TEXT("rugRounded"), Cx, Y0 + 70.f, 0.f);
		if (R.FRand() < 0.6f) G(TEXT("cardboard_box_01"), { TEXT("cardboard_box_01_1k") }, X1 - 35.f, Y0 + 35.f, R.FRandRange(0, 360));
	}
	else if (Type == TEXT("Study"))
	{
		Put(TEXT("bedSingle"), X0 + 55.f, Y1 - 110.f, 90.f);
		Put(TEXT("desk"), X1 - 40.f, Cy, -90.f);
		Put(TEXT("chairDesk"), X1 - 110.f, Cy, 90.f);
		Put(TEXT("computerScreen"), X1 - 40.f, Cy, -90.f);
		Put(TEXT("bookcaseOpenLow"), Cx, Y0 + 25.f, 0.f);
	}
	else if (Type == TEXT("Bath"))
	{
		Put(TEXT("bathtub"), Cx, Y1 - 60.f, 180.f);
		Put(TEXT("toilet"), X0 + 35.f, Y0 + 50.f, 90.f);
		Put(TEXT("bathroomSink"), X1 - 30.f, Y0 + 60.f, -90.f);
	}
}

// ---- Lots -----------------------------------------------------------------------------------

void AOWTown::BuildLot(const FRect& Lot, float StreetYaw, FRandomStream& R)
{
	// Lot frame: origin at the street-side edge centre, +Y into the lot.
	const bool bNorthFacing = StreetYaw < 0.f; // street on the lot's -Y side
	const float LW = Lot.Size().X, LD = Lot.Size().Y;
	const FVector Origin(Lot.Center().X, bNorthFacing ? Lot.Min.Y : Lot.Max.Y, 0.f);
	const FTransform F(FRotator(0, bNorthFacing ? 0.f : 180.f, 0), Origin);
	auto L2W = [&](float X, float Y, float Z = 0.f) { return F.TransformPosition(FVector(X, Y, Z)); };
	auto LocalRect = [&](float X0, float Y0, float X1, float Y1)
	{
		const FVector A = L2W(X0, Y0), B = L2W(X1, Y1);
		return FRect{ FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)), FVector2D(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y)) };
	};

	// House, set back from the sidewalk, toward one side; driveway on the other.
	const bool bDriveRight = R.FRand() < 0.6f;
	const float W = FMath::Min(LW - 520.f, R.FRandRange(980.f, 1150.f));
	const float D = R.FRandRange(860.f, 1000.f);
	const float Setback = R.FRandRange(520.f, 680.f);
	const float HouseX0 = bDriveRight ? -LW * 0.5f + 120.f : LW * 0.5f - 120.f - W;
	BuildHouse(FTransform(F.Rotator(), L2W(HouseX0, Setback)), W, D, R);

	// Driveway (concrete) with a car, front walk to the door.
	const float DrX0 = bDriveRight ? HouseX0 + W + 60.f : -LW * 0.5f + 60.f;
	const float DrX1 = bDriveRight ? LW * 0.5f - 40.f : HouseX0 - 60.f;
	const float DrLen = Setback + D * 0.7f;
	Concrete.Add(LocalRect(DrX0, -SidewalkWidth, DrX1, DrLen));
	Concrete.Add(LocalRect(HouseX0 + W * 0.32f - 60.f, 0.f, HouseX0 + W * 0.32f + 60.f, Setback - 140.f));
	if (R.FRand() < 0.3f)
	{
		ArtGroup(TEXT("covered_car"), { TEXT("covered_car"), TEXT("covered_car_wheel_01"), TEXT("covered_car_wheel_02"), TEXT("covered_car_wheel_03"), TEXT("covered_car_wheel_04") },
			L2W((DrX0 + DrX1) * 0.5f, R.FRandRange(330.f, DrLen - 320.f)), F.Rotator().Yaw + R.FRandRange(-4, 4));
	}
	else if (R.FRand() < 0.6f)
	{
		PlaceCar(L2W((DrX0 + DrX1) * 0.5f, R.FRandRange(320.f, DrLen - 300.f)), F.Rotator().Yaw + 90.f + (R.FRand() < 0.5f ? 0.f : 180.f) + R.FRandRange(-4, 4), R);
	}

	// Front yard: bushes along the facade, a tree, a mailbox at the sidewalk.
	for (float X = HouseX0 + 60.f; X < HouseX0 + W - 40.f; X += R.FRandRange(90.f, 140.f))
	{
		if (FMath::Abs(X - (HouseX0 + W * 0.32f)) < 120.f) continue;
		Plant(L2W(X, Setback - 55.f), R.FRandRange(70.f, 110.f), 0, R);
	}
	if (R.FRand() < 0.75f)
	{
		if (UStaticMesh* T = TD::Art(TEXT("Real/Models/tree_small_02/tree_small_02_1k/StaticMeshes"), TEXT("tree_small_02_1k")))
		{
			const FBox Tb = T->GetBoundingBox();
			const float TX = bDriveRight ? HouseX0 + W * 0.75f : HouseX0 + W * 0.25f;
			ArtCentered(T, L2W(TX, Setback * 0.45f), R.FRandRange(0, 360), R.FRandRange(380.f, 480.f) / FMath::Max(10.f, Tb.Max.X - Tb.Min.X));
		}
	}
	{
		const FVector MB = L2W(bDriveRight ? DrX0 - 50.f : DrX1 + 50.f, 30.f);
		Box(MB + FVector(0, 0, 50), F.Rotator(), FVector(8, 8, 100), TD::Hex(0x6B5440));
		Box(MB + FVector(0, 0, 110), F.Rotator(), FVector(22, 45, 22), R.FRand() < 0.5f ? TD::Hex(0x3C4048) : TD::Hex(0xB8B2A4));
	}

	// Grass clumps over the lawns, weeds along the lot edges.
	for (int32 i = 0; i < 70; ++i)
	{
		const float X = R.FRandRange(-LW * 0.48f, LW * 0.48f), Y = R.FRandRange(30.f, LD - 30.f);
		const bool bHouse = X > HouseX0 - 30.f && X < HouseX0 + W + 30.f && Y > Setback - 30.f && Y < Setback + D + 30.f;
		const bool bDrive = X > DrX0 - 20.f && X < DrX1 + 20.f && Y < DrLen + 20.f;
		if (bHouse || bDrive) continue;
		Plant(L2W(X, Y), R.FRandRange(25.f, 55.f), 1, R);
	}
	for (int32 i = 0; i < 18; ++i)
	{
		const float Y = R.FRandRange(Setback + D, LD - 20.f);
		Plant(L2W((R.FRand() < 0.5f ? -1.f : 1.f) * (LW * 0.5f - R.FRandRange(15.f, 45.f)), Y), R.FRandRange(20.f, 45.f), 2, R);
	}

	// Back yard: fence on three sides, a shed or garden, a trash bin by the driveway.
	const float BackY = Setback + D + 60.f;
	const FLinearColor FenceC = R.FRand() < 0.5f ? TD::Hex(0xF0EDE6) : TD::Hex(0x8A6A4A);
	auto Fence = [&](FVector2D A, FVector2D B)
	{
		const FVector WA = L2W(A.X, A.Y), WB = L2W(B.X, B.Y);
		const FVector Dir = (WB - WA).GetSafeNormal();
		const float Len = FVector::Dist(WA, WB);
		const FRotator Rot = Dir.Rotation();
		Box((WA + WB) * 0.5f + FVector(0, 0, 70), Rot, FVector(Len, 4, 8), FenceC, PatPlain, true);
		Box((WA + WB) * 0.5f + FVector(0, 0, 30), Rot, FVector(Len, 4, 8), FenceC, PatPlain, false);
		for (float T = 0.f; T <= Len; T += 14.f) Box(WA + Dir * T + FVector(0, 0, 50), Rot, FVector(5, 2, 100), FenceC * R.FRandRange(0.94f, 1.f));
	};
	Fence({ -LW * 0.5f + 10.f, BackY - 300.f }, { -LW * 0.5f + 10.f, LD - 10.f });
	Fence({ -LW * 0.5f + 10.f, LD - 10.f }, { LW * 0.5f - 10.f, LD - 10.f });
	Fence({ LW * 0.5f - 10.f, LD - 10.f }, { LW * 0.5f - 10.f, BackY - 300.f });
	if (R.FRand() < 0.55f)
	{
		// Garden shed.
		const FVector S = L2W(bDriveRight ? -LW * 0.5f + 180.f : LW * 0.5f - 180.f, LD - 180.f);
		Box(S + FVector(0, 0, 110), F.Rotator(), FVector(220, 200, 220), Jitter(FLinearColor::White, R), SPlanks, true);
		Box(S + FVector(0, 0, 232), F.Rotator(), FVector(250, 230, 20), FLinearColor(0.8f, 0.8f, 0.8f), SShingle);
	}
	else
	{
		Dirt.Add(LocalRect(-LW * 0.25f, LD - 420.f, LW * 0.15f, LD - 160.f));
		for (int32 i = 0; i < 8; ++i)
		{
			if (UStaticMesh* C = Pick(TEXT("NatureKit"), { TEXT("crop_pumpkin"), TEXT("crop_carrot"), TEXT("crops_leafsStageB"), TEXT("crops_cornStageB") }, R))
				Art(C, L2W(R.FRandRange(-LW * 0.23f, LW * 0.13f), R.FRandRange(LD - 400.f, LD - 180.f), 5.f), R.FRandRange(0, 360), 1.3f);
		}
	}
	{
		// Trash at the side of the driveway, junk in the yard.
		const FVector Bin = L2W(bDriveRight ? DrX1 - 45.f : DrX0 + 45.f, DrLen - 50.f);
		const bool bRust = R.FRand() < 0.5f;
		if (bRust) ArtGroup(TEXT("metal_trash_can"), { TEXT("metal_trash_can_rust"), TEXT("metal_trash_can_rust_handle_left"), TEXT("metal_trash_can_rust_handle_right") }, Bin, R.FRandRange(0, 360));
		else ArtGroup(TEXT("metal_trash_can"), { TEXT("metal_trash_can"), TEXT("metal_trash_can_handle_left"), TEXT("metal_trash_can_handle_right") }, Bin, R.FRandRange(0, 360));
		for (int32 k = 0; k < R.RandRange(0, 3); ++k) ArtGroup(TEXT("trashbag"), { TEXT("trashbag_1k") }, Bin + FVector(R.FRandRange(-60, 60), R.FRandRange(-90, 90), 0), R.FRandRange(0, 360));
		for (int32 k = 0; k < R.RandRange(0, 4); ++k)
		{
			const FVector J = L2W(R.FRandRange(-LW * 0.4f, LW * 0.4f), R.FRandRange(BackY, LD - 120.f));
			const float Pick2 = R.FRand();
			if (Pick2 < 0.3f) ArtGroup(TEXT("wooden_crate_01"), { TEXT("wooden_crate_01"), TEXT("wooden_crate_01_lid"), TEXT("wooden_crate_01_latch") }, J, R.FRandRange(0, 360));
			else if (Pick2 < 0.55f) ArtGroup(TEXT("barrel_03"), { TEXT("barrel_03_1k") }, J, R.FRandRange(0, 360));
			else if (Pick2 < 0.8f) ArtGroup(TEXT("plastic_crate_01"), { TEXT("plastic_crate_01_1k") }, J, R.FRandRange(0, 360));
			else ArtGroup(TEXT("cardboard_box_01"), { TEXT("cardboard_box_01_1k") }, J, R.FRandRange(0, 360));
		}
		if (R.FRand() < 0.35f) ArtGroup(TEXT("utility_box_01"), { TEXT("utility_box_01_1k") }, L2W(bDriveRight ? -LW * 0.5f + 40.f : LW * 0.5f - 40.f, 20.f), F.Rotator().Yaw);
	}
	if (R.FRand() < 0.6f)
	{
		if (UStaticMesh* T = TD::Art(TEXT("Real/Models/tree_small_02/tree_small_02_1k/StaticMeshes"), TEXT("tree_small_02_1k")))
		{
			const FBox Tb = T->GetBoundingBox();
			ArtCentered(T, L2W(R.FRandRange(-LW * 0.3f, LW * 0.3f), LD - 260.f), R.FRandRange(0, 360), R.FRandRange(420.f, 520.f) / FMath::Max(10.f, Tb.Max.X - Tb.Min.X));
		}
	}
}

// ---- Streets --------------------------------------------------------------------------------

void AOWTown::BuildStreets()
{
	FRandomStream R(Seed);
	const float Street = RoadWidth + SidewalkWidth * 2.f;
	const float PX = BlockLength + Street, PY = BlockDepth + Street;
	const float TotalX = BlocksX * PX, TotalY = BlocksY * PY;
	const FVector2D O(-TotalX * 0.5f, -TotalY * 0.5f); // street centreline grid origin
	BoundsMin = O - FVector2D(Street * 0.5f + 1500.f);
	BoundsMax = O + FVector2D(TotalX, TotalY) + FVector2D(Street * 0.5f + 1500.f);
	const FLinearColor Curb = TD::Hex(0xB8B4AA), Yellow = TD::Hex(0xD6B341), White = TD::Hex(0xEDEBE4);

	// Roads (asphalt), sidewalks (concrete), curbs, centre lines.
	for (int32 j = 0; j <= BlocksY; ++j)
	{
		const float Y = O.Y + j * PY;
		const float X0 = O.X - Street * 0.5f - 1200.f, X1 = O.X + TotalX + Street * 0.5f + 1200.f;
		Asphalt.Add({ {X0, Y - RoadWidth * 0.5f}, {X1, Y + RoadWidth * 0.5f} });
		for (int32 S = -1; S <= 1; S += 2)
		{
			Concrete.Add({ {X0, FMath::Min(Y + S * RoadWidth * 0.5f, Y + S * (RoadWidth * 0.5f + SidewalkWidth))}, {X1, FMath::Max(Y + S * RoadWidth * 0.5f, Y + S * (RoadWidth * 0.5f + SidewalkWidth))} });
			Box(FVector((X0 + X1) * 0.5f, Y + S * (RoadWidth * 0.5f + 6.f), 6.f), FRotator::ZeroRotator, FVector(X1 - X0, 14.f, 12.f), Curb, SConcrete);
		}
		for (float X = X0; X < X1; X += 600.f) Box(FVector(X, Y, 0.6f), FRotator::ZeroRotator, FVector(300.f, 12.f, 1.f), Yellow);
	}
	for (int32 i = 0; i <= BlocksX; ++i)
	{
		const float X = O.X + i * PX;
		const float Y0 = O.Y - Street * 0.5f - 1200.f, Y1 = O.Y + TotalY + Street * 0.5f + 1200.f;
		Asphalt.Add({ {X - RoadWidth * 0.5f, Y0}, {X + RoadWidth * 0.5f, Y1} });
		for (int32 S = -1; S <= 1; S += 2)
		{
			Concrete.Add({ {FMath::Min(X + S * RoadWidth * 0.5f, X + S * (RoadWidth * 0.5f + SidewalkWidth)), Y0}, {FMath::Max(X + S * RoadWidth * 0.5f, X + S * (RoadWidth * 0.5f + SidewalkWidth)), Y1} });
			Box(FVector(X + S * (RoadWidth * 0.5f + 6.f), (Y0 + Y1) * 0.5f, 6.f), FRotator::ZeroRotator, FVector(14.f, Y1 - Y0, 12.f), Curb, SConcrete);
		}
		for (float Y = Y0; Y < Y1; Y += 600.f) Box(FVector(X, Y, 0.6f), FRotator::ZeroRotator, FVector(12.f, 300.f, 1.f), Yellow);
	}

	// Intersections: clear the paint, add crosswalks, stop signs.
	for (int32 i = 0; i <= BlocksX; ++i)
	{
		for (int32 j = 0; j <= BlocksY; ++j)
		{
			const FVector2D C(O.X + i * PX, O.Y + j * PY);
			Asphalt.Add({ C - FVector2D(Street * 0.5f), C + FVector2D(Street * 0.5f) });
			for (int32 S = -1; S <= 1; S += 2)
			{
				for (float T = -RoadWidth * 0.5f + 40.f; T < RoadWidth * 0.5f - 30.f; T += 70.f)
				{
					Box(FVector(C.X + S * (Street * 0.5f + 100.f), C.Y + T, 0.8f), FRotator::ZeroRotator, FVector(160.f, 40.f, 1.f), White);
					Box(FVector(C.X + T, C.Y + S * (Street * 0.5f + 100.f), 0.8f), FRotator::ZeroRotator, FVector(40.f, 160.f, 1.f), White);
				}
				const FVector Corner(C.X + S * (RoadWidth * 0.5f + 60.f), C.Y + S * (RoadWidth * 0.5f + 60.f), 0.f);
				ArtCentered(TD::Art(TEXT("Roads"), TEXT("road-sign-stop")), Corner, S > 0 ? 180.f : 0.f, 4.5f);
			}
			// Fire hydrant.
			const FVector H(C.X - RoadWidth * 0.5f - 60.f, C.Y + RoadWidth * 0.5f + 160.f, 0.f);
			ArtGroup(TEXT("fire_hydrant"), { TEXT("fire_hydrant"), TEXT("fire_hydrant_cap_01"), TEXT("fire_hydrant_cap_02"), TEXT("fire_hydrant_cap_03"), TEXT("fire_hydrant_chain") }, H, 0.f);
		}
	}

	// Street lights and parked cars along every block face; lots behind.
	for (int32 i = 0; i < BlocksX; ++i)
	{
		for (int32 j = 0; j < BlocksY; ++j)
		{
			const FRect Block{ {O.X + i * PX + Street * 0.5f, O.Y + j * PY + Street * 0.5f}, {O.X + (i + 1) * PX - Street * 0.5f, O.Y + (j + 1) * PY - Street * 0.5f} };
			const int32 N = FMath::Max(1, FMath::FloorToInt(Block.Size().X / LotWidth));
			const float LW = Block.Size().X / N;
			for (int32 k = 0; k < N; ++k)
			{
				const float X0 = Block.Min.X + k * LW;
				BuildLot({ {X0, Block.Min.Y}, {X0 + LW, Block.Center().Y} }, -90.f, R);
				BuildLot({ {X0, Block.Center().Y}, {X0 + LW, Block.Max.Y} }, 90.f, R);
			}
			for (int32 S = 0; S < 2; ++S)
			{
				const float CurbY = S ? Block.Max.Y + SidewalkWidth : Block.Min.Y - SidewalkWidth;
				for (float X = Block.Min.X + 400.f; X < Block.Max.X - 300.f; X += 2400.f)
				{
					ArtGroup(TEXT("street_lamp_01"), { TEXT("street_lamp_01_1k") }, FVector(X, CurbY + (S ? 40.f : -40.f), 0.f), S ? 90.f : -90.f);
				}
				for (float X = Block.Min.X + 300.f; X < Block.Max.X - 500.f; X += R.FRandRange(900.f, 2400.f))
				{
					if (R.FRand() < 0.45f) continue;
					const float Lane = S ? Block.Max.Y + Street * 0.5f - RoadWidth * 0.5f + 110.f : Block.Min.Y - Street * 0.5f + RoadWidth * 0.5f - 110.f;
					PlaceCar(FVector(X, Lane, 0.f), (S ? 0.f : 180.f) + R.FRandRange(-3, 3), R);
				}
			}
		}
	}
}

// ---- Ground ---------------------------------------------------------------------------------

void AOWTown::PaintGround()
{
	// Mask A: R dirt (gardens) ... A unused here. Mask B: R asphalt, G concrete. Same M_OW_Ground as the wilds.
	constexpr int32 Res = 2048;
	const FVector2D Size = BoundsMax - BoundsMin;
	const float Half = FMath::Max(Size.X, Size.Y) * 0.5f;
	const FVector2D C = (BoundsMin + BoundsMax) * 0.5f;
	TArray<FColor> A, B;
	A.Init(FColor(0, 0, 0, 0), Res * Res);
	B.Init(FColor(0, 0, 0, 255), Res * Res);
	auto Fill = [&](const TArray<FRect>& Rects, TArray<FColor>& Px, int32 Channel)
	{
		for (const FRect& Rc : Rects)
		{
			const int32 X0 = FMath::Clamp(FMath::FloorToInt((Rc.Min.X - C.X + Half) / (2 * Half) * Res), 0, Res - 1);
			const int32 X1 = FMath::Clamp(FMath::CeilToInt((Rc.Max.X - C.X + Half) / (2 * Half) * Res), 0, Res - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt((Rc.Min.Y - C.Y + Half) / (2 * Half) * Res), 0, Res - 1);
			const int32 Y1 = FMath::Clamp(FMath::CeilToInt((Rc.Max.Y - C.Y + Half) / (2 * Half) * Res), 0, Res - 1);
			for (int32 Y = Y0; Y < Y1; ++Y) for (int32 X = X0; X < X1; ++X)
			{
				FColor& P = Px[Y * Res + X];
				(Channel == 0 ? P.R : (Channel == 1 ? P.G : P.B)) = 255;
			}
		}
	};
	Fill(Dirt, A, 0);
	Fill(Asphalt, B, 0);
	Fill(Concrete, B, 1);
	// Asphalt wins over concrete where roads cross sidewalks.
	for (FColor& P : B) if (P.R) P.G = 0;

	auto Upload = [&](TObjectPtr<UTexture2D>& Tex, const TArray<FColor>& Px)
	{
		if (!Tex)
		{
			Tex = UTexture2D::CreateTransient(Res, Res, PF_B8G8R8A8);
			Tex->SRGB = false;
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = Tex->AddressY = TA_Clamp;
		}
		void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
	};
	Upload(MaskA, A);
	Upload(MaskB, B);

	Ground->SetStaticMesh(TD::Plane());
	Ground->SetWorldLocation(FVector(C.X, C.Y, 0.f));
	Ground->SetWorldScale3D(FVector(Half * 6.f / 100.f, Half * 6.f / 100.f, 1.f)); // grass well past the town edge
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->SetCollisionResponseToAllChannels(ECR_Block);
	if (UMaterialInterface* M = LoadMat(TEXT("/Game/World/Materials/M_OW_Ground.M_OW_Ground")))
	{
		GroundMID = UMaterialInstanceDynamic::Create(M, this);
		GroundMID->SetTextureParameterValue(TEXT("Mask"), MaskA);
		GroundMID->SetTextureParameterValue(TEXT("MaskB"), MaskB);
		GroundMID->SetScalarParameterValue(TEXT("MapHalfSize"), Half);
		GroundMID->SetVectorParameterValue(TEXT("MapCenter"), FLinearColor(C.X, C.Y, 0, 0));
		Ground->SetMaterial(0, GroundMID);
	}
}

// ---- Rebuild --------------------------------------------------------------------------------

void AOWTown::Rebuild()
{
	for (UInstancedStaticMeshComponent* ISM : Pools) if (IsValid(ISM)) ISM->DestroyComponent();
	Pools.Reset();
	PoolByMesh.Reset();
	Buildings.Reset();
	Asphalt.Reset();
	Concrete.Reset();
	Dirt.Reset();
	BuildStreets();
	PaintGround();
	for (UInstancedStaticMeshComponent* ISM : Pools) ISM->MarkRenderStateDirty();
}

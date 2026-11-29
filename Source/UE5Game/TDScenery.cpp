#include "TDScenery.h"
#include "TDPath.h"
#include "TDBuildSlot.h"
#include "TDTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

ATDScenery::ATDScenery()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);
	Cubes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cubes"));
	Cubes->SetupAttachment(Root);
	Cylinders = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cylinders"));
	Cylinders->SetupAttachment(Root);
	Cones = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cones"));
	Cones->SetupAttachment(Root);
	Spheres = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Spheres"));
	Spheres->SetupAttachment(Root);
}

void ATDScenery::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void ATDScenery::BeginPlay()
{
	Super::BeginPlay();
	// Placed actors do not re-run construction in a packaged game; make sure the art is there.
	bool bHasArt = false;
	for (UInstancedStaticMeshComponent* C : ArtISMs) bHasArt |= IsValid(C) && C->GetInstanceCount() > 0;
	if (!bHasArt && TD::Art(TEXT("NatureKit"), TEXT("tree_oak"))) Rebuild();
}

UStaticMesh* ATDScenery::Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const
{
	TArray<UStaticMesh*, TInlineAllocator<16>> Found;
	for (const TCHAR* N : Names)
	{
		if (UStaticMesh* M = TD::Art(Kit, N)) Found.Add(M);
	}
	return Found.Num() ? Found[R.RandHelper(Found.Num())] : nullptr;
}

void ATDScenery::AddArt(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S)
{
	if (!Mesh) return;
	TObjectPtr<UInstancedStaticMeshComponent>* Found = ArtByMesh.Find(Mesh);
	UInstancedStaticMeshComponent* ISM = Found ? Found->Get() : nullptr;
	if (!ISM)
	{
		ISM = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
		ISM->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		ISM->SetStaticMesh(Mesh);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetGenerateOverlapEvents(false);
		ISM->SetupAttachment(Root);
		ISM->RegisterComponent();
		AddInstanceComponent(ISM);
		ArtISMs.Add(ISM);
		ArtByMesh.Add(Mesh, ISM);
	}
	ISM->AddInstance(FTransform(R, P, S) * GetActorTransform().Inverse(), /*bWorldSpace*/ false);
}

void ATDScenery::Add(UInstancedStaticMeshComponent* ISM, const FVector& P, const FRotator& R, const FVector& S, const FLinearColor& C, float Emissive)
{
	// P is in world space; store it relative to the actor so it stays correct if the actor moves.
	const int32 Idx = ISM->AddInstance(FTransform(R, P, S) * GetActorTransform().Inverse(), /*bWorldSpace*/ false);
	const float Data[4] = { C.R, C.G, C.B, Emissive };
	ISM->SetCustomData(Idx, MakeArrayView(Data, 4), false);
}

bool ATDScenery::IsFree(const FVector& P, float Radius) const
{
	if (Path && Path->DistanceToRoad(P) < Path->RoadWidth * 0.5f + 60.f + Radius) return false;
	for (const FVector4& B : Blockers)
	{
		if (FVector::Dist2D(P, FVector(B.X, B.Y, 0)) < B.W + Radius) return false;
	}
	return true;
}

void ATDScenery::AddPine(const FVector& P, float S, FRandomStream& R)
{
	if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("tree_pineDefaultA"), TEXT("tree_pineDefaultB"), TEXT("tree_pineRoundA"), TEXT("tree_pineRoundC"),
		TEXT("tree_pineRoundE"), TEXT("tree_pineTallA"), TEXT("tree_pineTallB"), TEXT("tree_pineTallC") }, R))
	{
		// Nature-kit models sit 5 units below their origin.
		const float K = 1.45f * S;
		AddArt(M, P + FVector(0, 0, 5 * K), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
		return;
	}
	const FLinearColor Trunk = TD::Hex(0x5C3D24);
	const FLinearColor Leaf = FMath::Lerp(TD::Hex(0x2F5E34), TD::Hex(0x3F7A3C), R.FRand());
	Add(Cylinders, P + FVector(0, 0, 25 * S), FRotator::ZeroRotator, FVector(0.18f, 0.18f, 0.5f) * S, Trunk);
	Add(Cones, P + FVector(0, 0, 85 * S), FRotator(0, R.FRandRange(0, 90), 0), FVector(1.25f, 1.25f, 1.0f) * S, Leaf);
	Add(Cones, P + FVector(0, 0, 135 * S), FRotator(0, R.FRandRange(0, 90), 0), FVector(0.95f, 0.95f, 0.85f) * S, Leaf * 1.1f);
	Add(Cones, P + FVector(0, 0, 180 * S), FRotator(0, R.FRandRange(0, 90), 0), FVector(0.6f, 0.6f, 0.7f) * S, Leaf * 1.2f);
}

void ATDScenery::AddRoundTree(const FVector& P, float S, FRandomStream& R)
{
	if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("tree_oak"), TEXT("tree_default"), TEXT("tree_detailed"), TEXT("tree_fat"), TEXT("tree_tall"), TEXT("tree_oak_dark") }, R))
	{
		const float K = 1.5f * S;
		AddArt(M, P + FVector(0, 0, 5 * K), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
		return;
	}
	const FLinearColor Trunk = TD::Hex(0x6B4A2E);
	const FLinearColor Leaf = FMath::Lerp(TD::Hex(0x5E8C34), TD::Hex(0x86A83A), R.FRand());
	Add(Cylinders, P + FVector(0, 0, 40 * S), FRotator::ZeroRotator, FVector(0.2f, 0.2f, 0.8f) * S, Trunk);
	Add(Spheres, P + FVector(0, 0, 110 * S), FRotator::ZeroRotator, FVector(1.3f, 1.3f, 1.1f) * S, Leaf);
	Add(Spheres, P + FVector(25 * S, 15 * S, 140 * S), FRotator::ZeroRotator, FVector(0.8f) * S, Leaf * 1.15f);
	Add(Spheres, P + FVector(-28 * S, -10 * S, 128 * S), FRotator::ZeroRotator, FVector(0.75f) * S, Leaf * 0.9f);
}

void ATDScenery::AddCottage(const FVector& P, float Yaw, FRandomStream& R)
{
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z)); };
	Add(Cubes, At(0, 0, 55), Rot, FVector(2.2f, 1.6f, 1.1f), TD::Hex(0xE6D8B8));                 // plaster walls
	for (int32 i = -1; i <= 1; ++i) Add(Cubes, At(i * 105.f, 0, 55), Rot, FVector(0.1f, 1.64f, 1.12f), TD::Hex(0x5C3D24)); // timber
	Add(Cubes, At(0, 0, 112), Rot, FVector(2.24f, 1.64f, 0.08f), TD::Hex(0x5C3D24));
	// Pitched roof: a cube rolled 45 degrees.
	Add(Cubes, At(0, 0, 118), FRotator(0, Yaw, 45), FVector(2.5f, 1.25f, 1.25f), FMath::Lerp(TD::Hex(0x9A3B2C), TD::Hex(0x7A5A3A), R.FRand()));
	Add(Cubes, At(-60, 82, 40), Rot, FVector(0.36f, 0.05f, 0.7f), TD::Hex(0x4A3020));             // door
	Add(Cubes, At(50, 82, 66), Rot, FVector(0.32f, 0.05f, 0.28f), TD::Hex(0xFFC861), 2.f);         // lit window
	Add(Cubes, At(70, -40, 175), Rot, FVector(0.3f, 0.3f, 0.7f), TD::Hex(0x7A746A));               // chimney
	if (UStaticMesh* Logs = TD::Art(TEXT("NatureKit"), TEXT("log_stack")))
	{
		AddArt(Logs, At(140, -40, 10), FRotator(0, Yaw + 90, 0), FVector(2.f));
	}
	if (UStaticMesh* Barrel = TD::Art(TEXT("NatureKit"), TEXT("pot_large")))
	{
		AddArt(Barrel, At(-130, 90, 5), FRotator(0, Yaw, 0), FVector(1.4f));
	}
	Blockers.Add(FVector4(P.X, P.Y, 0, 170));
}

void ATDScenery::AddCastle(const FVector& P, float Yaw)
{
	if (AddCastleArt(P, Yaw)) return;
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z)); };
	const FLinearColor Wall = TD::Hex(0xB9B0A0);
	const FLinearColor WallDark = TD::Hex(0x958C7E);
	const FLinearColor Roof = TD::Hex(0x2F5FA8);

	// Keep behind the gate.
	Add(Cubes, At(260, 0, 200), Rot, FVector(3.2f, 3.0f, 4.0f), Wall);
	for (int32 i = 0; i < 7; ++i) Add(Cubes, At(260 - 150 + i * 50.f, -150, 420), Rot, FVector(0.3f, 0.3f, 0.4f), WallDark);
	for (int32 i = 0; i < 7; ++i) Add(Cubes, At(260 - 150 + i * 50.f, 150, 420), Rot, FVector(0.3f, 0.3f, 0.4f), WallDark);
	Add(Cylinders, At(260, 0, 520), FRotator::ZeroRotator, FVector(1.2f, 1.2f, 2.4f), Wall);
	Add(Cones, At(260, 0, 720), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 1.6f), Roof);
	Add(Cubes, At(260, 0, 850), Rot, FVector(0.02f, 0.6f, 0.4f), TD::Hex(0xE8B23A), 0.5f);

	// Curtain wall with a gatehouse facing the road.
	Add(Cubes, At(0, 0, 140), Rot, FVector(1.6f, 2.6f, 2.8f), Wall);
	Add(Cubes, At(-82, 0, 80), Rot, FVector(0.1f, 1.1f, 1.6f), TD::Hex(0x3A2A1C));                 // gate
	for (int32 i = 0; i < 5; ++i) Add(Cubes, At(-60, -110 + i * 55.f, 300), Rot, FVector(0.35f, 0.3f, 0.4f), WallDark);
	for (int32 S = -1; S <= 1; S += 2)
	{
		Add(Cubes, At(60, S * 420.f, 110), Rot, FVector(2.6f, 5.6f, 2.2f) * FVector(0.5f, 1.f, 1.f), Wall);
		Add(Cylinders, At(0, S * 220.f, 200), FRotator::ZeroRotator, FVector(1.5f, 1.5f, 4.0f), Wall);
		Add(Cones, At(0, S * 220.f, 470), FRotator::ZeroRotator, FVector(2.0f, 2.0f, 1.5f), Roof);
		Add(Cylinders, At(60, S * 700.f, 150), FRotator::ZeroRotator, FVector(1.3f, 1.3f, 3.0f), Wall);
		Add(Cones, At(60, S * 700.f, 370), FRotator::ZeroRotator, FVector(1.7f, 1.7f, 1.3f), Roof);
		Add(Cubes, At(-90, S * 70.f, 230), Rot, FVector(0.03f, 0.4f, 0.9f), TD::Hex(0x2F5FA8));     // banners
	}
	Blockers.Add(FVector4(P.X, P.Y, 0, 900));
}

bool ATDScenery::AddCastleArt(const FVector& P, float Yaw)
{
	auto C = [](const TCHAR* N) { return TD::Art(TEXT("CastleKit"), N); };
	if (!C(TEXT("wall")) || !C(TEXT("tower-square-arch")) || !C(TEXT("tower-square-base"))) return false;
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z)); };
	auto Put = [&](const TCHAR* N, float X, float Y, float Z, float LocalYaw, float Scale)
	{
		AddArt(C(N), At(X, Y, Z), FRotator(0, Yaw + LocalYaw, 0), FVector(Scale));
	};
	// Castle-kit pieces are 100 wide; +X points from the road into the castle.
	constexpr float K = 2.3f;
	const float Seg = 100.f * K;

	// Gatehouse over the road: arch, upper storey, roof, with the portcullis in the arch.
	Put(TEXT("tower-square-arch"), 0, 0, 0, 90, K);
	Put(TEXT("tower-square-mid-windows"), 0, 0, 101 * K, 90, K);
	Put(TEXT("tower-square-top-roof-high"), 0, 0, 202 * K, 90, K);
	for (int32 S = -1; S <= 1; S += 2)
	{
		Put(TEXT("flag-banner-long"), -48 * K, S * 30 * K, 60 * K, 0, K * 0.9f);
		// Curtain walls running away from the gate, capped by corner towers.
		for (int32 i = 1; i <= 3; ++i) Put(TEXT("wall"), 0, S * i * Seg, 0, 90, K);
		Put(TEXT("tower-square"), 0, S * 4 * Seg, 0, 0, K * 1.1f);
		Put(TEXT("tower-square-top-roof-rounded"), 0, S * 4 * Seg, 131 * K * 1.1f, 0, K * 1.1f);
		Put(TEXT("flag"), 0, S * 4 * Seg, (131 + 95) * K * 1.1f - 10.f, 0, K);
		// Side walls going back to the keep.
		for (int32 i = 1; i <= 2; ++i) Put(TEXT("wall"), i * Seg, S * 4 * Seg, 0, 0, K);
	}
	// The keep.
	const float KX = 2.2f * Seg;
	constexpr float KK = 3.0f;
	Put(TEXT("tower-square-base"), KX, 0, 0, 90, KK);
	Put(TEXT("tower-square-mid-windows"), KX, 0, 101 * KK, 90, KK);
	Put(TEXT("tower-square-top-roof-high-windows"), KX, 0, 202 * KK, 90, KK);
	Put(TEXT("flag-wide"), KX, 0, 310 * KK, 0, KK * 0.8f);
	Blockers.Add(FVector4(P.X, P.Y, 0, 1000));
	return true;
}

bool ATDScenery::AddPortalArt(const FVector& P, float Yaw)
{
	UStaticMesh* Obelisk = TD::Art(TEXT("NatureKit"), TEXT("statue_obelisk"));
	if (!Obelisk) return false;
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z)); };
	// A floating rift crystal over the rune circle, flanked by a crescent of obelisks and broken columns.
	if (UStaticMesh* Crystal = TD::Art(TEXT("TowerKit"), TEXT("crystal")))
	{
		AddArt(Crystal, At(-60, 0, 60), FRotator(0, Yaw + 20, 0), FVector(3.2f));
		for (int32 i = 0; i < 4; ++i)
		{
			AddArt(Crystal, At(-60.f + 120.f * FMath::Cos(i * 1.57f + 0.4f), 120.f * FMath::Sin(i * 1.57f + 0.4f), 90.f + 25.f * (i % 2)), FRotator(25, Yaw + i * 40.f, 15), FVector(1.1f));
		}
		if (UInstancedStaticMeshComponent* ISM = ArtByMesh.FindRef(Crystal))
		{
			if (UMaterialInstanceDynamic* MID = ISM->CreateDynamicMaterialInstance(0))
			{
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.6f, 0.5f, 4.f));
			}
		}
	}
	FRandomStream R(7);
	for (int32 i = 0; i < 9; ++i)
	{
		const float A = 50.f + i * (260.f / 8.f);
		const FVector Dir = FRotator(0, A, 0).Vector();
		const float K = (i % 2 ? 2.2f : 2.9f);
		UStaticMesh* M = (i % 3 == 1) ? TD::Art(TEXT("NatureKit"), TEXT("statue_columnDamaged")) : Obelisk;
		if (!M) M = Obelisk;
		AddArt(M, At(-60.f + Dir.X * 300.f, Dir.Y * 300.f, 5 * K), FRotator(R.FRandRange(-4, 4), Yaw + A, R.FRandRange(-4, 4)), FVector(K));
	}
	return true;
}

void ATDScenery::AddPortal(const FVector& P, float Yaw)
{
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z)); };
	const FLinearColor Rock = TD::Hex(0x5A5560);
	const bool bArt = AddPortalArt(P, Yaw);
	// Scorched ground and a glowing rune circle.
	Add(Cylinders, At(-60, 0, 1), FRotator::ZeroRotator, FVector(6.2f, 6.2f, 0.02f), TD::Hex(0x2E2A30));
	Add(Cylinders, At(-60, 0, 3), FRotator::ZeroRotator, FVector(4.6f, 4.6f, 0.02f), TD::Hex(0x7A2CFF), 3.f);
	Add(Cylinders, At(-60, 0, 5), FRotator::ZeroRotator, FVector(4.1f, 4.1f, 0.02f), TD::Hex(0x2A1F3A));
	Add(Cylinders, At(-60, 0, 7), FRotator::ZeroRotator, FVector(1.6f, 1.6f, 0.02f), TD::Hex(0xB36BFF), 4.f);
	// Leaning standing stones, open toward the road (+X).
	for (int32 i = 0; i < 9 && !bArt; ++i)
	{
		const float A = 50.f + i * (260.f / 8.f);
		const FVector Dir = FRotator(0, A, 0).Vector();
		const FVector Q = At(-60.f + Dir.X * 270.f, Dir.Y * 270.f, 0);
		const float H = (i % 2 ? 1.4f : 2.0f);
		Add(Cubes, Q + FVector(0, 0, H * 50.f), FRotator(0, Yaw + A, 8.f), FVector(0.5f, 0.75f, H), Rock * (i % 2 ? 0.85f : 1.f));
		Add(Cubes, Q + FVector(0, 0, H * 100.f + 4.f), FRotator(0, Yaw + A, 8.f), FVector(0.52f, 0.77f, 0.05f), TD::Hex(0x9C5BFF), 2.f);
	}
	// Floating shards above the circle.
	for (int32 i = 0; i < 4 && !bArt; ++i)
	{
		const FVector Q = At(-60.f + 90.f * FMath::Cos(i * 1.57f), 90.f * FMath::Sin(i * 1.57f), 160.f + 30.f * (i % 2));
		Add(Cubes, Q, FRotator(45, Yaw + i * 30.f, 45), FVector(0.18f, 0.18f, 0.32f), TD::Hex(0xB36BFF), 5.f);
	}
	Blockers.Add(FVector4(P.X, P.Y, 0, 420));
}

void ATDScenery::Rebuild()
{
	if (!Path)
	{
		for (TActorIterator<ATDPath> It(GetWorld()); It; ++It) { Path = *It; break; }
	}

	Ground->SetStaticMesh(TD::Plane());
	Ground->SetMaterial(0, TD::GroundMaterial());
	Ground->SetRelativeScale3D(FVector(PlayArea.X * 2.6f / 100.f, PlayArea.Y * 2.8f / 100.f, 1.f));
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Ground->SetCollisionResponseToAllChannels(ECR_Ignore);
	Ground->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	for (UInstancedStaticMeshComponent* ISM : { Cubes.Get(), Cylinders.Get(), Cones.Get(), Spheres.Get() })
	{
		ISM->ClearInstances();
	}
	for (UInstancedStaticMeshComponent* ISM : ArtISMs)
	{
		if (IsValid(ISM)) ISM->DestroyComponent();
	}
	ArtISMs.Reset();
	ArtByMesh.Reset();
	TD::SetupISM(Cubes, TD::Cube(), false);
	TD::SetupISM(Cylinders, TD::Cylinder(), false);
	TD::SetupISM(Cones, TD::Cone(), false);
	TD::SetupISM(Spheres, TD::Sphere(), false);

	Blockers.Reset();
	for (TActorIterator<ATDBuildSlot> It(GetWorld()); It; ++It)
	{
		const FVector L = It->GetActorLocation();
		Blockers.Add(FVector4(L.X, L.Y, 0, 190));
	}

	FRandomStream R(Seed);

	// Landmarks at both ends of the road.
	if (Path && Path->GetLength() > 0.f)
	{
		const float Len = Path->GetLength();
		const FVector End = Path->GetLocationAt(Len);
		const FVector EndDir = Path->GetDirectionAt(Len);
		AddCastle(End + EndDir * 120.f, EndDir.Rotation().Yaw);
		const FVector Start = Path->GetLocationAt(0.f);
		const FVector StartDir = Path->GetDirectionAt(0.f);
		AddPortal(Start - StartDir * 30.f, StartDir.Rotation().Yaw);
	}

	// Pond.
	{
		FVector P(0, -1700, 0);
		for (int32 Try = 0; Try < 30 && !IsFree(P, 380); ++Try) P = FVector(R.FRandRange(-2500, 2500), R.FRandRange(-2200, -1300), 0);
		if (IsFree(P, 380))
		{
			Add(Cylinders, P + FVector(0, 0, 1), FRotator::ZeroRotator, FVector(7.0f, 5.0f, 0.03f), TD::Hex(0x6B5A3A));
			Add(Cylinders, P + FVector(0, 0, 3), FRotator::ZeroRotator, FVector(6.2f, 4.3f, 0.03f), TD::Hex(0x3C7FA8), 0.15f);
			for (int32 i = 0; i < 14; ++i)
			{
				const float A = i * 360.f / 14.f;
				const FVector Q = P + FVector(FMath::Cos(FMath::DegreesToRadians(A)) * 340.f, FMath::Sin(FMath::DegreesToRadians(A)) * 240.f, 6);
				if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("stone_smallA"), TEXT("stone_smallB"), TEXT("stone_smallC"), TEXT("stone_smallFlatA"), TEXT("stone_smallFlatB") }, R))
				{
					const float K = R.FRandRange(1.6f, 2.6f);
					AddArt(M, Q + FVector(0, 0, 5 * K - 6), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
				}
				else
				{
					Add(Spheres, Q, FRotator(0, A, 0), FVector(R.FRandRange(0.35f, 0.6f), R.FRandRange(0.3f, 0.5f), 0.25f), TD::Hex(0x8D877C) * R.FRandRange(0.85f, 1.1f));
				}
			}
			for (int32 i = 0; i < 6; ++i)
			{
				if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("lily_large"), TEXT("lily_small") }, R))
				{
					const FVector Q = P + FVector(R.FRandRange(-200.f, 200.f), R.FRandRange(-130.f, 130.f), 1);
					AddArt(M, Q, FRotator(0, R.FRandRange(0, 360), 0), FVector(2.f));
				}
			}
			Blockers.Add(FVector4(P.X, P.Y, 0, 380));
		}
	}

	// Cottages.
	for (int32 i = 0, Placed = 0; i < 200 && Placed < 5; ++i)
	{
		const FVector P(R.FRandRange(-PlayArea.X * 0.85f, PlayArea.X * 0.7f), R.FRandRange(-PlayArea.Y * 0.8f, PlayArea.Y * 0.75f), 0);
		if (!IsFree(P, 220)) continue;
		AddCottage(P, R.FRandRange(0.f, 360.f), R);
		++Placed;
	}

	// Forest: dense outside the play area, scattered inside.
	for (int32 i = 0; i < TreeCount * 6 && i < 4000; ++i)
	{
		const FVector P(R.FRandRange(-PlayArea.X * 1.25f, PlayArea.X * 1.25f), R.FRandRange(-PlayArea.Y * 1.3f, PlayArea.Y * 1.3f), 0);
		const bool bOutside = FMath::Abs(P.X) > PlayArea.X * 0.92f || FMath::Abs(P.Y) > PlayArea.Y * 0.88f;
		if (!bOutside && R.FRand() > 0.12f) continue;
		const float Size = R.FRandRange(0.8f, 1.5f) * (bOutside ? 1.2f : 1.f);
		if (!IsFree(P, 60.f * Size)) continue;
		if (R.FRand() < 0.6f) AddPine(P, Size, R); else AddRoundTree(P, Size, R);
		Blockers.Add(FVector4(P.X, P.Y, 0, 55.f * Size));
	}

	// Rocks, bushes, flowers, grass tufts.
	for (int32 i = 0; i < 1400; ++i)
	{
		const FVector P(R.FRandRange(-PlayArea.X, PlayArea.X), R.FRandRange(-PlayArea.Y, PlayArea.Y), 0);
		if (!IsFree(P, 30)) continue;
		const float Roll = R.FRand();
		if (TD::Art(TEXT("NatureKit"), TEXT("stone_smallA")))
		{
			// Nature-kit clutter: rocks, bushes, flowers, grass, the odd stump or mushroom ring.
			UStaticMesh* M = nullptr;
			float K = 1.f;
			if (Roll < 0.07f) { M = Pick(TEXT("NatureKit"), { TEXT("stone_largeA"), TEXT("stone_largeB"), TEXT("stone_largeC"), TEXT("stone_smallA"), TEXT("stone_smallC"), TEXT("stone_smallE"), TEXT("stone_smallFlatA"), TEXT("stone_tallA") }, R); K = R.FRandRange(1.0f, 2.0f); }
			else if (Roll < 0.20f) { M = Pick(TEXT("NatureKit"), { TEXT("plant_bush"), TEXT("plant_bushLarge"), TEXT("plant_bushDetailed"), TEXT("plant_bushSmall") }, R); K = R.FRandRange(1.8f, 3.0f); }
			else if (Roll < 0.30f) { M = Pick(TEXT("NatureKit"), { TEXT("flower_redA"), TEXT("flower_redB"), TEXT("flower_yellowA"), TEXT("flower_yellowC"), TEXT("flower_purpleA"), TEXT("flower_purpleB") }, R); K = R.FRandRange(1.6f, 2.4f); }
			else if (Roll < 0.33f) { M = Pick(TEXT("NatureKit"), { TEXT("stump_round"), TEXT("stump_old"), TEXT("mushroom_redGroup"), TEXT("mushroom_tanGroup"), TEXT("log"), TEXT("plant_flatTall") }, R); K = R.FRandRange(1.6f, 2.4f); }
			else { M = Pick(TEXT("NatureKit"), { TEXT("grass_large"), TEXT("grass_leafs"), TEXT("grass_leafsLarge") }, R); K = R.FRandRange(1.6f, 2.6f); }
			AddArt(M, P + FVector(0, 0, 5 * K - 2), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
			continue;
		}
		if (Roll < 0.08f)
		{
			const float S = R.FRandRange(0.5f, 1.2f);
			Add(Spheres, P + FVector(0, 0, 10 * S), FRotator(R.FRandRange(-10, 10), R.FRandRange(0, 360), 0), FVector(1.1f, 0.85f, 0.6f) * S, TD::Hex(0x8D877C) * R.FRandRange(0.8f, 1.1f));
		}
		else if (Roll < 0.22f)
		{
			const float S = R.FRandRange(0.4f, 0.75f);
			Add(Spheres, P + FVector(0, 0, 18 * S), FRotator::ZeroRotator, FVector(1.0f, 1.0f, 0.75f) * S, FMath::Lerp(TD::Hex(0x4E7A2E), TD::Hex(0x6E9A36), R.FRand()));
		}
		else if (Roll < 0.3f)
		{
			static const uint32 Flowers[] = { 0xF2D24A, 0xE8E2F0, 0xD9558A, 0x8A7AE0 };
			Add(Spheres, P + FVector(0, 0, 6), FRotator::ZeroRotator, FVector(0.09f), TD::Hex(Flowers[R.RandHelper(4)]), 0.2f);
		}
		else
		{
			const float S = R.FRandRange(0.12f, 0.22f);
			Add(Cones, P + FVector(0, 0, 10 * S * 3), FRotator(R.FRandRange(-10, 10), 0, R.FRandRange(-10, 10)), FVector(S, S, S * 2.5f), FMath::Lerp(TD::Hex(0x5E8F32), TD::Hex(0x8AB04A), R.FRand()));
		}
	}

	// Wooden fences along stretches of the road.
	if (Path)
	{
		const float Len = Path->GetLength();
		for (float D = 600.f; D < Len - 900.f; D += 70.f)
		{
			if (FMath::Fmod(D, 1400.f) > 520.f) continue;
			for (int32 S = -1; S <= 1; S += 2)
			{
				const FVector P = Path->GetLocationAt(D) + Path->GetRightAt(D) * S * (Path->RoadWidth * 0.5f + 70.f);
				bool bNearSlot = false;
				for (const FVector4& B : Blockers) if (B.W == 190 && FVector::Dist2D(P, FVector(B.X, B.Y, 0)) < 200.f) bNearSlot = true;
				if (bNearSlot) continue;
				const float Yaw = Path->GetDirectionAt(D).Rotation().Yaw;
				if (UStaticMesh* Fence = TD::Art(TEXT("NatureKit"), TEXT("fence_simple")))
				{
					// The kit fence runs along X, offset 46 units to +Y; one 70-unit piece per step.
					constexpr float K = 0.8f;
					const FRotator FR(0, Yaw + (S > 0 ? 180.f : 0.f), 0);
					AddArt(Fence, P + Path->GetDirectionAt(D) * 35.f - FR.RotateVector(FVector(0, 46.5f * K, 0)) + FVector(0, 0, 5 * K * 1.4f), FR, FVector(K, K, K * 1.4f));
					continue;
				}
				Add(Cubes, P + FVector(0, 0, 28), FRotator(0, Yaw, 0), FVector(0.1f, 0.1f, 0.56f), TD::Hex(0x6B4A2E));
				Add(Cubes, P + Path->GetDirectionAt(D) * 35.f + FVector(0, 0, 38), FRotator(0, Yaw, 0), FVector(0.72f, 0.05f, 0.07f), TD::Hex(0x8A6440));
				Add(Cubes, P + Path->GetDirectionAt(D) * 35.f + FVector(0, 0, 20), FRotator(0, Yaw, 0), FVector(0.72f, 0.05f, 0.07f), TD::Hex(0x8A6440));
			}
		}
	}

	for (UInstancedStaticMeshComponent* ISM : { Cubes.Get(), Cylinders.Get(), Cones.Get(), Spheres.Get() })
	{
		ISM->MarkRenderStateDirty();
	}
	for (UInstancedStaticMeshComponent* ISM : ArtISMs)
	{
		ISM->MarkRenderStateDirty();
	}
}

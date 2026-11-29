#include "OWWorldMap.h"
#include "TDTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"

#define LOCTEXT_NAMESPACE "OW"

namespace
{
	constexpr int32 MaskRes = 1024;

	FVector2D V2(float X, float Y) { return FVector2D(X, Y); }
	FVector V3(const FVector2D& P, float Z = 0.f) { return FVector(P.X, P.Y, Z); }

	float Smooth01(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }

	float SegDist(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / FMath::Max(1.f, AB.SizeSquared()), 0.f, 1.f);
		return FVector2D::Distance(P, A + AB * T);
	}

	bool SegIntersect(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, FVector2D& Out)
	{
		const FVector2D R = B - A, S = D - C;
		const float Den = R.X * S.Y - R.Y * S.X;
		if (FMath::Abs(Den) < 1e-3f) return false;
		const float T = ((C - A).X * S.Y - (C - A).Y * S.X) / Den;
		const float U = ((C - A).X * R.Y - (C - A).Y * R.X) / Den;
		if (T < 0.f || T > 1.f || U < 0.f || U > 1.f) return false;
		Out = A + R * T;
		return true;
	}

	float Noise(const FVector2D& P, float Scale) { return FMath::PerlinNoise2D(P * Scale); } // -1..1

	UMaterialInterface* LoadMat(const TCHAR* Path)
	{
		return LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

AOWWorldMap::AOWWorldMap()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);
}

void AOWWorldMap::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AOWWorldMap::BeginPlay()
{
	Super::BeginPlay();
	// The ground mask is a transient texture and construction does not re-run for placed actors in a
	// packaged game, so rebuild if anything is missing.
	if (!GroundMask || Pools.Num() == 0) Rebuild();
}

void AOWWorldMap::ResetToDefaultLayout()
{
	Regions.Reset();
	Rebuild();
}

// ---- Layout ---------------------------------------------------------------------------------
// North is -Y (top of the screen with the default camera).

void AOWWorldMap::BuildDefaultLayout()
{
	auto Reg = [&](const FText& N, EOWBiome B, float X, float Y, float R, int32 D) { FOWRegion G; G.Name = N; G.Biome = B; G.Center = V2(X, Y); G.Radius = R; G.Danger = D; Regions.Add(G); };
	Regions.Reset();
	Reg(LOCTEXT("RHome", "起点营地"), EOWBiome::Home, 0, 1000, 1900, 0);
	Reg(LOCTEXT("RVillage", "橡溪村"), EOWBiome::Village, -7000, 2400, 1700, 0);
	Reg(LOCTEXT("RHamlet", "渔歌湾"), EOWBiome::Village, 4100, -3700, 1000, 0);
	Reg(LOCTEXT("RLake", "镜湖"), EOWBiome::Lake, 7200, -5200, 2400, 1);
	Reg(LOCTEXT("RForest", "低语森林"), EOWBiome::Forest, -6600, -4800, 4300, 1);
	Reg(LOCTEXT("RSwamp", "黑沼泽"), EOWBiome::Swamp, -6800, 8400, 3300, 2);
	Reg(LOCTEXT("RQuarry", "断崖采石场"), EOWBiome::Quarry, 300, -8600, 2600, 1);
	Reg(LOCTEXT("RRift", "幽影裂隙"), EOWBiome::Rift, 7600, -9300, 1900, 3);
	Reg(LOCTEXT("RRuins", "旧王城废墟"), EOWBiome::Ruins, -2700, 6300, 1500, 2);
	// The other world bleeding through: a modern town and a factory yard.
	Reg(LOCTEXT("RSuburb", "锈港镇"), EOWBiome::Suburb, 8100, 2600, 2400, 2);
	Reg(LOCTEXT("RIndustrial", "灰烟工厂"), EOWBiome::Industrial, 7000, 8700, 2600, 2);

	Roads.Reset();
	auto Road = [&](std::initializer_list<FVector2D> Pts, bool bPaved, float W, bool bAsphalt = false) { FOWRoad R; R.Points = Pts; R.bPaved = bPaved; R.Width = W; R.bAsphalt = bAsphalt; Roads.Add(R); };
	Road({ V2(-600, 1050), V2(-2600, 1500), V2(-5000, 2700), V2(-6400, 2500) }, true, 300);              // camp -> village
	Road({ V2(0, -150), V2(250, -2500), V2(-300, -5300), V2(200, -7400) }, false, 260);                  // camp -> quarry
	Road({ V2(250, -2500), V2(2200, -3300), V2(3600, -3600) }, false, 240);                              // -> hamlet
	Road({ V2(3900, -4300), V2(4600, -6600), V2(6200, -8200), V2(7100, -8700) }, false, 220);            // hamlet -> rift
	Road({ V2(-7000, 3200), V2(-6400, 5600), V2(-6800, 7700) }, false, 240);                             // village -> swamp
	Road({ V2(-7100, 1600), V2(-6300, -1500), V2(-6600, -4400), V2(-9000, -4800), V2(-11300, -4500) }, false, 240); // village -> forest -> west exit
	Road({ V2(0, 2150), V2(300, 4600), V2(-1500, 6000), V2(-400, 8600), V2(0, 11300) }, false, 260);     // camp -> ruins -> south exit
	// Highway from the camp east through Rustport to the east exit, and a spur south to the works.
	Road({ V2(700, 1000), V2(3000, 1300), V2(5800, 2100), V2(8100, 2600), V2(11400, 3000) }, false, 420, true);
	Road({ V2(3000, 1300), V2(3600, 4200), V2(5200, 6800), V2(7000, 8700) }, false, 380, true);
	// Rustport street grid.
	Road({ V2(6500, 1550), V2(9700, 1700) }, false, 300, true);
	Road({ V2(6500, 3650), V2(9700, 3550) }, false, 300, true);
	Road({ V2(6900, 1300), V2(6950, 3900) }, false, 300, true);
	Road({ V2(9300, 1400), V2(9250, 3800) }, false, 300, true);

	River = { V2(6400, -3600), V2(5600, -1900), V2(4500, 200), V2(4300, 2300), V2(4800, 5000), V2(4300, 8000), V2(4700, 12800) };

	Places.Reset();
	auto Place = [&](const FText& N, EOWPlaceType T, float X, float Y, float R, FName InRole = NAME_None) { FOWPlace P; P.Name = N; P.Type = T; P.Location = V2(X, Y); P.Radius = R; P.Role = InRole; Places.Add(P); };
	using T = EOWPlaceType;
	Place(LOCTEXT("PHome", "起点营地"), T::Home, 0, 1000, 1500);
	Place(LOCTEXT("PVillage", "橡溪村"), T::Settlement, -7000, 2400, 1500);
	Place(LOCTEXT("PInn", "老橡木酒馆"), T::Npc, -7500, 2150, 200, TEXT("Innkeeper"));
	Place(LOCTEXT("PSmith", "铁匠铺"), T::Npc, -6450, 2950, 200, TEXT("Blacksmith"));
	Place(LOCTEXT("PMerchant", "集市"), T::Npc, -6650, 1900, 200, TEXT("Merchant"));
	Place(LOCTEXT("PElder", "村长"), T::Npc, -7350, 2900, 200, TEXT("Elder"));
	Place(LOCTEXT("PHamlet", "渔歌湾"), T::Settlement, 4100, -3700, 900);
	Place(LOCTEXT("PFisher", "老渔夫"), T::Npc, 4500, -4100, 200, TEXT("Fisher"));
	Place(LOCTEXT("PSuburb", "锈港镇"), T::Settlement, 8100, 2600, 2000, TEXT("Ruined"));
	Place(LOCTEXT("PScav", "拾荒者老乔"), T::Npc, 7600, 2950, 200, TEXT("Scavenger")); // trades modern junk
	Place(LOCTEXT("PGas", "废弃加油站"), T::Resource, 3150, 1950, 650, TEXT("GasStation"));
	Place(LOCTEXT("PWorks", "灰烟工厂"), T::Resource, 7000, 8700, 1600, TEXT("Scrap"));
	Place(LOCTEXT("PExitS", "南驿站"), T::Extraction, 0, 11200, 350);
	Place(LOCTEXT("PExitW", "西驿站"), T::Extraction, -11200, -4500, 350);
	Place(LOCTEXT("PExitE", "东驿站"), T::Extraction, 11200, 3000, 350);
	Place(LOCTEXT("PBandit1", "林中匪营"), T::BanditCamp, -8600, -6400, 700);
	Place(LOCTEXT("PBandit2", "沼泽匪窝"), T::BanditCamp, -9000, 9400, 700);
	Place(LOCTEXT("PBandit3", "崖下匪帮"), T::BanditCamp, 3000, -9300, 650);
	Place(LOCTEXT("PRift", "幽影裂隙"), T::MonsterLair, 7600, -9300, 900, TEXT("Rift"));
	Place(LOCTEXT("PCrack1", "镇中裂缝"), T::MonsterLair, 8700, 3050, 380, TEXT("Crack"));   // rifts torn open in the modern zones
	Place(LOCTEXT("PCrack2", "厂区裂缝"), T::MonsterLair, 7900, 9600, 420, TEXT("Crack"));
	Place(LOCTEXT("PLair1", "沼泽巢穴"), T::MonsterLair, -4600, 9900, 550, TEXT("Swamp"));
	Place(LOCTEXT("PTimber", "伐木场"), T::Resource, -4200, -3400, 500, TEXT("Timber"));
	Place(LOCTEXT("PStone", "采石场"), T::Resource, 300, -8600, 700, TEXT("Stone"));
	Place(LOCTEXT("POre", "铁矿脉"), T::Resource, -1700, -9200, 400, TEXT("Ore"));
	Place(LOCTEXT("PHerbs", "草药地"), T::Resource, -7900, 6900, 450, TEXT("Herbs"));
	Place(LOCTEXT("PCircle", "古老石阵"), T::EventSite, 1600, 7600, 500, TEXT("StoneCircle"));
	Place(LOCTEXT("PShrine", "路边神龛"), T::EventSite, -2700, -1900, 300, TEXT("Shrine"));
	Place(LOCTEXT("PTruck", "翻倒的卡车"), T::EventSite, 4300, 5600, 450, TEXT("Wreck"));
	Place(LOCTEXT("PTower", "孤塔"), T::Landmark, 9700, -1200, 300, TEXT("Watchtower"));
}

// ---- Queries --------------------------------------------------------------------------------

const FOWRegion* AOWWorldMap::RegionAt(const FVector2D& P, float* OutWeight) const
{
	const FOWRegion* Best = nullptr;
	float BestW = 0.f;
	const float Warp = Fields.SampleOrganic(P);
	for (const FOWRegion& R : Regions)
	{
		// FastNoise2's domain-warped field bends every border the same organic way.
		const float W = 1.f - FVector2D::Distance(P, R.Center) / R.Radius + 0.3f * Warp + 0.08f * Noise(P + R.Center, 0.0011f);
		if (W > BestW) { BestW = W; Best = &R; }
	}
	if (OutWeight) *OutWeight = BestW;
	return Best;
}

EOWBiome AOWWorldMap::GetBiomeAt(FVector Location) const
{
	const FOWRegion* R = RegionAt(FVector2D(Location));
	return R ? R->Biome : EOWBiome::Meadow;
}

FText AOWWorldMap::GetRegionNameAt(FVector Location) const
{
	const FOWRegion* R = RegionAt(FVector2D(Location));
	return R ? R->Name : LOCTEXT("Wilds", "荒野");
}

TArray<FOWPlace> AOWWorldMap::GetPlacesOfType(EOWPlaceType Type) const
{
	return Places.FilterByPredicate([Type](const FOWPlace& P) { return P.Type == Type; });
}

float AOWWorldMap::RoadDistance(const FVector2D& P, bool* bOutPaved) const
{
	float Best = TNumericLimits<float>::Max();
	for (const FOWRoad& R : Roads)
	{
		for (int32 i = 0; i + 1 < R.Points.Num(); ++i)
		{
			const float D = SegDist(P, R.Points[i], R.Points[i + 1]) - R.Width * 0.5f;
			if (D < Best) { Best = D; if (bOutPaved) *bOutPaved = R.bPaved || R.bAsphalt; }
		}
	}
	return Best;
}

float AOWWorldMap::RiverDistance(const FVector2D& P) const
{
	float Best = TNumericLimits<float>::Max();
	for (int32 i = 0; i + 1 < River.Num(); ++i) Best = FMath::Min(Best, SegDist(P, River[i], River[i + 1]));
	return Best;
}

bool AOWWorldMap::InWater(const FVector2D& P, float Margin) const
{
	if (RiverDistance(P) < 260.f + Margin) return true;
	for (const FDisc& D : Lakes) if (FVector2D::Distance(P, D.C) < D.R + Margin) return true;
	return false;
}

bool AOWWorldMap::IsFree(const FVector2D& P, float Radius) const
{
	if (FMath::Abs(P.X) > HalfSize + 2500.f || FMath::Abs(P.Y) > HalfSize + 2500.f) return false;
	if (RoadDistance(P) < Radius + 40.f) return false;
	if (InWater(P, Radius + 30.f)) return false;
	for (const FVector& B : Blockers) if (FVector2D::Distance(P, FVector2D(B.X, B.Y)) < B.Z + Radius) return false;
	return true;
}

// ---- Instancing -----------------------------------------------------------------------------

UStaticMesh* AOWWorldMap::Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const
{
	TArray<UStaticMesh*, TInlineAllocator<16>> Found;
	for (const TCHAR* N : Names) if (UStaticMesh* M = TD::Art(Kit, N)) Found.Add(M);
	return Found.Num() ? Found[R.RandHelper(Found.Num())] : nullptr;
}

UInstancedStaticMeshComponent* AOWWorldMap::Pool(UStaticMesh* Mesh, int32 Kind)
{
	if (UInstancedStaticMeshComponent** Found = PoolByMesh.Find(TPair<UStaticMesh*, int32>(Mesh, Kind))) return *Found;
	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
	ISM->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	ISM->SetStaticMesh(Mesh);
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetGenerateOverlapEvents(false);
	ISM->SetupAttachment(Root);
	if (Kind == 1)
	{
		ISM->SetNumCustomDataFloats(4);
		ISM->SetMaterial(0, TD::InstancedMaterial());
	}
	else if (Kind == 2)
	{
		if (UMaterialInterface* W = LoadMat(TEXT("/Game/World/Materials/M_OW_Water.M_OW_Water"))) ISM->SetMaterial(0, W);
		ISM->SetCastShadow(false);
	}
	ISM->RegisterComponent();
	AddInstanceComponent(ISM);
	Pools.Add(ISM);
	PoolByMesh.Add(TPair<UStaticMesh*, int32>(Mesh, Kind), ISM);
	return ISM;
}

void AOWWorldMap::Put(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S)
{
	if (!Mesh) return;
	Pool(Mesh, 0)->AddInstance(FTransform(R, P, S) * GetActorTransform().Inverse(), false);
}

void AOWWorldMap::PutArt(const TCHAR* Kit, const TCHAR* Name, const FVector& P, float Yaw, float Scale, float NatureLift)
{
	Put(TD::Art(Kit, Name), P + FVector(0, 0, NatureLift * Scale), FRotator(0, Yaw, 0), FVector(Scale));
}

void AOWWorldMap::PutTinted(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S, const FLinearColor& C, float Emissive)
{
	UInstancedStaticMeshComponent* ISM = Pool(Mesh, 1);
	const int32 Idx = ISM->AddInstance(FTransform(R, P, S) * GetActorTransform().Inverse(), false);
	const float Data[4] = { C.R, C.G, C.B, Emissive };
	ISM->SetCustomData(Idx, MakeArrayView(Data, 4), false);
}

void AOWWorldMap::PutWaterDisc(const FVector2D& C, float Radius, float Yaw, float Stretch)
{
	Pool(TD::Cylinder(), 2)->AddInstance(FTransform(FRotator(0, Yaw, 0), V3(C, 1.f), FVector(Radius / 50.f * Stretch, Radius / 50.f, 0.04f)) * GetActorTransform().Inverse(), false);
}

void AOWWorldMap::PutWaterStrip(const FVector2D& A, const FVector2D& B, float Width)
{
	const FVector2D D = B - A;
	Pool(TD::Cube(), 2)->AddInstance(FTransform(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0), V3((A + B) * 0.5f, 1.f), FVector(D.Size() / 100.f, Width / 100.f, 0.04f)) * GetActorTransform().Inverse(), false);
}

void AOWWorldMap::Glow(UStaticMesh* Mesh, const FLinearColor& Emissive)
{
	if (!Mesh) return;
	if (UMaterialInstanceDynamic* MID = Pool(Mesh, 0)->CreateDynamicMaterialInstance(0))
	{
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
	}
}

void AOWWorldMap::PutCottage(const FVector& P, float Yaw, float Size, FRandomStream& R)
{
	// Timber-framed cottage from tinted primitives: stone footing, plaster, beams, steep roof, chimney.
	const FRotator Rot(0, Yaw, 0);
	auto At = [&](float X, float Y, float Z) { return P + Rot.RotateVector(FVector(X, Y, Z) * Size); };
	const FLinearColor Plaster = FMath::Lerp(TD::Hex(0xE9DCC0), TD::Hex(0xD8C7A4), R.FRand());
	const FLinearColor Beam = TD::Hex(0x5A3B22);
	const FLinearColor Roof = R.FRand() < 0.5f ? FMath::Lerp(TD::Hex(0x9A3B2C), TD::Hex(0x7E2E24), R.FRand()) : FMath::Lerp(TD::Hex(0x6E5A3C), TD::Hex(0x8A6A3E), R.FRand());
	const FVector S3(Size);
	PutTinted(TD::Cube(), At(0, 0, 12), Rot, FVector(2.35f, 1.75f, 0.24f) * S3, TD::Hex(0x8C857A));
	PutTinted(TD::Cube(), At(0, 0, 70), Rot, FVector(2.2f, 1.6f, 1.0f) * S3, Plaster);
	for (int32 i = -1; i <= 1; ++i)
	{
		PutTinted(TD::Cube(), At(i * 105.f, 0, 70), Rot, FVector(0.1f, 1.64f, 1.02f) * S3, Beam);
	}
	PutTinted(TD::Cube(), At(0, 0, 122), Rot, FVector(2.26f, 1.66f, 0.08f) * S3, Beam);
	PutTinted(TD::Cube(), At(0, 0, 70), Rot, FVector(2.24f, 0.08f, 1.0f) * S3 * FVector(1, 1, 1), Beam * 0.9f);
	// Roof: two slabs meeting at the ridge, with eaves overhang.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		PutTinted(TD::Cube(), At(0, Side * 48.f, 160), FRotator(0, Yaw, Side * -40.f), FVector(2.6f, 1.25f, 0.12f) * S3, Roof * (Side > 0 ? 1.f : 0.85f));
	}
	PutTinted(TD::Cube(), At(0, 0, 200), Rot, FVector(2.6f, 0.16f, 0.12f) * S3, Roof * 0.7f);
	// Gables.
	for (int32 End = -1; End <= 1; End += 2)
	{
		PutTinted(TD::Cube(), At(End * 108.f, 0, 150), FRotator(45, Yaw + 90.f, 0) + FRotator(0, 0, 0), FVector(0.04f, 0.0f, 0.0f) + FVector(0.85f, 0.06f, 0.85f) * S3, Plaster * 0.96f);
	}
	PutTinted(TD::Cube(), At(-60, 82, 48), Rot, FVector(0.36f, 0.05f, 0.7f) * S3, TD::Hex(0x4A3020));
	PutTinted(TD::Cube(), At(40, 82, 80), Rot, FVector(0.3f, 0.05f, 0.26f) * S3, TD::Hex(0xFFC861), 2.5f);
	PutTinted(TD::Cube(), At(40, -82, 80), Rot, FVector(0.3f, 0.05f, 0.26f) * S3, TD::Hex(0xFFC861), 2.5f);
	PutTinted(TD::Cube(), At(70, -30, 200), Rot, FVector(0.3f, 0.3f, 0.9f) * S3, TD::Hex(0x7A746A));
	if (R.FRand() < 0.6f) PutArt(TEXT("NatureKit"), TEXT("log_stack"), At(150, -40, 0), Yaw + 90.f, 1.8f * Size, 5.f);
	if (R.FRand() < 0.5f) PutArt(TEXT("NatureKit"), TEXT("pot_large"), At(-140, 95, 0), Yaw, 1.3f * Size, 5.f);
	Block(FVector2D(P), 190.f * Size);
}

void AOWWorldMap::PutTent(const FVector& P, float Yaw, FRandomStream& R)
{
	if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("tent_detailedOpen"), TEXT("tent_detailedClosed"), TEXT("tent_smallOpen") }, R))
	{
		Put(M, P + FVector(0, 0, 5 * 2.6f), FRotator(0, Yaw, 0), FVector(2.6f));
	}
	Block(FVector2D(P), 140.f);
}

// ---- Ground ---------------------------------------------------------------------------------

void AOWWorldMap::PaintGround()
{
	// Mask A: R dirt / mud, G forest floor, B sand, A cobblestones.
	// Mask B: R asphalt, G concrete, B rift corruption.
	TArray<FColor> PxA, PxB;
	PxA.SetNumUninitialized(MaskRes * MaskRes);
	PxB.SetNumUninitialized(MaskRes * MaskRes);
	const float Cell = HalfSize * 2.f / MaskRes;
	ParallelFor(MaskRes, [&](int32 Y)
	{
		for (int32 X = 0; X < MaskRes; ++X)
		{
			const FVector2D P(-HalfSize + (X + 0.5f) * Cell, -HalfSize + (Y + 0.5f) * Cell);
			float Dirt = 0.f, Forest = 0.f, Sand = 0.f, Cobble = 0.f, Asphalt = 0.f, Conc = 0.f, Corrupt = 0.f;
			const float N1 = Fields.SampleOrganic(P), N2 = Noise(P, 0.004f), Cl = Fields.SampleClumps(P);

			for (const FOWRegion& R : Regions)
			{
				const float T = 1.f - FVector2D::Distance(P, R.Center) / R.Radius + 0.3f * N1;
				if (T <= 0.f) continue;
				const float W = Smooth01(T * 3.f);
				switch (R.Biome)
				{
				case EOWBiome::Forest: Forest = FMath::Max(Forest, W * Smooth01(0.85f - 0.6f * Cl)); break;
				case EOWBiome::Swamp:  Dirt = FMath::Max(Dirt, W * Smooth01(0.55f + 0.7f * N1)); Forest = FMath::Max(Forest, W * 0.6f); break;
				case EOWBiome::Quarry: Dirt = FMath::Max(Dirt, W * Smooth01(0.6f + 0.5f * N2)); break;
				case EOWBiome::Rift:   Dirt = FMath::Max(Dirt, W); Corrupt = FMath::Max(Corrupt, Smooth01(T * 2.f) * Smooth01(0.4f + N1)); break;
				case EOWBiome::Ruins:  Cobble = FMath::Max(Cobble, W * Smooth01(0.3f + 1.2f * N2) * Smooth01(T * 1.6f)); Dirt = FMath::Max(Dirt, W * 0.3f); break;
				case EOWBiome::Suburb: Dirt = FMath::Max(Dirt, W * Smooth01(0.2f + 0.5f * N2) * 0.6f); break; // trampled, overgrown lots
				case EOWBiome::Industrial: Dirt = FMath::Max(Dirt, W * Smooth01(0.5f + 0.6f * N2)); break;
				case EOWBiome::Home:
				case EOWBiome::Village:
				{
					const float D = FVector2D::Distance(P, R.Center);
					Cobble = FMath::Max(Cobble, Smooth01((520.f - D) / 120.f));
					Dirt = FMath::Max(Dirt, Smooth01((R.Radius * 0.75f - D) / 300.f) * (0.25f + 0.2f * N2));
					break;
				}
				default: break;
				}
			}

			for (const FOWRoad& Road : Roads)
			{
				float D = TNumericLimits<float>::Max();
				for (int32 i = 0; i + 1 < Road.Points.Num(); ++i) D = FMath::Min(D, SegDist(P, Road.Points[i], Road.Points[i + 1]));
				const float RD = D - Road.Width * 0.5f + 30.f * N2;
				if (Road.bAsphalt)
				{
					Asphalt = FMath::Max(Asphalt, Smooth01(-RD / 25.f + 0.5f));
					Dirt = FMath::Max(Dirt, Smooth01(-(RD - 60.f) / 60.f + 0.5f) * 0.7f); // crumbling shoulder
				}
				else if (Road.bPaved)
				{
					Cobble = FMath::Max(Cobble, Smooth01(-RD / 70.f + 0.5f));
					Dirt = FMath::Max(Dirt, Smooth01(-(RD - 70.f) / 90.f + 0.5f) * 0.8f);
				}
				else
				{
					Dirt = FMath::Max(Dirt, Smooth01(-RD / 70.f + 0.5f));
				}
			}
			for (const FVector& C : Concrete)
			{
				const float D = FVector2D::Distance(P, FVector2D(C.X, C.Y)) - C.Z + 60.f * N2;
				Conc = FMath::Max(Conc, Smooth01(-D / 40.f + 0.5f));
			}
			for (const FVector& C : Corruption)
			{
				const float D = FVector2D::Distance(P, FVector2D(C.X, C.Y)) / C.Z + 0.35f * N1;
				Corrupt = FMath::Max(Corrupt, Smooth01((1.f - D) * 2.5f));
			}
			// Weeds break up old asphalt and concrete.
			const float Crack = Smooth01((N2 - 0.55f) * 4.f);
			Asphalt *= 1.f - 0.6f * Crack;
			Conc *= 1.f - 0.5f * Crack;

			float Shore = RiverDistance(P) - 260.f;
			for (const FDisc& D : Lakes) Shore = FMath::Min(Shore, FVector2D::Distance(P, D.C) - D.R);
			Sand = FMath::Max(Sand, Smooth01((160.f + 60.f * N2 - Shore) / 120.f));

			PxA[Y * MaskRes + X] = FColor(uint8(Dirt * 255), uint8(Forest * 255), uint8(Sand * 255), uint8(Cobble * 255));
			PxB[Y * MaskRes + X] = FColor(uint8(Asphalt * 255), uint8(Conc * 255), uint8(Corrupt * 255), 255);
		}
	});

	auto Upload = [](TObjectPtr<UTexture2D>& Tex, const TArray<FColor>& Px)
	{
		if (!Tex)
		{
			Tex = UTexture2D::CreateTransient(MaskRes, MaskRes, PF_B8G8R8A8);
			Tex->SRGB = false;
			Tex->Filter = TF_Bilinear;
			Tex->AddressX = Tex->AddressY = TA_Clamp;
		}
		void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Px.GetData(), Px.Num() * sizeof(FColor));
		Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
		Tex->UpdateResource();
	};
	Upload(GroundMask, PxA);
	Upload(GroundMaskB, PxB);

	Ground->SetStaticMesh(TD::Plane());
	Ground->SetRelativeScale3D(FVector(HalfSize * 2.5f / 100.f, HalfSize * 2.5f / 100.f, 1.f));
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Ground->SetCollisionResponseToAllChannels(ECR_Ignore);
	Ground->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	if (UMaterialInterface* M = LoadMat(TEXT("/Game/World/Materials/M_OW_Ground.M_OW_Ground")))
	{
		GroundMID = UMaterialInstanceDynamic::Create(M, this);
		GroundMID->SetTextureParameterValue(TEXT("Mask"), GroundMask);
		GroundMID->SetTextureParameterValue(TEXT("MaskB"), GroundMaskB);
		GroundMID->SetScalarParameterValue(TEXT("MapHalfSize"), HalfSize);
		Ground->SetMaterial(0, GroundMID);
	}
	else
	{
		Ground->SetMaterial(0, TD::GroundMaterial());
	}
}

// ---- Water ----------------------------------------------------------------------------------

void AOWWorldMap::BuildWater()
{
	// Lake: overlapping ellipses for an organic outline. Swamp: scattered pools.
	FRandomStream R(Seed + 11);
	for (const FOWRegion& G : Regions)
	{
		if (G.Biome == EOWBiome::Lake)
		{
			for (int32 i = 0; i < 9; ++i)
			{
				const float A = i * 0.7f;
				const FVector2D C = G.Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * G.Radius * R.FRandRange(0.f, 0.35f);
				const float Rad = G.Radius * R.FRandRange(0.35f, 0.55f);
				PutWaterDisc(C, Rad, R.FRandRange(0, 180), R.FRandRange(1.f, 1.4f));
				Lakes.Add({ C, Rad * 0.95f });
			}
		}
		else if (G.Biome == EOWBiome::Swamp)
		{
			for (int32 i = 0; i < 26; ++i)
			{
				const FVector2D C = G.Center + FVector2D(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f)) * G.Radius * 0.75f;
				if (RoadDistance(C) < 400.f) continue;
				const float Rad = R.FRandRange(120.f, 380.f);
				PutWaterDisc(C, Rad, R.FRandRange(0, 180), R.FRandRange(1.f, 1.6f));
				Lakes.Add({ C, Rad * 0.9f });
			}
		}
	}
	for (int32 i = 0; i + 1 < River.Num(); ++i)
	{
		PutWaterStrip(River[i], River[i + 1], 520.f);
		PutWaterDisc(River[i + 1], 260.f);
	}
}

// ---- Roads ----------------------------------------------------------------------------------

void AOWWorldMap::BuildRoadsideDetails()
{
	FRandomStream R(Seed + 21);
	for (const FOWRoad& Road : Roads)
	{
		if (Road.bAsphalt) continue;
		for (int32 i = 0; i + 1 < Road.Points.Num(); ++i)
		{
			const FVector2D A = Road.Points[i], B = Road.Points[i + 1];
			const FVector2D Dir = (B - A).GetSafeNormal();
			const FVector2D Right(-Dir.Y, Dir.X);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			const float Len = FVector2D::Distance(A, B);

			// Bridges where the road crosses the river.
			for (int32 j = 0; j + 1 < River.Num(); ++j)
			{
				FVector2D X;
				if (SegIntersect(A, B, River[j], River[j + 1], X))
				{
					const float K = 1.45f;
					for (float T = -420.f; T <= 420.f; T += 104.f * K)
					{
						PutArt(TEXT("NatureKit"), TEXT("bridge_wood"), V3(X + Dir * T, 2.f), Yaw, K, 5.f);
					}
				}
			}

			for (float D = 60.f; D < Len; D += R.FRandRange(90.f, 170.f))
			{
				const FVector2D P = A + Dir * D;
				if (InWater(P, 200.f)) continue;
				for (int32 Side = -1; Side <= 1; Side += 2)
				{
					const FVector2D E = P + Right * Side * (Road.Width * 0.5f + R.FRandRange(10.f, 50.f));
					if (R.FRand() < 0.45f)
					{
						if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("stone_smallA"), TEXT("stone_smallB"), TEXT("stone_smallFlatA"), TEXT("stone_smallC") }, R))
						{
							const float K = R.FRandRange(0.9f, 1.8f);
							Put(M, V3(E, 5 * K - 3), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
						}
					}
				}
				// Fences along paved roads, away from junctions.
				if (Road.bPaved && FMath::Fmod(D, 1300.f) < 520.f && D > 400.f && D < Len - 400.f)
				{
					for (int32 Side = -1; Side <= 1; Side += 2)
					{
						const float K = 0.85f;
						const float FY = Yaw + (Side > 0 ? 180.f : 0.f);
						const FVector2D F = P + Right * Side * (Road.Width * 0.5f + 70.f) - FVector2D(FRotator(0, FY, 0).RotateVector(FVector(0, 46.5f * K, 0)));
						Put(TD::Art(TEXT("NatureKit"), TEXT("fence_simple")), V3(F, 5 * K * 1.4f), FRotator(0, FY, 0), FVector(K, K, K * 1.4f));
					}
				}
			}
		}
		// Signpost at the start of each road.
		if (Road.Points.Num() >= 2)
		{
			const FVector2D Dir = (Road.Points[1] - Road.Points[0]).GetSafeNormal();
			const FVector2D S = Road.Points[0] + Dir * 260.f + FVector2D(-Dir.Y, Dir.X) * (Road.Width * 0.5f + 60.f);
			PutArt(TEXT("NatureKit"), TEXT("sign"), V3(S), FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + 90.f, 2.6f, 5.f);
		}
	}
}

// ---- Settlements ----------------------------------------------------------------------------

void AOWWorldMap::BuildHome(const FOWRegion& G)
{
	// Starting camp. The base itself is the mobile fortress (AOWFortress), parked in the middle;
	// the camp around it is tents, workbenches, stacked materials and a palisade.
	FRandomStream R(Seed + 31);
	const FVector2D C = G.Center;
	Block(C, 1150.f); // fortress parking

	const FVector2D Fire = C + V2(-250, 1080);
	PutArt(TEXT("Survival"), TEXT("campfire-pit"), V3(Fire), 0, 3.f);
	PutArt(TEXT("Survival"), TEXT("campfire-stand"), V3(Fire), 30, 3.f);
	Block(Fire, 120.f);
	for (int32 i = 0; i < 5; ++i)
	{
		const float A = UE_PI * (0.1f + 0.2f * i);
		const FVector2D P = Fire + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 380.f;
		if (!IsFree(P, 120.f)) continue;
		PutArt(TEXT("Survival"), i % 2 ? TEXT("tent-canvas") : TEXT("tent"), V3(P), FMath::RadiansToDegrees(A) + 90.f, 3.2f);
		Block(P, 140.f);
	}
	// Workshop corner: benches, anvil, grindstone, materials.
	const FVector2D Work = C + V2(1250, 450);
	PutArt(TEXT("Survival"), TEXT("structure-canvas"), V3(Work), 0, 3.4f);
	PutArt(TEXT("Survival"), TEXT("workbench"), V3(Work + V2(-60, 0)), 90, 3.f);
	PutArt(TEXT("Survival"), TEXT("workbench-anvil"), V3(Work + V2(170, -120)), 30, 3.f);
	PutArt(TEXT("Survival"), TEXT("workbench-grind"), V3(Work + V2(170, 140)), 0, 3.f);
	Block(Work, 260.f);
	PropCluster(Work + V2(0, 360), 180.f, 10, 0, R);
	PropCluster(C + V2(-1250, 300), 260.f, 14, 0, R);
	PropCluster(Fire + V2(450, 120), 150.f, 6, 0, R);
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector2D L = C + FVector2D(FMath::Cos(i * 1.57f + 0.78f), FMath::Sin(i * 1.57f + 0.78f)) * 1350.f;
		if (IsFree(L, 40.f)) { PutArt(TEXT("Town"), TEXT("lantern"), V3(L), 0, 1.3f); Block(L, 40.f); }
	}

	// Palisade with gaps for the roads.
	for (float A = 0; A < 360.f; A += 3.4f)
	{
		const float Rad = FMath::DegreesToRadians(A);
		const FVector2D P = C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * 1680.f;
		if (RoadDistance(P) < 120.f || !IsFree(P, 10.f)) continue;
		PutArt(TEXT("Survival"), TEXT("fence-fortified"), V3(P), A + 90.f, 3.f);
	}

	// Farm fields outside the south-west.
	const FVector2D Farm = C + V2(-1500, 2200);
	for (int32 Row = 0; Row < 5; ++Row)
	{
		for (int32 Col = 0; Col < 6; ++Col)
		{
			const FVector2D P = Farm + V2(Col * 150.f, Row * 150.f);
			if (!IsFree(P, 60.f)) continue;
			PutArt(TEXT("NatureKit"), TEXT("crops_dirtDoubleRow"), V3(P, 1.f), 0, 1.5f, 5.f);
			if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("crops_wheatStageB"), TEXT("crops_cornStageD"), TEXT("crops_cornStageC"), TEXT("crops_leafsStageB") }, R))
			{
				Put(M, V3(P + V2(-30, 0), 5 * 1.5f), FRotator::ZeroRotator, FVector(1.5f));
				Put(M, V3(P + V2(35, 0), 5 * 1.5f), FRotator(0, 90, 0), FVector(1.5f));
			}
		}
	}
	PutArt(TEXT("Survival"), TEXT("fence"), V3(Farm + V2(-120, -120)), 0, 3.f);
	Block(Farm + V2(375, 300), 560.f);
	Block(C, 1700.f);
}

void AOWWorldMap::BuildVillage(const FOWRegion& G, bool bHamlet)
{
	FRandomStream R(Seed + (bHamlet ? 41 : 51));
	const FVector2D C = G.Center;
	constexpr float K = 4.2f; // KayKit hexagon buildings
	static const TCHAR* Colors[] = { TEXT("red"), TEXT("blue"), TEXT("yellow"), TEXT("green") };
	auto Building = [&](const FString& Base) { return Base + TEXT("_") + Colors[R.RandHelper(4)]; };

	PutArt(TEXT("Hexagon"), *Building(TEXT("building_well")), V3(C), 0, K * 0.8f);
	Block(C, 170.f);

	// Landmark buildings first (tavern, smith, market, church), then homes, all facing the square.
	TArray<FString> Order;
	if (!bHamlet) Order = { TEXT("building_tavern"), TEXT("building_blacksmith"), TEXT("building_market"), TEXT("building_church") };
	const int32 Homes = bHamlet ? 5 : 10;
	for (int32 i = 0; i < Homes; ++i) Order.Add(R.FRand() < 0.5f ? TEXT("building_home_A") : TEXT("building_home_B"));
	int32 Placed = 0;
	for (int32 Try = 0; Try < 160 && Placed < Order.Num(); ++Try)
	{
		const float A = R.FRandRange(0.f, UE_TWO_PI);
		const float D = R.FRandRange(650.f, G.Radius * 0.85f);
		const FVector2D P = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D;
		const bool bBig = Order[Placed] != TEXT("building_home_A") && Order[Placed] != TEXT("building_home_B");
		if (!IsFree(P, bBig ? 330.f : 260.f)) continue;
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(C.Y - P.Y, C.X - P.X)) + 90.f;
		PutArt(TEXT("Hexagon"), *Building(Order[Placed]), V3(P), Yaw, K);
		Block(P, bBig ? 330.f : 260.f);
		const FVector2D Front = P + (C - P).GetSafeNormal() * (bBig ? 330.f : 270.f);
		if (Order[Placed] == TEXT("building_tavern"))
		{
			for (FOWPlace& Pl : Places) if (Pl.Role == TEXT("Innkeeper")) Pl.Location = Front;
			PutArt(TEXT("Town"), TEXT("banner-red"), V3(Front + V2(80, 0)), Yaw, 1.4f);
			PutArt(TEXT("Town"), TEXT("stall-bench"), V3(Front + V2(-120, 40)), Yaw, 1.4f);
		}
		if (Order[Placed] == TEXT("building_blacksmith"))
		{
			for (FOWPlace& Pl : Places) if (Pl.Role == TEXT("Blacksmith")) Pl.Location = Front;
			PutArt(TEXT("Survival"), TEXT("workbench-anvil"), V3(Front), Yaw, 3.f);
		}
		// Clutter beside each building.
		PropCluster(P + (P - C).GetSafeNormal().GetRotated(90.f) * 260.f, 110.f, bBig ? 6 : 3, 1, R);
		if (R.FRand() < 0.6f) PutArt(TEXT("Town"), TEXT("lantern"), V3(Front + (C - P).GetSafeNormal().GetRotated(90.f) * 150.f), 0, 1.2f);
		++Placed;
	}

	if (!bHamlet)
	{
		// Market stalls around the square, hedges and fences at the edge.
		for (int32 i = 0; i < 4; ++i)
		{
			const float A = i * UE_HALF_PI + 0.4f;
			const FVector2D P = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 380.f;
			if (!IsFree(P, 90.f)) continue;
			PutArt(TEXT("Town"), i % 2 ? TEXT("stall-red") : TEXT("stall-green"), V3(P), FMath::RadiansToDegrees(A) - 90.f, 1.5f);
			PropCluster(P + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 120.f, 70.f, 3, 1, R);
			Block(P, 110.f);
		}
		for (float A = 0; A < 360.f; A += 6.f)
		{
			const float Rad = FMath::DegreesToRadians(A);
			const FVector2D P = C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * G.Radius * 0.95f;
			if (RoadDistance(P) < 150.f || !IsFree(P, 20.f) || Fields.SampleOrganic(P) < -0.2f) continue;
			PutArt(TEXT("Town"), R.FRand() < 0.85f ? TEXT("fence") : TEXT("fence-broken"), V3(P), A + 90.f, 1.6f);
		}
	}
	else
	{
		const FOWRegion* Lake = Regions.FindByPredicate([](const FOWRegion& X) { return X.Biome == EOWBiome::Lake; });
		if (Lake)
		{
			const FVector2D Dir = (Lake->Center - C).GetSafeNormal();
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			FVector2D Start = C;
			for (float T = 0; T < 4000.f; T += 80.f) { if (InWater(C + Dir * T, 0.f)) { Start = C + Dir * (T - 150.f); break; } }
			for (int32 i = 0; i < 7; ++i) PutArt(TEXT("NatureKit"), TEXT("bridge_wood"), V3(Start + Dir * (i * 130.f), 3.f), Yaw, 1.25f, 5.f);
			for (int32 i = 0; i < 3; ++i) PutArt(TEXT("NatureKit"), TEXT("canoe"), V3(Start + Dir * (300.f + i * 220.f) + FVector2D(-Dir.Y, Dir.X) * 170.f, 4.f), Yaw + R.FRandRange(-15, 15), 1.9f, 5.f);
			PutArt(TEXT("Survival"), TEXT("campfire-fishing-stand"), V3(Start - Dir * 120.f), Yaw, 3.f);
			PutArt(TEXT("Survival"), TEXT("fish-large"), V3(Start - Dir * 200.f + FVector2D(-Dir.Y, Dir.X) * 60.f, 2.f), 30, 3.f);
		}
	}
	Block(C, 300.f);
}

void AOWWorldMap::BuildRuins(const FOWRegion& G)
{
	FRandomStream R(Seed + 61);
	const FVector2D C = G.Center;
	constexpr float K = 1.9f;
	const float Half = 700.f;
	// Outline of a fallen keep: walls with gaps, broken corner towers.
	for (int32 Side = 0; Side < 4; ++Side)
	{
		for (int32 i = -3; i <= 3; ++i)
		{
			if (R.FRand() < 0.35f) continue;
			const float T = i * 100.f * K;
			FVector2D P; float Yaw;
			switch (Side)
			{
			case 0: P = C + V2(T, -Half); Yaw = 0; break;
			case 1: P = C + V2(T, Half); Yaw = 0; break;
			case 2: P = C + V2(-Half, T); Yaw = 90; break;
			default: P = C + V2(Half, T); Yaw = 90; break;
			}
			const TCHAR* N = R.FRand() < 0.5f ? TEXT("wall-half") : (R.FRand() < 0.5f ? TEXT("wall") : TEXT("wall-pillar"));
			PutArt(TEXT("CastleKit"), N, V3(P), Yaw + (R.FRand() < 0.2f ? R.FRandRange(-8, 8) : 0), K);
			Block(P, 110.f);
		}
	}
	for (int32 Cx = -1; Cx <= 1; Cx += 2) for (int32 Cy = -1; Cy <= 1; Cy += 2)
	{
		const FVector2D P = C + V2(Cx * Half, Cy * Half);
		PutArt(TEXT("CastleKit"), R.FRand() < 0.5f ? TEXT("tower-base") : TEXT("wall-corner-half-tower"), V3(P), R.FRandRange(0, 4) * 90.f, K);
		Block(P, 160.f);
	}
	// Courtyard rubble, toppled columns and wrecked siege engines.
	for (int32 i = 0; i < 14; ++i)
	{
		const FVector2D P = C + V2(R.FRandRange(-Half * 0.8f, Half * 0.8f), R.FRandRange(-Half * 0.8f, Half * 0.8f));
		if (!IsFree(P, 80.f)) continue;
		const float Roll = R.FRand();
		if (Roll < 0.35f) PutArt(TEXT("NatureKit"), TEXT("statue_columnDamaged"), V3(P), R.FRandRange(0, 360), 2.4f, 5.f);
		else if (Roll < 0.6f) PutArt(TEXT("NatureKit"), R.FRand() < 0.5f ? TEXT("stone_largeC") : TEXT("stone_largeE"), V3(P), R.FRandRange(0, 360), 1.6f, 5.f);
		else if (Roll < 0.75f) PutArt(TEXT("CastleKit"), TEXT("stairs-stone"), V3(P), R.FRandRange(0, 4) * 90.f, K);
		else PutArt(TEXT("NatureKit"), TEXT("statue_head"), V3(P), R.FRandRange(0, 360), 2.2f, 5.f);
		Block(P, 90.f);
	}
	for (const TCHAR* N : { TEXT("siege-catapult-demolished"), TEXT("siege-tower-demolished"), TEXT("siege-ram-demolished") })
	{
		const FVector2D P = C + FVector2D(FMath::Cos(R.FRandRange(0, UE_TWO_PI)), FMath::Sin(R.FRandRange(0, UE_TWO_PI))) * R.FRandRange(Half + 300.f, G.Radius * 0.8f);
		if (!IsFree(P, 200.f)) continue;
		PutArt(TEXT("CastleKit"), N, V3(P), R.FRandRange(0, 360), 1.7f);
		Block(P, 220.f);
	}
}

void AOWWorldMap::BuildQuarry(const FOWRegion& G)
{
	FRandomStream R(Seed + 71);
	const FVector2D C = G.Center + V2(0, -300);
	// A horseshoe of cliffs opening south toward the road.
	for (float A = 200.f; A <= 340.f + 180.f; A += 7.f)
	{
		const float Rad = FMath::DegreesToRadians(A);
		const FVector2D P = C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * (1050.f + R.FRandRange(-60.f, 60.f));
		if (RoadDistance(P) < 200.f) continue;
		const float K = R.FRandRange(2.0f, 2.8f);
		const float Yaw = A + 90.f + R.FRandRange(-10, 10);
		PutArt(TEXT("NatureKit"), TEXT("cliff_block_stone"), V3(P), Yaw, K, 5.f);
		if (R.FRand() < 0.55f) PutArt(TEXT("NatureKit"), TEXT("cliff_blockHalf_stone"), V3(P + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * 60.f, 95.f * K), Yaw, K * 0.9f, 5.f);
		Block(P, 140.f);
	}
	// Pit floor: boulders, ore crystals, scaffolds and timber.
	UStaticMesh* Ore = TD::Art(TEXT("TowerKit"), TEXT("detail-crystal"));
	for (int32 i = 0; i < 24; ++i)
	{
		const FVector2D P = C + V2(R.FRandRange(-800, 800), R.FRandRange(-800, 500));
		if (!IsFree(P, 90.f)) continue;
		const float Roll = R.FRand();
		if (Roll < 0.55f) PutArt(TEXT("NatureKit"), R.FRand() < 0.5f ? TEXT("stone_largeA") : TEXT("stone_largeD"), V3(P), R.FRandRange(0, 360), R.FRandRange(1.5f, 2.6f), 5.f);
		else if (Roll < 0.75f && Ore) Put(Ore, V3(P), FRotator(0, R.FRandRange(0, 360), 0), FVector(R.FRandRange(1.6f, 2.4f)));
		else if (Roll < 0.88f) PutArt(TEXT("TowerKit"), TEXT("wood-structure-high"), V3(P), R.FRandRange(0, 4) * 90.f, 1.8f);
		else PutArt(TEXT("NatureKit"), TEXT("log_stack"), V3(P), R.FRandRange(0, 360), 2.f, 5.f);
		Block(P, 100.f);
	}
	Glow(Ore, FLinearColor(0.15f, 0.6f, 1.2f));
}

void AOWWorldMap::BuildRift(const FOWRegion& G)
{
	FRandomStream R(Seed + 81);
	const FVector2D C = G.Center;
	UStaticMesh* Big = TD::Art(TEXT("TowerKit"), TEXT("detail-crystal-large"));
	Put(Big, V3(C), FRotator(0, 15, 0), FVector(6.5f));
	for (int32 i = 0; i < 7; ++i)
	{
		const float A = i * UE_TWO_PI / 7.f;
		Put(Big, V3(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R.FRandRange(260.f, 380.f)), FRotator(R.FRandRange(-20, 20), R.FRandRange(0, 360), R.FRandRange(-20, 20)), FVector(R.FRandRange(1.8f, 3.2f)));
	}
	Glow(Big, FLinearColor(1.8f, 0.4f, 4.f));
	for (int32 i = 0; i < 12; ++i)
	{
		const float A = i * UE_TWO_PI / 12.f;
		const FVector2D P = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 850.f;
		if (RoadDistance(P) < 150.f) continue;
		PutArt(TEXT("NatureKit"), i % 3 == 1 ? TEXT("statue_columnDamaged") : TEXT("statue_obelisk"), V3(P), FMath::RadiansToDegrees(A), i % 2 ? 3.f : 3.8f, 5.f);
	}
	Block(C, 950.f);
}

void AOWWorldMap::BuildPlaceDressing(const FOWPlace& P)
{
	FRandomStream R(Seed + GetTypeHash(P.Location.X) + 7 * GetTypeHash(P.Location.Y));
	const FVector2D C = P.Location;
	switch (P.Type)
	{
	case EOWPlaceType::Extraction:
	{
		// Waystation: a round pad with a glowing beacon crystal, banners and a campfire.
		PutArt(TEXT("TowerKit"), TEXT("spawn-round"), V3(C), 0, 4.f);
		UStaticMesh* Beacon = TD::Art(TEXT("TowerKit"), TEXT("crystal"));
		Put(Beacon, V3(C, 60), FRotator(0, 20, 0), FVector(3.f));
		Glow(Beacon, FLinearColor(0.3f, 2.5f, 1.4f));
		for (int32 S = -1; S <= 1; S += 2) PutArt(TEXT("CastleKit"), TEXT("flag-banner-long"), V3(C + V2(S * 230.f, -150.f)), 0, 1.4f);
		PutArt(TEXT("NatureKit"), TEXT("campfire_stones"), V3(C + V2(260, 160)), 0, 2.2f, 5.f);
		PutTent(V3(C + V2(-300, 220)), 30, R);
		Block(C, P.Radius);
		break;
	}
	case EOWPlaceType::BanditCamp:
	{
		PutArt(TEXT("NatureKit"), TEXT("campfire_logs"), V3(C), 0, 2.6f, 5.f);
		for (int32 i = 0; i < 5; ++i)
		{
			const float A = i * UE_TWO_PI / 5.f + 0.3f;
			const FVector2D T = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 330.f;
			if (IsFree(T, 120.f)) { PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("tent-canvas") : TEXT("tent"), V3(T), FMath::RadiansToDegrees(A) + 90.f, 3.2f); Block(T, 140.f); }
		}
		PropCluster(C + V2(-120, -60), 200.f, 10, 0, R);
		// Rough palisade arcs.
		for (float A = 0; A < 360.f; A += 9.f)
		{
			if (FMath::Fmod(A + 30.f, 120.f) < 30.f) continue;
			const float Rad = FMath::DegreesToRadians(A);
			const FVector2D F = C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * P.Radius * 0.85f;
			if (RoadDistance(F) < 60.f || InWater(F)) continue;
			PutArt(TEXT("NatureKit"), TEXT("fence_planks"), V3(F, 5.f), A + 90.f, 1.1f);
		}
		PutArt(TEXT("NatureKit"), TEXT("log_stackLarge"), V3(C + V2(120, -200)), 30, 2.f, 5.f);
		PutArt(TEXT("CastleKit"), TEXT("flag-pennant"), V3(C + V2(-150, 120)), 0, 2.f);
		Block(C, P.Radius);
		break;
	}
	case EOWPlaceType::MonsterLair:
		if (P.Role == TEXT("Rift")) break;
		if (P.Role == TEXT("Crack"))
		{
			// A rift torn open in the modern world: scorched ground, jagged glowing crystals, toppled junk.
			Corruption.Add(FVector(C.X, C.Y, P.Radius * 1.6f));
			UStaticMesh* Shard = TD::Art(TEXT("TowerKit"), TEXT("detail-crystal-large"));
			Put(Shard, V3(C), FRotator(0, 20, 0), FVector(3.6f));
			for (int32 i = 0; i < 5; ++i)
			{
				const float A = i * UE_TWO_PI / 5.f;
				Put(Shard, V3(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R.FRandRange(150.f, 260.f)), FRotator(R.FRandRange(-25, 25), R.FRandRange(0, 360), R.FRandRange(-25, 25)), FVector(R.FRandRange(1.2f, 2.f)));
			}
			Glow(Shard, FLinearColor(1.8f, 0.4f, 4.f));
			PropCluster(C + V2(260, 160), 160.f, 5, 2, R);
			Block(C, P.Radius);
			break;
		}
		for (int32 i = 0; i < 9; ++i)
		{
			const float A = i * UE_TWO_PI / 9.f;
			PutArt(TEXT("NatureKit"), R.FRand() < 0.5f ? TEXT("stone_tallB") : TEXT("stone_tallC"), V3(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * P.Radius * 0.7f), R.FRandRange(0, 360), R.FRandRange(1.6f, 2.4f), 5.f);
		}
		PutArt(TEXT("NatureKit"), TEXT("statue_head"), V3(C), 180, 3.2f, 5.f);
		for (int32 i = 0; i < 10; ++i) PutArt(TEXT("NatureKit"), TEXT("mushroom_redGroup"), V3(C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * P.Radius * 0.6f), R.FRandRange(0, 360), 2.f, 5.f);
		Block(C, P.Radius);
		break;
	case EOWPlaceType::Resource:
		if (P.Role == TEXT("GasStation"))
		{
			Concrete.Add(FVector(C.X, C.Y, P.Radius));
			PutArt(TEXT("Commercial"), TEXT("building-d"), V3(C + V2(0, 280)), 0, 4.6f);
			// Canopy on four posts over two pump islands.
			const FVector2D Can = C + V2(0, -180);
			PutTinted(TD::Cube(), V3(Can, 320.f), FRotator::ZeroRotator, FVector(6.2f, 3.2f, 0.25f), TD::Hex(0xD8D2C4));
			PutTinted(TD::Cube(), V3(Can, 298.f), FRotator::ZeroRotator, FVector(6.3f, 3.3f, 0.18f), TD::Hex(0xB8352B));
			for (int32 X = -1; X <= 1; X += 2) for (int32 Y = -1; Y <= 1; Y += 2)
				PutTinted(TD::Cylinder(), V3(Can + V2(X * 260.f, Y * 120.f), 155.f), FRotator::ZeroRotator, FVector(0.2f, 0.2f, 3.1f), TD::Hex(0xCFC9BC));
			for (int32 X = -1; X <= 1; X += 2)
			{
				PutTinted(TD::Cube(), V3(Can + V2(X * 140.f, 0), 8.f), FRotator::ZeroRotator, FVector(1.6f, 0.7f, 0.16f), TD::Hex(0x9A968C));
				PutTinted(TD::Cube(), V3(Can + V2(X * 140.f, 0), 70.f), FRotator::ZeroRotator, FVector(0.45f, 0.35f, 1.1f), TD::Hex(0xC8C2B6));
				PutTinted(TD::Cube(), V3(Can + V2(X * 140.f, -18.f), 95.f), FRotator::ZeroRotator, FVector(0.3f, 0.02f, 0.25f), TD::Hex(0x7FD6FF), 1.2f);
			}
			PutArt(TEXT("Vehicles"), TEXT("sedan"), V3(Can + V2(-140, 170)), 5, 1.35f);
			PutArt(TEXT("Vehicles"), TEXT("delivery-flat"), V3(C + V2(420, -60)), 70, 1.35f);
			PropCluster(C + V2(-380, 200), 150.f, 9, 3, R);
			PropCluster(C + V2(380, 320), 120.f, 6, 2, R);
			Block(C, P.Radius);
			break;
		}
		if (P.Role == TEXT("Scrap")) break; // the works dress themselves
		if (P.Role == TEXT("Timber"))
		{
			for (int32 i = 0; i < 9; ++i) PutArt(TEXT("NatureKit"), R.FRand() < 0.5f ? TEXT("stump_round") : TEXT("stump_old"), V3(C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * P.Radius * 0.8f), R.FRandRange(0, 360), 2.2f, 5.f);
			PutArt(TEXT("NatureKit"), TEXT("log_stackLarge"), V3(C), 0, 2.4f, 5.f);
			PutArt(TEXT("NatureKit"), TEXT("log_large"), V3(C + V2(200, 80)), 70, 2.4f, 5.f);
			Block(C, P.Radius);
		}
		else if (P.Role == TEXT("Ore"))
		{
			UStaticMesh* Ore = TD::Art(TEXT("TowerKit"), TEXT("detail-crystal"));
			PutArt(TEXT("TowerKit"), TEXT("detail-rocks-large"), V3(C), 0, 3.f);
			for (int32 i = 0; i < 6; ++i) Put(Ore, V3(C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * P.Radius * 0.6f), FRotator(0, R.FRandRange(0, 360), 0), FVector(R.FRandRange(1.5f, 2.5f)));
			Block(C, P.Radius);
		}
		else if (P.Role == TEXT("Herbs"))
		{
			for (int32 i = 0; i < 26; ++i)
			{
				if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("flower_purpleA"), TEXT("flower_purpleC"), TEXT("plant_bushDetailed"), TEXT("mushroom_tanGroup"), TEXT("flower_yellowB") }, R))
				{
					const FVector2D Q = C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * P.Radius;
					if (!InWater(Q)) Put(M, V3(Q, 5 * 2.f), FRotator(0, R.FRandRange(0, 360), 0), FVector(2.f));
				}
			}
		}
		break;
	case EOWPlaceType::EventSite:
		if (P.Role == TEXT("StoneCircle"))
		{
			for (int32 i = 0; i < 10; ++i)
			{
				const float A = i * UE_TWO_PI / 10.f;
				PutArt(TEXT("NatureKit"), i % 2 ? TEXT("stone_tallA") : TEXT("stone_tallE"), V3(C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * P.Radius * 0.75f), FMath::RadiansToDegrees(A), 2.6f, 5.f);
			}
			PutArt(TEXT("NatureKit"), TEXT("statue_block"), V3(C), 0, 2.4f, 5.f);
		}
		else if (P.Role == TEXT("Shrine"))
		{
			PutArt(TEXT("NatureKit"), TEXT("statue_obelisk"), V3(C), 0, 2.4f, 5.f);
			PutArt(TEXT("NatureKit"), TEXT("campfire_bricks"), V3(C + V2(0, 120)), 0, 1.6f, 5.f);
			for (int32 i = 0; i < 8; ++i) PutArt(TEXT("NatureKit"), TEXT("flower_redB"), V3(C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * 200.f), R.FRandRange(0, 360), 2.f, 5.f);
		}
		else if (P.Role == TEXT("Wreck"))
		{
			// An overturned truck from the other world, its cargo of drums and crates spilled on the verge.
			Put(TD::Art(TEXT("Vehicles"), TEXT("truck")), V3(C, 70.f), FRotator(0, 35, 95), FVector(1.4f));
			Put(TD::Art(TEXT("Vehicles"), TEXT("debris-door")), V3(C + V2(220, 140)), FRotator(0, 70, 0), FVector(2.f));
			PropCluster(C + V2(-160, 180), 200.f, 12, 3, R);
		}
		else
		{
			// Overturned caravan: spilled pots, a collapsed tent, logs.
			PutArt(TEXT("NatureKit"), TEXT("tent_smallClosed"), V3(C), 70, 2.4f, 5.f);
			for (int32 i = 0; i < 5; ++i) PutArt(TEXT("NatureKit"), R.FRand() < 0.5f ? TEXT("pot_large") : TEXT("pot_small"), V3(C + V2(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * 240.f), R.FRandRange(0, 360), 1.7f, 5.f);
			PutArt(TEXT("NatureKit"), TEXT("log_large"), V3(C + V2(-180, 120)), 20, 2.2f, 5.f);
		}
		Block(C, P.Radius);
		break;
	case EOWPlaceType::Landmark:
		PutArt(TEXT("NatureKit"), TEXT("cliff_blockHalf_stone"), V3(C), 0, 3.f, 5.f);
		PutArt(TEXT("CastleKit"), TEXT("tower-square"), V3(C, 45 * 3.f), 0, 1.7f);
		PutArt(TEXT("CastleKit"), TEXT("tower-square-top-roof-high"), V3(C, 45 * 3.f + 131 * 1.7f), 0, 1.7f);
		Block(C, P.Radius);
		break;
	default:
		break;
	}
}

// ---- Wilderness -----------------------------------------------------------------------------

void AOWWorldMap::BuildBorder()
{
	// Cliffs wall the playable square; dense pines beyond so the edge never shows.
	FRandomStream R(Seed + 91);
	const float E = HalfSize - 350.f;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		for (float T = -HalfSize - 600.f; T <= HalfSize + 600.f; T += 190.f)
		{
			FVector2D P; float Yaw;
			switch (Side)
			{
			case 0: P = V2(T, -E); Yaw = 0; break;
			case 1: P = V2(T, E); Yaw = 180; break;
			case 2: P = V2(-E, T); Yaw = 90; break;
			default: P = V2(E, T); Yaw = 270; break;
			}
			if (RoadDistance(P) < 300.f || InWater(P, 100.f)) continue; // exits stay open
			P += FVector2D(R.FRandRange(-40.f, 40.f), R.FRandRange(-40.f, 40.f));
			const float K = R.FRandRange(2.2f, 3.2f);
			PutArt(TEXT("NatureKit"), TEXT("cliff_block_stone"), V3(P), Yaw + R.FRandRange(-12, 12), K, 5.f);
			if (R.FRand() < 0.6f) PutArt(TEXT("NatureKit"), TEXT("cliff_blockHalf_stone"), V3(P, 95.f * K - 10.f), Yaw + R.FRandRange(-20, 20), K * 0.85f, 5.f);
		}
	}
	for (int32 i = 0; i < 9000; ++i)
	{
		const FVector2D P(R.FRandRange(-HalfSize - 2400.f, HalfSize + 2400.f), R.FRandRange(-HalfSize - 2400.f, HalfSize + 2400.f));
		if (FMath::Abs(P.X) < HalfSize - 150.f && FMath::Abs(P.Y) < HalfSize - 150.f) continue;
		if (RoadDistance(P) < 250.f) continue;
		if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("tree_pineTallA"), TEXT("tree_pineTallB"), TEXT("tree_pineDefaultA"), TEXT("tree_pineRoundC"), TEXT("tree_pineTallD") }, R))
		{
			const float K = R.FRandRange(1.8f, 2.6f);
			Put(M, V3(P, 5 * K), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
		}
	}
}

void AOWWorldMap::ScatterNature()
{
	// KayKit Forest models first (softer, richer shading), Kenney nature for flowers, crops and odd props.
	FRandomStream R(Seed + 101);
	auto Tree = [&](bool bDark) -> UStaticMesh*
	{
		return bDark ? Pick(TEXT("Forest"), { TEXT("Tree_1_A_Color1"), TEXT("Tree_1_B_Color1"), TEXT("Tree_1_C_Color1"), TEXT("Tree_4_A_Color1"), TEXT("Tree_4_B_Color1"), TEXT("Tree_4_C_Color1") }, R)
		             : Pick(TEXT("Forest"), { TEXT("Tree_2_A_Color1"), TEXT("Tree_2_B_Color1"), TEXT("Tree_2_C_Color1"), TEXT("Tree_2_D_Color1"), TEXT("Tree_3_A_Color1"), TEXT("Tree_3_B_Color1"), TEXT("Tree_3_C_Color1") }, R);
	};
	auto Bush = [&]() { return Pick(TEXT("Forest"), { TEXT("Bush_1_A_Color1"), TEXT("Bush_1_C_Color1"), TEXT("Bush_1_E_Color1"), TEXT("Bush_2_A_Color1"), TEXT("Bush_2_C_Color1"), TEXT("Bush_3_A_Color1"), TEXT("Bush_4_A_Color1"), TEXT("Bush_4_C_Color1") }, R); };
	auto Rock = [&]() { return Pick(TEXT("Forest"), { TEXT("Rock_1_A_Color1"), TEXT("Rock_1_D_Color1"), TEXT("Rock_1_G_Color1"), TEXT("Rock_2_A_Color1"), TEXT("Rock_2_C_Color1"), TEXT("Rock_3_A_Color1"), TEXT("Rock_3_E_Color1"), TEXT("Rock_3_J_Color1") }, R); };
	auto Grass = [&]() { return Pick(TEXT("Forest"), { TEXT("Grass_1_A_Color1"), TEXT("Grass_1_B_Color1"), TEXT("Grass_1_C_Color1"), TEXT("Grass_2_A_Color1"), TEXT("Grass_2_B_Color1"), TEXT("Grass_2_C_Color1"), TEXT("Grass_2_D_Color1") }, R); };
	auto Flower = [&]() { return Pick(TEXT("NatureKit"), { TEXT("flower_redA"), TEXT("flower_redC"), TEXT("flower_yellowA"), TEXT("flower_yellowC"), TEXT("flower_purpleA"), TEXT("flower_purpleB") }, R); };
	auto Forage = [&]() { return Pick(TEXT("NatureKit"), { TEXT("mushroom_redGroup"), TEXT("mushroom_tanGroup"), TEXT("stump_round"), TEXT("stump_old"), TEXT("log"), TEXT("log_large") }, R); };
	auto Bare = [&]() { return Pick(TEXT("Forest"), { TEXT("Tree_Bare_1_A_Color1"), TEXT("Tree_Bare_1_B_Color1"), TEXT("Tree_Bare_1_C_Color1"), TEXT("Tree_Bare_2_A_Color1"), TEXT("Tree_Bare_2_B_Color1") }, R); };

	struct FPick { UStaticMesh* M; double K; double Radius; double Lift; };
	// KayKit models range from 27 to 500 units; scale each to a target footprint instead of a fixed factor.
	auto Fit = [](UStaticMesh* M, double Target) -> double
	{
		if (!M) return 1.0;
		const FBox B = M->GetBoundingBox();
		return Target / FMath::Max(10.0, FMath::Max(B.Max.X - B.Min.X, B.Max.Y - B.Min.Y));
	};
	auto FitH = [](UStaticMesh* M, double Target) -> double
	{
		if (!M) return 1.0;
		const FBox B = M->GetBoundingBox();
		return Target / FMath::Max(10.0, B.Max.Z - B.Min.Z);
	};
	const int32 Samples = 60000;
	for (int32 i = 0; i < Samples; ++i)
	{
		const FVector2D P(R.FRandRange(-HalfSize + 300.f, HalfSize - 300.f), R.FRandRange(-HalfSize + 300.f, HalfSize - 300.f));
		float W = 0.f;
		const FOWRegion* Reg = RegionAt(P, &W);
		const EOWBiome B = (Reg && W > 0.f) ? Reg->Biome : EOWBiome::Meadow;
		const float Roll = R.FRand();
		const float Org = Fields.SampleOrganic(P);   // meadows thicken and thin out in organic patches
		const float Clump = Fields.SampleClumps(P);  // groves cluster round cellular centres
		FPick Pk{ nullptr, 1.f, 30.f, 0.f };

		switch (B)
		{
		case EOWBiome::Forest:
			if (Clump < -0.1f && Roll < 0.25f) { UStaticMesh* M = Tree(R.FRand() < 0.6f); Pk = { M, Fit(M, R.FRandRange(280.0, 400.0)), 90.f, 0.f }; }
			else if (Roll < 0.6f) { UStaticMesh* M = Bush(); Pk = { M, Fit(M, R.FRandRange(80.0, 150.0)), 50.f, 0.f }; }
			else if (Roll < 0.66f) Pk = { Forage(), R.FRandRange(1.8f, 2.6f), 40.f, 5.f };
			else if (Roll < 0.7f) { UStaticMesh* M = Rock(); Pk = { M, Fit(M, R.FRandRange(60.0, 180.0)), 60.f, 0.f }; }
			else { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 12.f, 0.f }; }
			break;
		case EOWBiome::Swamp:
			if (Roll < 0.1f) { UStaticMesh* M = Bare(); Pk = { M, FitH(M, R.FRandRange(300.0, 420.0)), 70.f, 0.f }; }
			else if (Roll < 0.4f) Pk = { Pick(TEXT("NatureKit"), { TEXT("plant_flatTall"), TEXT("grass_leafsLarge"), TEXT("plant_flatShort") }, R), R.FRandRange(1.8f, 2.8f), 15.f, 5.f };
			else if (Roll < 0.52f) Pk = { Forage(), R.FRandRange(1.8f, 2.6f), 40.f, 5.f };
			else if (Roll < 0.7f) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 12.f, 0.f }; }
			break;
		case EOWBiome::Quarry:
			if (Roll < 0.2f) { UStaticMesh* M = Rock(); Pk = { M, Fit(M, R.FRandRange(60.0, 180.0)), 80.f, 0.f }; }
			else if (Roll < 0.3f) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 12.f, 0.f }; }
			break;
		case EOWBiome::Rift:
			if (Roll < 0.08f) { UStaticMesh* M = Bare(); Pk = { M, FitH(M, R.FRandRange(300.0, 420.0)), 70.f, 0.f }; }
			else if (Roll < 0.2f) { UStaticMesh* M = Rock(); Pk = { M, Fit(M, R.FRandRange(60.0, 180.0)), 70.f, 0.f }; }
			break;
		case EOWBiome::Suburb:
		case EOWBiome::Industrial:
			// Weeds through the cracks, the odd tree that took over a lot.
			if (Roll < 0.008f) { UStaticMesh* M = Tree(false); Pk = { M, Fit(M, R.FRandRange(300.0, 420.0)), 90.f, 0.f }; }
			else if (Roll < 0.12f) { UStaticMesh* M = Bush(); Pk = { M, Fit(M, R.FRandRange(80.0, 150.0)), 40.f, 0.f }; }
			else if (Roll < 0.45f) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 10.f, 0.f }; }
			break;
		case EOWBiome::Home:
		case EOWBiome::Village:
			if (Roll < 0.1f) Pk = { Flower(), R.FRandRange(1.6f, 2.4f), 12.f, 5.f };
			else if (Roll < 0.3f) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 10.f, 0.f }; }
			break;
		case EOWBiome::Ruins:
			if (Roll < 0.06f) { UStaticMesh* M = Tree(false); Pk = { M, Fit(M, R.FRandRange(300.0, 420.0)), 90.f, 0.f }; }
			else if (Roll < 0.18f) { UStaticMesh* M = Bush(); Pk = { M, Fit(M, R.FRandRange(80.0, 150.0)), 50.f, 0.f }; }
			else if (Roll < 0.24f) { UStaticMesh* M = Rock(); Pk = { M, Fit(M, R.FRandRange(60.0, 180.0)), 60.f, 0.f }; }
			else if (Roll < 0.55f) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 12.f, 0.f }; }
			break;
		default: // meadow and lake shores
		{
			const float Dense = Smooth01(0.5f + Org);
			if (Clump < -0.72f && Roll < 0.05f) { UStaticMesh* M = Tree(R.FRand() < 0.3f); Pk = { M, Fit(M, R.FRandRange(280.0, 400.0)), 90.f, 0.f }; } // copses
			else if (Roll < 0.035f * Dense + 0.01f) { UStaticMesh* M = Bush(); Pk = { M, Fit(M, R.FRandRange(80.0, 150.0)), 50.f, 0.f }; }
			else if (Roll < 0.2f) Pk = { Flower(), R.FRandRange(1.6f, 2.4f), 12.f, 5.f };
			else if (Roll < 0.22f) { UStaticMesh* M = Rock(); Pk = { M, Fit(M, R.FRandRange(60.0, 180.0)), 50.f, 0.f }; }
			else if (Roll < 0.3f + 0.4f * Dense) { UStaticMesh* M = Grass(); Pk = { M, FitH(M, R.FRandRange(50.0, 90.0)), 10.f, 0.f }; }
			if (InWater(P, 200.f) && R.FRand() < 0.6f) Pk = { Pick(TEXT("NatureKit"), { TEXT("plant_flatTall"), TEXT("grass_leafsLarge") }, R), 2.4f, 10.f, 5.f };
			break;
		}
		}
		if (!Pk.M || !IsFree(P, Pk.Radius * 0.6f)) continue;
		Put(Pk.M, V3(P, Pk.Lift * Pk.K - 2.f), FRotator(0, R.FRandRange(0, 360), 0), FVector(Pk.K));
		if (Pk.Radius >= 40.f) Block(P, Pk.Radius * 0.6f);
	}

	// Dense forest pass: groves around FastNoise2 cellular centres, clearings where the warped field dips.
	for (const FOWRegion& G : Regions)
	{
		if (G.Biome != EOWBiome::Forest) continue;
		const int32 N = int32(UE_PI * G.Radius * G.Radius / (200.f * 200.f));
		for (int32 i = 0; i < N; ++i)
		{
			const FVector2D P = G.Center + FVector2D(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f)) * G.Radius;
			float W = 0.f;
			const FOWRegion* Reg = RegionAt(P, &W);
			if (Reg != &G || W < 0.05f) continue;
			if (Fields.SampleOrganic(P) < -0.45f || Fields.SampleClumps(P) > 0.55f) continue;
			UStaticMesh* M = Tree(R.FRand() < 0.65f);
			const float K = Fit(M, R.FRandRange(280.0, 420.0));
			if (!M || !IsFree(P, 70.f)) continue;
			Put(M, V3(P), FRotator(0, R.FRandRange(0, 360), 0), FVector(K));
			Block(P, 70.f);
		}
	}

	// Lily pads on still water.
	for (const FDisc& D : Lakes)
	{
		for (int32 i = 0; i < FMath::Max(1, int32(D.R / 120.f)); ++i)
		{
			const FVector2D P = D.C + FVector2D(R.FRandRange(-1, 1), R.FRandRange(-1, 1)) * D.R * 0.8f;
			if (FVector2D::Distance(P, D.C) > D.R * 0.85f) continue;
			if (UStaticMesh* M = Pick(TEXT("NatureKit"), { TEXT("lily_large"), TEXT("lily_small") }, R)) Put(M, V3(P, 4.f), FRotator(0, R.FRandRange(0, 360), 0), FVector(2.2f));
		}
	}
}

void AOWWorldMap::BuildAsphaltDetails()
{
	// Lane markings, power lines, street lights, abandoned cars and road signs along the modern roads.
	FRandomStream R(Seed + 23);
	UStaticMesh* Pole = TD::Art(TEXT("Roads"), TEXT("electricity-pole"));
	UStaticMesh* Light = TD::Art(TEXT("Roads"), TEXT("light-curved"));
	for (const FOWRoad& Road : Roads)
	{
		if (!Road.bAsphalt) continue;
		const bool bHighway = Road.Width > 350.f;
		for (int32 i = 0; i + 1 < Road.Points.Num(); ++i)
		{
			const FVector2D A = Road.Points[i], B = Road.Points[i + 1];
			const FVector2D Dir = (B - A).GetSafeNormal(), Right(-Dir.Y, Dir.X);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			const float Len = FVector2D::Distance(A, B);

			// Concrete bridge where the highway crosses the river.
			for (int32 j = 0; j + 1 < River.Num(); ++j)
			{
				FVector2D X;
				if (SegIntersect(A, B, River[j], River[j + 1], X))
				{
					PutTinted(TD::Cube(), V3(X, 22.f), FRotator(0, Yaw, 0), FVector(9.5f, Road.Width / 100.f + 0.4f, 0.4f), TD::Hex(0x8A8780));
					PutTinted(TD::Cube(), V3(X, 12.f), FRotator(0, Yaw, 0), FVector(9.5f, Road.Width / 100.f - 0.2f, 0.42f), TD::Hex(0x3C3C40));
					for (int32 S = -1; S <= 1; S += 2)
					{
						PutTinted(TD::Cube(), V3(X + Right * S * (Road.Width * 0.5f + 15.f), 60.f), FRotator(0, Yaw, 0), FVector(9.5f, 0.18f, 0.5f), TD::Hex(0x9C9890));
						for (int32 k = -1; k <= 1; k += 2) PutTinted(TD::Cube(), V3(X + Right * S * (Road.Width * 0.5f - 30.f) + Dir * k * 300.f, -60.f), FRotator(0, Yaw, 0), FVector(0.6f, 0.6f, 1.5f), TD::Hex(0x7E7A72));
					}
				}
			}

			for (float D = 0.f; D < Len; D += 120.f)
			{
				const FVector2D P = A + Dir * D;
				if (InWater(P, 0.f)) continue;
				// Faded dashed centre line (missing in places).
				if (FMath::Fmod(D, 240.f) < 1.f && Fields.SampleOrganic(P) > -0.35f)
				{
					PutTinted(TD::Cube(), V3(P, 1.2f), FRotator(0, Yaw, 0), FVector(0.7f, 0.08f, 0.01f), bHighway ? TD::Hex(0xD9B640) : TD::Hex(0xE6E2D6));
				}
			}
			for (float D = 200.f; D < Len - 200.f; D += bHighway ? 900.f : 700.f)
			{
				const FVector2D P = A + Dir * D;
				if (InWater(P, 300.f)) continue;
				if (bHighway && Pole)
				{
					const FVector2D Q = P + Right * (Road.Width * 0.5f + 140.f);
					Put(Pole, V3(Q), FRotator(R.FRand() < 0.15f ? R.FRandRange(-12, 12) : 0, Yaw + 90.f, 0), FVector(3.2f));
					Block(Q, 60.f);
				}
				else if (Light)
				{
					const FVector2D Q = P - Right * (Road.Width * 0.5f + 80.f);
					Put(Light, V3(Q), FRotator(0, Yaw - 90.f, 0), FVector(3.2f));
					Block(Q, 50.f);
				}
			}
			// Abandoned cars on the shoulder, some nose-down in the verge.
			for (float D = 500.f; D < Len - 300.f; D += R.FRandRange(700.f, 1600.f))
			{
				const FVector2D P = A + Dir * D + Right * R.FRandRange(-0.6f, 1.f) * Road.Width * 0.45f;
				if (InWater(P, 200.f) || !IsFree(P, 120.f)) continue;
				if (UStaticMesh* Car = Pick(TEXT("Vehicles"), { TEXT("sedan"), TEXT("suv"), TEXT("hatchback-sports"), TEXT("van"), TEXT("truck"), TEXT("taxi"), TEXT("delivery"), TEXT("police") }, R))
				{
					Put(Car, V3(P, R.FRand() < 0.3f ? -6.f : 0.f), FRotator(R.FRand() < 0.25f ? R.FRandRange(-6, 6) : 0, Yaw + 90.f + R.FRandRange(-35.f, 35.f), R.FRand() < 0.2f ? R.FRandRange(-8, 8) : 0), FVector(1.35f));
					Block(P, 220.f);
					if (R.FRand() < 0.5f) PutArt(TEXT("Roads"), TEXT("construction-cone"), V3(P + Dir * 250.f), R.FRandRange(0, 360), 4.f);
				}
			}
		}
		if (bHighway && Road.Points.Num() >= 2)
		{
			const FVector2D Dir = (Road.Points[1] - Road.Points[0]).GetSafeNormal();
			PutArt(TEXT("Roads"), TEXT("sign-highway"), V3(Road.Points[0] + Dir * 600.f + FVector2D(-Dir.Y, Dir.X) * (Road.Width * 0.5f + 120.f)), FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X)) + 90.f, 3.2f);
		}
	}
}

void AOWWorldMap::PropCluster(const FVector2D& C, float Radius, int32 Count, int32 Theme, FRandomStream& R)
{
	// Tight piles of clutter: this is what makes a place feel lived in (or looted).
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector2D P = C + FVector2D(R.FRandRange(-1.f, 1.f), R.FRandRange(-1.f, 1.f)) * Radius;
		if (!IsFree(P, 30.f)) continue;
		const float Yaw = R.FRandRange(0, 360);
		const float Roll = R.FRand();
		switch (Theme)
		{
		case 0: // camp
			if (Roll < 0.25f) PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("box-large") : TEXT("box"), V3(P), Yaw, 2.6f);
			else if (Roll < 0.45f) PutArt(TEXT("Survival"), R.FRand() < 0.6f ? TEXT("barrel") : TEXT("barrel-open"), V3(P), Yaw, 2.6f);
			else if (Roll < 0.6f) PutArt(TEXT("Resources"), R.FRand() < 0.5f ? TEXT("Wood_Planks_Stack_Medium") : TEXT("Wood_Log_Stack"), V3(P), Yaw, 1.f);
			else if (Roll < 0.7f) PutArt(TEXT("Resources"), TEXT("Stone_Bricks_Stack_Medium"), V3(P), Yaw, 1.f);
			else if (Roll < 0.8f) PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("bedroll") : TEXT("bedroll-packed"), V3(P), Yaw, 2.6f);
			else if (Roll < 0.9f) PutArt(TEXT("Resources"), TEXT("Pallet_Wood_Covered_A"), V3(P), Yaw, 0.8f);
			else PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("tool-axe") : TEXT("tool-pickaxe"), V3(P, 2.f), Yaw, 2.6f);
			break;
		case 1: // medieval village
			if (Roll < 0.3f) PutArt(TEXT("Hexagon"), TEXT("barrel"), V3(P), Yaw, 4.f);
			else if (Roll < 0.45f) PutArt(TEXT("Hexagon"), R.FRand() < 0.5f ? TEXT("bucket_water") : TEXT("bucket_empty"), V3(P), Yaw, 4.f);
			else if (Roll < 0.6f) PutArt(TEXT("Resources"), R.FRand() < 0.5f ? TEXT("Wood_Log_Stack") : TEXT("Wood_Planks_Stack_Small"), V3(P), Yaw, 1.f);
			else if (Roll < 0.72f) PutArt(TEXT("Survival"), TEXT("box-large"), V3(P), Yaw, 2.6f);
			else if (Roll < 0.82f) PutArt(TEXT("Town"), TEXT("cart"), V3(P), Yaw, 1.4f);
			else if (Roll < 0.9f) PutArt(TEXT("Hexagon"), TEXT("bucket_arrows"), V3(P), Yaw, 4.f);
			else PutArt(TEXT("Resources"), TEXT("Pallet_Wood_Covered_B"), V3(P), Yaw, 0.8f);
			break;
		case 2: // modern street junk
			if (Roll < 0.2f) PutArt(TEXT("Roads"), TEXT("dumpster"), V3(P), Yaw, 4.f);
			else if (Roll < 0.35f) PutArt(TEXT("Roads"), R.FRand() < 0.5f ? TEXT("construction-barrier") : TEXT("construction-cone"), V3(P), Yaw, 4.f);
			else if (Roll < 0.55f) PutArt(TEXT("Resources"), R.FRand() < 0.5f ? TEXT("Fuel_A_Barrel_Dirty") : TEXT("Fuel_B_Barrel"), V3(P), Yaw, 0.95f);
			else if (Roll < 0.7f) PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("box-large-open") : TEXT("box"), V3(P), Yaw, 2.6f);
			else if (Roll < 0.82f) PutArt(TEXT("Resources"), TEXT("Parts_Pile_Small"), V3(P), Yaw, 1.f);
			else if (Roll < 0.92f) PutArt(TEXT("Vehicles"), TEXT("debris-tire"), V3(P), Yaw, 2.f);
			else PutArt(TEXT("Survival"), TEXT("metal-panel-screws"), V3(P, 1.f), Yaw, 2.6f);
			break;
		default: // industrial
			if (Roll < 0.3f) PutArt(TEXT("Resources"), R.FRand() < 0.33f ? TEXT("Fuel_A_Barrels") : (R.FRand() < 0.5f ? TEXT("Fuel_B_Barrels") : TEXT("Fuel_C_Barrels")), V3(P), Yaw, 0.95f);
			else if (Roll < 0.5f) PutArt(TEXT("Resources"), R.FRand() < 0.5f ? TEXT("Pallet_Wood_Covered_A") : TEXT("Pallet_Wood"), V3(P), Yaw, 1.f);
			else if (Roll < 0.65f) PutArt(TEXT("Resources"), R.FRand() < 0.5f ? TEXT("Parts_Pile_Large") : TEXT("Parts_Pile_Medium"), V3(P), Yaw, 1.f);
			else if (Roll < 0.78f) PutArt(TEXT("Resources"), TEXT("Iron_Bars_Stack_Large"), V3(P), Yaw, 1.f);
			else if (Roll < 0.88f) PutArt(TEXT("Resources"), TEXT("Fuel_C_Jerrycan"), V3(P), Yaw, 1.f);
			else PutArt(TEXT("Survival"), TEXT("box-large"), V3(P), Yaw, 2.6f);
			break;
		}
		Block(P, 40.f);
	}
}

void AOWWorldMap::BuildSuburb(const FOWRegion& G)
{
	// Rustport: a slice of a modern suburb dropped into the medieval world. Houses line the streets,
	// cars sit where they were abandoned, and the weeds are winning.
	FRandomStream R(Seed + 111);
	constexpr float K = 4.6f;
	for (const FOWRoad& Road : Roads)
	{
		if (!Road.bAsphalt || FVector2D::Distance(Road.Points[0], G.Center) > G.Radius * 1.6f) continue;
		for (int32 i = 0; i + 1 < Road.Points.Num(); ++i)
		{
			const FVector2D A = Road.Points[i], B = Road.Points[i + 1];
			if (FVector2D::Distance((A + B) * 0.5f, G.Center) > G.Radius * 1.3f && SegDist(G.Center, A, B) > G.Radius) continue;
			const FVector2D Dir = (B - A).GetSafeNormal(), Right(-Dir.Y, Dir.X);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			for (float D = 300.f; D < FVector2D::Distance(A, B) - 300.f; D += 640.f)
			{
				for (int32 S = -1; S <= 1; S += 2)
				{
					const FVector2D P = A + Dir * D + Right * S * (Road.Width * 0.5f + 430.f);
					if (FVector2D::Distance(P, G.Center) > G.Radius || !IsFree(P, 280.f)) continue;
					// Front door toward the street.
					const float HouseYaw = Yaw + (S > 0 ? 180.f : 0.f);
					if (UStaticMesh* House = Pick(TEXT("Suburban"), { TEXT("building-type-a"), TEXT("building-type-b"), TEXT("building-type-c"), TEXT("building-type-d"), TEXT("building-type-e"), TEXT("building-type-f"), TEXT("building-type-g"), TEXT("building-type-h"), TEXT("building-type-i"), TEXT("building-type-j"), TEXT("building-type-k"), TEXT("building-type-l") }, R))
					{
						Put(House, V3(P), FRotator(0, HouseYaw, 0), FVector(K));
					}
					Block(P, 300.f);
					// Driveway, a car (or its wreck), a fence line, and junk.
					const FVector2D Drive = P - Right * S * 300.f + Dir * 240.f;
					Concrete.Add(FVector(Drive.X, Drive.Y, 120.f));
					if (R.FRand() < 0.55f)
					{
						if (UStaticMesh* Car = Pick(TEXT("Vehicles"), { TEXT("sedan"), TEXT("suv"), TEXT("hatchback-sports"), TEXT("van"), TEXT("suv-luxury"), TEXT("truck-flat") }, R))
						{
							Put(Car, V3(Drive), FRotator(0, Yaw + 90.f + R.FRandRange(-10, 10), 0), FVector(1.35f));
							Block(Drive, 160.f);
						}
					}
					for (int32 F = -2; F <= 2; ++F)
					{
						if (R.FRand() < 0.3f) continue; // gaps where the fence fell
						const FVector2D FP = P + Right * S * 330.f * -1.f + Dir * (F * 110.f) - Right * S * 0.f + Right * S * 330.f * 0.f;
						const FVector2D Edge = P - Right * S * 340.f + Dir * (F * 115.f) + Dir * 0.f;
						if (FVector2D::Distance(Edge, Drive) < 150.f || !IsFree(Edge, 10.f)) continue;
						PutArt(TEXT("Suburban"), TEXT("fence-low"), V3(Edge), Yaw, K * 0.9f);
						(void)FP;
					}
					PropCluster(P + Dir * -330.f, 140.f, R.RandRange(1, 4), 2, R);
					if (R.FRand() < 0.4f) PutArt(TEXT("Suburban"), R.FRand() < 0.5f ? TEXT("tree-large") : TEXT("tree-small"), V3(P + Dir * 360.f - Right * S * 220.f), R.FRandRange(0, 360), K * 0.8f);
				}
			}
		}
	}
	// A corner shop and a burnt-out bus stop of junk near the scavenger.
	const FVector2D Shop = G.Center + V2(-900, 450);
	if (IsFree(Shop, 300.f))
	{
		PutArt(TEXT("Commercial"), TEXT("building-c"), V3(Shop), 180, 4.6f);
		PutArt(TEXT("Commercial"), TEXT("detail-awning-wide"), V3(Shop + V2(0, -230)), 180, 4.6f);
		Concrete.Add(FVector(Shop.X, Shop.Y - 350.f, 420.f));
		Block(Shop, 330.f);
	}
	PropCluster(G.Center + V2(-450, 350), 220.f, 12, 2, R);
	PropCluster(G.Center + V2(900, -500), 250.f, 10, 2, R);
}

void AOWWorldMap::BuildIndustrial(const FOWRegion& G)
{
	// Greysmoke Works: concrete yard, factory halls round the edge, stacked containers, drums and pallets,
	// a water tower and smokestacks, fenced with scrap metal.
	FRandomStream R(Seed + 121);
	const FVector2D C = G.Center;
	constexpr float K = 4.6f;
	Concrete.Add(FVector(C.X, C.Y, 1650.f));

	for (int32 i = 0; i < 6; ++i)
	{
		const float A = i * UE_TWO_PI / 6.f + 0.35f;
		const FVector2D P = C + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 1250.f;
		if (!IsFree(P, 450.f)) continue;
		if (UStaticMesh* Hall = Pick(TEXT("Industrial"), { TEXT("building-a"), TEXT("building-b"), TEXT("building-c"), TEXT("building-d"), TEXT("building-e"), TEXT("building-f"), TEXT("building-g"), TEXT("building-h"), TEXT("building-i") }, R))
		{
			Put(Hall, V3(P), FRotator(0, FMath::RadiansToDegrees(A) + 90.f, 0), FVector(K));
		}
		Block(P, 480.f);
		PropCluster(P + (C - P).GetSafeNormal() * 520.f, 200.f, 8, 3, R);
	}
	// Container stacks in rows.
	static const TCHAR* Boxes[] = { TEXT("shipping-container-a"), TEXT("shipping-container-b"), TEXT("shipping-container-c") };
	for (int32 Row = 0; Row < 3; ++Row)
	{
		for (int32 Col = 0; Col < 4; ++Col)
		{
			const FVector2D P = C + V2(-650.f + Col * 300.f, -350.f + Row * 650.f);
			if (!IsFree(P, 150.f)) continue;
			const int32 H = R.RandRange(1, 3);
			for (int32 Z = 0; Z < H; ++Z)
			{
				PutArt(TEXT("Industrial"), Boxes[R.RandHelper(3)], V3(P, Z * 35.f * 7.f), (R.FRand() < 0.15f ? R.FRandRange(-6, 6) : 0.f), 7.f);
			}
			Block(P, 170.f);
		}
	}
	PutArt(TEXT("Industrial"), TEXT("water-tower"), V3(C + V2(1100, -900)), 0, 4.5f);
	Block(C + V2(1100, -900), 220.f);
	PutArt(TEXT("Industrial"), TEXT("chimney-large"), V3(C + V2(-1300, 600)), 0, K);
	PutArt(TEXT("Industrial"), TEXT("detail-tank-large"), V3(C + V2(-1250, -200)), 0, K);
	PutArt(TEXT("Industrial"), TEXT("detail-tank"), V3(C + V2(-1000, -500)), 0, K);
	Block(C + V2(-1250, 200), 500.f);
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2D P = C + V2(R.FRandRange(-500, 600), R.FRandRange(500, 900));
		if (!IsFree(P, 200.f)) continue;
		PutArt(TEXT("Vehicles"), R.FRand() < 0.5f ? TEXT("truck") : TEXT("garbage-truck"), V3(P), R.FRandRange(0, 360), 1.4f);
		Block(P, 230.f);
	}
	PropCluster(C + V2(300, 150), 400.f, 26, 3, R);
	// Scrap-metal fence round the yard.
	for (float A = 0; A < 360.f; A += 2.6f)
	{
		const float Rad = FMath::DegreesToRadians(A);
		const FVector2D P = C + FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * 1800.f;
		if (RoadDistance(P) < 200.f || !IsFree(P, 10.f) || R.FRand() < 0.12f) continue;
		PutArt(TEXT("Survival"), R.FRand() < 0.5f ? TEXT("metal-panel") : TEXT("metal-panel-screws"), V3(P), A + 90.f + R.FRandRange(-6, 6), 3.f);
	}
}

// ---- Rebuild --------------------------------------------------------------------------------

void AOWWorldMap::Rebuild()
{
	if (Regions.Num() == 0) BuildDefaultLayout();

	for (UInstancedStaticMeshComponent* ISM : Pools) if (IsValid(ISM)) ISM->DestroyComponent();
	Pools.Reset();
	PoolByMesh.Reset();
	Blockers.Reset();
	Lakes.Reset();
	Concrete.Reset();
	Corruption.Reset();

	Fields.Generate(Seed, HalfSize, 512);   // FastNoise2 fields first: everything below samples them
	BuildWater();                            // lakes feed the shore paint and placement checks
	for (const FOWRegion& G : Regions)
	{
		switch (G.Biome)
		{
		case EOWBiome::Home:       BuildHome(G); break;
		case EOWBiome::Village:    BuildVillage(G, G.Radius < 1300.f); break;
		case EOWBiome::Ruins:      BuildRuins(G); break;
		case EOWBiome::Quarry:     BuildQuarry(G); break;
		case EOWBiome::Rift:       BuildRift(G); break;
		case EOWBiome::Suburb:     BuildSuburb(G); break;
		case EOWBiome::Industrial: BuildIndustrial(G); break;
		default: break;
		}
	}
	for (const FOWPlace& P : Places) BuildPlaceDressing(P);
	for (const FOWPlace& P : Places)
	{
		if (P.Type == EOWPlaceType::Npc && P.Role != TEXT("Innkeeper") && P.Role != TEXT("Blacksmith")) Block(P.Location, 120.f);
	}
	PaintGround();          // after the builders: they register concrete lots and corruption
	BuildRoadsideDetails();
	BuildAsphaltDetails();
	BuildBorder();
	ScatterNature();
	for (UInstancedStaticMeshComponent* ISM : Pools) ISM->MarkRenderStateDirty();
}

#undef LOCTEXT_NAMESPACE

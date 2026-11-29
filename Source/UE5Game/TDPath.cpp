#include "TDPath.h"
#include "TDTypes.h"
#include "Components/SplineComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

ATDPath::ATDPath()
{
	PrimaryActorTick.bCanEverTick = false;

	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	RootComponent = Spline;

	RoadBase = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoadBase"));
	RoadBase->SetupAttachment(Spline);
	RoadStones = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoadStones"));
	RoadStones->SetupAttachment(Spline);
	RoadPebbles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoadPebbles"));
	RoadPebbles->SetupAttachment(Spline);

	// A winding default route, left (spawn) to right (castle).
	static const FVector Pts[] = {
		{ -3600, -700, 0 }, { -2600, -900, 0 }, { -1800, -200, 0 }, { -1300, 700, 0 },
		{ -400, 900, 0 },   { 300, 100, 0 },    { 900, -800, 0 },   { 1800, -900, 0 },
		{ 2400, -100, 0 },  { 2900, 500, 0 },   { 3600, 550, 0 }
	};
	Spline->ClearSplinePoints(false);
	for (const FVector& P : Pts)
	{
		Spline->AddSplinePoint(P, ESplineCoordinateSpace::Local, false);
	}
	Spline->UpdateSpline();
}

void ATDPath::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildRoad();
}

void ATDPath::RebuildRoad()
{
	TD::SetupISM(RoadBase, TD::Cube(), false);
	TD::SetupISM(RoadStones, TD::Cube(), false);
	TD::SetupISM(RoadPebbles, TD::Sphere(), false);
	RoadBase->ClearInstances();
	RoadStones->ClearInstances();
	RoadPebbles->ClearInstances();
	// With the Poly Haven cobblestone material the base strip carries the stones itself.
	UMaterialInterface* Cobbles = TD::RoadMaterial();
	if (Cobbles) RoadBase->SetMaterial(0, Cobbles);

	FRandomStream R(Seed);
	const float Len = Spline->GetSplineLength();
	const FTransform ToLocal = GetActorTransform().Inverse();

	const FLinearColor Dirt = TD::Hex(0x7A5C3A);
	const FLinearColor StoneA = TD::Hex(0xA39377);
	const FLinearColor StoneB = TD::Hex(0x7F725E);

	// Packed-dirt base strip.
	const float Step = 50.f;
	for (float D = 0.f; D <= Len; D += Step)
	{
		const FVector P = Spline->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FRotator Rot = Spline->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World).Rotation();
		FTransform T(FRotator(0, Rot.Yaw, 0), P + FVector(0, 0, 1.5f), FVector(Step * 1.6f / 100.f, (RoadWidth + 40.f) / 100.f, 0.03f));
		TD::AddInst(RoadBase, T * ToLocal, Dirt * R.FRandRange(0.9f, 1.1f));
	}

	// Cobblestones in lanes, with gaps so the dirt shows through.
	const float StoneStep = 62.f;
	const int32 Lanes = FMath::Max(2, FMath::RoundToInt(RoadWidth / 72.f));
	for (float D = 20.f; D <= Len - 20.f; D += StoneStep)
	{
		const FVector P = Spline->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FVector Dir = Spline->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		for (int32 L = 0; L < Lanes; ++L)
		{
			if (Cobbles || R.FRand() < 0.12f) continue;
			const float Across = (L - (Lanes - 1) * 0.5f) * (RoadWidth / Lanes) + R.FRandRange(-8.f, 8.f);
			const FVector Pos = P + Right * Across + Dir * R.FRandRange(-10.f, 10.f) + FVector(0, 0, 4.f);
			const float S = R.FRandRange(0.46f, 0.6f);
			FTransform T(FRotator(0, Dir.Rotation().Yaw + R.FRandRange(-12.f, 12.f), 0), Pos, FVector(S, S * R.FRandRange(0.85f, 1.1f), 0.07f));
			const FLinearColor C = FMath::Lerp(StoneA, StoneB, R.FRand());
			TD::AddInst(RoadStones, T * ToLocal, C);
		}

		// Edge pebbles.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			if (R.FRand() < 0.55f) continue;
			const FVector Pos = P + Right * Side * (RoadWidth * 0.5f + R.FRandRange(10.f, 35.f)) + FVector(0, 0, 3.f);
			const float S = R.FRandRange(0.18f, 0.38f);
			FTransform T(FRotator(0, R.FRandRange(0.f, 360.f), 0), Pos, FVector(S * 1.3f, S, S * 0.55f));
			TD::AddInst(RoadPebbles, T * ToLocal, TD::Hex(0x8D877C) * R.FRandRange(0.8f, 1.15f));
		}
	}
}

float ATDPath::GetLength() const
{
	return Spline->GetSplineLength();
}

FVector ATDPath::GetLocationAt(float Distance) const
{
	return Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
}

FVector ATDPath::GetDirectionAt(float Distance) const
{
	return Spline->GetDirectionAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
}

FVector ATDPath::GetRightAt(float Distance) const
{
	return FVector::CrossProduct(FVector::UpVector, GetDirectionAt(Distance)).GetSafeNormal();
}

float ATDPath::DistanceToRoad(const FVector& WorldPoint) const
{
	const FVector Closest = Spline->FindLocationClosestToWorldLocation(WorldPoint, ESplineCoordinateSpace::World);
	return FVector::Dist2D(Closest, WorldPoint);
}

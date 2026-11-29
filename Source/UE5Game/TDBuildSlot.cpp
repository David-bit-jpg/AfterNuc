#include "TDBuildSlot.h"
#include "TDTypes.h"
#include "Components/InstancedStaticMeshComponent.h"

ATDBuildSlot::ATDBuildSlot()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Cylinders = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cylinders"));
	Cylinders->SetupAttachment(Root);
	Cubes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cubes"));
	Cubes->SetupAttachment(Root);
}

void ATDBuildSlot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildVisual();
}

void ATDBuildSlot::BeginPlay()
{
	Super::BeginPlay();
	if (Cylinders->GetInstanceCount() == 0)
	{
		BuildVisual();
	}
	RimIndex = 1;
}

void ATDBuildSlot::BuildVisual()
{
	TD::SetupISM(Cylinders, TD::Cylinder(), true);
	TD::SetupISM(Cubes, TD::Cube(), true);
	Cylinders->ClearInstances();
	Cubes->ClearInstances();

	// 0: packed earth disc, 1: highlight rim, 2: stone platform
	TD::AddInst(Cylinders, FTransform(FRotator::ZeroRotator, FVector(0, 0, 2), FVector(2.5f, 2.5f, 0.04f)), TD::Hex(0x6B5034));
	RimIndex = TD::AddInst(Cylinders, FTransform(FRotator::ZeroRotator, FVector(0, 0, 4), FVector(2.2f, 2.2f, 0.06f)), TD::Hex(0xD8C58E), 0.f);
	TD::AddInst(Cylinders, FTransform(FRotator::ZeroRotator, FVector(0, 0, 6), FVector(2.0f, 2.0f, 0.08f)), TD::Hex(0x8C8270));

	// Little stones around the plot and a wooden signpost.
	FRandomStream R(GetTypeHash(GetActorLocation()));
	for (int32 i = 0; i < 10; ++i)
	{
		const float A = i * 36.f + R.FRandRange(-8.f, 8.f);
		const FVector P = FRotator(0, A, 0).Vector() * 118.f + FVector(0, 0, 8);
		const float S = R.FRandRange(0.22f, 0.3f);
		TD::AddInst(Cubes, FTransform(FRotator(0, A + R.FRandRange(-10.f, 10.f), 0), P, FVector(S, S * 1.2f, 0.16f)),
			TD::Hex(0x8A8172) * R.FRandRange(0.85f, 1.1f));
	}
	TD::AddInst(Cubes, FTransform(FRotator(0, 20, 0), FVector(-70, 85, 40), FVector(0.08f, 0.08f, 0.8f)), TD::Hex(0x6E4A2A));
	TD::AddInst(Cubes, FTransform(FRotator(0, 20, 0), FVector(-70, 85, 72), FVector(0.06f, 0.5f, 0.28f)), TD::Hex(0x9B7246));

	Cylinders->MarkRenderStateDirty();
	Cubes->MarkRenderStateDirty();
}

void ATDBuildSlot::SetPlotVisible(bool bVisible)
{
	Cubes->SetVisibility(bVisible);
	// Keep the disc as the tower's footing, hide the rim when built.
	Cylinders->SetCustomDataValue(RimIndex, 3, 0.f, true);
}

void ATDBuildSlot::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float Target = !IsEmpty() ? 0.f : (bSelected ? 2.5f : (bHovered ? 1.2f : 0.15f + 0.12f * FMath::Sin(Time * 2.5f)));
	const float NewGlow = FMath::FInterpTo(Glow, Target, DeltaSeconds, 10.f);
	if (!FMath::IsNearlyEqual(NewGlow, Glow, 0.005f) && RimIndex != INDEX_NONE)
	{
		Glow = NewGlow;
		Cylinders->SetCustomDataValue(RimIndex, 3, Glow, true);
	}
}

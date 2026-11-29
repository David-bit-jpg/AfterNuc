#include "TDEffect.h"
#include "TDTypes.h"
#include "Components/StaticMeshComponent.h"

ATDEffect::ATDEffect()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
}

ATDEffect* ATDEffect::Spawn(UWorld* World, const FVector& Location, const FLinearColor& InColor, float InSize, float InDuration, int32 Debris, float InGlow)
{
	if (!World) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATDEffect* E = World->SpawnActor<ATDEffect>(Location, FRotator::ZeroRotator, P);
	if (!E) return nullptr;
	E->Color = InColor;
	E->Size = InSize;
	E->Duration = InDuration;
	E->Glow = InGlow;
	E->Core = TD::AddPart(E, E->Root, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.01f), InColor, InGlow);
	if (InSize > 1.2f && InGlow > 0.f)
	{
		// Large blasts: a smaller core plus a ring of puffs that billow up and turn to smoke.
		const int32 N = 7;
		for (int32 i = 0; i < N; ++i)
		{
			FPuff Pf;
			const float A = i * UE_TWO_PI / N + FMath::FRandRange(-0.3f, 0.3f);
			Pf.Offset = FVector(FMath::Cos(A), FMath::Sin(A), 0) * InSize * FMath::FRandRange(28.f, 42.f) + FVector(0, 0, FMath::FRandRange(0.f, 25.f) * InSize);
			Pf.Scale = InSize * FMath::FRandRange(0.28f, 0.4f);
			Pf.Delay = FMath::FRandRange(0.f, 0.12f);
			Pf.Comp = TD::AddPart(E, E->Root, TD::Sphere(), Pf.Offset, FRotator::ZeroRotator, FVector(0.001f), TD::Hex(0xFFD27A), InGlow);
			E->Puffs.Add(Pf);
		}
	}
	if (InGlow > 0.f && InSize <= 1.2f) // big blasts use puffs instead of a flat shock ring
	{
		E->Ring = TD::AddPart(E, E->Root, TD::Cylinder(), FVector(0, 0, -20), FRotator::ZeroRotator, FVector(0.01f, 0.01f, 0.02f), InColor, InGlow * 0.6f);
	}
	for (int32 i = 0; i < Debris; ++i)
	{
		FChunk C;
		C.Scale = FMath::FRandRange(0.06f, 0.13f) * FMath::Max(0.6f, InSize);
		const FLinearColor DC = i % 2 ? InColor * 0.6f : TD::Hex(0x5A4632);
		C.Comp = TD::AddPart(E, E->Root, TD::Cube(), FVector::ZeroVector, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f), FVector(C.Scale), DC);
		const FVector Dir = FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0).GetSafeNormal();
		C.Vel = Dir * FMath::FRandRange(150.f, 380.f) * InSize + FVector(0, 0, FMath::FRandRange(250.f, 520.f) * FMath::Sqrt(InSize));
		C.Spin = FRotator(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 0.f);
		E->Chunks.Add(C);
	}
	return E;
}

void ATDEffect::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Duration, 0.f, 1.f);

	// Core: fast pop then shrink.
	const float Pop = T < 0.25f ? FMath::InterpEaseOut(0.f, 1.f, T / 0.25f, 2.f) : 1.f - FMath::InterpEaseIn(0.f, 1.f, (T - 0.25f) / 0.75f, 2.f);
	const float CoreSize = Puffs.Num() ? Size * 0.5f : Size;
	Core->SetRelativeScale3D(FVector(FMath::Max(0.001f, CoreSize * Pop)));
	for (FPuff& Pf : Puffs)
	{
		const float PT = FMath::Clamp((Age - Pf.Delay * Duration) / (Duration * 0.85f), 0.f, 1.f);
		const float Grow = PT < 0.3f ? FMath::InterpEaseOut(0.f, 1.f, PT / 0.3f, 2.f) : 1.f - FMath::InterpEaseIn(0.f, 1.f, (PT - 0.3f) / 0.7f, 2.f);
		Pf.Comp->SetRelativeScale3D(FVector(FMath::Max(0.001f, Pf.Scale * Grow)));
		Pf.Comp->SetRelativeLocation(Pf.Offset * (1.f + 0.5f * PT) + FVector(0, 0, 90.f * Size * PT));
		// Fire to smoke.
		const FLinearColor C = PT < 0.35f ? FMath::Lerp(TD::Hex(0xFFE7A8), TD::Hex(0xFF8A2A), PT / 0.35f) : FMath::Lerp(TD::Hex(0xB0672E), TD::Hex(0x8A847C), (PT - 0.35f) / 0.65f);
		TD::SetPartColor(Pf.Comp, C, Glow * FMath::Max(0.f, 0.8f - PT * 1.4f));
	}
	if (Glow > 0.f)
	{
		TD::SetPartColor(Core, FMath::Lerp(TD::Hex(0xFFE2A0), Color, FMath::Min(1.f, T * 2.f)), Glow * 0.7f * (1.f - T));
	}
	if (Ring)
	{
		const float RT = FMath::Clamp(T / 0.45f, 0.f, 1.f);
		const float RS = Size * 1.6f * FMath::InterpEaseOut(0.f, 1.f, RT, 3.f);
		Ring->SetRelativeScale3D(FVector(FMath::Max(0.001f, RS), FMath::Max(0.001f, RS), FMath::Max(0.001f, 0.015f * (1.f - RT))));
		TD::SetPartColor(Ring, Color * 0.6f, Glow * 0.25f * (1.f - RT));
	}

	for (FChunk& C : Chunks)
	{
		C.Vel.Z -= 1400.f * DeltaSeconds;
		FVector L = C.Comp->GetRelativeLocation() + C.Vel * DeltaSeconds;
		if (L.Z < -GetActorLocation().Z + 4.f) { L.Z = -GetActorLocation().Z + 4.f; C.Vel *= 0.4f; C.Vel.Z = FMath::Abs(C.Vel.Z) * 0.3f; }
		C.Comp->SetRelativeLocation(L);
		C.Comp->AddRelativeRotation(C.Spin * DeltaSeconds);
		C.Comp->SetRelativeScale3D(FVector(FMath::Max(0.001f, C.Scale * (1.f - FMath::Max(0.f, T - 0.6f) / 0.4f))));
	}

	if (Age >= Duration) Destroy();
}

#include "TDProjectile.h"
#include "TDEnemy.h"
#include "TDEffect.h"
#include "TDGameMode.h"
#include "Components/StaticMeshComponent.h"

ATDProjectile::ATDProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
}

void ATDProjectile::Init(ETDTowerType InType, ATDEnemy* InTarget, const FTDTowerLevelStats& InStats, int32 InLevel)
{
	Type = InType;
	Target = InTarget;
	Stats = InStats;
	Level = InLevel;
	Start = GetActorLocation();

	float Speed = 2200.f;
	switch (Type)
	{
	case ETDTowerType::Archer:
		if (UStaticMesh* Bolt = TD::Art(TEXT("TowerKit"), TEXT("weapon-ammo-arrow")))
		{
			// Kit ammo lies along +Y; yaw it onto +X (the flight direction).
			TD::AddMesh(this, Root, Bolt, FVector::ZeroVector, FRotator(0, -90, 0), FVector(1.5f));
		}
		else
		{
			// Shaft points along +X.
			TD::AddPart(this, Root, TD::Cylinder(), FVector::ZeroVector, FRotator(-90, 0, 0), FVector(0.025f, 0.025f, 0.55f), TD::Hex(0x8B6A43));
			TD::AddPart(this, Root, TD::Cone(), FVector(30, 0, 0), FRotator(-90, 0, 0), FVector(0.05f, 0.05f, 0.09f), TD::Hex(0xC9CDD4));
			TD::AddPart(this, Root, TD::Cube(), FVector(-24, 0, 0), FRotator::ZeroRotator, FVector(0.1f, 0.01f, 0.06f), TD::Hex(0xE8E2D0));
		}
		Speed = 2100.f; Arc = 0.18f;
		break;
	case ETDTowerType::Cannon:
		if (UStaticMesh* Ball = TD::Art(TEXT("TowerKit"), TEXT("weapon-ammo-cannonball")))
		{
			TD::AddMesh(this, Root, Ball, FVector::ZeroVector, FRotator::ZeroRotator, FVector(1.5f + 0.2f * Level));
		}
		else
		{
			TD::AddPart(this, Root, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.22f + 0.03f * Level), TD::Hex(0x2B2B2E));
		}
		Speed = 0.f; Arc = 0.f;
		break;
	case ETDTowerType::Mage:
		TD::AddPart(this, Root, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.2f), TD::Hex(0xB36BFF), 6.f);
		TD::AddPart(this, Root, TD::Sphere(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.11f), FLinearColor::White, 8.f);
		Speed = 1500.f; Arc = 0.08f;
		break;
	}

	if (InTarget)
	{
		if (Type == ETDTowerType::Cannon)
		{
			// Ballistic shot at where the target will be.
			FlightTime = 0.95f;
			End = InTarget->PredictLocation(FlightTime);
			End.Z = InTarget->GetActorLocation().Z + 10.f;
			Arc = 220.f + FVector::Dist2D(Start, End) * 0.35f;
		}
		else
		{
			End = InTarget->GetAimLocation();
			FlightTime = FMath::Max(0.12f, FVector::Dist(Start, End) / Speed);
			Arc = FVector::Dist2D(Start, End) * Arc;
		}
	}
	else
	{
		End = Start;
		FlightTime = 0.01f;
	}
}

void ATDProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	// Homing shots keep tracking a living target.
	if (Type != ETDTowerType::Cannon && Target.IsValid() && Target->IsAlive())
	{
		End = Target->GetAimLocation();
	}

	const float T = FMath::Clamp(Age / FlightTime, 0.f, 1.f);
	const FVector Prev = GetActorLocation();
	FVector P = FMath::Lerp(Start, End, T);
	P.Z += Arc * 4.f * T * (1.f - T);
	SetActorLocation(P);
	const FVector Vel = P - Prev;
	if (!Vel.IsNearlyZero())
	{
		SetActorRotation(Vel.Rotation());
	}

	if (Type == ETDTowerType::Mage)
	{
		TrailTimer -= DeltaSeconds;
		if (TrailTimer <= 0.f)
		{
			TrailTimer = 0.03f;
			ATDEffect::Spawn(GetWorld(), P, TD::Hex(0x9C5BFF), 0.14f, 0.25f, 0, 4.f);
		}
	}

	if (T >= 1.f)
	{
		Impact(End);
	}
}

void ATDProjectile::Impact(const FVector& Where)
{
	UWorld* W = GetWorld();
	ATDGameMode* GM = W ? W->GetAuthGameMode<ATDGameMode>() : nullptr;

	if (Stats.SplashRadius > 0.f && GM)
	{
		for (ATDEnemy* E : GM->GetLivingEnemies())
		{
			if (E->IsFlying()) continue;
			const float D = FVector::Dist2D(E->GetActorLocation(), Where);
			if (D <= Stats.SplashRadius)
			{
				// Full damage at centre, half at the edge.
				E->ApplyDamage(Stats.Damage * FMath::Lerp(1.f, 0.5f, D / Stats.SplashRadius), Stats.bMagic, Stats.ArmorPierce, Stats.Slow, Stats.SlowDuration);
			}
		}
		ATDEffect::Spawn(W, Where + FVector(0, 0, 20), TD::Hex(0xFF8A2A), Stats.SplashRadius / 110.f, 0.7f, 10, 6.f);
	}
	else if (Target.IsValid() && Target->IsAlive())
	{
		Target->ApplyDamage(Stats.Damage, Stats.bMagic, Stats.ArmorPierce, Stats.Slow, Stats.SlowDuration);
		if (Type == ETDTowerType::Mage)
		{
			ATDEffect::Spawn(W, Where, Stats.Slow > 0.f ? TD::Hex(0x8FD3FF) : TD::Hex(0xB36BFF), 0.5f, 0.35f, 0, 6.f);
		}
	}
	Destroy();
}

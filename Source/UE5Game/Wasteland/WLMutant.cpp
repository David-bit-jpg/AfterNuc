#include "WLMutant.h"
#include "WLPlayer.h"
#include "WLRover.h"
#include "WLSurvivalComponent.h"
#include "WLWorld.h"
#include "IsoSprite/IsoSpriteAnimComponent.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "IsoSprite/IsoVisionComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/DamageEvents.h"

AWLMutant::AWLMutant()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(30.f, 90.f);
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxStepHeight = 20.f;
	GetMesh()->SetVisibility(false);
	Sprite = CreateDefaultSubobject<UIsoSpriteAnimComponent>(TEXT("Sprite"));
	Sprite->SetupAttachment(RootComponent);
	Sprite->Prefix = TEXT("mut");
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AWLMutant::BeginPlay()
{
	Super::BeginPlay();
	Home = WanderTarget = GetActorLocation();
	WanderTimer = FMath::FRandRange(0.f, 3.f);
}

void AWLMutant::Tick(float Dt)
{
	Super::Tick(Dt);
	AttackTimer = FMath::Max(0.f, AttackTimer - Dt);
	AlertTimer = FMath::Max(0.f, AlertTimer - Dt);
	AWLPlayer* P = AWLPlayer::Get(this);
	AWLWorld* World = AWLWorld::Get(this);
	if (!P || !World) return;
	const FVector Me = GetActorLocation(), Pl = P->GetActorLocation();
	const float Dist = FVector::Dist2D(Me, Pl);
	const UIsoVisionComponent* Vision = World->Map->GetVision();
	const bool bLOS = !Vision || Vision->HasLineOfSight(Me, Pl);
	if (Dist < SightRange && bLOS) AlertTimer = 4.f;

	AWLRover* Rover = World->Rover.Get();
	const bool bPlayerInRover = Rover && Rover->Has(TEXT("hull")) && Rover->IsInside(Pl);
	FVector Target = WanderTarget;
	float SpeedNow = WalkSpeed;
	if (AlertTimer > 0.f || Dist < 250.f)
	{
		SpeedNow = ChaseSpeed;
		if (bPlayerInRover)
		{
			// Go for the hull: nearest point on the rover's outline.
			const FVector RL = Rover->GetActorLocation();
			Target = FVector(FMath::Clamp(Me.X, RL.X, RL.X + AWLRover::W * 100.f), FMath::Clamp(Me.Y, RL.Y, RL.Y + AWLRover::D * 100.f), Me.Z);
			if (FVector::Dist2D(Me, Target) < 80.f && AttackTimer <= 0.f) { Rover->DamageHull(Me, 0.35f); AttackTimer = 1.6f; }
		}
		else
		{
			Target = Pl;
			if (Dist < 120.f && AttackTimer <= 0.f)
			{
				P->Survival->Damage(AttackDamage);
				P->AddMessage(TEXT("被怪物抓伤了！"), FColor(255, 90, 90));
				AttackTimer = 1.3f;
			}
		}
	}
	else
	{
		WanderTimer -= Dt;
		if (WanderTimer <= 0.f || FVector::Dist2D(Me, WanderTarget) < 60.f)
		{
			WanderTarget = Home + FVector(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 0.f);
			WanderTimer = FMath::FRandRange(3.f, 6.f);
		}
	}
	GetCharacterMovement()->MaxWalkSpeed = SpeedNow;
	const FVector To = (Target - Me) * FVector(1, 1, 0);
	if (To.Size() > 40.f) AddMovementInput(To.GetSafeNormal());

	// Only drawn while the player can see it (line of sight and within the view cone, or very close).
	const FVector Face = FRotator(0.f, P->Sprite->Facing * 45.f, 0.f).Vector();
	const bool bInCone = FVector::DotProduct((Me - Pl).GetSafeNormal2D(), Face) > -0.34f;
	Sprite->SetVisibility(Dist < 160.f || (bLOS && bInCone && Dist < 2200.f));
	if (FlashTimer > 0.f) { FlashTimer -= Dt; Sprite->SetTint(FLinearColor(2.f, 0.6f, 0.6f)); }
	else Sprite->SetTint(FLinearColor::White);
}

float AWLMutant::TakeDamage(float Damage, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
	Health -= Damage;
	FlashTimer = 0.15f;
	AlertTimer = 6.f;
	if (Health <= 0.f)
	{
		if (AWLPlayer* P = AWLPlayer::Get(this))
		{
			P->Survival->Add(TEXT("mutant_tissue"));
			P->Survival->Reputation.FindOrAdd(TEXT("church")) -= 1;
			P->Survival->Reputation.FindOrAdd(TEXT("directorate")) += 1;
			P->AddMessage(TEXT("怪物倒下了。割下一块变异组织（第二太阳教会不会高兴的）"));
		}
		Destroy();
	}
	return Damage;
}

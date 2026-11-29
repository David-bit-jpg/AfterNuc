#include "TDEnemy.h"
#include "TDPath.h"
#include "TDGameMode.h"
#include "TDEffect.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

ATDEnemy::ATDEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
}

void ATDEnemy::Init(ETDEnemyKind InKind, ATDPath* InPath, float HealthScale, float InLateral)
{
	Kind = InKind;
	Path = InPath;
	Def = TD::GetEnemyDef(Kind);
	MaxHealth = Health = Def.Health * HealthScale;
	Lateral = InLateral;
	AnimTime = FMath::FRandRange(0.f, 10.f);
	BuildBody();
	if (Path)
	{
		SetActorLocation(Path->GetLocationAt(0.f) + Path->GetRightAt(0.f) * Lateral);
	}
}

static USceneComponent* MakePivot(AActor* Owner, USceneComponent* Parent, const FVector& Loc)
{
	USceneComponent* P = NewObject<USceneComponent>(Owner, NAME_None, RF_Transient);
	P->SetupAttachment(Parent);
	P->SetRelativeLocation(Loc);
	P->RegisterComponent();
	Owner->AddInstanceComponent(P);
	return P;
}

void ATDEnemy::BuildBody()
{
	Body = MakePivot(this, Root, FVector::ZeroVector);
	Body->SetRelativeScale3D(FVector(Def.Scale));

	if (!BuildMonster() && !BuildSkeleton())
	{
		switch (Kind)
		{
		default:
		case ETDEnemyKind::Goblin: BuildHumanoid(TD::Hex(0x7FA33A), TD::Hex(0x7A4E2C), false, false, false); HeadHeight = 120.f; break;
		case ETDEnemyKind::Orc:    BuildHumanoid(TD::Hex(0x5E7F4F), TD::Hex(0x5A5E66), true, true, false);   HeadHeight = 128.f; break;
		case ETDEnemyKind::Ogre:   BuildHumanoid(TD::Hex(0xC79A6B), TD::Hex(0x6B4A2F), false, false, true);  HeadHeight = 128.f; break;
		case ETDEnemyKind::Wolf:   BuildWolf(); HeadHeight = 85.f; break;
		}
	}

	// Health bar.
	BarRoot = MakePivot(this, Root, FVector(0, 0, HeadHeight * Def.Scale + 35.f + Def.Hover));
	BarRoot->SetUsingAbsoluteRotation(true);
	const float BarLen = Def.LivesCost >= 5 ? 1.3f : 0.75f;
	BarBack = TD::AddPart(this, BarRoot, TD::Cube(), FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.04f, BarLen + 0.06f, 0.11f), TD::Hex(0x1A1410));
	BarFill = TD::AddPart(this, BarRoot, TD::Cube(), FVector(-3, 0, 0), FRotator::ZeroRotator, FVector(0.04f, BarLen, 0.07f), TD::Hex(0x5BD03A), 0.6f);
	UpdateHealthBar();
}

bool ATDEnemy::BuildSkeleton()
{
	// One undead army: minion, scout, heavy and the lich boss, all on KayKit's medium rig.
	const TCHAR* MeshName = TEXT("Skeleton_Minion");
	const TCHAR* WalkName = TEXT("Rig_Medium_MovementBasic_Anim_Walking_A");
	const TCHAR* RightProp = nullptr;
	const TCHAR* LeftProp = nullptr;
	switch (Kind)
	{
	case ETDEnemyKind::Goblin: MeshName = TEXT("Skeleton_Minion");  RightProp = TEXT("Skeleton_Blade"); AnimBaseSpeed = 150.f; break;
	case ETDEnemyKind::Wolf:   MeshName = TEXT("Skeleton_Rogue");   RightProp = TEXT("Skeleton_Blade");
		WalkName = TEXT("Rig_Medium_MovementBasic_Anim_Running_A"); AnimBaseSpeed = 300.f; break;
	case ETDEnemyKind::Orc:    MeshName = TEXT("Skeleton_Warrior"); RightProp = TEXT("Skeleton_Axe"); LeftProp = TEXT("Skeleton_Shield_Large_A"); AnimBaseSpeed = 120.f; break;
	case ETDEnemyKind::Ogre:   MeshName = TEXT("Skeleton_Mage");    RightProp = TEXT("Skeleton_Staff");
		WalkName = TEXT("Rig_Medium_MovementBasic_Anim_Walking_B"); AnimBaseSpeed = 90.f; break;
	default: return false; // monsters are handled by BuildMonster
	}
	USkeletalMesh* Mesh = TD::ArtSkeletal(MeshName);
	WalkAnim = TD::ArtAnim(WalkName);
	if (!Mesh || !WalkAnim) return false;
	DeathAnim = TD::ArtAnim(TEXT("Rig_Medium_General_Anim_Death_A"));

	// The rig is authored in metres; 60x keeps them readable from the high camera.
	constexpr float MeshScale = 60.f;
	Skel = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
	Skel->SetSkeletalMeshAsset(Mesh);
	Skel->SetupAttachment(Body);
	Skel->SetRelativeRotation(FRotator(0, -90, 0)); // model faces +Y, actor walks along +X
	// The lich's hat and staff make it read much bigger than its body; pull it back a little.
	const float KindScale = Kind == ETDEnemyKind::Ogre ? 0.75f : 1.f;
	Skel->SetRelativeScale3D(FVector(MeshScale * KindScale));
	Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skel->SetGenerateOverlapEvents(false);
	Skel->RegisterComponent();
	AddInstanceComponent(Skel);
	Skel->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Skel->PlayAnimation(WalkAnim, true);
	Skel->SetPosition(FMath::FRand() * WalkAnim->GetPlayLength(), false);

	// Props are imported in centimetres, the rig in metres.
	auto Hold = [&](const TCHAR* Prop, FName Socket)
	{
		if (!Prop) return;
		if (UStaticMesh* M = TD::Art(TEXT("Skeletons/Props"), Prop))
		{
			UStaticMeshComponent* C = TD::AddMesh(this, Skel, M, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0.01f));
			C->AttachToComponent(Skel, FAttachmentTransformRules::KeepRelativeTransform, Socket);
		}
	};
	Hold(RightProp, TEXT("handslot_r"));
	Hold(LeftProp, TEXT("handslot_l"));

	SkelMIDs.Add(Skel->CreateDynamicMaterialInstance(0)); // body slot; slot 1 is the glowing eyes
	HeadHeight = Mesh->GetBounds().GetBox().Max.Z * MeshScale * KindScale * 0.9f;
	return true;
}

bool ATDEnemy::BuildMonster()
{
	// Quaternius "Lowpoly Animated Monsters". Scale is the mesh factor inside Body (which already has Def.Scale).
	const TCHAR* Folder = nullptr;
	const TCHAR* Move = nullptr;
	const TCHAR* Death = nullptr;
	float MeshScale = 1.f;
	bool bEyes = false;
	switch (Kind)
	{
	case ETDEnemyKind::Slime:    Folder = TEXT("Slime");    Move = TEXT("Slime_Anim_Armature_Slime_Walk"); Death = TEXT("Slime_Anim_Armature_Slime_Death"); MeshScale = 0.5f; AnimBaseSpeed = 110.f; break;
	case ETDEnemyKind::Bat:      Folder = TEXT("Bat");      Move = TEXT("Bat_Anim_BatArmature_Bat_Flying"); Death = TEXT("Bat_Anim_BatArmature_Bat_Death"); MeshScale = 0.32f; AnimBaseSpeed = 0.f; bEyes = true; break;
	case ETDEnemyKind::Revenant: Folder = TEXT("Skeleton"); Move = TEXT("Skeleton_Anim_SkeletonArmature_Skeleton_Running"); Death = TEXT("Skeleton_Anim_SkeletonArmature_Skeleton_Death"); MeshScale = 0.26f; AnimBaseSpeed = 200.f; break;
	case ETDEnemyKind::Dragon:   Folder = TEXT("Dragon");   Move = TEXT("Dragon_Anim_DragonArmature_Dragon_Flying"); Death = TEXT("Dragon_Anim_DragonArmature_Dragon_Death"); MeshScale = 0.34f; AnimBaseSpeed = 0.f; bEyes = true; break;
	default: return false;
	}
	const FString Base = FString::Printf(TEXT("Creatures/%s/"), Folder);
	USkeletalMesh* Mesh = TD::ArtSkeletalAt(Base + Folder);
	WalkAnim = TD::ArtAnimAt(Base + Move);
	if (!Mesh || !WalkAnim) return false;
	DeathAnim = TD::ArtAnimAt(Base + Death);

	Skel = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
	Skel->SetSkeletalMeshAsset(Mesh);
	Skel->SetupAttachment(Body);
	Skel->SetRelativeRotation(FRotator(0, -90, 0)); // model faces +Y, actor moves along +X
	Skel->SetRelativeScale3D(FVector(MeshScale));
	Skel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skel->SetGenerateOverlapEvents(false);
	Skel->RegisterComponent();
	AddInstanceComponent(Skel);
	Skel->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Skel->PlayAnimation(WalkAnim, true);
	Skel->SetPosition(FMath::FRand() * WalkAnim->GetPlayLength(), false);

	// Bat and dragon keep their eyes in a second mesh that follows the body's pose.
	if (bEyes)
	{
		if (USkeletalMesh* EyeMesh = TD::ArtSkeletalAt(Base + TEXT("Eyes")))
		{
			USkeletalMeshComponent* Eyes = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
			Eyes->SetSkeletalMeshAsset(EyeMesh);
			Eyes->SetupAttachment(Skel);
			Eyes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Eyes->RegisterComponent();
			AddInstanceComponent(Eyes);
			Eyes->SetLeaderPoseComponent(Skel);
		}
	}

	for (int32 i = 0; i < Skel->GetNumMaterials(); ++i)
	{
		const UMaterialInterface* M = Skel->GetMaterial(i);
		if (M && M->GetName().Contains(TEXT("Eyes"))) continue; // keep eyes glowing
		SkelMIDs.Add(Skel->CreateDynamicMaterialInstance(i));
	}
	HeadHeight = Mesh->GetBounds().GetBox().Max.Z * MeshScale * 0.85f;
	return true;
}

void ATDEnemy::SetSkeletonFx(const FLinearColor& Emissive, const FLinearColor& Tint)
{
	for (UMaterialInstanceDynamic* MID : SkelMIDs)
	{
		if (!MID) continue;
		// Monster instances carry their own colour in Tint; keep it and multiply.
		FLinearColor Base(1, 1, 1, 1);
		if (MID->Parent) MID->Parent->GetVectorParameterValue(TEXT("Tint"), Base);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
		MID->SetVectorParameterValue(TEXT("Tint"), Base * Tint);
	}
}

void ATDEnemy::BuildHumanoid(const FLinearColor& Skin, const FLinearColor& Cloth, bool bShield, bool bHelmet, bool bClub)
{
	const FLinearColor Dark = Cloth * 0.55f;
	const FLinearColor Leather = TD::Hex(0x4A3020);
	const bool bOgre = bClub;

	// Legs
	for (int32 S = -1; S <= 1; S += 2)
	{
		USceneComponent* Hip = MakePivot(this, Body, FVector(0, S * (bOgre ? 16.f : 12.f), 45));
		LegPivots.Add(Hip);
		TD::AddPart(this, Hip, TD::Cylinder(), FVector(0, 0, -21), FRotator::ZeroRotator, FVector(0.15f, 0.15f, 0.44f), Dark);
		TD::AddPart(this, Hip, TD::Cube(), FVector(5, 0, -43), FRotator::ZeroRotator, FVector(0.24f, 0.15f, 0.07f), Leather);
	}

	// Torso
	UStaticMeshComponent* Torso = bOgre
		? TD::AddPart(this, Body, TD::Sphere(), FVector(0, 0, 72), FRotator::ZeroRotator, FVector(0.62f, 0.58f, 0.62f), Skin)
		: TD::AddPart(this, Body, TD::Sphere(), FVector(0, 0, 70), FRotator::ZeroRotator, FVector(0.42f, 0.38f, 0.52f), Cloth);
	FlashParts.Add(Torso); FlashBaseColors.Add(bOgre ? Skin : Cloth);
	TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 52), FRotator::ZeroRotator, FVector(bOgre ? 0.6f : 0.43f, bOgre ? 0.56f : 0.39f, 0.07f), Leather);
	if (bOgre)
	{
		TD::AddPart(this, Body, TD::Cylinder(), FVector(0, 0, 47), FRotator::ZeroRotator, FVector(0.55f, 0.52f, 0.14f), Cloth);
	}

	// Head
	const float HeadZ = bOgre ? 112.f : 106.f;
	UStaticMeshComponent* Head = TD::AddPart(this, Body, TD::Sphere(), FVector(2, 0, HeadZ), FRotator::ZeroRotator, FVector(0.34f), Skin);
	FlashParts.Add(Head); FlashBaseColors.Add(Skin);
	for (int32 S = -1; S <= 1; S += 2)
	{
		TD::AddPart(this, Body, TD::Sphere(), FVector(16, S * 7.f, HeadZ + 3), FRotator::ZeroRotator, FVector(0.06f), TD::Hex(0xFFD23A), 4.f);
		if (Kind == ETDEnemyKind::Goblin)
		{
			TD::AddPart(this, Body, TD::Cone(), FVector(0, S * 22.f, HeadZ + 6), FRotator(0, 0, S * 70.f), FVector(0.12f, 0.06f, 0.26f), Skin);
		}
		if (bOgre)
		{
			TD::AddPart(this, Body, TD::Cone(), FVector(14, S * 6.f, HeadZ - 10), FRotator(0, 0, 0), FVector(0.04f, 0.04f, 0.1f), TD::Hex(0xF2EAD0));
		}
	}
	if (bHelmet)
	{
		TD::AddPart(this, Body, TD::Sphere(), FVector(0, 0, HeadZ + 6), FRotator::ZeroRotator, FVector(0.37f, 0.37f, 0.3f), TD::Hex(0x6E7279));
		TD::AddPart(this, Body, TD::Cone(), FVector(0, 0, HeadZ + 26), FRotator::ZeroRotator, FVector(0.07f, 0.07f, 0.18f), TD::Hex(0x9A9EA6));
	}

	// Arms
	for (int32 S = -1; S <= 1; S += 2)
	{
		USceneComponent* Shoulder = MakePivot(this, Body, FVector(0, S * (bOgre ? 34.f : 24.f), bOgre ? 92.f : 86.f));
		ArmPivots.Add(Shoulder);
		TD::AddPart(this, Shoulder, TD::Cylinder(), FVector(0, 0, -18), FRotator(0, 0, S * -8.f), FVector(bOgre ? 0.17f : 0.11f, bOgre ? 0.17f : 0.11f, 0.38f), Skin);
		if (S == -1 && bShield)
		{
			TD::AddPart(this, Shoulder, TD::Cylinder(), FVector(4, -10, -24), FRotator(0, 0, 90), FVector(0.48f, 0.48f, 0.05f), TD::Hex(0x7B3B2A));
			TD::AddPart(this, Shoulder, TD::Sphere(), FVector(4, -13, -24), FRotator::ZeroRotator, FVector(0.1f), TD::Hex(0xA7A9AE));
		}
		if (S == 1)
		{
			if (bClub)
			{
				TD::AddPart(this, Shoulder, TD::Cylinder(), FVector(18, 4, -36), FRotator(-60, 0, 0), FVector(0.09f, 0.09f, 0.6f), TD::Hex(0x5C3D22));
				TD::AddPart(this, Shoulder, TD::Sphere(), FVector(40, 4, -22), FRotator::ZeroRotator, FVector(0.24f), TD::Hex(0x6E4A2C));
			}
			else if (Kind == ETDEnemyKind::Goblin)
			{
				TD::AddPart(this, Shoulder, TD::Cylinder(), FVector(6, 4, -30), FRotator(-15, 0, 0), FVector(0.04f, 0.04f, 1.1f), TD::Hex(0x6E4A2C));
				TD::AddPart(this, Shoulder, TD::Cone(), FVector(20, 4, 24), FRotator(-15, 0, 0), FVector(0.07f, 0.07f, 0.14f), TD::Hex(0xB8BCC4));
			}
			else
			{
				TD::AddPart(this, Shoulder, TD::Cube(), FVector(12, 4, -38), FRotator(-70, 0, 0), FVector(0.05f, 0.12f, 0.55f), TD::Hex(0xB8BCC4));
			}
		}
	}
}

void ATDEnemy::BuildWolf()
{
	const FLinearColor Fur = TD::Hex(0x6D6A66);
	const FLinearColor FurDark = TD::Hex(0x45423F);
	UStaticMeshComponent* Torso = TD::AddPart(this, Body, TD::Sphere(), FVector(0, 0, 55), FRotator::ZeroRotator, FVector(0.95f, 0.42f, 0.44f), Fur);
	FlashParts.Add(Torso); FlashBaseColors.Add(Fur);
	TD::AddPart(this, Body, TD::Sphere(), FVector(20, 0, 64), FRotator::ZeroRotator, FVector(0.5f, 0.46f, 0.46f), FurDark);
	UStaticMeshComponent* Head = TD::AddPart(this, Body, TD::Sphere(), FVector(50, 0, 74), FRotator::ZeroRotator, FVector(0.34f, 0.3f, 0.3f), Fur);
	FlashParts.Add(Head); FlashBaseColors.Add(Fur);
	TD::AddPart(this, Body, TD::Cone(), FVector(72, 0, 69), FRotator(-90, 0, 0), FVector(0.16f, 0.14f, 0.26f), Fur);
	TD::AddPart(this, Body, TD::Sphere(), FVector(85, 0, 69), FRotator::ZeroRotator, FVector(0.05f), TD::Hex(0x111111));
	for (int32 S = -1; S <= 1; S += 2)
	{
		TD::AddPart(this, Body, TD::Cone(), FVector(46, S * 9.f, 92), FRotator(0, 0, S * 15.f), FVector(0.08f, 0.06f, 0.16f), FurDark);
		TD::AddPart(this, Body, TD::Sphere(), FVector(64, S * 7.f, 79), FRotator::ZeroRotator, FVector(0.045f), TD::Hex(0xFF4A2A), 6.f);
	}
	for (int32 F = -1; F <= 1; F += 2)
	{
		for (int32 S = -1; S <= 1; S += 2)
		{
			USceneComponent* Hip = MakePivot(this, Body, FVector(F * 30.f, S * 14.f, 46));
			LegPivots.Add(Hip);
			TD::AddPart(this, Hip, TD::Cylinder(), FVector(0, 0, -22), FRotator::ZeroRotator, FVector(0.1f, 0.1f, 0.46f), FurDark);
		}
	}
	TD::AddPart(this, Body, TD::Cone(), FVector(-52, 0, 66), FRotator(60, 0, 0), FVector(0.12f, 0.12f, 0.4f), Fur);
}

FVector ATDEnemy::GetAimLocation() const
{
	return GetActorLocation() + FVector(0, 0, HeadHeight * Def.Scale * 0.55f + (bDead ? 0.f : Def.Hover));
}

FVector ATDEnemy::PredictLocation(float Seconds) const
{
	if (!Path || !IsAlive()) return GetAimLocation();
	const float D = FMath::Min(Distance + Def.Speed * Seconds, Path->GetLength());
	return Path->GetLocationAt(D) + Path->GetRightAt(D) * Lateral + FVector(0, 0, HeadHeight * Def.Scale * 0.4f + Def.Hover);
}

void ATDEnemy::ApplyDamage(float Amount, bool bMagic, float ArmorPierce, float Slow, float SlowDuration)
{
	if (!IsAlive()) return;
	const float Armor = bMagic ? 0.f : Def.Armor * (1.f - FMath::Clamp(ArmorPierce, 0.f, 1.f));
	const float Final = Amount * (1.f - Armor);
	if (Slow > 0.f)
	{
		SlowAmount = FMath::Max(SlowAmount, Slow);
		SlowTime = FMath::Max(SlowTime, SlowDuration);
	}
	Health -= Final;
	FlashTime = 0.12f;
	if (Health <= 0.f)
	{
		Health = 0.f;
		bDead = true;
		DeathTime = 0.f;
		if (ATDGameMode* GM = GetWorld()->GetAuthGameMode<ATDGameMode>())
		{
			GM->OnEnemyKilled(this, Def.Gold);
		}
		ATDEffect::Spawn(GetWorld(), GetAimLocation(), TD::Hex(0xCFC4B0), 0.6f * Def.Scale, 0.5f, 6, 0.f);
		BarRoot->SetVisibility(false, true);
		if (Skel && DeathAnim)
		{
			Skel->SetPlayRate(1.f);
			Skel->PlayAnimation(DeathAnim, false);
			SetSkeletonFx(FLinearColor::Black, FLinearColor::White);
		}
	}
	UpdateHealthBar();
}

void ATDEnemy::UpdateHealthBar()
{
	if (!BarFill) return;
	const float Ratio = FMath::Clamp(Health / MaxHealth, 0.f, 1.f);
	const float BarLen = Def.LivesCost >= 5 ? 1.3f : 0.75f;
	BarFill->SetRelativeScale3D(FVector(0.04f, FMath::Max(0.001f, BarLen * Ratio), 0.07f));
	BarFill->SetRelativeLocation(FVector(-3, -BarLen * 50.f * (1.f - Ratio), 0));
	const FLinearColor C = Ratio > 0.5f ? TD::Hex(0x5BD03A) : (Ratio > 0.25f ? TD::Hex(0xE8B525) : TD::Hex(0xE0402A));
	TD::SetPartColor(BarFill, C, 0.6f);
}

void ATDEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AnimTime += DeltaSeconds;

	if (bDead && Skel)
	{
		// Play the death clip, linger, then sink into the ground.
		DeathTime += DeltaSeconds;
		const float Sink = FMath::Clamp((DeathTime - 1.0f) / 0.6f, 0.f, 1.f);
		const float Fall = Def.Hover * (1.f - FMath::Clamp(DeathTime / 0.45f, 0.f, 1.f));
		Body->SetRelativeLocation(FVector(0, 0, Fall - Sink * 70.f * Def.Scale));
		if (DeathTime > 1.6f) Destroy();
		return;
	}
	if (bDead)
	{
		DeathTime += DeltaSeconds;
		const float Fall = FMath::Clamp(DeathTime / 0.3f, 0.f, 1.f);
		Body->SetRelativeRotation(FRotator(0, 0, 85.f * FMath::InterpEaseOut(0.f, 1.f, Fall, 2.f)));
		const float Sink = FMath::Clamp((DeathTime - 0.5f) / 0.6f, 0.f, 1.f);
		Body->SetRelativeScale3D(FVector(Def.Scale * (1.f - Sink)));
		if (DeathTime > 1.2f) Destroy();
		return;
	}

	if (!Path) return;

	// Walk along the road.
	float SpeedMul = 1.f;
	if (SlowTime > 0.f)
	{
		SlowTime -= DeltaSeconds;
		SpeedMul = 1.f - SlowAmount;
		if (SlowTime <= 0.f) SlowAmount = 0.f;
	}
	Distance += Def.Speed * SpeedMul * DeltaSeconds;
	if (Distance >= Path->GetLength())
	{
		bLeaked = true;
		if (ATDGameMode* GM = GetWorld()->GetAuthGameMode<ATDGameMode>())
		{
			GM->OnEnemyLeaked(this, Def.LivesCost);
		}
		Destroy();
		return;
	}
	const FVector Dir = Path->GetDirectionAt(Distance);
	SetActorLocationAndRotation(Path->GetLocationAt(Distance) + Path->GetRightAt(Distance) * Lateral,
		FMath::RInterpTo(GetActorRotation(), FRotator(0, Dir.Rotation().Yaw, 0), DeltaSeconds, 8.f));

	if (Skel)
	{
		// Match the clip to ground speed so feet do not slide (slows show up as slower steps).
		const float Rate = AnimBaseSpeed > 0.f ? FMath::Clamp(Def.Speed * SpeedMul / AnimBaseSpeed, 0.3f, 2.f) : FMath::Max(0.4f, SpeedMul);
		if (Def.Hover > 0.f)
		{
			Body->SetRelativeLocation(FVector(0, 0, Def.Hover + 18.f * FMath::Sin(AnimTime * 2.4f)));
		}
		if (!FMath::IsNearlyEqual(Rate, AppliedPlayRate, 0.02f))
		{
			Skel->SetPlayRate(Rate);
			AppliedPlayRate = Rate;
		}
	}

	// Procedural walk cycle.
	const float Freq = Def.Speed * SpeedMul / (Kind == ETDEnemyKind::Wolf ? 22.f : 30.f) / Def.Scale;
	const float Phase = AnimTime * Freq;
	const float Swing = Kind == ETDEnemyKind::Wolf ? 38.f : 32.f;
	for (int32 i = 0; i < LegPivots.Num(); ++i)
	{
		const float Sign = (Kind == ETDEnemyKind::Wolf) ? ((i == 0 || i == 3) ? 1.f : -1.f) : (i % 2 ? 1.f : -1.f);
		LegPivots[i]->SetRelativeRotation(FRotator(Sign * Swing * FMath::Sin(Phase), 0, 0));
	}
	for (int32 i = 0; i < ArmPivots.Num(); ++i)
	{
		const float Sign = i % 2 ? -1.f : 1.f;
		ArmPivots[i]->SetRelativeRotation(FRotator(Sign * 24.f * FMath::Sin(Phase), 0, 0));
	}
	if (!Skel)
	{
		const float Bob = FMath::Abs(FMath::Sin(Phase)) * (Kind == ETDEnemyKind::Ogre ? 6.f : 4.f);
		Body->SetRelativeLocation(FVector(0, 0, Bob));
		Body->SetRelativeRotation(FRotator(Kind == ETDEnemyKind::Wolf ? 3.f * FMath::Sin(Phase * 2.f) : 0.f, 0, 4.f * FMath::Sin(Phase)));
	}

	// Hit flash.
	const FLinearColor FrostTint(0.62f, 0.85f, 1.25f);
	if (Skel)
	{
		if (FlashTime > 0.f)
		{
			FlashTime -= DeltaSeconds;
			const float A = FMath::Clamp(FlashTime / 0.12f, 0.f, 1.f);
			SetSkeletonFx(FLinearColor(1.f, 0.95f, 0.85f) * A * 1.6f, SlowTime > 0.f ? FrostTint : FLinearColor::White);
			if (FlashTime <= 0.f) bTintDirty = true;
		}
		const bool bWantTint = SlowTime > 0.f;
		if (FlashTime <= 0.f && (bWantTint != bTinted || bTintDirty))
		{
			bTinted = bWantTint;
			bTintDirty = false;
			SetSkeletonFx(bTinted ? FLinearColor(0.05f, 0.18f, 0.35f) : FLinearColor::Black, bTinted ? FrostTint : FLinearColor::White);
		}
	}
	else if (FlashTime > 0.f)
	{
		FlashTime -= DeltaSeconds;
		const float A = FMath::Clamp(FlashTime / 0.12f, 0.f, 1.f);
		for (int32 i = 0; i < FlashParts.Num(); ++i)
		{
			TD::SetPartColor(FlashParts[i], FMath::Lerp(FlashBaseColors[i], FLinearColor::White, A * 0.7f), A * 2.f);
		}
		if (FlashTime <= 0.f) bTintDirty = true;
	}
	// Frost tint while slowed.
	const bool bWantTint = SlowTime > 0.f;
	if (!Skel && FlashTime <= 0.f && (bWantTint != bTinted || bTintDirty))
	{
		bTinted = bWantTint;
		bTintDirty = false;
		for (int32 i = 0; i < FlashParts.Num(); ++i)
		{
			TD::SetPartColor(FlashParts[i], bTinted ? FMath::Lerp(FlashBaseColors[i], TD::Hex(0x8FD3FF), 0.55f) : FlashBaseColors[i], bTinted ? 0.4f : 0.f);
		}
	}

	// Face the bar toward the camera.
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		BarRoot->SetWorldRotation(FRotator(0, Cam->GetCameraRotation().Yaw, 0));
	}
}

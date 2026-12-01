#include "OWMoleman.h"
#include "OWMoleAnim.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	constexpr float Rad = 24.f, Half = 88.f, HalfLow = 58.f;
}

AOWMoleman::AOWMoleman()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(Rad, Half);
	GetCapsuleComponent()->SetCollisionProfileName(TEXT("Pawn"));
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bRunPhysicsWithNoController = true;
	M->MaxStepHeight = 34.f;
	M->SetWalkableFloorAngle(54.f);
	M->MaxAcceleration = 1500.f;
	M->BrakingDecelerationWalking = 1400.f;
	M->GroundFriction = 7.f;
	M->JumpZVelocity = 420.f;
	M->GravityScale = 0.378f;      // Mars
	M->AirControl = 0.35f;
	M->bIgnoreBaseRotation = true;
	M->bMaintainHorizontalGroundVelocity = false;
	M->GetNavAgentPropertiesRef().bCanCrouch = true;
	M->bCanWalkOffLedgesWhenCrouching = true;
	M->SetCrouchedHalfHeight(HalfLow);
	M->MaxWalkSpeedCrouched = 130.f;
	GetMesh()->SetRelativeLocationAndRotation(FVector(-9, 0, -Half), FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void AOWMoleman::BeginPlay()
{
	Super::BeginPlay();
	GetMesh()->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
	if (UClass* C = LoadObject<UClass>(nullptr, TEXT("/Game/Earth/Anim/ABP_Mole.ABP_Mole_C"))) GetMesh()->SetAnimInstanceClass(C);
	auto A = [](const TCHAR* N) { return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Earth/Anim/%s.%s"), N, N)); };
	DigFirst = A(TEXT("Dig_FP")); DigThird = A(TEXT("Dig_TP"));
	if (UOWMoleAnim* M = Cast<UOWMoleAnim>(GetMesh()->GetAnimInstance())) M->Dig = DigThird;
	Arms = NewObject<USkeletalMeshComponent>(this, NAME_None, RF_Transient);
	Arms->SetupAttachment(GetMesh()); Arms->SetUsingAbsoluteLocation(true); Arms->SetUsingAbsoluteRotation(true);
	Arms->SetSkeletalMesh(GetMesh()->GetSkeletalMeshAsset());
	Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision); Arms->SetCastShadow(false);
	Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Arms->SetBoundsScale(3.f);
	Arms->RegisterComponent();
	Arms->AddTickPrerequisiteActor(this);
	Arms->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	if (DigFirst) { Arms->SetAnimation(DigFirst); Arms->SetPlayRate(0.f); }
	for (const TCHAR* N : { TEXT("neck_01"), TEXT("thigh_l"), TEXT("thigh_r") }) Arms->HideBoneByName(N, PBO_None);
	Arms->SetVisibility(false);
	VaultA = A(TEXT("VaultOver")); HangA = A(TEXT("MM_Zipline_Loop"));
	for (const TCHAR* N : { TEXT("MM_Unarmed_Crouch_Idle"), TEXT("MM_Unarmed_Crouch_Walk_Fwd"), TEXT("MM_Unarmed_Crouch_Walk_Bwd"), TEXT("MM_Unarmed_Crouch_Walk_Left"), TEXT("MM_Unarmed_Crouch_Walk_Right") }) CrouchA.Add(A(N));
	if (UAnimInstance* I = GetMesh()->GetAnimInstance()) I->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	Away();
}

FVector AOWMoleman::Feet() const { return GetActorLocation() - UpV * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }

void AOWMoleman::Pose(const FVector& F, const FVector& Face)
{
	SetActorLocationAndRotation(F + UpV * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), FRotationMatrix::MakeFromZX(UpV, Face).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
}

void AOWMoleman::Upright(const FVector& Want, float Dt)
{
	if (!bOn || IsClimbing()) return;
	const float A = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(UpV, Want), -1.0, 1.0)));
	if (A < 0.02f) return;
	// Turned about the feet, so that nobody is lifted off the floor or pushed into it.
	const FVector F = Feet(), Face = GetActorForwardVector();
	UpV = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(UpV, Want), FMath::Min(1.f, FMath::Max(Dt * 9.f, 0.f))).RotateVector(UpV).GetSafeNormal();
	GetCharacterMovement()->SetGravityDirection(-UpV);
	Pose(F, Face);
}

FVector AOWMoleman::Eye() const
{
	// Still, at the height of a person's eyes; on a climb the body's own motion takes over.
	const FVector Fw = GetActorForwardVector();
	const FVector E = Feet() + UpV * EyeH + Fw * 11.f;
	if (HeadMix <= 0.f) return E;
	const FVector H = GetMesh()->GetBoneLocation(TEXT("spine_05")) + UpV * 24.f + Fw * 12.f;
	return FMath::Lerp(E, E + (H - E).GetClampedToMaxSize(55.f), HeadMix);
}

void AOWMoleman::Away()
{
	bOn = false; ClimbT = -1.f; HeadMix = 0.f;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
}

void AOWMoleman::Stand(const FVector& F, float Yaw, const FVector& InUp)
{
	if (bIsCrouched) UnCrouch();
	UpV = InUp; GetCharacterMovement()->SetGravityDirection(-UpV);
	ClimbT = -1.f; HeadMix = 0.f; bOn = true; EyeH = 156.f;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetActorEnableCollision(true);
	SetActorHiddenInGame(false);
	Pose(F + UpV * 2.f, FRotator(0, Yaw, 0).Vector());
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void AOWMoleman::Drive(const FVector& Move, const FVector& Face, float Speed, bool bWantCrouch)
{
	if (!bOn) return;
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (IsClimbing()) return;
	SetActorRotation(FRotationMatrix::MakeFromZX(UpV, Face).ToQuat());
	AddMovementInput(FVector::VectorPlaneProject(Move, UpV), 1.f, true);
	if (bWantCrouch && !bIsCrouched) Crouch();
	else if (!bWantCrouch && bIsCrouched) UnCrouch();   // the engine itself checks for headroom
}

void AOWMoleman::Digging(float W, float At, float Pitch, const FTransform& Eyes, bool bFirst)
{
	if (UOWMoleAnim* M = Cast<UOWMoleAnim>(GetMesh()->GetAnimInstance())) { M->Dig = DigThird; M->DigW = FMath::SmoothStep(0.f, 1.f, W); M->DigAt = At; M->DigPitch = Pitch; }
	const int32 Head = !bFirst, Own = !(bFirst && W > 0.01f);
	if (Head != HeadShown) { HeadShown = Head; if (Head) GetMesh()->UnHideBoneByName(TEXT("neck_01")); else GetMesh()->HideBoneByName(TEXT("neck_01"), PBO_None); }   // the eyes are where the head is
	if (Own != ArmsShown)
	{
		ArmsShown = Own;
		for (const TCHAR* N : { TEXT("upperarm_l"), TEXT("upperarm_r") }) if (Own) GetMesh()->UnHideBoneByName(N); else GetMesh()->HideBoneByName(N, PBO_None);
		Arms->SetVisibility(!Own);
	}
	if (Own) return;
	Arms->SetPosition(At * (DigFirst ? DigFirst->GetPlayLength() : 1.f), false);
	// They come up from below the edge of sight, and go back there.
	const float Low = 1.f - FMath::SmoothStep(0.f, 1.f, W);
	const FQuat Q = Eyes.GetRotation() * FRotator(-24.f * Low, -90.f, 0.f).Quaternion();
	Arms->SetWorldLocationAndRotation(Eyes.GetLocation() - Q.RotateVector(FVector(0, 20, 156)) - Eyes.GetUnitAxis(EAxis::Z) * 30.f * Low, Q);
}

bool AOWMoleman::MustStoop(const FVector& Move)
{
	const float Dt = GetWorld()->GetDeltaSeconds();
	StoopT = FMath::Max(0.f, StoopT - Dt);
	const FVector Dir = FVector::VectorPlaneProject(Move, UpV).GetSafeNormal();
	if (!bOn || IsClimbing() || Dir.IsZero()) return StoopT > 0.f;
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleStoop), false, this);
	auto Free = [&](float H)
	{
		const FVector C = Feet() + UpV * (H + 20.f);
		FHitResult R;
		return !GetWorld()->SweepSingleByChannel(R, C, C + Dir * 46.f, GetActorQuat(), ECC_Pawn, FCollisionShape::MakeCapsule(Rad - 3.f, H - 2.f), Q, FCollisionResponseParams(GetCapsuleComponent()->GetCollisionResponseToChannels()));
	};
	if (!Free(Half) && Free(HalfLow)) StoopT = 0.5f;
	return StoopT > 0.f;
}

bool AOWMoleman::FindLedge(FHitResult& Top, float& Height) const
{
	const FVector F = Feet(), Fw = GetActorForwardVector(), U = UpV;
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleLedge), false, this);
	FHitResult W;
	bool bWall = false;
	for (float z = 40.f; z < 215.f && !bWall; z += 22.f)
		bWall = GetWorld()->SweepSingleByChannel(W, F + U * z, F + U * z + Fw * (Rad + 62.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(9.f), Q) && !W.bStartPenetrating && FVector::DotProduct(W.ImpactNormal, U) < 0.62;
	if (!bWall) return false;
	const float Near = FMath::Max(0.0, FVector::DotProduct(W.ImpactPoint - F, Fw));
	// Where the top is, and that a person fits on it: the nearest place that does.
	for (float In = 22.f; In < 75.f; In += 13.f)
	{
		const FVector At = F + Fw * (Near + In);
		if (!GetWorld()->SweepSingleByChannel(Top, At + U * 250.f, At + U * 30.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(10.f), Q) || Top.bStartPenetrating || FVector::DotProduct(Top.ImpactNormal, U) < 0.6) continue;
		Height = FVector::DotProduct(Top.ImpactPoint - F, U);
		if (Height < 34.f || Height > 235.f) continue;
		const FVector C = At + U * (Height + HalfLow + 8.f), Over = F + U * (Height + HalfLow + 8.f);
		if (GetWorld()->OverlapBlockingTestByChannel(C, GetActorQuat(), ECC_Pawn, FCollisionShape::MakeCapsule(Rad - 4.f, HalfLow - 2.f), Q)) continue;
		FHitResult Up;   // nothing overhead on the way up
		if (GetWorld()->SweepSingleByChannel(Up, F + U * Half, Over, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(16.f), Q)) continue;
		// Nor anything between here and there: not through a wall, not into a hull.
		if (GetWorld()->SweepSingleByChannel(Up, Over, C, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(16.f), Q)) continue;
		Top.ImpactPoint = At + U * Height;
		return true;
	}
	return false;
}

void AOWMoleman::Spring(bool bHands)
{
	if (!bOn || IsClimbing()) return;
	FHitResult Top; float H = 0.f;
	if (!FindLedge(Top, H) || (!bHands && H > 90.f)) { if (!bIsCrouched) Jump(); return; }
	if (bIsCrouched) UnCrouch();
	ClimbT = 0.f; ClimbH = H; ClimbLen = H < 115.f ? 0.62f : 0.75f + 0.0035f * H; bPulled = false; CrouchNow = -1;
	ClimbBase = Top.GetComponent();
	const FTransform B = ClimbBase.IsValid() ? ClimbBase->GetComponentTransform() : FTransform::Identity;
	ClimbA = B.InverseTransformPosition(Feet()); ClimbB = B.InverseTransformPosition(Top.ImpactPoint + UpV * 2.f);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UAnimInstance* I = GetMesh()->GetAnimInstance())
	{
		I->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
		const bool bHigh = H >= 115.f && HangA;
		if (UAnimSequence* S = bHigh ? HangA.Get() : VaultA.Get()) I->PlaySlotAnimationAsDynamicMontage(S, TEXT("DefaultSlot"), 0.10f, 0.18f, bHigh ? 1.f : S->GetPlayLength() / (ClimbLen + 0.15f), bHigh ? 8 : 1);
	}
}

void AOWMoleman::Scale(UPrimitiveComponent* On, const TArray<FVector>& Points)
{
	if (!bOn || IsClimbing() || Points.Num() < 2) return;
	if (bIsCrouched) UnCrouch();
	Way = Points; WayAt = 0.f; WayLen = 0.f; ClimbBase = On;
	Way.Insert(On->GetComponentTransform().InverseTransformPosition(Feet()), 0);
	for (int32 i = 1; i < Way.Num(); ++i) WayLen += FVector::Dist(Way[i], Way[i - 1]);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UAnimInstance* I = GetMesh()->GetAnimInstance()) if (HangA) I->PlaySlotAnimationAsDynamicMontage(HangA, TEXT("DefaultSlot"), 0.12f, 0.2f, 1.f, 50);
}

void AOWMoleman::Landed(const FHitResult& Hit) { LandedAt = -FVector::DotProduct(GetCharacterMovement()->Velocity, UpV); Super::Landed(Hit); }

void AOWMoleman::Anims()
{
	UAnimInstance* I = GetMesh()->GetAnimInstance();
	if (!I) return;
	int32 Want = -1;
	if (bIsCrouched)
	{
		const FVector V = GetActorTransform().InverseTransformVectorNoScale(GetCharacterMovement()->Velocity);
		Want = V.Size2D() < 12.f ? 0 : FMath::Abs(V.X) >= FMath::Abs(V.Y) ? (V.X > 0 ? 1 : 2) : (V.Y < 0 ? 3 : 4);
	}
	if (Want == CrouchNow) return;
	CrouchNow = Want;
	if (Want < 0) I->StopSlotAnimation(0.2f, TEXT("DefaultSlot"));
	else if (CrouchA[Want]) I->PlaySlotAnimationAsDynamicMontage(CrouchA[Want], TEXT("DefaultSlot"), 0.2f, 0.2f, 1.f, 10000);
}

void AOWMoleman::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bOn) return;
	EyeH = FMath::FInterpTo(EyeH, bIsCrouched ? 100.f : 156.f, Dt, 11.f);
	if (Way.Num())
	{
		// In pulls, one arm and then the other.
		WayAt = FMath::Min(WayLen, WayAt + Dt * (110.f + 90.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 9.f)));
		const FTransform B = ClimbBase.IsValid() ? ClimbBase->GetComponentTransform() : FTransform::Identity;
		float D = WayAt; int32 i = 1;
		while (i < Way.Num() - 1 && D > FVector::Dist(Way[i], Way[i - 1])) { D -= FVector::Dist(Way[i], Way[i - 1]); ++i; }
		const FVector P = B.TransformPosition(FMath::Lerp(Way[i - 1], Way[i], FMath::Clamp(D / FMath::Max(1.0, FVector::Dist(Way[i], Way[i - 1])), 0.0, 1.0)));
		SetActorLocation(P + UpV * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), false, nullptr, ETeleportType::TeleportPhysics);
		if (WayAt < WayLen) return;
		Way.Reset(); CrouchNow = -1;
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		if (UAnimInstance* I = GetMesh()->GetAnimInstance()) I->StopSlotAnimation(0.2f, TEXT("DefaultSlot"));
		return;
	}
	if (!IsClimbing()) { Anims(); return; }
	ClimbT += Dt;
	const FTransform B = ClimbBase.IsValid() ? ClimbBase->GetComponentTransform() : FTransform::Identity;
	const FVector S = B.TransformPosition(ClimbA), E = B.TransformPosition(ClimbB);
	const float u = FMath::Clamp(ClimbT / ClimbLen, 0.f, 1.f);
	// Hands on the edge, pull, then over it; a low thing is one smooth step.
	const bool bHigh = ClimbH >= 115.f;
	const float Up = bHigh ? 0.18f * FMath::SmoothStep(0.f, 0.22f, u) + 0.82f * FMath::SmoothStep(0.20f, 0.82f, u) : FMath::SmoothStep(0.f, 0.72f, u);
	const float On = FMath::SmoothStep(bHigh ? 0.60f : 0.30f, 1.f, u);
	const FVector Rise = UpV * FVector::DotProduct(E - S, UpV), P = S + Rise * Up + (E - S - Rise) * On;
	SetActorLocation(P + UpV * (GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
	HeadMix = FMath::Sin(u * PI) * 0.75f;
	UAnimInstance* I = GetMesh()->GetAnimInstance();
	if (bHigh && u > 0.45f && !bPulled && I && VaultA) { bPulled = true; I->PlaySlotAnimationAsDynamicMontage(VaultA, TEXT("DefaultSlot"), 0.15f, 0.18f, VaultA->GetPlayLength() / (ClimbLen * 0.55f + 0.1f)); }
	if (u < 1.f) return;
	ClimbT = -1.f; HeadMix = 0.f; CrouchNow = -1;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (I) I->StopSlotAnimation(0.18f, TEXT("DefaultSlot"));
	const FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleRoom), false, this);
	if (GetWorld()->OverlapBlockingTestByChannel(GetActorLocation() + UpV * 4.f, GetActorQuat(), ECC_Pawn, FCollisionShape::MakeCapsule(Rad - 4.f, Half - 4.f), Q)) Crouch();
}

void AOWMoleman::FitAnim(UAnimSequence* Anim, USkeleton* To)
{
#if WITH_EDITOR
	if (Anim && To) { Anim->ReplaceSkeleton(To); Anim->MarkPackageDirty(); }
#endif
}

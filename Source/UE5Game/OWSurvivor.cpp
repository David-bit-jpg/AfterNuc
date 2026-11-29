#include "OWSurvivor.h"
#include "OWTown.h"
#include "TDTypes.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "EngineUtils.h"

namespace
{
	// 2:1 dimetric projection, the classic isometric pixel-art angle (Zomboid uses the same family of views).
	const FRotator IsoView(-30.f, 45.f, 0.f);
}

AOWSurvivor::AOWSurvivor()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(32.f, 90.f);
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 720.f, 0);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxStepHeight = 30.f;

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(RootComponent);
	Arm->SetUsingAbsoluteRotation(true);
	Arm->SetWorldRotation(IsoView);
	Arm->TargetArmLength = 6000.f;
	Arm->bDoCollisionTest = false;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 10.f;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->ProjectionMode = ECameraProjectionMode::Orthographic;
	Camera->OrthoWidth = OrthoWidth;
	Camera->bAutoCalculateOrthoPlanes = true;
}

void AOWSurvivor::BeginPlay()
{
	Super::BeginPlay();
	TargetOrtho = OrthoWidth;
	Cutaway = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/World/Materials/MPC_Cutaway.MPC_Cutaway"));
	for (TActorIterator<AOWTown> It(GetWorld()); It; ++It) { Town = *It; break; }

	// KayKit mannequin on the shared medium rig, with the rig's idle / walk / run clips.
	// Epic's realistic-proportion mannequin (template resources copied into /Game/Characters).
	if (USkeletalMesh* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
	{
		GetMesh()->SetSkeletalMeshAsset(Manny);
		GetMesh()->SetRelativeLocation(FVector(0, 0, -90.f));
		GetMesh()->SetRelativeRotation(FRotator(0, -90.f, 0));
		GetMesh()->SetRelativeScale3D(FVector(1.f));
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		IdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
		WalkAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
		RunAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd.MF_Unarmed_Jog_Fwd"));
	}
	else if (USkeletalMesh* Body = TD::ArtSkeletal(TEXT("Survivor")))
	{
		GetMesh()->SetSkeletalMeshAsset(Body);
		GetMesh()->SetRelativeLocation(FVector(0, 0, -90.f));
		GetMesh()->SetRelativeRotation(FRotator(0, -90.f, 0));
		GetMesh()->SetRelativeScale3D(FVector(80.f)); // KayKit rig is in metres
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		IdleAnim = TD::ArtAnim(TEXT("Rig_Medium_General_Anim_Idle_A"));
		WalkAnim = TD::ArtAnim(TEXT("Rig_Medium_MovementBasic_Anim_Walking_A"));
		RunAnim = TD::ArtAnim(TEXT("Rig_Medium_MovementBasic_Anim_Running_A"));
	}
	UpdateAnim(0.f);
}

void AOWSurvivor::UpdateAnim(float Speed)
{
	UAnimSequence* Want = Speed > 380.f ? RunAnim : (Speed > 20.f ? WalkAnim : IdleAnim);
	if (Want && Want != CurrentAnim)
	{
		GetMesh()->PlayAnimation(Want, true);
		CurrentAnim = Want;
	}
	if (CurrentAnim == WalkAnim) GetMesh()->SetPlayRate(FMath::Clamp(Speed / 230.f, 0.5f, 1.5f));
	else if (CurrentAnim == RunAnim) GetMesh()->SetPlayRate(FMath::Clamp(Speed / 480.f, 0.6f, 1.4f));
	else GetMesh()->SetPlayRate(1.f);
}

void AOWSurvivor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Screen-relative movement: W goes "up" the screen (north-west in world space).
		const FVector Fwd = FRotator(0, IsoView.Yaw, 0).Vector();
		const FVector Right = FRotator(0, IsoView.Yaw + 90.f, 0).Vector();
		FVector In = FVector::ZeroVector;
		if (PC->IsInputKeyDown(EKeys::W)) In += Fwd;
		if (PC->IsInputKeyDown(EKeys::S)) In -= Fwd;
		if (PC->IsInputKeyDown(EKeys::D)) In += Right;
		if (PC->IsInputKeyDown(EKeys::A)) In -= Right;
		GetCharacterMovement()->MaxWalkSpeed = PC->IsInputKeyDown(EKeys::LeftShift) ? RunSpeed : WalkSpeed;
		if (!In.IsNearlyZero()) AddMovementInput(In.GetSafeNormal());
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) TargetOrtho = FMath::Max(900.f, TargetOrtho * 0.85f);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) TargetOrtho = FMath::Min(9000.f, TargetOrtho / 0.85f);
	}
	Camera->OrthoWidth = FMath::FInterpTo(Camera->OrthoWidth, TargetOrtho, DeltaSeconds, 10.f);
	UpdateAnim(GetVelocity().Size2D());
	UpdateCutaway();
}

void AOWSurvivor::UpdateCutaway()
{
	if (!Cutaway) return;
	const FVector P = GetActorLocation() - FVector(0, 0, 90.f); // feet
	const FVector Fwd = IsoView.Vector();
	UKismetMaterialLibrary::SetVectorParameterValue(this, Cutaway, TEXT("PlayerPos"), FLinearColor(P.X, P.Y, P.Z, 1.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, Cutaway, TEXT("CamFwd"), FLinearColor(Fwd.X, Fwd.Y, Fwd.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, Cutaway, TEXT("CutRadius"), CutRadius);
	// Inside a building: hide its roof (and anything above the walls) like Zomboid does.
	FLinearColor Lo(0, 0, 0, 0), Hi(0, 0, 0, 0);
	if (Town.IsValid())
	{
		const int32 B = Town->FindBuildingAt(GetActorLocation());
		if (B != INDEX_NONE)
		{
			const FOWBuilding& Bd = Town->Buildings[B];
			Lo = FLinearColor(Bd.Min.X - 60.f, Bd.Min.Y - 60.f, 0, 1);
			Hi = FLinearColor(Bd.Max.X + 60.f, Bd.Max.Y + 60.f, 0, 1);
		}
	}
	UKismetMaterialLibrary::SetVectorParameterValue(this, Cutaway, TEXT("HideMin"), Lo);
	UKismetMaterialLibrary::SetVectorParameterValue(this, Cutaway, TEXT("HideMax"), Hi);
}

AOWTownGameMode::AOWTownGameMode()
{
	DefaultPawnClass = AOWSurvivor::StaticClass();
	PlayerControllerClass = AOWTownController::StaticClass();
}

AOWTownController::AOWTownController()
{
	bShowMouseCursor = true;
}

void AOWTownController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
}

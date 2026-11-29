#include "OWPixelSurvivor.h"
#include "OWPixelTown.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Kismet/KismetSystemLibrary.h"
#include "EngineUtils.h"

AOWPixelSurvivor::AOWPixelSurvivor()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(28.f, 90.f);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* CM = GetCharacterMovement();
	CM->bOrientRotationToMovement = true;
	CM->RotationRate = FRotator(0.f, 720.f, 0.f);
	CM->MaxWalkSpeed = WalkSpeed;
	CM->MaxAcceleration = 2600.f;
	CM->BrakingDecelerationWalking = 2600.f;
	CM->GroundFriction = 12.f;
	CM->MaxStepHeight = 20.f;

	// The survivor: Manny wearing the pixel denim + leather tiles.
	if (USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
	{
		GetMesh()->SetSkeletalMesh(SK);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -90.f), FRotator(0, -90.f, 0));
		if (UClass* ABP = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"))) GetMesh()->SetAnimInstanceClass(ABP);
		if (UMaterialInterface* M0 = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_Px_Char0.MI_Px_Char0"))) GetMesh()->SetMaterial(0, M0);
		if (UMaterialInterface* M1 = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/MI_Px_Char1.MI_Px_Char1"))) GetMesh()->SetMaterial(1, M1);
	}

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(RootComponent);
	Arm->SetUsingAbsoluteRotation(true);   // the camera turns on its own, not with the character
	Arm->TargetArmLength = 4000.f;
	Arm->bDoCollisionTest = false;
	Arm->bEnableCameraLag = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Camera->SetOrthoWidth(ViewWidth);
	Camera->bAutoCalculateOrthoPlanes = false;
	Camera->SetOrthoNearClipPlane(10.f);
	Camera->SetOrthoFarClipPlane(20000.f);
}

void AOWPixelSurvivor::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWPixelTown> It(GetWorld()); It; ++It) { Town = *It; break; }
	SmoothYaw = CameraYaw;
	ApplyPixelSettings();
}

void AOWPixelSurvivor::ApplyPixelSettings()
{
	// Full-resolution render; the pixels come from the pixel textures. No anti-aliasing (it would blur texel edges).
	const int32 N = FMath::Clamp(PixelSize, 1, 8);
	auto Cmd = [this](const FString& C) { UKismetSystemLibrary::ExecuteConsoleCommand(this, C, nullptr); };
	Cmd(FString::Printf(TEXT("r.ScreenPercentage %.3f"), 100.f / N));
	Cmd(TEXT("r.AntiAliasingMethod 0"));
	Cmd(TEXT("r.Upscale.Quality 0"));
	Cmd(TEXT("r.MotionBlurQuality 0"));
	Cmd(TEXT("r.DefaultFeature.MotionBlur 0"));
	AppliedPixelSize = N;
}

void AOWPixelSurvivor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (PixelSize != AppliedPixelSize) ApplyPixelSettings();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Camera turn: hold Q / E, or drag with the right / middle mouse button.
		float Turn = 0.f;
		if (PC->IsInputKeyDown(EKeys::Q)) Turn -= TurnRate * DeltaSeconds;
		if (PC->IsInputKeyDown(EKeys::E)) Turn += TurnRate * DeltaSeconds;
		if (PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::MiddleMouseButton))
		{
			float DX = 0.f, DY = 0.f;
			PC->GetInputMouseDelta(DX, DY);
			Turn += DX * 0.4f;
		}
		CameraYaw += Turn + DebugSpin * DeltaSeconds;
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Zoom = FMath::Min(4, Zoom + 1);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Zoom = FMath::Max(1, Zoom - 1);
		// Pixel-perfect width: viewport pixels / (texels per cm * screen pixels per texel).
		int32 VX = 0, VY = 0;
		PC->GetViewportSize(VX, VY);
		if (VX > 0) ViewWidth = VX * 100.f / (TexelsPerMeter * FMath::Max(1, Zoom));

		// Screen-relative WASD: W moves away from the camera, whatever way it faces.
		const FRotator CamYaw(0.f, SmoothYaw, 0.f);
		const FVector Fwd = CamYaw.Vector(), Rt = FRotator(0.f, SmoothYaw + 90.f, 0.f).Vector();
		FVector In = FVector::ZeroVector;
		if (PC->IsInputKeyDown(EKeys::W)) In += Fwd;
		if (PC->IsInputKeyDown(EKeys::S)) In -= Fwd;
		if (PC->IsInputKeyDown(EKeys::D)) In += Rt;
		if (PC->IsInputKeyDown(EKeys::A)) In -= Rt;
		GetCharacterMovement()->MaxWalkSpeed = PC->IsInputKeyDown(EKeys::LeftShift) ? RunSpeed : WalkSpeed;
		if (!In.IsNearlyZero()) AddMovementInput(In.GetSafeNormal());
	}
	// Ease the camera toward the target yaw so turns feel smooth even with keyboard steps.
	SmoothYaw += FMath::FindDeltaAngleDegrees(SmoothYaw, CameraYaw) * (1.f - FMath::Exp(-14.f * DeltaSeconds));
	Arm->SetWorldRotation(FRotator(CameraPitch, SmoothYaw, 0.f));
	Camera->SetOrthoWidth(ViewWidth);
	if (Town.IsValid()) Town->UpdateView3D(GetActorLocation() - FVector(0, 0, 90.f), Camera->GetForwardVector(), GetActorRotation().Yaw, DeltaSeconds);
}

AOWPixelGameMode::AOWPixelGameMode()
{
	DefaultPawnClass = AOWPixelSurvivor::StaticClass();
}

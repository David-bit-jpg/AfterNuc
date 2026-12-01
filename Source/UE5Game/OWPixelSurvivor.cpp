#include "OWPixelSurvivor.h"
#include "OWPixelTown.h"
#include "OWPixelRover.h"
#include "OWDrillRig.h"
#include "OWFreeSpot.h"
#include "OWMole.h"
#include "TimerManager.h"
#include "Engine/Engine.h"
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
	for (TActorIterator<AOWPixelRover> It(GetWorld()); It; ++It) { Rover = *It; break; }
	for (TActorIterator<AOWDrillRig> It(GetWorld()); It; ++It) { Rig = *It; break; }
	for (TActorIterator<AOWMole> It(GetWorld()); It; ++It) { Mole = *It; break; }
	SmoothYaw = CameraYaw;
	SmoothPitch = CameraPitch;
	ApplyPixelSettings();
	// Once the town is built: if the start point is inside a fence / wall / car, step to the nearest clear spot.
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		FVector P = GetActorLocation();
		if (Mole.IsValid() && Mole->AtBase()) P = Mole->BaseStart();   // the game starts in the station
		P.Z = FMath::Max(P.Z, 100.f);
		if (OWFreeSpot::Find(GetWorld(), P, FQuat::Identity, FCollisionShape::MakeCapsule(32.f, 90.f), this, 800.f, P))
			SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	}), 0.2f, false);
}

void AOWPixelSurvivor::ApplyPixelSettings()
{
	// Full-resolution render; the pixels come from the pixel textures. No anti-aliasing (it would blur texel edges).
	const int32 N = FMath::Clamp(PixelSize, 1, 8);
	auto Cmd = [this](const FString& C) { UKismetSystemLibrary::ExecuteConsoleCommand(this, C, nullptr); };
	Cmd(FString::Printf(TEXT("r.ScreenPercentage %.3f"), 100.f / N));
	Cmd(TEXT("r.AntiAliasingMethod 0"));
	Cmd(TEXT("r.Ortho.AllowNearPlaneCorrection 0"));   // or the engine clips away the whole soil slice (black screen)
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
		if (bAllowCameraTurn && PC->IsInputKeyDown(EKeys::Q)) Turn -= TurnRate * DeltaSeconds;
		if (bAllowCameraTurn && PC->IsInputKeyDown(EKeys::E)) Turn += TurnRate * DeltaSeconds;
		// Hold the right mouse button: left / right turns the camera, up / down raises or lowers it (pitch).
		// The middle button only turns.
		// Off by default (bMouseDragCamera): the camera turns with Q / E; kept for a later settings menu.
		const bool bRMB = bMouseDragCamera && PC->IsInputKeyDown(EKeys::RightMouseButton), bMMB = bMouseDragCamera && PC->IsInputKeyDown(EKeys::MiddleMouseButton);
		if (bRMB || bMMB)
		{
			float DX = 0.f, DY = 0.f;
			PC->GetInputMouseDelta(DX, DY);
			Turn += DX * DragSensitivity;
			if (bRMB) CameraPitch = FMath::Clamp(CameraPitch - DY * DragSensitivity, FMath::Min(MinPitch, MaxPitch), FMath::Max(MinPitch, MaxPitch));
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
		bool bDriving = false;
		if (Mole.IsValid()) bDriving = Mole->PlayerTick(this, PC, DeltaSeconds);
		bFUsed = DrillInput(PC, bDriving);
		if (!bDriving) RoverInput(PC, DeltaSeconds, bDriving);
		if (!bDriving && !In.IsNearlyZero()) AddMovementInput(In.GetSafeNormal());
	}
	// Ease the camera toward the target yaw so turns feel smooth even with keyboard steps.
	SmoothYaw += FMath::FindDeltaAngleDegrees(SmoothYaw, CameraYaw) * (1.f - FMath::Exp(-14.f * DeltaSeconds));
	SmoothPitch += (CameraPitch - SmoothPitch) * (1.f - FMath::Exp(-14.f * DeltaSeconds));
	// Into the soil the camera swings down to a side view of the slice; the near clip plane cuts away everything in
	// front of it (ground, houses), so the earth is seen in section.
	const bool bSide = Mole.IsValid() && Mole->SideView();
	SideBlend = FMath::FInterpConstantTo(SideBlend, bSide ? 1.f : 0.f, DeltaSeconds, 0.8f);
	const bool bBaseView = Mole.IsValid() && Mole->AtBase();
	if (bBaseView) SideBlend = 0.f;
	const float S = FMath::SmoothStep(0.f, 1.f, SideBlend);
	const bool bMoleCam = Mole.IsValid() && Mole->HasCrew();
	MoleWidth = FMath::FInterpTo(MoleWidth, (bMoleCam && Mole->AtHelm() ? 3700.f : 1900.f) / FMath::Max(1, Zoom), DeltaSeconds, 3.f);
	Arm->SetWorldRotation(FRotator(FMath::Lerp(SmoothPitch, -6.f, S), SmoothYaw + FMath::FindDeltaAngleDegrees(SmoothYaw, -90.f) * S, 0.f));
	Arm->TargetOffset = bMoleCam ? Mole->GetActorLocation() - GetActorLocation() : FVector::ZeroVector;
	// (done by moving the camera right up to the slice: an ortho image does not change with distance)
	Arm->TargetArmLength = S > 0.97f ? 260.f : 4000.f;
	Camera->SetOrthoNearClipPlane(S > 0.97f ? -300.f : 10.f);
	Camera->SetOrthoWidth(FMath::Lerp(bMoleCam ? FMath::Max(ViewWidth, 2600.f) : ViewWidth, MoleWidth, S));
	if (Town.IsValid() && !bBaseView) Town->UpdateView3D(GetActorLocation() - FVector(0, 0, 90.f), Camera->GetForwardVector(), GetActorRotation().Yaw, DeltaSeconds);
}

bool AOWPixelSurvivor::DrillInput(APlayerController* PC, bool& bDriving)
{
	AOWDrillRig* D = Rig.Get();
	if (!D) return false;
	bool bUsedF = false;
	if (PC->WasInputKeyJustPressed(EKeys::F) && (D->IsDriver(this) || FVector::Dist2D(GetActorLocation(), D->GetActorLocation()) < 260.f))
	{
		bUsedF = true;
		const bool bWas = D->IsDriver(this);
		D->Interact(this);
		if (bWas)
		{
			SetActorLocation(D->ExitLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			SetActorHiddenInGame(false);
		}
		else
		{
			GetCharacterMovement()->SetMovementMode(MOVE_Flying);
			SetActorHiddenInGame(true);
		}
	}
	bDriving = D->IsDriver(this);
	if (bDriving)
	{
		// Screen-relative: W pushes the rig "up the screen" (its own forward is turned with A/D, tank style).
		const float Th = (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f);
		const float St = (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f);
		D->SetDrive(Th, St);
		if (PC->WasInputKeyJustPressed(EKeys::C)) D->Descend();
		if (PC->WasInputKeyJustPressed(EKeys::X)) D->Ascend();
		SetActorLocationAndRotation(D->SeatLocation(), D->GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
	}
	if (GEngine)
	{
		const float Dist = FVector::Dist2D(GetActorLocation(), D->GetActorLocation());
		GEngine->AddOnScreenDebugMessage(9003, 0.f, FColor(255, 214, 140), D->StatusText());
		GEngine->AddOnScreenDebugMessage(9004, 0.f, FColor(200, 200, 200), bDriving
			? TEXT("Drill rig: W/S forward/back (drives into rock = drills), A/D turn, C drill down a layer, X drill up, F get out")
			: (Dist < 260.f ? TEXT("F: get into the drill rig") : TEXT("")));
	}
	return bUsedF;
}

void AOWPixelSurvivor::RoverInput(APlayerController* PC, float DeltaSeconds, bool& bDriving)
{
	AOWPixelRover* R = Rover.Get();
	if (!R) return;
	// F: seat / airlock. While seated: W/S throttle, A/D steer, the survivor rides in the seat. Hold R: repair.
	if (PC->WasInputKeyJustPressed(EKeys::F) && !bFUsed)
	{
		R->Interact(this);
		GetCharacterMovement()->SetMovementMode(R->IsDriver(this) ? MOVE_Flying : MOVE_Walking);
		if (!R->IsDriver(this)) GetCharacterMovement()->StopMovementImmediately();
	}
	if (PC->WasInputKeyJustPressed(EKeys::B)) R->DebugBreach();
	bDriving = R->IsDriver(this);
	if (bDriving)
	{
		const float Th = (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f);
		const float St = (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f);
		R->SetDrive(Th, St);
		SetActorLocationAndRotation(R->SeatLocation(), R->GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
	}
	float RepairP = -1.f;
	if (PC->IsInputKeyDown(EKeys::R)) RepairP = R->Repair(GetActorLocation(), DeltaSeconds);
	// Readout (top left): where you are, air, radiation, outside radiation, controls.
	if (GEngine)
	{
		float Air = 0.f, Rad = 0.f; FString Where;
		R->GetReadings(GetActorLocation(), Air, Rad, Where);
		const FColor C = Rad > 25.f || Air < 40.f ? FColor(255, 90, 70) : (Rad > 10.f || Air < 70.f ? FColor(255, 210, 80) : FColor(150, 255, 150));
		GEngine->AddOnScreenDebugMessage(9001, 0.f, C, FString::Printf(TEXT("%s   AIR %d%%   RAD %.1f   (outside RAD %.1f)%s"), *Where, FMath::RoundToInt(Air), Rad,
			R->OutsideRadiation(GetActorLocation()), RepairP >= 0.f ? *FString::Printf(TEXT("   repairing %d%%"), FMath::RoundToInt(RepairP * 100.f)) : TEXT("")));
		GEngine->AddOnScreenDebugMessage(9002, 0.f, FColor(200, 200, 200), bDriving
			? TEXT("Driving: W/S throttle, A/D steer, F leave seat")
			: TEXT("F: driver seat (cab) / airlock door (rear)   hold R: repair breach   B: test breach"));
	}
}

AOWPixelGameMode::AOWPixelGameMode()
{
	DefaultPawnClass = AOWPixelSurvivor::StaticClass();
}

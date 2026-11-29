#include "OWSpriteSurvivor.h"
#include "OWSpriteTown.h"
#include "OWSurvivor.h"
#include "IsoSprite/IsoSpriteTypes.h"
#include "IsoSprite/IsoPixelCameraComponent.h"
#include "IsoSprite/IsoSpriteAnimComponent.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Camera/PlayerCameraManager.h"

using namespace IsoSprite;

AOWSpriteSurvivor::AOWSpriteSurvivor()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(28.f, 90.f);
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxStepHeight = 20.f;
	// Crisp, game-like control: reach full speed and stop within a few frames, no ice-skating.
	GetCharacterMovement()->MaxAcceleration = 2600.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2600.f;
	GetCharacterMovement()->GroundFriction = 12.f;
	GetMesh()->SetVisibility(false);
	Sprite = CreateDefaultSubobject<UIsoSpriteAnimComponent>(TEXT("Sprite"));
	Sprite->SetupAttachment(RootComponent);
	Camera = CreateDefaultSubobject<UIsoPixelCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
}

void AOWSpriteSurvivor::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWSpriteTown> It(GetWorld()); It; ++It) { Town = *It; break; }
	BaseGrade = Camera->Grade;
}

void AOWSpriteSurvivor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Screen-relative WASD (W = up the screen = +X+Y in world).
		const FVector Fwd = FRotator(0, ViewRotation.Yaw, 0).Vector(), Rt = FRotator(0, ViewRotation.Yaw + 90.f, 0).Vector();
		FVector In = FVector::ZeroVector;
		if (PC->IsInputKeyDown(EKeys::W)) In += Fwd;
		if (PC->IsInputKeyDown(EKeys::S)) In -= Fwd;
		if (PC->IsInputKeyDown(EKeys::D)) In += Rt;
		if (PC->IsInputKeyDown(EKeys::A)) In -= Rt;
		GetCharacterMovement()->MaxWalkSpeed = PC->IsInputKeyDown(EKeys::LeftShift) ? RunSpeed : WalkSpeed;
		if (DebugWalkTurnRate != 0.f) { const float T = GetWorld()->GetTimeSeconds() * DebugWalkTurnRate; In = FRotator(0, T, 0).Vector(); }
		if (!In.IsNearlyZero() && !bMoveLocked) AddMovementInput(In.GetSafeNormal());
		if (PC->WasInputKeyJustPressed(EKeys::Q)) RequestRotate(1);
		if (PC->WasInputKeyJustPressed(EKeys::E)) RequestRotate(-1);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Camera->SetZoom(Camera->Zoom + 1);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Camera->SetZoom(Camera->Zoom - 1);
	}
	// Quick black-out around a view rotation: the map rebuild happens while the screen is black.
	if (bFadingOut || Fade > 0.f)
	{
		if (bFadingOut)
		{
			Fade = FMath::Min(1.f, Fade + DeltaSeconds / FMath::Max(0.01f, RotateFadeOut));
			if (Fade >= 1.f) { RotateView(PendingRotate); PendingRotate = 0; bFadingOut = false; }
		}
		else Fade = FMath::Max(0.f, Fade - FMath::Min(DeltaSeconds, 1.f / 30.f) / FMath::Max(0.01f, RotateFadeIn));   // the rebuild frame is long: do not let it skip the fade-in
		Camera->Grade = BaseGrade * (1.f - Fade);
		Camera->Grade.A = BaseGrade.A;
	}
	if (Town.IsValid()) Town->UpdateView(GetActorLocation() - FVector(0, 0, 90.f), Sprite->Facing * 45.f, DeltaSeconds);
}

void AOWSpriteSurvivor::RequestRotate(int32 Steps)
{
	// Our post-process replaces the tonemapper, so the engine camera fade never shows; fade through the camera Grade.
	PendingRotate += Steps;   // presses during the fade add up
	bFadingOut = true;
}

void AOWSpriteSurvivor::RotateView(int32 Steps)
{
	if (!Town.IsValid() || !Town->Map) return;
	const int32 K = ((Steps % 4) + 4) % 4;
	// The map turns under the player: move the player to the same spot in the turned map, turn velocity and facing too,
	// so the character stays on screen where it was, facing the same way relative to the world.
	const FVector NewPos = Town->Map->RotateWorldPoint(GetActorLocation(), K);
	Town->Map->RotateView(K);
	SetActorLocation(NewPos, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FRotator(0.f, 90.f * K, 0.f).RotateVector(GetCharacterMovement()->Velocity);
	Sprite->Facing = (Sprite->Facing + 2 * K) % 8;
}

AOWSpriteGameMode::AOWSpriteGameMode()
{
	DefaultPawnClass = AOWSpriteSurvivor::StaticClass();
	PlayerControllerClass = AOWTownController::StaticClass();
}

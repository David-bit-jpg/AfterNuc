#include "TDPlayerController.h"
#include "TDGameMode.h"
#include "TDBuildSlot.h"
#include "TDTower.h"
#include "TDPath.h"
#include "TDCameraPawn.h"
#include "TDHud.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Widgets/SWeakWidget.h"

ATDPlayerController::ATDPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
	DefaultMouseCursor = EMouseCursor::Default;
	SetTickableWhenPaused(true);
	bShouldPerformFullTickWhenPaused = true;
}

void ATDPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;

	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	if (GEngine && GEngine->GameViewport)
	{
		Hud = SNew(STDHud).Owner(this);
		GEngine->GameViewport->AddViewportWidgetContent(Hud.ToSharedRef(), 10);
	}

	// Frame the middle of the road.
	if (APawn* P = GetPawn())
	{
		P->SetActorLocation(FVector(0, 200, 0));
	}
}

void ATDPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Hud.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
	}
	Hud.Reset();
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	Super::EndPlay(Reason);
}

ATDGameMode* ATDPlayerController::GetTDGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ATDGameMode>() : nullptr;
}

bool ATDPlayerController::WorldToSlate(const FVector& World, FVector2D& Out) const
{
	FVector2D Pixel;
	if (!ProjectWorldLocationToScreen(World, Pixel, true)) return false;
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(const_cast<ATDPlayerController*>(this));
	Out = Pixel / FMath::Max(Scale, 0.01f);
	return true;
}

void ATDPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (IsPaused()) return;
	// Real-time camera regardless of game speed.
	const float RealDt = DeltaTime / FMath::Max(0.01f, UGameplayStatics::GetGlobalTimeDilation(this));
	HandleCamera(RealDt);
	HandleMouse();

	// Hotkeys.
	if (WasInputKeyJustPressed(EKeys::One)) BuildOnSelected(ETDTowerType::Archer);
	if (WasInputKeyJustPressed(EKeys::Two)) BuildOnSelected(ETDTowerType::Cannon);
	if (WasInputKeyJustPressed(EKeys::Three)) BuildOnSelected(ETDTowerType::Mage);
	if (WasInputKeyJustPressed(EKeys::U)) UpgradeSelected();
	if (WasInputKeyJustPressed(EKeys::SpaceBar)) CallWave();
	if (WasInputKeyJustPressed(EKeys::F)) ToggleSpeed();
	if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::RightMouseButton)) ClearSelection();
}

void ATDPlayerController::HandleCamera(float DeltaTime)
{
	APawn* P = GetPawn();
	if (!P) return;
	ATDCameraPawn* Cam = Cast<ATDCameraPawn>(P);

	FVector2D Move = FVector2D::ZeroVector;
	if (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up)) Move.Y -= 1.f;     // screen-up is world -Y
	if (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down)) Move.Y += 1.f;
	if (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left)) Move.X -= 1.f;
	if (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) Move.X += 1.f;

	// Edge scrolling.
	float MX, MY; int32 VX, VY;
	if (GetMousePosition(MX, MY))
	{
		GetViewportSize(VX, VY);
		const float Edge = 12.f;
		if (VX > 0 && VY > 0)
		{
			if (MX < Edge) Move.X -= 1.f;
			if (MX > VX - Edge) Move.X += 1.f;
			if (MY < Edge) Move.Y -= 1.f;
			if (MY > VY - Edge) Move.Y += 1.f;
		}
	}

	const float ZoomFactor = Cam ? Cam->Arm->TargetArmLength / 5200.f : 1.f;
	FVector L = P->GetActorLocation() + FVector(Move.X, Move.Y, 0).GetClampedToMaxSize(1.f) * PanSpeed * ZoomFactor * DeltaTime;
	L.X = FMath::Clamp(L.X, CameraBounds.Min.X, CameraBounds.Max.X);
	L.Y = FMath::Clamp(L.Y, CameraBounds.Min.Y, CameraBounds.Max.Y);
	P->SetActorLocation(L);

	if (Cam)
	{
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) TargetArm -= 350.f;
		if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) TargetArm += 350.f;
		TargetArm = FMath::Clamp(TargetArm, ZoomRange.X, ZoomRange.Y);
		Cam->Arm->TargetArmLength = FMath::FInterpTo(Cam->Arm->TargetArmLength, TargetArm, DeltaTime, 8.f);
	}
}

void ATDPlayerController::HandleMouse()
{
	FHitResult Hit;
	GetHitResultUnderCursor(ECC_Visibility, false, Hit);
	AActor* A = Hit.GetActor();

	ATDBuildSlot* Slot = Cast<ATDBuildSlot>(A);
	ATDTower* Tower = Cast<ATDTower>(A);
	if (Slot && Slot->Tower) { Tower = Slot->Tower; Slot = nullptr; }

	if (HoveredSlot.Get() != Slot)
	{
		if (HoveredSlot.IsValid()) HoveredSlot->SetHovered(false);
		HoveredSlot = Slot;
		if (Slot) Slot->SetHovered(true);
	}
	CurrentMouseCursor = (Slot || Tower) ? EMouseCursor::Hand : EMouseCursor::Default;

	if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		if (Slot) SelectSlot(Slot);
		else if (Tower) SelectTower(Tower);
		else ClearSelection();
	}
}

void ATDPlayerController::SelectSlot(ATDBuildSlot* Slot)
{
	ClearSelection();
	SelectedSlot = Slot;
	Slot->SetSelected(true);
}

void ATDPlayerController::SelectTower(ATDTower* Tower)
{
	ClearSelection();
	SelectedTower = Tower;
	Tower->ShowRange(true);
}

void ATDPlayerController::ClearSelection()
{
	if (SelectedSlot.IsValid()) SelectedSlot->SetSelected(false);
	if (SelectedTower.IsValid()) SelectedTower->ShowRange(false);
	SelectedSlot = nullptr;
	SelectedTower = nullptr;
}

void ATDPlayerController::BuildOnSelected(ETDTowerType Type)
{
	ATDGameMode* GM = GetTDGameMode();
	ATDBuildSlot* Slot = SelectedSlot.Get();
	if (!GM || !Slot) return;
	if (GM->TryBuild(Slot, Type))
	{
		ATDTower* T = Slot->Tower;
		ClearSelection();
		if (T) SelectTower(T);
	}
}

void ATDPlayerController::UpgradeSelected()
{
	if (ATDGameMode* GM = GetTDGameMode())
	{
		if (SelectedTower.IsValid() && GM->TryUpgrade(SelectedTower.Get()))
		{
			SelectedTower->ShowRange(true);
		}
	}
}

void ATDPlayerController::SellSelected()
{
	ATDGameMode* GM = GetTDGameMode();
	ATDTower* T = SelectedTower.Get();
	if (!GM || !T) return;
	ClearSelection();
	GM->Sell(T);
}

void ATDPlayerController::CallWave()
{
	if (ATDGameMode* GM = GetTDGameMode()) GM->CallNextWave();
}

void ATDPlayerController::ToggleSpeed()
{
	GameSpeed = GameSpeed > 1.5f ? 1.f : 2.f;
	UGameplayStatics::SetGlobalTimeDilation(this, GameSpeed);
}

void ATDPlayerController::RestartLevel()
{
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
}

void ATDPlayerController::ChooseDecree(int32 Index)
{
	if (ATDGameMode* GM = GetTDGameMode()) GM->ChooseDecree(Index);
}

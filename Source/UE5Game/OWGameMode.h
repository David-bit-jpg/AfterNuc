#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "OWFortress.h"
#include "OWGameMode.generated.h"

class AOWWorldMap;
class STextBlock;
class SWidget;
class SVerticalBox;

/** Open-world mode: overhead camera, the mobile fortress and the world map. */
UCLASS()
class UE5GAME_API AOWGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWGameMode();
};

/**
 * Overhead camera plus fortress controls:
 * WASD / screen edge pan, wheel zoom, F focus the fortress, right-click drive there,
 * 1-7 pick a module, left-click the deck to build, X then left-click to demolish,
 * P (or clicking a power bay) opens the power panel to choose what drives each bay.
 */
UCLASS()
class UE5GAME_API AOWPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	AOWPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, Category = "OW") float PanSpeed = 2600.f;
	UPROPERTY(EditAnywhere, Category = "OW") FVector2D ZoomRange = FVector2D(1100.f, 9000.f);

private:
	void UpdateCamera(float DeltaTime);
	void HandleInput();
	void RefreshHud();
	void TogglePowerPanel(bool bOpen, int32 FocusModule = INDEX_NONE);
	void RebuildPowerPanel();
	bool IsCursorOverUi() const;

	TWeakObjectPtr<AOWFortress> Fortress;
	TWeakObjectPtr<AOWWorldMap> World;
	TSharedPtr<STextBlock> HudText;
	TSharedPtr<SWidget> HudRoot;
	TSharedPtr<SWidget> PowerPanel;
	TSharedPtr<SVerticalBox> PowerRows;
	TSharedPtr<STextBlock> PowerSummary;
	int32 FocusBay = INDEX_NONE;
	EOWModule Selected = EOWModule::Tower;
	bool bDemolish = false;
	float TargetArm = 2600.f;
	float HudTimer = 0.f;
	FText LastMessage;
};

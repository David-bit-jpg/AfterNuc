#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TDTypes.h"
#include "TDPlayerController.generated.h"

class ATDBuildSlot;
class ATDTower;
class ATDGameMode;
class STDHud;

UCLASS()
class UE5GAME_API ATDPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATDPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void PlayerTick(float DeltaTime) override;

	// UI actions
	void BuildOnSelected(ETDTowerType Type);
	void UpgradeSelected();
	void SellSelected();
	void CallWave();
	void ToggleSpeed();
	void RestartLevel();
	void ChooseDecree(int32 Index);
	void ClearSelection();

	ATDGameMode* GetTDGameMode() const;
	ATDBuildSlot* GetSelectedSlot() const { return SelectedSlot.Get(); }
	ATDTower* GetSelectedTower() const { return SelectedTower.Get(); }
	float GetGameSpeed() const { return GameSpeed; }

	/** World position -> Slate units in the viewport. Returns false if behind the camera. */
	bool WorldToSlate(const FVector& World, FVector2D& Out) const;

	UPROPERTY(EditAnywhere, Category = "TD") float PanSpeed = 2600.f;
	UPROPERTY(EditAnywhere, Category = "TD") FVector2D ZoomRange = FVector2D(2200.f, 7600.f);
	UPROPERTY(EditAnywhere, Category = "TD") FBox2D CameraBounds = FBox2D(FVector2D(-3200, -2400), FVector2D(3200, 1800));

private:
	void HandleCamera(float DeltaTime);
	void HandleMouse();
	void SelectSlot(ATDBuildSlot* Slot);
	void SelectTower(ATDTower* Tower);

	TSharedPtr<STDHud> Hud;
	TWeakObjectPtr<ATDBuildSlot> SelectedSlot;
	TWeakObjectPtr<ATDTower> SelectedTower;
	TWeakObjectPtr<ATDBuildSlot> HoveredSlot;
	float TargetArm = 5200.f;
	float GameSpeed = 1.f;
};

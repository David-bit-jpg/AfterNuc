#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateTypes.h"
#include "TDTypes.h"

class ATDPlayerController;
class ATDGameMode;

/** The whole in-game UI, written in Slate so it needs no editor assets. */
class STDHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STDHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ATDPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	ATDGameMode* GM() const;

	TSharedRef<SWidget> MakeTopBar();
	TSharedRef<SWidget> MakeSidePanel();
	TSharedRef<SWidget> MakeWaveButton();
	TSharedRef<SWidget> MakeSpeedButton();
	TSharedRef<SWidget> MakeBuildMenu();
	TSharedRef<SWidget> MakeTowerMenu();
	TSharedRef<SWidget> MakeBuildCard(ETDTowerType Type);
	TSharedRef<SWidget> MakeDecreeModal();
	TSharedRef<SWidget> MakeEndModal();
	TSharedRef<SWidget> MakeHint();

	TSharedRef<SWidget> Label(TAttribute<FText> Text, int32 Size, const FLinearColor& Color, bool bBold = true);
	FVector2D SlotAnchor(float ZOffset, bool bTower) const;

	TWeakObjectPtr<ATDPlayerController> PC;

	FSlateBrush PanelBrush;
	FSlateBrush CardBrush;
	FSlateBrush DimBrush;
	FSlateBrush ChipBrush;
	FSlateBrush GoldDot;
	FSlateBrush HeartDot;
	FButtonStyle Button;
	FButtonStyle GoldButton;
	FButtonStyle CardButton;
};

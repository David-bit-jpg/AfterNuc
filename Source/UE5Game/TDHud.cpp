#include "TDHud.h"
#include "TDPlayerController.h"
#include "TDGameMode.h"
#include "TDTower.h"
#include "TDBuildSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"

#define LOCTEXT_NAMESPACE "TD"

namespace
{
	const FLinearColor Cream = TD::Hex(0xF3E6C8);
	const FLinearColor Muted = TD::Hex(0xB9A888);
	const FLinearColor GoldC = TD::Hex(0xF2C94C);
	const FLinearColor RedC = TD::Hex(0xE0503A);
	const FLinearColor GoldEdge = TD::Hex(0xC8A25A);

	FSlateFontInfo Font(int32 Size, bool bBold = true)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	FButtonStyle MakeButtonStyle(const FLinearColor& Normal, const FLinearColor& Hover, const FLinearColor& Pressed, const FLinearColor& Edge, float Radius)
	{
		FButtonStyle S;
		S.SetNormal(FSlateRoundedBoxBrush(Normal, Radius, Edge, 1.5f));
		S.SetHovered(FSlateRoundedBoxBrush(Hover, Radius, Edge * 1.25f, 2.f));
		S.SetPressed(FSlateRoundedBoxBrush(Pressed, Radius, Edge, 1.5f));
		S.SetDisabled(FSlateRoundedBoxBrush(TD::Hex(0x3A3530), Radius, TD::Hex(0x5A534B), 1.f));
		S.SetNormalPadding(FMargin(12, 6));
		S.SetPressedPadding(FMargin(12, 7, 12, 5));
		return S;
	}
}

void STDHud::Construct(const FArguments& InArgs)
{
	PC = InArgs._Owner;

	PanelBrush = FSlateRoundedBoxBrush(FLinearColor(TD::Hex(0x2A2018).R, TD::Hex(0x2A2018).G, TD::Hex(0x2A2018).B, 0.92f), 10.f, GoldEdge, 1.5f);
	CardBrush = FSlateRoundedBoxBrush(TD::Hex(0x3B2D20), 8.f, TD::Hex(0x7A6440), 1.f);
	DimBrush = FSlateColorBrush(FLinearColor(0, 0, 0, 0.55f));
	ChipBrush = FSlateRoundedBoxBrush(TD::Hex(0x1E1711), 6.f);
	GoldDot = FSlateRoundedBoxBrush(GoldC, 8.f, TD::Hex(0x8A6A1E), 2.f, FVector2f(16, 16));
	HeartDot = FSlateRoundedBoxBrush(RedC, 8.f, TD::Hex(0x7A2418), 2.f, FVector2f(16, 16));
	Button = MakeButtonStyle(TD::Hex(0x5A3F26), TD::Hex(0x7A5634), TD::Hex(0x3E2B1A), GoldEdge, 6.f);
	GoldButton = MakeButtonStyle(TD::Hex(0x8C6A22), TD::Hex(0xB08A2E), TD::Hex(0x6A5018), TD::Hex(0xF2D27A), 8.f);
	CardButton = MakeButtonStyle(TD::Hex(0x3B2D20), TD::Hex(0x56422C), TD::Hex(0x2C2118), TD::Hex(0x7A6440), 8.f);

	TSharedRef<SCanvas> Popups = SNew(SCanvas).Visibility(EVisibility::HitTestInvisible);
	for (int32 i = 0; i < 24; ++i)
	{
		Popups->AddSlot()
			.Position_Lambda([this, i]()
			{
				ATDGameMode* G = GM();
				if (!G || !G->GetPopups().IsValidIndex(i) || !PC.IsValid()) return FVector2D(-500, -500);
				const FTDPopup& P = G->GetPopups()[i];
				FVector2D S;
				return PC->WorldToSlate(P.World + FVector(0, 0, P.Age * 90.f), S) ? S : FVector2D(-500, -500);
			})
			.Size(FVector2D(160, 30))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(Font(16))
				.ShadowOffset(FVector2D(1, 1))
				.ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.8f))
				.Text_Lambda([this, i]() { ATDGameMode* G = GM(); return G && G->GetPopups().IsValidIndex(i) ? G->GetPopups()[i].Text : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([this, i]()
				{
					ATDGameMode* G = GM();
					if (!G || !G->GetPopups().IsValidIndex(i)) return FSlateColor(FLinearColor::Transparent);
					const FTDPopup& P = G->GetPopups()[i];
					FLinearColor C = P.Color; C.A = FMath::Clamp(1.3f - P.Age, 0.f, 1.f);
					return FSlateColor(C);
				})
			];
	}

	TSharedRef<SCanvas> Anchored = SNew(SCanvas).Visibility(EVisibility::SelfHitTestInvisible);
	Anchored->AddSlot()
		.Position_Lambda([this]() { return SlotAnchor(60.f, false); })
		.Size(FVector2D(600, 210))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		[ MakeBuildMenu() ];
	Anchored->AddSlot()
		.Position_Lambda([this]() { return SlotAnchor(0.f, true); })
		.Size(FVector2D(330, 170))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		[ MakeTowerMenu() ];

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()[ Popups ]
		+ SOverlay::Slot()[ Anchored ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16)[ MakeTopBar() ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16)[ MakeSpeedButton() ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(16, 0)[ MakeSidePanel() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 24)[ MakeWaveButton() ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(16)[ MakeHint() ]
		+ SOverlay::Slot()[ MakeDecreeModal() ]
		+ SOverlay::Slot()[ MakeEndModal() ]
	];
}

ATDGameMode* STDHud::GM() const
{
	return PC.IsValid() ? PC->GetTDGameMode() : nullptr;
}

TSharedRef<SWidget> STDHud::Label(TAttribute<FText> Text, int32 Size, const FLinearColor& Color, bool bBold)
{
	return SNew(STextBlock)
		.Text(Text)
		.Font(Font(Size, bBold))
		.ColorAndOpacity(Color)
		.ShadowOffset(FVector2D(1, 1))
		.ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f));
}

FVector2D STDHud::SlotAnchor(float ZOffset, bool bTower) const
{
	if (!PC.IsValid()) return FVector2D(-2000, -2000);
	AActor* A = bTower ? (AActor*)PC->GetSelectedTower() : (AActor*)PC->GetSelectedSlot();
	if (!A) return FVector2D(-2000, -2000);
	FVector2D S;
	return PC->WorldToSlate(A->GetActorLocation() + FVector(0, 0, ZOffset), S) ? S + FVector2D(0, bTower ? 30.f : 0.f) : FVector2D(-2000, -2000);
}

// ---- Top bar -----------------------------------------------------------------------------------

TSharedRef<SWidget> STDHud::MakeTopBar()
{
	return SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(16, 10))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SImage).Image(&GoldDot) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 22, 0)
			[ Label(TAttribute<FText>::CreateLambda([this]() { return FText::AsNumber(GM() ? GM()->GetGold() : 0); }), 20, GoldC) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(SImage).Image(&HeartDot) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 22, 0)
			[ Label(TAttribute<FText>::CreateLambda([this]() { return FText::AsNumber(GM() ? GM()->GetLives() : 0); }), 20, Cream) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				Label(TAttribute<FText>::CreateLambda([this]()
				{
					ATDGameMode* G = GM();
					if (!G) return FText::GetEmpty();
					return FText::Format(LOCTEXT("WaveOf", "第 {0} / {1} 波"), FMath::Max(0, G->GetWaveNumber()), G->GetWaveCount());
				}), 18, Cream)
			]
		];
}

TSharedRef<SWidget> STDHud::MakeSpeedButton()
{
	return SNew(SButton)
		.ButtonStyle(&Button)
		.OnClicked_Lambda([this]() { if (PC.IsValid()) PC->ToggleSpeed(); return FReply::Handled(); })
		[
			Label(TAttribute<FText>::CreateLambda([this]()
			{
				return PC.IsValid() && PC->GetGameSpeed() > 1.5f ? LOCTEXT("Speed2", "速度 ×2  (F)") : LOCTEXT("Speed1", "速度 ×1  (F)");
			}), 15, Cream)
		];
}

// ---- Banner traits + owned decrees ------------------------------------------------------------

TSharedRef<SWidget> STDHud::MakeSidePanel()
{
	TSharedRef<SVerticalBox> Traits = SNew(SVerticalBox);
	Traits->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[ Label(LOCTEXT("Banners", "旗帜羁绊"), 16, GoldC) ];
	for (int32 t = 0; t < (int32)ETDTrait::Count; ++t)
	{
		const ETDTrait Trait = (ETDTrait)t;
		Traits->AddSlot().AutoHeight().Padding(0, 3)
		[
			SNew(SBorder)
			.BorderImage(&ChipBrush)
			.Padding(FMargin(8, 5))
			.ToolTipText(TD::TraitEffect(Trait))
			.ColorAndOpacity_Lambda([this, Trait]()
			{
				ATDGameMode* G = GM();
				const bool bAny = G && G->GetTraitCount(Trait) > 0;
				return FLinearColor(1, 1, 1, bAny ? 1.f : 0.45f);
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(STextBlock).Font(Font(14)).Text(TD::TraitName(Trait))
						.ColorAndOpacity_Lambda([this, Trait]()
						{
							ATDGameMode* G = GM();
							return FSlateColor(G && G->GetTraitTier(Trait) > 0 ? TD::TraitColor(Trait) : Muted);
						})
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0, 0, 0)
					[
						SNew(STextBlock).Font(Font(13, false)).ColorAndOpacity(Cream)
						.Text_Lambda([this, Trait]()
						{
							ATDGameMode* G = GM();
							const TArray<int32> Th = TD::TraitThresholds(Trait);
							const int32 N = G ? G->GetTraitCount(Trait) : 0;
							FString Steps;
							for (int32 i = 0; i < Th.Num(); ++i) Steps += (i ? TEXT(" / ") : TEXT("")) + FString::FromInt(Th[i]);
							return FText::FromString(FString::Printf(TEXT("%d   (%s)"), N, *Steps));
						})
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)
				[
					SNew(SBox).WidthOverride(230)
					[
						SNew(STextBlock).Font(Font(10, false)).ColorAndOpacity(Muted).AutoWrapText(true).Text(TD::TraitEffect(Trait))
					]
				]
			]
		];
	}

	Traits->AddSlot().AutoHeight().Padding(0, 12, 0, 4)[ Label(LOCTEXT("Decrees", "已颁诏令"), 16, GoldC) ];
	Traits->AddSlot().AutoHeight()
	[
		SNew(SBox).WidthOverride(246)
		[
			SNew(STextBlock).Font(Font(12, false)).ColorAndOpacity(Cream).AutoWrapText(true)
			.Text_Lambda([this]()
			{
				ATDGameMode* G = GM();
				if (!G || G->GetOwnedDecrees().Num() == 0) return LOCTEXT("NoDecree", "暂无（第 2、5、8 波后可选）");
				TArray<FString> Names;
				for (ETDDecree D : G->GetOwnedDecrees()) Names.Add(TD::DecreeName(D).ToString());
				return FText::FromString(FString::Join(Names, TEXT("、")));
			})
		]
	];

	return SNew(SBorder).BorderImage(&PanelBrush).Padding(12)[ Traits ];
}

// ---- Wave control ------------------------------------------------------------------------------

TSharedRef<SWidget> STDHud::MakeWaveButton()
{
	return SNew(SButton)
		.ButtonStyle(&GoldButton)
		.ContentPadding(FMargin(28, 10))
		.Visibility_Lambda([this]()
		{
			ATDGameMode* G = GM();
			return G && G->GetPhase() == ETDPhase::Building && !G->IsChoosingDecree() ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.OnClicked_Lambda([this]() { if (PC.IsValid()) PC->CallWave(); return FReply::Handled(); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Label(TAttribute<FText>::CreateLambda([this]()
				{
					ATDGameMode* G = GM();
					if (!G) return FText::GetEmpty();
					return FText::Format(LOCTEXT("StartWave", "迎战第 {0} 波  (空格)"), G->GetWaveNumber() + 1);
				}), 20, FLinearColor::White)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Label(TAttribute<FText>::CreateLambda([this]()
				{
					ATDGameMode* G = GM();
					if (!G || !G->HasStarted()) return LOCTEXT("FirstWave", "先在空地上建塔，准备好再开战");
					const int32 Sec = FMath::CeilToInt(G->GetCountdown());
					return FText::Format(LOCTEXT("Countdown", "{0} 秒后自动开始 · 提前开战 +{0} 金币"), Sec);
				}), 13, Cream, false)
			]
		];
}

// ---- Build / tower menus ----------------------------------------------------------------------

TSharedRef<SWidget> STDHud::MakeBuildCard(ETDTowerType Type)
{
	TArray<FString> TraitNames;
	for (ETDTrait T : TD::TowerTraits(Type)) TraitNames.Add(TD::TraitName(T).ToString());
	const FText Traits = FText::FromString(FString::Join(TraitNames, TEXT(" · ")));
	const FText Hotkey = FText::AsNumber((int32)Type + 1);

	return SNew(SButton)
		.ButtonStyle(&CardButton)
		.ContentPadding(FMargin(10, 8))
		.IsEnabled_Lambda([this, Type]() { ATDGameMode* G = GM(); return G && G->GetGold() >= G->GetBuildCost(Type); })
		.OnClicked_Lambda([this, Type]() { if (PC.IsValid()) PC->BuildOnSelected(Type); return FReply::Handled(); })
		[
			SNew(SBox).WidthOverride(170)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ Label(TD::TowerName(Type), 17, Cream) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
					+ SHorizontalBox::Slot().AutoWidth()[ Label(FText::Format(LOCTEXT("Key", "[{0}]"), Hotkey), 12, Muted, false) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
				[ Label(TAttribute<FText>::CreateLambda([this, Type]() { return FText::Format(LOCTEXT("Cost", "{0} 金币"), GM() ? GM()->GetBuildCost(Type) : 0); }), 15, GoldC) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)[ Label(TD::TowerBlurb(Type), 11, Muted, false) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[ Label(FText::Format(LOCTEXT("TraitTag", "旗帜：{0}"), Traits), 11, TD::TraitColor(TD::TowerTraits(Type)[0]), false) ]
			]
		];
}

TSharedRef<SWidget> STDHud::MakeBuildMenu()
{
	return SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(10)
		.Visibility_Lambda([this]() { return PC.IsValid() && PC->GetSelectedSlot() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(4)[ MakeBuildCard(ETDTowerType::Archer) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4)[ MakeBuildCard(ETDTowerType::Cannon) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4)[ MakeBuildCard(ETDTowerType::Mage) ]
		];
}

TSharedRef<SWidget> STDHud::MakeTowerMenu()
{
	auto Tower = [this]() { return PC.IsValid() ? PC->GetSelectedTower() : nullptr; };

	return SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(12)
		.Visibility_Lambda([Tower]() { return Tower() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				Label(TAttribute<FText>::CreateLambda([Tower]()
				{
					ATDTower* T = Tower();
					return T ? FText::Format(LOCTEXT("TowerTitle", "{0}  ·  {1} 级"), TD::TowerName(T->GetTowerType()), T->GetTowerLevel()) : FText::GetEmpty();
				}), 17, Cream)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 8)
			[
				Label(TAttribute<FText>::CreateLambda([Tower]()
				{
					ATDTower* T = Tower();
					if (!T) return FText::GetEmpty();
					const FTDTowerLevelStats S = T->GetStats();
					FString Extra;
					if (S.SplashRadius > 0.f) Extra += FString::Printf(TEXT("  范围 %.0f"), S.SplashRadius);
					if (S.ArmorPierce > 0.f) Extra += FString::Printf(TEXT("  破甲 %.0f%%"), S.ArmorPierce * 100.f);
					if (S.Slow > 0.f) Extra += TEXT("  减速");
					return FText::FromString(FString::Printf(TEXT("伤害 %.0f   攻速 %.2f/秒   射程 %.0f%s"), S.Damage, 1.f / S.Cooldown, S.Range, *Extra));
				}), 12, Muted, false)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 6, 0)
				[
					SNew(SButton)
					.ButtonStyle(&GoldButton)
					.HAlign(HAlign_Center)
					.IsEnabled_Lambda([this, Tower]()
					{
						ATDTower* T = Tower(); ATDGameMode* G = GM();
						return T && G && T->CanUpgrade() && G->GetGold() >= G->GetUpgradeCost(T);
					})
					.OnClicked_Lambda([this]() { if (PC.IsValid()) PC->UpgradeSelected(); return FReply::Handled(); })
					[
						Label(TAttribute<FText>::CreateLambda([this, Tower]()
						{
							ATDTower* T = Tower(); ATDGameMode* G = GM();
							if (!T || !G) return FText::GetEmpty();
							return T->CanUpgrade() ? FText::Format(LOCTEXT("Upgrade", "升级 {0} 金 (U)"), G->GetUpgradeCost(T)) : LOCTEXT("MaxLevel", "已满级");
						}), 14, FLinearColor::White)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SButton)
					.ButtonStyle(&Button)
					.HAlign(HAlign_Center)
					.OnClicked_Lambda([this]() { if (PC.IsValid()) PC->SellSelected(); return FReply::Handled(); })
					[
						Label(TAttribute<FText>::CreateLambda([this, Tower]()
						{
							ATDTower* T = Tower(); ATDGameMode* G = GM();
							return T && G ? FText::Format(LOCTEXT("Sell", "出售 +{0}"), G->GetSellValue(T)) : FText::GetEmpty();
						}), 14, Cream)
					]
				]
			]
		];
}

// ---- Modals ----------------------------------------------------------------------------------

TSharedRef<SWidget> STDHud::MakeDecreeModal()
{
	TSharedRef<SHorizontalBox> Cards = SNew(SHorizontalBox);
	for (int32 i = 0; i < 3; ++i)
	{
		Cards->AddSlot().AutoWidth().Padding(10)
		[
			SNew(SButton)
			.ButtonStyle(&CardButton)
			.ContentPadding(FMargin(16, 14))
			.Visibility_Lambda([this, i]() { ATDGameMode* G = GM(); return G && G->GetDecreeChoices().IsValidIndex(i) ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnClicked_Lambda([this, i]() { if (PC.IsValid()) PC->ChooseDecree(i); return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(210).HeightOverride(140)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						Label(TAttribute<FText>::CreateLambda([this, i]()
						{
							ATDGameMode* G = GM();
							return G && G->GetDecreeChoices().IsValidIndex(i) ? TD::DecreeName(G->GetDecreeChoices()[i]) : FText::GetEmpty();
						}), 22, GoldC)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10).HAlign(HAlign_Center)
					[ SNew(SBox).WidthOverride(160).HeightOverride(2)[ SNew(SImage).Image(&ChipBrush).ColorAndOpacity(GoldEdge) ] ]
					+ SVerticalBox::Slot().FillHeight(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(15, false)).ColorAndOpacity(Cream).AutoWrapText(true).Justification(ETextJustify::Center)
						.Text_Lambda([this, i]()
						{
							ATDGameMode* G = GM();
							return G && G->GetDecreeChoices().IsValidIndex(i) ? TD::DecreeDesc(G->GetDecreeChoices()[i]) : FText::GetEmpty();
						})
					]
				]
			]
		];
	}

	return SNew(SBorder)
		.BorderImage(&DimBrush)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Visibility_Lambda([this]() { ATDGameMode* G = GM(); return G && G->IsChoosingDecree() ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 6)[ Label(LOCTEXT("DecreeTitle", "国王颁布诏令"), 30, GoldC) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 12)[ Label(LOCTEXT("DecreeSub", "三选一，效果持续整局"), 15, Cream, false) ]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Cards ]
		];
}

TSharedRef<SWidget> STDHud::MakeEndModal()
{
	return SNew(SBorder)
		.BorderImage(&DimBrush)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Visibility_Lambda([this]()
		{
			ATDGameMode* G = GM();
			return G && (G->GetPhase() == ETDPhase::Victory || G->GetPhase() == ETDPhase::Defeat) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder).BorderImage(&PanelBrush).Padding(FMargin(48, 28))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					Label(TAttribute<FText>::CreateLambda([this]()
					{
						ATDGameMode* G = GM();
						return G && G->GetPhase() == ETDPhase::Victory ? LOCTEXT("Victory", "王国得以保全！") : LOCTEXT("Defeat", "城门失守……");
					}), 34, GoldC)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 20)
				[
					Label(TAttribute<FText>::CreateLambda([this]()
					{
						ATDGameMode* G = GM();
						return G ? FText::Format(LOCTEXT("EndStats", "坚守到第 {0} 波 · 剩余生命 {1}"), G->GetWaveNumber(), G->GetLives()) : FText::GetEmpty();
					}), 16, Cream, false)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SButton).ButtonStyle(&GoldButton).ContentPadding(FMargin(30, 10))
					.OnClicked_Lambda([this]() { if (PC.IsValid()) PC->RestartLevel(); return FReply::Handled(); })
					[ Label(LOCTEXT("Restart", "再来一局"), 18, FLinearColor::White) ]
				]
			]
		];
}

TSharedRef<SWidget> STDHud::MakeHint()
{
	return SNew(SBox).Visibility(EVisibility::HitTestInvisible)
	[
		Label(LOCTEXT("Hint", "WASD / 屏幕边缘 平移 · 滚轮缩放 · 左键选择 · 右键取消 · 1/2/3 建塔 · U 升级"), 12, Muted, false)
	];
}

#undef LOCTEXT_NAMESPACE

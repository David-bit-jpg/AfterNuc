#include "OWGameMode.h"
#include "OWWorldMap.h"
#include "TDCameraPawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Styling/SlateBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Framework/Application/SlateApplication.h"

#define LOCTEXT_NAMESPACE "OW"

AOWGameMode::AOWGameMode()
{
	DefaultPawnClass = ATDCameraPawn::StaticClass();
	PlayerControllerClass = AOWPlayerController::StaticClass();
}

AOWPlayerController::AOWPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
}

void AOWPlayerController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);

	for (TActorIterator<AOWFortress> It(GetWorld()); It; ++It) { Fortress = *It; break; }
	for (TActorIterator<AOWWorldMap> It(GetWorld()); It; ++It) { World = *It; break; }
	if (APawn* P = GetPawn())
	{
		if (Fortress.IsValid()) P->SetActorLocation(Fortress->GetActorLocation() * FVector(1, 1, 0));
		if (ATDCameraPawn* Cam = Cast<ATDCameraPawn>(P)) Cam->Arm->TargetArmLength = TargetArm;
	}

	if (GEngine && GEngine->GameViewport)
	{
		static FSlateRoundedBoxBrush Panel(FLinearColor(0.07f, 0.05f, 0.035f, 0.85f), 8.f, FLinearColor(0.72f, 0.56f, 0.28f, 1.f), 1.5f);
		HudRoot = SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(18.f)
			[
				SNew(SBorder).BorderImage(&Panel).Padding(FMargin(14.f, 10.f))
				[
					SAssignNew(HudText, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
					.ColorAndOpacity(FLinearColor(0.96f, 0.9f, 0.76f))
				]
			];
		GEngine->GameViewport->AddViewportWidgetContent(HudRoot.ToSharedRef(), 10);

		static FSlateRoundedBoxBrush PowerBg(FLinearColor(0.06f, 0.045f, 0.03f, 0.93f), 10.f, FLinearColor(0.85f, 0.62f, 0.25f, 1.f), 2.f);
		PowerPanel = SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(24.f)
			[
				SNew(SBox).WidthOverride(560.f)
				[
					SNew(SBorder).BorderImage(&PowerBg).Padding(16.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
						[
							SNew(STextBlock).Text(LOCTEXT("PowerTitle", "动力舱 · 选择驱动要塞的力量"))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18)).ColorAndOpacity(FLinearColor(1.f, 0.82f, 0.45f))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
						[
							SAssignNew(PowerSummary, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 13)).ColorAndOpacity(FLinearColor(0.95f, 0.9f, 0.78f)).AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(PowerRows, SVerticalBox)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
						[
							SNew(STextBlock).Text(LOCTEXT("PowerHint", "抓到的怪物会进俘虏栏，放进动力舱就会替你踩踏车、扇曲柄。换下来的会回到俘虏栏。P 关闭。"))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11)).ColorAndOpacity(FLinearColor(0.75f, 0.7f, 0.6f)).AutoWrapText(true)
						]
					]
				]
			];
		PowerPanel->SetVisibility(EVisibility::Collapsed);
		GEngine->GameViewport->AddViewportWidgetContent(PowerPanel.ToSharedRef(), 11);
	}
	RefreshHud();
}

void AOWPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GEngine && GEngine->GameViewport)
	{
		if (HudRoot.IsValid()) GEngine->GameViewport->RemoveViewportWidgetContent(HudRoot.ToSharedRef());
		if (PowerPanel.IsValid()) GEngine->GameViewport->RemoveViewportWidgetContent(PowerPanel.ToSharedRef());
	}
	HudRoot.Reset();
	PowerPanel.Reset();
	Super::EndPlay(Reason);
}

void AOWPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateCamera(DeltaTime);
	HandleInput();
	HudTimer -= DeltaTime;
	if (HudTimer <= 0.f) { RefreshHud(); HudTimer = 0.25f; }
}

void AOWPlayerController::UpdateCamera(float DeltaTime)
{
	APawn* P = GetPawn();
	ATDCameraPawn* Cam = Cast<ATDCameraPawn>(P);
	if (!P) return;
	FVector2D Move = FVector2D::ZeroVector;
	if (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up)) Move.Y -= 1.f;
	if (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down)) Move.Y += 1.f;
	if (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left)) Move.X -= 1.f;
	if (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) Move.X += 1.f;
	float MX, MY; int32 VX, VY;
	if (GetMousePosition(MX, MY))
	{
		GetViewportSize(VX, VY);
		if (VX > 0 && VY > 0)
		{
			if (MX < 10) Move.X -= 1.f; if (MX > VX - 10) Move.X += 1.f;
			if (MY < 10) Move.Y -= 1.f; if (MY > VY - 10) Move.Y += 1.f;
		}
	}
	const float Zoom = Cam ? Cam->Arm->TargetArmLength / 4200.f : 1.f;
	FVector L = P->GetActorLocation() + FVector(Move.X, Move.Y, 0).GetClampedToMaxSize(1.f) * PanSpeed * Zoom * DeltaTime;
	const float H = World.IsValid() ? World->HalfSize : 12000.f;
	L.X = FMath::Clamp(L.X, -H, H);
	L.Y = FMath::Clamp(L.Y, -H, H);
	P->SetActorLocation(L);
	if (Cam)
	{
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) TargetArm -= 500.f;
		if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) TargetArm += 500.f;
		TargetArm = FMath::Clamp(TargetArm, ZoomRange.X, ZoomRange.Y);
		Cam->Arm->TargetArmLength = FMath::FInterpTo(Cam->Arm->TargetArmLength, TargetArm, DeltaTime, 8.f);
	}
	if (WasInputKeyJustPressed(EKeys::F) && Fortress.IsValid()) P->SetActorLocation(Fortress->GetActorLocation() * FVector(1, 1, 0));
}

void AOWPlayerController::HandleInput()
{
	static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven };
	static const EOWModule Order[] = { EOWModule::Engine, EOWModule::Tower, EOWModule::Storage, EOWModule::Workshop, EOWModule::Barracks, EOWModule::Rampart, EOWModule::Core };
	for (int32 i = 0; i < 7; ++i)
	{
		if (WasInputKeyJustPressed(Digits[i])) { Selected = Order[i]; bDemolish = false; }
	}
	if (WasInputKeyJustPressed(EKeys::X)) bDemolish = !bDemolish;
	if (!Fortress.IsValid()) return;
	if (WasInputKeyJustPressed(EKeys::P)) TogglePowerPanel(!(PowerPanel.IsValid() && PowerPanel->GetVisibility() == EVisibility::Visible));
	if (IsCursorOverUi()) return; // clicks on the panel are not clicks on the world

	FHitResult Hit;
	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && GetHitResultUnderCursor(ECC_Visibility, false, Hit))
	{
		FIntPoint Cell;
		if (Hit.GetActor() == Fortress.Get() && Fortress->WorldToCell(Hit.ImpactPoint, Cell))
		{
			// Clicking an existing power bay (outside demolish mode) opens the power panel on it.
			if (!bDemolish)
			{
				for (int32 i = 0; i < Fortress->Modules.Num(); ++i)
				{
					const FOWPlacedModule& M = Fortress->Modules[i];
					const FIntPoint F = AOWFortress::Footprint(M.Type);
					if (M.Type == EOWModule::Engine && Cell.X >= M.Cell.X && Cell.X < M.Cell.X + F.X && Cell.Y >= M.Cell.Y && Cell.Y < M.Cell.Y + F.Y)
					{
						TogglePowerPanel(true, i);
						return;
					}
				}
			}
			const bool bOk = bDemolish ? Fortress->RemoveModuleAt(Cell) : Fortress->PlaceModule(Selected, Cell);
			LastMessage = bOk ? (bDemolish ? LOCTEXT("Removed", "已拆除") : FText::Format(LOCTEXT("Built", "已建造：{0}"), AOWFortress::ModuleName(Selected)))
			                  : LOCTEXT("Blocked", "这里放不下");
			RefreshHud();
			RebuildPowerPanel();
		}
	}
	if (WasInputKeyJustPressed(EKeys::RightMouseButton) && GetHitResultUnderCursor(ECC_Visibility, false, Hit) && Hit.GetActor() != Fortress.Get())
	{
		Fortress->MoveTo(Hit.ImpactPoint);
		LastMessage = Fortress->GetTotalPower() > 0 ? LOCTEXT("Moving", "要塞出发") : LOCTEXT("NoEngine", "没有动力，要塞动不了（P 打开动力舱）");
		RefreshHud();
	}
}

void AOWPlayerController::RefreshHud()
{
	if (!HudText.IsValid()) return;
	FText Region = LOCTEXT("Unknown", "—");
	FText Status;
	if (Fortress.IsValid())
	{
		if (World.IsValid()) Region = World->GetRegionNameAt(Fortress->GetActorLocation());
		Status = FText::Format(LOCTEXT("Status", "移动要塞 · {0}\n总动力 {1}　速度 {2}　{3}"),
			Region, Fortress->GetTotalPower(), FText::AsNumber(FMath::RoundToInt(Fortress->GetSpeed())),
			Fortress->IsMoving() ? LOCTEXT("Driving", "行进中") : LOCTEXT("Parked", "停驻"));
	}
	const FText Tool = bDemolish ? LOCTEXT("Demolish", "拆除模式（X 退出）") : FText::Format(LOCTEXT("Tool", "建造：{0}"), AOWFortress::ModuleName(Selected));
	const FText Help = LOCTEXT("Help", "1 动力舱  2 防御塔  3 仓库  4 工坊  5 兵营  6 城垛\n左键甲板建造 · 点动力舱或按 P 选动力 · X 拆除 · 右键地面行进 · F 回到要塞");
	HudText->SetText(FText::Format(LOCTEXT("Hud", "{0}\n{1}　{2}\n{3}"), Status, Tool, LastMessage, Help));
}

bool AOWPlayerController::IsCursorOverUi() const
{
	if (!PowerPanel.IsValid() || PowerPanel->GetVisibility() != EVisibility::Visible || !FSlateApplication::IsInitialized()) return false;
	// The panel's overlay fills the viewport; test the cursor against the panel box on the right instead.
	float MX, MY; int32 VX, VY;
	if (!GetMousePosition(MX, MY)) return false;
	GetViewportSize(VX, VY);
	const float Dpi = VX > 0 ? FMath::Max(0.5f, VX / 1920.f) : 1.f;
	return MX > VX - (560.f + 48.f) * Dpi;
}

void AOWPlayerController::TogglePowerPanel(bool bOpen, int32 FocusModule)
{
	if (!PowerPanel.IsValid()) return;
	FocusBay = FocusModule;
	PowerPanel->SetVisibility(bOpen ? EVisibility::Visible : EVisibility::Collapsed);
	if (bOpen) RebuildPowerPanel();
}

void AOWPlayerController::RebuildPowerPanel()
{
	if (!PowerRows.IsValid() || !Fortress.IsValid()) return;
	AOWFortress* F = Fortress.Get();

	// Summary: total power, speed, and the captive pen.
	FString Pen;
	for (int32 i = 1; i < int32(EOWPowerSource::Count); ++i)
	{
		const EOWPowerSource Src = EOWPowerSource(i);
		Pen += FString::Printf(TEXT("%s ×%d　"), *AOWFortress::PowerName(Src).ToString(), F->GetCaptives(Src));
	}
	PowerSummary->SetText(FText::Format(LOCTEXT("PowerSum", "总动力 {0} → 速度 {1}\n俘虏栏：{2}"),
		F->GetTotalPower(), FText::AsNumber(FMath::RoundToInt(F->GetSpeed())), FText::FromString(Pen)));

	PowerRows->ClearChildren();
	static FSlateRoundedBoxBrush RowBg(FLinearColor(0.14f, 0.1f, 0.07f, 1.f), 6.f);
	static FSlateRoundedBoxBrush RowFocus(FLinearColor(0.26f, 0.17f, 0.08f, 1.f), 6.f, FLinearColor(1.f, 0.75f, 0.3f, 1.f), 1.5f);
	int32 BayNumber = 0;
	for (int32 Index = 0; Index < F->Modules.Num(); ++Index)
	{
		const FOWPlacedModule& M = F->Modules[Index];
		if (M.Type != EOWModule::Engine) continue;
		++BayNumber;
		TSharedRef<SHorizontalBox> Choices = SNew(SHorizontalBox);
		for (int32 i = 0; i < int32(EOWPowerSource::Count); ++i)
		{
			const EOWPowerSource Src = EOWPowerSource(i);
			const bool bCurrent = M.Power == Src;
			const bool bAvailable = bCurrent || !AOWFortress::NeedsCaptive(Src) || F->GetCaptives(Src) > 0;
			const FText Label = FText::Format(LOCTEXT("Choice", "{0}\n⚡{1}"), AOWFortress::PowerName(Src), AOWFortress::PowerValue(Src));
			Choices->AddSlot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.IsEnabled(bAvailable && !bCurrent)
				.ButtonColorAndOpacity(bCurrent ? FLinearColor(1.f, 0.7f, 0.25f) : FLinearColor(0.55f, 0.45f, 0.35f))
				.OnClicked_Lambda([this, Index, Src]()
				{
					if (Fortress.IsValid() && Fortress->SetPowerSource(Index, Src))
					{
						LastMessage = FText::Format(LOCTEXT("Swapped", "动力舱换成了：{0}"), AOWFortress::PowerName(Src));
						RefreshHud();
					}
					RebuildPowerPanel();
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(Label).Justification(ETextJustify::Center)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(bAvailable ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.5f))
				]
			];
		}
		PowerRows->AddSlot().AutoHeight().Padding(0, 4)
		[
			SNew(SBorder).BorderImage(Index == FocusBay ? &RowFocus : &RowBg).Padding(10.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("Bay", "动力舱 {0}：{1}　⚡{2}　消耗 {3}"), BayNumber, AOWFortress::PowerName(M.Power), AOWFortress::PowerValue(M.Power), AOWFortress::PowerUpkeep(M.Power)))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FLinearColor(0.98f, 0.92f, 0.78f))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					Choices
				]
			]
		];
	}
	if (BayNumber == 0)
	{
		PowerRows->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Text(LOCTEXT("NoBay", "甲板上还没有动力舱。按 1 选动力舱，左键点甲板建一个。"))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13)).ColorAndOpacity(FLinearColor(0.95f, 0.85f, 0.6f)).AutoWrapText(true)
		];
	}
}

#undef LOCTEXT_NAMESPACE

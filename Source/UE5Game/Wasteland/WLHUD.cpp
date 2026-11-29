#include "WLHUD.h"
#include "WLPlayer.h"
#include "WLRadiation.h"
#include "WLRover.h"
#include "WLSurvivalComponent.h"
#include "WLData.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "CanvasItem.h"

void AWLHUD::Text(const FString& S, float X, float Y, FLinearColor C, float Scale, bool bCenter)
{
	FCanvasTextItem T(FVector2D(X, Y), FText::FromString(S), Font, C);
	T.Scale = FVector2D(Scale * UI * 0.75f);
	T.bCentreX = bCenter;
	T.EnableShadow(FLinearColor(0, 0, 0, 0.85f), FVector2D(1, 1));
	Canvas->DrawItem(T);
}

void AWLHUD::Panel(float X, float Y, float W, float H, float Alpha)
{
	FCanvasTileItem T(FVector2D(X, Y), FVector2D(W, H), FLinearColor(0.03f, 0.035f, 0.03f, Alpha));
	T.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(T);
}

void AWLHUD::Bar(float X, float Y, float W, float H, float Frac, FLinearColor Fill, const FString& Label)
{
	Panel(X, Y, W, H, 0.75f);
	FCanvasTileItem T(FVector2D(X + 2, Y + 2), FVector2D((W - 4) * FMath::Clamp(Frac, 0.f, 1.f), H - 4), Fill);
	Canvas->DrawItem(T);
	Text(Label, X + 6, Y + H * 0.5f - 9 * UI, FLinearColor::White, 0.8f);
}

void AWLHUD::DrawHUD()
{
	Super::DrawHUD();
	AWLPlayer* P = AWLPlayer::Get(this);
	if (!P || !Canvas) return;
	if (!Font) Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	UI = FMath::Clamp(Canvas->ClipY / 900.f, 0.8f, 2.f);
	UWLSurvivalComponent* S = P->Survival;
	const float SX = Canvas->ClipX, SY = Canvas->ClipY;

	// ---- survival bars (bottom-left) ----
	const float BW = 240 * UI, BH = 20 * UI, X0 = 18 * UI;
	float Y = SY - 18 * UI - BH;
	auto Row = [&](float Frac, FLinearColor C, const FString& L) { Bar(X0, Y, BW, BH, Frac, C, L); Y -= BH + 5 * UI; };
	Row(S->Thirst / 100.f, FLinearColor(0.2f, 0.45f, 0.85f), FString::Printf(TEXT("口渴 %d"), FMath::RoundToInt(S->Thirst)));
	Row(S->Hunger / 100.f, FLinearColor(0.75f, 0.5f, 0.15f), FString::Printf(TEXT("饥饿 %d"), FMath::RoundToInt(S->Hunger)));
	Row(S->Dose / 1000.f, FLinearColor(0.55f, 0.15f, 0.6f), FString::Printf(TEXT("辐射剂量 %d（最大生命 %d）"), FMath::RoundToInt(S->Dose), FMath::RoundToInt(S->MaxHealth())));
	if (S->bSuitOn) Row(S->SuitFilter / 100.f, FLinearColor(0.85f, 0.7f, 0.1f), FString::Printf(TEXT("防护服滤芯 %d%%（备用 %d）"), FMath::RoundToInt(S->SuitFilter), S->Count(TEXT("filter"))));
	Row(S->RadBuffer / 100.f, S->RadBuffer < 30.f ? FLinearColor(0.9f, 0.3f, 0.1f) : FLinearColor(0.35f, 0.85f, 0.3f), FString::Printf(TEXT("辐射余量 %d"), FMath::RoundToInt(S->RadBuffer)));
	Row(S->Health / 100.f, FLinearColor(0.75f, 0.12f, 0.12f), FString::Printf(TEXT("生命 %d"), FMath::RoundToInt(S->Health)));
	if (S->HasEffect(TEXT("ward")) || S->HasEffect(TEXT("radsense"))) Row(S->Aether / 100.f, FLinearColor(0.3f, 0.75f, 1.f), FString::Printf(TEXT("以太 %d%s"), FMath::RoundToInt(S->Aether), S->WardTime > 0.f ? *FString::Printf(TEXT("  护盾 %.0fs"), S->WardTime) : TEXT("")));

	// ---- Geiger counter (top-left) ----
	Panel(X0, 16 * UI, 300 * UI, 62 * UI);
	const float Amb = S->AmbientRad;
	const FLinearColor GC = Amb < 0.1f ? FLinearColor(0.5f, 0.9f, 0.5f) : (Amb < 1.f ? FLinearColor(0.95f, 0.85f, 0.3f) : FLinearColor(1.f, 0.35f, 0.2f));
	Text(FString::Printf(TEXT("盖革计数器  %.2f rad/s"), Amb), X0 + 10 * UI, 22 * UI, GC, 1.05f);
	Text(FString::Printf(TEXT("%s   吸收 %.2f"), *P->LocationLabel, S->AbsorbedRad), X0 + 10 * UI, 48 * UI, FLinearColor(0.85f, 0.85f, 0.8f), 0.85f);
	if (S->HasEffect(TEXT("radsense")))
	{
		FVector C; float Peak;
		if (const UWLRadiationSubsystem* Rad = GetWorld()->GetSubsystem<UWLRadiationSubsystem>())
			if (Rad->StrongestNearby(P->GetActorLocation(), 4000.f, C, Peak))
			{
				const FVector D = C - P->GetActorLocation();
				// World -> screen direction (isometric: +X up-left, +Y up-right).
				const float Sx = (D.Y - D.X) * 0.7071f, Sy = -(D.X + D.Y) * 0.3535f;
				const float Ang = FMath::RadiansToDegrees(FMath::Atan2(Sy, Sx));
				static const TCHAR* Arrows[8] = { TEXT("→"), TEXT("↘"), TEXT("↓"), TEXT("↙"), TEXT("←"), TEXT("↖"), TEXT("↑"), TEXT("↗") };
				const int32 Ai = (FMath::RoundToInt(Ang / 45.f) % 8 + 8) % 8;
				Text(FString::Printf(TEXT("以太感知：%s 辐射源 %.0f 米（强度 %.1f）"), Arrows[Ai], D.Size2D() / 100.f, Peak), X0 + 10 * UI, 84 * UI, FLinearColor(0.45f, 0.85f, 1.f), 0.9f);
			}
	}

	// ---- rover status (top-right) ----
	if (AWLRover* R = P->CurrentRover())
		if (FVector::Dist2D(R->Center(), P->GetActorLocation()) < 1200.f || P->DrivenRover.IsValid())
		{
			const float PX = SX - 300 * UI - 18 * UI;
			Panel(PX, 16 * UI, 300 * UI, 118 * UI);
			Text(TEXT("探索车"), PX + 10 * UI, 22 * UI, FLinearColor(0.9f, 0.9f, 0.7f), 1.05f);
			TArray<FString> Parts;
			for (const FWLRoverPart& Pt : FWLDatabase::Get().RoverParts) Parts.Add(FString::Printf(TEXT("%s%s"), R->Has(Pt.Id) ? TEXT("■") : TEXT("□"), *Pt.Name));
			Text(FString::Join(Parts, TEXT(" ")), PX + 10 * UI, 48 * UI, FLinearColor(0.8f, 0.8f, 0.8f), 0.7f);
			const FLinearColor BC = R->NumBreaches() ? FLinearColor(1.f, 0.4f, 0.3f) : FLinearColor(0.6f, 0.9f, 0.6f);
			Text(R->Has(TEXT("hull")) ? FString::Printf(TEXT("破口 %d   舱内污染 %d%%"), R->NumBreaches(), FMath::RoundToInt(R->Contamination * 100.f)) : TEXT("没有车体装甲：车厢不密封"), PX + 10 * UI, 72 * UI, BC, 0.85f);
			Bar(PX + 10 * UI, 98 * UI, 280 * UI, 22 * UI, R->Fuel / 100.f, FLinearColor(0.7f, 0.45f, 0.1f), FString::Printf(TEXT("燃料 %d%%"), FMath::RoundToInt(R->Fuel)));
		}

	// ---- messages (left, above the bars) ----
	float MY = Y - 12 * UI;
	for (int32 i = P->Messages.Num() - 1; i >= 0; --i)
	{
		const FWLMessage& M = P->Messages[i];
		const float Age = P->GameTime - M.Time;
		if (Age > 14.f) continue;
		FLinearColor C(M.Color); C.A = FMath::Clamp(1.f - (Age - 10.f) / 4.f, 0.f, 1.f);
		FString T = M.Text;
		if (T.Len() > 64) T = T.Left(64) + TEXT("…");
		MY -= 24 * UI;
		Text(T, X0, MY, C, 0.9f);
	}

	// ---- interaction prompt ----
	if (P->bHasFocus && P->Menu == EWLMenu::None)
	{
		const FString L = FString::Printf(TEXT("[E] %s%s"), *P->Focus.Label, P->Focus.HoldTime > 0.f ? TEXT("（按住）") : TEXT(""));
		Panel(SX * 0.5f - 230 * UI, SY - 120 * UI, 460 * UI, 36 * UI);
		Text(L, SX * 0.5f, SY - 113 * UI, FLinearColor(1.f, 0.95f, 0.7f), 1.f, true);
		if (P->HoldProgress > 0.f) Bar(SX * 0.5f - 150 * UI, SY - 78 * UI, 300 * UI, 10 * UI, P->HoldProgress, FLinearColor(0.95f, 0.8f, 0.3f), TEXT(""));
	}

	// ---- menus ----
	if (P->Menu != EWLMenu::None)
	{
		FString Title; TArray<FWLMenuEntry> E;
		P->BuildMenu(Title, E);
		const bool bJournal = P->Menu == EWLMenu::Journal;
		const int32 Start = bJournal ? 0 : FMath::Clamp(P->MenuPage, 0, FMath::Max(0, (E.Num() - 1) / 9)) * 9;
		const int32 N = bJournal ? E.Num() : FMath::Min(9, E.Num() - Start);
		const float MW = 760 * UI, RowH = 46 * UI, MH = 80 * UI + FMath::Max(1, N) * RowH;
		const float MX = SX * 0.5f - MW * 0.5f, MY0 = FMath::Max(20.f * UI, SY * 0.5f - MH * 0.5f);
		Panel(MX, MY0, MW, MH, 0.88f);
		Text(Title, MX + 16 * UI, MY0 + 12 * UI, FLinearColor(0.95f, 0.9f, 0.6f), 1.15f);
		for (int32 k = 0; k < N; ++k)
		{
			const FWLMenuEntry& R = E[Start + k];
			const float RY = MY0 + 50 * UI + k * RowH;
			const FLinearColor C = R.bEnabled ? FLinearColor(0.95f, 0.95f, 0.9f) : FLinearColor(0.5f, 0.5f, 0.5f);
			Text(bJournal ? R.Text : FString::Printf(TEXT("%d. %s"), k + 1, *R.Text), MX + 18 * UI, RY, C, 0.95f);
			FString D = R.Detail; if (D.Len() > 70) D = D.Left(70) + TEXT("…");
			Text(D, MX + 40 * UI, RY + 20 * UI, FLinearColor(0.65f, 0.7f, 0.65f), 0.72f);
		}
		if (N == 0) Text(TEXT("（空）"), MX + 18 * UI, MY0 + 50 * UI, FLinearColor(0.6f, 0.6f, 0.6f));
		Text(bJournal ? TEXT("←→ 翻页 · J / X 关闭") : TEXT("数字键选择 · ←→ 翻页 · X 关闭"), MX + MW - 16 * UI, MY0 + MH - 26 * UI, FLinearColor(0.6f, 0.6f, 0.55f), 0.75f);
	}

	// ---- controls (bottom-right) ----
	Text(TEXT("WASD 移动  Shift 跑  E 交互  空格 攻击  G 防护服  F 换滤芯  Q 以太护盾  Tab 背包  J 日志"), SX * 0.5f, SY - 26 * UI, FLinearColor(0.7f, 0.7f, 0.65f, 0.8f), 0.7f, true);
}

#include "WLPlayer.h"
#include "WLData.h"
#include "WLHUD.h"
#include "WLMutant.h"
#include "WLRadiation.h"
#include "WLRover.h"
#include "WLSurvivalComponent.h"
#include "WLWorld.h"
#include "OWSurvivor.h"
#include "IsoSprite/IsoPixelCameraComponent.h"
#include "IsoSprite/IsoSpriteAnimComponent.h"
#include "IsoSprite/IsoSpriteTypes.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"

AWLPlayer::AWLPlayer()
{
	Survival = CreateDefaultSubobject<UWLSurvivalComponent>(TEXT("Survival"));
}

AWLPlayer* AWLPlayer::Get(const UObject* Ctx)
{
	return Cast<AWLPlayer>(UGameplayStatics::GetPlayerPawn(Ctx, 0));
}

void AWLPlayer::BeginPlay()
{
	Super::BeginPlay();
	Survival->Add(TEXT("canned_food"), 2);
	Survival->Add(TEXT("water"), 2);
	Survival->Add(TEXT("bandage"), 1);
	AddMessage(TEXT("第 7 号备用掩体。外面的读数还没归零。"), FColor(200, 230, 255));
	AddMessage(TEXT("先读读工作台旁边的值班日志，再看看防护服柜。"), FColor(200, 230, 255));
}

void AWLPlayer::AddMessage(const FString& Text, FColor Color)
{
	Messages.Add({ Text, Color, GameTime });
	if (Messages.Num() > 7) Messages.RemoveAt(0);
}

AWLRover* AWLPlayer::CurrentRover() const
{
	AWLWorld* W = AWLWorld::Get(this);
	return W ? W->Rover.Get() : nullptr;
}

float AWLPlayer::EnvironmentRadiation(FString* Where) const
{
	const FVector P = GetActorLocation();
	const UWLRadiationSubsystem* Rad = GetWorld()->GetSubsystem<UWLRadiationSubsystem>();
	const AWLWorld* W = AWLWorld::Get(this);
	if (AWLRover* R = CurrentRover())
		if (R->IsInside(P))
		{
			if (Where) *Where = R->Has(TEXT("hull")) ? TEXT("车厢内") : TEXT("车架上（没有密封）");
			return R->InteriorRadiation();
		}
	const float Out = Rad ? Rad->GetOutdoorRadiation(P) : 0.f;
	const float K = W ? W->ShelterFactor(P) : 1.f;
	if (Where) *Where = K <= 0.f ? TEXT("地堡（安全）") : (K < 1.f ? TEXT("室内") : TEXT("室外"));
	return Out * K;
}

void AWLPlayer::Tick(float Dt)
{
	GameTime += Dt;
	AttackTimer = FMath::Max(0.f, AttackTimer - Dt);
	bMoveLocked = DrivenRover.IsValid() || Menu != EWLMenu::None;
	Super::Tick(Dt);   // movement, camera, world view

	const float Rad = EnvironmentRadiation(&LocationLabel);
	Survival->TickSurvival(Rad, Dt);
	Sprite->Prefix = Survival->bSuitOn ? TEXT("haz") : TEXT("char");
	// Green cast on the picture while radiation is getting into you.
	const float G = FMath::Clamp(Survival->AbsorbedRad / 1.5f, 0.f, 1.f);
	Camera->Grade = FLinearColor(1.f - 0.18f * G, 1.f + 0.05f * G, 1.f - 0.25f * G);

	UpdateFocus();
	HandleInput(Dt);
	if (Survival->IsDead()) Respawn();
}

void AWLPlayer::UpdateFocus()
{
	TArray<FWLInteraction> All;
	const FVector Feet = GetActorLocation() - FVector(0, 0, 90.f);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (IWLInteractHost* H = Cast<IWLInteractHost>(*It)) H->GatherInteractions(Feet, All);
	bHasFocus = false;
	float Best = 1e9f;
	for (const FWLInteraction& I : All)
	{
		const float D = FVector::Dist2D(I.Pos, Feet);
		if (D < I.Range && D < Best) { Best = D; Focus = I; bHasFocus = true; }
	}
	if (DrivenRover.IsValid())
	{
		// While driving only the driver's seat is usable.
		bHasFocus = false;
		for (const FWLInteraction& I : All) if (I.Kind == TEXT("drive") && I.Host.Get() == DrivenRover.Get()) { Focus = I; bHasFocus = true; }
	}
}

void AWLPlayer::HandleInput(float Dt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	auto Pressed = [PC](const FKey& K) { return PC->WasInputKeyJustPressed(K); };

	// Menus.
	if (Pressed(EKeys::Tab)) OpenMenu(Menu == EWLMenu::Inventory ? EWLMenu::None : EWLMenu::Inventory);
	if (Pressed(EKeys::J)) OpenMenu(Menu == EWLMenu::Journal ? EWLMenu::None : EWLMenu::Journal);
	if (Menu != EWLMenu::None)
	{
		if (Pressed(EKeys::X) || Pressed(EKeys::BackSpace)) Menu = EWLMenu::None;
		if (Pressed(EKeys::Right)) ++MenuPage;
		if (Pressed(EKeys::Left)) MenuPage = FMath::Max(0, MenuPage - 1);
		static const FKey Nums[9] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		for (int32 i = 0; i < 9; ++i) if (Pressed(Nums[i])) SelectMenu(i);
		return;
	}

	// Interaction (E): tap, or hold for timed actions.
	if (bHasFocus && PC->IsInputKeyDown(EKeys::E))
	{
		if (Focus.HoldTime <= 0.f)
		{
			if (Pressed(EKeys::E)) if (IWLInteractHost* H = Cast<IWLInteractHost>(Focus.Host.Get())) H->Interact(Focus, this);
		}
		else
		{
			HoldProgress += Dt / Focus.HoldTime;
			if (HoldProgress >= 1.f)
			{
				HoldProgress = 0.f;
				if (IWLInteractHost* H = Cast<IWLInteractHost>(Focus.Host.Get())) H->Interact(Focus, this);
			}
		}
	}
	else HoldProgress = 0.f;

	if (Pressed(EKeys::G)) AddMessage(Survival->ToggleSuit());
	if (Pressed(EKeys::F)) AddMessage(Survival->SwapFilter() ? TEXT("换上了新滤芯") : (Survival->bSuitOn ? TEXT("没有备用滤芯") : TEXT("没穿防护服")));
	if (Pressed(EKeys::Q))
	{
		if (!Survival->HasEffect(TEXT("ward"))) AddMessage(TEXT("你还不会以太护盾（研究终端解锁）"));
		else if (Survival->Aether < 60.f) AddMessage(TEXT("以太能量不足"));
		else { Survival->Aether -= 60.f; Survival->WardTime = 25.f; AddMessage(TEXT("以太护盾展开了"), FColor(120, 220, 255)); }
	}
	if (Pressed(EKeys::SpaceBar) || Pressed(EKeys::LeftMouseButton)) Attack();

	// Driving: WASD steers the rover (screen-relative, same as walking).
	if (AWLRover* R = DrivenRover.Get())
	{
		const FVector Fwd = FRotator(0, IsoSprite::ViewRotation.Yaw, 0).Vector(), Rt = FRotator(0, IsoSprite::ViewRotation.Yaw + 90.f, 0).Vector();
		FVector In = FVector::ZeroVector;
		if (PC->IsInputKeyDown(EKeys::W)) In += Fwd;
		if (PC->IsInputKeyDown(EKeys::S)) In -= Fwd;
		if (PC->IsInputKeyDown(EKeys::D)) In += Rt;
		if (PC->IsInputKeyDown(EKeys::A)) In -= Rt;
		if (!In.IsNearlyZero())
		{
			R->Drive(In.GetSafeNormal(), Dt, this);
			if (R->Fuel <= 0.f) AddMessage(TEXT("没油了"));
		}
	}
}

void AWLPlayer::Attack()
{
	if (AttackTimer > 0.f || DrivenRover.IsValid()) return;
	AttackTimer = 0.6f;
	const FVector Me = GetActorLocation(), Face = FRotator(0.f, Sprite->Facing * 45.f, 0.f).Vector();
	for (TActorIterator<AWLMutant> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - Me;
		const float D = To.Size2D();
		if (D < 90.f || (D < 180.f && FVector::DotProduct(To.GetSafeNormal2D(), Face) > 0.3f))
		{
			UGameplayStatics::ApplyDamage(*It, 20.f, GetController(), this, nullptr);
			return;
		}
	}
}

void AWLPlayer::ToggleDriving(AWLRover* R)
{
	if (DrivenRover.IsValid()) { DrivenRover.Reset(); AddMessage(TEXT("离开驾驶座")); return; }
	if (!R->Has(TEXT("engine"))) { AddMessage(TEXT("车还没有发动机——在工作台做一个发动机组件，再到车尾安装")); return; }
	DrivenRover = R;
	SetActorLocation(R->SeatLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->StopMovementImmediately();
	AddMessage(TEXT("坐上驾驶座。WASD 开车，E 下车"));
}

void AWLPlayer::ReadLore(FName Id)
{
	const FWLLore* L = FWLDatabase::Get().FindLore(Id);
	if (!L) return;
	if (!Survival->LoreRead.Contains(Id))
	{
		Survival->LoreRead.Add(Id);
		if (L->Reputation != 0 && !L->Faction.IsNone()) Survival->Reputation.FindOrAdd(L->Faction) += L->Reputation;
	}
	AddMessage(FString::Printf(TEXT("【%s】%s"), *L->Title, *L->Text), FColor(255, 235, 170));
}

void AWLPlayer::Respawn()
{
	DrivenRover.Reset();
	Menu = EWLMenu::None;
	if (AWLWorld* W = AWLWorld::Get(this)) SetActorLocation(W->RespawnPoint, false, nullptr, ETeleportType::TeleportPhysics);
	Survival->Health = 60.f;
	Survival->RadBuffer = 100.f;
	Survival->Dose = FMath::Min(Survival->Dose, 400.f);
	AddMessage(TEXT("你在地堡的床上醒来，浑身是汗。"), FColor(255, 150, 150));
}

void AWLPlayer::BuildMenu(FString& Title, TArray<FWLMenuEntry>& Out) const
{
	const FWLDatabase& Db = FWLDatabase::Get();
	auto CostText = [&](const TArray<FWLCount>& Cost, bool& bOk)
	{
		TArray<FString> P;
		bOk = true;
		for (const FWLCount& C : Cost)
		{
			const int32 Have = Survival->Count(C.Item);
			bOk &= Have >= C.Count;
			P.Add(FString::Printf(TEXT("%s %d/%d"), *Db.ItemName(C.Item), Have, C.Count));
		}
		return FString::Join(P, TEXT("  "));
	};
	switch (Menu)
	{
	case EWLMenu::Inventory:
	{
		Title = TEXT("背包（数字键使用）");
		TArray<FName> Keys; Survival->Items.GetKeys(Keys);
		Keys.Sort([&](const FName& A, const FName& B) { const FWLItemDef* DA = Db.FindItem(A); const FWLItemDef* DB = Db.FindItem(B); return (DA ? DA->Category : FString()) < (DB ? DB->Category : FString()); });
		for (const FName& K : Keys)
		{
			const FWLItemDef* D = Db.FindItem(K);
			Out.Add({ FString::Printf(TEXT("%s ×%d"), *Db.ItemName(K), Survival->Count(K)), D ? D->Desc : FString(), D && !D->Use.IsEmpty(), K });
		}
		break;
	}
	case EWLMenu::Craft:
		Title = TEXT("工作台");
		for (const FWLRecipe& R : Db.Recipes)
		{
			if (R.Station != TEXT("workbench") || (!R.RequiresTech.IsNone() && !Survival->Unlocked.Contains(R.RequiresTech))) continue;
			bool bOk; const FString Cost = CostText(R.Inputs, bOk);
			Out.Add({ R.Name, Cost, bOk, R.Id });
		}
		break;
	case EWLMenu::Research:
		Title = TEXT("研究终端：科技 与 以太");
		for (const FWLTechNode& T : Db.Tech)
		{
			const bool bDone = Survival->Unlocked.Contains(T.Id);
			bool bReq = true;
			for (const FName& Q : T.Requires) bReq &= Survival->Unlocked.Contains(Q);
			bool bOk; const FString Cost = CostText(T.Cost, bOk);
			const FString Tag = T.Branch == TEXT("magic") ? TEXT("[以太] ") : TEXT("[科技] ");
			Out.Add({ Tag + T.Name + (bDone ? TEXT("（已掌握）") : (bReq ? TEXT("") : TEXT("（缺少前置）"))), T.Desc + TEXT("   ") + (bDone ? FString() : Cost), !bDone && bReq && bOk, T.Id });
		}
		break;
	case EWLMenu::Install:
	{
		Title = TEXT("给车安装部件");
		const AWLRover* R = CurrentRover();
		for (const FWLRoverPart& P : Db.RoverParts)
		{
			const bool bHas = R && R->Has(P.Id);
			const int32 N = Survival->Count(P.Item);
			Out.Add({ P.Name + (bHas ? TEXT("（已安装）") : FString::Printf(TEXT("（需要：%s %d/1）"), *Db.ItemName(P.Item), N)), P.Desc, !bHas && N > 0, P.Id });
		}
		break;
	}
	case EWLMenu::Journal:
	{
		static const TCHAR* Pages[3] = { TEXT("势力"), TEXT("文档"), TEXT("已掌握") };
		const int32 Pg = FMath::Clamp(MenuPage, 0, 2);
		Title = FString::Printf(TEXT("日志 · %s（←→ 翻页）"), Pages[Pg]);
		if (Pg == 0)
			for (const FWLFaction& F : Db.Factions)
			{
				const int32* Rep = Survival->Reputation.Find(F.Id);
				Out.Add({ FString::Printf(TEXT("%s  声望 %+d"), *F.Name, Rep ? *Rep : 0), F.Ideology, true, F.Id });
			}
		else if (Pg == 1)
		{
			for (const FWLLore& L : Db.Lore) if (Survival->LoreRead.Contains(L.Id)) Out.Add({ L.Title, L.Text, true, L.Id });
			if (Out.Num() == 0) Out.Add({ TEXT("还没有读到任何文档"), TEXT("房子里、地堡里散落着纸条"), false, NAME_None });
		}
		else
		{
			for (const FWLTechNode& T : Db.Tech) if (Survival->Unlocked.Contains(T.Id)) Out.Add({ T.Name, T.Desc, true, T.Id });
			if (Out.Num() == 0) Out.Add({ TEXT("还没有解锁任何科技或魔法"), TEXT("在地堡的研究终端用数据盘、变异组织、以太碎片解锁"), false, NAME_None });
		}
		return;   // journal pages are not paged by 9
	}
	default: break;
	}
}

void AWLPlayer::SelectMenu(int32 Index)
{
	FString Title; TArray<FWLMenuEntry> E;
	BuildMenu(Title, E);
	const int32 i = (Menu == EWLMenu::Journal ? 0 : MenuPage * 9) + Index;
	if (Menu == EWLMenu::Journal || !E.IsValidIndex(i)) return;
	const FWLMenuEntry& Sel = E[i];
	const FWLDatabase& Db = FWLDatabase::Get();
	if (Menu == EWLMenu::Inventory)
	{
		const FString R = Survival->UseItem(Sel.Id);
		AddMessage(R.IsEmpty() ? TEXT("这个不能直接用") : R);
		return;
	}
	if (!Sel.bEnabled) { AddMessage(TEXT("条件不够")); return; }
	if (Menu == EWLMenu::Craft)
	{
		const FWLRecipe* R = Db.Recipes.FindByPredicate([&](const FWLRecipe& X) { return X.Id == Sel.Id; });
		if (!R) return;
		for (const FWLCount& C : R->Inputs) Survival->Remove(C.Item, C.Count);
		for (const FWLCount& C : R->Outputs) Survival->Add(C.Item, C.Count);
		AddMessage(FString::Printf(TEXT("做好了：%s"), *R->Name), FColor(160, 255, 160));
	}
	else if (Menu == EWLMenu::Research)
	{
		const FWLTechNode* T = Db.FindTech(Sel.Id);
		if (!T) return;
		for (const FWLCount& C : T->Cost) Survival->Remove(C.Item, C.Count);
		Survival->Unlocked.Add(T->Id);
		AddMessage(FString::Printf(TEXT("掌握了：%s——%s"), *T->Name, *T->Desc), FColor(120, 220, 255));
	}
	else if (Menu == EWLMenu::Install)
	{
		const FWLRoverPart* P = Db.RoverParts.FindByPredicate([&](const FWLRoverPart& X) { return X.Id == Sel.Id; });
		AWLRover* R = CurrentRover();
		if (!P || !R || !Survival->Remove(P->Item)) return;
		R->Install(P->Id);
		AddMessage(FString::Printf(TEXT("装上了：%s"), *P->Name), FColor(160, 255, 160));
	}
}

AWLGameMode::AWLGameMode()
{
	DefaultPawnClass = AWLPlayer::StaticClass();
	PlayerControllerClass = AOWTownController::StaticClass();
	HUDClass = AWLHUD::StaticClass();
}

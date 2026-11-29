#include "TDGameMode.h"
#include "TDPath.h"
#include "TDEnemy.h"
#include "TDTower.h"
#include "TDBuildSlot.h"
#include "TDEffect.h"
#include "TDPlayerController.h"
#include "TDCameraPawn.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/PostProcessVolume.h"
#include "Camera/PlayerCameraManager.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "TD"

ATDGameMode::ATDGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PlayerControllerClass = ATDPlayerController::StaticClass();
	DefaultPawnClass = ATDCameraPawn::StaticClass();
	HUDClass = nullptr;
	BuildDefaultWaves();
}

void ATDGameMode::BuildDefaultWaves()
{
	auto G = [](ETDEnemyKind K, int32 N, float Interval, float Delay = 0.f)
	{
		FTDSpawnGroup S; S.Kind = K; S.Count = N; S.Interval = Interval; S.StartDelay = Delay; return S;
	};
	using K = ETDEnemyKind;
	auto W = [](std::initializer_list<FTDSpawnGroup> L) { FTDWave Wv; Wv.Groups = L; return Wv; };
	Waves = {
		W({ G(K::Goblin, 8, 1.1f) }),
		W({ G(K::Goblin, 10, 0.85f), G(K::Slime, 6, 1.0f, 4.f) }),
		W({ G(K::Goblin, 8, 0.9f), G(K::Wolf, 6, 0.6f, 5.f), G(K::Bat, 6, 0.7f, 9.f) }),
		W({ G(K::Orc, 4, 2.2f), G(K::Slime, 10, 0.7f, 2.f), G(K::Goblin, 8, 0.8f, 6.f) }),
		W({ G(K::Wolf, 12, 0.45f), G(K::Bat, 10, 0.5f, 3.f), G(K::Revenant, 4, 1.2f, 7.f) }),
		W({ G(K::Orc, 8, 1.4f), G(K::Revenant, 6, 1.0f, 3.f), G(K::Slime, 12, 0.5f, 5.f) }),
		W({ G(K::Ogre, 1, 1.f, 6.f), G(K::Goblin, 15, 0.55f), G(K::Bat, 12, 0.45f, 8.f) }),
		W({ G(K::Orc, 12, 1.0f), G(K::Revenant, 10, 0.7f, 4.f), G(K::Wolf, 10, 0.45f, 8.f) }),
		W({ G(K::Dragon, 1, 1.f, 8.f), G(K::Orc, 12, 0.9f), G(K::Bat, 14, 0.4f, 3.f), G(K::Slime, 14, 0.45f, 6.f) }),
		W({ G(K::Ogre, 2, 5.f, 2.f), G(K::Dragon, 2, 8.f, 10.f), G(K::Orc, 14, 0.8f), G(K::Revenant, 12, 0.6f, 5.f), G(K::Bat, 16, 0.35f, 8.f) }),
	};
}

void ATDGameMode::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ATDPath> It(GetWorld()); It; ++It) { Path = *It; break; }
	Gold = StartGold;
	Lives = StartLives;
	Phase = ETDPhase::Building;
	CurrentWave = -1;
}

// ---- Stats with banners and decrees ----------------------------------------------------------

int32 ATDGameMode::GetTraitCount(ETDTrait Trait) const
{
	int32 N = 0;
	for (const ATDTower* T : Towers)
	{
		if (T && TD::TowerTraits(T->GetTowerType()).Contains(Trait)) ++N;
	}
	if (Trait == ETDTrait::Crown && HasDecree(ETDDecree::CrownCrest)) N += 2;
	return N;
}

int32 ATDGameMode::GetTraitTier(ETDTrait Trait) const
{
	const int32 N = GetTraitCount(Trait);
	int32 Tier = 0;
	for (int32 Threshold : TD::TraitThresholds(Trait))
	{
		if (N >= Threshold) ++Tier;
	}
	return Tier;
}

FTDTowerLevelStats ATDGameMode::GetEffectiveStats(ETDTowerType Type, int32 Level) const
{
	FTDTowerLevelStats S = TD::GetTowerStats(Type, Level);
	float DamageMul = 1.f, RateMul = 1.f, RangeMul = 1.f, SplashMul = 1.f;

	const int32 Ranger = GetTraitTier(ETDTrait::Ranger);
	const int32 Artillery = GetTraitTier(ETDTrait::Artillery);
	const int32 ArcaneT = GetTraitTier(ETDTrait::Arcane);
	const int32 Crown = GetTraitTier(ETDTrait::Crown);
	const int32 Forge = GetTraitTier(ETDTrait::Forge);

	switch (Type)
	{
	case ETDTowerType::Archer:
		RateMul *= Ranger == 2 ? 1.5f : (Ranger == 1 ? 1.2f : 1.f);
		if (HasDecree(ETDDecree::SharpArrows)) DamageMul *= 1.3f;
		break;
	case ETDTowerType::Cannon:
		DamageMul *= Artillery == 2 ? 1.25f : (Artillery == 1 ? 1.1f : 1.f);
		SplashMul *= Artillery == 2 ? 1.4f : (Artillery == 1 ? 1.2f : 1.f);
		if (HasDecree(ETDDecree::Gunpowder)) SplashMul *= 1.3f;
		break;
	case ETDTowerType::Mage:
		DamageMul *= ArcaneT == 2 ? 1.6f : (ArcaneT == 1 ? 1.25f : 1.f);
		if (HasDecree(ETDDecree::ArcaneResonance)) DamageMul *= 1.3f;
		if (HasDecree(ETDDecree::FrostEnchant)) { S.Slow = 0.35f; S.SlowDuration = 1.5f; }
		break;
	}
	RangeMul *= Crown == 2 ? 1.15f : (Crown == 1 ? 1.08f : 1.f);
	if (HasDecree(ETDDecree::EagleEye)) RangeMul *= 1.12f;
	if (HasDecree(ETDDecree::RapidFire)) RateMul *= 1.15f;
	if (!S.bMagic) S.ArmorPierce = Forge == 2 ? 1.f : (Forge == 1 ? 0.5f : 0.f);

	S.Damage *= DamageMul;
	S.Cooldown /= RateMul;
	S.Range *= RangeMul;
	S.SplashRadius *= SplashMul;
	return S;
}

int32 ATDGameMode::GetBuildCost(ETDTowerType Type) const
{
	return FMath::RoundToInt(TD::GetTowerStats(Type, 1).Cost * CostMultiplier());
}

int32 ATDGameMode::GetUpgradeCost(const ATDTower* Tower) const
{
	if (!Tower || !Tower->CanUpgrade()) return 0;
	return FMath::RoundToInt(TD::GetTowerStats(Tower->GetTowerType(), Tower->GetTowerLevel() + 1).Cost * CostMultiplier());
}

int32 ATDGameMode::GetSellValue(const ATDTower* Tower) const
{
	return Tower ? FMath::RoundToInt(Tower->GetInvested() * 0.6f) : 0;
}

// ---- Player actions ------------------------------------------------------------------------

bool ATDGameMode::TryBuild(ATDBuildSlot* Slot, ETDTowerType Type)
{
	if (!Slot || !Slot->IsEmpty() || Phase == ETDPhase::Defeat || Phase == ETDPhase::Victory) return false;
	const int32 Cost = GetBuildCost(Type);
	if (Gold < Cost) return false;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATDTower* T = GetWorld()->SpawnActor<ATDTower>(Slot->GetActorLocation(), FRotator(0, -90, 0), P);
	if (!T) return false;
	Gold -= Cost;
	T->Init(Type, Slot, Cost);
	Slot->Tower = T;
	Slot->SetPlotVisible(false);
	Towers.Add(T);
	AddPopup(Slot->GetActorLocation() + FVector(0, 0, 200), FText::Format(LOCTEXT("Spend", "-{0}"), Cost), TD::Hex(0xF2C94C));
	return true;
}

bool ATDGameMode::TryUpgrade(ATDTower* Tower)
{
	if (!Tower || !Tower->CanUpgrade()) return false;
	const int32 Cost = GetUpgradeCost(Tower);
	if (Gold < Cost) return false;
	Gold -= Cost;
	Tower->Upgrade(Cost);
	AddPopup(Tower->GetActorLocation() + FVector(0, 0, 260), FText::Format(LOCTEXT("Spend", "-{0}"), Cost), TD::Hex(0xF2C94C));
	return true;
}

void ATDGameMode::Sell(ATDTower* Tower)
{
	if (!Tower) return;
	const int32 Value = GetSellValue(Tower);
	Gold += Value;
	AddPopup(Tower->GetActorLocation() + FVector(0, 0, 200), FText::Format(LOCTEXT("Gain", "+{0}"), Value), TD::Hex(0xF2C94C));
	ATDEffect::Spawn(GetWorld(), Tower->GetActorLocation() + FVector(0, 0, 40), TD::Hex(0xB59A74), 1.3f, 0.6f, 14, 0.f);
	if (ATDBuildSlot* Slot = Tower->GetSlot())
	{
		Slot->Tower = nullptr;
		Slot->SetPlotVisible(true);
	}
	Towers.Remove(Tower);
	Tower->Destroy();
}

void ATDGameMode::CallNextWave()
{
	if (Phase != ETDPhase::Building || IsChoosingDecree()) return;
	if (CurrentWave + 1 >= Waves.Num()) return;
	if (HasStarted() && Countdown > 1.f)
	{
		const int32 Bonus = FMath::CeilToInt(Countdown);
		Gold += Bonus;
		if (Path) AddPopup(Path->GetLocationAt(0.f) + FVector(0, 0, 250), FText::Format(LOCTEXT("Early", "提前出战 +{0}"), Bonus), TD::Hex(0xF2C94C));
	}
	StartWave(CurrentWave + 1);
}

void ATDGameMode::ChooseDecree(int32 Index)
{
	if (!DecreeChoices.IsValidIndex(Index)) return;
	const ETDDecree D = DecreeChoices[Index];
	OwnedDecrees.Add(D);
	if (D == ETDDecree::Treasury) Gold += 200;
	if (D == ETDDecree::Fortify) Lives += 6;
	DecreeChoices.Reset();
	UGameplayStatics::SetGamePaused(this, false);
}

FString ATDGameMode::DebugCapture(const FString& FileName, int32 Width, int32 Height)
{
	APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Cam) return FString();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASceneCapture2D* Capture = GetWorld()->SpawnActor<ASceneCapture2D>(Cam->GetCameraLocation(), Cam->GetCameraRotation(), P);
	if (!Capture) return FString();
	UTextureRenderTarget2D* RT = UKismetRenderingLibrary::CreateRenderTarget2D(this, Width, Height, RTF_RGBA8_SRGB);
	USceneCaptureComponent2D* C = Capture->GetCaptureComponent2D();
	C->TextureTarget = RT;
	C->CaptureSource = SCS_FinalToneCurveHDR;
	C->FOVAngle = Cam->GetFOVAngle();
	C->bCaptureEveryFrame = false;
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
	{
		C->PostProcessSettings = It->Settings;
		C->PostProcessBlendWeight = 1.f;
		break;
	}
	C->CaptureScene();
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Captures"));
	UKismetRenderingLibrary::ExportRenderTarget(this, RT, Dir, FileName + TEXT(".png"));
	Capture->Destroy();
	return Dir / FileName + TEXT(".png");
}

// ---- Waves ---------------------------------------------------------------------------------

void ATDGameMode::StartWave(int32 Index)
{
	if (!Waves.IsValidIndex(Index) || !Path) return;
	CurrentWave = Index;
	Phase = ETDPhase::Wave;
	WaveClock = 0.f;
	Pending.Reset();
	for (const FTDSpawnGroup& G : Waves[Index].Groups)
	{
		for (int32 i = 0; i < G.Count; ++i)
		{
			Pending.Add({ G.Kind, G.StartDelay + i * G.Interval });
		}
	}
	Pending.Sort([](const FPendingSpawn& A, const FPendingSpawn& B) { return A.Time > B.Time; }); // pop from back
}

void ATDGameMode::SpawnEnemy(ETDEnemyKind Kind)
{
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATDEnemy* E = GetWorld()->SpawnActor<ATDEnemy>(Path->GetLocationAt(0.f), FRotator::ZeroRotator, P);
	if (!E) return;
	const float Lateral = FMath::FRandRange(-1.f, 1.f) * (Path->RoadWidth * 0.3f);
	E->Init(Kind, Path, 1.f + HealthGrowthPerWave * CurrentWave, Lateral);
	Enemies.Add(E);
}

void ATDGameMode::FinishWave()
{
	const int32 Bonus = 20 + 5 * (CurrentWave + 1);
	Gold += Bonus;
	if (HasDecree(ETDDecree::Interest))
	{
		Gold += FMath::Min(40, FMath::FloorToInt(Gold * 0.1f));
	}
	if (CurrentWave + 1 >= Waves.Num())
	{
		Phase = ETDPhase::Victory;
		return;
	}
	Phase = ETDPhase::Building;
	Countdown = TimeBetweenWaves;
	if (DecreeAfterWaves.Contains(CurrentWave + 1))
	{
		RollDecrees();
	}
}

void ATDGameMode::RollDecrees()
{
	TArray<ETDDecree> Pool;
	for (int32 i = 0; i < (int32)ETDDecree::Count; ++i)
	{
		const ETDDecree D = (ETDDecree)i;
		const bool bRepeatable = D == ETDDecree::Treasury || D == ETDDecree::Fortify;
		if (bRepeatable || !HasDecree(D)) Pool.Add(D);
	}
	DecreeChoices.Reset();
	while (DecreeChoices.Num() < 3 && Pool.Num() > 0)
	{
		DecreeChoices.Add(Pool[FMath::RandHelper(Pool.Num())]);
		Pool.Remove(DecreeChoices.Last());
	}
	UGameplayStatics::SetGamePaused(this, true);
}

// ---- Events --------------------------------------------------------------------------------

void ATDGameMode::OnEnemyKilled(ATDEnemy* Enemy, int32 BaseGold)
{
	const int32 CrownTier = GetTraitTier(ETDTrait::Crown);
	const int32 Reward = FMath::RoundToInt(BaseGold * (HasDecree(ETDDecree::Plunder) ? 1.4f : 1.f)) + CrownTier;
	Gold += Reward;
	AddPopup(Enemy->GetActorLocation() + FVector(0, 0, 140), FText::Format(LOCTEXT("Gain", "+{0}"), Reward), TD::Hex(0xF2C94C));
}

void ATDGameMode::OnEnemyLeaked(ATDEnemy* Enemy, int32 LivesCost)
{
	if (Phase == ETDPhase::Defeat || Phase == ETDPhase::Victory) return;
	Lives = FMath::Max(0, Lives - LivesCost);
	AddPopup(Enemy->GetActorLocation() + FVector(0, 0, 160), FText::Format(LOCTEXT("Leak", "-{0} ♥"), LivesCost), TD::Hex(0xE0402A));
	if (Lives <= 0)
	{
		Phase = ETDPhase::Defeat;
		Pending.Reset();
	}
}

void ATDGameMode::AddPopup(const FVector& World, const FText& Text, const FLinearColor& Color)
{
	FTDPopup P;
	P.World = World;
	P.Text = Text;
	P.Color = Color;
	Popups.Add(P);
	if (Popups.Num() > 24) Popups.RemoveAt(0);
}

void ATDGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Refresh the living list.
	Enemies.RemoveAll([](const TObjectPtr<ATDEnemy>& E) { return !IsValid(E); });
	Towers.RemoveAll([](const TObjectPtr<ATDTower>& T) { return !IsValid(T); });
	LivingCache.Reset();
	for (ATDEnemy* E : Enemies)
	{
		if (E->IsAlive()) LivingCache.Add(E);
	}

	for (FTDPopup& P : Popups) P.Age += DeltaSeconds;
	Popups.RemoveAll([](const FTDPopup& P) { return P.Age > 1.3f; });

	switch (Phase)
	{
	case ETDPhase::Wave:
		WaveClock += DeltaSeconds;
		while (Pending.Num() > 0 && Pending.Last().Time <= WaveClock)
		{
			SpawnEnemy(Pending.Last().Kind);
			Pending.Pop();
		}
		if (Pending.Num() == 0 && LivingCache.Num() == 0)
		{
			FinishWave();
		}
		break;
	case ETDPhase::Building:
		if (HasStarted() && !IsChoosingDecree())
		{
			Countdown -= DeltaSeconds;
			if (Countdown <= 0.f) StartWave(CurrentWave + 1);
		}
		break;
	default:
		break;
	}
}

#undef LOCTEXT_NAMESPACE

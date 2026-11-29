#include "WLSurvivalComponent.h"
#include "WLData.h"

UWLSurvivalComponent::UWLSurvivalComponent() { PrimaryComponentTick.bCanEverTick = false; }

void UWLSurvivalComponent::BeginPlay()
{
	Super::BeginPlay();
	for (const FWLFaction& F : FWLDatabase::Get().Factions) Reputation.Add(F.Id, F.StartReputation);
}

void UWLSurvivalComponent::TickSurvival(float Rad, float Dt)
{
	AmbientRad = Rad;
	float Eff = Rad;
	if (bSuitOn)
	{
		Eff *= 1.f - (SuitFilter > 0.f ? SuitProtection : SuitProtectionNoFilter);
		const float Drain = (0.02f + Rad * 0.35f) * (HasEffect(TEXT("suit_mk2")) ? 0.5f : 1.f);
		SuitFilter = FMath::Max(0.f, SuitFilter - Drain * Dt);
	}
	if (WardTime > 0.f) { Eff *= 0.2f; WardTime = FMath::Max(0.f, WardTime - Dt); }
	AbsorbedRad = Eff;

	// Radiation buffer behaves like breath: drains while exposed, refills in clean air.
	if (Eff < 0.02f) RadBuffer = FMath::Min(100.f, RadBuffer + BufferRegen * Dt);
	else RadBuffer = FMath::Max(0.f, RadBuffer - Eff * Dt * 1.f);
	if (RadBuffer <= 0.f && Eff > 0.f)
	{
		Dose = FMath::Min(1000.f, Dose + Eff * 4.f * Dt);
		Health -= Eff * 1.5f * Dt;
	}

	Hunger = FMath::Max(0.f, Hunger - HungerRate * Dt);
	Thirst = FMath::Max(0.f, Thirst - ThirstRate * Dt);
	if (Hunger <= 0.f) Health -= 0.3f * Dt;
	if (Thirst <= 0.f) Health -= 0.4f * Dt;
	if (Hunger > 40.f && Thirst > 40.f && RadBuffer > 50.f) Health += 0.2f * Dt;
	Health = FMath::Clamp(Health, 0.f, MaxHealth());

	if (HasEffect(TEXT("radsense")) || HasEffect(TEXT("ward"))) Aether = FMath::Min(100.f, Aether + 1.f * Dt);
}

void UWLSurvivalComponent::Add(FName Item, int32 N) { if (N > 0) Items.FindOrAdd(Item) += N; }

bool UWLSurvivalComponent::Remove(FName Item, int32 N)
{
	int32* C = Items.Find(Item);
	if (!C || *C < N) return false;
	*C -= N;
	if (*C <= 0) Items.Remove(Item);
	return true;
}

FString UWLSurvivalComponent::UseItem(FName Item)
{
	const FWLItemDef* D = FWLDatabase::Get().FindItem(Item);
	if (!D || D->Use.IsEmpty() || Count(Item) <= 0) return FString();
	if (D->Use == TEXT("equip_suit")) return ToggleSuit();
	if (D->Use.StartsWith(TEXT("filter")))
		return SwapFilter() ? TEXT("换上了新滤芯") : TEXT("得先穿上防护服");
	TArray<FString> Parts;
	D->Use.ParseIntoArray(Parts, TEXT(","));
	for (const FString& P : Parts)
	{
		FString K, V;
		if (!P.Split(TEXT(":"), &K, &V)) continue;
		const float X = FCString::Atof(*V);
		if (K == TEXT("hunger")) Hunger = FMath::Min(100.f, Hunger + X);
		else if (K == TEXT("thirst")) Thirst = FMath::Min(100.f, Thirst + X);
		else if (K == TEXT("health")) Health = FMath::Min(MaxHealth(), Health + X);
		else if (K == TEXT("dose")) Dose = FMath::Clamp(Dose + X, 0.f, 1000.f);
		else if (K == TEXT("aether")) Aether = FMath::Min(100.f, Aether + X);
	}
	Remove(Item);
	return FString::Printf(TEXT("使用了 %s"), *D->Name);
}

bool UWLSurvivalComponent::SwapFilter()
{
	if (!bSuitOn || Count(TEXT("filter")) <= 0) return false;
	Remove(TEXT("filter"));
	SuitFilter = 100.f;
	return true;
}

FString UWLSurvivalComponent::ToggleSuit()
{
	if (bSuitOn) { bSuitOn = false; return TEXT("脱下了防护服"); }
	if (Count(TEXT("hazmat_suit")) <= 0) return TEXT("没有防护服");
	bSuitOn = true;
	if (SuitFilter <= 0.f && Count(TEXT("filter")) > 0) { Remove(TEXT("filter")); SuitFilter = 100.f; }
	return SuitFilter > 0.f ? TEXT("穿上了防护服") : TEXT("穿上了防护服——但没有滤芯！");
}

bool UWLSurvivalComponent::HasEffect(FName Effect) const
{
	for (const FName& Id : Unlocked)
		if (const FWLTechNode* T = FWLDatabase::Get().FindTech(Id)) if (T->Effect == Effect) return true;
	return false;
}

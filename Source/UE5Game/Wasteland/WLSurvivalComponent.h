#pragma once

// 主角的生存数值、背包、解锁状态。
//   辐射：像 MC 水下的氧气条——暴露在辐射里"辐射余量"会往下掉，掉光后开始累积"辐射剂量"并扣血。
//         离开辐射（地堡、密封的车厢）余量会回满。剂量要吃抗辐射药才会降，剂量越高最大生命越低。
//   防护服：穿上后挡掉大部分辐射，代价是滤芯持续消耗；滤芯用完防护效果大减（按 F 换滤芯）。
//   饥饿 / 口渴：随时间下降，归零扣血。

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WLSurvivalComponent.generated.h"

UCLASS(ClassGroup = (Wasteland), meta = (BlueprintSpawnableComponent))
class UE5GAME_API UWLSurvivalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWLSurvivalComponent();
	virtual void BeginPlay() override;

	// ---- stats ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float Health = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float RadBuffer = 100.f;     // 辐射余量 0..100
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float Dose = 0.f;           // 累积剂量 0..1000
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float Hunger = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float Thirst = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float Aether = 0.f;         // 以太能量（魔法）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") bool bSuitOn = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float SuitFilter = 0.f;     // 滤芯 0..100
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Survival") float WardTime = 0.f;       // 以太护盾剩余秒数

	// ---- tuning ----
	UPROPERTY(EditAnywhere, Category = "Survival|Tuning") float BufferRegen = 12.f;
	UPROPERTY(EditAnywhere, Category = "Survival|Tuning") float HungerRate = 0.05f;
	UPROPERTY(EditAnywhere, Category = "Survival|Tuning") float ThirstRate = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Survival|Tuning") float SuitProtection = 0.92f;
	UPROPERTY(EditAnywhere, Category = "Survival|Tuning") float SuitProtectionNoFilter = 0.4f;

	/** 当前环境辐射（rad/s，进入身体前）和实际吸收的辐射。HUD 显示用。 */
	UPROPERTY(BlueprintReadOnly, Category = "Survival") float AmbientRad = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Survival") float AbsorbedRad = 0.f;

	/** 每帧由主角调用：传入当前位置的环境辐射。 */
	void TickSurvival(float AmbientRadiation, float DeltaTime);
	float MaxHealth() const { return FMath::Clamp(100.f - Dose / 10.f, 40.f, 100.f); }
	void Damage(float Amount) { Health = FMath::Max(0.f, Health - Amount); }
	bool IsDead() const { return Health <= 0.f; }

	// ---- inventory ----
	UPROPERTY(BlueprintReadOnly, Category = "Survival") TMap<FName, int32> Items;
	int32 Count(FName Item) const { const int32* C = Items.Find(Item); return C ? *C : 0; }
	void Add(FName Item, int32 N = 1);
	bool Remove(FName Item, int32 N = 1);
	/** 使用物品（按 items.json 的 Use 字段）。返回提示文字（空 = 不能用）。 */
	FString UseItem(FName Item);
	/** 换滤芯。 */
	bool SwapFilter();
	/** 穿 / 脱防护服。 */
	FString ToggleSuit();

	// ---- knowledge ----
	TSet<FName> Unlocked;   // tech ids
	TSet<FName> LoreRead;
	TMap<FName, int32> Reputation;
	bool HasEffect(FName Effect) const;
};

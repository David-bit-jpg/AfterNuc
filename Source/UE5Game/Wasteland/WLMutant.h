#pragma once

// 变异怪物（"空心人"）：在出生点附近游荡；看见玩家（视线不被墙挡）就追。
// 玩家躲在密封的车里时，它们会去撞车体，撞出破口。玩家看不见它们时不画出来（和 Zomboid 一样）。

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "WLMutant.generated.h"

class UIsoSpriteAnimComponent;

UCLASS()
class UE5GAME_API AWLMutant : public ACharacter
{
	GENERATED_BODY()

public:
	AWLMutant();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mutant") TObjectPtr<UIsoSpriteAnimComponent> Sprite;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutant") float Health = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutant") float SightRange = 1300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutant") float AttackDamage = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutant") float WalkSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mutant") float ChaseSpeed = 340.f;

private:
	FVector Home, WanderTarget;
	float WanderTimer = 0.f, AlertTimer = 0.f, AttackTimer = 0.f, FlashTimer = 0.f;
};

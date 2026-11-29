#pragma once

// 主角（继承小镇示例的主角：8 方向精灵、像素相机、WASD）。加上：
//   生存数值、背包、交互（E，长按的会显示进度）、菜单（背包 Tab / 制作 / 研究 / 装车 / 日志 J）、
//   开车、近战（空格 / 左键）、以太护盾（Q）、穿脱防护服（G）、换滤芯（F）、死亡后在地堡重生。

#include "CoreMinimal.h"
#include "OWSpriteSurvivor.h"
#include "WLInteract.h"
#include "WLPlayer.generated.h"

class UWLSurvivalComponent;
class AWLRover;
class AWLWorld;

UENUM(BlueprintType)
enum class EWLMenu : uint8 { None, Inventory, Craft, Research, Install, Journal };

struct FWLMenuEntry
{
	FString Text;
	FString Detail;
	bool bEnabled = true;
	FName Id;
};

struct FWLMessage { FString Text; FColor Color; float Time; };

UCLASS()
class UE5GAME_API AWLPlayer : public AOWSpriteSurvivor
{
	GENERATED_BODY()

public:
	AWLPlayer();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	static AWLPlayer* Get(const UObject* Ctx);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Wasteland") TObjectPtr<UWLSurvivalComponent> Survival;

	// ---- state read by the HUD ----
	EWLMenu Menu = EWLMenu::None;
	int32 MenuPage = 0;
	TArray<FWLMessage> Messages;
	FWLInteraction Focus;
	bool bHasFocus = false;
	float HoldProgress = 0.f;   // 0..1 while holding E on a hold interaction
	TWeakObjectPtr<AWLRover> DrivenRover;
	FString LocationLabel;
	float GameTime = 0.f;

	void AddMessage(const FString& Text, FColor Color = FColor(230, 230, 220));
	void OpenMenu(EWLMenu M) { Menu = M; MenuPage = 0; }
	void BuildMenu(FString& Title, TArray<FWLMenuEntry>& Entries) const;
	void ToggleDriving(AWLRover* Rover);
	void ReadLore(FName Id);
	AWLRover* CurrentRover() const;
	/** 当前位置的环境辐射（考虑地堡、房子、车厢）。 */
	float EnvironmentRadiation(FString* OutWhere = nullptr) const;

private:
	void HandleInput(float Dt);
	void UpdateFocus();
	void SelectMenu(int32 Index);
	void Attack();
	void Respawn();
	float AttackTimer = 0.f;
};

UCLASS()
class UE5GAME_API AWLGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AWLGameMode();
};

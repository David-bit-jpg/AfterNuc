#pragma once

// 画布 HUD（模板阶段先不用 UMG）：左下生存数值条，左上盖革计数器和位置，右上车况，
// 屏幕中下交互提示和长按进度，左侧消息，中间菜单。

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "WLHUD.generated.h"

class UFont;

UCLASS()
class UE5GAME_API AWLHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;

private:
	void Text(const FString& S, float X, float Y, FLinearColor C = FLinearColor::White, float Scale = 1.f, bool bCenter = false);
	void Bar(float X, float Y, float W, float H, float Frac, FLinearColor Fill, const FString& Label);
	void Panel(float X, float Y, float W, float H, float Alpha = 0.7f);
	UPROPERTY(Transient) TObjectPtr<UFont> Font;
	float UI = 1.f;
};

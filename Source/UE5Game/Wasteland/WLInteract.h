#pragma once

// 交互框架：世界、车等"宿主"每帧列出玩家附近能交互的点（位置 + 提示文字），玩家选最近的，按 E 执行。
// HoldTime > 0 的是长按（比如修补破口）。

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "WLInteract.generated.h"

class AWLPlayer;

USTRUCT()
struct FWLInteraction
{
	GENERATED_BODY()
	FName Kind;
	FVector Pos = FVector::ZeroVector;
	FString Label;
	int32 Index = INDEX_NONE;
	float HoldTime = 0.f;
	float Range = 160.f;
	TWeakObjectPtr<UObject> Host;
};

UINTERFACE(meta = (CannotImplementInterfaceInBlueprint))
class UWLInteractHost : public UInterface { GENERATED_BODY() };

class IWLInteractHost
{
	GENERATED_BODY()
public:
	virtual void GatherInteractions(const FVector& Feet, TArray<FWLInteraction>& Out) {}
	virtual void Interact(const FWLInteraction& I, AWLPlayer* Player) {}
};

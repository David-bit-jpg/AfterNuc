#pragma once

// The worker's animation instance: the stock graph walks, crouches and climbs; digging is laid over it from the waist up,
// in time with what the hands do to the earth.

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "OWMoleAnim.generated.h"

class UAnimSequence;

UCLASS()
class UE5GAME_API UOWMoleAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Dig;
	float DigW = 0.f, DigAt = 0.f, DigPitch = 0.f;   // how much, where in the cycle (0..1), looking up or down (degrees)
protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};

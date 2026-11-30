#pragma once

// Drill rig for the layered underground prototype: drives on the surface and underground with the same top-down
// camera, drills through rock it runs into (harder rock = slower), collects what it digs, and drills shafts down to
// the next layer (C) or up (X). The player rides in it (F to get in / out).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWDrillRig.generated.h"

class AOWUnderground;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

UCLASS()
class UE5GAME_API AOWDrillRig : public AActor
{
	GENERATED_BODY()

public:
	AOWDrillRig();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category = "Drill") bool Interact(APawn* Who);
	bool IsDriver(const APawn* Who) const { return Driver == Who; }
	UFUNCTION(BlueprintCallable, Category = "Drill") void SetDrive(float Throttle, float Steer) { InThrottle = Throttle; InSteer = Steer; }
	/** C：钻竖井下到下一层；X：往上钻一层（第 1 层往上 = 回地面）。 */
	UFUNCTION(BlueprintCallable, Category = "Drill") bool Descend();
	UFUNCTION(BlueprintCallable, Category = "Drill") bool Ascend();
	FVector SeatLocation() const { return GetActorLocation() + FVector(0, 0, 90.f); }
	/** 下车点（车后方，地下会清出一块空地）。 */
	FVector ExitLocation();
	int32 GetLayer() const { return Layer; }
	FString StatusText() const;

	UPROPERTY(EditAnywhere, Category = "Drill") float MaxSpeed = 380.f;
	UPROPERTY(EditAnywhere, Category = "Drill") float TurnRate = 90.f;
	/** 钻头每秒对每格扣多少耐久（泥 0.6，石 1.2，深层石 2，水晶 2.6）。 */
	UPROPERTY(EditAnywhere, Category = "Drill") float DrillPower = 1.6f;
	/** 测试用：不为 0 时有司机就按这个油门开。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Drill") float DebugThrottle = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Drill") TMap<FString, int32> Cargo;

private:
	void Build();
	UStaticMeshComponent* Part(UStaticMesh* Mesh, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot = FRotator::ZeroRotator);
	void Drive(float Dt);

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> DrillHead;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Lamp;
	TWeakObjectPtr<AOWUnderground> Under;
	TWeakObjectPtr<APawn> Driver;
	int32 Layer = 0;
	float InThrottle = 0.f, InSteer = 0.f, Speed = 0.f, Spin = 0.f;
	bool bDrilling = false;
	FString LastGain;
	float LastGainTime = -10.f;
};

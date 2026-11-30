#pragma once

// Rover prototype (the Barotrauma half of the game): a drivable vehicle you can walk around in, with three sealed
// compartments that each track air and radiation. Hull breaches and the open airlock let the outside in; life support
// cleans the air; breaches are repaired by hand. Shown as a cutaway while the player is inside.
// Built from 1 m panels (engine cube + the pixel tiles, UV-mapped so textures stay put while it moves).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWPixelRover.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInstanceDynamic;

UCLASS()
class UE5GAME_API AOWPixelRover : public AActor
{
	GENERATED_BODY()

public:
	AOWPixelRover();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** F：在驾驶座附近 = 坐下/起身；在气闸门附近 = 开/关门。返回是否做了什么。 */
	UFUNCTION(BlueprintCallable, Category = "Rover") bool Interact(APawn* Who);
	bool IsDriver(const APawn* Who) const { return Driver == Who; }
	/** 驾驶输入：Throttle -1..1（W/S），Steer -1..1（A/D）。 */
	UFUNCTION(BlueprintCallable, Category = "Rover") void SetDrive(float Throttle, float Steer) { InThrottle = Throttle; InSteer = Steer; }
	/** 按住 R：修旁边的破口（每次调用推进 DeltaTime）。返回正在修的进度 0..1，没在修 = -1。 */
	float Repair(const FVector& Where, float DeltaTime);
	/** 测试用：随机打一个破口。 */
	UFUNCTION(BlueprintCallable, Category = "Rover") void DebugBreach();
	FVector SeatLocation() const;
	/** 某个世界坐标在哪个舱室（-1 = 不在车里）。 */
	int32 RoomAt(const FVector& World) const;
	/** 屋外这个位置的辐射（热点 + 底噪）。 */
	float OutsideRadiation(const FVector& World) const;
	static constexpr float OutsideAir = 25.f;
	/** 读数：车里给所在舱室的空气/辐射，车外给屋外值。Where = 舱室名或 "Outside"。 */
	void GetReadings(const FVector& World, float& Air, float& Rad, FString& Where) const;
	bool IsAirlockOpen() const { return bAirlockOpen; }

	UPROPERTY(EditAnywhere, Category = "Rover") float MaxSpeed = 650.f;
	UPROPERTY(EditAnywhere, Category = "Rover") float TurnRate = 70.f;
	/** 测试用：不为 0 时有司机就按这个油门开（覆盖键盘）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover") float DebugThrottle = 0.f;
	/** 辐射热点：x, y = 世界坐标（cm），z = 半径（cm）；中心峰值 90。 */
	UPROPERTY(EditAnywhere, Category = "Rover") TArray<FVector> Hotspots;

private:
	struct FRoom { FString Name; FBox Local; float Air = 100.f; float Rad = 0.f; int32 Breaches = 0; UStaticMeshComponent* Overlay = nullptr; UMaterialInstanceDynamic* OverlayMID = nullptr; UTextRenderComponent* Text = nullptr; };
	struct FPanel { UInstancedStaticMeshComponent* Pool = nullptr; int32 Index = INDEX_NONE; FTransform T; int32 Room = INDEX_NONE; FVector OutN; int32 Row = 0; bool bHull = false; bool bBreached = false; bool bCut = false; bool bGlass = false; UTextRenderComponent* Marker = nullptr; };

	void Build();
	void AddWall(FVector A, FVector B, FVector OutN, int32 Room, bool bHull, int32 DoorFrom = -1, bool bWindshield = false, bool bAirlock = false);
	int32 AddPanel(UInstancedStaticMeshComponent* Pool, const FVector& Center, const FVector& Size, int32 Room, FVector OutN, int32 Row, bool bHull);
	UInstancedStaticMeshComponent* NewPool(UMaterialInterface* Mat, bool bCollide);
	UMaterialInstanceDynamic* PixelMat(const TCHAR* Tile, FLinearColor Tint, bool bGlass = false, float Opacity = 0.4f);
	void Simulate(float Dt);
	void UpdateView();
	void Drive(float Dt);
	void SetPanelHidden(FPanel& P, bool bHide);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Spawned;
	TArray<FRoom> Rooms;
	TArray<FPanel> Panels;
	TArray<int32> AirlockPanels;
	TArray<UInstancedStaticMeshComponent*> RoofPools;
	bool bAirlockOpen = false;
	bool bRoofHidden = false;
	TWeakObjectPtr<APawn> Driver;
	float InThrottle = 0.f, InSteer = 0.f, Speed = 0.f;
	float BreachTimer = 20.f;
	int32 RepairPanel = INDEX_NONE;
	float RepairProgress = 0.f;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
};

#pragma once

// 可移动的探索车（对应 Barotrauma 的潜艇）：
//   - 车厢是一张会动的小瓦片地图，人可以在里面走动；开车时车和车里的人一起移动。
//   - 部件（rover.json）：车体装甲板（墙和顶，密封后才能挡辐射）、发动机（能开）、空气净化器、储物柜、床铺。
//   - 车体被怪物撞出破口后，外面的辐射会漏进来，舱内"污染度"上升；按住 E 修补（消耗废金属）。
//   - 舱内辐射 = 车外辐射 × 污染度；没装车体装甲时等于车外。

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WLInteract.h"
#include "IsoSprite/IsoSpriteLayerComponent.h"
#include "WLRover.generated.h"

class UIsoTileMapComponent;
class UBoxComponent;

UCLASS()
class UE5GAME_API AWLRover : public AActor, public IWLInteractHost
{
	GENERATED_BODY()

public:
	AWLRover();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rover") TObjectPtr<UIsoTileMapComponent> Map;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rover") TObjectPtr<UBoxComponent> Deck;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover") float Speed = 650.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover") float Fuel = 25.f;          // 0..100
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rover") float FuelPerMeter = 0.06f;
	UPROPERTY(BlueprintReadOnly, Category = "Rover") float Contamination = 0.f;                 // 舱内污染度 0..1

	static constexpr int32 W = 5;
	static constexpr int32 D = 8;
	static constexpr float DeckZ = 15.f;

	TSet<FName> Installed;
	bool Has(FName Part) const { return Installed.Contains(Part); }
	bool Install(FName Part);
	void Rebuild();

	/** 世界坐标在车厢里吗。 */
	bool IsInside(const FVector& World) const;
	/** 车厢里的辐射。 */
	float InteriorRadiation() const;
	float OutsideRadiation() const;
	int32 NumBreaches() const { return Breaches.Num(); }
	/** 怪物从 From 方向撞车，按几率撞出破口。 */
	void DamageHull(const FVector& From, float Chance);
	/** 开车：Dir 是世界方向（已归一化），返回实际移动距离。 */
	float Drive(const FVector& Dir, float DeltaTime, AActor* Driver);
	FVector SeatLocation() const;
	FVector Center() const { return GetActorLocation() + FVector(W * 50.f, D * 50.f, 0.f); }

	virtual void GatherInteractions(const FVector& Feet, TArray<FWLInteraction>& Out) override;
	virtual void Interact(const FWLInteraction& I, AWLPlayer* Player) override;

private:
	struct FEdge { FVector Mid; FVector Inward; };
	struct FBreach { int32 Edge; FIsoSpriteHandle Sprite; };
	FVector L2W(float X, float Y, float Z = 0.f) const { return GetActorLocation() + FVector(X * 100.f, Y * 100.f, DeckZ + Z); }
	void SyncMap();

	TArray<FEdge> HullEdges;
	TArray<FBreach> Breaches;
	float DamageCooldown = 0.f;
};

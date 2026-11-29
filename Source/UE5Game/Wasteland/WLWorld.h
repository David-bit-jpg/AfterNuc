#pragma once

// 核爆后的世界（模板）：沿用小镇生成器的街区，往南扩出一片荒地，放上：
//   - 主角的地堡（第 7 号备用掩体）：防护服柜、工作台、研究终端、床、储物箱；密封，没有辐射。
//   - 车库：一台只有底盘的车，等着装部件。
//   - 东南的弹坑（强辐射区，有以太碎片和成群的空心人），加油站泄漏区，零散的废料桶。
//   - 房子里的家具都能搜刮（loot.json），地上散落着文档（lore.json）。
// 交互点都由这个 Actor 提供（IWLInteractHost）。

#include "CoreMinimal.h"
#include "OWSpriteTown.h"
#include "WLInteract.h"
#include "WLWorld.generated.h"

class AWLRover;
class AWLMutant;

UCLASS()
class UE5GAME_API AWLWorld : public AOWSpriteTown, public IWLInteractHost
{
	GENERATED_BODY()

public:
	AWLWorld();
	virtual void BeginPlay() override;
	static AWLWorld* Get(const UObject* Ctx);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wasteland") int32 MutantsInTown = 8;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wasteland") int32 MutantsInCrater = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wasteland") float AmbientRadiation = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "Wasteland") TWeakObjectPtr<AWLRover> Rover;
	FVector RespawnPoint = FVector::ZeroVector;
	int32 BunkerBuilding = INDEX_NONE;
	/** 地堡里（完全屏蔽）吗；房子里给 0.5 倍辐射。 */
	float ShelterFactor(const FVector& P) const;

	virtual void GatherInteractions(const FVector& Feet, TArray<FWLInteraction>& Out) override;
	virtual void Interact(const FWLInteraction& I, AWLPlayer* Player) override;

protected:
	virtual void Generate() override;
	virtual void PostBuild() override;

private:
	struct FSpot { FName Kind; FVector2D Cell; FName Data; int32 Object = INDEX_NONE; bool bUsed = false; };
	struct FRadSpot { FVector2D Cell; float RadiusM; float Peak; };
	void GenerateWasteland(FRandomStream& R);
	int32 PropIndex(FName Sprite, const FVector2D& Cell, bool bCollide);
	FVector CellW(const FVector2D& C, float Z = 0.f) const { return FVector(C.X * 100.f, C.Y * 100.f, Z); }

	TArray<FSpot> Spots;       // fixed interactables (bunker stations, notes, artifacts)
	TArray<FSpot> LootSpots;   // searchable furniture (from loot.json)
	TArray<FRadSpot> RadSpots;
	TArray<FVector2D> MutantCells;
	FVector2D RoverCell = FVector2D::ZeroVector;
	FBox2D BunkerRect;
	bool bLockerUsed = false;
};

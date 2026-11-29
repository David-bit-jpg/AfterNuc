#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWNoise.h"
#include "OWWorldMap.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTexture2D;
class UMaterialInstanceDynamic;

/** Terrain type of a region; drives ground paint and what grows there. */
UENUM(BlueprintType)
enum class EOWBiome : uint8
{
	Meadow,
	Forest,
	Swamp,
	Lake,
	Ruins,
	Quarry,
	Rift,
	Home,
	Village,
	Suburb,     // modern ruins: houses, streets, wrecked cars
	Industrial  // modern ruins: factories, containers, drums
};

/** What a place on the map is for. The minimap, map screen, NPC and event systems read these. */
UENUM(BlueprintType)
enum class EOWPlaceType : uint8
{
	Home,        // the player's base: build plots, hired workers live here
	Settlement,  // village / hamlet
	Npc,         // an NPC stands here (Role says who: innkeeper, smith, merchant...)
	Extraction,  // return-to-base point at the map edge
	BanditCamp,
	MonsterLair,
	Resource,    // timber, stone, ore, herbs
	EventSite,   // random events trigger here
	Landmark
};

USTRUCT(BlueprintType)
struct FOWRegion
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EOWBiome Biome = EOWBiome::Meadow;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Center = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Radius = 2000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Danger = 0; // 0 safe .. 3 deadly
};

USTRUCT(BlueprintType)
struct FOWRoad
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FVector2D> Points;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Width = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bPaved = false;   // cobbles near settlements, dirt elsewhere
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAsphalt = false; // modern road from the other world
};

USTRUCT(BlueprintType)
struct FOWPlace
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EOWPlaceType Type = EOWPlaceType::Landmark;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Location = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Radius = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Role; // NPC role / resource kind / event pool
};

/**
 * The open world: lays out regions, roads, a river and places, paints the ground and dresses everything
 * with the CC0 art kits. Everything is data (Regions / Roads / Places) so gameplay systems can query it.
 */
UCLASS()
class UE5GAME_API AOWWorldMap : public AActor
{
	GENERATED_BODY()

public:
	AOWWorldMap();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") int32 Seed = 1337;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") float HalfSize = 12000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") TArray<FOWRegion> Regions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") TArray<FOWRoad> Roads;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") TArray<FVector2D> River;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "World") TArray<FOWPlace> Places;

	/** Regenerate everything. Clear Regions first to get the default layout back. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "World") void Rebuild();
	UFUNCTION(CallInEditor, Category = "World") void ResetToDefaultLayout();

	UFUNCTION(BlueprintPure, Category = "World") EOWBiome GetBiomeAt(FVector Location) const;
	UFUNCTION(BlueprintPure, Category = "World") FText GetRegionNameAt(FVector Location) const;
	UFUNCTION(BlueprintPure, Category = "World") TArray<FOWPlace> GetPlacesOfType(EOWPlaceType Type) const;
	UFUNCTION(BlueprintPure, Category = "World") FBox2D GetBounds() const { return FBox2D(FVector2D(-HalfSize), FVector2D(HalfSize)); }

	UPROPERTY(VisibleAnywhere, Category = "World") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "World") TObjectPtr<UStaticMeshComponent> Ground;

private:
	void BuildDefaultLayout();
	void PaintGround();
	void BuildWater();
	void BuildRoadsideDetails();
	void BuildHome(const FOWRegion& R);
	void BuildVillage(const FOWRegion& R, bool bHamlet);
	void BuildRuins(const FOWRegion& R);
	void BuildQuarry(const FOWRegion& R);
	void BuildRift(const FOWRegion& R);
	void BuildSuburb(const FOWRegion& R);
	void BuildIndustrial(const FOWRegion& R);
	void BuildAsphaltDetails();
	void PropCluster(const FVector2D& C, float Radius, int32 Count, int32 Theme, FRandomStream& R); // 0 camp, 1 village, 2 modern, 3 industrial
	void BuildPlaceDressing(const FOWPlace& P);
	void BuildBorder();
	void ScatterNature();

	// Placement helpers.
	const FOWRegion* RegionAt(const FVector2D& P, float* OutWeight = nullptr) const;
	float RoadDistance(const FVector2D& P, bool* bOutPaved = nullptr) const;
	float RiverDistance(const FVector2D& P) const;
	bool InWater(const FVector2D& P, float Margin = 0.f) const;
	bool IsFree(const FVector2D& P, float Radius) const;
	void Block(const FVector2D& P, float Radius) { Blockers.Add(FVector(P.X, P.Y, Radius)); }

	// Instancing: one component per mesh (art keeps its materials), plus tinted primitives for houses.
	UStaticMesh* Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const;
	UInstancedStaticMeshComponent* Pool(UStaticMesh* Mesh, int32 Kind); // 0 art, 1 tinted primitive, 2 water
	void Put(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S);
	void PutArt(const TCHAR* Kit, const TCHAR* Name, const FVector& P, float Yaw, float Scale, float NatureLift = 0.f);
	void PutTinted(UStaticMesh* Mesh, const FVector& P, const FRotator& R, const FVector& S, const FLinearColor& C, float Emissive = 0.f);
	void PutCottage(const FVector& P, float Yaw, float Size, FRandomStream& R);
	void PutTent(const FVector& P, float Yaw, FRandomStream& R);
	void PutWaterDisc(const FVector2D& C, float Radius, float Yaw = 0.f, float Stretch = 1.f);
	void PutWaterStrip(const FVector2D& A, const FVector2D& B, float Width);
	void Glow(UStaticMesh* Mesh, const FLinearColor& Emissive);

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GroundMask;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> GroundMaskB; // R asphalt, G concrete, B rift corruption
	FOWNoiseFields Fields;
	TArray<FVector> Concrete;   // x, y, radius: paved lots painted into mask B
	TArray<FVector> Corruption; // x, y, radius
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GroundMID;
	TMap<TPair<UStaticMesh*, int32>, UInstancedStaticMeshComponent*> PoolByMesh;
	TArray<FVector> Blockers; // x, y, radius
	struct FDisc { FVector2D C; float R; };
	TArray<FDisc> Lakes;
};

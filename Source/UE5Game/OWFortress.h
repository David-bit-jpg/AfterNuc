#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWFortress.generated.h"

class UStaticMeshComponent;
class UStaticMesh;

/** What turns the fortress's wheels. Anything can be harnessed: fire, or captured monsters. */
UENUM(BlueprintType)
enum class EOWPowerSource : uint8
{
	Furnace,   // 火炉：burns wood
	Minion,    // 骷髅苦力：runs in a treadwheel
	Slime,     // 史莱姆：slow but cheap
	Bat,       // 吸血蝠：flaps a crank
	Brute,     // 骷髅重甲兵：strong walker
	Dragon,    // 幼龙：huge power, eats a lot
	Count UMETA(Hidden)
};

/** What can be built on the fortress deck. */
UENUM(BlueprintType)
enum class EOWModule : uint8
{
	Core,      // 核心堡：the keep, one per fortress, cannot be removed
	Engine,    // 动力舱：holds one power source (see EOWPowerSource); no power, no movement
	Tower,     // 防御塔
	Storage,   // 仓库
	Workshop,  // 工坊
	Barracks,  // 兵营：hired people live here
	Rampart,   // 城垛：cheap wall piece on the deck
	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FOWPlacedModule
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EOWModule Type = EOWModule::Rampart;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint Cell = FIntPoint::ZeroValue; // lower-left cell of the footprint
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EOWPowerSource Power = EOWPowerSource::Furnace; // power bays only
};

/**
 * Mobile fortress: a wheeled deck with a build grid. Modules snap to cells; engines give it speed.
 * Everything visual is rebuilt from Modules, so saving/loading a base is just that array.
 */
UCLASS()
class UE5GAME_API AOWFortress : public AActor
{
	GENERATED_BODY()

public:
	AOWFortress();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fortress") FIntPoint GridSize = FIntPoint(8, 6);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fortress") float CellSize = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fortress") float SpeedPerPower = 70.f;
	/** Captured creatures waiting to be put to work (the furnace needs no captive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fortress") TMap<EOWPowerSource, int32> Captives;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fortress") TArray<FOWPlacedModule> Modules;

	UFUNCTION(BlueprintCallable, Category = "Fortress") bool PlaceModule(EOWModule Type, FIntPoint Cell);
	UFUNCTION(BlueprintCallable, Category = "Fortress") bool RemoveModuleAt(FIntPoint Cell);
	UFUNCTION(BlueprintCallable, Category = "Fortress") void MoveTo(FVector Destination);
	UFUNCTION(BlueprintCallable, Category = "Fortress") void Stop() { bMoving = false; }
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Fortress") void RebuildVisuals();

	UFUNCTION(BlueprintPure, Category = "Fortress") int32 CountModules(EOWModule Type) const;
	UFUNCTION(BlueprintPure, Category = "Fortress") int32 GetTotalPower() const;
	UFUNCTION(BlueprintPure, Category = "Fortress") float GetSpeed() const { return SpeedPerPower * GetTotalPower(); }
	/** Swap the source in a power bay (index into Modules). Captives are taken from / returned to the pool. */
	UFUNCTION(BlueprintCallable, Category = "Fortress") bool SetPowerSource(int32 ModuleIndex, EOWPowerSource Source);
	UFUNCTION(BlueprintPure, Category = "Fortress") int32 GetCaptives(EOWPowerSource Source) const { return Captives.FindRef(Source); }
	UFUNCTION(BlueprintPure, Category = "Fortress") bool IsMoving() const { return bMoving; }
	/** World point -> deck cell. False if the point is off the deck. */
	UFUNCTION(BlueprintPure, Category = "Fortress") bool WorldToCell(FVector World, FIntPoint& OutCell) const;
	UFUNCTION(BlueprintPure, Category = "Fortress") FVector CellToWorld(FIntPoint Cell) const;
	UFUNCTION(BlueprintPure, Category = "Fortress") bool CanPlace(EOWModule Type, FIntPoint Cell) const;

	static FIntPoint Footprint(EOWModule Type);
	static FText ModuleName(EOWModule Type);
	static FText PowerName(EOWPowerSource Source);
	static FText PowerUpkeep(EOWPowerSource Source);
	static int32 PowerValue(EOWPowerSource Source);
	static bool NeedsCaptive(EOWPowerSource Source) { return Source != EOWPowerSource::Furnace; }

	UPROPERTY(VisibleAnywhere, Category = "Fortress") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Fortress") TObjectPtr<USceneComponent> Hull;   // bobs while driving
	UPROPERTY(VisibleAnywhere, Category = "Fortress") TObjectPtr<UStaticMeshComponent> DeckHit; // invisible click target

private:
	void BuildHull();
	void BuildModule(const FOWPlacedModule& M);
	int32 FindModuleAt(FIntPoint Cell) const;
	UStaticMeshComponent* Part(UStaticMesh* Mesh, USceneComponent* Parent, const FVector& Loc, const FRotator& Rot, const FVector& Scale, bool bTinted, const FLinearColor& C = FLinearColor::White, float Emissive = 0.f);
	FVector DeckLocal(FIntPoint Cell, FIntPoint Size) const; // centre of a footprint in hull space

	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Built;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Wheels;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Turrets;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Furnaces;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Treadwheels;
	UPROPERTY() TArray<TObjectPtr<class USkeletalMeshComponent>> Workers;
	void BuildPowerBay(USceneComponent* Hold, EOWPowerSource Source);
	FVector Destination = FVector::ZeroVector;
	bool bMoving = false;
	float Time = 0.f;
	float WheelAngle = 0.f;
	float DeckZ = 170.f;
};

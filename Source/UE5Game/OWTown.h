#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWTown.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTexture2D;
class UMaterialInstanceDynamic;

/** One building footprint (world-space rectangle); the cutaway system hides its roof when the player is inside. */
USTRUCT(BlueprintType)
struct FOWBuilding
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Min = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Max = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Kind = TEXT("House");
};

/**
 * A modern town at real-world scale (1 uu = 1 cm): a street grid with sidewalks and curbs, residential lots
 * with fenced yards and driveways, and houses built wall-by-wall with rooms, doors, windows and furniture.
 * Walls, floors and roofs use M_OW_Cutaway, which hides whatever stands between the camera and the player.
 */
UCLASS()
class UE5GAME_API AOWTown : public AActor
{
	GENERATED_BODY()

public:
	AOWTown();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") int32 Seed = 7;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") int32 BlocksX = 2;   // city blocks east-west
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") int32 BlocksY = 1;   // city blocks north-south
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") float BlockLength = 9600.f; // along the street
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") float BlockDepth = 6600.f;  // two rows of back-to-back lots
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") float RoadWidth = 900.f;    // two 3.5 m lanes + gutters
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") float SidewalkWidth = 220.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") float LotWidth = 1600.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Town") TArray<FOWBuilding> Buildings;

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Town") void Rebuild();
	/** Index of the building containing a world point, or -1. */
	UFUNCTION(BlueprintPure, Category = "Town") int32 FindBuildingAt(FVector World) const;
	UFUNCTION(BlueprintPure, Category = "Town") FBox2D GetTownBounds() const { return FBox2D(BoundsMin, BoundsMax); }

	UPROPERTY(VisibleAnywhere, Category = "Town") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Town") TObjectPtr<UStaticMeshComponent> Ground;

private:
	struct FRect { FVector2D Min, Max; FVector2D Size() const { return Max - Min; } FVector2D Center() const { return (Min + Max) * 0.5f; } };
	struct FOpening { double T; double Width; bool bDoor; };

	void BuildStreets();
	void BuildLot(const FRect& Lot, float StreetYaw, FRandomStream& R);   // StreetYaw: direction from lot to street
	void BuildHouse(const FTransform& Frame, float W, float D, FRandomStream& R);
	void BuildWall(const FTransform& Frame, const FVector2D& A, const FVector2D& B, const TArray<FOpening>& Openings, const FLinearColor& C, float Pattern, bool bExterior);
	void Furnish(const FTransform& Frame, const FRect& Room, FName Type, FRandomStream& R);
	void PaintGround();

	// Instancing.
	UInstancedStaticMeshComponent* Pool(UStaticMesh* Mesh, int32 Kind); // 0 art, 1 cutaway primitive (custom data rgb + pattern), 2 cutaway primitive, collides
	void Box(const FVector& Center, const FRotator& Rot, const FVector& SizeCm, const FLinearColor& C, float Pattern = 8.f, bool bCollide = false);
	void BoxIn(const FTransform& Frame, const FVector& LocalCenter, const FVector& SizeCm, const FLinearColor& C, float Pattern = 8.f, bool bCollide = false, float LocalYaw = 0.f);
	void Art(UStaticMesh* Mesh, const FVector& Loc, float Yaw, float Scale);
	/** Place an art mesh so its bounding-box centre (at ground) lands on Loc. */
	void ArtCentered(UStaticMesh* Mesh, const FVector& Loc, float Yaw, float Scale);
	/** A realistic parked car (Epic template vehicles), heading = yaw of the car's nose. */
	void PlaceCar(const FVector& Loc, float Heading, FRandomStream& R);
	void ArtPainted(UStaticMesh* Mesh, const FTransform& T, int32 Slot, const TCHAR* MaterialPath);
	/** A random realistic shrub / grass clump scaled to roughly Size cm across. */
	void Plant(const FVector& Loc, float Size, int32 Kind, FRandomStream& R); // 0 foundation shrub, 1 lawn grass, 2 weeds
	void ArtGroup(const TCHAR* Model, std::initializer_list<const TCHAR*> Parts, const FVector& Loc, float Yaw, float Scale = 1.f);
	UStaticMesh* Pick(const TCHAR* Kit, std::initializer_list<const TCHAR*> Names, FRandomStream& R) const;

	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pools;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> MaskA;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> MaskB;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GroundMID;
	TMap<TPair<UStaticMesh*, int32>, UInstancedStaticMeshComponent*> PoolByMesh;
	TArray<FRect> Asphalt, Concrete, Dirt;
	FVector2D BoundsMin = FVector2D::ZeroVector, BoundsMax = FVector2D::ZeroVector;
};

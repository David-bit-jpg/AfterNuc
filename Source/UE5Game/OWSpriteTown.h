#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWSpriteTown.generated.h"

class UIsoTileMapComponent;

/**
 * Example game content built on the isometric sprite library: generates a suburban street (houses with rooms and
 * furniture, yards, driveways, cars, street lamps) into a UIsoTileMapComponent.
 */
UCLASS()
class UE5GAME_API AOWSpriteTown : public AActor
{
	GENERATED_BODY()

public:
	AOWSpriteTown();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") int32 Seed = 11;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Town") FIntPoint Size = FIntPoint(96, 66);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Town") TObjectPtr<UIsoTileMapComponent> Map;

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Town") void Rebuild();
	void UpdateCutaway(const FVector& PlayerFeet);
	void UpdateView(const FVector& PlayerFeet, float FacingYaw, float DeltaTime);

protected:
	/** 生成地图数据（子类可以在 Super::Generate() 之后继续加东西）。 */
	virtual void Generate();
	virtual void PostBuild() {}
	void BuildHouse(int32 X0, int32 Y0, int32 W, int32 D, bool bFrontPlusY, FRandomStream& R);
	void BuildLot(int32 X0, int32 Y0, int32 X1, int32 Y1, bool bStreetPlusY, FRandomStream& R);
	void BuildStore(int32 X0, int32 Y0, int32 X1, int32 Y1, FRandomStream& R);
	void BuildGasStation(int32 X0, int32 Y0, int32 X1, int32 Y1, FRandomStream& R);
	void AddBox(int32 X0, int32 Y0, int32 W, int32 D, const FString& Ext, int32 House, TFunctionRef<const TCHAR*(int32)> FrontKind);
	void SetFloor(int32 X, int32 Y, FName Kind);
	void AddWall(int32 X, int32 Y, bool bAxisX, const FString& Ext, const TCHAR* Side, const TCHAR* Kind, int32 House);
	void AddProp(FName Sprite, const FVector2D& Cell, bool bCollide = false);

	TArray<TPair<int32, FName>> RoofQueue;
};

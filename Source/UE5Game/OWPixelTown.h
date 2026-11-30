#pragma once

// 3D version of the sprite town ("3D pixel look" prototype): the same generated town data, but every wall, floor,
// prop and roof is placed as the real 3D model it was baked from (/Game/Pixel3D/Meshes/SM_<sprite name>). The camera
// can then turn freely; the pixel look comes from a low-resolution render with hard upscaling and an edge pass.

#include "CoreMinimal.h"
#include "OWSpriteTown.h"
#include "OWPixelTown.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UIsoVisionComponent;

UCLASS()
class UE5GAME_API AOWPixelTown : public AOWSpriteTown
{
	GENERATED_BODY()

public:
	AOWPixelTown();
	/** 每帧：玩家脚下位置 + 相机朝向 → 揭屋顶、隐藏挡住玩家的墙。 */
	void UpdateView3D(const FVector& Feet, const FVector& CameraForward, float FacingYaw, float DeltaTime);
	/** 玩家周围这么多厘米内、挡在相机和玩家之间的本屋墙会隐藏（换成矮墙 + 半透明墙）。 */
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float WallHideRange = 1000.f;
	/** 玩家周围这么多米内的地面被哪栋房子的屋顶挡住，就隐藏那栋屋顶（和精灵版一样）。 */
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float RoofClearRadius = 4.f;
	/** 防闪烁：屋顶条件消失后再等这么多秒才显示回来；被挡的墙同理（WallHoldTime）。 */
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float RoofHoldTime = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float WallHoldTime = 0.35f;
	/** 玩家周围这么多厘米内的地面/身体被哪面墙挡住（朝相机方向），那面墙就整面透明。 */
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float RevealRadius = 120.f;
	/** 地面格子用变体贴图的比例（花、枯草、裂缝、油渍……），其余用基础贴图。 */
	UPROPERTY(EditAnywhere, Category = "Pixel3D") float FloorVariantChance = 0.3f;

protected:
	virtual void PostBuild() override;

private:
	UStaticMesh* MeshFor(const FString& Name);
	UInstancedStaticMeshComponent* PoolFor(UStaticMesh* Mesh, bool bShadow = true, UMaterialInterface* Override = nullptr, bool bGlass = false);
	UMaterialInterface* LoadMat(const FString& Name);
	void Clear3D();

	struct FWall3D
	{
		UInstancedStaticMeshComponent* Pool = nullptr; int32 Index = INDEX_NONE;
		UInstancedStaticMeshComponent* CutPool = nullptr; int32 CutIndex = INDEX_NONE;     // 42 cm stub (keeps door openings)
		UInstancedStaticMeshComponent* GlassPool = nullptr; int32 GlassIndex = INDEX_NONE; // see-through copy of the full wall
		FTransform T; FVector Mid; FBox Box; int32 Building = INDEX_NONE; bool bHidden = false;
		bool bAxisX = true; int32 RoomA = INDEX_NONE, RoomB = INDEX_NONE;   // spaces on the -side / +side (-1 = outside)
		int32 Run = INDEX_NONE;   // whole straight wall this piece belongs to
	};
	void BuildRooms3D();
	void BuildRuns3D();
	int32 NumRuns3D = 0;
	TArray<int32> CellRoom3D;
	struct FRoof3D { UStaticMeshComponent* Comp = nullptr; int32 Building = INDEX_NONE; bool bHidden = false; float Hold = 0.f; };
	TArray<float> RunHold;   // seconds a cut wall stays cut after its reason ends (no flicker at boundaries)
	TMap<FString, UStaticMesh*> MeshCache;
	TMap<TPair<UStaticMesh*, UObject*>, UInstancedStaticMeshComponent*> Pools;
	TMap<FString, UMaterialInterface*> MatCache;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Spawned;
	TArray<FWall3D> Walls3D;
	TArray<FRoof3D> Roofs3D;
	TArray<int32> CellBuilding3D;
	UPROPERTY(Transient) TObjectPtr<UIsoVisionComponent> Vision3D;
};

#pragma once

// Underground layers for the "dig down" prototype. Layer 0 is the surface town; layers 1..NumLayers are rock grids of
// 1 m blocks with the same footprint as the town, so surface (x, y) lines up with (x, y) on every layer. In the engine
// each layer sits LayerSpacing cm further along +X (not below), so the top-down camera never sees the layer above.
// Blocks can be drilled; darkness is per block: lit by the light reaching through open cells, remembered once seen.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWUnderground.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM()
enum class ERockType : uint8 { Open, Dirt, Rock, DeepRock, Ore, RadRock, Crystal, Concrete, Num };

UCLASS()
class UE5GAME_API AOWUnderground : public AActor
{
	GENERATED_BODY()

public:
	AOWUnderground();
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, Category = "Underground") int32 NumLayers = 2;
	UPROPERTY(EditAnywhere, Category = "Underground") FIntPoint Size = FIntPoint(96, 66);
	UPROPERTY(EditAnywhere, Category = "Underground") float LayerSpacing = 20000.f;
	UPROPERTY(EditAnywhere, Category = "Underground") int32 Seed = 7;
	/** 光能透过空洞照多远（格）。 */
	UPROPERTY(EditAnywhere, Category = "Underground") int32 LightRadius = 7;

	/** 世界坐标在哪一层（0 = 地面）。 */
	int32 LayerAt(const FVector& World) const;
	FVector LayerOrigin(int32 Layer) const { return FVector(Layer * LayerSpacing, 0.f, 0.f); }
	/** 把位置从 From 层换算到 To 层（同一个 x, y）。 */
	FVector ToLayer(const FVector& World, int32 From, int32 To) const { return World - LayerOrigin(From) + LayerOrigin(To); }
	/** 钻一块区域（世界坐标的矩形，中心 + 半边长 + 朝向）：每格扣 Damage 耐久，挖穿的格子把资源加进 Gains。返回区域里是否还有石头。 */
	bool Dig(int32 Layer, const FVector& Center, const FVector2D& HalfSize, float Yaw, float Damage, TMap<FString, int32>& Gains);
	/** 清出一个圆形空地（竖井口、下车点）。 */
	void OpenDisc(int32 Layer, const FVector& Center, float RadiusCm);
	/** 在两层之间留下竖井口标记。 */
	void MarkShaft(int32 Layer, const FVector& At);
	/** 每帧：光源在 Light 位置（同一层），更新明暗。 */
	void UpdateLight(int32 Layer, const FVector& Light);
	FString LayerName(int32 Layer) const;
	FString RockName(int32 Layer, const FVector& World) const;

private:
	struct FCell { ERockType Type = ERockType::Open; float HP = 0.f; int32 Inst = INDEX_NONE; uint8 Seen = 0; };
	struct FLayer
	{
		TArray<FCell> Cells;
		TArray<UInstancedStaticMeshComponent*> Pools;   // per rock type
		UInstancedStaticMeshComponent* Floor = nullptr;
		UInstancedStaticMeshComponent* FloorConcrete = nullptr;
		TArray<int32> FloorInst;     // per cell
		TArray<bool> FloorIsConcrete;
		TArray<float> Bright;        // last brightness written per cell
		TArray<TPair<int32, UActorComponent*>> Props;   // shown once their cell has been seen
		FIntPoint LastLightCell = FIntPoint(-999, -999);
		bool bDirty = true;
	};

	void Generate(int32 Layer);
	UInstancedStaticMeshComponent* NewPool(const TCHAR* Mat);
	int32 Idx(int32 X, int32 Y) const { return (X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y) ? Y * Size.X + X : INDEX_NONE; }
	bool CellOf(int32 Layer, const FVector& W, int32& X, int32& Y) const;
	void SetCellBright(FLayer& L, int32 C, float B);
	void Remove(FLayer& L, int32 C);
	void AddProp(int32 Layer, const TCHAR* Mesh, float X, float Y, float Yaw = 0.f);
	void AddLabel(int32 Layer, const FString& Text, float X, float Y);
	static float Hardness(ERockType T);
	static const TCHAR* Yield(ERockType T);

	TArray<FLayer> Layers;   // index 0 unused (surface)
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Spawned;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
};

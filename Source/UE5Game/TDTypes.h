#pragma once

#include "CoreMinimal.h"
#include "TDTypes.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;
class USkeletalMesh;
class UAnimSequence;
class UMeshComponent;

UENUM(BlueprintType)
enum class ETDTowerType : uint8
{
	Archer,
	Cannon,
	Mage
};

UENUM(BlueprintType)
enum class ETDEnemyKind : uint8
{
	Goblin,
	Wolf,
	Orc,
	Ogre,
	Slime,    // slow, cheap swarm
	Bat,      // flying, fast, fragile
	Revenant, // fast, lightly armoured runner
	Dragon    // flying boss
};

UENUM(BlueprintType)
enum class ETDPhase : uint8
{
	Building,
	Wave,
	Victory,
	Defeat
};

/** Banner traits: build enough towers sharing a banner to activate its bonus. */
UENUM(BlueprintType)
enum class ETDTrait : uint8
{
	Ranger,     // 游侠
	Artillery,  // 炮兵
	Arcane,     // 秘法
	Crown,      // 王庭
	Forge,      // 铁匠
	Count UMETA(Hidden)
};

/** Royal decrees: pick one of three every few waves. */
UENUM(BlueprintType)
enum class ETDDecree : uint8
{
	SharpArrows,
	RapidFire,
	Gunpowder,
	ArcaneResonance,
	Treasury,
	Fortify,
	Plunder,
	EagleEye,
	CrownCrest,
	Interest,
	MasonGuild,
	FrostEnchant,
	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FTDTowerLevelStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Cost = 70;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Range = 650.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Cooldown = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SplashRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bMagic = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ArmorPierce = 0.f;  // 0..1 of armour ignored
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Slow = 0.f;         // 0..1 speed reduction on hit
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SlowDuration = 0.f;
};

USTRUCT(BlueprintType)
struct FTDSpawnGroup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETDEnemyKind Kind = ETDEnemyKind::Goblin;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Count = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Interval = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float StartDelay = 0.f;
};

USTRUCT(BlueprintType)
struct FTDWave
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FTDSpawnGroup> Groups;
};

namespace TD
{
	static constexpr int32 MaxTowerLevel = 3;

	struct FEnemyDef
	{
		float Health = 60.f;
		float Speed = 160.f;
		float Armor = 0.f;      // fraction of physical damage blocked
		int32 Gold = 6;
		int32 LivesCost = 1;
		float Scale = 1.f;
		bool bFlying = false;   // cannons cannot hit flyers
		float Hover = 0.f;      // flying height above the road
	};

	FTDTowerLevelStats GetTowerStats(ETDTowerType Type, int32 Level); // Level: 1..3
	FEnemyDef GetEnemyDef(ETDEnemyKind Kind);
	FText TowerName(ETDTowerType Type);
	FText EnemyName(ETDEnemyKind Kind);
	FText TowerBlurb(ETDTowerType Type);

	TArray<ETDTrait> TowerTraits(ETDTowerType Type);
	FText TraitName(ETDTrait Trait);
	TArray<int32> TraitThresholds(ETDTrait Trait);
	FText TraitEffect(ETDTrait Trait); // short description of all tiers
	FLinearColor TraitColor(ETDTrait Trait);

	FText DecreeName(ETDDecree Decree);
	FText DecreeDesc(ETDDecree Decree);

	FLinearColor Hex(uint32 RGB); // sRGB hex -> linear

	UStaticMesh* Cube();
	UStaticMesh* Cylinder();
	UStaticMesh* Cone();
	UStaticMesh* Sphere();
	UStaticMesh* Plane();

	UMaterialInterface* SolidMaterial();     // params: Color, Emissive
	UMaterialInterface* InstancedMaterial(); // per-instance custom data: R,G,B,Emissive
	UMaterialInterface* GroundMaterial();
	UMaterialInterface* RoadMaterial(); // textured cobblestones; nullptr if not built
	USkeletalMesh* ArtSkeletalAt(const FString& RelPath); // relative to /Game/TD/Art, e.g. "Monsters/Bat/Bat"
	UAnimSequence* ArtAnimAt(const FString& RelPath);

	// Runtime part: a static mesh component with its own colour.
	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
		const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Color, float Emissive = 0.f);
	void SetPartColor(UStaticMeshComponent* Part, const FLinearColor& Color, float Emissive = 0.f);

	// Imported CC0 art under /Game/TD/Art/<Kit>/<Name>. Returns nullptr when the asset is missing,
	// so every caller can fall back to the procedural primitives above.
	UStaticMesh* Art(const TCHAR* Kit, const TCHAR* Name);
	USkeletalMesh* ArtSkeletal(const TCHAR* Name);   // /Game/TD/Art/Skeletons/<Name>
	UAnimSequence* ArtAnim(const TCHAR* Name);       // /Game/TD/Art/Skeletons/Anims/<Name>

	// Runtime mesh part that keeps the mesh's own materials.
	UStaticMeshComponent* AddMesh(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
		const FVector& Loc, const FRotator& Rot, const FVector& Scale);
	// Sets EmissiveColor (and optionally Tint) on every slot of an art mesh, via per-component dynamic instances.
	void SetArtGlow(UMeshComponent* Mesh, const FLinearColor& Emissive, const FLinearColor& Tint = FLinearColor::White);

	// Editor-persistent instanced part with per-instance colour.
	void SetupISM(UInstancedStaticMeshComponent* ISM, UStaticMesh* Mesh, bool bCollision);
	int32 AddInst(UInstancedStaticMeshComponent* ISM, const FTransform& T, const FLinearColor& Color, float Emissive = 0.f);
}

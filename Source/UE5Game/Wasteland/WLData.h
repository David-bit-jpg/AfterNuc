#pragma once

// 游戏数据（全部来自 Content/Data/Wasteland/*.json，改数据不用改代码）：
//   items.json    物品          recipes.json  配方（工作台 / 车）
//   loot.json     搜刮表（按家具精灵名匹配）   factions.json 势力
//   lore.json     文档 / 背景故事              tech.json     科技 / 魔法解锁树
//   rover.json    车辆部件

#include "CoreMinimal.h"
#include "WLData.generated.h"

USTRUCT(BlueprintType)
struct FWLItemDef
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Desc;
	/** food / water / medical / material / suit / part / artifact / ammo */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Category;
	/** 使用效果：hunger:40 / thirst:45 / health:40 / dose:-150 / filter:100 / equip_suit / aether:30（可用逗号连多个） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Use;
};

USTRUCT(BlueprintType)
struct FWLCount
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Count = 1;
};

USTRUCT(BlueprintType)
struct FWLRecipe
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Name;
	/** workbench / terminal */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Station = TEXT("workbench");
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FWLCount> Inputs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FWLCount> Outputs;
	/** 需要先解锁的科技（空 = 不需要）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName RequiresTech;
};

USTRUCT(BlueprintType)
struct FWLLootEntry
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Min = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Max = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float Chance = 1.f;
};

USTRUCT(BlueprintType)
struct FWLLootTable
{
	GENERATED_BODY()
	/** 家具精灵名以它开头就用这张表，比如 "prop_fridge"、"car_"。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Match;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Verb = TEXT("搜刮");
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FWLLootEntry> Entries;
};

USTRUCT(BlueprintType)
struct FWLFaction
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Name;
	/** government / party / gang / church / hostile / traders */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Ideology;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Description;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 StartReputation = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Allies;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Enemies;
};

USTRUCT(BlueprintType)
struct FWLLore
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Faction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Text;
	/** 读到时对势力声望的影响。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Reputation = 0;
};

USTRUCT(BlueprintType)
struct FWLTechNode
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Name;
	/** magic / tech */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Branch;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Desc;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FWLCount> Cost;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Requires;
	/** 代码里检查的效果名：ward / radsense / fusion_welder / rune_plating / suit_mk2 / scrubber_mk2 / unlock_recipe */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Effect;
};

USTRUCT(BlueprintType)
struct FWLRoverPart
{
	GENERATED_BODY()
	/** hull / engine / scrubber / storage / bed（代码按这个名字决定车上出现什么） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Name;
	/** 安装要消耗的物品（在工作台做出来）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Item;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Desc;
};

// File wrappers ({"Entries": [...]}).
USTRUCT() struct FWLItemFile { GENERATED_BODY() UPROPERTY() TArray<FWLItemDef> Entries; };
USTRUCT() struct FWLRecipeFile { GENERATED_BODY() UPROPERTY() TArray<FWLRecipe> Entries; };
USTRUCT() struct FWLLootFile { GENERATED_BODY() UPROPERTY() TArray<FWLLootTable> Entries; };
USTRUCT() struct FWLFactionFile { GENERATED_BODY() UPROPERTY() TArray<FWLFaction> Entries; };
USTRUCT() struct FWLLoreFile { GENERATED_BODY() UPROPERTY() TArray<FWLLore> Entries; };
USTRUCT() struct FWLTechFile { GENERATED_BODY() UPROPERTY() TArray<FWLTechNode> Entries; };
USTRUCT() struct FWLRoverFile { GENERATED_BODY() UPROPERTY() TArray<FWLRoverPart> Entries; };

/** 全局数据表（第一次访问时从 JSON 读入）。 */
class UE5GAME_API FWLDatabase
{
public:
	static const FWLDatabase& Get();
	static void Reload();

	TArray<FWLItemDef> Items;
	TArray<FWLRecipe> Recipes;
	TArray<FWLLootTable> Loot;
	TArray<FWLFaction> Factions;
	TArray<FWLLore> Lore;
	TArray<FWLTechNode> Tech;
	TArray<FWLRoverPart> RoverParts;

	const FWLItemDef* FindItem(FName Id) const;
	const FWLTechNode* FindTech(FName Id) const;
	const FWLFaction* FindFaction(FName Id) const;
	const FWLLore* FindLore(FName Id) const;
	const FWLLootTable* FindLootFor(const FString& SpriteName) const;
	FString ItemName(FName Id) const;

private:
	void Load();
};

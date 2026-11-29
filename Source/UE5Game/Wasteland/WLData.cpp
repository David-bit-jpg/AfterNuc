#include "WLData.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	TUniquePtr<FWLDatabase> GDb;

	template <typename TFile, typename TEntry>
	void LoadFile(const TCHAR* Name, TArray<TEntry>& Out)
	{
		FString Text;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Wasteland") / Name;
		if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogTemp, Warning, TEXT("Wasteland data missing: %s"), *Path); return; }
		TFile F;
		if (!FJsonObjectConverter::JsonObjectStringToUStruct(Text, &F, 0, 0)) { UE_LOG(LogTemp, Error, TEXT("Wasteland data parse error: %s"), *Path); return; }
		Out = MoveTemp(F.Entries);
	}
}

const FWLDatabase& FWLDatabase::Get()
{
	if (!GDb) { GDb = MakeUnique<FWLDatabase>(); GDb->Load(); }
	return *GDb;
}

void FWLDatabase::Reload() { GDb.Reset(); Get(); }

void FWLDatabase::Load()
{
	LoadFile<FWLItemFile>(TEXT("items.json"), Items);
	LoadFile<FWLRecipeFile>(TEXT("recipes.json"), Recipes);
	LoadFile<FWLLootFile>(TEXT("loot.json"), Loot);
	LoadFile<FWLFactionFile>(TEXT("factions.json"), Factions);
	LoadFile<FWLLoreFile>(TEXT("lore.json"), Lore);
	LoadFile<FWLTechFile>(TEXT("tech.json"), Tech);
	LoadFile<FWLRoverFile>(TEXT("rover.json"), RoverParts);
	UE_LOG(LogTemp, Log, TEXT("Wasteland data: %d items, %d recipes, %d loot tables, %d factions, %d lore, %d tech, %d rover parts"),
		Items.Num(), Recipes.Num(), Loot.Num(), Factions.Num(), Lore.Num(), Tech.Num(), RoverParts.Num());
}

const FWLItemDef* FWLDatabase::FindItem(FName Id) const { return Items.FindByPredicate([&](const FWLItemDef& E) { return E.Id == Id; }); }
const FWLTechNode* FWLDatabase::FindTech(FName Id) const { return Tech.FindByPredicate([&](const FWLTechNode& E) { return E.Id == Id; }); }
const FWLFaction* FWLDatabase::FindFaction(FName Id) const { return Factions.FindByPredicate([&](const FWLFaction& E) { return E.Id == Id; }); }
const FWLLore* FWLDatabase::FindLore(FName Id) const { return Lore.FindByPredicate([&](const FWLLore& E) { return E.Id == Id; }); }

const FWLLootTable* FWLDatabase::FindLootFor(const FString& SpriteName) const
{
	const FWLLootTable* Best = nullptr;
	for (const FWLLootTable& T : Loot)
		if (SpriteName.StartsWith(T.Match) && (!Best || T.Match.Len() > Best->Match.Len())) Best = &T;
	return Best;
}

FString FWLDatabase::ItemName(FName Id) const
{
	const FWLItemDef* D = FindItem(Id);
	return D ? D->Name : Id.ToString();
}

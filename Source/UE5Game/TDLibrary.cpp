#include "TDTypes.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Components/MeshComponent.h"

#define LOCTEXT_NAMESPACE "TD"

namespace TD
{
	FTDTowerLevelStats GetTowerStats(ETDTowerType Type, int32 Level)
	{
		Level = FMath::Clamp(Level, 1, MaxTowerLevel);
		FTDTowerLevelStats S;
		switch (Type)
		{
		case ETDTowerType::Archer:
		{
			static const int32 Cost[] = { 70, 90, 140 };
			static const float Range[] = { 650, 720, 800 };
			static const float Dmg[] = { 9, 15, 24 };
			static const float Cd[] = { 0.6f, 0.55f, 0.45f };
			S.Cost = Cost[Level - 1]; S.Range = Range[Level - 1]; S.Damage = Dmg[Level - 1]; S.Cooldown = Cd[Level - 1];
			break;
		}
		case ETDTowerType::Cannon:
		{
			static const int32 Cost[] = { 110, 150, 220 };
			static const float Range[] = { 600, 650, 700 };
			static const float Dmg[] = { 26, 45, 75 };
			static const float Cd[] = { 2.0f, 1.9f, 1.7f };
			static const float Splash[] = { 200, 230, 260 };
			S.Cost = Cost[Level - 1]; S.Range = Range[Level - 1]; S.Damage = Dmg[Level - 1]; S.Cooldown = Cd[Level - 1];
			S.SplashRadius = Splash[Level - 1];
			break;
		}
		case ETDTowerType::Mage:
		{
			static const int32 Cost[] = { 100, 140, 210 };
			static const float Range[] = { 600, 660, 720 };
			static const float Dmg[] = { 22, 38, 62 };
			static const float Cd[] = { 1.3f, 1.2f, 1.0f };
			S.Cost = Cost[Level - 1]; S.Range = Range[Level - 1]; S.Damage = Dmg[Level - 1]; S.Cooldown = Cd[Level - 1];
			S.bMagic = true;
			break;
		}
		}
		return S;
	}

	FEnemyDef GetEnemyDef(ETDEnemyKind Kind)
	{
		FEnemyDef D;
		switch (Kind)
		{
		case ETDEnemyKind::Goblin: D.Health = 60;   D.Speed = 170; D.Armor = 0.0f; D.Gold = 6;  D.LivesCost = 1; D.Scale = 1.05f; break;
		case ETDEnemyKind::Wolf:   D.Health = 45;   D.Speed = 290; D.Armor = 0.0f; D.Gold = 7;  D.LivesCost = 1; D.Scale = 1.15f; break;
		case ETDEnemyKind::Orc:    D.Health = 190;  D.Speed = 115; D.Armor = 0.5f; D.Gold = 14; D.LivesCost = 1; D.Scale = 1.4f; break;
		case ETDEnemyKind::Ogre:   D.Health = 1100; D.Speed = 80;  D.Armor = 0.3f; D.Gold = 80; D.LivesCost = 5; D.Scale = 2.3f;  break;
		case ETDEnemyKind::Slime:  D.Health = 95;   D.Speed = 115; D.Armor = 0.0f; D.Gold = 5;  D.LivesCost = 1; D.Scale = 1.0f;  break;
		case ETDEnemyKind::Bat:    D.Health = 38;   D.Speed = 320; D.Armor = 0.0f; D.Gold = 6;  D.LivesCost = 1; D.Scale = 0.9f; D.bFlying = true; D.Hover = 170.f; break;
		case ETDEnemyKind::Revenant: D.Health = 150; D.Speed = 210; D.Armor = 0.25f; D.Gold = 11; D.LivesCost = 1; D.Scale = 1.2f; break;
		case ETDEnemyKind::Dragon: D.Health = 1700; D.Speed = 90;  D.Armor = 0.2f; D.Gold = 120; D.LivesCost = 6; D.Scale = 2.0f; D.bFlying = true; D.Hover = 230.f; break;
		}
		return D;
	}

	FText TowerName(ETDTowerType Type)
	{
		switch (Type)
		{
		case ETDTowerType::Archer: return LOCTEXT("Archer", "弓箭塔");
		case ETDTowerType::Cannon: return LOCTEXT("Cannon", "火炮塔");
		case ETDTowerType::Mage:   return LOCTEXT("Mage", "法师塔");
		}
		return FText::GetEmpty();
	}

	FText EnemyName(ETDEnemyKind Kind)
	{
		switch (Kind)
		{
		case ETDEnemyKind::Goblin: return LOCTEXT("Goblin", "骷髅小兵");
		case ETDEnemyKind::Wolf:   return LOCTEXT("Wolf", "骷髅斥候");
		case ETDEnemyKind::Orc:    return LOCTEXT("Orc", "骷髅重甲兵");
		case ETDEnemyKind::Ogre:   return LOCTEXT("Ogre", "骷髅巫王");
		case ETDEnemyKind::Slime:  return LOCTEXT("Slime", "史莱姆");
		case ETDEnemyKind::Bat:    return LOCTEXT("Bat", "吸血蝠");
		case ETDEnemyKind::Revenant: return LOCTEXT("Revenant", "亡骨");
		case ETDEnemyKind::Dragon: return LOCTEXT("Dragon", "幼龙");
		}
		return FText::GetEmpty();
	}

	FText TowerBlurb(ETDTowerType Type)
	{
		switch (Type)
		{
		case ETDTowerType::Archer: return LOCTEXT("ArcherBlurb", "射速快，单体物理伤害");
		case ETDTowerType::Cannon: return LOCTEXT("CannonBlurb", "射速慢，范围物理伤害，打不到飞行单位");
		case ETDTowerType::Mage:   return LOCTEXT("MageBlurb", "魔法伤害，无视护甲");
		}
		return FText::GetEmpty();
	}

	// ---- Banner traits -------------------------------------------------------------------------

	TArray<ETDTrait> TowerTraits(ETDTowerType Type)
	{
		switch (Type)
		{
		case ETDTowerType::Archer: return { ETDTrait::Ranger, ETDTrait::Crown };
		case ETDTowerType::Cannon: return { ETDTrait::Artillery, ETDTrait::Forge };
		case ETDTowerType::Mage:   return { ETDTrait::Arcane, ETDTrait::Crown };
		}
		return {};
	}

	FText TraitName(ETDTrait Trait)
	{
		switch (Trait)
		{
		case ETDTrait::Ranger:    return LOCTEXT("TRanger", "游侠");
		case ETDTrait::Artillery: return LOCTEXT("TArtillery", "炮兵");
		case ETDTrait::Arcane:    return LOCTEXT("TArcane", "秘法");
		case ETDTrait::Crown:     return LOCTEXT("TCrown", "王庭");
		case ETDTrait::Forge:     return LOCTEXT("TForge", "铁匠");
		default: break;
		}
		return FText::GetEmpty();
	}

	TArray<int32> TraitThresholds(ETDTrait Trait)
	{
		switch (Trait)
		{
		case ETDTrait::Crown: return { 3, 6 };
		default: return { 2, 4 };
		}
	}

	FText TraitEffect(ETDTrait Trait)
	{
		switch (Trait)
		{
		case ETDTrait::Ranger:    return LOCTEXT("ERanger", "弓箭塔攻速 +20% / +50%");
		case ETDTrait::Artillery: return LOCTEXT("EArtillery", "火炮塔伤害 +10% / +25%，爆炸范围 +20% / +40%");
		case ETDTrait::Arcane:    return LOCTEXT("EArcane", "法师塔伤害 +25% / +60%");
		case ETDTrait::Crown:     return LOCTEXT("ECrown", "所有塔射程 +8% / +15%，击杀金币 +1 / +2");
		case ETDTrait::Forge:     return LOCTEXT("EForge", "物理伤害无视 50% / 100% 护甲");
		default: break;
		}
		return FText::GetEmpty();
	}

	FLinearColor TraitColor(ETDTrait Trait)
	{
		switch (Trait)
		{
		case ETDTrait::Ranger:    return Hex(0x6FBF4A);
		case ETDTrait::Artillery: return Hex(0xE07A2E);
		case ETDTrait::Arcane:    return Hex(0xA86BFF);
		case ETDTrait::Crown:     return Hex(0xF2C94C);
		case ETDTrait::Forge:     return Hex(0x9AA3AD);
		default: break;
		}
		return FLinearColor::White;
	}

	// ---- Royal decrees -------------------------------------------------------------------------

	FText DecreeName(ETDDecree D)
	{
		switch (D)
		{
		case ETDDecree::SharpArrows:     return LOCTEXT("DSharp", "精钢箭镞");
		case ETDDecree::RapidFire:       return LOCTEXT("DRapid", "急行军令");
		case ETDDecree::Gunpowder:       return LOCTEXT("DPowder", "黑火药秘方");
		case ETDDecree::ArcaneResonance: return LOCTEXT("DArcane", "星辉共鸣");
		case ETDDecree::Treasury:        return LOCTEXT("DTreasury", "国库拨款");
		case ETDDecree::Fortify:         return LOCTEXT("DFortify", "加固城墙");
		case ETDDecree::Plunder:         return LOCTEXT("DPlunder", "战利品分成");
		case ETDDecree::EagleEye:        return LOCTEXT("DEagle", "鹰眼哨兵");
		case ETDDecree::CrownCrest:      return LOCTEXT("DCrest", "王庭纹章");
		case ETDDecree::Interest:        return LOCTEXT("DInterest", "商会借贷");
		case ETDDecree::MasonGuild:      return LOCTEXT("DMason", "石匠公会");
		case ETDDecree::FrostEnchant:    return LOCTEXT("DFrost", "寒霜附魔");
		default: break;
		}
		return FText::GetEmpty();
	}

	FText DecreeDesc(ETDDecree D)
	{
		switch (D)
		{
		case ETDDecree::SharpArrows:     return LOCTEXT("DDSharp", "弓箭塔伤害 +30%");
		case ETDDecree::RapidFire:       return LOCTEXT("DDRapid", "所有塔攻速 +15%");
		case ETDDecree::Gunpowder:       return LOCTEXT("DDPowder", "火炮塔爆炸范围 +30%");
		case ETDDecree::ArcaneResonance: return LOCTEXT("DDArcane", "法师塔伤害 +30%");
		case ETDDecree::Treasury:        return LOCTEXT("DDTreasury", "立即获得 200 金币");
		case ETDDecree::Fortify:         return LOCTEXT("DDFortify", "生命 +6");
		case ETDDecree::Plunder:         return LOCTEXT("DDPlunder", "击杀金币 +40%");
		case ETDDecree::EagleEye:        return LOCTEXT("DDEagle", "所有塔射程 +12%");
		case ETDDecree::CrownCrest:      return LOCTEXT("DDCrest", "「王庭」羁绊计数 +2");
		case ETDDecree::Interest:        return LOCTEXT("DDInterest", "每波结束获得当前金币 10% 利息（最多 40）");
		case ETDDecree::MasonGuild:      return LOCTEXT("DDMason", "建造与升级费用 -15%");
		case ETDDecree::FrostEnchant:    return LOCTEXT("DDFrost", "法师塔命中减速 35%，持续 1.5 秒");
		default: break;
		}
		return FText::GetEmpty();
	}

	FLinearColor Hex(uint32 RGB)
	{
		return FLinearColor::FromSRGBColor(FColor((RGB >> 16) & 0xFF, (RGB >> 8) & 0xFF, RGB & 0xFF));
	}

	template <typename T>
	static T* LoadCached(TStrongObjectPtr<T>& Cache, const TCHAR* Path)
	{
		if (!Cache.IsValid())
		{
			if (T* Obj = LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Cache.Reset(Obj);
			}
		}
		return Cache.Get();
	}

	UStaticMesh* Cube()     { static TStrongObjectPtr<UStaticMesh> C; return LoadCached(C, TEXT("/Engine/BasicShapes/Cube.Cube")); }
	UStaticMesh* Cylinder() { static TStrongObjectPtr<UStaticMesh> C; return LoadCached(C, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")); }
	UStaticMesh* Cone()     { static TStrongObjectPtr<UStaticMesh> C; return LoadCached(C, TEXT("/Engine/BasicShapes/Cone.Cone")); }
	UStaticMesh* Sphere()   { static TStrongObjectPtr<UStaticMesh> C; return LoadCached(C, TEXT("/Engine/BasicShapes/Sphere.Sphere")); }
	UStaticMesh* Plane()    { static TStrongObjectPtr<UStaticMesh> C; return LoadCached(C, TEXT("/Engine/BasicShapes/Plane.Plane")); }

	static UMaterialInterface* Fallback()
	{
		static TStrongObjectPtr<UMaterialInterface> C;
		return LoadCached(C, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	UMaterialInterface* SolidMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> C;
		UMaterialInterface* M = LoadCached(C, TEXT("/Game/TD/Materials/M_TD_Solid.M_TD_Solid"));
		return M ? M : Fallback();
	}

	UMaterialInterface* InstancedMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> C;
		UMaterialInterface* M = LoadCached(C, TEXT("/Game/TD/Materials/M_TD_Instanced.M_TD_Instanced"));
		return M ? M : Fallback();
	}

	UMaterialInterface* GroundMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> C;
		UMaterialInterface* M = LoadCached(C, TEXT("/Game/TD/Materials/M_TD_Ground.M_TD_Ground"));
		return M ? M : Fallback();
	}

	UMaterialInterface* RoadMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> C;
		return LoadCached(C, TEXT("/Game/TD/Materials/M_TD_Road.M_TD_Road"));
	}

	void SetPartColor(UStaticMeshComponent* Part, const FLinearColor& Color, float Emissive)
	{
		if (!Part) return;
		UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
		if (!MID)
		{
			MID = UMaterialInstanceDynamic::Create(SolidMaterial(), Part);
			Part->SetMaterial(0, MID);
		}
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		MID->SetScalarParameterValue(TEXT("Emissive"), Emissive);
	}

	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
		const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Color, float Emissive)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetupAttachment(Parent);
		C->SetRelativeLocationAndRotation(Loc, Rot);
		C->SetRelativeScale3D(Scale);
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		SetPartColor(C, Color, Emissive);
		return C;
	}

	template <typename T>
	static T* LoadArt(const FString& Path)
	{
		// Cache hits and misses so a missing pack costs one lookup, not one per frame.
		static TMap<FString, TStrongObjectPtr<UObject>> Found;
		static TSet<FString> Missing;
		if (const TStrongObjectPtr<UObject>* Hit = Found.Find(Path)) return Cast<T>(Hit->Get());
		if (Missing.Contains(Path)) return nullptr;
		T* Obj = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Obj) Found.Add(Path, TStrongObjectPtr<UObject>(Obj)); else Missing.Add(Path);
		return Obj;
	}

	UStaticMesh* Art(const TCHAR* Kit, const TCHAR* Name)
	{
		return LoadArt<UStaticMesh>(FString::Printf(TEXT("/Game/TD/Art/%s/%s.%s"), Kit, Name, Name));
	}

	USkeletalMesh* ArtSkeletal(const TCHAR* Name)
	{
		return LoadArt<USkeletalMesh>(FString::Printf(TEXT("/Game/TD/Art/Skeletons/%s.%s"), Name, Name));
	}

	UAnimSequence* ArtAnim(const TCHAR* Name)
	{
		return LoadArt<UAnimSequence>(FString::Printf(TEXT("/Game/TD/Art/Skeletons/Anims/%s.%s"), Name, Name));
	}

	static FString ArtPath(const FString& Rel)
	{
		return FString::Printf(TEXT("/Game/TD/Art/%s.%s"), *Rel, *FPaths::GetCleanFilename(Rel));
	}

	USkeletalMesh* ArtSkeletalAt(const FString& RelPath) { return LoadArt<USkeletalMesh>(ArtPath(RelPath)); }
	UAnimSequence* ArtAnimAt(const FString& RelPath) { return LoadArt<UAnimSequence>(ArtPath(RelPath)); }

	UStaticMeshComponent* AddMesh(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
		const FVector& Loc, const FRotator& Rot, const FVector& Scale)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetupAttachment(Parent);
		C->SetRelativeLocationAndRotation(Loc, Rot);
		C->SetRelativeScale3D(Scale);
		C->RegisterComponent();
		Owner->AddInstanceComponent(C);
		return C;
	}

	void SetArtGlow(UMeshComponent* Mesh, const FLinearColor& Emissive, const FLinearColor& Tint)
	{
		if (!Mesh) return;
		for (int32 i = 0; i < Mesh->GetNumMaterials(); ++i)
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(i));
			if (!MID)
			{
				MID = Mesh->CreateDynamicMaterialInstance(i);
				if (!MID) continue;
			}
			// Tower-kit and skeleton materials are authored with a white tint, so Tint can be set outright.
			MID->SetVectorParameterValue(TEXT("Tint"), Tint);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), Emissive);
		}
	}

	void SetupISM(UInstancedStaticMeshComponent* ISM, UStaticMesh* Mesh, bool bCollision)
	{
		ISM->SetStaticMesh(Mesh);
		ISM->SetMaterial(0, InstancedMaterial());
		if (ISM->NumCustomDataFloats != 4)
		{
			ISM->SetNumCustomDataFloats(4);
		}
		ISM->SetGenerateOverlapEvents(false);
		if (bCollision)
		{
			ISM->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			ISM->SetCollisionResponseToAllChannels(ECR_Ignore);
			ISM->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		}
		else
		{
			ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	int32 AddInst(UInstancedStaticMeshComponent* ISM, const FTransform& T, const FLinearColor& Color, float Emissive)
	{
		const int32 Idx = ISM->AddInstance(T, /*bWorldSpace*/ false);
		const float Data[4] = { Color.R, Color.G, Color.B, Emissive };
		ISM->SetCustomData(Idx, MakeArrayView(Data, 4), false);
		return Idx;
	}
}

#undef LOCTEXT_NAMESPACE

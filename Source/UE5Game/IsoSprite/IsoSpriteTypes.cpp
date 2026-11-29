#include "IsoSpriteTypes.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace IsoSprite
{
	static FString ManifestPath() { return FPaths::ProjectContentDir() / TEXT("Sprites/sprites.txt"); }

	struct FTable
	{
		TMap<FName, FSprite> Sprites;
		TArray<TStrongObjectPtr<UTexture2D>> Keep;
		FDateTime Stamp;
		bool bLoaded = false;
	};

	static FTable& Table()
	{
		static FTable T;
		const FDateTime Now = IFileManager::Get().GetTimeStamp(*ManifestPath());
		if (!T.bLoaded || Now != T.Stamp)
		{
			T.bLoaded = true;
			T.Stamp = Now;
			T.Sprites.Reset();
			T.Keep.Reset();
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *ManifestPath());
			for (const FString& L : Lines)
			{
				TArray<FString> P;
				L.ParseIntoArrayWS(P);
				if (P.Num() < 5) continue;
				FSprite S;
				S.PivotX = FCString::Atoi(*P[1]); S.PivotY = FCString::Atoi(*P[2]);
				S.W = FCString::Atoi(*P[3]); S.H = FCString::Atoi(*P[4]);
				if (P.Num() >= 11)
				{
					S.BoundsMin = FVector(FCString::Atof(*P[5]), FCString::Atof(*P[6]), FCString::Atof(*P[7]));
					S.BoundsMax = FVector(FCString::Atof(*P[8]), FCString::Atof(*P[9]), FCString::Atof(*P[10]));
					S.bHasBounds = true;
				}
				T.Sprites.Add(FName(*P[0]), S);
			}
		}
		return T;
	}

	void ReloadManifest() { Table().bLoaded = false; Table(); }

	bool Exists(FName Name) { return Table().Sprites.Contains(Name); }

	const FSprite* Find(FName Name)
	{
		FTable& T = Table();
		FSprite* S = T.Sprites.Find(Name);
		if (!S) return nullptr;
		if (!S->Texture)
		{
			const FString N = Name.ToString();
			S->Texture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Sprites/Tex/S_%s.S_%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (S->Texture) T.Keep.Add(TStrongObjectPtr<UTexture2D>(S->Texture));
		}
		return S->Texture ? S : nullptr;
	}

	UMaterialInterface* SpriteMaterialTranslucent()
	{
		static TStrongObjectPtr<UMaterialInterface> M(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_SpriteTrans.M_SpriteTrans")));
		return M.Get();
	}

	UMaterialInterface* SpriteMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> M(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_Sprite.M_Sprite")));
		return M.Get();
	}

	UMaterialInterface* PostMaterial()
	{
		static TStrongObjectPtr<UMaterialInterface> M(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_SpritePost.M_SpritePost")));
		return M.Get();
	}

	FVector SnapToPixel(const FVector& P)
	{
		const float U = FVector::DotProduct(P, ScreenRight) / CmPerPx;
		const float V = FVector::DotProduct(P, ScreenUp) / CmPerPx;
		return P + ScreenRight * ((FMath::RoundToFloat(U) - U) * CmPerPx) + ScreenUp * ((FMath::RoundToFloat(V) - V) * CmPerPx);
	}

	FVector2D ScreenOrigin(const FSprite& S, const FVector& Anchor)
	{
		return FVector2D(FVector::DotProduct(Anchor, ScreenRight) - S.PivotX * CmPerPx, FVector::DotProduct(Anchor, ScreenUp) + S.PivotY * CmPerPx);
	}

	int32 DirectionIndex8(const FVector& Dir)
	{
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		return (FMath::RoundToInt(Yaw / 45.f) % 8 + 8) % 8;
	}
}

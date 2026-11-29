#include "IsoSpriteLayerComponent.h"
#include "IsoSpriteTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace IsoSprite;

int32 UIsoSpriteLayerComponent::PoolFor(FName Sprite, bool bTranslucent)
{
	TMap<FName, int32>& Map = bTranslucent ? PoolBySpriteTrans : PoolBySprite;
	if (const int32* Found = Map.Find(Sprite)) return *Found;
	const FSprite* S = Find(Sprite);
	AActor* Owner = GetOwner();
	if (!S || !Owner) return INDEX_NONE;
	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transient);
	ISM->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetGenerateOverlapEvents(false);
	ISM->SetCastShadow(false);
	ISM->SetNumCustomDataFloats(11);  // origin U, V, brightness, uses vision, opacity, vision point A xy, B xy, use points, outline
	ISM->SetupAttachment(this);
	ISM->SetUsingAbsoluteLocation(true);
	ISM->SetUsingAbsoluteRotation(true);
	ISM->SetUsingAbsoluteScale(true);
	if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(bTranslucent ? SpriteMaterialTranslucent() : SpriteMaterial(), Owner))
	{
		MID->SetTextureParameterValue(TEXT("SpriteTex"), S->Texture);
		MID->SetScalarParameterValue(TEXT("SpriteW"), S->W);
		MID->SetScalarParameterValue(TEXT("SpriteH"), S->H);
		for (const auto& T : SharedTextures) MID->SetTextureParameterValue(T.Key, T.Value);
		for (const auto& V : SharedScalars) MID->SetScalarParameterValue(V.Key, V.Value);
		ISM->SetMaterial(0, MID);
	}
	ISM->RegisterComponent();
	ISM->SetWorldLocation(LayerOffset);
	const int32 Idx = Pools.Add(ISM);
	Map.Add(Sprite, Idx);
	return Idx;
}

FIsoSpriteHandle UIsoSpriteLayerComponent::AddTranslucentSprite(FName Sprite, FVector Anchor)
{
	const FSprite* S = Find(Sprite);
	if (!S) return FIsoSpriteHandle();
	return AddSpriteWithProxy(Sprite, Anchor, Anchor + S->BoundsMin, Anchor + S->BoundsMax, true);
}

FIsoSpriteHandle UIsoSpriteLayerComponent::AddSpriteWithProxy(FName Sprite, FVector UVAnchor, FVector ProxyMin, FVector ProxyMax, bool bTranslucent)
{
	FIsoSpriteHandle H;
	H.Pool = PoolFor(Sprite, bTranslucent);
	if (H.Pool == INDEX_NONE) return H;
	const FSprite* S = Find(Sprite);
	const FVector Anchor = SnapToPixel(UVAnchor);
	const FVector Size = (ProxyMax - ProxyMin).ComponentMax(FVector(2.f));
	H.Proxy = FTransform(FRotator::ZeroRotator, (ProxyMin + ProxyMax) * 0.5f, Size / 100.f);
	UInstancedStaticMeshComponent* ISM = Pools[H.Pool];
	H.Instance = ISM->AddInstance(H.Proxy, /*bWorldSpace*/ false);   // component space: the layer can move
	const FVector2D O = ScreenOrigin(*S, Anchor);
	const float Data[11] = { float(O.X), float(O.Y), 1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
	ISM->SetCustomData(H.Instance, MakeArrayView(Data, 11), false);
	Dirty.Add(H.Pool);
	return H;
}

FIsoSpriteHandle UIsoSpriteLayerComponent::AddSprite(FName Sprite, FVector Anchor)
{
	const FSprite* S = Find(Sprite);
	if (!S) return FIsoSpriteHandle();
	return AddSpriteWithProxy(Sprite, Anchor, Anchor + S->BoundsMin, Anchor + S->BoundsMax);
}

void UIsoSpriteLayerComponent::SetSpriteVisible(const FIsoSpriteHandle& H, bool bShow)
{
	if (!H.IsValid() || !Pools.IsValidIndex(H.Pool)) return;
	FTransform T = H.Proxy;
	if (!bShow) T.SetScale3D(FVector(0.0001f));
	Pools[H.Pool]->UpdateInstanceTransform(H.Instance, T, /*bWorldSpace*/ false, false, true);
	Dirty.Add(H.Pool);
}

void UIsoSpriteLayerComponent::SetCustom(const FIsoSpriteHandle& H, int32 Index, float Value)
{
	if (!H.IsValid() || !Pools.IsValidIndex(H.Pool)) return;
	Pools[H.Pool]->SetCustomDataValue(H.Instance, Index, Value, false);
	Dirty.Add(H.Pool);
}

void UIsoSpriteLayerComponent::SetSpriteBrightness(const FIsoSpriteHandle& H, float Brightness) { SetCustom(H, 2, Brightness); }
void UIsoSpriteLayerComponent::SetSpriteUsesVision(const FIsoSpriteHandle& H, bool bUses) { SetCustom(H, 3, bUses ? 1.f : 0.f); }
void UIsoSpriteLayerComponent::SetSpriteOpacity(const FIsoSpriteHandle& H, float Opacity) { SetCustom(H, 4, FMath::Clamp(Opacity, 0.f, 1.f)); }
void UIsoSpriteLayerComponent::SetSpriteOutline(const FIsoSpriteHandle& H, float Strength) { SetCustom(H, 10, FMath::Clamp(Strength, 0.f, 1.f)); }

void UIsoSpriteLayerComponent::SetSpriteVisionPoints(const FIsoSpriteHandle& H, FVector2D A, FVector2D B)
{
	if (!H.IsValid() || !Pools.IsValidIndex(H.Pool)) return;
	const float V[5] = { float(A.X), float(A.Y), float(B.X), float(B.Y), 1.f };
	for (int32 i = 0; i < 5; ++i) Pools[H.Pool]->SetCustomDataValue(H.Instance, 5 + i, V[i], false);
	Dirty.Add(H.Pool);
}

void UIsoSpriteLayerComponent::SetLayerOffset(FVector Offset)
{
	LayerOffset = SnapToPixel(Offset);
	for (UInstancedStaticMeshComponent* P : Pools) if (IsValid(P)) P->SetWorldLocation(LayerOffset);
	// The material subtracts the offset from the sprite's screen origin, so pixels move with their proxies.
	SetSharedScalar(TEXT("OffU"), FVector::DotProduct(LayerOffset, ScreenRight));
	SetSharedScalar(TEXT("OffV"), FVector::DotProduct(LayerOffset, ScreenUp));
}

void UIsoSpriteLayerComponent::SetSharedTexture(FName Param, UTexture* Texture)
{
	SharedTextures.Add(Param, Texture);
	for (UInstancedStaticMeshComponent* P : Pools)
		if (UMaterialInstanceDynamic* MID = P ? Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)) : nullptr) MID->SetTextureParameterValue(Param, Texture);
}

void UIsoSpriteLayerComponent::SetSharedScalar(FName Param, float Value)
{
	SharedScalars.Add(Param, Value);
	for (UInstancedStaticMeshComponent* P : Pools)
		if (UMaterialInstanceDynamic* MID = P ? Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)) : nullptr) MID->SetScalarParameterValue(Param, Value);
}

void UIsoSpriteLayerComponent::ClearSprites()
{
	for (UInstancedStaticMeshComponent* P : Pools) if (IsValid(P)) P->DestroyComponent();
	Pools.Reset();
	PoolBySprite.Reset();
	PoolBySpriteTrans.Reset();
	Dirty.Reset();
}

void UIsoSpriteLayerComponent::ClearInstancesKeepPools()
{
	for (UInstancedStaticMeshComponent* P : Pools) if (IsValid(P)) P->ClearInstances();
	Dirty.Reset();
}

void UIsoSpriteLayerComponent::FlushChanges()
{
	for (int32 P : Dirty) if (Pools.IsValidIndex(P)) Pools[P]->MarkRenderStateDirty();
	Dirty.Reset();
}

int32 UIsoSpriteLayerComponent::NumSprites() const
{
	int32 N = 0;
	for (const UInstancedStaticMeshComponent* P : Pools) if (P) N += P->GetInstanceCount();
	return N;
}

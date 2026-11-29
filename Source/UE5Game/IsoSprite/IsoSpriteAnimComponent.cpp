#include "IsoSpriteAnimComponent.h"
#include "IsoSpriteTypes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace IsoSprite;

UIsoSpriteAnimComponent::UIsoSpriteAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	SetUsingAbsoluteRotation(true);
	// Proxy box around a standing person (feet 90 cm below the capsule centre).
	SetRelativeLocation(FVector(0, 0, 5.f));
	SetRelativeScale3D(FVector(1.1f, 1.1f, 1.9f));
	Clips = {
		{ TEXT("idle"), 4, 4.f, 0.f, 0.f },
		{ TEXT("walk"), 8, 10.f, 10.f, 220.f },
		{ TEXT("run"), 8, 14.f, 320.f, 470.f },
	};
}

void UIsoSpriteAnimComponent::BeginPlay()
{
	Super::BeginPlay();
	SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	MID = UMaterialInstanceDynamic::Create(SpriteMaterial(), this);
	MID->SetScalarParameterValue(TEXT("UseParams"), 1.f);
	SetMaterial(0, MID);
}

void UIsoSpriteAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	if (!Owner || !MID || Clips.Num() == 0) return;
	const FVector V = Owner->GetVelocity();
	const float Speed = V.Size2D();
	if (Speed > 10.f) Facing = DirectionIndex8(V);

	const FIsoAnimClip* Clip = &Clips[0];
	if (!ForcedAction.IsNone())
	{
		for (const FIsoAnimClip& C : Clips) if (C.Action == ForcedAction) Clip = &C;
	}
	else
	{
		for (const FIsoAnimClip& C : Clips) if (Speed >= C.MinSpeed && C.MinSpeed >= Clip->MinSpeed) Clip = &C;
	}
	if (Clip->Action != LastAction) { AnimTime = 0.f; LastAction = Clip->Action; }
	const float Rate = Clip->ReferenceSpeed > 0.f ? FMath::Clamp(Speed / Clip->ReferenceSpeed, 0.5f, 1.4f) : 1.f;
	AnimTime += DeltaTime * Clip->Fps * Rate;
	const int32 F = FMath::FloorToInt(AnimTime) % FMath::Max(1, Clip->Frames);
	const FName Frame(*FString::Printf(TEXT("%s_%s_%d_%d"), *Prefix.ToString(), *Clip->Action.ToString(), Facing, F));
	const FSprite* S = Find(Frame);
	if (!S) return;
	if (Frame != LastFrame)
	{
		MID->SetTextureParameterValue(TEXT("SpriteTex"), S->Texture);
		MID->SetScalarParameterValue(TEXT("SpriteW"), S->W);
		MID->SetScalarParameterValue(TEXT("SpriteH"), S->H);
		LastFrame = Frame;
	}
	const FVector2D O = ScreenOrigin(*S, SnapToPixel(Owner->GetActorLocation() + FeetOffset));
	MID->SetScalarParameterValue(TEXT("OriginU"), O.X);
	MID->SetScalarParameterValue(TEXT("OriginV"), O.Y);
}

void UIsoSpriteAnimComponent::SetTint(FLinearColor Tint)
{
	if (MID) MID->SetVectorParameterValue(TEXT("Tint"), Tint);
}

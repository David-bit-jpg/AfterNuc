#include "IsoPixelCameraComponent.h"
#include "IsoSpriteTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"

using namespace IsoSprite;

UIsoPixelCameraComponent::UIsoPixelCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetWorldRotation(ViewRotation);
	ProjectionMode = ECameraProjectionMode::Orthographic;
	bAutoCalculateOrthoPlanes = false;
	OrthoNearClipPlane = 0.f;
	OrthoFarClipPlane = 40000.f;
	FPostProcessSettings& PP = PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true; PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = 0.f;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true; PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_BloomIntensity = true; PP.BloomIntensity = 0.f;
	PP.bOverride_VignetteIntensity = true; PP.VignetteIntensity = 0.f;
	PP.bOverride_AmbientOcclusionIntensity = true; PP.AmbientOcclusionIntensity = 0.f;
	PP.bOverride_MotionBlurAmount = true; PP.MotionBlurAmount = 0.f;
}

void UIsoPixelCameraComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Post = PostMaterial())
	{
		PostMID = UMaterialInstanceDynamic::Create(Post, this);
		PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, PostMID));
	}
	for (const TCHAR* Cmd : { TEXT("r.AntiAliasingMethod 0"), TEXT("r.Upscale.Quality 0"), TEXT("r.TemporalAA.Upsampling 0"), TEXT("r.DefaultFeature.MotionBlur 0") })
		UKismetSystemLibrary::ExecuteConsoleCommand(this, Cmd);
	ApplyZoom();
}

void UIsoPixelCameraComponent::SetZoom(int32 NewZoom) { Zoom = FMath::Clamp(NewZoom, 1, 4); ApplyZoom(); }

void UIsoPixelCameraComponent::ApplyZoom()
{
	FIntPoint VP(1920, 1080);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) VP = GEngine->GameViewport->Viewport->GetSizeXY();
	if (VP.X <= 0) return;
	Zoom = FMath::Clamp(Zoom, 1, 4);
	UKismetSystemLibrary::ExecuteConsoleCommand(this, FString::Printf(TEXT("r.ScreenPercentage %d"), 100 / Zoom));
	OrthoWidth = (VP.X / float(Zoom)) * CmPerPx;   // one rendered pixel = one sprite texel
	AppliedZoom = Zoom;
	AppliedViewport = VP;
}

void UIsoPixelCameraComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	FIntPoint VP(0, 0);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport) VP = GEngine->GameViewport->Viewport->GetSizeXY();
	if (FMath::Clamp(Zoom, 1, 4) != AppliedZoom || VP != AppliedViewport) ApplyZoom();
	if (PostMID && !Grade.Equals(AppliedGrade)) { PostMID->SetVectorParameterValue(TEXT("Grade"), Grade); AppliedGrade = Grade; }
	if (const AActor* Owner = GetOwner())
	{
		SetWorldLocation(SnapToPixel(Owner->GetActorLocation() + FollowOffset) - ViewForward * 15000.f);
	}
}

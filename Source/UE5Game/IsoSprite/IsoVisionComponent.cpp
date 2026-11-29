#include "IsoVisionComponent.h"
#include "IsoTileMapComponent.h"
#include "IsoSpriteTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"

using namespace IsoSprite;

namespace
{
	// Ray P + t*D against segment A-B; returns t (or a huge value when they miss).
	double RaySeg(const FVector2D& P, const FVector2D& D, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D E = B - A;
		const double Den = D.X * E.Y - D.Y * E.X;
		if (FMath::Abs(Den) < 1e-9) return 1e30;
		const FVector2D W = A - P;
		const double T = (W.X * E.Y - W.Y * E.X) / Den;
		const double U = (W.X * D.Y - W.Y * D.X) / Den;
		return (T > 1e-6 && U >= -1e-6 && U <= 1.0 + 1e-6) ? T : 1e30;
	}

	bool SegSeg(const FVector2D& P0, const FVector2D& P1, const FVector2D& A, const FVector2D& B)
	{
		const double T = RaySeg(P0, P1 - P0, A, B);
		return T < 1.0;
	}
}

FVector2D UIsoVisionComponent::ToTex(const FVector2D& W) const
{
	return FVector2D((W.X - OriginCm.X) / ExtentCm.X * TexSize.X, (W.Y - OriginCm.Y) / ExtentCm.Y * TexSize.Y);
}

void UIsoVisionComponent::SetParam(FName Name, float Value)
{
	if (Map.IsValid()) Map->SetSharedScalar(Name, Value);
	if (ParamCollection) UKismetMaterialLibrary::SetScalarParameterValue(this, ParamCollection, Name, Value);
}

void UIsoVisionComponent::PrepareRotate(int32 K)
{
	if (!bReady) return;
	PendingRotate = K;
	OldVis = Vis[0];
	OldSeen = Seen[0];
}

void UIsoVisionComponent::Init(UIsoTileMapComponent* InMap)
{
	Map = InMap;
	if (!InMap) return;
	const int32 Pad = 3;
	OriginCm = FVector2D(-Pad * CellCm, -Pad * CellCm);
	ExtentCm = FVector2D((InMap->Size.X + 2 * Pad) * CellCm, (InMap->Size.Y + 2 * Pad) * CellCm);
	TexSize = FIntPoint(FMath::RoundToInt(ExtentCm.X / CellCm * PixelsPerMeter), FMath::RoundToInt(ExtentCm.Y / CellCm * PixelsPerMeter));

	Raw = UKismetRenderingLibrary::CreateRenderTarget2D(this, TexSize.X, TexSize.Y, RTF_R16f, FLinearColor::Black);
	auto Fixed = [&](UTextureRenderTarget2D* T, int32 W, int32 H) -> UTextureRenderTarget2D*
	{
		if (!T) return nullptr;
		T->RenderTargetFormat = RTF_R16f;
		T->ClearColor = FLinearColor::Black;
		T->ResizeTarget(W, H);
		UKismetRenderingLibrary::ClearRenderTarget2D(this, T, FLinearColor::Black);
		return T;
	};
	for (int32 i = 0; i < 2; ++i)
	{
		Vis[i] = UKismetRenderingLibrary::CreateRenderTarget2D(this, TexSize.X, TexSize.Y, RTF_R16f, FLinearColor::Black);
		Seen[i] = UKismetRenderingLibrary::CreateRenderTarget2D(this, TexSize.X, TexSize.Y, RTF_R16f, FLinearColor::Black);
	}
	// 3D: the textures every pixel material samples are fixed assets ([0] = sampled, [1] = scratch).
	if (UTextureRenderTarget2D* T = Fixed(TargetVis, TexSize.X, TexSize.Y)) Vis[0] = T;
	if (UTextureRenderTarget2D* T = Fixed(TargetSeen, TexSize.X, TexSize.Y)) Seen[0] = T;

	// Indoor mask at 2x resolution: building footprints shrunk by 4 cm, so the outer face of an exterior wall
	// reads as outdoors (always lit from outside) and its inner face as indoors.
	const int32 IW = TexSize.X * 2, IH = TexSize.Y * 2;
	Interior = UTexture2D::CreateTransient(IW, IH, PF_G8);
	Interior->Filter = TF_Nearest;
	Interior->SRGB = false;
	Interior->AddressX = Interior->AddressY = TA_Clamp;
	{
		uint8* Px = static_cast<uint8*>(Interior->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		FMemory::Memzero(Px, IW * IH);
		const TArray<FIsoBuilding>& Blds = InMap->GetBuildings();
		for (int32 Bi = 0; Bi < Blds.Num(); ++Bi)
		{
			const FIsoBuilding& B = Blds[Bi];
			if (!B.bIndoor) continue;
			const uint8 Id = uint8(FMath::Min(Bi + 1, 255));   // building index + 1, so the material knows which house a pixel is in
			const double X0 = B.Min.X * CellCm + 4, Y0 = B.Min.Y * CellCm + 4, X1 = B.Max.X * CellCm - 4, Y1 = B.Max.Y * CellCm - 4;
			const int32 TX0 = FMath::Clamp(FMath::CeilToInt((X0 - OriginCm.X) / ExtentCm.X * IW - 0.5), 0, IW), TX1 = FMath::Clamp(FMath::FloorToInt((X1 - OriginCm.X) / ExtentCm.X * IW - 0.5), -1, IW - 1);
			const int32 TY0 = FMath::Clamp(FMath::CeilToInt((Y0 - OriginCm.Y) / ExtentCm.Y * IH - 0.5), 0, IH), TY1 = FMath::Clamp(FMath::FloorToInt((Y1 - OriginCm.Y) / ExtentCm.Y * IH - 0.5), -1, IH - 1);
			for (int32 y = TY0; y <= TY1; ++y) FMemory::Memset(Px + y * IW + TX0, Id, FMath::Max(0, TX1 - TX0 + 1));
		}
		Interior->GetPlatformData()->Mips[0].BulkData.Unlock();
		Interior->UpdateResource();
	}
	// 3D: the same indoor map drawn into a fixed render target (value = (building index + 1) / 255, nearest filtering).
	if (UTextureRenderTarget2D* T = Fixed(TargetInterior, IW, IH))
	{
		UCanvas* Canvas = nullptr; FVector2D CS; FDrawToRenderTargetContext Ctx;
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, T, Canvas, CS, Ctx);
		if (Canvas)
		{
			const TArray<FIsoBuilding>& Blds = InMap->GetBuildings();
			for (int32 Bi = 0; Bi < Blds.Num(); ++Bi)
			{
				const FIsoBuilding& B = Blds[Bi];
				if (!B.bIndoor) continue;
				const FVector2D P0((B.Min.X * CellCm + 4 - OriginCm.X) / ExtentCm.X * IW, (B.Min.Y * CellCm + 4 - OriginCm.Y) / ExtentCm.Y * IH);
				const FVector2D P1((B.Max.X * CellCm - 4 - OriginCm.X) / ExtentCm.X * IW, (B.Max.Y * CellCm - 4 - OriginCm.Y) / ExtentCm.Y * IH);
				Canvas->K2_DrawTexture(nullptr, P0, P1 - P0, FVector2D::ZeroVector, FVector2D::UnitVector, FLinearColor(FMath::Min(Bi + 1, 255) / 255.f, 0, 0, 1), BLEND_Opaque);
			}
		}
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Ctx);
	}

	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_VisBlend.M_VisBlend"))) BlendMID = UMaterialInstanceDynamic::Create(M, this);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_SeenAccum.M_SeenAccum"))) SeenMID = UMaterialInstanceDynamic::Create(M, this);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_VisCopy.M_VisCopy"))) { CopyVisMID = UMaterialInstanceDynamic::Create(M, this); CopySeenMID = UMaterialInstanceDynamic::Create(M, this); }
	if (!BlendMID || !SeenMID || !CopyVisMID) { UE_LOG(LogTemp, Warning, TEXT("IsoVision: M_VisBlend / M_SeenAccum / M_VisCopy missing")); return; }
	// Fixed wiring: [0] is what sprites sample, [1] is scratch. Each frame the passes write [1] and copy it back to [0],
	// so the ~1000 sprite materials are pointed at their textures once here instead of every frame.
	BlendMID->SetTextureParameterValue(TEXT("Raw"), Raw);
	BlendMID->SetTextureParameterValue(TEXT("Prev"), Vis[0]);
	SeenMID->SetTextureParameterValue(TEXT("Cur"), Vis[0]);
	SeenMID->SetTextureParameterValue(TEXT("Prev"), Seen[0]);
	CopyVisMID->SetTextureParameterValue(TEXT("Src"), Vis[1]);
	CopySeenMID->SetTextureParameterValue(TEXT("Src"), Seen[1]);
	InMap->SetSharedTexture(TEXT("VisTex"), Vis[0]);
	InMap->SetSharedTexture(TEXT("SeenTex"), Seen[0]);

	InMap->SetSharedTexture(TEXT("IntTex"), Interior);
	SetParam(TEXT("MapMinX"), OriginCm.X);
	SetParam(TEXT("MapMinY"), OriginCm.Y);
	SetParam(TEXT("MapSizeX"), ExtentCm.X);
	SetParam(TEXT("MapSizeY"), ExtentCm.Y);
	SetParam(TEXT("OutDim"), OutdoorHidden);
	SetParam(TEXT("MemDim"), IndoorRemembered);
	SetParam(TEXT("HidDim"), IndoorUnseen);
	SetParam(TEXT("VisOn"), 1.f);
	// After a view rotation: carry the old visibility and memory over, turned the same way as the map.
	if (PendingRotate > 0 && OldSeen && OldVis)
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sprites/Mat/M_VisRotate.M_VisRotate")))
		{
			for (int32 i = 0; i < 2; ++i)
			{
				UMaterialInstanceDynamic* R = UMaterialInstanceDynamic::Create(M, this);
				R->SetTextureParameterValue(TEXT("Src"), i == 0 ? OldVis.Get() : OldSeen.Get());
				R->SetScalarParameterValue(TEXT("K"), PendingRotate);
				R->SetScalarParameterValue(TEXT("PadCm"), -OriginCm.X);
				R->SetScalarParameterValue(TEXT("SX"), InMap->Size.X * CellCm);
				R->SetScalarParameterValue(TEXT("SY"), InMap->Size.Y * CellCm);
				UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, i == 0 ? Vis[0] : Seen[0], R);
			}
		}
	PendingRotate = 0;
	OldVis = OldSeen = nullptr;
	CurBuildingId = -1;
	BuildSegments();
	LastP = FVector2D(1e9);
	bReady = true;
}

void UIsoVisionComponent::BuildSegments()
{
	Segments.Reset();
	if (Map.IsValid()) Map->GetSightSegments(Segments);
}

void UIsoVisionComponent::ComputePolygon(const FVector2D& P, TArray<FVector2D>& Out) const
{
	// Classic 2D visibility polygon: cast rays at every nearby segment end (and just either side of it),
	// keep the nearest hit, sort by angle. A square at ViewRange closes the polygon.
	const double R = ViewRange * CellCm;
	TArray<FVector4, TInlineAllocator<512>> Near;
	for (const FVector4& S : Segments)
	{
		const FVector2D A(S.X, S.Y), B(S.Z, S.W);
		const FVector2D C = FMath::ClosestPointOnSegment2D(P, A, B);
		if (FVector2D::DistSquared(C, P) < R * R) Near.Add(S);
	}
	const FVector2D Q[4] = { P + FVector2D(-R, -R), P + FVector2D(R, -R), P + FVector2D(R, R), P + FVector2D(-R, R) };
	for (int32 i = 0; i < 4; ++i) Near.Add(FVector4(Q[i].X, Q[i].Y, Q[(i + 1) % 4].X, Q[(i + 1) % 4].Y));

	TArray<double, TInlineAllocator<2048>> Angles;
	for (const FVector4& S : Near)
	{
		for (const FVector2D E : { FVector2D(S.X, S.Y), FVector2D(S.Z, S.W) })
		{
			const double A = FMath::Atan2(E.Y - P.Y, E.X - P.X);
			Angles.Add(A - 1e-4); Angles.Add(A); Angles.Add(A + 1e-4);
		}
	}
	Angles.Sort();
	Out.Reset(Angles.Num());
	for (const double A : Angles)
	{
		const FVector2D D(FMath::Cos(A), FMath::Sin(A));
		double Best = R * 2.0;
		for (const FVector4& S : Near) Best = FMath::Min(Best, RaySeg(P, D, FVector2D(S.X, S.Y), FVector2D(S.Z, S.W)));
		Out.Add(P + D * Best);
	}
}

void UIsoVisionComponent::DrawRaw(const FVector2D& P)
{
	TArray<FVector2D> Poly;
	ComputePolygon(P, Poly);
	UKismetRenderingLibrary::ClearRenderTarget2D(this, Raw, FLinearColor::Black);
	if (Poly.Num() < 3) return;
	TArray<FCanvasUVTri> Tris;
	Tris.Reserve(Poly.Num());
	const FVector2D C = ToTex(P);
	for (int32 i = 0; i < Poly.Num(); ++i)
	{
		FCanvasUVTri T;
		T.V0_Pos = C; T.V1_Pos = ToTex(Poly[i]); T.V2_Pos = ToTex(Poly[(i + 1) % Poly.Num()]);
		T.V0_Color = T.V1_Color = T.V2_Color = FLinearColor::White;
		Tris.Add(T);
	}
	UCanvas* Canvas = nullptr; FVector2D Size; FDrawToRenderTargetContext Ctx;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, Raw, Canvas, Size, Ctx);
	if (Canvas) Canvas->K2_DrawTriangle(nullptr, Tris);
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Ctx);
}

void UIsoVisionComponent::UpdateView(const FVector& Feet, float FacingYaw, float DeltaTime)
{
	if (!bReady || !Map.IsValid()) return;
	// Which house the player stands in: only its rooms keep their "seen before" memory light.
	const int32 Bld = Map->FindBuildingAt(Feet);
	const int32 Id = (Bld != INDEX_NONE && Map->GetBuildings()[Bld].bIndoor) ? FMath::Min(Bld + 1, 255) : 0;
	if (Id != CurBuildingId) { CurBuildingId = Id; SetParam(TEXT("CurBld"), float(Id)); }
	const FVector2D P(Feet.X, Feet.Y);
	const bool bFirst = LastP.X > 1e8;
	if (FVector2D::Distance(P, LastP) > 5.f) { DrawRaw(P); LastP = P; }
	SmoothYaw = bFirst ? FacingYaw : SmoothYaw + FMath::FindDeltaAngleDegrees(SmoothYaw, FacingYaw) * (1.f - FMath::Exp(-12.f * DeltaTime));

	const FVector2D UV((P.X - OriginCm.X) / ExtentCm.X, (P.Y - OriginCm.Y) / ExtentCm.Y);
	BlendMID->SetVectorParameterValue(TEXT("PlayerUV"), FLinearColor(UV.X, UV.Y, 0, 0));
	BlendMID->SetVectorParameterValue(TEXT("Facing"), FLinearColor(FMath::Cos(FMath::DegreesToRadians(SmoothYaw)), FMath::Sin(FMath::DegreesToRadians(SmoothYaw)), 0, 0));
	BlendMID->SetScalarParameterValue(TEXT("ConeInner"), FMath::Cos(FMath::DegreesToRadians(InnerAngle)));
	BlendMID->SetScalarParameterValue(TEXT("ConeOuter"), FMath::Cos(FMath::DegreesToRadians(OuterAngle)));
	BlendMID->SetScalarParameterValue(TEXT("NearR"), NearRadius * PixelsPerMeter);
	BlendMID->SetScalarParameterValue(TEXT("TexelX"), 1.f / TexSize.X);
	BlendMID->SetScalarParameterValue(TEXT("TexelY"), 1.f / TexSize.Y);
	BlendMID->SetScalarParameterValue(TEXT("Blur"), BlurRadius);
	BlendMID->SetScalarParameterValue(TEXT("Alpha"), bFirst ? 1.f : 1.f - FMath::Exp(-FadeSpeed * DeltaTime));
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Vis[1], BlendMID);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Vis[0], CopyVisMID);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Seen[1], SeenMID);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Seen[0], CopySeenMID);
}

bool UIsoVisionComponent::HasLineOfSight(FVector From, FVector To) const
{
	const FVector2D A(From.X, From.Y), B(To.X, To.Y);
	for (const FVector4& S : Segments)
		if (SegSeg(A, B, FVector2D(S.X, S.Y), FVector2D(S.Z, S.W))) return false;
	return true;
}

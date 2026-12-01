#include "OWEarthWorld.h"
#include "Misc/ScopeExit.h"
#include "OWMarsLand.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "UObject/UObjectIterator.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	float Lumpy(double X, double Y) { return FMath::PerlinNoise2D(FVector2D(X, Y) * 0.016f) + 0.4f * FMath::PerlinNoise2D(FVector2D(X, Y) * 0.045f + FVector2D(7.3, 1.9)); }
	UMaterialInterface* EMat(const TCHAR* N) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Earth/Mat/%s.%s"), N, N)); }
	UStaticMesh* EMesh(const TCHAR* N) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Earth/Mesh/%s.%s"), N, N)); }
	const FTransform GoneE(FQuat::Identity, FVector(0, 0, -900000), FVector(0.0001f));
	float Fbm2(float X, float Y, int32 Oct) { float S = 0, A = 0.5f; for (int32 i = 0; i < Oct; ++i) { S += A * FMath::PerlinNoise2D(FVector2D(X, Y)); X = X * 2.03f + 17.3f; Y = Y * 2.03f - 9.1f; A *= 0.5f; } return S; }
}

AOWEarthWorld::AOWEarthWorld()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

double AOWEarthWorld::GroundMs = 0;
const float* AOWEarthWorld::Grid = nullptr;
FVector2D AOWEarthWorld::GridAt = FVector2D::ZeroVector;

float AOWEarthWorld::H(float X, float Y)
{
	if (Grid && IsInGameThread())
	{
		const double u = ((X - GridAt.X) / Size() + 0.5) * GN - 0.5, v = ((Y - GridAt.Y) / Size() + 0.5) * GN - 0.5;
		const int32 x = FMath::FloorToInt(u), y = FMath::FloorToInt(v);
		if (x >= 0 && y >= 0 && x < GN - 1 && y < GN - 1) { const float a = float(u - x), b = float(v - y); const float* Q = Grid + y * GN + x; return FMath::Lerp(FMath::Lerp(Q[0], Q[1], a), FMath::Lerp(Q[GN], Q[GN + 1], a), b); }
	}
	return FMarsLand::Get().Z(X, Y);
}

FVector AOWEarthWorld::Normal(float X, float Y)
{
	const float E = 120.f;
	return FVector(H(X - E, Y) - H(X + E, Y), H(X, Y - E) - H(X, Y + E), 2 * E).GetSafeNormal();
}

int32 AOWEarthWorld::HollowAt(const FVector& P) const
{
	for (int32 i = 0; i < Hollows.Num(); ++i) if (P.Z > Hollows[i].Floor && ((P - Hollows[i].C) / Hollows[i].R).SizeSquared() < 1.f) return i;
	return INDEX_NONE;
}

float AOWEarthWorld::FloorAt(const FVector& P) const
{
	const float G = H(P.X, P.Y);
	if (P.Z > G - 150.f) return G;
	for (const FEarthHollow& C : Hollows)
		if (FMath::Square((P.X - C.C.X) / C.R.X) + FMath::Square((P.Y - C.C.Y) / C.R.Y) < 1.f && P.Z > C.Floor - 200.f && P.Z < C.C.Z + C.R.Z) return C.Floor;
	return -1e6f;
}

const FSoilLayer& AOWEarthWorld::LayerAt(const FVector& P) const
{
	const float D = (H(P.X, P.Y) - P.Z) / 100.f;
	for (const FSoilLayer& L : Layers) if (D < L.Bottom) return L;
	return Layers.Last();
}

void AOWEarthWorld::LoadData()
{
	FString S; TSharedPtr<FJsonObject> J;
	if (FFileHelper::LoadFileToString(S, *(FPaths::ProjectDir() / TEXT("Data/burrow_soil.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), J) && J)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (J->TryGetArrayField(TEXT("layers"), A))
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O) continue;
				FSoilLayer L;
				L.Name = O->GetStringField(TEXT("name"));
				L.Bottom = O->GetNumberField(TEXT("bottom_m"));
				L.Gamma = O->GetNumberField(TEXT("unit_weight_kn_m3")) * 1000;
				L.Cohesion = O->GetNumberField(TEXT("cohesion_kpa")) * 1000;
				L.Phi = FMath::DegreesToRadians(O->GetNumberField(TEXT("friction_deg")));
				L.Sensitivity = O->GetNumberField(TEXT("sensitivity"));
				L.Energy = O->GetNumberField(TEXT("specific_energy_mj_m3")) * 1e6;
				L.Viscosity = O->GetNumberField(TEXT("viscosity_kpa_s_m")) * 1000;
				Layers.Add(L);
			}
		const TSharedPtr<FJsonObject>* M = nullptr;
		if (J->TryGetObjectField(TEXT("machine"), M)) { Machine.Eta = (*M)->GetNumberField(TEXT("efficiency")); Machine.K = (*M)->GetNumberField(TEXT("side_pressure_ratio")); Machine.Cd = (*M)->GetNumberField(TEXT("drag_coefficient")); Machine.BoulderEnergy = (*M)->GetNumberField(TEXT("boulder_specific_energy_mj_m3")) * 1e6; }
	}
	if (!Layers.Num()) { UE_LOG(LogTemp, Warning, TEXT("burrow_soil.json missing or broken: clay everywhere")); Layers.Add(FSoilLayer()); Layers[0].Bottom = 1e6; }
}

UMaterialInstanceDynamic* AOWEarthWorld::Mid(const TCHAR* N) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(EMat(N), this); Keep.Add(M); return M; }

static FUpdateTextureRegion2D* Whole(int32 N) { return new FUpdateTextureRegion2D(0, 0, 0, 0, N, N); }

// The maps of height and of prints are used round and round: a place on the ground always has the same dot of the picture, wherever the
// window has got to. So when the window moves on, nothing that was there is touched; only the strip that has come into it is worked out and sent.
void AOWEarthWorld::Send(UTexture2D* T, const TArray<float>& A, const FIntRect& Rc)
{
	const double Px = Size() / GN;
	const int64 Ox = FMath::RoundToInt64(Org.X / Px) - GN / 2, Oy = FMath::RoundToInt64(Org.Y / Px) - GN / 2;
	auto Wrap = [](int64 v) { return int32(((v % GN) + GN) % GN); };
	for (int32 y = Rc.Min.Y; y < Rc.Max.Y;)
	{
		const int32 ty = Wrap(y + Oy), h = FMath::Min(Rc.Max.Y - y, GN - ty);
		for (int32 x = Rc.Min.X; x < Rc.Max.X;)
		{
			const int32 tx = Wrap(x + Ox), w = FMath::Min(Rc.Max.X - x, GN - tx);
			float* B = new float[w * h];
			for (int32 r = 0; r < h; ++r) FMemory::Memcpy(B + r * w, &A[(y + r) * GN + x], w * sizeof(float));
			T->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(tx, ty, 0, 0, w, h), w * sizeof(float), sizeof(float), reinterpret_cast<uint8*>(B), [](uint8* D, const FUpdateTextureRegion2D* Rg) { delete[] reinterpret_cast<float*>(D); delete Rg; });
			x += w;
		}
		y += h;
	}
}

FLinearColor AOWEarthWorld::OrgParam() const { return FLinearColor(Org.X, Org.Y, FMath::Frac(Org.X / Size()), FMath::Frac(Org.Y / Size())); }

void AOWEarthWorld::Survey(FNext& N)
{
	N.H.SetNumUninitialized(GN * GN);
	const double Px = Size() / GN; const int32 dx = N.Old ? FMath::RoundToInt((N.Org.X - N.OldOrg.X) / Px) : GN, dy = N.Old ? FMath::RoundToInt((N.Org.Y - N.OldOrg.Y) / Px) : GN;
	// in the background, and not on every core: the game goes on meanwhile
	ParallelFor(GN / 64, [&](int32 b) { for (int32 y = b * 64; y < b * 64 + 64; ++y) for (int32 x = 0; x < GN; ++x)
	{
		const int32 ox = x + dx, oy = y + dy;
		N.H[y * GN + x] = N.Old && ox >= 0 && oy >= 0 && ox < GN && oy < GN ? N.Old[oy * GN + ox] : float(FMarsLand::Get().At(N.Org.X + ((x + 0.5) / GN - 0.5) * Size(), N.Org.Y + ((y + 0.5) / GN - 0.5) * Size(), 0.35).Z);
	} }, N.Old ? EParallelForFlags::BackgroundPriority : EParallelForFlags::None);
	AOWMarsLand::Paint(N.Org.X - Size() * 0.5, N.Org.Y - Size() * 0.5, Size(), 261, N.Col, N.Nrm);
}

// Whoever is here has gone far enough: the square that keeps prints is surveyed afresh round them, off to one side, and then put in place.
void AOWEarthWorld::Shift(const FVector& At)
{
	const double Px = Size() / GN, St = Px * 64;
	if (!Next && (FMath::Abs(At.X - Org.X) > 300.0 || FMath::Abs(At.Y - Org.Y) > 300.0))
	{
		Next = MakeShared<FNext, ESPMode::ThreadSafe>();
		Next->Org = FVector2D(FMath::RoundToDouble(At.X / St) * St, FMath::RoundToDouble(At.Y / St) * St);
		Next->Old = Height.GetData(); Next->OldOrg = Org;      // not changed until this job is taken up, below
		Async(EAsyncExecution::Thread, [N = Next]() { Survey(*N); N->bDone = true; });
	}
	if (!Next || !Next->bDone) return;
	const int32 dx = FMath::RoundToInt((Next->Org.X - Org.X) / Px), dy = FMath::RoundToInt((Next->Org.Y - Org.Y) / Px);
	// prints go along with the ground they are on
	if (dy) { TArray<float> Pr; Pr.SetNumZeroed(GN * GN); for (int32 y = FMath::Max(0, -dy); y < FMath::Min(GN, GN - dy); ++y) { const int32 x0 = FMath::Max(0, -dx), x1 = FMath::Min(GN, GN - dx); if (x1 > x0) FMemory::Memcpy(&Pr[y * GN + x0], &Press[(y + dy) * GN + x0 + dx], (x1 - x0) * sizeof(float)); } Press = MoveTemp(Pr); }
	else if (dx) for (int32 y = 0; y < GN; ++y) { float* Rw = &Press[y * GN]; if (FMath::Abs(dx) >= GN) FMemory::Memzero(Rw, GN * sizeof(float)); else if (dx > 0) { FMemory::Memmove(Rw, Rw + dx, (GN - dx) * sizeof(float)); FMemory::Memzero(Rw + GN - dx, dx * sizeof(float)); } else { FMemory::Memmove(Rw - dx, Rw, (GN + dx) * sizeof(float)); FMemory::Memzero(Rw, -dx * sizeof(float)); } }
	Height = MoveTemp(Next->H); Org = Next->Org; Grid = Height.GetData(); GridAt = Org;
	Loose.Reset(); InLoose.Init(false, GN * GN);
	// only what has newly come into the window goes to the graphics card
	auto Strips = [&](TFunctionRef<void(const FIntRect&)> F)
	{
		if (FMath::Abs(dx) >= GN || FMath::Abs(dy) >= GN) { F(FIntRect(0, 0, GN, GN)); return; }
		if (dx > 0) F(FIntRect(GN - dx, 0, GN, GN)); else if (dx < 0) F(FIntRect(0, 0, -dx, GN));
		if (dy > 0) F(FIntRect(0, GN - dy, GN, GN)); else if (dy < 0) F(FIntRect(0, 0, GN, -dy));
	};
	Strips([&](const FIntRect& Q) { Send(HTex, Height, Q); Send(DTex, Press, Q); });
	if (Dirty.Area() > 0) Dirty = FIntRect(FMath::Clamp(Dirty.Min.X - dx, 0, GN), FMath::Clamp(Dirty.Min.Y - dy, 0, GN), FMath::Clamp(Dirty.Max.X - dx, 0, GN), FMath::Clamp(Dirty.Max.Y - dy, 0, GN));
	if (HeaveRT) UKismetRenderingLibrary::ClearRenderTarget2D(this, HeaveRT, FLinearColor::Black);
	auto Fill = [](UTexture2D* T, const TArray<FColor>& A) { FColor* B = new FColor[261 * 261]; FMemory::Memcpy(B, A.GetData(), 261 * 261 * 4); T->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, 261, 261), 261 * 4, 4, reinterpret_cast<uint8*>(B), [](uint8* D, const FUpdateTextureRegion2D* Rg) { delete[] reinterpret_cast<FColor*>(D); delete Rg; }); };
	Fill(PCol, Next->Col); Fill(PNrm, Next->Nrm);
	Next.Reset();
}

void AOWEarthWorld::BuildGround()
{
	// Heights go to a texture as well, so the fine patch and the coarse ground are bent by the same numbers.
	Press.SetNumZeroed(GN * GN);
	FNext N; N.Org = Org; Survey(N); Height = MoveTemp(N.H); Grid = Height.GetData(); GridAt = Org;
	auto Tex = [&](const TArray<float>& A)
	{
		UTexture2D* T = UTexture2D::CreateTransient(GN, GN, PF_R32_FLOAT);
		T->SRGB = false; T->Filter = TF_Bilinear; T->AddressX = T->AddressY = TA_Wrap; T->CompressionSettings = TC_HDR_F32; T->NeverStream = true;
		void* M = T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(M, A.GetData(), A.Num() * sizeof(float));
		T->GetPlatformData()->Mips[0].BulkData.Unlock();
		T->UpdateResource();
		return T;
	};
	HTex = Tex(Height); DTex = Tex(Press);
	Send(HTex, Height, FIntRect(0, 0, GN, GN)); Send(DTex, Press, FIntRect(0, 0, GN, GN));
	PCol = AOWMarsLand::Picture(261, 261, N.Col, true); PNrm = AOWMarsLand::Picture(261, 261, N.Nrm, false);
	// Three sheets one within the other, all bent by the same height, the same fill and the same prints: 9.6 m with a point every 2 cm,
	// 44.8 m every 8 cm, 128 m every 32 cm. Where a finer one lies the coarser is left out. Beyond is AOWMarsLand.
	const float Step[3] = { 1.f, 4.f, 16.f }, Half[3] = { 320.f, 960.f, 1920.f };
	for (int32 k = 0; k < 3; ++k)
	{
		TArray<FVector> V, Nn; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
		const int32 K = FMath::RoundToInt(2 * Half[k] / Step[k]); const float In = k ? Half[k - 1] - Step[k] * 3 : 0.f;      // it runs a little way in under the finer one
		TArray<int32> Id; Id.Init(-1, (K + 1) * (K + 1));
		auto Pt = [&](int32 x, int32 y) { int32& i = Id[y * (K + 1) + x]; if (i < 0) { i = V.Num(); V.Add(FVector(x * Step[k] - Half[k], y * Step[k] - Half[k], 0)); Nn.Add(FVector::UpVector); UV.Add(FVector2D(x, y) / 20.f); } return i; };
		for (int32 y = 0; y < K; ++y) for (int32 x = 0; x < K; ++x)
		{
			const float a = (x + 0.5f) * Step[k] - Half[k], b = (y + 0.5f) * Step[k] - Half[k];
			if (k && FMath::Max(FMath::Abs(a), FMath::Abs(b)) < In) continue;
			const int32 p = Pt(x, y), q = Pt(x + 1, y), r = Pt(x, y + 1), t = Pt(x + 1, y + 1); T.Append({ p, r, q, q, r, t });
		}
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent); M->RegisterComponent(); M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->CreateMeshSection_LinearColor(0, V, T, Nn, UV, C, Tg, false);
		M->SetBoundsScale(40000.f / Half[k]);
		M->SetCastShadow(false);      // none of the sheets: a shadow that one sheet throws and the next does not is a ring round the ship      // only the finest sheet throws shadows of its own: the rest is too far for them to be seen, and costs as much again
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mars/Mat/M_MARS_Ground_v33.M_MARS_Ground_v33")), this);
		D->SetScalarParameterValue(TEXT("Patch"), k + 1.f); D->SetScalarParameterValue(TEXT("Size"), Size()); D->SetScalarParameterValue(TEXT("Edge"), Half[k]); D->SetScalarParameterValue(TEXT("Hole"), k ? Half[k - 1] : 0.f); D->SetScalarParameterValue(TEXT("Next"), k < 2 ? Step[k + 1] : 50.f); D->SetScalarParameterValue(TEXT("Stp"), Step[k]);
		D->SetTextureParameterValue(TEXT("HMap"), HTex); D->SetTextureParameterValue(TEXT("DMap"), DTex);
		D->SetTextureParameterValue(TEXT("PCol"), PCol); D->SetTextureParameterValue(TEXT("PNrm"), PNrm);
		M->SetMaterial(0, D);
		Sheets.Add(M); SheetM.Add(D);
	}
	Patch = Sheets[0]; PatchM = SheetM[0];
}

float AOWEarthWorld::Dep(float X, float Y) const
{
	const float u = float((X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((Y - Org.Y) / Size() + 0.5) * GN - 0.5f;
	const int32 x = FMath::FloorToInt(u), y = FMath::FloorToInt(v);
	if (x < 0 || y < 0 || x >= GN - 1 || y >= GN - 1 || !Press.Num()) return 0.f;
	const float a = u - x, b = v - y;
	return FMath::Lerp(FMath::Lerp(Press[y * GN + x], Press[y * GN + x + 1], a), FMath::Lerp(Press[(y + 1) * GN + x], Press[(y + 1) * GN + x + 1], a), b);
}

float AOWEarthWorld::Soft(const FVector& P)
{
	const FMarsLand::FSpot S = FMarsLand::Get().At(P.X, P.Y, 1.0);
	return FMath::Lerp(0.55f, 1.f, S.Sand) * (1.f - FMath::SmoothStep(0.30f, 0.85f, S.Rock));
}

void AOWEarthWorld::Stamp(const FVector& P, float R, float Depth)
{
	Depth *= Soft(P);
	if (Depth < 0.4f || !Press.Num()) return;
	const float Px = Size() / GN, Out = FMath::Max(R * 1.75f, R + Px * 1.5f);
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = Out / Px;
	const int32 x0 = FMath::Max(0, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 1, FMath::CeilToInt(u + r)), y0 = FMath::Max(0, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 1, FMath::CeilToInt(v + r));
	bool bAny = false;
	for (int32 y = y0; y <= y1; ++y)
		for (int32 x = x0; x <= x1; ++x)
		{
			const float D = FMath::Sqrt(FMath::Square(x - u) + FMath::Square(y - v)) * Px;
			float& A = Press[y * GN + x];
			const float In = 1.f - FMath::SmoothStep(R * 0.72f, R * 1.12f, D);
			if (In > 0.f && -Depth * In < A) { A = -Depth * In; bAny = true; }
			// The displaced earth rises beside the print (about a third of the depth), unless something has pressed there.
			const float Ring = FMath::SmoothStep(R * 0.95f, R * 1.22f, D) * (1.f - FMath::SmoothStep(R * 1.25f, Out, D));
			const float Up = Ring > 0.01f ? Depth * 0.36f * Ring * (0.8f + 0.5f * Lumpy(Org.X + (x - GN * 0.5) * Px, Org.Y + (y - GN * 0.5) * Px)) : 0.f;
			if (A > -0.5f && Up > A) { A = FMath::Min(Up, 34.f); bAny = true; }
			Wake(x, y);
		}
	if (!bAny) return;
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Tread(const FVector& P, const FVector& Along, float R, float Depth)
{
	Depth *= Soft(P);
	if (Depth < 0.4f || !Press.Num()) return;
	const float Px = Size() / GN; const FVector2D A = FVector2D(Along.X, Along.Y).GetSafeNormal(), B(-A.Y, A.X);
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = R * 1.9f / Px;
	const int32 x0 = FMath::Max(0, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 1, FMath::CeilToInt(u + r)), y0 = FMath::Max(0, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 1, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
	{
		const FVector2D Q(Org.X + ((x + 0.5) / GN - 0.5) * Size(), Org.Y + ((y + 0.5) / GN - 0.5) * Size());
		const FVector2D D = Q - FVector2D(P.X, P.Y); const float l = float(FVector2D::DotProduct(D, A)), w = float(FVector2D::DotProduct(D, B));
		float& K = Press[y * GN + x];
		const float In = (1.f - FMath::SmoothStep(R * 0.50f, R * 0.60f, FMath::Abs(w))) * (1.f - FMath::SmoothStep(R * 0.55f, R * 0.80f, FMath::Abs(l)));
		// chevrons, fixed to the ground, so they do not smear as it rolls over
		const float Ph = FMath::Frac(float((FVector2D::DotProduct(Q, A) + FMath::Abs(w) * 0.75f) / 27.0)), Lug = FMath::SmoothStep(0.05f, 0.20f, Ph) * (1.f - FMath::SmoothStep(0.52f, 0.66f, Ph));
		const float Want = -Depth * In * (0.42f + 0.58f * Lug);
		if (In > 0.02f && Want < K) K = Want;
		const float Ring = FMath::SmoothStep(R * 0.56f, R * 0.68f, FMath::Abs(w)) * (1.f - FMath::SmoothStep(R * 0.72f, R * 1.15f, FMath::Abs(w))) * (1.f - FMath::SmoothStep(R * 0.4f, R * 0.9f, FMath::Abs(l)));
		const float Up = Ring > 0.01f ? Depth * 0.34f * Ring * (0.8f + 0.5f * Lumpy(Q.X, Q.Y)) : 0.f;
		if (K > -0.5f && Up > K) K = FMath::Min(Up, 24.f);
	}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Paw(const FVector& P, const FVector& Back, float R, float Depth)
{
	Depth *= FMath::Min(1.f, Soft(P) * 1.4f);
	if (!Press.Num() || Depth < 1.f) return;
	const float Px = Size() / GN; const FVector2D B = FVector2D(Back.X, Back.Y).GetSafeNormal(), S(-B.Y, B.X);
	if (B.IsNearlyZero()) return;
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = R * 3.6f / Px;
	const int32 x0 = FMath::Max(1, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 2, FMath::CeilToInt(u + r)), y0 = FMath::Max(1, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 2, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
	{
		const FVector2D Q(Org.X + (x + 0.5 - GN * 0.5) * Px, Org.Y + (y + 0.5 - GN * 0.5) * Px), D = Q - FVector2D(P.X, P.Y);
		const float b = float(FVector2D::DotProduct(D, B)), w = float(FVector2D::DotProduct(D, S));      // b: towards where the earth was thrown
		float& K = Press[y * GN + x];
		// the pad: a bowl, deepest at its back wall where it pushed
		const float Pad = FMath::Sqrt(FMath::Square(b / (R * 0.9f)) + FMath::Square(w / R));
		float Want = Pad < 1.f ? -Depth * 0.45f * (1.f - Pad * Pad) * (0.75f + 0.35f * FMath::Clamp(b / R, -1.f, 1.f)) : 0.f;
		// five claws ahead of it, each a groove running into the bowl
		for (int32 c = -2; c <= 2; ++c) { const float b0 = -R * (2.3f - 0.22f * c * c), cw = FMath::Abs(w - c * R * 0.36f - 0.10f * (b - b0)) / (R * 0.12f); if (b > b0 && b < R * 0.5f && cw < 1.f) Want = FMath::Min(Want, -Depth * (1.f - cw * cw) * FMath::Min(1.f, (b - b0) / (R * 0.6f))); }
		if (Want < K) K = Want;
		// what it moved: a crescent heap behind, highest in the middle, lying at its angle of rest
		const float Hb = (b - R * 1.55f) / (R * 0.75f), Hw = w / (R * 1.45f), Hd = Hb * Hb + Hw * Hw;
		if (Hd < 1.f && Want >= 0.f) { const float Up = Depth * 0.95f * FMath::Square(1.f - Hd) * (0.85f + 0.3f * Lumpy(Q.X, Q.Y)); if (Up > 0.3f) K = FMath::Min(FMath::Max(K, 0.f) * 0.5f + FMath::Max(K, Up), 45.f); }
		Wake(x, y);
	}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Breach(const FVector& P, float R, float Depth)
{
	const float Sf = FMath::Clamp(Soft(P) * 1.6f, 0.35f, 1.f);
	if (!Press.Num()) return;
	const float Px = Size() / GN;
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = R * 2.3f / Px;
	const int32 x0 = FMath::Max(1, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 2, FMath::CeilToInt(u + r)), y0 = FMath::Max(1, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 2, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
	{
		const FVector2D Q(Org.X + (x + 0.5 - GN * 0.5) * Px, Org.Y + (y + 0.5 - GN * 0.5) * Px);
		const float d = float(FVector2D::Distance(Q, FVector2D(P.X, P.Y))) / (R * (1.f + 0.14f * Lumpy(Q.X * 0.5, Q.Y * 0.5)));
		float& K = Press[y * GN + x];
		const float Pit = d < 1.f ? -Depth * Sf * FMath::Pow(1.f - d * d, 0.8f) : 0.f;
		const float Rim = Depth * 0.42f * Sf * FMath::Exp(-FMath::Square((d - 1.22f) / 0.30f)) * (0.8f + 0.45f * Lumpy(Q.X, Q.Y));
		K = FMath::Clamp(FMath::Min(K, Pit) + (d > 0.9f ? Rim : 0.f), -160.f, 60.f);
		Wake(x, y);
	}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Gouge(const FVector& P, const FVector& Along, float Len, float Wd, float Depth)
{
	Depth *= FMath::Min(1.f, Soft(P) * 1.5f);
	if (!Press.Num() || Depth < 0.5f) return;
	const float Px = Size() / GN; const FVector2D A = FVector2D(Along.X, Along.Y).GetSafeNormal(), B(-A.Y, A.X);
	if (A.IsNearlyZero()) return;
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = (Len + Wd * 3.f) / Px;
	const int32 x0 = FMath::Max(0, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 1, FMath::CeilToInt(u + r)), y0 = FMath::Max(0, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 1, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
	{
		const FVector2D Q(Org.X + ((x + 0.5) / GN - 0.5) * Size(), Org.Y + ((y + 0.5) / GN - 0.5) * Size()), D = Q - FVector2D(P.X, P.Y);
		const float l = float(FVector2D::DotProduct(D, A)), w = float(FVector2D::DotProduct(D, B));
		float& K = Press[y * GN + x];
		const float In = FMath::Clamp(1.f - FMath::Abs(l) / Len, 0.f, 1.f), Vee = FMath::Max(0.f, 1.f - FMath::Abs(w) / Wd);      // a V, sharp at the bottom
		const float Want = -Depth * Vee * FMath::Min(1.f, In * 3.f);
		if (Vee > 0.f && In > 0.f) K = FMath::Min(K, Want);
		// spoil: torn lumps along both lips, most where the stroke ends
		const float Lip = FMath::Max(0.f, 1.f - FMath::Abs(FMath::Abs(w) - Wd * 1.5f) / (Wd * 0.9f)) * In + 1.6f * FMath::Max(0.f, 1.f - float(FVector2D(l + Len * 0.9f, w).Size()) / (Wd * 2.2f));
		const float Up = Depth * 0.55f * Lip * FMath::Max(0.f, 0.7f + 0.6f * Lumpy(Q.X, Q.Y));
		if (Vee <= 0.f && Up > 0.5f) K = FMath::Min(FMath::Max(K, K * 0.5f + Up), 30.f);      // spoil falls on whatever was there
		Wake(x, y);
	}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Boot(const FVector& P, float Yaw, float Side, float Depth)
{
	Depth *= Soft(P);
	if (!Press.Num() || Depth < 0.3f) return;
	const float Px = Size() / GN; const FVector2D A(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))), B(-A.Y, A.X);
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = 30.f / Px;
	const int32 x0 = FMath::Max(0, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 1, FMath::CeilToInt(u + r)), y0 = FMath::Max(0, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 1, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
	{
		const FVector2D Q(Org.X + ((x + 0.5) / GN - 0.5) * Size(), Org.Y + ((y + 0.5) / GN - 0.5) * Size()), D = Q - FVector2D(P.X, P.Y);
		const float l = float(FVector2D::DotProduct(D, A)), w = float(FVector2D::DotProduct(D, B)) - Side * 0.06f * l;
		const float Sole = FMath::Min(float(FVector2D((l - 7.f) / 1.25f, w).Size()) - 8.2f, float(FVector2D((l + 10.f) / 1.05f, w).Size()) - 6.4f);
		float& K = Press[y * GN + x];
		const float In = 1.f - FMath::SmoothStep(-2.f, 3.5f, Sole);
		if (In > 0.02f && -Depth * In < K) K = -Depth * In * (l < -1.5f && l > -4.5f ? 0.6f : 1.f);
		const float Up = Depth * 0.4f * FMath::SmoothStep(1.f, 4.f, Sole) * (1.f - FMath::SmoothStep(5.f, 11.f, Sole));
		if (K > -0.4f && Up > K) K = Up;
	}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Raise(const FVector& P, float R, float Up)
{
	if (!Press.Num() || Up < 0.02f) return;
	const float Px = Size() / GN;
	const float u = float((P.X - Org.X) / Size() + 0.5) * GN - 0.5f, v = float((P.Y - Org.Y) / Size() + 0.5) * GN - 0.5f, r = R / Px;
	const int32 x0 = FMath::Max(1, FMath::FloorToInt(u - r)), x1 = FMath::Min(GN - 2, FMath::CeilToInt(u + r)), y0 = FMath::Max(1, FMath::FloorToInt(v - r)), y1 = FMath::Min(GN - 2, FMath::CeilToInt(v + r));
	for (int32 y = y0; y <= y1; ++y)
		for (int32 x = x0; x <= x1; ++x)
		{
			const float D = FMath::Sqrt(FMath::Square(x - u) + FMath::Square(y - v)) / r;
			if (D >= 1.f) continue;
			// Lumps and cracks: it does not rise as one piece.
			const float Lump = 0.8f + 0.55f * Lumpy(Org.X + (x - GN * 0.5) * Px, Org.Y + (y - GN * 0.5) * Px);
			const float Crack = 1.f;
			float& A = Press[y * GN + x];
			A = FMath::Min(A + Up * FMath::Square(1.f - D * D) * Lump * Crack, 60.f);
			Wake(x, y);
		}
	const FIntRect Q(x0, y0, x1 + 1, y1 + 1);
	if (Dirty.Area() <= 0) Dirty = Q; else Dirty.Union(Q);
}

void AOWEarthWorld::Wake(int32 x, int32 y)
{
	if (InLoose.Num() != GN * GN) InLoose.Init(false, GN * GN);
	const int32 i = y * GN + x;
	if (!InLoose[i] && Loose.Num() < 260000) { InLoose[i] = true; Loose.Add(i); }
}

void AOWEarthWorld::Slump()
{
	const float Px = Size() / GN, Max = Px * 0.67f;   // tan 34 degrees
	TArray<int32> Now; Swap(Now, Loose);
	int32 Work = 0;
	for (int32 n = 0; n < Now.Num(); ++n)
	{
		const int32 i = Now[n];
		InLoose[i] = false;
		if (++Work > 26000) { Wake(i % GN, i / GN); continue; }
		const int32 x = i % GN, y = i / GN;
		if (x < 1 || y < 1 || x >= GN - 1 || y >= GN - 1) continue;
		const float H0 = Height[i] + Press[i];
		for (const FIntPoint& O : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
		{
			const int32 j = (y + O.Y) * GN + x + O.X;
			// Only what has been disturbed moves; the old surface is crusted.
			if (FMath::Abs(Press[i]) < 0.2f && FMath::Abs(Press[j]) < 0.2f) continue;
			const float Over = Height[i] + Press[i] - (Height[j] + Press[j]) - FMath::Max(Max, Height[i] - Height[j]);
			if (Over <= 0.4f) continue;
			const float Q = Over * 0.10f;
			Press[i] -= Q; Press[j] += Q;
			Wake(x, y); Wake(x + O.X, y + O.Y);
			const FIntRect B(x - 1, y - 1, x + 2, y + 2);
			if (Dirty.Area() <= 0) Dirty = B; else Dirty.Union(B);
			if (Over > 14.f && FMath::FRand() < 0.004f) Dust(FVector(Org.X + ((x + 0.5f) / GN - 0.5f) * Size(), Org.Y + ((y + 0.5f) / GN - 0.5f) * Size(), H0), FVector(0, 0, 15), 60.f, 0.12f);
		}
	}
}

void AOWEarthWorld::Dust(const FVector& P, const FVector& V, float Sz, float Thick)
{
	if (!Puffs.Num()) return;
	FPuff& Q = Puffs[PuffNext]; PuffNext = (PuffNext + 1) % Puffs.Num();
	Q.P = P; Q.V = V; Q.Max = Q.Life = FMath::FRandRange(1.6f, 4.2f); Q.Size = Sz * FMath::FRandRange(0.7f, 1.4f); Q.Thick = Thick * FMath::FRandRange(0.6f, 1.2f); Q.Spin = FMath::FRandRange(0.f, 360.f);
}

void AOWEarthWorld::TickDust(float Dt, const FVector& Eye, const FRotator& View)
{
	if (!PuffPool) return;
	const FVector Wind(70, 28, 6);
	const FQuat Face = FQuat(View) * FRotator(90, 0, 0).Quaternion();
	for (int32 i = 0; i < Puffs.Num(); ++i)
	{
		FPuff& Q = Puffs[i];
		if (Q.Life <= 0.f) { if (Q.Thick > 0.f) { Q.Thick = 0.f; PuffPool->UpdateInstanceTransform(i, GoneE, true, false, true); } continue; }
		Q.Life -= Dt;
		const float t = 1.f - Q.Life / Q.Max;
		Q.V = FMath::VInterpTo(Q.V, Wind * FMath::Min(1.f, t * 2.f), Dt, 1.1f);
		Q.P += Q.V * Dt;
		const float Sz = Q.Size * (0.8f + 3.6f * FMath::Sqrt(t)) / 100.f;
		PuffPool->UpdateInstanceTransform(i, FTransform(Face * FQuat(FVector::UpVector, FMath::DegreesToRadians(Q.Spin + t * 25.f)), Q.P, FVector(Sz)), true, false, true);
		PuffPool->SetCustomDataValue(i, 0, Q.Thick * 0.62f * FMath::Min(1.f, t * 2.5f) * FMath::Square(1.f - t) * FMath::Clamp(float(FVector::Dist(Q.P, Eye) - 60.f) / 160.f, 0.f, 1.f), false);
		PuffPool->SetCustomDataValue(i, 1, Q.Spin, false);
	}
	PuffPool->MarkRenderStateDirty();
}

void AOWEarthWorld::TickGround(const FVector& At, float Dt)
{
	const double Gt0 = FPlatformTime::Seconds(); ON_SCOPE_EXIT { GroundMs += FPlatformTime::Seconds() - Gt0; };
	Slump();
	if (!Patch) return;
	Shift(At);
	const FVector C(FMath::RoundToDouble(At.X / 16.0) * 16.0, FMath::RoundToDouble(At.Y / 16.0) * 16.0, 0);
	PatchAt = C; FocusAt = At;
	// the sheet lies near the height of the ground, for what is culled by distance
	// The sheets step along, but the ground they show stays where it is: the renderer must not think it moved, or one frame is smeared at every step.
	if (FVector::DistSquared2D(C, SheetAt) > FMath::Square(20000.0))      // re-seated only every couple of hundred metres
	{
		SheetAt = FVector(C.X, C.Y, FMath::GridSnap(H(C.X, C.Y), 100.f));
		for (auto& M : Sheets) { M->SetWorldLocation(SheetAt); M->ResetSceneVelocity(); }
		for (auto& D : SheetM) D->SetVectorParameterValue(TEXT("Anchor"), FLinearColor(SheetAt.X, SheetAt.Y, 0));
	}
	for (auto& D : SheetM) D->SetVectorParameterValue(TEXT("PatchC"), FLinearColor(C.X, C.Y, 0));
	if (Dirty.Area() <= 0) return;
	Send(DTex, Press, Dirty);
	Dirty = FIntRect(0, 0, 0, 0);
}

void AOWEarthWorld::BuildHollow(const FEarthHollow& C, int32 Index)
{
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	const int32 NU = 120, NV = 60;
	for (int32 v = 0; v <= NV; ++v)
		for (int32 u = 0; u <= NU; ++u)
		{
			const float A = 2 * PI * (u % NU) / NU, B = PI * v / NV;
			const FVector D(FMath::Sin(B) * FMath::Cos(A), FMath::Sin(B) * FMath::Sin(A), FMath::Cos(B));
			float Rg = 0, Am = 0.5f, Fr = 3.f;
			for (int32 o = 0; o < 5; ++o) { Rg += Am * (1.f - FMath::Abs(FMath::PerlinNoise3D(D * Fr + FVector(Index * 7.3f + o)))); Fr *= 2.1f; Am *= 0.5f; }
			FVector P = C.C + D * C.R * (0.93f + 0.16f * (Rg - 0.45f));
			const float Fl = C.Floor + 60.f * Fbm2(P.X / 500.f, P.Y / 500.f, 4) * (Index ? 1.f : FMath::SmoothStep(1500.f, 2100.f, float(FVector2D(P.X - C.C.X, (P.Y - C.C.Y) * 1.6f).Size())));
			P.Z = FMath::Max(P.Z, Fl);
			V.Add(P); UV.Add(FVector2D(u, v));
		}
	for (int32 v = 0; v < NV; ++v)
		for (int32 u = 0; u < NU; ++u) { const int32 a = v * (NU + 1) + u, b = a + 1, c = a + NU + 1, d = c + 1; T.Append({ a, c, b, b, c, d }); }
	N.Init(FVector::ZeroVector, V.Num());
	for (int32 i = 0; i < T.Num(); i += 3) { const FVector F = FVector::CrossProduct(V[T[i + 1]] - V[T[i]], V[T[i + 2]] - V[T[i]]); for (int32 k = 0; k < 3; ++k) N[T[i + k]] += F; }
	for (int32 i = 0; i < N.Num(); ++i) { N[i] = N[i].GetSafeNormal(); if (FVector::DotProduct(N[i], C.C - V[i]) < 0 && V[i].Z > C.Floor + 80.f) N[i] = -N[i]; if (V[i].Z <= C.Floor + 80.f && N[i].Z < 0) N[i] = -N[i]; }
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	M->SetMobility(EComponentMobility::Movable);
	M->SetupAttachment(RootComponent);
	M->RegisterComponent();
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->CreateMeshSection_LinearColor(0, V, T, N, UV, Col, Tan, false);
	M->SetMaterial(0, EMat(TEXT("M_ES_Soil_v5")));
	Keep.Add(M);
	for (int32 k = 0; k < 2; ++k)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		L->SetMobility(EComponentMobility::Movable);
		L->SetupAttachment(RootComponent);
		L->SetRelativeLocation(C.C + FVector((k ? 0.4f : -0.4f) * C.R.X, (k ? -0.2f : 0.3f) * C.R.Y, 0.2f * C.R.Z));
		L->SetIntensityUnits(ELightUnits::Unitless);
		L->SetIntensity(380000.f);
		L->SetAttenuationRadius(C.R.GetMax() * 1.5f);
		L->SetLightColor(C.Light);
		L->SetCastShadows(false);
		L->RegisterComponent();
		Keep.Add(L);
	}
}

void AOWEarthWorld::BuildShell()
{
	// Ship space: the face being pushed open ahead of the nose, then wide enough behind for the chase camera.
	const float P[][2] = { { 905, 20 }, { 890, 190 }, { 850, 340 }, { 740, 440 }, { 550, 500 }, { 100, 540 }, { -400, 560 }, { -800, 640 }, { -1300, 760 }, { -1900, 840 }, { -2600, 860 }, { -3100, 700 }, { -3300, 60 } };
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	const int32 NA = 96, Sub = 10, NP = UE_ARRAY_COUNT(P);
	int32 Rings = 0;
	for (int32 i = 0; i < NP - 1; ++i)
		for (int32 s = 0; s < Sub + (i == NP - 2); ++s, ++Rings)
		{
			const float t = float(s) / Sub, X = FMath::Lerp(P[i][0], P[i + 1][0], t), R = FMath::Lerp(P[i][1], P[i + 1][1], t);
			for (int32 k = 0; k <= NA; ++k)
			{
				const float A = 2 * PI * k / NA;
				const FVector D(0, FMath::Cos(A), FMath::Sin(A));
				V.Add(FVector(X, 0, 235) + D * R); N.Add((D + FVector(X > 900 ? 1.2f : X < -3000 ? -1.f : 0.f, 0, 0)).GetSafeNormal()); UV.Add(FVector2D(k, Rings));
			}
		}
	for (int32 r = 0; r < Rings - 1; ++r)
		for (int32 k = 0; k < NA; ++k) { const int32 a = r * (NA + 1) + k, c = a + NA + 1; T.Append({ a, a + 1, c, a + 1, c + 1, c }); }
	Shell = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	Shell->SetMobility(EComponentMobility::Movable);
	Shell->SetupAttachment(RootComponent);
	Shell->RegisterComponent();
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
	ShellMat = Mid(TEXT("M_ES_Shell_v6"));
	Shell->SetMaterial(0, ShellMat);
	Shell->SetCastShadow(false);
	Shell->SetBoundsScale(1.5f);
}

void AOWEarthWorld::EndPlay(const EEndPlayReason::Type Why) { Grid = nullptr; while (Next && !Next->bDone) FPlatformProcess::Sleep(0.005f); Super::EndPlay(Why); }

void AOWEarthWorld::BeginPlay()
{
	Grid = nullptr;
	Super::BeginPlay();
	FMarsLand::Get().Anchor(-12.9803, -60.7935, false);   // the floor of Coprates, under its walls: the Warren
	LoadData();
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) Sky.Add({ It->GetLightComponent(), It->GetLightComponent()->Intensity });
	HeaveRT = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Earth/Tex/RT_Heave.RT_Heave"));
	if (HeaveRT) UKismetRenderingLibrary::ClearRenderTarget2D(this, HeaveRT, FLinearColor::Black);
	Brush = Mid(TEXT("M_ES_Brush_v1"));
	auto Add = [&](const TCHAR* Nm, FVector C, FVector R, FLinearColor L) { FEarthHollow K; K.Name = Nm; K.C = C; K.R = R; K.Floor = C.Z - R.Z * 0.5f; K.Light = L; Hollows.Add(K); };
	BuildGround();
	Land = GetWorld()->SpawnActor<AOWMarsLand>();
	for (int32 i = 0; i < Hollows.Num(); ++i) BuildHollow(Hollows[i], i);
	BuildShell();
	auto Pool = [&](UStaticMesh* M, UMaterialInterface* Mt) { UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient); P->SetStaticMesh(M); if (Mt) P->SetMaterial(0, Mt); P->SetMobility(EComponentMobility::Movable); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetupAttachment(RootComponent); P->RegisterComponent(); Keep.Add(P); return P; };
	FRandomStream R(31);
	RockPools = { Pool(EMesh(TEXT("SM_ES_boulder")), nullptr), Pool(EMesh(TEXT("SM_ES_boulder2")), nullptr) };
	for (auto& K : RockPools) { K->SetCollisionProfileName(TEXT("BlockAllDynamic")); K->SetCollisionEnabled(ECollisionEnabled::QueryOnly); }
	auto Rot = [&]() { return FRotator(R.FRandRange(0, 360), R.FRandRange(0, 360), R.FRandRange(0, 360)); };
	for (int32 Try = 0; Try < 5000 && Rocks.Num() < 700; ++Try)   // in the soil
	{
		FEarthRock K;
		K.P = FVector(R.FRandRange(-11000, 11000), R.FRandRange(-11000, 11000), R.FRandRange(-12000, -900));
		K.R = FMath::Lerp(70.f, 380.f, FMath::Pow(R.FRand(), 2.f));
		if (K.P.Z > H(K.P.X, K.P.Y) - 900.f) continue;
		bool bIn = false; for (const FEarthHollow& C : Hollows) bIn |= ((K.P - C.C) / (C.R + FVector(K.R + 300.f))).SizeSquared() < 1.f;
		if (bIn) continue;
		K.Pool = Try % 2; K.Energy = 4.0 / 3.0 * PI * FMath::Pow(K.R / 100.0, 3.0) * Machine.BoulderEnergy;
		K.Inst = RockPools[K.Pool]->AddInstance(FTransform(Rot(), K.P, FVector(K.R / 50.f)), true);
		Rocks.Add(K);
	}
	UInstancedStaticMeshComponent* Roots = Pool(EMesh(TEXT("SM_ES_root")), EMat(TEXT("M_ES_Soil_v5")));
	for (int32 h = 0; h < Hollows.Num(); ++h)
		for (int32 i = 0; i < 90; ++i)
		{
			const float A = R.FRandRange(0, 2 * PI), Q = R.FRandRange(0.15f, 0.82f);
			const FVector P(Hollows[h].C.X + FMath::Cos(A) * Q * Hollows[h].R.X, Hollows[h].C.Y + FMath::Sin(A) * Q * Hollows[h].R.Y, Hollows[h].Floor);
			const float S = FMath::Lerp(0.2f, 3.6f, FMath::Pow(R.FRand(), 4.f));
			RockPools[i % 2]->AddInstance(FTransform(Rot(), P, FVector(S)), true);
			if (h == 0) { if (Q < 0.78f) RockPools[i % 2]->UpdateInstanceTransform(RockPools[i % 2]->GetInstanceCount() - 1, GoneE, true, false, true); }
			if (h == 3 && i < 60) Roots->AddInstance(FTransform(FRotator(0, A * 57, 0), FVector(P.X, P.Y, Hollows[h].C.Z + Hollows[h].R.Z * FMath::Sqrt(1 - Q * Q) * 0.93f), FVector(R.FRandRange(2.f, 5.f))), true);
		}
	BuildWarren();
	Wires();
	PuffPool = Pool(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")), (DustM = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mars/Mat/M_MARS_Dust_v3.M_MARS_Dust_v3")), this)));
	PuffPool->NumCustomDataFloats = 2;
	PuffPool->SetCastShadow(false);
	Puffs.SetNum(700);
	{ TArray<FTransform> X; X.Init(GoneE, Puffs.Num()); PuffPool->AddInstances(X, false, true); }
	for (int32 k = 0; k < 2; ++k)
	{
		FeltMat[k] = Mid(TEXT("M_ES_Felt_v3"));
		FeltMat[k]->SetVectorParameterValue(TEXT("Color"), k ? FLinearColor(0.8f, 0.42f, 0.12f) : FLinearColor(0.06f, 0.9f, 0.75f));
		Felt[k] = Pool(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")), FeltMat[k]);
		Felt[k]->SetCastShadow(false);
	}
}

void AOWEarthWorld::HideRock(int32 i) { Rocks[i].bGone = true; RockPools[Rocks[i].Pool]->UpdateInstanceTransform(Rocks[i].Inst, GoneE, true, true, true); }

void AOWEarthWorld::Take(FEarthSalvage& S) { S.bGone = true; if (S.Mesh) S.Mesh->SetVisibility(false, true); }

bool AOWEarthWorld::NearCounter(const FVector& P) const { return FVector::Dist2D(P, Home() + FVector(-450, -520, 0)) < 260.f && FMath::Abs(P.Z - Home().Z) < 300.f; }

float AOWEarthWorld::Surface(const FVector& P) const
{
	const float F = FloorAt(P + FVector(0, 0, 60));
	return F < -1e5f ? F : HollowAt(P + FVector(0, 0, 120)) == INDEX_NONE ? F + Dep(P.X, P.Y) : F;
}

FVector AOWEarthWorld::Push(FVector P, float R, bool bHollowOnly) const
{
	if (!bHollowOnly) if (Land) for (const AOWMarsLand::FStone& S : Land->Stones) { FVector2D O(P.X - S.P.X, P.Y - S.P.Y); if (O.SizeSquared() < FMath::Square(S.R + R) && FMath::Abs(P.Z - S.P.Z) < S.R + 150.f) { O = O.GetSafeNormal() * (S.R + R); P.X = S.P.X + O.X; P.Y = S.P.Y + O.Y; } }
	const int32 h = HollowAt(P + FVector(0, 0, 120));
	if (h == INDEX_NONE) return P;
	const FEarthHollow& C = Hollows[h];
	// Stay off the wall: on the floor the hollow is an ellipse.
	const float Fz = FMath::Sqrt(FMath::Max(0.1f, 1.f - FMath::Square((C.Floor - C.C.Z) / C.R.Z))) * 0.9f;
	FVector2D E((P.X - C.C.X) / (C.R.X * Fz), (P.Y - C.C.Y) / (C.R.Y * Fz));
	if (E.Size() > 1.0) { E.Normalize(); P.X = C.C.X + E.X * C.R.X * Fz; P.Y = C.C.Y + E.Y * C.R.Y * Fz; }
	if (h || bHollowOnly) return P;
	for (int32 k = 0; k < 9; ++k)   // the mound houses, where earthship_cabin.py puts them
	{
		const float A = 0.62f + (2 * PI - 1.24f) * k / 8, Rr = 1550.f + 220.f * (k % 2);
		const FVector2D H0(Home().X + Rr * FMath::Cos(A), Home().Y - Rr * FMath::Sin(A) * 0.86f);
		FVector2D O = FVector2D(P.X, P.Y) - H0;
		if (O.Size() < 330.f + R) { O = O.GetSafeNormal() * (330.f + R); P.X = H0.X + O.X; P.Y = H0.Y + O.Y; }
	}
	return P;
}

UMaterialInstanceDynamic* AOWEarthWorld::XMat(bool bWire, FLinearColor C, float Range, float Base)
{
	UMaterialInstanceDynamic* M = Mid(bWire ? TEXT("M_ES_XWire_v3") : TEXT("M_ES_XPoint_v2"));
	M->SetVectorParameterValue(TEXT("Color"), C);
	M->SetScalarParameterValue(TEXT("Range"), Range);
	M->SetScalarParameterValue(TEXT("Base"), Base);
	M->SetScalarParameterValue(TEXT("Stale"), 0.f);   // the glass is live
	XMats.Add(M);
	return M;
}

UStaticMeshComponent* AOWEarthWorld::Ghost(UStaticMeshComponent* Of, FLinearColor C, float Range, bool bOwn)
{
	UStaticMeshComponent* G = NewObject<UStaticMeshComponent>(Of->GetOwner(), NAME_None, RF_Transient);
	G->SetStaticMesh(Of->GetStaticMesh());
	UMaterialInstanceDynamic* M = XMat(true, C, Range, 0.4f);
	if (bOwn) { XMats.Remove(M); M->SetScalarParameterValue(TEXT("Stale"), 0.f); Owns.Add(M); }   // its own limbs it simply feels
	G->SetBoundsScale(1.6f);
	for (int32 i = 0; i < G->GetNumMaterials(); ++i) G->SetMaterial(i, M);
	G->bDisallowNanite = true;   // lines need real triangles
	G->SetMobility(EComponentMobility::Movable);
	G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	G->SetCastShadow(false);
	G->SetTranslucentSortPriority(10);
	G->SetupAttachment(Of);
	G->RegisterComponent();
	Keep.Add(G);
	return G;
}

void AOWEarthWorld::BuildWarren()
{
	auto Put = [&](const TCHAR* N, FVector At, FRotator R, float S) { UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient); C->SetStaticMesh(EMesh(N)); C->SetMobility(EComponentMobility::Movable); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetupAttachment(RootComponent); C->SetRelativeLocationAndRotation(At, R); C->SetRelativeScale3D(FVector(S)); C->RegisterComponent(); Keep.Add(C); return C; };
	auto Hard = [](UStaticMeshComponent* K) { K->SetCollisionProfileName(TEXT("BlockAllDynamic")); K->SetCollisionEnabled(ECollisionEnabled::QueryOnly); return K; };
	// What the old world left, up top: in clutches, as if people had once stopped there.
	FRandomStream R(64);
	const TCHAR* Names[] = { TEXT("Battery"), TEXT("Canister"), TEXT("Radio"), TEXT("Gear wheel") };
	for (int32 c = 0; c < 14; ++c)
	{
		const FVector2D Q(R.FRandRange(-9500, 9500), R.FRandRange(-9500, 9500));
		for (int32 i = 0, n = R.RandRange(3, 6); i < n; ++i)
		{
			const FVector2D P = Q + FVector2D(R.FRandRange(-450, 450), R.FRandRange(-450, 450));
			FEarthSalvage S; const int32 k = R.RandHelper(4);
			S.P = FVector(P.X, P.Y, H(P.X, P.Y)); S.What = Names[k];
			S.Mesh = Put(*FString::Printf(TEXT("SM_ES_salv%d"), k), S.P + FVector(0, 0, k == 3 ? -4 : -7), FRotator(R.FRandRange(-16, 16), R.FRandRange(0, 360), R.FRandRange(-22, 22)), 1.f);
			Hard(S.Mesh);
			Ghost(S.Mesh, FLinearColor(1.4f, 0.55f, 0.08f), 9000.f);
			if (S.Mesh->GetStaticMesh()) S.Tall = S.Mesh->GetStaticMesh()->GetBounds().BoxExtent.Z * 2.f;
			Salvage.Add(S);
		}
	}
}

void AOWEarthWorld::Wires()
{
	auto PM = [&](UMaterialInterface* Mt) { UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient); M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent); M->RegisterComponent(); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->SetCastShadow(false); M->SetTranslucentSortPriority(10); M->SetMaterial(0, Mt); Keep.Add(M); return M; };
	auto Pts = [&](FLinearColor C, float Range) { UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient); P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))); P->SetMaterial(0, XMat(false, C, Range, 1.f)); P->SetMobility(EComponentMobility::Movable); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetCastShadow(false); P->SetTranslucentSortPriority(11); P->SetupAttachment(RootComponent); P->RegisterComponent(); Keep.Add(P); return P; };
	TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	const int32 G = 110;   // the ground from below: a net
	for (int32 y = 0; y <= G; ++y) for (int32 x = 0; x <= G; ++x) { const float X = (x / float(G) - 0.5f) * 30000.f, Y = (y / float(G) - 0.5f) * 30000.f; V.Add(FVector(X, Y, H(X, Y))); }
	for (int32 y = 0; y < G; ++y) for (int32 x = 0; x < G; ++x) { const int32 a = y * (G + 1) + x, c = a + G + 1; T.Append({ a, c, a + 1, a + 1, c, c + 1 }); }
	N.Init(FVector::UpVector, V.Num()); UV.Init(FVector2D::ZeroVector, V.Num());
	UMaterialInterface* GM = XMat(true, FLinearColor(0.02f, 0.32f, 0.26f), 3000.f, 0.3f);
	PM(GM)->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
	UInstancedStaticMeshComponent* GP = Pts(FLinearColor(0.05f, 0.7f, 0.55f), 3200.f);
	TArray<FTransform> X; for (const FVector& P : V) X.Add(FTransform(FQuat::Identity, P, FVector(0.07f))); GP->AddInstances(X, false, true);
	for (int32 h = 0; h < Hollows.Num(); ++h)
	{
		V.Reset(); T.Reset(); X.Reset();
		const int32 NU = 40, NV = 20;
		for (int32 v = 0; v <= NV; ++v) for (int32 u = 0; u <= NU; ++u)
		{
			const float A = 2 * PI * (u % NU) / NU, B = PI * v / NV;
			FVector P = Hollows[h].C + FVector(FMath::Sin(B) * FMath::Cos(A), FMath::Sin(B) * FMath::Sin(A), FMath::Cos(B)) * Hollows[h].R;
			P.Z = FMath::Max(P.Z, double(Hollows[h].Floor)); V.Add(P); X.Add(FTransform(FQuat::Identity, P, FVector(0.10f)));
		}
		for (int32 v = 0; v < NV; ++v) for (int32 u = 0; u < NU; ++u) { const int32 a = v * (NU + 1) + u, c = a + NU + 1; T.Append({ a, a + 1, c, a + 1, c + 1, c }); }
		N.Init(FVector::UpVector, V.Num()); UV.Init(FVector2D::ZeroVector, V.Num());
		const FLinearColor Cl = h ? FLinearColor(0.05f, 0.85f, 0.65f) : FLinearColor(1.f, 0.6f, 0.2f);
		PM(XMat(true, Cl * 0.5f, 6500.f, 0.4f))->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tg, false);
		Pts(Cl, 7000.f)->AddInstances(X, false, true);
	}
	UInstancedStaticMeshComponent* RW = Pts(FLinearColor::White, 1.f);
	RW->SetStaticMesh(EMesh(TEXT("SM_ES_clod"))); RW->SetMaterial(0, XMat(true, FLinearColor(0.26f, 0.22f, 0.17f), 2600.f, 0.35f));
	X.Reset(); for (const FEarthRock& K : Rocks) X.Add(FTransform(FRotator(K.P.X, K.P.Y, 0), K.P, FVector(K.R / 50.f))); RW->AddInstances(X, false, true);
	Grain = Pts(FLinearColor(0.10f, 0.45f, 0.38f), 1500.f);   // the earth itself: grains that stream past, so you feel yourself move
	if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(Grain->GetMaterial(0))) { XMats.Remove(M); M->SetScalarParameterValue(TEXT("Stale"), 0.f); M->SetScalarParameterValue(TEXT("MaxR"), 1300.f); Owns.Add(M); }
	X.Init(FTransform(FQuat::Identity, FVector(0, 0, -900000), FVector(0.012f)), 1500); Grain->AddInstances(X, false, true);
}

void AOWEarthWorld::Heave(const FVector& At, float Amount, float Radius, float Dt)
{
	HeaveT += Dt;
	if (!HeaveRT || HeaveT < 0.033f) return;
	UCanvas* C = nullptr; FVector2D Sz; FDrawToRenderTargetContext X;
	UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, HeaveRT, C, Sz, X);
	if (C)
	{
		// It settles slowly; a ridge stays behind for a while.
		FCanvasTileItem Fade(FVector2D::ZeroVector, Sz, FLinearColor(0, 0, 0, FMath::Max(0.005f, HeaveT * 0.045f)));
		Fade.BlendMode = SE_BLEND_Translucent;
		C->DrawItem(Fade);
		if (Amount > 0.01f)
		{
			Brush->SetScalarParameterValue(TEXT("Amp"), FMath::Min(0.10f, Amount * HeaveT * 1.6f));
			const FVector2D P = (FVector2D(At.X - Org.X, At.Y - Org.Y) / Size() + FVector2D(0.5)) * Sz;
			const FVector2D R = FVector2D(Radius / Size()) * Sz;
			C->K2_DrawMaterial(Brush, P - R, R * 2, FVector2D::ZeroVector);
		}
	}
	UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, X);
	HeaveT = 0.f;
}

void AOWEarthWorld::Envelope(const FTransform& Ship, bool bShow)
{
	Shell->SetVisibility(bShow);
	if (!bShow) return;
	Shell->SetWorldTransform(FTransform(Ship.GetRotation(), Ship.GetLocation()));
	const FVector P = Ship.GetLocation();
	int32 B = 0; float BD = 1e12f;
	for (int32 i = 0; i < Hollows.Num(); ++i) { const float D = FVector::Dist(P, Hollows[i].C) - Hollows[i].R.GetMax(); if (D < BD) { BD = D; B = i; } }
	auto V = [](const FVector& Q) { return FLinearColor(Q.X, Q.Y, Q.Z, 0.f); };
	ShellMat->SetVectorParameterValue(TEXT("CavC"), Hollows.Num() ? V(Hollows[B].C) : FLinearColor(0, 0, -1e7f));
	ShellMat->SetVectorParameterValue(TEXT("CavR"), Hollows.Num() ? V(Hollows[B].R * 0.97f) : FLinearColor(1, 1, 1));
	ShellMat->SetScalarParameterValue(TEXT("CavFloor"), Hollows.Num() ? Hollows[B].Floor - 40.f : -1e7f);
	ShellMat->SetVectorParameterValue(TEXT("ShipC"), V(Ship.TransformPosition(FVector(150, 0, 235))));
	ShellMat->SetScalarParameterValue(TEXT("SurfZ"), H(P.X, P.Y) - 25.f);
	const FString& L = LayerAt(P).Name;
	ShellMat->SetVectorParameterValue(TEXT("Tint"), L == TEXT("Topsoil") ? FLinearColor(0.30f, 0.255f, 0.21f) : L == TEXT("Clay") ? FLinearColor(0.27f, 0.215f, 0.175f) : L == TEXT("Gravel") ? FLinearColor(0.24f, 0.22f, 0.20f) : FLinearColor(0.19f, 0.19f, 0.21f));
}

void AOWEarthWorld::Inside(const FTransform& Ship, bool b)
{
	UMaterialParameterCollection* C = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Earth/Mat/MPC_Earth.MPC_Earth"));
	if (!C) return;
	const FVector P = Ship.TransformPosition(FVector(-42, 0, 248)), X = Ship.GetUnitAxis(EAxis::X);
	UKismetMaterialLibrary::SetVectorParameterValue(this, C, TEXT("ShipC"), FLinearColor(P.X, P.Y, P.Z));
	UKismetMaterialLibrary::SetVectorParameterValue(this, C, TEXT("ShipX"), FLinearColor(X.X, X.Y, X.Z));
	UKismetMaterialLibrary::SetScalarParameterValue(this, C, TEXT("Inside"), b ? 1.f : 0.f);
}

void AOWEarthWorld::SetSense(const FTransform& Now, const FTransform& Then, float Age, float MaxR)
{
	const FMatrix M = FQuatRotationMatrix(Now.GetRotation() * Then.GetRotation().Inverse());   // row vectors
	auto V = [](const FVector& Q) { return FLinearColor(Q.X, Q.Y, Q.Z, 0.f); };
	const FLinearColor X(M.M[0][0], M.M[1][0], M.M[2][0]), Y(M.M[0][1], M.M[1][1], M.M[2][1]), Z(M.M[0][2], M.M[1][2], M.M[2][2]);
	auto Set = [&](UMaterialInstanceDynamic* K)
	{
		K->SetVectorParameterValue(TEXT("PingP"), V(Then.GetLocation())); K->SetVectorParameterValue(TEXT("NowP"), V(Now.GetLocation()));
		K->SetVectorParameterValue(TEXT("RX"), X); K->SetVectorParameterValue(TEXT("RY"), Y); K->SetVectorParameterValue(TEXT("RZ"), Z);
	};
	for (UMaterialInstanceDynamic* K : XMats) { Set(K); K->SetScalarParameterValue(TEXT("Age"), Age); K->SetScalarParameterValue(TEXT("MaxR"), MaxR); }
	for (auto& K : FeltMat) if (K) { Set(K); K->SetScalarParameterValue(TEXT("Stale"), 1.f); }
}

void AOWEarthWorld::Bury(const FVector& C, float R0, float R1, const FTransform& Ship)
{
	const FIntVector K(FMath::FloorToInt(C.X / 1500.f), FMath::FloorToInt(C.Y / 1500.f), FMath::FloorToInt(C.Z / 1500.f));
	if (BuriedAt.Contains(K)) return;
	BuriedAt.Add(K);
	FRandomStream R(GetTypeHash(K));
	const TCHAR* Names[] = { TEXT("Battery"), TEXT("Canister"), TEXT("Radio"), TEXT("Gear wheel") };
	for (int32 i = 0, n = 0; i < 60 && n < 6; ++i)
	{
		const FVector D = R.VRand(), P = C + FVector(D.X, D.Y, D.Z * 0.35f).GetSafeNormal() * R.FRandRange(R0, R1);
		const FVector L = Ship.InverseTransformPosition(P);
		if (L.X > -640.f && L.X < 900.f && FVector2D(L.Y, L.Z - 240.f).Size() < 420.f) continue;
		if (H(P.X, P.Y) - P.Z < 450.f || !Solid(P) || HollowAt(P + FVector(0, 0, 300)) != INDEX_NONE) continue;
		FEarthSalvage S; const int32 k = R.RandHelper(4);
		S.P = P; S.What = Names[k]; S.bBuried = true;
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		M->SetStaticMesh(EMesh(*FString::Printf(TEXT("SM_ES_salv%d"), k))); M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent);
		M->SetRelativeLocationAndRotation(P, FRotator(R.FRandRange(-30, 30), R.FRandRange(0, 360), R.FRandRange(-30, 30))); M->RegisterComponent(); Keep.Add(M);
		M->SetCollisionProfileName(TEXT("BlockAllDynamic")); M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		S.Mesh = M;
		Ghost(M, FLinearColor(1.4f, 0.55f, 0.08f), 9000.f);
		if (M->GetStaticMesh()) S.Tall = M->GetStaticMesh()->GetBounds().BoxExtent.Z * 2.f;
		Salvage.Add(S); ++n;
	}
}

void AOWEarthWorld::Feel(const FVector& From, float Range, bool bFine)
{
	for (auto& F : Felt) F->ClearInstances();
	FeltT = 0.f; FeltFrom = From;
	TArray<int32> Near;
	for (int32 i = 0; i < Rocks.Num(); ++i) if (!Rocks[i].bGone && FVector::Dist(Rocks[i].P, From) < Range + Rocks[i].R) Near.Add(i);
	const bool bStart = Solid(From);
	TArray<FTransform> Out[2];
	const int32 Rays = bFine ? 5200 : 1500;
	for (int32 r = 0; r < Rays; ++r)
	{
		const float Z = 1.f - 2.f * (r + 0.5f) / Rays, A = r * 2.399963f, Q = FMath::Sqrt(1.f - Z * Z);
		const FVector D(Q * FMath::Cos(A), Q * FMath::Sin(A), Z);
		for (float t = 250.f; t < Range; t += 70.f)
		{
			const FVector P = From + D * t;
			int32 Kind = -1;
			for (const int32 i : Near) if (FVector::DistSquared(Rocks[i].P, P) < FMath::Square(Rocks[i].R)) { Kind = 1; break; }
			if (Kind < 0 && Solid(P) != bStart) Kind = 0;
			if (Kind < 0) continue;
			Out[Kind].Add(FTransform(FQuat::Identity, P, FVector(0.012f + t * (Kind ? 0.9e-5f : 1.2e-5f))));
			break;
		}
	}
	for (int32 k = 0; k < 2; ++k) { Felt[k]->AddInstances(Out[k], false, true); FeltMat[k]->SetVectorParameterValue(TEXT("Org"), FLinearColor(From.X, From.Y, From.Z)); }
}

void AOWEarthWorld::TickWorld(float Dt, const FVector& Eye, bool bUnder)
{
	if (FeltT >= 0.f)
	{
		FeltT += Dt;
		for (auto& M : FeltMat) { M->SetScalarParameterValue(TEXT("Front"), FeltT * 4200.f); M->SetScalarParameterValue(TEXT("Fade"), FMath::Clamp((16.f - FeltT) / 6.f, 0.f, 1.f)); }
	}
	Sweep = FMath::Fmod(Sweep + Dt * 2600.f, 11000.f);
	for (UMaterialInstanceDynamic* M : XMats) M->SetVectorParameterValue(TEXT("Org"), FLinearColor(Eye.X, Eye.Y, Eye.Z));
	for (UMaterialInstanceDynamic* M : Owns) M->SetVectorParameterValue(TEXT("Org"), FLinearColor(Eye.X, Eye.Y, Eye.Z));
	if (Grain && bUnder)
	{
		// One cell of scattered grains, repeated endlessly: each grain is wrapped into the box round the eye.
		const float B = 2600.f;
		const int32 n = Grain->GetInstanceCount();
		for (int32 i = 0; i < n; ++i)
		{
			const FVector S(FMath::Frac(i * 0.7548777f) * B, FMath::Frac(i * 0.5698403f) * B, FMath::Frac(i * 0.8191725f) * B);
			const FVector Q(FMath::Wrap(float(S.X - FMath::Fmod(Eye.X, double(B))), -B * 0.5f, B * 0.5f), FMath::Wrap(float(S.Y - FMath::Fmod(Eye.Y, double(B))), -B * 0.5f, B * 0.5f), FMath::Wrap(float(S.Z - FMath::Fmod(Eye.Z, double(B))), -B * 0.5f, B * 0.5f));
			const FVector P = Eye + Q;
			Grain->UpdateInstanceTransform(i, FTransform(FQuat::Identity, P, FVector(Solid(P) ? 0.014f + 0.010f * (i % 3) : 0.0001f)), true, false, true);
		}
		Grain->MarkRenderStateDirty();
	}
	if (Land) Land->Run(Dt, Eye, bUnder, Day, this);
	if (bUnder != bWasUnder) { bWasUnder = bUnder; for (TObjectIterator<USceneComponent> It; It; ++It) if (It->GetWorld() == GetWorld() && (It->IsA<USkyAtmosphereComponent>())) It->SetVisibility(!bUnder); if (Land) Land->Show(!bUnder); }
	Day = FMath::FInterpTo(Day, bUnder ? 0.f : 1.f, Dt, 2.5f);
	for (auto& S : Sky) if (S.Key.IsValid()) S.Key->SetIntensity(S.Value * Day * (Land ? Land->SunUp * (1.f - 0.80f * Land->DustIn) : 1.f));
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It) It->GetLightComponent()->SetIntensity(FMath::Lerp(0.02f, Land ? 1.7f : 1.f, Day));
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		It->GetComponent()->SetFogInscatteringColor(FMath::Lerp(FLinearColor(0.004f, 0.0026f, 0.0015f), Land ? Land->Fog : FLinearColor(0.30f, 0.27f, 0.23f), Day));
		It->GetComponent()->SetFogDensity(FMath::Lerp(0.05f, Land ? Land->FogThick : 0.014f, Day));
		It->GetComponent()->SetFogHeightFalloff(Land ? FMath::Lerp(0.06f, 0.0045f, Day) : 0.06f);
		if (Land) { It->GetComponent()->SetDirectionalInscatteringColor(FLinearColor(1.f, 0.78f, 0.52f) * (0.55f * Day * Land->SunUp)); It->GetComponent()->SetDirectionalInscatteringExponent(6.f); It->GetComponent()->SetDirectionalInscatteringStartDistance(3000.f); }
		It->SetActorLocation(FVector(0, 0, FMath::Lerp(Eye.Z, double(H(Eye.X, Eye.Y)), double(Day))));
	}
}

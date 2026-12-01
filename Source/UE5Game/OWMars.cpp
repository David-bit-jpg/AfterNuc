#include "OWMars.h"
#include "Async/Async.h"
#include "Async/MappedFileHandle.h"
#include "Async/ParallelFor.h"
#include "Camera/CameraTypes.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/UObjectIterator.h"
#include "CanvasItem.h"
#include "Engine/Engine.h"

namespace
{
	const TCHAR* Store = TEXT("C:/MarsData/pyr/");
	constexpr double RM = 3396190.0;   // what the data's degrees are counted on, metres
	constexpr int32 TF = 4, TN = 64 * TF + 5;   // texels along a piece: 257 and two spare all round
	UMaterialInterface* MMat(const TCHAR* S) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Mars/Mat/%s.%s"), S, S)); }
	/** Shallow is warm and pale, deep is blue and then violet. */
	FLinearColor DeepColour(float M)
	{
		const float t = FMath::Clamp(FMath::Sqrt(M / 10400.f), 0.f, 1.f) * 3.f;
		const FLinearColor K[4] = { FLinearColor(0.95f, 0.72f, 0.36f), FLinearColor(0.62f, 0.26f, 0.12f), FLinearColor(0.14f, 0.36f, 0.50f), FLinearColor(0.30f, 0.12f, 0.52f) };
		const int32 i = FMath::Min(2, int32(t)); return FMath::Lerp(K[i], K[i + 1], t - i);
	}
	FLinearColor Warmth(float K)
	{
		const float t = FMath::Clamp((K - 145.f) / 110.f, 0.f, 1.f) * 4.f; const FLinearColor C[5] = { FLinearColor(0.20f, 0.10f, 0.40f), FLinearColor(0.08f, 0.22f, 0.52f), FLinearColor(0.10f, 0.42f, 0.42f), FLinearColor(0.75f, 0.46f, 0.12f), FLinearColor(0.62f, 0.10f, 0.04f) };
		const int32 i = FMath::Min(3, int32(t)); return FMath::Lerp(C[i], C[i + 1], t - i);
	}
	const TCHAR* Season(float Ls) { static const TCHAR* S[] = { TEXT("北春  南秋"), TEXT("北夏  南冬"), TEXT("北秋  南春"), TEXT("北冬  南夏") }; return S[int32(FMath::Fmod(Ls + 360.f, 360.f) / 90.f) % 4]; }
	float Hash(int32 x, int32 y, int32 z) { uint32 h = uint32(x) * 374761393u + uint32(y) * 668265263u + uint32(z) * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return float((h ^ (h >> 16)) & 0xffffff) / float(0xffffff); }
	float Noise(const FVector& P)
	{
		const int32 x = FMath::FloorToInt(P.X), y = FMath::FloorToInt(P.Y), z = FMath::FloorToInt(P.Z);
		auto S = [](double t) { return float(t * t * t * (t * (t * 6 - 15) + 10)); };
		const float u = S(P.X - x), v = S(P.Y - y), w = S(P.Z - z);
		auto L = [&](int32 b, int32 c) { return FMath::Lerp(Hash(x, y + b, z + c), Hash(x + 1, y + b, z + c), u); };
		return FMath::Lerp(FMath::Lerp(L(0, 0), L(1, 0), v), FMath::Lerp(L(0, 1), L(1, 1), v), w) * 2.f - 1.f;
	}
}

// ---- the data --------------------------------------------------------------------------------------------------------------

bool FMarsPyramid::Load(const FString& Name, int32 InBytes)
{
	Bytes = InBytes;
	FString S; TArray<TSharedPtr<FJsonValue>> J;
	if (!FFileHelper::LoadFileToString(S, *(FString(Store) + Name + TEXT(".json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), J)) return false;
	IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
	for (int32 i = 0; i < J.Num(); ++i)
	{
		const TArray<TSharedPtr<FJsonValue>>& A = J[i]->AsArray();
		FLevel Q; Q.W = A[0]->AsNumber(); Q.H = A[1]->AsNumber(); Q.BW = A[2]->AsNumber(); Q.BH = A[3]->AsNumber();
		FOpenMappedResult R = PF.OpenMappedEx(*FString::Printf(TEXT("%s%s_%d.bin"), Store, *Name, i));
		if (R.HasError()) return false;
		Q.File = TSharedPtr<IMappedFileHandle>(R.StealValue().Release());
		Q.Region = TSharedPtr<IMappedFileRegion>(Q.File->MapRegion());
		if (!Q.Region) return false;
		Q.P = Q.Region->GetMappedPtr();
		L.Add(Q);
	}
	return L.Num() > 0;
}

const uint8* FMarsPyramid::Texel(int32 Lv, int64 X, int64 Y) const
{
	const FLevel& Q = L[Lv];
	X %= Q.W; if (X < 0) X += Q.W;
	Y = FMath::Clamp<int64>(Y, 0, Q.H - 1);
	return Q.P + ((Y >> 8) * Q.BW + (X >> 8)) * 65536 * Bytes + (((Y & 255) << 8) + (X & 255)) * Bytes;
}

float FMarsPyramid::Height(int32 Lv, double Lat, double Lon) const
{
	const FLevel& Q = L[Lv];
	const double x = (Lon / (2 * UE_DOUBLE_PI) + 0.5) * Q.W - 0.5, y = (0.5 - Lat / UE_DOUBLE_PI) * Q.H - 0.5;
	const int64 xi = FMath::FloorToInt64(x), yi = FMath::FloorToInt64(y);
	const float u = x - xi, v = y - yi;
	// Four by four points, smooth through them: no facets, however near one comes.
	auto W = [](float t, float* w) { w[0] = t * (-0.5f + t * (1.f - 0.5f * t)); w[1] = 1.f + t * t * (-2.5f + 1.5f * t); w[2] = t * (0.5f + t * (2.f - 1.5f * t)); w[3] = t * t * (-0.5f + 0.5f * t); };
	float a[4], b[4], s = 0.f; W(u, a); W(v, b);
	for (int32 j = 0; j < 4; ++j) { float r = 0.f; for (int32 i = 0; i < 4; ++i) r += a[i] * *reinterpret_cast<const int16*>(Texel(Lv, xi - 1 + i, yi - 1 + j)); s += b[j] * r; }
	return s;
}

FVector3f FMarsPyramid::Colour(int32 Lv, double Lat, double Lon) const
{
	const FLevel& Q = L[Lv];
	const double x = (Lon / (2 * UE_DOUBLE_PI) + 0.5) * Q.W - 0.5, y = (0.5 - Lat / UE_DOUBLE_PI) * Q.H - 0.5;
	const int64 xi = FMath::FloorToInt64(x), yi = FMath::FloorToInt64(y);
	const float u = x - xi, v = y - yi;
	auto G = [&](int64 i, int64 j) { const uint8* P = Texel(Lv, xi + i, yi + j); return FVector3f(P[0], P[1], P[2]); };
	return (G(0, 0) * (1 - u) + G(1, 0) * u) * (1 - v) + (G(0, 1) * (1 - u) + G(1, 1) * u) * v;
}

int32 FMarsPyramid::LevelFor(double M, double Finest) const { return FMath::Clamp(FMath::FloorToInt(FMath::Log2(FMath::Max(1.0, M / Finest)) + 0.35), 0, L.Num() - 1); }

// ---- the sphere ------------------------------------------------------------------------------------------------------------

FVector AOWMars::CubeDir(int32 F, double U, double V)
{
	// Evened out, so that the pieces near a cube's corners are not squeezed.
	const double u = FMath::Tan(U * UE_DOUBLE_PI / 4), v = FMath::Tan(V * UE_DOUBLE_PI / 4);
	switch (F)
	{
	case 0: return FVector(1, u, v).GetSafeNormal();
	case 1: return FVector(-1, -u, v).GetSafeNormal();
	case 2: return FVector(-u, 1, v).GetSafeNormal();
	case 3: return FVector(u, -1, v).GetSafeNormal();
	case 4: return FVector(-v, u, 1).GetSafeNormal();
	default: return FVector(v, u, -1).GetSafeNormal();
	}
}

// Seen from outside, north up, east is to the right: in this engine's left-handed space that needs the minus.
FVector AOWMars::Dir(double La, double Lo) { return FVector(FMath::Cos(La) * FMath::Cos(Lo), -FMath::Cos(La) * FMath::Sin(Lo), FMath::Sin(La)); }
void AOWMars::LatLon(const FVector& D, double& La, double& Lo) { La = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0)); Lo = FMath::Atan2(-D.Y, D.X); }

float AOWMars::HeightAt(double La, double Lo, double M) const
{
	if (!bData) return 0.f;
	return Hgt.Height(Hgt.LevelFor(M, 200.0), La, Lo);
}

FVector AOWMars::Ground(const FVector& D, double Up) const
{
	double La, Lo; LatLon(D, La, Lo);
	return GetActorLocation() + D * (Radius + (HeightAt(La, Lo, 400) / 1000.0 * Exag + Up) * Km);
}

AOWMars::AOWMars()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AOWMars::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(FVector(0, 0, 3000000.0));
}

void AOWMars::EndPlay(const EEndPlayReason::Type Why)
{
	const double T0 = FPlatformTime::Seconds();
	while (Busy->GetValue() > 0 && FPlatformTime::Seconds() - T0 < 5.0) FPlatformProcess::Sleep(0.005f);
	Super::EndPlay(Why);
}

void AOWMars::LoadMap()
{
	if (bReady) return;
	bReady = true;
	bData = Hgt.Load(TEXT("h"), 2) && Clr.Load(TEXT("c"), 3);
	if (!bData) { UE_LOG(LogTemp, Warning, TEXT("Mars data missing in %s"), Store); return; }
	FString S; TSharedPtr<FJsonObject> J;
	if (FFileHelper::LoadFileToString(S, *(FPaths::ProjectDir() / TEXT("Data/mars_prov.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), J) && J)
	{
		for (const auto& V : J->GetArrayField(TEXT("big"))) { const auto& A = V->AsArray(); Bigs.Add({ A[0]->AsString(), A[1]->AsString(), FLinearColor(FColor::FromHex(A[2]->AsString())) }); }
		for (const auto& V : J->GetArrayField(TEXT("prov")))
		{
			const auto O = V->AsObject(); FMarsBlock B; B.Name = O->GetStringField(TEXT("name")); B.Real = O->GetStringField(TEXT("real")); B.Own = O->GetStringField(TEXT("own")); B.Type = O->GetStringField(TEXT("type")); O->TryGetStringField(TEXT("to"), B.To);
			B.Lat = FMath::DegreesToRadians(O->GetNumberField(TEXT("lat"))); B.Lon = FMath::DegreesToRadians(O->GetNumberField(TEXT("lon"))); B.City = O->GetNumberField(TEXT("city")); B.Dir = Dir(B.Lat, B.Lon);
			Blocks.Add(B);
		}
		for (const auto& V : J->GetArrayField(TEXT("cities")))
		{
			const auto O = V->AsObject(); FMarsCity C; C.Name = O->GetStringField(TEXT("name")); C.Real = O->GetStringField(TEXT("real")); C.Own = O->GetStringField(TEXT("own")); C.Kind = O->GetStringField(TEXT("kind")); C.Trade = O->GetStringField(TEXT("trade")); C.Form = O->GetStringField(TEXT("form"));
			C.Lat = FMath::DegreesToRadians(O->GetNumberField(TEXT("lat"))); C.Lon = FMath::DegreesToRadians(O->GetNumberField(TEXT("lon"))); C.Depth = O->GetNumberField(TEXT("depth"));
			if (const TSharedPtr<FJsonObject>* Q; O->TryGetObjectField(TEXT("cond"), Q)) { C.Why = (*Q)->GetStringField(TEXT("why")); C.Elev = (*Q)->GetNumberField(TEXT("elev")); }
			for (const auto& G : O->GetArrayField(TEXT("gangs"))) C.Gangs += (C.Gangs.IsEmpty() ? TEXT("") : TEXT("、")) + G->AsString();
			Cities.Add(C);
		}
			for (const auto& V : J->GetArrayField(TEXT("roads"))) { const auto O = V->AsObject(); Roads.Add({ O->GetStringField(TEXT("way")), O->GetStringField(TEXT("line")), int32(O->GetNumberField(TEXT("a"))), int32(O->GetNumberField(TEXT("b"))), int32(O->GetNumberField(TEXT("km"))), int32(O->GetNumberField(TEXT("min"))) }); }
			for (const auto& V : J->GetArrayField(TEXT("flows")))
		{
			const auto O = V->AsObject(); FMarsFlow F; F.Name = O->GetStringField(TEXT("name")); F.A = O->GetNumberField(TEXT("a")); F.B = O->GetNumberField(TEXT("b")); F.Km = O->GetNumberField(TEXT("km")); F.Min = O->GetNumberField(TEXT("min")); F.Deep = O->GetNumberField(TEXT("deep"));
			for (const auto& P : O->GetArrayField(TEXT("path"))) { const auto& A = P->AsArray(); F.Path.Add(Dir(FMath::DegreesToRadians(A[0]->AsNumber()), FMath::DegreesToRadians(A[1]->AsNumber()))); }
			Flows.Add(F);
		}
	}
	TArray<uint8> Raw;
	auto Tex = [&](int32 W, int32 H, const void* Data, bool bPoint)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		T->SRGB = false; T->CompressionSettings = TC_Masks; T->Filter = bPoint ? TF_Nearest : TF_Bilinear; T->AddressX = TA_Wrap; T->AddressY = TA_Clamp; T->NeverStream = true;
		FMemory::Memcpy(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE), Data, int64(W) * H * 4);
		T->GetPlatformData()->Mips[0].BulkData.Unlock(); T->UpdateResource();
		return T;
	};
	if (FFileHelper::LoadFileToArray(Raw, *(FPaths::ProjectDir() / TEXT("Data/mars_prov.bin"))) && Raw.Num() == ProvSize.X * ProvSize.Y * 4)
	{
		ProvTex = Tex(ProvSize.X, ProvSize.Y, Raw.GetData(), false);
		Prov.SetNumUninitialized(ProvSize.X * ProvSize.Y);
		for (int32 i = 0; i < Prov.Num(); ++i) Prov[i] = Raw[i * 4 + 2] | (Raw[i * 4 + 1] << 8);
	}
	TArray<FColor> Own; Own.Init(FColor(120, 100, 80, 0), 3072);
	for (int32 i = 0; i < Blocks.Num() && i < 1024; ++i)
	{
		for (const FMarsBig& B : Bigs) if (B.Name == Blocks[i].Own) { Own[i] = B.C.ToFColor(true); Own[i].A = Blocks[i].City >= 0 ? 255 : 150; }
		// whose streets they are: the first gang of the city that the land answers to
		Own[2048 + i] = FColor(0, 0, 0, 0);
		for (const FMarsCity& K : Cities) if ((Blocks[i].City >= 0 ? Blocks[i].Name : Blocks[i].To) == K.Name) Own[1024 + i] = DeepColour(K.Depth).ToFColor(true);
		for (const FMarsCity& K : Cities) if ((Blocks[i].City >= 0 ? Blocks[i].Name : Blocks[i].To) == K.Name && !K.Gangs.IsEmpty())
		{
			FString G, Rest; if (!K.Gangs.Split(TEXT("、"), &G, &Rest)) G = K.Gangs;
			int32 k = Gangs.IndexOfByPredicate([&](const FMarsBig& B) { return B.Name == G; });
			if (k == INDEX_NONE) k = Gangs.Add({ G, FString(), FLinearColor::MakeFromHSV8(uint8(Gangs.Num() * 97 + 8), uint8(120 + (Gangs.Num() % 3) * 35), uint8(215 - (Gangs.Num() % 2) * 60)) });
			Own[2048 + i] = Gangs[k].C.ToFColor(true);
		}
	}
	OwnTex = Tex(1024, 3, Own.GetData(), true);
	Globe = UMaterialInstanceDynamic::Create(MMat(TEXT("M_MARS_Map_v7")), this);
	if (ProvTex) Globe->SetTextureParameterValue(TEXT("Prov"), ProvTex);
	Globe->SetTextureParameterValue(TEXT("OwnT"), OwnTex);
	for (int32 f = 0; f < 6; ++f) { Root.Add(MakeUnique<FMarsPiece>()); Root[f]->Face = f; Root[f]->Mid = CubeDir(f, 0, 0) * Radius; Root[f]->Size = Radius * 1.5; }
	Space();
	Things();
}

// ---- making a piece ----------------------------------------------------------------------------------------------------------

void AOWMars::Ask(FMarsPiece& P)
{
	if (P.State != 0 || Busy->GetValue() > 40) return;
	P.State = 1;
	P.Made = MakeShared<FMarsPiece::FBuilt, ESPMode::ThreadSafe>();
	Busy->Increment();
	const FMarsPyramid* Hg = &Hgt; const FMarsPyramid* Cl = &Clr;
	const int32 F = P.Face; const double S = 2.0 / (1 << P.Depth); const FIntPoint At = P.At; const FVector Mid = P.Mid;
	int32* State = &P.State;
	Async(EAsyncExecution::ThreadPool, [B = P.Made, Count = Busy, Hg, Cl, F, S, At, Mid, State]()
	{
		const double Step = S / (TN - 5), Metres = Radius / Km * 1000.0 * Step * UE_DOUBLE_PI / 4;
		const int32 Lh = Hg->LevelFor(Metres, 200.0), Lc = Cl->LevelFor(Metres, 232.0), Lw = FMath::Min(Lc + 4, Cl->L.Num() - 1);
		TArray<FVector> D, Q; TArray<float> H; D.SetNumUninitialized(TN * TN); Q.SetNumUninitialized(TN * TN); H.SetNumUninitialized(TN * TN);
		for (int32 y = 0; y < TN; ++y) for (int32 x = 0; x < TN; ++x)
		{
			const int32 i = y * TN + x;
			D[i] = CubeDir(F, -1 + S * At.X + (x - 2) * Step, -1 + S * At.Y + (y - 2) * Step);
			double La, Lo; LatLon(D[i], La, Lo);
			H[i] = Hg->Height(Lh, La, Lo);
		}
		// Finer than was measured: rough where the land is rough, smooth where it is smooth.
		if (Metres < 220.0)
		{
			TArray<float> H0 = H;
			for (int32 y = 0; y < TN; ++y) for (int32 x = 0; x < TN; ++x)
			{
				const int32 i = y * TN + x, x0 = FMath::Max(x - 1, 0), x1 = FMath::Min(x + 1, TN - 1), y0 = FMath::Max(y - 1, 0), y1 = FMath::Min(y + 1, TN - 1);
				const float Sl = FMath::Sqrt(FMath::Square((H0[y * TN + x1] - H0[y * TN + x0]) / float((x1 - x0) * Metres)) + FMath::Square((H0[y1 * TN + x] - H0[y0 * TN + x]) / float((y1 - y0) * Metres)));
				float a = 0.f, Am = 26.f * FMath::SmoothStep(0.04f, 0.5f, Sl) + 1.6f; double Wl = 520.0;
				for (int32 o = 0; o < 6 && Wl > Metres * 2; ++o) { const float n = Noise(D[i] * (RM / Wl) + FVector(o * 7.7)); a += Am * (Sl > 0.18f ? 0.55f - FMath::Abs(n) * 1.5f : n * 0.6f); Am *= 0.5f; Wl *= 0.47; }
				H[i] += a;
			}
		}
		for (int32 i = 0; i < TN * TN; ++i) Q[i] = D[i] * (Radius + H[i] / 1000.0 * Km);
		B->Col.SetNumUninitialized(TN * TN); B->Nrm.SetNumUninitialized(TN * TN);
		for (int32 y = 0; y < TN; ++y) for (int32 x = 0; x < TN; ++x)
		{
			const int32 i = y * TN + x, x0 = FMath::Max(x - 1, 0), x1 = FMath::Min(x + 1, TN - 1), y0 = FMath::Max(y - 1, 0), y1 = FMath::Min(y + 1, TN - 1);
			FVector n = FVector::CrossProduct(Q[y1 * TN + x] - Q[y0 * TN + x], Q[y * TN + x1] - Q[y * TN + x0]).GetSafeNormal();
			if (FVector::DotProduct(n, D[i]) < 0) n = -n;
			double La, Lo; LatLon(D[i], La, Lo);
			const FVector3f c = Cl->Colour(Lc, La, Lo), w = Cl->Colour(Lw, La, Lo);
			// The photographs have their own sunlight in them: most of it is taken out, for ours to fall instead.
			const float lc = FMath::Max(8.f, c.X * 0.45f + c.Y * 0.4f + c.Z * 0.15f), lw = FMath::Max(8.f, w.X * 0.45f + w.Y * 0.4f + w.Z * 0.15f);
			const float cm = 0.25f; FVector3f k = (w * ((1 - cm) / lw) + c * (cm / lc)) * (FMath::Pow(lc, 0.45f) * FMath::Pow(lw, 0.55f));   // hue from the wide view: what is blue and red on the slopes is the photograph's, not the land's
			// Away from the poles there is no white on Mars: haze and frost in the photographs become dust again.
			const float Warm = 1.f - FMath::SmoothStep(0.95f, 1.2f, float(FMath::Abs(La))), kl = k.X * 0.45f + k.Y * 0.4f + k.Z * 0.15f;
			const FVector3f Dust(1.36f, 0.84f, 0.56f); const float Cap = kl < 110.f ? kl : 110.f + (kl - 110.f) * 0.45f;
			k = FMath::Lerp(k, FMath::Lerp(k * (Cap / FMath::Max(kl, 1.f)), Dust * Cap, 0.62f), Warm);
			const float Slope = FMath::Acos(FMath::Clamp(float(FVector::DotProduct(n, D[i])), -1.f, 1.f));
			const float Grey = (FMath::Max3(c.X, c.Y, c.Z) - FMath::Min3(c.X, c.Y, c.Z)) / FMath::Max(10.f, FMath::Max3(c.X, c.Y, c.Z));
			const float Ice = FMath::SmoothStep(1.22f, 1.42f, float(FMath::Abs(La))) * FMath::SmoothStep(120.f, 185.f, lw) * (1.f - FMath::SmoothStep(0.25f, 0.5f, Grey));
			const float Dark = 1.f - FMath::SmoothStep(62.f, 128.f, lw);
			B->Col[i] = FColor(uint8(FMath::Clamp(k.X, 0.f, 255.f)), uint8(FMath::Clamp(k.Y, 0.f, 255.f)), uint8(FMath::Clamp(k.Z, 0.f, 255.f)), uint8(Ice * 255));
			B->Nrm[i] = FColor(uint8((n.X * 0.5 + 0.5) * 255), uint8((n.Y * 0.5 + 0.5) * 255), uint8((n.Z * 0.5 + 0.5) * 255), uint8(Dark * 255));
		}
		B->At = Mid;
		const int32 G = N + 1;
		const double Skirt = Radius * S * 0.02;
		auto Add = [&](int32 x, int32 y, double Down)
		{
			const int32 i = (y * TF + 2) * TN + x * TF + 2;
			const FVector n(B->Nrm[i].R / 127.5 - 1, B->Nrm[i].G / 127.5 - 1, B->Nrm[i].B / 127.5 - 1);
			B->V.Add(Q[i] - D[i] * Down - Mid); B->N.Add(n.GetSafeNormal()); B->UV.Add(FVector2D((x * TF + 2.5) / TN, (y * TF + 2.5) / TN));
		};
		for (int32 y = 0; y < G; ++y) for (int32 x = 0; x < G; ++x) Add(x, y, 0);
		const bool bFlip = FVector::DotProduct(FVector::CrossProduct(B->V[1] - B->V[0], B->V[G] - B->V[0]), D[2 * TN + 2]) < 0;
		auto Quad = [&](int32 a, int32 b, int32 c, int32 d) { if (bFlip) B->T.Append({ a, b, c, b, d, c }); else B->T.Append({ a, c, b, b, c, d }); };
		for (int32 y = 0; y < N; ++y) for (int32 x = 0; x < N; ++x) Quad(y * G + x, y * G + x + 1, (y + 1) * G + x, (y + 1) * G + x + 1);
		for (int32 e = 0; e < 4; ++e)
		{
			int32 Pa = -1, Pb = -1;
			for (int32 k = 0; k < G; ++k)
			{
				const int32 x = e == 0 ? k : e == 1 ? N : e == 2 ? N - k : 0, y = e == 0 ? 0 : e == 1 ? k : e == 2 ? N : N - k;
				const int32 a = y * G + x, b = B->V.Num(); Add(x, y, Skirt);
				if (Pa >= 0) Quad(Pb, b, Pa, a);
				Pa = a; Pb = b;
			}
		}
		FPlatformAtomics::InterlockedExchange(State, 2);
		Count->Decrement();
	});
}

bool AOWMars::Show(FMarsPiece& P)
{
	if (P.State != 2 || !P.Made) return P.State == 3;
	UProceduralMeshComponent* M = Pool.Num() ? Pool.Pop().Get() : nullptr;
	if (!M)
	{
		M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent); M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent(); Keep.Add(M);
	}
	M->SetWorldLocation(GetActorLocation() + P.Made->At);
	TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	M->CreateMeshSection_LinearColor(0, P.Made->V, P.Made->T, P.Made->N, P.Made->UV, C, Tg, false);
	auto Tex = [&](const TArray<FColor>& A, bool bS)
	{
		UTexture2D* T = UTexture2D::CreateTransient(TN, TN, PF_B8G8R8A8);
		T->SRGB = bS; T->Filter = TF_Bilinear; T->AddressX = T->AddressY = TA_Clamp; T->NeverStream = true; T->CompressionSettings = bS ? TC_Default : TC_Masks;
		FMemory::Memcpy(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE), A.GetData(), A.Num() * 4);
		T->GetPlatformData()->Mips[0].BulkData.Unlock(); T->UpdateResource();
		return T;
	};
	UMaterialInstanceDynamic* K = UMaterialInstanceDynamic::Create(Globe->Parent, M);
	K->CopyParameterOverrides(Globe);
	K->SetTextureParameterValue(TEXT("Col"), Tex(P.Made->Col, true));
	K->SetTextureParameterValue(TEXT("Nrm"), Tex(P.Made->Nrm, false));
	M->SetMaterial(0, K);
	M->SetBoundsScale(1.15f);
	M->SetCastShadow(true);
	M->SetVisibility(false);
	P.Mesh = M; P.State = 3; P.Made.Reset();
	return true;
}

void AOWMars::Forget(FMarsPiece& P)
{
	for (auto& K : P.Kid) if (K) { Forget(*K); if (K->State != 1) K.Reset(); }
	if (P.Mesh) { P.Mesh->SetVisibility(false); P.Mesh->ClearAllMeshSections(); P.Mesh->SetMaterial(0, nullptr); Pool.Add(P.Mesh); P.Mesh = nullptr; }
	if (P.State == 3) P.State = 0;
	if (P.State == 2) { P.State = 0; P.Made.Reset(); }
}

void AOWMars::Hide(FMarsPiece& P)
{
	if (P.Mesh && P.Mesh->IsVisible()) P.Mesh->SetVisibility(false);
	for (auto& K : P.Kid) if (K) Hide(*K);
}

// What is near is divided; a piece stays until all four that replace it are ready, so there is never a hole.
void AOWMars::Refine(FMarsPiece& P, int32& Budget)
{
	P.Seen = LifeT;
	if (P.State == 0) { Ask(P); ++Waiting; }
	if (P.State == 2 && Budget > 0) { Show(P); --Budget; }
	const FVector C = GetActorLocation() + P.Mid;
	const double Ds = FMath::Max(1.0, FVector::Dist(Eye, C) - P.Size * 0.45);
	// Over the horizon or behind: it need not be fine.
	const FVector E = Eye - GetActorLocation();
	const double Hz = FMath::Sqrt(FMath::Max(0.0, E.SizeSquared() - Radius * Radius * 0.985));
	const bool bOver = FVector::Dist(Eye, C) - P.Size > Hz + P.Size * 0.6 + Radius * 0.10;
	const bool bBack = FVector::DotProduct((C - Eye).GetSafeNormal(), EyeRot.Vector()) < 0.25 && FVector::Dist(Eye, C) > P.Size * 1.2;
	const bool bSplit = P.Depth < 12 && !bOver && !bBack && P.Size / Ds > 0.30;
	if (bSplit)
	{
		bool bAll = true;
		for (int32 k = 0; k < 4; ++k)
		{
			if (!P.Kid[k])
			{
				P.Kid[k] = MakeUnique<FMarsPiece>(); FMarsPiece& K = *P.Kid[k];
				K.Face = P.Face; K.Depth = P.Depth + 1; K.At = FIntPoint(P.At.X * 2 + (k & 1), P.At.Y * 2 + (k >> 1));
				const double S = 2.0 / (1 << K.Depth); const FVector D = CubeDir(K.Face, -1 + S * (K.At.X + 0.5), -1 + S * (K.At.Y + 0.5));
				double La, Lo; LatLon(D, La, Lo);
				K.Mid = D * (Radius + HeightAt(La, Lo, S * RM * 0.02) / 1000.0 * Km); K.Size = Radius * S * 0.78;
			}
			FMarsPiece& K = *P.Kid[k];
			if (K.State == 0) { Ask(K); ++Waiting; }
			if (K.State == 2 && Budget > 0) { Show(K); --Budget; }
			bAll &= K.State == 3;
		}
		if (bAll)
		{
			if (P.Mesh && P.Mesh->IsVisible()) P.Mesh->SetVisibility(false);
			for (auto& K : P.Kid) Refine(*K, Budget);
			return;
		}
	}
	if (P.Mesh) { if (!P.Mesh->IsVisible()) P.Mesh->SetVisibility(true); ++Shown; if (!bSplit) for (auto& K : P.Kid) if (K) { Hide(*K); if (LifeT - K->Seen > 6.0) Forget(*K); } }
	if (bSplit) for (auto& K : P.Kid) if (K) Hide(*K);
}

// ---- what is round it ---------------------------------------------------------------------------------------------------------

void AOWMars::Space()
{
	auto Ball = [&](const TCHAR* Mat, double R)
	{
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		S->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Mars/Mesh/SM_MARS_ball.SM_MARS_ball"))); S->SetMobility(EComponentMobility::Movable); S->SetupAttachment(RootComponent);
		S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->SetCastShadow(false); S->SetMaterial(0, MMat(Mat)); S->RegisterComponent(); S->SetWorldScale3D(FVector(R / 100.0)); S->SetVisibility(false);
		return S;
	};
	SkyMesh = Ball(TEXT("M_MARS_Stars_v1"), Radius * 60);
	AirMesh = Ball(TEXT("M_MARS_Air_v1"), Radius * 1.035);
	Air = UMaterialInstanceDynamic::Create(MMat(TEXT("M_MARS_Air_v1")), this); AirMesh->SetMaterial(0, Air);
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		S->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, i ? TEXT("/Game/Mars/Mesh/SM_MARS_deimos.SM_MARS_deimos") : TEXT("/Game/Mars/Mesh/SM_MARS_phobos.SM_MARS_phobos"))); S->SetMobility(EComponentMobility::Movable); S->SetupAttachment(RootComponent);
		S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->RegisterComponent(); S->SetVisibility(false);
		S->SetWorldScale3D(FVector(8.0 * Km / 100.0));   // drawn eight times too big, or it would be one point of light
		Moons.Add(S);
	}
	Sun = NewObject<UDirectionalLightComponent>(this, NAME_None, RF_Transient);
	Sun->SetMobility(EComponentMobility::Movable); Sun->SetupAttachment(RootComponent); Sun->SetIntensity(7.5f); Sun->SetLightColor(FLinearColor(1.f, 0.955f, 0.89f));
	Sun->LightSourceAngle = 0.35f; Sun->bAtmosphereSunLight = false; Sun->DynamicShadowDistanceMovableLight = 900000.f; Sun->SetVisibility(false); Sun->RegisterComponent();
}

void AOWMars::Things()
{
	auto Inst = [&](const TCHAR* M)
	{
		UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Mars/Mesh/%s.%s"), M, M))); P->SetMobility(EComponentMobility::Movable); P->SetupAttachment(RootComponent); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->RegisterComponent(); P->SetVisibility(false);
		Pins.Add(P); return P;
	};
	Inst(TEXT("SM_MARS_pin_open")); Inst(TEXT("SM_MARS_pin_cliff")); Inst(TEXT("SM_MARS_pin_deep")); Inst(TEXT("SM_MARS_ship"));
	for (const FMarsCity& C : Cities) Pins[C.Kind == TEXT("露天") ? 0 : C.Kind == TEXT("崖") ? 1 : 2]->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.01f)), true);
	Pins[3]->AddInstance(FTransform::Identity, true);
	TArray<FVector> V, Nn; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	// A line is drawn along its middle; the material gives it its width, the same to the eye at any height.
	auto Line = [&](const TArray<FVector>& P, FLinearColor K)
	{
		double Run = 0;
		for (int32 i = 0; i < P.Num(); ++i)
		{
			const FVector A = (P[FMath::Min(i + 1, P.Num() - 1)] - P[FMath::Max(i - 1, 0)]).GetSafeNormal();
			if (i) Run += FVector::Dist(P[i], P[i - 1]);
			for (const double s : { -1.0, 1.0 }) { V.Add(P[i]); Nn.Add(A * s); UV.Add(FVector2D(s * 0.5 + 0.5, Run / Km)); C.Add(K); }
			if (i) { const int32 a = V.Num() - 4; T.Append({ a, a + 1, a + 2, a + 1, a + 3, a + 2 }); }
		}
	};
	auto Done = [&](TObjectPtr<UProceduralMeshComponent>& M, const TCHAR* Mat)
	{
		M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->SetCastShadow(false); M->RegisterComponent(); M->SetVisibility(false);
		if (V.Num()) M->CreateMeshSection_LinearColor(0, V, T, Nn, UV, C, Tg, false);
		M->SetMaterial(0, MMat(Mat)); M->SetBoundsScale(1.3f);
		V.Reset(); Nn.Reset(); T.Reset(); UV.Reset(); C.Reset();
	};
	auto On = [&](const FVector& D, double Up) { double La, Lo; LatLon(D, La, Lo); return D * (Radius + (HeightAt(La, Lo, 3000) / 1000.0 + Up) * Km); };
	for (const FMarsFlow& F : Flows)
	{
		TArray<FVector> P; const int32 Sub = 6, n = (F.Path.Num() - 1) * Sub;
		for (int32 i = 0; i <= n; ++i) { const int32 k = FMath::Min(i / Sub, F.Path.Num() - 2); P.Add(On(FMath::Lerp(F.Path[k], F.Path[k + 1], double(i - k * Sub) / Sub).GetSafeNormal(), 1.2)); }
		Line(P, FLinearColor(1.f, 0.6f, 0.2f, 0.f));
	}
	Done(FlowMesh, TEXT("M_MARS_Line_v1"));
	auto Great = [&](const FVector& A, const FVector& B, TFunctionRef<FVector(const FVector&, double)> F) { const double W = FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)); const int32 n = FMath::Max(6, int32(W * 90)); TArray<FVector> P; for (int32 i = 0; i <= n; ++i) { const double t = double(i) / n; P.Add(F((A * FMath::Sin((1 - t) * W) + B * FMath::Sin(t * W)) / FMath::Sin(W), t)); } return P; };
	for (const FMarsRoad& R : Roads) Line(Great(Dir(Cities[R.A].Lat, Cities[R.A].Lon), Dir(Cities[R.B].Lat, Cities[R.B].Lon), [&](const FVector& D, double) { return On(D, 1.0); }), FLinearColor(0.60f, 0.46f, 0.28f, 0.62f));
	Done(RoadMesh, TEXT("M_MARS_Line_v1"));
	// The same roads where they really run, under the ground (drawn sixty times too deep, or one would not see it), and each city hanging at its depth.
	for (const FMarsCity& K : Cities)
	{
		const FVector D = Dir(K.Lat, K.Lon); const FLinearColor Cl = DeepColour(K.Depth); TArray<FVector> P; for (int32 i = 0; i <= 8; ++i) P.Add(On(D, 1.0) - D * (K.Depth / 1000.0 * DeepX * i / 8.0) * Km); Line(P, FLinearColor(Cl.R, Cl.G, Cl.B, 1.f));
	}
	for (const FMarsRoad& R : Roads)
	{
		const FMarsCity& A = Cities[R.A]; const FMarsCity& B = Cities[R.B];
		Line(Great(Dir(A.Lat, A.Lon), Dir(B.Lat, B.Lon), [&](const FVector& D, double t) { return On(D, 1.0 - FMath::Lerp(A.Depth, B.Depth, FMath::SmoothStep(0.0, 1.0, t)) / 1000.0 * DeepX); }), FLinearColor(0.70f, 0.62f, 0.50f, 0.6f));
	}
	Done(DeepMesh, TEXT("M_MARS_Line_v1"));
}


// ---- opening and closing it ----------------------------------------------------------------------------------------------------

void AOWMars::Stage(bool b)
{
	if (b)
	{
		// The sky of the place one was in is put away while one looks at the planet.
		for (TObjectIterator<USceneComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || It->GetOwner() == this) continue;
			if (It->IsA<USkyAtmosphereComponent>() || It->IsA<UVolumetricCloudComponent>() || It->IsA<UExponentialHeightFogComponent>() || It->IsA<UDirectionalLightComponent>()) if (It->IsVisible()) { It->SetVisibility(false); Hidden.Add({ *It, true }); }
			if (USkyLightComponent* S = Cast<USkyLightComponent>(*It)) { Dimmed.Add({ S, S->Intensity }); S->SetIntensity(0.f); if (S->IsVisible()) { S->SetVisibility(false); Hidden.Add({ S, true }); } }
		}
	}
	else
	{
		for (auto& H : Hidden) if (H.Key.IsValid()) H.Key->SetVisibility(true);
		for (auto& D : Dimmed) if (USkyLightComponent* S = D.Key.Get()) S->SetIntensity(D.Value);
		Hidden.Reset(); Dimmed.Reset();
	}
	if (!bData) return;
	SkyMesh->SetVisibility(b); AirMesh->SetVisibility(b); FlowMesh->SetVisibility(false); RoadMesh->SetVisibility(false); DeepMesh->SetVisibility(false); Sun->SetVisibility(b);
	for (auto& P : Pins) P->SetVisibility(b);
	for (auto& M : Moons) M->SetVisibility(b);
	if (!b) for (auto& R : Root) Hide(*R);
}

void AOWMars::Open(bool b)
{
	if (b == bOpen) return;
	LoadMap();
	if (!bData) return;
	bOpen = b;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (b)
	{
		WLat = ShipLat; WLon = ShipLon; Lat = WLat; Lon = WLon; Alt = 900; WAlt = 7200; Tilt = 25; WTilt = 0; Head = WHead = 0;   // up and away from where one is
		if (PC) { WasView = PC->GetViewTarget(); PC->SetViewTarget(this); PC->SetShowMouseCursor(true); FInputModeGameAndUI Md; Md.SetHideCursorDuringCapture(false); PC->SetInputMode(Md); }
	}
	else
	{
		if (PC) { PC->SetViewTarget(WasView.IsValid() ? WasView.Get() : PC->GetPawn()); PC->SetShowMouseCursor(false); PC->SetInputMode(FInputModeGameOnly()); }
		Sel = -1;
	}
	Stage(b);
}

void AOWMars::Look(float La, float Lo, float A, float T) { WLat = Lat = La; WLon = Lon = Lo; WAlt = Alt = A; if (T >= 0.f) WTilt = Tilt = T; }

FString AOWMars::State() const { return FString::Printf(TEXT("open %d data %d shown %d waiting %d busy %d alt %.0f lat %.1f lon %.1f hover %s sel %s blocks %d flows %d exag %.1f"), bOpen, bData, Shown, Waiting, Busy->GetValue(), Alt, Lat, Lon, Blocks.IsValidIndex(Hover) ? *Blocks[Hover].Real : TEXT("-"), Blocks.IsValidIndex(Sel) ? *Blocks[Sel].Real : TEXT("-"), Blocks.Num(), Flows.Num(), Exag); }

bool AOWMars::Hit(const FVector& O, const FVector& D, FVector& Out) const
{
	const FVector E = O - GetActorLocation();
	double R = Radius;
	for (int32 k = 0; k < 3; ++k)
	{
		const double b = FVector::DotProduct(E, D), q = b * b - (E.SizeSquared() - R * R);
		if (q < 0) return k > 0;
		const FVector P = E + D * (-b - FMath::Sqrt(q));
		Out = P.GetSafeNormal();
		double La, Lo; LatLon(Out, La, Lo);
		R = Radius + HeightAt(La, Lo, 2000) / 1000.0 * Km * Exag;
	}
	return true;
}

int32 AOWMars::BlockAt(const FVector& D) const
{
	if (!Prov.Num()) return -1;
	double La, Lo; LatLon(D, La, Lo);
	const int32 x = FMath::Clamp(int32((Lo / (2 * UE_DOUBLE_PI) + 0.5) * ProvSize.X), 0, ProvSize.X - 1), y = FMath::Clamp(int32((0.5 - La / UE_DOUBLE_PI) * ProvSize.Y), 0, ProvSize.Y - 1);
	return Prov[y * ProvSize.X + x];
}

// Mean temperature of the day: what the sun gives at that latitude in that season, on the planet's own tilted and lopsided round; below 148 kelvin the air itself freezes to the ground.
float AOWMars::Temp(double La) const
{
	const double L = FMath::DegreesToRadians(double(Ls)), d = FMath::Asin(FMath::Sin(FMath::DegreesToRadians(25.19)) * FMath::Sin(L)), e = 0.0934;
	const double rf = FMath::Square((1 + e * FMath::Cos(L - FMath::DegreesToRadians(251.0))) / (1 - e * e));
	const double h = FMath::Acos(FMath::Clamp(-FMath::Tan(FMath::Clamp(La, -1.55, 1.55)) * FMath::Tan(d), -1.0, 1.0));
	const double Q = 589.0 / UE_DOUBLE_PI * rf * (h * FMath::Sin(La) * FMath::Sin(d) + FMath::Cos(La) * FMath::Cos(d) * FMath::Sin(h));
	return FMath::Max(148.0, FMath::Pow(0.75 * (Q * 0.75 + 0.25 * (30.0 + 110.0 * FMath::Cos(La))) / 5.39e-8, 0.25));
}

float AOWMars::Dust() const { const float a = FMath::Abs(FMath::FindDeltaAngleDegrees(Ls, 255.f)); return 1.f - FMath::SmoothStep(25.f, 85.f, a); }

void AOWMars::Click() { Sel = Hover == Sel ? -1 : Hover; }

void AOWMars::Drive(float Dt, APlayerController* PC)
{
	FVector2D M(0, 0); int32 W = 1, H = 1;
	PC->GetViewportSize(W, H);
	float mx = 0, my = 0; const bool bIn = PC->GetMousePosition(mx, my);
	M = FVector2D(mx / W, my / H);
	if (DebugMouse.X >= 0) M = DebugMouse;
	const double Deg = FMath::Clamp(Alt / 3389.5, 0.0008, 1.6) * 42.0;   // how far one sees, in degrees
	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton) && !bOnPanel) { bDrag = true; bMoved = false; Pressed = M; VLat = VLon = 0; }
	if (bDrag && PC->IsInputKeyDown(EKeys::LeftMouseButton))
	{
		const FVector2D D = M - WasMouse;
		if ((M - Pressed).Size() > 0.006) bMoved = true;
		if (bMoved)
		{
			const double c = FMath::Cos(FMath::DegreesToRadians(Head)), s = FMath::Sin(FMath::DegreesToRadians(Head)), A = double(W) / H;
			const double E = -D.X * A * Deg * 1.15, No = D.Y * Deg * 1.15;
			VLat = (No * c - E * s) / FMath::Max(Dt, 0.004f); VLon = (E * c + No * s) / FMath::Max(0.12, FMath::Cos(FMath::DegreesToRadians(WLat))) / FMath::Max(Dt, 0.004f);
		}
	}
	else
	{
		if (bDrag && !bMoved && bIn) Click();
		bDrag = false;
		VLat *= FMath::Exp(-Dt * 3.2f); VLon *= FMath::Exp(-Dt * 3.2f);   // it turns on a little by itself
	}
	const float Kx = (PC->IsInputKeyDown(EKeys::D) ? 1 : 0) - (PC->IsInputKeyDown(EKeys::A) ? 1 : 0), Ky = (PC->IsInputKeyDown(EKeys::W) ? 1 : 0) - (PC->IsInputKeyDown(EKeys::S) ? 1 : 0);
	WLat = FMath::Clamp(WLat + (VLat + Ky * Deg * 0.8) * Dt, -88.5, 88.5);
	WLon += (VLon + Kx * Deg * 0.8 / FMath::Max(0.12, FMath::Cos(FMath::DegreesToRadians(WLat)))) * Dt;
	if (PC->IsInputKeyDown(EKeys::RightMouseButton)) { WHead += (M.X - WasMouse.X) * 160; WTilt = FMath::Clamp(WTilt - (M.Y - WasMouse.Y) * 110, 0.0, 78.0); }
	const float Wh = (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : 0) - (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : 0);
	if (Wh != 0)
	{
		const double Was = WAlt;
		WAlt = FMath::Clamp(WAlt * FMath::Pow(1.22, Wh), 3.0, 14000.0);
		// Nearer, and one begins to look along the land; towards what is under the pointer.
		WTilt = FMath::Clamp(WTilt + (Wh < 0 ? 1 : -1) * (Was < 900 ? 4.0 : 0.0), 0.0, 62.0);
		if (Wh < 0 && Hover >= 0) { FVector O, D, P; if (PC->DeprojectScreenPositionToWorld(M.X * W, M.Y * H, O, D) && Hit(O, D, P)) { double La, Lo; LatLon(P, La, Lo); const double k = 1 - WAlt / Was; WLat += (FMath::RadiansToDegrees(La) - WLat) * k; WLon += FMath::FindDeltaAngleDegrees(WLon, FMath::RadiansToDegrees(Lo)) * k; } }
	}
	if (PC->WasInputKeyJustPressed(EKeys::X)) bTrue = !bTrue;
	Ls += ((PC->IsInputKeyDown(EKeys::Period) ? 1 : 0) - (PC->IsInputKeyDown(EKeys::Comma) ? 1 : 0)) * 40.f * Dt;
	for (int32 i = 0; i < 5; ++i) { static const FKey Ks[5] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five }; if (PC->WasInputKeyJustPressed(Ks[i])) Mode = i; }
	if (PC->WasInputKeyJustPressed(EKeys::Home) || PC->WasInputKeyJustPressed(EKeys::BackSpace)) { WLat = ShipLat; WLon = Lon + FMath::FindDeltaAngleDegrees(Lon, ShipLon); WAlt = 600; }
	WasMouse = M;
	FVector O, D, P; int32 Now = -1;
	if ((bIn || DebugMouse.X >= 0) && PC->DeprojectScreenPositionToWorld(M.X * W, M.Y * H, O, D) && Hit(O, D, P)) Now = BlockAt(P);
	if (Now != Hover) { Hover = Now; HoverA = 0.f; }
	HoverA = FMath::FInterpTo(HoverA, 1.f, Dt, 9.f);
}

void AOWMars::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bOpen || !bData) return;
	LifeT += Dt; Clock += Dt; Ls = FMath::Fmod(Ls + Dt * 360.f / (YearHours * 3600.f) + 360.f, 360.f);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) Drive(Dt, PC);
	const double k = 1 - FMath::Exp(-Dt * 5.5);
	Lat += (WLat - Lat) * k; Lon += (WLon - Lon) * k; Head += (WHead - Head) * k; Tilt += (WTilt - Tilt) * k;
	Alt = FMath::Exp(FMath::Lerp(FMath::Loge(Alt), FMath::Loge(WAlt), 1 - FMath::Exp(-Dt * 4.0)));
	Exag = bTrue ? 1.f : FMath::Lerp(1.5f, 5.f, FMath::SmoothStep(80.f, 2600.f, float(Alt)));
	// The eye hangs back from what it looks at, along the tilted line.
	const double La = FMath::DegreesToRadians(Lat), Lo = FMath::DegreesToRadians(Lon);
	const FVector Up = Dir(La, Lo), East = FVector(-FMath::Sin(Lo), -FMath::Cos(Lo), 0), North = FVector::CrossProduct(East, Up).GetSafeNormal() * (FVector::DotProduct(FVector::CrossProduct(East, Up), Dir(FMath::Min(La + 0.01, 1.57), Lo) - Up) > 0 ? 1 : -1);
	const FVector Fw = (North * FMath::Cos(FMath::DegreesToRadians(Head)) + East * FMath::Sin(FMath::DegreesToRadians(Head))).GetSafeNormal();
	const double Tl = FMath::DegreesToRadians(Tilt);
	const FVector At = GetActorLocation() + Up * (Radius + FMath::Max(-8.0, HeightAt(La, Lo, 1500) / 1000.0) * Km * Exag);
	Eye = At + (Up * FMath::Cos(Tl) - Fw * FMath::Sin(Tl)) * Alt * Km;
	const FVector Er = (Eye - GetActorLocation()).GetSafeNormal();
	double ELa, ELo; LatLon(Er, ELa, ELo);
	const double Min = Radius + (HeightAt(ELa, ELo, 400) / 1000.0 * Exag + FMath::Max(0.6, Alt * 0.06)) * Km;
	if (FVector::Dist(Eye, GetActorLocation()) < Min) Eye = GetActorLocation() + Er * Min;
	EyeRot = FRotationMatrix::MakeFromXZ(At - Eye, Tilt > 1 ? Up : Fw).Rotator();
	if (Tilt <= 1) EyeRot = FRotationMatrix::MakeFromXZ(At - Eye, Fw).Rotator();
	SetActorRotation(FRotator::ZeroRotator);
	// Sun: from over the left shoulder, low enough for the land to throw shadows, wherever one looks.
	const double Low = 1.0 - FMath::SmoothStep(60.0, 1500.0, Alt);
	const FVector Sd = (Up * (0.62 - 0.22 * Low) - East * (0.66 + 0.1 * Low) + North * 0.36).GetSafeNormal();
	Sun->SetWorldRotation((-Sd).Rotation());
	Shown = 0; Waiting = 0; int32 Budget = 10;
	for (auto& R : Root) Refine(*R, Budget);
	auto V = [](const FVector& Q) { return FLinearColor(Q.X, Q.Y, Q.Z, 0); };
	const float Far = FMath::SmoothStep(350.f, 4200.f, float(Alt)), Near = 1.f - FMath::SmoothStep(120.f, 900.f, float(Alt));
	const float Tint = Mode == 1 ? 0.75f * (1.f - 0.65f * Near) : Mode == 2 ? 0.85f : Mode == 0 ? (0.06f + 0.30f * Far) * (1.f - 0.6f * Near) : 0.f;
	auto Set = [&](UMaterialInstanceDynamic* M)
	{
		M->SetVectorParameterValue(TEXT("Centre"), V(GetActorLocation()));
		M->SetScalarParameterValue(TEXT("Hover"), Hover); M->SetScalarParameterValue(TEXT("Sel"), Sel); M->SetScalarParameterValue(TEXT("HoverA"), HoverA);
		M->SetScalarParameterValue(TEXT("Tint"), Tint); M->SetScalarParameterValue(TEXT("Mode"), Mode); M->SetScalarParameterValue(TEXT("Edge"), Mode == 3 ? 0.3f : 1.f - 0.75f * Near);
		M->SetScalarParameterValue(TEXT("Exag"), Exag); M->SetScalarParameterValue(TEXT("AltKm"), Alt); M->SetScalarParameterValue(TEXT("Clock"), LifeT);
		M->SetVectorParameterValue(TEXT("SunD"), V(Sd)); M->SetScalarParameterValue(TEXT("Ls"), FMath::DegreesToRadians(Ls));
	};
	Set(Globe);
	TArray<FMarsPiece*> Q; for (auto& R : Root) Q.Add(R.Get());
	while (Q.Num()) { FMarsPiece* P = Q.Pop(); if (P->Mesh && P->Mesh->IsVisible()) if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(P->Mesh->GetMaterial(0))) Set(M); for (auto& K : P->Kid) if (K) Q.Add(K.Get()); }
	Set(Air);
	SkyMesh->SetWorldLocation(Eye);
	FlowMesh->SetVisibility(Mode == 4);
	RoadMesh->SetVisibility(Mode == 0 || Mode == 1 || Mode == 3); DeepMesh->SetVisibility(Mode == 2);
	for (UProceduralMeshComponent* M : { FlowMesh.Get(), RoadMesh.Get(), DeepMesh.Get() }) M->SetWorldScale3D(FVector(1.0 + (Exag - 1.0) * 0.0009));
	// Pins keep the same size to the eye.
	int32 n[3] = { 0, 0, 0 };
	for (const FMarsCity& C : Cities)
	{
		const int32 t = C.Kind == TEXT("露天") ? 0 : C.Kind == TEXT("崖") ? 1 : 2;
		const FVector D = Dir(C.Lat, C.Lon); FVector P = Ground(D);
		const double S = FMath::Clamp(FVector::Dist(P, Eye) * 0.00017, 0.02, 80.0); if (Mode == 2) P -= D * (C.Depth / 1000.0 * DeepX) * Km;
		Pins[t]->UpdateInstanceTransform(n[t]++, FTransform(FRotationMatrix::MakeFromZX(D, East).ToQuat(), P, FVector(S)), true, n[t] == Pins[t]->GetInstanceCount(), true);
	}
	{
		const FVector D = Dir(FMath::DegreesToRadians(ShipLat), FMath::DegreesToRadians(ShipLon)), P = Ground(D);
		Pins[3]->UpdateInstanceTransform(0, FTransform(FRotationMatrix::MakeFromZX(D, East).ToQuat(), P, FVector(FMath::Clamp(FVector::Dist(P, Eye) * 0.00024, 0.02, 90.0))), true, true, true);
	}
	const double Pr[2] = { 7.65, 30.3 }, Om[2] = { 9376, 23463 };   // hours round, kilometres out
	for (int32 i = 0; i < 2; ++i) { const double a = Clock * 0.02 / Pr[i] * 7.65 + i * 2.1 + 0.6; Moons[i]->SetWorldLocationAndRotation(GetActorLocation() + FVector(FMath::Cos(a), FMath::Sin(a), 0.02 * FMath::Sin(a * 1.3)) * Om[i] * Km, FRotator(0, FMath::RadiansToDegrees(a), 0)); }
}

void AOWMars::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	Out.Location = Eye; Out.Rotation = EyeRot; Out.FOV = 42.f;
	Out.PostProcessBlendWeight = 1.f;
	FPostProcessSettings& S = Out.PostProcessSettings;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.35f;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.45f;
	S.bOverride_Sharpen = true; S.Sharpen = 0.8f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.45f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.05f;
	S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.02, 1.02, 1.02, 1);
	S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.06, 1.06, 1.06, 1);
	S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.8f;
}

// ---- the writing on it and round it ---------------------------------------------------------------------------------------------

void AOWMars::Draw(UCanvas* C, APlayerController* PC)
{
	if (!bOpen || !C || !PC) return;
	const float W = C->SizeX, H = C->SizeY, Z = FMath::Clamp(H / 900.f, 0.8f, 1.8f);
	auto Font = [&](float S, const TCHAR* F = TEXT("Regular")) { return FCoreStyle::GetDefaultFontStyle(F, FMath::Max(6, FMath::RoundToInt(S * Z))); };
	auto Width = [&](const FString& S, const FSlateFontInfo& F) { return FVector2D(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F)); };
	auto Put = [&](const FString& S, FVector2D P, const FSlateFontInfo& F, FLinearColor K, bool bMid = false)
	{
		const FVector2D D = Width(S, F);
		if (bMid) P -= D * 0.5;
		FCanvasTextItem T(P, FText::FromString(S), F, K); T.Font = GEngine->GetMediumFont(); T.EnableShadow(FLinearColor(0, 0, 0, K.A * 0.75f), FVector2D(1.2, 1.2) * Z); C->DrawItem(T);
		return D;
	};
	auto Rect = [&](float X, float Y, float w, float h, FLinearColor K) { FCanvasTileItem T(FVector2D(X, Y), FVector2D(w, h), K); T.BlendMode = SE_BLEND_Translucent; C->DrawItem(T); };
	const FLinearColor Brass(0.42f, 0.25f, 0.095f), Lit(0.80f, 0.56f, 0.28f), Ink(0.93f, 0.86f, 0.74f), Soft(0.62f, 0.54f, 0.44f), Iron(0.018f, 0.016f, 0.014f, 0.90f);
	// A plate: iron, with a brass edge and bolts, as in the ship.
	auto Plate = [&](float X, float Y, float w, float h)
	{
		Rect(X + 4 * Z, Y + 5 * Z, w, h, FLinearColor(0, 0, 0, 0.35f));
		Rect(X, Y, w, h, Iron);
		for (int32 i = 0; i < 12; ++i) Rect(X, Y + h * i / 12, w, h / 12, FLinearColor(0.05f, 0.04f, 0.03f, 0.16f * (1.f - i / 12.f)));
		const float b = 3.5f * Z;
		Rect(X, Y, w, b, Brass); Rect(X, Y + h - b, w, b, Brass * 0.6f); Rect(X, Y, b, h, Brass * 0.85f); Rect(X + w - b, Y, b, h, Brass * 0.7f);
		Rect(X, Y, w, Z, Lit); Rect(X, Y, Z, h, Lit * 0.8f);
		for (const float px : { 11.f, w / Z - 11.f }) for (const float py : { 11.f, h / Z - 11.f }) { const float r = 3.4f * Z; Rect(X + px * Z - r, Y + py * Z - r, 2 * r, 2 * r, Brass * 0.45f); Rect(X + px * Z - r * 0.72f, Y + py * Z - r * 0.72f, r * 1.3f, r * 1.3f, Lit * 0.8f); }
	};
	auto See = [&](const FVector& D, double Up, FVector2D& S, float& Face)
	{
		const FVector P = Ground(D, Up), Q3 = EyeRot.UnrotateVector(P - Eye);
		const double Tn = FMath::Tan(FMath::DegreesToRadians(21.0)) * 0.75 * W / H;   // the engine keeps the height of the picture, not its width
		if (Q3.X < 1.0) return false;
		Face = FVector::DotProduct((Eye - P).GetSafeNormal(), D);
		if (Face < 0.05f) return false;
		const FVector2D Q(W * 0.5 + Q3.Y / Q3.X / Tn * W * 0.5, H * 0.5 - Q3.Z / Q3.X / Tn * W * 0.5);
		S = Q; return S.X > -300 && S.Y > -200 && S.X < W + 300 && S.Y < H + 200;
	};
	// ---- the land's names, as many as there is room for
	TArray<FBox2D> Used;
	auto Room = [&](const FVector2D& P, const FVector2D& S) { const FBox2D B(P - S * 0.55 - FVector2D(6, 3), P + S * 0.55 + FVector2D(6, 3)); for (const FBox2D& U : Used) if (U.Intersect(B)) return false; Used.Add(B); return true; };
	for (int32 i = 0; i < Cities.Num(); ++i)
	{
		FVector2D S; float f; if (!See(Dir(Cities[i].Lat, Cities[i].Lon), Mode == 2 ? -Cities[i].Depth / 1000.0 * DeepX : 0, S, f)) continue;
		const FSlateFontInfo Fn = Font(15, TEXT("Bold")); S.Y += 16 * Z;
		if (Room(S, Width(Cities[i].Name, Fn))) Put(Cities[i].Name, S, Fn, FLinearColor(1.f, 0.95f, 0.85f, FMath::SmoothStep(0.06f, 0.35f, f)), true);
	}
	if (Alt < 2600 && Mode != 1 && Mode != 2)
		for (const FMarsBlock& B : Blocks)
		{
			if (B.City >= 0) continue;
			FVector2D S; float f; if (!See(B.Dir, 0, S, f) || f < 0.25f) continue;
			const FSlateFontInfo Fn = Font(11, TEXT("Italic"));
			if (Room(S, Width(B.Name, Fn))) Put(B.Name, S, Fn, FLinearColor(0.96f, 0.87f, 0.72f, 0.72f * (1.f - FMath::SmoothStep(1500.f, 2600.f, float(Alt)))), true);
			if (Used.Num() > 70) break;
		}
	// ---- along the top: what it is showing
	const TCHAR* Ms[] = { TEXT("地形"), TEXT("势力"), TEXT("深度"), TEXT("气候"), TEXT("土流") };
	const float Bw = 92 * Z, X0 = W * 0.5f - Bw * 2.5f;
	Plate(X0 - 16 * Z, 10 * Z, Bw * 5 + 32 * Z, 44 * Z);
	float mx = 0, my = 0; PC->GetMousePosition(mx, my);
	if (DebugMouse.X >= 0) { mx = DebugMouse.X * W; my = DebugMouse.Y * H; }
	for (int32 i = 0; i < 5; ++i)
	{
		const bool bOn = Mode == i, bOver = mx > X0 + i * Bw && mx < X0 + (i + 1) * Bw && my > 12 * Z && my < 54 * Z;
		if (bOn) Rect(X0 + i * Bw + 4 * Z, 17 * Z, Bw - 8 * Z, 30 * Z, FLinearColor(0.45f, 0.24f, 0.07f, 0.55f));
		else if (bOver) Rect(X0 + i * Bw + 4 * Z, 17 * Z, Bw - 8 * Z, 30 * Z, FLinearColor(0.5f, 0.4f, 0.25f, 0.22f));
		Put(FString::Printf(TEXT("%d %s"), i + 1, Ms[i]), FVector2D(X0 + (i + 0.5f) * Bw, 32 * Z), Font(13), bOn ? FLinearColor(1.f, 0.88f, 0.62f) : Ink * 0.85f, true);
		if (bOver && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) Mode = i;
	}
	// ---- on the right: what the colours stand for
	bOnPanel = mx > X0 && mx < X0 + Bw * 5 && my < 56 * Z;
	if (Mode == 1)
	{
		const FSlateFontInfo Fn = Font(13); float Lw = 120 * Z; for (const FMarsBig& B : Bigs) Lw = FMath::Max(Lw, float(Width(B.Name, Fn).X));
		const float Rh = 23 * Z, w = Lw + 74 * Z, h = 84 * Z + (Bigs.Num() + Gangs.Num()) * Rh, X = W - w - 18 * Z, Y = 70 * Z;
		Plate(X, Y, w, h);
		float y = Y + 13 * Z;
		FString Own, Gang; if (Blocks.IsValidIndex(Hover)) { const FMarsBlock& B = Blocks[Hover]; Own = B.Own; for (const FMarsCity& K : Cities) if (K.Name == (B.City >= 0 ? B.Name : B.To)) { FString Q; if (!K.Gangs.Split(TEXT("、"), &Gang, &Q)) Gang = K.Gangs; } }
		auto Title = [&](const TCHAR* S) { Put(S, FVector2D(X + 22 * Z, y), Font(14, TEXT("Bold")), FLinearColor(1.f, 0.9f, 0.7f)); y += 29 * Z; };
		auto Row = [&](const FString& S, FLinearColor K, bool bLit, bool bHatch)
		{
			K.A = 1.f; if (bLit) Rect(X + 12 * Z, y - 1 * Z, w - 24 * Z, 22 * Z, FLinearColor(0.5f, 0.33f, 0.14f, 0.30f));
			Rect(X + 21 * Z, y + 2 * Z, 20 * Z, 16 * Z, FLinearColor(0, 0, 0, 0.8f));
			if (!bHatch) Rect(X + 23 * Z, y + 4 * Z, 16 * Z, 12 * Z, K);
			else for (int32 i = 0; i < 3; ++i) { FCanvasLineItem L(FVector2D(X + (23 + i * 5) * Z, y + 16 * Z), FVector2D(X + (29 + i * 5) * Z, y + 4 * Z)); L.SetColor(K); L.LineThickness = 2.2f * Z; C->DrawItem(L); }
			Put(S, FVector2D(X + 52 * Z, y), Fn, bLit ? FLinearColor(1.f, 0.9f, 0.68f) : Ink); y += Rh;
		};
		Title(TEXT("势力")); for (const FMarsBig& B : Bigs) Row(B.Name, B.C, B.Name == Own, false);
		y += 6 * Z; Title(TEXT("帮派（斜纹）")); for (const FMarsBig& B : Gangs) Row(B.Name, B.C, B.Name == Gang, true);
	}
	if (Mode == 2)
	{
		// A ruler of depth, every city at its place on it.
		TArray<const FMarsCity*> Q; for (const FMarsCity& K : Cities) Q.Add(&K); Q.Sort([](const FMarsCity& a, const FMarsCity& b) { return a.Depth < b.Depth; });
		const float w = 224 * Z, X = W - w - 18 * Z, Y = 70 * Z, h = H - Y - 46 * Z, Top = Y + 48 * Z, Len = h - 66 * Z;
		Plate(X, Y, w, h); Put(TEXT("住在地下多深"), FVector2D(X + 22 * Z, Y + 14 * Z), Font(14, TEXT("Bold")), FLinearColor(1.f, 0.9f, 0.7f));
		for (int32 i = 0; i < 60; ++i) { const float t = i / 60.f; FLinearColor K = DeepColour(t * t * 10400.f); Rect(X + 66 * Z, Top + Len * t, 9 * Z, Len / 60.f + 1, K); }
		for (const float m : { 0.f, 100.f, 500.f, 1000.f, 2000.f, 4000.f, 7000.f, 10000.f }) { const float y = Top + Len * FMath::Sqrt(m / 10400.f); Rect(X + 58 * Z, y, 8 * Z, Z, Soft); Put(m < 1000 ? FString::Printf(TEXT("%.0f 米"), m) : FString::Printf(TEXT("%.0f 公里"), m / 1000.f), FVector2D(X + 10 * Z, y - 8 * Z), Font(9), Soft); }
		const float St = FMath::Min(17.f * Z, Len / Q.Num()); TArray<float> Ys; float Was = -1e9f;
		for (auto* K : Q) { const float y = FMath::Max(Was + St, Top + Len * FMath::Sqrt(K->Depth / 10400.f)); Ys.Add(y); Was = y; }
		for (int32 i = Ys.Num() - 1; i >= 0; --i) Ys[i] = FMath::Min(Ys[i], Top + Len - (Ys.Num() - 1 - i) * St);
		for (int32 i = 0; i < Q.Num(); ++i)
		{
			const bool bLit = Blocks.IsValidIndex(Hover) && (Blocks[Hover].City >= 0 ? Blocks[Hover].Name : Blocks[Hover].To) == Q[i]->Name;
			const FLinearColor K = bLit ? FLinearColor(1.f, 0.88f, 0.6f) : Ink * 0.9f; FCanvasLineItem L(FVector2D(X + 76 * Z, Top + Len * FMath::Sqrt(Q[i]->Depth / 10400.f)), FVector2D(X + 100 * Z, Ys[i])); L.SetColor(DeepColour(Q[i]->Depth)); L.LineThickness = (bLit ? 2.4f : 1.1f) * Z; C->DrawItem(L);
			Put(Q[i]->Name, FVector2D(X + 104 * Z, Ys[i] - 8 * Z), Font(10), K); const FString D = FString::Printf(TEXT("%d"), int32(Q[i]->Depth)); const FVector2D Sz = Width(D, Font(10)); Put(D, FVector2D(X + w - 18 * Z - Sz.X, Ys[i] - 8 * Z), Font(10), K * 0.8f);
		}
	}
	if (Mode == 3)
	{
		const float w = 286 * Z, X = W - w - 18 * Z, Y = 70 * Z; Plate(X, Y, w, 222 * Z);
		Put(TEXT("这个季节的日均温"), FVector2D(X + 22 * Z, Y + 14 * Z), Font(14, TEXT("Bold")), FLinearColor(1.f, 0.9f, 0.7f));
		for (int32 i = 0; i < 80; ++i) Rect(X + (24 + i * 2.5f) * Z, Y + 48 * Z, 2.6f * Z, 14 * Z, Warmth(FMath::Lerp(145.f, 255.f, i / 79.f)));
		for (const int32 c : { -125, -100, -75, -50, -25 }) { const float x = X + (24 + 200.f * (c + 273 - 145) / 110.f) * Z; Put(FString::Printf(TEXT("%d°"), c), FVector2D(x, Y + 74 * Z), Font(10), Soft, true); }
		Rect(X + 24 * Z, Y + 92 * Z, 16 * Z, 12 * Z, FLinearColor(0.85f, 0.87f, 0.9f)); Put(TEXT("干冰霜：冷到空气也冻在地上"), FVector2D(X + 48 * Z, Y + 88 * Z), Font(11), Ink);
		Rect(X + 24 * Z, Y + 116 * Z, 16 * Z, 12 * Z, FLinearColor(0.75f, 0.42f, 0.18f)); Put(FString::Printf(TEXT("沙尘：%s"), Dust() > 0.6f ? TEXT("正是风暴季") : Dust() > 0.1f ? TEXT("起风了") : TEXT("天清")), FVector2D(X + 48 * Z, Y + 112 * Z), Font(11), Ink);
		Put(Season(Ls), FVector2D(X + 24 * Z, Y + 144 * Z), Font(15, TEXT("Bold")), FLinearColor(1.f, 0.9f, 0.7f));
		Put(FString::Printf(TEXT("太阳走到 %.0f°（一年 360°，687 天）"), Ls), FVector2D(X + 24 * Z, Y + 170 * Z), Font(11), Soft);
		Put(TEXT("拖下面的尺，或按 , . 换季节"), FVector2D(X + 24 * Z, Y + 192 * Z), Font(11), Soft);
		const float Sw = FMath::Min(720 * Z, W * 0.6f), Sx = (W - Sw) * 0.5f, Sy = H - 92 * Z; Plate(Sx - 24 * Z, Sy, Sw + 48 * Z, 56 * Z);
		static const TCHAR* Nm[4] = { TEXT("北春"), TEXT("北夏"), TEXT("北秋"), TEXT("北冬") };
		for (int32 i = 0; i < 4; ++i) { Rect(Sx + Sw * i / 4, Sy + 30 * Z, Sw / 4 - 2 * Z, 6 * Z, i == 0 ? FLinearColor(0.25f, 0.36f, 0.18f) : i == 1 ? FLinearColor(0.62f, 0.40f, 0.12f) : i == 2 ? FLinearColor(0.48f, 0.20f, 0.08f) : FLinearColor(0.22f, 0.32f, 0.44f)); Put(Nm[i], FVector2D(Sx + Sw * (i + 0.5f) / 4, Sy + 18 * Z), Font(11), Ink, true); }
		Rect(Sx + Sw * 200 / 360, Sy + 40 * Z, Sw * 120 / 360, 3 * Z, FLinearColor(0.75f, 0.42f, 0.18f));   // when the dust comes
		const float Kx = Sx + Sw * Ls / 360.f; Rect(Kx - 4 * Z, Sy + 22 * Z, 8 * Z, 22 * Z, Lit); Rect(Kx - 2 * Z, Sy + 24 * Z, 4 * Z, 18 * Z, Brass * 0.6f);
		const bool bOver = mx > Sx - 20 * Z && mx < Sx + Sw + 20 * Z && my > Sy && my < Sy + 56 * Z;
		if (bOver && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) bSlide = true;
		if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) bSlide = false;
		if (bSlide) Ls = FMath::Clamp((mx - Sx) / Sw, 0.f, 0.9999f) * 360.f;
		bOnPanel |= bOver || bSlide;
	}
	// ---- at the pointer: what one is over
	auto Info = [&](int32 i, TArray<TPair<FString, FString>>& L)
	{
		const FMarsBlock& B = Blocks[i];
		const float h = HeightAt(B.Lat, B.Lon, 1000);
		if (B.City >= 0 && Cities.IsValidIndex(B.City))
		{
			const FMarsCity& K = Cities[B.City];
			L.Add({ TEXT("谁管"), K.Own }); if (!K.Gangs.IsEmpty()) L.Add({ TEXT("帮派"), K.Gangs });
			L.Add({ TEXT("住法"), FString::Printf(TEXT("%s，%s，%s"), *K.Kind, *K.Form, *K.Trade) }); L.Add({ TEXT("深"), FString::Printf(TEXT("%d 米"), FMath::RoundToInt(K.Depth)) }); L.Add({ TEXT("条件"), K.Why });
		}
		else { L.Add({ TEXT("地形"), B.Type }); L.Add({ TEXT("归"), B.Own + TEXT("（离") + B.To + TEXT("最近）") }); }
		L.Add({ TEXT("真地名"), B.Real }); L.Add({ TEXT("地面高"), FString::Printf(TEXT("%d 米"), FMath::RoundToInt(h)) });
		{ const float Tk = Temp(B.Lat); L.Add({ TEXT("气候"), FString::Printf(TEXT("%s，日均 %d°%s"), B.Lat >= 0 ? (Ls < 90 ? TEXT("春") : Ls < 180 ? TEXT("夏") : Ls < 270 ? TEXT("秋") : TEXT("冬")) : (Ls < 90 ? TEXT("秋") : Ls < 180 ? TEXT("冬") : Ls < 270 ? TEXT("春") : TEXT("夏")), FMath::RoundToInt(Tk - 273.f), Tk < 150.f ? TEXT("，地上结干冰") : Dust() > 0.6f ? TEXT("，有沙暴") : TEXT("")) }); }
		L.Add({ TEXT("经纬"), FString::Printf(TEXT("%.2f%s  %.2f%s"), FMath::Abs(FMath::RadiansToDegrees(B.Lat)), B.Lat < 0 ? TEXT("S") : TEXT("N"), FMath::Abs(FMath::RadiansToDegrees(B.Lon)), B.Lon < 0 ? TEXT("W") : TEXT("E")) });
	};
	if (Blocks.IsValidIndex(Hover) && Hover != Sel && !bDrag && my > 60 * Z)
	{
		const FMarsBlock& B = Blocks[Hover];
		const FString T = B.Name, U = B.Own; const FVector2D a = Width(T, Font(16, TEXT("Bold"))), b = Width(U, Font(12));
		const float w = FMath::Max(a.X, b.X) + 44 * Z, h = 64 * Z, x = FMath::Min(mx + 20 * Z, W - w - 8), y = FMath::Min(my + 18 * Z, H - h - 8);
		Plate(x, y, w, h); Put(T, FVector2D(x + 22 * Z, y + 10 * Z), Font(16, TEXT("Bold")), Ink); Put(U, FVector2D(x + 22 * Z, y + 36 * Z), Font(12), Soft);
	}
	// ---- on the left: what has been chosen
	if (Blocks.IsValidIndex(Sel))
	{
		TArray<TPair<FString, FString>> L; Info(Sel, L);
		TArray<const FMarsFlow*> Fl; const int32 Ci = Blocks[Sel].City;
		for (const FMarsFlow& F : Flows) if (Ci >= 0 && F.A == Ci) Fl.Add(&F);
		TArray<const FMarsRoad*> Rd; for (const FMarsRoad& R : Roads) if (Ci >= 0 && (R.A == Ci || R.B == Ci)) Rd.Add(&R);
		TArray<TPair<FString, FString>> Ln;
		const float Wd = 360 * Z, Vx = 92 * Z;
		for (auto& P : L) { FString S = P.Value, K = P.Key; const FSlateFontInfo Fn = Font(13); while (!S.IsEmpty()) { int32 n = S.Len(); while (n > 1 && Width(S.Left(n), Fn).X > Wd - Vx - 24 * Z) --n; Ln.Add({ K, S.Left(n) }); S = S.Mid(n); K.Reset(); } }
		const float h = (76 + Ln.Num() * 24 + (Fl.Num() ? 40 + Fl.Num() * 23 : 0) + (Rd.Num() ? 40 + Rd.Num() * 23 : 0)) * Z, X = 18 * Z, Y = 70 * Z;
		Plate(X, Y, Wd, h);
		Put(Blocks[Sel].Name, FVector2D(X + 24 * Z, Y + 14 * Z), Font(24, TEXT("Bold")), FLinearColor(1.f, 0.9f, 0.7f));
		Rect(X + 22 * Z, Y + 54 * Z, Wd - 44 * Z, Z, Brass);
		float y = Y + 62 * Z;
		for (auto& P : Ln) { Put(P.Key, FVector2D(X + 24 * Z, y), Font(13), Soft); Put(P.Value, FVector2D(X + Vx, y), Font(13), Ink); y += 24 * Z; }
		if (Rd.Num()) { y += 8 * Z; Put(TEXT("从这里走的路"), FVector2D(X + 24 * Z, y), Font(13, TEXT("Bold")), Lit); y += 26 * Z; for (auto* F : Rd) { Put(FString::Printf(TEXT("%s（%s） 到 %s  %d 公里  %d 分"), *F->Line, *F->Way, *Cities[F->A == Ci ? F->B : F->A].Name, F->Km, F->Min), FVector2D(X + 24 * Z, y), Font(12), Ink); y += 23 * Z; } }
		if (Fl.Num()) { y += 8 * Z; Put(TEXT("从这里走的土流"), FVector2D(X + 24 * Z, y), Font(13, TEXT("Bold")), Lit); y += 26 * Z; for (auto* F : Fl) { Put(FString::Printf(TEXT("%s  到 %s  %d 公里  %d 分"), *F->Name, *Cities[F->B].Name, F->Km, F->Min), FVector2D(X + 24 * Z, y), Font(12), Ink); y += 23 * Z; } }
	}
	Put(FString::Printf(TEXT("高 %s 公里    起伏 %.1f 倍    左键转  右键斜看  滚轮远近  X 真实起伏  M 合上"), *FString::FormatAsNumber(FMath::RoundToInt(Alt)), Exag), FVector2D(W * 0.5f, H - 18 * Z), Font(11), Soft, true);
	if (Waiting > 0 && Shown < 6) Put(TEXT("正在读图"), FVector2D(W * 0.5f, H * 0.5f), Font(18), Ink, true);
}

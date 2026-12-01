#include "OWMarsLand.h"
#include "Misc/ScopeExit.h"
#include "OWEarthWorld.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr double RM = 3396190.0;
	constexpr int32 LN = 64, LF = 4, LT = LN * LF + 5;      // quads along a tile; texels to a quad; texels along, two spare all round
	constexpr double ROOT = 26214400.0 * 2;                  // the piece of the planet laid out: 524 km
	UMaterialInterface* LMat(const TCHAR* S) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Mars/Mat/%s.%s"), S, S)); }
	uint32 HashU(int32 x, int32 y, int32 z) { uint32 h = uint32(x) * 374761393u + uint32(y) * 668265263u + uint32(z) * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; h *= 2246822519u; return h ^ (h >> 13); }
	float Hash(int32 x, int32 y, int32 z) { return float(HashU(x, y, z) & 0xffffff) / float(0xffffff); }
	float Noise(const FVector& P)
	{
		const int32 x = FMath::FloorToInt(P.X), y = FMath::FloorToInt(P.Y), z = FMath::FloorToInt(P.Z);
		auto S = [](double t) { return float(t * t * t * (t * (t * 6 - 15) + 10)); };
		const float u = S(P.X - x), v = S(P.Y - y), w = S(P.Z - z);
		auto L = [&](int32 b, int32 c) { return FMath::Lerp(Hash(x, y + b, z + c), Hash(x + 1, y + b, z + c), u); };
		return FMath::Lerp(FMath::Lerp(L(0, 0), L(1, 0), v), FMath::Lerp(L(0, 1), L(1, 1), v), w) * 2.f - 1.f;
	}
	/** Craters a cell across at most, one to a cell or none. Metres. */
	float Craters(const FVector& P, double Cell, float Chance, int32 Seed)
	{
		const FVector Q = P / Cell; const int32 x = FMath::FloorToInt(Q.X), y = FMath::FloorToInt(Q.Y), z = FMath::FloorToInt(Q.Z);
		float S = 0.f;
		for (int32 c = -1; c <= 1; ++c) for (int32 b = -1; b <= 1; ++b) for (int32 a = -1; a <= 1; ++a)
		{
			const uint32 h = HashU(x + a + Seed * 131, y + b, z + c);
			if ((h & 1023) > Chance * 1023.f) continue;
			const float R = 0.10f + 0.28f * FMath::Square(float((h >> 10) & 255) / 255.f);
			const FVector O(x + a + 0.2 + 0.6 * ((h >> 18) & 127) / 127.0, y + b + 0.2 + 0.6 * ((h >> 12) & 127) / 127.0, z + c + 0.2 + 0.6 * ((h >> 25) & 127) / 127.0);
			const float d = float((Q - O).Size()), q = d / R;
			if (q > 1.9f) continue;
			const float Old = 0.35f + 0.65f * float((h >> 5) & 255) / 255.f;      // worn, or fresh
			S += R * Old * ((q < 1.f ? 0.40f * (q * q - 1.f) : 0.f) + 0.085f * FMath::Exp(-FMath::Square((q - 1.f) / (q < 1.f ? 0.16f : 0.30f))) );
		}
		return S * float(Cell);
	}
	FLinearColor V4(const FVector& Q) { return FLinearColor(Q.X, Q.Y, Q.Z, 0); }
}

FMarsLand& FMarsLand::Get() { static FMarsLand L; return L; }

bool FMarsLand::Begin()
{
	if (!Hgt.L.Num()) bOk = Hgt.Load(TEXT("h"), 2) && Clr.Load(TEXT("c"), 3);
	return bOk;
}

void FMarsLand::Anchor(double LaD, double LoD, bool bIsHome)
{
	Lat = FMath::DegreesToRadians(LaD); Lon = FMath::DegreesToRadians(LoD); bHome = bIsHome;
	U = FVector(FMath::Cos(Lat) * FMath::Cos(Lon), -FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
	N = FVector(-FMath::Sin(Lat) * FMath::Cos(Lon), FMath::Sin(Lat) * FMath::Sin(Lon), FMath::Cos(Lat));
	E = FVector(-FMath::Sin(Lon), -FMath::Cos(Lon), 0);
	if (!Begin()) return;
	H0 = Hgt.Height(0, Lat, Lon);
}

FVector FMarsLand::Out(double X, double Y) const
{
	const double a = X * 0.01 / RM, b = Y * 0.01 / RM;
	return N * a + E * b + U * FMath::Sqrt(FMath::Max(0.0, 1.0 - a * a - b * b));
}

void FMarsLand::Where(const FVector& P, double& La, double& Lo) const
{
	const FVector D = Out(P.X, P.Y).GetSafeNormal();
	La = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0))); Lo = FMath::RadiansToDegrees(FMath::Atan2(-D.Y, D.X));
}

FMarsLand::FSpot FMarsLand::At(double X, double Y, double Wave) const
{
	FSpot S;
	if (!bOk) return S;
	const FVector D = Out(X, Y); const double La = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0)), Lo = FMath::Atan2(-D.Y, D.X);
	const int32 Lv = Hgt.LevelFor(FMath::Max(Wave * 0.5, 200.0), 200.0);
	// what was measured
	const double e = 110.0 * (1 << Lv) / RM, c = FMath::Max(0.05, FMath::Cos(La));
	const float M = Hgt.Height(Lv, La, Lo);
	const float gx = (Hgt.Height(Lv, La + e, Lo) - M) / float(e * RM), gy = (Hgt.Height(Lv, La, Lo + e / c) - M) / float(e * RM);
	const float Sl = FMath::Sqrt(gx * gx + gy * gy);
	S.Slope = Sl;
	double Zm = M;
	const FVector P = D * RM;
	auto Fine = [&](double Wl) { return float(FMath::Clamp((Wl - Wave) / FMath::Max(Wave, 1e-3), 0.0, 1.0)); };      // a wave too short to be drawn is left out, gently
	const float Steep = FMath::SmoothStep(0.06f, 0.45f, Sl);
	const float Broad = Noise(P / 900.0), Rockiness = 0.5f + 0.5f * Noise(P / 260.0 + FVector(5.1, 9.2, 1.7));
	// finer than was measured: rough and gullied where it is steep, gentle where it is flat
	double Wl = 330; float Am = 0.9f + 15.f * Steep;
	float Rs = 0.f, Near = 0.f;      // Near: what one sees at one's feet, lumps and dips smaller than forty metres
	for (int32 o = 0; o < 11 && Wl > Wave; ++o)
	{
		const FVector W = o < 3 ? P + FVector(Noise(P / (Wl * 0.8)), Noise(P / (Wl * 0.8) + FVector(31.7)), Noise(P / (Wl * 0.8) + FVector(57.1))) * Wl * 0.20 : P;
		const float n = Noise(W / Wl + FVector(o * 7.7)), k = Fine(Wl);
		const float Rg = 0.40f - FMath::Abs(n) * 1.25f;
		const float t = FMath::Lerp(n * 0.62f, Rg, Steep);
		const float Use = Wl < 45.0 ? FMath::Max(Am, float(Wl) * (0.034f + 0.022f * Rockiness)) : Am;
		const float Add = Use * (Wl < 45.0 && Wl > 1.0 ? 0.55f * t + 0.45f * (FMath::Abs(n) * 1.3f - 0.42f) : t) * k;
		float Pock = 0.f; if (Wl < 4.5) { const float m2 = Noise(P / (Wl * 0.6) + FVector(o * 3.1, 9.9, 4.4)); Pock = float(Wl) * (0.075f * FMath::Max(0.f, m2 - 0.30f) - 0.11f * FMath::Max(0.f, -m2 - 0.25f)) * k * (1.f - 0.6f * Steep); }
		Rs += Add + Pock; if (Wl < 45.0) Near += Add + Pock;
		Am *= (o < 4 ? 0.50f : 0.46f); Wl *= 0.47;
	}
	Zm += Rs;
	const float Flat = 1.f - FMath::SmoothStep(0.10f, 0.35f, Sl);
	if (Flat > 0.f)
	{
		const double Cs[5] = { 620, 150, 38, 10, 3.2 }; const float Pr[5] = { 0.20f, 0.14f, 0.10f, 0.08f, 0.05f };      // pits are few; most of the unevenness is humps, ledges and drifts
		for (int32 i = 0; i < 5; ++i) { const float k = Fine(Cs[i] * 0.25); if (k > 0.f) { const float Cr = Craters(P, Cs[i], Pr[i], i) * k * Flat; Zm += Cr; if (i > 1) Near += Cr; } }
	}
	// sand: in drifts and dunes across the wind, where the ground is low and quiet
	const float SandAt = FMath::SmoothStep(0.05f, 0.45f, Noise(P / 420.0 + FVector(11.3, 2.2, 7.9)) + 0.35f * Broad) * Flat;
	{
		const FVector Wd = FVector(0.62, 0.55, 0.56);
		const double Wp = FVector::DotProduct(P, Wd) + 30.0 * Noise(P / 85.0) + 7.0 * Noise(P / 23.0);
		auto Ridge = [](double t) { t -= FMath::FloorToDouble(t); const float r = float(t < 0.72 ? t / 0.72 : (1 - t) / 0.28); return r * r * (1.6f - 0.6f * r); };
		const float k1 = Fine(24), k2 = Fine(1.3);
		const float High = FMath::Max(0.f, 0.55f + 0.75f * Noise(P / 64.0 + FVector(3.3)));
		// small ripples nearly everywhere the wind can reach
		const float Rip = k2 > 0.f ? SandAt * FMath::SmoothStep(0.35f, 0.8f, SandAt) * k2 * (0.10f * Ridge((Wp + 1.1 * Noise(P / 3.7)) / 2.7) + 0.025f * Ridge((Wp + 0.5 * Noise(P / 1.6)) / 0.85) * Fine(0.4)) : 0.f;
		const float Dune = SandAt > 0.f ? SandAt * k1 * 2.6f * High * Ridge(Wp / 46.0) : 0.f;
		Zm += Rip + Dune; Near += Rip + Dune * 0.4f;
	}
	S.Sand = SandAt;
	S.Rock = FMath::Clamp(FMath::SmoothStep(0.16f, 0.50f, Sl) + FMath::SmoothStep(0.46f, 0.70f, Rockiness) * (1.f - SandAt) * 0.9f, 0.f, 1.f);
	// the planet falls away
	const double q = (X * X + Y * Y) * 1e-4 / (RM * RM);
	double Zc = (Zm - H0 + RM * (FMath::Sqrt(FMath::Max(0.0, 1.0 - q)) - 1.0)) * 100.0;
	if (bHome)
	{
		// Over the Warren the ground is even: it has been walked flat, and there is a roof to keep.
		const double R = FMath::Sqrt(X * X + Y * Y), k = FMath::SmoothStep(9000.0, 42000.0, R);
		if (k < 1.0) { const float Ev = 160.f * (Noise(FVector(X / 5200.0, Y / 5200.0, 3.3)) + 0.4f * Noise(FVector(X / 1900.0, Y / 1900.0, 8.1))) + 9.f * Noise(FVector(X / 310.0, Y / 310.0, 1.7)); Zc = FMath::Lerp(double(Ev + Near * 100.f) * FMath::SmoothStep(300.0, 2200.0, R), Zc, k); }
	}
	S.Z = Zc;
	return S;
}

// ---- pictures of the ground ---------------------------------------------------------------------------------------------------------

void AOWMarsLand::Paint(double X0, double Y0, double Size, int32 Tx, TArray<FColor>& Col, TArray<FColor>& Nrm, TArray<double>* Zs)
{
	const FMarsLand& L = FMarsLand::Get();
	const double St = Size / (Tx - 5), Wave = St * 0.01 * 1.6;
	TArray<double> Z; TArray<FMarsLand::FSpot> Sp; Z.SetNumUninitialized(Tx * Tx); Sp.SetNum(Tx * Tx);
	for (int32 y = 0; y < Tx; ++y) for (int32 x = 0; x < Tx; ++x) { FMarsLand::FSpot& s = Sp[y * Tx + x]; s = L.At(X0 + (x - 2) * St, Y0 + (y - 2) * St, FMath::Max(Wave, 0.35)); Z[y * Tx + x] = s.Z; }
	Col.SetNumUninitialized(Tx * Tx); Nrm.SetNumUninitialized(Tx * Tx);
	const int32 Lc = L.Clr.LevelFor(FMath::Max(St * 0.01, 232.0), 232.0), Lw = FMath::Min(Lc + 4, L.Clr.L.Num() - 1);
	for (int32 y = 0; y < Tx; ++y) for (int32 x = 0; x < Tx; ++x)
	{
		const int32 i = y * Tx + x, x0 = FMath::Max(x - 1, 0), x1 = FMath::Min(x + 1, Tx - 1), y0 = FMath::Max(y - 1, 0), y1 = FMath::Min(y + 1, Tx - 1);
		const FVector n = FVector(-(Z[y * Tx + x1] - Z[y * Tx + x0]) / ((x1 - x0) * St), -(Z[y1 * Tx + x] - Z[y0 * Tx + x]) / ((y1 - y0) * St), 1.0).GetSafeNormal();
		const FVector D = L.Out(X0 + (x - 2) * St, Y0 + (y - 2) * St); const double La = FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0)), Lo = FMath::Atan2(-D.Y, D.X);
		const FVector3f c = L.Clr.Colour(Lc, La, Lo), w = L.Clr.Colour(Lw, La, Lo);
		const float lc = FMath::Max(8.f, c.X * 0.45f + c.Y * 0.4f + c.Z * 0.15f), lw = FMath::Max(8.f, w.X * 0.45f + w.Y * 0.4f + w.Z * 0.15f);
		const float l = FMath::Pow(lc, 0.35f) * FMath::Pow(lw, 0.65f); const FVector3f k = (w * (0.75f / lw) + c * (0.25f / lc)) * l;
		Col[i] = FColor(uint8(FMath::Clamp(k.X, 0.f, 255.f)), uint8(FMath::Clamp(k.Y, 0.f, 255.f)), uint8(FMath::Clamp(k.Z, 0.f, 255.f)), uint8(Sp[i].Sand * 255));
		Nrm[i] = FColor(uint8((n.X * 0.5 + 0.5) * 255), uint8((n.Y * 0.5 + 0.5) * 255), uint8((n.Z * 0.5 + 0.5) * 255), uint8(Sp[i].Rock * 255));
	}
	if (Zs) *Zs = MoveTemp(Z);
}

UTexture2D* AOWMarsLand::Picture(int32 W, int32 H, const TArray<FColor>& A, bool bS)
{
	UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	T->SRGB = bS; T->Filter = TF_Bilinear; T->AddressX = T->AddressY = TA_Clamp; T->NeverStream = true; T->CompressionSettings = bS ? TC_Default : TC_Masks;
	FMemory::Memcpy(T->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE), A.GetData(), A.Num() * 4);
	T->GetPlatformData()->Mips[0].BulkData.Unlock(); T->UpdateResource();
	return T;
}

UMaterialInstanceDynamic* AOWMarsLand::Skin(UObject* Outer, UTexture2D* Col, UTexture2D* Nrm) const
{
	UMaterialInstanceDynamic* K = UMaterialInstanceDynamic::Create(Ground->Parent, Outer);
	K->CopyParameterOverrides(Ground);
	K->SetTextureParameterValue(TEXT("Col"), Col); K->SetTextureParameterValue(TEXT("Nrm"), Nrm);
	return K;
}

// ---- tiles ---------------------------------------------------------------------------------------------------------------------------

AOWMarsLand::AOWMarsLand()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AOWMarsLand::BeginPlay()
{
	Super::BeginPlay();
	if (!FMarsLand::Get().bOk) return;
	Ground = UMaterialInstanceDynamic::Create(LMat(TEXT("M_MARS_Ground_v33")), this);
	Root = MakeUnique<FLandTile>(); Root->Size = ROOT;
	// what lies about: see Tools/mars_rocks.py
	auto Kind = [&](const FString& M)
	{
		UStaticMesh* S = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Mars/Mesh/%s.%s"), *M, *M));
		if (!S) return;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetStaticMesh(S); C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(RootComponent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (!M.Contains(TEXT("pebble"))) { C->SetCollisionProfileName(TEXT("BlockAllDynamic")); C->SetCollisionEnabled(ECollisionEnabled::QueryOnly); }
		C->RegisterComponent();
		if (UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(S->GetMaterial(0), this))
		{
			C->SetMaterial(0, D); Mids.Add(D);
			// beds of mudstone are pale and warm; fallen blocks of lava dark and grey; wind-cut stones between
			D->SetVectorParameterValue(TEXT("Tone"), M.Contains(TEXT("slab")) || M.Contains(TEXT("ledge")) ? FLinearColor(2.25f, 1.50f, 0.98f, 0.85f) : M.Contains(TEXT("vent")) ? FLinearColor(1.5f, 1.12f, 0.86f, 0.6f) : M.Contains(TEXT("pebble")) ? FLinearColor(1.3f, 1.05f, 0.9f, 0.5f) : FLinearColor(0.9f, 0.86f, 0.86f, 0.5f));
		}
		KindC.Add(C);
		const FVector B = S->GetBounds().BoxExtent; Kinds.Add({ M, C, float(FMath::Max(B.X, B.Y)), float(B.Z * 2) });
	};
	for (const TCHAR* K : { TEXT("basalt"), TEXT("vent"), TEXT("slab"), TEXT("ledge"), TEXT("ice"), TEXT("pebble") }) for (int32 i = 0; i < 6; ++i) Kind(FString::Printf(TEXT("SM_MARS_%s%d"), K, i));
	Stars = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Stars->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Mars/Mesh/SM_MARS_ball.SM_MARS_ball"))); Stars->SetMobility(EComponentMobility::Movable); Stars->SetupAttachment(RootComponent); Stars->SetCollisionEnabled(ECollisionEnabled::NoCollision); Stars->SetCastShadow(false);
	StarM = UMaterialInstanceDynamic::Create(LMat(TEXT("M_MARS_Night_v2")), this); Stars->SetMaterial(0, StarM); Stars->RegisterComponent(); Stars->SetWorldScale3D(FVector(300000.0));
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		S->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, i ? TEXT("/Game/Mars/Mesh/SM_MARS_deimos.SM_MARS_deimos") : TEXT("/Game/Mars/Mesh/SM_MARS_phobos.SM_MARS_phobos"))); S->SetMobility(EComponentMobility::Movable); S->SetupAttachment(RootComponent); S->SetCollisionEnabled(ECollisionEnabled::NoCollision); S->SetCastShadow(false); S->RegisterComponent();
		Moons.Add(S);
	}
}

void AOWMarsLand::EndPlay(const EEndPlayReason::Type Why)
{
	const double T0 = FPlatformTime::Seconds();
	while (Busy->GetValue() > 0 && FPlatformTime::Seconds() - T0 < 8.0) FPlatformProcess::Sleep(0.005f);
	Super::EndPlay(Why);
}

void AOWMarsLand::Ask(FLandTile& T)
{
	if (T.State != 0 || Busy->GetValue() > 30) return;
	T.State = 1; T.Made = MakeShared<FLandTile::FBuilt, ESPMode::ThreadSafe>(); Busy->Increment();
	const FVector2D C = T.C; const double Sz = T.Size; int32* State = &T.State;
	Async(EAsyncExecution::ThreadPool, [B = T.Made, Count = Busy, C, Sz, State]()
	{
		const double X0 = C.X - Sz * 0.5, Y0 = C.Y - Sz * 0.5, St = Sz / LN;
		TArray<double> Z; Paint(X0, Y0, Sz, LT, B->Col, B->Nrm, &Z);
		B->Low = 1e12; B->High = -1e12; for (const double z : Z) { B->Low = FMath::Min(B->Low, z); B->High = FMath::Max(B->High, z); }
		B->At = FVector(C.X, C.Y, (B->Low + B->High) * 0.5);
		const int32 G = LN + 1; const double Skirt = FMath::Max(30.0, Sz * 0.02);
		auto Add = [&](int32 x, int32 y, double Down)
		{
			const int32 i = (y * LF + 2) * LT + x * LF + 2; const FColor& n = B->Nrm[i];
			B->V.Add(FVector(X0 + x * St, Y0 + y * St, Z[i] - Down) - B->At); B->N.Add(FVector(n.R / 127.5 - 1, n.G / 127.5 - 1, n.B / 127.5 - 1).GetSafeNormal()); B->UV.Add(FVector2D((x * LF + 2.5) / LT, (y * LF + 2.5) / LT));
		};
		for (int32 y = 0; y < G; ++y) for (int32 x = 0; x < G; ++x) Add(x, y, 0);
		auto Quad = [&](int32 a, int32 b, int32 c, int32 d) { B->T.Append({ a, c, b, b, c, d }); };
		for (int32 y = 0; y < LN; ++y) for (int32 x = 0; x < LN; ++x) Quad(y * G + x, y * G + x + 1, (y + 1) * G + x, (y + 1) * G + x + 1);
		for (int32 e = 0; e < 4; ++e)
		{
			int32 Pa = -1, Pb = -1;
			for (int32 k = 0; k < G; ++k)
			{
				const int32 x = e == 0 ? k : e == 1 ? LN : e == 2 ? LN - k : 0, y = e == 0 ? 0 : e == 1 ? k : e == 2 ? LN : LN - k, a = y * G + x, b = B->V.Num(); Add(x, y, Skirt);
				if (Pa >= 0) Quad(Pb, b, Pa, a);
				Pa = a; Pb = b;
			}
		}
		FPlatformAtomics::InterlockedExchange(State, 2);
		Count->Decrement();
	});
}

bool AOWMarsLand::Show(FLandTile& T)
{
	if (T.State != 2 || !T.Made) return T.State == 3;
	UProceduralMeshComponent* M = Pool.Num() ? Pool.Pop().Get() : nullptr;
	if (!M)
	{
		M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		M->SetMobility(EComponentMobility::Movable); M->SetupAttachment(RootComponent); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->RegisterComponent(); Keep.Add(M);
	}
	M->SetWorldLocation(T.Made->At);
	TArray<FLinearColor> C; TArray<FProcMeshTangent> Tg;
	M->CreateMeshSection_LinearColor(0, T.Made->V, T.Made->T, T.Made->N, T.Made->UV, C, Tg, false);
	M->SetMaterial(0, Skin(M, Picture(LT, LT, T.Made->Col, true), Picture(LT, LT, T.Made->Nrm, false)));
	M->SetCastShadow(T.Size < 3300000.0);
	M->SetVisibility(false);
	T.Low = T.Made->Low; T.High = T.Made->High;
	T.Mesh = M; T.State = 3; T.Made.Reset(); T.Born = LifeT;
	return true;
}

void AOWMarsLand::Forget(FLandTile& T)
{
	for (auto& K : T.Kid) if (K) { Forget(*K); if (K->State != 1) K.Reset(); }
	if (T.Mesh) { T.Mesh->SetVisibility(false); T.Mesh->ClearAllMeshSections(); T.Mesh->SetMaterial(0, nullptr); Pool.Add(T.Mesh); T.Mesh = nullptr; }
	if (T.State == 3 || T.State == 2) { T.State = 0; T.Made.Reset(); }
}

void AOWMarsLand::Hide(FLandTile& T)
{
	if (T.Mesh && T.Mesh->IsVisible()) T.Mesh->SetVisibility(false);
	for (auto& K : T.Kid) if (K) Hide(*K);
}

void AOWMarsLand::Refine(FLandTile& T, int32& Budget)
{
	T.Seen = LifeT;
	if (T.State == 0) { Ask(T); ++Waiting; }
	if (T.State == 2 && Budget > 0) { Show(T); --Budget; }
	const double dx = FMath::Max(0.0, FMath::Abs(Eye.X - T.C.X) - T.Size * 0.5), dy = FMath::Max(0.0, FMath::Abs(Eye.Y - T.C.Y) - T.Size * 0.5), dz = T.State == 3 ? FMath::Max(0.0, Eye.Z - T.High) : 0.0;
	const double Ds = FMath::Sqrt(dx * dx + dy * dy + dz * dz);
	// the smallest tile is 32 m: a corner every half metre, a spot of colour every 13 cm
	const bool bSplit = T.Size > 3300.0 && Ds < T.Size * 1.8;
	if (bSplit)
	{
		bool bAll = true;
		for (int32 k = 0; k < 4; ++k)
		{
			if (!T.Kid[k]) { T.Kid[k] = MakeUnique<FLandTile>(); T.Kid[k]->Size = T.Size * 0.5; T.Kid[k]->Depth = T.Depth + 1; T.Kid[k]->C = T.C + FVector2D((k & 1) ? 0.25 : -0.25, (k >> 1) ? 0.25 : -0.25) * T.Size; }
			FLandTile& K = *T.Kid[k];
			if (K.State == 0) { Ask(K); ++Waiting; }
			if (K.State == 2 && Budget > 0) { Show(K); --Budget; }
			bAll &= K.State == 3 && LifeT - K.Born > 0.3;
		}
		if (bAll)
		{
			if (T.Mesh && T.Mesh->IsVisible()) T.Mesh->SetVisibility(false);
			for (auto& K : T.Kid) Refine(*K, Budget);
			return;
		}
	}
	if (T.Mesh) { if (!T.Mesh->IsVisible()) T.Mesh->SetVisibility(true); ++Shown; if (!bSplit) for (auto& K : T.Kid) if (K) { Hide(*K); if (LifeT - K->Seen > 4.0) Forget(*K); } }
	if (bSplit) for (auto& K : T.Kid) if (K) Hide(*K);
}

// ---- stones --------------------------------------------------------------------------------------------------------------------------

void AOWMarsLand::Scatter(bool bAll)
{
	const FMarsLand& L = FMarsLand::Get();
	const double Cs[3] = { 12800, 2400, 500 }; const int32 Rd[3] = { 3, 6, 9 };
	bool bNew = false;
	for (int32 k = 0; k < 3; ++k) { const FIntPoint Q(FMath::FloorToInt(Eye.X / Cs[k]), FMath::FloorToInt(Eye.Y / Cs[k])); if (bAll || Q != Cell[k]) { Cell[k] = Q; bNew = true; } }
	if (!bNew && !bMore) return;
	bMore = false;
	const bool bRebuild[3] = { bAll || CellWas[0] != Cell[0], bAll || CellWas[1] != Cell[1], bAll || CellWas[2] != Cell[2] };
	for (int32 k = 0; k < 3; ++k) CellWas[k] = Cell[k];
	double LaD, LoD; L.Where(Eye, LaD, LoD);
	// What lies on one piece of ground is worked out off to one side; here it is only put down when it is ready.
	auto Gen = [this, LaD](int32 k, FIntPoint C, FLot* Lot)
	{
		const FMarsLand& L = FMarsLand::Get(); const double Cs[3] = { 12800, 2400, 500 };
	auto Pick = [&](const TCHAR* Name, uint32 h) { TArray<int32, TInlineAllocator<8>> A; for (int32 i = 0; i < Kinds.Num(); ++i) if (Kinds[i].Mesh.Contains(Name)) A.Add(i); return A.Num() ? A[h % A.Num()] : INDEX_NONE; };
	auto Put = [&](int32 Ki, double x, double y, float Sc, float Yaw, float Sink, bool bTilt)
	{
		if (Ki == INDEX_NONE) return;
		const float R = Kinds[Ki].R * Sc * 0.8f;
		// it rests on the lowest of the ground under it, so no edge hangs in the air
		const double a = L.At(x + R, y).Z, b = L.At(x - R, y).Z, c = L.At(x, y + R).Z, d = L.At(x, y - R).Z, m = L.At(x, y).Z;
		const double Dg = FMath::Min(FMath::Min(L.At(x + R * 0.7, y + R * 0.7).Z, L.At(x - R * 0.7, y - R * 0.7).Z), FMath::Min(L.At(x + R * 0.7, y - R * 0.7).Z, L.At(x - R * 0.7, y + R * 0.7).Z));
		const FVector Up = bTilt ? FVector(b - a, d - c, 2 * R).GetSafeNormal() : FVector::UpVector;
		const double Lo = bTilt ? FMath::Min(m, (a + b + c + d) * 0.25) : FMath::Min(Dg, FMath::Min(FMath::Min(a, b), FMath::Min(FMath::Min(c, d), m)));
		Sink = FMath::Max(Sink, 0.12f) + 3.f / FMath::Max(Kinds[Ki].H * Sc, 3.f) * 0.5f;      // and never less than a thumb deep
		const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
				Lot->X.Add({ Ki, FTransform(Q, FVector(x, y, Lo - Sink * Kinds[Ki].H * Sc), FVector(Sc)) });
		if (Sc * Kinds[Ki].R > 28.f) Lot->S.Add({ FVector(x, y, m), Sc * Kinds[Ki].R * 0.78f });
	};
			// the same stones for the same place on the planet, whichever plane it is laid on
			FRandomStream R(int32(HashU(C.X + FMath::RoundToInt(L.Lat * 1e4), C.Y + FMath::RoundToInt(L.Lon * 1e4), k + 11)));
			const double Cx = (C.X + 0.5) * Cs[k], Cy = (C.Y + 0.5) * Cs[k];
			TArray<FVector, TInlineAllocator<96>> Have;      // kept clear of one another
			auto Free = [&](double x, double y, float r) { for (const FVector& H : Have) if (FMath::Square(H.X - x) + FMath::Square(H.Y - y) < FMath::Square(H.Z + r)) return false; if (L.bHome && x * x + y * y < FMath::Square(1900.0 + r)) return false; Have.Add(FVector(x, y, r)); return true; };
			const FMarsLand::FSpot Mid = L.At(Cx, Cy, 4.0);
			if (k == 0)
			{
				// beds of rock coming out of the slopes, their broken side downhill
				const int32 n = Mid.Slope > 0.12f ? R.RandRange(4, 12) : Mid.Rock > 0.40f ? R.RandRange(5, 11) : R.RandRange(0, 2);
				for (int32 q = 0; q < n * 3 && Have.Num() < n; ++q)
				{
					const double x = Cx + R.FRandRange(-.42f, .42f) * Cs[k], y = Cy + R.FRandRange(-.42f, .42f) * Cs[k]; const float Sc = R.FRandRange(0.7f, 1.7f);
					const FMarsLand::FSpot S = L.At(x, y, 8.0);
					if (S.Slope > 0.75f || S.Sand > 0.4f || (S.Slope < 0.10f && S.Rock < 0.4f)) continue;
					const int32 Ki = Pick(TEXT("ledge"), R.RandHelper(97)); if (Ki == INDEX_NONE || !Free(x, y, Kinds[Ki].R * Sc)) continue;
					const double gx = L.At(x + 1500, y, 8).Z - L.At(x - 1500, y, 8).Z, gy = L.At(x, y + 1500, 8).Z - L.At(x, y - 1500, 8).Z;
					Put(Ki, x, y, Sc, FMath::RadiansToDegrees(FMath::Atan2(gy, gx)) - 90.f + R.FRandRange(-18.f, 18.f), S.Slope < 0.10f ? 0.55f : 0.10f + 0.25f * S.Slope, false);
				}
			}
			else if (k == 1)
			{
				const int32 n = FMath::RoundToInt((5.f + 70.f * Mid.Rock * Mid.Rock) * (1.f - 0.92f * Mid.Sand));
				const bool bIce = FMath::Abs(LaD) > 58.0;
				if (Mid.Rock > 0.30f)
				{
					const float Strike = R.FRandRange(0.f, 180.f); const int32 np = FMath::RoundToInt(18.f + 46.f * Mid.Rock);
					for (int32 q = 0; q < np * 2 && Have.Num() < np; ++q)
					{
						const double x = Cx + R.FRandRange(-.48f, .48f) * Cs[k], y = Cy + R.FRandRange(-.48f, .48f) * Cs[k];
						const float Sc = FMath::Min(2.6f, 0.45f * FMath::Pow(1.f - R.FRand() * 0.97f, -0.5f));
						const int32 Ki = Pick(TEXT("slab"), R.RandHelper(97)); if (Ki == INDEX_NONE) break;
						const FMarsLand::FSpot S = L.At(x, y, 2.0);
						if (S.Rock < 0.25f || S.Sand > 0.5f || !Free(x, y, Kinds[Ki].R * Sc * 0.86f)) continue;
						Put(Ki, x, y, Sc, Strike + R.FRandRange(-22.f, 22.f), R.FRandRange(0.30f, 0.62f), true);
					}
				}
				for (int32 q = 0; q < n * 2 && Have.Num() < n; ++q)
				{
					const double x = Cx + R.FRandRange(-.46f, .46f) * Cs[k], y = Cy + R.FRandRange(-.46f, .46f) * Cs[k];
					const float Sc = FMath::Min(3.4f, 0.22f * FMath::Pow(1.f - R.FRand() * 0.995f, -0.50f));
					const float t = R.FRand(); const int32 Ki = Pick(bIce && t < 0.45f ? TEXT("ice") : t < 0.62f ? TEXT("basalt") : t < 0.80f ? TEXT("vent") : TEXT("slab"), R.RandHelper(97));
					if (Ki == INDEX_NONE || !Free(x, y, Kinds[Ki].R * Sc * 1.02f)) continue;
					if (L.At(x, y, 1.0).Sand > 0.55f && R.FRand() < 0.85f) continue;
					Put(Ki, x, y, Sc, R.FRandRange(0.f, 360.f), 0.02f, Kinds[Ki].Mesh.Contains(TEXT("slab")) || Sc < 0.5f);
				}
			}
			else
			{
				const int32 n = FMath::RoundToInt((70.f + 190.f * Mid.Rock) * (1.f - 0.90f * Mid.Sand));
				for (int32 q = 0; q < n; ++q)
				{
					const double x = Cx + R.FRandRange(-.49f, .49f) * Cs[k], y = Cy + R.FRandRange(-.49f, .49f) * Cs[k]; const float Sc = FMath::Min(1.9f, 0.13f * FMath::Pow(1.f - R.FRand() * 0.992f, -0.60f));
					const int32 Ki = Pick(TEXT("pebble"), R.RandHelper(97)); if (Ki == INDEX_NONE || !Free(x, y, Kinds[Ki].R * Sc * 1.05f)) continue;
					const double z = L.At(x, y).Z; Lot->X.Add({ Ki, FTransform(FRotator(R.FRandRange(-12.f, 12.f), R.FRandRange(0.f, 360.f), R.FRandRange(-12.f, 12.f)), FVector(x, y, FMath::Min(z, FMath::Min(L.At(x + 6, y).Z, L.At(x, y + 6).Z)) - 0.30 * Kinds[Ki].H * Sc - 1.5), FVector(Sc, Sc * R.FRandRange(0.75f, 1.2f), Sc * R.FRandRange(0.7f, 1.1f))) });
				}
			}
	};
	for (int32 n = Jobs.Num() - 1; n >= 0; --n) if (Jobs[n]->bDone) { Lots[Jobs[n]->K].Add(Jobs[n]->C, MoveTemp(Jobs[n]->Lot)); Pending.Remove(FIntVector(Jobs[n]->C.X, Jobs[n]->C.Y, Jobs[n]->K)); Jobs.RemoveAtSwap(n); }
	const bool bNow = bAll || LifeT < 1.0;
	for (int32 k = 0; k < 3; ++k)
		for (int32 j = -Rd[k]; j <= Rd[k]; ++j) for (int32 i = -Rd[k]; i <= Rd[k]; ++i)
		{
			const FIntPoint C = Cell[k] + FIntPoint(i, j);
			if (Lots[k].Contains(C) || Pending.Contains(FIntVector(C.X, C.Y, k))) continue;
			if (bNow) { FLot Q; Gen(k, C, &Q); Lots[k].Add(C, MoveTemp(Q)); continue; }
			if (Jobs.Num() >= 10) { bMore = true; continue; }
			TSharedPtr<FLotJob, ESPMode::ThreadSafe> J = MakeShared<FLotJob, ESPMode::ThreadSafe>(); J->K = k; J->C = C;
			Jobs.Add(J); Pending.Add(FIntVector(C.X, C.Y, k)); Busy->Increment();
			Async(EAsyncExecution::ThreadPool, [J, Gen, Count = Busy]() { Gen(J->K, J->C, &J->Lot); J->bDone = true; Count->Decrement(); });
		}
	if (Jobs.Num()) bMore = true;
	if (!bNow && LifeT - LaidT < 1.2) { bMore = true; return; }
	LaidT = LifeT;
	// A stone that is there stays the very same stone: only the lots that come into reach are put down, only those that leave are taken up.
	const FTransform Away(FQuat::Identity, FVector(0, 0, -900000), FVector(0.0001));
	TSet<int32> Touched; int32 Put = 0;
	if (FreeAt.Num() != Kinds.Num()) FreeAt.SetNum(Kinds.Num());
	for (int32 k = 0; k < 3; ++k) for (auto It = Lots[k].CreateIterator(); It; ++It)
	{
		FLot& Q = It.Value();
		if (FMath::Abs(It.Key().X - Cell[k].X) > Rd[k] || FMath::Abs(It.Key().Y - Cell[k].Y) > Rd[k])
		{
			for (int32 n = 0; n < Q.At.Num(); ++n) { const int32 Ki = Q.X[n].Key; Kinds[Ki].C->UpdateInstanceTransform(Q.At[n], Away, true, false, true); FreeAt[Ki].Add(Q.At[n]); Touched.Add(Ki); }
			It.RemoveCurrent(); continue;
		}
		if (Q.At.Num() == Q.X.Num()) continue;
		for (const auto& T : Q.X)
		{
			FTransform Y = T.Value; if (const float* Dz = Sunk.Find(Key(Y.GetLocation()))) Y.AddToTranslation(FVector(0, 0, -*Dz));
			int32 Id; if (FreeAt[T.Key].Num()) { Id = FreeAt[T.Key].Pop(); Kinds[T.Key].C->UpdateInstanceTransform(Id, Y, true, false, true); } else Id = Kinds[T.Key].C->AddInstance(Y, true);      // (the engine gathers these into one update a frame)
			Q.At.Add(Id); Touched.Add(T.Key);
		}
	}
	for (const int32 Ki : Touched) Kinds[Ki].C->MarkRenderStateDirty();
	TArray<FStone> St; RockN = 0;
	for (int32 k = 0; k < 3; ++k) for (auto& Q : Lots[k]) { RockN += Q.Value.X.Num(); for (const FStone& Z : Q.Value.S) St.Add(Z); }
	Stones = MoveTemp(St);
}

// ---- sky, hours, weather --------------------------------------------------------------------------------------------------------------

void AOWMarsLand::Sky(float Dt, float Day, bool bUnder)
{
	const FMarsLand& L = FMarsLand::Get();
	double La, Lo; L.Where(Eye, La, Lo); const double F = FMath::DegreesToRadians(La);
	Hour = FMath::Fmod(Hour + Dt * 24.f / (DayMinutes * 60.f), 24.f);
	const double Dc = FMath::Asin(FMath::Sin(FMath::DegreesToRadians(25.19)) * FMath::Sin(FMath::DegreesToRadians(double(Ls)))), Ha = (Hour - 12.0) / 12.0 * UE_DOUBLE_PI;
	SunD = FVector(FMath::Cos(F) * FMath::Sin(Dc) - FMath::Sin(F) * FMath::Cos(Dc) * FMath::Cos(Ha), -FMath::Cos(Dc) * FMath::Sin(Ha), FMath::Sin(F) * FMath::Sin(Dc) + FMath::Cos(F) * FMath::Cos(Dc) * FMath::Cos(Ha));
	// the dust in the air: a little always, much in its season
	const float a = FMath::Abs(FMath::FindDeltaAngleDegrees(Ls, 255.f)), Season = 1.f - FMath::SmoothStep(25.f, 85.f, a);
	const float Want = Storm >= 0.f ? Storm : Season * (0.45f + 0.35f * FMath::Sin(float(LifeT) * 0.013f) + 0.2f * FMath::Sin(float(LifeT) * 0.047f));
	DustIn = FMath::FInterpTo(DustIn, FMath::Clamp(Want, 0.f, 1.f), Dt, 0.25f);
	const float El = float(SunD.Z);
	SunUp = FMath::SmoothStep(-0.26f, -0.14f, El);      // lower than that it lights not even the sky
	// frost: the mean cold of the season, and the night
	{
		const double e = 0.0934, rf = FMath::Square((1 + e * FMath::Cos(FMath::DegreesToRadians(Ls - 251.0))) / (1 - e * e)), h = FMath::Acos(FMath::Clamp(-FMath::Tan(FMath::Clamp(F, -1.55, 1.55)) * FMath::Tan(Dc), -1.0, 1.0));
		const double Q = 589.0 / UE_DOUBLE_PI * rf * (h * FMath::Sin(F) * FMath::Sin(Dc) + FMath::Cos(F) * FMath::Cos(Dc) * FMath::Sin(h)), Tk = FMath::Max(148.0, FMath::Pow(0.75 * (Q * 0.75 + 0.25 * (30.0 + 110.0 * FMath::Cos(F))) / 5.39e-8, 0.25));
		const float Snow = 1.f - FMath::SmoothStep(149.f, 156.f, float(Tk)), Rime = (1.f - FMath::SmoothStep(188.f, 203.f, float(Tk))) * 0.45f * (1.f - FMath::SmoothStep(0.05f, 0.35f, El));
		Frost = FMath::FInterpTo(Frost, FMath::Max(Snow, Rime), Dt, LifeT < 3.0 ? 10.f : 0.3f);
	}
	const FLinearColor Noon(0.40f, 0.295f, 0.195f), Dusk(0.15f, 0.12f, 0.115f), Dark(0.004f, 0.004f, 0.005f);
	Fog = FMath::Lerp(Dark, FMath::Lerp(Dusk, Noon, FMath::SmoothStep(0.05f, 0.40f, El)), FMath::SmoothStep(-0.12f, 0.06f, El));
	FogThick = FMath::Lerp(0.0007f, 0.07f, DustIn * DustIn);
	if (!bSky) { for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) if (UDirectionalLightComponent* D = Cast<UDirectionalLightComponent>(It->GetLightComponent())) Suns.Add(D); for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It) if (It->GetWorld() == GetWorld()) Airs.Add(*It); }
	for (auto& Dw : Suns)
	{
		UDirectionalLightComponent* D = Dw.Get(); if (!D) continue;
		D->SetWorldRotation((-SunD).Rotation());
		D->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.80f, 0.64f), FLinearColor(1.f, 0.93f, 0.83f), FMath::SmoothStep(0.f, 0.35f, El)));
		if (!bSky) { D->LightSourceAngle = 0.35f; D->DynamicShadowDistanceMovableLight = 400000.f; D->bCastCloudShadows = false; D->ContactShadowLength = 0.035f; D->bEnableLightShaftBloom = true; D->BloomScale = 0.12f; D->BloomThreshold = 0.02f; D->BloomTint = FColor(255, 214, 160); D->MarkRenderStateDirty(); }
	}
	if (!bSky)
	{
		bSky = true;
		for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld()) continue;
			// Mars: hardly any air, and dust in all of it. Dust swallows blue and throws the rest forward.
			It->SetBottomRadius(3389.5f); It->SetAtmosphereHeight(80.f); It->SetMultiScatteringFactor(1.f);
			It->SetRayleighScatteringScale(0.0007f); It->SetRayleighExponentialDistribution(11.1f);
			It->SetMieScatteringScale(0.020f); It->SetMieScattering(FLinearColor(1.f, 0.80f, 0.58f)); It->SetMieAbsorptionScale(0.0075f); It->SetMieAbsorption(FLinearColor(0.10f, 0.42f, 1.f)); It->SetMieAnisotropy(0.70f); It->SetMieExponentialDistribution(11.1f);
			It->SetOtherAbsorptionScale(0.f);
			It->SetGroundAlbedo(FColor(150, 92, 60));
			It->SetWorldLocation(FVector(0, 0, -100000));
		}
		for (TObjectIterator<UVolumetricCloudComponent> It; It; ++It) if (It->GetWorld() == GetWorld()) It->SetVisibility(false);
	}
	if (FMath::Abs(DustIn - DustTold) > 0.01f) { DustTold = DustIn; for (auto& A : Airs) if (A.IsValid()) A->SetMieScatteringScale(FMath::Lerp(0.020f, 0.13f, DustIn)); }
	if (!Post) for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It) { Post = *It; Bias0 = Post->Settings.AutoExposureBias; FPostProcessSettings& Q = Post->Settings; Q.bOverride_Sharpen = true; Q.Sharpen = 0.f; Q.FilmGrainIntensity = 0.03f; Q.bOverride_ColorContrast = true; Q.ColorContrast = FVector4(1.07, 1.06, 1.05, 1); Q.bOverride_ColorGain = true; Q.ColorGain = FVector4(1.03, 1.0, 0.96, 1); Q.bOverride_BloomIntensity = true; Q.BloomIntensity = 0.5f; Q.bOverride_AmbientOcclusionIntensity = true; Q.AmbientOcclusionIntensity = 0.7f; Q.MotionBlurAmount = 0.f; }
	// the eye opens as it grows dark
	if (Post) Post->Settings.AutoExposureBias = Bias0 + (bUnder ? 0.f : 2.6f * (1.f - FMath::SmoothStep(-0.14f, 0.22f, El)) + 0.9f * DustIn);
	const float Night = (1.f - FMath::SmoothStep(-0.16f, -0.02f, El)) * (1.f - 0.9f * DustIn) * (bUnder ? 0.f : 1.f);
	Stars->SetWorldLocation(Eye); Stars->SetWorldRotation(FRotator(0, Hour * 15.f, 0)); StarM->SetScalarParameterValue(TEXT("Gain"), Night);
	// looking near the low sun the sky is blue: fine dust throws blue light the least aside
	Stars->SetVisibility(!bUnder); StarM->SetVectorParameterValue(TEXT("SunD"), V4(SunD)); StarM->SetScalarParameterValue(TEXT("Halo"), FMath::SmoothStep(-0.16f, 0.0f, El) * (1.f - FMath::SmoothStep(0.10f, 0.45f, El)) * (1.f - 0.9f * DustIn)); Stars->SetWorldRotation(FRotator::ZeroRotator);
	const double Pr[2] = { 7.65, 30.3 };
	for (int32 i = 0; i < 2; ++i)
	{
		// Phobos comes up in the west: it goes round faster than the planet turns.
		const double m = (LifeT / (DayMinutes * 60.0) * 24.66) * (1.0 / Pr[i] - 1.0 / 24.62) * 2 * UE_DOUBLE_PI + 1.1 + i * 2.2;
		const FVector D(-FMath::Sin(F) * FMath::Cos(m), FMath::Sin(m), FMath::Cos(F) * FMath::Cos(m));
		const double Far = 9000000.0, Real = i ? 20069.0 : 5987.0;
		Moons[i]->SetVisibility(D.Z > 0.02 && !bUnder); Moons[i]->SetWorldLocation(Eye + D * Far); Moons[i]->SetWorldScale3D(FVector(Far / (Real * 100.0) * 1.0));
	}
	for (auto& M : Mids) { M->SetScalarParameterValue(TEXT("Frost"), Frost); M->SetScalarParameterValue(TEXT("Dust"), DustIn); }
}

// What is always in the air: grains that catch the light close by, and sand running along the ground in the gusts.
void AOWMarsLand::Blow(float Dt, AOWEarthWorld* W, bool bUnder)
{
	const float T = float(LifeT), Gust = FMath::Square(FMath::Clamp(0.45f + 0.45f * FMath::Sin(T * 0.31f) + 0.35f * FMath::Sin(T * 0.83f + 1.7f), 0.f, 1.f)) + DustIn;
	GustNow = Gust * FMath::SmoothStep(-0.05f, 0.1f, float(SunD.Z));
	if (W->DustSkin()) { W->DustSkin()->SetVectorParameterValue(TEXT("SunD"), V4(SunD)); W->DustSkin()->SetVectorParameterValue(TEXT("Air"), Fog * 1.15f); W->DustSkin()->SetScalarParameterValue(TEXT("Sun"), FMath::SmoothStep(-0.02f, 0.18f, float(SunD.Z)) * (1.f - 0.8f * DustIn)); }
	const FVector Wind(260.f + 620.f * Gust, 110.f + 240.f * Gust, 0);
	Drift += Wind * Dt;
	if (bUnder) return;
	Stream += Dt * (1.f + 7.f * Gust);
	const FMarsLand& L = FMarsLand::Get();
	while (Stream > 1.f)
	{
		Stream -= 1.f;
		const double x = Eye.X + FMath::FRandRange(-4200.f, 3000.f), y = Eye.Y + FMath::FRandRange(-3600.f, 3600.f);
		W->Dust(FVector(x, y, L.At(x, y, 1.0).Z + FMath::FRandRange(6.f, 40.f)), Wind * FMath::FRandRange(0.9f, 1.5f), FMath::FRandRange(160.f, 420.f), 0.03f + 0.07f * Gust);
	}
}

// Whirlwinds: by day, when the ground is warm, a column of dust walks across the plain.
void AOWMarsLand::Whirl(float Dt, AOWEarthWorld* W)
{
	const FMarsLand& L = FMarsLand::Get();
	for (int32 i = 0; i < 3; ++i)
	{
		FDevil& D = Devil[i];
		if (D.Life <= 0.f)
		{
			D.Due -= Dt * FMath::Clamp(float(SunD.Z) * 2.f, 0.f, 1.f);
			if (D.Due > 0.f) continue;
			const float A = FMath::FRandRange(0.f, 2 * PI), Q = FMath::FRandRange(6000.f, 22000.f);
			D.P = Eye + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Q; D.Life = D.Max = FMath::FRandRange(40.f, 110.f); D.R = FMath::FRandRange(120.f, 420.f); D.H = D.R * FMath::FRandRange(9.f, 18.f); D.Due = FMath::FRandRange(15.f, 60.f);
			const float B = FMath::FRandRange(0.f, 2 * PI); D.V = FVector2D(FMath::Cos(B), FMath::Sin(B)) * FMath::FRandRange(250.f, 700.f);
		}
		D.Life -= Dt;
		D.P.X += D.V.X * Dt; D.P.Y += D.V.Y * Dt; D.P.Z = L.At(D.P.X, D.P.Y, 2.0).Z;
		const float K = FMath::Min(1.f, FMath::Min(D.Life, D.Max - D.Life) / 6.f);
		if (FVector::Dist2D(D.P, Eye) > 60000.f) { D.Life = 0.f; continue; }
		for (int32 n = 0; n < 2; ++n)
		{
			const float t = FMath::Square(FMath::FRand()), A = FMath::FRandRange(0.f, 2 * PI), r = D.R * (0.25f + 0.9f * t);
			W->Dust(D.P + FVector(FMath::Cos(A) * r, FMath::Sin(A) * r, t * D.H), FVector(-FMath::Sin(A) * 900.f + D.V.X, FMath::Cos(A) * 900.f + D.V.Y, 420.f), D.R * (0.9f + 1.6f * t), 0.34f * K * (1.f - 0.5f * t));
		}
	}
}

double AOWMarsLand::CrushMs = 0;

FIntVector AOWMarsLand::Key(const FVector& P) { return FIntVector(FMath::RoundToInt(P.X / 4.0), FMath::RoundToInt(P.Y / 4.0), int32(FMarsLand::Get().Lon * 1e5)); }

void AOWMarsLand::Crush(const FTransform& Ship, float Dt, AOWEarthWorld* W)
{
	CrushT += Dt;
	if (CrushT < 0.05f) return;
	CrushT = 0.f;
	const double Ct0 = FPlatformTime::Seconds(); ON_SCOPE_EXIT { CrushMs += FPlatformTime::Seconds() - Ct0; };
	const double Cs[3] = { 12800, 2400, 500 };
	TSet<int32> Touched; const FVector Sp = Ship.GetLocation();
	for (int32 k = 0; k < 2; ++k)
	{
		const int32 x0 = FMath::FloorToInt((Sp.X - 2600) / Cs[k]), x1 = FMath::FloorToInt((Sp.X + 2600) / Cs[k]), y0 = FMath::FloorToInt((Sp.Y - 2600) / Cs[k]), y1 = FMath::FloorToInt((Sp.Y + 2600) / Cs[k]);
		for (int32 cy = y0; cy <= y1; ++cy) for (int32 cx = x0; cx <= x1; ++cx)
		{
			FLot* Q = Lots[k].Find(FIntPoint(cx, cy));
			if (!Q || Q->At.Num() != Q->X.Num()) continue;
			for (int32 n = 0; n < Q->X.Num(); ++n)
			{
				const FTransform& T0 = Q->X[n].Value; if (FMath::Abs(T0.GetLocation().X - Sp.X) > 1300 || FMath::Abs(T0.GetLocation().Y - Sp.Y) > 1300) continue;
				FKind& K = Kinds[Q->X[n].Key];
				if (K.H * T0.GetScale3D().X < 16.f) continue;      // small ones go down with the ground, in the material
				const FIntVector Id = Key(T0.GetLocation()); float* Had = Sunk.Find(Id);
				FTransform X = T0; if (Had) X.AddToTranslation(FVector(0, 0, -*Had));
				const float Sc = X.GetScale3D().X, r = K.R * Sc, Tall = K.H * Sc;
				const FVector L = Ship.InverseTransformPosition(X.GetLocation());
				if (L.X + r < -900 || L.X - r > 900 || FMath::Abs(L.Y) - r > 335 || L.Z > 480) continue;
				// what is over it: the round belly, or a wheel beside it
				const float Ay = FMath::Max(0.f, FMath::Abs(float(L.Y)) - r * 0.6f);
				const float Clear = Ay < 226.f ? 245.f - FMath::Sqrt(230.f * 230.f - Ay * Ay) - 5.f : (L.X > 380 && L.X < 630) || (L.X > -470 && L.X < -330) ? -2.f : 1e6f;
				const float Over = float(L.Z) + Tall - Clear;
				if (Over <= 0.5f) continue;
				const float Dz = (Had ? *Had : 0.f) + Over; Sunk.Add(Id, Dz);
				X.AddToTranslation(FVector(0, 0, -Over)); K.C->UpdateInstanceTransform(Q->At[n], X, true, false, true); Touched.Add(Q->X[n].Key);
				// the ground takes it: a pit its own size, earth squeezed up round it
				if (r > 6.f) { W->Stamp(X.GetLocation() + FVector(0, 0, Tall), r * 1.05f, FMath::Min(Over, 30.f)); if (Over > 4.f && FMath::FRand() < 0.5f) W->Dust(X.GetLocation() + FVector(0, 0, Tall), FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 50), 40.f + r, 0.22f); }
				if (Dz > Tall * 0.75f) Stones.RemoveAll([&](const FStone& S) { return FVector::DistSquared2D(S.P, X.GetLocation()) < 25.0; });
			}
		}
	}
	for (const int32 Ki : Touched) Kinds[Ki].C->MarkRenderStateDirty();
}

void AOWMarsLand::Show(bool b) { for (FKind& K : Kinds) K.C->SetVisibility(b); }

void AOWMarsLand::Moved()
{
	if (Root) { Cell[0].X = MAX_int32; }
}

void AOWMarsLand::Go(float La, float Lo)
{
	const double T0 = FPlatformTime::Seconds();
	while (Busy->GetValue() > 0 && FPlatformTime::Seconds() - T0 < 8.0) FPlatformProcess::Sleep(0.005f);
	FMarsLand::Get().Anchor(La, Lo, false);
	Forget(*Root); Root->State = 0; Root = MakeUnique<FLandTile>(); Root->Size = ROOT;
	for (auto& C : Cell) C.X = MAX_int32;
	for (auto& Q : Lots) Q.Reset();
	Jobs.Reset(); Pending.Reset();
	for (FKind& K : Kinds) K.C->ClearInstances();
	FreeAt.Reset();
	LifeT = 0;
}

FString AOWMarsLand::State() const { double La, Lo; FMarsLand::Get().Where(Eye, La, Lo); return FString::Printf(TEXT("land %d tiles shown %d waiting %d busy %d rocks %d  at %.4f %.4f  ground %.0f m  hour %.1f Ls %.0f sun %.2f dust %.2f frost %.2f"), Root.IsValid(), Shown, Waiting, Busy->GetValue(), RockN, La, Lo, FMarsLand::Get().H0 + FMarsLand::Get().Z(Eye.X, Eye.Y) * 0.01, Hour, Ls, SunD.Z, DustIn, Frost); }

void AOWMarsLand::Run(float Dt, const FVector& InEye, bool bUnder, float Day, AOWEarthWorld* W)
{
	if (!Root) return;
	Eye = InEye; LifeT += Dt;
	Shown = Waiting = 0; int32 Budget = LifeT < 4.0 ? 40 : 4;
	static double Tm[6] = { 0, 0, 0, 0, 0, 0 }; static int32 Fr = 0; double t0 = FPlatformTime::Seconds();
	auto Lap = [&](int32 i) { const double t = FPlatformTime::Seconds(); Tm[i] += t - t0; t0 = t; };
	Refine(*Root, Budget); Lap(0);
	if (!bUnder || Eye.Z > FMarsLand::Get().Z(Eye.X, Eye.Y) - 700.f) Scatter(false);
	Lap(1);
	Sky(Dt, Day, bUnder); Lap(2);
	if (!bUnder) Whirl(Dt, W);
	Blow(Dt, W, bUnder); Lap(3);
	ON_SCOPE_EXIT { Lap(4); if (++Fr >= 120) { UE_LOG(LogTemp, Display, TEXT("LANDTIME ms/frame: tiles %.2f stones %.2f sky %.2f wind %.2f params %.2f | ground %.2f crush %.2f"), Tm[0] / Fr * 1000, Tm[1] / Fr * 1000, Tm[2] / Fr * 1000, Tm[3] / Fr * 1000, Tm[4] / Fr * 1000, AOWEarthWorld::GroundMs / Fr * 1000, CrushMs / Fr * 1000); for (double& x : Tm) x = 0; AOWEarthWorld::GroundMs = 0; CrushMs = 0; Fr = 0; } };
	// A material is told only what has changed since it was last told: where the sheets are when they have moved, the weather a few times a second.
	const bool bMoved = !W->PatchAt.Equals(ToldAt, 0.01) || !FVector2D(W->FocusAt).Equals(FVector2D(ToldFocus), 1.0) || !W->Org.Equals(ToldOrg, 0.01);
	const bool bOrgMoved = !W->Org.Equals(ToldOrg, 0.01);
	SlowT += Dt; const bool bSlow = SlowT > 0.4f || LifeT < 2.0;
	if (bMoved) for (auto& M : Mids) { const FLinearColor Op = W->OrgParam(); M->SetVectorParameterValue(TEXT("Org"), FLinearColor(Op.R, Op.G, 0)); M->SetVectorParameterValue(TEXT("OrgF"), FLinearColor(Op.B, Op.A, 0)); }
	if (!bOnce) for (auto& M : Mids) { M->SetTextureParameterValue(TEXT("DMap"), W->PressMap()); M->SetScalarParameterValue(TEXT("Size"), AOWEarthWorld::Size()); }
	auto Place = [&](UMaterialInstanceDynamic* M) { M->SetVectorParameterValue(TEXT("PatchC"), FLinearColor(W->PatchAt.X, W->PatchAt.Y, 0)); M->SetVectorParameterValue(TEXT("Focus"), FLinearColor(W->FocusAt.X, W->FocusAt.Y, 0)); { const FLinearColor Op = W->OrgParam(); M->SetVectorParameterValue(TEXT("Org"), FLinearColor(Op.R, Op.G, 0)); M->SetVectorParameterValue(TEXT("OrgF"), FLinearColor(Op.B, Op.A, 0)); } };
	auto Weather = [&](UMaterialInstanceDynamic* M) { M->SetScalarParameterValue(TEXT("Frost"), Frost); M->SetScalarParameterValue(TEXT("Dust"), DustIn); M->SetVectorParameterValue(TEXT("SunD"), V4(SunD)); M->SetScalarParameterValue(TEXT("Gust"), GustNow); };
	if (!bOnce)
	{
		bOnce = true;
		for (UMaterialInstanceDynamic* M : { Ground.Get() }) { M->SetTextureParameterValue(TEXT("DMap"), W->PressMap()); M->SetTextureParameterValue(TEXT("PCol"), W->PCol); M->SetTextureParameterValue(TEXT("PNrm"), W->PNrm); M->SetTextureParameterValue(TEXT("HMap"), W->HeightMap()); M->SetScalarParameterValue(TEXT("Size"), AOWEarthWorld::Size()); }
		for (auto& D : W->PatchSkins()) { D->SetTextureParameterValue(TEXT("DMap"), W->PressMap()); D->SetTextureParameterValue(TEXT("PCol"), W->PCol); D->SetTextureParameterValue(TEXT("PNrm"), W->PNrm); D->SetTextureParameterValue(TEXT("HMap"), W->HeightMap()); D->SetScalarParameterValue(TEXT("Size"), AOWEarthWorld::Size()); }
	}
	if (bMoved || bSlow)
	{
		if (bMoved) { Place(Ground); for (auto& D : W->PatchSkins()) Place(D); }
		if (bSlow) { Weather(Ground); for (auto& D : W->PatchSkins()) Weather(D); }
		TArray<FLandTile*> Q; Q.Add(Root.Get());
		while (Q.Num())
		{
			FLandTile* T = Q.Pop();
			if (T->Mesh) if (UMaterialInstanceDynamic* M = Cast<UMaterialInstanceDynamic>(T->Mesh->GetMaterial(0)))
			{
				// only the ground within reach of the sheets and the prints cares where they are
				const bool bNear = FMath::Abs(T->C.X - W->PatchAt.X) < T->Size * 0.5 + 4000.0 && FMath::Abs(T->C.Y - W->PatchAt.Y) < T->Size * 0.5 + 4000.0;
				if (bMoved && (bNear || bOrgMoved)) Place(M);
				if (bSlow) Weather(M);
			}
			for (auto& K : T->Kid) if (K) Q.Add(K.Get());
		}
		if (bMoved) { ToldAt = W->PatchAt; ToldFocus = W->FocusAt; ToldOrg = W->Org; }
		if (bSlow) SlowT = 0.f;
	}
}

#include "OWNoise.h"

#if WITH_FASTNOISE2
THIRD_PARTY_INCLUDES_START
#include "FastNoise/FastNoise.h"
THIRD_PARTY_INCLUDES_END
#endif

void FOWNoiseFields::Generate(int32 Seed, float InHalfSize, int32 InRes)
{
	Res = InRes;
	HalfSize = InHalfSize;
	Organic.SetNumUninitialized(Res * Res);
	Clumps.SetNumUninitialized(Res * Res);
	const float Step = HalfSize * 2.f / Res;
	const float Start = -HalfSize + Step * 0.5f;
	bFastNoise2 = false;

#if WITH_FASTNOISE2
	// Organic: simplex fBm, domain-warped so borders swirl instead of looking like blurred blobs.
	auto Simplex = FastNoise::New<FastNoise::Simplex>();
	Simplex->SetScale(2600.f);
	auto Fbm = FastNoise::New<FastNoise::FractalFBm>();
	Fbm->SetSource(Simplex);
	Fbm->SetOctaveCount(4);
	Fbm->SetGain(0.5f);
	auto Warp = FastNoise::New<FastNoise::DomainWarpGradient>();
	Warp->SetSource(Fbm);
	Warp->SetWarpAmplitude(900.f);
	Warp->SetScale(3400.f);

	// Clumps: distance to the nearest jittered cell centre; low values = grove centres.
	auto Cells = FastNoise::New<FastNoise::CellularDistance>();
	Cells->SetScale(650.f);
	Cells->SetGridJitter(1.f);

	if (Warp && Cells)
	{
		Warp->GenUniformGrid2D(Organic.GetData(), Start, Start, Res, Res, Step, Step, Seed);
		Cells->GenUniformGrid2D(Clumps.GetData(), Start, Start, Res, Res, Step, Step, Seed + 7);
		bFastNoise2 = true;
		Normalize(Organic);
		Normalize(Clumps);
		return;
	}
#endif

	for (int32 Y = 0; Y < Res; ++Y)
	{
		for (int32 X = 0; X < Res; ++X)
		{
			const FVector2D P(Start + X * Step, Start + Y * Step);
			const FVector2D W = P + FVector2D(FMath::PerlinNoise2D(P / 3400.f + 11.f), FMath::PerlinNoise2D(P / 3400.f - 7.f)) * 900.f;
			Organic[Y * Res + X] = FMath::PerlinNoise2D(W / 2600.f) * 0.7f + FMath::PerlinNoise2D(W / 1300.f) * 0.3f;
			Clumps[Y * Res + X] = FMath::PerlinNoise2D(P / 650.f + Seed);
		}
	}
}

void FOWNoiseFields::Normalize(TArray<float>& F)
{
	// Generators have different output ranges (cellular distance sits mostly below zero); rescale to -1..1.
	float Lo = TNumericLimits<float>::Max(), Hi = TNumericLimits<float>::Lowest();
	for (float V : F) { Lo = FMath::Min(Lo, V); Hi = FMath::Max(Hi, V); }
	const float Span = FMath::Max(1e-4f, Hi - Lo);
	for (float& V : F) V = (V - Lo) / Span * 2.f - 1.f;
}

float FOWNoiseFields::Sample(const TArray<float>& F, const FVector2D& P) const
{
	if (Res <= 0 || F.Num() != Res * Res) return 0.f;
	const float U = FMath::Clamp((P.X + HalfSize) / (HalfSize * 2.f) * Res - 0.5f, 0.f, Res - 1.001f);
	const float V = FMath::Clamp((P.Y + HalfSize) / (HalfSize * 2.f) * Res - 0.5f, 0.f, Res - 1.001f);
	const int32 X0 = FMath::FloorToInt(U), Y0 = FMath::FloorToInt(V);
	const float FX = U - X0, FY = V - Y0;
	const float A = F[Y0 * Res + X0], B = F[Y0 * Res + X0 + 1], C = F[(Y0 + 1) * Res + X0], D = F[(Y0 + 1) * Res + X0 + 1];
	return FMath::Lerp(FMath::Lerp(A, B, FX), FMath::Lerp(C, D, FX), FY);
}

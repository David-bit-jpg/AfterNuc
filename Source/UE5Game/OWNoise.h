#pragma once

#include "CoreMinimal.h"

/**
 * Noise fields for the world generator, sampled on a square grid covering the map.
 * Built with FastNoise2 when it is linked (WITH_FASTNOISE2), otherwise with UE's Perlin as a fallback.
 */
struct FOWNoiseFields
{
	int32 Res = 0;
	float HalfSize = 1.f;
	TArray<float> Organic; // domain-warped fractal noise, -1..1: region borders, ground patches, meadow density
	TArray<float> Clumps;  // cellular distance, ~-1 (cell centre) .. 1 (between cells): forest clusters and clearings
	bool bFastNoise2 = false;

	void Generate(int32 Seed, float InHalfSize, int32 InRes);
	float SampleOrganic(const FVector2D& P) const { return Sample(Organic, P); }
	float SampleClumps(const FVector2D& P) const { return Sample(Clumps, P); }

private:
	float Sample(const TArray<float>& F, const FVector2D& P) const;
	static void Normalize(TArray<float>& F);
};

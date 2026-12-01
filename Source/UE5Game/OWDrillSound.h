#pragma once

// Drilling sound, synthesised (no sound files): motor hum that follows the revolutions, cutting rumble that follows the
// load, and knocks. Example: FOWDrillSynth S; S.Motor = 0.8f; S.Load = 0.6f; S.Fill(Buffer, 1024);

#include "CoreMinimal.h"

struct FOWDrillSynth
{
	static constexpr int32 Rate = 24000;
	float Motor = 0.f, Load = 0.f, Knock = 0.f, Grit = 0.3f;   // targets 0..1; Knock decays by itself

	void Fill(TArray<int16>& Out, int32 N)
	{
		Out.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i)
		{
			M += (Motor - M) * 0.0004f; L += (Load - L) * 0.0005f; K += (Knock - K) * 0.02f; Knock *= 0.9997f;
			const float Hz = 34.f + 62.f * M - 12.f * L;   // the motor bogs down under load
			P1 = FMath::Fmod(P1 + Hz / Rate, 1.f); P2 = FMath::Fmod(P2 + Hz * 2.02f / Rate, 1.f); P3 = FMath::Fmod(P3 + (2.2f + 5.f * M) / Rate, 1.f);
			const float W = FMath::FRandRange(-1.f, 1.f);
			B += (W - B) * 0.02f; C += (W - C) * 0.18f;
			const float Teeth = 0.6f + 0.4f * FMath::Pow(1.f - P3, 3.f);   // the arms passing
			const float Hum = (2.f * P1 - 1.f) * 0.10f + FMath::Sin(P2 * 2 * PI) * 0.08f;
			const float Cut = (B * 2.6f + C * 0.5f * Grit) * Teeth * L;
			const float Room = B * 0.10f;   // the earth, when everything is off
			const float S = Hum * M + Cut + Room + (B * 4.f + FMath::Sin(T * 2 * PI * 48.f) * 0.5f) * K;
			T = FMath::Fmod(T + 1.f / Rate, 1.f);
			Out[i] = int16(FMath::Clamp(FMath::Tanh(S * 0.9f), -1.f, 1.f) * 26000.f);
		}
	}

private:
	float M = 0, L = 0, K = 0, P1 = 0, P2 = 0, P3 = 0, B = 0, C = 0, T = 0;
};

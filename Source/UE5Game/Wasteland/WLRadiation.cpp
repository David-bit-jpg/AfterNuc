#include "WLRadiation.h"

void UWLRadiationSubsystem::AddSource(FVector Center, float RadiusCm, float Peak) { Sources.Add({ FVector2D(Center), RadiusCm, Peak }); }
void UWLRadiationSubsystem::AddShelter(FVector Min, FVector Max) { Shelters.Add(FBox2D(FVector2D(Min), FVector2D(Max))); }

float UWLRadiationSubsystem::GetOutdoorRadiation(FVector P) const
{
	float R = Ambient;
	const FVector2D Q(P);
	for (const FSource& S : Sources)
	{
		const float D = FVector2D::Distance(Q, S.C);
		if (D < S.R) { const float K = 1.f - D / S.R; R += S.Peak * K * K; }
	}
	return R;
}

bool UWLRadiationSubsystem::IsSheltered(FVector P) const
{
	for (const FBox2D& B : Shelters) if (B.IsInside(FVector2D(P))) return true;
	return false;
}

bool UWLRadiationSubsystem::StrongestNearby(const FVector& P, float Range, FVector& OutCenter, float& OutPeak) const
{
	float Best = 0.f;
	for (const FSource& S : Sources)
	{
		const float D = FVector2D::Distance(FVector2D(P), S.C);
		if (D > Range) continue;
		const float Score = S.Peak / FMath::Max(1.f, D / 100.f);
		if (Score > Best) { Best = Score; OutCenter = FVector(S.C, 0.f); OutPeak = S.Peak; }
	}
	return Best > 0.f;
}

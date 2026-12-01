#pragma once

// Soil mechanics as pure functions, SI units (m, kg, N, Pa, W). Spec and hand-worked examples: design/gdd/burrowing.md.
// Example: FSoilLayer L = ...; double V = OWSoil3::Advance(80e6, 0.6, L, 12.96, 132, OWSoil3::Remoulded(L, S), 1.0);

#include "CoreMinimal.h"

struct FSoilLayer
{
	FString Name = TEXT("Clay");
	double Bottom = 55, Gamma = 18500, Cohesion = 25000, Phi = 0.349066, Sensitivity = 3, Energy = 1e6, Viscosity = 30000;
	double Rho() const { return Gamma / 9.81; }
};

struct FBurrowMachine { double EngineW = 40e6, DrillW = 40e6, Eta = 0.6, SpinUp = 1.5, Cd = 1.0, K = 0.5, BoulderEnergy = 25e6; };

namespace OWSoil3
{
	/** F1: vertical pressure with arching. */
	inline double VerticalPressure(const FSoilLayer& L, double B, double K, double Z)
	{
		if (Z <= 0) return 0;
		const double T = 2 * K * FMath::Tan(L.Phi);
		return T < 1e-6 ? L.Gamma * Z : L.Gamma * B / T * (1 - FMath::Exp(-T * Z / B));
	}
	/** F2: shear strength of undisturbed soil, and once the drills have stirred it. */
	inline double Strength(const FSoilLayer& L, double SigmaV, double K) { return L.Cohesion + K * SigmaV * FMath::Tan(L.Phi); }
	inline double Remoulded(const FSoilLayer& L, double S) { return S / FMath::Max(1.0, L.Sensitivity); }
	/** F3: steady speed at which the power pays for cutting, skin friction and pushing soil aside. */
	inline double Advance(double P, double Eta, const FSoilLayer& L, double Face, double Side, double Shear, double Cd)
	{
		if (P <= 0 || Face <= 0) return 0;
		const double R = L.Energy * Face + Shear * Side, D = 0.5 * L.Rho() * Cd * Face, Q = Eta * P;
		double V = Q / R;
		for (int32 i = 0; i < 12; ++i) V -= (R * V + D * V * V * V - Q) / (R + 3 * D * V * V);
		return V;
	}
	/** F4: upward drift speed (negative = sinking); 0 while the soil's strength holds the hull. */
	inline double Drift(const FSoilLayer& L, double Volume, double Mass, double Side, double Shear)
	{
		const double Net = (L.Rho() * Volume - Mass) * 9.81, Hold = Shear * Side;
		if (FMath::Abs(Net) <= Hold || Side <= 0) return 0;
		return FMath::Sign(Net) * (FMath::Abs(Net) - Hold) / (Side * L.Viscosity);
	}
}

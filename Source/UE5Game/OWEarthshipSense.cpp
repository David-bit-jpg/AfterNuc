// What the ship can tell of the world (the nose's glass ahead, the radar all round), the sockets and what is locked into
// them, and the chamber its tail props open in solid ground.
#include "OWEarthship.h"
#include "OWDig.h"
#include "OWEarthWorld.h"
#include "OWMoleman.h"
#include "OWEarthshipJoints.inl"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	FVector U(const FVector& B) { return FVector(B.X, -B.Y, B.Z) * 100.f; }
	FVector Ud(const FVector& B) { return FVector(B.X, -B.Y, B.Z); }
	// Modules the crew starts with: the first is already in its socket, the rest lie in the bay.
	struct FKit { const TCHAR* Mesh; const TCHAR* What; bool bWall; int32 Sock; FVector At; };
	const FKit Kits[] = {
		{ TEXT("mod_rack"), TEXT("Rack"), false, 0, FVector::ZeroVector }, { TEXT("mod_bench"), TEXT("Workbench"), false, 7, FVector::ZeroVector }, { TEXT("mod_lamp"), TEXT("Lamp"), true, 12, FVector::ZeroVector },
		{ TEXT("mod_shroom"), TEXT("Mushroom rack"), false, 4, FVector::ZeroVector }, { TEXT("mod_tank"), TEXT("Still"), false, 3, FVector::ZeroVector }, { TEXT("mod_locker"), TEXT("Locker"), true, 9, FVector::ZeroVector }, { TEXT("mod_lamp"), TEXT("Lamp"), true, 15, FVector::ZeroVector } };
}

// ---- the radar -------------------------------------------------------------------------------------------------------------

namespace { constexpr float Near = 4500.f; }   // how far the globe on the desk reaches
struct FMiniMesh { TArray<FVector> V, N; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<int32> T; };

FVector AOWEarthship::ScopeSpot() const { return U(ESJ::GlobeAt[0]); }

// A globe let into the wall: the world round the ship, small, in lines; the ship in the middle of it. Up in it is up, and
// whatever lies to the north of the ship lies to the north in the glass: point at it and you point at the thing itself.
void AOWEarthship::BuildSense()
{
	for (int32 g = 0; g < 2; ++g)
	{
	const FVector At = U(ESJ::GlobeAt[g]);
	const float R = ESJ::GlobeR[g] * 100.f;
	auto Proc = [&](const TCHAR* Mat)
	{
		UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		P->SetMobility(EComponentMobility::Movable); P->SetupAttachment(RootComponent); P->SetRelativeLocation(At);
		P->RegisterComponent(); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetCastShadow(false); P->SetVisibility(false);
		P->bAffectDynamicIndirectLighting = false;
		GlobeParts.Add(P);
		if (Mat) P->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, Mat));
		return P;
	};
	// Behind the glass, night: half a hollow ball, open to the cabin.
	UProceduralMeshComponent* Bowl = Proc(nullptr);
	{
		TArray<FVector> V, N; TArray<FVector2D> Uv; TArray<int32> T;
		for (int32 a = 0; a <= 16; ++a) for (int32 b = 0; b <= 64; ++b)
		{
			const float f = 0.5f * PI * a / 16, q = 2 * PI * b / 64;
			V.Add(FVector(FMath::Sin(f) * FMath::Cos(q), FMath::Cos(f), FMath::Sin(f) * FMath::Sin(q)) * (R + (g ? 0.2f : 2.f))); N.Add(-V.Last().GetSafeNormal()); Uv.Add(FVector2D::ZeroVector);
			if (a < 16 && b < 64) { const int32 i = a * 65 + b; T.Append({ i, i + 1, i + 66, i, i + 66, i + 65 }); }
		}
		Bowl->CreateMeshSection_LinearColor(0, V, T, N, Uv, {}, {}, false);
		if (g) Bowl->SetRelativeRotation(FQuat::FindBetweenNormals(FVector(0, -1, 0), Ud(ESJ::DeskN)));   // open towards the seat
		Bowl->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Night_v1.M_ES_Night_v1")));
	}
	MiniMat[g] = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Mini_v3.M_ES_Mini_v3")), this);
	MiniMat[g]->SetScalarParameterValue(TEXT("Rad"), R); if (g) MiniMat[g]->SetScalarParameterValue(TEXT("Cut"), 0.10f);
	Mini[g] = Proc(nullptr); MiniThings[g] = Proc(nullptr); MiniDug[g] = Proc(nullptr);
	for (UProceduralMeshComponent* P : { Mini[g].Get(), MiniThings[g].Get(), MiniDug[g].Get() }) { P->SetUsingAbsoluteRotation(true); P->SetUsingAbsoluteLocation(true); }
	auto Still = [&](const TCHAR* Mesh, const TCHAR* Mat)
	{
		UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh)); P->SetMobility(EComponentMobility::Movable); P->SetupAttachment(RootComponent); P->SetRelativeLocation(At);
		P->RegisterComponent(); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetCastShadow(false); P->SetVisibility(false);
		for (int32 i = 0; i < FMath::Max(1, P->GetNumMaterials()); ++i) P->SetMaterial(i, LoadObject<UMaterialInterface>(nullptr, Mat));
		GlobeParts.Add(P);
		return P;
	};
	// The ship: its outline in a few rings, two hands, a nose, a tail.
	{
		MiniShip[g] = Proc(nullptr);
		FMiniMesh M;
		const FLinearColor K(1.f, 0.30f, 0.06f, 1.f), Kn(1.f, 0.9f, 0.7f, 1.f);
		const FVector2D Pf[] = { { -900, 8 }, { -760, 90 }, { -605, 156 }, { -440, 204 }, { -200, 228 }, { 100, 230 }, { 280, 215 }, { 420, 185 }, { 530, 145 }, { 620, 102 }, { 690, 62 }, { 740, 28 } };
		constexpr int32 Nr = UE_ARRAY_COUNT(Pf), Sg = 8;
		for (int32 r = 0; r + 1 < Nr; ++r) for (int32 a = 0; a < Sg; ++a)
		{
			auto Pt = [&](int32 q, int32 b) { const float t = 2 * PI * b / Sg; return FVector(Pf[q].X, FMath::Cos(t) * Pf[q].Y, FMath::Sin(t) * Pf[q].Y); };
			Quad(M, Pt(r, a), Pt(r + 1, a), Pt(r + 1, a + 1), Pt(r, a + 1), r >= Nr - 3 ? Kn : K);
		}
		for (const float y : { -1.f, 1.f }) for (int32 f = 0; f < 4; ++f)
		{
			// a hand, spread out to the side ahead
			auto Pt = [&](float u, int32 b) { const float t = 0.5f * PI * b; return FVector(FMath::Lerp(300.f, 560.f, u), y * (FMath::Lerp(215.f, 330.f, u) + FMath::Cos(t) * 45.f), -110.f + FMath::Sin(t) * 90.f * (1.f - 0.5f * u)); };
			Quad(M, Pt(0, f), Pt(1, f), Pt(1, f + 1), Pt(0, f + 1), K);
		}
		MiniShip[g]->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, M.C, {}, false);
		ShipMat[g] = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Mini_v3.M_ES_Mini_v3")), this);
		ShipMat[g]->SetScalarParameterValue(TEXT("Rad"), R); ShipMat[g]->SetScalarParameterValue(TEXT("Gain"), 2.4f);
		MiniShip[g]->SetMaterial(0, ShipMat[g]);
		// Solid inside its lines, so that nothing behind it shows through.
		for (FVector& V : M.V) V = FVector(V.X * 0.99f, V.Y * 0.96f, V.Z * 0.96f);
		MiniShip[g]->CreateMeshSection_LinearColor(1, M.V, M.T, M.N, M.UV, M.C, {}, false);
		MiniShip[g]->SetMaterial(1, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Night_v1.M_ES_Night_v1")));
		MiniShip[g]->SetRelativeScale3D(FVector(g ? R / Near * 1.4f : R / Radar.Range));
	}
	Still(TEXT("/Engine/BasicShapes/Sphere.Sphere"), TEXT("/Game/Earth/Mat/M_ES_Globe_v1.M_ES_Globe_v1"))->SetRelativeScale3D(FVector(R / 50.f));
	}
	BuildGauge();
}

// The readout on the left of the desk: how deep under the ground overhead, and how high above (or below) the level of the plain.
// The figures are drawn, not written: lit strokes, laid over the finished picture, so that they stay sharp however the ship swings.
void AOWEarthship::BuildGauge()
{
	const FQuat Fr = FRotationMatrix::MakeFromXZ(Ud(ESJ::DepthN), FVector::UpVector).ToQuat();   // x out of the face, z up it, y to the left of whoever reads it
	const float R = ESJ::DepthR * 100.f;
	auto Proc = [&]()
	{
		UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		P->SetMobility(EComponentMobility::Movable); P->SetupAttachment(RootComponent); P->SetRelativeLocationAndRotation(U(ESJ::DepthAt), Fr);
		P->RegisterComponent(); P->SetCollisionEnabled(ECollisionEnabled::NoCollision); P->SetCastShadow(false); P->SetVisibility(false); P->SetBoundsScale(25.f);
		GlobeParts.Add(P);
		return P;
	};
	UProceduralMeshComponent* Back = Proc();
	FMiniMesh D;
	for (int32 i = 0; i < 48; ++i)
	{
		const float a = 2 * PI * i / 48, b = 2 * PI * (i + 1) / 48; const FVector O(-0.9f, 0, 0);
		Quad(D, O, O + FVector(0, FMath::Cos(a), FMath::Sin(a)) * R * 1.01f, O + FVector(0, FMath::Cos(b), FMath::Sin(b)) * R * 1.01f, O, FLinearColor::White);
	}
	Back->CreateMeshSection_LinearColor(0, D.V, D.T, D.N, D.UV, D.C, {}, false);
	UMaterialInstanceDynamic* Dk = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Night_v1.M_ES_Night_v1")), this);
	Dk->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.006f, 0.007f, 0.007f)); Back->SetMaterial(0, Dk);
	Digits = Proc();
}

namespace
{
	// Which of the seven strokes a figure has: top, right above, right below, foot, left below, left above, middle.
	uint8 Strokes(TCHAR C) { static const uint8 S[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F }; return C >= '0' && C <= '9' ? S[C - '0'] : C == '-' ? 0x40 : 0; }
	// Small letters, seven rows of five.
	uint8 Row(TCHAR C, int32 r)
	{
		static const uint8 D[7] = { 30, 17, 17, 17, 17, 17, 30 }, E[7] = { 31, 16, 16, 30, 16, 16, 31 }, P[7] = { 30, 17, 17, 30, 16, 16, 16 }, T[7] = { 31, 4, 4, 4, 4, 4, 4 }, H[7] = { 17, 17, 17, 31, 17, 17, 17 },
			A[7] = { 14, 17, 17, 31, 17, 17, 17 }, L[7] = { 16, 16, 16, 16, 16, 16, 31 }, M[7] = { 0, 0, 26, 21, 21, 21, 21 };
		switch (C) { case 'D': return D[r]; case 'E': return E[r]; case 'P': return P[r]; case 'T': return T[r]; case 'H': return H[r]; case 'A': return A[r]; case 'L': return L[r]; case 'm': return M[r]; }
		return 0;
	}
}

void AOWEarthship::TickGauge(float Dt)
{
	if (!Digits) return;
	GaugeT -= Dt;
	if (GaugeT > 0.f) return;
	GaugeT = 0.1f;
	const float Alt = float(GetActorTransform().TransformPosition(FVector(60, 0, 235)).Z) * 0.01f;
	const FString Dp = FString::Printf(TEXT("%.1f"), FMath::Max(0.f, Depth)), Al = FString::Printf(TEXT("%.1f"), FMath::Abs(Alt) < 0.05f ? 0.f : Alt);
	if (Dp + Al == GaugeWas) return;
	GaugeWas = Dp + Al;
	const float R = ESJ::DepthR * 100.f;
	FMiniMesh M;
	// x to the right of the reader, y up the face, in centimetres.
	auto Bar = [&](const FVector2D& A, const FVector2D& B, float w, const FLinearColor& K)
	{
		const FVector2D d = (B - A).GetSafeNormal(), n(-d.Y * w, d.X * w), e = d * w;
		auto P = [&](const FVector2D& Q) { return FVector(-0.2f, -Q.X, Q.Y); };
		// pointed ends, as such figures have
		Quad(M, P(A), P(A + e + n), P(A + e - n), P(A), K); Quad(M, P(A + e + n), P(B - e + n), P(B - e - n), P(A + e - n), K); Quad(M, P(B), P(B - e - n), P(B - e + n), P(B), K);
	};
	auto Word = [&](const FString& S, FVector2D At, float Px, const FLinearColor& K)
	{
		for (const TCHAR C : S)
		{
			for (int32 r = 0; r < 7; ++r) for (int32 c = 0; c < 5; ++c) if (Row(C, r) & (16 >> c))
			{
				const FVector2D Q = At + FVector2D(c, 6 - r) * Px; const float h = Px * 0.46f;
				Quad(M, FVector(-0.2f, -(Q.X - h), Q.Y - h), FVector(-0.2f, -(Q.X - h), Q.Y + h), FVector(-0.2f, -(Q.X + h), Q.Y + h), FVector(-0.2f, -(Q.X + h), Q.Y - h), K);
			}
			At.X += Px * 6.2f;
		}
	};
	auto Number = [&](const FString& S, float Right, float Y, float H, const FLinearColor& K)
	{
		const float W = H * 0.52f, w = H * 0.078f, g = H * 0.02f, Step = W + H * 0.24f;
		const FLinearColor Off = K * 0.010f;
		float X = Right - W;
		for (int32 i = S.Len() - 1; i >= 0; --i)
		{
			if (S[i] == '.') { const FVector2D Q(X + W + H * 0.12f, Y + w * 0.6f); Bar(Q - FVector2D(w * 1.2f, 0), Q + FVector2D(w * 1.2f, 0), w * 1.1f, K); continue; }
			const FVector2D a(X, Y + H), b(X + W, Y + H), c(X + W, Y + H * 0.5f), d(X + W, Y), e(X, Y), f(X, Y + H * 0.5f);
			const FVector2D Sg[7][2] = { { a, b }, { b, c }, { c, d }, { d, e }, { e, f }, { f, a }, { f, c } };
			const uint8 St = Strokes(S[i]);
			for (int32 k = 0; k < 7; ++k) { const FVector2D u = (Sg[k][1] - Sg[k][0]).GetSafeNormal() * (g + w * 0.35f); Bar(Sg[k][0] + u, Sg[k][1] - u, w, (St >> k) & 1 ? K : Off); }
			X -= Step;
		}
	};
	const FLinearColor Am(0.75f, 0.24f, 0.03f), Cy(0.08f, 0.50f, 0.65f);
	const float H = R * 0.40f;
	Number(Dp, R * 0.48f, R * 0.12f, H, Am); Word(TEXT("DEPTH"), FVector2D(-R * 0.34f, R * 0.65f), R * 0.023f, Am); Word(TEXT("m"), FVector2D(R * 0.62f, R * 0.12f), R * 0.026f, Am);
	Number(Al, R * 0.48f, -R * 0.52f, H, Cy); Word(TEXT("ALT"), FVector2D(-R * 0.20f, -R * 0.83f), R * 0.023f, Cy); Word(TEXT("m"), FVector2D(R * 0.62f, -R * 0.52f), R * 0.026f, Cy);
	Bar(FVector2D(-R * 0.80f, 0), FVector2D(R * 0.80f, 0), R * 0.006f, FLinearColor(0.10f, 0.12f, 0.12f));
	Digits->ClearAllMeshSections();
	Digits->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, M.C, {}, false);
	Digits->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mars/Mat/M_MARS_Digit_v1.M_MARS_Digit_v1")));
}

void AOWEarthship::MarkDanger(FVector P) { World->Dangers.Add(P); }

FString AOWEarthship::RadarState() const
{
	auto Num = [](const UProceduralMeshComponent* P) { return P && P->GetNumSections() ? const_cast<UProceduralMeshComponent*>(P)->GetProcMeshSection(0)->ProcIndexBuffer.Num() / 6 : 0; };
	return FString::Printf(TEXT("world %d quads, things %d, dug %d"), Num(Mini[0]), Num(MiniThings[0]), Num(MiniDug[0]));
}

void AOWEarthship::Quad(FMiniMesh& M, const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& K)
{
	const int32 i = M.V.Num();
	M.V.Append({ A, B, C, D }); M.UV.Append({ FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) }); M.C.Append({ K, K, K, K });
	const FVector N = FVector::CrossProduct(C - A, B - A).GetSafeNormal(); M.N.Append({ N, N, N, N });
	M.T.Append({ i, i + 1, i + 2, i, i + 2, i + 3 });
}

// Surface nets on a lattice fixed in the world, so that the lines stay where they are while the ship goes by.
void AOWEarthship::BuildMini()
{
	const float Cl = Radar.Step;
	const int32 n = FMath::CeilToInt((Radar.Range + 2.5f * Cl) / Cl) * 2;
	auto At = [&](int32 x, int32 y, int32 z) { return (z * n + y) * n + x; };
	TArray<FVector> P; P.SetNumUninitialized(n * n * n);
	TArray<int8> Has; Has.SetNumZeroed(n * n * n);
	for (int32 z = 0; z + 1 < n; ++z) for (int32 y = 0; y + 1 < n; ++y) for (int32 x = 0; x + 1 < n; ++x)
	{
		float c[8]; int32 Sg = 0;
		for (int32 i = 0; i < 8; ++i) { c[i] = MiniD[At(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2))]; Sg |= (c[i] < 0.f) << i; }
		if (Sg == 0 || Sg == 255) continue;
		FVector Q = FVector::ZeroVector; int32 m = 0;
		for (int32 i = 0; i < 8; ++i) for (int32 a = 0; a < 3; ++a)
		{
			const int32 j = i | (1 << a);
			if (j == i || (c[i] < 0.f) == (c[j] < 0.f)) continue;
			FVector E(i & 1, (i >> 1) & 1, i >> 2); E[a] += c[i] / (c[i] - c[j]);
			Q += E; ++m;
		}
		P[At(x, y, z)] = (FVector(x, y, z) + Q / m) * Cl; Has[At(x, y, z)] = 1;
	}
	FMiniMesh M;
	const FLinearColor Ks[4] = { FLinearColor(0.95f, 0.50f, 0.16f, 0.f), FLinearColor(1.f, 0.78f, 0.22f, 0.f), FLinearColor(0.08f, 0.85f, 0.65f, 0.f), FLinearColor(0.10f, 0.55f, 1.f, 0.f) };   // the surface; home; the other hollows
	for (int32 z = 1; z + 1 < n; ++z) for (int32 y = 1; y + 1 < n; ++y) for (int32 x = 1; x + 1 < n; ++x)
	{
		const bool s0 = MiniD[At(x, y, z)] < 0.f;
		for (int32 a = 0; a < 3; ++a)
		{
			const FIntVector S(a == 0, a == 1, a == 2);
			if ((MiniD[At(x + S.X, y + S.Y, z + S.Z)] < 0.f) == s0) continue;
			const int32 b = (a + 1) % 3, e = (a + 2) % 3;
			FIntVector B(0, 0, 0), E(0, 0, 0); B[b] = 1; E[e] = 1;
			const int32 q[4] = { At(x, y, z), At(x - B.X, y - B.Y, z - B.Z), At(x - B.X - E.X, y - B.Y - E.Y, z - B.Z - E.Z), At(x - E.X, y - E.Y, z - E.Z) };
			if (!Has[q[0]] || !Has[q[1]] || !Has[q[2]] || !Has[q[3]]) continue;
			const uint8 K = s0 ? MiniK[At(x, y, z)] : MiniK[At(x + S.X, y + S.Y, z + S.Z)];
			// It is seen from the open side; from the earth's side it is only a breath. That cuts the near wall away.
			if (s0) Quad(M, P[q[0]], P[q[1]], P[q[2]], P[q[3]], Ks[FMath::Min<int32>(K, 3)]);
			else Quad(M, P[q[0]], P[q[3]], P[q[2]], P[q[1]], Ks[FMath::Min<int32>(K, 3)]);
		}
	}
	MiniAt = FVector(MiniO) * Cl;   // hung by this corner every tick
	Give(Mini, M);
}

void AOWEarthship::Give(TObjectPtr<UProceduralMeshComponent>* To, const FMiniMesh& M)
{
	for (int32 g = 0; g < 2; ++g)
	{
		To[g]->ClearAllMeshSections();
		if (!M.V.Num()) continue;
		To[g]->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, M.C, {}, false);
		To[g]->SetMaterial(0, MiniMat[g]);
	}
}

// What has been dug from the ship on foot, and the room its tail holds open.
void AOWEarthship::DrawDug()
{
	const int32 Now = Dug ? Dug->Changes : 0;
	if (Now == DugWas) return;
	DugWas = Now;
	FMiniMesh M;
	DugAt = GetActorLocation();
	const FTransform T = GetActorTransform();
	if (Dug) Dug->Net([&](const FVector& A, const FVector& B, const FVector& C, const FVector& D)
	{
		// Not the bore the hull lies in.
		const FVector L = T.InverseTransformPosition((A + C) * 0.5f);
		if (L.X > -600.f && FVector2D(L.Y, L.Z - 245.f).Size() < 290.f) return;
		Quad(M, A - DugAt, B - DugAt, C - DugAt, D - DugAt, FLinearColor(0.03f, 1.f, 0.10f, 0.6f));
	});
	Give(MiniDug, M);
}

// What lies about: each a small net of its own. Red would hurt, yellow is built, pale is worth having, grey is stone, green is you.
void AOWEarthship::DrawThings(const FVector& O)
{
	FMiniMesh M;
	auto Ball = [&](const FVector& C, float R, float Flat, const FLinearColor& K, bool bBox, int32 Seed)
	{
		for (int32 f = 0; f < 6; ++f)
		{
			const int32 a = f / 2, b = (a + 1) % 3, c = (a + 2) % 3, n = bBox ? 1 : 2; const float Sg = f & 1 ? 1.f : -1.f;
			auto Pt = [&](int32 i, int32 j)
			{
				FVector P; P[a] = Sg; P[b] = -1.f + 2.f * i / n; P[c] = -1.f + 2.f * j / n;
				if (!bBox) { P.Normalize(); P *= 0.82f + 0.34f * FMath::Frac(FMath::Sin(float(P.X * 12.9f + P.Y * 78.2f + P.Z * 37.7f + Seed)) * 43758.5f) * (Seed ? 1.f : 0.5f); }
				else P *= 0.6f;
				return C - O + FVector(P.X, P.Y, P.Z * Flat) * R;
			};
			for (int32 i = 0; i < n; ++i) for (int32 j = 0; j < n; ++j) Quad(M, Pt(i, j), Pt(i + 1, j), Pt(i + 1, j + 1), Pt(i, j + 1), K);
		}
	};
	const float Rg2 = FMath::Square(Radar.Range);
	int32 k = 0;
	for (int32 i = 0; i < World->Rocks.Num() && k < 120; ++i) { const FEarthRock& S = World->Rocks[i]; if (!S.bGone && FVector::DistSquared(S.P, O) < Rg2 && S.R > 60.f) { Ball(S.P, FMath::Max(S.R, 110.f), 1.f, FLinearColor(0.10f, 0.105f, 0.11f, 1.f), false, i + 1); ++k; } }
	k = 0;
	for (const FEarthSalvage& S : World->Salvage) if (!S.bAboard && S.Mesh && !S.bModule && k < 60 && FVector::DistSquared(S.Mesh->GetComponentLocation(), O) < Rg2) { Ball(S.Mesh->GetComponentLocation(), 120.f, 1.f, FLinearColor(0.55f, 1.f, 1.f, 1.f), true, 0); ++k; }
	for (const FVector& P : World->Dangers) if (FVector::DistSquared(P, O) < Rg2) Ball(P, 320.f, 1.f, FLinearColor(1.f, 0.04f, 0.02f, 1.f), false, 7);
	const FVector Hm = World->Home();
	for (int32 i = 0; i < 9; ++i)
	{
		const float A = 0.62f + (2 * PI - 1.24f) * i / 8, Rr = 1550.f + 220.f * (i % 2);
		Ball(FVector(Hm.X + Rr * FMath::Cos(A), Hm.Y - Rr * FMath::Sin(A) * 0.86f, Hm.Z + 60.f), 330.f, 0.9f, FLinearColor(1.f, 0.62f, 0.05f, 1.f), false, 0);
	}
	if (Crew == ECrew::Foot) Ball(Man->GetActorLocation(), 170.f, 1.3f, FLinearColor(0.1f, 1.f, 0.2f, 1.f), true, 0);
	Give(MiniThings, M);
	ThingsAt = O;
}

void AOWEarthship::TickRadar(float Dt)
{
	if (!Mini[0]) return;
	const bool bShow = Cabin->IsVisible();
	for (auto& P : GlobeParts) if (P->IsVisible() != bShow) P->SetVisibility(bShow);
	if (!bShow) return;
	TickGauge(Dt);
	const FTransform T = GetActorTransform();
	const FVector O = T.TransformPosition(FVector(60, 0, 235));
	const float Cl = Radar.Step;
	const int32 n = FMath::CeilToInt((Radar.Range + 2.5f * Cl) / Cl) * 2;
	if (MiniZ < 0)
	{
		const FIntVector Or(FMath::RoundToInt(O.X / Cl) - n / 2, FMath::RoundToInt(O.Y / Cl) - n / 2, FMath::RoundToInt(O.Z / Cl) - n / 2);
		MiniO = Or; MiniZ = 0; MiniD.SetNumUninitialized(n * n * n); MiniK.SetNumUninitialized(n * n * n);
		MiniH.SetNumUninitialized(n * n);
		for (int32 y = 0; y < n; ++y) for (int32 x = 0; x < n; ++x) MiniH[y * n + x] = AOWEarthWorld::H((Or.X + x) * Cl, (Or.Y + y) * Cl);
	}
	const bool bFirstLook = Mini[0]->GetNumSections() == 0;
	for (int32 q = 0; q < (bFirstLook ? n : 3) && MiniZ < n; ++q, ++MiniZ) for (int32 y = 0; y < n; ++y) for (int32 x = 0; x < n; ++x)
	{
		// Below nothing: open. How far into the earth, as near as makes no difference.
		const FVector P = FVector(MiniO + FIntVector(x, y, MiniZ)) * Cl;
		float D = MiniH[y * n + x] - P.Z; uint8 K = 0;
		for (int32 h = 0; h < World->Hollows.Num(); ++h)
		{
			const FEarthHollow& Hw = World->Hollows[h];
			const float S = FMath::Max((float(((P - Hw.C) / Hw.R).Size()) - 1.f) * float(Hw.R.GetMin()), Hw.Floor - float(P.Z));
			if (S < D) { D = S; K = h ? 2 + (h & 1) : 1; }
		}
		MiniD[(MiniZ * n + y) * n + x] = D; MiniK[(MiniZ * n + y) * n + x] = K;
	}
	if (MiniZ >= n) { BuildMini(); MiniZ = -1; }
	if ((ThingT -= Dt) <= 0.f) { ThingT = 0.2f; DrawThings(O); DrawDug(); }
	for (int32 g = 0; g < 2; ++g)
	{
		const FVector G = T.TransformPosition(U(ESJ::GlobeAt[g]));
		const float k = ESJ::GlobeR[g] * 100.f / (g ? Near : Radar.Range);
		// On the desk it is a map: ahead is up, and it is looked down on, from right overhead.
		const FQuat Over = FRotationMatrix::MakeFromZX(Ud(ESJ::DeskN), FVector(1, 0, 0)).ToQuat();
		const FQuat Q = g ? T.GetRotation() * Over * FRotator(0, T.Rotator().Yaw, 0).Quaternion().Inverse() : FQuat::Identity;
		auto Hang = [&](UProceduralMeshComponent* P, const FVector& At) { P->SetWorldLocationAndRotation(G + Q.RotateVector(At - O) * k, Q); P->SetWorldScale3D(FVector(k)); };
		Hang(Mini[g], MiniAt); Hang(MiniThings[g], ThingsAt); Hang(MiniDug[g], DugAt);
		MiniShip[g]->SetWorldRotation(Q * T.GetRotation());
		const FVector Up = Q.GetUpVector();
		MiniMat[g]->SetVectorParameterValue(TEXT("Up"), FLinearColor(Up.X, Up.Y, Up.Z));
		for (UMaterialInstanceDynamic* M : { MiniMat[g].Get(), ShipMat[g].Get() }) M->SetVectorParameterValue(TEXT("Center"), FLinearColor(G.X, G.Y, G.Z));
	}
}

// ---- the sockets -----------------------------------------------------------------------------------------------------------

int32 AOWEarthship::SocketCount() const { return UE_ARRAY_COUNT(ESJ::Sock); }

void AOWEarthship::BuildModules()
{
	if (!bFurnished) return;
	for (const FKit& K : Kits)
	{
		FEarthSalvage S;
		S.Mesh = Part(K.Mesh, FVector::ZeroVector);
		S.Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic")); S.Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		S.What = K.What; S.bModule = true; S.bWall = K.bWall; S.bAboard = true; S.Sock = K.Sock; S.In = K.At;
		S.Tall = S.Mesh->GetStaticMesh() ? S.Mesh->GetStaticMesh()->GetBounds().BoxExtent.Z * 2.f : 60.f;
		S.Mesh->SetRelativeLocationAndRotation(K.At + FVector(0, 0, K.bWall ? 4 : 5), FRotator(0, K.At.X * 0.1f, 0));
		S.Turn = 1.f;
		if (FString(K.Mesh) == TEXT("mod_lamp"))
		{
			UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
			P->SetupAttachment(S.Mesh); P->SetRelativeLocation(FVector(0, 12, 30)); P->SetIntensityUnits(ELightUnits::Unitless); P->SetIntensity(1400.f); P->SetAttenuationRadius(420.f); P->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f)); P->SetCastShadows(false); P->SetSourceRadius(8.f);
			P->RegisterComponent(); P->SetVisibility(K.Sock >= 0); Keep.Add(P); S.Light = P;
		}
		CabinParts.Add(S.Mesh);
		World->Salvage.Add(S);
	}
}

int32 AOWEarthship::SocketLookedAt(bool& bTaken) const
{
	bTaken = false;
	if (Crew != ECrew::Cabin) return INDEX_NONE;
	const FTransform T = GetActorTransform();
	const FVector E = T.InverseTransformPosition(Cam->GetComponentLocation()), F = T.InverseTransformVectorNoScale(Cam->GetForwardVector());
	int32 Best = INDEX_NONE; float BD = 1.f;
	for (int32 i = 0; i < SocketCount(); ++i)
	{
		const FVector D = U(ESJ::Sock[i][0]) - E;
		const float t = FVector::DotProduct(D, F);
		if (t < 10.f || t > 250.f) continue;
		const float Off = (D - F * t).Size() / (24.f + 0.05f * t);
		if (Off < BD) { BD = Off; Best = i; }
	}
	if (Best != INDEX_NONE) for (int32 i = 0; i < World->Salvage.Num(); ++i) if (i != Held && World->Salvage[i].Sock == Best) bTaken = true;
	return Best;
}

bool AOWEarthship::SocketWall(int32 i) const { return FMath::Abs(ESJ::Sock[i][2].Z) < 0.5; }

FVector AOWEarthship::SocketAt(int32 i) const { return U(ESJ::Sock[i][0]); }

/** E with a module in the arms and a socket in front: in with it. True when that was what E meant. */
bool AOWEarthship::FitModule()
{
	if (Held == INDEX_NONE || !World->Salvage[Held].bModule) return false;
	bool bTaken; const int32 i = SocketLookedAt(bTaken);
	if (i == INDEX_NONE) return false;
	FEarthSalvage& S = World->Salvage[Held];
	if (bTaken) { Say(TEXT("There's something in it.")); return true; }
	if (SocketWall(i) != S.bWall) { Say(S.bWall ? TEXT("This one hangs on the wall.") : TEXT("This one stands on the floor.")); return true; }
	for (int32 k = 0; k < World->Salvage.Num(); ++k) { const FEarthSalvage& O = World->Salvage[k]; if (k != Held && O.bAboard && O.Sock < 0 && !S.bWall && FVector::Dist2D(O.In, SocketAt(i)) < 62.f) { Say(FString::Printf(TEXT("The %s is in the way."), *O.What.ToLower())); return true; } }
	S.Sock = i; S.Turn = 0.f; S.bAboard = true;
	S.Mesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
	S.Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Held = INDEX_NONE; Synth.Knock = 0.12f;
	return true;
}

void AOWEarthship::TickModules(float Dt)
{
	for (FEarthSalvage& S : World->Salvage)
	{
		if (!S.bModule || S.Sock < 0) continue;
		// Dropped in, then a short turn to lock it: the corners have to pass the ribs.
		const float Was = S.Turn;
		S.Turn = FMath::Min(1.f, S.Turn + Dt / 0.55f);
		if (Was < 1.f && S.Turn >= 1.f) { Synth.Knock = 0.3f; if (S.Light) S.Light->SetVisibility(true); }
		const FVector X = Ud(ESJ::Sock[S.Sock][1]), Z = Ud(ESJ::Sock[S.Sock][2]);
		const float Down = FMath::SmoothStep(0.f, 0.45f, S.Turn), Tw = FMath::SmoothStep(0.45f, 1.f, S.Turn);
		S.In = U(ESJ::Sock[S.Sock][0]) + Z * (6.6f * (1.f - Down) + 0.4f * (1.f - Tw));   // the ramps draw it the last four millimetres
		S.Mesh->SetRelativeLocationAndRotation(S.In, FQuat(Z.GetSafeNormal(), FMath::DegreesToRadians(13.f * (1.f - Tw))) * FRotationMatrix::MakeFromZX(Z, X).ToQuat());
	}
}

// ---- the chamber -----------------------------------------------------------------------------------------------------------

float AOWEarthship::ChamberSd(const FVector& W, float Grow) const
{
	const FVector L = GetActorTransform().InverseTransformPosition(W) - FVector(-613.f - 225.f, 0, 245.f);
	const FVector R = FVector(370, 320, 270) * FMath::Max(0.05f, Grow);
	const float k = (L / R).Size();
	return FMath::Max((k - 1.f) * float(R.GetMin()), float(ChamberFloor - W.Z));
}

/** Why the chamber cannot be opened here, or nothing. */
FString AOWEarthship::NoChamber() const
{
	const FVector C = GetActorTransform().TransformPosition(FVector(-838, 0, 245));
	if (AOWEarthWorld::H(C.X, C.Y) - C.Z < 700.f) return TEXT("Too near the surface. The roof would come in.");
	for (const FEarthHollow& K : World->Hollows) if (((C - K.C) / (K.R + FVector(650))).Size() < 1.f) return TEXT("There's a hollow behind it. The wall would go.");
	for (const FEarthRock& K : World->Rocks) if (!K.bGone && FVector::Dist(K.P, C) < K.R + 390.f) return TEXT("Stone behind the tail. Move off a little.");
	return FString();
}

void AOWEarthship::TickDig(float Dt)
{
	const bool bHere = bSoil && RampA > 0.f;
	if (bHere && !Dug)
	{
		FActorSpawnParameters Sp; Sp.Owner = this;
		Dug = GetWorld()->SpawnActor<AOWDig>(AOWDig::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Sp);
	}
	if (!Dug) return;
	if (!bHere)
	{
		if (Dug->Any()) { Dug->Clear(); for (auto& P : Props) P->DestroyComponent(); Props.Reset(); Synth.Knock = 0.8f; Jolt = FMath::Max(Jolt, 0.6f); DigA = 0.f; }
		return;
	}
	const FTransform T = GetActorTransform();
	const FVector C = T.TransformPosition(FVector(-838, 0, 245));
	if (!Dug->Holds.Num())
	{
		// Where the ship is there is no earth: seen from the chamber, its inside is its inside.
		const FVector Mid0 = T.TransformPosition(FVector(-90, 0, 245));
		Dug->Open(Mid0, 560.f, [&](const FVector& W) { const FVector L = T.InverseTransformPosition(W); return FMath::Max(float(FVector2D(L.Y, L.Z - 245.f).Size()) - 150.f, FMath::Max(float(L.X) - 480.f, -630.f - float(L.X))); });
		ChamberFloor = float(T.TransformPosition(FVector(-620, 0, 122)).Z) - 62.f;
		Dug->Holds = { { C, 620.f } };
		const FString& Ly = World->LayerAt(C).Name;
		Dug->Stand = Ly == TEXT("Clay") ? 110.f : Ly == TEXT("Topsoil") ? 55.f : Ly == TEXT("Gravel") ? 70.f : 90.f;
		DigA = 0.f;
		World->Bury(C, 480.f, 1300.f, GetActorTransform());
	}
	// The petals push it open as they spread.
	if (RampA > DigA + 0.04f || (RampA >= 1.f && DigA < 1.f))
	{
		DigA = RampA;
		const float G = FMath::SmoothStep(0.25f, 1.f, RampA);
		Dug->Open(C, 400.f, [&](const FVector& W) { return ChamberSd(W, G) - 10.f * FMath::PerlinNoise3D(W * 0.012f); });
		if (RampA < 1.f) { Jolt = FMath::Max(Jolt, 0.25f); Synth.Knock = FMath::Max(Synth.Knock, 0.1f); for (int32 i = 0; i < 4; ++i) World->Dust(C + FMath::VRand() * 220.f * G, FVector(0, 0, -20), 70.f, 0.3f); }
	}
	DustT -= Dt;
	if (DustT <= 0.f) { DustT = 0.12f; for (const FVector& P : Dug->Crumbling) if (FMath::FRand() < 0.25f) World->Dust(P + FMath::VRand() * 30.f, FVector(0, 0, -60), 34.f, 0.35f); }
	// What was buried drops when the earth under it is gone.
	for (FEarthSalvage& S : World->Salvage)
	{
		if (!S.bBuried || S.bAboard || (Held != INDEX_NONE && &S == &World->Salvage[Held])) continue;
		const FVector P = S.Mesh->GetComponentLocation();
		if (Dug->Solid(P + FVector(0, 0, S.Tall * 0.5f))) continue;
		float Dz = 0.f;
		while (Dz < 400.f && !Dug->Solid(P - FVector(0, 0, Dz + 2.f))) Dz += 4.f;
		if (Dz > 5.f) { S.Fall = FMath::Min(600.f, S.Fall + 371.f * Dt); S.P = P - FVector(0, 0, FMath::Min(Dz, S.Fall * Dt)); S.Mesh->SetWorldLocation(S.P); } else S.Fall = 0.f;
	}
	if (Crew == ECrew::Foot && Man->IsOn()) Work(Dt);
}

// Bare hands, one after the other, for as long as the left button is down. The earth gives when a hand goes in, not before.
// R sets a prop or takes it back.
void AOWEarthship::Work(float Dt)
{
	const bool bHands = Held == INDEX_NONE && !Man->IsClimbing();
	bool bDo = bDebugDig;
	FVector E, F; Eyes(E, F);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		bDo |= PC->IsInputKeyDown(EKeys::LeftMouseButton);
		if (PC->WasInputKeyJustPressed(EKeys::R)) SetProp();
	}
	bDo &= bHands;
	if (bDo && Bite <= 0.f) { DigAt = 0.12f; bStruck[0] = bStruck[1] = false; }
	Bite = bHands ? FMath::Clamp(Bite + Dt * (bDo ? 6.5f : -4.f), 0.f, 1.f) : 0.f;
	if (Bite <= 0.f) return Buried(Dt);
	const float Was = DigAt;
	DigAt += Dt / 0.86f;
	if (DebugDigAt >= 0.f) { DigAt = DebugDigAt; return Buried(Dt); }
	bool bIn = false;
	for (const float At : { 0.36f, 0.86f }) bIn |= Was < At && DigAt >= At;
	if (DigAt >= 1.f) DigAt -= 1.f;
	if (bDo && bIn)
	{
		float t = 20.f;
		while (t < 215.f && !Dug->Solid(E + F * t)) t += 8.f;
		const FVector P = E + F * t, L = GetActorTransform().InverseTransformPosition(P);
		const bool bHull = L.X > -640.f && FVector2D(L.Y, L.Z - 240.f).Size() < 265.f && L.X < 800.f;
		if (t < 215.f && bHull) Synth.Knock = 0.2f;
		else if (t < 215.f && (AOWEarthWorld::H(P.X, P.Y) - P.Z < 250.f || World->HollowAt(P + F * 130.f) != INDEX_NONE)) { ++Refused; if (NoteTime <= 0.f) Say(World->HollowAt(P + F * 130.f) != INDEX_NONE ? TEXT("It rings hollow. Open ground on the other side.") : TEXT("Loose sand. Any higher and it all comes in.")); }
		else if (t < 215.f)
		{
			// A stroke opens the way as tall as whoever makes it, with a floor to walk on: level, or sloping when looking up or down.
			const FVector Sd = FVector::CrossProduct(FVector::UpVector, F).GetSafeNormal() * (DigAt < 0.5f ? -7.f : 7.f);
			const FVector Ft = Man->Feet(), Fl = FVector(F.X, F.Y, 0).GetSafeNormal();
			const float Pt = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(float(F.Z), -1.f, 1.f))), Sl = FMath::Abs(Pt) < 12.f ? 0.f : FMath::Clamp((Pt - FMath::Sign(Pt) * 12.f) / 45.f, -0.6f, 0.6f);
			const float Far = FMath::Max(40.f, float(FVector::DotProduct(P - Ft, Fl)) + 26.f);
			Dug->Cut(Ft + Fl * 12.f + FVector(0, 0, 1), Ft + Fl * Far + Sd + FVector(0, 0, 1 + Sl * (Far - 12.f)), 68.f, bLowNow ? 150.f : 224.f);
			World->Dust(P + Sd, -F * 40.f + FMath::VRand() * 26.f, 34.f, 0.26f);
			for (int32 i = 0, n = 0; i < Dirt.Num() && n < 9; ++i) if (Dirt[i].Life <= 0.f) { ++n; FClod& D = Dirt[i]; D.P = P + Sd + FMath::VRand() * 14.f; D.V = -F * FMath::FRandRange(40.f, 130.f) + Sd * 8.f + FMath::VRand() * 60.f; D.Life = 1.4f; D.Size = FMath::FRandRange(0.05f, 0.14f); D.R = FMath::VRand().Rotation(); D.W = FRotator(200, 120, 60); }
			Synth.Knock = FMath::Max(Synth.Knock, 0.09f);
		}
	}
	Buried(Dt);
}

void AOWEarthship::Buried(float Dt)
{
	// Under a roof that has come down.
	const FVector Hd = Man->GetActorLocation();
	const FVector Lm = GetActorTransform().InverseTransformPosition(Hd);
	const bool bOut = Lm.X < -660.f || FVector2D(Lm.Y, Lm.Z - 240.f).Size() > 270.f;
	BuriedT = bOut && Dug->At(Hd) > 22.f && Dug->At(Hd + FVector(0, 0, 50)) > 22.f ? BuriedT + Dt : 0.f;
	if (BuriedT > 0.8f) { BuriedT = 0.f; Say(TEXT("The earth comes down on you. The line drags you back to the hatch.")); if (Held != INDEX_NONE) PutDown(); PutCabin(FVector(-490, 0, 0), 180.f, -5.f); Synth.Knock = 0.8f; }
}

void AOWEarthship::SetProp()
{
	if (Crew != ECrew::Foot || !Dug || !Dug->Any()) return;
	const FVector F = Man->Feet(), At = F + FRotator(0, FootYaw, 0).Vector() * 75.f;
	for (int32 i = 0; i < Props.Num(); ++i) if (FVector::Dist2D(Props[i]->GetComponentLocation(), At) < 70.f)
	{
		const FVector P = Props[i]->GetComponentLocation();
		Props[i]->DestroyComponent(); Props.RemoveAt(i);
		for (int32 h = Dug->Holds.Num() - 1; h > 0; --h) if (FVector::Dist(Dug->Holds[h].P, P + FVector(0, 0, 110)) < 5.f) Dug->Holds.RemoveAt(h);
		Synth.Knock = 0.15f;
		return;
	}
	if (Props.Num() >= 6) { Say(TEXT("That was the last of the props.")); return; }
	float Lo = 60.f, Hi = 60.f;
	const FVector M = At + FVector(0, 0, 60.f);
	if (Dug->Solid(M)) { Say(TEXT("No room to stand one here.")); return; }
	while (Lo > -160.f && !Dug->Solid(At + FVector(0, 0, Lo))) Lo -= 4.f;
	while (Hi < 360.f && !Dug->Solid(At + FVector(0, 0, Hi))) Hi += 4.f;
	const float H = Hi - Lo;
	if (H < 110.f || H > 340.f) { Say(H > 340.f ? TEXT("The roof's too high for it.") : TEXT("No room to stand one here.")); return; }
	UStaticMeshComponent* P = Part(TEXT("prop"), FVector::ZeroVector);
	P->AttachToComponent(Dug->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
	P->SetWorldLocationAndRotation(At + FVector(0, 0, Lo + 2.f), FRotator(0, FootYaw, 0));
	P->SetWorldScale3D(FVector(1, 1, (H - 3.f) / 208.f));
	P->SetCollisionProfileName(TEXT("BlockAllDynamic")); P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Props.Add(P);
	Dug->Holds.Add({ At + FVector(0, 0, Lo + 2.f + 110.f), 330.f });
	Synth.Knock = 0.3f;
	Say(FString::Printf(TEXT("%d props left."), 6 - Props.Num()));
}

// What is seen of the worker, and from where: every tick, in the ship and out of it.
void AOWEarthship::BodyView(float Dt)
{
	if (Crew != ECrew::Foot || !Dug) Bite = FMath::Max(0.f, Bite - Dt * 5.f);
	const bool bBody = Man->IsOn() && (Crew == ECrew::Foot || Crew == ECrew::Cabin);
	ThirdA = bBody && bThird ? FMath::Min(1.f, ThirdA + Dt * 4.f) : bBody ? FMath::Max(0.f, ThirdA - Dt * 4.f) : 0.f;
	if (bBody) { CrewCamera(); Man->Digging(Bite, DigAt, Crew == ECrew::Foot ? FootPitch : CabPitch, Cam->GetComponentTransform(), ThirdA < 0.25f && DebugCam.IsZero()); }
}

FString AOWEarthship::DigState() const
{
	return FString::Printf(TEXT("refused %d dug %d holds %d props %d open %d chamberfloor %.0f man in earth %.0f crumbling %d petals inside %d bent %d"), Refused, Dug ? Dug->Dug : -1, Dug ? Dug->Holds.Num() : 0, Props.Num(), Dug && Dug->Any(), ChamberFloor, Dug ? Dug->At(Man->GetActorLocation()) : 0.f, Dug ? Dug->Crumbling.Num() : 0, PetalHits, PetalBent);
}

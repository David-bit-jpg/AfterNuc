#include "OWDig.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
	constexpr int8 Full = 60;   // half centimetres per step: stored in units of 1 cm, kept within +-60
	FIntVector Key(const FIntVector& G) { return FIntVector(FMath::FloorToInt(G.X / 16.f), FMath::FloorToInt(G.Y / 16.f), FMath::FloorToInt(G.Z / 16.f)); }
	int32 Idx(const FIntVector& G, const FIntVector& K) { const FIntVector L = G - K * 16; return (L.Z * 16 + L.Y) * 16 + L.X; }
}

AOWDig::AOWDig()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

int8 AOWDig::Get(const FIntVector& G) const
{
	const FIntVector K = Key(G);
	const FChunk* C = Chunks.Find(K);
	return C ? C->D[Idx(G, K)] : Full;
}

AOWDig::FChunk& AOWDig::Make(const FIntVector& K)
{
	FChunk& C = Chunks.FindOrAdd(K);
	if (!C.D.Num()) C.D.Init(Full, N * N * N);
	return C;
}

float AOWDig::At(const FVector& P) const
{
	const FVector Q = P / Cell;
	const FIntVector G(FMath::FloorToInt(Q.X), FMath::FloorToInt(Q.Y), FMath::FloorToInt(Q.Z));
	const FVector F = Q - FVector(G);
	float V = 0.f;
	for (int32 i = 0; i < 8; ++i)
	{
		const FIntVector O(i & 1, (i >> 1) & 1, i >> 2);
		V += Get(G + O) * (O.X ? F.X : 1 - F.X) * (O.Y ? F.Y : 1 - F.Y) * (O.Z ? F.Z : 1 - F.Z);
	}
	return V;
}

// A lattice point belongs to one chunk, but the cells round it may belong to the neighbours: all of them are drawn again.
void AOWDig::Touch(const FIntVector& G)
{
	++Changes;
	for (int32 i = 0; i < 8; ++i)
	{
		const FIntVector K = Key(G - FIntVector(i & 1, (i >> 1) & 1, i >> 2) * 2);
		Make(K).bDirty = true;
	}
	Make(Key(G + FIntVector(1, 1, 1))).bDirty = true;
}

void AOWDig::Open(const FVector& C, float R, TFunctionRef<float(const FVector&)> Sd)
{
	const FIntVector A(FMath::FloorToInt((C.X - R) / Cell) - 2, FMath::FloorToInt((C.Y - R) / Cell) - 2, FMath::FloorToInt((C.Z - R) / Cell) - 2);
	const FIntVector B(FMath::CeilToInt((C.X + R) / Cell) + 2, FMath::CeilToInt((C.Y + R) / Cell) + 2, FMath::CeilToInt((C.Z + R) / Cell) + 2);
	for (int32 z = A.Z; z <= B.Z; ++z) for (int32 y = A.Y; y <= B.Y; ++y) for (int32 x = A.X; x <= B.X; ++x)
	{
		const FIntVector G(x, y, z);
		const float d = Sd(FVector(G) * Cell);
		if (d > 55.f) continue;
		const int8 v = int8(FMath::Clamp(d, -60.f, 60.f));
		if (v >= Get(G)) continue;
		Touch(G);
		const FIntVector K = Key(G);
		Make(K).D[Idx(G, K)] = v;
	}
}

void AOWDig::Dig(const FVector& P, float R)
{
	// Torn out, not scooped: the edge of the hole is rough.
	Open(P, R + 30.f, [&](const FVector& Q) { return FVector::Dist(P, Q) - R - 17.f * FMath::PerlinNoise3D(Q * 0.013f) - 7.f * FMath::PerlinNoise3D(Q * 0.037f); });
	Nodes.Add({ P, R, 0.f });
	++Dug;
}

void AOWDig::Net(TFunctionRef<void(const FVector&, const FVector&, const FVector&, const FVector&)> Out) const
{
	constexpr int32 S = 4, M = N / S, W = M + 2;
	for (const auto& C : Chunks)
	{
		bool bOpen = false;
		for (const int8 v : C.Value.D) if (v < 0) { bOpen = true; break; }
		// A neighbour's skin may run along this one's edge: those are found from the neighbour's side or here, never twice.
		const FIntVector O = C.Key * N;
		float D[W + 1][W + 1][W + 1]; bool bIn = false, bOut = bOpen;
		for (int32 z = 0; z <= W; ++z) for (int32 y = 0; y <= W; ++y) for (int32 x = 0; x <= W; ++x) { const float v = Get(O + FIntVector(x - 1, y - 1, z - 1) * S); D[z][y][x] = v; (v < 0 ? bOut : bIn) = true; }
		if (!bIn || !bOut) continue;
		FVector P[W][W][W]; bool H[W][W][W];
		for (int32 z = 0; z < W; ++z) for (int32 y = 0; y < W; ++y) for (int32 x = 0; x < W; ++x)
		{
			float c[8]; int32 Sg = 0;
			for (int32 i = 0; i < 8; ++i) { c[i] = D[z + (i >> 2)][y + ((i >> 1) & 1)][x + (i & 1)]; Sg |= (c[i] < 0.f) << i; }
			H[z][y][x] = Sg != 0 && Sg != 255;
			if (!H[z][y][x]) continue;
			FVector Q = FVector::ZeroVector; int32 n = 0;
			for (int32 i = 0; i < 8; ++i) for (int32 a = 0; a < 3; ++a)
			{
				const int32 j = i | (1 << a);
				if (j == i || (c[i] < 0.f) == (c[j] < 0.f)) continue;
				FVector E(i & 1, (i >> 1) & 1, i >> 2); E[a] += c[i] / (c[i] - c[j]);
				Q += E; ++n;
			}
			P[z][y][x] = (FVector(O) + (FVector(x - 1, y - 1, z - 1) + Q / n) * S) * Cell;
		}
		for (int32 z = 1; z <= M; ++z) for (int32 y = 1; y <= M; ++y) for (int32 x = 1; x <= M; ++x)
		{
			const bool s0 = D[z][y][x] < 0.f;
			for (int32 a = 0; a < 3; ++a)
			{
				const FIntVector A(a == 0, a == 1, a == 2);
				if ((D[z + A.Z][y + A.Y][x + A.X] < 0.f) == s0) continue;
				const int32 b = (a + 1) % 3, e = (a + 2) % 3;
				FIntVector B(0, 0, 0), E(0, 0, 0); B[b] = 1; E[e] = 1;
				if (!H[z][y][x] || !H[z - B.Z][y - B.Y][x - B.X] || !H[z - B.Z - E.Z][y - B.Y - E.Y][x - B.X - E.X] || !H[z - E.Z][y - E.Y][x - E.X]) continue;
				const FVector &q0 = P[z][y][x], &q1 = P[z - B.Z][y - B.Y][x - B.X], &q2 = P[z - B.Z - E.Z][y - B.Y - E.Y][x - B.X - E.X], &q3 = P[z - E.Z][y - E.Y][x - E.X];
				if (s0) Out(q0, q1, q2, q3); else Out(q0, q3, q2, q1);
			}
		}
	}
}

void AOWDig::Cut(const FVector& A, const FVector& B, float R, float H)
{
	const FVector D = B - A; const float L2 = FMath::Max(1.f, float(D.SizeSquared2D())), Half = H * 0.5f;
	Open((A + B) * 0.5f + FVector(0, 0, Half), FMath::Sqrt(L2) * 0.5f + FMath::Abs(D.Z) * 0.5f + FMath::Max(R, Half) + 40.f, [&](const FVector& Q)
	{
		const float T = ((Q.X - A.X) * D.X + (Q.Y - A.Y) * D.Y) / L2, t = FMath::Clamp(T, 0.f, 1.f);
		const float Up = Q.Z - (A.Z + D.Z * FMath::Clamp(T, -0.3f, 1.4f));
		const float h = FVector2D(Q.X - A.X - D.X * t, Q.Y - A.Y - D.Y * t).Size(), v = FMath::Max(0.f, FMath::Abs(Up - Half) - (Half - R));
		// Torn out, not scooped, except underfoot.
		return FMath::Max(FMath::Sqrt(h * h + v * v) - R - 13.f * FMath::PerlinNoise3D(Q * 0.013f) - 7.f * FMath::PerlinNoise3D(Q * 0.037f), 4.f * FMath::PerlinNoise3D(Q * 0.02f) - Up);
	});
	Nodes.Add({ B + FVector(0, 0, Half), Half + 6.f, 0.f });
	++Dug;
}

void AOWDig::Fill(const FVector& C, float R, float By)
{
	const int32 r = FMath::CeilToInt(R / Cell) + 1;
	const FIntVector M(FMath::RoundToInt(C.X / Cell), FMath::RoundToInt(C.Y / Cell), FMath::RoundToInt(C.Z / Cell));
	for (int32 z = -r; z <= r; ++z) for (int32 y = -r; y <= r; ++y) for (int32 x = -r; x <= r; ++x)
	{
		const FIntVector G = M + FIntVector(x, y, z), K = Key(G);
		const FVector P = FVector(G) * Cell;
		FChunk* Ch = Chunks.Find(K);
		if (!Ch || FVector::Dist(P, C) > R + 20.f) continue;
		bool bHeld = false;
		for (const FHold& H : Holds) if (FVector::Dist(H.P, P) < H.R) { bHeld = true; break; }
		if (bHeld) continue;
		int8& V = Ch->D[Idx(G, K)];
		// Loose earth comes from above, so the roof sinks first.
		const int8 W = int8(FMath::Min(60.f, V + By * (P.Z > C.Z ? 1.5f : 0.7f)));
		if (W != V) { V = W; Touch(G); }
	}
}

void AOWDig::Clear()
{
	Chunks.Reset(); Nodes.Reset(); Holds.Reset(); Crumbling.Reset(); Dug = 0;
	for (auto& M : Meshes) if (M.Value) M.Value->DestroyComponent();
	Meshes.Reset(); ++Changes;
}

void AOWDig::Tick(float Dt)
{
	Super::Tick(Dt);
	SlowT += Dt;
	if (SlowT > 0.25f)
	{
		const float S = SlowT; SlowT = 0.f;
		Crumbling.Reset();
		for (int32 i = Nodes.Num() - 1; i >= 0; --i)
		{
			FNode& K = Nodes[i];
			bool bHeld = false;
			for (const FHold& H : Holds) if (FVector::Dist(H.P, K.P) < H.R) { bHeld = true; break; }
			if (bHeld) { K.Age = 0.f; continue; }
			K.Age += S;
			if (K.Age > Stand - 14.f && Crumbling.Num() < 12) Crumbling.Add(K.P + FVector(0, 0, K.R * 0.8f));
			if (K.Age > Stand) Fill(K.P, K.R + 25.f, 5.f);
			if (K.Age > Stand + 14.f) Nodes.RemoveAtSwap(i);
		}
	}
	// A few pieces a frame are drawn again; the rest wait.
	int32 Left = 4;
	TArray<FIntVector> Ks;
	for (auto& C : Chunks) if (C.Value.bDirty) { Ks.Add(C.Key); if (--Left <= 0) break; }
	for (const FIntVector& K : Ks) Mesh(K);
}

void AOWDig::Mesh(const FIntVector& K)
{
	Chunks[K].bDirty = false;
	const FIntVector O = K * N;
	// One vertex for every cell the skin passes through; one quad for every lattice edge it crosses.
	constexpr int32 W = N + 2;
	TArray<int8> D; D.SetNumUninitialized((W + 1) * (W + 1) * (W + 1));
	auto d = [&](int32 x, int32 y, int32 z) -> int8& { return D[((z + 1) * (W + 1) + y + 1) * (W + 1) + x + 1]; };
	bool bIn = false, bOut = false;
	for (int32 z = -1; z <= N + 1; ++z) for (int32 y = -1; y <= N + 1; ++y) for (int32 x = -1; x <= N + 1; ++x) { const int8 v = Get(O + FIntVector(x, y, z)); d(x, y, z) = v; (v < 0 ? bOut : bIn) = true; }
	TObjectPtr<UProceduralMeshComponent>& M = Meshes.FindOrAdd(K);
	if (!bIn || !bOut) { if (M) { M->ClearAllMeshSections(); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); } return; }
	TArray<int32> Id; Id.Init(-1, W * W * W);
	auto id = [&](int32 x, int32 y, int32 z) -> int32& { return Id[((z + 1) * W + y + 1) * W + x + 1]; };
	TArray<FVector> V, Nm; TArray<int32> T;
	for (int32 z = -1; z <= N; ++z) for (int32 y = -1; y <= N; ++y) for (int32 x = -1; x <= N; ++x)
	{
		float c[8]; int32 Sg = 0;
		for (int32 i = 0; i < 8; ++i) { c[i] = d(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2)); Sg |= (c[i] < 0.f) << i; }
		if (Sg == 0 || Sg == 255) continue;
		FVector P = FVector::ZeroVector; int32 n = 0;
		for (int32 i = 0; i < 8; ++i) for (int32 a = 0; a < 3; ++a)
		{
			const int32 j = i | (1 << a);
			if (j == i || (c[i] < 0.f) == (c[j] < 0.f)) continue;
			FVector E(i & 1, (i >> 1) & 1, i >> 2); E[a] += c[i] / (c[i] - c[j]);
			P += E; ++n;
		}
		id(x, y, z) = V.Num();
		V.Add((FVector(O + FIntVector(x, y, z)) + P / n) * Cell);
		const FVector G((c[1] + c[3] + c[5] + c[7]) - (c[0] + c[2] + c[4] + c[6]), (c[2] + c[3] + c[6] + c[7]) - (c[0] + c[1] + c[4] + c[5]), (c[4] + c[5] + c[6] + c[7]) - (c[0] + c[1] + c[2] + c[3]));
		Nm.Add((-G).GetSafeNormal());   // out of the earth, into the room
	}
	for (int32 z = 0; z < N; ++z) for (int32 y = 0; y < N; ++y) for (int32 x = 0; x < N; ++x)
	{
		const bool s0 = d(x, y, z) < 0;
		for (int32 a = 0; a < 3; ++a)
		{
			const FIntVector S(a == 0, a == 1, a == 2);
			if ((d(x + S.X, y + S.Y, z + S.Z) < 0) == s0) continue;
			const int32 b = (a + 1) % 3, e = (a + 2) % 3;
			FIntVector B(0, 0, 0), E(0, 0, 0); B[b] = 1; E[e] = 1;
			const int32 q[4] = { id(x, y, z), id(x - B.X, y - B.Y, z - B.Z), id(x - B.X - E.X, y - B.Y - E.Y, z - B.Z - E.Z), id(x - E.X, y - E.Y, z - E.Z) };
			if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
			if (s0) T.Append({ q[0], q[1], q[2], q[0], q[2], q[3] });
			else T.Append({ q[0], q[2], q[1], q[0], q[3], q[2] });
		}
	}
	if (!M)
	{
		M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		M->SetMobility(EComponentMobility::Movable);
		M->bUseComplexAsSimpleCollision = true;
		M->SetupAttachment(RootComponent);
		M->RegisterComponent();
		M->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		M->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase, 62.f));
		M->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Earth/Mat/M_ES_Soil_v5.M_ES_Soil_v5")));
	}
	M->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	M->CreateMeshSection_LinearColor(0, V, T, Nm, {}, {}, {}, true);
}

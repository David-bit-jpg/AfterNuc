#include "OWPixelTown.h"
#include "IsoSprite/IsoSpriteTypes.h"
#include "IsoSprite/IsoTileMapComponent.h"
#include "IsoSprite/IsoVisionComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

using namespace IsoSprite;

AOWPixelTown::AOWPixelTown()
{
	Map->bEnableVision = false;   // the 2D line-of-sight mask belongs to the sprite renderer
}

UStaticMesh* AOWPixelTown::MeshFor(const FString& Name)
{
	if (UStaticMesh** Found = MeshCache.Find(Name)) return *Found;
	UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Meshes/SM_%s.SM_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	MeshCache.Add(Name, M);
	return M;
}

UMaterialInterface* AOWPixelTown::LoadMat(const FString& Name)
{
	if (UMaterialInterface** Found = MatCache.Find(Name)) return *Found;
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Mat/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	MatCache.Add(Name, M);
	return M;
}

UInstancedStaticMeshComponent* AOWPixelTown::PoolFor(UStaticMesh* Mesh, bool bShadow, UMaterialInterface* Override, bool bGlass)
{
	// One pool per mesh + look: plain, a floor variant (Override), or the see-through glass copy.
	UObject* Key = bGlass ? static_cast<UObject*>(GetTransientPackage()) : static_cast<UObject*>(Override);
	if (UInstancedStaticMeshComponent** Found = Pools.Find(TPair<UStaticMesh*, UObject*>(Mesh, Key))) return *Found;
	UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	P->SetStaticMesh(Mesh);
	P->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the tile map's box colliders do collision
	P->SetCastShadow(bShadow && !bGlass);
	if (Override) P->SetMaterial(0, Override);
	if (bGlass) P->SetNumCustomDataFloats(1);   // wall direction, read by the glass material to drop end faces
	if (bGlass)
		for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i)
			if (UMaterialInterface* Src = Mesh->GetMaterial(i))
			{
				const FString N = Src->GetName();
				if (N.StartsWith(TEXT("MI_Px_"))) if (UMaterialInterface* G = LoadMat(TEXT("MI_PxG_") + N.RightChop(6))) P->SetMaterial(i, G);
			}
	P->SetupAttachment(RootComponent);
	P->SetUsingAbsoluteLocation(true); P->SetUsingAbsoluteRotation(true); P->SetUsingAbsoluteScale(true);
	P->RegisterComponent();
	Pools.Add(TPair<UStaticMesh*, UObject*>(Mesh, Key), P);
	Spawned.Add(P);
	return P;
}

void AOWPixelTown::Clear3D()
{
	for (UActorComponent* C : Spawned) if (IsValid(C)) C->DestroyComponent();
	Spawned.Reset();
	Pools.Reset();
	MatCache.Reset();
	Walls3D.Reset();
	Roofs3D.Reset();
}

void AOWPixelTown::PostBuild()
{
	Map->ClearSprites();   // keep the tile map's data and colliders, drop its 2D sprites
	Clear3D();
	const FIntPoint S = Map->Size;
	auto Cell = [&](int32 X, int32 Y) { return (X >= 0 && Y >= 0 && X < S.X && Y < S.Y) ? Y * S.X + X : INDEX_NONE; };
	// Floors: one 1 m tile model per cell, including the grass margin around the map.
	for (int32 Y = -Map->Margin; Y < S.Y + Map->Margin; ++Y)
		for (int32 X = -Map->Margin; X < S.X + Map->Margin; ++X)
		{
			const FName Kind = Map->GetFloor(X, Y);
			if (Kind.IsNone()) continue;
			UStaticMesh* M = MeshFor(TEXT("floor_") + Kind.ToString());
			if (!M) continue;
			// Variety: some cells use a variant tile (flowers, dry patch, cracks, oil, leaves ...), picked by a cell hash.
			UMaterialInterface* Var = nullptr;
			const uint32 H = HashCombine(GetTypeHash(X * 92821 + 7), GetTypeHash(Y * 68917 + 3));
			if ((H % 1000) < uint32(FloorVariantChance * 1000.f))
			{
				TArray<UMaterialInterface*> Vs;
				for (int32 v = 1; v <= 4; ++v)
					if (UMaterialInterface* Mi = LoadMat(FString::Printf(TEXT("MI_PxV_floor_%s_%d"), *Kind.ToString(), v))) Vs.Add(Mi);
				if (Vs.Num()) Var = Vs[(H / 1000) % Vs.Num()];
			}
			PoolFor(M, false, Var)->AddInstance(FTransform(CellToWorld(X, Y)), true);
		}
	// Building per cell (for "which house is the player in").
	CellBuilding3D.Init(INDEX_NONE, S.X * S.Y);
	const TArray<FIsoBuilding>& Blds = Map->GetBuildings();
	for (int32 b = 0; b < Blds.Num(); ++b)
		for (int32 Y = Blds[b].Min.Y; Y < Blds[b].Max.Y; ++Y)
			for (int32 X = Blds[b].Min.X; X < Blds[b].Max.X; ++X)
				if (Cell(X, Y) != INDEX_NONE) CellBuilding3D[Cell(X, Y)] = b;
	// Walls.
	for (const TPair<uint64, FIsoWall>& It : Map->GetWalls())
	{
		const FIsoWall& W = It.Value;
		UStaticMesh* M = MeshFor(W.Sprite.ToString());
		if (!M) continue;
		const FVector A = CellToWorld(W.Cell.X, W.Cell.Y);
		const FVector Along = W.Axis == EIsoWallAxis::X ? FVector(1, 0, 0) : FVector(0, 1, 0);
		const FVector Thick = W.Axis == EIsoWallAxis::X ? FVector(0, 10, 0) : FVector(10, 0, 0);
		FWall3D R;
		R.Pool = PoolFor(M);
		R.T = FTransform(A);
		R.Index = R.Pool->AddInstance(R.T, true);
		const FTransform Hidden(FQuat::Identity, A, FVector(0.0001f));
		if (UStaticMesh* Cut = MeshFor(W.Sprite.ToString() + TEXT("_cut"))) { R.CutPool = PoolFor(Cut); R.CutIndex = R.CutPool->AddInstance(Hidden, true); }
		R.GlassPool = PoolFor(M, false, nullptr, true);
		R.GlassIndex = R.GlassPool->AddInstance(Hidden, true);
		R.GlassPool->SetCustomDataValue(R.GlassIndex, 0, W.Axis == EIsoWallAxis::X ? 0.f : 1.f, false);
		R.Mid = A + Along * 50.f;
		R.Box = FBox(A - Thick, A + Along * 100.f + Thick + FVector(0, 0, 280));
		R.Building = W.Building;
		R.bAxisX = W.Axis == EIsoWallAxis::X;
		const int32 CA = R.bAxisX ? Cell(W.Cell.X, W.Cell.Y - 1) : Cell(W.Cell.X - 1, W.Cell.Y), CB = Cell(W.Cell.X, W.Cell.Y);
		R.RoomA = CA;   // cell indices for now, turned into room ids by BuildRuns3D
		R.RoomB = CB;
		Walls3D.Add(R);
	}
	BuildRooms3D();
	BuildRuns3D();
	// Props: four-heading props are heading 0 turned by d * 90 degrees about their anchor.
	for (const FIsoObject& O : Map->GetObjects())
	{
		const FString N = O.Sprite.ToString();
		float Yaw = 0.f;
		UStaticMesh* M = MeshFor(N);
		if (!M && N.Len() > 2 && N[N.Len() - 2] == TEXT('_') && FChar::IsDigit(N[N.Len() - 1]))
		{
			Yaw = 90.f * (N[N.Len() - 1] - TEXT('0'));
			M = MeshFor(N.LeftChop(1) + TEXT("0"));
		}
		if (!M) continue;
		PoolFor(M)->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), CellToWorld(O.Position.X, O.Position.Y)), true);
	}
	// Roofs: one component each so a whole roof can be hidden.
	for (int32 b = 0; b < Blds.Num(); ++b)
	{
		if (Blds[b].RoofSprite.IsNone()) continue;
		UStaticMesh* M = MeshFor(Blds[b].RoofSprite.ToString());
		if (!M) continue;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(RootComponent);
		C->SetUsingAbsoluteLocation(true); C->SetUsingAbsoluteRotation(true);
		C->SetWorldLocation(CellToWorld(Blds[b].Min.X, Blds[b].Min.Y));
		C->RegisterComponent();
		Spawned.Add(C);
		for (int32 i = 0; i < C->GetNumMaterials(); ++i)   // roofs ignore line of sight, as in the sprite version
			if (UMaterialInstanceDynamic* D = C->CreateDynamicMaterialInstance(i)) D->SetScalarParameterValue(TEXT("NoVis"), 1.f);
		Roofs3D.Add({ C, b, false });
	}
	// Line of sight (the sprite version's vision), drawn into the fixed textures every pixel material samples.
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		if (!Vision3D) { Vision3D = NewObject<UIsoVisionComponent>(this, TEXT("Vision3D")); Vision3D->RegisterComponent(); }
		Vision3D->TargetVis = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Pixel3D/Vision/RT_Vis.RT_Vis"));
		Vision3D->TargetSeen = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Pixel3D/Vision/RT_Seen.RT_Seen"));
		Vision3D->TargetInterior = LoadObject<UTextureRenderTarget2D>(nullptr, TEXT("/Game/Pixel3D/Vision/RT_Int.RT_Int"));
		Vision3D->ParamCollection = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Pixel3D/Vision/MPC_PixelVision.MPC_PixelVision"));
		Vision3D->Init(Map);
	}
	UE_LOG(LogTemp, Log, TEXT("PixelTown: %d model pools, %d walls, %d roofs"), Pools.Num(), Walls3D.Num(), Roofs3D.Num());
}

void AOWPixelTown::BuildRooms3D()
{
	// Rooms = flood fill inside each building, stopped by every wall edge (doorways included, as in the sprite map).
	const FIntPoint S = Map->Size;
	TSet<uint64> Edges;
	for (const TPair<uint64, FIsoWall>& It : Map->GetWalls()) Edges.Add(It.Key);
	auto Blocked = [&](int32 X, int32 Y, EIsoWallAxis Axis) { FIsoWall W; W.Cell = FIntPoint(X, Y); W.Axis = Axis;
		return Edges.Contains((uint64(uint32(W.Cell.X)) << 33) | (uint64(uint32(W.Cell.Y)) << 1) | uint64(W.Axis == EIsoWallAxis::Y)); };
	CellRoom3D.Init(INDEX_NONE, S.X * S.Y);
	int32 Next = 0;
	TArray<FIntPoint> Stack;
	for (int32 Y = 0; Y < S.Y; ++Y)
		for (int32 X = 0; X < S.X; ++X)
		{
			const int32 C0 = Y * S.X + X;
			if (CellBuilding3D[C0] == INDEX_NONE || CellRoom3D[C0] != INDEX_NONE) continue;
			const int32 Room = Next++, Bld = CellBuilding3D[C0];
			CellRoom3D[C0] = Room;
			Stack.Reset(); Stack.Add(FIntPoint(X, Y));
			while (Stack.Num())
			{
				const FIntPoint P = Stack.Pop();
				const struct { int32 DX, DY; bool bBlock; } Nb[4] = {
					{ 1, 0, Blocked(P.X + 1, P.Y, EIsoWallAxis::Y) }, { -1, 0, Blocked(P.X, P.Y, EIsoWallAxis::Y) },
					{ 0, 1, Blocked(P.X, P.Y + 1, EIsoWallAxis::X) }, { 0, -1, Blocked(P.X, P.Y, EIsoWallAxis::X) } };
				for (const auto& E : Nb)
				{
					const int32 NX = P.X + E.DX, NY = P.Y + E.DY;
					if (E.bBlock || NX < 0 || NY < 0 || NX >= S.X || NY >= S.Y) continue;
					const int32 C = NY * S.X + NX;
					if (CellRoom3D[C] != INDEX_NONE || CellBuilding3D[C] != Bld) continue;
					CellRoom3D[C] = Room;
					Stack.Add(FIntPoint(NX, NY));
				}
			}
		}
}

void AOWPixelTown::BuildRuns3D()
{
	// Whole walls: same building, axis and grid line, separating the same two spaces, touching end to end.
	TMap<FString, TArray<int32>> Lines;
	for (int32 i = 0; i < Walls3D.Num(); ++i)
	{
		FWall3D& W = Walls3D[i];
		W.RoomA = CellRoom3D.IsValidIndex(W.RoomA) ? CellRoom3D[W.RoomA] : INDEX_NONE;
		W.RoomB = CellRoom3D.IsValidIndex(W.RoomB) ? CellRoom3D[W.RoomB] : INDEX_NONE;
		const int32 Line = FMath::RoundToInt(W.bAxisX ? W.Mid.Y : W.Mid.X);
		Lines.FindOrAdd(FString::Printf(TEXT("%d_%d_%d_%d_%d"), W.Building, W.bAxisX ? 0 : 1, Line, FMath::Min(W.RoomA, W.RoomB), FMath::Max(W.RoomA, W.RoomB))).Add(i);
	}
	NumRuns3D = 0;
	for (TPair<FString, TArray<int32>>& L : Lines)
	{
		const bool bX = Walls3D[L.Value[0]].bAxisX;
		L.Value.Sort([&](int32 A, int32 B) { return bX ? Walls3D[A].Mid.X < Walls3D[B].Mid.X : Walls3D[A].Mid.Y < Walls3D[B].Mid.Y; });
		float Prev = -1e9f;
		for (const int32 i : L.Value)
		{
			const float P = bX ? Walls3D[i].Mid.X : Walls3D[i].Mid.Y;
			if (P - Prev > CellCm * 1.5f) ++NumRuns3D;
			Walls3D[i].Run = NumRuns3D - 1;
			Prev = P;
		}
	}
}

void AOWPixelTown::UpdateView3D(const FVector& Feet, const FVector& CameraForward, float FacingYaw, float DeltaTime)
{
	if (Vision3D) Vision3D->UpdateView(Feet, FacingYaw, DeltaTime);
	const FIntPoint S = Map->Size;
	const int32 PX = FMath::FloorToInt(Feet.X / CellCm), PY = FMath::FloorToInt(Feet.Y / CellCm);
	const int32 PB = (PX >= 0 && PY >= 0 && PX < S.X && PY < S.Y && CellBuilding3D.IsValidIndex(PY * S.X + PX)) ? CellBuilding3D[PY * S.X + PX] : INDEX_NONE;
	const FVector Fwd = CameraForward.GetSafeNormal();
	const FVector Flat = FVector(Fwd.X, Fwd.Y, 0.f).GetSafeNormal();
	const TArray<FIsoBuilding>& Blds = Map->GetBuildings();
	// Roofs: off for the house the player is in or right next to, and for any house that covers the player.
	for (FRoof3D& R : Roofs3D)
	{
		const FIsoBuilding& B = Blds[R.Building];
		const float M = R.bHidden ? 2.5f : 1.5f, X = Feet.X / CellCm, Y = Feet.Y / CellCm;   // hide at 1.5 m, show again only past 2.5 m
		bool bHide = R.Building == PB || (X > B.Min.X - M && X < B.Max.X + M && Y > B.Min.Y - M && Y < B.Max.Y + M);
		if (!bHide)
		{
			const FBox Box(FVector(B.Min.X * CellCm, B.Min.Y * CellCm, 0.f), FVector(B.Max.X * CellCm, B.Max.Y * CellCm, 600.f));
			// Covers the player, or any ground within RoofClearRadius around them (ground inside this house excluded).
			auto Covers = [&](const FVector& From) { const FVector End = From - Fwd * 5000.f; return FMath::LineBoxIntersection(Box, From, End, End - From); };
			bHide = Covers(Feet + FVector(0, 0, 20.f)) || Covers(Feet + FVector(0, 0, 170.f));
			for (int32 Ring = 1; Ring <= 3 && !bHide; ++Ring)
				for (int32 k = 0; k < 8 && !bHide; ++k)
				{
					const float A = k * PI / 4.f, Rr = RoofClearRadius * CellCm * Ring / 3.f;
					const FVector Q = Feet + FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, 5.f);
					if (Q.X > B.Min.X * CellCm && Q.X < B.Max.X * CellCm && Q.Y > B.Min.Y * CellCm && Q.Y < B.Max.Y * CellCm) continue;
					bHide = Covers(Q);
				}
		}
		// Hold: once hidden, the roof stays hidden until the reason has been gone for RoofHoldTime.
		R.Hold = bHide ? RoofHoldTime : R.Hold - DeltaTime;
		bHide = R.Hold > 0.f;
		if (bHide != R.bHidden) { R.bHidden = bHide; R.Comp->SetVisibility(!bHide); }
	}
	// Walls, same rules as the sprite version, for any camera direction. A piece is cut if
	//  (a) it is a wall of the room the player stands in, on the camera side of that room, or
	//  (b) it stands between the camera and the player.
	// Then the whole straight wall (run) it belongs to is cut. Outside, houses do not open up; only (b) applies.
	const int32 PCell = (PX >= 0 && PY >= 0 && PX < S.X && PY < S.Y) ? PY * S.X + PX : INDEX_NONE;
	const int32 PRoom = (PCell != INDEX_NONE && CellRoom3D.IsValidIndex(PCell)) ? CellRoom3D[PCell] : INDEX_NONE;
	const float PD = FVector::DotProduct(Feet, Flat);
	TArray<bool> RunCut;
	RunCut.Init(false, NumRuns3D);
	for (const FWall3D& W : Walls3D)
	{
		bool bCut = false;
		if (PRoom != INDEX_NONE && (W.RoomA == PRoom || W.RoomB == PRoom))
		{
			// Normal pointing from the wall into the player's room; the wall is on the camera side when that points away
			// from the camera (along the view direction).
			const FVector N = (W.bAxisX ? FVector(0, 1, 0) : FVector(1, 0, 0)) * (W.RoomB == PRoom ? 1.f : -1.f);
			bCut = FVector::DotProduct(N, Flat) > -0.15f;   // every wall of the room not facing away from the camera
		}
		if (!bCut && FVector::Dist2D(W.Mid, Feet) < WallHideRange && FVector::DotProduct(W.Mid, Flat) < PD - 20.f)
			// Blocks the view of the player or the ground around them: rays toward the camera from the feet and a ring of
			// RevealRadius, at three heights. A wall in front then opens as soon as it hides any of that, not only once it
			// covers the player's exact line (which only happened near corners).
			for (int32 k = 0; k < 9 && !bCut; ++k)
			{
				const FVector Off = k == 0 ? FVector::ZeroVector : FVector(FMath::Cos(k * PI / 4.f), FMath::Sin(k * PI / 4.f), 0.f) * RevealRadius;
				for (const float Z : { 20.f, 110.f, 190.f })
				{
					const FVector Start = Feet + Off + FVector(0, 0, Z), End = Start - Fwd * 3000.f;
					if (FMath::LineBoxIntersection(W.Box, Start, End, End - Start)) { bCut = true; break; }
				}
			}
		if (bCut && RunCut.IsValidIndex(W.Run)) RunCut[W.Run] = true;
	}
	if (RunHold.Num() != NumRuns3D) RunHold.Init(0.f, NumRuns3D);
	for (int32 r = 0; r < NumRuns3D; ++r) RunHold[r] = RunCut[r] ? WallHoldTime : RunHold[r] - DeltaTime;
	{
		static int32 LastRoom = -2;
		if (PRoom != LastRoom)
		{
			int32 NCut = 0; for (const bool b : RunCut) NCut += b;
			UE_LOG(LogTemp, Verbose, TEXT("PixelTown view: cell (%d,%d) building %d room %d -> %d whole walls cut"), PX, PY, PB, PRoom, NCut);
			LastRoom = PRoom;
		}
	}
	TSet<UInstancedStaticMeshComponent*> Touched;
	for (FWall3D& W : Walls3D)
	{
		const bool bHide = RunHold.IsValidIndex(W.Run) && RunHold[W.Run] > 0.f;
		if (bHide != W.bHidden)
		{
			W.bHidden = bHide;
			// Hidden wall = the 42 cm stub (door openings stay open) + a see-through copy of the full wall.
			FTransform Off = W.T; Off.SetScale3D(FVector(0.0001f));
			W.Pool->UpdateInstanceTransform(W.Index, bHide ? Off : W.T, true, false, true);
			Touched.Add(W.Pool);
			if (W.CutPool) { W.CutPool->UpdateInstanceTransform(W.CutIndex, bHide ? W.T : Off, true, false, true); Touched.Add(W.CutPool); }
			if (W.GlassPool) { W.GlassPool->UpdateInstanceTransform(W.GlassIndex, bHide ? W.T : Off, true, false, true); Touched.Add(W.GlassPool); }
		}
	}
	for (UInstancedStaticMeshComponent* P : Touched) P->MarkRenderStateDirty();
}

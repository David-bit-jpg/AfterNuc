#include "IsoTileMapComponent.h"
#include "Misc/ScopeExit.h"
#include "IsoSpriteTypes.h"
#include "IsoVisionComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

using namespace IsoSprite;

void UIsoTileMapComponent::ResetMap(FIntPoint NewSize)
{
	Size = NewSize;
	Floors.Init(DefaultFloor, Size.X * Size.Y);
	Walls.Reset();
	Objects.Reset();
	Buildings.Reset();
	BlockedCells.Reset();
}

void UIsoTileMapComponent::SetFloor(int32 X, int32 Y, FName Kind)
{
	if (Floors.Num() != Size.X * Size.Y) Floors.Init(DefaultFloor, Size.X * Size.Y);
	if (X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y) Floors[Y * Size.X + X] = Kind;
}

FName UIsoTileMapComponent::GetFloor(int32 X, int32 Y) const
{
	return (X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y && Floors.Num() == Size.X * Size.Y) ? Floors[Y * Size.X + X] : DefaultFloor;
}

void UIsoTileMapComponent::FillFloor(FIntPoint Min, FIntPoint Max, FName Kind)
{
	for (int32 Y = Min.Y; Y < Max.Y; ++Y) for (int32 X = Min.X; X < Max.X; ++X) SetFloor(X, Y, Kind);
}

void UIsoTileMapComponent::SetWall(const FIsoWall& Wall) { Walls.Add(EdgeKey(Wall), Wall); }

void UIsoTileMapComponent::AddObject(const FIsoObject& Object) { Objects.Add(Object); }

bool UIsoTileMapComponent::AddObjectAt(FName Sprite, FVector2D Position, bool bBlocksMovement, float CollideSize)
{
	if (!Exists(Sprite)) return false;
	FIsoObject O; O.Sprite = Sprite; O.Position = Position; O.bBlocksMovement = bBlocksMovement; O.CollideSize = CollideSize;
	Objects.Add(O);
	return true;
}

int32 UIsoTileMapComponent::AddBuilding(const FIsoBuilding& Building) { return Buildings.Add(Building); }

bool UIsoTileMapComponent::AddObjectOnBuilding(FName Sprite, FVector2D Position, int32 Building)
{
	if (!Exists(Sprite)) return false;
	FIsoObject O; O.Sprite = Sprite; O.Position = Position; O.AttachBuilding = Building;
	Objects.Add(O);
	return true;
}

int32 UIsoTileMapComponent::FindBuildingAt(FVector World) const
{
	const float X = World.X / CellCm, Y = World.Y / CellCm;
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		const FIsoBuilding& B = Buildings[i];
		if (X >= B.Min.X && X < B.Max.X && Y >= B.Min.Y && Y < B.Max.Y) return i;
	}
	return INDEX_NONE;
}

bool UIsoTileMapComponent::IsWalkableCell(int32 X, int32 Y) const
{
	return X >= 0 && Y >= 0 && X < Size.X && Y < Size.Y && !BlockedCells.Contains(Y * Size.X + X);
}

void UIsoTileMapComponent::Collider(const FVector& Center, const FVector& SizeCm)
{
	Colliders->AddInstance(FTransform(FRotator::ZeroRotator, Center, SizeCm / 100.f), false);
}

void UIsoTileMapComponent::Build()
{
	if (bKeepPoolsOnBuild) ClearInstancesKeepPools(); else ClearSprites();
	BuiltWalls.Reset();
	BuiltRoofs.Reset();
	BlockedCells.Reset();
	if (IsValid(Colliders)) Colliders->DestroyComponent();
	if (IsValid(Ground)) Ground->DestroyComponent();
	AActor* Owner = GetOwner();
	if (!Owner) return;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	Colliders = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transient);
	Colliders->SetStaticMesh(Cube);
	Colliders->SetVisibility(false);
	Colliders->SetHiddenInGame(true);
	Colliders->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Colliders->SetCollisionObjectType(ECC_WorldStatic);   // vehicles sweep against static scenery only
	Colliders->SetCollisionResponseToAllChannels(ECR_Block);
	Colliders->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Colliders->SetupAttachment(this);
	Colliders->SetUsingAbsoluteLocation(true); Colliders->SetUsingAbsoluteRotation(true); Colliders->SetUsingAbsoluteScale(true);
	Colliders->RegisterComponent();
	if (bGenerateGround)
	{
	Ground = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
	Ground->SetStaticMesh(Cube);
	Ground->SetVisibility(false);
	Ground->SetHiddenInGame(true);
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->SetCollisionResponseToAllChannels(ECR_Block);
	Ground->SetupAttachment(this);
	Ground->SetUsingAbsoluteLocation(true); Ground->SetUsingAbsoluteRotation(true); Ground->SetUsingAbsoluteScale(true);
	Ground->SetWorldLocation(FVector(Size.X * 50.f, Size.Y * 50.f, -50.f));
	Ground->SetWorldScale3D(FVector(Size.X + 2.f * Margin, Size.Y + 2.f * Margin, 1.f));
	Ground->RegisterComponent();
	}
	if (Floors.Num() != Size.X * Size.Y) Floors.Init(DefaultFloor, Size.X * Size.Y);
	CellBuilding.Init(INDEX_NONE, Size.X * Size.Y);
	for (int32 b = 0; b < Buildings.Num(); ++b)
		for (int32 Y = Buildings[b].Min.Y; Y < Buildings[b].Max.Y; ++Y)
			for (int32 X = Buildings[b].Min.X; X < Buildings[b].Max.X; ++X)
			{
				const int32 C = CellIndex(X, Y);
				if (C != INDEX_NONE) CellBuilding[C] = b;
			}
	AttachedSprites.Reset();
	ObjectHandles.Reset();
	SightBlockers.Reset();
	BuildRooms();

	// Floors: each cell samples the middle 2x2 of a 4x4 m slab sprite, so cell edges never touch slab borders.
	for (int32 Y = -Margin; Y < Size.Y + Margin; ++Y)
	{
		for (int32 X = -Margin; X < Size.X + Margin; ++X)
		{
			const FName Kind = GetFloor(X, Y);
			if (Kind.IsNone()) continue;
			const int32 Var = FMath::Abs(((X >> 1) * 7349 + (Y >> 1) * 3571) % FMath::Max(1, FloorVariants));
			FName Name(*FString::Printf(TEXT("floor_%s_%d"), *Kind.ToString(), Var));
			if (!Exists(Name)) Name = FName(*FString::Printf(TEXT("floor_%s_0"), *Kind.ToString()));
			// Floors take light per pixel from the (blurred) vision mask, so light and shadow fade smoothly across tiles.
			AddSpriteWithProxy(Name, CellToWorld((X & ~1) - 1, (Y & ~1) - 1), CellToWorld(X, Y, 0.f), CellToWorld(X + 1, Y + 1, 2.f));
		}
	}
	// Walls on edges, each with a hidden "cut" twin.
	for (const TPair<uint64, FIsoWall>& It : Walls)
	{
		const FIsoWall& W = It.Value;
		const FVector Anchor = CellToWorld(W.Cell.X, W.Cell.Y);
		const FVector Along = W.Axis == EIsoWallAxis::X ? FVector(1, 0, 0) : FVector(0, 1, 0);
		FBuiltWall B;
		B.Mid = Anchor + Along * 50.f;
		B.Building = W.Building;
		const FVector Thick2 = W.Axis == EIsoWallAxis::X ? FVector(0, 10, 0) : FVector(10, 0, 0);
		B.Box = FBox(Anchor - Thick2, Anchor + Along * 100.f + Thick2 + FVector(0, 0, 280));
		if (W.Axis == EIsoWallAxis::X) { B.CellA = CellIndex(W.Cell.X, W.Cell.Y - 1); B.CellB = CellIndex(W.Cell.X, W.Cell.Y); }
		else { B.CellA = CellIndex(W.Cell.X - 1, W.Cell.Y); B.CellB = CellIndex(W.Cell.X, W.Cell.Y); }
		B.Full = AddSprite(W.Sprite, Anchor);
		if (CutGlassOpacity > 0.f)
			if (const IsoSprite::FSprite* GS = IsoSprite::Find(W.Sprite))
			{
				// Clip the glass twin's proxy to exactly its own 1 m span, so neighbouring pieces meet edge to edge
				// and the see-through wall has no darker seams.
				FVector Mn = Anchor + GS->BoundsMin, Mx = Anchor + GS->BoundsMax;
				const int32 Ax = W.Axis == EIsoWallAxis::X ? 0 : 1;
				Mn[Ax] = FMath::Max(Mn[Ax], Anchor[Ax]);
				Mx[Ax] = FMath::Min(Mx[Ax], Anchor[Ax] + 100.f);
				// ...and flatten it to the wall's centre plane, so the end faces of each piece (hidden behind the
				// neighbouring piece on a solid wall, but visible through glass) are never drawn.
				Mn[1 - Ax] = Anchor[1 - Ax] - 1.f;
				Mx[1 - Ax] = Anchor[1 - Ax] + 1.f;
				B.Glass = AddSpriteWithProxy(W.Sprite, Anchor, Mn, Mx, true);
				SetSpriteOpacity(B.Glass, 0.f);
				SetSpriteVisible(B.Glass, false);
			}
		const FName CutName(*(W.Sprite.ToString() + TEXT("_cut")));
		if (Exists(CutName))
		{
			B.Cut = AddSprite(CutName, Anchor);
			SetSpriteOpacity(B.Cut, 0.f);
		}
		// Glass and doorways let sight through.
		const FString SN = W.Sprite.ToString();
		if (!W.bDoorway && !SN.Contains(TEXT("_window")) && !SN.Contains(TEXT("_shop"))) SightBlockers.Add(EdgeKey(W));
		{
			const FVector N = W.Axis == EIsoWallAxis::X ? FVector(0, 1, 0) : FVector(1, 0, 0);
			const FVector2D SA(B.Mid + N * 25.f), SB(B.Mid - N * 25.f);
			SetSpriteVisionPoints(B.Full, SA, SB);
			SetSpriteVisionPoints(B.Cut, SA, SB);
			SetSpriteVisionPoints(B.Glass, SA, SB);
		}
		BuiltWalls.Add(B);
		const FVector Thick = W.Axis == EIsoWallAxis::X ? FVector(0, 16, 0) : FVector(16, 0, 0);
		if (W.bDoorway)
		{
			Collider(Anchor + Along * 3.f + FVector(0, 0, 140), Along * 6.f + Thick + FVector(0, 0, 280));
			Collider(Anchor + Along * 97.f + FVector(0, 0, 140), Along * 6.f + Thick + FVector(0, 0, 280));
		}
		else
		{
			Collider(Anchor + Along * 50.f + FVector(0, 0, 140), Along * 100.f + Thick + FVector(0, 0, 280));
		}
	}
	BuildWallRuns();
	// Objects.
	for (const FIsoObject& O : Objects)
	{
		const FSprite* S = Find(O.Sprite);
		if (!S) { ObjectHandles.Add(FIsoSpriteHandle()); continue; }
		const FVector A = CellToWorld(O.Position.X, O.Position.Y);
		const FIsoSpriteHandle H = AddSprite(O.Sprite, A);
		SetSpriteVisionPoints(H, FVector2D(A), FVector2D(A));
		ObjectHandles.Add(H);
		if (O.AttachBuilding != INDEX_NONE) AttachedSprites.Add({ H, O.AttachBuilding });
		if (O.bBlocksMovement)
		{
			// Footprint: an explicit square at the anchor (tree trunk, lamp pole) or the sprite's bounds pulled in a
			// little, so the player can brush right up against furniture instead of stopping at its outline.
			FVector Mn, Mx;
			if (O.CollideSize > 0.f) { Mn = A - FVector(O.CollideSize * 0.5f); Mx = A + FVector(O.CollideSize * 0.5f); }
			else
			{
				Mn = A + S->BoundsMin; Mx = A + S->BoundsMax;
				const FVector In(FMath::Min(6.0, (Mx.X - Mn.X) * 0.2), FMath::Min(6.0, (Mx.Y - Mn.Y) * 0.2), 0.0);
				Mn += In; Mx -= In;
			}
			Collider(FVector((Mn.X + Mx.X) * 0.5f, (Mn.Y + Mx.Y) * 0.5f, 100.f), FVector(FMath::Max(10.0, Mx.X - Mn.X), FMath::Max(10.0, Mx.Y - Mn.Y), 200.f));
			for (int32 Y = FMath::FloorToInt(Mn.Y / CellCm); Y <= FMath::FloorToInt(Mx.Y / CellCm); ++Y)
				for (int32 X = FMath::FloorToInt(Mn.X / CellCm); X <= FMath::FloorToInt(Mx.X / CellCm); ++X)
					BlockedCells.Add(Y * Size.X + X);
		}
	}
	// Roofs.
	for (const FIsoBuilding& B : Buildings)
	{
		FBuiltRoof R;
		if (!B.RoofSprite.IsNone()) { R.Roof = AddSprite(B.RoofSprite, CellToWorld(B.Min.X, B.Min.Y)); SetSpriteUsesVision(R.Roof, false); }
		BuiltRoofs.Add(R);
	}
	// Line-of-sight mask only in a running game (the editor view stays fully lit).
	if (bEnableVision && GetWorld() && GetWorld()->IsGameWorld() && GetOwner())
	{
		if (!Vision) { Vision = NewObject<UIsoVisionComponent>(GetOwner(), TEXT("Vision")); Vision->RegisterComponent(); }
		Vision->Init(this);
	}
	FlushChanges();
	Colliders->MarkRenderStateDirty();
}

void UIsoTileMapComponent::UpdateCutaway(FVector Feet)
{
	UpdateView(Feet, LastFacingYaw, GetWorld() ? GetWorld()->GetDeltaSeconds() : 1.f / 30.f);
}

void UIsoTileMapComponent::UpdateView(FVector Feet, float FacingYaw, float DeltaTime)
{
	const double T0 = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		// Cost report every ~5 s (LogTemp, Verbose: "log LogTemp Verbose" in the console to see it).
		ViewTime += FPlatformTime::Seconds() - T0; ++ViewFrames;
		if (ViewFrames >= 300) { UE_LOG(LogTemp, Verbose, TEXT("IsoView: %.3f ms per frame, of which vision %.3f ms"), ViewTime * 1000.0 / ViewFrames, VisTime * 1000.0 / ViewFrames); ViewTime = VisTime = 0.0; ViewFrames = 0; }
	};
	LastFacingYaw = FacingYaw;
	const float PD = FVector::DotProduct(Feet, ViewForward);
	const FVector2D P(Feet.X / CellCm, Feet.Y / CellCm);
	// Buildings the player is in, right next to, or hidden behind: roof off and camera-side walls cut.
	TArray<bool> Active;
	Active.Init(false, Buildings.Num());
	for (int32 i = 0; i < Buildings.Num(); ++i)
	{
		const FIsoBuilding& B = Buildings[i];
		Active[i] = P.X > B.Min.X - RoofRevealMargin && P.X < B.Max.X + RoofRevealMargin && P.Y > B.Min.Y - RoofRevealMargin && P.Y < B.Max.Y + RoofRevealMargin;
		if (!Active[i])
		{
			const FBox Box(FVector(B.Min.X * CellCm, B.Min.Y * CellCm, 0.f), FVector(B.Max.X * CellCm, B.Max.Y * CellCm, 520.f));
			// Hide the roof if it covers the player or any ground around them (RoofClearRadius): rays toward the camera
			// from the feet, the head, and three rings of 8 points.
			const FVector2D BC((B.Min.X + B.Max.X) * 0.5f * CellCm, (B.Min.Y + B.Max.Y) * 0.5f * CellCm);
			const float Reach = (FVector2D(B.Max - B.Min).Size() * 0.5f + RoofClearRadius) * CellCm + 1500.f;
			if (FVector2D::Distance(BC, FVector2D(Feet)) > Reach) continue;   // far away: cannot cover anything near the player
			auto Covers = [&](const FVector& From) { const FVector End = From - ViewForward * 4000.f; return FMath::LineBoxIntersection(Box, From, End, End - From); };
			Active[i] = Covers(Feet + FVector(0, 0, 20.f)) || Covers(Feet + FVector(0, 0, 170.f));
			for (int32 Ring = 1; Ring <= 3 && !Active[i]; ++Ring)
				for (int32 k = 0; k < 8 && !Active[i]; ++k)
				{
					const float A = k * PI / 4.f, R = RoofClearRadius * CellCm * Ring / 3.f;
					const FVector Q = Feet + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 5.f);
					// Ground inside this very building does not count: walking past a house must not strip its roof.
					if (Q.X > B.Min.X * CellCm && Q.X < B.Max.X * CellCm && Q.Y > B.Min.Y * CellCm && Q.Y < B.Max.Y * CellCm) continue;
					Active[i] = Covers(Q);
				}
		}
	}
	// Everything that appears or disappears dissolves over FadeTime instead of popping.
	const float Step = FadeTime > 0.f ? DeltaTime / FadeTime : 1.f;
	auto Approach = [Step](float& V, float Target) { const float Old = V; V = Target > V ? FMath::Min(Target, V + Step) : FMath::Max(Target, V - Step); return V != Old; };
	for (int32 i = 0; i < BuiltRoofs.Num(); ++i)
	{
		FBuiltRoof& R = BuiltRoofs[i];
		if (Approach(R.Opacity, Active[i] ? 0.f : 1.f)) SetSpriteOpacity(R.Roof, R.Opacity);
	}
	// Sims / Zomboid-style cutaway: a wall that stands between the camera and the player disappears completely,
	// and (bHideWholeWalls) the whole straight wall it belongs to goes with it. Every other wall stays up.
	const FVector Side = FVector::CrossProduct(ViewForward, FVector::UpVector).GetSafeNormal();
	auto HidesPlayer = [&](const FBuiltWall& W)
	{
		const float WD = FVector::DotProduct(W.Mid, ViewForward);
		if (WD >= PD || FVector::Dist2D(W.Mid, Feet) > 900.f) return false;
		for (const float Z : { 20.f, 100.f, 180.f })
			for (const float L : { -1.f, -0.5f, 0.f, 0.5f, 1.f })
			{
				const FVector Start = Feet + FVector(0, 0, Z) + Side * (L * CutWidth), End = Start - ViewForward * 3000.f;
				if (FMath::LineBoxIntersection(W.Box, Start, End, End - Start)) return true;
			}
		return false;
	};
	TArray<bool> RunCut;
	RunCut.Init(false, NumWallRuns);
	TArray<bool> PieceCut;
	PieceCut.Init(false, BuiltWalls.Num());
	// Front faces (Zomboid dollhouse view): only the walls on the camera-facing sides (-X / -Y) of the room the player
	// stands in. Outside, buildings keep every wall; only a wall that actually hides the player is cut.
	const int32 PCell = CellIndex(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y));
	const int32 PlayerRoom = (PCell != INDEX_NONE && CellRoom.IsValidIndex(PCell)) ? CellRoom[PCell] : INDEX_NONE;
	auto FrontFace = [&](const FBuiltWall& W)
	{
		if (W.CellB == INDEX_NONE || !CellRoom.IsValidIndex(W.CellB) || CellRoom[W.CellB] == INDEX_NONE) return false;   // room must lie behind the wall
		return PlayerRoom != INDEX_NONE && CellRoom[W.CellB] == PlayerRoom;   // outside: no dollhouse opening (Zomboid)
	};
	for (int32 i = 0; i < BuiltWalls.Num(); ++i)
	{
		PieceCut[i] = FrontFace(BuiltWalls[i]) || HidesPlayer(BuiltWalls[i]);
		if (PieceCut[i] && RunCut.IsValidIndex(BuiltWalls[i].Run)) RunCut[BuiltWalls[i].Run] = true;
	}
	for (int32 i = 0; i < BuiltWalls.Num(); ++i)
	{
		FBuiltWall& W = BuiltWalls[i];
		const bool bCut = (bHideWholeWalls && RunCut.IsValidIndex(W.Run)) ? RunCut[W.Run] : PieceCut[i];
		if (W.Glass.IsValid())
		{
			// Cross-fade on the translucent twin only (smooth alpha, no dither pattern): the solid wall switches off
			// at once and its glass copy eases from fully opaque down to CutGlassOpacity, and back again.
			const bool bMoved = Approach(W.FullOpacity, bCut ? 0.f : 1.f);   // 1 = solid wall, 0 = fully cut
			const bool bSolid = W.FullOpacity >= 1.f;
			const float Solid = bSolid ? 1.f : 0.f, Stub = (!bSolid && bShowCutStub) ? 1.f : 0.f;
			const float Glass = bSolid ? 0.f : FMath::Lerp(CutGlassOpacity, 1.f, FMath::SmoothStep(0.f, 1.f, W.FullOpacity));
			if (bMoved || W.GhostShown != Solid)
			{
				W.GhostShown = Solid;
				SetSpriteOpacity(W.Full, Solid);
				if (W.Cut.IsValid() && W.CutOpacity != Stub) { W.CutOpacity = Stub; SetSpriteOpacity(W.Cut, Stub); }
				if ((W.GlassOpacity <= 0.f) != (Glass <= 0.f)) SetSpriteVisible(W.Glass, Glass > 0.f);
				if (W.GlassOpacity != Glass) { W.GlassOpacity = Glass; SetSpriteOpacity(W.Glass, Glass); }
			}
			continue;
		}
		if (W.Cut.IsValid() && Approach(W.CutOpacity, (bCut && bShowCutStub) ? 1.f : 0.f)) SetSpriteOpacity(W.Cut, W.CutOpacity);
		if (Approach(W.FullOpacity, bCut ? GhostOpacity : 1.f)) SetSpriteOpacity(W.Full, W.FullOpacity);
		const bool bOutline = bCutOutline && (bCut || W.FullOpacity < 1.f);   // stays on while the wall fades back in
		if (bOutline != W.bOutline) { W.bOutline = bOutline; SetSpriteOutline(W.Full, bOutline ? 1.f : 0.f); }
	}
	for (FAttached& A : AttachedSprites)
	{
		const bool bHide = Active.IsValidIndex(A.Building) && Active[A.Building];
		if (Approach(A.Opacity, bHide ? 0.f : 1.f)) SetSpriteOpacity(A.Handle, A.Opacity);
	}
	FlushChanges();
	const double TV = FPlatformTime::Seconds();
	if (Vision) Vision->UpdateView(Feet, FacingYaw, DeltaTime);
	VisTime += FPlatformTime::Seconds() - TV;
}

FVector UIsoTileMapComponent::RotateWorldPoint(FVector P, int32 Steps) const
{
	FIntPoint S = Size;
	for (int32 k = 0; k < ((Steps % 4) + 4) % 4; ++k)
	{
		P = FVector(S.Y * CellCm - P.Y, P.X, P.Z);   // same map as RotateDataOnce
		S = FIntPoint(S.Y, S.X);
	}
	return P;
}

FName UIsoTileMapComponent::RotatedSprite(FName Sprite) const
{
	FString N = Sprite.ToString();
	TArray<FString> P;
	N.ParseIntoArray(P, TEXT("_"));
	// Walls: wall_<ext>_<x|y>_<n|s>_<kind...> or wall_int_<x|y>_<kind...>. Turning +90 makes an X wall a Y wall whose
	// exterior moves from -Y ("n") to +X ("s"); a Y wall becomes an X wall keeping its side.
	if (P.Num() >= 4 && P[0] == TEXT("wall"))
	{
		const bool bX = P[2] == TEXT("x");
		P[2] = bX ? TEXT("y") : TEXT("x");
		if (P[1] != TEXT("int") && bX && P.Num() >= 5) P[3] = P[3] == TEXT("n") ? TEXT("s") : TEXT("n");
		return FName(*FString::Join(P, TEXT("_")));
	}
	// Strips and roofs baked along each axis: fence_x / hedge_y / parkline_x / roof_..._x.
	if (N.EndsWith(TEXT("_x")) || N.EndsWith(TEXT("_y")))
	{
		const FString Alt = N.LeftChop(1) + (N.EndsWith(TEXT("_x")) ? TEXT("y") : TEXT("x"));
		return Exists(FName(*Alt)) ? FName(*Alt) : Sprite;
	}
	// Props with four baked headings (_0.._3, yaw = d * 90): the next heading.
	if (N.Len() > 2 && N[N.Len() - 2] == TEXT('_') && FChar::IsDigit(N[N.Len() - 1]))
	{
		const FString Base = N.LeftChop(1);
		bool bAll = true;
		for (int32 d = 0; d < 4; ++d) bAll &= Exists(FName(*(Base + FString::FromInt(d))));
		if (bAll) return FName(*(Base + FString::FromInt(((N[N.Len() - 1] - TEXT('0')) + 1) % 4)));
	}
	return Sprite;   // round things (trees, lamps, barrels) look the same from every side
}

void UIsoTileMapComponent::RotateDataOnce()
{
	const int32 W = Size.X, H = Size.Y;
	// Cells: (X, Y) -> (H-1-Y, X); corners and positions: (x, y) -> (H-y, x). New size (H, W).
	TArray<FName> NewFloors;
	NewFloors.Init(DefaultFloor, W * H);
	if (Floors.Num() == W * H)
		for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X) NewFloors[X * H + (H - 1 - Y)] = Floors[Y * W + X];
	Floors = MoveTemp(NewFloors);
	TMap<uint64, FIsoWall> NewWalls;
	for (const TPair<uint64, FIsoWall>& It : Walls)
	{
		FIsoWall Wl = It.Value;
		if (Wl.Axis == EIsoWallAxis::X) { Wl.Cell = FIntPoint(H - It.Value.Cell.Y, It.Value.Cell.X); Wl.Axis = EIsoWallAxis::Y; }
		else { Wl.Cell = FIntPoint(H - It.Value.Cell.Y - 1, It.Value.Cell.X); Wl.Axis = EIsoWallAxis::X; }
		Wl.Sprite = RotatedSprite(Wl.Sprite);
		NewWalls.Add(EdgeKey(Wl), Wl);
	}
	Walls = MoveTemp(NewWalls);
	for (FIsoObject& O : Objects)
	{
		O.Position = FVector2D(H - O.Position.Y, O.Position.X);
		O.Sprite = RotatedSprite(O.Sprite);
	}
	for (FIsoBuilding& B : Buildings)
	{
		const FIntPoint Mn = B.Min, Mx = B.Max;
		B.Min = FIntPoint(H - Mx.Y, Mn.X);
		B.Max = FIntPoint(H - Mn.Y, Mx.X);
		if (!B.RoofSprite.IsNone()) B.RoofSprite = RotatedSprite(B.RoofSprite);
	}
	Size = FIntPoint(H, W);
}

void UIsoTileMapComponent::RotateView(int32 Steps)
{
	const int32 K = ((Steps % 4) + 4) % 4;
	if (K == 0) return;
	const double T0 = FPlatformTime::Seconds();
	const FIntPoint OldSize = Size;
	for (int32 k = 0; k < K; ++k) RotateDataOnce();
	ViewRotation = (ViewRotation + K) % 4;
	if (Vision) Vision->PrepareRotate(K);   // explored memory turns with the map
	bKeepPoolsOnBuild = true;
	Build();
	bKeepPoolsOnBuild = false;
	UE_LOG(LogTemp, Log, TEXT("IsoTileMap: view rotated %d step(s) (%dx%d -> %dx%d) in %.1f ms"), K, OldSize.X, OldSize.Y, Size.X, Size.Y, (FPlatformTime::Seconds() - T0) * 1000.0);
}

void UIsoTileMapComponent::BuildRooms()
{
	CellRoom.Init(INDEX_NONE, Size.X * Size.Y);
	auto Blocked = [this](int32 X, int32 Y, EIsoWallAxis Axis) { FIsoWall W; W.Cell = FIntPoint(X, Y); W.Axis = Axis; return Walls.Contains(EdgeKey(W)); };
	int32 Next = 0;
	TArray<FIntPoint> Stack;
	for (int32 Y = 0; Y < Size.Y; ++Y)
		for (int32 X = 0; X < Size.X; ++X)
		{
			const int32 C0 = Y * Size.X + X;
			if (CellBuilding[C0] == INDEX_NONE || CellRoom[C0] != INDEX_NONE) continue;
			const int32 Room = Next++, Bld = CellBuilding[C0];
			Stack.Reset(); Stack.Add(FIntPoint(X, Y)); CellRoom[C0] = Room;
			while (Stack.Num())
			{
				const FIntPoint P = Stack.Pop();
				// Neighbours, unless a wall (or doorway) sits on the shared edge.
				const struct { int32 DX, DY; bool bBlock; } N[4] = {
					{ 1, 0, Blocked(P.X + 1, P.Y, EIsoWallAxis::Y) }, { -1, 0, Blocked(P.X, P.Y, EIsoWallAxis::Y) },
					{ 0, 1, Blocked(P.X, P.Y + 1, EIsoWallAxis::X) }, { 0, -1, Blocked(P.X, P.Y, EIsoWallAxis::X) } };
				for (const auto& E : N)
				{
					if (E.bBlock) continue;
					const int32 C = CellIndex(P.X + E.DX, P.Y + E.DY);
					if (C == INDEX_NONE || CellRoom[C] != INDEX_NONE || CellBuilding[C] != Bld) continue;
					CellRoom[C] = Room; Stack.Add(FIntPoint(P.X + E.DX, P.Y + E.DY));
				}
			}
		}
}

void UIsoTileMapComponent::BuildWallRuns()
{
	// Key each wall piece by (building, axis, line); sort along the line and split where pieces stop touching.
	TMap<FString, TArray<int32>> Lines;
	for (int32 i = 0; i < BuiltWalls.Num(); ++i)
	{
		const FBuiltWall& W = BuiltWalls[i];
		const FVector Ext = W.Box.GetExtent();
		const bool bAlongX = Ext.X > Ext.Y;
		const int32 Line = FMath::RoundToInt(bAlongX ? W.Mid.Y : W.Mid.X);
		// A "wall" is one straight stretch between the same two spaces (room | room or room | outside), so cutting the
		// wall of one room never opens the neighbouring rooms along the same line.
		auto RoomOf = [this](int32 C) { return (C != INDEX_NONE && CellRoom.IsValidIndex(C)) ? CellRoom[C] : -1; };
		const int32 RA = RoomOf(W.CellA), RB = RoomOf(W.CellB);
		Lines.FindOrAdd(FString::Printf(TEXT("%d_%d_%d_%d_%d"), W.Building, bAlongX ? 0 : 1, Line, FMath::Min(RA, RB), FMath::Max(RA, RB))).Add(i);
	}
	NumWallRuns = 0;
	for (TPair<FString, TArray<int32>>& L : Lines)
	{
		const bool bAlongX = BuiltWalls[L.Value[0]].Box.GetExtent().X > BuiltWalls[L.Value[0]].Box.GetExtent().Y;
		L.Value.Sort([&](int32 A, int32 B) { return bAlongX ? BuiltWalls[A].Mid.X < BuiltWalls[B].Mid.X : BuiltWalls[A].Mid.Y < BuiltWalls[B].Mid.Y; });
		float Prev = -1e9f;
		for (const int32 i : L.Value)
		{
			const float P = bAlongX ? BuiltWalls[i].Mid.X : BuiltWalls[i].Mid.Y;
			if (P - Prev > CellCm * 1.5f) ++NumWallRuns;   // gap -> a new wall
			BuiltWalls[i].Run = NumWallRuns - 1;
			Prev = P;
		}
	}
}

void UIsoTileMapComponent::GetSightSegments(TArray<FVector4>& Out) const
{
	// Merge runs of sight-blocking 1 m wall edges on the same grid line into long segments (in cm).
	TMap<int64, TArray<int32>> Lines;   // key: axis + line coordinate -> list of starting cells along the line
	for (const uint64 K : SightBlockers)
	{
		const int32 X = int32(K >> 33), Y = int32((K >> 1) & 0xFFFFFFFF), bY = int32(K & 1);
		const int64 LineKey = (int64(bY) << 40) | (int64(uint32(bY ? X : Y)));
		Lines.FindOrAdd(LineKey).Add(bY ? Y : X);
	}
	for (TPair<int64, TArray<int32>>& L : Lines)
	{
		const bool bY = (L.Key >> 40) != 0;
		const int32 C = int32(uint32(L.Key & 0xFFFFFFFF));
		L.Value.Sort();
		for (int32 i = 0; i < L.Value.Num();)
		{
			int32 j = i;
			while (j + 1 < L.Value.Num() && L.Value[j + 1] == L.Value[j] + 1) ++j;
			const double A = L.Value[i] * CellCm, B = (L.Value[j] + 1) * CellCm, Line = C * CellCm;
			Out.Add(bY ? FVector4(Line, A, Line, B) : FVector4(A, Line, B, Line));
			i = j + 1;
		}
	}
}

void UIsoTileMapComponent::SetLayerOffset(FVector Offset)
{
	Super::SetLayerOffset(Offset);
	if (IsValid(Colliders)) Colliders->SetWorldLocation(GetLayerOffset());
}

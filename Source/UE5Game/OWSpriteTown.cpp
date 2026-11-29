#include "OWSpriteTown.h"
#include "IsoSprite/IsoSpriteTypes.h"
#include "IsoSprite/IsoTileMapComponent.h"

using namespace IsoSprite;

namespace
{
	FVector W3(float X, float Y, float Z = 0.f) { return CellToWorld(X, Y, Z); }
}

AOWSpriteTown::AOWSpriteTown()
{
	PrimaryActorTick.bCanEverTick = false;
	Map = CreateDefaultSubobject<UIsoTileMapComponent>(TEXT("TileMap"));
	RootComponent = Map;
}

void AOWSpriteTown::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AOWSpriteTown::BeginPlay()
{
	Super::BeginPlay();
	Rebuild();
}

void AOWSpriteTown::UpdateCutaway(const FVector& Feet) { Map->UpdateCutaway(Feet); }
void AOWSpriteTown::UpdateView(const FVector& Feet, float FacingYaw, float DeltaTime) { Map->UpdateView(Feet, FacingYaw, DeltaTime); }

void AOWSpriteTown::SetFloor(int32 X, int32 Y, FName Kind) { Map->SetFloor(X, Y, Kind); }

void AOWSpriteTown::AddWall(int32 X, int32 Y, bool bAxisX, const FString& Ext, const TCHAR* Side, const TCHAR* Kind, int32 House)
{
	// Exterior walls: wall_<ext>_<axis>_<side>_<kind>; interior: wall_int_<axis>_<kind>. Side "n" = exterior faces the camera.
	const TCHAR* Ax = bAxisX ? TEXT("x") : TEXT("y");
	FIsoWall W;
	W.Cell = FIntPoint(X, Y);
	W.Axis = bAxisX ? EIsoWallAxis::X : EIsoWallAxis::Y;
	W.Sprite = FName(*(Ext == TEXT("int") ? FString::Printf(TEXT("wall_int_%s_%s"), Ax, Kind) : FString::Printf(TEXT("wall_%s_%s_%s_%s"), *Ext, Ax, Side, Kind)));
	W.bDoorway = FCString::Strcmp(Kind, TEXT("door")) == 0 || FCString::Strcmp(Kind, TEXT("shopdoor")) == 0;
	W.Building = House;
	Map->SetWall(W);
}

void AOWSpriteTown::AddProp(FName Sprite, const FVector2D& Cell, bool bCollide)
{
	// Thin things block only where they touch the ground: trunk, pole, post. Everything else uses its sprite footprint.
	static const TPair<const TCHAR*, float> Thin[] = { { TEXT("prop_tree"), 40.f }, { TEXT("prop_lamp_"), 24.f }, { TEXT("prop_hydrant"), 34.f },
		{ TEXT("prop_mailbox"), 24.f }, { TEXT("prop_coatrack"), 30.f }, { TEXT("prop_floorlamp"), 30.f }, { TEXT("prop_pottedplant"), 42.f } };
	const FString N = Sprite.ToString();
	float Footprint = 0.f;
	for (const auto& T : Thin) if (N.StartsWith(T.Key)) { Footprint = T.Value; bCollide = true; break; }
	Map->AddObjectAt(Sprite, Cell, bCollide, Footprint);
}

// ---- Houses ---------------------------------------------------------------------------------

void AOWSpriteTown::BuildHouse(int32 X0, int32 Y0, int32 W, int32 D, bool bFrontPlusY, FRandomStream& R)
{
	FIsoBuilding Bld; Bld.Min = FIntPoint(X0, Y0); Bld.Max = FIntPoint(X0 + W, Y0 + D);
	const int32 H = Map->AddBuilding(Bld);
	static const TCHAR* Exts[] = { TEXT("siding"), TEXT("brick"), TEXT("plaster"), TEXT("paintblue"), TEXT("paintyellow"), TEXT("paintsage") };
	const FString Ext = Exts[R.RandHelper(6)];
	// Local (lx from left, ly from the front) -> world cells / edges.
	auto Row = [&](int32 Ly) { return bFrontPlusY ? Y0 + D - 1 - Ly : Y0 + Ly; };   // cell row
	auto EdgeY = [&](int32 Ly) { return bFrontPlusY ? Y0 + D - Ly : Y0 + Ly; };     // horizontal edge line
	auto HWall = [&](int32 Lx, int32 Ly, const FString& E, const TCHAR* Side, const TCHAR* Kind) { AddWall(X0 + Lx, EdgeY(Ly), true, E, Side, Kind, H); };
	auto VWall = [&](int32 Lx, int32 Ly, const FString& E, const TCHAR* Side, const TCHAR* Kind) { AddWall(X0 + Lx, Row(Ly), false, E, Side, Kind, H); };
	const TCHAR* FrontSide = bFrontPlusY ? TEXT("s") : TEXT("n");
	const TCHAR* BackSide = bFrontPlusY ? TEXT("n") : TEXT("s");

	const int32 Df = D / 2, Xk = FMath::RoundToInt(W * 0.58f), Xb1 = FMath::RoundToInt(W * 0.36f), Xb2 = FMath::RoundToInt(W * 0.64f);
	const int32 FrontDoor = FMath::Clamp(FMath::RoundToInt(W * 0.3f), 2, W - 3);

	// Floors.
	for (int32 Lx = 0; Lx < W; ++Lx)
	{
		for (int32 Ly = 0; Ly < D; ++Ly)
		{
			FName F = TEXT("wood");
			if (Ly < Df) F = Lx >= Xk ? FName(TEXT("tile")) : FName(TEXT("wood"));
			else F = (Lx >= Xb1 && Lx < Xb2) ? FName(TEXT("bath")) : FName(TEXT("carpet"));
			SetFloor(X0 + Lx, Row(Ly), F);
		}
	}
	// Exterior walls: windows every third cell, doors front and side.
	for (int32 Lx = 0; Lx < W; ++Lx)
	{
		const TCHAR* K = Lx == FrontDoor ? TEXT("door") : ((Lx % 3 == 1 && Lx != FrontDoor - 1 && Lx != FrontDoor + 1) ? TEXT("window") : TEXT("plain"));
		HWall(Lx, 0, Ext, FrontSide, K);
		HWall(Lx, D, Ext, BackSide, (Lx % 3 == 1) ? TEXT("window") : TEXT("plain"));
	}
	for (int32 Ly = 0; Ly < D; ++Ly)
	{
		const TCHAR* KL = (Ly % 3 == 1) ? TEXT("window") : TEXT("plain");
		const TCHAR* KR = Ly == Df / 2 ? TEXT("door") : ((Ly % 3 == 1) ? TEXT("window") : TEXT("plain"));
		VWall(0, Ly, Ext, TEXT("n"), KL);
		VWall(W, Ly, Ext, TEXT("s"), KR);
	}
	// Interior walls.
	const int32 B1 = Xb1 / 2, Bm = (Xb1 + Xb2) / 2, B2 = (Xb2 + W) / 2;
	for (int32 Lx = 0; Lx < W; ++Lx) HWall(Lx, Df, TEXT("int"), TEXT("n"), (Lx == B1 || Lx == Bm || Lx == B2) ? TEXT("door") : TEXT("plain"));
	for (int32 Ly = 0; Ly < Df; ++Ly) VWall(Xk, Ly, TEXT("int"), TEXT("n"), Ly == Df / 2 ? TEXT("door") : TEXT("plain"));
	for (int32 Ly = Df; Ly < D; ++Ly) { VWall(Xb1, Ly, TEXT("int"), TEXT("n"), TEXT("plain")); VWall(Xb2, Ly, TEXT("int"), TEXT("n"), TEXT("plain")); }

	// Furniture. Local frame: lx along world +X, ly from the front wall into the house. F(lx, ly) -> world.
	auto F = [&](float Lx, float Ly) { return FVector2D(X0 + Lx, bFrontPlusY ? Y0 + D - Ly : Y0 + Ly); };
	// Local directions: 0 = +lx, 1 = +ly (away from the front wall), 2 = -lx, 3 = -ly. World yaw of each.
	auto LocalYaw = [&](int32 L)
	{
		switch (L & 3) { case 0: return 0.f; case 2: return 180.f; case 1: return bFrontPlusY ? -90.f : 90.f; default: return bFrontPlusY ? 90.f : -90.f; }
	};
	// Which baked direction makes a model face local direction L. Front0 = world yaw of the model's front at direction 0.
	auto Pick = [&](const TCHAR* Base, float Front0, int32 L)
	{
		const int32 D4 = ((FMath::RoundToInt((LocalYaw(L) - Front0) / 90.f) % 4) + 4) % 4;
		return FName(*FString::Printf(TEXT("prop_%s_%d"), Base, D4));
	};
	// Put a model flush against a wall. WallDir = side of the item the wall is on (local dir); the item faces away from it.
	// Line = local coordinate of the wall line, Along = position along the wall.
	auto Against = [&](const TCHAR* Base, float Front0, int32 WallDir, float Line, float Along, bool bCollide = true)
	{
		const FName N = Pick(Base, Front0, (WallDir + 2) & 3);
		const FSprite* S = Find(N);
		if (!S) return;
		const bool bNormalX = (WallDir & 1) == 0;
		const float Half = (bNormalX ? S->BoundsMax.X - S->BoundsMin.X : S->BoundsMax.Y - S->BoundsMin.Y) * 0.005f;
		const float Off = Half + 0.08f;
		if (bNormalX) AddProp(N, F(WallDir == 0 ? Line - Off : Line + Off, Along), bCollide);
		else AddProp(N, F(Along, WallDir == 1 ? Line - Off : Line + Off), bCollide);
	};
	auto Free = [&](const TCHAR* Base, float Front0, int32 Facing, float Lx, float Ly, bool bCollide = true) { AddProp(Pick(Base, Front0, Facing), F(Lx, Ly), bCollide); };
	// Front of each model at direction 0 (checked on the baked sprites).
	constexpr float NegY = -90.f, PosY = 90.f, NegX = 180.f, PosX = 0.f;
	enum { PX = 0, PY = 1, NX = 2, NY = 3 };   // local directions
	const float Dm = float(Df), Dd = float(D), Wd = float(W);

	// Living room [0, Xk) x [0, Df): TV on the left wall, sofa facing it, coffee table on a rug between.
	{
		const float Mid = Dm * 0.5f, SofaX = FMath::Min(Xk - 1.4f, 3.4f);
		Free(TEXT("rug"), PosX, PY, SofaX * 0.52f + 0.1f, Mid, false);
		Against(TEXT("tvunit"), NegY, NX, 0.f, Mid);
		Free(TEXT("sofa"), PosY, NX, SofaX, Mid);
		Free(TEXT("coffeetable"), PosX, PY, SofaX * 0.52f + 0.15f, Mid);
		AddProp(TEXT("prop_floorlamp"), F(0.35f, 0.4f), true);
		Free(TEXT("armchair"), NegX, NX, Xk - 0.55f, 0.75f);
		if (R.FRand() < 0.7f && Xb1 / 2 >= 2) Against(TEXT("bookshelf"), NegX, PY, Dm, 0.8f);   // left of the hall doors
		AddProp(TEXT("prop_pottedplant"), F(FrontDoor + 1.45f, 0.35f));
		AddProp(TEXT("prop_coatrack"), F(FrontDoor - 0.35f, 0.4f), true);
		if (R.FRand() < 0.5f) Against(TEXT("speaker"), NegY, NX, 0.f, Mid - 1.25f);
	}
	// Kitchen [Xk, W) x [0, Df): counter run along the front wall, table with four chairs, washer by the back.
	{
		const TCHAR* Run[] = { TEXT("fridge"), TEXT("counter"), TEXT("sink"), TEXT("stove"), TEXT("counter"), TEXT("counter") };
		for (int32 i = 0; i < 6 && Xk + 0.5f + i < Wd - 0.3f; ++i) Against(Run[i], NegY, NY, 0.f, Xk + 0.5f + i);
		const float TX = (Xk + Wd) * 0.5f - 0.1f, TY = Dm * 0.62f;
		Free(TEXT("table"), PosX, PX, TX, TY);
		for (float Dx : { -0.5f, 0.5f })
		{
			Free(TEXT("chair"), NegX, NY, TX + Dx, TY + 0.85f, false);
			Free(TEXT("chair"), NegX, PY, TX + Dx, TY - 0.85f, false);
		}
		Against(TEXT("washer"), NegY, PX, Wd, Dm - 0.5f);
	}
	// Bedroom 1 [0, Xb1) x [Df, D): double bed against the back wall, nightstand, wardrobe, desk with computer.
	{
		const float BedX = 1.25f;
		Against(TEXT("bed"), NegY, PY, Dd, BedX);
		Against(TEXT("nightstand"), NegY, PY, Dd, BedX + 0.95f);
		Against(TEXT("drawers"), NegY, NX, 0.f, Dm + 0.75f);
		if (Xb1 >= 4)
		{
			Against(TEXT("deskpc"), NegY, PX, float(Xb1), Dm + 1.35f);
			Free(TEXT("chair"), NegX, PX, Xb1 - 1.05f, Dm + 1.35f, false);
		}
		AddProp(TEXT("prop_ruground"), F(BedX + 0.2f, Dd - 2.4f));
		if (R.FRand() < 0.6f) AddProp(TEXT("prop_box"), F(0.4f, Dd - 0.4f));
	}
	// Bathroom [Xb1, Xb2) x [Df, D): tub along the back wall, toilet and sink on the side walls.
	{
		Against(TEXT("bathtub"), PosX, PY, Dd, (Xb1 + Xb2) * 0.5f);
		Against(TEXT("toilet"), NegY, NX, float(Xb1), Dm + 1.0f);
		Against(TEXT("sink"), NegY, PX, float(Xb2), Dm + 1.0f);
	}
	// Bedroom 2 [Xb2, W) x [Df, D): single bed, nightstand, bookcase, side table with books, plant in the corner.
	{
		const float BedX = Xb2 + 0.75f;
		Against(TEXT("bedsingle"), NegY, PY, Dd, BedX);
		Against(TEXT("nightstand"), NegY, PY, Dd, BedX + 0.85f);
		Against(TEXT("bookcase"), NegY, PX, Wd, Dm + 1.6f);
		if (R.FRand() < 0.6f) Against(TEXT("loungechair"), NegY, PX, Wd, Dd - 1.0f); else Against(TEXT("dryer"), NegY, PX, Wd, Dd - 0.7f);
		AddProp(TEXT("prop_pottedplant"), F(Xb2 + 0.35f, Dm + 0.4f));
	}
	(void)PosY;

	// Roof (hidden when the player is inside).
	const FString Cover = R.FRand() < 0.4f ? TEXT("clayroof") : TEXT("shingle");
	const FName RoofName(*FString::Printf(TEXT("roof_%dx%d_%s_x"), W, D, *Cover));
	RoofQueue.Add(TPair<int32, FName>(H, RoofName));
}

// ---- Lots, streets --------------------------------------------------------------------------

void AOWSpriteTown::BuildLot(int32 X0, int32 Y0, int32 X1, int32 Y1, bool bStreetPlusY, FRandomStream& R)
{
	static const FIntPoint Templates[] = { FIntPoint(11, 9), FIntPoint(10, 8), FIntPoint(12, 9) };
	const FIntPoint T = Templates[R.RandHelper(3)];
	const int32 W = T.X, D = T.Y, LW = X1 - X0;
	const bool bDriveRight = R.FRand() < 0.5f;
	const int32 HX = bDriveRight ? X0 + 1 : X1 - 1 - W;
	const int32 Setback = 5;
	const int32 HY = bStreetPlusY ? Y1 - Setback - D : Y0 + Setback;
	BuildHouse(HX, HY, W, D, bStreetPlusY, R);

	// Driveway (concrete) from the sidewalk to beside the house, with a car.
	const int32 DX0 = bDriveRight ? HX + W + 1 : X0 + 1, DX1 = DX0 + 2;
	const int32 DY0 = bStreetPlusY ? HY + 2 : Y0, DY1 = bStreetPlusY ? Y1 : HY + D - 2;
	for (int32 x = DX0; x <= DX1; ++x) for (int32 y = DY0; y < DY1; ++y) SetFloor(x, y, TEXT("concrete"));
	// Front walk to the door.
	const int32 DoorX = HX + FMath::Clamp(FMath::RoundToInt(W * 0.3f), 2, W - 3);
	for (int32 y = bStreetPlusY ? HY + D : Y0; y < (bStreetPlusY ? Y1 : HY); ++y) SetFloor(DoorX, y, TEXT("sidewalk"));
	if (R.FRand() < 0.75f)
	{
		const float CY = bStreetPlusY ? Y1 - 3.2f : Y0 + 3.2f;
		const int32 Dir = R.FRand() < 0.5f ? 1 : 3;
		const float Roll = R.FRand();
		const FString Car = Roll < 0.25f ? FString::Printf(TEXT("prop_coveredcar_%d"), Dir) : (Roll < 0.5f ? FString::Printf(TEXT("car_offroad_%d"), Dir) : FString::Printf(TEXT("car_coupe%d_%d"), R.RandHelper(3) * 3, Dir));
		AddProp(FName(*Car), FVector2D(DX0 + 1.5f, CY), true);
	}
	// Trash by the driveway.
	AddProp(TEXT("prop_trashcan"), FVector2D(bDriveRight ? DX1 + 0.6f : DX0 - 0.4f, bStreetPlusY ? Y1 - 6.f : Y0 + 6.f), true);
	if (R.FRand() < 0.6f) AddProp(TEXT("prop_trashbag"), FVector2D(bDriveRight ? DX1 + 0.5f : DX0 - 0.3f, bStreetPlusY ? Y1 - 6.8f : Y0 + 6.8f));

	// Shrubs along the facade, a tree in the front yard, grass tufts and weeds everywhere outside.
	const float FacadeY = bStreetPlusY ? HY + D + 0.45f : HY - 0.45f;
	for (float x = HX + 0.4f; x < HX + W - 0.3f; x += R.FRandRange(0.7f, 1.2f))
	{
		if (FMath::Abs(x - (DoorX + 0.5f)) < 0.9f) continue;
		static const TCHAR* Shrubs[] = { TEXT("prop_shrub_a"), TEXT("prop_shrub_b"), TEXT("prop_shrub_c"), TEXT("prop_fern") };
		AddProp(Shrubs[R.RandHelper(4)], FVector2D(x, FacadeY));
	}
	if (R.FRand() < 0.8f) AddProp(TEXT("prop_tree"), FVector2D(bDriveRight ? HX + W * 0.75f : HX + W * 0.25f, bStreetPlusY ? Y1 - 2.f : Y0 + 2.f), true);
	if (R.FRand() < 0.6f) AddProp(TEXT("prop_tree"), FVector2D(R.FRandRange(X0 + 2.f, X1 - 2.f), bStreetPlusY ? Y0 + 2.5f : Y1 - 2.5f), true);
	for (int32 i = 0; i < 110; ++i)
	{
		const FVector2D P(R.FRandRange(X0 + 0.3f, X1 - 0.3f), R.FRandRange(Y0 + 0.3f, Y1 - 0.3f));
		const int32 cx = FMath::FloorToInt(P.X), cy = FMath::FloorToInt(P.Y);
		if (cx >= HX - 1 && cx <= HX + W && cy >= HY - 1 && cy <= HY + D) continue;
		if (cx >= DX0 && cx <= DX1 && cy >= DY0 && cy < DY1) continue;
		static const TCHAR* Tufts[] = { TEXT("prop_grass_a"), TEXT("prop_grass_b"), TEXT("prop_weeds"), TEXT("prop_grass_a") };
		AddProp(Tufts[R.RandHelper(4)], P);
	}
	// Hedge along one side of the front yard, mailbox at the end of the front walk.
	{
		const float HedgeX = bDriveRight ? X0 + 0.45f : X1 - 0.45f;
		const float YA = bStreetPlusY ? HY + D + 0.5f : Y0 + 1.0f, YB = bStreetPlusY ? Y1 - 1.0f : HY - 0.5f;
		for (float y = YA + 1.6f; y + 1.6f <= YB; y += 3.3f) AddProp(TEXT("hedge_y"), FVector2D(HedgeX, y), true);
		AddProp(FName(bStreetPlusY ? TEXT("prop_mailbox_1") : TEXT("prop_mailbox_3")), FVector2D(DoorX + 1.35f, bStreetPlusY ? Y1 - 0.35f : Y0 + 0.35f), true);
	}
	// Back yard: picket fence on the three back edges, junk, maybe a dirt patch.
	const int32 BY = bStreetPlusY ? Y0 : Y1;
	for (int32 x = X0; x < X1; ++x) { AddProp(TEXT("fence_x"), FVector2D(x, BY), true);  }
	const int32 SY0 = bStreetPlusY ? Y0 : HY + D + 1, SY1 = bStreetPlusY ? HY - 1 : Y1;
	for (int32 y = SY0; y < SY1; ++y)
	{
		AddProp(TEXT("fence_y"), FVector2D(X0, y), true); 
		AddProp(TEXT("fence_y"), FVector2D(X1, y), true); 
	}
	const int32 Junk = R.RandRange(1, 4);
	for (int32 i = 0; i < Junk; ++i)
	{
		static const TCHAR* J[] = { TEXT("prop_crate"), TEXT("prop_barrel"), TEXT("prop_box"), TEXT("prop_trashbag") };
		AddProp(J[R.RandHelper(4)], FVector2D(R.FRandRange(X0 + 1.f, X1 - 1.f), bStreetPlusY ? R.FRandRange(Y0 + 1.f, HY - 1.f) : R.FRandRange(HY + D + 1.f, Y1 - 1.f)), true);
	}
	if (R.FRand() < 0.5f)
	{
		const int32 gx = R.RandRange(X0 + 2, X1 - 6), gy = bStreetPlusY ? Y0 + 2 : Y1 - 5;
		for (int32 x = gx; x < gx + 4; ++x) for (int32 y = gy; y < gy + 3; ++y) SetFloor(x, y, TEXT("dirt"));
	}
	(void)LW;
}

// ---- Commercial lots (south row, fronts face the street on -Y, i.e. the camera) ---------------

void AOWSpriteTown::AddBox(int32 X0, int32 Y0, int32 W, int32 D, const FString& Ext, int32 House, TFunctionRef<const TCHAR*(int32)> FrontKind)
{
	// Exterior walls of a W x D box whose front is the Y0 edge (faces -Y): front n, back s, left n, right s.
	for (int32 Lx = 0; Lx < W; ++Lx)
	{
		AddWall(X0 + Lx, Y0, true, Ext, TEXT("n"), FrontKind(Lx), House);
		AddWall(X0 + Lx, Y0 + D, true, Ext, TEXT("s"), TEXT("plain"), House);
	}
	for (int32 Ly = 0; Ly < D; ++Ly)
	{
		AddWall(X0, Y0 + Ly, false, Ext, TEXT("n"), TEXT("plain"), House);
		AddWall(X0 + W, Y0 + Ly, false, Ext, TEXT("s"), TEXT("plain"), House);
	}
}

void AOWSpriteTown::BuildStore(int32 X0, int32 Y0, int32 X1, int32 Y1, FRandomStream& R)
{
	// Parking in front, a 14 x 10 m convenience store, a service strip behind.
	for (int32 y = Y0; y < Y1; ++y) for (int32 x = X0; x < X1; ++x) SetFloor(x, y, y >= Y1 - 2 ? FName(TEXT("grass")) : FName(TEXT("asphalt")));
	const int32 SX = X0 + 1, SY = Y0 + 9, W = 14, D = 10;
	for (int32 y = SY; y < SY + D; ++y) for (int32 x = SX; x < SX + W; ++x) SetFloor(x, y, TEXT("tile"));
	FIsoBuilding Bld; Bld.Min = FIntPoint(SX, SY); Bld.Max = FIntPoint(SX + W, SY + D); Bld.RoofSprite = TEXT("roof_14x10_flat_x"); Bld.Kind = TEXT("Store");
	const int32 H = Map->AddBuilding(Bld);
	AddBox(SX, SY, W, D, TEXT("brick"), H, [&](int32 Lx) { return (Lx == 6 || Lx == 7) ? TEXT("shopdoor") : ((Lx == 0 || Lx == W - 1) ? TEXT("plain") : TEXT("shop")); });
	// Back door into the storeroom, storeroom walls (3 x 4 m in the back-left corner).
	AddWall(SX + 1, SY + D, true, TEXT("brick"), TEXT("s"), TEXT("door"), H);
	for (int32 y = SY + 6; y < SY + D; ++y) AddWall(SX + 3, y, false, TEXT("int"), TEXT("n"), y == SY + 7 ? TEXT("door") : TEXT("plain"), H);
	for (int32 x = SX; x < SX + 3; ++x) AddWall(x, SY + 6, true, TEXT("int"), TEXT("n"), TEXT("plain"), H);
	auto P = [&](const TCHAR* S, float X, float Y, bool bC = true) { AddProp(S, FVector2D(X, Y), bC); };
	// Sales floor: checkout by the door, three rows of shelves, coolers along the back wall.
	P(TEXT("prop_checkout_2"), SX + 2.0f, SY + 1.9f);
	for (int32 Row = 0; Row < 3; ++Row)
		for (int32 k = 0; k < 4; ++k) P(TEXT("prop_shelf_0"), SX + 6.5f + k * 1.8f, SY + 3.5f + Row * 2.1f);
	for (int32 k = 0; k < 8; ++k) P(TEXT("prop_cooler_0"), SX + 4.8f + k * 1.22f, SY + D - 0.45f);
	// Storeroom stock.
	P(TEXT("prop_box"), SX + 0.6f, SY + 8.6f); P(TEXT("prop_box"), SX + 1.5f, SY + 9.3f); P(TEXT("prop_crate"), SX + 2.3f, SY + 8.3f); P(TEXT("prop_box"), SX + 0.6f, SY + 7.4f);
	// Facade: sign band, ice chest and bin by the door.
	Map->AddObjectOnBuilding(TEXT("prop_storesign_0"), FVector2D(SX + 7.0f, SY - 0.12f), H);
	P(TEXT("prop_icebox_0"), SX + 4.6f, SY - 0.5f);
	P(TEXT("prop_trashcan"), SX + 9.6f, SY - 0.45f);
	// Parking: 5 m bays perpendicular to the store, a couple of cars.
	for (int32 k = 0; k < 6; ++k)
	{
		const float LX = X0 + 1.0f + k * 2.6f;
		P(TEXT("prop_parkline_y"), LX, SY - 4.75f, false);
		P(TEXT("prop_parkline_y"), LX, SY - 2.25f, false);
	}
	P(*FString::Printf(TEXT("car_coupe%d_1"), R.RandHelper(3) * 3), X0 + 2.3f, SY - 3.4f);
	if (R.FRand() < 0.7f) P(TEXT("car_offroad_3"), X0 + 12.7f, SY - 3.4f);
	// Service strip behind: dumpster, junk.
	P(TEXT("prop_dumpster_0"), SX + 11.0f, SY + D + 1.2f);
	P(TEXT("prop_trashbag"), SX + 9.4f, SY + D + 0.8f, false);
	P(TEXT("prop_box"), SX + 12.8f, SY + D + 0.7f);
}

void AOWSpriteTown::BuildGasStation(int32 X0, int32 Y0, int32 X1, int32 Y1, FRandomStream& R)
{
	// Forecourt with a canopy over two pump islands, a 7 x 6 m kiosk behind, parking on the left.
	for (int32 y = Y0; y < Y1; ++y) for (int32 x = X0; x < X1; ++x) SetFloor(x, y, y >= Y1 - 3 ? FName(TEXT("grass")) : FName(TEXT("asphalt")));
	const int32 CX = X0 + 3, CY = Y0 + 3;   // canopy 9 x 6
	for (int32 y = CY; y < CY + 6; ++y) for (int32 x = CX; x < CX + 9; ++x) SetFloor(x, y, TEXT("concrete"));
	FIsoBuilding Can; Can.Min = FIntPoint(CX, CY); Can.Max = FIntPoint(CX + 9, CY + 6); Can.RoofSprite = TEXT("roof_9x6_canopy_x"); Can.Kind = TEXT("Canopy"); Can.bIndoor = false;
	Map->AddBuilding(Can);
	auto P = [&](const TCHAR* S, float X, float Y, bool bC = true) { AddProp(S, FVector2D(X, Y), bC); };
	for (const FVector2D& C : { FVector2D(0.6f, 0.6f), FVector2D(8.4f, 0.6f), FVector2D(0.6f, 5.4f), FVector2D(8.4f, 5.4f) }) P(TEXT("prop_pillar"), CX + C.X, CY + C.Y);
	for (float IY : { 1.8f, 4.2f })
	{
		P(TEXT("prop_pumpisland_0"), CX + 4.5f, CY + IY);
		P(TEXT("prop_gaspump_0"), CX + 3.4f, CY + IY);
		P(TEXT("prop_gaspump_0"), CX + 5.6f, CY + IY);
	}
	P(TEXT("prop_trashcan"), CX + 1.6f, CY + 3.0f);
	P(TEXT("prop_pricesign_0"), X1 - 1.4f, Y0 + 1.0f);
	// Kiosk.
	const int32 KX = X0 + 5, KY = Y0 + 12, W = 7, D = 6;
	for (int32 y = KY; y < KY + D; ++y) for (int32 x = KX; x < KX + W; ++x) SetFloor(x, y, TEXT("tile"));
	FIsoBuilding Bld; Bld.Min = FIntPoint(KX, KY); Bld.Max = FIntPoint(KX + W, KY + D); Bld.RoofSprite = TEXT("roof_7x6_flat_x"); Bld.Kind = TEXT("Kiosk");
	const int32 H = Map->AddBuilding(Bld);
	AddBox(KX, KY, W, D, TEXT("paintblue"), H, [&](int32 Lx) { return Lx == 3 ? TEXT("shopdoor") : ((Lx == 0 || Lx == W - 1) ? TEXT("plain") : TEXT("shop")); });
	AddWall(KX + W, KY + 3, false, TEXT("paintblue"), TEXT("s"), TEXT("door"), H);   // staff door
	P(TEXT("prop_checkout_0"), KX + 1.6f, KY + 2.2f);
	P(TEXT("prop_shelf_0"), KX + 4.7f, KY + 2.4f);
	for (int32 k = 0; k < 5; ++k) P(TEXT("prop_cooler_0"), KX + 1.0f + k * 1.25f, KY + D - 0.45f);
	Map->AddObjectOnBuilding(TEXT("prop_storesign_0"), FVector2D(KX + 3.5f, KY - 0.12f), H);
	P(TEXT("prop_icebox_0"), KX + 5.8f, KY - 0.5f);
	// Parking bays along the left edge.
	for (int32 k = 0; k < 3; ++k) P(TEXT("prop_parkline_x"), X0 + 1.6f, KY + k * 2.6f, false);
	if (R.FRand() < 0.8f) P(TEXT("car_offroad_0"), X0 + 2.0f, KY + 1.3f);
	// Back: grass, picket fence.
	for (int32 x = X0; x < X1; ++x) P(TEXT("fence_x"), x, Y1);
}

void AOWSpriteTown::Generate()
{
	FRandomStream R(Seed);
	Map->ResetMap(Size);
	// Main street along X (rows 29..39), cross street along Y (cols 46..55).
	auto Street = [&](bool bAlongX, int32 C0)
	{
		for (int32 k = 0; k < 11; ++k)
		{
			const FName F = (k < 2 || k > 8) ? FName(TEXT("sidewalk")) : FName(TEXT("asphalt"));
			if (bAlongX) for (int32 x = 0; x < Size.X; ++x) SetFloor(x, C0 + k, F);
			else for (int32 y = 0; y < Size.Y; ++y) SetFloor(C0 + k, y, F);
		}
	};
	Street(true, 29);
	Street(false, 46);
	// Lots: north row (street on their +Y side) and south row (street on their -Y side), either side of the cross street.
	for (int32 Row = 0; Row < 2; ++Row)
	{
		const int32 Y0 = Row == 0 ? 6 : 40, Y1 = Row == 0 ? 29 : 63;
		// South row corners by the cross street are commercial: gas station west, convenience store east.
		for (int32 x = 1; x + 15 <= 46; x += 15)
		{
			if (Row == 1 && x == 31) BuildGasStation(x, Y0, x + 15, Y1, R); else BuildLot(x, Y0, x + 15, Y1, Row == 0, R);
		}
		for (int32 x = 57; x + 15 <= Size.X; x += 15)
		{
			if (Row == 1 && x == 57) BuildStore(x, Y0, x + 15, Y1, R); else BuildLot(x, Y0, x + 15, Y1, Row == 0, R);
		}
	}
	// Street furniture: lamps on the sidewalks, a hydrant per corner, parked cars.
	for (int32 x = 5; x < Size.X; x += 18)
	{
		if (x > 44 && x < 57) continue;
		AddProp(TEXT("prop_lamp_1"), FVector2D(x + 0.5f, 29.5f), true);
		AddProp(TEXT("prop_lamp_3"), FVector2D(x + 4.5f, 39.5f), true);
	}
	AddProp(TEXT("prop_hydrant"), FVector2D(45.3f, 28.7f), true);
	AddProp(TEXT("prop_hydrant"), FVector2D(56.6f, 40.4f), true);
	AddProp(TEXT("prop_utilitybox_1"), FVector2D(20.5f, 29.4f), true);
	for (int32 x = 4; x < Size.X - 4; x += R.RandRange(7, 16))
	{
		if (x > 42 && x < 58) continue;
		const bool bNorth = R.FRand() < 0.5f;
		const int32 Dir = bNorth ? 0 : 2;
		const FString Car = R.FRand() < 0.35f ? FString::Printf(TEXT("car_offroad_%d"), Dir) : FString::Printf(TEXT("car_coupe%d_%d"), R.RandHelper(3) * 3, Dir);
		AddProp(FName(*Car), FVector2D(x, bNorth ? 32.4f : 36.6f), true);
	}
	// Weeds on the sidewalk edges.
	for (int32 i = 0; i < 120; ++i)
	{
		const bool bA = R.FRand() < 0.5f;
		AddProp(R.FRand() < 0.5f ? TEXT("prop_weeds") : TEXT("prop_grass_b"), bA ? FVector2D(R.FRandRange(0.f, Size.X), R.FRand() < 0.5f ? 29.1f : 40.9f) : FVector2D(R.FRand() < 0.5f ? 46.1f : 56.9f, R.FRandRange(0.f, Size.Y)));
	}
}

void AOWSpriteTown::Rebuild()
{
	if (!Exists(TEXT("floor_grass_0"))) return; // sprites not baked / imported yet
	RoofQueue.Reset();
	Generate();
	for (const TPair<int32, FName>& R : RoofQueue) Map->SetBuildingRoof(R.Key, R.Value);
	Map->Build();
	PostBuild();
}

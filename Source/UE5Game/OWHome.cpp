#include "OWHome.h"
#include "OWHomeWorld.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Canvas.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	const FIntPoint DirV[4] = { FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1) };
	constexpr float Thick = 14.f;
	constexpr float PBody = 24.f, PTall = 172.f, Eye = 158.f, HoloRange = 7000.f, HoloSize = 46.f;
	using Item = EHomeItem; using Tool3 = EHomeTool;
	UMaterialInterface* Mat3(const TCHAR* N) { return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Mat/%s.%s"), N, N)); }
}

AOWHome::AOWHome()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

const TCHAR* AOWHome::ToolName(EHomeTool T)
{
	const TCHAR* N[] = { TEXT("Room"), TEXT("Wall"), TEXT("Window"), TEXT("Hatch"), TEXT("Drill"), TEXT("Wheels"), TEXT("Headlight"), TEXT("Engine"), TEXT("Ballast"), TEXT("Bed"), TEXT("Crate"), TEXT("Planter"), TEXT("Stove"), TEXT("Lamp") };
	return N[FMath::Clamp(int32(T), 0, int32(EHomeTool::Num) - 1)];
}

int32 AOWHome::Count(EHomeItem I) const { int32 n = 0; for (const auto& K : Items) n += K.Value.Key == I; return n; }
int32 AOWHome::Count(EHomeMount M) const { int32 n = 0; for (const auto& K : Edges) n += K.Value.Mount == M; return n; }
bool AOWHome::Outer(FIntPoint C, int32 D) const { return Cells.Contains(C) && !Cells.Contains(C + DirV[D & 3]); }

FVector AOWHome::EdgePoint(FIntPoint C, int32 D, float Out, float Z) const
{
	return CellCenter(C) + FVector(DirV[D & 3].X, DirV[D & 3].Y, 0) * (Cell * 0.5f + Out) + FVector(0, 0, Z);
}

UStaticMeshComponent* AOWHome::Part(const TCHAR* Sh, const TCHAR* Tile, FLinearColor Tint, FVector L, FVector S, FRotator R, float Tiling, bool bBlock)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Sh, Sh)));
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(bBlock ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	C->SetCollisionObjectType(ECC_WorldDynamic);
	C->SetCollisionResponseToAllChannels(ECR_Block);
	if (World.IsValid()) C->SetMaterial(0, World->UVMat(Tile, Tint, Tiling));
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocationAndRotation(L, R);
	C->SetRelativeScale3D(S);
	C->SetRenderCustomDepth(true);
	C->RegisterComponent();
	Parts.Add(C);
	return C;
}

void AOWHome::Default()
{
	Cells.Reset(); Edges.Reset(); Items.Reset();
	for (int32 x = -1; x <= 2; ++x) for (int32 y = 0; y <= 1; ++y) Cells.Add(FIntPoint(x, y));
	auto E = [&](int32 X, int32 Y, int32 D, EHomeWall W, EHomeMount M = EHomeMount::None) { FHomeEdge F; F.Wall = W; F.Mount = M; Edges.Add(FIntVector(X, Y, D), F); };
	E(2, 0, 0, EHomeWall::Window, EHomeMount::Drill); E(2, 1, 0, EHomeWall::Window, EHomeMount::Drill);
	E(1, 1, 1, EHomeWall::Window, EHomeMount::Light); E(0, 0, 3, EHomeWall::Window); E(1, 0, 3, EHomeWall::Window, EHomeMount::Light);
	E(-1, 1, 1, EHomeWall::Hatch); E(0, 1, 1, EHomeWall::Window);
	E(-1, 0, 3, EHomeWall::Wall, EHomeMount::Wheels); E(2, 0, 3, EHomeWall::Wall, EHomeMount::Wheels); E(2, 1, 1, EHomeWall::Wall, EHomeMount::Wheels);
	Items.Add(FIntPoint(2, 0), { Item::Helm, 0 });
	Items.Add(FIntPoint(1, 1), { Item::Sonar, 0 });
	Items.Add(FIntPoint(-1, 0), { Item::Engine, 2 });
	Items.Add(FIntPoint(0, 0), { Item::Bed, 3 });
	Items.Add(FIntPoint(1, 0), { Item::Bench, 3 });
	Items.Add(FIntPoint(0, 1), { Item::Planter, 1 });
	Items.Add(FIntPoint(2, 1), { Item::Engine, 1 });
}

void AOWHome::Rebuild()
{
	for (USceneComponent* P : Parts) if (P) P->DestroyComponent();
	Parts.Reset(); Spinners.Reset(); Solid.Reset(); RoofParts.Reset();
	for (auto& W : WallParts) W.Reset();
	if (World.IsValid()) for (int32 k = 0; k < 4; ++k) World->PaneOn[k] = HasXRay(k);
	Hull = FBox(ForceInit);
	const FLinearColor Wood(0.85f, 0.7f, 0.52f), Panel(0.72f, 0.7f, 0.64f), Shell(0.75f, 0.5f, 0.24f), Dark(0.35f, 0.36f, 0.38f);
	auto Box = [&](FVector Lo, FVector Hi, FIntPoint C, int32 D, EHomeItem I = Item::None, bool bFloor = false) { FHomeBox B; B.B = FBox(Lo, Hi); B.Cell = C; B.Dir = D; B.Item = I; B.bFloor = bFloor; Solid.Add(B); };
	auto Light = [&](FVector L, FLinearColor Col, float I, float Rad) { UPointLightComponent* P = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient); P->SetupAttachment(RootComponent); P->SetRelativeLocation(L); P->SetIntensityUnits(ELightUnits::Unitless); P->SetIntensity(I * 900.f); P->SetAttenuationRadius(Rad); P->SetLightColor(Col); P->SetCastShadows(false); P->RegisterComponent(); Parts.Add(P); };
	Mass = 0.f;
	for (const FIntPoint& C : Cells)
	{
		const FVector O = CellCenter(C);
		const float H = Cell * 0.5f;
		Hull += FBox(O + FVector(-H, -H, -Thick), O + FVector(H, H, Height + Thick));
		Mass += 3000.f;
		Part(TEXT("Cube"), TEXT("wood_floor"), Wood, O + FVector(0, 0, -Thick * 0.5f), FVector(Cell / 100.f, Cell / 100.f, Thick / 100.f), FRotator::ZeroRotator, 2.f, true);
		Part(TEXT("Cube"), TEXT("metal"), Panel, O + FVector(0, 0, Height + Thick * 0.5f), FVector(Cell / 100.f, Cell / 100.f, Thick / 100.f), FRotator::ZeroRotator, 2.f, true);
		RoofParts.Add(Parts.Last());
		Part(TEXT("Cube"), TEXT("wood"), FLinearColor(0.55f, 0.42f, 0.3f), O + FVector(0, 0, Height - 7), FVector(Cell / 100.f, 0.12f, 0.14f));
		RoofParts.Add(Parts.Last());
		Box(O + FVector(-H, -H, -Thick), O + FVector(H, H, 0), C, -1, Item::None, true);
		Box(O + FVector(-H, -H, Height), O + FVector(H, H, Height + Thick), C, -1);
		for (int32 d = 0; d < 4; ++d)
		{
			if (!Outer(C, d)) continue;
			const FHomeEdge E = Edges.FindRef(FIntVector(C.X, C.Y, d));
			const FVector N(DirV[d].X, DirV[d].Y, 0), T(-N.Y, N.X, 0);
			const FVector M = O + N * (H - Thick * 0.5f);
			auto Slab = [&](float U, float W, float Z, float Hh, const TCHAR* Tile, FLinearColor Col, float Ti)
			{
				const FVector A = N.GetAbs() * Thick + T.GetAbs() * W + FVector(0, 0, Hh);
				Part(TEXT("Cube"), Tile, Col, M + T * U + FVector(0, 0, Z), A / 100.f, FRotator::ZeroRotator, Ti, true);
				WallParts[d].Add(Parts.Last());
			};
			const FVector Half = N.GetAbs() * Thick * 0.5f + T.GetAbs() * H + FVector(0, 0, Height * 0.5f);
			Box(M + FVector(0, 0, Height * 0.5f) - Half, M + FVector(0, 0, Height * 0.5f) + Half, C, d);
			Part(TEXT("Cube"), TEXT("metal"), Shell, M + FVector(0, 0, 16), (N.GetAbs() * (Thick + 1.f) + T.GetAbs() * Cell + FVector(0, 0, 34)) / 100.f, FRotator::ZeroRotator, 1.f);   // the sill that stays when the wall is cut
			if (E.Wall == EHomeWall::Wall) Slab(0, Cell, Height * 0.5f, Height, TEXT("metal"), Panel, 2.f);
			else if (E.Wall == EHomeWall::Window)
			{
				const bool bFront = d == 0;
				const float Lo = bFront ? 45.f : 80.f, Hi = bFront ? 228.f : 200.f, Post = bFront ? 6.f : 24.f;
				Slab(0, Cell, Lo * 0.5f, Lo, TEXT("metal"), Panel, 2.f); Slab(0, Cell, (Hi + Height) * 0.5f, Height - Hi, TEXT("metal"), Panel, 2.f);
				Slab(-H + Post * 0.5f, Post, (Lo + Hi) * 0.5f, Hi - Lo, TEXT("steel"), Dark, 1.f); Slab(H - Post * 0.5f, Post, (Lo + Hi) * 0.5f, Hi - Lo, TEXT("steel"), Dark, 1.f);
				UStaticMeshComponent* G = Part(TEXT("Cube"), TEXT("plastic"), Dark, M + FVector(0, 0, (Lo + Hi) * 0.5f), (N.GetAbs() * 3.f + T.GetAbs() * (Cell - Post * 2.f) + FVector(0, 0, Hi - Lo)) / 100.f, FRotator::ZeroRotator, 1.f, true);
				UMaterialInstanceDynamic* GM = UMaterialInstanceDynamic::Create(Mat3(TEXT("M_RigWater_v1")), this);
				GM->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.03f, 0.03f)); GM->SetScalarParameterValue(TEXT("Opacity"), 0.12f);
				G->SetMaterial(0, GM); G->SetCastShadow(false);
				WallParts[d].Add(G);
				if (HasXRay(d)) { G->SetMaterial(0, Mat3(TEXT("M_XRayGlass_v1"))); G->SetRenderCustomDepth(true); }
				// A window lights what is right outside it.
				Light(M + N * 34.f + FVector(0, 0, 175), FLinearColor(1.f, 0.85f, 0.62f), 2.2f, 420.f);
			}
			else
			{
				Slab(-H + 35, 70, Height * 0.5f, Height, TEXT("metal"), Panel, 2.f); Slab(H - 35, 70, Height * 0.5f, Height, TEXT("metal"), Panel, 2.f); Slab(0, 100, 228, 44, TEXT("metal"), Panel, 1.f);
				Slab(0, 98, 103, 206, TEXT("metal"), FLinearColor(0.95f, 0.45f, 0.12f), 1.f);
				Part(TEXT("Cylinder"), TEXT("steel"), Dark, M - N * 12.f + FVector(0, 0, 110), FVector(0.4f, 0.4f, 0.06f), d % 2 ? FRotator(0, 0, 90) : FRotator(90, 0, 0));
			}
			const FRotator Face(0, d * 90.f, 0);
			const FVector Om = M + N * (Thick * 0.5f);
			if (E.Mount == EHomeMount::Drill)
			{
				Mass += 2500.f;
				USpotLightComponent* Hd = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
				Hd->SetupAttachment(RootComponent);
				Hd->SetRelativeLocationAndRotation(Om + N * 60.f + FVector(0, 0, 225), FRotator(-8, d * 90.f, 0));
				Hd->SetIntensityUnits(ELightUnits::Unitless); Hd->SetIntensity(110000.f); Hd->SetAttenuationRadius(3500.f); Hd->SetOuterConeAngle(42.f); Hd->SetLightColor(FLinearColor(1.f, 0.92f, 0.75f)); Hd->SetCastShadows(false);
				Hd->RegisterComponent();
				Parts.Add(Hd);
			}
			else if (E.Mount == EHomeMount::Wheels)
			{
				Mass += 900.f;
				for (const float u : { -60.f, 60.f }) Part(TEXT("Cylinder"), TEXT("rubber"), FLinearColor(0.7f, 0.7f, 0.7f), Om + N * 22.f + T * u + FVector(0, 0, 10), FVector(1.1f, 1.1f, 0.4f), d % 2 ? FRotator(0, 0, 90) : FRotator(90, 0, 0));
			}
			else if (E.Mount == EHomeMount::Light)
			{
				Mass += 100.f;
				Part(TEXT("Cylinder"), TEXT("plastic"), FLinearColor(2.f, 1.8f, 1.2f), Om + N * 12.f + FVector(0, 0, 236), FVector(0.4f, 0.4f, 0.24f), (Face.Quaternion() * FRotator(-90, 0, 0).Quaternion()).Rotator());
				USpotLightComponent* S = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
				S->SetupAttachment(RootComponent);
				S->SetRelativeLocationAndRotation(Om + N * 30.f + FVector(0, 0, 236), FRotator(-12, d * 90.f, 0));
				S->SetIntensityUnits(ELightUnits::Unitless); S->SetIntensity(90000.f); S->SetAttenuationRadius(2600.f); S->SetOuterConeAngle(48.f); S->SetLightColor(FLinearColor(1.f, 0.92f, 0.75f)); S->SetCastShadows(false);
				S->RegisterComponent();
				Parts.Add(S);
			}
		}
		if ((C.X + C.Y) % 2 == 0)
		{
			Part(TEXT("Cube"), TEXT("plastic"), FLinearColor(2.f, 1.7f, 1.2f), O + FVector(0, 0, Height - 16), FVector(0.5f, 0.12f, 0.06f));
			RoofParts.Add(Parts.Last());
			Light(O + FVector(0, 0, Height - 40), FLinearColor(1.f, 0.82f, 0.6f), 3.2f, 420.f);
		}
		const TPair<EHomeItem, int32> I = Items.FindRef(C);
		if (I.Key == Item::None) continue;
		// Furniture stands against the side it faces away from; frame: +X toward that side.
		const FRotator Ro(0, I.Value * 90.f, 0);
		auto L = [&](float X, float Y, float Z) { return O + Ro.RotateVector(FVector(X, Y, 0)) + FVector(0, 0, Z); };
		auto P = [&](const TCHAR* Sh, const TCHAR* Ti, FLinearColor Col, float X, float Y, float Z, FVector S, FRotator Extra = FRotator::ZeroRotator) { return Part(Sh, Ti, Col, L(X, Y, Z), S, (Ro.Quaternion() * Extra.Quaternion()).Rotator()); };
		auto Block = [&](float X, float Hx, float Hy, float Hz) { const FVector Q = L(X, 0, 0), Ex = Ro.RotateVector(FVector(Hx, Hy, 0)).GetAbs(); Box(Q - Ex, Q + Ex + FVector(0, 0, Hz), C, -1, I.Key); };
		switch (I.Key)
		{
		case Item::Helm: P(TEXT("Cube"), TEXT("wood"), Wood, 72, 0, 40, FVector(0.5f, 1.6f, 0.8f)); P(TEXT("Cube"), TEXT("steel"), Dark, 62, 0, 88, FVector(0.5f, 1.5f, 0.08f), FRotator(20, 0, 0)); P(TEXT("Cylinder"), TEXT("leather"), FLinearColor(0.5f, 0.3f, 0.2f), 38, 0, 104, FVector(0.5f, 0.5f, 0.05f), FRotator(-60, 0, 0)); P(TEXT("Cube"), TEXT("plastic"), FLinearColor(0.3f, 1.4f, 0.7f), 70, 45, 98, FVector(0.04f, 0.3f, 0.16f)); Block(72, 28, 80, 95); Mass += 200.f; break;
		case Item::Bench: P(TEXT("Cube"), TEXT("wood"), Wood, 76, 0, 42, FVector(0.6f, 1.9f, 0.84f)); P(TEXT("Cube"), TEXT("steel"), Dark, 76, 0, 87, FVector(0.64f, 2.f, 0.06f)); P(TEXT("Cube"), TEXT("metal"), FLinearColor(0.7f, 0.25f, 0.2f), 80, -60, 103, FVector(0.3f, 0.4f, 0.26f)); P(TEXT("Cylinder"), TEXT("plastic"), FLinearColor(0.2f, 0.9f, 0.7f), 72, 35, 92, FVector(0.4f, 0.4f, 0.03f)); Block(76, 32, 98, 92); Light(L(40, 0, 150), FLinearColor(0.9f, 0.95f, 1.f), 1.6f, 240.f); Mass += 200.f; break;
		case Item::Sonar: P(TEXT("Cylinder"), TEXT("wood"), Wood, 0, 0, 38, FVector(0.5f, 0.5f, 0.76f)); P(TEXT("Cylinder"), TEXT("steel"), Dark, 0, 0, 80, FVector(1.25f, 1.25f, 0.08f)); P(TEXT("Cylinder"), TEXT("plastic"), FLinearColor(0.02f, 0.12f, 0.08f), 0, 0, 84.5f, FVector(1.1f, 1.1f, 0.01f)); Block(0, 44, 44, 85); Light(L(0, 0, 125), FLinearColor(0.3f, 1.f, 0.65f), 1.4f, 260.f); Mass += 200.f; break;
		case Item::Engine: P(TEXT("Cube"), TEXT("metal"), FLinearColor(0.75f, 0.3f, 0.22f), 60, 0, 60, FVector(0.8f, 1.5f, 1.2f)); P(TEXT("Cylinder"), TEXT("steel"), Dark, 60, -40, 160, FVector(0.28f, 0.28f, 1.0f)); for (int32 k = 0; k < 4; ++k) P(TEXT("Cube"), TEXT("steel"), Dark, 18, -50 + k * 34, 65, FVector(0.06f, 0.14f, 0.8f)); Block(60, 42, 75, 120); Light(L(5, 0, 70), FLinearColor(1.f, 0.35f, 0.12f), 1.5f, 220.f); Mass += 2500.f; break;
		case Item::Bed: P(TEXT("Cube"), TEXT("wood"), Wood, 68, 0, 18, FVector(0.9f, 2.0f, 0.36f)); P(TEXT("Cube"), TEXT("fabric"), FLinearColor(0.35f, 0.45f, 0.6f), 68, 0, 42, FVector(0.86f, 1.94f, 0.14f)); P(TEXT("Cube"), TEXT("fabric"), FLinearColor(0.9f, 0.88f, 0.8f), 68, 72, 54, FVector(0.6f, 0.4f, 0.12f)); Block(68, 46, 100, 48); Mass += 80.f; break;
		case Item::Crate: P(TEXT("Cube"), TEXT("wood"), FLinearColor(0.8f, 0.62f, 0.4f), 70, -35, 38, FVector(0.76f)); P(TEXT("Cube"), TEXT("wood"), FLinearColor(0.7f, 0.55f, 0.36f), 74, 42, 30, FVector(0.6f)); P(TEXT("Cube"), TEXT("wood"), FLinearColor(0.75f, 0.58f, 0.38f), 72, -30, 100, FVector(0.5f)); Block(70, 40, 76, 78); Mass += 100.f; break;
		case Item::Planter: P(TEXT("Cube"), TEXT("wood"), Wood, 76, 0, 25, FVector(0.6f, 1.8f, 0.5f)); P(TEXT("Cube"), TEXT("dirt"), FLinearColor(0.8f, 0.7f, 0.6f), 76, 0, 51, FVector(0.5f, 1.7f, 0.04f)); for (int32 k = 0; k < 6; ++k) P(TEXT("Cone"), TEXT("foliage"), FLinearColor(0.55f, 0.9f, 0.4f), 76, -70 + k * 28, 72, FVector(0.24f, 0.24f, 0.4f)); Block(76, 32, 92, 55); Light(L(60, 0, 150), FLinearColor(0.9f, 0.55f, 1.f), 1.2f, 240.f); Mass += 200.f; break;
		case Item::Stove: P(TEXT("Cube"), TEXT("metal"), Dark, 74, 0, 45, FVector(0.7f, 0.9f, 0.9f)); P(TEXT("Cylinder"), TEXT("steel"), Dark, 86, 0, 170, FVector(0.2f, 0.2f, 1.6f)); P(TEXT("Cube"), TEXT("plastic"), FLinearColor(3.f, 1.f, 0.2f), 38, 0, 40, FVector(0.02f, 0.4f, 0.2f)); Block(74, 36, 46, 92); Light(L(20, 0, 50), FLinearColor(1.f, 0.45f, 0.15f), 3.f, 320.f); Mass += 250.f; break;
		case Item::Lamp: P(TEXT("Cylinder"), TEXT("wood"), Wood, 86, 0, 65, FVector(0.08f, 0.08f, 1.3f)); P(TEXT("Cone"), TEXT("fabric"), FLinearColor(1.8f, 1.4f, 0.8f), 86, 0, 142, FVector(0.45f, 0.45f, 0.35f)); Block(86, 12, 12, 150); Light(L(70, 0, 135), FLinearColor(1.f, 0.75f, 0.45f), 5.f, 420.f); Mass += 20.f; break;
		case Item::Ballast: P(TEXT("Cylinder"), TEXT("metal"), FLinearColor(0.3f, 0.5f, 0.65f), 66, 0, 80, FVector(0.9f, 0.9f, 1.6f)); Block(66, 45, 45, 160); Mass += 20000.f; break;
		default: break;
		}
	}
	const FVector S = Hull.GetSize() / 100.f;
	// The cutter: a ring of teeth on five thin arms, so the driver looks through it at the face it is cutting.
	if (Count(EHomeMount::Drill))
	{
		Cutter = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
		Cutter->SetMobility(EComponentMobility::Movable);
		Cutter->SetupAttachment(RootComponent);
		Cutter->SetRelativeLocation(FVector(Hull.Max.X + 150.f, Hull.GetCenter().Y, Hull.GetCenter().Z));
		Cutter->RegisterComponent();
		Parts.Add(Cutter);
		auto CP = [&](const TCHAR* Sh, const TCHAR* Ti, FLinearColor Col, FVector Lc, FVector Sc, FRotator Ro) { UStaticMeshComponent* C = Part(Sh, Ti, Col, Lc, Sc, Ro); C->AttachToComponent(Cutter, FAttachmentTransformRules::KeepRelativeTransform); C->SetCastShadow(false); };
		const FLinearColor St(0.75f, 0.77f, 0.8f), Tooth(0.95f, 0.7f, 0.35f);
		constexpr float Rad = 240.f;
		for (int32 k = 0; k < 24; ++k)
		{
			const float A = k * 15.f, Ar = FMath::DegreesToRadians(A);
			const FVector O(0, FMath::Cos(Ar) * Rad, FMath::Sin(Ar) * Rad);
			CP(TEXT("Cube"), TEXT("steel"), St, O, FVector(0.5f, 0.28f, 0.68f), FRotator(0, 0, -A));
			CP(TEXT("Cone"), TEXT("metal"), Tooth, O + FVector(48, 0, 0), FVector(0.24f, 0.24f, 0.5f), FRotator(-90, 0, 0));
		}
		for (int32 k = 0; k < 5; ++k)
		{
			const float A = k * 72.f, Ar = FMath::DegreesToRadians(A);
			const FVector Dr(0, FMath::Cos(Ar), FMath::Sin(Ar));
			CP(TEXT("Cube"), TEXT("steel"), FLinearColor(0.45f, 0.47f, 0.5f), Dr * Rad * 0.5f, FVector(0.16f, Rad / 100.f, 0.14f), FRotator(0, 0, -A));
			for (int32 j = 1; j < 5; ++j) CP(TEXT("Cone"), TEXT("metal"), Tooth, Dr * Rad * (j / 5.f) + FVector(34, 0, 0), FVector(0.15f, 0.15f, 0.5f), FRotator(-90, 0, 0));
		}
		CP(TEXT("Cone"), TEXT("steel"), St, FVector(40, 0, 0), FVector(0.6f, 0.6f, 0.9f), FRotator(-90, 0, 0));
		CP(TEXT("Cylinder"), TEXT("metal"), Dark, FVector(-60, 0, 0), FVector(0.3f, 0.3f, 1.2f), FRotator(-90, 0, 0));
		// Work lights on the face.
		for (const float y : { -190.f, 190.f }) Light(FVector(Hull.Max.X + 90.f, Hull.GetCenter().Y + y, 205.f), FLinearColor(1.f, 0.85f, 0.6f), 9.f, 520.f);
	}
	else Cutter = nullptr;
	// A soft fill over the whole vehicle: enough to read the pit and the face being cut.
	Light(Hull.GetCenter() + FVector(0, 0, 650), FLinearColor(1.f, 0.88f, 0.72f), 150.f, 2800.f);
	Light(FVector(Hull.Max.X + 320.f, Hull.GetCenter().Y, 430), FLinearColor(1.f, 0.8f, 0.55f), 60.f, 1200.f);
	FaceA = S.Y * S.Z; SideA = 2.f * (S.X * S.Y + S.X * S.Z); Vol = Cells.Num() * FMath::Square(Cell / 100.f) * S.Z;
	// Hull plates: what you see from outside.
	for (const FIntPoint& C : Cells)
	{
		Part(TEXT("Cube"), TEXT("metal"), Shell, CellCenter(C) + FVector(0, 0, Height + Thick + 4), FVector(Cell / 100.f, Cell / 100.f, 0.08f), FRotator::ZeroRotator, 2.f);
		RoofParts.Add(Parts.Last());
	}
}

void AOWHome::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWHomeWorld> It(GetWorld()); It; ++It) { World = *It; break; }
	const FLinearColor C[] = { FLinearColor(0.02f, 0.42f, 0.22f), FLinearColor(0.16f, 0.13f, 0.1f), FLinearColor(0.22f, 0.17f, 0.05f), FLinearColor(0.9f, 0.1f, 0.03f) };
	for (int32 k = 0; k < 4; ++k)
	{
		UInstancedStaticMeshComponent* P = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		P->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Mat3(TEXT("M_RigFlat_v1")), this);
		M->SetVectorParameterValue(TEXT("Color"), C[k]);
		P->SetMaterial(0, M);
		P->SetMobility(EComponentMobility::Movable);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCastShadow(false);
		P->SetupAttachment(RootComponent);
		P->RegisterComponent();
		HoloPools.Add(P);
	}
	ChipPool = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	ChipPool->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	if (World.IsValid()) ChipPool->SetMaterial(0, World->UVMat(TEXT("dirt"), FLinearColor(1.1f, 0.85f, 0.65f)));
	ChipPool->SetMobility(EComponentMobility::Movable);
	ChipPool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChipPool->SetCastShadow(false);
	ChipPool->SetupAttachment(RootComponent);
	ChipPool->RegisterComponent();
	Chips.SetNum(260);
	for (int32 i = 0; i < Chips.Num(); ++i) ChipPool->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001f)));
	Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(FOWDrillSynth::Rate);
	Wave->NumChannels = 1;
	Wave->Duration = INDEFINITELY_LOOPING_DURATION;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Audio = UGameplayStatics::SpawnSound2D(this, Wave, 0.8f);
	XRay.Add(0);   // for trying out the digging, the front pane comes fitted; later it has to be made and fitted
	Default(); Rebuild();   // one fixed vehicle for now; Load() comes back with building
}

void AOWHome::Place(FVector At, float Yaw) { SetActorLocationAndRotation(At, FRotator(0, Yaw, 0)); Speed = Vz = Power = 0.f; }

bool AOWHome::Build(EHomeTool T, int32 X, int32 Y, int32 D)
{
	const FIntPoint C(X, Y);
	if (!Cells.Contains(C)) return false;
	D &= 3;
	const FIntVector K(X, Y, D);
	if (T == Tool3::Room)
	{
		const FIntPoint N = C + DirV[D];
		if (!Outer(C, D) || Cells.Num() >= 40 || FMath::Abs(N.X) > 8 || FMath::Abs(N.Y) > 8) return false;
		Cells.Add(N);
		for (int32 d = 0; d < 4; ++d) if (Cells.Contains(N + DirV[d])) Edges.Remove(FIntVector(N.X + DirV[d].X, N.Y + DirV[d].Y, (d + 2) & 3));   // shared walls open up
	}
	else if (T <= Tool3::Light)
	{
		if (!Outer(C, D)) return false;
		FHomeEdge& E = Edges.FindOrAdd(K);
		if (T == Tool3::Wall) E.Wall = EHomeWall::Wall;
		else if (T == Tool3::Window) E.Wall = EHomeWall::Window;
		else if (T == Tool3::Hatch) { E.Wall = EHomeWall::Hatch; E.Mount = EHomeMount::None; }
		else
		{
			if (T == Tool3::Drill && D != 0) { Say(TEXT("Drills go on the front (the helm end)")); return false; }
			if (E.Wall == EHomeWall::Hatch) return false;
			E.Mount = T == Tool3::Drill ? EHomeMount::Drill : T == Tool3::Wheels ? EHomeMount::Wheels : EHomeMount::Light;
		}
	}
	else
	{
		if (Items.FindRef(C).Key != Item::None) return false;
		const EHomeItem I = T == Tool3::Engine ? Item::Engine : T == Tool3::Ballast ? Item::Ballast : T == Tool3::Bed ? Item::Bed : T == Tool3::Crate ? Item::Crate : T == Tool3::Planter ? Item::Planter : T == Tool3::Stove ? Item::Stove : Item::Lamp;
		Items.Add(C, { I, D });
	}
	Rebuild(); Save();
	return true;
}

bool AOWHome::Remove(int32 X, int32 Y, int32 D)
{
	const FIntPoint C(X, Y);
	const FIntVector K(X, Y, D & 3);
	if (D >= 0 && Edges.Contains(K) && Outer(C, D))
	{
		FHomeEdge& E = Edges[K];
		if (E.Mount != EHomeMount::None) E.Mount = EHomeMount::None;
		else if (E.Wall != EHomeWall::Wall)
		{
			int32 H = 0; for (const auto& Q : Edges) H += Q.Value.Wall == EHomeWall::Hatch;
			if (E.Wall == EHomeWall::Hatch && H <= 1) { Say(TEXT("Keep at least one hatch")); return false; }
			Edges.Remove(K);
		}
		else Edges.Remove(K);
	}
	else if (D < 0)
	{
		const EHomeItem I = Items.FindRef(C).Key;
		if (I == Item::None || I == Item::Helm || I == Item::Sonar) return false;
		Items.Remove(C);
	}
	else return false;
	Rebuild(); Save();
	return true;
}

bool AOWHome::Save() const
{
	FString S;
	for (const FIntPoint& C : Cells) S += FString::Printf(TEXT("C %d %d 0 0 0\n"), C.X, C.Y);
	for (const auto& E : Edges) S += FString::Printf(TEXT("E %d %d %d %d %d\n"), E.Key.X, E.Key.Y, E.Key.Z, int32(E.Value.Wall), int32(E.Value.Mount));
	for (const auto& I : Items) S += FString::Printf(TEXT("I %d %d %d %d 0\n"), I.Key.X, I.Key.Y, int32(I.Value.Key), I.Value.Value);
	return FFileHelper::SaveStringToFile(S, *(FPaths::ProjectSavedDir() / TEXT("home_design.txt")));
}

bool AOWHome::Load()
{
	TArray<FString> Ls;
	if (!FFileHelper::LoadFileToStringArray(Ls, *(FPaths::ProjectSavedDir() / TEXT("home_design.txt")))) return false;
	TSet<FIntPoint> NC; TMap<FIntVector, FHomeEdge> NE; TMap<FIntPoint, TPair<EHomeItem, int32>> NI; bool bHelm = false, bHatch = false;
	for (const FString& Q : Ls)
	{
		TArray<FString> T; Q.ParseIntoArrayWS(T);
		if (T.Num() != 6) continue;
		int32 v[5]; for (int32 i = 0; i < 5; ++i) v[i] = FCString::Atoi(*T[i + 1]);
		if (T[0] == TEXT("C")) NC.Add(FIntPoint(v[0], v[1]));
		else if (T[0] == TEXT("E") && v[3] >= 0 && v[3] <= 2 && v[4] >= 0 && v[4] <= 3) { FHomeEdge E; E.Wall = EHomeWall(v[3]); E.Mount = EHomeMount(v[4]); NE.Add(FIntVector(v[0], v[1], v[2] & 3), E); bHatch |= E.Wall == EHomeWall::Hatch; }
		else if (T[0] == TEXT("I") && v[2] >= 0 && v[2] <= int32(Item::Ballast)) { NI.Add(FIntPoint(v[0], v[1]), { EHomeItem(v[2]), v[3] & 3 }); bHelm |= EHomeItem(v[2]) == Item::Helm; }
	}
	if (!NC.Contains(FIntPoint(0, 0)) || !bHelm || !bHatch) return false;
	Cells = NC; Edges = NE; Items = NI;
	Rebuild();
	return true;
}

int32 AOWHome::Trace(const FVector& F, const FVector& D, float Max, float& OutT) const
{
	int32 Best = INDEX_NONE; OutT = Max;
	for (int32 i = 0; i < Solid.Num(); ++i)
	{
		float T0 = 0.f, T1 = OutT; bool bMiss = false;
		for (int32 a = 0; a < 3 && !bMiss; ++a)
		{
			if (FMath::Abs(D[a]) < 1e-6f) { bMiss = F[a] < Solid[i].B.Min[a] || F[a] > Solid[i].B.Max[a]; continue; }
			float A = (Solid[i].B.Min[a] - F[a]) / D[a], B = (Solid[i].B.Max[a] - F[a]) / D[a];
			if (A > B) Swap(A, B);
			T0 = FMath::Max(T0, A); T1 = FMath::Min(T1, B);
			bMiss = T0 > T1;
		}
		if (!bMiss && T0 < OutT) { OutT = T0; Best = i; }
	}
	return Best;
}

bool AOWHome::HatchClear(FIntPoint C, int32 D, FVector& Out) const
{
	if (!World.IsValid()) return false;
	Out = GetActorTransform().TransformPosition(EdgePoint(C, D, 75.f, 100.f));
	// The floor outside may be lower or a little higher than the sill.
	const float Fl = World->FloorAt(Out + FVector(0, 0, 60));
	if (Fl < -1e5f || Out.Z - Fl > 450.f) return false;
	Out.Z = Fl + 100.f;
	return !World->Solid(Out) && !World->Solid(Out + FVector(0, 0, 80));
}

void AOWHome::Ping()
{
	if (PingT >= 0.f && PingT < 2.f) return;
	PingT = 0.f;
	PingFrom = GetActorTransform().TransformPosition(Hull.GetCenter());
	TArray<AOWHomeWorld::FEcho> E;
	World->Sonar(PingFrom, HoloRange, 5200, E);
	for (UInstancedStaticMeshComponent* P : HoloPools) P->ClearInstances();
	HoloPts.Reset();
	int32 Sf = 0; E.RemoveAll([&](const AOWHomeWorld::FEcho& Q) { return Q.Kind == 2 && (Sf++ % 4); });   // the surface is one big sheet: thin it out
	for (const auto& Q : E) HoloPts.Add({ Q.P, Q.Kind, float(FVector::Dist(Q.P, PingFrom)), HoloPools[Q.Kind]->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.0001f))) });
	HoloPools[3]->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.02f)));
	int32 Hollow = 0; for (const auto& Q : E) Hollow += Q.Kind == 0;
	Say(Hollow > 40 ? TEXT("The echo comes back hollow. Something is out there.") : Hollow ? TEXT("A thin, hollow echo, far off.") : TEXT("Only earth."));
}

void AOWHome::Holo(float Dt)
{
	FIntPoint At(0, 0); bool b = false;
	for (const auto& I : Items) if (I.Value.Key == Item::Sonar) { At = I.Key; b = true; }
	if (!b || PingT < 0.f) return;
	PingT += Dt;
	// A map of the earth around you, kept upright and turned with the world: the home is the red speck in the middle.
	const FVector C = CellCenter(At) + FVector(0, 0, 132);
	const FTransform T = GetActorTransform();
	const FVector Now = T.TransformPosition(Hull.GetCenter());
	const float Front = PingT * HoloRange * 0.6f;
	for (int32 i = 0; i < HoloPts.Num(); ++i)
	{
		const FHoloPoint& Q = HoloPts[i];
		const FVector Rel = T.InverseTransformVectorNoScale(Q.P - Now) / HoloRange * HoloSize;
		const bool bShow = Q.D < Front && Rel.Size() < HoloSize * 1.05f;
		HoloPools[Q.Kind]->UpdateInstanceTransform(Q.Inst, FTransform(FQuat::Identity, C + Rel, FVector(bShow ? (Q.Kind == 0 ? 0.007f : 0.005f) : 0.0001f)), false, false, true);
	}
	if (HoloPools[3]->GetInstanceCount()) HoloPools[3]->UpdateInstanceTransform(0, FTransform(FQuat::Identity, C, FVector(0.03f, 0.015f, 0.015f)), false, false, true);
	for (UInstancedStaticMeshComponent* P : HoloPools) P->MarkRenderStateDirty();
}

void AOWHome::Step(float Dt)
{
	FTransform T = GetActorTransform();
	const FVector Ce = Hull.GetCenter(), Ex = Hull.GetExtent();
	int32 In = 0, N = 0; bool bNose = false;
	for (const float x : { -0.95f, -0.3f, 0.3f, 0.95f }) for (const float y : { -0.8f, 0.8f }) for (const float z : { -0.55f, 0.f, 0.8f })
	{
		const bool b = World->Solid(T.TransformPosition(Ce + FVector(x * Ex.X, y * Ex.Y, z * Ex.Z)));
		In += b; N++; bNose |= b && x > 0.9f;
	}
	SoilFrac = float(In) / N;
	const FBurrowMachine& Mc = World->Machine;
	const bool bWants = Helm.X > 0.1f && (SoilFrac > 0.05f || bNose || Helm.Z < -0.1f);
	if (bWants && !CanDig() && NoteTime < 1.f) Say(TEXT("Nothing but earth through ordinary glass. You can't drill blind: fit X-ray glass to the front window."));
	const float Pw = (CanDig() && !bHot) ? FMath::Min(Count(Item::Engine) * Mc.EngineW, Count(EHomeMount::Drill) * Mc.DrillW) : 0.f;
	FRotator R = T.Rotator();
	FVector L = T.GetLocation();
	const bool bDriven = !Helm.IsNearlyZero(0.01f);
	Power += (Helm.X - Power) * (1.f - FMath::Exp(-Dt / float(Mc.SpinUp)));
	const bool bDig = Pw > 0.f && FMath::Abs(Power) > 0.05f;
	// Drilling into the floor or the surface: nose down under power.
	const bool bDiving = bDig && Helm.Z < -0.1f && Helm.X > 0.1f;
	const float Target = Helm.Z * 24.f;
	if (InSoil() || (bDiving && SoilFrac >= 0.f) || (SoilFrac > 0.12f && R.Pitch < -3.f && Helm.X > 0.1f))
	{
		// F1-F4 of design/gdd/burrowing.md.
		const FSoilLayer& Ly = World->LayerAt(L.Z);
		const double Z = FMath::Max(0.0, -L.Z / 100.0), Sv = OWSoil3::VerticalPressure(Ly, Ex.Y / 50.0, Mc.K, Z), S = OWSoil3::Strength(Ly, Sv, Mc.K), Sr = OWSoil3::Remoulded(Ly, S);
		const float Want = Pw > 0.f ? FMath::Sign(Power) * OWSoil3::Advance(Pw * FMath::Abs(Power), Mc.Eta, Ly, FaceA, SideA, Sr, Mc.Cd) * (Power < 0.f ? 0.5f : 1.f) : 0.f;
		Speed += (Want - Speed) * (1.f - FMath::Exp(-Dt / 0.5f));
		if (FMath::Abs(Speed) < 0.02f && !bDig) Speed = 0.f;
		R.Pitch = FMath::FInterpConstantTo(R.Pitch, Target, Dt, 9.f * FMath::Min(1.f, FMath::Abs(Speed) + 0.1f));
		YawRate = FMath::FInterpTo(YawRate, Helm.Y * 16.f * FMath::Min(1.f, FMath::Abs(Speed) / 1.5f), Dt, 2.f);
		L += R.Vector() * Speed * 100.f * Dt;
		const float Rise = OWSoil3::Drift(Ly, Vol, Mass, SideA, bDig ? Sr : S);
		L.Z += Rise * 100.f * Dt * SoilFrac;
		Vz = 0.f;
	}
	else
	{
		// In the open: gravity, ground under the hull, wheels.
		const float Fl = World->FloorAt(T.TransformPosition(Ce));
		const float Rest = Fl + 45.f + Thick;
		const bool bOn = L.Z <= Rest + 3.f;
		const int32 Wh = Count(EHomeMount::Wheels);
		const float Top = bOn ? (Wh >= 2 ? 7.f : 1.2f) : 0.f;
		const float Want = Helm.X * Top;
		Speed = FMath::FInterpConstantTo(Speed, bOn ? (bNose && Helm.X > 0.f ? (bDig ? 1.6f : 0.f) : Want) : Speed, Dt, 3.f);
		YawRate = FMath::FInterpTo(YawRate, bOn ? Helm.Y * 26.f * FMath::Min(1.f, FMath::Abs(Speed) / 1.5f) * (Speed < 0.f ? -1.f : 1.f) : 0.f, Dt, 3.f);
		R.Pitch = FMath::FInterpTo(R.Pitch, 0.f, Dt, 1.6f);
		const FVector Go = FRotator(0, R.Yaw, 0).Vector() * Speed * 100.f * Dt;
		const FCollisionShape Sh = FCollisionShape::MakeBox(FVector(Ex.X, Ex.Y, Ex.Z - 25.f));
		const FVector C0 = T.TransformPosition(Ce) + FVector(0, 0, 25);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HomeMove), false, this);
		const FCollisionObjectQueryParams Ob(ECC_WorldDynamic);
		// Already touching something (it came up underneath it): let it drive out rather than trap it.
		const bool bHit = !Go.IsNearlyZero() && !GetWorld()->OverlapAnyTestByObjectType(C0, R.Quaternion(), Ob, Sh, Q) && GetWorld()->OverlapAnyTestByObjectType(C0 + Go, R.Quaternion(), Ob, Sh, Q);
		if (bHit) { if (FMath::Abs(Speed) > 1.f) Say(TEXT("Bump.")); Speed = 0.f; } else L += Go;
		Vz = bOn && Vz <= 0.f ? 0.f : Vz - 981.f * Dt;
		L.Z += Vz * Dt;
		if (Fl > -1e5f && L.Z < Rest) L.Z = FMath::FInterpTo(L.Z, Rest, Dt, 6.f);
	}
	R.Yaw += YawRate * Dt;
	R.Roll = FMath::FInterpTo(R.Roll, FMath::Clamp(YawRate * -0.12f, -3.f, 3.f), Dt, 2.f);
	L.X = FMath::Clamp(L.X, -AOWHomeWorld::Half + 1500.f, AOWHomeWorld::Half - 1500.f);
	L.Y = FMath::Clamp(L.Y, -AOWHomeWorld::Half + 1500.f, AOWHomeWorld::Half - 1500.f);
	L.Z = FMath::Max(L.Z, AOWHomeWorld::Deep);
	T = FTransform(R, L);
	bool bRock = false;
	// Boulders: the drills grind what is ahead, anything else shoves the hull aside.
	for (int32 i = 0; i < World->Rocks.Num(); ++i)
	{
		FHomeRock& K = World->Rocks[i];
		if (K.bGone || FVector::DistSquared(K.P, L) > FMath::Square(K.R + Ex.Size() + 300.f)) continue;
		const FVector Q = T.InverseTransformPosition(K.P), Near = Hull.GetClosestPointTo(Q), D = Near - Q;
		const float Dist = D.Size(), Nose = Q.X - Hull.Max.X;
		if (Dist > K.R + (Nose > 0.f ? 200.f : 0.f)) continue;
		if (Nose > 0.f && bDig && Helm.X > 0.f)
		{
			K.Energy -= Pw * Mc.Eta * Dt * FMath::Abs(Power);
			Speed = FMath::Min(Speed, 0.5f); bRock = true;
			if (FMath::FRand() < Dt * 7.f) { Jolt = 1.f; Synth.Knock = 0.5f; }
			if (K.Energy <= 0) { World->HideRock(i); Cargo.FindOrAdd(TEXT("Stone"))++; Say(TEXT("The boulder cracks apart")); Jolt = 2.f; Synth.Knock = 1.f; continue; }
		}
		if (Dist < K.R && Dist > 1.f) { L += T.TransformVectorNoScale(D / Dist) * (K.R - Dist) * FMath::Min(1.f, Dt * 8.f); if (Nose > 0.f) Speed = FMath::Min(Speed, 0.2f); }
	}
	for (int32 i = 0; i < World->Ores.Num(); ++i)
	{
		const FHomeOre& O = World->Ores[i];
		if (O.bGone || FVector::DistSquared(O.P, L) > FMath::Square(Ex.Size() + 400.f)) continue;
		if (FMath::Sqrt(Hull.ComputeSquaredDistanceToPoint(T.InverseTransformPosition(O.P))) < 90.f) { World->HideOre(i); Cargo.FindOrAdd(AOWHomeWorld::OreName(O.Kind))++; Say(FString::Printf(TEXT("The drill bin rattles: +1 %s"), AOWHomeWorld::OreName(O.Kind))); }
	}
	SetActorLocationAndRotation(L, R);
	bMoving = bDriven;
	// Strain and heat: hard ground and boulders heat the cutter; back off before it trips.
	const bool bCut = InSoil() || bNose;
	const float Hard = bCut && bDig ? FMath::Abs(Power) * (bRock ? 1.6f : 0.35f + 0.35f * float(World->LayerAt(L.Z).Energy / 1e6)) : 0.f;
	Strain = FMath::FInterpTo(Strain, FMath::Min(1.f, Hard), Dt, 4.f);
	Heat = FMath::Clamp(Heat + (Hard * 0.11f - 0.03f - 0.05f * (1.f - FMath::Min(1.f, FMath::Abs(Power)))) * Dt, 0.f, 1.f);
	if (Heat >= 1.f && !bHot) { bHot = true; Say(TEXT("The cutter has overheated. Let it cool.")); }
	if (bHot && Heat < 0.4f) { bHot = false; Say(TEXT("The cutter is ready again.")); }
	if (Pw > 0.f) SpinA += Dt * (bCut ? 150.f - 70.f * Strain : 190.f) * Power;
	if (Cutter) Cutter->SetRelativeRotation(FRotator(0, 0, SpinA));
	World->DrillSpin = FMath::DegreesToRadians(SpinA);
	{
		const int32 Hb = InSoil() ? World->TickBeasts(Dt, T.TransformPosition(Ce), Ex.X + 160.f, bDig ? 4200.f : 1500.f) : World->TickBeasts(Dt, T.TransformPosition(Ce), 0.f, 0.f);
		if (Hb != INDEX_NONE) { Jolt = 3.f; Synth.Knock = 1.2f; YawRate += FMath::FRandRange(-9.f, 9.f); Say(TEXT("Something hits the hull.")); }
	}
	const int32 Cv = World->CavernAt(L + FVector(0, 0, 120));
	if (Cv != INDEX_NONE && !World->Caverns[Cv].bSeen) { World->Caverns[Cv].bSeen = true; if (Cv) Say(FString::Printf(TEXT("The soil falls away from the windows. You've found: %s"), *World->Caverns[Cv].Name)); }
}

void AOWHome::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!World.IsValid() || !Cells.Num()) return;
	NoteTime -= Dt;
	Dt = FMath::Min(Dt, 0.05f);
	Step(Dt);
	Holo(Dt);
	Feel(Dt);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	World->UpdateView(GetActorTransform(), Hull.GetCenter(), Hull.GetExtent(), (PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation().Z : GetActorLocation().Z) < -250.f);
}

bool AOWHome::Craft()
{
	int32& Cr = Cargo.FindOrAdd(TEXT("Crystal"));
	if (Cr < CostCrystal || Cargo.FindRef(TEXT("Scrap")) < CostScrap) { Say(FString::Printf(TEXT("X-ray glass needs %d crystal and %d scrap. You have %d and %d."), CostCrystal, CostScrap, Cr, Cargo.FindRef(TEXT("Scrap")))); return false; }
	Cargo[TEXT("Crystal")] -= CostCrystal; Cargo[TEXT("Scrap")] -= CostScrap;
	Panes++;
	Say(TEXT("You grind the crystal and fuse it: a pane of X-ray glass. Fit it to a window."));
	return true;
}

bool AOWHome::FitGlass(int32 D)
{
	D &= 3;
	if (Panes <= 0 || HasXRay(D)) return false;
	Panes--;
	XRay.Add(D);
	Rebuild();
	Say(D == 0 ? TEXT("The earth ahead turns to lines and points. The cutter will engage now.") : TEXT("One more side of the dark opens up."));
	return true;
}

void AOWHome::CutAway(bool bIn, const FVector& F)
{
	for (auto& R : RoofParts) if (R.IsValid() && R->IsVisible() == bIn) R->SetVisibility(!bIn);
	for (int32 d = 0; d < 4; ++d)
	{
		const FVector N = GetActorTransform().TransformVectorNoScale(FVector(DirV[d].X, DirV[d].Y, 0));
		// A wall comes down when its outside faces the camera; a little slack, so it does not flicker while turning.
		const bool bWas = WallParts[d].Num() && WallParts[d][0].IsValid() && !WallParts[d][0]->IsVisible();
		const bool bHide = bIn && FVector::DotProduct(N, FVector(F.X, F.Y, 0).GetSafeNormal()) < (bWas ? 0.2f : 0.08f);
		for (auto& W : WallParts[d]) if (W.IsValid() && W->IsVisible() == bHide) W->SetVisibility(!bHide);
	}
}

void AOWHome::Feel(float Dt)
{
	Jolt = FMath::Max(0.f, Jolt - Dt * 4.f);
	// Earth torn off the face: flung round by the arms, back past the hull and the side windows.
	const FVector Ce = Hull.GetCenter(), Ex = Hull.GetExtent();
	float Spawn = Strain > 0.03f ? (40.f + 260.f * Strain) * Dt + FMath::FRand() : 0.f;
	for (int32 i = 0; i < Chips.Num(); ++i)
	{
		FChip& C = Chips[i];
		if (C.Life > 0.f)
		{
			C.Life -= Dt;
			C.V.Z -= 160.f * Dt;
			// Over the hull's front edge it is squeezed out into the gap along the sides.
			if (C.P.X < Hull.Max.X + 30.f)
			{
				const FVector2D O(C.P.Y - Ce.Y, C.P.Z - Ce.Z);
				if (FMath::Abs(O.X) < Ex.Y + 12.f && FMath::Abs(O.Y) < Ex.Z + 12.f)
				{
					if (FMath::Abs(O.X) / Ex.Y > FMath::Abs(O.Y) / Ex.Z) C.P.Y = Ce.Y + FMath::Sign(O.X) * (Ex.Y + 16.f + 30.f * C.Size);
					else C.P.Z = Ce.Z + FMath::Sign(O.Y) * (Ex.Z + 16.f + 30.f * C.Size);
				}
				C.V = FVector(-FMath::Max(120.f, Speed * 100.f) - 60.f, C.V.Y * 0.9f, C.V.Z * 0.9f);
			}
			C.P += C.V * Dt;
		}
		else if (Spawn >= 1.f)
		{
			Spawn -= 1.f;
			const float A = FMath::FRand() * 2 * PI, R = 250.f * FMath::Sqrt(FMath::FRand());
			const FVector Ra(0, FMath::Cos(A), FMath::Sin(A)), Ta(0, -Ra.Z, Ra.Y);
			C.P = FVector(Hull.Max.X + FMath::FRandRange(190.f, 270.f), Ce.Y, Ce.Z) + Ra * R;
			C.V = Ta * FMath::FRandRange(60.f, 230.f) + Ra * FMath::FRandRange(0.f, 90.f) + FVector(-FMath::FRandRange(60.f, 320.f), 0, 0);
			C.Life = FMath::FRandRange(0.8f, 3.2f);
			C.Size = FMath::Lerp(0.04f, 0.3f, FMath::Pow(FMath::FRand(), 3.f));
		}
		ChipPool->UpdateInstanceTransform(i, FTransform(FRotator(C.Life * 220.f + i * 30.f, i * 47.f, C.Life * 160.f), C.P, FVector(C.Life > 0.f ? C.Size * FMath::Min(1.f, C.Life * 3.f) : 0.0001f)), false, i == Chips.Num() - 1, true);
	}
	// Sound: keep a tenth of a second queued.
	Synth.Motor = FMath::Abs(Power) * (CanDig() && !bHot ? 1.f : 0.25f);
	Synth.Load = Strain;
	Synth.Grit = InSoil() && World.IsValid() ? FMath::Clamp(float(World->LayerAt(GetActorLocation().Z).Energy / 2.5e6), 0.2f, 1.f) : 0.2f;
	if (Wave)
	{
		const int32 Want = FOWDrillSynth::Rate / 8 - Wave->GetAvailableAudioByteCount() / 2;
		if (Want > 0) { TArray<int16> Buf; Synth.Fill(Buf, FMath::Min(Want, FOWDrillSynth::Rate / 4)); Wave->QueueAudio(reinterpret_cast<const uint8*>(Buf.GetData()), Buf.Num() * 2); }
	}
}

FString AOWHome::Status() const
{
	if (!World.IsValid()) return FString();
	const float Z = GetActorLocation().Z;
	FString S = InSoil() ? FString::Printf(TEXT("in the soil, %d m down (%s)"), FMath::RoundToInt(-Z / 100.f), *World->LayerAt(Z).Name) : Z > -100.f ? FString(TEXT("on the surface")) : FString::Printf(TEXT("in a hollow, %d m down"), FMath::RoundToInt(-Z / 100.f));
	S += FString::Printf(TEXT("    %.1f m/s    heading %d    tilt %d    %d t"), Speed, (FMath::RoundToInt(GetActorRotation().Yaw) + 360) % 360, FMath::RoundToInt(GetActorRotation().Pitch), FMath::RoundToInt(Mass / 1000.f));
	S += FString::Printf(TEXT("    cutter %d%% heat%s"), FMath::RoundToInt(Heat * 100.f), bHot ? TEXT(" (TRIPPED)") : TEXT(""));
	if (Panes) S += FString::Printf(TEXT("    X-ray panes %d"), Panes);
	for (const auto& C : Cargo) if (C.Value) S += FString::Printf(TEXT("    %s %d"), *C.Key, C.Value);
	return S;
}

// ---- the person ---------------------------------------------------------------------------------------------------

AOWHomePlayer::AOWHomePlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;   // after the home has moved this frame
	GetCapsuleComponent()->InitCapsuleSize(28.f, 88.f);
	GetCharacterMovement()->MaxWalkSpeed = 380.f;
	GetCharacterMovement()->MaxStepHeight = 45.f;
	GetCharacterMovement()->JumpZVelocity = 420.f;
	Cam = CreateDefaultSubobject<UCameraComponent>(TEXT("Cam"));
	Cam->SetupAttachment(RootComponent);
	Cam->SetUsingAbsoluteLocation(true);
	Cam->SetUsingAbsoluteRotation(true);
	Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Cam->bAutoCalculateOrthoPlanes = false;
	Cam->SetOrthoNearClipPlane(10.f);
	Cam->SetOrthoFarClipPlane(20000.f);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0, 720.f, 0);
	bUseControllerRotationYaw = false;
	if (USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
	{
		GetMesh()->SetSkeletalMesh(SK);
		GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -88.f), FRotator(0, -90.f, 0));
		GetMesh()->SetRenderCustomDepth(true);
		if (UClass* ABP = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"))) GetMesh()->SetAnimInstanceClass(ABP);
		for (int32 i = 0; i < 2; ++i) if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, i ? TEXT("/Game/Pixel3D/Mat/MI_Px_Char1.MI_Px_Char1") : TEXT("/Game/Pixel3D/Mat/MI_Px_Char0.MI_Px_Char0"))) GetMesh()->SetMaterial(i, M);
	}
}

void AOWHomePlayer::BeginPlay()
{
	Super::BeginPlay();
	for (const TCHAR* C : { TEXT("r.ScreenPercentage 100"), TEXT("r.AntiAliasingMethod 0"), TEXT("r.MotionBlurQuality 0"), TEXT("r.Ortho.AllowNearPlaneCorrection 0") }) UKismetSystemLibrary::ExecuteConsoleCommand(this, C, nullptr);
}

static const FRotator TopView(-42.f, 45.f, 0.f);

void AOWHomePlayer::GoInside(FVector L)
{
	bInside = true; bHelm = false; Local = L; Vz = 0.f;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
}

bool AOWHomePlayer::Free(const FVector& P) const
{
	const FBox Me(P - FVector(PBody, PBody, 0), P + FVector(PBody, PBody, PTall));
	for (const FHomeBox& B : Home->Boxes()) if (B.B.Intersect(Me) && B.B.Min.Z < Me.Max.Z - 0.1f && B.B.Max.Z > Me.Min.Z + 0.1f) return false;
	return true;
}

void AOWHomePlayer::WalkInside(FVector Mv, bool bJump, float Dt)
{
	for (int32 a = 0; a < 2; ++a)
	{
		FVector N = Local; N[a] += Mv[a] * 300.f * Dt;
		if (Free(N)) Local = N;
	}
	if (bJump && bGround) Vz = 360.f;
	Vz -= 981.f * Dt;
	FVector N = Local; N.Z += Vz * Dt;
	if (Free(N)) { Local = N; bGround = false; }
	else
	{
		bGround = Vz <= 0.f;
		if (bGround) { for (int32 i = 0; i < 40 && Free(Local - FVector(0, 0, 0.5f)); ++i) Local.Z -= 0.5f; }
		Vz = 0.f;
	}
	if (Local.Z < -60.f || Local.Z > AOWHome::Height + 50.f) { Local.Z = 1.f; Vz = 0.f; }   // never outside the hull
}

const FHomeBox* AOWHomePlayer::Aim(float Max) const
{
	float T; const FRotator R(LookPitch, LookYaw, 0);
	const int32 i = Home->Trace(Local + FVector(0, 0, Eye), R.Vector(), Max, T);
	return i == INDEX_NONE ? nullptr : &Home->Boxes()[i];
}

// Top-down: no crosshair. Whatever stands within reach, the thing the body faces first.
const FHomeBox* AOWHomePlayer::Near() const
{
	const FHomeBox* Best = nullptr; float BD = 1e9f;
	for (const FHomeBox& B : Home->Boxes())
	{
		const bool bWall = B.Dir >= 0 && Home->WallAt(B.Cell, B.Dir) != EHomeWall::Wall;
		const bool bThing = B.Item == EHomeItem::Helm || B.Item == EHomeItem::Sonar || B.Item == EHomeItem::Bench || B.Item == EHomeItem::Bed || B.Item == EHomeItem::Planter;
		if (!bThing && !bWall) continue;
		const FVector C = B.B.GetClosestPointTo(Local + FVector(0, 0, 60));
		const FVector D = FVector(C.X - Local.X, C.Y - Local.Y, 0);
		float Q = D.Size();
		if (Q > 95.f) continue;
		Q *= 1.6f - FVector::DotProduct(D.GetSafeNormal(), FRotator(0, BodyYaw, 0).Vector());
		if (Q < BD) { BD = Q; Best = &B; }
	}
	return Best;
}

void AOWHomePlayer::Use()
{
	if (!Home.IsValid() || !World.IsValid()) return;
	if (!bInside)
	{
		const FTransform T = Home->GetActorTransform();
		for (const FHomeBox& B : Home->Boxes())
			if (B.Dir >= 0 && Home->WallAt(B.Cell, B.Dir) == EHomeWall::Hatch && FVector::Dist2D(T.TransformPosition(Home->EdgePoint(B.Cell, B.Dir, 40.f, 80.f)), GetActorLocation()) < 230.f)
			{
				GoInside(Home->EdgePoint(B.Cell, B.Dir, -70.f, 2.f));
				return;
			}
		for (FHomePick& K : World->Picks)
			if (!K.bGone && FVector::Dist(K.P, GetActorLocation()) < 230.f)
			{
				K.bGone = true; K.Mesh->SetVisibility(false, true);
				Home->Cargo.FindOrAdd(K.What)++;
				Home->Say(FString::Printf(TEXT("+1 %s"), *K.What));
				return;
			}
		return;
	}
	if (bHelm) { bHelm = false; Home->Helm = FVector::ZeroVector; return; }
	const FHomeBox* B = Near();
	if (!B) return;
	if (B->Item == EHomeItem::Helm) { bHelm = true; LookPitch = 0.f; }
	else if (B->Item == EHomeItem::Sonar) Home->Ping();
	else if (B->Item == EHomeItem::Bench) Home->Craft();
	else if (B->Dir >= 0 && Home->WallAt(B->Cell, B->Dir) == EHomeWall::Window)
	{
		if (Home->HasXRay(B->Dir)) Home->Say(TEXT("X-ray glass, already fitted on this side."));
		else if (!Home->FitGlass(B->Dir)) Home->Say(TEXT("Ordinary glass. Make X-ray glass at the bench to see through earth."));
	}
	else if (B->Dir >= 0 && Home->WallAt(B->Cell, B->Dir) == EHomeWall::Hatch)
	{
		FVector Out;
		if (!Home->HatchClear(B->Cell, B->Dir, Out)) { Home->Say(TEXT("Solid earth behind the hatch. Find a hollow, or the surface.")); return; }
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		GetMesh()->SetRelativeRotation(FRotator(0, -90.f, 0));
		Playing = nullptr;
		bInside = false;
		SetActorLocation(Out, false, nullptr, ETeleportType::TeleportPhysics);
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	else if (B->Item == EHomeItem::Bed) Home->Say(TEXT("You lie there for a minute and listen to the earth creak."));
	else if (B->Item == EHomeItem::Planter) Home->Say(TEXT("Something green. It's growing."));
}

void AOWHomePlayer::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bInit)
	{
		for (TActorIterator<AOWHomeWorld> It(GetWorld()); It; ++It) { World = *It; break; }
		for (TActorIterator<AOWHome> It(GetWorld()); It; ++It) { Home = *It; break; }
		if (!Home.IsValid() || !World.IsValid() || !World->Caverns.Num()) return;
		bInit = true;
		Home->Place(FVector(0, 0, World->Caverns[0].Floor + 70.f), 0.f);
		GoInside(FVector(40.f, 130.f, 2.f));
		AddTickPrerequisiteActor(Home.Get());
		return;
	}
	if (!Home.IsValid()) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	Dt = FMath::Min(Dt, 0.05f);
	const FTransform T = Home->GetActorTransform();
	FVector Mv = FVector::ZeroVector; bool bJump = false;
	Prompt.Reset();
	if (PC)
	{
		auto Dn = [&](const FKey& K) { return PC->IsInputKeyDown(K) ? 1.f : 0.f; };
		const float F = Dn(EKeys::W) - Dn(EKeys::S), S = Dn(EKeys::D) - Dn(EKeys::A);
		if (bHelm) { if (!Home->bDebugHelm) Home->Helm = FVector(F, S, Dn(EKeys::SpaceBar) - FMath::Max(Dn(EKeys::LeftControl), Dn(EKeys::C))); }
		else
		{
			Mv = FRotator(0, TopView.Yaw, 0).RotateVector(FVector(F, S, 0)).GetClampedToMaxSize(1.f);   // the screen's up is away from you
			bJump = PC->WasInputKeyJustPressed(EKeys::SpaceBar);
			if (!Home->bDebugHelm) Home->Helm = FVector::ZeroVector;
		}
		if (PC->WasInputKeyJustPressed(EKeys::E)) Use();
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) ViewW = FMath::Max(1200.f, ViewW - 300.f);
		if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) ViewW = FMath::Min(6000.f, ViewW + 300.f);
	}
	if (!DebugWalk.IsZero()) Mv = DebugWalk;
	if (!IdleAnim) IdleAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!WalkAnim) WalkAnim = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd"));
	const float Time = GetWorld()->GetTimeSeconds();
	if (bInside)
	{
		const FVector Lm = FRotator(0, -T.Rotator().Yaw, 0).RotateVector(Mv);
		if (!bHelm) WalkInside(Lm, false, Dt);
		if (bHelm) BodyYaw = 0.f; else if (!Lm.IsNearlyZero()) BodyYaw += FMath::FindDeltaAngleDegrees(BodyYaw, Lm.Rotation().Yaw) * (1.f - FMath::Exp(-14.f * Dt));
		UAnimSequence* A = !bHelm && !Lm.IsNearlyZero() ? WalkAnim : IdleAnim;
		if (A && Playing != A) { Playing = A; GetMesh()->PlayAnimation(A, true); }
		SetActorLocationAndRotation(T.TransformPosition(Local + FVector(0, 0, 88.f)), T.GetRotation() * FRotator(0, BodyYaw, 0).Quaternion(), false, nullptr, ETeleportType::TeleportPhysics);
		if (bHelm) Prompt = TEXT("W/S power   A/D turn   Space nose up   Ctrl or C nose down   E let go");
		else if (const FHomeBox* B = Near())
		{
			if (B->Item == EHomeItem::Helm) Prompt = TEXT("E: take the helm");
			else if (B->Item == EHomeItem::Sonar) Prompt = TEXT("E: send a ping");
			else if (B->Item == EHomeItem::Bench) Prompt = FString::Printf(TEXT("E: make X-ray glass (%d/%d crystal, %d/%d scrap)"), Home->Cargo.FindRef(TEXT("Crystal")), AOWHome::CostCrystal, Home->Cargo.FindRef(TEXT("Scrap")), AOWHome::CostScrap);
			else if (B->Dir >= 0 && Home->WallAt(B->Cell, B->Dir) == EHomeWall::Hatch) { FVector O; Prompt = Home->HatchClear(B->Cell, B->Dir, O) ? TEXT("E: open the hatch and step out") : TEXT("Solid earth behind the hatch"); }
			else if (B->Dir >= 0 && !Home->HasXRay(B->Dir)) Prompt = Home->Panes ? TEXT("E: fit X-ray glass here") : TEXT("ordinary glass");
			else if (B->Item == EHomeItem::Bed) Prompt = TEXT("E: lie down");
			else if (B->Item == EHomeItem::Planter) Prompt = TEXT("E: look closer");
		}
	}
	else
	{
		if (!Mv.IsZero()) AddMovementInput(Mv);
		if (bJump) Jump();
		for (const FHomeBox& B : Home->Boxes())
			if (B.Dir >= 0 && Home->WallAt(B.Cell, B.Dir) == EHomeWall::Hatch && FVector::Dist2D(T.TransformPosition(Home->EdgePoint(B.Cell, B.Dir, 40.f, 80.f)), GetActorLocation()) < 230.f) Prompt = TEXT("E: go home");
		if (Prompt.IsEmpty()) for (const FHomePick& K : World->Picks) if (!K.bGone && FVector::Dist(K.P, GetActorLocation()) < 230.f) Prompt = TEXT("E: take the ") + K.What.ToLower();
	}
	// At the helm the camera looks at the whole vehicle and a little ahead of it, otherwise at the person.
	const FVector Want = bHelm ? Home->HullCenter() + T.GetRotation().GetForwardVector() * 320.f : GetActorLocation();
	Focus = (Focus.IsZero() || FVector::Dist(Focus, Want) > 3000.f) ? Want : FMath::VInterpTo(Focus, Want, Dt, 6.f);
	const float Sh = bInside ? 1.6f * Home->Strain + 12.f * Home->Jolt : 0.f;
	const FVector Shake(FMath::Sin(Time * 61.f) * Sh, FMath::Sin(Time * 47.f) * Sh, FMath::Sin(Time * 83.f) * Sh);
	Cam->SetWorldLocationAndRotation(Focus + Shake - TopView.Vector() * 4000.f, TopView);
	Cam->SetOrthoWidth(FMath::FInterpTo(Cam->OrthoWidth, bHelm ? ViewW + 600.f : ViewW, Dt, 3.f));
	Home->CutAway(bInside, TopView.Vector());
}

void AOWHomeHUD::DrawHUD()
{
	Super::DrawHUD();
	const AOWHomePlayer* P = Cast<AOWHomePlayer>(GetOwningPawn());
	if (!P || !P->Home.IsValid() || !Canvas) return;
	UFont* F = GEngine->GetMediumFont();
	const float W = Canvas->SizeX, H = Canvas->SizeY, Z = FMath::Clamp(H / 800.f, 1.f, 1.6f);
	auto Text = [&](const FString& S, FLinearColor C, float Y) { if (S.IsEmpty()) return; float TW = 0, TH = 0; GetTextSize(S, TW, TH, F, Z); DrawRect(FLinearColor(0, 0, 0, 0.5f), (W - TW) * 0.5f - 8, Y - 2, TW + 16, TH + 4); DrawText(S, C, (W - TW) * 0.5f, Y, F, Z); };
	DrawRect(FLinearColor(1, 1, 1, 0.7f), W * 0.5f - 2, H * 0.5f - 2, 4, 4);
	Text(P->Prompt, FLinearColor(0.95f, 0.92f, 0.85f), H * 0.62f);
	if (P->Home->NoteTime > 0.f) Text(P->Home->Note, FLinearColor(1.f, 0.75f, 0.4f), H * 0.12f);
	if (P->bInside) Text(P->Home->Status(), FLinearColor(0.6f, 0.95f, 0.75f), H - 34 * Z);
	if (P->bAllowBuild && P->bInside && !P->bHelm && !P->bBuild) Text(TEXT("B: build"), FLinearColor(0.6f, 0.6f, 0.58f), H - 62 * Z);
}

AOWHomeGameMode::AOWHomeGameMode() { DefaultPawnClass = AOWHomePlayer::StaticClass(); HUDClass = AOWHomeHUD::StaticClass(); }

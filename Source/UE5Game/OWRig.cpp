#include "OWRig.h"
#include "OWRigWorld.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	constexpr int32 GX = 8, GY = 5;   // the build grid reaches this far from the cabin
	constexpr float G = 980.f;
	using L = FLinearColor;
	// Name, help, mass, HP, power, displacement, colour.
	const FRigPartDef Parts[] = {
		{ TEXT("Cabin"),       TEXT("The driver. Everything must connect to it."),        350, 120,   20, 700, L(0.85f, 0.6f, 0.25f) },
		{ TEXT("Frame"),       TEXT("Light structure, floats a little."),                 150,  60,    0, 500, L(0.6f, 0.62f, 0.65f) },
		{ TEXT("Armor"),       TEXT("Heavy, takes a beating."),                           600, 260,    0, 300, L(0.42f, 0.45f, 0.5f) },
		{ TEXT("Engine"),      TEXT("Makes 100 power."),                                  450,  80,  100, 400, L(0.75f, 0.3f, 0.22f) },
		{ TEXT("Cargo"),       TEXT("Holds 20 more units."),                              200,  60,    0, 600, L(0.8f, 0.62f, 0.4f) },
		{ TEXT("Float tank"),  TEXT("Sealed air: strong lift in water."),                 120,  40,    0, 1500, L(0.85f, 0.85f, 0.8f) },
		{ TEXT("Ballast"),     TEXT("W/S in water: pump out / flood to rise and dive."),  200,  60,   -5, 900, L(0.3f, 0.5f, 0.65f) },
		{ TEXT("Wheel"),       TEXT("Drives on ground. Only grips what it touches."),     180,  70,  -12, 250, L(0.5f, 0.5f, 0.5f) },
		{ TEXT("Drill"),       TEXT("Loosens soil and pulls the rig through it. R turns it."), 300, 140, -35, 200, L(0.8f, 0.82f, 0.85f) },
		{ TEXT("Propeller"),   TEXT("Thrust under water. R turns it."),                   150,  50,  -25, 200, L(0.85f, 0.7f, 0.3f) },
		{ TEXT("Paddle"),      TEXT("Wheel of blades: rows at the waterline, claws in mud."), 220, 70, -18, 400, L(0.7f, 0.5f, 0.3f) },
		{ TEXT("Thruster"),    TEXT("Rocket: works anywhere, very hungry. R turns it."),  200,  50,  -60, 200, L(0.75f, 0.45f, 0.2f) },
		{ TEXT("Cannon"),      TEXT("Heavy shells. Hold the left button."),               260,  60,   -8, 150, L(0.4f, 0.45f, 0.4f) },
		{ TEXT("Machine gun"), TEXT("Fast and light."),                                   120,  40,   -5, 100, L(0.5f, 0.5f, 0.45f) },
		{ TEXT("Sonar"),       TEXT("Space: shows what hides in the dark."),              100,  40,   -5, 300, L(0.3f, 0.9f, 0.6f) },
		{ TEXT("Lamp"),        TEXT("See further underground."),                           60,  30,   -3, 100, L(1.f, 0.9f, 0.55f) },
	};
	static_assert(UE_ARRAY_COUNT(Parts) == int32(ERigPart::Num));

	struct FPre { ERigPart T; int32 X, Y, R; };
	using E = ERigPart;
	const TArray<FPre> Presets[] = {
		// 0: land rover with a gun
		{ {E::Cabin,0,0,0},{E::Frame,-1,0,0},{E::Frame,1,0,0},{E::Engine,-2,0,0},{E::Cargo,-1,1,0},{E::Armor,2,0,0},{E::Wheel,-2,-1,0},{E::Wheel,0,-1,0},{E::Wheel,2,-1,0},{E::MachineGun,0,1,0},{E::Lamp,1,1,0} },
		// 1: mole
		{ {E::Cabin,0,0,0},{E::Frame,1,0,0},{E::Engine,-1,0,0},{E::Engine,-1,1,0},{E::Cargo,0,1,0},{E::Frame,1,1,0},{E::Frame,-2,0,0},{E::Frame,-2,1,0},{E::Drill,2,0,0},{E::Drill,2,1,0},{E::Sonar,-3,1,0},{E::Lamp,-3,0,0},{E::Wheel,-2,-1,0},{E::Wheel,0,-1,0},{E::Wheel,1,-1,0} },
		// 2: submarine boat
		{ {E::Cabin,0,0,0},{E::Frame,1,0,0},{E::Frame,-1,0,0},{E::Engine,-2,0,0},{E::Ballast,-1,-1,0},{E::Ballast,1,-1,0},{E::Frame,0,-1,0},{E::Armor,0,-2,0},{E::Propeller,-3,0,0},{E::Cannon,0,1,0},{E::Lamp,2,0,0},{E::Frame,-2,-1,0},{E::Frame,2,-1,0} },
		// 3: goes everywhere
		{ {E::Cabin,0,0,0},{E::Frame,1,0,0},{E::Engine,-1,0,0},{E::Engine,-2,0,0},{E::Engine,-1,1,0},{E::Ballast,0,1,0},{E::Float,-2,1,0},{E::Float,1,1,0},{E::Drill,2,0,0},{E::Drill,2,1,0},{E::Propeller,-3,0,0},{E::Propeller,-3,1,0},{E::Wheel,-2,-1,0},{E::Wheel,0,-1,0},{E::Wheel,1,-1,0},{E::Cannon,0,2,0},{E::Sonar,-1,2,0},{E::Lamp,1,2,0} },
	};

	UMaterialInterface* UVMat() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Pixel3D/Mat/M_PixelUV_v7.M_PixelUV_v7")); }
	float Cross(const FVector2D& A, const FVector2D& B) { return A.X * B.Y - A.Y * B.X; }
	bool Turns(ERigPart T) { return T == E::Drill || T == E::Propeller || T == E::Thruster; }
}

const FRigPartDef& AOWRig::Def(ERigPart T) { return Parts[FMath::Clamp(int32(T), 0, int32(ERigPart::Num) - 1)]; }

AOWRig::AOWRig()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Camera->bAutoCalculateOrthoPlanes = false;
	Camera->SetOrthoNearClipPlane(10.f);
	Camera->SetOrthoFarClipPlane(20000.f);
}

int32 AOWRig::NumOf(ERigPart T) const { int32 n = 0; for (const FRigCell& C : Cells) n += C.Type == T; return n; }
int32 AOWRig::Find(int32 X, int32 Y) const { return Cells.IndexOfByPredicate([&](const FRigCell& C) { return C.G == FIntPoint(X, Y); }); }

UStaticMeshComponent* AOWRig::Mesh(USceneComponent* Parent, int32 Shape, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot)
{
	const TCHAR* S[] = { TEXT("Cube"), TEXT("Cylinder"), TEXT("Cone"), TEXT("Sphere") };
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), S[Shape], S[Shape])));
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(UVMat(), this))
	{
		if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Pixel3D/Tex/T_Tile_%s.T_Tile_%s"), Tile, Tile)))
		{
			M->SetTextureParameterValue(TEXT("Tex"), T);
			M->SetScalarParameterValue(TEXT("TexSize"), T->GetSizeX());
		}
		M->SetScalarParameterValue(TEXT("Tiling"), 1.f);
		M->SetScalarParameterValue(TEXT("NoVis"), 1.f);
		M->SetVectorParameterValue(TEXT("Tint"), Tint);
		C->SetMaterial(0, M);
	}
	C->SetupAttachment(Parent);
	C->SetRelativeLocationAndRotation(Loc, Rot);
	C->SetRelativeScale3D(Scale);
	C->RegisterComponent();
	Keep.Add(C);
	return C;
}

void AOWRig::AddMesh(FRigCell& C)
{
	auto Node = [&](USceneComponent* To)
	{
		USceneComponent* N = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
		N->SetMobility(EComponentMobility::Movable);
		N->SetupAttachment(To);
		N->RegisterComponent();
		Keep.Add(N);
		return N;
	};
	C.Root = Node(RootComponent);
	C.Mover = Node(C.Root);   // the part that spins or aims; +X is the way the part faces
	const FLinearColor T = Def(C.Type).Tint, Dark(0.28f, 0.29f, 0.31f), Glass(0.5f, 0.75f, 0.85f);
	auto Add = [&](USceneComponent* To, int32 Sh, const TCHAR* Tile, FLinearColor Col, FVector Lc, FVector Sc, FRotator Ro = FRotator::ZeroRotator) { C.Meshes.Add(Mesh(To, Sh, Tile, Col, Lc, Sc, Ro)); };
	const FRotator Flat(0, 0, 90.f);   // a cylinder with its axis toward the camera
	USceneComponent* R = C.Root; USceneComponent* M = C.Mover;
	switch (C.Type)
	{
	case E::Cabin: Add(R, 0, TEXT("metal"), T, FVector(0), FVector(1.f)); Add(R, 0, TEXT("plastic"), Glass, FVector(12, 50, 14), FVector(0.62f, 0.06f, 0.46f)); Add(R, 3, TEXT("leather"), FLinearColor(0.85f, 0.6f, 0.45f), FVector(5, 53, 8), FVector(0.22f, 0.06f, 0.24f)); break;
	case E::Frame: Add(R, 0, TEXT("steel"), T, FVector(0, -10, 0), FVector(0.96f, 0.7f, 0.96f)); Add(R, 0, TEXT("metal"), Dark, FVector(0, 27, 0), FVector(1.2f, 0.06f, 0.1f), FRotator(45, 0, 0)); Add(R, 0, TEXT("metal"), Dark, FVector(0, 28, 0), FVector(1.2f, 0.06f, 0.1f), FRotator(-45, 0, 0)); break;
	case E::Armor: Add(R, 0, TEXT("metal"), T, FVector(0), FVector(1.f, 1.1f, 1.f)); for (const float x : { -36.f, 36.f }) for (const float z : { -36.f, 36.f }) Add(R, 3, TEXT("steel"), Dark, FVector(x, 55, z), FVector(0.12f)); break;
	case E::Engine: Add(R, 0, TEXT("metal"), T, FVector(0), FVector(1.f, 0.95f, 0.86f)); for (int32 k = 0; k < 4; ++k) Add(R, 0, TEXT("steel"), Dark, FVector(-30 + k * 20, 49, 0), FVector(0.08f, 0.06f, 0.6f)); Add(M, 1, TEXT("steel"), FLinearColor(0.6f, 0.6f, 0.6f), FVector(0, 52, 0), FVector(0.3f, 0.3f, 0.06f), Flat); break;
	case E::Cargo: Add(R, 0, TEXT("wood"), T, FVector(0), FVector(0.98f)); Add(R, 0, TEXT("metal"), Dark, FVector(0, 50, 0), FVector(1.f, 0.04f, 0.1f)); break;
	case E::Float: Add(R, 1, TEXT("plastic"), T, FVector(0), FVector(1.f, 1.f, 0.96f), FRotator(90, 0, 0)); break;
	case E::Ballast: Add(R, 0, TEXT("metal"), T, FVector(0), FVector(1.f, 0.9f, 1.f)); Add(M, 0, TEXT("plastic"), FLinearColor(0.2f, 0.6f, 0.9f), FVector(0, 48, -40), FVector(0.7f, 0.06f, 0.1f)); break;
	case E::Wheel: Add(R, 0, TEXT("metal"), Dark, FVector(0, -20, 28), FVector(0.3f, 0.3f, 0.5f)); Add(M, 1, TEXT("rubber"), FLinearColor(0.8f, 0.8f, 0.8f), FVector(0), FVector(1.f, 1.f, 0.6f), Flat); Add(M, 0, TEXT("steel"), FLinearColor(0.75f, 0.75f, 0.75f), FVector(0, 32, 0), FVector(0.6f, 0.05f, 0.14f)); Add(M, 0, TEXT("steel"), FLinearColor(0.75f, 0.75f, 0.75f), FVector(0, 32, 0), FVector(0.14f, 0.05f, 0.6f)); break;
	case E::Drill: Add(M, 0, TEXT("metal"), Dark, FVector(-38, 0, 0), FVector(0.25f, 0.9f, 0.96f)); Add(M, 2, TEXT("steel"), T, FVector(22, 0, 0), FVector(0.96f, 0.96f, 1.15f), FRotator(-90, 0, 0)); for (int32 k = 0; k < 3; ++k) Add(M, 0, TEXT("metal"), Dark, FVector(-15 + k * 28, 44 - k * 13, 0), FVector(0.06f, 0.06f, 0.82f - k * 0.26f), FRotator(20, 0, 0)); break;
	case E::Propeller: Add(M, 0, TEXT("metal"), Dark, FVector(20, 0, 0), FVector(0.6f, 0.4f, 0.3f)); Add(M, 0, TEXT("metal"), T, FVector(-25, 0, 0), FVector(0.1f, 0.2f, 1.f)); Add(M, 3, TEXT("metal"), Dark, FVector(-25, 0, 0), FVector(0.28f)); break;
	case E::Paddle: Add(R, 0, TEXT("metal"), Dark, FVector(0, -30, 10), FVector(0.3f, 0.2f, 0.8f)); for (int32 k = 0; k < 4; ++k) Add(M, 0, TEXT("wood"), T, FVector(0), FVector(1.15f, 0.7f, 0.1f), FRotator(k * 45.f, 0, 0)); break;
	case E::Thruster: Add(M, 2, TEXT("metal"), T, FVector(-15, 0, 0), FVector(0.8f, 0.8f, 0.9f), FRotator(-90, 0, 0)); Add(M, 0, TEXT("metal"), Dark, FVector(30, 0, 0), FVector(0.4f, 0.8f, 0.8f)); Add(M, 2, TEXT("plastic"), FLinearColor(3.f, 1.2f, 0.2f), FVector(-95, 0, 0), FVector(0.5f, 0.5f, 0.9f), FRotator(90, 0, 0)); break;
	case E::Cannon: Add(R, 0, TEXT("metal"), T, FVector(0, 0, -25), FVector(0.9f, 0.9f, 0.5f)); Add(M, 0, TEXT("steel"), Dark, FVector(55, 0, 0), FVector(1.2f, 0.24f, 0.24f)); Add(M, 3, TEXT("metal"), T, FVector(0), FVector(0.6f)); break;
	case E::MachineGun: Add(R, 0, TEXT("metal"), T, FVector(0, 0, -32), FVector(0.6f, 0.6f, 0.36f)); Add(M, 0, TEXT("steel"), Dark, FVector(35, 12, 0), FVector(0.8f, 0.1f, 0.1f)); Add(M, 0, TEXT("metal"), T, FVector(0), FVector(0.4f, 0.4f, 0.3f)); break;
	case E::Sonar: Add(R, 0, TEXT("metal"), Dark, FVector(0, 0, -30), FVector(0.5f, 0.5f, 0.4f)); Add(R, 3, TEXT("plastic"), T, FVector(0, 0, 8), FVector(0.7f)); break;
	default: Add(R, 0, TEXT("metal"), Dark, FVector(0, 0, -32), FVector(0.3f, 0.3f, 0.36f)); Add(R, 3, TEXT("plastic"), T, FVector(0, 0, 8), FVector(0.55f)); break;
	}
	if (Turns(C.Type)) C.Mover->SetRelativeRotation(FRotator(C.Rot * 90.f, 0, 0));
}

void AOWRig::Drop(int32 i)
{
	for (UStaticMeshComponent* M : Cells[i].Meshes) { Keep.Remove(M); M->DestroyComponent(); }
	for (USceneComponent* S : { Cells[i].Mover, Cells[i].Root }) { Keep.Remove(S); S->DestroyComponent(); }
	Cells.RemoveAt(i);
}

void AOWRig::Recalc()
{
	const FVector2D Old = Com;
	float Mass = 0.f; FVector2D C(0, 0);
	Displaced = PowerMade = PowerUse = 0.f;
	for (const FRigCell& K : Cells)
	{
		const FRigPartDef& D = Def(K.Type);
		Mass += D.Mass; C += FVector2D(K.G.X, K.G.Y) * 100.f * D.Mass; Displaced += D.Displace;
		(D.Power > 0.f ? PowerMade : PowerUse) += FMath::Abs(D.Power);
	}
	TotalMass = FMath::Max(Mass, 1.f);
	Com = C / TotalMass;
	P += Rotate(Com - Old);   // the parts stay where they are, the balance point moves
	Inertia = 0.f;
	for (const FRigCell& K : Cells) Inertia += Def(K.Type).Mass * ((FVector2D(K.G.X, K.G.Y) * 100.f - Com).SizeSquared() + 1700.f);
	Inertia = FMath::Max(Inertia, 1.f);
	for (FRigCell& K : Cells) K.Root->SetRelativeLocation(FVector(K.G.X * 100.f - Com.X, 0, K.G.Y * 100.f - Com.Y));
}

bool AOWRig::CanPlace(ERigPart T, int32 X, int32 Y) const
{
	if (T == E::Cabin || FMath::Abs(X) > GX || FMath::Abs(Y) > GY || Find(X, Y) != INDEX_NONE) return false;
	return Find(X + 1, Y) != INDEX_NONE || Find(X - 1, Y) != INDEX_NONE || Find(X, Y + 1) != INDEX_NONE || Find(X, Y - 1) != INDEX_NONE;
}

bool AOWRig::Place(ERigPart T, int32 X, int32 Y, int32 Rot)
{
	if (!CanPlace(T, X, Y)) return false;
	FRigCell C; C.Type = T; C.G = FIntPoint(X, Y); C.Rot = Turns(T) ? Rot & 3 : 0; C.HP = Def(T).HP;
	AddMesh(C);
	Cells.Add(C);
	Recalc();
	return true;
}

void AOWRig::BreakLoose()
{
	// Whatever no longer connects to the cabin falls off.
	TSet<FIntPoint> Seen; TArray<FIntPoint> Open;
	Seen.Add(FIntPoint(0, 0)); Open.Add(FIntPoint(0, 0));
	while (Open.Num())
	{
		const FIntPoint Q = Open.Pop();
		for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
			if (!Seen.Contains(Q + D) && Find(Q.X + D.X, Q.Y + D.Y) != INDEX_NONE) { Seen.Add(Q + D); Open.Add(Q + D); }
	}
	for (int32 i = Cells.Num() - 1; i >= 0; --i) if (!Seen.Contains(Cells[i].G)) Drop(i);
	Recalc();
}

bool AOWRig::Remove(int32 X, int32 Y)
{
	const int32 i = Find(X, Y);
	if (i == INDEX_NONE || Cells[i].Type == E::Cabin) return false;
	Drop(i);
	BreakLoose();
	return true;
}

void AOWRig::LoadPreset(int32 N)
{
	for (int32 i = Cells.Num() - 1; i >= 0; --i) Drop(i);
	for (const FPre& Q : Presets[FMath::Clamp(N, 0, int32(UE_ARRAY_COUNT(Presets)) - 1)])
	{
		FRigCell C; C.Type = Q.T; C.G = FIntPoint(Q.X, Q.Y); C.Rot = Q.R; C.HP = Def(Q.T).HP;
		AddMesh(C);
		Cells.Add(C);
	}
	Recalc();
}

bool AOWRig::SaveDesign() const
{
	FString S;
	for (const FRigCell& C : Cells) S += FString::Printf(TEXT("%d %d %d %d\n"), int32(C.Type), C.G.X, C.G.Y, C.Rot);
	return FFileHelper::SaveStringToFile(S, *(FPaths::ProjectSavedDir() / TEXT("rig_design.txt")));
}

bool AOWRig::LoadDesign()
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectSavedDir() / TEXT("rig_design.txt")))) return false;
	TArray<FRigCell> New; bool bCabin = false;
	for (const FString& S : Lines)
	{
		TArray<FString> T; S.ParseIntoArrayWS(T);
		if (T.Num() != 4) continue;
		const int32 Ty = FCString::Atoi(*T[0]), X = FCString::Atoi(*T[1]), Y = FCString::Atoi(*T[2]);
		if (Ty < 0 || Ty >= int32(E::Num) || FMath::Abs(X) > GX || FMath::Abs(Y) > GY) continue;
		if (New.ContainsByPredicate([&](const FRigCell& C) { return C.G == FIntPoint(X, Y); })) continue;
		if (ERigPart(Ty) == E::Cabin) { if (X || Y) continue; bCabin = true; }
		FRigCell C; C.Type = ERigPart(Ty); C.G = FIntPoint(X, Y); C.Rot = FCString::Atoi(*T[3]) & 3; C.HP = Def(C.Type).HP;
		New.Add(C);
	}
	if (!bCabin) return false;
	for (int32 i = Cells.Num() - 1; i >= 0; --i) Drop(i);
	for (FRigCell& C : New) { AddMesh(C); Cells.Add(C); }
	BreakLoose();
	return true;
}

void AOWRig::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AOWRigWorld> It(GetWorld()); It; ++It) { World = *It; break; }
	for (const TCHAR* C : { TEXT("r.Ortho.AllowNearPlaneCorrection 0"), TEXT("r.AntiAliasingMethod 0"), TEXT("r.ScreenPercentage 100"), TEXT("r.MotionBlurQuality 0") })
		UKismetSystemLibrary::ExecuteConsoleCommand(this, C, nullptr);
	Ghost = Mesh(RootComponent, 0, TEXT("plastic"), FLinearColor(0.3f, 1.f, 0.5f), FVector::ZeroVector, FVector(1.02f));
	Ghost->SetVisibility(false);
	if (!LoadDesign()) LoadPreset(3);
	Teleport(0.f, AOWRigWorld::Ground(0.f) + 260.f);
}

void AOWRig::Teleport(float X, float Z) { P = FVector2D(X, Z); V = FVector2D::ZeroVector; A = W = 0.f; Loose = 0.f; Pose(); }

void AOWRig::SetBuild(bool b)
{
	if (b == bBuild) return;
	bBuild = b;
	if (b)
	{
		// Lift clear of the ground so there is room to add parts below.
		A = W = 0.f; V = FVector2D::ZeroVector;
		if (AOWRigWorld::Medium(P) != ERigMedium::Soil || AOWRigWorld::Ground(P.X) - P.Y < 400.f) P.Y = FMath::Max(P.Y, double(AOWRigWorld::Ground(P.X)) + 480.0);
	}
	else
	{
		for (FRigCell& C : Cells) C.HP = Def(C.Type).HP;
		Say(SaveDesign() ? TEXT("Design saved") : TEXT("Couldn't save the design"));
	}
	Ghost->SetVisibility(false);
	if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->bShowMouseCursor = true;
}

void AOWRig::Ping() { if (NumOf(E::Sonar) && (PingR < 0.f || PingR > 5000.f)) PingR = 0.f; }

void AOWRig::Hit(FVector2D At, float Dmg)
{
	int32 Best = INDEX_NONE; float BD = 1e9f;
	for (int32 i = 0; i < Cells.Num(); ++i) { const float D = FVector2D::Distance(WorldOf(Cells[i]), At); if (D < BD) { BD = D; Best = i; } }
	if (Best == INDEX_NONE) return;
	Cells[Best].HP -= Dmg;
	if (Cells[Best].HP > 0.f) return;
	if (Cells[Best].Type == E::Cabin)
	{
		// Towed home and patched up.
		for (FRigCell& C : Cells) C.HP = Def(C.Type).HP;
		Cargo.Reset();
		Teleport(0.f, AOWRigWorld::Ground(0.f) + 300.f);
		Say(TEXT("The cabin was crushed. Towed home, cargo lost."));
		return;
	}
	Say(FString::Printf(TEXT("Lost: %s"), Def(Cells[Best].Type).Name));
	Drop(Best);
	BreakLoose();
}

void AOWRig::Fire(FVector2D At)
{
	for (FRigCell& C : Cells)
	{
		if ((C.Type != E::Cannon && C.Type != E::MachineGun) || C.Cool > 0.f) continue;
		const bool bBig = C.Type == E::Cannon;
		const FVector2D From = WorldOf(C), D = (At - From).GetSafeNormal();
		C.Cool = (bBig ? 1.f : 0.12f) / FMath::Max(0.3f, Eff);
		FRigShot S; S.P = From + D * 110.f; S.V = V + D * (bBig ? 2600.f : 3400.f); S.Life = 2.f; S.Dmg = bBig ? 30.f : 4.f;
		S.Mesh = Mesh(RootComponent, 3, TEXT("plastic"), FLinearColor(3.f, 2.f, 0.5f), FVector::ZeroVector, FVector(bBig ? 0.35f : 0.15f));
		S.Mesh->SetUsingAbsoluteLocation(true); S.Mesh->SetUsingAbsoluteRotation(true);
		Shots.Add(S);
		V -= D * (bBig ? 260.f * 800.f : 15.f * 800.f) / TotalMass;   // recoil
	}
}

void AOWRig::TickShots(float Dt)
{
	for (int32 i = Shots.Num() - 1; i >= 0; --i)
	{
		FRigShot& S = Shots[i];
		S.Life -= Dt;
		const ERigMedium M = AOWRigWorld::Medium(S.P);
		S.V *= FMath::Exp(-(M == ERigMedium::Soil ? 2.2f : M == ERigMedium::Water ? 1.4f : 0.f) * Dt);   // shells plough through soil for a few metres
		if (M == ERigMedium::Air) S.V.Y -= G * 0.6f * Dt;
		S.P += S.V * Dt;
		bool bHit = S.V.Size() < 250.f;
		for (FRigRock& K : World->Rocks)
			if (!K.bGone && FVector2D::Distance(K.P, S.P) < K.R) { K.HP -= S.Dmg * 0.12f; if (K.HP <= 0.f) World->HideRock(K); bHit = true; break; }
		for (int32 w = 0; w < World->Worms.Num() && !bHit; ++w)
			for (int32 k = 0; k < World->Worms[w].Trail.Num(); k += 5)
				if (World->Worms[w].HP > 0.f && FVector2D::Distance(World->Worms[w].Trail[k], S.P) < 75.f)
				{
					World->HurtWorm(w, S.Dmg);
					if (World->Worms[w].HP <= 0.f) { Cargo.FindOrAdd(TEXT("Biomass"))++; Say(TEXT("Worm killed, +1 Biomass")); }
					bHit = true; break;
				}
		if (bHit || S.Life <= 0.f) { Keep.Remove(S.Mesh); S.Mesh->DestroyComponent(); Shots.RemoveAt(i); continue; }
		S.Mesh->SetWorldLocation(FVector(S.P.X, 60.f, S.P.Y));
	}
}

void AOWRig::Step(float Dt)
{
	// Power: everything that wants to work shares what the engines make.
	float Want = 0.f;
	const bool bMove = !In.IsNearlyZero(0.05);
	for (FRigCell& C : Cells)
	{
		C.Work = 0.f;
		const FVector2D F = Facing(C);
		const float Dot = FVector2D::DotProduct(F, In);
		switch (C.Type)
		{
		case E::Wheel: case E::Paddle: C.Work = In.X; break;
		case E::Drill: C.Work = Dot > 0.12f ? Dot : Dot < -0.12f ? Dot * 0.55f : 0.f; break;   // reverse is weaker
		case E::Propeller: C.Work = Dot > 0.12f ? Dot : Dot < -0.12f ? Dot * 0.7f : 0.f; break;
		case E::Thruster: C.Work = FMath::Max(0.f, Dot); break;
		default: break;
		}
		C.Work = FMath::Clamp(C.Work, -1.f, 1.f);
		const bool bIdle = C.Type == E::Propeller && AOWRigWorld::Medium(WorldOf(C)) != ERigMedium::Water;
		if (Def(C.Type).Power < 0.f && C.Work != 0.f && !bIdle) Want += FMath::Abs(Def(C.Type).Power * C.Work);
	}
	Eff = Want > 0.f ? FMath::Min(1.f, PowerMade / Want) : 1.f;

	// Drills keep the soil loose around the rig: each one covers so many parts; a big rig needs more of them.
	int32 Biting = 0, Wet = 0, Buried = 0;
	for (FRigCell& C : Cells)
	{
		const FVector2D At = WorldOf(C);
		const ERigMedium Md = AOWRigWorld::Medium(At);
		Wet += Md == ERigMedium::Water; Buried += Md == ERigMedium::Soil;
		if (C.Type == E::Drill)
		{
			C.bTouch = AOWRigWorld::Medium(At + Facing(C) * 75.f) == ERigMedium::Soil || Md == ERigMedium::Soil;
			if (C.bTouch && C.Work != 0.f) Biting++;
		}
	}
	const float LooseGoal = Biting ? FMath::Min(1.f, Biting * Eff * 10.f / FMath::Max(1, Cells.Num())) : 0.f;
	Loose = FMath::FInterpTo(Loose, LooseGoal, Dt, LooseGoal > Loose ? 4.f : 1.2f);

	FVector2D Fo(0, -G * TotalMass); float To = 0.f;
	auto Push = [&](const FVector2D& At, const FVector2D& Fc) { Fo += Fc; To += Cross(At - P, Fc); };
	const float Ballasts = NumOf(E::Ballast);
	if (Wet && Ballasts) Fill = FMath::Clamp(Fill - In.Y * 0.5f * Dt, 0.f, 1.f);

	FVector2D HitAt; float HitV = 0.f;
	for (FRigCell& C : Cells)
	{
		const FRigPartDef& D = Def(C.Type);
		const FVector2D At = WorldOf(C), Rl = At - P;
		const FVector2D Ve = V + FVector2D(-Rl.Y, Rl.X) * W;
		const ERigMedium Md = AOWRigWorld::Medium(At);
		const float Gr = AOWRigWorld::Ground(At.X);
		const float Rad = C.Type == E::Wheel || C.Type == E::Paddle ? 52.f : 46.f;
		const float Pen = Gr + Rad - At.Y;   // > 0: touching or under the ground line
		if (C.Type == E::Wheel) C.bTouch = false;

		if (Pen > 0.f)
		{
			const FVector2D N = AOWRigWorld::GroundNormal(At.X);
			const float Deep = Pen * N.Y;
			const float Solid = 1.f - Loose;
			if (Deep < 200.f && Solid > 0.02f)
			{
				// Packed ground: holds the part up, friction along it, wheels grip.
				const float Vn = FVector2D::DotProduct(Ve, N);
				const float K = TotalMass * 28.f, Cd = TotalMass * 5.f;
				const float Nf = FMath::Clamp(FMath::Min(Deep, 60.f) * K - Vn * Cd, 0.f, TotalMass * 9000.f) / FMath::Max(1.f, FMath::Sqrt(float(Cells.Num()) * 0.6f)) * Solid;
				Push(At, N * Nf);
				const FVector2D Tn(N.Y, -N.X);
				const float Vt = FVector2D::DotProduct(Ve, Tn);
				if (C.Type == E::Wheel || C.Type == E::Paddle)
				{
					C.bTouch = true;
					const float Top = 900.f * In.X;
					const float Grip = C.Type == E::Wheel ? 1.1f : 0.6f;
					const float Drive = bMove && FMath::Abs(In.X) > 0.1f ? FMath::Clamp((Top - Vt) / 200.f, -1.f, 1.f) * 1.5e6f * Eff : -Vt * TotalMass * 0.9f;
					Push(At, Tn * FMath::Clamp(Drive, -Nf * Grip, Nf * Grip));
				}
				else Push(At, Tn * -FMath::Clamp(Vt / 40.f, -1.f, 1.f) * Nf * 0.55f);
				if (-Vn > HitV && Deep < 60.f) { HitV = -Vn; HitAt = At; }
			}
			if (Md == ERigMedium::Soil)
			{
				// Inside the soil: it carries the weight and resists; loose soil lets the rig swim.
				const float In01 = FMath::Clamp((Gr - At.Y) / 120.f, 0.f, 1.f);
				const float Dr = FMath::Lerp(14.f, 2.3f / AOWRigWorld::Looseness(AOWRigWorld::Stratum(At)), Loose);
				Push(At, FVector2D(0, G * D.Mass * In01) - Ve * D.Mass * Dr * In01);
			}
		}
		else if (C.Type == E::Paddle) C.bTouch = false;

		if (At.X > 3500.f && At.X < 10500.f && At.Y - 50.f < AOWRigWorld::WaterLevel() && Pen < Rad)
		{
			const float Sub = FMath::Clamp((AOWRigWorld::WaterLevel() - (At.Y - 50.f)) / 100.f, 0.f, 1.f);
			float Lift = D.Displace;
			if (C.Type == E::Ballast) Lift -= Fill * 1500.f;
			Push(At, FVector2D(0, G * Lift * Sub) - Ve * D.Mass * 0.9f * Sub);
			if (C.Type == E::Paddle && Sub > 0.05f) Push(At, FVector2D(1, 0) * C.Work * 2.2e6f * Eff * FMath::Min(1.f, Sub * 2.f) * (Sub > 0.98f ? 0.25f : 1.f));   // best half out of the water
			if (C.Type == E::Propeller && Sub > 0.4f) Push(At, Facing(C) * C.Work * 2.8e6f * Eff);
		}
		if (C.Type == E::Thruster && C.Work > 0.f) Push(At, Facing(C) * C.Work * 5.5e6f * Eff);
		if (C.Type == E::Drill && C.bTouch && C.Work != 0.f)
		{
			// Pulls where it faces, and can lean a little toward where you steer.
			const FVector2D F = Facing(C) * FMath::Sign(C.Work);
			const FVector2D Dir = (F + In * 0.8f).GetSafeNormal();
			Push(At, Dir * FMath::Abs(C.Work) * 5.2e6f * Eff * AOWRigWorld::Looseness(AOWRigWorld::Stratum(At)));
		}
		// Boulders.
		for (FRigRock& K : World->Rocks)
		{
			if (K.bGone) continue;
			const FVector2D To2 = At - K.P;
			const float Ds = To2.Size(), Pn = K.R + 46.f - Ds;
			if (C.Type == E::Drill && C.Work != 0.f && FVector2D::Distance(At + Facing(C) * 70.f, K.P) < K.R + 15.f)
			{
				K.HP -= Dt * 2.4f * Eff;
				if (K.HP <= 0.f) { World->HideRock(K); if (CargoUsed() < CargoMax()) Cargo.FindOrAdd(TEXT("Stone"))++; Say(TEXT("Rock broken")); }
			}
			if (Pn <= 0.f || Ds < 1.f) continue;
			const FVector2D N = To2 / Ds;
			const float Vn = FVector2D::DotProduct(Ve, N);
			Push(At, N * FMath::Clamp(FMath::Min(Pn, 60.f) * TotalMass * 60.f - Vn * TotalMass * 9.f, 0.f, TotalMass * 12000.f) / FMath::Sqrt(float(Cells.Num())) * 1.5f);
			if (-Vn > HitV && C.Type != E::Drill) { HitV = -Vn; HitAt = At; }
		}
	}
	// Steering: inside soil or water the nose turns toward where you steer; Q/E always tilts.
	const float Share = float(Wet + Buried) / FMath::Max(1, Cells.Num());
	float Goal = 0.f;
	if (bMove && Share > 0.4f && FMath::Abs(In.X) > 0.1f) Goal = FMath::Atan2(In.Y, FMath::Abs(In.X)) * 0.75f * FMath::Sign(In.X);
	if (Tilt != 0.f) To += Tilt * Inertia * 9.f;
	else if (Share > 0.4f) To += (Buried && !Biting ? 0.f : (FMath::FindDeltaAngleRadians(A, Goal) * 7.f)) * Inertia * Share;
	else
	{
		bool bJet = false;
		for (const FRigCell& C : Cells) bJet |= C.Type == E::Thruster && C.Work > 0.f;
		To += bJet ? (-FMath::Sin(A) * 30.f - W * 5.f) * Inertia : -FMath::Sin(A) * Inertia * 1.2f;   // flying rigs hold themselves level
	}
	V += Fo / TotalMass * Dt;
	W += To / Inertia * Dt;
	W *= FMath::Exp(-(Share > 0.4f ? 4.f : 1.8f) * Dt);
	V *= FMath::Exp(-0.06f * Dt);
	V = V.GetClampedToMaxSize(3000.f); W = FMath::Clamp(W, -6.f, 6.f);
	P += V * Dt; A += W * Dt;
	if (P.X < AOWRigWorld::MinX()) { P.X = AOWRigWorld::MinX(); V.X = FMath::Max(V.X, 0.0); }
	if (P.X > AOWRigWorld::MaxX()) { P.X = AOWRigWorld::MaxX(); V.X = FMath::Min(V.X, 0.0); }
	if (P.Y < AOWRigWorld::Bottom()) { P.Y = AOWRigWorld::Bottom(); V.Y = FMath::Max(V.Y, 0.0); }
	if (HitV > 1100.f) Hit(HitAt, (HitV - 1100.f) * 0.05f);   // hard landings and crashes
}

void AOWRig::Input(float Dt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	if (!PC->bShowMouseCursor) { PC->bShowMouseCursor = true; FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); PC->SetInputMode(M); }
	if (PC->WasInputKeyJustPressed(EKeys::Tab) || PC->WasInputKeyJustPressed(EKeys::B)) SetBuild(!bBuild);
	const FKey Pre[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
	FVector O, D;
	if (PC->DeprojectMousePositionToWorld(O, D)) Aim = FVector2D(O.X, O.Z);
	if (bBuild)
	{
		for (int32 i = 0; i < 4; ++i) if (PC->WasInputKeyJustPressed(Pre[i])) { LoadPreset(i); Say(FString::Printf(TEXT("Example %d loaded"), i + 1)); }
		BuildInput(PC);
		return;
	}
	In = FVector2D((PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f), (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
	Tilt = (PC->IsInputKeyDown(EKeys::Q) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::E) ? 1.f : 0.f);
	if (!DebugMove.IsZero()) In = DebugMove;
	if (DebugTilt != 0.f) Tilt = DebugTilt;
	if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) Ping();
	if (PC->IsInputKeyDown(EKeys::LeftMouseButton)) Fire(Aim);
	if (PC->WasInputKeyJustPressed(EKeys::BackSpace)) Teleport(0.f, AOWRigWorld::Ground(0.f) + 300.f);
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) ViewW = FMath::Max(1600.f, ViewW - 400.f);
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) ViewW = FMath::Min(6000.f, ViewW + 400.f);
}

void AOWRig::BuildInput(APlayerController* PC)
{
	const FVector2D Lo = (Aim - P) + Com;   // the rig is level in build mode
	Hover = FIntPoint(FMath::RoundToInt(Lo.X / 100.f), FMath::RoundToInt(Lo.Y / 100.f));
	if (PC->WasInputKeyJustPressed(EKeys::R)) PickRot = (PickRot + 1) & 3;
	float MX = 0, MY = 0; int32 VX = 0, VY = 0;
	PC->GetMousePosition(MX, MY); PC->GetViewportSize(VX, VY);
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown)) Pick = ERigPart(int32(Pick) % (int32(E::Num) - 1) + 1);
	if (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp)) Pick = ERigPart(int32(Pick) <= 1 ? int32(E::Num) - 1 : int32(Pick) - 1);
	bool bOverList = false;
	for (int32 i = 1; i < int32(E::Num); ++i)
		if (AOWRigHUD::Slot(i, VY).IsInside(FVector2D(MX, MY))) { bOverList = true; if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) Pick = ERigPart(i); }
	const bool bOk = !bOverList && CanPlace(Pick, Hover.X, Hover.Y);
	Ghost->SetVisibility(bOk);
	if (bOk) Ghost->SetRelativeLocation(FVector(Hover.X * 100.f - Com.X, 0, Hover.Y * 100.f - Com.Y));
	if (!bOverList && PC->IsInputKeyDown(EKeys::LeftMouseButton) && bOk) Place(Pick, Hover.X, Hover.Y, PickRot);
	else if (!bOverList && PC->IsInputKeyDown(EKeys::RightMouseButton)) Remove(Hover.X, Hover.Y);
}

void AOWRig::Pose()
{
	// Keep the rig's slice in front of the camera; pitch turns X up, which is what A means here.
	SetActorLocationAndRotation(FVector(P.X, 0, P.Y), FRotator(FMath::RadiansToDegrees(A), 0, 0));
}

void AOWRig::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!World.IsValid() || !Cells.Num()) return;
	Dt = FMath::Min(Dt, 0.05f);
	MessageTime -= Dt;
	Input(Dt);
	if (!bBuild)
	{
		const int32 N = FMath::Clamp(FMath::CeilToInt(Dt * 240.f), 1, 12);
		for (int32 i = 0; i < N; ++i) Step(Dt / N);
		TickShots(Dt);
		float Reach = 100.f, Noise = 900.f; TArray<FVector2D> Dig;
		for (FRigCell& C : Cells)
		{
			Reach = FMath::Max(Reach, float(FVector2D::Distance(WorldOf(C), P)) * 0.8f + 50.f);
			if (C.Type == E::Drill && C.bTouch && C.Work != 0.f) { Dig.Add(WorldOf(C) + Facing(C) * 60.f); Noise = 1900.f; }
			if (C.Type == E::Wheel && C.bTouch && FMath::Abs(V.X) > 300.f && FMath::FRand() < 0.1f) Dig.Add(WorldOf(C) - FVector2D(0, 45));
			C.Cool -= Dt;
		}
		if (PingR > 0.f && PingR < 600.f) Noise = 4500.f;
		const int32 Bite = World->TickWorms(Dt, P, Reach, Noise);
		if (Bite != INDEX_NONE) { const FVector2D At = World->Worms[Bite].P; V += (P - At).GetSafeNormal() * 300.f; Say(TEXT("A worm bites the hull!")); Hit(At, 35.f); }
		World->TickClods(Dt, Dig, V);
		for (FRigOre& O : World->Ores)
		{
			if (O.bGone || FVector2D::Distance(O.P, P) > Reach + 200.f) continue;
			for (const FRigCell& C : Cells)
				if (FVector2D::Distance(WorldOf(C), O.P) < 110.f)
				{
					if (CargoUsed() >= CargoMax()) { Say(TEXT("Cargo is full: add cargo boxes")); break; }
					World->HideOre(O); Cargo.FindOrAdd(AOWRigWorld::OreName(O.Kind))++; Say(FString::Printf(TEXT("+1 %s"), AOWRigWorld::OreName(O.Kind))); break;
				}
		}
	}
	if (PingR >= 0.f) { PingR += 3500.f * Dt; if (PingR > 12000.f) PingR = -9999.f; }
	for (FRigCell& C : Cells)
	{
		if (C.Type == E::Wheel || C.Type == E::Paddle) { C.Spin -= (C.bTouch ? float(V.X) / 50.f : C.Work * 6.f) * Dt * 57.3f; C.Mover->SetRelativeRotation(FRotator(C.Spin, 0, 0)); }
		else if (C.Type == E::Drill || C.Type == E::Propeller) { C.Spin += C.Work * Eff * Dt * 900.f; C.Mover->SetRelativeRotation((FRotator(C.Rot * 90.f, 0, 0).Quaternion() * FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(C.Spin))).Rotator()); }
		else if (C.Type == E::Thruster) C.Meshes.Last()->SetVisibility(!bBuild && C.Work > 0.05f);
		else if (C.Type == E::Ballast) { C.Mover->SetRelativeScale3D(FVector(1, 1, 0.5f + Fill * 7.f)); C.Mover->SetRelativeLocation(FVector(0, 0, -20.f + Fill * 260.f)); }
		else if (C.Type == E::Cannon || C.Type == E::MachineGun) { const FVector2D D = Aim - WorldOf(C); C.Mover->SetRelativeRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X) - A), 0, 0)); }
		else if (C.Type == E::Engine) { C.Spin += (bBuild ? 0.f : 120.f + 500.f * In.Size()) * Dt; C.Mover->SetRelativeRotation(FRotator(C.Spin, 0, 0)); }
	}
	Pose();
	World->UpdateLight(P, 1100.f + 650.f * FMath::Min(3, NumOf(E::Lamp)), PingR);
	Camera->SetWorldLocationAndRotation(FVector(P.X, 3000.f, P.Y + 60.f), FRotator(0, -90.f, 0));
	Camera->SetOrthoWidth(FMath::FInterpTo(Camera->OrthoWidth, bBuild ? 2300.f : ViewW + FMath::Min(900.f, float(V.Size()) * 0.5f), Dt, 3.f));
}

FString AOWRig::Status() const
{
	const ERigMedium M = AOWRigWorld::Medium(P);
	const float H = P.Y - AOWRigWorld::Ground(P.X);
	FString S = M == ERigMedium::Soil ? FString::Printf(TEXT("IN THE SOIL  %d m  %s"), FMath::RoundToInt(-H / 100.f), AOWRigWorld::StratumName(AOWRigWorld::Stratum(P))) : M == ERigMedium::Water ? FString::Printf(TEXT("IN WATER  %d m"), FMath::RoundToInt((AOWRigWorld::WaterLevel() - P.Y) / 100.f)) : FString(TEXT("OPEN AIR"));
	S += FString::Printf(TEXT("   %d km/h   power %d%%"), FMath::RoundToInt(V.Size() * 0.036f), FMath::RoundToInt(Eff * 100.f));
	if (NumOf(E::Ballast)) S += FString::Printf(TEXT("   ballast %d%%"), FMath::RoundToInt(Fill * 100.f));
	S += FString::Printf(TEXT("   cargo %d/%d"), CargoUsed(), int32(CargoMax()));
	return S;
}

void AOWRigHUD::DrawHUD()
{
	Super::DrawHUD();
	const AOWRig* R = Cast<AOWRig>(GetOwningPawn());
	if (!R || !Canvas) return;
	UFont* F = GEngine->GetMediumFont();
	const FLinearColor White(0.95f, 0.93f, 0.88f), Amber(1.f, 0.72f, 0.35f), Grey(0.65f, 0.65f, 0.62f), Red(1.f, 0.4f, 0.3f);
	const float Z = FMath::Clamp(Canvas->SizeY / 900.f, 1.f, 1.5f);
	auto Text = [&](const FString& S, FLinearColor C, float X, float Y)
	{
		if (S.IsEmpty()) return;
		float TW = 0, TH = 0; GetTextSize(S, TW, TH, F, Z);
		DrawRect(FLinearColor(0, 0, 0, 0.55f), X - 5, Y - 1, TW + 10, TH + 2);
		DrawText(S, C, X, Y, F, Z);
	};
	if (!R->IsBuilding())
	{
		Text(R->Status(), White, 16, 14);
		Text(TEXT("A/D drive   W/S up, down   Q/E tilt   left button fire   Space sonar   Tab build   Backspace go home"), Grey, 16, 16 + 24 * Z);
		FString C; for (const auto& K : R->Cargo) if (K.Value) C += FString::Printf(TEXT("%s %d   "), *K.Key, K.Value);
		Text(C, Amber, 16, 16 + 48 * Z);
	}
	else
	{
		Text(TEXT("BUILD   left button place   right button remove   R turn   wheel or list: choose   1-4 examples   Tab drive"), Amber, 16, 14);
		const float Ratio = R->Displaced / FMath::Max(1.f, R->TotalMass);
		Text(FString::Printf(TEXT("weight %d kg    floats %d%% %s    power %d made, %d needed if everything runs"), FMath::RoundToInt(R->TotalMass), FMath::RoundToInt(Ratio * 100.f), Ratio >= 1.f ? TEXT("(floats)") : TEXT("(sinks)"), FMath::RoundToInt(R->PowerMade), FMath::RoundToInt(R->PowerUse)), R->PowerUse > R->PowerMade ? Red : White, 16, 16 + 24 * Z);
		FString Can;
		if (R->NumOf(ERigPart::Wheel)) Can += TEXT("land  ");
		if (R->NumOf(ERigPart::Drill)) Can += R->NumOf(ERigPart::Drill) * 10 >= R->Cells.Num() ? TEXT("soil  ") : TEXT("soil (slow, needs more drills)  ");
		if (R->NumOf(ERigPart::Propeller) + R->NumOf(ERigPart::Paddle)) Can += TEXT("water  ");
		if (R->NumOf(ERigPart::Thruster) * 5.5e6f > R->TotalMass * 980.f) Can += TEXT("air  ");
		Text(TEXT("can move in: ") + (Can.IsEmpty() ? FString(TEXT("nowhere yet")) : Can), Grey, 16, 16 + 48 * Z);
		for (int32 i = 1; i < int32(ERigPart::Num); ++i)
		{
			const FBox2D B = Slot(i, Canvas->SizeY);
			const FRigPartDef& D = AOWRig::Def(ERigPart(i));
			const bool bSel = int32(R->Pick) == i;
			DrawRect(bSel ? FLinearColor(0.35f, 0.22f, 0.06f, 0.9f) : FLinearColor(0, 0, 0, 0.6f), B.Min.X, B.Min.Y, B.GetSize().X, B.GetSize().Y);
			DrawRect(D.Tint, B.Min.X + 4, B.Min.Y + 4, B.GetSize().Y - 8, B.GetSize().Y - 8);
			DrawText(D.Name, bSel ? Amber : White, B.Min.X + B.GetSize().Y + 6, B.Min.Y + 5, F, 1.f);
			DrawText(FString::Printf(TEXT("%d"), R->NumOf(ERigPart(i))), Grey, B.Max.X - 26, B.Min.Y + 5, F, 1.f);
		}
		const FRigPartDef& D = AOWRig::Def(R->Pick);
		const TCHAR* Dir[] = { TEXT("right"), TEXT("up"), TEXT("left"), TEXT("down") };
		const bool bTurns = R->Pick == ERigPart::Drill || R->Pick == ERigPart::Propeller || R->Pick == ERigPart::Thruster;
		Text(FString::Printf(TEXT("%s: %s   %d kg%s"), D.Name, D.Help, FMath::RoundToInt(D.Mass), bTurns ? *FString::Printf(TEXT("   pushes %s"), Dir[R->PickRot & 3]) : TEXT("")), Amber, 270, Canvas->SizeY - 36);
	}
	if (R->MessageTime > 0.f) Text(R->Message, Amber, 270, Canvas->SizeY - 30 - 28 * Z);
}

AOWRigGameMode::AOWRigGameMode()
{
	DefaultPawnClass = AOWRig::StaticClass();
	HUDClass = AOWRigHUD::StaticClass();
}

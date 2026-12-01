// The mole-man: out of the seat, about the cabin, down the ramp, about on foot, carrying salvage home.
#include "OWEarthship.h"
#include "OWEarthWorld.h"
#include "OWMoleman.h"
#include "OWDig.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	// Things in the cabin you can look at and use, in ship space (cm). Where they are comes from earthship_cabin.py.
	enum class EThing : uint8 { Seat, Wheel, Locker, Valve, Helmet, Mug, Board, Books, Eye, Gauges, Lamp };
	struct FThing { EThing What; FVector P; float R; const TCHAR* Prompt; };
	const TArray<FThing> Things = {
		{ EThing::Seat, { 250, 0, 225 }, 62, TEXT("E: sit down") }, { EThing::Wheel, { -572, 0, 236 }, 40, TEXT("E: turn the wheel") },
		{ EThing::Valve, { -20, 62, 358 }, 20, TEXT("E: turn the valve") }, { EThing::Valve, { 80, 62, 358 }, 20, TEXT("E: turn the valve") }, { EThing::Valve, { 80, -62, 358 }, 20, TEXT("E: turn the valve") },
		{ EThing::Eye, { 158, 140, 276 }, 26, TEXT("E: put your face to the glass") }, { EThing::Eye, { 158, -140, 276 }, 26, TEXT("E: put your face to the glass") },
		{ EThing::Gauges, { 376, -45, 208 }, 18, TEXT("E: tap the glass") },
		{ EThing::Lamp, { 135, 0, 352 }, 30, TEXT("E: the lamps") } };
	const FVector SeatEye(292, 0, 272), StandAt(178, 30, 0);
	constexpr float FloorZ = 141.f, EyeH = 156.f, HingeX = -613.f, HingeZ = 122.f, Long = 236.f;
	const FVector WheelDir(0, -FMath::Cos(0.35f), -FMath::Sin(0.35f));
	const TCHAR* Pages[] = {
		TEXT("\"A mole does not see the dark. It reads it.\" The rest of the page has been used to start a fire."),
		TEXT("A children's book about the sea. Someone has drawn a mole in every picture."),
		TEXT("Repair manual, left forelimb. Page 40: never put your own hand in the palm while the shoulder has pressure."),
		TEXT("A list of names, each with a date and the word UP. Half of them have no second date.") };
}

int32 AOWEarthship::Looking() const
{
	const FTransform T = GetActorTransform();
	FVector Ew, Fww; Eyes(Ew, Fww);
	const FVector Eye = T.InverseTransformPosition(Ew), Fw = T.InverseTransformVectorNoScale(Fww);
	int32 Best = INDEX_NONE; float BD = 1e9f;
	for (int32 i = 0; i < Things.Num(); ++i)
	{
		const FVector D = Things[i].P - Eye;
		const float t = FVector::DotProduct(D, Fw);
		if (t < 10.f || t > 210.f) continue;
		const float Off = (D - Fw * t).Size();
		if (Off < Things[i].R + 0.06f * t && Off / Things[i].R < BD) { BD = Off / Things[i].R; Best = i; }
	}
	return Best;
}

void AOWEarthship::Use()
{
	if (Crew == ECrew::Seat)
	{
		Crew = ECrew::Cabin; Helm = FVector::ZeroVector; SetView(3);
		MoveFrom = SeatEye; MoveT = 0.f; CabPos = StandAt;
		Man->Stand(GetActorTransform().TransformPosition(FVector(StandAt.X, StandAt.Y, FloorZ + 2.f)), LookYaw, GetActorUpVector());
		CabYaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, LookYaw); CabPitch = LookPitch;
		Synth.Knock = 0.12f;
		return;
	}
	if (Crew == ECrew::Cabin)
	{
		if (MoveT < 1.f) return;
		if (FitModule()) return;
		const int32 i = Looking(), It = ItemLookedAt();
		if (It != INDEX_NONE && Held == INDEX_NONE) { Lift(It); return; }
		if (i == INDEX_NONE) { if (Held != INDEX_NONE) PutDown(); return; }
		if (Held != INDEX_NONE && Things[i].What == EThing::Seat) { Say(TEXT("Not with your arms full. Put it down in the bay.")); return; }
		switch (Things[i].What)
		{
		case EThing::Seat: Crew = ECrew::In; MoveFrom = GetActorTransform().InverseTransformPosition(Cam->GetComponentLocation()); MoveT = 0.f; Man->Away(); break;
		case EThing::Wheel: TurnWheel(0); break;
		case EThing::Locker: Say(TEXT("Rag, rope, a spare claw, somebody's letters.")); Synth.Knock = 0.15f; break;
		case EThing::Valve: Say(TEXT("It gives, and the pipe sighs.")); World->Dust(GetActorTransform().TransformPosition(Things[i].P + FVector(0, 0, -6)), FVector(0, 0, -30), 16.f, 0.5f); Synth.Knock = 0.2f; break;
		case EThing::Helmet: bHelmet = !bHelmet; Say(bHelmet ? TEXT("You put it on. The lamp comes up.") : TEXT("You hang it back.")); break;
		case EThing::Mug: Say(TEXT("Cold mushroom tea. It tastes of brass.")); break;
		case EThing::Books: Say(Pages[FMath::RandHelper(UE_ARRAY_COUNT(Pages))]); break;
		case EThing::Eye: Say(bSoil ? FString::Printf(TEXT("%s, pressed flat against the glass, going by."), *World->LayerAt(GetActorLocation()).Name) : FString(TEXT("Open ground. You can see your own breath on the pane."))); break;
		case EThing::Gauges: Say(TEXT("The needle jumps and settles where it was.")); Synth.Knock = 0.06f; break;
		case EThing::Lamp: bCabinDark = !bCabinDark; for (auto& L : CabinLights) L->SetIntensity(L->Intensity * (bCabinDark ? 0.12f : 1.f / 0.12f)); break;
		}
		return;
	}
	if (Crew != ECrew::Foot) return;
	if (AtOuterWheel()) { TurnWheel(1); return; }
	const int32 It = ItemLookedAt();
	if (Held == INDEX_NONE) { if (It != INDEX_NONE) Lift(It); }
	else PutDown();
}

void AOWEarthship::Eyes(FVector& E, FVector& F) const 
{
	E = Cam->GetComponentLocation(); F = Cam->GetForwardVector();
	if (ThirdA <= 0.01f || !Man || !Man->IsOn()) return;
	// From over the shoulder the middle of the picture is still what is meant: the hands reach for what the camera looks at.
	const FVector Own = Man->Eye();
	FHitResult H;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleAim), false, Man);
	const FVector A = E + F * FMath::Max(0.0, FVector::DotProduct(Own - E, F)), B = E + F * 900.f;
	const FVector To = GetWorld()->LineTraceSingleByChannel(H, A, B, ECC_Visibility, Q) ? H.ImpactPoint : B;
	E = Own; F = (To - Own).GetSafeNormal();
}

bool AOWEarthship::AtOuterWheel() const
{
	if (Crew != ECrew::Foot) return false;
	FVector E, F; Eyes(E, F);
	const FVector D = GetActorTransform().TransformPosition(WheelOutPivot() + WheelDir * 12.f) - E;
	const float t = FVector::DotProduct(D, F);
	return t > 10.f && t < 250.f && (D - F * t).Size() < 38.f;
}

int32 AOWEarthship::ItemLookedAt() const
{
	if (!bCarry) return INDEX_NONE;
	FVector E, F; Eyes(E, F);
	int32 Best = INDEX_NONE; float BD = 1.f;
	for (int32 i = 0; i < World->Salvage.Num(); ++i)
	{
		const FEarthSalvage& S = World->Salvage[i];
		if (i == Held || !S.Mesh) continue;
		const FVector D = S.Mesh->Bounds.Origin - E;
		const float t = FVector::DotProduct(D, F);
		if (t < 5.f || t > 290.f) continue;
		if (bSoil && Dug && !S.bAboard && Dug->Any() && Dug->Solid(S.Mesh->Bounds.Origin)) continue;   // still in the earth
		const float Off = (D - F * t).Size() / (34.f + 0.10f * t);
		if (Off < BD) { BD = Off; Best = i; }
	}
	return Best;
}

FVector AOWEarthship::ItemAt(int32 i) const { return World.IsValid() && World->Salvage.IsValidIndex(i) ? World->Salvage[i].Mesh->GetComponentLocation() : FVector::ZeroVector; }

void AOWEarthship::Lift(int32 i)
{
	FEarthSalvage& S = World->Salvage[i];
	Held = i; Reach = 1.f;
	if (S.bAboard) { S.bAboard = false; if (!S.bModule) --Hold; }
	if (S.bModule) { S.Sock = -1; S.Turn = 1.f; if (S.Light) S.Light->SetVisibility(false); }
	S.bBuried = false;
	S.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	S.Mesh->AttachToComponent(Cam, FAttachmentTransformRules::KeepRelativeTransform);
	S.Mesh->SetRelativeRotation(FRotator(0, 25, 0));
	Synth.Knock = 0.06f;
}

bool AOWEarthship::PutDown()
{
	if (Held == INDEX_NONE) return false;
	FEarthSalvage& S = World->Salvage[Held];
	// Set it down an arm's length ahead; on top of whatever is already there, two high at most.
	auto Pile = [&](const FVector& At, bool bIn) { float Z = 0.f; int32 n = 0; for (int32 k = 0; k < World->Salvage.Num(); ++k) { const FEarthSalvage& O = World->Salvage[k]; if (k == Held || O.bAboard != bIn) continue; const FVector Q = bIn ? O.In : O.P; if (FVector::Dist2D(Q, At) < 34.f && FMath::Abs(Q.Z - At.Z) < 120.f) { Z = FMath::Max(Z, float(Q.Z - At.Z) + O.Tall * 0.92f); ++n; } } return n > 1 ? -1.f : Z; };
	if (Crew == ECrew::Cabin)
	{
		FVector At = CabPos + FRotator(0, CabYaw, 0).Vector() * 80.f;
		At.X = FMath::Clamp(At.X, -440.0, 200.0); At.Y = FMath::Clamp(At.Y, -84.0, 84.0); At.Z = FloorZ;
		const float Z = Pile(At, true);
		if (Z < 0.f) { Say(TEXT("It won't stack any higher.")); return false; }
		S.In = At + FVector(0, 0, Z); S.bAboard = true; if (!S.bModule) ++Hold;
		S.Mesh->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepRelativeTransform);
		S.Mesh->SetRelativeLocationAndRotation(S.In, FRotator(0, CabYaw + 25.f, 0));
		Say(FString::Printf(TEXT("%s aboard. %d in the bay."), *S.What, Hold));
	}
	else
	{
		FVector At = FootPos + FRotator(0, FootYaw, 0).Vector() * 85.f;
		if (RampFloor(At) > -1e5f || RampFloor(FootPos) > -1e5f) { Say(TEXT("It would slide off the ramp.")); return false; }
		const float F = World->FloorAt(At + FVector(0, 0, 90));
		At.Z = F > -1e5f ? F + (World->HollowAt(At + FVector(0, 0, 120)) == INDEX_NONE ? World->Dep(At.X, At.Y) : 0.f) : FootPos.Z;
		const float Z = Pile(At, false);
		if (Z < 0.f) { Say(TEXT("It won't stack any higher.")); return false; }
		S.P = At + FVector(0, 0, Z);
		S.Mesh->AttachToComponent(World->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		S.Mesh->SetWorldLocationAndRotation(S.P - FVector(0, 0, Z > 0.f ? 0 : 4), FRotator(0, FootYaw + 25.f, 0));
		if (Z == 0.f && World->HollowAt(At + FVector(0, 0, 120)) == INDEX_NONE) { World->Stamp(At, 22.f, 4.f); World->Dust(At + FVector(0, 0, 8), FVector(0, 0, 16), 34.f, 0.2f); }
	}
	S.Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Held = INDEX_NONE; Synth.Knock = 0.12f;
	return true;
}

void AOWEarthship::TurnWheel(int32 Which)
{
	if (Spin > 0.f || (RampA > 0.02f && RampA < 0.98f) || (HatchA > 0.02f && HatchA < 0.98f)) return;
	if (!bRampWant)
	{
		const FVector C = GetActorTransform().TransformPosition(FVector(60, 0, 235));
		if (bSoil) { const FString No = NoChamber(); if (!No.IsEmpty()) { Say(No); Synth.Knock = 0.15f; return; } if (FMath::Abs(Speed) > 0.35f) { Say(TEXT("Not while it is moving.")); return; } Say(TEXT("The tail leans on the earth and opens.")); }
		else if (World->FloorAt(C) < -1e5f || (!bStand && World->HollowAt(C) == INDEX_NONE)) { Say(TEXT("The wheel won't move: solid earth against the ramp.")); Synth.Knock = 0.15f; return; }
		if (FMath::Abs(Speed) > 0.6f) { Say(TEXT("Not while it's moving.")); return; }
	}
	else if (Crew == ECrew::Foot && RampFloor(FootPos) > -1e5f) { Say(TEXT("You're standing on it.")); return; }
	bRampWant = !bRampWant; Spin = 0.9f; Synth.Knock = 0.12f;
}

void AOWEarthship::Ramp(float Dt)
{
	if (Spin > 0.f)
	{
		// Breaking it loose takes a moment, then it runs.
		const float u = 1.f - Spin / 0.9f;
		Wheel += (bRampWant ? 1.f : -1.f) * Dt * 640.f * FMath::SmoothStep(0.f, 0.45f, u) * (1.f - 0.6f * FMath::SmoothStep(0.75f, 1.f, u));
		Spin -= Dt;
		if (Spin <= 0.f) Synth.Knock = 0.35f;
	}
	// Opening: the tail unfolds while the wheel still turns, the hatch swings last. Shutting: the hatch first.
	const float Was = HatchA;
	if (bRampWant) { if (Spin < 0.55f) RampA = FMath::Min(1.f, RampA + Dt / 1.25f); HatchA = FMath::Clamp(HatchA + (RampA > 0.80f && Spin <= 0.f ? Dt / 0.75f : 0.f), 0.f, 1.f); }
	else { HatchA = FMath::Max(0.f, HatchA - Dt / 0.75f); if (HatchA < 0.35f) RampA = FMath::Max(0.f, RampA - Dt / 1.25f); }
	if (Was > 0.f && HatchA <= 0.f) Synth.Knock = 0.4f;
	Hatch->SetRelativeRotation(FRotator(0, -88.f * FMath::SmoothStep(0.f, 1.f, HatchA), 0));
	if (RampA > 0.f) LayPetals(Dt); else LayT = 0.f;
	Petals();
	PetalCols(Dt);
	if (RampA >= 1.f && !bRampDown)
	{
		bRampDown = true; Synth.Knock = 0.6f; Jolt = FMath::Max(Jolt, 0.25f);
		const FTransform T = GetActorTransform();
		for (int32 i = -3; i <= 3; ++i)
		{
			const int32 q = 44 - FMath::Abs(i) * 4;
			const FVector W = T.TransformPosition(FVector(HingeX - PetalPath[3][q].X, i * 12.f, 242.f - PetalPath[3][q].Y));
			World->Dust(W + FVector(0, 0, 10), T.TransformVector(FVector(-60, i * 14, 30)), 70.f, 0.28f);
			if (World->HollowAt(W + FVector(0, 0, 120)) == INDEX_NONE) World->Stamp(W, 20.f, 7.f);
		}
	}
	if (RampA < 0.98f) bRampDown = false;
	if (RampA <= 0.f && bShutKnock) { Synth.Knock = 0.5f; }
	bShutKnock = RampA > 0.f;
	const bool bSolid = HatchA < 0.02f || HatchA > 0.97f;
	if (Hatch->IsCollisionEnabled() != bSolid) { Hatch->SetCollisionProfileName(TEXT("BlockAllDynamic")); Hatch->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision); }
	WheelIn->SetRelativeRotation(FQuat(FVector(1, 0, 0), FMath::DegreesToRadians(Wheel)));
	WheelOut->SetRelativeRotation(FQuat(WheelDir, FMath::DegreesToRadians(Wheel)));
}

namespace { constexpr float PX = -613.f, PZ = 242.f, PR = 136.f, PLen = 260.f, HX = 2.f, HY = 9.f; constexpr int32 Rigid = 7; }   // HX, HY: the hinge pin, aft of and outside the root of the skin; the first Rigid segments move with the shoe

void AOWEarthship::BuildPetals()
{
	const UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Earth/Mesh/SM_ES_petal.SM_ES_petal"));
	if (!M || !M->GetRenderData() || !M->GetRenderData()->LODResources.Num()) return;
	const FStaticMeshLODResources& L = M->GetRenderData()->LODResources[0];
	TArray<int32> Tri;
	const FIndexArrayView Ix = L.IndexBuffer.GetArrayView();
	for (int32 i = 0; i < Ix.Num(); ++i) Tri.Add(Ix[i]);
	for (uint32 i = 0; i < L.VertexBuffers.PositionVertexBuffer.GetNumVertices(); ++i)
	{
		const FVector P(L.VertexBuffers.PositionVertexBuffer.VertexPosition(i));
		const FVector N(FVector3f(L.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(i)));
		PV.Add({ P, N, FMath::Clamp(float(-P.X) / PLen, 0.f, 1.f), FVector2D(L.VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(i, 0)) });
	}
	TArray<FVector> V, N; TArray<FVector2D> UV; TArray<FProcMeshTangent> Tg; TArray<FLinearColor> C;
	for (const FPetalVert& Q : PV) { V.Add(Q.P); N.Add(Q.N); UV.Add(Q.UV); Tg.Add(FProcMeshTangent(1, 0, 0)); }
	for (int32 i = 0; i < Tri.Num() / 3; ++i)   // tangents follow the texture, as it was baked
	{
		const int32 a = Tri[3 * i], b = Tri[3 * i + 1], c = Tri[3 * i + 2];
		const FVector2D d1 = UV[b] - UV[a], d2 = UV[c] - UV[a];
		const double D = d1.X * d2.Y - d2.X * d1.Y;
		if (FMath::Abs(D) < 1e-12) continue;
		const FVector X = (((V[b] - V[a]) * d2.Y - (V[c] - V[a]) * d1.Y) / D).GetSafeNormal(), Y = (((V[c] - V[a]) * d1.X - (V[b] - V[a]) * d2.X) / D).GetSafeNormal();
		for (const int32 k : { a, b, c }) { Tg[k].TangentX = (X - N[k] * FVector::DotProduct(X, N[k])).GetSafeNormal(); Tg[k].bFlipTangentY = FVector::DotProduct(FVector::CrossProduct(N[k], Tg[k].TangentX), Y) < 0.0; }
	}
	for (int32 k = 0; k < 6; ++k)
	{
		UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		P->SetMobility(EComponentMobility::Movable);
		P->SetupAttachment(RootComponent);
		P->RegisterComponent();
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->CreateMeshSection_LinearColor(0, V, Tri, N, UV, C, Tg, false);
		P->SetMaterial(0, M->GetMaterial(0));
		Petal.Add(P); Keep.Add(P);
	}
	PetTan = Tg;
}

void AOWEarthship::Petals()
{
	if (!Petal.Num()) return;
	const float Un = FMath::SmoothStep(0.f, 0.48f, RampA), Op = FMath::SmoothStep(0.48f, 1.f, RampA);
	constexpr int32 NS = 48;
	TArray<FVector> V, N; TArray<FProcMeshTangent> Tg = PetTan; TArray<FVector2D> UV; TArray<FLinearColor> C;
	V.SetNumUninitialized(PV.Num()); N.SetNumUninitialized(PV.Num());
	auto Prof = [](float u) { return 4.5f + (PR - 4.5f) * FMath::Pow(FMath::Max(0.f, 1.f - u * u), 0.92f); };
	const float Whip = FMath::Sin(LifeT * 11.f) * Flick * 5.f;
	for (int32 k = 0; k < 6; ++k)
	{
		// The outer line of the petal, shut: along -X, narrowing. Bent by Th(u) in its own radial plane, hinged at the skin.
		const bool bRamp = k == 3 && PetalTh[k].Num() == NS;   // straight down
		PetalPath[k].SetNum(NS + 1); PetalPath[k][0] = FVector2D(0, PR);
		const float A = k * 60.f;    // from straight up
		FVector2D Path[NS + 1]; float Th[NS + 1];   // x along -X from the root, y outward from the axis
		for (int32 i = 0; i < NS; ++i)
		{
			const float u = float(i) / NS, u1 = float(i + 1) / NS, um = (u + u1) * 0.5f;
			const FVector2D D(PLen / NS, Prof(u1) - Prof(u));
			const float Beta = FMath::Atan2(-D.Y, D.X);   // how far the shut line leans inward here
			const float Want = PetalTh[k].Num() == NS ? PetalTh[k][i] : 0.8f - Beta;
			Th[i] = i > 0 && i < Rigid ? Th[0] : Want * Op;
			if (i == 0)
			{
				const float c0 = FMath::Cos(Th[0]), n0 = FMath::Sin(Th[0]);
				PetalPath[k][0] = Path[0] = FVector2D(HX - HX * c0 + HY * n0, PR + HY - HX * n0 - HY * c0);
				const FQuat Tn(FVector(1, 0, 0), FMath::DegreesToRadians(A));
				// The shoe is drawn with x aft.
				Shoe[k]->SetRelativeLocationAndRotation(FVector(PX - HX, 0, PZ) + Tn.RotateVector(FVector(0, 0, PR + HY)), Tn * FRotationMatrix::MakeFromXZ(FVector(-c0, 0, n0), FVector(n0, 0, c0)).ToQuat());
			}
			const float c = FMath::Cos(Th[i]), n = FMath::Sin(Th[i]);
			Path[i + 1] = Path[i] + FVector2D(D.X * c - D.Y * n, D.X * n + D.Y * c);
			PetalPath[k][i + 1] = Path[i + 1];
		}
		Th[NS] = Th[NS - 1];
		const FQuat Turn(FVector(1, 0, 0), FMath::DegreesToRadians(A));
		for (int32 i = 0; i < PV.Num(); ++i)
		{
			const FPetalVert& Q = PV[i];
			const float f = Q.U * NS; const int32 j = FMath::Min(NS - 1, int32(f)); const float fr = f - j;
			const FVector2D Pt = FMath::Lerp(Path[j], Path[j + 1], fr);
			const float th = FMath::Lerp(Th[j], Th[j + 1], FMath::Clamp(fr, 0.f, 1.f)), c = FMath::Cos(th), n = FMath::Sin(th);
			const float Nz = Q.P.Z - Prof(Q.U);   // offset from the outer line, in the radial plane
			// local: X' = -X (aft), Z = outward. The cross-section turns with the line.
			FVector P(-(Pt.X - Nz * n), Q.P.Y, Pt.Y + Nz * c);
			if (bRamp && Op > 0.f)
			{
				// Opening, its curl goes out of it, and where it lies on the ground it lies on the ground across as well.
				const float R0 = FMath::Max(6.f, Prof(Q.U)), Ph = FMath::Atan2(Q.P.Y, FMath::Max(1.0, Q.P.Z)), Fl = Op * FMath::SmoothStep(0.15f, 0.42f, Q.U);
				const float Nf = FVector2D(Q.P.Y, Q.P.Z).Size() - R0, Yf = Ph * R0;
				P = FMath::Lerp(P, FVector(-(Pt.X - Nf * n), Yf, Pt.Y + Nf * c), Fl);
				if (RampCross.Num() == (NS + 1) * 9)
				{
					const float g = FMath::Clamp((-P.Y + 80.f) / 20.f, 0.f, 7.999f); const int32 gi = int32(g); const float gf = g - gi;
					P.Z += Op * FMath::Lerp(FMath::Lerp(RampCross[j * 9 + gi], RampCross[j * 9 + gi + 1], gf), FMath::Lerp(RampCross[(j + 1) * 9 + gi], RampCross[(j + 1) * 9 + gi + 1], gf), fr);
				}
			}
			FVector Nm(Q.N.X * c + Q.N.Z * n, Q.N.Y, -Q.N.X * n + Q.N.Z * c);
			FVector Tx = PetTan[i].TangentX; Tx = FVector(Tx.X * c + Tx.Z * n, Tx.Y, -Tx.X * n + Tx.Z * c);
			// Wrung: every section turned about the axis, the same for all six.
			const float tw = FMath::DegreesToRadians(75.f) * FMath::Square(FMath::Max(0.f, (Q.U - 0.14f) / 0.86f)) * (1.f - Un);
			const FQuat R = FQuat(FVector(1, 0, 0), tw) * Turn;
			P = R.RotateVector(P); Nm = R.RotateVector(Nm); Tx = R.RotateVector(Tx);
			// Shut, it sways as one, like any tail.
			const float w = (1.f - Op) * (1.f - Op) * FMath::Square(FMath::Max(0.f, (Q.U - 0.14f) / 0.86f));
			P.Y += (FMath::Sin(LifeT * 0.9f - Q.U * 1.6f) * 13.f + Whip) * w;
			P.Z += (22.f + FMath::Sin(LifeT * 0.63f - Q.U * 1.2f) * 6.f) * w;
			V[i] = FVector(PX, 0, PZ) + P; N[i] = Nm; Tg[i].TangentX = Tx;
		}
		Petal[k]->UpdateMeshSection_LinearColor(0, V, N, UV, C, Tg, false);
	}
}

void AOWEarthship::LayPetals(float Dt)
{
	constexpr int32 NS = 48;
	const FTransform T = GetActorTransform();
	auto Prof = [](float u) { return 4.5f + (PR - 4.5f) * FMath::Pow(FMath::Max(0.f, 1.f - u * u), 0.92f); };
	LayT -= Dt;
	if (LayT <= 0.f || PetalAim[0].Num() != NS)
	{
		LayT = 0.2f; PetalHits = PetalBent = 0;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(Petal), false, this);
		if (Man) Q.AddIgnoredActor(Man);
		if (Dug) Q.AddIgnoredActor(Dug);
		const bool bEarth = bSoil;   // in solid ground they lie against the wall of the chamber they are making
		if (SoilCol) Q.AddIgnoredComponent(SoilCol.Get());
		if (Held != INDEX_NONE && World->Salvage[Held].Mesh) Q.AddIgnoredComponent(World->Salvage[Held].Mesh);
		CrossAim.Init(0.f, (NS + 1) * 9);
		for (int32 k = 0; k < 6; ++k)
		{
			const FQuat Turn(FVector(1, 0, 0), FMath::DegreesToRadians(k * 60.f));
			auto At = [&](const FVector2D& P, float Y) { return T.TransformPosition(FVector(PX, 0, PZ) + Turn.RotateVector(FVector(-P.X, Y, P.Y))); };
			// Depth of the ground below the axis, in the ship's own frame, under a point aft of the hinge (the lowest petal only).
			auto G = [&](float X, float Y) { const FVector W = T.TransformPosition(FVector(PX - X, Y, PZ - PR)); const float S = bEarth ? ChamberFloor : World->Surface(W); return S < -1e5f ? 1e5f : PZ - float(T.InverseTransformPosition(FVector(W.X, W.Y, S)).Z) - 4.f; };
			auto Blocked = [&](const FVector2D& P, float Wd)
			{
				for (const float s : { 0.f, -1.f, 1.f })
				{
					const FVector W = At(P, s * Wd);
					if (bEarth) { if (ChamberSd(W, 1.f) > -9.f) return true; continue; }
					if (k != 3)
					{
						const int32 Hw = World->HollowAt(W);
						if (Hw == INDEX_NONE ? W.Z < AOWEarthWorld::H(W.X, W.Y) + World->Dep(W.X, W.Y) + 6.f : W.Z < World->Hollows[Hw].Floor + 6.f) return true;
					}
					else if (World->Solid(W + FVector(0, 0, 60)) ) return true;
					if (GetWorld()->OverlapBlockingTestByChannel(W, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(7.f), Q)) return true;
				}
				return false;
			};
			// Straight out first. If that ends up inside something, the whole petal is laid out again at another angle.
			const float Straight = k == 3 ? FMath::Clamp(0.74f - FMath::DegreesToRadians(T.Rotator().Pitch), 0.25f, 1.25f) : k == 2 || k == 4 ? 0.70f : 0.92f;
			const float Side[] = { 0.f, -0.14f, 0.12f, -0.28f, -0.42f, -0.56f, -0.72f, -0.9f }, Down[] = { 0.f, 0.10f, 0.20f, 0.32f, 0.44f, -0.16f, -0.32f, -0.5f };
			const float* Turned = k == 3 ? Down : Side;
			int32 Best = 1 << 20; bool bBentBest = false;
			TArray<float> ThBest, CrBest;
			for (int32 Try = 0; Try < 8 && Best > 0; ++Try)
			{
				const float Phi0 = Straight + Turned[Try];
				TArray<float> Th; Th.SetNum(NS);
				FVector2D P(0, PR);
				float Last = Phi0; bool bBent = Try > 0 && k != 3; int32 Hits = 0; TArray<float> Cr; Cr.Init(0.f, (NS + 1) * 9);
				for (int32 i = 0; i < NS; ++i)
				{
					const float u1 = float(i + 1) / NS;
					const FVector2D D(PLen / NS, Prof(u1) - Prof(float(i) / NS));
					const float Base = FMath::Atan2(D.Y, D.X), Len = D.Size(), Wd = Prof(u1) * 0.46f;
					float Phi = Phi0;
					if (k == 3)
					{
						const float g = G(P.X, 0), gs = FMath::Atan2(G(P.X + 12.f, 0) - g, 12.f), h = g - P.Y;
						Phi = FMath::Clamp(gs + h * 0.045f, gs - 0.7f, FMath::Max(Phi0, gs));
					}
					Phi = FMath::Min(Phi, Last + 0.16f);   // what has bent away comes back gradually
					// Look a little ahead, so that it leans off in a curve and not in a kink; give way as far as shut, no further.
					const float Least = k == 3 ? -1.2f : Base;
					if (i > 2)
						for (int32 n = 0; n < 40 && Phi > Least; ++n)
						{
							const FVector2D Dir(FMath::Cos(Phi), FMath::Sin(Phi));
							if (!Blocked(P + Dir * Len, Wd) && !Blocked(P + Dir * 16.f, Wd)) break;
							Phi = FMath::Max(Least, Phi - 0.07f);
						}
					if (i > 2 && Blocked(P + FVector2D(FMath::Cos(Phi), FMath::Sin(Phi)) * Len, Wd)) ++Hits;
					bBent |= k != 3 && Phi < Phi0 - 0.1f;
					Last = Phi;
					Th[i] = i > 0 && i < Rigid ? Th[0] : Phi - Base;
					if (i == 0) { const float c0 = FMath::Cos(Th[0]), n0 = FMath::Sin(Th[0]); P = FVector2D(HX - HX * c0 + HY * n0, PR + HY - HX * n0 - HY * c0); }
					P += FVector2D(FMath::Cos(Th[i] + Base), FMath::Sin(Th[i] + Base)) * Len;
					if (k != 3) continue;
					const float C0 = G(P.X, 0), Lie = FMath::SmoothStep(0.f, 1.f, 1.f - FMath::Clamp(float(C0 - P.Y - 2.f) / 22.f, 0.f, 1.f));
					if (Lie > 0.f) for (int32 q = 0; q < 9; ++q) Cr[(i + 1) * 9 + q] = FMath::Clamp(G(P.X, (q - 4) * 20.f) - C0, -30.f, 30.f) * Lie;
				}
				// The lowest has also to come down to the ground.
				const int32 Cost = Hits * 10 + (k == 3 ? FMath::Clamp(int32((G(P.X, 0) - P.Y - 6.f) / 3.f), 0, 60) : 0);
				if (Cost < Best) { Best = Cost; ThBest = Th; CrBest = Cr; bBentBest = bBent; }
			}
			TArray<float>& Th = ThBest; const bool bBent = bBentBest;
			PetalHits += k == 3 ? 0 : Best / 10;
			if (k == 3) CrossAim = CrBest;
			PetalAim[k] = Th; PetalBent += bBent;
		}
	}
	const bool bSnap = RampA < 0.4f || RampCross.Num() != CrossAim.Num();   // still shut: nothing to see
	const float a = bSnap ? 1.f : 1.f - FMath::Exp(-7.f * Dt);
	for (int32 k = 0; k < 6; ++k) { if (PetalTh[k].Num() != NS) PetalTh[k] = PetalAim[k]; for (int32 i = 0; i < NS; ++i) PetalTh[k][i] = FMath::Lerp(PetalTh[k][i], PetalAim[k][i], a); }
	if (bSnap) RampCross = CrossAim;
	else for (int32 i = 0; i < CrossAim.Num(); ++i) RampCross[i] = FMath::Lerp(RampCross[i], CrossAim[i], a);
}

float AOWEarthship::RampFloor(const FVector& P) const
{
	if (RampA < 0.97f || PetalPath[3].Num() < 2) return -1e6f;
	const FTransform T = GetActorTransform();
	const FVector L = T.InverseTransformPosition(P);
	const float X = PX - L.X;
	if (X < -8.f || X > PetalPath[3].Last().X || FMath::Abs(L.Z - HingeZ) > 320.f) return -1e6f;
	for (int32 i = 1; i < PetalPath[3].Num(); ++i)
		if (PetalPath[3][i].X >= X)
		{
			const float u = float(i) / (PetalPath[3].Num() - 1);
			if (FMath::Abs(L.Y) > 0.52f * (4.5f + (PR - 4.5f) * FMath::Pow(FMath::Max(0.f, 1.f - u * u), 0.92f))) return -1e6f;
			return T.TransformPosition(FVector(L.X, L.Y, PZ - PetalPath[3][i].Y + 4.f)).Z;
		}
	return -1e6f;
}

// The petals as a person meets them: a strip along each, made anew when it has moved.
void AOWEarthship::PetalCols(float Dt)
{
	if (RampA < 1.f)
	{
		if (PetalWas.Num()) { PetalWas.Reset(); for (auto& P : PetalCol) P->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		return;
	}
	PetalColT -= Dt;
	if (PetalColT > 0.f && PetalWas.Num()) return;
	PetalColT = 0.12f;
	auto Prof = [](float u) { return 4.5f + (PR - 4.5f) * FMath::Pow(FMath::Max(0.f, 1.f - u * u), 0.92f); };
	TArray<FVector> Now;
	for (int32 j = 0; j < PetalPath[3].Num(); j += 4) for (int32 k = 0; k < 6; ++k) Now.Add(FVector(PetalPath[k][j], k != 3 ? 0.f : RampCross.Num() > j * 9 ? RampCross[j * 9] - RampCross[j * 9 + 8] : 0.f));
	bool bSame = PetalWas.Num() == Now.Num();
	for (int32 i = 0; bSame && i < Now.Num(); ++i) bSame = FVector::Dist(Now[i], PetalWas[i]) < 1.5f;
	if (bSame) return;
	PetalWas = Now;
	for (int32 k = 0; k < 6; ++k)
	{
		if (PetalCol.Num() <= k)
		{
			UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			P->SetMobility(EComponentMobility::Movable); P->bUseComplexAsSimpleCollision = true; P->SetupAttachment(RootComponent); P->RegisterComponent(); P->SetVisibility(false);
			P->SetCollisionProfileName(TEXT("BlockAllDynamic"));
			P->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase, 80.f));
			PetalCol.Add(P); Keep.Add(P);
		}
		TArray<FVector> V; TArray<int32> I;
		const FQuat Turn(FVector(1, 0, 0), FMath::DegreesToRadians(k * 60.f));
		constexpr int32 Wd = 9;
		for (int32 j = 0; j <= 48; j += 2)
		{
			const float u = j / 48.f, R0 = Prof(u);
			const FVector2D A = PetalPath[k][FMath::Max(0, j - 1)], B = PetalPath[k][FMath::Min(48, j + 1)], N = FVector2D(-(B - A).Y, (B - A).X).GetSafeNormal();
			for (int32 q = 0; q < Wd; ++q)
			{
				const float Ph = (q / float(Wd - 1) - 0.5f) * 1.04f, Fl = k == 3 ? FMath::SmoothStep(0.15f, 0.42f, u) : 0.f;
				const float Y = FMath::Lerp(FMath::Sin(Ph), Ph, Fl) * R0, In = 4.f + (1.f - FMath::Cos(Ph)) * R0 * (1.f - Fl);
				const FVector2D O = PetalPath[k][j] - N * In;
				FVector P(-O.X, Y, O.Y);
				if (k == 3 && RampCross.Num() == 49 * 9) { const float g = FMath::Clamp((-Y + 80.f) / 20.f, 0.f, 7.999f); const int32 gi = int32(g); P.Z += FMath::Lerp(RampCross[j * 9 + gi], RampCross[j * 9 + gi + 1], g - gi); }
				V.Add(FVector(PX, 0, PZ) + Turn.RotateVector(P));
			}
		}
		for (int32 j = 0; j < 24; ++j) for (int32 q = 0; q < Wd - 1; ++q) { const int32 a = j * Wd + q; for (const int32 x : { a, a + Wd, a + 1, a + 1, a + Wd, a + Wd + 1 }) I.Add(x); for (const int32 x : { a, a + 1, a + Wd, a + 1, a + Wd + 1, a + Wd }) I.Add(x); }
		PetalCol[k]->CreateMeshSection_LinearColor(0, V, I, {}, {}, {}, {}, true);
		PetalCol[k]->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
}

// Sand has no collision of its own: a patch of it round the worker does, remade as the worker moves or the sand does.
void AOWEarthship::GroundCol(float Dt)
{
	constexpr int32 N = 45; constexpr float St = 40.f;
	const FVector F = Man->Feet();
	SoilT -= Dt;
	const int32 Hw = World->HollowAt(F + FVector(0, 0, 120));
	const bool bFar = FVector2D::Distance(SoilAt, FVector2D(F)) > 340.f || Hw != SoilHollow;
	if (!bFar && SoilT > 0.f) return;
	SoilT = 0.25f;
	const FVector2D At = bFar ? FVector2D(FMath::GridSnap(F.X, double(St)), FMath::GridSnap(F.Y, double(St))) : SoilAt;
	TArray<float> Z; Z.SetNumUninitialized(N * N);
	float Off = 0.f;
	for (int32 y = 0; y < N; ++y) for (int32 x = 0; x < N; ++x)
	{
		const FVector P(At.X + (x - N / 2) * St, At.Y + (y - N / 2) * St, F.Z);
		float z = Hw == INDEX_NONE ? AOWEarthWorld::H(P.X, P.Y) + World->Dep(P.X, P.Y) : World->Hollows[Hw].Floor;
		Z[y * N + x] = z;
		if (!bFar && SoilZ.Num() == Z.Num()) Off = FMath::Max(Off, FMath::Abs(z - SoilZ[y * N + x]));
	}
	if (!bFar && Off < 2.f) return;
	if (!SoilCol)
	{
		SoilCol = NewObject<UProceduralMeshComponent>(World.Get(), NAME_None, RF_Transient);
		SoilCol->SetMobility(EComponentMobility::Movable); SoilCol->bUseComplexAsSimpleCollision = true; SoilCol->SetupAttachment(World->GetRootComponent()); SoilCol->RegisterComponent(); SoilCol->SetVisibility(false);
		SoilCol->SetCollisionProfileName(TEXT("BlockAllDynamic")); SoilCol->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	TArray<FVector> V; TArray<int32> I;
	for (int32 y = 0; y < N; ++y) for (int32 x = 0; x < N; ++x) V.Add(FVector(At.X + (x - N / 2) * St, At.Y + (y - N / 2) * St, Z[y * N + x]));
	for (int32 y = 0; y + 1 < N; ++y) for (int32 x = 0; x + 1 < N; ++x) { const int32 a = y * N + x; for (const int32 q : { a, a + N, a + 1, a + 1, a + N, a + N + 1 }) I.Add(q); }
	SoilZ = Z; SoilAt = At; SoilHollow = Hw;
	SoilCol->CreateMeshSection_LinearColor(0, V, I, {}, {}, {}, {}, true);
}

void AOWEarthship::PutCabin(FVector P, float Yaw, float Pitch)
{
	CabPos = P; CabYaw = Yaw; CabPitch = Pitch; MoveT = 1.f;
	if (Crew == ECrew::Foot) Crew = ECrew::Cabin;
	Man->Stand(GetActorTransform().TransformPosition(FVector(P.X, P.Y, FloorZ + 2.f)), GetActorRotation().Yaw + Yaw, GetActorUpVector());
}

void AOWEarthship::PutFoot(FVector P, float Yaw)
{
	Crew = ECrew::Foot; FootYaw = Yaw; FootPitch = -10.f; FootPos = P;
	const float S = World->Surface(P);
	Man->Stand(FVector(P.X, P.Y, FMath::Max(P.Z, double(S))), Yaw);
	SoilAt = FVector2D(1e9, 1e9); GroundCol(0.f);
}

FVector AOWEarthship::NearStone() const
{
	FVector Best = FVector::ZeroVector; double D = 1e18;
	for (const AOWEarthWorld::FStone& K : World->Stones) if (K.R > 75.f && K.R < 140.f && FVector::DistSquared(K.P, GetActorLocation()) < D) { D = FVector::DistSquared(K.P, GetActorLocation()); Best = K.P; }
	return Best;
}

void AOWEarthship::SpringNow() { Hop(); }

FString AOWEarthship::ManState() const
{
	const FVector F = Man->Feet(), L = GetActorTransform().InverseTransformPosition(F);
	const UPrimitiveComponent* B = Man->GetMovementBase();
	const UStaticMeshComponent* Sb = Cast<UStaticMeshComponent>(B);
	return FString::Printf(TEXT("feet (%.0f %.0f %.0f) local (%.0f %.0f %.0f) over ground %.0f mode %d base %s crouch %d climb %d ledge %.0f v %.0f petals bent %d inside %d"), F.X, F.Y, F.Z, L.X, L.Y, L.Z, F.Z - World->Surface(F), int32(Man->GetCharacterMovement()->MovementMode), B == SoilCol ? TEXT("sand") : Sb && Sb->GetStaticMesh() ? *Sb->GetStaticMesh()->GetName() : B ? TEXT("petal") : TEXT("none"), int32(Man->bIsCrouched), int32(Man->IsClimbing()), Man->IsOn() ? Man->Ledge() : 0.f, Man->GetVelocity().Size(), PetalBent, PetalHits);
}

bool AOWEarthship::UnderRamp() const
{
	if (RampA < 1.f || PetalPath[3].Num() < 49 || Crew != ECrew::Foot || Held != INDEX_NONE || Man->IsClimbing()) return false;
	const FVector Tip = GetActorTransform().TransformPosition(FVector(PX - PetalPath[3].Last().X, 0, PZ - PetalPath[3].Last().Y)), F = Man->Feet();
	return FVector::Dist2D(Tip, F) < 150.f && Tip.Z - F.Z > 32.f && Tip.Z - F.Z < 240.f;
}

void AOWEarthship::Hop()
{
	if (!UnderRamp()) { Man->Spring(Held == INDEX_NONE); return; }
	TArray<FVector> W;
	for (int32 j = 46; j >= 2; j -= 4) W.Add(FVector(PX - PetalPath[3][j].X, 0, PZ - PetalPath[3][j].Y + 5.f));
	W.Add(FVector(-606, 0, 134)); W.Add(FVector(-575, 0, FloorZ + 3.f)); W.Add(FVector(-540, 0, FloorZ + 3.f));
	Man->Scale(Body, W);
}

void AOWEarthship::SitDown(float Dt)
{
	Show(3);
	const FTransform T = GetActorTransform();
	MoveT = FMath::Min(1.f, MoveT + Dt / 0.8f);
	const float a = FMath::SmoothStep(0.f, 1.f, MoveT);
	const FVector P = FMath::Lerp(MoveFrom, SeatEye, a) + FVector(0, 0, FMath::Sin(a * PI) * 6.f);
	Cam->SetWorldLocationAndRotation(T.TransformPosition(P), T.GetRotation() * FRotator(FMath::Lerp(CabPitch, -4.f, a), CabYaw + FMath::FindDeltaAngleDegrees(CabYaw, 0.f) * a, 0).Quaternion());
	if (MoveT >= 1.f) { Crew = ECrew::Seat; LookYaw = T.Rotator().Yaw; LookPitch = -13.f; Synth.Knock = 0.1f; SetView(1); }
}

void AOWEarthship::OnFoot(float Dt)
{
	const FTransform T = GetActorTransform();
	if (!bManIn) GroundCol(Dt); else SoilAt = FVector2D(1e9, 1e9);
	// In or out is only where the feet are.
	const FVector L = T.InverseTransformPosition(Man->Feet());
	const float Rw = FVector2D(L.Y, L.Z + 90.f - 245.f).Size();
	const bool bIn = L.X < 420.f && L.X > (Crew == ECrew::Cabin ? -622.f : -606.f) && Rw < 135.f && L.Z > 100.f && L.Z < 300.f;
	if (bIn && Crew == ECrew::Foot) { Crew = ECrew::Cabin; CabYaw = T.InverseTransformVectorNoScale(FRotator(0, FootYaw, 0).Vector()).Rotation().Yaw; CabPitch = FootPitch; MoveT = 1.f; }
	else if (!bIn && Crew == ECrew::Cabin) { Crew = ECrew::Foot; FootYaw = T.TransformVectorNoScale(FRotator(0, CabYaw, 0).Vector()).Rotation().Yaw; FootPitch = CabPitch; MoveT = 1.f; }
	Show(3);
	// Inside there is only the ship: a dune or a rock it has settled into is outside its walls.
	const bool bPast = bIn || (HatchA > 0.97f && L.X > -650.f && L.X < -580.f && Rw < 120.f);
	if (bPast != bManIn) { bManIn = bPast; Man->GetCapsuleComponent()->IgnoreActorWhenMoving(World.Get(), bPast); }
	// Inside, and on the petal close by, the body stands square to the ship, however the ship lies: a person leans into it.
	const UPrimitiveComponent* Base = Man->GetMovementBase();
	const bool bPetal = Base && PetalCol.ContainsByPredicate([&](const auto& K) { return K == Base; });
	const bool bSill = Base && Base != SoilCol && Base->GetOwner() == this && L.X < -580.f && L.X > -680.f && Rw < 160.f;
	const float Own = bIn || bSill ? 1.f : bPetal ? 1.f - FMath::Clamp(float(-L.X - 650.f) / 130.f, 0.f, 1.f) : 0.f;
	Man->Upright(FMath::Lerp(FVector::UpVector, T.GetUnitAxis(EAxis::Z), Own).GetSafeNormal(), Dt);
	const FVector Fw = Facing(), Rt = FVector::CrossProduct(Man->Up(), Fw).GetSafeNormal();
	const float Yaw = Fw.Rotation().Yaw;
	FVector Mv = FVector::ZeroVector; bool bRun = false, bLow = bDebugCrouch;
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		auto Dn = [&](const FKey& K) { return PC->IsInputKeyDown(K) ? 1.f : 0.f; };
		Mv = (Fw * (Dn(EKeys::W) - Dn(EKeys::S)) + Rt * (Dn(EKeys::D) - Dn(EKeys::A))).GetClampedToMaxSize(1.f);
		bRun = PC->IsInputKeyDown(EKeys::LeftShift);
		bLow |= PC->IsInputKeyDown(EKeys::C) || PC->IsInputKeyDown(EKeys::LeftControl);
		if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) Hop();
	}
	if (!DebugWalk.IsZero()) Mv = bIn ? T.TransformVectorNoScale(DebugWalk) : DebugWalk;
	MoveT = FMath::Min(1.f, MoveT + Dt / 0.8f);
	if (MoveT < 1.f) Mv = FVector::ZeroVector;
	bLowNow = bLow;
	// In the ship there is nothing to stoop under but the door: a socket at head height is walked round.
	if (!bIn || L.X < -520.f) bLow |= Man->MustStoop(Mv);
	Man->Drive(Mv, Fw, (Held != INDEX_NONE ? (bRun ? 360.f : 245.f) : bRun ? 520.f : 290.f) * (bIn ? 0.65f : 1.f), bLow);
	// The walls of a hollow are not drawn as collision; and nobody falls through the world.
	if (!Man->IsClimbing())
	{
		const FVector F = Man->Feet(), Q = World->Push(F, 40.f, true);
		if (!bIn && FVector::DistSquared2D(F, Q) > 1.f) Man->SetActorLocation(Man->GetActorLocation() + FVector(Q.X - F.X, Q.Y - F.Y, 0), true);
		const float S = World->Surface(F + FVector(0, 0, 150));
		if (!bIn && S > -1e5f && F.Z < S - 90.f) Man->Stand(FVector(F.X, F.Y, S + 4.f), Yaw);
	}
	FootPos = Man->Feet(); CabPos = FVector(L.X, L.Y, 0);
	FootV = Man->GetVelocity(); CabV = T.InverseTransformVectorNoScale(FootV);
	const float Sp = FootV.Size2D();
	const bool bGround = Man->GetCharacterMovement()->IsMovingOnGround();
	const bool bSand = bGround && SoilCol && Man->GetMovementBase() == SoilCol && World->HollowAt(FootPos + FVector(0, 0, 120)) == INDEX_NONE;
	if (bGround) Step += Sp * Dt * 0.0165f;
	// a print every 38 cm, left and right by turns
	BootD = bSand ? BootD + Sp * Dt : 0.f;
	if (BootD > (bRun ? 62.f : 38.f)) { BootD = 0.f; BootS = -BootS; World->Boot(FootPos + FRotator(0, float(FootV.Rotation().Yaw), 0).RotateVector(FVector(0, BootS * 11, 0)), float(FootV.Rotation().Yaw) + BootS * 6.f, BootS, 7.5f); }
	if (bGround && Step - StepMark > PI)
	{
		StepMark = Step;
		const float Sd = FMath::Fmod(Step, 2 * PI) < PI ? 1.f : -1.f;
		if (bSand) { World->Dust(FootPos + FVector(0, 0, 8), FVector(0, 0, 12) - FootV * 0.12f, 34.f, 0.14f); }
		else if (!bIn) Synth.Knock = FMath::Max(Synth.Knock, 0.05f);
	}
	if (Man->LandedAt > 250.f) { Synth.Knock = 0.1f; if (bSand) { World->Stamp(FootPos, 24.f, 8.f); World->Dust(FootPos + FVector(0, 0, 8), FVector(0, 0, 20), 50.f, 0.25f); } }
	if (Man->LandedAt > 0.f) { StepUp = FMath::Min(26.f, Man->LandedAt * 0.04f); Man->LandedAt = 0.f; }
	StepUp *= FMath::Exp(-7.f * Dt);
	Reach = FMath::Max(0.f, Reach - Dt * 2.2f);
	Lean = FMath::FInterpTo(Lean, bIn ? 1.f : 0.f, Dt, 2.5f);
	CrewCamera();
}

// Asked for by the camera manager once everything has moved, so the eyes are never a frame behind the body.
void AOWEarthship::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	if ((Crew == ECrew::Cabin || Crew == ECrew::Foot) && Man && Man->IsOn()) CrewCamera();
	Super::CalcCamera(Dt, Out);
}

FVector AOWEarthship::Facing() const
{
	const FVector D = Crew == ECrew::Cabin ? GetActorTransform().TransformVectorNoScale(FRotator(0, CabYaw, 0).Vector()) : FRotator(0, FootYaw, 0).Vector();
	return FVector::VectorPlaneProject(D, Man->Up()).GetSafeNormal();
}

void AOWEarthship::CrewCamera()
{
	const bool bIn = Crew == ECrew::Cabin;
	const FTransform T = GetActorTransform();
	const FRotator Tl = T.Rotator();
	const float Yaw = bIn ? Tl.Yaw + CabYaw : FootYaw, Pitch = bIn ? CabPitch : FootPitch;
	const FVector Up = Man->Up(), Fw = Facing(), Rt = FVector::CrossProduct(Up, Fw).GetSafeNormal();
	if (!DebugCam.IsZero())
	{
		const FVector At = Man->GetActorLocation(), E = At + FRotator(0, DebugCam.Y, 0).Vector() * DebugCam.X + FVector(0, 0, DebugCam.Z);
		Cam->SetWorldLocationAndRotation(E, (At - E).Rotation());
		return;
	}
	const bool bGround = Man->GetCharacterMovement()->IsMovingOnGround();
	const float Sp = bGround ? FMath::Min(1.f, float(FootV.Size2D()) / 250.f) : 0.f;
	FVector E = Man->Eye() - Up * (StepUp + FMath::Sin(Reach * PI) * 34.f + FMath::Abs(FMath::Sin(Step)) * 3.0f * Sp) + Rt * (FMath::Sin(Step) * 1.4f * Sp);
	E += FVector(FMath::Sin(LifeT * 31.f), FMath::Sin(LifeT * 27.f), 0) * (bIn ? Jolt * 2.5f : 0.f);
	if (MoveT < 1.f) E = FMath::Lerp(T.TransformPosition(MoveFrom), E, FMath::SmoothStep(0.f, 1.f, MoveT));
	// The shoulders' swing is felt in the neck, a little.
	const float Sw = Bite * FMath::Sin(2 * PI * (DigAt - 0.12f)), Nod = Bite * FMath::Cos(4 * PI * (DigAt - 0.40f));
	const FQuat Look = FRotationMatrix::MakeFromZX(Up, Fw).ToQuat() * FRotator(Pitch - FMath::Sin(Reach * PI) * 10.f - 0.35f * Nod, 0.7f * Sw * (1.f - ThirdA), FMath::Sin(Step) * 0.35f * Sp + 0.35f * Sw * (1.f - ThirdA)).Quaternion();
	if (ThirdA > 0.f)
	{
		// Over the right shoulder, as far back as there is room.
		FCollisionQueryParams Q(SCENE_QUERY_STAT(MoleCam), false, Man); Q.AddIgnoredComponent(Man->GetCapsuleComponent());
		const FVector Piv = Man->Eye() - Fw * 11.f + Up * 8.f;
		FHitResult H;
		FVector Sh = Piv + Look.RotateVector(FVector(0, 42, 0));
		if (GetWorld()->SweepSingleByChannel(H, Piv, Sh, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(13.f), Q)) Sh = H.Location;
		const FVector Bk = Sh - Look.GetForwardVector() * 230.f;
		const float Room = GetWorld()->SweepSingleByChannel(H, Sh, Bk, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(13.f), Q) ? FMath::Max(12.f, H.Distance) : 230.f;
		ThirdD = Room < ThirdD ? Room : FMath::FInterpTo(ThirdD, Room, GetWorld()->GetDeltaSeconds(), 5.f);
		E = FMath::Lerp(E, Sh - Look.GetForwardVector() * ThirdD, FMath::SmoothStep(0.f, 1.f, ThirdA));
	}
	Cam->SetWorldLocationAndRotation(E, Look);
}

FString AOWEarthship::Prompt() const
{
	if (!World.IsValid()) return FString();
	if (Crew == ECrew::Seat) return Helm.IsNearlyZero(0.05) && FMath::Abs(Speed) < 1.f ? TEXT("E: get up") : TEXT("");
	if (Crew == ECrew::Cabin && MoveT < 1.f) return FString();
	const int32 It = ItemLookedAt();
	const FString Take = Held == INDEX_NONE && It != INDEX_NONE ? (World->Salvage[It].Sock >= 0 ? TEXT("E: unlock the ") : TEXT("E: pick up the ")) + World->Salvage[It].What.ToLower() : FString();
	const FString Put = Held != INDEX_NONE ? TEXT("E: put down the ") + World->Salvage[Held].What.ToLower() : FString();
	const TCHAR* Wh = bRampWant ? TEXT("E: turn the wheel, ramp up") : TEXT("E: turn the wheel, ramp down");
	if (Crew == ECrew::Cabin)
	{
		if (!Take.IsEmpty()) return Take;
		if (Held != INDEX_NONE && World->Salvage[Held].bModule) { bool bTaken; const int32 k = SocketLookedAt(bTaken); if (k != INDEX_NONE && !bTaken && SocketWall(k) == World->Salvage[Held].bWall) return TEXT("E: lock it in"); }
		const int32 i = Looking();
		if (i != INDEX_NONE) return Things[i].What == EThing::Wheel ? FString(Wh) : FString(Things[i].Prompt);
		return Put;
	}
	if (Crew != ECrew::Foot) return FString();
	if (AtOuterWheel()) return Wh;
	if (UnderRamp()) return TEXT("Space: climb up");
	return Held != INDEX_NONE ? (RampFloor(FootPos) > -1e5f ? FString() : Put) : Take;
}

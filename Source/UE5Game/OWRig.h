#pragma once

// Modular vehicle. A grid of 1 m parts; there are no vehicle types: mass, balance, buoyancy, power, thrust and grip all
// come from the parts, each of which feels the medium it is in (air, water, soil). Tab opens build mode.
// New parts: add a row to the table in OWRig.cpp (and its look in AddMesh).

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameModeBase.h"
#include "OWRig.generated.h"

class AOWRigWorld;
class UCameraComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class ERigPart : uint8 { Cabin, Frame, Armor, Engine, Cargo, Float, Ballast, Wheel, Drill, Propeller, Paddle, Thruster, Cannon, MachineGun, Sonar, Lamp, Num };

struct FRigPartDef
{
	const TCHAR* Name; const TCHAR* Help;
	float Mass, HP, Power;        // Power > 0 makes, < 0 uses (while working)
	float Displace;               // kg of water pushed aside when submerged
	FLinearColor Tint;
};

struct FRigCell
{
	ERigPart Type = ERigPart::Frame;
	FIntPoint G = FIntPoint::ZeroValue;   // grid cell, x forward, y up
	int32 Rot = 0;                        // 0 right, 1 up, 2 left, 3 down
	float HP = 1.f, Cool = 0.f, Work = 0.f, Spin = 0.f;
	bool bTouch = false;                  // wheel on ground / drill in soil / propeller in water
	USceneComponent* Root = nullptr; USceneComponent* Mover = nullptr;
	TArray<UStaticMeshComponent*> Meshes;
};

struct FRigShot { FVector2D P, V; float Life = 0.f, Dmg = 0.f; UStaticMeshComponent* Mesh = nullptr; };

UCLASS()
class UE5GAME_API AOWRig : public APawn
{
	GENERATED_BODY()
public:
	AOWRig();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	static const FRigPartDef& Def(ERigPart T);

	UFUNCTION(BlueprintCallable, Category = "Rig") void LoadPreset(int32 i);
	UFUNCTION(BlueprintCallable, Category = "Rig") bool Place(ERigPart T, int32 X, int32 Y, int32 Rot);
	UFUNCTION(BlueprintCallable, Category = "Rig") bool Remove(int32 X, int32 Y);
	UFUNCTION(BlueprintCallable, Category = "Rig") void SetBuild(bool b);
	UFUNCTION(BlueprintCallable, Category = "Rig") void Teleport(float X, float Z);
	UFUNCTION(BlueprintCallable, Category = "Rig") void Fire(FVector2D At);
	UFUNCTION(BlueprintCallable, Category = "Rig") void Ping();
	UFUNCTION(BlueprintCallable, Category = "Rig") void Hit(FVector2D At, float Damage);
	UFUNCTION(BlueprintCallable, Category = "Rig") FString Status() const;
	UFUNCTION(BlueprintCallable, Category = "Rig") bool SaveDesign() const;
	UFUNCTION(BlueprintCallable, Category = "Rig") bool LoadDesign();

	/** Test hooks: (throttle, up/down) and tilt while nobody is at the keyboard. */
	UPROPERTY(BlueprintReadWrite, Category = "Rig") FVector2D DebugMove = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Rig") float DebugTilt = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Rig") TMap<FString, int32> Cargo;

	bool IsBuilding() const { return bBuild; }
	TArray<FRigCell> Cells;
	ERigPart Pick = ERigPart::Frame;
	int32 PickRot = 0;
	FIntPoint Hover = FIntPoint(99, 99);
	FString Message; float MessageTime = 0.f;
	/** Totals for the readouts: mass, buoyancy / weight, power made / used. */
	float TotalMass = 0.f, Displaced = 0.f, PowerMade = 0.f, PowerUse = 0.f;
	int32 NumOf(ERigPart T) const;
	float CargoMax() const { return 10.f + 20.f * NumOf(ERigPart::Cargo); }
	int32 CargoUsed() const { int32 n = 0; for (const auto& C : Cargo) n += C.Value; return n; }

private:
	int32 Find(int32 X, int32 Y) const;
	bool CanPlace(ERigPart T, int32 X, int32 Y) const;
	void AddMesh(FRigCell& C);
	void Drop(int32 i);
	void Recalc();
	void BreakLoose();
	void Step(float Dt);
	void Input(float Dt);
	void BuildInput(class APlayerController* PC);
	void TickShots(float Dt);
	void Pose();
	FVector2D Rotate(const FVector2D& Q) const { const float C = FMath::Cos(A), S = FMath::Sin(A); return FVector2D(Q.X * C - Q.Y * S, Q.X * S + Q.Y * C); }
	FVector2D WorldOf(const FRigCell& C) const { return P + Rotate(FVector2D(C.G.X * 100.f, C.G.Y * 100.f) - Com); }
	FVector2D Facing(const FRigCell& C) const { const FVector2D D[] = { {1,0},{0,1},{-1,0},{0,-1} }; return Rotate(D[C.Rot & 3]); }
	UStaticMeshComponent* Mesh(USceneComponent* Parent, int32 Shape, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot = FRotator::ZeroRotator);
	void Say(const FString& S) { Message = S; MessageTime = 4.f; }

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Keep;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Ghost;
	TWeakObjectPtr<AOWRigWorld> World;
	TArray<FRigShot> Shots;
	FVector2D P = FVector2D(0, 400), V = FVector2D::ZeroVector, Com = FVector2D::ZeroVector, In = FVector2D::ZeroVector, Aim = FVector2D::ZeroVector;
	float A = 0.f, W = 0.f, Inertia = 1.f, Tilt = 0.f, Loose = 0.f, Fill = 0.f, PingR = -9999.f, ViewW = 2800.f, Eff = 1.f;
	bool bBuild = false, bFire = false;
};

UCLASS()
class UE5GAME_API AOWRigHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
	static FBox2D Slot(int32 i, float H) { const float S = FMath::Clamp((H - 190.f) / int32(ERigPart::Num), 22.f, 38.f); return FBox2D(FVector2D(14, 70 + i * S), FVector2D(250, 70 + i * S + S - 3)); }
};

UCLASS()
class UE5GAME_API AOWRigGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AOWRigGameMode();
};

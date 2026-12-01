#pragma once

// The mole: a burrowing ship. In soil it swims like a submarine (free up / down / sideways, side view, hull cut open),
// the crew walks its cabins, takes the helm, pumps and patches breaches; nobody can step out into the soil. It docks at
// Haven Station (walk around the base top-down) and breaks the surface anywhere there is room (top-down driving).

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWMole.generated.h"

class AOWSoil;
class AOWPixelSurvivor;
class APlayerController;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UAnimSequence;

UENUM(BlueprintType)
enum class EMoleMode : uint8 { Docked, Diving, Soil, Surfacing, Surface };

UCLASS()
class UE5GAME_API AOWMole : public AActor
{
	GENERATED_BODY()
public:
	AOWMole();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Called by the survivor every frame. True = the player is in the mole (it moves them). */
	bool PlayerTick(AOWPixelSurvivor* Who, APlayerController* PC, float Dt);
	/** F: whatever is in reach (helm, hatch, dock, base stations). */
	UFUNCTION(BlueprintCallable, Category = "Mole") void Use(AOWPixelSurvivor* Who);
	UFUNCTION(BlueprintCallable, Category = "Mole") void Dive();
	UFUNCTION(BlueprintCallable, Category = "Mole") void Ping();
	UFUNCTION(BlueprintCallable, Category = "Mole") void Breach(FVector2D At);
	UFUNCTION(BlueprintCallable, Category = "Mole") FString Status() const;
	bool SideView() const { return Crew.IsValid() && (Mode == EMoleMode::Soil || Mode == EMoleMode::Diving || Mode == EMoleMode::Surfacing); }
	bool HasCrew() const { return Crew.IsValid(); }
	bool AtHelm() const { return bHelm; }
	bool AtBase() const { return bInBase; }
	FVector BaseStart() const;

	/** Test hooks: steer (x, z) / walk (x) while there is nobody at the keyboard. */
	UPROPERTY(BlueprintReadWrite, Category = "Mole") FVector2D DebugMove = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Mole") bool bDebugRepair = false;
	UPROPERTY(BlueprintReadWrite, Category = "Mole") FVector2D CrewPos = FVector2D(330.f, 10.f);   // inside: x along the hull, z of the feet
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mole") EMoleMode Mode = EMoleMode::Docked;
	UPROPERTY(BlueprintReadWrite, Category = "Mole") TMap<FString, int32> Cargo;
	UPROPERTY(BlueprintReadWrite, Category = "Mole") int32 Credits = 0;

private:
	struct FRoom { FString Name; float X0, X1, Z0, Z1; float Fill = 0.f; UStaticMeshComponent* Mud = nullptr; };
	struct FBreach { int32 Room; FVector2D P; float Fix = 0.f; UStaticMeshComponent* Mark = nullptr; };
	UStaticMeshComponent* Part(UStaticMesh* M, const TCHAR* Tile, FLinearColor Tint, FVector Loc, FVector Scale, FRotator Rot = FRotator::ZeroRotator);
	void Build();
	void SwimTick(float Dt);
	void SurfaceTick(float Dt);
	void FloodTick(float Dt);
	void Board(AOWPixelSurvivor* Who, bool bToHelm);
	void Leave(FVector To);
	void PlayCrew(bool bWalk);
	int32 RoomAt(FVector2D P) const;
	void Say(const FString& S) { Note = S; NoteTime = 5.f; }
	void Station(int32 Which);
	FString MissionText(int32 i) const;

	TWeakObjectPtr<AOWSoil> Soil;
	TWeakObjectPtr<AOWPixelSurvivor> Crew;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shell;   // the near side: hidden in the side view
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Drills;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> IdleAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> WalkAnim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> PlayingAnim;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> Cube;
	TArray<FRoom> Rooms;
	TArray<FBreach> Breaches;
	FVector2D Vel = FVector2D::ZeroVector, In = FVector2D::ZeroVector;
	float Speed = 0.f, PingR = -9999.f, Spin = 0.f, NoteTime = 0.f, CrewYaw = 90.f, Knock = 0.f;
	bool bHelm = false, bInBase = true, bPinged = false;
	FString Note;
	int32 Mission = -1, NextMission = 0, EngineLv = 0, HullLv = 0, DrillLv = 0;
};

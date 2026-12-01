#pragma once

// The worker on foot: a stock UE character (capsule, CharacterMovement, Mannequin) that the earthship drives while its
// own pawn stays possessed. Walks, runs, jumps, crouches, vaults low things and climbs up on high ones, in the ship and out.

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OWMoleman.generated.h"

class UAnimSequence;
class USkeleton;

UCLASS()
class UE5GAME_API AOWMoleman : public ACharacter
{
	GENERATED_BODY()
public:
	AOWMoleman();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Walking direction (world, 0..1) and where the body faces. */
	void Drive(const FVector& Move, const FVector& Face, float Speed, bool bWantCrouch);
	/** Which way is up for the body: the sky outside, the ship's own up inside it. */
	void Upright(const FVector& Want, float Dt);
	FVector Up() const { return UpV; }
	/** Space: up on what is in front if there is something to climb, else a jump. */
	void Spring(bool bHands);
	/** Something overhead is in the way that a person bent double would pass under: bend, until it is behind. */
	bool MustStoop(const FVector& Move);
	/** Out of the seat (or put somewhere by a test): feet here. */
	void Stand(const FVector& Feet, float Yaw, const FVector& Up = FVector::UpVector);
	void Away();
	/** Hand over hand along points fixed to something (its own frame), feet first point to last. */
	void Scale(UPrimitiveComponent* On, const TArray<FVector>& Points);
	FVector Feet() const;
	FVector Eye() const;
	bool IsClimbing() const { return ClimbT >= 0.f || Way.Num() > 0; }
	bool IsOn() const { return bOn; }
	/** What Space would climb from here: its height, or 0. */
	float Ledge() const { FHitResult T; float H = 0.f; return FindLedge(T, H) ? H : 0.f; }
	/** Editor only: make a copied animation belong to another (identically boned) skeleton. */
	UFUNCTION(BlueprintCallable, Category = "Moleman") static void FitAnim(UAnimSequence* Anim, USkeleton* To);
	/** Digging: how much, where in the cycle (0..1; a hand goes in at 0.36 and 0.86), and where the eyes are. Seen by whoever
	    digs, the arms are drawn at the eyes; by anyone else, on the body. Both move together. */
	void Digging(float W, float At, float Pitch, const FTransform& Eyes, bool bFirst);
	float LandedAt = 0.f;   // how hard, until somebody has read it

protected:
	virtual void Landed(const FHitResult& Hit) override;

private:
	bool FindLedge(FHitResult& Top, float& Height) const;
	void Anims();
	UPROPERTY(Transient) TObjectPtr<class USkeletalMeshComponent> Arms;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DigFirst;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> DigThird;
	int32 HeadShown = -1, ArmsShown = -1;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> VaultA;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> HangA;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequence>> CrouchA;
	int32 CrouchNow = -1;
	TArray<FVector> Way;
	float WayLen = 0.f, WayAt = 0.f;
	float StoopT = 0.f;
	bool bOn = false, bPulled = false;
	FVector UpV = FVector::UpVector;
	void Pose(const FVector& Feet, const FVector& Face);
	float ClimbT = -1.f, ClimbLen = 0.5f, ClimbH = 0.f, EyeH = 156.f, HeadMix = 0.f;
	FVector ClimbA = FVector::ZeroVector, ClimbB = FVector::ZeroVector;
	TWeakObjectPtr<UPrimitiveComponent> ClimbBase;
};

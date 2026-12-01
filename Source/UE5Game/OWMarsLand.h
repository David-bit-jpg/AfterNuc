#pragma once

// Mars at its own size, to be walked on. Near a chosen place the planet is laid out on the plane that touches it there (x north, y east,
// z up, centimetres), curving away as it really does. One function gives the height of the ground; what is seen, stood on, pressed
// and dug all ask it, so nothing can stick through anything.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWMars.h"
#include "OWMarsLand.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class AOWEarthWorld;

struct FMarsLand
{
	static FMarsLand& Get();
	FMarsPyramid Hgt, Clr;
	bool bOk = false, bHome = true;
	double Lat = 0, Lon = 0, H0 = 0;      // radians; metres
	FVector U = FVector::UpVector, N = FVector::ForwardVector, E = FVector::RightVector;
	void Anchor(double LatDeg, double LonDeg, bool bIsHome);
	bool Begin();
	/** What lies at a place on the plane (cm): the way out from the planet's middle. */
	FVector Out(double X, double Y) const;
	struct FSpot { double Z = 0; float Sand = 0.f, Rock = 0.f, Slope = 0.f; };
	/** The ground: height (cm), how sandy, how stony. Wave: nothing finer than this many metres. */
	FSpot At(double X, double Y, double Wave = 0.5) const;
	float Z(double X, double Y) const { return float(At(X, Y).Z); }
	void Where(const FVector& P, double& LatDeg, double& LonDeg) const;
};

struct FLandTile
{
	FVector2D C = FVector2D::ZeroVector; double Size = 0; int32 Depth = 0, State = 0;
	double Low = 0, High = 0;
	TUniquePtr<FLandTile> Kid[4];
	struct FBuilt { TArray<FVector> V, N; TArray<FVector2D> UV; TArray<int32> T; TArray<FColor> Col, Nrm; FVector At; double Low = 0, High = 0; };
	TSharedPtr<FBuilt, ESPMode::ThreadSafe> Made;
	UProceduralMeshComponent* Mesh = nullptr;
	double Seen = 0, Born = 0;
};

UCLASS()
class UE5GAME_API AOWMarsLand : public AActor
{
	GENERATED_BODY()
public:
	AOWMarsLand();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	void Run(float Dt, const FVector& Eye, bool bUnder, float Day, AOWEarthWorld* W);
	/** Colours, layers and normals of a square of ground, for the tiles and for the fine patch. */
	static void Paint(double X0, double Y0, double Size, int32 Tex, TArray<FColor>& Col, TArray<FColor>& Nrm, TArray<double>* Z = nullptr);
	UMaterialInstanceDynamic* Skin(UObject* Outer, UTexture2D* Col, UTexture2D* Nrm) const;
	static UTexture2D* Picture(int32 W, int32 H, const TArray<FColor>& A, bool bSRGB);
	/** What the ship rolls over is broken and pushed under: nothing sticks through the hull. */
	void Crush(const FTransform& Ship, float Dt, AOWEarthWorld* W);
	UFUNCTION(BlueprintCallable, Category = "Mars") float GroundAt(float X, float Y) const { return FMarsLand::Get().Z(X, Y); }
	void Show(bool b);      // the stones of the surface: not seen from under it
	void Moved();      // the pressed window has moved: everything that looks at it is told
	UFUNCTION(BlueprintCallable, Category = "Mars") FString State() const;
	UFUNCTION(BlueprintCallable, Category = "Mars") void Go(float LatDeg, float LonDeg);   // the plane is laid somewhere else
	/** Hours (of 24) at this place; minutes of play a day takes; season. */
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float Hour = 7.7f;
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float DayMinutes = 48.f;
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float Ls = 60.f;
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float Storm = -1.f;      // below zero: by season
	FVector SunD = FVector(0.5, 0.2, 0.7);
	float SunUp = 1.f, Frost = 0.f, DustIn = 0.f;
	FLinearColor Fog = FLinearColor(0.3f, 0.2f, 0.13f);
	float FogThick = 0.014f;
	struct FStone { FVector P; float R; };
	TArray<FStone> Stones;

private:
	void Refine(FLandTile& T, int32& Budget);
	void Ask(FLandTile& T);
	bool Show(FLandTile& T);
	void Hide(FLandTile& T);
	void Forget(FLandTile& T);
	void Scatter(bool bAll);
	void Sky(float Dt, float Day, bool bUnder);
	void Blow(float Dt, AOWEarthWorld* W, bool bUnder);
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Motes;
	FVector Drift = FVector::ZeroVector;
	float Stream = 0.f, GustNow = 0.f;
	void Whirl(float Dt, AOWEarthWorld* W);
	TUniquePtr<FLandTile> Root;
	TSharedPtr<FThreadSafeCounter> Busy = MakeShared<FThreadSafeCounter>();
	FVector Eye = FVector::ZeroVector;
	double LifeT = 0;
	int32 Shown = 0, Waiting = 0, RockN = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ground;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Pool;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	struct FKind { FString Mesh; UInstancedStaticMeshComponent* C = nullptr; float R = 0.5f, H = 0.5f; };
	TArray<FKind> Kinds;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> KindC;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Stars;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarM;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Moons;
	FIntPoint Cell[3] = { FIntPoint(MAX_int32, 0), FIntPoint(MAX_int32, 0), FIntPoint(MAX_int32, 0) };
	struct FLot { TArray<TPair<int32, FTransform>> X; TArray<FStone> S; TArray<int32> At; };
	TArray<TArray<int32>> FreeAt;
	struct FLotJob { int32 K = 0; FIntPoint C; FLot Lot; FThreadSafeBool bDone = false; };
	TArray<TSharedPtr<FLotJob, ESPMode::ThreadSafe>> Jobs;
	TSet<FIntVector> Pending;
	TMap<FIntPoint, FLot> Lots[3];
	FIntPoint CellWas[3] = { FIntPoint(MAX_int32, 0), FIntPoint(MAX_int32, 0), FIntPoint(MAX_int32, 0) };
	struct FDevil { FVector P = FVector::ZeroVector; FVector2D V = FVector2D::ZeroVector; float Life = 0.f, Max = 1.f, R = 300.f, H = 4000.f, Due = 0.f; };
	FDevil Devil[3];
	bool bSky = false, bMore = false, bOnce = false;
	TArray<TWeakObjectPtr<class UDirectionalLightComponent>> Suns;
	TArray<TWeakObjectPtr<class USkyAtmosphereComponent>> Airs;
	float DustTold = -1.f;
	FVector ToldAt = FVector(1e9), ToldFocus = FVector(1e9);
	FVector2D ToldOrg = FVector2D(1e9, 1e9);
	float SlowT = 0.f;
	double LaidT = -10;
	TSet<FIntVector> Gone;
	TMap<FIntVector, float> Sunk;      // how far each stone has been driven in
	float CrushT = 0.f;
	static double CrushMs;
	static FIntVector Key(const FVector& P);
	UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> Post;
	float Bias0 = 0.15f;
};

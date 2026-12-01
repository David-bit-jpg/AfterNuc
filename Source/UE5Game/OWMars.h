#pragma once

// The whole of Mars as it really is: heights every 200 m and colours every 232 m over the entire sphere, read from disk as needed
// (Tools/mars_data.py) and built as a cube-sphere of pieces that divide as one comes nearer. Press M: the planet, turnable, its
// land blocks lit up under the pointer. One centimetre here is ten metres there.

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OWMars.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTexture2D;
class USkyLightComponent;
class UCanvas;
class APlayerController;
class IMappedFileHandle;
class IMappedFileRegion;

/** One data set cut into blocks of 256 x 256, each level half the one before. Any thread may read. */
struct FMarsPyramid
{
	struct FLevel { int32 W = 0, H = 0, BW = 0, BH = 0; TSharedPtr<IMappedFileHandle> File; TSharedPtr<IMappedFileRegion> Region; const uint8* P = nullptr; };
	TArray<FLevel> L;
	int32 Bytes = 2;
	bool Load(const FString& Name, int32 InBytes);
	const uint8* Texel(int32 Level, int64 X, int64 Y) const;
	/** Latitude and longitude in radians; metres. */
	float Height(int32 Level, double Lat, double Lon) const;
	FVector3f Colour(int32 Level, double Lat, double Lon) const;
	/** The level whose points are about this far apart (metres). */
	int32 LevelFor(double Metres, double Finest) const;
};

struct FMarsBlock { FString Name, Real, Own, Type, To; double Lat = 0, Lon = 0; int32 City = -1; FVector Dir = FVector::UpVector; };
struct FMarsCity { FString Name, Real, Own, Kind, Trade, Form, Why, Gangs; double Lat = 0, Lon = 0; float Depth = 0.f, Elev = 0.f; };
struct FMarsFlow { FString Name; int32 A = 0, B = 0, Km = 0, Min = 0, Deep = 0; TArray<FVector> Path; };
struct FMarsRoad { FString Way, Line; int32 A = 0, B = 0, Km = 0, Min = 0; };
struct FMarsBig { FString Name, What; FLinearColor C; };

/** A piece of the sphere. */
struct FMarsPiece
{
	int32 Face = 0, Depth = 0;
	FIntPoint At = FIntPoint::ZeroValue;
	FVector Mid = FVector::ZeroVector;
	double Size = 0;
	int32 State = 0;   // 0 nothing, 1 being made, 2 made, 3 shown
	TUniquePtr<FMarsPiece> Kid[4];
	struct FBuilt { TArray<FVector> V, N; TArray<FVector2D> UV; TArray<int32> T; TArray<FColor> Col, Nrm; FVector At; };
	TSharedPtr<FBuilt, ESPMode::ThreadSafe> Made;
	UProceduralMeshComponent* Mesh = nullptr;
	double Seen = 0;
};

UCLASS()
class UE5GAME_API AOWMars : public AActor
{
	GENERATED_BODY()
public:
	AOWMars();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void Tick(float Dt) override;
	virtual void CalcCamera(float Dt, struct FMinimalViewInfo& Out) override;

	static constexpr double Km = 100.0;          // centimetres here for a kilometre there
	static constexpr double Radius = 3389.5 * Km;
	static constexpr int32 N = 64;               // quads along a piece

	UFUNCTION(BlueprintCallable, Category = "Mars") void Open(bool b);
	UFUNCTION(BlueprintCallable, Category = "Mars") bool IsOpen() const { return bOpen; }
	UFUNCTION(BlueprintCallable, Category = "Mars") void Look(float Lat, float Lon, float AltKm, float TiltDeg = -1.f);
	UFUNCTION(BlueprintCallable, Category = "Mars") FString State() const;
	UFUNCTION(BlueprintCallable, Category = "Mars") void SetMode(int32 M) { Mode = M; }
	/** Test hook: where the pointer is (0..1 of the picture); below zero, the real one. */
	UPROPERTY(BlueprintReadWrite, Category = "Mars") FVector2D DebugMouse = FVector2D(-1, -1);
	UFUNCTION(BlueprintCallable, Category = "Mars") void Click();
	/** The ship's place, for the mark on the globe. */
	/** The season: how far the planet has gone round the sun (degrees, 0 = spring begins in the north); how many hours of play a year takes. */
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float Ls = 60.f;
	UPROPERTY(BlueprintReadWrite, Category = "Mars") float YearHours = 40.f;
	float Temp(double LatRad) const;   // kelvin, mean of the day
	float Dust() const;                // 0..1
	double ShipLat = -13.37, ShipLon = -60.74;
	void Draw(UCanvas* C, APlayerController* PC);
	float HeightAt(double Lat, double Lon, double Metres) const;   // metres

private:
	void LoadMap();
	void Drive(float Dt, APlayerController* PC);
	void Refine(FMarsPiece& P, int32& Budget);
	void Hide(FMarsPiece& P);
	void Ask(FMarsPiece& P);
	bool Show(FMarsPiece& P);
	void Forget(FMarsPiece& P);
	bool Hit(const FVector& O, const FVector& D, FVector& Out) const;
	int32 BlockAt(const FVector& Dir) const;
	void Space();
	void Things();
	void Stage(bool b);
	static FVector CubeDir(int32 Face, double U, double V);
	static void LatLon(const FVector& D, double& Lat, double& Lon);
	static FVector Dir(double Lat, double Lon);
	FVector Ground(const FVector& D, double Up = 0) const;

	FMarsPyramid Hgt, Clr;
	TArray<TUniquePtr<FMarsPiece>> Root;
	TArray<FMarsBlock> Blocks;
	TArray<FMarsCity> Cities;
	TArray<FMarsFlow> Flows;
	TArray<FMarsBig> Bigs, Gangs;
	TArray<FMarsRoad> Roads;
	static constexpr double DeepX = 60.0;       // how much too deep the depths are drawn
	bool bOnPanel = false, bSlide = false;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> RoadMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> DeepMesh;
	TArray<uint16> Prov;
	FIntPoint ProvSize = FIntPoint(8192, 4096);
	TSharedPtr<FThreadSafeCounter> Busy = MakeShared<FThreadSafeCounter>();
	bool bOpen = false, bReady = false, bTrue = false, bData = false;
	double Lat = -13, Lon = -60, Alt = 9000, Tilt = 0, Head = 0;          // what the camera looks at; kilometres; degrees
	double WLat = -13, WLon = -60, WAlt = 9000, WTilt = 0, WHead = 0;     // where it is going
	double VLat = 0, VLon = 0;
	FVector Eye = FVector::ZeroVector;
	FRotator EyeRot = FRotator::ZeroRotator;
	FVector2D WasMouse = FVector2D::ZeroVector, Pressed = FVector2D::ZeroVector;
	bool bDrag = false, bMoved = false;
	int32 Hover = -1, Sel = -1, Mode = 0, Shown = 0, Waiting = 0;
	float HoverA = 0.f, SunA = 0.f, LifeT = 0.f, Exag = 1.f, OpenA = 0.f;
	double Clock = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Globe;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Air;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Pool;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> AirMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SkyMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> FlowMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pins;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Moons;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ProvTex;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> OwnTex;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Sun;
	TArray<TPair<TWeakObjectPtr<USceneComponent>, bool>> Hidden;
	TArray<TPair<TWeakObjectPtr<class USkyLightComponent>, float>> Dimmed;
	TWeakObjectPtr<AActor> WasView;
};

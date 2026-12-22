#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "World/LyudFrontEnd.h"
#include "LyudSea.generated.h"

class ACharacter;
class APhysicsVolume;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UPostProcessComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture;
class UTexture2D;
class ULyudSeabedComponent;
namespace LyudWeather { class FWaveField; struct FCalmFootprint; }

/** The sea at one point: what a floating or swimming thing needs. */
USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FLyudSeaSample
{
	GENERATED_BODY()

	/** World Z of the water surface over the point, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Sea") float SurfaceZ = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Sea") FVector Normal = FVector::UpVector;
	/** Velocity of the water at the surface, cm/s (orbital motion of the waves). */
	UPROPERTY(BlueprintReadOnly, Category = "Sea") FVector Velocity = FVector::ZeroVector;
	/** Still-water depth to the bottom, cm (negative on land; large out at sea). */
	UPROPERTY(BlueprintReadOnly, Category = "Sea") float Depth = 0.f;
	/** How far the point is under the surface, cm (negative above it). */
	UPROPERTY(BlueprintReadOnly, Category = "Sea") float Immersion = 0.f;
	/** Is there sea here at all (not land, not the land side of the coast)? */
	UPROPERTY(BlueprintReadOnly, Category = "Sea") bool bIsSea = false;
};

/**
 * The Baltic sea: a real surface of waves grown by the wind (ULyudWindSubsystem's sea-state wind, a
 * fetch-limited spectrum of Gerstner wave trains in LyudWeather::FWaveField), drawn as single-layer
 * water (refraction, absorption and scattering of the cloudy green-brown Baltic, depth colour, foam
 * on the crests in a fresh wind and surf over the shallows), with a bottom that gets shallow toward the
 * beach where the waves shrink and break.
 *
 * The surface is a ring mesh built in code around the camera: fine near the eye, coarse toward the
 * horizon 30 km off, moved with the camera. Its material gets the same wave trains as the CPU through
 * a small float texture, so SampleSurface (buoyancy, swimmers, splashes) sees exactly the waves on
 * screen. The water depth comes from the ground (the landscape's heights, sampled once into a texture).
 *
 * In play a water physics volume covers the sea (from LandSideX out to sea, WaterVolumeDepth under sea
 * level up to it), so a character that falls in swims (MOVE_Swimming); IsSwimmable asks the same of a point.
 *
 * The tide (LyudTide, docs/tides.md) moves the water: the actor stands at the datum, high water of springs,
 * and SeaLevel() is the datum plus the tide now (never above it). The depth map holds the depth under the
 * datum; every depth the sea reports or draws is that plus the tide, so at low water the line walks out
 * across the flat and the waves shrink and break at its moving edge. lyud.TideOverride pins the level
 * (metres over the datum), lyud.TideSpeed runs the tide's clock faster.
 *
 * Under the surface a post process takes over (fog of the water's colour by distance, darker with
 * depth): the start of diving. The seabed and its life are ULyudSeabedComponent.
 *
 * Quality (lyud.Sea.Quality 0 phone .. 2 desktop; -1 = by platform) sets the mesh's density and the
 * number of wave trains. lyud.Sea 0 hides it all, for A/B benchmarks; lyud.Sea.Debug 1 prints the sea state.
 */
UCLASS()
class LYUDMILOVSK_API ALyudSea : public AActor
{
	GENERATED_BODY()

public:
	ALyudSea();
	virtual ~ALyudSea() override;

	/** The sea of a world (the first one), or null. */
	static ALyudSea* Get(const UObject* WorldContext);
	UFUNCTION(BlueprintPure, Category = "Sea", meta = (WorldContext = "WorldContext"))
	static ALyudSea* GetSea(const UObject* WorldContext) { return Get(WorldContext); }

	/** Single-layer water material with the wave code (unreal/scripts/make_sea_materials.py). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Look") TObjectPtr<UMaterialInterface> SeaMaterial;
	/** Post process material under the water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Look") TObjectPtr<UMaterialInterface> UnderwaterMaterial;

	/** Open water upwind, km: how big the wind can make the waves (the Baltic: tens of km). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Waves", meta = (ClampMin = "1")) float FetchKm = 60.f;
	/** How sharp the crests are (Gerstner choppiness, kept under folding). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Waves", meta = (ClampMin = "0", ClampMax = "1.2")) float Choppiness = 0.8f;
	/** Multiplies the wind the waves grow in (0 = a mirror calm, 2 = a storm sea in the same wind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Waves", meta = (ClampMin = "0")) float WindScale = 1.f;

	/** World X (cm) east of which there is no sea (the land side of the coast; X grows to the west). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Coast") float LandSideX = -1.0e9f;
	/** Depth beyond the ground's heights, m. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Coast") float OpenSeaDepthM = 25.f;
	/** Cell of the depth map read from the ground, m. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Coast", meta = (ClampMin = "1")) float DepthCellM = 4.f;
	/** Spawn a water physics volume over the sea in play, so characters swim in it (MOVE_Swimming). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Swimming") bool bWaterVolume = true;
	/** How deep the water volume reaches under sea level, cm, and its fluid friction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Swimming") float WaterVolumeDepth = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Swimming") float FluidFriction = 0.6f;
	/** A swimming player's eyes are kept at least this far over the waves, cm (0 = off; diving will lift it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Swimming") float SwimEyeClearance = 22.f;
	/** The player is diving (ULyudSwimComponent): the sea still holds them in its water but no longer lifts the eyes
	 *  over the waves. */
	void SetSwimmerDiving(bool bDiving) { bSwimmerDiving = bDiving; }
	bool IsSwimmerDiving() const { return bSwimmerDiving; }
	/** Shallower than this the player stands (walks out onto the beach), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Swimming") float SwimMinDepth = 120.f;
	/** How far the surface mesh reaches from the camera, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sea|Detail") float OuterRadius = 3.0e6f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sea") TObjectPtr<UStaticMeshComponent> Surface;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sea") TObjectPtr<UPostProcessComponent> Underwater;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sea") TObjectPtr<ULyudSeabedComponent> Seabed;

	/** The water at a world point (cm): surface height, slope and motion over it, depth, immersion. */
	UFUNCTION(BlueprintCallable, Category = "Sea") FLyudSeaSample SampleSurface(const FVector& Location) const;
	/** World Z of the surface over a point, cm. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float SurfaceZ(const FVector& Location) const { return SampleSurface(Location).SurfaceZ; }
	/** Still-water depth at a point now (with the tide), cm (negative on land and on the bare flat). */
	UFUNCTION(BlueprintCallable, Category = "Sea") float DepthAt(const FVector& Location) const;
	/** Depth at a point if the water stood at WaterZ (world cm), cm: e.g. LowWaterZ() for what is always under water. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float DepthAtLevel(const FVector& Location, float WaterZ) const;
	/** World Z of the still water now, cm: the datum plus the tide. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float SeaLevel() const { return DatumZ() + TideCm; }
	/** World Z of the datum (high water of springs, the map's SEA_Z): where the actor stands, cm. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float DatumZ() const { return GetActorLocation().Z; }
	/** The tide now: the water over the datum, cm (0 at spring high water, negative below). */
	UFUNCTION(BlueprintCallable, Category = "Sea") float TideOffsetCm() const { return TideCm; }
	/** The highest water there ever is (the datum), and the lowest of springs, world Z cm. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float HighWaterZ() const { return DatumZ() + FMath::Max(MeanOffsetNowCm, 0.f); }
	UFUNCTION(BlueprintCallable, Category = "Sea") float LowWaterZ() const;
	/** This tide's low water, world Z cm (neaps ~2 m, springs ~4.5 m under the datum). */
	UFUNCTION(BlueprintCallable, Category = "Sea") float TideLowZ() const { return DatumZ() + TideLowCm; }
	/** Where the sand is still wet: the highest the water stood in the last hour, world Z cm. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float WetLineZ() const { return DatumZ() + WetLineCm; }
	/** A slow offset of the mean sea level on top of the tide, cm (negative = lower: the winter's low water, set by
	 * ULyudWinterSubsystem; positive = a surge; 0 = none): SeaLevel = datum + offset + tide. The water eases to it over
	 * BlendSeconds (0 = at once; the first call after BeginPlay is at once too) and everything that follows the tide
	 * (SeaLevel, depths, the pools and wet line, the water volume, the ground's wet sand) follows it. The actor stays
	 * at the datum. Calling it every frame with the same value is cheap. */
	UFUNCTION(BlueprintCallable, Category = "Sea") void SetLevelOffset(float Cm, float BlendSeconds = 600.f);
	/** The mean-level offset the water stands at now and the one it is easing to, cm. */
	UFUNCTION(BlueprintPure, Category = "Sea") float GetLevelOffset() const { return MeanOffsetNowCm; }
	UFUNCTION(BlueprintPure, Category = "Sea") float GetLevelOffsetTarget() const { return MeanOffsetTargetCm; }
	/** The look the water's colour follows now (eased over minutes): x overcast 0..1, y storm 0..1, z cold season
	 * -1 summer .. 1 winter, w night 0..1. */
	UFUNCTION(BlueprintCallable, Category = "Sea") FLinearColor SeaLook() const { return LookNow; }
	/** 0 neaps .. 1 springs; is the water coming in? */
	UFUNCTION(BlueprintCallable, Category = "Sea") float TideSpring() const { return TideSpringK; }
	UFUNCTION(BlueprintCallable, Category = "Sea") bool IsTideRising() const { return bTideRising; }
	/** Significant wave height now, cm, and the wind the waves were grown in, m/s. */
	UFUNCTION(BlueprintCallable, Category = "Sea") float WaveHeight() const;
	UFUNCTION(BlueprintCallable, Category = "Sea") float SeaWindSpeed() const;
	UFUNCTION(BlueprintCallable, Category = "Sea") bool IsCameraUnderwater() const { return bCameraUnder; }
	/** The water's own light round a diver now (PP_LyudUnderwater's WaterColor: the weather, season and night on the
	 *  material's colour); set while the camera is under. The motes take it. */
	FLinearColor UnderFogColor() const { return UnderFog; }
	/** Is this point in the sea's water (under the wavy surface, over the bed, on the sea side)? */
	UFUNCTION(BlueprintCallable, Category = "Sea") bool IsSwimmable(const FVector& Location) const;
	/** World boxes the sea leaves out (ALyudAirlock: a dry room under the bed): no swimming and no underwater look in
	 *  them, the water volume's swimming kept off the body there. One box per owner; an empty box takes it away. */
	void SetDryZone(const UObject* Owner, const FBox& Box);
	bool IsInDryZone(const FVector& Location) const;
	/** While any owner holds it the sea leaves the player's body alone (a scripted climb through a hatch). */
	void SetPlayerScripted(const UObject* Owner, bool bScripted);
	/** The water physics volume over the sea in play (null outside play or with bWaterVolume off). */
	UFUNCTION(BlueprintCallable, Category = "Sea") APhysicsVolume* GetWaterVolume() const { return WaterVolume; }
	/** Is the ground's depth map read in yet? */
	UFUNCTION(BlueprintCallable, Category = "Sea") bool IsDepthReady() const { return DepthRow >= DepthH && DepthH > 0; }
	UFUNCTION(BlueprintCallable, Category = "Sea") FString GetDebugReport() const;
	/** World Z of the ground (the landscape) under a point, cm; bOk false where there is none. */
	float GroundZ(double X, double Y, bool& bOk) const;
	/** The wave clock (s, wrapped to the loop) the surface shows now. */
	double WaveClock() const;
	/**
	 * Carries the whole wave pattern over the sea at a velocity (m/s, world axes), as the water streams past a ship that
	 * stands still at the cruise stage (docs/ship.md): every train's phase is shifted on the CPU by -k (dir . drift) and
	 * sent in the same wave table, so the surface on screen and SampleSurface stay the same surface. Zero (the default)
	 * stops the carrying and keeps the pattern where it is; FLyudSeaSample::Velocity stays the waves' own (orbital).
	 * Nothing changes at all until this is first called with a non-zero velocity.
	 */
	void SetSurfaceDrift(const FVector2D& WaterVelocityMS) { DriftVel = WaterVelocityMS; }
	FVector2D GetSurfaceDrift() const { return DriftVel; }
	/** Stops the carrying and puts every phase back exactly as the wave field made it (the pattern jumps: call it
	 *  unseen, behind a fade). */
	void ResetSurfaceDrift();

	/**
	 * Holds the water at the datum whatever the tide and the mean-level offset say, while Owner lives and until it lets
	 * go (docs/ship.md "The sea at the hull": the cruise ship is a building that stands at the datum, and the tide would
	 * leave her hanging 4.5 m in the air). The whole sea is held, town and all: SeaLevel, the depths, the wet line, the
	 * water volume and the materials follow, as with lyud.TideOverride 0. BlendSeconds 0 = at once (behind a fade),
	 * else the level eases there at a constant rate. TrueTideOffsetCm() is the tide without the hold. One owner.
	 */
	void SetTideHold(const UObject* Owner, bool bHold, float BlendSeconds = 0.f);
	bool IsTideHeld() const { return TideHoldK > 0.f; }
	float TrueTideOffsetCm() const { return TrueTideCm; }
	/**
	 * A patch of sea kept calm: an oriented box (centre, yaw of its long axis, half sizes, world cm) inside which the
	 * waves keep only what leaves the surface within KeepCm of the level, relaxing to the open sea over EdgeCm outside
	 * it. For a hull that stands still in the water: the sea is not masked inside her, so the waves must not reach her
	 * lowest deck. The depth is not changed (no surf round her); the material (CalmA, CalmB: Lyud.Calm in
	 * tools/sea/sea_hlsl.py) and SampleSurface use the same numbers. One patch; HalfLenCm <= 0 takes it away.
	 */
	void SetCalmFootprint(const FVector2D& CentreCm, float YawDeg, float HalfLenCm, float HalfWidCm, float EdgeCm = 1000.f, float KeepCm = 15.f);
	void ClearCalmFootprint() { SetCalmFootprint(FVector2D::ZeroVector, 0.f, 0.f, 0.f); }
	/** How much of the waves is left at a point (1 = the open sea). */
	float CalmAt(const FVector& Location) const;
	/** Caps the sea state: the waves are grown in no more wind than gives this Hs (m; 0 = no cap). Applied at once to
	 *  the whole sea at the next wave update: set and lift it unseen (the cruise does, at the boarding fade). */
	void SetSeaStateCap(float MaxHsM);
	float GetSeaStateCap() const { return HsCapM; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

private:
	void ApplyQuality(int32 Quality);
	void BuildSurfaceMesh();
	void EnsureMaterial();
	void UpdateWaves(bool bForce);
	void UploadWaveTable();
	void StepDepthMap(int32 Budget);
	void UploadDepthMap();
	/** The hollows on the tidal flat that keep water when the ebb leaves them (PoolW). */
	void FindPools();
	/** Depth under the datum, m (the depth map). */
	float DepthAtM(double XM, double YM) const;
	/** Still-water depth now (with the tide), m. */
	float WaterDepthAtM(double XM, double YM) const { return DepthAtM(XM, YM) + TideCm * 0.01f; }
	/** The tide's level from the sky's clock (or the calendar), the override and speed cvars; moves the water volume. */
	void UpdateTide(float DeltaSeconds);
	bool ViewLocation(FVector& Out) const;

	TPimplPtr<LyudWeather::FWaveField> Field;
	/** SetSurfaceDrift: the velocity, the metres the pattern has been carried, the phases as the field made them. */
	FVector2D DriftVel = FVector2D::ZeroVector;
	double DriftX = 0.0, DriftY = 0.0;
	bool bDrifted = false;
	TArray<float> BasePhaseGeo, BasePhaseDetail;
	void KeepBasePhases();
	void WriteDriftPhases();
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SeaMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> UnderMID;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WaveTable;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> DepthTex;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SurfaceMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Collection;
	UPROPERTY(Transient) TObjectPtr<APhysicsVolume> WaterVolume;
	void SpawnWaterVolume();
	/** Holds a player in the sea in its water (the volume's flat top would let wave crests lift them out) and
	 * lifts them so the camera stays over the waves (eases up, snaps when far under). */
	void KeepSwimmerHeadUp(float DeltaSeconds);
	FString GetDebugReportCore() const;
	FString GetDebugReportTide() const;

	/** SetTideHold: who holds, 0..1 how far the water has been brought to the datum, the tide without the hold. */
	TWeakObjectPtr<const UObject> TideHolder;
	bool bTideHoldWanted = false;
	float TideHoldK = 0.f;
	float TideHoldBlend = 0.f;
	float TrueTideCm = 0.f;
	/** SetCalmFootprint, SetSeaStateCap. */
	TPimplPtr<LyudWeather::FCalmFootprint> Calm;
	float CalmKeepM = 0.15f;
	bool bCalmSent = false;
	/** The instance the patch was last sent to (a new one takes it again). */
	TWeakObjectPtr<UMaterialInstanceDynamic> CalmSentTo;
	void PushCalm();
	/** What EnsureMaterial last put on the surface's instance: with the same instance and inputs it sets nothing. */
	struct FMaterialSent
	{
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;
		const UTexture* WaveTable = nullptr;
		const UTexture* Depth = nullptr;
		float LandSideX = 0.f, OpenSeaDepthM = 0.f;
	} MaterialSent;
	/** The last SampleSurface of this frame (the camera's spot is asked by the sea, the seabed and the swim each frame;
	 *  a sample is six passes over up to 48 wave trains). Valid for the same frame, place and water level; the
	 *  field's changes (the tick's steps, PushCalm, ApplyQuality, UpdateWaves) let it go. */
	mutable FLyudSeaSample SampleMemo;
	mutable FVector SampleMemoAt = FVector::ZeroVector;
	mutable float SampleMemoSeaZ = 0.f;
	mutable uint64 SampleMemoFrame = MAX_uint64;
	/** (Not 0: GFrameCounter starts at 0, and a memo of a default sample would answer a first-frame ask at the origin.) */
	void ForgetSample() { SampleMemoFrame = MAX_uint64; }
	float HsCapM = 0.f;
	float HsCapWind = -1.f;

	float TideCm = 0.f;
	float TideLowCm = 0.f;
	float WetLineCm = 0.f;
	float TideSpringK = 0.f;
	bool bTideRising = false;
	/** Hours the tide's clock runs ahead of the sky's (lyud.TideSpeed). */
	double TideExtraHours = 0.0;
	float TideAge = 1e9f;
	float VolumeTideCm = 0.f;
	float MeanOffsetNowCm = 0.f;
	float MeanOffsetTargetCm = 0.f;
	float MeanOffsetRateCmS = 0.f;
	bool bMeanOffsetSet = false;
	/** The sea's look (SeaLook), eased toward the weather, sky and season. */
	FLinearColor LookNow = FLinearColor(0.f, 0.f, 0.f, 0.f);
	bool bLookSet = false;
	void UpdateLook(float DeltaSeconds);
	/** The underwater look from LookNow (UnderFog, UnderSun, UnderK); bOpen: open water (not under the bed). */
	void UpdateUnderLook(float LowSun, bool bOpen);
	FLinearColor UnderBaseColor = FLinearColor(0.15f, 0.25f, 0.23f, 1.f);
	FLinearColor UnderFog = FLinearColor(0.15f, 0.25f, 0.23f, 1.f);
	/** rgb the sun's colour on caustics and shafts, a the direct sun's share 0..1 */
	FLinearColor UnderSun = FLinearColor(1.f, 1.f, 1.f, 1.f);
	/** turbidity per m, shaft samples, caustic gain, the eye's adaptation */
	FLinearColor UnderK = FLinearColor(0.f, 0.f, 1.f, 0.35f);

	int32 AppliedQuality = -2;
	int32 Segments = 128;
	float MinStepCm = 25.f;
	double Clock = 0.0;
	float WaveAge = 1e9f;
	float AppliedWind = -1.f;
	FVector2D AppliedDir = FVector2D::ZeroVector;
	float AppliedFetch = -1.f, AppliedChop = -1.f;
	bool bCameraUnder = false;
	TWeakObjectPtr<class ALyudSky> Sky;
	TWeakObjectPtr<ACharacter> Swimmer;
	bool bHoldingSwimmer = false;
	bool bSwimmerDiving = false;
	TMap<TWeakObjectPtr<const UObject>, FBox> DryZones;
	TSet<TWeakObjectPtr<const UObject>> ScriptHolders;
	/** The body was kept out of the water volume (dry zone, script): give it back its volume on leaving. */
	bool bKeptDry = false;

	/** Depth map: still-water depth in m over a rectangle of the world (m), read row by row from the landscape. */
	TArray<float> Depth;
	/** Water a hollow on the flat keeps at low tide, m, per depth cell. */
	TArray<float> PoolW;
	int32 DepthW = 0, DepthH = 0, DepthRow = 0;
	/** The next cell of DepthRow to read (a slice may stop inside a row). */
	int32 DepthCol = 0;
	FVector2D DepthMin = FVector2D::ZeroVector;
	FVector2D DepthSize = FVector2D(1.0, 1.0);
	bool bDepthUploaded = false;
	bool bDepthStarted = false;
};

/**
 * Makes the body it is attached to float: a few points (offsets in the parent's space) each push up by
 * the water they displace and are dragged along by the water's motion. Attach to a simulating primitive.
 */
UCLASS(ClassGroup = (Lyudmilovsk), meta = (BlueprintSpawnableComponent))
class LYUDMILOVSK_API ULyudBuoyancyComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	ULyudBuoyancyComponent();

	/** Floating points in the body's local space, cm; each carries an equal share of the volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buoyancy") TArray<FVector> Points;
	/** Volume of water the whole body displaces when fully under, litres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buoyancy") float VolumeLitres = 100.f;
	/** Height over which a point goes from dry to fully under, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buoyancy") float PointHeight = 30.f;
	/** Drag against the water per point (linear, kg/s), and against the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buoyancy") float WaterDrag = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Buoyancy") float AirDrag = 0.2f;

	/** Share of the points under water last frame (0..1). */
	UFUNCTION(BlueprintCallable, Category = "Buoyancy") float GetSubmerged() const { return Submerged; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	float Submerged = 0.f;
};

/**
 * Puts an ALyudSea into a game world that still has the old flat sea plane (a mesh with M_BalticSea,
 * from import_sky.py before the sea had its own actor): hides the plane and spawns the sea at its level,
 * with the land side at the plane's eastern edge. lyud.Sea.ReplacePlane 0 keeps the old plane.
 */
UCLASS()
class LYUDMILOVSK_API ULyudSeaSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
};

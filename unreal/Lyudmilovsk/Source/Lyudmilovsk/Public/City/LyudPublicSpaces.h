#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "LyudSave.h"
#include "World/LyudFrontEnd.h"
#include "LyudPublicSpaces.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;
class AProceduralForest;
class AProceduralPlant;
class ALyudFairRides;
class ALyudFountain;
class FJsonObject;

/**
 * Lyudmilovsk's public spaces (docs/city/public_spaces.md): the promenade's paving and furniture, the beach's umbrellas
 * and loungers, Sun Square with its fountain's stone and the stage, the seaside park with its pond and playground,
 * the fair's stalls and carousel, the pier's railings and the old stair up to the club. Built at play start from
 * Content/City/public_spaces.json (tools/public_spaces.py, from the town plan), never saved in the level.
 *
 * Everything is instanced kit meshes made in code (Private/City/CityKit.*) with one vertex-coloured material, built
 * once; nothing is updated per frame. Lamps: the glass glows at night (one parameter on the lamps' material) and a
 * pool of a few shadowless point lights follows the camera from lamp to lamp, so the lit lamps near you light the
 * ground without a light per lamp. The beach's umbrellas and loungers are out from June to August.
 *
 * Tagged NoTree / NoGrass so the forests and the grass leave the paving bare.
 * Console: lyud.City.PublicSpaces 0 (at the next start), lyud.City.StreetLights N (pool size, 0 = none),
 *          lyud.City.Night -1 by the sun / 0 day / 1 night, lyud.City.Summer -1 by the date / 0 / 1.
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudPublicSpaces : public AActor
{
	GENERATED_BODY()

public:
	ALyudPublicSpaces();

	/** Builds everything from the layout; false if there is none. */
	bool Build(const TSharedPtr<FJsonObject>& Doc);

	UFUNCTION(BlueprintCallable, Category = "City") bool IsNight() const { return bNight; }
	UFUNCTION(BlueprintCallable, Category = "City") bool IsSummer() const { return bSummer; }
	/** The nearest street lamp lit now (they are lit at night) from a point, cm; -1 by day or with none. */
	float NearestLitLampCm(const FVector& From) const;
	UFUNCTION(BlueprintCallable, Category = "City") FString DebugReport() const;
	/** Instances of a prop kind (tests). */
	UFUNCTION(BlueprintCallable, Category = "City") int32 CountProps(const FString& Kind) const;
	/** What a block of the paving is made of (its skin: "deck" the promenade's slabs, "square", "granite", "gravel",
	 *  "basin", "rubber", "boards") from a hit on the blocks' collision (the hit's Item is the block); NAME_None for any
	 *  other component. The soundscape's footsteps (ULyudSoundscapeSubsystem::BuiltGroundOf). */
	FName GetBlockSkin(const UPrimitiveComponent* Comp, int32 Item) const;

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FGroup
	{
		FString Kind;
		bool bSummer = false;
		bool bGlow = false;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Comp;      // held by Comps (UPROPERTY)
	};
	TArray<FGroup> Groups;
	/** The blocks' collision (one instance a block, in the layout's order) and each block's skin (GetBlockSkin). */
	TWeakObjectPtr<UInstancedStaticMeshComponent> BlocksColl;
	TArray<FName> BlockSkins;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Comps;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowMid;
	/** The far lamps' fake pools of light on the paving (M_City_LampPool, additive quads; faded out near the camera,
	 *  where the pooled lights do the work; docs/city_night.md). Null without the material. */
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FakePools;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FakePoolMid;
	bool bFakePoolsWanted = true;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PropMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Pool;
	/** The hi3d props' instanced sets (Content/City/hi3d_props.json), hidden by lyud.City.Hi3d 0 for A/B. */
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Hi3dSets;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PondWater;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PondIce;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Cascade;
	UPROPERTY(Transient) TArray<TObjectPtr<class ALyudFountain>> Fountains;
	TArray<TPair<float, int32>> NearLamps;
	/** The lamp (an index into LampHeads) each pooled light shows, INDEX_NONE when free: lamps keep their light. */
	TArray<int32> PoolLamp;
	/** Scratch for UpdatePool, one per lamp: 1 wanted and not lit yet, 2 lit by the light it had. Zero between calls. */
	TArray<uint8> LampWant;
	/** lyud.City.StreetLights at the last pool update: a change re-picks the lamps even with the camera still. */
	int32 PoolUse = -1;
	TWeakObjectPtr<AProceduralForest> Forest;
	TWeakObjectPtr<ALyudFairRides> Rides;
	TArray<TWeakObjectPtr<AProceduralPlant>> Plants;
	struct FPendingPlant { FName Species; int32 Seed = 0; float Age = 1.f; FTransform Xf; int32 Index = 0; };
	TArray<FPendingPlant> PendingPlants;
	/** Save records of town plants not spawned yet (they spawn near the camera, after a load is applied): applied when
	 *  each one spawns, and written into later saves meanwhile so they are not lost. */
	TMap<FName, FLyudSaveRecord> PlantRecords;
	void SpawnPendingPlants();

	TArray<FVector> LampHeads;
	TArray<FName> LampKinds;
	bool bHi3dShown = true;
	bool bShown = true, bNight = false, bNightKnown = false, bSummer = false, bSummerKnown = false, bIce = false, bIceKnown = false;
	float Glow = 0.f, CheckTimer = 0.f, PoolTimer = 0.f;
	FVector LastPoolCam = FVector(1e9);

	UInstancedStaticMeshComponent* MakeIsm(UStaticMesh* Mesh, const FString& Name, bool bCollide, UMaterialInterface* Mat, float CullCm);
	UStaticMeshComponent* MakePart(UStaticMesh* Mesh, const FString& Name, bool bCollide, UMaterialInterface* Mat, float CullCm, const FTransform& Xf);
	void UpdateNight(bool bForce);
	void UpdateSeason(bool bForce);
	void UpdatePool();
	static float LampBaseIntensity(FName Kind);
};

/**
 * The fair's rides (docs/city/public_spaces.md): the carousel's rotor and a small Ferris wheel whose gondolas hang upright.
 * They run on the fair's hours (every day 10-21 in June-August, Sat-Sun 10-19 otherwise; lyud.City.Rides -1 by the clock,
 * 0 stopped, 1 running): a ride of ~2.5 min, ~1.5 min standing for boarding. Only the transforms move (no mesh rebuilds);
 * the turning parts are out of Lumen's GI and distance fields and cast no shadow; the actor ticks every frame only while
 * something moves within 350 m of the camera (farther off it keeps time twice a second and poses nothing).
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudFairRides : public AActor
{
	GENERATED_BODY()

public:
	ALyudFairRides();
	/** Kind "carousel" or "wheel" at a place (cm) and yaw. The rotors (with their bulbs) get GlowMat (the street lamps' MID,
	 *  glowing at night); the gondolas get Mat. */
	void AddRide(const FString& Kind, const FVector& At, float Yaw, UMaterialInterface* Mat, UMaterialInterface* GlowMat);
	UFUNCTION(BlueprintCallable, Category = "City") bool IsRunning() const { return Speed > 0.01f; }
	UFUNCTION(BlueprintCallable, Category = "City") FString DebugReport() const;
	virtual void Tick(float DeltaSeconds) override;

	// --- riding them (docs/weekend_fair.md; ULyudFunfairSubsystem seats the hero, the people's life its residents) ---------------
	/** The ride of a kind ("carousel", "wheel"), or -1. */
	int32 RideIndex(const FString& Kind) const;
	/** Its go by the game's clock (Private/City/FunfairModel.h): Run seconds turning Turns whole turns with ramps of Ramp, Stand
	 *  seconds at rest, shifted by Offset; the same numbers as the town's activities.json "cycle" (Content/City/funfair.json). */
	void SetCycle(int32 Ride, double Run, double Stand, double Offset, double Turns, double Ramp);
	/** A seat's place now: world cm on the seat's top, X the way the sitter faces, Z up. The carousel's seats 0..7 round the
	 *  deck; the wheel's 0..3 in the gondola that stands at the platform between goes (two benches facing each other). */
	bool SeatTransform(int32 Ride, int32 Seat, FTransform& Out) const;
	/** Does it stand for boarding now (it does all the time while the rides are shut), seconds till it next stands, seconds of
	 *  this stand left, and are the rides open (their hours; ULyudStreetLife's fair_rides). */
	bool RideStands(int32 Ride) const;
	double RideUntilStand(int32 Ride) const;
	double RideStandLeft(int32 Ride) const;
	bool RidesOpen() const { return bOpen; }
	/** The hero's seat: a frame kept on Seat while he rides (AHeroCharacter::SitOn's base); Seat -1 lets it go. */
	USceneComponent* HoldHeroSeat(int32 Ride, int32 Seat, float SeatCm);

private:
	struct FRide
	{
		bool bWheel = false;
		FVector Hub = FVector::ZeroVector;     // the carousel's foot / the wheel's axle, world cm
		float Yaw = 0.f, Radius = 0.f;
		double Angle = 0.0, V = 0.0;           // degrees within the go (0 at rest), deg/s
		// its go by the game's clock (SetCycle; the defaults are funfair.json's)
		double Run = 150.0, Stand = 90.0, Offset = 0.0, Turns = 10.0, Ramp = 8.0;
		/** Turning this go: taken from the rides' hours only while it stands, so a go begun is finished. */
		bool bGo = false;
		TWeakObjectPtr<USceneComponent> HeroSeat;
		int32 HeroSeatNo = -1;
		float HeroSeatCm = 45.f;
		TWeakObjectPtr<UStaticMeshComponent> Rotor;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Gondolas;
		int32 NumGondolas = 0;
	};
	TArray<FRide> Rides;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Parts;
	float Speed = 0.f;          // 0..1 of full speed
	bool bOpenKnown = false, bOpen = false;
	float OpenCheck = 0.f;
	/** The camera is within sight of the rides (checked with the hours): far away the angles still run, nothing is posed. */
	bool bNear = true;

	bool OpenNow() const;
	void Pose(FRide& R);
	/** The game's clock as the people's life counts it: seconds since the calendar's first day. */
	double ClockSeconds() const;
};

/** One public place people use: a bench, the fountain's rim, a railing, a stall's counter, a crowd's square. */
USTRUCT(BlueprintType)
struct FLyudPublicSpot
{
	GENERATED_BODY()

	/** Stable id: the town plan's (S-FOUNTAIN, S-BENCH-P07...) or the layout's own (S-BENCH-SQ03, S-FAIR-STALL12...). */
	UPROPERTY(BlueprintReadOnly, Category = "City") FName Id;
	/** bench, fountain, promenade, beach, fair, square, park, pond, playground, pier, stage, sunrise_point... */
	UPROPERTY(BlueprintReadOnly, Category = "City") FName Kind;
	/** A finer kind: rail, kerb, stroll, crowd, towel, loungers, customers, audience, parents... (may be none). */
	UPROPERTY(BlueprintReadOnly, Category = "City") FName Sub;
	/** World cm, and the way it faces (a bench: where its sitters look). */
	UPROPERTY(BlueprintReadOnly, Category = "City") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "City") FRotator Rotation = FRotator::ZeroRotator;
	/** How many people it takes. */
	UPROPERTY(BlueprintReadOnly, Category = "City") int32 Capacity = 1;
	/** Seat points (world cm; Rotation of each: the way the sitter faces); empty: stand anywhere about Location. */
	UPROPERTY(BlueprintReadOnly, Category = "City") TArray<FTransform> Seats;
	/** Seat heights over the ground, cm, per seat. */
	UPROPERTY(BlueprintReadOnly, Category = "City") TArray<float> SeatHeights;
	/** What each seat is: bench (sit at its height), stand, sit_ground, lie. */
	UPROPERTY(BlueprintReadOnly, Category = "City") TArray<FName> SeatKinds;
	/** A stroll line (world cm) for walks: the promenade, the park's loop, round the pond. */
	UPROPERTY(BlueprintReadOnly, Category = "City") TArray<FVector> Path;
	/** Only in summer (beach loungers, towels). */
	UPROPERTY(BlueprintReadOnly, Category = "City") bool bSummerOnly = false;
	/** Who sits where: per seat, or per place when there are no seats (Capacity entries). */
	TArray<TWeakObjectPtr<UObject>> Taken;
};

/**
 * The town's public spots for the town life and the holidays (docs/city/public_spaces.md "Spots API"): read from
 * Content/City/public_spaces.json (the same list as PeopleData/town_plan.json "spots"), with seat reservations.
 * Also builds the public spaces (ALyudPublicSpaces) when the outdoor map starts.
 *
 *   ULyudPublicSpotsSubsystem* S = ULyudPublicSpotsSubsystem::Get(this);
 *   FName Bench = S->FindNearestFree("bench", MyLocation, 5000.f);
 *   int32 Seat = S->Reserve(Bench, this);           // -1: full
 *   FTransform Where = S->GetSeat(Bench, Seat);      // walk there, sit facing its rotation
 *   S->Release(Bench, this);
 */
UCLASS()
class LYUDMILOVSK_API ULyudPublicSpotsSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	static ULyudPublicSpotsSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Every spot of a kind (None: all). */
	UFUNCTION(BlueprintCallable, Category = "City") TArray<FLyudPublicSpot> GetSpots(FName Kind) const;
	UFUNCTION(BlueprintCallable, Category = "City") bool GetSpot(FName Id, FLyudPublicSpot& Out) const;
	/** The nearest spot of a kind (and Sub, if given) with a free place within MaxDistCm; None if none. */
	UFUNCTION(BlueprintCallable, Category = "City") FName FindNearestFree(FName Kind, FVector From, float MaxDistCm = 1e7f, FName Sub = NAME_None) const;
	/** Takes a place for Who (a seat index, or a place number on seatless spots); -1 if full or unknown. Again for the same Who: its place. */
	UFUNCTION(BlueprintCallable, Category = "City") int32 Reserve(FName Id, UObject* Who);
	/** Gives Who's place back (any place it holds on that spot). */
	UFUNCTION(BlueprintCallable, Category = "City") void Release(FName Id, UObject* Who);
	/** Gives back every place Who holds anywhere (a person going home). */
	UFUNCTION(BlueprintCallable, Category = "City") void ReleaseAll(UObject* Who);
	/** Where a reserved place is: the seat's transform, or a point spread round the spot for seatless spots. */
	UFUNCTION(BlueprintCallable, Category = "City") FTransform GetSeat(FName Id, int32 Place) const;
	UFUNCTION(BlueprintCallable, Category = "City") int32 FreePlaces(FName Id) const;
	UFUNCTION(BlueprintCallable, Category = "City") int32 NumSpots() const { return Spots.Num(); }
	UFUNCTION(BlueprintCallable, Category = "City") ALyudPublicSpaces* GetSpaces() const { return Spaces.Get(); }

private:
	TArray<FLyudPublicSpot> Spots;
	TMap<FName, int32> ById;
	TSharedPtr<FJsonObject> Doc;
	TWeakObjectPtr<ALyudPublicSpaces> Spaces;
};

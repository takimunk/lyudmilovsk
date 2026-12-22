#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudFestivalTown.generated.h"

class AProceduralForest;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

/**
 * The whole town dressed for a holiday (festivals.json decor kind "street_bunting", docs/festivals.md): strings of
 * pennants zigzag across every lane at the foot of the terrace walls, from each street lamp's head to the wall's parapet
 * and on to the next lamp, swag along the promenade's arcade and cross between neighbouring houses. Read from
 * Content/City/city_plan.json (lamps, walls, plots), built once in code in chunks along the coast (each culls on its
 * own); the pennants move in the vertex shader with the day's wind (M_FestivalCloth), nothing ticks.
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudStreetBunting : public AActor
{
	GENERATED_BODY()

public:
	ALyudStreetBunting();
	/** Builds the town's strings (a few ms per chunk, all at once: called the evening before, out of sight). */
	void Build(uint32 Seed);
	int32 NumStrings() const { return Strings; }
	int32 NumPennants() const { return Pennants; }

private:
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClothMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RopeMat;
	int32 Strings = 0, Pennants = 0;
};

/**
 * Kites over the beach (the show "kites": the Big Sun day's afternoon, the kite day): a dozen diamonds, boxes and deltas
 * on their lines, standing downwind of the people who fly them, climbing in the gusts and sagging in a lull, their tails
 * streaming (M_FestivalCloth). Each kite is one movable component and a line, moved every frame near the camera and
 * twice a second far from it; no shadows, no collision, out of Lumen.
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudKites : public AActor
{
	GENERATED_BODY()

public:
	ALyudKites();
	/** Flown from round At (the beach, cm) till EndsAt (calendar seconds); SeaDir: out to sea. */
	void Setup(const FVector& At, const FVector& InSeaDir, float Radius, double InEndsAt);
	/** No more flying: the kites come down and the actor goes. */
	void StopShow() { EndsAt = 0.0; }
	virtual void Tick(float DeltaTime) override;
	int32 NumKites() const { return Kites.Num(); }

private:
	struct FKite
	{
		FVector Hand = FVector::ZeroVector;     // where its flier stands
		float Line = 4000.f;                    // cm of line out
		float Phase = 0.f, Up = 0.f;            // how far up it is, 0 on the sand .. 1 flying
		FVector At = FVector::ZeroVector;
	};
	TArray<FKite> Kites;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Bodies;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Lines;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> LineMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClothMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LineMat;
	double EndsAt = 0.0;
	float Clock = 0.f;
	/** The player's camera, found once (asked every tick for the far/near tick rate). */
	TWeakObjectPtr<class APlayerCameraManager> PlayerCam;
	FVector SeaDir = FVector(1.0, 0.0, 0.0);
};

/**
 * Poplar fluff (docs/festivals.md "Poplar fluff"): from the end of May to the end of June the town's poplars shed their
 * down, and on a dry day with a little wind the air is full of it: thickest by the poplars, a few tufts anywhere in town,
 * none in the rain. One mesh of tufts lives in a 32 m box round the camera and drifts with the wind's own drift in its
 * material (M_PoplarFluff); this subsystem only works out how much there is (every half second) and keeps the box on the
 * camera; the tufts drift with the local wind at the camera (GetLocalWind: hanging in a house's lee, hurried through a
 * gap), its drift integrated here. It also plants the town's own black poplars (Content/City/poplars.json,
 * tools/town_poplars.py) through the procedural plant system, as one forest of hand-placed trees.
 * What has fallen lies in drifts along the lanes' kerbs and at the walls' feet (Content/City/fluff_drifts.json,
 * tools/town_fluff.py): clumps laid on the lines within ~55 m of the camera (one instanced mesh, laid again only when
 * the camera has gone ~6 m, and then only the blocks of a line that came within reach or left it are written, a few
 * a frame, into a fixed pool of instances: never a rebuild; how much shows is the material's, from how much has fallen and not been rained flat).
 * Console: lyud.Fluff 0 off; lyud.Fluff.Amount 0..1 forces the amount (negative: the season's); lyud.Fluff.Lying
 * (scalability: 0 at Low) how many drifts are laid; lyud.Fluff.LyingAmount forces how much lies; lyud.Fluff.Report.
 */
UCLASS()
class LYUDMILOVSK_API ULyudPoplarFluffSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudPoplarFluffSubsystem* Get(const UObject* WorldContext);

	/** How much fluff is in the air round the camera now, 0..1. */
	UFUNCTION(BlueprintPure, Category = "Fluff") float GetAmount() const { return Amount; }
	/** The season alone, 0..1, for a day of the year (0 outside late May .. early July). */
	UFUNCTION(BlueprintPure, Category = "Fluff") static float SeasonAt(float DayOfYear);
	UFUNCTION(BlueprintCallable, Category = "Fluff") FString Report() const;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bRunning; }

private:
	bool bRunning = false;
	float Timer = 0.f;
	float Amount = 0.f, Target = 0.f, Season = 0.f, Near = 0.f;
	/** The poplars of every forest in the level (looked for a few seconds in, once their layout is done), cm. */
	TArray<FVector2D> Poplars;
	int32 PoplarLooks = 0;
	float PoplarTimer = 4.f;
	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Tufts;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TuftMat;
	UPROPERTY(Transient) TObjectPtr<AProceduralForest> TownPoplars;
	bool bMeshTried = false;
	/** How far the local air at the camera has carried the fluff (cm, wrapped at whole boxes) and lifted it; its tumbling. */
	double AirX = 0.0, AirY = 0.0, AirZ = 0.0;
	float AirTurb = 0.3f;
	FVector2D AirWind = FVector2D::ZeroVector;
	float AirUp = 0.f;

	/** The lying drifts: the lines (kerbs, walls' feet), laid near the camera. */
	struct FDriftLine { FVector A, B; FVector2D Out; bool bWall = false; };
	TArray<FDriftLine> DriftLines;
	bool bLinesRead = false;
	float LyingAmount = 0.f, LyingTarget = 0.f, LyingSent = -1.f;
	FVector LaidAt = FVector(1e12);
	float LaidShare = -1.f;
	/** The drifts' fixed pool: slot S holds the clumps of one block of a line (DriftBlockKey, or -1 empty) in its
	 *  instances S*DriftBlockClumps.. (made once, written in place as blocks come within reach and go). */
	TArray<int64> PoolBlock;
	/** Blocks wanted by the last pass and not laid yet (key, slot), laid a few a frame; the slots let go and not taken. */
	struct FDriftLay { int64 Key = -1; int32 Slot = -1; double D2 = 0.0; };
	TArray<FDriftLay> DriftWant, DriftPending;
	TArray<int32> DriftFreeSlots;
	TArray<bool> PoolKeep;
	TArray<FTransform> BlockXf;
	TArray<float> BlockCd;
	UPROPERTY(Transient) TObjectPtr<AActor> LyingHolder;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Lying;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LyingMat;
	bool bLyingTried = false;

	void PlantTownPoplars(UWorld& World);
	void FindPoplars();
	void MakeMesh();
	void UpdateAmount();
	void ReadDriftLines();
	void MakeLying();
	/** Works out which blocks of the lines are within reach of Eye and queues the ones that are not laid yet (a share
	 *  of their clumps by lyud.Fluff.Lying); a Share change lays every block again. */
	void LayLying(const FVector& Eye, float Share);
	/** Writes up to Budget queued blocks into their slots (in place, no rebuild). */
	void WriteLyingBlocks(int32 Budget);
	void WriteLyingBlock(int64 Key, int32 Slot);
	void StepLying(const FVector& Eye, float DeltaTime);
};

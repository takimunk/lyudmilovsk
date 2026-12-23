#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LyudSave.h"
#include "Plants/PlantModel.h"
#include "ProceduralPlant.generated.h"

class AFallenFruit;
class APawn;
class UCapsuleComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
/** A lone tree's re-shape being made on a worker (ProceduralPlant.cpp). */
struct FPlantShapeJob;

/**
 * One plant, entirely described by (Species, Seed, its age at the calendar's start). Its shape at
 * any moment is a pure function of those and the in-game date (UGameCalendar), so nothing is saved
 * but these attributes and every machine grows the same tree.
 *
 * Near the camera it draws its branches and leaves (instanced); beyond SummaryDistance only the
 * level-0 summary: a trunk and a crown of the right height and leaf colour.
 */
UCLASS()
class LYUDMILOVSK_API AProceduralPlant : public AActor, public ILyudSaveable
{
	GENERATED_BODY()

public:
	AProceduralPlant();
	virtual ~AProceduralPlant() override;

	/**
	 * The frame's re-shaping budget every live plant shares (lyud.Plants.ShapeBudgetMs): whether any is left this frame, and
	 * spending some. A forest swapping a baked tree for a live plant builds it in the frame, and spends from it too.
	 */
	static bool ShapeBudgetLeft();
	static void SpendShapeBudget(double Ms);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant", meta = (GetOptions = "GetSpeciesNames"))
	FName Species = TEXT("PyramidalPoplar");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant") int32 Seed = 1;
	/** Its age on the calendar's start date, years; it was born that long before. 1 = a sprout. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant", meta = (ClampMin = "0")) float AgeAtStart = 1.f;

	/**
	 * Time-lapse: grow from AgeAtStart to DemoTargetAge over the first DemoSeconds of the game clock
	 * (so it pauses and loads with the game) while the leaves keep the calendar's date.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Demo") bool bDemoGrowth = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Demo", meta = (EditCondition = "bDemoGrowth")) float DemoSeconds = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Demo", meta = (EditCondition = "bDemoGrowth")) float DemoTargetAge = 30.f;
	/**
	 * Time-lapse of the calendar for this plant only: in-game days added per second of play (0 = the
	 * real calendar). 0.5 shows a month of leaf fall and dropping apples in a minute.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Demo") float DemoDaysPerSecond = 0.f;
	/** Game-clock seconds before the time-lapse starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Demo", meta = (EditCondition = "bDemoGrowth")) float DemoDelay = 3.f;

	/** Age shown in the editor viewport; below 0 shows AgeAtStart. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Editor") float EditorPreviewAge = -1.f;
	/** Day of the year shown in the editor viewport; below 0 uses the calendar's start date. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Editor") float EditorPreviewDay = -1.f;

	/** Beyond this camera distance only the level-0 summary is drawn, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Detail") float SummaryDistance = 15000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Detail") bool bForceSummary = false;
	/** Seconds between re-shapes of the leaves while it is visibly growing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Detail") float UpdateInterval = 0.2f;
	/** Seconds between rebuilds of the wood mesh while it grows (the costlier part). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Detail") float WoodUpdateInterval = 0.5f;
	/** How close the player must be to pick up a fallen fruit, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant") float PickDistance = 250.f;
	/** Fruit picked up from under this tree, all time. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame, Category = "Plant") int32 FruitPicked = 0;
	/**
	 * Textures made once for its species (a forest's bake cache has them), used instead of building its own at
	 * BeginPlay: bark colour and normal, leaf detail. Set all three, or none, before it begins play.
	 */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SharedBarkAlbedo;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SharedBarkNormal;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> SharedLeafDetail;
	/** Put the plant on the ground under it when play begins (a pot or a herb: on the floor, table or sill just under it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant") bool bSnapToGround = true;
	/** Its pot: Auto = the species' own (house plants have one, outdoor plants none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Pot") EPlantPot Pot = EPlantPot::Auto;
	/** The pot's diameter at the rim, cm; 0 = the species'. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant|Pot", meta = (ClampMin = "0")) float PotDiameter = 0.f;

	UFUNCTION(BlueprintCallable, Category = "Plant") float GetAge() const;
	UFUNCTION(BlueprintCallable, Category = "Plant") FPlantSummary GetSummary() const;
	/** Shows the plant at an age and day of the year (for previews and tests); the next tick goes back to the calendar. */
	UFUNCTION(BlueprintCallable, Category = "Plant") void ShowAt(float Age, float DayOfYear, bool bSummary = false);
	/** Branch and leaf counts and sizes at an age, against the level-0 summary. */
	UFUNCTION(BlueprintCallable, Category = "Plant") FString DebugReport(float Age, float DayOfYear);
	UFUNCTION() TArray<FName> GetSpeciesNames() const;
	/** The calendar's date as this plant sees it (with DemoDaysPerSecond). */
	UFUNCTION(BlueprintCallable, Category = "Plant") FDateTime CurrentDate() const;
	UFUNCTION(BlueprintCallable, Category = "Plant") float CurrentDay() const;

	/** Developer mode: hold the plant at an age / day of the year (below 0: back to the calendar). */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Plant|Dev") float DevAge = -1.f;
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Plant|Dev") float DevDay = -1.f;
	/** Developer mode from scripts: hold at an age and day of the year (below 0: back to the calendar), re-shaped now. */
	UFUNCTION(BlueprintCallable, Category = "Plant") void SetDevTime(float Age, float Day);
	/** Re-shape now (wood included), e.g. after changing species, seed or a developer override. */
	UFUNCTION(BlueprintCallable, Category = "Plant") void Refresh();
	/** One line of what is drawn now: size, leaves, litter, fruit. */
	UFUNCTION(BlueprintCallable, Category = "Plant") FString DescribeState() const;

	/**
	 * A garden's crop (ULyudGarden, docs/allotment.md): pins what the plant shows to Growth01, 0 just sprouted .. 1 full
	 * grown and ripe, on DayOfYear (1..366; below 0: the calendar's day at the call, then held). While pinned there is no
	 * demo growth (bDemoGrowth is switched off) and no aging or season from the calendar: a herb is shown alive, in full
	 * leaf, as big as its growth, flowering and fruiting by the growth alone (PlantHerbs::GrownState: flowers and Berry fruit
	 * from 0.4, all out by 0.9); a tree is shown at the age Growth01 x 3 / GrowthRate (near its full height at 1). The plant
	 * is re-shaped only here, and only when the values differ from those shown (the mesh only when the visible state has
	 * moved, ~2.5% steps of growth); its Tick then does nothing for a herb. Call it rarely (when the growth moved by a
	 * couple of percent). Best before FinishSpawning (SpawnActorDeferred), so BeginPlay builds the pinned look straight
	 * away; called after BeginPlay it re-shapes at once. For a garden crop also set Pot = None, bSnapToGround and
	 * bAllowPick = false. DevAge / DevDay (developer mode) still win over it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Plant") void SetGrowth(float Growth01, float DayOfYear);
	/** Back to the calendar (and the age from AgeAtStart). */
	UFUNCTION(BlueprintCallable, Category = "Plant") void ClearGrowth();
	UFUNCTION(BlueprintPure, Category = "Plant") bool IsGrowthPinned() const { return PinnedGrowth >= 0.f; }
	UFUNCTION(BlueprintPure, Category = "Plant") float GetPinnedGrowth() const { return PinnedGrowth; }
	/**
	 * A herb dead on its feet (a garden crop not watered, killed by frost): leaves and stems browned, a third of the
	 * leaves gone, no flowers or fruit. One mesh rebuild when it changes; nothing per frame. Trees ignore it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Plant") void SetWithered(bool bInWithered);
	UFUNCTION(BlueprintPure, Category = "Plant") bool IsWithered() const { return bWithered; }
	/**
	 * The player may pick up its fallen fruit with E (a tree with a FruitItem). False for a plant whose owner handles E
	 * itself (a garden crop): no key bound, no prompt. Set it before BeginPlay.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plant") bool bAllowPick = true;

	virtual void OnGameLoaded_Implementation() override;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	/** Hidden, it ticks seldom (IdleTickInterval); shown again, it takes its usual rate at once. */
	virtual void SetActorHiddenInGame(bool bNewHidden) override;

private:
	// a forest hands its live plant the fruit picked from it before (PickedFruit) and takes it back when it goes
	friend class AProceduralForest;
	const FPlantSpecies& GetSpecies() const;
	bool IsHerb() const;
	/** The pot it stands in now (None: in the ground) and its diameter, cm. */
	EPlantPot PotKind() const;
	float PotSize() const;
	void ApplyPot();
	void ApplyHerb(float Age, float Day);
	void EnsureMeshes();
	/** Ready: a re-shape made on a worker (StartShapeJob) for these Age and Day, shown instead of evaluating here. */
	void Apply(float Age, float Day, bool bSummary, bool bWood = true, FPlantShapeJob* Ready = nullptr);
	/** Leaves that let go since the last re-shape fall now (the season given to Evaluate as Prev). */
	bool FallsSinceLastSeason(float Age, float Day) const;
	/** lyud.Plants.AsyncShape: a full-detail re-shape's skeleton and wood are made on a worker; false when it cannot be. */
	bool StartShapeJob(float Age, float Day, bool bWoodDue);
	/** Shows ShapeJob once ready (Tick); a job outdated by another re-shape or a new skeleton is dropped and decided again. */
	void FinishShapeJob();
	bool WantsSummary() const;
	/** The first of the four LODs its far bake is made with (UTreeBakeCache::Request): 1 when the bake only ever shows from far away. */
	int32 FarBakeFirstLod() const;
	/** ShowAt is showing the bake, perhaps from close by: all four LODs. */
	bool bFullBake = false;
	void SyncFallenFruit(const FPlantSkeleton::FInstances& Out);
	void UpdateLitter(const FPlantSkeleton::FInstances& Out, const FPlantSeason& Season);
	void SpawnFallingLeaves(const FPlantSkeleton::FInstances& Out);
	void TickFallingLeaves(float DeltaSeconds);
	/** Height of the ground under a point of the plant's space (cm, relative to the plant), from a grid of traces. */
	float GroundAt(float X, float Y);
	void ClearFallenFruit();
	void OnInteract();
	/** The fallen fruit of this tree the player looks at, within PickDistance; null if none. */
	AFallenFruit* AimedFruit() const;
	/** How far from the plant (cm, flat) any of its fallen fruit can lie, with room for a dropped one's roll: a pawn
	 *  farther than this plus the pick's reach is near none of them, so the per-fruit loops are skipped. */
	float FruitReachCm = 0.f;
	void NoteFruitAt(const FVector& At, float Margin);
	bool PawnNearFruit(const APawn* Pawn, float Within) const;
	bool bPickPrompt = false;
	/** The language the "[E] pick up" line was written in (rewritten after a switch only while the line is the plant's). */
	FString PickPromptLanguage;

	/** Everything that grows, raised to the pot's soil when it has one. */
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<USceneComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> Wood;
	/** A herb or house plant (FPlantSpecies::Herb): one mesh, sections leaves, stems, flowers. */
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> Herb;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> PotMesh;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TArray<TObjectPtr<UInstancedStaticMeshComponent>> LeafComponents;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UInstancedStaticMeshComponent> FruitComponent;
	/** Catkins, blossom or flowering cones on the twigs (S.Blossom). */
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UInstancedStaticMeshComponent> BloomComponent;
	/** Fallen leaves on the ground, and leaves in the air, per colour bucket. */
	UPROPERTY(VisibleAnywhere, Category = "Plant") TArray<TObjectPtr<UInstancedStaticMeshComponent>> LitterComponents;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TArray<TObjectPtr<UInstancedStaticMeshComponent>> FallingComponents;
	/** Far away: the same tree baked into one mesh (UTreeBakeCache, shared with forests): LODs end in leaf cards. */
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> FarTree;
	int32 FarVersion = -1;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> SummaryTrunk;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UStaticMeshComponent> SummaryCrown;
	UPROPERTY(VisibleAnywhere, Category = "Plant") TObjectPtr<UCapsuleComponent> TrunkCollision;
	/** The radius and half height last given to TrunkCollision (SetTrunkCapsule): below 0 before the first. */
	FVector2f TrunkCapsuleShown = FVector2f(-1.f, -1.f);
	/** Sizes TrunkCollision and stands it on the ground, only when the size has changed. */
	void SetTrunkCapsule(float Radius, float HalfHeight);

	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CrownEllipsoid;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CrownCone;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BaseMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BarkMaterialAsset;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LeafMaterialAsset;
	/** Needle cards: the leaf material with its shape cut out of the texture's alpha. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> NeedleMaterialAsset;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FruitMaterialAsset;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SingleLeafMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> FruitMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> BloomMesh;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BloomAtlas;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BloomMaterial;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FruitDetail;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> LitterMaterials;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> WoodMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> LeafMesh;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BarkAlbedo;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> BarkNormal;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> ScarMask;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> LeafDetail;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WoodMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> LeafMaterials;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FruitMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CrownMaterial;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> HerbMesh;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> HerbLeafTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> HerbFlowerAtlas;
	/** Leaves, stems, flowers. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> HerbMaterials;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> PotStaticMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PotMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SoilMaterial;
	uint32 HerbKey = 0;
	float HerbBuildMs = 0.f;
	/** SetGrowth: the growth and day shown (below 0: not pinned); SetWithered. */
	float PinnedGrowth = -1.f;
	float PinnedDay = -1.f;
	bool bWithered = false;
	EPlantPot BuiltPot = EPlantPot::Auto;
	float BuiltPotSize = -1.f;

	/** Keys (year * 100000 + twig) of fruit picked up, so it does not come back after a load. */
	UPROPERTY(SaveGame) TArray<int32> PickedFruit;
	TMap<int32, TWeakObjectPtr<AFallenFruit>> GroundFruit;
	/** Fruit drawn on the tree now (keys), with its transforms and skins (FruitDataFloats each). */
	TArray<int32> HangingKeys;
	TArray<FTransform> HangingXf;
	TArray<float> HangingData;
	/** Fruit whose day to drop has come but that still hangs, waiting its turn to fall. */
	struct FPendingFruit { int32 Key; FPlantSkeleton::FInstances::FFallen F; };
	TArray<FPendingFruit> PendingFruit;
	float FruitReleaseRate = 0.f, FruitReleaseAcc = 0.f;
	double LastFruitTime = -1.0;
	void DrawHangingFruit();
	void DropFruit(const FPendingFruit& P);
	/** Ticks every frame only while something moves (leaves or fruit falling, fruit near the player); else once per UpdateInterval. */
	void UpdateTickRate();
	/**
	 * The least tick interval while nothing moves (0: UpdateInterval): longer while it is hidden, or far from the camera
	 * and drawn as its bake, where nothing it does shows from tick to tick.
	 */
	float IdleTickInterval() const;

	struct FFallingLeaf
	{
		FVector P;
		FRotator Rot, Spin;
		FVector2D Target;
		float GroundZ = 0.f, Speed = 90.f, Phase = 0.f, Size = 1.f;
		int32 Bucket = 0;
	};
	TArray<FFallingLeaf> Falling;
	/** Leaves that let go at the last re-shape, released into the air one by one until the next. */
	TArray<FPlantSkeleton::FInstances::FDrop> PendingDrops;
	float ReleaseRate = 0.f, ReleaseAcc = 0.f;
	/** Leaves that have landed since the litter was last laid out (it includes them from then on). */
	TArray<FTransform> Landed[FPlantSeason::NumBuckets];
	/** TickFallingLeaves' lists of the leaves in the air and on the ground per bucket, kept while leaves fall. */
	TArray<FTransform> AirScratch[FPlantSeason::NumBuckets];
	double LastDropTime = -1.0;
	bool bLitterDirty = false;
	bool bLandedChanged = false;
	FPlantSeason LastSeason;
	float LastSeasonDay = -1000.f;
	int32 LastLeaves = 0, LastLitter = 0, LastFruit = 0, LastBloom = 0;
	float LastHeight = 0.f, LastReach = 0.f;

	/** Ground heights around the trunk (cm, relative to the plant), GroundN x GroundN cells of GroundCell cm. */
	TArray<float> GroundGrid;
	int32 GroundN = 0;
	float GroundCell = 100.f;

	/** Shared with a worker making a re-shape (ShapeJob): a new skeleton is a new object, never rebuilt in place. */
	TSharedRef<FPlantSkeleton, ESPMode::ThreadSafe> Skeleton = MakeShared<FPlantSkeleton, ESPMode::ThreadSafe>();
	/** The re-shape being made on a worker (lyud.Plants.AsyncShape), and a count of Apply calls to tell when it is outdated. */
	TSharedPtr<FPlantShapeJob, ESPMode::ThreadSafe> ShapeJob;
	uint32 ShapeGen = 0;
	FName BuiltSpecies;
	int32 BuiltSeed = 0;
	float ShownAge = -1.f;
	float WoodAge = -1.f;
	float SinceWood = 0.f;
	float ShownDay = -1.f;
	bool bShownSummary = false;
	float SinceUpdate = 0.f;
	/**
	 * Its re-shape was due but the frame's shared budget was spent (ShapeBudgetLeft): it ticks at UpdateInterval until one
	 * runs, not at IdleTickInterval's 2 s, so a far tree waiting to swap to a new bake does not hold the old kind for many seconds more.
	 */
	bool bShapeWaitingForBudget = false;
};

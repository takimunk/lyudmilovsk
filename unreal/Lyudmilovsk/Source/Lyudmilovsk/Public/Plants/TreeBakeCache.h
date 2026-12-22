#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "TreeBakeCache.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UTexture2D;
struct FPlantSpecies;

/** One baked tree kind: species, seed, age (to a tenth of a year), and which of its four LODs the mesh has. */
struct FTreeBakeKey
{
	FName Species;
	uint32 Seed = 0;
	int32 AgeTenths = 0;
	/** 0: all four LODs; 1..3: the mesh starts at that LOD (a tree only drawn from far away). */
	int32 FirstLod = 0;
	bool operator==(const FTreeBakeKey& O) const { return Species == O.Species && Seed == O.Seed && AgeTenths == O.AgeTenths && FirstLod == O.FirstLod; }
	friend uint32 GetTypeHash(const FTreeBakeKey& K) { return HashCombineFast(HashCombineFast(HashCombineFast(GetTypeHash(K.Species), K.Seed), (uint32)K.AgeTenths), (uint32)K.FirstLod); }
};

/** What a forest draws a kind with. */
struct FTreeBaked
{
	TObjectPtr<UStaticMesh> Mesh;
	TObjectPtr<UMaterialInstanceDynamic> Wood, Leaf, Card, Bloom;
	/** The day of the year it was baked for. */
	float Day = -1000.f;
	/**
	 * The day its materials' colours were last set for (UTreeBakeCache::ApplyColours): the leaves' colour, the trees' spread
	 * round it and the thinning of the cards follow the date every quarter of a day, between the geometry's rebakes.
	 */
	float ColourDay = -1000.f;
	/** Its trees each take their own place round the kind's colour (a forest's, the forest floor's); a lone plant's kind keeps the plant's own. */
	bool bSpread = true;
	/**
	 * Changes every time the mesh is replaced by a newer bake; a user of it compares. Unique across kinds and evictions (a
	 * kind dropped and baked again never repeats a number a user still holds).
	 */
	int32 Version = 0;
	/** When it was last asked for (FPlatformTime seconds): a kind nobody asks for is let go. */
	double LastAsked = 0.0;
	/** By LOD of the four (0 for a LOD the mesh was made without). */
	int32 Triangles[4] = {};
};

/**
 * The trees baked for forests, shared by every AProceduralForest of the world, keyed by species, seed and
 * age, so a forest of 57 actors bakes ~40 kinds once, not once per actor. The heavy half of a bake (skeleton,
 * wood, leaf clusters, mesh descriptions) runs on worker threads; the game thread only turns the finished
 * descriptions into a static mesh, one a frame at most, and waits eight times as long as that took before
 * the next, so the baking never costs more than about a ninth of the frame time on average.
 * A date that has moved on rebakes a kind in the same way; users keep drawing the old bake until the
 * new one is ready.
 */
UCLASS()
class LYUDMILOVSK_API UTreeBakeCache : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * The bake of a kind for a day: null while it is still being made (it is queued by this call), else
	 * the newest one. Asks for a new bake, keeping the old one, when it is more than RebakeDays away from Day.
	 * bSpread (taken from the first request of a kind): the kind is drawn for many trees, each tinted a little apart by
	 * where it stands; off for a lone plant's far tree (its seed already gives its own dates, and it swaps with its live self).
	 * LodDistances (m) are taken from the first request of a kind.
	 * FirstLod above 0 asks for a mesh without its nearest LODs (a kind of its own): for a tree that is drawn baked only
	 * from beyond the distance where those would show; the rest switch at the same distances.
	 */
	const FTreeBaked* Request(FName Species, uint32 Seed, float Age, float Day, float RebakeDays, const FVector& LodDistances, int32 FirstLod = 0, bool bSpread = true);
	/** Marks a kind as still in use without asking for a newer bake (a user that only asks again when its date moves). */
	void Touch(FName Species, uint32 Seed, float Age, int32 FirstLod = 0);
	/**
	 * A user stopped drawing this mesh (it swapped to another kind: an age rounded to the next year, a graphics level's
	 * FirstLod): its kind is let go soon after unless somebody asks for it again meanwhile, not a whole eviction delay later.
	 */
	void NoLongerDrawn(const UStaticMesh* Mesh);
	/** The textures made for a species (null until one of its kinds has been finished). */
	bool GetSpeciesTextures(FName Species, UTexture2D*& Albedo, UTexture2D*& Normal, UTexture2D*& LeafDetail) const;
	/**
	 * The same textures, painted now when no kind of the species has been baked yet: a lone plant draws its bark and leaves
	 * with them instead of painting its own (a bark tile is two 256 x 512 textures, a birch's two 512 x 1024).
	 */
	bool EnsureSpeciesTextures(const FPlantSpecies& Species, UTexture2D*& Albedo, UTexture2D*& Normal, UTexture2D*& LeafDetail);
	/** Everything queued is made at once, on this thread (editor, tests). */
	void BakeAllNow();
	int32 NumBaked() const { return Baked.Num(); }
	int32 NumPending() const { return Wanted.Num() + Running + Finished.Num(); }
	FString DescribeStats() const;

	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTreeBakeCache, STATGROUP_Tickables); }
	virtual bool IsTickableInEditor() const override { return false; }

	/** Worker threads at most (twice as many after a jump of the calendar) when lyud.Plants.BakeWorkers (the Foliage level's) is 0. */
	int32 MaxWorkers = 3;
	/** A bake more than this many days away from the date asked for is redone urgently. */
	float UrgentDays = 45.f;
	/** Kinds dropped so far because nobody asked for them (a tree grew a year older, a forest went away, the date moved). */
	int32 NumEvicted() const { return Evicted; }
	/** Let-go kinds taken back because a component still drew them when they were asked for again (no rebake). */
	int32 NumRevived() const { return Revived; }

private:
	struct FJob;
	struct FSpeciesAssets
	{
		TObjectPtr<UTexture2D> Albedo, Normal, Detail, Card, Bloom;
	};
	FSpeciesAssets& AssetsFor(const FPlantSpecies& S);
	/**
	 * A kind let go by EvictUnused, held only weakly: a forest group or a plant's far tree that still draws its mesh keeps
	 * it (and its MIDs) alive by its own references, and it is taken back as it is when asked for again.
	 */
	struct FLetGo
	{
		TWeakObjectPtr<UStaticMesh> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Wood, Leaf, Card, Bloom;
		float Day = -1000.f;
		int32 Version = 0;
		int32 Triangles[4] = {};
		FVector Lods = FVector::ZeroVector;
		bool bSpread = true;
	};
	/** The kind held now, else a let-go one that is still alive taken back into Baked; null when neither. */
	FTreeBaked* FindOrRevive(const FTreeBakeKey& Key);
	void Finish(FJob& Job);
	/**
	 * The season's colours onto a kind's materials for a day (no mesh is touched): the crown's colour, the colours of trees
	 * a few days ahead and behind (each far tree picks its own place between them, M_PlantLeaf's PerTree), the per-tree hue
	 * variety and, past the bake's day in the leaf fall, how much of the baked cards have let go since.
	 */
	void ApplyColours(FTreeBaked& Out, const FPlantSpecies& S, uint32 Seed, float Day);
	void Launch(const TSharedPtr<FJob>& Job);

	// not reflected: everything it points to is kept alive through KeepAlive (LetGo only weakly, on purpose)
	TMap<FTreeBakeKey, FTreeBaked> Baked;
	TMap<FTreeBakeKey, FVector> LodsOf;
	TMap<FTreeBakeKey, FLetGo> LetGo;
	TArray<TSharedPtr<FJob>> Wanted;
	TArray<TSharedPtr<FJob>> Finished;
	TSet<FTreeBakeKey> Queued;
	TMap<FName, FSpeciesAssets> Assets;
	FCriticalSection FinishedLock;
	TAtomic<int32> RunningAtomic = 0;
	int32 Running = 0;
	int32 UrgentJobs = 0;
	double NextFinishTime = 0.0;
	double PrepareMs = 0.0, FinishMs = 0.0, WorstFinishMs = 0.0;
	int32 Done = 0;
	int32 Evicted = 0;
	int32 Revived = 0;
	int32 NextVersion = 1;
	/** ApplyColours from Request: at most a few kinds a frame. */
	uint64 ColourFrame = 0;
	int32 ColoursThisFrame = 0;
	double NextEvictCheck = 0.0;
	void EvictUnused(double Now);
	int64 TotalTris[4] = {};
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> KeepAlive;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BarkMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LeafMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> NeedleMaterial;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "LyudSeabed.generated.h"

class ALyudSea;
class ALyudSky;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

/**
 * Life on the Baltic seabed around the camera, as it is off the Sambian coast (docs/underwater.md): rippled sand with shells;
 * eelgrass meadows (Zostera marina) on sand 1.5-7.5 m deep; the stones of the moraine reefs and the boulder and cobble
 * fields (the terrain mask's SeaStone, TerrainGen's SeabedDetail) carrying bladderwrack (Fucus) in the shallows with green
 * Cladophora tufts and sea lettuce in the first metres, the red Furcellaria deeper, a few oarweed kelps on the deepest reef
 * blocks, blue mussels in the crevices; moon jellyfish drifting with the waves. The weeds are the plant system's alga
 * species (PlantAlga.cpp: grown for the calendar's day, a few seeds of each), drawn in M_LyudSeaAlga, which leans them with
 * the current and sways them with the waves. The fish are ULyudUnderwaterSubsystem's.
 *
 * Everything is placed from a hash of the 8 m world tile it stands in (the same every time, nothing saved) within Radius of
 * the camera's tile, and only while the camera is under or close over the water (the Baltic's water hides the rest).
 * Crossing into another tile lays only the tiles new to the ring (and the few round the eye whose density band changed)
 * and frees the instances of those that left it; the rest stay as they are (lyud.Seabed.Incremental 0: all again).
 * lyud.Seabed 0 turns it off; lyud.Seabed.Radius sets the radius (m); it follows lyud.Sea.Quality.
 */
UCLASS(ClassGroup = (Lyudmilovsk), meta = (BlueprintSpawnableComponent))
class LYUDMILOVSK_API ULyudSeabedComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	ULyudSeabedComponent();

	/** Life is built out to this far from the camera, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed") float Radius = 4000.f;
	/** Side of the tiles life is placed by, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed") float TileSize = 800.f;
	/** Multiplies how much grows (0.5 sparse .. 2 lush). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed") float Density = 1.f;
	/** How many moon jellyfish drift around the camera (in their months). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed") int32 Jellyfish = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed|Look") TObjectPtr<UMaterialInterface> AlgaMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed|Look") TObjectPtr<UMaterialInterface> RockMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seabed|Look") TObjectPtr<UMaterialInterface> JellyMaterial;

	/** How many of each thing are placed now (for tests). */
	UFUNCTION(BlueprintCallable, Category = "Seabed") FString GetDebugReport() const;
	UFUNCTION(BlueprintCallable, Category = "Seabed") int32 GetInstanceCount() const;
	/**
	 * Where the nearest thing of a kind is, or From when there is none: 0 eelgrass, 1 bladderwrack, 2 Furcellaria, 3 boulder,
	 * 4 mussels, 5 shells, 6 Cladophora, 7 jellyfish, 8 sea lettuce, 9 oarweed, 10 reef rock, 11 cobbles.
	 */
	UFUNCTION(BlueprintCallable, Category = "Seabed") FVector FindNearest(int32 Kind, const FVector& From) const;

	/**
	 * The bed's habitat at a world point (cm) with Depth m of water at the lowest tide: sand, stones (moraine reefs, boulder
	 * and cobble fields: the terrain mask) and weed (eelgrass meadows on sand, wrack on the shallow stones), 0..1 each. The
	 * fish settle by it; the same function places the weeds and stones here.
	 */
	static void HabitatAt(double X, double Y, float Depth, float& Sand, float& Stone, float& Weed);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	enum EKind : int32 { Eelgrass, Bladderwrack, Furcellaria, Boulder, Mussels, Shells, Cladophora, Jelly, SeaLettuce, Oarweed, ReefRock, Cobbles, NumKinds };
	/** Seeds (plants) or shapes (rocks) of each kind, each its own instanced mesh. */
	static constexpr int32 Variants = 3;

	struct FSwimmer
	{
		FVector Pos = FVector::ZeroVector;
		float Phase = 0.f;
		float Scale = 1.f;
		float Seed = 0.f;
	};

	/** What every tile's layout reads besides the tile itself (the same for all the tiles of one commit). */
	struct FBedCtx
	{
		float SeaZ = 0.f;
		float FlatRise = 0.f;
		/** The tide's top for the tidal flat's finds, in 10 cm steps: only the flat's tiles read it (FBedTile::bTide). */
		float FlatTop = 0.f;
		float Dens = 1.f;
		float Radius = 0.f;
		float CladoNow = 1.f;
		float LettuceNow = 1.f;
		float EelNow = 1.f;
		/** Which of the meshes (Kind * Variants + Variant) have a mesh: one without gets no instances. */
		uint64 MeshMask = 0;
		const void* MaskKey = nullptr;
		/** The same for every tile (all but FlatTop: a tile reading it is laid again when it moves). */
		bool SameBed(const FBedCtx& O) const
		{
			return SeaZ == O.SeaZ && FlatRise == O.FlatRise && Dens == O.Dens && Radius == O.Radius && CladoNow == O.CladoNow
				&& LettuceNow == O.LettuceNow && EelNow == O.EelNow && MeshMask == O.MeshMask && MaskKey == O.MaskKey;
		}
	};
	/** A thing a tile placed: its mesh (Kind * Variants + Variant) and the instance it is there (INDEX_NONE: none). */
	struct FBedPiece
	{
		FTransform Xf;
		int32 Mesh = 0;
		int32 Slot = INDEX_NONE;
	};
	struct FBedTile
	{
		TArray<FBedPiece> Pieces;
		/** TileNear when it was laid. */
		float Near = -1.f;
		/** Ctx.FlatTop when it was laid, and whether it read it (a tidal flat's tile). */
		float FlatTop = 0.f;
		bool bTide = false;
		/** A trace found no ground (not there yet): laid again at every commit until it does. */
		bool bIncomplete = false;
		bool bInRing = false;
	};
	/** Who an instance is: the tile and the index of the piece in it (INDEX_NONE: free). */
	struct FBedSlot
	{
		FIntPoint Tile = FIntPoint(0, 0);
		int32 Piece = INDEX_NONE;
	};

	void EnsureComponents();
	/** Grows the plant kinds' meshes for the calendar's day (again when their state changes). */
	void UpdatePlants(bool bForce);
	void Rebuild(const FVector& Eye);
	/** A tile's place in the ring round the eye's tile DX, DY away: -2 out of it, -1 in it, else in the near band (the
	 *  eelgrass, the shells and drift) with this density. */
	static float TileNear(int32 DX, int32 DY, float Tile, float Rad);
	/** The tidal flat's finds lie under this (world cm), by the tide now. */
	static float FlatTopNow(const ALyudSea& Sea);
	/** Lays tile X, Y (Out's pieces, none shown yet). */
	void LayTile(const ALyudSea& Sea, int32 X, int32 Y, float Near, const FBedCtx& Ctx, FBedTile& Out) const;
	/** Lays the ring round EyeTile and sends it: incrementally (only the tiles that came, went or changed) when the books
	 *  hold and Ctx is the same bed, else in full. Returns the instances touched. */
	int32 CommitBed(const ALyudSea& Sea, const FIntPoint& EyeTile, const FBedCtx& Ctx, bool bIncremental);
	int32 CommitBedFull(const ALyudSea& Sea, const FIntPoint& EyeTile, const FBedCtx& Ctx);
	/** Frees a tile's instances (into CommitHoles). */
	void ReleaseTile(FBedTile& T);
	void Clear();
	void UpdateJellies(const FVector& Eye, float Dt);
	float GroundZ(double X, double Y, bool& bOk) const;
	UInstancedStaticMeshComponent* Mesh(int32 Kind, int32 Variant) const { return Kinds.IsValidIndex(Kind * Variants + Variant) ? Kinds[Kind * Variants + Variant].Get() : nullptr; }

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kinds;
	/** The plant meshes grown in code (freed when regrown). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> PlantMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> PlantMIDs;
	TArray<uint32> PlantKeys;
	float PlantClock = 0.f;
	FIntPoint BuiltTile = FIntPoint(INT32_MAX, INT32_MAX);
	int32 BuiltQuality = -2;
	float AppliedRadius = 0.f;
	bool bBuilt = false;
	/** The tiles laid round the eye's tile, and for each mesh who each of its instances is (the books). */
	TMap<FIntPoint, FBedTile> BedTiles;
	TArray<TArray<FBedSlot>> BedSlots;
	FBedCtx BuiltCtx;
	bool bBedBooks = false;
	/** A commit's scratch (kept: not allocated at every crossing). */
	TArray<TArray<int32>> CommitHoles;
	TArray<TArray<FBedSlot>> CommitEnter;
	TArray<FTransform> CommitXfs;
	TArray<FIntPoint> CommitGone;
	/** The last commit: instances touched, tiles laid, ms. */
	int32 LastTouched = 0;
	int32 LastRelaid = 0;
	float LastCommitMs = 0.f;
	/** The ground's height at the points already traced (world cm, the exact point): a rebuild places the same points again,
	 *  so only the tiles new to the disc trace. Only hits are kept; pruned to round the eye after a rebuild. */
	mutable TMap<FVector2D, float> BedCache;
	TArray<FSwimmer> Jellies;
	/** The jellies' transforms this frame (kept: not allocated every frame). */
	TArray<FTransform> JellyXf;
	bool bJelliesPlaced = false;
	double Clock = 0.0;
	/** Away from the water: hidden at once, freed only after a while (a wave or a pier's edge no longer rebuilds it). */
	bool bAwayHidden = false;
	float AwayTime = 0.f;
	/** The sky for the day (found once, not every frame). */
	TWeakObjectPtr<ALyudSky> SkyRef;
};

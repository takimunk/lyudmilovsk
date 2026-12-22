#pragma once

#include "CoreMinimal.h"

#include <atomic>

class AActor;
class UWorld;
struct FHitResult;
struct FCollisionQueryParams;
struct FPlantSeason;
struct FPlantSpecies;

/**
 * Where the player bird can land when it is pulled to a perch (hold Q, "the landing magnet"): a real branch of a
 * tree (the forests' and the placed trees', taken from the same branch skeleton their wood is drawn from: a point on
 * a limb's axis, its direction and radius), and any walkable static surface the traces find ahead: roofs, wall
 * tops, rails, the ground. Never a point in the air: a perch is always on wood or on something with collision.
 */
class FBirdPerches
{
public:
	struct FPerch
	{
		FVector Point = FVector::ZeroVector;  // where the feet go (the top of the branch), cm
		bool bBranch = false;                 // a branch of a tree (no collision: the bird holds on there)
		FVector Axis = FVector::ZeroVector;   // a branch: a point on its axis under the feet, its direction, its radius (cm)
		FVector Dir = FVector::ForwardVector;
		float Radius = 0.f;
	};

	/** The size of the bird that perches: its feet grip branches from MinRadius to MaxRadius (cm) and its body (a
	 *  sphere of BodyRadius, StandHeight above the feet) needs room. */
	void SetBird(float InMinRadius, float InMaxRadius, float InBodyRadius, float InStandHeight)
	{
		MinRadius = InMinRadius; MaxRadius = InMaxRadius; BodyRadius = InBodyRadius; StandHeight = InStandHeight;
	}

	/** The best perch within MaxDist (cm) of From, roughly the way Dir looks; false if there is none. */
	bool Find(UWorld* World, const FVector& From, const FVector& Dir, float MaxDist, const AActor* Ignore, FPerch& Out);

	/** Is P (cm) inside a tree's crown (its ellipsoid shrunk by Fill: the dense middle of the leaves)? A kite flown into it
	 *  is caught (ULyudKiteFlying). Built on first use from the same trees as the perches. */
	bool InCrown(UWorld* World, const FVector& P, float Fill = 0.75f);
	/**
	 * The perch nearest to At (cm) within MaxDist, for a wild bird that means to sit there (UBirdLifeSubsystem's perch check):
	 * a branch of a tree whose crown is there (bTrees), else something solid just under it (a roof, a wall top, a rail: a
	 * short trace down). False: nothing there, the spot is in the air.
	 */
	bool FindNear(UWorld* World, const FVector& At, float MaxDist, bool bTrees, FPerch& Out, bool* bUnknown = nullptr);

	/** How many trees' branch skeletons FindNear may build before ResetBuildBudget (a skeleton takes milliseconds); a tree
	 *  past it leaves FindNear unsure (bUnknown) instead. */
	void ResetBuildBudget(int32 N) { BuildBudget = N; }

	/** Keeps the branches of at most Max trees (the ones asked about last); the rest are rebuilt when needed. */
	void TrimCache(int32 Max);

	/** A trace down for a wild bird's feet that passes through things that move on (a cable-car cabin, the train, a boat,
	 *  a bike, a person): a bird set down on one would sit in the air once it has gone. */
	static bool TraceStill(UWorld* World, FHitResult& Hit, const FVector& From, const FVector& To, FCollisionQueryParams Q);

	/** One of the things TraceStill passes through (a pawn, a person, a cabin, the station lift, the train, a ship, a boat,
	 *  a bike, a kite): nothing a bird may perch on. */
	static bool IsMover(const AActor* A);

	/** The branches (cm) of every tree within Radius of At, for tests: Fn(A, B, RadiusA, RadiusB). */
	void ForEachBranch(UWorld* World, const FVector& At, float Radius, TFunctionRef<void(const FVector&, const FVector&, float, float)> Fn);

private:
	void BuildCrowns(UWorld* World);

	/** One tree: what its wood is drawn from, and where its crown is (for a quick first look). */
	struct FTree
	{
		FName Species;
		uint32 Seed = 0;
		float Age = 0.f;
		FTransform Xf;
		FVector3f Centre;   // the crown's middle, cm
		FVector2f Radii;    // horizontal, vertical, cm
		bool bPoint = false;   // a cable-car perch: a single point on its rail, checked by a trace
	};
	/** A branch piece in world space, cm: from A to B, radius at each end, its order (0 trunk) and how far along. */
	struct FSeg
	{
		FVector3f A, B;
		float RA, RB;
		uint8 Order;
		float Along;   // 0 at the branch's base .. 1 at its tip (twigs sway toward their tips)
	};
	const TArray<FSeg>& Branches(UWorld* World, const FTree& T);
	/** T's branch pieces in world space from its skeleton (any thread: the species is the caller's copy). */
	static void BuildSegs(const FPlantSpecies& Sp, const FTree& T, const FPlantSeason& Season, TArray<FSeg>& Out);

	/** A tree's branches built on a worker for FindNear (lyud.Birds.PerchAsync): the pieces, once bDone. */
	struct FBuildJob
	{
		std::atomic<bool> bDone{ false };
		TArray<FSeg> Segs;
	};
	TMap<uint64, TSharedPtr<FBuildJob, ESPMode::ThreadSafe>> Building;
	/** Takes the worker builds that are done into BranchCache (game thread). */
	void CollectBuilds();
	/** Starts T's branches on a worker (at most a couple at a time); false when it can't now. */
	bool StartBuild(UWorld* World, const FTree& T, uint64 Key);
	/** The widest crown of Trees, cm (ForEachBranch looks this far round in the grid). */
	float MaxCrownRadius = 0.f;

	TArray<FTree> Trees;
	TMap<FIntPoint, TArray<int32>> Grid;   // 20 m cells -> Trees
	TMap<uint64, TArray<FSeg>> BranchCache;
	/** Per cached tree: the last FindNear/Find that read it (a counter), for TrimCache. */
	TMap<uint64, uint64> BranchUsed;
	uint64 Uses = 0;
	/** The live plants' ages by their base (rebuilt now and then: they grow with the calendar). */
	TMap<FIntVector, float> LiveAges;
	double LiveAgesTime = -1e9;
	int32 BuildBudget = 1000000;
	uint64 KeyOf(const FTree& T) const;
	bool bBuilt = false;
	/** The world the trees were taken from: a static instance (the kites' Crowns) outlives a level (a load opens it again,
	 *  PIE starts over), and kept answering from the first world's trees otherwise. */
	TWeakObjectPtr<UWorld> BuiltFor;
	bool NeedsBuild(const UWorld* World) const;
	float MinRadius = 0.4f, MaxRadius = 3.f, BodyRadius = 5.f, StandHeight = 8.f;
};

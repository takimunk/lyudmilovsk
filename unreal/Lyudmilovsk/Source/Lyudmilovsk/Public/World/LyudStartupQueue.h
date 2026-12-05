#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "CoreGlobals.h"
#include "Subsystems/WorldSubsystem.h"
#include "LyudStartupQueue.generated.h"

/**
 * Work that the world's first frame may hand on to later frames (docs/startup.md, finding 2). In the frame the world begins
 * play every builder runs at once; on a slow CPU that frame lasted seconds (and macOS showed the beachball). A builder that
 * is far from where the player starts (CanDefer, Focus) may Defer its work instead: the queue runs it in the next frames,
 * nearest to the player first, within lyud.Startup.BudgetMs of game-thread time a frame (lyud.Startup.MenuBudgetMs while
 * the world is paused, i.e. behind the start menu, where nothing moves and the menu only needs to stay responsive). At least
 * one job runs each frame. The work itself is the builder's own, unchanged: only its frame moves.
 *
 * Also keeps the plant builders' ground-trace ignore list (PlantGroundQuery): every grass patch and forest used to walk
 * every actor of the world three or four times to build the same list.
 *
 * lyud.Startup.Defer 0 builds everything in the first frame again (A/B). Logs once, when the queue first empties:
 * "Startup: ... built at begin play in N ms" per kind, and "Startup queue: N deferred jobs done in M ms of work".
 */
UCLASS()
class LYUDMILOVSK_API ULyudStartupQueue : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static ULyudStartupQueue* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	/** The start menu pauses the world: the deferred work goes on behind it. */
	virtual bool IsTickableWhenPaused() const override { return true; }

	/** True only while the level's actors begin play (lyud.Startup.Defer on): work asked for now may wait. */
	bool CanDefer() const;
	/** The level's actors are beginning play: from the queue's creation until its first tick after the world has begun play
	 *  (UWorld::HasBegunPlay, set once every level actor's BeginPlay ran). Not a GFrameCounter match with OnWorldBeginPlay:
	 *  on a cold -game start the actors' BeginPlay did not land in that frame, so nothing was deferred or counted. */
	bool IsBeginPlayFrame() const { return !bStartupOver; }
	/** Where the player starts: the pending save's player (a Continue or Load), else the player's pawn, else a player start.
	 *  False when none is known (then nothing should be deferred). */
	bool GetFocus(FVector& Out) const;
	/** Work within this distance of the focus is never deferred, cm (lyud.Startup.NearM). */
	static float NearRadius();

	/** Runs Work in a later frame, nearest to the focus first; dropped if Owner is gone by then. Kind is a string literal (stats). */
	void Defer(AActor* Owner, const FVector& Where, TFunction<void()>&& Work, const TCHAR* Kind);
	/** A builder that ran synchronously at begin play reports its time (logged once; ignored after that frame). Kind is a string literal. */
	void NoteSync(const TCHAR* Kind, double Ms);
	int32 NumPending() const { return Jobs.Num(); }

	/** The plant builders' ground traces (AProceduralGrass, AProceduralForest): ignore every plant, fallen fruit and grass actor
	 *  (and forest, bForests). The same set the builders gathered for themselves; rebuilt when the frame or the world's actor
	 *  count changes, so an actor spawned in between is never missed. Null outside a game world (then gather your own). */
	static const FCollisionQueryParams* PlantGroundQuery(const UObject* WorldContext, bool bForests);

private:
	struct FJob
	{
		TWeakObjectPtr<AActor> Owner;
		FVector Where = FVector::ZeroVector;
		TFunction<void()> Work;
		const TCHAR* Kind = nullptr;
	};
	struct FKindStat
	{
		const TCHAR* Kind = nullptr;
		int32 Sync = 0;
		int32 Deferred = 0;
		double SyncMs = 0.0;
		double DeferredMs = 0.0;
	};
	struct FQueryCache
	{
		FCollisionQueryParams Params;
		uint64 Frame = MAX_uint64;
		int32 Actors = -1;
	};

	FKindStat& StatFor(const TCHAR* Kind);
	void LogStats();
	int32 CountActors() const;

	TArray<FJob> Jobs;
	TArray<FKindStat> Stats;
	uint64 BeginPlayFrame = MAX_uint64;
	int32 FramesWorked = 0;
	double WorkMs = 0.0;
	double BeginPlayTime = 0.0;
	bool bLogged = false;
	bool bStartupOver = false;
	FQueryCache GrassQuery;
	FQueryCache ForestQuery;
};

#include "World/LyudStartupQueue.h"

#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "LyudSave.h"
#include "Plants/FallenFruit.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralGrass.h"
#include "Plants/ProceduralPlant.h"

namespace
{
	TAutoConsoleVariable<int32> CVarStartupDefer(TEXT("lyud.Startup.Defer"), 1,
		TEXT("1: builders far from the player's start (grass patches) build in the frames after the world's first, nearest first. 0: all in the first frame (A/B)."));
	TAutoConsoleVariable<float> CVarStartupNearM(TEXT("lyud.Startup.NearM"), 150.f,
		TEXT("Builders within this many metres of the player's start always build in the first frame (and those whose own draw distance reaches the start)."));
	TAutoConsoleVariable<float> CVarStartupBudgetMs(TEXT("lyud.Startup.BudgetMs"), 6.f,
		TEXT("Game-thread time a frame for deferred start-up work while the game runs, ms (at least one job a frame)."));
	TAutoConsoleVariable<float> CVarStartupMenuBudgetMs(TEXT("lyud.Startup.MenuBudgetMs"), 30.f,
		TEXT("The same while the world is paused (the start menu over it), ms."));
}

ULyudStartupQueue* ULyudStartupQueue::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudStartupQueue>() : nullptr;
}

bool ULyudStartupQueue::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudStartupQueue::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudStartupQueue, STATGROUP_Tickables);
}

void ULyudStartupQueue::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// world subsystems begin play before any actor, in the same frame: every actor's BeginPlay sees this frame
	BeginPlayFrame = GFrameCounter;
	BeginPlayTime = FPlatformTime::Seconds();
}

void ULyudStartupQueue::Deinitialize()
{
	// the world goes (Continue or Load from the start menu reopens the level): the far work it never needed goes with it
	if (!Jobs.IsEmpty())
	{
		UE_LOG(LogTemp, Log, TEXT("Startup queue: world ends with %d deferred jobs not run"), Jobs.Num());
	}
	Jobs.Empty();
	GrassQuery = FQueryCache();
	ForestQuery = FQueryCache();
	Super::Deinitialize();
}

bool ULyudStartupQueue::CanDefer() const
{
	return CVarStartupDefer.GetValueOnGameThread() != 0 && IsBeginPlayFrame();
}

float ULyudStartupQueue::NearRadius()
{
	return FMath::Max(0.f, CVarStartupNearM.GetValueOnGameThread()) * 100.f;
}

bool ULyudStartupQueue::GetFocus(FVector& Out) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// a Continue or Load: the player is moved to the save's place a tick after begin play (ULyudSaveSubsystem::ApplyPending)
	if (const ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World); Saves && Saves->GetPendingPlayerLocation(*World, Out))
	{
		return true;
	}
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			Out = Pawn->GetActorLocation();
			return true;
		}
	}
	if (TActorIterator<APlayerStart> It(const_cast<UWorld*>(World)); It)
	{
		Out = It->GetActorLocation();
		return true;
	}
	return false;
}

ULyudStartupQueue::FKindStat& ULyudStartupQueue::StatFor(const TCHAR* Kind)
{
	for (FKindStat& S : Stats)
	{
		if (S.Kind == Kind || (S.Kind && Kind && FCString::Strcmp(S.Kind, Kind) == 0))
		{
			return S;
		}
	}
	FKindStat& S = Stats.AddDefaulted_GetRef();
	S.Kind = Kind;
	return S;
}

void ULyudStartupQueue::Defer(AActor* Owner, const FVector& Where, TFunction<void()>&& Work, const TCHAR* Kind)
{
	FJob& J = Jobs.AddDefaulted_GetRef();
	J.Owner = Owner;
	J.Where = Where;
	J.Work = MoveTemp(Work);
	J.Kind = Kind;
	StatFor(Kind).Deferred++;
}

void ULyudStartupQueue::NoteSync(const TCHAR* Kind, double Ms)
{
	if (!IsBeginPlayFrame())
	{
		return;
	}
	FKindStat& S = StatFor(Kind);
	S.Sync++;
	S.SyncMs += Ms;
}

void ULyudStartupQueue::LogStats()
{
	bLogged = true;
	if (Stats.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("Startup: no builder reported at begin play (none built then, or lyud.Startup.Defer 0)"));
	}
	// which builders the level holds at all: a level built without the plants (import_world.py) reports none above
	int32 NGrass = 0, NForest = 0;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AProceduralGrass> It(World); It; ++It) NGrass++;
		for (TActorIterator<AProceduralForest> It(World); It; ++It) NForest++;
	}
	UE_LOG(LogTemp, Display, TEXT("Startup: the world holds %d grass patches (herb ones included) and %d forests"), NGrass, NForest);
	for (const FKindStat& S : Stats)
	{
		UE_LOG(LogTemp, Display, TEXT("Startup: %d %s built at begin play in %.0f ms; %d deferred, built in %.0f ms over the next frames"),
			S.Sync, S.Kind ? S.Kind : TEXT("?"), S.SyncMs, S.Deferred, S.DeferredMs);
	}
	UE_LOG(LogTemp, Display, TEXT("Startup queue: deferred jobs done in %.0f ms of work over %d frames, %.1f s after begin play"),
		WorkMs, FramesWorked, FPlatformTime::Seconds() - BeginPlayTime);
}

void ULyudStartupQueue::Tick(float DeltaTime)
{
	if (!bStartupOver)
	{
		// the level's actors may begin play in a later frame than OnWorldBeginPlay (a match start): wait for them
		const UWorld* World = GetWorld();
		if (!World || !World->HasBegunPlay())
		{
			return;
		}
		bStartupOver = true;
		if (BeginPlayFrame == MAX_uint64)
		{
			BeginPlayTime = FPlatformTime::Seconds();
		}
		UE_LOG(LogTemp, Display, TEXT("Startup queue: actors began play %llu frames after the world (%d jobs deferred)"),
			BeginPlayFrame == MAX_uint64 ? 0ull : (unsigned long long)(GFrameCounter - BeginPlayFrame), Jobs.Num());
	}
	if (Jobs.IsEmpty())
	{
		if (!bLogged)
		{
			LogStats();
			Jobs.Empty(); // the queue's memory back: nothing is deferred after the first frame
		}
		return;
	}
	const UWorld* World = GetWorld();
	const bool bPaused = World && World->IsPaused();
	const double Budget = FMath::Max(0.f, (bPaused ? CVarStartupMenuBudgetMs : CVarStartupBudgetMs).GetValueOnGameThread()) * 1e-3;
	FVector Focus = FVector::ZeroVector;
	const bool bFocus = GetFocus(Focus);
	const double T0 = FPlatformTime::Seconds();
	FramesWorked++;
	do
	{
		// nearest first (the player may have been moved since begin play: a dev teleport, a loaded save)
		int32 Best = 0;
		if (bFocus)
		{
			double BestD2 = TNumericLimits<double>::Max();
			for (int32 I = 0; I < Jobs.Num(); I++)
			{
				const double D2 = FVector::DistSquared2D(Jobs[I].Where, Focus);
				if (D2 < BestD2)
				{
					BestD2 = D2;
					Best = I;
				}
			}
		}
		FJob Job = MoveTemp(Jobs[Best]);
		Jobs.RemoveAtSwap(Best, EAllowShrinking::No);
		if (Job.Owner.IsValid() && Job.Work)
		{
			const double J0 = FPlatformTime::Seconds();
			Job.Work();
			StatFor(Job.Kind).DeferredMs += (FPlatformTime::Seconds() - J0) * 1e3;
		}
	}
	while (!Jobs.IsEmpty() && FPlatformTime::Seconds() - T0 < Budget);
	WorkMs += (FPlatformTime::Seconds() - T0) * 1e3;
}

int32 ULyudStartupQueue::CountActors() const
{
	int32 N = 0;
	if (const UWorld* World = GetWorld())
	{
		for (const ULevel* Level : World->GetLevels())
		{
			N += Level ? Level->Actors.Num() : 0;
		}
	}
	return N;
}

const FCollisionQueryParams* ULyudStartupQueue::PlantGroundQuery(const UObject* WorldContext, bool bForests)
{
	ULyudStartupQueue* Self = Get(WorldContext);
	UWorld* World = Self ? Self->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	FQueryCache& C = bForests ? Self->ForestQuery : Self->GrassQuery;
	// a destroyed actor's slot in ULevel::Actors is nulled, not removed, so within a frame the count only grows, by spawns
	const int32 Actors = Self->CountActors();
	if (C.Frame == GFrameCounter && C.Actors == Actors)
	{
		return &C.Params;
	}
	// what each patch and forest gathered for itself before (ProceduralGrass.cpp / ProceduralForest.cpp Scatter)
	if (bForests)
	{
		C.Params = FCollisionQueryParams(SCENE_QUERY_STAT(ForestGround), false, nullptr);
	}
	else
	{
		C.Params = FCollisionQueryParams(SCENE_QUERY_STAT(GrassGround), false, nullptr);
	}
	for (TActorIterator<AProceduralPlant> It(World); It; ++It) C.Params.AddIgnoredActor(*It);
	for (TActorIterator<AFallenFruit> It(World); It; ++It) C.Params.AddIgnoredActor(*It);
	for (TActorIterator<AProceduralGrass> It(World); It; ++It) C.Params.AddIgnoredActor(*It);
	if (bForests)
	{
		for (TActorIterator<AProceduralForest> It(World); It; ++It) C.Params.AddIgnoredActor(*It);
	}
	C.Frame = GFrameCounter;
	C.Actors = Actors;
	return &C.Params;
}

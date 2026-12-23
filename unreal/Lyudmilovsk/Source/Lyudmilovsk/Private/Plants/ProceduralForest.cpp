#include "Plants/ProceduralForest.h"
#include "Plants/LyudPlantInstances.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CoreGlobals.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Plants/FallenFruit.h"
#include "Plants/ForestCover.h"
#include "Plants/GameCalendar.h"
#include "Plants/PlantModel.h"
#include "Plants/ProceduralGrass.h"
#include "Plants/ProceduralPlant.h"
#include "Plants/TreeBakeCache.h"
#include "World/LyudDrawDistance.h"
#include "World/LyudStartupQueue.h"
#include "HAL/PlatformTime.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "LyudSave.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<float> CVarForestLiveMaxSpeed(TEXT("lyud.Forest.LiveMaxSpeed"), -2.f,
	TEXT("No live plant is swapped in while the camera is faster than this, cm/s (below -1: the actor's LiveMaxSpeed; -1 or 0 from the console: no limit)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarForestMaxLive(TEXT("lyud.Forest.MaxLive"), -1,
	TEXT("Live plants a forest swaps in near the camera at most (below 0: the actor's MaxLive). 0 draws baked trees only."), ECVF_Scalability);
// the graphics levels (Config/DefaultScalability.ini, FoliageQuality) set these; the benchmark's lyud.Bench.Forest* knobs win when set
static TAutoConsoleVariable<float> CVarForestDistanceScale(TEXT("lyud.Forest.DistanceScale"), 1.f,
	TEXT("Forest trees are drawn out to the forest's CullDistance x this (graphics levels: Foliage)."), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarForestCastShadows(TEXT("lyud.Forest.Shadows"), 1,
	TEXT("Forest trees cast shadows (1) or not (0) (graphics levels: Foliage)."), ECVF_Scalability);
/**
 * The baked kinds are what a forest holds in memory (a grown tree's 4-LOD bake is tens of MB, and the world's forests share
 * ~40 kinds of species x age x seed), and each kind is one instanced component per forest, drawn and shadowed on its
 * own: draw calls the render thread issues whatever the resolution. Fewer seeds per species at the lower levels bake and
 * draw fewer kinds; neighbours look more alike (each tree still has its own turn and size). Read when a forest lays out its
 * trees, so a change of level takes effect at the next start of the world (relaying every forest out at once would stall).
 */
/**
 * A forest kind's bake without its nearest LOD(s): LOD 0 (every leaf and twig) is most of a kind's triangles, and at Low
 * it is drawn only within ~32 m (45 m / r.StaticMeshLODDistanceScale 1.4); from 1 a tree that near shows LOD 1 (a sixth
 * of the leaves, larger, the twigs gone). Read when a forest makes a kind's group (its start), like Variants.
 */
static TAutoConsoleVariable<int32> CVarForestBakeFirstLod(TEXT("lyud.Forest.BakeFirstLod"), 0,
	TEXT("Forest trees bake from this LOD (0 all four; 1 without LOD 0: less memory, sparser crowns near the camera); read when a forest lays out its trees, so from the next start (graphics levels: Foliage)."), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarForestVariants(TEXT("lyud.Forest.Variants"), 0,
	TEXT("At most this many seeds per species in every forest (0: each forest's own Variants, 3); read when a forest lays out its trees, so from the next start (graphics levels: Foliage)."), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarForestWindDistance(TEXT("lyud.Forest.WindDistance"), 0.f,
	TEXT("Forest trees farther than this many metres stand still: no wind in their vertices, and the virtual shadow map keeps their shadows cached (0: wind everywhere; graphics levels: Foliage)."), ECVF_Scalability);
/**
 * The trees' wind (unreal/scripts/tree_wind.py, M_PlantBark / M_PlantLeaf / M_PlantNeedle) fades to nothing 40-90 m from
 * the camera in the material itself, and from LOD 2 on (cards, ~100 m out at Epic) a tree has no motion left at all. Yet
 * every kind whose material has a world position offset is, to the renderer, a primitive that moves every frame: drawn
 * again for velocity, and drawn again into every virtual shadow map page it covers each frame (the cache keeps nothing of
 * it), whatever the per-instance wind distance does for its far trees. So a tile whose nearest tree is out of the wind's
 * reach (the wind distance as the engine applies it, at most the material's 90 m, + 30 m for a crown's height and reach)
 * turns the world position offset off for its whole kinds (bEvaluateWorldPositionOffset): nothing there moved anyway, so
 * nothing changes on screen, and the renderer may cache its shadows and skip its velocity. Back on within that reach, off
 * past it + a quarter (at least 30 m); each change re-creates the tile's components' render state, so it shares the
 * shadow distance's few tiles a frame. Also caps the per-instance wind distance where the level leaves it unlimited
 * (Cinematic's 0) at 120 m: the material shows no sway past 90 m.
 */
static TAutoConsoleVariable<int32> CVarForestStillTiles(TEXT("lyud.Forest.StillTiles"), 1,
	TEXT("Forest tiles out of the wind's reach (the wind distance, at most the material's 90 m, + 30 m) draw without world position offset: shadows cached, no velocity; nothing on screen changes (0: every tile evaluates the wind, as before)."), ECVF_Default);
/**
 * The forests' kinds near the camera sway, and the virtual shadow map draws every page under a swaying primitive again
 * every frame: in a wood that is the camera's finest shadow pages, with everything in them, each frame. Rigid keeps their
 * cached shadow pages unless a tree is moved: the trees still sway, their shadows stand still (and a page drawn later
 * may catch the leaves at another phase than its neighbour: a small step in a leaf shadow). Low only (proposed).
 */
static TAutoConsoleVariable<int32> CVarForestShadowRigid(TEXT("lyud.Forest.ShadowRigid"), 0,
	TEXT("Forest trees' shadows ignore their wind (1: the virtual shadow map keeps them cached, the shadows stand still while the trees sway; 0: they sway; graphics levels: Shadows)."), ECVF_Scalability);
/**
 * Each forest tile (~260 x 240 m) is ~4-12 instanced components, every one of them drawn again into the sun's virtual
 * shadow map: the render thread's per-primitive work and the shadow pass's draws. A tile whose nearest tree is farther
 * than this from the camera stops casting (its trees still draw); far trees' shadows are small and soft at Low anyway.
 * A tile turns its shadows off only past the distance + a quarter of it (at least 30 m), so a camera walking along the
 * line does not flick them; each change re-creates the tile's components' render state and drops their cached shadow
 * pages, so at most a few tiles change in a frame and a tile is looked at twice a second or when the camera moved 20 m.
 */
static TAutoConsoleVariable<float> CVarForestShadowDistance(TEXT("lyud.Forest.ShadowDistance"), 0.f,
	TEXT("Forest tiles whose nearest tree is farther than this many metres from the camera cast no shadow (off past it + 25%, at least 30 m; 0: every tile casts; graphics levels: Shadows)."), ECVF_Scalability);

namespace
{
	using PlantModel::Hash01;

	/** A forest looks at the camera, its bakes and its graphics level this often, seconds. */
	constexpr float ForestTickSeconds = 0.25f;
	/** lyud.Forest.ShadowDistance: a tile looks again this often, s, or when the camera moved this far, cm. */
	constexpr double ShadowCheckSeconds = 0.5;
	constexpr double ShadowCheckMoveCm = 2000.0;
	/** At most this many tiles turn their shadows on or off in one frame (each re-creates ~4-12 components' render state). */
	constexpr int32 ShadowTilesPerFrame = 2;

	/** The trees' material fades its wind out by this distance from the camera, cm (tree_wind.py, WIND_BODY's fade). */
	constexpr double WindFadeCm = 9000.0;
	/** lyud.Forest.StillTiles: a tile's reach is measured to its trees' feet; a crown stands up to ~30 m above and around one. */
	constexpr double StillMarginCm = 3000.0;
	/** lyud.Forest.StillTiles: the per-instance wind distance where the level leaves it unlimited, cm (the fade + the margin). */
	constexpr int32 WindCapCm = 12000;

	/** A benchmark knob (Bench/LyudBenchmark.cpp, registered with the module): -1 when unset or absent. */
	float ForestBenchKnob(IConsoleVariable* const& Var)
	{
		return Var ? Var->GetFloat() : -1.f;
	}
}

AProceduralForest::AProceduralForest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = ForestTickSeconds;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mix = { FForestMix() };
}

TArray<FName> AProceduralForest::GetSpeciesNames() const
{
	return PlantSpeciesLibrary::Names();
}

float AProceduralForest::CurrentDay() const
{
	return DevDay >= 0.f ? DevDay : UGameCalendar::DayOfYear(UGameCalendar::NowIn(GetWorld()));
}

uint32 AProceduralForest::BakeSeedFor(FName Species, int32 Variant) const
{
	// the same for every forest, so their kinds are shared in the cache
	return (uint32)Variant * 977u + (GetTypeHash(Species) & 0xFFFFu) + 1u;
}

int32 AProceduralForest::NumBaked() const
{
	int32 N = 0;
	for (const FGroup& G : Groups) N += G.Version >= 0 ? G.TreeIds.Num() : 0;
	return N;
}

FString AProceduralForest::DescribeState() const
{
	int32 Drawn = 0;
	for (const FGroup& G : Groups) Drawn += G.Comp.IsValid() ? G.Comp->GetInstanceCount() : 0;
	const UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr;
	return FString::Printf(TEXT("%d trees in %d kinds, %d drawn as instances, %d live; %s"), Trees.Num(), Groups.Num(), Drawn, LiveCount, Cache ? *Cache->DescribeStats() : TEXT("no bake cache"));
}

int32 AProceduralForest::GroupFor(FName Species, uint32 BakeSeed, float Age)
{
	for (int32 I = 0; I < Groups.Num(); I++)
	{
		if (Groups[I].Species == Species && Groups[I].BakeSeed == BakeSeed && FMath::IsNearlyEqual(Groups[I].Age, Age)) return I;
	}
	FGroup G;
	G.Species = Species;
	G.BakeSeed = BakeSeed;
	G.Age = Age;
	const UWorld* World = GetWorld();
	G.FirstLod = World && World->IsGameWorld() ? FMath::Clamp(CVarForestBakeFirstLod.GetValueOnGameThread(), 0, 2) : 0;
	G.bInteractive = Interactive(Species);
	UInstancedStaticMeshComponent* NewComp = NewObject<ULyudTreeInstances>(this, NAME_None, RF_Transient);
	G.Comp = NewComp;
	G.Comp->SetMobility(EComponentMobility::Movable);
	G.Comp->SetupAttachment(RootComponent);
	G.Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	G.Comp->bDisableCollision = true;
	G.Comp->SetCanEverAffectNavigation(false);
	G.Comp->bAffectDistanceFieldLighting = false;
	// trees take Lumen's light but do not bounce it: a forest in the Lumen scene costs more than it adds
	G.Comp->bAffectDynamicIndirectLighting = false;
	G.Comp->bReceivesDecals = false;
	G.Comp->bUseAsOccluder = false;
	// the outdoor sun lights channel 1 only; channel 0 is the club's lights, whose shadow work the forests' huge bounds would join
	G.Comp->LightingChannels.bChannel0 = false;
	G.Comp->LightingChannels.bChannel1 = true;
	// the graphics level's draw distance, shadows and wind (ApplyQuality keeps them up to date)
	const float Draw = GetDrawDistance();
	const int32 Shadows = QualityShadows() ? 1 : 0;
	const int32 Wind = QualityWindDistance();
	const int32 Rigid = QualityShadowRigid() ? 1 : 0;
	if (Groups.IsEmpty())
	{
		const bool bGame = World && World->IsGameWorld();
		// with a shadow distance a game's forest starts without shadows: the few near the camera turn theirs on in the
		// first frames (UpdateShadowDistance), the hundreds of far ones never re-create their components for it
		bShadowNear = !(bGame && QualityShadowDistance() > 0.f);
		// the same for the wind (lyud.Forest.StillTiles): a game's forest starts still, the near ones take the wind at once
		bWindStill = bGame && StillReach(Wind) > 0.0;
		LastShadowCheckTime = -1.0;
	}
	G.Comp->SetCullDistances(0, (int32)Draw);
	G.Comp->CastShadow = Shadows != 0 && bShadowNear;
	G.Comp->WorldPositionOffsetDisableDistance = InstanceWindDistance(Wind);
	G.Comp->bEvaluateWorldPositionOffset = !bWindStill;
	G.Comp->ShadowCacheInvalidationBehavior = Rigid != 0 ? EShadowCacheInvalidationBehavior::Rigid : EShadowCacheInvalidationBehavior::Auto;
	G.Comp->RegisterComponent();
	if (Groups.IsEmpty())
	{
		// the first kind is built with the level as it is: nothing for ApplyQuality to wait its turn for at the start
		AppliedDraw = Draw;
		AppliedShadows = Shadows;
		AppliedWind = Wind;
		AppliedRigid = Rigid;
	}
	return Groups.Add(MoveTemp(G));
}

float AProceduralForest::GetDrawDistance() const
{
	// looked up once, at the first call (FindConsoleVariable builds a string: never every tick)
	static IConsoleVariable* const Knob = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Bench.ForestCullM"));
	const float BenchM = ForestBenchKnob(Knob);
	return BenchM >= 0.f ? BenchM * 100.f : CullDistance * FMath::Max(0.05f, CVarForestDistanceScale.GetValueOnGameThread());
}

bool AProceduralForest::QualityShadows() const
{
	static IConsoleVariable* const Knob = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Bench.ForestShadows"));
	const float Bench = ForestBenchKnob(Knob);
	return Bench >= 0.f ? Bench != 0.f : CVarForestCastShadows.GetValueOnGameThread() != 0;
}

int32 AProceduralForest::QualityWindDistance() const
{
	static IConsoleVariable* const Knob = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Bench.ForestWPODisableM"));
	const float BenchM = ForestBenchKnob(Knob);
	return FMath::Max(0, FMath::RoundToInt((BenchM >= 0.f ? BenchM : CVarForestWindDistance.GetValueOnGameThread()) * 100.f));
}

float AProceduralForest::QualityShadowDistance() const
{
	return FMath::Max(0.f, CVarForestShadowDistance.GetValueOnGameThread() * 100.f);
}

bool AProceduralForest::QualityShadowRigid() const
{
	return CVarForestShadowRigid.GetValueOnGameThread() != 0;
}

int32 AProceduralForest::InstanceWindDistance(int32 WindCm) const
{
	// unlimited (0) sways nothing more than 120 m do: the material is still past 90 m
	return WindCm <= 0 && CVarForestStillTiles.GetValueOnGameThread() != 0 ? WindCapCm : WindCm;
}

double AProceduralForest::StillReach(int32 WindCm) const
{
	if (CVarForestStillTiles.GetValueOnGameThread() == 0)
	{
		return 0.0;
	}
	// the engine scales the per-instance distance by r.ViewDistanceScale when it makes the render state (docs/graphics.md);
	// the larger of the two keeps every tree that may sway on either reading, and none sways past the material's fade
	const double Set = (double)WindCm;
	const double Reach = Set > 0.0 ? FMath::Min(FMath::Max(Set, Set * (double)LyudDraw::ViewScale()), WindFadeCm) : WindFadeCm;
	return Reach + StillMarginCm;
}

void AProceduralForest::UpdateShadowDistance(const FVector& Camera)
{
	bShadowWaiting = false;
	if (!TreeBounds.IsValid)
	{
		return;
	}
	// twice a second, or sooner when the camera has moved 20 m (a waiting change asks every frame: the time is not reset)
	const double Now = GetWorld()->GetTimeSeconds();
	if (LastShadowCheckTime >= 0.0 && Now - LastShadowCheckTime < ShadowCheckSeconds
		&& FVector::DistSquared(Camera, LastShadowCheckCamera) < FMath::Square(ShadowCheckMoveCm))
	{
		return;
	}
	const double Dist2 = TreeBounds.ComputeSquaredDistanceToPoint(Camera);
	const double D = QualityShadowDistance();
	bool bWantNear = true;
	if (D > 0.0)
	{
		const double Off = D + FMath::Max(3000.0, D * 0.25);
		// hysteresis: on within D, off past D + a quarter; between, it keeps what it has
		bWantNear = bShadowNear ? Dist2 <= Off * Off : Dist2 < D * D;
	}
	// lyud.Forest.StillTiles: the wind on within the reach, off past it + a quarter (at least 30 m)
	bool bWantStill = false;
	const double Reach = StillReach(AppliedWind);
	if (Reach > 0.0)
	{
		const double Off = Reach + FMath::Max(3000.0, Reach * 0.25);
		bWantStill = bWindStill ? Dist2 >= Reach * Reach : Dist2 > Off * Off;
	}
	const bool bShadowChange = bWantNear != bShadowNear && AppliedShadows != 0;
	const bool bWindChange = bWantStill != bWindStill;
	if ((bShadowChange || bWindChange) && !Groups.IsEmpty())
	{
		// a few tiles a frame across the world: each change re-creates its kinds' render state
		static uint64 ShadowFrame = 0;
		static int32 ShadowTilesInFrame = 0;
		if (ShadowFrame != GFrameCounter)
		{
			ShadowFrame = GFrameCounter;
			ShadowTilesInFrame = 0;
		}
		if (ShadowTilesInFrame >= ShadowTilesPerFrame)
		{
			// asks again next frame (ApplyQuality puts the quarter-second beat back once nothing waits)
			bShadowWaiting = true;
			if (GetActorTickInterval() != 0.f)
			{
				SetActorTickInterval(0.f);
			}
			return;
		}
		ShadowTilesInFrame++;
		bShadowNear = bWantNear;
		bWindStill = bWantStill;
		for (FGroup& G : Groups)
		{
			if (!G.Comp.IsValid())
			{
				continue;
			}
			if (bShadowChange)
			{
				G.Comp->SetCastShadow(bShadowNear);
			}
			if (bWindChange)
			{
				G.Comp->SetEvaluateWorldPositionOffset(!bWindStill);
			}
		}
	}
	else
	{
		// the level casts no forest shadow (or nothing built): only remember where the tile stands
		bShadowNear = bWantNear;
		bWindStill = bWantStill;
	}
	LastShadowCheckTime = Now;
	LastShadowCheckCamera = Camera;
}

bool AProceduralForest::ApplyQuality(bool bForce)
{
	const float Draw = GetDrawDistance();
	const int32 Shadows = QualityShadows() ? 1 : 0;
	const int32 Wind = QualityWindDistance();
	const int32 Rigid = QualityShadowRigid() ? 1 : 0;
	const bool bChanged = Draw != AppliedDraw || Shadows != AppliedShadows || Wind != AppliedWind || Rigid != AppliedRigid;
	// a change of level: one forest a frame across the world (each resends its kinds' components, all of them in one frame
	// would stall it); a forest waiting for its frame ticks every frame until then, and does nothing else in those ticks.
	// Forced (the benchmark's knobs), or nothing built yet: now.
	static uint64 ForestQualityFrame = 0;
	const bool bNow = bForce || Groups.IsEmpty() || (bChanged && ForestQualityFrame != GFrameCounter);
	const bool bWaiting = bChanged && !bNow;
	const float Interval = bWaiting || bShadowWaiting ? 0.f : ForestTickSeconds;
	if (GetActorTickInterval() != Interval)
	{
		SetActorTickInterval(Interval);
	}
	if (!bNow || (!bChanged && !bForce))
	{
		return bWaiting;
	}
	if (!bForce && !Groups.IsEmpty())
	{
		ForestQualityFrame = GFrameCounter;
	}
	const bool bRigidChanged = Rigid != AppliedRigid;
	AppliedDraw = Draw;
	AppliedShadows = Shadows;
	AppliedWind = Wind;
	AppliedRigid = Rigid;
	const EShadowCacheInvalidationBehavior Invalidation = Rigid != 0 ? EShadowCacheInvalidationBehavior::Rigid : EShadowCacheInvalidationBehavior::Auto;
	// each setter marks the render state dirty only when its value changes: once per change of level, never per frame
	for (FGroup& G : Groups)
	{
		if (!G.Comp.IsValid())
		{
			continue;
		}
		G.Comp->SetCullDistances(0, (int32)Draw);
		LyudDraw::FitInstanced(G.Comp.Get());
		G.Comp->SetCastShadow(Shadows != 0 && bShadowNear);
		G.Comp->SetWorldPositionOffsetDisableDistance(InstanceWindDistance(Wind));
		if (bRigidChanged && G.Comp->ShadowCacheInvalidationBehavior != Invalidation)
		{
			// read when the render state is made (no setter): made again once, on the change of level
			G.Comp->ShadowCacheInvalidationBehavior = Invalidation;
			G.Comp->MarkRenderStateDirty();
		}
	}
	return false;
}

void AProceduralForest::AddTree(FName Species, FVector Location, float Age, int32 Variant, float Yaw, float Scale)
{
	// the graphics level's cap on seeds per species (only in a game: the editor's preview shows the forest as authored)
	const int32 MaxVariants = CVarForestVariants.GetValueOnGameThread();
	const UWorld* World = GetWorld();
	if (MaxVariants > 0 && World && World->IsGameWorld())
	{
		Variant = FMath::Abs(Variant) % MaxVariants;
	}
	FTree T;
	T.Species = Species;
	T.BakeSeed = BakeSeedFor(Species, Variant);
	T.Age = Age;
	T.Xf = FTransform(FRotator(0.f, Yaw, 0.f), Location, FVector(Scale));
	T.Group = GroupFor(Species, T.BakeSeed, Age);
	Groups[T.Group].TreeIds.Add(Trees.Num());
	Groups[T.Group].bInstancesAdded = false;
	TreeBounds += Location;
	Trees.Add(MoveTemp(T));
}

void AProceduralForest::Clear()
{
	for (FTree& T : Trees)
	{
		if (AProceduralPlant* P = T.Live.Get()) P->Destroy();
	}
	LiveCount = 0;
	for (FGroup& G : Groups)
	{
		if (UInstancedStaticMeshComponent* C = G.Comp.Get()) C->DestroyComponent();
	}
	Groups.Reset();
	Trees.Reset();
	TreeBounds = FBox(ForceInit);
	// a new set of trees: the next UpdateLive walks them whatever the last walk found
	bWalkSettled = false;
}

void AProceduralForest::Scatter()
{
	UWorld* World = GetWorld();
	if (!World || Mix.IsEmpty()) return;
	const FTransform Xf = GetActorTransform();
	// ignore every plant, fallen fruit, grass and forest actor: in a game world the list is shared by every forest built in the
	// same frame (ULyudStartupQueue::PlantGroundQuery, the same set: ~350 forests each walked every actor four times for it)
	FCollisionQueryParams OwnQ(SCENE_QUERY_STAT(ForestGround), false, this);
	const FCollisionQueryParams* SharedQ = bSnapToGround ? ULyudStartupQueue::PlantGroundQuery(this, true) : nullptr;
	if (bSnapToGround && !SharedQ)
	{
		for (TActorIterator<AProceduralPlant> It(World); It; ++It) OwnQ.AddIgnoredActor(*It);
		for (TActorIterator<AFallenFruit> It(World); It; ++It) OwnQ.AddIgnoredActor(*It);
		for (TActorIterator<AProceduralGrass> It(World); It; ++It) OwnQ.AddIgnoredActor(*It);
		for (TActorIterator<AProceduralForest> It(World); It; ++It) OwnQ.AddIgnoredActor(*It);
	}
	const FCollisionQueryParams& Q = SharedQ ? *SharedQ : OwnQ;
	const int32 Nx = FMath::Max(1, FMath::CeilToInt(2.f * HalfExtent.X / Spacing)), Ny = FMath::Max(1, FMath::CeilToInt(2.f * HalfExtent.Y / Spacing));
	const float KeepShare = FMath::Clamp((float)Count / (Nx * Ny), 0.f, 1.f);
	TArray<const FPlantSpecies*> Species;
	for (const FForestMix& M : Mix) Species.Add(PlantSpeciesLibrary::Find(M.Species));
	for (int32 Cy = 0; Cy < Ny; Cy++)
	{
		for (int32 Cx = 0; Cx < Nx; Cx++)
		{
			const uint32 U = (uint32)Seed;
			if (Hash01(U, Cx, Cy, 11) > KeepShare) continue;
			const FVector Local(-HalfExtent.X + (Cx + 0.5f + 0.7f * (Hash01(U, Cx, Cy, 12) - 0.5f)) * Spacing, -HalfExtent.Y + (Cy + 0.5f + 0.7f * (Hash01(U, Cx, Cy, 13) - 0.5f)) * Spacing, 0.0);
			FVector P = Xf.TransformPosition(Local);
			// the map's forest cover (Content/World/forest_cover.fcv): natural edges, glades and the thinning toward the tree line,
			// whatever the tile's rectangle; checked before the ground trace, so a thinned tile costs less
			const float Cover = bUseForestCover ? ForestCover::At(P) : 1.f;
			if (Hash01(U, Cx, Cy, 19) >= Cover) continue;
			if (bSnapToGround)
			{
				FHitResult Hit;
				if (!World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, TraceUp), P - FVector(0, 0, TraceDown), ECC_Visibility, Q)) continue;
				if (Hit.ImpactNormal.Z < MinSlopeNormalZ) continue;
				if (Hit.GetActor() && ((!BareGroundTag.IsNone() && Hit.GetActor()->ActorHasTag(BareGroundTag)) || Hit.GetActor()->ActorHasTag(TEXT("Roof")))) continue;
				P = Hit.ImpactPoint;
			}
			if (P.Z < MinWorldZ || P.Z > MaxWorldZ) continue;
			// stands: each kind is favoured by its own slow wave over the forest, so species come in patches
			float Total = 0.f;
			TArray<float, TInlineAllocator<8>> Score; // no heap allocation a tree (a forest mixes a few kinds)
			for (int32 I = 0; I < Mix.Num(); I++)
			{
				const float Wave = 0.5f + 0.5f * FMath::Sin(P.X * (0.0007f + 0.0003f * I) + P.Y * (0.0005f + 0.0002f * I) * (I % 2 ? -1.f : 1.f) + I * 2.1f + Seed);
				Score.Add(Species[I] ? Mix[I].Weight * (0.15f + 0.85f * Wave) : 0.f);
				Total += Score.Last();
			}
			if (Total <= 0.f) continue;
			float Pick = Hash01(U, Cx, Cy, 14) * Total;
			int32 Kind = 0;
			for (; Kind < Mix.Num() - 1 && Pick > Score[Kind]; Kind++) Pick -= Score[Kind];
			const FForestMix& M = Mix[Kind];
			// where the cover thins (a wood's edge, a glade, the tree line) more of the trees are young: woods spread outward
			const float YoungNow = FMath::Min(1.f, M.YoungShare + 0.5f * (1.f - Cover));
			const float Age = Hash01(U, Cx, Cy, 15) < YoungNow ? M.YoungAge : M.MatureAge;
			AddTree(M.Species, P, Age, FMath::FloorToInt(Hash01(U, Cx, Cy, 16) * Variants), Hash01(U, Cx, Cy, 17) * 360.f,
				1.f + ScaleSpread * (Hash01(U, Cx, Cy, 18) - 0.5f));
		}
	}
}

void AProceduralForest::Rebuild()
{
	const FVector Home = GetActorLocation();
	Clear();
	Scatter();
	(void)Home;
}

void AProceduralForest::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const UWorld* World = GetWorld();
	if (bPreviewInEditor && World && World->WorldType == EWorldType::Editor && Trees.IsEmpty())
	{
		Rebuild();
		BakeAll();
	}
}

void AProceduralForest::BeginPlay()
{
	Super::BeginPlay();
	if (Trees.IsEmpty())
	{
		// not deferred: the birds, animals, forest floor, winter and soundscape read the trees from the first frame on
		const double T0 = FPlatformTime::Seconds();
		Rebuild();
		if (ULyudStartupQueue* Queue = ULyudStartupQueue::Get(this))
		{
			Queue->NoteSync(TEXT("forests"), (FPlatformTime::Seconds() - T0) * 1e3);
		}
	}
	// fruit picked from its trees goes with the save (its live plants are not saved): it must not lie there again after a load
	ULyudSaveSubsystem* Saves = GetWorld() && GetWorld()->IsGameWorld() ? ULyudSaveSubsystem::Get(this) : nullptr;
	if (!Saves) return;
	Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save)
	{
		if (!Save) return;
		TMap<int32, TArray<int32>> PickedByTree;
		for (int32 I = 0; I < Trees.Num(); I++)
		{
			const FTree& T = Trees[I];
			const TArray<int32>& Picked = T.Live.IsValid() ? T.Live->PickedFruit : T.Picked;
			if (!Picked.IsEmpty()) PickedByTree.Add(I, Picked);
		}
		FLyudSaveRecord& Record = Save->Records.FindOrAdd(FName(*(TEXT("ForestFruit.") + GetFName().ToString())));
		Record.Data.Reset();
		FMemoryWriter Writer(Record.Data, true);
		Writer << PickedByTree;
	});
	Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame* Save) { ApplySavedFruit(Save); });
	// put up after the load was applied (the yards' trees come once the townsfolk live): the load's record for it now, or
	// the fruit picked in the save hung on its trees again, and the next save forgot it was picked
	ApplySavedFruit(Saves->GetAppliedSave(GetWorld()));
}

void AProceduralForest::ApplySavedFruit(const ULyudSaveGame* Save)
{
	const FLyudSaveRecord* Record = Save ? Save->Records.Find(FName(*(TEXT("ForestFruit.") + GetFName().ToString()))) : nullptr;
	if (!Record) return;
	TMap<int32, TArray<int32>> PickedByTree;
	FMemoryReader Reader(Record->Data, true);
	Reader << PickedByTree;
	if (Reader.IsError()) return;
	for (const TPair<int32, TArray<int32>>& Pair : PickedByTree)
	{
		if (!Trees.IsValidIndex(Pair.Key)) continue;
		FTree& T = Trees[Pair.Key];
		T.Picked = Pair.Value;
		if (AProceduralPlant* P = T.Live.Get())
		{
			// already swapped in before the load came through: lay its ground out again without the picked ones
			P->PickedFruit = T.Picked;
			ILyudSaveable::Execute_OnGameLoaded(P);
		}
	}
}

void AProceduralForest::EndPlay(const EEndPlayReason::Type Reason)
{
	// the save subsystem outlives the level: its hooks to this forest go with it
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnBeforeSave.RemoveAll(this);
		Saves->OnAfterLoad.RemoveAll(this);
	}
	Clear();
	Super::EndPlay(Reason);
}

void AProceduralForest::SyncBakes(float Day)
{
	UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr;
	if (!Cache) return;
	for (FGroup& G : Groups)
	{
		const FTreeBaked* B = Cache->Request(G.Species, G.BakeSeed, G.Age, Day, RebakeDays, LodDistances * 0.01, G.FirstLod);
		if (!B || B->Version == G.Version || !B->Mesh || !G.Comp.IsValid()) continue;
		G.Comp->SetStaticMesh(B->Mesh);
		G.Comp->SetMaterial(0, B->Wood);
		G.Comp->SetMaterial(1, B->Leaf);
		G.Comp->SetMaterial(2, B->Card);
		G.Comp->SetMaterial(3, B->Bloom);
		G.Comp->SetCullDistances(0, (int32)GetDrawDistance());
		if (!G.bInstancesAdded)
		{
			TArray<FTransform> Xfs;
			for (const int32 Id : G.TreeIds) Xfs.Add(Trees[Id].Xf);
			G.Comp->ClearInstances();
			const TArray<int32> Indices = G.Comp->AddInstances(Xfs, true, true);
			for (int32 K = 0; K < G.TreeIds.Num(); K++) Trees[G.TreeIds[K]].Instance = Indices.IsValidIndex(K) ? Indices[K] : INDEX_NONE;
			G.bInstancesAdded = true;
		}
		// the kind's whole component drops out of the render thread's work beyond its trees' cull (a forest tile's kinds
		// far across the map cost a frustum test, an occlusion query and draws every frame otherwise)
		LyudDraw::FitInstanced(G.Comp.Get());
		G.Version = B->Version;
		Applied++;
	}
}

void AProceduralForest::BakeAll()
{
	UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr;
	if (!Cache) return;
	SyncBakes(CurrentDay()); // asks for every kind
	Cache->BakeAllNow();
	SyncBakes(CurrentDay());
}

void AProceduralForest::SetHidden(FTree& T, bool bHidden)
{
	if (T.Group == INDEX_NONE || T.Instance == INDEX_NONE || !Groups[T.Group].Comp.IsValid()) return;
	FTransform Xf = T.Xf;
	if (bHidden) Xf.SetScale3D(FVector(0.0001));
	Groups[T.Group].Comp->UpdateInstanceTransform(T.Instance, Xf, true, false, true);
}

bool AProceduralForest::Interactive(FName Species) const
{
	const FPlantSpecies* S = PlantSpeciesLibrary::Find(Species);
	return S && !S->FruitItem.IsNone();
}

void AProceduralForest::UpdateLive(const FVector& Camera)
{
	const double Near2 = FMath::Square((double)LiveDistance), Far2 = FMath::Square((double)LiveDistance * 1.3);
	if (LiveCount == 0 && TreeBounds.IsValid && TreeBounds.ComputeSquaredDistanceToPoint(Camera) > Near2)
	{
		// no live plant to take back and the camera is farther than LiveDistance from every tree: nothing to look for.
		// (All the forests tick on the same beat, and each walked all its trees: ~100 000 distance tests in one frame, four times a second.)
		LastCamera = Camera;
		LastCameraTime = GetWorld()->GetTimeSeconds();
		return;
	}
	const int32 MaxNow = CVarForestMaxLive.GetValueOnGameThread() >= 0 ? CVarForestMaxLive.GetValueOnGameThread() : MaxLive;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bWalkSettled && Applied == WalkApplied && LiveCount == WalkLive && MaxNow == WalkMaxLive && Now - WalkTime < 2.0
		&& FVector::DistSquared(Camera, WalkCamera) < FMath::Square(50.0))
	{
		// the last walk over the trees left nothing to do (every wanted plant built, or the cap reached), and neither the camera
		// (by half a metre: a swap a few cm sooner or later does not show), the bakes nor the cap have changed since: its answer
		// stands. A player standing or looking round in a wood walked thousands of trees four times a second for nothing.
		// (Walked anyway every 2 s, for a live plant destroyed by something else.)
		LastCamera = Camera;
		LastCameraTime = Now;
		return;
	}
	// a member, so the walk four times a second allocates nothing
	TArray<TPair<double, int32>>& Wanted = WantedScratch;
	Wanted.Reset();
	for (int32 I = 0; I < Trees.Num(); I++)
	{
		FTree& T = Trees[I];
		const double D2 = FVector::DistSquared(Camera, T.Xf.GetLocation());
		const double Above = Camera.Z - T.Xf.GetLocation().Z;
		if (AProceduralPlant* P = T.Live.Get())
		{
			if (D2 > Far2 || Above > LiveMaxHeight * 1.5)
			{
				// what was picked from it stays picked when the plant is swapped in again (it lay back on the ground before)
				T.Picked = P->PickedFruit;
				P->Destroy();
				T.Live.Reset();
				LiveCount--;
				SetHidden(T, false);
			}
		}
		else if (D2 < Near2 && Above < LiveMaxHeight && (!bLiveOnlyInteractive || Groups[T.Group].bInteractive) && Groups[T.Group].Version >= 0 && T.Instance != INDEX_NONE)
		{
			Wanted.Emplace(D2, I);
		}
	}
	Wanted.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	if (LiveCount > MaxNow)
	{
		// a lighter graphics level allows fewer live plants: the farthest go back to their bakes now (once per change)
		TArray<TPair<double, int32>> LiveTrees;
		for (int32 I = 0; I < Trees.Num(); I++)
		{
			if (Trees[I].Live.IsValid())
			{
				LiveTrees.Emplace(FVector::DistSquared(Camera, Trees[I].Xf.GetLocation()), I);
			}
		}
		LiveTrees.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
		for (int32 K = 0; K < LiveTrees.Num() && LiveCount > MaxNow; K++)
		{
			FTree& T = Trees[LiveTrees[K].Value];
			T.Picked = T.Live->PickedFruit;
			T.Live->Destroy();
			T.Live.Reset();
			LiveCount--;
			SetHidden(T, false);
		}
	}
	// until the end of this walk shows it left nothing to do, the next tick walks again
	bWalkSettled = false;
	WalkCamera = Camera;
	WalkTime = Now;
	WalkMaxLive = MaxNow;
	// a camera that is flying or running past does not need a plant built under it
	double Speed = 0.0;
	if (LastCameraTime >= 0.0 && Now > LastCameraTime)
	{
		Speed = FVector::Dist(Camera, LastCamera) / (Now - LastCameraTime);
	}
	LastCamera = Camera;
	LastCameraTime = Now;
	const float Limit = CVarForestLiveMaxSpeed.GetValueOnGameThread() < -1.f ? LiveMaxSpeed : CVarForestLiveMaxSpeed.GetValueOnGameThread();
	if (Limit > 0.f && Speed > Limit)
	{
		return;
	}
	int32 Built = 0;
	UTreeBakeCache* Cache = GetWorld()->GetSubsystem<UTreeBakeCache>();
	// every forest shares the frame: where two or three meet, each built its own plant in the same frame (tens of ms
	// each); the others now wait a frame
	static uint64 LiveFrame = 0;
	static int32 LiveBuiltInFrame = 0;
	if (LiveFrame != GFrameCounter)
	{
		LiveFrame = GFrameCounter;
		LiveBuiltInFrame = 0;
	}
	for (const TPair<double, int32>& W : Wanted)
	{
		// a live plant builds its skeleton, wood and leaves in this tick: a few at most per tick, the nearest first
		if (Built >= LivePerTick || LiveBuiltInFrame >= LivePerTick) break;
		if (LiveCount >= MaxNow) break;
		// the plants' shared re-shaping budget: a swap (tens of ms) waits for a frame where the live plants and the other
		// forests have not already spent it, instead of stacking on their re-shapes; the walk stays unsettled, so the next
		// tick tries again
		if (!AProceduralPlant::ShapeBudgetLeft()) break;
		FTree& T = Trees[W.Value];
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AProceduralPlant* P = GetWorld()->SpawnActorDeferred<AProceduralPlant>(AProceduralPlant::StaticClass(), T.Xf, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!P) continue;
		P->Species = T.Species;
		P->Seed = (int32)T.BakeSeed;
		P->AgeAtStart = T.Age;
		P->bDemoGrowth = false;
		P->bSnapToGround = false;
		P->PickedFruit = T.Picked;
		UTexture2D *Albedo = nullptr, *Normal = nullptr, *Detail = nullptr;
		if (Cache && Cache->GetSpeciesTextures(T.Species, Albedo, Normal, Detail))
		{
			P->SharedBarkAlbedo = Albedo;
			P->SharedBarkNormal = Normal;
			P->SharedLeafDetail = Detail;
		}
		const double SpawnStart = FPlatformTime::Seconds();
		P->FinishSpawning(T.Xf);
		AProceduralPlant::SpendShapeBudget((FPlatformTime::Seconds() - SpawnStart) * 1000.0);
		Built++;
		LiveBuiltInFrame++;
		T.Live = P;
		LiveCount++;
		SetHidden(T, true);
	}
	// settled: every wanted plant built (none left waiting for the next tick), or no room for more under the cap
	bWalkSettled = Built == Wanted.Num() || LiveCount >= MaxNow;
	WalkApplied = Applied;
	WalkLive = LiveCount;
}

void AProceduralForest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	// waiting for its frame to take a new graphics level: only that, every frame, until its turn
	const bool bWasShadowWaiting = bShadowWaiting;
	if (ApplyQuality(false)) return;
	// a forest whose shadow change waits for a frame with room ticks every frame for it alone: its bakes and live plants
	// keep the quarter-second beat (a forest near the camera walks all its trees in UpdateLive)
	const double Now = World->GetTimeSeconds();
	const bool bBeat = !bWasShadowWaiting || LastBeatTime < 0.0 || Now - LastBeatTime >= ForestTickSeconds;
	const bool bFirstBeat = bBeat && LastBeatTime < 0.0;
	if (bBeat)
	{
		LastBeatTime = Now;
		SyncBakes(CurrentDay());
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager && !Trees.IsEmpty())
	{
		const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
		UpdateShadowDistance(Camera);
		if (bBeat)
		{
			UpdateLive(Camera);
		}
	}
	else
	{
		bShadowWaiting = false;
	}
	if (bFirstBeat && GetActorTickInterval() == ForestTickSeconds)
	{
		// the world's forests all begin in the same frame, and each beat walked every forest's bakes (and a near one's trees)
		// in that one frame four times a second: after its first beat a forest waits a share of a beat of its own (by its
		// name), and keeps the quarter-second beat from there (ApplyQuality puts the interval back at the next tick)
		SetActorTickInterval(ForestTickSeconds * (0.1f + 0.9f * PlantModel::Hash01(GetTypeHash(GetFName()), 0x5714u)));
	}
}

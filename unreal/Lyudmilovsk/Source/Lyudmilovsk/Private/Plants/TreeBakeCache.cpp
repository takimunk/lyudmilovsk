#include "Plants/TreeBakeCache.h"

#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Plants/PlantMeshes.h"
#include "Plants/PlantModel.h"
#include "Plants/PlantSpecies.h"
#include "HAL/IConsoleManager.h"
#include "Tasks/Task.h"
#include "Winter/LyudWinter.h"

/**
 * A baked kind's LOD distances x this (the forests' 15 / 55 / 150 m, a lone tree's own): below 1 the lighter LODs come
 * nearer, the cards (LOD 2, which cast no shadow) among them, so fewer leaves are drawn and fewer trees cast into the
 * virtual shadow map. On top of r.StaticMeshLODDistanceScale, for the trees alone. Read when a kind is baked: a change of
 * level reaches the kinds as they are baked again (the next start, a rebake of the season).
 */
static TAutoConsoleVariable<float> CVarTreeBakeLodDistanceScale(TEXT("lyud.Forest.LodDistanceScale"), 1.f,
	TEXT("Baked trees' LOD distances x this (below 1: lighter LODs and the shadowless cards nearer); read when a kind is baked (graphics levels: Foliage)."), ECVF_Scalability);

struct UTreeBakeCache::FJob
{
	FTreeBakeKey Key;
	float Age = 0.f;
	float Day = 0.f;
	FPlantSpecies Species;
	PlantMeshes::FTreePrep Prep;
	bool bRebake = false;
	/** The date jumped far from this bake's: the old one shows the wrong season, so it is redone first and without the usual pauses. */
	bool bUrgent = false;
	bool bSpread = true;
};

const FTreeBaked* UTreeBakeCache::Request(FName Species, uint32 Seed, float Age, float Day, float RebakeDays, const FVector& LodDistances, int32 FirstLod, bool bSpread)
{
	const FTreeBakeKey Key{ Species, Seed, FMath::RoundToInt(Age * 10.f), FMath::Clamp(FirstLod, 0, 3) };
	FTreeBaked* Have = FindOrRevive(Key);
	if (Have) Have->LastAsked = FPlatformTime::Seconds();
	// days apart round the year: day 365 and day 2 are three days apart, not 363 (every kind of the world was rebaked at
	// once, as urgent, at each new year)
	const float Apart = Have ? FMath::Abs(Day - Have->Day) : 0.f;
	const float DaysApart = FMath::Min(Apart, FMath::Max(0.f, 365.f - Apart));
	const bool bStale = Have && DaysApart > RebakeDays;
	// between rebakes the colours follow the date (materials only): a timelapse's crowns turn smoothly instead of every
	// RebakeDays at once. A quarter of a day is ~1% of an autumn's turn; at most a few kinds a frame (a jump of the calendar
	// recolours every kind of the world over a few frames, not in one)
	if (Have && Have->Mesh)
	{
		const float CApart = FMath::Abs(Day - Have->ColourDay);
		if (FMath::Min(CApart, FMath::Max(0.f, 365.f - CApart)) >= 0.25f)
		{
			if (ColourFrame != GFrameCounter)
			{
				ColourFrame = GFrameCounter;
				ColoursThisFrame = 0;
			}
			if (ColoursThisFrame < 8)
			{
				if (const FPlantSpecies* CS = PlantSpeciesLibrary::Find(Species))
				{
					ColoursThisFrame++;
					ApplyColours(*Have, *CS, Seed, Day);
				}
			}
		}
	}
	if ((!Have || bStale) && !Queued.Contains(Key))
	{
		const FPlantSpecies* S = PlantSpeciesLibrary::Find(Species);
		if (!S) return nullptr;
		TSharedPtr<FJob> Job = MakeShared<FJob>();
		Job->Key = Key;
		Job->Age = FMath::RoundToFloat(Age * 10.f) / 10.f;
		Job->Day = Day;
		Job->Species = *S;
		Job->bRebake = bStale;
		Job->bUrgent = bStale && DaysApart > UrgentDays;
		Job->bSpread = Have ? Have->bSpread : bSpread;
		Queued.Add(Key);
		if (!LodsOf.Contains(Key)) LodsOf.Add(Key, LodDistances);
		if (Job->bUrgent)
		{
			UrgentJobs++;
			Wanted.Insert(Job, 0);
		}
		else
		{
			Wanted.Add(Job);
		}
	}
	return Have;
}

void UTreeBakeCache::Touch(FName Species, uint32 Seed, float Age, int32 FirstLod)
{
	if (FTreeBaked* Have = FindOrRevive(FTreeBakeKey{ Species, Seed, FMath::RoundToInt(Age * 10.f), FMath::Clamp(FirstLod, 0, 3) }))
	{
		Have->LastAsked = FPlatformTime::Seconds();
	}
}

FTreeBaked* UTreeBakeCache::FindOrRevive(const FTreeBakeKey& Key)
{
	if (FTreeBaked* Have = Baked.Find(Key))
	{
		return Have;
	}
	FLetGo* Gone = LetGo.Find(Key);
	if (!Gone)
	{
		return nullptr;
	}
	// a let-go kind whose mesh and materials are still alive is drawn by somebody (or awaits the garbage collector): take it
	// back as it is. Before, a tree near the camera for five minutes (its far tree hidden but still holding the bake), or a
	// forest whose tick paused, was rebaked when it came back: a new mesh of the same kind next to the old one until it swapped, and
	// the bake's seconds of worker time again, on every pass of the same route.
	UStaticMesh* Mesh = Gone->Mesh.Get();
	UMaterialInstanceDynamic *Wood = Gone->Wood.Get(), *Leaf = Gone->Leaf.Get(), *Card = Gone->Card.Get(), *Bloom = Gone->Bloom.Get();
	if (!Mesh || !Wood || !Leaf || !Card || !Bloom)
	{
		LetGo.Remove(Key);
		return nullptr;
	}
	FTreeBaked& Back = Baked.Add(Key);
	Back.Mesh = Mesh;
	Back.Wood = Wood;
	Back.Leaf = Leaf;
	Back.Card = Card;
	Back.Bloom = Bloom;
	Back.Day = Gone->Day;
	Back.Version = Gone->Version;
	Back.bSpread = Gone->bSpread;
	for (int32 I = 0; I < 4; I++) Back.Triangles[I] = Gone->Triangles[I];
	for (UObject* O : { (UObject*)Mesh, (UObject*)Wood, (UObject*)Leaf, (UObject*)Card, (UObject*)Bloom }) KeepAlive.Add(O);
	LodsOf.Add(Key, Gone->Lods);
	LetGo.Remove(Key);
	Revived++;
	return &Back;
}

void UTreeBakeCache::Launch(const TSharedPtr<FJob>& Job)
{
	Running++;
	RunningAtomic++;
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, Job]()
	{
		Job->Prep = PlantMeshes::PrepareTreeBake(Job->Species, Job->Key.Seed, Job->Age, Job->Day, Job->Key.FirstLod);
		{
			FScopeLock Lock(&FinishedLock);
			Finished.Add(Job);
		}
		RunningAtomic--;
	});
}

UTreeBakeCache::FSpeciesAssets& UTreeBakeCache::AssetsFor(const FPlantSpecies& S)
{
	FSpeciesAssets& A = Assets.FindOrAdd(S.Name);
	if (!A.Albedo)
	{
		// one bark and one leaf texture per species, whatever the seed
		UTexture2D *Albedo = nullptr, *Normal = nullptr;
		PlantMeshes::BuildBarkTextures(this, S, 1u, Albedo, Normal);
		A.Albedo = Albedo;
		A.Normal = Normal;
		A.Detail = PlantMeshes::BuildLeafDetail(this, S.Leaf);
		// the maps here are not reflected, so the garbage collector cannot see what they hold: keep it alive by hand
		KeepAlive.Add(A.Albedo);
		KeepAlive.Add(A.Normal);
		KeepAlive.Add(A.Detail);
		A.Card = PlantMeshes::BuildFoliageCard(this, S.Leaf);
		KeepAlive.Add(A.Card);
		if (S.Blossom.Form != EPlantBlossomForm::None)
		{
			A.Bloom = PlantMeshes::BuildBlossomAtlas(this, S.Blossom);
			KeepAlive.Add(A.Bloom);
		}
	}
	return A;
}

bool UTreeBakeCache::EnsureSpeciesTextures(const FPlantSpecies& Species, UTexture2D*& Albedo, UTexture2D*& Normal, UTexture2D*& LeafDetail)
{
	const FSpeciesAssets& A = AssetsFor(Species);
	if (!A.Albedo || !A.Normal || !A.Detail) return false;
	Albedo = A.Albedo;
	Normal = A.Normal;
	LeafDetail = A.Detail;
	return true;
}

void UTreeBakeCache::Finish(FJob& Job)
{
	const double T0 = FPlatformTime::Seconds();
	const FPlantSpecies& S = Job.Species;
	if (!BarkMaterial)
	{
		BarkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Plants/M_PlantBark.M_PlantBark"));
		LeafMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Plants/M_PlantLeaf.M_PlantLeaf"));
		NeedleMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Plants/M_PlantNeedle.M_PlantNeedle"));
		UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!BarkMaterial) BarkMaterial = Basic;
		if (!LeafMaterial) LeafMaterial = Basic;
		if (!NeedleMaterial) NeedleMaterial = LeafMaterial;
	}
	const double TexStart = FPlatformTime::Seconds();
	FSpeciesAssets& A = AssetsFor(S);
	const double MeshStart = FPlatformTime::Seconds();
	const FVector* L = LodsOf.Find(Job.Key);
	const double LodScale = FMath::Clamp((double)CVarTreeBakeLodDistanceScale.GetValueOnGameThread(), 0.25, 4.0);
	const FVector Lods = (L ? *L : FVector(45.0, 120.0, 300.0)) * LodScale;
	PlantMeshes::FTreeBake Bake = PlantMeshes::FinishTreeBake(this, S, Job.Key.Seed, MoveTemp(Job.Prep), FVector3f(Lods));
	const double MeshMs = (FPlatformTime::Seconds() - MeshStart) * 1000.0;
	UE_LOG(LogTemp, Verbose, TEXT("TREEBAKE %s: prepare %.0f ms (worker), textures %.0f ms, mesh %.0f ms (%d/%d/%d/%d tris)"), *S.Name.ToString(), Job.Prep.Ms, (MeshStart - TexStart) * 1000.0, MeshMs, Bake.Triangles[0], Bake.Triangles[1], Bake.Triangles[2], Bake.Triangles[3]);
	KeepAlive.Add(Bake.Mesh);

	FTreeBaked& Out = Baked.FindOrAdd(Job.Key);
	// a rebake lets go of the older mesh: a component still drawing it keeps it alive by its own reference until it
	// swaps, then the garbage collector frees it (before, every rebake of every kind kept a full 4-LOD mesh forever)
	if (Out.Mesh) KeepAlive.RemoveSingleSwap(Out.Mesh, EAllowShrinking::No);
	if (!Out.Wood)
	{
		Out.Wood = UMaterialInstanceDynamic::Create(BarkMaterial, this);
		Out.Leaf = UMaterialInstanceDynamic::Create(S.Leaf.Form == EPlantLeafForm::Needle ? NeedleMaterial.Get() : LeafMaterial.Get(), this);
		KeepAlive.Add(Out.Wood);
		KeepAlive.Add(Out.Leaf);
		// from LOD2 on, leaves are cards cut out by their alpha: the needle material with the species' spray
		Out.Card = UMaterialInstanceDynamic::Create(NeedleMaterial, this);
		KeepAlive.Add(Out.Card);
		Out.Card->SetTextureParameterValue(TEXT("LeafDetail"), A.Card);
		// a baked tree sways and leans with the wind like the live one: its instance is the tree, so its foot is the instance's
		Out.Card->SetScalarParameterValue(TEXT("SwayAmp"), S.Sway);
		Out.Card->SetScalarParameterValue(TEXT("WeightMin"), 0.5f);
		Out.Card->SetScalarParameterValue(TEXT("Bend"), S.WindBend);
		Out.Card->SetScalarParameterValue(TEXT("Flutter"), 0.f);
		Out.Wood->SetTextureParameterValue(TEXT("BarkAlbedo"), A.Albedo);
		Out.Wood->SetTextureParameterValue(TEXT("BarkNormal"), A.Normal);
		Out.Wood->SetVectorParameterValue(TEXT("Color"), S.Bark.RidgeColour);
		Out.Wood->SetVectorParameterValue(TEXT("TwigColour"), S.Bark.TwigColour);
		Out.Wood->SetVectorParameterValue(TEXT("BaseRidge"), S.Bark.BaseRidgeColour);
		Out.Wood->SetVectorParameterValue(TEXT("BaseFurrow"), S.Bark.BaseFurrowColour);
		Out.Wood->SetScalarParameterValue(TEXT("SwayAmp"), S.Sway);
		Out.Wood->SetScalarParameterValue(TEXT("Bend"), S.WindBend);
		// the flowers (slot 3): the leaf material with the blossom atlas, still (a baked tree does not sway)
		Out.Bloom = UMaterialInstanceDynamic::Create(LeafMaterial, this);
		KeepAlive.Add(Out.Bloom);
		if (A.Bloom) Out.Bloom->SetTextureParameterValue(TEXT("LeafDetail"), A.Bloom);
		Out.Bloom->SetScalarParameterValue(TEXT("SwayAmp"), S.Sway);
		Out.Bloom->SetScalarParameterValue(TEXT("WeightMin"), 0.45f);
		Out.Bloom->SetScalarParameterValue(TEXT("Bend"), S.WindBend);
		Out.Bloom->SetScalarParameterValue(TEXT("Flutter"), 0.f);
		Out.Leaf->SetTextureParameterValue(TEXT("LeafDetail"), A.Detail);
		Out.Leaf->SetScalarParameterValue(TEXT("SwayAmp"), S.Sway);
		Out.Leaf->SetScalarParameterValue(TEXT("WeightMin"), 0.45f);
		Out.Leaf->SetScalarParameterValue(TEXT("Bend"), S.WindBend);
		Out.Leaf->SetScalarParameterValue(TEXT("Flutter"), 0.6f);
	}
	Out.Mesh = Bake.Mesh;
	Out.Day = Job.Day;
	Out.bSpread = Job.bSpread;
	ApplyColours(Out, S, Job.Key.Seed, Job.Day);
	Out.Version = NextVersion++;
	Out.LastAsked = FPlatformTime::Seconds();
	for (int32 I = 0; I < 4; I++) Out.Triangles[I] = Bake.Triangles[I];
	Queued.Remove(Job.Key);
	LetGo.Remove(Job.Key);
	if (Job.bUrgent) UrgentJobs--;

	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	FinishMs += Ms;
	PrepareMs += Job.Prep.Ms;
	WorstFinishMs = FMath::Max(WorstFinishMs, Ms);
	Done++;
	for (int32 I = 0; I < 4; I++) TotalTris[I] += Bake.Triangles[I];
	// the next one waits eight times as long as this took; after a jump of the calendar, no wait at all
	NextFinishTime = UrgentJobs > 0 ? 0.0 : FPlatformTime::Seconds() + Ms * 8.0 * 0.001;
}

void UTreeBakeCache::ApplyColours(FTreeBaked& Out, const FPlantSpecies& S, uint32 Seed, float Day)
{
	if (!Out.Wood || !Out.Leaf || !Out.Card || !Out.Bloom) return;
	Out.ColourDay = Day;
	const PlantModel::FFarColours C = PlantModel::FarColours(S, Seed, Day, Out.Day);
	// where the winter runs, the bark takes the branches' snow from MPC_LyudWinter as it is now (docs/winter.md): the
	// calendar's guess baked in here would keep every far tree's wood white from December to March, snow or none
	Out.Wood->SetScalarParameterValue(TEXT("Snow"), ULyudWinterSubsystem::SnowOnBranches(GetWorld(), -1.f) < 0.f ? C.Snow : 0.f);
	Out.Wood->SetVectorParameterValue(TEXT("TwigColour"), C.Twig);
	if (C.bBloom) Out.Bloom->SetVectorParameterValue(TEXT("Color"), C.BloomTint);
	for (UMaterialInstanceDynamic* M : { Out.Leaf.Get(), Out.Card.Get() })
	{
		M->SetVectorParameterValue(TEXT("Color"), C.Crown);
		M->SetVectorParameterValue(TEXT("ColorEarly"), C.Early);
		M->SetVectorParameterValue(TEXT("ColorLate"), C.Late);
		// a forest's kind: each tree its own place between them by where it stands (M_PlantLeaf's PerTree hash)
		M->SetScalarParameterValue(TEXT("PerTree"), Out.bSpread ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("Spread"), Out.bSpread ? 1.f : 0.f);
		M->SetScalarParameterValue(TEXT("Variety"), Out.bSpread ? C.Variety : 0.f);
	}
	Out.Card->SetScalarParameterValue(TEXT("Thin"), C.Thin);
}

void UTreeBakeCache::Deinitialize()
{
	// the workers hold a pointer to this
	while (RunningAtomic.Load() > 0) FPlatformProcess::Sleep(0.002f);
	Super::Deinitialize();
}

static TAutoConsoleVariable<float> CVarTreeBakeEvictSeconds(TEXT("lyud.Plants.BakeEvictSeconds"), 300.f,
	TEXT("A baked tree kind nobody has asked for in this many seconds is let go (0 = keep every kind for the whole game, the old behaviour)."), ECVF_Default);

static TAutoConsoleVariable<int32> CVarTreeBakeWorkers(TEXT("lyud.Plants.BakeWorkers"), 0,
	TEXT("Worker threads preparing baked tree kinds at most, twice as many after a jump of the calendar (0: the cache's own, 3). ")
	TEXT("Each prepared kind holds its four LODs' mesh descriptions (hundreds of MB for a grown tree) until the game thread ")
	TEXT("takes it, and at most twice the workers wait so: fewer workers, a lower peak of memory and fewer cores taken from ")
	TEXT("the game, the forests filling in more slowly at the start (graphics levels: Foliage, Low 1, Medium 2)."),
	ECVF_Scalability);

void UTreeBakeCache::NoLongerDrawn(const UStaticMesh* Mesh)
{
	const float After = CVarTreeBakeEvictSeconds.GetValueOnGameThread();
	if (!Mesh || After <= 0.f) return;
	// A swap is rare (a user changing kinds), so a walk of the held kinds is fine. After a change of graphics level every
	// lone tree moved to a kind of the new FirstLod and the old kinds stayed held for the whole delay next to the new ones;
	// now they go about half a minute after the last swap. Another user still drawing the kind keeps it by asking for it
	// (its LastAsked moves on again), or, if it does not ask, takes it back from LetGo while its own reference holds it.
	const double Soon = FPlatformTime::Seconds() - FMath::Max(0.0, (double)After - 30.0);
	for (TPair<FTreeBakeKey, FTreeBaked>& B : Baked)
	{
		if (B.Value.Mesh.Get() == Mesh)
		{
			B.Value.LastAsked = FMath::Min(B.Value.LastAsked, Soon);
			return;
		}
	}
}

void UTreeBakeCache::EvictUnused(double Now)
{
	// before, every kind ever baked stayed for the whole game: a lone tree that grew a year older, a garden that rose and
	// went, a seedling kind of last season, each kept a 4-LOD mesh and four MIDs. Users ask for theirs on every re-shape or
	// sync (seconds apart), and a component still drawing a dropped mesh keeps it alive by its own reference until it swaps.
	// A dropped kind is remembered weakly (FLetGo): while a component still draws it, asking again takes it back instead of
	// baking a duplicate. Entries whose mesh the garbage collector has freed are forgotten here.
	for (auto It = LetGo.CreateIterator(); It; ++It)
	{
		if (!It.Value().Mesh.IsValid()) It.RemoveCurrent();
	}
	const float After = CVarTreeBakeEvictSeconds.GetValueOnGameThread();
	if (After <= 0.f) return;
	for (auto It = Baked.CreateIterator(); It; ++It)
	{
		FTreeBaked& B = It.Value();
		if (Now - B.LastAsked < After || Queued.Contains(It.Key())) continue;
		for (UObject* O : { (UObject*)B.Mesh.Get(), (UObject*)B.Wood.Get(), (UObject*)B.Leaf.Get(), (UObject*)B.Card.Get(), (UObject*)B.Bloom.Get() })
		{
			if (O) KeepAlive.RemoveSingleSwap(O, EAllowShrinking::No);
		}
		FLetGo& Gone = LetGo.Add(It.Key());
		Gone.Mesh = B.Mesh.Get();
		Gone.Wood = B.Wood.Get();
		Gone.Leaf = B.Leaf.Get();
		Gone.Card = B.Card.Get();
		Gone.Bloom = B.Bloom.Get();
		Gone.Day = B.Day;
		Gone.Version = B.Version;
		Gone.bSpread = B.bSpread;
		for (int32 I = 0; I < 4; I++) Gone.Triangles[I] = B.Triangles[I];
		const FVector* Lods = LodsOf.Find(It.Key());
		Gone.Lods = Lods ? *Lods : FVector(45.0, 120.0, 300.0);
		LodsOf.Remove(It.Key());
		It.RemoveCurrent();
		Evicted++;
	}
}

void UTreeBakeCache::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextEvictCheck)
	{
		NextEvictCheck = Now + 10.0;
		EvictUnused(Now);
	}
	Running = RunningAtomic.Load();
	// the graphics level's worker count (read every tick: a change of level takes at the next launch, running ones finish)
	const int32 LevelWorkers = CVarTreeBakeWorkers.GetValueOnGameThread();
	const int32 BaseWorkers = LevelWorkers > 0 ? FMath::Min(LevelWorkers, 8) : FMath::Max(MaxWorkers, 1);
	const int32 Workers = UrgentJobs > 0 ? BaseWorkers * 2 : BaseWorkers;
	// a prepared kind holds its four mesh descriptions (hundreds of MB for a grown tree) until the game thread takes it,
	// one a frame at most and with pauses between: the workers outran it at the start of a game and after a jump of the
	// calendar, and every kind of the world waited prepared at once. No more are prepared than a few can wait.
	int32 Waiting = 0;
	{
		FScopeLock Lock(&FinishedLock);
		Waiting = Finished.Num();
	}
	while (Running < Workers && Running + Waiting < Workers * 2 && !Wanted.IsEmpty())
	{
		TSharedPtr<FJob> Job = Wanted[0];
		Wanted.RemoveAt(0);
		Launch(Job);
	}
	if (FPlatformTime::Seconds() < NextFinishTime) return;
	TSharedPtr<FJob> Job;
	{
		FScopeLock Lock(&FinishedLock);
		if (!Finished.IsEmpty())
		{
			Job = Finished[0];
			Finished.RemoveAt(0);
		}
	}
	if (Job) Finish(*Job);
}

bool UTreeBakeCache::GetSpeciesTextures(FName Species, UTexture2D*& Albedo, UTexture2D*& Normal, UTexture2D*& LeafDetail) const
{
	const FSpeciesAssets* A = Assets.Find(Species);
	if (!A || !A->Albedo || !A->Normal || !A->Detail) return false;
	Albedo = A->Albedo;
	Normal = A->Normal;
	LeafDetail = A->Detail;
	return true;
}

void UTreeBakeCache::BakeAllNow()
{
	while (!Wanted.IsEmpty())
	{
		TSharedPtr<FJob> Job = Wanted[0];
		Wanted.RemoveAt(0);
		Job->Prep = PlantMeshes::PrepareTreeBake(Job->Species, Job->Key.Seed, Job->Age, Job->Day, Job->Key.FirstLod);
		Finish(*Job);
	}
	for (;;)
	{
		TSharedPtr<FJob> Job;
		{
			FScopeLock Lock(&FinishedLock);
			if (!Finished.IsEmpty()) { Job = Finished[0]; Finished.RemoveAt(0); }
		}
		if (!Job)
		{
			if (RunningAtomic.Load() == 0) break;
			FPlatformProcess::Sleep(0.002f);
			continue;
		}
		Finish(*Job);
	}
}

FString UTreeBakeCache::DescribeStats() const
{
	return FString::Printf(TEXT("%d kinds baked, %d held, %d let go (%d taken back while still drawn, %d remembered weakly) (%d queued or running); avg %.0f ms on a worker, %.0f ms on the game thread (worst %.0f); triangles in all kinds by LOD %dk/%dk/%dk/%dk"), Done, Baked.Num(), Evicted, Revived, LetGo.Num(), NumPending(),
		Done ? PrepareMs / Done : 0.0, Done ? FinishMs / Done : 0.0, WorstFinishMs, TotalTris[0] / 1000, TotalTris[1] / 1000, TotalTris[2] / 1000, TotalTris[3] / 1000);
}

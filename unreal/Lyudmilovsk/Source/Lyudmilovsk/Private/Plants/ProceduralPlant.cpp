#include "Plants/ProceduralPlant.h"
#include "World/LyudDrawDistance.h"
#include "Audio/LyudSoundscape.h"
#include "NpcDialogue.h"
#include "Winter/LyudWinter.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Plants/FallenFruit.h"
#include "Plants/GameCalendar.h"
#include "Plants/PlantHerb.h"
#include "Plants/PlantMeshes.h"
#include "Plants/TreeBakeCache.h"
#include "StaticMeshResources.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeExit.h"
#include "Tasks/Task.h"
#include <atomic>

/**
 * A plant whose bake only shows from at least this far is baked without LOD 0. LOD 0 shows nearer than 15 m (to the naked
 * eye), so any lone tree that turns into its bake beyond that never draws it, and LOD 0 is most of a bake (a grown maple's
 * 4-LOD bake is ~30 MB): the town's 98 street maples (summary at 35 m) held 2.5 GB of bakes, mostly LOD 0 nobody saw, at every
 * graphics level (memreport 2026-12-04, Low: 17.3 GB footprint). Through the binoculars (up to x4.2) a tree 35-63 m away may
 * show its LOD 1 where LOD 0 would have been picked; 100 m here gives the old behaviour.
 */
static TAutoConsoleVariable<float> CVarPlantFarOnlyBakeM(TEXT("lyud.Plants.FarOnlyBakeM"), 30.f,
	TEXT("A lone plant whose bake shows only beyond this many metres is baked without LOD 0 (100 = old behaviour, memory heavy)."), ECVF_Default);

/**
 * The nearest LOD such a far-only bake keeps: 1 (the default) drops LOD 0 only; 2 (graphics levels: Foliage, Low) drops LOD 1
 * too, the bigger part of what is left (branches to the first order, a third of LOD 0's leaf clusters, against LOD 2's
 * cards). The bake's LOD 1 shows from the summary distance (35 m for the town's trees) to 55 m, at Low's
 * r.StaticMeshLODDistanceScale 1.4 only to 39 m, so at Low LOD 2 takes those few metres; LOD 2 and 3 cast no shadow (from
 * the bake's LOD 2 on, PlantMeshes), so these trees' shadows end at the summary distance too: shadow draws the render thread
 * saves with the memory. Read when a plant asks for its bake: a change of level reaches each tree at its next re-shape.
 */
static TAutoConsoleVariable<int32> CVarPlantFarBakeFirstLod(TEXT("lyud.Plants.FarBakeFirstLod"), 1,
	TEXT("A lone plant baked without its near LODs (lyud.Plants.FarOnlyBakeM) keeps LOD 1 (1) or starts at LOD 2 (2; less memory, no shadow beyond its summary distance). Graphics levels: Foliage."), ECVF_Scalability);

static TAutoConsoleVariable<int32> CVarPlantAsyncShape(TEXT("lyud.Plants.AsyncShape"), 1,
	TEXT("1: a live plant's full-detail re-shape (a lone tree turning from its bake to its full shape as the camera comes near, a day's step, its wood) evaluates its skeleton and builds its wood's vertices on a worker, then shows them on the game thread a few frames later (the same shape). 0: all of it on the game thread in one frame, as before (2-50 ms a tree)."), ECVF_Default);

/**
 * A lone tree's full-detail re-shape made on a worker: everything in it is an owned copy (the skeleton is shared, never
 * changed in place), no UObject is touched there. The plant polls it from Tick; a plant gone meanwhile just drops its
 * reference and the worker's finishes alone.
 */
struct FPlantShapeJob
{
	TSharedPtr<FPlantSkeleton, ESPMode::ThreadSafe> Skel;
	FPlantSeason Season, Prev;
	FPlantBark Bark;
	float Age = 0.f, Day = 0.f;
	uint32 Seed = 0;
	/** AProceduralPlant::ShapeGen when launched: any Apply since outdates it. */
	uint32 Gen = 0;
	bool bPrev = false, bWood = false, bWoodDue = false;
	FPlantSkeleton::FInstances Out;
	TSharedPtr<PlantMeshes::FWoodPrep, ESPMode::ThreadSafe> Wood;
	double WorkerMs = 0.0;
	std::atomic<bool> bDone{ false };
};

static TAutoConsoleVariable<float> CVarPlantShapeBudget(TEXT("lyud.Plants.ShapeBudgetMs"), 3.f,
	TEXT("Milliseconds a frame the live plants spend re-shaping (one always runs); the rest wait for the next frames. Running past a garden turned dozens from their bake to the full shape in one frame: a freeze of a minute. Graphics levels: Foliage."), ECVF_Scalability);

namespace
{
	/** How far a dropped fruit may roll from where it fell before it settles (AFallenFruit: at most a few seconds). */
	constexpr float FruitRollCm = 1000.f;
}

namespace
{
	/**
	 * The fruit skin's noise and dots are the same for every tree: painted once in the transient package and rooted (a
	 * 128 px texture), not built inside the first plant that asked and lost with it, then painted again by the next one.
	 */
	TWeakObjectPtr<UTexture2D> GFruitDetail;

	/**
	 * A tree's leaf cluster, single falling leaf, fruit, blossom cluster and blossom atlas depend on its species only (none
	 * takes the seed): every plant built its own before, the town's 98 street maples 98 identical copies of each. Built
	 * once per species in the transient package (no plant's lifetime pins it) and shared. Rooted for the whole game: they are
	 * small (a few hundred triangles, a 256 px atlas, one set per species of the library), and when only the plants kept them
	 * alive, the last live tree of a species going (a forest's live trees come and go with the camera) let the garbage
	 * collector take them and the next one built them again, every time the route passed that way.
	 */
	TMap<FName, TWeakObjectPtr<UStaticMesh>> GLeafClusters;
	TMap<FName, TWeakObjectPtr<UStaticMesh>> GSingleLeaves;
	TMap<FName, TWeakObjectPtr<UStaticMesh>> GFruits;
	TMap<FName, TWeakObjectPtr<UStaticMesh>> GBlossoms;
	TMap<FName, TWeakObjectPtr<UTexture2D>> GBlossomAtlases;

	template <typename T, typename FBuild>
	T* SharedBySpecies(TMap<FName, TWeakObjectPtr<T>>& Cache, FName Species, FBuild Build)
	{
		if (T* Found = Cache.FindRef(Species).Get())
		{
			return Found;
		}
		T* Made = Build(GetTransientPackage());
		if (Made)
		{
			Made->AddToRoot();
		}
		Cache.Add(Species, Made);
		return Made;
	}

	/**
	 * The distance beyond which a lone tree stands still, cm: the forests' own (lyud.Forest.WindDistance, per graphics
	 * level), so a street tree and a forest tree at the same range look alike. A swaying tree that casts a shadow
	 * invalidates its virtual shadow map pages every frame; a still one is drawn into the cache once. Looked up once
	 * (FindConsoleVariable builds a string); 0 when the knob is missing or 0 (wind everywhere, as before).
	 */
	int32 TreeWindDistance()
	{
		static IConsoleVariable* const Knob = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Forest.WindDistance"));
		return Knob ? FMath::Max(0, FMath::RoundToInt(Knob->GetFloat() * 100.f)) : 0;
	}

	/** A bed plant, pot or hedge flutters only this near, cm: a quarter-strength leaf flutter is sub-pixel well before it. */
	constexpr int32 HerbWindDistance = 3000;

	/**
	 * A herb's state: by its age and the day, or pinned to a growth (AProceduralPlant::SetGrowth, Growth >= 0); withered:
	 * browned through, a third of the leaves gone, no flowers or fruit (a key of its own, so the mesh changes once).
	 */
	PlantHerbs::FState ProceduralPlantHerbState(const FPlantSpecies& S, uint32 Seed, float Age, float Day, float Growth, bool bIsWithered)
	{
		PlantHerbs::FState St = Growth >= 0.f ? PlantHerbs::GrownState(S, Seed, Growth, Day) : PlantHerbs::State(S, Seed, Age, Day);
		if (bIsWithered && St.bAlive)
		{
			St.Wither = 1.f;
			St.Bloom = 0.f;
			St.Present = FMath::Min(St.Present, 0.65f);
			St.LeafColour = S.AutumnLeafColourLate;
			St.Key = HashCombineFast(St.Key, 0x57A1Du);
		}
		return St;
	}

	/** Scene 01's outside sun lights channel 1 only; channel 0 keeps the default lights too. */
	void ProceduralPlantOutdoorLighting(UPrimitiveComponent* C)
	{
		C->LightingChannels.bChannel0 = true;
		C->LightingChannels.bChannel1 = true;
		C->SetCanEverAffectNavigation(false);
	}

	UInstancedStaticMeshComponent* MakeInstanced(AActor* Owner, FName Name, USceneComponent* Parent)
	{
		UInstancedStaticMeshComponent* ISM = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		ISM->SetupAttachment(Parent);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->bDisableCollision = true;
		ISM->SetMobility(EComponentMobility::Movable);
		ProceduralPlantOutdoorLighting(ISM);
		return ISM;
	}

	void SetInstances(UInstancedStaticMeshComponent* ISM, const TArray<FTransform>& T)
	{
		// ClearInstances resends the component's render state even when it holds nothing: a far tree's every re-shape emptied
		// its ten empty leaf, litter, fruit and bloom components again (and a herb's tree parts)
		if (T.IsEmpty() && ISM->GetInstanceCount() == 0)
		{
			return;
		}
		ISM->ClearInstances();
		if (!T.IsEmpty())
		{
			ISM->AddInstances(T, false, false, false);
			// those with an end cull (the blossoms) drop out whole beyond it
			LyudDraw::FitInstanced(ISM);
		}
	}

	/** Camera distances where a lone plant's far bake drops to its LOD 1, 2 and 3, m. */
	const FVector FarBakeLods(15.0, 55.0, 150.0);

	int32 NumTriangles(const UStaticMesh* Mesh)
	{
		const FStaticMeshRenderData* RD = Mesh ? Mesh->GetRenderData() : nullptr;
		return RD && RD->LODResources.Num() ? RD->LODResources[0].GetNumTriangles() : 0;
	}
}

AProceduralPlant::AProceduralPlant()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BarkMat(TEXT("/Game/Plants/M_PlantBark.M_PlantBark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LeafMat(TEXT("/Game/Plants/M_PlantLeaf.M_PlantLeaf"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> NeedleMat(TEXT("/Game/Plants/M_PlantNeedle.M_PlantNeedle"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FruitMat(TEXT("/Game/Plants/M_PlantFruit.M_PlantFruit"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	CrownEllipsoid = Sphere.Object;
	CrownCone = Cone.Object;
	BaseMaterial = Basic.Object;
	BarkMaterialAsset = BarkMat.Object ? BarkMat.Object : Basic.Object;
	LeafMaterialAsset = LeafMat.Object ? LeafMat.Object : Basic.Object;
	NeedleMaterialAsset = NeedleMat.Object ? NeedleMat.Object : LeafMaterialAsset;
	FruitMaterialAsset = FruitMat.Object ? FruitMat.Object : Basic.Object;

	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Wood = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wood"));
	Wood->SetupAttachment(Body);
	Wood->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wood->SetMobility(EComponentMobility::Movable);
	ProceduralPlantOutdoorLighting(Wood);
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		LeafComponents.Add(MakeInstanced(this, *FString::Printf(TEXT("Leaves%d"), K), Body));
		LeafComponents[K]->NumCustomDataFloats = 1;
	}
	FruitComponent = MakeInstanced(this, TEXT("Fruit"), Body);
	FruitComponent->SetStaticMesh(Sphere.Object);
	FruitComponent->NumCustomDataFloats = FPlantSkeleton::FInstances::FruitDataFloats;
	BloomComponent = MakeInstanced(this, TEXT("Bloom"), Body);
	BloomComponent->NumCustomDataFloats = 1;
	BloomComponent->SetCastShadow(false);
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		UInstancedStaticMeshComponent* Litter = MakeInstanced(this, *FString::Printf(TEXT("Litter%d"), K), RootComponent);
		Litter->SetCastShadow(false);
		LitterComponents.Add(Litter);
		UInstancedStaticMeshComponent* Air = MakeInstanced(this, *FString::Printf(TEXT("Falling%d"), K), RootComponent);
		Air->SetCastShadow(false);
		// the falling leaves move every frame: out of the distance fields and Lumen's scene (perf checklist)
		Air->bAffectDistanceFieldLighting = false;
		Air->bAffectDynamicIndirectLighting = false;
		FallingComponents.Add(Air);
	}

	FarTree = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FarTree"));
	FarTree->SetupAttachment(Body);
	FarTree->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarTree->SetMobility(EComponentMobility::Movable);
	FarTree->SetVisibility(false);
	ProceduralPlantOutdoorLighting(FarTree);
	SummaryTrunk = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SummaryTrunk"));
	SummaryCrown = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SummaryCrown"));
	for (UStaticMeshComponent* C : { SummaryTrunk.Get(), SummaryCrown.Get() })
	{
		C->SetupAttachment(RootComponent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetVisibility(false);
		ProceduralPlantOutdoorLighting(C);
	}
	SummaryTrunk->SetStaticMesh(Cylinder.Object);
	Herb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Herb"));
	Herb->SetupAttachment(Body);
	PotMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pot"));
	PotMesh->SetupAttachment(RootComponent);
	for (UStaticMeshComponent* C : { Herb.Get(), PotMesh.Get() })
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetVisibility(false);
		ProceduralPlantOutdoorLighting(C);
	}
	SummaryCrown->SetStaticMesh(Sphere.Object);

	TrunkCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("TrunkCollision"));
	TrunkCollision->SetupAttachment(RootComponent);
	TrunkCollision->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	TrunkCollision->SetCanEverAffectNavigation(false);
}

AProceduralPlant::~AProceduralPlant() = default;

TArray<FName> AProceduralPlant::GetSpeciesNames() const
{
	return PlantSpeciesLibrary::Names();
}

const FPlantSpecies& AProceduralPlant::GetSpecies() const
{
	const FPlantSpecies* S = PlantSpeciesLibrary::Find(Species);
	return S ? *S : PlantSpeciesLibrary::All()[0];
}

bool AProceduralPlant::IsHerb() const
{
	return GetSpecies().Herb.Form != EPlantHerbForm::None;
}

EPlantPot AProceduralPlant::PotKind() const
{
	if (Pot != EPlantPot::Auto) return Pot;
	// outdoors a plant grows in the ground unless it is given a pot
	const FPlantSpecies& S = GetSpecies();
	return !S.bIndoor ? EPlantPot::None : S.Pot != EPlantPot::Auto ? S.Pot : EPlantPot::Terracotta;
}

float AProceduralPlant::PotSize() const
{
	if (PotDiameter > 0.f) return PotDiameter;
	const FPlantSpecies& S = GetSpecies();
	return S.PotDiameter > 0.f ? S.PotDiameter * 100.f : FMath::Clamp(S.Herb.Spread * 60.f, 12.f, 40.f);
}

void AProceduralPlant::ApplyPot()
{
	const EPlantPot Kind = PotKind();
	const float D = PotSize();
	if (Kind == BuiltPot && D == BuiltPotSize && (Kind == EPlantPot::None || PotStaticMesh))
	{
		return;
	}
	BuiltPot = Kind;
	BuiltPotSize = D;
	if (Kind == EPlantPot::None)
	{
		PotMesh->SetVisibility(false);
		Body->SetRelativeLocation(FVector::ZeroVector);
		return;
	}
	if (!PotMaterial)
	{
		PotMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		SoilMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		SoilMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.035f, 0.025f, 0.018f));
		SoilMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.95f);
	}
	const FLinearColor Colour = Kind == EPlantPot::Ceramic ? FLinearColor(0.025f, 0.09f, 0.06f) : Kind == EPlantPot::White ? FLinearColor(0.75f, 0.75f, 0.72f)
		: FLinearColor(0.33f, 0.11f, 0.05f);
	PotMaterial->SetVectorParameterValue(TEXT("Color"), Colour);
	PotMaterial->SetScalarParameterValue(TEXT("Roughness"), Kind == EPlantPot::Ceramic ? 0.25f : Kind == EPlantPot::White ? 0.5f : 0.9f);
	PotStaticMesh = PlantHerbs::BuildPot(this, D);
	PotMesh->SetStaticMesh(PotStaticMesh);
	PotMesh->SetMaterial(0, PotMaterial);
	PotMesh->SetMaterial(1, SoilMaterial);
	PotMesh->SetMaterial(2, SoilMaterial);
	PotMesh->SetVisibility(true);
	Body->SetRelativeLocation(FVector(0.f, 0.f, PlantHerbs::PotSoilZ(D)));
}

float AProceduralPlant::GetAge() const
{
	if (DevAge >= 0.f)
	{
		return DevAge;
	}
	if (PinnedGrowth >= 0.f)
	{
		// a garden's growth on the species' own scale: a herb's MatureYears, a tree near its full height at 1
		const FPlantSpecies& S = GetSpecies();
		return S.Herb.Form != EPlantHerbForm::None ? PinnedGrowth * FMath::Max(S.Herb.MatureYears, 0.05f) : PinnedGrowth * 3.f / FMath::Max(S.GrowthRate, 0.01f);
	}
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return EditorPreviewAge >= 0.f ? EditorPreviewAge : AgeAtStart;
	}
	if (bDemoGrowth)
	{
		const float F = FMath::Clamp(((float)UGameCalendar::GameSeconds(World) - DemoDelay) / FMath::Max(DemoSeconds, 0.1f), 0.f, 1.f);
		return FMath::Lerp(AgeAtStart, FMath::Max(DemoTargetAge, AgeAtStart), F);
	}
	const UGameCalendar* Calendar = World->GetSubsystem<UGameCalendar>();
	const FDateTime Start = Calendar ? Calendar->StartDate : GetDefault<UGameCalendar>()->StartDate;
	return AgeAtStart + (float)UGameCalendar::YearsBetween(Start, UGameCalendar::NowIn(World));
}

FDateTime AProceduralPlant::CurrentDate() const
{
	const UWorld* World = GetWorld();
	return UGameCalendar::NowIn(World) + FTimespan::FromDays(DemoDaysPerSecond * UGameCalendar::GameSeconds(World));
}

float AProceduralPlant::CurrentDay() const
{
	if (DevDay >= 0.f)
	{
		return DevDay;
	}
	if (PinnedGrowth >= 0.f && PinnedDay >= 0.f)
	{
		return PinnedDay;
	}
	const UWorld* World = GetWorld();
	if ((!World || !World->IsGameWorld()) && EditorPreviewDay >= 0.f)
	{
		return EditorPreviewDay;
	}
	return UGameCalendar::DayOfYear(CurrentDate());
}

FPlantSummary AProceduralPlant::GetSummary() const
{
	return PlantModel::Summary(GetSpecies(), (uint32)Seed, GetAge(), CurrentDay());
}

bool AProceduralPlant::WantsSummary() const
{
	if (IsHerb())
	{
		return false;
	}
	if (bForceSummary || GetSpecies().bPreferBake)
	{
		return true;
	}
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager)
	{
		return false;
	}
	return FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) > SummaryDistance;
}

int32 AProceduralPlant::FarBakeFirstLod() const
{
	// its bake is drawn only beyond SummaryDistance: the nearest LOD (every branch and leaf cluster: most of the mesh, tens
	// of MB for a grown tree, held once per lone tree for the whole game) never shows and is not made. A tree drawn baked
	// at any distance (forced, a species that prefers its bake, a preview's ShowAt) has all four, as in the editor.
	const UWorld* World = GetWorld();
	const bool bFarOnly = World && World->IsGameWorld() && !bForceSummary && !bFullBake && !GetSpecies().bPreferBake && SummaryDistance >= 100.f * CVarPlantFarOnlyBakeM.GetValueOnGameThread();
	return bFarOnly ? FMath::Clamp(CVarPlantFarBakeFirstLod.GetValueOnGameThread(), 1, 2) : 0;
}

void AProceduralPlant::EnsureMeshes()
{
	if (!CrownMaterial)
	{
		WoodMaterial = UMaterialInstanceDynamic::Create(BarkMaterialAsset, this);
		Wood->SetMaterial(0, WoodMaterial);
		SummaryTrunk->SetMaterial(0, WoodMaterial);
		LeafMaterials.Reset();
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			LeafMaterials.Add(UMaterialInstanceDynamic::Create(LeafMaterialAsset, this));
		}
		FruitMaterial = UMaterialInstanceDynamic::Create(FruitMaterialAsset, this);
		FruitComponent->SetMaterial(0, FruitMaterial);
		BloomMaterial = UMaterialInstanceDynamic::Create(LeafMaterialAsset, this);
		BloomComponent->SetMaterial(0, BloomMaterial);
		LitterMaterials.Reset();
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			LitterMaterials.Add(UMaterialInstanceDynamic::Create(LeafMaterialAsset, this));
			LitterComponents[K]->SetMaterial(0, LitterMaterials[K]);
			FallingComponents[K]->SetMaterial(0, LeafMaterials[K]);
		}
		CrownMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		CrownMaterial->SetScalarParameterValue(TEXT("Roughness"), 0.85f);
		SummaryCrown->SetMaterial(0, CrownMaterial);
	}
	if (BuiltSpecies != Species || BuiltSeed != Seed || !Skeleton->IsBuilt() || !LeafMesh)
	{
		const FPlantSpecies& S = GetSpecies();
		// a new object: a worker may still be evaluating the old one (ShapeJob)
		Skeleton = MakeShared<FPlantSkeleton, ESPMode::ThreadSafe>();
		Skeleton->Build(S, (uint32)Seed);
		UTexture2D* Albedo = nullptr;
		UTexture2D* Normal = nullptr;
		UTexture2D* Detail = SharedLeafDetail;
		if (SharedBarkAlbedo && SharedBarkNormal)
		{
			Albedo = SharedBarkAlbedo;
			Normal = SharedBarkNormal;
		}
		else
		{
			// a lone plant takes its species' textures from the world's bake cache, as a forest's live tree is handed them
			// and as its own far bake is drawn: every plant painted its own bark tile and leaf detail before (two 256 x 512
			// textures a tree, a birch's 512 x 1024, tens of ms each to paint)
			UTexture2D *CacheAlbedo = nullptr, *CacheNormal = nullptr, *CacheDetail = nullptr;
			UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr;
			if (Cache && Cache->EnsureSpeciesTextures(S, CacheAlbedo, CacheNormal, CacheDetail))
			{
				Albedo = CacheAlbedo;
				Normal = CacheNormal;
				if (!Detail)
				{
					Detail = CacheDetail;
				}
			}
			else
			{
				PlantMeshes::BuildBarkTextures(this, S, (uint32)Seed, Albedo, Normal);
			}
		}
		BarkAlbedo = Albedo;
		BarkNormal = Normal;
		LeafDetail = Detail ? Detail : PlantMeshes::BuildLeafDetail(this, S.Leaf);
		LeafMesh = SharedBySpecies(GLeafClusters, S.Name, [&S](UObject* Outer) { return PlantMeshes::BuildLeafCluster(Outer, S); });
		SummaryCrown->SetStaticMesh(S.bConicalCrown && CrownCone ? CrownCone.Get() : CrownEllipsoid.Get());
		SingleLeafMesh = SharedBySpecies(GSingleLeaves, S.Name, [&S](UObject* Outer) { return PlantMeshes::BuildSingleLeaf(Outer, S); });
		if (!FruitDetail)
		{
			FruitDetail = GFruitDetail.Get();
			if (!FruitDetail)
			{
				FruitDetail = PlantMeshes::BuildFruitDetail(GetTransientPackage());
				if (FruitDetail)
				{
					FruitDetail->AddToRoot();
				}
				GFruitDetail = FruitDetail.Get();
			}
		}
		if (S.FruitSize > 0.f)
		{
			FruitMesh = SharedBySpecies(GFruits, S.Name, [&S](UObject* Outer) { return PlantMeshes::BuildFruit(Outer, S); });
			FruitComponent->SetStaticMesh(FruitMesh);
		}
		if (S.Blossom.Form != EPlantBlossomForm::None)
		{
			BloomMesh = SharedBySpecies(GBlossoms, S.Name, [&S](UObject* Outer) { return PlantMeshes::BuildBlossom(Outer, S); });
			BloomAtlas = SharedBySpecies(GBlossomAtlases, S.Name, [&S](UObject* Outer) { return PlantMeshes::BuildBlossomAtlas(Outer, S.Blossom); });
			BloomComponent->SetStaticMesh(BloomMesh);
			// a flower is a pixel or two beyond ~1000 of its own sizes: not drawn past that
			const FPlantBlossom& Bl = S.Blossom;
			const float Extent = Bl.Size * 100.f * (Bl.Form == EPlantBlossomForm::Blossom ? Bl.Spread : 1.f);
			BloomComponent->SetCullDistances(0, FMath::Clamp(Extent * 1000.f, 3000.f, 9000.f));
			BloomMaterial->SetTextureParameterValue(TEXT("LeafDetail"), BloomAtlas);
			// flowers swing with their twigs and flutter a little, like leaves
			BloomMaterial->SetScalarParameterValue(TEXT("SwayAmp"), S.Sway);
			BloomMaterial->SetScalarParameterValue(TEXT("Flutter"), 1.f);
			BloomMaterial->SetScalarParameterValue(TEXT("Bend"), S.bIndoor ? 0.f : S.WindBend);
			BloomMaterial->SetScalarParameterValue(TEXT("FootFromActor"), 1.f);
		}
		else
		{
			BloomMesh = nullptr;
			BloomComponent->SetStaticMesh(nullptr);
		}
		FruitMaterial->SetTextureParameterValue(TEXT("FruitDetail"), FruitDetail);
		FruitMaterial->SetVectorParameterValue(TEXT("GroundUnripe"), S.FruitUnripeColour);
		FruitMaterial->SetVectorParameterValue(TEXT("GroundRipe"), S.FruitGroundColour);
		FruitMaterial->SetVectorParameterValue(TEXT("BlushColour"), S.FruitColour);
		GroundGrid.Reset();
		Falling.Reset();

		// needle cards are masked by their texture's alpha; blades are cut out in the geometry
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			LeafMaterials[K] = UMaterialInstanceDynamic::Create(S.Leaf.Form == EPlantLeafForm::Needle ? NeedleMaterialAsset.Get() : LeafMaterialAsset.Get(), this);
			FallingComponents[K]->SetMaterial(0, LeafMaterials[K]);
		}
		WoodMaterial->SetTextureParameterValue(TEXT("BarkAlbedo"), BarkAlbedo);
		WoodMaterial->SetTextureParameterValue(TEXT("BarkNormal"), BarkNormal);
		WoodMaterial->SetVectorParameterValue(TEXT("Color"), S.Bark.RidgeColour); // when the plant materials are missing
		WoodMaterial->SetVectorParameterValue(TEXT("TwigColour"), S.Bark.TwigColour);
		WoodMaterial->SetScalarParameterValue(TEXT("SwayAmp"), S.bIndoor ? 0.f : S.Sway);
		WoodMaterial->SetScalarParameterValue(TEXT("Bend"), S.bIndoor ? 0.f : S.WindBend);
		// indoors the rain does not wet it (the plant materials darken and gloss by MPC_LyudWeather.FloorWeather's wetness)
		const float Outdoor = S.bIndoor ? 0.f : 1.f;
		WoodMaterial->SetScalarParameterValue(TEXT("Outdoor"), Outdoor);
		BloomMaterial->SetScalarParameterValue(TEXT("Outdoor"), Outdoor);
		for (UMaterialInstanceDynamic* M : LeafMaterials) M->SetScalarParameterValue(TEXT("Outdoor"), Outdoor);
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			// leaves on the tree swing with their twigs and flutter; the litter lies still
			LeafMaterials[K]->SetScalarParameterValue(TEXT("SwayAmp"), S.bIndoor ? 0.f : S.Sway);
			LeafMaterials[K]->SetScalarParameterValue(TEXT("Flutter"), S.bIndoor ? 0.f : 1.f);
			// its instances are the tree's leaf clusters: the tree's foot is the actor's place, and the whole crown leans with the wind
			LeafMaterials[K]->SetScalarParameterValue(TEXT("Bend"), S.bIndoor ? 0.f : S.WindBend);
			LeafMaterials[K]->SetScalarParameterValue(TEXT("FootFromActor"), 1.f);
			LitterMaterials[K]->SetScalarParameterValue(TEXT("SwayAmp"), 0.f);
			LitterMaterials[K]->SetScalarParameterValue(TEXT("Flutter"), 0.f);
		}
		WoodMaterial->SetVectorParameterValue(TEXT("BaseRidge"), S.Bark.BaseRidgeColour);
		WoodMaterial->SetVectorParameterValue(TEXT("BaseFurrow"), S.Bark.BaseFurrowColour);
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			LeafMaterials[K]->SetTextureParameterValue(TEXT("LeafDetail"), LeafDetail);
			LeafComponents[K]->SetStaticMesh(LeafMesh);
			LeafComponents[K]->SetMaterial(0, LeafMaterials[K]);
			LitterMaterials[K]->SetTextureParameterValue(TEXT("LeafDetail"), LeafDetail);
			LitterComponents[K]->SetStaticMesh(SingleLeafMesh);
			FallingComponents[K]->SetStaticMesh(SingleLeafMesh);
		}
		BuiltSpecies = Species;
		BuiltSeed = Seed;
		WoodAge = -1.f;
	}
}

void AProceduralPlant::ApplyHerb(float Age, float Day)
{
	const FPlantSpecies& S = GetSpecies();
	if (BuiltSpecies != Species || BuiltSeed != Seed || HerbMaterials.Num() != PlantHerbs::NumSlots)
	{
		// the tree's parts stay empty; its textures and materials are made once for the species
		for (UInstancedStaticMeshComponent* L : LeafComponents) SetInstances(L, {});
		for (UInstancedStaticMeshComponent* L : LitterComponents) SetInstances(L, {});
		for (UInstancedStaticMeshComponent* L : FallingComponents) SetInstances(L, {});
		SetInstances(FruitComponent, {});
		SetInstances(BloomComponent, {});
		Falling.Reset();
		PendingDrops.Reset();
		Skeleton = MakeShared<FPlantSkeleton, ESPMode::ThreadSafe>();
		LeafMesh = nullptr;
		// a herb's leaf texture and flower atlas depend on its species only: painted once and shared with every bed plant,
		// grass patch and forest floor kind of the species (each plant's own UPROPERTY keeps them alive)
		HerbLeafTexture = PlantHerbs::SharedLeafTexture(S);          // null for a species with plain leaves
		HerbFlowerAtlas = S.Herb.Flower != EPlantFlowerForm::None ? PlantHerbs::SharedFlowerAtlas(S) : nullptr;
		HerbMaterials.Reset();
		for (int32 K = 0; K < PlantHerbs::NumSlots; K++)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LeafMaterialAsset, this);
			// a herb outdoors stirs in the wind a little (the leaf material's own flutter); indoors it is still
			M->SetScalarParameterValue(TEXT("SwayAmp"), 0.f);
			M->SetScalarParameterValue(TEXT("Flutter"), S.bIndoor || S.Herb.Form == EPlantHerbForm::Column ? 0.f : 0.25f);
			M->SetScalarParameterValue(TEXT("Outdoor"), S.bIndoor ? 0.f : 1.f);
			HerbMaterials.Add(M);
		}
		UTexture2D* LeafVeins = HerbLeafTexture.Get();
		if (!LeafVeins)
		{
			// plain leaves: the blade's veins, one texture per species (every bed plant painted its own before)
			LeafVeins = PlantMeshes::SharedLeafDetail(S);
		}
		HerbMaterials[PlantHerbs::Leaves]->SetTextureParameterValue(TEXT("LeafDetail"), LeafVeins);
		HerbMaterials[PlantHerbs::Stems]->SetVectorParameterValue(TEXT("Color"), S.Herb.StemColour);
		if (HerbFlowerAtlas)
		{
			HerbMaterials[PlantHerbs::Flowers]->SetTextureParameterValue(TEXT("LeafDetail"), HerbFlowerAtlas);
		}
		for (int32 K = 0; K < PlantHerbs::NumSlots; K++)
		{
			Herb->SetMaterial(K, HerbMaterials[K]);
		}
		// beds and pots are small: gone beyond the distance they would be a few pixels
		// a hedge is part of the street and stays
		const float Cull = S.CrownBox.X > 0.f ? 0.f : S.bIndoor ? 4000.f : 9000.f;
		Herb->SetCullDistance(Cull);
		Herb->LDMaxDrawDistance = Cull;
		Herb->SetCastShadow(true);
		// its flutter would redraw its virtual shadow map pages every frame out to its cull distance (a hedge: forever)
		Herb->SetWorldPositionOffsetDisableDistance(HerbWindDistance);
		BuiltSpecies = Species;
		BuiltSeed = Seed;
		HerbKey = 0;
	}
	Wood->SetVisibility(false);
	FarTree->SetVisibility(false);
	FruitComponent->SetVisibility(false);
	BloomComponent->SetVisibility(false);
	for (UInstancedStaticMeshComponent* L : LeafComponents) L->SetVisibility(false);
	SetActorHiddenInGame(false);

	// pinned by a garden (SetGrowth) unless developer mode holds an age
	const PlantHerbs::FState St = ProceduralPlantHerbState(S, (uint32)Seed, Age, Day, DevAge >= 0.f ? -1.f : PinnedGrowth, bWithered);
	// frost browns the leaves; a patterned blade keeps its pattern under the browning
	const FLinearColor Frost(0.12f, 0.07f, 0.03f);
	const FLinearColor Leaf = PlantHerbs::LeafTextureCarriesColour(S) ? FLinearColor::White : St.LeafColour;
	HerbMaterials[PlantHerbs::Leaves]->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Leaf, Frost, St.Wither));
	HerbMaterials[PlantHerbs::Stems]->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(S.Herb.StemColour, Frost, St.Wither));
	// a hedge's flower section is its shaded inside
	HerbMaterials[PlantHerbs::Flowers]->SetVectorParameterValue(TEXT("Color"), S.CrownBox.X > 0.f ? St.LeafColour * 0.3f
		: FMath::Lerp(FLinearColor::White, Frost * 2.f, St.Wither));
	if (St.Key != HerbKey || !HerbMesh)
	{
		const double T0 = FPlatformTime::Seconds();
		PlantHerbs::FHerbGeometry G;
		float Height = 0.f, Radius = 0.f;
		PlantHerbs::Build(S, (uint32)Seed, St, G, Height, Radius);
		HerbMesh = PlantHerbs::BuildMesh(this, HerbMesh, *FString::Printf(TEXT("SM_Herb_%s"), *S.Name.ToString()), G);
		if (Herb->GetStaticMesh() != HerbMesh)
		{
			Herb->SetStaticMesh(HerbMesh);
		}
		Herb->MarkRenderStateDirty();
		HerbBuildMs = (float)((FPlatformTime::Seconds() - T0) * 1000.0);
		HerbKey = St.Key;
		LastHeight = Height;
		LastReach = Radius;
		LastLeaves = G.Tris[PlantHerbs::Leaves].Num();
		LastLitter = 0;
		LastFruit = 0;
	}
	Herb->SetVisibility(St.bAlive);
	// a pot and a hedge are solid; a herb in a bed is walked through
	const bool bPot = PotKind() != EPlantPot::None;
	const bool bHedge = S.CrownBox.X > 0.f;
	const float D = bHedge ? 100.f * FMath::Min(S.CrownBox.X, S.CrownBox.Y) * FMath::Clamp(LastReach / (0.5f * S.CrownBox.Y), 0.3f, 1.f) : PotSize();
	TrunkCollision->SetCollisionEnabled(bPot || bHedge ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bPot || bHedge)
	{
		const float HalfH = FMath::Max(0.5f * ((bPot ? PlantHerbs::PotSoilZ(D) : 0.f) + LastHeight * 100.f), 0.5f * D);
		SetTrunkCapsule(0.5f * D, HalfH);
	}
	ShownAge = Age;
	ShownDay = Day;
	bShownSummary = false;
}

void AProceduralPlant::SetTrunkCapsule(float Radius, float HalfHeight)
{
	// SetCapsuleSize rebuilds the body setup, rescales the physics body, tests overlaps and resends the render state whatever
	// the values: every re-shape of every plant did it, though a tree's trunk changes size only as it grows (far trees, herbs
	// and pots re-shaped with the same size nearly always)
	const FVector2f Want(Radius, HalfHeight);
	if (Want != TrunkCapsuleShown)
	{
		TrunkCapsuleShown = Want;
		TrunkCollision->SetCapsuleSize(Radius, HalfHeight);
	}
	TrunkCollision->SetRelativeLocation(FVector(0, 0, HalfHeight));
}

bool AProceduralPlant::FallsSinceLastSeason(float Age, float Day) const
{
	return Day > LastSeasonDay && Day - LastSeasonDay < 10.f && FMath::Abs(Age - ShownAge) < 1.f;
}

void AProceduralPlant::Apply(float Age, float Day, bool bSummary, bool bWood, FPlantShapeJob* Ready)
{
	ShapeGen++;
	ApplyPot();
	if (IsHerb())
	{
		ApplyHerb(Age, Day);
		return;
	}
	Herb->SetVisibility(false);
	EnsureMeshes();
	// the graphics level's wind distance for every swaying part (checked at each re-shape, never per frame; the setter is
	// called only when the value differs, so the components are resent once per change of level)
	{
		const int32 Wind = TreeWindDistance();
		if (FarTree->WorldPositionOffsetDisableDistance != Wind)
		{
			FarTree->SetWorldPositionOffsetDisableDistance(Wind);
			Wood->SetWorldPositionOffsetDisableDistance(Wind);
			BloomComponent->SetWorldPositionOffsetDisableDistance(Wind);
			for (UInstancedStaticMeshComponent* L : LeafComponents) L->SetWorldPositionOffsetDisableDistance(Wind);
		}
	}
	const FPlantSpecies& S = GetSpecies();
	const FPlantSeason Season = PlantModel::Season(S, (uint32)Seed, Day);
	const FPlantSummary Sum = PlantModel::Summary(S, (uint32)Seed, Age, Day);
	// far away the tree is its bake (the forests' kind): real branches and, further off, cards of its
	// own leaves; until the bake is ready it stays in full detail
	const FTreeBaked* Far = nullptr;
	if (bSummary)
	{
		if (UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr)
		{
			const float BakeAge = FMath::Max(1.f, FMath::RoundToFloat(Age));
			const int32 FirstLod = FarBakeFirstLod();
			Far = Cache->Request(Species, (uint32)Seed, BakeAge, Day, 5.f, FarBakeLods, FirstLod, false);
			if (!Far && !GetWorld()->IsGameWorld())
			{
				Cache->BakeAllNow();
				Far = Cache->Request(Species, (uint32)Seed, BakeAge, Day, 5.f, FarBakeLods, FirstLod, false);
			}
		}
		if (!Far || !Far->Mesh)
		{
			Far = nullptr;
			bSummary = false;
		}
	}

	// where the winter runs the bark takes the branches' snow from MPC_LyudWinter as it is now (it shows the larger of the two:
	// a value set here stayed till the next re-shape, white wood under needles the wind had already shaken bare)
	WoodMaterial->SetScalarParameterValue(TEXT("Snow"), ULyudWinterSubsystem::SnowOnBranches(GetWorld(), -1.f) < 0.f ? Season.Snow : 0.f);
	// a dead tree's wood greys as it stands
	WoodMaterial->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor(0.82f, 0.82f, 0.86f, 1.f), FLinearColor::White, Sum.Vigour > 0.f ? 1.f : 0.f));
	// past its snag years it is gone
	const bool bGone = PlantModel::IsGone(S, (uint32)Seed, Age);
	SetActorHiddenInGame(bGone);
	TrunkCollision->SetCollisionEnabled(bGone ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		LeafMaterials[K]->SetVectorParameterValue(TEXT("Color"), Season.Colour[K]);
		LeafComponents[K]->SetVisibility(!bSummary);
	}
	FruitMaterial->SetVectorParameterValue(TEXT("Color"), Season.FruitColour);
	FruitMaterial->SetScalarParameterValue(TEXT("Ripeness"), Season.FruitRipeness);
	const FLinearColor Brown(0.1f, 0.06f, 0.025f);
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		LitterMaterials[K]->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Season.Colour[K], Brown, 0.35f));
		LitterComponents[K]->SetVisibility(!bSummary);
	}
	Wood->SetVisibility(!bSummary);
	FruitComponent->SetVisibility(!bSummary);
	BloomComponent->SetVisibility(!bSummary && BloomMesh != nullptr);
	BloomMaterial->SetVectorParameterValue(TEXT("Color"), Season.BloomTint);
	// in bloom the thin twigs take on the colour of the flowers (as a baked tree's do): a haze of catkins that the few drawn ones do not give
	{
		const float Mix = S.Blossom.Form != EPlantBlossomForm::None ? FMath::Min(1.f, S.Blossom.FarTint * Season.Bloom * 0.8f) : 0.f;
		WoodMaterial->SetVectorParameterValue(TEXT("TwigColour"), FMath::Lerp(S.Bark.TwigColour, Season.BloomLook, Mix));
	}
	SummaryTrunk->SetVisibility(false);
	SummaryCrown->SetVisibility(false);
	FarTree->SetVisibility(bSummary);

	if (bSummary)
	{
		// level 0: no branches at all, just the summary's height, width and colour
		for (UInstancedStaticMeshComponent* L : LeafComponents) SetInstances(L, {});
		for (UInstancedStaticMeshComponent* L : LitterComponents) SetInstances(L, {});
		SetInstances(FruitComponent, {});
		SetInstances(BloomComponent, {});
		LastBloom = 0;
		if (Far->Version != FarVersion || FarTree->GetStaticMesh() != Far->Mesh)
		{
			// the kind drawn till now (another age or FirstLod) may have no other user: the cache lets it go soon unless asked
			UStaticMesh* Before = FarTree->GetStaticMesh();
			if (Before && Before != Far->Mesh)
			{
				if (UTreeBakeCache* Cache = GetWorld() ? GetWorld()->GetSubsystem<UTreeBakeCache>() : nullptr)
				{
					Cache->NoLongerDrawn(Before);
				}
			}
			FarTree->SetStaticMesh(Far->Mesh);
			FarTree->SetMaterial(0, Far->Wood);
			FarTree->SetMaterial(1, Far->Leaf);
			FarTree->SetMaterial(2, Far->Card);
			FarTree->SetMaterial(3, Far->Bloom);
			FarVersion = Far->Version;
		}
	}
	else
	{
		// in play, leaves that let go since the last re-shape fly down as falling leaves
		const bool bGame = GetWorld() && GetWorld()->IsGameWorld();
		const bool bSincePrev = bGame && FallsSinceLastSeason(Age, Day);
		// made on a worker from this same skeleton, age, day and previous season (StartShapeJob), or here
		if (Ready && (Ready->Skel.Get() != &Skeleton.Get() || Ready->Age != Age || Ready->Day != Day || Ready->bPrev != bSincePrev))
		{
			Ready = nullptr;
		}
		FPlantSkeleton::FInstances Evaluated;
		if (!Ready)
		{
			Skeleton->Evaluate(Age, Season, Evaluated, bSincePrev ? &LastSeason : nullptr);
		}
		const FPlantSkeleton::FInstances& Out = Ready ? Ready->Out : Evaluated;
		LastSeason = Season;
		LastSeasonDay = Day;
		int32 NumLeaves = 0;
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			SetInstances(LeafComponents[K], Out.Leaves[K]);
			// how far each cluster swings with its twig (M_PlantLeaf's per-instance data)
			for (int32 L = 0; L < Out.LeafSway[K].Num(); L++)
			{
				LeafComponents[K]->SetCustomDataValue(L, 0, Out.LeafSway[K][L], false);
			}
			LeafComponents[K]->MarkRenderStateDirty();
			NumLeaves += Out.Leaves[K].Num();
		}
		SetInstances(BloomComponent, Out.Blossoms);
		for (int32 B = 0; B < Out.BlossomSway.Num(); B++)
		{
			BloomComponent->SetCustomDataValue(B, 0, Out.BlossomSway[B], false);
		}
		BloomComponent->MarkRenderStateDirty();
		LastBloom = Out.Blossoms.Num();
		UpdateLitter(Out, Season);
		if (bGame)
		{
			SpawnFallingLeaves(Out);
			SyncFallenFruit(Out);
		}
		else
		{
			HangingKeys = Out.FruitIds;
			HangingXf = Out.Fruit;
			HangingData = Out.FruitData;
			DrawHangingFruit();
		}
		LastLeaves = NumLeaves;
		LastFruit = HangingKeys.Num();
		LastHeight = Out.Height;
		LastReach = Out.Reach;
		if (bWood || WoodAge < 0.f)
		{
			// the plant's mask so far: BuildWood refills it in place rather than making a new one
			UTexture2D* Marks = ScarMask;
			WoodMesh = Ready && Ready->Wood ? PlantMeshes::FinishWood(this, WoodMesh, *Ready->Wood, &Marks)
				: PlantMeshes::BuildWood(this, WoodMesh, Out.Tubes, S.Bark, Age, (uint32)Seed, &Marks);
			if (Marks)
			{
				ScarMask = Marks;
				WoodMaterial->SetTextureParameterValue(TEXT("ScarMask"), ScarMask);
			}
			if (Wood->GetStaticMesh() != WoodMesh)
			{
				Wood->SetStaticMesh(WoodMesh);
			}
			Wood->MarkRenderStateDirty();
			WoodAge = Age;
		}
	}
	// a hedge stops you at its leaves, a tree at its trunk, a potted tree at its pot
	float R = FMath::Max(Sum.TrunkRadius * 100.f, 2.f);
	if (S.CrownBox.X > 0.f) R = FMath::Max(R, 45.f * FMath::Min(S.CrownBox.X, S.CrownBox.Y) * FMath::Clamp(Sum.Height / FMath::Max(S.CrownBox.Z, 0.1f), 0.2f, 1.f));
	if (PotKind() != EPlantPot::None) R = FMath::Max(R, 0.5f * PotSize());
	const float HalfH = FMath::Clamp(Sum.Height * 50.f, R, 150.f);
	SetTrunkCapsule(R, HalfH);

	ShownAge = Age;
	ShownDay = Day;
	bShownSummary = bSummary;
}

void AProceduralPlant::DrawHangingFruit()
{
	SetInstances(FruitComponent, HangingXf);
	constexpr int32 N = FPlantSkeleton::FInstances::FruitDataFloats;
	for (int32 F = 0; F < HangingXf.Num(); F++)
	{
		FruitComponent->SetCustomData(F, TArrayView<const float>(&HangingData[F * N], N), false);
	}
	FruitComponent->MarkRenderStateDirty();
}

void AProceduralPlant::SyncFallenFruit(const FPlantSkeleton::FInstances& Out)
{
	constexpr int32 N = FPlantSkeleton::FInstances::FruitDataFloats;
	const FPlantSpecies& S = GetSpecies();
	const int32 Year = CurrentDate().GetYear() * 100000;
	const FTransform& Xf = GetActorTransform();
	TSet<int32> WasHanging(HangingKeys);
	TArray<int32> Keys;
	TArray<FTransform> Hung;
	TArray<float> Data;
	for (int32 F = 0; F < Out.FruitIds.Num(); F++)
	{
		Keys.Add(Year + Out.FruitIds[F]);
		Hung.Add(Out.Fruit[F]);
		Data.Append(&Out.FruitData[F * N], N);
	}
	TSet<int32> Want;
	TArray<FPendingFruit> StillPending;
	for (const FPlantSkeleton::FInstances::FFallen& F : Out.FallenFruit)
	{
		const int32 Key = Year + F.Id;
		if (PickedFruit.Contains(Key))
		{
			continue;
		}
		Want.Add(Key);
		const TWeakObjectPtr<AFallenFruit>* Have = GroundFruit.Find(Key);
		if (Have && Have->IsValid())
		{
			continue;
		}
		if (WasHanging.Contains(Key))
		{
			// its day has come while we watch: it stays on its twig until its turn to fall, then that very
			// fruit lets go (DropFruit)
			StillPending.Add({ Key, F });
			Keys.Add(Key);
			Hung.Add(F.Hung);
			Data.Append(F.Data, N);
			continue;
		}
		// fell before we came: it lies in the grass under its twig
		FVector At = Xf.TransformPosition(FVector(F.At) * 100.0);
		const FVector Scatter((PlantModel::Hash01(Seed, F.Id, 0, 31) - 0.5f) * 120.f, (PlantModel::Hash01(Seed, F.Id, 0, 32) - 0.5f) * 120.f, 0.f);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(FruitGround), false, this);
		const bool bOnGround = GetWorld()->LineTraceSingleByChannel(Hit, At + Scatter, At + Scatter - FVector(0, 0, 3000), ECC_Visibility, Q);
		if (bOnGround)
		{
			At = Hit.ImpactPoint + FVector(0, 0, S.FruitSize * 50.f);
		}
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AFallenFruit* Fruit = GetWorld()->SpawnActor<AFallenFruit>(At, F.Hung.Rotator(), P);
		if (!Fruit) continue;
		Fruit->Tree = this;
		Fruit->Key = Key;
		Fruit->Init(FruitMesh, FruitMaterial, F.Hung.GetScale3D().X * 100.f, F.Data, N);
		NoteFruitAt(At, bOnGround ? 0.f : FruitRollCm);
		// laid on the ground the trace found: it has nowhere to fall, so no physics to run (one that found no ground drops)
		if (bOnGround)
		{
			Fruit->Settle();
		}
		GroundFruit.Add(Key, Fruit);
	}
	// rotted (it sinks into the grass), or the calendar went back
	for (auto It = GroundFruit.CreateIterator(); It; ++It)
	{
		if (!Want.Contains(It.Key()))
		{
			if (AFallenFruit* F = It.Value().Get()) F->Rot();
			It.RemoveCurrent();
		}
	}
	// the ripe ones fall one by one over the time until the next re-shape
	const double Now = GetWorld()->GetTimeSeconds();
	const double Interval = LastFruitTime < 0.0 ? 1.0 : FMath::Clamp(Now - LastFruitTime, 0.2, 6.0 * 3600.0);
	LastFruitTime = Now;
	PendingFruit = MoveTemp(StillPending);
	FruitReleaseRate = PendingFruit.Num() / (float)Interval;
	HangingKeys = MoveTemp(Keys);
	HangingXf = MoveTemp(Hung);
	HangingData = MoveTemp(Data);
	DrawHangingFruit();
}

void AProceduralPlant::DropFruit(const FPendingFruit& P)
{
	constexpr int32 N = FPlantSkeleton::FInstances::FruitDataFloats;
	const int32 At = HangingKeys.IndexOfByKey(P.Key);
	if (At == INDEX_NONE)
	{
		return;
	}
	// take that fruit off the tree and let the same one fall: same place, size, turn and skin
	const FTransform World = HangingXf[At] * GetActorTransform();
	HangingKeys.RemoveAt(At);
	HangingXf.RemoveAt(At);
	HangingData.RemoveAt(At * N, N);
	// the hanging fruit is redrawn once after the frame's drops (Tick), not once per fruit
	FActorSpawnParameters Sp;
	Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AFallenFruit* Fruit = GetWorld()->SpawnActor<AFallenFruit>(World.GetLocation(), World.Rotator(), Sp);
	if (!Fruit)
	{
		return;
	}
	Fruit->Tree = this;
	Fruit->Key = P.Key;
	Fruit->Init(FruitMesh, FruitMaterial, World.GetScale3D().X * 100.f, P.F.Data, N);
	NoteFruitAt(World.GetLocation(), FruitRollCm);
	GroundFruit.Add(P.Key, Fruit);
	LastFruit = HangingKeys.Num();
}

float AProceduralPlant::GroundAt(float X, float Y)
{
	if (GroundGrid.IsEmpty())
	{
		// one trace per metre around the trunk, as far as the crown and its litter reach
		const FPlantSpecies& S = GetSpecies();
		const float R = 50.f * FMath::Max(S.CrownWidth * S.MaxHeight, 2.f * S.Branch1MaxLength) + 400.f;
		GroundN = FMath::Clamp(2 * FMath::CeilToInt(R / 100.f) + 1, 3, 61);
		GroundCell = 2.f * R / (GroundN - 1);
		GroundGrid.Init(0.f, GroundN * GroundN);
		UWorld* World = GetWorld();
		if (World)
		{
			const FTransform& Xf = GetActorTransform();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(PlantLitterGround), false, this);
			for (int32 J = 0; J < GroundN; J++)
			{
				for (int32 I = 0; I < GroundN; I++)
				{
					const FVector Local(-R + I * GroundCell, -R + J * GroundCell, 0.f);
					const FVector At = Xf.TransformPosition(Local);
					FHitResult Hit;
					if (World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 1500), At - FVector(0, 0, 3000), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
					{
						GroundGrid[J * GroundN + I] = (float)Xf.InverseTransformPosition(Hit.ImpactPoint).Z;
					}
				}
			}
		}
	}
	const float R = 0.5f * GroundCell * (GroundN - 1);
	const float Fx = FMath::Clamp((X + R) / GroundCell, 0.f, GroundN - 1.001f), Fy = FMath::Clamp((Y + R) / GroundCell, 0.f, GroundN - 1.001f);
	const int32 I = FMath::FloorToInt(Fx), J = FMath::FloorToInt(Fy);
	const float A = Fx - I, B = Fy - J;
	auto G = [&](int32 Ii, int32 Jj) { return GroundGrid[Jj * GroundN + Ii]; };
	return FMath::Lerp(FMath::Lerp(G(I, J), G(I + 1, J), A), FMath::Lerp(G(I, J + 1), G(I + 1, J + 1), A), B);
}

void AProceduralPlant::UpdateLitter(const FPlantSkeleton::FInstances& Out, const FPlantSeason& Season)
{
	// no more than a few thousand leaves on the ground per tree: thin evenly beyond that
	constexpr int32 MaxLitter = 5000;
	const int32 Stride = FMath::Max(1, FMath::DivideAndRoundUp(Out.Litter.Num(), MaxLitter));
	TArray<FTransform> Lying[FPlantSeason::NumBuckets];
	for (int32 I = 0; I < Out.Litter.Num(); I += Stride)
	{
		const FPlantSkeleton::FInstances::FLitter& L = Out.Litter[I];
		const float X = L.At.X * 100.f, Y = L.At.Y * 100.f;
		const FRotator Rot(FMath::Sin(L.Yaw) * 12.f, L.Yaw, FMath::Cos(L.Yaw * 1.7f) * 12.f);
		Lying[L.Bucket].Emplace(Rot, FVector(X, Y, GroundAt(X, Y) + 1.5f), FVector(L.Size));
	}
	LastLitter = 0;
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		SetInstances(LitterComponents[K], Lying[K]);
		LastLitter += Lying[K].Num();
		bLandedChanged |= !Landed[K].IsEmpty();
		Landed[K].Reset();
	}
	bLitterDirty = false;
}

void AProceduralPlant::SpawnFallingLeaves(const FPlantSkeleton::FInstances& Out)
{
	// the leaves that let go between two re-shapes take to the air evenly over the time until the
	// next one: a single leaf now and then at the real calendar's pace, a flurry when it is sped up
	const double Now = GetWorld()->GetTimeSeconds();
	const double Interval = LastDropTime < 0.0 ? 1.0 : FMath::Clamp(Now - LastDropTime, 0.2, 6.0 * 3600.0);
	LastDropTime = Now;
	PendingDrops.Append(Out.Dropped);
	ReleaseRate = PendingDrops.Num() / (float)Interval;
}

void AProceduralPlant::TickFallingLeaves(float DeltaSeconds)
{
	constexpr int32 MaxFalling = 400;
	ReleaseAcc += ReleaseRate * DeltaSeconds;
	while (ReleaseAcc >= 1.f && !PendingDrops.IsEmpty())
	{
		ReleaseAcc -= 1.f;
		const FPlantSkeleton::FInstances::FDrop D = PendingDrops.Pop(EAllowShrinking::No);
		if (Falling.Num() >= MaxFalling)
		{
			continue; // too many in the air: this one is already in the litter
		}
		FFallingLeaf& F = Falling.AddDefaulted_GetRef();
		F.P = D.From.GetLocation();
		F.Rot = D.From.Rotator();
		F.Spin = FRotator(FMath::FRandRange(-240.f, 240.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-300.f, 300.f));
		F.Target = FVector2D(D.To.At.X * 100.f, D.To.At.Y * 100.f);
		F.GroundZ = GroundAt(F.Target.X, F.Target.Y) + 1.5f;
		F.Speed = FMath::FRandRange(60.f, 120.f);
		F.Phase = FMath::FRandRange(0.f, 2.f * PI);
		F.Size = D.To.Size;
		F.Bucket = D.To.Bucket;
	}
	if (PendingDrops.IsEmpty())
	{
		ReleaseAcc = 0.f;
	}
	if (Falling.IsEmpty() && !bLandedChanged)
	{
		return;
	}
	bLandedChanged = false;
	// members, emptied (not freed) every frame while leaves fall: the lists were allocated anew each frame of a leaf fall
	TArray<FTransform>* Air = AirScratch;
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		Air[K].Reset();
		Air[K].Reserve(Falling.Num() + Landed[K].Num() + 32);
	}
	for (int32 I = Falling.Num() - 1; I >= 0; I--)
	{
		FFallingLeaf& F = Falling[I];
		// a leaf rocks and sideslips down, drifting toward where it will lie
		const float Left = FMath::Max(F.P.Z - F.GroundZ, 0.f);
		const FVector2D ToTarget = (F.Target - FVector2D(F.P.X, F.P.Y)) / FMath::Max(Left / F.Speed, 0.3f);
		const FVector2D Flutter(FMath::Cos(F.Phase * 1.7f), FMath::Sin(F.Phase * 1.3f));
		F.P.X += (ToTarget.X + Flutter.X * 45.f) * DeltaSeconds;
		F.P.Y += (ToTarget.Y + Flutter.Y * 45.f) * DeltaSeconds;
		F.P.Z -= F.Speed * (0.7f + 0.4f * FMath::Sin(F.Phase * 2.1f)) * DeltaSeconds;
		F.Phase += DeltaSeconds * 2.f * PI * 0.8f;
		F.Rot += F.Spin * DeltaSeconds;
		if (F.P.Z <= F.GroundZ)
		{
			// it lies down where the litter will have it
			Landed[F.Bucket].Emplace(FRotator(FMath::Sin(F.Rot.Yaw) * 12.f, F.Rot.Yaw, 0.f), FVector(F.P.X, F.P.Y, F.GroundZ), FVector(F.Size));
			Falling.RemoveAtSwap(I);
			continue;
		}
		Air[F.Bucket].Emplace(F.Rot, F.P, FVector(F.Size));
	}
	for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
	{
		Air[K].Append(Landed[K]);
		// padded to a multiple of 32 with leaves too small to see: a leaf landing or letting go then rarely changes the count,
		// and with the count unchanged only the transforms are sent (a clear and refill recreated the instances every frame)
		if (!Air[K].IsEmpty())
		{
			const int32 Padded = FMath::DivideAndRoundUp(Air[K].Num(), 32) * 32;
			// not exactly zero: a singular instance matrix could give NaN normals; this is far below a pixel, at the root
			const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector(1e-4));
			while (Air[K].Num() < Padded)
			{
				Air[K].Add(Hidden);
			}
		}
		UInstancedStaticMeshComponent* ISM = FallingComponents[K];
		if (!Air[K].IsEmpty() && ISM->GetInstanceCount() == Air[K].Num())
		{
			ISM->BatchUpdateInstancesTransforms(0, Air[K], false, false, true);
		}
		else
		{
			SetInstances(ISM, Air[K]);
		}
	}
	if (Falling.IsEmpty() && PendingDrops.IsEmpty())
	{
		// the fall is over: the memory goes back rather than stay with each of the town's trees until the next one
		for (int32 K = 0; K < FPlantSeason::NumBuckets; K++)
		{
			Air[K].Empty();
		}
	}
}

void AProceduralPlant::SetDevTime(float Age, float Day)
{
	DevAge = Age;
	DevDay = Day;
	Refresh();
}

void AProceduralPlant::SetGrowth(float Growth01, float DayOfYear)
{
	const float Growth = FMath::Clamp(Growth01, 0.f, 1.f);
	// below 0: the day it shows now, held from here on
	float Day = DayOfYear >= 0.f ? DayOfYear : ((PinnedGrowth >= 0.f && PinnedDay >= 0.f) ? PinnedDay : CurrentDay());
	Day = FMath::Clamp(Day, 1.f, 366.f);
	if (Growth == PinnedGrowth && Day == PinnedDay)
	{
		return;
	}
	PinnedGrowth = Growth;
	PinnedDay = Day;
	bDemoGrowth = false;
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld() && !HasActorBegunPlay())
	{
		// spawned deferred: OnConstruction and BeginPlay shape it at this growth
		return;
	}
	SinceUpdate = 0.f;
	Apply(GetAge(), CurrentDay(), WantsSummary());
	UpdateTickRate();
}

void AProceduralPlant::ClearGrowth()
{
	if (PinnedGrowth < 0.f)
	{
		return;
	}
	PinnedGrowth = -1.f;
	PinnedDay = -1.f;
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld() && !HasActorBegunPlay())
	{
		return;
	}
	Refresh();
}

void AProceduralPlant::SetWithered(bool bInWithered)
{
	if (bWithered == bInWithered)
	{
		return;
	}
	bWithered = bInWithered;
	const UWorld* World = GetWorld();
	if (!IsHerb() || (World && World->IsGameWorld() && !HasActorBegunPlay()))
	{
		return;
	}
	Apply(GetAge(), CurrentDay(), WantsSummary());
	UpdateTickRate();
}

void AProceduralPlant::Refresh()
{
	Apply(GetAge(), CurrentDay(), WantsSummary(), true);
	UpdateTickRate();
}

FString AProceduralPlant::DescribeState() const
{
	const FDateTime Date = FDateTime(CurrentDate().GetYear(), 1, 1) + FTimespan::FromDays(CurrentDay() - 1.f);
	const FPlantSpecies& S = GetSpecies();
	const float Life = PlantModel::Lifespan(S, (uint32)Seed);
	const float Age = GetAge();
	const TCHAR* Stage = PlantModel::IsGone(S, (uint32)Seed, Age) ? TEXT("ui.plants.stage.gone") : Age >= Life ? TEXT("ui.plants.stage.dead")
		: PlantModel::Vigour(S, (uint32)Seed, Age) < 1.f ? TEXT("ui.plants.stage.declining") : TEXT("ui.plants.stage.alive");
	auto One = [](float V) { return FString::Printf(TEXT("%.1f"), V); };
	return LyudText::Get(TEXT("ui.plants.state"), {
		PlantSpeciesLibrary::DisplayName(S).ToString(), Seed, One(Age), FMath::RoundToInt(Life), LyudText::Get(Stage).ToString(),
		Date.ToString(TEXT("%d.%m %H:%M")), One(LastHeight), One(LastReach * 2.f), LastLeaves, LastLitter, Falling.Num(),
		LastFruit, GroundFruit.Num(), FruitPicked }).ToString();
}

void AProceduralPlant::NoteFruitAt(const FVector& At, float Margin)
{
	FruitReachCm = FMath::Max(FruitReachCm, float(FVector::Dist2D(At, GetActorLocation())) + Margin);
}

bool AProceduralPlant::PawnNearFruit(const APawn* Pawn, float Within) const
{
	return Pawn && FVector::DistSquared2D(Pawn->GetActorLocation(), GetActorLocation()) <= FMath::Square(FruitReachCm + Within);
}

void AProceduralPlant::ClearFallenFruit()
{
	FruitReachCm = 0.f;
	for (const TPair<int32, TWeakObjectPtr<AFallenFruit>>& F : GroundFruit)
	{
		if (AFallenFruit* A = F.Value.Get()) A->Destroy();
	}
	GroundFruit.Reset();
	HangingKeys.Reset();
	HangingXf.Reset();
	HangingData.Reset();
	PendingFruit.Reset();
	FruitReleaseRate = FruitReleaseAcc = 0.f;
}

AFallenFruit* AProceduralPlant::AimedFruit() const
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !PC->PlayerCameraManager || GroundFruit.IsEmpty())
	{
		return nullptr;
	}
	// only a fruit within PickDistance can be the answer: no trace while none is (a far orchard traced every frame)
	if (!PawnNearFruit(Pawn, PickDistance))
	{
		return nullptr;
	}
	const FVector PawnAt = Pawn->GetActorLocation();
	bool bAnyNear = false;
	for (const TPair<int32, TWeakObjectPtr<AFallenFruit>>& F : GroundFruit)
	{
		const AFallenFruit* A = F.Value.Get();
		if (A && FVector::DistSquared(PawnAt, A->GetActorLocation()) <= FMath::Square(PickDistance))
		{
			bAnyNear = true;
			break;
		}
	}
	if (!bAnyNear)
	{
		return nullptr;
	}
	const FVector From = PC->PlayerCameraManager->GetCameraLocation();
	const FVector To = From + PC->PlayerCameraManager->GetCameraRotation().Vector() * (PickDistance + 100.f);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FruitPick), false, Pawn);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Q))
	{
		return nullptr;
	}
	AFallenFruit* Fruit = Cast<AFallenFruit>(Hit.GetActor());
	if (!Fruit || Fruit->Tree.Get() != this || FVector::Dist(Pawn->GetActorLocation(), Fruit->GetActorLocation()) > PickDistance)
	{
		return nullptr;
	}
	return Fruit;
}

void AProceduralPlant::OnInteract()
{
	// its owner handles E (a garden crop)
	if (!bAllowPick)
	{
		return;
	}
	// the press is a talk's (or a bird's peck): not a hand for the fruit
	if (!ANpcTalkDirector::UsePressed(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr))
	{
		return;
	}
	// not while a trade or game screen is up: E there belongs to the screen; nor while another line (a bench, a bicycle
	// standing by, a talk offer) is up over the "pick up" line: that press is its, not an unseen hand for the fruit
	if (const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this); UI && (UI->IsOpen() || !UI->PromptAllows(this)))
	{
		return;
	}
	const FName Item = GetSpecies().FruitItem;
	AFallenFruit* Fruit = Item.IsNone() ? nullptr : AimedFruit();
	UHeroReachComponent* Reach = UHeroReachComponent::GetForPlayer(this);
	// (nor with the hands on a bicycle's bars, a ladder's rungs or in the water: the reach refuses there, and the fruit was
	// lifted out of the tree's list and dropped back into physics for nothing, a press that only got him off the bike)
	const AHeroCharacter* Picker = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Fruit || !Reach || Reach->IsBusy() || (Picker && Picker->IsHandTaken()))
	{
		return;
	}
	// it is the hero's now: the tree forgets it (and won't lay it out again after a load)
	PickedFruit.AddUnique(Fruit->Key);
	GroundFruit.Remove(Fruit->Key);
	Fruit->Body->SetSimulatePhysics(false);
	Fruit->Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FReachItem Grab;
	Grab.Actor = Fruit;
	Grab.Center = Fruit->GetActorLocation();
	Grab.Radius = Fruit->Body->GetScaledSphereRadius();
	Grab.Front = Fruit->GetActorForwardVector();
	// the hand reaches down, the fingers close on it, it goes into the pocket (the reach destroys it there)
	TWeakObjectPtr<AProceduralPlant> Self(this);
	TWeakObjectPtr<UHeroReachComponent> WeakReach(Reach);
	if (!Reach->Take(Grab, [Self, WeakReach, Item]()
		{
			// the tree may be gone by now (a forest's live plant swapped back to its bake): the fruit is still pocketed
			if (Self.IsValid()) Self->FruitPicked++;
			const UObject* Context = Self.IsValid() ? static_cast<const UObject*>(Self.Get()) : WeakReach.Get();
			if (ULyudInventory* Inv = Context ? ULyudInventory::Get(Context) : nullptr)
			{
				Inv->Add(Item);
			}
			// into the pocket with a rustle, at his hip
			const APawn* Pocketer = Context ? UGameplayStatics::GetPlayerPawn(Context, 0) : nullptr;
			if (ULyudSoundscapeSubsystem* Sound = Pocketer ? ULyudSoundscapeSubsystem::Get(Context) : nullptr)
			{
				Sound->PlayEffect(TEXT("food_wrap"), Pocketer->GetActorLocation(), 0.45f);
			}
		}))
	{
		// the hand could not take it: it stays on the ground
		PickedFruit.Remove(Fruit->Key);
		GroundFruit.Add(Fruit->Key, Fruit);
		Fruit->Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		// it lies as it lay (AFallenFruit::Settle): no physics woken for a fruit at rest
	}
}

void AProceduralPlant::OnGameLoaded_Implementation()
{
	// the picked list came back with the save: lay the ground out again from it
	ClearFallenFruit();
	Falling.Reset();
	PendingDrops.Reset();
	LastSeasonDay = -1000.f;
	Apply(GetAge(), CurrentDay(), WantsSummary());
	UpdateTickRate();
}

void AProceduralPlant::ShowAt(float Age, float DayOfYear, bool bSummary)
{
	// a preview may show the bake from close by: with every LOD
	bFullBake = true;
	Apply(Age, DayOfYear, bSummary);
	bFullBake = false;
	UpdateTickRate();
}

void AProceduralPlant::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// a plant spawned in play is shaped by its BeginPlay, which follows (in the same SpawnActor or FinishSpawning, or when
	// the world begins play): shaped here too, a far tree evaluated its whole skeleton and built its wood mesh in full
	// detail, then BeginPlay swapped it to its bake at once (the editor and its previews still shape here)
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld() && !HasActorBegunPlay())
	{
		return;
	}
	Apply(GetAge(), CurrentDay(), bForceSummary);
}

void AProceduralPlant::BeginPlay()
{
	Super::BeginPlay();
	SinceUpdate = SinceWood = 0.f;
	if (IsHerb())
	{
		// a herb changes by the day: its state is checked twice a second, the mesh rebuilt only when it changes
		UpdateInterval = FMath::Max(UpdateInterval, 0.5f);
	}
	if (bSnapToGround)
	{
		FHitResult Hit;
		const FVector At = GetActorLocation();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(PlantGround), false, this);
		// a pot or a herb looks just under itself (a sill, a table, a bed), not on the floor above
		const bool bSmall = IsHerb() || PotKind() != EPlantPot::None;
		if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, bSmall ? 30 : 500), At - FVector(0, 0, bSmall ? 300 : 3000), ECC_Visibility, Q))
		{
			// the trunk goes into the soil a little; a pot stands on it
			SetActorLocation(Hit.ImpactPoint - FVector(0, 0, PotKind() != EPlantPot::None ? 0 : 3));
		}
	}
	if (GetSpecies().bIndoor)
	{
		// a house plant stands indoors (a room, a station's hall): only the interior lights (channel 0) reach it; with the
		// outdoor sun's channel 1 too it was lit through the roof
		TInlineComponentArray<UPrimitiveComponent*> Parts(this);
		for (UPrimitiveComponent* Part : Parts)
		{
			Part->SetLightingChannels(true, false, false);
		}
	}
	if (bAllowPick && GetSpecies().FruitSize > 0.f)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			EnableInput(PC);
			if (InputComponent)
			{
				// several actors listen for E (doors, seats, people); none may swallow it
				InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AProceduralPlant::OnInteract).bConsumeInput = false;
			}
		}
	}
	Apply(GetAge(), CurrentDay(), WantsSummary());
	UpdateTickRate();
}

void AProceduralPlant::EndPlay(const EEndPlayReason::Type Reason)
{
	// a re-shape still on a worker finishes there alone and is dropped
	ShapeJob.Reset();
	ClearFallenFruit();
	// a plant gone while its "[E] pick" line was up (a garden re-sown, a pot emptied): the line goes with it
	if (bPickPrompt)
	{
		bPickPrompt = false;
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
	}
	Super::EndPlay(Reason);
}

void AProceduralPlant::UpdateTickRate()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	// due but over the shared budget, or something in motion: next frame
	bool bEveryFrame = UpdateInterval <= 0.f || SinceUpdate + 0.001f >= UpdateInterval || !Falling.IsEmpty() || !PendingDrops.IsEmpty()
		|| !PendingFruit.IsEmpty() || bLandedChanged || bPickPrompt || ShapeJob.IsValid();
	if (!bEveryFrame && !GroundFruit.IsEmpty())
	{
		// the pick prompt follows the view every frame once the player is anywhere near the fruit
		const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		const float Near = PickDistance + 1500.f;
		// (none of them can be that near while the pawn is farther from the tree than its farthest fruit and that)
		if (PawnNearFruit(Pawn, Near))
		for (const TPair<int32, TWeakObjectPtr<AFallenFruit>>& F : GroundFruit)
		{
			const AFallenFruit* A = F.Value.Get();
			if (Pawn && A && FVector::DistSquared(Pawn->GetActorLocation(), A->GetActorLocation()) <= Near * Near)
			{
				bEveryFrame = true;
				break;
			}
		}
	}
	// a herb pinned by a garden (SetGrowth) has nothing to do in its tick: seldom
	const bool bPinnedHerb = PinnedGrowth >= 0.f && DevAge < 0.f && DevDay < 0.f && IsHerb();
	float Want = bPinnedHerb ? FMath::Max(UpdateInterval, 5.f) : (bEveryFrame ? 0.f : UpdateInterval);
	if (!bEveryFrame && !bPinnedHerb)
	{
		Want = FMath::Max(Want, IdleTickInterval());
	}
	if (PrimaryActorTick.TickInterval != Want)
	{
		PrimaryActorTick.UpdateTickIntervalAndCoolDown(Want);
	}
}

float AProceduralPlant::IdleTickInterval() const
{
	// a time-lapse or a developer's date moves it on visibly from tick to tick: it keeps UpdateInterval
	if ((bDemoGrowth && GetAge() < DemoTargetAge) || DemoDaysPerSecond != 0.f || DevAge >= 0.f || DevDay >= 0.f || bLitterDirty)
	{
		return 0.f;
	}
	// its re-shape is due and was put off by the frame's shared budget: it tries again at UpdateInterval, as before the idle
	// rate. With the 2 s idle interval a far tree that missed the budget (Low's 1.5 ms, spent first by the forests' live swaps
	// and the other plants) waited 2 s for its next try, and again and again: after an age rounded to the next year the
	// new kinds were baked and held while every waiting tree still drew, and so kept alive, its old kind.
	if (bShapeWaitingForBudget)
	{
		return 0.f;
	}
	// hidden (the town's plants while the town is not shown): nothing of it is seen, and SetActorHiddenInGame wakes it when it shows
	if (IsHidden())
	{
		return 5.f;
	}
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager)
	{
		return 0.f;
	}
	const double Dist = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation());
	if (IsHerb())
	{
		// a herb changes by the day (its mesh is rebuilt only when its state does): from 30 m on a check every 2 s is as good
		return Dist > 3000.0 ? 2.f : 0.f;
	}
	if (!bShownSummary)
	{
		// drawn in full, or far and still waiting for its bake (taken over at the first tick it is ready): every UpdateInterval
		return 0.f;
	}
	// drawn as its bake: a far tree's only change is the slow calendar, until the camera comes within SummaryDistance. It
	// looks again before a camera at 30 m/s could have crossed the gap, at most every 2 s. The town's ~450 plants each
	// ticked five times a second for that, nearly all of them far away.
	if (bForceSummary || GetSpecies().bPreferBake)
	{
		return 2.f;
	}
	return FMath::Clamp((float)((Dist - SummaryDistance) / 3000.0), 0.f, 2.f);
}

void AProceduralPlant::SetActorHiddenInGame(bool bNewHidden)
{
	const bool bWasHidden = IsHidden();
	Super::SetActorHiddenInGame(bNewHidden);
	if (bWasHidden && !bNewHidden)
	{
		// shown again: back to its usual rate now, not after the rest of a hidden plant's long interval
		UpdateTickRate();
	}
}

namespace
{
	/** The frame the shared re-shaping budget was last spent in, and how much of it, ms. */
	uint64 ShapeBudgetFrame = 0;
	double ShapeBudgetUsedMs = 0.0;
}

bool AProceduralPlant::ShapeBudgetLeft()
{
	if (ShapeBudgetFrame != GFrameCounter)
	{
		ShapeBudgetFrame = GFrameCounter;
		ShapeBudgetUsedMs = 0.0;
	}
	// (one always runs: the first of a frame finds nothing spent)
	return ShapeBudgetUsedMs <= CVarPlantShapeBudget.GetValueOnGameThread();
}

void AProceduralPlant::SpendShapeBudget(double Ms)
{
	if (ShapeBudgetFrame != GFrameCounter)
	{
		ShapeBudgetFrame = GFrameCounter;
		ShapeBudgetUsedMs = 0.0;
	}
	ShapeBudgetUsedMs += Ms;
}

void AProceduralPlant::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ON_SCOPE_EXIT { UpdateTickRate(); };
	if (PinnedGrowth >= 0.f && DevAge < 0.f && DevDay < 0.f && IsHerb())
	{
		// a herb pinned by a garden (SetGrowth): nothing grows, falls or ripens by itself; SetGrowth re-shapes it
		return;
	}
	TickFallingLeaves(DeltaSeconds);
	// "[E] pick up the apple" while one lies in reach and in view
	if (!GroundFruit.IsEmpty() || bPickPrompt)
	{
		// (only the hero picks: a bird the player has become gets no "pick up" line it cannot use)
		// (nor with the hands on a bicycle's bars, a ladder's rungs or in the water, nor while the hand is already taking
		// something: OnInteract refuses there, so the line offered what E would not do)
		// (the lookups only for a plant whose fruit can be picked, the UI's only when the line changes or is up: every
		// tree with fruit on the ground ticks this)
		const bool bFruitPickable = bAllowPick && !GetSpecies().FruitItem.IsNone();
		const UHeroReachComponent* PickReach = bFruitPickable ? UHeroReachComponent::GetForPlayer(this) : nullptr;
		const AHeroCharacter* PickHero = bFruitPickable ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : nullptr;
		const bool bAimed = bFruitPickable && PickReach && !PickReach->IsBusy()
			&& !(PickHero && PickHero->IsHandTaken()) && AimedFruit() != nullptr;
		ULyudInventoryUI* PickUI = bAimed || bPickPrompt ? ULyudInventoryUI::Get(this) : nullptr;
		// put up when it first shows; again once the one slot came free after a door or a bench took it (the line was gone
		// for good while E still picked); rewritten after a language switch only while it is still the plant's
		const UObject* PickLineOwner = PickUI ? PickUI->GetPromptOwner() : nullptr;
		const bool bReshow = bAimed && bPickPrompt && PickUI
			&& (!PickLineOwner || (PickLineOwner == this && PickPromptLanguage != LyudText::Language()));
		if (bAimed != bPickPrompt || bReshow)
		{
			if (PickUI)
			{
				const FLyudItemDef* Def = ULyudInventory::FindDef(GetSpecies().FruitItem);
				PickUI->SetPrompt(this, bAimed && Def ? LyudText::Get(TEXT("ui.pick"), { FStringFormatArg(ULyudInventory::ItemName(Def->Id).ToString()) }) : FText::GetEmpty());
			}
			bPickPrompt = bAimed;
			PickPromptLanguage = LyudText::Language();
		}
	}
	FruitReleaseAcc += FruitReleaseRate * DeltaSeconds;
	bool bDropped = false;
	while (FruitReleaseAcc >= 1.f && !PendingFruit.IsEmpty())
	{
		FruitReleaseAcc -= 1.f;
		const FPendingFruit P = PendingFruit[0];
		PendingFruit.RemoveAt(0);
		DropFruit(P);
		bDropped = true;
	}
	if (bDropped)
	{
		// one rebuild of the tree's fruit instances for all of this frame's drops (each drop rebuilt them before)
		DrawHangingFruit();
	}
	SinceUpdate += DeltaSeconds;
	SinceWood += DeltaSeconds;
	if (ShapeJob.IsValid())
	{
		// a re-shape being made on a worker (it ticks every frame meanwhile, UpdateTickRate): shown in the first frame it is
		// ready and the shared budget allows; nothing else re-shapes it till then (it keeps showing what it showed)
		if (!ShapeJob->bDone.load(std::memory_order_acquire))
		{
			return;
		}
		if (!ShapeBudgetLeft())
		{
			bShapeWaitingForBudget = true;
			return;
		}
		bShapeWaitingForBudget = false;
		FinishShapeJob();
		return;
	}
	// ticking once per interval, the delta can come out a hair short of it
	if (SinceUpdate + 0.001f < UpdateInterval)
	{
		return;
	}
	// every live plant shares a re-shaping budget a frame; past it, a plant tries again next frame (SinceUpdate stays due)
	if (!ShapeBudgetLeft())
	{
		// (UpdateTickRate, on the way out, keeps it at UpdateInterval while it waits: see IdleTickInterval)
		bShapeWaitingForBudget = true;
		return;
	}
	bShapeWaitingForBudget = false;
	SinceUpdate = 0.f;
	const float Age = GetAge(), Day = CurrentDay();
	bool bSummary = WantsSummary();
	const bool bFar = bSummary;
	bool bNewBake = false;
	if (bSummary)
	{
		// far, but its bake is not ready yet: stay as it is rather than re-shape in full every time; and when a newer bake
		// (the season has moved on: blossom, leaves) is ready, take it over at once instead of at the next re-shape
		UTreeBakeCache* Cache = GetWorld()->GetSubsystem<UTreeBakeCache>();
		const FTreeBaked* Far = Cache ? Cache->Request(Species, (uint32)Seed, FMath::Max(1.f, FMath::RoundToFloat(Age)), Day, 5.f, FarBakeLods, FarBakeFirstLod(), false) : nullptr;
		const bool bBakeReady = Far && Far->Mesh;
		if (bShownSummary && !bBakeReady)
		{
			// drawn as its bake, and the kind asked for now is not made yet (its age has rounded to the next year: a new kind,
			// queued by the call above): it keeps the bake it shows. Before, the next re-shape built the whole tree in full
			// detail, far away, to show until the new bake came: every far tree of the world at the same moment of the calendar.
			return;
		}
		// (a new kind's version can equal the old kind's: the mesh tells them apart)
		bNewBake = bShownSummary && (Far->Version != FarVersion || FarTree->GetStaticMesh() != Far->Mesh);
		if (!bShownSummary) bSummary = bBakeReady;
	}
	// a tree grows a few mm a day: re-shape only when the change is visible; the wood less often
	// far with no bake yet (a time-lapse asks for a new one at every year): keep the shape it has, unseen at this distance
	const bool bFarWaiting = bFar && !bSummary && !bShownSummary && WoodAge >= 0.f;
	const bool bChanged = bSummary != bShownSummary || (!bFarWaiting && (FMath::Abs(Age - ShownAge) > 0.01f || FMath::Abs(Day - ShownDay) > 0.25f)) || bLitterDirty || bNewBake;
	// in the time-lapse the wood (~50 ms for a grown poplar) is rebuilt every 2 s, not every half second: a hitch a second
	const float WoodEvery = bDemoGrowth && Age < DemoTargetAge ? FMath::Max(WoodUpdateInterval, 2.f) : WoodUpdateInterval;
	const bool bWoodDue = !bSummary && !bFarWaiting && SinceWood >= WoodEvery && FMath::Abs(Age - WoodAge) > 0.001f;
	if ((bChanged || bWoodDue) && !bSummary && !IsHerb() && CVarPlantAsyncShape.GetValueOnGameThread() != 0 && StartShapeJob(Age, Day, bWoodDue))
	{
		// its skeleton and wood are made on a worker: shown by FinishShapeJob in a later frame
		return;
	}
	if (bChanged || bWoodDue)
	{
		// the state before Apply (it changes some), formatted only when the re-shape was slow
		const bool bWasSummary = bSummary, bWasShownSummary = bShownSummary, bWasLitterDirty = bLitterDirty, bWasNewBake = bNewBake;
		const float WasAge = Age, WasShownAge = ShownAge, WasWoodAge = WoodAge, WasDay = Day, WasShownDay = ShownDay;
		const double T0 = FPlatformTime::Seconds();
		Apply(Age, Day, bSummary, bWoodDue);
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		SpendShapeBudget(Ms);
		if (Ms > 50.0)
		{
			const FString Why = FString::Printf(TEXT("summary %d/%d age %.4f/%.4f/%.4f day %.3f/%.3f litter %d wood %d bake %d"), bWasSummary ? 1 : 0, bWasShownSummary ? 1 : 0, WasAge, WasShownAge, WasWoodAge, WasDay, WasShownDay, bWasLitterDirty ? 1 : 0, bWoodDue ? 1 : 0, bWasNewBake ? 1 : 0);
			UE_LOG(LogTemp, Log, TEXT("Plant: re-shaping %s (%s) took %.0f ms (%s)"), *GetName(), *GetSpecies().Name.ToString(), Ms, *Why);
		}
		if (bWoodDue)
		{
			SinceWood = 0.f;
		}
	}
}

bool AProceduralPlant::StartShapeJob(float Age, float Day, bool bWoodDue)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	// what Apply's start would build now (nothing once built; a new species or seed builds a new skeleton)
	EnsureMeshes();
	if (!Skeleton->IsBuilt())
	{
		return false;
	}
	const FPlantSpecies& S = GetSpecies();
	TSharedPtr<FPlantShapeJob, ESPMode::ThreadSafe> Job = MakeShared<FPlantShapeJob, ESPMode::ThreadSafe>();
	Job->Skel = Skeleton;
	Job->Season = PlantModel::Season(S, (uint32)Seed, Day);
	Job->Prev = LastSeason;
	Job->bPrev = FallsSinceLastSeason(Age, Day);
	Job->Bark = S.Bark;
	Job->Age = Age;
	Job->Day = Day;
	Job->Seed = (uint32)Seed;
	Job->Gen = ShapeGen;
	Job->bWood = bWoodDue || WoodAge < 0.f;
	Job->bWoodDue = bWoodDue;
	ShapeJob = Job;
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job]()
	{
		const double T0 = FPlatformTime::Seconds();
		Job->Skel->Evaluate(Job->Age, Job->Season, Job->Out, Job->bPrev ? &Job->Prev : nullptr);
		if (Job->bWood)
		{
			// (Apply always asks for the mark mask: it passes &ScarMask)
			Job->Wood = PlantMeshes::PrepareWood(Job->Out.Tubes, Job->Bark, Job->Age, Job->Seed, true);
		}
		Job->WorkerMs = (FPlatformTime::Seconds() - T0) * 1000.0;
		Job->bDone.store(true, std::memory_order_release);
	});
	return true;
}

void AProceduralPlant::FinishShapeJob()
{
	TSharedPtr<FPlantShapeJob, ESPMode::ThreadSafe> Job = MoveTemp(ShapeJob);
	ShapeJob.Reset();
	// outdated: re-shaped meanwhile (a load, a preview, a garden), a new skeleton, or gone back beyond its bake's distance
	// while still showing the bake. The next tick decides again.
	if (!Job.IsValid() || Job->Gen != ShapeGen || Job->Skel.Get() != &Skeleton.Get() || (bShownSummary && WantsSummary()))
	{
		SinceUpdate = UpdateInterval;
		return;
	}
	const double T0 = FPlatformTime::Seconds();
	Apply(Job->Age, Job->Day, false, Job->bWoodDue, Job.Get());
	const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	SpendShapeBudget(Ms);
	if (Ms > 50.0)
	{
		UE_LOG(LogTemp, Log, TEXT("Plant: re-shaping %s (%s) took %.0f ms on the game thread (%.0f ms on a worker before; wood %d)"), *GetName(), *GetSpecies().Name.ToString(), Ms, Job->WorkerMs, Job->bWood ? 1 : 0);
	}
	if (Job->bWoodDue)
	{
		SinceWood = 0.f;
	}
}

FString AProceduralPlant::DebugReport(float Age, float DayOfYear)
{
	if (IsHerb())
	{
		HerbKey = 0;
		Apply(Age, DayOfYear, false);
		const PlantHerbs::FState St = PlantHerbs::State(GetSpecies(), (uint32)Seed, Age, DayOfYear);
		return FString::Printf(TEXT("%s seed %d age %.1f day %.0f: herb %d tris (%d leaf), h %.2f r %.2f, maturity %.2f bloom %.2f present %.2f alive %d | mesh %.2f ms"),
			*GetSpecies().Name.ToString(), Seed, Age, DayOfYear, NumTriangles(HerbMesh), LastLeaves, LastHeight, LastReach, St.Maturity, St.Bloom, St.Present,
			St.bAlive ? 1 : 0, HerbBuildMs);
	}
	EnsureMeshes();
	const FPlantSpecies& S = GetSpecies();
	const FPlantSeason Season = PlantModel::Season(S, (uint32)Seed, DayOfYear);
	const FPlantSummary Sum = PlantModel::Summary(S, (uint32)Seed, Age, DayOfYear);
	FPlantSkeleton::FInstances Out;
	const double T0 = FPlatformTime::Seconds();
	Skeleton->Evaluate(Age, Season, Out);
	const double T1 = FPlatformTime::Seconds();
	WoodMesh = PlantMeshes::BuildWood(this, WoodMesh, Out.Tubes, S.Bark, Age, (uint32)Seed);
	Wood->SetStaticMesh(WoodMesh);
	WoodAge = Age;
	const double T2 = FPlatformTime::Seconds();
	const int32 Leaves = Out.Leaves[0].Num() + Out.Leaves[1].Num() + Out.Leaves[2].Num();
	const FStaticMeshRenderData* RD = WoodMesh ? WoodMesh->GetRenderData() : nullptr;
	const int32 WoodUVs = RD && RD->LODResources.Num() ? RD->LODResources[0].GetNumTexCoords() : 0;
	return FString::Printf(TEXT("%s seed %d age %.1f day %.0f: wood UVs %d, mask %s: %d/%d branches, %d rings, wood %d tris, %d leaf clusters x %d tris, %d fruit, %d bloom (%.2f out, %d tris each), drawn h %.2f reach %.2f | summary h %.2f crown r %.2f leaves %.2f | evaluate %.2f ms, wood mesh %.1f ms"),
		*S.Name.ToString(), Seed, Age, DayOfYear, WoodUVs, ScarMask ? TEXT("yes") : TEXT("no"), Out.LiveBranches, Skeleton->GetBranches().Num(), Out.NumRings(), NumTriangles(WoodMesh),
		Leaves, NumTriangles(LeafMesh), Out.Fruit.Num(), Out.Blossoms.Num(), Season.Bloom, NumTriangles(BloomMesh), Out.Height, Out.Reach, Sum.Height, Sum.CrownRadius, Sum.LeafAmount,
		(T1 - T0) * 1000.0, (T2 - T1) * 1000.0);
}

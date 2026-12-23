#include "People/PeopleLife.h"
#include "LyudSimUnits.h"
#include "LyudMath.h"
#include "LyudStr.h"
#include "Birds/BirdLife.h"
#include "Sailing/LyudSailing.h"
#include "Sailing/LyudDinghy.h"
#include "Cruise/LyudCruiseScenery.h"
#include "Cruise/LyudMotorShip.h"
#include "World/LyudPrefetch.h"
#include "LyudMotion.h"
#include "People/LyudBodyAnim.h"
#include "Transport/LyudTransport.h"
#include "Bikes/LyudBike.h"
#include "Bikes/LyudBikeSubsystem.h"

#include "PeopleSim.h"
#include "CircleFestivals.h"
#include "Festival/LyudFestival.h"
#include "PeopleManners.h"
#include "SailPeople.h"
#include "BodyGestures.h"
#include "UI/LyudGameScreen.h"
#include "Bikes/HeroBike.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/Character.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tasks/Task.h"
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "BoothOwner.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LyudSave.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "NpcDialogue.h"
#include "LyudText.h"
#include "World/LyudSimFiles.h"
#include <atomic>
#include "AssetRegistry/IAssetRegistry.h"
#include "Plants/GameCalendar.h"
#include "City/LyudCityThings.h"
#include "Weather/LyudWind.h"
#include "Sky/Ephemeris.h"
#include "Sky/LyudRareSky.h"
#include "Sky/RareSkyModel.h"
#include "Sky/LyudSky.h"
#include "Fishing/LyudFishing.h"
#include "Sea/LyudSwim.h"
#include "HeroCharacter.h"
#include "Weather/LyudWeather.h"
#include "Festival/LyudFestival.h"
#include "Winter/LyudWinter.h"
#include "Sea/LyudSea.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#if __has_include("Railway/LyudRailway.h") && __has_include("../Railway/RailRun.h")
#include "Railway/LyudRailway.h"
#include "Railway/LyudTrain.h"
#include "../Railway/RailRun.h"
#define LYUD_HAS_RAILWAY 1
#else
#define LYUD_HAS_RAILWAY 0
#endif
#if __has_include("Doors/LyudDoor.h")
#include "Doors/LyudDoor.h"
#define LYUD_HAS_DOORS 1
#else
#define LYUD_HAS_DOORS 0
#endif

#include <cmath>

namespace LP = LyudPeople;

// the game's poses are the life's, in the same order (both lists end with Skate, Walrus)
static_assert((uint8)EPersonPose::Walrus + 1 == (uint8)LP::EPose::Num && (uint8)EPersonPose::Skate == (uint8)LP::EPose::Skate,
	"EPersonPose (PeopleLife.h) and LyudPeople::EPose (PeopleSim.h) must list the same poses in the same order");

static TAutoConsoleVariable<int32> CVarPeople(TEXT("lyud.People"), 1,
	TEXT("The people's life (UPeopleLifeSubsystem): 1 on, 0 off (the club's people stay at their stations as placed)."));
static TAutoConsoleVariable<float> CVarPeopleDraw(TEXT("lyud.People.DrawDistance"), 150.f,
	TEXT("People outdoors are drawn within this many metres of the camera (indoors within 40 m; graphics levels: View distance)."), ECVF_Scalability);
// the graphics levels (Config/DefaultScalability.ini, View distance) set both: every townsperson drawn is a skinned body with
// its clothes and materials, held in a pool per look, so their number is what the town's crowd costs in memory and in the
// render thread's work, whatever the resolution
static TAutoConsoleVariable<int32> CVarPeopleOwnBodies(TEXT("lyud.People.OwnBodies"), 1,
	TEXT("1: townsfolk wear their own generated bodies (Humans/Town/R_<key>) where imported; 0: the shared pool's looks only ")
	TEXT("(A/B of frame time and memory; switching re-picks every townsperson's model and hands their bodies back)."), ECVF_Default);
// their winter looks (docs/residents.md "Winter looks": the same person in a closed coat, a warm hat, a scarf and boots,
// Humans/Town/W_<key>, Content/PeopleData/town_looks_winter.json): from December to February, and in the frost at the
// edges of winter; a change of season is put on at most once a game day (the townsfolk's bodies handed back and taken
// again in the other look), the story's people keep theirs
static TAutoConsoleVariable<int32> CVarPeopleWinterDress(TEXT("lyud.People.WinterDress"), -1,
	TEXT("-1: townsfolk wear their winter looks (Humans/Town/W_<key>, where imported) by the calendar and the frost; ")
	TEXT("0: always the October looks; 1: always the winter ones (a switch applies at once)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPeopleTownBodies(TEXT("lyud.People.TownBodies"), 48,
	TEXT("At most this many townsfolk are drawn at once, the nearest to the camera (docs/town_life.md); the rest live unseen (graphics levels: View distance)."), ECVF_Scalability);
// a body handed back by a townsperson waits, hidden, for the next one of its look to come near: enough are kept for the
// crowd's edge to change hands without spawning, not every body a crowd ever needed
static TAutoConsoleVariable<int32> CVarPeopleParkedBodies(TEXT("lyud.People.ParkedBodies"), 24,
	TEXT("Hard ceiling of hidden townsfolk bodies kept for reuse; past it the longest parked is destroyed at once, two every quarter second (lyud.People.SpareBodies: how many are kept past 10 s)."), ECVF_Default);
// the warm spares: past this many parked bodies the longest parked go after a short wait, so a parked body's mesh and
// textures (TEXTUREGROUP_Character) are freed instead of held by the pool for minutes; ParkedBodies stays the hard ceiling
static TAutoConsoleVariable<int32> CVarPeopleSpareBodies(TEXT("lyud.People.SpareBodies"), 8,
	TEXT("Hidden townsfolk bodies kept loaded for reuse; past it the longest parked (for over 10 s) is destroyed, its model and textures freed (lyud.People.ParkedBodies: the hard ceiling)."), ECVF_Default);
// a townsperson coming into the nearest few with no parked body of their look gets a new one: a body made is a few
// milliseconds (its components, mesh and clips), and a crowd come into view at once (out of a cabin, a door, a clock jump)
// made all of them in one frame
static TAutoConsoleVariable<int32> CVarPeopleSpawnsPerFrame(TEXT("lyud.People.SpawnsPerFrame"), 2,
	TEXT("New townsfolk bodies made at most per frame beyond 30 m of the camera (nearer ones are made at once; the rest wait a frame or two, unseen)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPeopleParkedMinutes(TEXT("lyud.People.ParkedMinutes"), 3.f,
	TEXT("A hidden townsfolk body unused for this many minutes is destroyed, unless it is one of the last two of its look."), ECVF_Default);
// a long lens from afar (the trailer's drone shots over the promenade): a body past 50 m placed every third frame steps
// visibly at 20 Hz through a telephoto; for captures, every drawn body is placed every frame
static TAutoConsoleVariable<int32> CVarPeopleDriveAll(TEXT("lyud.People.DriveEveryFrame"), 0,
	TEXT("1: every drawn person is placed every frame, however far (captures with a long lens). 0: past 50 m or out of sight every third frame."), ECVF_Default);
// who of a crowd over lyud.People.TownBodies is drawn (docs/audits/people-spacing/body_fade.md): the nearest, but whoever is
// drawn in the view keeps their body, and a new one is given out of sight first (behind the camera, round a corner, out
// of a door, far off) so nobody vanishes or appears a few metres in front of the camera
static TAutoConsoleVariable<int32> CVarPeoplePopPick(TEXT("lyud.People.PopPick"), 1,
	TEXT("1: the townsfolk drawn are chosen with the view in mind (who is drawn in sight keeps their body, swaps go out of sight). 0: plain nearest lyud.People.TownBodies (the old pick: for before/after)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPeopleTownSlack(TEXT("lyud.People.TownBodiesSlack"), 6,
	TEXT("Townsfolk drawn in the view may keep their bodies this many over lyud.People.TownBodies (lyud.People.PopPick 1), till they leave the view."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPeoplePopNear(TEXT("lyud.People.PopNear"), 40.f,
	TEXT("Metres: a townsperson appearing or vanishing in the view nearer than this is a pop; a new one there in plain sight waits for the budget (lyud.People.SwapsInView)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPeopleSwapsInView(TEXT("lyud.People.SwapsInView"), 1.f,
	TEXT("How many townsfolk a second may appear near and in plain sight (lyud.People.PopPick 1; 2 at most at once); the rest wait for a moment out of sight or farther off."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPeopleFadeBodies(TEXT("lyud.People.FadeBodies"), 0.f,
	TEXT("Seconds a townsperson appearing or vanishing near in sight dithers in or out (the materials' BodyFade scalar: a masked dither, no translucency; only materials with it take it). 0: off."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarPeoplePopStats(TEXT("lyud.People.PopStats"), 0,
	TEXT("1: log PEOPLEPOP once a minute (townsfolk appearing/vanishing near in sight, swaps, held back, over the cap). 2: also each pop in sight as it happens. Setting it 0 logs what was counted."), ECVF_Default);
static TAutoConsoleVariable<float> CVarPeopleTownDraw(TEXT("lyud.People.TownDrawDistance"), 110.f,
	TEXT("Townsfolk are drawn within this many metres of the camera (the story's people: lyud.People.DrawDistance; graphics levels: View distance)."), ECVF_Scalability);
// graphics levels (Config/DefaultScalability.ini, Shadows): a skinned body moves every frame, so in the virtual shadow
// map its pages are drawn again every frame it is in them (draw commands on the render thread, the shadow pass on the
// GPU); a far one's shadow is a few pixels of a few pixels' person
static TAutoConsoleVariable<float> CVarPeopleShadowDistance(TEXT("lyud.People.ShadowDistance"), 0.f,
	TEXT("People's bodies (every ANpcBody: townsfolk, the named, passengers, guests) cast shadows only within this many metres of ")
	TEXT("the camera (off past it + 10%, checked four times a second, changed only on a crossing). 0: all of them (graphics levels: Shadows; Low 30, Medium 50)."),
	ECVF_Scalability);
/** lyud.People.ShadowDistance in cm (0: everybody casts). */
static float LyudPeopleShadowCm()
{
	return FMath::Max(0.f, CVarPeopleShadowDistance.GetValueOnGameThread()) * 100.f;
}
static TAutoConsoleVariable<int32> CVarPeopleAnyMap(TEXT("lyud.People.AnyMap"), 0,
	TEXT("1: run the people's life in any game map (the town's data), not only Lvl_Scene01."));
// the bodies drawn on their feet out of doors keep out of one another (Present, SepPush): a crowd's people a body's width
// apart, a walker stepping round whoever stands or walks in the way. Only where they are drawn, not in the life.
static TAutoConsoleVariable<int32> CVarPeopleSeparate(TEXT("lyud.People.Separate"), 1,
	TEXT("1: people drawn on their feet out of doors keep out of one another (a crowd a body's width apart, walkers step round); 0: drawn on their life's points as they are."));
static TAutoConsoleVariable<float> CVarPeopleSeparateRadius(TEXT("lyud.People.SeparateRadius"), 29.f,
	TEXT("A grown-up's body radius for lyud.People.Separate, cm (two stand at least twice this apart, centre to centre; a child by their size)."));

namespace PeopleLifeLocal
{

	/** A person's model: /Game/Characters/Humans/<Model>/SK_<Model>. */
	FString PeopleModelPath(const FString& Model)
	{
		// "Dir/Name" (the townsfolk's own: Town/R_amada_tomohiko) -> /Game/Characters/Humans/Dir/Name/SK_Name
		const FString Name = FPaths::GetCleanFilename(Model);
		return FString::Printf(TEXT("/Game/Characters/Humans/%s/SK_%s.SK_%s"), *Model, *Name, *Name);
	}

	/** Whose look a skeletal mesh is: <Model> of /Game/Characters/Humans/<Model>/SK_<Model>, else "" (not a person's model). */
	FString PeopleModelOf(const USkeletalMeshComponent* C)
	{
		const USkeletalMesh* M = C ? C->GetSkeletalMeshAsset() : nullptr;
		if (!M)
		{
			return FString();
		}
		const FString Root = TEXT("/Game/Characters/Humans/");
		const FString Path = M->GetPathName();
		if (!Path.StartsWith(Root))
		{
			return FString();
		}
		// the folder up to the mesh: <Model>/SK_<Model> or Dir/<Name>/SK_<Name>
		FString Folder = FPaths::GetPath(Path.Mid(Root.Len()));
		return !Folder.IsEmpty() && M->GetName() == TEXT("SK_") + FPaths::GetCleanFilename(Folder) ? Folder : FString();
	}

	const TCHAR* PeopleEventNames[] = { TEXT("Start"), TEXT("Arrive"), TEXT("Leave"), TEXT("TalkStart"), TEXT("TalkEnd"), TEXT("Ride"), TEXT("Away"), TEXT("Back"),
		TEXT("StreetMeet"), TEXT("StreetNod"), TEXT("DoorHold"), TEXT("Got"), TEXT("Used"), TEXT("Watch") };
	static_assert(UE_ARRAY_COUNT(PeopleEventNames) == (int32)LP::EEvent::Num, "a name for every event of the life (LyudPeople::EEvent)");
}

using namespace PeopleLifeLocal;

/** The bodies' clip names, made once (ANpcBody::Drive asks for them every frame for every body). */
namespace PeopleClip
{
	static const FName Walk(TEXT("Walk")), Run(TEXT("Run")), Push(TEXT("Push")), SitDown(TEXT("SitDown")), StandUp(TEXT("StandUp")),
		LieDown(TEXT("LieDown")), GetUp(TEXT("GetUp")), Talk(TEXT("Talk")), Nod(TEXT("Nod")), ShakeHead(TEXT("ShakeHead")), FoldArms(TEXT("FoldArms")), Look(TEXT("Look")),
		StandIdle(TEXT("StandIdle")), Stand(TEXT("Stand")), Sit(TEXT("Sit")), SitIdle(TEXT("SitIdle")), SitTalk(TEXT("SitTalk")),
		Computer(TEXT("Computer")), Eat(TEXT("Eat")), Read(TEXT("Read")), Sleep(TEXT("Sleep"));
}

/** The people's data parsed off the game thread: plain C++ only (LyudPeople::FWorld, std::string), no UObject, no config,
 *  no calendar. bDone is set last, with release order, by the task. */
struct FPeopleSimLoad
{
	std::atomic<bool> bDone{ false };
	bool bOk = false;
	double Ms = 0.0;
	TPimplPtr<LP::FWorld> World;
};

namespace PeopleLifeLocal
{
	/** Content/PeopleData and Content/AnimalsData as UTF-8 paths for LyudSimFiles::Read (on the game thread). */
	void SimDirs(std::string& Dir, std::string& Animals)
	{
		Dir = LyudSimFiles::ContentDir(TEXT("PeopleData"));
		Animals = LyudSimFiles::ContentDir(TEXT("AnimalsData"));
	}

	/** A fresh life with the game's options and file reader: FFileHelper (pak files, Unicode paths, docs/packaging.md F2)
	 *  instead of the sim's std::ifstream. Safe on any thread. */
	TPimplPtr<LP::FWorld> NewSimWorld()
	{
		TPimplPtr<LP::FWorld> W = MakePimpl<LP::FWorld>();
		W->Opt.SettleBatch = 24;       // the townsfolk placed over some forty frames after a load or a clock jump (a decision each: 120 a frame was a 24 ms frame)
		W->ReadFileFn = &LyudSimFiles::Read;
		return W;
	}
}

// --- the subsystem ------------------------------------------------------------------------------------

UPeopleLifeSubsystem::UPeopleLifeSubsystem() = default;
UPeopleLifeSubsystem::~UPeopleLifeSubsystem() = default;

UPeopleLifeSubsystem* UPeopleLifeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UPeopleLifeSubsystem>() : nullptr;
}

bool UPeopleLifeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UPeopleLifeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPeopleLifeSubsystem, STATGROUP_Tickables);
}

void UPeopleLifeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bWantStart = InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")) || CVarPeopleAnyMap.GetValueOnGameThread() != 0;
	StartDelay = 0.5f;      // after a load has been applied (the tick after BeginPlay)
	if (!bWantStart)
	{
		return;
	}
	// the data parses while the rest of the world builds and StartDelay runs out (docs/startup.md finding 4)
	if (CVarPeople.GetValueOnGameThread() != 0)
	{
		LaunchSimLoad();
	}
	// and the voice lines' lip-sync table, used at the first spoken line (finding 5)
	ULyudBodyAnimInstance::PrefetchLipSync();
	// and the clips' rest (SK_Guy_a's feet and pelvis), read once by every body's feet and standing pelvis
	ULyudBodyAnimInstance::PrefetchFeetClipRest();
	// registered now so a load restores Homes and Memory before the life starts
	if (ULyudSaveSubsystem* Save = ULyudSaveSubsystem::Get(&InWorld))
	{
		Save->RegisterSaveObject(TEXT("PeopleLife"), this);
		Save->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			bLoaded = true;
			if (bStarted)
			{
				ApplySaved();
			}
		});
		Save->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncMemory(true); });
	}
}

void UPeopleLifeSubsystem::Deinitialize()
{
	// the save subsystem outlives the level: the old world's hooks must not fire into the next one
	if (ULyudSaveSubsystem* Save = ULyudSaveSubsystem::Get(this))
	{
		Save->OnAfterLoad.RemoveAll(this);
		Save->OnBeforeSave.RemoveAll(this);
	}
	Stop();
	// a parse still under way finishes on its own (the task holds the job and its FWorld, not this) and is dropped
	SimLoad.Reset();
	SimLoadTask = UE::Tasks::FTask();
	Super::Deinitialize();
}

void UPeopleLifeSubsystem::LaunchSimLoad()
{
	if (SimLoad.IsValid())
	{
		return;
	}
	TSharedPtr<FPeopleSimLoad, ESPMode::ThreadSafe> Job = MakeShared<FPeopleSimLoad, ESPMode::ThreadSafe>();
	Job->World = NewSimWorld();
	std::string Dir, Animals;
	SimDirs(Dir, Animals);
	SimLoad = Job;
	// only the file reads and the parse into the job's own FWorld: nothing of this subsystem, no UObject
	SimLoadTask = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job, PeopleDir = MoveTemp(Dir), AnimalsDir = MoveTemp(Animals)]()
	{
		const double T0 = FPlatformTime::Seconds();
		Job->bOk = Job->World->Load(PeopleDir, AnimalsDir);
		Job->Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		Job->bDone.store(true, std::memory_order_release);
	});
}

bool UPeopleLifeSubsystem::Start()
{
	TPimplPtr<LP::FWorld> W;
	if (TSharedPtr<FPeopleSimLoad, ESPMode::ThreadSafe> Job = MoveTemp(SimLoad))
	{
		SimLoad.Reset();
		if (!Job->bDone.load(std::memory_order_acquire))
		{
			const double T0 = FPlatformTime::Seconds();
			SimLoadTask.Wait();
			UE_LOG(LogTemp, Display, TEXT("PeopleLife: waited %.1f ms for the data parse"), (FPlatformTime::Seconds() - T0) * 1000.0);
		}
		SimLoadTask = UE::Tasks::FTask();
		// (Wait returns once the task has run; this acquire pairs with the task's release of bDone and orders its writes)
		const bool bReady = Job->bDone.load(std::memory_order_acquire);
		ensureMsgf(bReady, TEXT("PeopleLife: the data parse is not done after Wait"));
		UE_LOG(LogTemp, Display, TEXT("PeopleLife: data parsed on a worker in %.0f ms"), Job->Ms);
		W = MoveTemp(Job->World);
		if (!Job->bOk)
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: %s"), UTF8_TO_TCHAR(W->LastError.c_str()));
			return false;
		}
	}
	else
	{
		W = NewSimWorld();
		std::string Dir, Animals;
		SimDirs(Dir, Animals);
		if (!W->Load(Dir, Animals))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: %s"), UTF8_TO_TCHAR(W->LastError.c_str()));
			return false;
		}
	}
	Sim = MoveTemp(W);
	FlatIndex.Reset();
	WindowIndex.Reset();
	for (int32 I = 0; I < (int32)Sim->Places.size(); I++)
	{
		const LP::FPlace& Pl = Sim->Places[I];
		if (!Pl.Windows.empty())
		{
			FlatIndex.Add(FName(UTF8_TO_TCHAR(Pl.Id.c_str())), I);
			for (const std::string& Win : Pl.Windows)
			{
				WindowIndex.Add(FName(UTF8_TO_TCHAR(Win.c_str())), I);
			}
		}
	}
	LoadManners();
	if (ULyudWeatherSubsystem* Storms = ULyudWeatherSubsystem::Get(GetWorld()))
	{
		Storms->OnLightning.AddUniqueDynamic(this, &UPeopleLifeSubsystem::OnThunder);
	}
	TownAllowed.Init(false, (int32)Sim->People.size());
	ThingHolds.Reset();
	for (int32 I = 0; I < (int32)Sim->Slots.size(); I++)
	{
		if (!Sim->Slots[(size_t)I].Thing.empty())
		{
			FThingHold& H = ThingHolds.AddDefaulted_GetRef();
			H.Slot = I;
			H.Thing = UTF8_TO_TCHAR(Sim->Slots[(size_t)I].Thing.c_str());
		}
	}
	ThingHoldTimer = 0.f;
	GuestFlags.Reset();
	bGuestFlagsListed = false;
	GuestFlagResend = 0.f;
	bLightSinksBound = false;
	LightSinks.Reset();
	LightTimer = 0.5f;  // (its own phase among the slow beats: see SaveTimer)
	bLightsAll = false;
	UpdateClock(true);
	ApplyWanted();      // (before the townsfolk are placed: a holiday's morning has no school, a festival night keeps them up)
	ResolveModels();
	BindClub();
	BindRailway();
	BindWinter();
	if (bLoaded || Homes.Num() > 0)
	{
		ApplySaved();
	}
	else
	{
		Sim->AssignHomes();
		// a new game (the clock within a couple of minutes of the start date): the club scene as it is
		const FDateTime Now = UGameCalendar::NowIn(GetWorld());
		const FDateTime StartDate = GetDefault<UGameCalendar>()->StartDate;
		if (FMath::Abs((Now - StartDate).GetTotalSeconds()) < 180.0)
		{
			Sim->NewGame();
		}
		else
		{
			Sim->Resettle();
		}
	}
	int32 Flats = 0;
	for (const LP::FPlace& P : Sim->Places)
	{
		Flats += P.Kind == "flat" ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: sun %.2f..%.2f"), Sim->Sunrise, Sim->Sunset);
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: %d people, %d activities, %d places (%d flats), %d slots, %d club actors; %s"),
		(int32)Sim->People.size(), (int32)Sim->Activities.size(), (int32)Sim->Places.size(), Flats, (int32)Sim->Slots.size(), ClubActors.Num(),
		UTF8_TO_TCHAR(Sim->Report().c_str()));
	return true;
}

void UPeopleLifeSubsystem::Stop()
{
	for (ANpcBody* Body : Bodies)
	{
		if (Body)
		{
			Body->Destroy();
		}
	}
	Bodies.Reset();
	for (ANpcBody* Body : TownBodies)
	{
		if (IsValid(Body))
		{
			Body->Destroy();
		}
	}
	TownBodies.Reset();
	TownPool.Reset();
	Parked.Reset();
	TownNear.Reset();
	Manners.Reset();
	if (PropLoad.IsValid())
	{
		PropLoad->CancelHandle();
		PropLoad.Reset();
	}
	PropMeshes.Reset();
	EaselMesh = nullptr;
	BucketMesh = nullptr;
	ChessMesh = nullptr;
	SetLightsDriven(false);     // the buildings light themselves again (a seeded evening)
	LightSinks.Reset();
	bLightSinksBound = false;
	LastLightBind = -1e9;
	for (const TPair<FString, TObjectPtr<AActor>>& Pair : ClubActors)
	{
		ShowPlaced(Pair.Value, true);
	}
	ClubActors.Reset();
	ClubSlotActors.Reset();
	OwnerPersonId = INDEX_NONE;
	GroundCache.Reset();
	DriveOwed.Reset();
	for (AActor* Stray : StrayActors)
	{
		ShowPlaced(Stray, true);
	}
	StrayActors.Reset();
	ShownModels.Reset();
	ModelOwners.Reset();
	if (Owner)
	{
		Owner->SetAway(false);
		Owner = nullptr;
	}
	Talkable.Reset();
	TrainSeats.Reset();
	bRailSynced = false;
	if (Sim)
	{
		// whoever was clearing snow gives the stretch back to the winter (it outlives this life: lyud.People 0)
		for (LP::FPerson& P : Sim->People)
		{
			Sim->DropSweep(P);
		}
	}
	UpdateThingHolds(true);
	ThingHolds.Reset();
	UpdateGuestFlags(0.f, true);
	GuestFlags.Reset();
	bGuestFlagsListed = false;
	Sim.Reset();
	bStarted = false;
}

// --- the sea railway ----------------------------------------------------------------------------------

void UPeopleLifeSubsystem::BindRailway()
{
#if LYUD_HAS_RAILWAY
	// the timetable on the life's clock: the railway's NowSeconds counts whole days of the calendar, the life's from the
	// start date; RailOffset (UpdateRailway, every tick) is the difference
	TWeakObjectPtr<UPeopleLifeSubsystem> Self(this);
	auto Stops = [Self](const std::string& From, const std::string& To, int32& A, int32& B, int32& Dir) -> const ULyudRailwaySubsystem*
	{
		const ULyudRailwaySubsystem* R = Self.IsValid() ? ULyudRailwaySubsystem::Get(Self.Get()) : nullptr;
		if (!R || !R->IsRunning() || !R->GetRun())
		{
			return nullptr;
		}
		A = R->FindStop(FName(UTF8_TO_TCHAR(From.c_str())));
		B = R->FindStop(FName(UTF8_TO_TCHAR(To.c_str())));
		const std::vector<LyudRail::FStop>& S = R->GetRun()->Params().Stops;
		if (A < 0 || B < 0 || A >= (int32)S.size() || B >= (int32)S.size() || A == B)
		{
			return nullptr;
		}
		Dir = S[B].S > S[A].S ? 1 : -1;
		return R;
	};
	// (the life's clock is negative before the start date: the doors' time is returned through Doors, never as -1)
	// asked from every score of every island activity: one line when the trains stop answering, not one per question
	TSharedRef<bool> bSaidNoTrain = MakeShared<bool>(false);
	Sim->TrainNext = [Self, Stops, bSaidNoTrain](const std::string& From, const std::string& To, double Time, double& Doors) -> bool
	{
		int32 A = -1, B = -1, Dir = 1;
		const ULyudRailwaySubsystem* R = Stops(From, To, A, B, Dir);
		if (!R)
		{
			if (!*bSaidNoTrain)
			{
				*bSaidNoTrain = true;
				UE_LOG(LogTemp, Log, TEXT("PeopleLife: no train %hs -> %hs (stops %d %d); quiet until the trains answer again"), From.c_str(), To.c_str(), A, B);
			}
			return false;
		}
		*bSaidNoTrain = false;
		const double Off = Self->RailOffset;
		const double When = R->NextDoorsOpen(A, Dir, Time + Off);
		Doors = When - Off;
		return When >= 0.0;
	};
	Sim->TrainRide = [Stops](const std::string& From, const std::string& To) -> double
	{
		int32 A = -1, B = -1, Dir = 1;
		const ULyudRailwaySubsystem* R = Stops(From, To, A, B, Dir);
		return R ? R->RideSeconds(A, B, Dir) : -1.0;
	};
#endif
}

void UPeopleLifeSubsystem::UpdateRailway()
{
#if LYUD_HAS_RAILWAY
	const ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	if (!R || !R->IsRunning())
	{
		return;
	}
	RailOffset = R->NowSeconds() - LastSeconds;
	if (bRailSynced)
	{
		return;
	}
	// the halts where the railway has them: the stair's foot, the boarding points along the deck
	bRailSynced = true;
	for (int32 Stop = 0; Stop < R->NumStops(); Stop++)
	{
		// the life's frame is Unreal metres (world cm / 100: people_places.json "frame": "unreal_metres", LyudSimUnits::ToUE),
		// not the map's metres (those are 7.9 m off in Y: the portal face)
		const FVector Foot = R->GetStopEntrance(Stop) / 100.0;
		std::vector<LP::V3> Board;
		for (int32 K = 0; K < 8; K++)
		{
			const FVector B = R->GetBoardingPoint(Stop, K) / 100.0;
			Board.emplace_back(B.X, B.Y, B.Z);
		}
		if (!Sim->SetRailStop(TCHAR_TO_UTF8(*R->GetStopId(Stop).ToString()), LP::V3(Foot.X, Foot.Y, Foot.Z), Board))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: no halt %s in people_places.json (tools/people_map.py)"), *R->GetStopId(Stop).ToString());
		}
	}
#endif
}

void UPeopleLifeSubsystem::PresentTrainRider(int32 Id, const FVector& Cam, float Draw, float DeltaTime)
{
	ANpcBody* Body = Id < Bodies.Num() ? Bodies[Id].Get() : nullptr;
#if LYUD_HAS_RAILWAY
	const LP::FPerson& P = Sim->People[Id];
	const ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	FIntPoint* Seat = TrainSeats.Find(Id);
	if (R && R->IsRunning() && R->NumTrains() > 0)
	{
		if (!Seat)
		{
			// the train standing at their halt (else the first), a free seat (spread over the car from a seat of their own)
			const int32 From = P.RailFrom >= 0 ? R->FindStop(FName(UTF8_TO_TCHAR(Sim->Places[P.RailFrom].Stop.c_str()))) : -1;
			int32 Train = 0;
			for (int32 T = 0; T < R->NumTrains(); T++)
			{
				const ALyudTrain* Tr = R->GetTrain(T);
				if (Tr && From >= 0 && Tr->GetInfo().Stop == From)
				{
					Train = T;
				}
			}
			const ALyudTrain* Tr = R->GetTrain(Train);
			const int32 N = Tr ? Tr->NumSeats() : 0;
			int32 Pick = -1;
			for (int32 K = 0; K < N && Pick < 0; K++)
			{
				const int32 S = (Id * 7 + K * 5) % N;
				// (the hero's own seat is taken too: a resident was sat down in him)
				bool bTaken = Tr->GetPlayerSeat() == S;
				for (const TPair<int32, FIntPoint>& Other : TrainSeats)
				{
					bTaken |= Other.Value == FIntPoint(Train, S);
				}
				Pick = bTaken ? -1 : S;
			}
			Seat = &TrainSeats.Add(Id, FIntPoint(Train, Pick));
		}
		const ALyudTrain* Tr = R->GetTrain(Seat->X);
		FTransform T;
		if (Tr && Seat->Y >= 0 && Tr->GetInfo().bVisible && Tr->GetSeat(Seat->Y, T) && FVector::Dist(T.GetLocation(), Cam) < Draw)
		{
			// the seat's frame is on the floor under its front edge; the body sits over the floor under the seat's middle
			const FVector At = T.GetLocation() - T.GetUnitAxis(EAxis::X) * 20.0;
			Body = BodyFor(Id);
			if (Body)
			{
				Body->SetShown(true);
				Body->SetManner(0, 0, 0.f, -1.f, false, nullptr, nullptr);      // no frozen manner prop on the train (Present)
				Body->Drive(At, T.Rotator().Yaw, EPersonPose::Sit, 0, 0.f, ALyudTrain::SeatHeight, DeltaTime, true);
				// (a rider is hidden to the nearest-few pick: off the train in sight, the body is kept till the next pick, not
				// handed back the frame they step off and made again a quarter second later)
				if (TownAllowed.IsValidIndex(Id))
				{
					TownAllowed[Id] = true;
				}
			}
			return;
		}
	}
#endif
	if (Body && Id < (int32)Sim->People.size() && Sim->People[Id].bTown)
	{
		// a townsperson's body back to the pool while the train is out of sight, not held hidden the whole ride
		ReleaseBody(Id);
	}
	else if (Body)
	{
		Body->SetShown(false);
	}
}

void UPeopleLifeSubsystem::ApplySaved()
{
	LP::FWorld& S = *Sim;
	bGuestFlagsListed = false;      // the homes are assigned again: the guests listed again by them
	for (LP::FPlace& P : S.Places)
	{
		P.Residents.clear();
	}
	for (LP::FPerson& P : S.People)
	{
		P.Home = -1;
	}
	for (const TPair<FString, FString>& H : Homes)
	{
		if (H.Key.StartsWith(TEXT("t_")))
		{
			continue;       // a townsperson's household: their flat is townsfolk.json's (AssignHomes)
		}
		if (!S.SetHome(TCHAR_TO_UTF8(*H.Key), TCHAR_TO_UTF8(*H.Value)))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: the saved home %s of %s is gone"), *H.Value, *H.Key);
		}
	}
	S.AssignHomes();
	SyncMemory(false);
	UpdateClock(true);
	S.Resettle();
	SyncMemory(false);      // the needs as saved (Resettle guesses tiredness and hunger from the hour)
	// the saved day's clothes before the picture fades in (a winter save loaded into an October start)
	DressForSeasonNow();
	ForgetBodyPoses();
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: restored %d homes; %s"), Homes.Num(), UTF8_TO_TCHAR(S.Report().c_str()));
}

void UPeopleLifeSubsystem::ForgetBodyPoses()
{
	// (a body drawn on is otherwise sprung over from where it was: somebody walking before the load, sitting at the same
	// spot after it, turned round on the seat and slid back into it out of the walk clip, a sleeper blended from their
	// standing; the bodies of the hidden are told afresh as they are shown anyway)
	for (ANpcBody* Body : Bodies)
	{
		if (IsValid(Body))
		{
			Body->ForgetPose();
		}
	}
}

void UPeopleLifeSubsystem::SyncMemory(bool bToSave)
{
	if (!Sim)
	{
		return;
	}
	LP::FWorld& S = *Sim;
	if (bToSave)
	{
		Homes.Reset();
		for (const LP::FPerson& P : S.People)
		{
			if (P.bTown)
			{
				continue;       // hundreds of them: homes from townsfolk.json, needs guessed from the hour (Resettle)
			}
			if (P.Home >= 0)
			{
				Homes.Add(UTF8_TO_TCHAR(P.Household.c_str()), UTF8_TO_TCHAR(S.Places[P.Home].Id.c_str()));
			}
			FPersonMemory& M = Memory.FindOrAdd(UTF8_TO_TCHAR(P.Key.c_str()));
			M.Needs.SetNum(LP::NumNeeds);
			for (int32 N = 0; N < LP::NumNeeds; N++)
			{
				M.Needs[N] = P.N[N];
			}
		}
		return;
	}
	for (LP::FPerson& P : S.People)
	{
		if (const FPersonMemory* M = Memory.Find(UTF8_TO_TCHAR(P.Key.c_str())))
		{
			for (int32 N = 0; N < LP::NumNeeds && N < M->Needs.Num(); N++)
			{
				// a damaged save: a need that isn't a number keeps Resettle's guess, one out of range is brought back in
				const float Need = M->Needs[N];
				if (FMath::IsFinite(Need))
				{
					P.N[N] = FMath::Clamp(Need, 0.f, 1.f);
				}
			}
		}
	}
}

void UPeopleLifeSubsystem::BindWinter()
{
	// the shovel activity (activities.json "snow"): the winter's dirty path patches as stretches to clear
	TWeakObjectPtr<UPeopleLifeSubsystem> Self(this);
	Sim->SnowJobs = [Self](const LP::V3& Near, int Max, std::vector<LP::FWorld::FSnowJob>& Out)
	{
		ULyudWinterSubsystem* W = Self.IsValid() ? ULyudWinterSubsystem::Get(Self.Get()) : nullptr;
		if (!W || !W->IsReady())
		{
			return;
		}
		TArray<int32> Patches;
		W->FindDirtyPatches(LyudSimUnits::ToUE(Near), 25000.f, Max, 4.f, Patches);
		for (const int32 P : Patches)
		{
			FVector A, B;
			if (W->GetPatchLine(P, A, B))
			{
				LP::FWorld::FSnowJob J;
				J.Job = P;
				J.From = LyudSimUnits::FromUE<LyudPeople::V3>(A);
				J.To = LyudSimUnits::FromUE<LyudPeople::V3>(B);
				J.Cm = W->GetPatchSnow(P);
				Out.push_back(J);
			}
		}
	};
	Sim->SnowProgress = [Self](int Person, int Job, float Progress) -> bool
	{
		ULyudWinterSubsystem* W = Self.IsValid() ? ULyudWinterSubsystem::Get(Self.Get()) : nullptr;
		if (!W)
		{
			return false;
		}
		if (Progress < 0.f)
		{
			W->ReleasePatch(Job, Person);
			return true;
		}
		if (Progress == 0.f && !W->ClaimPatch(Job, Person))
		{
			return false;
		}
		W->SetPatchProgress(Job, Progress);
		if (Progress >= 1.f)
		{
			W->ReleasePatch(Job, Person);
		}
		return true;
	};
}

bool UPeopleLifeSubsystem::UpdateClock(bool bFirst)
{
	LP::FWorld& S = *Sim;
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const double Seconds = (Now - GetDefault<UGameCalendar>()->StartDate).GetTotalSeconds();
	S.Hour = LyudMath::DayHour(Now);
	S.Weekday = (int)Now.GetDayOfWeek();     // Monday = 0
	S.Week = (int)FMath::FloorToDouble((Now - FDateTime(2001, 1, 1)).GetTotalDays() / 7.0);     // 1 January 2001 was a Monday: who is on a stay now
	S.Time = Seconds;
	// the festivals' days for the circles (the choir's concert, its long rehearsals): once a day, once the calendar is read
	if (S.DayIndex() != CircleFestDay && !S.Circles.empty())
	{
		const ULyudFestivalSubsystem* Fest = ULyudFestivalSubsystem::Get(GetWorld());
		if (const LyudFest::FCalendar* Cal = Fest ? Fest->GetCalendar() : nullptr)
		{
			CircleFestDay = S.DayIndex();
			std::vector<int> FestDays;
			LyudPeople::CircleFestivalDays(*Cal, S.DayIndex(), FestDays);
			S.SetFestivalDays(FestDays);
		}
	}
	const int32 Day = Now.GetDayOfYear() + Now.GetYear() * 400;
	if (Day != SunDay)
	{
		SunDay = Day;
		LyudEphemeris::TownSunTimes(Now, S.Sunrise, S.Sunset, &S.SunYaw);
	}
	S.bSunUp = S.Hour > S.Sunrise && S.Hour < S.Sunset;
	// in the rain people hurry along outdoors
	const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(GetWorld());
	S.bRain = Weather && Weather->GetSky().Rain > 0.25f;
	// and choose what to do by the weather (a bench in the drizzle, the beach in the frost: PeopleSim's Score)
	S.Rain = Weather ? Weather->GetSky().Rain : 0.f;
	S.TempC = Weather ? Weather->GetSky().TempC : 12.f;
	// and how dark the day is: the lamps in the flats go on sooner under thick cloud and rain (PeopleSim FlatLitNow)
	if (Weather)
	{
		const FLyudSkyWeather Sky = Weather->GetSky();
		S.Gloom = FMath::Clamp(0.6f * Sky.Cloud + 0.35f * FMath::Min(1.f, Sky.Rain / 4.f) + 0.25f * Sky.Fog, 0.f, 1.f);
	}
	// and the wind (a kite on the beach wants a breeze: activities.json "wind")
	const ULyudWindSubsystem* WindSys = ULyudWindSubsystem::Get(GetWorld());
	S.Wind = WindSys ? WindSys->GetMeanSpeed() : 5.f;
	if (!bFirst && bClockSeen && FMath::Abs(Seconds - LastSeconds) > 900.0)
	{
		UE_LOG(LogTemp, Display, TEXT("PeopleLife: the clock jumped %.2f h; people resettled"), (Seconds - LastSeconds) / 3600.0);
		UpdateSailing();        // the sailing school's groups as at the new hour, so its people are placed at their session
		S.Resettle();
		ForgetBodyPoses();
		LastSeconds = Seconds;
		return true;
	}
	LastSeconds = Seconds;
	bClockSeen = true;
	return false;
}

/** The scene's people placed at their stations (SkeletalMeshActors at a station's chair) and the owner in his booth. */
void UPeopleLifeSubsystem::BindClub()
{
	LP::FWorld& S = *Sim;
	UWorld* World = GetWorld();
	for (TActorIterator<ABoothOwner> It(World); It; ++It)
	{
		Owner = *It;
	}
	// the booth's owner by id, for Present (no string compare of everybody's key every frame)
	OwnerPersonId = INDEX_NONE;
	for (const LP::FPerson& P : S.People)
	{
		if (P.Key == "owner")
		{
			OwnerPersonId = P.Id;
			break;
		}
	}
	// the scene's people: every placed actor with somebody's model (people.json's people, ResolveModels)
	struct FPlacedPerson
	{
		AActor* Actor;
		int32 Person;
	};
	TArray<FPlacedPerson> Placed;
	for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
	{
		const int32* Who = ModelOwners.Find(PeopleModelOf(It->GetSkeletalMeshComponent()));
		if (Who)
		{
			Placed.Add({ *It, *Who });
		}
	}
	// a station shows its own person's placed actor (the one with their model nearest its chair), nobody else's
	TSet<AActor*> Bound;
	for (const LP::FSlot& Sl : S.Slots)
	{
		if (Sl.Kind != "club_seat")
		{
			continue;
		}
		int32 Sitter = -1;
		for (const LP::FPerson& P : S.People)
		{
			if (P.ClubSeat == Sl.Tag)
			{
				Sitter = P.Id;
				break;
			}
		}
		const FVector Chair = LyudSimUnits::ToUE(Sl.Pos);
		AActor* Best = nullptr;
		double BestD = 150.0;
		for (const FPlacedPerson& A : Placed)
		{
			const double D = FVector::Dist2D(A.Actor->GetActorLocation(), Chair);
			if (A.Person == Sitter && !Bound.Contains(A.Actor) && D < BestD)
			{
				BestD = D;
				Best = A.Actor;
			}
		}
		if (Best)
		{
			ClubActors.Add(UTF8_TO_TCHAR(Sl.Tag.c_str()), Best);
			Bound.Add(Best);
		}
	}
	// the same by slot (each club seat: its tag's actor), for Present
	ClubSlotActors.Reset();
	ClubSlotActors.SetNum((int32)S.Slots.size());
	for (int32 I = 0; I < (int32)S.Slots.size(); I++)
	{
		if (S.Slots[I].Kind == "club_seat")
		{
			ClubSlotActors[I] = ClubActors.FindRef(UTF8_TO_TCHAR(S.Slots[I].Tag.c_str()));
		}
	}
	// any other copy of somebody (their model at a station not theirs, a stand-in left in the level) is never shown
	for (const FPlacedPerson& A : Placed)
	{
		if (!Bound.Contains(A.Actor))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: %s in the level shows %hs away from their station: hidden (one person, one body)"),
				*A.Actor->GetActorNameOrLabel(), S.People[A.Person].Key.c_str());
			StrayActors.Add(A.Actor);
			ShowPlaced(A.Actor, false);
		}
	}
}

static void UPeopleLifeSubsystem_TownModels(const LP::FWorld& S, TArray<FString>& ShownModels, const TMap<FString, FString>* Winter);

bool UPeopleLifeSubsystem::WinterDressWanted() const
{
	const int32 Forced = CVarPeopleWinterDress.GetValueOnGameThread();
	if (Forced >= 0)
	{
		return Forced != 0;
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const int32 M = Now.GetMonth(), D = Now.GetDay();
	if (M == 12 || M == 1 || M == 2)
	{
		return true;
	}
	// the edges of winter by the weather (a little held either way: a day round the line doesn't change twice)
	const float T = Sim ? Sim->TempC : 10.f;
	if ((M == 11 && D >= 15) || (M == 3 && D <= 20))
	{
		return T < (bWinterDress ? 4.f : 1.f);
	}
	if (M == 10 || M == 11 || M == 3 || M == 4)
	{
		return T < (bWinterDress ? -1.f : -4.f);
	}
	return false;
}

void UPeopleLifeSubsystem::DressForSeasonNow()
{
	// a load, a sleep, a journey: the picture is still dark or fading when the season changes under it, so the bodies there
	// are put in the season's clothes at once, in place (their mesh swapped on the same body: no body made, nothing handed
	// back to be made again next to the camera), instead of each waiting to leave the view as a day's change does
	if (!Sim || WinterModels.Num() == 0)
	{
		return;
	}
	WinterDressDay = UGameCalendar::NowIn(GetWorld()).GetDate();
	AppliedWinterForce = CVarPeopleWinterDress.GetValueOnGameThread();
	if (WinterDressWanted() == bWinterDress)
	{
		return;
	}
	ResolveModels();
	int32 Dressed = 0;
	for (const LP::FPerson& P : Sim->People)
	{
		ANpcBody* Worn = P.bTown && P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr;
		if (!Worn || !ShownModels.IsValidIndex(P.Id) || ShownModels[P.Id].IsEmpty() || Worn->MeshName == ShownModels[P.Id])
		{
			continue;
		}
		if (Worn->Setup(ShownModels[P.Id], UTF8_TO_TCHAR(P.ComputerClip.c_str())))
		{
			Worn->ForgetPose();
			Dressed++;
		}
		else
		{
			ReleaseBody(P.Id);
		}
	}
	// (the rest, parked in the pool in the other look, are taken by nobody now and trimmed as usual)
	bSeasonSweep = false;
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: townsfolk in their %s looks at once (%d bodies dressed in place)"),
		bWinterDress ? TEXT("winter") : TEXT("October"), Dressed);
}

void UPeopleLifeSubsystem::LoadWinterLooks()
{
	bWinterLooksTried = true;
	WinterModels.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("PeopleData/town_looks_winter.json"))))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	const TSharedPtr<FJsonObject>* People = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetObjectField(TEXT("people"), People))
	{
		UE_LOG(LogTemp, Warning, TEXT("PeopleLife: PeopleData/town_looks_winter.json unreadable: no winter looks"));
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& It : (*People)->Values)
	{
		const TSharedPtr<FJsonObject>* One = nullptr;
		FString Model;
		if (It.Value.IsValid() && It.Value->TryGetObject(One) && (*One)->TryGetStringField(TEXT("model"), Model) && !Model.IsEmpty())
		{
			WinterModels.Add(It.Key, Model);
		}
	}
}

void UPeopleLifeSubsystem::ResolveModels()
{
	const LP::FWorld& S = *Sim;
	if (!bWinterLooksTried)
	{
		LoadWinterLooks();
	}
	bWinterDress = WinterDressWanted();
	WinterDressDay = UGameCalendar::NowIn(GetWorld()).GetDate();
	ShownModels.Init(FString(), (int32)S.People.size());
	ModelOwners.Reset();
	auto Exists = [](const FString& Model)
	{
		return !Model.IsEmpty() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(PeopleModelPath(Model)));
	};
	// their own models first: the body made for them (the club's people's mesh is their own)
	for (const LP::FPerson& P : S.People)
	{
		if (P.bTown)
		{
			continue;
		}
		const FString Own = UTF8_TO_TCHAR(P.Body.c_str());
		if (!Exists(Own))
		{
			continue;
		}
		if (const int32* Other = ModelOwners.Find(Own))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: %hs and %hs have the same body %s in people.json: only %hs is shown"),
				S.People[*Other].Key.c_str(), P.Key.c_str(), *Own, S.People[*Other].Key.c_str());
			continue;
		}
		ModelOwners.Add(Own, P.Id);
		ShownModels[P.Id] = Own;
	}
	// then those whose body isn't made yet: the stand-in people.json names, only while it is nobody else's face
	for (const LP::FPerson& P : S.People)
	{
		if (!ShownModels[P.Id].IsEmpty() || P.bTown)
		{
			continue;
		}
		const FString Stand = UTF8_TO_TCHAR(P.Mesh.c_str());
		const int32* Other = ModelOwners.Find(Stand);
		if (Exists(Stand) && !Other)
		{
			ModelOwners.Add(Stand, P.Id);
			ShownModels[P.Id] = Stand;
			continue;
		}
		UE_LOG(LogTemp, Warning, TEXT("PeopleLife: %hs has no model of their own yet (%s) and %s is %hs: lives unseen"),
			P.Key.c_str(), *PeopleModelPath(UTF8_TO_TCHAR(P.Body.c_str())), *Stand,
			Other ? S.People[*Other].Key.c_str() : "missing");
	}
	UPeopleLifeSubsystem_TownModels(S, ShownModels, bWinterDress && WinterModels.Num() > 0 ? &WinterModels : nullptr);
}

static void UPeopleLifeSubsystem_TownModels(const LP::FWorld& S, TArray<FString>& ShownModels, const TMap<FString, FString>* Winter)
{
	// the townsfolk borrow models from the shared pool for now (a generator will make their own): many of a look, never
	// one of the story's people's registry (ModelOwners), and drawn only near the camera
	TMap<FString, bool> Known;
	int32 Unseen = 0, WarmCount = 0;
	// the townsfolk's own models, all in one registry query (not a file check each)
	TSet<FName> OwnPackages;
	if (IAssetRegistry* Registry = IAssetRegistry::Get())
	{
		TArray<FAssetData> Assets;
		// an uncooked -game run (offscreen tests, standalone) hasn't scanned the content: that folder once, synchronously
		if (!GIsEditor && !FPlatformProperties::RequiresCookedData())
		{
			Registry->ScanPathsSynchronous({ TEXT("/Game/Characters/Humans/Town") }, false);
		}
		Registry->GetAssetsByPath(FName(TEXT("/Game/Characters/Humans/Town")), Assets, true);
		for (const FAssetData& A : Assets)
		{
			OwnPackages.Add(A.PackageName);
		}
	}
	for (const LP::FPerson& P : S.People)
	{
		if (!P.bTown)
		{
			continue;
		}
		// their own model (the residents generator's, town_looks.json -> "body") once imported, else the pool's look
		const FString Own = P.Body != P.Mesh ? FString(UTF8_TO_TCHAR(P.Body.c_str())) : FString();
		// in winter their winter look where it is imported (town_looks_winter.json), else as in October; only for those
		// with a generated body of their own (the sanatorium's guests wear a story person's model: no W_ either)
		if (Winter && !Own.IsEmpty() && CVarPeopleOwnBodies.GetValueOnGameThread() != 0)
		{
			const FString* Warm = Winter->Find(UTF8_TO_TCHAR(P.Key.c_str()));
			if (Warm && OwnPackages.Contains(FName(*FPackageName::ObjectPathToPackageName(PeopleModelPath(*Warm)))))
			{
				ShownModels[P.Id] = *Warm;
				WarmCount++;
				continue;
			}
		}
		if (!Own.IsEmpty() && CVarPeopleOwnBodies.GetValueOnGameThread() != 0 && OwnPackages.Contains(FName(*FPackageName::ObjectPathToPackageName(PeopleModelPath(Own)))))
		{
			ShownModels[P.Id] = Own;
			continue;
		}
		const FString Model = UTF8_TO_TCHAR(P.Mesh.c_str());
		bool* Has = Known.Find(Model);
		if (!Has)
		{
			Has = &Known.Add(Model, !Model.IsEmpty() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(PeopleModelPath(Model))));
		}
		if (*Has)
		{
			ShownModels[P.Id] = Model;
		}
		else
		{
			Unseen++;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: townsfolk use %d models of the pool (%d live unseen: model missing)%s"), Known.Num(), Unseen,
		Winter ? *FString::Printf(TEXT(", %d in their winter looks"), WarmCount) : TEXT(""));
}

FString UPeopleLifeSubsystem::ShownModel(int32 Id) const
{
	return ShownModels.IsValidIndex(Id) ? ShownModels[Id] : FString();
}

const FString& UPeopleLifeSubsystem::ShownModelRef(int32 Id) const
{
	static const FString NoModel;
	return ShownModels.IsValidIndex(Id) ? ShownModels[Id] : NoModel;
}

int32 UPeopleLifeSubsystem::ModelOwner(const FString& Model) const
{
	const int32* Who = ModelOwners.Find(Model);
	return Who ? *Who : -1;
}

FString UPeopleLifeSubsystem::FeatureLook(int32 Person, const FString& Model, const FVector& At, float WithinCm) const
{
	const int32 LookOwner = ModelOwner(Model);
	const int32 NumPeople = Sim ? (int32)Sim->People.size() : 0;
	const auto ShownNear = [this, &At, WithinCm](int32 Id)
	{
		const AActor* Theirs = GetShownBody(Id);
		return Theirs && FVector::Dist(Theirs->GetActorLocation(), At) < WithinCm;
	};
	if (LookOwner < 0 || LookOwner == Person || LookOwner >= NumPeople || !ShownNear(LookOwner))
	{
		return Model;
	}
	// the one it should look like: the person (their sex and age), or, for somebody of the feature's own, the look's owner
	const LP::FPerson& Like = Sim->People[(size_t)(Person >= 0 && Person < NumPeople ? Person : LookOwner)];
	TArray<FString> Looks;
	for (const TPair<FString, int32>& Pair : ModelOwners)
	{
		const LP::FPerson& Other = Sim->People[(size_t)Pair.Value];
		if (Pair.Value != LookOwner && Pair.Value != Person && Other.bFemale == Like.bFemale && Other.bChild == Like.bChild && !ShownNear(Pair.Value))
		{
			Looks.Add(Pair.Key);
		}
	}
	if (Looks.Num() == 0)
	{
		return Model;
	}
	Looks.Sort();       // (the map's order is no order: the same person gets the same look)
	const uint32 Hash = HashCombineFast(GetTypeHash(Model), (uint32)(Person + 1) * 2654435761u);
	return Looks[(int32)(Hash % (uint32)Looks.Num())];
}

void UPeopleLifeSubsystem::MarkBorrowedLook(AActor* Body, int32 Person, const FString& Model) const
{
	if (Body && (Person < 0 || ModelOwner(Model) != Person))
	{
		Body->Tags.AddUnique(TEXT("TownLook"));
	}
}

FString UPeopleLifeSubsystem::InstanceReport(int32& Duplicates) const
{
	Duplicates = 0;
	const UWorld* World = GetWorld();
	if (!Sim || !World)
	{
		return TEXT("not running");
	}
	// every visible human model in the world, whatever actor shows it
	TMap<FString, TArray<FString>> Seen;
	TArray<FString> Twins;
	for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
	{
		const USkeletalMeshComponent* C = *It;
		const AActor* A = C->GetOwner();
		if (C->GetWorld() != World || !C->IsRegistered() || !C->IsVisible() || !A || A->IsHidden() || A->ActorHasTag(TEXT("Townsfolk")))
		{
			continue;       // (the townsfolk share the pool's models on purpose: docs/town_life.md)
		}
		const FString Model = PeopleModelOf(C);
		if (Model.IsEmpty())
		{
			continue;
		}
		const int32 Who = ModelOwner(Model);
		const FString Key = Who >= 0 ? FString(UTF8_TO_TCHAR(Sim->People[Who].Key.c_str())) : TEXT("nobody:") + Model;
		const FVector L = C->GetComponentLocation();
		if (A->ActorHasTag(TEXT("TownLook")))
		{
			// somebody else in a borrowed look (a cabin's rider, a hall's passenger: MarkBorrowedLook): no sighting of the
			// look's owner, unless right by them (the life's own rule for the townsfolk: PickTownBodies, 60 m)
			const AActor* Theirs = Who >= 0 ? GetShownBody(Who) : nullptr;
			if (Theirs && FVector::Dist(Theirs->GetActorLocation(), L) < 6000.f)
			{
				Duplicates++;
				Twins.Add(FString::Printf(TEXT("TWIN %s lookalike %s (%.0f %.0f %.0f) %.0f m from %s"), *Key, *A->GetActorNameOrLabel(), L.X, L.Y, L.Z,
					FVector::Dist(Theirs->GetActorLocation(), L) / 100.f, *Theirs->GetActorNameOrLabel()));
			}
			continue;
		}
		Seen.FindOrAdd(Key).Add(FString::Printf(TEXT("%s (%.0f %.0f %.0f)"), *A->GetActorNameOrLabel(), L.X, L.Y, L.Z));
	}
	TArray<FString> Lines = Twins;
	int32 Twice = 0;
	for (const TPair<FString, TArray<FString>>& Pair : Seen)
	{
		Twice += Pair.Value.Num() > 1 ? 1 : 0;
		Lines.Add(FString::Printf(TEXT("%s%s x%d at %s"), Pair.Value.Num() > 1 ? TEXT("TWICE ") : TEXT(""), *Pair.Key, Pair.Value.Num(),
			*FString::Join(Pair.Value, TEXT(", "))));
	}
	Duplicates += Twice;
	const auto Flagged = [](const FString& Line) { return Line.StartsWith(TEXT("TWICE")) || Line.StartsWith(TEXT("TWIN ")); };
	Lines.Sort([&Flagged](const FString& A, const FString& B) { return Flagged(A) != Flagged(B) ? Flagged(A) : A < B; });
	return FString::Printf(TEXT("%d seen, %d twice, %d lookalikes by them; "), Seen.Num(), Twice, Twins.Num()) + FString::Join(Lines, TEXT("; "));
}

void UPeopleLifeSubsystem::ShowPlaced(AActor* Actor, bool bShow)
{
	if (!Actor || Actor->IsHidden() == !bShow)
	{
		return;
	}
	Actor->SetActorHiddenInGame(!bShow);
	if (USkeletalMeshComponent* M = Actor->FindComponentByClass<USkeletalMeshComponent>())
	{
		M->SetVisibility(bShow, true);
	}
}

ANpcBody* UPeopleLifeSubsystem::BodyFor(int32 Id, bool bNear)
{
	if (Bodies.Num() <= Id)
	{
		Bodies.SetNum(Id + 1);
	}
	if (!Bodies[Id])
	{
		const LP::FPerson& P = Sim->People[Id];
		// the one model that is theirs (ResolveModels): none, and they aren't drawn in somebody else's face
		const FString Model = ShownModel(Id);
		if (Model.IsEmpty() || (!P.bTown && ModelOwner(Model) != Id))
		{
			return nullptr;
		}
		// a townsperson: a free body of their look from the pool, if there is one (not for somebody who talks as a role of
		// their own, the sailing school's staff: their body is theirs alone, see ReleaseBody)
		if (P.bTown && P.TalkAs.empty())
		{
			if (TArray<TObjectPtr<ANpcBody>>* Free = TownPool.Find(Model))
			{
				while (Free->Num() > 0)
				{
					ANpcBody* Pooled = Free->Pop(EAllowShrinking::No);
					// no longer parked (the newest are taken most often: looked for from the end)
					for (int32 K = Parked.Num() - 1; K >= 0; K--)
					{
						if (Parked[K].Body.Get() == Pooled)
						{
							Parked.RemoveAt(K, 1, EAllowShrinking::No);
							break;
						}
					}
					if (IsValid(Pooled))
					{
						Pooled->Mesh->SetComponentTickEnabled(true);
						Pooled->ResetForNewPerson();
						Pooled->ForgetPose();
						// (the body was set up for its first wearer: this one's own computer loop, not theirs)
						Pooled->SetComputerClip(UTF8_TO_TCHAR(P.ComputerClip.c_str()));
						Bodies[Id] = Pooled;
						return Pooled;
					}
				}
			}
		}
		// a few new townsfolk bodies a frame, the near ones always (lyud.People.SpawnsPerFrame): the rest next frame
		if (P.bTown && !bNear && TownSpawnsLeft <= 0)
		{
			return nullptr;
		}
		// their model and the shared clips loaded in the background first: a body made on the spot stalls the frame. A
		// townsperson's own look is let go again if they go out of reach before their body is made (bLetGo; released below
		// once the body holds it)
		const bool bOwnLook = P.bTown && Model != UTF8_TO_TCHAR(P.Mesh.c_str());
		const bool bModel = ULyudPrefetch::Ready(this, PeopleModelPath(Model), bOwnLook);
		const bool bClips = ULyudPrefetch::FolderReady(this, TEXT("/Game/Characters/Humans/Anims"));
		if (!bModel || !bClips || !ULyudBodyAnimInstance::FeetClipRestSettled())
		{
			return nullptr;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANpcBody* Body = GetWorld()->SpawnActor<ANpcBody>(LyudSimUnits::ToUE(P.Pos), FRotator(0.f, P.Yaw, 0.f), SP);
		if (!Body)
		{
			return nullptr;
		}
		if (P.bTown)
		{
			TownSpawnsLeft--;
		}
		if (!Body->Setup(Model, UTF8_TO_TCHAR(P.ComputerClip.c_str())))
		{
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: no model for %s (%s)"), UTF8_TO_TCHAR(P.Key.c_str()), *Model);
		}
		// a townsperson's own look: the body holds its mesh now; once the body goes (ReleaseBody) it can be freed
		if (bOwnLook)
		{
			ULyudPrefetch::Release(this, PeopleModelPath(Model));
		}
		Body->TalkId = UTF8_TO_TCHAR(P.Body.c_str());
		if (!P.TalkAs.empty())
		{
			// the sailing school's staff talk as their role (npc_dialogue.txt [Sail_coach_head], [Sail_bosun], ...)
			Body->TalkId = UTF8_TO_TCHAR(P.TalkAs.c_str());
		}
		else if (P.Key.rfind("crowd", 0) == 0 || P.bTown)
		{
			Body->Tags.Add(TEXT("NoTalk"));
		}
		if (P.bTown)
		{
			// many of them about: cheaper animation far off, out of Lumen's scene (perf checklist: moving meshes)
			Body->Tags.Add(TEXT("Townsfolk"));
			// every frame within ~20 m, every second one to ~45 m, every third beyond (x lyud.Anim.RateScale: half those
			// at Low), the frames between interpolated (LyudMotion::ApplyAnimRate)
			LyudMotion::ApplyAnimRate(Body->Mesh, true);
			Body->Mesh->bAffectDynamicIndirectLighting = false;
			Body->Mesh->bAffectDistanceFieldLighting = false;
			TownBodies.Add(Body);
		}
		else
		{
			// the named: under lyud.Anim.Smooth by distance as the townsfolk (the story's people walking about the town
			// too: with those bands a body is posed every frame wherever its face can be made out, and the club's regulars
			// and anyone talked to stand well inside that). Without it, every frame at High and up and by distance at the
			// lower levels (lyud.Anim.RateScale): the engine's own bands go to every third frame from ~8 m
			LyudMotion::ApplyAnimRate(Body->Mesh, LyudMotion::Smooth());
		}
#if LYUD_HAS_DOORS
		// doors open in front of them and shut behind them
		if (ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this))
		{
			Doors->RegisterAgent(Body, 35.f);
		}
#endif
		Bodies[Id] = Body;
	}
	return Bodies[Id];
}

void UPeopleLifeSubsystem::Present(float DeltaTime)
{
	LP::FWorld& S = *Sim;
	UWorld* World = GetWorld();
	ULyudTransportSubsystem* Transport = ULyudTransportSubsystem::Get(this);
	FVector Cam = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	float CamFov = 90.f;
	if (const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		PC->GetPlayerViewPoint(Cam, CamRot);
		if (PC->PlayerCameraManager)
		{
			CamFov = PC->PlayerCameraManager->GetFOVAngle();
		}
	}
	const float Draw = CVarPeopleDraw.GetValueOnGameThread() * 100.f;
	// a level change (lyud.Anim.RateScale): the bodies there are take the new animation rates; new ones take them as made
	const float RateScale = LyudMotion::AnimRateScale();
	if (RateScale != AppliedAnimRate)
	{
		AppliedAnimRate = RateScale;
		for (ANpcBody* Body : Bodies)
		{
			if (Body && !Body->ActorHasTag(TEXT("Townsfolk")))
			{
				LyudMotion::ApplyAnimRate(Body->Mesh, LyudMotion::Smooth());
			}
		}
		for (ANpcBody* Body : TownBodies)
		{
			if (Body)
			{
				LyudMotion::ApplyAnimRate(Body->Mesh, true);
			}
		}
	}
	// lyud.People.OwnBodies switched: every townsperson's model picked again, their bodies back to the pool (respawned
	// in the new look by the next picks)
	if (const int32 Own = CVarPeopleOwnBodies.GetValueOnGameThread(); Own != AppliedOwnBodies)
	{
		const bool bFirst = AppliedOwnBodies < 0;
		AppliedOwnBodies = Own;
		if (!bFirst)
		{
			for (const LP::FPerson& P : Sim->People)
			{
				if (P.bTown)
				{
					ReleaseBody(P.Id);
				}
			}
			ResolveModels();
			UE_LOG(LogTemp, Warning, TEXT("PeopleLife: townsfolk own bodies %s"), Own ? TEXT("on") : TEXT("off"));
		}
	}
	// the season's clothes (lyud.People.WinterDress): looked at every 20 s; a change put on at most once a game day (at the
	// first look after midnight, or after a sleep or a jump), at once when the console forces it. Nobody changes clothes
	// in sight: the models are picked again (ShownModels) and each body still in its other look is handed back only once
	// it is hidden or out of the view for a while (WasRecentlyRendered), up to 8 a second, then taken again in the new one
	// (two each quarter second, not eight at once: a body within 30 m is made again at once, past lyud.People.SpawnsPerFrame,
	// and eight bodies made in one frame hitch it)
	WinterCheckTimer -= DeltaTime;
	if (WinterCheckTimer <= 0.f && WinterModels.Num() > 0)
	{
		WinterCheckTimer = bSeasonSweep ? 0.25f : 20.f;
		// (decided once a game day, at its first look: the frost of the edge weeks is the night's, and the afternoon's warmth
		// the same day doesn't undress the town again)
		const int32 Forced = CVarPeopleWinterDress.GetValueOnGameThread();
		const FDateTime Today = UGameCalendar::NowIn(GetWorld()).GetDate();
		if (Forced != AppliedWinterForce || Today != WinterDressDay)
		{
			WinterDressDay = Today;
			if (WinterDressWanted() != bWinterDress)
			{
				ResolveModels();
				bSeasonSweep = true;
				WinterCheckTimer = 0.25f;
				UE_LOG(LogTemp, Display, TEXT("PeopleLife: townsfolk in their %s looks"), bWinterDress ? TEXT("winter") : TEXT("October"));
			}
		}
		AppliedWinterForce = Forced;
		if (bSeasonSweep)
		{
			int32 Swapped = 0, Waiting = 0;
			for (const LP::FPerson& P : Sim->People)
			{
				ANpcBody* Worn = P.bTown && P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr;
				if (!Worn || !ShownModels.IsValidIndex(P.Id) || Worn->MeshName == ShownModels[P.Id] || !P.TalkAs.empty())
				{
					continue;
				}
				if (Swapped < 2 && (Worn->IsHidden() || !Worn->Mesh || !Worn->Mesh->WasRecentlyRendered(1.5f)))
				{
					ReleaseBody(P.Id);
					Swapped++;
				}
				else
				{
					Waiting++;
				}
			}
			bSeasonSweep = Waiting > 0 || Swapped >= 2;
		}
	}
	TownPickTimer -= DeltaTime;
	if (TownPickTimer <= 0.f)
	{
		TownPickTimer = 0.25f;
		PickTownBodies(Cam, CamRot.Vector(), CamFov, FMath::Min(Draw, CVarPeopleTownDraw.GetValueOnGameThread() * 100.f));
		ShadeBodies(Cam);
	}
	ParkedTrimTimer -= DeltaTime;
	if (ParkedTrimTimer <= 0.f)
	{
		// soon again while there is more to do (two at most a pass: no frame destroys a crowd's worth of bodies)
		ParkedTrimTimer = TrimParked() ? 0.25f : 2.f;
	}
	PlacedShown.Reset();
	TownSpawnsLeft = CVarPeopleSpawnsPerFrame.GetValueOnGameThread();
	// lyud.People.FadeBodies: townsfolk given or let go of a body near in sight dither in and out (the pick says who)
	const float FadeSeconds = FMath::Max(0.f, CVarPeopleFadeBodies.GetValueOnGameThread());
	const bool bDriveAll = CVarPeopleDriveAll.GetValueOnGameThread() != 0;
	// manners (docs/town_manners.md): whoever is drawn by Drive below keeps or picks theirs
	LP::FManners* Mn = Manners.Get();
	LP::FMannerNow MNow;
	ShownIds.Reset();
	if (Mn)
	{
		MannerClock += DeltaTime;
		MNow.Clock = MannerClock;
		MNow.Rain = S.Rain;
		MNow.TempC = S.TempC;
		const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(World);
		MNow.Cloud = Weather ? Weather->GetSky().Cloud : 0.3f;
		// the sun's height near enough for a hand over the eyes: an arc from sunrise to sunset
		MNow.SunAlt = S.bSunUp && S.Sunset > S.Sunrise ? 38.f * FMath::Sin(UE_PI * (S.Hour - S.Sunrise) / (S.Sunset - S.Sunrise)) : -10.f;
		SkyShowTimer -= DeltaTime;
		if (SkyShowTimer <= 0.f)
		{
			SkyShowTimer = 1.f;
			RefreshSkyShow(MNow.Cloud, S.bSunUp);
			RefreshMorsels(Cam);
			RefreshCircleFire(Cam);
			RefreshSeaSights(Cam);
		}
		MNow.SkyShow = SkyShow;
	}
	PresentFrame++;
	// last frame's drawn bodies, for keeping this frame's out of one another (SepPush)
	const bool bSeparate = CVarPeopleSeparate.GetValueOnGameThread() != 0;
	const float SepRadius = FMath::Clamp(CVarPeopleSeparateRadius.GetValueOnGameThread(), 5.f, 60.f);
	if (bSeparate)
	{
		SepBuild();
	}
	else if (SepNow.Num() > 0 || SepPrev.Num() > 0)
	{
		SepNow.Reset();
		SepPrev.Reset();
	}
	bool bOwnerHere = false;
	if (KiteFlyActs.Num() != (int32)S.Activities.size())
	{
		KiteFlyActs.SetNumZeroed((int32)S.Activities.size());
		for (int32 KiteAct = 0; KiteAct < KiteFlyActs.Num(); KiteAct++)
		{
			KiteFlyActs[KiteAct] = S.Activities[(size_t)KiteAct].Id.rfind("fly_kite", 0) == 0 ? 1 : 0;
		}
	}
	// the way the wind blows (where a kite flies), asked once a frame and only if somebody shown is flying one
	bool bDownwindAsked = false, bDownwind = false;
	float DownwindYaw = 0.f;
	// looked up once a frame, not for every person drawn
	ULyudBikeSubsystem* BikeSys = ULyudBikeSubsystem::Get(this);
	for (const LP::FPerson& P : S.People)
	{
		const LP::FSlot* Sl = P.Slot >= 0 ? &S.Slots[P.Slot] : nullptr;
		// (sitting down at the booth and getting up from it are the life's body's: the scene's owner takes over once he is
		// seated, and hands back when he rises, so neither is a pop between standing and the chair)
		const bool bAtSlot = P.State == LP::EState::Doing;
		// the owner at his booth: the scene's ABoothOwner (window, trade)
		// (the cheap tests first: the strings are compared for the few at a slot, not for each of the town's people every frame)
		if (IsValid(Owner) && Sl && bAtSlot && P.Id == OwnerPersonId && Sl->Kind == "booth")
		{
			bOwnerHere = true;
			// up from his chair (at the window for the hero, on his way to or from it): his hour waits till he has sat down
			// again, so the hand-back to the life's body (its StandUp at the chair) is seated to seated, never a jump from the
			// window. Once it is over (or something calls him off it) he goes back to the chair at once and stays there.
			// (the hold is given anew every frame, so it only has to outlast the most the life is stepped between two of them:
			// Tick's 900 s catch-up after a hitch or at the developer's time scale. 600 s ran out there, the sim walked him
			// off and SetAway hid him at the window with the shop screen still open, the life's body standing up at the chair)
			S.HoldStay(P.Id, Owner->IsUp() ? 1200.f : 0.f);
			Owner->SetHourOver(P.bStayHeld || S.Time >= P.Until);
			if (P.Id < Bodies.Num() && Bodies[P.Id])
			{
				Bodies[P.Id]->SetShown(false);
			}
			continue;
		}
		// at their own station: the scene's own actor of them sits there
		// (ClubSlotActors holds an actor only at a club seat: that test first, the tag's string compare for those few alone)
		if (Sl && P.State == LP::EState::Doing && ClubSlotActors.IsValidIndex(P.Slot) && ClubSlotActors[P.Slot]
			&& Sl->Kind == "club_seat" && Sl->Tag == P.ClubSeat)
		{
			if (AActor* Club = ClubSlotActors[P.Slot].Get())
			{
				PlacedShown.Add(Club);
				if (P.Id < Bodies.Num() && Bodies[P.Id])
				{
					Bodies[P.Id]->SetShown(false);
				}
				continue;
			}
		}
		// riding the train: seated in it while it is drawn
		if (P.State == LP::EState::Riding && P.bTrain)
		{
			PresentTrainRider(P.Id, Cam, Draw, DeltaTime);
			continue;
		}
		// a sanatorium guest on the train that brings or takes them (away in the life, in a seat while the train is drawn)
		// (the cheap tests first: a stay, away)
		if (P.StayCycle > 0 && P.State == LP::EState::Away && S.OnGuestTrain(P))
		{
			PresentTrainRider(P.Id, Cam, Draw, DeltaTime);
			continue;
		}
		// (a seat on a train is only held while somebody rides one: no hash lookup for everybody else every frame)
		if (TrainSeats.Num() > 0)
		{
			TrainSeats.Remove(P.Id);
		}
		// riding the cable car: on its platform waiting, or seated in a cabin (ULyudTransportSubsystem places them)
		if (P.State == LP::EState::Riding && P.bRideExternal && Transport)
		{
			FVector RideAt;
			float RideYaw = 0.f;
			bool bSeated = false;
			const bool bShowRider = Transport->RiderPose(P.Id, RideAt, RideYaw, bSeated) && FVector::Dist(RideAt, Cam) < Draw;
			if (P.bTown && !bShowRider)
			{
				// a townsperson out of sight in the cabin: the body back to the pool, not held hidden the whole ride
				ReleaseBody(P.Id);
				continue;
			}
			ANpcBody* Body = bShowRider ? BodyFor(P.Id) : (P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr);
			if (Body)
			{
				const bool bWasHidden = Body->IsHidden();
				Body->SetShown(bShowRider);
				if (bShowRider)
				{
					// no manner while carried (none is told here): not the last one's prop and gesture frozen at its moment
					Body->SetManner(0, 0, 0.f, -1.f, false, nullptr, nullptr);
					Body->Drive(RideAt, RideYaw, bSeated ? EPersonPose::Sit : EPersonPose::Stand, 0, 0.f, bSeated ? 44.f : 0.f, DeltaTime,
						bWasHidden || bSeated || LyudMotion::Smooth());      // (what carries them moves: no spring behind it)
					// (hidden to the nearest-few pick while carried: out of the cabin in sight, the body is kept till the next
					// pick, not handed back the frame they step out and made again a quarter second later)
					if (P.bTown && TownAllowed.IsValidIndex(P.Id))
					{
						TownAllowed[P.Id] = true;
					}
				}
			}
			continue;
		}
		// on a fair ride's seat (docs/weekend_fair.md): the ride carries them (it turns by the game's clock, as the life's
		// "cycle" counts it); whoever waits at its gate is drawn where they stand
		if (Sl && Sl->Seat >= 0 && bAtSlot && !P.bCycleWait && SeatCarriers.Num() > 0)
		{
			const FSeatCarrier** Known = SeatCarrierOfPlace.Find(Sl->Place);
			if (!Known)
			{
				const FSeatCarrier* Found = S.Places.size() > (size_t)Sl->Place ? SeatCarriers.Find(UTF8_TO_TCHAR(S.Places[(size_t)Sl->Place].Id.c_str())) : nullptr;
				Known = &SeatCarrierOfPlace.Add(Sl->Place, Found);
			}
			FTransform SeatNow;
			if (*Known && (**Known)(Sl->Seat, SeatNow))
			{
				const FVector SeatAt = SeatNow.GetLocation();
				const bool bShowRider = !(P.bTown && !TownAllowed[P.Id]) && FVector::Dist(SeatAt, Cam) < Draw;
				if (P.bTown && !bShowRider)
				{
					ReleaseBody(P.Id);
					continue;
				}
				ANpcBody* Body = bShowRider ? BodyFor(P.Id) : (P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr);
				if (Body)
				{
					Body->SetShown(bShowRider);
					if (bShowRider)
					{
						const float SeatCm = Sl->Height * 100.f;
						Body->SetManner(0, 0, 0.f, -1.f, false, nullptr, nullptr);
						// (what carries them moves: no spring behind it); a swing chair or a boat leans, and they with it, about
						// the seat's top
						const float SeatYaw = SeatNow.Rotator().Yaw;
						Body->TiltNextDrive(SeatNow.GetRotation() * FRotator(0.f, SeatYaw, 0.f).Quaternion().Inverse(), SeatAt);
						Body->Drive(SeatAt - FVector(0.0, 0.0, SeatCm), SeatYaw, EPersonPose::Sit, 0, 0.f, SeatCm, DeltaTime, true);
					}
				}
				continue;
			}
		}
		const FVector Loc = LyudSimUnits::ToUE(P.Pos);
		const float Dist = FVector::Dist(Loc, Cam);
		// inside a town building (a shell: no rooms to walk), drawn by somebody else's actor (a waiter at the restaurant),
		// or a townsperson not among the nearest few: not drawn
		const bool bOut = S.InsideShell(P) || P.bExternal || (P.bTown && !TownAllowed[P.Id]);
		const bool bShow = !bOut && P.Pose != LP::EPose::Hidden && Dist < (P.bIndoors ? 4000.f : Draw);
		if (P.bTown && !bShow)
		{
			ReleaseBody(P.Id);
			continue;
		}
		// (a body made this frame has never been driven: no clip, no place of its own yet)
		const bool bNewBody = bShow && !(P.Id < Bodies.Num() && Bodies[P.Id]);
		ANpcBody* Body = bShow ? BodyFor(P.Id, Dist < 3000.f) : (P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr);
		if (!Body)
		{
			continue;
		}
		const bool bWasHidden = Body->IsHidden();
		// within 50 m and drawn lately (it or its shadow): driven every frame below, its ground traced at every step
		const bool bNearSeen = bShow && Dist < 5000.f && Body->Mesh->WasRecentlyRendered(0.1f);
		Body->SetShown(bShow);
		if (!bShow)
		{
			continue;
		}
		if (P.bTown)
		{
			if (FadeSeconds > 0.f)
			{
				// shown just now: in faded if the pick gave them a body near in sight, whole otherwise (a pooled body may
				// still hold the last wearer's fade); let go of in sight: out, and the pick hands the body back once gone
				if (bWasHidden || bNewBody)
				{
					Body->BeginFade(TownFadeIn.IsValidIndex(P.Id) && TownFadeIn[P.Id] ? 0.f : 1.f);
				}
				const bool bGoing = TownLeaving.IsValidIndex(P.Id) && TownLeaving[P.Id];
				if (bGoing || Body->IsFading())
				{
					Body->StepFade((bGoing ? -DeltaTime : DeltaTime) / FadeSeconds);
				}
			}
			else if (Body->IsFading())
			{
				Body->EndFade();
			}
		}
		int32 Transit = 0;
		if (P.State == LP::EState::Settling)
		{
			Transit = P.Pose == LP::EPose::Sleep ? 3 : 1;
		}
		else if (P.State == LP::EState::Leaving)
		{
			Transit = P.Pose == LP::EPose::Sleep ? 4 : 2;
		}
		// Sit, Read, Eat, Computer and Work are seated clips: at a standing place of a seated activity (a slot with no seat
		// height: mend_nets' net racks) they would sit in the air, so there they are shown on their feet, with no sitting
		// down or getting up (as the station hall's people: HallShownPose)
		LP::EPose ShownPose = P.Pose;
		if (Sl && Sl->Height <= 0.f && P.State != LP::EState::Going && (LP::IsSeated(P.Pose) || P.Pose == LP::EPose::Work))
		{
			ShownPose = P.Pose == LP::EPose::Read ? LP::EPose::Look : LP::EPose::Stand;
			Transit = 0;
		}
		// out of one another (lyud.People.Separate): on their feet out of doors, not on a ride's seat or with a bike in hand,
		// not sitting down or getting up. The offset springs out of whoever it overlaps (last frame's bodies) and eases back
		// to the life's point when nobody presses; a body that appears is put out of the others at once.
		FVector2f SepOff = FVector2f::ZeroVector;
		if (bSeparate)
		{
			if (SepOffset.Num() <= P.Id)
			{
				SepOffset.SetNumZeroed(P.Id + 1);
			}
			FVector2f& Off = SepOffset[P.Id];
			const bool bSepFeet = Transit == 0 && !P.bIndoors && P.OffGrid < 0 && !(Sl && Sl->Seat >= 0 && bAtSlot)
				&& !(BikeSys && P.Bike >= 0 && (P.BikeMode > 0 || P.BikeAct != LP::EBikeAct::None))
				&& (ShownPose == LP::EPose::Stand || ShownPose == LP::EPose::Look || ShownPose == LP::EPose::Talk || ShownPose == LP::EPose::Walk);
			if (!bSepFeet)
			{
				Off = FVector2f::ZeroVector;
			}
			else
			{
				// (on the way somewhere, or wandering about where they are: the fair's lane, a browse)
				const bool bMoving = ShownPose == LP::EPose::Walk && P.Speed > 0.2f;
				const float Radius = SepRadius * (P.bChild ? 0.72f : 1.f);
				const FVector Fwd3 = FRotator(0.f, P.Yaw, 0.f).Vector();
				const FVector2f Fwd((float)Fwd3.X, (float)Fwd3.Y);
				const FVector2f Base((float)Loc.X, (float)Loc.Y);
				const bool bFresh = bWasHidden || bNewBody;
				if (bFresh)
				{
					Off = FVector2f::ZeroVector;
				}
				Off += SepPush(P.Id, Base + Off, Radius, Fwd, bMoving) * (bFresh ? 1.f : FMath::Min(1.f, 10.f * DeltaTime));
				// back to their own point when nobody presses: a walker soon (the way is clear again), somebody standing slowly
				Off *= 1.f - FMath::Min(1.f, (bMoving ? 1.2f : 0.3f) * DeltaTime);
				const float MaxOff = bMoving ? 90.f : 70.f;
				const float Off2 = Off.SizeSquared();
				if (Off2 > MaxOff * MaxOff)
				{
					Off *= MaxOff / FMath::Sqrt(Off2);
				}
				SepOff = Off;
				FSepBody& Now = SepNow.AddDefaulted_GetRef();
				Now.At = Base + Off;
				Now.Fwd = Fwd;
				Now.Radius = Radius;
				Now.Id = P.Id;
				Now.bMoving = bMoving;
			}
		}
		const FVector Spot = Loc + FVector(SepOff.X, SepOff.Y, 0.f);
		FVector At = Spot;
		if (P.Pose == LP::EPose::Walrus)
		{
			// in the ice hole: the water's surface now (the sea's level with the tide; the slot stands on the sea's datum),
			// the body stands in it to the shoulders (Drive)
			if (!SeaActor.IsValid() && --SeaSeek < 0)
			{
				SeaSeek = 120;
				TActorIterator<ALyudSea> It(World);
				SeaActor = It ? *It : nullptr;
			}
			if (SeaActor.IsValid())
			{
				At.Z = SeaActor->SeaLevel();
			}
		}
		// (on the rink's ice, in the hole's water: the life's own height, not whatever a trace finds under the ice)
		else if (!P.bIndoors && P.OffGrid < 0 && Dist < 6000.f)
		{
			// exact ground under them near the camera (steps, kerbs); someone standing still on the same spot keeps the last
			// trace's ground for a little while
			if (GroundCache.Num() <= P.Id)
			{
				GroundCache.SetNum(P.Id + 1);
			}
			FGroundCache& G = GroundCache[P.Id];
			G.Age += DeltaTime;
			// on a seat or a bed the trace from above finds the seat itself (they were then lifted the seat's height
			// again: sitting in the air over a bench): the ground is looked for a step in front of it and a step behind,
			// the lower of the two
			// (only a seat or a bed: whoever clears the snow along a path is on their feet, and stood on the lower of the ground
			// 75 cm before and behind them, kept for 3 s: sunk into a slope and the steps)
			const bool bOnSeat = Sl && P.State != LP::EState::Going
				&& (LP::IsSeated(ShownPose) || ShownPose == LP::EPose::Sleep || ShownPose == LP::EPose::Work);
			// Within 25 m every step a walker takes is traced again, as before. Further off the ground found is kept until they
			// have gone 15 cm from where it was traced (a walker's few frames): a kerb's edge there is met a moment late, and
			// the body's own height spring (Drive) smooths it in the same way, where a few centimetres are under a pixel. A
			// street of walkers traced every frame each was most of this loop's cost.
			// (out of sight nearer, as further off: it is driven every third frame then, and nobody sees the kerb)
			const float Moved = Dist < 2500.f && (bNearSeen || bWasHidden || bNewBody) ? 0.5f : 15.f;
			if (!G.At.Equals(Spot, Moved) || G.Age > (bOnSeat ? 3.f : 0.25f))
			{
				FHitResult Hit;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(PeopleGround), false);
				Q.AddIgnoredActor(Body);
				if (bOnSeat)
				{
					const FVector Ahead = FRotator(0.f, P.Yaw, 0.f).Vector() * 75.f;
					G.bHit = false;
					for (const FVector& From : { Spot + Ahead, Spot - Ahead })
					{
						if (World->LineTraceSingleByChannel(Hit, From + FVector(0, 0, 120), From - FVector(0, 0, 250), ECC_Visibility, Q)
							&& (!G.bHit || Hit.ImpactPoint.Z < G.Z))
						{
							G.bHit = true;
							G.Z = (float)Hit.ImpactPoint.Z;
						}
					}
				}
				else
				{
					G.bHit = World->LineTraceSingleByChannel(Hit, Spot + FVector(0, 0, 120), Spot - FVector(0, 0, 250), ECC_Visibility, Q);
					G.Z = G.bHit ? (float)Hit.ImpactPoint.Z : 0.f;
				}
				G.At = Spot;
				G.Age = 0.f;
			}
			if (G.bHit)
			{
				At.Z = G.Z;
			}
		}
		const float SeatH = Sl && P.State != LP::EState::Going ? Sl->Height * 100.f : 0.f;
		// whose idle fidgets (docs/town_manners.md "Idle fidgets"): the persona's traits and hand, by their own number; told
		// on every path a body is drawn by (with a bike in hand too, and with no manners loaded: an average person, still by
		// their own number, so a pooled body never fidgets in its last wearer's or its own instance's rhythm)
		{
			const LP::FPersona* FidgetOf = Mn ? Mn->PersonaOf(P.Id) : nullptr;
			Body->SetFidgetPersona(FidgetOf ? FidgetOf->Nerve : 0.5f, FidgetOf ? FidgetOf->Curiosity : 0.5f, FidgetOf ? FidgetOf->Tidy : 0.5f,
				FidgetOf && FidgetOf->bLeftHanded, (uint32)P.Id * 2654435761u + 1u);
		}
		// with their bicycle in hand (Bikes/LyudBikeSubsystem): the bike's side places the body on it or beside it
		if (BikeSys && P.Bike >= 0 && (P.BikeMode > 0 || P.BikeAct != LP::EBikeAct::None))
		{
			Body->SetPutDown(nullptr, FVector::ZeroVector, FRotator::ZeroRotator);
			BikeSys->PresentPerson(P.Id, Body, DeltaTime);
		}
		else
		{
			float Yaw = P.Yaw;
			// flying a kite: they face downwind, where the kite is (ULyudKiteFlying holds the line out toward it with the arms
			// turned at most 60 degrees from the body), not the way the activity's spot happens to face
			if (P.State == LP::EState::Doing && Transit == 0 && (P.Pose == LP::EPose::Stand || P.Pose == LP::EPose::Look)
				&& KiteFlyActs.IsValidIndex(P.Activity) && KiteFlyActs[P.Activity] != 0)
			{
				if (!bDownwindAsked)
				{
					bDownwindAsked = true;
					// (the area's mean wind, its slow swing in: steady, where the local wind's gusts would jiggle the facing)
					const ULyudWindSubsystem* KiteWind = ULyudWindSubsystem::Get(World);
					const FVector Down = KiteWind ? KiteWind->GetMeanWind().GetSafeNormal2D() : FVector::ZeroVector;
					bDownwind = !Down.IsNearlyZero();
					DownwindYaw = bDownwind ? (float)Down.Rotation().Yaw : 0.f;
				}
				if (bDownwind)
				{
					Yaw = DownwindYaw;
				}
			}
			if (Mn)
			{
				ShownIds.Add(P.Id);
				Mn->Update(S, P.Id, MNow);
				const LP::FMannerState& St = Mn->States[P.Id];
				const LP::FMannerDef* Def = Mn->DefOf(St);
				const int32 Prop = Def ? (int32)Def->Prop : 0;
				const bool bNoEnd = (Def && Def->bForce) || Mn->Forced != LP::EManner::Num;
				Body->SetManner((uint8)St.Cur, (uint8)Prop, MNow.Clock - St.Start, bNoEnd ? -1.f : St.Until - MNow.Clock, Mn->Personas[P.Id].bLeftHanded,
					PropMeshes.IsValidIndex(Prop) ? PropMeshes[Prop].Get() : nullptr, St.Cur == LP::EManner::Paint ? EaselMesh.Get() : (St.Cur == LP::EManner::Mop ? BucketMesh.Get() : nullptr));
				Body->SetPoseProps(PropMeshes.IsValidIndex((int32)LP::EProp::Book) ? PropMeshes[(int32)LP::EProp::Book].Get() : nullptr, SpoonMesh.Get());
				// a sky show's row (look_sky, point_sky, photo at the fireworks, the aurora, a rainbow): the head, the pointing hand
				// and the camera go to where it is (BodyGestures' FBody::bSkyDir); on their feet, with it more than 45 degrees
				// round, they turn to face it (the head alone reaches 60). A sunset photo is no sky-show row: straight ahead.
				const FVector ShowDir = !(Def && Def->bSkyShow) ? FVector::ZeroVector
					: (!SkyShowAt.IsZero() ? (SkyShowAt - At).GetSafeNormal2D() : SkyShowDir);
				const bool bSkyRow = !ShowDir.IsNearlyZero();
				float ShowYaw = 0.f;
				if (bSkyRow)
				{
					ShowYaw = (float)ShowDir.Rotation().Yaw;
					if ((P.Pose == LP::EPose::Stand || P.Pose == LP::EPose::Look) && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, ShowYaw)) > 45.f)
					{
						Yaw = ShowYaw;
					}
				}
				Body->SetMannerSky(bSkyRow, ShowYaw);
				// keep_time: one beat for the band (BodyGestures' KeepTime nods on T * 10.47 + its seed's phase, T since the row
				// began): the phase that puts this musician's T on the manners' clock's beat, offset by the place's own, so the
				// musicians who began at other times nod and pat together (each one's rests stay their own)
				if (St.Cur == LP::EManner::KeepTime)
				{
					// (mod 4 pi, not 2 pi: the back's sway is on every other beat, Sin(Beat / 2), and must be in step too)
					const double BandPh = (double)(((uint32)(P.Place + 1) * 2654435761u) % 1257u) * 0.01;
					Body->SetMannerBeat((float)FMath::Fmod((double)St.Start * 10.47 + BandPh, 4.0 * UE_DOUBLE_PI));
				}
				// what they noticed: the head goes there; a child (or anybody run at) turns round to look
				if (St.LookAt >= -1 && MNow.Clock < St.LookUntil)
				{
					FVector Target = FVector::ZeroVector;
					bool bTarget = false;
					if (St.LookAt >= 0 && St.LookAt < (int32)S.People.size())
					{
						// at their head: the drawn body's own (a child, somebody seated or lying), else as tall as they'd be
						static const FName HeadBone(TEXT("head"));
						const LP::FPerson& LookP = S.People[(size_t)St.LookAt];
						const ANpcBody* LookBody = St.LookAt < Bodies.Num() ? Bodies[St.LookAt].Get() : nullptr;
						// (the bone found once, its world transform taken by index: GetSocketLocation searched the mesh's and the
						// skeleton's sockets and the name table again for each looker every frame)
						const int32 LookHeadIndex = LookBody && !LookBody->IsHidden() && LookBody->Mesh ? LookBody->Mesh->GetBoneIndex(HeadBone) : INDEX_NONE;
						if (LookHeadIndex != INDEX_NONE)
						{
							Target = LookBody->Mesh->GetBoneTransform(LookHeadIndex).GetLocation();
						}
						else
						{
							const float LookHead = (LP::IsSeated(LookP.Pose) || LookP.Pose == LP::EPose::Work ? 115.f
								: (LookP.Pose == LP::EPose::Sleep ? 60.f : 150.f)) * (LookP.bChild ? 0.72f : 1.f);
							Target = LyudSimUnits::ToUE(LookP.Pos) + FVector(0.f, 0.f, LookHead);
						}
						bTarget = true;
					}
					else if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
					{
						Target = Pawn->GetPawnViewLocation();
						bTarget = true;
					}
					if (bTarget)
					{
						// (a goodbye or an answer to someone behind may reach over the shoulder; LookAt >= 0 is a person)
						Body->LookAtPoint(Target, St.LookUntil - MNow.Clock, St.LookAt >= 0);
						if (St.bTurn)
						{
							Yaw = (float)(Target - At).Rotation().Yaw;
						}
					}
				}
				else if (St.LookAt == -2 && St.Cur == LP::EManner::None && !P.bIndoors && P.State == LP::EState::Doing
					&& (P.Pose == LP::EPose::Sit || P.Pose == LP::EPose::Stand || P.Pose == LP::EPose::Look) && P.Partner < 0)
				{
					// nothing of the town's to look at: a gull over the water, a dinghy out, the ship on the roads (SeaSights)
					if (SightUntil.Num() <= P.Id)
					{
						SightUntil.SetNumZeroed((int32)S.People.size());
						SightCool.SetNumZeroed((int32)S.People.size());
						SightAt.SetNumZeroed((int32)S.People.size());
					}
					if (MNow.Clock >= SightUntil[P.Id] && MNow.Clock >= SightCool[P.Id] && SeaSights.Num() > 0)
					{
						const FVector SeaFwd = FRotator(0.f, Yaw, 0.f).Vector();
						float SeaBestD = 9000.f * 9000.f;
						int32 SeaBest = INDEX_NONE;
						for (int32 SeaK = 0; SeaK < SeaSights.Num(); SeaK++)
						{
							const FVector SeaTo = SeaSights[SeaK] - At;
							const float SeaD2 = (float)SeaTo.SizeSquared2D();
							// (in front, as far round as the head turns; not right on top of them)
							if (SeaD2 < SeaBestD && SeaD2 > 300.f * 300.f && FVector::DotProduct(SeaTo.GetSafeNormal2D(), SeaFwd) > 0.5f)
							{
								SeaBestD = SeaD2;
								SeaBest = SeaK;
							}
						}
						const float SeaCur = P.Id < (int32)Mn->Personas.size() ? Mn->Personas[(size_t)P.Id].Curiosity : 0.5f;
						if (SeaBest != INDEX_NONE && FMath::FRand() < 0.4f + 0.5f * SeaCur)
						{
							SightAt[P.Id] = SeaSights[SeaBest];
							SightUntil[P.Id] = MNow.Clock + 3.f + 5.f * SeaCur + 3.f * FMath::FRand();
							SightCool[P.Id] = SightUntil[P.Id] + 3.f + 8.f * FMath::FRand();
						}
						else
						{
							SightCool[P.Id] = MNow.Clock + 4.f + 6.f * FMath::FRand();
						}
					}
					if (MNow.Clock < SightUntil[P.Id])
					{
						Body->LookAtPoint(SightAt[P.Id], SightUntil[P.Id] - MNow.Clock, false);
					}
				}
				// (no LookAtNothing when there is none: a look candidate lasts one anim update (LyudBodyAnim consumes
				// bCandidateGiven), and this runs after every body's update (a tickable subsystem ticks after the tick
				// groups), so the life's own look is gone by itself the frame it stops being given. Clearing here wiped
				// the look another feature gave this frame after the body's update (TownTalk, the friends, the kite
				// flyers, the snowball children, a counter's server watching the hero) before it was ever seen.)
			}
			Yaw = PresentChess(P, Body, At, SeatH, Yaw);
			// Past 50 m a body is driven every third frame (a third of the people each frame, by their id), with the time it is
			// owed: placing the actor moves its mesh and every part hung on it, and the clips, the gesture and the prop in the
			// hand are told again. There the engine already works out the pose every third frame (the townsfolk's update rate,
			// BodyFor), so the walk keeps its speed and its springs their time, and a step of a few centimetres is under a
			// pixel. Nearer, and the frame a body appears, it is driven every frame as before. Nearer but out of sight (behind
			// the camera, behind a wall: neither it nor its shadow drawn lately) it goes the same way as one past 50 m: its
			// pose isn't worked out there either (OnlyTickPoseWhenRendered), and a turn of the camera finds it at most two
			// frames behind, caught up in the frame it is drawn again.
			if (DriveOwed.Num() <= P.Id)
			{
				DriveOwed.SetNumZeroed(P.Id + 1);
			}
			float& Owed = DriveOwed[P.Id];
			Owed = bWasHidden || bNewBody ? DeltaTime : Owed + DeltaTime;
			if (bWasHidden || bNewBody || bNearSeen || bDriveAll || (PresentFrame + (uint32)P.Id) % 3u == 0u || Owed > 0.25f)
			{
				// two talking (each the other's Partner, standing or seated): they take turns to speak, the same turns seen
				// from both sides - the pair's own slow, uneven rhythm (two waves of its own period and phase, ~4-8 s a turn)
				// on the world's clock, so nothing is kept and a body handed on or driven every third frame agrees
				if (P.Partner >= 0 && P.Partner < (int32)S.People.size() && P.State == LP::EState::Doing
					&& (P.Pose == LP::EPose::Talk || P.Pose == LP::EPose::Sit) && S.People[(size_t)P.Partner].Partner == P.Id)
				{
					const int32 TalkLo = FMath::Min((int32)P.Id, (int32)P.Partner), TalkHi = FMath::Max((int32)P.Id, (int32)P.Partner);
					const uint32 PairKey = (uint32)TalkLo * 2654435761u ^ ((uint32)TalkHi + 0x9E3779B9u) * 40503u;
					const double TalkW = 2.0 * UE_DOUBLE_PI / (9.0 + 6.0 * (double)(PairKey & 1023u) / 1023.0);
					const double TalkPh = 2.0 * UE_DOUBLE_PI * (double)((PairKey >> 10) & 1023u) / 1023.0;
					const double TalkT = World->GetTimeSeconds();
					const bool bLoSpeaks = FMath::Sin(TalkT * TalkW + TalkPh) + 0.55 * FMath::Sin(TalkT * TalkW * 2.37 + TalkPh * 3.0) > 0.0;
					int32 TalkTurnNow = bLoSpeaks == ((int32)P.Id == TalkLo) ? 1 : 0;
					// a line said over the head (ULyudTownTalkSubsystem's bubble moves the mouth): the one saying it has the turn
					const ANpcBody* MateBody = P.Partner < Bodies.Num() ? Bodies[P.Partner].Get() : nullptr;
					if (Body->IsChattering())
					{
						TalkTurnNow = 1;
					}
					else if (MateBody && !MateBody->IsHidden() && MateBody->IsChattering())
					{
						TalkTurnNow = 0;
					}
					Body->SetTalkTurn(TalkTurnNow);
				}
				// a double bed's sleeper: the mattress's middle, so the blanket stops at it (two sleepers' blankets were one mound)
				Body->SetBedShare(Sl && Sl->Kind == "bed" && Sl->Spots.size() > 1, Sl ? LyudSimUnits::ToUE(Sl->Pos) : FVector::ZeroVector);
				Body->Drive(At, Yaw, (EPersonPose)(uint8)ShownPose, Transit, P.Speed * 100.f, SeatH, Owed, bWasHidden);
				Owed = 0.f;
			}
		}
	}
	UpdateManners(DeltaTime);
	// lyud.Anim.Probe N: every frame, the N drawn bodies nearest the camera into the log (where the body is, its facing,
	// its feet and hips as last posed): tools/anim_probe.py makes jerk and foot-slide figures of it
	static const IConsoleVariable* Probe = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lyud.Anim.Probe"), 0,
		TEXT("N > 0: each frame logs the N nearest drawn people's place, facing, feet and hips (ANIMPROBE lines; tools/anim_probe.py)."));
	if (const int32 ProbeN = Probe->GetInt())
	{
		TArray<TPair<float, int32>, TInlineAllocator<64>> NearBodies;
		for (int32 Id = 0; Id < Bodies.Num(); Id++)
		{
			if (Bodies[Id] && !Bodies[Id]->IsHidden())
			{
				NearBodies.Emplace((float)FVector::DistSquared(Bodies[Id]->GetActorLocation(), Cam), Id);
			}
		}
		NearBodies.Sort([](const TPair<float, int32>& One, const TPair<float, int32>& Other) { return One.Key < Other.Key; });
		for (int32 K = 0; K < NearBodies.Num() && K < ProbeN; K++)
		{
			const ANpcBody* B = Bodies[NearBodies[K].Value];
			const FVector At = B->GetActorLocation(), Fl = B->Mesh->GetBoneLocation(TEXT("foot_l")), Fr = B->Mesh->GetBoneLocation(TEXT("foot_r")),
				Pv = B->Mesh->GetBoneLocation(TEXT("pelvis")), Hd = B->Mesh->GetBoneLocation(TEXT("hand_r"));
			UE_LOG(LogTemp, Display, TEXT("ANIMPROBE %.4f %d %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %d %.0f"),
				World->GetTimeSeconds(), NearBodies[K].Value, At.X, At.Y, At.Z, B->GetActorRotation().Yaw, Fl.X, Fl.Y, Fl.Z, Fr.X, Fr.Y, Fr.Z,
				Pv.X, Pv.Y, Pv.Z, Hd.X, Hd.Y, Hd.Z, (int32)S.People[NearBodies[K].Value].Pose, FMath::Sqrt(NearBodies[K].Key));
		}
	}
	for (const TPair<FString, TObjectPtr<AActor>>& Pair : ClubActors)
	{
		ShowPlaced(Pair.Value, PlacedShown.Contains(Pair.Value.Get()));
	}
	if (Owner)
	{
		Owner->SetAway(!bOwnerHere);
	}
	// people walking about can be talked to as in the club
	DialogueTimer -= DeltaTime;
	if (DialogueTimer <= 0.f)
	{
		DialogueTimer = 2.f;
		ANpcTalkDirector* Director = nullptr;
		for (TActorIterator<ANpcTalkDirector> It(World); It; ++It)
		{
			Director = *It;
		}
		for (int32 Id = 0; Director && Id < Bodies.Num(); Id++)
		{
			if (Bodies[Id] && !Talkable.Contains(Id) && !Bodies[Id]->ActorHasTag(TEXT("NoTalk")))
			{
				// by their own id: a resident shown by another's model has no lines of that one's (nor any till npc_dialogue.txt has theirs)
				Director->AddPerson(FName(*Bodies[Id]->TalkId), Bodies[Id], Bodies[Id]->Mesh);
				Talkable.Add(Id);
			}
		}
	}
}

// --- separation of the drawn bodies (lyud.People.Separate) ----------------------------------------------------------------

namespace PeopleSep
{
	static constexpr int32 Buckets = 1024;      // (a power of two)
	static constexpr float Cell = 100.f;        // cm: a body's diameter and a half; the nine cells round one hold whoever touches it
	static FORCEINLINE int32 Bucket(int32 Cx, int32 Cy)
	{
		return (int32)(((uint32)Cx * 73856093u ^ (uint32)Cy * 19349663u) & (uint32)(Buckets - 1));
	}
	static FORCEINLINE int32 CellOf(float V)
	{
		return FMath::FloorToInt32(V / Cell);
	}
}

void UPeopleLifeSubsystem::SepBuild()
{
	// last frame's drawn bodies into the hash (SepHead: the first of each bucket, SepNext: the next in it); no memory is
	// taken after the first frames (SetNum keeps what the arrays have)
	Swap(SepPrev, SepNow);
	SepNow.Reset();
	SepHead.SetNumUninitialized(PeopleSep::Buckets);
	FMemory::Memset(SepHead.GetData(), 0xFF, PeopleSep::Buckets * sizeof(int32));
	SepNext.SetNumUninitialized(SepPrev.Num());
	for (int32 I = 0; I < SepPrev.Num(); I++)
	{
		const int32 B = PeopleSep::Bucket(PeopleSep::CellOf(SepPrev[I].At.X), PeopleSep::CellOf(SepPrev[I].At.Y));
		SepNext[I] = SepHead[B];
		SepHead[B] = I;
	}
}

FVector2f UPeopleLifeSubsystem::SepPush(int32 Id, const FVector2f& At, float Radius, const FVector2f& Fwd, bool bMoving) const
{
	// out of everybody it overlaps (last frame's places of the others): each of two standing takes half the way out, a walker
	// most of it from somebody standing (who gives a little); two exactly on one point part along a way of their pair's own
	FVector2f Push = FVector2f::ZeroVector;
	if (SepPrev.Num() == 0 || SepHead.Num() != PeopleSep::Buckets)
	{
		return Push;
	}
	// a walker looks ahead too: whoever is in its way a step or so on (where it will be in ~0.6 s) is passed on the right,
	// stepped round, not walked into and pushed back from
	const FVector2f Ahead = At + Fwd * 70.f;
	const int32 Cx0 = PeopleSep::CellOf(FMath::Min(At.X, bMoving ? Ahead.X : At.X)) - 1, Cx1 = PeopleSep::CellOf(FMath::Max(At.X, bMoving ? Ahead.X : At.X)) + 1;
	const int32 Cy0 = PeopleSep::CellOf(FMath::Min(At.Y, bMoving ? Ahead.Y : At.Y)) - 1, Cy1 = PeopleSep::CellOf(FMath::Max(At.Y, bMoving ? Ahead.Y : At.Y)) + 1;
	for (int32 Cx = Cx0; Cx <= Cx1; Cx++)
	{
		for (int32 Cy = Cy0; Cy <= Cy1; Cy++)
		{
			for (int32 I = SepHead[PeopleSep::Bucket(Cx, Cy)]; I >= 0; I = SepNext[I])
			{
				const FSepBody& O = SepPrev[I];
				// (a bucket holds other cells' bodies too: each is met once, from its own cell)
				if (O.Id == Id || PeopleSep::CellOf(O.At.X) != Cx || PeopleSep::CellOf(O.At.Y) != Cy)
				{
					continue;
				}
				const float R = Radius + O.Radius;
				const FVector2f D = At - O.At;
				const float Dist2 = D.SizeSquared();
				if (Dist2 < R * R)
				{
					const float Dist = FMath::Sqrt(Dist2);
					FVector2f Dir;
					if (Dist > 1.f)
					{
						Dir = D / Dist;
					}
					else
					{
						// on one point: a way of the pair's own, opposite for the two
						const uint32 Lo = (uint32)FMath::Min(Id, O.Id), Hi = (uint32)FMath::Max(Id, O.Id);
						const float A = (float)((Lo * 2654435761u ^ Hi * 40503u) % 6283u) * 0.001f;
						Dir = FVector2f(FMath::Cos(A), FMath::Sin(A)) * (Id == (int32)Lo ? 1.f : -1.f);
					}
					const float Share = bMoving == O.bMoving ? 0.5f : (bMoving ? 0.85f : 0.15f);
					Push += Dir * ((R - Dist) * Share);
				}
				if (bMoving)
				{
					const FVector2f E = O.At - Ahead;
					const float Ahead2 = E.SizeSquared();
					// (only whoever is in front, not somebody already passed or walking the same way ahead of them faster)
					if (Ahead2 < R * R && FVector2f::DotProduct(O.At - At, Fwd) > 0.f && !(O.bMoving && FVector2f::DotProduct(O.Fwd, Fwd) > 0.7f))
					{
						const FVector2f Side(-Fwd.Y, Fwd.X);       // to the right of the way they go (UE: X forward, Y right)
						const float Cross = FVector2f::DotProduct(O.At - At, Side);
						// the other on their right: round them on the left; ahead or on their left: on the right
						const float Way = Cross > 8.f ? -1.f : 1.f;
						Push += Side * (Way * (R - FMath::Sqrt(Ahead2)) * 0.6f);
					}
				}
			}
		}
	}
	return Push;
}

void UPeopleLifeSubsystem::DispatchEvents()
{
	LP::FWorld& S = *Sim;
	// taken out of the life (not copied each frame); any a handler adds meanwhile stay for the next frame
	std::vector<LP::FEvent> Events;
	Events.swap(S.Events);
	static const FName WaveName(TEXT("wave")), NodName(TEXT("nod")), WarmthName(TEXT("warmth"));
	static const TArray<FName> PeopleEventFNames = []
	{
		TArray<FName> Names;
		for (const TCHAR* N : PeopleEventNames)
		{
			Names.Add(FName(N));
		}
		return Names;
	}();
	for (const LP::FEvent& E : Events)
	{
		if (E.Kind == LP::EEvent::Ride && E.Person >= 0 && E.Person < (int)S.People.size() && S.People[E.Person].bTrain)
		{
			const LP::FPerson& P = S.People[E.Person];
			UE_LOG(LogTemp, Log, TEXT("PeopleLife: %hs boards the train at %.0f (doors %.0f, off at %.0f, rail offset %.0f)"), P.Key.c_str(), S.Time,
				P.DoorsAt, P.RideUntil, RailOffset);
		}
		// on the way (docs/town_life.md "The days"): a greeting in passing between people who know each other, a nod of
		// thanks to whoever holds a door (only those drawn: ReactManner)
		if (E.Kind == LP::EEvent::StreetNod)
		{
			ReactManner(E.Person, GetTrait(E.Person, WarmthName) > 0.6f ? WaveName : NodName, 2.2f);
			ReactManner(E.Other, NodName, 1.8f);
		}
		else if (E.Kind == LP::EEvent::DoorHold)
		{
			ReactManner(E.Other, NodName, 1.8f);
		}
		OnPersonEvent.Broadcast(E.Person, PeopleEventFNames[(int)E.Kind], E.Other);
	}
	// the buffer goes back to the life to be filled again without a new allocation (unless handlers added events meanwhile)
	if (Sim && &*Sim == &S && S.Events.empty())
	{
		Events.clear();
		Events.swap(S.Events);
	}
}

void UPeopleLifeSubsystem::Tick(float DeltaTime)
{
	// lyud.People.ShadowDistance holds in any game map with bodies (the trains', the diner's, a yacht's crew), the life
	// running here or not: without it, the same quarter-second pass on its own (Present does it while the life runs)
	if (!bStarted)
	{
		TownPickTimer -= DeltaTime;
		if (TownPickTimer <= 0.f)
		{
			TownPickTimer = 0.25f;
			FVector Cam;
			FRotator CamRot;
			if (const APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
			{
				PC->GetPlayerViewPoint(Cam, CamRot);
				ShadeBodies(Cam);
			}
		}
	}
	if (CVarPeople.GetValueOnGameThread() == 0)
	{
		if (bStarted)
		{
			Stop();
			bWantStart = true;
		}
		return;
	}
	if (!bStarted)
	{
		StartDelay -= DeltaTime;
		if (!bWantStart || StartDelay > 0.f)
		{
			return;
		}
		bWantStart = false;
		bStarted = Start();
		if (!bStarted)
		{
			return;
		}
	}
	LP::FWorld& S = *Sim;
	const double Was = S.Time;
	const bool bJumped = UpdateClock(false);
	UpdateRailway();
	// the seat he sits on, whatever it is, is not the town's while he sits there
	SyncHeroSeat();
	// the sailing school's sessions (docs/yacht_school.md "People (part F)"): what its groups do now
	SailTimer -= DeltaTime;
	if (SailTimer <= 0.f)
	{
		SailTimer = 3.f;
		UpdateSailing();
	}
	// the stretches of snowy path near the camera that want clearing (the shovel activity)
	SnowTimer -= DeltaTime;
	if (SnowTimer <= 0.f)
	{
		SnowTimer = 5.f;
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->PlayerCameraManager)
		{
			S.UpdateSnowSlots(LyudSimUnits::FromUE<LyudPeople::V3>(PC->PlayerCameraManager->GetCameraLocation()));
		}
	}
	if (bJumped)
	{
		// slept or travelled across the change of season: dressed for it under the fade, not as each leaves the view
		DressForSeasonNow();
		// every flat is told again, but only once the townsfolk are placed: till then every flat of theirs reads dark
		bLightsAll = true;
		LightTimer = 0.f;
		Present(DeltaTime);
		return;
	}
	LightTimer -= DeltaTime;
	// (no waiting for the placing past a few seconds: with the game's clock stopped it doesn't go on)
	if (LightTimer <= 0.f && (!S.Settling() || LightTimer < -5.f))
	{
		LightTimer = 2.f;
		UpdateLights(bLightsAll);
		bLightsAll = false;
	}
	// the life runs on the game's calendar (its time scale), in steps of at most a second; at a high time scale (the
	// developer's slider) in at most eight longer steps a frame, and no more than a few milliseconds of them: what isn't
	// stepped stays behind in the life's own clock (Was) and is taken up in the next frames
	const double Target = S.Time;
	double Dt = Target - Was;
	S.Time = Was;
	Dt = FMath::Clamp(Dt, 0.0, 900.0);
	const double StepLen = FMath::Max(1.0, Dt / 8.0);
	const double Deadline = FPlatformTime::Seconds() + 0.004;
	while (Dt > 0.0)
	{
		const float Step = (float)FMath::Min(Dt, StepLen);
		S.Step(Step);
		Dt -= Step;
		if (FPlatformTime::Seconds() > Deadline)
		{
			break;
		}
	}
	// never more than the quarter of an hour a clock jump is counted from behind the calendar
	S.Time = FMath::Max(S.Time, Target - 900.0);
	DispatchEvents();
	Present(DeltaTime);
	SaveTimer -= DeltaTime;
	if (SaveTimer <= 0.f)
	{
		SaveTimer = 5.f;
		SyncMemory(true);
	}
	ThingHoldTimer -= DeltaTime;
	if (ThingHoldTimer <= 0.f)
	{
		ThingHoldTimer = 1.f;
		UpdateThingHolds(false);
		UpdateGuestFlags(1.f, false);
	}
}

void UPeopleLifeSubsystem::UpdateGuestFlags(float Dt, bool bClearAll)
{
	ULyudCityThings* Things = ULyudCityThings::Get(this);
	if (!Sim || !Things)
	{
		return;
	}
	const LP::FWorld& S = *Sim;
	if (bClearAll)
	{
		// the life goes (lyud.People 0): nobody of it sits at the tables
		for (const FGuestFlag& F : GuestFlags)
		{
			Things->SetFlag(F.Here, false);
			Things->SetFlag(F.Last, false);
		}
		return;
	}
	if (!bGuestFlagsListed)
	{
		bGuestFlagsListed = true;
		GuestFlags.Reset();
		for (const LP::FPerson& P : S.People)
		{
			// (a stay with a season, "when", is the motor ship's people's)
			if (P.StayCycle <= 0 || P.StayWhenId >= 0 || P.Home < 0 || P.Home >= (int)S.Places.size()
				|| S.Places[(size_t)P.Home].Id.rfind("P-SANATORIUM/", 0) != 0)
			{
				continue;
			}
			// t_gromov_pyotr -> "gromov", as the procedures' guest lines have it (ULyudCityThings::FindProcCompanions)
			const size_t Cut1 = P.Key.find('_');
			const size_t Cut2 = Cut1 == std::string::npos ? std::string::npos : P.Key.find('_', Cut1 + 1);
			const std::string GuestName = Cut1 == std::string::npos ? P.Key
				: P.Key.substr(Cut1 + 1, Cut2 == std::string::npos ? std::string::npos : Cut2 - Cut1 - 1);
			FGuestFlag& F = GuestFlags.AddDefaulted_GetRef();
			F.Person = P.Id;
			F.Here = FName(*FString::Printf(TEXT("guest_%hs"), GuestName.c_str()));
			F.Last = FName(*FString::Printf(TEXT("guest_%hs_last"), GuestName.c_str()));
		}
		GuestFlagResend = 0.f;
	}
	GuestFlagResend -= Dt;
	const bool bAll = GuestFlagResend <= 0.f;
	if (bAll)
	{
		GuestFlagResend = 30.f;
	}
	for (FGuestFlag& F : GuestFlags)
	{
		if (F.Person < 0 || F.Person >= (int32)S.People.size())
		{
			continue;
		}
		const LP::FPerson& P = S.People[(size_t)F.Person];
		const bool bHere = !S.Gone(P);
		const bool bLast = bHere && S.StayDayOf(P) == P.StayDays;
		// (Lidia and Asya Kovalchuk share a name: they come and go together, so they set it alike)
		if (bAll || F.SentHere != (int8)bHere)
		{
			F.SentHere = Things->SetFlag(F.Here, bHere) ? (int8)bHere : (int8)-1;
		}
		if (bAll || F.SentLast != (int8)bLast)
		{
			F.SentLast = Things->SetFlag(F.Last, bLast) ? (int8)bLast : (int8)-1;
		}
	}
}

void UPeopleLifeSubsystem::UpdateThingHolds(bool bReleaseAll)
{
	if (ThingHolds.Num() == 0 || !Sim)
	{
		return;
	}
	ULyudCityThings* Things = ULyudCityThings::Get(this);
	if (!Things)
	{
		return;
	}
	LP::FWorld& S = *Sim;
	// the seat the hero sits on is taken for the life too (as the counters' spots he stands on): nobody is sent to it to sit
	// down in him (a resident's own armchair at the library, a guest's chair); those already on their way go on
	const FString HeroSeat = !bReleaseAll && Things->IsSittingOnThing() ? Things->SeatedThingId() : FString();
	for (FThingHold& H : ThingHolds)
	{
		if (H.Slot >= 0 && H.Slot < (int32)S.Slots.size() && S.Slots[(size_t)H.Slot].Queue < 0)
		{
			S.Slots[(size_t)H.Slot].bHeld = !HeroSeat.IsEmpty() && H.Thing == HeroSeat;
		}
		bool bAt = false;
		if (!bReleaseAll && H.Slot >= 0 && H.Slot < (int32)S.Slots.size())
		{
			// somebody sitting down at it or sitting there (not on the way, not getting up)
			for (const int U : S.Slots[(size_t)H.Slot].Users)
			{
				const LP::FPerson& P = S.People[(size_t)U];
				bAt |= P.Slot == H.Slot && (P.State == LP::EState::Settling || P.State == LP::EState::Doing);
			}
		}
		if (bAt != H.bHeld)
		{
			if (bAt)
			{
				H.bHeld = Things->ClaimThing(H.Thing, this);     // false while the hero sits there: tried again next time
			}
			else
			{
				Things->ReleaseThing(H.Thing, this);
				H.bHeld = false;
			}
		}
	}
}

// --- the town ------------------------------------------------------------------------------------------

void UPeopleLifeSubsystem::ShadeBodies(const FVector& Cam)
{
	// every body in the world, whoever made it (the life, the trains, the diner, the guests...): a few dozen, a class
	// iterator four times a second; a level change (0 = all) and a new body are seen to within a quarter second. A hidden
	// body (parked, away) is left as it is: it draws no shadow anyway, and ANpcBody::SetActorHiddenInGame decides afresh
	// as it is shown, so it never casts for a moment far off nor misses its shadow near
	const float Near = LyudPeopleShadowCm();
	const double On2 = FMath::Square((double)Near);
	const double Off2 = FMath::Square((double)Near * 1.1);
	for (TActorIterator<ANpcBody> It(GetWorld()); It; ++It)
	{
		ANpcBody* Body = *It;
		USkeletalMeshComponent* M = Body->Mesh;
		if (!M || Body->IsHidden() || !M->IsVisible())
		{
			continue;
		}
		bool bShadow = true;
		if (Near > 0.f)
		{
			const double D2 = FVector::DistSquared(Cam, M->GetComponentLocation());
			bShadow = Body->IsShadowNear() ? D2 < Off2 : D2 < On2;
		}
		Body->ApplyShadowNear(bShadow);
	}
}

void UPeopleLifeSubsystem::PickTownBodies(const FVector& Cam, const FVector& CamFwd, float CamFov, float Draw)
{
	// the nearest townsfolk out and about get a body (lyud.People.TownBodies of them); a few times a second, no allocations
	// (the arrays below are sized once to the town's people). With lyud.People.PopPick (docs/audits/people-spacing/body_fade.md):
	// - whoever is drawn and in the view (in the view's cone and on screen within the last 0.3 s: not behind a wall) keeps
	//   their body, up to lyud.People.TownBodiesSlack over the cap; out of the view the old 25 % keep bonus;
	// - a new one near (lyud.People.PopNear) and in plain sight (in the view at this pick and the last) ranks behind
	//   everybody else and appears only while the budget allows (lyud.People.SwapsInView a second): the bodies go first to
	//   those out of sight, coming into the view at its edge (the cone is the field of view and 15 degrees more), out of a
	//   door, or far off, where a body appearing is not seen to;
	// - one let go of near in sight dithers out first (lyud.People.FadeBodies, a material parameter), else is counted.
	const LP::FWorld& S = *Sim;
	const int32 PeopleCount = (int32)S.People.size();
	if (TownAllowed.Num() != PeopleCount)
	{
		TownAllowed.Init(false, PeopleCount);
	}
	if (TownSeen.Num() != PeopleCount || TownDoorGrace.Num() != PeopleCount)
	{
		TownSeen.Init(false, PeopleCount);
		TownFadeIn.Init(false, PeopleCount);
		TownLeaving.Init(false, PeopleCount);
		TownDoorGrace.Init(0, PeopleCount);
	}
	const UWorld* PickWorld = GetWorld();
	const double RealNow = PickWorld ? PickWorld->GetRealTimeSeconds() : 0.0;
	const double WorldNow = PickWorld ? PickWorld->GetTimeSeconds() : 0.0;
	const bool bAware = CVarPeoplePopPick.GetValueOnGameThread() != 0;
	const float FadeSeconds = FMath::Max(0.f, CVarPeopleFadeBodies.GetValueOnGameThread());
	const float PopNearCm = FMath::Max(0.f, CVarPeoplePopNear.GetValueOnGameThread()) * 100.f;
	const int32 StatsLevel = CVarPeoplePopStats.GetValueOnGameThread();
	// the budget of pops in sight, topped up by the real time since the last pick (2 at most saved up)
	const float SwapRate = FMath::Max(0.f, CVarPeopleSwapsInView.GetValueOnGameThread());
	const float SwapBurst = FMath::Max(1.f, FMath::Min(2.f, SwapRate * 2.f));
	if (TownSwapClock >= 0.0)
	{
		TownSwapTokens = FMath::Min(SwapBurst, TownSwapTokens + (float)FMath::Clamp(RealNow - TownSwapClock, 0.0, 2.0) * SwapRate);
	}
	TownSwapClock = RealNow;
	// the view's cone: half the field of view and 15 degrees more (the frame's corners, and a pan between two picks);
	// a person is a 60 cm ball, and anyone within 2.5 m counts as seen whichever way the camera looks
	const float ViewCos = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(CamFov * 0.5f + 15.f, 10.f, 89.f)));
	const FVector ViewDir = CamFwd.GetSafeNormal();
	TownNear.Reset();
	for (const LP::FPerson& P : S.People)
	{
		TownAllowed[P.Id] = false;
		const bool bWasSeen = TownSeen[P.Id];
		TownSeen[P.Id] = false;
		TownFadeIn[P.Id] = false;
		TownLeaving[P.Id] = false;
		if (!P.bTown || P.bExternal || P.Pose == LP::EPose::Hidden || S.InsideShell(P) || P.State == LP::EState::Away)
		{
			// (out of sight in a building, drawn by a feature, away: when they come back it is through a door, a hand-over
			// from the feature's own body or a train's: a body appearing then is no pop, for the next three picks)
			TownDoorGrace[P.Id] = 3;
			continue;
		}
		const bool bDoor = TownDoorGrace[P.Id] > 0;
		if (bDoor)
		{
			TownDoorGrace[P.Id]--;
		}
		const FVector At = LyudSimUnits::ToUE(P.Pos);
		const FVector ToThem = At - Cam;
		const float Dist = ToThem.Size();
		// indoors (a stair's flights, a room walked through) Present draws nobody past 40 m: none of the few bodies for them
		// there (they took the places of people in the street the camera sees, who were then not drawn)
		if (P.bIndoors && Dist >= 4000.f)
		{
			continue;
		}
		const ANpcBody* Has = P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr;
		const bool bHas = Has && !Has->IsHidden();
		// in the view: in its cone, and a drawn one on screen lately too (occlusion culled behind a wall or a crowd's
		// backs counts as out of sight: the engine's own test, no trace)
		bool bInView = Dist < 250.f || FVector::DotProduct(ToThem, ViewDir) >= Dist * ViewCos - 60.f;
		if (bInView && bHas && Has->Mesh)
		{
			bInView = WorldNow - (double)Has->Mesh->GetLastRenderTimeOnScreen() <= 0.3;
		}
		TownSeen[P.Id] = bInView;
		// whoever has a body keeps it a little longer (no flicker of bodies passed back and forth in a crowd)
		if ((bHas ? Dist * 0.75f : Dist) >= Draw)
		{
			continue;
		}
		const bool bNear = Dist < PopNearCm;
		// a townsperson borrows a look from the pool, never next to the one whose own look it is
		if (ShownModels.IsValidIndex(P.Id))
		{
			if (const int32* LookOwner = ModelOwners.Find(ShownModels[P.Id]))
			{
				const ANpcBody* OB = *LookOwner < Bodies.Num() ? Bodies[*LookOwner].Get() : nullptr;
				if (OB && !OB->IsHidden() && FVector::Dist(OB->GetActorLocation(), At) < 6000.f)
				{
					TownPops.Twins += bHas && bInView && bNear ? 1 : 0;
					continue;
				}
			}
		}
		uint8 Flags = (uint8)((bHas ? TownPickHas : 0) | (bInView ? TownPickInView : 0) | (bNear ? TownPickNear : 0) | (bDoor ? TownPickDoor : 0));
		if (!bHas && bInView && bWasSeen && bNear && !bDoor)
		{
			Flags |= TownPickStare;
		}
		float Score = Dist;
		if (bHas)
		{
			Score *= bAware && bInView ? 0.5f : 0.75f;
		}
		else if (bAware && (Flags & TownPickStare))
		{
			Score += PopNearCm;
		}
		TownNear.Add(FTownPick{ Score, Dist, P.Id, Flags });
	}
	const int32 Max = FMath::Max(0, CVarPeopleTownBodies.GetValueOnGameThread());
	const int32 Slack = bAware ? FMath::Max(0, CVarPeopleTownSlack.GetValueOnGameThread()) : 0;
	if (TownNear.Num() > Max)
	{
		// a few hundred pairs four times a second: a plain sort is cheap enough
		TownNear.Sort([](const FTownPick& A, const FTownPick& B) { return A.Score < B.Score; });
	}
	int32 Drawn = 0;
	if (bAware)
	{
		// those drawn in sight first (the nearest of them, should there be more than the cap and the slack)
		for (FTownPick& K : TownNear)
		{
			if ((K.Flags & (TownPickHas | TownPickInView)) == (TownPickHas | TownPickInView) && Drawn < Max + Slack)
			{
				K.Flags |= TownPickChosen;
				Drawn++;
			}
		}
		// then the rest by rank, a new one in plain sight only on the budget
		for (FTownPick& K : TownNear)
		{
			if (Drawn >= Max)
			{
				break;
			}
			if (K.Flags & TownPickChosen)
			{
				continue;
			}
			if (K.Flags & TownPickStare)
			{
				if (TownSwapTokens < 1.f)
				{
					TownPops.Deferred++;
					continue;
				}
				TownSwapTokens -= 1.f;
			}
			K.Flags |= TownPickChosen;
			Drawn++;
		}
	}
	else
	{
		for (int32 I = 0; I < FMath::Min(Max, TownNear.Num()); I++)
		{
			TownNear[I].Flags |= TownPickChosen;
			Drawn++;
		}
	}
	// who has it now, who comes in faded, who goes (fading out first, or counted as a pop)
	for (const FTownPick& K : TownNear)
	{
		const bool bHas = (K.Flags & TownPickHas) != 0;
		const bool bSight = (K.Flags & (TownPickInView | TownPickNear)) == (TownPickInView | TownPickNear);
		if (K.Flags & TownPickChosen)
		{
			TownAllowed[K.Id] = true;
			if (!bHas)
			{
				TownPops.Swaps++;
				if (bSight && !(K.Flags & TownPickDoor))
				{
					TownFadeIn[K.Id] = FadeSeconds > 0.f;
					if (K.Flags & TownPickStare)
					{
						TownPops.PopIn++;
						if (StatsLevel >= 2)
						{
							UE_LOG(LogTemp, Display, TEXT("PEOPLEPOP in person %d at %.1f m in sight"), K.Id, K.Dist / 100.f);
						}
					}
					else
					{
						TownPops.Edge++;
					}
				}
			}
			continue;
		}
		if (!bHas)
		{
			continue;
		}
		if (bSight && FadeSeconds > 0.f)
		{
			const ANpcBody* Going = K.Id < Bodies.Num() ? Bodies[K.Id].Get() : nullptr;
			if (Going && Going->GetFade() > 0.f)
			{
				// kept a moment over the cap while Present dithers them out; handed back at a pick once gone
				TownAllowed[K.Id] = true;
				TownLeaving[K.Id] = true;
				Drawn++;
				continue;
			}
			TownPops.Faded++;
		}
		else if (bSight)
		{
			TownPops.PopOut++;
			if (StatsLevel >= 2)
			{
				UE_LOG(LogTemp, Display, TEXT("PEOPLEPOP out person %d at %.1f m in sight"), K.Id, K.Dist / 100.f);
			}
		}
		TownPops.Swaps++;
	}
	TownPops.Picks++;
	TownPops.Over += Drawn > Max ? 1 : 0;
	TownPops.MaxDrawn = FMath::Max(TownPops.MaxDrawn, Drawn);
	TownPops.MaxNear = FMath::Max(TownPops.MaxNear, TownNear.Num());
	if (StatsLevel > 0 || TownPops.Since >= 0.0)
	{
		LogTownPops(RealNow, StatsLevel <= 0);
	}
}

void UPeopleLifeSubsystem::LogTownPops(double RealNow, bool bForce)
{
	// lyud.People.PopStats: a line a minute (and one more when it is turned off), counted from when it was turned on
	if (TownPops.Since < 0.0)
	{
		TownPops = FTownPopStats();
		TownPops.Since = RealNow;
		return;
	}
	const double Span = RealNow - TownPops.Since;
	if (Span < 60.0 && !bForce)
	{
		return;
	}
	const double PerMin = Span > 1.0 ? 60.0 / Span : 0.0;
	UE_LOG(LogTemp, Display,
		TEXT("PEOPLEPOP %.0f s: in sight near %.1f/min appeared, %.1f/min vanished, %.1f/min faded out; %.1f/min at the view's edge; ")
		TEXT("swaps %.1f/min, held back %d, twins hidden %d; drawn max %d (over the cap in %d of %d picks), candidates max %d; pick %s, cap %d"),
		Span, TownPops.PopIn * PerMin, TownPops.PopOut * PerMin, TownPops.Faded * PerMin, TownPops.Edge * PerMin,
		TownPops.Swaps * PerMin, TownPops.Deferred, TownPops.Twins, TownPops.MaxDrawn, TownPops.Over, TownPops.Picks,
		TownPops.MaxNear, CVarPeoplePopPick.GetValueOnGameThread() != 0 ? TEXT("view") : TEXT("nearest"),
		CVarPeopleTownBodies.GetValueOnGameThread());
	TownPops = FTownPopStats();
	TownPops.Since = bForce ? -1.0 : RealNow;
}

void UPeopleLifeSubsystem::ReleaseBody(int32 Id)
{
	// a townsperson's body back to the pool of its look (hidden), for whoever of that look comes near next
	ANpcBody* Body = Id < Bodies.Num() ? Bodies[Id].Get() : nullptr;
	if (!Body)
	{
		return;
	}
	if (Sim && Id < (int32)Sim->People.size() && !Sim->People[Id].TalkAs.empty())
	{
		// somebody who talks as a role (the sailing school's staff, registered with the talk director under it): the body is
		// kept, hidden, never handed to another person of the same look
		if (!Body->IsHidden())
		{
			Body->SetShown(false);
			if (Manners)
			{
				Manners->Release(Id, MannerClock);
			}
		}
		return;
	}
	Bodies[Id] = nullptr;
	if (Manners)
	{
		Manners->Release(Id, MannerClock);
	}
	Body->SetPutDown(nullptr, FVector::ZeroVector, FRotator::ZeroRotator);
	// (whole again for the next wearer: a fade out ends here, or the cvar was turned off mid-fade)
	if (Body->IsFading())
	{
		Body->EndFade();
	}
	Body->SetActorHiddenInGame(true);
	// parked, its mesh doesn't tick at all till BodyFor hands it out again: hidden it already worked out no pose
	// (OnlyTickPoseWhenRendered), but its tick was still scheduled every frame for each body in the pool
	Body->Mesh->SetComponentTickEnabled(false);
	TownPool.FindOrAdd(Body->MeshName).Add(Body);
	// a look of their own nobody else wears goes the same way: only they can take the body back, and in a crowd the
	// nearest ones change all the time, so the longest parked of all go first, not the one just handed back
	// (TrimParked, from Present, keeps their number down a little later: a step indoors and back out again finds the
	// whole crowd's bodies still parked)
	Parked.Add({ TWeakObjectPtr<ANpcBody>(Body), GetWorld()->GetRealTimeSeconds() });
}

bool UPeopleLifeSubsystem::TrimParked()
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	// over the hard ceiling (lyud.People.ParkedBodies): the longest parked go first, however recently; over the spares
	// (lyud.People.SpareBodies): the longest parked go once parked for 10 s (a body handed back a moment ago is the
	// likeliest to be wanted again). A destroyed body lets go of its mesh: a look of its own is freed with its textures
	// (BodyFor gave its prefetch up), a shared look stays held by the prefetch for the next of that look.
	const int32 Ceiling = FMath::Max(0, CVarPeopleParkedBodies.GetValueOnGameThread());
	const int32 Spares = FMath::Clamp(CVarPeopleSpareBodies.GetValueOnGameThread(), 0, Ceiling);
	int32 Gone = 0;
	while (Gone < 2 && Parked.Num() > 0
		&& (Parked.Num() > Ceiling || (Parked.Num() > Spares && Now - Parked[0].Since >= 10.0)))
	{
		Gone += DestroyParked(0) ? 1 : 0;
	}
	if (Gone > 0)
	{
		return true;
	}
	// a body parked a long while beyond the last two of its look (kept for the next of that look to come near without a
	// spawn): what is left of a crowd that has gone
	const int32 Reserve = 2;
	const double MaxAge = FMath::Max(0.f, CVarPeopleParkedMinutes.GetValueOnGameThread()) * 60.0;
	for (int32 I = 0; I < Parked.Num(); I++)
	{
		if (Now - Parked[I].Since < MaxAge)
		{
			break;      // the longest parked first: the rest are newer
		}
		ANpcBody* Old = Parked[I].Body.Get();
		const TArray<TObjectPtr<ANpcBody>>* Free = Old ? TownPool.Find(Old->MeshName) : nullptr;
		if (!Old || !Free || !Free->Contains(Old))
		{
			// no longer parked: only forgotten
			Parked.RemoveAt(I--, 1, EAllowShrinking::No);
		}
		else if (Free->Num() > Reserve)
		{
			return DestroyParked(I);
		}
	}
	return false;
}

bool UPeopleLifeSubsystem::DestroyParked(int32 Index)
{
	ANpcBody* Old = Parked[Index].Body.Get();
	Parked.RemoveAt(Index, 1, EAllowShrinking::No);
	if (!Old)
	{
		return false;
	}
	// still in its look's pool (BodyFor forgets a body it takes back here): nobody else holds it, Bodies[] and the
	// manners let go of it when it was parked, and TownBodies is what kept it from GC
	TArray<TObjectPtr<ANpcBody>>* Free = TownPool.Find(Old->MeshName);
	if (Free && Free->Remove(Old) > 0)
	{
		TownBodies.RemoveSwap(Old, EAllowShrinking::No);
		Old->Destroy();
		return true;
	}
	return false;
}

void UPeopleLifeSubsystem::BindLights()
{
	// the window lights live in other threads' code (the buildings' ULyudWindowLights, the terrace walls'
	// ULyudCityWindowsSubsystem): found by name and called by reflection, so neither side needs the other to compile
	bLightSinksBound = true;
	LightSinks.Reset();
	UWorld* World = GetWorld();
	for (const TCHAR* Name : { TEXT("LyudWindowLights"), TEXT("LyudCityWindowsSubsystem") })
	{
		UClass* C = FindFirstObject<UClass>(Name, EFindFirstObjectOptions::NativeFirst);
		if (!C || !C->IsChildOf(UWorldSubsystem::StaticClass()))
		{
			continue;
		}
		UWorldSubsystem* Sub = World->GetSubsystemBase(TSubclassOf<UWorldSubsystem>(C));
		UFunction* Fn = Sub ? Sub->FindFunction(TEXT("SetFlatLit")) : nullptr;
		if (!Fn)
		{
			continue;
		}
		LightSinks.Add({ Sub, Fn, FCString::Strcmp(Name, TEXT("LyudWindowLights")) == 0 });
		UE_LOG(LogTemp, Display, TEXT("PeopleLife: window lights driven through %s"), Name);
	}
	SetLightsDriven(true);
}

void UPeopleLifeSubsystem::SetLightsDriven(bool bDriven)
{
	for (const FLightSink& Sink : LightSinks)
	{
		UObject* Obj = Sink.Object.Get();
		UFunction* Driven = Obj ? Obj->FindFunction(TEXT("SetDriven")) : nullptr;
		if (!Driven)
		{
			continue;
		}
		uint8* Parms = (uint8*)FMemory_Alloca(FMath::Max(1, (int32)Driven->ParmsSize));
		FMemory::Memzero(Parms, Driven->ParmsSize);
		for (TFieldIterator<FBoolProperty> It(Driven); It; ++It)
		{
			It->SetPropertyValue_InContainer(Parms, bDriven);
		}
		Obj->ProcessEvent(Driven, Parms);
	}
}

void UPeopleLifeSubsystem::SendFlatLight(const FString& FlatId, bool bOn)
{
	int32 Slash = INDEX_NONE;
	const bool bBuildingFlat = FlatId.FindChar(TEXT('/'), Slash);
	for (const FLightSink& Sink : LightSinks)
	{
		UObject* Obj = Sink.Object.Get();
		if (!Obj || !Sink.Fn || Sink.bBuildings != bBuildingFlat)
		{
			continue;
		}
		uint8* Parms = (uint8*)FMemory_Alloca(FMath::Max(1, (int32)Sink.Fn->ParmsSize));
		FMemory::Memzero(Parms, Sink.Fn->ParmsSize);
		for (TFieldIterator<FProperty> It(Sink.Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->InitializeValue_InContainer(Parms);
			if (FStrProperty* Str = CastField<FStrProperty>(*It))
			{
				Str->SetPropertyValue_InContainer(Parms, FlatId);
			}
			else if (FNameProperty* Nm = CastField<FNameProperty>(*It))
			{
				Nm->SetPropertyValue_InContainer(Parms, FName(*FlatId));
			}
			else if (FBoolProperty* B = CastField<FBoolProperty>(*It))
			{
				B->SetPropertyValue_InContainer(Parms, bOn);
			}
		}
		Obj->ProcessEvent(Sink.Fn, Parms);
		for (TFieldIterator<FProperty> It(Sink.Fn); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->DestroyValue_InContainer(Parms);
		}
	}
}

void UPeopleLifeSubsystem::UpdateLights(bool bAll)
{
	LP::FWorld& S = *Sim;
	// the light owners appear with the level's actors: look for both till found (every 10 s); a newcomer gets every flat
	const double Now = FPlatformTime::Seconds();
	if (!bLightSinksBound || (LightSinks.Num() < 2 && Now - LastLightBind > 10.0))
	{
		LastLightBind = Now;
		const int32 Had = LightSinks.Num();
		BindLights();
		bAll = bAll || LightSinks.Num() > Had;
	}
	if (bAll)
	{
		S.FlatLit.assign(S.Places.size(), -1);
	}
	S.UpdateLights(LightChanged);
	for (const int I : LightChanged)
	{
		const FString Id = UTF8_TO_TCHAR(S.Places[I].Id.c_str());
		const bool bOn = S.FlatLit[I] == 1;
		SendFlatLight(Id, bOn);
		OnFlatLight.Broadcast(FName(*Id), bOn);
	}
}

FText UPeopleLifeSubsystem::GetDisplayName(int32 Id) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return FText::GetEmpty();
	}
	return LyudText::Get(FString::Printf(TEXT("npc.%hs.name"), Sim->People[Id].Key.c_str()));
}

bool UPeopleLifeSubsystem::IsTownsperson(int32 Id) const
{
	return Sim && Id >= 0 && Id < (int32)Sim->People.size() && Sim->People[Id].bTown;
}

void UPeopleLifeSubsystem::SetGathering(FName Id, FName PlaceOrKind, float FromHour, float ToHour, float Pull, EPeopleGatherMode Mode, FVector FacePoint)
{
	// kept for a life that starts later (the festival asks once, maybe before ours has started: ApplyWanted)
	FWantedGathering& G = WantedGatherings.FindOrAdd(Id);
	G.PlaceOrKind = PlaceOrKind;
	G.From = FromHour;
	G.To = ToHour;
	G.Pull = Pull;
	G.Mode = Mode;
	G.Face = FacePoint;
	if (!Sim)
	{
		return;
	}
	const bool bFace = !FacePoint.IsNearlyZero();
	Sim->SetGathering(TCHAR_TO_UTF8(*Id.ToString()), TCHAR_TO_UTF8(*PlaceOrKind.ToString()), FromHour, ToHour, Pull, (LP::EGatherMode)(uint8)Mode,
		bFace, LyudSimUnits::FromUE<LyudPeople::V3>(FacePoint));
	UE_LOG(LogTemp, Display, TEXT("PeopleLife: gathering %s at %s %.2f-%.2f pull %.2f"), *Id.ToString(), *PlaceOrKind.ToString(), FromHour, ToHour, Pull);
}

void UPeopleLifeSubsystem::ClearGathering(FName Id)
{
	WantedGatherings.Remove(Id);
	if (Sim)
	{
		Sim->ClearGathering(TCHAR_TO_UTF8(*Id.ToString()));
	}
}

void UPeopleLifeSubsystem::SetDayOff(bool bOff)
{
	bWantedDayOff = bOff;
	if (Sim)
	{
		Sim->bDayOff = bOff;
	}
}

void UPeopleLifeSubsystem::SetCondition(FName Name, bool bOn)
{
	if (Name.IsNone())
	{
		return;
	}
	// kept for a life that starts later (and one stopped and started again); sent every few seconds, said only when it changes
	bool& Was = WantedConditions.FindOrAdd(Name, !bOn);
	const bool bChanged = Was != bOn;
	Was = bOn;
	if (Sim)
	{
		Sim->SetCondition(TCHAR_TO_UTF8(*Name.ToString()), bOn);
	}
	if (bChanged)
	{
		UE_LOG(LogTemp, Display, TEXT("PeopleLife: condition %s %s"), *Name.ToString(), bOn ? TEXT("on") : TEXT("off"));
	}
}

void UPeopleLifeSubsystem::SetSeatCarrier(const FString& PlaceId, FSeatCarrier Carrier)
{
	SeatCarriers.Add(PlaceId, MoveTemp(Carrier));
	SeatCarrierOfPlace.Reset();     // (the map's values moved)
}

void UPeopleLifeSubsystem::ClearSeatCarrier(const FString& PlaceId)
{
	SeatCarriers.Remove(PlaceId);
	SeatCarrierOfPlace.Reset();
}

bool UPeopleLifeSubsystem::IsCondition(FName Name) const
{
	const bool* On = WantedConditions.Find(Name);
	return On && *On;
}

void UPeopleLifeSubsystem::SetStayUpUntil(float Hour)
{
	// the night's end on the calendar (Hour counts from today's 00:00), for a life that starts before it
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	WantedStayUpUntil = Hour > 0.f ? (Now.GetDate() + FTimespan::FromHours(Hour)).GetTicks() : 0;
	if (Sim)
	{
		Sim->SetStayUp(Hour);
	}
}

void UPeopleLifeSubsystem::ApplyWanted()
{
	// what the festivals asked while there was no life (or of the one before): a new life starts with it
	LP::FWorld& S = *Sim;
	S.bDayOff = bWantedDayOff;
	for (const TPair<FName, bool>& Cond : WantedConditions)
	{
		S.SetCondition(TCHAR_TO_UTF8(*Cond.Key.ToString()), Cond.Value);
	}
	for (const TPair<FName, FWantedGathering>& G : WantedGatherings)
	{
		const FWantedGathering& W = G.Value;
		S.SetGathering(TCHAR_TO_UTF8(*G.Key.ToString()), TCHAR_TO_UTF8(*W.PlaceOrKind.ToString()), W.From, W.To, W.Pull, (LP::EGatherMode)(uint8)W.Mode,
			!W.Face.IsNearlyZero(), LyudSimUnits::FromUE<LyudPeople::V3>(W.Face));
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	if (WantedStayUpUntil > Now.GetTicks())
	{
		S.SetStayUp((float)(FDateTime(WantedStayUpUntil) - Now.GetDate()).GetTotalHours());
	}
}

bool UPeopleLifeSubsystem::IsDayOff() const
{
	return bWantedDayOff;
}

TArray<int32> UPeopleLifeSubsystem::StaffOnShift(FName PlaceId, FName Role) const
{
	TArray<int32> Out;
	if (!Sim)
	{
		return Out;
	}
	std::vector<int> Ids;
	Sim->StaffOnShift(TCHAR_TO_UTF8(*PlaceId.ToString()), Role.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Role.ToString())), Ids);
	for (const int Id : Ids)
	{
		Out.Add(Id);
	}
	return Out;
}

namespace PeopleLifeSeats
{
	/** The life's slot index of a place's Seat-th slot (-1: no such place or seat). */
	int SlotOf(const LP::FWorld& S, FName PlaceId, int32 Seat)
	{
		if (PlaceId.IsNone() || Seat < 0)
		{
			return -1;
		}
		const int Place = S.FindPlace(LyudStr::Std(PlaceId.ToString()));
		return Place >= 0 && Seat < (int32)S.Places[(size_t)Place].Slots.size() ? S.Places[(size_t)Place].Slots[(size_t)Seat] : -1;
	}
}

void UPeopleLifeSubsystem::HoldHeroSeat(FName PlaceId, int32 Seat)
{
	bHeroSeatPinned = !PlaceId.IsNone() && Seat >= 0;
	bHeroSeatAuto = false;
	if (Sim)
	{
		Sim->HoldHeroSlot(PeopleLifeSeats::SlotOf(*Sim, PlaceId, Seat));
	}
}

void UPeopleLifeSubsystem::SyncHeroSeat()
{
	if (!Sim || bHeroSeatPinned)
	{
		return;
	}
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!Hero || !Hero->IsSeated())
	{
		if (bHeroSeatAuto)
		{
			bHeroSeatAuto = false;
			Sim->HoldHeroSlot(-1);
		}
		return;
	}
	// (his seat where it was, held as it was: nothing to look for; a train's or a cabin's seat moves, and is looked for again)
	const FVector Front = Hero->SeatWorld().GetLocation();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// (a seat carried along, a ride's or a cabin's, is looked for again four times a second, not every frame: the look
	// goes over every slot of the town)
	if (bHeroSeatAuto && Sim->HeroSlot == HeroSeatSlot
		&& (FVector::DistSquared(Front, HeroSeatFront) < 4.0 || Now - HeroSeatLookedAt < 0.25))
	{
		return;
	}
	bHeroSeatAuto = true;
	HeroSeatFront = Front;
	HeroSeatLookedAt = Now;
	HeroSeatSlot = Sim->SeatSlotNear(LyudSimUnits::FromUE<LP::V3>(Front));
	Sim->HoldHeroSlot(HeroSeatSlot);
}

bool UPeopleLifeSubsystem::IsSeatTaken(FName PlaceId, int32 Seat) const
{
	return Sim && Sim->SlotTaken(PeopleLifeSeats::SlotOf(*Sim, PlaceId, Seat));
}

void UPeopleLifeSubsystem::SetPresentedExternally(int32 Id, bool bExternal)
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return;
	}
	Sim->People[Id].bExternal = bExternal;
	if (bExternal && Id < Bodies.Num() && Bodies[Id])
	{
		Bodies[Id]->SetShown(false);
	}
}

void UPeopleLifeSubsystem::UpdateSailing()
{
	if (!Sim || Sim->MemberIds.empty())
	{
		return;
	}
	if (!bSailTried)
	{
		bSailTried = true;
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("City/sailing.json"))))
		{
			TPimplPtr<LyudSail::FSchoolParams> Params = MakePimpl<LyudSail::FSchoolParams>();
			std::string Error;
			const FTCHARToUTF8 Utf8(*Text);
			if (Params->Load(std::string(Utf8.Get(), Utf8.Length()), Error))
			{
				SailParams = MoveTemp(Params);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("PeopleLife: City/sailing.json: %s (the sailing school's people stay home)"), UTF8_TO_TCHAR(Error.c_str()));
			}
		}
	}
	if (!SailParams)
	{
		return;
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const LyudSail::FSchoolDate Date(Now.GetYear(), Now.GetMonth(), Now.GetDay());
	LP::SailPeople::Apply(*Sim, LP::SailPeople::ProgramsAt(*SailParams, Date, LyudMath::DayHour(Now), Sim->bDayOff, LP::SailPeople::ReadConds(*Sim)));
}

void UPeopleLifeSubsystem::GetSailors(TArray<FLyudSailorNow>& Out) const
{
	Out.Reset();
	if (!Sim)
	{
		return;
	}
	const LP::FWorld& S = *Sim;
	for (const int Id : S.MemberIds)
	{
		const LP::FPerson& P = S.People[(size_t)Id];
		if (P.Program < 0 || P.Activity < 0 || P.MemberSlot.empty())
		{
			continue;       // not at a part of a session now (a parent waiting by the slip has no slot)
		}
		FLyudSailorNow& Row = Out.AddDefaulted_GetRef();
		Row.Person = FName(UTF8_TO_TCHAR(P.Key.c_str()));
		Row.Id = Id;
		Row.Slot = FName(UTF8_TO_TCHAR(P.MemberSlot.c_str()));
		// a regatta's classes are its own groups here (race_optimist, ...): the engine knows them as one, race
		const std::string& G = S.GroupNames[(size_t)P.Program];
		Row.Group = FName(UTF8_TO_TCHAR((G.rfind("race", 0) == 0 ? "race" : G.c_str())));
		Row.Activity = FName(UTF8_TO_TCHAR(S.Activities[(size_t)P.Activity].Id.c_str()));
		Row.AgeYears = (float)P.Age;
		Row.bAfloat = S.Activities[(size_t)P.Activity].bAfloat && (P.State == LP::EState::Doing || P.State == LP::EState::Settling);
	}
}

bool UPeopleLifeSubsystem::IsFlatLit(FName FlatId) const
{
	const int32* I = FlatIndex.Find(FlatId);
	return Sim && I && *I < (int32)Sim->FlatLit.size() && Sim->FlatLit[*I] == 1;
}

bool UPeopleLifeSubsystem::IsWindowLit(FName WindowId) const
{
	const int32* I = WindowIndex.Find(WindowId);
	return Sim && I && *I < (int32)Sim->FlatLit.size() && Sim->FlatLit[*I] == 1;
}

int32 UPeopleLifeSubsystem::NumPeople() const
{
	return Sim ? (int32)Sim->People.size() : 0;
}

int32 UPeopleLifeSubsystem::FindPerson(const FString& Key) const
{
	return Sim ? Sim->FindPerson(TCHAR_TO_UTF8(*Key)) : -1;
}

int32 UPeopleLifeSubsystem::FindActivity(const FString& Id) const
{
	if (!Sim)
	{
		return -1;
	}
	const std::string Want = TCHAR_TO_UTF8(*Id);
	for (int32 I = 0; I < (int32)Sim->Activities.size(); I++)
	{
		if (Sim->Activities[I].Id == Want)
		{
			return I;
		}
	}
	return -1;
}

AActor* UPeopleLifeSubsystem::GetShownBody(int32 Id) const
{
	if (!Bodies.IsValidIndex(Id))
	{
		return nullptr;
	}
	AActor* Body = Bodies[Id];
	return Body && !Body->IsHidden() ? Body : nullptr;
}

bool UPeopleLifeSubsystem::GetActivityState(int32 Id, int32& Activity, bool& bDoing, EPersonPose& Pose, FVector& Location) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return false;
	}
	const LP::FPerson& P = Sim->People[Id];
	Activity = P.Activity;
	bDoing = P.State == LP::EState::Doing;
	Pose = (EPersonPose)(uint8)P.Pose;
	Location = LyudSimUnits::ToUE(P.Pos);
	return true;
}

bool UPeopleLifeSubsystem::GetPerson(int32 Id, FPersonInfo& Out) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return false;
	}
	const LP::FWorld& S = *Sim;
	const LP::FPerson& P = S.People[Id];
	Out.Id = Id;
	Out.Key = UTF8_TO_TCHAR(P.Key.c_str());
	Out.Mesh = ShownModels.IsValidIndex(Id) && !ShownModels[Id].IsEmpty() ? FName(*ShownModels[Id]) : NAME_None;
	Out.Body = FName(UTF8_TO_TCHAR(P.Body.c_str()));
	Out.Age = P.Age;
	Out.Occupation = UTF8_TO_TCHAR(P.Occupation.c_str());
	Out.Household = UTF8_TO_TCHAR(P.Household.c_str());
	Out.Home = P.Home >= 0 ? FString(UTF8_TO_TCHAR(S.Places[P.Home].Id.c_str())) : FString();
	Out.Activity = P.Activity >= 0 ? FString(UTF8_TO_TCHAR(S.Activities[P.Activity].Id.c_str())) : FString();
	Out.Place = P.Place >= 0 ? FString(UTF8_TO_TCHAR(S.Places[P.Place].Id.c_str())) : FString();
	Out.State = UTF8_TO_TCHAR(LP::StateName(P.State));
	Out.Pose = (EPersonPose)(uint8)P.Pose;
	Out.Location = LyudSimUnits::ToUE(P.Pos);
	Out.Yaw = P.Yaw;
	Out.Needs.Reset();
	for (int32 N = 0; N < LP::NumNeeds; N++)
	{
		Out.Needs.Add(FName(LP::NeedName((LP::ENeed)N)), P.N[N]);
	}
	Out.Partner = P.Partner;
	Out.Actor = GetPersonActor(Id);
	return true;
}

AActor* UPeopleLifeSubsystem::GetPersonActor(int32 Id) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return nullptr;
	}
	const LP::FWorld& S = *Sim;
	const LP::FPerson& P = S.People[Id];
	if (P.Id == OwnerPersonId && IsValid(Owner) && !Owner->IsAway())
	{
		return Owner;
	}
	if (P.Slot >= 0 && S.Slots[P.Slot].Tag == P.ClubSeat)
	{
		const TObjectPtr<AActor>* Seat = ClubActors.Find(UTF8_TO_TCHAR(P.ClubSeat.c_str()));
		if (Seat && *Seat && !(*Seat)->IsHidden())
		{
			return *Seat;
		}
	}
	if (Id < Bodies.Num() && Bodies[Id] && !Bodies[Id]->IsHidden())
	{
		return Bodies[Id];
	}
	return nullptr;
}

bool UPeopleLifeSubsystem::Order(int32 Id, const FString& Activity, const FString& PlaceId)
{
	return Sim && Sim->Order(Id, TCHAR_TO_UTF8(*Activity), TCHAR_TO_UTF8(*PlaceId));
}

bool UPeopleLifeSubsystem::OrderNear(int32 Id, const FString& Activity, const FString& PlaceId, const FVector& Near)
{
	const LyudPeople::V3 At = LyudSimUnits::FromUE<LyudPeople::V3>(Near);
	return Sim && Sim->Order(Id, TCHAR_TO_UTF8(*Activity), TCHAR_TO_UTF8(*PlaceId), &At);
}

bool UPeopleLifeSubsystem::SitBeside(int32 Id, const FVector& Where, float MaxCm, float Minutes)
{
	return Sim && Sim->OrderBeside(Id, LyudSimUnits::FromUE<LyudPeople::V3>(Where), MaxCm * 0.01f, Minutes);
}

bool UPeopleLifeSubsystem::SetHome(const FString& Household, const FString& FlatId)
{
	if (!Sim || !Sim->SetHome(TCHAR_TO_UTF8(*Household), TCHAR_TO_UTF8(*FlatId)))
	{
		return false;
	}
	Sim->AssignHomes();     // beds in the new flat
	SyncMemory(true);
	return true;
}

TMap<FString, FString> UPeopleLifeSubsystem::Flats() const
{
	TMap<FString, FString> Out;
	if (!Sim)
	{
		return Out;
	}
	for (const LP::FPlace& P : Sim->Places)
	{
		if (P.Kind != "flat")
		{
			continue;
		}
		FString Who;
		for (const int Id : P.Residents)
		{
			Who += (Who.IsEmpty() ? TEXT("") : TEXT(",")) + FString(UTF8_TO_TCHAR(Sim->People[Id].Key.c_str()));
		}
		Out.Add(UTF8_TO_TCHAR(P.Id.c_str()), Who);
	}
	return Out;
}

FString UPeopleLifeSubsystem::OverlapReport(float MinCm) const
{
	if (!Sim)
	{
		return TEXT("not running");
	}
	const LP::FWorld& S = *Sim;
	TArray<TPair<FVector, int32>> On;
	for (int32 Id = 0; Id < Bodies.Num() && Id < (int32)S.People.size(); Id++)
	{
		const ANpcBody* B = Bodies[Id].Get();
		const LP::FPerson& P = S.People[(size_t)Id];
		if (B && !B->IsHidden() && !P.bIndoors && (P.Pose == LP::EPose::Stand || P.Pose == LP::EPose::Look || P.Pose == LP::EPose::Talk
			|| P.Pose == LP::EPose::Walk) && P.State != LP::EState::Settling && P.State != LP::EState::Leaving)
		{
			On.Emplace(B->GetActorLocation(), Id);
		}
	}
	int32 Close = 0;
	float Nearest = FLT_MAX;
	int32 NearA = -1, NearB = -1;
	for (int32 I = 0; I < On.Num(); I++)
	{
		for (int32 J = I + 1; J < On.Num(); J++)
		{
			if (FMath::Abs(On[I].Key.Z - On[J].Key.Z) > 120.0)
			{
				continue;
			}
			const float D = (float)FVector::Dist2D(On[I].Key, On[J].Key);
			Close += D < MinCm ? 1 : 0;
			if (D < Nearest)
			{
				Nearest = D;
				NearA = On[I].Value;
				NearB = On[J].Value;
			}
		}
	}
	return FString::Printf(TEXT("separate %d: %d drawn on their feet out of doors, %d pairs nearer than %.0f cm; nearest %.0f cm (%hs and %hs)"),
		CVarPeopleSeparate.GetValueOnGameThread(), On.Num(), Close, MinCm, Nearest == FLT_MAX ? -1.f : Nearest,
		NearA >= 0 ? S.People[(size_t)NearA].Key.c_str() : "-", NearB >= 0 ? S.People[(size_t)NearB].Key.c_str() : "-");
}

FString UPeopleLifeSubsystem::Report() const
{
	return Sim ? FString(UTF8_TO_TCHAR(Sim->Report().c_str())) : FString(TEXT("the people's life is not running"));
}

FString UPeopleLifeSubsystem::Describe(int32 Id) const
{
	return Sim ? FString(UTF8_TO_TCHAR(Sim->Describe(Id).c_str())) + TEXT(" || ") + UTF8_TO_TCHAR(Sim->Scores(Id).c_str()) : FString();
}

// --- manners ------------------------------------------------------------------------------------------

void UPeopleLifeSubsystem::LoadManners()
{
	Manners.Reset();
	ChessAct = Sim ? Sim->FindActivity("chess_bench") : -1;
	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("PeopleData/manners.json");
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("PeopleLife: no %s: people without manners"), *Path);
		return;
	}
	TPimplPtr<LP::FManners> M = MakePimpl<LP::FManners>();
	const FTCHARToUTF8 Utf8(*Text);
	if (!M->Load(std::string(Utf8.Get(), Utf8.Length())))
	{
		UE_LOG(LogTemp, Warning, TEXT("PeopleLife: manners.json: %s"), UTF8_TO_TCHAR(M->LastError.c_str()));
		return;
	}
	for (const std::string& Warn : M->Warnings)
	{
		UE_LOG(LogTemp, Warning, TEXT("PeopleLife: manners.json: %s"), UTF8_TO_TCHAR(Warn.c_str()));
	}
	M->Bind(*Sim);
	M->ApplyLikes(*Sim);
	// a manner with something in the hands waits for that thing's mesh (/Game/Characters/Humans/Props/SM_Prop_<name>,
	// blender/humans/props.py): loaded in the background, missing ones are simply never picked
	M->PropsReady = 1ull;
	Manners = MoveTemp(M);
	MannerClock = 0.f;
	MorselRestUntil.Reset();
	CrumbsAt.Reset();       // (times of the manners' clock, which starts over here: kept, nobody threw crumbs till it caught up)
	NoticeTimer = PassingTimer = 0.f;
	PropMeshes.Reset();
	PropMeshes.SetNum((int32)LP::EProp::Num);
	TArray<FSoftObjectPath> Paths;
	auto Want = [&Paths](const FString& Name)
	{
		const FString Package = TEXT("/Game/Characters/Humans/Props/SM_Prop_") + Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			Paths.Add(FSoftObjectPath(Package + TEXT(".SM_Prop_") + Name));
		}
	};
	for (int32 I = 1; I < (int32)LP::EProp::Num; I++)
	{
		Want(UTF8_TO_TCHAR(LP::PropName((LP::EProp)I)));
	}
	Want(TEXT("easel"));
	Want(TEXT("bucket"));
	Want(TEXT("chess"));
	// the spoon of the life's Eat clip (the meal's own, Food/LyudBite)
	if (FPackageName::DoesPackageExist(TEXT("/Game/Food/Meshes/SM_Spoon")))
	{
		Paths.Add(FSoftObjectPath(TEXT("/Game/Food/Meshes/SM_Spoon.SM_Spoon")));
	}
	if (Paths.Num() == 0)
	{
		return;
	}
	PropLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this]()
	{
		if (!Manners)
		{
			return;
		}
		int32 Got = 0;
		for (int32 I = 1; I < (int32)LP::EProp::Num && I < PropMeshes.Num(); I++)
		{
			const FString Name = UTF8_TO_TCHAR(LP::PropName((LP::EProp)I));
			PropMeshes[I] = FindObject<UStaticMesh>(nullptr, *(TEXT("/Game/Characters/Humans/Props/SM_Prop_") + Name + TEXT(".SM_Prop_") + Name));
			if (PropMeshes[I])
			{
				Manners->PropsReady |= 1ull << I;
				Got++;
			}
		}
		EaselMesh = FindObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_easel.SM_Prop_easel"));
		BucketMesh = FindObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_bucket.SM_Prop_bucket"));
		ChessMesh = FindObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_chess.SM_Prop_chess"));
		SpoonMesh = FindObject<UStaticMesh>(nullptr, TEXT("/Game/Food/Meshes/SM_Spoon.SM_Spoon"));
		UE_LOG(LogTemp, Display, TEXT("PeopleLife: %d of %d manner props"), Got, (int32)LP::EProp::Num - 1);
	}));
}

float UPeopleLifeSubsystem::PresentChess(const LP::FPerson& P, ANpcBody* Body, const FVector& At, float SeatH, float Yaw)
{
	// chess on a bench (docs/town_life.md "The days"): the plan's two friends sit on neighbouring seats; the board lies on
	// the seat between them, given to the body of the one with the lower id (to the other when that one is not drawn),
	// White toward whoever holds it; both turn a little to the board. Somebody playing alone has it beside them.
	const LP::FWorld& S = *Sim;
	if (ChessAct < 0 || P.Activity != ChessAct || P.State != LP::EState::Doing || P.Pose != LP::EPose::Sit)
	{
		Body->SetPutDown(nullptr, FVector::ZeroVector, FRotator::ZeroRotator);
		return Yaw;
	}
	// (the seat's own facing: Yaw may be turned to something they noticed)
	const FVector Fwd = FRotator(0.f, P.Yaw, 0.f).Vector();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd);        // the bench's way, to the sitter's right
	FVector Across = Side;
	FVector Mid = At + Side * 42.f;
	bool bMine = true;
	const LP::FPerson* O = P.PlanWith >= 0 && P.PlanWith < (int32)S.People.size() ? &S.People[(size_t)P.PlanWith] : nullptr;
	if (O && O->Activity == ChessAct && O->State == LP::EState::Doing && O->Place == P.Place)
	{
		FVector Other = LyudSimUnits::ToUE(O->Pos);
		Other.Z = At.Z;
		const FVector Way = Other - At;
		if (Way.SizeSquared2D() < FMath::Square(170.f))
		{
			const bool bOtherOut = S.InsideShell(*O) || O->bExternal || (O->bTown && (O->Id >= TownAllowed.Num() || !TownAllowed[O->Id]));
			bMine = P.Id < O->Id || bOtherOut;
			Mid = (At + Other) * 0.5;
			Across = (P.Id < O->Id ? Way : -Way).GetSafeNormal2D();
		}
	}
	if (bMine && ChessMesh)
	{
		Body->SetPutDown(ChessMesh, FVector(Mid.X, Mid.Y, At.Z + SeatH), FRotationMatrix::MakeFromXZ(Across, FVector::UpVector).Rotator());
	}
	else
	{
		Body->SetPutDown(nullptr, FVector::ZeroVector, FRotator::ZeroRotator);
	}
	// turned some 20 degrees toward the board (no more: the bench's back is behind them)
	const FVector ToBoard = Mid - At;
	const float Turn = FVector::DotProduct(ToBoard, Side) >= 0.f ? 20.f : -20.f;
	return ToBoard.SizeSquared2D() > 1.f ? Yaw + Turn : Yaw;
}

void UPeopleLifeSubsystem::UpdateManners(float DeltaTime)
{
	LP::FManners* Mn = Manners.Get();
	if (!Mn || ShownIds.Num() == 0)
	{
		return;
	}
	LP::FMannerNow MNow;
	MNow.Clock = MannerClock;
	MNow.Rain = Sim->Rain;
	MNow.TempC = Sim->TempC;
	// a few times a second: what each of them notices of the player (a glance; now and then a word: ULyudTownTalkSubsystem
	// hears hero_runs, hero_close, hero_lamp through OnPersonEvent)
	NoticeTimer -= DeltaTime;
	if (NoticeTimer <= 0.f)
	{
		NoticeTimer = 0.25f;
		UWorld* World = GetWorld();
		LP::FHeroNow Hero;
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			// (a bird the player flies is not the boy: nobody minds it as they mind him)
			Hero.bThere = !Pawn->IsHidden() && Pawn->IsA<AHeroCharacter>();
			FVector Feet = Pawn->GetActorLocation();
			if (const ACharacter* Ch = Cast<ACharacter>(Pawn))
			{
				Feet.Z -= Ch->GetSimpleCollisionHalfHeight();
				Hero.bCrouch = Ch->bIsCrouched;
			}
			Hero.Pos = LyudSimUnits::FromUE<LyudPeople::V3>(Feet);
			Hero.Vel = LyudSimUnits::FromUE<LyudPeople::V3>(Pawn->GetVelocity());
			const ULyudGameScreen* Screen = ULyudGameScreen::Get(World);
			Hero.bLamp = Screen && Screen->IsHeadLampOn();
			const UHeroBikeComponent* HeroBike = Pawn->FindComponentByClass<UHeroBikeComponent>();
			Hero.bBike = HeroBike && HeroBike->IsOnBike();
			const ULyudFishing* Fishing = ULyudFishing::Get(World);
			Hero.bFishing = Fishing && Fishing->IsLineOut();
			const ULyudSwimComponent* Swim = ULyudSwimComponent::Get(World);
			Hero.bSwim = Swim && Swim->IsSwimming();
			const AHeroCharacter* HeroCh = Cast<AHeroCharacter>(Pawn);
			Hero.bSeated = HeroCh && HeroCh->IsSeated();
		}
		for (const int32 Id : ShownIds)
		{
			Mn->Notice(*Sim, Id, MNow, Hero);
			const LP::ENoticeEvent E = Mn->TakeEvent(Id);
			if (E != LP::ENoticeEvent::None)
			{
				OnPersonEvent.Broadcast(Id, FName(LP::NoticeEventName(E)), -1);
			}
		}
	}
	// the thunder of a strike has come: a start, shoulders up
	if (ThunderAt >= 0.f && MannerClock >= ThunderAt)
	{
		ThunderAt = -1.f;
		bool bSaid = false;
		for (const int32 Id : ShownIds)
		{
			const LP::FPerson& P = Sim->People[Id];
			if (P.bIndoors || Id < 0 || Id >= (int32)Mn->Personas.size())
			{
				continue;
			}
			const float Chance = (0.2f + 0.6f * ThunderNear) * (0.5f + Mn->Personas[Id].Nerve) * (P.Age < 12 ? 1.5f : 1.f);
			if (FMath::FRand() < Chance && Mn->React(Id, LP::EManner::HugSelf, MannerClock, FMath::FRandRange(1.2f, 2.4f)) && !bSaid)
			{
				bSaid = true;
				static const FName ThunderName(TEXT("thunder"));
				OnPersonEvent.Broadcast(Id, ThunderName, -1);
			}
		}
	}
	// and each other as they pass: a glance, a wave between friends
	PassingTimer -= DeltaTime;
	if (PassingTimer <= 0.f)
	{
		PassingTimer = 0.5f;
		Mn->Passing(*Sim, ShownIds.GetData(), ShownIds.Num(), MNow);
	}
}

FName UPeopleLifeSubsystem::GetManner(int32 Id) const
{
	const LP::FMannerState* St = Manners ? Manners->StateOf(Id) : nullptr;
	return St && St->Cur != LP::EManner::None ? FName(LP::MannerName(St->Cur)) : NAME_None;
}

float UPeopleLifeSubsystem::GetTrait(int32 Id, FName Trait) const
{
	const LP::FPersona* Who = Manners ? Manners->PersonaOf(Id) : nullptr;
	return Who ? LP::PersonaTrait(*Who, TCHAR_TO_UTF8(*Trait.ToString())) : 0.5f;
}

void UPeopleLifeSubsystem::OnThunder(FVector Location, float DistanceFromViewM)
{
	// (one clap at a time: a nearer strike before the first is heard takes its place)
	if (DistanceFromViewM < 4000.f && (ThunderAt < 0.f || 1.f - DistanceFromViewM / 4000.f > ThunderNear))
	{
		ThunderNear = 1.f - DistanceFromViewM / 4000.f;
		ThunderAt = MannerClock + FMath::Min(DistanceFromViewM / 340.f, 12.f);
	}
}

void UPeopleLifeSubsystem::SetSkyShow(FName What, float Strength, float Seconds, const FVector& At)
{
	TimedShowWhat = What;
	TimedShowAt = At;
	TimedShow = FMath::Clamp(Strength, 0.f, 1.f);
	TimedShowUntil = MannerClock + Seconds;
	SkyShowTimer = 0.f;
}

void UPeopleLifeSubsystem::RefreshCircleFire(const FVector& Cam)
{
	// a circle whose meeting turns its people to the middle of a bonfire place ("face": "place" in activities.json, the
	// guitar's evenings) has a fire there: lit once two of them stand by it, fed while they do, dying down a quarter of
	// an hour after the last one has gone (docs/town_pursuits.md)
	UWorld* World = GetWorld();
	if (!Sim || !World)
	{
		return;
	}
	for (const LP::FWorld::FCircle& C : Sim->Circles)
	{
		int32 There = 0, Place = -1;
		for (const int M : C.People)
		{
			if (M < 0 || M >= (int)Sim->People.size())
			{
				continue;
			}
			const LP::FPerson& P = Sim->People[(size_t)M];
			if (P.State == LP::EState::Doing && P.Activity >= 0 && P.Activity == P.CircleAct && P.Place >= 0 && P.Place == P.CirclePlace
				&& Sim->Activities[(size_t)P.Activity].bFacePlace && Sim->Places[(size_t)P.Place].Kind == "bonfire")
			{
				There++;
				Place = P.Place;
			}
		}
		if (There < 2)
		{
			continue;
		}
		const LP::V3& Mid = Sim->Places[(size_t)Place].Portal;
		const FVector At(Mid.X * 100.f, Mid.Y * 100.f, Mid.Z * 100.f);
		if (FVector::DistSquared2D(At, Cam) > FMath::Square(60000.0))
		{
			return;
		}
		const double Until = ALyudBonfire::NowCal(World) + 900.0;
		if (!CircleFire.IsValid())
		{
			// a holiday's own bonfire on the place serves as well
			for (TActorIterator<ALyudBonfire> It(World); It; ++It)
			{
				if (FVector::DistSquared2D(It->GetActorLocation(), At) < FMath::Square(800.0))
				{
					CircleFire = *It;
					break;
				}
			}
			if (!CircleFire.IsValid())
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Params.ObjectFlags |= RF_Transient;
				if (ALyudBonfire* Fire = World->SpawnActor<ALyudBonfire>(At, FRotator::ZeroRotator, Params))
				{
					Fire->Setup(At, false, Until);
					CircleFire = Fire;
				}
			}
		}
		if (ALyudBonfire* Fire = CircleFire.Get())
		{
			Fire->KeepUntil(Until);
		}
		return;
	}
}

void UPeopleLifeSubsystem::RefreshSeaSights(const FVector& Cam)
{
	// (once a second, from lists that are there already: no actor search; a few dozen points at most)
	SeaSights.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (const UBirdLifeSubsystem* Birds = World->GetSubsystem<UBirdLifeSubsystem>())
	{
		// the birds in the air or on the water round the camera (the perched ones sit on the town's own things: the
		// people round them see them anyway); the nearest twelve
		const TArray<int32> Near = Birds->FindBirdsNear(Cam, 9000.f);
		FBirdLifeInfo Info;
		for (int32 K = 0, Took = 0; K < Near.Num() && Took < 12; K++)
		{
			if (Birds->GetBird(Near[K], Info) && Info.Activity != EBirdActivity::Perch)
			{
				SeaSights.Add(Info.Location);
				Took++;
			}
		}
	}
	if (const ULyudSailing* Sail = ULyudSailing::Get(World))
	{
		for (const ALyudDinghy* D : Sail->GetDinghies())
		{
			if (D && !D->IsHidden() && FVector::DistSquared2D(D->GetActorLocation(), Cam) < 25000.f * 25000.f)
			{
				SeaSights.Add(D->GetActorLocation() + FVector(0.f, 0.f, 120.f));
			}
		}
		if (const ALyudSailLaunch* L = Sail->GetLaunch(); L && !L->IsHidden())
		{
			SeaSights.Add(L->GetActorLocation() + FVector(0.f, 0.f, 120.f));
		}
	}
	if (const ULyudCruiseScenery* Cruise = ULyudCruiseScenery::Get(World))
	{
		if (const ALyudMotorShip* Ship = Cruise->GetMotorShip(); Ship && !Ship->IsHidden())
		{
			SeaSights.Add(Ship->GetActorLocation() + FVector(0.f, 0.f, 600.f));
		}
	}
}

void UPeopleLifeSubsystem::RefreshMorsels(const FVector& Cam)
{
	// an ice cream eaten outdoors near the player is food a herring gull may snatch (the bird habit gull_snatch,
	// docs/bird_habits.md): offered while it is in the hand, taken back when it is finished or the eater goes out of reach
	UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this);
	if (!Birds || !Sim || !Manners)
	{
		return;
	}
	// (and a meal eaten at an outdoor table or bench, and an angler's catch lying by the feet on the pier or the shore;
	// one who lost theirs to a gull offers nothing more for a few minutes: a meal or a bucket of fish is still there)
	constexpr int32 MorselBase = 0x50450000;
	TSet<int32> Now;
	for (const LP::FPerson& P : Sim->People)
	{
		const LP::FMannerState* St = Manners->StateOf(P.Id);
		ANpcBody* Body = P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr;
		if (!St || P.bIndoors || !Body || Body->IsHidden())
		{
			continue;
		}
		const bool bIceCream = St->Cur == LP::EManner::IceCream;
		const bool bCatch = St->Cur == LP::EManner::Fish;
		if (!bIceCream && !bCatch && P.Pose != LP::EPose::Eat)
		{
			continue;
		}
		if (const float* Rest = MorselRestUntil.Find(P.Id); Rest && MannerClock < *Rest)
		{
			continue;
		}
		const FVector Hand = bCatch ? Body->GetActorLocation() + Body->GetActorRightVector() * 50.f + FVector(0.f, 0.f, 5.f)
			: Body->GetActorLocation() + FVector(0.f, 0.f, 40.f);
		if (FVector::DistSquared(Hand, Cam) > FMath::Square(6000.f))
		{
			continue;
		}
		Now.Add(P.Id);
		Birds->AddMorsel(MorselBase + P.Id, Hand, bCatch);
	}
	// whoever feeds the birds from a bench near the player (the life's feed_birds, with bread bought for it: docs/town_pursuits.md)
	// really feeds them: a pinch of crumbs on the ground before them every minute, and the birds round
	// about that like it come down to it (a pile as the hero's thrown handful is, a fifth of one)
	static const FName CrumbsFeed(TEXT("bird_feed"));
	// The birds' other feeders (docs/town_pursuits.md): seeds for the pigeons on the square, an old one's sunflower seeds,
	// grain for the swans, an angler's scraps for the gulls, lard on a yard's feeder in a frost: each its own feed (the
	// activity's "feed"), and whatever it needs in hand. Somebody else's too: no trust for the player from it.
	if (ActFeeds.Num() != (int32)Sim->Activities.size())
	{
		ActFeeds.SetNum((int32)Sim->Activities.size());
		for (int32 I = 0; I < ActFeeds.Num(); I++)
		{
			const std::string& Feed = Sim->Activities[(size_t)I].Feed;
			ActFeeds[I] = Feed.empty() ? NAME_None : FName(UTF8_TO_TCHAR(Feed.c_str()));
		}
	}
	const int32 BreadThing = Sim->ThingId("bread");
	for (const LP::FPerson& P : Sim->People)
	{
		if (P.bIndoors || P.State != LP::EState::Doing || P.Activity < 0 || P.Activity >= ActFeeds.Num())
		{
			continue;
		}
		const FName ActFeed = ActFeeds[P.Activity];
		const LP::FActivity& A = Sim->Activities[(size_t)P.Activity];
		const LP::FMannerState* St = nullptr;
		if (ActFeed.IsNone())
		{
			// crumbs from the bench (feed_birds, or a feeder's habit on a bench): the manner, and bread in the pocket
			St = Manners->StateOf(P.Id);
			if (!St || St->Cur != LP::EManner::FeedBirds || !Sim->HasThing(P, BreadThing))
			{
				continue;
			}
		}
		else if ((A.NeedsThing >= 0 && !Sim->HasThing(P, A.NeedsThing)) || P.Speed > 0.05f)
		{
			continue;
		}
		ANpcBody* Body = P.Id < Bodies.Num() ? Bodies[P.Id].Get() : nullptr;
		if (!Body || Body->IsHidden())
		{
			continue;
		}
		const FVector At = Body->GetActorLocation();
		if (FVector::DistSquared(At, Cam) > FMath::Square(6000.f))
		{
			continue;
		}
		float& Last = CrumbsAt.FindOrAdd(P.Id, -1e9f);
		if (MannerClock - Last < 60.f)
		{
			continue;
		}
		Last = MannerClock;
		const FVector Ahead = Body->GetActorForwardVector().GetSafeNormal2D();
		Birds->AddFeedPile(FVector(At.X + Ahead.X * 140.f, At.Y + Ahead.Y * 140.f, P.Pos.Z * 100.f + 2.f), ActFeed.IsNone() ? CrumbsFeed : ActFeed,
			0.2f, true);
	}
	// (a snatch not yet answered here: the birds keep the last snatched id until the next snatch, and taken as news on every
	// pass it kept that person's ice cream off the gulls' list for good and a second snatch from them went unseen)
	const int32 SnatchSerial = Birds->SnatchSerial();
	const int32 Snatched = SnatchSerial != MorselSerialSeen ? Birds->LastSnatched() - MorselBase : -1;
	MorselSerialSeen = SnatchSerial;
	for (const int32 Id : MorselPeople)
	{
		if (!Now.Contains(Id) || Id == Snatched)
		{
			Birds->RemoveMorsel(MorselBase + Id);
			Now.Remove(Id);
		}
	}
	if (Snatched >= 0 && MorselPeople.Contains(Snatched))
	{
		// the gull got it: the ice cream is gone from the hand (a bite of the meal, a fish from the bucket: they go on)
		UE_LOG(LogTemp, Display, TEXT("PEOPLE gull snatched the morsel of person %d"), Snatched);
		if (Snatched < (int32)Manners->States.size() && Manners->States[Snatched].Cur == LP::EManner::IceCream)
		{
			Manners->States[Snatched].Until = MannerClock;
		}
		MorselRestUntil.Add(Snatched, MannerClock + 240.f);
	}
	MorselPeople = MoveTemp(Now);
}

void UPeopleLifeSubsystem::RefreshSkyShow(float Cloud, bool bSunUp)
{
	static const FName Aurora(TEXT("aurora")), Rainbow(TEXT("rainbow"));
	FName What;
	float Much = 0.f;
	if (!RareSky.IsValid() && --RareSkySeek < 0)
	{
		RareSkySeek = 5;
		TActorIterator<ALyudRareSky> It(GetWorld());
		RareSky = It ? *It : nullptr;
	}
	if (!ShowSky.IsValid() && --ShowSkySeek < 0)
	{
		ShowSkySeek = 5;
		TActorIterator<ALyudSky> SkyIt(GetWorld());
		ShowSky = SkyIt ? *SkyIt : nullptr;
	}
	if (const ALyudRareSky* Rare = RareSky.Get())
	{
		const FLyudRareSkyNow Now = Rare->GetNow();
		// the northern lights through the gaps in the clouds, by night
		const float Lights = bSunUp ? 0.f : Now.Aurora * FMath::Clamp(1.5f - 2.f * Cloud, 0.f, 1.f);
		if (Lights > 0.2f)
		{
			What = Aurora;
			Much = FMath::Min(1.f, 0.4f + Lights);
		}
		else if (bSunUp && Now.Rainbow > 0.3f)
		{
			What = Rainbow;
			Much = FMath::Min(1.f, 0.3f + Now.Rainbow);
		}
	}
	if (What != SkyShowWhat || What.IsNone())
	{
		SkyShowSince = MannerClock;
	}
	if (!What.IsNone())
	{
		// a wonder for the first minutes; then people go back to what they were doing and only look up now and then
		Much *= FMath::GetMappedRangeValueClamped(FVector2f(150.f, 420.f), FVector2f(1.f, 0.3f), MannerClock - SkyShowSince);
	}
	// what somebody set (the fireworks) is the louder of the two while it lasts
	if (MannerClock < TimedShowUntil && TimedShow >= Much)
	{
		// (SkyShowSince is left alone: the lights are no newer for a rocket going up)
		SkyShowWhat = TimedShowWhat;
		SkyShow = TimedShow;
		SkyShowAt = TimedShowAt;
		SkyShowDir = FVector::ZeroVector;
		return;
	}
	SkyShowWhat = What;
	SkyShow = Much;
	// where to look: the northern lights stand over the magnetic north (the bearing ALyudRareSky draws the oval round, 344
	// degrees, not true north), a rainbow opposite the sun (horizontal; zero: anywhere)
	const ALyudSky* SkyNow = ShowSky.Get();
	SkyShowAt = FVector::ZeroVector;
	SkyShowDir = FVector::ZeroVector;
	if (SkyNow && What == Aurora)
	{
		SkyShowDir = SkyNow->BearingDirection(LyudRareSky::FSite().PoleBearingDeg).GetSafeNormal2D();
	}
	else if (SkyNow && What == Rainbow)
	{
		SkyShowDir = (-SkyNow->SunDirection()).GetSafeNormal2D();
	}
}

bool UPeopleLifeSubsystem::ReactManner(int32 Id, FName Manner, float Seconds)
{
	if (!Manners || !Bodies.IsValidIndex(Id) || !Bodies[Id] || Bodies[Id]->IsHidden())
	{
		return false;
	}
	const LP::EManner M = LP::MannerFromName(TCHAR_TO_UTF8(*Manner.ToString()));
	return M != LP::EManner::Num && Manners->React(Id, M, MannerClock, Seconds);
}

int32 UPeopleLifeSubsystem::GetMet(int32 Id) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return 0;
	}
	const int32* N = MetHero.Find(UTF8_TO_TCHAR(Sim->People[Id].Key.c_str()));
	return N ? *N : 0;
}

void UPeopleLifeSubsystem::NoteMet(int32 Id)
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->People.size())
	{
		return;
	}
	const int32 Day = Sim->DayIndex();      // the calendar's day (Time counts from the start date's 16:00, not from midnight)
	const FString Key = UTF8_TO_TCHAR(Sim->People[Id].Key.c_str());
	int32& Last = MetDay.FindOrAdd(Key, MIN_int32);
	if (Last != Day)
	{
		Last = Day;
		MetHero.FindOrAdd(Key)++;
	}
}

void UPeopleLifeSubsystem::ForceManner(FName Manner)
{
	if (Manners)
	{
		Manners->Forced = Manner.IsNone() ? LP::EManner::Num : LP::MannerFromName(TCHAR_TO_UTF8(*Manner.ToString()));
	}
}

// --- a body -------------------------------------------------------------------------------------------

namespace
{
	/** The clip and bone names a body asks for as it is driven, made once. An FName made from text hashes it and looks it up in
	 *  the engine's name table; Drive asked for several of them every frame for every body drawn (a stand alone made four, a
	 *  talk six). */
	struct FNpcNames
	{
		const FName Walk{ TEXT("Walk") }, Run{ TEXT("Run") }, Push{ TEXT("Push") }, SitDown{ TEXT("SitDown") }, StandUp{ TEXT("StandUp") },
			LieDown{ TEXT("LieDown") }, GetUp{ TEXT("GetUp") }, Talk{ TEXT("Talk") }, Nod{ TEXT("Nod") }, FoldArms{ TEXT("FoldArms") },
			Look{ TEXT("Look") }, StandIdle{ TEXT("StandIdle") }, Sit{ TEXT("Sit") }, SitIdle{ TEXT("SitIdle") }, SitTalk{ TEXT("SitTalk") },
			Computer{ TEXT("Computer") }, Stand{ TEXT("Stand") }, Eat{ TEXT("Eat") }, Read{ TEXT("Read") }, Sleep{ TEXT("Sleep") },
			HandL{ TEXT("hand_l") }, HandR{ TEXT("hand_r") }, Head{ TEXT("head") };
	};

	const FNpcNames& NpcNames()
	{
		static const FNpcNames Names;
		return Names;
	}
}

ANpcBody::ANpcBody()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// clips cross-fade (ULyudBodyAnimInstance) instead of popping from one to the next
	Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Mesh->SetAnimInstanceClass(ULyudBodyAnimInstance::StaticClass());
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// outdoors the sun lights channel 1 (ALyudSky), indoors the lamps channel 0
	Mesh->LightingChannels.bChannel0 = true;
	Mesh->LightingChannels.bChannel1 = true;
	Mesh->bCastDynamicShadow = true;
	Blanket = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Blanket"));
	Blanket->SetupAttachment(Mesh);
	Blanket->SetUsingAbsoluteLocation(true);
	Blanket->SetUsingAbsoluteRotation(true);
	Blanket->SetUsingAbsoluteScale(true);
	Blanket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blanket->SetVisibility(false);
	Blanket->LightingChannels.bChannel0 = true;
	Blanket->LightingChannels.bChannel1 = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto Part = [this](UStaticMeshComponent*& Out, const TCHAR* Name, UStaticMesh* M)
	{
		Out = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Out->SetupAttachment(Mesh);
		Out->SetUsingAbsoluteLocation(true);
		Out->SetUsingAbsoluteRotation(true);
		Out->SetUsingAbsoluteScale(true);
		Out->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Out->SetVisibility(false);
		Out->SetReceivesDecals(false);
		// moved every frame while shovelling: out of the distance fields and Lumen (perf checklist)
		Out->bAffectDistanceFieldLighting = false;
		Out->bAffectDynamicIndirectLighting = false;
		Out->LightingChannels.bChannel0 = true;
		Out->LightingChannels.bChannel1 = true;
		if (M)
		{
			Out->SetStaticMesh(M);
		}
	};
	UStaticMeshComponent* C = nullptr;
	Part(C, TEXT("PusherBlade"), CubeMesh.Object);
	PusherBlade = C;
	Part(C, TEXT("PusherPole"), CylMesh.Object);
	PusherPole = C;
	Part(C, TEXT("PusherBar"), CylMesh.Object);
	PusherBar = C;
	// the pole and the bar ride on the left hand's socket (PlacePusher): placed in the world from the last pose's hands
	// the bar trailed the fingers by a frame of the push; their size stays absolute (set as lengths each frame)
	PusherPole->SetUsingAbsoluteLocation(false);
	PusherPole->SetUsingAbsoluteRotation(false);
	PusherBar->SetUsingAbsoluteLocation(false);
	PusherBar->SetUsingAbsoluteRotation(false);
	Part(C, TEXT("MannerProp"), nullptr);
	MannerProp = C;
	// rides on the hand's socket (PlaceMannerProp): placed from the last pose's bones in the world it trailed the hand by a
	// frame of the gesture (a cup coming up to the lips was a frame behind the fingers); its size stays its own
	MannerProp->SetUsingAbsoluteLocation(false);
	MannerProp->SetUsingAbsoluteRotation(false);
	Part(C, TEXT("MannerStand"), nullptr);
	MannerStand = C;
	Part(C, TEXT("PoseProp"), nullptr);
	PoseProp = C;
	// on a hand's socket (PlacePoseProp), its size its own
	PoseProp->SetUsingAbsoluteLocation(false);
	PoseProp->SetUsingAbsoluteRotation(false);
	// their own size is the base the fade scales from (FadeProp)
	MannerPropBase = MannerProp->GetRelativeScale3D();
	PosePropBase = PoseProp->GetRelativeScale3D();
	Part(C, TEXT("PutDown"), nullptr);
	PutDown = C;
	// Draw distances for what a body carries or sets down, once, here (the engine scales them by r.ViewDistanceScale,
	// Low 0.4): the things in the hands (a book, a cup, a paper) and the chess board on the bench are a few pixels past
	// 60 m (24 m on Low); the snow pusher and a painter's easel are street-prop sized, 150 m (60 m on Low); the blanket over
	// a sleeper is in a bedroom, so it takes the interior 80 m (32 m on Low). The body itself keeps none.
	MannerProp->SetCullDistance(6000.f);
	PutDown->SetCullDistance(6000.f);
	MannerStand->SetCullDistance(15000.f);
	PusherBlade->SetCullDistance(15000.f);
	PusherPole->SetCullDistance(15000.f);
	PusherBar->SetCullDistance(15000.f);
	Blanket->SetCullDistance(8000.f);
}

void ANpcBody::ApplyShadowNear(bool bNear)
{
	// the body, and every primitive on its mesh: what the body systems put in the hands or by them (the hand prop, the
	// easel, the chess board, the pusher, the blanket, the gamepad, a life jacket...). Only a child that casts is put out,
	// and marked, so only the marked are put back: a child that never cast (the eyeballs) stays so. Changed on a mismatch
	// only: a crossing, or a child made since (a gamepad picked up far off) - otherwise compares, no render-state change
	static const FName Marked(TEXT("LyudShadowFar"));
	bShadowNear = bNear;
	if (Mesh->CastShadow != bNear)
	{
		Mesh->SetCastShadow(bNear);
	}
	for (const TObjectPtr<USceneComponent>& Child : Mesh->GetAttachChildren())
	{
		UPrimitiveComponent* P = Cast<UPrimitiveComponent>(Child.Get());
		if (!P)
		{
			continue;
		}
		if (!bNear)
		{
			if (P->CastShadow)
			{
				P->ComponentTags.AddUnique(Marked);
				P->SetCastShadow(false);
			}
		}
		else if (!P->CastShadow && P->ComponentTags.Contains(Marked))
		{
			P->ComponentTags.RemoveSingleSwap(Marked);
			P->SetCastShadow(true);
		}
	}
}

void ANpcBody::SetActorHiddenInGame(bool bNewHidden)
{
	// shown again (parked, away, out of a train): its shadow decided now, before the scene gets it back, so a body shown
	// far off doesn't cast for the quarter second till ShadeBodies and one shown near casts at once (no hysteresis here)
	if (!bNewHidden && IsHidden() && Mesh)
	{
		// (its pose is worked out afresh at the next Drive: hidden, it worked out none)
		bPoseStale = true;
		bool bNear = true;
		const float Near = LyudPeopleShadowCm();
		const UWorld* World = GetWorld();
		const APlayerController* PC = World && World->IsGameWorld() ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
		if (Near > 0.f && PC)
		{
			FVector Cam;
			FRotator CamRot;
			PC->GetPlayerViewPoint(Cam, CamRot);
			bNear = FVector::DistSquared(Cam, Mesh->GetComponentLocation()) < FMath::Square((double)Near);
		}
		ApplyShadowNear(bNear);
	}
	Super::SetActorHiddenInGame(bNewHidden);
}

void ANpcBody::BeginFade(float From)
{
	const float FadeFrom = FMath::Clamp(From, 0.f, 1.f);
	if (FadeFrom >= 1.f && BodyFade >= 1.f && BodyFadeSet >= 1.f)
	{
		return;
	}
	BodyFade = FadeFrom;
	ApplyFade();
}

void ANpcBody::StepFade(float Step)
{
	const float Was = BodyFade;
	BodyFade = FMath::Clamp(BodyFade + Step, 0.f, 1.f);
	if (BodyFade != Was)
	{
		ApplyFade();
	}
}

void ANpcBody::EndFade()
{
	if (BodyFade < 1.f || BodyFadeSet < 1.f)
	{
		BodyFade = 1.f;
		ApplyFade();
	}
}

void ANpcBody::ApplyFade()
{
	// given to the materials on a step of 1/32 or at either end only (a fade of 0.35 s is a dozen sets, not one a frame);
	// UMeshComponent makes a dynamic instance only of the materials that have the parameter (its parameter cache), once,
	// so a body whose materials lack BodyFade gets none and nothing changes for it
	if (BodyFade > 0.f && BodyFade < 1.f && FMath::Abs(BodyFade - BodyFadeSet) < 1.f / 32.f)
	{
		return;
	}
	BodyFadeSet = BodyFade;
	if (Mesh)
	{
		static const FName BodyFadeName(TEXT("BodyFade"));
		Mesh->SetScalarParameterValueOnMaterials(BodyFadeName, BodyFade);
	}
}

void ANpcBody::SetPutDown(UStaticMesh* InMesh, const FVector& Where, const FRotator& Rot)
{
	if (!InMesh)
	{
		if (PutDown->IsVisible())
		{
			PutDown->SetVisibility(false);
		}
		return;
	}
	if (PutDown->GetStaticMesh() != InMesh)
	{
		PutDown->SetStaticMesh(InMesh);
	}
	if (!PutDown->GetComponentLocation().Equals(Where, 0.5) || !PutDown->GetComponentRotation().Equals(Rot, 0.5f))
	{
		PutDown->SetWorldLocationAndRotation(Where, Rot);
	}
	if (!PutDown->IsVisible())
	{
		PutDown->SetVisibility(true);
	}
}

void ANpcBody::SetManner(uint8 InManner, uint8 InProp, float Since, float Left, bool bLeftHanded, UStaticMesh* PropMesh, UStaticMesh* StandMesh)
{
	if (Manner != InManner)
	{
		SurfaceNextAt = -1.f;      // another manner (a new instrument, a new table): its surface traced again
	}
	Manner = InManner;
	MannerPropKind = InProp;
	MannerSince = Since;
	MannerLeft = Left;
	// (a dog's leash in the left fist, ULyudPets: a left-hander's umbrella or phone goes to the right hand, not into the fist
	// with the leash, and the gesture works the right arm)
	bMannerLeft = bLeftHanded && !(Clock < LeashUntil);
	if (MannerProp->GetStaticMesh() != PropMesh)
	{
		MannerProp->SetStaticMesh(PropMesh);
		MannerPropFade = 0.f;                                  // another thing in the hand: it grows in afresh
	}
	if (MannerStand->GetStaticMesh() != StandMesh)
	{
		MannerStand->SetStaticMesh(StandMesh);
		bStandPlaced = false;
	}
}

void ANpcBody::LookAtPoint(const FVector& Where, float Seconds, bool bOverShoulder)
{
	if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
	{
		Anim->SetLookCandidate(Where, true);
		Anim->HoldLookCandidate(Seconds);
		Anim->Attend(Seconds, bOverShoulder);
		bLookGiven = true;
		LookGivenUntil = Clock + Seconds;
	}
}

void ANpcBody::LookAtNothing()
{
	// (a look given for some seconds by somebody else, the kite's owner up at it, a friend's host at the hero, is not
	// taken back by the town's every frame for whoever has no look of their manner's)
	if (bLookGiven && Clock >= LookGivenUntil)
	{
		bLookGiven = false;
		if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
		{
			Anim->ClearLookCandidate();
		}
	}
}

void ANpcBody::ForgetPose()
{
	// (a train rider snaps every frame, so Drive's bSnap can't say this: only a body handed on does)
	Playing = NAME_None;
	Role = NAME_None;
	bPlaced = false;
	bShownValid = false;
	SkateLean = 0.f;
	ChatterUntil = 0.f;
	bPoseFresh = true;
	if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
	{
		Anim->ForgetComputer();
	}
}

bool ANpcBody::DriveManner(EPersonPose Pose, int32 Transit, float Speed)
{
	using LyudPeople::EManner;
	const EManner M = Manner < (uint8)EManner::Num ? (EManner)Manner : EManner::None;
	// the step the hand props fade by (PlaceMannerProp, then Drive's PlacePoseProp)
	PropDt = FMath::Clamp(Clock - PropFadeClock, 0.f, 0.1f);
	PropFadeClock = Clock;
	// SetMannerBeat's, for this Drive only
	const float BeatPhase = MannerBeatPh;
	MannerBeatPh = -1.f;
	const bool bCan = M != EManner::None && Transit == 0 && Pose != EPersonPose::Hidden && Pose != EPersonPose::Sleep && Pose != EPersonPose::Computer
		&& Pose != EPersonPose::Work && Pose != EPersonPose::Shovel && Pose != EPersonPose::Skate && Pose != EPersonPose::Walrus;
	// the yacht school's hold their prop in the right hand (their clips are made so): always, not only once their own clip
	// plays, or a left-handed one's prop jumps from hand to hand as they stop and set off, and the gesture works the other hand
	// (only the sail clips: keep_time and serve, numbered after them, go by the hand as anybody's)
	if (M >= EManner::SailRig && M <= EManner::SailCheer)
	{
		bMannerLeft = false;
	}
	FLyudGesturePose G;
	if (bCan)
	{
		LyudGesture::FBody B;
		B.bSeated = Pose == EPersonPose::Sit || Pose == EPersonPose::Eat || Pose == EPersonPose::Read;
		B.bWalking = Pose == EPersonPose::Walk && Speed > 10.f;
		B.bLeftHanded = bMannerLeft;
		B.Scale = BodyScale;
		B.Seed = Seed;
		// (keep_time with the band's beat told: the seed whose phase, Seed % 1257 hundredths (KeepTime's, over 4 pi), is that beat's)
		if (M == EManner::KeepTime && BeatPhase >= 0.f)
		{
			B.Seed = (uint32)FMath::Clamp(FMath::FloorToInt32(BeatPhase * 100.f), 0, 1256);
		}
		// (the sky show's bearing from where the body faces now: + to its right, as FBody wants)
		B.bSkyDir = bMannerSky && (M == EManner::LookSky || M == EManner::PointSky || M == EManner::Photo);
		B.SkyYaw = B.bSkyDir ? FMath::FindDeltaAngleDegrees(Facing, MannerSkyYaw) : 0.f;
		LyudGesture::Eval(M, MannerSince, MannerLeft, B, G);
		if (B.bSeated && (M == EManner::Piano || M == EManner::Dominoes))
		{
			HandsOnSurface(M == EManner::Piano, G);
		}
	}
	// a hand put out to set something down on the counter (ReachTo): the free hand, over whatever the manner does with it
	// (not with both hands on a prop: a paper, a spade would be left in the air)
	const bool bPropHeld = bCan && MannerProp->GetStaticMesh() != nullptr;
	const LyudGesture::EHold Hold = bPropHeld ? LyudGesture::HoldOf((LyudPeople::EProp)MannerPropKind) : LyudGesture::EHold::Upright;
	const bool bBothHands = bPropHeld && (Hold == LyudGesture::EHold::TwoHands || Hold == LyudGesture::EHold::Shaft || Hold == LyudGesture::EHold::Pointing);
	// (nor with the leash in the left fist and the prop in the right: no free hand)
	const bool bLeashBusy = Clock < LeashUntil && bPropHeld && !bMannerLeft;
	if (Clock < ReachUntil && !bBothHands && !bLeashBusy && Transit == 0 && Pose != EPersonPose::Hidden && Pose != EPersonPose::Sleep && Pose != EPersonPose::Walk
		&& Pose != EPersonPose::Read && Pose != EPersonPose::Eat && Pose != EPersonPose::Computer && Pose != EPersonPose::Work)
	{
		static const FName PelvisName(TEXT("pelvis"));
		const bool bPropRight = bPropHeld && !bMannerLeft;
		const int32 S = bPropRight ? 0 : 1;
		if (Mesh->GetBoneIndex(PelvisName) != INDEX_NONE)
		{
			// mesh space (it faces +Y, its left +X), from the pelvis, a grown-up's cm (the worker scales it back)
			const FTransform C = Mesh->GetComponentTransform();
			const FVector Pelvis = C.InverseTransformPosition(Mesh->GetBoneLocation(PelvisName));
			const FVector At = C.InverseTransformPosition(ReachAt);
			FVector Fd = At - Pelvis;
			Fd.Z = 0.f;
			Fd = Fd.GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
			FLyudArmGoal& A = G.Arm[S];
			A.Weight = 1.f;
			A.Anchor = 0;
			A.Offset = (At - Pelvis) / FMath::Max(G.Scale, 0.3f);      // (the worker multiplies it by G.Scale: 1 with no manner)
			// palm down to set a thing down, palm up and a little in to take one from a hand or hold it out
			A.Fingers = (Fd - FVector(0.f, 0.f, bReachPalmUp ? 0.1f : 0.35f)).GetSafeNormal();
			A.Palm = bReachPalmUp ? FVector(0.f, 0.f, 1.f) : FVector(0.f, 0.f, -1.f);
			// (something in it: the fingers closed round it, a pinch on a ticket's edge)
			A.Curl = Clock < ReachGripUntil ? 0.6f : (bReachPalmUp ? 0.25f : 0.35f);
			G.Fist[S] = 0.f;
		}
	}
	if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
	{
		Anim->SetGesture(G);
	}
	// a clip of the manner's own: standing (a seated one on the chair)
	const bool bClipPose = Pose == EPersonPose::Stand || Pose == EPersonPose::Look || (Pose == EPersonPose::Sit && LyudGesture::ClipSeated(M));
	const FName Own = bCan && bClipPose ? LyudGesture::ClipFor(M) : NAME_None;
	const bool bOwn = !Own.IsNone() && Clip(Own) != nullptr;
	// (a body just handed on still has the last wearer's pose in its bones this frame: the prop waits for the new one)
	PlaceMannerProp(bCan && !bPoseFresh);
	if (bOwn)
	{
		Play(Own, true);
		return true;
	}
	return false;
}

void ANpcBody::HandsOnSurface(bool bPiano, FLyudGesturePose& G)
{
	// the gesture's hands sit at a fixed height from the chest (BodyGestures.cpp: the keys 23 cm under spine_03, a slapped
	// tile 19 cm): a lower piano, a higher stool or a taller body put the fingers through the keys or over them. The top
	// under the main hand's resting goal is traced once a second; the goals are moved up or down onto it (a tile lifted
	// over the table stays lifted: only a sunk one is raised)
	static const FName ChestName(TEXT("spine_03"));
	if (Mesh->GetBoneIndex(ChestName) == INDEX_NONE)
	{
		return;
	}
	const FTransform C = Mesh->GetComponentTransform();
	const float Sc = FMath::Max(G.Scale, 0.3f);
	const FVector Rest = Mesh->GetBoneLocation(ChestName) + C.TransformVector(FVector(0.f, bPiano ? 37.f : 42.f, bPiano ? -23.f : -19.f) * Sc);
	if (Clock >= SurfaceNextAt)
	{
		SurfaceNextAt = Clock + 1.f;
		bSurface = false;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudNpcKeys), false, this);
		FHitResult Hit;
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, Rest + FVector(0.f, 0.f, 18.f), Rest - FVector(0.f, 0.f, 22.f), ECC_Visibility, Q)
			&& Hit.ImpactNormal.Z > 0.7f && !Hit.bStartPenetrating)
		{
			bSurface = true;
			SurfaceZ = (float)Hit.ImpactPoint.Z;
		}
	}
	if (!bSurface)
	{
		return;
	}
	// the palm's middle 3 cm over the top (the fingers curled down onto it)
	float Dz = FMath::Clamp(SurfaceZ + 3.f * Sc - (float)Rest.Z, -10.f, 10.f);
	if (!bPiano)
	{
		Dz = FMath::Max(Dz, 0.f);
	}
	const float DzMesh = (float)C.InverseTransformVector(FVector(0.f, 0.f, Dz)).Z / Sc;
	for (int32 S = 0; S < 2; S++)
	{
		if (G.Arm[S].Weight > 0.f)
		{
			G.Arm[S].Offset.Z += DzMesh;
		}
	}
}

void ANpcBody::PlaceMannerProp(bool bShow)
{
	using LyudGesture::EHold;
	const bool bStand = bShow && MannerStand->GetStaticMesh() != nullptr;
	if (bStand && !bStandPlaced)
	{
		// the easel a step ahead of the painter, its face to them (it stays where it was put while they paint); the
		// cleaner's bucket on the floor at their side, a little ahead
		const FQuat Q = GetActorQuat();
		const bool bBucket = (LyudPeople::EProp)MannerPropKind == LyudPeople::EProp::Mop;
		const FVector Off = bBucket ? Q.GetAxisX() * ((bMannerLeft ? 42.f : -42.f) * BodyScale) + Q.GetAxisY() * (30.f * BodyScale)
			: Q.GetAxisY() * (62.f * BodyScale);
		FVector Foot = GetActorLocation() + Off;
		if (bBucket)
		{
			Foot.Z = Mesh->GetComponentLocation().Z;      // the actor stands at the capsule's middle: the bucket on the floor
		}
		MannerStand->SetWorldLocationAndRotation(Foot, FRotationMatrix::MakeFromXZ(-Q.GetAxisY(), FVector::UpVector).Rotator());
		bStandPlaced = true;
	}
	bStandPlaced &= bStand;
	if (MannerStand->IsVisible() != bStand)
	{
		MannerStand->SetVisibility(bStand);
	}
	using FB = FLyudBodyBones;
	const bool bHand = MannerProp->GetStaticMesh() != nullptr && Bones.Has(Mesh, FB::HandR);
	const bool bProp = bShow && bHand;
	if (!bHand && MannerProp->IsVisible())
	{
		MannerProp->SetVisibility(false);
	}
	// sitting down, standing up, the manner over: shrinks away on the hand's socket (scaled in again when wanted)
	if (!FadeProp(MannerProp, MannerPropFade, MannerPropBase, bProp))
	{
		PlaceTorchLight(false, FVector::ZeroVector, FRotator::ZeroRotator);
		return;
	}
	// the hands as the last pose left them: where each grips (the middle of the palm), which way its fingers run, where
	// its thumb is and what its palm faces (the bones by the indices found once per mesh, not eight names a frame)
	static const FB::EBone HandN[2] = { FB::HandL, FB::HandR }, KnuckleN[2] = { FB::MiddleL, FB::MiddleR },
		ThumbN[2] = { FB::ThumbL, FB::ThumbR }, PinkyN[2] = { FB::PinkyL, FB::PinkyR };
	const float S = BodyScale;
	FVector At[2], Fingers[2], ThumbWay[2], Palm[2];
	for (int32 I = 0; I < 2; I++)
	{
		const FVector H = Bones.Bone(Mesh, HandN[I]);
		Fingers[I] = (Bones.Bone(Mesh, KnuckleN[I]) - H).GetSafeNormal();
		ThumbWay[I] = (Bones.Bone(Mesh, ThumbN[I]) - Bones.Bone(Mesh, PinkyN[I])).GetSafeNormal();
		Palm[I] = FVector::CrossProduct(Fingers[I], ThumbWay[I]).GetSafeNormal() * (I == 1 ? 1.f : -1.f);
		At[I] = H + Fingers[I] * (7.f * S) + Palm[I] * (2.5f * S);
	}
	const int32 M = bMannerLeft ? 0 : 1;
	const FQuat Q = GetActorQuat();
	const FVector Fwd = Q.GetAxisY(), Up = FVector::UpVector;
	FVector Loc = At[M];
	FRotator Rot = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
	switch (LyudGesture::HoldOf((LyudPeople::EProp)MannerPropKind))
	{
	case EHold::Palm:
		Loc = At[M] + Palm[M] * 0.8f;
		Rot = FRotationMatrix::MakeFromXZ(Fingers[M], Palm[M]).Rotator();
		break;
	case EHold::Fingers:
		Loc = At[M] + Fingers[M] * (4.f * S) + ThumbWay[M] * (1.5f * S);
		Rot = FRotationMatrix::MakeFromXZ((ThumbWay[M] * 0.8f + Fingers[M] * 0.6f).GetSafeNormal(), Up).Rotator();
		break;
	case EHold::TwoHands:
	{
		Loc = (At[0] + At[1]) * 0.5;
		const FVector Across = (At[0] - At[1]).GetSafeNormal(UE_SMALL_NUMBER, Q.GetAxisX());
		FVector Face = Bones.Bone(Mesh, FB::Head) + Up * 8.f - Loc;
		if ((LyudPeople::EProp)MannerPropKind == LyudPeople::EProp::Newspaper)
		{
			// a newspaper stands up before the eyes (only tipped back a little), not lying in the hands like a tray
			Face.Z *= 0.3f;
		}
		if ((LyudPeople::EProp)MannerPropKind == LyudPeople::EProp::Guitar)
		{
			// a guitar: its neck from the strumming hand towards the hand on the frets, a little up; the soundboard out
			// from the body (tipped up a little to the player's eyes), the body's back against the belly
			const FVector Neck = (At[1 - M] - At[M]).GetSafeNormal(UE_SMALL_NUMBER, Q.GetAxisX());
			Loc = (At[0] + At[1]) * 0.5 - Fwd * (5.f * S);
			Rot = FRotationMatrix::MakeFromXZ(Neck, (Fwd + Up * 0.25f).GetSafeNormal()).Rotator();
			break;
		}
		Rot = FRotationMatrix::MakeFromXZ(Across, Face).Rotator();
		break;
	}
	case EHold::Pointing:
		if ((LyudPeople::EProp)MannerPropKind == LyudPeople::EProp::Torch)
		{
			// a torch: along the main hand's fingers, tipped down at the floor a few metres ahead
			Rot = FRotationMatrix::MakeFromXZ((Fingers[M] * 0.5f + Fwd * 0.7f - Up * 0.45f).GetSafeNormal(), Up).Rotator();
			break;
		}
	{
		// a rod: from the main hand on through the other one when that hand is on it (the angler's), else up and ahead
		const FVector Ahead = (Fwd * 0.85f + Up * 0.5f).GetSafeNormal();
		const FVector ToOther = At[1 - M] - At[M];
		const float Len = (float)ToOther.Size();
		const FVector Along = Len > 8.f * S && Len < 45.f * S && FVector::DotProduct(ToOther / Len, Ahead) > 0.6f ? ToOther / Len : Ahead;
		Rot = FRotationMatrix::MakeFromXZ(Along, Up).Rotator();
		break;
	}
	case EHold::Shaft:
		// a spade: its handle's top in the main hand, the shaft down through the other hand to the blade
		Rot = FRotationMatrix::MakeFromXZ((At[1 - M] - At[M]).GetSafeNormal(UE_SMALL_NUMBER, (Fwd * 0.5f - Up * 0.85f).GetSafeNormal()), Fwd).Rotator();
		break;
	default:
		break;
	}
	// on the main hand's socket, so the hand's bone carries it in the frame the pose is made: placed (relative to the socket as
	// the last pose left it) where it sits in that pose
	if (MannerProp->GetAttachParent() != Mesh || MannerProp->GetAttachSocketName() != FB::Name(HandN[M]))
	{
		MannerProp->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, FB::Name(HandN[M]));
	}
	MannerProp->SetWorldLocationAndRotation(Loc, Rot);
	PlaceTorchLight((LyudPeople::EProp)MannerPropKind == LyudPeople::EProp::Torch, Loc, Rot);
}

void ANpcBody::SetPoseProps(UStaticMesh* InBook, UStaticMesh* InSpoon)
{
	PoseBook = InBook;
	PoseSpoon = InSpoon;
}

void ANpcBody::SetFidgetPersona(float Nerve, float Curiosity, float Tidy, bool bLeftHanded, uint32 InSeed)
{
	if (ULyudBodyAnimInstance* Anim = Mesh ? Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		Anim->SetFidgetPersona(Nerve, Curiosity, Tidy, bLeftHanded, InSeed);
	}
}

void ANpcBody::PlacePoseProp(int32 Which)
{
	// the hands' bones by the indices found once per mesh (Bones, as PlaceMannerProp): by name, a reader's or an eater's
	// book or spoon cost a dozen lookups in the mesh's bones every frame
	using FB = FLyudBodyBones;
	static const FB::EBone HandN[2] = { FB::HandL, FB::HandR }, KnuckleN[2] = { FB::MiddleL, FB::MiddleR },
		ThumbN[2] = { FB::ThumbL, FB::ThumbR }, PinkyN[2] = { FB::PinkyL, FB::PinkyR };
	UStaticMesh* Want = Which == 1 ? PoseBook.Get() : (Which == 2 ? PoseSpoon.Get() : nullptr);
	const bool bShow = Want && Bones.Has(Mesh, HandN[0]) && Bones.Has(Mesh, HandN[1]) && Bones.Has(Mesh, KnuckleN[1]);
	if (!bShow)
	{
		if (!PoseProp->IsVisible())
		{
			PosePropFade = 0.f;
			return;
		}
		// the last book or spoon shrinks away on the hand's socket (at once with no hand bones or no mesh to show)
		const bool bCanFade = PoseProp->GetStaticMesh() != nullptr && Bones.Has(Mesh, HandN[1]);
		if (!bCanFade && PoseProp->IsVisible())
		{
			PoseProp->SetVisibility(false);
		}
		FadeProp(PoseProp, PosePropFade, PosePropBase, false);
		return;
	}
	if (PoseProp->GetStaticMesh() != Want)
	{
		PoseProp->SetStaticMesh(Want);
		PosePropFade = 0.f;
	}
	FadeProp(PoseProp, PosePropFade, PosePropBase, true);
	// the hands as the last pose left them (as PlaceMannerProp): the palm's middle, the fingers' way, the thumb's side
	const float S = BodyScale;
	FVector At[2], Fingers[2], ThumbWay[2], Palm[2];
	for (int32 I = 0; I < 2; I++)
	{
		const FVector H = Bones.Bone(Mesh, HandN[I]);
		Fingers[I] = (Bones.Bone(Mesh, KnuckleN[I]) - H).GetSafeNormal();
		ThumbWay[I] = (Bones.Bone(Mesh, ThumbN[I]) - Bones.Bone(Mesh, PinkyN[I])).GetSafeNormal();
		Palm[I] = FVector::CrossProduct(Fingers[I], ThumbWay[I]).GetSafeNormal() * (I == 1 ? 1.f : -1.f);
		At[I] = H + Fingers[I] * (7.f * S) + Palm[I] * (2.5f * S);
	}
	FVector Loc;
	FRotator Rot;
	if (Which == 1)
	{
		// the open book at the chest between the palms, its face up to the eyes (the reader manner's two-handed hold)
		Loc = (At[0] + At[1]) * 0.5;
		const FVector Across = (At[0] - At[1]).GetSafeNormal(UE_SMALL_NUMBER, GetActorQuat().GetAxisX());
		const FVector Face = Bones.Bone(Mesh, FB::Head) + FVector(0.f, 0.f, 8.f) - Loc;
		Rot = FRotationMatrix::MakeFromXZ(Across, Face).Rotator();
	}
	else
	{
		// the spoon as the hero's meal holds it: the handle across the palm toward the thumb (its +X to the bowl), the
		// fingers closing over it (+Z)
		const FVector Along = (ThumbWay[1] * 0.85f + Fingers[1] * 0.3f).GetSafeNormal();
		Loc = At[1] + Along * (5.f * S) + Palm[1] * (0.5f * S);
		Rot = FRotationMatrix::MakeFromXZ(Along, Fingers[1]).Rotator();
	}
	// on the hand's socket (the book's: the right hand, as the manners'), placed relative to it as the last pose left it
	if (PoseProp->GetAttachParent() != Mesh || PoseProp->GetAttachSocketName() != FB::Name(HandN[1]))
	{
		PoseProp->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, FB::Name(HandN[1]));
	}
	PoseProp->SetWorldLocationAndRotation(Loc, Rot);
}

bool ANpcBody::FadeProp(UStaticMeshComponent* C, float& Fade, const FVector& Base, bool bWant)
{
	static constexpr float PropFadeTime = 0.25f;
	if (!C)
	{
		return false;
	}
	if (bWant)
	{
		if (!C->IsVisible())
		{
			Fade = 0.f;
			C->SetVisibility(true);
		}
		Fade = FMath::Min(Fade + PropDt / PropFadeTime, 1.f);
	}
	else
	{
		if (!C->IsVisible())
		{
			Fade = 0.f;
			return false;
		}
		Fade = FMath::Max(Fade - PropDt / PropFadeTime, 0.f);
		if (Fade <= 0.f)
		{
			C->SetVisibility(false);
		}
	}
	// (absolute scale: the relative one is the world size; a sliver, not zero, at the ends)
	const FVector Want = C->IsVisible() ? Base * FMath::Max(FMath::SmoothStep(0.f, 1.f, Fade), 0.02f) : Base;
	if (!C->GetRelativeScale3D().Equals(Want, 1e-3f))
	{
		C->SetRelativeScale3D(Want);
	}
	return bWant;
}

void ANpcBody::ReachTo(const FVector& Where, float Seconds, bool bPalmUp)
{
	bReachPalmUp = bPalmUp;
	ReachAt = Where;
	ReachUntil = Clock + FMath::Max(Seconds, 0.f);
}

void ANpcBody::ReachToward(const FVector& Other, float Seconds)
{
	static const FName PelvisName(TEXT("pelvis"));
	if (IsHidden() || Mesh->GetBoneIndex(PelvisName) == INDEX_NONE || FVector::Dist2D(GetActorLocation(), Other) > 260.0)
	{
		return;
	}
	const FVector From = Mesh->GetBoneLocation(PelvisName);
	FVector To = Other - From;
	To.Z = 0.0;
	ReachTo(From + To.GetSafeNormal() * FMath::Min(To.Size() * 0.5, 45.0 * BodyScale) + FVector(0.0, 0.0, 18.0 * BodyScale), Seconds, true);
}

FName ANpcBody::ReachHandBone() const
{
	// as DriveManner picks the reaching hand: the free one, the left when the right holds the manner's prop
	static const FName HandL(TEXT("hand_l")), HandR(TEXT("hand_r"));
	const bool bPropRight = MannerProp && MannerProp->IsVisible() && MannerProp->GetStaticMesh() != nullptr && !bMannerLeft;
	return bPropRight ? HandL : HandR;
}

void ANpcBody::ResetForNewPerson()
{
	ReachUntil = -1.f;
	ReachGripUntil = -1.f;
	bSurface = false;
	SurfaceNextAt = -1.f;
	Manner = 0;
	MannerPropKind = 0;
	MannerSince = 0.f;
	MannerLeft = -1.f;
	bStandPlaced = false;
	MannerPropFade = 0.f;
	PosePropFade = 0.f;
	for (UStaticMeshComponent* C : { MannerProp.Get(), MannerStand.Get(), PoseProp.Get(), Blanket.Get() })
	{
		if (C && C->IsVisible())
		{
			C->SetVisibility(false);
		}
	}
	bBlanket = false;
	StillAsleep = 0.f;
	PlacePusher(false);
	PlaceTorchLight(false, FVector::ZeroVector, FRotator::ZeroRotator);
	SetPutDown(nullptr, FVector::ZeroVector, FRotator::ZeroRotator);
	bShownValid = false;
	bLookGiven = false;
	LookGivenUntil = -1.f;
	ChatterUntil = 0.f;
	LeashUntil = -1.f;
	bMannerSky = false;
	MannerBeatPh = -1.f;
	TalkTurn = -1;
	RecentSpeed = 0.f;
	bLookHeldOff = false;
	Wearer++;
	if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
	{
		// (this also drops any feature's arm pose, SetBikeRider's: a restaurant guest's card or fork, a cook's pan, a rider's
		// bars; a feature still posing the body after this frame is its own to stop, see GetWearer)
		Anim->ResetForNewPerson();
	}
}

void ANpcBody::SetComputerClip(const FString& InComputerClip)
{
	if (ComputerClip == InComputerClip)
	{
		return;
	}
	// (as Setup: the styles once, and the cached "Computer" clip looked up again for this person)
	static const FName ComputerName(TEXT("Computer"));
	ComputerClip = InComputerClip;
	ComputerStyle = ULyudBodyAnimInstance::StyleOfClip(ComputerClip);
	WorkStyle = ULyudBodyAnimInstance::StyleOfClip(ComputerClip.IsEmpty() ? FString(TEXT("Excel")) : ComputerClip);
	Clips.Remove(ComputerName);
}

bool ANpcBody::HandsFull() const
{
	// as DriveManner's bBothHands, on what is shown now; the Read clip's book (both hands) and the Eat clip's spoon (the
	// hand ReachHandBone would give) as well: no reach is made in those poses either
	if (PoseProp && PoseProp->IsVisible())
	{
		return true;
	}
	// (a feature has the hands on its own targets: a kite's line, the bike's bars, a restaurant guest's card or fork - a
	// thing put on that palm would ride on the bars or the card, and the reach can't move a hand the feature holds)
	const ULyudBodyAnimInstance* PosedBy = Mesh ? Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (PosedBy && PosedBy->HandsPosed())
	{
		return true;
	}
	if (!MannerProp || !MannerProp->IsVisible() || MannerProp->GetStaticMesh() == nullptr)
	{
		return false;
	}
	// (a one-hand prop in the right, the left fist on a dog's leash: both taken too)
	if (Clock < LeashUntil && !bMannerLeft)
	{
		return true;
	}
	const LyudGesture::EHold Hold = LyudGesture::HoldOf((LyudPeople::EProp)MannerPropKind);
	return Hold == LyudGesture::EHold::TwoHands || Hold == LyudGesture::EHold::Shaft || Hold == LyudGesture::EHold::Pointing;
}

void ANpcBody::PlaceTorchLight(bool bOn, const FVector& Loc, const FRotator& Rot)
{
	if (!bOn)
	{
		if (TorchLight && TorchLight->IsVisible())
		{
			TorchLight->SetVisibility(false);
		}
		return;
	}
	if (!TorchLight)
	{
		// a small warm beam: no shadows, out of the volumetric fog, ~12 m (one watchman in the town: one light)
		TorchLight = NewObject<USpotLightComponent>(this, TEXT("TorchLight"));
		TorchLight->SetMobility(EComponentMobility::Movable);
		TorchLight->SetCastShadows(false);
		TorchLight->SetIntensityUnits(ELightUnits::Lumens);
		TorchLight->SetIntensity(160.f);
		TorchLight->SetLightColor(FLinearColor(1.f, 0.88f, 0.7f));
		TorchLight->SetAttenuationRadius(1200.f);
		TorchLight->SetInnerConeAngle(9.f);
		TorchLight->SetOuterConeAngle(22.f);
		TorchLight->SetVolumetricScatteringIntensity(0.f);
		TorchLight->bAffectTranslucentLighting = false;
		TorchLight->SetupAttachment(GetRootComponent());
		TorchLight->RegisterComponent();
	}
	// the lens is at the far end of the prop (0.2 m along its +X)
	const FVector Dir = Rot.Vector();
	TorchLight->SetWorldLocationAndRotation(Loc + Dir * (20.f * BodyScale), Dir.Rotation());
	if (!TorchLight->IsVisible())
	{
		TorchLight->SetVisibility(true);
	}
}

void ANpcBody::PlacePusher(bool bShow)
{
	if (!PusherBlade || !PusherPole || !PusherBar)
	{
		return;
	}
	if (!bShow || !Bones.Has(Mesh, FLyudBodyBones::HandL))
	{
		PusherBlade->SetVisibility(false);
		PusherPole->SetVisibility(false);
		PusherBar->SetVisibility(false);
		return;
	}
	if (!PusherBlade->GetMaterial(0) || !PusherBlade->GetMaterial(0)->IsA<UMaterialInstanceDynamic>())
	{
		// an orange plastic blade on a wooden pole
		auto Tint = [](UStaticMeshComponent* C, const FLinearColor& Col)
		{
			if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0))
			{
				M->SetVectorParameterValue(TEXT("Color"), Col);
			}
		};
		Tint(PusherBlade, FLinearColor(0.55f, 0.13f, 0.02f));
		Tint(PusherPole, FLinearColor(0.32f, 0.2f, 0.1f));
		Tint(PusherBar, FLinearColor(0.32f, 0.2f, 0.1f));
	}
	// the cross bar between the hands, the pole from it down to the blade on the ground ~1.1 m ahead of the feet
	const FVector L = Bones.Bone(Mesh, FLyudBodyBones::HandL), R = Bones.Bone(Mesh, FLyudBodyBones::HandR);
	const FVector Grip = (L + R) * 0.5;
	const FVector Fwd = FRotator(0.f, Facing, 0.f).Vector();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Fwd);
	const FVector Feet = GetActorLocation();
	const FVector BladeAt = Feet + Fwd * (88.f * BodyScale) + FVector(0.f, 0.f, 17.f);
	auto Rod = [](UStaticMeshComponent* C, const FVector& A, const FVector& B, float Diameter)
	{
		const FVector D = B - A;
		C->SetWorldLocationAndRotation((A + B) * 0.5, FRotationMatrix::MakeFromZ(D.GetSafeNormal()).Rotator());
		C->SetWorldScale3D(FVector(Diameter / 100.f, Diameter / 100.f, FMath::Max(D.Size(), 1.0) / 100.f));
		C->SetVisibility(true);
	};
	// relative to the left hand's socket as the last pose left it, so this frame's pose carries the grip with the hands
	static const FName HandL(TEXT("hand_l"));
	for (UStaticMeshComponent* C : { PusherPole, PusherBar })
	{
		if (C->GetAttachParent() != Mesh || C->GetAttachSocketName() != HandL)
		{
			C->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, HandL);
		}
	}
	Rod(PusherPole, Grip, BladeAt + FVector(0.f, 0.f, 8.f), 3.4f);
	Rod(PusherBar, Grip - Side * 28.f, Grip + Side * 28.f, 3.0f);
	// the blade: 75 cm wide, 34 cm high, tipped back a little, its lower edge 1 cm over the ground
	PusherBlade->SetWorldLocationAndRotation(BladeAt, FRotationMatrix::MakeFromXZ(Fwd, FVector::UpVector).Rotator() + FRotator(-12.f, 0.f, 0.f));
	PusherBlade->SetWorldScale3D(FVector(0.025f, 0.75f, 0.34f));
	PusherBlade->SetVisibility(true);
}

void ANpcBody::SetShown(bool bShow)
{
	SetActorHiddenInGame(!bShow);
	if (Mesh->IsComponentTickEnabled() != bShow)
	{
		Mesh->SetComponentTickEnabled(bShow);
	}
}

void ANpcBody::UseCrowdUpdateRate()
{
	bCrowdRatePending = false;
	if (!LyudMotion::Smooth())
	{
		return;
	}
	if (Mesh->AnimUpdateRateParams)
	{
		// the townsfolk's bands (every frame within ~20 m, every second one to ~45 m, every third beyond, interpolated
		// between; the engine's own drop to every third from ~8 m), shrunk below High by lyud.Anim.RateScale
		LyudMotion::ApplyAnimRate(Mesh, true);
	}
	else
	{
		// turned on after the mesh registered (the station hall's, the yard's kids, the cable car's riders, the townsfolk):
		// the parameters come later, and these distances would never be given them. Drive tries again next frame.
		Mesh->bEnableUpdateRateOptimizations = true;
		bCrowdRatePending = true;
	}
}

bool ANpcBody::IsModelReady(const UObject* WorldContext, const FString& Model)
{
	// (bLetGo: every caller releases it once its body holds it; one that never makes the body doesn't hold it forever)
	const bool bModel = ULyudPrefetch::Ready(WorldContext, PeopleLifeLocal::PeopleModelPath(Model), true);
	const bool bClips = ULyudPrefetch::FolderReady(WorldContext, TEXT("/Game/Characters/Humans/Anims"));
	return bModel && bClips && ULyudBodyAnimInstance::FeetClipRestSettled();
}

void ANpcBody::ReleaseModel(const UObject* WorldContext, const FString& Model)
{
	ULyudPrefetch::Release(WorldContext, PeopleLifeLocal::PeopleModelPath(Model));
}

bool ANpcBody::Setup(const FString& InMesh, const FString& InComputerClip)
{
	MeshName = InMesh;
	ComputerClip = InComputerClip;
	// worked out once (Drive asked for them every frame at a computer: string searches, and a string made for the office one)
	ComputerStyle = ULyudBodyAnimInstance::StyleOfClip(ComputerClip);
	WorkStyle = ULyudBodyAnimInstance::StyleOfClip(ComputerClip.IsEmpty() ? FString(TEXT("Excel")) : ComputerClip);
	const FString Path = PeopleModelPath(InMesh);
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, *Path);
	if (!Asset)
	{
		return false;
	}
	Mesh->SetSkeletalMeshAsset(Asset);
	// the shared clips are baked on Guy_a (pelvis 93.7 cm over the floor, blender/humans/clips.json): the pelvis moves scale
	// with the body
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	int32 Bone = Ref.FindBoneIndex(TEXT("pelvis"));
	FTransform T = FTransform::Identity;
	while (Bone != INDEX_NONE)
	{
		T = T * Ref.GetRefBonePose()[Bone];
		Bone = Ref.GetParentIndex(Bone);
	}
	BodyScale = FMath::Clamp((float)T.GetLocation().Z / 93.7f, 0.5f, 1.3f);
	Seed = GetTypeHash(InMesh) ^ (uint32)GetUniqueID();
	return true;
}

/** A clip by role: the shared set (/Game/Characters/Humans/Anims/A_Human_<Name>), else the owner's, else none. */
UAnimSequence* ANpcBody::Clip(FName Name)
{
	if (const TObjectPtr<UAnimSequence>* Found = Clips.Find(Name))
	{
		return *Found;
	}
	auto Load = [](const FString& Path) -> UAnimSequence*
	{
		const FString Asset = FPaths::GetBaseFilename(Path);
		return LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + Asset), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	const FString N = Name.ToString();
	UAnimSequence* A = nullptr;
	if (N == TEXT("Computer"))
	{
		if (ComputerClip == TEXT("Excel"))
		{
			A = Load(TEXT("/Game/Characters/Clerk/A_Clerk_Sit_Excel"));
		}
		for (const FString& C : { ComputerClip, FString(TEXT("Sit_KeyboardMouse")) })
		{
			if (!A && !C.IsEmpty())
			{
				// "Guy_a/Sit_KeyboardMouse" borrows another person's seated clip (the crowd has none of its own)
				FString Who = MeshName, What = C;
				if (C.Contains(TEXT("/")))
				{
					C.Split(TEXT("/"), &Who, &What);
				}
				A = Load(FString::Printf(TEXT("/Game/Characters/Humans/%s/Anims/A_%s_%s"), *Who, *FPaths::GetCleanFilename(Who), *What));
			}
		}
		if (!A)
		{
			A = Clip(TEXT("SitIdle"));
		}
	}
	else
	{
		A = Load(TEXT("/Game/Characters/Humans/Anims/A_Human_") + N);
		if (!A)
		{
			// the owner's clips are on the same skeleton
			static const TMap<FString, FString> Owner = {
				{ TEXT("Walk"), TEXT("Walk") }, { TEXT("StandIdle"), TEXT("StandLook") }, { TEXT("Talk"), TEXT("StandLook") },
				{ TEXT("SitDown"), TEXT("SitDown") }, { TEXT("StandUp"), TEXT("StandUp") }, { TEXT("SitIdle"), TEXT("Sit_Idle") },
				{ TEXT("Eat"), TEXT("Sit_Idle") }, { TEXT("Read"), TEXT("Sit_Idle") } };
			if (const FString* O = Owner.Find(N))
			{
				A = Load(TEXT("/Game/Characters/Humans/Owner/Anims/A_Owner_") + *O);
			}
		}
	}
	Clips.Add(Name, A);
	return A;
}

void ANpcBody::Play(FName Name, bool bLoop, float Rate, float BlendTime)
{
	ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance());
	if (Playing != Name)
	{
		const FName Was = Playing;
		Playing = Name;
		if (UAnimSequence* A = Clip(Name))
		{
			if (Anim)
			{
				// a loop starts at this person's own moment of it, so a group setting off together doesn't march in step;
				// walk <-> run picks up on the same foot (the left foot lands at 0.156 of the walk, at 0 of the run)
				float Start = 0.f;
				if (bLoop)
				{
					const bool bGait = Name == PeopleClip::Walk || Name == PeopleClip::Run;
					const bool bFromGait = Was == PeopleClip::Walk || Was == PeopleClip::Run;
					const float Phase = bGait && bFromGait && Was != Name
						? Anim->CurrentClipPhase() + (Name == PeopleClip::Run ? -0.156f : 0.156f)
						: GetUniqueID() * 0.6180339f;
					Start = FMath::Frac(Phase) * A->GetPlayLength();
				}
				if (BlendTime < 0.f)
				{
					BlendTime = 0.3f;
					if (LyudMotion::Smooth())
					{
						// one way of standing or sitting into another (arms folding, a nod) takes its time; a step into a
						// step, a step out of standing and the sitting down and getting up stay quick
						static const FName Quick[] = { TEXT("Walk"), TEXT("Run"), TEXT("Push"), TEXT("SitDown"), TEXT("StandUp"), TEXT("LieDown"), TEXT("GetUp") };
						bool bQuick = Was.IsNone();
						for (const FName& Q : Quick)
						{
							bQuick |= Q == Name || Q == Was;
						}
						const bool bStop = (Was == Quick[0] || Was == Quick[1]) && Name != Quick[0] && Name != Quick[1];
						BlendTime = bStop ? 0.4f : (bQuick ? 0.3f : 0.7f);
					}
				}
				if (bPoseFresh)
				{
					// a body just handed to somebody new: their clip at once, not a blend out of the last wearer's
					BlendTime = 0.f;
					bPoseFresh = false;
				}
				Anim->PlayClip(A, bLoop, Rate, BlendTime, Start);
			}
			else
			{
				Mesh->PlayAnimation(A, bLoop);
			}
		}
	}
	if (Anim)
	{
		Anim->SetClipRate(Rate);
	}
	else
	{
		Mesh->SetPlayRate(Rate);
	}
}

void ANpcBody::PlayVaried(FName InRole, std::initializer_list<FName> Variants, float Rate)
{
	// a new role, or back from another clip (a walk, sitting down) into the same role
	bool bOurs = false;
	for (const FName& V : Variants)
	{
		bOurs |= V == Playing;
	}
	if (Role != InRole || !bOurs || Clock >= VariantUntil)
	{
		const bool bNew = Role != InRole || !bOurs;
		Role = InRole;
		Seed = Seed * 1664525u + 1013904223u;
		const int32 N = (int32)Variants.size();
		// a fresh role starts with its own clip; later ones pick among all
		const int32 I = bNew ? 0 : (int32)((Seed >> 8) % (uint32)N);
		// a child (a body under 0.8 of the clips' grown-up) doesn't stand about with the arms folded like a grown-up: the
		// role's own clip instead
		const FName Pick = BodyScale < 0.8f && *(Variants.begin() + I) == PeopleClip::FoldArms ? *Variants.begin() : *(Variants.begin() + I);
		VariantUntil = Clock + 6.f + 6.f * (float)((Seed >> 16) & 1023) / 1023.f;
		if (Clip(Pick))
		{
			Play(Pick, true, Rate);
			return;
		}
	}
	Play(bOurs && Clip(Playing) ? Playing : *Variants.begin(), true, Rate);
}

void ANpcBody::Drive(const FVector& InLocation, float Yaw, EPersonPose Pose, int32 Transit, float Speed, float SeatHeight, float DeltaTime, bool bSnap)
{
	if (bCrowdRatePending)
	{
		UseCrowdUpdateRate();
	}
	// Never posed yet (a body just made, one handed on to somebody new: ForgetPose) or shown again after a while hidden (back
	// from the pool, out of a building, off a train: SetActorHiddenInGame): the pose is worked out now, once this Drive has
	// started its clip, not left to the mesh's next tick. Hidden it worked out none (OnlyTickPoseWhenRendered), so for the
	// frame or two till it was drawn again it stood where it was put in its bind pose (a new body: arms out in a T, on top
	// of whoever stands by) or in its last wearer's last pose (seated on the pavement, mid-stride in a queue). Once per
	// appearance, as the animals' and the birds' new bodies are (AnimalLife, BirdLife): no cost on the frames between. At
	// most 4 a frame (a load, a jump across the town shows a whole street at once; each is posed twice that frame, here and
	// by its own tick, ~0.1 ms): the rest are posed at their next Drive. Few appear in sight at once now that the pick lets
	// newcomers in out of view (PickTownBodies), so a body past the budget is mostly one nobody sees.
	const bool bPoseNow = bPoseStale || !bPlaced;
	bPoseStale = false;
	ON_SCOPE_EXIT
	{
		if (bPoseNow && Mesh && Mesh->GetSkeletalMeshAsset() && !IsHidden())
		{
			static uint64 PoseNowFrame = 0;
			static int32 PoseNowCount = 0;
			if (PoseNowFrame != GFrameCounter)
			{
				PoseNowFrame = GFrameCounter;
				PoseNowCount = 0;
			}
			if (PoseNowCount++ < 4)
			{
				Mesh->TickAnimation(0.f, false);
				Mesh->RefreshBoneTransforms();
			}
			else
			{
				bPoseStale = true;
			}
		}
	};
	const bool bSmooth = LyudMotion::Smooth();
	// a tilting seat's turn is this Drive's only (TiltNextDrive)
	const bool bTilted = bCarryTilt;
	bCarryTilt = false;
	// whose turn it is to speak, told for this Drive only (SetTalkTurn): a caller that tells nothing gets the pose's own mix
	int32 TurnTold = TalkTurn;
	TalkTurn = -1;
	if (TurnTold < 0 && Clock < ChatterUntil)
	{
		// saying a line (Chatter: a bark over the head, a host to the hero) with no partner told: speaking, the hands with it
		TurnTold = 1;
	}
	// Work is the seated desk (the owner's booth: the computer loops, WorkStyle): told it at a place with no seat (the station
	// buffet's barista "wiping, stacking" at her counter) they would type in the air, sitting on nothing; on their feet instead
	if (Pose == EPersonPose::Work && SeatHeight <= 0.f && Transit == 0)
	{
		Pose = EPersonPose::Stand;
	}
	// ForgetPose's first frame is over once a Drive has placed the body (at a computer no clip is started to take it)
	bPoseFresh &= !bPlaced;
	FVector Location = InLocation;
	// the seat clips stand 30 cm in front of the seat's point (SitDown's first frame, StandUp's last; life_anims.py), which
	// is where the life has them arrive and leave from (a slot's approach)
	const float LeadCm = 30.f * BodyScale;
	// the life has them at the seat while the body is still finishing its last step up to it: the step is finished first
	// (the sit-down clip then starts a moment late and is cut that much short at its seated end)
	if (bSmooth && Transit == 1 && !bSnap && bPlaced && bShownValid && (Playing == PeopleClip::Walk || Playing == PeopleClip::Run))
	{
		const FVector Front = Location + FRotator(0.f, Yaw, 0.f).Vector() * LeadCm;
		if (FVector::DistSquared2D(ShownPos, Front) > FMath::Square(9.f * BodyScale) && FVector::DistSquared2D(ShownPos, Front) < 150.0 * 150.0)
		{
			Location = Front;
			Transit = 0;
			Pose = EPersonPose::Walk;
			SeatHeight = 0.f;
		}
	}
	if (bOnBike)
	{
		DriveBike(nullptr, FLyudBikeRide(), FVector::ZeroVector, 0.f, 0.f, DeltaTime);
		bShownValid = false;                // from where the bike left them
	}
	const bool bBed = Pose == EPersonPose::Sleep || Transit == 3 || Transit == 4;
	// (Work is the clerk's typing at a desk, as seated as Computer: on its feet the body stood 30 cm into the desk with the
	// seat's height left off, and slid off the chair it had just sat down on)
	const bool bSeat = !bBed && (Transit == 1 || Transit == 2 || Pose == EPersonPose::Sit || Pose == EPersonPose::Computer
		|| Pose == EPersonPose::Eat || Pose == EPersonPose::Read || Pose == EPersonPose::Work);
	const bool bFeet = Transit == 0 && !bBed && !bSeat && Pose != EPersonPose::Hidden;
	const float S = BodyScale;
	// where they are shown: on their life's point through a spring (a jump of more than a few steps is a jump)
	FVector Shown = Location;
	float GaitSpeed = Speed;
	// what is followed and turned about on a seat is the clips' standing point, so somebody who walks up turns round where
	// they stand and sits back with no step of the whole body; the actor goes back under the seat as the clip blends in
	// (and comes forward again as the standing one does), so the body itself stays where it is through both
	const FVector Target = Location + FRotator(0.f, Yaw, 0.f).Vector() * (bSmooth && bSeat ? LeadCm : 0.f);
	if (!bSmooth)
	{
		SeatLeadK = 0.f;
	}
	else if (bSnap || !bPlaced || !bShownValid || DeltaTime <= 0.f)
	{
		SeatLeadK = bSeat ? 1.f : 0.f;
	}
	else
	{
		SeatLeadK = FMath::Clamp(SeatLeadK + (bSeat ? DeltaTime / 0.3f : -DeltaTime / 0.5f), 0.f, 1.f);
	}
	const float SeatLead = LeadCm * SeatLeadK * SeatLeadK * SeatLeadK * (SeatLeadK * (SeatLeadK * 6.f - 15.f) + 10.f);   // smootherstep (FMath has none in 5.8)
	if (bSmooth)
	{
		if (bSnap || !bPlaced || !bShownValid || bBed || DeltaTime <= 0.f || FVector::DistSquared(ShownPos, Target) > 300.0 * 300.0)
		{
			ShownPos = Target;
			ShownVel = FVector::ZeroVector;
			ShownZVel = 0.f;
		}
		else
		{
			// on their feet a fifth of a second behind (a corner rounds off over ~half a metre, a start takes two steps);
			// into a seat quicker; the height by itself, quicker still (a kerb, a stair's step)
			FVector2D Flat(ShownPos.X, ShownPos.Y), FlatVel(ShownVel.X, ShownVel.Y);
			Flat = LyudMotion::Damp(Flat, FVector2D(Target.X, Target.Y), FlatVel, bFeet ? 0.2f : 0.12f, DeltaTime);
			float Z = (float)ShownPos.Z;
			Z = LyudMotion::Damp(Z, (float)Target.Z, ShownZVel, 0.09f, DeltaTime);
			ShownPos = FVector(Flat.X, Flat.Y, Z);
			ShownVel = FVector(FlatVel.X, FlatVel.Y, ShownZVel);
		}
		bShownValid = true;
		Shown = ShownPos;
		// the gait goes by the ground really covered, never faster than the life moved them lately allows for
		RecentSpeed = FMath::Max(Speed, RecentSpeed - 300.f * DeltaTime);
		// (snapped onto their point, as anybody carried is every frame (the conductor walking down a moving car), there is no
		// spring speed: they went by in the standing clip, gliding; then the speed they are given is what the legs walk)
		GaitSpeed = !bFeet ? 0.f : (bSnap ? Speed : FMath::Min((float)ShownVel.Size2D(), RecentSpeed * 1.3f));
	}
	// turn smoothly, except into a bed (the clip starts from the slot's facing); into a seat they turn round on the spot
	// as the clip begins (it stands for its first third)
	const bool bSeatTurn = bSmooth && (Transit == 1 || Transit == 2);
	if (bSnap || (Transit != 0 && !bSeatTurn) || !bPlaced)
	{
		Facing = Yaw;
		FacingVel = 0.f;
	}
	else if (bSmooth)
	{
		// walking, they face the way they really go (round the corner with the path); the turn has a beginning and an end
		const bool bGoing = bFeet && Pose == EPersonPose::Walk && GaitSpeed > 35.f * S;
		const float Want = bGoing ? FMath::RadiansToDegrees(FMath::Atan2((float)ShownVel.Y, (float)ShownVel.X)) : Yaw;
		Facing = FRotator::NormalizeAxis(LyudMotion::DampAngle(Facing, Want, FacingVel, bGoing ? 0.14f : (bSeatTurn ? 0.3f : 0.22f), DeltaTime));
	}
	else
	{
		const float D = FMath::FindDeltaAngleDegrees(Facing, Yaw);
		Facing += FMath::Clamp(D, -240.f * DeltaTime, 240.f * DeltaTime);
	}
	bPlaced = true;
	Clock += DeltaTime;
	if (bBed)
	{
		// the lying clips: the actor stands beside the bed facing away from it (+Y), the mattress (top 50 cm) behind it,
		// its middle at local (-5, -55) cm, the head toward local +X. Location is the floor under the mattress's middle and
		// Yaw the bed's head-to-foot: the actor turns so local -X runs head to foot.
		const float MeshYaw = Yaw + 180.f;
		const FRotator R(0.f, MeshYaw, 0.f);
		FVector At = Shown - R.RotateVector(FVector(-5.f, -55.f, 0.f) * S);
		At.Z += (SeatHeight > 0.f ? SeatHeight : 50.f) - 50.f * S;
		SetActorLocationAndRotation(At, R);
		// the body stands up from the bed (GetUp's end) at the actor, facing its +Y: the walk away springs on from there, so
		// the first step neither glides half a metre from the mattress's middle nor snaps a quarter turn (Facing is what
		// +Y faces off the bed: the bed's yaw - 90)
		ShownPos = FVector(At.X, At.Y, Shown.Z);
		ShownVel = FVector::ZeroVector;
		Facing = FRotator::NormalizeAxis(MeshYaw + 90.f);
		FacingVel = 0.f;
		BedCenter = Location;
		BedYaw = Yaw;
		BedTop = SeatHeight > 0.f ? SeatHeight : 50.f;
	}
	else
	{
		// seated clips: the origin under the seat's centre (top 47 cm), facing local +Y; a smaller body sits higher
		FVector At = Shown - FRotator(0.f, Facing, 0.f).Vector() * SeatLead;
		if (bSeat)
		{
			At.Z += (SeatHeight > 0.f ? SeatHeight : 47.f) - 47.f * S;
		}
		// in the ice hole: Location is the water's surface, and the water comes up to the shoulders
		if (Pose == EPersonPose::Walrus && Transit == 0)
		{
			At.Z -= 125.f * S;
		}
		// the model faces +Y at yaw 0
		FQuat Turn = FRotator(0.f, Facing - 90.f, 0.f).Quaternion();
		// on skates: leaning into the glide (more the faster), the body swinging a little from side to side with each long
		// stroke (in time with the walk clip's steps, played slowly: Skate below)
		const float Glide = Pose == EPersonPose::Skate && Transit == 0 ? FMath::Clamp((Speed - 40.f) / 200.f, 0.f, 1.f) : 0.f;
		SkateLean = FMath::FInterpTo(SkateLean, Glide, DeltaTime, 3.f);
		if (SkateLean > 0.01f)
		{
			float Phase = 0.f;
			if (const ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
			{
				Phase = Anim->CurrentClipPhase();
			}
			// (a stroke a step: the walk cycle is two steps, the swing once each way per cycle)
			const float Swing = FMath::Sin(Phase * 2.f * PI);
			const FVector Fwd = FRotator(0.f, Facing, 0.f).Vector();
			const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
			const FVector Up = (FVector::UpVector + Fwd * FMath::Tan(FMath::DegreesToRadians(14.f * SkateLean))
				+ Right * FMath::Tan(FMath::DegreesToRadians(3.f * SkateLean * Swing))).GetSafeNormal();
			Turn = FQuat::FindBetweenNormals(FVector::UpVector, Up) * FRotator(0.f, Facing - 90.f + 6.f * SkateLean * Swing, 0.f).Quaternion();
		}
		if (bTilted && bSeat)
		{
			// on a leaning chair or a rocking boat: the whole seated body turned with the seat about the seat's top
			At = CarryPivot + CarryTilt.RotateVector(At - CarryPivot);
			Turn = CarryTilt * Turn;
		}
		SetActorLocationAndRotation(At, Turn);
	}
	// under the blanket once they lie still; it goes when they get up
	const bool bAsleep = Pose == EPersonPose::Sleep && Transit == 0;
	StillAsleep = bAsleep ? StillAsleep + DeltaTime : 0.f;
	if (!bAsleep)
	{
		bBlanket = false;
	}
	else if (!bBlanket && StillAsleep > 0.6f)
	{
		BuildBlanket();
		bBlanket = true;
	}
	Blanket->SetVisibility(bAsleep && bBlanket && BlanketMesh != nullptr);
	if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
	{
		Anim->SetEyesShut(Pose == EPersonPose::Sleep && Transit == 0);
		// (their legs' speed: carried in a cabin or a train they are not out of breath, nor leaning into its motion)
		Anim->SetOwnSpeed(bFeet ? GaitSpeed : 0.f);
		// a walrus swimmer (in the ice hole, or going in and out of it in trunks): no collar, sleeve or watch fidget, no hand
		// up out of the water to the face; every other pose (and the body's next person) fidgets again
		Anim->SetFidgetsOff(Pose == EPersonPose::Walrus);
		// lying down and getting up (on their side, eyes open) the head doesn't turn to the player on the pillow: no look
		// candidate till they are down or up; then back to whatever is given (LookAtPoint) or the player now and then
		if (Transit == 3 || Transit == 4)
		{
			Anim->SetLookCandidate(FVector::ZeroVector, false);
			bLookHeldOff = true;
		}
		else if (bLookHeldOff)
		{
			bLookHeldOff = false;
			if (!bLookGiven)
			{
				Anim->ClearLookCandidate();
			}
		}
		// (the one listening keeps their mouth still; a seated pair's speaker moves theirs)
		Anim->SetChatter((Transit == 0 && ((Pose == EPersonPose::Talk && TurnTold != 0) || (Pose == EPersonPose::Sit && TurnTold == 1)))
			|| Clock < ChatterUntil);
		if (Transit != 0 || (Pose != EPersonPose::Computer && Pose != EPersonPose::Work))
		{
			Anim->SetComputer(NAME_None);
		}
		// (not in the ice hole: no ground under the feet there)
		Anim->SetOnFeet(Transit == 0 && (Pose == EPersonPose::Walk || Pose == EPersonPose::Stand || Pose == EPersonPose::Look
			|| Pose == EPersonPose::Talk || Pose == EPersonPose::Shovel || Pose == EPersonPose::Skate));
	}
	if (bSmooth && Transit == 0 && Pose != EPersonPose::Shovel)
	{
		// the legs go by what the body really does: walking where the life stands a moment (getting their breath, waiting
		// for one of theirs) they stand; standing where the body still glides its last half-step in, they finish it
		// (before the manner: it was told the life's pose, and played its own standing clip, a phone call, over the glide
		// of that last half-step, or held its walking gesture while the body stood)
		const bool bWasGait = Playing == NpcNames().Walk || Playing == NpcNames().Run;
		const bool bMoving = GaitSpeed > (bWasGait ? 9.f : 18.f) * S;
		const bool bStandPose = Pose == EPersonPose::Stand || Pose == EPersonPose::Look || Pose == EPersonPose::Talk;
		if (Pose == EPersonPose::Walk ? !bMoving : (bFeet && bStandPose && bMoving && bWasGait))
		{
			Pose = Pose == EPersonPose::Walk ? EPersonPose::Stand : EPersonPose::Walk;
		}
	}
	PlacePusher(Transit == 0 && Pose == EPersonPose::Shovel && Clip(PeopleClip::Push) != nullptr);
	const bool bMannerClip = DriveManner(Pose, Transit, Speed);
	// the life's own reading and eating clips: the book in both hands, the spoon in the right (they held nothing), unless a
	// manner has put its own thing in the hands
	// (only while that clip is really the one played: an owner-skeleton body falls back to the seated idle for both, and
	// held a book or a spoon in hands resting on its knees; the asset's name, no string built)
	static const FName RealRead(TEXT("A_Human_Read")), RealEat(TEXT("A_Human_Eat"));
	const UAnimSequence* PoseClip = Pose == EPersonPose::Read ? Clip(PeopleClip::Read) : (Pose == EPersonPose::Eat ? Clip(PeopleClip::Eat) : nullptr);
	const bool bRealPoseClip = PoseClip && PoseClip->GetFName() == (Pose == EPersonPose::Read ? RealRead : RealEat);
	// (nor while a feature poses the hands, a restaurant guest's card, fork or table rest: theirs is the thing in the hand)
	const ULyudBodyAnimInstance* PosedBy = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance());
	const bool bHandsPosed = PosedBy && PosedBy->HandsPosed();
	PlacePoseProp(Transit != 0 || MannerProp->IsVisible() || !bRealPoseClip || bHandsPosed ? 0 : (Pose == EPersonPose::Read ? 1 : 2));
	// the life gives sitting down and getting up SitSeconds, lying down and getting up from a bed 3 s (PeopleSim.cpp): the clip
	// really played is fitted to that (the shared seat clips are UAL's Sitting_Enter / Exit, not the old 2.4 s ones the
	// life's time was made for: one longer was cut before its end and sprung into the next clip, one shorter stood frozen)
	auto FitTo = [this](FName FitName, float FitSeconds)
	{
		const UAnimSequence* FitClip = Clip(FitName);
		const float FitLen = FitClip ? FitClip->GetPlayLength() : 0.f;
		return FitLen > 0.1f ? FMath::Clamp(FitLen / FitSeconds, 0.75f, 1.6f) : 1.f;
	};
	switch (Transit)
	{
	case 1: Play(PeopleClip::SitDown, false, FitTo(PeopleClip::SitDown, SitSeconds)); return;
	case 2: Play(PeopleClip::StandUp, false, FitTo(PeopleClip::StandUp, SitSeconds)); return;
	case 3: Play(PeopleClip::LieDown, false, FitTo(PeopleClip::LieDown, 3.f)); return;
	case 4: Play(PeopleClip::GetUp, false, FitTo(PeopleClip::GetUp, 3.f)); return;
	default: break;
	}
	ULyudBodyAnimInstance* Legs = bSmooth ? Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	if (Legs)
	{
		Legs->SetStride(1.f);
	}
	if (bMannerClip)
	{
		return;
	}
	switch (Pose)
	{
	case EPersonPose::Walk:
	{
		// the shared walk (Quaternius UAL Walk_Loop on Guy_a) covers ~93 cm/s at rate 1 (life_anims_report.json speed_m_s);
		// the owner's (the fallback) 75
		if (SharedWalk < 0)
		{
			// decided once the clip is there (it may come with the body's prefetch a little later)
			if (const UAnimSequence* W = Clip(PeopleClip::Walk)) SharedWalk = W->GetName().StartsWith(TEXT("A_Human")) ? 1 : 0;
		}
		const bool bShared = SharedWalk == 1;
		// a run (UAL Jog_Fwd_Loop, ~2.6 m/s at rate 1) from ~1.9 m/s, back to the walk under ~1.6 (a body's size scales both)
		const bool bRun = Clip(PeopleClip::Run) && GaitSpeed > (Playing == PeopleClip::Run ? 160.f : 190.f) * S;
		if (bSmooth)
		{
			// the speed is the steps' length times their rate: quicker, a person does both in about equal parts (never
			// the clip merely played fast: a child's 1.35 m/s was the grown-up's walk at double speed); slower, the steps
			// shorten more than they slow, down to the shuffle of setting off and of stopping
			static const IConsoleVariable* Cover = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lyud.Anim.GaitCover"), 1.f,
				TEXT("Scales the ground the walk and run clips are taken to cover at rate 1 (93 and 260 cm/s for a grown-up): tuning against foot slide."));
			const float Ratio = GaitSpeed / (Cover->GetFloat() * (bRun ? 260.f * S : (bShared ? 93.f * S : 75.f)));
			float Rate = FMath::Clamp(FMath::Sqrt(FMath::Max(Ratio, 0.f)), bRun ? 0.85f : 0.8f, bRun ? 1.25f : 1.3f);
			const float Stride = FMath::Clamp(Ratio / Rate, 0.4f, 1.3f);
			Rate = FMath::Clamp(Ratio / Stride, 0.3f, 2.2f);
			Play(bRun ? PeopleClip::Run : PeopleClip::Walk, true, Rate);
			if (Legs)
			{
				Legs->SetStride(Stride);
			}
		}
		else if (bRun)
		{
			Play(PeopleClip::Run, true, FMath::Clamp(Speed / (260.f * S), 0.6f, 1.6f));
		}
		else
		{
			Play(PeopleClip::Walk, true, FMath::Clamp(Speed / (bShared ? 93.f * S : 75.f), 0.3f, 2.5f));
		}
		break;
	}
	case EPersonPose::Talk:
	{
		// two talking take turns (SetTalkTurn): the one speaking talks with the hands, the other listens - a nod, standing
		// easy, now and then the arms folded. Told nothing (a word on the ice, waiting for one of theirs): the mix
		static const FName SpeakRole(TEXT("TalkSpeak")), ListenRole(TEXT("TalkListen"));
		if (TurnTold == 1)
		{
			PlayVaried(SpeakRole, { PeopleClip::Talk });
		}
		else if (TurnTold == 0)
		{
			// (a turn's listening starts with a nod or standing easy by the body's running seed, so not every listener nods
			// through every turn)
			if ((Seed >> 12) & 1u)
			{
				PlayVaried(ListenRole, { PeopleClip::Nod, PeopleClip::StandIdle, PeopleClip::StandIdle, PeopleClip::FoldArms, PeopleClip::Nod, PeopleClip::ShakeHead });
			}
			else
			{
				PlayVaried(ListenRole, { PeopleClip::StandIdle, PeopleClip::Nod, PeopleClip::StandIdle, PeopleClip::FoldArms, PeopleClip::Nod, PeopleClip::ShakeHead });
			}
		}
		else
		{
			PlayVaried(PeopleClip::Talk, { PeopleClip::Talk, PeopleClip::Talk, PeopleClip::Nod, PeopleClip::Talk, PeopleClip::FoldArms });
		}
		break;
	}
	case EPersonPose::Look: PlayVaried(PeopleClip::Look, { PeopleClip::StandIdle, PeopleClip::StandIdle, PeopleClip::FoldArms }, 0.8f); break;
	case EPersonPose::Sit:
	{
		// the seated talking clip only for one with somebody to talk to, in their turn (alone on a bench a third of the time
		// they talked with their hands at nobody)
		static const FName SitSpeakRole(TEXT("SitSpeak"));
		if (TurnTold == 1 && Clip(PeopleClip::SitTalk))
		{
			PlayVaried(SitSpeakRole, { PeopleClip::SitTalk });
		}
		else
		{
			PlayVaried(PeopleClip::Sit, { PeopleClip::SitIdle });
		}
		break;
	}
	case EPersonPose::Computer:
		if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
		{
			Anim->SetComputer(ComputerStyle);
			Playing = PeopleClip::Computer;
			break;
		}
		Play(PeopleClip::Computer, true);
		break;
	case EPersonPose::Shovel:
		// pushing the scraper (UAL Push_Loop's legs, blender/humans/push_clip.py's arms): 0.36 m/s at rate 1
		if (Clip(PeopleClip::Push))
		{
			// at the ground really covered: stopped at a stretch's start or end (the life's speed 0 until its next step) the
			// clip holds still, not half-speed steps on the spot (the rate's floor of 0.5 walked them on the spot and slid
			// the feet whenever they went slower than 18 cm/s)
			const float PushSpeed = bSmooth ? GaitSpeed : Speed;
			Play(PeopleClip::Push, true, FMath::Clamp(PushSpeed / (36.f * S), 0.f, 1.6f));
		}
		else
		{
			Play(PeopleClip::Walk, true, 0.4f);
		}
		break;
	case EPersonPose::Skate:
		// TODO(Mac): a real skating clip (a long push and glide on each leg); for now the shared walk, slowly: long strokes,
		// about a third of the walk's cadence for the speed, with the lean and the side-to-side swing above. Standing on the
		// ice (a breath at a slot): the idle.
		if (Speed > 40.f)
		{
			if (SharedWalk < 0)
			{
				if (const UAnimSequence* W = Clip(PeopleClip::Walk)) SharedWalk = W->GetName().StartsWith(TEXT("A_Human")) ? 1 : 0;
			}
			Play(PeopleClip::Walk, true, FMath::Clamp(Speed / ((SharedWalk == 1 ? 93.f * S : 75.f) * 3.f), 0.3f, 1.6f));
		}
		else
		{
			PlayVaried(PeopleClip::Stand, { PeopleClip::StandIdle, PeopleClip::StandIdle, PeopleClip::FoldArms });
		}
		break;
	case EPersonPose::Walrus:
		// in the water to the shoulders (Location lowered above): the idle, standing still
		Play(PeopleClip::StandIdle, true);
		break;
	case EPersonPose::Eat: Play(PeopleClip::Eat, true); break;
	case EPersonPose::Read: Play(PeopleClip::Read, true); break;
	case EPersonPose::Sleep: Play(PeopleClip::Sleep, true); break;
	case EPersonPose::Work:
		if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
		{
			Anim->SetComputer(WorkStyle);
			Playing = PeopleClip::Computer;
			break;
		}
		Play(PeopleClip::Computer, true);
		break;
	default: PlayVaried(PeopleClip::Stand, { PeopleClip::StandIdle, PeopleClip::StandIdle, PeopleClip::FoldArms }); break;
	}
}

void ANpcBody::BuildBlanket()
{
	// the bed's frame: U along it (head to foot), V across, Z up from the mattress's top
	const FRotator R(0.f, BedYaw, 0.f);
	const FVector U = R.Vector(), V = FVector::CrossProduct(FVector::UpVector, U);
	const FVector Top = BedCenter + FVector(0.f, 0.f, BedTop);
	auto Local = [&](const FVector& W) { const FVector D = W - Top; return FVector(FVector::DotProduct(D, U), FVector::DotProduct(D, V), D.Z); };
	struct FSeg { FName A, B; float R; };
	static const FSeg Segs[] = {
		{ TEXT("pelvis"), TEXT("spine_02"), 15.f }, { TEXT("spine_02"), TEXT("neck_01"), 15.f },
		{ TEXT("upperarm_l"), TEXT("lowerarm_l"), -6.f }, { TEXT("lowerarm_l"), TEXT("hand_l"), -5.f },
		{ TEXT("upperarm_r"), TEXT("lowerarm_r"), -6.f }, { TEXT("lowerarm_r"), TEXT("hand_r"), -5.f },
		{ TEXT("thigh_l"), TEXT("calf_l"), 9.f }, { TEXT("calf_l"), TEXT("foot_l"), 6.5f }, { TEXT("foot_l"), TEXT("ball_l"), 5.f },
		{ TEXT("thigh_r"), TEXT("calf_r"), 9.f }, { TEXT("calf_r"), TEXT("foot_r"), 6.5f }, { TEXT("foot_r"), TEXT("ball_r"), 5.f } };
	TArray<FVector> A, B;
	TArray<float> Rad;
	float UMin = 1e9f, UMax = -1e9f, VSum = 0.f;
	for (const FSeg& G : Segs)
	{
		if (Mesh->GetBoneIndex(G.A) == INDEX_NONE || Mesh->GetBoneIndex(G.B) == INDEX_NONE)
		{
			continue;
		}
		A.Add(Local(Mesh->GetBoneLocation(G.A)));
		B.Add(Local(Mesh->GetBoneLocation(G.B)));
		Rad.Add(G.R * BodyScale);
		for (const FVector& P : { A.Last(), B.Last() })
		{
			UMin = FMath::Min(UMin, P.X);
			UMax = FMath::Max(UMax, P.X);
		}
		VSum += A.Last().Y + B.Last().Y;
	}
	if (A.Num() < 4)
	{
		return;
	}
	// from just under the chin (the neck's end of the trunk) to a hand past the feet, a body's width each side
	const float U0 = Local(Mesh->GetBoneLocation(TEXT("neck_01"))).X + 4.f;
	const float U1 = FMath::Max(UMax, UMin) + 22.f;
	const float UStart = FMath::Min(U0, U1 - 40.f), VMid = VSum / (2.f * A.Num()), Half = 52.f * FMath::Max(BodyScale, 0.8f);
	// a double bed shared: their own blanket reaches only to the mattress's middle on the side the other sleeps, so the two
	// lie under two blankets side by side, not one mound over both (each blanket is built round its own sleeper's body)
	float HalfLo = Half, HalfHi = Half;
	if (bBedShared)
	{
		const float VShare = Local(BedShareMid).Y - VMid;
		if (VShare > 1.f)
		{
			HalfHi = FMath::Clamp(VShare, 24.f, Half);
		}
		else if (VShare < -1.f)
		{
			HalfLo = FMath::Clamp(-VShare, 24.f, Half);
		}
	}
	const int32 NU = 34, NV = 18;
	TArray<float> H;
	H.SetNumZeroed((NU + 1) * (NV + 1));
	for (int32 j = 0; j <= NV; j++)
	{
		for (int32 i = 0; i <= NU; i++)
		{
			const FVector2D P(FMath::Lerp(UStart, U1, i / (float)NU), VMid + FMath::Lerp(-HalfLo, HalfHi, j / (float)NV));
			float Z = 4.f;
			for (int32 k = 0; k < A.Num(); k++)
			{
				const FVector2D a(A[k].X, A[k].Y), b(B[k].X, B[k].Y);
				const FVector2D ab = b - a;
				const float t = FMath::Clamp(FVector2D::DotProduct(P - a, ab) / FMath::Max(ab.SizeSquared(), 1.f), 0.f, 1.f);
				const float d = FVector2D::Distance(P, a + ab * t);
				// the duvet's loft rounds over the body; arms (negative radius) are only just covered (one is under the pillow)
				const float r = Rad[k] > 0.f ? Rad[k] + 8.f : -Rad[k] + 3.f;
				if (d < r)
				{
					const float zc = FMath::Lerp(A[k].Z, B[k].Z, t);
					Z = FMath::Max(Z, zc + FMath::Sqrt(r * r - d * d) * 0.6f);
				}
			}
			// the edges fall to the mattress (and a little over it)
			const float Edge = FMath::Min(FMath::Min((float)j, (float)(NV - j)), (float)(NU - i)) / 2.5f;
			H[j * (NU + 1) + i] = Edge < 1.f ? FMath::Lerp(-4.f, Z, Edge) : Z;
		}
	}
	// soften: a cloth, not a mould
	for (int32 Pass = 0; Pass < 7; Pass++)
	{
		TArray<float> G = H;
		for (int32 j = 1; j < NV; j++)
		{
			for (int32 i = 1; i < NU; i++)
			{
				const int32 k = j * (NU + 1) + i;
				G[k] = FMath::Max(H[k] * 0.4f + (H[k - 1] + H[k + 1] + H[k - NU - 1] + H[k + NU + 1]) * 0.15f, 2.f);
			}
		}
		H = G;
	}
	FMeshDescription MD;
	FStaticMeshAttributes Attr(MD);
	Attr.Register();
	TVertexAttributesRef<FVector3f> Pos = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector3f> Nrm = Attr.GetVertexInstanceNormals();
	const FPolygonGroupID Group = MD.CreatePolygonGroup();
	TArray<FVertexInstanceID> Inst;
	auto At = [&](int32 i, int32 j) { return FVector(FMath::Lerp(UStart, U1, i / (float)NU), VMid + FMath::Lerp(-HalfLo, HalfHi, j / (float)NV), H[j * (NU + 1) + i]); };
	for (int32 j = 0; j <= NV; j++)
	{
		for (int32 i = 0; i <= NU; i++)
		{
			const FVertexID Vx = MD.CreateVertex();
			Pos[Vx] = FVector3f(At(i, j));
			const FVertexInstanceID In = MD.CreateVertexInstance(Vx);
			UVs.Set(In, 0, FVector2f(i / (float)NU * 2.f, j / (float)NV));
			const FVector N = FVector::CrossProduct(At(FMath::Min(i + 1, NU), j) - At(FMath::Max(i - 1, 0), j),
				At(i, FMath::Min(j + 1, NV)) - At(i, FMath::Max(j - 1, 0))).GetSafeNormal();
			Nrm[In] = FVector3f(N.Z < 0.f ? -N : N);
			Inst.Add(In);
		}
	}
	for (int32 j = 0; j < NV; j++)
	{
		for (int32 i = 0; i < NU; i++)
		{
			const FVertexInstanceID a = Inst[j * (NU + 1) + i], b = Inst[j * (NU + 1) + i + 1], c = Inst[(j + 1) * (NU + 1) + i], d = Inst[(j + 1) * (NU + 1) + i + 1];
			// both windings: the linen's material is one-sided, the cloth is seen from above and at its edges from below
			MD.CreateTriangle(Group, { a, c, b });
			MD.CreateTriangle(Group, { b, c, d });
			MD.CreateTriangle(Group, { a, b, c });
			MD.CreateTriangle(Group, { b, d, c });
		}
	}
	// a fresh mesh every time (the old one goes to GC): rebuilding a mesh that is drawn flushes the renderer and hitches
	{
		// never saved or copied into a PIE world, as every runtime-built mesh here
		BlanketMesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		// looked up per blanket, never kept in a static: after a load opens the level again the old pointer was freed (crash)
		UMaterialInterface* Linen = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Academgorodok/Materials/MI_AC_FLinen.MI_AC_FLinen"));
		BlanketMesh->GetStaticMaterials().Add(FStaticMaterial(Linen ? Linen : UMaterial::GetDefaultMaterial(MD_Surface)));
	}
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bMarkPackageDirty = false;
	Params.bBuildSimpleCollision = false;
	// the default commits a copy of the description into the mesh (editor builds), one more for every blanket made
	Params.bCommitMeshDescription = false;
	Params.bFastBuild = true;
	BlanketMesh->BuildFromMeshDescriptions({ &MD }, Params);
	Blanket->SetStaticMesh(BlanketMesh);
	// the field is in the bed's frame (U, V, up) over the mattress's top
	Blanket->SetWorldLocationAndRotation(Top, FRotationMatrix::MakeFromXY(U, V).Rotator());
}

// --- console -----------------------------------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GPeopleReport(TEXT("lyud.People.Report"), TEXT("lyud.People.Report [key]: who does what (or one person in detail)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			if (Args.Num() > 0)
			{
				UE_LOG(LogTemp, Warning, TEXT("People: %s"), *People->Describe(People->FindPerson(Args[0])));
				return;
			}
			UE_LOG(LogTemp, Warning, TEXT("People: %s"), *People->Report());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleOverlaps(TEXT("lyud.People.Overlaps"),
	TEXT("lyud.People.Overlaps [cm]: how many of the people drawn on their feet out of doors stand nearer than cm (45) to another (A/B of lyud.People.Separate)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Warning, TEXT("People: %s"), *People->OverlapReport(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 45.f));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleManner(TEXT("lyud.People.Manner"),
	TEXT("lyud.People.Manner <manner|next|auto>: everybody drawn does this one (fold_arms, phone_call, smoke, umbrella, ...; docs/town_manners.md)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			if (Args.Num() > 0 && Args[0] == TEXT("next") && People->GetManners())
			{
				// the next one in turn (developer mode: a look at each)
				LyudPeople::FManners& M = *People->GetManners();
				const int32 Next = M.Forced == LyudPeople::EManner::Num ? 1 : (int32)M.Forced + 1;
				M.Forced = Next >= LyudPeople::NumManners ? LyudPeople::EManner::Num : (LyudPeople::EManner)Next;
				UE_LOG(LogTemp, Warning, TEXT("People: manner %hs"), M.Forced == LyudPeople::EManner::Num ? "auto" : LyudPeople::MannerName(M.Forced));
				return;
			}
			People->ForceManner(Args.Num() > 0 && Args[0] != TEXT("auto") ? FName(*Args[0]) : NAME_None);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleSkyShow(TEXT("lyud.People.SkyShow"),
	TEXT("lyud.People.SkyShow [seconds] [aurora|rainbow|fireworks]: people out of doors take it that there is something to see in the sky (60 s of fireworks)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			People->SetSkyShow(Args.Num() > 1 ? FName(*Args[1]) : FName(TEXT("fireworks")), 1.f, Args.Num() > 0 ? FCString::Atof(*Args[0]) : 60.f);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleWho(TEXT("lyud.People.Who"), TEXT("lyud.People.Who <key>: somebody's character, habits and manner now."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		if (People && People->GetManners() && People->GetSim() && Args.Num() > 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("People: %s"), UTF8_TO_TCHAR(People->GetManners()->Describe(*People->GetSim(), People->FindPerson(Args[0])).c_str()));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleUnique(TEXT("lyud.People.Unique"),
	TEXT("lyud.People.Unique: everybody seen in the world now by whose model it is; a person seen twice is a bug."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			int32 Twice = 0;
			UE_LOG(LogTemp, Warning, TEXT("People: %s"), *People->InstanceReport(Twice));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleOrder(TEXT("lyud.People.Order"), TEXT("lyud.People.Order <key> <activity> [place]: send someone to do something now."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		if (People && Args.Num() >= 2)
		{
			const bool bOk = People->Order(People->FindPerson(Args[0]), Args[1], Args.Num() > 2 ? Args[2] : FString());
			UE_LOG(LogTemp, Warning, TEXT("People: order %s %s: %s"), *Args[0], *Args[1], bOk ? TEXT("going") : TEXT("can't"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleLookTest(TEXT("lyud.People.LookTest"),
	TEXT("lyud.People.LookTest <key> <yaw deg> [seconds 8] [over shoulder 0|1]: the drawn body looks at a head-high point 2 m away, ")
	TEXT("turned by yaw from its facing (+ = its left); tests of how far the neck, chest and back go (people_lineup.py LINEUP_LOOK)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		ANpcBody* Body = People && Args.Num() >= 2 ? Cast<ANpcBody>(People->GetShownBody(People->FindPerson(Args[0]))) : nullptr;
		if (!Body)
		{
			UE_LOG(LogTemp, Warning, TEXT("People: look test %s: not drawn"), Args.Num() ? *Args[0] : TEXT("?"));
			return;
		}
		const float Yaw = FCString::Atof(*Args[1]);
		const float Seconds = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 8.f;
		const bool bOver = Args.Num() > 3 ? FCString::Atoi(*Args[3]) != 0 : true;
		// the mesh faces +Y in its own space, its left is +X: turn the facing by yaw about up (positive yaw = to its left)
		const FVector Fwd = Body->GetActorForwardVector().RotateAngleAxis(-Yaw, FVector::UpVector);
		const FVector Where = Body->GetActorLocation() + Fwd * 200.f + FVector(0.f, 0.f, 70.f);
		Body->LookAtPoint(Where, Seconds, bOver);
		UE_LOG(LogTemp, Warning, TEXT("People: look test %s yaw %.0f for %.0f s%s"), *Args[0], Yaw, Seconds, bOver ? TEXT(" over shoulder") : TEXT(""));
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleCondition(TEXT("lyud.People.Condition"),
	TEXT("lyud.People.Condition [name 0|1]: switches a condition (rink, rink_busy, walrus, banya: docs/people.md \"Winter play\"; the winter sends them again every few seconds), or lists them."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		if (!People)
		{
			return;
		}
		if (Args.Num() >= 2)
		{
			People->SetCondition(FName(*Args[0]), FCString::Atoi(*Args[1]) != 0);
		}
		for (const TCHAR* Name : { TEXT("rink"), TEXT("rink_busy"), TEXT("walrus"), TEXT("banya") })
		{
			UE_LOG(LogTemp, Warning, TEXT("People: condition %s %s"), Name, People->IsCondition(FName(Name)) ? TEXT("on") : TEXT("off"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPeopleFlats(TEXT("lyud.People.Flats"), TEXT("lyud.People.Flats: who lives where."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World))
		{
			for (const TPair<FString, FString>& F : People->Flats())
			{
				if (!F.Value.IsEmpty())
				{
					UE_LOG(LogTemp, Warning, TEXT("People: %s: %s"), *F.Key, *F.Value);
				}
			}
		}
	}));

#include "Birds/BirdLife.h"
#include "LyudMath.h"
#include "LyudSimUnits.h"
#include "UI/LyudQuests.h"
#include "World/LyudPrefetch.h"
#include "World/LyudSimFiles.h"

#include "BirdSim.h"
#include "BirdHabit.h"
#include "BirdPerches.h"
#include "LyudInventory.h"
#include "People/PeopleLife.h"
#include "Birds/BirdBook.h"
#include "UI/LyudGameScreen.h"
#include "BirdMurmur.h"
#include "BirdNest.h"
#include "Birds/BirdNests.h"
#include "Sea/LyudSea.h"
#include "GameFramework/PhysicsVolume.h"
#include "Birds/BirdActor.h"
#include "Birds/BirdFeeder.h"
#include "Birds/BirdPawn.h"
#include "HeroCharacter.h"
#include "Birds/BirdSpecies.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/LyudSoundscape.h"
#include "LyudSave.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Plants/GameCalendar.h"
#include "Plants/PlantModel.h"
#include "Plants/PlantSpecies.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralPlant.h"
#include "Sky/Ephemeris.h"
#include "Dev/LyudDev.h"
#include "Weather/LyudWeather.h"
#include "Weather/LyudWind.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "../Murmuration/StarlingMesh.h"

using namespace LyudBirds;

namespace
{
	/** The instanced poses, as their meshes are named (SM_<Species>_<Pose>). */
	const TCHAR* const BirdPoseNames[ABirdLifeRenderer::NumPoses] = { TEXT("Perch"), TEXT("Peck"), TEXT("Sleep"), TEXT("Flap0"), TEXT("Flap1"), TEXT("Flap2"), TEXT("Glide") };
}

static TAutoConsoleVariable<int32> CVarBirds(TEXT("lyud.Birds"), 1,
	TEXT("The wild birds of the outdoor map (UBirdLifeSubsystem): 1 on, 0 off (removes them at once)."));
static TAutoConsoleVariable<float> CVarBirdsPopulation(TEXT("lyud.Birds.Population"), 1.f,
	TEXT("Share of each species' population to create (read when the birds start)."));
static TAutoConsoleVariable<int32> CVarBirdsMigration(TEXT("lyud.Birds.Migration"), 1,
	TEXT("1 (default): species away in this month (Content/BirdsData/species.json months) are not there, e.g. no swifts in October; 0: everybody stays."));
static TAutoConsoleVariable<int32> CVarBirdsDoorFlock(TEXT("lyud.Birds.DoorFlock"), 6,
	TEXT("Town pigeons that always feed on the terrace just out of the club's door (read when the birds start; 0: none)."));
static TAutoConsoleVariable<int32> CVarBirdsAnyMap(TEXT("lyud.Birds.AnyMap"), 0,
	TEXT("Start the bird life in any game map, not only Lvl_Scene01."));
static TAutoConsoleVariable<int32> CVarBirdsBodiesPerFrame(TEXT("lyud.Birds.BodiesPerFrame"), 2,
	TEXT("New wild bird bodies made in one frame at most (the others come in the next frames, drawn instanced meanwhile)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarBirdsBodies(TEXT("lyud.Birds.Bodies"), 12,
	TEXT("Most birds near the camera drawn as animated bodies (ABirdActor) at once (graphics levels: View distance)."), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarBirdsIgnorePlayer(TEXT("lyud.Birds.IgnorePlayer"), 0,
	TEXT("1: birds don't perceive the player (close-up screenshots, debugging)."));
static TAutoConsoleVariable<float> CVarBirdsDrawScale(TEXT("lyud.Birds.DrawDistance"), 700.f,
	TEXT("Birds are drawn within this many of their own lengths from the camera (graphics levels: View distance)."), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarBirdsPerchCheck(TEXT("lyud.Birds.PerchCheck"), 1,
	TEXT("1: a perch near the camera goes on the real branch or roof under it (none there: the bird goes elsewhere); 0: off (A/B)."));
static TAutoConsoleVariable<int32> CVarBirdsAvoid(TEXT("lyud.Birds.Avoid"), 1,
	TEXT("1: flying birds swerve round the player and the people near; 0: off (A/B)."));
static TAutoConsoleVariable<int32> CVarBirdsNests(TEXT("lyud.Birds.Nests"), 1,
	TEXT("The breeding year (docs/bird_nests.md): nests, eggs, chicks, fledglings; 0 = none (switching it restarts the bird life; A/B)."));
static TAutoConsoleVariable<int32> CVarBirdsCorvids(TEXT("lyud.Birds.Corvids"), 1,
	TEXT("The crow family's minds and items (docs/corvids.md): 0 = they live like the other birds and their items go (switches while running; tools/bench_systems.sh nocorvids)."));
static TAutoConsoleVariable<int32> CVarBirdsHabits(TEXT("lyud.Birds.Habits"), 1,
	TEXT("The species' signature behaviours near the hero (docs/bird_habits.md): 0 = none (switching it restarts the bird life; A/B)."));
static TAutoConsoleVariable<int32> CVarBirdsSteady(TEXT("lyud.Birds.Steady"), 1,
	TEXT("1: birds fade out at the edge of their draw range and bodies hand over with some slack; 0: the old hard cuts (A/B of popping)."));

namespace
{

	EBirdActivity ToActivity(LyudBirds::EAct A) { return (EBirdActivity)(uint8)A; }

	/** The sim's species ids as FNames, by species index: made once per Start (FillSpeciesFromTable), so the row and the
	 *  info of a bird are not an FName hashed from a std::string on every ask. Only read after that (game thread). */
	TArray<FName> BirdLifeSpeciesNames;

	void BirdLifeCacheSpeciesNames()
	{
		const std::vector<FSpecies>& Table = SpeciesTable();
		BirdLifeSpeciesNames.Reset((int32)Table.size());
		for (const FSpecies& Sp : Table)
		{
			BirdLifeSpeciesNames.Add(FName(Sp.Id.c_str()));
		}
	}

	FName BirdLifeSpeciesName(int32 Species)
	{
		return BirdLifeSpeciesNames.IsValidIndex(Species) ? BirdLifeSpeciesNames[Species] : FName(SpeciesTable()[Species].Id.c_str());
	}

	/** Our species row (the ecology), and the species thread's (size, wingbeat, months). */
	const FBirdSpecies* BirdLifeRow(int32 Species)
	{
		return UBirdSpeciesLibrary::Find(BirdLifeSpeciesName(Species));
	}

	bool BirdLifeIsConifer(FName Species)
	{
		static const FName Names[] = { TEXT("ScotsPine"), TEXT("NorwaySpruce"), TEXT("DunePine"), TEXT("Juniper"), TEXT("SiberianDwarfPine") };
		for (const FName& N : Names)
		{
			if (Species == N)
			{
				return true;
			}
		}
		return false;
	}

	/** The body's animation state for what a bird does. */
	EBirdState BodyState(const FBird& B, const FSpecies& S)
	{
		// in a habit of its species: the clip the habit names, until it has one of its own (docs/bird_habits.md)
		if (B.Habit != 0 && !IsAirborne(B.Act) && B.Act != LyudBirds::EAct::Forage)
		{
			const char* Clip = LyudBirds::HabitDef((LyudBirds::EHabit)B.Habit).Clip;
			const auto Is = [Clip](const char* Name) { return FCStringAnsi::Strcmp(Clip, Name) == 0; };
			if (Is("Preen") || Is("WingsOut")) return EBirdState::Preen;
			if (Is("Peck")) return EBirdState::Peck;
			if (Is("Look")) return EBirdState::Look;
			if (Is("Call")) return EBirdState::Perch;
			if (Is("Walk")) return EBirdState::Walk;
			if (Is("Hop")) return EBirdState::Hop;
		}
		switch (B.Act)
		{
		case LyudBirds::EAct::Sleep: return EBirdState::Sleep;
		case LyudBirds::EAct::Perch: return EBirdState::Perch;
		case LyudBirds::EAct::Preen: return EBirdState::Preen;
		case LyudBirds::EAct::Forage: return S.bHops ? EBirdState::Hop : EBirdState::Walk;
		case LyudBirds::EAct::Peck: return EBirdState::Peck;
		case LyudBirds::EAct::Swim: return EBirdState::Perch;
		case LyudBirds::EAct::Watch: return B.Alert > 0.5f ? EBirdState::Alert : EBirdState::Look;
		case LyudBirds::EAct::Takeoff: return EBirdState::Takeoff;
		case LyudBirds::EAct::Land: return EBirdState::Land;
		case LyudBirds::EAct::Soar: return EBirdState::Glide;
		case LyudBirds::EAct::Eat: return EBirdState::Eat;
		default: return EBirdState::Fly;
		}
	}
}

namespace
{
	/** A swift clinging to a wall (FWorld::Cling: facing it, under the ledge): drawn upright against it, belly to the wall,
	 *  not standing level on nothing a hand's breadth out from it. Degrees nose up; 0 for any other bird. */
	float ClingPitch(const LyudBirds::FWorld& World, const FBird& B, const FSpecies& S)
	{
		if (!S.bClings || IsAirborne(B.Act) || B.Act == LyudBirds::EAct::Eat || B.Act == LyudBirds::EAct::Approach || B.Site < 0 || B.Site >= (int32)World.Sites.size() || IsGroundHabitat(World.Sites[B.Site].Kind))
		{
			return 0.f;
		}
		return 75.f;
	}

	/** Sitting on the sea at its level (as DrawPos floats it): drawn down to its water line, the legs tucked. */
	bool Afloat(const LyudBirds::FWorld& World, const FBird& B)
	{
		return !IsAirborne(B.Act) && B.Site >= 0 && B.Site < (int32)World.Sites.size() && World.Sites[B.Site].Kind == EHabitat::Sea
			&& FMath::Abs(B.Pos.Z - World.SeaZ) < 0.3f;
	}

	/** How deep it floats, times its hips' height over its feet: a gull rides high, a cormorant low. */
	float FloatDepth(const FSpecies& S)
	{
		return S.Id == "Cormorant" ? 1.f : (S.Flight == EFlight::FlapGlide && !S.bPredator ? 0.65f : 0.8f);
	}
}

// --- the subsystem ------------------------------------------------------------------------------------

UBirdLifeSubsystem::UBirdLifeSubsystem() = default;
UBirdLifeSubsystem::~UBirdLifeSubsystem() = default;

UBirdLifeSubsystem* UBirdLifeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBirdLifeSubsystem>() : nullptr;
}

bool UBirdLifeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UBirdLifeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBirdLifeSubsystem, STATGROUP_Tickables);
}

void UBirdLifeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const bool bMap = InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")) || CVarBirdsAnyMap.GetValueOnGameThread() != 0;
	bWantStart = bMap;
	StartDelay = 0.5f;      // the forests scatter their trees in their own BeginPlay
	// registered now, once per world, so the load (next tick) reaches SavedTrust before Start() reads it
	if (ULyudSaveSubsystem* Save = bMap ? ULyudSaveSubsystem::Get(&InWorld) : nullptr)
	{
		Save->RegisterSaveObject(TEXT("BirdLife"), this);
		Save->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncTrust(false); });
		Save->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncTrust(true); });
	}
}

void UBirdLifeSubsystem::Deinitialize()
{
	// the save subsystem outlives the level: its hooks go with this world
	if (ULyudSaveSubsystem* Save = GetWorld() ? ULyudSaveSubsystem::Get(GetWorld()) : nullptr)
	{
		Save->OnAfterLoad.RemoveAll(this);
		Save->OnBeforeSave.RemoveAll(this);
	}
	Stop();
	Super::Deinitialize();
}

bool UBirdLifeSubsystem::Start()
{
	UWorld* World = GetWorld();
	TPimplPtr<LyudBirds::FWorld> W = MakePimpl<LyudBirds::FWorld>();
	W->ReadFileFn = &LyudSimFiles::Read;     // the engine's file layer, not std::ifstream (docs/packaging.md F2)
	if (!W->LoadHabitats(LyudSimFiles::ContentDir(TEXT("BirdsData"))))
	{
		UE_LOG(LogTemp, Warning, TEXT("BirdLife: %s"), UTF8_TO_TCHAR(W->LastError.c_str()));
		return false;
	}
	Sim = MoveTemp(W);
	StartCount++;
	LyudBirds::FWorld& S = *Sim;
	S.Opt.PopulationScale = FMath::Max(0.f, CVarBirdsPopulation.GetValueOnGameThread());
	S.Opt.Seed = 20261024u;
	S.Opt.bNests = CVarBirdsNests.GetValueOnGameThread() != 0;
	S.Opt.bCorvids = CVarBirdsCorvids.GetValueOnGameThread() != 0;
	S.Opt.bHabits = CVarBirdsHabits.GetValueOnGameThread() != 0;

	FillSpeciesFromTable();
	S.Opt.bMigration = CVarBirdsMigration.GetValueOnGameThread() != 0;

	AddRealTrees();
	// the cable car's two ropes (bird_habitats.py, pieces of ~15-20 m along the old line): the line was rebuilt (ALyudCableway)
	// and a haul rope runs all day, so a bird there sat on air; the Academgorodok's wires (ALyudWires) are pieces of 4 m at most
	for (FSite& Site : S.Sites)
	{
		if (Site.Kind == EHabitat::Wire && (Site.B - Site.A).Len() > 5.f)
		{
			Site.Flags |= 8;
		}
	}
	S.RemoveSites(8);
	// a perch near the camera goes on the real thing: a branch of the drawn tree, the roof or rail under it; none there is
	// a spot in the air (a crown's guessed volume between bare twigs), and the bird goes elsewhere
	Perches = MakeShared<FBirdPerches>();
	PerchFn = [this, World](const FBird& B, const FSite& Site, LyudBirds::V3& Spot) -> int
	{
		if (Site.Kind == EHabitat::Wire)
		{
			return 1;            // the wires are drawn from the same file the sites come from (ALyudWires)
		}
		const float Len = SpeciesTable()[B.Species].Length * 100.f;
		Perches->SetBird(0.25f, FMath::Clamp(Len * 0.22f, 1.5f, 12.f), Len * 0.2f, Len * 0.3f);
		const bool bTree = Site.Kind == EHabitat::Broadleaf || Site.Kind == EHabitat::Conifer || Site.Kind == EHabitat::Garden;
		FBirdPerches::FPerch Out;
		bool bUnknown = false;
		if (Perches->FindNear(World, LyudSimUnits::ToUE(Spot), bTree ? FMath::Max(150.f, Site.Radius * 60.f) : 120.f, bTree, Out, &bUnknown))
		{
			Spot = LyudSimUnits::FromUE<LyudBirds::V3>(Out.Point);
			if (Renderer)
			{
				Renderer->NoteBranch(B.Id, Out.Axis, Out.Dir, Out.bBranch ? Out.Radius : 0.f);
			}
			return 1;
		}
		return bUnknown ? -1 : 0;
	};
	S.Perch = PerchFn;

	// the player's usual place: the club's door, at the map's origin (face y from the habitat file)
	S.Opt.Focus = LyudBirds::V3(0.f, 12.f, 0.f);
	if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		S.Opt.Focus = LyudSimUnits::FromUE<LyudBirds::V3>(Pawn->GetActorLocation());
	}
	S.Opt.FocusShare = 0.2f;
	S.Probe = [World](float X, float Y, float& Z)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdGround), false);
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		const FVector From(X * 100.0, Y * 100.0, 15000.0), To(X * 100.0, Y * 100.0, -6000.0);
		// not on a cabin, the train or a boat passing under: it would sit in the air when that has gone
		if (FBirdPerches::TraceStill(World, Hit, From, To, Q))
		{
			Z = (float)Hit.ImpactPoint.Z * 0.01f;
			return Z > -42.9f;
		}
		return false;
	};
	SightKept.Reset();
	SightKeptNext = 0;
	S.Sight = [this, World](const LyudBirds::V3& From, const LyudBirds::V3& To)
	{
		// The same line asked again within 0.14 s gets the same answer without a trace (as the sim itself keeps a near
		// bird's line to the player's eye for 0.15 s): a bird on a twig or a roof that looks for a cat it cannot see
		// asked every frame it thinks, which near the camera is every frame, each bird a trace through the whole town.
		// The same line: both ends where they were, to 5 cm at the bird and 15 cm at what it looks at (a cat walking).
		const FVector SightFrom = LyudSimUnits::ToUE(From), SightTo = LyudSimUnits::ToUE(To);
		const double SightNow = World->GetTimeSeconds();
		int32 SpareSlot = INDEX_NONE;
		for (int32 KeptIndex = 0; KeptIndex < SightKept.Num(); KeptIndex++)
		{
			const FSightKept& Kept = SightKept[KeptIndex];
			if (Kept.Until <= SightNow || Kept.Until > SightNow + 1.0)
			{
				SpareSlot = KeptIndex;       // run out (or left from before the clock was set back): its place is free
			}
			else if (FVector::DistSquared(Kept.From, SightFrom) < 25.0 && FVector::DistSquared(Kept.To, SightTo) < 225.0)
			{
				return Kept.bClear;
			}
		}
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdSight), false);
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		const bool bSightClear = !World->LineTraceSingleByChannel(Hit, SightFrom, SightTo, ECC_Visibility, Q);
		// 64 lines at most (a flock in a tree over a cat is a few dozen): past that the oldest written goes first
		constexpr int32 MaxSightKept = 64;
		if (SpareSlot == INDEX_NONE)
		{
			if (SightKept.Num() < MaxSightKept)
			{
				SpareSlot = SightKept.AddDefaulted();
			}
			else
			{
				SightKeptNext = (SightKeptNext + 1) % MaxSightKept;
				SpareSlot = SightKeptNext;
			}
		}
		FSightKept& Slot = SightKept[SpareSlot];
		Slot.From = SightFrom;
		Slot.To = SightTo;
		Slot.Until = SightNow + 0.14;      // (a little under the sim's own 0.15 s: its next look at the player is a new trace)
		Slot.bClear = bSightClear;
		return bSightClear;
	};
	UpdateClock();
	S.Populate();
	AddDoorFlock();
	SyncTrust(false);

	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	Renderer = World->SpawnActor<ABirdLifeRenderer>(P);
	Renderer->Setup(S);
	if (S.Nesting())
	{
		NestRenderer = World->SpawnActor<ABirdNestRenderer>(P);
	}
	UE_LOG(LogTemp, Display, TEXT("BirdLife: %d birds of %d species in %d groups on %d sites; sun %.2f..%.2f"), (int32)S.Birds.size(),
		(int32)SpeciesTable().size(), (int32)S.Groups.size(), (int32)S.Sites.size(), S.Sunrise, S.Sunset);
	return true;
}

/** The species thread's table: real sizes and wingbeats; who is away this month (lyud.Birds.Migration). */
void UBirdLifeSubsystem::FillSpeciesFromTable()
{
	BirdLifeCacheSpeciesNames();
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	SpeciesMonth = Now.GetMonth();
	bMonthTurned = false;
	for (int32 I = 0; I < (int32)SpeciesTable().size(); I++)
	{
		FSpecies& Sp = MutableSpeciesTable()[I];
		if (const FBirdSpecies* R = BirdLifeRow(I))
		{
			Sp.Length = R->LengthM();
			Sp.Mass = R->MassG * 0.001f;
			Sp.Wingbeat = R->WingbeatHz;
			Sp.bMigrant = !R->IsPresentIn(Now.GetMonth());
			// late stragglers (species.json): their days of leaving in this year
			Sp.Stragglers = R->Stragglers;
			if (R->Stragglers > 0 && R->StragglersFrom > 0 && R->StragglersUntil > 0)
			{
				auto Doy = [&Now](int32 MonthDay) { return (float)FDateTime(Now.GetYear(), MonthDay / 100, MonthDay % 100).GetDayOfYear(); };
				Sp.LeaveFrom = Doy(R->StragglersFrom);
				Sp.LeaveUntil = Doy(R->StragglersUntil);
			}
			// a rare species kept to one corner of the map (species.json "range", map metres)
			if (R->RangeR > 0.f)
			{
				const LyudBirds::V3 At = LyudSimUnits::FromUE<LyudBirds::V3>(ULyudQuests::Frame().ToWorld(R->RangeAt));
				Sp.bRanged = true;
				Sp.RangeX = At.X;
				Sp.RangeY = At.Y;
				Sp.RangeR = R->RangeR;
				if (R->RangePopulation > 0)
				{
					Sp.Population = R->RangePopulation;
				}
				if (R->RangeFlockMin > 0 && R->RangeFlockMax >= R->RangeFlockMin)
				{
					Sp.FlockMin = R->RangeFlockMin;
					Sp.FlockMax = R->RangeFlockMax;
				}
				if (R->RangeHomeM > 0.f)
				{
					Sp.HomeRange = R->RangeHomeM;
				}
			}
		}
		else
		{
			Sp.Population = 0;      // not in species.json (yet): no body to draw it with
		}
	}
}

/**
 * Asks ULyudPrefetch for what ABirdLifeRenderer::Setup loads: every species' pose meshes, then the winter and female
 * materials where a species has them this month. True once all of it is in memory (or doesn't exist): Setup's
 * LoadObjects then only find them, instead of reading ~250 packages in the frame the birds start.
 */
bool UBirdLifeSubsystem::PrefetchPoses()
{
	bool bAll = true;
	const int32 Month = UGameCalendar::NowIn(GetWorld()).GetMonth();
	// asked of the disk once per package: a pose or a plumage that was never made is not asked for (no failed load)
	auto Exists = [this](const FString& Package)
	{
		if (PlumageMissing.Contains(Package))
		{
			return false;
		}
		if (!PlumageThere.Contains(Package))
		{
			if (!FPackageName::DoesPackageExist(Package))
			{
				PlumageMissing.Add(Package);
				return false;
			}
			PlumageThere.Add(Package);
		}
		return true;
	};
	for (const FSpecies& Sp : SpeciesTable())
	{
		const FName Id(Sp.Id.c_str());
		if (!UBirdSpeciesLibrary::HasPose(Id, TEXT("Perch")))
		{
			continue;   // drawn with the placeholder
		}
		const FString N = Id.ToString();
		bool bMeshes = true;
		for (const TCHAR* Pose : BirdPoseNames)
		{
			const FString Package = FString::Printf(TEXT("/Game/Birds/%s/SM_%s_%s"), *N, *N, Pose);
			if (Exists(Package))
			{
				bMeshes &= ULyudPrefetch::Ready(this, FString::Printf(TEXT("%s.SM_%s_%s"), *Package, *N, Pose));
			}
		}
		bAll &= bMeshes;
		const FBirdSpecies* R = UBirdSpeciesLibrary::Find(Id);
		const bool bWinter = R && R->InWinterPlumage(Month);
		const bool bFemale = R && R->bFemalePlumage;
		if (!bMeshes || (!bWinter && !bFemale))
		{
			continue;
		}
		// the plumages are named after the meshes' own materials: only known once the meshes are in
		const TCHAR* const Suffixes[3] = { bWinter && bFemale ? TEXT("_FemaleWinter") : nullptr, bFemale ? TEXT("_Female") : nullptr, bWinter ? TEXT("_Winter") : nullptr };
		for (const TCHAR* Pose : BirdPoseNames)
		{
			const UStaticMesh* Mesh = FindObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Birds/%s/SM_%s_%s.SM_%s_%s"), *N, *N, Pose, *N, Pose));
			if (!Mesh)
			{
				continue;
			}
			for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
			{
				if (!Slot.MaterialInterface)
				{
					continue;
				}
				for (const TCHAR* Sfx : Suffixes)
				{
					if (!Sfx)
					{
						continue;
					}
					const FString Name = Slot.MaterialInterface->GetName() + Sfx;
					const FString Package = FString::Printf(TEXT("/Game/Birds/%s/%s"), *N, *Name);
					if (Exists(Package))
					{
						bAll &= ULyudPrefetch::Ready(this, Package + TEXT(".") + Name);
					}
				}
			}
		}
	}
	return bAll;
}

/** Town pigeons that always feed on the terrace a few steps out of the club's door (to try the feed on). */
void UBirdLifeSubsystem::AddDoorFlock()
{
	const int32 Count = CVarBirdsDoorFlock.GetValueOnGameThread();
	const int32 Sp = FindSpecies("FeralPigeon");
	if (Count <= 0 || Sp < 0)
	{
		return;
	}
	// on the slab path ~14 m out of the door, where they show against the pale concrete (the grass beside it hides
	// them); map X -1.93, Y +13.6, the portal face at Unreal Y 790
	FVector At(-193.0, 2150.0, 0.0);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdDoorFlock), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 3000.0), At - FVector(0.0, 0.0, 3000.0), ECC_Visibility, Q))
	{
		At = Hit.ImpactPoint;
	}
	const int32 First = Sim->AddFlock(Sp, LyudSimUnits::FromUE<LyudBirds::V3>(At), Count, 1.1f);
	UE_LOG(LogTemp, Display, TEXT("BirdLife: %d pigeons by the club's door (ids %d..%d) at %s"), Count, First, First + Count - 1, *At.ToString());
}

/** A bird life with no birds and no map (a test level), for SpawnBird. */
bool UBirdLifeSubsystem::StartEmpty(float GroundZ)
{
	UWorld* World = GetWorld();
	Sim = MakePimpl<LyudBirds::FWorld>();
	StartCount++;
	LyudBirds::FWorld& S = *Sim;
	FillSpeciesFromTable();
	S.Opt.PopulationScale = 0.f;
	S.Opt.bPredators = false;
	S.NoGridZ = GroundZ;
	S.Probe = [World](float X, float Y, float& Z)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdGround), false);
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		if (World->LineTraceSingleByChannel(Hit, FVector(X * 100.0, Y * 100.0, 15000.0), FVector(X * 100.0, Y * 100.0, -6000.0), ECC_Visibility, Q))
		{
			Z = (float)Hit.ImpactPoint.Z * 0.01f;
			return true;
		}
		return false;
	};
	UpdateClock();
	S.Populate();
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	Renderer = World->SpawnActor<ABirdLifeRenderer>(P);
	Renderer->Setup(S);
	bWantStart = false;
	bStarted = true;
	UE_LOG(LogTemp, Display, TEXT("BirdLife: started empty (no outdoor map) for test birds"));
	return true;
}

int32 UBirdLifeSubsystem::SpawnBird(FName Species, FVector Location)
{
	const int32 Sp = FindSpecies(TCHAR_TO_UTF8(*Species.ToString()));
	if (Sp < 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("BirdLife: no species %s"), *Species.ToString());
		return -1;
	}
	if (!Sim && !StartEmpty((float)Location.Z * 0.01f))
	{
		return -1;
	}
	const int32 Id = Sim->AddBird(Sp, LyudSimUnits::FromUE<LyudBirds::V3>(Location));
	UE_LOG(LogTemp, Display, TEXT("BirdLife: bird %d, a %s, at %s"), Id, *Species.ToString(), *Location.ToString());
	return Id;
}

void UBirdLifeSubsystem::Stop()
{
	PerchFn = nullptr;
	Perches.Reset();
	if (Renderer)
	{
		Renderer->Destroy();
		Renderer = nullptr;
	}
	if (NestRenderer)
	{
		NestRenderer->Destroy();
		NestRenderer = nullptr;
	}
	SyncTrust(true);       // a restart keeps the trust earned since the last save
	Sim.Reset();
	// by bird id: after a restart the same id is another bird (it would inherit the watching time)
	HabitWatch.Reset();
	HabitWatchTimer = 0.f;
	bPosesReady = false;   // asked again before the next start (a month on, another plumage)
	PosePoll = 0.f;
	bStarted = false;
	bClockSeen = false;
	SunDay = -1;           // the next world is new: its sun times and day of the year are set again by its first clock
}

/** The forests' and hero plants' real crowns replace the guessed tree sites of bird_habitats.json. */
void UBirdLifeSubsystem::AddRealTrees()
{
	UWorld* World = GetWorld();
	LyudBirds::FWorld& S = *Sim;
	int32 Forests = 0, Plants = 0;
	for (TActorIterator<AProceduralForest> It(World); It; ++It)
	{
		Forests += It->NumTrees();
	}
	for (TActorIterator<AProceduralPlant> It(World); It; ++It)
	{
		Plants++;
	}
	if (Forests == 0 && Plants == 0)
	{
		return;          // a map without the real forests: keep the guesses
	}
	S.RemoveSites(1 | 2);
	const float Day = UGameCalendar::DayOfYear(UGameCalendar::NowIn(World));
	// streets nearby make a tree a garden tree (town birds)
	TSet<FIntPoint> StreetCells;
	for (const FSite& Site : S.Sites)
	{
		if (Site.Kind == EHabitat::Street || Site.Kind == EHabitat::Roof)
		{
			StreetCells.Add(FIntPoint(FMath::FloorToInt(Site.A.X / 40.f), FMath::FloorToInt(Site.A.Y / 40.f)));
		}
	}
	auto NearStreet = [&](float X, float Y)
	{
		const FIntPoint C(FMath::FloorToInt(X / 40.f), FMath::FloorToInt(Y / 40.f));
		return StreetCells.Contains(C) || StreetCells.Contains(C + FIntPoint(1, 0)) || StreetCells.Contains(C + FIntPoint(-1, 0))
			|| StreetCells.Contains(C + FIntPoint(0, 1)) || StreetCells.Contains(C + FIntPoint(0, -1));
	};
	auto AddCrown = [&](FName Species, const FVector& Base, float Scale, const FPlantSummary& Sum, int32 Capacity)
	{
		if (Sum.Height < 2.f || Sum.Vigour <= 0.f)
		{
			return;
		}
		FSite Site;
		const LyudBirds::V3 P = LyudSimUnits::FromUE<LyudBirds::V3>(Base);
		Site.Kind = BirdLifeIsConifer(Species) ? EHabitat::Conifer : (NearStreet(P.X, P.Y) ? EHabitat::Garden : EHabitat::Broadleaf);
		const float Low = Sum.CrownBaseHeight, High = Sum.Height;
		Site.A = P + LyudBirds::V3(0.f, 0.f, (Low + (High - Low) * 0.6f) * Scale);
		Site.B = Site.A;
		Site.Radius = FMath::Max(0.6f, Sum.CrownRadius * 0.65f * Scale);
		Site.Capacity = Capacity;
		S.AddSite(Site);
	};
	// one crown per ~22 m cell is plenty for perches, and keeps the site list small
	TSet<FIntPoint> Taken;
	TMap<TPair<FName, int32>, FPlantSummary> Cache;
	int32 Added = 0;
	for (TActorIterator<AProceduralForest> It(World); It; ++It)
	{
		It->ForEachTree([&](FName Species, const FTransform& Xf, float Age)
		{
			const FVector L = Xf.GetLocation();
			const FIntPoint Cell(FMath::FloorToInt(L.X / 2200.0), FMath::FloorToInt(L.Y / 2200.0));
			if (Taken.Contains(Cell))
			{
				return;
			}
			const FPlantSpecies* Sp = PlantSpeciesLibrary::Find(Species);
			if (!Sp)
			{
				return;
			}
			Taken.Add(Cell);
			const TPair<FName, int32> Key(Species, FMath::RoundToInt(Age));
			const FPlantSummary* Sum = Cache.Find(Key);
			if (!Sum)
			{
				Sum = &Cache.Add(Key, PlantModel::Summary(*Sp, 1, Age, Day));
			}
			AddCrown(Species, L, (float)Xf.GetScale3D().Z, *Sum, 6);
			Added++;
		});
	}
	for (TActorIterator<AProceduralPlant> It(World); It; ++It)
	{
		AddCrown(It->Species, It->GetActorLocation(), (float)It->GetActorScale3D().Z, It->GetSummary(), 4);
		Added++;
	}
	UE_LOG(LogTemp, Display, TEXT("BirdLife: %d tree crowns from %d forest trees and %d plants"), Added, Forests, Plants);
}

void UBirdLifeSubsystem::UpdateClock()
{
	LyudBirds::FWorld& S = *Sim;
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const float Was = S.Hour;
	S.Hour = LyudMath::DayHour(Now);
	float Jump = FMath::Abs(S.Hour - Was);
	Jump = FMath::Min(Jump, 24.f - Jump);
	bool bJumped = bClockSeen && Jump > 0.25f;
	const int32 Day = Now.GetDayOfYear() + Now.GetYear() * 400;
	if (Day != SunDay)
	{
		// a whole day or more skipped at the same hour (or a step back to another date) is a jump too: only the clock
		// running on past midnight is not
		if (bClockSeen && SunDay >= 400)
		{
			const FDateTime PrevDate = FDateTime(SunDay / 400, 1, 1) + FTimespan::FromDays(SunDay % 400 - 1);
			const double Days = (FDateTime(Now.GetYear(), Now.GetMonth(), Now.GetDay()) - PrevDate).GetTotalDays();
			bJumped |= !(FMath::IsNearlyEqual(Days, 1.0, 0.01) && S.Hour < Was);
		}
		SunDay = Day;
		bMonthTurned = SpeciesMonth != 0 && Now.GetMonth() != SpeciesMonth;
		LyudEphemeris::TownSunTimes(Now, S.Sunrise, S.Sunset);
		S.DayOfYear = UGameCalendar::DayOfYear(Now);
		S.Year = Now.GetYear();
	}
	bClockSeen = true;
	if (bJumped)
	{
		S.Resettle();
		UE_LOG(LogTemp, Display, TEXT("BirdLife: the clock jumped %.2f h -> %.2f h; birds resettled"), Was, S.Hour);
	}
}

void UBirdLifeSubsystem::UpdatePlayer(float DeltaTime)
{
	LyudBirds::FWorld& S = *Sim;
	LyudBirds::FPlayer& P = S.Player;
	const UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	P.bPresent = Pawn != nullptr && CVarBirdsIgnorePlayer.GetValueOnGameThread() == 0;
	if (!Pawn)
	{
		return;
	}
	const ACharacter* Char = Cast<ACharacter>(Pawn);
	const float Half = Pawn->GetSimpleCollisionHalfHeight();
	P.Feet = LyudSimUnits::FromUE<LyudBirds::V3>(Pawn->GetActorLocation() - FVector(0.0, 0.0, Half));
	P.Vel = LyudSimUnits::FromUE<LyudBirds::V3>(Pawn->GetVelocity());
	P.bCrouched = Char && Char->bIsCrouched;
	// the hero's own eyes and look, never the camera's (a side camera, a camera flight or a cut is not the hero turning)
	FVector Eye = Pawn->GetPawnViewLocation();
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
	{
		Eye = Hero->EyeLocation();
	}
	const FRotator View = Pawn->GetControlRotation();
	P.Eye = LyudSimUnits::FromUE<LyudBirds::V3>(Eye);
	// a scripted run (lyud.Birds.TestRun): the birds see the player run, whatever the pawn does
	if (TestRunUntil > World->GetTimeSeconds())
	{
		const FVector To = TestRunTarget - TestRunFeet;
		const FVector Dir = FVector(To.X, To.Y, 0.0).GetSafeNormal();
		if (To.Size2D() > 50.0)
		{
			TestRunFeet += Dir * TestRunSpeed * DeltaTime;
		}
		P.Feet = LyudSimUnits::FromUE<LyudBirds::V3>(TestRunFeet);
		P.Eye = LyudSimUnits::FromUE<LyudBirds::V3>(TestRunFeet + FVector(0.0, 0.0, 165.0));
		P.Vel = To.Size2D() > 50.0 ? LyudSimUnits::FromUE<LyudBirds::V3>(Dir * TestRunSpeed) : LyudBirds::V3();
		P.bCrouched = false;
	}
	P.Facing = LyudSimUnits::FromUE<LyudBirds::V3>(View.Vector() * 100.0);
	// how fast the view turns (deg/s), smoothed a little so a single jerky frame doesn't count
	if (DeltaTime > 0.f)
	{
		const FRotator D = (View - LastView).GetNormalized();
		const float Rate = FMath::Sqrt(FMath::Square(D.Yaw) + FMath::Square(D.Pitch)) / DeltaTime;
		TurnRate = FMath::Lerp(TurnRate, Rate, FMath::Min(1.f, DeltaTime / 0.08f));
	}
	LastView = View;
	P.TurnRate = TurnRate;
	// the hand: SetOffer keeps it out while it is called
	const double Now = World->GetTimeSeconds();
	if (bOffer && Now - LastOfferTime > 0.3)
	{
		bOffer = false;
	}
	P.bOffer = bOffer;
	// feed in the hand (the bag carried, or a handful held out): birds that like it notice it from their distance and come
	FName Held = bOffer ? OfferFood : FName();
	if (Held.IsNone() && !Pawn->IsHidden())
	{
		if (const ULyudInventory* Inv = ULyudInventory::Get(this))
		{
			const FName Item = Inv->EquippedItem();
			const FLyudItemDef* Def = Item.IsNone() ? nullptr : ULyudInventory::FindDef(Item);
			Held = Def && Def->Kind == ELyudItemKind::Feed ? Item : FName();
		}
	}
	P.bFeed = !Held.IsNone();
	if (P.bFeed && Held != FeedLiked)
	{
		LyudBirdFeeds::LikeTable(Held, P.OfferLike);
		FeedLiked = Held;
	}
	// the palm where it is now (a bird on it stands on the hand, not 0.1 s behind it); the hand's speed is read from the
	// smoothed points (SetOffer)
	P.Palm = LyudSimUnits::FromUE<LyudBirds::V3>(bOffer && !PalmNow.IsZero() ? PalmNow : LastPalm);
	P.HandSpeed = HandSpeed;
	// LOD and drawing follow the real camera; perception the hero's eyes (the bird near the hero thinks every frame too)
	S.Camera = PC && PC->PlayerCameraManager ? LyudSimUnits::FromUE<LyudBirds::V3>(PC->PlayerCameraManager->GetCameraLocation()) : P.Eye;
	// the player is a bird: also one no bird of this life stands for (a loaded game, a friend called back that has
	// gone away, Bird.Become), or every bird fled from it as from a person walking through the air
	P.bClaimedBird = Pawn->IsA(ABirdPawn::StaticClass());
	if (!P.bClaimedBird)
	{
		for (const FBird& B : S.Birds)
		{
			if (B.Act == LyudBirds::EAct::Claimed)
			{
				P.bClaimedBird = true;
				break;
			}
		}
	}
}

struct FBirdDispatchBuffers
{
	std::vector<LyudBirds::FEvent> Events;
	std::vector<FNestEvent> NestEvents;
	std::vector<LyudBirds::FHabitEvent> HabitEvents;
	/** Habit events a handler made during the last dispatch, kept over FWorld::Step (which starts the list afresh). */
	std::vector<LyudBirds::FHabitEvent> HabitPending;
};

void UBirdLifeSubsystem::Tick(float DeltaTime)
{
	if (CVarBirds.GetValueOnGameThread() == 0)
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
		if (!bWantStart)
		{
			return;
		}
		// the species' pose meshes load in the background meanwhile; the birds start once they are in (or after 8 s
		// anyway: Setup then loads what is still missing on the spot, as it always did)
		PosePoll -= DeltaTime;
		if (!bPosesReady && PosePoll <= 0.f)
		{
			PosePoll = 0.2f;
			bPosesReady = PrefetchPoses();
		}
		if (StartDelay > 0.f || (!bPosesReady && StartDelay > -8.f))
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
	LyudBirds::FWorld& S = *Sim;
	// lyud.Birds.Nests switched while running (the benchmark's passes): start over with or without them
	if ((CVarBirdsNests.GetValueOnGameThread() != 0) != S.Opt.bNests || (CVarBirdsHabits.GetValueOnGameThread() != 0) != S.Opt.bHabits)
	{
		Stop();
		bWantStart = true;
		return;
	}
	if ((CVarBirdsCorvids.GetValueOnGameThread() != 0) != S.Opt.bCorvids)
	{
		S.SetCorvids(CVarBirdsCorvids.GetValueOnGameThread() != 0);
	}
	UpdateClock();
	UpdatePlayer(DeltaTime);
	// a new month (midnight, or days slept or skipped): who is away and who is back, the stragglers, the plumage are the
	// month's; the birds are made again for it (the same ids are the same birds, their trust goes back on). Not under a
	// bird the player flies or one coming to the hand: then a frame later.
	if (bMonthTurned && !S.Player.bClaimedBird && S.Summoned < 0 && S.Approacher < 0)
	{
		UE_LOG(LogTemp, Display, TEXT("BirdLife: a new month; the birds are made again for it"));
		Stop();
		bWantStart = true;
		StartDelay = 0.f;
		return;
	}
	// the sea's level now (the tide): swimmers float on it, gulls and waders follow it over the sand
	SeaSearch -= DeltaTime;
	if (!Sea.IsValid() && SeaSearch <= 0.f)
	{
		SeaSearch = 1.f;     // the hall and test maps have none: look again once a second, not every frame
		TActorIterator<ALyudSea> It(GetWorld());
		Sea = It ? *It : nullptr;
	}
	S.SeaZ = Sea.IsValid() ? (float)Sea->SeaLevel() * 0.01f : S.MeanSeaZ;
	// the wind (the weather's mean at 10 m): flying birds drift with it, in a gale the small ones keep to the lee
	if (const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(this))
	{
		const FVector W = Wind->GetMeanWind();
		S.Wind = LyudBirds::V3((float)W.X, (float)W.Y, 0.f);
		S.Gustiness = Wind->GetGustiness();
	}
	// the rain and the air's temperature (birds sing little in rain and in the midday heat); it changes slowly
	WeatherTimer -= DeltaTime;
	if (WeatherTimer <= 0.f)
	{
		WeatherTimer = 5.f;
		if (const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(this))
		{
			const FLyudWeatherState State = Weather->GetState();
			S.Rain = State.PrecipRate;   // mm/h of falling water, snow included (BirdSim.h: Rain)
			S.TempC = State.TempC;
		}
	}
	MigrationTimer -= DeltaTime;
	if (MigrationTimer <= 0.f)
	{
		MigrationTimer = 5.f;
		S.UpdateMigration();
		if (Perches)
		{
			Perches->TrimCache(48);
		}
	}
	UpdateBodies(DeltaTime);
	S.Opt.bAvoid = CVarBirdsAvoid.GetValueOnGameThread() != 0;
	const bool bPerchCheck = CVarBirdsPerchCheck.GetValueOnGameThread() != 0 && (bool)PerchFn;
	if (bPerchCheck != (bool)S.Perch)
	{
		S.Perch = nullptr;
		if (bPerchCheck)
		{
			S.Perch = PerchFn;
		}
	}
	if (Perches)
	{
		Perches->ResetBuildBudget(1);      // one tree's branch skeleton a frame at most (a few ms)
	}
	// a roof or wall perch checked earlier whose thing has since gone (a festival stall taken down, a prop moved): every
	// 2 s the sitting birds near the camera look under their feet, and one with nothing there is checked again (Step:
	// onto what is under it, or off elsewhere) instead of sitting on air for good
	// (not all of them in one frame: by its id a bird has one of the 16 eighths of a second of the 2 s, and looks in the
	// frame its eighth begins; still once every 2 s each. After a hitch every eighth that began meanwhile is due.)
	const double PerchNow = GetWorld()->GetTimeSeconds();
	const int64 PerchSlot = FMath::FloorToInt64(PerchNow * 8.0);
	const int64 PerchSlotWas = FMath::FloorToInt64((PerchNow - (double)DeltaTime) * 8.0);
	if (S.Perch && PerchSlot != PerchSlotWas)
	{
		uint32 PerchDue = 0;
		for (int64 Eighth = FMath::Max(PerchSlotWas + 1, PerchSlot - 15); Eighth <= PerchSlot; Eighth++)
		{
			PerchDue |= 1u << (uint32)(Eighth & 15);
		}
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdPerchGone), false);
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		if (ALyudSea* SeaActor = Sea.Get())
		{
			Q.AddIgnoredActor(SeaActor);
			if (AActor* Vol = SeaActor->GetWaterVolume()) Q.AddIgnoredActor(Vol);
		}
		for (FBird& B : S.Birds)
		{
			if (!(PerchDue & (1u << ((uint32)B.Id & 15u))) || !B.bSpotChecked || B.Tier != 0 || B.bGone || B.Site < 0 || B.Site >= (int)S.Sites.size() || IsAirborne(B.Act) || B.Act == LyudBirds::EAct::Claimed
				|| B.Act == LyudBirds::EAct::Eat || B.Act == LyudBirds::EAct::Swim || SpeciesTable()[B.Species].bClings)
			{
				continue;
			}
			const EHabitat Kind = S.Sites[B.Site].Kind;
			if (IsGroundHabitat(Kind) || Kind == EHabitat::Wire || Kind == EHabitat::Broadleaf || Kind == EHabitat::Conifer || Kind == EHabitat::Garden
				|| (S.Sites[B.Site].Flags & SiteFeeder))
			{
				continue;
			}
			const FVector P = LyudSimUnits::ToUE(B.Pos);
			FHitResult Hit;
			if (!FBirdPerches::TraceStill(GetWorld(), Hit, P + FVector(0, 0, 30.f), P - FVector(0, 0, 40.f), Q))
			{
				B.bSpotChecked = false;
			}
		}
	}
	// habit events made by a handler during the last dispatch: Step clears the habits' list, so they wait aside and
	// go out ahead of this step's
	LyudBirds::FHabits* const Hab = S.Habits();
	if (Hab && Dispatched.IsValid())
	{
		Dispatched->HabitPending.clear();
		std::swap(Dispatched->HabitPending, Hab->Events);
	}
	S.Step(DeltaTime);
	if (Hab && Dispatched.IsValid() && !Dispatched->HabitPending.empty() && S.Habits() == Hab)
	{
		Hab->Events.insert(Hab->Events.begin(), Dispatched->HabitPending.begin(), Dispatched->HabitPending.end());
		Dispatched->HabitPending.clear();
	}
	DispatchEvents();
	WatchHabits(DeltaTime);
	if (Renderer)
	{
		Renderer->Sea = Sea;
		Renderer->Draw(S, LyudSimUnits::ToUE(S.Camera), 1.f);
	}
	if (NestRenderer)
	{
		NestRenderer->Draw(S, LyudSimUnits::ToUE(S.Camera), DeltaTime);
	}
	SaveTimer -= DeltaTime;
	if (SaveTimer <= 0.f)
	{
		SaveTimer = 2.f;
		SyncTrust(true);
	}
}

void UBirdLifeSubsystem::SetBeasts(const TArray<FBirdBeast>& Beasts)
{
	if (!Sim)
	{
		return;
	}
	Sim->Beasts.clear();
	for (const FBirdBeast& B : Beasts)
	{
		Sim->Beasts.push_back(FBeast{ LyudSimUnits::FromUE<LyudBirds::V3>(B.Location), LyudSimUnits::FromUE<LyudBirds::V3>(B.Velocity), B.bCat, B.bStalking });
	}
}

void UBirdLifeSubsystem::DispatchEvents()
{
	// a handler that ends up here again (through the simulation) leaves the new events for the next frame
	if (bDispatching)
	{
		return;
	}
	TGuardValue<bool> Guard(bDispatching, true);
	if (!Dispatched.IsValid())
	{
		Dispatched = MakePimpl<FBirdDispatchBuffers>();
	}
	LyudBirds::FWorld& S = *Sim;
	// swapped out, not copied (a new vector every frame): handlers may call back into the simulation, and what they
	// make lands in the sim's own (empty) vector for the next frame
	std::vector<LyudBirds::FEvent>& Events = Dispatched->Events;
	Events.clear();
	std::swap(Events, S.Events);
	if (LyudBirds::FHabits* TakenFrom = S.Habits())
	{
		TakenFrom->EventsTaken();     // (the habits count the events they have read: the list starts again)
	}
	for (const LyudBirds::FEvent& E : Events)
	{
		switch (E.Kind)
		{
		case LyudBirds::EEvent::Notice: OnBirdNotice.Broadcast(E.Bird); break;
		case LyudBirds::EEvent::Turn: OnBirdTurn.Broadcast(E.Bird); break;
		case LyudBirds::EEvent::Watch: OnBirdWatch.Broadcast(E.Bird); break;
		case LyudBirds::EEvent::Call:
		case LyudBirds::EEvent::Song:
			PlayCall(E.Bird, (uint8)E.Voice);
			if (ABirdActor* Body = Renderer ? Cast<ABirdActor>(Renderer->BodyOf(E.Bird)) : nullptr)
			{
				if (!IsAirborne(S.Birds[E.Bird].Act))
				{
					Body->PlayCall();
				}
			}
			OnBirdCall.Broadcast(E.Bird);
			{
				const FName VoiceId(LyudBirds::VoiceName(E.Voice));
				if (const FBirdSpecies* Sp = BirdLifeRow(S.Birds[E.Bird].Species))
				{
					LastVoice.Add(Sp->Id, TPair<FName, double>(VoiceId, GetWorld()->GetTimeSeconds()));
				}
				OnBirdVoice.Broadcast(E.Bird, VoiceId);
			}
			break;
		case LyudBirds::EEvent::Approach:
			// not before its species is loaded in the background (Draw makes it then): made now it would load on the spot
			if (Renderer && Renderer->BodyLoaded(S, E.Bird))
			{
				Renderer->EnsureBody(S, E.Bird);
			}
			OnBirdApproach.Broadcast(E.Bird);
			break;
		case LyudBirds::EEvent::Eat: OnBirdEat.Broadcast(E.Bird); break;
		case LyudBirds::EEvent::Flee: OnBirdFlee.Broadcast(E.Bird); break;
		default: break;
		}
	}
	// the nests' (the feeds make the chicks gape; the rest is for whoever listens)
	if (FNesting* N = S.Nesting())
	{
		std::vector<FNestEvent>& NestEvents = Dispatched->NestEvents;
		NestEvents.clear();
		std::swap(NestEvents, N->Events);
		for (const FNestEvent& E : NestEvents)
		{
			if (E.Kind == ENestEvent::Feed && NestRenderer)
			{
				NestRenderer->OnFeed(E.Nest);
			}
			OnNestEvent.Broadcast(E.Nest, FName(NestEventName(E.Kind)));
		}
	}
	// the species' habits: who listens gets the start, the beats and the end; a habit with a voice sounds on its beats
	if (PoolsFor != StartCount && S.Habits())
	{
		PoolsFor = StartCount;
		LoadBrookPools();
	}
	if (LyudBirds::FHabits* H = S.Habits())
	{
		static const FName Whats[] = { TEXT("start"), TEXT("beat"), TEXT("end") };
		// only what is dispatched now is taken: events a handler makes meanwhile stay in the sim's vector
		std::vector<LyudBirds::FHabitEvent>& HabitEvents = Dispatched->HabitEvents;
		HabitEvents.clear();
		std::swap(HabitEvents, H->Events);
		for (const LyudBirds::FHabitEvent& E : HabitEvents)
		{
			if (E.Bird < 0 || E.Bird >= (int32)S.Birds.size())
			{
				continue;
			}
			if (E.Kind == LyudBirds::EHabitEvent::Beat)
			{
				if (E.Habit == LyudBirds::EHabit::GullSnatch)
				{
					LastSnatchedMorsel = E.Arg;
					++SnatchCount;
				}
				if (FCStringAnsi::Strcmp(LyudBirds::HabitDef(E.Habit).Clip, "Call") == 0)
				{
					PlayCall(E.Bird, (uint8)(E.Habit == LyudBirds::EHabit::StarlingMimic ? EVoice::Chatter : EVoice::Contact));
					if (ABirdActor* Body = Renderer ? Cast<ABirdActor>(Renderer->BodyOf(E.Bird)) : nullptr)
					{
						Body->PlayCall();
					}
				}
			}
			else if (E.Kind == LyudBirds::EHabitEvent::End)
			{
				HabitWatch.Remove(E.Bird);
			}
			OnBirdHabit.Broadcast(E.Bird, FName(LyudBirds::HabitName(E.Habit)), Whats[(int32)E.Kind]);
		}
	}
}

FName UBirdLifeSubsystem::HabitOf(int32 Id) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Birds.size() || Sim->Birds[Id].Habit == 0)
	{
		return NAME_None;
	}
	return FName(LyudBirds::HabitName((LyudBirds::EHabit)Sim->Birds[Id].Habit));
}

/** The brook's pools for the swallows to drink from (Content/South/south.json "brook" "water": [x, y, surface z, half
 *  width] in map metres; docs/south.md): read once for each start of the bird life. */
void UBirdLifeSubsystem::LoadBrookPools()
{
	LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr;
	if (!H)
	{
		return;
	}
	H->Pools.clear();
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const FString Path = FPaths::ProjectContentDir() / TEXT("South/south.json");
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return;
	}
	const TSharedPtr<FJsonObject>* BrookObj = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* WaterArr = nullptr;
	if (!Root->TryGetObjectField(TEXT("brook"), BrookObj) || !BrookObj || !BrookObj->IsValid() || !(*BrookObj)->TryGetArrayField(TEXT("water"), WaterArr) || !WaterArr)
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& V : *WaterArr)
	{
		const TArray<TSharedPtr<FJsonValue>>* Sample = nullptr;
		if (V.IsValid() && V->TryGetArray(Sample) && Sample && Sample->Num() >= 4)
		{
			const double Z = (*Sample)[2]->AsNumber(), Half = (*Sample)[3]->AsNumber();
			if (LyudBirds::FHabits::IsPool((float)Z, (float)Half, Sim->MeanSeaZ))
			{
				H->Pools.push_back(LyudSimUnits::FromUE<LyudBirds::V3>(ULyudQuests::Frame().ToWorld(FVector2D((*Sample)[0]->AsNumber(), (*Sample)[1]->AsNumber()), Z * 100.0)));
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("BIRDS brook: %d pools for the swallows"), (int32)H->Pools.size());
}

void UBirdLifeSubsystem::SetHabitWaters(const TArray<FVector>& Waters)
{
	if (LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr)
	{
		H->Waters.clear();
		for (const FVector& P : Waters)
		{
			H->Waters.push_back(LyudSimUnits::FromUE<LyudBirds::V3>(P));
		}
	}
}

void UBirdLifeSubsystem::AddMorsel(int32 MorselId, FVector Location, bool bFish)
{
	if (LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr)
	{
		for (LyudBirds::FMorsel& M : H->Morsels)
		{
			if (M.Id == MorselId)
			{
				M.Pos = LyudSimUnits::FromUE<LyudBirds::V3>(Location);
				return;
			}
		}
		if (H->Morsels.size() < 32)
		{
			H->Morsels.push_back(LyudBirds::FMorsel{ MorselId, LyudSimUnits::FromUE<LyudBirds::V3>(Location), (uint8)(bFish ? 1 : 0) });
		}
	}
}

void UBirdLifeSubsystem::RemoveMorsel(int32 MorselId)
{
	if (LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr)
	{
		for (size_t I = 0; I < H->Morsels.size(); I++)
		{
			if (H->Morsels[I].Id == MorselId)
			{
				H->Morsels.erase(H->Morsels.begin() + I);
				return;
			}
		}
	}
}

void UBirdLifeSubsystem::ClearMorsels()
{
	if (LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr)
	{
		H->Morsels.clear();
	}
}

void UBirdLifeSubsystem::WatchHabits(float DeltaTime)
{
	HabitWatchTimer -= DeltaTime;
	LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr;
	if (!H || HabitWatchTimer > 0.f)
	{
		return;
	}
	const float Every = 0.25f;
	HabitWatchTimer = Every;
	if (H->Active.empty())
	{
		HabitWatch.Reset();
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ULyudBirdBook* Book = ULyudBirdBook::Get(this);
	if (!PC || !PC->PlayerCameraManager || !Book || Sim->Player.bClaimedBird)
	{
		return;
	}
	const ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
	const bool bGlass = Screen && Screen->BinocularsAmount() > 0.6f;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const LyudBirds::FWorld& S = *Sim;
	for (const LyudBirds::FHabitRun& R : H->Active)
	{
		if (R.Bird < 0 || R.Bird >= (int32)S.Birds.size())
		{
			continue;
		}
		const FBird& B = S.Birds[R.Bird];
		const FBirdSpecies* Sp = BirdLifeRow(B.Species);
		const FName Habit(LyudBirds::HabitName(R.Habit));
		if (!Sp || Book->FindHabit(Habit))
		{
			continue;
		}
		// in view: with the naked eye a few steps off (farther for a big bird), through the binoculars across the square
		const FVector At = LyudSimUnits::ToUE(S.RenderPos(B));
		const FVector To = At - Eye;
		const float Dist = To.Size();
		const float Far = bGlass ? 25000.f : 1200.f + 5000.f * SpeciesTable()[B.Species].Length;
		const float Cos = FMath::Cos(FMath::DegreesToRadians(bGlass ? 4.f : 22.f));
		if (Dist < 50.f || Dist > Far || FVector::DotProduct(To / Dist, Fwd) < Cos)
		{
			continue;
		}
		float& Watched = HabitWatch.FindOrAdd(R.Bird);
		Watched += Every;
		if (Watched < 1.f)
		{
			continue;
		}
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdHabitWatch), false, PC->GetPawn());
		if (AActor* Body = Renderer ? Renderer->BodyOf(R.Bird) : nullptr)
		{
			Q.AddIgnoredActor(Body);
		}
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, At + FVector(0.f, 0.f, 5.f), ECC_Visibility, Q))
		{
			Book->NoteHabit(this, Sp->Id, Habit, At);
		}
		Watched = 0.f;
	}
}

bool UBirdLifeSubsystem::DevHabit(FName Habit)
{
	LyudBirds::FHabits* H = Sim ? Sim->Habits() : nullptr;
	if (!H)
	{
		return false;
	}
	LyudBirds::FWorld& S = *Sim;
	const LyudBirds::EHabit Want = Habit.IsNone() ? LyudBirds::EHabit::None : LyudBirds::FindHabit(TCHAR_TO_UTF8(*Habit.ToString()));
	if (!Habit.IsNone() && Want == LyudBirds::EHabit::None)
	{
		return false;
	}
	// the nearest first
	TArray<int32> Near;
	for (const FBird& B : S.Birds)
	{
		if (!B.bGone && B.Tier <= 1 && B.Habit == 0 && B.Act != LyudBirds::EAct::Claimed && B.Act != LyudBirds::EAct::Sleep && (B.Pos - S.Camera).Len() < 80.f)
		{
			Near.Add(B.Id);
		}
	}
	Near.Sort([&S](int32 L, int32 R) { return (S.Birds[L].Pos - S.Camera).Len() < (S.Birds[R].Pos - S.Camera).Len(); });
	for (const int32 Id : Near)
	{
		FBird& B = S.Birds[Id];
		for (const int Di : LyudBirds::HabitsOf(B.Species))
		{
			const LyudBirds::FHabitDef& D = LyudBirds::HabitTable()[Di];
			if ((Want == LyudBirds::EHabit::None ? D.From == LyudBirds::EHabitFrom::Dice : D.Id == Want) && H->Start(S, B, D.Id, true))
			{
				const FVector At = LyudSimUnits::ToUE(B.Pos);
				UE_LOG(LogTemp, Display, TEXT("Birds: bird %d starts %s, %.0f m off, at (%.0f %.0f %.0f)"), Id, UTF8_TO_TCHAR(D.Name), (B.Pos - S.Camera).Len(), At.X, At.Y, At.Z);
				return true;
			}
		}
	}
	return false;
}

static FAutoConsoleCommandWithWorldAndArgs GBirdHabitCmd(TEXT("lyud.Birds.Habit"), TEXT("lyud.Birds.Habit [name]: the nearest bird that can starts a habit of its species (docs/bird_habits.md)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
	{
		if (UBirdLifeSubsystem* L = UBirdLifeSubsystem::Get(W))
		{
			const bool bOk = L->DevHabit(Args.Num() ? FName(*Args[0]) : NAME_None);
			UE_LOG(LogTemp, Display, TEXT("lyud.Birds.Habit: %s"), bOk ? TEXT("started") : TEXT("no bird near can do it here"));
		}
	}));
static LyudDev::FAutoAction GDevBirdHabit(TEXT("birdhabits.show"), TEXT("birdhabits"), TEXT("dev.action.birdhabits.show"),
	[](UWorld* W) { if (UBirdLifeSubsystem* L = UBirdLifeSubsystem::Get(W)) { L->DevHabit(); } });

/** The species' call at the bird, when the species thread has sounds for it (not too many at once). */
bool UBirdLifeSubsystem::LastVoiceOf(FName Species, FName& OutVoice, float MaxAge) const
{
	const TPair<FName, double>* Found = LastVoice.Find(Species);
	if (!Found || !GetWorld() || GetWorld()->GetTimeSeconds() - Found->Value > MaxAge)
	{
		return false;
	}
	OutVoice = Found->Key;
	return true;
}

bool UBirdLifeSubsystem::DevAlarm()
{
	if (!Sim)
	{
		return false;
	}
	LyudBirds::FWorld& S = *Sim;
	int32 Best = -1;
	float BestDist = 60.f;
	for (const FBird& B : S.Birds)
	{
		const float Dist = (B.Pos - S.Camera).Len();
		if (!B.bGone && B.Tier <= 1 && !IsAirborne(B.Act) && B.Act != LyudBirds::EAct::Sleep && LyudBirds::VoiceTraits(B.Species).bScolds && Dist < BestDist)
		{
			Best = B.Id;
			BestDist = Dist;
		}
	}
	if (Best < 0)
	{
		return false;
	}
	FBird& B = S.Birds[Best];
	S.RaiseAlarm(B, LyudBirds::V3(B.Pos.X, B.Pos.Y, S.GroundZ(B.Pos.X, B.Pos.Y)));
	B.AlarmT = 12.f;
	UE_LOG(LogTemp, Display, TEXT("BIRD voices: alarm raised by bird %d, %.0f m from the camera"), Best, BestDist);
	return true;
}

static FAutoConsoleCommandWithWorldAndArgs GBirdAlarmCmd(TEXT("lyud.Birds.Alarm"), TEXT("The nearest scolding bird gives the alarm; its neighbours take it up."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (UBirdLifeSubsystem* L = UBirdLifeSubsystem::Get(W)) { L->DevAlarm(); } }));
static LyudDev::FAutoAction GDevBirdAlarm(TEXT("birdvoices.alarm"), TEXT("birdvoices"), TEXT("dev.action.birdvoices.alarm"),
	[](UWorld* W) { if (UBirdLifeSubsystem* L = UBirdLifeSubsystem::Get(W)) { L->DevAlarm(); } });

void UBirdLifeSubsystem::PlayCall(int32 Id, uint8 Voice)
{
	const LyudBirds::FWorld& S = *Sim;
	const FBird& B = S.Birds[Id];
	if ((B.Pos - S.Camera).Len() > 70.f)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - SoundSecond > 1.0)
	{
		SoundSecond = Now;
		SoundsThisSecond = 0;
	}
	// (the model keeps the voice budget, FWorld::MaxVoices; this is only a guard against a burst)
	if (SoundsThisSecond >= 8)
	{
		return;
	}
	const FBirdSpecies* R = BirdLifeRow(B.Species);
	if (!R || R->Calls.Num() == 0)
	{
		return;
	}
	TArray<USoundBase*>* Found = Sounds.Find(R->Id);
	// (let go after a while: SoundRefs holds the calls loaded below)
	if (!Found && !ULyudPrefetch::FolderReady(this, FString::Printf(TEXT("/Game/Birds/%s/Sounds"), *R->Id.ToString()), nullptr, true))
	{
		return;   // loading in the background; the next call is heard
	}
	if (!Found)
	{
		Found = &Sounds.Add(R->Id);
		for (const FName& Call : R->Calls)
		{
			const FString Path = FString::Printf(TEXT("/Game/Birds/%s/Sounds/S_%s_%s.S_%s_%s"), *R->Id.ToString(), *R->Id.ToString(), *Call.ToString(), *R->Id.ToString(), *Call.ToString());
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Found->Add(Sound);
				SoundRefs.Add(Sound);      // or the garbage collector unloads it under us
			}
		}
	}
	if (Found->Num() == 0)
	{
		return;
	}
	if (!Attenuation)
	{
		// heard in 3D: full up to 4 m, gone by ~70 m, high frequencies fade with distance
		Attenuation = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& A = Attenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(400.f, 0.f, 0.f);
		A.FalloffDistance = 6600.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = 1000.f;
		A.LPFRadiusMax = 7000.f;
	}
	// the voice's own call when the species has one for it (species.json "voices"), else any of its calls
	const LyudBirds::EVoice What = (LyudBirds::EVoice)FMath::Min<uint8>(Voice, (uint8)LyudBirds::EVoice::Num - 1);
	USoundBase* Sound = nullptr;
	if (const FName* Call = R->Voices.Find(FName(LyudBirds::VoiceName(What))))
	{
		Sound = CallSound(R->Id, *Call);
	}
	if (!Sound)
	{
		Sound = (*Found)[FMath::RandRange(0, Found->Num() - 1)];
	}
	float Loud = SpeciesTable()[B.Species].Length > 0.3f ? 1.f : 0.75f;
	float PitchLo = 0.94f, PitchHi = 1.06f;
	switch (What)
	{
	case LyudBirds::EVoice::Alarm: Loud *= 1.15f; PitchLo = 1.02f; PitchHi = 1.12f; break;    // sharper, more urgent
	case LyudBirds::EVoice::Beg: Loud *= 0.6f; PitchLo = 1.25f; PitchHi = 1.4f; break;        // thin young voices
	case LyudBirds::EVoice::Chatter: Loud *= 0.7f; PitchLo = 0.9f; PitchHi = 1.15f; break;    // a jumble
	default: break;
	}
	// at the player's volume sliders (played straight, not through the soundscape, so nothing else applies them)
	const ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
	// (and the call's own trim: the songs were made 15 LU over the clicks, sound_gain.json "assets")
	UGameplayStatics::PlaySoundAtLocation(this, Sound, LyudSimUnits::ToUE(B.Pos), Loud * (Scape ? Scape->AssetGain(Sound) * Scape->MasterVolume * Scape->EffectsVolume : 1.f), FMath::FRandRange(PitchLo, PitchHi), 0.f, Attenuation);
	SoundsThisSecond++;
	CallsPlayed++;
}

USoundBase* UBirdLifeSubsystem::CallSound(FName InSpecies, FName Call)
{
	const TPair<FName, FName> Key(InSpecies, Call);
	if (USoundBase** Found = CallCache.Find(Key))
	{
		return *Found;
	}
	const FString Id = InSpecies.ToString(), C = Call.ToString();
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Birds/%s/Sounds/S_%s_%s.S_%s_%s"), *Id, *Id, *C, *Id, *C), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Sound)
	{
		SoundRefs.Add(Sound);      // or the garbage collector unloads it between calls
	}
	CallCache.Add(Key, Sound);
	return Sound;
}

void UBirdLifeSubsystem::SyncTrust(bool bToSave)
{
	if (!Sim)
	{
		return;
	}
	LyudBirds::FWorld& S = *Sim;
	if (bToSave)
	{
		SavedTrust.Reset();
		SavedTrustSpecies.Reset();
		for (const FBird& B : S.Birds)
		{
			if (B.Trust > 0.05f)
			{
				SavedTrust.Add(B.Id, B.Trust);
				SavedTrustSpecies.Add(B.Id, B.Species);
			}
		}
		return;
	}
	for (const TPair<int32, float>& T : SavedTrust)
	{
		if (T.Key >= 0 && T.Key < (int32)S.Birds.size() && FMath::IsFinite(T.Value))
		{
			// loaded in another season the same id may be another bird: never onto another species
			if (const int32* WasSpecies = SavedTrustSpecies.Find(T.Key); WasSpecies && *WasSpecies != S.Birds[T.Key].Species)
			{
				continue;
			}
			S.Birds[T.Key].Trust = FMath::Clamp(T.Value, 0.f, 1.f);
		}
	}
}

// --- the API ------------------------------------------------------------------------------------------

void UBirdLifeSubsystem::SetOffer(FVector PalmLocation, FName Food, bool bOn)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (bOn)
	{
		if (bOffer && Now > LastOfferTime)
		{
			// the hand's own motion: relative to the body (a creeping hero's palm moves with them), smoothed over
			// ~0.1 s so an uneven frame doesn't read as a jerk
			const double Dt = FMath::Max(Now - LastOfferTime, 1.0 / 120.0);
			const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
			const FVector Raw = (PalmLocation - LastPalm) / Dt - (Pawn ? Pawn->GetVelocity() : FVector::ZeroVector);
			HandVelocity = FMath::Lerp(HandVelocity, Raw, (float)FMath::Min(1.0, Dt / 0.1));
			HandSpeed = (float)HandVelocity.Size() * 0.01f;
		}
		else
		{
			HandVelocity = FVector::ZeroVector;
		}
		LastPalm = PalmLocation;
		LastOfferTime = Now;
		OfferFood = Food;
	}
	bOffer = bOn;
	if (!bOn)
	{
		PalmNow = FVector::ZeroVector;
	}
	(void)Food;
}

void UBirdLifeSubsystem::SetPalmNow(FVector PalmLocation)
{
	PalmNow = PalmLocation;
	if (Sim && bOffer)
	{
		Sim->Player.Palm = LyudSimUnits::FromUE<LyudBirds::V3>(PalmLocation);
		if (Sim->Approacher >= 0 && Sim->Approacher != Sim->Summoned)
		{
			PinPalmBody(Sim->Approacher, PalmLocation);
		}
	}
}

void UBirdLifeSubsystem::PinPalmBody(int32 Id, const FVector& Palm)
{
	if (!Sim || !Renderer || Id < 0 || Id >= (int32)Sim->Birds.size())
	{
		return;
	}
	FBird& B = Sim->Birds[Id];
	if (B.Act != LyudBirds::EAct::Eat)
	{
		if (PalmYawBird == Id)
		{
			PalmYawBird = -1;
		}
		return;
	}
	// on the hand: the sim's place and the body both, this frame (the bird life may have drawn it before the hand moved)
	B.Pos = LyudSimUnits::FromUE<LyudBirds::V3>(Palm);
	// and it turns with the hand (it kept its heading in the world: the hero turned and the bird on the palm ended up
	// side-on or with its tail to him); the body's Place eases the turn
	const FVector Arm = Palm - LyudSimUnits::ToUE(Sim->Player.Eye);
	if (Arm.SizeSquared2D() > 25.0)
	{
		const float HandYaw = FMath::Atan2((float)Arm.Y, (float)Arm.X);
		if (PalmYawBird == Id && PalmYawFrame + 1 >= GFrameCounter)
		{
			B.Yaw = FMath::UnwindRadians(B.Yaw + FMath::UnwindRadians(HandYaw - PalmYaw));
		}
		PalmYawBird = Id;
		PalmYaw = HandYaw;
		PalmYawFrame = GFrameCounter;
	}
	if (AActor* Body = Renderer->BodyOf(Id))
	{
		if (!Body->IsHidden())
		{
			Body->SetActorLocation(Palm);
		}
	}
}

int32 UBirdLifeSubsystem::AddFeedPile(FVector Location, FName Feed, float Handfuls, bool bSomebodyElses)
{
	if (!Sim)
	{
		return -1;
	}
	float Like[64];
	LyudBirdFeeds::LikeTable(Feed, Like);
	return Sim->AddPile(LyudSimUnits::FromUE<LyudBirds::V3>(Location), Handfuls, Like, bSomebodyElses);
}

FString UBirdLifeSubsystem::PerchAudit(float Radius)
{
	if (!Sim || !Perches)
	{
		return TEXT("not running");
	}
	// every bird sitting near the camera: on a perch, wood or a roof within 25 cm of its feet; on the ground, the ground
	// within 30 cm (a trace); the ones in the air listed
	UWorld* World = GetWorld();
	const LyudBirds::FWorld& S = *Sim;
	int32 Perched = 0, OnGround = 0, InAir = 0;
	TArray<FString> Bad;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdAudit), false);
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		Q.AddIgnoredActor(Pawn);
	}
	if (ALyudSea* SeaActor = Sea.Get())
	{
		Q.AddIgnoredActor(SeaActor);
	}
	for (const FBird& B : S.Birds)
	{
		if (B.bGone || IsAirborne(B.Act) || B.Act == LyudBirds::EAct::Claimed || B.Act == LyudBirds::EAct::Eat || B.Act == LyudBirds::EAct::Swim || (LyudSimUnits::ToUE(B.Pos) - LyudSimUnits::ToUE(S.Camera)).Size() > Radius)
		{
			continue;
		}
		const FVector P = LyudSimUnits::ToUE(B.Pos);
		const bool bGround = B.Site < 0 || IsGroundHabitat(S.Sites[B.Site].Kind);
		bool bOk;
		if (bGround)
		{
			OnGround++;
			FHitResult Hit;
			bOk = World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 30.f), P - FVector(0, 0, 30.f), ECC_Visibility, Q) || P.Z < S.SeaZ * 100.f + 30.f;
		}
		else
		{
			Perched++;
			const LyudBirds::EHabitat Kind = S.Sites[B.Site].Kind;
			if (Kind == EHabitat::Wire)
			{
				bOk = true;
			}
			else
			{
				FBirdPerches::FPerch Out;
				const bool bTree = Kind == EHabitat::Broadleaf || Kind == EHabitat::Conifer || Kind == EHabitat::Garden;
				Perches->ResetBuildBudget(1000);
				bOk = Perches->FindNear(World, P, 25.f, bTree, Out);
			}
		}
		if (!bOk)
		{
			InAir++;
			if (Bad.Num() < 10)
			{
				Bad.Add(FString::Printf(TEXT("%s#%d %s on %s at %.0f %.0f %.0f"), UTF8_TO_TCHAR(SpeciesTable()[B.Species].Id.c_str()), B.Id, UTF8_TO_TCHAR(LyudBirds::ActName(B.Act)),
					B.Site >= 0 ? UTF8_TO_TCHAR(HabitatName(S.Sites[B.Site].Kind)) : TEXT("-"), P.X, P.Y, P.Z));
			}
		}
	}
	return FString::Printf(TEXT("within %.0f m: %d on perches, %d on the ground; in the air %d%s%s"), Radius / 100.f, Perched, OnGround, InAir,
		Bad.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Bad, TEXT(", ")));
}

int32 UBirdLifeSubsystem::NumAtFeed(bool bThrown) const
{
	int32 N = 0;
	if (Sim)
	{
		for (const FBird& B : Sim->Birds)
		{
			N += bThrown ? B.Lure >= 0 : B.Lure == -1;
		}
	}
	return N;
}

void UBirdLifeSubsystem::UpdateBodies(float DeltaTime)
{
	BodiesTimer -= DeltaTime;
	if (BodiesTimer > 0.f)
	{
		return;
	}
	BodiesTimer = 0.25f;
	// the people walking about near the camera (their bodies), the nearest few: flying birds swerve round them
	LyudBirds::FWorld& S = *Sim;
	S.Bodies.clear();
	const FVector Cam = LyudSimUnits::ToUE(S.Camera);
	for (TActorIterator<ANpcBody> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden() || FVector::DistSquared2D(It->GetActorLocation(), Cam) > FMath::Square(8000.0))
		{
			continue;
		}
		LyudBirds::FBody Body;
		Body.Feet = LyudSimUnits::FromUE<LyudBirds::V3>(It->GetActorLocation());
		S.Bodies.push_back(Body);
		if (S.Bodies.size() >= 24)
		{
			break;
		}
	}
}

void UBirdLifeSubsystem::AddPlayerThreat(float Amount)
{
	if (Sim)
	{
		Sim->Player.ExtraThreat = FMath::Clamp(Sim->Player.ExtraThreat + Amount, 0.f, 2.f);
	}
}

bool UBirdLifeSubsystem::SummonBird(int32 Id, FVector PalmLocation)
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Birds.size() || Sim->Birds[Id].bGone)
	{
		return false;
	}
	const LyudBirds::V3 Palm = LyudSimUnits::FromUE<LyudBirds::V3>(PalmLocation);
	if (Sim->Summoned == Id)
	{
		Sim->SummonPalm = Palm;
		PinPalmBody(Id, PalmLocation);
		return true;
	}
	// from far off it comes in from behind and above the hero, 45 m out, where it wasn't on screen a moment ago
	FVector Back = FVector::ForwardVector;
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		Back = -FRotator(0.f, PC->GetControlRotation().Yaw, 0.f).Vector();
	}
	const FVector Entry = PalmLocation + Back.RotateAngleAxis(FMath::FRandRange(-50.f, 50.f), FVector::UpVector) * 4500.f + FVector(0.f, 0.f, 1800.f);
	if (!Sim->Summon(Id, Palm, LyudSimUnits::FromUE<LyudBirds::V3>(Entry), 80.f))
	{
		return false;
	}
	if (Renderer)
	{
		Renderer->EnsureBody(*Sim, Id);
	}
	return true;
}

void UBirdLifeSubsystem::CancelSummon()
{
	if (Sim)
	{
		Sim->CancelSummon();
	}
}

bool UBirdLifeSubsystem::IsBirdAway(int32 Id) const
{
	return Sim && Id >= 0 && Id < (int32)Sim->Birds.size() && Sim->Birds[Id].bGone;
}

bool UBirdLifeSubsystem::GetBird(int32 Id, FBirdLifeInfo& Out) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Birds.size())
	{
		return false;
	}
	const FBird& B = Sim->Birds[Id];
	Out.Id = Id;
	Out.SpeciesId = BirdLifeSpeciesName(B.Species);
	Out.Location = LyudSimUnits::ToUE(Sim->RenderPos(B));
	Out.Velocity = LyudSimUnits::ToUE(B.Vel);
	Out.HeadDirection = B.bLook ? (LyudSimUnits::ToUE(B.Look) - Out.Location).GetSafeNormal() : FVector(FMath::Cos(B.Yaw), FMath::Sin(B.Yaw), 0.0);
	Out.Activity = ToActivity(B.Act);
	Out.Alertness = FMath::Clamp(B.Alert, 0.f, 1.f);
	Out.Trust = B.Trust;
	Out.bNoticed = B.bNoticed;
	Out.bWatching = B.bWatching;
	Out.bFemale = B.bFemale;
	Out.Actor = Renderer ? Renderer->BodyOf(Id) : nullptr;
	return true;
}

TArray<int32> UBirdLifeSubsystem::FindBirdsNear(FVector Location, float Radius) const
{
	TArray<int32> Out;
	if (!Sim)
	{
		return Out;
	}
	std::vector<int> Ids;
	const LyudBirds::V3 P = LyudSimUnits::FromUE<LyudBirds::V3>(Location);
	Sim->Near(P, Radius * 0.01f, Ids);
	for (int I : Ids)
	{
		if (!Sim->Birds[I].bGone)
		{
			Out.Add(I);
		}
	}
	Out.Sort([&](int32 A, int32 B) { return (Sim->Birds[A].Pos - P).Len() < (Sim->Birds[B].Pos - P).Len(); });
	return Out;
}

AActor* UBirdLifeSubsystem::ClaimBird(int32 Id)
{
	if (!Sim || !Sim->Claim(Id))
	{
		return nullptr;
	}
	AActor* Body = Renderer ? Renderer->EnsureBody(*Sim, Id) : nullptr;
	if (Body)
	{
		Body->SetActorHiddenInGame(true);
	}
	return Body;
}

void UBirdLifeSubsystem::SetClaimedBirdLocation(int32 Id, FVector Location, FVector Velocity)
{
	if (Sim)
	{
		Sim->SetClaimedPos(Id, LyudSimUnits::FromUE<LyudBirds::V3>(Location), LyudSimUnits::FromUE<LyudBirds::V3>(Velocity));
	}
}

void UBirdLifeSubsystem::ReleaseBird(int32 Id)
{
	if (Sim)
	{
		Sim->Release(Id);
	}
}

void UBirdLifeSubsystem::Scare(FVector Location, float Radius, float Strength)
{
	if (Sim)
	{
		Sim->Scare(LyudSimUnits::FromUE<LyudBirds::V3>(Location), Radius * 0.01f, Strength);
	}
}

void UBirdLifeSubsystem::TestRun(FVector From, FVector To, float Speed, float Seconds)
{
	TestRunFeet = From;
	TestRunTarget = To;
	TestRunSpeed = Speed;
	TestRunUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Seconds;
}

int32 UBirdLifeSubsystem::NumBirds() const
{
	return Sim ? (int32)Sim->Birds.size() : 0;
}

FString UBirdLifeSubsystem::Report() const
{
	if (!Sim)
	{
		return TEXT("BirdLife: not running");
	}
	return FString::Printf(TEXT("BirdLife: %s; calls played %d, sounds loaded %d; drawn %d (%s), bodies %d; pops %d, body spawns %d releases %d"), UTF8_TO_TCHAR(Sim->Report().c_str()), CallsPlayed, SoundRefs.Num(),
		Renderer ? Renderer->DrawnLastFrame : 0, Renderer ? *Renderer->Describe() : TEXT(""), Renderer ? Renderer->BodiesLastFrame : 0,
		Renderer ? Renderer->Pops : 0, Renderer ? Renderer->BodySpawns : 0, Renderer ? Renderer->BodyReleases : 0) + (NestRenderer ? TEXT("; ") + NestRenderer->Describe() : FString()) + (Renderer && Renderer->PopLog.Num() ? TEXT(" (last pops: ") + Renderer->PopLogText() + TEXT(")") : TEXT(""));
}

void UBirdLifeSubsystem::DumpDay(float StartHour, float Hours, const FString& OutCsv)
{
	if (!Sim)
	{
		return;
	}
	LyudBirds::FWorld& S = *Sim;
	FString Csv = TEXT("hour,id,species,act,x,y,z,site_kind,alert\n");
	const float Dt = 0.2f;
	float NextSnap = StartHour;
	const LyudBirds::V3 Camera = S.Camera;
	const bool bPresent = S.Player.bPresent;
	S.Player.bPresent = false;
	for (float T = 0.f; T < Hours * 3600.f; T += Dt)
	{
		const float Clock = StartHour + T / 3600.f;
		S.Hour = FMath::Fmod(Clock, 24.f);
		S.Camera = Camera;
		S.Step(Dt);
		S.Events.clear();
		if (LyudBirds::FHabits* TakenFrom = S.Habits())
		{
			TakenFrom->EventsTaken();
		}
		if (Clock >= NextSnap)
		{
			NextSnap += 0.25f;
			for (const FBird& B : S.Birds)
			{
				if (B.bGone)
				{
					continue;
				}
				const char* Kind = B.Site >= 0 && !IsAirborne(B.Act) ? HabitatName(S.Sites[B.Site].Kind) : "air";
				Csv += FString::Printf(TEXT("%.2f,%d,%s,%s,%.1f,%.1f,%.1f,%s,%.2f\n"), S.Hour, B.Id, UTF8_TO_TCHAR(SpeciesTable()[B.Species].Id.c_str()),
					UTF8_TO_TCHAR(LyudBirds::ActName(B.Act)), B.Pos.X, B.Pos.Y, B.Pos.Z, UTF8_TO_TCHAR(Kind), B.Alert);
			}
		}
	}
	S.Player.bPresent = bPresent;
	FFileHelper::SaveStringToFile(Csv, *OutCsv);
	UE_LOG(LogTemp, Display, TEXT("BirdLife: day %.1f h from %.2f -> %s"), Hours, StartHour, *OutCsv);
}

static FAutoConsoleCommandWithWorldAndArgs GBirdsReportCmd(TEXT("lyud.Birds.Report"), TEXT("Prints what the wild birds are doing."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Display, TEXT("%s"), *B->Report());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsPerchAuditCmd(TEXT("lyud.Birds.PerchAudit"),
	TEXT("lyud.Birds.PerchAudit [m=60]: BIRDPERCH line: the birds sitting within that distance of the camera, and how many have nothing (branch, roof, ground) under their feet."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Warning, TEXT("BIRDPERCH %s"), *B->PerchAudit(Args.Num() ? FCString::Atof(*Args[0]) * 100.f : 6000.f));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsDumpCmd(TEXT("lyud.Birds.DumpDay"),
	TEXT("lyud.Birds.DumpDay <start hour> <hours> [csv]: runs the birds headless over game hours and writes where each one is every 15 min."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World))
		{
			const float Start = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 4.f;
			const float Hours = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 24.f;
			const FString Out = Args.Num() > 2 ? Args[2] : FPaths::ProjectSavedDir() / TEXT("BirdSim/day.csv");
			B->DumpDay(Start, Hours, Out);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsTimeCmd(TEXT("lyud.Birds.Time"), TEXT("lyud.Birds.Time <hour> [minute]: sets the game clock to that time today (tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
		if (Cal && Args.Num())
		{
			const FDateTime Now = Cal->Now();
			Cal->SetNow(FDateTime(Now.GetYear(), Now.GetMonth(), Now.GetDay(), FCString::Atoi(*Args[0]) % 24, Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0, 0));
		}
	}));

static void SpawnNearCmd(const TArray<FString>& Args, UWorld* World)
{
	UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World);
	if (!B || Args.Num() < 1)
	{
		return;
	}
	FVector At;
	if (Args.Num() >= 4)
	{
		At = FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3]));
	}
	else if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		// 3 m in front of the player, on the ground
		At = Pawn->GetActorLocation() + FRotator(0.f, Pawn->GetControlRotation().Yaw, 0.f).Vector() * 300.0;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At, At - FVector(0, 0, 1000), ECC_Visibility))
		{
			At = Hit.ImpactPoint;
		}
	}
	B->SpawnBird(FName(*Args[0]), At);
}

static FAutoConsoleCommandWithWorldAndArgs GBirdsSpawnCmd(TEXT("lyud.Birds.SpawnNear"),
	TEXT("lyud.Birds.SpawnNear <Species> [x y z]: one calm bird on the ground there (cm), or 3 m in front of the player; it keeps to that spot."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnNearCmd));
static FAutoConsoleCommandWithWorldAndArgs GBirdsSpawnAliasCmd(TEXT("Birds.SpawnNear"), TEXT("Same as lyud.Birds.SpawnNear."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnNearCmd));

static FAutoConsoleCommandWithWorldAndArgs GBirdsTestRunCmd(TEXT("lyud.Birds.TestRun"),
	TEXT("lyud.Birds.TestRun <from x y z> <to x y> <speed cm/s> <seconds>: birds see the player run from one point to another (tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World);
		if (B && Args.Num() >= 7)
		{
			B->TestRun(FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2])),
				FVector(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), FCString::Atof(*Args[2])), FCString::Atof(*Args[5]), FCString::Atof(*Args[6]));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsScareCmd(TEXT("lyud.Birds.Scare"), TEXT("lyud.Birds.Scare [radius m]: a bang at the player."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBirdLifeSubsystem* B = UBirdLifeSubsystem::Get(World);
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
		if (B && Pawn)
		{
			B->Scare(Pawn->GetActorLocation(), (Args.Num() ? FCString::Atof(*Args[0]) : 40.f) * 100.f, 1.5f);
		}
	}));

// --- drawing ------------------------------------------------------------------------------------------

ABirdLifeRenderer::ABirdLifeRenderer()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ABirdLifeRenderer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// the bodies are actors of their own: destroyed with the renderer (lyud.Birds off and on, the nests toggle),
	// or they stay behind ticking and drawn as frozen birds (a world going away takes them with it anyway)
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		for (const TPair<int32, TObjectPtr<AActor>>& Body : Bodies)
		{
			if (IsValid(Body.Value))
			{
				Body.Value->Destroy();
			}
		}
	}
	Bodies.Reset();
	BodyActs.Reset();
	BodyBorn.Reset();
	Super::EndPlay(EndPlayReason);
}

void ABirdLifeRenderer::Setup(const LyudBirds::FWorld& World)
{
	const TCHAR* const* PoseNames = BirdPoseNames;
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	// placeholders: Murmuration's starling, perched and in four wing positions
	PlaceholderMeshes.Reset();
	PlaceholderMeshes.Add(StarlingMesh::BuildPerched(this, TEXT("SM_BirdLife_Perch"), Base));
	PlaceholderMeshes.Add(StarlingMesh::Build(this, TEXT("SM_BirdLife_Flap0"), -1.f, 1.f, Base));
	PlaceholderMeshes.Add(StarlingMesh::Build(this, TEXT("SM_BirdLife_Flap1"), 0.f, 1.f, Base));
	PlaceholderMeshes.Add(StarlingMesh::Build(this, TEXT("SM_BirdLife_Flap2"), 1.f, 1.f, Base));
	PlaceholderMeshes.Add(StarlingMesh::Build(this, TEXT("SM_BirdLife_Glide"), 0.15f, 0.2f, Base));
	BodyClass = ABirdActor::StaticClass();

	const int32 NumSpecies = (int32)SpeciesTable().size();
	Species.SetNum(NumSpecies);
	for (int32 I = 0; I < NumSpecies; I++)
	{
		FSpeciesDraw& D = Species[I];
		const FName Id = BirdLifeSpeciesName(I);
		const FBirdSpecies* R = UBirdSpeciesLibrary::Find(Id);
		const float Length = R ? R->LengthM() : SpeciesTable()[I].Length;
		UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Base, this);
		const FLinearColor Colour = R && R->Palette.Num() ? R->Palette[0] : FLinearColor(FColor((SpeciesTable()[I].Color >> 16) & 255, (SpeciesTable()[I].Color >> 8) & 255, SpeciesTable()[I].Color & 255));
		Mat->SetVectorParameterValue(TEXT("Color"), Colour);
		Materials.Add(Mat);
		D.bOwnMeshes = UBirdSpeciesLibrary::HasPose(Id, TEXT("Perch"));
		// only asked whether it exists: loading all 36 bodies here kept ~GBs in the editor's PIE (and compiled them on the spot)
		D.bHasBody = UBirdSpeciesLibrary::HasSkeletalMesh(Id);
		D.Scale = D.bOwnMeshes ? 1.f : Length / 0.215f;
		D.FemaleScale = R ? R->FemaleScale : 1.f;
		D.Folder = FString::Printf(TEXT("/Game/Birds/%s"), *Id.ToString());
		const bool bWinter = R && R->InWinterPlumage(UGameCalendar::NowIn(GetWorld()).GetMonth());
		// females get their own components where the species' female plumage differs (same poses, female materials)
		const int32 Sets = D.bOwnMeshes && R && R->bFemalePlumage ? 2 : 1;
		D.Xf.SetNum(NumPoses * Sets);
		D.Shown.Init(0, NumPoses * Sets);
		D.Ids.SetNum(NumPoses * Sets);
		D.Sent.SetNum(NumPoses * Sets);
		D.Owner.SetNum(NumPoses * Sets);
		D.Free.SetNum(NumPoses * Sets);
		D.Idle.Init(0.f, NumPoses * Sets);
		D.Empty.Init(0.f, NumPoses * Sets);
		// a plumage material asked for once per species, not once per pose (most do not exist: each miss is a package
		// lookup)
		TMap<FString, UMaterialInterface*> Plumages;
		for (int32 Set = 0; Set < Sets; Set++)
		{
			TArray<FString> Suffixes;
			if (Set == 1 && bWinter)
			{
				Suffixes.Add(TEXT("_FemaleWinter"));
			}
			if (Set == 1)
			{
				Suffixes.Add(TEXT("_Female"));
			}
			if (bWinter)
			{
				Suffixes.Add(TEXT("_Winter"));
			}
			for (int32 P = 0; P < NumPoses; P++)
			{
				UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("ISM_%s_%s%s"), *Id.ToString(), PoseNames[P], Set ? TEXT("_F") : TEXT("")));
				ISM->SetupAttachment(RootComponent);
				ISM->SetMobility(EComponentMobility::Movable);
				ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				// Only a perched, pecking or sleeping bird casts a shadow from here. Every bird within 25 m is a body with
				// its own shadow, so these are the farther ones, kept at least a pixel or so wide (enlarged up to three
				// times). A flying one's shadow falls metres away from it, a few pixels that move every frame and make the
				// virtual shadow map re-render the pages under it every frame; a sitting bird stays put and stays cached.
				ISM->SetCastShadow(Length > 0.3f && P <= 2);
				ISM->bDisableCollision = true;
				ISM->SetCanEverAffectNavigation(false);
				ISM->LightingChannels.bChannel1 = true;     // Scene 01's outdoor sun and moon light channel 1 only
				// birds give no bounce light worth having, and an instanced component in the Lumen scene that moves
				// every frame makes Lumen recapture its cards every frame (the frame's biggest cost before this)
				ISM->bAffectDynamicIndirectLighting = false;
				ISM->bAffectDistanceFieldLighting = false;
				ISM->bVisibleInRayTracing = false;      // nor in the ray-traced scene (its instances moved every frame)
				ISM->NumCustomDataFloats = 0;
				// registered hidden: a pose with no bird is not in the scene at all (no proxy, no frustum or occlusion
				// test, no main or shadow-view pass); Sync shows it when its first bird comes and hides it again once it
				// has been empty a while. Most of the ~500 species x pose x plumage components are empty at any moment
				ISM->SetVisibility(false);
				UStaticMesh* Mesh = nullptr;
				if (D.bOwnMeshes)
				{
					Mesh = UBirdSpeciesLibrary::LoadPose(Id, PoseNames[P]);
				}
				if (!Mesh)
				{
					Mesh = PlaceholderMeshes[P <= 2 ? 0 : P - 2];
					ISM->SetMaterial(0, Mat);
				}
				ISM->SetStaticMesh(Mesh);
				if (D.bOwnMeshes && Suffixes.Num())
				{
					// the most specific material set that exists, as ABirdActor::ApplyPlumage picks it
					const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
					for (int32 Slot = 0; Slot < Slots.Num(); Slot++)
					{
						const UMaterialInterface* BaseMat = Slots[Slot].MaterialInterface;
						for (const FString& Sfx : Suffixes)
						{
							if (!BaseMat)
							{
								break;
							}
							const FString Name = BaseMat->GetName() + Sfx;
							UMaterialInterface** Known = Plumages.Find(Name);
							if (!Known)
							{
								Known = &Plumages.Add(Name, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Birds/%s/%s.%s"), *Id.ToString(), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
							}
							if (UMaterialInterface* M = *Known)
							{
								ISM->SetMaterial(Slot, M);
								break;
							}
						}
					}
				}
				ISM->RegisterComponent();
				D.Poses.Add(ISM);
			}
		}
	}
}

void ABirdLifeRenderer::Release(UInstancedStaticMeshComponent* ISM, FSpeciesDraw& D, int32 P, int32 Key, float Dt)
{
	TArray<int32>& Owner = D.Owner[P];
	TArray<int32>& Free = D.Free[P];
	TArray<FTransform>& Sent = D.Sent[P];
	const int32 Want = D.Xf[P].Num();
	const int32 Have = ISM ? ISM->GetInstanceCount() : 0;
	// the count only grows (no churn when a lone bird's beat moves it between poses), so after a murmuration a starling
	// pose kept ~1500 zero-scale instances for the rest of the session. A pose that has wanted far fewer than it has for
	// 15 s gives them back: one rebuild, after which its birds take instances from the start again (Sync appends them),
	// so this is also what packs a pose whose few birds hold instances scattered through it
	float& Idle = D.Idle[P];
	if (Have > 64 && Want * 4 + 16 < Have)
	{
		Idle += Dt;
	}
	else
	{
		Idle = 0.f;
	}
	// (and the bookkeeping out of step with the component, which nothing else should do to it: start the pose afresh)
	if (Idle > 15.f || (ISM && Sent.Num() != Have) || Owner.Num() != Sent.Num())
	{
		Idle = 0.f;
		for (const int32 Id : Owner)
		{
			if (SlotComp.IsValidIndex(Id) && SlotComp[Id] == Key)
			{
				SlotComp[Id] = -1;
			}
		}
		if (ISM && Have > 0)
		{
			ISM->ClearInstances();
		}
		Owner.Reset();
		Free.Reset();
		Sent.Reset();
		D.Shown[P] = 0;
		return;
	}
	if (D.Shown[P] == 0)
	{
		return;              // no bird held an instance here
	}
	// a bird not drawn in this pose this frame (it changed pose, took a body, went out of range) lets its instance go;
	// Sync hides it this frame unless a bird new to the pose takes it in the same frame. Freed from the end, so the
	// lowest freed instance is the next one taken.
	for (int32 J = Owner.Num() - 1; J >= 0; J--)
	{
		const int32 Id = Owner[J];
		if (Id >= 0 && !(DrawnIn.IsValidIndex(Id) && DrawnIn[Id] == Key))
		{
			Owner[J] = -1;
			Free.Add(J);
			if (SlotComp.IsValidIndex(Id) && SlotComp[Id] == Key)
			{
				SlotComp[Id] = -1;
			}
		}
	}
}

void ABirdLifeRenderer::Sync(UInstancedStaticMeshComponent* ISM, FSpeciesDraw& D, int32 P, int32 Key, float Dt)
{
	const TArray<FTransform>& Arr = D.Xf[P];
	const TArray<int32>& Ids = D.Ids[P];
	TArray<int32>& Owner = D.Owner[P];
	TArray<int32>& Free = D.Free[P];
	TArray<FTransform>& Sent = D.Sent[P];
	const int32 Want = Arr.Num();
	// Visibility follows whether the pose has any bird, toggled only on the change (each toggle recreates the proxy
	// once): shown at once when a bird comes, hidden after 2 s without one, so a lone bird beating its wings through
	// Flap0-2 does not flip three components every beat. A hidden component is out of the scene: no visibility,
	// occlusion or shadow-view work (and so no shadow either: CastShadow needs no toggle of its own)
	float& Empty = D.Empty[P];
	if (Want > 0)
	{
		Empty = 0.f;
		if (!ISM->GetVisibleFlag())
		{
			ISM->SetVisibility(true);
		}
	}
	else if (ISM->GetVisibleFlag())
	{
		Empty += Dt;
		if (Empty > 2.f)
		{
			Empty = 0.f;
			ISM->SetVisibility(false);
		}
	}
	// spare instances are parked at zero scale where a bird of this pose is (or, for an instance a bird just left, where
	// that bird was), not at the world origin: a zero-scale instance still counts as a point in the component's bounds,
	// and parking them at the origin stretched every pose's bounds from the origin to its birds
	const FVector Anchor = Want > 0 ? Arr[0].GetTranslation() : FVector::ZeroVector;
	const FTransform Hidden(FQuat::Identity, Anchor, FVector::ZeroVector);
	// no bird in this pose now nor at the last sync: its instances are hidden already, and rewriting them
	// every frame would make the renderer update the component for nothing
	const int32 Prev = D.Shown[P];
	D.Shown[P] = Want;
	if (Want == 0 && Prev == 0)
	{
		return;
	}
	// an instance for each bird new to the pose: a free one, or new ones at the end (with a margin, so a flock landing
	// one by one does not grow the component one by one)
	int32 Need = 0;
	for (const int32 Id : Ids)
	{
		Need += SlotComp[Id] != Key ? 1 : 0;
	}
	if (Need > Free.Num())
	{
		const int32 Have = Sent.Num();
		const int32 Add = Need - Free.Num() + FMath::Max(8, Want / 4);
		BatchXf.Reset();
		for (int32 K = 0; K < Add; K++)
		{
			BatchXf.Add(Hidden);
			Owner.Add(-1);
			Sent.Add(Hidden);
		}
		ISM->AddInstances(BatchXf, false);
		for (int32 J = Have + Add - 1; J >= Have; J--)
		{
			Free.Add(J);
		}
	}
	for (const int32 Id : Ids)
	{
		if (SlotComp[Id] != Key)
		{
			const int32 J = Free.Last();
			Free.RemoveAt(Free.Num() - 1, 1, EAllowShrinking::No);
			Owner[J] = Id;
			SlotComp[Id] = Key;
			SlotInst[Id] = J;
		}
	}
	// only the instances that changed are sent: a perched flock where one bird pecks writes that bird's instance in the
	// peck pose and hides its perch instance, and the rest of either pose is not touched (a batch marks every instance
	// it is given as changed, so the renderer re-uploads them and the shadow-casting sitting poses invalidate their
	// cached shadow pages under each one). A bird leaving the pose is hidden in the same frame it shows in its new one.
	DirtySlots.Reset();
	int32 Lo = MAX_int32, Hi = -1;
	for (int32 J = 0; J < Sent.Num(); J++)
	{
		const int32 Id = Owner[J];
		FTransform& Was = Sent[J];
		if (Id < 0)
		{
			// a spare: one parked already stays where it is; one a bird just left is parked once, here
			if (Was.GetScale3D().IsZero())
			{
				continue;
			}
			Was = FTransform(FQuat::Identity, Want > 0 ? Anchor : Was.GetTranslation(), FVector::ZeroVector);
			DirtySlots.Add(J);
			Lo = FMath::Min(Lo, J);
			Hi = J;
			continue;
		}
		const FTransform& X = Arr[DrawnAt[Id]];
		if (!(X.GetTranslation() == Was.GetTranslation() && X.GetRotation() == Was.GetRotation() && X.GetScale3D() == Was.GetScale3D()))
		{
			Was = X;
			DirtySlots.Add(J);
			Lo = FMath::Min(Lo, J);
			Hi = J;
		}
	}
	if (DirtySlots.Num() == 0)
	{
		return;              // the same birds exactly where the last sync put them (a flock asleep, perched birds)
	}
	// a few changed instances among many: each on its own; most of a stretch (a flying flock's wingbeat): that
	// stretch in one batch
	if (DirtySlots.Num() * 4 <= Hi - Lo + 1)
	{
		for (const int32 J : DirtySlots)
		{
			ISM->UpdateInstanceTransform(J, Sent[J], false, false, true);
		}
		return;
	}
	BatchXf.Reset();
	BatchXf.Append(Sent.GetData() + Lo, Hi - Lo + 1);
	ISM->BatchUpdateInstancesTransforms(Lo, BatchXf, false, false, true);
}

void ABirdLifeRenderer::Draw(const LyudBirds::FWorld& World, const FVector& Camera, float PixelScale)
{
	SetActorLocation(FVector::ZeroVector);
	for (FSpeciesDraw& D : Species)
	{
		for (TArray<FTransform>& X : D.Xf)
		{
			X.Reset();
		}
		for (TArray<int32>& X : D.Ids)
		{
			X.Reset();
		}
	}
	const int32 NumBirds = (int32)World.Birds.size();
	if (SlotComp.Num() != NumBirds)
	{
		// (a bird past the new count, if the birds were made again fewer, lets its instance go in Release: never drawn)
		const int32 Old = FMath::Min(SlotComp.Num(), NumBirds);
		SlotComp.SetNum(NumBirds);
		SlotInst.SetNum(NumBirds);
		for (int32 Id = Old; Id < NumBirds; Id++)
		{
			SlotComp[Id] = -1;
			SlotInst[Id] = -1;
		}
	}
	DrawnIn.SetNumUninitialized(NumBirds, EAllowShrinking::No);
	DrawnAt.SetNumUninitialized(NumBirds, EAllowShrinking::No);
	for (int32 Id = 0; Id < NumBirds; Id++)
	{
		DrawnIn[Id] = -1;
	}
	if (Reach.Num() != NumBirds)
	{
		Reach.Init(1.f, NumBirds);
		LastPx.Init(0.f, NumBirds);
		LastWhy.Init(0, NumBirds);
		WingAt.SetNumZeroed(NumBirds);
	}
	const float Dt = FMath::Clamp(GetWorld()->GetDeltaSeconds(), 0.f, 0.25f);
	FrameDt += (FMath::Clamp(Dt, 1.f / 240.f, 0.1f) - FrameDt) * 0.1f;
	const bool bSteady = CVarBirdsSteady.GetValueOnGameThread() != 0;
	const float DrawLengths = CVarBirdsDrawScale.GetValueOnGameThread();
	const float FarDist = World.Opt.FarDist;
	const int32 MaxBodies = BodyClass ? CVarBirdsBodies.GetValueOnGameThread() : 0;
	// bodies: the nearest birds within 25 m (and the one coming to the hand, and the claimed one); a bird that has a
	// body keeps it out to 30 m and against newcomers up to 5 m nearer, so the set doesn't churn in a flock
	const float BodyIn = 25.f, BodyOut = bSteady ? 30.f : BodyIn, BodyHold = bSteady ? 5.f : 0.f;
	Near.Reset();
	Items.Reset();
	Items.Reserve(NumBirds);
	Why.SetNumZeroed(NumBirds);
	DrawnLastFrame = 0;
	DrawCamera = Camera;
	// the reach's easing factor depends only on the frame's time, so it is worked out once here and not for each of
	// the ~1000 birds below
	const float Ease = FMath::Exp(Dt * 0.2f);
	MarkBodies(NumBirds);
	for (const FBird& B : World.Birds)
	{
		if (B.Act == LyudBirds::EAct::Claimed && BodyOf(B.Id))
		{
			DriveBody(BodyOf(B.Id), World, B.Id);
		}
		const bool bMurmur = B.Act == LyudBirds::EAct::Murmur;
		// a murmuration shows as a cloud of specks from kilometres away: its birds' reach eases between 1 and 8 times
		// the usual range over ten seconds (evenly in its logarithm: the range edge never sweeps past a bird faster than
		// ~40 m/s), so a bird leaving the flock far off fades instead of vanishing
		float& R = Reach[B.Id];
		const float WantReach = bMurmur ? 8.f : 1.f;
		R = bSteady ? (WantReach > R ? FMath::Min(WantReach, R * Ease) : FMath::Max(WantReach, R / Ease)) : WantReach;
		Why[B.Id] = B.bGone ? 1 : (B.Act == LyudBirds::EAct::Claimed ? 3 : 2);
		if (B.bGone || (B.Tier > 2 && R < 1.5f) || B.Act == LyudBirds::EAct::Claimed)
		{
			continue;            // a claimed bird is drawn by the player's own body (bird flight)
		}
		const FSpecies& S = SpeciesTable()[B.Species];
		const FNesting* Nests = World.Nesting();
		if (Nests && Nests->DownyYoung(B.Id))
		{
			continue;            // a cygnet, a gull chick: the nests draw it (the chick kit)
		}
		const float Young = Nests && Nests->YoungOf(B.Id) >= 0 ? Nests->BodyScale(World, B.Id) : 1.f;
		const FVector P = DrawPos(World, B);
		const float Dist = (float)FVector::Dist(P, Camera) * 0.01f;
		// fades (shrinks) over the last fifth of its range, and is done before the sim stops moving it (FarDist)
		float Limit = S.Length * DrawLengths * R;
		if (R < 1.5f && bSteady)
		{
			Limit = FMath::Min(Limit, FarDist * 0.95f);
		}
		const float Fade = bSteady ? FMath::Clamp((Limit - Dist) / (Limit * 0.2f), 0.f, 1.f) : (Dist > Limit ? 0.f : 1.f);
		Why[B.Id] = Fade <= 0.f ? 4 : 5;
		if (Fade <= 0.f || (B.Act == LyudBirds::EAct::Peck && P.Z < World.SeaZ * 100.f - 50.f))
		{
			continue;            // too small to see, or a cormorant under water (a gull pecking at the tide's edge is not)
		}
		Why[B.Id] = 0;
		const bool bHadBody = BodyMark[B.Id] == 2;     // (as BodyOf: a body that is still there)
		if (MaxBodies > 0 && Young >= 1.f && (Dist < (bHadBody ? BodyOut : BodyIn) || B.Act == LyudBirds::EAct::Approach || B.Act == LyudBirds::EAct::Eat))
		{
			Near.Emplace(B.Act == LyudBirds::EAct::Approach || B.Act == LyudBirds::EAct::Eat ? -1000.f : Dist - (bHadBody ? BodyHold : 0.f), B.Id);
		}
		FSpeciesDraw& D = Species[B.Species];
		// far birds keep at least ~1.2 px so they don't flicker away (1080 px, 90 degrees);
		// a murmuration's birds keep ~2 px: the flock reads as a dark cloud against the evening sky, as it does
		const float Px = S.Length / FMath::Max(Dist, 0.1f) * 540.f * PixelScale;
		const float InFlock = FMath::Clamp((R - 1.f) / 7.f, 0.f, 1.f);
		const float Grow = FMath::Max(1.f, FMath::Lerp(1.2f, 2.f, InFlock) / FMath::Max(Px, 0.01f));
		const float Scale = D.Scale * FMath::Min(Grow, FMath::Lerp(3.f, 8.f, InFlock)) * Fade * (B.bFemale ? D.FemaleScale : 1.f) * Young;
		int32 Pose = 0;
		float Pitch = 0.f, Roll = 0.f;
		const bool bAir = IsAirborne(B.Act);
		if (bAir)
		{
			const float Speed = B.Vel.Len();
			Pitch = Speed > 0.5f ? FMath::RadiansToDegrees(FMath::Atan2(B.Vel.Z, FMath::Max(B.Vel.Len2D(), 0.1f))) * 0.6f : 0.f;
			// wing positions through the beat; gliding, bounding and soaring species fold or spread.
			// Near, the beat a body would have (the species' rate, a little faster climbing, at most a quarter of the frame
			// rate as TickFlight has it), so it doesn't change when a body takes over or lets go; far off, at most 5 beats a
			// second (four poses stepped through a real 12-16 Hz beat sampled at 30-60 fps strobed: a small bird's wings
			// stood still, crawled or ran backwards), eased between from the bodies' range to twice it. The beat runs on its
			// own clock by that rate, so a change of rate is never a jump in the wings
			const float Hz = S.Wingbeat > 0.f ? S.Wingbeat : FMath::Clamp(3.6f * FMath::Pow(FMath::Max(S.Mass, 0.001f), -0.32f), 2.5f, 16.f);
			const float BodyHz = FMath::Min(Hz * (1.f + 0.2f * FMath::Clamp(B.Vel.Z / 3.f, -1.f, 1.f)), 0.25f / FrameDt);
			const float FarK = FMath::Clamp((Dist - BodyOut) / BodyOut, 0.f, 1.f);
			float& Wing = WingAt[B.Id];
			Wing = FMath::Frac(Wing + Dt * FMath::Lerp(BodyHz, FMath::Min(BodyHz, 5.f), FarK));
			const float Beat = Wing;
			const int32 Frame = Beat < 0.25f ? 0 : (Beat < 0.5f ? 1 : (Beat < 0.75f ? 2 : 1));
			Pose = 3 + Frame;
			// (B.Phase comes round at PhaseWrap: its readers turn a whole number of times over it)
			const float Slow = FMath::Sin(B.Phase * (20.f * 2.f * PI / PhaseWrap) + B.Id);
			if (bMurmur && World.Murmuration())
			{
				// banked in the flock's turns; the beats come in bouts with short glides
				Roll = -FMath::RadiansToDegrees(World.Murmuration()->BankOf(B.Id));
				if (Slow > 0.55f)
				{
					Pose = 6;
				}
			}
			else if (B.Act == LyudBirds::EAct::Soar || B.Act == LyudBirds::EAct::Land || (S.Flight == EFlight::FlapGlide && Slow > 0.1f) || (S.Flight == EFlight::Aerial && Slow > 0.3f))
			{
				Pose = 6;
			}
			else if (S.Flight == EFlight::Bounding && FMath::Frac(B.Phase * 0.12f) > 0.6f)
			{
				Pose = 0;       // wings shut in the bound
			}
		}
		else if (B.Act == LyudBirds::EAct::Peck || B.Act == LyudBirds::EAct::Eat)
		{
			Pose = 1;
			if (!D.bOwnMeshes)
			{
				Pitch = FMath::Frac(B.Phase) < 0.5f ? -35.f : -10.f;
			}
		}
		else if (B.Act == LyudBirds::EAct::Sleep)
		{
			Pose = 2;
		}
		if (D.bOwnMeshes && !bAir)
		{
			Pitch = ClingPitch(World, B, S);
		}
		const FRotator Rot(Pitch, FMath::RadiansToDegrees(B.Yaw) + (D.bOwnMeshes ? 0.f : -90.f), Roll);
		// at its place, the poses' origin between the feet as the body's is (lowered by an eighth of its length in the air,
		// a far bird jumped up by that as it touched down, and a near one when its body took over or let go)
		// (afloat, down to its water line as its body sits: the hips' height the bodies measured, or a guess by its length)
		FVector At = P;
		if (Afloat(World, B))
		{
			const float Hip = D.HipCm > 0.f ? D.HipCm : S.Length * 12.f;
			At.Z -= Hip * FloatDepth(S) * Scale / FMath::Max(D.Scale, 0.01f);
		}
		const FVector S3 = !D.bOwnMeshes && B.Act == LyudBirds::EAct::Sleep ? FVector(Scale, Scale, Scale * 0.85f) : FVector(Scale);
		Items.Add({ B.Id, B.Species, Pose + (B.bFemale && D.Xf.Num() > NumPoses ? NumPoses : 0), FTransform(Rot, At, S3), Px * Grow * Fade });
	}
	// bodies
	Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	Keep.Reset();
	// new bodies made this frame: a flock settling round the camera (the pigeons at the club's door) could make up to a dozen
	// skeletal bodies in one frame; the rest wait a frame, drawn instanced meanwhile as a body still loading is
	const int32 NewBodiesMax = FMath::Max(1, CVarBirdsBodiesPerFrame.GetValueOnGameThread());
	int32 NewBodies = 0;
	for (int32 K = 0; K < Near.Num() && Keep.Num() < MaxBodies; K++)
	{
		const int32 Id = Near[K].Value;
		if (!Species[World.Birds[Id].Species].bHasBody)
		{
			continue;
		}
		// a new body waits (drawn instanced meanwhile) until its species' mesh, clips, plumage and calls are loaded in the
		// background: made on the spot it stalls the frame
		// (the species' set is let go after a while without new bodies: each ABirdActor holds its mesh, clips and plumage)
		if (!BodyOf(Id) && !ULyudPrefetch::FolderReady(this, Species[World.Birds[Id].Species].Folder, TEXT("_Hero"), true))
		{
			continue;
		}
		if (!BodyOf(Id) && World.Birds[Id].Act != LyudBirds::EAct::Approach && World.Birds[Id].Act != LyudBirds::EAct::Eat)
		{
			if (NewBodies >= NewBodiesMax)
			{
				continue;
			}
			NewBodies++;
		}
		Keep.Add(Id);
		AActor* Body = EnsureBody(World, Id);
		if (Body)
		{
			DriveBody(Body, World, Id);
		}
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (!Keep.Contains(It.Key()) && World.Birds[It.Key()].Act != LyudBirds::EAct::Claimed)
		{
			if (It.Value())
			{
				It.Value()->Destroy();
			}
			BodyActs.Remove(It.Key());
			BodyBorn.Remove(It.Key());
			It.RemoveCurrent();
			BodyReleases++;
		}
	}
	BodiesLastFrame = Bodies.Num();
	// the bodies made and let go above
	MarkBodies(NumBirds);
	// a bird with a body is not drawn instanced as well, except the frame or two its new body needs to show posed
	NowPx.Init(0.f, NumBirds);
	for (const FItem& I : Items)
	{
		const bool bHasBody = BodyMark[I.Id] != 0;
		const uint64* Born = bHasBody ? BodyBorn.Find(I.Id) : nullptr;
		const bool bBodyReady = bHasBody && (!Born || GFrameCounter > *Born + (bSteady ? 1 : 0));
		NowPx[I.Id] = I.Px;
		if (!bBodyReady)
		{
			FSpeciesDraw& D = Species[I.Species];
			DrawnIn[I.Id] = I.Species * 2 * NumPoses + I.Slot;
			DrawnAt[I.Id] = D.Xf[I.Slot].Add(I.Xf);
			D.Ids[I.Slot].Add(I.Id);
			DrawnLastFrame++;
		}
	}
	for (const TPair<int32, TObjectPtr<AActor>>& Body : Bodies)
	{
		if (Body.Value && !Body.Value->IsHidden())
		{
			NowPx[Body.Key] = FMath::Max(NowPx[Body.Key], 10.f);
		}
	}
	// popping: a bird seen at half a pixel or more that wasn't drawn the frame before, or the other way round
	PopIds.Reset();
	for (int32 Id = 0; Id < NumBirds; Id++)
	{
		if ((NowPx[Id] > 0.f) != (LastPx[Id] > 0.f) && FMath::Max(NowPx[Id], LastPx[Id]) >= 0.5f)
		{
			PopIds.Add(Id);
		}
	}
	Pops += PopIds.Num();
	// only the last 12 are kept, so only those are written out (a murmuration easing its reach pops hundreds at once)
	for (int32 K = FMath::Max(0, PopIds.Num() - 12); K < PopIds.Num(); K++)
	{
		const int32 Id = PopIds[K];
		const FBird& B = World.Birds[Id];
		if (PopLog.Num() >= 12)
		{
			PopLog.RemoveAt(0, 1, EAllowShrinking::No);
		}
		PopLog.Add({ Id, (int32)B.Species, (int32)B.Act, (int32)B.Tier, LastWhy[Id], Why[Id],
			(float)FVector::Dist(LyudSimUnits::ToUE(World.RenderPos(B)), Camera) * 0.01f, LastPx[Id], NowPx[Id] });
	}
	for (int32 Id = 0; Id < NumBirds; Id++)
	{
		LastPx[Id] = NowPx[Id];
		LastWhy[Id] = Why[Id];
	}
	// every pose lets go of the birds that left it before any pose takes a free instance for a bird that came: a bird
	// moving from one pose to another holds no instance in either in between, and the bookkeeping per bird stays one
	// instance in one pose
	for (int32 Si = 0; Si < Species.Num(); Si++)
	{
		FSpeciesDraw& D = Species[Si];
		for (int32 P = 0; P < D.Poses.Num(); P++)
		{
			Release(D.Poses[P].Get(), D, P, Si * 2 * NumPoses + P, Dt);
		}
	}
	for (int32 Si = 0; Si < Species.Num(); Si++)
	{
		FSpeciesDraw& D = Species[Si];
		for (int32 P = 0; P < D.Poses.Num(); P++)
		{
			if (UInstancedStaticMeshComponent* ISM = D.Poses[P].Get())
			{
				Sync(ISM, D, P, Si * 2 * NumPoses + P, Dt);
			}
		}
	}
}

FString ABirdLifeRenderer::PopLogText() const
{
	static const TCHAR* const Whys[] = { TEXT("drawn"), TEXT("gone"), TEXT("tier"), TEXT("claimed"), TEXT("range"), TEXT("underwater") };
	FString Out;
	for (const FPop& P : PopLog)
	{
		Out += FString::Printf(TEXT("%s%s#%d %s->%s act%d tier%d %.0fm %.1fpx->%.1fpx"), Out.IsEmpty() ? TEXT("") : TEXT("; "),
			UTF8_TO_TCHAR(SpeciesTable()[P.Species].Id.c_str()), P.Id, Whys[FMath::Min<int32>(P.From, 5)], Whys[FMath::Min<int32>(P.To, 5)],
			P.Act, P.Tier, P.Dist, P.FromPx, P.ToPx);
	}
	return Out;
}

FString ABirdLifeRenderer::Describe() const
{
	// the nearest drawn instance to the camera of each species that has any, and its scale
	FString Out;
	for (int32 I = 0; I < Species.Num(); I++)
	{
		for (int32 P = 0; P < Species[I].Poses.Num(); P++)
		{
			const UInstancedStaticMeshComponent* ISM = Species[I].Poses[P].Get();
			const TArray<FTransform>& X = Species[I].Xf[P];
			if (ISM && X.Num() && X[0].GetScale3D().X > 0.0)
			{
				Out += FString::Printf(TEXT("%s/%d n%d vis%d [%.0f %.0f %.0f s%.2f] "), UTF8_TO_TCHAR(SpeciesTable()[I].Id.c_str()), P, ISM->GetInstanceCount(),
					ISM->IsVisible() ? 1 : 0, X[0].GetLocation().X, X[0].GetLocation().Y, X[0].GetLocation().Z, X[0].GetScale3D().X);
			}
		}
	}
	return Out.Left(600);
}

void ABirdLifeRenderer::MarkBodies(int32 NumBirds)
{
	// a dozen bodies or so against ~1000 birds: two lookups in the map per drawn bird were most of the frame's map work
	BodyMark.Init(0, NumBirds);
	for (const TPair<int32, TObjectPtr<AActor>>& Body : Bodies)
	{
		if (BodyMark.IsValidIndex(Body.Key))
		{
			BodyMark[Body.Key] = Body.Value ? 2 : 1;
		}
	}
}

AActor* ABirdLifeRenderer::BodyOf(int32 Id) const
{
	const TObjectPtr<AActor>* B = Bodies.Find(Id);
	return B ? B->Get() : nullptr;
}

AActor* ABirdLifeRenderer::EnsureBody(const LyudBirds::FWorld& World, int32 Id)
{
	if (AActor* Have = BodyOf(Id))
	{
		return Have;
	}
	if (!BodyClass || Id < 0 || Id >= (int32)World.Birds.size())
	{
		return nullptr;
	}
	const FBird& B = World.Birds[Id];
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	const FTransform At(FRotator(0.f, FMath::RadiansToDegrees(B.Yaw), 0.f), LyudSimUnits::ToUE(World.RenderPos(B)));
	ABirdActor* Body = GetWorld()->SpawnActorDeferred<ABirdActor>(ABirdActor::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Body)
	{
		Body->Species = BirdLifeSpeciesName(B.Species);
		Body->Seed = Id;
		Body->InitialState = BodyState(B, SpeciesTable()[B.Species]);
		Body->SetFlags(RF_Transient);
		Body->FinishSpawning(At);
		Body->SetSex(B.bFemale ? EBirdSex::Female : EBirdSex::Male);
		// posed now: a skeletal mesh that only ticks its pose when rendered would show its first frame in the bind pose
		Body->Body->TickAnimation(0.f, false);
		Body->Body->RefreshBoneTransforms();
		Bodies.Add(Id, Body);
		BodyActs.Add(Id, ~0ull);
		BodyBorn.Add(Id, GFrameCounter);
		BodySpawns++;
	}
	return Body;
}

bool ABirdLifeRenderer::BodyLoaded(const LyudBirds::FWorld& World, int32 Id) const
{
	if (Id < 0 || Id >= (int32)World.Birds.size() || !Species.IsValidIndex(World.Birds[Id].Species))
	{
		return true;
	}
	const FSpeciesDraw& D = Species[World.Birds[Id].Species];
	return BodyOf(Id) || !D.bHasBody || ULyudPrefetch::FolderReady(this, D.Folder, TEXT("_Hero"), true);
}

void ABirdLifeRenderer::ReleaseBody(int32 Id)
{
	if (TObjectPtr<AActor>* B = Bodies.Find(Id))
	{
		if (*B)
		{
			(*B)->Destroy();
		}
		Bodies.Remove(Id);
		BodyActs.Remove(Id);
		BodyBorn.Remove(Id);
	}
}

void ABirdLifeRenderer::NoteBranch(int32 Id, const FVector& Axis, const FVector& Dir, float Radius)
{
	if (Radius > 0.f && !Dir.IsNearlyZero())
	{
		Branches.Add(Id, FBranchGrip{ Axis, Dir.GetSafeNormal(), Radius });
	}
	else
	{
		Branches.Remove(Id);
	}
}

FVector ABirdLifeRenderer::DrawPos(const LyudBirds::FWorld& World, const FBird& B) const
{
	FVector P = LyudSimUnits::ToUE(World.RenderPos(B));
	const ALyudSea* S = Sea.Get();
	if (!S || IsAirborne(B.Act) || B.Site < 0 || B.Site >= (int32)World.Sites.size() || World.Sites[B.Site].Kind != EHabitat::Sea
		|| FMath::Abs(B.Pos.Z - World.SeaZ) > 0.3f)
	{
		return P;
	}
	// sitting on the sea: its life floats it on the tide's still level; near the camera it rides the waves (the bodies and
	// the near instances alike, faded out from 45 to 60 m so neither a body handed over nor a far bird pops)
	const float W = FMath::Clamp((6000.f - (float)FVector::Dist(P, DrawCamera)) / 1500.f, 0.f, 1.f);
	if (W > 0.f)
	{
		P.Z += (S->SurfaceZ(P) - World.SeaZ * 100.f) * W;
	}
	return P;
}

void ABirdLifeRenderer::DriveBody(AActor* Body, const LyudBirds::FWorld& World, int32 Id)
{
	const FBird& B = World.Birds[Id];
	const bool bClaimed = B.Act == LyudBirds::EAct::Claimed;
	if (Body->IsHidden() != bClaimed)
	{
		Body->SetActorHiddenInGame(bClaimed);   // the bird flight draws its own body
	}
	if (bClaimed)
	{
		return;
	}
	const FSpecies& S = SpeciesTable()[B.Species];
	ABirdActor* Bird = Cast<ABirdActor>(Body);
	if (!Bird)
	{
		return;
	}
	float Pitch = 0.f;
	if (IsAirborne(B.Act) && B.Vel.Len() > 0.5f)
	{
		Pitch = FMath::RadiansToDegrees(FMath::Atan2(B.Vel.Z, FMath::Max(B.Vel.Len2D(), 0.1f))) * 0.6f;
	}
	else if (!IsAirborne(B.Act))
	{
		Pitch = ClingPitch(World, B, S);
	}
	Bird->Place(DrawPos(World, B), FMath::RadiansToDegrees(B.Yaw), Pitch, IsAirborne(B.Act));
	// a new state (or a new peck) only when the bird starts it: the body plays its own clips in between
	// (the habit too: a habit its life already does (mapped) starts and ends without a new act, and its clip came late or
	// stayed on after it, a Walk frozen mid-stride on a bird standing still)
	uint64& Started = BodyActs.FindOrAdd(Id, ~0ull);
	const uint64 Key = ((uint64)(uint8)B.Act << 56) | ((uint64)B.Habit << 40) | ((uint64)FMath::RoundToInt64((double)B.ActLen * 64.0) & 0xFFFFFFFFFFull);
	if (Started != Key)
	{
		Started = Key;
		const EBirdState Want = BodyState(B, S);
		if (Bird->GetState() == EBirdState::Land && !IsAirborne(B.Act))
		{
			// down: the landing's settle first, not a cut from the flare to the standing clip
			Bird->LandThen(Want);
		}
		else if (Bird->GetState() == EBirdState::Takeoff && Want == EBirdState::Fly)
		{
			// its life takes off in 0.3-0.65 s (the first 0.18 s on the spot, crouching and springing, near the camera), the
			// clip is 0.5 s: it plays out and goes on to Fly by itself (ends on the first downstroke, Flap from its frame 0)
			// instead of being cut in the crouch
		}
		else if (IsAirborne(B.Act) && (Want == EBirdState::Fly || Want == EBirdState::Glide || (Want == EBirdState::Takeoff && B.Tier > 1))
			&& Bird->GetState() != EBirdState::Fly && Bird->GetState() != EBirdState::Glide && Bird->GetState() != EBirdState::Takeoff
			&& Bird->GetState() != EBirdState::Land)
		{
			// off the ground with no crouch in its life (a flushed bird bursts up at once; a far one's Takeoff is not held):
			// the takeoff from the legs' last push (it went from standing straight into the flapping clip, legs down)
			Bird->Launch(0.3f);
		}
		else if (Bird->GetState() != Want || Want == EBirdState::Peck || Want == EBirdState::Eat || Want == EBirdState::Preen)
		{
			Bird->SetState(Want);
		}
	}
	if (B.Act == LyudBirds::EAct::Approach)
	{
		// the last metres to the hand are a landing too (it flapped on into the palm and stood there pecking)
		const float Left = (B.Spot - B.Pos).Len();
		if (Left < 4.f && Bird->GetState() != EBirdState::Land)
		{
			Bird->SetState(EBirdState::Land);
		}
	}
	if ((B.Act == LyudBirds::EAct::Land || B.Act == LyudBirds::EAct::Approach) && Bird->GetState() == EBirdState::Land)
	{
		Bird->SetLandingDistance((B.Spot - B.Pos).Len());
	}
	// the toes: closed round the branch it sits on (only the player's bird gripped: the wild ones stood on a branch with
	// their toes spread flat in the air), round the wire on a wire, open on a roof or the ground
	{
		bool bGrip = false;
		FVector Axis = FVector::ZeroVector, Dir = FVector::ForwardVector;
		float Radius = 0.f, Amount = 1.f;
		if (!IsAirborne(B.Act) && Bird->GetState() != EBirdState::Takeoff)
		{
			const FVector Feet = DrawPos(World, B);
			if (const FBranchGrip* G = Branches.Find(Id))
			{
				// still on that branch: its feet about a radius from the axis and not off the end (a hop along is fine)
				const FVector D = Feet - G->Axis;
				const double Along = FVector::DotProduct(D, G->Dir);
				const double Off = (D - G->Dir * Along).Size();
				if (FMath::Abs(Along) < 60.0 && FMath::Abs(Off - G->Radius) < 4.0 + G->Radius * 0.5)
				{
					bGrip = true;
					Axis = G->Axis;
					Dir = G->Dir;
					Radius = G->Radius;
				}
			}
			if (!bGrip && B.Act != LyudBirds::EAct::Eat && B.Act != LyudBirds::EAct::Approach && B.Site >= 0 && B.Site < (int32)World.Sites.size() && World.Sites[B.Site].Kind == EHabitat::Wire
				&& (B.Pos - B.Spot).Len() < 0.1f)
			{
				// a wire runs across the way the bird faces (the sites hold no wire direction)
				Radius = 0.8f;
				Dir = FRotator(0.f, FMath::RadiansToDegrees(B.Yaw) + 90.f, 0.f).Vector();
				Axis = Feet - FVector(0.0, 0.0, Radius);
				bGrip = true;
			}
			if (!bGrip && B.Act != LyudBirds::EAct::Eat && B.Act != LyudBirds::EAct::Approach && B.Site >= 0 && B.Site < (int32)World.Sites.size() && (B.Pos - B.Spot).Len() < 0.1f)
			{
				// a bird the perch check never looked at (it sat down out of view, or before the check ran): on a tree's or a
				// bush's spot above the ground the toes half closed round a twig the size of the usual one, across the way it
				// faces (they stood spread flat in the air); on the ground, a roof or the water they stay open
				const EHabitat K = World.Sites[B.Site].Kind;
				const bool bTree = K == EHabitat::Broadleaf || K == EHabitat::Conifer || K == EHabitat::Garden;
				if (bTree && B.Pos.Z - World.GroundZ(B.Pos.X, B.Pos.Y) > 0.3f)
				{
					Radius = 1.2f;
					Dir = FRotator(0.f, FMath::RadiansToDegrees(B.Yaw) + 90.f, 0.f).Vector();
					Axis = Feet - FVector(0.0, 0.0, Radius);
					Amount = 0.55f;
					bGrip = true;
				}
			}
		}
		Bird->SetGrip(bGrip, Axis, Dir, Radius, Amount);
	}
	// the weather: sitting tight in the rain fluffed up and hunched, low on the perch through a gust (head drawn in,
	// sleeked), and fluffed against the frost however it sits (EWeathering was set by its life but never drawn)
	{
		float Puff = FMath::Clamp((2.f - World.TempC) / 12.f, 0.f, 0.7f);
		float Duck = Puff * 0.5f;
		if (B.Weather == (uint8_t)EWeathering::Hunched)
		{
			Puff = 1.f;
			Duck = 1.f;
		}
		else if (B.Weather == (uint8_t)EWeathering::Crouched)
		{
			Duck = FMath::Max(Duck, 0.7f);
		}
		Bird->SetWeathering(Puff, Duck);
	}
	// afloat (on the sea, at its level, as DrawPos floats it): the legs tucked, down to its water line, a gull riding high,
	// a cormorant low
	{
		Bird->SetSwim(Afloat(World, B), FloatDepth(S));
		if (Species.IsValidIndex(B.Species))
		{
			Species[B.Species].HipCm = Bird->GetHipCm();   // the instances afloat sit as deep
		}
	}
	Bird->SetVelocity(LyudSimUnits::ToUE(B.Vel));
	Bird->SetGroundPhase(B.Phase);
	Bird->SetLookTarget(LyudSimUnits::ToUE(B.Look), B.bLook);
}

// ------------------------------------------------------------------ the player's feeders

int32 UBirdLifeSubsystem::AddFeeder(FVector Tray, float Radius)
{
	if (!Sim)
	{
		return -1;
	}
	const LyudBirds::V3 At = LyudSimUnits::FromUE<LyudBirds::V3>(Tray);
	return Sim->AddFeeder(At, Radius * 0.01f, Sim->KindsAround(At));
}

void UBirdLifeSubsystem::RemoveFeeder(int32 Id)
{
	if (Sim)
	{
		Sim->RemoveFeeder(Id);
	}
}

void UBirdLifeSubsystem::SetFeeder(int32 Id, FName Feed, float Handfuls, float Ready)
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Feeders.size())
	{
		return;
	}
	FFeeder& F = Sim->Feeders[Id];
	LyudBirdFeeds::LikeTable(Feed, F.Like, 0.f);
	F.Food = FMath::Max(0.f, Handfuls);
	F.Ready = FMath::Clamp(Ready, 0.f, 1.f);
}

float UBirdLifeSubsystem::TakeFeederEaten(int32 Id)
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Feeders.size())
	{
		return 0.f;
	}
	const float E = Sim->Feeders[Id].Eaten;
	Sim->Feeders[Id].Eaten = 0.f;
	return E;
}

TArray<int32> UBirdLifeSubsystem::BirdsOnFeeder(int32 Id) const
{
	TArray<int32> Out;
	if (!Sim || Id < 0 || Id >= (int32)Sim->Feeders.size())
	{
		return Out;
	}
	const int Site = Sim->Feeders[Id].Site;
	for (const FBird& B : Sim->Birds)
	{
		if (B.Site == Site && !B.bGone && !IsAirborne(B.Act))
		{
			Out.Add(B.Id);
		}
	}
	return Out;
}

// --- nests (the breeding year, BirdNest.h, docs/bird_nests.md) -----------------------------------------

namespace
{
	EStage StageFromName(FName Name)
	{
		for (int32 S = 0; S < (int32)EStage::Num; S++)
		{
			if (Name == FName(StageName((EStage)S)))
			{
				return (EStage)S;
			}
		}
		return EStage::Num;
	}

	void FillNestInfo(const FNest& Nest, FBirdNestInfo& Out)
	{
		const FBreedKind& K = BreedTable()[Nest.Kind];
		Out.Id = Nest.Id;
		Out.SpeciesId = BirdLifeSpeciesName(Nest.Species);
		Out.Kind = FName(NestName(K.Nest));
		Out.Stage = FName(StageName(Nest.State.Stage));
		Out.Location = LyudSimUnits::ToUE(Nest.Pos);
		Out.Yaw = FMath::RadiansToDegrees(Nest.Yaw);
		Out.Progress = Nest.State.Progress;
		Out.Eggs = Nest.State.Eggs;
		Out.Chicks = Nest.State.Chicks;
		Out.ChickAge = Nest.State.Age;
		Out.bPlaced = Nest.bPlaced;
		Out.Male = Nest.Male;
		Out.Female = Nest.Female;
	}
}

TArray<FBirdNestInfo> UBirdLifeSubsystem::GetNestsNear(FVector Location, float Radius) const
{
	TArray<FBirdNestInfo> Out;
	const FNesting* N = Sim ? Sim->Nesting() : nullptr;
	if (!N)
	{
		return Out;
	}
	for (const FNest& Nest : N->Nests)
	{
		if (FVector::Dist(LyudSimUnits::ToUE(Nest.Pos), Location) < Radius)
		{
			FillNestInfo(Nest, Out.AddDefaulted_GetRef());
		}
	}
	Out.Sort([&](const FBirdNestInfo& A, const FBirdNestInfo& B) { return FVector::DistSquared(A.Location, Location) < FVector::DistSquared(B.Location, Location); });
	return Out;
}

bool UBirdLifeSubsystem::GetNest(int32 Id, FBirdNestInfo& Out) const
{
	const FNesting* N = Sim ? Sim->Nesting() : nullptr;
	if (!N || Id < 0 || Id >= (int32)N->Nests.size())
	{
		return false;
	}
	FillNestInfo(N->Nests[Id], Out);
	return true;
}

int32 UBirdLifeSubsystem::FindNest(FName Species, FVector Location) const
{
	const FNesting* N = Sim ? Sim->Nesting() : nullptr;
	int32 Best = -1;
	double BestD = 1e30;
	if (N)
	{
		for (const FNest& Nest : N->Nests)
		{
			const double D = FVector::DistSquared(LyudSimUnits::ToUE(Nest.Pos), Location);
			if (BirdLifeSpeciesName(Nest.Species) == Species && D < BestD)
			{
				BestD = D;
				Best = Nest.Id;
			}
		}
	}
	return Best;
}

float UBirdLifeSubsystem::NestStageDay(int32 Id, FName Stage, float FromDay, float Frac) const
{
	FNesting* N = Sim ? Sim->Nesting() : nullptr;
	const EStage Want = StageFromName(Stage);
	if (!N || Id < 0 || Id >= (int32)N->Nests.size() || Want == EStage::Num)
	{
		return -1.f;
	}
	float First = -1.f, Last = -1.f;
	for (float D = FMath::Max(1.f, FromDay); D < 366.f; D += 0.25f)
	{
		if (N->StateOn(Id, N->Year, D).Stage == Want)
		{
			First = First < 0.f ? D : First;
			Last = D;
		}
		else if (First >= 0.f)
		{
			break;
		}
	}
	return First < 0.f ? -1.f : First + (Last - First) * Frac;
}

void UBirdLifeSubsystem::PlaceNest(int32 Id)
{
	if (NestRenderer && Sim && Sim->Nesting() && Id >= 0 && Id < (int32)Sim->Nesting()->Nests.size())
	{
		NestRenderer->Place(*Sim, Id);
	}
}

/** lyud.Birds.Nest <Species> [Stage] [frac]: the calendar to a day this year that species' nearest nest is in that stage (Eggs by
 *  default), 10 o'clock, and the player 3 m from it, looking at it. */
static FAutoConsoleCommandWithWorldAndArgs GBirdsNestCmd(TEXT("lyud.Birds.Nest"),
	TEXT("lyud.Birds.Nest <Species> [Build|Eggs|Chicks|Fledged] [0..1]: go to that species' nearest nest on a day it is in that stage."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(World);
		APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
		UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
		if (!Life || !Pawn || !Cal || Args.Num() < 1)
		{
			return;
		}
		const int32 Id = Life->FindNest(FName(*Args[0]), Pawn->GetActorLocation());
		const FName Stage(Args.Num() > 1 ? *Args[1] : TEXT("Eggs"));
		const float Day = Id >= 0 ? Life->NestStageDay(Id, Stage, 1.f, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.5f) : -1.f;
		if (Day < 0.f)
		{
			UE_LOG(LogTemp, Warning, TEXT("BirdLife: no %s nest %s this year"), *Args[0], *Stage.ToString());
			return;
		}
		const FDateTime Now = Cal->Now();
		Cal->SetNow(FDateTime(Now.GetYear(), 1, 1, 10, 0, 0) + FTimespan::FromDays(FMath::FloorToFloat(Day) - 1.f));
		Life->PlaceNest(Id);
		FBirdNestInfo Info;
		Life->GetNest(Id, Info);
		const FVector Away = FRotator(0.f, Info.Yaw, 0.f).Vector() * 300.0;
		const FVector Eye = Info.Location + Away + FVector(0.0, 0.0, 60.0);
		Pawn->SetActorLocation(Eye, false, nullptr, ETeleportType::TeleportPhysics);
		if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			PC->SetControlRotation((Info.Location - Eye).Rotation());
		}
		UE_LOG(LogTemp, Display, TEXT("BirdLife: %s nest %d (%s) on day %.1f at %s"), *Args[0], Id, *Info.Kind.ToString(), Day, *Info.Location.ToString());
	}));

/** lyud.Birds.ViewFrom <x> <y> <z> <pitch> <yaw> [fov]: the view from a free camera there (tests: close-ups without the hero's
 *  body or its collision in the way); no arguments: back to the pawn. */
static FAutoConsoleCommandWithWorldAndArgs GBirdsViewFromCmd(TEXT("lyud.Birds.ViewFrom"),
	TEXT("lyud.Birds.ViewFrom <x> <y> <z> <pitch> <yaw> [fov]: view from a free camera (cm, degrees); no arguments: the pawn's view again."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC)
		{
			return;
		}
		static TWeakObjectPtr<ACameraActor> Cam;
		if (Args.Num() < 5)
		{
			PC->SetViewTargetWithBlend(PC->GetPawn(), 0.f);
			return;
		}
		const FVector At(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
		const FRotator Rot(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), 0.f);
		if (!Cam.IsValid() || Cam->GetWorld() != World)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			Cam = World->SpawnActor<ACameraActor>(At, Rot, P);
			if (!Cam.IsValid())
			{
				return;
			}
		}
		Cam->SetActorLocationAndRotation(At, Rot);
		Cam->GetCameraComponent()->SetFieldOfView(Args.Num() > 5 ? FCString::Atof(*Args[5]) : 60.f);
		PC->SetViewTargetWithBlend(Cam.Get(), 0.f);
	}));

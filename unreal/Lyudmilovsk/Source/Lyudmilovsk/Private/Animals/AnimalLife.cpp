#include "Animals/AnimalLife.h"
#include "LyudMath.h"
#include "LyudSimUnits.h"
#include "World/LyudPrefetch.h"
#include "World/LyudSimFiles.h"

#include "AnimalSim.h"
#include "Animals/AnimalActor.h"
#include "Animals/AnimalNameTags.h"
#include "LyudText.h"
#include "Birds/BirdFlightSubsystem.h"
#include "Birds/BirdLife.h"
#include "Birds/BirdSpecies.h"
#include "City/LyudCityThings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "Sea/LyudSea.h"
#include "Sea/LyudSwim.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "LyudGoodsItem.h"
#include "LyudInventory.h"
#include "LyudMotion.h"
#include "LyudSave.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Plants/PlantModel.h"
#include "Plants/PlantSpecies.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralPlant.h"
#include "Sky/Ephemeris.h"

#include <algorithm>
#include <cmath>


static TAutoConsoleVariable<int32> CVarAnimals(TEXT("lyud.Animals"), 1,
	TEXT("The town's cats and dogs (UAnimalLifeSubsystem): 1 on, 0 off (removes them at once; for benchmark A/B)."));
static TAutoConsoleVariable<float> CVarAnimalsPopulation(TEXT("lyud.Animals.Population"), 1.f,
	TEXT("Share of the cats and dogs to create (read when the animal life starts)."));
static TAutoConsoleVariable<int32> CVarAnimalsAnyMap(TEXT("lyud.Animals.AnyMap"), 0,
	TEXT("1: allow the animal life in any game map, empty until lyud.Animals.SpawnNear; 2: the town's whole population in any map."));
static TAutoConsoleVariable<int32> CVarAnimalsBodies(TEXT("lyud.Animals.Bodies"), 20,
	TEXT("Most cats and dogs drawn as furred bodies (AAnimalActor) at once, the nearest first (graphics levels: View distance)."), ECVF_Scalability);
// a body handed back waits hidden for the next animal of its breed; there was no end to them: every breed ever met kept
// the most bodies it ever had in view at once, and with them its mesh, clips and coats (the breed's prefetch is let go
// after lyud.Prefetch.ForgetFolderMinutes, but a spare body held it on) - docs/perfhunt/memory_bodies_1222.md
static TAutoConsoleVariable<int32> CVarAnimalsSpareBodies(TEXT("lyud.Animals.SpareBodies"), 6,
	TEXT("Hidden cat and dog bodies kept for reuse at most; past it the longest kept is destroyed (one a frame). Negative: no limit (old)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAnimalsSpareSeconds(TEXT("lyud.Animals.SpareSeconds"), 120.f,
	TEXT("A hidden cat or dog body not handed out again in this many seconds is destroyed (its breed's mesh and coats freed once no body ")
	TEXT("uses them; a new one loads in the background). 0: kept (only lyud.Animals.SpareBodies)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarAnimalsNewBodiesPerFrame(TEXT("lyud.Animals.NewBodiesPerFrame"), 2,
	TEXT("At most this many new cat and dog bodies (AAnimalActor spawned) in one frame, the nearest first; the others wait a frame or\n")
	TEXT("two undrawn, as one whose breed is still loading does (a teleport or a colony coming into reach made up to lyud.Animals.Bodies\n")
	TEXT("in one frame). A spare body handed out again is not counted. 0 = no limit (as before)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarAnimalsDrawCat(TEXT("lyud.Animals.DrawDistance"), 110.f,
	TEXT("Cats are drawn within this many metres of the camera (dogs within 1.6 times it; graphics levels: View distance)."), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarAnimalsIgnorePlayer(TEXT("lyud.Animals.IgnorePlayer"), 0,
	TEXT("1: the animals don't perceive the player (close-up screenshots, debugging)."));
static TAutoConsoleVariable<int32> CVarAnimalsBirds(TEXT("lyud.Animals.Birds"), 1,
	TEXT("1: cats and dogs and the bird life see each other (stalking, chasing, birds flee); 0: they ignore each other."));

namespace
{

	const TCHAR* BreedName(const LyudAnimals::FAnimal& A)
	{
		if (A.Kind == LyudAnimals::EKind::Cat)
		{
			return TEXT("Cat");
		}
		return A.Breed == 1 ? TEXT("Shepherd") : (A.Breed == 2 ? TEXT("Mutt") : (A.Breed == 3 ? TEXT("Maru") : TEXT("Laika")));
	}

	bool AnimalLifeIsTree(FName Species)
	{
		// shrubs and young plants are no refuge: only trees with a trunk to go up
		static const FName No[] = { TEXT("Juniper"), TEXT("SeaBuckthorn"), TEXT("SiberianDwarfPine"), TEXT("DwarfAlder"), TEXT("GoldenRhododendron"),
		                              TEXT("BarWillow") };
		for (const FName& N : No)
		{
			if (Species == N)
			{
				return false;
			}
		}
		return true;
	}
}

// --- the subsystem ------------------------------------------------------------------------------------

UAnimalLifeSubsystem::UAnimalLifeSubsystem() = default;
UAnimalLifeSubsystem::~UAnimalLifeSubsystem() = default;

UAnimalLifeSubsystem* UAnimalLifeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAnimalLifeSubsystem>() : nullptr;
}

bool UAnimalLifeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UAnimalLifeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAnimalLifeSubsystem, STATGROUP_Tickables);
}

void UAnimalLifeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// the town's animals live in Lvl_Scene01 (or anywhere with AnyMap 2); AnyMap 1 starts empty on the first SpawnAnimal
	bWantStart = InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")) || CVarAnimalsAnyMap.GetValueOnGameThread() >= 2;
	StartDelay = 0.6f;     // after the forests have scattered their trees
	// registered now, once per world, so the load (next tick) reaches Saved before Start() reads it
	if (bWantStart)
	{
		HookSave();
	}
}

void UAnimalLifeSubsystem::HookSave()
{
	// once per world: from OnWorldBeginPlay where the animals start with the map, else when they start (AnyMap 1)
	ULyudSaveSubsystem* Save = !bSaveHooked ? ULyudSaveSubsystem::Get(GetWorld()) : nullptr;
	if (!Save)
	{
		return;
	}
	bSaveHooked = true;
	Save->RegisterSaveObject(TEXT("AnimalLife"), this);
	Save->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncMemory(false); });
	Save->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncMemory(true); });
}

void UAnimalLifeSubsystem::Deinitialize()
{
	// (the save subsystem outlives the world: its hooks to this one go with it)
	if (ULyudSaveSubsystem* Save = bSaveHooked ? ULyudSaveSubsystem::Get(GetWorld()) : nullptr)
	{
		Save->OnAfterLoad.RemoveAll(this);
		Save->OnBeforeSave.RemoveAll(this);
		bSaveHooked = false;
	}
	Stop();
	Super::Deinitialize();
}

void UAnimalLifeSubsystem::InstallCallbacks()
{
	UWorld* World = GetWorld();
	LyudAnimals::FWorld& S = *Sim;
	// exact ground under an animal near the camera: from a little above the walk grid's height down (stairs, kerbs, the
	// Academgorodok's steps), never the roofs or the crowns over it
	S.Probe = [this, World](float X, float Y, float& Z)
	{
		if (!Sim)
		{
			return false;
		}
		const float G = Sim->GroundZ(X, Y);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(AnimalGround), false);
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		// (flying as a bird the animals look to the hero, who stands where he was: not his own capsule in the way)
		if (const UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(World); Flight && Flight->GetHero())
		{
			Q.AddIgnoredActor(Flight->GetHero());
		}
		// the static world only (not up onto a passer-by's capsule, a parked bike or a moving cabin), from a step above the ground it last stood on (Z in): from 1.2 m over the grid a cat under a bench or a table
		// popped up onto its top. A step up of at most StepUp is taken in a frame (stairs, a kerb); started inside
		// something (a seat's slab at that height, a riser) or finding nothing under it (the hint stale: put back on the
		// grid's ground, a body given out anew), it reads from over the grid as before
		constexpr float StepUp = 0.35f;
		const float Last = Z;
		if (FMath::IsFinite(Last) && Last > G - 1.f && Last < G + 30.f)
		{
			const float From = Last + StepUp + 0.03f;
			if (World->LineTraceSingleByObjectType(Hit, FVector(X * 100.0, Y * 100.0, From * 100.0), FVector(X * 100.0, Y * 100.0, (FMath::Min(Last, G) - 2.5f) * 100.0), FCollisionObjectQueryParams(ECC_WorldStatic), Q)
				&& !Hit.bStartPenetrating)
			{
				Z = (float)Hit.ImpactPoint.Z * 0.01f;
				return true;
			}
		}
		if (World->LineTraceSingleByObjectType(Hit, FVector(X * 100.0, Y * 100.0, (G + 1.2f) * 100.0), FVector(X * 100.0, Y * 100.0, (G - 2.5f) * 100.0),
			FCollisionObjectQueryParams(ECC_WorldStatic), Q))
		{
			Z = (float)Hit.ImpactPoint.Z * 0.01f;
			return true;
		}
		return false;
	};
	S.Sight = [World](const LyudAnimals::V3& From, const LyudAnimals::V3& To)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(AnimalSight), false);
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		// (flying as a bird the animals look to the hero, who stands where he was: not his own capsule in the way)
		if (const UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(World); Flight && Flight->GetHero())
		{
			Q.AddIgnoredActor(Flight->GetHero());
		}
		return !World->LineTraceSingleByChannel(Hit, LyudSimUnits::ToUE(From), LyudSimUnits::ToUE(To), ECC_Visibility, Q);
	};
}

bool UAnimalLifeSubsystem::Start()
{
	UWorld* World = GetWorld();
	TPimplPtr<LyudAnimals::FWorld> W = MakePimpl<LyudAnimals::FWorld>();
	W->ReadFileFn = &LyudSimFiles::Read;     // the engine's file layer, not std::ifstream (docs/packaging.md F2)
	if (!W->Load(LyudSimFiles::ContentDir(TEXT("AnimalsData"))))
	{
		UE_LOG(LogTemp, Warning, TEXT("AnimalLife: %s"), UTF8_TO_TCHAR(W->LastError.c_str()));
		return false;
	}
	Sim = MoveTemp(W);
	LyudAnimals::FWorld& S = *Sim;
	S.Opt.PopulationScale = FMath::Max(0.f, CVarAnimalsPopulation.GetValueOnGameThread());
	AddRealTrees();
	InstallCallbacks();
	UpdateClock();
	S.Populate();
	SyncMemory(false);
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	Renderer = World->SpawnActor<AAnimalLifeRenderer>(P);
	NameTags = World->SpawnActor<AAnimalNameTags>(P);
	int32 Cats = 0, Dogs = 0;
	for (const LyudAnimals::FAnimal& A : S.Animals)
	{
		(A.Kind == LyudAnimals::EKind::Cat ? Cats : Dogs)++;
	}
	UE_LOG(LogTemp, Display, TEXT("AnimalLife: %d cats, %d dogs in %d packs, %d places; sun %.2f..%.2f"), Cats, Dogs, (int32)S.Packs.size(),
		(int32)S.Places.size(), S.Sunrise, S.Sunset);
	return true;
}

bool UAnimalLifeSubsystem::StartEmpty(float GroundZ)
{
	UWorld* World = GetWorld();
	Sim = MakePimpl<LyudAnimals::FWorld>();
	LyudAnimals::FWorld& S = *Sim;
	S.NoGridZ = GroundZ;
	InstallCallbacks();
	UpdateClock();
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	Renderer = World->SpawnActor<AAnimalLifeRenderer>(P);
	NameTags = World->SpawnActor<AAnimalNameTags>(P);
	bWantStart = false;
	bStarted = true;
	UE_LOG(LogTemp, Display, TEXT("AnimalLife: started empty (no town map) for test animals"));
	return true;
}

void UAnimalLifeSubsystem::Stop()
{
	if (Renderer)
	{
		Renderer->Destroy();
		Renderer = nullptr;
	}
	if (NameTags)
	{
		NameTags->Destroy();
		NameTags = nullptr;
	}
	if (UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(GetWorld()))
	{
		Birds->SetBeasts(TArray<FBirdBeast>());
	}
	SyncMemory(true);      // a restart keeps the trust and names earned since the last save
	Sim.Reset();
	bStarted = false;
}

/** Trees of the town and the Academgorodok's square (the forests' and the hero plants'): what a cat runs up. The map's
 *  guessed yard trees are dropped once the real ones are there. */
void UAnimalLifeSubsystem::AddRealTrees()
{
	UWorld* World = GetWorld();
	LyudAnimals::FWorld& S = *Sim;
	int32 Trees = 0;
	for (TActorIterator<AProceduralForest> It(World); It; ++It)
	{
		Trees += It->NumTrees();
	}
	if (Trees == 0)
	{
		return;
	}
	S.Places.erase(std::remove_if(S.Places.begin(), S.Places.end(), [](const LyudAnimals::FPlace& P) { return P.Kind == LyudAnimals::EPlace::Refuge && P.Tag == "guess"; }), S.Places.end());
	// only trees near where cats live (a doorstep, a cellar, a feeder within 120 m): the rest would only cost
	TSet<FIntPoint> Lived;
	for (const LyudAnimals::FPlace& P : S.Places)
	{
		if (P.Kind == LyudAnimals::EPlace::Doorstep || P.Kind == LyudAnimals::EPlace::Basement || P.Kind == LyudAnimals::EPlace::Feeder)
		{
			Lived.Add(FIntPoint(FMath::FloorToInt(P.Pos.X / 60.f), FMath::FloorToInt(P.Pos.Y / 60.f)));
		}
	}
	auto NearLife = [&](const LyudAnimals::V3& P)
	{
		const FIntPoint C(FMath::FloorToInt(P.X / 60.f), FMath::FloorToInt(P.Y / 60.f));
		for (int32 DY = -2; DY <= 2; DY++)
		{
			for (int32 DX = -2; DX <= 2; DX++)
			{
				if (Lived.Contains(C + FIntPoint(DX, DY)))
				{
					return true;
				}
			}
		}
		return false;
	};
	TSet<FIntPoint> Taken;
	int32 Added = 0;
	for (TActorIterator<AProceduralForest> It(World); It; ++It)
	{
		It->ForEachTree([&](FName Species, const FTransform& Xf, float Age)
		{
			if (Age < 8.f || !AnimalLifeIsTree(Species))
			{
				return;
			}
			const LyudAnimals::V3 P = LyudSimUnits::FromUE<LyudAnimals::V3>(Xf.GetLocation());
			if (!S.Walkable(P.X, P.Y) || !NearLife(P))
			{
				return;
			}
			const FIntPoint Cell(FMath::FloorToInt(P.X / 6.f), FMath::FloorToInt(P.Y / 6.f));     // one per 6 m
			if (Taken.Contains(Cell))
			{
				return;
			}
			Taken.Add(Cell);
			S.AddRefuge(P, FMath::Clamp(Age * 0.12f, 1.8f, 3.2f));
			Added++;
		});
	}
	for (TActorIterator<AProceduralPlant> It(World); It; ++It)
	{
		const LyudAnimals::V3 P = LyudSimUnits::FromUE<LyudAnimals::V3>(It->GetActorLocation());
		if (S.Walkable(P.X, P.Y) && AnimalLifeIsTree(It->Species))
		{
			S.AddRefuge(P, 2.4f);
			Added++;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("AnimalLife: %d trees for the cats to go up (of %d forest trees)"), Added, Trees);
}

void UAnimalLifeSubsystem::UpdateClock()
{
	LyudAnimals::FWorld& S = *Sim;
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const float Was = S.Hour;
	S.Hour = LyudMath::DayHour(Now);
	float Jump = FMath::Abs(S.Hour - Was);
	Jump = FMath::Min(Jump, 24.f - Jump);
	const bool bJumped = bClockSeen && Jump > 0.25f;
	bClockSeen = true;
	const int32 Day = Now.GetDayOfYear() + Now.GetYear() * 400;
	if (Day != SunDay)
	{
		SunDay = Day;
		LyudEphemeris::TownSunTimes(Now, S.Sunrise, S.Sunset);
	}
	if (bJumped)
	{
		S.Resettle();
		UE_LOG(LogTemp, Display, TEXT("AnimalLife: the clock jumped %.2f h -> %.2f h; animals resettled"), Was, S.Hour);
	}
}

void UAnimalLifeSubsystem::UpdatePlayer()
{
	LyudAnimals::FWorld& S = *Sim;
	LyudAnimals::FPlayer& P = S.Player;
	const UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	// flying as a bird: the hero stands where he was, and the animals (Maru on her heel) keep to him, not to the bird
	bool bAsBird = false;
	if (const UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(World); Flight && Pawn && Pawn == Flight->GetBird())
	{
		Pawn = Flight->GetHero();
		bAsBird = true;
	}
	P.bPresent = Pawn != nullptr && CVarAnimalsIgnorePlayer.GetValueOnGameThread() == 0;
	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	if (PC)
	{
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		S.Camera = LyudSimUnits::FromUE<LyudAnimals::V3>(CamLoc);
	}
	if (!Pawn)
	{
		return;
	}
	const ACharacter* Char = Cast<ACharacter>(Pawn);
	const float Half = Pawn->GetSimpleCollisionHalfHeight();
	P.Feet = LyudSimUnits::FromUE<LyudAnimals::V3>(Pawn->GetActorLocation() - FVector(0.0, 0.0, Half));
	P.Vel = LyudSimUnits::FromUE<LyudAnimals::V3>(Pawn->GetVelocity());
	P.bCrouched = Char && Char->bIsCrouched;
	P.Eye = PC && !bAsBird ? LyudSimUnits::FromUE<LyudAnimals::V3>(CamLoc) : P.Feet + LyudAnimals::V3(0.f, 0.f, 1.6f);
	const FVector F = bAsBird ? Pawn->GetActorForwardVector() : CamRot.Vector();
	P.Facing = LyudAnimals::V3((float)F.X, (float)F.Y, (float)F.Z);
	if (!PC)
	{
		S.Camera = P.Eye;
	}
	// the friends' side: the hand held out, the bench, the water
	P.bOffer = bHandSet && bHandOffer;
	P.Palm = bHandSet ? LyudSimUnits::FromUE<LyudAnimals::V3>(HandPalm) : P.Feet + LyudAnimals::V3(P.Facing.X, P.Facing.Y, 0.f).Norm() * 0.45f + LyudAnimals::V3(0.f, 0.f, P.bCrouched ? 0.35f : 0.8f);
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn);
	P.bSeated = Hero && Hero->IsSeated() && !Hero->IsOnBike() && !Hero->IsLeadingBike();
	if (P.bSeated)
	{
		// the seat's frame: origin on the floor under the cushion's front edge, X the way the sitter faces
		const FTransform Seat = Hero->SeatWorld();
		const FVector Fwd = Seat.GetUnitAxis(EAxis::X);
		// (the lap is the thighs' top, 15 cm over the cushion: a fixed 57 cm, right on a 42 cm bench, floated a cat over the
		// lap of a low deck chair and sank it into a high stool's sitter)
		P.Lap = LyudSimUnits::FromUE<LyudAnimals::V3>(Seat.GetLocation() - Fwd * 16.0 + FVector(0.0, 0.0, (double)Hero->GetSeatZ() + 15.0));
		const ULyudCityThings* Things = ULyudCityThings::Get(World);
		if (Things && Things->IsLyingOnThing())
		{
			// lying on a bed (his body hidden, the bed's frame 40 cm out from its middle): a lap cat curls up on the bed's
			// surface beside him, a hand in from the edge, instead of on a sitter's lap, floating at the edge
			P.Lap = LyudSimUnits::FromUE<LyudAnimals::V3>(Seat.GetLocation() - Fwd * 22.0 + FVector(0.0, 0.0, (double)Hero->GetSeatZ()));
		}
		P.SeatYaw = FMath::DegreesToRadians((float)Fwd.Rotation().Yaw);
		P.Feet = LyudSimUnits::FromUE<LyudAnimals::V3>(Seat.GetLocation() + Fwd * 12.0);
	}
	const ULyudSwimComponent* Swim = ULyudSwimComponent::Get(World);
	P.bSwimming = Swim && Swim->IsSwimming();
	if (P.bSwimming)
	{
		const ALyudSea* Sea = ALyudSea::Get(World);
		P.WaterZ = Sea ? Sea->SurfaceZ(Pawn->GetActorLocation()) * 0.01f : P.Feet.Z + 1.2f;
	}
}

/** Birds on the ground near the cats and dogs go to the animals as prey; the cats and dogs go to the bird life as
 *  beasts to flee from; birds a cat pounced at or a dog ran into are scared up. */
void UAnimalLifeSubsystem::LinkBirds(float DeltaTime)
{
	LyudAnimals::FWorld& S = *Sim;
	UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(GetWorld());
	const bool bOn = Birds && Birds->IsRunning() && CVarAnimalsBirds.GetValueOnGameThread() != 0;
	if (!bOn)
	{
		S.Prey.clear();
		S.ScaredBirds.clear();
		return;
	}
	// Kept from frame to frame and emptied, not made anew: the list was a heap allocation every frame. (One list for
	// the game thread, which alone ticks this; the bird life copies it into its own.)
	static TArray<FBirdBeast> Beasts;
	Beasts.Reset();
	for (const LyudAnimals::FAnimal& A : S.Animals)
	{
		if (A.Act == LyudAnimals::EAct::Sleep || A.Up > 0.5f || A.Tier > 2)
		{
			continue;
		}
		FBirdBeast B;
		B.Location = LyudSimUnits::ToUE(A.Pos);
		B.Velocity = LyudSimUnits::ToUE(A.Vel);
		B.bCat = A.Kind == LyudAnimals::EKind::Cat;
		B.bStalking = A.Act == LyudAnimals::EAct::Stalk || A.Act == LyudAnimals::EAct::Crouch;
		Beasts.Add(B);
	}
	Birds->SetBeasts(Beasts);
	for (int32 Id : S.ScaredBirds)
	{
		FBirdLifeInfo Info;
		if (Birds->GetBird(Id, Info))
		{
			Birds->Scare(Info.Location, 400.f, 1.4f);
		}
	}
	S.ScaredBirds.clear();
	// the prey list, a few times a second: ground birds within 25 m of an awake animal near the camera
	PreyTimer -= DeltaTime;
	if (PreyTimer > 0.f)
	{
		return;
	}
	PreyTimer = 0.25f;
	S.Prey.clear();
	TSet<int32> Seen;
	for (const LyudAnimals::FAnimal& A : S.Animals)
	{
		if (A.Tier > 1 || A.Act == LyudAnimals::EAct::Sleep || A.Up > 0.f)
		{
			continue;
		}
		for (int32 Id : Birds->FindBirdsNear(LyudSimUnits::ToUE(A.Pos), 2500.f))
		{
			if (Seen.Contains(Id))
			{
				continue;
			}
			Seen.Add(Id);
			FBirdLifeInfo Info;
			if (!Birds->GetBird(Id, Info))
			{
				continue;
			}
			LyudAnimals::FPrey P;
			P.Id = Id;
			P.Pos = LyudSimUnits::FromUE<LyudAnimals::V3>(Info.Location);
			const FBirdSpecies* Sp = UBirdSpeciesLibrary::Find(Info.SpeciesId);
			P.Size = Sp ? Sp->LengthM() : 0.2f;
			const bool bGroundAct = Info.Activity == EBirdActivity::Forage || Info.Activity == EBirdActivity::Peck
				|| Info.Activity == EBirdActivity::Watch || Info.Activity == EBirdActivity::Perch || Info.Activity == EBirdActivity::Preen;
			P.bGround = bGroundAct && P.Pos.Z - S.GroundZ(P.Pos.X, P.Pos.Y) < 0.6f;
			S.Prey.push_back(P);
		}
		if (S.Prey.size() > 200)
		{
			break;
		}
	}
}

void UAnimalLifeSubsystem::Tick(float DeltaTime)
{
	if (CVarAnimals.GetValueOnGameThread() == 0)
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
		HookSave();
		bStarted = Start();
		if (!bStarted)
		{
			return;
		}
	}
	LyudAnimals::FWorld& S = *Sim;
	// animals added since (the townsfolk's pets): what the save remembers of them
	for (int32 I = Remembered; I < (int32)S.Animals.size(); I++)
	{
		if (const FAnimalMemory* M = Saved.Find(I))
		{
			LyudAnimals::FAnimal& A = S.Animals[I];
			A.Trust = FMath::IsFinite(M->Trust) ? FMath::Clamp(M->Trust, 0.f, 1.f) : 0.f;
			A.Bond = FMath::IsFinite(M->Bond) ? FMath::Max(M->Bond, 0.f) : 0.f;
			A.Name = TCHAR_TO_UTF8(*M->Name);
		}
	}
	Remembered = FMath::Max(Remembered, (int32)S.Animals.size());
	UpdateClock();
	UpdatePlayer();
	LinkBirds(DeltaTime);
	S.Step(DeltaTime);
	DispatchEvents();
	if (Renderer)
	{
		Renderer->Draw(S, LyudSimUnits::ToUE(S.Camera));
	}
	SaveTimer -= DeltaTime;
	if (SaveTimer <= 0.f)
	{
		SaveTimer = 2.f;
		SyncMemory(true);
	}
}

void UAnimalLifeSubsystem::DispatchEvents()
{
	LyudAnimals::FWorld& S = *Sim;
	// taken out of the sim (not copied each frame); any a handler adds meanwhile stay for the next frame
	std::vector<LyudAnimals::FEvent> Events;
	Events.swap(S.Events);
	for (const LyudAnimals::FEvent& E : Events)
	{
		const FName Name(LyudAnimals::EventName(E.Kind));
		if (Renderer)
		{
			if (AAnimalActor* Body = Renderer->BodyOf(E.Animal))
			{
				Body->Vocalize(Name);
			}
		}
		OnAnimalEvent.Broadcast(E.Animal, Name);
	}
	// the buffer goes back to the sim to be filled again without a new allocation (unless handlers added events meanwhile)
	if (Sim && &*Sim == &S && S.Events.empty())
	{
		Events.clear();
		Events.swap(S.Events);
	}
}

void UAnimalLifeSubsystem::SyncMemory(bool bToSave)
{
	if (!Sim)
	{
		return;
	}
	const int32 Num = (int32)Sim->Animals.size();
	if (bToSave)
	{
		// an animal whose trust fell back to 0 must not keep its old values; one not added yet (the townsfolk's pets join
		// after the start) keeps what the save had for it
		for (auto It = Saved.CreateIterator(); It; ++It)
		{
			if (It->Key < Num)
			{
				It.RemoveCurrent();
			}
		}
	}
	else
	{
		Remembered = Num;
	}
	for (LyudAnimals::FAnimal& A : Sim->Animals)
	{
		if (bToSave)
		{
			if (A.Trust > 0.f || A.Bond > 0.f || !A.Name.empty())
			{
				FAnimalMemory& M = Saved.FindOrAdd(A.Id);
				M.Trust = A.Trust;
				M.Bond = A.Bond;
				M.Name = UTF8_TO_TCHAR(A.Name.c_str());
			}
		}
		else if (const FAnimalMemory* M = Saved.Find(A.Id))
		{
			// a corrupt or hand-edited slot must not feed NaN into the sim
			A.Trust = FMath::IsFinite(M->Trust) ? FMath::Clamp(M->Trust, 0.f, 1.f) : 0.f;
			A.Bond = FMath::IsFinite(M->Bond) ? FMath::Max(M->Bond, 0.f) : 0.f;
			A.Name = TCHAR_TO_UTF8(*M->Name);
		}
		else
		{
			// not in the loaded save: a stranger again (not the trust or the friend made since that save)
			A.Trust = 0.f;
			A.Bond = 0.f;
			A.Name.clear();
		}
	}
	// a dog out on a walk that the loaded save does not know as a friend: the walk is over, not a stranger at heel
	if (!bToSave && Sim->Walker >= 0 && Sim->Walker < Num && Sim->Animals[Sim->Walker].Bond < LyudAnimals::FWorld::FriendBond)
	{
		Sim->EndWalk(false);
	}
}

bool UAnimalLifeSubsystem::GetAnimal(int32 Id, FAnimalInfo& Out) const
{
	if (!Sim || Id < 0 || Id >= (int32)Sim->Animals.size())
	{
		return false;
	}
	const LyudAnimals::FAnimal& A = Sim->Animals[Id];
	Out.Id = Id;
	Out.Kind = A.Kind == LyudAnimals::EKind::Cat ? EAnimalKind::Cat : EAnimalKind::Dog;
	Out.Breed = BreedName(A);
	Out.Coat = NAME_None;
	Out.bFemale = A.bFemale;
	Out.bYoung = A.bYoung;
	Out.Location = LyudSimUnits::ToUE(Sim->RenderPos(A));
	Out.Velocity = LyudSimUnits::ToUE(A.Vel);
	Out.Yaw = FMath::RadiansToDegrees(A.Yaw);
	Out.Activity = (EAnimalActivity)(uint8)A.Act;
	Out.Goal = LyudAnimals::GoalName(A.Goal);
	Out.Hunger = A.Hunger;
	Out.Tired = A.Tired;
	Out.Playful = A.Playful;
	Out.Lonely = A.Lonely;
	Out.Curious = A.Curious;
	Out.Fear = A.Fear;
	Out.Trust = A.Trust;
	Out.Bond = A.Bond;
	Out.bFriend = A.Bond >= LyudAnimals::FWorld::FriendBond;
	Out.NameKey = UTF8_TO_TCHAR(A.NameKey.c_str());
	Out.Name = !A.Name.empty() ? FString(UTF8_TO_TCHAR(A.Name.c_str())) : (!A.NameKey.empty() ? LyudText::Get(Out.NameKey).ToString() : FString());
	Out.bNoticedPlayer = A.bNoticed;
	Out.Actor = Renderer ? Renderer->BodyOf(Id) : nullptr;
	return true;
}

TArray<int32> UAnimalLifeSubsystem::FindAnimalsNear(FVector Location, float Radius) const
{
	TArray<int32> Out;
	if (!Sim)
	{
		return Out;
	}
	std::vector<int> Ids;
	Sim->Near(LyudSimUnits::FromUE<LyudAnimals::V3>(Location), Radius * 0.01f, Ids);
	for (int I : Ids)
	{
		Out.Add(I);
	}
	return Out;
}

void UAnimalLifeSubsystem::Scare(FVector Location, float Radius, float Strength)
{
	if (Sim)
	{
		Sim->Scare(LyudSimUnits::FromUE<LyudAnimals::V3>(Location), Radius * 0.01f, Strength);
	}
}

int32 UAnimalLifeSubsystem::SpawnAnimal(FName Breed, int32 Coat, FVector Location, bool bYoung)
{
	if (!Sim && !StartEmpty((float)Location.Z * 0.01f))
	{
		return -1;
	}
	const FString B = Breed.ToString();
	const LyudAnimals::EKind Kind = B.Equals(TEXT("Cat"), ESearchCase::IgnoreCase) ? LyudAnimals::EKind::Cat : LyudAnimals::EKind::Dog;
	const int Br = B.Equals(TEXT("Shepherd"), ESearchCase::IgnoreCase) ? 1 : (B.Equals(TEXT("Mutt"), ESearchCase::IgnoreCase) ? 2
		: (B.Equals(TEXT("Maru"), ESearchCase::IgnoreCase) ? 3 : 0));
	LyudAnimals::V3 P = LyudSimUnits::FromUE<LyudAnimals::V3>(Location);
	const int Id = Sim->AddAnimal(Kind, Br, FMath::Max(0, Coat), P, bYoung);
	LyudAnimals::FAnimal& A = Sim->Animals[Id];
	A.Range = 6.f;           // keeps round its spot
	A.Friendly = 0.7f;
	if (Br == 3)
	{
		A.NameKey = "animal.maru.name";
		A.bFemale = true;
		A.Friendly = 0.95f;
	}
	return Id;
}

bool UAnimalLifeSubsystem::Hail(int32 Id)
{
	return Sim && Sim->Hail(Id);
}

bool UAnimalLifeSubsystem::OfferHand(int32 Id) { return Sim && Sim->OfferHand(Id); }
bool UAnimalLifeSubsystem::StrokeAnimal(int32 Id) { return Sim && Sim->Stroke(Id); }
void UAnimalLifeSubsystem::EndStroke(int32 Id) { if (Sim) { Sim->EndStroke(Id); } }
bool UAnimalLifeSubsystem::OfferFood(int32 Id, float Like)
{
	if (!Sim)
	{
		return false;
	}
	Sim->Player.bOffer = true;      // asked before this frame's UpdatePlayer saw the hand
	return Sim->OfferFood(Id, Like);
}
bool UAnimalLifeSubsystem::StartWalk(int32 Id) { return Sim && Sim->StartWalk(Id); }
void UAnimalLifeSubsystem::EndWalk(bool bHome) { if (Sim) { Sim->EndWalk(bHome); } }
int32 UAnimalLifeSubsystem::Walker() const { return Sim ? Sim->Walker : -1; }
int32 UAnimalLifeSubsystem::LapCat() const { return Sim ? Sim->LapCat : -1; }
bool UAnimalLifeSubsystem::IsFriend(int32 Id) const { return Sim && Sim->IsFriend(Id); }

void UAnimalLifeSubsystem::SetPlayerHand(bool bSet, const FVector& Palm, bool bOffer)
{
	bHandSet = bSet;
	HandPalm = Palm;
	bHandOffer = bSet && bOffer;
}

AAnimalActor* UAnimalLifeSubsystem::BodyOf(int32 Id) const
{
	return Renderer ? Renderer->BodyOf(Id) : nullptr;
}

void UAnimalLifeSubsystem::Befriend(int32 Id)
{
	if (Sim && Id >= 0 && Id < (int32)Sim->Animals.size())
	{
		LyudAnimals::FAnimal& A = Sim->Animals[Id];
		A.Trust = FMath::Max(A.Trust, 0.8f);
		A.Fear = 0.f;
		if (A.Bond < LyudAnimals::FWorld::FriendBond)
		{
			A.Bond = LyudAnimals::FWorld::FriendBond + 0.1f;
			LyudAnimals::FEvent E;
			E.Kind = LyudAnimals::EEvent::Befriended;
			E.Animal = Id;
			E.Other = -1;
			E.Pos = A.Pos;
			Sim->Events.push_back(E);
		}
		SyncMemory(true);
	}
}

void UAnimalLifeSubsystem::SetAnimalName(int32 Id, const FString& InName)
{
	if (Sim && Id >= 0 && Id < (int32)Sim->Animals.size())
	{
		Sim->Animals[Id].Name = TCHAR_TO_UTF8(*InName);
		SyncMemory(true);
	}
}

int32 UAnimalLifeSubsystem::NumAnimals() const
{
	return Sim ? (int32)Sim->Animals.size() : 0;
}

FString UAnimalLifeSubsystem::Report() const
{
	if (!Sim)
	{
		return TEXT("animal life not running");
	}
	return FString::Printf(TEXT("%s | bodies %d"), UTF8_TO_TCHAR(Sim->Report().c_str()), Renderer ? Renderer->BodiesLastFrame : 0);
}

FString UAnimalLifeSubsystem::Describe(int32 Id) const
{
	return Sim ? FString(UTF8_TO_TCHAR(Sim->Describe(Id).c_str())) : FString();
}

void UAnimalLifeSubsystem::DumpDay(float StartHour, float Hours, const FString& OutCsv)
{
	if (!Sim)
	{
		return;
	}
	LyudAnimals::FWorld& S = *Sim;
	FString Csv = TEXT("hour,id,kind,act,goal,x,y\n");
	const float Dt = 0.2f;
	float Hour = StartHour, Next = 0.f;
	S.Probe = nullptr;
	S.Sight = nullptr;
	for (float T = 0.f; T < Hours * 3600.f; T += Dt)
	{
		Hour += Dt / 3600.f;
		S.Hour = FMath::Fmod(Hour, 24.f);
		S.Step(Dt);
		S.Events.clear();
		if (T >= Next)
		{
			Next += 600.f;
			for (const LyudAnimals::FAnimal& A : S.Animals)
			{
				Csv += FString::Printf(TEXT("%.2f,%d,%s,%s,%s,%.1f,%.1f\n"), S.Hour, A.Id, A.Kind == LyudAnimals::EKind::Cat ? TEXT("Cat") : TEXT("Dog"),
					UTF8_TO_TCHAR(LyudAnimals::ActName(A.Act)), UTF8_TO_TCHAR(LyudAnimals::GoalName(A.Goal)), A.Pos.X, A.Pos.Y);
			}
		}
	}
	FFileHelper::SaveStringToFile(Csv, *OutCsv);
	InstallCallbacks();
}

// --- console ------------------------------------------------------------------------------------------

static void AnimalsReport(const TArray<FString>& Args, UWorld* World)
{
	if (UAnimalLifeSubsystem* L = UAnimalLifeSubsystem::Get(World))
	{
		UE_LOG(LogTemp, Display, TEXT("AnimalLife: %s"), *L->Report());
		if (Args.Num() > 0)
		{
			UE_LOG(LogTemp, Display, TEXT("AnimalLife: %s"), *L->Describe(FCString::Atoi(*Args[0])));
		}
	}
}

static void AnimalsSpawnNear(const TArray<FString>& Args, UWorld* World)
{
	UAnimalLifeSubsystem* L = UAnimalLifeSubsystem::Get(World);
	if (!L || Args.Num() < 1)
	{
		return;
	}
	FVector At = FVector::ZeroVector;
	if (Args.Num() >= 5)
	{
		At = FVector(FCString::Atof(*Args[2]), FCString::Atof(*Args[3]), FCString::Atof(*Args[4]));
	}
	else if (APlayerController* PC = World->GetFirstPlayerController())
	{
		FVector Loc;
		FRotator Rot;
		PC->GetPlayerViewPoint(Loc, Rot);
		At = Loc + FRotator(0.f, Rot.Yaw, 0.f).Vector() * 300.f;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 3000), ECC_Visibility))
		{
			At = Hit.ImpactPoint;
		}
	}
	const int32 Id = L->SpawnAnimal(FName(*Args[0]), Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0, At);
	UE_LOG(LogTemp, Display, TEXT("AnimalLife: spawned %s %d at %s"), *Args[0], Id, *At.ToString());
}

static void AnimalsDumpDay(const TArray<FString>& Args, UWorld* World)
{
	if (UAnimalLifeSubsystem* L = UAnimalLifeSubsystem::Get(World))
	{
		const float H = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
		const float N = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 24.f;
		const FString Out = Args.Num() > 2 ? Args[2] : FPaths::ProjectSavedDir() / TEXT("AnimalSim/day.csv");
		L->DumpDay(H, N, Out);
		UE_LOG(LogTemp, Display, TEXT("AnimalLife: day dumped to %s"), *Out);
	}
}

static void AnimalsHail(const TArray<FString>& Args, UWorld* World)
{
	UAnimalLifeSubsystem* L = UAnimalLifeSubsystem::Get(World);
	if (!L || !L->GetSim())
	{
		return;
	}
	int32 Id = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : -1;
	if (Id < 0)
	{
		// the named animal nearest the player
		const APlayerController* PC = World->GetFirstPlayerController();
		const FVector At = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
		float Best = 1e12f;
		for (const LyudAnimals::FAnimal& A : L->GetSim()->Animals)
		{
			const float D = (float)FVector::DistSquared(LyudSimUnits::ToUE(A.Pos), At);
			if (!A.NameKey.empty() && D < Best)
			{
				Best = D;
				Id = A.Id;
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("AnimalLife: hail %d -> %d"), Id, L->Hail(Id) ? 1 : 0);
}

static void AnimalsScare(const TArray<FString>& Args, UWorld* World)
{
	UAnimalLifeSubsystem* L = UAnimalLifeSubsystem::Get(World);
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (L && PC && PC->GetPawn())
	{
		L->Scare(PC->GetPawn()->GetActorLocation(), (Args.Num() > 0 ? FCString::Atof(*Args[0]) : 20.f) * 100.f, 1.f);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GAnimalsReport(TEXT("lyud.Animals.Report"), TEXT("lyud.Animals.Report [id]: what the cats and dogs do (and one animal's needs)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AnimalsReport));
static FAutoConsoleCommandWithWorldAndArgs GAnimalsSpawn(TEXT("lyud.Animals.SpawnNear"), TEXT("lyud.Animals.SpawnNear <Cat|Laika|Shepherd|Mutt|Maru> [coat] [x y z]: one animal that keeps to its spot (any level)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AnimalsSpawnNear));
static FAutoConsoleCommandWithWorldAndArgs GAnimalsDump(TEXT("lyud.Animals.DumpDay"), TEXT("lyud.Animals.DumpDay [start_hour hours csv]: the day headless, for tools/animalsim/render_animals.py."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AnimalsDumpDay));
static FAutoConsoleCommandWithWorldAndArgs GAnimalsHail(TEXT("lyud.Animals.Hail"), TEXT("lyud.Animals.Hail [id]: speak to an animal as E does (default: the named one nearest the player, Maru)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AnimalsHail));
static FAutoConsoleCommandWithWorldAndArgs GAnimalsScare(TEXT("lyud.Animals.Scare"), TEXT("lyud.Animals.Scare [m]: a loud noise at the player."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&AnimalsScare));

// --- drawing ------------------------------------------------------------------------------------------

AAnimalLifeRenderer::AAnimalLifeRenderer()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AAnimalLifeRenderer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DropGiftActor();
	Super::EndPlay(EndPlayReason);
}

void AAnimalLifeRenderer::DropGiftActor()
{
	if (Gift)
	{
		Gift->Destroy();
	}
	Gift = nullptr;
	GiftKind = -1;
	bGiftDropped = false;
}

void AAnimalLifeRenderer::DrawGift(const LyudAnimals::FWorld& World)
{
	const bool bHasDog = World.HeroDog >= 0 && World.HeroDog < (int)World.Animals.size();
	const LyudAnimals::FAnimal* Dog = bHasDog ? &World.Animals[World.HeroDog] : nullptr;
	const int32 Carry = Dog && Dog->Carry >= 0 && Dog->Carry < LyudAnimals::FWorld::GiftNum ? Dog->Carry : -1;
	AAnimalActor* Body = Dog ? BodyOf(World.HeroDog) : nullptr;
	USkeletalMeshComponent* Skel = Body ? Body->Body.Get() : nullptr;
	static const FName JawN(TEXT("jaw")), HeadN(TEXT("head"));
	// where it is held: a little way along the lower jaw from its hinge (the head-to-jaw line points forward and down
	// the muzzle), across the mouth
	auto Hold = [&](FVector& At, FRotator& Rot)
	{
		if (!Skel || Skel->GetBoneIndex(JawN) == INDEX_NONE || Skel->GetBoneIndex(HeadN) == INDEX_NONE)
		{
			return false;
		}
		const FVector Jaw = Skel->GetSocketLocation(JawN), Head = Skel->GetSocketLocation(HeadN);
		FVector Fwd = Jaw - Head;
		Fwd = Fwd.IsNearlyZero() ? Body->GetActorForwardVector() : Fwd.GetSafeNormal();
		At = Jaw + Fwd * (8.0 * FMath::Max(Body->Size, 0.3f)) - FVector(0.0, 0.0, 1.0);
		Rot = FRotator(0.f, (float)Fwd.Rotation().Yaw + 90.f, 0.f);
		return true;
	};
	if (Carry >= 0)
	{
		if (Gift && (GiftKind != Carry || bGiftDropped))
		{
			DropGiftActor();
		}
		FVector At;
		FRotator Rot;
		if (!Hold(At, Rot))
		{
			if (Gift)
			{
				Gift->SetActorHiddenInGame(true);      // her body is not drawn (far off): nor is what she carries
			}
			return;
		}
		if (!Gift && GiftKind != Carry)     // tried once per carry: a missing mesh is not looked up again every frame
		{
			// a stick and a cone: the corvids' items (/Game/Birds/Items, origin at the middle, long along X); a shell, a
			// ball and a mitten: the item table's own look (as the vending machine's goods), that pickups are drawn with
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			static const TCHAR* const Corvid[LyudAnimals::FWorld::GiftNum] = { TEXT("Stick"), TEXT("PineCone"), nullptr, nullptr, nullptr };
			static const TCHAR* const Items[LyudAnimals::FWorld::GiftNum] = { nullptr, nullptr, TEXT("seashell"), TEXT("rubber_ball"), TEXT("lost_mitten") };
			UStaticMesh* Mesh = nullptr;
			if (Corvid[Carry])
			{
				const FString Name = FString::Printf(TEXT("SM_CorvidItem_%s"), Corvid[Carry]);
				Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Birds/Items/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			if (Mesh)
			{
				if (AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>(At, Rot, P))
				{
					UStaticMeshComponent* C = A->GetStaticMeshComponent();
					C->SetMobility(EComponentMobility::Movable);
					C->SetStaticMesh(Mesh);
					C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					C->LightingChannels.bChannel1 = true;       // the outdoor sun
					C->bAffectDynamicIndirectLighting = false;  // it moves every frame: out of Lumen
					C->bAffectDistanceFieldLighting = false;
					C->MarkRenderStateDirty();
					Gift = A;
				}
			}
			else if (Items[Carry] && ULyudInventory::FindDef(Items[Carry]))
			{
				if (ALyudGoodsItem* G = GetWorld()->SpawnActor<ALyudGoodsItem>(At, Rot, P))
				{
					G->Init(Items[Carry]);
					Gift = G;
				}
			}
			GiftKind = Carry;
			bGiftDropped = false;
		}
		if (Gift)
		{
			Gift->SetActorLocationAndRotation(At, Rot);
			Gift->SetActorHiddenInGame(false);
		}
		return;
	}
	if (!Gift)
	{
		GiftKind = -1;
		return;
	}
	if (!bGiftDropped)
	{
		// let go: laid at the hero's feet (a gift), or dropped where she is (he went off); not seen let go (her body gone,
		// so it was hidden), it is gone with her
		if (Gift->IsHidden())
		{
			DropGiftActor();
			return;
		}
		bGiftDropped = true;
		GiftT = 0.f;
		GiftFrom = Gift->GetActorLocation();
		FVector To = GiftFrom;
		if (Dog && Dog->Moment == LyudAnimals::EMoment::Give && World.Player.bPresent)
		{
			const FVector Feet = LyudSimUnits::ToUE(World.Player.Feet);
			const FVector2D Off(GiftFrom.X - Feet.X, GiftFrom.Y - Feet.Y);
			const float Keep = 45.f;    // cm in front of his feet
			if (Off.Size() > Keep)
			{
				const FVector2D N = Off.GetSafeNormal() * Keep;
				To.X = Feet.X + N.X;
				To.Y = Feet.Y + N.Y;
			}
		}
		// on the ground under it, its bottom on it
		const FBox Box = Gift->GetComponentsBoundingBox(true);     // (its parts have no collision)
		const double Under = FMath::Clamp(GiftFrom.Z - Box.Min.Z, 0.0, 12.0);
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(AnimalGift), false);
		Q.AddIgnoredActor(Gift);
		if (Body)
		{
			Q.AddIgnoredActor(Body);
		}
		if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			Q.AddIgnoredActor(Pawn);
		}
		To.Z = GetWorld()->LineTraceSingleByChannel(Hit, FVector(To.X, To.Y, GiftFrom.Z + 30.0), FVector(To.X, To.Y, GiftFrom.Z - 300.0), ECC_Visibility, Q)
			? Hit.ImpactPoint.Z + Under : (Dog ? Dog->Pos.Z * 100.0 + Under : GiftFrom.Z);
		GiftTo = To;
	}
	const float Dt = GetWorld()->GetDeltaSeconds();
	GiftT += Dt;
	// eased down (lyud.Anim.Smooth): forward and down in a third of a second, falling faster as it goes; else at once
	constexpr float Fall = 0.35f;
	const float T = LyudMotion::Smooth() ? FMath::Clamp(GiftT / Fall, 0.f, 1.f) : 1.f;
	const float Along = T * T * (3.f - 2.f * T);
	FVector At = FMath::Lerp(GiftFrom, GiftTo, (double)Along);
	At.Z = FMath::Lerp(GiftFrom.Z, GiftTo.Z, (double)(T * T));
	Gift->SetActorLocation(At);
	// it lies there a while (he has it at his feet to look at), gone once he is well off or after a minute
	const bool bFar = World.Player.bPresent && FVector::DistSquared(LyudSimUnits::ToUE(World.Player.Feet), GiftTo) > 2500.0 * 2500.0;
	if (GiftT > 60.f || bFar)
	{
		DropGiftActor();
	}
}

AAnimalActor* AAnimalLifeRenderer::BodyOf(int32 Id) const
{
	const TObjectPtr<AAnimalActor>* B = Bodies.Find(Id);
	return B ? B->Get() : nullptr;
}

void AAnimalLifeRenderer::Draw(const LyudAnimals::FWorld& World, const FVector& Camera)
{
	const int32 Max = FMath::Max(0, CVarAnimalsBodies.GetValueOnGameThread());
	const float CatDist = CVarAnimalsDrawCat.GetValueOnGameThread() * 100.f;
	// the nearest animals within their draw distance (dogs are bigger: seen farther), not ones gone into a cellar
	// inline: no heap per frame (a crowd beyond 64 in range spills over, as before)
	TArray<TPair<float, int32>, TInlineAllocator<64>> Want;
	for (const LyudAnimals::FAnimal& A : World.Animals)
	{
		if (A.Pet == LyudAnimals::EPet::Indoors || A.Cellar >= 0)
		{
			continue;       // somebody's pet behind its door (AnimalPetsSim.cpp), a cat gone in at a cellar window
		}
		if (A.bInCellar)
		{
			continue;       // a cat gone in at a cellar window (AnimalSim.cpp, Flee)
		}
		const float D = (float)FVector::Dist(LyudSimUnits::ToUE(World.RenderPos(A)), Camera);
		// one that has a body keeps it a little farther and ranks a little nearer: no body blinking off and on at the
		// draw distance, nor two animals at the cap's edge trading one body back and forth in view
		const bool bHas = Bodies.Contains(A.Id);
		const float Lim = (A.Kind == LyudAnimals::EKind::Cat ? CatDist : CatDist * 1.6f) * (bHas ? 1.08f : 1.f);
		if (D < Lim)
		{
			Want.Emplace(bHas ? D * 0.85f : D, A.Id);
		}
	}
	Want.Sort([](const TPair<float, int32>& L, const TPair<float, int32>& R) { return L.Key < R.Key; });
	// a level change (lyud.Anim.RateScale): the bodies there are, shown and spare, take the new animation rates
	const float RateScale = LyudMotion::AnimRateScale();
	if (RateScale != AppliedAnimRate)
	{
		AppliedAnimRate = RateScale;
		for (const TPair<int32, TObjectPtr<AAnimalActor>>& B : Bodies)
		{
			if (B.Value)
			{
				LyudMotion::ApplyAnimRate(B.Value->Body, false);
			}
		}
		for (AAnimalActor* B : Spare)
		{
			if (B)
			{
				LyudMotion::ApplyAnimRate(B->Body, false);
			}
		}
	}
	if (Want.Num() > Max)
	{
		Want.SetNum(Max);
	}
	DrawFrame++;
	const float Dt = GetWorld()->GetDeltaSeconds();
	const int32 NewCap = CVarAnimalsNewBodiesPerFrame.GetValueOnGameThread();
	int32 NewMade = 0;
	// Want is at most lyud.Animals.Bodies long (20): a look along it, not a set built every frame
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (SpareSince.Num() != Spare.Num())
	{
		SpareSince.Init(Now, Spare.Num());
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		const int32 BodyId = It->Key;
		if (!Want.ContainsByPredicate([BodyId](const TPair<float, int32>& W) { return W.Value == BodyId; }))
		{
			if (It->Value)
			{
				It->Value->SetActorHiddenInGame(true);
				It->Value->SetActorTickEnabled(false);
				Spare.Add(It->Value);
				SpareSince.Add(Now);
			}
			It.RemoveCurrent();
		}
	}
	// the longest kept spare goes past the cap or once kept a while (one a frame: no frame destroys a colony's worth)
	const int32 SpareCap = CVarAnimalsSpareBodies.GetValueOnGameThread();
	const float SpareSeconds = CVarAnimalsSpareSeconds.GetValueOnGameThread();
	if (Spare.Num() > 0 && ((SpareCap >= 0 && Spare.Num() > SpareCap) || (SpareSeconds > 0.f && Now - SpareSince[0] > SpareSeconds)))
	{
		AAnimalActor* Old = Spare[0];
		Spare.RemoveAt(0);
		SpareSince.RemoveAt(0);
		if (IsValid(Old))
		{
			Old->Destroy();
		}
	}
	for (const auto& W : Want)
	{
		const int32 Id = W.Value;
		const LyudAnimals::FAnimal& A = World.Animals[Id];
		AAnimalActor* Body = BodyOf(Id);
		const bool bNew = !Body;
		if (!Body)
		{
			const FName Breed = BreedName(A);     // a name-table lookup: only for a body being given out
			// a spare body of the same breed if there is one (its mesh stays loaded), else a new one
			int32 Pick = INDEX_NONE;
			for (int32 I = Spare.Num() - 1; I >= 0; --I)
			{
				if (Spare[I] && Spare[I]->Breed == Breed)
				{
					// in the same coat if there is one: nothing to change on it
					if (Spare[I]->Coat == A.Coat)
					{
						Pick = I;
						break;
					}
					if (Pick == INDEX_NONE)
					{
						Pick = I;
					}
				}
			}
			if (Pick != INDEX_NONE)
			{
				Body = Spare[Pick];
				Spare.RemoveAt(Pick);
				SpareSince.RemoveAt(Pick);
			}
			const FTransform At(FRotator(0.f, FMath::RadiansToDegrees(A.Yaw), 0.f), LyudSimUnits::ToUE(World.RenderPos(A)));
			if (!Body)
			{
				// the breed's mesh, clips and coats loaded in the background first (made on the spot they stall the frame)
				// (let go after a while without new bodies: each AAnimalActor holds its mesh, clips and coat)
				if (!ULyudPrefetch::FolderReady(this, FString::Printf(TEXT("/Game/Animals/%s"), *Breed.ToString()), nullptr, true))
				{
					continue;
				}
				// a spawn is a skeletal mesh, its anim instance, the collar, the eyes and the coat's materials: a few a frame
				if (NewCap > 0 && NewMade >= NewCap)
				{
					continue;
				}
				++NewMade;
				Body = GetWorld()->SpawnActorDeferred<AAnimalActor>(AAnimalActor::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (!Body)
				{
					continue;
				}
				Body->Breed = Breed;
				Body->Coat = A.Coat;
				Body->Size = A.Size;
				Body->Seed = Id + 1;
				Body->InitialActivity = (EAnimalActivity)(uint8)A.Act;
				Body->SetFlags(RF_Transient);
				Body->FinishSpawning(At);
				LyudMotion::ApplyAnimRate(Body->Body, false);
			}
			else
			{
				Body->Size = A.Size;
				Body->ResetMotion();
				Body->SetActorTransform(At);
				if (Body->Coat != A.Coat)
				{
					Body->SetBreed(Breed, A.Coat);
				}
				Body->SetActorHiddenInGame(false);
				Body->SetActorTickEnabled(true);
				Body->SetBasking(A.Goal == LyudAnimals::EGoal::Bask);
				Body->SetActivity((EAnimalActivity)(uint8)A.Act, A.Speed * 100.f);
			}
			Body->Body->SetRelativeScale3D(FVector(A.Size));
			Body->FitAnimRate();
			Bodies.Add(Id, Body);
		}
		// Past 50 m a body is driven every third frame (a third of the animals each frame, by their id), with the time it
		// is owed: placing the actor moves its mesh, its collar and its eyeballs, and the clip, the look and the mood are
		// told again. There the engine already works out the pose every second or third frame (FitAnimRate), the far
		// springs (Place) ease over a third of a second and keep their time, and a step of a few centimetres is under a
		// pixel (about 9 cm at 50 m): one running would go further than 10 cm between two drives, so it is driven every
		// frame. Nearer, and the frame a body is handed out, it is driven every frame as before.
		if (DriveOwed.Num() <= Id)
		{
			DriveOwed.SetNumZeroed(Id + 1);
		}
		float& Owed = DriveOwed[Id];
		Owed = bNew ? Dt : Owed + Dt;
		if (bNew || W.Key < 5000.f || (DrawFrame + (uint32)Id) % 3u == 0u || Owed > 0.25f || A.Speed * Owed > 0.1f)
		{
			Drive(Body, World, Id, Owed);
			Owed = 0.f;
		}
		Body->SetFarTick(W.Key >= 5000.f);
		if (bNew)
		{
			// posed now: a skeletal mesh that only ticks its pose when rendered showed its first frame in the bind pose (a
			// new body) or in the last animal's last pose (a spare one)
			Body->Body->TickAnimation(0.f, false);
			Body->Body->RefreshBoneTransforms();
		}
	}
	BodiesLastFrame = Bodies.Num();
	DrawGift(World);
}

void AAnimalLifeRenderer::Drive(AAnimalActor* Body, const LyudAnimals::FWorld& World, int32 Id, float Dt)
{
	const LyudAnimals::FAnimal& A = World.Animals[Id];
	const LyudAnimals::V3 P = World.RenderPos(A);
	// the body follows the ground's slope a little (pitch along its heading, roll across), not when up a tree, and only
	// on the ground the slope is read from (the walk grid's): on a window sill, a floor indoors, a bridge or a step the
	// grid's ground is somewhere else and its slope tipped a cat sitting on a level sill. Asleep too: curled on a
	// slope, a level body sank into the ground uphill and floated over it downhill
	float Pitch = 0.f, Roll = 0.f;
	// (a flat's cat on its window sill: the grid's ground round the wall is not under it)
	const bool bOwnPose = A.Act == LyudAnimals::EAct::Lap || A.Act == LyudAnimals::EAct::RollOver || A.Act == LyudAnimals::EAct::Swim || A.Pet == LyudAnimals::EPet::Sill;
	if (A.Up <= 0.f && !bOwnPose && std::fabs(P.Z - World.GroundZ(P.X, P.Y)) < 0.2f)
	{
		const float C = std::cos(A.Yaw), Sn = std::sin(A.Yaw);
		const float L = A.Kind == LyudAnimals::EKind::Cat ? 0.22f : 0.38f;
		const float Zf = World.GroundZ(P.X + C * L, P.Y + Sn * L), Zb = World.GroundZ(P.X - C * L, P.Y - Sn * L);
		const float Zl = World.GroundZ(P.X - Sn * 0.1f, P.Y + C * 0.1f), Zr = World.GroundZ(P.X + Sn * 0.1f, P.Y - C * 0.1f);
		Pitch = FMath::Clamp(FMath::RadiansToDegrees(std::atan2(Zf - Zb, 2.f * L)) * 0.7f, -25.f, 25.f);
		Roll = FMath::Clamp(FMath::RadiansToDegrees(std::atan2(Zl - Zr, 0.2f)) * 0.4f, -12.f, 12.f);
	}
	// stroked: it leans into the hand (toward the player's side); belly up: over onto its side and back
	FVector At = LyudSimUnits::ToUE(P);
	if (A.Lean > 0.01f && World.Player.bPresent)
	{
		const float Side = std::cos(A.Yaw) * (World.Player.Palm.Y - P.Y) - std::sin(A.Yaw) * (World.Player.Palm.X - P.X);     // > 0: the hand is on its left
		const float Ease = A.Lean * A.Lean * (3.f - 2.f * A.Lean);
		if (A.Act == LyudAnimals::EAct::RollOver)
		{
			Roll += (Side > 0.f ? 1.f : -1.f) * 78.f * Ease;
			At.Z += (A.Kind == LyudAnimals::EKind::Cat ? 7.0 : 13.0) * Ease;
		}
		else if (A.Act == LyudAnimals::EAct::Petted)
		{
			Roll += (Side > 0.f ? -1.f : 1.f) * 7.f * Ease;
			Pitch += 3.f * Ease;
		}
	}
	// Pitch and Roll above are worked out right-handed (the sim's +90 deg side, Zl, taken as its left; a positive roll
	// lowering the right): in the engine's rotator a positive pitch raises the nose and a positive roll lowers the right
	// side, which is the sim's left. Passed as -Pitch, Roll the body tipped nose down going uphill, rolled its uphill side
	// down, leaned away from the stroking hand and rolled its back to it
	Body->Place(At, FMath::RadiansToDegrees(A.Yaw), Pitch, -Roll, A.Tier >= 2, Dt);
	// Maru's moments have clips of their own over the activity's (gaits.py, 2026-12-22 pets): the whole-body wag running
	// up to him (Welcome: was Sniff), sitting and looking up, the tail sweeping, by the thing she brought (Give), pressed
	// against him (Comfort), the chin on her paws (Shelter, the long wait late, lying by him). Made once (FNames)
	{
		static const FName Wiggle(TEXT("Wiggle")), SitWag(TEXT("SitWag")), Nestle(TEXT("Nestle")), ChinRest(TEXT("ChinRest"));
		FName Moment = NAME_None;
		if (A.Kind == LyudAnimals::EKind::Dog)
		{
			using LyudAnimals::EAct;
			using LyudAnimals::EMoment;
			switch (A.Moment)
			{
			case EMoment::Welcome: Moment = A.Act == EAct::Greet ? Wiggle : NAME_None; break;
			case EMoment::Give: Moment = A.Act == EAct::Sit ? SitWag : NAME_None; break;
			case EMoment::Comfort: Moment = A.Act == EAct::Sit ? Nestle : (A.Act == EAct::Rest ? ChinRest : NAME_None); break;
			case EMoment::Shelter: case EMoment::WaitLate: Moment = A.Act == EAct::Rest ? ChinRest : NAME_None; break;
			default: break;
			}
		}
		Body->SetMomentClip(Moment);
	}
	Body->SetBasking(A.Goal == LyudAnimals::EGoal::Bask);
	Body->SetActivity((EAnimalActivity)(uint8)A.Act, A.Speed * 100.f);
	// (a dog out of the water after the player shakes itself: AnimalFriendSim.cpp leaves that to the body)
	Body->SetWet(A.Kind == LyudAnimals::EKind::Dog && (A.Act == LyudAnimals::EAct::Swim || A.Friend == LyudAnimals::EFriend::SwimAfter));
	// an animal at ease close to the hero that is not looking at anything of its own glances at him now and then (four
	// seconds in nine, out of step from one animal to the next): the head and the eyes only, the overlay's look
	bool bGlance = false;
	if (!A.bLook && World.Player.bPresent && A.Up <= 0.f && A.Pet != LyudAnimals::EPet::Sill)
	{
		using LyudAnimals::EAct;
		const bool bAtEase = A.Act == EAct::Stand || A.Act == EAct::Sit || A.Act == EAct::Rest || A.Act == EAct::Watch;
		const float ToHero = (World.Player.Feet - P).Len2D();
		if (bAtEase && ToHero < 4.5f && A.Fear < 0.5f && std::fmod(A.ActTime + 1.7f * (float)Id, 9.f) < 4.f)
		{
			bGlance = true;
		}
	}
	if (A.bLook || bGlance)
	{
		Body->SetLookTarget(LyudSimUnits::ToUE(A.bLook ? A.Look : World.Player.Eye), true);
	}
	else
	{
		Body->SetLookTarget(FVector::ZeroVector, false);
	}
	const float Friendly = A.Kind == LyudAnimals::EKind::Dog ? FMath::Clamp(A.Friendly * 0.5f + A.Trust * 0.5f + (A.Act == LyudAnimals::EAct::Greet || A.Act == LyudAnimals::EAct::Beg ? 0.4f : 0.f), 0.f, 1.f) : 0.f;
	Body->SetMood(FMath::Clamp(A.Excite + (A.Act == LyudAnimals::EAct::Play || A.Act == LyudAnimals::EAct::PlayBow ? 0.6f : 0.f), 0.f, 1.f), FMath::Clamp(A.Fear + (A.Act == LyudAnimals::EAct::Hiss ? 1.f : 0.f), 0.f, 1.f), Friendly);
	// shadows only near the camera (the fur shells cost in the shadow pass too), by the distance with a margin either way:
	// by the tier, one walking along its edge had its shadow flicker on and off, and a friend (always tier 0 to 160 m)
	// threw one from far off the moment it was befriended
	const float CamD = (P - World.Camera).Len();
	const bool bShadow = CamD < World.Opt.NearDist * (Body->Body->CastShadow ? 1.1f : 0.9f);
	if (Body->Body->CastShadow != bShadow)
	{
		Body->Body->SetCastShadow(bShadow);
	}
}

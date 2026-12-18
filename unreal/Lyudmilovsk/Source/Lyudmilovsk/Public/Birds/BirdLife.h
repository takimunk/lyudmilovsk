#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "Birds/BirdNests.h"
#include "World/LyudFrontEnd.h"
#include "BirdLife.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class USoundBase;
namespace LyudBirds { class FWorld; struct FBird; struct FSite; struct V3; }
class FBirdPerches;
/** UBirdLifeSubsystem::DispatchEvents' reusable buffers (BirdLife.cpp). */
struct FBirdDispatchBuffers;

/** What a wild bird is doing (the bird life's own states; ABirdActor's EBirdState is the body's animation). */
UENUM(BlueprintType)
enum class EBirdActivity : uint8
{
	Sleep, Perch, Preen, Forage, Peck, Swim, Watch, Takeoff, Fly, Land, Hawk, Soar, Flee, Chase, Mob, Approach, Eat, Claimed,
	/** Starlings in the evening murmuration over their roost. */
	Murmur
};

USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FBirdLifeInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Birds") int32 Id = -1;
	/** Row of Content/BirdsData/species.json (UBirdSpeciesLibrary). */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") FName SpeciesId;
	UPROPERTY(BlueprintReadOnly, Category = "Birds") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Birds") FVector Velocity = FVector::ZeroVector;
	/** Where the head points (unit vector). */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") FVector HeadDirection = FVector::ForwardVector;
	UPROPERTY(BlueprintReadOnly, Category = "Birds") EBirdActivity Activity = EBirdActivity::Perch;
	/** 0 calm .. 1 flies off. */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") float Alertness = 0.f;
	/** 0 wild .. 1 eats from the hand. */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") float Trust = 0.f;
	/** Has it noticed the player (and is it watching them)? */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") bool bNoticed = false;
	UPROPERTY(BlueprintReadOnly, Category = "Birds") bool bWatching = false;
	/** Half the birds of each species are females (fixed per bird). */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") bool bFemale = false;
	/** The bird's body near the player (the species thread's ABirdActor), when it has one; null far away. */
	UPROPERTY(BlueprintReadOnly, Category = "Birds") TObjectPtr<AActor> Actor = nullptr;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBirdLifeEvent, int32, BirdId);
/** Something at a nest: BuildStart, Material, Lay, Hatch, Feed, Fledge, Fail, Alarm, Dive, Song, Beg (docs/bird_nests.md). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBirdNestEvent, int32, NestId, FName, What);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBirdVoiceEvent, int32, BirdId, FName, Voice);
/** A species' signature behaviour (docs/bird_habits.md): Habit is its name (wagtail_dash), What is start, beat or end. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBirdHabitEvent, int32, BirdId, FName, Habit, FName, What);

/** A cat or dog the birds watch out for (the animal life's, docs/animals.md). */
USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FBirdBeast
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Birds") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Birds") FVector Velocity = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Birds") bool bCat = false;
	/** A cat creeping up low: hardly noticed until it is close. */
	UPROPERTY(BlueprintReadWrite, Category = "Birds") bool bStalking = false;
};

/**
 * The wild birds of the outdoor map (docs/bird_life.md): ~1100 birds of 29 species that live where their
 * species would (gulls on the sea and the beach, pigeons and sparrows in the town, tits and robins in the
 * woods, rooks on the fields, martins over the cliff), keep their day by the game calendar (wake, feed,
 * rest at midday, gather and go to roost at dusk, sleep), give way to bigger birds, steal food (gulls,
 * crows), flee and mob hawks, and perceive the player: they notice, turn their head, watch, call and fly
 * off when the player runs, walks straight at them, turns the view sharply or moves the hand fast. Held
 * out food (SetOffer) and patience make a bird trust the player until it comes to the palm and eats.
 *
 * The simulation is plain C++ (Private/Birds/BirdSim.cpp, also run outside the engine by tools/birdsim).
 * LOD: birds near the camera think every frame, far ones every 0.5-2 s and move in coarse steps; birds
 * are drawn with instanced poses (ABirdLifeRenderer) and only within a distance that grows with their size.
 *
 * Starts by itself in Lvl_Scene01 (or any map with lyud.Birds.AnyMap 1); lyud.Birds 0 turns it off.
 */
UCLASS()
class LYUDMILOVSK_API UBirdLifeSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	UBirdLifeSubsystem();
	virtual ~UBirdLifeSubsystem() override;

	static UBirdLifeSubsystem* Get(const UObject* WorldContext);
	/** Get for Blueprints and Python: unreal.BirdLifeSubsystem.get_bird_life(world). */
	UFUNCTION(BlueprintPure, Category = "Birds", meta = (WorldContext = "WorldContext"))
	static UBirdLifeSubsystem* GetBirdLife(const UObject* WorldContext) { return Get(WorldContext); }

	/** Food held out in the hand: call every frame while it is (palm, world cm), and once with bOn false when it goes. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void SetOffer(FVector PalmLocation, FName Food, bool bOn);
	/** Where the palm is this very frame (SetOffer's point may be smoothed for the hand's speed): a bird standing on the
	 *  palm stands here, rigidly on the hand, and its body is moved there at once (whichever subsystem ticked first). */
	void SetPalmNow(FVector PalmLocation);

	/**
	 * A handful of feed (an item in Content/BirdsData/feeds.json) thrown on the ground at Location (cm, G): birds round about
	 * that like it and spot it come and peck it up (docs/bird_taming.md "Birds come to the feed"). Returns its id, -1 if the
	 * birds aren't running. bSomebodyElses: not the player's (a resident's crumbs): the birds come all the same, but eating
	 * it earns the player none of their trust (the feed balance: docs/town_pursuits.md).
	 */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	int32 AddFeedPile(FVector Location, FName Feed, float Handfuls = 1.f, bool bSomebodyElses = false);

	/** Tests: the birds sitting near the camera and how many have nothing under their feet (console lyud.Birds.PerchAudit). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	FString PerchAudit(float Radius = 6000.f);

	/** How many birds are at the feed in the player's hand now (waiting round them, or coming), and at thrown piles. */
	UFUNCTION(BlueprintPure, Category = "Birds")
	int32 NumAtFeed(bool bThrown = false) const;

	/** Something the player did that a bird minds (a dropped item, a shout): 0..2, fades in a second. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void AddPlayerThreat(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Birds")
	bool GetBird(int32 Id, FBirdLifeInfo& Out) const;

	/** Ids of the birds within Radius (cm) of Location, nearest first. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	TArray<int32> FindBirdsNear(FVector Location, float Radius) const;

	/** The player becomes this bird (bird flight): it leaves the simulation; others still see it. Returns its body actor if it has one. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	AActor* ClaimBird(int32 Id);

	/** While claimed: where the bird is (world cm, cm/s). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void SetClaimedBirdLocation(int32 Id, FVector Location, FVector Velocity);

	/**
	 * Calls a befriended bird to the hand (the diary's birds page): call every frame with where the palm is (world cm);
	 * the bird flies to it from wherever it is (from far off it comes in from out of sight), lands on it and OnBirdEat fires.
	 * False if it can't come: unknown, away for the winter, or the player is it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	bool SummonBird(int32 Id, FVector PalmLocation);
	/** The call is over: the bird (if it is not the player's now) goes back to its flock. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void CancelSummon();
	/** Has this bird left for the winter (migration)? */
	UFUNCTION(BlueprintPure, Category = "Birds")
	bool IsBirdAway(int32 Id) const;

	/** Gives the bird back to the wild (it flies to its flock). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void ReleaseBird(int32 Id);

	/** The cats and dogs near the birds (cm, cm/s), every frame: birds flee them as they would a person, by how they move
	 *  (a running dog from far off, a stalking cat only when it is close), and tits and blackbirds scold a cat. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void SetBeasts(const TArray<FBirdBeast>& Beasts);

	/** A sudden noise at Location (cm): birds within Radius (cm) start, the nearest fly. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void Scare(FVector Location, float Radius, float Strength = 1.f);

	/**
	 * Puts one calm bird of a species (species.json id) on the ground at Location (cm) that keeps to that spot unless
	 * scared (then it comes back a while later). Works in any level: without the outdoor map the bird life starts
	 * empty for it. Console: lyud.Birds.SpawnNear <Species> <x> <y> <z>. Returns its id, -1 if the species is unknown.
	 */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	int32 SpawnBird(FName Species, FVector Location);

	UFUNCTION(BlueprintPure, Category = "Birds")
	bool IsRunning() const { return Sim.IsValid(); }

	/**
	 * The player's bird feeders (UBirdFeederSubsystem, docs/bird_taming.md): a tray at Tray (world cm) of Radius (cm) that
	 * birds come to when its feed suits them, it stands in their range and they have found it. Returns its id in the bird
	 * life (-1 when the birds aren't running). The ids go when the bird life restarts (StartCount changes).
	 */
	int32 AddFeeder(FVector Tray, float Radius);
	void RemoveFeeder(int32 Id);
	/** What is in it: a feed (an item in Content/BirdsData/feeds.json), the handfuls left, and how far the birds round about have found it (0..1). */
	void SetFeeder(int32 Id, FName Feed, float Handfuls, float Ready);
	/** Handfuls the birds pecked from it since the last call. */
	float TakeFeederEaten(int32 Id);
	/** The birds on its tray now. */
	TArray<int32> BirdsOnFeeder(int32 Id) const;
	/** Goes up each time the bird life (re)starts: feeders must then be put up again. */
	int32 GetStartCount() const { return StartCount; }

	UFUNCTION(BlueprintPure, Category = "Birds")
	int32 NumBirds() const;

	/** Tests: for Seconds the birds see the player run from From to To (cm) at Speed (cm/s), whatever the pawn does. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void TestRun(FVector From, FVector To, float Speed, float Seconds);

	/** It noticed the player (its head comes round). */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdNotice;
	/** It has turned to look at the player. */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdTurn;
	/** It stopped what it was doing to watch the player (uneasy, or curious about the food). */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdWatch;
	/** A call (contact, alarm, song); the species' sound plays at the bird when there is one. */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdCall;
	/** The same call with what it means (docs/bird_voices.md): contact, song, alarm, beg, chatter, long_call. */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdVoiceEvent OnBirdVoice;
	/** What a species near the player last said, if it was no longer than MaxAge seconds ago (the bird guide's "Voice" line). */
	bool LastVoiceOf(FName Species, FName& OutVoice, float MaxAge = 12.f) const;
	/** Developer mode: the nearest perched bird that scolds gives the alarm as if a cat sat under it (its neighbours take it up).
	 *  False when there is no such bird within 60 m. Console: lyud.Birds.Alarm. */
	bool DevAlarm();

	/** A bird near the player started, is in the middle of (a beat: a strike, a toss, a knock) or ended one of its species'
	 *  signature behaviours (docs/bird_habits.md). */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdHabitEvent OnBirdHabit;
	/** The habit a bird is in now (its name, wagtail_dash); none when it is in none. */
	UFUNCTION(BlueprintPure, Category = "Birds")
	FName HabitOf(int32 Id) const;
	/** Fresh water swallows dip to (the brook's pools, a fountain; world cm). Replaces the last list. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void SetHabitWaters(const TArray<FVector>& Waters);
	/** Food in the open a herring gull may snatch (a snack on a bench, a fisherman's catch; world cm): the snatch comes as
	 *  OnBirdHabit(gull, gull_snatch, beat) and the morsel is taken off the list (LastSnatched tells which). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void AddMorsel(int32 MorselId, FVector Location, bool bFish);
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void ClearMorsels();
	/** Takes one morsel off the list (eaten, pocketed, gone): no gull goes for it after. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void RemoveMorsel(int32 MorselId);
	/** The morsel the last gull_snatch beat took (-1 none yet). */
	UFUNCTION(BlueprintPure, Category = "Birds")
	int32 LastSnatched() const { return LastSnatchedMorsel; }
	/** Counts the snatches: LastSnatched keeps its value until the next one, so whoever reuses morsel ids (the people's ice
	 *  creams: one id a person) tells a new snatch of the same id from the old one by this. */
	int32 SnatchSerial() const { return SnatchCount; }
	/** Developer mode: the nearest bird that can starts a habit of its species now (the hour, season, weather and the day's
	 *  budget don't count); Habit none = any. False when no bird within 80 m can. Console: lyud.Birds.Habit [name]. */
	bool DevHabit(FName Habit = NAME_None);
	/** It is coming to the food in the hand. */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdApproach;
	/** First peck on the palm. */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdEat;
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdLifeEvent OnBirdFlee;

	/** Something happened at a nest (the breeding year, docs/bird_nests.md). */
	UPROPERTY(BlueprintAssignable, Category = "Birds") FBirdNestEvent OnNestEvent;

	/** The nests within Radius (cm) of Location, nearest first (tests, the diary). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	TArray<FBirdNestInfo> GetNestsNear(FVector Location, float Radius) const;
	/** One nest now (false: no such nest). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	bool GetNest(int32 Id, FBirdNestInfo& Out) const;
	/** The nearest nest of a species (species.json id) to Location (cm), searching the whole map; -1 none. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	int32 FindNest(FName Species, FVector Location) const;
	/** A day of this year (from FromDay on) the nest is in a stage, Frac of the way through it (-1: never). Tests, the developer mode. */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	float NestStageDay(int32 Id, FName Stage, float FromDay = 1.f, float Frac = 0.5f) const;
	/** Puts the nest on its real branch or wall now (tests: before looking at it). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	void PlaceNest(int32 Id);

	/** Trust per bird id, kept with the save. */
	UPROPERTY(SaveGame) TMap<int32, float> SavedTrust;
	/** The species (index) each of those birds was: the ids are places in the population, which changes with the season,
	 *  so trust is given back only to a bird of the same species (a save from before this has none: all are taken). */
	UPROPERTY(SaveGame) TMap<int32, int32> SavedTrustSpecies;

	/** One line: how many birds do what, where (console: lyud.Birds.Report). */
	UFUNCTION(BlueprintCallable, Category = "Birds")
	FString Report() const;
	/** Runs the simulation headless over game hours (no frames), writing a day CSV like tools/birdsim (for render_birds.py). */
	void DumpDay(float StartHour, float Hours, const FString& OutCsv);
	LyudBirds::FWorld* GetSim() const { return Sim.Get(); }
	/** One call of a species (species.json id, call name): loaded on first use and kept; null if the asset is missing. */
	USoundBase* CallSound(FName Species, FName Call);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bStarted || bWantStart; }

private:
	TPimplPtr<LyudBirds::FWorld> Sim;
	UPROPERTY(Transient) TObjectPtr<class ABirdLifeRenderer> Renderer;
	UPROPERTY(Transient) TObjectPtr<class ABirdNestRenderer> NestRenderer;
	bool bWantStart = false;
	bool bStarted = false;
	int32 StartCount = 0;
	/** The bird life's start the brook's pools were last read for (LoadBrookPools). */
	int32 PoolsFor = -1;
	void LoadBrookPools();
	/** The food in the hand (SetOffer) and how much each species wants it. */
	FName OfferFood;
	/** The feed whose likes are in the sim's player now (refilled when it changes). */
	FName FeedLiked;
	float StartDelay = 0.f;
	/** The instanced poses' meshes and plumages are asked from ULyudPrefetch before the start (PrefetchPoses). */
	bool bPosesReady = false;
	float PosePoll = 0.f;
	/** The pose and plumage packages found on the disk, and those looked for and not there (asked once each). */
	TSet<FString> PlumageThere;
	TSet<FString> PlumageMissing;
	bool PrefetchPoses();
	int32 SunDay = -1;
	/** The month the species' table (who is away, the stragglers, the plumage) was filled for: a new month restarts the life. */
	int32 SpeciesMonth = 0;
	bool bMonthTurned = false;
	float MigrationTimer = 0.f;
	TWeakObjectPtr<class ALyudSea> Sea;
	/** Seconds to the next search for the sea (maps without one: not every frame). */
	float SeaSearch = 0.f;
	bool bClockSeen = false;
	FVector TestRunFeet = FVector::ZeroVector, TestRunTarget = FVector::ZeroVector;
	float TestRunSpeed = 0.f;
	double TestRunUntil = -1.0;
	FRotator LastView = FRotator::ZeroRotator;
	float TurnRate = 0.f;
	FVector LastPalm = FVector::ZeroVector;
	/** SetPalmNow's point (zero: none, LastPalm is used). */
	FVector PalmNow = FVector::ZeroVector;
	/** The bird standing on the palm (-1 none) and the hand's heading round the eye it last turned with (radians). */
	int32 PalmYawBird = -1;
	float PalmYaw = 0.f;
	uint64 PalmYawFrame = 0;
	/** Puts the body of bird Id, if it stands on a palm (EAct::Eat), at Palm now. */
	void PinPalmBody(int32 Id, const FVector& Palm);
	double LastOfferTime = -1.0;
	bool bOffer = false;
	float HandSpeed = 0.f;
	FVector HandVelocity = FVector::ZeroVector;
	float SaveTimer = 0.f;
	/** The sight lines the sim asked for in the last 0.15 s, by their two ends (the sim's Sight: a bird on its twig that
	 *  looks for a cat it cannot see asks again every frame). Small and fixed: looked through, not hashed. */
	struct FSightKept
	{
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		double Until = -1.0;
		bool bClear = true;
	};
	TArray<FSightKept> SightKept;
	int32 SightKeptNext = 0;
	/** The real branches and roofs under the wild birds' perches near the camera (the bird life's Perch check). */
	TSharedPtr<FBirdPerches> Perches;
	/** The sim's Perch check (kept while lyud.Birds.PerchCheck switches it off and on). */
	TFunction<int(const LyudBirds::FBird&, const LyudBirds::FSite&, LyudBirds::V3&)> PerchFn;
	/** People near the camera, refreshed a few times a second (flying birds steer round them). */
	float BodiesTimer = 0.f;
	void UpdateBodies(float DeltaTime);
	/** Per species, its calls (raw pointers, kept alive by SoundRefs: a TMap of arrays can't be a UPROPERTY). */
	TMap<FName, TArray<USoundBase*>> Sounds;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> SoundRefs;
	/** CallSound's cache (missing assets too, as null, so they are not looked up again); kept alive by SoundRefs. */
	TMap<TPair<FName, FName>, USoundBase*> CallCache;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> Attenuation;
	int32 SoundsThisSecond = 0;
	int32 CallsPlayed = 0;
	double SoundSecond = 0.0;
	/** Per species: the last voice heard near the player and when (world seconds). */
	TMap<FName, TPair<FName, double>> LastVoice;
	float WeatherTimer = 0.f;
	/** Habits being watched: bird id -> seconds the hero has had it in view (WatchHabits). */
	TMap<int32, float> HabitWatch;
	float HabitWatchTimer = 0.f;
	int32 LastSnatchedMorsel = -1;
	int32 SnatchCount = 0;
	/** The sim's events are swapped into these each frame, not copied into new vectors (DispatchEvents). */
	TPimplPtr<FBirdDispatchBuffers> Dispatched;
	bool bDispatching = false;

	bool Start();
	bool StartEmpty(float GroundZ);
	void AddDoorFlock();
	void FillSpeciesFromTable();
	void Stop();
	void AddRealTrees();
	void UpdateClock();
	void UpdatePlayer(float DeltaTime);
	void DispatchEvents();
	/** The hero looking at a bird in a habit (close by, or through the binoculars) writes it in the bird book. */
	void WatchHabits(float DeltaTime);
	void PlayCall(int32 Id, uint8 Voice);
	void SyncTrust(bool bToSave);
};

/** Draws the bird life: one instanced mesh per species and pose, near birds as ABirdActor bodies (when the species has them). */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ABirdLifeRenderer : public AActor
{
	GENERATED_BODY()

public:
	ABirdLifeRenderer();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Builds the components for the species of the simulation. */
	void Setup(const LyudBirds::FWorld& World);
	/** Places every visible bird's instance (and the bodies near the camera). */
	void Draw(const LyudBirds::FWorld& World, const FVector& Camera, float PixelScale);
	AActor* BodyOf(int32 Id) const;
	/** Debug: a drawn instance of each species. */
	FString Describe() const;
	/** Promotes a bird to a body actor now (approach, claim). */
	AActor* EnsureBody(const LyudBirds::FWorld& World, int32 Id);
	/** Whether a body for this bird can be made now without loading on the spot (its species' assets are in). */
	bool BodyLoaded(const LyudBirds::FWorld& World, int32 Id) const;
	void ReleaseBody(int32 Id);
	/** The real branch the bird's perch check put it on (cm: a point on the branch's axis, its direction and radius), so
	 *  its body's toes close round it; Radius <= 0 forgets it (a roof, the ground). */
	void NoteBranch(int32 Id, const FVector& Axis, const FVector& Dir, float Radius);

	int32 DrawnLastFrame = 0;
	int32 BodiesLastFrame = 0;
	/** Since the start: birds that appeared or vanished at half a pixel or more from one frame to the next; bodies made and dropped. */
	int32 Pops = 0;
	int32 BodySpawns = 0;
	int32 BodyReleases = 0;
	/** The last few pops (species#id, why it went or came, distance, size before and after) for the report: kept as
	 *  numbers and written out only when the report asks (PopLogText), since a murmuration easing its reach pops a dozen
	 *  a frame. */
	struct FPop
	{
		int32 Id = 0, Species = 0, Act = 0, Tier = 0;
		uint8 From = 0, To = 0;
		float Dist = 0.f, FromPx = 0.f, ToPx = 0.f;
	};
	TArray<FPop> PopLog;
	FString PopLogText() const;

	static constexpr int32 NumPoses = 7;   // Perch, Peck, Sleep, Flap0, Flap1, Flap2, Glide

private:
	struct FSpeciesDraw
	{
		/** NumPoses components for males, then (species with a female plumage) NumPoses for females.
		 *  Weak: this struct is not reflected, so the GC would not null a destroyed component here. */
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Poses;
		TArray<TArray<FTransform>> Xf;
		/** Per pose this frame, the bird of each entry of Xf. */
		TArray<TArray<int32>> Ids;
		/** Per pose, the birds shown at the last sync (0: all its instances already hidden, nothing to send). */
		TArray<int32> Shown;
		/** Per pose, what each instance of the component holds now (as many as it has instances): a slot whose bird has
		 *  not moved is not sent again, a free one holds the hidden (zero-scale) transform. */
		TArray<TArray<FTransform>> Sent;
		/** Per pose, the bird each instance belongs to (-1: free), and the free instances (the next one taken is the
		 *  last). A bird keeps its instance while it stays in the pose, so one bird starting to peck does not shift every
		 *  later bird of the pose by one instance. */
		TArray<TArray<int32>> Owner;
		TArray<TArray<int32>> Free;
		/** Per pose, seconds it has wanted far fewer instances than it has (Sync gives the spare ones back after a while). */
		TArray<float> Idle;
		/** Per pose, seconds it has had no bird while still visible (Sync hides it after a while). */
		TArray<float> Empty;
		/** Size relative to the mesh (placeholder meshes are a 21.5 cm starling). */
		float Scale = 1.f;
		/** Origin of the flight poses above the feet, cm. */
		float CenterUp = 0.f;
		bool bOwnMeshes = false;
		bool bHasBody = false;
		float FemaleScale = 1.f;
		/** The hips' height over the feet of its body's bind pose (cm, from ABirdActor::GetHipCm once a body was made). */
		float HipCm = 0.f;
		/** /Game/Birds/<Id>, for the body prefetch check (not formatted per candidate per frame). */
		FString Folder;
	};
	TArray<FSpeciesDraw> Species;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> PlaceholderMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<AActor>> Bodies;
	UClass* BodyClass = nullptr;
	/** Per body: the act, its length and the habit it was last told (so clips are not restarted every frame). */
	TMap<int32, uint64> BodyActs;
	/** Per body: the frame it was made (its instance stays drawn until the body has rendered posed). */
	TMap<int32, uint64> BodyBorn;
	/** Per bird: the branch its last checked perch is on (NoteBranch). */
	struct FBranchGrip { FVector Axis; FVector Dir; float Radius; };
	TMap<int32, FBranchGrip> Branches;
	/** Per bird: its draw range in units of the usual one (eases to 8 in a murmuration), and its size on screen last frame. */
	TArray<float> Reach;
	TArray<float> LastPx;
	/** Per bird: where its instance's wings are in the beat (0..1), run on by a rate that changes with the distance without a
	 *  jump; and the frame's length smoothed (the body's beat is capped by the frame rate as TickFlight caps it). */
	TArray<float> WingAt;
	float FrameDt = 1.f / 60.f;
	/** Per bird this frame: why it wasn't drawn (0 drawn, 1 gone, 2 tier, 3 claimed, 4 out of range, 5 under water). */
	TArray<uint8> Why;
	TArray<uint8> LastWhy;
	/** Draw's per-frame scratch, kept so their capacity survives from frame to frame. */
	struct FItem { int32 Id; int32 Species; int32 Slot; FTransform Xf; float Px; };
	TArray<TPair<float, int32>> Near;
	TArray<FItem> Items;
	TArray<int32> Keep;
	TArray<float> NowPx;
	TArray<int32> PopIds;
	/** Per bird this frame: 0 no entry in Bodies, 1 an entry whose actor is gone, 2 a body; the loops over every bird ask
	 *  this array, not the map. */
	TArray<uint8> BodyMark;
	void MarkBodies(int32 NumBirds);

	/** Per bird: the pose component it holds an instance in (species * 2 * NumPoses + pose, -1: none) and that instance;
	 *  this frame, the component it is drawn in (-1: not drawn) and its entry in that pose's Xf. */
	TArray<int32> SlotComp;
	TArray<int32> SlotInst;
	TArray<int32> DrawnIn;
	TArray<int32> DrawnAt;
	/** Sync's scratch (kept for its capacity). */
	TArray<FTransform> BatchXf;
	TArray<int32> DirtySlots;

	/** First pass over every pose: gives back a pose's spare instances after a while, frees the instances of the birds
	 *  that left it. All poses go through this before any takes a free instance in Sync. */
	void Release(UInstancedStaticMeshComponent* ISM, FSpeciesDraw& D, int32 P, int32 Key, float Dt);
	/** Second pass: an instance for each bird new to the pose, then only the instances that changed are sent; the
	 *  component shown while the pose has a bird and hidden once it has been empty a while (Dt). */
	void Sync(UInstancedStaticMeshComponent* ISM, FSpeciesDraw& D, int32 P, int32 Key, float Dt);
	void DriveBody(AActor* Body, const LyudBirds::FWorld& World, int32 Id);
	/** Where bird B is drawn (cm): its life's place, and on the sea near the camera up and down with the waves. */
	FVector DrawPos(const LyudBirds::FWorld& World, const LyudBirds::FBird& B) const;
	/** Draw's camera (DrawPos fades the waves out with the distance from it). */
	FVector DrawCamera = FVector::ZeroVector;

public:
	/** The sea the floating birds ride (the bird life's, set before each Draw). */
	TWeakObjectPtr<class ALyudSea> Sea;
};

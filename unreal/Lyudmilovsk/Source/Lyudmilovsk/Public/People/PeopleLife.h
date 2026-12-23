#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "Tasks/Task.h"
#include "People/LyudBodyBones.h"
#include <vector>
#include "World/LyudFrontEnd.h"
#include "PeopleLife.generated.h"

struct FLyudGesturePose;

namespace LyudPeople { class FWorld; class FManners; struct FPerson; }
namespace LyudSail { struct FSchoolParams; }
class ABoothOwner;
class ANpcBody;
class ALyudBike;
class USkeletalMeshComponent;
struct FLyudBikeRide;
struct FPeopleSimLoad;

/** How someone looks now (the simulation's poses, Private/People/PeopleSim.h EPose, in the same order). */
UENUM(BlueprintType)
enum class EPersonPose : uint8 { Hidden, Stand, Walk, Talk, Look, Sit, Computer, Eat, Read, Sleep, Work, Shovel, Skate, Walrus };

USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FPersonInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "People") int32 Id = -1;
	/** owner, clerk, streamer, ... : npc.<key>.name in the strings. */
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Key;
	/** The model shown: /Game/Characters/Humans/<Mesh>/SK_<Mesh> (an existing one while their own body isn't made). */
	UPROPERTY(BlueprintReadOnly, Category = "People") FName Mesh;
	/** Their own body's id (people.json body; = Mesh for the club's people): loaded first, and their [<Body>] in npc_dialogue.txt. */
	UPROPERTY(BlueprintReadOnly, Category = "People") FName Body;
	UPROPERTY(BlueprintReadOnly, Category = "People") int32 Age = 0;
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Occupation;
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Household;
	/** Their flat (e.g. Novikova1-2-17), empty if homeless. */
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Home;
	/** What they do (activities.json id) and where (place id). */
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Activity;
	UPROPERTY(BlueprintReadOnly, Category = "People") FString Place;
	/** idle, going, riding, settling, doing, leaving, away, waiting (for the train on a halt's platform). */
	UPROPERTY(BlueprintReadOnly, Category = "People") FString State;
	UPROPERTY(BlueprintReadOnly, Category = "People") EPersonPose Pose = EPersonPose::Stand;
	UPROPERTY(BlueprintReadOnly, Category = "People") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "People") float Yaw = 0.f;
	/** hunger, tired, social, fun, nature, mind, sun: 0 fine .. 1 urgent. */
	UPROPERTY(BlueprintReadOnly, Category = "People") TMap<FName, float> Needs;
	/** Who they talk to now (-1 nobody). */
	UPROPERTY(BlueprintReadOnly, Category = "People") int32 Partner = -1;
	/** What shows them now: their body walking about, the placed club actor at their station, the owner's booth actor. */
	UPROPERTY(BlueprintReadOnly, Category = "People") TObjectPtr<AActor> Actor = nullptr;
};

/** One of the sailing school's people at a part of a session now (UPeopleLifeSubsystem::GetSailors; docs/yacht_school.md
 *  "People (part F)"). While bAfloat the life does not draw them (their pose is hidden at the slip's foot): the school's engine
 *  shows them in their boat (a coach in the launch). */
USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FLyudSailorNow
{
	GENERATED_BODY()

	/** The people's key (FPersonInfo::Key, townsfolk.json). */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") FName Person;
	/** The life's person id (GetPerson, SetPresentedExternally). */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") int32 Id = -1;
	/** Their slot in Content/City/sailing.json: kids_1.., jun_c1.., jun_x1.. (a cadet's crew), jun_l1.., adult_1.., or the staff's
	 *  coach_head, coach_kids, coach_juniors, bosun. */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") FName Slot;
	/** The session's group they are at it with: kids, juniors, adults, race (a regatta, any class), all (out of season), staff
	 *  (the fitting-out, the laying-up), theory, crew (members helping at the fitting-out). */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") FName Group;
	/** The activity now (activities.json): sail_change, sail_rig, sail_launch, sail_drill, sail_race, sail_land, ...; the staff's
	 *  sail_coach_launch (in the launch), sail_coach_mast, sail_bosun_watch, ... */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") FName Activity;
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") float AgeYears = 0.f;
	/** Out on the water now (an "afloat" activity, arrived at it): show them in the boat. */
	UPROPERTY(BlueprintReadOnly, Category = "People|Sailing") bool bAfloat = false;
};

/** What the save keeps per person (by key). */
USTRUCT()
struct LYUDMILOVSK_API FPersonMemory
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) TArray<float> Needs;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FPeopleLifeEvent, int32, PersonId, FName, Event, int32, Other);
/** A flat's (or a shop's) windows light up or go dark: somebody home and awake after dusk (docs/town_life.md). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPeopleFlatLight, FName, FlatId, bool, bLit);

/** How people spend a gathering (SetGathering): talking in groups, facing a stage or the fireworks, seated, about the stalls. */
UENUM(BlueprintType)
enum class EPeopleGatherMode : uint8 { Mingle, Watch, Sit, Fair };

/**
 * The town's people (docs/people.md): everybody who sits in the club has a life: a profile (name, age, occupation,
 * household, temper), needs (food, sleep, company, fun, fresh air, the mind, the sun), a flat of their own in the
 * Academgorodok (reserved for their household and kept with the save) and a day by the game's clock: sleep, school
 * or work, and free time in which they choose for themselves among the activities of Content/PeopleData/activities.json
 * (the club and its computers, the library, walks, benches, the sunset, talking to each other, a meal at home, town).
 * Slots (beds, chairs, computers, benches) are reserved so nobody takes a place somebody else has. They walk the
 * town's walk grid, the Academgorodok's stairs and flats and the club's corridor, ride the cable car between the
 * valley and the club's spur and the sea railway's train (ULyudRailwaySubsystem's timetable) to the sea island and back.
 * Besides the club's people, the Academgorodok's residents (people.json with a body of their own): Laboratory No. 2's
 * staff, the kiosk's assistant, pensioners, a family, a fisherman, a painter, an ornithologist.
 *
 * The simulation is plain C++ (Private/People/PeopleSim.cpp; tools/peoplesim runs it outside the engine). Near the
 * camera a person is an ANpcBody (their MakeHuman model with the shared clips); at their own station in the club the
 * level's placed actor shows them (as before), the owner at his booth is ABoothOwner (as before).
 * Starts by itself in Lvl_Scene01; lyud.People 0 turns it off (the club as it was).
 */
UCLASS()
class LYUDMILOVSK_API UPeopleLifeSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	UPeopleLifeSubsystem();
	virtual ~UPeopleLifeSubsystem() override;

	static UPeopleLifeSubsystem* Get(const UObject* WorldContext);
	/** For Blueprints and Python: unreal.PeopleLifeSubsystem.get_people_life(world). */
	UFUNCTION(BlueprintPure, Category = "People", meta = (WorldContext = "WorldContext"))
	static UPeopleLifeSubsystem* GetPeopleLife(const UObject* WorldContext) { return Get(WorldContext); }

	UFUNCTION(BlueprintPure, Category = "People")
	bool IsRunning() const { return Sim.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "People")
	int32 NumPeople() const;

	UFUNCTION(BlueprintCallable, Category = "People")
	bool GetPerson(int32 Id, FPersonInfo& Out) const;

	/** By key (owner, clerk, streamer, ...); -1 if there is nobody of that key. */
	UFUNCTION(BlueprintPure, Category = "People")
	int32 FindPerson(const FString& Key) const;

	/** An activity's index (activities.json id), -1 if none: for GetActivityState. */
	int32 FindActivity(const FString& Id) const;
	/** The body drawn for Id now (null: not drawn, hidden, or the level's own actor), for things they hold (a child's kite). */
	AActor* GetShownBody(int32 Id) const;
	/** The actor GetPerson gives as FPersonInfo::Actor (the owner's call zone, a club seat's own actor, else the drawn body;
	 *  null: none shown), without the strings GetPerson builds: for per-frame looks (somebody speaking). */
	AActor* GetPersonActor(int32 Id) const;

	/** A cheap read for per-frame checks (no strings built, unlike GetPerson): the person's activity index (-1 none), whether
	 *  they are at it ("doing"), their pose and where they are (cm). False if there is no such person. */
	bool GetActivityState(int32 Id, int32& Activity, bool& bDoing, EPersonPose& Pose, FVector& Location) const;

	/** Sends someone to do something now (activities.json id), at a place (its id) or wherever suits them. */
	UFUNCTION(BlueprintCallable, Category = "People")
	bool Order(int32 Id, const FString& Activity, const FString& PlaceId = TEXT(""));

	/** Order at the fitting slot nearest Near (world cm), not nearest them: a friend at the fair keeps to the hero's side. */
	bool OrderNear(int32 Id, const FString& Activity, const FString& PlaceId, const FVector& Near);

	/** A friend comes to sit beside the player (docs/friends.md): the free seat nearest Where (world cm) within MaxCm that a
	 *  sitting activity of theirs fits, for Minutes of game time; false if there is none. */
	bool SitBeside(int32 Id, const FVector& Where, float MaxCm = 250.f, float Minutes = 15.f);

	/** Moves a household into a flat (its id, e.g. Novikova1-2-17); false if it is not free. Kept with the save. */
	UFUNCTION(BlueprintCallable, Category = "People")
	bool SetHome(const FString& Household, const FString& FlatId);

	/** The flats and who lives in them (id -> residents' keys), for the housing view and tests. */
	UFUNCTION(BlueprintCallable, Category = "People")
	TMap<FString, FString> Flats() const;

	/** One line: who does what (console lyud.People.Report). */
	UFUNCTION(BlueprintCallable, Category = "People")
	FString Report() const;

	/** The bodies drawn on their feet out of doors that stand in one another (console lyud.People.Overlaps; lyud.People.Separate's
	 *  A/B): how many are drawn, how many pairs of them are nearer than MinCm centre to centre, the nearest pair. */
	FString OverlapReport(float MinCm = 45.f) const;

	UFUNCTION(BlueprintCallable, Category = "People")
	FString Describe(int32 Id) const;

	/**
	 * The model a person is shown by (/Game/Characters/Humans/<Model>/SK_<Model>): their own body, else the stand-in
	 * people.json names while it is unmade if that model is nobody else's; "" if none (then they live unseen, never in
	 * somebody else's face). One model, one person: ResolveModels.
	 */
	UFUNCTION(BlueprintPure, Category = "People")
	FString ShownModel(int32 Id) const;
	/** ShownModel without the copy (an empty string if none), for callers asking every frame. */
	const FString& ShownModelRef(int32 Id) const;

	/** Whose model this is (-1 nobody's). */
	UFUNCTION(BlueprintPure, Category = "People")
	int32 ModelOwner(const FString& Model) const;

	/**
	 * The look a feature's own body (a cable car cabin's rider, a station hall's passenger) shows somebody in who is not
	 * that look's owner: Person (-1: somebody of the feature's own, not in the life) in Model, their ShownModel or the
	 * feature's pick. Every model is one of the story's people's (ResolveModels), and the townsfolk borrow them; the
	 * life never draws a borrowed look within lyud.People twin range (60 m) of its owner's body (PickTownBodies). A
	 * feature's body can't be let go of and taken back as the life's are, so the look is chosen once, as it is made:
	 * Model unless its owner (not Person) is shown within WithinCm of At, else the look of another of the story's people
	 * of the same sex and age (a child, an adult) none of whom is shown within WithinCm, the same for the same person.
	 * docs/audits/people-spacing/twin_body.md.
	 */
	FString FeatureLook(int32 Person, const FString& Model, const FVector& At, float WithinCm) const;
	/** Tags a feature's body that shows Person (-1: nobody in the life) in a look that isn't theirs ("TownLook"):
	 *  InstanceReport counts it as a lookalike, not as the look's owner seen twice. */
	void MarkBorrowedLook(AActor* Body, int32 Person, const FString& Model) const;

	/**
	 * Everybody seen in the world now, whatever shows them (the life's bodies, the club's placed actors, the booth's
	 * owner, any other human model in the level), counted by whose model it is: one line per person seen ("key xN at
	 * ..."), Duplicates = how many people are seen more than once (console lyud.People.Unique). A feature's body tagged
	 * "TownLook" (MarkBorrowedLook: somebody else in a borrowed look) is no sighting of the look's owner; within 60 m of
	 * the owner's shown body it is a "TWIN" line, counted in Duplicates too (a lookalike that close is seen as them).
	 */
	UFUNCTION(BlueprintCallable, Category = "People")
	FString InstanceReport(int32& Duplicates) const;

	/** Start, Arrive, Leave, TalkStart, TalkEnd, Ride, Away, Back. */
	UPROPERTY(BlueprintAssignable, Category = "People") FPeopleLifeEvent OnPersonEvent;

	// --- the town (docs/town_life.md) -------------------------------------------------------------------------

	/** Their name in the game's language (npc.<key>.name: the story's people and the townsfolk alike). */
	UFUNCTION(BlueprintPure, Category = "People|Town")
	FText GetDisplayName(int32 Id) const;

	/** A townsperson (townsfolk.json: generated, shown by a model of the shared pool), not one of the story's people. */
	UFUNCTION(BlueprintPure, Category = "People|Town")
	bool IsTownsperson(int32 Id) const;

	/**
	 * A holiday's phase (ULyudFestivalSubsystem): from FromHour till ToHour (To < From: over midnight) the town is drawn to a
	 * place (its id) or to the places of a kind (square, promenade, fair, beach), by Pull (0..2, the sociable most).
	 * Mode: how they spend it; FacePoint (UE cm, ZeroVector = none): what the watchers face. The same Id replaces it.
	 */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void SetGathering(FName Id, FName PlaceOrKind, float FromHour, float ToHour, float Pull, EPeopleGatherMode Mode, FVector FacePoint);
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void ClearGathering(FName Id);

	/** A public holiday: school, the offices and the clinic shut (activities.json holiday "off"); shops, cafés and the club work. */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void SetDayOff(bool bOff);
	UFUNCTION(BlueprintPure, Category = "People|Town")
	bool IsDayOff() const;
	/** A festival night: grown-ups and teens stay up till Hour (from today's 00:00, may pass 24: 26.5 = 02:30 tonight),
	 *  small children till 23 at most, and everyone sleeps in as much (4 h at most); 0 ends it. */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void SetStayUpUntil(float Hour);

	/**
	 * A condition the game switches (docs/people.md "Winter play"): an activity with "when": "<Name>" (activities.json) is
	 * chosen only while it is on, and whoever is at it finishes and walks off within a minute after it goes off. Winter play
	 * sends rink (the pond's ice open for skating), rink_busy (a festival day or a holiday while it is open), walrus (the
	 * walruses' swim hour) and banya (the banya by the pier heated) every few seconds. Kept over clock jumps and for a life
	 * that starts later; not saved (the setter sends it again).
	 */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void SetCondition(FName Name, bool bOn);
	UFUNCTION(BlueprintPure, Category = "People|Town")
	bool IsCondition(FName Name) const;

	/**
	 * A fair ride carries whoever sits on its seats (docs/weekend_fair.md): the seats are the slots of a place with "seat"
	 * (town_places.json: P-WFAIR-CHAIN, P-RIDE-CAROUSEL...). The ride gives a seat's place now: world cm, the yaw the sitter
	 * faces; false while it cannot (not built). Whoever waits at the gate (the ride turns) stands where the life put them.
	 */
	using FSeatCarrier = TFunction<bool(int32 Seat, FTransform& OutSeat)>;
	void SetSeatCarrier(const FString& PlaceId, FSeatCarrier Carrier);
	void ClearSeatCarrier(const FString& PlaceId);

	/** Who is at work at a place now (town_places.json id: restaurant, P-MARKET, W1-U01, ...), in a role (waiter, cook; None any). */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	TArray<int32> StaffOnShift(FName PlaceId, FName Role) const;

	/** While true the life doesn't draw them (somebody else's actor shows them: the restaurant's waiter on shift). */
	UFUNCTION(BlueprintCallable, Category = "People|Town")
	void SetPresentedExternally(int32 Id, bool bExternal);

	/**
	 * The hero sits on a public bench's seat (ULyudBenchSit: City/public_spaces.json's benches are the life's places of the
	 * same id, seat for seat): Seat of PlaceId is taken for the life while he sits there, so nobody is sent or wanders to it
	 * to sit down in him (a friend asked to sit beside him takes the next seat). NAME_None or a Seat below 0: he is up again.
	 */
	void HoldHeroSeat(FName PlaceId, int32 Seat);
	/** Somebody of the life sits on Seat of PlaceId, is sitting down or is on the way to it: no seat for the hero. */
	bool IsSeatTaken(FName PlaceId, int32 Seat) const;
	/**
	 * Whatever seat the hero sits on (AHeroCharacter::SitOn: a booth, a cinema's row, a club's chair, a guest's chair, the
	 * restaurant's...), the life's seat laid there is held while he sits (LyudPeople::FWorld::SeatSlotNear, by where it is:
	 * no place's ids), so nobody is sent or wanders to it to sit down in him, and let go as he gets up. Every frame (cheap
	 * while he sits still or stands); ULyudFriends calls it too just before asking a friend to sit beside him. A public
	 * bench's seat held by HoldHeroSeat is left to it.
	 */
	void SyncHeroSeat();

	/**
	 * The sailing school's people (docs/yacht_school.md "People (part F)"): everybody bound to a school slot who is at a part of
	 * a session now (walking to it, at it), with bAfloat for those out on the water. The life follows the school's timetable
	 * (Private/People/SailPeople.h, SailSchoolModel.h) while the engine's conditions say so: sail_season, sail_kids,
	 * sail_juniors, sail_adults, sail_race, sail_shore (a no-go or a recall: the session goes on ashore), sail_fitout.
	 */
	UFUNCTION(BlueprintCallable, Category = "People|Sailing")
	void GetSailors(TArray<FLyudSailorNow>& Out) const;

	/** Whether a flat's windows are lit now (a flat id: W3-D017, P-CAPSULE/5-03), and one window (<flat>/w<n>, W3-D017-w1). */
	UFUNCTION(BlueprintPure, Category = "People|Town")
	bool IsFlatLit(FName FlatId) const;
	UFUNCTION(BlueprintPure, Category = "People|Town")
	bool IsWindowLit(FName WindowId) const;

	/** Fired when a flat's windows light up or go dark (and for every flat with windows when the life starts or the clock jumps). */
	UPROPERTY(BlueprintAssignable, Category = "People|Town") FPeopleFlatLight OnFlatLight;

	/** Household -> flat id. */
	UPROPERTY(SaveGame) TMap<FString, FString> Homes;
	UPROPERTY(SaveGame) TMap<FString, FPersonMemory> Memory;
	/** Person key -> on how many days they have greeted the player. */
	UPROPERTY(SaveGame) TMap<FString, int32> MetHero;

	LyudPeople::FWorld* GetSim() const { return Sim.Get(); }
	LyudPeople::FManners* GetManners() const { return Manners.Get(); }

	// --- manners (docs/town_manners.md): who people are and the small things they do with their hands ---
	/** What somebody drawn does now: fold_arms, phone_call, smoke, umbrella, ... (manners.json), none otherwise. */
	UFUNCTION(BlueprintPure, Category = "People|Manners")
	FName GetManner(int32 Id) const;
	/** warmth, nerve, curiosity, tidy: 0..1, the same every game (0.5 if unknown). */
	UFUNCTION(BlueprintPure, Category = "People|Manners")
	float GetTrait(int32 Id, FName Trait) const;
	/** Somebody drawn does this for Seconds over whatever they did (wave, nod, clap, point): false if they aren't drawn or
	 *  their hands are busy. */
	UFUNCTION(BlueprintCallable, Category = "People|Manners")
	bool ReactManner(int32 Id, FName Manner, float Seconds = 2.5f);
	/** On how many days somebody has greeted the player (kept with the save): they come to know him (docs/town_manners.md). */
	UFUNCTION(BlueprintPure, Category = "People|Manners")
	int32 GetMet(int32 Id) const;
	/** They greeted him today (counts once a game day). */
	UFUNCTION(BlueprintCallable, Category = "People|Manners")
	void NoteMet(int32 Id);
	/** Something to see in the sky for Seconds (the fireworks say so with every shell): people out of doors look up, point,
	 *  photograph, and have a word about it (town talk's weather = fireworks). The northern lights and a rainbow
	 *  (ALyudRareSky) are noticed by themselves. Strength 0..1. At: where it goes up (world cm; the fireworks' launch):
	 *  people on their feet turn to it and look, point and photograph that way (zero: nowhere in particular). */
	UFUNCTION(BlueprintCallable, Category = "People|Manners")
	void SetSkyShow(FName What, float Strength = 1.f, float Seconds = 8.f, const FVector& At = FVector::ZeroVector);
	/** aurora, rainbow, fireworks or None: what people look at in the sky now. */
	UFUNCTION(BlueprintPure, Category = "People|Manners")
	FName GetSkyShow() const { return SkyShowWhat; }
	/** Everybody drawn does this one (the console and developer mode; None: as they like). */
	UFUNCTION(BlueprintCallable, Category = "People|Manners")
	void ForceManner(FName Manner);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	/** Always in a game world: without the life (another map, lyud.People 0) Tick still runs ShadeBodies four times a second. */
	virtual bool IsTickable() const override { return true; }

private:
	TPimplPtr<LyudPeople::FWorld> Sim;
	TPimplPtr<LyudPeople::FManners> Manners;
	/** The props' meshes by LyudPeople::EProp (null: not made or not loaded yet; such manners aren't picked), the easel. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMesh>> PropMeshes;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> EaselMesh;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> BucketMesh;     // the cleaner's bucket by them while they mop
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> ChessMesh;      // the folding board on the bench at chess_bench
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> SpoonMesh;      // in the hand of the Eat clip (ANpcBody::SetPoseProps)
	/** chess_bench's index in the life's activities (LoadManners; -1: none). */
	int32 ChessAct = -1;
	/** The board on the bench between two chess players (or beside one alone), each turned a little to the other: the
	 *  yaw to drive them with, and the board given to their body (or taken away). */
	float PresentChess(const LyudPeople::FPerson& P, class ANpcBody* Body, const FVector& At, float SeatH, float Yaw);
	TSharedPtr<struct FStreamableHandle> PropLoad;
	/** Present's scratch: the people drawn this frame. */
	TArray<int32> ShownIds;
	float NoticeTimer = 0.f, PassingTimer = 0.f;
	/** What there is to look at over the water near the camera (RefreshSeaSights, once a second, from what is loaded
	 *  already: the birds' simulation round the camera, the sailing school's boats out, the motor ship on the roads), for
	 *  whoever sits or stands by the sea at nothing in particular: their head goes to the nearest in front of them for a
	 *  few seconds. SightUntil/SightAt/SightCool by person id: the look held (it must be given every frame), and when the
	 *  next may come. */
	void RefreshSeaSights(const FVector& Cam);
	TArray<FVector> SeaSights;
	TArray<float> SightUntil, SightCool;
	TArray<FVector> SightAt;
	float MannerClock = 0.f;
	/** The sky's show now (RefreshSkyShow, once a second): what, how much of it draws the eye (people get used to a long
	 *  one), since when; the one somebody set for a while (SetSkyShow). */
	FName SkyShowWhat, TimedShowWhat;
	float SkyShow = 0.f, SkyShowSince = 0.f, SkyShowTimer = 0.f;
	float TimedShow = 0.f, TimedShowUntil = -1.f;
	/** Where the timed show goes up (SetSkyShow's At; zero: nowhere in particular). The show now (RefreshSkyShow): its
	 *  place (the fireworks) or its horizontal direction (the aurora: north; a rainbow: away from the sun); both zero: none,
	 *  people look straight up ahead as before. */
	FVector TimedShowAt = FVector::ZeroVector;
	FVector SkyShowAt = FVector::ZeroVector;
	FVector SkyShowDir = FVector::ZeroVector;
	TWeakObjectPtr<class ALyudRareSky> RareSky;
	int32 RareSkySeek = 0;
	/** The sky (the sun's and the compass's directions for the show's), found like RareSky. */
	TWeakObjectPtr<class ALyudSky> ShowSky;
	int32 ShowSkySeek = 0;
	void RefreshSkyShow(float Cloud, bool bSunUp);
	/** Ice creams and meals eaten outdoors and anglers' catches near the player offered to the gulls (UBirdLifeSubsystem::AddMorsel), once a second. */
	void RefreshMorsels(const FVector& Cam);
	/** The fire of a circle that meets at the bonfire place (the guitar's evenings): lit when two of them are there, fed while they stay, once a second. */
	void RefreshCircleFire(const FVector& Cam);
	TWeakObjectPtr<class ALyudBonfire> CircleFire;
	TSet<int32> MorselPeople;
	int32 MorselSerialSeen = 0;
	/** Person -> MannerClock until which they offer the gulls nothing (a gull has just taken theirs). */
	TMap<int32, float> MorselRestUntil;
	/** When each person feeding the birds last threw them crumbs (the manners' clock; RefreshMorsels). */
	TMap<int32, float> CrumbsAt;
	/** Per activity of the life, the birds' feed its doers throw ("feed" in activities.json: seeds for the pigeons, grain for
	 *  the swans, an angler's scraps, lard in the yards; NAME_None: none). Made once when the activities are first seen. */
	TArray<FName> ActFeeds;
	/** Person's key -> the game day they last met the player on (NoteMet counts a day once). Saved, so a reload the same day is not a second day. */
	UPROPERTY(SaveGame) TMap<FString, int32> MetDay;
	void LoadManners();
	void UpdateManners(float DeltaTime);
	/** A strike (ULyudWeatherSubsystem::OnLightning): when its thunder reaches the camera people out of doors start
	 *  (the nervy and the children more), and one of them has a word (OnPersonEvent "thunder"). */
	UFUNCTION() void OnThunder(FVector Location, float DistanceFromViewM);
	float ThunderAt = -1.f, ThunderNear = 0.f;

	// the town: pooled bodies for the townsfolk (nearest first, lyud.People.TownBodies), the window lights
	/** Free townsfolk bodies by model, to be given to whoever of that look comes near. */
	TMap<FString, TArray<TObjectPtr<ANpcBody>>> TownPool;
	/** Every parked body in TownPool, the longest parked first, with the world's real time it was parked at. Only so many
	 *  are kept (lyud.People.SpareBodies after 10 s parked, lyud.People.ParkedBodies at once), and one parked longer than
	 *  lyud.People.ParkedMinutes goes unless its look is down to its last few (TrimParked): a crowd met once no longer
	 *  leaves its bodies, their meshes and textures behind for good. */
	struct FParkedBody { TWeakObjectPtr<ANpcBody> Body; double Since = 0.0; };
	TArray<FParkedBody> Parked;
	float ParkedTrimTimer = 0.f;
	/** Destroys up to two of the longest parked bodies over the caps, else one parked too long beyond its look's reserve.
	 *  True if it destroyed one (there may be more to do). */
	bool TrimParked();
	/** Forgets Parked[Index] and destroys its body if it is still parked; true if it did. */
	bool DestroyParked(int32 Index);
	/** Townsfolk allowed a body now (the nearest drawn ones), refreshed a few times a second. */
	TBitArray<> TownAllowed;
	/** One candidate of a pick (PickTownBodies): its rank (smaller first), its distance (cm), who, what it is (the TownPick* bits). */
	struct FTownPick { float Score; float Dist; int32 Id; uint8 Flags; };
	static constexpr uint8 TownPickHas = 1;         // drawn now
	static constexpr uint8 TownPickInView = 2;      // in the camera's view (a drawn one: on screen lately too, not behind a wall)
	static constexpr uint8 TownPickStare = 4;       // not drawn, near and in view at this pick and the last: appearing would be a pop in sight
	static constexpr uint8 TownPickNear = 8;        // within lyud.People.PopNear
	static constexpr uint8 TownPickDoor = 16;       // just out of a building, off a feature or back from away: appears as from a door
	static constexpr uint8 TownPickChosen = 32;
	TArray<FTownPick> TownNear;
	/** Per person, at the last pick: in the camera's view (TownPickInView); given a body this pick to come in faded
	 *  (lyud.People.FadeBodies); drawn but let go in sight, fading out before the body goes back to the pool. */
	TBitArray<> TownSeen;
	TBitArray<> TownFadeIn;
	TBitArray<> TownLeaving;
	/** Per person: picks left (of 0.25 s) in which they count as just out of a door (TownPickDoor). */
	TArray<uint8> TownDoorGrace;
	/** Pops allowed in sight (lyud.People.SwapsInView a second), and the real time they were last topped up at. */
	float TownSwapTokens = 2.f;
	double TownSwapClock = -1.0;
	/** lyud.People.PopStats: what the picks did since Since (the world's real time), logged once a minute. */
	struct FTownPopStats
	{
		int32 Picks = 0, Swaps = 0, PopIn = 0, PopOut = 0, Edge = 0, Deferred = 0, Faded = 0, Twins = 0, Over = 0, MaxDrawn = 0, MaxNear = 0;
		double Since = -1.0;
	};
	FTownPopStats TownPops;
	void LogTownPops(double RealNow, bool bForce);
	float TownPickTimer = 0.f;
	/** lyud.People.OwnBodies as last applied (-1: not yet): a switch re-picks the townsfolk's models. */
	int32 AppliedOwnBodies = -1;
	/** The townsfolk's winter looks (town_looks_winter.json: key -> Town/W_<key>), whether they wear them now, the game day
	 *  that was last decided (once a day: the first look after midnight, a sleep or a jump),
	 *  and lyud.People.WinterDress as last looked at (a forced switch applies at once). */
	TMap<FString, FString> WinterModels;
	bool bWinterLooksTried = false;
	bool bWinterDress = false;
	FDateTime WinterDressDay;
	float WinterCheckTimer = 0.f;
	int32 AppliedWinterForce = -1;
	/** Bodies still in the last season's look are being handed back as they leave the view (Tick). */
	bool bSeasonSweep = false;
	void LoadWinterLooks();
	/** After a load or a jump of the clock (sleep, a journey): the season's looks put on at once, the bodies there
	 *  re-dressed in place (ANpcBody::Setup on the same body), none made or handed back. */
	void DressForSeasonNow();
	/** December to February, and the frost at the edges of winter (lyud.People.WinterDress forces either way). */
	bool WinterDressWanted() const;
	/** Bodies and what is on them cast shadows only near the camera (lyud.People.ShadowDistance; with TownPickTimer, in
	 *  Present or, the life not running, in Tick; hidden bodies skipped; on a crossing only). */
	void ShadeBodies(const FVector& Cam);
	/** lyud.Anim.RateScale the bodies were last given (LyudMotion::ApplyAnimRate); a change reaches every body. */
	float AppliedAnimRate = -1.f;
	/** Who of the townsfolk out and about is drawn (TownAllowed): the nearest lyud.People.TownBodies, those drawn in the view
	 *  keeping theirs (a few over the cap: lyud.People.TownBodiesSlack), a new one near in plain sight held back unless
	 *  the budget of pops in sight allows it (docs/audits/people-spacing/body_fade.md). CamFwd: the view's direction,
	 *  CamFov its horizontal field of view (deg). */
	void PickTownBodies(const FVector& Cam, const FVector& CamFwd, float CamFov, float Draw);
	void ReleaseBody(int32 Id);
	/** Lights: every couple of seconds the flats that changed are told to the window lights (the buildings' and the walls'). */
	float LightTimer = 0.5f;
	/** A clock jump asks for every flat to be told again; done once the townsfolk are placed. */
	bool bLightsAll = false;
	std::vector<int> LightChanged;
	TMap<FName, int32> FlatIndex;
	TMap<FName, int32> WindowIndex;
	/** bBuildings: the plot buildings' lights (flat ids "<plot>/<flat>"), else the terrace walls' (W2-D001) */
	struct FLightSink { TWeakObjectPtr<UObject> Object; UFunction* Fn = nullptr; bool bBuildings = false; };
	TArray<FLightSink> LightSinks;
	bool bLightSinksBound = false;
	double LastLightBind = -1e9;
	void SetLightsDriven(bool bDriven);
	void BindLights();
	void UpdateLights(bool bAll);
	void SendFlatLight(const FString& FlatId, bool bOn);
	/** What the festivals asked of the town (SetGathering, SetDayOff, SetStayUpUntil), kept here and given to every life
	 *  that starts: they ask once, often before the life has started (it waits half a second after BeginPlay), and a life
	 *  stopped and started again (lyud.People 0/1) would forget them. */
	struct FWantedGathering { FName PlaceOrKind; float From = 0.f, To = 0.f, Pull = 0.f; EPeopleGatherMode Mode = EPeopleGatherMode::Mingle; FVector Face = FVector::ZeroVector; };
	TMap<FName, FWantedGathering> WantedGatherings;
	bool bWantedDayOff = false;
	/** The conditions the game set (SetCondition), given to every life that starts. */
	TMap<FName, bool> WantedConditions;
	/** The fair rides' seat carriers by place id (SetSeatCarrier), and by the life's place index (found on first use). */
	TMap<FString, FSeatCarrier> SeatCarriers;
	TMap<int32, const FSeatCarrier*> SeatCarrierOfPlace;
	/** The sea (ALyudSea::SeaLevel: the walruses' water line), looked for now and then till found. */
	TWeakObjectPtr<class ALyudSea> SeaActor;
	int32 SeaSeek = 0;
	/** The festival night's end on the calendar (FDateTime ticks), 0 none. */
	int64 WantedStayUpUntil = 0;
	void ApplyWanted();
	bool bWantStart = false;
	bool bStarted = false;
	bool bLoaded = false;
	float StartDelay = 0.f;
	/** The people's data read and parsed on a worker from OnWorldBeginPlay (docs/startup.md finding 4): the job owns its
	 *  FWorld until Start takes it (waiting for the task if it is not done). Dropped unfinished at Deinitialize: the task
	 *  holds the job, never this. Only the first Start uses it; a later one (lyud.People 0 then 1) loads as before. */
	TSharedPtr<FPeopleSimLoad, ESPMode::ThreadSafe> SimLoad;
	UE::Tasks::FTask SimLoadTask;
	void LaunchSimLoad();
	double LastSeconds = 0.0;
	bool bClockSeen = false;
	int32 SunDay = -1;
	/** The day the circles were last told the festivals' days (FWorld::SetFestivalDays; INT32_MIN not yet: no calendar). */
	int32 CircleFestDay = INT32_MIN;
	/** The slow beats (ThingHold 1 s, Dialogue and Light 2 s, Sail 3 s, Save and Snow 5 s) start at their own phase: all at 0,
	 *  they fell in the same frame every 10 s and all six every 30 s. Only the first fire of each is later (under a period). */
	float SaveTimer = 1.25f;
	float DialogueTimer = 0.9f;
	/** The sailing school's rules (Content/City/sailing.json, loaded once; null: none) and the programmes they give the school's
	 *  groups now (UpdateSailing, every few seconds and before a clock jump's resettle). */
	TPimplPtr<LyudSail::FSchoolParams> SailParams;
	bool bSailTried = false;
	float SailTimer = 1.75f;
	void UpdateSailing();
	/** The slots that hold a city thing (a slot's "thing": a sanatorium guest's chair), listed at Start, and whether this life
	 *  holds it now: whoever sits there takes the chair from the hero (ULyudCityThings::ClaimThing), checked once a second. */
	struct FThingHold { int32 Slot = -1; FString Thing; bool bHeld = false; };
	TArray<FThingHold> ThingHolds;
	float ThingHoldTimer = 0.f;
	/** SyncHeroSeat: HoldHeroSeat holds a bench's seat (left as it is); the seat it held itself, and where his seat was. */
	bool bHeroSeatPinned = false;
	bool bHeroSeatAuto = false;
	int32 HeroSeatSlot = -1;
	FVector HeroSeatFront = FVector::ZeroVector;
	double HeroSeatLookedAt = 0.0;
	void UpdateThingHolds(bool bReleaseAll);
	/** The sanatorium's guests (a stay, a room at P-SANATORIUM/...) and the city things' flags that say which of them are in the
	 *  town now: "guest_<name>" (t_gromov_pyotr: guest_gromov) while here, "guest_<name>_last" on the day they leave too, so the
	 *  hero's table stories are told only by those who sit there (docs/town_life.md "The sanatorium's guests"). Listed at
	 *  the first update after a start or a load, pushed once a second on a change and every half minute anyway (the flags
	 *  are not saved; ULyudCityThings::SetFlag is false till its data is read: sent again next time). */
	struct FGuestFlag { int32 Person = -1; FName Here, Last; int8 SentHere = -1, SentLast = -1; };
	TArray<FGuestFlag> GuestFlags;
	bool bGuestFlagsListed = false;
	float GuestFlagResend = 0.f;
	void UpdateGuestFlags(float Dt, bool bClearAll);
	/** The railway's timetable clock minus the life's (both seconds; the railway's counts whole days of the calendar). */
	double RailOffset = 0.0;
	bool bRailSynced = false;
	/** Train riders: person -> (train, seat). */
	TMap<int32, FIntPoint> TrainSeats;

	/** One body per person, made when first needed. */
	UPROPERTY(Transient) TArray<TObjectPtr<ANpcBody>> Bodies;
	/** Every townsfolk body made (shown or in the pool), kept so GC never takes one. */
	UPROPERTY(Transient) TArray<TObjectPtr<ANpcBody>> TownBodies;
	/** The club's placed actors (the scene's people at their stations), by station tag: the seat's own person's model only. */
	UPROPERTY(Transient) TMap<FString, TObjectPtr<AActor>> ClubActors;
	/** The same actors by slot index (null where a slot has none): Present looks them up without building strings. */
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> ClubSlotActors;
	/** The person whose key is "owner" (the booth's ABoothOwner stands in for him), found once in BindClub. */
	int32 OwnerPersonId = INDEX_NONE;
	/** Present's scratch: the placed actors shown this frame (kept to reuse its memory). */
	TSet<AActor*> PlacedShown;
	/** Present's ground trace under each outdoor person: the spot traced (cm) and the ground's height found there; reused
	 *  while they stand still on it (a short while), traced again when they move. */
	struct FGroundCache { FVector At = FVector(FLT_MAX); float Z = 0.f; float Age = 0.f; bool bHit = false; };
	TArray<FGroundCache> GroundCache;
	/** Past 50 m a body is driven every third frame (Present): the time each person's body is owed since it was last driven,
	 *  and the frame count that spreads them over the three frames. */
	TArray<float> DriveOwed;
	uint32 PresentFrame = 0;
	/** Present's separation of the bodies drawn on their feet (lyud.People.Separate): nobody drawn stands in anybody, a
	 *  walker steps round whoever is in the way. Each body keeps an offset from its life's point (cm, by person id) that is
	 *  pushed out of the others' bodies and eases back when free; the others are last frame's drawn bodies, found through a
	 *  small spatial hash (1 m cells). The arrays keep their memory from frame to frame. */
	struct FSepBody { FVector2f At = FVector2f::ZeroVector; FVector2f Fwd = FVector2f::ZeroVector; float Radius = 30.f; int32 Id = -1; bool bMoving = false; };
	TArray<FSepBody> SepPrev, SepNow;
	TArray<int32> SepHead, SepNext;
	TArray<FVector2f> SepOffset;
	void SepBuild();
	FVector2f SepPush(int32 Id, const FVector2f& At, float Radius, const FVector2f& Fwd, bool bMoving) const;
	/** Per activity: 1 if it is flying a kite (fly_kite, _delta, _stunt, _dragon): Present turns them downwind. Built once
	 *  (again only if the number of activities changes). */
	TArray<uint8> KiteFlyActs;
	/** Placed human actors that are a second copy of somebody (their model, not at that person's station): hidden while the life runs. */
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> StrayActors;
	/** The one registry of who is shown by what: the model per person id ("" none) and the person per model. */
	TArray<FString> ShownModels;
	TMap<FString, int32> ModelOwners;
	UPROPERTY(Transient) TObjectPtr<ABoothOwner> Owner;
	TSet<int32> Talkable;

	bool Start();
	void Stop();
	/** The hour, weekday and sun from the game's calendar; true if it jumped (everybody resettled). */
	bool UpdateClock(bool bFirst);
	/** Gives everybody one model nobody else has (ShownModels, ModelOwners); before BindClub and any body. */
	void ResolveModels();
	void BindClub();
	void Present(float DeltaTime);
	void DispatchEvents();
	void SyncMemory(bool bToSave);
	/** The sea railway (ULyudRailwaySubsystem): the timetable for the people's train rides, the halts' real positions. */
	void BindRailway();
	/** The winter (ULyudWinterSubsystem): stretches of snowy path for the shovel activity, and how far they got. */
	void BindWinter();
	float SnowTimer = 3.1f;
	void UpdateRailway();
	/** A rider of the train: seated on a seat of the train they board while it is drawn, else hidden. */
	void PresentTrainRider(int32 Id, const FVector& Cam, float Draw, float DeltaTime);
	void ApplySaved();
	/** Everybody placed anew (a load, a clock jump: Resettle): each body drawn takes its new place, facing and clip at once. */
	void ForgetBodyPoses();
	/** Their body: their own, a parked one of their look, or a new one (a townsperson's beyond 30 m, !bNear, only while
	 *  TownSpawnsLeft lasts this frame); null while none can be had yet. */
	ANpcBody* BodyFor(int32 Id, bool bNear = true);
	/** New townsfolk bodies still to be made this frame (lyud.People.SpawnsPerFrame; Present sets it). */
	int32 TownSpawnsLeft = 0;
	void ShowPlaced(AActor* Actor, bool bShow);
};

/**
 * One person's body when it isn't the level's own actor: their MakeHuman model (all on SK_Human_Skeleton) driven by
 * the people's life: walks (the shared walk clip at their speed), stands, talks, sits down and stands up, eats, reads,
 * lies down and sleeps, sits at a computer with their own seated clip. Hidden far from the camera, indoors out of reach.
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ANpcBody : public AActor
{
	GENERATED_BODY()

public:
	ANpcBody();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	/** A blanket over them asleep: draped over the body's bones once they lie still (BuildBlanket). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People")
	TObjectPtr<class UStaticMeshComponent> Blanket;

	/** A snow pusher (a scraper's blade on a pole with a cross bar) in their hands while they clear a path. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> PusherBlade;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> PusherPole;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> PusherBar;

	/** Loads the model and remembers whose clips to use. False if the model is missing. */
	bool Setup(const FString& MeshName, const FString& ComputerClip);
	/** Whether Setup(Model) would find the model and the shared clips in memory; else starts loading them in the
	 *  background (ULyudPrefetch) and says no: ask again next frame instead of making the body now (a synchronous load
	 *  of the model stalls the frame). True as well for a model that doesn't exist (Setup then fails). */
	static bool IsModelReady(const UObject* WorldContext, const FString& Model);
	/** Lets the prefetch let go of Model once a body holds it (Setup done): freed after the last body with it goes. */
	static void ReleaseModel(const UObject* WorldContext, const FString& Model);
	/** Pose this frame: where (cm; seated: the floor under the seat, lying: under the mattress's middle), facing (deg; lying:
	 *  the bed's head to foot), the pose, the transition (1 sit down, 2 stand up, 3 lie down, 4 get up), the walking speed
	 *  (cm/s) and the seat's or mattress's height (cm, 0 = the clips' own). Skate: on the ice, gliding at Speed; Walrus:
	 *  Location is the water's surface, the body stands in it to the shoulders. */
	void Drive(const FVector& Location, float Yaw, EPersonPose Pose, int32 Transit, float Speed, float SeatHeight, float DeltaTime, bool bSnap);
	/** Carried on a seat that tilts (a fair ride's swing chair or boat): the next Drive (one only) turns the seated body by
	 *  Tilt (the seat's rotation against its upright yaw) about Pivot (world cm, the seat's top), so the hips stay on the seat
	 *  and the body leans with it instead of sitting upright on a leaning chair. */
	void TiltNextDrive(const FQuat& Tilt, const FVector& Pivot) { CarryTilt = Tilt; CarryPivot = Pivot; bCarryTilt = true; }
	/** How long a sit-down or a stand-up (Transit 1, 2) is given (the life's SitSeconds, PeopleSim.cpp): Drive plays those
	 *  clips to fit it. Whoever drives a body into a seat by hand keeps Transit 1 that long. */
	static constexpr float SitSeconds = 2.4f;
	/** On a bicycle, getting on or off it, or leading it by the bars (ULyudBikeSubsystem::PresentPerson does this instead of
	 *  Drive while the person has their bike in hand); a null Bike lets go of it. Ground: the feet's point, cm. */
	void DriveBike(ALyudBike* Bike, const FLyudBikeRide& Ride, const FVector& Ground, float Yaw, float Speed, float DeltaTime);
	/** Shows or hides the body; hidden, its mesh doesn't tick either (it worked out no pose hidden, OnlyTickPoseWhenRendered,
	 *  but its tick was still run every frame for every body kept hidden). */
	void SetShown(bool bShow);
	/** Under lyud.Anim.Smooth: the townsfolk's animation update rate (posed every frame within ~20 m, every second frame to
	 *  ~45 m, every third beyond, the frames between interpolated). Without it, nothing changes. On a body already
	 *  registered the mesh may not have its update rate parameters yet: then Drive / DriveBike try again each frame until
	 *  it has them. */
	void UseCrowdUpdateRate();
	/** Body size against the clips' body (pelvis height / the clips'). */
	float GetBodyScale() const { return BodyScale; }
	/** Moves the mouth for Seconds whatever the pose: a line said over the head (ULyudTownTalkSubsystem, docs/town_talk.md). */
	void Chatter(float Seconds) { ChatterUntil = Clock + Seconds; }
	/** Saying such a line now (Chatter). */
	bool IsChattering() const { return Clock < ChatterUntil; }
	/** Their manner now (docs/town_manners.md; LyudPeople::EManner and EProp as numbers), told before Drive: Since seconds
	 *  ago it began, Left to go (negative: no end in sight). PropMesh: what it puts in the hands (null: nothing, or not
	 *  made yet), StandMesh: what stands before them (a painter's easel). Drive does the gesture and holds the prop. */
	void SetManner(uint8 Manner, uint8 Prop, float Since, float Left, bool bLeftHanded, class UStaticMesh* PropMesh, class UStaticMesh* StandMesh);
	/** What they look at for the next Seconds (somebody passing, the player running by), then nothing in particular again. */
	void LookAtPoint(const FVector& Where, float Seconds, bool bOverShoulder = false);
	/** Drops a look given and not yet seen by the body's anim update. Seldom needed: a look lasts one anim update, so one not
	 *  given again is gone by itself (give LookAtPoint every frame it should hold). The life itself never calls it: it would
	 *  wipe other features' looks given the same frame. */
	void LookAtNothing();
	/** What the life's own clips hold (the subsystem with SetManner): the book of Read, the spoon of Eat (null: none
	 *  loaded; the hands stay empty). */
	void SetPoseProps(class UStaticMesh* InBook, class UStaticMesh* InSpoon);
	/** Given to another person from the town's body pool: nothing of the last one's left in the hands or before them (the
	 *  manner's prop, the pose's book or spoon, the easel where it was put, the pusher, the torch's beam, the blanket), no
	 *  gesture, desk hands or look of theirs carried over, and the body shown where the new one is, not glided there. */
	void ResetForNewPerson();
	/** Puts a free hand (not the one with the manner's prop) out to Where (world cm), palm down, for Seconds and back: setting
	 *  something down on a counter for the player (ULyudCounterService::ServerHandsOver). */
	void ReachTo(const FVector& Where, float Seconds, bool bPalmUp = false);
	/** A hand put out toward somebody standing at Other (world cm) to take or give something: a forearm's length out at the
	 *  waist, never past halfway to them; nothing when they are over 2.6 m off. */
	void ReachToward(const FVector& Other, float Seconds);
	/** The hand ReachTo puts out now (hand_r, or hand_l when the right one holds the manner's prop): a thing handed across
	 *  goes on its palm (ULyudHandOff). */
	FName ReachHandBone() const;
	/** The reaching hand's fingers close on something in it (a ticket, a gift) for the next Seconds, not an open palm. */
	void GripReach(float Seconds) { ReachGripUntil = Clock + FMath::Max(Seconds, 0.f); }
	/** A pooled body handed to somebody new (UPeopleLifeSubsystem::BodyFor): their first frame starts in their own clip, not
	 *  blending from the last wearer's, and no prop is put by the last wearer's hands. */
	void ForgetPose();
	/** Two people talking (the life's Partner): told before each Drive, for that Drive only. 1 their turn to speak (the talk
	 *  clip, the mouth moving; seated: SitTalk), 0 listening (a nod, standing easy, the mouth still), -1 no partner (the
	 *  pose's own mix; a seated one alone doesn't gesture talking at nobody). */
	void SetTalkTurn(int32 Turn) { TalkTurn = (int8)FMath::Clamp(Turn, -1, 1); }
	/** A pooled body handed to somebody with another computer clip (their own seated loop): the clip and its styles again. */
	void SetComputerClip(const FString& InComputerClip);
	/** Both hands on the manner's prop (a newspaper, a spade, a rod), or the Read clip's book / the Eat clip's spoon in hand:
	 *  no free hand to take or give a thing (ULyudHandOff). So too while a feature poses the hands (HandsPosed). */
	bool HandsFull() const;
	/** Counts the people this body has been handed to (ResetForNewPerson): a hand-off started with one wearer is dropped
	 *  once the body is somebody else's, even if that happened within one frame (ULyudHandOff). */
	uint32 GetWearer() const { return Wearer; }
	/** A dog's leash in the left fist (ULyudPets, every frame it is held): for the next Seconds the manner's prop and its
	 *  gesture go to the right hand whatever their handedness, and no reach is made with the left. */
	void HoldLeash(float Seconds = 0.5f) { LeashUntil = Clock + FMath::Max(Seconds, 0.f); }
	/** A sky show's direction (UPeopleLifeSubsystem, after SetManner, for that frame's Drive): bOn, the show is at world yaw
	 *  WorldYaw; look_sky, point_sky and photo then look that way (BodyGestures' FBody::bSkyDir). */
	void SetMannerSky(bool bOn, float WorldYaw) { bMannerSky = bOn; MannerSkyYaw = WorldYaw; }
	/** keep_time's beat shared by a band (UPeopleLifeSubsystem, after SetManner, for the next Drive only): the phase,
	 *  radians 0..4pi (the sway is on every other beat), that puts this body's manner time on the band's beat (BodyGestures' KeepTime); negative: its own. */
	void SetMannerBeat(float Phase) { MannerBeatPh = Phase; }
	/** Whose idle fidgets the body does (UPeopleLifeSubsystem every frame it draws a person with a persona):
	 *  forwarded to ULyudBodyAnimInstance::SetFidgetPersona. */
	void SetFidgetPersona(float Nerve, float Curiosity, float Tidy, bool bLeftHanded, uint32 InSeed);

	/** What a manner puts in the hands (SM_Prop_*), and what stands before them. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> MannerProp;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> MannerStand;
	/** The book in the hands of the Read clip, the spoon in the right hand of the Eat clip (no manner's prop then). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> PoseProp;
	/** A thing they put down by them for the whole activity, not a manner's (the chess board on the bench). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "People") TObjectPtr<class UStaticMeshComponent> PutDown;
	/** Shows InMesh at Where (world, its foot) turned Rot; null hides it. Cheap when nothing changed. */
	void SetPutDown(class UStaticMesh* InMesh, const FVector& Where, const FRotator& Rot);
	/** lyud.People.ShadowDistance (UPeopleLifeSubsystem::ShadeBodies): the body and the primitives attached to its mesh
	 *  cast shadows (near) or not (far); a component's flag changes only where it differs. */
	void ApplyShadowNear(bool bNear);
	bool IsShadowNear() const { return bShadowNear; }
	/** Shown again: the shadow decided for where it is before it is drawn. */
	virtual void SetActorHiddenInGame(bool bNewHidden) override;
	/** lyud.People.FadeBodies: the body's materials' "BodyFade" (1 whole, 0 gone; a dithered opacity mask, never
	 *  translucency). Only materials that have the parameter get a dynamic instance (UMeshComponent's parameter cache),
	 *  so on materials without it this does nothing. BeginFade sets it now, StepFade moves it by Step (clamped), EndFade
	 *  puts it back to whole. */
	void BeginFade(float From);
	void StepFade(float Step);
	void EndFade();
	float GetFade() const { return BodyFade; }
	bool IsFading() const { return BodyFade < 1.f; }
	/** The night watchman's torch beam: made the first time this body holds a torch (one or two in the town), no shadows. */
	UPROPERTY(Transient) TObjectPtr<class USpotLightComponent> TorchLight;

	FString MeshName;
	/** Who they are in npc_dialogue.txt (their own body's id, whatever model shows them now). */
	FString TalkId;

private:
	UPROPERTY(Transient) TMap<FName, TObjectPtr<class UAnimSequence>> Clips;
	FString ComputerClip;
	/** The computer loops' style for ComputerClip (ULyudBodyAnimInstance::StyleOfClip), at a computer and at work (Setup). */
	FName ComputerStyle = TEXT("Gamer");
	FName WorkStyle = TEXT("Office");
	FName Playing;
	/** Set by ForgetPose: the next clip starts with no blend, the manner prop waits a frame for the new pose's bones. */
	bool bPoseFresh = false;
	/** Shown again after being hidden (SetActorHiddenInGame): the next Drive works the pose out at once (no stale frame). */
	bool bPoseStale = false;
	/** BeginFade/StepFade's value, and the last one given to the materials (set only on a 1/32 step or at the ends). */
	float BodyFade = 1.f;
	float BodyFadeSet = 1.f;
	void ApplyFade();
	/** The hands, fingers and head as the mesh's bone indices (the prop in the hands and the snow pusher every frame). */
	FLyudBodyBones Bones;
	bool bOnBike = false;
	bool bShadowNear = true;
	float Facing = 0.f;
	bool bPlaced = false;
	/** lyud.Anim.Smooth (LyudMotion.h): where the body is shown, following where its life has it through a spring (so a
	 *  path's corner is rounded, setting off and stopping take a moment, a kerb is a short ramp), the spring's velocity
	 *  (the gait goes by it: the feet keep step with the ground actually covered), the facing's turn rate, and the
	 *  fastest the life itself moved them lately (a small jump of the life's is glided over, not run). */
	FVector ShownPos = FVector::ZeroVector;
	FVector ShownVel = FVector::ZeroVector;
	/** 0 on their feet .. 1 on a seat: how far the actor stands back from the body's point under the seat (Drive). */
	float SeatLeadK = 0.f;
	float ShownZVel = 0.f;
	float FacingVel = 0.f;
	float RecentSpeed = 0.f;
	bool bShownValid = false;
	/** UseCrowdUpdateRate found no update rate parameters on the mesh yet (turned on after it registered): tried again
	 *  by Drive and DriveBike until they are there. */
	bool bCrowdRatePending = false;
	/** Body size against the body the shared clips are baked on (Guy_a: pelvis height / 93.7 cm). */
	float BodyScale = 1.f;
	/** Standing, looking and talking take turns among a few clips (a nod, folded arms) so nobody loops one gesture. */
	FName Role;
	float Clock = 0.f;
	float ChatterUntil = 0.f;
	float VariantUntil = 0.f;
	uint32 Seed = 0;
	/** SetTalkTurn's, for the next Drive. */
	int8 TalkTurn = -1;
	uint32 Wearer = 0;
	/** Drive put the look candidate off while lying down or getting up: given back once that is over. */
	bool bLookHeldOff = false;

	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> BlanketMesh;
	float StillAsleep = 0.f;
	bool bBlanket = false;
	/** Whether the walk clip is the shared one (A_Human_*), worked out once (-1 not yet): the clip never changes. */
	int8 SharedWalk = -1;
	/** The bed: the floor under the mattress's middle, head-to-foot yaw, mattress top (cm over that floor). */
	FVector BedCenter = FVector::ZeroVector;
	float BedYaw = 0.f;
	float BedTop = 50.f;
	/** A double bed shared with somebody (UPeopleLifeSubsystem tells it each Drive): the mattress's middle, where this
	 *  sleeper's blanket ends on the other's side (BuildBlanket). */
	bool bBedShared = false;
	FVector BedShareMid = FVector::ZeroVector;
public:
	void SetBedShare(bool bShared, const FVector& Mid) { bBedShared = bShared; BedShareMid = Mid; }
private:
	/** On skates (EPersonPose::Skate): how far into the glide's forward lean they are, 0..1 (eased in and out). */
	float SkateLean = 0.f;
	/** TiltNextDrive's turn and its pivot, used by the next Drive and then forgotten. */
	FQuat CarryTilt = FQuat::Identity;
	FVector CarryPivot = FVector::ZeroVector;
	bool bCarryTilt = false;

	/** The keys or the table top under a pianist's or a domino player's hands (world z), traced now and then (Clock). */
	float SurfaceZ = 0.f;
	float SurfaceNextAt = -1.f;
	bool bSurface = false;
	/** The gesture's hands brought onto that surface (not through it, not over it). */
	void HandsOnSurface(bool bPiano, FLyudGesturePose& G);
	/** ReachTo: where (world cm) and until when (Clock). */
	FVector ReachAt = FVector::ZeroVector;
	float ReachUntil = -1.f;
	bool bReachPalmUp = false;
	float ReachGripUntil = -1.f;
	/** HoldLeash: until when (Clock) the left hand holds a dog's leash. */
	float LeashUntil = -1.f;
	uint8 Manner = 0, MannerPropKind = 0;
	float MannerSince = 0.f, MannerLeft = -1.f;
	bool bMannerLeft = false;
	/** SetMannerSky's. */
	bool bMannerSky = false;
	float MannerSkyYaw = 0.f;
	/** SetMannerBeat's (DriveManner takes it and puts it back to -1). */
	float MannerBeatPh = -1.f;
	bool bLookGiven = false;
	/** LookAtPoint's look lasts until then (Clock). */
	float LookGivenUntil = -1.f;
	bool bStandPlaced = false;
	/** The gesture of the manner for this pose (none in a transition, asleep, at a computer, on a bike); true if a clip of
	 *  its own was played for it. Then the prop into the hands. */
	bool DriveManner(EPersonPose Pose, int32 Transit, float Speed);
	void PlaceMannerProp(bool bShow);
	/** The pose's own prop on its hand's socket: 0 none, 1 the book (Read), 2 the spoon (Eat). */
	void PlacePoseProp(int32 Which);
	TWeakObjectPtr<class UStaticMesh> PoseBook, PoseSpoon;
	/** The hand props scale in and out over PropFadeTime (sitting down, standing up) instead of popping: 0..1 each, from
	 *  their own scale (taken when the body is made); PropDt is the Clock step since the last DriveManner. */
	float MannerPropFade = 0.f, PosePropFade = 0.f, PropDt = 0.f, PropFadeClock = 0.f;
	FVector MannerPropBase = FVector::OneVector, PosePropBase = FVector::OneVector;
	/** Moves a hand prop's fade toward bWant; shows it, scales it, hides it at 0. False when it is not to be placed now
	 *  (hidden, or fading out on its socket where the last placing left it). */
	bool FadeProp(class UStaticMeshComponent* C, float& Fade, const FVector& Base, bool bWant);
	void PlaceTorchLight(bool bOn, const FVector& Loc, const FRotator& Rot);
	class UAnimSequence* Clip(FName Name);
	/** Lays the pusher between the hands and the ground ahead (or hides it). */
	void PlacePusher(bool bShow);
	/** BlendTime < 0: by what follows what (a step into a step quickly, one way of standing into another slowly). */
	void Play(FName Name, bool bLoop, float Rate = 1.f, float BlendTime = -1.f);
	/** A duvet over the sleeper: a height field over the bed shaped by capsules round the bones, from the shoulders to past the feet. */
	void BuildBlanket();
	/** Plays one of the role's variants (the role's own clip most of the time), picking again every 6-12 s. */
	void PlayVaried(FName InRole, std::initializer_list<FName> Variants, float Rate = 1.f);
};

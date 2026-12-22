#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/LyudFrontEnd.h"
#include "LyudFunfair.generated.h"

class AHeroCharacter;
class ALyudFairRides;
class ALyudFireworks;
class FJsonObject;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The weekend fair on the promenade (docs/weekend_fair.md): tents, a cash booth, a chain swing, swing boats, a barrel
 * organ, strings of bulbs between poles. It is put up on Friday evening and taken down on Sunday night (the street's
 * conditions wfair_out / wfair_open / wfair_eve, ULyudStreetLife); on other days the actor is hidden and collides with
 * nothing. Everything comes from Content/City/funfair.json (tools/town/weekend_fair.py); the meshes are CityKitFair's.
 *
 * The rides go by the game's clock alone (Private/City/FunfairModel.h), the same seconds the people's life counts, so
 * the residents it seats (UPeopleLifeSubsystem::SetSeatCarrier) and the hero ride together. The hero boards at a gate
 * (the city things' acts with "open": "ride"): a ticket from the cash booth for the chain swing and the boats, coins for
 * the old fair's carousel and wheel (ALyudFairRides). He sits until the go is over (Space lets him off only while the
 * ride stands); in his boat W and S pump the swing, and the bell rings at 58 degrees. A whole go gives the stamp
 * "wfair_rides/<ride>".
 *
 * Cost: props are static instances; the bulbs are instances that never move (two materials breathe in turn in the
 * evening, a quick chase when a ride's bell rings, a fade at dusk and at closing: a few scalar sets ~7 times a second while
 * the camera is within 350 m, none farther; no mesh work); the moving parts are out of Lumen and shadowless and only their
 * transforms change; the actor ticks every frame only while a ride turns within 350 m of the camera or the hero is aboard.
 * The barrel organ plays the day's waltz, and its evening tune once the bulbs are lit (a cross-fade; the day's loop
 * while the evening's sound is not imported).
 *
 * On Sunday at 20:45, in a sky fit for it and on no holiday (the street's wfair_fireworks), a small closing firework goes
 * up over the sea: the festival fireworks (ULyudFestivalSubsystem::LaunchFireworks), so the town looks up as at any; the
 * people on the lane gather to watch it, the organ falls silent for the rest of the day, and the hero on the lane gets the
 * stamp "wfair/fireworks". The data's flag "wfair_fireworks" is set while it lasts.
 *
 * Console: lyud.Funfair.Info; dev actions wfair.open, wfair.evening, wfair.ticket, wfair.fireworks (docs/dev_mode.md).
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudFunfair : public AActor
{
	GENERATED_BODY()

public:
	ALyudFunfair();
	/** Builds everything from funfair.json's document; false when it holds nothing usable. */
	bool Build(const TSharedPtr<FJsonObject>& Doc);
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The hero asks for a go at a gate (the thing's id, "<plot>/<thing>"); false when the thing is no ride's gate. */
	bool AskRide(const FString& ThingId);
	/** Is the hero on one of the rides now. */
	bool HeroAboard() const { return HeroRide != INDEX_NONE; }
	/** The people's place of the ride he is on (P-WFAIR-CHAIN, ...; empty ashore): a friend with him takes the next seat. */
	FString HeroRidePlace() const { return Rides.IsValidIndex(HeroRide) ? Rides[HeroRide].Place : FString(); }
	/** The people's place of the chain swing or the boats whose gate is within MaxCm of At (empty: none). */
	FString RideGateNear(const FVector& At, double MaxCm) const;
	/** Where a save puts a hero who is aboard: on the ground by his ride's gate (the rides are not saved). False ashore. */
	bool HeroAshore(FTransform& Out) const;
	/** What a save made now gives back on loading: the hero is aboard and his go has not begun, so the load (which finds him
	 *  ashore by the gate) owes him the ticket (Ticket) or the coins (Rubles). False otherwise. */
	bool HeroFareOwed(FName& Ticket, int32& Rubles) const;
	/** A load is about to replace the game: the hero's go (if any) ends without the fare back (the pocket the load
	 *  restores never paid it; EndGo's refund after the load put the live game's fare into it, on top of the save's own). */
	void DropHeroGoForLoad();
	FString DebugReport() const;
	/**
	 * What the film camera may find of the fair now (ULyudPhoto, docs/weekend_fair.md "Photographs"), as (tag, world cm):
	 * "wfair_lights" at each warm light while the bulbs are lit, "wfair_chain" at the crown while the chain swing turns at
	 * three quarters of its cruise or more, "wfair_boats" at a boat near the top of its swing (a town boat past four fifths of
	 * that go's height, the hero's own past 40 degrees). Nothing while the fair is away. Reads the rides, moves nothing.
	 */
	void PhotoSights(TArray<TPair<FName, FVector>>& Out) const;
	/** The photo board while the fair stands (funfair.json's prop photo_board: origin on the ground, X the way its painted face
	 *  looks); false when it is away or there is none. */
	bool PhotoBoard(FTransform& Out) const;

private:
	/** A ride as the json describes it; the chain swing and the boats are ours, the carousel and the wheel ALyudFairRides'. */
	struct FRide
	{
		FString Id, Kind, Thing, Place, When;
		FName Ticket;
		int32 Price = 0;
		FVector At = FVector::ZeroVector, Gate = FVector::ZeroVector;      // world cm
		float Yaw = 0.f, SeatCm = 45.f;
		double Run = 150.0, Stand = 90.0, Offset = 0.0, Turns = 10.0, Ramp = 8.0;
		// the chain swing (cm)
		int32 Seats = 12;
		float Arm = 300.f, Chain = 330.f, Top = 395.f, Lift = 150.f;
		// the boats (cm, degrees)
		int32 Boats = 3;
		float Gap = 240.f, Beam = 390.f, Hang = 315.f, SeatOff = 62.f, Swing = 34.f;
		/** Turning this go: taken from its hours only while it stands, so a go begun is finished. */
		bool bGo = false;
		double Angle = 0.0, V = 0.0;         // the chain swing: degrees within the go, deg/s
		float HeroBoatDeg = 0.f;             // the hero's own boat (boat 0)
		TWeakObjectPtr<UStaticMeshComponent> Crown;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Chairs;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> BoatParts;
		bool bPosed = false;
		/** The chain swing's chairs were still swinging at the last pose (one more brings them to rest). */
		bool bSwaying = false;
		/** The chain swing's sums that hold for every chair: the trail's radius (m, a constant of the ride) and the fly-out
		 *  angle at the speed FlyV (asked for each chair of a pose and each rider: worked out once per speed). */
		double TrailRadius = 0.0;
		mutable double FlyV = -1.0, FlyRad = 0.0;
		/** It stood at the last tick (a stand begun after a go: its operator waves the next riders in). */
		bool bStood = true;
		/** The chain swing's drive and chains: loops on the crown while it turns within earshot, pitched and faded by the
		 *  speed every SoundStep (owned by the actor). */
		TWeakObjectPtr<UAudioComponent> Motor, Jingle;
		/** The boats: each one's angle and way at its last pose (a creak where a swing turns back); sized at the build. */
		TArray<float> CreakDeg;
		TArray<int8> CreakDir;
	};
	TArray<FRide> Rides;
	FString CondOut, CondOpen, CondEve;
	/** A loop of the lane's while it is open and within earshot (funfair.json "emitters": the crowd, the caramel pan, the
	 *  floss drum): its pool, its gain by day and in the evening, a stall's small reach (bClose). */
	struct FEmitter
	{
		FName Pool;
		float Gain = 0.5f, GainEve = 0.5f;
		bool bClose = false;
		TWeakObjectPtr<USceneComponent> At;
		TWeakObjectPtr<UAudioComponent> Loop;
	};
	TArray<FEmitter> Emitters;
	/** The photo board's place (PhotoBoard). */
	FTransform PhotoBoardAt;
	bool bPhotoBoard = false;
	/** Sunday's closing firework (funfair.json "fireworks"): its condition, where the watchers stand on the kerb (cm), the
	 *  gathering's place and pull, the lane's box in the frame (a along the kerb, i inland, metres), the stamp. */
	FString CondFireworks, FireworksStamp;
	FVector FireworksWatch = FVector::ZeroVector;
	FName FireworksPlace;
	float FireworksPull = 0.6f;
	FVector2D LaneA = FVector2D(-72.0, 72.0), LaneI = FVector2D(-3.0, 36.0);
	/** The frame (funfair.json "frame"): the kerb at the fair's middle (cm), the way to the sea and north along the kerb. */
	FVector FrameKerb = FVector::ZeroVector, FrameSea = FVector(1.0, 0.0, 0.0), FrameAlong = FVector(0.0, 1.0, 0.0);
	/** The show now (the festival's actor; it goes by itself), whether the flag is set, the hero's seconds on the lane during
	 *  it, the organ silent till the fair shuts (it fell silent for the firework). */
	TWeakObjectPtr<ALyudFireworks> FireworksShow;
	bool bFireworks = false, bFireworksFlag = false, bOrganDone = false;
	float FireworksOnLane = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lights;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PropMaterial;
	/** The bulbs' two materials (odd and even bulbs breathe in turn), and the props' own (their lamps, the rides' rows of
	 *  bulbs: a steady glow that fades up at dusk). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowA;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowB;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GlowProps;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> MusicAt;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MusicLoop;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HeroSeat;
	TWeakObjectPtr<ALyudFairRides> Old;
	FName MusicPool, MusicPoolEve;
	float MusicRadius = 5500.f;
	/** The evening's tune asked for (decided once per change of bEve), and whether the loop playing is it. */
	bool bMusicEve = false, bMusicPlaysEve = false;

	bool bOut = false, bOpen = false, bEve = false, bStateKnown = false, bNear = true, bCarriers = false;
	/** The camera is near enough to hear the lane's loops and the machines (decided with the state, once a second); the
	 *  evening's level the emitters were last set to. */
	bool bEarshot = false, bLaneEve = false;
	float StateCheck = 0.f, OldSearch = 0.f;
	/** Seconds to the next set of the machines' pitch and volume (SoundStep apart, however fast the actor ticks). */
	float SoundClock = 0.f;
	/** The bulbs: the dusk fade 0..1, the breath's clock, seconds since the last scalar set, a chase's seconds left. */
	float GlowFade = 0.f, GlowPhase = 0.f, GlowClock = 0.f, GlowChase = 0.f;
	bool bChaseA = false, bGlowSteady = false;

	// the hero's go
	int32 HeroRide = INDEX_NONE;
	bool bHeroRan = false, bHeroBell = false, bHeroPumpTold = false;
	float HeroInput = 0.f;
	double BoatAngle = 0.0, BoatSpeed = 0.0, BoatPeak = 0.0;
	int32 BoatSwings = 0;
	bool bBoatBell = false;
	bool bWantOff = false;
	/** The seat's base he sits on (HeroSeat, or the old fair's), and whether his hands hold on to the ride now. */
	TWeakObjectPtr<USceneComponent> HeroBase;
	bool bHeroHolds = false;

	double ClockSeconds() const;
	bool CondOn(const FString& Cond) const;
	void UpdateState(bool bForce);
	/** The bulbs' glow, the rides' lamps and the warm lights after GlowFade; Dt real seconds; bSnap: at once (a build, far). */
	void StepGlow(float Dt, bool bSnap);
	/** A quick chase along the strings (a ride's bell), in the evening only. */
	void ChaseBulbs();
	void SetMusic(bool bPlay);
	/** The lane's emitters on (fading in, the evening's level once lit) or off. */
	void SetLaneSounds(bool bPlay);
	/** The chain swing's drive and chains: on while it turns within earshot, off (faded) when it stands or is out of it. */
	void SetMachines();
	/** Lets every loop but the organ's go (the fade in seconds; 0: at once). */
	void ReleaseSounds(float Fade);
	/** The closing firework begins (the show, the gathering, the organ's silence) or ends (the show told to stop). */
	void SetFireworks(bool bOn);
	/** Once a second while it lasts: the data's flag, the hero's stamp. */
	void StepFireworks(float Dt);
	/** Is the hero on the lane (the frame's box)? */
	bool HeroOnLane() const;
	ALyudFairRides* OldRides();
	int32 OldIndex(const FRide& R);
	void RegisterCarriers();
	void PoseRide(FRide& R, double Now, float Dt);
	/** The ride's operator on shift (town_places.json staff "ride_operator") does a manner for Secs, over whatever they
	 *  were doing: a wave as a go starts with the bell, a point at the gate when it is over (UPeopleLifeSubsystem::ReactManner). */
	void CueOperator(const FRide& R, FName Gesture, float Secs);
	/** A seat's place now: world cm on the seat's top, X the way the sitter faces (tilted with the chain or the boat). */
	bool SeatOf(const FRide& R, int32 Seat, FTransform& Out) const;
	bool RideStands(FRide& R, double Now);
	double RideStandLeft(FRide& R, double Now);
	double RideUntilStand(FRide& R, double Now);
	bool RideOpen(FRide& R);
	void Board(int32 Ride);
	void TickHero(double Now, float Dt);
	void EndGo(bool bWhole);
	void PlaceHeroSeat();
	/** His hands on the ride while he is aboard: round the chair's chains, on the boat's rails (pulling with W and S),
	 *  on the bar or the pole in front (the old fair's carousel and wheel); placed from the seat every frame. */
	void HoldOn(AHeroCharacter& H, const FRide& R);
	void LetGo(AHeroCharacter* H);
	/** The fare heard: coins on the tray, or the ticket torn at the gate (and given back). */
	void FareSound(const FRide& R) const;
	void Toast(const FString& Key, const TArray<FStringFormatArg>& Args = TArray<FStringFormatArg>()) const;
	AHeroCharacter* Hero() const;
};

/** Spawns the weekend fair in Lvl_Scene01 and hands the city things' "ride" acts over to it. */
UCLASS()
class LYUDMILOVSK_API ULyudFunfairSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	static ULyudFunfairSubsystem* Get(const UObject* WorldContext);
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	ALyudFunfair* Fair() const { return Actor.Get(); }

private:
	UPROPERTY(Transient) TObjectPtr<ALyudFunfair> Actor;
	FDelegateHandle OpenHandle;
	/** The fare a save owes the hero (HeroFareOwed): set only while the save writes its record "Funfair", given back on
	 *  loading it; the live game's pocket is never touched. */
	UPROPERTY(SaveGame) FName FareTicket;
	UPROPERTY(SaveGame) int32 FareRubles = 0;
	void OnCityOpen(FName Screen, int32 Thing);
};

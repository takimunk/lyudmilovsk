#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "World/LyudFrontEnd.h"
#include "LyudTransport.generated.h"

namespace LyudTransport { class FNetwork; class FStationLife; }
class ALyudCableway;
class ALyudCabin;
class ACharacter;
class SLyudTransitScreen;
class ULyudSaveGame;

/** A station as the maps and boards show it. */
USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FLyudTransitStation
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Transport") FName Id;
	/** transport.station.<id> in the strings. */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FString NameKey;
	/** The map's metres (X west, Y north). */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FVector2D MapAt = FVector2D::ZeroVector;
	/** Where it sits on the route diagram (grid units). */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FVector2D Schema = FVector2D::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") TArray<FName> Lines;
	/** The ground door of its lift and stair (world cm), where people go in. */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FVector Entrance = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FLyudTransitLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Transport") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FString NameKey;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Number = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FLinearColor Color = FLinearColor::White;
	/** Station indices, in order. */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") TArray<int32> Stations;
	/** The rope from the first station to the last, map metres (for the map). */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") TArray<FVector2D> Path;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Depot = -1;
};

USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FLyudTransitCabin
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Transport") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Number = 0;
	/** transport.cabin.<id> in the strings: the cabin's own name. */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FString NameKey;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Line = -1;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FVector2D MapAt = FVector2D::ZeroVector;
	/** depot, moving, dwelling, idle. */
	UPROPERTY(BlueprintReadOnly, Category = "Transport") FName State;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Riders = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 NextStation = -1;
	UPROPERTY(BlueprintReadOnly, Category = "Transport") int32 Destination = -1;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FLyudTransportEvent, FName, Event, int32, Cabin, int32, Station, int32, Who);

/**
 * The cable-car metro (docs/transport.md): seven stations, two lines, cabins that run when somebody needs them.
 * Starts by itself in a level that has the outdoor map (Lvl_Scene01): reads Content/Transport/network_built.json
 * (tools/transport.py made it from network.json and the terrain), builds the stations, pylons and ropes
 * (ALyudCableway) and the cabins (ALyudCabin), and runs the network (Private/Transport/CablewaySim.h).
 *
 * The player: at a station's call panel (E) the route diagram opens; pick where to go, a cabin is sent, the board
 * says how long to wait; walk in when its doors open, walk out at the stop. People of UPeopleLifeSubsystem ride
 * it too: their ride between the valley and the club's spur waits for a real cabin. The route board by the club's
 * exit (E) shows the diagram with the cabins live. lyud.Transport 0 turns it all off.
 */
UCLASS()
class LYUDMILOVSK_API ULyudTransportSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	ULyudTransportSubsystem();
	virtual ~ULyudTransportSubsystem() override;

	static ULyudTransportSubsystem* Get(const UObject* WorldContext);
	UFUNCTION(BlueprintPure, Category = "Transport", meta = (WorldContext = "WorldContext"))
	static ULyudTransportSubsystem* GetTransport(const UObject* WorldContext) { return Get(WorldContext); }

	UFUNCTION(BlueprintPure, Category = "Transport") bool IsRunning() const { return Net.IsValid(); }

	UFUNCTION(BlueprintCallable, Category = "Transport") TArray<FLyudTransitStation> GetStations() const;
	UFUNCTION(BlueprintCallable, Category = "Transport") TArray<FLyudTransitLine> GetLines() const;
	UFUNCTION(BlueprintCallable, Category = "Transport") TArray<FLyudTransitCabin> GetCabins() const;
	/** Where the cabins out on the lines are (map metres), into Out (reset): the map's dots, without GetCabins' names and states. */
	void CabinMapDots(TArray<FVector2D>& Out) const;
	UFUNCTION(BlueprintPure, Category = "Transport") int32 FindStation(FName Id) const;
	UFUNCTION(BlueprintCallable, Category = "Transport") FText StationName(int32 Station) const;

	/** The player asks for a trip from station From to To (the call panel, the diagram). False if there is no way. */
	UFUNCTION(BlueprintCallable, Category = "Transport") bool CallCabin(int32 From, int32 To);
	/** The diagram's pick was taken (SLyudTransitScreen::OnPick): the panel answers with a soft ding (a trip changed aboard:
	 *  a click), where the hand pressed it. */
	void CallHeard();
	/** Seconds till the next cabin of Line stops at Station (-1 none); bCalled: one is on its way (else: if called now). */
	UFUNCTION(BlueprintCallable, Category = "Transport") float WaitAt(int32 Station, int32 Line, bool& bCalled) const;
	/** The station the player stands at (its platform, lift or foot), -1 none. */
	UFUNCTION(BlueprintPure, Category = "Transport") int32 PlayerStation() const;
	/** The cabin the player is in, -1 none. */
	UFUNCTION(BlueprintPure, Category = "Transport") int32 PlayerCabin() const { return RidingCabin; }
	/** The player's trip: from, to (-1 none). */
	UFUNCTION(BlueprintPure, Category = "Transport") bool PlayerTrip(int32& From, int32& To) const;

	/** Opens the route diagram full screen; FromStation >= 0: the call panel of that station (pick where to go). Caption:
	 *  an optional line shown on the diagram's panel over the map (kiosk 5's wall diagram); it closes with the screen. */
	UFUNCTION(BlueprintCallable, Category = "Transport") void OpenDiagram(int32 FromStation = -1, const FText& Caption = FText::GetEmpty());
	UFUNCTION(BlueprintCallable, Category = "Transport") void CloseDiagram();
	UFUNCTION(BlueprintPure, Category = "Transport") bool IsDiagramOpen() const { return Screen.IsValid(); }

	/** Map metres <-> world cm (the outdoor map's frame). */
	FVector MapToWorld(float X, float Y, float Z) const;
	FVector2D WorldToMap(const FVector& P) const;

	/** People's rides (UPeopleLifeSubsystem): a person at world point From wants to get to the station nearest To.
	 *  True if a cabin will carry them (EndRide then comes from here); false: no network, they ride the old way. */
	bool BeginRide(int32 Person, const FVector& From, const FVector& To);
	/** Where to draw a rider now: false if not riding; bSeated in a cabin (Location is the seat), else waiting on a platform. */
	bool RiderPose(int32 Person, FVector& Location, float& Yaw, bool& bSeated) const;

	/** The town's "shown elsewhere" flag of person Pid (UPeopleLifeSubsystem::SetPresentedExternally), shared by the station
	 *  halls' bodies and the cabins' riders: counted, so one letting go doesn't uncover a body the other still shows (the
	 *  town would draw them a second time). Pid < 0: nothing. */
	void PresentPerson(int32 Pid, bool bShown);

	/** Launch, Arrive, Depart, Board, Alight, Done, Park. */
	UPROPERTY(BlueprintAssignable, Category = "Transport") FLyudTransportEvent OnTransportEvent;

	/** One line per cabin (Transport.Report). */
	UFUNCTION(BlueprintCallable, Category = "Transport") FString Report() const;
	/** Test helper: puts the player on From's platform and asks for To (Transport.Ride). */
	UFUNCTION(BlueprintCallable, Category = "Transport") bool TestRide(FName From, FName To);

	LyudTransport::FNetwork* GetNet() const { return Net.Get(); }
	/** The stations' day (docs/transport.md "Station life"): the riders of station_life.json, the halls' staff, the wind
	 *  stop; null without the file. */
	const LyudTransport::FStationLife* GetLife() const { return Life.Get(); }
	/** The hour the stations' day runs by (hours since its 00:00; the day turns at 4:00, so 0:15 is 24.25) and its weekday. */
	float LifeHour() const { return LifeClock; }
	int32 LifeWeekday() const { return LifeDayOfWeek; }
	ALyudCableway* GetCableway() const { return Cableway; }
	const TArray<TObjectPtr<ALyudCabin>>& GetCabinActors() const { return Cabins; }

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Net.IsValid(); }

	/** The player on one of a cabin's seats (E at a free seat; E, a step or Space to stand): AHeroCharacter::SitOn on
	 *  the cabin, so the hero sits and rides with its swing. */
	void SitDown(int32 Cabin, int32 K);
	void StandUp();
	UFUNCTION(BlueprintPure, Category = "Transport") bool IsSeated() const { return SeatedCabin >= 0; }

private:
	TPimplPtr<LyudTransport::FNetwork> Net;
	TPimplPtr<LyudTransport::FStationLife> Life;
	float LifeClock = 12.f;
	int32 LifeDayOfWeek = 0;
	int32 LifeDayIndex = -1;
	bool bFestivalWasOn = false;
	bool bWindWasStopped = false;
	float LifeSlow = 0.f;
	/** The line about the view from the player's cabin (line.transport.view_<from>_<to>), said a while after it leaves. */
	float ViewTimer = -1.f;
	FName ViewWhat;
	/** Lets go of the view's warmed line that was not said (and stops its timer). */
	void DropView();
	/** The station whose "next" line is loading for the player's standing cabin (-1: none); see WarmNextAnnouncement. */
	int32 WarmedNext = -1;
	void WarmNextAnnouncement();
	/** The station life's riders aboard cabins near the player: their bodies (network rider id -> body). */
	TMap<int32, TWeakObjectPtr<AActor>> LifeBodies;
	TSet<int32> LifeSeen;
	/** The riders whose body could not be made (no model): not spawned again each frame. */
	TSet<int32> LifeNoBody;
	/** PresentPerson's counts (person id -> bodies of the halls and the cabins showing them). */
	TMap<int32, int32> PresentCount;
	void StartLife();
	void StepLife(float DeltaTime);
	void DrawLifeRiders(const FVector& View, float DeltaTime);
	/** The words aboard the player's cabin (docs/transport.md "Cabin life"): one rider says a word now and then, another answers. */
	void TickCabinTalk(float DeltaTime);
	float CabinTalkTimer = 25.f;
	float ReplyIn = -1.f;
	TWeakObjectPtr<AActor> ReplyBody;
	bool bKidAtGlass = false;               // in the player's cabin, this frame
	TWeakObjectPtr<AActor> GlassKid;        // that child (the "kid" words are theirs)
	/** The book a rider reads (their Read clip's hands hold it: ANpcBody::SetPoseProps), found once. */
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> RiderBook;
	bool bRiderBookLooked = false;          // looked for once (a missing book isn't loaded again for every rider)
	UPROPERTY(Transient) TObjectPtr<ALyudCableway> Cableway;
	UPROPERTY(Transient) TArray<TObjectPtr<ALyudCabin>> Cabins;
	/** Seconds each cabin has gone undriven: far ones are moved a few times a second, not every frame. */
	TArray<float> CabinUndriven;
	/** The depot slot each cabin was last put in (-1: not parked there): a parked cabin is placed once, not every frame. */
	TArray<int32> CabinParked;
	/** Each line's supports along its loop (m, sorted; one per sheave train) and each cabin's place on it last frame: a
	 *  cabin near the view clacks over each it passes (LyudAudio::Places::SupportsCrossed). */
	TArray<TArray<float>> SupportTrains;
	TArray<float> CabinLastS;
	/** Seconds until the player's cabin's drive changes its level again (its slow wander). */
	float HumDriftIn = 0.f;
	/** Each cabin's door as last seen (-1 not yet) and the way it last moved (+1 opening, -1 shutting): its sound is played
	 *  as a leaf sets off, whoever moved it (an arrival, a hand at the door, the departure, a body in the doorway). */
	TArray<float> CabinDoorWas;
	TArray<int8> CabinDoorWay;
	/** The call panel the hand last pressed (E there), for the pick's ding; zero: none (the club's board, aboard). */
	FVector CallPanelAt = FVector::ZeroVector;
	TSharedPtr<SLyudTransitScreen> Screen;
	int32 ScreenStation = -1;
	int32 RidingCabin = -1;
	/** The player's capsule passes through the stations and pylons while their cabin moves (the cabin's walls keep them in;
	 *  a platform end or a wheel housing the cabin's body sweeps over would otherwise push them out through it). */
	bool bRiderIgnoresWay = false;
	void RiderIgnoresWay(bool bIgnore);
	/** The player's own body (the hero), remembered for while the player is another pawn (a bird). */
	TWeakObjectPtr<ACharacter> RiderBody;
	/** The body the cabins look for and carry: the player's pawn when it is a character; else the body they left to fly
	 *  as a bird (bAway: nobody plays it now, it has no movement of its own), null if there is none. */
	ACharacter* PlayerBody(bool& bAway);
	int32 SeatedCabin = -1, SeatedK = -1;
	int32 FreeSeatNear(int32 Cabin, const FVector& P) const;
	void KeepSeated();
	/** Person id -> rider index of their trip. */
	TMap<int32, int32> PeopleRides;
	// the platform's waiting spots of the town's riders, worked out once a frame by RiderPose (const: a cache)
	mutable uint64 WaitSpotsFrame = MAX_uint64;
	mutable TArray<int32> WaitOrder;
	mutable TMap<int32, int32> WaitSpotOf;
	mutable TMap<int64, uint32> WaitTaken;
	float PromptCooldown = 0.f;
	/** The prompt last pushed, by what it says (kind and its cabin/state/destination): its text is built and pushed only
	 * when that changes, and pushed again now and then (another prompt may have taken the line). */
	FIntVector PromptShown = FIntVector(-1, -1, -1);
	FText PromptText;
	FString PromptLang;
	float PromptRefresh = 0.f;

	bool Start(UWorld& World);
	/** A game saved aboard a cabin keeps the hero on the platform it stands at or goes to (the cabins are not saved). */
	void SaveRiderAshore(ULyudSaveGame* Save);
	void UpdatePlayer(float DeltaTime);
	void HandleEvents();
	void Announce(int32 Cabin, FName What, int32 Station);
	/** Moves the player aboard with their cabin from Before to After. */
	void Carry(const FTransform& Before, const FTransform& After, AActor* Cabin);
};

#pragma once

#include "CoreMinimal.h"
#include "LyudSave.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroReachComponent.h"
#include "Templates/PimplPtr.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "LyudCityThings.generated.h"

class AActor;
class ACameraActor;
class AHeroCharacter;
class ANpcBody;
class ANpcTalkDirector;
class APlayerController;
class UAudioComponent;
class USoundBase;
class SLyudCityBook;
class SLyudCityGame;
class SLyudCityProc;
class SLyudCityPage;
class USceneComponent;
struct FLyudCityLoad;
struct FLyudCityPartDef;
namespace LyudCity { class FModel; class FCups; struct FGameState; struct FPageTurn; struct FProcState; }

/** A club tournament as the town paper prints it (ULyudCityThings::GetCupNews): its name, venue and first round (keys, minutes
 *  from midnight) and, once it is over, the champion and the runner-up (name keys; empty: the hero) and how far the hero got
 *  (-1 not in it, 0..2 out in that round, 3 champion). Plain data, not for Blueprints. */
struct FLyudCupNews
{
	FString Title, Venue, Winner, RunnerUp;
	int32 StartMinute = 0;
	int32 HeroReached = -1;
	bool bOver = false;
};

/** A thing of the town's buildings as the townsfolk see it (ULyudCityThings::FindFreeThing, GetThingsOfPlot). */
USTRUCT(BlueprintType)
struct LYUDMILOVSK_API FCityThingRef
{
	GENERATED_BODY()

	/** "<plot>/<thing id>" (P-CAFE/chair_3): what ClaimThing and ReleaseThing take. */
	UPROPERTY(BlueprintReadOnly, Category = "City") FString Id;
	/** seat, bed, shelf, board, counter, machine, play, sport, craft, screen, take, door. */
	UPROPERTY(BlueprintReadOnly, Category = "City") FName Kind;
	UPROPERTY(BlueprintReadOnly, Category = "City") FString Plot;
	/** The point the thing is looked at by (its middle; a seat's cushion), world cm. */
	UPROPERTY(BlueprintReadOnly, Category = "City") FVector Location = FVector::ZeroVector;
	/** The way it faces (a seat: the way its sitter looks), Unreal degrees. */
	UPROPERTY(BlueprintReadOnly, Category = "City") float Yaw = 0.f;
	/** A seat's or bed's surface over its own floor, cm (0 for other kinds). */
	UPROPERTY(BlueprintReadOnly, Category = "City") float SeatHeightCm = 0.f;
	/** Somebody holds it now (a townsperson's claim, or the hero sits or lies on it). */
	UPROPERTY(BlueprintReadOnly, Category = "City") bool bHeld = false;
};

/** What a city act did, for a system that adds to it (ULyudMusic: the records, the jukeboxes, the radios; docs/music.md). */
struct FCityActInfo
{
	/** "<plot>/<thing id>", the act's id (a staff variant keeps its "@role"), the line key it shows (empty: none), the plot. */
	FString Thing, Act, Line, Plot;
	/** The thing's point, world cm. */
	FVector At = FVector::ZeroVector;
	/** Run from the console (from anywhere), not by the hero at the thing. */
	bool bFromConsole = false;
};

/**
 * Things to do inside the town's buildings (docs/city_interiors.md): sit on a chair, read at a shelf, look at a notice board,
 * buy at a counter, rest on a bed, play the piano, watch a film... Data: Content/City/interiors.json (tools/city/interiors.py),
 * the rules in the engine-free LyudCity::FModel (Private/City/CityThingsModel.h, checked by tools/citysim/run.sh).
 *
 * The file is read and parsed on a worker (things appear a moment after the level starts). Nothing is spawned per thing (the
 * furniture is part of the building meshes). A few times a second, and only while the hero is inside the box round all things,
 * the model picks the thing in view from a grid; a trace checks no wall is between. The prompt goes through
 * ULyudInventoryUI::SetPrompt (rebuilt only when the thing changes), E (polled, never consumed; not while the NPC talk has it)
 * runs the act: a page of text (SLyudCityPage, E turns it, walking away shuts it; lines may hold only by day, at night, on some
 * days), game minutes (a few minutes pass over half a second, longer stretches at once, with a fade when the act says so),
 * money, items, a shop (only while the staff is on shift; they greet the hero once a visit), sitting (AHeroCharacter::SitOn on
 * one pooled anchor), lying (the view from the pillow while the time passes), a screen show (a film's subtitles one after
 * another), a one-shot sound, quest events ("do"/act or the act's own; "visit"/plot at every use and on walking up to a
 * plot's things). Pages read, daily boards, per-day counts and uses are kept in the save ("CityThings").
 *
 * Lines may hold only on a holiday (ULyudFestivalSubsystem) or in some weather (ULyudWeatherSubsystem::GetSky); a thing of a
 * shut plot may say something of its own (the chairs on the tables); acts, lines and things may give stamps of collections
 * (films seen, records heard, kiosks visited: a note on the HUD, "3 of 12"), saved with the rest.
 *
 * The townsfolk (docs/city_interiors.md "API for townsfolk"): FindFreeThing, ClaimThing / ReleaseThing (a weak holder, let go
 * when it dies; the hero can't sit on a held seat), GetThingsOfPlot.
 *
 * Mini-games (docs/city_interiors.md "Mini-games"): an act with a "game" (darts, a cue shot, free throws: aim; table tennis,
 * badminton: rally; chess, draughts, dominoes: a duel of three moves against a named regular) opens a panel (SLyudCityGame, made
 * once and kept) instead of its page; the rules and the dice are the model's, the keys are polled (E; 1/2/3 for a duel) and
 * never consumed; walking off, standing up or any screen ends it without a result. The result line, a stamp (the regular
 * beaten), a prize and the act's minutes come at the end. Clock lines show the game's time ({time}); a thing with "switch" turns
 * the room's lamps on and off for the hero's visit (ULyudWindowLights::SwitchLampsNear).
 *
 * Sitting and lying (docs/city_interiors.md "Sitting and lying"): a seat is a real pose (AHeroCharacter::SitOn, the floor
 * traced and checked against the data, a free spot found to stand up to, the view held in a cone round the seat's facing); a
 * bed is the view from the pillow (the hero has no lying pose): a slow settle toward the room's window, and on a "sleep" bed an
 * hour chooser (A/D, E) that sleeps the clock on to it. Never stuck: a seat whose anchor went, a load while seated, a page
 * or the chooser open when he gets up: all let go.
 *
 * The reading view (docs/city_interiors.md "The reading page"): an act with "read" opens a text of the data's "texts" in
 * SLyudCityBook (made once, kept collapsed): E/D/right next, A/left back, Esc/W/S/Space close; the page each text was left on,
 * the texts read to the end and where are saved; game minutes pass per page; the last page gives the text's stamp.
 *
 * Staff talk (docs/city_interiors.md "Staff talk"): at a counter whose act has "topics" and whose staff is on shift, E opens a
 * chooser on the page (the staff member's name from the town's life as its title; "Buy..." first when the act sells; 1-9 or
 * A/D pick, E asks, Esc/W/S leave): the answer's lines one per E, then back to the chooser. Heard topics are saved; new ones
 * are marked. The rules are the model's (TalkReady, AskTopic); a topic's first hearing gives its stamp and the quest event
 * "ask"/<topic id>.
 *
 * Lifts and storey links (docs/city_interiors.md "Lifts and storey links"): a door thing with "floors" takes the hero to
 * another door thing (one stop: at once; more: a chooser on the page, A/D and E): a short fade, his capsule placed on a floor
 * found by a trace 0.6 m in front of the arrival door (other spots if it does not fit; none: he stays), facing away from it,
 * a few game seconds, the fade back. The plot round him is tracked again at once.
 *
 * Room tones (docs/city_interiors.md "Room tones"): the plot round the hero names a quiet loop and sparse one-shots in the
 * data. One pooled 2D audio component plays the loop (switched with a fade when the plot or its open state changes, stopped
 * on leaving); the one-shots go through ULyudSoundscapeSubsystem::PlayEffect on a timer. Checked at the pick rate only.
 *
 * Console: lyud.City.Go <thing id>, lyud.City.Things, lyud.City.Do <thing id>, lyud.City.Ask <thing id> [topic id] | list | reset, lyud.City.Tone, lyud.City.Things.Show 0|1, lyud.City.Weekday <mon..sun>,
 * lyud.City.Collections [grant|clear <set|*>], lyud.City.Game <thing id> | press [1-3] | win | quit | regulars,
 * lyud.City.Proc <thing id> | press [1-3] | quit,
 * lyud.City.Sit [thing id], lyud.City.Lie [thing id], lyud.City.Sleep <hour>, lyud.City.Read <text id> | next | prev | close |
 * list | all | clear.
 */
UCLASS()
class LYUDMILOVSK_API ULyudCityThings : public ULyudTownTickableSubsystem, public ILyudSaveable
{
	GENERATED_BODY()

public:
	ULyudCityThings();
	virtual ~ULyudCityThings() override;

	static ULyudCityThings* Get(const UObject* WorldContext);

	/** An act with "open" was used: another system shows its screen (Screen "books": ULyudBookScreen, the library's classics). */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOpenScreen, FName /*Screen*/, int32 /*Thing*/);
	FOpenScreen OnOpen;

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudCityThings, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return NumThings() > 0 || Loading.IsValid(); }

	virtual void OnGameSaving_Implementation() override;
	virtual void OnGameLoaded_Implementation() override;

	int32 NumThings() const;
	/** Runs a thing's act as if E was pressed at it (wherever the hero is); false for an unknown id. Logs what it did. */
	bool RunThingById(const FString& Id);
	/** Logs the count and the N things nearest the hero, with distances. */
	void LogNearest(int32 N) const;
	/** Runs the thing nearest the hero (developer mode). */
	bool RunNearest();
	/** Developer mode: today's limits start over. */
	void ResetDailyLimits();
	/**
	 * The cinema's newsreel (ULyudCinema, docs/cinema.md) ran before a session and held its show: bGoOn, the films ran out and the
	 * session's own show starts now; else he left and it is dropped.
	 */
	void ReleaseHeldShow(bool bGoOn);
	bool IsShowHeld() const { return bShowHeld; }

	/** Debug labels of the things within 15 m (lyud.City.Things.Show). */
	void SetShowLabels(bool bShow) { bShowLabels = bShow; }
	bool AreLabelsShown() const { return bShowLabels; }

	/** Developer mode (interiors.open_all_hours): every act runs whatever the hour, the day and the staff. */
	static bool bOpenAllHours;

	/** A plot whose things are not there now: never picked, no prompt (the street's barrel and cart on a cool day, the
	 *  subbotnik's bucket out of its morning: ULyudStreetLife, docs/street_life.md). Plot ids, not saved. */
	void SetPlotHidden(const FString& Plot, bool bHidden);
	bool IsPlotHidden(const FString& Plot) const { return HiddenPlots.Contains(Plot); }

	// --- collections

	/** Logs every collection ("films: 3 of 12"); with bPage also shows them on the page (closed by E or walking off). */
	void ShowCollections(bool bPage);
	/** Developer mode: "grant" or "clear" a set ("*": all), or "stamp" one piece ("set/piece"); false for an unknown verb or set
	 *  (or a stamp the hero has or the data lacks). */
	bool EditCollections(const FString& Verb, const FString& Set);
	/** Is every collection complete (the developer toggle's light)? */
	bool AreCollectionsComplete() const;
	/** A collection as the diary's «Коллекции» pages show it (docs/city_interiors.md "A complete set pays"). */
	struct FCollectionView
	{
		FText Title;
		/** The keepsake a complete set gives. */
		FText Reward;
		/** Its slots in the data's order: filled or empty. */
		TArray<bool> Slots;
		/** Beside each slot (docs/city_interiors.md "Piece names"): the piece's name once he has it, else its hint (its clue,
		 *  where to look, or which of how many it is). */
		TArray<FText> Labels;
		/** Every piece he has (a bonus piece too: the sky set's comet). */
		int32 Got = 0;
		/** The pieces the set needs to be whole (its bonus pieces left out), and how many of those he has: the page's
		 *  "n of m" (the sky set reads 14 of 14 without its comet). */
		int32 Needed = 0;
		int32 GotNeeded = 0;
		/** Whole: every needed piece (LyudCity::FModel::IsComplete), the bonus ones or not. */
		bool bComplete = false;
		bool bRewarded = false;
		/** Days left of a reward that makes a good free (0: none, or over). */
		int32 FreeDays = 0;
	};
	/** Every collection for the diary: the paid ones first, then the ones begun (the fullest first), then the rest. */
	void CollectionViews(TArray<FCollectionView>& Out) const;
	/** A line of the diary's «Прочитанное» / «Услышанное» pages: where (or which texts) and what was read or heard there. */
	struct FMemoryRow
	{
		FText Head;
		FText Body;
	};
	/** The diary's «Прочитанное»: per place the titles read to the end there (as ShowReadList), then the texts begun and left
	 *  with the page reached; how many read of how many. Allocates (asked when the diary is built, not every frame). */
	void ReadViews(TArray<FMemoryRow>& Out, int32& OutRead, int32& OutAll) const;
	/** The diary's «Услышанное»: the topics heard (as ShowHeardTopics), the talk of the town first, then by the place whose
	 *  counter tells them; how many heard of how many. Allocates (asked when the diary is built). */
	void HeardViews(TArray<FMemoryRow>& Out, int32& OutHeard, int32& OutAll) const;
	/** Is the hero on that stay today (docs/city_interiors.md "Stays": the sanatorium's voucher, the rental's beach set)? */
	bool IsOnStay(const FString& Id) const;
	/** Puts him on a stay for so many days from today (added to the days left; 0 ends it): the console's and developer mode's hire. */
	void StartStay(const FString& Id, int32 Days);
	/** The lines' weather word "clear" now: few clouds, dry, no fog. */
	bool IsClearNow() const;
	/** Gives what every newly complete collection pays, once (the keepsake's toast, the diary's note, the item or roubles). */
	void PayCollections();

	// --- mini-games

	/** Starts the game of a thing's act at once (console, developer mode: no hours, money or limit asked); false: no such
	 *  thing or its act has no game. */
	bool StartGameAt(const FString& ThingId);
	/** Developer mode: the game of the type ("aim", "rally", "duel") on the thing nearest the hero. */
	bool StartNearestGame(const FString& Type);
	/** A key of the game being played: E (Choice -1) or a duel's move 0..2 (console: lyud.City.Game press). */
	void PressGame(int32 Choice);
	/** Developer mode: the game being played is won at once. */
	void WinGame();
	/** Ends the game being played without a result. */
	void QuitGame();
	bool IsPlayingGame() const;
	/** Logs the regulars (name, style, games, where); with bPage also on the page. */
	void ShowRegulars(bool bPage);
	/** The pages of a text with "gen": "regulars:<plot>" (the regulars found at that plot) in the current language; false
	 *  when none is. */
	bool RegularsPages(const FString& Gen, TArray<FText>& Out) const;

	// --- procedures (docs/sanatorium_procedures.md): an act with a "proc" is played as a short hands-on scene first

	/** Starts the procedure of a thing's act at once (console, developer mode: its "when" and the stay are not asked); false: no
	 *  such thing or its act has no procedure. */
	bool StartProcAt(const FString& ThingId);
	/** Developer mode: the procedure on the thing nearest the hero. */
	bool StartNearestProc();
	/** A key of the procedure: E (Choice -1: a press; console lyud.City.Proc press) or a pick's 0..2. */
	void PressProc(int32 Choice);
	/** Ends the procedure without a result (nothing marked, the act not run). */
	void QuitProc();
	bool IsInProc() const;

	// --- sitting, lying, sleeping

	/** Seats the hero on a thing (bLie: lies on it; a "sleep" bed's act opens the hour chooser), wherever he is; empty Id: the
	 *  nearest free seat (bed) to him. Stands him up first when seated. False: no such thing, not a seat (bed), or held. */
	bool SitOnThing(const FString& Id, bool bLie);
	/** Lying on a bed: sleeps until Hour (0..23) at once (the chooser's E); false when not lying on a bed of ours. */
	bool SleepUntil(int32 Hour);
	bool IsSittingOnThing() const { return SeatedOn >= 0; }
	/** The thing the hero sits on now (its id), "" none (docs/friends.md: the tea at a host's table). */
	FString SeatedThingId() const;
	bool IsLyingOnThing() const { return LyingOn >= 0; }
	bool IsChoosingSleep() const { return SleepHour >= 0; }

	// --- the reading view

	/** Opens a text of the data by id wherever the hero is (developer mode, console); false: no such text. */
	bool OpenText(const FString& TextId);
	/** Runs the nearest thing whose act reads (developer mode). */
	bool OpenNearestText();
	/** Turns the open text's page (+1 next, -1 back; past the last page: closed). */
	void TurnBook(int32 Delta);
	void CloseBook();
	bool IsReading() const { return BookText >= 0; }
	/** Logs the texts read (with where); with bPage also shows them on the page. */
	void ShowReadList(bool bPage);
	/** Developer mode: every text read (their stamps given) or none (and the pages left on forgotten). */
	void SetAllRead(bool bRead);
	bool AreAllRead() const;

	// --- the staff talk

	/** Opens the talk at a thing wherever the hero is (console; nobody on shift needed), or asks one topic of it at once
	 *  (TopicId not empty: its answer on the page); false: no such thing, no topics there, or no such topic offered now. */
	bool AskAt(const FString& ThingId, const FString& TopicId);
	/** Developer mode: the talk at the nearest thing with topics. */
	bool AskNearest();
	/** Logs the topics heard ("12 of 93" and each id); with bPage also the count on the page. */
	void ShowHeardTopics(bool bPage);
	/** Developer mode: every topic unheard (new) again. */
	void ForgetTopics();
	bool IsTalking() const { return TalkThing >= 0; }

	// --- lifts and storey links

	/** Takes the hero to a thing as if he came out of it by a lift (console, developer mode; any thing: in front of it, facing
	 *  away); false: no such thing or no spot fits there. */
	bool GoToThing(const FString& ThingId);
	/** Developer mode: uses the nearest lift door (its chooser, or at once). */
	bool UseNearestLift();
	/** Developer mode: opens or shuts the nearest window that opens (docs/city_interiors.md "Windows that open"). */
	bool ToggleNearestWindow();
	bool IsUsingLift() const { return LiftDest >= 0 || LiftThing >= 0; }
	/** Has one of our modes the keys (a page, a show, a game, a text, the talk's chooser, a lift, lying, the sleep chooser)? The
	 *  NPC talk should step aside meanwhile (docs/city_interiors.md "Open points for other threads"); seated alone is not one. */
	bool HasModeUp() const;
	/** A thing is in view with its prompt up (others who use E, the park's benches, step aside). */
	bool HasThingInView() const { return Picked >= 0; }

	// --- moving parts (docs/city_interiors.md "Doors, drawers and sashes that move"; ULyudCityParts places and moves them)

	/** Goes up each time the data is taken (interiors.json read): ULyudCityParts asks GetParts again. */
	int32 PartsVersion() const { return PartsDataVersion; }
	/** Every moving part of every thing (a wardrobe's leaves, a cupboard's door, a window's sash, a drawer), appended to Out.
	 *  A pass over all things: once per PartsVersion. */
	void GetParts(TArray<FLyudCityPartDef>& Out) const;
	/** Is the thing open now: a window opened on this visit (FModel::IsWindowOpen; shut behind him as he leaves the plot), or
	 *  the thing whose page is up (a wardrobe, a cupboard, a drawer: open while what is inside is read). Not saved. */
	bool IsThingOpen(int32 Thing) const;

	// --- room tones

	/** "tone cafe_room (loop rest_room, 0.30) at P-CAFE" or "silence": logs and returns it. */
	FString ReportTone() const;

	// --- API for townsfolk (docs/city_interiors.md): the people's life asks for seats and things to use

	/** The nearest thing of Kind (None: any) within RadiusCm of Near, on about Near's floor (2.5 m), that nobody holds and the
	 *  hero is not on; false none. Reads the model's 4 m grid round Near only. */
	bool FindFreeThing(FName Kind, const FVector& Near, float RadiusCm, FCityThingRef& Out) const;
	/** Who takes the thing (a townsperson sits down): true when it was free or already theirs. Never one the hero sits or lies
	 *  on. The hold goes when Who is destroyed (checked a few times a second) or calls ReleaseThing. */
	bool ClaimThing(const FString& Id, const UObject* Who);
	/** Who lets the thing go (nothing when somebody else holds it). */
	void ReleaseThing(const FString& Id, const UObject* Who);
	/** The things of a plot of Kind (None: all), appended to Out. A table built at load: no pass over the town. */
	void GetThingsOfPlot(const FString& PlotId, FName Kind, TArray<FCityThingRef>& Out) const;

	// --- the clubs' weekly tournaments (docs/city_interiors.md "Tournaments", Private/City/CityCupsModel.h)

	/** The tournaments played on a day (since the game began): over ones with their results, else today's to come. */
	void GetCupNews(int32 Since, TArray<FLyudCupNews>& Out) const;
	/** The bracket boards' pages ("gen": "cup:<id>") in the current language; false when there is no such cup. */
	bool CupPages(const FString& Gen, TArray<FText>& Out) const;
	/** The hero read a bracket board to its end: his name on the sheet (a note when it is new). */
	void CupSheetRead(const FString& Gen);
	/** Developer mode and the console: the hero signs up for every tournament's next day; each bracket to the log. */
	void CupSignAll();
	FString CupReport() const;
	// --- for systems that add to the acts (docs/music.md)

	/** Asked after an act ran (not for a refused act or a shut plot's words), before its page shows: may replace the line the
	 *  page shows (true + Line set; an empty Line shows no page). One listener (ULyudMusic), bound with a weak object. */
	DECLARE_DELEGATE_RetVal_TwoParams(bool, FActHook, const FCityActInfo& /*Info*/, FText& /*Line*/);
	FActHook ActHook;
	/** Asked before an act's minutes pass: true for an act that is only a switch for its listener (a radio turned on or off:
	 *  the clock does not move 10 minutes at every press). The act id with its "@role". One listener (ULyudMusic). */
	DECLARE_DELEGATE_RetVal_OneParam(bool, FActInstant, const FString& /*Act*/);
	FActInstant ActInstant;
	/** More listeners asked after ActHook (when it didn't take the act): the instruments' sheet music (docs/instruments.md). */
	void AddActHook(FActHook Hook) { MoreActHooks.Add(MoveTemp(Hook)); }
	void RemoveActHooks(const void* Object) { MoreActHooks.RemoveAll([Object](const FActHook& H) { return H.IsBoundToObject(Object); }); }
	/** Every thing whose act Match accepts (the act id with its "@role"), appended to Out. A pass over all things: call once. */
	void GetThingsByAct(TFunctionRef<bool(const FString& Act)> Match, TArray<FCityThingRef>& Out) const;
	/** The act id of a thing ("<plot>/<thing id>"); empty when unknown. */
	FString ActOfThing(const FString& Id) const;
	/** The id of a thing by its index ("<plot>/<thing id>": what OnOpen hands over); empty when out of range. */
	FString ThingId(int32 Thing) const;
	/** A thing's point in the world (cm; what the look picks it by) by its id; false for an unknown id or while the data is
	 *  being read (the engine runs, lyud.Run.Interact, aim at it). */
	bool FindThingLocation(const FString& Id, FVector& OutAt) const;
	/** The id of the thing in view with its prompt up now (empty: none). */
	FString ThingInViewId() const { return Picked >= 0 ? ThingId(Picked) : FString(); }
	/** Has the hero this stamp of a collection ("cups/cog_chess")? (docs/hero_room.md: the cups on his shelf.) */
	bool HasStamp(const FString& Stamp) const;
	/** Gives a stamp of a collection ("records/day_1") as an act's line would (the HUD note when it is new); false when it is
	 *  not a piece of the data's collections or the hero has it. */
	bool GiveStamp(const FString& Stamp);
	/** Sets or clears a flag the data's "flag" conditions ask about (lines, topics, acts: docs/city_interiors.md "Flags"; the
	 *  cruise's "cruise_boarding", "cruise_ev_dinner1"...). Not saved: whoever owns a flag sets it again after a load. False
	 *  while the data is not read yet (set it again later). */
	bool SetFlag(FName Flag, bool bOn);
	bool HasFlag(FName Flag) const;
	/** The minutes an act with "until": "<Name>" lasts from now (the cruise's "cruise_event": to the next event of the
	 *  programme); 0: no such wait now, the act's own minutes pass. False while the data is not read yet. */
	bool SetWaitMinutes(FName Name, int32 Minutes);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

	/** The model's state as a flat map ("CityThings"): counts, pages, uses, plots visited. */
	UPROPERTY(SaveGame) TMap<FString, FString> Saved;

	/** Saved while a paid bed's hour chooser was up, or a paid mini-game stood with nothing played yet: the price and the act
	 *  whose money and day's use the load gives back (it does not bring the chooser or the game back). 0: nothing. */
	UPROPERTY(SaveGame) int32 SavedSleepPaid = 0;
	UPROPERTY(SaveGame) int32 SavedSleepPaidAct = -1;
	UPROPERTY(SaveGame) int32 SavedGamePaid = 0;
	UPROPERTY(SaveGame) int32 SavedGamePaidAct = -1;
	/** Saved during a cinema session's newsreel (the feature still held): the ticket and its act, given back by the load (which
	 *  brings back neither the newsreel nor the feature). */
	UPROPERTY(SaveGame) int32 SavedShowPaid = 0;
	UPROPERTY(SaveGame) int32 SavedShowPaidAct = -1;
	/** The same, taken from a load: given back on the first tick with the model and the hero there. */
	int32 LoadedSleepPaid = 0;
	int32 LoadedSleepPaidAct = -1;
	int32 LoadedGamePaid = 0;
	int32 LoadedGamePaidAct = -1;
	int32 LoadedShowPaid = 0;
	int32 LoadedShowPaidAct = -1;

	TArray<FActHook> MoreActHooks;

private:
	void StartLoad();
	/** The worker has parsed the file: the model takes it, the saved state (if a load came first) is applied. */
	void AdoptLoaded();
	void ApplySaved();
	void StartOver();
	/** Re-picks the thing in view (a few times a second). */
	int32 PickInView(const AHeroCharacter* Hero, const APlayerController* PC) const;
	/** The plot round the hero (a few times a second): a "visit" when it changes. */
	void TrackPlot(const AHeroCharacter* Hero);
	void SetPrompted(int32 Thing);
	void Run(int32 Thing, bool bFromConsole, bool bFromSeat = false);
	void ShowPage(const FText& Title, const FText& Body, bool bMore);
	void ClosePage();
	/** Holds the screen (ULyudInventoryUI::SetExternalScreen) while a page, a show, a game, a book, a talk or a chooser of ours is up. */
	void SyncScreenHold();
	void Refuse(const FText& Why);
	bool Sit(int32 Thing, AHeroCharacter* Hero, bool bLie);
	/** Game minutes pass: a few (the people's life steps through them) over the next frames, more at once (it resettles). */
	void JumpMinutes(int32 Minutes, bool bBlockMove);
	void TickJump(float DeltaTime);
	void UnblockMove();
	void BeginLie(int32 Thing, bool bFade, bool bTimePasses);
	void ShowLieView(bool bCut);
	void EndLie(bool bStandUp);
	void TickLie(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	void StartShow(int32 Thing, const FText& Title, const FText& Line, int32 Minutes, bool bSeated);
	void NextShowPart();
	void EndShow();
	void TickShow(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	/** The staff of a counter say hello once a visit (town talk, "counter_hello"). */
	void Greet(int32 Thing);
	/** The hero's right hand goes out to the thing he used and back (UHeroReachComponent::TouchToward): a switch pressed with
	 *  the fingers, a latch, a tap, a door or a drawer taken, fingertips along a board's names or on a glass, a bust's nose rubbed
	 *  a little longer; only when it is within an arm of him and the hand is free. */
	void TouchThing(int32 Thing);
	void DrawLabels() const;
	FVector ThingLocation(int32 Thing) const;
	/** "+N roubles" for a small job's pay (city.job.paid), counted into his hand: the boss on shift at Thing (the act's
	 *  needs_staff, drawn within 2.6 m) puts a hand out toward him, his hand goes to meet it, the coins are heard. */
	void AnnouncePay(int32 Rubles, int32 Thing = -1);
	/** A small job's pay and new stamps, told once the shift's minutes have passed (after a fade's jump, when the act fades:
	 *  they were told at the first E, the shift still to come, over the black); the same for what a free act with minutes
	 *  gives (its items, stamps and quest event) and for a cinema session's stamps and event, held behind its newsreel. The
	 *  money and the items are given only then: a save in the middle has none of them (the model holds the use and the
	 *  stamps, HoldRun, and a load takes those back). Dropped on a load. */
	int32 PendingPay = 0;
	int32 PendingPayThing = -1;
	TArray<FString> PendingStamps;
	TArray<TPair<FName, int32>> PendingGive;
	TArray<TPair<FName, FString>> PendingEvents;
	void TellPendingPay();
	/** A note on the HUD for every stamp got for the first time ("Films at «Рассвет»: 3 of 12"). */
	void AnnounceStamps(const TArray<FString>& Stamps);
	/** A save was loaded: its complete sets are looked over at the next tick (a set completed before rewards existed pays then). */
	bool bPayCollections = false;
	/** A save was loaded: a once topic heard while its quest lagged at the stage it moves is unheard at the next tick
	 *  (FModel::UnhearStuckOnceTopics). */
	bool bUnhearStuckTopics = false;
	void FillRef(int32 Thing, FCityThingRef& Out) const;
	/** The holds of townsfolk whose holder is gone are let go (a few times a second). */
	void DropDeadHolds();
	/** A line's words: the key's text with {time} filled in (the wall clocks). */
	FText LineText(const FString& Key) const;
	/** A thing with "switch": the lamps of its room on or off for the hero's visit (all back when he leaves the plot). */
	void FlipSwitch(int32 Thing);
	/** A window that opens (its act's "window"): open or shut it, the open air in the room follows (ApplyOpenAir). */
	void ToggleWindow(int32 Thing);
	/** The soundscape hears the widest open window of this visit (ULyudSoundscapeSubsystem::SetOpenAir). */
	void ApplyOpenAir();
	/** A short word on the prompt line for a moment (the switch's "lights on"), like a refusal but not one. */
	void Note(const FText& What);

	// --- mini-games
	void BeginGame(int32 Thing, int32 Minutes, bool bSeated, int32 GameAct = -1);
	void TickGame(AHeroCharacter* Hero, APlayerController* PC, bool bTalk, float DeltaTime);
	void HoldGameBat(AHeroCharacter* Hero, float DeltaTime);
	/** The panel's texts (only when a beat, a round or the score changed) and its bar (every frame). */
	void UpdateGamePanel(bool bTexts);
	/** The game is over: the result page, the stamp, the prize, the minutes. */
	void FinishGame();
	/** The panel away and the state cleared (bFinished false: walked off, no result). */
	void EndGame(bool bFinished);

	// --- procedures
	/** The scene of Thing's procedure (Model->ProcNow gave it): seated or laid down when the act sits or lies and he is at it,
	 *  the guests at the same procedure found, the panel up. */
	void BeginProcedure(int32 Thing);
	void TickProcedure(AHeroCharacter* Hero, APlayerController* PC, bool bTalk, float DeltaTime);
	/** The panel's texts (on a beat) and its gauge (every frame). */
	void UpdateProcPanel(bool bTexts, bool bHeld);
	/** The scene is over: the result line and the numbers, then the act runs as usual (Run with bRunAfterProc). */
	void FinishProcedure();
	/** The panel away, the dark of a cut lifted, the state cleared (bFinished false: walked off; up from the bed too). */
	void EndProcedure(bool bFinished);
	/** Who else is at the procedure now: the sanatorium's guests (home P-SANATORIUM/...) within a few metres of Thing. */
	void FindProcCompanions(int32 Thing, TArray<TPair<FString, FString>>& Out) const;
	/** A procedure line's text: "{0}".. from the args ("@key" args are text keys). */
	FText ProcLineText(const FString& Key, const TArray<FString>& Args) const;

	// --- sitting and lying
	/** Where the hero stands up to from a seat, in its frame (cm): in front, beside, behind, the first spot his capsule fits on
	 *  about the seat's floor; in front when none does. */
	FVector StandOffsetFor(const FTransform& Frame, double FloorZ, const AHeroCharacter* Hero, bool bLie) const;
	/** The seated hero's view kept within Half degrees of Yaw (APlayerCameraManager's yaw limits), and let go. */
	void SetLookCone(APlayerController* PC, float Yaw, float Half);
	void ClearLookCone();
	/** He is off the seat but the seat never let him go (its anchor went): walking and colliding again. */
	void RecoverFromSeat(AHeroCharacter* Hero);
	/** The seat's own keys while a text or the chooser is up (moves and Space are the view's; they stand him up otherwise). */
	void HookSeatKeys(AHeroCharacter* Hero);
	void UnhookSeatKeys();
	/** The nearest seat (bLie: bed) to the hero that nobody holds; -1 none. Developer mode: one pass over the things. */
	int32 NearestSeat(bool bLie) const;
	/** Everything the hero was in the middle of (a text, the chooser, a game, a show, lying, a seat of ours) let go: a load. */
	void ResetHeroState();

	// --- sleep: the hour chooser on the page while he lies on a "sleep" bed
	void BeginSleepChoice(int32 Thing, int32 Act, const FString& LineKey, const FText& Title);
	void ShowSleepChoice();
	void TickSleepChoice(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	/** bSleep: the fade and the clock on to the hour, then up; else he gets up at once. */
	void EndSleepChoice(bool bSleep);

	// --- the staff talk: a chooser on the page, then an answer's lines one per E
	/** Opens the chooser at Thing with Topics (model indexes) under the act's line Opener; Shop: the act's shop to offer
	 *  first (empty: none). bAnywhere: the console (walking off does not shut it). */
	void BeginTalk(int32 Thing, const TArray<int32>& Topics, const FText& Title, const FText& Opener, const FString& Shop, const FString& ShopTitle,
		bool bAnywhere);
	void ShowTalk();
	/** Asks the entry (0-based: the shop first when there is one). */
	void ChooseTalk(int32 Entry);
	void ShowTalkAnswer();
	void TickTalk(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	void EndTalk();
	/** The name of the staff member on shift nearest Thing (its talk role), else the generic "behind the counter". */
	FText TalkSpeaker(int32 Thing) const;
	/** A shop's goods the item table knows, in the inventory screen; false: nothing to sell. */
	bool OpenShopOf(const FString& Shop, const FString& TitleKey);

	// --- lifts: the chooser (several stops), then the fade, the move and the fade back
	void BeginLiftChoice(int32 Thing);
	void ShowLiftChoice();
	void TickLiftChoice(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	void EndLiftChoice();
	/** Starts the trip to Dest: the spot is found first (false: none fits, he stays); the fade, then TickLift moves him. */
	bool BeginLift(int32 Dest);
	void TickLift(AHeroCharacter* Hero, APlayerController* PC);
	/** The trip over (or let go: a load, the level ending): the moves back, the screen back if it was still black. */
	void EndLift();
	/** A spot in front of Dest his capsule fits on, on a believable floor (the capsule's middle, world cm); false none. */
	bool FindLiftSpot(int32 Dest, const AHeroCharacter* Hero, FVector& OutMiddle, float& OutYaw) const;

	// --- room tones
	/** At the pick rate: which tone the plot round the hero has now (switches the loop), and the one-shots' timer. */
	void TickTone(const AHeroCharacter* Hero, float DeltaTime);
	void SetTone(int32 Tone);
	/** The loop's level: the tone's volume x the master and ambience volumes, quieter the more the listener is outdoors. */
	float ToneLevel(float Volume) const;

	// --- the reading view
	void OpenBook(int32 Text, int32 Thing, bool bSeated);
	void ShowBookPage();
	/** After a turn (or the opening): the stamps, and "read to the end" with the quest event "read"/<text id>. */
	void BookTurned(const LyudCity::FPageTurn& Turn);
	void TickBook(AHeroCharacter* Hero, APlayerController* PC, bool bTalk);
	/** "Read — 2 of 6" and per place the titles read there (Read list); empty when there are no texts. */
	FString ReadListBody() const;
	/** A plot's name for the player (its city.plot.<id>.name, else its teleport name, else the id). */
	FString PlotName(const FString& Plot) const;

	TPimplPtr<LyudCity::FModel> Model;
	/** SetPlotHidden: the plots whose things are away now. */
	TSet<FString> HiddenPlots;
	/** The tournaments (City/tournaments.json, read once the model is in) and the cup match being played (Cup < 0: a casual
	 *  game). */
	TPimplPtr<LyudCity::FCups> Cups;
	void LoadCups();
	int32 CupMatchCup = -1;
	int32 CupMatchRound = -1;
	int64 CupMatchDay = -1;
	/** The worker's parse while it is under way. */
	TSharedPtr<FLyudCityLoad, ESPMode::ThreadSafe> Loading;

	/** The thing whose prompt shows (-1 none) and the act it offers (its closed act while its plot is shut), and the one picked
	 *  last (re-picked every PickEvery seconds). */
	int32 Prompted = -1;
	int32 PromptedAct = -1;
	/** The language the prompt line was last written in (a switch writes it again). */
	FString PromptedLang;
	/** The languages the game, procedure and book pages were last written in. */
	FString GameLang;
	FString ProcLang;
	FString BookLang;
	int32 Picked = -1;
	float PickClock = 0.f;
	/** Past the town box: nothing is picked until the hero comes back. */
	bool bOutside = true;
	/** "Not now" on the prompt line until then (world seconds). */
	double RefusedUntil = 0.0;
	/** The NPC talk: while it is engaged, E is its own. */
	TWeakObjectPtr<ANpcTalkDirector> TalkDirector;

	/** A thing of the plot the hero is in (-1 none), and the plot whose staff have said hello this visit. */
	int32 PlotThing = -1;
	FName GreetedPlot;

	/** The page shown: its thing, lines left to show this time ("E — next"), where the hero stood. */
	TSharedPtr<SLyudCityPage> Page;
	int32 PageThing = -1;
	/** PartsVersion: up by one at every AdoptLoaded. */
	int32 PartsDataVersion = 0;
	/** The page up is PageThing's own act (false: a shut plot's words), so its leaves open (IsThingOpen). */
	bool bPageOpensThing = false;
	int32 PageLeft = 0;
	FVector PageFrom = FVector::ZeroVector;
	FText PageTitle;
	/** The frame the page (or a show, or lying down) began: its own E must not end it. */
	uint64 PageFrame = 0;

	/** A fade around a jump of the clock: >0 minutes still to jump once the screen is black. */
	int32 FadeMinutes = 0;
	double FadeAt = 0.0;
	bool bFadingIn = false;

	/** Game seconds still to pass over the next frames, and how fast (game seconds a real second). */
	double JumpLeft = 0.0;
	double JumpRate = 0.0;
	/** The hero's moves are held while a few minutes pass (by this controller). */
	TWeakObjectPtr<APlayerController> MoveBlockedBy;

	/** The pooled anchor the hero sits on (one actor at the world origin; the seat's frame is given in world terms). */
	UPROPERTY(Transient) TObjectPtr<AActor> SeatAnchor;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> SeatRoot;
	int32 SeatedOn = -1;
	/** The seat he is on gives softly (a bed, a sofa, an armchair: cloth) or is wood: its sound as he gets up again. */
	bool bSeatSoft = false;
	/** The screen a hero seated on SeatedOn may watch from there (-1 none). */
	int32 SeatScreen = -1;

	/** Lying on a bed: the view from the pillow (a pooled camera), the bed, when he gets up by himself (0: on a key). */
	UPROPERTY(Transient) TObjectPtr<ACameraActor> LieCamera;
	int32 LyingOn = -1;
	double LieUntil = 0.0;
	bool bLieAutoStand = false;
	bool bHeroHiddenForLie = false;
	/** The hero hidden for the pillow's view (shown again even when the controller has another pawn by then: a bird). */
	TWeakObjectPtr<AHeroCharacter> LieHiddenHero;
	FVector LieEye = FVector::ZeroVector;
	float LieYaw = 0.f;

	/** A screen show: its subtitles, the one shown (-1 none), when the next comes, the game minutes it lasts. */
	TArray<FText> ShowParts;
	int32 ShowAt = -1;
	double ShowNext = 0.0;
	int32 ShowMinutes = 0;
	int32 ShowThing = -1;
	FText ShowTitle;
	bool bShowSeated = false;
	// a session's show waiting for the cinema's newsreel (ReleaseHeldShow)
	bool bShowHeld = false;
	// SyncScreenHold: ours is the external screen
	bool bScreenHeld = false;
	int32 HeldThing = -1;
	FText HeldTitle;
	FText HeldLine;
	int32 HeldMinutes = 0;
	bool bHeldSeated = false;
	/** The held session's ticket and act (a save during the newsreel gives them back on load). */
	int32 HeldPaid = 0;
	int32 HeldPaidAct = -1;

	bool bShowLabels = false;
	float LabelClock = 0.f;

	/** The townsfolk's holds: thing -> the holder (weak) and its key in the model. */
	struct FHold
	{
		TWeakObjectPtr<const UObject> Who;
		uint64 Key = 0;
	};
	TMap<int32, FHold> Holds;

	/** The game being played (Def < 0: none; made once and reused), its panel (made once, kept collapsed between games), the act's
	 *  minutes that pass at its end, where the hero stood, whether he sat down for it, the frame it began (its own E must not
	 *  count), the beat and round the panel shows. */
	TPimplPtr<LyudCity::FGameState> Playing;
	TSharedPtr<SLyudCityGame> GamePanel;
	bool bGamePanelAdded = false;
	int32 GameMinutes = 0;
	FVector GameFrom = FVector::ZeroVector;
	bool bGameSeated = false;
	uint64 GameFrame = 0;
	/** What the game on screen cost and the act that took it: given back when it is left before a single throw (EndGame). */
	int32 GamePaid = 0;
	int32 GamePaidAct = -1;
	/** The game's act's quest event ("do" and its target): told when the game is played out, not at the first E. */
	FName GameDoEvent;
	FString GameDoTarget;
	int32 GameBeatShown = -1;
	/** A duel: the opponent's look is on the panel (their pause to think is over); turns lost in a row; the moves' cycle is
	 *  shown (the first games of an act, or once two turns in a row are lost). */
	bool bGameTellUp = false;
	int32 GameLostRun = 0;
	bool bGameCycle = false;
	/** The opponent has been beaten before (their win stamp is there): which of the rematch greetings they say (0: none). */
	int32 GameRematch = 0;
	FText GameTitle;
	FText GameOpponent;
	/** A table-tennis rally: the right hand keeps a bat's grip (the override hold, ours, set every tick of the game, let go in
	 *  EndGame); the stroke of the last hit has this long left (s); the pose, made once. */
	bool bGameBat = false;
	float GameStroke = 0.f;
	FHeroHoldPose GameBatPose;
	/** The procedure being played (Def < 0: none; made once), its panel (made once, collapsed between scenes), where the hero
	 *  stood, whether he sat or lay for it, the frame it began, the beat the panel shows, a cut's dark is down; and for the act's
	 *  run after it: the flag Run reads (no procedure asked again, no talk chooser), the result's words on top of the act's line,
	 *  the minutes the cuts already let pass. */
	TPimplPtr<LyudCity::FProcState> Proc;
	TSharedPtr<SLyudCityProc> ProcPanel;
	bool bProcPanelAdded = false;
	FVector ProcFrom = FVector::ZeroVector;
	bool bProcSeated = false;
	bool bProcLying = false;
	uint64 ProcFrame = 0;
	int32 ProcBeatShown = -1;
	bool bProcDark = false;
	FText ProcTitle;
	bool bRunAfterProc = false;
	FText ProcResult;
	int32 ProcCutMinutes = 0;
	/** Plots whose lamps the hero switched (cleared when he walks into another plot). */
	FName SwitchedPlot;

	/** The seated view's yaw limits are ours (set by this controller) until let go. */
	TWeakObjectPtr<APlayerController> ConeBy;
	/** Sitting down the view turns onto the seat's facing over SitViewSeconds (eased), not in one frame; the seat's look cone
	 *  is set once it is there (set at once, it clamped the view to its edge in one frame). SitViewT < 0: no turn going on. */
	void TickSitView(const AHeroCharacter* Hero, float DeltaTime);
	TWeakObjectPtr<APlayerController> SitViewPC;
	FRotator SitViewFrom = FRotator::ZeroRotator;
	FRotator SitViewTo = FRotator::ZeroRotator;
	float SitViewT = -1.f;
	float SitConeHalf = 0.f;
	/** The seat's keys are ours (HookSeatKeys) on this hero. They never change the hero's hooks from inside a hook: they ask,
	 *  and the tick stands him up (bStandAsked) or shuts the text (bCloseBookAsked). */
	TWeakObjectPtr<AHeroCharacter> HookedHero;
	bool bStandAsked = false;
	bool bCloseBookAsked = false;

	/** The sleep chooser: the hour chosen (-1: no chooser), the bed, the line shown on waking, the act's title; bSleeping: E
	 *  was pressed and the fade, the clock and getting up are under way. */
	int32 SleepHour = -1;
	int32 SleepThing = -1;
	FString SleepLine;
	FText SleepTitle;
	/** The language the hour chooser was written in (a switch in the menu while it is up writes it again). */
	FString SleepChoiceLang;
	bool bSleeping = false;
	/** A paid bed's act and the roubles it took (Run), given back with its day's use when the chooser is left without sleep. */
	int32 SleepPaidAct = -1;
	int32 SleepPaid = 0;
	/** The same pair from the hour's confirmation on, for a save made before the clock has jumped (bSleeping, FadeMinutes > 0). */
	int32 SleepFadePaidAct = -1;
	int32 SleepFadePaid = 0;

	/** The reading view (made once, collapsed while no text is open): the text (-1 none), its thing (-1: the console), the
	 *  pages now (line keys), the page shown, where the hero stood, the frame it opened (its own E must not turn it), the plot it
	 *  is read in, whether he sits for it, whether the moves are held for it (by this controller). */
	TSharedPtr<SLyudCityBook> Book;
	bool bBookAdded = false;
	int32 BookText = -1;
	int32 BookThing = -1;
	TArray<FString> BookPages;
	/** The pages of a text the game sets itself (ULyudTownPaper), one per BookPages entry; empty for an ordinary text. */
	TArray<FText> BookGenPages;
	int32 BookPage = 0;
	FVector BookFrom = FVector::ZeroVector;
	uint64 BookFrame = 0;
	FString BookPlot;
	bool bBookSeated = false;
	TWeakObjectPtr<APlayerController> BookBlockedBy;

	/** The staff talk: the thing (-1: none), its topics now (model indexes; the array is kept and reused), the entry chosen,
	 *  the shop offered first (empty: none) and its title key, the page's title (the speaker) and opener, the answer's lines
	 *  (empty: the chooser shows) and the one shown, where the hero stood, the frame it opened (its own E must not ask). */
	int32 TalkThing = -1;
	/** The talk's speaker drawn by the counter (BeginTalk; null: nobody near): they look at the hero every frame the talk is
	 *  up (TickTalk) and move the mouth as an answer comes (ShowTalkAnswer); EndTalk clears it. */
	TWeakObjectPtr<ANpcBody> TalkSpeakerBody;
	TArray<int32> TalkTopics;
	int32 TalkSel = 0;
	FString TalkShop;
	FString TalkShopTitle;
	FText TalkTitle;
	FText TalkOpener;
	TArray<FString> TalkAnswer;
	int32 TalkAnswerAt = 0;
	FVector TalkFrom = FVector::ZeroVector;
	uint64 TalkFrame = 0;
	bool bTalkAnywhere = false;
	/** The hero's moves are held while the talk is up (by this controller): A and D choose. */
	TWeakObjectPtr<APlayerController> TalkBlockedBy;

	/** Lifts: the door whose chooser is up (-1 none), the stop chosen, the frame it opened; the trip under way (LiftDest -1:
	 *  none), the spot and yaw he arrives at, when he is moved (the screen black), when the fade back starts, the moves held. */
	int32 LiftThing = -1;
	int32 LiftSel = 0;
	uint64 LiftFrame = 0;
	int32 LiftDest = -1;
	FVector LiftMiddle = FVector::ZeroVector;
	float LiftYaw = 0.f;
	double LiftMoveAt = 0.0;
	bool bLiftMoved = false;
	/** The trip under way is a lift car's (FModel::IsLiftCar): it rings and its doors run at both ends. */
	bool bLiftCar = false;
	/** The language the stops' chooser was written in (a switch while it is up writes it again). */
	FString LiftChoiceLang;
	TWeakObjectPtr<APlayerController> LiftBlockedBy;

	/** Room tones: the one pooled 2D component (made on first use, kept), the loop sounds of the data's tones (loaded once when
	 *  the file is adopted, by tone index; null: no asset), the tone heard (-1 silence), the seconds to the next one-shot, the
	 *  one-shots' dice. */
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> ToneAudio;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> ToneSounds;
	int32 ToneHeard = -1;
	double ToneShotIn = -1.0;
	uint64 ToneDice = 0x5EEDull;
	/** The loop's level last set (it is adjusted only when it moves). */
	float ToneLevelSet = -1.f;
	/** The loop's slow wander (LyudAudio::Places::ToneDrift*): its share of the level now and the seconds to the next. */
	float ToneDrift = 1.f;
	double ToneDriftIn = 0.0;
};

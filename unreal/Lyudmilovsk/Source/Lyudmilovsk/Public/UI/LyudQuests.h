#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LyudQuests.generated.h"

/**
 * Quests and the journal (docs/ui.md).
 *
 * The quests are data: Content/UI/quests.json lists them, each a chain of stages, each stage a few objectives. An objective
 * waits for a game event (Event + Target, Need times): any system reports events with ULyudQuests::Notify(this, "talk", "owner").
 * Events the game sends today:
 *   talk <npc id>              a conversation with someone started (NpcDialogue)
 *   leave_computer             the hero got up from the club computer (AtonComputer)
 *   reach <place id>           the hero (or the bird he became) came within a place's radius (Content/UI/map.json)
 *   get <item id>              an item went into the pocket (ULyudInventory::Add; N = how many)
 *   use <item id>              one was used up: drunk, eaten, a handful of feed given (ULyudInventory::Remove)
 *   wear <item id>             something was put on or put in the hand
 *   bird                       the hero became a bird (any pawn that is not the hero)
 *   walk                       the hero took his first steps (2.5 m from where the level put him)
 *   feeder_fill <feed id>      a handful of feed went into one of the hero's feeders (UBirdFeederSubsystem::Fill; N = handfuls)
 *   feeder_fill_at <feed id>@<place id>   the same, once for every place (map.json) the hero stands in as he pours it
 *   feeder_visit <Species>     a bird of that species came down onto one of the hero's feeders (ULyudQuestDirector)
 *   bird_tamed <Species>       a bird ate from the palm (ULyudBirdBook), bird_seen <Species> the first sight of one
 *   bird_call <Species>.<Npc>  the hero, as a bird of that species, sat down near somebody who listens for birds and called
 *                              (F; quest_scenes.json "listeners", ULyudQuestDirector)
 *   film_watched <film id>     a film at the cinema watched to its end (ULyudCinema)
 *   kite_flown                 the hero's kite stayed up for twenty seconds (ULyudKiteFlying)
 * Every event also goes to the diary's day (ULyudDayLog, docs/diary.md "Days").
 * An objective's event may list alternatives ("leave_computer|walk"). An event a later stage waits for finishes the stages before
 * it (a teleport, a load, steps done out of order never leave a quest stuck on an old step); a talk never does (a quest may
 * send the hero back to the one who gave it).
 * Two objectives are not events of their own: "have <item>" counts the pocket, and "bring <item>@<Npc>" is met by a talk with
 * that person while the pocket holds Need of the item, which they then take (ULyudQuests::TalkStage tells the dialogue
 * "<stage>_empty" while the pocket hasn't got it).
 * A Target ending in '*' matches by prefix (drink_* is any soda). The words are keys (localization skill):
 *   quest.<id>.title, quest.<id>.desc, quest.<id>.<stage>.log (the journal entry when the stage begins),
 *   quest.<id>.<objective>.obj (the line in the journal and on the HUD), quest.<id>.done (the entry when the quest ends).
 * Progress, the journal entries, the places found and the tracked quest go into every save ("Quests").
 */

UENUM()
enum class ELyudQuestState : uint8
{
	Inactive,
	Active,
	Done,
};

/** One thing to do: Need events Event with Target. Place (a map.json place) puts a marker on the map. */
struct FLyudQuestObjective
{
	FName Id;
	FName Event;
	/** An Event listing alternatives ("leave_computer|walk"): them, split once at load (empty: a single event). */
	TArray<FName> EventAlts;
	FString Target;
	int32 Need = 1;
	FName Place;
};

/** One step of a quest: all its objectives done, the next stage begins (or the quest ends after the last). */
struct FLyudQuestStage
{
	FName Id;
	TArray<FLyudQuestObjective> Objectives;
	/** Given when the stage is done. */
	TArray<TPair<FName, int32>> GiveItems;
	int32 GiveRubles = 0;
	TArray<FName> StartQuests;
	/** "no_skip": events of later stages never jump over this one. */
	bool bNoSkip = false;
};

struct FLyudQuestDef
{
	FName Id;
	/** main or side: the main quests are listed first and tracked by default. */
	bool bMain = false;
	/** Starts at a new game. */
	bool bAutoStart = false;
	/** Otherwise starts on this event (empty: only by another quest's StartQuests or Start()). */
	FName StartEvent;
	FString StartTarget;
	TArray<FLyudQuestStage> Stages;
};

USTRUCT()
struct FLyudQuestProgress
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName Quest;
	UPROPERTY(SaveGame) ELyudQuestState State = ELyudQuestState::Inactive;
	UPROPERTY(SaveGame) int32 Stage = 0;
	/** Events counted so far, one per objective of the current stage. */
	UPROPERTY(SaveGame) TArray<int32> Counts;
	/** The calendar date it began and ended (UGameCalendar). */
	UPROPERTY(SaveGame) FDateTime Started;
	UPROPERTY(SaveGame) FDateTime Finished;
};

/** One line of the journal: Key's text with Args filled in (an arg starting with @ is a key itself, shown in the current language). */
USTRUCT()
struct FLyudJournalEntry
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FString Key;
	UPROPERTY(SaveGame) TArray<FString> Args;
	UPROPERTY(SaveGame) FDateTime When;
	/** The quest it belongs to (none: the hero's own note, a place found). */
	UPROPERTY(SaveGame) FName Quest;

	FText Text() const;
};

/** A place on the map (Content/UI/map.json, written by tools/ui_map.py from tools/world_map.py): metres in the map frame. */
struct FLyudMapPlace
{
	FName Id;
	FVector2D At = FVector2D::ZeroVector;
	/** Found when the hero comes this close (0: not found by walking). */
	float Radius = 0.f;
	/** town, nature, water, building, transport: how the map draws its name. */
	FName Kind;
	/** Known from the start (the club, the sea). */
	bool bKnown = false;
	/** A little picture beside its ring once found (SLyudMapView): view, bridge, stele, birds, boats, water, ... ; none: just the ring. */
	FName Icon;
};

/**
 * A designed footpath (map.json "trails", tools/south.py map_trails: the Aton coast's town trail and its branches): its name's
 * string key and its points every ~6 m in the map frame. The map writes the name along it, and inks in the part the hero has
 * walked (ULyudQuests::Walked).
 */
struct FLyudMapTrail
{
	FName Id;
	FString NameKey;
	TArray<FVector2D> Pts;
};

/** The map frame (docs/world_map.md): X west, Y north, metres from the club's portal face. */
struct FLyudMapFrame
{
	double XMin = -1300, XMax = 1300, YMin = -900, YMax = 2200;
	/** Unreal Y of the portal face (cm). */
	double PortalFaceY = 790.0;

	FVector2D FromWorld(const FVector& P) const { return FVector2D(P.X / 100.0, (P.Y - PortalFaceY) / 100.0); }
	FVector ToWorld(const FVector2D& M, double Z = 0.0) const { return FVector(M.X * 100.0, PortalFaceY + M.Y * 100.0, Z); }
};

UENUM()
enum class ELyudQuestNews : uint8
{
	Started,
	Stage,
	Done,
	Objective,
	Place,
};

UCLASS()
class LYUDMILOVSK_API ULyudQuests : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULyudQuests* Get(const UObject* WorldContext);

	/** Reports a game event to the quests (safe to call from anywhere, any time). */
	static void Notify(const UObject* WorldContext, FName Event, const FString& Target = FString(), int32 N = 1);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UPROPERTY(SaveGame) TArray<FLyudQuestProgress> Progress;
	UPROPERTY(SaveGame) TArray<FLyudJournalEntry> Entries;
	UPROPERTY(SaveGame) TArray<FName> Found;
	UPROPERTY(SaveGame) FName Tracked;
	/**
	 * The footpaths walked (map.json trails): per trail one character per point, '1' once the hero has passed within
	 * TrailReach metres of it. A trail whose point count changed with the data is started afresh (the old string is dropped).
	 */
	UPROPERTY(SaveGame) TMap<FName, FString> Walked;
	static constexpr float TrailReach = 6.f;
	bool IsWalked(FName Trail, int32 Point) const
	{
		const FString* W = Walked.Find(Trail);
		return W && W->IsValidIndex(Point) && (*W)[Point] == TCHAR('1');
	}

	/** A new game: nothing done, the auto-start quests begun. */
	void Reset();

	void HandleEvent(FName Event, const FString& Target, int32 N);
	bool Start(FName Quest);
	/** A line of the hero's own in the diary (no quest): Key's text with Args (an arg starting with @ is a key itself). */
	void AddNote(const FString& Key, const TArray<FString>& Args = TArray<FString>()) { AddEntry(Key, NAME_None, Args); OnChanged.Broadcast(); }
	/** Finishes the current stage of a quest at once (dev command Quest.Advance). */
	void Advance(FName Quest);
	/**
	 * Dev and tests (docs/quests.md): puts a quest on a stage at once. Stage is the stage's id or its index; "done" finishes
	 * the quest as playing its last stage would. A quest that has not begun is begun. The stages jumped over give no rewards
	 * and write no journal entries. False if there is no such quest or stage. Console: Quest.SetStage <quest> <stage>.
	 */
	bool SetStage(FName Quest, const FString& Stage);
	/** The id of the stage a quest is on; "done" once it is finished; none before it began. */
	FName StageId(FName Quest) const;
	/**
	 * What a talk with Npc finds a quest on (the dialogue's quest.<quest>.<stage> lines, npc_dialogue.txt): as StageId, but
	 * a quest that this very talk begins (start_on talk <Npc>) counts as on its first stage. Ask before reporting the talk.
	 */
	FName TalkStage(FName Quest, const FString& Npc) const;
	/**
	 * Would a talk with Npc now move the quest on: begin it (start_on talk <Npc>), count for a talk objective of its
	 * stage, or hand over what a bring to Npc waits for (the pocket holds it)? The dialogue says such a quest's lines before
	 * another quest's lines for a stage that only waits (a hint), so the talk that finishes a step carries that step's words.
	 */
	bool TalkMoves(FName Quest, const FString& Npc) const;
	/** Is the hero inside a place's radius now (map.json)? */
	bool IsInside(FName Place) const { return Inside.Contains(Place); }
	TArray<FName> InsidePlaces() const { return Inside.Array(); }

	/** Things that happened once and are kept with the save (a quest's book taken off a desk: "pickup.<id>"). */
	UPROPERTY(SaveGame) TArray<FName> Flags;
	bool HasFlag(FName Flag) const { return Flags.Contains(Flag); }
	void SetFlag(FName Flag) { Flags.AddUnique(Flag); }
	/** Developer mode (LyudDev::JumpToStage): Quest active at stage index Stage, the stages before it counted as done (no rewards). */
	void DevJump(FName Quest, int32 Stage);
	/** Developer mode: the quest as if never begun (its journal lines stay). */
	void DevForget(FName Quest);
	/** Developer mode (LyudDev::PlayThrough): a stage jumped to with everything already in the pocket moves on, as it would in play. */
	void DevSettle(FName Quest) { Settle(Quest); OnChanged.Broadcast(); }

	/** The hero is at P (world cm): finds places and reports reach events. Called by the game screen every few frames.
	 *  bOnFoot false (the player is a bird): places and reach still count, the footpaths are not inked as walked. */
	void UpdatePosition(const UObject* WorldContext, const FVector& P, bool bOnFoot = true);

	const FLyudQuestProgress* FindProgress(FName Quest) const;
	ELyudQuestState State(FName Quest) const;
	bool IsFound(FName Place) const { return Found.Contains(Place); }
	/** The quest the HUD shows: the tracked one if it is active, else the first active main quest, else any active. */
	FName ShownQuest() const;
	/** The current stage's objectives with their counts (empty when not active). */
	TArray<TPair<const FLyudQuestObjective*, int32>> CurrentObjectives(FName Quest) const;

	static const TArray<FLyudQuestDef>& Defs();
	static const FLyudQuestDef* FindDef(FName Quest);
	static const TArray<FLyudMapPlace>& Places();
	static const TArray<FLyudMapTrail>& Trails();
	static const FLyudMapPlace* FindPlace(FName Place);
	static const FLyudMapFrame& Frame();
	/** Drops the parsed quests.json / map.json (re-read at every level start, like the strings). */
	static void ReloadData();

	static FText QuestTitle(FName Quest);
	static FText ObjectiveText(FName Quest, const FLyudQuestObjective& O, int32 Count);
	static FText PlaceName(FName Place);

	/** Something the HUD should tell: a quest begun, a stage reached, a quest done, an objective done, a place found. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FNews, ELyudQuestNews /*What*/, FName /*Quest or place*/);
	FNews OnNews;
	DECLARE_MULTICAST_DELEGATE(FChanged);
	FChanged OnChanged;

private:
	/**
	 * How stages move (for whoever writes a quest):
	 *  - a stage finishes while an event is handled; one that begins already met ("have" items in the pocket, "reach" of the
	 *    place the hero stands in) queues a "settle" event for itself, which no objective waits for;
	 *  - an event a later stage waits for skips the stages before it, unless the stage the quest is on or an earlier one
	 *    waits for that same event (then it is a repeat, not a step done early). The skipped stages still give their rewards;
	 *  - so an event with no target that fires often in play ("bird", any "reach" on the hero's usual way) in a late stage
	 *    can carry a quest there from its first stage: give such objectives a target, or put them early;
	 *  - FinishStage may be called from outside an event: what its rewards report waits in the queue until it is through.
	 */
	void BeginStage(FLyudQuestProgress& P, const FLyudQuestDef& Def);
	void FinishStage(FLyudQuestProgress& P, const FLyudQuestDef& Def);
	/** Finishes the stages a quest stands on that are met already by what the hero has or where he is (as counted by BeginStage). */
	void Settle(FName Quest);
	void AddEntry(const FString& Key, FName Quest, const TArray<FString>& Args = TArray<FString>());
	FDateTime Today() const;
	FLyudQuestProgress& ProgressOf(FName Quest);

	/** Events arriving while one is being handled (a reward that is an item) wait here. */
	TArray<TTuple<FName, FString, int32>> Queue;
	bool bHandling = false;
	/** Places the hero is in now (reach is reported on the way in). */
	TSet<FName> Inside;
};

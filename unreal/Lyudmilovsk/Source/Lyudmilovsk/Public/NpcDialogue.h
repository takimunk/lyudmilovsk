#pragma once

#include "CoreMinimal.h"
#include "CoreGlobals.h"
#include "GameFramework/Actor.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "NpcDialogue.generated.h"

class APlayerController;
class SWidget;
class UAudioComponent;
class USkeletalMeshComponent;
struct FNpcTalkView;

/** One line of a conversation: who says it and its string key (line.<speaker>.<scene>.<n>). */
struct FNpcLine
{
	bool bHero = false;
	FString Key;
	/** Who says it: <speaker> of the key (hero for the player's lines). */
	FName Speaker;
	/** Its voice's asset name, V_<key with dots as underscores> (LyudText::LoadVoice): looked up in the voice index. */
	FName VoiceName;
};

/** What a character says while a quest is on one of its stages (npc_dialogue.txt quest.<quest>.<stage>[,<stage>...]). */
struct FNpcQuestTalk
{
	FName Quest;
	/** Stage ids of quests.json; "done" = after the quest is finished. */
	TArray<FName> Stages;
	/**
	 * "quest.<quest>.<stages>.if.<cond>[+<cond>]": said instead of the plain talk of these stages while every condition holds:
	 * night, low, day, cloudy (the sun), have:<item>, no:<item>, done:<quest>, on:<quest>, flag:<flag>. Empty: the plain talk.
	 */
	TArray<FString> When;
	/**
	 * "aside.<quest>.<stages>..." instead of "quest.": a bystander's word about a quest that is not theirs. It waits until
	 * their first conversation has been held, and is said through once (the lines, then each .again), then steps aside.
	 */
	bool bAside = false;
	/** The first talk on these stages, and the later ones in turn, round and round (none: the first again). */
	TArray<FNpcLine> Lines;
	TArray<TArray<FNpcLine>> Again;
};

/** How one character's conversations go, read from Content/Dialogue/npc_dialogue.txt; the words are in the string tables. */
struct FNpcLines
{
	/** npc.<id>.name / npc.<id>.role */
	FString NameKey;
	FString RoleKey;
	/** The first conversation, in order. */
	TArray<FNpcLine> First;
	/** Short exchanges for every later conversation, taken in turn. */
	TArray<TArray<FNpcLine>> Again;
	/** Now and then a later conversation is about the sun instead, picked by what it is doing now (day, low, night, cloudy). */
	TMap<FName, TArray<FNpcLine>> Sun;
	/** Quest talks, in the file's order: the first whose quest is on one of its stages is said instead of everything above. */
	TArray<FNpcQuestTalk> QuestTalks;
};

/**
 * Who the people in the club are and what they say, plus how many times the player has talked to each.
 * The order of the lines lives in Content/Dialogue/npc_dialogue.txt, the words in the string tables (LyudText), both
 * re-read at every level start, so edits show up on the next Play. TalkCounts is the whole dialogue state; ULyudSaveSubsystem saves it as "NpcDialogue"
 * and it starts from zero at every level start (new game), unless a load restores it.
 */
UCLASS()
class LYUDMILOVSK_API UNpcDialogueSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Conversations held so far, per character id (Owner, Clerk, Streamer, Kid_boy, ...). */
	UPROPERTY(BlueprintReadWrite, SaveGame, Category = "Dialogue")
	TMap<FName, int32> TalkCounts;

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	TMap<FName, int32> GetTalkCounts() const { return TalkCounts; }

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void SetTalkCounts(const TMap<FName, int32>& Counts) { TalkCounts = Counts; }

	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void ResetTalks() { TalkCounts.Reset(); }

	/** Re-reads the dialogue file. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void Reload();

	const FNpcLines* Find(FName Id) const { return Characters.Find(Id); }

	/** The lines of the next conversation with Id; counts it as held. SunState is NpcSunState() of the world. */
	TArray<FNpcLine> StartTalk(FName Id, FName SunState = NAME_None);

	/** What the sun is doing over the world now: day, low (sunrise or sunset), night, cloudy; None without a sky.
	 *  There is no weather yet: "cloudy" is the console variable lyud.Overcast (a weather system will set it). */
	static FName NpcSunState(const UWorld* World);

	/**
	 * Notes which lines have a recording in the current language (/Game/Voice/<lang>, from the asset registry: nothing is
	 * loaded), once per language and level start; StartTalk does it itself when the language changed. An everyday talk
	 * (again, sun.<state>) of a speaker who has recordings in this language is not chosen while one of its lines has none:
	 * a voiced person going silent every few talks broke the voice (the hero's lines count in talks with voiced people
	 * only). Speakers with no recording keep all their lines, a line voiced later comes in by itself, and quest talk and
	 * the first conversation are never held back (docs/localization.md).
	 */
	void IndexVoices();

private:
	TMap<FName, FNpcLines> Characters;

	/** Would this exchange leave a voiced speaker silent: one of its lines is a voiced speaker's with no recording? The
	 *  hero's lines count only in a talk with a voiced person (bVoicedPerson): with a text-only one they are text too. */
	bool Unheard(const TArray<FNpcLine>& Exchange, bool bVoicedPerson) const;
	/** The Turn-th exchange of Pool counted over the heard ones (all of them if none or all are heard). Pool is not empty. */
	const TArray<FNpcLine>& HeardInTurn(const TArray<TArray<FNpcLine>>& Pool, int32 Turn, bool bVoicedPerson) const;

	/** Everybody who speaks in npc_dialogue.txt (the hero too): an asset name is matched to the longest of them. */
	TSet<FName> DialogueSpeakers;
	/** The index of IndexVoices: for VoiceLanguage, trusted only when bVoicesIndexed. */
	FString VoiceLanguage;
	bool bVoicesIndexed = false;
	TSet<FName> VoicedLines;
	TSet<FName> VoicedSpeakers;
};

/**
 * Lets the player talk to the people sitting around: shows each person's name above the head when
 * close, and "[E] Поговорить" for the one in front of you; E opens a conversation at the bottom of the
 * screen and E again goes on to the next line. Finds the people by their meshes (SK_<Id>) and the
 * owner by his ABoothOwner, so the level needs nothing extra; spawned by UNpcTalkSpawner.
 */
UCLASS()
class LYUDMILOVSK_API ANpcTalkDirector : public AActor
{
	GENERATED_BODY()

public:
	ANpcTalkDirector();

	/** Names show within this distance of the camera, cm. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	float LabelRange = 520.f;

	/** You can talk to someone whose head is this close to the camera, cm. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	float TalkRange = 240.f;

	/** ...and within this angle of where you look, degrees. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	float TalkAngle = 22.f;

	/** What E does: start talking to the person in front of you, or go on to the next line. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	void Interact();

	/**
	 * Is E his now: somebody in front of him to talk to, a talk going on, or a press he has just taken (the press that says
	 * the last line ends the talk before the others who use E look at the key in the same frame: it is still his).
	 * Others who use E step aside.
	 */
	bool IsEngaged() const { return TargetIndex != INDEX_NONE || TalkingIndex != INDEX_NONE || (bTookPress && GFrameCounter - TookPressAt <= 1); }

	/**
	 * "Was E pressed for me?" for everything in the world that polls the key: true on the frame E went down unless the
	 * dialogue has the press (IsEngaged). Use it instead of PC->WasInputKeyJustPressed(EKeys::E), so one press never both
	 * moves a talk on and opens a door, buys a drink or sits the hero down. Nothing is consumed: everyone may ask.
	 *
	 * bOverTarget: for what the hero does where he sits or rides (get up, the cabin's door, get off the bicycle). A person
	 * who merely is in front of him does not hold the press there, or a neighbour in the cabin would keep him in his seat:
	 * only a talk that is going on does.
	 */
	static bool UsePressed(const APlayerController* PC, bool bOverTarget = false);

	/** A talk is going on, or its last press was just taken (narrower than IsEngaged: nobody merely in front of him). */
	bool IsTalking() const { return TalkingIndex != INDEX_NONE || (bTookPress && GFrameCounter - TookPressAt <= 1); }
	/** The Esc of this frame ended a talk (Tick reads it): another reader of Esc this frame leaves the press to the talk. */
	bool LeftByEscNow() const { return EscLeftAt == GFrameCounter; }

	/**
	 * Esc while a talk goes on: it ends where it is (its hint says "Esc — leave"); false when no talk is going on. Asked by the
	 * F10 menu's key handler (ULyudGameMenuSubsystem::HandleKey), which sees Esc before the game does: without a page up it
	 * opened the pause menu over the talk, and the talk went on under it once the menu was shut.
	 */
	bool LeaveByEsc();

	/**
	 * Somebody who is not talked to for now (null: nobody), so E in front of them is free for what they do there: the old
	 * postman on his step while E takes the post round from him (ULyudRounds). A talk already going on is not cut short.
	 */
	void SetHeldBack(AActor* Actor) { HeldBack = Actor; }

	/** The one E would talk to now, no talk going on (null: nobody); their name plate is up with the talk hint. */
	const AActor* InFront() const { return TalkingIndex == INDEX_NONE && People.IsValidIndex(TargetIndex) ? People[TargetIndex].Actor.Get() : nullptr; }

	/** Whom the conversation is with (null: nobody). */
	const AActor* TalkingTo() const { return People.IsValidIndex(TalkingIndex) ? People[TalkingIndex].Actor.Get() : nullptr; }
	/** Nothing solid between From and To (looks through glass; Npc and the player's pawn do not count). */
	bool InSight(const FVector& From, const FVector& To, const AActor* Npc) const;

	/** Npc.Where: logs where everyone is (debugging). */
	void LogPeople() const;

	/**
	 * Someone you can talk to besides the people placed in the level (the people's life: a person walking about town
	 * as an ANpcBody). Id is the dialogue id (the mesh name without SK_). Hidden meshes are not talked to.
	 */
	void AddPerson(FName Id, AActor* Actor, USkeletalMeshComponent* Mesh);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FNpc
	{
		FName Id;
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		/** When the name label last asked whether the head is in sight, and the answer (Tick asks again ten times a second,
		 *  not with a trace per person in reach on every frame; the one in front of you is asked every frame). */
		double SightAt = -1.0;
		bool bSight = false;
	};

	/** Tick's look at one person this frame: the head, and whether it is close enough to the camera to be labelled or
	 *  talked to. One entry per person, kept between frames so the array is not made again. */
	struct FLook
	{
		FVector Head = FVector::ZeroVector;
		bool bNear = false;
	};
	TArray<FLook> Looks;

	void FindPeople();
	bool IsThere(const FNpc& Npc) const;
	void Close();
	void ShowLine();
	void UpdateLineText();
	/** Fades the line being said out over FadeSeconds (short before the next line, longer when the talk ends). */
	void StopVoice(float FadeSeconds);
	FVector HeadOf(const FNpc& Npc) const;
	bool CanTalkTo(const FNpc& Npc, const FVector& Head, const FVector& CamLoc, const FVector& CamDir) const;
	bool PlayerBusy() const;
	/** The hero's seats (PlayerBusy asks each whether the player stands at it), gathered again every 2 s, not every frame. */
	mutable TArray<TWeakObjectPtr<class AHeroSeat>> Seats;
	mutable double SeatsAt = -1e9;
	UNpcDialogueSubsystem* Dialogue() const;

	TArray<FNpc> People;
	TWeakObjectPtr<AActor> HeldBack;
	int32 TargetIndex = INDEX_NONE;
	int32 TalkingIndex = INDEX_NONE;
	/** The frame Interact last did something with a press of E (IsEngaged). */
	uint64 TookPressAt = 0;
	bool bTookPress = false;
	/** The frame Esc last ended a talk (LeftByEscNow). */
	uint64 EscLeftAt = 0;
	TArray<FNpcLine> Lines;
	int32 LineIndex = 0;
	/** When the line on screen came up (real seconds): a press in its first quarter second is not taken as "next". */
	double LineShownAt = -1.0;
	/** The language the talk box's words were last looked up in (empty: look them up again). */
	FString LineTextLanguage;

	/** A talk begun: the view turns to the speaker's face over a moment (from, to, 0..1 along; 1 or more: not turning). */
	FRotator TurnFrom = FRotator::ZeroRotator;
	FRotator TurnTo = FRotator::ZeroRotator;
	float TurnT = 1.f;
	void StartTurn(APlayerController* PC);
	void TickTurn(APlayerController* PC, float DeltaSeconds);
	/** The shared prompt line: E is the talk's while somebody is in front of him or a talk goes on, so another system's
	 *  line there (a bench's, a stall's) would name what E does not do. That line is taken over once, saying what E does
	 *  here (talk / next / end: 1..3, 0 none of ours), in the language it was written in, and given back after. */
	int32 PromptShown = 0;
	FString PromptLang;
	TWeakObjectPtr<const UObject> PromptTakenFrom;
	void UpdatePrompt();

	TSharedPtr<FNpcTalkView> View;
	TSharedPtr<SWidget> Overlay;

	/** The voice of the line on screen, if it has one. */
	UPROPERTY()
	TObjectPtr<UAudioComponent> Voice;
};

/** Spawns the ANpcTalkDirector when a game world starts. */
UCLASS()
class LYUDMILOVSK_API UNpcTalkSpawner : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
};

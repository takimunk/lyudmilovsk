#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "LyudInstruments.generated.h"

class SWidget;
class FLyudHeldProp;
class SLyudInstrument;
class UAudioComponent;
class USoundWaveProcedural;
namespace LyudInstr { class FSynth; struct FTuneBook; }
namespace LyudTunes { struct FTune; struct FRhythm; }

/**
 * The hero plays (docs/instruments.md): the town's pianos (E at the piano in the hall «Своды», the school's music room,
 * the sanatorium lobby, the clubs, the library) and his own guitar (bought at the records shop «Волна»; "Play" in his
 * pockets, best by a bonfire). A keyboard view at the foot of the screen: an octave and a half on the keys A S D F G H J K
 * L ; ' (white) and W E T Y U O P (black), Z / X an octave down / up, Shift the sustain pedal, 1-8 the guitar's chords.
 * Q: the tunes he knows, picked with W/S or their numbers; the tune then plays as he presses E (or Space) in time with
 * its notes as they come to the line (an easy rhythm game: a note let pass stays silent). Esc shuts it.
 *
 * Tunes: Content/Music/tunes.txt (Private/Music/TunesModel.h); two are known from the start, the rest from sheet music
 * found in the town (the acts listed in each tune's sheet =: the music room's blackboard, the hall's music stands, the
 * library's music shelf); learned tunes are saved ("Instruments"). The notes are synthesised as he plays
 * (Private/Music/InstrumentSynth.h, a USoundWaveProcedural): nothing recorded, nothing to import.
 *
 * People drawn near him notice (town talk hero_plays), the ones standing sway; a tune played well ends in applause and a
 * word (hero_played). By a lit bonfire (ALyudBonfire, ALyudCampfire) with the guitar the people round it sing along
 * (hero_sing_<tune>). Console: lyud.Instr piano|guitar|close|learn <id|all>|play <id>|auto <id>|list.
 */
UCLASS()
class LYUDMILOVSK_API ULyudInstruments : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	ULyudInstruments();
	virtual ~ULyudInstruments() override;

	static ULyudInstruments* Get(const UObject* WorldContext);
	static const FName GuitarItem;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudInstruments, STATGROUP_Tickables); }

	/** Sits him at a piano / takes out the guitar (false: a screen is open, or no guitar for bGuitar). */
	bool Open(bool bGuitar);
	void Close();
	bool IsOpen() const { return Screen.IsValid(); }
	bool IsGuitar() const { return bGuitarNow; }

	/** The tunes, in the file's order; their titles are music.tune.<id>. */
	int32 NumTunes() const;
	FString TuneId(int32 Index) const;
	bool Knows(const FString& Id) const { return Learned.Contains(Id); }
	/** He learns a tune (from its sheet music): false if he knew it or there is no such tune. */
	bool Learn(const FString& Id);
	/** Starts the rhythm game on a known tune of the instrument open now. */
	/** bAuto: every note struck on time by itself (the console's "auto": recordings, the bench). */
	bool StartTune(const FString& Id, bool bAuto = false);
	void StopTune();

	/** For the widget: what is sounding, the rhythm game's state. */
	bool IsKeyDown(int32 Midi) const;
	int32 BaseMidi() const { return Base; }
	bool IsSustain() const;
	const LyudTunes::FRhythm* Rhythm() const;
	double MusicClock() const;
	/** By index (no strings built, for the widget): the tune playing now (-1 none), the one just finished (-1 none), whether he
	 *  knows a tune and can play it on the instrument open now. */
	int32 PlayingTune() const { return GameTune; }
	int32 FinishedTuneIndex() const { return DoneIx; }
	bool CanPlay(int32 Index) const;
	/** His best for a tune (by index, for the list): 0..3 stars, 0 never played to a star. */
	int32 BestStars(int32 Index) const { return BestIx.IsValidIndex(Index) ? BestIx[Index] : 0; }
	/** The tunes he can play on the instrument open now (their indices), for the list. */
	void PlayableTunes(TArray<int32>& Out) const;
	bool IsListOpen() const { return bList; }
	int32 ListCursor() const { return Cursor; }
	/** The last judgement shown over the line (0 none, 1 perfect, 2 good, 3 miss) and when. */
	int32 LastHit() const { return HitShown; }
	double LastHitAt() const { return HitAt; }
	/** The tune just finished: its stars (-1: none to show) until the next one starts. */
	int32 FinishedStars() const { return DoneStars; }
	FString FinishedTune() const { return DoneTune; }
	bool IsByBonfire() const { return bByFire; }

	UPROPERTY(SaveGame)
	TArray<FString> Learned;
	/** How many times each tune was played to its end with a star or more (the journal, quests). */
	UPROPERTY(SaveGame)
	TMap<FString, int32> Played;
	/** His best stars for each tune played to its end (1..3; the list shows them, a better go says so). */
	UPROPERTY(SaveGame)
	TMap<FString, int32> Best;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	TPimplPtr<LyudInstr::FSynth> Synth;
	TPimplPtr<LyudInstr::FTuneBook> Book;
	TPimplPtr<LyudTunes::FRhythm> Game;
	int32 GameTune = -1;
	bool bLoaded = false;
	void LoadTunes();
	int32 FindTune(const FString& Id) const;

	UPROPERTY(Transient)
	TObjectPtr<USoundWaveProcedural> Wave;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Voice;
	TArray<int16> Pcm;
	TArray<float> Mix;
	void Pump(float DeltaTime);
	/** The procedural voice made and playing (at the menu's volume). */
	void EnsureVoice();
	/** The opening of tune Index softly on the piano, the keyboard shut (sheet music just read). */
	void PreviewTune(int32 Index);
	/** The notes whose lengths are up let go (a key still held down keeps its note). */
	void ReleaseDue(double Now);

	TSharedPtr<SLyudInstrument> Screen;
	uint64 OpenedFrame = 0;
	/** The language the keyboard's words were looked up in (a switch in the pause menu over it looks them up again). */
	FString WordsLang;
	bool bGuitarNow = false;
	bool bLocked = false;
	void Lock(bool bLock);
	/** The piano's fallboard lifted or let down: a soft knock of wood where the keys are. */
	void FallboardKnock(float Volume);
	int32 Base = 60;
	/** The volume the voice was last set to (the menu's master slider); -1 = not set yet. */
	float VoiceLevel = -1.f;
	TSet<int32> Down;
	void Keys();
	void FreeKey(int32 Midi, bool bPressed);
	/** The hands: the guitar held across him and strummed, or both hands over the piano's keys, each going to the note it
	 *  plays (docs/instruments.md). Up as the instrument opens, down as it closes; the view eases down to the hands. */
	TPimplPtr<FLyudHeldProp> Hands;
	bool bHandsGuitar = false;
	float HandsUp = 0.f;
	/** Seconds since the strumming hand swept the strings, and since each piano hand (0 left, 1 right) struck a key. */
	float StrumAge = 10.f;
	float KeyAge[2] = { 10.f, 10.f };
	/** Each hand's place along the keyboard or the fretting hand's along the neck (cm), and where it is going. */
	float HandAlong[2] = { 0.f, 0.f };
	float HandAlongTo[2] = { 0.f, 0.f };
	/** The view's pitch eased toward the hands as it opens and back as it closes (added to the look, the mouse keeps its own). */
	float LookFrom = 0.f;
	float LookTo = 0.f;
	float LookEased = 0.f;
	float LookT = 1.f;
	float PitchBefore = 0.f;
	/** A note was played: Hand -1 the hand by the note (the piano: below middle C the left), else that hand. */
	void Struck(int32 Midi, int32 Hand = -1);
	void HoldHands(float DeltaTime);
	void EaseLook(float ToPitch);
	bool bList = false;
	TArray<int32> ListBuf;
	int32 Cursor = 0;
	int32 HitShown = 0;
	double HitAt = -10.0;
	int32 DoneStars = -1;
	FString DoneTune;
	int32 DoneIx = -1;
	/** Per tune index: he knows it, his best stars (Learned, Best: kept in step by RefreshKnown; the list paints from these). */
	TArray<bool> KnownIx;
	TArray<int32> BestIx;
	void RefreshKnown();
	/** The guitar's chords under a tune: the next chord to strum, the notes held for their lengths. */
	int32 NextChord = 0;
	bool bAutoPlay = false;
	/** A stroke of E in the rhythm game (by the player, or by the auto player). */
	void Strike(double Now);
	TArray<TPair<double, int32>> NoteOffs;
	void TickGame(double Now);
	void FinishTune();

	// the people round him
	bool bByFire = false;
	float PeopleTimer = 0.f;
	float PlayingFor = 0.f;
	/** The bonfire's song: how many lines the tune playing has (line.town.sing_<tune>.<n>, counted as it starts) and the next
	 *  to be sung; the lines come in their order, spread over the tune (line i at beat i * Beats / lines). */
	int32 SingLines = 0;
	int32 SingNext = 0;
	void TickPeople(float DeltaTime);
	void Applause(int32 Stars);
	void Sing(int32 Line);
	bool FindBonfire(FVector& Out) const;

	// the town: pianos open the keyboard, the sheet music teaches tunes
	FDelegateHandle OpenHandle;
	void OnCityOpen(FName InScreen, int32 Thing);
	bool OnCityAct(const struct FCityActInfo& Info, FText& Line);
	FDelegateHandle LoadHandle;
	FDelegateHandle NewGameHandle;
	FDelegateHandle BeforeLoadHandle;
	FDelegateHandle SaveHandle;
	void StartOver();
	void AfterLoad();
	/** Closed with no ease of the view back (a loaded or new game has its own view). */
	void PutAwayNow();
};

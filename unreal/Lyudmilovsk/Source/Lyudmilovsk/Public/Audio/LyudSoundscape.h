#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/SoftObjectPath.h"
#include "World/LyudFrontEnd.h"
#include "LyudSoundscape.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UReverbEffect;
class ULyudAmbienceSynth;
class ALyudSea;
class UPrimitiveComponent;
struct FStreamableHandle;
namespace LyudAudio { struct FAmbienceParams; }
namespace LyudWeather { struct FWeatherState; }

/** The interface's sounds (ULyudSoundscapeSubsystem::PlayUI): short, soft, all at one low level. */
enum class ELyudUISound : uint8
{
	Tick,       // the focus moves to another item (keys, d-pad, stick)
	Click,      // a button pressed, a choice stepped
	Back,       // a screen back (Esc, B)
	Slider,     // a slider moved (Value: where it is now, 0..1)
	Open,       // the pause menu comes up
	Close,      // ... and goes
	Note,       // a note on the HUD (an item, a place)
	Quest,      // a quest's news (new, the next step)
	Done,       // a quest done
	Num
};

/**
 * Everything the world sounds like around the player, and the music (docs/sound.md):
 *
 *  - the outdoor bed, synthesised live from the world's state (Private/Audio/AmbienceDSP.cpp): the wind at the ear
 *    (ULyudWindSubsystem, its gusts, from where it blows), the leaves of the trees around in this season and the pines,
 *    the surf of the nearest beach (ALyudSea's waves, how far the waterline is and in which direction), rain or snow and
 *    roofs overhead (ULyudWeatherSubsystem), crickets on warm summer nights, thunder after lightning; indoors it all
 *    comes muffled through the walls (ALyudSky's outdoors test), under water it nearly goes;
 *  - recorded-style sounds (audio/sounds.json, generated, /Game/Audio): the cats and dogs of UAnimalLifeSubsystem
 *    (bark, growl, whine, meow, purr, hiss where they are), a ship's horn out at sea, the foghorn in mist, the bell buoy,
 *    dogs barking across the valley at night, the town's far murmur, and in the computer club its room tone, people
 *    typing and clicking and old consoles bleeping;
 *  - music: ambient cues (/Game/Audio/Music/MU_<moods>_<n>) picked by the moment (club, dawn, day, dusk, night, rain,
 *    storm, snow, sea, flight), each played once and followed by a silence, cross-faded when the place changes a lot.
 *
 * It starts by itself in every game world. Volumes for the settings menu: SetVolumes. While the player is a bird
 * (ABirdPawn in the air or on the ground) the ground's wind bed is muted: the flight has its own (ULyudWindAudioComponent).
 *
 * Console: lyud.Sound 0 silences it all (A/B), lyud.Music 0 the music, lyud.Music.Next plays a cue now,
 * lyud.Music.Mood <name> forces the mood, lyud.Sound.Debug 1 prints the state on screen.
 */
UCLASS()
class LYUDMILOVSK_API ULyudSoundscapeSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudSoundscapeSubsystem* Get(const UObject* WorldContext);
	/** For Blueprints and Python: unreal.LyudSoundscapeSubsystem.get_soundscape(world). */
	UFUNCTION(BlueprintPure, Category = "Sound", meta = (WorldContext = "WorldContext"))
	static ULyudSoundscapeSubsystem* GetSoundscape(const UObject* WorldContext) { return Get(WorldContext); }

	/** 0..1 each; the effective level of a sound is Master x its own. */
	UFUNCTION(BlueprintCallable, Category = "Sound")
	void SetVolumes(float Master, float Ambience, float Music, float Effects);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float MasterVolume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float AmbienceVolume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float MusicVolume = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound") float EffectsVolume = 1.f;

	/** The mood the music follows now (club, dawn, day, dusk, night, rain, storm, snow, sea, flight). */
	UFUNCTION(BlueprintCallable, Category = "Sound") FName GetMusicMood() const { return Mood; }
	/** The music cue playing (None in a silence). */
	UFUNCTION(BlueprintCallable, Category = "Sound") FName GetMusicCue() const { return CurrentCue; }
	/** 0 indoors (walls between the listener and the open air) .. 1 outdoors, smoothed: for sources outside to muffle. */
	UFUNCTION(BlueprintPure, Category = "Sound") float GetOutdoors() const { return Outdoors; }
	/** Starts a cue for the current mood now (cross-fading any playing one). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void PlayNextCue();
	/** A one-shot of a pool (audio/sounds.json id) at Where, at the effects volume (the cable car, doors, lifts). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void PlayEffect(FName Pool, const FVector& Where, float Volume = 1.f);
	/** A sound a feature loaded itself (a door's creak, the diner's plate, a bird's call) at Where, as PlayEffect plays a
	 *  pool's: at the effects volume, fading with distance (~80 m) and placed, at most a few of the same at once. Played
	 *  straight through UGameplayStatics with no attenuation such a sound was heard at full level all over the town. */
	void PlaySoundAt(USoundBase* Sound, const FVector& Where, float Volume = 1.f, float Pitch = 1.f);
	/** A looping sound of a pool attached to Parent at the effects volume (a cabin's motor); null if the pool is empty.
	 *  bClose: heard only a few metres round (a room's thing, a stall's pan: gone at ~16 m), not across a street.
	 *  FadeInSeconds > 0: it comes up from silence over that long instead of starting at full (a motor starting).
	 *  Vary > 0: one of many of the same take (a field's vents, the vending machines): it starts at a random point of the
	 *  take and at a pitch of 1 +- Vary, so two side by side are not one loop in step.
	 *  The caller keeps it and stops it (ReleaseLoop). */
	UAudioComponent* AttachLoop(FName Pool, USceneComponent* Parent, float Volume = 1.f, bool bClose = false, float FadeInSeconds = 0.f, float Vary = 0.f);
	/** Lets go of a loop from AttachLoop: it fades over FadeSeconds (0: stops now) and its component is destroyed, not left
	 *  attached to its parent as a stopped one. The caller clears its own pointer. */
	static void ReleaseLoop(UAudioComponent* Loop, float FadeSeconds = 0.f);
	/** Loads /Game/Audio/<Group>/S_<Id>_<nn> into the pool Id (a lazy group: the flight home's Spacecraft set, not resident
	 *  in every world); a pool that is already loaded is left alone. */
	void LoadPool(const TCHAR* Group, FName Id);
	/** Empties a pool and lets its sounds go (stop the loops that use it first). */
	void UnloadPool(FName Id);
	/** A sound by its /Game/Audio path, for a feature that loads its own (the festival's shows, the North river); when that
	 *  asset isn't there, a take of the stand-in Content/City/sound_alias.json gives the id the path names (S_<id>_NN -> <id>,
	 *  Music/MU_<name>_<n> -> MU_<name>), as PlayEffect does for a pool with no sound; null when neither is there. */
	USoundBase* LoadOrStandIn(const FString& Path);
	/** A spoken line (LyudText::LoadVoice) at Where, at the effects volume (the cable car's announcements); the music and
	 *  the bed make room for it (NoteVoice). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void PlayVoiceAt(USoundBase* Voice, const FVector& Where, float Volume = 1.f);
	/** The level trim of a spoken line's speaker (Content/City/sound_gain.json "voices", tools/audio_levels.py --voices: the
	 *  speakers were made up to 10 LU apart), 1 for a line of nobody listed. Every player of a voice multiplies by it
	 *  (PlayVoiceAt does). */
	float VoiceGain(const USoundBase* Voice);
	/** The level trim of a sound a feature loads itself, by its asset's name (sound_gain.json "assets", tools/audio_levels.py
	 *  --birds: the birds' calls), 1 when it has none. PlaySoundAt applies it; the birds' own players multiply by it. */
	float AssetGain(const USoundBase* Sound) const;
	/** A voice line someone else plays (a talk's line, a quest's speech): while it plays the music dips ~6 dB and the
	 *  bed and the room tone ~2 dB, easing back after it, so the words sit on top. Weak: the line's component goes as it likes. */
	void NoteVoice(UAudioComponent* Voice);
	/** 0..1: how far the mix is making room for a voice now (eased); a room's own tone follows it (ULyudCityThings). */
	float GetVoiceDuck() const { return VoiceDuck; }
	/** The pause menu is up (ULyudGameMenuSubsystem): the world is paused and its sounds with it, but the music goes on
	 *  under the menu a little lower and the outdoor bed is heard muffled, as through a window, instead of everything
	 *  stopping dead; both come back when it closes. */
	void SetMenuPause(bool bPaused);
	/** An interface sound (the game menu's buttons and sliders, the HUD's notes and quest news): played as a UI sound, so it
	 *  is heard under the paused menu, at the effects volume, at one low level for all of them. Each kind keeps a short
	 *  cooldown (a held d-pad ticks, it does not rattle), and a press and what it leads to (a click, then the screen going
	 *  back) are one sound. Silent when its sound is not imported. A slider ticks once a twentieth of its travel, its pitch
	 *  rising with Value. The focus moving between items by keys or a pad ticks by itself (Slate's focus change). */
	static void PlayUI(const UObject* WorldContext, ELyudUISound Kind, float Value = -1.f);
	/** The floor of the room the player is in (ULyudCityThings, from its room tone): 1 wooden boards, 2 tiles or stone,
	 *  3 linoleum, 4 carpet; 0 not known (indoors the steps then sound on linoleum). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetIndoorFloor(int32 Floor);
	/** The place the player is in when it is not one of the town's rooms (the hero's room, a cable car station's hall, a
	 *  cabin, the diner; docs/sound.md "Indoors"): Floor what the steps sound on (as SetIndoorFloor: 1 boards .. 4 carpet),
	 *  Space how it rings (0 as its floor; 5 a small hard box: a cabin, a lift), Windows the glass round the player 0..1
	 *  (rain ticks on it), Hush 0..1 how far the club's own room and people are behind a wall. A town room's tone
	 *  (SetIndoorFloor) wins over it. Owner: the place, called while the player is in it; Floor 0 lets go (only Owner's own). */
	void SetPlace(const UObject* Owner, int32 Floor, int32 Space = 0, float Windows = 0.f, float Hush = 0.f);
	/** A place the player only passes through (a station's hall and lift, a cabin): while Owner holds it the music's mood
	 *  stays as it was outside, so a walk through a hall to the platform neither ends the cue nor starts the club's. */
	void SetPassage(const UObject* Owner, bool bOn);
	/** An umbrella over the player 0..1 (rain drums on it; equipment calls this). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetUmbrella(float Amount);
	/** Windows near the player indoors 0..1 (rain ticks on the glass; a place that knows it has them calls this). */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetNearWindows(float Amount);
	/** An open window in the room the listener is in 0..1 (ULyudCityThings: how wide): part of the open air comes in (the
	 *  wind, the sea, the rain, the birds less muffled, the room tone quieter), never so much that the room counts as outdoors. */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetOpenAir(float Amount);
	/** No air around the listener (Europa, ULyudEuropaSubsystem): the bed, the far sounds, the steps and the music
	 *  go quiet; what is heard there its own system plays. */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetVacuum(bool bOn) { bVacuum = bOn; }
	UFUNCTION(BlueprintPure, Category = "Sound") bool IsVacuum() const { return bVacuum; }
	/** Far out at sea aboard the motor ship (ULyudCruiseScenery, docs/ship.md): the water round the listener is the open
	 *  sea, not a beach, so no breakers are played (the ship has her own wash); the rest of the bed is as it is. */
	UFUNCTION(BlueprintCallable, Category = "Sound") void SetOpenSea(bool bOn) { bOpenSea = bOn; }
	UFUNCTION(BlueprintPure, Category = "Sound") bool IsOpenSea() const { return bOpenSea; }
	/** Holds the ambient music off (fading the playing cue) while any Owner holds it, the bed and sounds untouched: a
	 *  place playing its own music (ULyudTopiMind in the dunes) calls this. A destroyed Owner lets go by itself. */
	void SetMusicHold(const UObject* Owner, bool bHold);
	/** Text for logs and tests: every input of the bed and the music's state. */
	UFUNCTION(BlueprintCallable, Category = "Sound") FString DebugReport() const;

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FTreeCell { float Leafy = 0.f, Conifer = 0.f; };
	/**
	 * A pool's takes. Nothing is loaded on the game thread at the start (docs/sound.md "Loading"): the takes the asset
	 * registry has (S_<id>_01, _02... in a row) are listed once, then loaded in the background (FStreamableManager): the
	 * groups heard in the first seconds (the club, the diary, the far sounds, the animals, the cable car) at once and first,
	 * the rest of the town's after them, and a group of a place or a pastime the player may never reach (the yacht school,
	 * the ship, Europa, winter play...) by the first Pick that asks for one of its pools (the whole group then follows).
	 * A one-shot of a town pool still loading plays nothing; a lazy pool's first take and a loop's first start wait for
	 * their own pool (RequirePool).
	 */
	struct FPool
	{
		TArray<TObjectPtr<USoundBase>> Sounds;
		/** Each take's level trim (Content/City/sound_gain.json), parallel to Sounds. */
		TArray<float> Gains;
		int32 Last = -1;
		/** Its group (the folder under /Game/Audio, a literal of LoadSounds' table); null for a pool made by LoadPool. */
		const TCHAR* Group = nullptr;
		/** Loaded only when first asked for (and its group with it), not at the start. */
		bool bLazy = false;
		/** Its takes in the asset registry, in order: empty when none is imported (Pick then plays its stand-in). */
		TArray<FSoftObjectPath> TakePaths;
		/** Its background load (null: not asked yet); kept until Deinitialize, so the takes stay referenced. */
		TSharedPtr<FStreamableHandle> Load;
		/** Its takes are in Sounds (FinishPool ran): what follows plays exactly as when everything loaded at the start. */
		bool bLoaded = false;
		/** At most a few of this pool's one-shots at once (made at the first PlayAt; kept by PoolLimits). */
		USoundConcurrency* Limit = nullptr;
		/** The last one-shot: the same pool again within a few hundredths of a second at the same spot is one sound. */
		double LastPlayed = -1.0;
		FVector LastAt = FVector::ZeroVector;
	};
	/** Adds a take to a pool with its trim from SoundGains (the pool's x the take's own). */
	void AddTake(FPool& P, FName Id, int32 N, USoundBase* S);
	/** The pool's takes in the asset registry (ImportedAudio), S_<id>_01.. while they follow on; no failing loads. */
	void FindTakes(const TCHAR* Group, FName Id, TArray<FSoftObjectPath>& OutPaths) const;
	/** Starts the pool's background load if it is not loaded or loading (lyud.Sound.PoolLoad 0: waits for it, as before). */
	void RequestPool(FName Id, FPool& P, int32 Priority);
	/** A pool asked for that is not loaded or loading: it at the head of the queue; a lazy one's group's other pools after
	 *  it (the place is being visited). */
	void AskPool(FName Id, FPool& P);
	/** The pool's takes now: starts its load and waits for it if it is not in yet (a loop's first start: as a lazy pool's
	 *  first take always did; a handful of small sounds, never the whole group). */
	void RequirePool(FName Id, FPool& P);
	/** RequirePool for the pool Id, or for its stand-in when it has no takes (sound_alias.json): what Pick will play. */
	void RequireTakes(FName Id);
	/** The pool's load came in: its takes go into Sounds with their trims, in order (once). */
	void FinishPool(FName Id);
	/** The music cues' and the interface's loads came in. */
	void FinishCues();
	void FinishUISounds();

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TObjectPtr<ULyudAmbienceSynth> Bed;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MusicA;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MusicB;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> RoomTone;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> TownLoop;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> ClubLoops;
	/** Whose sound each of ClubLoops is (the placed person at that station). */
	TArray<TWeakObjectPtr<AActor>> ClubPeople;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> NearAttenuation;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> FarAttenuation;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> RoomAttenuation;
	/** Every sound of /Game/Audio by pool name (S_dog_bark_big_01 -> dog_bark_big). */
	TMap<FName, FPool> Pools;
	/** Music cues and their moods. */
	struct FCue { TObjectPtr<USoundBase> Sound; FName Name; TArray<FName> Moods; float Seconds = 0.f; };
	TArray<FCue> Cues;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> CueRefs;
	/** The sounds of the lazy pools (LoadPool): kept for the GC until UnloadPool. */
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> LazyRefs;
	/** Every package under /Game/Audio the asset registry knows, read once at the start: a take, a cue or an interface
	 *  sound that is not imported is not looked for with a failing load (each a trip to the disk on the game thread). */
	TSet<FName> ImportedAudio;
	bool bAudioIndexed = false;
	/** Whether Path's package is imported (true when the registry could not be read: then it is loaded to find out). */
	bool IsImported(const FString& ObjectPath) const;
	/** The music cues' background load (MU_<mood>_<n> that exist, in LoadSounds' order) and the interface's. */
	TArray<FSoftObjectPath> CuePaths;
	TSharedPtr<FStreamableHandle> CueLoad;
	TArray<FSoftObjectPath> UIPaths;
	TSharedPtr<FStreamableHandle> UILoad;
	/** The lazy groups whose pools have all been asked for. */
	TArray<const TCHAR*> LazyGroupsAsked;
	/** Content/City/sound_alias.json: a sound id the code names that has no pool or no sound yet -> the existing pool that
	 *  stands in for it (Pick, LoadOrStandIn; docs/sound_backlog.md). Read once (LoadAliases), never per frame. */
	TMap<FName, FName> SoundAliases;
	/** Content/City/sound_gain.json (tools/audio_levels.py): a level trim by pool id or by take (<id>_<nn>), read with the
	 *  aliases; folded into FPool::Gains as the takes load. */
	TMap<FName, float> SoundGains;
	/** ... and its "voices": the asset name's start (V_line_<speaker>_) and the trim, the longest first. */
	TArray<TPair<FString, float>> VoiceGains;
	/** ... and its "assets": by the asset's name (S_Blackbird_song_fluty). */
	TMap<FName, float> AssetGains;
	bool bSoundAliasesRead = false;
	void LoadAliases();
	/** The pools' concurrency limits and PlaySoundAt's, for the GC. */
	UPROPERTY(Transient) TArray<TObjectPtr<USoundConcurrency>> PoolLimits;
	UPROPERTY(Transient) TObjectPtr<USoundConcurrency> LooseLimit;
	USoundConcurrency* MakeLimit(int32 MaxCount);

	/** The loops AttachLoop started that are still alive, each with the volume its caller asked for and the multiplier it
	 *  was last given (asked volume x Master x Effects): when the sliders' product changes, every loop still at that
	 *  multiplier gets the new one (a caller that sets its loop's multiplier itself has moved it and is left alone). Weak:
	 *  the callers own and release their loops; dead entries are dropped when the sliders change and before the array grows. */
	struct FHeldLoop { TWeakObjectPtr<UAudioComponent> Loop; float Asked = 1.f; float Given = 0.f; };
	TArray<FHeldLoop> HeldLoops;
	/** Master x Effects as HeldLoops were last given it (-1: none yet). */
	float HeldLoopSliders = -1.f;
	/** Tick, SetVolumes: gives the held loops the sliders' product if it changed since the last time. */
	void FollowLoopSliders();

	// what the bed hears, refreshed at a few Hz
	FVector Listener = FVector::ZeroVector;
	FVector ListenerRight = FVector::RightVector;
	float Outdoors = 0.f;
	float ParamTimer = 0.f, TreeTimer = 0.f, SurfTimer = 0.f, FarTimer = 1.f, ClubTimer = 0.f;
	float Leafy = 0.f, Conifer = 0.f, LeafSeason = 1.f, LeafDry = 0.f;
	bool bHaveShore = false;
	FVector Shore = FVector::ZeroVector;
	/** Water under the listener (a pier's deck, a boat, swimming out): the surf is where the waves break toward the beach,
	 *  and the water slops round the piles below (UpdateSurf). */
	bool bOverWater = false;
	/** The ground underfoot outdoors (LyudAudio::EGround: the steps' sound; UpdateGround), and the built thing it was last
	 *  found on with what that is made of (worked out once per thing, not per step). */
	int32 Ground = 0;
	TWeakObjectPtr<const UPrimitiveComponent> GroundComp;
	int32 GroundItem = INDEX_NONE;
	int32 GroundBuilt = -1;
	void UpdateGround();
	static int32 BuiltGroundOf(const UPrimitiveComponent* Comp, int32 Item);
	/** People out of doors where the town gathers (UpdateCrowds): the promenade's summer evening stroll, the market's
	 *  morning. One loop each at the nearest point of the place, faded in and out. */
	struct FCrowdLoop { TWeakObjectPtr<UAudioComponent> Loop; float Level = 0.f; double FadeEnds = 0.0; };
	FCrowdLoop PromCrowd, MarketCrowd;
	void UpdateCrowds(float Rain, float DayOfYearNow, float HourNow, int32 DayOfWeek);
	void DriveCrowd(FCrowdLoop& Crowd, float Level, const FVector& At);
	/** The town's murmur: when its fade-in ends (no level change cuts into it), and its slow wander (a loop of 20 s heard
	 *  all day: its level drifts a little, so the loop's shape is not what is heard). */
	double TownFadeInEnds = 0.0;
	float TownDrift = 1.f;
	double TownDriftNext = 0.0;
	/** Fills the day's rules' inputs (Private/Audio/SoundscapeDay.h) from the clock, the sky, the weather and the listener.
	 *  A friend, not a member taking LyudAudio::Day::FDayInput: a forward declaration of a nested namespace's type in this
	 *  UCLASS header is not something UHT is known to take. */
	friend struct FLyudSoundscapeDayFill;
	float SurfHeight = 0.f, SurfPeriod = 6.f;
	float Roof = 0.f;
	// the weather's own voices: the umbrella and windows hooks, the air's cooling, the lighthouse, the feet
	float Umbrella = 0.f, NearWindows = 0.f, OpenAir = 0.f;
	double LastWeatherHours = -1e9;
	float LastWeatherTemp = 0.f, TempRate = 0.f;
	bool bLighthouseLooked = false, bHaveLighthouse = false;
	FVector Lighthouse = FVector::ZeroVector;
	/** SetIndoorFloor's (0 not known). */
	int32 IndoorFloor = 0;
	/** SetPlace's: whose it is (weak: a place gone lets go by itself), its floor, space, windows and hush. */
	TWeakObjectPtr<const UObject> PlaceOwner;
	int32 PlaceFloor = 0, PlaceSpace = 0;
	float PlaceWindows = 0.f, PlaceHush = 0.f;
	/** What the steps sound on indoors now (a town room's floor, else the place's, else linoleum) and the room's ring. */
	int32 FloorNow() const;
	int32 SpaceNow() const;
	/** SetPassage's holders. */
	TArray<TWeakObjectPtr<const UObject>> Passages;
	/** The club's people: each one's pool (a new take every burst), when the next burst may start, its level; the room
	 *  tone's slow wander and when its fade-in ends (no level change cuts into it). */
	TArray<FName> ClubPools;
	TArray<double> ClubNext;
	double ClubToneFadeInEnds = 0.0;
	float ClubToneDrift = 1.f;
	double ClubToneDriftNext = 0.0;
	float StrideLeft = 0.3f;
	bool bLeftFoot = false;
	bool bBirdFlying = false;
	bool bVacuum = false;
	bool bOpenSea = false;
	/** NoteVoice's lines still playing (a handful at most) and how far the mix has made room for them, 0..1, eased. */
	TArray<TWeakObjectPtr<UAudioComponent>> Voices;
	float VoiceDuck = 0.f;
	bool bMenuPaused = false;
	/** The level the current music cue was last asked for, and when its fade-in ends (no level change cuts into it). */
	float MusicLevel = -1.f;
	double MusicFadeInEnds = 0.0;
	/** Every tenth of a second: the voice duck, and the music's level following the sliders, the duck and the menu. */
	void UpdateMusicLevel(float DeltaTime);
	/** The level the music is asked for now: the sliders, a voice's duck, the menu, under water. */
	float MusicTarget() const;
	/** The camera under water: the music comes through it low-passed and lower. */
	bool bMusicUnder = false;
	/** A mood the moment asks for but has not held long enough to change the music (a step through a door and back). */
	FName PendingMood;
	double PendingMoodSince = 0.0;
	/** Some holder held the music off at the last update (SetMusicHold). */
	bool bMusicWasHeld = false;
	/** The interface's sounds by ELyudUISound (null: not imported, silent), loaded at the start; when each last played
	 *  (real seconds: the menu pauses the world's clock), the last press, the slider's last twentieth. */
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> UISounds;
	UPROPERTY(Transient) TObjectPtr<USoundConcurrency> UILimit;
	double UILast[16] = {};   // (16: room for every ELyudUISound, checked in LoadUISounds)
	double UIPressLast = 0.0;
	double UIToastLast = 0.0;
	int32 UISliderStep = -1;
	FDelegateHandle UIFocusHandle;
	void LoadUISounds();
	void PlayUIKind(ELyudUISound Kind, float Value);
	/** The rooms' reverbs by floor (1 boards .. 4 carpet), made once; which is on (-1: none, outdoors; -2: not set yet, so
	 *  the first update also clears one an earlier world left on the audio device). The effects played in a room (doors,
	 *  its things, its one-shots) ring in it; the music, the bed and the interface are 2D and stay dry. */
	UPROPERTY(Transient) TArray<TObjectPtr<UReverbEffect>> RoomReverbs;
	int32 RoomReverbOn = -2;
	void UpdateRoomReverb();
	/** SetMusicHold's holders. */
	TArray<TWeakObjectPtr<const UObject>> MusicHolds;
	TMap<FIntPoint, FTreeCell> TreeGrid;
	bool bTreeGridBuilt = false;
	float LastWind = 0.f, LastGust = 0.f;
	double PlayTime = 0.0;
	TMap<FName, double> NextFar;
	int32 AnimalSoundsThisSecond = 0;
	double AnimalSecond = 0.0;

	// music
	FName Mood;
	FName CurrentCue;
	TArray<FName> RecentCues;
	bool bMusicOnA = true;
	double CueEnds = 0.0;
	double SilenceUntil = 8.0;
	double FadingOutUntil = 0.0;

	void Start(UWorld& World);
	void LoadSounds();
	void BuildTreeGrid();
	void UpdateListener();
	void UpdateTrees();
	void UpdateSurf();
	void UpdateBed();
	void UpdateFar(float DeltaTime);
	void UpdateWeatherVoices(LyudAudio::FAmbienceParams& P, const LyudWeather::FWeatherState& S, const ALyudSea* Sea);
	void UpdateSteps(float DeltaTime);
	void UpdateClub();
	void UpdateMusic();
	FName ComputeMood() const;
	/** A take of the pool (or of its stand-in), never the same twice running; OutGain: its level trim. */
	USoundBase* Pick(FName Pool, float* OutGain = nullptr);
	/** Pick for a one-shot: also the pool, for its limit and the double-trigger guard. */
	USoundBase* PickPool(FName Pool, float& OutGain, FPool*& OutPool);
	void PlayAt(FName Pool, const FVector& Where, float Volume, USoundAttenuation* Attenuation, float PitchJitter = 0.04f);
	float PanOf(const FVector& Where) const;
	float SunAltitude() const;
	float DayOfYear() const;

	UFUNCTION() void OnAnimalEvent(int32 AnimalId, FName Event);
	UFUNCTION() void OnLightning(FVector Location, float DistanceFromViewM);
};

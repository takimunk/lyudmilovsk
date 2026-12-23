#include "Audio/LyudSoundscape.h"
#include "Dev/LyudSoundLog.h"
#include "LyudMath.h"
#include "Sky/LyudSkyFind.h"

#include "Animals/AnimalLife.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Birds/BirdPawn.h"
#include "Camera/PlayerCameraManager.h"
#include "City/LyudPublicSpaces.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LandscapeProxy.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "Animation/SkeletalMeshActor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"
#include "LyudAmbienceSynth.h"
#include "SoundscapeDay.h"
#include "SoundscapePlaces.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "People/LyudStreetLife.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralPlant.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sea/LyudSea.h"
#include "Sky/LyudSky.h"
#include "Terrain/LyudTerrain.h"
#include "Topi/LyudTopi.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/ReverbEffect.h"
#include "South/LyudLighthouse.h"
#include "Transport/LyudTransport.h"
#include "Weather/LyudRainFog.h"
#include "Weather/LyudWeather.h"
#include "Weather/LyudWind.h"
#include "Winter/LyudWinter.h"
#include "../Weather/WeatherModel.h"

namespace
{
	TAutoConsoleVariable<int32> CVarSound(TEXT("lyud.Sound"), 1, TEXT("The world's sound and music (ULyudSoundscapeSubsystem): 1 on, 0 silent (for A/B)."));
	TAutoConsoleVariable<int32> CVarMusic(TEXT("lyud.Music"), 1, TEXT("1: ambient music between silences; 0: none."));
	TAutoConsoleVariable<float> CVarMusicGap(TEXT("lyud.Music.Gap"), 1.f, TEXT("Scale on the silences between music cues (0.1 = almost back to back)."));
	TAutoConsoleVariable<FString> CVarMusicMood(TEXT("lyud.Music.Mood"), TEXT(""), TEXT("Force the music's mood (club, dawn, day, dusk, night, rain, storm, snow, sea, flight); empty = by the moment."));
	TAutoConsoleVariable<int32> CVarSoundscapeDebug(TEXT("lyud.Sound.Debug"), 0, TEXT("1: print what the soundscape hears on screen."));
	TAutoConsoleVariable<int32> CVarSteps(TEXT("lyud.Sound.Steps"), 1, TEXT("1: the player's footsteps (outdoors snow, slush, puddles, ice, earth; indoors the room's floor); 0: none."));
	TAutoConsoleVariable<float> CVarUmbrella(TEXT("lyud.Sound.Umbrella"), -1.f, TEXT("Force an umbrella over the listener 0..1 (rain drums on it); -1 = as SetUmbrella says."));
	TAutoConsoleVariable<float> CVarWindows(TEXT("lyud.Sound.Windows"), -1.f, TEXT("Force windows near the listener indoors 0..1 (rain ticks on the glass); -1 = as SetNearWindows says."));
	TAutoConsoleVariable<FString> CVarForce(TEXT("lyud.Sound.Force"), TEXT(""),
		TEXT("Force the weather voices' inputs (tests): \"Hail=0.8 Melt=1 Glaze=1 Drip=1 IceRate=-1.5 Puddles=1 FogSignal=1\"; empty = from the weather."));
	TAutoConsoleVariable<int32> CVarRoomReverb(TEXT("lyud.Sound.Reverb"), 1, TEXT("1: indoors the effects ring in the room (a reverb by its floor: boards, tiles, linoleum, carpet); 0: dry (A/B)."));
	TAutoConsoleVariable<int32> CVarBed(TEXT("lyud.Sound.Bed"), 1, TEXT("1: the procedural outdoor bed (wind, leaves, surf, rain, crickets, thunder); 0: off."));
	TAutoConsoleVariable<int32> CVarPoolLoad(TEXT("lyud.Sound.PoolLoad"), 1,
		TEXT("How the soundscape's pools load (read at a world's start; docs/sound.md \"Loading\"): 1 in the background, the first ")
		TEXT("seconds' groups first, the town's after them, a place's or a pastime's on first use; 2 as 1 but the town's too on ")
		TEXT("first use (less memory); 0 everything the old way, on the game thread at the start (A/B)."));

	FAutoConsoleCommandWithWorld NextCommand(TEXT("lyud.Music.Next"), TEXT("Play a music cue for the current mood now."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ULyudSoundscapeSubsystem* S = ULyudSoundscapeSubsystem::Get(World))
			{
				S->PlayNextCue();
			}
		}));

	// recording the game's own mix (tests, unreal/scripts/test_audio.py): what the player would hear, to WAV
	FAutoConsoleCommandWithWorld RecordCommand(TEXT("lyud.Sound.Record"), TEXT("Start recording the game's audio output."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			UAudioMixerBlueprintLibrary::StartRecordingOutput(World, 0.f);
		}));
	FAutoConsoleCommandWithWorldAndArgs SaveCommand(TEXT("lyud.Sound.SaveRecording"),
		TEXT("Stop recording and write it: lyud.Sound.SaveRecording <name> <absolute dir> -> <dir>/<name>.wav"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Name = Args.Num() > 0 ? Args[0] : TEXT("recording");
			const FString Dir = Args.Num() > 1 ? Args[1] : FPaths::ProjectSavedDir() / TEXT("AudioTest");
			UAudioMixerBlueprintLibrary::StopRecordingOutput(World, EAudioRecordingExportType::WavFile, Name, Dir);
		}));

	const TCHAR* Moods[] = { TEXT("club"), TEXT("dawn"), TEXT("day"), TEXT("dusk"), TEXT("night"), TEXT("rain"), TEXT("storm"), TEXT("snow"), TEXT("sea"), TEXT("flight") };

	/** Where a mood borrows cues from when its own have all just played (or it has none). */
	TArray<FName> MoodFallbacks(FName M)
	{
		static const TMap<FName, TArray<FName>> Map = {
			{ TEXT("dawn"), { TEXT("day"), TEXT("sea") } },
			{ TEXT("day"), { TEXT("dawn"), TEXT("sea") } },
			{ TEXT("sea"), { TEXT("day"), TEXT("dawn") } },
			{ TEXT("dusk"), { TEXT("night"), TEXT("day") } },
			{ TEXT("night"), { TEXT("dusk"), TEXT("snow") } },
			{ TEXT("snow"), { TEXT("night") } },
			{ TEXT("rain"), { TEXT("night"), TEXT("dusk") } },
			{ TEXT("storm"), { TEXT("rain") } },
			{ TEXT("club"), { TEXT("night") } },
			{ TEXT("flight"), { TEXT("day") } },
		};
		const TArray<FName>* F = Map.Find(M);
		return F ? *F : TArray<FName>();
	}

	/** 0 at A .. 1 at B, either way round (UE's FMath::SmoothStep is 0 for any X under A, so it can't go downhill). */
	const TCHAR* Conifers[] = { TEXT("ScotsPine"), TEXT("DunePine"), TEXT("NorwaySpruce"), TEXT("Juniper"), TEXT("SiberianDwarfPine") };
	bool SoundscapeIsConifer(FName Species)
	{
		for (const TCHAR* C : Conifers)
		{
			if (Species == FName(C))
			{
				return true;
			}
		}
		return false;
	}
	/** Aspens and poplars tremble in the least air. */
	float LeafLoudness(FName Species)
	{
		const FString S = Species.ToString();
		return S.Contains(TEXT("Aspen")) || S.Contains(TEXT("Poplar")) ? 1.6f : 1.f;
	}

	constexpr float SoundscapeTreeCell = 2000.f;   // cm

}

ULyudSoundscapeSubsystem* ULyudSoundscapeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudSoundscapeSubsystem>() : nullptr;
}

bool ULyudSoundscapeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULyudSoundscapeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudSoundscapeSubsystem, STATGROUP_Tickables);
}

void ULyudSoundscapeSubsystem::SetVolumes(float Master, float Ambience, float Music, float Effects)
{
	MasterVolume = FMath::Clamp(Master, 0.f, 1.f);
	AmbienceVolume = FMath::Clamp(Ambience, 0.f, 1.f);
	MusicVolume = FMath::Clamp(Music, 0.f, 1.f);
	EffectsVolume = FMath::Clamp(Effects, 0.f, 1.f);
	// (at once: the menu that moves the sliders may hold the world's tick)
	FollowLoopSliders();
}

void ULyudSoundscapeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld() && InWorld.GetNetMode() != NM_DedicatedServer)
	{
		Start(InWorld);
	}
}

void ULyudSoundscapeSubsystem::Deinitialize()
{
	if (UIFocusHandle.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnFocusChanging().Remove(UIFocusHandle);
	}
	UIFocusHandle.Reset();
	// the reverb lives on the audio device, not in the world: let go of this world's (its effect objects go with it)
	if (RoomReverbOn >= 0)
	{
		UGameplayStatics::DeactivateReverbEffect(this, TEXT("LyudRoom"));
		RoomReverbOn = -1;
	}
	if (Holder)
	{
		Holder->Destroy();
		Holder = nullptr;
	}
	// the background loads: one still running is called off (its callback never comes), the done ones let go of their
	// sounds; what the pools and the cue lists held goes with them
	auto LetGo = [](TSharedPtr<FStreamableHandle>& Handle)
	{
		if (Handle.IsValid())
		{
			if (Handle->IsLoadingInProgress())
			{
				Handle->CancelHandle();
			}
			else
			{
				Handle->ReleaseHandle();
			}
			Handle.Reset();
		}
	};
	for (TPair<FName, FPool>& Entry : Pools)
	{
		LetGo(Entry.Value.Load);
	}
	LetGo(CueLoad);
	LetGo(UILoad);
	Pools.Reset();
	Cues.Reset();
	CueRefs.Reset();
	LazyRefs.Reset();
	UISounds.Reset();
	ImportedAudio.Reset();
	CuePaths.Reset();
	UIPaths.Reset();
	LazyGroupsAsked.Reset();
	Super::Deinitialize();
}

void ULyudSoundscapeSubsystem::Start(UWorld& World)
{
	FActorSpawnParameters Params;
	Params.Name = MakeUniqueObjectName(&World, AActor::StaticClass(), TEXT("LyudSoundscape"));
	Params.ObjectFlags |= RF_Transient;
	Holder = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Holder)
	{
		return;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();

	Bed = NewObject<ULyudAmbienceSynth>(Holder, TEXT("Bed"));
	Bed->SetupAttachment(Root);
	// heard under the pause menu, muffled (SetMenuPause): paused with the world it stopped dead the moment Esc was pressed
	Bed->bIsUISound = true;
	Bed->RegisterComponent();
	Bed->Start();

	auto Make2D = [this, Root](const TCHAR* Name)
	{
		UAudioComponent* A = NewObject<UAudioComponent>(Holder, Name);
		A->SetupAttachment(Root);
		A->bAutoActivate = false;
		A->bAllowSpatialization = false;
		A->bIsUISound = false;
		A->RegisterComponent();
		return A;
	};
	MusicA = Make2D(TEXT("MusicA"));
	MusicB = Make2D(TEXT("MusicB"));
	// the music goes on under the pause menu, lower (SetMenuPause), instead of freezing mid-phrase with the world
	MusicA->bIsUISound = true;
	MusicB->bIsUISound = true;
	TownLoop = Make2D(TEXT("TownLoop"));
	RoomTone = Make2D(TEXT("RoomTone"));

	// a close sound (a bark, a meow): full up to 3 m, natural fall-off to ~80 m, the top fades with distance
	NearAttenuation = NewObject<USoundAttenuation>(this);
	{
		FSoundAttenuationSettings& A = NearAttenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(300.f, 0.f, 0.f);
		A.FalloffDistance = 8000.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = 1000.f;
		A.LPFRadiusMax = 8000.f;
	}
	// a far sound placed a few hundred metres off in its direction: no fall-off of its own (it was made distant)
	FarAttenuation = NewObject<USoundAttenuation>(this);
	{
		FSoundAttenuationSettings& A = FarAttenuation->Attenuation;
		A.bAttenuate = false;
		A.bSpatialize = true;
		A.NonSpatializedRadiusStart = 0.f;
		A.NonSpatializedRadiusEnd = 0.f;
	}
	// a thing in a room (a keyboard, a console): heard across the room, gone two rooms away
	RoomAttenuation = NewObject<USoundAttenuation>(this);
	{
		FSoundAttenuationSettings& A = RoomAttenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(150.f, 0.f, 0.f);
		A.FalloffDistance = 1600.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	}

	LoadSounds();
	LoadUISounds();
	// the focus moving between a screen's items by the keys or a pad ticks (a click's focus does not: the click sounds;
	// nor the game putting the focus somewhere)
	if (FSlateApplication::IsInitialized())
	{
		const TWeakObjectPtr<ULyudSoundscapeSubsystem> WeakScape(this);
		UIFocusHandle = FSlateApplication::Get().OnFocusChanging().AddLambda(
			[WeakScape](const FFocusEvent& FocusEvent, const FWeakWidgetPath&, const TSharedPtr<SWidget>& OldFocus, const FWidgetPath&, const TSharedPtr<SWidget>& NewFocus)
			{
				ULyudSoundscapeSubsystem* Scape = WeakScape.Get();
				if (Scape && FocusEvent.GetCause() == EFocusCause::Navigation && NewFocus.IsValid() && NewFocus != OldFocus)
				{
					Scape->PlayUIKind(ELyudUISound::Tick, -1.f);
				}
			});
	}

	if (UAnimalLifeSubsystem* Animals = World.GetSubsystem<UAnimalLifeSubsystem>())
	{
		Animals->OnAnimalEvent.AddDynamic(this, &ULyudSoundscapeSubsystem::OnAnimalEvent);
	}
	if (ULyudWeatherSubsystem* Weather = World.GetSubsystem<ULyudWeatherSubsystem>())
	{
		Weather->OnLightning.AddDynamic(this, &ULyudSoundscapeSubsystem::OnLightning);
	}
}

void ULyudSoundscapeSubsystem::LoadSounds()
{
	LoadAliases();
	// what is imported under /Game/Audio, from the asset registry once: every take, cue and interface sound below is
	// looked up here, not with a LoadObject that fails (a pool of three takes was four loads, the fourth a miss; the
	// music's 90 names a few dozen misses; nine interface sounds not made yet nine more)
	if (IAssetRegistry* Registry = IAssetRegistry::Get())
	{
		TArray<FAssetData> AudioAssets;
		Registry->GetAssetsByPath(FName(TEXT("/Game/Audio")), AudioAssets, true);
		// an uncooked -game (bench, soak, offscreen tests) may start before the registry's background scan reached the
		// folder: scan it once, as ULyudPrefetch does (a cooked game has the whole registry from the start)
		bool bScanned = false;
		if ((AudioAssets.IsEmpty() || Registry->IsLoadingAssets()) && !GIsEditor && !FPlatformProperties::RequiresCookedData())
		{
			bScanned = true;
			Registry->ScanPathsSynchronous({ TEXT("/Game/Audio") });
			AudioAssets.Reset();
			Registry->GetAssetsByPath(FName(TEXT("/Game/Audio")), AudioAssets, true);
		}
		ImportedAudio.Reserve(AudioAssets.Num());
		for (const FAssetData& Asset : AudioAssets)
		{
			ImportedAudio.Add(Asset.PackageName);
		}
		// (an editor still scanning at a play's start: not trusted, every name is tried as before)
		bAudioIndexed = ImportedAudio.Num() > 0 && (bScanned || !Registry->IsLoadingAssets());
		UE_LOG(LogTemp, Log, TEXT("Soundscape: %d sounds under /Game/Audio"), ImportedAudio.Num());
	}
	// pools: /Game/Audio/<group>/S_<id>_<nn>, the ids of audio/sounds.json
	static const TCHAR* Groups[][2] = {
		{ TEXT("Animals"), TEXT("dog_bark_big") }, { TEXT("Animals"), TEXT("dog_bark_medium") }, { TEXT("Animals"), TEXT("dog_bark_laika") },
		{ TEXT("Animals"), TEXT("dog_growl") }, { TEXT("Animals"), TEXT("dog_whine") }, { TEXT("Animals"), TEXT("dog_bark_far") },
		{ TEXT("Animals"), TEXT("cat_meow") }, { TEXT("Animals"), TEXT("cat_purr") }, { TEXT("Animals"), TEXT("cat_hiss") },
		{ TEXT("Animals"), TEXT("dog_bark_happy") }, { TEXT("Animals"), TEXT("collar_jingle") },   // Maru: her glad bark, her tag
		{ TEXT("Far"), TEXT("ship_horn_far") }, { TEXT("Far"), TEXT("foghorn_far") }, { TEXT("Far"), TEXT("buoy_bell") }, { TEXT("Far"), TEXT("town_far") },
		{ TEXT("Club"), TEXT("club_room_tone") }, { TEXT("Club"), TEXT("keyboard_typing") }, { TEXT("Club"), TEXT("mouse_clicks") },
		{ TEXT("Club"), TEXT("console_game_far") }, { TEXT("Club"), TEXT("vending_hum") }, { TEXT("Club"), TEXT("vending_drop") },
		// the weekend fair (ALyudFunfair; tools/funfair_sounds.py): the barrel organ's loop and its evening tune, the keeper's bell
		{ TEXT("Funfair"), TEXT("wfair_organ") }, { TEXT("Funfair"), TEXT("wfair_organ_eve") }, { TEXT("Funfair"), TEXT("wfair_bell") },
		// the bicycle rounds (ULyudRounds; tools/rounds_sounds.py): a flat's doorbell rung, a paper landing on a step
		{ TEXT("Rounds"), TEXT("door_bell") }, { TEXT("Rounds"), TEXT("paper_land") },
		// nature (tools/nature_sounds.py): the orchard's hives, the reed's frogs (sound_points.json), leaves raked (act street_rake)
		{ TEXT("Nature"), TEXT("bees_hive") }, { TEXT("Nature"), TEXT("frogs_reed") }, { TEXT("Nature"), TEXT("leaves_rustle") },
		// ... the lane's crowd, the caramel pan and the floss drum (its "emitters"), the chain swing's drive and chains, the
		// boats' creaks; the hoopla's and the tin cans' acts (tools/city/content/x_wfair.json)
		{ TEXT("Funfair"), TEXT("wfair_crowd") }, { TEXT("Funfair"), TEXT("wfair_sizzle") }, { TEXT("Funfair"), TEXT("wfair_floss") },
		{ TEXT("Funfair"), TEXT("wfair_motor") }, { TEXT("Funfair"), TEXT("wfair_chains") }, { TEXT("Funfair"), TEXT("wfair_creak") },
		{ TEXT("Funfair"), TEXT("wfair_rings") }, { TEXT("Funfair"), TEXT("wfair_cans") },
		// the cable car (ULyudTransportSubsystem plays them through PlayEffect / AttachLoop)
		{ TEXT("Transport"), TEXT("cabin_motor") }, { TEXT("Transport"), TEXT("cabin_sheave") }, { TEXT("Transport"), TEXT("cabin_door") },
		{ TEXT("Transport"), TEXT("station_chime") }, { TEXT("Transport"), TEXT("station_wheel") }, { TEXT("Transport"), TEXT("lift_start") },
		{ TEXT("Transport"), TEXT("lift_ding") }, { TEXT("Transport"), TEXT("lift_hum") }, { TEXT("Transport"), TEXT("lift_doors") },
		{ TEXT("Transport"), TEXT("station_hall") },
		// the town's interiors (ULyudCityThings: an act's sound, a room tone; audio/sounds.json group "city")
		{ TEXT("City"), TEXT("air_rifle") }, { TEXT("City"), TEXT("ball_bounce") }, { TEXT("City"), TEXT("bicycle_bell") },
		{ TEXT("City"), TEXT("bike_whirr") }, { TEXT("City"), TEXT("billiard_click") }, { TEXT("City"), TEXT("birds_morning") },
		{ TEXT("City"), TEXT("brush_strokes") }, { TEXT("City"), TEXT("camera_flash") }, { TEXT("City"), TEXT("chalk") },
		{ TEXT("City"), TEXT("chess_piece") }, { TEXT("City"), TEXT("choir_hum") }, { TEXT("City"), TEXT("clock_tick") },
		{ TEXT("City"), TEXT("dart_thud") }, { TEXT("City"), TEXT("drawer_slide") }, { TEXT("City"), TEXT("dryer_hum") },
		{ TEXT("City"), TEXT("fire_crackle") }, { TEXT("City"), TEXT("foosball_rattle") }, { TEXT("City"), TEXT("footsteps_run") },
		{ TEXT("City"), TEXT("hanger_clink") }, { TEXT("City"), TEXT("jukebox_click") }, { TEXT("City"), TEXT("kettle_whistle") },
		{ TEXT("City"), TEXT("mat_thud") }, { TEXT("City"), TEXT("mic_feedback") }, { TEXT("City"), TEXT("morse_beep") },
		{ TEXT("City"), TEXT("music_box") }, { TEXT("City"), TEXT("paper_tear") }, { TEXT("City"), TEXT("pencil_scratch") },
		{ TEXT("City"), TEXT("phone_dial") }, { TEXT("City"), TEXT("piano_chord") }, { TEXT("City"), TEXT("pingpong_ball") },
		{ TEXT("City"), TEXT("plane_wood") }, { TEXT("City"), TEXT("projector_whirr") }, { TEXT("City"), TEXT("radio_tune") },
		{ TEXT("City"), TEXT("ring_clink") }, { TEXT("City"), TEXT("sack_rustle") }, { TEXT("City"), TEXT("scale_clunk") },
		{ TEXT("City"), TEXT("school_bell") }, { TEXT("City"), TEXT("scissors") }, { TEXT("City"), TEXT("sewing_rattle") },
		{ TEXT("City"), TEXT("sheets_rustle") }, { TEXT("City"), TEXT("slide_click") }, { TEXT("City"), TEXT("stage_curtain") },
		{ TEXT("City"), TEXT("stamp_thump") }, { TEXT("City"), TEXT("steam_hiss") }, { TEXT("City"), TEXT("tap_water") },
		{ TEXT("City"), TEXT("tape_hiss") }, { TEXT("City"), TEXT("ticket_punch") }, { TEXT("City"), TEXT("train_clack") },
		{ TEXT("City"), TEXT("tv_hiss") }, { TEXT("City"), TEXT("vinyl_crackle") }, { TEXT("City"), TEXT("waltz") },
		{ TEXT("City"), TEXT("washer_hum") }, { TEXT("City"), TEXT("water_sip") }, { TEXT("City"), TEXT("weights_clank") },
		{ TEXT("City"), TEXT("wheel_hum") }, { TEXT("City"), TEXT("whistle_short") }, { TEXT("City"), TEXT("wind_soft") },
		{ TEXT("City"), TEXT("wood_creak") },
		// the punching bag and the pool (acts punching_bag, pool; tools/acts_sounds.py makes them with the gym's others)
		{ TEXT("City"), TEXT("bag_punch") }, { TEXT("City"), TEXT("pool_splash") },
		// tools/town_sounds.py: the store's tannoy, a radio through a wall (the tones store_floor and flat_radio)
		{ TEXT("City"), TEXT("tannoy_chime") }, { TEXT("City"), TEXT("radio_wall") },
		// the Rassvet's newsreel (ULyudCinema): the hall laughing at a silent comedy
		{ TEXT("City"), TEXT("cinema_laugh") },
		// the station's departure board flapping (ALyudStationHall; audio/sounds.json "board_flap": plays once made)
		{ TEXT("City"), TEXT("board_flap") },
		// Europa (ALyudAirlock, ULyudEuropaSubsystem) and every ladder's grip (ULyudLadderComponent::GripSound): their
		// PlayEffect pools; the assets were imported but never pooled, so they played nothing
		{ TEXT("Europa"), TEXT("hatch_open") }, { TEXT("Europa"), TEXT("hatch_close") }, { TEXT("Europa"), TEXT("airlock_beep") },
		{ TEXT("Europa"), TEXT("airlock_fill") }, { TEXT("Europa"), TEXT("airlock_drain") }, { TEXT("Europa"), TEXT("europa_step") },
		{ TEXT("Europa"), TEXT("europa_breath") }, { TEXT("Europa"), TEXT("ladder_step") },
		// stand-ins for the town's acts (tools/city/content/talk.json "sound_alias"): a bike's freewheel, a rail joint's clack,
		// the level crossing's electric bell (the bike and the train load their own copies by path)
		{ TEXT("Bikes"), TEXT("freewheel") }, { TEXT("Railway"), TEXT("joint") }, { TEXT("Railway"), TEXT("xing_bell") },
		// the diary (ULyudGameScreen: taken out, opened, a page turned, shut)
		{ TEXT("Diary"), TEXT("diary_take") }, { TEXT("Diary"), TEXT("diary_open") }, { TEXT("Diary"), TEXT("diary_close") },
		{ TEXT("Diary"), TEXT("diary_page") }, { TEXT("Diary"), TEXT("diary_pages") },
		// swimming and diving (ULyudSwimComponent)
		{ TEXT("Swim"), TEXT("swim_stroke") }, { TEXT("Swim"), TEXT("swim_dive") }, { TEXT("Swim"), TEXT("swim_surface") },
		{ TEXT("Swim"), TEXT("swim_inhale") }, { TEXT("Swim"), TEXT("swim_bubbles") }, { TEXT("Swim"), TEXT("swim_underwater") },
		{ TEXT("Swim"), TEXT("swim_choke") }, { TEXT("Swim"), TEXT("swim_gasp") }, { TEXT("Swim"), TEXT("swim_cough") },
		// food in the hand (ULyudFoodSubsystem: a bite by what it is, chewing, a swallow, the paper it comes in)
		{ TEXT("Food"), TEXT("food_bite_crisp") }, { TEXT("Food"), TEXT("food_bite_soft") }, { TEXT("Food"), TEXT("food_bite_squeak") },
		{ TEXT("Food"), TEXT("food_bite_chewy") }, { TEXT("Food"), TEXT("food_bite_crunch") }, { TEXT("Food"), TEXT("food_chew") },
		{ TEXT("Food"), TEXT("food_swallow") }, { TEXT("Food"), TEXT("food_wrap") },
		// cigarettes (ULyudSmoking: the pack, the lighter, a drag, a breath out, a butt)
		{ TEXT("Smoking"), TEXT("pack_open") }, { TEXT("Smoking"), TEXT("lighter_flick") }, { TEXT("Smoking"), TEXT("cig_drag") },
		{ TEXT("Smoking"), TEXT("smoke_exhale") }, { TEXT("Smoking"), TEXT("cig_putout") },
		// fishing (ULyudFishing: the cast, the float, the reel, the line, the fish)
		{ TEXT("Fishing"), TEXT("rod_swish") }, { TEXT("Fishing"), TEXT("float_plop") }, { TEXT("Fishing"), TEXT("reel_click") },
		{ TEXT("Fishing"), TEXT("reel_drag") }, { TEXT("Fishing"), TEXT("line_snap") }, { TEXT("Fishing"), TEXT("fish_splash") },
		{ TEXT("Fishing"), TEXT("fish_flap") }, { TEXT("Fishing"), TEXT("fish_bag") },
		// the restaurant «Янтарь» (ALyudRestaurant: china and cutlery, the pass's bell, the kitchen and the room, its quiet music)
		{ TEXT("Restaurant"), TEXT("rest_plate") }, { TEXT("Restaurant"), TEXT("rest_clink") }, { TEXT("Restaurant"), TEXT("rest_glass") },
		{ TEXT("Restaurant"), TEXT("rest_pour") }, { TEXT("Restaurant"), TEXT("rest_bell") }, { TEXT("Restaurant"), TEXT("rest_sizzle") },
		{ TEXT("Restaurant"), TEXT("rest_kitchen") }, { TEXT("Restaurant"), TEXT("rest_room") }, { TEXT("Restaurant"), TEXT("rest_music") },
		{ TEXT("Restaurant"), TEXT("rest_door") }, { TEXT("Restaurant"), TEXT("rest_menu") }, { TEXT("Restaurant"), TEXT("rest_tray") },
		{ TEXT("Restaurant"), TEXT("rest_coins") },
		// the North (ALyudFumarole, ALyudCampfire: tools/north_sounds.py): a vent's hiss, mud plopping, a spring simmering, the camp's fire
		{ TEXT("North"), TEXT("north_vent") }, { TEXT("North"), TEXT("north_mudpot") }, { TEXT("North"), TEXT("north_spring") },
		{ TEXT("North"), TEXT("north_campfire") },
		// Topi (ULyudTopiMind: the heartbeat as the place presses on him, the river Ural's hum at night)
		{ TEXT("Topi"), TEXT("topi_heart") }, { TEXT("Topi"), TEXT("ural_hum") },
		// the town radio «Волна Людмиловска» (ULyudMusic, tools/music/sounds.py): the call sign, the time pips, the hiss off air
		{ TEXT("Radio"), TEXT("radio_chime") }, { TEXT("Radio"), TEXT("radio_pips") }, { TEXT("Radio"), TEXT("radio_static") },
		// winter play (ULyudWinterPlay, tools/winter_play/sounds.py): skates on the pond's ice, the banya, snowballs
		{ TEXT("Winter"), TEXT("skate_stroke") }, { TEXT("Winter"), TEXT("skate_stop") }, { TEXT("Winter"), TEXT("ice_crack") },
		{ TEXT("Winter"), TEXT("ice_fall") }, { TEXT("Winter"), TEXT("banya_ladle") }, { TEXT("Winter"), TEXT("venik_swish") },
		{ TEXT("Winter"), TEXT("banya_door") }, { TEXT("Winter"), TEXT("snow_scoop") }, { TEXT("Winter"), TEXT("snowball_throw") },
		{ TEXT("Winter"), TEXT("snowball_hit") }, { TEXT("Winter"), TEXT("snow_pat") },
		// the yacht school (tools/sailing/sounds.py; mixing by LyudSail::Sound, Private/Sailing/SailSound.h): sails, rigging,
		// hull and water, the shore, signals, the launch's outboard, the pier's crowd
		{ TEXT("Sailing"), TEXT("sail_luff_light") }, { TEXT("Sailing"), TEXT("sail_luff_mid") },
		{ TEXT("Sailing"), TEXT("sail_luff_hard") }, { TEXT("Sailing"), TEXT("sail_fill") },
		{ TEXT("Sailing"), TEXT("sail_gybe_slam") }, { TEXT("Sailing"), TEXT("sail_leech") },
		{ TEXT("Sailing"), TEXT("sail_batten_pop") }, { TEXT("Sailing"), TEXT("sail_halyard_light") },
		{ TEXT("Sailing"), TEXT("sail_halyard_fresh") }, { TEXT("Sailing"), TEXT("sail_halyard_slap") },
		{ TEXT("Sailing"), TEXT("sail_halyard_chorus_light") }, { TEXT("Sailing"), TEXT("sail_halyard_chorus_fresh") },
		{ TEXT("Sailing"), TEXT("sail_block_click") }, { TEXT("Sailing"), TEXT("sail_block_run") },
		{ TEXT("Sailing"), TEXT("sail_sheet_run") }, { TEXT("Sailing"), TEXT("sail_cleat_snap") },
		{ TEXT("Sailing"), TEXT("sail_rope_creak") }, { TEXT("Sailing"), TEXT("sail_mast_creak") },
		{ TEXT("Sailing"), TEXT("sail_rudder_knock") }, { TEXT("Sailing"), TEXT("sail_dagger_down") },
		{ TEXT("Sailing"), TEXT("sail_dagger_up") }, { TEXT("Sailing"), TEXT("sail_hull_ghost") },
		{ TEXT("Sailing"), TEXT("sail_hull_chuckle") }, { TEXT("Sailing"), TEXT("sail_hull_plane") },
		{ TEXT("Sailing"), TEXT("sail_hull_hum") }, { TEXT("Sailing"), TEXT("sail_wave_slap_small") },
		{ TEXT("Sailing"), TEXT("sail_wave_slap_large") }, { TEXT("Sailing"), TEXT("sail_spray") },
		{ TEXT("Sailing"), TEXT("sail_cockpit_slosh") }, { TEXT("Sailing"), TEXT("sail_bail") },
		{ TEXT("Sailing"), TEXT("sail_capsize") }, { TEXT("Sailing"), TEXT("sail_hit_water") },
		{ TEXT("Sailing"), TEXT("sail_climb_in") }, { TEXT("Sailing"), TEXT("sail_ground_scrape") },
		{ TEXT("Sailing"), TEXT("sail_bump_plastic") }, { TEXT("Sailing"), TEXT("sail_bump_wood") },
		{ TEXT("Sailing"), TEXT("sail_trolley_boards") }, { TEXT("Sailing"), TEXT("sail_trolley_sand") },
		{ TEXT("Sailing"), TEXT("sail_hull_drag") }, { TEXT("Sailing"), TEXT("sail_hose") },
		{ TEXT("Sailing"), TEXT("sail_sail_roll") }, { TEXT("Sailing"), TEXT("sail_mast_step") },
		{ TEXT("Sailing"), TEXT("sail_boathouse_open") }, { TEXT("Sailing"), TEXT("sail_boathouse_close") },
		{ TEXT("Sailing"), TEXT("sail_buckle") }, { TEXT("Sailing"), TEXT("sail_flag_squeak") },
		{ TEXT("Sailing"), TEXT("sail_flag_light") }, { TEXT("Sailing"), TEXT("sail_flag_mid") },
		{ TEXT("Sailing"), TEXT("sail_flag_strong") }, { TEXT("Sailing"), TEXT("sail_windsock") },
		{ TEXT("Sailing"), TEXT("sail_whistle_short") }, { TEXT("Sailing"), TEXT("sail_whistle_long") },
		{ TEXT("Sailing"), TEXT("sail_whistle_recall") }, { TEXT("Sailing"), TEXT("sail_horn_short") },
		{ TEXT("Sailing"), TEXT("sail_horn_long") }, { TEXT("Sailing"), TEXT("sail_bell_single") },
		{ TEXT("Sailing"), TEXT("sail_bell_double") }, { TEXT("Sailing"), TEXT("sail_megaphone_click") },
		{ TEXT("Sailing"), TEXT("sail_megaphone_squeal") }, { TEXT("Sailing"), TEXT("sail_start_clap") },
		{ TEXT("Sailing"), TEXT("sail_stopwatch") }, { TEXT("Sailing"), TEXT("sail_outboard_idle") },
		{ TEXT("Sailing"), TEXT("sail_outboard_low") }, { TEXT("Sailing"), TEXT("sail_outboard_mid") },
		{ TEXT("Sailing"), TEXT("sail_outboard_high") }, { TEXT("Sailing"), TEXT("sail_outboard_pull_fail") },
		{ TEXT("Sailing"), TEXT("sail_outboard_pull_catch") }, { TEXT("Sailing"), TEXT("sail_outboard_off") },
		{ TEXT("Sailing"), TEXT("sail_alu_slap") }, { TEXT("Sailing"), TEXT("sail_crowd_cheer") },
		{ TEXT("Sailing"), TEXT("sail_prize_claps") }, { TEXT("Sailing"), TEXT("sail_fanfare") },
		// the motor ship (ULyudCruiseScenery, the ship's acts and room tone; tools/ship/ship_sounds.py): the diesel's hum, the
		// wash at the stem, the horn (one long, three long), the bell, the anchor's chain, wind in the rigging, the joinery's
		// creak, the engine gallery's roar, the telegraph, gulls over food
		{ TEXT("Ship"), TEXT("ship_hum") }, { TEXT("Ship"), TEXT("ship_wash") }, { TEXT("Ship"), TEXT("ship_horn") },
		{ TEXT("Ship"), TEXT("ship_horn3") }, { TEXT("Ship"), TEXT("ship_bell") }, { TEXT("Ship"), TEXT("ship_chain") },
		{ TEXT("Ship"), TEXT("ship_rigging") }, { TEXT("Ship"), TEXT("ship_creak") }, { TEXT("Ship"), TEXT("ship_engine") },
		{ TEXT("Ship"), TEXT("ship_telegraph") }, { TEXT("Ship"), TEXT("gulls_feed") },
	};
	// the groups of a place or a pastime (a few hundred takes the player may never hear in a game): each pool loaded by the
	// first Pick that asks for it, its group's others after it (AskPool)
	static const TCHAR* const LazyGroups[] = { TEXT("Sailing"), TEXT("Ship"), TEXT("Europa"), TEXT("Winter"), TEXT("North"),
		TEXT("Topi"), TEXT("Restaurant"), TEXT("Fishing") };
	// the groups heard in the first seconds of a game (the club's room and its people, the diary, the far sounds and the
	// town's murmur, the cats and dogs, the cable car at the club's door): loaded first, ahead of everything else
	static const TCHAR* const EarlyGroups[] = { TEXT("Club"), TEXT("Diary"), TEXT("Far"), TEXT("Animals"), TEXT("Transport") };
	auto InList = [](const TCHAR* Group, TArrayView<const TCHAR* const> List)
	{
		for (const TCHAR* Name : List)
		{
			if (Group && FCString::Strcmp(Name, Group) == 0)
			{
				return true;
			}
		}
		return false;
	};
	const int32 LoadMode = CVarPoolLoad.GetValueOnGameThread();
	for (const auto& G : Groups)
	{
		const FName Id(G[1]);
		FPool& P = Pools.FindOrAdd(Id);
		if (P.Group)
		{
			continue;   // (a pool listed twice: the first entry has it)
		}
		P.Group = G[0];
		P.bLazy = InList(G[0], MakeArrayView(LazyGroups));
		FindTakes(G[0], Id, P.TakePaths);
		if (P.TakePaths.IsEmpty())
		{
			P.bLoaded = true;   // nothing imported: Pick goes to its stand-in at once, as before
		}
	}
	// the first seconds' groups first and at the head of the queue, then (in the background, as the game runs) the town's
	for (TPair<FName, FPool>& Entry : Pools)
	{
		if (!Entry.Value.bLazy && InList(Entry.Value.Group, MakeArrayView(EarlyGroups)))
		{
			RequestPool(Entry.Key, Entry.Value, FStreamableManager::AsyncLoadHighPriority);
		}
	}
	if (LoadMode != 2)
	{
		for (TPair<FName, FPool>& Entry : Pools)
		{
			if (!Entry.Value.bLazy)
			{
				RequestPool(Entry.Key, Entry.Value, FStreamableManager::DefaultAsyncLoadPriority);
			}
		}
	}
	// music: /Game/Audio/Music/MU_<mood>_<n>, those that exist; the first cue is not due before SilenceUntil (8 s)
	for (const TCHAR* M : Moods)
	{
		for (int32 N = 1; N <= 9; N++)
		{
			const FString CuePath = FString::Printf(TEXT("/Game/Audio/Music/MU_%s_%d.MU_%s_%d"), M, N, M, N);
			if (IsImported(CuePath))
			{
				CuePaths.Emplace(CuePath);
			}
		}
	}
	if (CuePaths.Num() > 0 && UAssetManager::IsInitialized())
	{
		const TWeakObjectPtr<ULyudSoundscapeSubsystem> WeakScape(this);
		CueLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(CuePaths, FStreamableDelegate::CreateLambda([WeakScape]()
		{
			if (ULyudSoundscapeSubsystem* Scape = WeakScape.Get())
			{
				Scape->FinishCues();
			}
		}), FStreamableManager::DefaultAsyncLoadPriority);
		if (CueLoad.IsValid() && LoadMode == 0)
		{
			CueLoad->WaitUntilComplete();
		}
	}
	FinishCues();
}

bool ULyudSoundscapeSubsystem::IsImported(const FString& ObjectPath) const
{
	return !bAudioIndexed || ImportedAudio.Contains(FName(FPackageName::ObjectPathToPackageName(ObjectPath)));
}

void ULyudSoundscapeSubsystem::FindTakes(const TCHAR* Group, FName Id, TArray<FSoftObjectPath>& OutPaths) const
{
	OutPaths.Reset();
	const FString Name = Id.ToString();
	for (int32 N = 1; N <= 12; N++)
	{
		const FString TakePath = FString::Printf(TEXT("/Game/Audio/%s/S_%s_%02d.S_%s_%02d"), Group, *Name, N, *Name, N);
		if (!IsImported(TakePath))
		{
			break;
		}
		OutPaths.Emplace(TakePath);
	}
}

void ULyudSoundscapeSubsystem::RequestPool(FName Id, FPool& P, int32 Priority)
{
	if (P.bLoaded || P.Load.IsValid())
	{
		return;
	}
	if (P.TakePaths.IsEmpty() || !UAssetManager::IsInitialized())
	{
		P.bLoaded = true;
		return;
	}
	const TWeakObjectPtr<ULyudSoundscapeSubsystem> WeakScape(this);
	TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(P.TakePaths,
		FStreamableDelegate::CreateLambda([WeakScape, Id]()
		{
			if (ULyudSoundscapeSubsystem* Scape = WeakScape.Get())
			{
				Scape->FinishPool(Id);
			}
		}), Priority);
	// (the callback may already have run, if every take was in memory: FinishPool looks the pool up again, never through P)
	if (FPool* Again = Pools.Find(Id))
	{
		Again->Load = Handle;
	}
	if (Handle.IsValid() && CVarPoolLoad.GetValueOnGameThread() == 0)
	{
		Handle->WaitUntilComplete();
	}
	if (!Handle.IsValid() || Handle->HasLoadCompleted())
	{
		FinishPool(Id);   // (no-op when the callback ran)
	}
}

void ULyudSoundscapeSubsystem::AskPool(FName Id, FPool& P)
{
	if (P.bLoaded || P.Load.IsValid())
	{
		return;
	}
	const TCHAR* Group = P.Group;
	RequestPool(Id, P, FStreamableManager::AsyncLoadHighPriority);
	// a place's pool: the place is being visited, its group's others follow in the background (not with
	// lyud.Sound.PoolLoad 0, which waits for each: the old way loaded only the pool asked for)
	const auto SameGroup = [Group](const TCHAR* Other) { return Other && FCString::Strcmp(Other, Group) == 0; };
	if (!P.bLazy || !Group || CVarPoolLoad.GetValueOnGameThread() == 0 || LazyGroupsAsked.ContainsByPredicate(SameGroup))
	{
		return;
	}
	LazyGroupsAsked.Add(Group);
	for (TPair<FName, FPool>& Entry : Pools)
	{
		if (SameGroup(Entry.Value.Group))
		{
			RequestPool(Entry.Key, Entry.Value, FStreamableManager::DefaultAsyncLoadPriority);
		}
	}
}

void ULyudSoundscapeSubsystem::RequirePool(FName Id, FPool& P)
{
	if (P.bLoaded)
	{
		return;
	}
	AskPool(Id, P);
	FPool* Again = Pools.Find(Id);
	if (Again && !Again->bLoaded)
	{
		if (Again->Load.IsValid())
		{
			Again->Load->WaitUntilComplete();   // (only this request's packages are flushed, not the whole queue)
		}
		if (!Again->Load.IsValid() || Again->Load->HasLoadCompleted())
		{
			FinishPool(Id);   // (no-op when the callback ran meanwhile)
		}
	}
}

void ULyudSoundscapeSubsystem::RequireTakes(FName Id)
{
	if (FPool* Mine = Pools.Find(Id))
	{
		RequirePool(Id, *Mine);
	}
	const FPool* Own = Pools.Find(Id);
	if (!Own || Own->Sounds.Num() == 0)
	{
		const FName* StandIn = SoundAliases.Find(Id);
		if (FPool* StandInPool = StandIn ? Pools.Find(*StandIn) : nullptr)
		{
			RequirePool(*StandIn, *StandInPool);
		}
	}
}

void ULyudSoundscapeSubsystem::FinishPool(FName Id)
{
	FPool* P = Pools.Find(Id);
	if (!P || P->bLoaded)
	{
		return;
	}
	P->bLoaded = true;
	for (int32 I = 0; I < P->TakePaths.Num(); I++)
	{
		USoundBase* S = Cast<USoundBase>(P->TakePaths[I].ResolveObject());
		if (!S)
		{
			break;   // (a take that failed to load ends the pool, as a missing one always did)
		}
		AddTake(*P, Id, I + 1, S);
		CueRefs.Add(S);
	}
	// the two loops of the soundscape's own (set when their pools come in; their updates wait for a sound)
	static const FName TownPool(TEXT("town_far")), ClubTonePool(TEXT("club_room_tone"));
	if (Id == TownPool && TownLoop && !TownLoop->GetSound())
	{
		if (USoundBase* S = Pick(TownPool))
		{
			TownLoop->SetSound(S);
		}
	}
	if (Id == ClubTonePool && RoomTone && !RoomTone->GetSound())
	{
		if (USoundBase* S = Pick(ClubTonePool))
		{
			RoomTone->SetSound(S);
		}
	}
}

void ULyudSoundscapeSubsystem::FinishCues()
{
	if (Cues.Num() > 0 || !CueLoad.IsValid() || !CueLoad->HasLoadCompleted())
	{
		return;
	}
	// in the old order (by mood, then number), as they were found at the start before
	for (const FSoftObjectPath& CuePath : CuePaths)
	{
		USoundBase* S = Cast<USoundBase>(CuePath.ResolveObject());
		if (!S)
		{
			continue;
		}
		CueRefs.Add(S);
		const FString Name = CuePath.GetAssetName();
		FString CueMood;
		int32 Under = INDEX_NONE;
		if (Name.FindLastChar(TCHAR('_'), Under) && Under > 3)
		{
			CueMood = Name.Mid(3, Under - 3);   // MU_<mood>_<n>
		}
		FCue& C = Cues.AddDefaulted_GetRef();
		C.Sound = S;
		C.Name = FName(*Name);
		C.Moods = { FName(*CueMood) };
		C.Seconds = S->GetDuration();
	}
}

void ULyudSoundscapeSubsystem::LoadUISounds()
{
	// each kind: its own sound once one is made (/Game/Audio/UI/S_ui_<kind>_01), else the committed take that fits: the
	// spacecraft panel's tick, toggle and relay (tools/spacecraft/sounds.py: dry, short, mechanical), the diary's page, the
	// panel's chime of good news (sc_chime 02: three notes rising)
	struct FUISource { const TCHAR* Own; const TCHAR* StandIn; };
	static const FUISource Sources[] = {
		{ TEXT("tick"), TEXT("/Game/Audio/Spacecraft/S_sc_lamp_tick_01.S_sc_lamp_tick_01") },
		{ TEXT("click"), TEXT("/Game/Audio/Spacecraft/S_sc_toggle_01.S_sc_toggle_01") },
		{ TEXT("back"), TEXT("/Game/Audio/Spacecraft/S_sc_relay_01.S_sc_relay_01") },
		{ TEXT("slider"), TEXT("/Game/Audio/Spacecraft/S_sc_lamp_tick_02.S_sc_lamp_tick_02") },
		{ TEXT("open"), TEXT("/Game/Audio/Spacecraft/S_sc_toggle_02.S_sc_toggle_02") },
		{ TEXT("close"), TEXT("/Game/Audio/Spacecraft/S_sc_relay_01.S_sc_relay_01") },
		{ TEXT("note"), TEXT("/Game/Audio/Spacecraft/S_sc_lamp_tick_01.S_sc_lamp_tick_01") },
		{ TEXT("quest"), TEXT("/Game/Audio/Diary/S_diary_page_04.S_diary_page_04") },
		{ TEXT("done"), TEXT("/Game/Audio/Spacecraft/S_sc_chime_02.S_sc_chime_02") },
	};
	static_assert(int32(UE_ARRAY_COUNT(Sources)) == int32(ELyudUISound::Num), "a sound for every ELyudUISound");
	static_assert(int32(ELyudUISound::Num) <= 16, "UILast (16) holds every kind");
	UISounds.SetNum(int32(ELyudUISound::Num));
	UILimit = MakeLimit(3);
	// which of each kind is there, from the registry (ImportedAudio): the kinds not made yet were nine failing loads at
	// every start; then loaded in the background, at the head of the queue (silent until they are in, a moment)
	UIPaths.Reset();
	FString NotMade;
	for (int32 I = 0; I < int32(ELyudUISound::Num); I++)
	{
		const FString OwnPath = FString::Printf(TEXT("/Game/Audio/UI/S_ui_%s_01.S_ui_%s_01"), Sources[I].Own, Sources[I].Own);
		const bool bOwn = bAudioIndexed && IsImported(OwnPath);
		if (!bOwn)
		{
			NotMade.Appendf(TEXT(" %s"), Sources[I].Own);
		}
		UIPaths.Emplace(bOwn ? OwnPath : FString(Sources[I].StandIn));
	}
	if (!NotMade.IsEmpty())
	{
		UE_LOG(LogTemp, Verbose, TEXT("Soundscape: interface sounds not made yet (stand-ins play):%s"), *NotMade);
	}
	if (UAssetManager::IsInitialized())
	{
		const TWeakObjectPtr<ULyudSoundscapeSubsystem> WeakScape(this);
		UILoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(UIPaths, FStreamableDelegate::CreateLambda([WeakScape]()
		{
			if (ULyudSoundscapeSubsystem* Scape = WeakScape.Get())
			{
				Scape->FinishUISounds();
			}
		}), FStreamableManager::AsyncLoadHighPriority);
		if (UILoad.IsValid() && CVarPoolLoad.GetValueOnGameThread() == 0)
		{
			UILoad->WaitUntilComplete();
		}
	}
	FinishUISounds();
}

void ULyudSoundscapeSubsystem::FinishUISounds()
{
	if (UILoad.IsValid() && !UILoad->HasLoadCompleted())
	{
		return;
	}
	for (int32 I = 0; I < UIPaths.Num() && I < UISounds.Num(); I++)
	{
		if (!UISounds[I])
		{
			UISounds[I] = Cast<USoundBase>(UIPaths[I].ResolveObject());
		}
	}
}

void ULyudSoundscapeSubsystem::PlayUI(const UObject* WorldContext, ELyudUISound Kind, float Value)
{
	if (ULyudSoundscapeSubsystem* Scape = Get(WorldContext))
	{
		Scape->PlayUIKind(Kind, Value);
	}
}

void ULyudSoundscapeSubsystem::PlayUIKind(ELyudUISound Kind, float Value)
{
	const int32 K = int32(Kind);
	USoundBase* S = UISounds.IsValidIndex(K) ? UISounds[K].Get() : nullptr;
	if (!S || CVarSound.GetValueOnGameThread() <= 0)
	{
		return;
	}
	// how loud (the takes measured with tools/audio_levels.py: all of them about -30 LUFS, a tick a little under), the
	// pitch, the least time between two of a kind, s, and whether it is a press (one sound for a press and what follows)
	struct FUISpec { float Volume, Pitch, Cooldown; bool bPress, bToast; };
	static const FUISpec Specs[] = {
		{ 0.7f, 1.f, 0.07f, false, false },      // Tick: sc_lamp_tick -32 LUFS
		{ 0.45f, 1.f, 0.07f, true, false },      // Click: sc_toggle -23
		{ 0.5f, 0.94f, 0.1f, true, false },      // Back: sc_relay -25
		{ 0.5f, 1.f, 0.04f, false, false },      // Slider: the pitch follows the value
		{ 0.42f, 0.9f, 0.3f, true, false },      // Open: sc_toggle 02 -22
		{ 0.45f, 0.88f, 0.3f, true, false },     // Close
		{ 0.55f, 0.8f, 0.4f, false, true },      // Note: a lower, softer tick
		{ 1.f, 1.f, 1.f, false, true },          // Quest: diary_page 04 -29
		{ 0.32f, 1.f, 2.f, false, true },        // Done: sc_chime 02 -19
	};
	static_assert(int32(UE_ARRAY_COUNT(Specs)) == int32(ELyudUISound::Num), "a spec for every ELyudUISound");
	const FUISpec& Spec = Specs[K];
	// real time: the pause menu stops the world's clock
	const double Now = FPlatformTime::Seconds();
	// (a focus tick right after a press is what the press led to: the menu opening, a page opened or gone back to puts the
	// focus on its first item by navigation, which ticked over the click)
	const bool bAfterPress = Spec.bPress || Kind == ELyudUISound::Tick;
	if (Now - UILast[K] < Spec.Cooldown || (bAfterPress && Now - UIPressLast < 0.09) || (Spec.bToast && Now - UIToastLast < 0.3))
	{
		return;
	}
	float Pitch = Spec.Pitch * FMath::FRandRange(0.985f, 1.015f);
	if (Kind == ELyudUISound::Slider)
	{
		// a tick a twentieth of the travel, higher as it goes up (heard at the new level: dragging the effects slider is its preview)
		const float At = FMath::Clamp(Value, 0.f, 1.f);
		const int32 Step = FMath::RoundToInt(At * 20.f);
		if (Step == UISliderStep)
		{
			return;
		}
		UISliderStep = Step;
		Pitch = 0.85f + 0.35f * At;
	}
	const float Volume = Spec.Volume * MasterVolume * EffectsVolume;
	if (Volume < 0.005f)
	{
		return;
	}
	UILast[K] = Now;
	UIPressLast = Spec.bPress ? Now : UIPressLast;
	UIToastLast = Spec.bToast ? Now : UIToastLast;
	// a UI sound: heard under the paused menu, never placed
	UGameplayStatics::PlaySound2D(this, S, Volume, Pitch, 0.f, UILimit);
}

void ULyudSoundscapeSubsystem::LoadAliases()
{
	if (bSoundAliasesRead)
	{
		return;
	}
	bSoundAliasesRead = true;
	// {"<id the code names>": "<pool that plays for it>", "_doc": ..}: the C++ ids with no sound yet (the town's acts have
	// their own list, tools/city/content/talk.json "sound_alias", applied by interiors.py)
	const FString AliasFile = FPaths::ProjectContentDir() / TEXT("City/sound_alias.json");
	FString AliasText;
	TSharedPtr<FJsonObject> AliasRoot;
	if (!FFileHelper::LoadFileToString(AliasText, *AliasFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(AliasText), AliasRoot) || !AliasRoot.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Soundscape: can't read %s: no stand-ins for the sounds not made yet"), *AliasFile);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& AliasPair : AliasRoot->Values)
	{
		FString AliasTo;
		if (!AliasPair.Key.StartsWith(TEXT("_")) && AliasPair.Value.IsValid() && AliasPair.Value->TryGetString(AliasTo))
		{
			SoundAliases.Add(FName(*AliasPair.Key), FName(*AliasTo));
		}
	}
	// the level trims of the sounds far from their kind's level (tools/audio_levels.py writes it from the committed wavs):
	// {"gains": {"<pool>" or "<pool>_<nn>": linear}}; folded into each take as it loads (AddTake), never looked up per play
	const FString GainFile = FPaths::ProjectContentDir() / TEXT("City/sound_gain.json");
	FString GainText;
	TSharedPtr<FJsonObject> GainRoot;
	const TSharedPtr<FJsonObject>* GainTable = nullptr;
	if (FFileHelper::LoadFileToString(GainText, *GainFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GainText), GainRoot)
		&& GainRoot.IsValid() && GainRoot->TryGetObjectField(TEXT("gains"), GainTable) && GainTable && GainTable->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& GainPair : (*GainTable)->Values)
		{
			double Linear = 1.0;
			if (GainPair.Value.IsValid() && GainPair.Value->TryGetNumber(Linear))
			{
				SoundGains.Add(FName(*GainPair.Key), FMath::Clamp(float(Linear), 0.1f, 4.f));
			}
		}
		// {"voices": {"<speaker>": linear}}: a line's asset is V_line_<speaker>_<line>_<n> (LyudText::LoadVoice)
		const TSharedPtr<FJsonObject>* VoiceTable = nullptr;
		if (GainRoot->TryGetObjectField(TEXT("voices"), VoiceTable) && VoiceTable && VoiceTable->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& VoicePair : (*VoiceTable)->Values)
			{
				double Linear = 1.0;
				if (VoicePair.Value.IsValid() && VoicePair.Value->TryGetNumber(Linear))
				{
					VoiceGains.Emplace(FString::Printf(TEXT("V_line_%s_"), *VoicePair.Key), FMath::Clamp(float(Linear), 0.1f, 4.f));
				}
			}
			// the longest first: a speaker whose id starts another's (sato_kei, sato_keiko) is found as itself
			VoiceGains.Sort([](const TPair<FString, float>& A, const TPair<FString, float>& B) { return A.Key.Len() > B.Key.Len(); });
		}
		// {"assets": {"<asset name>": linear}}: the sounds features load by path (the birds' calls)
		const TSharedPtr<FJsonObject>* AssetTable = nullptr;
		if (GainRoot->TryGetObjectField(TEXT("assets"), AssetTable) && AssetTable && AssetTable->IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& AssetPair : (*AssetTable)->Values)
			{
				double Linear = 1.0;
				if (AssetPair.Value.IsValid() && AssetPair.Value->TryGetNumber(Linear))
				{
					AssetGains.Add(FName(*AssetPair.Key), FMath::Clamp(float(Linear), 0.1f, 4.f));
				}
			}
		}
	}
}

float ULyudSoundscapeSubsystem::AssetGain(const USoundBase* Sound) const
{
	const float* Trim = Sound && AssetGains.Num() > 0 ? AssetGains.Find(Sound->GetFName()) : nullptr;
	return Trim ? *Trim : 1.f;
}

float ULyudSoundscapeSubsystem::VoiceGain(const USoundBase* Voice)
{
	LoadAliases();
	if (!Voice || VoiceGains.Num() == 0)
	{
		return 1.f;
	}
	// (a line now and then, a few dozen prefixes: no table by asset needed)
	const FString Name = Voice->GetName();
	for (const TPair<FString, float>& Speaker : VoiceGains)
	{
		if (Name.StartsWith(Speaker.Key, ESearchCase::CaseSensitive))
		{
			return Speaker.Value;
		}
	}
	return 1.f;
}

void ULyudSoundscapeSubsystem::AddTake(FPool& P, FName Id, int32 N, USoundBase* S)
{
	LoadAliases();
	float TakeGain = 1.f;
	if (const float* ForPool = SoundGains.Find(Id))
	{
		TakeGain *= *ForPool;
	}
	if (SoundGains.Num() > 0)
	{
		if (const float* ForTake = SoundGains.Find(FName(*FString::Printf(TEXT("%s_%02d"), *Id.ToString(), N))))
		{
			TakeGain *= *ForTake;
		}
	}
	P.Sounds.Add(S);
	P.Gains.Add(TakeGain);
}

USoundConcurrency* ULyudSoundscapeSubsystem::MakeLimit(int32 MaxCount)
{
	// a group of its own: the oldest of the farthest goes first when one more starts (forty identical one-shots fired at
	// once by a crowd of acts stacked into one loud, phasey smear)
	USoundConcurrency* C = NewObject<USoundConcurrency>(this);
	C->Concurrency.MaxCount = MaxCount;
	C->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
	PoolLimits.Add(C);
	return C;
}

USoundBase* ULyudSoundscapeSubsystem::LoadOrStandIn(const FString& Path)
{
	// (a sound under /Game/Audio the registry doesn't have is not looked for on the disk: the stand-in is wanted then)
	const bool bKnownMissing = Path.StartsWith(TEXT("/Game/Audio/")) && !IsImported(Path);
	if (USoundBase* OwnSound = bKnownMissing ? nullptr : LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return OwnSound;
	}
	LoadAliases();
	// the id the path names: .../Festival/S_cheer_01.S_cheer_01 -> cheer, .../Music/MU_festival_2.MU_festival_2 -> MU_festival
	FString AssetId = FPaths::GetBaseFilename(Path);
	int32 LastUnder = INDEX_NONE;
	if (AssetId.FindLastChar(TCHAR('_'), LastUnder) && LastUnder > 0 && AssetId.Mid(LastUnder + 1).IsNumeric())
	{
		AssetId = AssetId.Left(LastUnder);
	}
	if (AssetId.StartsWith(TEXT("S_"), ESearchCase::CaseSensitive))
	{
		AssetId = AssetId.Mid(2);
	}
	// Pick plays the id's own pool, else its stand-in's (in now: the callers keep what this gives, once)
	const FName Id(*AssetId);
	RequireTakes(Id);
	return Pick(Id);
}

void ULyudSoundscapeSubsystem::LoadPool(const TCHAR* Group, FName Id)
{
	FPool& P = Pools.FindOrAdd(Id);
	if (P.Sounds.Num() > 0)
	{
		return;
	}
	// the same naming as LoadSounds' pools (only the takes the registry has: no failing load for the one after the last);
	// held by the pool itself, not by CueRefs, so UnloadPool frees them. On the spot, as before: the flight home asks for
	// its set while its cabin is being made, behind the fade
	TArray<FSoftObjectPath> Takes;
	FindTakes(Group, Id, Takes);
	for (int32 I = 0; I < Takes.Num(); I++)
	{
		USoundBase* S = Cast<USoundBase>(Takes[I].TryLoad());
		if (!S)
		{
			break;
		}
		AddTake(P, Id, I + 1, S);
		LazyRefs.Add(S);
	}
	P.bLoaded = true;
}

void ULyudSoundscapeSubsystem::UnloadPool(FName Id)
{
	if (FPool* P = Pools.Find(Id))
	{
		for (const TObjectPtr<USoundBase>& S : P->Sounds)
		{
			LazyRefs.RemoveSwap(S, EAllowShrinking::No);
		}
		if (P->Load.IsValid())
		{
			P->Load->IsLoadingInProgress() ? P->Load->CancelHandle() : P->Load->ReleaseHandle();
		}
		Pools.Remove(Id);
	}
}

USoundBase* ULyudSoundscapeSubsystem::Pick(FName Pool, float* OutGain)
{
	float PickedGain = 1.f;
	FPool* Picked = nullptr;
	USoundBase* S = PickPool(Pool, PickedGain, Picked);
	if (OutGain)
	{
		*OutGain = PickedGain;
	}
	return S;
}

USoundBase* ULyudSoundscapeSubsystem::PickPool(FName Pool, float& OutGain, FPool*& OutPool)
{
	OutGain = 1.f;
	OutPool = nullptr;
	FPool* P = Pools.Find(Pool);
	if (P && !P->bLoaded)
	{
		// a place's or a pastime's pool asked for: its own takes now, as a lazy pool's first take always waited (its event
		// often comes once: the Europa hatch, the airlock's beep), its group's others in the background;
		// a town pool still coming in at the start: nothing yet
		if (P->bLazy)
		{
			RequirePool(Pool, *P);
		}
		else
		{
			AskPool(Pool, *P);
		}
		P = Pools.Find(Pool);
		if (!P || !P->bLoaded)
		{
			return nullptr;
		}
	}
	if (!P || P->Sounds.Num() == 0)
	{
		// a sound not made yet: the pool that stands in for it (Content/City/sound_alias.json; one step, never a chain)
		const FName* StandIn = SoundAliases.Find(Pool);
		const FName PoolId = StandIn ? *StandIn : NAME_None;
		P = StandIn ? Pools.Find(PoolId) : nullptr;
		if (P && !P->bLoaded)
		{
			if (P->bLazy)
			{
				RequirePool(PoolId, *P);
			}
			else
			{
				AskPool(PoolId, *P);
			}
			P = Pools.Find(PoolId);
		}
		if (!P || !P->bLoaded || P->Sounds.Num() == 0)
		{
			return nullptr;
		}
	}
	// never the same take twice in a row
	int32 I = FMath::RandRange(0, P->Sounds.Num() - 1);
	if (P->Sounds.Num() > 1 && I == P->Last)
	{
		I = (I + 1) % P->Sounds.Num();
	}
	P->Last = I;
	OutPool = P;
	OutGain = P->Gains.IsValidIndex(I) ? P->Gains[I] : 1.f;
	return P->Sounds[I];
}

void ULyudSoundscapeSubsystem::PlayAt(FName Pool, const FVector& Where, float Volume, USoundAttenuation* Attenuation, float PitchJitter)
{
	float TakeGain = 1.f;
	FPool* P = nullptr;
	USoundBase* S = PickPool(Pool, TakeGain, P);
	if (!S || !P)
	{
		LyudSoundLog::Note(Pool, false);
		return;
	}
	// the same pool twice in the same instant at the same spot (an act and its echo through two paths, two triggers in
	// one frame) is one sound: doubled it only came out louder and hollow (comb-filtered)
	if (P->LastPlayed >= 0.0 && PlayTime - P->LastPlayed < 0.035 && FVector::DistSquared(P->LastAt, Where) < FMath::Square(150.0))
	{
		return;
	}
	P->LastPlayed = PlayTime;
	P->LastAt = Where;
	if (!P->Limit)
	{
		P->Limit = MakeLimit(6);
	}
	LyudSoundLog::Note(Pool, true);
	UGameplayStatics::PlaySoundAtLocation(this, S, Where, FRotator::ZeroRotator, Volume * TakeGain * MasterVolume * EffectsVolume,
		FMath::FRandRange(1.f - PitchJitter, 1.f + PitchJitter), 0.f, Attenuation, P->Limit);
}

void ULyudSoundscapeSubsystem::PlaySoundAt(USoundBase* Sound, const FVector& Where, float Volume, float Pitch)
{
	if (!Sound)
	{
		return;
	}
	if (!LooseLimit)
	{
		LooseLimit = MakeLimit(12);
	}
	LyudSoundLog::Note(Sound->GetFName(), true);
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Where, FRotator::ZeroRotator, Volume * AssetGain(Sound) * MasterVolume * EffectsVolume, Pitch, 0.f,
		NearAttenuation, LooseLimit);
}

void ULyudSoundscapeSubsystem::PlayEffect(FName Pool, const FVector& Where, float Volume)
{
	PlayAt(Pool, Where, Volume, NearAttenuation, 0.03f);
}

UAudioComponent* ULyudSoundscapeSubsystem::AttachLoop(FName Pool, USceneComponent* Parent, float Volume, bool bClose, float FadeInSeconds, float Vary)
{
	if (!Parent)
	{
		return nullptr;
	}
	// a loop is started once and kept (a vent's hiss, a cabin's motor): its first start waits for its own pool's takes if
	// they are not in yet (or its stand-in's), rather than leave a caller that does not ask again silent
	RequireTakes(Pool);
	float TakeGain = 1.f;
	USoundBase* S = Pick(Pool, &TakeGain);
	if (!S)
	{
		return nullptr;
	}
	// the take's level trim goes into what the caller asked, so the sliders' follow keeps it
	Volume *= TakeGain;
	// (never quite zero: a loop started with the sliders at nothing would not be there to turn up when they are moved)
	const float Given = FMath::Max(Volume * MasterVolume * EffectsVolume, 0.001f);
	// Vary: one of many of the same take (the valley's vents, the vending machines, the stations' halls) starts somewhere
	// in it and a little higher or lower, so two side by side are two things, not one loop twice in step
	// (docs/audits/sound_places_1223.md); a looping wave reports an endless duration, its own length is Duration
	float StartAt = 0.f, Pitch = 1.f;
	if (Vary > 0.f)
	{
		const USoundWave* Wave = Cast<USoundWave>(S);
		StartAt = LyudAudio::Places::LoopStart(FMath::FRand(), Wave ? Wave->Duration : 0.f);
		Pitch = LyudAudio::Places::LoopPitch(FMath::FRand(), Vary);
	}
	UAudioComponent* A = UGameplayStatics::SpawnSoundAttached(S, Parent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
		true, Given, Pitch, StartAt, bClose ? RoomAttenuation.Get() : NearAttenuation.Get(), nullptr, false);
	if (A && FadeInSeconds > 0.f)
	{
		// restarted at once as a fade from silence (the same frame: nothing of the hard start reaches the speakers), from
		// the same point of the take
		A->FadeIn(FadeInSeconds, 1.f, StartAt);
	}
	if (A)
	{
		// kept, so that a slider moved in the menu reaches a loop that is already playing (FollowLoopSliders): the projector's
		// whirr, a campfire, a lift's hum stayed at the level of the moment they started
		if (HeldLoops.Num() == HeldLoops.Max())
		{
			// before the array grows: the loops released since go (so it stays as long as the loops alive, not as all ever started)
			HeldLoops.RemoveAllSwap([](const FHeldLoop& H) { return !H.Loop.IsValid(); }, EAllowShrinking::No);
		}
		FHeldLoop& Held = HeldLoops.AddDefaulted_GetRef();
		Held.Loop = A;
		Held.Asked = Volume;
		Held.Given = Given;
	}
	return A;
}

void ULyudSoundscapeSubsystem::FollowLoopSliders()
{
	const float Sliders = MasterVolume * EffectsVolume;
	if (Sliders == HeldLoopSliders)
	{
		return;
	}
	HeldLoopSliders = Sliders;
	for (int32 I = HeldLoops.Num() - 1; I >= 0; --I)
	{
		FHeldLoop& Held = HeldLoops[I];
		UAudioComponent* A = Held.Loop.Get();
		if (!A)
		{
			HeldLoops.RemoveAtSwap(I, EAllowShrinking::No);
			continue;
		}
		// still at the multiplier it was given here: nobody else drives it (the flight home's loops, the dunes' heartbeat and
		// the boats' motors set theirs every frame with the sliders in it, and are left to it)
		if (FMath::IsNearlyEqual(A->VolumeMultiplier, Held.Given, 1.e-4f))
		{
			Held.Given = FMath::Max(Held.Asked * Sliders, 0.001f);
			A->SetVolumeMultiplier(Held.Given);
		}
	}
}

void ULyudSoundscapeSubsystem::ReleaseLoop(UAudioComponent* Loop, float FadeSeconds)
{
	if (!IsValid(Loop))
	{
		return;
	}
	if (FadeSeconds > 0.f && Loop->IsPlaying())
	{
		// AttachLoop spawns without auto-destroy: turned on here, the component goes when the fade ends
		Loop->bAutoDestroy = true;
		Loop->FadeOut(FadeSeconds, 0.f);
	}
	else
	{
		Loop->Stop();
		Loop->DestroyComponent();
	}
}

void ULyudSoundscapeSubsystem::PlayVoiceAt(USoundBase* Voice, const FVector& Where, float Volume)
{
	if (Voice)
	{
		// (auto-destroyed when it ends, as PlaySoundAtLocation's was; kept weakly only to duck under it)
		NoteVoice(UGameplayStatics::SpawnSoundAtLocation(this, Voice, Where, FRotator::ZeroRotator, Volume * VoiceGain(Voice) * MasterVolume * EffectsVolume, 1.f, 0.f,
			NearAttenuation));
	}
}

void ULyudSoundscapeSubsystem::NoteVoice(UAudioComponent* Voice)
{
	if (!Voice)
	{
		return;
	}
	// a handful at most: the lines that ended go before one is added
	Voices.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& Line) { return !Line.IsValid() || !Line->IsPlaying(); }, EAllowShrinking::No);
	Voices.Add(Voice);
}

void ULyudSoundscapeSubsystem::SetMenuPause(bool bPaused)
{
	if (bMenuPaused == bPaused)
	{
		return;
	}
	bMenuPaused = bPaused;
	PlayUIKind(bPaused ? ELyudUISound::Open : ELyudUISound::Close, -1.f);
	// the world's tick stands still under the menu: the music's level and the bed's muffling are set here, now
	UpdateMusicLevel(0.f);
	if (Holder)
	{
		UpdateBed();
	}
}

void ULyudSoundscapeSubsystem::UpdateMusicLevel(float DeltaTime)
{
	bool bSpeaking = false;
	for (const TWeakObjectPtr<UAudioComponent>& Line : Voices)
	{
		const UAudioComponent* A = Line.Get();
		if (A && A->IsPlaying())
		{
			bSpeaking = true;
			break;
		}
	}
	if (!bSpeaking && Voices.Num() > 0)
	{
		Voices.Reset();
	}
	// down quickly with the first word, back slowly a breath after the last
	VoiceDuck = FMath::FInterpConstantTo(VoiceDuck, bSpeaking ? 1.f : 0.f, DeltaTime, bSpeaking ? 4.f : 0.7f);
	// under water the music is heard as through it: its highs gone (both components, the fading one too), lower
	const ALyudSea* Sea = ALyudSea::Get(GetWorld());
	const bool bUnder = Sea && Sea->IsCameraUnderwater() && !bMenuPaused;
	if (bUnder != bMusicUnder && MusicA && MusicB)
	{
		bMusicUnder = bUnder;
		for (UAudioComponent* M : { MusicA.Get(), MusicB.Get() })
		{
			M->SetLowPassFilterFrequency(650.f);
			M->SetLowPassFilterEnabled(bUnder);
		}
	}
	UAudioComponent* Cur = bMusicOnA ? MusicA : MusicB;
	if (!Cur || CurrentCue.IsNone())
	{
		return;
	}
	const float Target = MusicTarget();
	if (FMath::Abs(Target - MusicLevel) < 0.002f)
	{
		return;
	}
	// never cutting into the cue's fade-in (a new level asked half a second into it cut its 4 s to about 1.5): what is
	// left of the fade carries the new level
	const float Ramp = FMath::Max(bMenuPaused ? 0.6f : 0.3f, float(MusicFadeInEnds - PlayTime));
	Cur->AdjustVolume(Ramp, Target);
	MusicLevel = Target;
}

float ULyudSoundscapeSubsystem::MusicTarget() const
{
	return MasterVolume * MusicVolume * (1.f - 0.5f * VoiceDuck) * (bMenuPaused ? 0.55f : 1.f) * (bMusicUnder ? 0.5f : 1.f);
}

float ULyudSoundscapeSubsystem::PanOf(const FVector& Where) const
{
	const FVector D = (Where - Listener).GetSafeNormal2D();
	return FMath::Clamp(float(FVector::DotProduct(D, ListenerRight.GetSafeNormal2D())), -1.f, 1.f);
}

float ULyudSoundscapeSubsystem::SunAltitude() const
{
	if (const ALyudSky* Sky = LyudSkyFind::FirstSky(GetWorld()))
	{
		return Sky->SunAltitude();
	}
	// no sky: by the clock (a rough sun for indoor levels)
	const FDateTime T = UGameCalendar::NowIn(GetWorld());
	return 40.f * FMath::Sin((T.GetTimeOfDay().GetTotalHours() - 7.f) / 12.f * PI) - 10.f;
}

float ULyudSoundscapeSubsystem::DayOfYear() const
{
	return UGameCalendar::DayOfYear(UGameCalendar::NowIn(GetWorld()));
}

void ULyudSoundscapeSubsystem::UpdateListener()
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager)
	{
		Listener = PC->PlayerCameraManager->GetCameraLocation();
		ListenerRight = PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector::RightVector);
	}
	bBirdFlying = false;
	if (const ABirdPawn* Bird = PC ? Cast<ABirdPawn>(PC->GetPawn()) : nullptr)
	{
		// the bird's own wind takes over, except while the camera flies in or out (its voice fades there)
		bBirdFlying = Bird->GetMode() == EBirdMode::Air || Bird->GetMode() == EBirdMode::Ground;
	}
}

void ULyudSoundscapeSubsystem::BuildTreeGrid()
{
	bTreeGridBuilt = true;
	TreeGrid.Reset();
	auto Add = [this](FName Species, const FVector& L, float Weight)
	{
		FTreeCell& C = TreeGrid.FindOrAdd(FIntPoint(FMath::FloorToInt(L.X / SoundscapeTreeCell), FMath::FloorToInt(L.Y / SoundscapeTreeCell)));
		if (SoundscapeIsConifer(Species))
		{
			C.Conifer += Weight;
		}
		else
		{
			C.Leafy += Weight * LeafLoudness(Species);
		}
	};
	for (TActorIterator<AProceduralForest> It(GetWorld()); It; ++It)
	{
		It->ForEachTree([&](FName Species, const FTransform& Xf, float Age)
		{
			Add(Species, Xf.GetLocation(), FMath::Clamp(Age / 20.f, 0.2f, 1.5f));
		});
	}
	for (TActorIterator<AProceduralPlant> It(GetWorld()); It; ++It)
	{
		Add(It->Species, It->GetActorLocation(), FMath::Clamp(It->AgeAtStart / 20.f, 0.1f, 1.5f));
	}
}

void ULyudSoundscapeSubsystem::UpdateTrees()
{
	if (!bTreeGridBuilt)
	{
		BuildTreeGrid();
	}
	// crowns within ~35 m, the near ones weigh most
	float L = 0.f, C = 0.f;
	const FIntPoint Me(FMath::FloorToInt(Listener.X / SoundscapeTreeCell), FMath::FloorToInt(Listener.Y / SoundscapeTreeCell));
	for (int32 DY = -2; DY <= 2; DY++)
	{
		for (int32 DX = -2; DX <= 2; DX++)
		{
			if (const FTreeCell* Cell = TreeGrid.Find(Me + FIntPoint(DX, DY)))
			{
				const FVector Centre((Me.X + DX + 0.5f) * SoundscapeTreeCell, (Me.Y + DY + 0.5f) * SoundscapeTreeCell, Listener.Z);
				const float D = float(FVector::Dist2D(Centre, Listener)) / 100.f;
				const float W = 1.f / (1.f + FMath::Square(D / 15.f));
				L += Cell->Leafy * W;
				C += Cell->Conifer * W;
			}
		}
	}
	// a handful of near broadleaf crowns makes the full rustle
	Leafy = FMath::Clamp(L / 5.f, 0.f, 1.f);
	Conifer = FMath::Clamp(C / 6.f, 0.f, 1.f);
	// the season: leaves open in May, dry from September, mostly down by mid-November
	const float Doy = DayOfYear();
	LeafSeason = LyudAudio::Day::LeafSeason(Doy);
	LeafDry = LyudAudio::Day::LeafDry(Doy);
}

void ULyudSoundscapeSubsystem::UpdateSurf()
{
	ALyudSea* Sea = ALyudSea::Get(GetWorld());
	if (!Sea)
	{
		bHaveShore = false;
		bOverWater = false;
		SurfHeight = 0.f;
		return;
	}
	// breakers on a gently shelving beach are about the open sea's significant height; the period grows with it
	const float Hs = Sea->WaveHeight() / 100.f;
	SurfHeight = Hs * 0.8f;
	SurfPeriod = FMath::Clamp(2.f + 3.6f * FMath::Sqrt(Hs), 2.5f, 10.f);
	// the nearest water deeper than a hand, out to 2.5 km, at the water's real edge (SoundscapeDay.h: FindShore). Standing
	// over water (a pier's deck, a boat, swimming out) the waves pass under unbroken: they break toward the beach, where
	// the water shoals under ~1.3 of their height (a swimmer in the breakers is already there)
	const double Z = Listener.Z;
	bOverWater = Sea->DepthAt(Listener) > 50.f;
	const float BreakCm = FMath::Max(130.f * Hs, 40.f);
	float ShoreX = 0.f, ShoreY = 0.f;
	bHaveShore = bOverWater
		? LyudAudio::Day::FindShore(float(Listener.X), float(Listener.Y), [Sea, Z, BreakCm](float Px, float Py) { return Sea->DepthAt(FVector(double(Px), double(Py), Z)) < BreakCm; }, ShoreX, ShoreY)
		: LyudAudio::Day::FindShore(float(Listener.X), float(Listener.Y), [Sea, Z](float Px, float Py) { return Sea->DepthAt(FVector(double(Px), double(Py), Z)) > 20.f; }, ShoreX, ShoreY);
	if (bHaveShore)
	{
		Shore = FVector(ShoreX, ShoreY, Sea->SeaLevel());
	}
}

/** The day's rules' inputs from the soundscape's state (a friend of ULyudSoundscapeSubsystem: its header cannot name
 *  LyudAudio::Day::FDayInput, see there). */
struct FLyudSoundscapeDayFill
{
	static void Fill(const ULyudSoundscapeSubsystem& S, LyudAudio::Day::FDayInput& In)
	{
		const UWorld* World = S.GetWorld();
		const FDateTime Now = UGameCalendar::NowIn(World);
		In.Hour = float(Now.GetTimeOfDay().GetTotalHours());
		In.DayOfYear = S.DayOfYear();
		In.DayIndex = int32(FMath::FloorToDouble((Now - FDateTime(2000, 1, 1)).GetTotalDays()));
		In.SunDeg = S.SunAltitude();
		In.WindEar = S.LastWind;
		if (const ULyudWeatherSubsystem* Weather = World ? World->GetSubsystem<ULyudWeatherSubsystem>() : nullptr)
		{
			const FLyudSkyWeather W = Weather->GetSky();
			In.Rain = W.Rain;
			In.Fog = W.Fog;
			In.TempC = W.TempC;
		}
		In.Outdoors = S.Outdoors;
		In.SeaDistM = S.bHaveShore ? float(FVector::Dist2D(S.Shore, S.Listener)) / 100.f : 1e9f;
		In.SurfHeightM = S.SurfHeight;
		In.OverWater = S.bOverWater ? 1.f : 0.f;
		// the town's centre: map (-330, 900) m (docs/world_map.md; world cm = map x 100, map y x 100 + the portal's 790)
		In.TownDistM = float(FVector::Dist2D(S.Listener, FVector(-33000.0, 90790.0, 0.0))) / 100.f;
		// (Akademgorodok, map -240.2, 625: Unreal y is the map's + the portal's 7.9 m)
		In.AcademDistM = float(FVector::Dist2D(S.Listener, FVector(-24020.0, 63290.0, 0.0))) / 100.f;
		// a wood's crowns closed overhead (the near conifers, the broadleaves in leaf weigh half)
		In.Canopy = FMath::Clamp(S.Conifer + 0.5f * S.Leafy * S.LeafSeason, 0.f, 1.f);
	}
};

void ULyudSoundscapeSubsystem::UpdateBed()
{
	UWorld* World = GetWorld();
	LyudAudio::FAmbienceParams P;
	const bool bOn = CVarSound.GetValueOnGameThread() > 0 && CVarBed.GetValueOnGameThread() > 0;
	P.Master = bOn && !bVacuum ? MasterVolume * AmbienceVolume : 0.f;

	// indoors: the sky's own test (the pawn under open sky), eased; without a sky there is no outside to hear
	bool bOutdoorsNow = false;
	bool bHaveSky = false;
	if (const ALyudSky* Sky = LyudSkyFind::FirstSky(World))
	{
		bHaveSky = true;
		bOutdoorsNow = Sky->IsPlayerOutdoors();
	}
	if (bBirdFlying)
	{
		bOutdoorsNow = bHaveSky;
	}
	// an open window lets part of the outside in (at most 0.35: under the 0.4 at which the music leaves the room's mood)
	const float WindowAir = FMath::Clamp(OpenAir, 0.f, 1.f) * 0.35f;
	Outdoors = FMath::FInterpTo(Outdoors, bOutdoorsNow ? 1.f : WindowAir, 0.1f, 1.2f);
	P.Enclosure = 1.f - Outdoors;
	ALyudSea* Sea = ALyudSea::Get(World);
	if (Sea && Sea->IsCameraUnderwater())
	{
		P.Enclosure = 0.97f;
	}
	// a voice speaking: the bed steps back ~2 dB; under the pause menu it is heard as through a window, lower
	P.Master *= 1.f - 0.2f * VoiceDuck;
	if (bMenuPaused)
	{
		P.Enclosure = FMath::Max(P.Enclosure, 0.8f);
		P.Master *= 0.7f;
	}

	// Wind at the ear: the local wind where the listener is (docs/wind.md), so it drops in the lee of the cliff, of a
	// house or a wall and comes up on the open beach and the pier. Among trees what is heard is the wind in the crowns
	// overhead, a little sheltered as before: under the canopy the air itself is nearly still, and the leaves' and
	// needles' voices take their strength from this same speed.
	if (const ULyudWindSubsystem* Wind = World->GetSubsystem<ULyudWindSubsystem>())
	{
		const float Trees = FMath::Clamp(Leafy * LeafSeason + Conifer, 0.f, 1.f);
		float Speed = 0.f, Gust = 1.f;
		FVector Air = FVector::ZeroVector;
		if (Wind->IsReliefReady())
		{
			const FLyudLocalWind Ear = Wind->GetLocalWind(Listener);
			Speed = Ear.Speed;
			Gust = Ear.Gust;
			Air = Ear.Velocity;
			LastWind = Speed;
			if (Trees > 0.01f)
			{
				const FLyudLocalWind Crowns = Wind->GetLocalWind(Listener + FVector(0.0, 0.0, 2500.0));
				Speed = FMath::Lerp(Speed, Crowns.Speed * 0.65f, Trees);
			}
		}
		else
		{
			// the land is not read yet (the first seconds of play): 2 m over open ground, as it always was
			const FLyudWindSample S = Wind->GetWindAt(Listener, 2.f, false);
			Gust = S.Gust;
			Air = S.Velocity;
			LastWind = S.Speed;
			Speed = S.Speed * (1.f - 0.35f * Trees);
		}
		P.WindSpeed = Speed;
		P.WindGustiness = Wind->GetGustiness();
		// pan toward where it comes from
		P.WindPan = -float(FVector::DotProduct(Air.GetSafeNormal2D(), ListenerRight.GetSafeNormal2D()));
		LastGust = Gust;
	}
	if (bBirdFlying)
	{
		P.Gain[LyudAudio::Wind] = 0.f;
	}
	// leaves through walls are lost; the wind's rumble still comes
	const float Through = 0.15f + 0.85f * Outdoors;
	P.Leaves = Leafy * LeafSeason * Through;
	P.LeafDry = LeafDry;
	P.Needles = Conifer * Through;

	if (bHaveShore)
	{
		P.SurfHeight = bOpenSea ? 0.f : SurfHeight;      // aboard the motor ship: no beach breaks at her side
		P.SurfPeriod = SurfPeriod;
		P.SurfDistance = float(FVector::Dist(Shore, Listener)) / 100.f;
		P.SurfPan = PanOf(Shore);
	}

	if (const ULyudWeatherSubsystem* Weather = World->GetSubsystem<ULyudWeatherSubsystem>())
	{
		const FLyudSkyWeather W = Weather->GetSky();
		P.Rain = W.Rain;
		P.Snow = W.Snow;
		P.TempC = W.TempC;
		// a roof or canopy overhead drums only out there (indoors the walls already carry it, muffled); a cabin's or
		// a car's thin roof with the open sky all around drums too
		const float OpenSky = ULyudRainFogSubsystem::Get(World) ? ULyudRainFogSubsystem::Get(World)->GetOpenSky() : 0.f;
		P.RainRoof = Roof * FMath::Max(Outdoors, FMath::Clamp(OpenSky * 2.f - 0.4f, 0.f, 1.f));
		// rain at the listener's feet falls on the sea: at the waterline or swimming
		P.RainWater = bHaveShore ? FMath::Clamp(1.f - (float(FVector::Dist2D(Shore, Listener)) / 100.f - 3.f) / 25.f, 0.f, 1.f) * 0.6f : 0.f;
		if (const ALyudSea* SeaHere = ALyudSea::Get(World))
		{
			if (SeaHere->IsSwimmable(Listener) || (Listener.Z < SeaHere->SeaLevel() + 250.f && SeaHere->DepthAt(Listener) > 0.f))
			{
				P.RainWater = 1.f;
			}
		}
		UpdateWeatherVoices(P, Weather->GetModelState(), Sea);
	}
	// indoors the steps sound on the room's floor (linoleum where the room does not say), not on the weather's ground
	P.Floor = Outdoors < 0.5f && !bBirdFlying ? FloorNow() : 0;
	// outdoors on what is underfoot: the promenade's paving, a boardwalk's planks, the beach's sand, the woods' litter...
	if (Outdoors >= 0.5f && !bBirdFlying)
	{
		UpdateGround();
	}
	P.Ground = Ground;
	// field crickets: summer nights (and late evenings) in the warm, not in a strong wind nor at the water's edge; each
	// night other singers (SoundscapeDay.h)
	LyudAudio::Day::FDayInput DayIn;
	FLyudSoundscapeDayFill::Fill(*this, DayIn);
	DayIn.WindEar = P.WindSpeed;
	P.Crickets = LyudAudio::Day::CricketChorus(DayIn);
	P.Night = DayIn.DayIndex - (DayIn.Hour < 12.f ? 1 : 0);
	// on a pier or a boat: the water slopping below
	P.OverWater = bHaveShore && bOverWater && !bBirdFlying ? Outdoors : 0.f;

	if (Bed)
	{
		Bed->SetParams(P);
	}
}

void ULyudSoundscapeSubsystem::UpdateGround()
{
	// the hero's feet: the movement's own floor (no trace of ours), then the land's masks there or what the built thing is
	// made of (SoundscapeDay.h: GroundOf). In the air or on a ladder the last ground stays.
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const ACharacter* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const UCharacterMovementComponent* Move = Hero ? Hero->GetCharacterMovement() : nullptr;
	if (!Move || !Move->CurrentFloor.bBlockingHit)
	{
		return;
	}
	const FHitResult& Hit = Move->CurrentFloor.HitResult;
	const UPrimitiveComponent* Comp = Hit.GetComponent();
	LyudAudio::Day::FGroundInput In;
	In.bBuilt = Comp && !Cast<ALandscapeProxy>(Hit.GetActor());
	if (In.bBuilt)
	{
		if (Comp != GroundComp.Get() || Hit.Item != GroundItem)
		{
			GroundComp = Comp;
			GroundItem = Hit.Item;
			GroundBuilt = BuiltGroundOf(Comp, Hit.Item);
		}
		In.BuiltAs = GroundBuilt;
	}
	else
	{
		GroundComp = nullptr;
		const FVector Feet = Hit.ImpactPoint;
		if (const ULyudTerrainMask* Mask = ULyudTerrainMask::Get())
		{
			In.ForestFloor = Mask->HasForestFloor() ? Mask->GetForestFloor(Feet) : 0.f;
			In.Grass = Mask->GetGrassDensity(Feet);
			In.DuneGrass = Mask->GetDuneGrassDensity(Feet);
		}
		if (const ALyudSea* Sea = ALyudSea::Get(World))
		{
			In.OverHighWaterM = float(Feet.Z - Sea->HighWaterZ()) / 100.f;
			In.OverWetLineM = float(Feet.Z - Sea->WetLineZ()) / 100.f;
		}
		In.SeaDistM = bHaveShore && !bOverWater ? float(FVector::Dist2D(Shore, Feet)) / 100.f : 1e9f;
	}
	Ground = LyudAudio::Day::GroundOf(In);
}

int32 ULyudSoundscapeSubsystem::BuiltGroundOf(const UPrimitiveComponent* Comp, int32 Item)
{
	if (!Comp)
	{
		return -1;
	}
	// Topi's dunes are its own ground, built in chunks round the camera (ALyudTopi's procedural meshes, not the landscape):
	// sand, not the paving every other built thing is taken for
	if (Comp->GetOwner() && Comp->GetOwner()->IsA<ALyudTopi>())
	{
		return LyudAudio::GroundSand;
	}
	// the town's paving blocks say their skin (the promenade's slabs, the square's, granite, the park's gravel paths)
	if (const ALyudPublicSpaces* Spaces = Cast<ALyudPublicSpaces>(Comp->GetOwner()))
	{
		const FName Skin = Spaces->GetBlockSkin(Comp, Item);
		if (!Skin.IsNone())
		{
			static const FName Gravel(TEXT("gravel")), Boards(TEXT("boards")), Rubber(TEXT("rubber"));
			return Skin == Gravel ? LyudAudio::GroundGravel : (Skin == Boards ? LyudAudio::GroundBoards : (Skin == Rubber ? LyudAudio::GroundEarth : LyudAudio::GroundPaving));
		}
	}
	// a thing by the name of its part or its mesh: planks (the Aton coast's boardwalk, the plank bridge, the bird hide and
	// the belvedere, a jetty, the yacht school's slip, a deck), gravel; anything else built is paving (GroundOf)
	FString Name = Comp->GetName();
	if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Comp); Mesh && Mesh->GetStaticMesh())
	{
		Name += TEXT(" ");
		Name += Mesh->GetStaticMesh()->GetName();
	}
	static const TCHAR* const Planks[] = { TEXT("boardwalk"), TEXT("plank"), TEXT("board"), TEXT("jetty"), TEXT("pontoon"), TEXT("belvedere"),
		TEXT("bird_hide"), TEXT("birdhide"), TEXT("deck"), TEXT("gangway"), TEXT("wood") };
	for (const TCHAR* const Word : Planks)
	{
		if (Name.Contains(Word, ESearchCase::IgnoreCase))
		{
			return LyudAudio::GroundBoards;
		}
	}
	return Name.Contains(TEXT("gravel"), ESearchCase::IgnoreCase) ? LyudAudio::GroundGravel : -1;
}

void ULyudSoundscapeSubsystem::UpdateWeatherVoices(LyudAudio::FAmbienceParams& P, const LyudWeather::FWeatherState& S, const ALyudSea* Sea)
{
	using LyudWeather::EPrecip;
	const float Through = 0.15f + 0.85f * Outdoors;
	const float Trees = FMath::Clamp(Leafy * LeafSeason + Conifer, 0.f, 1.f);
	const float Trunks = FMath::Clamp(Leafy + Conifer, 0.f, 1.f);
	// what falls
	P.Drizzle = S.Precip == EPrecip::Drizzle || S.Precip == EPrecip::FreezingDrizzle ? 1.f : 0.f;
	P.Hail = S.Precip == EPrecip::Hail || S.Precip == EPrecip::Graupel || S.Precip == EPrecip::Thunderstorm ? S.Hail : 0.f;
	const bool bShowers = S.Precip == EPrecip::Showers || S.Precip == EPrecip::Thunderstorm || S.Precip == EPrecip::SnowShowers
		|| S.Precip == EPrecip::Hail || S.Precip == EPrecip::Graupel;
	P.Showery = bShowers ? 1.f : FMath::Clamp(S.ShowerCells * 2.f, 0.f, 1.f);
	const float ForcedUmbrella = CVarUmbrella.GetValueOnGameThread();
	P.Umbrella = ForcedUmbrella >= 0.f ? ForcedUmbrella : Umbrella;
	const float ForcedWindows = CVarWindows.GetValueOnGameThread();
	P.Windows = ForcedWindows >= 0.f ? ForcedWindows : FMath::Max(NearWindows, PlaceOwner.IsValid() ? PlaceWindows : 0.f);
	// the ground and the air
	P.SnowDepthCm = S.SnowDepthCm;
	P.SnowDensity = S.SnowDensity;
	P.Fog = S.Fog;
	P.Wet = S.Wet;
	P.Puddles = S.TempC > 0.f && S.SnowDepthCm < 1.f ? 0.6f * LyudMath::SmoothRange(0.5f, 0.9f, S.Wet) : 0.f;
	P.Melt = S.Melt;
	P.Glaze = S.Glaze * Trunks * Through;
	// the trees drip in fog and for a while after rain, not while it still pours and not frozen
	const float AfterRain = S.Wet * S.Wet * (1.f - LyudMath::SmoothRange(0.05f, 0.6f, S.PrecipRate));
	P.Drip = (S.TempC > 0.5f ? 1.f : 0.f) * Trees * FMath::Max(AfterRain, 0.8f * S.Fog) * Through;

	// the sea ice: from the shore out (the beach the surf would break on), its swell, the night's cooling
	P.SeaIce = 0.f;
	P.OnIce = 0.f;
	if (Sea && bHaveShore && S.SeaIceCover > 0.01f && S.SeaIceCm > 0.5f)
	{
		P.SeaIce = S.SeaIceCover;
		P.IceCm = S.SeaIceCm;
		P.IceDistance = float(FVector::Dist2D(Shore, Listener)) / 100.f;
		P.IcePan = PanOf(Shore);
		P.IceSwell = Sea->WaveHeight() / 100.f;
		P.OnIce = Sea->DepthAt(Listener) > 0.f && S.SeaIceCover > 0.5f && S.SeaIceCm > 5.f ? 1.f : 0.f;
	}
	// how fast the air is cooling, C per game hour (smoothed; a jump of the clock or a preset is not a change)
	const double Dh = S.Hours - LastWeatherHours;
	if (LastWeatherHours > -1e8 && Dh > 1e-4 && Dh < 1.0)
	{
		const float Rate = float((S.TempC - LastWeatherTemp) / Dh);
		TempRate = FMath::Lerp(TempRate, FMath::Clamp(Rate, -5.f, 5.f), FMath::Clamp(float(Dh) * 4.f, 0.f, 1.f));
	}
	if (Dh != 0.0)
	{
		LastWeatherHours = S.Hours;
		LastWeatherTemp = S.TempC;
	}
	P.IceTempRate = TempRate;

	// underfoot: the winter's snow field knows the drifts, the cleared paths and where the sea ice holds
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (const ULyudWinterSubsystem* Winter = ULyudWinterSubsystem::Get(this); Winter && Winter->IsReady() && PC && PC->GetPawn())
	{
		const FVector Feet = PC->GetPawn()->GetActorLocation();
		P.UnderfootSnowCm = Winter->GetSnowDepthAt(Feet);
		if (Winter->IsIceWalkable(Feet))
		{
			P.OnIce = 1.f;
		}
	}

	// the lighthouse's fog signal sounds when the visibility drops under ~2 km: the Mayak lighthouse's lantern on the headland
	// (ULyudLighthouseSubsystem, docs/lighthouse.md), else the Mayak station's own lantern
	P.FogSignal = 0.f;
	if (!bLighthouseLooked)
	{
		FVector Horn;
		if (const ULyudLighthouseSubsystem* LH = ULyudLighthouseSubsystem::Get(this); LH && LH->GetHornLocation(Horn))
		{
			bLighthouseLooked = true;
			bHaveLighthouse = true;
			Lighthouse = Horn;
		}
		else if (const ULyudTransportSubsystem* Transport = ULyudTransportSubsystem::Get(this); Transport && Transport->IsRunning())
		{
			bLighthouseLooked = true;
			const int32 Index = Transport->FindStation(TEXT("mayak"));
			const TArray<FLyudTransitStation> Stations = Transport->GetStations();
			if (Stations.IsValidIndex(Index))
			{
				bHaveLighthouse = true;
				Lighthouse = Stations[Index].Entrance + FVector(0, 0, 3000.f);
			}
		}
	}
	if (bHaveLighthouse)
	{
		P.FogSignal = LyudMath::SmoothRange(2500.f, 1200.f, S.VisibilityM);
		P.FogSignalDistance = float(FVector::Dist(Lighthouse, Listener)) / 100.f;
		P.FogSignalPan = PanOf(Lighthouse);
	}

	// tests: lyud.Sound.Force "Name=Value ..."
	TArray<FString> Forces;
	CVarForce.GetValueOnGameThread().ParseIntoArrayWS(Forces);
	for (const FString& F : Forces)
	{
		FString Name, Value;
		if (!F.Split(TEXT("="), &Name, &Value))
		{
			continue;
		}
		const float V = FCString::Atof(*Value);
		if (Name == TEXT("Hail")) P.Hail = V;
		else if (Name == TEXT("Melt")) P.Melt = V;
		else if (Name == TEXT("Glaze")) P.Glaze = V;
		else if (Name == TEXT("Drip")) P.Drip = V;
		else if (Name == TEXT("IceRate")) P.IceTempRate = V;
		else if (Name == TEXT("Puddles")) P.Puddles = V;
		else if (Name == TEXT("FogSignal")) P.FogSignal = V;
	}
}

void ULyudSoundscapeSubsystem::UpdateSteps(float DeltaTime)
{
	// the player's feet: a step each stride on the ground (outdoors the weather decides what it sounds like, indoors the
	// room's floor: UpdateBed's P.Floor)
	const UWorld* World = GetWorld();
	const APlayerController* PC = World->GetFirstPlayerController();
	const ACharacter* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const UCharacterMovementComponent* Move = Hero ? Hero->GetCharacterMovement() : nullptr;
	if (!Bed || !Move || bVacuum || !Move->IsMovingOnGround() || CVarSteps.GetValueOnGameThread() <= 0 || CVarSound.GetValueOnGameThread() <= 0)
	{
		StrideLeft = 0.3f;
		return;
	}
	const float Speed = float(Move->Velocity.Size2D()) / 100.f;
	if (Speed < 0.3f)
	{
		StrideLeft = FMath::Min(StrideLeft, 0.2f);
		return;
	}
	StrideLeft -= Speed * DeltaTime;
	if (StrideLeft <= 0.f)
	{
		// strides lengthen with the pace: ~0.7 m walking, ~1.1 m running
		StrideLeft += FMath::GetMappedRangeValueClamped(FVector2f(1.4f, 4.5f), FVector2f(0.72f, 1.1f), Speed);
		bLeftFoot = !bLeftFoot;
		Bed->Footstep(FMath::GetMappedRangeValueClamped(FVector2f(0.8f, 4.5f), FVector2f(0.6f, 1.4f), Speed), bLeftFoot ? -0.1f : 0.1f);
	}
}

void ULyudSoundscapeSubsystem::SetUmbrella(float Amount)
{
	Umbrella = FMath::Clamp(Amount, 0.f, 1.f);
}

void ULyudSoundscapeSubsystem::SetNearWindows(float Amount)
{
	NearWindows = FMath::Clamp(Amount, 0.f, 1.f);
}

void ULyudSoundscapeSubsystem::UpdateRoomReverb()
{
	static const FName RoomTag(TEXT("LyudRoom"));
	const int32 Want = CVarRoomReverb.GetValueOnGameThread() > 0 && CVarSound.GetValueOnGameThread() > 0 && Outdoors < 0.5f && !bBirdFlying
		&& !bVacuum && !bMusicUnder ? SpaceNow() : -1;
	if (Want == RoomReverbOn)
	{
		return;
	}
	RoomReverbOn = Want;
	if (Want < 0)
	{
		UGameplayStatics::DeactivateReverbEffect(this, RoomTag);
		return;
	}
	if (RoomReverbs.Num() == 0)
	{
		// by what the room is made of: tiles ring longest and brightest, boards warmer, linoleum drier, a carpeted room
		// hardly at all (a town's rooms are small: early reflections close, decays under a second and a bit)
		struct FRoomSpace { float Decay, HFRatio, Gain, GainHF, Early, EarlyDelay, Late, LateDelay; };
		static const FRoomSpace Spaces[5] = {
			{ 0.75f, 0.7f, 0.32f, 0.7f, 0.5f, 0.008f, 1.f, 0.012f },       // boards
			{ 1.1f, 0.9f, 0.35f, 0.85f, 0.8f, 0.006f, 1.2f, 0.011f },      // tiles, stone
			{ 0.6f, 0.75f, 0.3f, 0.7f, 0.55f, 0.007f, 0.9f, 0.01f },       // linoleum
			{ 0.4f, 0.5f, 0.25f, 0.5f, 0.3f, 0.007f, 0.6f, 0.01f },        // carpet
			// a small hard box (a cabin's glass and enamel, a lift's cab): bright first reflections right away, hardly a tail
			{ 0.28f, 0.85f, 0.28f, 0.8f, 0.9f, 0.002f, 0.4f, 0.004f },
		};
		for (const FRoomSpace& Space : Spaces)
		{
			UReverbEffect* Room = NewObject<UReverbEffect>(this);
			Room->Density = 0.8f;
			Room->Diffusion = 0.9f;
			Room->Gain = Space.Gain;
			Room->GainHF = Space.GainHF;
			Room->DecayTime = Space.Decay;
			Room->DecayHFRatio = Space.HFRatio;
			Room->ReflectionsGain = Space.Early;
			Room->ReflectionsDelay = Space.EarlyDelay;
			Room->LateGain = Space.Late;
			Room->LateDelay = Space.LateDelay;
			Room->AirAbsorptionGainHF = 0.994f;
			RoomReverbs.Add(Room);
		}
	}
	// the same tag: the next room's space fades in over the last one's
	UGameplayStatics::ActivateReverbEffect(this, RoomReverbs[Want - 1], RoomTag, 1.f, 0.5f, 1.f);
}

void ULyudSoundscapeSubsystem::SetIndoorFloor(int32 Floor)
{
	IndoorFloor = FMath::Clamp(Floor, 0, 4);
}

void ULyudSoundscapeSubsystem::SetPlace(const UObject* Owner, int32 Floor, int32 Space, float Windows, float Hush)
{
	if (!Owner)
	{
		return;
	}
	if (Floor <= 0)
	{
		// letting go: only the place that holds it (the hero stepping from the diner's door into a cabin's call is not
		// undone by the diner's late "out")
		if (PlaceOwner.Get() == Owner)
		{
			PlaceOwner.Reset();
			PlaceFloor = 0;
			PlaceSpace = 0;
			PlaceWindows = 0.f;
			PlaceHush = 0.f;
		}
		return;
	}
	PlaceOwner = Owner;
	PlaceFloor = FMath::Clamp(Floor, 1, 4);
	PlaceSpace = FMath::Clamp(Space, 0, 5);
	PlaceWindows = FMath::Clamp(Windows, 0.f, 1.f);
	PlaceHush = FMath::Clamp(Hush, 0.f, 1.f);
}

void ULyudSoundscapeSubsystem::SetPassage(const UObject* Owner, bool bOn)
{
	if (!Owner)
	{
		return;
	}
	if (bOn)
	{
		Passages.AddUnique(TWeakObjectPtr<const UObject>(Owner));
	}
	else
	{
		Passages.Remove(TWeakObjectPtr<const UObject>(Owner));
	}
}

int32 ULyudSoundscapeSubsystem::FloorNow() const
{
	if (IndoorFloor > 0)
	{
		return IndoorFloor;
	}
	return PlaceOwner.IsValid() && PlaceFloor > 0 ? PlaceFloor : 3;
}

int32 ULyudSoundscapeSubsystem::SpaceNow() const
{
	if (IndoorFloor > 0)
	{
		return IndoorFloor;
	}
	if (PlaceOwner.IsValid() && PlaceFloor > 0)
	{
		return PlaceSpace > 0 ? PlaceSpace : PlaceFloor;
	}
	return 3;
}

void ULyudSoundscapeSubsystem::SetOpenAir(float Amount)
{
	OpenAir = FMath::Clamp(Amount, 0.f, 1.f);
}

void ULyudSoundscapeSubsystem::OnLightning(FVector Location, float DistanceFromViewM)
{
	if (Bed && CVarSound.GetValueOnGameThread() > 0)
	{
		Bed->Strike(DistanceFromViewM, PanOf(Location));
	}
}

void ULyudSoundscapeSubsystem::OnAnimalEvent(int32 AnimalId, FName Event)
{
	if (CVarSound.GetValueOnGameThread() <= 0)
	{
		return;
	}
	const UAnimalLifeSubsystem* Animals = UAnimalLifeSubsystem::Get(this);
	FAnimalInfo A;
	if (!Animals || !Animals->GetAnimal(AnimalId, A))
	{
		return;
	}
	// a far animal isn't heard at all; and never a din
	const float Dist = float(FVector::Dist(A.Location, Listener)) / 100.f;
	if (Dist > 120.f)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - AnimalSecond > 1.0)
	{
		AnimalSecond = Now;
		AnimalSoundsThisSecond = 0;
	}
	if (++AnimalSoundsThisSecond > 4)
	{
		return;
	}
	const FVector Mouth = A.Location + FVector(0, 0, A.Kind == EAnimalKind::Cat ? 20.f : 45.f);
	const float Muffle = 0.35f + 0.65f * Outdoors;
	FName Pool;
	float Volume = 1.f;
	if (A.Kind == EAnimalKind::Dog)
	{
		if (Event == TEXT("Bark"))
		{
			Pool = A.Breed == TEXT("Shepherd") ? TEXT("dog_bark_big") : (A.Breed == TEXT("Laika") || A.Breed == TEXT("Maru") ? TEXT("dog_bark_laika") : TEXT("dog_bark_medium"));
		}
		else if (Event == TEXT("BarkHappy"))
		{
			Pool = TEXT("dog_bark_happy");     // answering the player who called her
			Volume = 0.9f;
		}
		else if (Event == TEXT("Growl"))
		{
			Pool = TEXT("dog_growl");
			Volume = 0.6f;
		}
		else if (Event == TEXT("Whine"))
		{
			Pool = TEXT("dog_whine");
			Volume = 0.5f;
		}
	}
	else
	{
		if (Event == TEXT("Meow"))
		{
			Pool = TEXT("cat_meow");
			Volume = 0.55f;
		}
		else if (Event == TEXT("Hiss"))
		{
			Pool = TEXT("cat_hiss");
			Volume = 0.6f;
		}
		else if (Event == TEXT("Purr"))
		{
			Pool = TEXT("cat_purr");
			Volume = 0.3f;
		}
	}
	if (!Pool.IsNone())
	{
		// a puppy or a kitten is higher
		const float Pitch = A.bYoung ? 0.18f : 0.f;
		float TakeGain = 1.f;
		if (USoundBase* S = Pick(Pool, &TakeGain))
		{
			const float Gain = Volume * TakeGain * Muffle * MasterVolume * EffectsVolume;
			const float PitchNow = FMath::FRandRange(0.95f, 1.05f) + Pitch;
			if (S->IsLooping())
			{
				// a purr's take is a seamless loop (audio/sfx/animals/cat_purr_01: imported looping): through
				// PlaySoundAtLocation it never ended, and every purr (each 5 s on the lap or under the hand) added one more,
				// left purring on where the cat had been for the rest of the session. Faded out before the next purr is due
				if (UAudioComponent* Once = UGameplayStatics::SpawnSoundAtLocation(this, S, Mouth, FRotator::ZeroRotator, Gain, PitchNow, 0.f, NearAttenuation))
				{
					FTimerHandle FadeLater;
					GetWorld()->GetTimerManager().SetTimer(FadeLater, FTimerDelegate::CreateWeakLambda(Once, [Once]()
					{
						Once->FadeOut(0.8f, 0.f);       // (spawned auto-destroying: gone once faded)
					}), 4.2f, false);
				}
			}
			else
			{
				UGameplayStatics::PlaySoundAtLocation(this, S, Mouth, FRotator::ZeroRotator, Gain, PitchNow, 0.f, NearAttenuation);
			}
		}
	}
}

void ULyudSoundscapeSubsystem::UpdateFar(float DeltaTime)
{
	FarTimer -= DeltaTime;
	if (bVacuum || CVarSound.GetValueOnGameThread() <= 0)
	{
		// the town's murmur is a loop: left as it was, it went on on Europa (and under lyud.Sound 0)
		if (FarTimer <= 0.f)
		{
			FarTimer = 1.f;
			if (TownLoop && TownLoop->IsPlaying())
			{
				TownLoop->FadeOut(0.8f, 0.f);
			}
			// the promenade's and the market's people are loops too, driven only below (UpdateCrowds): let go here
			for (FCrowdLoop* Crowd : { &PromCrowd, &MarketCrowd })
			{
				if (UAudioComponent* CrowdLoop = Crowd->Loop.Get())
				{
					ReleaseLoop(CrowdLoop, 0.8f);
				}
				Crowd->Loop = nullptr;
			}
		}
		return;
	}
	if (FarTimer > 0.f)
	{
		return;
	}
	FarTimer = 1.f;
	const UWorld* World = GetWorld();
	const float SeaDist = bHaveShore ? float(FVector::Dist2D(Shore, Listener)) / 100.f : 1e9f;
	const FVector SeaDir = bHaveShore ? (Shore - Listener).GetSafeNormal2D() : FVector::ForwardVector;
	// how often each comes now, and the town's murmur: by the clock, the weather and where the listener is (SoundscapeDay.h)
	LyudAudio::Day::FDayInput DayIn;
	FLyudSoundscapeDayFill::Fill(*this, DayIn);
	const LyudAudio::Day::FFarRates Rates = LyudAudio::Day::FarRates(DayIn);

	// a Poisson clock per kind: Rate = expected per minute now
	auto Due = [this](FName Kind, float PerMinute)
	{
		if (PerMinute <= 0.f)
		{
			NextFar.Remove(Kind);
			return false;
		}
		double* Next = NextFar.Find(Kind);
		if (!Next)
		{
			NextFar.Add(Kind, PlayTime + 60.0 / PerMinute * -FMath::Loge(FMath::Max(FMath::FRand(), 0.05f)));
			return false;
		}
		if (PlayTime < *Next)
		{
			return false;
		}
		*Next = PlayTime + 60.0 / PerMinute * -FMath::Loge(FMath::Max(FMath::FRand(), 0.05f));
		return true;
	};
	const float Out = Outdoors;
	const float Vol = 0.25f + 0.75f * Out;
	// the far ones are placed 300 m off in their direction, swung a little, so they come from somewhere
	auto FarPoint = [this](const FVector& Dir, float SwingDeg)
	{
		return Listener + Dir.RotateAngleAxis(FMath::FRandRange(-SwingDeg, SwingDeg), FVector::UpVector) * 30000.f + FVector(0, 0, 500.f);
	};
	// (ships differ: each horn a little higher or lower)
	if (bHaveShore && SeaDist < 2500.f && Due(TEXT("ship_horn_far"), Rates.ShipHorn))
	{
		PlayAt(TEXT("ship_horn_far"), FarPoint(SeaDir, 40.f), 0.55f * Vol, FarAttenuation, 0.05f);
	}
	if (bHaveShore && Due(TEXT("foghorn_far"), Rates.Foghorn))
	{
		PlayAt(TEXT("foghorn_far"), FarPoint(SeaDir, 25.f), 0.6f * Vol, FarAttenuation, 0.05f);
	}
	if (bHaveShore && Due(TEXT("buoy_bell"), Rates.Buoy))
	{
		PlayAt(TEXT("buoy_bell"), FarPoint(SeaDir, 30.f), 0.35f * Vol, FarAttenuation, 0.03f);
	}
	// dogs answering each other across the valley at night, away from the sea
	const FVector Inland = bHaveShore ? -SeaDir : FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f).GetSafeNormal();
	if (Due(TEXT("dog_bark_far"), Rates.DogFar))
	{
		PlayAt(TEXT("dog_bark_far"), FarPoint(Inland, 70.f), 0.4f, FarAttenuation, 0.06f);
	}
	// the North's steaming cone (north.json cones "cone", map -560, 3535: Unreal y is the map's + the portal's 7.9 m)
	// grumbling now and then under the Fumarole Valley: the bed's thunder voice, always a far low roll (SoundscapePlaces.h)
	{
		static const FVector2D Cone(-56000.0, 354290.0);
		const float ConeM = float(FVector2D::Distance(Cone, FVector2D(Listener.X, Listener.Y))) / 100.f;
		if (Bed && Due(TEXT("volcano"), LyudAudio::Places::VolcanoRumble(ConeM, DayIn.WindEar, DayIn.SunDeg)))
		{
			Bed->Strike(ConeM + LyudAudio::Places::VolcanoDepthM, PanOf(FVector(Cone.X, Cone.Y, Listener.Z)), LyudAudio::Places::VolcanoGain(ConeM));
		}
	}
	// the town's murmur: by the town's own clock, round the town, outdoors, stepping back by the surf (SoundscapeDay.h);
	// one loop of 20 s heard all day, so its level wanders a little and each time it comes up it starts elsewhere in it
	if (TownLoop && TownLoop->GetSound())
	{
		if (PlayTime >= TownDriftNext)
		{
			TownDrift = FMath::FRandRange(0.8f, 1.12f);
			TownDriftNext = PlayTime + FMath::FRandRange(5.f, 11.f);
		}
		const float Target = MasterVolume * AmbienceVolume * 0.18f * LyudAudio::Day::TownMurmur(DayIn) * TownDrift * (1.f - 0.25f * VoiceDuck);
		if (Target > 0.01f && !TownLoop->IsPlaying())
		{
			// (a looping wave reports an endless duration: then the take's own ~20 s)
			const float Len = TownLoop->GetSound()->GetDuration();
			const float Span = Len > 1.f && Len < 600.f ? Len - 1.f : 18.f;
			TownLoop->FadeIn(4.f, Target, FMath::FRandRange(0.f, Span));
			TownFadeInEnds = PlayTime + 4.0;
		}
		else if (Target <= 0.01f && TownLoop->IsPlaying())
		{
			// once: a fade started again every second from where it got to never reaches its end, so never stops
			if (TownLoop->GetPlayState() != EAudioComponentPlayState::FadingOut)
			{
				TownLoop->FadeOut(4.f, 0.f);
			}
		}
		else if (TownLoop->IsPlaying() && PlayTime >= TownFadeInEnds && TownLoop->GetPlayState() != EAudioComponentPlayState::FadingOut)
		{
			// (not during the fade-in: a new adjustment every second restarted it from where it had got to, so it came up
			// in a second, not four; followed over 3 s each second, the level glides)
			TownLoop->AdjustVolume(3.f, Target);
		}
	}
	// the promenade's evening and the market's morning: their people
	{
		const FDateTime Now = UGameCalendar::NowIn(World);
		UpdateCrowds(DayIn.Rain, DayIn.DayOfYear, DayIn.Hour, int32(Now.GetDayOfWeek()));
	}
	// a roof or a canopy right overhead (rain drums on it)
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudSoundRoof), false);
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		Q.AddIgnoredActor(PC->GetPawn());
	}
	Roof = World->LineTraceSingleByChannel(Hit, Listener, Listener + FVector(0, 0, 1000.f), ECC_Visibility, Q) ? 1.f : 0.f;
}

void ULyudSoundscapeSubsystem::UpdateCrowds(float Rain, float DayOfYearNow, float HourNow, int32 DayOfWeek)
{
	// No take of their own yet: the weekend fair's wordless crowd (two takes: voices near and far, laughs, feet on the
	// paving), quieter than the fair's lane. Heard only near the place (NearAttenuation: gone ~80 m off), from its nearest
	// point, so walking along the promenade the stroll keeps beside you and on the beach below it is a murmur up the wall.
	// The promenade's walk (Unreal metres, its middle from the south end to short of the weekend fair's lane, which has
	// its own crowd: Content/City/public_spaces.json "promenade" blocks)
	static const FVector2D PromLine[] = { FVector2D(94.5, 392.0), FVector2D(102.6, 640.0), FVector2D(114.4, 840.0), FVector2D(131.5, 1040.0), FVector2D(140.0, 1140.0) };
	const int32 NumProm = int32(UE_ARRAY_COUNT(PromLine));
	FVector2D Best(PromLine[0]);
	double BestD2 = 1e30;
	const FVector2D Me(Listener.X / 100.0, Listener.Y / 100.0);
	for (int32 I = 0; I + 1 < NumProm; I++)
	{
		const FVector2D A = PromLine[I], AB = PromLine[I + 1] - PromLine[I];
		const double T = FMath::Clamp(FVector2D::DotProduct(Me - A, AB) / FMath::Max(AB.SizeSquared(), 1.0), 0.0, 1.0);
		const FVector2D On = A + AB * T;
		const double D2 = FVector2D::DistSquared(On, Me);
		if (D2 < BestD2)
		{
			BestD2 = D2;
			Best = On;
		}
	}
	const ULyudStreetLife* Street = ULyudStreetLife::Get(this);
	const bool bStroll = Street && Street->IsOn(TEXT("prom_evening"));
	DriveCrowd(PromCrowd, bStroll ? 0.28f : 0.f, FVector(Best.X * 100.0, Best.Y * 100.0, -3840.0));
	// the market shell (P-MARKET, map -67, 865: Unreal y is the map's + the portal's 7.9 m)
	LyudAudio::Day::FDayInput In;
	In.Hour = HourNow;
	In.DayOfYear = DayOfYearNow;
	In.Rain = Rain;
	In.Outdoors = 1.f;
	DriveCrowd(MarketCrowd, 0.32f * LyudAudio::Day::MarketCrowd(In, DayOfWeek), FVector(-6700.0, 87290.0, -3450.0));
}

void ULyudSoundscapeSubsystem::DriveCrowd(FCrowdLoop& Crowd, float Level, const FVector& At)
{
	UAudioComponent* Loop = Crowd.Loop.Get();
	const bool bWant = Level > 0.02f && Outdoors > 0.3f && !bBirdFlying && FVector::DistSquared(At, Listener) < FMath::Square(15000.0);
	if (!bWant)
	{
		if (Loop)
		{
			ReleaseLoop(Loop, 4.f);
			Crowd.Loop = nullptr;
		}
		return;
	}
	if (!Loop)
	{
		// at the take's top level (the sliders follow it: FollowLoopSliders), the crowd's own level as the fade's;
		// (a pool not in yet gives nothing: asked again next second)
		Loop = Holder ? AttachLoop(TEXT("wfair_crowd"), Holder->GetRootComponent(), 1.f, false, 0.f) : nullptr;
		if (!Loop)
		{
			return;
		}
		// from its own place in the take, swelling up over a few seconds
		Loop->SetWorldLocation(At);
		Loop->FadeIn(4.f, Level, FMath::FRandRange(0.f, 20.f));
		Crowd.Loop = Loop;
		Crowd.Level = Level;
		Crowd.FadeEnds = PlayTime + 4.0;
		return;
	}
	Loop->SetWorldLocation(At);
	// the market fills and empties over the morning: followed over 3 s, never inside the fade-in (it would restart it)
	if (PlayTime >= Crowd.FadeEnds && FMath::Abs(Level - Crowd.Level) > 0.01f && Loop->GetPlayState() != EAudioComponentPlayState::FadingOut)
	{
		Loop->AdjustVolume(3.f, Level);
		Crowd.Level = Level;
	}
}

void ULyudSoundscapeSubsystem::UpdateClub()
{
	// the computer club: its people typing, clicking and playing, found once (people's meshes are SK_<Id> humans)
	UWorld* World = GetWorld();
	// the people's three pools load in the background (the club's group, first): the stations are made once they are in,
	// or a first tick before them found no sound for anyone and marked the level as having nobody, the typing never heard
	static const FName PeoplePools[] = { FName(TEXT("keyboard_typing")), FName(TEXT("mouse_clicks")), FName(TEXT("console_game_far")) };
	bool bPeopleIn = true;
	if (ClubLoops.Num() == 0)
	{
		for (const FName& PeoplePool : PeoplePools)
		{
			if (FPool* Waiting = Pools.Find(PeoplePool); Waiting && !Waiting->bLoaded)
			{
				AskPool(PeoplePool, *Waiting);
				const FPool* Now = Pools.Find(PeoplePool);
				bPeopleIn &= !Now || Now->bLoaded;
			}
		}
	}
	if (ClubLoops.Num() == 0 && bPeopleIn)
	{
		int32 K = 0;
		for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
		{
			const USkeletalMeshComponent* Mesh = It->GetSkeletalMeshComponent();
			const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
			if (!Asset || !Asset->GetPathName().Contains(TEXT("/Characters/Humans/")))
			{
				continue;
			}
			// people sit at their computers: the keyboard is in front of the chest
			const FName Pool = (K % 4 == 3) ? FName(TEXT("console_game_far")) : (K % 4 == 1 ? FName(TEXT("mouse_clicks")) : FName(TEXT("keyboard_typing")));
			K++;
			USoundBase* S = Pick(Pool);
			if (!S)
			{
				continue;
			}
			UAudioComponent* A = NewObject<UAudioComponent>(Holder);
			A->SetSound(S);
			A->bAutoActivate = false;
			A->bAllowSpatialization = true;
			A->AttenuationSettings = RoomAttenuation;
			A->SetWorldLocation(It->GetActorLocation() + It->GetActorForwardVector() * 40.f + FVector(0, 0, 80.f));
			A->RegisterComponent();
			ClubLoops.Add(A);
			ClubPeople.Add(*It);
			ClubPools.Add(Pool);
			// (each starts at its own moment: the room does not begin typing in chorus)
			ClubNext.Add(PlayTime + FMath::FRandRange(0.5f, 6.f));
		}
		if (ClubLoops.Num() == 0)
		{
			// nobody in this level: don't look again
			ClubLoops.Add(nullptr);
			ClubPeople.Add(nullptr);
			ClubPools.Add(NAME_None);
			ClubNext.Add(0.0);
		}
	}
	const float Inside = 1.f - Outdoors;
	const bool bOn = CVarSound.GetValueOnGameThread() > 0;
	// behind a wall (the hero's own room off the hall): the room and its people further off
	const float Behind = 1.f - 0.6f * (PlaceOwner.IsValid() ? PlaceHush : 0.f);
	// people's sounds are short takes played now and then, not loops: a burst, a breath or a longer stop, the next burst
	// another take (SoundscapePlaces.h ClubPause): one take played again and again at one level was a loop with gaps
	float Nearest = 1e9f;
	for (int32 I = 0; I < ClubLoops.Num(); I++)
	{
		UAudioComponent* A = ClubLoops[I];
		if (!A)
		{
			continue;
		}
		const float D = float(FVector::Dist(A->GetComponentLocation(), Listener)) / 100.f;
		Nearest = FMath::Min(Nearest, D);
		// only somebody who is at their station types: not an empty chair (its person went out: the placed body is
		// hidden), nor a stand-in the level keeps hidden
		const AActor* Who = ClubPeople.IsValidIndex(I) ? ClubPeople[I].Get() : nullptr;
		if (!Who || Who->IsHidden())
		{
			if (A->IsPlaying() && A->GetPlayState() != EAudioComponentPlayState::FadingOut)
			{
				A->FadeOut(0.3f, 0.f);
			}
			continue;
		}
		if (!bOn || D >= 25.f || A->IsPlaying() || !ClubNext.IsValidIndex(I) || PlayTime < ClubNext[I])
		{
			continue;
		}
		float TakeGain = 1.f;
		if (USoundBase* S = ClubPools.IsValidIndex(I) ? Pick(ClubPools[I], &TakeGain) : nullptr)
		{
			A->SetSound(S);
		}
		A->SetVolumeMultiplier(0.6f * TakeGain * LyudAudio::Places::ClubBurstLevel(FMath::FRand()) * Behind * MasterVolume * EffectsVolume);
		A->SetPitchMultiplier(FMath::FRandRange(0.96f, 1.04f));
		A->Play(FMath::FRandRange(0.f, 2.f));
		// the next burst after this one has played out (its length unknown here: the take's, ~5 s) and a pause
		const float Len = A->GetSound() ? A->GetSound()->GetDuration() : 5.f;
		ClubNext[I] = PlayTime + FMath::Clamp(Len > 1.f && Len < 60.f ? Len - 1.f : 5.f, 1.f, 10.f) + LyudAudio::Places::ClubPause(FMath::FRand());
	}
	// the club's room tone: fans and monitors, where its people are; one loop of 20 s heard for the first hour of the game,
	// so it starts somewhere else in it each time it comes up and its level breathes a little, slowly
	if (RoomTone && RoomTone->GetSound())
	{
		if (PlayTime >= ClubToneDriftNext)
		{
			float Next = 0.f;
			LyudAudio::Places::Drift(FMath::FRand(), FMath::FRand(), 0.85f, 1.08f, 6.f, 14.f, ClubToneDrift, Next);
			ClubToneDriftNext = PlayTime + Next;
		}
		// (0.38: under a person typing at the next desk, -38 against -36 LUFS; at 0.5 the fans stood over the people)
		const float Target = bOn ? MasterVolume * AmbienceVolume * 0.38f * Inside * LyudMath::SmoothRange(60.f, 15.f, Nearest) * (1.f - 0.25f * VoiceDuck)
			* ClubToneDrift * Behind : 0.f;
		if (Target > 0.01f && !RoomTone->IsPlaying())
		{
			// (a looping wave reports an endless duration: then the take's own ~20 s)
			const float Len = RoomTone->GetSound()->GetDuration();
			const float Span = Len > 1.f && Len < 600.f ? Len - 1.f : 18.f;
			RoomTone->FadeIn(2.f, Target, FMath::FRandRange(0.f, Span));
			ClubToneFadeInEnds = PlayTime + 2.0;
		}
		else if (Target <= 0.01f && RoomTone->IsPlaying())
		{
			if (RoomTone->GetPlayState() != EAudioComponentPlayState::FadingOut)
			{
				RoomTone->FadeOut(2.f, 0.f);
			}
		}
		else if (RoomTone->IsPlaying() && PlayTime >= ClubToneFadeInEnds && RoomTone->GetPlayState() != EAudioComponentPlayState::FadingOut)
		{
			// (not during the fade-in: an adjustment every half second restarted it, so it came up in half a second)
			RoomTone->AdjustVolume(1.5f, Target);
		}
	}
}

FName ULyudSoundscapeSubsystem::ComputeMood() const
{
	const FString Forced = CVarMusicMood.GetValueOnGameThread();
	if (!Forced.IsEmpty())
	{
		return FName(*Forced);
	}
	if (bBirdFlying)
	{
		return TEXT("flight");
	}
	// a passage (a station's hall and its lift, a cabin): what was playing outside goes on through it
	if (!Mood.IsNone() && Mood != TEXT("flight"))
	{
		for (const TWeakObjectPtr<const UObject>& Through : Passages)
		{
			if (Through.IsValid())
			{
				return Mood;
			}
		}
	}
	if (Outdoors < 0.4f)
	{
		// a cable car's cabin, a carriage, a kiosk: a roof over the head but the open sky all round, so the outdoor moods go
		// on (a ride is not a room); the club's mood is for the rooms inside buildings
		const ULyudRainFogSubsystem* RainFog = ULyudRainFogSubsystem::Get(this);
		if (!RainFog || RainFog->GetOpenSky() < 0.75f)
		{
			return TEXT("club");
		}
	}
	const UWorld* World = GetWorld();
	const ULyudWeatherSubsystem* Weather = World->GetSubsystem<ULyudWeatherSubsystem>();
	const FLyudSkyWeather W = Weather ? Weather->GetSky() : FLyudSkyWeather();
	if (W.Thunder > 0.15f || LastWind > 14.f)
	{
		return TEXT("storm");
	}
	if (W.Rain > 0.3f)
	{
		return W.Snow > 0.5f ? TEXT("snow") : TEXT("rain");
	}
	const float Sun = SunAltitude();
	const float Hour = float(UGameCalendar::NowIn(World).GetTimeOfDay().GetTotalHours());
	if (Sun < -6.f)
	{
		return DayOfYear() < 75.f || DayOfYear() > 335.f ? TEXT("snow") : TEXT("night");
	}
	if (Sun < 10.f)
	{
		return Hour < 12.f ? TEXT("dawn") : TEXT("dusk");
	}
	// by the surf, or out over the water on the pier or a boat (the waves break far behind there, but it is the sea; and on
	// the motor ship's deck, out of sight of any breaking water, it is nothing else)
	if (bOverWater || (bHaveShore && FVector::Dist2D(Shore, Listener) < 6000.f))
	{
		return TEXT("sea");
	}
	return TEXT("day");
}

void ULyudSoundscapeSubsystem::PlayNextCue()
{
	SilenceUntil = 0.0;
	CueEnds = 0.0;
	// start a fresh cue now: the old one fades on the other component
	UAudioComponent* Old = bMusicOnA ? MusicA : MusicB;
	if (Old && Old->IsPlaying())
	{
		Old->FadeOut(4.f, 0.f);
	}
	CurrentCue = NAME_None;
	FadingOutUntil = 0.0;
	UpdateMusic();
}

void ULyudSoundscapeSubsystem::SetMusicHold(const UObject* Owner, bool bHold)
{
	if (!Owner)
	{
		return;
	}
	if (bHold)
	{
		MusicHolds.AddUnique(TWeakObjectPtr<const UObject>(Owner));
	}
	else
	{
		MusicHolds.Remove(TWeakObjectPtr<const UObject>(Owner));
	}
}

void ULyudSoundscapeSubsystem::UpdateMusic()
{
	if (!MusicA || !MusicB)
	{
		return;
	}
	MusicHolds.RemoveAllSwap([](const TWeakObjectPtr<const UObject>& H) { return !H.IsValid(); });
	Passages.RemoveAllSwap([](const TWeakObjectPtr<const UObject>& H) { return !H.IsValid(); });
	const bool bHeld = MusicHolds.Num() > 0;
	if (bMusicWasHeld && !bHeld)
	{
		// a record, a band, a festival's tune just stopped (or was walked away from): a breath of quiet before the ambient
		// music comes back, not a cue fading in over the last bars
		SilenceUntil = FMath::Max(SilenceUntil, PlayTime + 12.0);
	}
	bMusicWasHeld = bHeld;
	const bool bOn = CVarSound.GetValueOnGameThread() > 0 && CVarMusic.GetValueOnGameThread() > 0 && Cues.Num() > 0 && !bVacuum && !bHeld;
	UAudioComponent* Cur = bMusicOnA ? MusicA : MusicB;
	// the mood changes once the moment has asked for it for a few seconds: a step through a door and back, a gust over
	// the storm's line, does not end a cue and start another
	const FName NewMood = ComputeMood();
	if (NewMood != PendingMood)
	{
		PendingMood = NewMood;
		PendingMoodSince = PlayTime;
	}
	const bool bMoodChanged = NewMood != Mood && (Mood.IsNone() || PlayTime - PendingMoodSince >= 3.0);
	if (bMoodChanged)
	{
		Mood = NewMood;
	}
	if (!bOn)
	{
		// once: restarted every half second the fade never ends, and the held cue never stops
		if (Cur->IsPlaying() && Cur->GetPlayState() != EAudioComponentPlayState::FadingOut)
		{
			Cur->FadeOut(2.f, 0.f);
		}
		CurrentCue = NAME_None;
		return;
	}
	// the level the cue comes in at; after that UpdateMusicLevel follows the sliders, the voices and the menu
	const float Volume = MusicTarget();
	if (!CurrentCue.IsNone())
	{
		const FCue* Playing = Cues.FindByPredicate([this](const FCue& C) { return C.Name == CurrentCue; });
		// a big change of place or state (into the club, into the air, a storm) ends the cue: the next one fits
		const bool bClash = bMoodChanged && Playing && !Playing->Moods.Contains(Mood)
			&& (Mood == TEXT("club") || Mood == TEXT("flight") || Mood == TEXT("storm") || (Playing->Moods.Contains(TEXT("club")) || Playing->Moods.Contains(TEXT("flight"))));
		if (bClash)
		{
			Cur->FadeOut(6.f, 0.f);
			CurrentCue = NAME_None;
			// flight and the club get their music at once; the rest after a breath
			SilenceUntil = PlayTime + ((Mood == TEXT("flight") || Mood == TEXT("club")) ? 5.0 : 20.0);
			return;
		}
		if (PlayTime >= CueEnds)
		{
			CurrentCue = NAME_None;
			// a silence: a minute or three, shorter in the air
			const double Gap = (Mood == TEXT("flight") ? FMath::FRandRange(15.f, 40.f) : FMath::FRandRange(50.f, 160.f)) * CVarMusicGap.GetValueOnGameThread();
			SilenceUntil = PlayTime + Gap;
		}
		return;
	}
	if (PlayTime < SilenceUntil)
	{
		return;
	}
	// not under somebody's words (a station's announcement, a talk): the cue waits for the line to end and swells after it
	if (VoiceDuck > 0.3f)
	{
		return;
	}
	// the cue: of this mood, not one of the last few; else of a neighbouring mood
	auto Candidates = [this](FName M)
	{
		TArray<const FCue*> Out;
		for (const FCue& C : Cues)
		{
			if (C.Moods.Contains(M) && !RecentCues.Contains(C.Name))
			{
				Out.Add(&C);
			}
		}
		return Out;
	};
	TArray<const FCue*> Pick = Candidates(Mood);
	for (FName F : MoodFallbacks(Mood))
	{
		if (Pick.Num() > 0)
		{
			break;
		}
		Pick = Candidates(F);
	}
	if (Pick.Num() == 0)
	{
		RecentCues.Reset();
		Pick = Candidates(Mood);
	}
	if (Pick.Num() == 0)
	{
		SilenceUntil = PlayTime + 30.0;
		return;
	}
	const FCue* C = Pick[FMath::RandRange(0, Pick.Num() - 1)];
	bMusicOnA = !bMusicOnA;
	UAudioComponent* Next = bMusicOnA ? MusicA : MusicB;
	Next->SetSound(C->Sound);
	Next->FadeIn(4.f, Volume);
	MusicLevel = Volume;
	MusicFadeInEnds = PlayTime + 4.0;
	CurrentCue = C->Name;
	CueEnds = PlayTime + FMath::Max(C->Seconds, 10.f);
	RecentCues.Add(C->Name);
	if (RecentCues.Num() > 4)
	{
		RecentCues.RemoveAt(0);
	}
}

void ULyudSoundscapeSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !Holder)
	{
		return;
	}
	PlayTime += DeltaTime;
	// (the sliders are public properties: one compare a tick catches a write that did not come through SetVolumes)
	FollowLoopSliders();
	UpdateListener();
	TreeTimer -= DeltaTime;
	if (TreeTimer <= 0.f)
	{
		TreeTimer = 2.f;
		UpdateTrees();
	}
	SurfTimer -= DeltaTime;
	if (SurfTimer <= 0.f)
	{
		SurfTimer = 1.f;
		UpdateSurf();
	}
	ParamTimer -= DeltaTime;
	if (ParamTimer <= 0.f)
	{
		ParamTimer = 0.1f;
		UpdateMusicLevel(0.1f);
		UpdateBed();
		UpdateRoomReverb();
	}
	UpdateFar(DeltaTime);
	UpdateSteps(DeltaTime);
	ClubTimer -= DeltaTime;
	if (ClubTimer <= 0.f)
	{
		ClubTimer = 0.5f;
		UpdateClub();
		UpdateMusic();
	}
	if (CVarSoundscapeDebug.GetValueOnGameThread() > 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(int32(0x50D5C), 0.f, FColor::Emerald, DebugReport());
	}
}

FString ULyudSoundscapeSubsystem::DebugReport() const
{
	float Rms[LyudAudio::NumVoices] = {};
	if (Bed)
	{
		Bed->GetVoiceRms(Rms);
	}
	LyudAudio::Day::FDayInput DayIn;
	FLyudSoundscapeDayFill::Fill(*this, DayIn);
	return FString::Printf(TEXT("SOUND outdoors %.2f wind %.1f m/s gust %.2f leaves %.2f (season %.2f dry %.2f) needles %.2f surf %s %.0f m h %.2f T %.1f roof %.0f bird %d | ")
		TEXT("rms wind %.3f leaves %.3f surf %.3f rain %.3f crickets %.3f thunder %.3f snow %.3f drips %.3f ice %.3f signal %.3f steps %.3f | ")
		TEXT("lighthouse %s %.0f m air %+.2f C/h | day: town %.2f crickets %.2f dogs %.2f/min over water %d | music mood %s cue %s silence %.0f s | sounds %d cues %d"),
		Outdoors, LastWind, LastGust, Leafy, LeafSeason, LeafDry, Conifer, bHaveShore ? TEXT("yes") : TEXT("no"),
		bHaveShore ? FVector::Dist(Shore, Listener) / 100.f : -1.f, SurfHeight, SurfPeriod, Roof, bBirdFlying ? 1 : 0,
		Rms[0], Rms[1], Rms[2], Rms[3], Rms[4], Rms[5], Rms[6], Rms[7], Rms[8], Rms[9], Rms[10],
		bHaveLighthouse ? TEXT("yes") : TEXT("no"), bHaveLighthouse ? FVector::Dist(Lighthouse, Listener) / 100.f : -1.f, TempRate,
		LyudAudio::Day::TownMurmur(DayIn), LyudAudio::Day::CricketChorus(DayIn), LyudAudio::Day::FarRates(DayIn).DogFar, bOverWater ? 1 : 0,
		*Mood.ToString(), *CurrentCue.ToString(),
		FMath::Max(SilenceUntil - PlayTime, 0.0), CueRefs.Num(), Cues.Num())
		+ FString::Printf(TEXT(" | indoors: floor %d space %d place %s windows %.2f hush %.2f passage %d"), FloorNow(), SpaceNow(),
			PlaceOwner.IsValid() ? *PlaceOwner->GetName() : TEXT("-"), PlaceOwner.IsValid() ? PlaceWindows : 0.f, PlaceOwner.IsValid() ? PlaceHush : 0.f,
			Passages.Num());
}

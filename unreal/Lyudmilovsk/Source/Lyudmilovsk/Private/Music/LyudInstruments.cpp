// The hero's pianos and guitar: free play on the keyboard, the tunes he knows as an easy rhythm game, the people round him
// listening, clapping and (by a bonfire) singing along (docs/instruments.md).

#include "Music/LyudInstruments.h"
#include "LyudStr.h"

#include "Audio/LyudSoundscape.h"
#include "City/LyudCityThings.h"
#include "Components/AudioComponent.h"
#include "Dev/LyudDev.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Festival/LyudFestival.h"
#include "GameFramework/PlayerController.h"
#include "Hand/LyudHeldProp.h"
#include "HeroCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudMath.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Music/InstrumentSynth.h"
#include "Music/SLyudInstrument.h"
#include "Music/TunesModel.h"
#include "North/LyudCampfire.h"
#include "People/PeopleLife.h"
#include "People/TownTalk.h"
#include "Sound/SoundWaveProcedural.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudLeaveKey.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudInstr, Log, All);

const FName ULyudInstruments::GuitarItem(TEXT("guitar"));

namespace LyudInstr
{
	/** The tunes of Content/Music/tunes.txt, in its order. */
	struct FTuneBook
	{
		TArray<LyudTunes::FTune> Tunes;
	};
}

namespace LyudInstrImpl
{
	constexpr int32 Rate = 32000;
	/** How far ahead of the device the notes are rendered: short, so a key sounds when it is pressed. */
	constexpr float AheadSeconds = 0.05f;
	constexpr int32 MaxBlock = Rate / 8;

	/** The keyboard: white keys A S D F G H J K L ; ' (C to F above the next C), black W E T Y U O P. */
	struct FKeyNote { FKey Key; int32 Semi; };
	const TArray<FKeyNote>& KeyNotes()
	{
		static const TArray<FKeyNote> K = {
			{EKeys::A, 0}, {EKeys::W, 1}, {EKeys::S, 2}, {EKeys::E, 3}, {EKeys::D, 4}, {EKeys::F, 5}, {EKeys::T, 6},
			{EKeys::G, 7}, {EKeys::Y, 8}, {EKeys::H, 9}, {EKeys::U, 10}, {EKeys::J, 11}, {EKeys::K, 12}, {EKeys::O, 13},
			{EKeys::L, 14}, {EKeys::P, 15}, {EKeys::Semicolon, 16}, {EKeys::Apostrophe, 17},
		};
		return K;
	}

	/** 1..9 (built on first use: InputCore's EKeys are statics of another module, unordered against ours in a packaged build). */
	const FKey& Digit(int32 I)
	{
		static const FKey D[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		return D[FMath::Clamp(I, 0, 8)];
	}

	/** The act id without a staff variant's "@role". */
	FString BareAct(const FString& Act)
	{
		int32 At = INDEX_NONE;
		return Act.FindChar(TEXT('@'), At) ? Act.Left(At) : Act;
	}
}

ULyudInstruments::ULyudInstruments() = default;
ULyudInstruments::~ULyudInstruments() = default;

ULyudInstruments* ULyudInstruments::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudInstruments>() : nullptr;
}

// ------------------------------------------------------------------------------------------------------------- the life cycle

void ULyudInstruments::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Synth = MakePimpl<LyudInstr::FSynth>(LyudInstrImpl::Rate);
	Game = MakePimpl<LyudTunes::FRhythm>();
	Book = MakePimpl<LyudInstr::FTuneBook>();
	Pcm.Reserve(LyudInstrImpl::MaxBlock);
	Mix.Reserve(LyudInstrImpl::MaxBlock);
	NoteOffs.Reserve(64);
	LoadTunes();

	if (ULyudCityThings* Things = Collection.InitializeDependency<ULyudCityThings>())
	{
		OpenHandle = Things->OnOpen.AddUObject(this, &ULyudInstruments::OnCityOpen);
		Things->AddActHook(ULyudCityThings::FActHook::CreateUObject(this, &ULyudInstruments::OnCityAct));
	}
	AfterLoad();
}

void ULyudInstruments::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// learned tunes and the times each was played: kept with the save (as ULyudMusic does, once the world plays)
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Instruments"), this);
		LoadHandle = Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			// loaded over the keyboard (the pause menu's load): the loaded game starts with the instrument put away and the
			// view where the save has it (not eased back to the pitch before playing, which belongs to the other game)
			PutAwayNow();
			if (Save && !Save->Records.Contains(TEXT("Instruments")))
			{
				// a save from before the instruments: only the tunes everybody knows
				Learned.Reset();
				Played.Reset();
			}
			AfterLoad();
		});
		NewGameHandle = Saves->OnNewGame.AddWeakLambda(this, [this] { StartOver(); });
		// the bests are forgotten before a save is read in: one made before they were kept has none (the record's fields
		// are read over this object, so a field it lacks would keep the game left's)
		BeforeLoadHandle = Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { Best.Reset(); });
		// saved while playing (the pause menu over the keyboard): the view is written as it was before it went down to the
		// hands, so the load does not stand him looking at his feet
		SaveHandle = Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			if (Save && (IsOpen() || LookT < 1.f))
			{
				Save->ControlRotation.Pitch = IsOpen() ? PitchBefore : LookTo;
			}
		});
	}
}

void ULyudInstruments::Deinitialize()
{
	Close();
	if (Hands.IsValid())
	{
		Hands->Destroy(GetWorld(), this);
	}
	if (Voice)
	{
		Voice->Stop();
		Voice = nullptr;
	}
	Wave = nullptr;
	if (UWorld* World = GetWorld())
	{
		if (ULyudCityThings* Things = World->GetSubsystem<ULyudCityThings>())
		{
			Things->OnOpen.Remove(OpenHandle);
			Things->RemoveActHooks(this);
		}
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			Saves->OnAfterLoad.Remove(LoadHandle);
			Saves->OnNewGame.Remove(NewGameHandle);
			Saves->OnBeforeLoad.Remove(BeforeLoadHandle);
			Saves->OnBeforeSave.Remove(SaveHandle);
			Saves->UnregisterSaveObject(TEXT("Instruments"));
		}
	}
	Super::Deinitialize();
}

void ULyudInstruments::LoadTunes()
{
	if (bLoaded)
	{
		return;
	}
	bLoaded = true;
	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Music/tunes.txt");
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogLyudInstr, Warning, TEXT("Instruments: no %s"), *Path);
		return;
	}
	std::vector<std::string> Errors;
	const std::vector<LyudTunes::FTune> Parsed = LyudTunes::Parse(std::string(TCHAR_TO_UTF8(*Text)), Errors);
	for (const std::string& E : Errors)
	{
		UE_LOG(LogLyudInstr, Warning, TEXT("Instruments: tunes.txt: %s"), *LyudStr::Str(E));
	}
	Book->Tunes.Reset();
	Book->Tunes.Reserve((int32)Parsed.size());
	for (const LyudTunes::FTune& T : Parsed)
	{
		Book->Tunes.Add(T);
	}
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: %d tunes"), Book->Tunes.Num());
}

int32 ULyudInstruments::NumTunes() const { return Book->Tunes.Num(); }

FString ULyudInstruments::TuneId(int32 Index) const
{
	return Book->Tunes.IsValidIndex(Index) ? LyudStr::Str(Book->Tunes[Index].Id) : FString();
}

int32 ULyudInstruments::FindTune(const FString& Id) const
{
	const std::string Want(TCHAR_TO_UTF8(*Id));
	return Book->Tunes.IndexOfByPredicate([&Want](const LyudTunes::FTune& T) { return T.Id == Want; });
}

void ULyudInstruments::PutAwayNow()
{
	Close();
	LookT = 1.f;
}

void ULyudInstruments::StartOver()
{
	PutAwayNow();
	Learned.Reset();
	Played.Reset();
	Best.Reset();
	AfterLoad();
}

void ULyudInstruments::AfterLoad()
{
	// the tunes everybody knows are always his; a tune taken out of tunes.txt is forgotten
	for (const LyudTunes::FTune& T : Book->Tunes)
	{
		if (T.bStart)
		{
			Learned.AddUnique(LyudStr::Str(T.Id));
		}
	}
	if (Book->Tunes.Num() > 0)
	{
		Learned.RemoveAll([this](const FString& Id) { return FindTune(Id) == INDEX_NONE; });
	}
	// a game saved before the bests were kept: a tune he played to a star has at least that one
	for (const TPair<FString, int32>& P : Played)
	{
		if (P.Value > 0 && !Best.Contains(P.Key))
		{
			Best.Add(P.Key, 1);
		}
	}
	RefreshKnown();
}

bool ULyudInstruments::Learn(const FString& Id)
{
	if (FindTune(Id) == INDEX_NONE || Learned.Contains(Id))
	{
		return false;
	}
	Learned.Add(Id);
	RefreshKnown();
	ULyudQuests::Notify(this, TEXT("learn_tune"), Id);
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: learned %s (%d of %d)"), *Id, Learned.Num(), Book->Tunes.Num());
	return true;
}

// ------------------------------------------------------------------------------------------------------------------ the screen

bool ULyudInstruments::Open(bool bGuitar)
{
	UWorld* World = GetWorld();
	const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(World);
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || IsOpen() || (GameScreen && GameScreen->IsOpen()) || (UI && UI->IsOpen()))
	{
		return false;
	}
	const ULyudInventory* Inv = ULyudInventory::Get(World);
	if (bGuitar && (!Inv || Inv->Count(GuitarItem) <= 0))
	{
		return false;
	}
	// the guitar takes both hands: not on a bicycle's bars, a ladder's rungs or swimming (seated anywhere it plays)
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)); bGuitar && Hero && Hero->IsHandTaken())
	{
		return false;
	}
	bGuitarNow = bGuitar;
	Synth->SetInstrument(bGuitar ? LyudInstr::EInstrument::Guitar : LyudInstr::EInstrument::Piano);
	Synth->SetSustain(false);
	Base = 60;
	Down.Reset();
	// (a sheet's opening phrase still sounding lets go: its lengths are not looked at once this has reset them)
	for (const TPair<double, int32>& Off : NoteOffs)
	{
		Synth->NoteOff(Off.Value);
	}
	NoteOffs.Reset();
	bList = false;
	Cursor = 0;
	HitShown = 0;
	DoneStars = -1;
	DoneTune.Reset();
	DoneIx = -1;
	PlayingFor = 0.f;
	PeopleTimer = 0.f;
	SingLines = SingNext = 0;
	FVector Fire;
	bByFire = bGuitar && FindBonfire(Fire);

	// the view goes down to the hands (the guitar across him, the keys): eased, and back to where it was as he stops
	if (const APlayerController* LookPC = World->GetFirstPlayerController())
	{
		PitchBefore = FRotator::NormalizeAxis(LookPC->GetControlRotation().Pitch);
		EaseLook(bGuitar ? -42.f : -34.f);
	}
	bHandsGuitar = bGuitar;
	StrumAge = KeyAge[0] = KeyAge[1] = 10.f;
	HandAlong[0] = HandAlong[1] = HandAlongTo[0] = HandAlongTo[1] = 0.f;
	Screen = SNew(SLyudInstrument).Owner(this);
	WordsLang = LyudText::Language();
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), 66);
	OpenedFrame = GFrameCounter;
	Lock(true);
	if (ULyudInventoryUI* MutableUI = ULyudInventoryUI::Get(World))
	{
		MutableUI->SetExternalScreen(this);
	}
	EnsureVoice();
	if (bGuitar)
	{
		// taken up, the open strings brush against his sleeve: a faint ring from the low ones (it came up in silence)
		const double Now = MusicClock();
		int32 Delay = LyudInstrImpl::Rate / 6;
		for (const int32 OpenString : { 40, 45, 50 })
		{
			Synth->NoteOn(OpenString, 0.12f, Delay);
			NoteOffs.Add(TPair<double, int32>(Now + 1.4, OpenString));
			Delay += LyudInstrImpl::Rate / 40;
		}
	}
	else
	{
		// the piano's fallboard lifted off the keys (the act's own chord has no sound yet: it opened in silence)
		FallboardKnock(0.2f);
	}
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: %s open%s, %d tunes known"), bGuitar ? TEXT("guitar") : TEXT("piano"),
		bByFire ? TEXT(" by a bonfire") : TEXT(""), Learned.Num());
	return true;
}

void ULyudInstruments::Close()
{
	if (!Screen.IsValid())
	{
		return;
	}
	StopTune();
	Synth->SetSustain(false);
	for (const int32 M : Down)
	{
		Synth->NoteOff(M);
	}
	Down.Reset();
	// a tune's held notes and chords let go now (their times are only read while open: else they ring on for a minute)
	for (const TPair<double, int32>& Off : NoteOffs)
	{
		Synth->NoteOff(Off.Value);
	}
	NoteOffs.Reset();
	if (bGuitarNow)
	{
		// put down, the strings brush his sleeve again: fainter than taking it up, ringing out on their own
		int32 Delay = LyudInstrImpl::Rate / 8;
		for (const int32 OpenString : { 50, 45, 40 })
		{
			Synth->NoteOn(OpenString, 0.08f, Delay);
			Delay += LyudInstrImpl::Rate / 35;
		}
	}
	else
	{
		// the fallboard let down over the keys
		FallboardKnock(0.16f);
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
		}
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
		{
			UI->SetExternalScreen(nullptr);
		}
	}
	Screen.Reset();
	bList = false;
	Lock(false);
	EaseLook(PitchBefore);
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: closed"));
}

void ULyudInstruments::FallboardKnock(float Volume)
{
	ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (Scape && Pawn)
	{
		// a soft knock of wood a little before him and below the eyes, where the keys are
		Scape->PlayEffect(TEXT("sail_bump_wood"), Pawn->GetPawnViewLocation() + Pawn->GetActorForwardVector() * 40.f - FVector(0.f, 0.f, 45.f), Volume);
	}
}

void ULyudInstruments::Lock(bool bLock)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || bLocked == bLock)
	{
		return;
	}
	bLocked = bLock;
	PC->SetIgnoreLookInput(bLock);
	PC->SetIgnoreMoveInput(bLock);
	PC->bShowMouseCursor = false;
	if (bLock)
	{
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(true).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}

bool ULyudInstruments::IsKeyDown(int32 Midi) const { return Down.Contains(Midi); }
bool ULyudInstruments::IsSustain() const { return Synth && Synth->IsSustain(); }
const LyudTunes::FRhythm* ULyudInstruments::Rhythm() const { return GameTune >= 0 ? Game.Get() : nullptr; }

double ULyudInstruments::MusicClock() const
{
	// the game's clock: it stands still under the pause menu (which pauses the world, and with it this tick and the
	// voice) and a long hitch counts for at most a frame's limit, so notes are not judged missed while nobody could play
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool ULyudInstruments::CanPlay(int32 Index) const
{
	if (!Book->Tunes.IsValidIndex(Index) || !KnownIx.IsValidIndex(Index) || !KnownIx[Index])
	{
		return false;
	}
	const LyudTunes::FTune& T = Book->Tunes[Index];
	return bGuitarNow ? T.bGuitar : T.bPiano;
}

void ULyudInstruments::PlayableTunes(TArray<int32>& Out) const
{
	Out.Reset();
	for (int32 I = 0; I < Book->Tunes.Num(); ++I)
	{
		if (CanPlay(I))
		{
			Out.Add(I);
		}
	}
}

void ULyudInstruments::RefreshKnown()
{
	KnownIx.SetNum(Book->Tunes.Num());
	BestIx.SetNum(Book->Tunes.Num());
	for (int32 I = 0; I < Book->Tunes.Num(); ++I)
	{
		const FString Id = LyudStr::Str(Book->Tunes[I].Id);
		KnownIx[I] = Learned.Contains(Id);
		BestIx[I] = FMath::Clamp(Best.FindRef(Id), 0, 3);
	}
}

// ---------------------------------------------------------------------------------------------------------------- the tick

void ULyudInstruments::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	Pump(DeltaTime);
	HoldHands(DeltaTime);
	if (!IsOpen())
	{
		// (a sheet's opening phrase plays with the keyboard shut: its notes let go at their lengths here)
		if (NoteOffs.Num() > 0)
		{
			ReleaseDue(MusicClock());
		}
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	if (!PC)
	{
		return;
	}
	if (Menu && Menu->IsOpen())
	{
		// the menu is over us without the world paused (its keys are not ours): the tune stops
		StopTune();
		return;
	}
	const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(World);
	const ULyudInventory* Inv = ULyudInventory::Get(World);
	if ((GameScreen && GameScreen->IsOpen()) || (bGuitarNow && Inv && Inv->Count(GuitarItem) <= 0))
	{
		Close();
		return;
	}
	if (WordsLang != LyudText::Language() && Screen.IsValid())
	{
		WordsLang = LyudText::Language();
		Screen->SetWords();
	}
	if (OpenedFrame != GFrameCounter)
	{
		Keys();
	}
	if (!IsOpen())
	{
		return;
	}
	const double Now = MusicClock();
	TickGame(Now);
	ReleaseDue(Now);
	TickPeople(DeltaTime);
}

void ULyudInstruments::EnsureVoice()
{
	// the sound: one procedural voice, rendered a little ahead of the device as he plays
	if (!Wave)
	{
		Wave = NewObject<USoundWaveProcedural>(this);
		Wave->SetSampleRate(LyudInstrImpl::Rate);
		Wave->NumChannels = 1;
		Wave->Duration = INDEFINITELY_LOOPING_DURATION;
		Wave->SoundGroup = SOUNDGROUP_Music;
		Wave->bLooping = false;
		Wave->bCanProcessAsync = true;
	}
	if (!Voice)
	{
		Voice = UGameplayStatics::CreateSound2D(this, Wave, 1.f, 1.f, 0.f, nullptr, false, false);
	}
	if (Voice)
	{
		const ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
		VoiceLevel = Scape ? FMath::Clamp(Scape->MasterVolume, 0.f, 1.f) : 1.f;
		Voice->SetVolumeMultiplier(VoiceLevel);
		if (!Voice->IsPlaying())
		{
			Wave->ResetAudio();
			Voice->Play();
		}
	}
}

void ULyudInstruments::PreviewTune(int32 Index)
{
	// the sheet music read: the opening of the tune he has just picked out, softly on a piano, in his head (the music stands'
	// and the pianos' act sound piano_chord has no asset: the sheet was learned in silence). Not over an instrument open.
	if (IsOpen() || !Book->Tunes.IsValidIndex(Index))
	{
		return;
	}
	const LyudTunes::FTune& T = Book->Tunes[Index];
	Synth->SetInstrument(LyudInstr::EInstrument::Piano);
	Synth->SetSustain(false);
	EnsureVoice();
	const double Now = MusicClock();
	const double Spb = T.SecondsPerBeat();
	double First = -1.0;
	int32 NotesIn = 0;
	for (const LyudTunes::FNote& N : T.Notes)
	{
		if (N.Midi.empty())
		{
			continue;
		}
		if (First < 0.0)
		{
			First = N.Beat;
		}
		// the first bar or so: at most six notes, none later than three seconds in
		const double At = 0.35 + (N.Beat - First) * Spb;
		if (NotesIn >= 6 || At > 3.2)
		{
			break;
		}
		for (const int M : N.Midi)
		{
			Synth->NoteOn(M, 0.34f, (int32)(At * LyudInstrImpl::Rate));
			NoteOffs.Add(TPair<double, int32>(Now + At + N.Len * Spb * 0.95, M));
		}
		++NotesIn;
	}
}

void ULyudInstruments::ReleaseDue(double Now)
{
	// the held notes of a tune let go at their lengths
	for (int32 I = NoteOffs.Num() - 1; I >= 0; --I)
	{
		if (NoteOffs[I].Key <= Now)
		{
			if (!Down.Contains(NoteOffs[I].Value))
			{
				Synth->NoteOff(NoteOffs[I].Value);
			}
			NoteOffs.RemoveAtSwap(I, EAllowShrinking::No);
		}
	}
}

void ULyudInstruments::Pump(float DeltaTime)
{
	if (!Wave || !Voice || !Voice->IsPlaying())
	{
		return;
	}
	// closed and quiet: the voice stops until the next time he plays
	if (!IsOpen() && Synth->ActiveVoices() == 0)
	{
		Voice->Stop();
		return;
	}
	// the menu's volume slider can be moved over an open instrument: the voice follows it, not only the level it was opened at
	const ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
	const float Level = Scape ? FMath::Clamp(Scape->MasterVolume, 0.f, 1.f) : 1.f;
	if (Level != VoiceLevel)
	{
		VoiceLevel = Level;
		Voice->SetVolumeMultiplier(Level);
	}
	const int32 Have = Wave->GetAvailableAudioByteCount() / (int32)sizeof(int16);
	const int32 Want = (int32)(LyudInstrImpl::Rate * LyudInstrImpl::AheadSeconds) - Have;
	if (Want <= 0)
	{
		return;
	}
	const int32 N = FMath::Min(Want + (int32)(DeltaTime * LyudInstrImpl::Rate), LyudInstrImpl::MaxBlock);
	Mix.SetNumUninitialized(N, EAllowShrinking::No);
	Pcm.SetNumUninitialized(N, EAllowShrinking::No);
	Synth->Render(Mix.GetData(), N);
	for (int32 I = 0; I < N; ++I)
	{
		Pcm[I] = (int16)FMath::Clamp(Mix[I] * 32000.f, -32767.f, 32767.f);
	}
	Wave->QueueAudio((const uint8*)Pcm.GetData(), N * (int32)sizeof(int16));
}

void ULyudInstruments::Keys()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	auto Pressed = [PC](const FKey& K) { return PC->WasInputKeyJustPressed(K); };
	if (LyudLeave::Pressed(PC) || Pressed(EKeys::Tab))
	{
		if (bList)
		{
			bList = false;
		}
		else if (GameTune >= 0)
		{
			StopTune();
		}
		else
		{
			Close();
		}
		return;
	}
	// the sustain pedal (the guitar's strings ring by themselves)
	const bool bPedal = !bGuitarNow && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
	if (bPedal != Synth->IsSustain())
	{
		Synth->SetSustain(bPedal);
	}

	// the list of tunes he knows
	if (bList)
	{
		TArray<int32>& List = ListBuf;
		PlayableTunes(List);
		if (List.Num() == 0)
		{
			bList = !Pressed(EKeys::Q);
			return;
		}
		Cursor = FMath::Clamp(Cursor, 0, List.Num() - 1);
		if (Pressed(EKeys::W) || Pressed(EKeys::Up))
		{
			Cursor = (Cursor + List.Num() - 1) % List.Num();
		}
		else if (Pressed(EKeys::S) || Pressed(EKeys::Down))
		{
			Cursor = (Cursor + 1) % List.Num();
		}
		int32 Pick = INDEX_NONE;
		for (int32 I = 0; I < 9 && I < List.Num(); ++I)
		{
			if (Pressed(LyudInstrImpl::Digit(I)))
			{
				Pick = I;
			}
		}
		if (Pressed(EKeys::E) || Pressed(EKeys::SpaceBar) || Pressed(EKeys::Enter))
		{
			Pick = Cursor;
		}
		if (Pick != INDEX_NONE)
		{
			bList = false;
			StartTune(TuneId(List[Pick]));
		}
		else if (Pressed(EKeys::Q))
		{
			bList = false;
		}
		return;
	}
	if (Pressed(EKeys::Q))
	{
		StopTune();
		for (const int32 M : Down)
		{
			Synth->NoteOff(M);
		}
		Down.Reset();
		bList = true;
		return;
	}

	// a tune: E or Space plays its next note when it comes to the line
	if (GameTune >= 0)
	{
		if (!bAutoPlay && (Pressed(EKeys::E) || Pressed(EKeys::SpaceBar)))
		{
			Strike(MusicClock());
		}
		return;
	}

	// free play
	const int32 WasBase = Base;
	if (Pressed(EKeys::Z))
	{
		Base = FMath::Max(36, Base - 12);
	}
	else if (Pressed(EKeys::X))
	{
		Base = FMath::Min(72, Base + 12);
	}
	if (Base != WasBase)
	{
		// the keys held in the old octave are let go: below they are looked for in the new one only, and would ring
		// (and stay pressed on the keyboard) until he came back to that octave
		for (const int32 M : Down)
		{
			Synth->NoteOff(M);
		}
		Down.Reset();
	}
	for (const LyudInstrImpl::FKeyNote& K : LyudInstrImpl::KeyNotes())
	{
		const int32 Midi = Base + K.Semi;
		if (Pressed(K.Key))
		{
			FreeKey(Midi, true);
		}
		else if (Down.Contains(Midi) && !PC->IsInputKeyDown(K.Key))
		{
			FreeKey(Midi, false);
		}
	}
	if (bGuitarNow)
	{
		// 1-8: the chords a boy by a fire knows, strummed down from the low string
		for (int32 I = 0; I < 8; ++I)
		{
			if (Pressed(LyudInstrImpl::Digit(I)))
			{
				const std::vector<int> Notes = LyudTunes::ChordNotes(LyudTunes::FreeChord(I));
				Struck(Notes.empty() ? 52 : Notes.front());
				int32 Delay = 0;
				for (const int M : Notes)
				{
					Synth->NoteOn(M, 0.7f, Delay);
					Delay += LyudInstrImpl::Rate / 70;
				}
				PlayingFor = FMath::Max(PlayingFor, 0.01f);
			}
		}
	}
}

void ULyudInstruments::FreeKey(int32 Midi, bool bPressed)
{
	if (bPressed)
	{
		Synth->NoteOn(Midi, 0.72f);
		Struck(Midi);
		Down.Add(Midi);
		PlayingFor = FMath::Max(PlayingFor, 0.01f);
	}
	else
	{
		Synth->NoteOff(Midi);
		Down.Remove(Midi);
	}
}

// ------------------------------------------------------------------------------------------------------------------ the hands

void ULyudInstruments::Struck(int32 Midi, int32 Hand)
{
	if (bHandsGuitar)
	{
		// the strumming hand sweeps the strings; the fretting hand goes up or down the neck to the note's place
		StrumAge = 0.f;
		HandAlongTo[0] = 4.f * float(((Midi % 12) + 12) % 12 % 5);
		return;
	}
	const int32 Side = Hand >= 0 ? FMath::Min(Hand, 1) : (Midi < 60 ? 0 : 1);
	KeyAge[Side] = 0.f;
	// a semitone is about 1.2 cm of keyboard; each hand round its own octave, never across the other
	HandAlongTo[Side] = FMath::Clamp(float(Midi - (Side ? 67 : 53)) * 1.2f, Side ? -8.f : -20.f, Side ? 20.f : 8.f);
}

void ULyudInstruments::EaseLook(float ToPitch)
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	LookFrom = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
	LookTo = FMath::Clamp(ToPitch, -80.f, 80.f);
	LookEased = LookFrom;
	LookT = 0.f;
}

void ULyudInstruments::HoldHands(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	// the view's pitch: what the ease adds since last frame goes onto the look, so the mouse (after closing) keeps its own
	if (LookT < 1.f && PC)
	{
		LookT = FMath::Min(1.f, LookT + DeltaTime / 0.55f);
		const float Now = FMath::Lerp(LookFrom, LookTo, LyudMath::Ease(LookT));
		FRotator R = PC->GetControlRotation();
		R.Pitch = FRotator::NormalizeAxis(R.Pitch) + (Now - LookEased);
		PC->SetControlRotation(R);
		LookEased = Now;
	}
	const bool bWant = IsOpen() && Hero != nullptr;
	HandsUp = FMath::FInterpConstantTo(HandsUp, bWant ? 1.f : 0.f, DeltaTime, bWant ? 2.6f : 3.2f);
	if (HandsUp <= 0.f || !Hero)
	{
		if (Hands.IsValid())
		{
			Hands->Release(World, this);
		}
		return;
	}
	if (!Hands.IsValid())
	{
		// what the fingers stop on (blender/humans/props.py guitar(), cm): the neck with its fingerboard, which the fretting
		// hand's fingers come round onto (they closed by their curl alone, through the neck), and the soundboard over the
		// two bouts, which the strumming fingers brush and do not go into. The keys are not held (bShowProp off).
		FReachShape Guitar;
		FReachPrim Neck;
		Neck.Kind = FReachPrim::EKind::Box;
		Neck.Xf = FTransform(FVector(15.4f, 0.f, -0.9f));
		Neck.Extent = FVector(18.4f, 2.7f, 1.95f);
		Guitar.Prims.Add(Neck);
		FReachPrim Body;
		Body.Kind = FReachPrim::EKind::Box;
		Body.Xf = FTransform(FVector(-27.6f, 0.f, -4.6f));
		Body.Extent = FVector(27.4f, 15.f, 4.8f);
		Guitar.Prims.Add(Body);
		Hands = MakePimpl<FLyudHeldProp>(TEXT("/Game/Characters/Humans/Props/SM_Prop_guitar.SM_Prop_guitar"), Guitar);
	}
	StrumAge += DeltaTime;
	KeyAge[0] += DeltaTime;
	KeyAge[1] += DeltaTime;
	for (int32 I = 0; I < 2; ++I)
	{
		HandAlong[I] = FMath::FInterpTo(HandAlong[I], HandAlongTo[I], DeltaTime, 14.f);
	}
	const float K = FMath::SmoothStep(0.f, 1.f, HandsUp);
	FLyudHeldPropPose Pose;
	Pose.Right.BlendTime = Pose.Left.BlendTime = 0.3f;
	if (bHandsGuitar)
	{
		// the guitar across the belly (SM_Prop_guitar: the neck +X from the body to the head, the soundboard +Z, the
		// strings across +Y, which is down as it is held), the neck up to his left, the soundboard tipped up to his eyes;
		// it comes up from his side
		const FQuat Q = FRotationMatrix::MakeFromXZ(FVector(0.3f, -1.f, 0.42f), FVector(0.8f, 0.05f, 0.6f)).ToQuat();
		const FVector Hole = FMath::Lerp(FVector(16.f, 16.f, -72.f), FVector(28.f, 7.f, -45.f), K);
		Pose.Prop = FTransform(Q, Hole - Q.RotateVector(FVector(-21.f, 0.f, 0.f)));
		const FVector Neck = Pose.Prop.GetUnitAxis(EAxis::X), Across = Pose.Prop.GetUnitAxis(EAxis::Y), Board = Pose.Prop.GetUnitAxis(EAxis::Z);
		// the strum: down across the strings in a tenth of a second, back up over the next three
		const float Sweep = StrumAge < 0.1f ? LyudMath::Ease(StrumAge / 0.1f) : 1.f - LyudMath::Ease((StrumAge - 0.1f) / 0.3f);
		Pose.Right.Pos = Pose.Prop.TransformPosition(FVector(-19.f, FMath::Lerp(-4.5f, 4.5f, Sweep), 5.f - 1.5f * Sweep));
		FLyudHeldProp::Square(Pose.Right, Across * 0.8f - Board * 0.3f + Neck * 0.2f, -Board);
		Pose.Right.Curl = 0.55f;
		// the fretting hand under the neck, its fingers round onto the fingerboard, sliding to the note's fret
		Pose.Left.Pos = Pose.Prop.TransformPosition(FVector(17.f + HandAlong[0], 4.5f, -1.f));
		FLyudHeldProp::Square(Pose.Left, Board * 0.8f - Across * 0.2f, -Across);
		Pose.Left.Curl = 0.7f;
	}
	else
	{
		// both hands over the keys, the palms down, the fingers bent onto them, each going to its note and dipping as it strikes
		Pose.bShowProp = false;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float S = Side ? 1.f : -1.f;
			const float Age = KeyAge[Side];
			const float Dip = Age < 0.06f ? Age / 0.06f : FMath::Max(0.f, 1.f - (Age - 0.06f) / 0.16f);
			FHeroHoldPose& Hd = Side ? Pose.Right : Pose.Left;
			Hd.Pos = FMath::Lerp(FVector(24.f, S * 16.f, -64.f), FVector(42.f, S * 13.f + HandAlong[Side], -40.f - 1.3f * Dip), K);
			FLyudHeldProp::Square(Hd, FVector(1.f, -S * 0.12f, -0.45f), FVector(0.f, 0.f, -1.f));
			Hd.Curl = 0.35f + 0.1f * Dip;
		}
	}
	Hands->Hold(Hero, Pose, this, EHeroHoldPriority::Grip);
}

// ------------------------------------------------------------------------------------------------------------ the rhythm game

void ULyudInstruments::Strike(double Now)
{
	LyudTunes::EHit Hit = LyudTunes::EHit::None;
	const int32 Note = Game->Press(Now, Hit);
	HitShown = Hit == LyudTunes::EHit::Perfect ? 1 : (Hit == LyudTunes::EHit::Good ? 2 : 3);
	HitAt = Now;
	if (Note < 0)
	{
		return;
	}
	const LyudTunes::FTune& T = Book->Tunes[GameTune];
	const LyudTunes::FNote& N = T.Notes[(size_t)Note];
	const float Vel = Hit == LyudTunes::EHit::Perfect ? 0.8f : 0.65f;
	if (!N.Midi.empty())
	{
		Struck(N.Midi.front());
	}
	int32 Delay = 0;
	for (const int M : N.Midi)
	{
		Synth->NoteOn(M, Vel, Delay);
		NoteOffs.Add(TPair<double, int32>(Now + N.Len * T.SecondsPerBeat() * 0.95, M));
		// a guitar's chord in the melody is strummed, a piano's struck at once
		Delay += bGuitarNow ? LyudInstrImpl::Rate / 90 : 0;
	}
}

bool ULyudInstruments::StartTune(const FString& Id, bool bAuto)
{
	const int32 Ix = FindTune(Id);
	if (!IsOpen() || Ix == INDEX_NONE || !Learned.Contains(Id))
	{
		return false;
	}
	const LyudTunes::FTune& T = Book->Tunes[Ix];
	if (!(bGuitarNow ? T.bGuitar : T.bPiano))
	{
		return false;
	}
	for (const int32 M : Down)
	{
		Synth->NoteOff(M);
	}
	Down.Reset();
	NoteOffs.Reset();
	GameTune = Ix;
	NextChord = 0;
	bAutoPlay = bAuto;
	DoneStars = -1;
	DoneTune.Reset();
	DoneIx = -1;
	HitShown = 0;
	// the bonfire's song for it: its lines are counted once here (the words the town talk has for them), sung in order
	SingNext = 0;
	SingLines = 0;
	if (T.bSing && bGuitarNow)
	{
		for (int32 L = 1; L <= 12; ++L)
		{
			const FString Key = FString::Printf(TEXT("line.town.sing_%s.%d"), *Id, L);
			const FString Words = LyudText::Get(Key).ToString();
			if (Words.IsEmpty() || Words == Key)
			{
				break;
			}
			SingLines = L;
		}
	}
	Game->Start(Book->Tunes[Ix], MusicClock());
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: playing %s (%d notes, %.0f bpm)"), *Id, T.NumPlayed(), T.Bpm);
	return true;
}

void ULyudInstruments::StopTune()
{
	if (GameTune < 0)
	{
		return;
	}
	GameTune = -1;
	NextChord = 0;
	*Game = LyudTunes::FRhythm();
}

void ULyudInstruments::TickGame(double Now)
{
	if (GameTune < 0)
	{
		return;
	}
	const LyudTunes::FTune& T = Book->Tunes[GameTune];
	// the auto player strikes each note as it comes to the line
	while (bAutoPlay && GameTune >= 0 && Game->Next < (int32)T.Notes.size() && Game->TimeOf(Game->Next) <= Now)
	{
		Strike(Now);
	}
	if (Game->Update(Now) > 0)
	{
		HitShown = 3;
		HitAt = Now;
	}
	// the accompaniment: the guitar strums the tune's chords, the piano's left hand holds them softly an octave up
	const double Spb = T.SecondsPerBeat();
	while (NextChord < (int32)T.Chords.size() && Game->T0 + T.Chords[(size_t)NextChord].Beat * Spb <= Now)
	{
		const LyudTunes::FChord& C = T.Chords[(size_t)NextChord++];
		if (C.Name == "r")
		{
			continue;
		}
		const std::vector<int> Notes = LyudTunes::ChordNotes(C.Name);
		if (!Notes.empty())
		{
			// the guitar's chord is a strum; the piano's is the left hand's
			Struck(Notes.front(), bGuitarNow ? -1 : 0);
		}
		int32 Delay = 0;
		for (const int M : Notes)
		{
			if (bGuitarNow)
			{
				Synth->NoteOn(M, 0.42f, Delay);
				Delay += LyudInstrImpl::Rate / 80;
			}
			else if (M >= 43)
			{
				// the guitar's voicing without its lowest strings: a soft chord under the melody
				Synth->NoteOn(M, 0.26f);
				NoteOffs.Add(TPair<double, int32>(Now + C.Len * Spb * 0.92, M));
			}
		}
	}
	PlayingFor = FMath::Max(PlayingFor, 0.01f);
	// by a bonfire the circle sings the tune's words with him: line by line in their order, each when its share of the tune
	// comes (they were picked at random from the set, every 4.5 s whatever the tune: the third line before the first)
	// (the lines due are counted on away from a fire too, so one found mid-tune joins at the line it has come to)
	if (SingNext < SingLines)
	{
		const int32 Due = LyudTunes::SungLinesDue(Game->BeatAt(Now), T.Beats, SingLines);
		if (Due > SingNext)
		{
			SingNext = Due;
			if (bByFire)
			{
				Sing(Due - 1);
			}
		}
	}
	if (Game->bDone)
	{
		FinishTune();
	}
}

void ULyudInstruments::FinishTune()
{
	if (GameTune < 0)
	{
		return;
	}
	const FString Id = TuneId(GameTune);
	const int32 Stars = Game->Stars();
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: %s done: %d perfect, %d good, %d missed, %d stray, score %.2f, %d stars"), *Id,
		Game->Perfect, Game->Good, Game->Miss, Game->Stray, Game->Score(), Stars);
	DoneStars = Stars;
	DoneTune = Id;
	DoneIx = GameTune;
	StopTune();
	const FText Title = LyudText::Get(TEXT("music.tune.") + Id);
	// his best for it is kept (the list shows it); a go better than an earlier one with a star says so
	const int32 WasBest = Best.FindRef(Id);
	if (ULyudGameScreen* GS = ULyudGameScreen::Get(this))
	{
		GS->Toast(LyudText::Get(Stars > 0 ? (WasBest > 0 && Stars > WasBest ? TEXT("music.toast.best") : TEXT("music.toast.played"))
			: TEXT("music.toast.stumbled"), { FStringFormatArg(Title.ToString()), FStringFormatArg(Stars) }));
	}
	if (Stars > WasBest)
	{
		Best.Add(Id, Stars);
		RefreshKnown();
	}
	if (Stars > 0)
	{
		Played.FindOrAdd(Id)++;
		ULyudQuests::Notify(this, TEXT("play_tune"), Id);
		if (bGuitarNow && bByFire)
		{
			ULyudQuests::Notify(this, TEXT("play_tune"), TEXT("bonfire"));
		}
	}
	Applause(Stars);
}

// ---------------------------------------------------------------------------------------------------------- the people round him

bool ULyudInstruments::FindBonfire(FVector& Out) const
{
	UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Pawn)
	{
		return false;
	}
	const FVector At = Pawn->GetActorLocation();
	constexpr double BonfireFindReach = 900.0;
	double BestD2 = BonfireFindReach * BonfireFindReach;
	bool bFound = false;
	for (TActorIterator<ALyudBonfire> It(World); It; ++It)
	{
		const double D = FVector::DistSquared(It->GetActorLocation(), At);
		if (D < BestD2)
		{
			BestD2 = D;
			Out = It->GetActorLocation();
			bFound = true;
		}
	}
	for (TActorIterator<ALyudCampfire> It(World); It; ++It)
	{
		const double D = FVector::DistSquared(It->GetActorLocation(), At);
		if (It->IsLit() && D < BestD2)
		{
			BestD2 = D;
			Out = It->GetActorLocation();
			bFound = true;
		}
	}
	return bFound;
}

void ULyudInstruments::TickPeople(float DeltaTime)
{
	// he is playing while notes sound; a minute's silence and the listeners go back to their own business
	if (Synth->ActiveVoices() > 0 || GameTune >= 0)
	{
		PlayingFor += DeltaTime;
	}
	else
	{
		PlayingFor = FMath::Max(0.f, PlayingFor - DeltaTime * 2.f);
	}
	if ((PeopleTimer -= DeltaTime) > 0.f)
	{
		return;
	}
	PeopleTimer = 1.5f;
	FVector Fire;
	bByFire = bGuitarNow && FindBonfire(Fire);
	if (PlayingFor < 2.f)
	{
		return;  // a note or two is no music yet
	}
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Life || !Pawn)
	{
		return;
	}
	const FVector At = Pawn->GetActorLocation();
	const double Reach = bByFire ? 1100.0 : 1000.0;
	int32 Noticer = INDEX_NONE;
	const int32 N = Life->NumPeople();
	for (int32 Id = 0; Id < N; ++Id)
	{
		int32 Activity = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector Where;
		// (asleep, or out of sight indoors: they hear nothing, sway to nothing and say nothing of it)
		if (!Life->GetActivityState(Id, Activity, bDoing, Pose, Where) || Pose == EPersonPose::Sleep || Pose == EPersonPose::Hidden
			|| FVector::DistSquared(Where, At) > Reach * Reach || FMath::Abs(Where.Z - At.Z) > 300.0)
		{
			continue;
		}
		// the ones standing sway a little to it (the warm more readily); somebody may say a word about it
		if (Pose == EPersonPose::Stand && FMath::FRand() < 0.25f + 0.5f * Life->GetTrait(Id, TEXT("warmth")))
		{
			Life->ReactManner(Id, TEXT("sway"), 2.2f);
		}
		if (Noticer == INDEX_NONE || FMath::FRand() < 0.3f)
		{
			Noticer = Id;
		}
	}
	if (Noticer != INDEX_NONE)
	{
		Life->OnPersonEvent.Broadcast(Noticer, TEXT("hero_plays"), -1);
	}
}

void ULyudInstruments::Sing(int32 Line)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	FVector Fire;
	if (!Life || !Talk || GameTune < 0 || !FindBonfire(Fire))
	{
		return;
	}
	// the line itself (town talk's set hero_sing_<tune>, line.town.sing_<tune>.<n>), one voice of the circle at a time
	const FString LineKey = FString::Printf(TEXT("town.sing_%s.%d"), *TuneId(GameTune), Line + 1);
	TArray<int32, TInlineAllocator<16>> Round;
	const int32 N = Life->NumPeople();
	for (int32 Id = 0; Id < N && Round.Num() < 16; ++Id)
	{
		int32 Activity = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector Where;
		if (Life->GetActivityState(Id, Activity, bDoing, Pose, Where) && Pose != EPersonPose::Sleep && Pose != EPersonPose::Hidden
			&& FVector::DistSquared(Where, Fire) < 1200.0 * 1200.0)
		{
			Round.Add(Id);
		}
	}
	for (int32 Tries = 0; Tries < 3 && Round.Num() > 0; ++Tries)
	{
		const int32 Id = Round[FMath::RandRange(0, Round.Num() - 1)];
		FPersonInfo Info;
		AActor* Actor = Life->GetPerson(Id, Info) ? Info.Actor.Get() : nullptr;
		if (IsValid(Actor) && !Actor->IsHidden() && Talk->SayLine(Actor, LineKey, Id))
		{
			Life->ReactManner(Id, TEXT("sway"), 3.f);
			return;
		}
	}
}

void ULyudInstruments::Applause(int32 Stars)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Life || !Pawn || Stars <= 0)
	{
		return;
	}
	const FVector At = Pawn->GetActorLocation();
	int32 Clappers = 0;
	int32 First = INDEX_NONE;
	FVector ClapSum = FVector::ZeroVector;
	const int32 N = Life->NumPeople();
	for (int32 Id = 0; Id < N; ++Id)
	{
		int32 Activity = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector Where;
		if (!Life->GetActivityState(Id, Activity, bDoing, Pose, Where) || Pose == EPersonPose::Sleep || Pose == EPersonPose::Hidden
			|| FVector::DistSquared(Where, At) > 1200.0 * 1200.0 || FMath::Abs(Where.Z - At.Z) > 300.0)
		{
			continue;
		}
		// three stars: everybody near claps; one: the kind ones
		if (FMath::FRand() < 0.35f * Stars + 0.3f * Life->GetTrait(Id, TEXT("warmth")) && Life->ReactManner(Id, TEXT("clap"), 1.5f + Stars))
		{
			++Clappers;
			ClapSum += Where;
			if (First == INDEX_NONE)
			{
				First = Id;
			}
		}
	}
	if (First != INDEX_NONE)
	{
		Life->OnPersonEvent.Broadcast(First, TEXT("hero_played"), -1);
	}
	if (Clappers > 0)
	{
		// the clapping is heard from where the clappers stand, louder the more of them (their hands moved in silence)
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			Scape->PlayEffect(TEXT("sail_prize_claps"), ClapSum / float(Clappers) + FVector(0.f, 0.f, 120.f), FMath::Min(0.25f + 0.1f * float(Clappers), 0.75f));
		}
	}
	UE_LOG(LogLyudInstr, Display, TEXT("Instruments: %d people clap"), Clappers);
}

// ------------------------------------------------------------------------------------------------------------------- the town

void ULyudInstruments::OnCityOpen(FName InScreen, int32)
{
	if (InScreen == TEXT("piano"))
	{
		Open(false);
	}
	else if (InScreen == TEXT("guitar"))
	{
		// his guitar in the corner of his room (docs/hero_room.md): played when he has one of his own; else the old one
		// there, two strings out of six, says where a good one is sold; with his hands full, that he must free them
		const ULyudInventory* Inv = ULyudInventory::Get(this);
		const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		const bool bHas = Inv && Inv->Count(GuitarItem) > 0;
		const bool bHandsFull = bHas && Hero && Hero->IsHandTaken();
		if (bHas && !bHandsFull)
		{
			Open(true);
		}
		else if (ULyudGameScreen* Toaster = ULyudGameScreen::Get(this))
		{
			Toaster->Toast(LyudText::Get(bHandsFull ? TEXT("city.myroom.guitar.hands") : TEXT("city.myroom.guitar.none")));
		}
	}
}

bool ULyudInstruments::OnCityAct(const FCityActInfo& Info, FText& Line)
{
	// sheet music on a music stand, a blackboard, a library shelf: the next tune there he doesn't know yet
	const std::string Act(TCHAR_TO_UTF8(*LyudInstrImpl::BareAct(Info.Act)));
	for (const LyudTunes::FTune& T : Book->Tunes)
	{
		if (std::find(T.Sheets.begin(), T.Sheets.end(), Act) == T.Sheets.end())
		{
			continue;
		}
		const FString Id = LyudStr::Str(T.Id);
		if (Learned.Contains(Id))
		{
			continue;
		}
		Learn(Id);
		PreviewTune(FindTune(Id));
		const FText Title = LyudText::Get(TEXT("music.tune.") + Id);
		Line = LyudText::Get(TEXT("music.sheet.learned"), { FStringFormatArg(Title.ToString()) });
		if (ULyudGameScreen* GS = ULyudGameScreen::Get(this))
		{
			GS->Toast(LyudText::Get(TEXT("music.toast.learned"), { FStringFormatArg(Title.ToString()) }));
		}
		return true;
	}
	return false;
}

// ---------------------------------------------------------------------------------------------- the console and developer mode

static FAutoConsoleCommandWithWorldAndArgs GInstrCmd(TEXT("lyud.Instr"),
	TEXT("lyud.Instr piano | guitar | close | learn <id|all> | play <id> | auto <id> | list: the hero's instruments (docs/instruments.md)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudInstruments* I = ULyudInstruments::Get(World);
		if (!I)
		{
			return;
		}
		const FString Cmd = Args.Num() > 0 ? Args[0].ToLower() : TEXT("list");
		const FString Arg = Args.Num() > 1 ? Args[1] : FString();
		if (Cmd == TEXT("piano") || Cmd == TEXT("guitar"))
		{
			const bool bGuitar = Cmd == TEXT("guitar");
			if (bGuitar)
			{
				if (ULyudInventory* Inv = ULyudInventory::Get(World); Inv && Inv->Count(ULyudInstruments::GuitarItem) <= 0)
				{
					Inv->Add(ULyudInstruments::GuitarItem);
				}
			}
			I->Close();
			UE_LOG(LogLyudInstr, Display, TEXT("Instruments: open %s: %s"), *Cmd, I->Open(bGuitar) ? TEXT("yes") : TEXT("no"));
		}
		else if (Cmd == TEXT("close"))
		{
			I->Close();
		}
		else if (Cmd == TEXT("learn"))
		{
			for (int32 T = 0; T < I->NumTunes(); ++T)
			{
				if (Arg == TEXT("all") || Arg == I->TuneId(T))
				{
					I->Learn(I->TuneId(T));
				}
			}
		}
		else if (Cmd == TEXT("play") || Cmd == TEXT("auto"))
		{
			// auto: every note struck on time by itself (a recording of a tune, the bench)
			UE_LOG(LogLyudInstr, Display, TEXT("Instruments: %s %s: %s"), *Cmd, *Arg, I->StartTune(Arg, Cmd == TEXT("auto")) ? TEXT("yes") : TEXT("no"));
		}
		else
		{
			for (int32 T = 0; T < I->NumTunes(); ++T)
			{
				const FString Id = I->TuneId(T);
				const int32* N = I->Played.Find(Id);
				UE_LOG(LogLyudInstr, Display, TEXT("  %-16s %s played %d, best %d"), *Id, I->Knows(Id) ? TEXT("known  ") : TEXT("unknown"), N ? *N : 0,
				I->Best.FindRef(Id));
			}
		}
	}));

static LyudDev::FAutoAction GDevInstrPiano(TEXT("instruments.piano"), TEXT("instruments"), TEXT("dev.action.instruments.piano"), [](UWorld* W)
{
	if (ULyudInstruments* I = ULyudInstruments::Get(W))
	{
		I->Close();
		I->Open(false);
	}
});

static LyudDev::FAutoAction GDevInstrGuitar(TEXT("instruments.guitar"), TEXT("instruments"), TEXT("dev.action.instruments.guitar"), [](UWorld* W)
{
	ULyudInstruments* I = ULyudInstruments::Get(W);
	ULyudInventory* Inv = ULyudInventory::Get(W);
	if (I && Inv)
	{
		if (Inv->Count(ULyudInstruments::GuitarItem) <= 0)
		{
			Inv->Add(ULyudInstruments::GuitarItem);
		}
		I->Close();
		I->Open(true);
	}
});

static LyudDev::FAutoAction GDevInstrLearn(TEXT("instruments.learn_all"), TEXT("instruments"), TEXT("dev.action.instruments.learn_all"), [](UWorld* W)
{
	if (ULyudInstruments* I = ULyudInstruments::Get(W))
	{
		for (int32 T = 0; T < I->NumTunes(); ++T)
		{
			I->Learn(I->TuneId(T));
		}
	}
});

static LyudDev::FAutoAction GDevHallPiano(TEXT("instruments.hall_piano"), TEXT("instruments"), TEXT("dev.action.instruments.hall_piano"), [](UWorld* W)
{
	// to the stage piano in the hall «Своды», then its keyboard
	if (ULyudCityThings* Things = ULyudCityThings::Get(W))
	{
		Things->GoToThing(TEXT("P-HALL/stage_piano"));
	}
	if (ULyudInstruments* I = ULyudInstruments::Get(W))
	{
		I->Close();
		I->Open(false);
	}
});

static LyudDev::FAutoAction GDevInstrAuto(TEXT("instruments.auto"), TEXT("instruments"), TEXT("dev.action.instruments.auto"), [](UWorld* W)
{
	// a tune played by itself on the piano here: to hear the synth, to record, to bench (lyud.Instr auto <id> for another)
	if (ULyudInstruments* I = ULyudInstruments::Get(W))
	{
		I->Learn(TEXT("korobeiniki"));
		if (!I->IsOpen())
		{
			I->Open(false);
		}
		I->StartTune(TEXT("korobeiniki"), true);
	}
});

#include "AtonComputer.h"
#include "UI/LyudQuests.h"

#include "AtonOS/AtonApps.h"
#include "AtonOS/SAtonDesktop.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HeroSeat.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "LyudText.h"

/** Screen centre in the seat's space: the screen is ~91 cm ahead of the chair and 114 cm up, the widget 3 mm in front of it. */
static const FVector ScreenFromSeat(91.1, 0.0, 114.0);
/** Seconds between repaints of the screen while it is not in use. */
static constexpr float IdleRedrawTime = 0.5f;

UAtonScreenComponent::UAtonScreenComponent()
{
	// The real mouse cursor and keyboard reach the widget through the game viewport.
	bReceiveHardwareInput = true;
	bWindowFocusable = true;
	SetWidgetSpace(EWidgetSpace::World);
	SetPivot(FVector2D(0.5f, 0.5f));
	SetBlendMode(EWidgetBlendMode::Opaque);
	SetTwoSided(false);
	SetCastShadow(false);
	SetTickWhenOffscreen(false);
}

AAtonComputer::AAtonComputer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	// The widget plane faces its +X, the same way as this actor.
	Screen = CreateDefaultSubobject<UAtonScreenComponent>(TEXT("Screen"));
	Screen->SetupAttachment(RootComponent);
	ApplyScreenSize();
}

void AAtonComputer::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyScreenSize();
}

void AAtonComputer::ApplyScreenSize()
{
	const FIntPoint Res(FMath::Max(Resolution.X, 64), FMath::Max(Resolution.Y, 64));
	Screen->SetDrawSize(FVector2D(Res));
	Screen->SetRelativeScale3D(FVector(ScreenWidth / Res.X));
	Screen->SetTintColorAndOpacity(FLinearColor(Brightness, Brightness, Brightness, 1.f));
}

void AAtonComputer::BeginPlay()
{
	Super::BeginPlay();
	ApplyScreenSize();

	if (!Seat && bUseSeat)
	{
		Seat = TActorIterator<AHeroSeat>(GetWorld()) ? *TActorIterator<AHeroSeat>(GetWorld()) : nullptr;
	}

#if UE_BUILD_SHIPPING
	// a developer's local build of Chosen (tools/chosen_local.sh) is never tried in a shipped game (docs/packaging.md F1)
	AtonApps::ChosenLocalURL.Reset();
#else
	AtonApps::ChosenLocalURL = ChosenLocalURL;
#endif
	AtonApps::ChosenURL = ChosenURL;

	MakeDesktop();
	// nobody at the keyboard: repaint the 1024x768 screen (clock, open apps) twice a second, not every frame
	Screen->SetRedrawTime(IdleRedrawTime);
}

void AAtonComputer::MakeDesktop()
{
	DesktopLanguage = LyudText::Language();
	TWeakObjectPtr<AAtonComputer> Self(this);
	SAssignNew(Desktop, SAtonDesktop)
		.ScreenSize(FVector2D(Resolution))
		.Profile(Profile)
		.World(GetWorld())
		// the way out never depends on a Blueprint being bound: with nobody listening the seat itself stands the hero up
		.CanLeave_Lambda([Self] { return Self.IsValid(); })
		.OnLeave_Lambda([Self]
		{
			if (AAtonComputer* Me = Self.Get())
			{
				APlayerController* PC = Me->ActivePC.Get();
				Me->Deactivate();
				if (Me->bUseSeat)
				{
					ULyudQuests::Notify(Me, TEXT("leave_computer"));
				}
				if (Me->bUseSeat && Me->Seat)
				{
					// a listener (a Blueprint that plays the sit backwards) keeps the sequence; otherwise the seat ends it here.
					// Either way the seat is free again: it stayed "sitting" for good before, with no prompt to sit down twice.
					Me->Seat->StandUp(Me->OnLeave.IsBound());
				}
				Me->OnLeave.Broadcast(PC);
			}
		});
	Screen->SetSlateWidget(Desktop);
}

void AAtonComputer::SetProfile(FName NewProfile)
{
	if (NewProfile == Profile)
	{
		return;
	}
	Profile = NewProfile;
	if (Desktop.IsValid())
	{
		APlayerController* PC = bActive ? ActivePC.Get() : nullptr;
		MakeDesktop();
		if (PC)
		{
			Activate(PC);
		}
	}
}

void AAtonComputer::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bActive)
	{
		Deactivate();
	}
	Screen->SetSlateWidget(nullptr);
	Desktop.Reset();
	Super::EndPlay(Reason);
}

void AAtonComputer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// the language was switched in the game menu: the idle screen (its menu bar, icons and windows' words were made once)
	// is made again in it; one in use is made again when the OS takes the input back (Activate)
	if (!bActive && Desktop.IsValid() && DesktopLanguage != LyudText::Language())
	{
		MakeDesktop();
	}
	// nobody in the chair: no sit-down sequence can be playing (StartSit marks the seat taken before it spawns one), so the
	// level's sequence actors are not walked ten times a second for the whole game
	if (bActive || !Seat || !bUseSeat || !Seat->IsSitting())
	{
		return;
	}
	// A sit already handed over (or left) stays spent while its sequence actor lives: it is paused on its last frame, and
	// taking that for a fresh sit-down switched the computer on again right after "leave". A new sit spawns a new actor.
	if (const ULevelSequencePlayer* Watched = WatchedPlayer.Get())
	{
		if (IsValid(Watched->GetTypedOuter<ALevelSequenceActor>()))
		{
			return;
		}
		WatchedPlayer.Reset();
	}
	// Hand-off: the seat spawns a sequence actor for its sit-down cutscene; when that finishes, the OS takes over.
	const ULevelSequence* Sit = Seat->SitSequence.Get();
	if (!Sit)
	{
		return;
	}
	for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
	{
		ULevelSequencePlayer* Player = It->GetSequencePlayer();
		if (Player && It->GetSequence() == Sit)
		{
			Player->OnFinished.AddUniqueDynamic(this, &AAtonComputer::OnSitFinished);
			WatchedPlayer = Player;
			// A loaded save skips the cutscene to its end, which may finish before this tick sees it.
			if (!Player->IsPlaying() && Player->GetCurrentTime().Time.FrameNumber >= Player->GetEndTime().Time.FrameNumber - 1)
			{
				OnSitFinished();
			}
			break;
		}
	}
}

bool AAtonComputer::IsOSMenuOpen() const
{
	return Desktop.IsValid() && Desktop->IsMenuOpen();
}

void AAtonComputer::OpenApp(FName AppId, const FString& Arg)
{
	if (Desktop.IsValid() && DesktopLanguage != LyudText::Language())
	{
		MakeDesktop();
	}
	if (Desktop.IsValid())
	{
		Desktop->OpenApp(AppId, Arg);
	}
}

void AAtonComputer::CloseApp(FName AppId)
{
	if (Desktop.IsValid())
	{
		Desktop->CloseApp(AppId);
	}
}

void AAtonComputer::OnSitFinished()
{
	if (!bActive)
	{
		Activate(GetWorld()->GetFirstPlayerController());
	}
}

void AAtonComputer::Activate(APlayerController* PC)
{
	if (!PC || !Desktop.IsValid())
	{
		return;
	}
	// back from the game menu with another language chosen there: the desktop in the new one (its open windows are lost, as
	// with SetProfile; the lab's games and the notes keep their own state)
	if (DesktopLanguage != LyudText::Language())
	{
		MakeDesktop();
	}
	bActive = true;
	ActivePC = PC;
	Screen->SetRedrawTime(0.f);
	PC->SetShowMouseCursor(true);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Desktop);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	Desktop->FocusFrontWindow();
	OnActivated.Broadcast(PC);
}

void AAtonComputer::Deactivate()
{
	bActive = false;
	Screen->SetRedrawTime(IdleRedrawTime);
	if (APlayerController* PC = ActivePC.Get())
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}
	ActivePC.Reset();
	// The sit that brought him here no longer hands over (a reversed replay finishing would fire it); WatchedPlayer is
	// kept so Tick does not take its paused last frame for a new sit. A later sit-down's new actor is bound again.
	if (ULevelSequencePlayer* Watched = WatchedPlayer.Get())
	{
		Watched->OnFinished.RemoveDynamic(this, &AAtonComputer::OnSitFinished);
	}
}

void UAtonOSSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	// a computer of the level that belongs to a chair (the lab's terminals are not the hero's computer)
	for (TActorIterator<AAtonComputer> It(&World); It; ++It)
	{
		if (It->bUseSeat)
		{
			return;
		}
	}
	TActorIterator<AHeroSeat> SeatIt(&World);
	if (!SeatIt)
	{
		return;
	}
	AHeroSeat* Seat = *SeatIt;
	const FTransform& SeatTransform = Seat->GetActorTransform();
	const FVector Location = SeatTransform.TransformPosition(ScreenFromSeat);
	// The seat's +X looks at the screen; the computer's +X looks back out of it.
	const FRotator Rotation = (SeatTransform.GetRotation() * FQuat(FVector::UpVector, PI)).Rotator();

	FActorSpawnParameters Params;
	Params.Name = TEXT("AtonComputer");
	Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	if (AAtonComputer* Computer = World.SpawnActor<AAtonComputer>(Location, Rotation, Params))
	{
		Computer->Seat = Seat;
	}
}

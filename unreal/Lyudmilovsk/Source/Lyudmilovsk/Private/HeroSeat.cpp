#include "HeroSeat.h"
#include "Audio/LyudSoundscape.h"
#include "LyudInventory.h"
#include "LyudText.h"

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/EngineTypes.h"
#include "InputCoreTypes.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "MovieSceneSequencePlaybackSettings.h"
#include "World/LyudPrefetch.h"
#include "Birds/BirdFlightSubsystem.h"
#include "Doors/LyudDoor.h"
#include "EngineUtils.h"
#include "HeroCharacter.h"
#include "NpcDialogue.h"

AHeroSeat::AHeroSeat()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetBoxExtent(FVector(110.f, 110.f, 100.f));
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->SetRelativeLocation(FVector(0.f, 0.f, 100.f));
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Trigger->SetupAttachment(Root);
}

void AHeroSeat::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	if (const APawn* Pawn = Cast<APawn>(OtherActor))
	{
		if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			InRangePC = PC;
		}
	}
}

void AHeroSeat::NotifyActorEndOverlap(AActor* OtherActor)
{
	Super::NotifyActorEndOverlap(OtherActor);
	if (const APawn* Pawn = Cast<APawn>(OtherActor))
	{
		if (Pawn->GetController() == InRangePC.Get())
		{
			InRangePC.Reset();
		}
	}
}

void AHeroSeat::BeginPlay()
{
	Super::BeginPlay();
	// the sit-down cutscene loads in the background now, so sitting down does not stop the game for a disk read
	if (!SitSequence.IsNull())
	{
		ULyudPrefetch::Ready(this, SitSequence.ToSoftObjectPath().ToString());
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		// A key event (not polling) so a short tap is never missed, even at a low frame rate.
		EnableInput(PC);
		if (InputComponent)
		{
			// several actors listen for E (doors, the hero's seat); none may swallow it
			InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHeroSeat::OnInteract).bConsumeInput = false;
		}
	}
}

void AHeroSeat::OnInteract()
{
	// not while a trade or game screen is up: E there belongs to the screen
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// a door in view takes E (the door listens for the same key): the chair steps aside
	const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this);
	// (and only while the chair's line is the one showing: another line up over it, a talk's or a thing's, has the press)
	// (nor while the hero is held still: a reach of the hand, a bottle at the lips; the cutscene hid him with the bottle up)
	const APlayerController* SitPC = GetWorld()->GetFirstPlayerController();
	if (!bInRange || bSitting || (UI && (UI->IsOpen() || !UI->PromptAllows(this))) || (Doors && Doors->DoorInView())
		|| (SitPC && SitPC->IsMoveInputIgnored()))
	{
		return;
	}
	// a talk has the press (somebody in front of the hero offers one, or one goes on): the same E would both move the
	// talk on and sit him down. (As ANpcTalkDirector::UsePressed, asked here from the key's event.)
	for (TActorIterator<ANpcTalkDirector> It(GetWorld()); It; ++It)
	{
		if (It->IsEngaged())
		{
			return;
		}
	}
	StartSit(GetWorld()->GetFirstPlayerController());
}

void AHeroSeat::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Polling the trigger box is robust against teleports and missed overlap events.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	// a bird flying through the box is not the hero: no sit offer (and the prompt clears)
	// nor is a hero on a bicycle or wheeling one (E there is the bicycle's own key: he would sit down with it under him)
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn);
	const bool bBike = Hero && (Hero->IsOnBike() || Hero->IsLeadingBike());
	bInRange = Pawn && !bBike && !UBirdFlightSubsystem::IsBird(this) && Trigger->Bounds.GetBox().IsInside(Pawn->GetActorLocation());
	// the prompt line the other interactables use (it goes under the game screen and the menu)
	const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this);
	// (and not over a reach that holds him: the drink's own "Tab — stop" line needs the slot)
	const bool bPrompt = bInRange && !bSitting && !(Doors && Doors->DoorInView()) && !(PC && PC->IsMoveInputIgnored());
	if (bPrompt || bPromptShown)
	{
		// written when it comes up, when the language was switched while it is ours (shows at once), and again once the
		// line is free after another prompt took it; not every frame, or two chairs side by side (or a chair and another
		// prompt) traded the one slot every frame
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			const UObject* LineOwner = UI->GetPromptOwner();
			if (!bPrompt)
			{
				UI->SetPrompt(this, FText::GetEmpty());
			}
			else if (!bPromptShown || !LineOwner || (LineOwner == this && PromptLanguage != LyudText::Language()))
			{
				UI->SetPrompt(this, LyudText::Get(PromptKey));
				PromptLanguage = LyudText::Language();
			}
			bPromptShown = bPrompt;
		}
	}
	// Far from the seat nothing here can change: the box test stays false and there is no prompt to keep up. Look in four
	// times a second then; 10 m of margin is more than the hero covers in a quarter second running, so the frame-rate
	// polling is back before he reaches the box. (A teleport straight into the box sees the prompt at most 0.25 s late.)
	const bool bFar = !bPromptShown && (!Pawn || Trigger->Bounds.GetBox().ComputeSquaredDistanceToPoint(Pawn->GetActorLocation()) > FMath::Square(1000.0));
	const float Want = bFar ? 0.25f : 0.f;
	if (PrimaryActorTick.TickInterval != Want)
	{
		SetActorTickInterval(Want);
	}
}

void AHeroSeat::OnGameLoaded_Implementation()
{
	if (bSitting)
	{
		bSitting = false;
		StartSit(GetWorld()->GetFirstPlayerController(), true);
	}
}

void AHeroSeat::StandUp(bool bKeepSequence)
{
	if (!bSitting)
	{
		return;
	}
	bSitting = false;
	// and lets go of it, more quietly
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("sail_bump_wood"), Trigger->GetComponentLocation() - FVector(0.f, 0.f, 50.f), 0.14f);
	}
	if (!bKeepSequence && IsValid(SequenceActor))
	{
		// the view the sequence ends on (the screen, close up), kept before Stop gives the view back to his eyes in a cut
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		FMinimalViewInfo Was;
		const bool bHadView = PC && PC->PlayerCameraManager;
		if (bHadView)
		{
			Was = PC->PlayerCameraManager->GetCameraCacheView();
		}
		if (ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer())
		{
			// Stop gives back what the playback settings took: the hidden player, the HUD, movement and look input, the view
			Player->Stop();
		}
		SequenceActor->Destroy();
		SequenceActor = nullptr;
		// the view leans back from the screen to his eyes over a moment: a still camera where the sequence left it, and a
		// blend from it to the pawn (it goes by itself a little after the blend)
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACameraActor* Hold = bHadView && Pawn ? GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform(Was.Rotation, Was.Location), Params) : nullptr;
		if (Hold)
		{
			Hold->GetCameraComponent()->SetFieldOfView(Was.FOV);
			Hold->GetCameraComponent()->bConstrainAspectRatio = false;
			Hold->SetLifeSpan(1.5f);
			PC->SetViewTarget(Hold);
			PC->SetViewTargetWithBlend(Pawn, 0.7f, VTBlend_EaseInOut, 2.f);
		}
		else if (PC && PC->PlayerCameraManager)
		{
			// no view to lean back from: it comes up out of a short dip to black
			PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.5f, FLinearColor::Black, false, false);
		}
	}
}

void AHeroSeat::StartSit(APlayerController* PC, bool bSkipToEnd)
{
	ULevelSequence* Sequence = SitSequence.LoadSynchronous();
	if (!Sequence || bSitting)
	{
		return;
	}
	bSitting = true;

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableMovementInput = true;
	Settings.bDisableLookAtInput = true;
	Settings.bHidePlayer = true;
	Settings.bHideHud = true;
	Settings.bPauseAtEnd = true;

	// a load while seated sits down again: the last sit's actor (paused at its end, hiding the player) goes first, not one more each load
	if (IsValid(SequenceActor))
	{
		if (ULevelSequencePlayer* Old = SequenceActor->GetSequencePlayer())
		{
			Old->Stop();
		}
		SequenceActor->Destroy();
	}
	SequenceActor = GetWorld()->SpawnActorDeferred<ALevelSequenceActor>(ALevelSequenceActor::StaticClass(), FTransform::Identity);
	SequenceActor->PlaybackSettings = Settings;
	SequenceActor->SetSequence(Sequence);
	SequenceActor->bOverrideInstanceData = true;
	if (UDefaultLevelSequenceInstanceData* Data = Cast<UDefaultLevelSequenceInstanceData>(SequenceActor->DefaultInstanceData))
	{
		Data->TransformOriginActor = this;
	}
	SequenceActor->FinishSpawning(FTransform::Identity);
	// the chair takes his weight as the sit begins (not on a load, which sits him down unseen)
	if (!bSkipToEnd)
	{
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("sail_bump_wood"), Trigger->GetComponentLocation() - FVector(0.f, 0.f, 50.f), 0.25f);
		}
	}
	if (ULevelSequencePlayer* Player = SequenceActor->GetSequencePlayer())
	{
		Player->Play();
		if (bSkipToEnd)
		{
			Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(Player->GetEndTime().Time, EUpdatePositionMethod::Jump));
		}
	}
}

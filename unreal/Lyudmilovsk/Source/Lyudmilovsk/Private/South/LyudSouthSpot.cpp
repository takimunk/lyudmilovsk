#include "South/LyudSouthSpot.h"

#include "Audio/LyudSoundscape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Doors/LyudDoor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Food/LyudHandUse.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"
#include "LyudMath.h"
#include "LyudText.h"
#include "NpcDialogue.h"
#include "UI/LyudGameScreen.h"

namespace
{
	/** Of the spots in reach the nearest has the prompt: the one that asked with the least distance last frame. */
	/** Kept per world: two worlds ticking in one frame (PIE clients) must not take each other's nearest spot. */
	struct FSpotClaim
	{
		uint64 Frame = 0;
		float BestDist = 0.f;
		TWeakObjectPtr<const ALyudSouthSpot> Best;
		TWeakObjectPtr<const ALyudSouthSpot> Winner;
	};
	TMap<TWeakObjectPtr<const UWorld>, FSpotClaim> GSpotClaims;

	/** A viewer lets go when the looker has stepped this far beyond its reach, cm. */
	constexpr float ViewerLetGo = 70.f;
	/** Seconds the view takes to turn to a seat's or a viewer's heading. */
	constexpr float SouthSpotViewEase = 0.5f;

	bool SouthSpotClaimNearest(const ALyudSouthSpot* Spot, float Dist)
	{
		const UWorld* World = Spot ? Spot->GetWorld() : nullptr;
		if (!GSpotClaims.Contains(World))
		{
			// a world gone (PIE ended, map changed) leaves no entry behind
			for (auto It = GSpotClaims.CreateIterator(); It; ++It)
			{
				if (!It->Key.IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
		FSpotClaim& C = GSpotClaims.FindOrAdd(World);
		if (C.Frame != GFrameCounter)
		{
			// a frame nobody asked in has no winner
			C.Winner = C.Frame + 1 == GFrameCounter ? C.Best : nullptr;
			C.Best = nullptr;
			C.Frame = GFrameCounter;
		}
		if (!C.Best.IsValid() || Dist < C.BestDist)
		{
			C.Best = Spot;
			C.BestDist = Dist;
		}
		return C.Winner.Get() == Spot;
	}

	FAutoConsoleCommandWithWorldAndArgs GSouthSitCmd(TEXT("lyud.South.Sit"),
		TEXT("lyud.South.Sit 1|0: the hero sits on the Aton coast's nearest seat (from anywhere) / gets up; logs a SOUTH line"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			AHeroCharacter* H = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
			if (!H)
			{
				return;
			}
			const bool bSit = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
			ALyudSouthSpot* Best = nullptr;
			double BestD = 0.0;
			int32 Count = 0;
			for (TActorIterator<ALyudSouthSpot> It(World); It; ++It)
			{
				++Count;
				if (!bSit)
				{
					if (It->IsInUse())
					{
						It->Leave();
					}
					continue;
				}
				const double D = FVector::DistSquared(It->GetActorLocation(), H->GetActorLocation());
				if (It->Kind != TEXT("view") && (!Best || D < BestD))
				{
					Best = *It;
					BestD = D;
				}
			}
			const bool bOk = Best && Best->Use(H);
			UE_LOG(LogTemp, Display, TEXT("SOUTH sit cmd: %d spots, %s, seated=%d"), Count,
				Best ? *Best->GetActorLocation().ToCompactString() : TEXT("no seat"), (bOk && H->IsSeated()) ? 1 : 0);
		}));
}

ALyudSouthSpot::ALyudSouthSpot()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("South"));
}

void ALyudSouthSpot::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetPrompt(0);
	if (bUsing && !IsSeat())
	{
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
		{
			Screen->ReleaseViewer(this);
		}
	}
	bUsing = false;
	Super::EndPlay(EndPlayReason);
}

void ALyudSouthSpot::SetAwake(bool bInAwake, bool bInNear)
{
	Super::SetAwake(bInAwake, bInNear);
	// near: every frame (E is polled); else no tick at all
	SetActorTickEnabled(bNear);
	if (!bNear)
	{
		if (bUsing)
		{
			Leave();
		}
		SetPrompt(0);
	}
}

void ALyudSouthSpot::SetPrompt(int32 Mode)
{
	// (written again when the language was switched while it is up: it stayed in the old one)
	// (and once the one slot came free after a door or another prompt took it: the line was gone for good while E still
	// worked; not taken back while the other line is up, or the two would trade the slot every frame. A language switch
	// rewrites it only while it is still ours)
	const ULyudInventoryUI* OwnerUI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = OwnerUI ? OwnerUI->GetPromptOwner() : nullptr;
	if (Mode == Prompted && (Mode == 0 || (LineOwner && (LineOwner != this || PromptedLanguage == LyudText::Language()))))
	{
		return;
	}
	Prompted = Mode;
	PromptedLanguage = LyudText::Language();
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		const TCHAR* Key = IsSeat() ? (Mode == 1 ? TEXT("ui.south.sit") : TEXT("ui.south.stand"))
			: (Mode == 1 ? TEXT("ui.south.view") : TEXT("ui.south.view_stop"));
		UI->SetPrompt(this, Mode == 0 ? FText::GetEmpty() : LyudText::Get(Key));
	}
}

bool ALyudSouthSpot::Use(AHeroCharacter* H)
{
	if (!H || bUsing || H->IsSeated() || H->IsOnBike() || H->IsLeadingBike())
	{
		return false;
	}
	if (IsSeat())
	{
		if (ULyudHandUse* Hand = ULyudHandUse::Get(this))
		{
			Hand->PutAway();
		}
		H->SitOn(RootComponent, FTransform::Identity, SeatHeight);
		if (!H->IsSeated())
		{
			return false;
		}
		StartViewEase(H, FRotator(-5.0, GetActorRotation().Yaw, 0.0));
	}
	else
	{
		ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
		if (!Screen)
		{
			return false;
		}
		Screen->HoldViewer(this);
		StartViewEase(H, FRotator(-3.0, GetActorRotation().Yaw, 0.0));
	}
	User = H;
	bUsing = true;
	SetPrompt(0);
	// heard: the bench's boards taking his weight; the viewer swung on its yoke, his hands on its grips
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (IsSeat())
	{
		if (Sound)
		{
			Sound->PlayEffect(TEXT("sail_bump_wood"), GetActorLocation() + FVector(0.0, 0.0, SeatHeight), 0.35f);
		}
	}
	else
	{
		const FVector Grips = GetActorLocation() + GetActorForwardVector() * 42.0 + FVector(0.0, 0.0, 125.0);
		if (UHeroReachComponent* Hands = H->FindReach())
		{
			Hands->TouchToward(Grips, 0.8f, 1.2f, this, 80.f);
		}
		if (Sound)
		{
			Sound->PlayEffect(TEXT("sail_cleat_snap"), Grips, 0.5f);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("SOUTH %s: taken at %s"), *Kind.ToString(), *GetActorLocation().ToCompactString());
	return true;
}

void ALyudSouthSpot::StartViewEase(const AHeroCharacter* Hero, const FRotator& To)
{
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}
	ViewFrom = PC->GetControlRotation().GetNormalized();
	ViewTo = To.GetNormalized();
	ViewEaseLeft = SouthSpotViewEase;
}

void ALyudSouthSpot::TickViewEase(float DeltaTime)
{
	if (ViewEaseLeft <= 0.f)
	{
		return;
	}
	ViewEaseLeft = FMath::Max(0.f, ViewEaseLeft - DeltaTime);
	AHeroCharacter* H = User.Get();
	APlayerController* PC = H ? Cast<APlayerController>(H->GetController()) : nullptr;
	if (!PC || !bUsing)
	{
		ViewEaseLeft = 0.f;
		return;
	}
	// the shortest way round, eased in and out
	const float K = LyudMath::Ease(1.f - ViewEaseLeft / SouthSpotViewEase);
	PC->SetControlRotation((ViewFrom + (ViewTo - ViewFrom).GetNormalized() * K).GetNormalized());
}

void ALyudSouthSpot::Leave()
{
	if (!bUsing)
	{
		return;
	}
	bUsing = false;
	AHeroCharacter* H = User.Get();
	User.Reset();
	if (IsSeat())
	{
		if (H && H->IsSeated())
		{
			H->StandUp();
		}
	}
	else if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->ReleaseViewer(this);
	}
	SetPrompt(0);
	UE_LOG(LogTemp, Display, TEXT("SOUTH %s: left"), *Kind.ToString());
}

void ALyudSouthSpot::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* H = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	if (!PC || !H)
	{
		if (bUsing)
		{
			Leave();
		}
		SetPrompt(0);
		return;
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const bool bScreen = UI && UI->IsOpen();
	const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = H->GetActorLocation() - FVector(0.0, 0.0, Half);
	const FVector Here = GetActorLocation();
	const float Dist = float(FVector::Dist2D(Feet, Here));
	if (bUsing)
	{
		const bool bGone = IsSeat() ? !H->IsSeated() : Dist > Reach + ViewerLetGo;
		if (bGone)
		{
			// he got up himself (a step, Space) or walked off from the viewer
			if (IsSeat())
			{
				bUsing = false;
				User.Reset();
				SetPrompt(0);
				UE_LOG(LogTemp, Display, TEXT("SOUTH seat: left (got up himself)"));
			}
			else
			{
				Leave();
			}
			return;
		}
		TickViewEase(DeltaTime);
		SetPrompt(bScreen ? 0 : 2);
		if (!bScreen && ANpcTalkDirector::UsePressed(PC, true))
		{
			Leave();
		}
		return;
	}
	const bool bClose = Dist < Reach && FMath::Abs(Feet.Z - Here.Z) < 160.0;
	bool bMine = bClose && !bScreen && !H->IsSeated() && !H->IsOnBike() && !H->IsLeadingBike() && SouthSpotClaimNearest(this, Dist);
	// a door in view takes E (the bird hide's): no seat offered then, or one press opens it and sits him down
	if (const ULyudDoorSubsystem* Doors = bMine ? ULyudDoorSubsystem::Get(this) : nullptr; Doors && Doors->DoorInView())
	{
		bMine = false;
	}
	SetPrompt(bMine ? 1 : 0);
	// only while the spot's line is the one showing: another line up over it (a talk offer, a bench) has that press, or one E
	// did that and sat him down / put him at the viewer unseen
	if (bMine && !(UI && !UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
	{
		Use(H);
	}
}

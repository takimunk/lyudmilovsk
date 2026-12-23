#include "City/LyudBenchSit.h"

#include "Audio/LyudSoundscape.h"
#include "Books/LyudBooks.h"
#include "City/LyudCityThings.h"
#include "City/LyudPublicSpaces.h"
#include "Components/SceneComponent.h"
#include "Doors/LyudDoor.h"
#include "Engine/World.h"
#include "Food/LyudHandUse.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "NpcDialogue.h"
#include "People/LyudCircles.h"
#include "People/PeopleLife.h"
#include "SitFeelModel.h"
#include "World/LyudLadder.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudBench, Log, All);

namespace LyudBenchImpl
{
	/** How near (cm, across) and how high above or below his feet a seat may be to be offered. */
	constexpr float Reach = 150.f;
	constexpr float ReachUpDown = 90.f;
}

ULyudBenchSit* ULyudBenchSit::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudBenchSit>() : nullptr;
}

void ULyudBenchSit::Deinitialize()
{
	Release();
	SetPrompt(0);
	Super::Deinitialize();
}

void ULyudBenchSit::ReadSeats()
{
	bSeatsRead = true;
	Seats.Reset();
	const ULyudPublicSpotsSubsystem* Spots = ULyudPublicSpotsSubsystem::Get(this);
	if (!Spots || Spots->NumSpots() == 0)
	{
		bSeatsRead = false;  // not read yet (the outdoor map starts it): asked again later
		return;
	}
	for (const FLyudPublicSpot& S : Spots->GetSpots(TEXT("bench")))
	{
		for (int32 I = 0; I < S.Seats.Num(); ++I)
		{
			if (S.SeatKinds.IsValidIndex(I) && S.SeatKinds[I] != TEXT("bench"))
			{
				continue;
			}
			FSeat Seat;
			Seat.Spot = S.Id;
			Seat.Index = I;
			Seat.At = S.Seats[I].GetLocation();
			Seat.Yaw = S.Seats[I].Rotator().Yaw;
			Seat.Height = S.SeatHeights.IsValidIndex(I) ? FMath::Clamp(S.SeatHeights[I], 25.f, 80.f) : 45.f;
			Seats.Add(Seat);
		}
	}
	UE_LOG(LogLyudBench, Display, TEXT("Benches: %d seats the hero can sit on"), Seats.Num());
}

int32 ULyudBenchSit::FindSeat(const AHeroCharacter* Hero, const FVector& ViewDir, float MaxCm, bool bInFront) const
{
	const ULyudPublicSpotsSubsystem* Spots = ULyudPublicSpotsSubsystem::Get(this);
	if (!Hero || !Spots)
	{
		return -1;
	}
	// the town sits on the same benches (the life's places of the same id, seat for seat): a seat somebody sits on, sits
	// down on or walks to is theirs (he sat down in them)
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
	int32 Best = -1;
	float BestD = MaxCm;
	for (int32 I = 0; I < Seats.Num(); ++I)
	{
		const FSeat& S = Seats[I];
		const FVector Floor = S.At - FVector(0.f, 0.f, S.Height);
		const FVector2D D2(S.At.X - Feet.X, S.At.Y - Feet.Y);
		const float D = (float)D2.Size();
		if (D >= BestD || FMath::Abs(Floor.Z - Feet.Z) > LyudBenchImpl::ReachUpDown)
		{
			continue;
		}
		if (bInFront && D > 60.f && FVector2D::DotProduct(D2 / FMath::Max(D, 1.f), FVector2D(ViewDir.X, ViewDir.Y).GetSafeNormal()) < 0.25f)
		{
			continue;
		}
		if (Spots->FreePlaces(S.Spot) <= 0 || (Life && Life->IsSeatTaken(S.Spot, S.Index)))
		{
			continue;
		}
		Best = I;
		BestD = D;
	}
	return Best;
}

bool ULyudBenchSit::SitOn(int32 Seat, AHeroCharacter* Hero)
{
	UWorld* World = GetWorld();
	ULyudPublicSpotsSubsystem* Spots = ULyudPublicSpotsSubsystem::Get(this);
	if (!World || !Hero || !Spots || !Seats.IsValidIndex(Seat) || Hero->IsSeated())
	{
		return false;
	}
	// the spot's place taken for him; he sits on the seat he was offered (FindSeat: one nobody of the town sits on or walks
	// to). The spot's own first free place was always the bench's first seat, a resident sitting on it or not
	const FName Spot = Seats[Seat].Spot;
	const int32 Place = Spots->Reserve(Spot, Hero);
	if (Place < 0)
	{
		return false;
	}
	const FSeat& S = Seats[Seat];
	if (!IsValid(Anchor) || !IsValid(AnchorRoot))
	{
		// one anchor at the world origin for every bench: the seat's frame is given to SitOn in world terms
		FActorSpawnParameters P;
		P.ObjectFlags |= RF_Transient;
		P.Name = MakeUniqueObjectName(World, AActor::StaticClass(), TEXT("LyudBenchSeat"));
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Anchor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
		if (!Anchor)
		{
			Spots->Release(Spot, Hero);
			return false;
		}
		AnchorRoot = NewObject<USceneComponent>(Anchor, TEXT("Seat"));
		AnchorRoot->SetMobility(EComponentMobility::Static);
		Anchor->SetRootComponent(AnchorRoot);
		AnchorRoot->RegisterComponent();
	}
	// what is in the hand (a cigarette, a bun) stays there: he sits down with it and goes on with it seated (put away, an
	// equipped food came straight back into the hand from the pocket, and a cigarette was gone)
	const FRotator Facing(0.f, S.Yaw, 0.f);
	// the seat's frame: the ground under the cushion's front edge, X the way the sitter faces
	const FVector Front = FVector(S.At.X, S.At.Y, S.At.Z - S.Height) + Facing.Vector() * 18.f;
	Hero->SitOn(AnchorRoot, FTransform(Facing, Front), S.Height);
	Hero->SetStandUpOffset(FVector(45.f, 0.f, 0.f));
	if (APlayerController* PC = Cast<APlayerController>(Hero->GetController()))
	{
		// the view turns onto the bench's facing as he sits (Tick), the short way round
		SitViewPC = PC;
		SitViewFrom = PC->GetControlRotation();
		SitViewTo = FRotator(-6.f, S.Yaw, 0.f);
		SitViewT = 0.f;
	}
	// the slats take his weight once his hips are down on them (Tick)
	bLandPending = true;
	SpotId = Spot;
	SeatIndex = S.Index;
	SeatAt = S.At;
	SeatedHero = Hero;
	// the seat is his for the town's life too: nobody is sent to it to sit down in him (a friend coming to sit with him
	// takes the next one)
	if (UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this))
	{
		Life->HoldHeroSeat(Spot, SeatIndex);
	}
	UE_LOG(LogLyudBench, Display, TEXT("Benches: sits on %s seat %d (cushion %.0f cm)"), *Spot.ToString(), SeatIndex, S.Height);
	return true;
}

void ULyudBenchSit::Release()
{
	if (SpotId.IsNone())
	{
		return;
	}
	if (ULyudPublicSpotsSubsystem* Spots = ULyudPublicSpotsSubsystem::Get(this))
	{
		Spots->Release(SpotId, SeatedHero.Get());
	}
	if (UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this))
	{
		Life->HoldHeroSeat(NAME_None, -1);
	}
	UE_LOG(LogLyudBench, Display, TEXT("Benches: up from %s"), *SpotId.ToString());
	SpotId = NAME_None;
	SeatIndex = -1;
	SeatedHero.Reset();
	bLandPending = false;
}

void ULyudBenchSit::SetPrompt(int32 What)
{
	// a language switch puts the prompt up again in the new one (the offer alone never changed)
	// (only while the line is ours or the slot is free: another prompt up meanwhile keeps it; and put back once the slot
	// came free after another prompt took it: the line was gone for good while E still sat him down. Not taken back while
	// the other line is up, or the two would trade the slot every frame)
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const UObject* BenchLineOwner = UI ? UI->GetPromptOwner() : nullptr;
	const bool bLangChanged = BenchPromptLang != LyudText::Language() && (BenchLineOwner == this || !BenchLineOwner);
	const bool bSlotFree = What != 0 && UI && !BenchLineOwner;
	if (What == PromptShown && !bLangChanged && !bSlotFree)
	{
		return;
	}
	BenchPromptLang = LyudText::Language();
	PromptShown = What;
	if (!UI)
	{
		return;
	}
	if (What == 1)
	{
		UI->SetPrompt(this, LyudText::Get(TEXT("ui.bench.sit")));
	}
	else if (What == 2)
	{
		UI->SetPrompt(this, LyudText::Get(TEXT("ui.bench.read")));
	}
	else if (What == 3)
	{
		UI->SetPrompt(this, LyudText::Get(TEXT("ui.bench.up")));
	}
	else
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
}

bool ULyudBenchSit::SitNearest(float MaxCm)
{
	if (!bSeatsRead)
	{
		ReadSeats();
	}
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const int32 Seat = FindSeat(Hero, FVector::ForwardVector, MaxCm, false);
	return Seat >= 0 && SitOn(Seat, Hero);
}

void ULyudBenchSit::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	// up from the bench (a step, Space, a load, the pawn gone): the place goes back to the town
	if (!SpotId.IsNone() && (!SeatedHero.IsValid() || SeatedHero.Get() != Hero || !Hero->IsSeated()))
	{
		// on his feet (not gone with the pawn): the slats let go of his weight, softer than they took it
		if (Hero && SeatedHero.Get() == Hero)
		{
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("sail_bump_wood"), SeatAt, 0.16f);
			}
		}
		Release();
	}
	if (bLandPending && Hero && SeatedHero.Get() == Hero && LyudSitFeel::Landed(Hero->GetSitAlpha()))
	{
		bLandPending = false;
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("sail_bump_wood"), SeatAt, 0.3f);
		}
	}
	if (SitViewT >= 0.f)
	{
		APlayerController* ViewPC = SitViewPC.Get();
		if (!ViewPC || !Hero || ViewPC->GetPawn() != Hero || SpotId.IsNone())
		{
			SitViewT = -1.f;     // up again before the turn was done
		}
		else
		{
			SitViewT = FMath::Min(1.f, SitViewT + DeltaTime / 0.5f);
			const float A = FMath::SmoothStep(0.f, 1.f, SitViewT);
			const FRotator Delta = (SitViewTo - SitViewFrom).GetNormalized();
			ViewPC->SetControlRotation(FRotator(SitViewFrom.Pitch + Delta.Pitch * A, SitViewFrom.Yaw + Delta.Yaw * A, 0.0));
			SitViewT = SitViewT >= 1.f ? -1.f : SitViewT;
		}
	}
	if (!Hero || Hero->IsHidden() || Hero->IsOnBike() || Hero->IsLeadingBike() || UGameplayStatics::IsGamePaused(World))
	{
		SetPrompt(0);
		return;
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	const ULyudCityThings* Things = ULyudCityThings::Get(World);
	const ULyudBookScreen* BookScreen = ULyudBookScreen::Get(World);
	// (a circle's "E" at a meeting on the benches, the knitters': join first, the bench is not offered under it)
	const ULyudCircles* Circles = ULyudCircles::Get(World);
	// (nor while the hand's reach holds him, the walk and the look locked: a bottle at the lips, the vending tray's goods being
	// taken. E then sat him down mid-drink, the seat's view turn fighting the drink's, and the bench's line covered the
	// drink's "Tab — stop")
	const bool bBusy = (UI && UI->IsOpen()) || (Things && (Things->HasThingInView() || Things->HasModeUp())) || (BookScreen && BookScreen->IsOpen())
		|| (Circles && Circles->IsOffering()) || PC->IsMoveInputIgnored();
	if (bBusy)
	{
		SetPrompt(0);
		return;
	}
	if (!SpotId.IsNone())
	{
		// seated on our bench: a book, if he has one on loan
		const ULyudBooks* Books = ULyudBooks::Get(World);
		const bool bBook = Books && Books->Borrowed().Num() > 0;
		// (without a book: how to get up, once he is down; not over the keys of a thing in his hand, a bun or a cigarette:
		// taken from it as he sat down, their line never came back while he sat)
		const ULyudHandUse* Hand = ULyudHandUse::Get(World);
		SetPrompt(bBook ? 2 : (Hand && Hand->IsHolding() ? 0 : 3));
		if (bBook && (!UI || UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
		{
			SetPrompt(0);
			if (ULyudBookScreen* Screen = ULyudBookScreen::Get(World))
			{
				Screen->OpenReader(FString());
			}
		}
		return;
	}
	// on a ladder (or stepping off it) the hero's movement is held by the climb: no bench taken from the rungs
	const ULyudLadderClimber* Climber = ULyudLadderClimber::Get(Hero, false);
	if (Hero->IsSeated() || (Climber && Climber->IsComponentTickEnabled()))
	{
		SetPrompt(0);
		return;
	}
	if (!bSeatsRead)
	{
		ReadSeats();
		if (!bSeatsRead)
		{
			return;
		}
	}
	const double Now = World->GetTimeSeconds();
	if (Now >= NextSearch)
	{
		NextSearch = Now + 0.2;
		Offered = FindSeat(Hero, PC->GetControlRotation().Vector(), LyudBenchImpl::Reach, true);
		// a door in view takes E (ULyudDoorSubsystem polls it): no seat offered then, or one press opens it and sits him down
		if (const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(World); Offered >= 0 && Doors && Doors->DoorInView())
		{
			Offered = -1;
		}
	}
	SetPrompt(Offered >= 0 ? 1 : 0);
	// (only while the bench's line is the one showing: a talk offer or another line up over it has that press, or one E
	// sat him down unseen and did that thing too)
	if (Offered >= 0 && (!UI || UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
	{
		SetPrompt(0);
		SitOn(Offered, Hero);
		Offered = -1;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GBenchSit(TEXT("lyud.Bench.Sit"),
	TEXT("lyud.Bench.Sit [metres]: sits the hero on the nearest free public bench seat (default within 30 m)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudBenchSit* B = ULyudBenchSit::Get(World))
		{
			const float M = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 30.f;
			UE_LOG(LogLyudBench, Display, TEXT("Benches: sit nearest within %.0f m: %d"), M, B->SitNearest(M * 100.f) ? 1 : 0);
		}
	}));

#include "People/CounterService.h"
#include "LyudSimUnits.h"

#include "CounterModel.h"
#include "PeopleManners.h"
#include "PeopleSim.h"
#include "Audio/LyudSoundscape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "People/LyudHandOff.h"
#include "People/PeopleLife.h"
#include "People/TownTalk.h"
#include "UI/LyudGameScreen.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLyudCounter, Log, All);

namespace LyudCounterServiceImpl
{
	/** One buffer for the lines' states (game thread only): no allocation after the first look. */
	std::vector<int> GLine;

	LyudPeople::V3 ToSim(const FVector& V) { return LyudPeople::V3((float)(V.X / 100.0), (float)(V.Y / 100.0), (float)(V.Z / 100.0)); }

	FVector FeetOf(const AHeroCharacter* Hero)
	{
		const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
		return Hero->GetActorLocation() - FVector(0.0, 0.0, Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0);
	}

	void Toast(const UObject* Context, const FText& Text)
	{
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(Context))
		{
			Screen->Toast(Text);
		}
	}

	constexpr float HoldEvery = 0.25f;      // s between two SetHeroAt
	constexpr float LookHold = 0.5f;        // s: the server's look at him, given every frame while the shop is open
	constexpr float LineEvery = 0.5f;       // s between two looks at the lines near him
	constexpr double LinesNearCm = 1500.0;  // the lines' barks are heard within this of their front
	constexpr float ServerCm = 350.f;       // whoever serves him stands within this of him
	constexpr double HandoverFor = 3.0;     // s after the shop shuts the handover still goes on the counter
	constexpr float StillCmS = 150.f;       // he stands in a line only walking slower than this
	constexpr double GreetAgain = 300.0;    // s: no second hello from the same person
}

namespace CounterSvc = LyudCounterServiceImpl;

ULyudCounterService* ULyudCounterService::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudCounterService>() : nullptr;
}

double ULyudCounterService::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

AActor* ULyudCounterService::ShownBody(int32 PersonId) const
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	AActor* Body = Life && PersonId >= 0 ? Life->GetShownBody(PersonId) : nullptr;
	return IsValid(Body) && !Body->IsHidden() ? Body : nullptr;
}

AActor* ULyudCounterService::BodyOf(int32 PersonId) const
{
	if (PersonId < 0)
	{
		return nullptr;
	}
	if (AActor* Body = ShownBody(PersonId))
	{
		return Body;
	}
	for (const FExtra& E : Extras)
	{
		if (E.Pid == PersonId && E.Body.IsValid() && !E.Body->IsHidden())
		{
			return E.Body.Get();
		}
	}
	return nullptr;
}

void ULyudCounterService::NoteGreeted(const AActor* Body)
{
	GreetedBody = Body;
	GreetedAt = Now();
}

void ULyudCounterService::RegisterBody(AActor* Body, int32 PersonId, bool bServer)
{
	if (!Body)
	{
		return;
	}
	Extras.RemoveAll([](const FExtra& E) { return !E.Body.IsValid(); });
	for (FExtra& E : Extras)
	{
		if (E.Body.Get() == Body)
		{
			E.Pid = PersonId;
			E.bServer = bServer;
			E.ReactManner = 0;      // somebody else in it now: no nod of the last one's carried over
			return;
		}
	}
	FExtra E;
	E.Body = Body;
	E.Pid = PersonId;
	E.bServer = bServer;
	Extras.Add(E);
}

void ULyudCounterService::UnregisterBody(AActor* Body)
{
	Extras.RemoveAll([Body](const FExtra& E) { return !E.Body.IsValid() || E.Body.Get() == Body; });
}

void ULyudCounterService::React(int32 PersonId, AActor* Body, FName Manner, float Seconds)
{
	// a body the life doesn't drive (a hall's barista, registered here; the life's own body for them is hidden, so its
	// ReactManner does nothing): its driver shows it (ReactionOf), or such a server would never nod or point
	for (FExtra& E : Extras)
	{
		if (Body && E.Body.Get() == Body)
		{
			const LyudPeople::EManner M = LyudPeople::MannerFromName(TCHAR_TO_UTF8(*Manner.ToString()));
			if (M != LyudPeople::EManner::Num)
			{
				E.ReactManner = (uint8)M;
				E.ReactAt = Now();
				E.ReactFor = Seconds;
			}
			return;
		}
	}
	if (UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this))
	{
		Life->ReactManner(PersonId, Manner, Seconds);
	}
}

bool ULyudCounterService::ReactionOf(const AActor* Body, uint8& OutManner, float& OutSince, float& OutLeft) const
{
	if (!Body)
	{
		return false;
	}
	for (const FExtra& E : Extras)
	{
		if (E.Body.Get() == Body)
		{
			const float Since = (float)(Now() - E.ReactAt);
			if (E.ReactManner == 0 || Since < 0.f || Since >= E.ReactFor)
			{
				return false;
			}
			OutManner = E.ReactManner;
			OutSince = Since;
			OutLeft = E.ReactFor - Since;
			return true;
		}
	}
	return false;
}

void ULyudCounterService::OpenedAt(const FString& InCounter, AActor* InServerBody, int32 ServerPid)
{
	PendingCounter = InCounter;
	PendingBody = InServerBody;
	PendingPid = ServerPid;
	PendingAt = Now();
}

void ULyudCounterService::AnnounceChange(int32 Spent, int32 Purse) const
{
	if (Spent <= 0)
	{
		return;
	}
	// the money counted: the note he gave and what came back
	const int32 Note = LyudCounter::PayWith(Spent, Purse);
	CounterSvc::Toast(this, Note > 0
		? LyudText::Get(TEXT("ui.counter.change"), { FStringFormatArg(Spent), FStringFormatArg(Note), FStringFormatArg(Note - Spent) })
		: LyudText::Get(TEXT("ui.counter.exact"), { FStringFormatArg(Spent) }));
}

void ULyudCounterService::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	AHeroCharacter* Hero = World ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	if (!Hero || !Life || !Life->GetSim())
	{
		// no boy to stand in a line (he flies as a bird now): the spot he held is free again, or the line waits behind
		// nobody till he is back
		if (bHeldOn && Life && Life->GetSim())
		{
			Life->GetSim()->SetHeroAt(LyudPeople::V3(), false);
		}
		bHeldOn = false;
		return;
	}
	HoldClock += DeltaTime;
	if (HoldClock >= CounterSvc::HoldEvery)
	{
		HoldClock = 0.f;
		TickHold(Hero);
	}
	TickShop(Hero, DeltaTime);
	LineClock += DeltaTime;
	if (LineClock >= CounterSvc::LineEvery)
	{
		LineClock = 0.f;
		TickLines(Hero);
	}
}

void ULyudCounterService::TickHold(AHeroCharacter* Hero)
{
	LyudPeople::FWorld* Sim = UPeopleLifeSubsystem::Get(this)->GetSim();
	const bool bOn = !Hero->IsHidden() && !Hero->IsOnBike() && !Hero->IsLeadingBike() && Hero->GetVelocity().Size2D() < CounterSvc::StillCmS;
	if (bOn || bHeldOn)
	{
		Sim->SetHeroAt(CounterSvc::ToSim(CounterSvc::FeetOf(Hero)), bOn);
	}
	bHeldOn = bOn;
}

int32 ULyudCounterService::FindServer(const FVector& Near, float MaxCm, AActor*& OutBody) const
{
	const LyudPeople::FWorld* Sim = UPeopleLifeSubsystem::Get(this)->GetSim();
	int32 Best = -1;
	OutBody = nullptr;
	double BestD = (double)MaxCm * MaxCm;
	for (const FExtra& E : Extras)
	{
		const double D = E.bServer && E.Body.IsValid() && !E.Body->IsHidden() ? FVector::DistSquared2D(E.Body->GetActorLocation(), Near) : 1e30;
		if (D < BestD)
		{
			BestD = D;
			Best = E.Pid;
			OutBody = E.Body.Get();
		}
	}
	for (const LyudPeople::FPerson& P : Sim->People)
	{
		if (P.State != LyudPeople::EState::Doing || P.Activity < 0 || !Sim->Activities[(size_t)P.Activity].bStaff)
		{
			continue;
		}
		const double D = FVector::DistSquared2D(LyudSimUnits::ToUE(P.Pos), Near);
		AActor* Body = D < BestD ? ShownBody(P.Id) : nullptr;
		if (Body)
		{
			BestD = D;
			Best = P.Id;
			OutBody = Body;
		}
	}
	return Best;
}

void ULyudCounterService::TickShop(AHeroCharacter* Hero, float /*DeltaTime*/)
{
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!UI || !Inv)
	{
		return;
	}
	const bool bShop = UI->IsShopOpen();
	if (bShop && !bShopWas)
	{
		// the shop opens: whoever is on shift by him turns to him and nods (and says hello, unless they just did); a hall
		// that opened it named its counter and its server just before
		AActor* Body = nullptr;
		if (Now() - PendingAt < 2.0 && PendingBody.IsValid())
		{
			Server = PendingPid;
			Body = PendingBody.Get();
			Counter = PendingCounter;
		}
		else
		{
			Server = FindServer(Hero->GetActorLocation(), CounterSvc::ServerCm, Body);
			Counter.Reset();
		}
		PendingAt = -100.0;
		ServerBody = Body;
		RublesAtOpen = Inv->Rubles;
		if (Body)
		{
			React(Server, Body, TEXT("nod"), 1.5f);
			const bool bGreeted = GreetedBody.Get() == Body && Now() - GreetedAt < CounterSvc::GreetAgain;
			ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
			if (!bGreeted && Talk && Talk->SayEvent(Body, TEXT("counter_hello"), Server))
			{
				NoteGreeted(Body);
			}
		}
	}
	// the one serving watches him while he chooses: given every frame (a look lasts one anim update of the body; given twice
	// a second it held only by luck, the camera being the default look near them)
	if (bShop)
	{
		if (ANpcBody* Body = Cast<ANpcBody>(ServerBody.Get()))
		{
			Body->LookAtPoint(Hero->EyeLocation(), CounterSvc::LookHold);
		}
	}
	if (!bShop && bShopWas)
	{
		ClosedAt = Now();
		const int32 Spent = RublesAtOpen - Inv->Rubles;
		if (Spent > 0)
		{
			AnnounceChange(Spent, RublesAtOpen);
			if (AActor* Body = ServerBody.Get())
			{
				React(Server, Body, TEXT("point"), 1.5f);
				// the change put on the counter beside what he bought (the side spot), for a moment (ULyudHandOff)
				const int32 Note = LyudCounter::PayWith(Spent, RublesAtOpen);
				FVector CoinsAt;
				ULyudHandOff* HandOff = ULyudHandOff::Get(this);
				const bool bCoinsAt = HandoverPointFrom(Body, 3, CoinsAt);
				if (HandOff && Note > Spent && bCoinsAt)
				{
					HandOff->ShowChange(Body, CoinsAt, Note - Spent);
				}
				// his hand lays the money on the counter, where the change will come back (the screen shut and the coins
				// were heard with his hands hanging still); over before the one serving him puts the first thing down
				if (UHeroReachComponent* Hand = bCoinsAt ? Hero->FindReach() : nullptr)
				{
					Hand->TouchToward(CoinsAt + FVector(0.0, 0.0, 2.0), 0.4f, 0.45f, this, 80.f);
				}
				// the money heard on the counter: the exact sum counted out now; the change is heard coin by coin as the server
				// puts it down (ULyudHandOff), not here 1.6 s before any coin is there
				const bool bChangeShown = HandOff && Note > Spent && bCoinsAt;
				ULyudSoundscapeSubsystem* Sound = bChangeShown ? nullptr : ULyudSoundscapeSubsystem::Get(this);
				if (Sound)
				{
					Sound->PlayEffect(TEXT("rest_coins"), bCoinsAt ? CoinsAt : Body->GetActorLocation() + FVector(0.0, 0.0, 100.0), 0.5f);
				}
				if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
				{
					Talk->SayEvent(Body, TEXT("counter_give"), Server);
				}
			}
			else
			{
				// nobody of the town's serving (the club owner at his window, the banya's shelf): the money still goes
				// from his hand over the sill before him and is heard there (it went in silence, only the toast counted it)
				const FRotator Yaw(0.f, Hero->GetControlRotation().Yaw, 0.f);
				const FVector Sill = Hero->EyeLocation() + Yaw.RotateVector(FVector(50.f, 0.f, -45.f));
				if (UHeroReachComponent* Hand = Hero->FindReach())
				{
					Hand->TouchToward(Sill, 0.4f, 0.45f, this, 80.f);
				}
				if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
				{
					Sound->PlayEffect(TEXT("rest_coins"), Sill, 0.45f);
				}
			}
		}
	}
	if (!bShop && Now() - ClosedAt > CounterSvc::HandoverFor)
	{
		Counter.Reset();
	}
	bShopWas = bShop;
}

bool ULyudCounterService::HandoverPoint(int32 Index, FVector& Out) const
{
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// bShopWas: the shop shut this very frame and our tick has not seen it yet
	if (!UI || (!UI->IsShopOpen() && !bShopWas && Now() - ClosedAt > CounterSvc::HandoverFor))
	{
		return false;
	}
	return HandoverPointFrom(ServerBody.Get(), Index, Out);
}

bool ULyudCounterService::HandoverPointFrom(const AActor* Body, int32 Index, FVector& Out) const
{
	const UWorld* World = GetWorld();
	const AHeroCharacter* Hero = World ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (!Hero || !IsValid(Body) || Body->IsHidden())
	{
		return false;
	}
	const FVector Feet = CounterSvc::FeetOf(Hero);
	FVector To = Body->GetActorLocation() - Feet;
	To.Z = 0.0;
	const double Dist = To.Size();
	if (Dist < 30.0 || Dist > CounterSvc::ServerCm + 50.0)
	{
		return false;
	}
	To /= Dist;
	const FVector Side(-To.Y, To.X, 0.0);
	static const double Sideways[] = { 0.0, 14.0, -14.0, 28.0 };
	// on the counter's top between them (a counter is about a metre high), never past the hero's reach
	Out = Feet + To * FMath::Min(Dist * 0.5, 55.0) + Side * Sideways[FMath::Clamp(Index, 0, 3)] + FVector(0.0, 0.0, 100.0);
	// the counter's real top there (a bar is higher, a kiosk's shelf lower): the thing stands on it, not in the air over it
	// or sunk into it
	FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudCounterTop), false, Hero);
	Q.AddIgnoredActor(Body);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Out + FVector(0.0, 0.0, 35.0), Out - FVector(0.0, 0.0, 45.0), ECC_Visibility, Q) && Hit.ImpactNormal.Z > 0.7)
	{
		Out.Z = Hit.ImpactPoint.Z + 0.5;
	}
	return true;
}

void ULyudCounterService::TickLines(AHeroCharacter* Hero)
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = Life->GetSim();
	const int32 NumLines = (int32)Sim->Queues.size();
	if (LineStart.Num() != NumLines + 1)
	{
		LineStart.SetNum(NumLines + 1);
		int32 N = 0;
		for (int32 Q = 0; Q < NumLines; Q++)
		{
			LineStart[Q] = N;
			N += (int32)Sim->Queues[(size_t)Q].size();
		}
		LineStart[NumLines] = N;
		LastAt.Init(-1, N);
		LastFront.Init(-1, NumLines);
	}
	const FVector At = Hero->GetActorLocation();
	const double T = Now();
	int32 InLine = -1;
	for (int32 Q = 0; Q < NumLines; Q++)
	{
		if (Sim->Queues[(size_t)Q].empty())
		{
			continue;
		}
		const LyudPeople::FSlot& Front = Sim->Slots[(size_t)Sim->Queues[(size_t)Q][0]];
		const bool bNear = FVector::DistSquared(LyudSimUnits::ToUE(Front.Pos), At) < CounterSvc::LinesNearCm * CounterSvc::LinesNearCm;
		if (!bNear && LastFront[Q] == -1)
		{
			continue;
		}
		Sim->QueueState(Q, CounterSvc::GLine);
		const int32 Mine = LyudCounter::HeroSpot(CounterSvc::GLine);
		if (Mine >= 0)
		{
			InLine = Q;
			if (HeroLine != Q && Mine > 0)
			{
				const int32 Ahead = LyudCounter::Ahead(CounterSvc::GLine, Mine);
				if (Ahead > 0)
				{
					CounterSvc::Toast(this, LyudText::Get(TEXT("ui.counter.ahead"), { FStringFormatArg(Ahead) }));
				}
			}
		}
		const int32 Who = CounterSvc::GLine.empty() ? -1 : CounterSvc::GLine[0];
		if (bNear && Who >= 0 && LastFront[Q] != Who && LastFront[Q] != -1 && T >= NextNextBark)
		{
			// the front changed: the one on shift calls the next
			AActor* StaffBody = nullptr;
			const int32 Staff = FindServer(LyudSimUnits::ToUE(Front.Pos), 400.f, StaffBody);
			ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
			if (StaffBody && Talk && Talk->SayEvent(StaffBody, TEXT("queue_next"), Staff))
			{
				NextNextBark = T + 8.0;
			}
		}
		LastFront[Q] = bNear ? (Who >= 0 ? Who : -3) : -1;
		for (int32 N = 0; N < (int32)CounterSvc::GLine.size(); N++)
		{
			const int32 Person = CounterSvc::GLine[(size_t)N];
			bool bWasThere = false;
			for (int32 K = LineStart[Q]; K < LineStart[Q + 1]; K++)
			{
				bWasThere |= LastAt[K] == Person;
			}
			// somebody new at the back of a line with somebody before them asks who is last (one in two)
			if (bNear && N > 0 && Person >= 0 && !bWasThere && LyudCounter::Ahead(CounterSvc::GLine, N) > 0 && T >= NextJoinBark &&
				((uint32)Person * 2654435761u) % 2u == 0u)
			{
				ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
				if (Talk && Talk->SayEvent(BodyOf(Person), TEXT("queue_join"), Person))
				{
					NextJoinBark = T + 10.0;
				}
			}
		}
		for (int32 N = 0; N < LineStart[Q + 1] - LineStart[Q]; N++)
		{
			LastAt[LineStart[Q] + N] = bNear && N < (int32)CounterSvc::GLine.size() ? CounterSvc::GLine[(size_t)N] : -1;
		}
	}
	HeroLine = InLine;
}

FString ULyudCounterService::Status() const
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	const UWorld* World = GetWorld();
	const APawn* Hero = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Sim || !Hero)
	{
		return TEXT("Counter: no people's life or no hero");
	}
	FString Out = FString::Printf(TEXT("Counter: %d lines, %d steps up so far; server %d (%s), counter %s, rubles at open %d, %d registered bodies\n"),
		(int32)Sim->Queues.size(), Sim->QueueMoves, Server, ServerBody.IsValid() ? *ServerBody->GetName() : TEXT("-"), Counter.IsEmpty() ? TEXT("-") : *Counter,
		RublesAtOpen, Extras.Num());
	for (int32 Q = 0; Q < (int32)Sim->Queues.size(); Q++)
	{
		if (Sim->Queues[(size_t)Q].empty())
		{
			continue;
		}
		const LyudPeople::FSlot& Front = Sim->Slots[(size_t)Sim->Queues[(size_t)Q][0]];
		const double Dist = FVector::Dist(LyudSimUnits::ToUE(Front.Pos), Hero->GetActorLocation());
		if (Dist > 5000.0)
		{
			continue;
		}
		Sim->QueueState(Q, CounterSvc::GLine);
		FString Spots;
		for (const int Who : CounterSvc::GLine)
		{
			if (Who == -2)
			{
				Spots += TEXT(" [hero]");
			}
			else if (Who < 0)
			{
				Spots += TEXT(" .");
			}
			else
			{
				Spots += TEXT(" ") + FString(UTF8_TO_TCHAR(Sim->People[(size_t)Who].Key.c_str()));
			}
		}
		Out += FString::Printf(TEXT("  %s (%.0f m):%s\n"), UTF8_TO_TCHAR(Sim->QueueIds[(size_t)Q].c_str()), Dist / 100.0, *Spots);
	}
	return Out;
}

int32 ULyudCounterService::Crowd(int32 Count)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	LyudPeople::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	const UWorld* World = GetWorld();
	const APawn* Hero = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Sim || !Hero)
	{
		return 0;
	}
	const int Q = Sim->NearestQueue(CounterSvc::ToSim(Hero->GetActorLocation()), 40.f);
	const int32 Sent = Q >= 0 ? Sim->SendToQueue(Q, FMath::Clamp(Count, 1, 6)) : 0;
	UE_LOG(LogLyudCounter, Display, TEXT("Counter: %d sent to the line %s"), Sent, Q >= 0 ? UTF8_TO_TCHAR(Sim->QueueIds[(size_t)Q].c_str()) : TEXT("(none within 40 m)"));
	return Sent;
}

namespace
{
	ULyudCounterService* CounterOf(UWorld* W) { return ULyudCounterService::Get(W); }

	FAutoConsoleCommandWithWorldAndArgs GCounterCmd(TEXT("lyud.Counter"),
		TEXT("lyud.Counter status | crowd [n]: the lines near the hero; n townsfolk (3) sent to the nearest line (docs/counters.md)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
		{
			ULyudCounterService* C = CounterOf(W);
			if (!C)
			{
				return;
			}
			if (Args.Num() > 0 && Args[0] == TEXT("crowd"))
			{
				C->Crowd(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 3);
				return;
			}
			UE_LOG(LogLyudCounter, Display, TEXT("%s"), *C->Status());
		}));

#if __has_include("Dev/LyudDev.h")
	LyudDev::FAutoAction GDevCrowd(TEXT("counters.crowd"), TEXT("counters"), TEXT("dev.action.counters.crowd"),
		[](UWorld* W) { if (ULyudCounterService* C = CounterOf(W)) { C->Crowd(3); } });
	LyudDev::FAutoAction GDevStatus(TEXT("counters.status"), TEXT("counters"), TEXT("dev.action.counters.status"),
		[](UWorld* W) { if (ULyudCounterService* C = CounterOf(W)) { UE_LOG(LogLyudCounter, Display, TEXT("%s"), *C->Status()); } });
#endif
}

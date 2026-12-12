// The pursuits of the people's life in the game (docs/town_pursuits.md): the console and developer mode's hooks for what
// Private/People/PeoplePursuits.cpp works out (things carried, errands for them, the circles, onlookers).
// Nothing here ticks: the life itself runs them (FWorld::Step); the crumbs thrown to the birds are
// UPeopleLifeSubsystem::RefreshMorsels'.
#include "People/PeopleLife.h"

#include "PeopleSim.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#endif

namespace LyudTownPursuitsLocal
{
	namespace LP = LyudPeople;

	LP::FWorld* PursuitSimOf(UWorld* World)
	{
		const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		return People ? People->GetSim() : nullptr;
	}

	/** The townsperson up and about nearest the player (within 80 m) who fits, -1 none. */
	template <typename TFits>
	int32 NearestWho(UWorld* World, const LP::FWorld& S, TFits Fits)
	{
		const APawn* Hero = UGameplayStatics::GetPlayerPawn(World, 0);
		if (!Hero)
		{
			return -1;
		}
		const FVector At = Hero->GetActorLocation() * 0.01;
		const LP::V3 Here((float)At.X, (float)At.Y, (float)At.Z);
		int32 Best = -1;
		float BestD = 80.f;
		for (const LP::FPerson& P : S.People)
		{
			if (!P.bTown || P.StayCycle > 0 || P.Home < 0 || P.Pose == LP::EPose::Hidden || P.Pose == LP::EPose::Sleep || S.InsideShell(P) || !Fits(P))
			{
				continue;
			}
			const float D = (P.Pos - Here).Len2D();
			if (D < BestD)
			{
				BestD = D;
				Best = P.Id;
			}
		}
		return Best;
	}

	void PursuitReport(UWorld* World)
	{
		const LP::FWorld* S = PursuitSimOf(World);
		if (!S)
		{
			return;
		}
		FString Line = FString::Printf(TEXT("TownPursuits: day %d:"), S->ThingsDay);
		for (int32 T = 0; T < (int32)S->Things.size(); T++)
		{
			int32 Have = 0, Due = 0;
			for (const LP::FPerson& P : S->People)
			{
				Have += P.Things[T] ? 1 : 0;
				Due += S->ThingDue(P, T) ? 1 : 0;
			}
			Line += FString::Printf(TEXT(" %hs %d (%d due)"), S->Things[(size_t)T].Id.c_str(), Have, Due);
		}
		int32 Watching = 0;
		for (const LP::FPerson& P : S->People)
		{
			Watching += P.WatchFor > 0.f ? 1 : 0;
		}
		Line += FString::Printf(TEXT("; %d got, %d used, %d errands for a want, %d stops to watch (%d now)"), S->Gots, S->Useds, S->Wants, S->Watches, Watching);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Line);
		for (const LP::FWorld::FCircle& C : S->Circles)
		{
			int32 There = 0;
			for (const int Who : C.People)
			{
				const LP::FPerson& P = S->People[(size_t)Who];
				There += P.Activity == P.CircleAct && P.Place == P.CirclePlace ? 1 : 0;
			}
			UE_LOG(LogTemp, Warning, TEXT("TownPursuits: circle %hs: %hs at %hs, days mask %d at %.2f, %d members (%d at it now)"), C.Id.c_str(), C.Activity.c_str(),
				C.PlaceId.c_str(), C.Days, C.Hour, (int32)C.People.size(), There);
		}
		const int32 Near = NearestWho(World, *S, [](const LP::FPerson&) { return true; });
		if (Near >= 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("TownPursuits: nearest %hs: %hs"), S->People[(size_t)Near].Key.c_str(), S->DescribeThings(Near).c_str());
		}
	}

	/** The nearest townsperson gets bread and goes to feed the birds. */
	void FeedNow(UWorld* World)
	{
		LP::FWorld* S = PursuitSimOf(World);
		const int32 Near = S ? NearestWho(World, *S, [](const LP::FPerson& P) { return P.Age >= 7; }) : -1;
		if (Near < 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("TownPursuits: nobody near"));
			return;
		}
		S->GiveThing(S->People[(size_t)Near], S->ThingId("bread"), 2);
		const bool bOk = S->Order(Near, "feed_birds");
		UE_LOG(LogTemp, Warning, TEXT("TownPursuits: %hs feeds the birds: %hs"), S->People[(size_t)Near].Key.c_str(), bOk ? S->Describe(Near).c_str() : "no bench free");
	}

	/** The nearest townsperson without bread wants to feed the birds: the errand first (the life's own choice is forced by
	 *  ordering the errand and keeping the want). */
	void ErrandNow(UWorld* World)
	{
		LP::FWorld* S = PursuitSimOf(World);
		const int32 Bread = S ? S->ThingId("bread") : -1;
		const int32 Near = Bread >= 0 ? NearestWho(World, *S, [Bread](const LP::FPerson& P) { return P.Age >= 7 && !P.Things[Bread]; }) : -1;
		if (Near < 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("TownPursuits: nobody near without bread"));
			return;
		}
		const bool bOk = S->Order(Near, "buy_bread");
		LP::FPerson& P = S->People[(size_t)Near];
		P.IntentAct = S->FindActivity("feed_birds");
		P.IntentUntil = S->Time + 4.0 * 3600.0;
		UE_LOG(LogTemp, Warning, TEXT("TownPursuits: %hs goes for bread, then the birds: %hs"), P.Key.c_str(), bOk ? S->Describe(Near).c_str() : "no shop open");
	}

	/** The circle whose place is nearest the player meets now. */
	void CircleNow(UWorld* World)
	{
		LP::FWorld* S = PursuitSimOf(World);
		const APawn* Hero = UGameplayStatics::GetPlayerPawn(World, 0);
		if (!S || !Hero || S->Circles.empty())
		{
			return;
		}
		const FVector At = Hero->GetActorLocation() * 0.01;
		const LP::V3 Here((float)At.X, (float)At.Y, (float)At.Z);
		int32 Best = -1;
		float BestD = 1e9f;
		for (int32 C = 0; C < (int32)S->Circles.size(); C++)
		{
			const int Place = S->FindPlace(S->Circles[(size_t)C].PlaceId);
			const float D = Place >= 0 ? (S->Places[(size_t)Place].Portal - Here).Len2D() : 1e9f;
			if (D < BestD && !S->Circles[(size_t)C].People.empty())
			{
				BestD = D;
				Best = C;
			}
		}
		if (Best < 0)
		{
			return;
		}
		const LP::FWorld::FCircle& C = S->Circles[(size_t)Best];
		int32 Sent = 0;
		for (const int Who : C.People)
		{
			Sent += S->Order(Who, C.Activity, C.PlaceId) ? 1 : 0;
		}
		UE_LOG(LogTemp, Warning, TEXT("TownPursuits: circle %hs meets now at %hs: %d of %d on their way"), C.Id.c_str(), C.PlaceId.c_str(), Sent, (int32)C.People.size());
	}
}

static FAutoConsoleCommandWithWorldAndArgs GPeopleThings(TEXT("lyud.People.Things"),
	TEXT("lyud.People.Things [key [thing [n]]]: what somebody carries, their want and their circle (docs/town_pursuits.md); with a thing (bread book flowers catch sweet), gives them n of it (1; 0 takes it away). No key: the town's count and the circles."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		using namespace LyudTownPursuitsLocal;
		const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
		LP::FWorld* S = PursuitSimOf(World);
		if (!People || !S)
		{
			return;
		}
		if (Args.Num() == 0)
		{
			PursuitReport(World);
			return;
		}
		const int32 Id = People->FindPerson(Args[0]);
		if (Id < 0 || Id >= (int32)S->People.size())
		{
			UE_LOG(LogTemp, Warning, TEXT("TownPursuits: nobody called %s"), *Args[0]);
			return;
		}
		if (Args.Num() > 1)
		{
			const int32 Thing = S->ThingId(TCHAR_TO_UTF8(*Args[1]));
			const int32 N = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1;
			if (Thing < 0)
			{
				UE_LOG(LogTemp, Warning, TEXT("TownPursuits: no thing called %s"), *Args[1]);
			}
			else if (N > 0)
			{
				S->GiveThing(S->People[(size_t)Id], Thing, N);
			}
			else
			{
				S->TakeThing(S->People[(size_t)Id], Thing, 9);
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("TownPursuits: %s: %hs"), *Args[0], S->DescribeThings(Id).c_str());
	}));

#if __has_include("Dev/LyudDev.h")
namespace LyudTownPursuitsLocal
{
	LyudDev::FAutoAction GDevPursuitReport(TEXT("pursuits.report"), TEXT("pursuits"), TEXT("dev.action.pursuits.report"), [](UWorld* W) { PursuitReport(W); });
	LyudDev::FAutoAction GDevPursuitFeed(TEXT("pursuits.feed"), TEXT("pursuits"), TEXT("dev.action.pursuits.feed"), [](UWorld* W) { FeedNow(W); });
	LyudDev::FAutoAction GDevPursuitErrand(TEXT("pursuits.errand"), TEXT("pursuits"), TEXT("dev.action.pursuits.errand"), [](UWorld* W) { ErrandNow(W); });
	LyudDev::FAutoAction GDevPursuitCircle(TEXT("pursuits.circle"), TEXT("pursuits"), TEXT("dev.action.pursuits.circle"), [](UWorld* W) { CircleNow(W); });
}
#endif

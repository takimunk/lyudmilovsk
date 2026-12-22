// The weekend fair with a friend (docs/weekend_fair.md "With a friend", docs/friends.md): a friend's invitation (the rules:
// LyudFriends::FModel::Step, FairNow, Fair) comes true here. While the fair is open at their hour the friend waits on the
// lane by the cash booth; when he comes up they meet (the bond grows as at an outing, the diary notes it), then keep to his
// side down the lane (the life's activity wfair_with, ordered at the friend spot nearest him), take the next seat when he
// boards the chain swing or the boats (seat 1, next to his seat 0 / across his boat: wfair_with_chain, wfair_with_boats,
// the rides carry them through ALyudFunfair's seat carriers), sit beside him at the long table with a candy apple and give
// him one (wfair_with_table), and talk: the lane, the garlands coming on, the rides, his prize (OnGameEvent), goodbye.
// Their words are town-talk sets on = friend_fair_* (tools/barks/lines/13_friends.txt). Looked at once a second.
#include "People/LyudFriends.h"
#include "LyudStr.h"

#include "Friends.h"
#include "PeopleSim.h"
#include "City/LyudCityThings.h"
#include "City/LyudFunfair.h"
#include "Engine/World.h"
#include "HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudSimUnits.h"
#include "LyudText.h"
#include "People/PeopleLife.h"
#include "UI/LyudQuests.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudFriendsFair, Log, All);

namespace LyudFriendsFairImpl
{
	/** He meets them this near (cm). */
	constexpr double FairMeetNear = 600.0;
	/** They are sent to his side again when farther than this and he has moved this far since the last time (cm). */
	constexpr double FairKeepNear = 350.0;
	constexpr double FairResend = 300.0;
	/** He stands at a ride's gate this near (cm): they come to take the next seat. */
	constexpr double FairGateNear = 180.0;
	/** They follow to a ride, or to the table, from this near (cm). */
	constexpr double FairFollowNear = 2500.0;
	/** He left them behind this far (cm): the outing is over. */
	constexpr double FairLostFar = 15000.0;
	/** Their lines only this near him (cm). */
	constexpr double FairSayNear = 900.0;
	const TCHAR* const FairLane = TEXT("P-WFAIR");
	const TCHAR* const FairBooth = TEXT("P-WFAIR-CASH");
	const TCHAR* const FairChain = TEXT("P-WFAIR-CHAIN");
	const TCHAR* const FairBoats = TEXT("P-WFAIR-BOATS");
	const TCHAR* const FairTable = TEXT("P-WFAIR-TABLE/");
}

void ULyudFriends::FairFriends(TArray<FString>& Out) const
{
	Out.Reset();
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	if (!S || !Model)
	{
		return;
	}
	for (const auto& KV : Model->Bonds)
	{
		if (Model->Level(KV.first) < Model->Data.R.FairLevel)
		{
			continue;
		}
		const FString Key = LyudStr::Str(KV.first);
		const int32 Id = PersonOf(Key);
		if (Id < 0 || Id >= (int32)S->People.size() || !Life->IsTownsperson(Id))
		{
			continue;
		}
		// (whoever works on Saturday or Sunday, the fair's crew among them, has no weekend for it)
		bool bWeekendDuty = false;
		for (const LyudPeople::FDuty& D : S->People[(size_t)Id].Duties)
		{
			bWeekendDuty = bWeekendDuty || ((D.Days >> 5) & 3) != 0;
		}
		if (!bWeekendDuty)
		{
			Out.Add(Key);
		}
	}
}

void ULyudFriends::EndFair(bool bBye)
{
	if (bBye && FairPerson >= 0)
	{
		SayEvent(FairPerson, TEXT("friend_fair_bye"));
	}
	if (!FairKey.IsEmpty())
	{
		UE_LOG(LogLyudFriendsFair, Display, TEXT("Friends: the fair with %s is over"), *FairKey);
	}
	// (the friend's ordered activity runs out by itself within minutes: then the life has them again)
	FairKey.Reset();
	FairPerson = -1;
	bFairMet = bFairEve = bFairLights = bFairApple = bFairTable = bFairRode = false;
	FairUntil = 0.f;
	FairAskedAt = FVector(FLT_MAX);
	FairNextLine = 0.f;
	FairRide.Reset();
}

void ULyudFriends::TickFair(AHeroCharacter* Hero)
{
	using namespace LyudFriendsFairImpl;
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	const UWorld* World = GetWorld();
	if (!S || !World || !Life->IsRunning())
	{
		return;
	}
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	const bool bOpen = Life->IsCondition(TEXT("wfair_open"));
	if (FairKey.IsEmpty())
	{
		if (!bOpen)
		{
			return;
		}
		for (const auto& KV : Model->Bonds)
		{
			const int32 Id = Model->FairNow(KV.first, Day, Hour) ? PersonOf(LyudStr::Str(KV.first)) : -1;
			if (Id < 0)
			{
				continue;
			}
			EndFair(false);
			FairKey = LyudStr::Str(KV.first);
			FairPerson = Id;
			bFairEve = KV.second.FairHour >= 18;
			FairUntil = (float)KV.second.FairHour + 2.5f;
			Toast(LyudText::Get(TEXT("friends.fair.toast"), { FStringFormatArg(NameOf(FairKey).ToString()) }));
			UE_LOG(LogLyudFriendsFair, Display, TEXT("Friends: %s waits for the hero at the fair's cash booth"), *FairKey);
			break;
		}
		if (FairKey.IsEmpty())
		{
			return;
		}
	}
	int32 Act = -1;
	bool bDoing = false;
	EPersonPose Pose = EPersonPose::Stand;
	FVector At;
	if (!Life->GetActivityState(FairPerson, Act, bDoing, Pose, At))
	{
		EndFair(false);
		return;
	}
	const FVector HeroAt = Hero->GetActorLocation();
	const double Dist = FVector::Dist2D(At, HeroAt);
	if (!bOpen || Hour >= FairUntil || Hour < FairUntil - 4.f)
	{
		EndFair(bFairMet && Dist < FairSayNear);
		return;
	}
	const float Now = (float)World->GetTimeSeconds();
	const int32 ActWith = Life->FindActivity(TEXT("wfair_with"));
	const int32 ActChain = Life->FindActivity(TEXT("wfair_with_chain"));
	const int32 ActBoats = Life->FindActivity(TEXT("wfair_with_boats"));
	if (ActWith < 0)
	{
		return;     // (an activities.json without the fair's rows)
	}
	if (!bFairMet)
	{
		// they wait on the lane by the cash booth until he comes up
		const int32 Booth = S->FindPlace(LyudStr::Std(FairBooth));
		if (Act != ActWith && Booth >= 0)
		{
			Life->OrderNear(FairPerson, TEXT("wfair_with"), FairLane, LyudSimUnits::ToUE(S->Places[(size_t)Booth].Portal));
		}
		if (Dist < FairMeetNear)
		{
			bFairMet = true;
			Grew(FairKey, Model->Fair(LyudStr::Std(FairKey), Day));
			Life->ReactManner(FairPerson, TEXT("wave"), 2.6f);
			SayEvent(FairPerson, TEXT("friend_fair_meet"));
			if (ULyudQuests* Quests = ULyudQuests::Get(this))
			{
				Quests->AddNote(bFairEve ? TEXT("friends.fair.diary.eve") : TEXT("friends.fair.diary.day"), { TEXT("@npc.") + FairKey + TEXT(".name") });
			}
			FairNextLine = Now + 35.f;
			UE_LOG(LogLyudFriendsFair, Display, TEXT("Friends: the hero met %s at the fair"), *FairKey);
		}
		return;
	}
	if (Dist > FairLostFar)
	{
		Toast(LyudText::Get(TEXT("friends.fair.left"), { FStringFormatArg(NameOf(FairKey).ToString()) }));
		EndFair(false);
		return;
	}
	// the garlands come on: said at once, wherever they are with him
	if (!bFairLights && Dist < FairSayNear && Life->IsCondition(TEXT("wfair_eve")))
	{
		bFairLights = SayEvent(FairPerson, TEXT("friend_fair_lights"));
		FairNextLine = FMath::Max(FairNextLine, Now + 30.f);
	}
	// the rides: at a gate or aboard, they take the seat next to his
	const ULyudFunfairSubsystem* Rides = ULyudFunfairSubsystem::Get(this);
	const ALyudFunfair* Fair = Rides ? Rides->Fair() : nullptr;
	const FString Aboard = Fair ? Fair->HeroRidePlace() : FString();
	const FString RideNow = !Aboard.IsEmpty() ? Aboard : (Fair ? Fair->RideGateNear(HeroAt, FairGateNear) : FString());
	bFairRode = bFairRode || (!Aboard.IsEmpty() && Aboard == FairRide);
	if (RideNow == FairChain || RideNow == FairBoats)
	{
		if (FairRide != RideNow && Dist < FairFollowNear)
		{
			const bool bChain = RideNow == FairChain;
			if (Life->Order(FairPerson, bChain ? TEXT("wfair_with_chain") : TEXT("wfair_with_boats"), RideNow))
			{
				FairRide = RideNow;
				bFairRode = false;
				SayEvent(FairPerson, bChain ? TEXT("friend_fair_chain") : TEXT("friend_fair_boats"));
			}
		}
		return;
	}
	if (!FairRide.IsEmpty())
	{
		// he is off (or walked away from the gate): they stay in their seat while it is theirs (never stepping off a turning ride)
		if ((Act == ActChain || Act == ActBoats) && Pose == EPersonPose::Sit)
		{
			return;
		}
		if (bFairRode && Dist < FairSayNear)
		{
			SayEvent(FairPerson, TEXT("friend_fair_rode"));
			FairNextLine = FMath::Max(FairNextLine, Now + 30.f);
		}
		FairRide.Reset();
		bFairRode = false;
		FairAskedAt = FVector(FLT_MAX);
	}
	// the long table: they sit down beside him and share a candy apple
	const ULyudCityThings* City = ULyudCityThings::Get(this);
	if (City && City->IsSittingOnThing() && City->SeatedThingId().StartsWith(FairTable))
	{
		if (!bFairTable)
		{
			bFairTable = true;
			Life->SyncHeroSeat();       // (his own seat at the table held first: she sits beside him, not in him)
			if (Dist < FairFollowNear && Life->SitBeside(FairPerson, HeroAt - FVector(0.0, 0.0, 45.0), 260.f, 12.f))
			{
				SayEvent(FairPerson, TEXT("friend_fair_table"));
				if (!bFairApple)
				{
					bFairApple = true;
					if (ULyudInventory* Inv = ULyudInventory::Get(this))
					{
						Inv->Add(FName(TEXT("candy_apple")), 1, false);
					}
					Toast(LyudText::Get(TEXT("friends.fair.apple"), { FStringFormatArg(NameOf(FairKey).ToString()) }));
				}
				FairNextLine = FMath::Max(FairNextLine, Now + 40.f);
			}
		}
		return;
	}
	if (bFairTable)
	{
		bFairTable = false;
		FairAskedAt = FVector(FLT_MAX);
	}
	// along the lane at his side: the friend spot nearest him, again when he has walked on
	if (Act != ActWith || (Dist > FairKeepNear && FVector::Dist2D(HeroAt, FairAskedAt) > FairResend))
	{
		if (Life->OrderNear(FairPerson, TEXT("wfair_with"), FairLane, HeroAt))
		{
			FairAskedAt = HeroAt;
		}
	}
	if (Now >= FairNextLine && Dist < FairSayNear)
	{
		SayEvent(FairPerson, TEXT("friend_fair_walk"));
		FairNextLine = Now + FMath::FRandRange(45.f, 80.f);
	}
}

void ULyudFriends::OnGameEvent(const UObject* WorldContext, FName Event, const FString& Target)
{
	// his prize at the hoopla, the cans or the wheel of luck (the act's "win": wf_rings, wf_cans, wf_luck)
	if (Event != TEXT("win") || !Target.StartsWith(TEXT("wf_")))
	{
		return;
	}
	ULyudFriends* F = Get(WorldContext);
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(WorldContext);
	const APawn* Hero = WorldContext ? UGameplayStatics::GetPlayerPawn(WorldContext, 0) : nullptr;
	int32 Act = -1;
	bool bDoing = false;
	EPersonPose Pose = EPersonPose::Stand;
	FVector At;
	if (F && Life && Hero && F->FairPerson >= 0 && F->bFairMet && Life->GetActivityState(F->FairPerson, Act, bDoing, Pose, At)
		&& FVector::Dist2D(At, Hero->GetActorLocation()) < 1500.0)
	{
		F->SayEvent(F->FairPerson, TEXT("friend_fair_win"));
	}
}

bool ULyudFriends::DevFairNow(const FString& Key)
{
	if (!bLoaded)
	{
		return false;
	}
	FString Who = Key;
	if (Who.IsEmpty())
	{
		// the closest friend the life has
		TArray<FString> Can;
		FairFriends(Can);
		int32 Best = -1;
		for (const FString& K : Can)
		{
			const LyudFriends::FBond* B = Model->Find(LyudStr::Std(K));
			if (B && B->Points > Best)
			{
				Best = B->Points;
				Who = K;
			}
		}
	}
	if (Who.IsEmpty() || PersonOf(Who) < 0)
	{
		return false;
	}
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	EndFair(false);
	Model->DevFairNow(LyudStr::Std(Who), Day, (int32)Hour);
	FairClock = 0.f;
	return true;
}

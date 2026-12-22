#include "People/LyudFriends.h"
#include "People/LyudCircles.h"
#include "Audio/LyudSoundscape.h"
#include "LyudMath.h"
#include "LyudStr.h"

#include "Friends.h"
#include "MiniJson.h"
#include "PeopleManners.h"
#include "PeopleSim.h"
#include "TownChat.h"
#include "City/LyudCityThings.h"
#include "City/SLyudCityPage.h"
#include "CollisionQueryParams.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Festival/LyudFestival.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Garden/LyudGarden.h"
#include "Letters/LyudLetters.h"
#include "LyudGameMenu.h"
#include "LyudGoodsItem.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NpcDialogue.h"
#include "People/PeopleLife.h"
#include "People/LyudHandOff.h"
#include "People/TownTalk.h"
#include "Plants/GameCalendar.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudLeaveKey.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#define LYUD_FRIENDS_DEV 1
#else
#define LYUD_FRIENDS_DEV 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLyudFriends, Log, All);

namespace LyudFriendsImpl
{
	/** A gift is offered to a townsperson this near (cm) and this near the middle of the view (cos). */
	constexpr double GiftReach = 190.0;
	constexpr double GiftCone = 0.94;
	/** A friend waves first from this far (cm) and no nearer than this (nearer they simply greet). */
	constexpr double WaveFar = 2200.0;
	constexpr double WaveNear = 500.0;
	/** His card is mentioned by somebody this near (cm). */
	constexpr double CardNear = 600.0;
	/** A friend comes to his bench from this far (cm). */
	constexpr double BenchFar = 6000.0;
	/** A family's outing counts when the hero is this near one of them (cm). */
	constexpr double OutingNear = 3000.0;
	/** A host's home: his visit counts within this of the chair at their table (cm). */
	constexpr double VisitNear = 1000.0;
	constexpr int32 PageSize = 9;

}

using namespace LyudFriendsImpl;

ULyudFriends::ULyudFriends() = default;
ULyudFriends::~ULyudFriends() = default;

ULyudFriends* ULyudFriends::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudFriends>() : nullptr;
}

void ULyudFriends::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Model = MakePimpl<LyudFriends::FModel>();
	TalkData = MakePimpl<LyudTownChat::FData>();
	TalkNow = MakePimpl<LyudTownChat::FTalk>();
	Load();
	LoadTalk();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Friends"), this);
		Saves->OnNewGame.AddWeakLambda(this, [this]()
		{
			EndMode();
			if (Model)
			{
				Model->Reset();
			}
			Saved.Reset();
			WavedToday.Reset();
			CardSaid.Reset();
			GiftSaid.Reset();
			NearDay = -1;
		});
	}
}

void ULyudFriends::Deinitialize()
{
	// the level is going (a load or a new game from the menu over a tea): the tea is not counted or written in the diary
	// (ULyudQuests outlives the level), it is only put away
	TeaAsked.Reset();
	EndMode();
	SetPrompt(-1);
	// (the save subsystem outlives the level: its hook to this one goes with it)
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnNewGame.RemoveAll(this);
	}
	Super::Deinitialize();
}

void ULyudFriends::Load()
{
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("PeopleData/friends.json");
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		UE_LOG(LogLyudFriends, Warning, TEXT("Friends: %s not found: no friends"), *File);
		return;
	}
	std::string Error;
	if (!Model->Data.Load(LyudStr::Std(Text), Error))
	{
		UE_LOG(LogLyudFriends, Warning, TEXT("Friends: %s"), *LyudStr::Str(Error));
		return;
	}
	bLoaded = true;
	UE_LOG(LogLyudFriends, Display, TEXT("Friends: %d hosts, %d gifts, %d nicknames"), (int32)Model->Data.Hosts.size(), (int32)Model->Data.Gifts.size(),
		(int32)Model->Data.Nicknames.size());
	if (bSavedPending)
	{
		bSavedPending = false;
		OnGameLoaded_Implementation();
	}
}

void ULyudFriends::OnGameSaving_Implementation()
{
	if (!bLoaded || !Model)
	{
		return;
	}
	std::map<std::string, std::string> Out;
	Model->Save(Out);
	Saved.Reset();
	for (const std::pair<const std::string, std::string>& KV : Out)
	{
		Saved.Add(LyudStr::Str(KV.first), LyudStr::Str(KV.second));
	}
}

void ULyudFriends::OnGameLoaded_Implementation()
{
	EndMode();
	if (!bLoaded)
	{
		bSavedPending = true;
		return;
	}
	std::map<std::string, std::string> In;
	for (const TPair<FString, FString>& KV : Saved)
	{
		In[LyudStr::Std(KV.Key)] = LyudStr::Std(KV.Value);
	}
	Model->LoadState(In);
	// (WavedToday, CardSaid, GiftSaid and NearDay are the save's own: read with Saved before this)
	BenchFriend = -1;
	EndFair(false);
}

// --- who is who ----------------------------------------------------------------------------------------------------------

int32 ULyudFriends::Today(float* Hour, int32* Weekday) const
{
	const FDateTime N = UGameCalendar::NowIn(GetWorld());
	if (Hour)
	{
		*Hour = (float)N.GetHour() + (float)N.GetMinute() / 60.f;
	}
	if (Weekday)
	{
		*Weekday = ((int32)N.GetDayOfWeek() + 7) % 7;     // EDayOfWeek: Monday = 0
	}
	return LyudMath::DaysOf(N);
}

FString ULyudFriends::KeyOf(int32 PersonId) const
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	return S && PersonId >= 0 && PersonId < (int32)S->People.size() ? LyudStr::Str(S->People[(size_t)PersonId].Key) : FString();
}

int32 ULyudFriends::PersonOf(const FString& Key) const
{
	if (const int32* Id = PersonIds.Find(Key))
	{
		return *Id;
	}
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	if (!Life || !Life->IsRunning())
	{
		return -1;
	}
	const int32 Id = Life->FindPerson(Key);
	PersonIds.Add(Key, Id);
	return Id;
}

FText ULyudFriends::NameOf(const FString& Key) const
{
	if (const LyudFriends::FHost* H = Model ? Model->Data.HostByKey(LyudStr::Std(Key)) : nullptr)
	{
		if (H->Person.empty())
		{
			return LyudText::Get(LyudStr::Str(H->Name));
		}
	}
	const int32 Id = PersonOf(Key);
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	return Life && Id >= 0 ? Life->GetDisplayName(Id) : LyudText::Get(FString::Printf(TEXT("npc.%s.name"), *Key));
}

bool ULyudFriends::WhoOf(const FString& Key, LyudFriends::FWho& Out) const
{
	Out = LyudFriends::FWho();
	Out.Key = LyudStr::Std(Key);
	Out.bHost = Model && Model->Data.HostByKey(Out.Key) != nullptr;
	const int32 Id = PersonOf(Key);
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	if (!S || Id < 0 || Id >= (int32)S->People.size())
	{
		Out.Age = 55;      // a host the life doesn't have: a grown-up with their own home
		return Out.bHost;
	}
	const LyudPeople::FPerson& P = S->People[(size_t)Id];
	Out.Age = P.Age;
	Out.Job = P.Occupation;
	if (const LyudPeople::FManners* M = Life->GetManners())
	{
		if (const LyudPeople::FPersona* Pe = M->PersonaOf(Id))
		{
			for (int32 B = 0; B < 16; ++B)
			{
				const char* Name = Pe->Has(1u << B) ? LyudPeople::HabitName(1u << B) : nullptr;
				if (Name && *Name)
				{
					Out.Habits.push_back(Name);
				}
			}
			Out.Warmth = Pe->Warmth;
			Out.Curiosity = Pe->Curiosity;
			Out.Tidy = Pe->Tidy;
		}
	}
	return true;
}

const char* ULyudFriends::BondWord(int32 PersonId) const
{
	return bLoaded && Model && PersonId >= 0 ? Model->BondWord(LyudStr::Std(KeyOf(PersonId))) : "";
}

FString ULyudFriends::NickOf(int32 PersonId) const
{
	const LyudFriends::FBond* B = bLoaded && Model && PersonId >= 0 ? Model->Find(LyudStr::Std(KeyOf(PersonId))) : nullptr;
	return B && !B->Nick.empty() ? LyudText::Get(TEXT("friends.nick.") + LyudStr::Str(B->Nick)).ToString() : FString();
}

void ULyudFriends::Grew(const FString& Key, int32 Added)
{
	if (Added <= 0 || !Model)
	{
		return;
	}
	// the nickname comes with being a friend: told once, on the screen
	LyudFriends::FWho Who;
	if (WhoOf(Key, Who) && Model->EnsureNick(LyudStr::Std(Key), Who))
	{
		const LyudFriends::FBond* B = Model->Find(LyudStr::Std(Key));
		Toast(LyudText::Get(TEXT("friends.know.toast"), { FStringFormatArg(NameOf(Key).ToString()),
			FStringFormatArg(LyudText::Get(TEXT("friends.nick.") + LyudStr::Str(B->Nick)).ToString()) }));
	}
}

void ULyudFriends::OnGreeted(int32 PersonId)
{
	if (bLoaded && PersonId >= 0)
	{
		const FString Key = KeyOf(PersonId);
		if (Key.IsEmpty())
		{
			return;     // nobody the life knows: no bond under an empty key (it would be saved)
		}
		Grew(Key, Model->Greeted(LyudStr::Std(Key), Today()));
		// a friend hands him a seed packet now and then if he keeps a bed (docs/allotment.md)
		if (ULyudGarden* Garden = ULyudGarden::Get(this))
		{
			Garden->OnFriendGreeted(PersonId, Model->Level(LyudStr::Std(Key)));
		}
	}
}

void ULyudFriends::OnHeard(int32 PersonId)
{
	if (bLoaded && PersonId >= 0)
	{
		const FString Key = KeyOf(PersonId);
		if (Key.IsEmpty())
		{
			return;
		}
		Grew(Key, Model->Heard(LyudStr::Std(Key), Today()));
	}
}

void ULyudFriends::OnCircle(int32 PersonId)
{
	if (bLoaded && PersonId >= 0)
	{
		const FString Key = KeyOf(PersonId);
		if (!Key.IsEmpty())
		{
			Grew(Key, Model->Circle(LyudStr::Std(Key), Today()));
		}
	}
}

void ULyudFriends::OnCardDelivered(const FString& To)
{
	if (!bLoaded)
	{
		return;
	}
	// a correspondent of the open homes is their host's bond
	FString Key = To;
	for (const LyudFriends::FHost& H : Model->Data.Hosts)
	{
		if (!H.Correspondent.empty() && LyudStr::Str(H.Correspondent) == To)
		{
			Key = LyudStr::Str(H.Key());
		}
	}
	Grew(Key, Model->Card(LyudStr::Std(Key), Today()));
	CardSaid.Remove(Key);
}

void ULyudFriends::Toast(const FText& Text) const
{
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(Text);
	}
}

bool ULyudFriends::SayEvent(int32 PersonId, FName Event)
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	FPersonInfo Info;
	if (!Life || !Talk || !Life->GetPerson(PersonId, Info) || !IsValid(Info.Actor.Get()) || Info.Actor->IsHidden())
	{
		return false;
	}
	return Talk->SayEvent(Info.Actor.Get(), Event, PersonId);
}

// --- the tick ------------------------------------------------------------------------------------------------------------

void ULyudFriends::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !bLoaded || !Model)
	{
		return;
	}
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	StepClock -= DeltaTime;
	if (StepClock <= 0.f)
	{
		StepClock = 2.f;
		StepInvites();
		StepQuests();
		if (Hero)
		{
			TickVisits(Hero);
			TickOuting(Hero);
			TickFestival(Hero);
		}
	}
	if (Hero)
	{
		NearClock -= DeltaTime;
		if (NearClock <= 0.f)
		{
			NearClock = 0.5f;
			TickNear(Hero);
		}
		BenchClock -= DeltaTime;
		if (BenchClock <= 0.f)
		{
			BenchClock = 1.f;
			TickBench(Hero);
		}
		FairClock -= DeltaTime;
		if (FairClock <= 0.f)
		{
			FairClock = 1.f;
			TickFair(Hero);
		}
	}
	if (Mode != EMode::None)
	{
		SetPrompt(-1);
		TickMode(PC, DeltaTime);
		return;
	}
	if (Hero)
	{
		TickTeaChair(Hero);
		TickOffer(Hero, PC);
	}
	else
	{
		// no hero (he flies as a bird): a gift's prompt left up would stay on the screen and keep the others' E away
		SetPrompt(-1);
	}
}

void ULyudFriends::StepInvites()
{
	float Hour = 12.f;
	int32 Weekday = 0;
	const int32 Day = Today(&Hour, &Weekday);
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	// the families of the close friends: their weekend outings as the life has them
	std::map<std::string, LyudFriends::FOutingInfo> Outings;
	if (S)
	{
		for (const auto& KV : Model->Bonds)
		{
			if (Model->Level(KV.first) < Model->Data.R.OutingLevel)
			{
				continue;
			}
			const int32 Id = PersonOf(LyudStr::Str(KV.first));
			if (Id < 0 || Id >= (int32)S->People.size())
			{
				continue;
			}
			const LyudPeople::FPerson& P = S->People[(size_t)Id];
			if (P.OutingAct >= 0 && P.OutingAct < (int32)S->Activities.size())
			{
				Outings[KV.first] = { S->Activities[(size_t)P.OutingAct].Id, P.OutingDay, P.OutingHour };
			}
		}
	}
	// the friends who can come to the weekend fair with him
	TArray<FString> FairOk;
	FairFriends(FairOk);
	std::set<std::string> FairKeys;
	for (const FString& K : FairOk)
	{
		FairKeys.insert(LyudStr::Std(K));
	}
	ULyudLetters* Letters = ULyudLetters::Get(this);
	for (const LyudFriends::FInvite& I : Model->Step(Day, Hour, Weekday, Outings, FairKeys))
	{
		const FString Key = LyudStr::Str(I.Key);
		const int32 Ahead = I.Day - Day;
		const FString DayKey = Ahead == 0 ? FString(TEXT("@friends.day.today")) : (Ahead == 1 ? FString(TEXT("@friends.day.tomorrow"))
			: FString::Printf(TEXT("@friends.day.in.%d"), ((Weekday + Ahead) % 7 + 7) % 7));
		const FString Time = FString::Printf(TEXT("%d:%02d"), I.Hour, I.Minute);
		TArray<FString> Args = { DayKey, Time };
		FString From = LyudStr::Str(I.From);
		if (I.Kind == "outing" || I.Kind == "fair")
		{
			Args.Add(TEXT("@npc.") + Key + TEXT(".name"));
			From = Key;
		}
		const FString Id = FString::Printf(TEXT("friend:%s:%s:%d"), *LyudStr::Str(I.Kind), *Key, I.Day);
		const bool bPosted = Letters && Letters->PostTownLetter(Id, From, LyudStr::Str(I.Body), Args);
		UE_LOG(LogLyudFriends, Display, TEXT("Friends: %s invitation from %s for day %d at %s (%s)"), *LyudStr::Str(I.Kind), *Key, I.Day, *Time,
			bPosted ? TEXT("posted") : TEXT("no post"));
	}
}

void ULyudFriends::StepQuests()
{
	const ULyudQuests* Quests = ULyudQuests::Get(this);
	if (!Quests)
	{
		return;
	}
	// the hosts' home quests (ten) asked of the quests, not every finished quest's name made into two strings and matched
	// against the hosts every 2 s; a quest two hosts share counts for the first of them, as HostByQuest had it
	const std::vector<LyudFriends::FHost>& Hosts = Model->Data.Hosts;
	if (HostQuests.Num() != (int32)Hosts.size())
	{
		HostQuests.Reset();
		for (const LyudFriends::FHost& H : Hosts)
		{
			HostQuests.Add(!H.Quest.empty() && Model->Data.HostByQuest(H.Quest) == &H ? FName(*LyudStr::Str(H.Quest)) : NAME_None);
		}
	}
	const int32 Day = Today();
	for (int32 I = 0; I < HostQuests.Num(); ++I)
	{
		if (!HostQuests[I].IsNone() && Quests->State(HostQuests[I]) == ELyudQuestState::Done)
		{
			const LyudFriends::FHost& H = Hosts[(size_t)I];
			Grew(LyudStr::Str(H.Key()), Model->QuestDone(H.Key(), H.Quest, Day));
		}
	}
}

void ULyudFriends::TickVisits(AHeroCharacter* Hero)
{
	const FVector At = Hero->GetActorLocation();
	const int32 Day = Today();
	for (const LyudFriends::FHost& H : Model->Data.Hosts)
	{
		const FVector Chair(H.ChairAt[0], H.ChairAt[1], H.ChairAt[2]);
		if (FVector::DistSquared2D(At, Chair) < FMath::Square(VisitNear) && FMath::Abs(At.Z - Chair.Z) < 300.0)
		{
			Grew(LyudStr::Str(H.Key()), Model->Visited(H.Key(), Day));
		}
	}
}

void ULyudFriends::TickNear(AHeroCharacter* Hero)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	if (!Life || !Life->IsRunning())
	{
		return;
	}
	const int32 Day = Today();
	if (Day != NearDay)
	{
		NearDay = Day;
		WavedToday.Reset();
	}
	const FVector HeroAt = Hero->GetActorLocation();
	const FVector Look = Hero->GetControlRotation().Vector().GetSafeNormal2D();
	for (const auto& KV : Model->Bonds)
	{
		const int32 L = Model->Level(KV.first);
		if (L < 1)
		{
			continue;
		}
		const FString Key = LyudStr::Str(KV.first);
		const int32 Id = PersonOf(Key);
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector At;
		if (Id < 0 || !Life->GetActivityState(Id, Act, bDoing, Pose, At))
		{
			continue;
		}
		const double D = FVector::Dist2D(At, HeroAt);
		if (D > WaveFar || FMath::Abs(At.Z - HeroAt.Z) > 400.0)
		{
			continue;
		}
		// his card on their shelf: mentioned the day it came and the next, once, when he is close
		if (KV.second.CardDay >= 0 && Day - KV.second.CardDay <= 1 && D < CardNear && !CardSaid.Contains(Key))
		{
			if (SayEvent(Id, TEXT("friend_card")))
			{
				CardSaid.Add(Key);
			}
			continue;
		}
		// his present remembered (on = friend_gift): the day after he gave it or the next, once, when he is close; the
		// thanks on the day itself are the gift's own line (friends.gift.*)
		if (KV.second.GiftDay >= 0 && Day - KV.second.GiftDay >= 1 && Day - KV.second.GiftDay <= 2 && D < CardNear && !GiftSaid.Contains(Key))
		{
			if (SayEvent(Id, TEXT("friend_gift")))
			{
				GiftSaid.Add(Key);
			}
			continue;
		}
		// a friend waves first from across the street (in front of him, once a day), and a good friend calls out too
		if (L >= Model->Data.R.WaveLevel && D > WaveNear && !WavedToday.Contains(Key)
			&& FVector::DotProduct((At - HeroAt).GetSafeNormal2D(), Look) > 0.5 && Pose != EPersonPose::Sleep)
		{
			if (Life->ReactManner(Id, TEXT("wave"), 2.6f))
			{
				WavedToday.Add(Key);
				if (L >= Model->Data.R.NickLevel)
				{
					SayEvent(Id, TEXT("friend_wave"));
				}
			}
		}
	}
}

void ULyudFriends::TickBench(AHeroCharacter* Hero)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const ULyudCityThings* City = ULyudCityThings::Get(this);
	const bool bSeated = Hero->IsSeated() || (City && City->IsSittingOnThing());
	// (at the fair with a friend the friend is the one who sits with him: TickFair)
	if (!Life || !Life->IsRunning() || !bSeated || Mode == EMode::Tea || (FairPerson >= 0 && bFairMet))
	{
		BenchFriend = -1;
		bBenchSat = false;
		return;
	}
	const FVector HeroAt = Hero->GetActorLocation();
	const UWorld* World = GetWorld();
	const float Now = World ? (float)World->GetTimeSeconds() : 0.f;
	if (BenchFriend >= 0)
	{
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector At;
		if (!Life->GetActivityState(BenchFriend, Act, bDoing, Pose, At) || FVector::Dist2D(At, HeroAt) > BenchFar)
		{
			BenchFriend = -1;
			return;
		}
		const bool bThere = Pose == EPersonPose::Sit && FVector::Dist2D(At, HeroAt) < 280.0;
		if (bThere && !bBenchSat)
		{
			bBenchSat = true;
			BenchLines = 0;
			BenchNextLine = Now + 2.5f;
			const FString Key = KeyOf(BenchFriend);
			Toast(LyudText::Get(TEXT("friends.bench.toast"), { FStringFormatArg(NameOf(Key).ToString()) }));
			Grew(Key, Model->Bench(LyudStr::Std(Key), Today()));
		}
		if (bBenchSat && BenchLines < 3 && Now >= BenchNextLine)
		{
			BenchLines += SayEvent(BenchFriend, TEXT("friend_bench")) ? 1 : 0;
			BenchNextLine = Now + 22.f;
		}
		return;
	}
	// a friend about (awake, not at work, not already been with him today) comes over and sits down beside him
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	if (Hour < 8.f || Hour > 21.f)
	{
		return;
	}
	// (the seat he sits on held for the life first, whatever seat it is: the friend is given the next one, not his)
	Life->SyncHeroSeat();
	for (const auto& KV : Model->Bonds)
	{
		if (Model->Level(KV.first) < Model->Data.R.BenchLevel || KV.second.BenchDay == Day)
		{
			continue;
		}
		const int32 Id = PersonOf(LyudStr::Str(KV.first));
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector At;
		if (Id < 0 || !Life->GetActivityState(Id, Act, bDoing, Pose, At) || Pose == EPersonPose::Sleep || FVector::Dist2D(At, HeroAt) > BenchFar)
		{
			continue;
		}
		FPersonInfo Info;
		if (!Life->GetPerson(Id, Info) || Info.Activity.StartsWith(TEXT("work")) || Info.Activity == TEXT("sleep") || Info.State == TEXT("away"))
		{
			continue;
		}
		if (Life->SitBeside(Id, HeroAt - FVector(0.0, 0.0, 45.0), 260.f, 15.f))
		{
			BenchFriend = Id;
			bBenchSat = false;
			UE_LOG(LogLyudFriends, Display, TEXT("Friends: %s comes to sit with the hero"), *LyudStr::Str(KV.first));
			return;
		}
	}
}

void ULyudFriends::TickFestival(AHeroCharacter* Hero)
{
	// a holiday's running part, and the hero at its venue (docs/festivals.md "The new toys")
	ULyudFestivalSubsystem* Fest = ULyudFestivalSubsystem::Get(this);
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	if (!Fest || !Life || !Fest->IsFestivalToday())
	{
		return;
	}
	const FVector HeroAt = Hero->GetActorLocation();
	FName FestId;
	for (const FLyudFestivalNow& F : Fest->ActiveFestivals())
	{
		if (F.Phase.IsNone() || F.Venue.IsNone())
		{
			continue;
		}
		const FLyudVenue V = Fest->FindVenue(F.Venue);
		if (V.bValid && FVector::Dist2D(V.Center, HeroAt) < V.Radius + OutingNear)
		{
			FestId = F.Id;
			break;
		}
	}
	if (FestId.IsNone())
	{
		return;
	}
	const int32 Day = Today();
	TArray<FString> Met;
	for (const auto& KV : Model->Bonds)
	{
		if (KV.second.FestDay == Day || Model->Level(KV.first) < Model->Data.R.FestivalLevel)
		{
			continue;
		}
		const int32 Id = PersonOf(LyudStr::Str(KV.first));
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector At;
		if (Id >= 0 && Life->GetActivityState(Id, Act, bDoing, Pose, At) && FVector::Dist2D(At, HeroAt) < OutingNear * 0.5)
		{
			Met.Add(LyudStr::Str(KV.first));
		}
	}
	for (const FString& Key : Met)
	{
		const int32 Added = Model->Festival(LyudStr::Std(Key), Day);
		if (Added <= 0)
		{
			continue;
		}
		const int32 Id = PersonOf(Key);
		Life->ReactManner(Id, TEXT("wave"), 2.6f);
		SayEvent(Id, TEXT("friend_festival"));
		Toast(LyudText::Get(TEXT("friends.festival.toast"), { FStringFormatArg(NameOf(Key).ToString()), FStringFormatArg(ULyudFestivalSubsystem::FestivalName(FestId).ToString()) }));
		if (ULyudQuests* Quests = ULyudQuests::Get(this))
		{
			Quests->AddNote(TEXT("friends.festival.diary"), { TEXT("@npc.") + Key + TEXT(".name"), TEXT("@festival.") + FestId.ToString() + TEXT(".name") });
		}
		Grew(Key, Added);
	}
}

void ULyudFriends::TickOuting(AHeroCharacter* Hero)
{
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	if (!S)
	{
		return;
	}
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	const FVector HeroAt = Hero->GetActorLocation();
	TArray<FString> Joined;
	for (const auto& KV : Model->Bonds)
	{
		if (KV.second.OutingDay != Day)
		{
			continue;
		}
		const int32 Id = PersonOf(LyudStr::Str(KV.first));
		if (Id < 0 || Id >= (int32)S->People.size())
		{
			continue;
		}
		const LyudPeople::FPerson& P = S->People[(size_t)Id];
		if (P.OutingAct < 0 || P.OutingAct >= (int32)S->Activities.size())
		{
			continue;
		}
		const LyudFriends::FOutingInfo O{ S->Activities[(size_t)P.OutingAct].Id, P.OutingDay, P.OutingHour };
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Stand;
		FVector At;
		if (Model->OutingNow(KV.first, Day, Hour, O) && Life->GetActivityState(Id, Act, bDoing, Pose, At) && Act == P.OutingAct
			&& FVector::Dist2D(At, HeroAt) < OutingNear)
		{
			Joined.Add(LyudStr::Str(KV.first));
		}
	}
	for (const FString& Key : Joined)
	{
		const int32 Added = Model->Outing(LyudStr::Std(Key), Day);
		if (Added <= 0)
		{
			continue;
		}
		const int32 Id = PersonOf(Key);
		Life->ReactManner(Id, TEXT("wave"), 2.6f);
		SayEvent(Id, TEXT("friend_outing"));
		Toast(LyudText::Get(TEXT("friends.outing.toast"), { FStringFormatArg(NameOf(Key).ToString()) }));
		if (ULyudQuests* Quests = ULyudQuests::Get(this))
		{
			Quests->AddNote(TEXT("friends.outing.diary"), { TEXT("@npc.") + Key + TEXT(".name") });
		}
		Grew(Key, Added);
	}
}

// --- the tea at a host's ---------------------------------------------------------------------------------------------------

void ULyudFriends::TickTeaChair(AHeroCharacter* Hero)
{
	const ULyudCityThings* City = ULyudCityThings::Get(this);
	if (!City || !City->IsSittingOnThing())
	{
		TeaNotNowShown.Reset();
		TeaClosedSeat.Reset();
		TeaChairClock = 0.f;
		return;
	}
	// seated: the chair's id, the hosts' chairs and the date are built as strings below, so this is looked at twice a second
	// (at once on sitting down), not every frame of every sit on any bench
	const UWorld* World = GetWorld();
	TeaChairClock -= World ? World->GetDeltaSeconds() : 0.f;
	if (TeaChairClock > 0.f)
	{
		return;
	}
	TeaChairClock = 0.5f;
	const FString Seat = City->SeatedThingId();
	if (Seat.IsEmpty())
	{
		TeaNotNowShown.Reset();
		TeaClosedSeat.Reset();
		return;
	}
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	for (const LyudFriends::FHost& H : Model->Data.Hosts)
	{
		if (LyudStr::Str(H.Chair) != Seat)
		{
			continue;
		}
		if (TeaClosedSeat == Seat)
		{
			return;     // the tea at this table just ended (or was left): not again until he gets up
		}
		if (Model->TeaNow(H.Key(), Day, Hour))
		{
			OpenTea(H);
			return;
		}
		// invited, but not now: when he is expected (once while he sits)
		const LyudFriends::FBond* B = Model->Find(H.Key());
		if (B && B->TeaDay >= 0 && TeaNotNowShown != Seat)
		{
			TeaNotNowShown = Seat;
			int32 Weekday = 0;
			Today(nullptr, &Weekday);
			const int32 Ahead = B->TeaDay - Day;
			const FString DayKey = Ahead <= 0 ? FString(TEXT("friends.day.today")) : (Ahead == 1 ? FString(TEXT("friends.day.tomorrow"))
				: FString::Printf(TEXT("friends.day.in.%d"), ((Weekday + Ahead) % 7 + 7) % 7));
			Toast(LyudText::Get(TEXT("friends.tea.not_now"), { FStringFormatArg(LyudText::Get(DayKey).ToString()),
				FStringFormatArg(FString::Printf(TEXT("%d:00"), B->TeaHour)) }));
		}
		return;
	}
	(void)Hero;
}

void ULyudFriends::OpenTea(const LyudFriends::FHost& Host)
{
	TeaHost = LyudStr::Str(Host.Id);
	TeaClosedSeat = LyudStr::Str(Host.Chair);
	// (the topics and the gift after them are asked with the digit keys: eight topics at most)
	TeaAsked.Init(false, FMath::Clamp(Host.Topics, 1, LyudFriendsImpl::PageSize - 1));
	TeaShown = -1;
	TeaLine = LyudText::Get(TEXT("friends.tea.") + TeaHost + TEXT(".welcome"));
	bTeaBye = false;
	TeaPerson = Host.Person.empty() ? -1 : PersonOf(LyudStr::Str(Host.Person));
	Mode = EMode::Tea;
	OpenPage();
	PlaceTeaThings(Host);
	ShowTea();
	UE_LOG(LogLyudFriends, Display, TEXT("Friends: tea at %s's"), *TeaHost);
}

void ULyudFriends::ShowTea()
{
	const LyudFriends::FHost* H = Model->Data.HostById(LyudStr::Std(TeaHost));
	if (!H || !Page)
	{
		return;
	}
	const FString Name = LyudText::Get(LyudStr::Str(H->Name)).ToString();
	FString Body = TeaLine.ToString();
	if (!bTeaBye)
	{
		Body += TEXT("\n");
		for (int32 I = 0; I < TeaAsked.Num(); ++I)
		{
			const FString Q = LyudText::Get(FString::Printf(TEXT("friends.tea.%s.q%d"), *TeaHost, I + 1)).ToString();
			Body += FString::Printf(TEXT("\n%s%d. %s"), TeaAsked[I] ? TEXT("  ") : TEXT(""), I + 1, *Q);
		}
		Body += FString::Printf(TEXT("\n%d. %s"), TeaAsked.Num() + 1, *LyudText::Get(TEXT("friends.gift.title")).ToString());
	}
	Page->SetPage(LyudText::Get(TEXT("friends.tea.title"), { FStringFormatArg(Name) }), FText::FromString(Body),
		LyudText::Get(TEXT("friends.tea.keys")));
}

void ULyudFriends::EndTea()
{
	const LyudFriends::FHost* H = Model->Data.HostById(LyudStr::Std(TeaHost));
	bool bAny = false;
	for (const bool B : TeaAsked)
	{
		bAny = bAny || B;
	}
	if (H && bAny)
	{
		const FString Key = LyudStr::Str(H->Key());
		Grew(Key, Model->Tea(H->Key(), Today()));
		if (ULyudQuests* Quests = ULyudQuests::Get(this))
		{
			Quests->AddNote(TEXT("friends.tea.diary"), { TEXT("@") + LyudStr::Str(H->Name) });
			Quests->Notify(this, TEXT("do"), TEXT("friends_tea"));
		}
	}
	ClearTeaThings();
}

void ULyudFriends::PlaceTeaThings(const LyudFriends::FHost& Host)
{
	ClearTeaThings();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// on the table in front of his chair: two cups, the teapot's stand-in (a tin of tea) and something sweet
	const FVector Chair(Host.ChairAt[0], Host.ChairAt[1], Host.ChairAt[2]);
	const FVector Fwd = FRotator(0.f, Host.ChairYaw, 0.f).Vector();
	const FVector Right = FRotator(0.f, Host.ChairYaw + 90.f, 0.f).Vector();
	const FVector Top = Chair + Fwd * 55.0 + FVector(0, 0, 130);
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FriendsTea), false);
	if (APawn* Hero = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		Q.AddIgnoredActor(Hero);
	}
	if (!World->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 110), ECC_Visibility, Q) || Hit.ImpactNormal.Z < 0.85f
		|| Hit.ImpactPoint.Z - Chair.Z < 50.0 || Hit.ImpactPoint.Z - Chair.Z > 110.0)
	{
		UE_LOG(LogLyudFriends, Display, TEXT("Friends: no table top in front of %s: the tea is served in words"), *LyudStr::Str(Host.Chair));
		return;
	}
	struct FPut { const TCHAR* Item; double Fwd; double Side; };
	static const FPut Puts[] = { { TEXT("tea"), 0.0, -8.0 }, { TEXT("tea"), 30.0, 10.0 }, { TEXT("gingerbread"), 14.0, 22.0 } };
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	for (const FPut& Put : Puts)
	{
		const FVector At = Hit.ImpactPoint + Fwd * Put.Fwd + Right * Put.Side + FVector(0, 0, 0.5);
		ALyudGoodsItem* Item = World->SpawnActor<ALyudGoodsItem>(ALyudGoodsItem::StaticClass(), At, FRotator(0.f, Host.ChairYaw + 180.f, 0.f), P);
		if (Item)
		{
			Item->Init(Put.Item);
			Item->SetActorEnableCollision(false);
			ALyudGoodsItem::SetShelfStock(Item);
			TeaThings.Add(Item);
		}
	}
	// the tea poured for him as he sits down
	if (TeaThings.Num() > 0 && TeaThings[0])
	{
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("rest_pour"), TeaThings[0]->GetActorLocation(), 0.6f);
		}
	}
}

void ULyudFriends::ClearTeaThings()
{
	for (TObjectPtr<ALyudGoodsItem>& T : TeaThings)
	{
		if (T)
		{
			T->Destroy();
		}
	}
	TeaThings.Reset();
	if (HostBody)
	{
		HostBody->Destroy();
		HostBody = nullptr;
	}
	if (TeaPerson >= 0)
	{
		if (UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this))
		{
			Life->SetPresentedExternally(TeaPerson, false);
		}
	}
	TeaPerson = -1;
}

void ULyudFriends::DriveHostBody(float DeltaTime)
{
	// the host the town's life has sits at the table with him: their own body, taken over while the tea lasts
	const LyudFriends::FHost* H = Model->Data.HostById(LyudStr::Std(TeaHost));
	UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	UWorld* World = GetWorld();
	if (!H || H->HostChair.empty() || TeaPerson < 0 || !Life || !World)
	{
		return;
	}
	const FVector At(H->HostChairAt[0], H->HostChairAt[1], H->HostChairAt[2]);
	const FVector Chair(H->ChairAt[0], H->ChairAt[1], H->ChairAt[2]);
	const float Yaw = (Chair - At).GetSafeNormal2D().Rotation().Yaw;
	if (!HostBody)
	{
		const FString ModelName = Life->ShownModel(TeaPerson);
		// the model loaded in the background first (asked again next frame): Setup's load would stall the frame
		if (ModelName.IsEmpty() || !ANpcBody::IsModelReady(this, ModelName))
		{
			return;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		HostBody = World->SpawnActor<ANpcBody>(At, FRotator(0.f, Yaw, 0.f), SP);
		if (!HostBody || !HostBody->Setup(ModelName, FString()))
		{
			if (HostBody)
			{
				HostBody->Destroy();
			}
			HostBody = nullptr;
			TeaPerson = -1;     // no model: the tea is told in words
			return;
		}
		ANpcBody::ReleaseModel(this, ModelName);      // the body holds it now
		Life->SetPresentedExternally(TeaPerson, true);
		// (made already in the chair: seated from the first frame; a one-frame sit-down here stood the host up in front of
		// the chair and dropped them into it as the seated idle blended in, every time the tea began)
		HostBody->Drive(At, Yaw, EPersonPose::Sit, 0, 0.f, H->HostChairHeight * 100.f, DeltaTime, true);
		return;
	}
	HostBody->Drive(At, Yaw, EPersonPose::Sit, 0, 0.f, H->HostChairHeight * 100.f, DeltaTime, false);
	if (APawn* Hero = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		HostBody->LookAtPoint(Hero->GetActorLocation() + FVector(0, 0, 60), 1.f);
	}
}

// --- gifts -------------------------------------------------------------------------------------------------------------------

void ULyudFriends::TickOffer(AHeroCharacter* Hero, APlayerController* PC)
{
	UWorld* World = GetWorld();
	if (!World || !PC || World->GetTimeSeconds() < RefusedUntil)
	{
		SetPrompt(-1);
		return;
	}
	OfferClock -= World->GetDeltaSeconds();
	if (OfferClock <= 0.f)
	{
		OfferClock = 0.15f;
		int32 Offer = -1;
		bool bOffTalk = false, bOffSoft = false;
		const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		const ULyudCityThings* City = ULyudCityThings::Get(World);
		const ULyudLetters* Letters = ULyudLetters::Get(World);
		const ULyudCircles* Circles = ULyudCircles::Get(World);
		const bool bCalm = UI && UI->CanOpen(true) && !Hero->IsOnBike() && !Hero->IsLeadingBike() && !(City && City->HasModeUp())
			&& !(Letters && (Letters->IsOffering() || Letters->HasModeUp()))
			// a circle's meeting offers its own E (join, a round's doing): the talk with whoever of them he faces waits
			&& !(Circles && Circles->IsOffering());
		const ULyudGarden* Garden = ULyudGarden::Get(World);
		const bool bGardenBusy = Garden && Garden->IsPrompting();
		const ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(World);
		AActor* Actor = nullptr;
		const int32 Id = bCalm && !bGardenBusy && Talk ? Talk->NearestSpeaker(Actor) : -1;
		if (Id >= 0 && Actor)
		{
			const FVector Eye = Hero->GetPawnViewLocation();
			const FVector To = Actor->GetActorLocation() + FVector(0, 0, 40) - Eye;
			const bool bNear = FVector::Dist2D(Actor->GetActorLocation(), Hero->GetActorLocation()) < GiftReach;
			const bool bInView = FVector::DotProduct(To.GetSafeNormal(), Hero->GetControlRotation().Vector()) > GiftCone;
			const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(World);
			const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
			if (bNear && bInView && S && Id < (int32)S->People.size() && S->People[(size_t)Id].bTown && bTalkLoaded)
			{
				// a townsperson: a word with them (docs/town_talk.md "A talk"); one who is asleep, away or riding isn't offered
				const LyudPeople::FPerson& P = S->People[(size_t)Id];
				const int32 Refusal = TalkRefusal(Id);
				bOffTalk = Refusal != (int32)LyudTownChat::ERefuse::Gone && Refusal != (int32)LyudTownChat::ERefuse::Riding;
				// at work behind a counter: the counter's own E comes first, the talk only when nothing of it is in view
				bOffSoft = P.State == LyudPeople::EState::Doing && P.Activity >= 0 && P.Activity < (int32)S->Activities.size()
					&& !S->Activities[(size_t)P.Activity].bFree;
				if (bOffTalk && !(bOffSoft && City && City->HasThingInView()))
				{
					Offer = Id;
				}
			}
			// the story's people have their own talk: a gift for somebody he knows (they greeted him at least once)
			else if (bNear && bInView && Life && (Life->GetMet(Id) > 0 || Model->Level(LyudStr::Std(KeyOf(Id))) >= 1))
			{
				Offer = Id;
			}
		}
		SetPrompt(Offer, Offer >= 0 && bOffTalk, Offer >= 0 && bOffTalk && bOffSoft);
	}
	// only while the gift / talk line is the one showing: another line up over it (a bench, a vending machine, a bicycle by
	// him) has that press, or one E sat him down and opened a talk he was never offered
	const ULyudInventoryUI* LineUI = ULyudInventoryUI::Get(World);
	if (OfferedPerson >= 0 && (!LineUI || LineUI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
	{
		if (!bOfferTalk)
		{
			OpenGift(OfferedPerson, KeyOf(OfferedPerson));
		}
		else
		{
			const ULyudCityThings* City = ULyudCityThings::Get(World);
			if (!(bOfferSoft && City && City->HasThingInView()))
			{
				OpenTalk(OfferedPerson, false);
			}
		}
	}
}

void ULyudFriends::SetPrompt(int32 PersonId, bool bTalk, bool bSoft)
{
	bOfferSoft = PersonId >= 0 && bSoft;
	// (written again when the language was switched while it is this one's line: it stayed in the old one; not over another
	// line that is up, it took the slot from it. And put back once the one slot is free after a door or another line
	// borrowed it: the talk / gift line stayed gone while he stood by the same person)
	if (PersonId < 0 && OfferedPerson < 0)
	{
		return;
	}
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (PersonId == OfferedPerson && (PersonId < 0 || (bTalk == bOfferTalk
		&& !(UI && (!LineOwner || (LineOwner == this && OfferedLanguage != LyudText::Language()))))))
	{
		return;
	}
	OfferedLanguage = LyudText::Language();
	OfferedPerson = PersonId;
	bOfferTalk = PersonId >= 0 && bTalk;
	if (!UI)
	{
		return;
	}
	UI->SetPrompt(this, PersonId < 0 ? FText::GetEmpty()
		: LyudText::Get(bOfferTalk ? TEXT("townchat.prompt") : TEXT("friends.gift.prompt"), { FStringFormatArg(NameOf(KeyOf(PersonId)).ToString()) }));
}

void ULyudFriends::OpenGift(int32 PersonId, const FString& Key)
{
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	GiftItems.Reset();
	for (const LyudFriends::FGift& G : Model->Data.Gifts)
	{
		const FName Item(*LyudStr::Str(G.Item));
		if (Inv && Inv->Count(Item) > 0)
		{
			GiftItems.Add(Item);
		}
	}
	if (GiftItems.Num() == 0)
	{
		Toast(LyudText::Get(TEXT("friends.gift.none")));
		if (UWorld* World = GetWorld())
		{
			RefusedUntil = World->GetTimeSeconds() + 3.0;
		}
		SetPrompt(-1);
		return;
	}
	GiftPerson = PersonId;
	GiftKey = Key;
	GiftPage = 0;
	GiftReturn = Mode;
	if (Mode == EMode::None)
	{
		OpenPage();
	}
	Mode = EMode::Gift;
	SetPrompt(-1);
	ShowGift();
}

void ULyudFriends::ShowGift()
{
	if (!Page)
	{
		return;
	}
	FString Body;
	const int32 First = GiftPage * LyudFriendsImpl::PageSize;
	for (int32 I = First; I < FMath::Min(First + LyudFriendsImpl::PageSize, GiftItems.Num()); ++I)
	{
		Body += FString::Printf(TEXT("%d. %s\n"), I - First + 1, *ULyudInventory::ItemName(GiftItems[I]).ToString());
	}
	Page->SetPage(LyudText::Get(TEXT("friends.gift.prompt"), { FStringFormatArg(NameOf(GiftKey).ToString()) }), FText::FromString(Body.TrimEnd()),
		LyudText::Get(TEXT("friends.gift.keys")));
}

/** The one given a gift puts a hand out for it, toward the hero's hands (it left his bag with their hands at their sides):
 *  his hand holds the gift out and it passes into theirs (ULyudHandOff; only the look, it has left his bag already). */
static void ReachForGift(const UObject* Ctx, int32 PersonId, FName Item)
{
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(Ctx);
	ANpcBody* Body = Life && PersonId >= 0 ? Cast<ANpcBody>(Life->GetShownBody(PersonId)) : nullptr;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(Ctx, 0);
	if (Body && Hero)
	{
		// (the hand-off falls back to the plain reach itself if it is given up before their hand came for it)
		ULyudHandOff* HandOff = ULyudHandOff::Get(Ctx);
		if (HandOff && HandOff->HeroGives(Body, Item, true))
		{
			return;
		}
		Body->ReachToward(Hero->GetActorLocation(), 1.1f);
	}
}

void ULyudFriends::GiveChosen(int32 Entry)
{
	if (!GiftItems.IsValidIndex(Entry))
	{
		return;
	}
	const FName Item = GiftItems[Entry];
	// a second gift on one day is turned down ("keep it, tomorrow"): it stays in his bag and is not written down as given
	const int32 Day = Today();
	const LyudFriends::FBond* Before = Model->Find(LyudStr::Std(GiftKey));
	const bool bAgain = Before && Before->GiftDay == Day;
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!bAgain && (!Inv || !Inv->Remove(Item, 1)))
	{
		return;
	}
	LyudFriends::FWho Who;
	WhoOf(GiftKey, Who);
	int32 Added = 0;
	const LyudFriends::EGift G = Model->Give(LyudStr::Std(GiftKey), LyudStr::Std(Item.ToString()), Who, Day, &Added);
	// a new present is remembered afresh in the next days (TickNear, friend_gift)
	GiftSaid.Remove(GiftKey);
	const FString Word = LyudStr::Str(LyudFriends::GiftWord(G));
	const int32 Lines = G == LyudFriends::EGift::Again ? 3 : (G == LyudFriends::EGift::Plain ? 4 : 5);
	const FString LineKey = FString::Printf(TEXT("line.friends.gift.%s.%d"), *Word, FMath::RandRange(1, Lines));
	ULyudQuests* Quests = bAgain ? nullptr : ULyudQuests::Get(this);
	if (Quests)
	{
		Quests->AddNote(TEXT("friends.gift.diary"), { NameOf(GiftKey).ToString(), ULyudInventory::ItemName(Item).ToString() });
		Quests->Notify(this, TEXT("do"), TEXT("friends_gift"));
	}
	const EMode Back = GiftReturn;
	if (!bAgain)
	{
		ReachForGift(this, Back == EMode::Tea ? TeaPerson : (Back == EMode::Talk ? TalkPerson : GiftPerson), Item);
	}
	if (Back == EMode::Tea)
	{
		// at the table: the host's words on the page
		const FString Nick = NickOf(TeaPerson);
		TeaLine = LyudText::Get(LineKey, { FStringFormatArg(Nick.IsEmpty() ? LyudText::Get(TEXT("friends.nick.neighbour")).ToString() : Nick) });
		Mode = EMode::Tea;
		ShowTea();
	}
	else if (Back == EMode::Talk)
	{
		// in a talk: their words on its page, and the talk goes on
		const FString Nick = NickOf(TalkPerson);
		TalkSaid = FText::GetEmpty();
		TalkLineText = LyudText::Get(LineKey, { FStringFormatArg(Nick.IsEmpty() ? LyudText::Get(TEXT("friends.nick.neighbour")).ToString() : Nick) });
		Mode = EMode::Talk;
		TalkStep = ETalkStep::Menu;
		ShowTalk();
		if (UPeopleLifeSubsystem* L = UPeopleLifeSubsystem::Get(this))
		{
			L->ReactManner(TalkPerson, G == LyudFriends::EGift::Loved ? TEXT("wave") : TEXT("nod"), 2.f);
		}
	}
	else
	{
		EndMode();
		const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
		ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
		FPersonInfo Info;
		if (Life && Talk && Life->GetPerson(GiftPerson, Info) && IsValid(Info.Actor.Get()))
		{
			Talk->SayLine(Info.Actor.Get(), LineKey, GiftPerson);
		}
		if (UPeopleLifeSubsystem* L = UPeopleLifeSubsystem::Get(this))
		{
			L->ReactManner(GiftPerson, G == LyudFriends::EGift::Loved ? TEXT("wave") : TEXT("nod"), 2.f);
		}
	}
	Grew(GiftKey, Added);
	UE_LOG(LogLyudFriends, Display, TEXT("Friends: gave %s to %s: %s (+%d)"), *Item.ToString(), *GiftKey, *Word, Added);
}

// --- the page --------------------------------------------------------------------------------------------------------------

void ULyudFriends::OpenPage()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	if (!Page)
	{
		Page = SNew(SLyudCityPage);
		Viewport->AddViewportWidgetContent(Page.ToSharedRef(), 61);
		// the page holds the screen: Esc is its own (not the pause menu's), and a door or another offer in view does not take
		// the E that it reads
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
		{
			UI->SetExternalScreen(this);
		}
	}
	Page->SetScreen(false);
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (PC && !MoveBlockedBy.IsValid())
	{
		PC->SetIgnoreMoveInput(true);
		MoveBlockedBy = PC;
	}
	ModeFrame = GFrameCounter;
}

void ULyudFriends::ClosePage()
{
	if (!Page)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Page.ToSharedRef());
	}
	if (ULyudInventoryUI* UI = World ? ULyudInventoryUI::Get(World) : nullptr)
	{
		UI->SetExternalScreen(nullptr);
	}
	Page.Reset();
}

void ULyudFriends::EndMode()
{
	if (Mode == EMode::Tea || GiftReturn == EMode::Tea)
	{
		EndTea();
	}
	if (Mode == EMode::Talk || GiftReturn == EMode::Talk)
	{
		EndTalk();
	}
	if (APlayerController* PC = MoveBlockedBy.Get())
	{
		PC->SetIgnoreMoveInput(false);
	}
	MoveBlockedBy.Reset();
	ClosePage();
	Mode = EMode::None;
	GiftReturn = EMode::None;
	GiftItems.Reset();
	TeaHost.Reset();
}

void ULyudFriends::TickMode(APlayerController* PC, float DeltaTime)
{
	UWorld* World = GetWorld();
	const ULyudInventoryUI* UI = World ? ULyudInventoryUI::Get(World) : nullptr;
	const ULyudGameScreen* GameScreen = World ? ULyudGameScreen::Get(World) : nullptr;
	// (the page's own hold of the screen is not "a screen up": only the game screen or a shop over it)
	if (!World || !PC || !Page || (UI && UI->IsShopOpen()) || (GameScreen && GameScreen->IsOpen()))
	{
		EndMode();
		return;
	}
	if (Mode == EMode::Tea || GiftReturn == EMode::Tea)
	{
		DriveHostBody(DeltaTime);
		// up from the chair: the tea is over
		const ULyudCityThings* City = ULyudCityThings::Get(World);
		if (!City || City->SeatedThingId().IsEmpty())
		{
			EndMode();
			return;
		}
	}
	if ((Mode == EMode::Talk || GiftReturn == EMode::Talk) && !TalkKeep(DeltaTime))
	{
		EndMode();
		return;
	}
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	if ((Menu && Menu->IsOpen()) || GFrameCounter == ModeFrame)
	{
		return;
	}
	// Tab shuts the page, whatever is on it (the page holds the screen, so the diary's key did nothing under it; the
	// closing press opens nothing else this frame: SetExternalScreen)
	if (PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		EndMode();
		return;
	}
	if (Mode == EMode::Talk)
	{
		TalkKeys(PC);
		return;
	}
	const bool bEsc = LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::SpaceBar);
	static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
	if (Mode == EMode::Gift)
	{
		if (bEsc)
		{
			if (GiftReturn == EMode::Tea)
			{
				Mode = EMode::Tea;
				ShowTea();
			}
			else if (GiftReturn == EMode::Talk)
			{
				Mode = EMode::Talk;
				ShowTalk();
			}
			else
			{
				EndMode();
			}
			return;
		}
		const int32 Pages = FMath::Max(1, (GiftItems.Num() + LyudFriendsImpl::PageSize - 1) / LyudFriendsImpl::PageSize);
		if (PC->WasInputKeyJustPressed(EKeys::D) || PC->WasInputKeyJustPressed(EKeys::A))
		{
			GiftPage = (GiftPage + (PC->WasInputKeyJustPressed(EKeys::D) ? 1 : Pages - 1)) % Pages;
			ShowGift();
			return;
		}
		for (int32 I = 0; I < LyudFriendsImpl::PageSize; ++I)
		{
			if (PC->WasInputKeyJustPressed(Digits[I]))
			{
				GiveChosen(GiftPage * LyudFriendsImpl::PageSize + I);
				return;
			}
		}
		return;
	}
	// the tea: 1..3 a topic (each once), 4 a gift, Esc says goodbye (the first time) and gets up from the table (the second)
	if (bEsc || (bTeaBye && PC->WasInputKeyJustPressed(EKeys::E)))
	{
		if (bTeaBye)
		{
			EndMode();
			return;
		}
		bTeaBye = true;
		const FString Nick = NickOf(TeaPerson);
		TeaLine = LyudText::Get(TEXT("friends.tea.") + TeaHost + TEXT(".bye"), { FStringFormatArg(Nick.IsEmpty() ? LyudText::Get(TEXT("friends.nick.neighbour")).ToString() : Nick) });
		ShowTea();
		return;
	}
	if (bTeaBye)
	{
		return;
	}
	for (int32 I = 0; I < TeaAsked.Num(); ++I)
	{
		if (PC->WasInputKeyJustPressed(Digits[I]))
		{
			TeaAsked[I] = true;
			TeaShown = I;
			// he takes a sip while he listens: the hand goes to his cup, which clinks on its saucer
			if (TeaThings.Num() > 0 && TeaThings[0])
			{
				const FVector Cup = TeaThings[0]->GetActorLocation() + FVector(0.0, 0.0, 4.0);
				AHeroCharacter* Sipper = Cast<AHeroCharacter>(PC->GetPawn());
				if (UHeroReachComponent* Reach = Sipper ? Sipper->FindReach() : nullptr)
				{
					Reach->TouchToward(Cup, 0.6f, 0.9f, this, 80.f);
				}
				if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
				{
					Sound->PlayEffect(TEXT("rest_clink"), Cup, 0.55f);
				}
			}
			const FString Nick = NickOf(TeaPerson);
			TeaLine = LyudText::Get(FString::Printf(TEXT("friends.tea.%s.a%d"), *TeaHost, I + 1),
				{ FStringFormatArg(Nick.IsEmpty() ? LyudText::Get(TEXT("friends.nick.neighbour")).ToString() : Nick) });
			ShowTea();
			return;
		}
	}
	if (TeaAsked.Num() < LyudFriendsImpl::PageSize && PC->WasInputKeyJustPressed(Digits[TeaAsked.Num()]))
	{
		const LyudFriends::FHost* H = Model->Data.HostById(LyudStr::Std(TeaHost));
		if (H)
		{
			OpenGift(-1, LyudStr::Str(H->Key()));
		}
	}
}

// --- the diary -------------------------------------------------------------------------------------------------------------

void ULyudFriends::FriendKeys(int32 MinLevel, TArray<FString>& Out) const
{
	Out.Reset();
	if (!bLoaded || !Model)
	{
		return;
	}
	TArray<TPair<int32, FString>> Order;
	for (const auto& KV : Model->Bonds)
	{
		if (Model->Level(KV.first) >= MinLevel)
		{
			Order.Add({ KV.second.Points, LyudStr::Str(KV.first) });
		}
	}
	Order.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key > B.Key; });
	for (const TPair<int32, FString>& O : Order)
	{
		Out.Add(O.Value);
	}
}

void ULyudFriends::DiaryFriends(TArray<FDiaryFriend>& Out) const
{
	Out.Reset();
	if (!bLoaded || !Model)
	{
		return;
	}
	const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* S = Life ? Life->GetSim() : nullptr;
	const ULyudLetters* Letters = ULyudLetters::Get(this);
	TArray<TPair<int32, FString>> Order;
	for (const auto& KV : Model->Bonds)
	{
		if (Model->Level(KV.first) >= 1)
		{
			Order.Add({ KV.second.Points, LyudStr::Str(KV.first) });
		}
	}
	Order.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key > B.Key; });
	auto Fact = [](const TCHAR* Key, const FString& Arg) { return LyudText::Get(Key, { FStringFormatArg(Arg) }); };
	for (const TPair<int32, FString>& O : Order)
	{
		const LyudFriends::FBond& B = *Model->Find(LyudStr::Std(O.Value));
		FDiaryFriend F;
		F.Name = NameOf(O.Value);
		F.Level = LyudText::Get(FString::Printf(TEXT("friends.level.%d"), Model->Level(LyudStr::Std(O.Value))));
		const int32 Id = PersonOf(O.Value);
		if (S && Id >= 0 && Id < (int32)S->People.size())
		{
			const LyudPeople::FPerson& P = S->People[(size_t)Id];
			const auto Job = Model->Data.Jobs.find(P.Occupation);
			if (Job != Model->Data.Jobs.end())
			{
				F.Facts.Add(Fact(TEXT("friends.fact.job"), LyudText::Get(LyudStr::Str(Job->second)).ToString()));
			}
			const FText Address = Letters ? Letters->HomeAddress(LyudStr::Str(P.HomeId)) : FText::GetEmpty();
			if (!Address.IsEmpty())
			{
				F.Facts.Add(Fact(TEXT("friends.fact.home"), Address.ToString()));
			}
			// the family: the others of the household
			FString Family;
			if (!P.Household.empty())
			{
				for (const LyudPeople::FPerson& Q : S->People)
				{
					if (Q.Id != P.Id && Q.Household == P.Household && Q.bTown)
					{
						Family += (Family.IsEmpty() ? TEXT("") : TEXT(", ")) + Life->GetDisplayName(Q.Id).ToString();
					}
				}
			}
			if (!Family.IsEmpty())
			{
				F.Facts.Add(Fact(TEXT("friends.fact.family"), Family));
			}
			if (B.Outings > 0 && P.OutingDay >= 0)
			{
				const int32 Hh = (int32)P.OutingHour;
				F.Facts.Add(Fact(TEXT("friends.fact.outing"), FString::Printf(TEXT("%s %d:%02d"),
					*LyudText::Get(FString::Printf(TEXT("friends.day.in.%d"), P.OutingDay)).ToString(), Hh, (int32)((P.OutingHour - (float)Hh) * 60.f + 0.5f))));
			}
		}
		if (!B.Nick.empty())
		{
			F.Facts.Add(Fact(TEXT("friends.fact.nick"), LyudText::Get(TEXT("friends.nick.") + LyudStr::Str(B.Nick)).ToString()));
		}
		if (!B.Loves.empty())
		{
			FString Likes;
			for (const std::string& L : B.Loves)
			{
				Likes += (Likes.IsEmpty() ? TEXT("") : TEXT(", ")) + ULyudInventory::ItemName(FName(*LyudStr::Str(L))).ToString();
			}
			F.Facts.Add(Fact(TEXT("friends.fact.likes"), Likes));
		}
		if (B.Cards > 0)
		{
			F.Facts.Add(Fact(TEXT("friends.fact.cards"), FString::FromInt(B.Cards)));
		}
		if (B.Teas > 0)
		{
			F.Facts.Add(Fact(TEXT("friends.fact.teas"), FString::FromInt(B.Teas)));
		}
		if (B.Fairs > 0)
		{
			F.Facts.Add(Fact(TEXT("friends.fact.fair"), FString::FromInt(B.Fairs)));
		}
		if (B.FirstDay >= 0)
		{
			const FDateTime When = FDateTime(1970, 1, 1) + FTimespan::FromDays(B.FirstDay);
			F.Facts.Add(Fact(TEXT("friends.fact.met"), FText::AsDate(When, EDateTimeStyle::Long, FText::GetInvariantTimeZone()).ToString()));
		}
		Out.Add(MoveTemp(F));
	}
}

// --- console and developer mode ------------------------------------------------------------------------------------------

FString ULyudFriends::Report() const
{
	if (!bLoaded || !Model)
	{
		return TEXT("Friends: not loaded");
	}
	FString Out = FString::Printf(TEXT("Friends: %d bonds\n"), (int32)Model->Bonds.size());
	for (const auto& KV : Model->Bonds)
	{
		const LyudFriends::FBond& B = KV.second;
		Out += FString::Printf(TEXT("  %s: level %d (%d points), nick %s, cards %d, gifts %d, teas %d, benches %d, outings %d, tea day %d, outing day %d\n"),
			*LyudStr::Str(KV.first), Model->Level(KV.first), B.Points, B.Nick.empty() ? TEXT("-") : *LyudStr::Str(B.Nick), B.Cards, B.Gifts, B.Teas, B.Benches, B.Outings,
			B.TeaDay, B.OutingDay);
	}
	return Out;
}

bool ULyudFriends::DevBefriend(const FString& Key)
{
	if (!bLoaded || Key.IsEmpty())
	{
		return false;
	}
	Model->DevBefriend(LyudStr::Std(Key), Today());
	Grew(Key, 1);
	return true;
}

bool ULyudFriends::DevBefriendNearest()
{
	const ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	AActor* Actor = nullptr;
	const int32 Id = Talk ? Talk->NearestSpeaker(Actor) : -1;
	return Id >= 0 && DevBefriend(KeyOf(Id));
}

bool ULyudFriends::DevTeaNow(const FString& HostId)
{
	const LyudFriends::FHost* H = bLoaded ? Model->Data.HostById(LyudStr::Std(HostId)) : nullptr;
	float Hour = 12.f;
	const int32 Day = Today(&Hour);
	return H && Model->DevTeaNow(H->Key(), Day, (int32)Hour);
}

void ULyudFriends::DevInvites()
{
	if (!bLoaded)
	{
		return;
	}
	for (auto& KV : Model->Bonds)
	{
		KV.second.TeaLast = -1000;
		KV.second.OutingLast = -1000;
		KV.second.FairLast = -1000;
	}
	StepInvites();
}

bool ULyudFriends::TeaStand(const FString& HostId, FTransform& Out) const
{
	const LyudFriends::FHost* H = bLoaded ? Model->Data.HostById(LyudStr::Std(HostId)) : nullptr;
	if (!H)
	{
		return false;
	}
	const FVector Chair(H->ChairAt[0], H->ChairAt[1], H->ChairAt[2]);
	const FVector Back = -FRotator(0.f, H->ChairYaw, 0.f).Vector();
	Out = FTransform(FRotator(0.f, H->ChairYaw, 0.f), Chair + Back * 70.0);
	return true;
}

namespace LyudFriendsConsole
{
	ULyudFriends* Of(UWorld* World) { return World ? World->GetSubsystem<ULyudFriends>() : nullptr; }

	FAutoConsoleCommandWithWorldAndArgs GReport(TEXT("lyud.Friends.Report"), TEXT("The hero's friends: every bond, its level and what made it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudFriends* F = Of(World)) { UE_LOG(LogLyudFriends, Display, TEXT("%s"), *F->Report()); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GBefriend(TEXT("lyud.Friends.Befriend"), TEXT("lyud.Friends.Befriend [key]: the nearest townsperson (or key) becomes a close friend."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudFriends* F = Of(World);
			const bool bOk = F && (Args.Num() > 0 ? F->DevBefriend(Args[0]) : F->DevBefriendNearest());
			UE_LOG(LogLyudFriends, Display, TEXT("Friends: befriend %s"), bOk ? TEXT("done") : TEXT("nobody"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GTea(TEXT("lyud.Friends.Tea"), TEXT("lyud.Friends.Tea <host>: an invitation to tea for now (holm, okada, tadesse, ...)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudFriends* F = Of(World);
			const bool bOk = F && Args.Num() > 0 && F->DevTeaNow(Args[0]);
			UE_LOG(LogLyudFriends, Display, TEXT("Friends: tea %s"), bOk ? TEXT("is on: sit at their table") : TEXT("refused"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GTalk(TEXT("lyud.Friends.Talk"), TEXT("lyud.Friends.Talk [key]: a talk with the nearest townsperson (or key), whatever they are doing."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudFriends* F = Of(World);
			const bool bOk = F && F->DevTalk(Args.Num() > 0 ? Args[0] : FString());
			UE_LOG(LogLyudFriends, Display, TEXT("Friends: talk %s"), bOk ? TEXT("opened") : TEXT("refused: nobody near, or they have nothing to say"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GTalkReport(TEXT("lyud.Friends.TalkReport"), TEXT("What the nearest townsperson would say now: whether they'd talk, the topics, the question back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudFriends* F = Of(World)) { UE_LOG(LogLyudFriends, Display, TEXT("%s"), *F->DevTalkReport()); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GFair(TEXT("lyud.Friends.Fair"), TEXT("lyud.Friends.Fair [key]: a friend's weekend fair for now (the closest friend, or key): they wait by the cash booth while it is open."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudFriends* F = Of(World);
			const bool bOk = F && F->DevFairNow(Args.Num() > 0 ? Args[0] : FString());
			UE_LOG(LogLyudFriends, Display, TEXT("Friends: the fair %s"), bOk ? TEXT("is on: go to the cash booth (the fair must be open: wfair.open)") : TEXT("refused: no friend the life has"));
		}));
	FAutoConsoleCommandWithWorldAndArgs GInvites(TEXT("lyud.Friends.Invites"), TEXT("Every invitation that is due now (the waits forgotten)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudFriends* F = Of(World)) { F->DevInvites(); }
		}));
}

#if LYUD_FRIENDS_DEV
namespace LyudFriendsDev
{
	using namespace LyudDev;
	FAutoAction GBefriendAction(TEXT("friends.befriend"), TEXT("friends"), TEXT("dev.action.friends.befriend"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { F->DevBefriendNearest(); } });
	FAutoAction GTalkAction(TEXT("friends.talk_nearest"), TEXT("friends"), TEXT("dev.action.friends.talk_nearest"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { F->DevTalk(FString()); } });
	FAutoAction GTalkReportAction(TEXT("friends.talk_report"), TEXT("friends"), TEXT("dev.action.friends.talk_report"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { UE_LOG(LogLyudFriends, Display, TEXT("%s"), *F->DevTalkReport()); } });
	FAutoAction GTeaAction(TEXT("friends.tea_now"), TEXT("friends"), TEXT("dev.action.friends.tea_now"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { F->DevTeaNow(TEXT("tadesse")); } });
	FAutoAction GFairAction(TEXT("friends.fair_now"), TEXT("friends"), TEXT("dev.action.friends.fair_now"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { F->DevFairNow(FString()); } });
	FAutoAction GInvitesAction(TEXT("friends.invite_all"), TEXT("friends"), TEXT("dev.action.friends.invite_all"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { F->DevInvites(); } });
	FAutoAction GReportAction(TEXT("friends.report"), TEXT("friends"), TEXT("dev.action.friends.report"),
		[](UWorld* W) { if (ULyudFriends* F = LyudFriendsConsole::Of(W)) { UE_LOG(LogLyudFriends, Display, TEXT("%s"), *F->Report()); } });
	FAutoTeleport GTeaTp(TEXT("friends_tea_tadesse"), TEXT("friends"), TEXT("dev.tp.friends_tea_tadesse"), [](UWorld* W, FTransform& Out)
	{
		const ULyudFriends* F = LyudFriendsConsole::Of(W);
		return F && F->TeaStand(TEXT("tadesse"), Out);
	});
}
#endif

// The hero at the circles' meetings (docs/circles.md). The rules are Private/People/CircleGuestModel.h
// (tools/peoplesim/run.sh circles); the data Content/PeopleData/circle_guest.json and the words
// Content/Localization/circles (tools/circles/build_circles.py). The circles themselves are the people's life's
// (FWorld::Circles, docs/town_pursuits.md): nothing here moves them but developer mode's "meets now".

#include "People/LyudCircles.h"
#include "LyudStr.h"

#include "City/LyudCityThings.h"
#include "Dev/LyudDev.h"
#include "Doors/LyudDoor.h"
#include "Engine/World.h"
#include "Fishing/LyudFishing.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Audio/LyudSoundscape.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudMath.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Music/LyudInstruments.h"
#include "NpcDialogue.h"
#include "People/CircleGuestModel.h"
#include "People/LyudFriends.h"
#include "People/PeopleLife.h"
#include "People/PeopleSim.h"
#include "People/TownTalk.h"
#include "Photo/LyudPhoto.h"
#include "Plants/GameCalendar.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "Weather/LyudWeather.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudCircles, Log, All);

namespace LyudCirclesImpl
{
	namespace CircleG = LyudCircleGuest;

	/** Beyond this from every member of a meeting (cm) the town is looked over only twice a second. */
	constexpr double CirclesWideCm = 3000.0;
	constexpr float CirclesScanEvery = 0.5f;

	FString CircleIdOf(const CircleG::FModel& M, int32 C) { return M.Ok(C) ? LyudStr::Str(M.Data.Circles[(size_t)C].Id) : FString(); }
	FText CircleNameOf(const CircleG::FModel& M, int32 C) { return LyudText::Get(FString::Printf(TEXT("circles.%s.name"), *CircleIdOf(M, C))); }
	FString CircleKey(const CircleG::FModel& M, int32 C, const TCHAR* What) { return FString::Printf(TEXT("circles.%s.%s"), *CircleIdOf(M, C), What); }

	/**
	 * What the hero's hand does with a round's doing (circles.<id>.do<N>), and what is heard: Height the hand's target
	 * under the eyes (cm; 0 no hand: a look, a song, a word), Curl the fingers, Sound an imported one-shot pool that is
	 * honestly that doing (none where nothing fits: no stand-in for its own sake).
	 */
	struct FCircleDoing
	{
		const char* Circle;
		int32 Words;
		float Height;
		float Curl;
		const TCHAR* Sound;
		float Volume;
	};
	constexpr FCircleDoing CircleDoings[] = {
		{ "anglers", 2, 30.f, 0.7f, TEXT("rest_glass"), 0.35f },           // take the mug
		{ "anglers", 4, 35.f, 0.85f, nullptr, 0.f },                       // bait the hook
		{ "anglers", 6, 58.f, 0.8f, TEXT("sail_wave_slap_small"), 0.4f },  // bring the landing net under
		{ "anglers", 101, 12.f, 0.85f, TEXT("float_plop"), 0.5f },         // cast out far (the float's plop, the rod's own)
		{ "anglers", 103, 22.f, 0.6f, nullptr, 0.f },                      // show your catch
		{ "knitters", 1, 30.f, 0.5f, nullptr, 0.f },                       // hold the skein
		{ "knitters", 2, 35.f, 0.75f, nullptr, 0.f },                      // knit a row
		{ "knitters", 5, 50.f, 0.7f, nullptr, 0.f },                       // fetch the ball of wool
		{ "knitters", 101, 35.f, 0.6f, nullptr, 0.f },                     // sort the scarves
		{ "knitters", 102, 28.f, 0.7f, nullptr, 0.f },                     // tie a scarf
		{ "knitters", 103, 0.f, 0.f, TEXT("sail_prize_claps"), 0.3f },     // clap with the children (everybody's hands)
		{ "painters", 2, 35.f, 0.8f, TEXT("rest_clink"), 0.3f },           // mix the paint (the brush on the china palette)
		{ "painters", 3, 25.f, 0.85f, nullptr, 0.f },                      // make a stroke
		{ "painters", 4, 35.f, 0.8f, nullptr, 0.f },                       // wet the sheet
		{ "painters", 5, 25.f, 0.6f, nullptr, 0.f },                       // tilt the board
		{ "painters", 101, 5.f, 0.6f, TEXT("sail_bump_wood"), 0.3f },      // hang a picture
		{ "painters", 103, 35.f, 0.85f, TEXT("pencil_scratch"), 0.35f },   // write the first comment (imported with City on the Mac)
		{ "naturalists", 3, 35.f, 0.85f, TEXT("pencil_scratch"), 0.35f },  // write it in the notebook
		{ "naturalists", 4, 60.f, 0.3f, nullptr, 0.f },                    // crouch by the tracks
		{ "naturalists", 5, 35.f, 0.6f, TEXT("food_wrap"), 0.45f },        // pour in the seed
		{ "naturalists", 101, 60.f, 0.7f, TEXT("rest_clink"), 0.25f },     // turn over a stone (the beach's stone on stone)
		{ "naturalists", 103, 50.f, 0.6f, nullptr, 0.f },                  // choose a find
		{ "guitar", 1, 60.f, 0.8f, TEXT("sail_bump_wood"), 0.4f },         // put a log on
		{ "guitar", 4, 30.f, 0.5f, nullptr, 0.f },                         // touch a string
		{ "guitar", 5, 60.f, 0.6f, nullptr, 0.f },                         // roll a potato out
		{ "guitar", 101, 55.f, 0.8f, TEXT("sail_bump_wood"), 0.4f },       // stack the wood
		{ "choir", 4, 25.f, 0.6f, TEXT("rest_menu"), 0.35f },              // hand out the music
		{ "choir", 5, 30.f, 0.8f, nullptr, 0.f },                          // strike the tuning fork
	};

	const FCircleDoing* FindCircleDoing(const std::string& Circle, int32 Words)
	{
		for (const FCircleDoing& D : CircleDoings)
		{
			if (D.Words == Words && Circle == D.Circle)
			{
				return &D;
			}
		}
		return nullptr;
	}
}

using namespace LyudCirclesImpl;

ULyudCircles::ULyudCircles() = default;
ULyudCircles::~ULyudCircles() = default;

ULyudCircles* ULyudCircles::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudCircles>() : nullptr;
}

void ULyudCircles::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Model = MakePimpl<CircleG::FModel>();
	Load();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Circles"), this);
		Saves->OnNewGame.AddWeakLambda(this, [this]()
		{
			SetPrompt(0);
			if (Model && bLoaded)
			{
				Model->Reset();
			}
			Saved.Reset();
		});
	}
}

void ULyudCircles::Deinitialize()
{
	SetPrompt(0);
	// (the save subsystem outlives the level: its hook to this one goes with it)
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnNewGame.RemoveAll(this);
	}
	Super::Deinitialize();
}

void ULyudCircles::Load()
{
	FString Text;
	const FString File = FPaths::ProjectContentDir() / TEXT("PeopleData/circle_guest.json");
	if (!FFileHelper::LoadFileToString(Text, *File))
	{
		UE_LOG(LogLyudCircles, Warning, TEXT("Circles: %s not found: nobody asks the hero in (python3 tools/circles/build_circles.py)"), *File);
		return;
	}
	const std::string Json = LyudStr::Std(Text);
	std::string Error;
	LyudJson::FValue Root;
	if (!Model->Data.Load(Json, Error) || !LyudJson::Parse(Json, Root, Error))
	{
		UE_LOG(LogLyudCircles, Warning, TEXT("Circles: %s"), *LyudStr::Str(Error));
		return;
	}
	Model->Reset();
	// what only the game's side needs: who says what, the deeds' stamps
	Set = LyudStr::Str(Root["set"].Str);
	YoungLines.Reset();
	Lead.Reset();
	DeedStamp.Reset();
	BringItem.Reset();
	for (const CircleG::FCircle& Ci : Model->Data.Circles)
	{
		BringItem.Add(Ci.Bring.empty() ? NAME_None : FName(*LyudStr::Str(Ci.Bring)));
	}
	for (const LyudJson::FValue& V : Root["circles"].Items)
	{
		TArray<FString>& Young = YoungLines.AddDefaulted_GetRef();
		for (const LyudJson::FValue& Y : V["young"].Items)
		{
			Young.Add(LyudStr::Str(Y.Str));
		}
		Lead.Add(LyudStr::Str(V["lead"].Str));
		DeedStamp.Add(LyudStr::Str(V["deed"]["stamp"].Str));
	}
	bLoaded = true;
	UE_LOG(LogLyudCircles, Display, TEXT("Circles: the hero may join %d circles"), (int32)Model->Data.Circles.size());
	if (bSavedPending)
	{
		bSavedPending = false;
		OnGameLoaded_Implementation();
	}
}

void ULyudCircles::Bind()
{
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	if (!Sim || !Model)
	{
		return;
	}
	bBound = true;
	SimToModel.Reset();
	for (const LyudPeople::FWorld::FCircle& C : Sim->Circles)
	{
		SimToModel.Add(Model->Data.Find(C.Id));
		if (Model->Data.Find(C.Id) < 0)
		{
			UE_LOG(LogLyudCircles, Warning, TEXT("Circles: the town's circle %hs has no words for the hero (tools/circles/content.py)"), C.Id.c_str());
		}
		Model->Data.Bind(C.Id, C.Days, C.Hour, C.PlaceId);
	}
	// an outdoor circle stays home outside its activity's "temp" (FWorld Score: the frost empties the benches): nobody
	// invites him to, or reminds him of, a meeting the forecast says won't be held
	CircleTemp.Init(FVector2f(-99.f, 99.f), (int32)Model->Data.Circles.size());
	for (const LyudPeople::FWorld::FCircle& C : Sim->Circles)
	{
		const int32 M = Model->Data.Find(C.Id);
		const int A = Sim->FindActivity(C.Activity);
		if (CircleTemp.IsValidIndex(M) && A >= 0)
		{
			const LyudPeople::FActivity& Act = Sim->Activities[(size_t)A];
			// (a circle with a roof for the cold, FCircle::Alts "Below", meets under it in the frost: not called off)
			bool bColdRoof = false;
			for (const LyudPeople::FWorld::FCircle::FAlt& Alt : C.Alts)
			{
				bColdRoof |= Alt.Below > -1e8f && !Alt.Activity.empty();
			}
			CircleTemp[M] = FVector2f(bColdRoof ? -99.f : Act.TempMin, Act.TempMax);
		}
	}
	FitsCache.Reset();
	Model->WeatherFits = [this](int C, int DaysAhead) { return MeetingWeatherFits(C, DaysAhead); };
}

bool ULyudCircles::MeetingWeatherFits(int32 C, int32 DaysAhead)
{
	if (!Model || !CircleTemp.IsValidIndex(C) || (CircleTemp[C].X <= -90.f && CircleTemp[C].Y >= 90.f))
	{
		return true;
	}
	const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(this);
	if (!Weather)
	{
		return true;
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const int64 Key = ((int64)(LyudMath::DaysOf(Now) + DaysAhead) << 8) | (int64)C;
	if (const bool* Hit = FitsCache.Find(Key))
	{
		return *Hit;
	}
	// the forecast at the meeting's hour (a whole weather step: asked once a circle and day, then remembered)
	const FDateTime When = FDateTime(Now.GetYear(), Now.GetMonth(), Now.GetDay()) + FTimespan::FromDays((double)DaysAhead)
		+ FTimespan::FromHours((double)Model->Data.Circles[(size_t)C].Hour);
	const float TempC = Weather->GetStateAt(When).TempC;
	const bool bFits = TempC >= CircleTemp[C].X && TempC <= CircleTemp[C].Y;
	if (FitsCache.Num() >= 64)
	{
		FitsCache.Reset();
	}
	FitsCache.Add(Key, bFits);
	return bFits;
}

void ULyudCircles::OnGameSaving_Implementation()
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

void ULyudCircles::OnGameLoaded_Implementation()
{
	SetPrompt(0);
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
	bNear = false;
	ScanClock = 0.f;
	TownCircle = TownPerson = -1;
	TownNear = 0.f;
}

int32 ULyudCircles::Today(float* Hour, int32* Weekday) const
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

bool ULyudCircles::IsOffering() const
{
	return PromptShown != 0 || TookFrame == GFrameCounter;
}

bool ULyudCircles::IsInMeeting() const
{
	return Model && Model->In >= 0;
}

int32 ULyudCircles::LevelOf(const FString& Circle) const
{
	return bLoaded && Model ? (int32)Model->Level(Model->Data.Find(LyudStr::Std(Circle))) : 0;
}

// ---------------------------------------------------------------------------------------------------------------- looking

void ULyudCircles::Look(const AHeroCharacter* Hero, CircleG::FSeen& Seen, TArray<FThere>& There)
{
	Seen = CircleG::FSeen();
	There.Reset();
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	if (!Sim || !Hero)
	{
		return;
	}
	const FVector HeroAt = Hero->GetActorLocation();
	TArray<FThere>& Now = LookScratch;
	for (int32 SimC = 0; SimC < (int32)Sim->Circles.size(); ++SimC)
	{
		const LyudPeople::FWorld::FCircle& Ci = Sim->Circles[(size_t)SimC];
		const int32 C = SimToModel.IsValidIndex(SimC) ? SimToModel[SimC] : -1;
		if (C < 0)
		{
			continue;
		}
		Now.Reset();
		double Nearest = 1e12;
		for (const int Who : Ci.People)
		{
			if (Who < 0 || Who >= (int)Sim->People.size())
			{
				continue;
			}
			const LyudPeople::FPerson& P = Sim->People[(size_t)Who];
			if (P.CircleAct < 0 || P.Activity != P.CircleAct || P.Place != P.CirclePlace || (P.State != LyudPeople::EState::Doing && P.State != LyudPeople::EState::Settling))
			{
				continue;
			}
			AActor* Body = People->GetShownBody(Who);
			if (!Body || Body->IsHidden())
			{
				continue;       // not drawn (he is far away): nobody to stand by
			}
			Nearest = FMath::Min(Nearest, FVector::Dist(Body->GetActorLocation(), HeroAt));
			Now.Add({ Who, Body, P.Age });
		}
		// the meeting he is nearest (two circles never meet at one place at one hour)
		if (Now.Num() > 0 && Nearest * 0.01 < (double)Seen.NearestM)
		{
			Seen.Circle = C;
			Seen.There = Now.Num();
			Seen.NearestM = (float)(Nearest * 0.01);
			There.Reset();
			There.Append(Now);
		}
	}
}

int32 ULyudCircles::NearestCircle() const
{
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Sim || !Hero || !Model)
	{
		return -1;
	}
	const FVector At = Hero->GetActorLocation() * 0.01;
	const LyudPeople::V3 Here((float)At.X, (float)At.Y, (float)At.Z);
	int32 Best = -1;
	float BestD = 1e9f;
	for (const LyudPeople::FWorld::FCircle& Ci : Sim->Circles)
	{
		const int32 C = Model->Data.Find(Ci.Id);
		const int Place = Sim->FindPlace(Ci.PlaceId);
		const float D = Place >= 0 ? (Sim->Places[(size_t)Place].Portal - Here).Len2D() : 1e9f;
		// (the anglers and the painters share the pier's head: of two at one place, the one that meets today)
		const bool bToday = C >= 0 && Model->MeetsOn(C, ((int32)UGameCalendar::NowIn(GetWorld()).GetDayOfWeek() + 7) % 7);
		if (C >= 0 && !Ci.People.empty() && (D < BestD - 1.f || (D < BestD + 1.f && bToday)))
		{
			BestD = D;
			Best = C;
		}
	}
	return Best;
}

// ------------------------------------------------------------------------------------------------------------------- tick

void ULyudCircles::SetPrompt(int32 What, int32 Circle, int32 Round)
{
	// the line is made again when the language changes under it
	const FString& Lang = LyudText::Language();
	ULyudInventoryUI* PromptUI = ULyudInventoryUI::Get(this);
	// (another took the line and gave it up while ours was up: ours is written again on the free line)
	const bool bLineLost = What != 0 && PromptUI && !PromptUI->GetPromptOwner();
	if (!bLineLost && What == PromptShown && (What == 0 || (Circle == PromptCircle && Round == PromptRound && PromptLang == Lang)))
	{
		return;
	}
	PromptShown = What;
	PromptCircle = Circle;
	PromptRound = Round;
	PromptLang = Lang;
	if (ULyudInventoryUI* UI = PromptUI)
	{
		UI->SetPrompt(this, What == 1 && Model ? LyudText::Get(CircleKey(*Model, Circle, TEXT("join")))
			: What == 2 && Model ? LyudText::Get(FString::Printf(TEXT("circles.%s.do%d"), *CircleIdOf(*Model, Circle), Round)) : FText::GetEmpty());
	}
}

void ULyudCircles::Toast(const FText& Text) const
{
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(Text);
	}
}

void ULyudCircles::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !bLoaded || !Model)
	{
		return;
	}
	if (!bBound)
	{
		Bind();
		if (!bBound)
		{
			return;
		}
	}
	APlayerController* PC = World->GetFirstPlayerController();
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	if (!Hero || Hero->IsHidden() || UGameplayStatics::IsGamePaused(World))
	{
		SetPrompt(0);
		// flown off as a bird, or gone from the pawn: a deed done now is nobody's circle's (OnGameEvent reads At)
		if (!Hero || Hero->IsHidden())
		{
			Model->At = -1;
		}
		return;
	}
	// away from every meeting, the town is looked over twice a second, not every frame (the look-up walks the circles'
	// members and asks for their bodies)
	ScanClock += DeltaTime;
	if (!bNear && Model->In < 0 && ScanClock < CirclesScanEvery)
	{
		return;
	}
	const float Dt = ScanClock;
	ScanClock = 0.f;

	float Hour = 0.f;
	int32 Weekday = 0;
	const int32 Day = Today(&Hour, &Weekday);
	CircleG::FSeen Seen;
	TArray<FThere>& There = ThereNow;
	Look(Hero, Seen, There);
	// who sat at the meeting he is in, last seen: if it breaks up under him, they are the ones who knew him there
	if (Model->In >= 0 && Seen.Circle == Model->In && There.Num() > 0)
	{
		MeetingPeople.Reset();
		MeetingCircle = Model->In;
		for (const FThere& T : There)
		{
			MeetingPeople.Add(T.Person);
		}
	}
	else if (Model->In < 0)
	{
		MeetingPeople.Reset();
	}
	bNear = Seen.Circle >= 0 && (double)Seen.NearestM * 100.0 < CirclesWideCm;
	// what the circle is glad of, in his pocket (worms for the anglers): it is handed over when he joins
	// (the item's name made once in Load(): this runs every frame near a meeting)
	if (Seen.Circle >= 0 && BringItem.IsValidIndex(Seen.Circle) && !BringItem[Seen.Circle].IsNone())
	{
		const ULyudInventory* Pocket = ULyudInventory::Get(World);
		Seen.bBring = Pocket && Pocket->Count(BringItem[Seen.Circle]) > 0;
	}

	std::vector<CircleG::FEvent> Out;
	Model->Tick(Dt, Day, Weekday, Seen, Out);

	// the reminders and the town's invitations: once a second is plenty
	SlowClock += Dt;
	if (SlowClock >= 1.f)
	{
		// the circles' day as the life has it (the weather's place, the month's occasion, the choir's concert evening)
		if (const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(this))
		{
			if (const LyudPeople::FWorld* SimNow = Life->GetSim())
			{
				for (int32 SimC = 0; SimC < (int32)SimNow->Circles.size() && SimC < SimToModel.Num(); ++SimC)
				{
					const LyudPeople::FWorld::FCircle& Ci = SimNow->Circles[(size_t)SimC];
					if (Ci.NowDay == SimNow->DayIndex())
					{
						Model->SetToday(SimToModel[SimC], Day, Ci.bNow, Ci.NowHour, Ci.NowWhy == LyudPeople::FWorld::ECircleWhy::Occasion);
					}
				}
			}
		}
		Model->Remind(Day, Weekday, Hour, Out);
		if (Seen.Circle < 0 || Seen.NearestM > Model->Data.R.AwayM)
		{
			TickTown(Hero, SlowClock);
		}
		SlowClock = 0.f;
	}

	// "E": ours only while nothing else in front of him wants it (a door, a thing of the room, an open page, a line in
	// the water, a guitar in his hands, the camera at his eye)
	const int32 Offer = Model->Prompt(Day);
	if (Offer != 0)
	{
		const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(World);
		const ULyudCityThings* City = ULyudCityThings::Get(World);
		const ULyudFriends* Friends = ULyudFriends::Get(World);
		const ULyudFishing* Fishing = ULyudFishing::Get(World);
		const ULyudInstruments* Music = ULyudInstruments::Get(World);
		const ULyudPhoto* Photo = ULyudPhoto::Get(World);
		const bool bFree = UI && UI->CanOpen(true) && !Hero->IsOnBike() && !Hero->IsLeadingBike() && !(Doors && Doors->DoorInView()) && !(City && (City->HasModeUp() || City->HasThingInView()))
			&& !(Friends && Friends->HasModeUp()) && !(Fishing && Fishing->IsLineOut()) && !(Music && Music->IsOpen()) && !(Photo && Photo->IsRaised());
		if (bFree)
		{
			SetPrompt(Offer, Offer == 1 ? Model->By : Model->In, Model->PromptRound() > 0 ? Model->WordsOf(Model->In, Day, Model->PromptRound()) : 0);
			// only while the circle's line is the one showing: another line up over it (a bench, a pick-up, a talk offer)
			// has that press, or one E did that and joined the circle unseen
			if (UI->PromptAllows(this) && ANpcTalkDirector::UsePressed(PC))
			{
				SetPrompt(0);
				TookFrame = GFrameCounter;
				Model->Press(Day, Weekday, Out);
			}
		}
		else
		{
			SetPrompt(0);
		}
	}
	else
	{
		SetPrompt(0);
	}
	if (!Out.empty())
	{
		TArray<CircleG::FEvent> Events;
		Events.Append(Out.data(), (int32)Out.size());
		Handle(Events, There, Seen.Circle);
	}
}

void ULyudCircles::TickTown(const AHeroCharacter* Hero, float DeltaTime)
{
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	float Hour = 0.f;
	int32 Weekday = 0;
	const int32 Day = Today(&Hour, &Weekday);
	if (!Sim || Model->In >= 0 || Model->LastInviteDay == Day)
	{
		TownCircle = TownPerson = -1;
		TownNear = 0.f;
		return;
	}
	// the nearest member of a circle that would ask him, within a few steps
	const FVector HeroAt = Hero->GetActorLocation();
	int32 BestCircle = -1, BestPerson = -1;
	AActor* BestBody = nullptr;
	double BestD = (double)Model->Data.R.InviteNearM * 100.0;
	for (int32 SimC = 0; SimC < (int32)Sim->Circles.size(); ++SimC)
	{
		const LyudPeople::FWorld::FCircle& Ci = Sim->Circles[(size_t)SimC];
		// (the sim's circle to the model's, made once in Bind(): no string compares a second)
		const int32 C = SimToModel.IsValidIndex(SimC) ? SimToModel[SimC] : -1;
		if (!Model->CouldInvite(C, Day, Weekday, Hour))
		{
			continue;
		}
		for (const int Who : Ci.People)
		{
			if (Who < 0 || Who >= (int)Sim->People.size() || Sim->People[(size_t)Who].Pose == LyudPeople::EPose::Sleep)
			{
				continue;
			}
			AActor* Body = People->GetShownBody(Who);
			const double D = Body && !Body->IsHidden() ? FVector::Dist(Body->GetActorLocation(), HeroAt) : 1e12;
			if (D < BestD)
			{
				BestD = D;
				BestCircle = C;
				BestPerson = Who;
				BestBody = Body;
			}
		}
	}
	if (BestPerson < 0)
	{
		TownCircle = TownPerson = -1;
		TownNear = 0.f;
		return;
	}
	TownNear = BestPerson == TownPerson ? TownNear + DeltaTime : 0.f;
	TownCircle = BestCircle;
	TownPerson = BestPerson;
	const ULyudFriends* Friends = ULyudFriends::Get(this);
	const bool bKnows = Friends && *Friends->BondWord(BestPerson) != 0;
	std::vector<CircleG::FEvent> Out;
	if (Model->TownInvite(BestCircle, Day, Weekday, Hour, bKnows, TownNear, Out))
	{
		TArray<CircleG::FEvent> Events;
		Events.Append(Out.data(), (int32)Out.size());
		TArray<FThere> Who;
		Who.Add({ BestPerson, BestBody, Sim->People[(size_t)BestPerson].Age });
		Handle(Events, Who, BestCircle);
		TownCircle = TownPerson = -1;
		TownNear = 0.f;
	}
}

// ------------------------------------------------------------------------------------------------------------ what happens

void ULyudCircles::Say(int32 Circle, const FString& What, const TArray<FThere>& There)
{
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	if (!Talk || There.Num() == 0 || !Model->Ok(Circle))
	{
		return;
	}
	// who: the youngest for the children's lines, the eldest where somebody leads, else in turn
	const FThere* Who = &There[Turn++ % There.Num()];
	const bool bYoung = YoungLines.IsValidIndex(Circle) && YoungLines[Circle].Contains(What.Left(What.Find(TEXT(".")) >= 0 ? What.Find(TEXT(".")) : What.Len()));
	const bool bOld = !bYoung && Lead.IsValidIndex(Circle) && Lead[Circle] == TEXT("old");
	if (bYoung || bOld)
	{
		for (const FThere& T : There)
		{
			if (bYoung ? T.Age < Who->Age : T.Age > Who->Age)
			{
				Who = &T;
			}
		}
	}
	if (IsValid(Who->Body))
	{
		Talk->SayLine(Who->Body, FString::Printf(TEXT("line.town.circle.%s.%s"), *CircleIdOf(*Model, Circle), *What), Who->Person);
	}
}

void ULyudCircles::DoWithHand(int32 C, int32 Words, const TArray<FThere>& There)
{
	const FCircleDoing* D = Model && Model->Ok(C) ? FindCircleDoing(Model->Data.Circles[(size_t)C].Id, Words) : nullptr;
	AHeroCharacter* Hero = D ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)) : nullptr;
	if (!Hero)
	{
		return;
	}
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FVector LookDir = FRotator(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f).Vector();
	// toward the middle of those there (the fire, the easels, the water's edge they sit round), if it is ahead of him;
	// else straight ahead, where he looks
	FVector Toward = LookDir;
	if (There.Num() > 0)
	{
		FVector Mid = FVector::ZeroVector;
		int32 Bodies = 0;
		for (const FThere& T : There)
		{
			if (T.Body)
			{
				Mid += T.Body->GetActorLocation();
				++Bodies;
			}
		}
		const FVector Flat = Bodies > 0 ? (Mid / Bodies - Hero->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
		if (FVector::DotProduct(Flat, LookDir) > 0.5)
		{
			Toward = Flat;
		}
	}
	const FVector Target = Hero->EyeLocation() + Toward * 52.0 - FVector(0.0, 0.0, D->Height);
	UHeroReachComponent* Arm = UHeroReachComponent::Get(Hero);
	if (D->Height > 0.f && Arm && !Hero->IsHandTaken())
	{
		Arm->TouchToward(Target, D->Curl, 0.9f, this, 72.f);
	}
	if (D->Sound)
	{
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(D->Sound, D->Height > 0.f ? Target : Hero->GetActorLocation(), D->Volume);
		}
	}
}

void ULyudCircles::Handle(const TArray<CircleG::FEvent>& Events, const TArray<FThere>& ThereIn, int32 ThereCircle)
{
	UWorld* World = GetWorld();
	ULyudQuests* Quests = ULyudQuests::Get(World);
	ULyudCityThings* City = ULyudCityThings::Get(World);
	// one bubble a moment: the gift's line, or "one of us", is said in place of the goodbye
	bool bBigLine = false;
	for (const CircleG::FEvent& E : Events)
	{
		bBigLine |= E.What == CircleG::EEvent::Regular || E.What == CircleG::EEvent::Member;
	}
	// (ThereIn is the nearest meeting's: an event of another circle, the one he just walked away from towards it, is
	// neither said by its members nor counted to them)
	const TArray<FThere> NoOne;
	for (const CircleG::FEvent& E : Events)
	{
		const int32 C = E.Circle;
		const TArray<FThere>& There = C == ThereCircle ? ThereIn : NoOne;
		const FString Id = CircleIdOf(*Model, C);
		switch (E.What)
		{
		case CircleG::EEvent::Invited:
			Say(C, E.N == 0 ? FString::Printf(TEXT("invite.%d"), E.Arg) : FString(TEXT("come")), There);
			if (Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.invited")));
			}
			Toast(LyudText::Get(TEXT("circles.toast.invited"), { FStringFormatArg(CircleNameOf(*Model, C).ToString()) }));
			UE_LOG(LogLyudCircles, Display, TEXT("Circles: %s invited the hero (%s)"), *Id, E.N == 0 ? TEXT("in town") : TEXT("at the meeting"));
			break;
		case CircleG::EEvent::Welcome:
		{
			// come with something for the circle: the thanks in place of the usual hello (a first hello stays)
			bool bWithThing = false;
			for (const CircleG::FEvent& Other : Events)
			{
				bWithThing |= Other.What == CircleG::EEvent::Brought && Other.Circle == C;
			}
			Say(C, E.N == 1 ? TEXT("first") : E.N == 2 ? TEXT("missed") : bWithThing ? TEXT("thanks") : TEXT("again"), There);
			break;
		}
		case CircleG::EEvent::Brought:
			if (ULyudInventory* Inv = ULyudInventory::Get(World))
			{
				Inv->Remove(FName(*LyudStr::Str(Model->Data.Circles[(size_t)C].Bring)), 1);
			}
			Toast(LyudText::Get(CircleKey(*Model, C, TEXT("brought"))));
			if (E.N == 1 && Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.brought")));
			}
			UE_LOG(LogLyudCircles, Display, TEXT("Circles: the hero brought %hs to %s (%d times so far)"), Model->Data.Circles[(size_t)C].Bring.c_str(), *Id, E.N);
			break;
		case CircleG::EEvent::Back:
		{
			const CircleG::FCircle& Giver = Model->Data.Circles[(size_t)C];
			const FName BackItem(*LyudStr::Str(Giver.Back));
			if (ULyudInventory* Inv = ULyudInventory::Get(World))
			{
				Inv->Add(BackItem, Giver.BackCount);
			}
			Toast(LyudText::Get(TEXT("circles.toast.back"), { FStringFormatArg(ULyudInventory::ItemName(BackItem).ToString()) }));
			break;
		}
		case CircleG::EEvent::RoundLine:
			// the day's set of rounds: the first visit's three, then the sets in turn (FModel::SetNow)
			Say(C, FString::Printf(TEXT("r%d"), Model->WordsOf(C, Today(), E.N)), There);
			break;
		case CircleG::EEvent::HeroLine:
		{
			const int32 Words = Model->WordsOf(C, Today(), E.N);
			Toast(LyudText::Get(FString::Printf(TEXT("circles.%s.hero%d"), *Id, Words)));
			DoWithHand(C, Words, There);
			break;
		}
		case CircleG::EEvent::Bye:
			if (!bBigLine)
			{
				Say(C, TEXT("bye"), There);
			}
			break;
		case CircleG::EEvent::Visit:
			// every member there knows him a little better
			if (ULyudFriends* Friends = ULyudFriends::Get(World))
			{
				for (const FThere& T : There)
				{
					Friends->OnCircle(T.Person);
				}
				// (the meeting dissolved under him: those last seen at it)
				if (There.Num() == 0 && E.Circle == MeetingCircle)
				{
					for (const int32 Who : MeetingPeople)
					{
						Friends->OnCircle(Who);
					}
				}
			}
			ULyudQuests::Notify(World, TEXT("circle"), Id);
			UE_LOG(LogLyudCircles, Display, TEXT("Circles: the hero was at a meeting of %s (%d so far, %d members there)"), *Id, E.N, There.Num());
			break;
		case CircleG::EEvent::FirstVisit:
			if (City)
			{
				City->GiveStamp(Set + TEXT("/") + Id);
			}
			if (Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.first")));
			}
			break;
		case CircleG::EEvent::Regular:
		{
			Say(C, TEXT("regular"), There);
			const CircleG::FCircle& Ci = Model->Data.Circles[(size_t)C];
			if (!Ci.Gift.empty())
			{
				const FName Item(*LyudStr::Str(Ci.Gift));
				if (ULyudInventory* Inv = ULyudInventory::Get(World))
				{
					Inv->Add(Item, Ci.GiftCount);
				}
				Toast(LyudText::Get(TEXT("circles.toast.gift"), { FStringFormatArg(ULyudInventory::ItemName(Item).ToString()) }));
			}
			if (Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.regular")));
			}
			ULyudQuests::Notify(World, TEXT("circle_regular"), Id);
			break;
		}
		case CircleG::EEvent::Member:
			Say(C, TEXT("member"), There);
			Toast(LyudText::Get(TEXT("circles.toast.member"), { FStringFormatArg(CircleNameOf(*Model, C).ToString()) }));
			if (Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.member")));
			}
			ULyudQuests::Notify(World, TEXT("circle_member"), Id);
			break;
		case CircleG::EEvent::Left:
			Toast(LyudText::Get(TEXT("circles.toast.left")));
			break;
		case CircleG::EEvent::Deed:
			Toast(LyudText::Get(CircleKey(*Model, C, TEXT("deed"))));
			if (E.N == 1)
			{
				if (City && DeedStamp.IsValidIndex(C) && !DeedStamp[C].IsEmpty())
				{
					City->GiveStamp(Set + TEXT("/") + DeedStamp[C]);
				}
				if (Quests)
				{
					Quests->AddNote(CircleKey(*Model, C, TEXT("note.deed")));
				}
			}
			ULyudQuests::Notify(World, TEXT("circle_deed"), Id);
			break;
		case CircleG::EEvent::Remind:
			Toast(LyudText::Get(CircleKey(*Model, C, E.N == 1 ? TEXT("eve") : E.N == 2 ? TEXT("occ.remind") : TEXT("remind"))));
			break;
		case CircleG::EEvent::Occasion:
		{
			// the month's occasion: the contest's outcome said by one of them, the diary, the prize and its stamp on a win
			const CircleG::FCircle& Ci = Model->Data.Circles[(size_t)C];
			if (E.Arg == 1 || E.Arg == 2 || E.Arg == 3)
			{
				Say(C, E.Arg == 1 ? TEXT("occ.won") : E.Arg == 2 ? TEXT("occ.lost") : TEXT("occ.guest"), There);
			}
			if (E.Arg == 1 && !Ci.Prize.empty())
			{
				const FName Item(*LyudStr::Str(Ci.Prize));
				if (ULyudInventory* Inv = ULyudInventory::Get(World))
				{
					Inv->Add(Item, Ci.PrizeCount);
				}
				Toast(LyudText::Get(TEXT("circles.toast.prize"), { FStringFormatArg(ULyudInventory::ItemName(Item).ToString()) }));
				const CircleG::FState* St = Model->Sc(C);
				if (St && St->Won == 1)
				{
					if (City && !Ci.PrizeStamp.empty())
					{
						City->GiveStamp(Set + TEXT("/") + LyudStr::Str(Ci.PrizeStamp));
					}
					if (Quests)
					{
						Quests->AddNote(CircleKey(*Model, C, TEXT("note.won")));
					}
				}
			}
			else
			{
				Toast(LyudText::Get(CircleKey(*Model, C, TEXT("occ.toast"))));
			}
			if (E.N == 1 && Quests)
			{
				Quests->AddNote(CircleKey(*Model, C, TEXT("note.occ")));
			}
			ULyudQuests::Notify(World, TEXT("circle_occasion"), Id);
			UE_LOG(LogLyudCircles, Display, TEXT("Circles: the hero was at %s's occasion (%d so far, outcome %d)"), *Id, E.N, E.Arg);
			break;
		}
		}
	}
}

void ULyudCircles::OnGameEvent(const UObject* WorldContext, FName Event, const FString& Target)
{
	ULyudCircles* Self = Get(WorldContext);
	if (!Self || !Self->bLoaded || !Self->Model || (Self->Model->In < 0 && Self->Model->At < 0))
	{
		return;
	}
	std::vector<CircleG::FEvent> Out;
	if (Self->Model->OnGameEvent(LyudStr::Std(Event.ToString()), LyudStr::Std(Target), Self->Today(), Out))
	{
		TArray<CircleG::FEvent> Events;
		Events.Append(Out.data(), (int32)Out.size());
		Self->Handle(Events, TArray<FThere>(), -1);
	}
}

// ------------------------------------------------------------------------------------------- console and developer mode

FString ULyudCircles::Report() const
{
	if (!bLoaded || !Model)
	{
		return TEXT("Circles: no data");
	}
	float Hour = 0.f;
	int32 Weekday = 0;
	const int32 Day = Today(&Hour, &Weekday);
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	FString Out = FString::Printf(TEXT("Circles: day %d, weekday %d, %.2f h; in %d (round %d), by %d, at %d, prompt %d"), Day, Weekday, Hour, Model->In, Model->Round, Model->By, Model->At,
		PromptShown);
	for (int32 C = 0; C < (int32)Model->Data.Circles.size(); C++)
	{
		const CircleG::FCircle& Ci = Model->Data.Circles[(size_t)C];
		const CircleG::FState* St = Model->Sc(C);
		int32 AtIt = 0, Members = 0;
		if (Sim)
		{
			for (const LyudPeople::FWorld::FCircle& Sc : Sim->Circles)
			{
				if (Sc.Id != Ci.Id)
				{
					continue;
				}
				Members = (int32)Sc.People.size();
				for (const int Who : Sc.People)
				{
					const LyudPeople::FPerson& P = Sim->People[(size_t)Who];
					AtIt += P.Activity == P.CircleAct && P.Place == P.CirclePlace ? 1 : 0;
				}
			}
		}
		Out += FString::Printf(TEXT("\n  %hs: level %d, invited day %d, %d visits (last day %d), %d deeds, rounds today %d; days mask %d at %.2f at %hs, next in %d days; %d of %d members at it"),
			Ci.Id.c_str(), (int32)Model->Level(C), St ? St->InvitedDay : -1, St ? St->Visits : 0, St ? St->LastDay : -1, St ? St->Deeds : 0, St && St->RoundsDay == Day ? St->RoundsDone : 0,
			Ci.Days, Ci.Hour, Ci.Place.c_str(), Model->DaysToNext(C, Weekday, Hour), AtIt, Members);
	}
	return Out;
}

void ULyudCircles::DevMeetNow()
{
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	const int32 C = bLoaded ? NearestCircle() : -1;
	if (!Sim || C < 0)
	{
		UE_LOG(LogLyudCircles, Warning, TEXT("Circles: no circle near (or the town's life is not running)"));
		return;
	}
	const int32 Day = Today();
	CircleG::FState& St = Model->S(C);
	St.InvitedDay = St.InvitedDay < 0 ? Day : St.InvitedDay;
	St.LastDay = St.LastDay == Day ? Day - 1 : St.LastDay;     // (so a second meeting can be tried the same day)
	St.RoundsDone = 0;                                          // (and its three rounds are played, not counted as done)
	int32 Sent = 0, Of = 0;
	for (const LyudPeople::FWorld::FCircle& Ci : Sim->Circles)
	{
		if (Ci.Id != Model->Data.Circles[(size_t)C].Id)
		{
			continue;
		}
		Of = (int32)Ci.People.size();
		for (const int Who : Ci.People)
		{
			Sent += Sim->Order(Who, Ci.Activity, Ci.PlaceId) ? 1 : 0;
		}
	}
	UE_LOG(LogLyudCircles, Warning, TEXT("Circles: %s meets now: %d of %d on their way; the hero is invited"), *CircleIdOf(*Model, C), Sent, Of);
}

void ULyudCircles::DevInviteAll()
{
	if (!bLoaded)
	{
		return;
	}
	const int32 Day = Today();
	for (int32 C = 0; C < (int32)Model->Data.Circles.size(); C++)
	{
		CircleG::FState& St = Model->S(C);
		St.InvitedDay = St.InvitedDay < 0 ? Day : St.InvitedDay;
	}
	UE_LOG(LogLyudCircles, Warning, TEXT("%s"), *Report());
}

void ULyudCircles::DevVisit()
{
	const int32 C = bLoaded ? NearestCircle() : -1;
	if (C < 0)
	{
		return;
	}
	std::vector<CircleG::FEvent> Out;
	Model->CountVisit(C, Today(), Out);
	TArray<CircleG::FEvent> Events;
	Events.Append(Out.data(), (int32)Out.size());
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	CircleG::FSeen Seen;
	TArray<FThere> There;
	Look(PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr, Seen, There);
	if (Seen.Circle != C)
	{
		There.Reset();
	}
	Handle(Events, There, C);
	UE_LOG(LogLyudCircles, Warning, TEXT("%s"), *Report());
}

void ULyudCircles::DevReset()
{
	if (bLoaded)
	{
		SetPrompt(0);
		Model->Reset();
		UE_LOG(LogLyudCircles, Warning, TEXT("Circles: the circles have forgotten the hero"));
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLyudCirclesCmd(TEXT("lyud.Circles"),
	TEXT("lyud.Circles report | meet | invite | visit | reset: the hero at the circles' meetings (docs/circles.md). meet: the nearest circle meets now and he is invited; invite: every circle has asked him; visit: a meeting of the nearest circle is counted; reset: they forget him."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudCircles* C = ULyudCircles::Get(World);
		if (!C)
		{
			return;
		}
		const FString Cmd = Args.Num() > 0 ? Args[0] : FString(TEXT("report"));
		if (Cmd == TEXT("meet"))
		{
			C->DevMeetNow();
		}
		else if (Cmd == TEXT("invite"))
		{
			C->DevInviteAll();
		}
		else if (Cmd == TEXT("visit"))
		{
			C->DevVisit();
		}
		else if (Cmd == TEXT("reset"))
		{
			C->DevReset();
		}
		else
		{
			UE_LOG(LogLyudCircles, Warning, TEXT("%s"), *C->Report());
		}
	}));

namespace LyudCirclesImpl
{
	LyudDev::FAutoAction GDevCirclesReport(TEXT("circles.report"), TEXT("circles"), TEXT("dev.action.circles.report"), [](UWorld* W)
	{
		if (const ULyudCircles* C = ULyudCircles::Get(W))
		{
			UE_LOG(LogLyudCircles, Warning, TEXT("%s"), *C->Report());
		}
	});
	LyudDev::FAutoAction GDevCirclesMeet(TEXT("circles.meet"), TEXT("circles"), TEXT("dev.action.circles.meet"), [](UWorld* W)
	{
		if (ULyudCircles* C = ULyudCircles::Get(W))
		{
			C->DevMeetNow();
		}
	});
	LyudDev::FAutoAction GDevCirclesInvite(TEXT("circles.invite"), TEXT("circles"), TEXT("dev.action.circles.invite"), [](UWorld* W)
	{
		if (ULyudCircles* C = ULyudCircles::Get(W))
		{
			C->DevInviteAll();
		}
	});
	LyudDev::FAutoAction GDevCirclesVisit(TEXT("circles.visit"), TEXT("circles"), TEXT("dev.action.circles.visit"), [](UWorld* W)
	{
		if (ULyudCircles* C = ULyudCircles::Get(W))
		{
			C->DevVisit();
		}
	});
	LyudDev::FAutoAction GDevCirclesReset(TEXT("circles.reset"), TEXT("circles"), TEXT("dev.action.circles.reset"), [](UWorld* W)
	{
		if (ULyudCircles* C = ULyudCircles::Get(W))
		{
			C->DevReset();
		}
	});
}

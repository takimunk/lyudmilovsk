#include "World/LyudCityDress.h"

#include "Dev/LyudDev.h"

#include "../City/CityDressModel.h"
#include "../People/PeopleSim.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Festival/LyudFestival.h"
#include "HAL/IConsoleManager.h"
#include "People/PeopleLife.h"
#include "Plants/GameCalendar.h"
#include "Weather/LyudWeather.h"
#include "World/LyudCityBuilding.h"
#include "LyudDrawDistance.h"

namespace
{
	TAutoConsoleVariable<int32> CVarCityDress(TEXT("lyud.City.Dress"), 1,
		TEXT("The town buildings' swappable dressing (docs/city_dress.md): 1 = by the date and the weather, 0 = all hidden, 2 = all shown."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { ULyudCityDress::MarkAllDirty(); }), ECVF_Default);

	TAutoConsoleVariable<int32> CVarCityDressNewPerFrame(TEXT("lyud.City.Dress.NewPerFrame"), 4,
		TEXT("At most this many dressing sets get their component made in one frame (a set is made the first time it shows; a rain\n")
		TEXT("start, a shop's opening hour or the first look after begin play made dozens in one frame, each a NewObject and a\n")
		TEXT("RegisterComponent). The rest are made in the next frames, the pass going on from the building it stopped at. 0 = no limit (as before)."),
		ECVF_Default);

	FAutoConsoleCommandWithWorld CmdCityDressReport(TEXT("lyud.City.Dress.Report"),
		TEXT("The town buildings' dressing sets and which are shown now."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ULyudCityDress* D = ULyudCityDress::Get(World))
			{
				UE_LOG(LogTemp, Display, TEXT("%s"), *D->Report());
			}
		}));

	/** Developer mode (F7, Actions): every set shown, or none, for checks and shots; pressed again: back to the day. */
	void ToggleDressMode(int32 Mode)
	{
		IConsoleVariable* V = CVarCityDress.AsVariable();
		V->Set(V->GetInt() == Mode ? 1 : Mode, ECVF_SetByConsole);
	}
	LyudDev::FAutoAction GDressAll(TEXT("interiors.dress_all"), TEXT("interiors"), TEXT("dev.action.interiors.dress_all"),
		[](UWorld*) { ToggleDressMode(2); }, [](UWorld*) { return CVarCityDress.GetValueOnGameThread() == 2; });
	LyudDev::FAutoAction GDressHide(TEXT("interiors.dress_hide"), TEXT("interiors"), TEXT("dev.action.interiors.dress_hide"),
		[](UWorld*) { ToggleDressMode(0); }, [](UWorld*) { return CVarCityDress.GetValueOnGameThread() == 0; });

	/** Developer mode: every set with a visit condition is stamped as if its visit ended now (they show for their keep). */
	LyudDev::FAutoAction GDressVisits(TEXT("interiors.dress_visits"), TEXT("interiors"), TEXT("dev.action.interiors.dress_visits"),
		[](UWorld* World) { if (ULyudCityDress* D = ULyudCityDress::Get(World)) { D->StampAllVisits(); } }, nullptr);

	/** Every live subsystem (for the console's mode). Game thread only. */
	TArray<TWeakObjectPtr<ULyudCityDress>>& Live()
	{
		static TArray<TWeakObjectPtr<ULyudCityDress>> List;
		return List;
	}

	/** A model condition from the imported struct. */
	LyudCity::FDressWhen ToModel(const FLyudDressWhen& W)
	{
		LyudCity::FDressWhen C;
		C.WeatherAny = (uint8_t)(W.WeatherAny & 0xFF);
		C.WeatherNone = (uint8_t)(W.WeatherNone & 0xFF);
		C.Months = (uint16_t)(W.Months & 0xFFF);
		C.Weekdays = (uint8_t)(W.Weekdays & 0x7F);
		C.HourFrom = W.HourFrom;
		C.HourTo = W.HourTo;
		C.Festival = std::string(TCHAR_TO_UTF8(*W.Festival));
		C.Chance = W.Chance;
		C.PhasePeriod = W.PhasePeriod;
		C.PhaseFrom = W.PhaseFrom;
		C.PhaseTo = W.PhaseTo;
		C.Open = W.Open;
		C.VisitKeep = W.VisitActs.Num() > 0 ? W.VisitKeep : 0.f;
		return C;
	}

	/** The game's clock as hours since day 0 (FWhen Day * 24 + Hour): when a visit ended, how long ago. */
	double CityDressHoursOf(const LyudCity::FWhen& W)
	{
		return (double)W.Day * 24.0 + (double)W.Hour;
	}

	double NowHours(const UWorld* World)
	{
		const FDateTime Now = UGameCalendar::NowIn(World);
		return (double)(Now.GetDate().GetTicks() / ETimespan::TicksPerDay) * 24.0 + (double)Now.GetHour() + (double)Now.GetMinute() / 60.0;
	}

	/** A set's key in ULyudCityDress::ListenOf. */
	uint64 ListenKey(const ALyudCityBuilding* B, int32 I)
	{
		return ((uint64)B->GetUniqueID() << 16) | (uint64)(I & 0xFFFF);
	}

	/** The game's moment as the city things read it (LyudCityThings.cpp When): the date, the clock, the holidays, the weather. */
	LyudCity::FWhen Moment(const UWorld* World, int32 PrevWeather)
	{
		const FDateTime Now = UGameCalendar::NowIn(World);
		const UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
		const FDateTime Start = Cal ? Cal->StartDate : FDateTime(2026, 10, 20, 16, 0, 0);
		LyudCity::FWhen W;
		W.Day = (long long)(Now.GetDate().GetTicks() / ETimespan::TicksPerDay);
		W.Hour = (float)Now.GetHour() + (float)Now.GetMinute() / 60.f;
		W.Weekday = (int)Now.GetDayOfWeek();     // Monday = 0
		W.MonthDay = Now.GetMonth() * 100 + Now.GetDay();
		W.Since = FMath::Max<long long>(0, W.Day - (long long)(Start.GetDate().GetTicks() / ETimespan::TicksPerDay));
		if (const ULyudFestivalSubsystem* Fest = ULyudFestivalSubsystem::Get(World))
		{
			W.bFestival = Fest->IsFestivalToday();
			for (const FLyudFestivalNow& F : Fest->ActiveFestivals())
			{
				W.Festivals.push_back(std::string(TCHAR_TO_UTF8(*F.Id.ToString())));
			}
		}
		if (const ULyudWeatherSubsystem* Wx = ULyudWeatherSubsystem::Get(World))
		{
			const FLyudSkyWeather Sky = Wx->GetSky();
			W.Weather = LyudCity::WeatherBits(Sky.Cloud, Sky.Rain, Sky.Snow, Sky.Fog, Sky.TempC, Sky.Wet);
			if (PrevWeather >= 0)
			{
				// a little margin round every threshold: a word whose value hovers on its edge keeps what it was, so the
				// sets do not swap back and forth every check
				const uint8_t Up = LyudCity::WeatherBits(Sky.Cloud + 0.03f, Sky.Rain + 0.03f, Sky.Snow + 0.05f, Sky.Fog + 0.03f,
					Sky.TempC + 0.5f, Sky.Wet + 0.03f);
				const uint8_t Down = LyudCity::WeatherBits(Sky.Cloud - 0.03f, FMath::Max(0.f, Sky.Rain - 0.03f), Sky.Snow - 0.05f,
					Sky.Fog - 0.03f, Sky.TempC - 0.5f, Sky.Wet - 0.03f);
				const uint8_t Unsure = (uint8_t)(Up ^ Down);
				W.Weather = (uint8_t)((W.Weather & ~Unsure) | ((uint8_t)PrevWeather & Unsure));
			}
		}
		return W;
	}

	/** What decides the sets: the day, the clock's 10-minute step, the weather words, the holidays, the mode. */
	uint64 KeyOf(const LyudCity::FWhen& W, int32 Mode)
	{
		uint64 H = (uint64)W.Day * 1000003ull + (uint64)FMath::FloorToInt(W.Hour * 6.f);
		H = H * 131ull + W.Weather;
		H = H * 3ull + (W.bFestival ? 1u : 0u);
		for (const std::string& F : W.Festivals)
		{
			for (const char C : F)
			{
				H = H * 33ull + (unsigned char)C;
			}
		}
		return H * 7ull + (uint64)Mode;
	}

	/** Shows or hides each set of B for the moment W; returns how many are shown. A set to be shown that has no component yet
	 *  gets one while NewLeft > 0 (each takes one); with none left it stays as it is and bOutOfNew is set (B is applied again
	 *  in a later frame). */
	int32 ApplyTo(ALyudCityBuilding* B, int32 Mode, const LyudCity::FWhen& W, const ULyudCityDress& D, int32& NewLeft, bool& bOutOfNew)
	{
		const double Now = CityDressHoursOf(W);
		const int32 N = B->NumDress();
		if (B->DressComps.Num() != N)
		{
			B->DressComps.SetNum(N);
		}
		const bool bOpen = LyudCity::InHours(W.Hour, B->OpenHour, B->CloseHour);
		const std::string Plot(TCHAR_TO_UTF8(*B->PlotId.ToString()));
		int32 Shown = 0;
		for (int32 I = 0; I < N; ++I)
		{
			bool bShow = Mode == 2;
			if (Mode == 1)
			{
				const FLyudDressWhen& When = B->DressWhen[I];
				const float Ago = When.VisitActs.Num() > 0 ? D.VisitAgo(B, I, Now) : -1.f;
				bShow = LyudCity::DressVisible(ToModel(When), W, Plot, std::string(TCHAR_TO_UTF8(*B->DressIds[I].ToString())), bOpen, Ago);
			}
			UStaticMeshComponent* C = B->DressComps[I];
			if (bShow && !C && B->DressMeshes[I] && NewLeft <= 0)
			{
				bOutOfNew = true;
			}
			else if (bShow && !C && B->DressMeshes[I])
			{
				--NewLeft;
				// made on first show: in the building's frame like Detail (the same glb origin), no collision, never moved
				C = NewObject<UStaticMeshComponent>(B, *FString::Printf(TEXT("Dress_%s"), *B->DressIds[I].ToString()), RF_Transient);
				C->SetMobility(EComponentMobility::Static);
				C->SetStaticMesh(B->DressMeshes[I]);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetGenerateOverlapEvents(false);
				C->SetCanEverAffectNavigation(false);
				C->SetAffectDistanceFieldLighting(false);
				C->LightingChannels = B->Detail ? B->Detail->LightingChannels : C->LightingChannels;
				// A set is a few small things in a room (a cup, a coat rail, the umbrellas by the door) that nobody sees
				// through a window from across the street, yet without a draw distance every shown set was tested and,
				// in the frustum, drawn with its shadow from anywhere in town. The interior rule (World/LyudDrawDistance.h)
				// gives 40 m to a cup and 80 m to a wall of drawings, 16..32 m on Low: still the far side of the largest room.
				LyudDraw::Apply(C, LyudDraw::InteriorCm(LyudDraw::RadiusCm(B->DressMeshes[I], (float)B->GetActorScale3D().GetMax())));
				C->SetupAttachment(B->GetRootComponent());
				C->RegisterComponent();
				B->DressComps[I] = C;
			}
			if (C && C->IsVisible() != bShow)
			{
				C->SetVisibility(bShow);
			}
			Shown += (bShow && C) ? 1 : 0;
		}
		return Shown;
	}
}

ULyudCityDress* ULyudCityDress::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudCityDress>() : nullptr;
}

void ULyudCityDress::MarkAllDirty()
{
	for (const TWeakObjectPtr<ULyudCityDress>& D : Live())
	{
		if (D.IsValid())
		{
			D->MarkDirty();
		}
	}
}

void ULyudCityDress::Register(ALyudCityBuilding* B)
{
	if (!B)
	{
		return;
	}
	if (!Buildings.Contains(B))
	{
		Buildings.Add(B);
		AddListens(B);
	}
	Live().AddUnique(this);
	bDirty = true;
}

void ULyudCityDress::Unregister(ALyudCityBuilding* B)
{
	Buildings.Remove(B);
	// its listens are skipped from now on and dropped at the next tick; a building that comes back gets new ones
	for (FVisitListen& V : Listens)
	{
		if (V.B.Get() == B)
		{
			ListenOf.Remove(ListenKey(B, V.Set));
			V.B.Reset();
			bListensStale = true;
		}
	}
}

void ULyudCityDress::PruneListens()
{
	bListensStale = false;
	const int32 Before = Listens.Num();
	Listens.RemoveAll([](const FVisitListen& V) { return !V.B.IsValid(); });
	if (Listens.Num() == Before)
	{
		return;
	}
	ListenByAct.Reset();
	ListenOf.Reset();
	for (int32 L = 0; L < Listens.Num(); ++L)
	{
		const FVisitListen& V = Listens[L];
		const ALyudCityBuilding* B = V.B.Get();
		if (B->DressWhen.IsValidIndex(V.Set))
		{
			for (const FName& A : B->DressWhen[V.Set].VisitActs)
			{
				ListenByAct.Add(A, L);
			}
		}
		ListenOf.Add(ListenKey(B, V.Set), L);
	}
}

void ULyudCityDress::AddListens(ALyudCityBuilding* B)
{
	const FString Plot = B->PlotId.ToString();
	for (int32 I = 0; I < B->NumDress(); ++I)
	{
		const FLyudDressWhen& W = B->DressWhen[I];
		if (W.VisitActs.Num() == 0 || W.VisitKeep <= 0.f)
		{
			continue;
		}
		FVisitListen V;
		V.B = B;
		V.Set = I;
		V.Plot = Plot;
		V.At = W.VisitAt;
		V.Who = W.VisitWho;
		const int32 L = Listens.Add(MoveTemp(V));
		for (const FName& A : W.VisitActs)
		{
			ListenByAct.Add(A, L);
		}
		ListenOf.Add(ListenKey(B, I), L);
	}
}

void ULyudCityDress::BindLife()
{
	if (bLifeBound || Listens.Num() == 0)
	{
		return;
	}
	if (UPeopleLifeSubsystem* L = UPeopleLifeSubsystem::Get(GetWorld()))
	{
		L->OnPersonEvent.AddUniqueDynamic(this, &ULyudCityDress::OnLifeEvent);
		Life = L;
		bLifeBound = true;
	}
}

void ULyudCityDress::OnLifeEvent(int32 PersonId, FName Event, int32 Other)
{
	static const FName NArrive(TEXT("Arrive"));
	static const FName NLeave(TEXT("Leave"));
	if (Listens.Num() == 0 || (Event != NArrive && Event != NLeave))
	{
		return;
	}
	const UPeopleLifeSubsystem* L = Life.Get();
	const LyudPeople::FWorld* S = L ? L->GetSim() : nullptr;
	if (!S || PersonId < 0 || PersonId >= (int32)S->People.size())
	{
		return;
	}
	const LyudPeople::FPerson& P = S->People[PersonId];
	// the activities' names made once per life (not an FName from UTF-8 at every arrival and leaving)
	static const LyudPeople::FWorld* NamesOf = nullptr;
	static TArray<FName> ActNames;
	if (NamesOf != S || ActNames.Num() != (int32)S->Activities.size())
	{
		NamesOf = S;
		ActNames.Reset((int32)S->Activities.size());
		for (const auto& Ac : S->Activities)
		{
			ActNames.Add(FName(UTF8_TO_TCHAR(Ac.Id.c_str())));
		}
	}
	auto ActName = [](int32 A) { return ActNames.IsValidIndex(A) ? ActNames[A] : NAME_None; };
	if (Event == NArrive)
	{
		// where they are now, for when they leave (by then the life may have moved them on within the same step)
		if (ListenByAct.Contains(ActName(P.Activity)))
		{
			ArrivedAt.Add(PersonId, P.Place);
		}
		return;
	}
	TArray<int32, TInlineAllocator<8>> Hits;
	ListenByAct.MultiFind(ActName(P.PrevActivity), Hits);
	int32 PlaceI = P.Place;
	ArrivedAt.RemoveAndCopyValue(PersonId, PlaceI);
	if (Hits.Num() == 0 || PlaceI < 0 || PlaceI >= (int32)S->Places.size())
	{
		return;
	}
	const LyudPeople::FPlace& Pl = S->Places[PlaceI];
	const FString PlaceId(UTF8_TO_TCHAR(Pl.Id.c_str()));
	const FString Building(UTF8_TO_TCHAR(Pl.Building.c_str()));
	const FString Key(UTF8_TO_TCHAR(P.Key.c_str()));
	const FString Occupation(UTF8_TO_TCHAR(P.Occupation.c_str()));
	const double Now = NowHours(GetWorld());
	for (const int32 I : Hits)
	{
		FVisitListen& V = Listens[I];
		if (!V.B.IsValid())
		{
			continue;
		}
		const bool bHere = V.At.IsEmpty() ? (Building == V.Plot || PlaceId == V.Plot) : PlaceId == V.Plot + V.At;
		if (!bHere || (V.Who.Num() > 0 && !V.Who.Contains(Key) && !V.Who.Contains(Occupation)))
		{
			continue;
		}
		V.LastAt = Now;
		bDirty = true;
	}
}

void ULyudCityDress::StampAllVisits()
{
	const double Now = NowHours(GetWorld());
	for (FVisitListen& V : Listens)
	{
		V.LastAt = V.B.IsValid() ? Now : V.LastAt;
	}
	bDirty = true;
}

float ULyudCityDress::VisitAgo(const ALyudCityBuilding* B, int32 I, double Now) const
{
	const int32* L = B ? ListenOf.Find(ListenKey(B, I)) : nullptr;
	if (!L || Listens[*L].LastAt < 0.0)
	{
		return -1.f;
	}
	return (float)FMath::Max(0.0, Now - Listens[*L].LastAt);
}

void ULyudCityDress::Deinitialize()
{
	if (UPeopleLifeSubsystem* L = Life.Get())
	{
		L->OnPersonEvent.RemoveDynamic(this, &ULyudCityDress::OnLifeEvent);
	}
	Live().Remove(this);
	Buildings.Reset();
	Listens.Reset();
	ListenByAct.Reset();
	ListenOf.Reset();
	ArrivedAt.Reset();
	Super::Deinitialize();
}

TStatId ULyudCityDress::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudCityDress, STATGROUP_Tickables);
}

void ULyudCityDress::Tick(float DeltaTime)
{
	Accum += DeltaTime;
	if (Accum < 2.f && !bDirty && ResumeAt == 0)
	{
		return;
	}
	Accum = 0.f;
	BindLife();
	if (bListensStale)
	{
		PruneListens();
	}
	const int32 Mode = FMath::Clamp(CVarCityDress.GetValueOnGameThread(), 0, 2);
	const LyudCity::FWhen W = Moment(GetWorld(), LastWeather);
	LastWeather = W.Weather;
	const uint64 Key = KeyOf(W, Mode);
	const bool bGoOn = ResumeAt > 0;
	if (Key == LastKey && !bDirty && !bGoOn)
	{
		return;
	}
	// the last pass ran out of new components at building ResumeAt: it goes on from there, unless the moment changed or
	// something asked for a fresh look (then from the first building)
	int32 From = (Key == LastKey && !bDirty) ? ResumeAt : 0;
	LastKey = Key;
	bDirty = false;
	ResumeAt = 0;
	const int32 Before = Buildings.Num();
	Buildings.RemoveAll([](const TWeakObjectPtr<ALyudCityBuilding>& B) { return !B.IsValid(); });
	if (Buildings.Num() != Before)
	{
		From = 0;      // (the indices moved)
	}
	if (From == 0)
	{
		Shown = 0;
	}
	const int32 PerFrame = CVarCityDressNewPerFrame.GetValueOnGameThread();
	int32 NewLeft = PerFrame > 0 ? PerFrame : MAX_int32;
	for (int32 I = From; I < Buildings.Num(); ++I)
	{
		bool bOutOfNew = false;
		const int32 N = ApplyTo(Buildings[I].Get(), Mode, W, *this, NewLeft, bOutOfNew);
		if (bOutOfNew)
		{
			// this building again next frame (what it already showed stays; its count is taken then)
			ResumeAt = FMath::Max(I, 1);
			if (I == 0)
			{
				bDirty = true;     // (ResumeAt 0 means "no pass going on": the first building is looked at afresh)
			}
			break;
		}
		Shown += N;
	}
}

FString ULyudCityDress::Report() const
{
	FString Out = FString::Printf(TEXT("City dressing: %d buildings, %d sets shown, mode %d"), Buildings.Num(), Shown,
		CVarCityDress.GetValueOnGameThread());
	for (const TWeakObjectPtr<ALyudCityBuilding>& WB : Buildings)
	{
		const ALyudCityBuilding* B = WB.Get();
		if (!B)
		{
			continue;
		}
		Out += FString::Printf(TEXT("\n  %s (%s):"), *B->PlotId.ToString(), *B->TypeId);
		for (int32 I = 0; I < B->NumDress(); ++I)
		{
			const UStaticMeshComponent* C = B->DressComps.IsValidIndex(I) ? B->DressComps[I].Get() : nullptr;
			Out += FString::Printf(TEXT(" %s%s"), *B->DressIds[I].ToString(), (C && C->IsVisible()) ? TEXT("*") : TEXT(""));
		}
	}
	return Out;
}

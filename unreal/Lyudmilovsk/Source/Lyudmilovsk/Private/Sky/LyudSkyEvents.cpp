#include "Sky/LyudSkyEvents.h"

#include "../Transport/LyudMeshKit.h"
#include "Camera/PlayerCameraManager.h"
#include "City/LyudCityThings.h"
#include "Dev/LyudDev.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Festival/LyudFestival.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "People/PeopleLife.h"
#include "Plants/GameCalendar.h"
#include "Sky/Ephemeris.h"
#include "Sky/LyudSky.h"
#include "Sky/LyudTelescope.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "Weather/LyudWeather.h"
#include "SkyEventsModel.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudSkyEvents, Log, All);

// unity builds put this file with the sky's others: every name here is its own (SE*)
namespace
{
	TAutoConsoleVariable<int32> SECVarDebug(TEXT("lyud.SkyEvents.Debug"), 0, TEXT("1: the sky events' state on the log every update."));
	TAutoConsoleVariable<float> SECVarRate(TEXT("lyud.SkyEvents.Rate"), -1.f,
		TEXT("Force the meteors an hour the hero counts (negative: the model's for tonight's sky)."));

	const TCHAR* SEGlowPath = TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow");
	/** How often the model is asked (real seconds; the sky changes slowly). */
	constexpr float SEModelEvery = 20.f;
	/** Things are drawn this far from the camera (cm), as the festival's meteors. */
	constexpr float SESkyRange = 300000.f;
	/** In view: within this many degrees of where the camera looks. */
	constexpr float SEViewDeg = 50.f;

	ALyudSkyEvents* SEFindEvents(UWorld* World)
	{
		TActorIterator<ALyudSkyEvents> It(World);
		return It ? *It : nullptr;
	}

	double SECalSeconds(const UWorld* World) { return (UGameCalendar::NowIn(World) - FDateTime(2000, 1, 1)).GetTotalSeconds(); }

	/** The night a moment belongs to: game days since 2000, noon to noon (an evening and the morning after are one night). */
	int32 SENightOf(const UWorld* World) { return FMath::FloorToInt32((SECalSeconds(World) / 3600.0 - 12.0) / 24.0); }

	bool SEInView(const FVector& Look, const FVector& Dir, float Deg)
	{
		return FVector::DotProduct(Look, Dir.GetSafeNormal()) >= FMath::Cos(FMath::DegreesToRadians(Deg));
	}

	FAutoConsoleCommandWithWorldAndArgs SESatelliteCommand(TEXT("lyud.SkyEvents.Satellite"),
		TEXT("A satellite pass now, over the top from west to east: lyud.SkyEvents.Satellite [mir|meteor|zarya] [seconds, default 90]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ALyudSkyEvents* E = SEFindEvents(World);
			if (!E)
			{
				return;
			}
			int32 Index = 0;
			const auto& Sats = LyudSkyEvents::Satellites();
			for (int32 I = 0; Args.Num() > 0 && I < (int32)Sats.size(); I++)
			{
				if (Args[0] == UTF8_TO_TCHAR(Sats[I].Id)) Index = I;
			}
			E->StageSatellite(Index, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 90.f);
		}));

	FAutoConsoleCommandWithWorld SEReportCommand(TEXT("lyud.SkyEvents.Report"), TEXT("The sky events now on the log."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (ALyudSkyEvents* E = SEFindEvents(World))
			{
				UE_LOG(LogLyudSkyEvents, Display, TEXT("%s"), *E->DebugReport());
			}
		}));

	// developer mode: the night's meteors ten a minute (a dark clear sky forced too), again: the model's rate; and a
	// satellite pass now over the top (Mir, 90 s)
	LyudDev::FAutoAction SEDevMeteors(TEXT("sky.meteors"), TEXT("scope"), TEXT("dev.action.sky.meteors"),
		[](UWorld* World)
		{
			SECVarRate->Set(SECVarRate.GetValueOnGameThread() >= 0.f ? -1.f : 600.f, ECVF_SetByConsole);
			if (ALyudSkyEvents* E = SEFindEvents(World))
			{
				E->LookAgain();
			}
		},
		[](UWorld* World) { return SECVarRate.GetValueOnGameThread() >= 0.f; });
	LyudDev::FAutoAction SEDevSatellite(TEXT("sky.satellite"), TEXT("scope"), TEXT("dev.action.sky.satellite"),
		[](UWorld* World)
		{
			if (ALyudSkyEvents* E = SEFindEvents(World))
			{
				E->StageSatellite(0, 90.f);
			}
		});
}


ALyudSkyEvents::ALyudSkyEvents()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALyudSkyEvents::BeginPlay()
{
	Super::BeginPlay();
	TActorIterator<ALyudSky> It(GetWorld());
	Sky = It ? *It : nullptr;
	// the satellite: a small star, three short crossed rods (a dot from any side), glowing; moved and shown only in a pass
	FLyudMeshKit K;
	for (int32 I = 0; I < 3; I++)
	{
		const FVector D = FRotator(I * 60.f, I * 120.f, 0.f).Vector();
		K.Rod(TEXT("glow"), -D * 50.f, D * 50.f, 30.f, 4, true, false);
	}
	TArray<FName> Slots;
	UStaticMesh* Mesh = K.Build(this, TEXT("SkyEventsSatellite"), Slots);
	if (UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, SEGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		SatGlow = UMaterialInstanceDynamic::Create(G, this);
		SatGlow->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.97f, 0.9f));
	}
	SatDot = NewObject<UStaticMeshComponent>(this);
	SatDot->SetStaticMesh(Mesh);
	SatDot->SetMobility(EComponentMobility::Movable);
	SatDot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SatDot->SetCastShadow(false);
	SatDot->bAffectDynamicIndirectLighting = false;
	SatDot->bAffectDistanceFieldLighting = false;
	SatDot->SetVisibleInRayTracing(false);
	SatDot->SetGenerateOverlapEvents(false);
	if (SatGlow)
	{
		SatDot->SetMaterial(0, SatGlow);
	}
	SatDot->SetupAttachment(RootComponent);
	SatDot->SetVisibility(false);
	SatDot->RegisterComponent();
	ModelIn = 1.f;
}

FVector ALyudSkyEvents::SkyDir(double AltDeg, double AzDeg) const
{
	const double Alt = FMath::DegreesToRadians(AltDeg);
	const FVector Flat = Sky ? Sky->BearingDirection(AzDeg) : FRotator(0.f, AzDeg - 90.f, 0.f).Vector();
	return (Flat * FMath::Cos(Alt) + FVector::UpVector * FMath::Sin(Alt)).GetSafeNormal();
}

void ALyudSkyEvents::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!Sky || !World || Sky->IsSpaceView())
	{
		if (SatDot) SatDot->SetVisibility(false);
		return;
	}
	ModelIn -= DeltaSeconds;
	if (ModelIn <= 0.f)
	{
		ModelIn = SEModelEvery;
		UpdateModel();
	}
	FVector Cam = FVector::ZeroVector, Look = FVector::ForwardVector;
	if (const APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			Cam = PC->PlayerCameraManager->GetCameraLocation();
			Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
		}
	}
	UpdateSatellite(DeltaSeconds, Cam, Look);
	CheckMeteor(Cam, Look);
	// planets side by side: a few seconds' look at the pair counts
	if (!PairNow.IsEmpty() && bDark && bClear && Sky->IsPlayerOutdoors() && SEInView(Look, PairDir, 25.f))
	{
		PairWatched += DeltaSeconds;
		// asked once a look (as the satellite's): not a string built and the log searched every frame after
		const bool bPairLooked = PairWatched > 3.f;
		if (bPairLooked)
		{
			PairWatched = -1000.f;
		}
		if (bPairLooked && Once(TEXT("eye_conj_") + PairNow + TEXT("_") + FString::FromInt(UGameCalendar::NowIn(World).GetYear())))
		{
			FString A, B;
			PairNow.Split(TEXT("_"), &A, &B);
			const TArray<FString> Args = { LyudText::Get(TEXT("sky.eye.planet.") + A).ToString(), LyudText::Get(TEXT("sky.eye.planet.") + B).ToString() };
			Count(TEXT("conjunction"), TEXT("journal.sky.eye_conjunction"), Args, TEXT("sky.eye.say.conjunction"));
			ULyudQuests::Notify(this, TEXT("observe"), TEXT("conjunction"));
		}
	}
	else
	{
		PairWatched = 0.f;
	}
}

void ALyudSkyEvents::UpdateModel()
{
	UWorld* World = GetWorld();
	const FDateTime Utc = Sky->ShownUtc();
	const double Day = LyudEphemeris::DayNumber(Utc);
	const LyudScope::FSky S = LyudScope::Sky(Day, Sky->LatitudeDeg, Sky->LongitudeDeg);
	float Cloud = 0.f;
	if (ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		Cloud = W->GetState().CloudCover;
	}
	const LyudSkyEvents::FMeteors M = LyudSkyEvents::Meteors(S, Sky->MoonLitFraction(), Sky->MoonAltitude(), Cloud);
	bDark = S.SunAltDeg < -12.0;
	bClear = Cloud < 0.6f;
	PerHour = float(M.ShowerPerHour + M.SporadicPerHour);
	ShowerId = M.Shower >= 0 && M.ShowerPerHour >= 2.0 ? FString(UTF8_TO_TCHAR(LyudSkyEvents::Showers()[M.Shower].Id)) : FString();
	Radiant = ShowerId.IsEmpty() ? FVector::ZeroVector : SkyDir(M.RadiantAltDeg, M.RadiantAzDeg);
	if (SECVarRate.GetValueOnGameThread() >= 0.f)
	{
		PerHour = SECVarRate.GetValueOnGameThread();
		bDark = bClear = true;
	}
	// a new night: the counts start over
	const int32 NightNow = SENightOf(World);
	if (NightNow != Night)
	{
		Night = NightNow;
		SeenTonight = 0;
		bDuskNoted = false;
	}
	// a shower's night: at dusk a line in the diary that it is worth staying up (once a shower a year)
	if (!bDuskNoted && S.SunAltDeg < -6.0 && S.SunAltDeg > -18.0)
	{
		bDuskNoted = true;
		const double SunLon = LyudSkyEvents::SunLongitude(S);
		const auto& Showers = LyudSkyEvents::Showers();
		for (int32 I = 0; I < (int32)Showers.size(); I++)
		{
			if (Showers[I].Zhr >= 15.0 && LyudSkyEvents::ZenithRate(Showers[I], SunLon) >= 0.5 * Showers[I].Zhr)
			{
				const FString Id = UTF8_TO_TCHAR(Showers[I].Id);
				if (Once(TEXT("eye_tonight_") + Id + TEXT("_") + FString::FromInt(UGameCalendar::NowIn(World).GetYear())))
				{
					if (ULyudQuests* Q = ULyudQuests::Get(this))
					{
						Q->AddNote(TEXT("journal.sky.eye_tonight"), { LyudText::Get(TEXT("sky.eye.shower.") + Id).ToString() });
					}
				}
				break;
			}
		}
		// the comet's return (docs/telescopes.md "The comet"): bright enough for the telescope and out of the sun's glare,
		// once a return, where to look for it (the west in the evening, the east before dawn)
		const LyudScope::FBody& Comet = S.Of(LyudScope::EBody::Comet);
		if (Comet.Magnitude < 9.0 && Comet.ElongationDeg > 22.0
			&& Once(TEXT("eye_comet_") + FString::FromInt(UGameCalendar::NowIn(World).GetYear())))
		{
			if (ULyudQuests* Q = ULyudQuests::Get(this))
			{
				// east of the sun in the sky: it follows the sun down in the evening; west of it: it rises before the sun
				const bool bEvening = FMath::Fmod(Comet.RaDeg - S.SunRaDeg + 720.0, 360.0) < 180.0;
				Q->AddNote(bEvening ? TEXT("journal.sky.eye_comet_west") : TEXT("journal.sky.eye_comet_east"));
			}
		}
	}
	// the meteors: an actor of our own while there are any to see (the festival's Perseids keep theirs)
	const bool bOn = bDark && bClear && PerHour >= 0.5f;
	if (bOn)
	{
		// both in the calendar's time: the end three looks of the model ahead at the calendar's own speed (at a fast clock,
		// developer mode, a minute of the calendar was over in a moment and the meteors stopped between two looks), and
		// the gaps (the actor counts them in real seconds) so many an hour of the calendar, as the model says, not so many
		// an hour of the player's (a fast night had a few meteors while its hours flew by; ALyudMeteors keeps 2 s apart)
		const UGameCalendar* SkyCal = World->GetSubsystem<UGameCalendar>();
		const float SkySpeed = FMath::Max(1.f, SkyCal ? SkyCal->TimeScale : 1.f);
		const double Until = SECalSeconds(World) + SEModelEvery * 3.0 * SkySpeed;
		const float Gap = 3600.f / FMath::Max(PerHour, 0.5f) / SkySpeed;
		if (!IsValid(Meteors))
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			Meteors = World->SpawnActor<ALyudMeteors>(FVector::ZeroVector, FRotator::ZeroRotator, P);
			if (Meteors)
			{
				Meteors->Setup(Until);
				LastFallen = 0;
			}
		}
		if (Meteors)
		{
			Meteors->Configure(Until, Radiant, Gap);
		}
	}
	// satellites: whichever of the model's is up, sunlit and in a dark enough sky now
	if (StagedSat < 0)
	{
		int32 Best = -1;
		float BestMag = 99.f;
		const auto& Sats = LyudSkyEvents::Satellites();
		for (int32 I = 0; I < (int32)Sats.size(); I++)
		{
			const LyudSkyEvents::FSatNow N = LyudSkyEvents::Where(Sats[I], S);
			if (N.bSeen && N.Magnitude < BestMag && bClear)
			{
				Best = I;
				BestMag = float(N.Magnitude);
			}
		}
		SatShown = Best;
		SatMag = BestMag;
	}
	// planets within 3 degrees of each other, both up in a dark sky
	PairNow.Reset();
	if (S.SunAltDeg < -6.0)
	{
		using LyudScope::EBody;
		const EBody Planets[] = { EBody::Venus, EBody::Mars, EBody::Jupiter, EBody::Saturn };
		double BestSep = 3.0;
		for (int32 I = 0; I < 4; I++)
		{
			for (int32 J = I + 1; J < 4; J++)
			{
				const LyudScope::FBody& A = S.Of(Planets[I]);
				const LyudScope::FBody& B = S.Of(Planets[J]);
				if (A.AltDeg < 5.0 || B.AltDeg < 5.0)
				{
					continue;
				}
				const FVector DA = SkyDir(A.AltDeg, A.AzDeg), DB = SkyDir(B.AltDeg, B.AzDeg);
				const double Sep = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(DA, DB), -1.0, 1.0)));
				if (Sep < BestSep)
				{
					BestSep = Sep;
					PairNow = FString(UTF8_TO_TCHAR(LyudScope::BodyId(Planets[I]))) + TEXT("_") + UTF8_TO_TCHAR(LyudScope::BodyId(Planets[J]));
					PairDir = (DA + DB).GetSafeNormal();
				}
			}
		}
	}
	if (SECVarDebug.GetValueOnGameThread())
	{
		UE_LOG(LogLyudSkyEvents, Display, TEXT("%s"), *DebugReport());
	}
}

void ALyudSkyEvents::StageSatellite(int32 Index, float Seconds)
{
	StagedSat = FMath::Clamp(Index, 0, (int32)LyudSkyEvents::Satellites().size() - 1);
	StagedT = 0.f;
	StagedLen = FMath::Max(10.f, Seconds);
	SatShown = StagedSat;
	SatMag = float(LyudSkyEvents::Satellites()[StagedSat].Magnitude);
}

void ALyudSkyEvents::UpdateSatellite(float DeltaSeconds, const FVector& Cam, const FVector& Look)
{
	if (!SatDot)
	{
		return;
	}
	FVector Dir;
	if (StagedSat >= 0)
	{
		StagedT += DeltaSeconds;
		if (StagedT >= StagedLen)
		{
			StagedSat = -1;
			SatShown = -1;
			SatDot->SetVisibility(false);
			return;
		}
		// west to east over the top
		const float U = StagedT / StagedLen;
		Dir = SkyDir(10.0 + 160.0 * U <= 90.0 ? 10.0 + 160.0 * U : 170.0 - 160.0 * U, U < 0.5f ? 270.0 : 90.0);
	}
	else
	{
		if (SatShown < 0 || !bClear)
		{
			SatDot->SetVisibility(false);
			SatWatched = 0.f;
			return;
		}
		// a pass lasts minutes: follow it every frame between the model's updates
		const LyudScope::FSky S = LyudScope::Sky(LyudEphemeris::DayNumber(Sky->ShownUtc()), Sky->LatitudeDeg, Sky->LongitudeDeg);
		const LyudSkyEvents::FSatNow N = LyudSkyEvents::Where(LyudSkyEvents::Satellites()[SatShown], S);
		if (!N.bSeen)
		{
			SatShown = -1;
			SatDot->SetVisibility(false);
			return;
		}
		SatMag = float(N.Magnitude);
		Dir = SkyDir(N.AltDeg, N.AzDeg);
	}
	SatDirNow = Dir;
	SatDot->SetWorldLocation(Cam + Dir * SESkyRange);
	SatDot->SetWorldScale3D(FVector(1.f));
	if (SatGlow)
	{
		// brighter for a lower magnitude: Mir at -1 is a bright star, Zarya at 4 barely there
		SatGlow->SetScalarParameterValue(TEXT("Intensity"), 30.f * FMath::Pow(2.512f, -FMath::Clamp(SatMag, -2.f, 5.f) / 2.f));
	}
	SatDot->SetVisibility(true);
	if (Sky->IsPlayerOutdoors() && SEInView(Look, Dir, 20.f))
	{
		SatWatched += DeltaSeconds;
		if (SatWatched > 4.f)
		{
			SatWatched = -1000.f;
			const FString Id = UTF8_TO_TCHAR(LyudSkyEvents::Satellites()[SatShown].Id);
			if (Once(TEXT("eye_satellite_") + Id))
			{
				Count(TEXT("satellite"), TEXT("journal.sky.eye_satellite.") + Id, {}, TEXT("sky.eye.say.satellite"));
			}
			ULyudQuests::Notify(this, TEXT("observe"), TEXT("satellite"));
		}
	}
}

void ALyudSkyEvents::CheckMeteor(const FVector& Cam, const FVector& Look)
{
	if (!IsValid(Meteors))
	{
		return;
	}
	const int32 Fallen = Meteors->NumFallen();
	if (Fallen == LastFallen)
	{
		return;
	}
	LastFallen = Fallen;
	// on a shower's night the townsfolk outdoors look up at a bright one too (their manners' sky show, as at the fireworks)
	if (!ShowerId.IsEmpty() && PerHour >= 10.f)
	{
		if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this))
		{
			People->SetSkyShow(TEXT("meteors"), 0.5f, 5.f);
		}
	}
	// seen: the hero outdoors and the streak's middle in view
	const FVector Mid = Meteors->LastFrom() + Meteors->LastDir() * 15000.f;
	if (!Sky->IsPlayerOutdoors() || !SEInView(Look, Mid - Cam, SEViewDeg))
	{
		return;
	}
	SeenTonight++;
	ULyudQuests::Notify(this, TEXT("observe"), TEXT("meteor"));
	if (Once(TEXT("eye_meteor")))
	{
		Count(TEXT("meteor"), TEXT("journal.sky.eye_meteor"), {}, TEXT("sky.eye.say.meteor"));
	}
	// five of one shower in a night: the shower is seen
	if (!ShowerId.IsEmpty() && SeenTonight >= 5)
	{
		const int32 Year = UGameCalendar::NowIn(GetWorld()).GetYear();
		if (Once(TEXT("eye_shower_") + ShowerId + TEXT("_") + FString::FromInt(Year)))
		{
			const TArray<FString> Args = { LyudText::Get(TEXT("sky.eye.shower.") + ShowerId).ToString(), FString::FromInt(SeenTonight) };
			Count(TEXT("shower"), TEXT("journal.sky.eye_shower"), Args, TEXT("sky.eye.say.shower"));
			ULyudQuests::Notify(this, TEXT("observe"), TEXT("shower"));
			ULyudQuests::Notify(this, TEXT("observe"), TEXT("shower_") + ShowerId);
		}
	}
}

bool ALyudSkyEvents::Once(const FString& Id)
{
	ULyudSkyLog* Log = ULyudSkyLog::Get(this);
	if (!Log)
	{
		return false;
	}
	const FName Name(*Id);
	for (const FLyudSkySight& S : Log->Sights)
	{
		if (S.Sight == Name)
		{
			return false;
		}
	}
	FLyudSkySight Entry;
	Entry.Sight = Name;
	Entry.When = UGameCalendar::NowIn(GetWorld());
	Log->Sights.Add(Entry);
	return true;
}

void ALyudSkyEvents::Count(const FString& Piece, const FString& JournalKey, const TArray<FString>& Args, const FString& Say)
{
	UE_LOG(LogLyudSkyEvents, Display, TEXT("SKYEVENTS seen %s (%s)"), *Piece, *JournalKey);
	if (ULyudQuests* Q = ULyudQuests::Get(this))
	{
		Q->AddNote(JournalKey, Args);
	}
	if (ULyudCityThings* Things = ULyudCityThings::Get(this))
	{
		Things->GiveStamp(TEXT("night_sky/") + Piece);
	}
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(LyudText::Get(Say));
	}
}

FString ALyudSkyEvents::DebugReport() const
{
	return FString::Printf(TEXT("SKYEVENTS dark=%d clear=%d meteors=%.1f/h shower=%s seen_tonight=%d fallen=%d satellite=%d mag=%.1f pair=%s"),
		bDark ? 1 : 0, bClear ? 1 : 0, PerHour, ShowerId.IsEmpty() ? TEXT("-") : *ShowerId, SeenTonight, LastFallen, SatShown, SatMag,
		PairNow.IsEmpty() ? TEXT("-") : *PairNow);
}

void ULyudSkyEventsSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!World.IsGameWorld() || SEFindEvents(&World))
	{
		return;
	}
	if (TActorIterator<ALyudSky>(&World))
	{
		FActorSpawnParameters P;
		P.ObjectFlags |= RF_Transient;
		World.SpawnActor<ALyudSkyEvents>(ALyudSkyEvents::StaticClass(), FTransform::Identity, P);
	}
}

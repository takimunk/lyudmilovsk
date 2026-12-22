#include "Festival/LyudFestival.h"

#include "FestivalCalendar.h"
#include "FestivalParts.h"
#include "../People/PeopleSim.h"
#include "../People/StreetLifeModel.h"
#include "../Transport/LyudMeshKit.h"
#include "Audio/LyudSoundscape.h"
#include "../World/LyudJsonCache.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Dev/LyudDev.h"
#include "Doors/LyudDoor.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Festival/LyudFestivalTown.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NpcDialogue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/PeopleLife.h"
#include "Plants/GameCalendar.h"
#include "Sea/LyudSea.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/Ephemeris.h"
#include "Sky/LyudSky.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "Weather/LyudWeather.h"
#include "Winter/LyudWinter.h"
#include "World/LyudFireLight.h"
#include "World/LyudPrefetch.h"

#include <type_traits>

/** The plan files' spots by file (PlanSpots), emptied at each play's start. */
static TMap<FString, TArray<TSharedPtr<FJsonObject>>> GPlanSpotsCache;
static const TArray<TSharedPtr<FJsonObject>>& PlanSpots(const FString& File);

static TAutoConsoleVariable<int32> CVarFestivalStub(TEXT("lyud.Festival.Stub"), 0,
	TEXT("1: send the people to the festivals by Order (the stand-in for UPeopleLifeSubsystem::SetGathering) even when the people's life has gatherings."));

static TAutoConsoleVariable<int32> CVarStreetBunting(TEXT("lyud.Festival.StreetBunting"), -1,
	TEXT("The pennant strings across the town's lanes (ALyudStreetBunting): -1 on the festivals that ask for them, 0 never, 1 always."));
static TAutoConsoleVariable<int32> CVarFestivalSky(TEXT("lyud.Festival.Sky"), 1,
	TEXT("1: a festival's sky (the star nearer, the weather held fair: festivals.json \"sky\") is given to the sky and the weather; 0 not."));
static TAutoConsoleVariable<int32> CVarFestivals(TEXT("lyud.Festivals"), 1,
	TEXT("The town's holidays (ULyudFestivalSubsystem, Content/PeopleData/festivals.json): 1 on, 0 off."));

namespace
{
	const TCHAR* FestivalPaintPath = TEXT("/Game/Transport/Materials/M_TR_Paint.M_TR_Paint");
	const TCHAR* FestivalGlowPath = TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow");

	// the festive palette: flags, bulbs, the fireworks' colours
	const FLinearColor FestivalPalette[] = {
		FLinearColor(0.80f, 0.06f, 0.05f),      // red
		FLinearColor(0.95f, 0.70f, 0.05f),      // yellow
		FLinearColor(0.05f, 0.25f, 0.75f),      // blue
		FLinearColor(0.10f, 0.55f, 0.15f),      // green
		FLinearColor(0.90f, 0.88f, 0.82f),      // white
	};
	const FLinearColor FireColors[] = {
		FLinearColor(1.0f, 0.62f, 0.18f), FLinearColor(1.0f, 0.12f, 0.08f), FLinearColor(0.2f, 1.0f, 0.3f),
		FLinearColor(0.25f, 0.45f, 1.0f), FLinearColor(1.0f, 0.95f, 0.85f), FLinearColor(0.75f, 0.3f, 1.0f),
		FLinearColor(1.0f, 0.35f, 0.7f),
	};

	/** The shows' sounds, the tunes and the decorations' materials: asked from ULyudPrefetch while shows are near
	 *  (ULyudFestivalSubsystem::UpdateShowPrefetch), so the LoadObjects of a show's start only find them. */
	const TCHAR* const FestivalShowAssets[] = {
		TEXT("/Game/Audio/Festival/S_firework_launch_01.S_firework_launch_01"),
		TEXT("/Game/Audio/Festival/S_firework_boom_01.S_firework_boom_01"),
		TEXT("/Game/Audio/Festival/S_firework_boom_02.S_firework_boom_02"),
		TEXT("/Game/Audio/Festival/S_firework_boom_03.S_firework_boom_03"),
		TEXT("/Game/Audio/Festival/S_cheer_01.S_cheer_01"),
		TEXT("/Game/Audio/Festival/S_bonfire_loop_01.S_bonfire_loop_01"),
		TEXT("/Game/Audio/Festival/S_firecrackers_01.S_firecrackers_01"),
		TEXT("/Game/Audio/Festival/S_firecrackers_02.S_firecrackers_02"),
		TEXT("/Game/Audio/Festival/S_drums_loop_01.S_drums_loop_01"),
		TEXT("/Game/Audio/Festival/S_bells_01.S_bells_01"),
		TEXT("/Game/Audio/Festival/S_crowd_loop_01.S_crowd_loop_01"),
		TEXT("/Game/Audio/Music/MU_festival_1.MU_festival_1"),
		TEXT("/Game/Audio/Music/MU_festival_2.MU_festival_2"),
		FestivalPaintPath,
		FestivalGlowPath,
	};

	FDateTime ToDateTime(const LyudFest::FDate& D) { return FDateTime(D.Y, D.M, D.D); }
	LyudFest::FDate ToDate(const FDateTime& T) { return LyudFest::FDate{ T.GetYear(), T.GetMonth(), T.GetDay() }; }
	FString FestivalDateKey(const LyudFest::FDate& D) { return FString::Printf(TEXT("%04d-%02d-%02d"), D.Y, D.M, D.D); }
	/** Calendar seconds since 2000 (what the shows end by). */
	double CalSeconds(const UWorld* World) { return (UGameCalendar::NowIn(World) - FDateTime(2000, 1, 1)).GetTotalSeconds(); }

	uint32 FestivalHash(const FString& S) { return GetTypeHash(S) | 1u; }

	/** A show's sound by its /Game/Audio path; while it isn't made, the soundscape's stand-in for the id it names
	 *  (Content/City/sound_alias.json, ULyudSoundscapeSubsystem::LoadOrStandIn); null when neither is there. */
	USoundBase* LyudFestLoadSound(const UObject* FestCtx, const FString& FestPath)
	{
		if (ULyudSoundscapeSubsystem* FestSoundscape = ULyudSoundscapeSubsystem::Get(FestCtx))
		{
			return FestSoundscape->LoadOrStandIn(FestPath);
		}
		return LoadObject<USoundBase>(nullptr, *FestPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** The player's volume sliders for a show's own sounds: they play straight, not through the soundscape, so nothing
	 *  else applies them. The effects', or (a tune) the music's as ULyudMusic plays a record. */
	float LyudFestVolume(const UObject* FestCtx, bool bFestTune = false)
	{
		const ULyudSoundscapeSubsystem* FestScape = ULyudSoundscapeSubsystem::Get(FestCtx);
		if (!FestScape)
		{
			return 1.f;
		}
		return FestScape->MasterVolume * (bFestTune ? FMath::Clamp(FestScape->MusicVolume * 1.8f, 0.2f, 1.f) : FestScape->EffectsVolume);
	}

	/** A one-shot's attenuation (import_audio.py sets none, so a sound without it plays at full volume map-wide). */
	USoundAttenuation* MakeAttenuation(UObject* Outer, float Inner, float Falloff)
	{
		USoundAttenuation* A = NewObject<USoundAttenuation>(Outer);
		A->Attenuation.bAttenuate = true;
		A->Attenuation.bSpatialize = true;
		A->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		A->Attenuation.AttenuationShapeExtents = FVector(Inner, 0.f, 0.f);
		A->Attenuation.FalloffDistance = Falloff;
		return A;
	}

	/** A moving part: no shadows, nothing in Lumen or the distance fields, no collision (perf checklist, item 2). */
	void Lightweight(UStaticMeshComponent* C)
	{
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetVisibleInRayTracing(false);
		C->SetGenerateOverlapEvents(false);
		C->LightingChannels.bChannel1 = true;      // the outdoor sun and the shows' own lights (both channel 1 only)
	}

	UPointLightComponent* MakeLight(AActor* Owner, USceneComponent* Parent, const FLinearColor& Color, float Radius)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(Owner);
		L->SetupAttachment(Parent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(0.f);
		L->SetLightColor(Color);
		L->SetAttenuationRadius(Radius);
		L->SetCastShadows(false);
		L->bAffectsWorld = true;
		// outdoors only, like the sun (ALyudSky): a shadowless light would shine through the roofs into the rooms
		L->LightingChannels.bChannel0 = false;
		L->LightingChannels.bChannel1 = true;
		L->RegisterComponent();
		Owner->AddInstanceComponent(L);
		return L;
	}

	/** A sphere-ish lathe: an ellipsoid of radius R and height H standing on F's origin. */
	void Ball(FLyudMeshKit& K, FName Mat, const FVector& Centre, float R, float H, int32 Sides = 8)
	{
		TArray<FVector2D> P;
		const int32 N = 6;
		for (int32 I = 0; I <= N; I++)
		{
			const float A = PI * I / N;
			P.Add(FVector2D(FMath::Sin(A) * R, H * 0.5f - FMath::Cos(A) * H * 0.5f));
		}
		TArray<FName> M;
		M.Init(Mat, P.Num() - 1);
		K.Lathe(FTransform(Centre - FVector(0.f, 0.f, H * 0.5f)), P, M, Sides, false, false);
	}

	/** How far from the venue's middle the New Year tree stands toward the plan's stage: past the fountain, inside the square. */
	float TreeDistance(const FLyudVenue& V)
	{
		const float Want = 900.f + (FVector::Dist2D(V.StageAt, V.Center) - 900.f) * 0.4f;
		return FMath::Clamp(Want, 1150.f, FMath::Max(1150.f, V.Radius * 0.72f));
	}

	/** "2026-10-24" into its numbers (the saved triggers' days). */
	bool ParseDateKey(const FString& S, int32& Y, int32& M, int32& D)
	{
		TArray<FString> P;
		S.ParseIntoArray(P, TEXT("-"));
		if (P.Num() != 3 || !P[0].IsNumeric() || !P[1].IsNumeric() || !P[2].IsNumeric())
		{
			return false;
		}
		Y = FCString::Atoi(*P[0]);
		M = FCString::Atoi(*P[1]);
		D = FCString::Atoi(*P[2]);
		return true;
	}

	/** Where the tree stands (before grounding): toward the stage, turned to halfway between two of the strings across
	 *  the square (they run at Yaw + 30 + k*60), so no string passes over it. */
	FVector TreeSpot(const FLyudVenue& V)
	{
		const FVector D = (V.StageAt - V.Center).GetSafeNormal2D();
		const float Ang = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
		const float Snapped = V.Yaw + FMath::RoundToFloat((Ang - V.Yaw) / 60.f) * 60.f;
		return V.Center + FRotator(0.f, Snapped, 0.f).Vector() * TreeDistance(V);
	}

	// the people's life gets the gatherings when it has them (the town-life branch: SetGathering, ClearGathering,
	// SetDayOff); before that the festivals still dress the town and put on their shows
	/** The type of SetGathering's sixth parameter (the mode: EPeopleGatherMode on the town-life branch, or an FName). */
	template <class F> struct TGatherModeArg;
	template <class C, class R, class A1, class A2, class A3, class A4, class A5, class A6, class A7>
	struct TGatherModeArg<R (C::*)(A1, A2, A3, A4, A5, A6, A7)> { using Type = std::decay_t<A6>; };

	/** mingle, watch, sit, fair -> the people's mode (enum Mingle, Watch, Sit, Fair in that order) */
	template <class M>
	M GatherMode(const FString& Mode)
	{
		if constexpr (std::is_enum_v<M>)
		{
			const int32 I = Mode == TEXT("watch") ? 1 : (Mode == TEXT("sit") ? 2 : (Mode == TEXT("fair") ? 3 : 0));
			return static_cast<M>(I);
		}
		else
		{
			return M(*Mode);
		}
	}

	template <class T>
	auto TrySetGathering(T* P, int, FName Id, FName Place, float From, float To, float Pull, const FString& Mode, const FVector& Face)
		-> decltype(&T::SetGathering, bool())
	{
		using M = typename TGatherModeArg<decltype(&T::SetGathering)>::Type;
		P->SetGathering(Id, Place, From, To, Pull, GatherMode<M>(Mode), Face);
		return true;
	}
	template <class T>
	bool TrySetGathering(T*, long, FName, FName, float, float, float, const FString&, const FVector&) { return false; }

	template <class T>
	auto TryClearGathering(T* P, int, FName Id) -> decltype(P->ClearGathering(Id), bool())
	{
		P->ClearGathering(Id);
		return true;
	}
	template <class T>
	bool TryClearGathering(T*, long, FName) { return false; }

	template <class T>
	auto TrySetDayOff(T* P, int, bool bOff) -> decltype(P->SetDayOff(bOff), bool())
	{
		P->SetDayOff(bOff);
		return true;
	}
	template <class T>
	bool TrySetDayOff(T*, long, bool) { return false; }

	/** People stay up late on a festival night (the town-life branch: SetStayUpUntil(hour from today's 00:00, may pass 24;
	 *  0 = their own bedtimes)). */
	template <class T>
	auto TrySetStayUp(T* P, int, float Until) -> decltype(P->SetStayUpUntil(Until), bool())
	{
		P->SetStayUpUntil(Until);
		return true;
	}
	template <class T>
	bool TrySetStayUp(T*, long, float) { return false; }

	/** Kinds to look for when a venue's own kind isn't in the plans yet, best first. */
	TArray<FString> VenueKinds(const FString& Want)
	{
		if (Want == TEXT("square")) return { TEXT("square"), TEXT("town_square") };
		if (Want == TEXT("fair")) return { TEXT("fair"), TEXT("market"), TEXT("square"), TEXT("town_square") };
		// "bench": the people's benches (PeopleData/town_places.json), the kind the plans and the people's places have
		if (Want == TEXT("pier")) return { TEXT("pier"), TEXT("beach"), TEXT("promenade"), TEXT("bench") };
		if (Want == TEXT("beach")) return { TEXT("beach"), TEXT("promenade"), TEXT("bench") };
		if (Want == TEXT("promenade")) return { TEXT("promenade"), TEXT("embankment"), TEXT("bench"), TEXT("beach") };
		if (Want == TEXT("park")) return { TEXT("park"), TEXT("square"), TEXT("town_square"), TEXT("bench") };
		if (Want == TEXT("bonfire")) return { TEXT("bonfire"), TEXT("beach") };
		if (Want == TEXT("sunrise_point")) return { TEXT("sunrise_point"), TEXT("lookout"), TEXT("beach") };
		return { Want };
	}

	/** A position in a plan's spot: fields in cm (…cm) or in metres. */
	bool SpotPos(const TSharedPtr<FJsonObject>& O, FVector& Out)
	{
		auto Read = [&](const TSharedPtr<FJsonValue>& V, float Scale) -> bool
		{
			if (!V.IsValid())
			{
				return false;
			}
			const TArray<TSharedPtr<FJsonValue>>* A;
			if (V->TryGetArray(A) && A->Num() >= 2)
			{
				Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), A->Num() > 2 ? (*A)[2]->AsNumber() : 0.0) * Scale;
				return true;
			}
			const TSharedPtr<FJsonObject>* Obj;
			if (V->TryGetObject(Obj) && (*Obj)->HasField(TEXT("x")))
			{
				Out = FVector((*Obj)->GetNumberField(TEXT("x")), (*Obj)->GetNumberField(TEXT("y")),
					(*Obj)->HasField(TEXT("z")) ? (*Obj)->GetNumberField(TEXT("z")) : 0.0) * Scale;
				return true;
			}
			return false;
		};
		// the city plan's "ue" is UE cm ("map" is the map's own frame, not used)
		for (const TCHAR* K : { TEXT("ue"), TEXT("ue_cm"), TEXT("pos_cm"), TEXT("center_cm"), TEXT("at_cm"), TEXT("cm") })
		{
			if (Read(O->TryGetField(K), 1.f)) return true;
		}
		for (const TCHAR* K : { TEXT("ue_m"), TEXT("pos"), TEXT("center"), TEXT("at") })
		{
			if (Read(O->TryGetField(K), 100.f)) return true;
		}
		return false;
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// the subsystem

ULyudFestivalSubsystem::ULyudFestivalSubsystem() = default;
ULyudFestivalSubsystem::~ULyudFestivalSubsystem() = default;

ULyudFestivalSubsystem* ULyudFestivalSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudFestivalSubsystem>() : nullptr;
}

bool ULyudFestivalSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudFestivalSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudFestivalSubsystem, STATGROUP_Tickables);
}

void ULyudFestivalSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarFestivals.GetValueOnGameThread() == 0 || !InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")))
	{
		return;
	}
	GPlanSpotsCache.Reset();     // the plans may have been rebuilt since the last play
	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("PeopleData/festivals.json");
	Calendar = MakePimpl<LyudFest::FCalendar>();
	if (!FFileHelper::LoadFileToString(Text, *Path) || !Calendar->Load(TCHAR_TO_UTF8(*Text)))
	{
		UE_LOG(LogTemp, Warning, TEXT("Festivals: can't read %s: %s"), *Path, UTF8_TO_TCHAR(Calendar->LastError.c_str()));
		Calendar.Reset();
		return;
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Festivals"), this);
	}
	bRunning = true;
	Timer = 1.5f;       // after the people's life has started
	// the city plan is about 1 MB of JSON: parsed now, behind the loading screen, not when the first festival's hour comes
	PlanSpots(TEXT("City/city_plan.json"));
	// the shows' sounds, the tunes and the decorations' materials load in the background once a show is less than a game
	// day away (UpdateShowPrefetch, from Update): asked at every start all year they were ~4 MB held for nothing
	ShowPrefetchHour = MIN_int64;
	UE_LOG(LogTemp, Display, TEXT("Festivals: %d in the calendar"), (int32)Calendar->Festivals.size());
}

bool ULyudFestivalSubsystem::ShowsWithinADay(const FDateTime& Now) const
{
	const LyudFest::FDate Today = ToDate(Now);
	const float Hour = (float)Now.GetTimeOfDay().GetTotalHours();
	auto HasShows = [](const LyudFest::FFestival& Fest)
	{
		for (const LyudFest::FPhase& Ph : Fest.Phases)
		{
			if (!Ph.Show.empty())
			{
				return true;
			}
		}
		return false;
	};
	// on now (its decorations up: the evening's shows are hours away at most)
	for (const LyudFest::FActive& On : Calendar->At(Today, Hour))
	{
		if (HasShows(Calendar->Festivals[On.Festival]))
		{
			return true;
		}
	}
	// starting today or tomorrow, with a show less than a day from now
	for (const std::pair<LyudFest::FDate, int>& Start : Calendar->Upcoming(Today, 2))
	{
		const LyudFest::FFestival& Fest = Calendar->Festivals[Start.second];
		for (const LyudFest::FPhase& Ph : Fest.Phases)
		{
			const double FromHours = FMath::Max(Ph.Day, 0) * 24.0 + Ph.From;
			if (!Ph.Show.empty() && (ToDateTime(Start.first) + FTimespan::FromHours(FromHours) - Now).GetTotalHours() <= 24.0)
			{
				return true;
			}
		}
	}
	// the weekend fair's Sunday fireworks (ALyudFunfair -> LaunchFireworks: the same shells and the cheer)
	const int32 ToSunday = (6 - (int32)Now.GetDayOfWeek() + 7) % 7;
	const FDateTime Fireworks = ToDateTime(LyudFest::AddDays(Today, ToSunday)) + FTimespan::FromHours(LyudStreet::WfairFireworksAt);
	const double HoursTo = (Fireworks - Now).GetTotalHours();
	return HoursTo <= 24.0 && HoursTo >= -1.0;
}

void ULyudFestivalSubsystem::UpdateShowPrefetch(const FDateTime& Now)
{
	// looked at once a game hour (and after a jump of the clock: a new hour), not at every update
	const int64 HourKey = Now.GetTicks() / ETimespan::TicksPerHour;
	if (HourKey == ShowPrefetchHour || !Calendar)
	{
		return;
	}
	ShowPrefetchHour = HourKey;
	const bool bWant = ShowsWithinADay(Now);
	if (bWant)
	{
		// (asked again each hour: one that was still loading at the last ask is only found)
		for (const TCHAR* const Asset : FestivalShowAssets)
		{
			ULyudPrefetch::Ready(this, Asset);
		}
		bShowsPrefetched = true;
	}
	else if (bShowsPrefetched)
	{
		// over: let go, and of what the shows looked up for themselves (looked up again at the next festival)
		for (const TCHAR* const Asset : FestivalShowAssets)
		{
			ULyudPrefetch::Release(this, Asset);
		}
		if (Shows.Num() == 0 && Music.Num() == 0)
		{
			LoopSounds.Reset();
			MusicSounds.Reset();
			bMusicLooked = false;
			bShowsPrefetched = false;
		}
	}
}

void ULyudFestivalSubsystem::Deinitialize()
{
	for (auto& It : Decor)
	{
		if (IsValid(It.Value)) It.Value->Destroy();
	}
	for (auto& It : Shows)
	{
		if (IsValid(It.Value)) It.Value->Destroy();
	}
	if (IsValid(StreetBunting))
	{
		StreetBunting->Destroy();
	}
	StreetBunting = nullptr;
	Decor.Empty();
	Shows.Empty();
	Music.Empty();
	bRunning = false;
	Super::Deinitialize();
}

void ULyudFestivalSubsystem::Tick(float DeltaTime)
{
	TickHero(DeltaTime);
	// the calendar moved since the last frame (a sleep, a developer's jump, a load): the new hour's phases and day off go to
	// the people's life at once, not up to two seconds later, so the townsfolk it re-places over the next frames after a jump
	// already see the gatherings (at noon of the Big Sun the square had a handful of people for a game half-hour: they had all
	// been given other things to do before the zenith's gathering came; tools/peoplesim/run.sh festcrowd)
	const double CalNowTick = CalSeconds(GetWorld());
	const bool bCalJumped = TickCal > 0.0 && (CalNowTick < TickCal - 1.0 || CalNowTick - TickCal > 900.0);
	TickCal = CalNowTick;
	Timer -= DeltaTime;
	if (Timer > 0.f && !bCalJumped)
	{
		return;
	}
	Timer = 2.f;
	Update();
	HoldAmbientMusic();
}

void ULyudFestivalSubsystem::HoldAmbientMusic()
{
	// a festival's tune and an ambient cue at once clashed (two keys, two tempos): near a tune the ambient music steps back
	// (it fades and waits), and comes back a breath after the hero has walked away from it or the tune's phase ended
	bool bNear = false;
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector Ear = Cam->GetCameraLocation();
		const double Reach = bTuneHoldsMusic ? 13000.0 : 10000.0;
		for (const TPair<FName, TObjectPtr<UAudioComponent>>& Tune : Music)
		{
			const UAudioComponent* TuneAudio = Tune.Value.Get();
			if (IsValid(TuneAudio) && MusicSounds.Contains(TuneAudio->Sound) && FVector::DistSquared(TuneAudio->GetComponentLocation(), Ear) < Reach * Reach)
			{
				bNear = true;
				break;
			}
		}
	}
	if (bNear != bTuneHoldsMusic)
	{
		bTuneHoldsMusic = bNear;
		if (ULyudSoundscapeSubsystem* TuneScape = ULyudSoundscapeSubsystem::Get(this))
		{
			TuneScape->SetMusicHold(this, bNear);
		}
	}
}

void ULyudFestivalSubsystem::LoadFired()
{
	if (!Calendar)
	{
		return;
	}
	Calendar->Fired.clear();
	for (const FString& S : FiredTriggers)
	{
		FString Trigger, Day;
		LyudFest::FDate D;
		if (S.Split(TEXT("|"), &Trigger, &Day) && ParseDateKey(Day, D.Y, D.M, D.D))
		{
			Calendar->Fire(TCHAR_TO_UTF8(*Trigger), D);
		}
	}
}

void ULyudFestivalSubsystem::Fire(FName Trigger)
{
	if (!Calendar)
	{
		return;
	}
	const FString Key = Trigger.ToString() + TEXT("|") + FestivalDateKey(ToDate(UGameCalendar::NowIn(GetWorld())));
	FiredTriggers.AddUnique(Key);
	LoadFired();
	UE_LOG(LogTemp, Display, TEXT("Festivals: fired %s"), *Key);
	Timer = 0.f;
}

void ULyudFestivalSubsystem::CheckFirstSnow(const FDateTime& Now)
{
	// the first snow that lies white on the ground in a winter (October to April) fires first_snow once a winter
	const int32 M = Now.GetMonth();
	if (M > 4 && M < 10)
	{
		return;
	}
	if (ULyudWinterSubsystem::SnowOnGround(GetWorld(), 0.f) < 0.35f)
	{
		return;
	}
	const int32 Winter = M >= 10 ? Now.GetYear() : Now.GetYear() - 1;
	for (const FString& S : FiredTriggers)
	{
		int32 Y = 0, Mo = 0, D = 0;
		if (S.StartsWith(TEXT("first_snow|")) && ParseDateKey(S.Mid(11), Y, Mo, D) && (Mo >= 10 ? Y : Y - 1) == Winter)
		{
			return;
		}
	}
	Fire(TEXT("first_snow"));
}

void ULyudFestivalSubsystem::CheckAfterStorm(const FDateTime& Now)
{
	// the morning after a gale the sea has thrown amber on the beach (the trigger "after_storm": amber_morning). Looked at
	// once a game hour between 5 and 8: it blew 15 m/s or more at some hour of the last eighteen, and has dropped by now
	const int32 HourKey = Now.GetDayOfYear() * 24 + Now.GetHour();
	if (HourKey == LastStormLook || Now.GetHour() < 5 || Now.GetHour() > 8)
	{
		return;
	}
	LastStormLook = HourKey;
	const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(GetWorld());
	if (!Weather || Weather->GetStateAt(Now).WindSpeed > 9.f)
	{
		return;
	}
	float Worst = 0.f;
	for (int32 Back = 4; Back <= 18; Back += 2)
	{
		Worst = FMath::Max(Worst, Weather->GetStateAt(Now - FTimespan::FromHours(Back)).WindSpeed);
	}
	if (Worst < 15.f)
	{
		return;
	}
	// not two mornings in a row: once in ten days
	for (const FString& S : FiredTriggers)
	{
		int32 Y = 0, Mo = 0, D = 0;
		if (S.StartsWith(TEXT("after_storm|")) && ParseDateKey(S.Mid(12), Y, Mo, D) &&
			FMath::Abs((FDateTime(Now.GetYear(), Now.GetMonth(), Now.GetDay()) - FDateTime(Y, Mo, D)).GetTotalDays()) < 10.0)
		{
			return;
		}
	}
	Fire(TEXT("after_storm"));
}

ALyudSky* ULyudFestivalSubsystem::FindSky() const
{
	ALyudSky* Sky = SkyCache.Get();
	if (!Sky)
	{
		if (TActorIterator<ALyudSky> It(GetWorld()); It)
		{
			Sky = *It;
			SkyCache = Sky;
		}
	}
	return Sky;
}

float ULyudFestivalSubsystem::Night() const
{
	if (const ALyudSky* Sky = FindSky())
	{
		return FMath::Clamp((3.f - Sky->SunAltitude()) / 9.f, 0.f, 1.f);
	}
	const float H = UGameCalendar::NowIn(GetWorld()).GetTimeOfDay().GetTotalHours();
	return (H < 7.f || H > 18.f) ? 1.f : 0.f;
}

void ULyudFestivalSubsystem::Update()
{
	if (!Calendar)
	{
		return;
	}
	UWorld* World = GetWorld();
	int32 FiredCount = 0;
	for (const auto& It : Calendar->Fired) FiredCount += (int32)It.second.size();
	if (FiredCount != FiredTriggers.Num())
	{
		LoadFired();     // the save restored them after BeginPlay
	}
	const FDateTime Now = UGameCalendar::NowIn(World);
	CheckFirstSnow(Now);
	CheckAfterStorm(Now);
	const LyudFest::FDate Today = ToDate(Now);
	const float Hour = (float)Now.GetTimeOfDay().GetTotalHours();
	UpdateShowPrefetch(Now);
	// the sky of a festival's day: the star stands nearer, the weather is held fair (eased in over days by the calendar)
	{
		const LyudFest::FSky Sky = CVarFestivalSky.GetValueOnGameThread() != 0 ? Calendar->SkyAt(Today, Hour) : LyudFest::FSky();
		SkySun = Sky.SunApproach;
		SkyClear = Sky.Clear;
		if (ALyudSky* SkyActor = FindSky())
		{
			SkyActor->SetSunApproach(1.f + SkySun, 1.f + 0.25f * SkySun);
		}
		if (ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(World))
		{
			Weather->SetFairSky(SkyClear);
		}
	}
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(World);
	// what was told to a people's life that has since been stopped or started again (lyud.People 0 / 1) is gone with it:
	// the new one is told again; while it is off nothing can be told
	const LyudPeople::FWorld* SimNow = People ? People->GetSim() : nullptr;
	if (!SimNow)
	{
		People = nullptr;
	}
	if (SimNow != LastSim || (SimNow && SimNow->Gatherings.size() < (size_t)Gatherings.Num()))
	{
		LastSim = SimNow;
		Gatherings.Reset();
		bDayOffSent = false;
		bStayUpSent = false;
	}
	// three lanterns a night, also while a market or a fair of many days keeps a festival on: the night turns at noon, not
	// at midnight, or an evening that runs past 0:00 would give three more
	const int32 LanternNightNow = (int32)((Now - FTimespan::FromHours(12.0)).GetTicks() / ETimespan::TicksPerDay);
	if (LanternNightNow != LanternNight)
	{
		LanternNight = LanternNightNow;
		HeroLanternsTonight = 0;
	}
	const FString DayKeyNow = FestivalDateKey(Today);
	if (DayKeyNow != HeroDay)
	{
		HeroDay = DayKeyNow;
		HeroVisited.Reset();
		HeroWatched.Reset();
		Watched.Reset();
		HeroWished = false;
		QuestStarted.Reset();
		SavedHeroEvents.RemoveAll([this](const FString& M) { return !M.StartsWith(HeroDay); });
		// every mark of HeroEvents begins with a day's key: the day before's can never match again, and keeping them would
		// grow the set by every festival day of a long session
		HeroEvents.Reset();
	}

	// public holiday
	std::string OffId;
	const bool bOff = Calendar->IsDayOff(Today, &OffId);
	if (bOff != bDayOff || !bDayOffSent)
	{
		bDayOff = bOff;
		bDayOffSent = People && TrySetDayOff(People, 0, bOff);
	}

	TMap<FName, TArray<FString>> WantDecor;     // festival.venue -> kinds
	TMap<FName, FLyudVenue> DecorVenue;
	TSet<FName> PartyDecor;
	TSet<FName> WantGather, WantPhases;
	TMap<FName, FString> WantShows;             // key -> show
	TMap<FName, double> ShowEnds;
	TMap<FName, FName> ShowVenue;
	TMap<FString, int32> Claimed;               // venue -> festival
	TArray<FLyudFestivalNow> NewActive;
	TArray<FName> NewDishes, NewFoods;
	float WantStayUp = 0.f;
	bool bWantStreet = false;
	const double NowCal = CalSeconds(World);

	for (const LyudFest::FActive& A : Calendar->At(Today, Hour))
	{
		const LyudFest::FFestival& F = Calendar->Festivals[A.Festival];
		const FString FId = UTF8_TO_TCHAR(F.Id.c_str());
		auto Claim = [&](const FString& V) -> bool
		{
			if (const int32* By = Claimed.Find(V))
			{
				return *By == A.Festival;
			}
			Claimed.Add(V, A.Festival);
			return true;
		};
		// decorations
		for (const std::string& DecorKind : F.Decor)
		{
			bWantStreet |= DecorKind == "street_bunting";
		}
		TArray<FString> DV;
		for (const std::string& V : F.DecorVenues) DV.AddUnique(UTF8_TO_TCHAR(V.c_str()));
		if (DV.Num() == 0)
		{
			for (const LyudFest::FPhase& P : F.Phases) DV.AddUnique(UTF8_TO_TCHAR(P.Venue.c_str()));
		}
		bool bAny = false;
		for (const FString& V : DV)
		{
			if (!Claim(V) || F.Decor.empty())
			{
				continue;
			}
			const FLyudVenue Ve = FindVenue(*V);
			if (!Ve.bValid)
			{
				continue;
			}
			// the stage and the tree belong on the square, stalls on the fair; a festival without a square (or a fair) puts them
			// at its first venue
			const FString StageAt = DV.Contains(TEXT("square")) ? FString(TEXT("square")) : DV[0];
			const FString StallsAt = DV.Contains(TEXT("fair")) ? FString(TEXT("fair")) : DV[0];
			TArray<FString> Kinds;
			for (const std::string& K : F.Decor)
			{
				const FString Kind = UTF8_TO_TCHAR(K.c_str());
				if (((Kind == TEXT("stage") || Kind == TEXT("tree")) && V != StageAt) || (Kind == TEXT("stalls") && V != StallsAt))
				{
					continue;
				}
				Kinds.Add(Kind);
			}
			if (Kinds.Num() == 0)
			{
				continue;
			}
			const FName Key(*(FId + TEXT(".") + V));
			WantDecor.Add(Key, Kinds);
			DecorVenue.Add(Key, Ve);
			bAny = true;
		}
		// the program
		FLyudFestivalNow Entry;
		Entry.Id = *FId;
		Entry.Name = FestivalName(Entry.Id);
		Entry.Hours = A.Rel;
		for (const int32 PiIdx : A.Phases)
		{
			const LyudFest::FPhase& P = F.Phases[PiIdx];
			const FString V = UTF8_TO_TCHAR(P.Venue.c_str());
			if (!Claim(V))
			{
				continue;
			}
			const FString PId = UTF8_TO_TCHAR(P.Id.c_str());
			const FName Key(*(FId + TEXT(".") + PId));
			bAny = true;
			if (Entry.Phase.IsNone())
			{
				Entry.Phase = *PId;
				Entry.Venue = *V;
			}
			WantPhases.Add(Key);
			const FLyudVenue Ve = FindVenue(*V);
			// the phase's day's 00:00 in calendar seconds: its end is when the shows stop
			const int32 Day = (int32)FMath::FloorToFloat(A.Rel / 24.f);
			const int32 PhaseDay = P.Day >= 0 ? P.Day : Day;
			const double DayStart = (ToDateTime(A.Start) + FTimespan::FromDays(PhaseDay) - FDateTime(2000, 1, 1)).GetTotalSeconds();
			const double Ends = DayStart + P.To * 3600.0;
			if (Ve.bValid)
			{
				WantGather.Add(Key);
				// what the watchers look at moves across the sky (the sun, the moon): they are turned after it every 20 minutes
				const bool bMovingFace = P.Face == "sun" || P.Face == "moon";
				const double* FaceSent = FaceSentAt.Find(Key);
				const bool bTurn = bMovingFace && Gatherings.Contains(Key) && FaceSent && FMath::Abs(NowCal - *FaceSent) > 1200.0;
				if ((!Gatherings.Contains(Key) || bTurn) && People)
				{
					if (bMovingFace)
					{
						FaceSentAt.Add(Key, NowCal);
					}
					const FVector Face = FacePoint(Ve, UTF8_TO_TCHAR(P.Face.c_str()), Now);
					// the people's life spreads a gathering over every place of a kind (the square's 25 + 300 audience slots, the
					// fair's 56 stalls' places); a concert's watchers stand in the square's audience
					const FName Where = (P.Face == "stage" && V == TEXT("square") && Ve.bPlanStage) ? FName(TEXT("S-SQUARE-AUDIENCE")) : FName(*V);
					bHasGatherings = TrySetGathering(People, 0, Key, Where, FMath::Fmod(P.From + 48.f, 24.f), FMath::Fmod(P.To + 48.f, 24.f), P.Pull, FString(UTF8_TO_TCHAR(P.Mode.c_str())), Face);
				}
				if (People && (!bHasGatherings || CVarFestivalStub.GetValueOnGameThread() > 0))
				{
					StubGather(People, Key, Ve, UTF8_TO_TCHAR(P.Mode.c_str()), P.Pull);
				}
			}
			if (P.Pull >= 0.6f && Ve.bValid)
			{
				// the crowd's murmur where people gather
				const FName CrowdKey(*(Key.ToString() + TEXT(".crowd")));
				WantShows.Add(CrowdKey, TEXT("crowd"));
				ShowEnds.Add(CrowdKey, Ends);
				ShowVenue.Add(CrowdKey, *V);
			}
			for (const std::string& S : P.Show)
			{
				const FString Show = UTF8_TO_TCHAR(S.c_str());
				if (Show == TEXT("stage_lights"))
				{
					for (const auto& D : WantDecor)
					{
						if (D.Key.ToString().StartsWith(FId + TEXT(".")))
						{
							PartyDecor.Add(D.Key);
						}
					}
					continue;
				}
				const FName ShowKey(*(Key.ToString() + TEXT(".") + Show));
				WantShows.Add(ShowKey, Show);
				ShowEnds.Add(ShowKey, Ends);
				ShowVenue.Add(ShowKey, *V);
			}
		}
		// the shows' "soon" notes: ten minutes before
		for (const LyudFest::FPhase& P : F.Phases)
		{
			for (int32 Day = 0; Day < F.Days; Day++)
			{
				if (P.Day >= 0 && P.Day != Day) continue;
				const float From = Day * 24.f + P.From;
				if (A.Rel >= From - 0.17f && A.Rel < From && !P.Show.empty())
				{
					const FString Show = UTF8_TO_TCHAR(P.Show[0].c_str());
					if (Show == TEXT("fireworks") || Show == TEXT("sky_lanterns") || Show == TEXT("bonfire") || Show == TEXT("firecrackers") ||
						Show == TEXT("water_lanterns"))
					{
						const FString Mark = FestivalDateKey(Today) + TEXT("|") + FId + TEXT(".") + UTF8_TO_TCHAR(P.Id.c_str());
						if (!Announced.Contains(Mark))
						{
							Announced.Add(Mark);
							if (ULyudGameScreen* Screen = ULyudGameScreen::Get(World))
							{
								Screen->Toast(LyudText::Get(TEXT("festival.soon.") + Show));
							}
						}
					}
				}
			}
		}
		// tonight people stay up for it (Late counts from its first day's 00:00), and its dishes are on the menu today
		if (F.Late > 0.f && A.Rel >= 0.f)
		{
			const float DayStartRel = FMath::FloorToFloat(A.Rel / 24.f) * 24.f;
			if (A.Rel < F.Late)
			{
				WantStayUp = FMath::Max(WantStayUp, F.Late - DayStartRel);
			}
		}
		if (bAny)
		{
			NewActive.Add(Entry);
			// its quest is on from its day's morning (07:00, like the "today" note), not from its first phase: the wish bamboo
			// is up hours before Tanabata's first phase, and a wish tied then must count
			if (Hour >= 7.f && A.Rel >= 0.f && A.Rel < F.Days * 24.f && !QuestStarted.Contains(Entry.Id))
			{
				QuestStarted.Add(Entry.Id);
				HeroEvent(DayKeyNow, TEXT("festival"), FId);
			}
			if (Hour >= 7.f && Hour < 22.f && A.Rel >= 0.f)
			{
				Announce(FestivalDateKey(Today), FId);
			}
			else if (A.Rel < 0.f && A.Phase >= 0 && F.Phases[A.Phase].Id == "eve")
			{
				// its eve has a program of its own (the Big Sun's: the town looks at the star the evening before)
				Announce(FestivalDateKey(Today), FId, TEXT("eve"));
			}
		}
	}
	Active = NewActive;
	// the dishes: every holiday whose day it is (all day, like IsFestivalToday), or whose night still runs past midnight
	for (int32 Fi = 0; Fi < (int32)Calendar->Festivals.size(); Fi++)
	{
		const LyudFest::FFestival& Fe = Calendar->Festivals[Fi];
		if (Fe.Rule == "weekly" || (Fe.Menu.empty() && Fe.Foods.empty()))
		{
			continue;
		}
		bool bToday = false;
		for (int32 D = 0; D < Fe.Days && !bToday; D++)
		{
			bToday = Calendar->StartsOn(Fi, LyudFest::AddDays(Today, -D));
		}
		for (const FLyudFestivalNow& A : Active)
		{
			bToday |= A.Hours >= 0.f && A.Id == FName(UTF8_TO_TCHAR(Fe.Id.c_str()));
		}
		if (bToday)
		{
			for (const std::string& D : Fe.Menu) NewDishes.AddUnique(UTF8_TO_TCHAR(D.c_str()));
			for (const std::string& D : Fe.Foods) NewFoods.AddUnique(UTF8_TO_TCHAR(D.c_str()));
		}
	}
	Dishes = NewDishes;
	Foods = NewFoods;
	if (!FMath::IsNearlyEqual(WantStayUp, StayUp) || !bStayUpSent)
	{
		StayUp = WantStayUp;
		bStayUpSent = People && TrySetStayUp(People, 0, StayUp);
	}

	// decorations: up / down. Taken down out of the player's sight: at DecorTo (midnight mostly) a square of poles, strings
	// and a stage must not vanish in front of him; kept while on screen, five minutes at most (not after a sleep or a jump)
	const bool bDecorJump = LastCal > 0.0 && (NowCal < LastCal - 1.0 || NowCal - LastCal > 3.0 * 3600.0);
	for (auto It = Decor.CreateIterator(); It; ++It)
	{
		AActor* DecorActor = It.Value();
		if (!IsValid(DecorActor))
		{
			It.RemoveCurrent();
		}
		else if (WantDecor.Contains(It.Key()))
		{
			if (DecorActor->GetLifeSpan() > 0.f)
			{
				DecorActor->SetLifeSpan(0.f);      // wanted again (the clock set back) before it went
			}
		}
		else if (!bDecorJump && DecorActor->WasRecentlyRendered(1.f))
		{
			if (DecorActor->GetLifeSpan() <= 0.f)
			{
				DecorActor->SetLifeSpan(300.f);
				if (ALyudFestivalDecor* Leaving = Cast<ALyudFestivalDecor>(DecorActor))
				{
					Leaving->SetLights(Night(), false);       // the stage's show is over
				}
			}
		}
		else
		{
			DecorActor->Destroy();
			It.RemoveCurrent();
		}
	}
	const float NightNow = Night();
	bool bBuilt = false;     // at most one decoration built per update (each is a few thousand triangles made in code)
	for (const auto& W : WantDecor)
	{
		if (!Decor.Contains(W.Key) && !bBuilt)
		{
			bBuilt = true;
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			const FLyudVenue& Ve = DecorVenue[W.Key];
			if (ALyudFestivalDecor* D = World->SpawnActor<ALyudFestivalDecor>(FVector::ZeroVector, FRotator::ZeroRotator, SP))
			{
				D->Build(Ve, W.Value, FestivalHash(W.Key.ToString()));
				Decor.Add(W.Key, D);
			}
		}
		if (ALyudFestivalDecor* D = Cast<ALyudFestivalDecor>(Decor.FindRef(W.Key)))
		{
			D->SetLights(NightNow, PartyDecor.Contains(W.Key));
		}
	}

	// the town's own pennant strings across the lanes (decor kind "street_bunting"): one actor for the whole town
	const int32 StreetForce = CVarStreetBunting.GetValueOnGameThread();
	bWantStreet = StreetForce < 0 ? bWantStreet : StreetForce > 0;
	if (!bWantStreet && IsValid(StreetBunting))
	{
		// like the venues' decorations: not taken down in front of him (five minutes at most); at once when the
		// developer's switch says so
		if (bDecorJump || StreetForce >= 0 || !StreetBunting->WasRecentlyRendered(1.f))
		{
			StreetBunting->Destroy();
			StreetBunting = nullptr;
		}
		else if (StreetBunting->GetLifeSpan() <= 0.f)
		{
			StreetBunting->SetLifeSpan(300.f);
		}
	}
	else if (bWantStreet && IsValid(StreetBunting) && StreetBunting->GetLifeSpan() > 0.f)
	{
		StreetBunting->SetLifeSpan(0.f);
	}
	else if (bWantStreet && !IsValid(StreetBunting) && !bBuilt)
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		if (ALyudStreetBunting* Street = World->SpawnActor<ALyudStreetBunting>(FVector::ZeroVector, FRotator::ZeroRotator, SP))
		{
			Street->Build(FestivalHash(TEXT("street_bunting")));
			StreetBunting = Street;
		}
	}

	// gatherings
	for (auto It = Gatherings.CreateIterator(); It; ++It)
	{
		if (!WantGather.Contains(*It))
		{
			if (People) TryClearGathering(People, 0, *It);
			FaceSentAt.Remove(*It);
			It.RemoveCurrent();
		}
	}
	Gatherings.Append(WantGather);
	for (auto It = StubOrdered.CreateIterator(); It; ++It)
	{
		FString Phase, Who;
		It->Split(TEXT("|"), &Phase, &Who);
		if (!WantGather.Contains(FName(*Phase)))
		{
			It.RemoveCurrent();
		}
	}

	// phase events
	for (const FName& K : WantPhases)
	{
		if (!RunningPhases.Contains(K))
		{
			FString FId, PId;
			K.ToString().Split(TEXT("."), &FId, &PId);
			OnPhaseStart.Broadcast(*FId, *PId);
			ULyudQuests::Notify(this, TEXT("festival"), FId);
			UE_LOG(LogTemp, Display, TEXT("Festivals: %s starts"), *K.ToString());
		}
	}
	for (const FName& K : RunningPhases)
	{
		if (!WantPhases.Contains(K))
		{
			FString FId, PId;
			K.ToString().Split(TEXT("."), &FId, &PId);
			OnPhaseEnd.Broadcast(*FId, *PId);
			UE_LOG(LogTemp, Display, TEXT("Festivals: %s ends"), *K.ToString());
		}
	}
	RunningPhases = WantPhases;

	// shows: the self-running ones (fireworks, lanterns, the bonfire) end by their own clock; the music stops with its phase
	// the calendar was moved (a sleep, a developer's jump): back, or on by more than three hours since the last update
	const bool bJumped = LastCal > 0.0 && (NowCal < LastCal - 1.0 || NowCal - LastCal > 3.0 * 3600.0);
	LastCal = NowCal;
	for (auto It = Shows.CreateIterator(); It; ++It)
	{
		AActor* ShowActor = It.Value();
		if (!IsValid(ShowActor))
		{
			It.RemoveCurrent();
		}
		else if (!WantShows.Contains(It.Key()))
		{
			if (bJumped)
			{
				// the calendar moved: it belongs to another hour or day, gone at once
				ShowActor->Destroy();
			}
			else
			{
				// its phase is over: a little while for the last shells, then gone; the sky lanterns already up fly on and go
				// when the last one is out of sight. Told to stop, so a clock set back before its end starts nothing new
				if (ALyudSkyLanterns* StoppedLanterns = Cast<ALyudSkyLanterns>(ShowActor))
				{
					StoppedLanterns->StopShow();
				}
				else if (ALyudFireworks* StoppedFireworks = Cast<ALyudFireworks>(ShowActor))
				{
					StoppedFireworks->StopShow();
				}
				if (ALyudKites* StoppedKites = Cast<ALyudKites>(ShowActor))
				{
					StoppedKites->StopShow();      // pulled in, then it goes by itself
				}
				else
				{
					ShowActor->SetLifeSpan(ShowActor->IsA<ALyudSkyLanterns>() ? 1200.f : 20.f);
				}
			}
			It.RemoveCurrent();
		}
	}
	if (bJumped)
	{
		// lanterns of a phase that ended before the jump are no longer in Shows and would fly on into another day
		TSet<const AActor*> KeptShows;
		for (const auto& Kept : Shows)
		{
			KeptShows.Add(Kept.Value.Get());
		}
		for (TActorIterator<ALyudSkyLanterns> LanternIt(World); LanternIt; ++LanternIt)
		{
			if (!KeptShows.Contains(*LanternIt))
			{
				LanternIt->Destroy();
			}
		}
	}
	for (auto It = Music.CreateIterator(); It; ++It)
	{
		if (!WantShows.Contains(It.Key()) || !IsValid(It.Value()))
		{
			if (IsValid(It.Value()))
			{
				It.Value()->FadeOut(4.f, 0.f);
				if (AActor* Holder = It.Value()->GetOwner())
				{
					Holder->SetLifeSpan(5.f);
				}
			}
			It.RemoveCurrent();
		}
	}
	for (const auto& W : WantShows)
	{
		if (Shows.Contains(W.Key))
		{
			continue;
		}
		if (const TObjectPtr<UAudioComponent>* M = Music.Find(W.Key))
		{
			// the volume sliders, looked at with every update (the fade's own level multiplies with it)
			(*M)->SetVolumeMultiplier(LyudFestVolume(this, W.Value == TEXT("music")));
			// the tunes are about two minutes and not looped: the next one starts when one ends
			if (!(*M)->IsPlaying())
			{
				// at the volume it was started with (StartMusic 0.8, StartSound 0.45 the crowd, 0.9 drums and bells)
				(*M)->FadeIn(1.f, W.Value == TEXT("crowd") ? 0.45f : (W.Value == TEXT("music") ? 0.8f : 0.9f));
			}
			continue;
		}
		const FLyudVenue Ve = FindVenue(ShowVenue[W.Key]);
		if (!Ve.bValid)
		{
			continue;
		}
		if (W.Value == TEXT("music"))
		{
			StartMusic(W.Key, Ve);
		}
		else if (W.Value == TEXT("drums") || W.Value == TEXT("bells") || W.Value == TEXT("crowd"))
		{
			// sounds of the phase (procedural, tools/festival_sounds.py): drums by the stage, bells, the crowd's murmur
			const TCHAR* Name = W.Value == TEXT("drums") ? TEXT("S_drums_loop_01") : (W.Value == TEXT("bells") ? TEXT("S_bells_01") : TEXT("S_crowd_loop_01"));
			const FVector At = W.Value == TEXT("crowd") ? Ve.Center : (Ve.bPlanStage ? Ve.StageAt : Ve.Center + FRotator(0.f, Ve.Yaw, 0.f).Vector() * Ve.Radius * 0.6f);
			StartSound(W.Key, Name, At + FVector(0.f, 0.f, 200.f), W.Value == TEXT("crowd") ? 0.45f : 0.9f, Ve.Radius);
		}
		else if (ShowEnds[W.Key] > NowCal)
		{
			StartShow(W.Key, W.Value, Ve, ShowEnds[W.Key]);
		}
	}
}

void ULyudFestivalSubsystem::StubGather(UPeopleLifeSubsystem* People, FName Key, const FLyudVenue& V, const FString& Mode, float Pull)
{
	// Until the people's life has gatherings of its own (SetGathering), the festival sends some of the people who are free
	// now to a place of theirs nearest the venue, with an activity that fits the phase's mode: they talk in groups on the
	// square, look at the show from the beach, sit on the benches. Each person is asked once a phase, by a fixed chance.
	const LyudPeople::FWorld* Sim = People->GetSim();
	if (!Sim)
	{
		return;
	}
	struct FFit { const char* Activity; TArray<FString> Kinds; };
	FFit Fit = { "chat", { TEXT("square"), TEXT("town_square") } };
	if (Mode == TEXT("watch"))
	{
		Fit = { "sun_watch", { TEXT("beach"), TEXT("square"), TEXT("promenade"), TEXT("lookout") } };
	}
	else if (Mode == TEXT("sit"))
	{
		// the kinds of PeopleData with bench slots: the promenade's, the town's, the yards' (yard_spots.json)
		Fit = { "sit_bench", { TEXT("promenade"), TEXT("bench"), TEXT("yard_bench") } };
	}
	if (Sim->FindActivity(Fit.Activity) < 0)
	{
		return;
	}
	// the people's places of those kinds nearest the venue (a few, so a crowd spreads over them)
	TArray<TPair<float, FString>> Near;
	for (const LyudPeople::FPlace& Pl : Sim->Places)
	{
		if (Pl.Island == 0 && Fit.Kinds.Contains(FString(UTF8_TO_TCHAR(Pl.Kind.c_str()))))
		{
			const float D = FVector::Dist2D(FVector(Pl.Portal.X, Pl.Portal.Y, 0.f) * 100.f, V.Center);
			Near.Add({ D, UTF8_TO_TCHAR(Pl.Id.c_str()) });
		}
	}
	if (Near.Num() == 0)
	{
		return;
	}
	Near.Sort([](const TPair<float, FString>& A, const TPair<float, FString>& B) { return A.Key < B.Key; });
	const float Chance = FMath::Clamp(Pull * 0.45f, 0.05f, 0.9f);
	int32 Sent = 0;
	for (int32 Id = 0; Id < (int32)Sim->People.size(); Id++)
	{
		const LyudPeople::FPerson& P = Sim->People[Id];
		const FString Mark = Key.ToString() + TEXT("|") + UTF8_TO_TCHAR(P.Key.c_str());
		if (StubOrdered.Contains(Mark))
		{
			continue;
		}
		// only someone doing something of their own free time (not asleep, at work, at school, away or on a ride)
		const bool bBusy = P.State == LyudPeople::EState::Riding || P.State == LyudPeople::EState::Away ||
			P.State == LyudPeople::EState::Waiting || P.bTrain || P.Island != 0 ||
			(P.Activity >= 0 && !Sim->Activities[P.Activity].bFree);
		if (bBusy)
		{
			continue;
		}
		StubOrdered.Add(Mark);
		uint32 H = FestivalHash(Mark);
		if (LyudFestParts::Rand01(H) > Chance * (P.bChild ? 0.8f : 1.f))
		{
			continue;
		}
		for (int32 I = 0; I < FMath::Min(3, Near.Num()); I++)
		{
			if (People->Order(Id, UTF8_TO_TCHAR(Fit.Activity), Near[(I + Id) % FMath::Min(3, Near.Num())].Value))
			{
				Sent++;
				break;
			}
		}
	}
	if (Sent > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("Festivals: %d people sent to %s (%s at %s)"), Sent, *Key.ToString(), UTF8_TO_TCHAR(Fit.Activity), *Near[0].Value);
	}
}

void ULyudFestivalSubsystem::Announce(const FString& Day, const FString& Id, const TCHAR* Note)
{
	const bool bToday = FCString::Strcmp(Note, TEXT("today")) == 0;
	const FString Mark = Day + TEXT("|") + Id + (bToday ? FString() : FString(TEXT(".")) + Note);
	if (Announced.Contains(Mark))
	{
		return;
	}
	Announced.Add(Mark);
	// keep the list short: the last few weeks are enough not to repeat a note
	if (Announced.Num() > 120)
	{
		Announced.RemoveAt(0, Announced.Num() - 120);
	}
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(GetWorld()))
	{
		Screen->Toast(LyudText::Get(TEXT("festival.") + Id + TEXT(".") + Note));
	}
}

FVector ULyudFestivalSubsystem::FacePoint(const FLyudVenue& V, const FString& Face, const FDateTime& Now) const
{
	const FVector Fwd = FRotator(0.f, V.Yaw, 0.f).Vector();
	if (Face == TEXT("stage") && V.bPlanStage)
	{
		return V.StageAt + FVector(0.f, 0.f, 250.f);
	}
	if (Face == TEXT("tree") && V.bPlanStage)
	{
		return TreeSpot(V) + FVector(0.f, 0.f, 300.f);
	}
	if (Face == TEXT("bonfire"))
	{
		const FLyudVenue B = const_cast<ULyudFestivalSubsystem*>(this)->FindVenue(TEXT("bonfire"));
		if (B.bValid && B.Source.StartsWith(TEXT("City/")))
		{
			return B.Center + FVector(0.f, 0.f, 100.f);
		}
	}
	if (Face == TEXT("stage"))
	{
		return V.Center + Fwd * V.Radius * 0.65f + FVector(0.f, 0.f, 200.f);
	}
	if (Face == TEXT("tree"))
	{
		return V.Center - Fwd * V.Radius * 0.55f + FVector(0.f, 0.f, 300.f);
	}
	if (Face == TEXT("sea"))
	{
		return V.Center + V.SeaDir * 20000.f + FVector(0.f, 0.f, 9000.f);
	}
	if (Face == TEXT("bonfire"))
	{
		return V.Center + V.SeaDir * 600.f + FVector(0.f, 0.f, 100.f);
	}
	if (Face == TEXT("sky"))
	{
		return V.Center + V.SeaDir * 6000.f + FVector(0.f, 0.f, 30000.f);
	}
	if (Face == TEXT("sun"))
	{
		// where the star is now (local time UTC+2); once it is down, where it went: out over the sea
		const FSkyPosition Sun = LyudEphemeris::Sun(Now - FTimespan::FromHours(2), 54.96, 20.40);
		if (Sun.AltitudeDeg > 1.0)
		{
			const double A = FMath::DegreesToRadians(Sun.AzimuthDeg), Alt = FMath::DegreesToRadians(FMath::Max(Sun.AltitudeDeg, 3.0));
			return V.Center + FVector(-FMath::Sin(A) * FMath::Cos(Alt), FMath::Cos(A) * FMath::Cos(Alt), FMath::Sin(Alt)) * 50000.f;
		}
		return V.Center + V.SeaDir * 20000.f + FVector(0.f, 0.f, 3000.f);
	}
	if (Face == TEXT("moon"))
	{
		// where the moon is now (local time UTC+2), else up over the sea
		const FSkyPosition Moon = LyudEphemeris::Moon(Now - FTimespan::FromHours(2), 54.96, 20.40);
		if (Moon.AltitudeDeg > -2.0)
		{
			const double A = FMath::DegreesToRadians(Moon.AzimuthDeg), Alt = FMath::DegreesToRadians(FMath::Max(Moon.AltitudeDeg, 2.0));
			return V.Center + FVector(-FMath::Sin(A) * FMath::Cos(Alt), FMath::Cos(A) * FMath::Cos(Alt), FMath::Sin(Alt)) * 50000.f;
		}
		return V.Center + V.SeaDir * 6000.f + FVector(0.f, 0.f, 20000.f);
	}
	if (Face == TEXT("sunrise"))
	{
		// where the sun comes up that morning (the club's latitude; local time UTC+2 like the people's sun times)
		const FDateTime Midnight(Now.GetYear(), Now.GetMonth(), Now.GetDay());
		double Prev = -90.0;
		for (int32 M = 0; M <= 12 * 60; M += 4)
		{
			const FSkyPosition Sun = LyudEphemeris::Sun(Midnight + FTimespan::FromMinutes(M) - FTimespan::FromHours(2), 54.96, 20.40);
			if (Prev < -0.83 && Sun.AltitudeDeg >= -0.83)
			{
				const double A = FMath::DegreesToRadians(Sun.AzimuthDeg);
				return V.Center + FVector(-FMath::Sin(A), FMath::Cos(A), 0.f) * 50000.f + FVector(0.f, 0.f, 500.f);
			}
			Prev = Sun.AltitudeDeg;
		}
	}
	return FVector::ZeroVector;
}

void ULyudFestivalSubsystem::StartMusic(FName Key, const FLyudVenue& V)
{
	// a festival tune (audio/music/festival_<n>, tools/gen_sounds.py), a different one per festival where there are two
	if (!bMusicLooked)
	{
		bMusicLooked = true;
		for (int32 I = 1; I <= 2; I++)
		{
			const FString N = FString::Printf(TEXT("MU_festival_%d"), I);
			if (USoundBase* S = LyudFestLoadSound(this, FString::Printf(TEXT("/Game/Audio/Music/%s.%s"), *N, *N)))
			{
				MusicSounds.Add(S);
			}
		}
	}
	if (MusicSounds.Num() == 0)
	{
		return;     // no festival music imported yet: the festival is quiet
	}
	USoundBase* Sound = MusicSounds[((FestivalHash(Key.ToString()) >> 3) & 1) % MusicSounds.Num()];
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	AActor* Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), V.Center + FVector(0.f, 0.f, 300.f), FRotator::ZeroRotator, SP);
	if (!Holder)
	{
		return;
	}
	UAudioComponent* A = NewObject<UAudioComponent>(Holder);
	Holder->SetRootComponent(A);
	// from the stage when the square has one, else from the venue's far side
	A->SetWorldLocation((V.bPlanStage ? V.StageAt : V.Center + FRotator(0.f, V.Yaw, 0.f).Vector() * V.Radius * 0.6f) + FVector(0.f, 0.f, 300.f));
	A->SetSound(Sound);
	A->bOverrideAttenuation = true;
	A->AttenuationOverrides.bAttenuate = true;
	A->AttenuationOverrides.bSpatialize = true;
	A->AttenuationOverrides.AttenuationShapeExtents = FVector(V.Radius * 1.2f, 0.f, 0.f);
	A->AttenuationOverrides.FalloffDistance = 14000.f;
	A->bIsUISound = false;
	A->RegisterComponent();
	A->SetVolumeMultiplier(LyudFestVolume(this, true));
	A->FadeIn(4.f, 0.8f);
	Music.Add(Key, A);
}

ALyudFireworks* ULyudFestivalSubsystem::LaunchFireworks(const FVector& Watchers, float Seconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	// the barge as for a festival's venue (StartShow): 120 m out to sea, just over the water
	const FVector SeaDir = SeaDirAt(Watchers);
	FVector At = Watchers + SeaDir * 12000.f;
	const ALyudSea* Sea = ALyudSea::Get(World);
	At.Z = (Sea ? Sea->SeaLevel() : Watchers.Z) + 150.f;
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	ALyudFireworks* F = World->SpawnActor<ALyudFireworks>(At, FRotator::ZeroRotator, SP);
	if (F)
	{
		F->Setup(At, SeaDir, CalSeconds(World) + FMath::Max(Seconds, 5.f));
	}
	return F;
}

void ULyudFestivalSubsystem::StartShow(FName Key, const FString& Show, const FLyudVenue& V, double EndsAt)
{
	UWorld* World = GetWorld();
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	AActor* Made = nullptr;
	if (Show == TEXT("fireworks"))
	{
		// launched from a barge 120 m out to sea from the venue
		FVector At = V.Center + V.SeaDir * 12000.f;
		const ALyudSea* Sea = ALyudSea::Get(World);
		const float SeaZ = Sea ? Sea->SeaLevel() : V.Center.Z;
		At.Z = SeaZ + 150.f;
		if (ALyudFireworks* F = World->SpawnActor<ALyudFireworks>(At, FRotator::ZeroRotator, SP))
		{
			F->Setup(At, V.SeaDir, EndsAt);
			Made = F;
		}
	}
	else if (Show == TEXT("sky_lanterns"))
	{
		const FVector At = Ground(V.Center + V.SeaDir * 400.f);
		if (ALyudSkyLanterns* L = World->SpawnActor<ALyudSkyLanterns>(At, FRotator::ZeroRotator, SP))
		{
			L->Setup(At, V.SeaDir, EndsAt);
			Made = L;
		}
	}
	else if (Show == TEXT("meteors"))
	{
		if (ALyudMeteors* M = World->SpawnActor<ALyudMeteors>(FVector::ZeroVector, FRotator::ZeroRotator, SP))
		{
			M->Setup(EndsAt);
			Made = M;
		}
	}
	else if (Show == TEXT("bonfire"))
	{
		// the city plan's bonfire place on the beach, else a little way down the beach towards the sea
		const FLyudVenue Place = FindVenue(TEXT("bonfire"));
		const FVector At = Place.bValid && Place.Source.StartsWith(TEXT("City/")) ? Place.Center : Ground(V.Center + V.SeaDir * 600.f);
		if (ALyudBonfire* B = World->SpawnActor<ALyudBonfire>(At, FRotator::ZeroRotator, SP))
		{
			B->Setup(At, Key.ToString().StartsWith(TEXT("maslenitsa.")), EndsAt);
			Made = B;
		}
	}
	else if (Show == TEXT("water_lanterns"))
	{
		// set on the water at the beach's edge, drifting out
		const ALyudSea* Sea = ALyudSea::Get(World);
		FVector At = V.Center + V.SeaDir * FMath::Max(V.Radius * 1.1f, 1200.f);
		At.Z = Sea ? Sea->SeaLevel() : At.Z;
		if (ALyudSkyLanterns* L = World->SpawnActor<ALyudSkyLanterns>(At, FRotator::ZeroRotator, SP))
		{
			L->Setup(At, V.SeaDir, EndsAt, true);
			Made = L;
		}
	}
	else if (Show == TEXT("firecrackers"))
	{
		// on the venue's side towards the stage (or the sea), clear of the middle
		// toward the stage, turned to halfway between the strings across the square (like the tree) and clear of the stalls
		const FVector Want = V.bPlanStage ? (V.StageAt - V.Center).GetSafeNormal2D() : FRotator(0.f, V.Yaw, 0.f).Vector();
		const float Ang = FMath::RadiansToDegrees(FMath::Atan2(Want.Y, Want.X));
		const FVector Dir = FRotator(0.f, V.Yaw + FMath::RoundToFloat((Ang - V.Yaw) / 60.f) * 60.f + 60.f, 0.f).Vector();
		const FVector At = Ground(V.Center + Dir * V.Radius * 0.6f);
		if (ALyudFirecrackers* F = World->SpawnActor<ALyudFirecrackers>(At, FRotator::ZeroRotator, SP))
		{
			F->Setup(At, -Dir, EndsAt);
			Made = F;
		}
	}
	else if (Show == TEXT("kites"))
	{
		const FVector At = Ground(V.Center);
		if (ALyudKites* Kites = World->SpawnActor<ALyudKites>(At, FRotator::ZeroRotator, SP))
		{
			Kites->Setup(At, V.SeaDir, V.Radius, EndsAt);
			Made = Kites;
		}
	}
	else if (Show == TEXT("color_powder"))
	{
		if (ALyudColorPowder* C = World->SpawnActor<ALyudColorPowder>(V.Center, FRotator::ZeroRotator, SP))
		{
			C->Setup(V.Center, V.Radius, EndsAt);
			Made = C;
		}
	}
	if (Made)
	{
		Shows.Add(Key, Made);
		UE_LOG(LogTemp, Display, TEXT("Festivals: show %s at %s"), *Key.ToString(), *Made->GetActorLocation().ToString());
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// the hero at the festival

void ULyudFestivalSubsystem::StartSound(FName Key, const TCHAR* Asset, const FVector& At, float Volume, float Size)
{
	TObjectPtr<USoundBase>* Cached = LoopSounds.Find(Asset);
	if (!Cached)
	{
		USoundBase* Loaded = LyudFestLoadSound(this, FString::Printf(TEXT("/Game/Audio/Festival/%s.%s"), Asset, Asset));
		Cached = &LoopSounds.Add(Asset, Loaded);       // a missing one is remembered as missing
	}
	USoundBase* Sound = Cached->Get();
	if (!Sound)
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	AActor* Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), At, FRotator::ZeroRotator, SP);
	if (!Holder)
	{
		return;
	}
	UAudioComponent* A = NewObject<UAudioComponent>(Holder);
	Holder->SetRootComponent(A);
	A->SetWorldLocation(At);
	A->SetSound(Sound);
	A->bOverrideAttenuation = true;
	A->AttenuationOverrides.bAttenuate = true;
	A->AttenuationOverrides.bSpatialize = true;
	A->AttenuationOverrides.AttenuationShapeExtents = FVector(Size, 0.f, 0.f);
	A->AttenuationOverrides.FalloffDistance = 6000.f;
	A->RegisterComponent();
	A->SetVolumeMultiplier(LyudFestVolume(this));
	A->FadeIn(2.f, Volume);
	Music.Add(Key, A);      // stops with its phase and starts again when it ends, like the music
}

void ULyudFestivalSubsystem::HeroEvent(const FString& Day, FName Event, const FString& Target)
{
	const FString Mark = Day + TEXT("|") + Event.ToString() + TEXT("|") + Target;
	if (HeroEvents.Contains(Mark) || SavedHeroEvents.Contains(Mark))
	{
		return;
	}
	HeroEvents.Add(Mark);
	SavedHeroEvents.Add(Mark);
	ULyudQuests::Notify(this, Event, Target);
	UE_LOG(LogTemp, Display, TEXT("Festivals: the hero %s %s"), *Event.ToString(), *Target);
}

void ULyudFestivalSubsystem::TickHand(AHeroCharacter* Hero, float DeltaTime)
{
	if (HandFor <= 0.f && !bHandOut)
	{
		return;
	}
	HandFor -= DeltaTime;
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	const bool bFree = Reach && PC && !Hero->IsHandTaken() && !(Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this));
	if (HandFor <= 0.f || !bFree)
	{
		HandFor = 0.f;
		if (Reach && bHandOut)
		{
			Reach->ClearOverrideHold(this);
		}
		bHandOut = false;
		return;
	}
	// the open hand out to it, in the eyes' frame (the look's yaw), as far as the arm goes
	const FTransform Eyes(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f), Hero->EyeLocation());
	FVector Local = Eyes.InverseTransformPosition(HandAt);
	if (Local.Size() > 60.f)
	{
		Local = Local.GetSafeNormal() * 60.f;
	}
	FHeroHoldPose H;
	H.Pos = Local;
	H.FingerDir = FVector(1.f, 0.f, Local.Z > -20.f ? 0.4f : -0.3f).GetSafeNormal();
	H.PalmNormal = FVector(0.f, 0.f, Local.Z > -20.f ? 1.f : -1.f);
	H.Curl = 0.25f;
	H.PitchFollow = 0.f;
	H.BlendTime = 0.3f;
	Reach->SetOverrideHold(H, this, EHeroHoldPriority::Offer);
	bHandOut = true;
}

void ULyudFestivalSubsystem::TickHero(float DeltaTime)
{
	UWorld* World = GetWorld();
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// the E prompt: 0 none, 1 a sky lantern, 2 a floating lantern, 3 a wish on the bamboo (text built only on a change)
	auto Prompt = [&](int32 Kind)
	{
		// built again on a change, or when the language was switched while it shows
		// (and once the slot came free after another prompt took it; the language only while the line is still ours)
		const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
		if (UI && (Kind != PromptKind || (Kind != 0 && (!LineOwner || (LineOwner == this && PromptLanguage != LyudText::Language())))))
		{
			PromptLanguage = LyudText::Language();
			FText Text;
			if (Kind == 1) Text = LyudText::Get(TEXT("ui.festival.lantern_prompt"), { FStringFormatArg(30) });
			else if (Kind == 2) Text = LyudText::Get(TEXT("ui.festival.water_lantern_prompt"), { FStringFormatArg(20) });
			else if (Kind == 3) Text = LyudText::Get(TEXT("ui.festival.wish_prompt"));
			UI->SetPrompt(this, Text);
		}
		PromptKind = Kind;
	};
	TickHand(Hero, DeltaTime);
	if (!Hero || Active.Num() == 0)
	{
		Prompt(0);
		if (Active.Num() == 0)
		{
			HeroLanternsTonight = 0;       // (not while the player is a bird for a while: the night's three stay counted)
			if (LanternNight >= 0 && SavedLanternNight == LanternNight)
			{
				SavedLanterns = 0;
			}
		}
		Watched.Reset();
		return;
	}
	// no strings built per frame: today's key comes from Update, each event is sent once a day (HeroVisited / HeroWatched)
	const FVector At = Hero->GetActorLocation();
	// went to it: within a running phase's venue
	for (const FLyudFestivalNow& A : Active)
	{
		if (A.Phase.IsNone())
		{
			continue;
		}
		const FLyudVenue* V = Venues.Find(A.Venue);
		if (V && V->bValid && FVector::Dist2D(At, V->Center) < V->Radius * 1.4f + 1500.f)
		{
			if (!HeroVisited.Contains(TPair<FName, FName>(A.Id, A.Phase)))
			{
				HeroVisited.Add(TPair<FName, FName>(A.Id, A.Phase));
				HeroEvent(HeroDay, TEXT("festival_visit"), A.Id.ToString() + TEXT(".") + A.Phase.ToString());
				HeroEvent(HeroDay, TEXT("festival_visit"), A.Id.ToString());
			}
		}
	}
	// watched it: half a minute in sight of a show (the fireworks from anywhere by the sea, the bonfire close up)
	bool bLanternHere = false;
	ALyudSkyLanterns* Lanterns = nullptr;
	for (const auto& It : Shows)
	{
		AActor* Show = It.Value;
		if (!IsValid(Show))
		{
			continue;
		}
		if (ALyudSkyLanterns* L = Cast<ALyudSkyLanterns>(Show))
		{
			Lanterns = L;
			bLanternHere = FVector::Dist2D(At, L->GetBeach()) < 3500.f;
		}
		if (HeroWatched.Contains(It.Key))
		{
			continue;
		}
		float Range = 40000.f;
		if (Show->IsA<ALyudBonfire>()) Range = 600.f;
		else if (Show->IsA<ALyudFirecrackers>()) Range = 3000.f;
		else if (Show->IsA<ALyudColorPowder>()) Range = 2500.f;
		else if (Show->IsA<ALyudSkyLanterns>()) Range = 15000.f;
		else if (Show->IsA<ALyudKites>()) Range = 12000.f;
		if (!Show->IsA<ALyudMeteors>() && FVector::Dist(At, Show->GetActorLocation()) > Range)
		{
			continue;
		}
		float& W = Watched.FindOrAdd(It.Key);
		W += DeltaTime;
		if (W > 30.f)
		{
			HeroWatched.Add(It.Key);
			FString F, Rest;
			It.Key.ToString().Split(TEXT("."), &F, &Rest);
			FString Phase, ShowName;
			Rest.Split(TEXT("."), &Phase, &ShowName);
			HeroEvent(HeroDay, TEXT("festival_watch"), ShowName);
			HeroEvent(HeroDay, TEXT("festival_watch"), F + TEXT(".") + ShowName);
		}
	}
	// a sky lantern of his own on the beach while they are being let go, a floating one at the water's edge; a wish
	// tied on the Tanabata bamboo
	ULyudInventory* Inv = ULyudInventory::Get(this);
	// E is the talk's while he faces somebody or is talking (one press must not both talk and buy a lantern)
	if (!TalkDirector.IsValid())
	{
		TActorIterator<ANpcTalkDirector> It(World);
		TalkDirector = It ? *It : nullptr;
	}
	const bool bTalk = TalkDirector.IsValid() && TalkDirector->IsEngaged();
	// seated, E is the seat's (getting up), on a bicycle the bike's (getting off): the same press must not buy a lantern too
	const bool bFree = !(UI && UI->IsOpen()) && Inv && !bTalk && !Hero->IsSeated() && !Hero->IsOnBike() && !Hero->IsLeadingBike();
	const bool bWaterLantern = Lanterns && Lanterns->IsOnWater();
	const int32 Price = bWaterLantern ? 20 : 30;
	if (!HeroDay.IsEmpty() && SavedHeroDay == HeroDay)
	{
		// what a loaded save says he did tonight (restored after Update may already have begun the day)
		HeroWished = HeroWished || bSavedWished;
	}
	if (LanternNight >= 0 && SavedLanternNight == LanternNight)
	{
		HeroLanternsTonight = FMath::Max(HeroLanternsTonight, SavedLanterns);
	}
	int32 Kind = (Lanterns && bLanternHere && HeroLanternsTonight < 3 && bFree && Lanterns->HasFree()) ? (bWaterLantern ? 2 : 1) : 0;
	if (Kind == 0 && bFree && !HeroWished)
	{
		for (const auto& D : Decor)
		{
			const ALyudFestivalDecor* Dec = Cast<ALyudFestivalDecor>(D.Value);
			if (!Dec)
			{
				continue;
			}
			for (const FVector& W : Dec->GetWishTrees())
			{
				if (FVector::Dist2D(At, W) < 260.f)
				{
					Kind = 3;
				}
			}
		}
	}
	if (Kind != 0)
	{
		// a door in view takes E (one press must not both open it and buy a lantern)
		const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(World);
		if (Doors && Doors->DoorInView())
		{
			Kind = 0;
		}
	}
	if (Kind == 1)
	{
		// a sky lantern goes up from under the open sky only (not inside a café by the beach, up through its ceiling)
		const ALyudSky* SkyActor = FindSky();
		if (SkyActor && !SkyActor->IsPlayerOutdoors())
		{
			Kind = 0;
		}
	}
	Prompt(Kind);
	if (Kind == 0)
	{
		return;
	}
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	// only while the lantern's / wish's line is the one showing: another line up over it (a talk offer, a stall) has that press
	if (!PC || (UI && !UI->PromptAllows(this)) || !ANpcTalkDirector::UsePressed(PC))
	{
		return;
	}
	ULyudGameScreen* Screen = ULyudGameScreen::Get(World);
	if (Kind == 3)
	{
		// a strip of paper with his wish on it, tied on a branch (once a festival day)
		HeroWished = true;
		SavedHeroDay = HeroDay;
		bSavedWished = true;
		HeroEvent(HeroDay, TEXT("festival_wish"), TEXT("tanabata"));
		if (Screen) Screen->Toast(LyudText::Get(TEXT("ui.festival.wish_tied")));
		// the strip tied on: the hand up to the nearest branch, the paper heard
		HandAt = Hero->EyeLocation() + Hero->GetActorForwardVector() * 45.f + FVector(0.f, 0.f, 15.f);
		HandFor = 1.2f;
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			Scape->PlayEffect(TEXT("rest_menu"), HandAt, 0.5f);
		}
		Prompt(0);
		return;
	}
	// paid only for a lantern that goes up (HasFree above; refunded should Release still fail)
	if (!Inv->Spend(Price))
	{
		if (Screen) Screen->Toast(LyudText::Get(TEXT("ui.festival.no_money")));
	}
	else if (Lanterns->Release(Hero->EyeLocation() + Hero->GetActorForwardVector() * 90.f - FVector(0.f, 0.f, 60.f), true))
	{
		// paid, the wick lit, and the lantern let go from the hands (up into the air, or down onto the water)
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			Scape->PlayEffect(TEXT("rest_coins"), Hero->GetActorLocation(), 0.5f);
			Scape->PlayEffect(TEXT("lighter_flick"), Hero->EyeLocation() + Hero->GetActorForwardVector() * 50.f, 0.7f);
		}
		HandAt = Hero->EyeLocation() + Hero->GetActorForwardVector() * 50.f + FVector(0.f, 0.f, bWaterLantern ? -70.f : 10.f);
		HandFor = 1.4f;
		HeroLanternsTonight++;
		SavedLanternNight = LanternNight;
		SavedLanterns = HeroLanternsTonight;
		HeroEvent(HeroDay + FString::FromInt(HeroLanternsTonight), TEXT("festival_lantern"), bWaterLantern ? TEXT("water_lantern") : TEXT("sky_lantern"));
		if (Screen) Screen->Toast(LyudText::Get(bWaterLantern ? TEXT("ui.festival.water_lantern_up") : TEXT("ui.festival.lantern_up")));
		Prompt(0);
	}
	else
	{
		Inv->Earn(Price);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// venues

FVector ULyudFestivalSubsystem::Ground(const FVector& At) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("FestivalGround"), false);
	// the world's static ground only: a person or a parked car on the spot must not lift a show onto its roof
	if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0.f, 0.f, 3000.f), At - FVector(0.f, 0.f, 8000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{
		return Hit.ImpactPoint;
	}
	return At;
}

FVector ULyudFestivalSubsystem::SeaDirAt(const FVector& At) const
{
	const ALyudSea* Sea = ALyudSea::Get(GetWorld());
	if (!Sea)
	{
		return FVector(1.f, 0.f, 0.f);     // the map's west (docs/world_map.md)
	}
	const float Z = Sea->HighWaterZ();
	FVector Sum = FVector::ZeroVector;
	for (const float Dist : { 6000.f, 15000.f, 30000.f, 60000.f })
	{
		for (int32 I = 0; I < 16; I++)
		{
			const FVector D = FRotator(0.f, I * 22.5f, 0.f).Vector();
			if (Sea->DepthAtLevel(At + D * Dist, Z) > 100.f)
			{
				Sum += D;
			}
		}
		if (!Sum.IsNearlyZero())
		{
			break;
		}
	}
	return Sum.IsNearlyZero() ? FVector(1.f, 0.f, 0.f) : Sum.GetSafeNormal2D();
}

/** The spots of a plan file (city_plan.json is 0.85 MB): parsed once a run and kept. */
static const TArray<TSharedPtr<FJsonObject>>& PlanSpots(const FString& File)
{
	TMap<FString, TArray<TSharedPtr<FJsonObject>>>& Cache = GPlanSpotsCache;
	if (const TArray<TSharedPtr<FJsonObject>>* Found = Cache.Find(File))
	{
		return *Found;
	}
	TArray<TSharedPtr<FJsonObject>>& Spots = Cache.Add(File);
	// the shared parse (city_plan.json is also read by the city windows, the festival town, the fishing places and the
	// dev panel): read-only, so a spot that needs its id added is copied first
	const TSharedPtr<FJsonObject> Doc = LyudJsonCache::Get(File);
	if (!Doc)
	{
		return Spots;
	}
	const TArray<TSharedPtr<FJsonValue>>* Arr;
	const TSharedPtr<FJsonObject>* Map;
	if (Doc->TryGetArrayField(TEXT("spots"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			if (V->Type == EJson::Object) Spots.Add(V->AsObject());
		}
	}
	else if (Doc->TryGetObjectField(TEXT("spots"), Map))
	{
		for (const auto& It : (*Map)->Values)
		{
			if (It.Value->Type == EJson::Object)
			{
				TSharedPtr<FJsonObject> O = It.Value->AsObject();
				if (!O->HasField(TEXT("id")))
				{
					const TSharedPtr<FJsonObject> Copy = MakeShared<FJsonObject>();
					Copy->Values = O->Values;
					Copy->SetStringField(TEXT("id"), It.Key);
					O = Copy;
				}
				Spots.Add(O);
			}
		}
	}
	return Spots;
}

bool ULyudFestivalSubsystem::ResolveFromPlan(const FString& File, const FString& Want, FLyudVenue& Out) const
{
	const TArray<TSharedPtr<FJsonObject>>& Spots = PlanSpots(File);
	// an id first, then the kinds best first
	TArray<FString> Kinds = VenueKinds(Want);
	for (int32 Pass = 0; Pass <= Kinds.Num(); Pass++)
	{
		for (const TSharedPtr<FJsonObject>& O : Spots)
		{
			FString Id, Kind;
			O->TryGetStringField(TEXT("id"), Id);
			if (!O->TryGetStringField(TEXT("kind"), Kind)) O->TryGetStringField(TEXT("type"), Kind);
			const bool bMatch = Pass == 0 ? Id == Want : Kind == Kinds[Pass - 1];
			FVector P;
			if (!bMatch || !SpotPos(O, P))
			{
				continue;
			}
			Out.Center = P;
			double Yaw = 0.0, R = 0.0;
			if (O->TryGetNumberField(TEXT("yaw"), Yaw)) Out.Yaw = (float)Yaw;
			// how big: the spot's own radius, else by its kind (the square round its 18 m fountain)
			Out.Radius = Kind == TEXT("square") ? 1900.f : (Kind == TEXT("park") ? 1600.f : (Kind == TEXT("beach") ? 1500.f
				: (Kind == TEXT("pier") ? 600.f : (Kind == TEXT("promenade") ? 1200.f : 1400.f))));
			if (O->TryGetNumberField(TEXT("radius_cm"), R)) Out.Radius = (float)R;
			else if (O->TryGetNumberField(TEXT("radius"), R)) Out.Radius = (float)R * 100.f;
			Out.Radius = FMath::Clamp(Out.Radius, 600.f, 4000.f);
			Out.Source = File + TEXT(":") + Id;
			Out.SpotId = Id;
			// the plan's own stage near it (public_spaces.py builds it): the festival lights it instead of building one
			for (const TSharedPtr<FJsonObject>& St : Spots)
			{
				FString SK;
				FVector SP;
				double SY = 0.0;
				if (St->TryGetStringField(TEXT("kind"), SK) && SK == TEXT("stage") && SpotPos(St, SP) && FVector::Dist2D(SP, P) < 9000.f)
				{
					Out.bPlanStage = true;
					Out.StageAt = SP;
					St->TryGetNumberField(TEXT("yaw"), SY);
					Out.StageYaw = (float)SY;
				}
			}
			return true;
		}
	}
	return false;
}

bool ULyudFestivalSubsystem::ResolveFromPeople(const FString& Want, FLyudVenue& Out) const
{
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(GetWorld());
	const LyudPeople::FWorld* Sim = People ? People->GetSim() : nullptr;
	if (!Sim)
	{
		return false;
	}
	for (const FString& Kind : VenueKinds(Want))
	{
		// the place of that kind nearest the middle of them all (the middle of the promenade, of the beach)
		const std::string K = TCHAR_TO_UTF8(*Kind);
		FVector Sum = FVector::ZeroVector;
		int32 N = 0;
		for (const LyudPeople::FPlace& P : Sim->Places)
		{
			if ((P.Kind == K || P.Id == K) && P.Island == 0)
			{
				Sum += FVector(P.Portal.X, P.Portal.Y, P.Portal.Z) * 100.f;
				N++;
			}
		}
		if (N == 0)
		{
			continue;
		}
		const FVector Mid = Sum / N;
		float Best = 1e30f;
		for (const LyudPeople::FPlace& P : Sim->Places)
		{
			if ((P.Kind == K || P.Id == K) && P.Island == 0)
			{
				const FVector At(P.Portal.X * 100.f, P.Portal.Y * 100.f, P.Portal.Z * 100.f);
				if (FVector::DistSquared2D(At, Mid) < Best)
				{
					Best = FVector::DistSquared2D(At, Mid);
					Out.Center = At;
					Out.Yaw = P.Yaw;
					Out.Source = FString(TEXT("place:")) + UTF8_TO_TCHAR(P.Id.c_str());
				}
			}
		}
		Out.Radius = Kind.Contains(TEXT("square")) ? 1400.f : 1000.f;
		return true;
	}
	return false;
}

FLyudVenue ULyudFestivalSubsystem::FindVenue(FName Name)
{
	if (const FLyudVenue* Found = Venues.Find(Name))
	{
		if (Found->bValid)
		{
			return *Found;
		}
	}
	if (const double* Missed = VenueMissedAt.Find(Name))
	{
		if (FPlatformTime::Seconds() - *Missed < 30.0)
		{
			FLyudVenue None;
			None.Name = Name;
			return None;     // looked for a moment ago: again in half a minute (the people's life may start later)
		}
	}
	FLyudVenue V;
	V.Name = Name;
	const FString Want = Name.ToString();
	V.bValid = ResolveFromPlan(TEXT("City/city_plan.json"), Want, V) || ResolveFromPlan(TEXT("PeopleData/town_plan.json"), Want, V) ||
		ResolveFromPeople(Want, V);
	if (V.bValid)
	{
		// the plan's own stage and the fair's own stalls (public_spaces.py: S-STAGE, S-FAIR-STALLnn) count only once
		// something has built them in the level and says so with an actor tag "PlanStage" / "PlanStalls" (the public
		// spaces' actor). Until then the festival builds its own.
		// (looked for once: every actor of the level is walked)
		if (!bPlanTagsLooked)
		{
			bPlanTagsLooked = true;
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				bPlanStageBuilt |= It->Tags.Contains(TEXT("PlanStage"));
				bPlanStallsBuilt |= It->Tags.Contains(TEXT("PlanStalls"));
			}
		}
		V.bPlanStage = V.bPlanStage && bPlanStageBuilt;
		V.bPlanStalls = bPlanStallsBuilt && (Want == TEXT("fair") || V.SpotId.StartsWith(TEXT("S-FAIR")));
		V.Center = Ground(V.Center);
		V.SeaDir = SeaDirAt(V.Center);
		// a place with no yaw of its own faces the sea (the stage's back to it on the square: watchers look inland
		// at the stage, the sea behind them; on the beach and the pier the program faces the sea)
		if (FMath::IsNearlyZero(V.Yaw))
		{
			V.Yaw = V.SeaDir.Rotation().Yaw;
		}
		UE_LOG(LogTemp, Display, TEXT("Festivals: venue %s = %s at %s, radius %.0f m"), *Want, *V.Source, *V.Center.ToString(), V.Radius / 100.f);
		Venues.Add(Name, V);
		VenueMissedAt.Remove(Name);
	}
	else
	{
		VenueMissedAt.Add(Name, FPlatformTime::Seconds());
	}
	return V;
}

// ---------------------------------------------------------------------------------------------------------------------
// the API

bool ULyudFestivalSubsystem::IsFestivalToday() const
{
	if (!Calendar)
	{
		return false;
	}
	// a real holiday, not the weekly market; and one whose night runs past midnight still counts until it ends
	auto Counts = [this](int32 F) { return Calendar->Festivals[F].Rule != "weekly"; };
	const LyudFest::FDate Today = ToDate(UGameCalendar::NowIn(GetWorld()));
	for (int32 F = 0; F < (int32)Calendar->Festivals.size(); F++)
	{
		const LyudFest::FFestival& Fe = Calendar->Festivals[F];
		for (int32 D = 0; D < Fe.Days && Counts(F); D++)
		{
			if (Calendar->StartsOn(F, LyudFest::AddDays(Today, -D)))
			{
				return true;
			}
		}
	}
	for (const FLyudFestivalNow& A : Active)
	{
		const int32 F = Calendar->Find(TCHAR_TO_UTF8(*A.Id.ToString()));
		if (F >= 0 && Counts(F) && A.Hours >= 0.f)
		{
			return true;
		}
	}
	return false;
}

TArray<FName> ULyudFestivalSubsystem::FestivalDishes() const
{
	return Dishes;
}

TArray<FName> ULyudFestivalSubsystem::FestivalFoods() const
{
	return Foods;
}

bool ULyudFestivalSubsystem::IsFestivalDish(FName ItemId) const
{
	return Dishes.Contains(ItemId);
}

FName ULyudFestivalSubsystem::ActiveFestival() const
{
	return Active.Num() ? Active[0].Id : NAME_None;
}

FName ULyudFestivalSubsystem::ActivePhase() const
{
	return Active.Num() ? Active[0].Phase : NAME_None;
}

FText ULyudFestivalSubsystem::FestivalName(FName Id)
{
	return LyudText::Get(TEXT("festival.") + Id.ToString() + TEXT(".name"));
}

TArray<FString> ULyudFestivalSubsystem::Upcoming(int32 Days) const
{
	TArray<FString> Out;
	if (!Calendar)
	{
		return Out;
	}
	for (const auto& U : Calendar->Upcoming(ToDate(UGameCalendar::NowIn(GetWorld())), Days))
	{
		const LyudFest::FFestival& F = Calendar->Festivals[U.second];
		if (F.Rule != "weekly")
		{
			Out.Add(FestivalDateKey(U.first) + TEXT(" ") + UTF8_TO_TCHAR(F.Id.c_str()));
		}
	}
	return Out;
}

bool ULyudFestivalSubsystem::GoTo(FName Id, FName Phase)
{
	UGameCalendar* Cal = GetWorld() ? GetWorld()->GetSubsystem<UGameCalendar>() : nullptr;
	const int32 F = Calendar ? Calendar->Find(TCHAR_TO_UTF8(*Id.ToString())) : -1;
	if (!Cal || F < 0)
	{
		return false;
	}
	const LyudFest::FFestival& Fe = Calendar->Festivals[F];
	if (Fe.Rule == "trigger")
	{
		Fire(*FString(UTF8_TO_TCHAR(Fe.Trigger.c_str())));
	}
	LyudFest::FDate Start;
	if (!Calendar->Next(F, ToDate(UGameCalendar::NowIn(GetWorld())), Start))
	{
		return false;
	}
	float Hours = Fe.Phases.empty() ? 10.f : Fe.Phases[0].From - 1.f;
	for (const LyudFest::FPhase& P : Fe.Phases)
	{
		if (!Phase.IsNone() && Phase.ToString() == UTF8_TO_TCHAR(P.Id.c_str()))
		{
			Hours = (P.Day > 0 ? P.Day * 24.f : 0.f) + P.From + 0.02f;
		}
	}
	Cal->SetNow(ToDateTime(Start) + FTimespan::FromHours(Hours));
	Timer = 0.f;
	UE_LOG(LogTemp, Display, TEXT("Festivals: calendar moved to %s for %s"), *UGameCalendar::NowIn(GetWorld()).ToString(), *Id.ToString());
	return true;
}

FString ULyudFestivalSubsystem::Report() const
{
	if (!Calendar)
	{
		return TEXT("Festivals: not running");
	}
	FString S = FString::Printf(TEXT("Festivals: %s%s;"), *UGameCalendar::NowIn(GetWorld()).ToString(), bDayOff ? TEXT(" day off") : TEXT(""));
	for (const FLyudFestivalNow& A : Active)
	{
		S += FString::Printf(TEXT(" %s[%s@%s %.1fh]"), *A.Id.ToString(), *A.Phase.ToString(), *A.Venue.ToString(), A.Hours);
	}
	S += FString::Printf(TEXT(" decor %d, shows %d, music %d, gatherings %d"), Decor.Num(), Shows.Num(), Music.Num(), Gatherings.Num());
	const ALyudStreetBunting* Street = Cast<ALyudStreetBunting>(StreetBunting);
	S += FString::Printf(TEXT(", sky sun +%.2f fair %.2f, street bunting %d strings %d pennants"), SkySun, SkyClear,
		Street ? Street->NumStrings() : 0, Street ? Street->NumPennants() : 0);
	for (const auto& V : Venues)
	{
		S += FString::Printf(TEXT("\n  venue %s = %s %s"), *V.Key.ToString(), *V.Value.Source, *V.Value.Center.ToString());
	}
	return S;
}

static FAutoConsoleCommandWithWorldAndArgs GFestivalList(TEXT("lyud.Festival.List"), TEXT("lyud.Festival.List [days]: the festivals of the next days"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudFestivalSubsystem* F = ULyudFestivalSubsystem::Get(World))
		{
			for (const FString& S : F->Upcoming(Args.Num() ? FCString::Atoi(*Args[0]) : 365))
			{
				UE_LOG(LogTemp, Display, TEXT("%s"), *S);
			}
		}
	}));

static FAutoConsoleCommandWithWorld GFestivalReport(TEXT("lyud.Festival.Report"), TEXT("lyud.Festival.Report: what is on now"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ULyudFestivalSubsystem* F = ULyudFestivalSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Display, TEXT("%s"), *F->Report());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GFestivalGo(TEXT("lyud.Festival.Go"), TEXT("lyud.Festival.Go <id> [phase]: moves the calendar to the festival (sea_festival fireworks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudFestivalSubsystem* F = ULyudFestivalSubsystem::Get(World);
		if (F && Args.Num() > 0 && !F->GoTo(*Args[0], Args.Num() > 1 ? FName(*Args[1]) : NAME_None))
		{
			UE_LOG(LogTemp, Warning, TEXT("Festivals: no festival %s"), *Args[0]);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GFestivalFire(TEXT("lyud.Festival.Fire"), TEXT("lyud.Festival.Fire <trigger>: fires a trigger festival (first_snow)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudFestivalSubsystem* F = ULyudFestivalSubsystem::Get(World))
		{
			F->Fire(Args.Num() ? FName(*Args[0]) : FName(TEXT("first_snow")));
		}
	}));

// developer mode (F7, Actions): the Big Sun's day at its noon, and the town's pennant strings on any day
static LyudDev::FAutoAction GDevSunDay(TEXT("festival.sun_day"), TEXT("weather"), TEXT("dev.action.festival.sun_day"),
	[](UWorld* World)
	{
		if (ULyudFestivalSubsystem* F = ULyudFestivalSubsystem::Get(World))
		{
			F->GoTo(TEXT("sun_day"), TEXT("zenith"));
		}
	});
static LyudDev::FAutoAction GDevStreetBunting(TEXT("festival.street_bunting"), TEXT("weather"), TEXT("dev.action.festival.street_bunting"),
	[](UWorld* World) { CVarStreetBunting->Set(CVarStreetBunting.GetValueOnGameThread() > 0 ? -1 : 1, ECVF_SetByConsole); },
	[](UWorld* World) { return CVarStreetBunting.GetValueOnGameThread() > 0; });

// ---------------------------------------------------------------------------------------------------------------------
// decorations

ALyudFestivalDecor::ALyudFestivalDecor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UMaterialInterface* ALyudFestivalDecor::Mat(FName Name)
{
	if (TObjectPtr<UMaterialInterface>* Found = Mats.Find(Name))
	{
		return *Found;
	}
	const FString S = Name.ToString();
	UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* M = nullptr;
	auto Index = [&S]() { return FCString::Atoi(*S.Right(1)); };
	if (S.StartsWith(TEXT("glow")))
	{
		UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		M = UMaterialInstanceDynamic::Create(G ? G : Basic, this);
		FLinearColor C(1.f, 0.72f, 0.38f);
		float Base = 6.f, Min = 0.f;
		if (S.StartsWith(TEXT("glow_c")) && S != TEXT("glow_candle"))
		{
			C = FireColors[Index() % UE_ARRAY_COUNT(FireColors)];
			Base = 8.f;
		}
		else if (S.StartsWith(TEXT("glow_paper")))
		{
			C = Index() % 2 ? FLinearColor(1.f, 0.25f, 0.08f) : FLinearColor(1.f, 0.55f, 0.15f);
			Base = 3.f;
			Min = 0.25f;        // paper by day, lit by night
		}
		else if (S == TEXT("glow_star"))
		{
			C = FLinearColor(1.f, 0.85f, 0.4f);
			Base = 25.f;
			Min = 0.1f;
		}
		else if (S == TEXT("glow_red"))
		{
			C = FLinearColor(1.f, 0.08f, 0.04f);
			Base = 4.f;
			Min = 0.35f;        // red paper by day, glowing by night
		}
		else if (S == TEXT("glow_pumpkin"))
		{
			C = FLinearColor(1.f, 0.45f, 0.08f);
			Base = 6.f;
		}
		else if (S == TEXT("glow_candle"))
		{
			C = FLinearColor(1.f, 0.6f, 0.25f);
			Base = 4.f;
		}
		else if (S.StartsWith(TEXT("glow_stage")))
		{
			C = FireColors[Index() % UE_ARRAY_COUNT(FireColors)];
			Base = 30.f;
			StageGlows.Add(M);
		}
		M->SetVectorParameterValue(TEXT("Color"), C);
		M->SetScalarParameterValue(TEXT("Intensity"), Base * Min);
		Glows.Add(M);
		GlowBase.Add(Base);
		GlowBase.Add(Min);
	}
	else
	{
		UMaterialInterface* P = LoadObject<UMaterialInterface>(nullptr, FestivalPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		M = UMaterialInstanceDynamic::Create(P ? P : Basic, this);
		FLinearColor C(0.25f, 0.25f, 0.26f);
		float Rough = 0.6f, Metal = 0.f;
		if (S.StartsWith(TEXT("flag_")))
		{
			C = FestivalPalette[Index() % UE_ARRAY_COUNT(FestivalPalette)];
			Rough = 0.85f;
		}
		else if (S == TEXT("pole"))
		{
			C = FLinearColor(0.18f, 0.19f, 0.2f);
			Rough = 0.45f;
			Metal = 0.6f;
		}
		else if (S == TEXT("rope"))
		{
			C = FLinearColor(0.05f, 0.05f, 0.05f);
		}
		else if (S == TEXT("wood"))
		{
			C = FLinearColor(0.32f, 0.2f, 0.11f);
			Rough = 0.8f;
		}
		else if (S == TEXT("planks"))
		{
			C = FLinearColor(0.42f, 0.3f, 0.19f);
			Rough = 0.75f;
		}
		else if (S == TEXT("canvas_a"))
		{
			C = FLinearColor(0.75f, 0.08f, 0.06f);
			Rough = 0.9f;
		}
		else if (S == TEXT("canvas_b"))
		{
			C = FLinearColor(0.88f, 0.86f, 0.8f);
			Rough = 0.9f;
		}
		else if (S == TEXT("canvas_c"))
		{
			C = FLinearColor(0.08f, 0.38f, 0.2f);
			Rough = 0.9f;
		}
		else if (S == TEXT("backdrop"))
		{
			C = FLinearColor(0.03f, 0.04f, 0.08f);
			Rough = 0.95f;
		}
		else if (S == TEXT("fir"))
		{
			C = FLinearColor(0.02f, 0.12f, 0.05f);
			Rough = 0.9f;
		}
		else if (S == TEXT("gold"))
		{
			C = FLinearColor(0.85f, 0.6f, 0.15f);
			Rough = 0.35f;
			Metal = 0.9f;
		}
		else if (S.StartsWith(TEXT("marigold_")))
		{
			C = Index() % 2 ? FLinearColor(0.95f, 0.42f, 0.02f) : FLinearColor(0.98f, 0.62f, 0.03f);
			Rough = 0.85f;
		}
		else if (S == TEXT("clay"))
		{
			C = FLinearColor(0.45f, 0.18f, 0.08f);
			Rough = 0.9f;
		}
		else if (S.StartsWith(TEXT("balloon_")))
		{
			C = FestivalPalette[Index() % UE_ARRAY_COUNT(FestivalPalette)];
			Rough = 0.25f;
		}
		else if (S == TEXT("pumpkin"))
		{
			C = FLinearColor(0.85f, 0.32f, 0.03f);
			Rough = 0.6f;
		}
		else if (S == TEXT("bamboo"))
		{
			C = FLinearColor(0.32f, 0.45f, 0.12f);
			Rough = 0.55f;
		}
		else if (S == TEXT("leaf"))
		{
			C = FLinearColor(0.12f, 0.32f, 0.05f);
			Rough = 0.8f;
		}
		else if (S == TEXT("straw"))
		{
			C = FLinearColor(0.62f, 0.5f, 0.24f);
			Rough = 0.95f;
		}
		M->SetVectorParameterValue(TEXT("Color"), C);
		M->SetScalarParameterValue(TEXT("Roughness"), Rough);
		M->SetScalarParameterValue(TEXT("Metallic"), Metal);
	}
	Mats.Add(Name, M);
	return M;
}

FVector ALyudFestivalDecor::GroundAt(const FVector& P) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(TEXT("FestivalDecor"), false, this);
	// the world's static ground only: somebody standing where a pole goes must not leave it floating at head height
	if (GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0.f, 0.f, 1500.f), P - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{
		return Hit.ImpactPoint;
	}
	return P;
}

void ALyudFestivalDecor::Build(const FLyudVenue& V, const TArray<FString>& Kinds, uint32 Seed)
{
	const FVector C = V.Center;
	const float R = V.Radius;
	const FRotator Rot(0.f, V.Yaw, 0.f);
	const FVector Fwd = Rot.Vector(), Left = FRotator(0.f, V.Yaw + 90.f, 0.f).Vector();
	const bool bStage = Kinds.Contains(TEXT("stage")), bTree = Kinds.Contains(TEXT("tree"));
	FLyudMeshKit K, Glow;       // the solid pieces (collision, shadows) and the lights (no shadows)
	FLyudCloth Cloth;           // pennants and flags: moved by the wind in their material (M_FestivalCloth)
	uint32 Rng = Seed;
	// "street_bunting" is not a venue's: the whole town's strings are one actor (ALyudStreetBunting, the subsystem's)
	const bool bStreetToo = Kinds.Contains(TEXT("street_bunting"));

	// the ring of poles the strings hang from (bunting, lanterns, wreaths)
	TArray<FVector> Tops;
	const bool bRing = Kinds.Contains(TEXT("bunting")) || Kinds.Contains(TEXT("lanterns")) || Kinds.Contains(TEXT("wreaths")) ||
		Kinds.Contains(TEXT("red_lanterns")) || Kinds.Contains(TEXT("marigolds")) || Kinds.Contains(TEXT("balloons"));
	const int32 NPoles = 6;
	const float PoleH = 520.f;
	// along a walk (the promenade, the beach, the pier) the poles stand in a line along it, the strings swag between them;
	// round a square they ring it, with strings across high over the middle
	const FString VName = V.Name.ToString();
	const bool bLine = VName == TEXT("promenade") || VName == TEXT("beach") || VName == TEXT("pier");
	// on the pier the line runs along it, out to sea from the shore end and a little to one side; elsewhere along the shore
	const bool bPier = VName == TEXT("pier");
	const FVector LineDir = bPier ? V.SeaDir : FVector::CrossProduct(FVector::UpVector, V.SeaDir).GetSafeNormal();
	const FVector LineFrom = bPier ? C - V.SeaDir * R * 3.2f + FVector::CrossProduct(FVector::UpVector, V.SeaDir).GetSafeNormal() * 180.f
		: C - LineDir * R * 1.6f;
	const int32 NLine = 8;
	if (bRing)
	{
		for (int32 I = 0; I < (bLine ? NLine : NPoles); I++)
		{
			const float A = V.Yaw + 30.f + I * 360.f / NPoles;
			const FVector Base = bLine ? GroundAt(LineFrom + LineDir * (I * R * 3.2f / (NLine - 1)))
				: GroundAt(C + FRotator(0.f, A, 0.f).Vector() * R * 0.95f);
			K.Rod(TEXT("pole"), Base - FVector(0.f, 0.f, 30.f), Base + FVector(0.f, 0.f, PoleH), 6.f, 8, true, false);
			K.CollideBox(FTransform(Base + FVector(0.f, 0.f, PoleH * 0.5f)), FVector(7.f, 7.f, PoleH * 0.5f));
			Ball(K, TEXT("pole"), Base + FVector(0.f, 0.f, PoleH + 6.f), 9.f, 12.f);
			Tops.Add(Base + FVector(0.f, 0.f, PoleH - 10.f));
		}
	}
	// the strings: round the ring, and three across it high over the middle (over the fountain)
	TArray<TPair<FVector, FVector>> Strings;
	for (int32 I = 0; I < Tops.Num() - (bLine ? 1 : 0); I++)
	{
		Strings.Add({ Tops[I], Tops[(I + 1) % Tops.Num()] });
	}
	for (int32 I = 0; I < (bLine ? 0 : Tops.Num() / 2); I++)
	{
		Strings.Add({ Tops[I], Tops[I + Tops.Num() / 2] });
	}
	if (Kinds.Contains(TEXT("bunting")))
	{
		for (int32 Si = 0; Si < Strings.Num(); Si++)
		{
			const FVector A = Strings[Si].Key, B = Strings[Si].Value;
			const float Len = FVector::Dist(A, B), Sag = FMath::Min(Len * (Si < Tops.Num() ? 0.06f : 0.09f), Si < Tops.Num() ? 140.f : 90.f);
			const int32 N = FMath::Max(4, FMath::CeilToInt(Len / 150.f));
			FVector Prev = A;
			for (int32 I = 1; I <= N; I++)
			{
				const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / N);
				K.Rod(TEXT("rope"), Prev, P, 0.6f, 4, false, false);
				Prev = P;
			}
			// a pennant every 42 cm: a triangle hanging from the line, both faces
			const int32 NF = FMath::FloorToInt(Len / 42.f);
			for (int32 I = 1; I < NF; I++)
			{
				const float T0 = (I - 0.36f) / NF, T1 = (I + 0.36f) / NF;
				const FVector P0 = LyudFestParts::Hang(A, B, Sag, T0), P1 = LyudFestParts::Hang(A, B, Sag, T1);
				const FVector Tip = (P0 + P1) * 0.5f - FVector(0.f, 0.f, 34.f) + FVector(LyudFestParts::Rand01(Rng) - 0.5f, LyudFestParts::Rand01(Rng) - 0.5f, 0.f) * 6.f;
				Cloth.Pennant(P0, P1, Tip, FestivalPalette[(I + Si) % UE_ARRAY_COUNT(FestivalPalette)], LyudFestParts::Rand01(Rng));
			}
		}
	}
	if (Kinds.Contains(TEXT("lanterns")))
	{
		// strings of bulbs a little under the bunting, and a paper lantern every 2.8 m
		for (int32 Si = 0; Si < Strings.Num(); Si++)
		{
			const FVector A = Strings[Si].Key - FVector(0.f, 0.f, 40.f), B = Strings[Si].Value - FVector(0.f, 0.f, 40.f);
			const float Len = FVector::Dist(A, B), Sag = FMath::Min(Len * (Si < Tops.Num() ? 0.08f : 0.11f), Si < Tops.Num() ? 160.f : 110.f);
			const int32 N = FMath::Max(4, FMath::CeilToInt(Len / 150.f));
			FVector Prev = A;
			for (int32 I = 1; I <= N; I++)
			{
				const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / N);
				K.Rod(TEXT("rope"), Prev, P, 0.5f, 4, false, false);
				Prev = P;
			}
			const int32 NB = FMath::FloorToInt(Len / 55.f);
			for (int32 I = 1; I < NB; I++)
			{
				const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / NB) - FVector(0.f, 0.f, 5.f);
				if (I % 5 == 0)
				{
					K.Rod(TEXT("rope"), P, P - FVector(0.f, 0.f, 18.f), 0.4f, 4, false, false);
					Ball(Glow, *FString::Printf(TEXT("glow_paper_%d"), (I / 5) % 2), P - FVector(0.f, 0.f, 40.f), 17.f, 38.f, 10);
				}
				else
				{
					Glow.Box(*FString::Printf(TEXT("glow_c%d"), (I + Si) % 5), FTransform(P), FVector(2.6f, 2.6f, 3.5f), false);
				}
			}
		}
	}
	if (Kinds.Contains(TEXT("wreaths")))
	{
		// a fir wreath with a red bow on every pole, facing the middle
		for (const FVector& T : Tops)
		{
			const FVector In = (C - T).GetSafeNormal2D();
			const FVector At = T - FVector(0.f, 0.f, 200.f) + In * 12.f;
			TArray<FVector2D> Prof;
			for (int32 I = 0; I <= 8; I++)
			{
				const float A = 2.f * PI * I / 8;
				Prof.Add(FVector2D(32.f + FMath::Cos(A) * 9.f, FMath::Sin(A) * 9.f));
			}
			TArray<FName> M;
			M.Init(TEXT("fir"), Prof.Num() - 1);
			const FRotator Face = FRotationMatrix::MakeFromZ(In).Rotator();
			K.Lathe(FTransform(Face, At), Prof, M, 12, false, false);
			K.Box(TEXT("flag_0"), FTransform(Face, At - FVector(0.f, 0.f, 32.f) + In * 8.f), FVector(10.f, 4.f, 6.f), false);
		}
	}
	if (Kinds.Contains(TEXT("flags")))
	{
		// tall masts in an arc on the venue's near side, a flag on each
		for (int32 I = 0; I < 6; I++)
		{
			const float A = V.Yaw + 180.f + (I - 2.5f) * 14.f;
			const FVector Base = GroundAt(C + FRotator(0.f, A, 0.f).Vector() * R * 1.05f);
			const float H = 850.f;
			K.Rod(TEXT("pole"), Base - FVector(0.f, 0.f, 40.f), Base + FVector(0.f, 0.f, H), 5.f, 8, true, false);
			K.CollideBox(FTransform(Base + FVector(0.f, 0.f, H * 0.5f)), FVector(6.f, 6.f, H * 0.5f));
			// the flag flies downwind from its hoist and droops in a calm (the material turns it)
			Cloth.Flag(Base + FVector(0.f, 0.f, H - 15.f), 170.f, 110.f, FestivalPalette[I % UE_ARRAY_COUNT(FestivalPalette)], LyudFestParts::Rand01(Rng));
		}
	}
	if (Kinds.Contains(TEXT("sun_discs")))
	{
		// the Big Sun's day: gilded suns on tall poles round the venue, each a disc with a ring of rays, turned to the south
		// where the star stands at noon, a long gold-and-orange streamer under each
		const int32 NSuns = bLine ? 5 : 4;
		const FVector LookAt = FVector(0.f, -1.f, 0.f);
		const FVector Across = FVector(1.f, 0.f, 0.f);
		for (int32 I = 0; I < NSuns; I++)
		{
			const FVector Base = bLine ? GroundAt(LineFrom + LineDir * ((I + 0.5f) * R * 3.2f / NSuns) - V.SeaDir * 160.f)
				: GroundAt(C + FRotator(0.f, V.Yaw + 45.f + I * 90.f, 0.f).Vector() * R * 0.72f);
			const float H = 640.f;
			K.Rod(TEXT("pole"), Base - FVector(0.f, 0.f, 30.f), Base + FVector(0.f, 0.f, H), 5.f, 8, true, false);
			K.CollideBox(FTransform(Base + FVector(0.f, 0.f, H * 0.5f)), FVector(6.f, 6.f, H * 0.5f));
			const FVector Mid = Base + FVector(0.f, 0.f, H + 62.f);
			K.Rod(TEXT("gold"), Mid - LookAt * 2.5f, Mid + LookAt * 2.5f, 46.f, 20, true, false);
			for (int32 Ray = 0; Ray < 12; Ray++)
			{
				const float Ang = Ray * UE_PI / 6.f;
				const FVector Out = Across * FMath::Cos(Ang) + FVector::UpVector * FMath::Sin(Ang);
				const FVector Side = Across * -FMath::Sin(Ang) + FVector::UpVector * FMath::Cos(Ang);
				const float Long = Ray % 2 ? 26.f : 40.f;
				const FVector R0 = Mid + Out * 52.f - Side * 8.f, R1 = Mid + Out * 52.f + Side * 8.f, Tip = Mid + Out * (52.f + Long);
				K.Tri(TEXT("gold"), R0, R1, Tip);
				K.Tri(TEXT("gold"), R1, R0, Tip);
			}
			Cloth.Ribbon(Base + FVector(0.f, 0.f, H - 20.f) + LookAt * 8.f, 260.f, 16.f, I % 2 ? FLinearColor(0.95f, 0.38f, 0.04f) : FLinearColor(0.95f, 0.70f, 0.05f), LyudFestParts::Rand01(Rng), 7);
		}
	}
	// which way the stage is from the middle (the plan's stage, else the venue's far side)
	const FVector StageDir = V.bPlanStage ? (V.StageAt - C).GetSafeNormal2D() : Fwd;
	if (bStage && V.bPlanStage)
	{
		// the square has a stage of its own (public_spaces.py): footlights along its front and two coloured lights on it
		const FVector Front = (C - V.StageAt).GetSafeNormal2D(), Side = FVector::CrossProduct(FVector::UpVector, Front);
		const FVector Edge = GroundAt(V.StageAt + Front * 420.f);
		for (int32 I = 0; I < 12; I++)
		{
			const FVector L = Edge + Side * (-550.f + I * 100.f) + FVector(0.f, 0.f, 12.f);
			K.Box(TEXT("pole"), FTransform(Front.Rotation(), L - FVector(0.f, 0.f, 6.f)), FVector(10.f, 12.f, 6.f), false);
			Glow.Box(*FString::Printf(TEXT("glow_stage%d"), I % 7), FTransform(Front.Rotation(), L + FVector(0.f, 0.f, 6.f)), FVector(4.f, 9.f, 6.f), false);
		}
		for (const float Y : { -350.f, 350.f })
		{
			UPointLightComponent* L = MakeLight(this, RootComponent, FLinearColor(1.f, 0.6f, 0.3f), 1600.f);
			L->SetWorldLocation(V.StageAt + Front * 500.f + Side * Y + FVector(0.f, 0.f, 450.f));
			Lights.Insert(L, 0);
			NumStageLights++;
		}
	}
	else if (bStage)
	{
		// a stage at the venue's far side facing the middle: a deck on trestles, steps, a truss with lights, a backdrop
		const FVector S = GroundAt(C + Fwd * R * 0.65f);
		const FRotator SR(0.f, V.Yaw + 180.f, 0.f);       // its front faces the middle
		const FTransform F(SR, S);
		K.BoxIn(TEXT("planks"), F, FVector(0.f, 0.f, 55.f), FVector(500.f, 900.f, 110.f), true);
		K.BoxIn(TEXT("planks"), F, FVector(310.f, 0.f, 18.f), FVector(60.f, 180.f, 36.f), true);
		K.BoxIn(TEXT("planks"), F, FVector(280.f, 0.f, 55.f), FVector(60.f, 180.f, 36.f), true);
		K.BoxIn(TEXT("planks"), F, FVector(250.f, 0.f, 90.f), FVector(60.f, 180.f, 30.f), true);
		const float TH = 560.f;
		for (const float Y : { -440.f, 440.f })
		{
			for (const float X : { -230.f, 230.f })
			{
				K.Rod(TEXT("pole"), F.TransformPosition(FVector(X, Y, 110.f)), F.TransformPosition(FVector(X, Y, 110.f + TH)), 5.f, 6, true, false);
			}
			K.Rod(TEXT("pole"), F.TransformPosition(FVector(-230.f, Y, 110.f + TH)), F.TransformPosition(FVector(230.f, Y, 110.f + TH)), 4.f, 6, true, false);
		}
		for (const float X : { -230.f, 230.f })
		{
			K.Rod(TEXT("pole"), F.TransformPosition(FVector(X, -440.f, 110.f + TH)), F.TransformPosition(FVector(X, 440.f, 110.f + TH)), 4.f, 6, true, false);
		}
		K.BoxIn(TEXT("backdrop"), F, FVector(-235.f, 0.f, 110.f + TH * 0.5f), FVector(4.f, 880.f, TH - 20.f), true);
		for (int32 I = 0; I < 10; I++)
		{
			const FVector L = F.TransformPosition(FVector(225.f, -405.f + I * 90.f, 110.f + TH - 18.f));
			Glow.Box(*FString::Printf(TEXT("glow_stage%d"), I % 7), FTransform(SR, L), FVector(9.f, 9.f, 9.f), false);
		}
		for (const float Y : { -300.f, 300.f })
		{
			UPointLightComponent* L = MakeLight(this, RootComponent, FLinearColor(1.f, 0.6f, 0.3f), 1600.f);
			L->SetWorldLocation(F.TransformPosition(FVector(300.f, Y, 500.f)));
			Lights.Insert(L, 0);
			NumStageLights++;
		}
	}
	if (Kinds.Contains(TEXT("stalls")) && !V.bPlanStalls)
	{
		// fair stalls round the venue, their fronts to the middle: a counter, four posts, a striped canopy
		TArray<float> Angles;
		if (bStage || bTree)
		{
			// on the side away from the stage, clear of the fountain in the middle
			const float Away = (-StageDir).Rotation().Yaw;
			for (int32 I = 0; I < 5; I++) Angles.Add(Away - 55.f + I * 27.5f);
		}
		else
		{
			for (int32 I = 0; I < 8; I++) if (I != 4) Angles.Add(V.Yaw + I * 45.f);
		}
		for (int32 Si = 0; Si < Angles.Num(); Si++)
		{
			const FVector Dir = FRotator(0.f, Angles[Si], 0.f).Vector();
			const FVector Base = GroundAt(C + Dir * R * 0.78f);
			const FRotator SR = (-Dir).Rotation();     // facing the middle
			const FTransform F(FRotator(0.f, SR.Yaw, 0.f), Base);
			K.BoxIn(TEXT("planks"), F, FVector(0.f, 0.f, 50.f), FVector(90.f, 240.f, 100.f), true);
			K.BoxIn(TEXT("canvas_b"), F, FVector(2.f, 0.f, 101.f), FVector(96.f, 246.f, 3.f), false);
			for (const float X : { -110.f, 50.f })
			{
				for (const float Y : { -118.f, 118.f })
				{
					K.Rod(TEXT("wood"), F.TransformPosition(FVector(X, Y, 0.f)), F.TransformPosition(FVector(X, Y, X < 0.f ? 250.f : 225.f)), 3.5f, 6, true, false);
				}
			}
			K.BoxIn(TEXT("planks"), F, FVector(-110.f, 0.f, 150.f), FVector(4.f, 236.f, 200.f), true);
			// the canopy: stripes sloping down to the front, with a scalloped edge
			const FName CA = Si % 2 ? TEXT("canvas_a") : TEXT("canvas_c");
			const int32 NS = 8;
			for (int32 I = 0; I < NS; I++)
			{
				const float Y0 = -130.f + 260.f * I / NS, Y1 = -130.f + 260.f * (I + 1) / NS;
				const FName M = I % 2 ? TEXT("canvas_b") : CA;
				const FVector A0 = F.TransformPosition(FVector(-125.f, Y0, 262.f)), A1 = F.TransformPosition(FVector(-125.f, Y1, 262.f));
				const FVector B0 = F.TransformPosition(FVector(75.f, Y0, 228.f)), B1 = F.TransformPosition(FVector(75.f, Y1, 228.f));
				K.Quad(M, A0, B0, B1, A1);
				K.Quad(M, A1, B1, B0, A0);
				const FVector D = F.TransformPosition(FVector(78.f, (Y0 + Y1) * 0.5f, 200.f));
				K.Tri(M, B0, B1, D);
				K.Tri(M, B1, B0, D);
			}
			// a warm bulb under the canopy
			Glow.Box(TEXT("glow_warm"), FTransform(F.TransformPosition(FVector(-10.f, 0.f, 215.f))), FVector(5.f, 5.f, 6.f), false);
		}
	}
	if (bTree)
	{
		// the New Year tree opposite the stage: tiers of fir, a spiral of bulbs, a star
		// between the fountain and the stage when the plan has one (its notes: "holidays: concerts, the New Year tree"),
		// kept inside the square and off the strings' lines; else opposite the stage
		const FVector T = V.bPlanStage ? GroundAt(TreeSpot(V))
			: GroundAt(C - Fwd * R * 0.55f);
		const float H = 950.f;
		K.Rod(TEXT("wood"), T, T + FVector(0.f, 0.f, 120.f), 16.f, 8, true, true);
		const int32 Tiers = 6;
		for (int32 I = 0; I < Tiers; I++)
		{
			const float Z0 = 100.f + I * (H - 150.f) / Tiers, Z1 = Z0 + (H - 100.f) / Tiers * 1.5f;
			const float R0 = 260.f * (1.f - (float)I / (Tiers + 0.5f)), R1 = R0 * 0.18f;
			const TArray<FVector2D> P = { { 0.f, Z0 }, { R0, Z0 + 20.f }, { R1, Z1 }, { 0.f, Z1 + 5.f } };
			const TArray<FName> M = { TEXT("fir"), TEXT("fir"), TEXT("fir") };
			K.Lathe(FTransform(T), P, M, 14, false, false);
		}
		K.CollideBox(FTransform(T + FVector(0.f, 0.f, 200.f)), FVector(120.f, 120.f, 200.f));
		for (int32 I = 0; I < 140; I++)
		{
			const float U = (float)I / 140;
			const float Z = 130.f + U * (H - 180.f);
			const float Rad = 255.f * (1.f - U) * 0.92f + 15.f;
			const float A = U * 2.f * PI * 7.f;
			Glow.Box(*FString::Printf(TEXT("glow_c%d"), I % 5), FTransform(T + FVector(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad, Z)), FVector(3.5f), false);
		}
		// a five-pointed star facing the middle
		const FVector Top = T + FVector(0.f, 0.f, H + 30.f);
		const FVector Out = (C - T).GetSafeNormal2D(), Side = FVector::CrossProduct(FVector::UpVector, Out);
		for (int32 I = 0; I < 5; I++)
		{
			const float A0 = 2.f * PI * I / 5, A1 = A0 + PI / 5, A2 = A0 - PI / 5;
			auto P = [&](float A, float Rr) { return Top + (Side * FMath::Sin(A) + FVector::UpVector * FMath::Cos(A)) * Rr; };
			Glow.Tri(TEXT("glow_star"), Top, P(A1, 22.f), P(A0, 55.f));
			Glow.Tri(TEXT("glow_star"), Top, P(A0, 55.f), P(A2, 22.f));
			Glow.Tri(TEXT("glow_star"), Top, P(A0, 55.f), P(A1, 22.f));
			Glow.Tri(TEXT("glow_star"), Top, P(A2, 22.f), P(A0, 55.f));
		}
		UPointLightComponent* L = MakeLight(this, RootComponent, FLinearColor(1.f, 0.75f, 0.45f), 1800.f);
		L->SetWorldLocation(T + FVector(0.f, 0.f, 400.f) + Out * 300.f);
		Lights.Add(L);
	}
	if (Kinds.Contains(TEXT("candles")))
	{
		// paper-bag candles in two rows across the venue (along the promenade, the beach's top)
		const FVector Along = FVector::CrossProduct(FVector::UpVector, V.SeaDir).GetSafeNormal();
		const float Len = R * 2.4f;
		for (const float Off : { -260.f, 260.f })
		{
			for (float S = -Len * 0.5f; S <= Len * 0.5f; S += 130.f)
			{
				const FVector Flat = C + Along * S + V.SeaDir * Off;
				// round a square: only on the paving, clear of the fountain basin in the middle
				const float FromMid = FVector::Dist2D(Flat, C);
				if (!bLine && (FromMid > R * 0.92f || FromMid < 1050.f))
				{
					continue;
				}
				const FVector P = GroundAt(Flat);
				// an open paper bag (four walls), the candle's flame standing up in it to just above the rim
				const FTransform Bag(FRotator(0.f, LyudFestParts::Rand01(Rng) * 90.f, 0.f), P);
				K.BoxIn(TEXT("canvas_b"), Bag, FVector(8.f, 0.f, 11.f), FVector(1.f, 14.f, 22.f), false);
				K.BoxIn(TEXT("canvas_b"), Bag, FVector(-8.f, 0.f, 11.f), FVector(1.f, 14.f, 22.f), false);
				K.BoxIn(TEXT("canvas_b"), Bag, FVector(0.f, 7.f, 11.f), FVector(16.f, 1.f, 22.f), false);
				K.BoxIn(TEXT("canvas_b"), Bag, FVector(0.f, -7.f, 11.f), FVector(16.f, 1.f, 22.f), false);
				Glow.Box(TEXT("glow_candle"), FTransform(P + FVector(0.f, 0.f, 18.f)), FVector(2.f, 2.f, 6.f), false);
			}
		}
	}
	if (Kinds.Contains(TEXT("birdhouses")))
	{
		// birdhouses on posts for the birds' day: a box, a pitched roof, a round hole
		for (int32 I = 0; I < 6; I++)
		{
			const FVector Dir = FRotator(0.f, V.Yaw + 15.f + I * 60.f, 0.f).Vector();
			const FVector Base = GroundAt(C + Dir * R * 0.6f);
			const FRotator Face = (-Dir).Rotation();
			const FTransform F(FRotator(0.f, Face.Yaw, 0.f), Base);
			K.Rod(TEXT("wood"), Base - FVector(0.f, 0.f, 20.f), Base + FVector(0.f, 0.f, 240.f), 4.f, 6, true, false);
			K.BoxIn(TEXT("planks"), F, FVector(0.f, 0.f, 260.f), FVector(22.f, 22.f, 32.f), false);
			const TArray<FVector2D> Roof = { { -16.f, -15.f }, { 16.f, -15.f }, { 0.f, 4.f } };
			K.Prism(TEXT("wood"), FTransform(FRotator(0.f, Face.Yaw, 90.f), Base + FVector(0.f, 0.f, 291.f)), Roof, -17.f, 17.f, false);
			K.BoxIn(TEXT("backdrop"), F, FVector(11.5f, 0.f, 266.f), FVector(1.f, 6.f, 6.f), false);
		}
	}

	if (Kinds.Contains(TEXT("red_lanterns")))
	{
		// big red paper lanterns (Lunar New Year, Mid-Autumn): gold caps, a tassel, every 3.4 m along the strings, a little
		// lower than the bunting so the two never touch
		for (int32 Si = 0; Si < Strings.Num(); Si++)
		{
			const FVector A = Strings[Si].Key - FVector(0.f, 0.f, 20.f), B = Strings[Si].Value - FVector(0.f, 0.f, 20.f);
			const float Len = FVector::Dist(A, B), Sag = FMath::Min(Len * (Si < Tops.Num() ? 0.07f : 0.1f), Si < Tops.Num() ? 150.f : 100.f);
			if (!Kinds.Contains(TEXT("bunting")))
			{
				const int32 N = FMath::Max(4, FMath::CeilToInt(Len / 150.f));
				FVector Prev = A;
				for (int32 I = 1; I <= N; I++)
				{
					const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / N);
					K.Rod(TEXT("rope"), Prev, P, 0.6f, 4, false, false);
					Prev = P;
				}
			}
			const int32 NL = FMath::Max(2, FMath::FloorToInt(Len / 340.f));
			for (int32 I = 1; I < NL; I++)
			{
				const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / NL);
				const FVector Mid = P - FVector(0.f, 0.f, 62.f);
				K.Rod(TEXT("rope"), P, Mid + FVector(0.f, 0.f, 26.f), 0.5f, 4, false, false);
				Ball(Glow, TEXT("glow_red"), Mid, 30.f, 44.f, 12);
				K.Rod(TEXT("gold"), Mid + FVector(0.f, 0.f, 20.f), Mid + FVector(0.f, 0.f, 27.f), 12.f, 10, true, false);
				K.Rod(TEXT("gold"), Mid - FVector(0.f, 0.f, 27.f), Mid - FVector(0.f, 0.f, 20.f), 12.f, 10, true, false);
				K.Rod(TEXT("canvas_a"), Mid - FVector(0.f, 0.f, 27.f), Mid - FVector(0.f, 0.f, 58.f), 2.2f, 5, true, false);
			}
		}
	}
	if (Kinds.Contains(TEXT("marigolds")))
	{
		// garlands of marigolds (Diwali, Holi, the Day of the Dead) swagged deep between the poles round the venue, and
		// a pot of them at every pole's foot
		for (int32 Si = 0; Si < FMath::Min(Strings.Num(), Tops.Num()); Si++)
		{
			const FVector A = Strings[Si].Key - FVector(0.f, 0.f, 70.f), B = Strings[Si].Value - FVector(0.f, 0.f, 70.f);
			const float Len = FVector::Dist(A, B), Sag = FMath::Min(Len * 0.14f, 220.f);
			const int32 NB = FMath::FloorToInt(Len / 11.f);
			for (int32 I = 0; I <= NB; I++)
			{
				const FVector P = LyudFestParts::Hang(A, B, Sag, (float)I / NB);
				K.Box(*FString::Printf(TEXT("marigold_%d"), (I / 9) % 2), FTransform(FRotator(LyudFestParts::Rand01(Rng) * 90.f, LyudFestParts::Rand01(Rng) * 90.f, 0.f), P),
					FVector(6.f, 6.f, 6.f), false);
			}
		}
		for (const FVector& T : Tops)
		{
			const FVector Base = T - FVector(0.f, 0.f, PoleH - 10.f);
			const FVector In = (C - T).GetSafeNormal2D();
			const FVector Pot = Base + In * 45.f;
			K.Rod(TEXT("clay"), Pot, Pot + FVector(0.f, 0.f, 32.f), 20.f, 10, true, true);
			for (int32 I = 0; I < 14; I++)
			{
				const float A = I * 2.39996f, Rr = 6.f + 10.f * FMath::Sqrt((I + 0.5f) / 14.f);
				K.Box(*FString::Printf(TEXT("marigold_%d"), I % 2), FTransform(FRotator(0.f, A * 57.f, 0.f), Pot + FVector(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr, 30.f + LyudFestParts::Rand01(Rng) * 6.f)),
					FVector(5.f, 5.f, 5.f), false);
			}
		}
	}
	if (Kinds.Contains(TEXT("balloons")))
	{
		// a bunch of balloons tied to every pole's top (Children's Day)
		for (int32 PiIdx = 0; PiIdx < Tops.Num(); PiIdx++)
		{
			const FVector T = Tops[PiIdx] + FVector(0.f, 0.f, 16.f);
			for (int32 I = 0; I < 6; I++)
			{
				const float A = PiIdx + I * 2.39996f;
				const FVector At = T + FVector(FMath::Cos(A) * 34.f, FMath::Sin(A) * 34.f, 70.f + I * 24.f + LyudFestParts::Rand01(Rng) * 8.f);
				K.Rod(TEXT("rope"), T, At - FVector(0.f, 0.f, 19.f), 0.3f, 3, false, false);
				Ball(K, *FString::Printf(TEXT("balloon_%d"), (I + PiIdx) % 5), At, 15.f, 38.f, 10);
			}
		}
	}
	if (Kinds.Contains(TEXT("pumpkins")))
	{
		// carved pumpkins with a candle in them round the venue (Halloween): ribbed, a stem, a glowing face to the middle
		const int32 NP = 18;
		for (int32 I = 0; I < NP; I++)
		{
			// round a square; along a walk in two rows facing each other
			const float Ang = V.Yaw + 10.f + I * 360.f / NP;
			const FVector Side = FVector::CrossProduct(FVector::UpVector, V.SeaDir).GetSafeNormal();
			const FVector Dir = bLine ? (I % 2 ? V.SeaDir : -V.SeaDir) : FRotator(0.f, Ang, 0.f).Vector();
			const FVector P = bLine ? GroundAt(C + Side * (-R * 1.5f + (I / 2) * R * 3.f / (NP / 2 - 1)) + Dir * 300.f)
				: GroundAt(C + Dir * R * (I % 2 ? 0.86f : 0.8f));
			const float Rr = 32.f + LyudFestParts::Rand01(Rng) * 12.f, H = Rr * 1.3f;
			TArray<FVector2D> Prof;
			for (int32 J = 0; J <= 6; J++)
			{
				const float A = PI * J / 6;
				Prof.Add(FVector2D(FMath::Sin(A) * Rr, H * 0.5f - FMath::Cos(A) * H * 0.5f));
			}
			TArray<FName> M;
			M.Init(TEXT("pumpkin"), Prof.Num() - 1);
			K.Lathe(FTransform(FRotator(0.f, LyudFestParts::Rand01(Rng) * 30.f, 0.f), P), Prof, M, 14, false, false);
			// its ribs: shallow ridges from top to bottom
			for (int32 J = 0; J < 8; J++)
			{
				const FVector Rd = FRotator(0.f, J * 45.f + 22.5f, 0.f).Vector();
				FVector Prev = P + FVector(0.f, 0.f, 2.f);
				for (int32 Q = 1; Q <= 5; Q++)
				{
					const float A = PI * Q / 6;
					const FVector Pt = P + Rd * (FMath::Sin(A) * Rr * 1.02f) + FVector(0.f, 0.f, H * 0.5f - FMath::Cos(A) * H * 0.5f);
					K.Rod(TEXT("pumpkin"), Prev, Pt, Rr * 0.09f, 5, false, false);
					Prev = Pt;
				}
			}
			K.Rod(TEXT("fir"), P + FVector(0.f, 0.f, H - 3.f), P + FVector(0.f, 0.f, H + 8.f), 2.5f, 5, true, false);
			const FVector In = -Dir;
			const FRotator Face = In.Rotation();
			const FVector SideV = FVector::CrossProduct(FVector::UpVector, In);
			// the face sits on the surface: the body's radius at that height (an ellipsoid), less the sideways offset
			auto OnSkin = [&](float Z, float Lat)
			{
				const float U = (Z - H * 0.5f) / (H * 0.5f);
				const float Rz = Rr * FMath::Sqrt(FMath::Max(0.f, 1.f - U * U)) * FMath::Cos(PI / 14.f);     // the lathe's flat faces
				return P + In * (FMath::Sqrt(FMath::Max(0.f, Rz * Rz - Lat * Lat)) - 0.6f) + SideV * Lat + FVector(0.f, 0.f, Z);
			};
			Glow.Box(TEXT("glow_pumpkin"), FTransform(Face, OnSkin(H * 0.6f, Rr * 0.3f)), FVector(1.f, Rr * 0.12f, Rr * 0.12f), false);      // the eyes
			Glow.Box(TEXT("glow_pumpkin"), FTransform(Face, OnSkin(H * 0.6f, -Rr * 0.3f)), FVector(1.f, Rr * 0.12f, Rr * 0.12f), false);
			for (int32 Q = -2; Q <= 2; Q++)     // the grin, in five pieces round the curve
			{
				const float Lat = Q * Rr * 0.13f;
				Glow.Box(TEXT("glow_pumpkin"), FTransform(Face, OnSkin(H * 0.36f + FMath::Abs(Q) * Rr * 0.04f, Lat)), FVector(1.f, Rr * 0.07f, Rr * 0.06f), false);
			}
		}
	}
	if (Kinds.Contains(TEXT("wish_tree")))
	{
		// Tanabata: tall bamboo with leafy tops, hung with paper wishes (tanzaku) in five colours; the hero ties one on
		const FVector LineDirW = FVector::CrossProduct(FVector::UpVector, V.SeaDir).GetSafeNormal();
		for (int32 I = 0; I < 5; I++)
		{
			const FVector Base = GroundAt(C + LineDirW * (-R * 1.2f + I * R * 0.6f) - V.SeaDir * 250.f);
			const FVector Lean = FVector(LyudFestParts::Rand01(Rng) - 0.5f, LyudFestParts::Rand01(Rng) - 0.5f, 0.f) * 50.f;
			const FVector Top = Base + FVector(0.f, 0.f, 520.f) + Lean;
			K.Rod(TEXT("bamboo"), Base - FVector(0.f, 0.f, 30.f), Top, 5.5f, 8, true, false);
			K.CollideBox(FTransform(Base + FVector(0.f, 0.f, 150.f)), FVector(8.f, 8.f, 150.f));
			for (int32 J = 0; J < 6; J++)
			{
				K.Rod(TEXT("bamboo"), Base + FVector(0.f, 0.f, 60.f + J * 80.f) + Lean * (J / 6.f), Base + FVector(0.f, 0.f, 64.f + J * 80.f) + Lean * (J / 6.f), 6.5f, 8, true, false);
			}
			// branches with leaves and the wishes hanging from them
			for (int32 J = 0; J < 9; J++)
			{
				const float A = J * 2.39996f + I;
				const FVector From = Base + FVector(0.f, 0.f, 260.f + J * 28.f) + Lean * ((260.f + J * 28.f) / 520.f);
				const FVector To = From + FVector(FMath::Cos(A) * 110.f, FMath::Sin(A) * 110.f, 45.f);
				K.Rod(TEXT("bamboo"), From, To, 1.4f, 4, false, false);
				for (int32 L = 0; L < 4; L++)
				{
					const FVector Lf = FMath::Lerp(From, To, 0.35f + L * 0.2f);
					const FVector Dir = FVector(FMath::Cos(A + L), FMath::Sin(A + L), -0.4f).GetSafeNormal();
					const FVector Sd = FVector::CrossProduct(Dir, FVector::UpVector).GetSafeNormal() * 4.f;
					K.Tri(TEXT("leaf"), Lf + Sd, Lf - Sd, Lf + Dir * 32.f);
					K.Tri(TEXT("leaf"), Lf - Sd, Lf + Sd, Lf + Dir * 32.f);
				}
				for (int32 W = 0; W < 3; W++)
				{
					const FVector Hk = FMath::Lerp(From, To, 0.3f + W * 0.28f);
					const FVector Face = FVector(FMath::Cos(A + 1.6f), FMath::Sin(A + 1.6f), 0.f) * 3.5f;
					const FVector T0 = Hk - FVector(0.f, 0.f, 6.f), T1 = T0 - FVector(0.f, 0.f, 22.f);
					const FName M(*FString::Printf(TEXT("flag_%d"), (J + W + I) % 5));
					K.Rod(TEXT("rope"), Hk, T0, 0.2f, 3, false, false);
					K.Quad(M, T1 - Face, T1 + Face, T0 + Face, T0 - Face);
					K.Quad(M, T0 - Face, T0 + Face, T1 + Face, T1 - Face);
				}
			}
			WishTrees.Add(Base);
		}
	}

	auto Make = [this](FLyudMeshKit& Kit, const TCHAR* Name, bool bSolid)
	{
		if (Kit.IsEmpty())
		{
			return;
		}
		TArray<FName> Slots;
		UStaticMesh* Mesh = Kit.Build(this, Name, Slots);
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
		Comp->SetStaticMesh(Mesh);
		for (int32 I = 0; I < Slots.Num(); I++)
		{
			Comp->SetMaterial(I, Mat(Slots[I]));
		}
		Comp->SetMobility(EComponentMobility::Static);
		Comp->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Comp->SetCollisionProfileName(bSolid ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		Comp->SetCastShadow(bSolid);
		Comp->SetCachedMaxDrawDistance(bSolid ? 60000.f : 40000.f);
		Comp->LightingChannels.bChannel1 = true;
		if (!bSolid)
		{
			Comp->bAffectDistanceFieldLighting = false;
		}
		Comp->SetupAttachment(RootComponent);
		Comp->RegisterComponent();
		AddInstanceComponent(Comp);
	};
	// the mesh kit works in world space: the actor stands at the origin
	Make(K, TEXT("FestivalDecor"), true);
	Make(Glow, TEXT("FestivalLights"), false);
	if (!Cloth.IsEmpty())
	{
		UMaterialInterface* ClothMat = LyudFestParts::LoadCloth();
		Mats.Add(TEXT("cloth"), ClothMat);
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, TEXT("FestivalCloth"));
		Comp->SetStaticMesh(Cloth.Build(this, TEXT("FestivalCloth")));
		Comp->SetMaterial(0, ClothMat);
		Comp->SetMobility(EComponentMobility::Static);
		LyudFestParts::ClothComponent(Comp, 45000.f);
		Comp->SetupAttachment(RootComponent);
		Comp->RegisterComponent();
		AddInstanceComponent(Comp);
	}
	UE_LOG(LogTemp, Display, TEXT("Festivals: decor %s at %s (%d + %d + %d cloth triangles%s)"), *FString::Join(Kinds, TEXT(",")), *V.Center.ToString(),
		K.NumTriangles(), Glow.NumTriangles(), Cloth.NumTriangles(), bStreetToo ? TEXT(", the town's strings apart") : TEXT(""));
}

void ALyudFestivalDecor::SetLights(float Night, bool bInParty)
{
	// steps of a fiftieth while the light fades, but full day (0) and night (1) are always reached exactly: stopping a
	// hair short of 0 kept every decoration's point light lit (the renderer only skips a black one) all day long
	if (FMath::Abs(Night - LightLevel) > 0.02f || (Night != LightLevel && (Night <= 0.f || Night >= 1.f)))
	{
		LightLevel = Night;
		for (int32 I = 0; I < Glows.Num(); I++)
		{
			if (!StageGlows.Contains(Glows[I]))
			{
				const float Base = GlowBase[I * 2], Min = GlowBase[I * 2 + 1];
				Glows[I]->SetScalarParameterValue(TEXT("Intensity"), Base * FMath::Lerp(Min, 1.f, Night));
			}
		}
		for (int32 I = 0; I < Lights.Num(); I++)
		{
			if (!bParty || I >= NumStageLights)
			{
				Lights[I]->SetIntensity(Night * 900.f);
			}
		}
	}
	if (bInParty != bParty)
	{
		bParty = bInParty;
		SetActorTickEnabled(bParty);
		if (!bParty)
		{
			for (UMaterialInstanceDynamic* G : StageGlows) G->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			// the stage's lamps back to their warm white (the show left them on its last colour)
			for (int32 I = 0; I < NumStageLights && I < Lights.Num(); I++) Lights[I]->SetLightColor(FLinearColor(1.f, 0.6f, 0.3f));
			LightLevel = -1.f;
		}
	}
}

void ALyudFestivalDecor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// the stage's lights run through their colours, chasing along the truss (4 updates a second)
	Clock += DeltaTime;
	static const FName IntensityParam(TEXT("Intensity")), ColorParam(TEXT("Color"));
	for (int32 I = 0; I < StageGlows.Num(); I++)
	{
		const float W = 0.5f + 0.5f * FMath::Sin(Clock * 2.6f + I * 0.9f);
		StageGlows[I]->SetScalarParameterValue(IntensityParam, 4.f + 40.f * W * W);
		StageGlows[I]->SetVectorParameterValue(ColorParam, FireColors[(I + (int32)(Clock * 0.5f)) % UE_ARRAY_COUNT(FireColors)]);
	}
	for (int32 I = 0; I < NumStageLights; I++)
	{
		const float W = 0.5f + 0.5f * FMath::Sin(Clock * 1.7f + I * 2.1f);
		Lights[I]->SetIntensity(400.f + 2400.f * W * FMath::Max(LightLevel, 0.3f));
		Lights[I]->SetLightColor(FireColors[(I * 3 + (int32)(Clock * 0.5f)) % UE_ARRAY_COUNT(FireColors)]);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// fireworks

ALyudFireworks::ALyudFireworks()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ALyudFireworks::Rand()
{
	return LyudFestParts::Rand01(Rng);
}

void ALyudFireworks::Setup(const FVector& InLaunch, const FVector& SeaDir, double InEndsAt)
{
	Launch = InLaunch;
	Sea = SeaDir;
	EndsAt = InEndsAt;
	Rng = FestivalHash(InLaunch.ToString()) ^ (uint32)InEndsAt;
	// the sounds once (they may not be imported yet: then the shells are silent)
	LaunchSound = LyudFestLoadSound(this, TEXT("/Game/Audio/Festival/S_firework_launch_01.S_firework_launch_01"));
	LaunchAtt = MakeAttenuation(this, 3000.f, 60000.f);
	CheerAtt = MakeAttenuation(this, 2500.f, 20000.f);
	// placed, not faded again: Boom's level already falls with the distance
	BoomAtt = MakeAttenuation(this, 1000.f, 1000.f);
	BoomAtt->Attenuation.bAttenuate = false;
	CheerSound = LyudFestLoadSound(this, TEXT("/Game/Audio/Festival/S_cheer_01.S_cheer_01"));
	for (int32 I = 1; I <= 3; I++)
	{
		const FString Path = FString::Printf(TEXT("/Game/Audio/Festival/S_firework_boom_%02d.S_firework_boom_%02d"), I, I);
		if (USoundBase* B = LyudFestLoadSound(this, Path))
		{
			BoomSounds.Add(B);
		}
	}
	// one burst: 110 streaks out from the middle on a unit sphere (r 0.62..1 of 100 cm), scaled up as it opens
	FLyudMeshKit B, T;
	const int32 N = 110;
	for (int32 I = 0; I < N; I++)
	{
		const float Y = 1.f - 2.f * (I + 0.5f) / N, Rr = FMath::Sqrt(1.f - Y * Y), Phi = I * 2.39996f;
		const FVector D(FMath::Cos(Phi) * Rr, FMath::Sin(Phi) * Rr, Y);
		B.Rod(TEXT("glow"), D * 62.f, D * 100.f, 0.55f, 3, false, false);
	}
	T.Rod(TEXT("glow"), FVector(0.f, 0.f, -260.f), FVector::ZeroVector, 6.f, 4, false, false);
	TArray<FName> Slots;
	BurstMesh = B.Build(this, TEXT("FireworkBurst"), Slots);
	TrailMesh = T.Build(this, TEXT("FireworkTrail"), Slots);
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInstanceDynamic* TrailMat = UMaterialInstanceDynamic::Create(G, this);
	TrailMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.7f, 0.35f));
	TrailMat->SetScalarParameterValue(TEXT("Intensity"), 25.f);
	for (int32 I = 0; I < 14; I++)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(BurstMesh);
		Lightweight(C);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(G, this);
		C->SetMaterial(0, M);
		C->SetupAttachment(RootComponent);
		C->SetVisibility(false);
		C->RegisterComponent();
		Bursts.Add(C);
		BurstMats.Add(M);
		UStaticMeshComponent* Tr = NewObject<UStaticMeshComponent>(this);
		Tr->SetStaticMesh(TrailMesh);
		Lightweight(Tr);
		Tr->SetMaterial(0, TrailMat);
		Tr->SetupAttachment(RootComponent);
		Tr->SetVisibility(false);
		Tr->RegisterComponent();
		Trails.Add(Tr);
	}
	for (int32 I = 0; I < 3; I++)
	{
		Flashes.Add(MakeLight(this, RootComponent, FLinearColor::White, 60000.f));
	}
	NextShell = 0.5f;
}

void ALyudFireworks::Fire(bool bFinale)
{
	int32 Free = -1;
	for (int32 I = 0; I < Bursts.Num(); I++)
	{
		bool bUsed = false;
		for (const FShell& S : Shells) bUsed |= S.Comp == I;
		if (!bUsed)
		{
			Free = I;
			break;
		}
	}
	if (Free < 0)
	{
		return;
	}
	// the townsfolk look up, point, photograph (docs/town_manners.md)
	if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(GetWorld()))
	{
		static const FName FireworksName(TEXT("fireworks"));
		// (from where the shells go up: the people who see them turn to it)
		People->SetSkyShow(FireworksName, bFinale ? 1.f : 0.8f, 8.f, Launch);
	}
	FShell S;
	S.Comp = Free;
	S.T = 0.f;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Sea);
	S.From = Launch + Side * (Rand() - 0.5f) * 6000.f;
	S.Burst = S.From + FVector(0.f, 0.f, 9000.f + Rand() * 7000.f) + Side * (Rand() - 0.5f) * 3000.f + Sea * Rand() * 2500.f;
	S.Rise = 1.4f + Rand() * 0.8f;
	S.Life = 2.4f + Rand() * 1.0f;
	S.Radius = (bFinale ? 3200.f : 2600.f) + Rand() * 2200.f;
	Shells.Add(S);
	const int32 NC = UE_ARRAY_COUNT(FireColors);
	Shells.Last().Color = FireColors[FMath::Min((int32)(Rand() * NC), NC - 1)];
	BurstMats[Free]->SetVectorParameterValue(TEXT("Color"), Shells.Last().Color);
	if (LaunchSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, S.From, 0.6f * LyudFestVolume(this), 0.9f + Rand() * 0.2f, 0.f, LaunchAtt);
	}
}

void ALyudFireworks::Boom(float Vol, const FVector& At)
{
	if (BoomSounds.Num() > 0)
	{
		USoundBase* B = BoomSounds[FMath::Min((int32)(Rand() * BoomSounds.Num()), BoomSounds.Num() - 1)];
		// from the sky where it burst, not inside the head (2D it also went on booming under the pause menu: PlaySound2D
		// makes a UI sound)
		UGameplayStatics::PlaySoundAtLocation(this, B, At, FRotator::ZeroRotator, Vol * LyudFestVolume(this), 0.85f + Rand() * 0.3f, 0.f, BoomAtt);
	}
}

void ALyudFireworks::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = CalSeconds(GetWorld());
	const bool bOn = Now < EndsAt;
	const bool bFinale = bOn && EndsAt - Now < 45.0;
	NextShell -= DeltaTime;
	if (bOn && NextShell <= 0.f)
	{
		Fire(bFinale);
		NextShell = bFinale ? 0.18f + Rand() * 0.3f : 1.1f + Rand() * 2.6f;
	}
	FVector Cam = Launch;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	}
	float Flash[3] = { 0.f, 0.f, 0.f };
	FVector FlashAt[3];
	FLinearColor FlashCol[3];
	for (int32 Si = Shells.Num() - 1; Si >= 0; Si--)
	{
		FShell& S = Shells[Si];
		S.T += DeltaTime;
		UStaticMeshComponent* Burst = Bursts[S.Comp];
		UStaticMeshComponent* Trail = Trails[S.Comp];
		if (S.T < S.Rise)
		{
			// the shell climbs, slowing near the top
			const float U = S.T / S.Rise;
			const FVector P = FMath::Lerp(S.From, S.Burst, 1.f - (1.f - U) * (1.f - U));
			Trail->SetWorldLocationAndRotation(P, FRotationMatrix::MakeFromZ(S.Burst - S.From).Rotator());
			Trail->SetVisibility(true);
			continue;
		}
		Trail->SetVisibility(false);
		const float T = S.T - S.Rise;
		if (T > S.Life)
		{
			Burst->SetVisibility(false);
			if (!S.bBoom)
			{
				// far off: the burst has faded and its boom is still on the way
				const float Dist = FVector::Dist(S.Burst, Cam);
				PendingBooms.Add({ Dist / 34300.f - T, FMath::Clamp(1.2f - Dist / 120000.f, 0.25f, 1.f), S.Burst });
			}
			Shells.RemoveAt(Si);
			continue;
		}
		// opens fast, slows in the air, droops
		const float Open = 1.f - FMath::Exp(-T / 0.32f);
		const float Scale = FMath::Max(0.02f, S.Radius * Open / 100.f);
		// placed and scaled in one transform update (two moved its 110 streaks' bounds and render transform twice)
		Burst->SetWorldTransform(FTransform(Burst->GetComponentQuat(), S.Burst - FVector(0.f, 0.f, 120.f * T * T), FVector(Scale)));
		Burst->SetVisibility(true);
		const float Fade = FMath::Square(1.f - T / S.Life);
		static const FName BurstIntensity(TEXT("Intensity"));
		BurstMats[S.Comp]->SetScalarParameterValue(BurstIntensity, 60.f * Fade * (T < 0.08f ? 3.f : 1.f));
		// the flash lights the water and the crowd for a moment
		const float F = FMath::Max(0.f, 1.f - T / 0.45f);
		for (int32 L = 0; L < 3; L++)
		{
			if (F > Flash[L])
			{
				Flash[L] = F;
				FlashAt[L] = S.Burst;
				FlashCol[L] = S.Color;
				break;
			}
		}
		// the boom arrives by the distance (343 m/s)
		if (!S.bBoom && T >= FVector::Dist(S.Burst, Cam) / 34300.f)
		{
			S.bBoom = true;
			Boom(FMath::Clamp(1.2f - FVector::Dist(S.Burst, Cam) / 120000.f, 0.25f, 1.f), S.Burst);
		}
	}
	for (int32 Bi = PendingBooms.Num() - 1; Bi >= 0; Bi--)
	{
		PendingBooms[Bi].In -= DeltaTime;
		if (PendingBooms[Bi].In <= 0.f)
		{
			Boom(PendingBooms[Bi].Vol, PendingBooms[Bi].At);
			PendingBooms.RemoveAtSwap(Bi);
		}
	}
	for (int32 L = 0; L < 3; L++)
	{
		Flashes[L]->SetIntensity(Flash[L] * 120000.f);
		if (Flash[L] > 0.f)
		{
			Flashes[L]->SetWorldLocation(FlashAt[L]);
			Flashes[L]->SetLightColor(FlashCol[L]);
		}
	}
	if (!bOn && !bCheered && Shells.Num() == 0)
	{
		// the last shell gone: the crowd on the shore cheers
		bCheered = true;
		if (CheerSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, CheerSound, Launch - Sea * 12000.f + FVector(0.f, 0.f, 200.f), LyudFestVolume(this), 1.f, 0.f, CheerAtt);
		}
	}
	if (!bOn && Shells.Num() == 0 && PendingBooms.Num() == 0)
	{
		Destroy();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// sky lanterns

ALyudSkyLanterns::ALyudSkyLanterns()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ALyudSkyLanterns::Rand()
{
	return LyudFestParts::Rand01(Rng);
}

void ALyudSkyLanterns::Setup(const FVector& InBeach, const FVector& SeaDir, double InEndsAt, bool bOnWater)
{
	Beach = InBeach;
	Sea = SeaDir;
	EndsAt = InEndsAt;
	bWater = bOnWater;
	Rng = FestivalHash(InBeach.ToString()) ^ 0x5bd1e995u;
	FLyudMeshKit K;
	if (bWater)
	{
		// a floating lantern (toro nagashi, a krathong): a paper box lit inside, on a little wooden float
		K.Box(TEXT("wood"), FTransform(FVector(0.f, 0.f, 2.5f)), FVector(17.f, 17.f, 2.5f), false);
		K.Box(TEXT("glow"), FTransform(FVector(0.f, 0.f, 18.f)), FVector(11.f, 11.f, 13.f), false);
		K.Box(TEXT("wood"), FTransform(FVector(0.f, 0.f, 32.f)), FVector(13.f, 13.f, 1.2f), false);
	}
	else
	{
		// a paper lantern: a tall tapering shade, open below
		const TArray<FVector2D> P = { { 20.f, 0.f }, { 26.f, 30.f }, { 28.f, 58.f }, { 0.f, 62.f } };
		const TArray<FName> M = { TEXT("glow"), TEXT("glow"), TEXT("glow") };
		K.Lathe(FTransform::Identity, P, M, 8, false, false);
	}
	TArray<FName> Slots;
	Mesh = K.Build(this, bWater ? TEXT("WaterLantern") : TEXT("SkyLantern"), Slots);
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Glow = UMaterialInstanceDynamic::Create(G, this);
	Glow->SetVectorParameterValue(TEXT("Color"), bWater ? FLinearColor(1.f, 0.62f, 0.22f) : FLinearColor(1.f, 0.48f, 0.14f));
	Glow->SetScalarParameterValue(TEXT("Intensity"), bWater ? 6.f : 9.f);
	UMaterialInstanceDynamic* Wood = nullptr;
	if (bWater)
	{
		UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, FestivalPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		Wood = UMaterialInstanceDynamic::Create(Paint, this);
		Wood->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.3f, 0.19f, 0.1f));
		Wood->SetScalarParameterValue(TEXT("Roughness"), 0.8f);
		Wood->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		WoodMat = Wood;
	}
	for (int32 I = 0; I < (bWater ? 50 : 70); I++)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		Lightweight(C);
		for (int32 Si = 0; Si < Slots.Num(); Si++)
		{
			C->SetMaterial(Si, Slots[Si] == TEXT("wood") && Wood ? static_cast<UMaterialInterface*>(Wood) : static_cast<UMaterialInterface*>(Glow.Get()));
		}
		C->SetupAttachment(RootComponent);
		C->SetVisibility(false);
		C->RegisterComponent();
		Comps.Add(C);
		Lanterns.AddDefaulted();
	}
}

bool ALyudSkyLanterns::HasFree() const
{
	for (const FLantern& L : Lanterns)
	{
		if (L.T < 0.f)
		{
			return true;
		}
	}
	return false;
}

bool ALyudSkyLanterns::Release(const FVector& At, bool bHero)
{
	for (int32 I = 0; I < Lanterns.Num(); I++)
	{
		if (Lanterns[I].T < 0.f)
		{
			FLantern& L = Lanterns[I];
			L.T = 0.f;
			L.P = At;
			L.V = bWater ? Sea * (bHero ? 38.f : 22.f + Rand() * 16.f)
				: FVector(0.f, 0.f, bHero ? 85.f : 55.f + Rand() * 45.f) + Sea * (40.f + Rand() * 60.f);
			L.Phase = Rand() * 10.f;
			if (bWater)
			{
				// set down on the water's edge in front of him
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Sea);
				L.P = Beach + Side * FMath::Clamp(FVector::DotProduct(At - Beach, Side), -1500.f, 1500.f);
			}
			Comps[I]->SetWorldLocation(L.P);
			Comps[I]->SetVisibility(true);
			return true;
		}
	}
	return false;
}

void ALyudSkyLanterns::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bOn = CalSeconds(GetWorld()) < EndsAt;
	NextRelease -= DeltaTime;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Sea);
	if (bOn && NextRelease <= 0.f)
	{
		NextRelease = bWater ? 1.5f + Rand() * 3.f : 2.5f + Rand() * 6.f;
		// the town keeps a few back, so the hero can always light one of his own
		int32 Free = 0;
		for (const FLantern& Q : Lanterns) Free += Q.T < 0.f;
		for (int32 I = 0; I < (Free > 3 ? Lanterns.Num() : 0); I++)
		{
			if (Lanterns[I].T < 0.f)
			{
				FLantern& L = Lanterns[I];
				L.T = 0.f;
				if (bWater)
				{
					L.P = Beach + Side * (Rand() - 0.5f) * 3000.f;
					L.V = Sea * (22.f + Rand() * 16.f) + Side * (Rand() - 0.5f) * 10.f;
				}
				else
				{
					L.P = Beach + Side * (Rand() - 0.5f) * 3000.f + Sea * (Rand() - 0.5f) * 500.f + FVector(0.f, 0.f, 120.f);
					L.V = FVector(0.f, 0.f, 55.f + Rand() * 45.f) + Sea * (40.f + Rand() * 60.f) + Side * (Rand() - 0.5f) * 30.f;
				}
				L.Phase = Rand() * 10.f;
				Comps[I]->SetVisibility(true);
				break;
			}
		}
	}
	// floating ones ride the water as the tide moves it
	float WaterZ = Beach.Z;
	if (bWater)
	{
		if (!SeaActor.IsValid())
		{
			SeaActor = ALyudSea::Get(this);
		}
		if (const ALyudSea* SeaPtr = SeaActor.Get())
		{
			WaterZ = SeaPtr->SeaLevel();
		}
	}
	int32 Alive = 0;
	for (int32 I = 0; I < Lanterns.Num(); I++)
	{
		FLantern& L = Lanterns[I];
		if (L.T < 0.f)
		{
			continue;
		}
		L.T += DeltaTime;
		if (bWater)
		{
			// a slow drift out to sea, bobbing on the swell, slowly spinning; gone when far out or burnt down
			L.P += L.V * DeltaTime + FVector(FMath::Sin(L.T * 0.3f + L.Phase), FMath::Cos(L.T * 0.25f + L.Phase), 0.f) * 6.f * DeltaTime;
			L.P.Z = WaterZ + FMath::Sin(L.T * 1.3f + L.Phase) * 4.f;
			if (L.T > 1500.f || FVector::Dist2D(L.P, Beach) > 40000.f)
			{
				L.T = -1.f;
				Comps[I]->SetVisibility(false);
				continue;
			}
			Alive++;
			// one move a frame (shown when it was let go)
			Comps[I]->SetWorldLocationAndRotation(L.P, FRotator(FMath::Sin(L.T * 1.1f + L.Phase) * 3.f, L.Phase * 30.f + L.T * 2.f, FMath::Cos(L.T * 0.9f + L.Phase) * 3.f));
			continue;
		}
		// a slow climb that eases off as the air in them cools, a little sway
		const float Lift = FMath::Max(0.25f, 1.f - L.T / 900.f);
		L.P += (L.V * FVector(1.f, 1.f, Lift)) * DeltaTime + FVector(FMath::Sin(L.T * 0.4f + L.Phase), FMath::Cos(L.T * 0.33f + L.Phase), 0.f) * 8.f * DeltaTime;
		if (L.T > 1100.f || L.P.Z - Beach.Z > 60000.f)
		{
			L.T = -1.f;
			Comps[I]->SetVisibility(false);
			continue;
		}
		Alive++;
		Comps[I]->SetWorldLocationAndRotation(L.P, FRotator(FMath::Sin(L.T * 0.7f + L.Phase) * 4.f, L.Phase * 30.f, FMath::Cos(L.T * 0.6f + L.Phase) * 4.f));
	}
	if (!bOn && Alive == 0)
	{
		Destroy();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// the bonfire

ALyudBonfire::ALyudBonfire()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

double ALyudBonfire::NowCal(const UWorld* World)
{
	return CalSeconds(World);
}

void ALyudBonfire::Setup(const FVector& At, bool bEffigy, double InEndsAt)
{
	StartsAt = CalSeconds(GetWorld());
	EndsAt = InEndsAt;
	SetActorLocation(At);
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, FestivalPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	auto PaintMat = [&](const FLinearColor& C)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Paint, this);
		M->SetVectorParameterValue(TEXT("Color"), C);
		M->SetScalarParameterValue(TEXT("Roughness"), 0.9f);
		return M;
	};
	auto Add = [&](UStaticMesh* Mesh, UMaterialInterface* M, bool bLight)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		if (bLight)
		{
			Lightweight(C);
		}
		else
		{
			C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			C->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			C->LightingChannels.bChannel1 = true;      // the outdoor sun and the fire's own light
		}
		for (int32 I = 0; I < C->GetNumMaterials(); I++) C->SetMaterial(I, M);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		return C;
	};
	TArray<FName> Slots;
	// the logs: a tipi of ten
	FLyudMeshKit Logs;
	for (int32 I = 0; I < 10; I++)
	{
		const FVector D = FRotator(0.f, I * 36.f, 0.f).Vector();
		Logs.Rod(TEXT("wood"), D * 110.f, D * 12.f + FVector(0.f, 0.f, 170.f), 7.f, 6, true, false);
	}
	Logs.CollideBox(FTransform(FVector(0.f, 0.f, 60.f)), FVector(90.f, 90.f, 60.f));
	Add(Logs.Build(this, TEXT("BonfireLogs"), Slots), PaintMat(FLinearColor(0.12f, 0.07f, 0.04f)), false);
	// the flames: three tongues of different heights, each flickering by its own clock
	FlameMat = UMaterialInstanceDynamic::Create(G, this);
	FlameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.42f, 0.08f));
	FlameMat->SetScalarParameterValue(TEXT("Intensity"), LyudFireLight::BonfireFlameEmissive);
	for (int32 I = 0; I < 3; I++)
	{
		FLyudMeshKit F;
		const float H = 180.f + I * 70.f, R = 70.f - I * 14.f;
		const TArray<FVector2D> P = { { 0.f, 0.f }, { R, 25.f }, { R * 0.6f, H * 0.55f }, { 0.f, H } };
		const TArray<FName> M = { TEXT("glow"), TEXT("glow"), TEXT("glow") };
		F.Lathe(FTransform(FRotator(0.f, I * 40.f, 0.f), FVector(FMath::Cos(I * 2.1f) * 18.f, FMath::Sin(I * 2.1f) * 18.f, 10.f)), P, M, 7, false, false);
		UStaticMeshComponent* C = Add(F.Build(this, *FString::Printf(TEXT("BonfireFlame%d"), I), Slots), FlameMat, true);
		// low until it catches (Tick)
		C->SetRelativeScale3D(FVector(0.4f, 0.4f, 0.01f));
		Flames.Add(C);
	}
	if (bEffigy)
	{
		// the straw doll of Maslenitsa on a pole in the middle of the fire
		FLyudMeshKit E;
		E.Rod(TEXT("wood"), FVector(0.f, 0.f, 0.f), FVector(0.f, 0.f, 420.f), 5.f, 6, true, false);
		E.Rod(TEXT("wood"), FVector(0.f, -110.f, 330.f), FVector(0.f, 110.f, 330.f), 4.f, 6, true, false);
		const TArray<FVector2D> Dress = { { 0.f, 170.f }, { 75.f, 175.f }, { 22.f, 340.f }, { 0.f, 345.f } };
		const TArray<FName> M = { TEXT("straw"), TEXT("straw"), TEXT("straw") };
		E.Lathe(FTransform::Identity, Dress, M, 10, false, false);
		Ball(E, TEXT("straw"), FVector(0.f, 0.f, 375.f), 22.f, 46.f);
		Effigy = Add(E.Build(this, TEXT("Effigy"), Slots), PaintMat(FLinearColor(0.62f, 0.5f, 0.24f)), false);
	}
	Light = MakeLight(this, RootComponent, FLinearColor(1.f, 0.55f, 0.25f), LyudFireLight::BonfireRadiusCm);
	Light->SetRelativeLocation(FVector(0.f, 0.f, LyudFireLight::BonfireLightZ));
	if (USoundBase* Crackle = LyudFestLoadSound(this, TEXT("/Game/Audio/Festival/S_bonfire_loop_01.S_bonfire_loop_01")))
	{
		// with an attenuation of its own (the imported sound has none and would be heard all over the map)
		// (quiet at first: it rises as the fire catches, Tick)
		CrackleLevel = LyudFestVolume(this);
		CrackleSet = CrackleLevel * 0.05f;
		CrackleLoop = UGameplayStatics::SpawnSoundAttached(Crackle, RootComponent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
			true, CrackleSet, 1.f, 0.f, MakeAttenuation(this, 400.f, 5000.f));
	}
}

void ALyudBonfire::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock += DeltaTime;
	const double Now = CalSeconds(GetWorld());
	// it dies down over the last ten minutes of its phase
	const float Life = (float)FMath::Clamp((EndsAt - Now) / 600.0, 0.0, 1.0);
	// it catches over its first seconds (it stood there at full height from the first frame, with its light and crackle,
	// wherever it was lit: the people's circle lights one near the hero), and its last embers die over a few seconds
	Embers = FMath::FInterpConstantTo(Embers, Now < EndsAt ? 1.f : 0.f, DeltaTime, 1.f / 3.f);
	const float Catch = FMath::SmoothStep(0.f, 1.f, Clock / 4.f) * Embers;
	for (int32 I = 0; I < Flames.Num(); I++)
	{
		const float F = 0.82f + 0.18f * FMath::Sin(Clock * (7.f + I * 2.3f) + I) * FMath::Sin(Clock * (3.1f + I) + I * 2.f);
		const float Wide = (0.9f + 0.1f * F) * (0.4f + 0.6f * Catch);
		Flames[I]->SetRelativeScale3D(FVector(Wide, Wide, FMath::Max(0.01f, F * (0.25f + 0.75f * Life) * Catch)));
	}
	const float Flick = 0.75f + 0.25f * FMath::Sin(Clock * 11.f) * FMath::Sin(Clock * 4.3f);
	// a street lamp's pool where the people stand round it, the flames orange however far the night's exposure opens
	// (5000 cd and an emissive of 22 burnt the frame out white round the fire: LyudFireLight.h)
	Light->SetIntensity(LyudFireLight::BonfireCandelas * Flick * FMath::Max(Life, 0.15f * Embers) * Catch);
	if (!bSkyLooked)
	{
		bSkyLooked = true;
		TActorIterator<ALyudSky> SkyIt(GetWorld());
		Sky = SkyIt ? *SkyIt : nullptr;
	}
	const float OpenEV = Sky.IsValid() ? Sky->GetExposureOpenEV() : 0.f;
	FlameMat->SetScalarParameterValue(TEXT("Intensity"),
		LyudFireLight::EmissiveFor(LyudFireLight::BonfireFlameEmissive, OpenEV) * (0.8f + 0.2f * Flick));
	// the crackle follows the volume sliders and the fire: rising as it catches, quieter as it dies down, out with it
	CrackleLevel = LyudFestVolume(this);
	if (const float CrackleNow = CrackleLevel * (0.4f + 0.6f * Life) * FMath::Max(Catch, 0.05f); CrackleLoop && !FMath::IsNearlyEqual(CrackleNow, CrackleSet, 0.005f))
	{
		CrackleSet = CrackleNow;
		CrackleLoop->SetVolumeMultiplier(CrackleNow);
	}
	// the doll goes up in a third of the burn: it burns down into the fire over some seconds (it vanished in one frame)
	if (Effigy && (EffigyBurn > 0.f || Now - StartsAt > (EndsAt - StartsAt) * 0.33))
	{
		EffigyBurn += DeltaTime / 8.f;
		if (EffigyBurn >= 1.f)
		{
			Effigy->SetVisibility(false);
			Effigy = nullptr;
		}
		else
		{
			const float Down = FMath::SmoothStep(0.f, 1.f, EffigyBurn);
			Effigy->SetRelativeScale3D(FVector(1.f - 0.3f * Down, 1.f - 0.3f * Down, FMath::Max(0.02f, 1.f - Down)));
		}
	}
	if (Now >= EndsAt && Embers <= 0.f)
	{
		Destroy();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// shooting stars

ALyudMeteors::ALyudMeteors()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ALyudMeteors::Rand()
{
	return LyudFestParts::Rand01(Rng);
}

void ALyudMeteors::Setup(double InEndsAt)
{
	EndsAt = InEndsAt;
	Rng = (uint32)InEndsAt | 1u;
	// a thin streak 1 m long along X, scaled to its length; bright at the head
	FLyudMeshKit K;
	K.Rod(TEXT("glow"), FVector::ZeroVector, FVector(100.f, 0.f, 0.f), 1.f, 4, false, false);
	TArray<FName> Slots;
	UStaticMesh* Mesh = K.Build(this, TEXT("Meteor"), Slots);
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	Glow = UMaterialInstanceDynamic::Create(G, this);
	Glow->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.92f, 1.f));
	Streak = NewObject<UStaticMeshComponent>(this);
	Streak->SetStaticMesh(Mesh);
	Lightweight(Streak);
	Streak->SetMaterial(0, Glow);
	Streak->SetupAttachment(RootComponent);
	Streak->SetVisibility(false);
	Streak->RegisterComponent();
}

void ALyudMeteors::Configure(double InEndsAt, const FVector& InRadiant, float InMeanGap)
{
	EndsAt = InEndsAt;
	if (!InRadiant.IsNearlyZero())
	{
		Radiant = InRadiant.GetSafeNormal();
	}
	MeanGap = FMath::Max(2.f, InMeanGap);
	Next = FMath::Min(Next, MeanGap);
}

void ALyudMeteors::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	FVector Cam = FVector::ZeroVector;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	}
	const bool bOn = CalSeconds(GetWorld()) < EndsAt;
	if (T < 0.f)
	{
		Next -= DeltaTime;
		if (!bOn)
		{
			Destroy();
			return;
		}
		if (Next > 0.f)
		{
			return;
		}
		// the radiant is in the north-east; they streak away from it, 30-70 degrees up, 3 km off
		const float Az = FMath::DegreesToRadians(Rand() * 360.f), El = FMath::DegreesToRadians(30.f + Rand() * 40.f);
		const FVector Sky(FMath::Cos(Az) * FMath::Cos(El), FMath::Sin(Az) * FMath::Cos(El), FMath::Sin(El));
		From = Cam + Sky * 300000.f;
		Dir = (Sky - Radiant * FVector::DotProduct(Sky, Radiant)).GetSafeNormal();
		Dir = (Dir - Sky * FVector::DotProduct(Dir, Sky)).GetSafeNormal();
		if (Dir.IsNearlyZero()) Dir = FVector::CrossProduct(Sky, FVector::UpVector).GetSafeNormal();
		Life = 0.5f + Rand() * 0.8f;
		Length = 18000.f + Rand() * 30000.f;
		T = 0.f;
		// the gaps between meteors are random (exponential about the mean, never under 2 s)
		Next = FMath::Max(2.f, -MeanGap * FMath::Loge(FMath::Max(1e-3f, Rand())));
		Fallen++;
	}
	T += DeltaTime;
	const float U = T / Life;
	if (U >= 1.f)
	{
		T = -1.f;
		Streak->SetVisibility(false);
		return;
	}
	// the head runs ahead, the tail follows and the streak flares and fades
	const FVector Head = From + Dir * Length * U, Tail = From + Dir * Length * FMath::Max(0.f, U - 0.35f);
	Streak->SetWorldLocation(Tail);
	Streak->SetWorldRotation(Dir.Rotation());
	Streak->SetWorldScale3D(FVector(FMath::Max(1.f, FVector::Dist(Head, Tail)) / 100.f, 60.f, 60.f));
	Glow->SetScalarParameterValue(TEXT("Intensity"), 40.f * FMath::Sin(U * PI));
	Streak->SetVisibility(true);
}

// ---------------------------------------------------------------------------------------------------------------------
// firecrackers

ALyudFirecrackers::ALyudFirecrackers()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ALyudFirecrackers::Rand()
{
	return LyudFestParts::Rand01(Rng);
}

void ALyudFirecrackers::Setup(const FVector& At, const FVector& Facing, double InEndsAt)
{
	Base = At;
	Side = FVector::CrossProduct(FVector::UpVector, Facing.GetSafeNormal2D());
	EndsAt = InEndsAt;
	Rng = FestivalHash(At.ToString()) ^ 0x2545F491u;
	// two poles with long strings of red crackers hanging off a crossbar (static, solid), and a pool of sparks (moving)
	FLyudMeshKit K, S;
	for (const float Y : { -180.f, 180.f })
	{
		const FVector P = At + Side * Y;
		K.Rod(TEXT("pole"), P - FVector(0.f, 0.f, 30.f), P + FVector(0.f, 0.f, 420.f), 5.f, 8, true, false);
	}
	K.Rod(TEXT("pole"), At - Side * 190.f + FVector(0.f, 0.f, 410.f), At + Side * 190.f + FVector(0.f, 0.f, 410.f), 3.f, 6, true, true);
	for (int32 I = 0; I < 5; I++)
	{
		const FVector Top = At + Side * (-120.f + I * 60.f) + FVector(0.f, 0.f, 405.f);
		for (int32 J = 0; J < 34; J++)
		{
			const FVector C = Top - FVector(0.f, 0.f, 12.f + J * 10.f);
			const FVector Out = FRotator(0.f, J * 67.f, 0.f).Vector() * 4.f;
			K.Rod(TEXT("cracker"), C + Out - FVector(0.f, 0.f, 3.f), C + Out * 2.6f + FVector(0.f, 0.f, 2.f), 1.4f, 4, true, false);
		}
		K.Rod(TEXT("rope"), Top, Top - FVector(0.f, 0.f, 350.f), 0.5f, 3, false, false);
	}
	for (int32 I = 0; I < 6; I++)
	{
		const FVector D = FRotator(I * 30.f, I * 60.f, 0.f).Vector();
		S.Rod(TEXT("glow"), -D * 18.f, D * 18.f, 1.6f, 3, false, false);
	}
	TArray<FName> Slots;
	UStaticMesh* PoleMesh = K.Build(this, TEXT("Firecrackers"), Slots);
	UStaticMeshComponent* PC = NewObject<UStaticMeshComponent>(this);
	PC->SetStaticMesh(PoleMesh);
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, FestivalPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, FestivalGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 I = 0; I < Slots.Num(); I++)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Paint, this);
		const bool bCracker = Slots[I] == TEXT("cracker"), bRope = Slots[I] == TEXT("rope");
		M->SetVectorParameterValue(TEXT("Color"), bCracker ? FLinearColor(0.75f, 0.04f, 0.03f) : (bRope ? FLinearColor(0.05f, 0.05f, 0.05f) : FLinearColor(0.18f, 0.19f, 0.2f)));
		M->SetScalarParameterValue(TEXT("Roughness"), bCracker ? 0.7f : 0.5f);
		M->SetScalarParameterValue(TEXT("Metallic"), bCracker || bRope ? 0.f : 0.6f);
		PC->SetMaterial(I, M);
	}
	PC->SetMobility(EComponentMobility::Movable);
	PC->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PC->SetCastShadow(false);
	PC->bAffectDistanceFieldLighting = false;
	PC->LightingChannels.bChannel1 = true;     // the outdoor sun and the sparks' flash
	// The two poles and their strings of crackers are a 4 m street thing: drawn to 200 m (80 m on Low, r.ViewDistanceScale
	// 0.4), as the town's other street props, instead of from anywhere on the map. The sparks below get 150 m: 36 cm
	// of glow is a pixel or two beyond that even at night.
	PC->SetCullDistance(20000.f);
	PC->SetupAttachment(RootComponent);
	PC->RegisterComponent();
	UStaticMesh* SparkMesh = S.Build(this, TEXT("FirecrackerSpark"), Slots);
	UMaterialInstanceDynamic* SG = UMaterialInstanceDynamic::Create(G, this);
	SG->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.8f, 0.45f));
	SG->SetScalarParameterValue(TEXT("Intensity"), 40.f);
	for (int32 I = 0; I < 14; I++)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(SparkMesh);
		Lightweight(C);
		C->SetMaterial(0, SG);
		C->SetCullDistance(15000.f);
		C->SetupAttachment(RootComponent);
		C->SetRelativeScale3D(FVector(0.001f));     // visible always, out of sight by scale till it pops
		C->RegisterComponent();
		Sparks.Add(C);
		Pops.AddDefaulted();
	}
	Light = MakeLight(this, RootComponent, FLinearColor(1.f, 0.7f, 0.4f), 2500.f);
	Light->SetWorldLocation(At + FVector(0.f, 0.f, 200.f));
	Att = MakeAttenuation(this, 1500.f, 25000.f);
	for (int32 I = 1; I <= 2; I++)
	{
		const FString Path = FString::Printf(TEXT("/Game/Audio/Festival/S_firecrackers_%02d.S_firecrackers_%02d"), I, I);
		if (USoundBase* Snd = LyudFestLoadSound(this, Path))
		{
			Sounds.Add(Snd);
		}
	}
}

void ALyudFirecrackers::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const bool bOn = CalSeconds(GetWorld()) < EndsAt;
	// they go off in bursts of a few seconds with short pauses (a string burnt, the next one lit)
	Burn -= DeltaTime;
	if (bOn && Burn < -1.5f - Rand() * 2.f)
	{
		Burn = 3.f + Rand() * 4.f;
		if (Sounds.Num() > 0)
		{
			USoundBase* Snd = Sounds[FMath::Min((int32)(Rand() * Sounds.Num()), Sounds.Num() - 1)];
			UGameplayStatics::PlaySoundAtLocation(this, Snd, Base + FVector(0.f, 0.f, 150.f), LyudFestVolume(this), 0.9f + Rand() * 0.2f, 0.f, Att);
		}
	}
	float Flash = 0.f;
	Next -= DeltaTime;
	if (bOn && Burn > 0.f && Next <= 0.f)
	{
		Next = 0.02f + Rand() * 0.06f;
		for (int32 I = 0; I < Pops.Num(); I++)
		{
			if (Pops[I].T < 0.f)
			{
				Pops[I].T = 0.f;
				Pops[I].Life = 0.05f + Rand() * 0.08f;
				// up the strings, or jumping on the ground below them
				const bool bGround = Rand() < 0.4f;
				const FVector P = Base + Side * (-120.f + (int32)(Rand() * 5.f) * 60.f) + FVector(0.f, 0.f, bGround ? 8.f + Rand() * 30.f : 60.f + Rand() * 330.f)
					+ (bGround ? FVector(Rand() - 0.5f, Rand() - 0.5f, 0.f) * 240.f : FVector::ZeroVector);
				Sparks[I]->SetWorldLocationAndRotation(P, FRotator(Rand() * 360.f, Rand() * 360.f, 0.f));
				Sparks[I]->SetWorldScale3D(FVector(0.6f + Rand() * 0.8f));
				break;
			}
		}
	}
	int32 Alive = 0;
	for (int32 I = 0; I < Pops.Num(); I++)
	{
		if (Pops[I].T < 0.f)
		{
			continue;
		}
		Pops[I].T += DeltaTime;
		if (Pops[I].T > Pops[I].Life)
		{
			Pops[I].T = -1.f;
			Sparks[I]->SetWorldScale3D(FVector(0.001f));     // out of sight without a render-state rebuild
			continue;
		}
		Alive++;
		Flash = FMath::Max(Flash, 1.f - Pops[I].T / Pops[I].Life);
	}
	Light->SetIntensity(Flash * 9000.f);
	if (!bOn && Alive == 0)
	{
		Destroy();
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Holi's colours

ALyudColorPowder::ALyudColorPowder()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

float ALyudColorPowder::Rand()
{
	return LyudFestParts::Rand01(Rng);
}

void ALyudColorPowder::Setup(const FVector& At, float InRadius, double InEndsAt)
{
	Center = At;
	Radius = InRadius;
	EndsAt = InEndsAt;
	Rng = FestivalHash(At.ToString()) ^ 0x68E31DA4u;
	// a lumpy cloud: three overlapping balls
	FLyudMeshKit K;
	Ball(K, TEXT("powder"), FVector(0.f, 0.f, 50.f), 50.f, 80.f, 10);
	Ball(K, TEXT("powder"), FVector(28.f, 12.f, 40.f), 36.f, 56.f, 8);
	Ball(K, TEXT("powder"), FVector(-22.f, -20.f, 62.f), 34.f, 50.f, 8);
	TArray<FName> Slots;
	Mesh = K.Build(this, TEXT("ColorPowder"), Slots);
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, FestivalPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	for (int32 I = 0; I < 28; I++)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		Lightweight(C);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Paint, this);
		M->SetScalarParameterValue(TEXT("Roughness"), 1.f);
		M->SetScalarParameterValue(TEXT("Metallic"), 0.f);
		C->SetMaterial(0, M);
		// A puff of powder is a metre or two of colour over the crowd: drawn to 150 m (60 m on Low), not across the map.
		C->SetCullDistance(15000.f);
		C->SetupAttachment(RootComponent);
		C->SetVisibility(false);
		C->RegisterComponent();
		Comps.Add(C);
		Mats.Add(M);
		Puffs.AddDefaulted();
	}
}

void ALyudColorPowder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	static const FLinearColor Colors[] = {
		FLinearColor(0.95f, 0.1f, 0.45f), FLinearColor(1.f, 0.75f, 0.05f), FLinearColor(0.1f, 0.75f, 0.2f),
		FLinearColor(0.15f, 0.35f, 0.95f), FLinearColor(0.6f, 0.1f, 0.85f), FLinearColor(1.f, 0.4f, 0.05f),
	};
	const bool bOn = CalSeconds(GetWorld()) < EndsAt;
	Next -= DeltaTime;
	if (bOn && Next <= 0.f)
	{
		Next = 0.25f + Rand() * 0.7f;
		for (int32 I = 0; I < Puffs.Num(); I++)
		{
			if (Puffs[I].T < 0.f)
			{
				FPuff& P = Puffs[I];
				P.T = 0.f;
				P.Life = 2.f + Rand() * 1.5f;
				P.Size = 1.2f + Rand() * 1.6f;
				const float A = Rand() * 2.f * PI, D = FMath::Sqrt(Rand()) * Radius * 0.7f;
				P.P = Center + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, 120.f + Rand() * 80.f);
				P.Drift = FVector(Rand() - 0.5f, Rand() - 0.5f, 0.f) * 60.f + FVector(0.f, 0.f, 25.f);
				Mats[I]->SetVectorParameterValue(TEXT("Color"), Colors[FMath::Min((int32)(Rand() * 6.f), 5)]);
				Comps[I]->SetVisibility(true);
				break;
			}
		}
	}
	int32 Alive = 0;
	for (int32 I = 0; I < Puffs.Num(); I++)
	{
		FPuff& P = Puffs[I];
		if (P.T < 0.f)
		{
			continue;
		}
		P.T += DeltaTime;
		const float U = P.T / P.Life;
		if (U >= 1.f)
		{
			P.T = -1.f;
			Comps[I]->SetVisibility(false);
			continue;
		}
		Alive++;
		// thrown up fast, billowing out, then thinning away (it only shrinks: the paint is opaque)
		const float Grow = 1.f - FMath::Exp(-P.T / 0.25f);
		const float Scale = P.Size * Grow * (U < 0.6f ? 1.f : 1.f - (U - 0.6f) / 0.4f);
		P.P += P.Drift * DeltaTime;
		Comps[I]->SetWorldLocation(P.P);
		Comps[I]->SetWorldScale3D(FVector(FMath::Max(0.01f, Scale)));
	}
	if (!bOn && Alive == 0)
	{
		Destroy();
	}
}

#include "HeroBodyFeel.h"

#include "Components/SkeletalMeshComponent.h"
#include "City/LyudPublicSpaces.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroAnimInstance.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "EngineUtils.h"
#include "Festival/LyudFestival.h"
#include "LyudInventory.h"
#include "North/LyudCampfire.h"
#include "Sea/LyudSwim.h"
#include "Plants/GameCalendar.h"
#include "Sky/LyudSky.h"
#include "Sky/LyudSunGlare.h"
#include "Smoking/SmokingKit.h"
#include "Weather/LyudWeather.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHeroFeel(TEXT("lyud.Hero.Feel"), 1,
		TEXT("1: the hero's small bodily answers (the breath in the shoulders, the held hand's walk and swap dip; the cold breath, ")
		TEXT("a shiver after a cold swim, a hand on a railing, against the sun, to a fire). 0: off."));
	TAutoConsoleVariable<float> CVarHeroFeelAirC(TEXT("lyud.Hero.Feel.AirC"), -100.f,
		TEXT("The air's temperature the hero's body feels, C (-100: the weather's). E.g. -10 to see the breath's mist."));
	FAutoConsoleCommandWithWorld CmdHeroFeelWet(TEXT("lyud.Hero.Feel.Wet"), TEXT("The hero as if just out of the sea: wet, he shivers in cold air or wind."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UHeroBodyFeelSubsystem* Feel = UHeroBodyFeelSubsystem::Get(World))
			{
				Feel->SetWet(1.f);
			}
		}));
	/** How far beside him (from the capsule's middle, cm) and how high over his floor (cm) a handrail is taken. */
	constexpr float HeroRailNear = 28.f, HeroRailFar = 62.f, HeroRailLow = 80.f, HeroRailHigh = 125.f;
	constexpr float HeroRailScanEvery = 0.12f;
	TAutoConsoleVariable<int32> CVarHeroFeelDebug(TEXT("lyud.Hero.Feel.Debug"), 0, TEXT("1: the hero's body feel on screen (FEEL line)."));
}

UHeroBodyFeelSubsystem* UHeroBodyFeelSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UHeroBodyFeelSubsystem>() : nullptr;
}

bool UHeroBodyFeelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UHeroBodyFeelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHeroBodyFeelSubsystem, STATGROUP_Tickables);
}

void UHeroBodyFeelSubsystem::Deinitialize()
{
	LetGo();
	if (ALyudSmokeFx* Fx = Mist.Get())
	{
		Fx->Destroy();
	}
	Mist.Reset();
	Super::Deinitialize();
}

float UHeroBodyFeelSubsystem::MotionScale()
{
	// the camera's "Camera motion" setting (lyud.Camera.Motion, LyudMotion::CameraMotion on the camera's branch): looked up by
	// name, so this does not depend on that code being in; asked again every few seconds until it is registered
	if (!MotionVar)
	{
		MotionRetry -= 1.f;
		if (MotionRetry <= 0.f)
		{
			MotionRetry = 300.f;
			MotionVar = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Camera.Motion"), false);
		}
	}
	return MotionVar ? FMath::Clamp(MotionVar->GetFloat(), 0.f, 1.f) : 1.f;
}

void UHeroBodyFeelSubsystem::LookAtAir(UWorld* World)
{
	if (const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(World))
	{
		const FLyudWeatherState Air = Weather->GetState();
		AirC = Air.TempC;
		WindMs = Air.WindSpeed;
	}
	const float Forced = CVarHeroFeelAirC.GetValueOnGameThread();
	if (Forced > -99.f)
	{
		AirC = Forced;
	}
	if (!Sky.IsValid() && (SkyRetry -= 1.f) <= 0.f)
	{
		SkyRetry = 10.f;
		TActorIterator<ALyudSky> It(World);
		Sky = It ? *It : nullptr;
	}
	// under a roof (the sky's own roof trace), or no sky at all (a place of its own): no open air
	bOutdoors = Sky.IsValid() && Sky->IsPlayerOutdoors();
	// on Europa's ice (the sky's space view, ALyudEuropaSubsystem): no air at all, so no mist and nothing to shiver in; the
	// town's weather (read above) is not the air there
	bNoAir = Sky.IsValid() && Sky->IsSpaceView();
	if (bNoAir)
	{
		bOutdoors = false;
	}
}

void UHeroBodyFeelSubsystem::BreatheOut(AHeroCharacter* Hero, float Cold)
{
	ALyudSmokeFx* Fx = Mist.Get();
	if (!Fx)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Fx = GetWorld()->SpawnActor<ALyudSmokeFx>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Mist = Fx;
		if (!Fx)
		{
			return;
		}
	}
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Look = PC ? PC->GetControlRotation() : Hero->GetActorRotation();
	// out of the mouth, a little down from the look, carried along with him (he walks into it only as fast as it slows)
	const FVector Dir = FRotator(FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -60.f, 40.f) - 14.f, Look.Yaw, 0.f).Vector();
	const FVector Mouth = Hero->EyeLocation() + FRotator(0.f, Look.Yaw, 0.f).Vector() * 7.f - FVector(0.f, 0.f, 8.f);
	const FVector Carry = Hero->GetVelocity() * 0.7f;
	const int32 N = FMath::RoundToInt(FMath::Lerp(3.f, 7.f, Cold) * FMath::Lerp(1.f, 1.4f, Exertion));
	for (int32 I = 0; I < N; ++I)
	{
		const float K = (float)I / (float)FMath::Max(N - 1, 1);
		const FVector V = Dir * FMath::Lerp(60.f, 18.f, K) * FMath::Lerp(1.f, 1.3f, Exertion) + FMath::VRand() * 8.f + Carry;
		Fx->Emit(Mouth + Dir * (1.f + 2.f * K), V, FMath::Lerp(1.5f, 3.f, K), FMath::Lerp(16.f, 30.f, Cold) * FMath::Lerp(0.8f, 1.2f, K),
			FMath::Lerp(0.06f, 0.15f, Cold) * FMath::Lerp(1.f, 0.6f, K), FMath::Lerp(1.1f, 1.8f, Cold), 3.f);
	}
}

void UHeroBodyFeelSubsystem::ReadRails(UWorld* World)
{
	TActorIterator<ALyudPublicSpaces> It(World);
	ALyudPublicSpaces* Spaces = It ? *It : nullptr;
	if (!Spaces)
	{
		return;     // (looked for again in a while: the public spaces are built at play start; other places have none)
	}
	bRailsRead = true;
	Rails.Reset();
	TInlineComponentArray<UInstancedStaticMeshComponent*> Comps(Spaces);
	for (const UInstancedStaticMeshComponent* C : Comps)
	{
		// the kit's sets are named Props_<kind>_<variant> (ALyudPublicSpaces::Build)
		const FString Name = C ? C->GetName() : FString();
		const bool bPost = Name.StartsWith(TEXT("Props_railing_post"));
		if (!bPost && !Name.StartsWith(TEXT("Props_railing_")))
		{
			continue;
		}
		// CityKit: a railing is a 2 m run along X with its timber handrail's top 1.09 m up; a post's rail is 1.6 m long, 1.005 m up
		const float Half = bPost ? 80.f : 100.f;
		const float Top = bPost ? 100.5f : 109.f;
		for (int32 I = 0; I < C->GetInstanceCount(); ++I)
		{
			FTransform T;
			if (C->GetInstanceTransform(I, T, true))
			{
				FRail R;
				R.A = T.TransformPosition(FVector(-Half, 0.f, Top));
				R.B = T.TransformPosition(FVector(Half, 0.f, Top));
				Rails.Add(R);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("HeroBodyFeel: %d handrails"), Rails.Num());
}

bool UHeroBodyFeelSubsystem::FindRail(const AHeroCharacter* Hero, int32& OutIdx, float& OutSide) const
{
	const FVector P = Hero->GetActorLocation();
	const double Floor = P.Z - Hero->GetSimpleCollisionHalfHeight();
	const FVector Right = Hero->GetActorRightVector();
	float Best = HeroRailFar;
	OutIdx = INDEX_NONE;
	for (int32 I = 0; I < Rails.Num(); ++I)
	{
		const FRail& R = Rails[I];
		// a run is 2 m at most: with neither end within 3 m no point of it is within reach
		if (FVector::DistSquared2D(R.A, P) > 9e4 && FVector::DistSquared2D(R.B, P) > 9e4)
		{
			continue;
		}
		const FVector C = FMath::ClosestPointOnSegment(P, R.A, R.B);
		const double H = C.Z - Floor;
		const float D = (float)FVector::Dist2D(C, P);
		if (H < HeroRailLow || H > HeroRailHigh || D < HeroRailNear || D > Best)
		{
			continue;
		}
		Best = D;
		OutIdx = I;
		OutSide = FVector::DotProduct(C - P, Right) >= 0.0 ? 1.f : -1.f;
	}
	return OutIdx != INDEX_NONE;
}

bool UHeroBodyFeelSubsystem::HandOnRail(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bRightFree, bool bLeftFree, float Dt)
{
	if (!bRailsRead)
	{
		RailsRetry -= Dt;
		if (RailsRetry <= 0.f)
		{
			RailsRetry = 5.f;
			ReadRails(GetWorld());
		}
	}
	if (Rails.Num() == 0)
	{
		bRailOn = false;
		return false;
	}
	const FVector Vel = Hero->GetVelocity();
	const float Speed = (float)Vel.Size2D();
	RailScan -= Dt;
	if (RailScan <= 0.f)
	{
		RailScan = HeroRailScanEvery;
		bool bOk = false;
		int32 Idx = INDEX_NONE;
		float Side = 0.f;
		// not running (a hand trailing on a rail at a run reads wrong)
		if (Speed < 330.f && FindRail(Hero, Idx, Side))
		{
			if (bRailOn)
			{
				// on: from run to run along the same side, also when he stops beside it
				bOk = Side == RailSide;
			}
			else
			{
				// it starts only walking along the rail, not crossing past its end or stopping by it
				const FVector Along = (Rails[Idx].B - Rails[Idx].A).GetSafeNormal2D();
				bOk = Speed > 40.f && FMath::Abs(FVector::DotProduct(Along, Vel.GetSafeNormal2D())) > 0.7f;
			}
			if (bOk)
			{
				RailIdx = Idx;
				RailSide = Side;
			}
		}
		RailLost = bOk ? 0.f : RailLost + HeroRailScanEvery;
	}
	const bool bHandFree = RailSide > 0.f ? bRightFree : bLeftFree;
	if (!Rails.IsValidIndex(RailIdx) || RailLost > 0.2f || !bHandFree)
	{
		bRailOn = false;
		RailIdx = RailLost > 0.2f ? INDEX_NONE : RailIdx;
		return false;
	}
	// the hand a little ahead of him the way he walks (the arm reaches along the rail, not straight out), on the rail's top
	const FRail& R = Rails[RailIdx];
	const FVector P = Hero->GetActorLocation();
	const FVector AB = R.B - R.A;
	const double Len = FMath::Max(AB.Size(), 1.0);
	double T = FVector::DotProduct(P - R.A, AB) / (Len * Len);
	if (Speed > 30.f)
	{
		T += (FVector::DotProduct(Vel, AB) >= 0.0 ? 10.0 : -10.0) / Len;
	}
	const FVector OnRail = R.A + AB * FMath::Clamp(T, 0.0, 1.0);
	FVector Across = OnRail - P;
	Across.Z = 0.0;
	if (Across.Size() > HeroRailFar + 8.f)
	{
		bRailOn = false;
		return false;
	}
	Across = Across.GetSafeNormal(UE_SMALL_NUMBER, Hero->GetActorRightVector() * RailSide);
	// the palm on the top (its frame is inside the hand, 3 cm over the skin), the fingers over the far side, closing round it
	const FVector Palm = OnRail + FVector(0.0, 0.0, 3.0);
	const FVector Down(0.0, 0.0, -1.0);
	constexpr float RailCurl = 0.5f;
	if (RailSide > 0.f)
	{
		// (not over the feed bag: a rail he only walks by does not send the bag to the pocket and back)
		bRailOn = Reach->Touch(Palm, Across, Down, RailCurl, 0.3f, this, false);
		bUsedTouch |= bRailOn;
	}
	else
	{
		// the left hand's own hold, placed exactly in the look's frame (yaw only): the world point put into it every frame
		const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
		const FTransform Frame(FRotator(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f), Hero->EyeLocation());
		FHeroHoldPose H;
		H.Pos = Frame.InverseTransformPositionNoScale(Palm);
		H.FingerDir = Frame.InverseTransformVectorNoScale(Across);
		H.PalmNormal = Frame.InverseTransformVectorNoScale(Down);
		H.Curl = RailCurl;
		H.PitchFollow = 0.f;
		H.BlendTime = 0.3f;
		Reach->SetLeftHold(H, this);
		bUsedLeft = true;
		bRailOn = true;
	}
	return bRailOn;
}

bool UHeroBodyFeelSubsystem::ShadeEyes(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bLeftFree, float Dt)
{
	// squinting into the star a second or more (its stare: seconds in the middle of the view, falling when he looks away or
	// the eye adapts), or whited out by a sudden light
	const ULyudSunGlare* Glare = ULyudSunGlare::Get(Hero);
	const bool bDazzled = Glare && ((Glare->GetSunInEye() > 0.35f && Glare->GetStare() > 1.f) || Glare->GetFlash() > 0.3f);
	SunKeep = bDazzled ? 1.5f : FMath::Max(0.f, SunKeep - Dt);
	if (SunKeep <= 0.f || !bLeftFree)
	{
		return false;
	}
	// over the brow, ~21 degrees above the middle of the view, the fingers across to the right, the palm down over the eyes.
	// The hold's frame pitches with the look only up to 20 degrees: looking higher (a sun up in the sky) the hand is raised
	// by the rest, so it stays at the top of the view and never covers its middle
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const float LookPitch = PC ? (float)FRotator::NormalizeAxis(PC->GetControlRotation().Pitch) : 0.f;
	const FQuat Raise(FVector::YAxisVector, -FMath::DegreesToRadians(21.f + FMath::Max(LookPitch - 20.f, 0.f)));
	FHeroHoldPose H;
	H.Pos = Raise.RotateVector(FVector(22.f, 0.f, 0.f)) + FVector(0.f, 2.f, 0.f);
	H.FingerDir = Raise.RotateVector(FVector(0.1f, 1.f, 0.15f).GetSafeNormal());
	H.PalmNormal = Raise.RotateVector(FVector(-0.25f, 0.f, -1.f).GetSafeNormal());
	H.Curl = 0.12f;
	H.PitchFollow = 1.f;
	H.BlendTime = 0.35f;
	Reach->SetLeftHold(H, this);
	bUsedLeft = true;
	return true;
}

bool UHeroBodyFeelSubsystem::WarmHands(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bRightFree, bool bLeftFree, float Dt)
{
	const FVector P = Hero->GetActorLocation();
	FireScan -= Dt;
	if (FireScan <= 0.f)
	{
		// the nearest burning fire within a few metres (a handful of actors at most, twice a second)
		FireScan = 0.5f;
		bFire = false;
		double Best = FMath::Square(500.0);
		for (TActorIterator<ALyudCampfire> It(GetWorld()); It; ++It)
		{
			const double D = FVector::DistSquared2D(It->GetActorLocation(), P);
			if (It->IsLit() && It->GetBurn() > 0.5f && D < Best && FMath::Abs(It->GetActorLocation().Z - P.Z) < 250.0)
			{
				Best = D;
				FireAt = It->GetActorLocation();
				// a campsite's ring of stones: close in
				FireNear = 70.f;
				FireFar = 300.f;
				bFire = true;
			}
		}
		for (TActorIterator<ALyudBonfire> It(GetWorld()); It; ++It)
		{
			const double D = FVector::DistSquared2D(It->GetActorLocation(), P);
			if (D < Best && FMath::Abs(It->GetActorLocation().Z - P.Z) < 300.0)
			{
				Best = D;
				FireAt = It->GetActorLocation();
				// a beach bonfire is big and hot: further off
				FireNear = 140.f;
				FireFar = 500.f;
				bFire = true;
			}
		}
	}
	const float Dist = bFire ? (float)FVector::Dist2D(FireAt, P) : 1e9f;
	FireDist = bFire ? Dist : 0.f;
	bByFire = bFire && Dist < FireFar;
	const float Speed = (float)Hero->GetVelocity().Size2D();
	StillFor = Speed < 12.f ? StillFor + Dt : 0.f;
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FVector Look = FRotator(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f).Vector();
	const bool bFacing = FVector::DotProduct((FireAt - P).GetSafeNormal2D(), Look) > 0.64f;     // within ~50 degrees
	// it starts after a moment standing still at it, and ends with a step away or a turn from it
	const bool bWant = bByFire && Dist > FireNear && bFacing && bRightFree && bLeftFree && (bWarmOn ? Speed < 45.f : StillFor > 1.2f);
	bWarmOn = bWant;
	if (!bWant)
	{
		return false;
	}
	// both palms out to the fire, a little apart, forward and down toward the flames, the fingers loose and up
	FHeroHoldPose R;
	R.Pos = FVector(40.f, 13.f, -52.f);
	R.PalmNormal = FVector(0.85f, 0.f, -0.5f).GetSafeNormal();
	R.FingerDir = FVector(0.5f, -0.12f, 0.85f).GetSafeNormal();
	R.Curl = 0.12f;
	R.PitchFollow = 0.f;
	R.BlendTime = 0.9f;
	Reach->SetHold(R, this, EHeroHoldPriority::Carry);
	FHeroHoldPose L = R;
	L.Pos.Y = -R.Pos.Y;
	L.FingerDir.Y = -R.FingerDir.Y;
	Reach->SetLeftHold(L, this);
	bUsedHold = true;
	bUsedLeft = true;
	return true;
}

void UHeroBodyFeelSubsystem::ReleaseUnused(UHeroReachComponent* Reach)
{
	if (Reach)
	{
		// (a touch lapses by itself within its 0.3 s once it is not renewed; cleared now it may be set again for that long)
		if (bTouchMine && !bUsedTouch)
		{
			Reach->ClearOverrideHold(this);
		}
		if (bLeftMine && !bUsedLeft)
		{
			Reach->ClearLeftHold(this);
		}
		if (bHoldMine && !bUsedHold)
		{
			Reach->ClearHold(this);
		}
	}
	bTouchMine = bUsedTouch;
	bLeftMine = bUsedLeft;
	bHoldMine = bUsedHold;
	bUsedTouch = bUsedLeft = bUsedHold = false;
}

void UHeroBodyFeelSubsystem::LetGo()
{
	bUsedTouch = bUsedLeft = bUsedHold = false;
	ReleaseUnused(ReachFor.Get());
	bRailOn = false;
	RailIdx = INDEX_NONE;
	ReachFor.Reset();
	bBreathingOut = false;
	if (UHeroAnimInstance* Anim = HeroFor.IsValid() && HeroFor->GetMesh() ? Cast<UHeroAnimInstance>(HeroFor->GetMesh()->GetAnimInstance()) : nullptr)
	{
		Anim->Feel = FHeroBodyFeel();
	}
	HeroFor.Reset();
}

void UHeroBodyFeelSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	if (!Hero || CVarHeroFeel.GetValueOnGameThread() == 0)
	{
		if (HeroFor.IsValid())
		{
			LetGo();
		}
		return;
	}
	if (Hero != HeroFor.Get())
	{
		LetGo();
		HeroFor = Hero;
	}
	UHeroAnimInstance* Anim = Hero->GetMesh() ? Cast<UHeroAnimInstance>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Anim || !Reach)
	{
		return;
	}
	ReachFor = Reach;
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
	// (wrapped at the slow breath swing's own period, so hours of play never cost the float its seconds)
	Clock = FMath::Fmod(Clock + Dt, UE_TWO_PI / 0.13f);
	const float Speed = (float)Hero->GetVelocity().Size2D();

	// out of breath after walking (a little) and running (a lot), as the residents are (LyudBodyAnim)
	Exertion = FMath::Clamp(Exertion + Dt * (Speed > 400.f ? 0.06f : Speed > 60.f ? 0.006f : -0.03f), 0.f, 1.f);
	const float Period = FMath::Lerp(4.2f + 0.5f * FMath::Sin(Clock * 0.13f), 2.f, Exertion);
	BreathPhase = FMath::Fmod(BreathPhase + Dt / Period, 1.f);
	// in quicker than out
	const float Ph = BreathPhase < 0.4f ? BreathPhase / 0.4f * 0.5f : 0.5f + (BreathPhase - 0.4f) / 0.6f * 0.5f;

	// one held thing swapped straight for another
	const ULyudInventory* Inv = ULyudInventory::Get(World);
	const int32 Swaps = Inv ? Inv->HandSwaps() : 0;
	if (SwapsSeen >= 0 && Swaps != SwapsSeen)
	{
		SinceSwap = 0.f;
	}
	SwapsSeen = Swaps;
	SinceSwap = FMath::Min(SinceSwap + Dt, 100.f);

	// the air, once a second; the breath's mist in the cold, at the start of each breath out (not under water, not indoors)
	AirClock -= Dt;
	if (AirClock <= 0.f)
	{
		AirClock = 1.f;
		LookAtAir(World);
	}
	const ULyudSwimComponent* Swim = Hero->GetSwim();
	const bool bSwimming = Swim && Swim->IsSwimming();
	ColdNow = bOutdoors && !bSwimming ? 1.f - FMath::SmoothStep(-6.f, 7.f, AirC) : 0.f;
	const bool bOut = BreathPhase >= 0.4f;
	// (not from a hidden body: lying down with the view on the lie's camera, the club chair's cutscene; the mist came out of
	// the pillow or the empty chair in front of that view)
	if (bOut && !bBreathingOut && ColdNow > 0.03f && !Hero->IsHidden())
	{
		BreatheOut(Hero, ColdNow);
	}
	bBreathingOut = bOut;

	// wet from the sea, drying; shivering while wet in cold air or wind (an easing amount: it comes and goes over a second).
	// It dries by the town's clock as well as the frame's: a sleep or an act's hours jump the clock in a few real seconds,
	// and he woke from a night's sleep still wet and shivering
	const double ClockNow = double(UGameCalendar::NowIn(World).GetTicks()) / double(ETimespan::TicksPerSecond);
	const double ClockStep = WetClock >= 0.0 ? ClockNow - WetClock : 0.0;
	WetClock = ClockNow;
	if (bSwimming)
	{
		Wet = 1.f;
	}
	else
	{
		const float DryPerSecond = (bOutdoors ? 1.f : 3.f) * (AirC > 20.f ? 2.f : 1.f) * (bByFire ? 3.f : 1.f) / 120.f;
		const float DrySeconds = FMath::Max(Dt, float(FMath::Clamp(ClockStep, 0.0, 4.0 * 3600.0)));
		Wet = FMath::Max(0.f, Wet - DrySeconds * DryPerSecond);
	}
	const float Chill = FMath::Clamp((18.f - AirC) / 12.f + FMath::Max(WindMs - 4.f, 0.f) / 10.f, 0.f, 1.f) * (bOutdoors ? 1.f : 0.3f);
	const float WantShiver = bSwimming || bByFire || bNoAir ? 0.f : FMath::Clamp(Wet * 1.4f, 0.f, 1.f) * Chill;
	ShiverNow = FMath::FInterpTo(ShiverNow, WantShiver, Dt, 1.5f);

	// the hands' answers, one at a time: only a free hand (nothing in it, no reach, no other owner's hold or override, not on the
	// bars, a rung, a seat or in the water)
	// (nor under a screen: a kiosk's trade opened with the hand left on the promenade's rail kept it there, and the hand that
	// pays over the counter as the screen shuts, CounterService's touch, was refused; the rail is taken again only walking)
	const ULyudInventoryUI* PromptUI = ULyudInventoryUI::Get(World);
	const bool bTaken = Hero->IsHandTaken() || Hero->IsSeated() || Reach->IsBusy() || (PromptUI && PromptUI->IsOpen());
	const bool bOthersHold = Reach->HoldTakenByOther(this) || (Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this));
	// the right hand is left to whatever may want it next: only once it has been free a moment (a bird called from the diary
	// takes the hand the frame the book is down; set here first, this hold made the call give up at once)
	const bool bRightOpen = !bTaken && !bOthersHold && (!Inv || Inv->EquippedItem().IsNone());
	RightFreeFor = bRightOpen ? FMath::Min(RightFreeFor + Dt, 1.f) : 0.f;
	const bool bRightFree = bRightOpen && RightFreeFor > 0.4f;
	// and not on a railing while another line has the prompt slot (a cat to pet, a door): the rail's touch is an override
	// renewed every frame, which AnimalFriends' StartHand (and others) refuse to take the hand from, and it never let go
	const bool bPromptUp = PromptUI && PromptUI->GetPromptOwner();
	const bool bLeftFree = !bTaken && !bOthersHold && (bLeftMine || Reach->LeftHoldWeight() <= 0.f);
	if (!WarmHands(Hero, Reach, bRightFree, bLeftFree, Dt))
	{
		HandOnRail(Hero, Reach, bRightFree && !bPromptUp, bLeftFree, Dt);
	}
	ShadeEyes(Hero, Reach, bLeftFree && !bUsedLeft, Dt);
	ReleaseUnused(Reach);

	FHeroBodyFeel& Feel = Anim->Feel;
	Feel.Breath = 0.5f - 0.5f * FMath::Cos(Ph * 2.f * PI);
	Feel.BreathDepth = 1.f + 1.6f * Exertion;
	Feel.Motion = MotionScale();
	Feel.bOrdinaryHold = Reach->IsHolding() && !Reach->HasOverrideHold() && !Reach->IsBusy();
	Feel.SwitchAge = SinceSwap;
	Feel.Shiver = ShiverNow;

	if (CVarHeroFeelDebug.GetValueOnGameThread() != 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(int32(0x4645454C), 0.f, FColor(180, 220, 255), GetDebugLine());
	}
}

FString UHeroBodyFeelSubsystem::GetDebugLine() const
{
	return FString::Printf(TEXT("FEEL breath %.2f (x%.2f) swap %.1fs | air %.1fC wind %.1f outdoors %d cold %.2f | wet %.2f shiver %.2f | rails %d on %d side %+.0f | sun %.1f | fire %d %.0fcm warm %d"),
		BreathPhase, 1.f + 1.6f * Exertion, SinceSwap, AirC, WindMs, bOutdoors ? 1 : 0, ColdNow, Wet, ShiverNow, Rails.Num(), bRailOn ? 1 : 0, RailSide, SunKeep, bFire ? 1 : 0, FireDist, bWarmOn ? 1 : 0);
}

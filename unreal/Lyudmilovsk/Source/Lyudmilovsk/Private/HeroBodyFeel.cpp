#include "HeroBodyFeel.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroAnimInstance.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "EngineUtils.h"
#include "LyudInventory.h"
#include "Sea/LyudSwim.h"
#include "Sky/LyudSky.h"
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

void UHeroBodyFeelSubsystem::LetGo()
{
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
	Clock += Dt;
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
	if (bOut && !bBreathingOut && ColdNow > 0.03f)
	{
		BreatheOut(Hero, ColdNow);
	}
	bBreathingOut = bOut;

	// wet from the sea, drying; shivering while wet in cold air or wind (an easing amount: it comes and goes over a second)
	if (bSwimming)
	{
		Wet = 1.f;
	}
	else
	{
		const float DryPerSecond = (bOutdoors ? 1.f : 3.f) * (AirC > 20.f ? 2.f : 1.f) * (bByFire ? 3.f : 1.f) / 120.f;
		Wet = FMath::Max(0.f, Wet - Dt * DryPerSecond);
	}
	const float Chill = FMath::Clamp((18.f - AirC) / 12.f + FMath::Max(WindMs - 4.f, 0.f) / 10.f, 0.f, 1.f) * (bOutdoors ? 1.f : 0.3f);
	const float WantShiver = bSwimming || bByFire ? 0.f : FMath::Clamp(Wet * 1.4f, 0.f, 1.f) * Chill;
	ShiverNow = FMath::FInterpTo(ShiverNow, WantShiver, Dt, 1.5f);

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
	return FString::Printf(TEXT("FEEL breath %.2f (x%.2f) swap %.1fs | air %.1fC wind %.1f outdoors %d cold %.2f | wet %.2f shiver %.2f"),
		BreathPhase, 1.f + 1.6f * Exertion, SinceSwap, AirC, WindMs, bOutdoors ? 1 : 0, ColdNow, Wet, ShiverNow);
}

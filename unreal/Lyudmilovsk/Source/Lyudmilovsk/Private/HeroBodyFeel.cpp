#include "HeroBodyFeel.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroAnimInstance.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHeroFeel(TEXT("lyud.Hero.Feel"), 1,
		TEXT("1: the hero's small bodily answers (the breath in the shoulders, the held hand's walk and swap dip; the cold breath, ")
		TEXT("a shiver after a cold swim, a hand on a railing, against the sun, to a fire). 0: off."));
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

void UHeroBodyFeelSubsystem::LetGo()
{
	ReachFor.Reset();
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

	FHeroBodyFeel& Feel = Anim->Feel;
	Feel.Breath = 0.5f - 0.5f * FMath::Cos(Ph * 2.f * PI);
	Feel.BreathDepth = 1.f + 1.6f * Exertion;
	Feel.Motion = MotionScale();
	Feel.bOrdinaryHold = Reach->IsHolding() && !Reach->HasOverrideHold() && !Reach->IsBusy();
	Feel.SwitchAge = SinceSwap;

	if (CVarHeroFeelDebug.GetValueOnGameThread() != 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(int32(0x4645454C), 0.f, FColor(180, 220, 255), GetDebugLine());
	}
}

FString UHeroBodyFeelSubsystem::GetDebugLine() const
{
	return FString::Printf(TEXT("FEEL breath %.2f (x%.2f) swap %.1fs"), BreathPhase, 1.f + 1.6f * Exertion, SinceSwap);
}

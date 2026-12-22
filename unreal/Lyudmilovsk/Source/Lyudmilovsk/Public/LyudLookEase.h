#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LyudMath.h"

/**
 * The view turned to a seat's or a spot's look over a moment, not snapped there: Start where SetControlRotation was called
 * at once, then Tick it every frame from a tick that runs then anyway (the seat's own). It eases the control rotation from
 * where it was to To (the shorter way round in yaw, roll kept at 0) and stops by itself when it gets there; nothing is
 * allocated and nothing ticks after. Mouse look during those few tenths of a second is overruled, as the snap did.
 */
struct FLyudLookEase
{
	void Start(APlayerController* InPC, const FRotator& InTo, float InSeconds = 0.45f)
	{
		if (!InPC)
		{
			return;
		}
		PC = InPC;
		From = InPC->GetControlRotation().GetNormalized();
		To = InTo.GetNormalized();
		Seconds = FMath::Max(InSeconds, 0.05f);
		Alpha = 0.f;
	}

	bool IsRunning() const { return Alpha >= 0.f; }

	void Stop()
	{
		Alpha = -1.f;
		PC.Reset();
	}

	void Tick(float DeltaTime)
	{
		APlayerController* Ctl = PC.Get();
		if (Alpha < 0.f || !Ctl)
		{
			Alpha = -1.f;
			return;
		}
		Alpha = FMath::Min(1.f, Alpha + DeltaTime / Seconds);
		const double K = LyudMath::Ease(Alpha);
		const FRotator Delta = (To - From).GetNormalized();
		Ctl->SetControlRotation(FRotator(From.Pitch + Delta.Pitch * K, From.Yaw + Delta.Yaw * K, 0.0));
		if (Alpha >= 1.f)
		{
			Stop();
		}
	}

private:
	TWeakObjectPtr<APlayerController> PC;
	FRotator From = FRotator::ZeroRotator;
	FRotator To = FRotator::ZeroRotator;
	float Seconds = 0.45f;
	/** 0..1 along the turn; below 0 when not turning. */
	float Alpha = -1.f;
};

#pragma once

#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "Widgets/SCompoundWidget.h"

/**
 * Brings its content in: render opacity 0 -> 1 and a short rise from Offset to rest, eased out (cubic), over Duration.
 * Cheap and invalidation-friendly: an active timer runs only while the fade does (none at rest), and nothing is laid
 * out again (render opacity and a render transform only). Restart() plays it again (a page change, a new line).
 */
class SLyudFade : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudFade)
		: _Duration(0.18f)
		, _Offset(FVector2f(0.f, 10.f))
		, _PlayOnConstruct(true)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(float, Duration)
		/** Where the content starts from, in Slate units (it moves from there to its place). */
		SLATE_ARGUMENT(FVector2f, Offset)
		SLATE_ARGUMENT(bool, PlayOnConstruct)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		FadeTime = FMath::Max(0.01f, InArgs._Duration);
		FadeOffset = InArgs._Offset;
		ChildSlot[InArgs._Content.Widget];
		if (InArgs._PlayOnConstruct)
		{
			Restart();
		}
	}

	/** Plays the fade from the start. */
	void Restart()
	{
		FadeStart = -1.0;
		Apply(0.f);
		if (!FadeTimer.IsValid())
		{
			FadeTimer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SLyudFade::StepFade));
		}
	}

	/** Shows the content at rest at once (no fade). */
	void Settle()
	{
		if (TSharedPtr<FActiveTimerHandle> Timer = FadeTimer.Pin())
		{
			UnRegisterActiveTimer(Timer.ToSharedRef());
		}
		FadeTimer.Reset();
		Apply(1.f);
	}

private:
	EActiveTimerReturnType StepFade(double InCurrentTime, float)
	{
		if (FadeStart < 0.0)
		{
			FadeStart = InCurrentTime;
		}
		const float T = FMath::Clamp(static_cast<float>((InCurrentTime - FadeStart) / FadeTime), 0.f, 1.f);
		Apply(1.f - FMath::Pow(1.f - T, 3.f));
		if (T >= 1.f)
		{
			FadeTimer.Reset();
			return EActiveTimerReturnType::Stop;
		}
		return EActiveTimerReturnType::Continue;
	}

	void Apply(float Amount)
	{
		SetRenderOpacity(Amount);
		const FVector2f Shift = FadeOffset * (1.f - Amount);
		if (Shift.IsNearlyZero())
		{
			SetRenderTransform(TOptional<FSlateRenderTransform>());
		}
		else
		{
			SetRenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(Shift)));
		}
	}

	TWeakPtr<FActiveTimerHandle> FadeTimer;
	double FadeStart = -1.0;
	float FadeTime = 0.18f;
	FVector2f FadeOffset = FVector2f(0.f, 10.f);
};

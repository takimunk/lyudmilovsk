#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Types/SlateEnums.h"
#include "Widgets/SCompoundWidget.h"

/** The screens' shared timing (docs/audits/screens_1223.md): a page comes in over In and rises Rise units to its place, and
 *  goes out over Out (quicker: it is the player's own key) sinking Sink units. The diary's own fades with the book match. */
namespace LyudFadeTime
{
	inline constexpr float In = 0.18f;
	inline constexpr float Out = 0.14f;
	inline constexpr float Rise = 12.f;
	inline constexpr float Sink = 8.f;
}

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

	/**
	 * Takes a screen away without a pop: from now on it lets every click and key through (hit-test invisible), its opacity
	 * goes from where it is to 0 over Duration (eased in) while it sinks by Drop, then OnGone runs on the next frame, outside
	 * the paint (the caller takes it out of the viewport there). The screen's owner forgets it at once, so nothing waits for
	 * the fade: a key the next frame reaches the game, a new screen may open over this one. Holds the widget only weakly: if
	 * it is taken away first (a level change empties the viewport) the timer dies with it and OnGone does not run. One active
	 * timer and one small allocation a close, no layout.
	 */
	static void FadeAway(const TSharedRef<SWidget>& Widget, TFunction<void()> OnGone, float Duration = LyudFadeTime::Out,
		FVector2f Drop = FVector2f(0.f, LyudFadeTime::Sink))
	{
		struct FAway
		{
			TWeakPtr<SWidget> Widget;
			TFunction<void()> OnGone;
			double Start = -1.0;
			float From = 1.f;
			float Time = LyudFadeTime::Out;
			FVector2f Drop;
		};
		const TSharedRef<FAway> Away = MakeShared<FAway>();
		Away->Widget = Widget;
		Away->OnGone = MoveTemp(OnGone);
		Away->From = Widget->GetRenderOpacity();
		Away->Time = FMath::Max(0.01f, Duration);
		Away->Drop = Drop;
		Widget->SetVisibility(EVisibility::HitTestInvisible);
		Widget->RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([Away](double InCurrentTime, float) -> EActiveTimerReturnType
		{
			const TSharedPtr<SWidget> W = Away->Widget.Pin();
			if (!W.IsValid())
			{
				return EActiveTimerReturnType::Stop;
			}
			if (Away->Start < 0.0)
			{
				Away->Start = InCurrentTime;
			}
			const float T = FMath::Clamp(static_cast<float>((InCurrentTime - Away->Start) / Away->Time), 0.f, 1.f);
			const float E = T * T;
			W->SetRenderOpacity(Away->From * (1.f - E));
			W->SetRenderTransform(TOptional<FSlateRenderTransform>(FSlateRenderTransform(Away->Drop * E)));
			if (T < 1.f)
			{
				return EActiveTimerReturnType::Continue;
			}
			// once, and on the next frame's ticker (outside Slate's paint, where active timers run: the widget is not taken out
			// of its parent while the parent paints)
			TFunction<void()> Gone = MoveTemp(Away->OnGone);
			Away->OnGone = nullptr;
			if (Gone)
			{
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Gone](float) -> bool
				{
					Gone();
					return false;
				}));
			}
			return EActiveTimerReturnType::Stop;
		}));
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

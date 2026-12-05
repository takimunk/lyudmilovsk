#pragma once

#include "CoreMinimal.h"
#include "LyudText.h"

/** Dates and times on the game screen and the HUD, in the current language (ui.date.*). */
namespace LyudUIText
{
	/** "25 октября" / "October 25" / "10月25日". */
	inline FText Date(const FDateTime& D)
	{
		const FString Month = LyudText::Get(FString::Printf(TEXT("ui.date.month.%d"), D.GetMonth())).ToString();
		return LyudText::Get(TEXT("ui.date.day"), { FStringFormatArg(D.GetDay()), FStringFormatArg(Month) });
	}

	inline FString Clock(const FDateTime& D)
	{
		return FString::Printf(TEXT("%d:%02d"), D.GetHour(), D.GetMinute());
	}

	/** "25 октября, 16:20". */
	inline FText DateTime(const FDateTime& D)
	{
		return LyudText::Get(TEXT("ui.date.datetime"), { FStringFormatArg(Date(D).ToString()), FStringFormatArg(Clock(D)) });
	}

	/**
	 * A line looked up by its key and kept until the key or the language changes. Text_Lambda bindings are polled every frame
	 * while their widget is up: looking the key up there would build a new FText (and re-lay the wrapped line out) each time.
	 * Language() hands out one interned string per language, so its address alone tells a switch.
	 */
	struct FKeyedText
	{
		FText Get(const FString& Key)
		{
			if (Key.IsEmpty())
			{
				return FText::GetEmpty();
			}
			const FString* Lang = &LyudText::Language();
			if (Lang != Language || !Key.Equals(Shown, ESearchCase::CaseSensitive))
			{
				Language = Lang;
				Shown = Key;
				Text = LyudText::Get(Key);
			}
			return Text;
		}

	private:
		const FString* Language = nullptr;
		FString Shown;
		FText Text;
	};

	/** Pads a button's words the way the other screens do. */
	inline FText Padded(const TCHAR* Key)
	{
		return FText::FromString(TEXT("  ") + LyudText::Get(Key).ToString() + TEXT("  "));
	}
}

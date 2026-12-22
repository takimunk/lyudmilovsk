#include "UI/LyudFonts.h"

#include "Engine/FontFace.h"
#include "Fonts/CompositeFont.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"

namespace LyudFonts
{
	namespace
	{
		// LYUD_FONT_RANGES_BEGIN (tools/check_ui_glyphs.py reads these lines: keep one range a line, hex, end inclusive)
		struct FRange { int32 First, Last; };
		const FRange JapaneseRanges[] = {
			{ 0x2103, 0x2103 },  // ℃
			{ 0x2190, 0x21FF },  // arrows (Roboto has only some: ← → ↖ ↗ ↘ ↙ missing)
			{ 0x2261, 0x2261 },  // ≡ (the Aton notes list)
			{ 0x2500, 0x257F },  // box drawing ─
			{ 0x25A0, 0x25FF },  // geometric shapes ▶ ◀ ■ ●
			{ 0x2600, 0x26FF },  // ★ ♀ ♂
			{ 0x2700, 0x27BF },  // ✓
			{ 0x3000, 0x303F },  // 、。「」『』〜
			{ 0x3040, 0x30FF },  // hiragana, katakana
			{ 0x31F0, 0x31FF },  // small katakana
			{ 0x3200, 0x32FF },  // enclosed CJK
			{ 0x3400, 0x4DBF },  // CJK extension A
			{ 0x4E00, 0x9FFF },  // CJK ideographs
			{ 0xF900, 0xFAFF },  // CJK compatibility
			{ 0xFF00, 0xFFEF },  // full-width forms ！？：（）
		};
		// LYUD_FONT_RANGES_END

		struct FState
		{
			TSharedPtr<const FCompositeFont> Font;
			bool bTried = false;
		};

		UFontFace* LoadFace(const TCHAR* Name)
		{
			UFontFace* Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/UI/Fonts/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Face)
			{
				// kept for the run (rooted, not a static strong pointer: those are torn down after the UObject system at exit)
				Face->AddToRoot();
			}
			return Face;
		}

		const FState& State()
		{
			static FState S;
			if (S.bTried)
			{
				return S;
			}
			S.bTried = true;
			UFontFace* Regular = LoadFace(TEXT("FF_MPLUS1p_Regular"));
			UFontFace* Bold = LoadFace(TEXT("FF_MPLUS1p_Bold"));
			if (!Regular)
			{
				UE_LOG(LogTemp, Log, TEXT("Fonts: /Game/UI/Fonts/FF_MPLUS1p_Regular is missing (unreal/scripts/import_ui_fonts.py); the engine's fallback fonts draw Japanese"));
				return S;
			}
			// the engine's default font as it is (Roboto and its faces, its last-resort fallback), plus one sub-font: not the
			// engine's own sub-fonts, whose culture rules could put another face before ours in Japanese
			const TSharedRef<const FCompositeFont> Engine = FCoreStyle::GetDefaultFont();
			TSharedRef<FCompositeFont> C = MakeShared<FCompositeFont>();
			C->DefaultTypeface = Engine->DefaultTypeface;
			C->FallbackTypeface = Engine->FallbackTypeface;
			FCompositeSubFont& Sub = C->SubTypefaces.AddDefaulted_GetRef();
			for (const FRange& R : JapaneseRanges)
			{
				Sub.CharacterRanges.Add(FInt32Range(R.First, R.Last + 1));
			}
			// every face name the default font answers to, so a bold or italic line keeps its weight in Japanese too
			for (const FTypefaceEntry& E : Engine->DefaultTypeface.Fonts)
			{
				const FString N = E.Name.ToString();
				const bool bHeavy = N.Contains(TEXT("Bold")) || N.Contains(TEXT("Black")) || N.Contains(TEXT("Medium"));
				FTypefaceEntry& Mine = Sub.Typeface.Fonts.AddDefaulted_GetRef();
				Mine.Name = E.Name;
				Mine.Font = FFontData(bHeavy && Bold ? Bold : Regular);
			}
			if (Sub.Typeface.Fonts.IsEmpty())
			{
				FTypefaceEntry& Mine = Sub.Typeface.Fonts.AddDefaulted_GetRef();
				Mine.Name = TEXT("Regular");
				Mine.Font = FFontData(Regular);
			}
			S.Font = C;
			return S;
		}
	}

	FSlateFontInfo Get(const FName Face, float Size)
	{
		const FState& S = State();
		if (!S.Font)
		{
			return FCoreStyle::GetDefaultFontStyle(Face, FMath::RoundToInt(Size));
		}
		return FSlateFontInfo(S.Font, Size, Face);
	}

	bool HasJapanese()
	{
		return State().Font.IsValid();
	}
}

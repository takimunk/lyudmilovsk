#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

/**
 * The interface's printed font: the engine's default font (Roboto) for Latin, Cyrillic and Greek, so Russian and English look
 * as they always did, with M PLUS 1p (fonts/MPLUS1p-*.ttf, OFL; font faces /Game/UI/Fonts/FF_MPLUS1p_Regular and _Bold, made
 * by unreal/scripts/import_ui_fonts.py) for kana, kanji, full-width forms and the signs Roboto lacks (★ ♂ ♀ ✓ ▶ ◀ ↖ ─ …),
 * which until now came from whatever fallback the engine had on hand (a package may have none). Without the faces it is
 * exactly FCoreStyle::GetDefaultFontStyle, as before. tools/check_ui_glyphs.py checks every string table against it.
 */
namespace LyudFonts
{
	/** Face: Regular, Bold, Italic, Light, Mono... (the engine default font's typeface names). */
	FSlateFontInfo Get(const FName Face, float Size);

	/** Whether the M PLUS 1p faces were found (false: the engine's own fallbacks draw Japanese). */
	bool HasJapanese();
}

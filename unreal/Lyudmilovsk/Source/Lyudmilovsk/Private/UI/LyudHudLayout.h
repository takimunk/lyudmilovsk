#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

class SWidget;

/** What sits at the bottom centre of the screen under the first-use hints: the use prompt, the talk panel, subtitles.
 *  Each piece is registered once, when its widget is made; the HUD's hint plate stands above the highest one that is up
 *  (SLyudHud::Tick, no allocation per frame), so a hint never covers a prompt or a line being read. */
namespace LyudHudLayout
{
	/** Piece: the bottom-anchored widget; Bottom: its distance from the screen's foot (Slate units), so that its top is
	 *  Bottom + its desired height; IsUp: whether it is showing now (empty: the widget's own visibility). Pieces whose
	 *  widget is gone drop out. */
	void AddBottomPiece(const TSharedRef<SWidget>& Piece, float Bottom, TFunction<bool()> IsUp = TFunction<bool()>());

	/** The top of the highest bottom-centre piece that is up, from the screen's foot (0: none). */
	float BottomTop();
}

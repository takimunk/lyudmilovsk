#pragma once

#include "CoreMinimal.h"

class UObject;
class ULyudInventoryUI;

/**
 * What an owner of the screen's one prompt line (ULyudInventoryUI::SetPrompt) has to remember besides its own key, so that a
 * line it wrote once ("rebuilt only when the thing changes") does not go stale:
 *  - the language it was written in: the menu's Settings page switches lyud.Language with the line still up;
 *  - nothing about the slot itself: that is asked from the UI. Another owner's line may have replaced this one and gone
 *    away since: the slot is then empty although this owner still means to show its line.
 * Use: `if (Key != Shown || (Key is a line && Memo.Lost(UI, this))) { UI->SetPrompt(this, Text); Memo.Wrote(); }`.
 * Lost() is asked only while the owner wants a line up. While another owner's line is up it answers false: the later line
 * stays (two owners that both took the slot back would write a new text each every frame, and the one that ticks last
 * would hide the other for good); this owner's line returns when the slot falls empty.
 * Taking the line away needs no check: SetPrompt(Owner, empty) removes only Owner's line.
 */
struct LYUDMILOVSK_API FLyudPromptMemo
{
	/** The owner's line, believed up, must be written again: it is up in another language than the current one, or the slot
	 *  is empty (another owner's line replaced it and went; ULyudInventoryUI::IsPromptFree). False without a UI. */
	bool Lost(const ULyudInventoryUI* UI, const UObject* Owner) const;

	/** Right after SetPrompt with a line: remembers the language it was written in. */
	void Wrote();

private:
	FString WroteLanguage;
};

#pragma once

#include "CoreMinimal.h"

class UTexture2D;
class USoundBase;

/**
 * Every word the game shows comes from Content/Localization/strings_<lang>.json (flat "key": "text"), the same files
 * tools/gen_localized.py prints on textures. The language is the console variable lyud.Language ("ru" by default; "en" is there too);
 * a key missing in it falls back to Russian, then to the key itself. Textures that carry words live in
 * /Game/<Folder>/Localized/<lang>/ (labels, icons), with the same fallback. Strings are re-read at every level start, so an
 * edit shows on the next Play, and the language switches the same way (or by the next menu / bottle). docs/localization.md.
 */
namespace LyudText
{
	/** The current lyud.Language (never empty; cached, refreshed when the cvar changes). */
	const FString& Language();

	/** The text for Key; {0} {1} ... in it are filled from Args. */
	FText Get(const FString& Key, const TArray<FStringFormatArg>& Args = TArray<FStringFormatArg>());

	/** Re-checks the tables already read (on a worker; a table whose files changed is parsed again) and starts the current
	 *  language's: the next Get takes the result, waiting for it if needed. Game thread. */
	void Reload();

	/** Starts reading the current language's tables and Russian's on a worker, unless they are read or being read, so the first
	 *  Get does not parse megabytes of JSON on the game thread (docs/startup.md finding 5). Game thread; called at engine init,
	 *  by Reload and when a saved language is applied. */
	void Prefetch();

	/** /Game/<Folder>/Localized/<lang>/<Name> in the current language, else in Russian; null if neither exists. */
	UTexture2D* LoadTexture(const FString& Folder, const FString& Name);

	/** The voice of line Key (line.<speaker>.<scene>.<n>): /Game/Voice/<lang>/V_<key with dots as underscores>, else the Russian one; null if none. */
	USoundBase* LoadVoice(const FString& Key);
	/** Starts loading the voice of line Key in the background (current language and Russian), so that LoadVoice finds it in memory. */
	void WarmVoice(const UObject* WorldContext, const FString& Key);
	/** Lets go of what WarmVoice held for line Key once the line is playing (its sound component holds it while it plays):
	 *  for one-off lines (dialogue, announcements), not the ones said again and again (coughs).
	 *  InLanguage: the language it was warmed in, if not the current one (after a switch of language); null for the current one. */
	void CoolVoice(const UObject* WorldContext, const FString& Key, const FString* InLanguage = nullptr);
}

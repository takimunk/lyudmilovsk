// One parse a run of the big read-only data files that several systems read (docs/startup.md finding 3).
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Content/City/city_plan.json (about 1 MB) was parsed into a JSON DOM by four systems in the first BeginPlay frame.
 * They now share one parse: the first Get of a file reads and parses it, the next ones get the same DOM.
 *
 * - Read-only: callers must never change the DOM (no Set*Field, no Values edits). Copy an object first if you need
 *   to add to it.
 * - Game thread only (the readers are BeginPlay and the dev panel); a lock guards it anyway.
 * - The entry is checked against the file's time stamp and size on every Get (one stat), so a file rewritten by the
 *   tools (tools/city_plan.py) while the editor runs is parsed again on the next Get. Dev.Reload also drops everything.
 * - Kept for the run: Continue or Load opens the map again (docs/startup.md finding 1) and the second world reuses it.
 */
namespace LyudJsonCache
{
	/** Why a Get returned null. */
	enum class EResult : uint8
	{
		Ok,
		NoFile,       // missing or unreadable
		BadJson,      // read but does not parse as a JSON object
	};

	/** The parsed root of Content/<ContentRelative> (e.g. TEXT("City/city_plan.json")), or null. Read-only. */
	TSharedPtr<FJsonObject> Get(const FString& ContentRelative, EResult* OutResult = nullptr);

	/** Forgets every parsed file (Dev.Reload). */
	void Invalidate();
}

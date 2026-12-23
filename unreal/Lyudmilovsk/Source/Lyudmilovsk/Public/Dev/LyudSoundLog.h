#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

/**
 * The last effects the soundscape played, for the engine runs (lyud.Run.Interact, docs/interact_run.md): a fixed ring of
 * 64 (a pool id or a sound asset's name, when, whether a sound was there to play). Off until a run (or lyud.Run.Sounds on)
 * switches it on: then a note is a few stores, no allocation. Compiled out of Shipping (every call is an empty inline).
 */
namespace LyudSoundLog
{
#if !UE_BUILD_SHIPPING
	/** A sound played (bPlayed) or asked for with nothing to play (a pool with no imported sound). */
	void Note(FName Id, bool bPlayed);
	void SetActive(bool bOn);
	bool IsActive();
	/** The count of notes so far (a mark: the notes after it are the ones since). */
	uint32 Mark();
	/** Every note after the mark Since that is still in the ring, oldest first: Visit(id, FPlatformTime::Seconds() of it, played). */
	void ForEachSince(uint32 Since, TFunctionRef<void(FName Id, double At, bool bPlayed)> Visit);
#else
	inline void Note(FName, bool) {}
	inline void SetActive(bool) {}
	inline bool IsActive() { return false; }
	inline uint32 Mark() { return 0; }
	inline void ForEachSince(uint32, TFunctionRef<void(FName, double, bool)>) {}
#endif
}

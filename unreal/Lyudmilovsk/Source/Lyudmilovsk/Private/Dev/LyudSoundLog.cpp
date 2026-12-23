// The ring of the last effects played (Public/Dev/LyudSoundLog.h), for lyud.Run.Interact. Not in Shipping.

#include "Dev/LyudSoundLog.h"

#if !UE_BUILD_SHIPPING

#include "HAL/PlatformTime.h"

namespace LyudSoundLogImpl
{
	constexpr uint32 RingSize = 64;
	struct FNote
	{
		FName Id;
		double At = 0.0;
		bool bPlayed = false;
	};
	FNote Ring[RingSize];
	uint32 Count = 0;
	bool bActive = false;
}

namespace LyudSoundLog
{
	void Note(FName Id, bool bPlayed)
	{
		// the game thread only (the soundscape's calls): no lock
		if (!LyudSoundLogImpl::bActive || !IsInGameThread())
		{
			return;
		}
		LyudSoundLogImpl::FNote& N = LyudSoundLogImpl::Ring[LyudSoundLogImpl::Count % LyudSoundLogImpl::RingSize];
		N.Id = Id;
		N.At = FPlatformTime::Seconds();
		N.bPlayed = bPlayed;
		++LyudSoundLogImpl::Count;
	}

	void SetActive(bool bOn)
	{
		LyudSoundLogImpl::bActive = bOn;
	}

	bool IsActive()
	{
		return LyudSoundLogImpl::bActive;
	}

	uint32 Mark()
	{
		return LyudSoundLogImpl::Count;
	}

	void ForEachSince(uint32 Since, TFunctionRef<void(FName Id, double At, bool bPlayed)> Visit)
	{
		const uint32 NotesSoFar = LyudSoundLogImpl::Count;
		const uint32 RingLen = LyudSoundLogImpl::RingSize;
		const uint32 First = NotesSoFar - Since > RingLen ? NotesSoFar - RingLen : Since;
		for (uint32 I = First; I < NotesSoFar; ++I)
		{
			const LyudSoundLogImpl::FNote& N = LyudSoundLogImpl::Ring[I % RingLen];
			Visit(N.Id, N.At, N.bPlayed);
		}
	}
}

#endif

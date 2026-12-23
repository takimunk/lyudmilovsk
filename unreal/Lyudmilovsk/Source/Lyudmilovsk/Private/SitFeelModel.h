#pragma once

// Sitting down, beat by beat (docs/audits/first_hours_a_1222.md "Sitting"): plain C++, no engine types, so
// tools/firsthourssim checks the order offline. AHeroCharacter plays it (KeepSeated, Tick), HandReach::ApplySit the hands,
// ULyudBenchSit the slats' sound:
//
//   the body turns to face out of the seat first (done at TurnEnd of the glide), then steps back onto it (StepStart on);
//   the hips go down only once the turn is mostly done (LowerFrom of the glide), and the hands come onto the thighs as the
//   hips land, not while he is still turning; the bench's slats take his weight when the hips meet the cushion (Landed).
// The glide is AHeroCharacter's SitGlideT (0..1 over GlideSeconds); the lowering its SitAlpha (0..1 at LowerRate a second,
// fed to the animation smoothstepped).

#include <algorithm>

namespace LyudSitFeel
{
	constexpr float GlideSeconds = 0.45f;
	constexpr float TurnEnd = 0.55f;
	constexpr float StepStart = 0.12f;
	constexpr float LowerFrom = 0.32f;
	constexpr float LowerRate = 1.8f;
	/** The hands start onto the thighs at this share of the lowering (smoothstepped). */
	constexpr float HandsFrom = 0.35f;
	/** The hips are on the cushion at this share of the lowering (smoothstepped, as the animation has it). */
	constexpr float LandShare = 0.9f;

	inline float Smooth(float E0, float E1, float X)
	{
		const float T = std::min(1.f, std::max(0.f, (X - E0) / (E1 - E0)));
		return T * T * (3.f - 2.f * T);
	}

	/** How far the body has turned to face out of the seat, and stepped onto it, at a glide of GlideT. */
	inline float TurnShare(float GlideT) { return Smooth(0.f, TurnEnd, GlideT); }
	inline float StepShare(float GlideT) { return Smooth(StepStart, 1.f, GlideT); }
	/** Whether the hips may go down yet. */
	inline bool MayLower(float GlideT) { return GlideT >= LowerFrom; }
	/** The hands' share of their way onto the thighs for the animation's sit share (smoothstepped SitAlpha). */
	inline float HandsShare(float Sit) { return Smooth(HandsFrom, 1.f, Sit); }
	/** The hips are down on the cushion (SitAlpha, as AHeroCharacter keeps it). */
	inline bool Landed(float SitAlpha) { return Smooth(0.f, 1.f, SitAlpha) >= LandShare; }
}

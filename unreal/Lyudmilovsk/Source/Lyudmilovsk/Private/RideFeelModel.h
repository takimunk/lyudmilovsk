#pragma once

// The ride and reading beats of the first hours (docs/audits/first_hours_d_1222.md): plain C++, no engine types, so
// tools/firsthourssim checks their order offline. The game plays them from here:
//
//   the bicycle (UHeroBikeComponent): getting on from his own feet the hands go out to the bars and close round them over
//   the first moments, getting off they come away in the last; a bike led by the bars and let go is set down over
//   ParkSeconds: the stand first (its clack as it passes half way, ALyudBike::Place), then the lean onto it, the hands off last;
//   the cable car's cabin door (ULyudTransportSubsystem::Tick): its sound once as a leaf sets off, opening or shutting,
//   whoever moved it, never for a jump (a load) or a leaf standing still;
//   the book's page (SLyudBookReader): in as the book comes up into the hands, out as it is shut, gone before the book is
//   half way down (ULyudBookScreen::HoldBook's BookUp).

#include <algorithm>
#include <cmath>

namespace LyudRideFeel
{
	inline float Smooth(float E0, float E1, float X)
	{
		const float T = std::min(1.f, std::max(0.f, (X - E0) / (E1 - E0)));
		return T * T * (3.f - 2.f * T);
	}

	// ---- the bicycle
	constexpr float MountSeconds = 1.7f;
	constexpr float DismountSeconds = 1.4f;
	/** The hands reach the bars by this share of getting on (from his feet), and leave them from this share of getting off. */
	constexpr float MountHandsBy = 0.16f;
	constexpr float DismountHandsFrom = 0.86f;
	/** Setting a led bike down on its stand. */
	constexpr float ParkSeconds = 0.45f;

	/** How far the hands are on the bars (0 the arms' own, 1 gripping) at a phase of getting on or off. */
	inline float MountHands(float Phase, bool bFromFoot) { return bFromFoot ? Smooth(0.f, MountHandsBy, Phase) : 1.f; }
	inline float DismountHands(float Phase) { return 1.f - Smooth(DismountHandsFrom, 1.f, Phase); }
	/** The fingers close round the bar only as the hand gets there. */
	inline float GripClose(float Hands) { return Smooth(0.6f, 1.f, Hands); }

	/** Setting down at T (0..1 of ParkSeconds): the stand's share down, the lean's share from the walking lean to the parked
	 *  one (and the bars' to the stand's side), the hands' weight on the bars. */
	inline float ParkStand(float T) { return Smooth(0.f, 0.55f, T); }
	inline float ParkLean(float T) { return Smooth(0.3f, 1.f, T); }
	inline float ParkHands(float T) { return 1.f - Smooth(0.45f, 0.9f, T); }

	// ---- the cabin's door
	/** The door as last seen and the way it last moved: Step says when its sound is due. */
	struct FDoorBeat
	{
		float Was = -1.f;
		int Way = 0;

		/** The door's openness this frame (0 shut .. 1 open): true when a leaf sets off (from still, or turning back). */
		bool Step(float Door)
		{
			// (the first look only notes where it is: from "not seen yet" every door would seem to be opening)
			const int Now = Was < 0.f ? 0 : (Door > Was + 1e-4f ? 1 : (Door < Was - 1e-4f ? -1 : 0));
			const bool bSound = Was >= 0.f && Now != 0 && Now != Way && std::fabs(Door - Was) < 0.5f;
			if (Now != 0)
			{
				Way = Now;
			}
			Was = Door;
			return bSound;
		}
	};

	// ---- the book's page
	constexpr float PageInSeconds = 0.3f;
	constexpr float PageOutSeconds = 0.18f;
	/** The book in the hands: up at BookUpRate a second, down at BookDownRate (ULyudBookScreen::HoldBook). */
	constexpr float BookUpRate = 3.f;
	constexpr float BookDownRate = 2.6f;

	/** How much of the page is drawn: In 0..1 since it opened, Out 1..0 since it was shut (eased both ways, so it comes up
	 *  with the book rising into the hands rather than ahead of it). */
	inline float PageAlpha(float In, float Out)
	{
		return Smooth(0.f, 1.f, In) * Smooth(0.f, 1.f, Out);
	}
}

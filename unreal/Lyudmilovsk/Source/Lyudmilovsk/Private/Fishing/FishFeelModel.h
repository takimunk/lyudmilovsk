#pragma once

// The fishing beats round 12 connected (docs/audits/long_activities_f_1222.md), in plain C++ (no engine types) so that
// tools/longsim plays them against the real session (FishingModel.h) outside the engine. ULyudFishing, ALyudFishingRod and
// ULyudFishBookScreen play them:
//
//   the strike            the rod's whip at its tip on every strike (a fish on, or nothing there): it was heard only when a
//                         fish was hooked, as its splash out at the float;
//   a fish slips the hook a swirl where it was (it went in silence; a snapped line has its own crack);
//   the bait changed (X)  the tin's lid: the rig changed in silence;
//   the kitchen's door    Y: the right hand goes out, palm up, with the catch (when it is free), the paper it is wrapped in
//                         as it leaves it, and the coins put into the palm a moment later (it was a line of text alone);
//   the angler's book     its cover heard opening and shutting, a leaf turned for another fish's page (it was silent);
//   the catch's look      every catchable has a mesh to show on the line and in the hand: the eleven still waiting for their
//                         Blender build (blender/fish/species) show their nearest look-alike, mesh and skin together, at their
//                         own length, instead of a grey 10 cm sprat blown up to a salmon's size.

#include <algorithm>
#include <cstring>

#include "FishingModel.h"

namespace LyudFishFeel
{
	/** Where a cue sounds: at the rod's tip, out where the float or the fish is, or by the hero. */
	enum class EAt : unsigned char { None, Tip, End, Hero };

	struct FCue
	{
		const char* Pool = nullptr;
		float Volume = 0.f;
		EAt At = EAt::None;
	};

	/** The sound an event adds to what ULyudFishing::HandleEvents already plays for it (none for the rest). */
	inline FCue ExtraCue(LyudFishing::EEvent E)
	{
		switch (E)
		{
		case LyudFishing::EEvent::Hooked:
		case LyudFishing::EEvent::Missed:
			return { "rod_swish", 0.4f, EAt::Tip };
		case LyudFishing::EEvent::Escaped:
			return { "fish_splash", 0.45f, EAt::End };
		default:
			return {};
		}
	}

	/** X (or a bait taken in the hand) changes the rig: the bait tin's lid. */
	constexpr const char* BaitPool = "pack_open";
	constexpr float BaitVolume = 0.25f;

	/** The kitchen's door: the hand out with the catch for SaleHandSeconds; the paper as it leaves it, the coins a moment later. */
	constexpr float SaleHandSeconds = 0.85f;
	constexpr float SaleWrapAt = 0.18f;
	constexpr float SaleCoinsAt = 0.6f;
	constexpr const char* SaleWrapPool = "food_wrap";
	constexpr float SaleWrapVolume = 0.45f;
	constexpr const char* SaleCoinsPool = "rest_coins";
	constexpr float SaleCoinsVolume = 0.5f;

	enum class ESale : unsigned char { None, Wrap, Coins };

	/** One frame of a sale's beat: T counts from 0 at Y (below 0: no sale going on); what sounds this frame. */
	inline ESale StepSale(float& T, float Dt)
	{
		if (T < 0.f)
		{
			return ESale::None;
		}
		const float Was = T;
		T += Dt;
		if (Was < SaleWrapAt && T >= SaleWrapAt)
		{
			// a long frame never plays both at once: the coins wait for the next one
			T = std::min(T, SaleCoinsAt - 0.001f);
			return ESale::Wrap;
		}
		if (T >= SaleCoinsAt)
		{
			T = -1.f;
			return ESale::Coins;
		}
		return ESale::None;
	}

	/** The angler's book: its cover and its leaves. */
	constexpr const char* BookOpenPool = "diary_open";
	constexpr const char* BookClosePool = "diary_close";
	constexpr const char* BookPagePool = "diary_page";
	constexpr float BookVolume = 0.4f;
	/** A new page comes in this softly (seconds, Slate units from the right). */
	constexpr float BookPageFade = 0.14f;
	constexpr float BookPageShift = 8.f;

	/**
	 * The look a catchable shows on the line and in the hand when its own (/Game/Sea/Fish/SM_<Id>, T_<Id>_D) is not built yet:
	 * the nearest fish that is, mesh and skin of the same one (their UVs belong together), scaled to the catch's own length.
	 * nullptr: none needed (its own exists, or nothing is near enough). tools/longsim checks the list against Content/Sea/Fish.
	 */
	inline const char* LookAlike(const char* Species)
	{
		struct FPair { const char* Fish; const char* Like; };
		static const FPair Pairs[] = {
			{ "Salmon", "SeaTrout" },               // the same build, silver, spotted
			{ "Whitefish", "Herring" },             // a plain silver body
			{ "Smelt", "Herring" },
			{ "TwaiteShad", "Herring" },            // a shad is a herring
			{ "Roach", "Herring" },                 // silver scales (a perch's stripes would say perch)
			{ "Vimba", "Herring" },
			{ "Eel", "Eelpout" },                   // long, tapering to the tail
			{ "RockGunnel", "Eelpout" },
			{ "FourhornSculpin", "Sculpin" },
			{ "BlackGoby", "RoundGoby" },
			{ "NinespineStickleback", "Stickleback" },
		};
		for (const FPair& P : Pairs)
		{
			if (Species && std::strcmp(P.Fish, Species) == 0)
			{
				return P.Like;
			}
		}
		return nullptr;
	}
}

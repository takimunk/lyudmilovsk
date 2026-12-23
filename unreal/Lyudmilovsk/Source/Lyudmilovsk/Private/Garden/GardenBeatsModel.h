#pragma once

// The allotment's beats (docs/allotment.md, docs/audits/long_activities_h_1222.md): for each job at the bed, the barrel, the
// board, the bench and the market's scales, how long he is bent over it, where his hand goes and what is heard when; the
// film's ease down over its hoops and back. Plain C++, no engine types: ULyudGarden plays it, tools/gardensim checks it.
// Every pool named here is an imported one-shot (tools/city/silent_sounds_audit.py: ok, not a loop).

#include <cstdint>

namespace LyudGardenBeats
{
	enum class EJob : unsigned char
	{
		Rent,       // the committee's book at the gate: the money paid, his name written in
		Read,       // the committee's notice read
		Fill,       // the can filled at the rain barrel
		Dig,        // a cell dug with the spade
		Sow,        // seeds or a seedling into a cell
		Water,      // the can over the thirsty cells
		Weed,       // weeds pulled
		Cover,      // the film pulled down over the hoops
		Uncover,    // and rolled up again
		Clear,      // a dead or spoilt crop pulled out
		Pick,       // the crop picked into the pocket
		Compost,    // a sack of compost dug in
		Sell,       // the harvest on the market's scales, then paid
		Contest,    // a jar handed in for the jam contest
		JamGiven,   // six strawberries handed to the neighbour
		JarTaken,   // the jar of jam she left on the bench
		Count
	};

	/** A one-shot: its pool, when after the press (s), how loud. */
	struct FSound
	{
		const char* Pool = nullptr;
		float At = 0.f;
		float Volume = 0.f;
	};

	struct FBeat
	{
		/** Seconds bent down over the bed (0: done standing). */
		float Bend = 0.f;
		/** How far the hand goes down from where the bend starts it (cm), the push and pull of its work (cm; 0 held still, as
		 *  a can tipped over the rows), how closed the fingers are (0..1: round a spade's or a can's handle near 0.9). */
		float HandDown = 0.f;
		float HandWork = 0.f;
		float Curl = 0.6f;
		/** The hand put out to the thing for a moment (the scales, the neighbour, the jar) instead of the bend's. */
		bool bReach = false;
		FSound First;
		FSound Then;
	};

	inline FBeat Of(EJob J)
	{
		FBeat B;
		switch (J)
		{
		case EJob::Rent:
			B.bReach = true;
			B.Curl = 0.4f;
			B.First = { "rest_coins", 0.f, 0.5f };
			B.Then = { "rest_menu", 0.8f, 0.4f };       // the committee's book, his line in it
			break;
		case EJob::Read:
			B.bReach = true;
			B.Curl = 0.2f;
			B.First = { "rest_menu", 0.f, 0.45f };
			break;
		case EJob::Fill:
			B.Bend = 1.4f; B.HandDown = 10.f; B.HandWork = 0.f; B.Curl = 0.85f;
			B.First = { "rest_pour", 0.f, 0.6f };
			break;
		case EJob::Dig:
			B.Bend = 1.2f; B.HandDown = 22.f; B.HandWork = 7.f; B.Curl = 0.9f;
			B.First = { "snow_scoop", 0.f, 0.7f };      // the spade into the soil
			B.Then = { "snow_pat", 0.6f, 0.5f };        // and the spadeful turned over
			break;
		case EJob::Sow:
			B.Bend = 1.3f; B.HandDown = 22.f; B.HandWork = 3.f; B.Curl = 0.5f;
			B.First = { "food_wrap", 0.f, 0.45f };      // the packet, the seeds into the row
			B.Then = { "snow_pat", 0.75f, 0.45f };      // the soil patted over them
			break;
		case EJob::Water:
			B.Bend = 1.6f; B.HandDown = 8.f; B.HandWork = 0.f; B.Curl = 0.85f;
			B.First = { "rest_pour", 0.f, 0.6f };
			break;
		case EJob::Weed:
			B.Bend = 1.1f; B.HandDown = 26.f; B.HandWork = 5.f; B.Curl = 0.8f;
			B.First = { "food_wrap", 0.f, 0.4f };       // pulled up, a rustle of leaves
			B.Then = { "snow_pat", 0.6f, 0.3f };        // the earth shaken off the roots
			break;
		case EJob::Cover:
		case EJob::Uncover:
			B.Bend = 1.0f; B.HandDown = 14.f; B.HandWork = 8.f; B.Curl = 0.7f;
			B.First = { "sail_sail_roll", 0.f, 0.55f };
			break;
		case EJob::Clear:
			B.Bend = 1.0f; B.HandDown = 26.f; B.HandWork = 5.f; B.Curl = 0.85f;
			B.First = { "food_wrap", 0.f, 0.45f };
			B.Then = { "snow_pat", 0.55f, 0.35f };
			break;
		case EJob::Pick:
			B.Bend = 0.9f; B.HandDown = 18.f; B.HandWork = 2.f; B.Curl = 0.7f;
			B.First = { "food_wrap", 0.f, 0.35f };
			break;
		case EJob::Compost:
			B.Bend = 1.2f; B.HandDown = 22.f; B.HandWork = 6.f; B.Curl = 0.9f;
			B.First = { "food_wrap", 0.f, 0.4f };       // the sack opened
			B.Then = { "snow_scoop", 0.6f, 0.5f };      // dug in
			break;
		case EJob::Sell:
			B.bReach = true;
			B.Curl = 0.4f;
			B.First = { "rest_tray", 0.f, 0.5f };       // the harvest on the scales
			B.Then = { "rest_coins", 0.7f, 0.5f };      // then the money counted out
			break;
		case EJob::Contest:
			B.bReach = true;
			B.Curl = 0.75f;
			B.First = { "rest_glass", 0.f, 0.45f };     // the jar set down on the jury's table
			break;
		case EJob::JamGiven:
			B.bReach = true;
			B.Curl = 0.5f;
			B.First = { "food_wrap", 0.f, 0.5f };       // the strawberries in their bag
			break;
		case EJob::JarTaken:
			// (the bench is low: he stoops for it, the hand closing round the glass)
			B.Bend = 0.8f; B.HandDown = 12.f; B.HandWork = 0.f; B.Curl = 0.8f;
			B.First = { "rest_glass", 0.f, 0.45f };
			break;
		default:
			break;
		}
		return B;
	}

	/** The film goes down over its hoops (and is rolled up again) over this, not at once. */
	constexpr float FilmSeconds = 0.9f;

	/** One step of the film toward down (1) or rolled up (0). */
	inline float FilmStep(float Down, bool bDown, float Dt)
	{
		const float Step = Dt / FilmSeconds;
		const float Next = bDown ? Down + Step : Down - Step;
		return Next < 0.f ? 0.f : (Next > 1.f ? 1.f : Next);
	}

	/** How much of the bed's length the film covers at Down (eased in and out), never quite nothing while it shows: the roll
	 *  at the bed's end. */
	inline float FilmCover(float Down)
	{
		const float S = Down * Down * (3.f - 2.f * Down);
		return 0.05f + 0.95f * S;
	}

	/** The jar of jam on the bench: seen (told once) within JarSeenCm of the bench, taken with E from the usual reach. */
	constexpr double JarSeenCm = 600.0;
}

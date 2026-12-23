#pragma once

// The camera's beats round 12 connected (docs/audits/long_activities_f_1222.md), in plain C++ so that tools/longsim plays them
// against the real film model (PhotoModel.h) outside the engine. ULyudPhoto plays them:
//
//   the studio's counter   paying for the films is heard (the coins on the counter); prints collected: the envelope's
//                          paper, and a moment later the album opens on the newest prints (they went into the album as a
//                          line of text: "they are in the album (P)");
//   the contest's result   a prize is counted out (the coins), a first place gets the club's applause as well;
//   the fair's photo board the hero is set behind the board under a short fade from black (he was carried there in one
//                          frame), stands still in the hole until the passer-by's shutter has fallen (he could walk off and
//                          the passer-by still "took" him in it), the frame is kept only with him there, and the camera comes
//                          back with its strap's buckle.

namespace LyudPhotoFeel
{
	struct FCue
	{
		const char* Pool = nullptr;
		float Volume = 0.f;
		/** Seconds after the press. */
		float At = 0.f;
	};

	/** What the studio's counter plays: paid for the films, prints collected (the album then opens at AlbumAt). */
	struct FStudio
	{
		FCue Coins;
		FCue Paper;
		/** Seconds after the press the album opens on the new prints; below 0: it does not. */
		float AlbumAt = -1.f;
	};

	constexpr float StudioAlbumAfter = 0.9f;
	/** ...unless he has walked this far from the counter meanwhile, cm (the prints wait in the album: P). */
	constexpr float StudioWalkedOffCm = 250.f;

	inline FStudio StudioBeats(bool bCollected, bool bPaid)
	{
		FStudio Out;
		if (bCollected)
		{
			Out.Paper = { "diary_pages", 0.4f, 0.f };
			Out.AlbumAt = StudioAlbumAfter;
		}
		if (bPaid)
		{
			// after the envelope when both happen: one thing at a time over the counter
			Out.Coins = { "rest_coins", 0.5f, bCollected ? 0.35f : 0.f };
		}
		return Out;
	}

	/** The contest box's result: the prize counted out, a first place applauded. */
	inline FCue PrizeCoins(int Prize)
	{
		return Prize > 0 ? FCue{ "rest_coins", 0.5f, 0.f } : FCue{};
	}
	inline FCue PrizeClaps(int Place)
	{
		return Place == 1 ? FCue{ "sail_prize_claps", 0.3f, 0.25f } : FCue{};
	}

	/** The fair's photo board: the view comes in from black as he stands in the hole. */
	constexpr float BoardFadeIn = 0.35f;
	/** He may stand this far from his place in the hole and still be in the frame, cm (a load or a push carries him further). */
	constexpr float BoardStayCm = 45.f;
	/** The camera handed back after the shutter: its strap's buckle. */
	constexpr const char* BoardBackPool = "sail_buckle";
	constexpr float BoardBackVolume = 0.2f;

	/** Is the hero still in the hole when the passer-by's shutter falls (Dist: from his place behind it, cm)? */
	inline bool InHole(float DistCm) { return DistCm <= BoardStayCm; }
}

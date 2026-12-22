// The indoor places' sound rules, in plain C++ (no Unreal types) so tools/audiosim can check them (run.sh places, and
// run.sh test): the club's people at their computers, the cable car's grip over the supports, a station hall's
// announcements, the slow wander of a room's loop. docs/audits/sound_places_1222.md "Indoors" walks each place through a
// day; the game calls the same functions (ULyudSoundscapeSubsystem::UpdateClub, ULyudTransportSubsystem, ALyudCableway,
// ALyudDiner).
//
// What the rules follow:
//   - somebody at a computer does not type in a steady rhythm: bursts with short breaths between them, now and then a
//     longer stop (reading the screen, a sip of tea), and each burst another take, never the same twice running;
//   - a cabin's grip rolling over a support's sheave train is heard once per support (the two sheaves of a convergence
//     a few metres apart are one train), wherever along the loop it is, round the loop's end too;
//   - a station's chime comes first and the words after it, not on top of it; a shut hall says nothing;
//   - a loop heard for minutes (a room's fans, a cabin's drive) breathes a little in level, slowly, so its seam and its
//     shape are not what the ear follows.
#pragma once

#include <cstdint>

namespace LyudAudio
{
	namespace Places
	{
		/** The pause after a club person's burst, seconds, from a uniform U in [0, 1): mostly a breath (0.6..4.5 s), one
		 *  burst in six followed by a longer stop (14..38 s: reading, a sip, a word with the neighbour). */
		inline float ClubPause(float U)
		{
			if (U < 1.f / 6.f)
			{
				return 14.f + 24.f * (U * 6.f);
			}
			const float V = (U - 1.f / 6.f) * 1.2f;     // 0..1
			return 0.6f + 3.9f * V * V;                  // most of them short
		}

		/** A club person's burst level, from a uniform U: 0.8..1.1 of the pool's (one types harder some moments). */
		inline float ClubBurstLevel(float U)
		{
			return 0.8f + 0.3f * U;
		}

		/** Supports closer than this along the rope (m) are one sheave train: one clack. */
		constexpr float SheaveTrainM = 15.f;

		/**
		 * How many of the sorted support positions Supports[0..Num) lie in (From, To] going forward along a loop of
		 * Length metres (wrapping past Length to 0). A step longer than half the loop (a cabin put somewhere, a reload)
		 * crosses nothing.
		 */
		inline int SupportsCrossed(const float* Supports, int Num, float From, float To, float Length)
		{
			if (Num <= 0 || Length <= 0.f)
			{
				return 0;
			}
			float Step = To - From;
			if (Step < 0.f)
			{
				Step += Length;
			}
			if (Step <= 0.f || Step > 0.5f * Length)
			{
				return 0;
			}
			int N = 0;
			for (int I = 0; I < Num; I++)
			{
				float D = Supports[I] - From;
				if (D <= 0.f)
				{
					D += Length;
				}
				N += D > 0.f && D <= Step ? 1 : 0;
			}
			return N;
		}

		/** The chime's three notes ring ~2.5 s: the words come in at their tail. */
		constexpr float ChimeToVoiceS = 1.8f;

		/**
		 * Seconds until a station hall's next routine announcement (the welcome, the lift) while the player is in it, or
		 * a negative number when there is none: a shut hall says nothing; in the last hour before closing and the first
		 * after opening (few people) every four minutes, else every two and a half.
		 */
		inline float HallAnnounceEvery(float Hour, bool bOpen, float OpenHour, float CloseHour)
		{
			if (!bOpen)
			{
				return -1.f;
			}
			float H = Hour;
			if (H < OpenHour - 1.f)
			{
				H += 24.f;      // after midnight, before the closing past it
			}
			return H < OpenHour + 1.f || H > CloseHour - 1.f ? 240.f : 150.f;
		}

		/** A long loop's slow wander: from two uniforms the next level (Lo..Hi) and how long until the one after. */
		inline void Drift(float U1, float U2, float Lo, float Hi, float MinS, float MaxS, float& OutLevel, float& OutSeconds)
		{
			OutLevel = Lo + (Hi - Lo) * U1;
			OutSeconds = MinS + (MaxS - MinS) * U2;
		}
	}
}

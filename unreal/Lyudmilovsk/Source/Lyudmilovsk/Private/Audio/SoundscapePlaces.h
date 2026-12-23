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

		/** Where a loop starts in its take, s, from a uniform U: anywhere but its last half second, so one of many of the same
		 *  take (the valley's vents, the vending machines, a room tone heard in the next shop again) is not in step with
		 *  the others or with the last time; a take of a second or less, or of no known length, from its start. */
		inline float LoopStart(float U, float LenS)
		{
			return LenS > 1.f && LenS < 600.f ? U * (LenS - 0.5f) : 0.f;
		}

		/** Its pitch, 1 +- Vary from a uniform U: each vent of a field, each machine a voice of its own. */
		inline float LoopPitch(float U, float Vary)
		{
			return 1.f + Vary * (2.f * U - 1.f);
		}

		/** A room tone's slow wander (ULyudCityThings): 0.88..1.06 of its level, a new one every 7..16 s, glided to over 4 s. */
		constexpr float ToneDriftLo = 0.88f, ToneDriftHi = 1.06f, ToneDriftMinS = 7.f, ToneDriftMaxS = 16.f, ToneDriftGlideS = 4.f;

		/**
		 * The far grumble of the North's steaming cinder cone (north.json cones "cone", the Fumarole Valley round its foot),
		 * per minute: a deep roll now and then, heard within a kilometre of it (the valley, the saddle, the rim, the
		 * snowfield, the lava field; now and then at the camp and the meadows' edge; nothing at the gate or the hut), most
		 * often near it, a little more at night when the valley is still (not louder: only nothing covers it), not in a
		 * gale (the wind covers it). About one an hour at the edge, one in five minutes at the rim.
		 * The bed's thunder voice plays it (FAmbience::Strike) at the cone's distance plus Depth: always a far, low roll
		 * under 300 Hz, never a crack (a strike's crack is nearer than 1.5 km), quieter than a summer storm's far thunder.
		 */
		constexpr float VolcanoDepthM = 3000.f;
		constexpr float VolcanoReachM = 1000.f;
		/** How loud a grumble is against a thunderclap at its distance: a sixth at the cone's foot, a tenth at the reach's
		 *  edge (the thunder voice is a storm's; the cone's roll is felt more than heard). */
		inline float VolcanoGain(float DistM)
		{
			const float T = DistM <= 0.f ? 0.f : (DistM >= VolcanoReachM ? 1.f : DistM / VolcanoReachM);
			return 0.17f - 0.07f * T;
		}
		inline float VolcanoRumble(float DistM, float WindEar, float SunDeg)
		{
			if (DistM >= VolcanoReachM)
			{
				return 0.f;
			}
			const float Near = DistM <= 250.f ? 1.f : 1.f - (DistM - 250.f) / (VolcanoReachM - 250.f);
			const float Calm = WindEar <= 8.f ? 1.f : (WindEar >= 14.f ? 0.f : 1.f - (WindEar - 8.f) / 6.f);
			const float Night = SunDeg < -4.f ? 1.25f : 1.f;
			return (0.017f + 0.183f * Near * Near) * Calm * Night;
		}
	}
}

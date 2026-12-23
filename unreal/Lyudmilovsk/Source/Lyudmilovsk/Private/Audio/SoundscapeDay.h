// The soundscape's rules of the day, in plain C++ (no Unreal types) so tools/audiosim can play whole days and weathers
// through the very rules the game uses (tools/audiosim/run.sh day, docs/audits/sound_polish_1222.md "Round 3").
// ULyudSoundscapeSubsystem fills an FDayInput from the world (the clock, the sun, the weather, where the listener is) and
// reads from here: how loud the town's far murmur is, how many crickets sing, how often each far one-shot comes, where
// the nearest surf is.
//
// What the rules follow:
//   - the town keeps the people's clock, not the sun's: up from half past five, full through the day, a long summer
//     evening on the promenade, quiet after one at night, whatever the sun does (at 55 N it is up at 3:40 in June and
//     down at 16:00 in December);
//   - the town is somewhere: its murmur is heard round the town and from the hills over it, not in the North's
//     volcano country or the upland's forest;
//   - crickets sing in the warm summer dark, not in a gale, nor on the wet sand at the water; each night a little
//     differently (a seeded night);
//   - the dogs across the valley bark most in the evening, less in the small hours, some nights hardly at all, and are
//     lost in a gale;
//   - the surf is found where the water really starts, not at the radius of the search ring that first found it;
//   - the feet walk on what is there: the promenade's and the pier's paving, a boardwalk's planks, the park's gravel,
//     the beach's sand (wet below the tide's line), the woods' needles and twigs, a meadow's grass, a track's earth;
//   - field crickets sing from meadows and verges, not under the dense crowns of a wood.
#pragma once

#include "AmbienceDSP.h"

#include <cmath>
#include <cstdint>

namespace LyudAudio
{
	namespace Day
	{
		/** Smoothstep of X from E0 to E1 (E1 < E0 runs it backwards), 0..1. */
		inline float Ramp(float E0, float E1, float X)
		{
			float T = (X - E0) / (E1 - E0);
			T = T < 0.f ? 0.f : (T > 1.f ? 1.f : T);
			return T * T * (3.f - 2.f * T);
		}

		inline float Clamp01(float X)
		{
			return X < 0.f ? 0.f : (X > 1.f ? 1.f : X);
		}

		/** 0..1, the same for the same day and salt (a seeded night: how the dogs or the crickets are tonight). */
		inline float DayNoise(int DayIndex, uint32_t Salt)
		{
			uint32_t X = uint32_t(DayIndex) * 0x9E3779B9u ^ Salt;
			X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16;
			return float(X >> 8) * (1.f / 16777216.f);
		}

		/** What the day's rules read. */
		struct FDayInput
		{
			/** The local clock, hours 0..24, and the day of the year 1..366. */
			float Hour = 12.f;
			float DayOfYear = 180.f;
			/** Days since some fixed day (the seeded nights: a night is the evening's date). */
			int DayIndex = 0;
			/** The sun's altitude, degrees. */
			float SunDeg = 30.f;
			/** The wind at the ear, m/s; rain, mm/h; fog 0..1; the air, C. */
			float WindEar = 2.f;
			float Rain = 0.f;
			float Fog = 0.f;
			float TempC = 15.f;
			/** 0 deep indoors .. 1 outdoors (eased). */
			float Outdoors = 1.f;
			/** To the nearest surf, metres along the ground (1e9: no sea), and the breakers' height, m. */
			float SeaDistM = 1e9f;
			float SurfHeightM = 0.f;
			/** 0..1 water under the listener (a pier's deck, a boat): the surf then is where the waves break, behind. */
			float OverWater = 0.f;
			/** To the town's centre, metres along the ground. */
			float TownDistM = 0.f;
			/** 0..1 how closed the crowns are overhead (a wood's canopy: no field crickets under it). */
			float Canopy = 0.f;
			/** To Akademgorodok's middle (Content/UI/map.json "academ", -240, 625), metres along the ground. */
			float AcademDistM = 1e9f;
		};

		/** Akademgorodok's lanes (map.json "academ", r 70 m): a campus among trees on the town's edge, its people indoors at
		 *  their benches: the town's murmur half as loud there (-6 dB), back to the town's own by 160 m out
		 *  (docs/audits/sound_places_1223.md: it was the market's to the decibel). */
		inline float CampusHush(float AcademDistM)
		{
			return 1.f - 0.5f * Ramp(160.f, 70.f, AcademDistM);
		}

		/** The town's own clock, 0 at dead of night .. 1 through the day: up from half past five, full by eight, an evening
		 *  that falls from eight (from nine in high summer, when the promenade is full till late) to a third by eleven,
		 *  and the last of it gone by one. Continuous through midnight (the small hours belong to the evening before). */
		inline float TownActivity(float Hour, float DayOfYear)
		{
			float H = std::fmod(Hour, 24.f);
			H = H < 0.f ? H + 24.f : H;
			const bool bSmall = H < 4.f;
			const float Hx = bSmall ? H + 24.f : H;
			const float Summer = Ramp(130.f, 165.f, DayOfYear) * (1.f - Ramp(235.f, 260.f, DayOfYear));
			const float Up = bSmall ? 1.f : Ramp(5.5f, 8.f, H);
			const float Down = 1.f - 0.67f * Ramp(20.f + Summer, 23.f + Summer, Hx);
			const float Late = 1.f - Ramp(23.f + 0.5f * Summer, 25.f + 0.5f * Summer, Hx);
			return Up * Down * Late;
		}

		/** The town's far murmur (the `town_far` loop, "a small town heard from a hill"), 0..1 of its full level: the
		 *  town's clock, round the town (full in its streets, within ~350 m of its centre; half by 750 m; gone past ~1.8 km:
		 *  the club's hill hears it, the North does not), stepping back near the surf
		 *  (which covers it), fewer people out in heavy rain, dulled by a fog, outdoors only. */
		inline float TownMurmur(const FDayInput& In)
		{
			// in its own streets (within ~350 m of the centre: the town's 260 m and the terraces' ends) all of it; out past
			// them half (-6 dB by 750 m: the woods behind the Aton coast, the orchard, the spring's ravine, the club's hill
			// were the market's to the decibel, docs/audits/sound_places_1223.md); gone past ~1.8 km
			const float Near = Ramp(1800.f, 700.f, In.TownDistM) * (1.f - 0.5f * Ramp(350.f, 750.f, In.TownDistM));
			const float Surf = 0.45f + 0.55f * Ramp(60.f, 350.f, In.SeaDistM);
			const float Wet = 1.f - 0.45f * Ramp(0.5f, 6.f, In.Rain);
			// a thick fog swallows the far town too (the bed's hush dulls its own far sounds the same way)
			const float Mist = 1.f - 0.3f * Clamp01(In.Fog);
			return TownActivity(In.Hour, In.DayOfYear) * Near * Surf * Wet * Mist * CampusHush(In.AcademDistM) * Clamp01(In.Outdoors);
		}

		/** Field crickets, 0..1 of the chorus: summer (mid-June .. mid-September) evenings and nights, dry, not in a strong
		 *  wind (they fall silent and the wind would cover them), not on the wet sand at the water's edge or a pier, hardly
		 *  under a wood's closed crowns; a
		 *  seeded night from 0.6 to 1 of them. (The bed itself keeps them to over 11-15 C.) */
		inline float CricketChorus(const FDayInput& In)
		{
			const float Season = Ramp(155.f, 175.f, In.DayOfYear) * (1.f - Ramp(245.f, 265.f, In.DayOfYear));
			const float Dark = Ramp(4.f, -6.f, In.SunDeg);
			const float Dry = 1.f - Clamp01(In.Rain);
			const float Calm = 1.f - Ramp(4.5f, 9.f, In.WindEar);
			const float Ground = Ramp(12.f, 50.f, In.SeaDistM);
			// field crickets live in the open grass: a wood's floor under closed crowns has none (its edge and clearings do)
			const float Open = 1.f - 0.85f * Ramp(0.45f, 0.9f, In.Canopy);
			// the night is the evening's: the small hours keep the evening's draw
			const int Night = In.DayIndex - (In.Hour < 12.f ? 1 : 0);
			const float Tonight = 0.6f + 0.4f * DayNoise(Night, 0xC41C3Bu);
			return Season * Dark * Dry * Calm * Ground * Open * (1.f - Clamp01(In.OverWater)) * Tonight;
		}

		/** How often each far one-shot comes, per minute. */
		struct FFarRates
		{
			float ShipHorn = 0.f;
			float Foghorn = 0.f;
			float Buoy = 0.f;
			float DogFar = 0.f;
		};

		inline FFarRates FarRates(const FDayInput& In)
		{
			FFarRates R;
			const bool bSea = In.SeaDistM < 1e8f;
			// a ship out at sea now and then, day and night
			R.ShipHorn = bSea ? 0.12f * Ramp(2500.f, 600.f, In.SeaDistM) : 0.f;
			// ships feeling their way in the fog (the lighthouse's own signal is the bed's: FogSignal)
			R.Foghorn = bSea && In.SeaDistM < 3000.f ? 0.2f * Ramp(0.4f, 0.8f, In.Fog) : 0.f;
			// the bell buoy rocked by the waves, heard near the water (three takes: at most six of each an hour)
			R.Buoy = bSea && In.SeaDistM < 400.f ? 0.3f * Ramp(0.15f, 0.6f, In.SurfHeightM) * Ramp(400.f, 80.f, In.SeaDistM) : 0.f;
			// dogs answering each other across the valley at night: most in the evening, half as often in the small hours,
			// some nights restless, some hardly at all; quiet in the rain, lost in a gale
			float H = std::fmod(In.Hour, 24.f);
			H = H < 0.f ? H + 24.f : H;
			const float Small = H < 12.f ? Ramp(0.5f, 2.f, H) * (1.f - Ramp(3.5f, 5.f, H)) : 0.f;
			const int Night = In.DayIndex - (H < 12.f ? 1 : 0);
			const float Tonight = 0.3f + 0.95f * DayNoise(Night, 0xD06u);
			R.DogFar = 0.3f * Ramp(0.f, -8.f, In.SunDeg) * (1.f - 0.5f * Small) * Tonight * Clamp01(In.Outdoors)
				* (1.f - Ramp(1.f, 5.f, In.Rain)) * (1.f - Ramp(7.f, 13.f, In.WindEar));
			return R;
		}

		/** The market's morning crowd, 0..1: the sellers set out from seven, the buyers come from half past seven, the
		 *  busiest till noon, packed up by two; the weekend's market full, a weekday's half, the winter's thinner, fewer
		 *  people in heavy rain (the shell keeps them dry, the walk there doesn't). DayOfWeek 0 Monday .. 6 Sunday. */
		inline float MarketCrowd(const FDayInput& In, int DayOfWeek)
		{
			float H = std::fmod(In.Hour, 24.f);
			H = H < 0.f ? H + 24.f : H;
			const float Open = Ramp(6.75f, 8.25f, H) * (1.f - Ramp(12.5f, 14.f, H));
			const float Day = DayOfWeek >= 5 ? 1.f : 0.5f;
			const float Cold = std::fmax(Ramp(300.f, 330.f, In.DayOfYear), 1.f - Ramp(60.f, 90.f, In.DayOfYear));
			const float Winter = 1.f - 0.4f * Cold;
			const float Wet = 1.f - 0.5f * Ramp(1.f, 6.f, In.Rain);
			return Open * Day * Winter * Wet * Clamp01(In.Outdoors);
		}

		/** Where the feet are, for the steps' ground (GroundOf). */
		struct FGroundInput
		{
			/** Something built or placed underfoot (a slab, a deck, a boardwalk, a step), not the land's own ground. */
			bool bBuilt = false;
			/** Built: what it is made of, an EGround, or -1 not known (paving: most built ground outdoors is concrete or stone). */
			int BuiltAs = -1;
			/** The land's own: the terrain's masks there, 0..1 (ULyudTerrainMask: the forest floor, meadow grass, dune grass). */
			float ForestFloor = 0.f, Grass = 0.f, DuneGrass = 0.f;
			/** The feet over the highest water there is (the datum: the beach lies within a couple of metres of it) and over
			 *  the sea's wet line (the highest the water stood in the last hour), m, and to the water's edge now, m. */
			float OverHighWaterM = 10.f;
			float OverWetLineM = 10.f;
			float SeaDistM = 1e9f;
		};

		/** The ground underfoot outdoors (EGround). The land's own: below the wet line or in the swash wet sand; on the
		 *  dunes or bare ground within ~2.5 m of high water (the beach, the tidal flat, whatever the tide) dry sand; the
		 *  woods' floor; a meadow's grass; else a track's earth. */
		inline int GroundOf(const FGroundInput& In)
		{
			if (In.bBuilt)
			{
				return In.BuiltAs >= 0 && In.BuiltAs < NumGrounds ? In.BuiltAs : GroundPaving;
			}
			const bool bOpen = In.Grass < 0.3f && In.ForestFloor < 0.3f;
			const bool bBeach = In.OverHighWaterM < 2.5f;
			if (bOpen && (In.OverWetLineM < 0.2f || (bBeach && In.SeaDistM < 5.f)))
			{
				return GroundWetSand;
			}
			if (In.DuneGrass > 0.15f || (bOpen && bBeach))
			{
				return GroundSand;
			}
			if (In.ForestFloor > 0.35f)
			{
				return GroundLitter;
			}
			if (In.Grass > 0.3f)
			{
				return GroundGrass;
			}
			return GroundEarth;
		}

		/** The leaves' season 0..1 (they open in May, mostly down by mid-November, a few dry ones stay) and how dry they are. */
		inline float LeafSeason(float DayOfYear)
		{
			return Ramp(120.f, 145.f, DayOfYear) * (1.f - 0.85f * Ramp(295.f, 320.f, DayOfYear));
		}

		inline float LeafDry(float DayOfYear)
		{
			return Ramp(240.f, 300.f, DayOfYear);
		}

		/**
		 * The nearest point round (X, Y), all in cm, where Hit(X, Y) holds (the game's: water deeper than a hand; standing
		 * over water, where it shoals enough for the waves to break): rings of points out to 2.56 km, then, along each ray
		 * of the first ring with a hit, the edge itself by halving between that ring and the one inside it, and the nearest
		 * of those edges. (Taking the ring's radius, as the search did, put the surf at 3, 6, 12 .. 384 m whatever the real
		 * distance, so walking toward the sea it came nearer in steps of up to 5 dB, and at whichever ray of that ring
		 * happened to be first, up to ~45 degrees off the nearest water.) At most 32 x 6 more lookups, once a second.
		 * False when nothing in reach.
		 */
		template <typename FHitFn>
		bool FindShore(float X, float Y, FHitFn&& Hit, float& OutX, float& OutY)
		{
			static const float Rings[] = { 3.f, 6.f, 12.f, 24.f, 48.f, 96.f, 192.f, 384.f, 768.f, 1536.f, 2560.f };
			float Inner = 0.f;
			for (const float RingM : Rings)
			{
				const float Radius = RingM * 100.f;
				const int Count = RingM < 50.f ? 16 : 32;
				float Best = 1e30f;
				for (int K = 0; K < Count; K++)
				{
					const float A = 2.f * 3.14159265358979f * float(K) / float(Count);
					const float Cx = std::cos(A), Cy = std::sin(A);
					if (!Hit(X + Cx * Radius, Y + Cy * Radius))
					{
						continue;
					}
					// the edge on this ray, between the ring inside (no hit at its points) and this one
					float Near = Inner, Far = Radius;
					for (int Step = 0; Step < 6; Step++)
					{
						const float Mid = 0.5f * (Near + Far);
						if (Hit(X + Cx * Mid, Y + Cy * Mid))
						{
							Far = Mid;
						}
						else
						{
							Near = Mid;
						}
					}
					if (Far < Best)
					{
						Best = Far;
						OutX = X + Cx * Far;
						OutY = Y + Cy * Far;
					}
				}
				if (Best < 1e29f)
				{
					return true;
				}
				Inner = Radius;
			}
			return false;
		}
	}
}

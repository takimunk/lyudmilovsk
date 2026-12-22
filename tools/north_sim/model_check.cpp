// Offline checks of Public/North/NorthModel.h (tools/north_sim/run.sh model): wake ranges with their margin, mud
// bubbles (timing, where they pop, how often), the camp fire's schedule, the vents' column heights.
#include "NorthModel.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace LyudNorthModel;

static int Fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); Fails++; } } while (0)

int main()
{
	// ranges: wakes inside 300 m, stays awake to 325, sleeps beyond
	const FRanges R;
	CHECK(!NextAwake(false, 310.f, R));
	CHECK(NextAwake(false, 290.f, R));
	CHECK(NextAwake(true, 320.f, R));
	CHECK(!NextAwake(true, 330.f, R));
	CHECK(NextNear(false, 60.f, R) && !NextNear(false, 75.f, R) && NextNear(true, 75.f, R));

	// bubbles: a minute of a pot at 30 Hz pops 15..60 times, never outside 70 % of the pool, scale in 0..1.1
	uint32_t Seed = 12345u;
	FBubble B;
	NewBubble(B, Seed);
	int Pops = 0;
	float MaxScale = 0.f;
	for (int I = 0; I < 30 * 60; I++)
	{
		if (StepBubble(B, 1.f / 30.f, Seed))
		{
			Pops++;
			CHECK(B.U * B.U + B.V * B.V <= 0.7f * 0.7f + 1e-4f);
		}
		const float S = BubbleScale(B);
		CHECK(S >= 0.f && S <= 1.1f);
		MaxScale = S > MaxScale ? S : MaxScale;
	}
	std::printf("bubbles: %d pops a minute, biggest %.2f\n", Pops, MaxScale);
	CHECK(Pops >= 15 && Pops <= 60);

	// the fire: lit at dusk, burns through midnight, out after OutHour, not by day, no flicker at the threshold
	CHECK(!FireScheduled(false, 10.f, 15.f, 2.f, 1.5f));
	CHECK(FireScheduled(false, 1.f, 21.f, 2.f, 1.5f));
	CHECK(FireScheduled(true, 2.5f, 21.f, 2.f, 1.5f));
	CHECK(!FireScheduled(false, 2.5f, 21.f, 2.f, 1.5f));
	CHECK(FireScheduled(true, -10.f, 0.5f, 2.f, 1.5f));
	CHECK(!FireScheduled(true, -10.f, 2.f, 2.f, 1.5f));
	CHECK(!FireScheduled(false, -5.f, 5.f, 2.f, 1.5f));

	// the hero's choice over a save and a load (ALyudCampfire: bScheduled, bHeroChose, bHeroLit are saved; a load starts a
	// fresh fire whose first schedule check may run before the record is restored, then OnGameLoaded): what he chose stays
	{
		struct FFire { bool bScheduled = false, bHeroChose = false, bHeroLit = false; };
		auto Check = [](FFire& F, float Alt, float Hour)
		{
			const bool bNow = FireScheduled(F.bScheduled, Alt, Hour, 2.f, 1.5f);
			if (bNow != F.bScheduled)
			{
				F.bScheduled = bNow;
				F.bHeroChose = false;
			}
		};
		auto Lit = [](const FFire& F) { return F.bHeroChose ? F.bHeroLit : F.bScheduled; };
		auto Load = [&](const FFire& Saved, float Alt, float Hour)
		{
			FFire Fresh;
			Check(Fresh, Alt, Hour);     // the fresh fire's first tick, before the record
			Fresh = Saved;               // the record restored
			Check(Fresh, Alt, Hour);     // the next check, two seconds on
			return Fresh;
		};
		// lit by day, saved, loaded at the same hour: still lit
		FFire Day;
		Check(Day, 10.f, 15.f);
		Day.bHeroChose = true;
		Day.bHeroLit = true;
		CHECK(Lit(Load(Day, 10.f, 15.f)));
		// put out in the evening with the sun in the threshold's band (2.5 deg, held lit by the schedule): still out
		FFire Eve;
		Check(Eve, 1.f, 21.f);
		Check(Eve, 2.5f, 21.f);
		CHECK(Eve.bScheduled);
		Eve.bHeroChose = true;
		Eve.bHeroLit = false;
		CHECK(!Lit(Load(Eve, 2.5f, 21.f)));
		// ... and it stays out as the sun sinks on (the schedule was already "lit" when he chose: no change to give way to)
		FFire Later = Load(Eve, 2.5f, 21.f);
		Check(Later, 1.f, 21.2f);
		CHECK(Later.bHeroChose && !Lit(Later));
		// and the schedule still takes over when the night ends
		FFire Night = Load(Eve, 2.5f, 21.f);
		Check(Night, -10.f, 2.f);
		CHECK(!Night.bHeroChose && !Lit(Night));
	}

	// the hero's choice while the fire sleeps (ALyudCampfire::CheckSchedule: looked at every 2 s while the hero is within
	// ~300 m, and on waking; asleep nobody looks). A sun model by the hour (dark 20:00..06:00), the clock in hours.
	{
		auto SunAlt = [](double T) { const double H = std::fmod(T, 24.0); return (H >= 20.0 || H < 6.0) ? -5.f : 10.f; };
		auto HourOf = [](double T) { return (float)std::fmod(T, 24.0); };
		struct FFire { bool bScheduled = false, bHeroChose = false, bHeroLit = false; double SeenAt = -1.0; float SeenHour = 0.f; };
		// bOld: the rule before (only a look that differs from the last one gives way; waking only took the schedule)
		auto Look = [&](FFire& F, double T, bool bOld, bool bWaking)
		{
			const bool bNow = FireScheduled(F.bScheduled, SunAlt(T), HourOf(T), 2.f, 1.5f);
			if (bOld)
			{
				if (bNow != F.bScheduled && !bWaking)
				{
					F.bHeroChose = false;
				}
			}
			else if (bNow != F.bScheduled || (F.SeenAt >= 0.0 && FireScheduleChanged(F.bScheduled, bNow, F.SeenHour, T - F.SeenAt, 1.5f)))
			{
				F.bHeroChose = false;
			}
			F.bScheduled = bNow;
			F.SeenAt = T;
			F.SeenHour = HourOf(T);
		};
		auto Lit = [](const FFire& F) { return F.bHeroChose ? F.bHeroLit : F.bScheduled; };
		// near the fire from Start to Leave (a look every 2 s), away until Back (asleep), then near again
		auto Play = [&](double Choose, bool bLitByHero, double Leave, double Back, bool bOld)
		{
			FFire F;
			bool bChosen = false;
			for (double T = Choose - 0.1; T <= Leave; T += 2.0 / 3600.0)
			{
				Look(F, T, bOld, false);
				if (T >= Choose && !bChosen)
				{
					bChosen = true;
					F.bHeroChose = true;
					F.bHeroLit = bLitByHero;
				}
			}
			Look(F, Back, bOld, true);
			return F;
		};
		// lit at 15:00, off to town, back at 15:00 the next day: the evening and the night went by, so it is out by now
		CHECK(Lit(Play(15.0, true, 15.2, 39.0, true)));            // (before: still burning a day later)
		CHECK(!Lit(Play(15.0, true, 15.2, 39.0, false)));
		// put out at 22:00, back at 22:00 the next night: the night's end and the next dusk went by, so it burns
		CHECK(!Lit(Play(22.0, false, 22.2, 46.0, true)));          // (before: still out, the camp dark at night)
		CHECK(Lit(Play(22.0, false, 22.2, 46.0, false)));
		// put out at 22:00, back at 23:30 the same night: nothing changed, still out
		CHECK(!Lit(Play(22.0, false, 22.2, 23.5, false)));
		// lit at 15:00, back at 18:00 (before dusk): nothing changed, still burning
		CHECK(Lit(Play(15.0, true, 15.2, 18.0, false)));
		// lit at 03:00 (out by the schedule), back at 14:00 the same day: nothing changed, still burning
		CHECK(Lit(Play(27.0, true, 27.2, 38.0, false)));
		// ... and back at 03:00 the next night: the evening went by whole, out with the schedule
		CHECK(!Lit(Play(27.0, true, 27.2, 51.0, false)));
		// a night slept through by the fire (awake, the clock jumping 8 h in one look): put out at 23:00, up at 07:00 and
		// back at 21:00 the next evening: burning (the choice went at 01:30 while he slept)
		{
			FFire F;
			Look(F, 23.0, false, false);
			F.bHeroChose = true;
			F.bHeroLit = false;
			Look(F, 31.0, false, false);
			CHECK(!F.bHeroChose && !Lit(F));
			Look(F, 45.0, false, false);
			CHECK(Lit(F));
		}
		// the plain rule: two looks 2 s apart give way exactly when they differ
		CHECK(!FireScheduleChanged(true, true, 23.f, 2.0 / 3600.0, 1.5f));
		CHECK(!FireScheduleChanged(false, false, 15.f, 2.0 / 3600.0, 1.5f));
		CHECK(FireScheduleChanged(true, false, 1.49f, 2.0 / 3600.0, 1.5f));
		CHECK(!FireScheduleChanged(false, false, 3.f, -5.0, 1.5f));
	}

	// vents: the jet alone 6..15 m over the sizes north.json uses (0.7..1.8)
	for (float S = 0.7f; S <= 1.81f; S += 0.1f)
	{
		const float H = VentColumnM(S);
		CHECK(H >= 6.f && H <= 15.f);
	}
	std::printf("vent column %.1f m (size 0.7) .. %.1f m (size 1.8)\n", VentColumnM(0.7f), VentColumnM(1.8f));
	CHECK(SteamDensity(15.f, 0.6f) > 0.99f && SteamDensity(15.f, 0.6f) < 1.01f);
	CHECK(SteamDensity(-5.f, 1.f) > 2.f);
	CHECK(HotRadiusM(3, 3.2f) > 2.9f && HotRadiusM(3, 3.2f) < 3.2f);

	std::printf(Fails ? "north model: %d FAILED\n" : "north model: ok\n", Fails);
	return Fails ? 1 : 0;
}

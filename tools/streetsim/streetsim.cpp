// The street's day by the weather and the season (Private/People/StreetLifeModel.h, docs/street_life.md), outside the engine.
//   tools/streetsim/run.sh        the checks, then a year of the conditions' days (how many days each scene has)
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/StreetLifeModel.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace LyudStreet;

static int Failures = 0;
#define CHECK(Cond, ...) do { if (!(Cond)) { Failures++; std::printf("FAIL: "); } else std::printf("  ok: "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static bool On(uint32_t B, ECond C) { return (B & C) != 0; }

// a made-up climate: the day's warmest at 15, the year's at the end of July; rain on the days the die says, from RainFrom
struct FClimate
{
	float Mean = 12.f, Swing = 11.f, Daily = 4.f;
	float Wind = 4.f;
	float RainFrom = -1.f, RainTo = -1.f;
	float Cloud = 0.3f;
	FSky At(int DayOfYear, float H) const
	{
		FSky S;
		S.TempC = Mean + Swing * std::cos((DayOfYear - 205) * 2.f * 3.14159f / 365.f) + Daily * std::cos((H - 15.f) * 3.14159f / 12.f);
		S.Cloud = Cloud;
		S.Rain = (RainFrom >= 0.f && H >= RainFrom && H < RainTo) ? 1.5f : 0.f;
		S.Snow = S.TempC < 0.f ? 1.f : 0.f;
		S.Wind = Wind;
		return S;
	}
};

static int DayOfYear(int M, int D)
{
	static const int Cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	return Cum[M - 1] + D;
}

static uint32_t At(const FClimate& K, int Y, int M, int D, float H, FDayPlan* Out = nullptr, bool bFestival = false)
{
	const int Wd = WeekdayOf(Y, M, D), Doy = DayOfYear(M, D);
	const FDayPlan P = PlanDay(Y, M, D, Wd, [&](float Hh) { return K.At(Doy, Hh); });
	if (Out) *Out = P;
	FNow N;
	N.Year = Y; N.Month = M; N.Day = D; N.Weekday = Wd; N.Hour = H;
	N.Sky = K.At(Doy, H);
	N.bFestival = bFestival;
	return Conditions(N, P);
}

int main()
{
	std::printf("the street's conditions (StreetLifeModel.h):\n");
	// the calendar
	CHECK(WeekdayOf(2026, 11, 27) == 4, "27 November 2026 is a Friday (%d)", WeekdayOf(2026, 11, 27));
	CHECK(WeekdayOf(2026, 10, 20) == 1, "the game's first day, 20 October 2026, is a Tuesday (%d)", WeekdayOf(2026, 10, 20));
	CHECK(SubbotnikDay(2027) == 17 && WeekdayOf(2027, 4, SubbotnikDay(2027)) == 5, "the subbotnik of 2027: Saturday 17 April (%d)", SubbotnikDay(2027));
	for (int Y = 2026; Y <= 2040; Y++)
	{
		const int D = SubbotnikDay(Y);
		if (WeekdayOf(Y, 4, D) != 5 || D < 15 || D > 21) { CHECK(false, "the subbotnik of %d is the third Saturday (%d April)", Y, D); }
	}
	CHECK(CondIndex("street_hot") == 0 && CondIndex("trunks_white") == 10 && CondIndex("nope") == -1, "condition names and indices agree");

	FClimate Summer;     // ~27 C in a July afternoon
	Summer.Mean = 14.f; Summer.Swing = 10.f;
	FDayPlan P;
	// the barrel and the cart
	uint32_t B = At(Summer, 2027, 7, 24, 14.f, &P);
	CHECK(P.bHotDay && On(B, Hot), "a hot July Saturday at 14: the barrel is out (%.1f C)", P.HotMax);
	CHECK(!On(At(Summer, 2027, 7, 24, 9.5f), Hot) && !On(At(Summer, 2027, 7, 24, 19.2f), Hot), "not before ten nor after seven");
	FClimate Shower = Summer; Shower.RainFrom = 15.f; Shower.RainTo = 15.5f;
	CHECK(On(At(Shower, 2027, 7, 24, 14.f), Hot) && !On(At(Shower, 2027, 7, 24, 15.2f), Hot) && On(At(Shower, 2027, 7, 24, 16.f), Hot),
		"a shower at three: packed up while it lasts, out again after");
	CHECK(!On(At(Summer, 2027, 10, 2, 14.f), Hot), "October: no barrel, whatever the weather");
	FClimate Cool = Summer; Cool.Mean = 6.f;
	CHECK(!On(At(Cool, 2027, 7, 24, 14.f, &P), Hot), "a cool July day (%.1f C): no barrel", P.HotMax);
	FClimate WetNoon = Summer; WetNoon.RainFrom = 13.f; WetNoon.RainTo = 15.f;
	CHECK(!At(WetNoon, 2027, 7, 24, 11.f, &P) || !P.bHotDay, "a hot day with rain at two in the forecast: the barrel stays in");
	// the washing
	FClimate Fine = Summer;
	At(Fine, 2027, 6, 7, 9.f, &P);     // a Monday
	CHECK(P.bHang && P.TakeAt == (P.HotMax > 22.f ? 17.f : 18.f), "a fine wash-day Monday: the washing goes up, in at %.2f", P.TakeAt);
	CHECK(On(At(Fine, 2027, 6, 7, 9.2f), LaundryHang) && On(At(Fine, 2027, 6, 7, 12.f), LaundryOut) && !On(At(Fine, 2027, 6, 7, 12.f), LaundryHang),
		"hung at nine, on the line at noon");
	FClimate Later = Fine; Later.RainFrom = 14.f; Later.RainTo = 16.f;
	At(Later, 2027, 6, 7, 9.f, &P);
	CHECK(P.bHang && std::fabs(P.TakeAt - 13.25f) < 0.01f, "rain at two: taken in at a quarter past one (%.2f)", P.TakeAt);
	CHECK(On(At(Later, 2027, 6, 7, 13.3f), LaundryTake) && On(At(Later, 2027, 6, 7, 13.3f), LaundryOut) && !On(At(Later, 2027, 6, 7, 14.5f), LaundryOut),
		"being taken in at 13:20, gone by the rain");
	FClimate WetMorning = Fine; WetMorning.RainFrom = 8.f; WetMorning.RainTo = 10.f;
	At(WetMorning, 2027, 6, 7, 9.f, &P);
	CHECK(!P.bHang && !On(At(WetMorning, 2027, 6, 7, 12.f), LaundryOut), "a wet morning: no washing out today");
	CHECK(!PlanDay(2027, 6, 8, WeekdayOf(2027, 6, 8), [&](float H) { return Fine.At(DayOfYear(6, 8), H); }).bHang, "Tuesday is not a wash day");
	CHECK(!PlanDay(2027, 12, 6, WeekdayOf(2027, 12, 6), [&](float H) { return Fine.At(DayOfYear(12, 6), H); }).bHang, "nor any day in December");
	// the yards
	CHECK(On(At(Fine, 2027, 6, 8, 11.f), Grannies) && !On(At(Fine, 2027, 6, 8, 14.f), Grannies) && On(At(Fine, 2027, 6, 8, 17.f), Grannies),
		"the grandmothers: late morning and evening, not in the heat of the day");
	CHECK(On(At(Fine, 2027, 6, 8, 19.f), Dominoes) && !On(At(Fine, 2027, 6, 8, 16.f), Dominoes) && !On(At(Fine, 2027, 6, 8, 22.f), Dominoes),
		"dominoes: from half past five to half past nine");
	FClimate Rainy = Fine; Rainy.RainFrom = 0.f; Rainy.RainTo = 24.f;
	CHECK(!On(At(Rainy, 2027, 6, 8, 19.f), Dominoes) && !On(At(Rainy, 2027, 6, 8, 11.f), Grannies), "not in the rain");
	// the seasons
	FClimate Autumn = Fine;
	CHECK(On(At(Autumn, 2027, 10, 12, 9.f), Raking) && On(At(Autumn, 2027, 10, 12, 15.f), LeafPiles) && !On(At(Autumn, 2027, 10, 12, 15.f), Raking),
		"October: raked in the morning, the piles lie till evening");
	CHECK(!On(At(Autumn, 2027, 8, 12, 9.f), Raking) && !On(At(Autumn, 2027, 11, 20, 9.f), Raking), "not in August, not after mid-November");
	const int Sd = SubbotnikDay(2027);
	CHECK(On(At(Fine, 2027, 4, Sd, 10.f), Subbotnik) && !On(At(Fine, 2027, 4, Sd, 14.f), Subbotnik) && !On(At(Fine, 2027, 4, Sd - 7, 10.f), Subbotnik),
		"the subbotnik: that Saturday's morning only");
	CHECK(!On(At(Fine, 2027, 4, Sd, 9.5f), TrunksWhite) && On(At(Fine, 2027, 4, Sd, 10.5f), TrunksWhite) && On(At(Fine, 2027, 8, 1, 12.f), TrunksWhite)
		&& !On(At(Fine, 2027, 11, 5, 12.f), TrunksWhite) && !On(At(Fine, 2027, 4, Sd - 1, 12.f), TrunksWhite), "the trunks white from the subbotnik to October");
	CHECK(On(At(Fine, 2027, 6, 1, 6.f), Sweep) && !On(At(Fine, 2027, 1, 12, 6.f), Sweep), "the dawn sweep in June, not in January");

	// the promenade's summer evenings (docs/promenade.md): 2027-07-16 is a Friday, 07-18 a Sunday, 07-14 a Wednesday
	CHECK(WeekdayOf(2027, 7, 16) == 4 && WeekdayOf(2027, 7, 18) == 6, "16 July 2027 is a Friday, the 18th a Sunday");
	CHECK(CondIndex("prom_evening") == 11 && CondIndex("hall_dances") == 14 && NumConds <= 32, "the promenade's conditions fit the game's forces (32)");
	CHECK(On(At(Fine, 2027, 7, 14, 20.f), PromEvening) && !On(At(Fine, 2027, 7, 14, 17.f), PromEvening) && !On(At(Fine, 2027, 7, 14, 23.f), PromEvening),
		"a fine July evening: the promenade from half past six to half past ten");
	CHECK(!On(At(Fine, 2027, 10, 6, 20.f), PromEvening) && !On(At(Fine, 2027, 5, 10, 20.f), PromEvening) && On(At(Fine, 2027, 9, 10, 19.f), PromEvening),
		"its season: not in October nor early May, still on 10 September");
	{
		FClimate WetEve = Fine;
		WetEve.RainFrom = 19.5f; WetEve.RainTo = 21.f;
		CHECK(!On(At(WetEve, 2027, 7, 14, 20.f), PromEvening) && On(At(WetEve, 2027, 7, 14, 21.5f), PromEvening), "the promenade empties in the rain, fills after it");
		At(WetEve, 2027, 7, 16, 12.f, &P);
		CHECK(!P.bDanceEve && !On(At(WetEve, 2027, 7, 16, 22.f), PromDances),
			"rain at eight in the Friday's forecast: the dance on the square is called off for the whole evening");
		FClimate WetSunday = Fine;
		WetSunday.RainFrom = 14.5f; WetSunday.RainTo = 16.5f;
		At(WetSunday, 2027, 7, 18, 12.f, &P);
		CHECK(!P.bBandDay && !On(At(WetSunday, 2027, 7, 18, 16.8f), PromBand), "a wet Sunday afternoon: no band");
	}
	At(Fine, 2027, 7, 16, 12.f, &P);
	CHECK(P.bDanceEve && On(At(Fine, 2027, 7, 16, 19.5f), PromDances) && On(At(Fine, 2027, 7, 17, 22.5f), PromDances)
		&& !On(At(Fine, 2027, 7, 16, 18.5f), PromDances) && !On(At(Fine, 2027, 7, 16, 23.1f), PromDances), "a dry July Friday and Saturday: dances from seven to eleven");
	CHECK(!On(At(Fine, 2027, 7, 14, 20.f), PromDances) && !On(At(Fine, 2027, 7, 18, 20.f), PromDances), "not on a Wednesday or a Sunday");
	CHECK(On(At(Fine, 2027, 5, 28, 20.f), PromDances) && On(At(Fine, 2027, 9, 3, 20.f), PromDances) && !On(At(Fine, 2027, 5, 21, 20.f), PromDances)
		&& !On(At(Fine, 2027, 9, 10, 20.f), PromDances), "the dance season: from 25 May to 5 September");
	{
		FClimate Shower = Fine;
		Shower.RainFrom = 21.f; Shower.RainTo = 21.5f;
		CHECK(On(At(Shower, 2027, 7, 16, 20.5f), PromDances) && !On(At(Shower, 2027, 7, 16, 21.2f), PromDances) && On(At(Shower, 2027, 7, 16, 21.8f), PromDances),
			"a shower the forecast missed: the floor empties while it lasts");
	}
	CHECK(On(At(Fine, 2027, 7, 18, 15.5f), PromBand) && !On(At(Fine, 2027, 7, 18, 14.5f), PromBand) && !On(At(Fine, 2027, 7, 18, 17.2f), PromBand)
		&& !On(At(Fine, 2027, 7, 17, 15.5f), PromBand) && !On(At(Fine, 2027, 5, 30, 15.5f), PromBand) && On(At(Fine, 2027, 8, 29, 15.5f), PromBand),
		"the band: Sundays of June to August, three to five");
	CHECK(On(At(Fine, 2027, 5, 28, 20.f), HallDances) && !On(At(Fine, 2027, 7, 16, 20.f), HallDances) && On(At(Fine, 2027, 9, 3, 20.f), HallDances)
		&& On(At(Fine, 2027, 1, 15, 20.f), HallDances), "the hall's dances: all the year but June to August (both floors at the season's turns)");

	// the fair's rides and the weekend fair on the promenade (docs/weekend_fair.md): 2027-07-16 is a Friday, 2027-01-15 too
	CHECK(CondIndex("fair_rides") == 15 && CondIndex("wfair_setup") == 16 && CondIndex("wfair_out") == 17 && CondIndex("wfair_open") == 18
		&& CondIndex("wfair_eve") == 19 && CondIndex("wfair_fireworks") == 20 && NumConds == 21, "the fair's conditions have their places");
	CHECK(On(At(Fine, 2027, 7, 14, 12.f), FairRides) && On(At(Fine, 2027, 7, 14, 20.5f), FairRides) && !On(At(Fine, 2027, 7, 14, 21.2f), FairRides),
		"the fair's own rides: a July Wednesday from ten to nine");
	CHECK(!On(At(Fine, 2027, 10, 6, 12.f), FairRides) && On(At(Fine, 2027, 10, 9, 12.f), FairRides) && !On(At(Fine, 2027, 10, 9, 19.5f), FairRides),
		"in October only on Saturday and Sunday, till seven");
	CHECK(!On(At(Fine, 2027, 7, 16, 16.5f), WfairOut) && On(At(Fine, 2027, 7, 16, 17.5f), WfairOut) && On(At(Fine, 2027, 7, 16, 17.5f), WfairSetup)
		&& !On(At(Fine, 2027, 7, 16, 20.5f), WfairSetup) && On(At(Fine, 2027, 7, 16, 23.5f), WfairOut) && !On(At(Fine, 2027, 7, 16, 19.f), WfairOpen),
		"the weekend fair comes on Friday at five, is put up by eight, stands through the night, is not open yet");
	CHECK(On(At(Fine, 2027, 7, 17, 3.f), WfairOut) && !On(At(Fine, 2027, 7, 17, 9.5f), WfairOpen) && On(At(Fine, 2027, 7, 17, 10.5f), WfairOpen)
		&& On(At(Fine, 2027, 7, 17, 21.5f), WfairOpen) && !On(At(Fine, 2027, 7, 17, 22.2f), WfairOpen), "open on Saturday from ten to ten");
	CHECK(On(At(Fine, 2027, 7, 18, 20.5f), WfairOpen) && !On(At(Fine, 2027, 7, 18, 21.2f), WfairOpen) && On(At(Fine, 2027, 7, 18, 22.f), WfairOut)
		&& !On(At(Fine, 2027, 7, 18, 22.7f), WfairOut) && !On(At(Fine, 2027, 7, 19, 12.f), WfairOut), "on Sunday till nine, gone by half past ten, no fair on Monday");
	CHECK(!On(At(Fine, 2027, 7, 17, 15.f), WfairEve) && On(At(Fine, 2027, 7, 17, 18.5f), WfairEve) && !On(At(Fine, 2027, 7, 17, 22.2f), WfairEve),
		"its evening: from three quarters of an hour before sunset to the closing");
	{
		FClimate Wet = Fine;
		Wet.RainFrom = 15.f; Wet.RainTo = 15.5f;
		CHECK(On(At(Wet, 2027, 7, 17, 14.f), WfairOpen) && !On(At(Wet, 2027, 7, 17, 15.2f), WfairOpen) && On(At(Wet, 2027, 7, 17, 15.2f), WfairOut)
			&& On(At(Wet, 2027, 7, 17, 16.f), WfairOpen), "a shower: the rides stop while it lasts, the tents stay");
		FClimate Pour = Fine;
		Pour.RainFrom = 9.f; Pour.RainTo = 20.f;
		At(Pour, 2027, 7, 17, 12.f, &P);
		CHECK(!P.bFairDay && !On(At(Pour, 2027, 7, 17, 20.5f), WfairOpen) && On(At(Pour, 2027, 7, 17, 20.5f), WfairOut), "rain all day long: it stands shut");
		FClimate Frost = Fine;
		Frost.Mean = -14.f; Frost.Swing = 6.f;
		At(Frost, 2027, 1, 16, 12.f, &P);
		CHECK(!P.bFairDay, "a hard frost (a January Saturday at its warmest under -6): shut");
		At(Fine, 2027, 1, 16, 12.f, &P);
		CHECK(P.bFairDay && On(At(Fine, 2027, 1, 16, 13.f), WfairOpen), "a mild January Saturday: open");
	}
	// the closing firework: Sunday 2027-07-18 from 20:45 for seven minutes, in a sky fit for it, never on a holiday
	{
		At(Fine, 2027, 7, 18, 12.f, &P);
		CHECK(P.bFireworks && !On(At(Fine, 2027, 7, 18, 20.7f), WfairFireworks) && On(At(Fine, 2027, 7, 18, 20.76f), WfairFireworks)
			&& On(At(Fine, 2027, 7, 18, 20.85f), WfairFireworks) && !On(At(Fine, 2027, 7, 18, 20.9f), WfairFireworks)
			&& On(At(Fine, 2027, 7, 18, 20.8f), WfairOpen), "a fine Sunday: the firework from 20:45 for seven minutes, the fair still open");
		CHECK(!On(At(Fine, 2027, 7, 17, 20.8f), WfairFireworks) && !On(At(Fine, 2027, 7, 16, 20.8f), WfairFireworks)
			&& !On(At(Fine, 2027, 7, 19, 20.8f), WfairFireworks), "not on Friday, Saturday or Monday");
		CHECK(!On(At(Fine, 2027, 7, 18, 20.8f, nullptr, true), WfairFireworks) && On(At(Fine, 2027, 7, 18, 20.8f, nullptr, true), WfairOpen),
			"a holiday on the Sunday: no fair firework (the fair itself stays open)");
		FClimate Wet = Fine;
		Wet.RainFrom = 20.5f; Wet.RainTo = 21.5f;
		At(Wet, 2027, 7, 18, 12.f, &P);
		CHECK(!P.bFireworks && !On(At(Wet, 2027, 7, 18, 20.8f), WfairFireworks), "rain forecast at 20:45: none");
		FClimate Late = Fine;
		Late.RainFrom = 20.8f; Late.RainTo = 21.f;
		At(Late, 2027, 7, 18, 12.f, &P);
		CHECK(!P.bFireworks && !On(At(Late, 2027, 7, 18, 20.76f), WfairFireworks), "a forecast of rain by its end: none, though its start is dry");
		FClimate Gale = Fine;
		Gale.Wind = 12.f;
		At(Gale, 2027, 7, 18, 12.f, &P);
		CHECK(P.bFairDay && !P.bFireworks && !On(At(Gale, 2027, 7, 18, 20.8f), WfairFireworks) && On(At(Gale, 2027, 7, 18, 20.8f), WfairOpen),
			"a strong wind: the fair open, no firework");
		FClimate Grey = Fine;
		Grey.Cloud = 0.95f;
		CHECK(!On(At(Grey, 2027, 7, 18, 20.8f), WfairFireworks), "overcast: none");
		FClimate Fresh = Fine;
		Fresh.Wind = 8.f;
		CHECK(On(At(Fresh, 2027, 7, 18, 20.8f), WfairFireworks), "a fresh breeze (8 m/s) is fine");
	}

	// a year of days: every scene comes and goes (none always on, none never)
	std::printf("a year (a fair climate, a shower every fifth afternoon, a wet morning every seventh):\n");
	static const int Len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int Days[NumConds] = {};
	for (int M = 1; M <= 12; M++)
		for (int D = 1; D <= Len[M - 1]; D++)
		{
			FClimate K = Fine;
			const int Doy = DayOfYear(M, D);
			if (Doy % 5 == 0) { K.RainFrom = 15.f; K.RainTo = 17.f; }
			if (Doy % 7 == 0) { K.RainFrom = 7.f; K.RainTo = 9.5f; }
			uint32_t Any = 0;
			for (float H = 0.f; H < 24.f; H += 0.25f) Any |= At(K, 2027, M, D, H);
			for (int I = 0; I < NumConds; I++) Days[I] += (Any >> I) & 1;
		}
	for (int I = 0; I < NumConds; I++)
	{
		std::printf("    %-14s %3d days\n", CondName(I), Days[I]);
		if (Days[I] == 0 || Days[I] == 365) CHECK(false, "%s comes and goes over the year (%d days)", CondName(I), Days[I]);
	}
	CHECK(Days[9] == 1, "one subbotnik a year (%d)", Days[9]);
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}

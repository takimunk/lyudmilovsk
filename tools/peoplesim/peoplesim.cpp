// The people's life outside the engine: behaviour checks and a day on the real map (CSV).
//   tools/peoplesim/run.sh test
//   tools/peoplesim/run.sh town | week          the town: a day and a night | a week of invariants (town_week.h)
//   tools/peoplesim/run.sh winter               winter play on the town (winter_people.h; also part of test)
//   tools/peoplesim/run.sh day [start_hour hours]
//   tools/peoplesim/run.sh trace <key> [start_hour hours]
//   tools/peoplesim/run.sh summary [start_hour hours [weekday]]
#include "WindModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleSim.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleManners.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Railway/RailRun.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <unordered_map>
#include <memory>
#include <set>
#include <sstream>
#include <string>

using namespace LyudPeople;

static const char* DataDir = "unreal/Lyudmilovsk/Content/PeopleData";
// the walk grid: run.sh points LYUD_ANIMALS_DIR at one it built when the checkout has only the grid's LFS pointer
static const char* AnimalsDir = std::getenv("LYUD_ANIMALS_DIR") && *std::getenv("LYUD_ANIMALS_DIR") ? std::getenv("LYUD_ANIMALS_DIR") : "unreal/Lyudmilovsk/Content/AnimalsData";
static const char* RailBuilt = "unreal/Lyudmilovsk/Content/Railway/railway_built.json";
static int Failures = 0;

#define CHECK(Cond, ...) do { if (Cond) { std::printf("  ok   "); } else { std::printf("  FAIL "); Failures++; } std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream SS;
	SS << F.rdbuf();
	return SS.str();
}

/** The sea railway's timetable on the sim's clock (seconds since a Monday midnight: whole days, as the game's). */
static LyudRail::FRun Rail;
static bool bRail = false;
/** The railway's clock minus the sim's (the game's life clock counts from the start date: negative before it). */
static double RailShift = 0.0;

static void AttachRail(FWorld& W)
{
	if (!bRail)
	{
		LyudRail::FRunParams P;
		std::string Err;
		static bool bSaid = false;      // (said once: the week loads the life a few times)
		if (!LyudRail::LoadParams(ReadFile(RailBuilt), P, Err))
		{
			if (bSaid)
			{
				return;
			}
			bSaid = true;
			std::printf("  (no railway timetable: %s; the train rides hidden for %.0f s)\n", Err.c_str(), W.Opt.TrainSeconds);
			return;
		}
		Rail.Build(P);
		bRail = true;
	}
	auto Dir = [](int A, int B) { return Rail.Params().Stops[B].S > Rail.Params().Stops[A].S ? 1 : -1; };
	W.TrainNext = [Dir](const std::string& From, const std::string& To, double Time, double& Doors)
	{
		const int A = Rail.FindStop(From), B = Rail.FindStop(To);
		const double When = A < 0 || B < 0 ? -1.0 : Rail.NextDoorsOpen(A, Dir(A, B), Time + RailShift);
		Doors = When - RailShift;
		return When >= 0.0;
	};
	W.TrainRide = [Dir](const std::string& From, const std::string& To)
	{
		const int A = Rail.FindStop(From), B = Rail.FindStop(To);
		return A < 0 || B < 0 ? -1.0 : Rail.RideSeconds(A, B, Dir(A, B));
	};
}

/** The game's clock: a new game starts on Tuesday 20 October 2026 at 16:00 (UGameCalendar::StartDate). */
struct FClock
{
	double Seconds = 0.0;       // since Monday 00:00 of that week
	void Set(FWorld& W) const
	{
		const double H = Seconds / 3600.0;
		W.Hour = (float)std::fmod(H, 24.0);
		W.Weekday = (int)std::fmod(std::floor(H / 24.0), 7.0);
		W.Week = (int)std::floor(H / 168.0);
		W.Time = Seconds;
		W.Sunrise = 7.75f;
		W.Sunset = 17.25f;
		W.bSunUp = W.Hour > W.Sunrise && W.Hour < W.Sunset;
		W.SunYaw = W.Hour < 12.f ? 0.f : 30.f;     // map X is west: the sun sets over the sea
	}
	static FClock At(int Weekday, float Hour) { FClock C; C.Seconds = (Weekday * 24.0 + Hour) * 3600.0; return C; }
};

/** A small made-up town: eight houses of flats, the library, the club, a bench, the square, a lookout, two stations, town. */
static std::string TestPlaces()
{
	const int Houses = 8;     // four flats each: room for every household of people.json (25 now) and a few more
	std::string S = "{\"stairs\": [";
	for (int H = 0; H < Houses; H++)
	{
		char B[512];
		std::snprintf(B, sizeof B, "%s{\"id\": \"h%d.s0\", \"house\": \"H%d\", \"street\": [%d, 0, 0], \"floors\": [{\"floor\": 0, \"path\": [[%d, 2, 0], [%d, 4, 0]]}, {\"floor\": 1, \"path\": [[%d, 2, 0], [%d, 4, 3], [%d, 4, 3.8]]}]}",
			H ? ", " : "", H, H, H * 40, H * 40, H * 40, H * 40, H * 40, H * 40);
		S += B;
	}
	S += "], \"flats\": [";
	bool bFirst = true;
	for (int H = 0; H < Houses; H++)
	{
		for (int F = 0; F < 2; F++)
		{
			for (int Side = 0; Side < 2; Side++)
			{
				const float X = H * 40 + (Side ? 3.f : -3.f), Z = F * 3.8f;
				char B[2048];
				std::snprintf(B, sizeof B,
					"%s{\"id\": \"H%d-%d\", \"house\": \"H%d\", \"stair\": \"h%d.s0\", \"floor\": %d, \"number\": %d, \"door\": [%.1f, 4, %.1f],"
					" \"rooms\": [{\"kind\": \"bedroom\", \"center\": [%.1f, 8, %.1f], \"path\": [[%.1f, 6, %.1f], [%.1f, 8, %.1f]]},"
					" {\"kind\": \"kitchen\", \"center\": [%.1f, 12, %.1f], \"path\": [[%.1f, 6, %.1f], [%.1f, 12, %.1f]]},"
					" {\"kind\": \"living\", \"center\": [%.1f, 16, %.1f], \"path\": [[%.1f, 6, %.1f], [%.1f, 16, %.1f]]}],"
					" \"slots\": [{\"kind\": \"bed\", \"room\": 0, \"pos\": [%.1f, 9, %.1f], \"yaw\": 90, \"capacity\": 2, \"approach\": [%.1f, 8, %.1f], \"height\": 0.5},"
					" {\"kind\": \"bed\", \"room\": 0, \"pos\": [%.1f, 9, %.1f], \"yaw\": 90, \"approach\": [%.1f, 8, %.1f], \"height\": 0.5},"
					" {\"kind\": \"kitchen_seat\", \"room\": 1, \"pos\": [%.1f, 12.5, %.1f], \"yaw\": 0, \"approach\": [%.1f, 12, %.1f]},"
					" {\"kind\": \"kitchen_seat\", \"room\": 1, \"pos\": [%.1f, 13, %.1f], \"yaw\": 0, \"approach\": [%.1f, 12, %.1f]},"
					" {\"kind\": \"sofa\", \"room\": 2, \"pos\": [%.1f, 17, %.1f], \"yaw\": 0, \"capacity\": 2, \"approach\": [%.1f, 16, %.1f]},"
					" {\"kind\": \"desk_seat\", \"room\": 2, \"pos\": [%.1f, 15, %.1f], \"yaw\": 0, \"approach\": [%.1f, 16, %.1f]}]}",
					bFirst ? "" : ", ", H, F * 2 + Side + 1, H, H, F, F * 2 + Side + 1, X, Z,
					X, Z, X, Z, X, Z, X, Z, X, Z, X, Z, X, Z, X, Z, X, Z,
					X - 1, Z, X, Z, X + 1, Z, X, Z, X, Z, X, Z, X + 1, Z, X, Z, X, Z, X, Z, X - 1, Z, X, Z);
				S += B;
				bFirst = false;
			}
		}
	}
	S += "], \"places\": ["
		"{\"id\": \"library\", \"kind\": \"library\", \"door\": [20, -5, 0], \"path\": [[20, -8, 0]], \"slots\": ["
		"{\"kind\": \"read_seat\", \"pos\": [19, -10, 0], \"yaw\": 0, \"approach\": [19, -9, 0]}, {\"kind\": \"read_seat\", \"pos\": [21, -10, 0], \"yaw\": 180, \"approach\": [21, -9, 0]},"
		"{\"kind\": \"read_seat\", \"pos\": [19, -12, 0], \"yaw\": 0, \"approach\": [19, -11, 0]}], \"staff\": {\"kind\": \"staff_seat\", \"pos\": [20, -7, 0], \"yaw\": 90, \"approach\": [20, -7.5, 0]}},"
		"{\"id\": \"bench.0\", \"kind\": \"bench\", \"pos\": [10, -20, 0], \"slots\": [{\"kind\": \"bench\", \"pos\": [9.5, -20, 0], \"yaw\": 270, \"approach\": [9.5, -19.4, 0]}, {\"kind\": \"bench\", \"pos\": [10.5, -20, 0], \"yaw\": 270, \"approach\": [10.5, -19.4, 0]}]},"
		"{\"id\": \"square\", \"kind\": \"square\", \"pos\": [20, -25, 0]},"
		"{\"id\": \"lookout\", \"kind\": \"lookout\", \"pos\": [60, -60, 0], \"yaw\": 30},"
		"{\"id\": \"promenade.0\", \"kind\": \"promenade_bench\", \"pos\": [-40, -60, 0]},"
		"{\"id\": \"station_lower\", \"kind\": \"station_lower\", \"pos\": [0, -80, 0]},"
		"{\"id\": \"station_upper\", \"kind\": \"station_upper\", \"pos\": [100, -80, 0]},"
		"{\"id\": \"town\", \"kind\": \"town_square\", \"pos\": [-100, 0, 0]},"
		"{\"id\": \"lab2_gate\", \"kind\": \"lab\", \"pos\": [-60, 20, 0], \"slots\": [{\"kind\": \"stand\", \"pos\": [-60, 20, 0], \"capacity\": 24}]},"
		"{\"id\": \"kiosk\", \"kind\": \"shop\", \"pos\": [30, -15, 0], \"slots\": [{\"kind\": \"counter\", \"pos\": [30, -15, 0], \"yaw\": 90},"
		" {\"kind\": \"stand\", \"pos\": [29, -13.6, 0], \"yaw\": 270}, {\"kind\": \"stand\", \"pos\": [31, -13.6, 0], \"yaw\": 270}]},"
		"{\"id\": \"beach.0\", \"kind\": \"beach\", \"pos\": [-50, -70, 0]},"
		"{\"id\": \"rail_beach\", \"kind\": \"rail_stop\", \"stop\": \"beach\", \"pos\": [-60, -90, 0], \"way\": [[-62, -100, 0], [-64, -100, 1.5]],"
		" \"slots\": [{\"kind\": \"board\", \"pos\": [-70, -99, 1.5], \"yaw\": 90}, {\"kind\": \"board\", \"pos\": [-75, -99, 1.5], \"yaw\": 90}]},"
		"{\"id\": \"rail_island\", \"kind\": \"rail_stop\", \"stop\": \"island\", \"sea_island\": 1, \"pos\": [-2000, -95, 2], \"way\": [[-2002, -100, 2], [-2004, -100, 1.5]],"
		" \"slots\": [{\"kind\": \"board\", \"pos\": [-2010, -99, 1.5], \"yaw\": 90}, {\"kind\": \"board\", \"pos\": [-2015, -99, 1.5], \"yaw\": 90}]},"
		"{\"id\": \"island_0\", \"kind\": \"island_spot\", \"sea_island\": 1, \"pos\": [-2010, -130, 3]},"
		"{\"id\": \"island_1\", \"kind\": \"island_spot\", \"sea_island\": 1, \"pos\": [-2060, -120, 4]},"
		"{\"id\": \"island_2\", \"kind\": \"island_spot\", \"sea_island\": 1, \"pos\": [-1980, -150, 1]}"
		"], \"club\": {\"entry_path\": [[80, -40, 0], [80, -45, 0], [82, -50, 0]], \"seats\": [";
	for (int I = 0; I <= 13; I++)
	{
		char B[256];
		std::snprintf(B, sizeof B, "%s{\"index\": %d, \"pos\": [84, %d, 0], \"yaw\": 0, \"approach\": [82, %d, 0], \"path\": [[82, %d, 0]], \"height\": 0.47}",
			I ? ", " : "", I, -52 - I * 2, -52 - I * 2, -52 - I * 2);
		S += B;
	}
	S += "], \"vending\": [{\"kind\": \"vending\", \"pos\": [79, -47, 0], \"yaw\": 180}], \"booth\": {\"owner\": {\"kind\": \"booth\", \"pos\": [83, -46, 0], \"yaw\": 180, \"approach\": [82, -46, 0]}},"
		" \"hall_chair\": {\"kind\": \"chair\", \"pos\": [81, -47, 0], \"approach\": [81, -46.5, 0]}}}";
	return S;
}

static bool LoadTest(FWorld& W)
{
	if (!W.LoadPlaces(TestPlaces()) || !W.LoadActivities(ReadFile(std::string(DataDir) + "/activities.json"))
		|| !W.LoadPeople(ReadFile(std::string(DataDir) + "/people.json")))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return false;
	}
	W.AssignHomes();
	AttachRail(W);
	return true;
}

struct FWatch
{
	std::map<std::string, std::map<std::string, float>> ActMinutes;     // person -> activity -> minutes doing it
	std::map<std::string, int> Meals;
	std::map<std::string, float> HungerHigh;     // minutes with hunger > 0.95
	int Overbooked = 0;
	int Talks = 0;
	int Rides = 0;
	int TrainRides = 0;
	std::map<std::string, int> TrainBy;     // person -> train rides
	double LongestWait = 0.0;                // s on a platform
	std::map<std::string, double> GoingSince; // person -> when they set off (the longest way)
	double LongestWay = 0.0;
	std::string LongestWayWho;
	int NoWay = 0;
	std::map<std::string, int> BreakAct;    // ... and what the break was (the activity)
	std::map<std::string, double> BreakAt;  // person -> when their last break from a duty began
	int BreakLoops = 0;                     // breaks begun within ten minutes of the one before
	std::string BreakLoopWho;
	std::set<std::string> Seen;
};

static void Run(FWorld& W, FClock& C, float Hours, float Dt, FWatch& Watch, const std::function<void()>& Each = nullptr)
{
	for (double T = 0.0; T < Hours * 3600.0; T += Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		W.Step(Dt);
		for (const FEvent& E : W.Events)
		{
			const FPerson& P = W.People[E.Person];
			if (E.Kind == EEvent::TalkStart)
			{
				Watch.Talks++;
			}
			if (E.Kind == EEvent::Start && P.Why.rfind("a break", 0) == 0)
			{
				const auto Last = Watch.BreakAt.find(P.Key);
				// (the same break again: worn out and hungry at once, a rest cut short by the meal is two needs, not a loop)
				if (Last != Watch.BreakAt.end() && W.Time - Last->second < 600.0 && Watch.BreakAct[P.Key] == P.Activity)
				{
					Watch.BreakLoops++;
					Watch.BreakLoopWho = P.Key + " " + W.Activities[(size_t)P.Activity].Id + " (" + P.Why + ", "
						+ std::to_string((int)(W.Time - Last->second)) + " s after the last)";
				}
				Watch.BreakAt[P.Key] = W.Time;
				Watch.BreakAct[P.Key] = P.Activity;
			}
			if (E.Kind == EEvent::Ride)
			{
				Watch.Rides++;
				if (P.bTrain)
				{
					Watch.TrainRides++;
					Watch.TrainBy[P.Key]++;
				}
			}
			// a meal: at home, in the club, at the diner's booths or at the North's camp table (snacks and the staff's bites
			// at work aren't meals)
			const std::string& Act = P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string();
			if (E.Kind == EEvent::Arrive && (Act == "eat_home" || Act == "eat_club" || Act == "eat_diner" || Act == "eat_camp" || Act == "eat_out"))
			{
				Watch.Meals[P.Key]++;
			}
		}
		W.Events.clear();
		for (const FPerson& P : W.People)
		{
			if (P.Activity >= 0 && (P.State == EState::Doing || P.State == EState::Away))
			{
				Watch.ActMinutes[P.Key][W.Activities[P.Activity].Id] += Dt / 60.f;
			}
			if (P.N[(int)ENeed::Hunger] > 0.95f && P.Pose != EPose::Sleep)
			{
				Watch.HungerHigh[P.Key] += Dt / 60.f;
			}
			if (P.Why.rfind("no way", 0) == 0)
			{
				Watch.NoWay++;
			}
			if (P.State == EState::Waiting)
			{
				Watch.LongestWait = std::max(Watch.LongestWait, W.Time - P.StateStart);
			}
			// the whole way to an activity: walking, waiting for the train, riding (a stuck walker never gets there)
			const bool bOnWay = P.State == EState::Going || P.State == EState::Waiting || P.State == EState::Riding;
			if (!bOnWay)
			{
				Watch.GoingSince.erase(P.Key);
			}
			else if (!Watch.GoingSince.count(P.Key))
			{
				Watch.GoingSince[P.Key] = W.Time;
			}
			else if (W.Time - Watch.GoingSince[P.Key] > Watch.LongestWay)
			{
				Watch.LongestWay = W.Time - Watch.GoingSince[P.Key];
				Watch.LongestWayWho = P.Key;
			}
		}
		for (const FSlot& S : W.Slots)
		{
			if ((int)S.Users.size() > S.Capacity)
			{
				if (Watch.Overbooked++ < 3)
				{
					std::printf("        overbooked %s %s/%s:", W.Places[S.Place].Id.c_str(), S.Kind.c_str(), S.Tag.c_str());
					for (int U : S.Users) std::printf(" %s(%s)", W.People[U].Key.c_str(), W.People[U].Activity >= 0 ? W.Activities[W.People[U].Activity].Id.c_str() : "-");
					std::printf("\n");
				}
			}
		}
		if (Each)
		{
			Each();
		}
	}
}

static const FPerson& Who(const FWorld& W, const char* Key) { return W.People[W.FindPerson(Key)]; }

static std::string ActOf(const FWorld& W, const char* Key)
{
	const FPerson& P = Who(W, Key);
	return P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string("-");
}

static void Checks(FWorld& W, bool bReal)
{
	// homes: every household a flat of its own, everybody a bed (a sofa at worst) in it
	std::map<int, std::set<std::string>> FlatHouseholds;
	bool bAllHomes = true, bBeds = true;
	for (const FPerson& P : W.People)
	{
		bAllHomes &= P.Home >= 0;
		if (P.Home >= 0)
		{
			FlatHouseholds[P.Home].insert(P.Household);
			bBeds &= P.BedSlot >= 0 && W.Slots[P.BedSlot].Place == P.Home;
		}
	}
	bool bOneHousehold = true;
	for (const auto& F : FlatHouseholds)
	{
		bOneHousehold &= F.second.size() == 1;
	}
	CHECK(bAllHomes, "everybody has a home (%d people, %d flats taken)", (int)W.People.size(), (int)FlatHouseholds.size());
	CHECK(bOneHousehold, "one household to a flat");
	CHECK(bBeds, "everybody has a bed (or a sofa) at home");
	CHECK(W.People[W.FindPerson("kid_girl")].Home == W.People[W.FindPerson("girl_a")].Home, "Sonya lives with her mother Vera");

	// a new game on Tuesday at 16:00: the club as it is
	FClock C = FClock::At(1, 16.f);
	C.Set(W);
	W.NewGame();
	int AtSeat = 0;
	for (const FPerson& P : W.People)
	{
		if (P.Slot >= 0 && W.Slots[P.Slot].Kind == "club_seat" && W.Slots[P.Slot].Tag == P.ClubSeat && P.State == EState::Doing)
		{
			AtSeat++;
		}
	}
	CHECK(AtSeat == 11, "new game: the 11 regulars at their own stations (%d)", AtSeat);
	CHECK(ActOf(W, "owner") == "work_booth" && Who(W, "owner").Pose == EPose::Work, "new game: the owner at his booth (%s)", ActOf(W, "owner").c_str());
	CHECK(ActOf(W, "clerk") == "work_clerk" && W.Slots[Who(W, "clerk").Slot].Tag == "9", "new game: the clerk at station 9 at work");

	FWatch Watch;
	// two days on
	std::map<std::string, std::string> At3, AtWed10, AtWed12, AtWed2030;
	std::string OwnerBreak2030;
	int Pairs = 0;
	int OnIslandAt3 = 0;
	Run(W, C, 56.f, 0.5f, Watch, [&]()
	{
		auto Snap = [&](std::map<std::string, std::string>& M)
		{
			if (!M.empty())
			{
				return;
			}
			for (const FPerson& P : W.People)
			{
				M[P.Key] = (P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string("-")) + "/" + StateName(P.State);
			}
		};
		const int Day = W.Weekday;
		if (Day == 2 && W.Hour >= 3.f && W.Hour < 3.01f) Snap(At3);
		if (Day == 2 && W.Hour >= 10.f && W.Hour < 10.01f) Snap(AtWed10);
		if (Day == 2 && W.Hour >= 12.f && W.Hour < 12.01f) Snap(AtWed12);
		if (Day == 2 && W.Hour >= 3.f && W.Hour < 3.01f)
		{
			for (const FPerson& P : W.People)
			{
				OnIslandAt3 += P.Island == 2 ? 1 : 0;
			}
		}
		if (Day == 2 && W.Hour >= 20.5f && W.Hour < 20.51f)
		{
			Snap(AtWed2030);
			const FPerson& Owner = Who(W, "owner");
			OwnerBreak2030 = Owner.BreakAct >= 0 ? W.Activities[(size_t)Owner.BreakAct].Id : std::string();
		}
		for (const FPerson& P : W.People)
		{
			Pairs += P.Partner >= 0 ? 1 : 0;
		}
		if (std::getenv("PEOPLE_DEBUG") && Day == 2 && W.Hour >= 20.4f && W.Hour < 20.4007f)
		{
			for (const FPerson& P : W.People) std::printf("        %s\n        %s\n", W.Describe(P.Id).c_str(), W.Scores(P.Id).c_str());
		}
	});
	int Asleep = 0;
	for (const auto& KV : At3)
	{
		Asleep += KV.second == "sleep/doing" ? 1 : 0;
	}
	CHECK(Asleep == (int)W.People.size(), "Wednesday 03:00: everybody asleep in their bed (%d of %d)", Asleep, (int)W.People.size());
	if (Asleep != (int)W.People.size())
	{
		for (const auto& KV : At3) std::printf("        %s %s\n", KV.first.c_str(), KV.second.c_str());
	}
	CHECK(AtWed10["kid_boy"] == "school/away" && AtWed10["kid_girl"] == "school/away", "Wednesday 10:00: the children at school (%s, %s)",
		AtWed10["kid_boy"].c_str(), AtWed10["kid_girl"].c_str());
	CHECK(AtWed12["clerk"] == "work_clerk/doing", "Wednesday 12:00: the clerk at work in the club (%s)", AtWed12["clerk"].c_str());
	CHECK(AtWed12["girl_b"] == "work_library/doing", "Wednesday 12:00: Olya at the library's desk (%s)", AtWed12["girl_b"].c_str());
	CHECK(AtWed12["owner"] == "work_booth/doing", "Wednesday 12:00: the owner at the booth (%s)", AtWed12["owner"].c_str());
	{
		// (or on his way back to it from a meal: a shift's end is no longer on the stroke, so his break can fall here too)
		const bool bBackFromMeal = AtWed2030["owner"] == "work_booth/going" && (OwnerBreak2030.rfind("eat_", 0) == 0 || OwnerBreak2030 == "snack_club");
		CHECK(AtWed2030["owner"] == "work_booth/doing" || AtWed2030["owner"].rfind("eat_", 0) == 0 || AtWed2030["owner"].rfind("snack_club", 0) == 0 || bBackFromMeal,
			"Wednesday 20:30: the owner still at the booth, or out of it only to eat (%s)", AtWed2030["owner"].c_str());
	}
	bool bFed = true, bNotStarved = true;
	for (const FPerson& P : W.People)
	{
		const int Meals = Watch.Meals[P.Key];
		const float Away = Watch.ActMinutes[P.Key]["work_away"] + Watch.ActMinutes[P.Key]["school"] + Watch.ActMinutes[P.Key]["town"]
			+ Watch.ActMinutes[P.Key]["work_lab"] + Watch.ActMinutes[P.Key]["work_sea"];
		if (Meals < 3 && Away < 600.f)
		{
			bFed = false;
			std::printf("        %s ate %d times\n", P.Key.c_str(), Meals);
		}
		if (Watch.HungerHigh[P.Key] > 120.f)
		{
			bNotStarved = false;
			std::printf("        %s very hungry for %.0f min\n", P.Key.c_str(), Watch.HungerHigh[P.Key]);
		}
	}
	CHECK(bFed, "everybody eats (at home, in the club or at the diner) at least 3 times in 2 days");
	CHECK(bNotStarved, "nobody awake stays very hungry for more than 2 hours");
	CHECK(Watch.Overbooked == 0, "no slot ever holds more people than it has room for (%d)", Watch.Overbooked);
	CHECK(Watch.Talks > 0, "people talk to each other (%d conversations)", Watch.Talks);
	// a break from a duty is a bite and back to it: nobody gets up from their work again within ten minutes (a break
	// taken out of the world, a bite in town, was called back at once; one at a counter's line was a minute's turn:
	// both begun again and again, up and down every couple of minutes)
	CHECK(Watch.BreakLoops == 0, "nobody takes the same break from a duty twice within ten minutes (%d, %s)", Watch.BreakLoops, Watch.BreakLoopWho.c_str());
	std::map<std::string, float> Total;
	for (const auto& P : Watch.ActMinutes)
	{
		for (const auto& A : P.second)
		{
			Total[A.first] += A.second;
		}
	}
	CHECK(Total["play_club"] > 600.f, "people play in the club (%.0f person-minutes)", Total["play_club"]);
	CHECK(Total["read_library"] + Total["read_home"] + Total["homework"] > 60.f, "people read (library %.0f, home %.0f, homework %.0f min)",
		Total["read_library"], Total["read_home"], Total["homework"]);
	CHECK(Total["walk"] + Total["sit_bench"] > 60.f, "people go out into nature (walks %.0f, benches %.0f min)", Total["walk"], Total["sit_bench"]);
	CHECK(Total["sun_watch"] > 0.f, "somebody watches the sun go down (%.0f min)", Total["sun_watch"]);
	CHECK(Total["chat"] > 0.f, "people come out to chat (%.0f min)", Total["chat"]);
	CHECK(Watch.NoWay == 0, "every route found (%d failures)", Watch.NoWay);
	// the Academgorodok's residents (people.json body): work at Laboratory No. 2, the shop, the island by train
	if (W.FindPerson("zotov_lev") >= 0)
	{
		int AtLab = 0, Lab = 0;
		for (const FPerson& P : W.People)
		{
			bool bLab = false;
			for (const FDuty& D : P.Duties)
			{
				bLab |= D.Activity == "work_lab" && (D.Days >> 2) & 1 && D.From <= 11.5f && D.To >= 12.5f;
			}
			Lab += bLab ? 1 : 0;
			AtLab += bLab && AtWed12[P.Key] == "work_lab/away" ? 1 : 0;
		}
		CHECK(AtLab == Lab, "Wednesday 12:00: Laboratory No. 2's staff at work (%d of %d)", AtLab, Lab);
		CHECK(AtWed12["orlova_tanya"] == "work_shop/doing" || AtWed12["orlova_tanya"].rfind("eat_", 0) == 0,
			"Wednesday 12:00: Tanya behind the kiosk's counter (%s)", AtWed12["orlova_tanya"].c_str());
		CHECK(AtWed10["lange_pyotr"] == "work_sea/away", "Wednesday 10:00: Pyotr at sea (%s)", AtWed10["lange_pyotr"].c_str());
		CHECK(W.People[W.FindPerson("sato_yuki")].Home == W.People[W.FindPerson("sato_kei")].Home
			&& W.People[W.FindPerson("sato_mila")].Home == W.People[W.FindPerson("sato_kei")].Home, "the Satos live together");
		CHECK(Total["shop"] > 0.f, "people buy at the kiosk (%.0f person-minutes)", Total["shop"]);
		// (on the real map with the built timetable one painter makes the island's whole traffic in these 56 h: two round
		// trips before breaks from a duty were taken to their end, one longer stay since (2 rides, 259 min at the easel for
		// 224); the bar is a there and a back and an hour on the island, not the count of one person's trips)
		CHECK(Watch.TrainRides >= 2 && Total["island_walk"] + Total["paint_island"] + Total["birdwatch"] + Total["fish_shore"] > 60.f,
			"people take the train to the island and back (%d rides by %d people; island walks %.0f, painting %.0f, birds %.0f min)",
			Watch.TrainRides, (int)Watch.TrainBy.size(), Total["island_walk"], Total["paint_island"], Total["birdwatch"]);
		CHECK(OnIslandAt3 == 0, "Wednesday 03:00: nobody left on the island (%d)", OnIslandAt3);
		CHECK(Watch.LongestWait < 3700.0, "nobody waits on a platform longer than the hour between trains (%.0f min)", Watch.LongestWait / 60.0);
	}
	CHECK(Watch.LongestWay < 2.5 * 3600.0, "nobody stuck on the way (the longest way %.0f min, %s)", Watch.LongestWay / 60.0, Watch.LongestWayWho.c_str());
	if (bReal)
	{
		CHECK(Watch.Rides > 0, "people ride the cable car between the club and the valley (%d rides)", Watch.Rides);
	}
	std::printf("  minutes by activity over 56 h:");
	for (const auto& A : Total)
	{
		std::printf(" %s %.0f", A.first.c_str(), A.second);
	}
	std::printf("\n");

	// a clock jump: everybody where they'd be (a night: in bed)
	C = FClock::At(3, 2.5f);
	C.Set(W);
	W.Resettle();
	int Beds = 0;
	for (const FPerson& P : W.People)
	{
		Beds += P.Activity >= 0 && W.Activities[P.Activity].Id == "sleep" && P.Slot == P.BedSlot ? 1 : 0;
	}
	CHECK(Beds >= (int)W.People.size() - 1, "a jump to Thursday 02:30: in bed straight away (%d), the owner on his way home or in bed", Beds);
	{
		// ... and rested by the morning: whoever is still in bed at 07:00 after a jump has slept most of the night (they
		// were put to bed as tired as after a day and a night awake, and were worn out all the day after)
		C = FClock::At(3, 7.f);
		C.Set(W);
		W.Resettle();
		float MostTired = 0.f;
		std::string MostWho;
		for (const FPerson& P : W.People)
		{
			if (P.Activity >= 0 && W.Activities[P.Activity].Id == "sleep" && P.N[(int)ENeed::Tired] > MostTired)
			{
				MostTired = P.N[(int)ENeed::Tired];
				MostWho = P.Key;
			}
		}
		CHECK(MostTired < 0.5f, "a jump to Thursday 07:00: whoever is still asleep has slept the night off (the most tired %.2f, %s)", MostTired, MostWho.c_str());
	}
	// an order: Stas to the library
	C = FClock::At(5, 15.f);
	C.Set(W);
	W.Resettle();
	CHECK(W.Order(W.FindPerson("guy_a"), "read_library"), "an order: Stas goes to the library");
	FWatch W2;
	Run(W, C, 0.6f, 0.5f, W2);
	CHECK(ActOf(W, "guy_a") == "read_library" && Who(W, "guy_a").Pose == EPose::Read, "... and reads there (%s, %s)", ActOf(W, "guy_a").c_str(),
		PoseName(Who(W, "guy_a").Pose));

	// late for work: the clerk sets off from home at 10:10 on Wednesday (work from 10:00) and runs outdoors
	C = FClock::At(2, 10.17f);
	C.Set(W);
	W.Resettle();
	W.Order(W.FindPerson("clerk"), "rest_home");
	W.Step(1.f);
	{
		FPerson& Clerk = W.People[W.FindPerson("clerk")];
		Clerk.State = EState::Idle;
		Clerk.Pos = W.Places[Clerk.Home].Portal;
		Clerk.Slot = -1;
		Clerk.bIndoors = false;
	}
	W.Order(W.FindPerson("clerk"), "work_clerk");
	float MaxOut = 0.f;
	FWatch W3;
	Run(W, C, 0.05f, 0.5f, W3, [&]()
	{
		const FPerson& P = Who(W, "clerk");
		if (P.State == EState::Going && !P.bIndoors)
		{
			MaxOut = std::max(MaxOut, P.Speed);
		}
	});
	CHECK(MaxOut > 2.2f, "late for work: the clerk runs outdoors (%.2f m/s)", MaxOut);
	// rain: people on their way outdoors hurry (a downpour: the young run for it; docs/town_life.md "Alive")
	W.bRain = true;
	W.Rain = 0.9f;
	// (the yard's benches free for him: whoever chats or watches birds there at this moment goes home; which of them it is
	// is down to the whole made-up town's last hours)
	for (const FSlot& Sl : W.Slots)
	{
		if (Sl.Kind == "bench")
		{
			for (const int U : std::vector<int>(Sl.Users))
			{
				W.Order(U, "rest_home");
			}
		}
	}
	W.Order(W.FindPerson("guy_a"), "sit_bench");
	MaxOut = 0.f;
	Run(W, C, 0.05f, 0.5f, W3, [&]()
	{
		const FPerson& P = Who(W, "guy_a");
		if (P.State == EState::Going && !P.bIndoors)
		{
			MaxOut = std::max(MaxOut, P.Speed);
		}
	});
	W.bRain = false;
	W.Rain = 0.f;
	{
		const FPerson& Stas = Who(W, "guy_a");
		const bool bRuns = Stas.Age < 65 && !Stas.bUmbrella;
		CHECK(bRuns ? MaxOut > 2.2f : MaxOut > Stas.WalkSpeed * 1.05f, "rain: Stas hurries to the bench (%.2f m/s; %d, %s)", MaxOut, Stas.Age,
			Stas.bUmbrella ? "with an umbrella: a brisk walk" : "no umbrella: a run");
	}}

/** The game's case: the life's clock before the start date (negative sim seconds), two people on the island ordered
 *  home: they must wait on the platform for the timetable's train and ride it (never the hidden fallback), and follow the
 *  timetable when the railway's clock is moved while they wait. */
static void IslandOrder(FWorld& W)
{
	if (!bRail)
	{
		return;
	}
	FClock C = FClock::At(1, 10.f + 41.f / 60.f);
	const double Shift = 200000.0;      // sim seconds = clock - Shift (negative, as in the game on its first day)
	RailShift = Shift;
	auto Set = [&]() { C.Set(W); W.Time = C.Seconds - Shift; };
	Set();
	W.Resettle();
	const char* Keys[] = { "sorokin_oleg", "nishimura_aya" };
	for (const char* K : Keys)
	{
		W.Order(W.FindPerson(K), "island_walk");
	}
	// out there by the train first, then a minute of what they came for
	bool bOnIsland = false;
	for (int I = 0; I < 3 * 3600 && !bOnIsland; I++)
	{
		C.Seconds += 1;
		Set();
		W.Step(1.f);
		bOnIsland = true;
		for (const char* K : Keys)
		{
			bOnIsland &= Who(W, K).Island == 2 && Who(W, K).State == EState::Doing;
		}
	}
	for (int I = 0; I < 60; I++) { C.Seconds += 1; Set(); W.Step(1.f); }
	for (const char* K : Keys)
	{
		W.Order(W.FindPerson(K), "read_home");
	}
	int Waited = 0, Timed = 0, Fallback = 0, Followed = 0;
	std::set<std::string> Home;
	bool bMoved = false;
	std::map<std::string, EState> Last;
	for (int I = 0; I < 2 * 3600; I++)
	{
		C.Seconds += 1;
		Set();
		W.Step(1.f);
		for (const char* K : Keys)
		{
			const FPerson& P = Who(W, K);
			// the railway's clock moved 10 minutes on while the first of them waits: the doors come 10 minutes sooner
			if (P.State == EState::Waiting && !bMoved && P.DoorsAt - W.Time > 900.0)
			{
				const double Was = P.DoorsAt;
				bMoved = true;
				RailShift += 600.0;
				for (int J = 0; J < 12; J++) { C.Seconds += 1; Set(); W.Step(1.f); }
				Followed += std::fabs((Was - P.DoorsAt) - 600.0) < 1.0 ? 1 : 0;
			}
			if (P.State == Last[K])
			{
				continue;
			}
			Waited += P.State == EState::Waiting ? 1 : 0;
			if (P.State == EState::Riding && P.bTrain)
			{
				const bool bTimedRide = Last[K] == EState::Waiting && P.RideUntil > P.DoorsAt + 60.0 && P.RideUntil < P.DoorsAt + 300.0;
				(bTimedRide ? Timed : Fallback)++;
			}
			if (P.State == EState::Doing && P.Island == 0)
			{
				Home.insert(K);
			}
			Last[K] = P.State;
		}
	}
	RailShift = 0.0;
	CHECK(bOnIsland, "the island case: Oleg and Aya taken to the island by the train, the life's clock before the start date (%.0f s)", W.Time);
	CHECK(Waited == 2 && Timed == 2 && Fallback == 0, "ordered home from the island: they wait on the platform (%d) and ride the timetable's train (%d timed, %d hidden fallbacks)",
		Waited, Timed, Fallback);
	CHECK(Followed == 1, "waiting, they follow the timetable when the railway's clock moves (%d)", Followed);
	CHECK(Home.size() == 2, "... and get back to the valley (%d of 2)", (int)Home.size());
}

// winter: stretches of snowy path near the valley's outdoor places; residents clear them with the pusher
static void Snow(FWorld& W)
{
	struct FJob { V3 A, B; int Owner = -1; float Done = 0.f; };
	std::vector<FJob> Jobs;
	for (const FPlace& P : W.Places)
	{
		if (!P.bIndoor && P.Island == 0 && (P.Kind == "bench" || P.Kind == "square" || P.Kind == "promenade") && Jobs.size() < 14)
		{
			FJob J;
			J.A = P.Portal;
			J.B = P.Portal + V3(9.f, 0.f, 0.f);
			Jobs.push_back(J);
		}
	}
	int Double = 0;
	W.SnowJobs = [&](const V3& Near, int Max, std::vector<FWorld::FSnowJob>& Out)
	{
		for (int I = 0; I < (int)Jobs.size() && (int)Out.size() < Max; I++)
		{
			if (Jobs[I].Owner < 0 && Jobs[I].Done < 1.f)
			{
				FWorld::FSnowJob J;
				J.Job = I;
				J.From = Jobs[I].A;
				J.To = Jobs[I].B;
				J.Cm = 10.f;
				Out.push_back(J);
			}
		}
	};
	W.SnowProgress = [&](int Person, int Job, float Progress) -> bool
	{
		FJob& J = Jobs[Job];
		if (Progress == 0.f)
		{
			if (J.Owner >= 0 && J.Owner != Person)
			{
				Double++;
				return false;
			}
			J.Owner = Person;
			return true;
		}
		if (J.Owner != Person)
		{
			Double++;
		}
		if (Progress < 0.f || Progress >= 1.f)
		{
			J.Owner = -1;
		}
		J.Done = std::max(J.Done, Progress);
		return true;
	};
	FClock C = FClock::At(5, 8.f);     // a Saturday morning after a night's snow
	C.Set(W);
	W.Resettle();
	FWatch Watch;
	std::set<std::string> Shovellers;
	float MaxOff = 0.f;
	Run(W, C, 8.f, 1.f, Watch, [&]()
	{
		if ((int)W.Time % 5 == 0)
		{
			W.UpdateSnowSlots(Jobs.empty() ? V3() : Jobs[0].A);
		}
		for (const FPerson& P : W.People)
		{
			if (P.Pose == EPose::Shovel && P.SweepT >= 0.f && P.Slot >= 0)
			{
				Shovellers.insert(P.Key);
				// on the line of the stretch they clear
				const FSlot& Sl = W.Slots[P.Slot];
				const V3 D = Sl.SnowTo - Sl.Pos;
				const float T = std::max(0.f, std::min(1.f, ((P.Pos - Sl.Pos).X * D.X + (P.Pos - Sl.Pos).Y * D.Y) / std::max(D.Len2D() * D.Len2D(), 1e-3f)));
				MaxOff = std::max(MaxOff, (P.Pos - (Sl.Pos + D * T)).Len2D());
			}
		}
	});
	int Done = 0;
	for (const FJob& J : Jobs)
	{
		Done += J.Done >= 1.f;
	}
	CHECK(!Jobs.empty() && !Shovellers.empty(), "winter: residents come out to clear the snow (%d of them, %d stretches)", (int)Shovellers.size(), (int)Jobs.size());
	CHECK(Done * 2 >= (int)Jobs.size(), "winter: most stretches cleared in a morning (%d of %d)", Done, (int)Jobs.size());
	CHECK(Double == 0, "winter: nobody clears a stretch somebody else has (%d clashes)", Double);
	CHECK(MaxOff < 0.3f, "winter: they push along the stretch (%.2f m off it at most)", MaxOff);
	CHECK(Watch.Overbooked == 0, "winter: no slot overbooked (%d)", Watch.Overbooked);
	W.SnowJobs = nullptr;
	W.SnowProgress = nullptr;
}


/** Bicycles (docs/bikes.md): a bike in each of five entrances, owned by a household up that stair; two days. */
/** The North (docs/north.md "People"): the ranger sleeps in his hut, keeps the gate by day, walks his round to the camp
 *  and the hot spring, never gets stuck on the 2 km between the town and the North; the campers sleep in their tents and
 *  sit by the fire with him some evenings; on Saturday morning he walks down to the Gastronom and is back for his round. */
static void NorthLife(FWorld& W)
{
	const int R = W.FindPerson("ranger");
	const int Hut = W.FindPlace("north_hut");
	if (R < 0 || Hut < 0)
	{
		return;
	}
	std::printf("the North:\n");
	const char* Campers[] = { "melnikova_anya", "ito_ren", "savin_gleb", "okada_kiyo" };
	const FPlace& HutP = W.Places[Hut];
	const V3 Camp = W.Places[W.FindPlace("north_campfire")].Portal;
	const V3 Spring = W.Places[W.FindPlace("north_spring")].Portal;
	CHECK(W.People[R].Home == Hut && W.People[R].BedSlot >= 0 && W.Slots[W.People[R].BedSlot].Place == Hut && HutP.Island == 3,
		"the ranger lives in the hut (home %s, island %d)", W.People[R].Home >= 0 ? W.Places[W.People[R].Home].Id.c_str() : "-", HutP.Island);
	bool bTents = true;
	for (const char* K : Campers)
	{
		const FPerson& P = Who(W, K);
		bTents &= P.Home >= 0 && W.Places[P.Home].Id.rfind("north_tent_", 0) == 0 && P.BedSlot >= 0 && W.Slots[P.BedSlot].Place == P.Home;
	}
	CHECK(bTents, "every camper sleeps in a tent of their own");
	const int Trail = W.TrailOf(3);
	CHECK(Trail >= 0 && W.Places[Trail].Island == 0 && W.Places[Trail].WayLen > 100.f, "the trail from the valley's walk grid to the North (%.0f m)",
		Trail >= 0 ? W.Places[Trail].WayLen : 0.f);
	bool bOwnHomes = true;
	for (const FPerson& P : W.People)
	{
		const bool bNorth = P.Key == "ranger" || std::find_if(std::begin(Campers), std::end(Campers), [&](const char* K) { return P.Key == K; }) != std::end(Campers);
		bOwnHomes &= bNorth || P.Home < 0 || !W.Places[P.Home].bPrivate;
	}
	CHECK(bOwnHomes, "nobody else is given the hut or a tent");

	// a weekday: from Tuesday 21:00 (Resettle counts tiredness from this morning's waking: an earlier start would make a
	// morning of the next day look sleepless) to Wednesday midnight
	FClock C = FClock::At(1, 21.f);
	C.Set(W);
	W.Resettle();
	FWatch Watch;
	std::string At3, At10;
	float Gate = 0.f, Round = 0.f, FireTogether = 0.f, CampersAtFire = 0.f;
	float NearCamp = 1e9f, NearSpring = 1e9f;
	int CampersInTentAt3 = 0;
	bool bLeftNorth = false;
	double Way0 = -1.0, LongestWay = 0.0;
	Run(W, C, 27.f, 0.5f, Watch, [&]()
	{
		const FPerson& P = W.People[R];
		const std::string Act = P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string("-");
		const std::string Now = Act + "/" + StateName(P.State) + "@" + (P.Place >= 0 ? W.Places[P.Place].Id : std::string("-"));
		if (W.Hour >= 3.f && W.Hour < 3.01f && At3.empty())
		{
			At3 = Now + (P.Slot == P.BedSlot ? "" : " (not in his bed)");
			for (const char* K : Campers)
			{
				const FPerson& Q = Who(W, K);
				CampersInTentAt3 += Q.Slot == Q.BedSlot && Q.State == EState::Doing ? 1 : 0;
			}
		}
		if (W.Hour >= 10.f && W.Hour < 10.01f && At10.empty()) At10 = Now;
		Gate += Act == "watch_gate" && P.State == EState::Doing ? 0.5f / 60.f : 0.f;
		if (Act == "patrol_north")
		{
			Round += 0.5f / 60.f;
			NearCamp = std::min(NearCamp, (P.Pos - Camp).Len2D());
			NearSpring = std::min(NearSpring, (P.Pos - Spring).Len2D());
		}
		bLeftNorth |= P.Island != 3 && P.State == EState::Doing;
		const bool bOnWay = P.State == EState::Going || P.State == EState::Riding || P.State == EState::Waiting;
		if (!bOnWay)
		{
			Way0 = -1.0;
		}
		else if (Way0 < 0.0)
		{
			Way0 = W.Time;
		}
		else
		{
			LongestWay = std::max(LongestWay, W.Time - Way0);
		}
		int AtFire = 0;
		for (const char* K : Campers)
		{
			const FPerson& Q = Who(W, K);
			AtFire += Q.Activity >= 0 && W.Activities[Q.Activity].Id == "campfire" && Q.State == EState::Doing ? 1 : 0;
		}
		CampersAtFire += AtFire * 0.5f / 60.f;
		FireTogether += AtFire > 0 && Act == "campfire" && P.State == EState::Doing ? 0.5f / 60.f : 0.f;
	});
	CHECK(At3.rfind("sleep/doing@north_hut", 0) == 0 && At3.find("not in") == std::string::npos, "Wednesday 03:00: the ranger asleep in his bunk (%s)", At3.c_str());
	CHECK(CampersInTentAt3 == 4, "Wednesday 03:00: the campers asleep in their tents (%d of 4)", CampersInTentAt3);
	CHECK(At10.rfind("watch_gate/", 0) == 0 || At10.rfind("stove_tea", 0) == 0 || At10.rfind("eat_", 0) == 0,
		"Wednesday 10:00: the ranger at the gate, or on a short break (%s)", At10.c_str());
	CHECK(Gate > 180.f, "the ranger keeps the gate in the morning (%.0f min)", Gate);
	CHECK(Round > 90.f && NearCamp < 40.f && NearSpring < 25.f, "his round reaches the camp and the hot spring (%.0f min, %.0f m and %.0f m from them)",
		Round, NearCamp, NearSpring);
	CHECK(!bLeftNorth, "on a weekday he stays in the North");
	CHECK(LongestWay < 45.0 * 60.0, "the ranger never stuck on a way (the longest %.0f min)", LongestWay / 60.0);
	CHECK(CampersAtFire > 120.f, "the campers sit by the fire in the evening (%.0f person-minutes)", CampersAtFire);
	CHECK(FireTogether > 0.f, "the ranger by the fire with the campers (%.0f min)", FireTogether);
	CHECK(Watch.NoWay == 0, "every route found on the weekday (%d failures)", Watch.NoWay);

	// Saturday: down to the Gastronom in the morning, back up for his round
	C = FClock::At(5, 6.5f);
	C.Set(W);
	W.Resettle();
	bool bShop = false, bBack = false;
	double ShopAt = -1.0;
	FWatch W2;
	Run(W, C, 7.f, 0.5f, W2, [&]()
	{
		const FPerson& P = W.People[R];
		const std::string Act = P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string();
		if (Act == "supplies_town" && P.State == EState::Doing && !bShop)
		{
			bShop = true;
			ShopAt = W.Hour;
		}
		bBack |= bShop && Act == "patrol_north" && P.State == EState::Doing && P.Island == 3;
	});
	CHECK(bShop, "Saturday: the ranger walks down to the Gastronom for supplies (at %02d:%02d)", (int)ShopAt, (int)(std::fmod(ShopAt, 1.0) * 60.0));
	CHECK(bBack, "... and is back in the North for his round");
	CHECK(W2.NoWay == 0, "every route found on Saturday (%d failures)", W2.NoWay);
}

static void Bikes(FWorld& W)
{
	std::printf("bicycles:\n");
	W.NewGame();
	int N = 0;
	for (const FWorld::FLobby& L : W.Lobbies)
	{
		if (N < 5)
		{
			W.AddBike("bike_" + L.Stair, L.Stair, L.Lobby, 0.f);
			N++;
		}
	}
	W.AssignBikes();
	int Owned = 0;
	for (const FWorld::FBike& B : W.Bikes)
	{
		Owned += B.Owner.empty() ? 0 : 1;
		std::printf("        %s owner %s\n", B.Id.c_str(), B.Owner.empty() ? "-" : B.Owner.c_str());
	}
	CHECK(Owned >= 3, "entrance bikes have owners (%d of %d)", Owned, (int)W.Bikes.size());
	FClock C;
	C.Seconds = (1 * 24 + 6) * 3600.0;       // Tuesday 06:00
	C.Set(W);
	W.Resettle();
	FWatch Watch;
	std::map<std::string, int> Rides;
	int Takes = 0, Parks = 0, ParksHome = 0, HiddenWithBike = 0, LongStops = 0, Ridden = 0;
	double RideM = 0.0;
	std::map<int, double> StopSince;
	Run(W, C, 40.f, 1.f, Watch, [&]()
	{
		for (const FPerson& P : W.People)
		{
			if (P.Bike >= 0 && P.BikeMode > 0 && (P.Pose == EPose::Hidden || P.State == EState::Away))
			{
				HiddenWithBike++;
			}
			if (P.BikeAct != EBikeAct::None)
			{
				if (!StopSince.count(P.Id))
				{
					StopSince[P.Id] = W.Time;
					if (P.BikeAct == EBikeAct::Take || P.BikeAct == EBikeAct::TakeMount)
					{
						Takes++;
						Rides[P.Key]++;
					}
					if (P.BikeAct == EBikeAct::Park)
					{
						Parks++;
						ParksHome += (W.Bikes[P.Bike].Pos - W.Bikes[P.Bike].Home).Len() < 0.05f ? 1 : 0;
					}
				}
				else if (W.Time - StopSince[P.Id] > 10.0)
				{
					LongStops++;
				}
			}
			else
			{
				StopSince.erase(P.Id);
			}
			if (P.Bike >= 0 && P.BikeMode == 2 && P.State == EState::Going)
			{
				Ridden++;
				RideM += P.Speed;
			}
		}
	});
	for (const auto& R : Rides)
	{
		std::printf("        %s took their bike %d times\n", R.first.c_str(), R.second);
	}
	CHECK(Takes >= 4, "residents take their bikes (%d times, %.1f km ridden)", Takes, RideM / 1000.0);
	CHECK(Parks >= Takes - (int)W.Bikes.size(), "and park them again (%d, %d back in their entrance)", Parks, ParksHome);
	CHECK(ParksHome >= 1, "a bike goes back home into its entrance");
	CHECK(HiddenWithBike == 0, "nobody away or hidden with a bike in hand (%d s)", HiddenWithBike);
	CHECK(LongStops == 0, "no stop with a bike lasts over 10 s (%d)", LongStops);
	int Riders = 0;
	for (const FWorld::FBike& B : W.Bikes)
	{
		Riders += B.Rider >= 0 && W.People[B.Rider].BikeMode == 0 && W.People[B.Rider].State != EState::Going ? 1 : 0;
	}
	CHECK(Riders == 0, "no bike reserved by someone who isn't on the way to it (%d)", Riders);
}

static int Winter();     // winter_people.h
static int HeroBench();  // hero_bench_people.h
static int HeroSeats();  // hero_seats_people.h
static int BookClub();   // book_club_people.h
static int StreetLife(); // street_people.h

static int Test()
{
	std::printf("a made-up town:\n");
	{
		FWorld W;
		if (!LoadTest(W))
		{
			return 1;
		}
		Checks(W, false);
	}
	std::ifstream Real(std::string(DataDir) + "/people_places.json");
	if (Real)
	{
		std::printf("the real map (the story's people; the town: run.sh town):\n");
		FWorld W;
		W.bLoadTown = false;
		if (!W.Load(DataDir, AnimalsDir))
		{
			std::printf("load failed: %s\n", W.LastError.c_str());
			return 1;
		}
		W.AssignHomes();
		AttachRail(W);
		int Cut = 0, Valley = 0, Spur = 0, Sea = 0, North = 0;
		for (const FPlace& P : W.Places)
		{
			(P.Island < 0 ? Cut : (P.Island == 0 ? Valley : (P.Island == 1 ? Spur : (P.Island == 2 ? Sea : North))))++;
		}
		CHECK(Cut == 0, "every place reachable on foot, by the cable car or the train (valley %d, spur %d, the sea island %d, the North %d, cut off %d)",
			Valley, Spur, Sea, North, Cut);
		for (const FPlace& P : W.Places)
		{
			if (P.Island < 0)
			{
				std::printf("        cut off: %s at %.1f %.1f\n", P.Id.c_str(), P.Portal.X, P.Portal.Y);
			}
		}
		const auto T0 = std::chrono::high_resolution_clock::now();
		Checks(W, true);
		IslandOrder(W);
		Snow(W);
		Bikes(W);
		NorthLife(W);
		const double S = std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - T0).count();
		std::printf("  the real map's checks took %.2f s\n", S);
	}
	if (Real)
	{
		std::printf("winter play (the town: the rink, the ice hole, the banya; docs/people.md):\n");
		Winter();
		std::printf("the hero on a public bench (ULyudBenchSit): his seat is not the town's while he sits on it:\n");
		HeroBench();
		std::printf("the hero on any other seat (a diner booth, a friend's sofa, a shelter bench...): the life's seat there is not the town's:\n");
		HeroSeats();
	}
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}


/** The sanatorium's guests over three weeks (docs/town_life.md "The sanatorium's guests"; run.sh guests): who is here when,
 *  the Saturday trains, the rooms and the chairs. Steps of 2 s, as the game's faster time. */
static int GuestsRota()
{
	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	std::vector<int> Stay;
	for (const FPerson& P : W.People)
	{
		// (a stay with a season, "when", is the motor ship's: her people and the townsfolk who cruise, cruise_people.h)
		if (P.StayCycle > 0 && P.StayWhenId < 0)
		{
			Stay.push_back(P.Id);
		}
	}
	const int Platform = W.FindPlace("S-RAIL-GUESTS"), San = W.FindPlace("P-SANATORIUM"), Dining = W.FindPlace("P-SANATORIUM-DINING");
	const int Depart = W.FindActivity("san_depart"), Arrive = W.FindActivity("san_arrive");
	std::printf("the sanatorium's guests: %zu in turn, Friday of week 0 to Monday of week 3\n", Stay.size());
	CHECK(Stay.size() == 12 && W.GoneAct >= 0 && Platform >= 0 && San >= 0 && Dining >= 0 && Depart >= 0 && Arrive >= 0,
		"twelve guests with a stay, the platform, the reception, the dining room, the activities (%zu)", Stay.size());
	if (Failures)
	{
		return 1;
	}
	// the Saturday trains are the sea railway's (tools/town/sanatorium_guests.py): the guests leave as the doors of the 10:01
	// outbound shut at the beach halt and come as the doors of the 10:51 inbound open there
	{
		const FPerson& G = W.People[(size_t)Stay[0]];
		double Out = -1.0, In = -1.0;
		if (W.TrainNext && W.TrainNext("beach", "island", FClock::At(5, 9.5f).Seconds, Out) && W.TrainNext("island", "beach", FClock::At(5, 10.3f).Seconds, In))
		{
			// (TrainNext gives the doors at the halt one gets in at: the inbound's at the beach are the island's and the ride)
			const double Ride = W.TrainRide ? W.TrainRide("island", "beach") : 0.0;
			const double OutH = std::fmod(Out / 3600.0, 24.0), InH = std::fmod((In + Ride) / 3600.0, 24.0);
			CHECK(G.StayLeave >= OutH && G.StayLeave - OutH < 0.0102 && G.StayArrive >= InH && G.StayArrive - InH < 0.01,
				"they leave on the train out (doors %.3f h, gone %.3f h) and come on the train in (doors %.3f h, here %.3f h)", OutH, G.StayLeave, InH, G.StayArrive);
			CHECK(G.StayRideOut > 0.f && G.StayRideIn > 0.f, "and ride it, out %.2f h and in %.2f h", G.StayRideOut, G.StayRideIn);
		}
		else
		{
			std::printf("  (no timetable: the train's hours are not checked)\n");
		}
	}
	FClock C = FClock::At(4, 4.f);      // Friday 04:00, week 0
	C.Set(W);
	W.Resettle();
	const float Dt = 2.f;
	const double End = (21.0 + 1.0) * 86400.0;     // Monday of week 3, 24:00
	int Minutes = 0, NotFour = 0, GoneSeen = 0, GoneLate = 0, HereHidden = 0, Meals = 0, MealsFull = 0, RoomTwo = 0, ChairTwo = 0;
	int Saturdays = 0, OnPlatform = 0, LeftOnTime = 0, CameOnTime = 0, AtReception = 0, InBed = 0, Leavers = 0, Comers = 0;
	int RideOut = 0, RideIn = 0, RideOther = 0;
	std::map<int, int> GoneVisible;     // person -> minutes in a row gone by the calendar but still in the world
	std::map<std::string, double> Mins;
	std::set<int> Everybody, Suitcase;
	std::string FirstBad;
	auto Note = [&](const char* What, const FPerson& P)
	{
		if (FirstBad.empty())
		{
			char Buf[160];
			std::snprintf(Buf, sizeof Buf, "%s: %s, week %d day %d %05.2f, %s", What, P.Key.c_str(), W.Week, W.Weekday, W.Hour,
				P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id.c_str() : "-");
			FirstBad = Buf;
		}
	};
	while (C.Seconds < End)
	{
		C.Seconds += Dt;
		C.Set(W);
		W.Step(Dt);
		if (std::fmod(C.Seconds, 60.0) >= Dt)
		{
			continue;
		}
		Minutes++;
		const float H = W.Hour;
		const bool bChange = W.Weekday == 5 && H >= 9.3f && H < 12.6f;     // the Saturday trains
		int Here = 0;
		std::map<int, int> InRoom, OnChair;
		for (const int Id : Stay)
		{
			const FPerson& P = W.People[(size_t)Id];
			const bool bGone = W.Gone(P);
			const bool bHidden = P.State == EState::Away && P.Activity == W.GoneAct;
			if (bGone)
			{
				GoneSeen++;
				// a few minutes to get out of sight once the train has gone (they stand on the platform already)
				if (!bHidden && ++GoneVisible[Id] > 4)
				{
					GoneLate++;
					Note("gone but in the world", P);
				}
				continue;
			}
			GoneVisible[Id] = 0;
			Here++;
			Everybody.insert(Id);
			if (bHidden && ++GoneVisible[Id] > 2)
			{
				HereHidden++;
				Note("here but still away", P);
			}
			if (P.Activity >= 0 && P.State == EState::Doing)
			{
				Mins[W.Activities[(size_t)P.Activity].Id] += 1.0;
			}
			if (P.Activity == Depart || P.Activity == Arrive)
			{
				Suitcase.insert(Id);
			}
			if (P.State == EState::Doing && P.Slot >= 0)
			{
				const FSlot& Sl = W.Slots[(size_t)P.Slot];
				if (P.Place == P.Home && P.Pose == EPose::Sleep)
				{
					InRoom[P.Home]++;
				}
				if (P.Place == Dining)
				{
					OnChair[P.Slot]++;
				}
				(void)Sl;
			}
		}
		NotFour += !bChange && Here != 4 ? 1 : 0;
		for (const auto& R : InRoom) RoomTwo += R.second > 1 ? 1 : 0;
		for (const auto& Ch : OnChair) ChairTwo += Ch.second > 1 ? 1 : 0;
		// lunch at 13:55: everybody who is here eats at their table's chair, the chair held
		if (std::fabs(H - 13.92f) < 0.009f)
		{
			int Eat = 0;
			for (const int Id : Stay)
			{
				const FPerson& P = W.People[(size_t)Id];
				if (!W.Gone(P) && P.Place == Dining && P.Slot >= 0 && P.State == EState::Doing && P.Pose == EPose::Eat)
				{
					const FSlot& Sl = W.Slots[(size_t)P.Slot];
					bool bOwn = false;
					for (const FDuty& D : P.Duties)
					{
						bOwn |= D.Role == Sl.Tag;
					}
					Eat += bOwn && !Sl.Thing.empty() && Sl.Users.size() == 1 ? 1 : 0;
				}
			}
			Meals++;
			MealsFull += Eat == Here && Here == 4 ? 1 : 0;
		}
		if (W.Weekday == 5)
		{
			auto Near = [](float A, float B) { return std::fabs(A - B) < 0.009f; };
			for (const int Id : Stay)
			{
				const FPerson& P = W.People[(size_t)Id];
				const int Day = W.StayDayOf(P);
				if (Day == 14 || (Day == 0 && H > 10.5f) || (W.Gone(P) && W.StayAt(P) < 1.f))
				{
					// the pair that leaves today
					if (Near(H, 9.0f) && Day == 14) Leavers++;
					if (Near(H, 9.95f) && Day == 14) OnPlatform += P.Activity == Depart && P.State == EState::Doing && P.Place == Platform ? 1 : 0;
				}
				if (Near(H, 10.1f) && W.StayAt(P) >= 14.f && W.StayAt(P) < 15.f) LeftOnTime += P.State == EState::Away ? 1 : 0;
				// on the train: the leavers from the beach till it is gone into the haze, the comers from out of it to the beach
				if (Near(H, 10.2f) && W.StayAt(P) >= 14.f && W.StayAt(P) < 15.f) RideOut += W.OnGuestTrain(P) ? 1 : 0;
				if (Near(H, 10.7f) && W.StayAt(P) < 1.f) RideIn += W.OnGuestTrain(P) ? 1 : 0;
			}
		}
		if (W.Weekday != 5 || H < 9.9f || H > 10.9f)
		{
			for (const int Id : Stay)
			{
				RideOther += W.OnGuestTrain(W.People[(size_t)Id]) ? 1 : 0;
			}
		}
		if (W.Weekday == 5)
		{
			auto Near = [](float A, float B) { return std::fabs(A - B) < 0.009f; };
			for (const int Id : Stay)
			{
				const FPerson& P = W.People[(size_t)Id];
				const int Day = W.StayDayOf(P);
				if (Day == 0 && !W.Gone(P))
				{
					if (Near(H, 11.1f)) { Comers++; CameOnTime += P.State != EState::Away && P.Pose != EPose::Hidden ? 1 : 0; }
					if (Near(H, 12.3f)) AtReception += P.Activity == Arrive && P.State == EState::Doing && P.Place == San ? 1 : 0;
				}
			}
			Saturdays += Near(H, 12.3f) ? 1 : 0;
		}
		if (W.Weekday == 6 && std::fabs(H - 3.f) < 0.009f)
		{
			// the night after the trains: the newcomers asleep in their own rooms
			for (const int Id : Stay)
			{
				const FPerson& P = W.People[(size_t)Id];
				InBed += W.StayDayOf(P) == 1 && P.Place == P.Home && P.Pose == EPose::Sleep ? 1 : 0;
			}
		}
	}
	std::printf("  %d minutes; person-minutes: san_cure %.0f, dominoes %.0f, san_promenade %.0f, san_postcards %.0f, san_depart %.0f, san_arrive %.0f\n",
		Minutes, Mins["san_cure"], Mins["dominoes"], Mins["san_promenade"], Mins["san_postcards"], Mins["san_depart"], Mins["san_arrive"]);
	CHECK(NotFour == 0, "four guests are here at any time but the Saturday trains' hours (%d minutes not four)", NotFour);
	CHECK(GoneLate == 0 && HereHidden == 0 && GoneSeen > 0, "the gone are out of the world and those who are here are in it (%d and %d person-minutes wrong%s%s)",
		GoneLate, HereHidden, FirstBad.empty() ? "" : "; first ", FirstBad.c_str());
	CHECK(Saturdays == 3 && Leavers == 6 && Comers == 6, "three Saturdays, a pair out and a pair in each (%d Saturdays, %d leave, %d come)", Saturdays, Leavers, Comers);
	CHECK(OnPlatform == Leavers, "at 9:57 those who leave wait on the platform (%d of %d)", OnPlatform, Leavers);
	CHECK(LeftOnTime == Leavers, "at 10:06 the train has taken them (%d of %d)", LeftOnTime, Leavers);
	CHECK(RideOut == Leavers && RideIn == Comers && RideOther == 0,
		"at 10:12 they ride it out to sea, at 10:42 the next pair rides it in, and nobody rides it at any other hour (%d of %d, %d of %d, %d)",
		RideOut, Leavers, RideIn, Comers, RideOther);
	CHECK(CameOnTime == Comers, "at 11:06 the newcomers are off the train (%d of %d)", CameOnTime, Comers);
	CHECK(AtReception >= Comers - 1, "at 12:18 they stand at the sanatorium's reception (%d of %d)", AtReception, Comers);
	CHECK(InBed == Comers, "and that night they sleep in their rooms (%d of %d)", InBed, Comers);
	CHECK(RoomTwo == 0 && ChairTwo == 0, "no room sleeps two guests, no chair seats two (%d and %d minutes)", RoomTwo, ChairTwo);
	CHECK(Meals >= 15 && MealsFull >= Meals - 1, "at 13:55 all four eat at their table's chairs, the chairs held (%d of %d lunches)", MealsFull, Meals);
	CHECK(Everybody.size() >= 8 && Suitcase.size() >= 10, "over three weeks eight or more of the dozen have been here (%zu), those who came or left with the suitcase (%zu)",
		Everybody.size(), Suitcase.size());
	CHECK(Mins["san_promenade"] > 600 && Mins["san_postcards"] > 30 && Mins["san_cure"] > 300,
		"the regime: the promenade after lunch, postcards at the kiosk, the waters (%.0f, %.0f, %.0f person-minutes)", Mins["san_promenade"], Mins["san_postcards"], Mins["san_cure"]);
	return 0;
}

/** The town's life (docs/town_life.md): the townsfolk of townsfolk.json in the town's places, a day and a night. */
/** The Aton coast's people (tools/town/south_people.py): minutes by activity at its places, and what must never happen there. */
struct AtonWatch
{
	std::map<std::string, double> Min;
	std::vector<int> Places;
	int Walk = -1, Islands = 0, OffTrail = 0, Night = 0, LateNets = 0, HideOff = 0, BrookSchool = 0;
	float Farthest = 0.f;
	std::vector<V3> Trail;
	std::set<int> OnWalk;       // walkers who have reached the trail (on their way up to it they are still in the streets)
	std::map<std::string, std::set<int>> Who;   // who was at each (the picnic's minutes are a handful of people's)
	explicit AtonWatch(const FWorld& W)
	{
		const int Square = W.FindPlace("S-SQUARE");
		for (const char* Id : {"S-ATON-SHED", "S-ATON-ORCHARD", "S-ATON-HIDE", "S-ATON-VIEW", "S-ATON-WALK", "S-ATON-BROOK"})
		{
			const int I = W.FindPlace(Id);
			if (I < 0) continue;
			Places.push_back(I);
			if (Square >= 0 && W.Places[(size_t)I].Island != W.Places[(size_t)Square].Island)
			{
				Islands++;
				std::printf("    cut off from the square: %s (island %d, the square's %d)\n", Id, W.Places[(size_t)I].Island, W.Places[(size_t)Square].Island);
			}
		}
		Walk = W.FindPlace("S-ATON-WALK");
		if (Walk >= 0)
		{
			for (int S : W.Places[(size_t)Walk].Slots) Trail.push_back(W.Slots[(size_t)S].Pos);
		}
	}
	float ToTrail(const V3& P) const
	{
		float Best = 1e9f;
		for (size_t I = 0; I + 1 < Trail.size(); I++)
		{
			const V3 A = Trail[I], B = Trail[I + 1];
			const float Dx = B.X - A.X, Dy = B.Y - A.Y, L2 = Dx * Dx + Dy * Dy;
			const float T = L2 > 0.f ? std::max(0.f, std::min(1.f, ((P.X - A.X) * Dx + (P.Y - A.Y) * Dy) / L2)) : 0.f;
			Best = std::min(Best, std::hypot(P.X - (A.X + T * Dx), P.Y - (A.Y + T * Dy)));
		}
		return Best;
	}
	void Minute(const FWorld& W, const FPerson& P)
	{
		const bool bHere = P.Place >= 0 && std::find(Places.begin(), Places.end(), P.Place) != Places.end();
		const std::string Act = P.Activity >= 0 ? W.Activities[(size_t)P.Activity].Id : std::string();
		if (Act != "walk_aton") OnWalk.erase(P.Id);
		if (!bHere || P.Activity < 0) return;
		if (P.State == EState::Doing)
		{
			Min[Act] += 1.0;
			Who[Act].insert(P.Id);
			Night += W.Hour >= 22.f || W.Hour < 5.f ? 1 : 0;
			LateNets += Act == "mend_nets" && W.Hour > 13.f ? 1 : 0;
			HideOff += Act == "watch_starlings" && std::fabs(W.Hour - W.Sunset) > 1.5f ? 1 : 0;
			BrookSchool += Act == "play_brook" && W.Weekday < 5 && W.Hour < 13.5f ? 1 : 0;
			if (Act == "walk_aton") OnWalk.insert(P.Id);
		}
		if (Act == "walk_aton" && P.Place == Walk && OnWalk.count(P.Id))
		{
			const float D = ToTrail(P.Pos);
			Farthest = std::max(Farthest, D);
			OffTrail += D > 15.f ? 1 : 0;
			if (D > 15.f && std::getenv("LYUD_ATON_DEBUG"))
			{
				std::printf("    off the trail: %s %.1f m at (%.1f, %.1f) state %d slot %d path %d/%d hour %.2f\n", P.Key.c_str(), D, P.Pos.X, P.Pos.Y, (int)P.State, P.Slot, P.PathI, (int)P.Path.size(), W.Hour);
			}
		}
	}
	double Total() const { double T = 0.0; for (const auto& M : Min) T += M.second; return T; }
	void Report(const char* When) const
	{
		std::printf("  the Aton coast, %s:", When);
		for (const auto& M : Min) std::printf(" %s %.0f", M.first.c_str(), M.second);
		std::printf("\n    by:");
		for (const auto& M : Who) std::printf(" %s %d", M.first.c_str(), (int)M.second.size());
		std::printf("\n");
	}
};

static int Town()
{
	FWorld W;
	// PEOPLESIM_SEED: the town's dice from another seed (a thin check's spread across seeds)
	if (std::getenv("PEOPLESIM_SEED") && *std::getenv("PEOPLESIM_SEED"))
	{
		W.Opt.Seed = (uint32_t)std::strtoul(std::getenv("PEOPLESIM_SEED"), nullptr, 10);
	}
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	int Town = 0, Homed = 0, Wrong = 0;
	for (const FPerson& P : W.People)
	{
		if (!P.bTown)
		{
			continue;
		}
		Town++;
		Homed += P.Home >= 0 ? 1 : 0;
		Wrong += P.Home >= 0 && W.Places[P.Home].Id != P.HomeId ? 1 : 0;
	}
	std::printf("the town: %d townsfolk, %zu places, %zu slots\n", Town, W.Places.size(), W.Slots.size());
	CHECK(Town > 100, "townsfolk loaded (%d)", Town);
	CHECK(Homed == Town && Wrong == 0, "every townsperson lives in their own flat (%d of %d, %d elsewhere)", Homed, Town, Wrong);
	// Wednesday 04:00 to Thursday 16:00
	FClock C = FClock::At(2, 4.f);
	C.Set(W);
	W.Resettle();
	std::map<std::string, double> Minutes;      // activity -> person-minutes (townsfolk)
	std::map<std::string, int> Meals;
	std::map<std::string, float> Hungry;
	int Lit21 = -1, Lit03 = -1, Lit12 = -1, Occupied = 0, Asleep03 = 0, Awake03 = 0, AwakeNightType03 = 0;
	// counters' queues (docs/counters.md): the longest line seen, minutes somebody stood behind a gap, market shoppers served,
	// and the hero holding a front spot (nobody else takes it meanwhile)
	int LongestLine = 0, CrowdSent = 0, GapMinutes = 0, MarketServed = 0, HeroLine = -1, HeroSpotTaken = 0, BehindHero = 0;
	int BackLine = -1, BackN = -1, BackSent = 0, AheadOfBack = 0, BehindBack = 0;
	std::vector<int> Line;
	int Waiters12 = -1, Sellers10 = -1, Pupils10 = -1, PupilsOff = -1, AtSquare = -1, Overbooked = 0;
	// the sanatorium's guests who are here now (tools/town/sanatorium_guests.py: four at a time): at their table's chairs at lunch, not there before it
	int GuestsAtLunch = -1, GuestsAt11 = -1, Guests = 0;
	const int Dining = W.FindPlace("P-SANATORIUM-DINING");
	auto GuestsSeated = [&W, Dining]()
	{
		int N = 0;
		for (const FPerson& P : W.People)
		{
			if (Dining < 0 || P.Place != Dining || P.Slot < 0)
			{
				continue;
			}
			const FSlot& Sl = W.Slots[(size_t)P.Slot];
			N += P.State == EState::Doing && P.Pose == EPose::Eat && Sl.Tag.rfind("guest_seat_", 0) == 0 && !Sl.Thing.empty() ? 1 : 0;
		}
		return N;
	};
	for (const FPerson& P : W.People)
	{
		// (not the motor ship's people nor the townsfolk who cruise: their stay has a season, "when")
		Guests += P.StayCycle > 0 && P.StayWhenId < 0 && !W.Gone(P) ? 1 : 0;
	}
	double Longest = 0.0;
	std::string LongestWho;
	std::map<int, double> Since;
	for (const FPlace& Pl : W.Places)
	{
		Occupied += !Pl.Windows.empty() && !Pl.Residents.empty() ? 1 : 0;
	}
	std::vector<int> Changed, Staff;
	double Ms = 0.0;
	long Steps = 0;
	const float Dt = 1.f;
	bool bGather = false, bDayOff = false;
	// the calendar's wind, as ULyudWindSubsystem has it (seed 921 from Monday 19 October 2026): kites want a breeze
	LyudWeather::FWindParams WindP;
	WindP.Seed = 921;
	const double Monday = LyudWeather::HoursSince2000(2026, 10, 19, 0.0);
	int KitesDark = 0, KitesOffWind = 0;
	float KiteWindLo = 99.f, KiteWindHi = 0.f;
	// the town's new things to do (tools/town/town_activities.py, docs/town_life.md "The new activities")
	int CinemaNow = 0, CinemaPeak = 0, CinemaOff = 0, BedStrangers = 0, PianoNow = 0, PianoTwo = 0, StonesDark = 0, StonesGale = 0, PaperLate = 0;
	std::set<int> PostStops, CinemaGoers;
	// the Aton coast (tools/town/south_people.py, docs/south.md "People"): who does what there, nobody at night, the walkers
	// keep to the trail (the round's spots in order are the trail's line)
	AtonWatch Aton(W);
	// the Mayak lighthouse's keeper (tools/town/lighthouse_keeper.py, docs/lighthouse.md): the lamp lit round sunset, the
	// readings at 08, 14 and 20, the watch in the tower late
	std::map<std::string, double> Keeper;
	int KeeperLampOff = 0, KeeperObsOff = 0;
	const bool bKeeper = std::any_of(W.People.begin(), W.People.end(), [](const FPerson& P) { return P.Key == "vetrov_gordey"; });
	// the old postman of the post round (tools/rounds/rounds.py, docs/rounds.md): on his step 9-12 Tuesday to Saturday
	int OldPostman = -1, PostmanWindow = 0, PostmanOnStep = 0, PostmanOffHours = 0;
	const int PostmanStep = W.FindPlace("R-POSTMAN-STEP");
	for (const FPerson& P : W.People)
	{
		for (const FDuty& D : P.Duties)
		{
			OldPostman = D.Activity == "post_wait" ? P.Id : OldPostman;
		}
	}
	std::set<int> DogWalkers;      // who was out with the dog (tools/town/town_pets.py)
	int DogOff = 0;                 // ... and person-minutes of it off its hours
	for (double T = 0.0; T < 36.0 * 3600.0; T += Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		if (std::fmod(C.Seconds, 300.0) < Dt)
		{
			W.Wind = LyudWeather::Regime(Monday + C.Seconds / 3600.0, WindP).Speed;
		}
		const float H = W.Hour;
		const int Day = W.Weekday;
		// a holiday on the square Wednesday 18-22 (as ULyudFestivalSubsystem would set it)
		if (!bGather && Day == 2 && H >= 17.9f)
		{
			W.SetGathering("test_fest", "S-SQUARE", 18.f, 22.f, 1.6f, EGatherMode::Mingle, false, V3());
			bGather = true;
		}
		if (bGather && Day == 2 && H >= 22.f)
		{
			W.ClearGathering("test_fest");
		}
		// Thursday is a day off: no school
		if (!bDayOff && Day == 3 && H >= 6.f)
		{
			W.bDayOff = true;
			bDayOff = true;
		}
		const auto T0 = std::chrono::high_resolution_clock::now();
		W.Step(Dt);
		Ms += std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - T0).count();
		Steps++;
		for (const FEvent& E : W.Events)
		{
			const FPerson& P = W.People[E.Person];
			const std::string Act = P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string();
			if (P.bTown && E.Kind == EEvent::Arrive && (Act == "eat_home" || Act == "eat_out" || Act == "eat_diner" || Act == "eat_club"))
			{
				Meals[P.Key]++;
			}
		}
		W.Events.clear();
		const int Sec = (int)std::lround(std::fmod(C.Seconds, 86400.0));
		const bool bTick = Sec % 60 == 0;
		if (bTick)
		{
			// the hero steps up to the front of an empty line on Wednesday at 11:00 and stands there twenty minutes
			if (Day == 2 && Sec == 11 * 3600)
			{
				for (int Q = 0; Q < (int)W.Queues.size() && HeroLine < 0; Q++)
				{
					W.QueueState(Q, Line);
					const FSlot& Front = W.Slots[(size_t)W.Queues[(size_t)Q][0]];
					if (!Line.empty() && Line[0] == -1 && Front.Users.empty() && W.Places[(size_t)Front.Place].Id.rfind("P-KIOSK", 0) == 0)
					{
						HeroLine = Q;
						W.SetHeroAt(Front.Pos, true);
						// lyud.Counter crowd: three townsfolk sent to the line behind him
						CrowdSent = W.SendToQueue(Q, 3);
					}
				}
			}
			if (Day == 2 && Sec == 11 * 3600 + 20 * 60)
			{
				W.SetHeroAt(V3(), false);
			}
			// ... and at 15:00 he stands at the back of another empty line (its next-to-last spot) for twenty minutes:
			// nobody takes a spot in front of him, the newcomers line up behind
			if (Day == 2 && Sec == 15 * 3600)
			{
				for (int Q = 0; Q < (int)W.Queues.size() && BackLine < 0; Q++)
				{
					const std::vector<int>& L = W.Queues[(size_t)Q];
					bool bEmpty = L.size() >= 3 && Q != HeroLine;
					for (const int S : L)
					{
						bEmpty = bEmpty && W.Slots[(size_t)S].Users.empty();
					}
					if (bEmpty)
					{
						BackLine = Q;
						BackN = (int)L.size() - 2;
						W.SetHeroAt(W.Slots[(size_t)L[(size_t)BackN]].Pos, true);
						BackSent = W.SendToQueue(Q, 3);
					}
				}
			}
			if (Day == 2 && Sec == 15 * 3600 + 20 * 60)
			{
				W.SetHeroAt(V3(), false);
			}
			if (BackLine >= 0 && Day == 2 && Sec > 15 * 3600 && Sec < 15 * 3600 + 20 * 60)
			{
				const std::vector<int>& L = W.Queues[(size_t)BackLine];
				int Behind = 0;
				for (int N = 0; N < (int)L.size(); N++)
				{
					const bool bTaken = !W.Slots[(size_t)L[(size_t)N]].Users.empty();
					AheadOfBack += N < BackN && bTaken ? 1 : 0;
					Behind += N > BackN && bTaken ? 1 : 0;
				}
				BehindBack = std::max(BehindBack, Behind);
			}
			for (int Q = 0; Q < (int)W.Queues.size(); Q++)
			{
				W.QueueState(Q, Line);
				int In = 0;
				for (size_t N = 0; N < Line.size(); N++)
				{
					In += Line[N] >= 0 ? 1 : 0;
					const bool bGap = N > 0 && Line[N] >= 0 && Line[N - 1] == -1 && W.Slots[(size_t)W.Queues[(size_t)Q][N - 1]].Users.empty() &&
						W.People[(size_t)Line[N]].State == EState::Doing && W.People[(size_t)Line[N]].Path.empty();
					GapMinutes += bGap ? 1 : 0;
					if (bGap && std::getenv("LYUD_QUEUE_DEBUG") && GapMinutes < 15)
					{
						const FPerson& G = W.People[(size_t)Line[N]];
						std::printf("    gap %s q%d: %s state %d path %d partner %d act %s\n", W.QueueIds[(size_t)Q].c_str(), (int)N, G.Key.c_str(), (int)G.State, (int)G.Path.size(), G.Partner, G.Activity >= 0 ? W.Activities[G.Activity].Id.c_str() : "-");
					}
				}
				LongestLine = std::max(LongestLine, In);
				if (Q == HeroLine && Day == 2 && Sec > 11 * 3600 && Sec < 11 * 3600 + 20 * 60)
				{
					HeroSpotTaken += Line[0] >= 0 ? 1 : 0;
					BehindHero = std::max(BehindHero, In);
				}
				const FSlot& Front = W.Slots[(size_t)W.Queues[(size_t)Q][0]];
				if (Line[0] >= 0 && W.Places[(size_t)Front.Place].Id == "P-MARKET")
				{
					// a shopper at a stall's counter with its seller within 4 m (LyudBarks::AtCounter's distance)
					for (const FPerson& S : W.People)
					{
						if (S.Place == Front.Place && S.State == EState::Doing && S.Activity >= 0 && W.Activities[S.Activity].bStaff &&
							(S.Pos - W.People[(size_t)Line[0]].Pos).Len2D() < 4.f)
						{
							MarketServed++;
							break;
						}
					}
				}
			}
			if (OldPostman >= 0)
			{
				// Wednesday and Thursday (a day off for the town, not for him): the window less ten minutes at either end
				const FPerson& P = W.People[(size_t)OldPostman];
				const bool bOnStep = P.Place == PostmanStep && P.State == EState::Doing && P.Activity >= 0 && W.Activities[(size_t)P.Activity].Id == "post_wait";
				const bool bWindow = (Day == 2 || Day == 3) && H > 9.17f && H < 11.83f;
				PostmanWindow += bWindow ? 1 : 0;
				PostmanOnStep += bWindow && bOnStep ? 1 : 0;
				PostmanOffHours += bOnStep && (H < 8.5f || H > 12.5f) ? 1 : 0;
			}
			for (const FPerson& P : W.People)
			{
				if (P.Key == "vetrov_gordey" && P.Activity >= 0 && P.State == EState::Doing)
				{
					const std::string& A = W.Activities[(size_t)P.Activity].Id;
					Keeper[A] += 1.0;
					// (he may go up a little before the duty, when the walk is short)
					KeeperLampOff += A == "lamp_light" && (W.Hour < W.Sunset - 1.f || W.Hour > W.Sunset + 0.75f) ? 1 : 0;
					if (A.rfind("weather_obs_", 0) == 0)
					{
						KeeperObsOff += std::fabs(W.Hour - std::atof(A.c_str() + 12)) > 0.5f ? 1 : 0;
					}
				}
				if (!P.bTown)
				{
					continue;
				}
				Aton.Minute(W, P);
				if (P.Activity >= 0 && P.State == EState::Doing)
				{
					const std::string& Id = W.Activities[P.Activity].Id;
					if (Id == "cinema_day" || Id == "cinema_evening")
					{
						CinemaNow++;
						CinemaGoers.insert(P.Id);
						// a session is an hour and a half from 15:00 or 19:00 (and the walk there)
						CinemaOff += (W.Hour > 14.5f && W.Hour < 17.4f) || (W.Hour > 18.5f && W.Hour < 21.4f) ? 0 : 1;
					}
					else if (Id == "tend_allotment" || Id == "water_allotment")
					{
						BedStrangers += P.Slot >= 0 && W.Slots[(size_t)P.Slot].Owner == P.Id ? 0 : 1;
					}
					else if (Id == "play_piano")
					{
						PianoNow++;
					}
					else if (Id == "skip_stones")
					{
						StonesDark += (W.Hour < 7.f || W.Hour > 20.f) ? 1 : 0;
						StonesGale += W.Wind > 9.f ? 1 : 0;
					}
					else if (Id == "read_paper")
					{
						PaperLate += W.Hour > 12.6f ? 1 : 0;
					}
					else if (Id == "post_round" && P.Pose != EPose::Walk && P.Slot >= 0)
					{
						PostStops.insert(P.Slot);
					}
					else if (Id == "walk_dog" || Id == "walk_dog_late")
					{
						DogWalkers.insert(P.Id);
						// each dog has its own hours (tools/town/town_pets.py): they set off up to half an hour ahead and are back on time
						bool bOnHours = false;
						for (const auto& D : P.Duties)
						{
							bOnHours |= D.Activity == Id && W.Hour > D.From - 0.5f && W.Hour < D.To + 0.05f;
						}
						DogOff += bOnHours ? 0 : 1;
					}
				}
				if (P.Activity >= 0 && (P.State == EState::Doing || P.State == EState::Away))
				{
					Minutes[W.Activities[P.Activity].Id] += 1.0;
					if (W.Activities[P.Activity].Id.compare(0, 8, "fly_kite") == 0 && P.State == EState::Doing)
					{
						KitesDark += (W.Hour < 7.f || W.Hour > 20.f) ? 1 : 0;
						KitesOffWind += (W.Wind < 2.f || W.Wind > 15.f) ? 1 : 0;
						KiteWindLo = std::min(KiteWindLo, W.Wind);
						KiteWindHi = std::max(KiteWindHi, W.Wind);
					}
				}
				// (not those away on their stay, who need nothing: the sanatorium's guests of another week, the cruising
				// townsfolk's twins of the motor ship out of her weekend)
				if (P.N[(int)ENeed::Hunger] > 0.95f && P.Pose != EPose::Sleep && !W.Gone(P))
				{
					Hungry[P.Key] += 1.f;
				}
				if (&P == &W.People.back())
				{
					CinemaPeak = std::max(CinemaPeak, CinemaNow);
					PianoTwo += PianoNow > 1 ? 1 : 0;
					CinemaNow = PianoNow = 0;
				}
				const bool bWay = P.State == EState::Going || P.State == EState::Waiting || P.State == EState::Riding;
				if (!bWay)
				{
					Since.erase(P.Id);
				}
				else if (!Since.count(P.Id))
				{
					Since[P.Id] = W.Time;
				}
				else if (W.Time - Since[P.Id] > Longest)
				{
					Longest = W.Time - Since[P.Id];
					LongestWho = P.Key;
				}
			}
			for (const FSlot& S : W.Slots)
			{
				Overbooked += (int)S.Users.size() > S.Capacity ? 1 : 0;
			}
		}
		W.UpdateLights(Changed);
		auto LitNow = [&]() { int N = 0; for (size_t I = 0; I < W.FlatLit.size(); I++) N += W.FlatLit[I] == 1 ? 1 : 0; return N; };
		if (Day == 2 && Sec == 21 * 3600) Lit21 = LitNow();
		if (Day == 2 && Sec == 12 * 3600) Lit12 = LitNow();
		if (Day == 2 && Sec == 12 * 3600) { W.StaffOnShift("restaurant", "waiter", Staff); Waiters12 = (int)Staff.size(); }
		if (Day == 2 && Sec == 11 * 3600) GuestsAt11 = GuestsSeated();
		if (Day == 2 && Sec == 13 * 3600 + 55 * 60) GuestsAtLunch = GuestsSeated();
		if (Day == 2 && Sec == 10 * 3600) { W.StaffOnShift("P-MARKET", "seller", Staff); Sellers10 = (int)Staff.size(); W.StaffOnShift("P-SCHOOL", "pupil", Staff); Pupils10 = (int)Staff.size(); }
		if (Day == 3 && Sec == 10 * 3600) { W.StaffOnShift("P-SCHOOL", "pupil", Staff); PupilsOff = (int)Staff.size(); }
		if (Day == 2 && Sec == 20 * 3600)
		{
			const int Sq = W.FindPlace("S-SQUARE");
			AtSquare = 0;
			for (const FPerson& P : W.People) AtSquare += P.Place == Sq && P.State == EState::Doing ? 1 : 0;
		}
		if (Day == 3 && Sec == 3 * 3600)
		{
			Lit03 = LitNow();
			for (const FPerson& P : W.People)
			{
				if (!P.bTown) continue;
				const bool bSleep = P.Pose == EPose::Sleep && P.Place == P.Home;
				(bSleep ? Asleep03 : Awake03)++;
				AwakeNightType03 += !bSleep && (P.Chronotype == "night" || P.Chronotype == "owl") ? 1 : 0;
			}
		}
	}
	int Fed = 0, Starving = 0;
	for (const FPerson& P : W.People)
	{
		if (P.bTown)
		{
			Fed += Meals[P.Key] >= 2 ? 1 : 0;
			Starving += Hungry[P.Key] > 180.f ? 1 : 0;
		}
	}
	std::printf("  minutes by activity (townsfolk, 36 h):");
	for (const auto& M : Minutes) std::printf(" %s %.0f", M.first.c_str(), M.second);
	std::printf("\n");
	CHECK(Asleep03 > Town * 0.8, "Thursday 03:00: most asleep in their own beds (%d asleep, %d up)", Asleep03, Awake03);
	CHECK(AwakeNightType03 > 0, "... but the night owls are up (%d)", AwakeNightType03);
	CHECK(Minutes["fly_kite"] > 0 && KitesDark == 0 && KitesOffWind == 0, "children fly kites by day in a breeze (%.0f person-minutes in %.1f-%.1f m/s; %d in the dark, %d in a calm or a gale)",
		Minutes["fly_kite"], KiteWindLo, KiteWindHi, KitesDark, KitesOffWind);
	CHECK(W.FindActivity("fly_kite_stunt") < 0 || Minutes["fly_kite_stunt"] + Minutes["fly_kite_delta"] + Minutes["fly_kite_dragon"] > 0,
		"... and not only children (stunt %.0f, delta %.0f, dragon %.0f person-minutes; %.0f watching)",
		Minutes["fly_kite_stunt"], Minutes["fly_kite_delta"], Minutes["fly_kite_dragon"], Minutes["watch_kites"]);
	if (W.FindActivity("cinema_day") >= 0)
	{
		CHECK(CinemaPeak >= 12 && CinemaPeak <= 150 && CinemaOff == 0, "the Rassvet's sessions have a house (%d at once at the fullest, %zu went in 36 h; %d person-minutes out of a session)",
			CinemaPeak, CinemaGoers.size(), CinemaOff);
		CHECK(Minutes["dominoes"] > 60 && Minutes["san_cure"] > 60, "the old play dominoes at the sanatorium and take its waters (%.0f, %.0f person-minutes)",
			Minutes["dominoes"], Minutes["san_cure"]);
		CHECK(Minutes["tend_allotment"] + Minutes["water_allotment"] > 60 && BedStrangers == 0, "the allotment's keepers work their own beds (%.0f + %.0f person-minutes, %d at somebody else's)",
			Minutes["tend_allotment"], Minutes["water_allotment"], BedStrangers);
		CHECK(Minutes["read_paper"] > 60 && PaperLate == 0, "the morning paper is read on the benches (%.0f person-minutes, %d after half past twelve)", Minutes["read_paper"], PaperLate);
		CHECK(Minutes["skip_stones"] > 60 && StonesDark == 0 && StonesGale == 0, "stones are skipped off the beach by day on a quiet sea (%.0f person-minutes; %d in the dark, %d in a gale)",
			Minutes["skip_stones"], StonesDark, StonesGale);
		CHECK(Minutes["play_piano"] < 400 && PianoTwo == 0, "the piano in the hall is played now and then, by one at a time (%.0f person-minutes)", Minutes["play_piano"]);
		CHECK(PostStops.size() >= 12, "the postman's round goes from door to door (%zu doors in 36 h, %.0f person-minutes)", PostStops.size(), Minutes["post_round"]);
	}
	if (W.FindPlace("S-ATON-WALK") >= 0)
	{
		Aton.Report("Wednesday-Thursday");
		CHECK(Aton.Islands == 0, "the Aton coast's places are on the town's side of the walk grid (%d cut off)", Aton.Islands);
		// (a sit there at its shortest is 15 minutes, activities.json: one of them is the row met; on a cool weekday one or
		// two of the walkers sit, so a bar of more than 20 failed on a single 20-minute sit, #328)
		CHECK(Aton.Min["walk_aton"] > 60 && Aton.Min["sit_belvedere"] >= 15, "people walk the shoulder trail and sit at the belvedere (%.0f, %.0f person-minutes)",
			Aton.Min["walk_aton"], Aton.Min["sit_belvedere"]);
		CHECK(Aton.OffTrail == 0, "... and keep to the trail (%d person-minutes over 15 m off it; farthest %.1f m)", Aton.OffTrail, Aton.Farthest);
		CHECK(Aton.Min["mend_nets"] > 30 && Aton.LateNets == 0, "old fishermen mend nets by the boat shed in the morning (%.0f person-minutes, %d after 13:00)",
			Aton.Min["mend_nets"], Aton.LateNets);
		CHECK(Aton.Min["watch_starlings"] > 0 && Aton.HideOff == 0, "birdwatchers sit in the hide only round sunset (%.0f person-minutes, %d away from it)",
			Aton.Min["watch_starlings"], Aton.HideOff);
		CHECK(Aton.Min["play_brook"] > 0 && Aton.BrookSchool == 0, "children play at the brook's stones after school (%.0f person-minutes, %d in school hours)",
			Aton.Min["play_brook"], Aton.BrookSchool);
		CHECK(Aton.Night == 0, "nobody on the Aton coast at night (%d person-minutes between 22:00 and 05:00)", Aton.Night);
		CHECK(Aton.Min["tend_hives"] == 0 && Aton.Min["orchard_picnic"] == 0, "... no bees or picnics on a cool weekday (%.0f, %.0f)", Aton.Min["tend_hives"], Aton.Min["orchard_picnic"]);
	}
	if (bKeeper)
	{
		std::printf("  the keeper: lamp_light %.0f, lamp_watch %.0f, lamp_out %.0f, lens_polish %.0f, obs %.0f/%.0f/%.0f min\n", Keeper["lamp_light"],
			Keeper["lamp_watch"], Keeper["lamp_out"], Keeper["lens_polish"], Keeper["weather_obs_8"], Keeper["weather_obs_14"], Keeper["weather_obs_20"]);
		CHECK(Keeper["lamp_light"] > 20 && KeeperLampOff == 0, "the lighthouse keeper lights the lamp round sunset (%.0f min, %d away from it)",
			Keeper["lamp_light"], KeeperLampOff);
		CHECK(Keeper["weather_obs_14"] + Keeper["weather_obs_20"] > 0 && KeeperObsOff == 0, "... reads the weather screen at its hours (%.0f min, %d off the hour)",
			Keeper["weather_obs_8"] + Keeper["weather_obs_14"] + Keeper["weather_obs_20"], KeeperObsOff);
		CHECK(Keeper["lamp_watch"] > 20, "... and keeps the evening watch in the tower (%.0f min)", Keeper["lamp_watch"]);
	}
	if (W.FindActivity("walk_dog") >= 0)
	{
		CHECK(DogWalkers.size() >= 8 && Minutes["walk_dog"] > 150 && Minutes["walk_dog_late"] > 100 && DogOff == 0,
			"the dogs' owners take them out morning and evening (%zu owners, %.0f + %.0f person-minutes, %d off the hours)", DogWalkers.size(), Minutes["walk_dog"], Minutes["walk_dog_late"], DogOff);
	}
	CHECK(Minutes["watch_sunrise"] > 0, "early risers watch the sunrise (%.0f person-minutes)", Minutes["watch_sunrise"]);
	CHECK(Minutes["night_walk"] > 0, "somebody walks at night (%.0f person-minutes)", Minutes["night_walk"]);
	CHECK(Minutes["sit_bench"] > 300, "people sit on the benches (%.0f person-minutes)", Minutes["sit_bench"]);
	CHECK(Minutes["work_town"] > 3000 && Minutes["work_office"] > 1000, "the town's shops, cafés and offices are staffed (%.0f / %.0f person-minutes)", Minutes["work_town"], Minutes["work_office"]);
	CHECK(Minutes["eat_out"] + Minutes["coffee"] > 200, "people eat out and have coffee (%.0f + %.0f)", Minutes["eat_out"], Minutes["coffee"]);
	CHECK(Waiters12 > 0, "Wednesday 12:00: waiters on shift at the restaurant (%d)", Waiters12);
	CHECK(Dining >= 0 && Guests == 4, "the sanatorium's dining room is in the town and four of its guests are here now (%d)", Guests);
	CHECK(GuestsAtLunch == Guests && GuestsAt11 == 0, "Wednesday 13:55 the guests eat at their own chairs (%d of %d), at 11:00 none (%d)", GuestsAtLunch, Guests, GuestsAt11);
	CHECK(Sellers10 > 0, "Wednesday 10:00: sellers at the market (%d)", Sellers10);
	CHECK(!W.Queues.empty() && LongestLine >= 2 && W.QueueMoves > 0, "queues form at the counters and move up (%d lines, longest %d, %d steps up)",
		(int)W.Queues.size(), LongestLine, W.QueueMoves);
	CHECK(GapMinutes < 30, "a line fills from the front: few person-minutes behind an empty spot (%d)", GapMinutes);
	CHECK(MarketServed > 30, "market shoppers stand at a stall's counter with its seller (%d person-minutes)", MarketServed);
	CHECK(HeroLine >= 0 && HeroSpotTaken == 0, "the hero at a kiosk's window: nobody takes his spot (%d minutes; %d in the line behind him)",
		HeroSpotTaken, BehindHero);
	CHECK(CrowdSent == 3 && BehindHero >= 2, "a crowd sent to his line stands behind him (%d sent, %d behind)", CrowdSent, BehindHero);
	CHECK(BackLine >= 0 && AheadOfBack == 0 && BackSent >= 1 && BehindBack >= 1,
		"the hero at the back of an empty line holds his place: nobody steps in front of him (%d person-minutes), newcomers join behind (%d sent, %d behind)",
		AheadOfBack, BackSent, BehindBack);
	CHECK(OldPostman >= 0 && PostmanStep >= 0 && PostmanOnStep >= PostmanWindow * 9 / 10 && PostmanOffHours == 0,
		"the old postman waits on his step for the post round (%d of %d minutes of 9:10-11:50 Wednesday and Thursday, %d off its hours)",
		PostmanOnStep, PostmanWindow, PostmanOffHours);
	CHECK(Pupils10 > 10, "Wednesday 10:00: pupils at school (%d)", Pupils10);
	CHECK(PupilsOff == 0, "Thursday (a day off) 10:00: nobody at school (%d)", PupilsOff);
	CHECK(AtSquare > 40, "a holiday on the square at 20:00 draws the town (%d there)", AtSquare);
	CHECK(Lit12 == 0, "windows dark at noon (%d lit)", Lit12);
	CHECK(Lit21 > Occupied * 0.33, "windows lit at 21:00, a holiday on the square still on (%d of %d lived-in flats with windows)", Lit21, Occupied);
	CHECK(Lit03 >= 0 && Lit03 < Occupied * 0.2, "few windows lit at 03:00 (%d)", Lit03);
	CHECK(Fed > Town * 0.9, "townsfolk eat at least twice in 36 h (%d of %d)", Fed, Town);
	CHECK(Starving < Town * 0.03, "few stay very hungry for 3 hours (%d)", Starving);
	CHECK(Overbooked == 0, "no slot overbooked (%d)", Overbooked);
	CHECK(Longest < 100 * 60, "nobody on the way for more than 100 min (the island by train included) (%.0f min, %s)", Longest / 60.0, LongestWho.c_str());
	CHECK(Ms / Steps < 2.0, "a step of the whole town costs %.3f ms (%zu people)", Ms / Steps, W.People.size());
	{
		// a load at Friday 02:00, as the game does it: the townsfolk placed over a few steps, the windows mostly dark
		W.Opt.SettleBatch = 120;
		FClock::At(4, 2.f).Set(W);
		auto T0 = std::chrono::steady_clock::now();
		W.Resettle();
		const double ResettleMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		double WorstMs = 0.0;
		int SettleSteps = 0;
		for (; SettleSteps < 60 && W.Settling(); SettleSteps++)
		{
			T0 = std::chrono::steady_clock::now();
			W.Step(0.25f);
			WorstMs = std::max(WorstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
		}
		W.FlatLit.assign(W.Places.size(), -1);
		W.UpdateLights(Changed);
		int LitLoad = 0, Unplaced = 0;
		for (size_t I = 0; I < W.FlatLit.size(); I++) LitLoad += W.FlatLit[I] == 1 ? 1 : 0;
		for (const FPerson& P : W.People) Unplaced += P.bTown && P.Activity < 0 && P.State == EState::Idle ? 1 : 0;
		CHECK(!W.Settling() && Unplaced < Town * 0.05, "a load places the townsfolk over %d steps (%d unplaced; Resettle %.1f ms, worst step %.1f ms)", SettleSteps, Unplaced, ResettleMs, WorstMs);
		CHECK(LitLoad < Occupied * 0.2, "after a load at 02:00 few windows are lit (%d of %d)", LitLoad, Occupied);
	}
	{
		// a festival night: Saturday's dance on the square till 02:30, everybody up for it but the small children
		W.Opt.SettleBatch = 0;
		FClock N = FClock::At(5, 19.f);
		N.Set(W);
		W.Resettle();
		W.SetGathering("test_dance", "S-SQUARE", 21.f, 2.5f, 1.6f, EGatherMode::Mingle, false, V3());
		W.SetStayUp(26.5f);
		const double End = N.Seconds + 6.5 * 3600.0;   // 01:30
		while (N.Seconds < End)
		{
			N.Seconds += 1.0;
			N.Set(W);
			W.Step(1.f);
		}
		const int Sq = W.FindPlace("S-SQUARE");
		int Dancing = 0, KidsUp = 0;
		for (const FPerson& P : W.People)
		{
			if (!P.bTown) continue;
			Dancing += P.Place == Sq && P.State == EState::Doing && P.Age >= 12 ? 1 : 0;
			KidsUp += P.Age < 12 && P.Activity >= 0 && W.Activities[P.Activity].Pose != EPose::Sleep ? 1 : 0;
		}
		W.SetStayUp(0.f);
		W.ClearGathering("test_dance");
		CHECK(Dancing > 40, "a festival night: at 01:30 the square still dances (%d)", Dancing);
		CHECK(KidsUp < 10, "... but the small children are in bed (%d up)", KidsUp);
	}
	if (W.FindPlace("S-ATON-WALK") >= 0)
	{
		// a warm Saturday on the Aton coast, then a rainy Sunday: the bees and the picnic come out, the rain sends all home
		auto Spell = [&W](int Weekday, float From, float Hours, float TempC, bool bRain, AtonWatch& Watch)
		{
			W.Opt.SettleBatch = 0;
			W.TempC = TempC;
			W.bRain = bRain;
			W.Rain = bRain ? 0.7f : 0.f;
			FClock S = FClock::At(Weekday, From);
			S.Set(W);
			W.Resettle();
			const double End = S.Seconds + Hours * 3600.0;
			int Tick = 0;
			while (S.Seconds < End)
			{
				S.Seconds += 1.0;
				S.Set(W);
				W.Step(1.f);
				if (++Tick % 60 == 0 && Tick > 30 * 60)       // after the first half hour (those already out go home)
				{
					for (const FPerson& P : W.People) if (P.bTown) Watch.Minute(W, P);
				}
			}
			W.TempC = 12.f;
			W.bRain = false;
			W.Rain = 0.f;
		};
		AtonWatch Warm(W), Wet(W);
		Spell(5, 9.f, 8.f, 21.f, false, Warm);
		Warm.Report("a warm Saturday");
		CHECK(Warm.Min["tend_hives"] > 20 && Warm.Min["orchard_picnic"] > 20, "a warm Saturday: the beekeeper at the hives, families at the orchard's table (%.0f, %.0f person-minutes)",
			Warm.Min["tend_hives"], Warm.Min["orchard_picnic"]);
		CHECK(Warm.Min["walk_aton"] > Aton.Min["walk_aton"] * 0.25f && Warm.OffTrail == 0, "... and the trail is walked (%.0f person-minutes, %d off it; farthest %.1f m)", Warm.Min["walk_aton"], Warm.OffTrail, Warm.Farthest);
		Spell(6, 9.f, 6.f, 14.f, true, Wet);
		Wet.Report("a rainy Sunday");
		// (the life's rain rule: nobody chooses the open air gladly in the rain, and whoever is caught by it goes home; a few
		// who love the open air still try a short walk and turn back)
		CHECK(Wet.Total() < Warm.Total() * 0.06, "a rainy Sunday: the Aton coast all but empties (%.0f person-minutes after the first half hour against %.0f on the warm day)",
			Wet.Total(), Warm.Total());
	}
	if (W.FindActivity("fly_kite_stunt") >= 0)
	{
		// kite afternoons (docs/kites.md "Kite afternoons"): a warm Saturday from half past ten in a given wind. Counted each
		// minute between noon and five (the test's sun sets at 17:15): how many kites are up at once, of which kind, who watches, where they stand.
		struct FKiteDay
		{
			int Peak = 0, PeakWatch = 0, OnPier = 0, Minutes = 0;
			double Sum = 0.0, Watch = 0.0;
			std::map<std::string, double> Kind;
			double Mean() const { return Minutes ? Sum / Minutes : 0.0; }
		};
		auto KiteDay = [&W](float WindMs, float TempC, bool bRain, float Till)
		{
			FKiteDay D;
			W.Opt.SettleBatch = 0;
			W.TempC = TempC;
			W.bRain = bRain;
			W.Rain = bRain ? 0.7f : 0.f;
			W.Wind = WindMs;
			FClock S = FClock::At(5, 10.5f);
			S.Set(W);
			W.Resettle();
			const double End = S.Seconds + (Till - 10.5) * 3600.0;
			int Tick = 0;
			while (S.Seconds < End)
			{
				S.Seconds += 1.0;
				S.Set(W);
				W.Wind = WindMs;
				W.Step(1.f);
				if (++Tick % 60 == 0 && W.Hour >= 12.f && W.Hour < 17.f)
				{
					int Up = 0, Watching = 0;
					for (const FPerson& P : W.People)
					{
						if (!P.bTown || P.Activity < 0 || P.State != EState::Doing) continue;
						const std::string& Id = W.Activities[(size_t)P.Activity].Id;
						if (Id.compare(0, 8, "fly_kite") == 0)
						{
							Up++;
							D.Kind[Id] += 1.0;
							D.OnPier += Id == "fly_kite_stunt" && P.Place >= 0 && W.Places[(size_t)P.Place].Kind == "pier" ? 1 : 0;
						}
						Watching += Id == "watch_kites" ? 1 : 0;
					}
					D.Peak = std::max(D.Peak, Up);
					D.PeakWatch = std::max(D.PeakWatch, Watching);
					D.Sum += Up;
					D.Watch += Watching;
					D.Minutes++;
				}
			}
			W.TempC = 12.f;
			W.bRain = false;
			W.Rain = 0.f;
			W.Wind = 5.f;
			return D;
		};
		FKiteDay Breeze = KiteDay(7.f, 21.f, false, 17.f);
		std::printf("  a kite afternoon, 7 m/s:");
		for (const auto& K : Breeze.Kind) std::printf(" %s %.0f", K.first.c_str(), K.second);
		std::printf(" (person-minutes 12-17)\n");
		CHECK(Breeze.Mean() >= 6.0 && Breeze.Mean() <= 16.0 && Breeze.Peak <= 24, "a warm Saturday in 7 m/s: roughly 8-15 kites up over the beach and the lookouts (%.1f on average, %d at most; %.1f watching, %d at most)",
			Breeze.Mean(), Breeze.Peak, Breeze.Minutes ? Breeze.Watch / Breeze.Minutes : 0.0, Breeze.PeakWatch);
		CHECK(Breeze.Kind["fly_kite"] > 0 && Breeze.Kind["fly_kite_stunt"] > 0 && Breeze.Kind["fly_kite_dragon"] > 0 && Breeze.Kind["fly_kite_delta"] == 0 && Breeze.OnPier == 0,
			"... children's kites, stunt kites and a dragon, no delta in that much air, no stunt kite on the pier (%d)", Breeze.OnPier);
		FKiteDay Light = KiteDay(3.5f, 21.f, false, 15.f);
		CHECK(Light.Kind["fly_kite_delta"] > 0 && Light.Kind["fly_kite_stunt"] == 0 && Light.Kind["fly_kite_dragon"] == 0 && Light.Mean() >= 2.0,
			"a light 3.5 m/s: the deltas' day (%.1f deltas on average of %.1f kites, %d at most; no stunt kites, no dragons)",
			Light.Minutes ? Light.Kind["fly_kite_delta"] / Light.Minutes : 0.0, Light.Mean(), Light.Peak);
		FKiteDay Calm = KiteDay(1.f, 21.f, false, 13.5f);
		FKiteDay Gale = KiteDay(16.f, 21.f, false, 13.5f);
		CHECK(Calm.Peak == 0 && Calm.PeakWatch == 0 && Gale.Peak == 0 && Gale.PeakWatch == 0, "a calm and a gale: no kites and nobody come to watch them (%d, %d)", Calm.Peak, Gale.Peak);
		FKiteDay Wet = KiteDay(7.f, 14.f, true, 14.5f);
		CHECK(Wet.Mean() < Breeze.Mean() * 0.25, "the same wind in the rain: few (%.1f on average, %d at most)", Wet.Mean(), Wet.Peak);
		FKiteDay Frost = KiteDay(7.f, -4.f, false, 14.5f);
		CHECK(Frost.Mean() < Breeze.Mean() * 0.4 && Frost.Kind["fly_kite_stunt"] == 0, "a frosty day: only a few children (%.1f on average, %d at most)", Frost.Mean(), Frost.Peak);
	}
	std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
	return Failures ? 1 : 0;
}

static int Day(int Argc, char** Argv, const char* TraceKey, bool bSummary = false)
{
	const float Start = Argc > 0 ? (float)std::atof(Argv[0]) : (bSummary ? 4.f : 16.f);
	const float Hours = Argc > 1 ? (float)std::atof(Argv[1]) : 24.f;
	const int Weekday = Argc > 2 ? std::atoi(Argv[2]) % 7 : (bSummary ? 2 : 1);
	FWorld W;
	std::ifstream Real(std::string(DataDir) + "/people_places.json");
	if (Real ? !W.Load(DataDir, AnimalsDir) : !LoadTest(W))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	FClock C = FClock::At(Weekday, Start);
	C.Set(W);
	if (Start == 16.f && Weekday == 1)
	{
		W.NewGame();
	}
	else
	{
		W.Resettle();
	}
	for (const FPerson& P : W.People)
	{
		if (!bSummary)
		{
			std::printf("%-9s %2d %-16s home %s\n", P.Key.c_str(), P.Age, P.Occupation.c_str(), P.Home >= 0 ? W.Places[P.Home].Id.c_str() : "-");
		}
	}
	// the summary: per person their day as blocks of what they did (10 minutes or more), the ways in between left out
	struct FBlock { float From; std::string What; double Secs; };
	std::vector<std::vector<FBlock>> Blocks(W.People.size());
	std::vector<int> Trains(W.People.size(), 0);
	FILE* F = std::fopen("Saved/PeopleSim/day.csv", "w");
	std::fprintf(F, "hour,key,activity,state,pose,x,y,z\n");
	FILE* A = std::fopen("Saved/PeopleSim/acts.txt", "w");
	const int Trace = TraceKey ? W.FindPerson(TraceKey) : -1;
	std::vector<std::string> Last(W.People.size());
	double Ms = 0.0;
	long Steps = 0;
	float NextRow = 0.f;
	const float Dt = 0.5f;
	for (double T = 0.0; T < Hours * 3600.0; T += Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		const auto T0 = std::chrono::high_resolution_clock::now();
		W.Step(Dt);
		Ms += std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - T0).count();
		Steps++;
		for (const FEvent& E : W.Events)
		{
			if (E.Kind == EEvent::Ride && W.People[E.Person].bTrain)
			{
				Trains[E.Person]++;
				const FPerson& P = W.People[E.Person];
				Blocks[E.Person].push_back({ W.Hour, std::string("train ") + (P.RailFrom >= 0 ? W.Places[P.RailFrom].Stop : "?") + ">"
					+ (P.RailTo >= 0 ? W.Places[P.RailTo].Stop : "?"), 600.0 });
			}
		}
		W.Events.clear();
		for (const FPerson& P : W.People)
		{
			if (P.Activity >= 0 && (P.State == EState::Doing || P.State == EState::Away || P.State == EState::Settling))
			{
				const std::string What = W.Activities[P.Activity].Id;
				std::vector<FBlock>& B = Blocks[P.Id];
				if (B.empty() || B.back().What != What)
				{
					if (!B.empty() && B.back().Secs < 600.0 && B.back().What.rfind("train", 0) != 0)
					{
						B.pop_back();       // a short one (a few minutes at the kiosk counts: shop)
					}
					if (B.empty() || B.back().What != What)
					{
						B.push_back({ W.Hour, What, 0.0 });
					}
				}
				B.back().Secs += Dt;
				if (What == "shop" && B.back().Secs < 600.0)
				{
					B.back().Secs = 600.0;
				}
			}
		}
		for (const FPerson& P : W.People)
		{
			const std::string Now = (P.Activity >= 0 ? W.Activities[P.Activity].Id : std::string("-")) + " " + StateName(P.State);
			if (Now != Last[P.Id])
			{
				Last[P.Id] = Now;
				static const char* DayNames[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
				std::fprintf(A, "%s %02d:%02d %-9s %s%s\n", DayNames[W.Weekday % 7], (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f),
					P.Key.c_str(), Now.c_str(), P.State == EState::Going ? (" -> " + (P.Place >= 0 ? W.Places[P.Place].Id : std::string())).c_str() : "");
				if (P.Id == Trace)
				{
					std::printf("%02d:%02d %s\n", (int)W.Hour, (int)(std::fmod(W.Hour, 1.f) * 60.f), W.Describe(P.Id).c_str());
					if (std::getenv("LYUD_TRACE_SCORES") && P.State == EState::Going)
					{
						std::printf("      scores: %s\n", W.Scores(P.Id).c_str());
					}
				}
			}
		}
		if (T >= NextRow)
		{
			NextRow += 30.f;
			for (const FPerson& P : W.People)
			{
				std::fprintf(F, "%.4f,%s,%s,%s,%s,%.2f,%.2f,%.2f\n", W.Hour, P.Key.c_str(), P.Activity >= 0 ? W.Activities[P.Activity].Id.c_str() : "-",
					StateName(P.State), PoseName(P.Pose), P.Pos.X, P.Pos.Y, P.Pos.Z);
			}
		}
	}
	std::fclose(F);
	std::fclose(A);
	if (bSummary)
	{
		static const char* DayNames[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
		std::printf("%s %02d:00, %.0f h (the residents of the Academgorodok; the club's people: run.sh day)\n", DayNames[Weekday], (int)Start, Hours);
		for (const FPerson& P : W.People)
		{
			if (P.Body == P.Mesh)
			{
				continue;
			}
			std::string Line;
			for (const FBlock& B : Blocks[P.Id])
			{
				if (B.Secs < 600.0)
				{
					continue;
				}
				char Buf[96];
				std::snprintf(Buf, sizeof Buf, "%s%02d:%02d %s", Line.empty() ? "" : ", ", (int)B.From, (int)(std::fmod(B.From, 1.f) * 60.f), B.What.c_str());
				Line += Buf;
			}
			std::printf("%-14s %2d %-15s %s\n", P.Key.c_str(), P.Age, P.Occupation.c_str(), Line.c_str());
		}
	}
	std::printf("%ld steps, %.4f ms a step for %d people\n", Steps, Ms / Steps, (int)W.People.size());
	return 0;
}

#include "town_week.h"
#include "winter_people.h"
#include "hero_bench_people.h"
#include "hero_seats_people.h"
#include "indoor_weather.h"
#include "book_club_people.h"
#include "cruise_people.h"
#include "street_people.h"
#include "town_days.h"
#include "town_pursuits.h"
#include "pursuits_rules.h"
#include "circle_guest.h"
#include "dance_people.h"
#include "promenade_people.h"
#include "wfair_people.h"
#include "fest_people.h"
#include "sailing_people.h"
#include "room_people.h"
#include "bench_people.h"
#include "spacing_people.h"
#include "alive_people.h"
#include "unique_people.h"
#include "soakflow_people.h"
#include "soak_people.h"
#include "watch_people.h"

int main(int Argc, char** Argv)
{
	const std::string Mode = Argc > 1 ? Argv[1] : "test";
	if (Mode == "test")
	{
		return Test();
	}
	if (Mode == "bench")
	{
		return BenchTown(Argc, Argv);
	}
	if (Mode == "spacing" || Mode == "groups")
	{
		const int R = Spacing(Argc - 2, Argv + 2, Mode == "groups");
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "alive")
	{
		const int R = Alive(Argc - 2, Argv + 2);
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "watch")
	{
		return Watch(Argc - 2, Argv + 2);
	}
	if (Mode == "soakflow")
	{
		return SoakFlowRun(Argc - 2, Argv + 2);
	}
	if (Mode == "soak")
	{
		const int R = Soak(Argc - 2, Argv + 2);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "unique")
	{
		return Unique(Argc - 2, Argv + 2);
	}
	if (Mode == "town")
	{
		return Town();
	}
	if (Mode == "week")
	{
		return Week();
	}
	if (Mode == "days")
	{
		return TownDays(Argc - 2, Argv + 2);
	}
	if (Mode == "pursuits")
	{
		return TownPursuits(Argc - 2, Argv + 2);
	}
	if (Mode == "pursuits_rules")
	{
		return PursuitsRules();
	}
	if (Mode == "circles")
	{
		const int R = CircleGuest(Argc - 2, Argv + 2);
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "bookclub")
	{
		const int R = BookClub();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "cruise")
	{
		const int R = CruisePeople();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "street")
	{
		const int R = StreetLife();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "dances")
	{
		const int R = Dances();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "rooms")
	{
		const int R = Rooms();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "wfair")
	{
		const int R = WeekendFair();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "festcrowd")
	{
		const int R = FestCrowd();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "wfair_edges")
	{
		const int R = WeekendFairEdges();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "promenade")
	{
		const int R = Promenade();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "guests")
	{
		const int R = GuestsRota();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "heroseats")
	{
		const int R = HeroSeats();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "herobench")
	{
		const int R = HeroBench();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "winter")
	{
		const int R = Winter();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R;
	}
	if (Mode == "sailing")
	{
		const int R = Sailing();
		std::printf(Failures ? "%d FAILED\n" : "all ok\n", Failures);
		return R || Failures ? 1 : 0;
	}
	if (Mode == "weather")
	{
		return IndoorWeather();
	}
	if (Mode == "day")
	{
		return Day(Argc - 2, Argv + 2, nullptr);
	}
	if (Mode == "summary")
	{
		return Day(Argc - 2, Argv + 2, nullptr, true);
	}
	if (Mode == "trace" && Argc > 2)
	{
		return Day(Argc - 3, Argv + 3, Argv[2]);
	}
	std::printf("usage: run.sh test | day [start_hour hours] | trace <key> [start_hour hours]\n");
	return 1;
}

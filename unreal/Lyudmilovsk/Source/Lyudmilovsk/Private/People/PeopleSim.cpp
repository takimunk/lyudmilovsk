#include "PeopleSim.h"
#include "PeopleManners.h"
#include "../Common/LyudModelMath.h"

#include <cstring>
#include <algorithm>
#include <iterator>
#include <type_traits>
#include <cmath>
#include <limits>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace LyudPeople
{

	namespace
	{
		constexpr float HourS = 3600.f;
		constexpr float SitSeconds = 2.4f;      // the SitDown / StandUp clips
		constexpr float LieSeconds = 3.f;       // LieDown / GetUp

		/** How much each need grows by itself per hour awake (Tired: per hour awake; while asleep it is the sleep's). */
		const float Grow[NumNeeds] = { 0.17f, 0.062f, 0.08f, 0.09f, 0.035f, 0.035f, 0.05f };

		using LyudModelMath::F::Clamp01;

		std::string ReadFileStd(const std::string& Path)
		{
			std::ifstream F(Path, std::ios::binary);
			if (!F)
			{
				return std::string();
			}
			std::stringstream SS;
			SS << F.rdbuf();
			return SS.str();
		}

		V3 Vec(const LyudJson::FValue& V) { return V3(V[0].F(), V[1].F(), V[2].F()); }

		std::vector<V3> Line(const LyudJson::FValue& V)
		{
			std::vector<V3> Out;
			for (const LyudJson::FValue& P : V.Items)
			{
				Out.push_back(Vec(P));
			}
			return Out;
		}

		bool Same(const V3& A, const V3& B) { return (A - B).Len() < 0.02f; }

		/** A bench out of doors with no approach of its own: they come up to stand before it (the seat clips' standing
		 *  point, 30 cm in front: blender/humans/life_anims.py), never onto the seat's own point through the bench. So
		 *  too a bench of another place's (the promenade's kerb seats, the pond's, a yard's, a kiosk's): a walk's stop
		 *  there stood on the seat's point, in the bench (run.sh soak, furniture). */
		void SeatApproach(const FPlace& Pl, FSlot& Sl, bool bGiven)
		{
			if (!bGiven && !Pl.bIndoor && Sl.Height > 0.f && (Pl.Kind == "bench" || Pl.Kind == "fountain" || Sl.Kind == "bench"))
			{
				const float A = Sl.Yaw / 57.29578f;
				Sl.Approach = Sl.Pos + V3(std::cos(A) * 0.3f, std::sin(A) * 0.3f, 0.f);
				Sl.bFrontApproach = true;
			}
		}

		float PeopleSimYawTo(const V3& From, const V3& To)
		{
			return std::atan2(To.Y - From.Y, To.X - From.X) * 57.29578f;
		}

		float WrapYaw(float D)
		{
			while (D > 180.f)
			{
				D -= 360.f;
			}
			while (D < -180.f)
			{
				D += 360.f;
			}
			return D;
		}

		bool Has(const std::vector<std::string>& V, const std::string& S)
		{
			return std::find(V.begin(), V.end(), S) != V.end();
		}
	}

	static const char* NeedNames[] = { "hunger", "tired", "social", "fun", "nature", "mind", "sun" };
	static const char* PoseNames[] = { "hidden", "stand", "walk", "talk", "look", "sit", "computer", "eat", "read", "sleep", "work", "shovel", "skate", "walrus" };
	static_assert(sizeof(PoseNames) / sizeof(PoseNames[0]) == (size_t)EPose::Num, "a name for every pose (EPose)");
	static const char* StateNames[] = { "idle", "going", "riding", "settling", "doing", "leaving", "away", "waiting" };
	static const char* EventNames[] = { "Start", "Arrive", "Leave", "TalkStart", "TalkEnd", "Ride", "Away", "Back", "StreetMeet", "StreetNod", "DoorHold", "Got", "Used", "Watch" };
	static_assert(sizeof(EventNames) / sizeof(EventNames[0]) == (size_t)EEvent::Num, "a name for every event (EEvent)");

	const char* NeedName(ENeed N) { return N < ENeed::Num ? NeedNames[(int)N] : "?"; }
	const char* PoseName(EPose P) { return P < EPose::Num ? PoseNames[(int)P] : "?"; }
	const char* StateName(EState S) { return S < EState::Num ? StateNames[(int)S] : "?"; }
	const char* EventName(EEvent E) { return E < EEvent::Num ? EventNames[(int)E] : "?"; }

	ENeed NeedFromName(const std::string& S)
	{
		for (int I = 0; I < NumNeeds; I++)
		{
			if (S == NeedNames[I])
			{
				return (ENeed)I;
			}
		}
		return ENeed::Num;
	}

	EPose PoseFromName(const std::string& S)
	{
		for (int I = 0; I < (int)EPose::Num; I++)
		{
			if (S == PoseNames[I])
			{
				return (EPose)I;
			}
		}
		return EPose::Stand;
	}

	bool FSlot::Free(int Person) const
	{
		if (std::find(Users.begin(), Users.end(), Person) != Users.end())
		{
			return true;
		}
		// (a seat of another place's on this very seat taken: the one seat is somebody's already, FWorld::LinkSameSeats)
		return (int)Users.size() < Capacity && Blocked <= 0;
	}

	// --- loading ------------------------------------------------------------------------------------------

	bool FWorld::Load(const std::string& Dir, const std::string& AnimalsDir)
	{
		// whole files, through ReadFileFn when the host gave one (the game: FFileHelper), else std::ifstream
		auto ReadFile = [this](const std::string& Path) -> std::string
		{
			if (!ReadFileFn)
			{
				return ReadFileStd(Path);
			}
			std::string Out;
			return ReadFileFn(Path, Out) ? Out : std::string();
		};
		if (!AnimalsDir.empty())
		{
			Ground.ReadFileFn = ReadFileFn;
			bHasGround = Ground.Load(AnimalsDir);
			if (!bHasGround)
			{
				LastError = "walk grid: " + Ground.LastError;
				return false;
			}
		}
		const std::string Places_ = ReadFile(Dir + "/people_places.json");
		const std::string Acts = ReadFile(Dir + "/activities.json");
		const std::string Folk = ReadFile(Dir + "/people.json");
		if (Places_.empty() || Acts.empty() || Folk.empty())
		{
			LastError = "missing people_places.json, activities.json or people.json in " + Dir;
			return false;
		}
		if (!(LoadPlaces(Places_) && LoadActivities(Acts) && LoadPeople(Folk)))
		{
			return false;
		}
		// the town (tools/town/town_life.py): its buildings and spots, and the people who live in them
		const std::string TownPlaces = bLoadTown ? ReadFile(Dir + "/town_places.json") : std::string();
		const std::string Townsfolk = bLoadTown ? ReadFile(Dir + "/townsfolk.json") : std::string();
		// (one Index for all of it, here, not one after each part)
		bLoading = true;
		const bool bTownOk = (TownPlaces.empty() || LoadTownPlaces(TownPlaces)) && (Townsfolk.empty() || LoadTownsfolk(Townsfolk));
		// the winter's places (tools/winter_play/winter_play.py: the rink, the banya, the ice hole), after the town's (their
		// ways on start on the town's ground); the residents' life without the town has them too
		const std::string Spots = bTownOk ? ReadFile(Dir + "/winter_spots.json") : std::string();
		// and the yards the children play in (tools/yard/yard_areas.py, docs/yard_games.md), in the same format
		const std::string Yards = bTownOk ? ReadFile(Dir + "/yard_spots.json") : std::string();
		// and the sailing school's (tools/sailing/sailing_people.py, docs/yacht_school.md "People (part F)"): the boathouse, the
		// boat park, the slip, the spectators' places; then who belongs to it (the members and their groups)
		const std::string Sail = bTownOk ? ReadFile(Dir + "/sailing_spots.json") : std::string();
		const bool bSpotsOk = (Spots.empty() || LoadSpots(Spots)) && (Yards.empty() || LoadSpots(Yards)) && (Sail.empty() || LoadSpots(Sail));
		// the motor ship's people (tools/ship/cruise_people.py, docs/ship.md): her places (island 4: no way to or from the
		// town), her own activities and her crew, band, tourists and the cruising townsfolk's twins, after everything else so
		// that nobody's id (and so nobody's dice) moves; with the town only, and nothing at all without the files
		const bool bShip = bTownOk && bSpotsOk && bLoadTown;
		const std::string ShipPlaces = bShip ? ReadFile(Dir + "/ship_places.json") : std::string();
		const std::string ShipActs = bShip ? ReadFile(Dir + "/ship_activities.json") : std::string();
		const std::string ShipPeople = bShip ? ReadFile(Dir + "/ship_people.json") : std::string();
		bool bShipOk = (ShipPlaces.empty() || LoadTownPlaces(ShipPlaces)) && (ShipActs.empty() || LoadActivities(ShipActs, true));
		if (bShipOk && !ShipPeople.empty())
		{
			LyudJson::FValue ShipJ;
			bShipOk = LyudJson::Parse(ShipPeople, ShipJ, LastError) && AddPeople(ShipJ, false);
			if (!bShipOk)
			{
				LastError = "ship_people.json: " + LastError;
			}
		}
		bLoading = false;
		if (!bSpotsOk || !bShipOk)
		{
			return false;
		}
		const std::string Members = bTownOk ? ReadFile(Dir + "/sailing_members.json") : std::string();
		if (!Members.empty() && !LoadMembers(Members))
		{
			return false;
		}
		if (!bTownOk)
		{
			return false;
		}
		// what the weather draws people to (tools/town/weather_pull.py; none without the file)
		// the circles (tools/town/town_pursuits.py, docs/town_pursuits.md; none without the file)
		const std::string CircleText = bLoadTown ? ReadFile(Dir + "/circles.json") : std::string();
		if (!CircleText.empty() && !LoadCircles(CircleText))
		{
			return false;
		}
		const std::string PullText = ReadFile(Dir + "/weather_pull.json");
		if (!PullText.empty() && !LoadWeatherPull(PullText))
		{
			return false;
		}
		// the tables are whole: what their doubling as they were read left over given back (~5 MB of the slots' rows, the
		// places' and the activities'), a little room kept for the few added later (UpdateSnowSlots' place and its six)
		auto Trim = [](auto& Rows, size_t More)
		{
			if (Rows.capacity() > Rows.size() + More)
			{
				std::remove_reference_t<decltype(Rows)> Kept;
				Kept.reserve(Rows.size() + More);
				Kept.insert(Kept.end(), std::make_move_iterator(Rows.begin()), std::make_move_iterator(Rows.end()));
				Rows.swap(Kept);
			}
		};
		Trim(Slots, 16);
		Trim(Places, 4);
		Trim(Activities, 0);
		Trim(People, 0);
		Index();
		return true;
	}

	bool FWorld::LoadWeatherPull(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "weather_pull.json: " + LastError;
			return false;
		}
		Pulls.clear();
		for (const LyudJson::FValue& V : J["pull"].Items)
		{
			FWeatherPull Row;
			for (const LyudJson::FValue& K : V["kinds"].Items)
			{
				Row.Kinds.push_back(K.S());
			}
			for (const LyudJson::FValue& K : V["places"].Items)
			{
				Row.Ids.push_back(K.S());
			}
			Row.Rain = V["rain"].F(0.f);
			Row.Cold = V["cold"].F(0.f);
			Row.Hot = V["hot"].F(0.f);
			Row.Storm = V["storm"].F(0.f);
			Row.Dark = V["dark"].F(0.f);
			Pulls.push_back(Row);
		}
		IndexPulls();
		// and its own activities (waiting out the rain under a roof): after activities.json's, whose indices stay
		if (!J["activities"].Items.empty() && !LoadActivities(Text, true))
		{
			return false;
		}
		return true;
	}

	void FWorld::IndexPulls()
	{
		for (FPlace& Pl : Places)
		{
			Pl.Pull = -1;
			// an id names the place itself: it wins over a row of its kind
			for (int R = 0; R < (int)Pulls.size() && Pl.Pull < 0; R++)
			{
				Pl.Pull = Has(Pulls[(size_t)R].Ids, Pl.Id) ? R : -1;
			}
			for (int R = 0; R < (int)Pulls.size() && Pl.Pull < 0; R++)
			{
				Pl.Pull = Has(Pulls[(size_t)R].Kinds, Pl.Kind) ? R : -1;
			}
		}
	}

	float FWorld::WeatherPull(int Place) const
	{
		const int Row = Place >= 0 && Place < (int)Places.size() ? Places[(size_t)Place].Pull : -1;
		if (Row < 0)
		{
			return 0.f;
		}
		const FWeatherPull& W = Pulls[(size_t)Row];
		float V = 0.f;
		if (bRain)
		{
			V += W.Rain * (0.6f + 0.4f * std::min(1.f, Rain / 4.f));     // (Rain: mm/h; a steady rain 4)
		}
		if (TempC < 2.f)
		{
			V += W.Cold * std::min(1.f, (2.f - TempC) / 8.f);
		}
		if (TempC > 22.f && bSunUp && !bRain)
		{
			V += W.Hot * std::min(1.f, (TempC - 22.f) / 6.f);
		}
		if (Wind > 12.f)
		{
			V += W.Storm * std::min(1.f, (Wind - 12.f) / 8.f);
		}
		if (!bSunUp)
		{
			V += W.Dark;
		}
		return V;
	}

	bool FWorld::LoadActivities(const std::string& Text, bool bAppend)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "activities.json: " + LastError;
			return false;
		}
		if (!bAppend)
		{
			Activities.clear();
		}
		for (const LyudJson::FValue& V : J["activities"].Items)
		{
			FActivity A;
			A.Id = V["id"].S();
			for (const LyudJson::FValue& S : V["places"].Items)
			{
				A.Places.push_back(S.S());
			}
			for (const LyudJson::FValue& S : V["slots"].Items)
			{
				A.Slots.push_back(S.S());
			}
			A.Pose = PoseFromName(V["pose"].S("stand"));
			A.MinMinutes = V["minutes"][0].F(20.f);
			A.MaxMinutes = V["minutes"][1].F(A.MinMinutes);
			A.From = V["hours"][0].F(0.f);
			A.To = V["hours"][1].F(24.f);
			A.MinAge = V["ages"][0].I(0);
			A.MaxAge = V["ages"][1].I(200);
			for (const auto& F : V["meets"].Fields)
			{
				const ENeed N = NeedFromName(F.first);
				if (N != ENeed::Num)
				{
					A.Need[(int)N] = F.second.F();
				}
			}
			for (const auto& F : V["costs"].Fields)
			{
				const ENeed N = NeedFromName(F.first);
				if (N != ENeed::Num)
				{
					A.Cost[(int)N] = F.second.F();
				}
			}
			A.Base = V["base"].F(0.f);
			A.Trait = V["trait"].S();
			A.bDaylight = V["daylight"].F() > 0.f;
			A.bSunset = V["sunset"].F() > 0.f;
			A.bTalk = V["talk"].F() > 0.f;
			A.bWander = V["wander"].F() > 0.f;
			A.bRound = V["round"].F() > 0.f;
			A.bSnow = V["snow"].F() > 0.f;
			A.bSunrise = V["sunrise"].F() > 0.f;
			A.bHolidayOff = V["holiday"].S() == "off";
			A.bGather = V["gather"].F() > 0.f;
			A.bStaff = V["staff"].F() > 0.f;
			A.Pace = V["pace"].F(1.f);
			A.bRainOk = V["rain"].S() == "ok";
			A.bOnTime = V["on_time"].I(0) != 0;
			A.bShelter = V["shelter"].F() > 0.f;
			if (V["wind"].Size() == 2)
			{
				A.WindMin = V["wind"][size_t(0)].F();
				A.WindMax = V["wind"][size_t(1)].F();
			}
			A.When = V["when"].S();
			A.WhenId = A.When.empty() ? -1 : ConditionId(A.When);
			if (V["weekend_hours"].Size() == 2)
			{
				A.WkFrom = V["weekend_hours"][0].F();
				A.WkTo = V["weekend_hours"][1].F();
			}
			for (const auto& F : V["day_more"].Fields)
			{
				const int Day = std::atoi(F.first.c_str());
				if (Day >= 0 && Day < 7)
				{
					A.DayMore[Day] = F.second.F();
				}
			}
			if (V["loop"].Size() == 2)
			{
				A.LoopMin = V["loop"][0].F();
				A.LoopMax = std::max(A.LoopMin, V["loop"][1].F());
			}
			if (V["cycle"].Size() >= 2)
			{
				A.CycleRun = std::max(0.f, V["cycle"][0].F());
				A.CycleStand = std::max(1.f, V["cycle"][1].F());
				A.CycleOffset = V["cycle"].Size() > 2 ? V["cycle"][2].F() : 0.f;
			}
			if (V["dip"].Size() == 2)
			{
				A.DipMin = V["dip"][0].F();
				A.DipMax = std::max(A.DipMin, V["dip"][1].F());
			}
			A.Regulars = V["regulars"].F(0.f);
			A.Members = V["members"].S();
			A.MembersG = A.Members.empty() ? -1 : GroupId(A.Members);
			A.bAfloat = V["afloat"].F() > 0.f;
			if (V["temp"].Size() == 2)
			{
				A.TempMin = V["temp"][size_t(0)].F();
				A.TempMax = V["temp"][size_t(1)].F();
			}
			if (A.bGather)
			{
				const std::string M = V["mode"].S("mingle");
				A.GatherMode = M == "watch" ? (int)EGatherMode::Watch : M == "sit" ? (int)EGatherMode::Sit : M == "fair" ? (int)EGatherMode::Fair : (int)EGatherMode::Mingle;
			}
			if (V["wander_m"].Items.size() == 2)
			{
				A.WanderNear = V["wander_m"].Items[0].F();
				A.WanderFar = V["wander_m"].Items[1].F();
			}
			if (V["wander_pause"].Items.size() == 2)
			{
				A.PauseMin = V["wander_pause"].Items[0].F();
				A.PauseMax = V["wander_pause"].Items[1].F();
				A.bPauseSet = true;
			}
			// the days (PeopleDays.cpp)
			A.bPlan = V["plan"].F() > 0.f;
			A.bVisit = V["visit"].F() > 0.f;
			A.bOnce = V["once"].F() > 0.f;
			A.bSickOff = V["sick"].S() == "off";
			for (const LyudJson::FValue& T : V["today"].Items)
			{
				A.TodayMask |= TodayFromName(T.S());
			}
			for (const auto& F : V["today_more"].Fields)
			{
				const uint8_t Bit = TodayFromName(F.first);
				for (int B = 0; B < NumTodayBits; B++)
				{
					if (Bit == (1 << B))
					{
						A.TodayMore[B] = F.second.F();
					}
				}
			}
			A.OwnDay = V["own_day"].F(0.f);
			A.bOwnDayOnly = V["own_day_only"].F() > 0.f;
			// the pursuits (PeoplePursuits.cpp; the names are bound by IndexPursuits)
			A.NeedsName = V["needs"].S();
			A.UsesName = V["uses"].S();
			if (const LyudJson::FValue* G = V.Find("gives"))
			{
				A.GivesName = G->Find("thing") ? (*G)["thing"].S() : G->S();
				A.GivesN = (uint8_t)std::max(1, std::min(9, G->Find("n") ? (*G)["n"].I() : 1));
				A.GivesChance = G->Find("chance") ? (*G)["chance"].F() : 1.f;
				A.GivesLikes = G->Find("likes") ? (*G)["likes"].S() : std::string();
			}
			for (const auto& F : V["with"].Fields)
			{
				A.WithName = F.first;
				A.WithMore = F.second.F();
			}
			A.bFacePlace = V["face"].S() == "place";
			A.bGet = V["get"].F() > 0.f;
			A.bForWant = V["for_want"].F() > 0.f;
			A.bDue = V["due"].F() > 0.f;
			A.bCircle = V["circle"].F() > 0.f;
			A.Draws = V["draws"].F(0.f);
			A.Company = V["company"].F(0.f);
			A.bCompanyKids = V["company_kids"].F() > 0.f;
			A.bHuddle = V["huddle"].F() > 0.f;
			A.Feed = V["feed"].S();
			A.bFamily = V["family"].F() > 0.f;
			A.bKidsWith = V["kids_with"].F() > 0.f;
			A.bFriends = V["friends"].F() > 0.f;
			A.bTreat = V["treat"].F() > 0.f;
			for (const LyudJson::FValue& G : V["gives_at"].Items)
			{
				A.GivesAt.push_back(G.S());
			}
			A.bAway = V["away"].F() > 0.f;
			A.bFree = V.Find("free") ? V["free"].F() > 0.f : true;
			if (V["days"].Size() > 0)
			{
				A.Days = 0;
				for (const LyudJson::FValue& Day : V["days"].Items)
				{
					A.Days |= 1 << (Day.I() % 7);
				}
			}
			if (!A.Id.empty())
			{
				Activities.push_back(A);
			}
		}
		// the pursuits' keys on rows another add-on writes (tools/town/town_pursuits.py "pursuit_keys": the weekend fair's
		// rides draw onlookers, children ride and buy there only with a grown-up of theirs, a grown-up's sweet comes with one
		// for each child of theirs by): {"activity": {"draws", "kids_with", "treat"}}
		for (const auto& F : J["pursuit_keys"].Fields)
		{
			const int Ai = FindActivity(F.first);
			if (Ai >= 0)
			{
				FActivity& A = Activities[(size_t)Ai];
				A.Draws = F.second.Find("draws") ? F.second["draws"].F() : A.Draws;
				A.bKidsWith |= F.second["kids_with"].F() > 0.f;
				A.bTreat |= F.second["treat"].F() > 0.f;
				for (const LyudJson::FValue& G : F.second["gives_at"].Items)
				{
					A.GivesAt.push_back(G.S());
				}
			}
		}
		// the things people carry (the pursuits): {"id", "max", "keep", "due": [min, max], "done_minutes", "seed", "daily"}
		for (const LyudJson::FValue& V : J["things"].Items)
		{
			const int T = ThingId(V["id"].S(), true);
			if (T >= 0)
			{
				FThing& Th = Things[(size_t)T];
				Th.Max = std::max(1, V.Find("max") ? V["max"].I() : 1);
				Th.Keep = V["keep"].I();
				Th.DueMin = V["due"].Size() > 0 ? V["due"][0].I() : 0;
				Th.DueMax = V["due"].Size() > 1 ? V["due"][1].I() : Th.DueMin;
				Th.DoneMinutes = V["done_minutes"].I();
				Th.Seed = V["seed"].F(0.f);
				Th.SeedLikes = V["seed_likes"].S();
				Th.Daily = V["daily"].F(0.f);
			}
		}
		if (FindActivity("sleep") < 0)
		{
			LastError = "activities.json has no sleep";
			return false;
		}
		return true;
	}

	bool FWorld::LoadPeople(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "people.json: " + LastError;
			return false;
		}
		People.clear();
		return AddPeople(J, false);
	}

	bool FWorld::LoadTownsfolk(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "townsfolk.json: " + LastError;
			return false;
		}
		const bool bOk = AddPeople(J, true);
		if (!bLoading)
		{
			Index();
		}
		return bOk;
	}

	bool FWorld::AddPeople(const LyudJson::FValue& J, bool bTown)
	{
		// a person's fixed hours and stay (also read for a "patch" entry, below)
		auto ReadDuties = [this](const LyudJson::FValue& V, FPerson& P)
		{
			for (const LyudJson::FValue& D : V["duties"].Items)
			{
				FDuty Duty;
				Duty.Activity = D["activity"].S();
				Duty.PlaceId = D["place"].S();
				Duty.Role = D["role"].S();
				Duty.From = D["hours"][0].F(9.f);
				Duty.To = D["hours"][1].F(17.f);
				const std::string SunTie = D["sun"].S();
				if (SunTie == "set" || SunTie == "rise")
				{
					Duty.Sun = SunTie == "set" ? 1 : 2;
					Duty.Off0 = Duty.From;
					Duty.Off1 = Duty.To;
					DutySunrise = DutySunset = -1.f;     // set by SyncSunDuties
				}
				Duty.Days = 0;
				for (const LyudJson::FValue& Day : D["days"].Items)
				{
					Duty.Days |= 1 << (Day.I() % 7);
				}
				if (D["days"].IsNull())
				{
					Duty.Days = 0x7F;
				}
				Duty.StayDay = D["stay_day"].IsNull() ? -1 : D["stay_day"].I();
				P.Duties.push_back(Duty);
			}
		};
		auto ReadStay = [this](const LyudJson::FValue& V, FPerson& P)
		{
			if (!V["stay"].IsNull())
			{
				const LyudJson::FValue& St = V["stay"];
				P.StayCycle = std::max(0, St["cycle"].I());
				P.StayFrom = St["from"].I();
				P.StayDays = St["days"].I(14);
				P.StayArrive = St["arrive"].F(11.f);
				P.StayLeave = St["leave"].F(10.75f);
				P.StayRideIn = std::max(0.f, St["ride_in"].F());
				P.StayRideOut = std::max(0.f, St["ride_out"].F());
				// "when": the stay is kept only while this condition is on (the cruise's season); while it is off they are
				// gone all the time, or with "off": "here" here all the time (a townsperson who cruises in the season)
				const std::string StayWhen = St["when"].S();
				P.StayWhenId = StayWhen.empty() ? -1 : ConditionId(StayWhen);
				P.bStayOffHere = St["off"].S() == "here";
			}
		};
		for (const LyudJson::FValue& V : J["people"].Items)
		{
			if (V["patch"].F() > 0.f)
			{
				// "patch": 1 (ship_people.json): not a new person, but a stay and more duties for one already loaded (a
				// townsperson who goes on the cruise: away from the town while their twin is aboard); nobody's id moves
				const int Who = FindPerson(V["key"].S());
				if (Who >= 0)
				{
					ReadStay(V, People[(size_t)Who]);
					ReadDuties(V, People[(size_t)Who]);
				}
				continue;
			}
			FPerson P;
			P.bTown = bTown || V["town"].F() > 0.f;
			P.Chronotype = V["chronotype"].S();
			P.HomeId = V["home"].S();
			P.Spread = V["spread"].F(0.f);
			P.Id = (int)People.size();
			P.Key = V["key"].S();
			P.Mesh = V["mesh"].S();
			P.Body = V["body"].S(P.Mesh);
			P.ComputerClip = V["computer_clip"].S("Sit_KeyboardMouse");
			P.Occupation = V["occupation"].S();
			P.Household = V["household"].S(P.Key);
			P.Age = V["age"].I(30);
			P.bFemale = V["female"].F() > 0.f;
			P.bChild = P.Age < 16;
			P.WalkSpeed = V["walk_speed"].F(P.bChild ? 1.35f : 1.25f);
			const LyudJson::FValue& T = V["temper"];
			P.Social = T["social"].F(0.5f);
			P.Active = T["active"].F(0.5f);
			P.Studious = T["studious"].F(0.5f);
			P.Gamer = T["gamer"].F(0.5f);
			P.NatureLove = T["nature"].F(0.5f);
			P.SunLove = T["sun"].F(0.5f);
			P.Wake = V["wake"].F(7.5f);
			P.BedTime = V["bed"].F(23.f);
			ReadDuties(V, P);
			ReadStay(V, P);
			P.ClubSeat = V["club_seat"].S();
			P.OwnSlot = V["own_slot"].S();
			P.StartActivity = V["start"]["activity"].S();
			P.StartMinutes[0] = V["start"]["minutes"][0].F(60.f);
			P.StartMinutes[1] = V["start"]["minutes"][1].F(P.StartMinutes[0] * 2.f);
			for (const LyudJson::FValue& F : V["friends"].Items)
			{
				P.Friends.push_back(F.S());
			}
			for (const auto& L : V["likes"].Fields)
			{
				P.Likes.emplace_back(L.first, L.second.F());
			}
			P.Rng = Opt.Seed ^ (uint32_t)(P.Id * 2654435761u) ^ 0x9E3779B9u;
			if (P.Rng == 0)
			{
				P.Rng = 1;
			}
			for (int N = 0; N < NumNeeds; N++)
			{
				P.N[N] = 0.2f + 0.3f * Rand(P.Rng);
			}
			if (!P.Key.empty())
			{
				People.push_back(P);
			}
		}
		return true;
	}

	bool FWorld::LoadPlaces(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "people_places.json: " + LastError;
			return false;
		}
		Places.clear();
		PlaceById.clear();
		PlaceByIdN = 0;
		Slots.clear();
		// a slot (or one per sitter of a sofa or a bench: "spots"); indoors its way in is the place's prefix (stairs,
		// the flat's door; the library's door; the club's entry) and its own path from there (tools/people_map.py)
		auto AddSlot = [&](FPlace& Pl, int PlaceIdx, const LyudJson::FValue& S, const std::vector<V3>& Prefix, const std::string& DefaultKind)
		{
			FSlot Sl;
			Sl.Kind = S["kind"].S(DefaultKind);
			Sl.Place = PlaceIdx;
			Sl.Pos = Vec(S["pos"]);
			Sl.Yaw = S["yaw"].F();
			Sl.Approach = S.Find("approach") ? Vec(S["approach"]) : Sl.Pos;
			Sl.Height = S["height"].F();
			SeatApproach(Pl, Sl, S.Find("approach") ? true : false);
			Sl.Capacity = std::max(1, S["capacity"].I(1));
			Sl.Tag = S["tag"].S();
			Sl.Thing = S["thing"].S();
			Sl.Seat = S["seat"].I(-1);
			if (Pl.bIndoor)
			{
				Sl.Inside = Prefix;
				for (const V3& P : Line(S["path"]))
				{
					if (Sl.Inside.empty() || !Same(Sl.Inside.back(), P))
					{
						Sl.Inside.push_back(P);
					}
				}
				if (Sl.Inside.empty() || !Same(Sl.Inside.back(), Sl.Approach))
				{
					Sl.Inside.push_back(Sl.Approach);
				}
			}
			const LyudJson::FValue& Spots = S["spots"];
			if (Sl.Kind == "bed")
			{
				for (const LyudJson::FValue& Spot : Spots.Items)
				{
					Sl.Spots.push_back(Vec(Spot));
				}
			}
			if (Spots.Size() > 1 && Sl.Kind != "bed")
			{
				// one slot per sitter, side by side, each with the same way in (a double bed stays one: they share it)
				for (const LyudJson::FValue& Spot : Spots.Items)
				{
					FSlot One = Sl;
					One.Pos = Vec(Spot);
					One.Capacity = 1;
					if (!Pl.bIndoor)
					{
						One.Approach = One.Pos + (Sl.Approach - Sl.Pos);
					}
					Pl.Slots.push_back((int)Slots.size());
					Slots.push_back(One);
				}
				return;
			}
			Pl.Slots.push_back((int)Slots.size());
			Slots.push_back(Sl);
		};

		// stairs: the way from the street door up to each floor's landing
		struct FStair { std::string Id; V3 Street; std::vector<std::vector<V3>> Floors; };
		std::vector<FStair> Stairs;
		for (const LyudJson::FValue& S : J["stairs"].Items)
		{
			FStair St;
			St.Id = S["id"].S();
			if (S["street"].IsNull())
			{
				continue;       // no way in from the street (Novikova 1's middle stair behind the library)
			}
			St.Street = Vec(S["street"]);
			for (const LyudJson::FValue& F : S["floors"].Items)
			{
				const int K = F["floor"].I();
				if ((int)St.Floors.size() <= K)
				{
					St.Floors.resize(K + 1);
				}
				St.Floors[K] = Line(F["path"]);
			}
			Stairs.push_back(St);
			// the lobby inside the street door (where a bike can stand): the ground floor's way a few metres in
			if (!St.Floors.empty() && St.Floors[0].size() >= 4)
			{
				Lobbies.push_back({ St.Id, St.Street, St.Floors[0][3] });
			}
		}

		for (const LyudJson::FValue& F : J["flats"].Items)
		{
			FPlace Pl;
			Pl.Id = F["id"].S();
			Pl.Kind = "flat";
			Pl.House = F["house"].S();
			Pl.Floor = F["floor"].I();
			Pl.Number = F["number"].I();
			Pl.bIndoor = true;
			const FStair* St = nullptr;
			for (const FStair& S : Stairs)
			{
				if (S.Id == F["stair"].S())
				{
					St = &S;
				}
			}
			if (!St)
			{
				continue;
			}
			Pl.Portal = St->Street;
			Pl.Stair = St->Id;
			std::vector<V3> ToDoor;
			if (Pl.Floor < (int)St->Floors.size())
			{
				ToDoor = St->Floors[Pl.Floor];
			}
			ToDoor.push_back(Vec(F["door"]));
			const int PlaceIdx = (int)Places.size();
			for (const LyudJson::FValue& S : F["slots"].Items)
			{
				const int Room = S["room"].I(-1);
				std::vector<V3> Prefix = ToDoor;
				LyudJson::FValue Copy = S;
				if (Room >= 0 && Room < (int)F["rooms"].Size())
				{
					const LyudJson::FValue& R = F["rooms"][Room];
					if (S["path"].IsNull())
					{
						for (const V3& P : Line(R["path"]))
						{
							Prefix.push_back(P);
						}
					}
					if (Copy.Find("tag") == nullptr)
					{
						Copy.Fields.emplace_back("tag", R["kind"]);
					}
				}
				AddSlot(Pl, PlaceIdx, Copy, Prefix, "sofa");
			}
			Places.push_back(Pl);
		}

		for (const LyudJson::FValue& V : J["places"].Items)
		{
			FPlace Pl;
			Pl.Id = V["id"].S();
			Pl.Kind = V["kind"].S();
			Pl.Yaw = V["yaw"].F();
			const std::vector<V3> Path = Line(V["path"]);
			Pl.bIndoor = !Path.empty();
			Pl.Portal = V.Find("door") ? Vec(V["door"]) : Vec(V["pos"]);
			std::vector<V3> Prefix;
			if (Pl.bIndoor)
			{
				Prefix.push_back(Pl.Portal);
				// slots with a path of their own start it at the door
				if (V["slots"].Size() == 0 || V["slots"][0]["path"].IsNull())
				{
					for (const V3& P : Path)
					{
						Prefix.push_back(P);
					}
				}
			}
			const int PlaceIdx = (int)Places.size();
			for (const LyudJson::FValue& S : V["slots"].Items)
			{
				AddSlot(Pl, PlaceIdx, S, Prefix, "stand");
			}
			if (!V["staff"].IsNull())
			{
				LyudJson::FValue Staff = V["staff"];
				if (Staff.Find("kind") == nullptr)
				{
					Staff.Fields.emplace_back("kind", LyudJson::FValue());
					Staff.Fields.back().second.Type = LyudJson::FValue::String;
					Staff.Fields.back().second.Str = "staff";
				}
				AddSlot(Pl, PlaceIdx, Staff, Prefix, "staff");
			}
			// a halt of the sea railway: the way from the ground up onto its platform; its slots are boarding points
			Pl.Stop = V["stop"].S();
			Pl.RailWay = Line(V["way"]);
			if (!Pl.RailWay.empty() && !Same(Pl.RailWay.front(), Pl.Portal))
			{
				Pl.RailWay.insert(Pl.RailWay.begin(), Pl.Portal);
			}
			// on the sea island (off the walk grid: reached by the train)
			if (V["sea_island"].F() > 0.f)
			{
				Pl.Island = 2;
			}
			// in the North (off the walk grid: reached on foot by the trail, docs/north.md)
			if (V["north"].F() > 0.f)
			{
				Pl.Island = 3;
			}
			Pl.bPrivate = V["private"].F() > 0.f;
			// a trail: its way from the valley's walk grid to the island it leads to
			if (Pl.Kind == "trail" && Pl.RailWay.size() >= 2)
			{
				Pl.TrailTo = V["to_island"].I(3);
				for (size_t I = 1; I < Pl.RailWay.size(); I++)
				{
					Pl.WayLen += (Pl.RailWay[I] - Pl.RailWay[I - 1]).Len();
				}
			}
			if (Pl.Slots.empty())
			{
				// a spot outdoors: people stand round it
				FSlot Sl;
				Sl.Kind = "stand";
				Sl.Place = PlaceIdx;
				Sl.Pos = Sl.Approach = Pl.Portal;
				Sl.Yaw = Pl.Yaw;
				Sl.Capacity = 8;
				Pl.Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			Places.push_back(Pl);
		}

		// the club: in through the blast door and the hall, along the walkway to the stations
		const LyudJson::FValue& C = J["club"];
		if (!C.IsNull())
		{
			FPlace Pl;
			Pl.Id = "club";
			Pl.Kind = "club";
			Pl.bIndoor = true;
			const std::vector<V3> Entry = Line(C["entry_path"]);
			if (!Entry.empty())
			{
				Pl.Portal = Entry.front();
				const int PlaceIdx = (int)Places.size();
				for (const LyudJson::FValue& S : C["seats"].Items)
				{
					if (S.Find("reachable") && S["reachable"].F() <= 0.f)
					{
						continue;           // behind the invisible wall
					}
					LyudJson::FValue Copy = S;
					LyudJson::FValue T;
					T.Type = LyudJson::FValue::String;
					T.Str = std::to_string(S["index"].I());
					Copy.Fields.erase(std::remove_if(Copy.Fields.begin(), Copy.Fields.end(), [](const auto& F) { return F.first == "tag"; }), Copy.Fields.end());
					Copy.Fields.emplace_back("tag", T);
					if (T.Str == "10")
					{
						continue;           // the hero's seat
					}
					AddSlot(Pl, PlaceIdx, Copy, Entry, "club_seat");
				}
				for (const LyudJson::FValue& S : C["vending"].Items)
				{
					AddSlot(Pl, PlaceIdx, S, Entry, "vending");
				}
				if (!C["booth"]["owner"].IsNull())
				{
					AddSlot(Pl, PlaceIdx, C["booth"]["owner"], Entry, "booth");
				}
				if (!C["hall_chair"].IsNull())
				{
					AddSlot(Pl, PlaceIdx, C["hall_chair"], Entry, "chair");
				}
				Places.push_back(Pl);
			}
		}
		if (Places.empty())
		{
			LastError = "people_places.json: no places";
			return false;
		}
		for (FPlace& Pl : Places)
		{
			Pl.Island = Pl.Island >= 2 ? Pl.Island : IslandOf(Pl.Portal);
		}
		// ground off the walk grid (the sea island's own height field)
		Patches.clear();
		AddPatches(J["ground_patches"]);
		return true;
	}

	void FWorld::AddPatches(const LyudJson::FValue& List)
	{
		for (const LyudJson::FValue& G : List.Items)
		{
			FPatch Pa;
			Pa.X0 = G["x0"].F();
			Pa.Y0 = G["y0"].F();
			Pa.Cell = std::max(0.1f, G["cell"].F(4.f));
			Pa.NX = G["nx"].I();
			Pa.NY = G["ny"].I();
			for (const LyudJson::FValue& Z : G["z"].Items)
			{
				Pa.Z.push_back(Z.F());
			}
			if (Pa.NX > 1 && Pa.NY > 1 && (int)Pa.Z.size() == Pa.NX * Pa.NY)
			{
				Patches.push_back(Pa);
			}
		}
	}

	bool FWorld::FPatch::Has(float X, float Y) const
	{
		return X >= X0 && Y >= Y0 && X <= X0 + Cell * (NX - 1) && Y <= Y0 + Cell * (NY - 1);
	}

	float FWorld::FPatch::At(float X, float Y) const
	{
		const float FX = std::min(std::max((X - X0) / Cell, 0.f), NX - 1.001f);
		const float FY = std::min(std::max((Y - Y0) / Cell, 0.f), NY - 1.001f);
		const int I = (int)FX, J = (int)FY;
		const float U = FX - I, V = FY - J;
		const float* R0 = &Z[J * NX + I];
		const float* R1 = &Z[(J + 1) * NX + I];
		return (R0[0] * (1.f - U) + R0[1] * U) * (1.f - V) + (R1[0] * (1.f - U) + R1[1] * U) * V;
	}

	int FWorld::FTownGround::LevelOf(float Z) const
	{
		int Best = 0;
		for (int I = 1; I < (int)Levels.size(); I++)
		{
			if (std::fabs(Levels[I] - Z) < std::fabs(Levels[Best] - Z))
			{
				Best = I;
			}
		}
		return Best;
	}

	void FWorld::TownWay(const V3& From, const V3& To, std::vector<FPerson::FWay>& Out) const
	{
		const int LA = Town.LevelOf(From.Z), LB = Town.LevelOf(To.Z);
		// the stairs' ends as nodes (2k bottom, 2k+1 top); a shortest way from From to To over them (Dijkstra, ~140 nodes)
		const int N = (int)Town.Stairs.size() * 2;
		auto NodeP = [&](int K) { const FTownGround::FStair& S = Town.Stairs[K / 2]; return K % 2 ? S.Top : S.Bottom; };
		auto NodeL = [&](int K) { const FTownGround::FStair& S = Town.Stairs[K / 2]; return K % 2 ? S.Hi : S.Lo; };
		std::vector<int> Via;
		if (LA != LB && N > 0)
		{
			std::vector<float> Dist(N, 1e30f);
			std::vector<int> Prev(N, -1);
			std::vector<char> Done(N, 0);
			for (int K = 0; K < N; K++)
			{
				if (NodeL(K) == LA)
				{
					Dist[K] = (NodeP(K) - From).Len2D();
				}
			}
			int End = -1;
			float EndD = 1e30f;
			for (;;)
			{
				int U = -1;
				for (int K = 0; K < N; K++)
				{
					if (!Done[K] && Dist[K] < 1e29f && (U < 0 || Dist[K] < Dist[U]))
					{
						U = K;
					}
				}
				if (U < 0 || Dist[U] >= EndD)
				{
					break;
				}
				Done[U] = 1;
				if (NodeL(U) == LB && Dist[U] + (NodeP(U) - To).Len2D() < EndD)
				{
					EndD = Dist[U] + (NodeP(U) - To).Len2D();
					End = U;
				}
				// up or down its flight (a little dearer than the flat), or across the terrace to another stair
				const int Other = U ^ 1;
				const float Flight = (NodeP(U) - NodeP(Other)).Len() * 1.4f + 4.f;
				if (Dist[U] + Flight < Dist[Other])
				{
					Dist[Other] = Dist[U] + Flight;
					Prev[Other] = U;
				}
				for (int K = 0; K < N; K++)
				{
					if (K != U && NodeL(K) == NodeL(U) && !Done[K])
					{
						const float D = Dist[U] + (NodeP(K) - NodeP(U)).Len2D();
						if (D < Dist[K])
						{
							Dist[K] = D;
							Prev[K] = U;
						}
					}
				}
			}
			for (int K = End; K >= 0; K = Prev[K])
			{
				Via.push_back(K);
			}
			std::reverse(Via.begin(), Via.end());
		}
		// a leg along one terrace: the walk grid's way if it has one, at the terrace's height; else straight
		auto Leg = [&](const V3& A, const V3& B, int Level)
		{
			const float Z = Town.Levels[Level];
			std::vector<V3> Pts;
			if (!bHasGround || (A - B).Len2D() < 6.f || !Ground.FindPath(A, B, LyudAnimals::EKind::Dog, Pts) || Pts.size() > 400)
			{
				Pts.clear();
				const int Steps = std::max(1, (int)std::ceil((B - A).Len2D() / 12.f));
				for (int K = 1; K <= Steps; K++)
				{
					Pts.push_back(A + (B - A) * ((float)K / Steps));
				}
			}
			for (const V3& Pt : Pts)
			{
				FPerson::FWay W;
				W.P = V3(Pt.X, Pt.Y, Z);
				Out.push_back(W);
			}
		};
		V3 Cur = From;
		int CurL = LA;
		for (size_t I = 0; I < Via.size(); I++)
		{
			const int K = Via[I];
			const V3 P = NodeP(K);
			if (I > 0 && (Via[I - 1] ^ 1) == K)
			{
				// up or down a flight: along its line in 3D
				FPerson::FWay W;
				W.P = P;
				W.Kind = 4;
				Out.push_back(W);
			}
			else
			{
				Leg(Cur, P, CurL);
			}
			Cur = P;
			CurL = NodeL(K);
		}
		Leg(Cur, To, CurL);
		if (!Out.empty())
		{
			Out.back().P = To;
		}
	}

	float FWorld::GroundAt(const V3& P) const
	{
		if (Town.Inside(P))
		{
			// on their terrace (the stairs are walked as lines); below the lowest the sand slopes to the sea: as the way goes
			const int L = Town.LevelOf(P.Z);
			return L == 0 && P.Z < Town.Levels[0] ? P.Z : Town.Levels[L];
		}
		for (const FPatch& Pa : Patches)
		{
			if (Pa.Has(P.X, P.Y))
			{
				return Pa.At(P.X, P.Y);
			}
		}
		return bHasGround ? Ground.GroundZ(P.X, P.Y) : P.Z;
	}

	int FWorld::RailStopOf(int Island) const
	{
		for (int I = 0; I < (int)Places.size(); I++)
		{
			if (Places[I].Kind == "rail_stop" && Places[I].Island == Island && !Places[I].Slots.empty())
			{
				return I;
			}
		}
		return -1;
	}

	int FWorld::TrailOf(int Island) const
	{
		for (int I = 0; I < (int)Places.size(); I++)
		{
			if (Places[I].TrailTo == Island && Places[I].Island == 0)
			{
				return I;
			}
		}
		return -1;
	}

	bool FWorld::SetRailStop(const std::string& Stop, const V3& Foot, const std::vector<V3>& Boarding)
	{
		SlotsRound.clear();     // (the boarding points move: PickSlot's circles round the slots are worked out afresh)
		for (FPlace& Pl : Places)
		{
			if (Pl.Kind != "rail_stop" || Pl.Stop != Stop)
			{
				continue;
			}
			// the stair's foot and top move with the foot; the boarding points are the game's
			if (Pl.RailWay.size() >= 3)
			{
				const V3 D = Foot - Pl.RailWay[Pl.RailWay.size() - 2];
				Pl.RailWay[Pl.RailWay.size() - 2] = Foot;
				Pl.RailWay.back() = Pl.RailWay.back() + D;
			}
			for (size_t K = 0; K < Pl.Slots.size() && K < Boarding.size(); K++)
			{
				Slots[Pl.Slots[K]].Pos = Slots[Pl.Slots[K]].Approach = Boarding[K];
			}
			return true;
		}
		return false;
	}

	bool FWorld::Hops(int From, int To, std::vector<FHop>& Out) const
	{
		Out.clear();
		if (From == To)
		{
			return true;
		}
		// the North: on foot up the trail from the valley (after whatever hops it takes to get to the valley)
		if (From == 3 || To == 3)
		{
			const int T = TrailOf(3);
			if (T < 0)
			{
				return false;
			}
			std::vector<FHop> Rest;
			if (From == 3)
			{
				if (!Hops(0, To, Rest))
				{
					return false;
				}
				Out.push_back({ 5, T, T, 0 });
				Out.insert(Out.end(), Rest.begin(), Rest.end());
				return true;
			}
			if (!Hops(From, 0, Rest))
			{
				return false;
			}
			Out = Rest;
			Out.push_back({ 5, T, T, 3 });
			return true;
		}
		auto Cable = [&](int A, int B)
		{
			const int SA = StationOf(A), SB = StationOf(B);
			if (SA < 0 || SB < 0)
			{
				return false;
			}
			Out.push_back({ 2, SA, SB, B });
			return true;
		};
		auto Train = [&](int A, int B)
		{
			const int SA = RailStopOf(A), SB = RailStopOf(B);
			if (SA < 0 || SB < 0)
			{
				return false;
			}
			Out.push_back({ 3, SA, SB, B });
			return true;
		};
		if ((From == 0 && To == 1) || (From == 1 && To == 0))
		{
			return Cable(From, To);
		}
		if ((From == 0 && To == 2) || (From == 2 && To == 0))
		{
			return Train(From, To);
		}
		if (From == 1 && To == 2)
		{
			return Cable(1, 0) && Train(0, 2);
		}
		if (From == 2 && To == 1)
		{
			return Train(2, 0) && Cable(0, 1);
		}
		return false;
	}

	float FWorld::WaySeconds(const FPerson& P, const V3& From, int FromIsland, int ToSlot, double At) const
	{
		const FSlot& Sl = Slots[ToSlot];
		const int ToIsland = Places[Sl.Place].Island;
		const float Walk = 1.3f / P.WalkSpeed;
		float T = 0.f;
		V3 Cur = From;
		// (asked by every score of every choice of somebody on the other side of the cable car: a list kept, not a new one)
		thread_local std::vector<FHop> H;
		if (FromIsland >= 0 && FromIsland != ToIsland && Hops(FromIsland, ToIsland, H))
		{
			for (const FHop& Hop : H)
			{
				const FPlace& A = Places[Hop.A];
				const FPlace& B = Places[Hop.B];
				if (Hop.Kind == 5)
				{
					// the trail on foot, up or down
					const bool bUp = Hop.To == A.TrailTo;
					const V3& Near = bUp ? A.RailWay.front() : A.RailWay.back();
					T += (Near - Cur).Len2D() * Walk + A.WayLen / P.WalkSpeed;
					Cur = bUp ? A.RailWay.back() : A.RailWay.front();
					continue;
				}
				T += (A.Portal - Cur).Len2D() * Walk;
				if (Hop.Kind == 2)
				{
					T += Opt.RideSeconds + 240.f;
				}
				else
				{
					T += 60.f;      // the stair, along the platform
					double Doors = 0.0;
					const bool bTimed = TrainNext && TrainNext(A.Stop, B.Stop, At + T, Doors);
					const float Ride = TrainRide ? (float)TrainRide(A.Stop, B.Stop) : Opt.TrainSeconds;
					T = bTimed ? (float)(Doors - At) + Ride : T + Opt.TrainSeconds;
					T += 60.f;
				}
				Cur = B.Portal;
			}
		}
		return T + (Sl.Approach - Cur).Len2D() * Walk;
	}

	int FWorld::IslandOf(const V3& P) const
	{
		if (!bHasGround)
		{
			return 0;
		}
		std::vector<V3> Tmp;
		for (int Island = 0; Island < 2; Island++)
		{
			const int S = StationOf(Island);
			if (S < 0)
			{
				return 0;
			}
			if ((Places[S].Portal - P).Len2D() < 1.f || Ground.FindPath(P, Places[S].Portal, LyudAnimals::EKind::Dog, Tmp))
			{
				return Island;
			}
		}
		return -1;
	}

	void FWorld::FinishRide(FPerson& P)
	{
		// out at the other station (the train: onto the other halt's platform)
		P.bRideExternal = false;
		P.bTrain = false;
		const int To = P.PathI > 0 && P.PathI <= (int)P.Path.size() ? P.Path[P.PathI - 1].ToIsland : -1;
		if (P.PathI < (int)P.Path.size())
		{
			P.Pos = P.Path[P.PathI].P;
			P.PathI++;
		}
		P.Island = To >= 0 ? To : 1 - P.Island;
		P.State = EState::Going;
		P.Pose = EPose::Walk;
		Emit(EEvent::Back, P);
		if (P.PathI >= (int)P.Path.size())
		{
			Arrive(P);
		}
	}

	void FWorld::EndRide(int Person)
	{
		if (Person >= 0 && Person < (int)People.size() && People[Person].State == EState::Riding && !People[Person].bTrain)
		{
			FinishRide(People[Person]);
		}
	}

	int FWorld::StationOf(int Island) const
	{
		const char* Kind = Island == 0 ? "station_lower" : "station_upper";
		for (int I = 0; I < (int)Places.size(); I++)
		{
			if (Places[I].Kind == Kind)
			{
				return I;
			}
		}
		return -1;
	}

	int FWorld::FindPerson(const std::string& Key) const
	{
		for (const FPerson& P : People)
		{
			if (P.Key == Key)
			{
				return P.Id;
			}
		}
		return -1;
	}

	int FWorld::FindPlace(const std::string& Id) const
	{
		// the places by id, kept up as they are added (they are only ever added, or all cleared: LoadPlaces);
		// the first of two with one id wins, as a search from the start would have it
		if (PlaceByIdN > Places.size())
		{
			PlaceById.clear();
			PlaceByIdN = 0;
		}
		for (; PlaceByIdN < Places.size(); PlaceByIdN++)
		{
			PlaceById.emplace(Places[PlaceByIdN].Id, (int)PlaceByIdN);
		}
		const auto It = PlaceById.find(Id);
		return It == PlaceById.end() ? -1 : It->second;
	}

	int FWorld::FindActivity(const std::string& Id) const
	{
		for (int I = 0; I < (int)Activities.size(); I++)
		{
			if (Activities[I].Id == Id)
			{
				return I;
			}
		}
		return -1;
	}

	// --- the town (town_places.json, townsfolk.json: docs/town_life.md) ------------------------------------

	bool FWorld::LoadTownPlaces(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "town_places.json: " + LastError;
			return false;
		}
		// ground off the walk grid the town's add-ons place on (the lighthouse's cape, south of the grid)
		AddPatches(J["ground_patches"]);
		const LyudJson::FValue& T = J["town"];
		if (!T.IsNull() && T["box"].Size() == 4)
		{
			Town = FTownGround();
			Town.X0 = T["box"][0].F();
			Town.Y0 = T["box"][1].F();
			Town.X1 = T["box"][2].F();
			Town.Y1 = T["box"][3].F();
			for (const LyudJson::FValue& L : T["levels"].Items)
			{
				Town.Levels.push_back(L["z"].F());
			}
			Town.bValid = !Town.Levels.empty();
			for (const LyudJson::FValue& S : T["stairs"].Items)
			{
				FTownGround::FStair St;
				St.Bottom = Vec(S["bottom"]);
				St.Top = Vec(S["top"]);
				St.Lo = Town.LevelOf(St.Bottom.Z);
				St.Hi = Town.LevelOf(St.Top.Z);
				if (St.Lo != St.Hi)
				{
					Town.Stairs.push_back(St);
				}
			}
		}
		for (const LyudJson::FValue& V : J["places"].Items)
		{
			FPlace Pl;
			Pl.Id = V["id"].S();
			if (Pl.Id.empty() || FindPlace(Pl.Id) >= 0)
			{
				continue;
			}
			Pl.Kind = V["kind"].S();
			Pl.Yaw = V["yaw"].F();
			Pl.Portal = V.Find("door") ? Vec(V["door"]) : Vec(V["pos"]);
			Pl.bShell = V["shell"].F() > 0.f;
			Pl.bOpen = V["open"].F() > 0.f;
			Pl.bIndoor = Pl.bShell;
			// a walked interior (the restaurant): in by its door and the way inside to each slot
			std::vector<V3> Prefix;
			const std::vector<V3> InPath = Line(V["path"]);
			if (!Pl.bShell && !InPath.empty())
			{
				Pl.bIndoor = true;
				Prefix.push_back(Pl.Portal);
				Prefix.insert(Prefix.end(), InPath.begin(), InPath.end());
			}
			Pl.Building = V["building"].S();
			Pl.Island = V.Find("island") ? V["island"].I() : IslandOf(Pl.Portal);
			// the motor ship's cabins (island 4 and beyond): only for whoever is given them (AssignHomes). Only there: the
			// town's one "private" flat (S-MAYAK-HOME) was never read as such here, and reading it now would move the dice
			Pl.bPrivate = Pl.Island >= 4 && V["private"].F() > 0.f;
			for (const LyudJson::FValue& W : V["windows"].Items)
			{
				Pl.Windows.push_back(W.S());
			}
			for (const LyudJson::FValue& R : V["roles"].Items)
			{
				Pl.Roles.push_back(R.S());
			}
			const int PlaceIdx = (int)Places.size();
			std::vector<V3> Ways;
			std::vector<int> WayUp;
			for (const LyudJson::FValue& W : V["ways"].Items)
			{
				Ways.push_back(Vec(W));
				WayUp.push_back(W.Size() > 3 ? W[3].I(-1) : -1);
			}
			Pl.bWays = !Pl.bShell && !Ways.empty();
			for (const LyudJson::FValue& S : V["slots"].Items)
			{
				FSlot Sl;
				Sl.Kind = S["kind"].S("stand");
				Sl.Place = PlaceIdx;
				// a shell's slots are all at its door: whoever is in is inside, not drawn
				Sl.Pos = Pl.bShell || S["pos"].IsNull() ? Pl.Portal : Vec(S["pos"]);
				Sl.Yaw = S.Find("yaw") ? S["yaw"].F() : Pl.Yaw;
				Sl.Approach = S.Find("approach") && !Pl.bShell ? Vec(S["approach"]) : Sl.Pos;
				Sl.Height = S["height"].F();
				SeatApproach(Pl, Sl, Pl.bShell || (S.Find("approach") ? true : false));
				Sl.Capacity = std::max(1, S["capacity"].I(1));
				Sl.Tag = S["tag"].S();
				Sl.Thing = S["thing"].S();
				Sl.Seat = S["seat"].I(-1);
				Sl.OwnerKey = S["owner"].S();
				// a room's slots (tools/town/town_rooms.py): out of sight, a staff post, a chore's spot
				Sl.bBack = !Pl.bShell && S["back"].F() > 0.f;
				Sl.bPost = Sl.Kind == "staff";
				Sl.bChore = Sl.Kind == "chore";
				Sl.Chore = S["chore"].S();
				Pl.bChores |= Sl.bChore;
				if (S.Find("queue") && S.Find("q"))
				{
					// a counter's line: interned, its spots put in order once everything is loaded
					const std::string QId = S["queue"].S();
					auto It = std::find(QueueIds.begin(), QueueIds.end(), QId);
					Sl.Queue = (int)(It - QueueIds.begin());
					if (It == QueueIds.end())
					{
						QueueIds.push_back(QId);
						Queues.emplace_back();
					}
					Sl.QueueN = std::max(0, S["q"].I());
					Queues[(size_t)Sl.Queue].push_back((int)Slots.size());
				}
				if (!Prefix.empty())
				{
					Sl.Inside = Prefix;
					// a room's tree of ways ("ways": [x, y, z, parent]): down it to the slot's point ("via")
					if (S.Find("via") && !Ways.empty())
					{
						std::vector<V3> Down;
						for (int N = S["via"].I(-1), Guard = 0; N >= 0 && N < (int)Ways.size() && Guard < 4096; N = WayUp[(size_t)N], Guard++)
						{
							Down.push_back(Ways[(size_t)N]);
						}
						for (size_t I = Down.size(); I-- > 0;)
						{
							if (!Same(Sl.Inside.back(), Down[I]))
							{
								Sl.Inside.push_back(Down[I]);
							}
						}
					}
					// its own way on from the place's (an aisle of the cinema, a doorway further in)
					for (const V3& Pt : Line(S["path"]))
					{
						if (!Same(Sl.Inside.back(), Pt))
						{
							Sl.Inside.push_back(Pt);
						}
					}
					if (!Same(Sl.Inside.back(), Sl.Approach))
					{
						Sl.Inside.push_back(Sl.Approach);
					}
				}
				Pl.Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			if (Pl.Slots.empty())
			{
				FSlot Sl;
				Sl.Kind = "stand";
				Sl.Place = PlaceIdx;
				Sl.Pos = Sl.Approach = Pl.Portal;
				Sl.Yaw = Pl.Yaw;
				Sl.Capacity = 8;
				Pl.Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			Places.push_back(Pl);
		}
		for (std::vector<int>& L : Queues)
		{
			std::stable_sort(L.begin(), L.end(), [this](int A, int B) { return Slots[(size_t)A].QueueN < Slots[(size_t)B].QueueN; });
		}
		if (!bLoading)
		{
			Index();
		}
		return true;
	}

	// --- extra spots (winter_spots.json: the rink, the banya, the ice hole; docs/people.md "Winter play") ----------

	bool FWorld::LoadSpots(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "spots: " + LastError;
			return false;
		}
		for (const LyudJson::FValue& V : J["spots"].Items)
		{
			FPlace Pl;
			Pl.Id = V["id"].S();
			// (a summer spot is no place in winter's file; town_life.py leaves them out of town_places.json the same way)
			if (Pl.Id.empty() || FindPlace(Pl.Id) >= 0 || V["season"].S() == "summer")
			{
				continue;
			}
			Pl.Kind = V["kind"].S();
			Pl.Yaw = V["yaw"].F();
			const V3 Pos = Vec(V["pos"]);
			Pl.Portal = V.Find("door") ? Vec(V["door"]) : Pos;
			// indoors (the banya): a shell, whoever is in is inside (not drawn), at its door
			Pl.bShell = Pl.bIndoor = V["indoor"].F() > 0.f;
			Pl.Island = V.Find("island") ? V["island"].I() : 0;
			// a closed path: the loop to go round, anticlockwise seen from above (Unreal's +Y is to the right of +X seen from
			// above, so that is clockwise in the X, Y plane: a negative signed area)
			std::vector<V3> Path = Line(V["path"]);
			if (Path.size() >= 4 && (Path.front() - Path.back()).Len2D() < 0.5f)
			{
				Path.pop_back();
				float Area = 0.f;
				for (size_t I = 0; I < Path.size(); I++)
				{
					const V3& A = Path[I];
					const V3& B = Path[(I + 1) % Path.size()];
					Area += A.X * B.Y - B.X * A.Y;
				}
				if (Area > 0.f)
				{
					std::reverse(Path.begin(), Path.end());
				}
				Pl.Loop = Path;
				float S = 0.f;
				for (size_t I = 0; I < Path.size(); I++)
				{
					Pl.LoopS.push_back(S);
					S += (Path[(I + 1) % Path.size()] - Path[I]).Len2D();
				}
				Pl.LoopLen = S;
			}
			const int PlaceIdx = (int)Places.size();
			for (const LyudJson::FValue& S : V["slots"].Items)
			{
				FSlot Sl;
				Sl.Kind = S["kind"].S("bench");
				Sl.Place = PlaceIdx;
				// the seat point is on the seat; the slot is the floor under it (+ height), as town_life.py's spot_slots
				Sl.Height = S.Find("height") ? S["height"].F() : 0.45f;
				Sl.Pos = Vec(S["pos"]);
				Sl.Pos.Z -= Sl.Height;
				if (Pl.bShell)
				{
					Sl.Pos = Pl.Portal;
				}
				Sl.Approach = Sl.Pos;
				Sl.Yaw = S.Find("yaw") ? S["yaw"].F() : Pl.Yaw;
				// how many to a slot unless it says: a standing point holds a little group, a spot on the ice a pair (a word
				// at the kerb, a couple), a banya's shelf three
				const int Cap = Sl.Kind == "stand" || Sl.Kind == "banya_shelf" ? 3 : (Sl.Kind == "skate" ? 2 : 1);
				Sl.Capacity = std::max(1, S["capacity"].I(Cap));
				Sl.Tag = S["tag"].S();
				Sl.Seat = S["seat"].I(-1);
				// its own way on (a door, then the room; the slip down to the water): walked as a line from its first point
				Sl.Reach = Line(S["reach"]);
				Pl.Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			if (Pl.Slots.empty())
			{
				FSlot Sl;
				Sl.Kind = "stand";
				Sl.Place = PlaceIdx;
				Sl.Pos = Sl.Approach = Pl.Portal;
				Sl.Yaw = Pl.Yaw;
				Sl.Capacity = 8;
				Pl.Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			// the ways onto slots off the walk grid (Route): onto the ice from the kerb outside the loop, straight out from its
			// middle through the slot (3.5 m past the loop, or on to the first walkable point); into the water from the nearest
			// slot that isn't in it (the deck by the hole)
			if (!Pl.bIndoor)
			{
				V3 Mid;
				for (const V3& L : Pl.Loop)
				{
					Mid += L * (1.f / (float)Pl.Loop.size());
				}
				for (const int SI : Pl.Slots)
				{
					FSlot& Sl = Slots[(size_t)SI];
					if (!Sl.Reach.empty())
					{
						continue;       // given by the data
					}
					if (!Pl.Loop.empty())
					{
						V3 Out = (Sl.Pos - Mid).Flat();
						Out = Out.Len2D() > 0.1f ? Out.Norm() : V3(1.f, 0.f, 0.f);
						V3 Kerb = Sl.Pos + Out * 3.5f;
						for (float D = 3.5f; bHasGround && D <= 25.f; D += 0.5f)
						{
							const V3 K = Sl.Pos + Out * D;
							if (Ground.Walkable(K.X, K.Y))
							{
								Kerb = K;
								break;
							}
						}
						Kerb.Z = GroundAt(V3(Kerb.X, Kerb.Y, Sl.Pos.Z));
						Sl.Reach = { Kerb, Sl.Pos };
					}
					else if (Sl.Pos.Z < Pos.Z - 0.75f)
					{
						const FSlot* Dry = nullptr;
						for (const int SJ : Pl.Slots)
						{
							const FSlot& T = Slots[(size_t)SJ];
							if (T.Pos.Z >= Pos.Z - 0.75f && (!Dry || (T.Pos - Sl.Pos).Len2D() < (Dry->Pos - Sl.Pos).Len2D()))
							{
								Dry = &T;
							}
						}
						if (Dry)
						{
							Sl.Reach = { Dry->Pos, Sl.Pos };
						}
					}
				}
			}
			Places.push_back(Pl);
		}
		if (!bLoading)
		{
			Index();
		}
		return true;
	}

	int FWorld::ConditionId(const std::string& Name)
	{
		for (int I = 0; I < (int)CondNames.size(); I++)
		{
			if (CondNames[(size_t)I] == Name)
			{
				return I;
			}
		}
		CondNames.push_back(Name);
		CondOn.push_back(0);
		return (int)CondNames.size() - 1;
	}

	void FWorld::SetCondition(const std::string& Name, bool bOn)
	{
		if (!Name.empty())
		{
			CondOn[(size_t)ConditionId(Name)] = bOn ? 1 : 0;
		}
	}

	bool FWorld::IsCondition(const std::string& Name) const
	{
		for (size_t I = 0; I < CondNames.size(); I++)
		{
			if (CondNames[I] == Name)
			{
				return CondOn[I] != 0;
			}
		}
		return false;
	}

	// --- groups with a programme (the sailing school's members) ------------------------------------------------

	int FWorld::GroupId(const std::string& Name)
	{
		const int G = FindGroup(Name);
		if (G >= 0)
		{
			return G;
		}
		GroupNames.push_back(Name);
		GroupAct.push_back(-1);
		return (int)GroupNames.size() - 1;
	}

	int FWorld::FindGroup(const std::string& Name) const
	{
		for (int I = 0; I < (int)GroupNames.size(); I++)
		{
			if (GroupNames[(size_t)I] == Name)
			{
				return I;
			}
		}
		return -1;
	}

	void FWorld::SetGroupActivity(const std::string& Group, const std::string& Activity)
	{
		const int G = FindGroup(Group);
		if (G >= 0)
		{
			GroupAct[(size_t)G] = Activity.empty() ? -1 : FindActivity(Activity);
		}
	}

	bool FWorld::IsMember(const FPerson& P, int Group) const
	{
		for (const FMembership& M : P.Member)
		{
			if (M.Group == Group)
			{
				return true;
			}
		}
		return false;
	}

	int FWorld::ProgramNow(const FPerson& P, int* OutGroup) const
	{
		for (const FMembership& M : P.Member)
		{
			const int A = M.Group >= 0 && M.Group < (int)GroupAct.size() ? GroupAct[(size_t)M.Group] : -1;
			if (A < 0)
			{
				continue;
			}
			int Out = A;
			if (M.Role >= 0 && M.Role < (int)RoleMap.size())
			{
				for (const std::pair<int, int>& R : RoleMap[(size_t)M.Role])
				{
					if (R.first == A)
					{
						Out = R.second;
					}
				}
			}
			if (Out < 0)
			{
				continue;       // the role has nothing to do in this part (mapped to "")
			}
			if (OutGroup)
			{
				*OutGroup = M.Group;
			}
			return Out;
		}
		return -1;
	}

	bool FWorld::LoadMembers(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "sailing_members.json: " + LastError;
			return false;
		}
		auto RoleId = [this](const std::string& Name)
		{
			for (int I = 0; I < (int)RoleNames.size(); I++)
			{
				if (RoleNames[(size_t)I] == Name)
				{
					return I;
				}
			}
			RoleNames.push_back(Name);
			RoleMapNames.emplace_back();
			return (int)RoleNames.size() - 1;
		};
		for (const auto& R : J["roles"].Fields)
		{
			const int Ri = RoleId(R.first);
			for (const auto& F : R.second.Fields)
			{
				RoleMapNames[(size_t)Ri].emplace_back(F.first, F.second.S());
			}
		}
		for (const LyudJson::FValue& V : J["members"].Items)
		{
			const int Who = FindPerson(V["person"].S());
			if (Who < 0)
			{
				continue;       // somebody not in this town (a reroll): their slot stays empty
			}
			FPerson& P = People[(size_t)Who];
			P.Member.clear();
			for (const LyudJson::FValue& G : V["groups"].Items)
			{
				FMembership M;
				M.Group = GroupId(G[0].S());
				M.Role = G[1].S().empty() ? -1 : RoleId(G[1].S());
				P.Member.push_back(M);
			}
			P.MemberSlot = V["slot"].S();
			P.TalkAs = V["dialogue"].S();
			P.StaffRole = V["staff_role"].S();
			if (std::find(MemberIds.begin(), MemberIds.end(), Who) == MemberIds.end())
			{
				MemberIds.push_back(Who);
			}
		}
		if (!bLoading)
		{
			Index();
		}
		return true;
	}

	int FWorld::KindId(const std::string& Kind)
	{
		if (KindNames.empty())
		{
			KindNames = { "bed", "sofa", "flat", "snow" };
		}
		for (int I = 0; I < (int)KindNames.size(); I++)
		{
			if (KindNames[I] == Kind)
			{
				return I;
			}
		}
		KindNames.push_back(Kind);
		return (int)KindNames.size() - 1;
	}

	void FWorld::Index()
	{
		{
			std::unordered_map<std::string, int> Houses;
			for (FPlace& Pl : Places)
			{
				Pl.HouseI = Pl.Building.empty() ? -1 : Houses.emplace(Pl.Building, (int)Houses.size()).first->second;
				Pl.bYard = Pl.Kind == "yard" || Pl.Kind == "playground";
			}
		}
		SlotsRound.clear();     // (the slots are laid out again below: PickSlot's circles round them are worked out afresh)
		for (FSlot& Sl : Slots)
		{
			Sl.K = KindId(Sl.Kind);
			Sl.SeatRegulars = 0;
		}
		for (FPlace& Pl : Places)
		{
			Pl.K = KindId(Pl.Kind);
		}
		// whose usual station each club seat is (PickSlot weighs others' seats by it: it went over the whole town for every
		// club seat of every choice of the club)
		for (FSlot& Sl : Slots)
		{
			if (Sl.Kind != "club_seat")
			{
				continue;
			}
			for (const FPerson& P : People)
			{
				Sl.SeatRegulars += P.ClubSeat == Sl.Tag ? 1 : 0;
			}
		}
		for (FActivity& A : Activities)
		{
			A.SlotK.clear();
			A.PlaceK.clear();
			for (const std::string& K : A.Slots)
			{
				A.SlotK.push_back(KindId(K));
			}
			A.bHome = false;
			for (const std::string& K : A.Places)
			{
				if (K == "home")
				{
					A.bHome = true;
				}
				else
				{
					A.PlaceK.push_back(KindId(K));
				}
			}
			A.bK = true;
			const auto Flags = [](const std::vector<int>& Ks, std::vector<uint8_t>& On)
			{
				On.clear();
				for (const int K : Ks)
				{
					if (K >= (int)On.size())
					{
						On.resize((size_t)K + 1, 0);
					}
					On[(size_t)K] = 1;
				}
			};
			Flags(A.SlotK, A.SlotKOn);
			Flags(A.PlaceK, A.PlaceKOn);
			A.PlaceIdx.clear();
			for (int PiIdx = 0; PiIdx < (int)Places.size(); PiIdx++)
			{
				if (Has(A.Places, Places[PiIdx].Kind))
				{
					A.PlaceIdx.push_back(PiIdx);
				}
			}
			A.GivesAtOn.clear();
			if (!A.GivesAt.empty())
			{
				A.GivesAtOn.assign(Places.size(), 0);
				for (int PiIdx = 0; PiIdx < (int)Places.size(); PiIdx++)
				{
					A.GivesAtOn[(size_t)PiIdx] = Has(A.GivesAt, Places[PiIdx].Id) ? 1 : 0;
				}
			}
			// the one far island (4 or beyond: the motor ship) all of its places are on, -1 otherwise (Score)
			A.FarIsland = -1;
			if (!A.bHome && !A.PlaceIdx.empty() && Places[(size_t)A.PlaceIdx[0]].Island >= 4)
			{
				A.FarIsland = Places[(size_t)A.PlaceIdx[0]].Island;
				for (const int PiIdx : A.PlaceIdx)
				{
					A.FarIsland = Places[(size_t)PiIdx].Island == A.FarIsland ? A.FarIsland : -1;
				}
			}
		}
		// the far islands' box (the motor ship): OffWalkGrid()
		bFarBox = false;
		for (const FSlot& Sl : Slots)
		{
			if (Sl.Place < 0 || Places[(size_t)Sl.Place].Island < 4)
			{
				continue;
			}
			const float M = 30.f;
			if (!bFarBox)
			{
				FarX0 = Sl.Pos.X - M; FarX1 = Sl.Pos.X + M; FarY0 = Sl.Pos.Y - M; FarY1 = Sl.Pos.Y + M;
				bFarBox = true;
				continue;
			}
			FarX0 = std::min(FarX0, Sl.Pos.X - M); FarX1 = std::max(FarX1, Sl.Pos.X + M);
			FarY0 = std::min(FarY0, Sl.Pos.Y - M); FarY1 = std::max(FarY1, Sl.Pos.Y + M);
		}
		for (FPerson& P : People)
		{
			for (FDuty& D : P.Duties)
			{
				D.Place = D.PlaceId.empty() ? -1 : FindPlace(D.PlaceId);
				D.Act = FindActivity(D.Activity);
			}
			// their character (the manners' persona: from their key, so the same every load) and their own clock
			const FPersona Pe = MakePersona(P);
			P.Nerve = Pe.Nerve;
			P.Curiosity = Pe.Curiosity;
			P.Tidy = Pe.Tidy;
			P.bUmbrella = Pe.Has(HabitUmbrella);
			uint32_t ClockH = 2166136261u ^ 0x7a11e5u;
			for (const char C : P.Key)
			{
				ClockH = (ClockH ^ (uint8_t)C) * 16777619u;
			}
			const float ClockU = (float)((ClockH >> 8) & 0xFFFF) / 65535.f;
			const float ClockV = (float)((ClockH * 2654435761u >> 8) & 0xFFFF) / 65535.f;
			const float Lean = P.Chronotype == "lark" ? -0.35f : ((P.Chronotype == "owl" || P.Chronotype == "night") ? 0.4f : 0.f);
			P.HourShift = Lean + (ClockU - 0.5f) * 0.5f;
			// the fidgety and the prepared are off early, the calm and the careless at the last minute (~10 to 27 minutes)
			P.SetOff = std::min(0.45f, std::max(0.17f, 0.3f + (P.Nerve - 0.5f) * 0.22f + (P.Tidy - 0.5f) * 0.12f + (ClockV - 0.5f) * 0.08f));
		}
		for (FActivity& A : Activities)
		{
			A.bSoftHours = A.bFree && !A.bHome && !A.bAway && !A.bGather && !A.bSunrise && !A.bSunset && !A.bPlan && !A.bCircle
				&& !A.PlaceIdx.empty() && A.WhenId < 0 && A.When.empty();
			for (const int PiIdx : A.PlaceIdx)
			{
				A.bSoftHours = A.bSoftHours && !Places[(size_t)PiIdx].bIndoor;
			}
		}
		RoleMap.assign(RoleMapNames.size(), {});
		for (size_t R = 0; R < RoleMapNames.size(); R++)
		{
			for (const std::pair<std::string, std::string>& M : RoleMapNames[R])
			{
				const int From = FindActivity(M.first);
				if (From >= 0)
				{
					RoleMap[R].emplace_back(From, M.second.empty() ? -1 : FindActivity(M.second));
				}
			}
		}
		SleepAct = FindActivity("sleep");
		RestHomeAct = FindActivity("rest_home");
		GoneAct = FindActivity("stay_gone");
		MindAct = FindActivity("mind_child");
		PlayActs[0] = FindActivity("playground");
		PlayActs[1] = FindActivity("play_run");
		// the days: the plans' activities, a bit each for the once-a-day ones
		static const char* const PlanIds[] = { "visit_home", "host_guests", "couple_stroll", "chess_bench" };
		for (int I = 0; I < 4; I++)
		{
			PlanActs[I] = FindActivity(PlanIds[I]);
		}
		int Bit = 0;
		for (FActivity& A : Activities)
		{
			A.OnceBit = A.bOnce && Bit < 32 ? Bit++ : -1;
		}
		TodayDay = INT_MIN;     // (worked out again by the next Step or Resettle: the plans name activities and places)
		FlatLit.assign(Places.size(), -1);
		IndexPursuits();
		MergeTwinSeats();     // (before the stands are laid: a closed seat is no point to keep clear of)
		LinkSameSeats();
		LayStands();
		Indexed = Places.size();
	}

	void FWorld::MergeTwinSeats()
	{
		// (once per load: a closed seat is never looked at again, a merged pair's survivor has no twin left)
		auto Closable = [](const FSlot& S) { return S.Users.empty() && S.Owner < 0; };
		for (const FPlace& Pl : Places)
		{
			for (size_t I = 0; I < Pl.Slots.size(); I++)
			{
				FSlot& A = Slots[(size_t)Pl.Slots[I]];
				for (size_t J = I + 1; J < Pl.Slots.size() && A.Height > 0.f && A.Capacity == 1 && A.Seat < 0; J++)
				{
					FSlot& B = Slots[(size_t)Pl.Slots[J]];
					if (B.Height <= 0.f || B.Capacity != 1 || B.Seat >= 0 || (B.Pos - A.Pos).Len2D() >= 0.42f || std::fabs(B.Pos.Z - A.Pos.Z) > 0.3f)
					{
						continue;
					}
					const bool bBedA = A.Kind == "bed", bBedB = B.Kind == "bed";
					if (bBedA && bBedB)
					{
						continue;       // (beds are the households' own: AssignHomes, double beds' Spots)
					}
					// a bed's point with a chair on it: the chair goes
					if (bBedA || bBedB)
					{
						FSlot& Chair = bBedA ? B : A;
						if (Closable(Chair))
						{
							Chair.Capacity = 0;
							TwinSeats++;
						}
						continue;
					}
					// two seats a hand apart: the later goes; of one kind, the one left sits between them
					if (!Closable(B))
					{
						continue;
					}
					if (B.Kind == A.Kind && A.Users.empty())
					{
						// (the way in ends on the approach: it moves with it)
						const V3 Mid = (B.Pos - A.Pos) * 0.5f;
						if (!A.Inside.empty() && (A.Inside.back() - A.Approach).Len() < 0.05f)
						{
							A.Inside.back() = A.Inside.back() + Mid;
						}
						A.Pos = A.Pos + Mid;
						A.Approach = A.Approach + Mid;
					}
					B.Capacity = 0;
					TwinSeats++;
				}
			}
		}
	}

	void FWorld::LinkSameSeats()
	{
		// two places' seats on one seat (the sanatorium's lobby bench is a bench of its plot's and the cure's waiting seat,
		// two places made by two scripts): whoever sits on one takes the other (FSlot::Free), or the two sit in each other
		// (run.sh soak, two in one seat). Out of doors and in the public rooms; a flat's seats are its household's.
		std::unordered_map<int64_t, std::vector<int>> Cells;
		auto Key = [](int X, int Y) { return ((int64_t)X << 32) ^ (int64_t)(uint32_t)Y; };
		auto Seat = [&](const FSlot& Sl)
		{
			return Sl.Place >= 0 && Sl.Height > 0.f && Sl.Capacity > 0 && Sl.Seat < 0 && Sl.Kind != "bed" && !Sl.bBack
				&& Places[(size_t)Sl.Place].Kind != "flat" && !Places[(size_t)Sl.Place].bShell;
		};
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			Slots[(size_t)S].SameSeat.clear();
			if (Seat(Slots[(size_t)S]))
			{
				Cells[Key((int)std::floor(Slots[(size_t)S].Pos.X), (int)std::floor(Slots[(size_t)S].Pos.Y))].push_back(S);
			}
		}
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			FSlot& A = Slots[(size_t)S];
			if (!Seat(A))
			{
				continue;
			}
			const int CX = (int)std::floor(A.Pos.X), CY = (int)std::floor(A.Pos.Y);
			for (int DX = -1; DX <= 1; DX++)
			{
				for (int DY = -1; DY <= 1; DY++)
				{
					const auto It = Cells.find(Key(CX + DX, CY + DY));
					if (It == Cells.end())
					{
						continue;
					}
					for (const int T : It->second)
					{
						const FSlot& B = Slots[(size_t)T];
						// (a bench for two sits its two 0.36 m to either side of its point: within a body of either half)
						const float Reach = (A.Capacity > 1 ? 0.36f : 0.f) + (B.Capacity > 1 ? 0.36f : 0.f) + 0.42f;
						// (and a seat's height apart at most: the seeded town's benches stand at the seat, a room's on the floor)
						if (T != S && B.Place != A.Place && (B.Pos - A.Pos).Len2D() < Reach && std::fabs(B.Pos.Z - A.Pos.Z) <= 0.6f)
						{
							A.SameSeat.push_back(T);
						}
					}
				}
			}
		}
	}

	void FWorld::LayStands()
	{
		// docs/people_spacing.md. Two things, once the slots are all in:
		// 1. a standing slot on the very point of another (a trail's spots walked out and back, a vendor's spot given twice
		//    by two places) is moved a step aside, to its right (so the way back keeps to the other side of the way out);
		// 2. a standing slot for more than one (the promenade's spots of three, the fair's, a lookout's, the eight round a
		//    spot of its own) had all of them on its one point: each one after the first gets a spot of their own (Stands) in
		//    a row across the way it faces, 0.7 m apart, then a row half a step behind staggered between the first, then
		//    wider; never nearer than MinGap to any other slot's point or spot, never off the walk grid or onto another height
		//    (a kerb, a terrace's edge, the pier's side). A slot with fewer spots than its capacity takes no more than fit.
		// Seats, beds, queues, a ride's seats, the ice's and the snow's spots and anything out of sight keep their points.
		const float MinGap = 0.62f, OnOne = 0.42f;
		struct FTaken { int64_t Key; V3 P; int Slot; };
		std::vector<FTaken> Taken;
		auto CellKey = [](float X, float Y) { return ((int64_t)(int32_t)std::floor(X) << 32) ^ (int64_t)(uint32_t)(int32_t)std::floor(Y); };
		auto ByKey = [](const FTaken& A, const FTaken& B) { return A.Key < B.Key; };
		auto Seen = [&](const FSlot& Sl)
		{
			return Sl.Place >= 0 && Sl.Place < (int)Places.size() && !Sl.bBack && !Places[(size_t)Sl.Place].bShell;
		};
		auto Standing = [&](const FSlot& Sl)
		{
			return Seen(Sl) && Sl.Height <= 0.f && Sl.Spots.size() <= 1 && Sl.Reach.empty() && Sl.SnowJob < 0 && Sl.Queue < 0
				&& Sl.Seat < 0 && Sl.Kind != "board" && Sl.Kind != "bed";
		};
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			FSlot& Sl = Slots[(size_t)S];
			Sl.Stands.clear();
			if (!Seen(Sl))
			{
				continue;
			}
			if (Sl.Capacity == 2 && Sl.Kind == "bench" && Sl.Height > 0.f)
			{
				// (a bench for two: its two halves, SpotOf)
				const float A = Sl.Yaw / 57.29578f;
				const V3 Along(-std::sin(A) * 0.36f, std::cos(A) * 0.36f, 0.f);
				Taken.push_back({ 0, Sl.Pos + Along, S });
				Taken.push_back({ 0, Sl.Pos - Along, S });
				continue;
			}
			for (const V3& Sp : Sl.Spots)
			{
				Taken.push_back({ 0, Sp, S });
			}
			if (Sl.Spots.empty())
			{
				Taken.push_back({ 0, Sl.Pos, S });
			}
		}
		for (FTaken& T : Taken)
		{
			T.Key = CellKey(T.P.X, T.P.Y);
		}
		std::stable_sort(Taken.begin(), Taken.end(), ByKey);
		// the first point within R of C, of a slot Ok says counts (nullptr: none)
		auto Near = [&](const V3& C, float R, const auto& Ok) -> const FTaken*
		{
			const int CX = (int)std::floor(C.X), CY = (int)std::floor(C.Y);
			for (int DX = -1; DX <= 1; DX++)
			{
				for (int DY = -1; DY <= 1; DY++)
				{
					const FTaken Probe{ CellKey((float)(CX + DX), (float)(CY + DY)), V3(), -1 };
					for (auto It = std::lower_bound(Taken.begin(), Taken.end(), Probe, ByKey); It != Taken.end() && It->Key == Probe.Key; ++It)
					{
						if (std::fabs(It->P.Z - C.Z) < 1.2f && (It->P - C).Len2D() < R && Ok(*It))
						{
							return &*It;
						}
					}
				}
			}
			return nullptr;
		};
		auto Add = [&](const V3& P, int S)
		{
			const FTaken T{ CellKey(P.X, P.Y), P, S };
			Taken.insert(std::upper_bound(Taken.begin(), Taken.end(), T, ByKey), T);
		};
		// across (+ to the slot's right), forward (- behind): the row, the staggered row behind, wider, a third row, at last in front
		static const float Pattern[][2] = {
			{ 0.7f, 0.f }, { -0.7f, 0.f }, { 0.35f, -0.7f }, { -0.35f, -0.7f }, { 1.4f, 0.f }, { -1.4f, 0.f },
			{ 1.05f, -0.7f }, { -1.05f, -0.7f }, { 0.f, -1.4f }, { 0.7f, -1.4f }, { -0.7f, -1.4f }, { 1.75f, -0.7f },
			{ -1.75f, -0.7f }, { 2.1f, 0.f }, { -2.1f, 0.f }, { 1.4f, -1.4f }, { -1.4f, -1.4f }, { 0.35f, 0.7f }, { -0.35f, 0.7f },
		};
		const int NPattern = (int)(sizeof Pattern / sizeof Pattern[0]);
		// whether one can stand at C by the slot (on the walk grid, or inside a ground patch; on the slot's height: C.Z set to
		// it); bWide out: whether the slot has room round it to ask about at all (indoors, aboard, on a deck: no grid to ask
		// about walls and rails, a step to either side only)
		auto Fits = [&](const FSlot& Sl, V3& C, bool& bWide)
		{
			const FPlace& Pl = Places[(size_t)Sl.Place];
			bool bPatchHere = false;
			for (const FPatch& Pa : Patches)
			{
				bPatchHere = bPatchHere || Pa.Has(Sl.Pos.X, Sl.Pos.Y);
			}
			const bool bBlind = Pl.bIndoor || OffWalkGrid(Sl.Pos) || !bHasGround;
			const bool bOnGrid = !bBlind && !bPatchHere && Ground.Walkable(Sl.Pos.X, Sl.Pos.Y);
			const float Here = GroundAt(Sl.Pos);
			const bool bDeck = !bBlind && std::fabs(Here - Sl.Pos.Z) > 0.3f;
			bWide = !(bBlind || bDeck || (!bOnGrid && !bPatchHere));
			C.Z = Sl.Pos.Z;
			if (bBlind || bDeck)
			{
				return true;
			}
			if (bOnGrid)
			{
				const V3 Mid = (C + Sl.Pos) * 0.5f;
				if (!Ground.Walkable(C.X, C.Y) || !Ground.Walkable(Mid.X, Mid.Y))
				{
					return false;
				}
			}
			else
			{
				bool bPatch = false;
				for (const FPatch& Pa : Patches)
				{
					bPatch = bPatch || Pa.Has(C.X, C.Y);
				}
				if (!bPatch)
				{
					return false;
				}
			}
			const float Z = GroundAt(C);
			if (std::fabs(Z - Here) > 0.35f)
			{
				return false;       // (a step up or down: a kerb, a terrace's edge)
			}
			C.Z = Sl.Pos.Z + (Z - Here);
			return true;
		};
		// the K-th point of the pattern round a slot, if one can stand there; Tries: how far into the pattern this slot may go
		auto Spot = [&](const FSlot& Sl, int K, V3& C, int& Tries)
		{
			const float A = Sl.Yaw / 57.29578f;
			const V3 Fwd(std::cos(A), std::sin(A), 0.f), Right(-std::sin(A), std::cos(A), 0.f);
			C = Sl.Pos + Right * Pattern[K][0] + Fwd * Pattern[K][1];
			bool bWide = true;
			const bool bOk = Fits(Sl, C, bWide);
			Tries = bWide ? NPattern : 2;
			return bOk;
		};
		// 1. off another's point (outdoors only: an indoor slot's way in ends at its very approach)
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			FSlot& Sl = Slots[(size_t)S];
			if (!Standing(Sl) || Places[(size_t)Sl.Place].bIndoor || !Sl.Thing.empty())
			{
				continue;
			}
			auto Before = [&](const FTaken& T) { return T.Slot != S && (T.Slot < S || !Standing(Slots[(size_t)T.Slot])); };
			if (!Near(Sl.Pos, OnOne, Before))
			{
				continue;
			}
			auto Other = [&](const FTaken& T) { return T.Slot != S; };
			int Tries = NPattern;
			for (int K = 0; K < Tries; K++)
			{
				V3 C;
				if (!Spot(Sl, K, C, Tries) || Near(C, MinGap, Other))
				{
					continue;
				}
				const V3 By = C - Sl.Pos;
				Taken.erase(std::remove_if(Taken.begin(), Taken.end(), [S](const FTaken& T) { return T.Slot == S; }), Taken.end());
				Sl.Pos = C;
				Sl.Approach = Sl.Approach + By;
				Add(C, S);
				break;
			}
		}
		// 2. a spot each, laid as people stand when nobody tells them where, not in a ruled row (docs/people_spacing.md, 1 and
		// 4). Each slot's spots are rolled once from its own index (the same at every load: nobody's spot moves):
		//  - a row (the rail, a lookout, the square): beside one another across the way it faces, 0.68 .. 1.05 m apart, a
		//    little in front of or behind the line, then a looser second row; the outer ones turned a few degrees to the middle;
		//  - an arc: somebody who serves faces back at it from 1 .. 4.5 m in front (a stall's seller, a ride's operator, a
		//    barker): round them at the slot's own distance, each turned to them, then a second arc behind;
		//  - a walk's spot (the next spot of its place is straight ahead or behind: a stroll's, a round's, the fair's lane):
		//    the slot itself moves 0.8 m off the walk to one side (walkers pass by it, not through), its people a loose line
		//    along the walk, turned out from it.
		// Every spot (and a slot for one on its feet) its own few degrees (StandTurn). Off the grid: a step to either side.
		const int MostSpots = 12;
		std::vector<int> Servers;
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			const FSlot& Sl = Slots[(size_t)S];
			if (Sl.Kind == "staff" && Seen(Sl) && !Places[(size_t)Sl.Place].bIndoor)
			{
				Servers.push_back(S);
			}
		}
		auto Roll = [](int Seed, int K)
		{
			uint32_t H = (uint32_t)Seed * 0x9E3779B1u ^ ((uint32_t)K + 0x7F4A7C15u) * 0x85EBCA77u;
			H ^= H >> 15;
			H *= 0x2C1B3C6Du;
			H ^= H >> 12;
			H *= 0x297A2D39u;
			H ^= H >> 15;
			return (float)(H & 0xFFFFFFu) / 16777216.f;
		};
		auto Wrap = [](float D)
		{
			D = std::fmod(D, 360.f);
			return D > 180.f ? D - 360.f : (D < -180.f ? D + 360.f : D);
		};
		struct FStandCand
		{
			V3 P;
			float Turn;
		};
		std::vector<FStandCand> Cands;
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			FSlot& Sl = Slots[(size_t)S];
			Sl.StandTurn.clear();
			// (indoors the rooms' ways are walked to the very approach: a step off them is into a wall or a counter)
			if (!Standing(Sl) || Places[(size_t)Sl.Place].bIndoor || (Sl.Kind == "staff" && Sl.Capacity < 2))
			{
				continue;
			}
			const float OwnTurn = (Roll(S, 0) - 0.5f) * 12.f;
			if (Sl.Capacity < 2)
			{
				// (one on their feet: their few degrees; not at a game's or a photo's mark, aimed at what is there)
				if (Sl.Kind != "game_spot" && Sl.Kind != "pose_spot" && Sl.Kind != "photo_spot" && Sl.Thing.empty())
				{
					Sl.StandTurn.push_back(OwnTurn);
				}
				continue;
			}
			auto Other = [&](const FTaken& T) { return T.Slot != S; };
			auto Mine = [&](const FTaken& T) { return T.Slot == S; };
			const int Want = std::min(Sl.Capacity, MostSpots) - 1;
			V3 Probe = Sl.Pos;
			bool bWide = true;
			Fits(Sl, Probe, bWide);
			if (!bWide)
			{
				// (no grid to ask: a step to either side, as before)
				Sl.StandTurn.push_back(OwnTurn);
				int Tries = 2;
				for (int K = 0; K < Tries && (int)Sl.Stands.size() < Want; K++)
				{
					V3 C;
					if (!Spot(Sl, K, C, Tries) || Near(C, MinGap, Other) || Near(C, MinGap, Mine))
					{
						continue;
					}
					Sl.Stands.push_back(C);
					Sl.StandTurn.push_back((Roll(S, 50 + K) - 0.5f) * 12.f);
					Add(C, S);
				}
				// (no room for all it was given here either: as many as stand apart, or two would stand on one point)
				Sl.Capacity = std::min(Sl.Capacity, (int)Sl.Stands.size() + 1);
				continue;
			}
			float A = Sl.Yaw / 57.29578f;
			V3 Fwd(std::cos(A), std::sin(A), 0.f), Right(-std::sin(A), std::cos(A), 0.f);
			// somebody serving in front, facing back
			int Server = -1;
			float ServerD = 4.5f;
			for (const int T : Servers)
			{
				const FSlot& Sv = Slots[(size_t)T];
				const V3 D = (Sv.Pos - Sl.Pos).Flat();
				const float L = D.Len2D();
				if (L < 1.f || L >= ServerD || std::fabs(Sv.Pos.Z - Sl.Pos.Z) > 1.f)
				{
					continue;
				}
				const float SA = Sv.Yaw / 57.29578f;
				if ((D.X * Fwd.X + D.Y * Fwd.Y) / L > 0.77f && std::cos(SA) * Fwd.X + std::sin(SA) * Fwd.Y < -0.5f)
				{
					Server = T;
					ServerD = L;
				}
			}
			// a walk's spot: the nearest other spot of its place is straight ahead or behind
			bool bWalkSpot = false;
			if (Server < 0)
			{
				float Nearest = 30.f;
				for (const int T : Places[(size_t)Sl.Place].Slots)
				{
					if (T == S || !Standing(Slots[(size_t)T]))
					{
						continue;
					}
					const V3 D = (Slots[(size_t)T].Pos - Sl.Pos).Flat();
					const float L = D.Len2D();
					if (L > 0.3f && L < Nearest)
					{
						Nearest = L;
						bWalkSpot = std::fabs(D.X * Fwd.X + D.Y * Fwd.Y) / L > 0.87f;
					}
				}
			}
			float Out = 0.f;        // (a walk's spot: the side it moved to, + its right)
			if (bWalkSpot && Sl.Thing.empty() && Sl.Kind != "staff")
			{
				const float First = Roll(S, 1) < 0.5f ? 1.f : -1.f;
				for (const float Way : { First, -First })
				{
					V3 C = Sl.Pos + Right * (Way * 0.8f);
					bool bRoom = true;
					if (!Fits(Sl, C, bRoom) || Near(C, MinGap, Other))
					{
						continue;
					}
					const V3 By = C - Sl.Pos;
					Taken.erase(std::remove_if(Taken.begin(), Taken.end(), [S](const FTaken& T) { return T.Slot == S; }), Taken.end());
					Sl.Pos = C;
					Sl.Approach = Sl.Approach + By;
					Add(C, S);
					Out = Way;
					break;
				}
			}
			Cands.clear();
			const bool bRightFirst = Roll(S, 2) < 0.5f;
			float Turn0 = OwnTurn;
			if (Server >= 0)
			{
				// an arc round whoever serves
				const V3 F = Slots[(size_t)Server].Pos;
				const V3 D0 = (Sl.Pos - F).Flat();
				const float R0 = std::max(1.f, D0.Len2D());
				const float T0 = std::atan2(D0.Y, D0.X);
				auto To = [&](const V3& C) { return Wrap(PeopleSimYawTo(C, F) - Sl.Yaw); };
				Turn0 = To(Sl.Pos) + OwnTurn * 0.5f;
				for (int Ring = 0; Ring < 2; Ring++)
				{
					float Cum[2] = { Ring ? -0.36f : 0.f, Ring ? -0.36f : 0.f };
					for (int K = 0; K < 8; K++)
					{
						const int Side = (K % 2 == 0) == bRightFirst ? 0 : 1;
						Cum[Side] += Ring && K < 2 ? 0.72f : 0.7f + 0.32f * Roll(S, 10 + Ring * 20 + K);
						const float Rad = R0 + (Ring ? 0.72f + 0.16f * Roll(S, 60 + K) : (Roll(S, 70 + K) - 0.5f) * 0.18f);
						const float Th = T0 + (Side ? -1.f : 1.f) * Cum[Side] / Rad;
						const V3 C = F + V3(std::cos(Th) * Rad, std::sin(Th) * Rad, 0.f);
						Cands.push_back({ C, To(C) + (Roll(S, 80 + Ring * 20 + K) - 0.5f) * 8.f });
					}
				}
			}
			else if (Out != 0.f)
			{
				// a loose line along the walk, beside it, turned out from it
				Turn0 = Out * (40.f + 35.f * Roll(S, 3));
				for (int Line = 0; Line < 2; Line++)
				{
					float Cum[2] = { Line ? -0.4f : 0.f, Line ? -0.4f : 0.f };
					for (int K = 0; K < 8; K++)
					{
						const int Side = (K % 2 == 0) == bRightFirst ? 0 : 1;
						Cum[Side] += Line && K < 2 ? 0.8f : 0.7f + 0.35f * Roll(S, 10 + Line * 20 + K);
						const float Across = Out * (Line ? 0.66f + 0.2f * Roll(S, 60 + K) : 0.22f * Roll(S, 70 + K));
						const V3 C = Sl.Pos + Fwd * ((Side ? -1.f : 1.f) * Cum[Side]) + Right * Across;
						Cands.push_back({ C, Out * (35.f + 45.f * Roll(S, 80 + Line * 20 + K)) });
					}
				}
			}
			else
			{
				// a row across the way it faces, and a looser one behind
				for (int Row = 0; Row < 2; Row++)
				{
					float Cum[2] = { Row ? -0.36f : 0.f, Row ? -0.36f : 0.f };
					for (int K = 0; K < 8; K++)
					{
						const int Side = (K % 2 == 0) == bRightFirst ? 0 : 1;
						const float Sign = Side ? -1.f : 1.f;
						Cum[Side] += Row && K < 2 ? 0.72f + 0.1f * Roll(S, 5 + K) : 0.68f + 0.37f * Roll(S, 10 + Row * 20 + K);
						const float Ahead = Row ? -(0.62f + 0.22f * Roll(S, 60 + K)) : (Roll(S, 70 + K) - 0.5f) * 0.32f;
						const V3 C = Sl.Pos + Right * (Sign * Cum[Side]) + Fwd * Ahead;
						// (the far ones turned a little to the middle; each their few degrees)
						const float ToMiddle = -Sign * std::min(1.f, Cum[Side] / 1.4f) * (3.f + 9.f * Roll(S, 90 + K));
						Cands.push_back({ C, ToMiddle + (Roll(S, 80 + Row * 20 + K) - 0.5f) * 10.f });
					}
				}
			}
			Sl.StandTurn.push_back(Turn0);
			for (size_t K = 0; K < Cands.size() && (int)Sl.Stands.size() < Want; K++)
			{
				V3 C = Cands[K].P;
				bool bRoom = true;
				if (!Fits(Sl, C, bRoom) || Near(C, MinGap, Other) || Near(C, MinGap, Mine))
				{
					continue;
				}
				Sl.Stands.push_back(C);
				Sl.StandTurn.push_back(Wrap(Cands[K].Turn));
				Add(C, S);
			}
			// (no room for all it was given: as many as stand apart)
			Sl.Capacity = std::min(Sl.Capacity, (int)Sl.Stands.size() + 1);
			if (Sl.Kind == "staff")
			{
				Sl.StandTurn.clear();       // (at work: the post's own facing)
			}
		}
	}

	float FWorld::StandTurnOf(const FPerson& P, int Slot, bool bOwn) const
	{
		if (Slot < 0 || Slot >= (int)Slots.size() || Slots[(size_t)Slot].StandTurn.empty())
		{
			return 0.f;
		}
		const FSlot& Sl = Slots[(size_t)Slot];
		// their own few degrees (the same for them at this slot every time they come: nobody turns on the spot)
		uint32_t H = (uint32_t)P.Id * 2654435761u ^ (uint32_t)Slot * 40503u;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		const float Theirs = ((float)(H & 1023u) / 1023.f - 0.5f) * 8.f;
		if (!bOwn)
		{
			return Theirs;
		}
		const int K = P.Reserved == Slot && P.StandI >= 0 && P.StandI < (int)Sl.StandTurn.size() ? P.StandI : 0;
		return Sl.StandTurn[(size_t)K] + Theirs * 0.5f;
	}

	const FDuty* FWorld::DutyFor(const FPerson& P, const FActivity& A) const
	{
		const int AI = (int)(&A - Activities.data());
		for (const FDuty& D : P.Duties)
		{
			if (D.Place >= 0 && (D.Act >= 0 ? D.Act == AI : D.Activity == A.Id))
			{
				return &D;
			}
		}
		return nullptr;
	}

	bool FWorld::InsideShell(const FPerson& P) const
	{
		return P.Place >= 0 && P.Slot >= 0 && (Places[P.Place].bShell || Slots[P.Slot].bBack)
			&& (P.State == EState::Doing || P.State == EState::Settling || P.State == EState::Leaving);
	}

	void FWorld::StaffOnShift(const std::string& PlaceId, const std::string& Role, std::vector<int>& Out) const
	{
		Out.clear();
		const int Pl = FindPlace(PlaceId);
		if (Pl < 0)
		{
			return;
		}
		for (const FPerson& P : People)
		{
			if (P.Place != Pl || P.Activity < 0 || (P.State != EState::Doing && P.State != EState::Settling))
			{
				continue;
			}
			// the sailing school's staff at a part of a session: by their staff role (coach, bosun: the talk, the shop) while
			// ashore, or by their slot (coach_head, coach_kids, coach_juniors, bosun: the engine's launch driver) afloat too
			if (P.Program >= 0 && !P.StaffRole.empty())
			{
				const bool bBySlot = !Role.empty() && Role == P.MemberSlot;
				if (bBySlot || ((Role.empty() || P.StaffRole == Role) && !Activities[P.Activity].bAfloat))
				{
					Out.push_back(P.Id);
				}
				continue;
			}
			if (!Activities[P.Activity].bStaff)
			{
				continue;
			}
			if (!Role.empty() && !P.MemberSlot.empty() && Role == P.MemberSlot)
			{
				Out.push_back(P.Id);        // (the staff's own duties asked for by their slot)
				continue;
			}
			const FDuty* D = DutyFor(P, Activities[P.Activity]);
			if (D && D->Place == Pl && (Role.empty() || D->Role == Role))
			{
				Out.push_back(P.Id);
			}
		}
	}

	void FWorld::SetGathering(const std::string& Id, const std::string& PlaceOrKind, float From, float To, float Pull, EGatherMode Mode, bool bFace, const V3& Face)
	{
		ClearGathering(Id);
		FGathering G;
		G.Id = Id;
		G.PlaceOrKind = PlaceOrKind;
		G.From = From;
		G.To = To;
		G.Pull = std::max(0.f, std::min(Pull, 3.f));
		G.Mode = Mode;
		G.bFace = bFace;
		G.Face = Face;
		const int Pl = FindPlace(PlaceOrKind);
		if (Pl >= 0)
		{
			G.Places.push_back(Pl);
		}
		else
		{
			for (int I = 0; I < (int)Places.size(); I++)
			{
				if (Places[I].Kind == PlaceOrKind && !Places[I].bShell)
				{
					G.Places.push_back(I);
				}
			}
		}
		Gatherings.push_back(G);
	}

	void FWorld::ClearGathering(const std::string& Id)
	{
		Gatherings.erase(std::remove_if(Gatherings.begin(), Gatherings.end(), [&](const FGathering& G) { return G.Id == Id; }), Gatherings.end());
	}

	const FWorld::FGathering* FWorld::GatheringAt(int Place) const
	{
		for (const FGathering& G : Gatherings)
		{
			if (InHours(G.From, G.To, Hour) && std::find(G.Places.begin(), G.Places.end(), Place) != G.Places.end())
			{
				return &G;
			}
		}
		return nullptr;
	}

	bool FWorld::FlatLitNow(int Place) const
	{
		const FPlace& Pl = Places[Place];
		// daylight indoors is enough till a little before sunset (and from a little after sunrise); on a dark day (thick
		// cloud, rain) the lamps go on up to three hours sooner and stay on longer in the morning, and in the gloomiest
		// all day long
		const float Lead = 3.f * std::max(0.f, Gloom - 0.45f) / 0.55f;
		const bool bDark = !bSunUp || Hour > Sunset - 0.4f - Lead || Hour < Sunrise + 0.3f + Lead || Gloom > 0.92f;
		if (!bDark)
		{
			return false;
		}
		for (const int Id : Pl.Residents)
		{
			const FPerson& P = People[Id];
			if (P.Place != Place || P.Activity < 0)
			{
				continue;
			}
			const bool bThere = P.State == EState::Doing || P.State == EState::Settling || P.State == EState::Leaving || P.State == EState::Idle;
			if (!bThere)
			{
				continue;
			}
			if (Activities[P.Activity].Pose != EPose::Sleep)
			{
				return true;
			}
			// a lamp by the bed a while after lying down (some read, some put it out at once)
			uint32_t H = (uint32_t)(P.Id * 2246822519u) ^ (uint32_t)(Time / 86400.0) * 3266489917u;
			const double Lamp = 60.0 * (Rand(H) < 0.4f ? 2.0 : 6.0 + 20.0 * Rand(H));
			if (P.State == EState::Settling || Time - P.StateStart < Lamp)
			{
				return true;
			}
		}
		return false;
	}

	void FWorld::UpdateLights(std::vector<int>& Changed)
	{
		Changed.clear();
		if (FlatLit.size() != Places.size())
		{
			FlatLit.assign(Places.size(), -1);
		}
		for (int I = 0; I < (int)Places.size(); I++)
		{
			if (Places[I].Windows.empty())
			{
				continue;
			}
			const int8_t Now = FlatLitNow(I) ? 1 : 0;
			if (FlatLit[I] != Now)
			{
				FlatLit[I] = Now;
				Changed.push_back(I);
			}
		}
	}

	void FWorld::RollDays()
	{
		DayRoll++;
		for (FPerson& P : People)
		{
			if (P.Spread <= 0.f)
			{
				P.WakeJ = P.BedJ = 0.f;
				continue;
			}
			uint32_t H = (uint32_t)(P.Id * 2654435761u) ^ (uint32_t)(DayRoll * 40503u) ^ Opt.Seed;
			H |= 1u;
			Rand(H);
			// mostly near their usual, now and then a lot off (up before dawn, a late night)
			const float A = Rand(H) * 2.f - 1.f, B = Rand(H) * 2.f - 1.f;
			P.WakeJ = P.Spread * A * std::fabs(A);
			P.BedJ = P.Spread * B * std::fabs(B);
			// weekends: up later, to bed later (not the children)
			if (!P.bChild && (Weekday == 4 || Weekday == 5))
			{
				P.BedJ += 0.6f * P.Spread;
			}
			if (!P.bChild && (Weekday == 4 || Weekday == 5))
			{
				P.WakeJ += 0.8f * P.Spread;
			}
		}
	}

	// --- homes -------------------------------------------------------------------------------------------

	bool FWorld::SetHome(const std::string& Household, const std::string& FlatId)
	{
		const int F = FindPlace(FlatId);
		if (F < 0 || Places[F].Kind != "flat")
		{
			return false;
		}
		for (FPlace& Pl : Places)
		{
			if (Pl.Kind == "flat" && Pl.Id != FlatId)
			{
				Pl.Residents.erase(std::remove_if(Pl.Residents.begin(), Pl.Residents.end(),
					[&](int Id) { return People[Id].Household == Household; }), Pl.Residents.end());
			}
		}
		FPlace& Flat = Places[F];
		// guests on a stay have a room one after another: two such households in it is in order
		bool bStay = false;
		for (const FPerson& P : People)
		{
			bStay |= P.Household == Household && P.StayCycle > 0;
		}
		for (const int Id : Flat.Residents)
		{
			if (People[Id].Household != Household && !(bStay && People[Id].StayCycle > 0))
			{
				return false;       // somebody else's
			}
		}
		for (FPerson& P : People)
		{
			if (P.Household == Household)
			{
				P.Home = F;
				if (std::find(Flat.Residents.begin(), Flat.Residents.end(), P.Id) == Flat.Residents.end())
				{
					Flat.Residents.push_back(P.Id);
				}
			}
		}
		return true;
	}

	void FWorld::AssignHomes()
	{
		// households in the order of people.json; each takes the first free flat with enough beds, spread over the
		// houses and stairs (a seeded shuffle), unless it already has one (SetHome from the save)
		std::vector<int> Flats;
		for (int I = 0; I < (int)Places.size(); I++)
		{
			// a private home (the ranger's hut, a tent) is only for whoever people.json gives it
			if (Places[I].Kind == "flat" && !Places[I].bPrivate)
			{
				Flats.push_back(I);
			}
		}
		uint32_t R = Opt.Seed ^ 0x51ED270Bu;
		for (int I = (int)Flats.size() - 1; I > 0; I--)
		{
			const int K = (int)(Rand(R) * (I + 1)) % (I + 1);
			std::swap(Flats[I], Flats[K]);
		}
		auto Beds = [&](int F)
		{
			int N = 0;
			for (const int S : Places[F].Slots)
			{
				if (Slots[S].Kind == "bed")
				{
					N += Slots[S].Capacity;
				}
			}
			return N;
		};
		std::vector<std::string> Done;
		// the townsfolk's flats are given by the generator (townsfolk.json home)
		for (const FPerson& P : People)
		{
			if (P.Home < 0 && !P.HomeId.empty() && !Has(Done, P.Household))
			{
				Done.push_back(P.Household);
				SetHome(P.Household, P.HomeId);
			}
		}
		Done.clear();
		for (const FPerson& P : People)
		{
			if (Has(Done, P.Household))
			{
				continue;
			}
			Done.push_back(P.Household);
			if (P.Home >= 0)
			{
				continue;
			}
			// the Academgorodok's people keep to its flats, the town's to the town's buildings
			auto Ok = [&](int F) { return Places[F].bShell == P.bTown; };
			int Size = 0;
			for (const FPerson& Q : People)
			{
				Size += Q.Household == P.Household ? 1 : 0;
			}
			int Pick = -1, PickBeds = -1;
			for (const int F : Flats)
			{
				if (Ok(F) && Places[F].Residents.empty() && Beds(F) >= Size)
				{
					Pick = F;
					break;
				}
			}
			// none with enough beds left: the free flat with the most (the rest sleep on a sofa)
			for (const int F : Flats)
			{
				if (Pick < 0 && Ok(F) && Places[F].Residents.empty() && Beds(F) > PickBeds)
				{
					Pick = -1;
					PickBeds = Beds(F);
				}
			}
			for (const int F : Flats)
			{
				if (Pick < 0 && PickBeds > 0 && Ok(F) && Places[F].Residents.empty() && Beds(F) == PickBeds)
				{
					Pick = F;
				}
			}
			if (Pick >= 0)
			{
				SetHome(P.Household, Places[Pick].Id);
			}
		}
		ReserveOwnSlots();
		// beds: one each while there are beds; a double bed takes two of a household (a couple, a mother and her
		// child); the rest sleep on a sofa
		for (FPlace& Flat : Places)
		{
			if (Flat.Kind != "flat")
			{
				continue;
			}
			for (const int S : Flat.Slots)
			{
				Slots[S].Owner = -1;
				Slots[S].Users.clear();
			}
			std::vector<int> Taken(Flat.Slots.size(), 0);
			for (int Pass = 0; Pass < 2; Pass++)
			{
				for (const int Id : Flat.Residents)
				{
					FPerson& P = People[Id];
					if (Pass == 0)
					{
						P.BedSlot = -1;
					}
					if (P.BedSlot >= 0)
					{
						continue;
					}
					// pass 0: an empty bed (single beds first); pass 1: the free half of a double one, else a sofa
					for (size_t K = 0; K < Flat.Slots.size() && P.BedSlot < 0; K++)
					{
						const FSlot& Sl = Slots[Flat.Slots[K]];
						const bool bFits = Pass == 0 ? Sl.Kind == "bed" && Taken[K] == 0 && Sl.Capacity == 1
							: Sl.Kind == "bed" && Taken[K] < Sl.Capacity;
						if (bFits)
						{
							P.BedSlot = Flat.Slots[K];
							Taken[K]++;
						}
					}
					if (Pass == 0)
					{
						for (size_t K = 0; K < Flat.Slots.size() && P.BedSlot < 0; K++)
						{
							if (Slots[Flat.Slots[K]].Kind == "bed" && Taken[K] == 0)
							{
								P.BedSlot = Flat.Slots[K];
								Taken[K]++;
							}
						}
					}
					for (size_t K = 0; Pass == 1 && K < Flat.Slots.size() && P.BedSlot < 0; K++)
					{
						if (Slots[Flat.Slots[K]].Kind == "sofa" && Taken[K] == 0)
						{
							P.BedSlot = Flat.Slots[K];
							Taken[K]++;
						}
					}
					if (P.BedSlot >= 0 && Slots[P.BedSlot].Owner < 0 && Slots[P.BedSlot].Kind == "bed")
					{
						Slots[P.BedSlot].Owner = Id;
					}
				}
			}
		}
	}

	void FWorld::ReserveOwnSlots()
	{
		for (FSlot& Sl : Slots)
		{
			if (!Sl.OwnerKey.empty())
			{
				const int Who = FindPerson(Sl.OwnerKey);
				// a keeper who isn't in the town (any more): nobody's, and nobody else's either
				Sl.Owner = Who >= 0 ? Who : -2;
			}
		}
		for (const FPerson& P : People)
		{
			const size_t Colon = P.OwnSlot.find(':');
			if (Colon == std::string::npos)
			{
				continue;
			}
			const int Pl = FindPlace(P.OwnSlot.substr(0, Colon));
			const std::string Tag = P.OwnSlot.substr(Colon + 1);
			if (Pl < 0)
			{
				continue;
			}
			for (const int S : Places[Pl].Slots)
			{
				if (Slots[S].Tag == Tag)
				{
					Slots[S].Owner = P.Id;
				}
			}
		}
	}

	// --- the day -----------------------------------------------------------------------------------------

	float FWorld::Rand(uint32_t& S) const
	{
		S ^= S << 13;
		S ^= S >> 17;
		S ^= S << 5;
		return (S & 0xFFFFFF) / 16777216.f;
	}

	bool FWorld::InHours(float From, float To, float H) const
	{
		if (To - From >= 24.f || To == From)
		{
			return true;
		}
		// Wrap24(X + 48) with the range the callers' hours (0..24) put it in tested first: the same float, fewer compares
		// (this runs for everybody every step, through DutyNow)
		const float From48 = From + 48.f, To48 = To + 48.f;
		From = From48 >= 48.f && From48 < 72.f ? From48 - 48.f : Wrap24(From48);
		To = To48 >= 48.f && To48 < 72.f ? To48 - 48.f : Wrap24(To48);
		if (From <= To)
		{
			return H >= From && H < To;
		}
		return H >= From || H < To;
	}

	float FWorld::Trait(const FPerson& P, const std::string& T) const
	{
		if (T == "social") return P.Social;
		if (T == "active") return P.Active;
		if (T == "studious") return P.Studious;
		if (T == "gamer") return P.Gamer;
		if (T == "nature") return P.NatureLove;
		if (T == "sun") return P.SunLove;
		return 0.5f;
	}

	float FWorld::StayAt(const FPerson& P) const
	{
		const float Cycle = (float)P.StayCycle;
		float At = std::fmod((float)(Week % P.StayCycle) * 7.f + (float)Weekday + Hour / 24.f - (float)P.StayFrom, Cycle);
		return At < 0.f ? At + Cycle : At;
	}

	bool FWorld::Gone(const FPerson& P) const
	{
		if (P.StayCycle <= 0 || GoneAct < 0)
		{
			return false;
		}
		// a stay with a season ("when"): out of it nobody comes (or, "off": "here", nobody leaves)
		if (P.StayWhenId >= 0 && !(P.StayWhenId < (int)CondOn.size() && CondOn[(size_t)P.StayWhenId] != 0))
		{
			return !P.bStayOffHere;
		}
		const float At = StayAt(P);
		return At < P.StayArrive / 24.f || At >= (float)P.StayDays + P.StayLeave / 24.f;
	}

	bool FWorld::OnGuestTrain(const FPerson& P) const
	{
		if (P.StayCycle <= 0 || P.StayWhenId >= 0 || P.State != EState::Away || P.Activity != GoneAct
			|| (P.StayRideIn <= 0.f && P.StayRideOut <= 0.f))
		{
			return false;
		}
		// days from the hour they went (the train out) and to the hour they come (the train in), round the cycle
		const float Cycle = (float)P.StayCycle;
		const float At = StayAt(P);
		float Since = At - ((float)P.StayDays + P.StayLeave / 24.f);
		Since += Since < 0.f ? Cycle : 0.f;
		float Until = P.StayArrive / 24.f - At;
		Until += Until <= 0.f ? Cycle : 0.f;
		return Since < P.StayRideOut / 24.f || Until <= P.StayRideIn / 24.f;
	}

	int FWorld::DutyNow(const FPerson& P, bool& bSleep) const
	{
		bSleep = false;
		if (Gone(P))
		{
			return GoneAct;     // not in the town: no bed here tonight either
		}
		if (InHours(BedOf(P), WakeOf(P), Hour))
		{
			bSleep = true;
			return SleepAct >= 0 ? SleepAct : FindActivity("sleep");
		}
		// a group of theirs keeps its programme now (the sailing school's session): that first, like a duty that wins over
		// work and school (the school's members are picked so it doesn't clash; in summer it is the holidays)
		if (!P.Member.empty())
		{
			const int Prog = ProgramNow(P);
			if (Prog >= 0)
			{
				return Prog;
			}
		}
		for (const FDuty& D : P.Duties)
		{
			{
				const int A = ActOf(D);
				if (bDayOff && A >= 0 && Activities[A].bHolidayOff)
				{
					continue;       // a public holiday: no school, the offices shut
				}
				if (A >= 0 && !ConditionOk(Activities[(size_t)A]))
				{
					continue;       // a duty at a "when" activity is kept only while the game has its condition on (the book club)
				}
				if ((P.Today & TodayCold) && A >= 0 && Activities[(size_t)A].bSickOff)
				{
					continue;       // home with a cold: no school, no train to work
				}
			}
			if (D.StayDay >= 0 && D.StayDay != StayDayOf(P))
			{
				continue;           // the day they come, the day they leave
			}
			// set off a little early: they go there first (each by their own habit: FPerson::SetOff)
			const float Early = D.From - P.SetOff;
			if (!InHours(Early, D.To, Hour))
			{
				continue;
			}
			// a weekday duty that started yesterday evening (a night shift) counts for yesterday; the early setting-off
			// before midnight for a shift from just after it counts for tomorrow
			int Day = Weekday;
			const float EarlyW = Wrap24(Early + 48.f), ToW = Wrap24(D.To + 48.f);
			if (D.To - Early < 24.f && EarlyW > ToW)
			{
				if (Hour < ToW && Early >= 0.f)
				{
					Day = (Weekday + 6) % 7;
				}
				else if (Hour >= EarlyW && Early < 0.f)
				{
					Day = (Weekday + 1) % 7;
				}
			}
			if ((D.Days >> Day) & 1)
			{
				return ActOf(D);
			}
		}
		return -1;
	}

	float FWorld::FreeHoursLeft(const FPerson& P) const
	{
		float Left = BedOf(P) - Hour;
		if (Left < 0.f)
		{
			Left += 24.f;
		}
		for (const FDuty& D : P.Duties)
		{
			const float In = D.From - Hour;
			if (!((D.Days >> Weekday) & 1) || In <= 0.f || In >= Left || (D.StayDay >= 0 && D.StayDay != StayDayOf(P)))
			{
				continue;
			}
			// a duty DutyNow skips today ends nobody's free time either (a public holiday's school, the book club out of its
			// season, work with a cold): the morning of a holiday was cut short at the school's hour, nothing longer chosen
			const int DutyAct = ActOf(D);
			if (DutyAct >= 0)
			{
				const FActivity& DA = Activities[(size_t)DutyAct];
				if ((bDayOff && DA.bHolidayOff) || !ConditionOk(DA) || ((P.Today & TodayCold) && DA.bSickOff))
				{
					continue;
				}
			}
			Left = In;
		}
		return Left;
	}

	bool FWorld::SlotFits(const FPerson& P, const FActivity& A, int S) const
	{
		const FSlot& Sl = Slots[S];
		const FPlace& Pl = Places[Sl.Place];
		// interned kinds (Index) when the slot and the place have them: no string compares in the hot loop
		const bool bK = A.bK && Sl.K >= 0 && Pl.K >= 0;
		if (bK)
		{
			if (!A.SlotK.empty() && !A.HasSlotK(Sl.K))
			{
				return false;
			}
		}
		else if (!A.Slots.empty() && !Has(A.Slots, Sl.Kind))
		{
			return false;
		}
		const bool bBed = bK ? Sl.K == 0 : Sl.Kind == "bed";
		const bool bSofa = bK ? Sl.K == 1 : Sl.Kind == "sofa";
		const bool bFlat = bK ? Pl.K == 2 : Pl.Kind == "flat";
		const bool bSnow = bK ? Pl.K == 3 : Pl.Kind == "snow";
		bool bPlace = false;
		if (A.bGather)
		{
			// a gathering's activity: only where one of its mode is on now
			const FGathering* G = GatheringAt(Sl.Place);
			bPlace = G && (int)G->Mode == A.GatherMode;
		}
		else if (A.bStaff)
		{
			// at work: their own workplace, a slot of their role (or one for anybody of its staff)
			const FDuty* D = DutyFor(P, A);
			bPlace = D && D->Place == Sl.Place && (Sl.Tag.empty() || Sl.Tag == D->Role);
		}
		else if (A.bVisit)
		{
			// a guest: at the flat they are asked to today, at a seat nobody there sleeps on (never a bed)
			if (Sl.Place != P.PlanPlace || P.PlanPlace == P.Home || bBed)
			{
				return false;
			}
			if (bSofa && bFlat)
			{
				for (const int Id : Pl.Residents)
				{
					if (People[(size_t)Id].BedSlot == S)
					{
						return false;
					}
				}
			}
			return Pl.Island >= 0 && Sl.Free(P.Id) && !Sl.bHeld;     // (nor the seat the hero sits on)
		}
		else if (bK)
		{
			bPlace = (A.bHome && Sl.Place == P.Home) || A.HasPlaceK(Pl.K);
		}
		else
		{
			for (const std::string& K : A.Places)
			{
				if (K == "home" ? Sl.Place == P.Home : K == Pl.Kind)
				{
					bPlace = true;
				}
			}
		}
		if (!bPlace || Pl.Island < 0 || (bSnow && Sl.SnowJob < 0))
		{
			return false;
		}
		if (A.bForWant && !A.GivesHere(Sl.Place))
		{
			return false;       // an errand only for the thing: where it is given (the fair's sweet tents)
		}
		if (Sl.Owner != -1 && Sl.Owner != P.Id && !(bBed && bFlat && Sl.Place == P.Home && Sl.Capacity > 1))
		{
			return false;
		}
		// a bed: only their own (a sofa at home for a nap is fine)
		if (bBed && S != P.BedSlot)
		{
			return false;
		}
		// nobody else's flat
		if (bFlat && Sl.Place != P.Home)
		{
			return false;
		}
		// a sofa somebody of the household sleeps on is theirs from a while before their bedtime
		if (bSofa && bFlat)
		{
			for (const int Id : Pl.Residents)
			{
				const FPerson& Q = People[Id];
				if (Id != P.Id && Q.BedSlot == S && InHours(BedOf(Q) - 1.6f, WakeOf(Q), Hour))
				{
					return false;
				}
			}
		}
		// a counter's queue: only the first free spot of its line (and none the hero stands on)
		if ((Sl.Queue >= 0 || Sl.bHeld) && !QueueOpenFor(S) && std::find(Sl.Users.begin(), Sl.Users.end(), P.Id) == Sl.Users.end())
		{
			return false;
		}
		// away (work in another town, school, the lab's gate): a door to leave the world by, not a seat: no room to keep
		return A.bAway || Sl.Free(P.Id);
	}

	int FWorld::PickSlot(const FPerson& P, const FActivity& A, float& OutMinutes) const
	{
		OutMinutes = A.MinMinutes;
		if (A.Id == "sleep" && P.BedSlot >= 0)
		{
			return P.BedSlot;
		}
		const V3 From = Where(P);
		const int Island = P.Island;
		int Best = -1;
		float BestScore = 1e30f;
		// the places to look at: the activity's kinds (indexed), their home, a gathering's places, their own workplace
		thread_local std::vector<int> Cand;
		Cand.clear();
		// (an indexed activity's own places are looked at where they are, not copied: Places, then their home if it goes there)
		const std::vector<int>* Kinds = &Cand;
		int AndHome = -1;
		if (A.bGather)
		{
			for (const FGathering& G : Gatherings)
			{
				if (InHours(G.From, G.To, Hour) && (int)G.Mode == A.GatherMode)
				{
					Cand.insert(Cand.end(), G.Places.begin(), G.Places.end());
				}
			}
		}
		else if (A.bStaff)
		{
			if (const FDuty* D = DutyFor(P, A))
			{
				Cand.push_back(D->Place);
			}
		}
		else if (A.bVisit)
		{
			if (P.PlanPlace >= 0)
			{
				Cand.push_back(P.PlanPlace);
			}
		}
		else if (Indexed == Places.size())
		{
			Kinds = &A.PlaceIdx;
			if (P.Home >= 0 && (A.bK ? A.bHome : Has(A.Places, "home")))
			{
				AndHome = P.Home;
			}
		}
		else
		{
			for (int PiIdx = 0; PiIdx < (int)Places.size(); PiIdx++)
			{
				bool bKind = false;
				for (const std::string& K : A.Places)
				{
					bKind |= K == "home" ? PiIdx == P.Home : K == Places[PiIdx].Kind;
				}
				if (bKind)
				{
					Cand.push_back(PiIdx);
				}
			}
		}
		const bool bCompany = !P.Friends.empty() && !A.bGather && !A.bStaff && A.Id != "sleep";
		if (bCompany && !P.bFriendIds)
		{
			P.bFriendIds = true;
			P.FriendIds.clear();
			for (const FPerson& Q : People)
			{
				if (Q.Id != P.Id && Has(P.Friends, Q.Key))
				{
					P.FriendIds.push_back(Q.Id);
				}
			}
		}
		const int Meet = MeetNow(P, A);
		const bool bOuting = Meet != 0;
		int MeetAt = Meet == 1 ? P.OutingPlace : (Meet == 3 ? P.PlanPlace : (Meet == 4 ? P.CirclePlace : P.DatePlace));
		const float MeetHour = Meet == 1 ? P.OutingHour : (Meet == 3 ? P.PlanHour : (Meet == 4 ? P.CircleHour : P.DateHour));
		// whoever of theirs is there already (or on the way): the seat next to them, the spot beside them
		const FSlot* MeetBy = nullptr;
		if (Meet == 2 && P.DateWith >= 0)
		{
			const FPerson& Q = People[(size_t)P.DateWith];
			MeetBy = Q.Slot >= 0 && Q.Place == MeetAt && Q.Activity == P.DateAct ? &Slots[(size_t)Q.Slot] : nullptr;
		}
		else if (Meet == 3 && P.PlanWith >= 0)
		{
			// today's plan: by whoever they meet (the host's side of the table, the friend's end of the bench)
			const FPerson& Q = People[(size_t)P.PlanWith];
			MeetBy = Q.Slot >= 0 && Q.Place == MeetAt && Q.Activity == Q.PlanAct ? &Slots[(size_t)Q.Slot] : nullptr;
			if (!MeetBy && Q.Slot >= 0 && Q.Activity == Q.PlanAct && Q.Activity == P.PlanAct && Q.State != EState::Going)
			{
				// (a stroll has gone on along the front, the bench was taken: to wherever they are by now)
				MeetBy = &Slots[(size_t)Q.Slot];
				MeetAt = MeetBy->Place;
			}
		}
		else if (Meet == 4 && P.Circle >= 0 && P.Circle < (int)Circles.size())
		{
			// the circle: by whoever of it is there already
			for (const int R : Circles[(size_t)P.Circle].People)
			{
				const FPerson& Q = People[(size_t)R];
				if (R != P.Id && !MeetBy && Q.Slot >= 0 && Q.Place == MeetAt && Q.Activity == P.CircleAct && Q.State != EState::Going)
				{
					MeetBy = &Slots[(size_t)Q.Slot];
				}
			}
		}
		else if (Meet == 1 && P.Home >= 0)
		{
			for (const int R : Places[P.Home].Residents)
			{
				const FPerson& Q = People[(size_t)R];
				if (R != P.Id && !MeetBy && Q.Slot >= 0 && Q.Place == MeetAt && Q.Activity == P.OutingAct && Q.Household == P.Household)
				{
					MeetBy = &Slots[(size_t)Q.Slot];
				}
			}
		}
		// keeping an eye on their child: where the child plays
		const int MindKid = MindAct >= 0 && &A == &Activities[(size_t)MindAct] ? ChildToMind(P) : -1;
		const int MindPlace = MindKid >= 0 ? People[(size_t)MindKid].Place : -1;
		// (one day in five they feel like somewhere else than their own spots: another bench, another cafe)
		const bool bElsewhere = bDays && ((uint32_t)(P.Id * 2654435761u) ^ (uint32_t)(TodayDay * 97u + 13u) * 2246822519u) % 5u == 0u;
		// (the half hour the variety below changes with: the same for every slot, worked out once)
		const uint32_t HalfHour = (uint32_t)(Time / 1800.0);
		static const std::string ClubSeatKind = "club_seat";
		if (SlotsRound.size() != Places.size())
		{
			SlotsRound.assign(Places.size(), FSlotsRound());
		}
		const auto RoundSlots = [this](const FPlace& Pl, FSlotsRound& Rd)
		{
			// the middle of the box round the slots' Approach points, and the farthest of them from it (a centimetre over, for
			// the float sums' rounding)
			float X0 = 1e30f, Y0 = 1e30f, X1 = -1e30f, Y1 = -1e30f;
			Rd.bClubSeats = false;
			for (const int S : Pl.Slots)
			{
				const FSlot& Sl = Slots[(size_t)S];
				X0 = std::min(X0, Sl.Approach.X);
				Y0 = std::min(Y0, Sl.Approach.Y);
				X1 = std::max(X1, Sl.Approach.X);
				Y1 = std::max(Y1, Sl.Approach.Y);
				Rd.bClubSeats |= Sl.Kind == ClubSeatKind;
			}
			Rd.X = Pl.Slots.empty() ? 0.f : 0.5f * (X0 + X1);
			Rd.Y = Pl.Slots.empty() ? 0.f : 0.5f * (Y0 + Y1);
			float R = 0.f;
			for (const int S : Pl.Slots)
			{
				const V3& Ap = Slots[(size_t)S].Approach;
				R = std::max(R, std::sqrt((Ap.X - Rd.X) * (Ap.X - Rd.X) + (Ap.Y - Rd.Y) * (Ap.Y - Rd.Y)));
			}
			Rd.R = R + 0.01f;
			Rd.N = (int)Pl.Slots.size();
		};
		const size_t NumCand = Kinds->size() + (AndHome >= 0 ? 1 : 0);
		// the place nearest by its circle is weighed first, on its own (Seed): its best slot's score is one the whole look
		// below comes to as well, so whatever scores over it can't be chosen, and is passed by from the start (Cutoff). The
		// whole look then goes as ever, in its order, its own best and ties as they were
		int Seed = -1;
		if (MindKid < 0 && NumCand >= 4)
		{
			float Nearest = 1e30f;
			for (size_t CandI = 0; CandI < NumCand; CandI++)
			{
				const int PiIdx = CandI < Kinds->size() ? (*Kinds)[CandI] : AndHome;
				FSlotsRound& Rd = SlotsRound[(size_t)PiIdx];
				if (Rd.N != (int)Places[(size_t)PiIdx].Slots.size())
				{
					RoundSlots(Places[(size_t)PiIdx], Rd);
				}
				const float Near = std::sqrt((Rd.X - From.X) * (Rd.X - From.X) + (Rd.Y - From.Y) * (Rd.Y - From.Y)) - Rd.R;
				if (Rd.N > 0 && Near < Nearest)
				{
					Nearest = Near;
					Seed = PiIdx;
				}
			}
		}
		float Cutoff = 1e30f;
		for (size_t CandK = Seed >= 0 ? 0 : 1; CandK <= NumCand; CandK++)
		{
			if (Seed >= 0 && CandK == 1)
			{
				Cutoff = BestScore;
				Best = -1;
				BestScore = 1e30f;
			}
			const int PiIdx = CandK == 0 ? Seed : (CandK - 1 < Kinds->size() ? (*Kinds)[CandK - 1] : AndHome);
			const FPlace& Pl = Places[PiIdx];
			// what depends on the place alone (the weather's pull, how fond they are of it) is the same for each of its slots:
			// worked out once here, not per slot (this loop runs for thousands of slots a step through Interrupt's rescoring)
			const bool bPull = Pl.Pull >= 0 && PiIdx != P.Home && !A.bGather && !A.bStaff;
			// (the product stays in the slot's own expression below, as it was: a compiler that fuses a multiply into the
			// subtraction (arm64) then rounds exactly as before)
			const float Pull = bPull ? WeatherPull(PiIdx) : 0.f;
			float Fondness = 0.f;
			bool bFond = false;
			if (Opt.OwnSpots > 0.f && PiIdx != P.Home && !A.bGather && !A.bStaff && Pl.Kind != "club" && !bElsewhere)
			{
				uint32_t Own = ((uint32_t)PiIdx * 2246822519u) ^ ((uint32_t)P.Id * 3266489917u) ^ 0x9e3779b9u;
				Own |= 1u;
				const float Fond = Rand(Own);
				if (Fond > 0.88f)
				{
					bFond = true;
					Fondness = Opt.OwnSpots * (Fond - 0.88f) / 0.12f;
				}
			}
			// somebody they know already there (a friend on the bench, at the cafe's table): they'd rather sit with them
			// (out of doors, and at a cafe's or a restaurant's tables). Looked for when the first of the place's slots is near
			// enough to be weighed with it: till then the most it could take off stands for it in the bound below
			float Company = 0.f;
			const FSlot* FriendAt = nullptr;
			bool bCompanyHere = bCompany && !P.FriendIds.empty() && PiIdx != P.Home && (!Pl.bIndoor || Pl.Kind == "cafe" || Pl.Kind == "restaurant");
			const auto LookForCompany = [&]()
			{
				bCompanyHere = false;
				for (const int S : Pl.Slots)
				{
					for (const int U : Slots[S].Users)
					{
						if (U != P.Id && std::find(P.FriendIds.begin(), P.FriendIds.end(), U) != P.FriendIds.end())
						{
							Company = 70.f * (0.4f + P.Social);
							FriendAt = &Slots[S];
						}
					}
				}
			};
			// the most the score below can come under the walk to a slot of this place: the company, the weather's pull and
			// the fondness take off, everything else adds (their own club seat aside; a kid to mind, or a meeting here, score
			// otherwise and are always looked at). A slot whose walk less all of that is over the best so far (by a metre, for
			// the float sums' rounding) can't be chosen, and SlotFits (the costly part) isn't asked about it
			const bool bBound = MindKid < 0 && !(bOuting && PiIdx == MeetAt);
			const float OffPlace = (bPull ? std::max(0.f, Pull * Opt.PullMeters) : 0.f) + (bFond ? Fondness : 0.f);
			float Off = OffPlace + (bCompanyHere ? std::max(0.f, 70.f * (0.4f + P.Social)) : 0.f);
			// and the place as a whole: the walk to any of its slots is at least the walk to the circle round them (their
			// own club seat aside), so a place too far for its nearest slot to be chosen isn't looked at slot by slot
			if (bBound)
			{
				FSlotsRound& Rd = SlotsRound[(size_t)PiIdx];
				if (Rd.N != (int)Pl.Slots.size())
				{
					RoundSlots(Pl, Rd);
				}
				if (!Rd.bClubSeats && std::sqrt((Rd.X - From.X) * (Rd.X - From.X) + (Rd.Y - From.Y) * (Rd.Y - From.Y)) - Rd.R - Off > std::min(BestScore, Cutoff) + 1.f)
				{
					continue;
				}
			}
			for (const int S : Pl.Slots)
			{
				const FSlot& Sl = Slots[S];
				const float Walk = (Sl.Approach - From).Len2D();
				if (bBound && Walk - Off > std::min(BestScore, Cutoff) + 1.f && !(Sl.Kind == ClubSeatKind && Sl.Tag == P.ClubSeat))
				{
					continue;
				}
				if (bCompanyHere)
				{
					LookForCompany();
					Off = Company + OffPlace;
					if (bBound && Walk - Off > std::min(BestScore, Cutoff) + 1.f && !(Sl.Kind == ClubSeatKind && Sl.Tag == P.ClubSeat))
					{
						continue;
					}
				}
				if (!SlotFits(P, A, S))
				{
					continue;
				}
				float Score = Walk - Company;
				if (FriendAt)
				{
					// and of that place's seats, one by the friend (up to 15 m of walking's worth)
					Score += std::min(15.f, (Sl.Approach - FriendAt->Approach).Len2D());
				}
				if (bOuting && PiIdx == MeetAt)
				{
					// where the household goes, where the friend waits: by them if they are there
					Score = (MeetBy ? (Sl.Approach - MeetBy->Approach).Len2D() : Score) - 3000.f;
				}
				if (MindKid >= 0)
				{
					// by the child (a spot of the same place, else the nearest to them)
					// (a child still on the way out: by where they are going)
					const FPerson& Kid = People[(size_t)MindKid];
					const V3& KidAt = Kid.State == EState::Going && Kid.Slot >= 0 ? Slots[(size_t)Kid.Slot].Approach : Kid.Pos;
					Score = (Sl.Approach - KidAt).Len2D() - (PiIdx == MindPlace ? 200.f : 0.f);
				}
				if (Pl.Island != Island)
				{
					Score += 600.f;     // the cable car
				}
				if (Sl.bBack)
				{
					Score += 60.f;      // a room's places in sight first, then the hall beyond
				}
				// their usual seat in the club; others' usual seats only if they're free
				if (Sl.Kind == ClubSeatKind)
				{
					if (Sl.Tag == P.ClubSeat)
					{
						Score -= 1000.f;
					}
					else
					{
						// (theirs is not this one: all of them are others; added one by one as before, the same sums)
						for (int K = 0; K < Sl.SeatRegulars; K++)
						{
							Score += 300.f;
						}
					}
				}
				// the weather's pull: a roof in the rain, the ice-cream kiosk in the heat (weather_pull.json)
				if (bPull)
				{
					Score -= Pull * Opt.PullMeters;
				}
				// a little variety among equal spots (not by whoever they meet: up to 25 m of it outweighed the seat beside
				// them, and the chess partner sat down at the next bench)
				if (!(bOuting && PiIdx == MeetAt && MeetBy))
				{
					uint32_t H = (uint32_t)(S * 2654435761u) ^ (uint32_t)(P.Id * 40503u) ^ HalfHour;
					Score += Rand(H) * 25.f;
				}
				// and spots of their own: everybody has a few places out of the many (their bench, their cafe, their stretch of
				// the promenade) they go a little out of their way for, the same ones every day (Fondness, above)
				if (bFond)
				{
					Score -= Fondness;
				}
				if (Score < BestScore)
				{
					BestScore = Score;
					Best = S;
				}
			}
		}
		if (Best >= 0)
		{
			uint32_t R = P.Rng;
			OutMinutes = A.MinMinutes + (A.MaxMinutes - A.MinMinutes) * Rand(R);
			if (bOuting && Slots[Best].Place == MeetAt)
			{
				// they stay till the others have come and been there a while
				OutMinutes = std::max(OutMinutes, std::min(150.f, (MeetHour + 1.25f - Hour) * 60.f));
				// (a circle's longer evening: the choir rehearsing with a festival less than a week away)
				if (Meet == 4 && P.Circle >= 0 && P.Circle < (int)Circles.size())
				{
					OutMinutes += Circles[(size_t)P.Circle].NowMore;
				}
			}
		}
		return Best;
	}

	int FWorld::ChildToMind(const FPerson& P) const
	{
		if (P.bChild || P.Age < 18 || P.Home < 0 || P.Household.empty())
		{
			return -1;
		}
		int Kid = -1;
		bool bLittle = false, bLittleHome = false, bTheirsMind = false;
		for (const int R : Places[P.Home].Residents)
		{
			const FPerson& Q = People[R];
			if (R == P.Id || Q.Household != P.Household)
			{
				continue;
			}
			if (Q.Age >= 18)
			{
				bTheirsMind |= Q.Activity == MindAct && MindAct >= 0 && Q.State != EState::Idle;
				continue;
			}
			bLittle |= Q.Age < 12;
			bLittleHome |= Q.Age < 12 && Q.Place == P.Home && Q.Place >= 0;
			// (not from the other end of town: the child would be home again before they got there)
			// (at play, or on the way out to it)
			if (Kid < 0 && Q.Age < 12 && (Q.State == EState::Doing || Q.State == EState::Going) && Q.Place >= 0 && !Places[Q.Place].bIndoor && Q.Island == P.Island
				&& (Q.Activity == PlayActs[0] || Q.Activity == PlayActs[1]) && (Q.Pos - P.Pos).Len2D() < 450.f)
			{
				Kid = R;
			}
		}
		if (bTheirsMind)
		{
			// somebody of theirs is with the child already: on the way out with them, or standing by where the child plays
			// (one of theirs who stands by a neighbour's child in a yard across the way is not: the child setting out
			// from home goes with whoever else of theirs is by)
			if (Kid < 0)
			{
				return -1;
			}
			const FPerson& K = People[(size_t)Kid];
			const V3 KidAt = K.Reserved >= 0 ? Slots[(size_t)K.Reserved].Pos : K.Pos;
			for (const int R : Places[P.Home].Residents)
			{
				const FPerson& Q = People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.Age >= 18 && Q.Activity == MindAct && Q.State != EState::Idle
					&& (Q.State == EState::Going || (Q.Pos - K.Pos).Len2D() < 80.f || (Q.Pos - KidAt).Len2D() < 80.f))
				{
					return -1;
				}
			}
		}
		if (Kid >= 0 || !(P.Age >= 55 || bLittle) || bLittleHome || Places[P.Home].HouseI < 0 || KidsAtPlay.empty())
		{
			return Kid;
		}
		// nobody of theirs out at play: a neighbour's child in the yard of their house whom nobody keeps an eye on (their
		// people at work across the town) is looked after by whoever of the house is by, a grandmother, a mother of
		// little ones of her own; they go out, stand by, and go home with them
		const int House = Places[P.Home].HouseI;
		const bool bMinding = P.Activity == MindAct && P.State != EState::Idle;
		const V3 MyAt = bMinding && P.State == EState::Going && P.Reserved >= 0 ? Slots[(size_t)P.Reserved].Pos : P.Pos;
		// who of the house is free for it: at home with nothing on (no guests over, not about to go out to a plan, a date, an
		// outing, a circle), or already out of doors near the yard at something of their own; never from a visit or a plan
		// (a grandmother left her friends at the tea table to stand by a neighbour's boy, review of #300)
		bool bFreeHere = bMinding;
		if (!bFreeHere)
		{
			const bool bPlanOn = P.PlanAct >= 0 && Hour > P.PlanHour - 1.f && Hour < P.PlanHour + 2.5f;
			const bool bOnPlan = P.Activity >= 0 && (P.Activity == P.PlanAct || Activities[(size_t)P.Activity].bPlan || Activities[(size_t)P.Activity].bVisit);
			const bool bAtHome = P.Place == P.Home && P.State != EState::Going;
			const bool bOutNear = P.Place >= 0 && !Places[(size_t)P.Place].bIndoor && P.State == EState::Doing && P.Activity >= 0
				&& Activities[(size_t)P.Activity].bFree;
			bFreeHere = !bPlanOn && !bOnPlan && !AppointmentNear(P, 0.6f, false) && (bAtHome || bOutNear);
		}
		if (!bFreeHere)
		{
			return -1;
		}
		int Other = -1;
		for (const int K : KidsAtPlay)
		{
			const FPerson& Q = People[(size_t)K];
			// (from out of doors only a child near enough to see: across the yard, not from the far end of the street)
			if (Q.Home < 0 || Places[(size_t)Q.Home].HouseI != House || Q.Island != P.Island || (Q.Pos - P.Pos).Len2D() > (bMinding || P.Place == P.Home ? 300.f : 60.f)
				|| (Q.Activity != PlayActs[0] && Q.Activity != PlayActs[1]) || Q.Household == P.Household)
			{
				continue;
			}
			// (one who already stands by them, or is on the way to them, stays while the child plays and none of theirs has
			// come: another neighbour coming up doesn't send both off; whoever isn't by yet goes only to a child nobody minds
			// and nobody of the house is already on the way to)
			const bool bMine = bMinding && (Q.Pos - MyAt).Len2D() < 40.f;
			if (bMine)
			{
				if (!Minded(Q, 0.f, P.Id))
				{
					return K;       // the child they stand by comes first: not one across the yard they'd stare at from here
				}
				continue;
			}
			if (Other >= 0 || Minded(Q, 40.f, P.Id))
			{
				continue;
			}
			bool bComing = false;
			for (const int R : MindersNow)
			{
				const FPerson& M = People[(size_t)R];
				bComing |= R != P.Id && M.State == EState::Going && M.Activity == MindAct && M.Reserved >= 0 && M.Home >= 0
					&& Places[(size_t)M.Home].HouseI == House && (Slots[(size_t)M.Reserved].Pos - Q.Pos).Len2D() < 40.f;
			}
			Other = bComing ? -1 : K;
		}
		return Other;
	}

	bool FWorld::Minded(const FPerson& Kid, float Within, int Except) const
	{
		if (Kid.Home < 0 || MindAct < 0)
		{
			return false;
		}
		for (const int R : Places[(size_t)Kid.Home].Residents)
		{
			const FPerson& Q = People[(size_t)R];
			if (R != Except && Q.Age >= 18 && Q.Household == Kid.Household && Q.Activity == MindAct && Q.State != EState::Idle
				&& (Q.Pos - Kid.Pos).Len2D() < 80.f)
			{
				return true;
			}
		}
		const int House = Places[(size_t)Kid.Home].HouseI;
		for (const int R : MindersNow)
		{
			const FPerson& Q = People[(size_t)R];
			if (Within > 0.f && R != Except && Q.Activity == MindAct && Q.State == EState::Doing && Q.Home >= 0 && House >= 0
				&& Places[(size_t)Q.Home].HouseI == House && (Q.Pos - Kid.Pos).Len2D() < Within)
			{
				return true;
			}
		}
		return false;
	}

	void FWorld::RefreshMinding()
	{
		MindersNow.clear();
		KidsAtPlay.clear();
		if (MindAct < 0)
		{
			return;
		}
		for (const FPerson& P : People)
		{
			if (P.Activity == MindAct && P.State != EState::Idle)
			{
				MindersNow.push_back(P.Id);
			}
			else if (P.Age < 12 && P.Home >= 0 && (P.Activity == PlayActs[0] || P.Activity == PlayActs[1]) && (P.State == EState::Doing || P.State == EState::Going)
				&& P.Place >= 0)
			{
				if (Places[(size_t)P.Place].bYard)
				{
					KidsAtPlay.push_back(P.Id);
				}
			}
		}
	}

	float FWorld::Score(const FPerson& P, const FActivity& A, int& OutSlot, int* OutLack, bool bWant) const
	{
		OutSlot = -1;
		const bool bMind = MindAct >= 0 && &A == &Activities[(size_t)MindAct];
		if (bMind && ChildToMind(P) < 0)
		{
			return -1e9f;
		}
		// (on the weekend an activity may have hours of its own: the rink from late morning)
		const bool bWeekendHours = A.WkFrom >= 0.f && Weekday >= 5;
		// (a habit's hours out of doors by their own clock: larks on the bench before eight, owls on it after nine)
		const float OwnClock = A.bSoftHours ? P.HourShift : 0.f;
		if (!A.bFree || !ConditionOk(A) || P.Age < A.MinAge || P.Age > A.MaxAge
			|| !(bWeekendHours ? InHours(A.WkFrom + OwnClock, A.WkTo + OwnClock, Hour) : InHours(A.From + OwnClock, A.To + OwnClock, Hour)) || !IsRegular(P, A))
		{
			return -1e9f;
		}
		// a dip once a morning: not again within three hours of the last
		if (A.DipMax > 0.f && P.PrevActivity >= 0 && &Activities[(size_t)P.PrevActivity] == &A && Time - P.PrevActivityEnd < 3.0 * HourS)
		{
			return -1e9f;
		}
		// a snack, a drink, a purchase (a few minutes at a machine or a stall): not again straight after it. Late at the club
		// the snack machine was the best of what was still open, and they had a snack a dozen times an hour till bed
		if (A.MaxMinutes <= 12.f && P.PrevActivity >= 0 && &Activities[(size_t)P.PrevActivity] == &A && Time - P.PrevActivityEnd < 0.75 * HourS)
		{
			return -1e9f;
		}
		if ((A.bDaylight && !bSunUp) || !((A.Days >> Weekday) & 1))
		{
			return -1e9f;
		}
		// the days: a plan's activity only as today's plan and in its hour, a day's errand only on its day, once
		const int Meet = MeetNow(P, A);
		if (!bDays && (A.bPlan || A.TodayMask || A.bOnce || A.bOwnDayOnly))
		{
			return -1e9f;
		}
		if ((A.bPlan && Meet != 3) || (A.TodayMask && !(P.Today & A.TodayMask)) || (A.OnceBit >= 0 && ((P.OnceDone >> A.OnceBit) & 1u))
			|| (A.bOwnDayOnly && OwnDayOf(P, A) != Weekday))
		{
			return -1e9f;
		}
		// the pursuits: a circle's meeting only as theirs and in its hour; a thing's errand not with their fill of it,
		// nor for itself when it is only a step on the way; what goes back only when due; and what needs a thing only
		// with it (OutLack: the caller hears which, and weighs going for it first)
		if (OutLack)
		{
			*OutLack = -1;
		}
		// (a gathering's chat: only as one, FWorld::Socials; the swans: only with a child of theirs to take, and the grain for
		// them bought beforehand by whoever has a child of that age at all: then kept for the next time the child is by)
		if ((A.bCircle && Meet != 4) || A.bHuddle
			|| (A.bCompanyKids && bPursuits && !KidAlong(P, A, A.NeedsThing >= 0 && !P.Things[A.NeedsThing])))
		{
			return -1e9f;
		}
		// (together: the household's evening at the fair, friends met there, a child's ride only with theirs by)
		float Together = 0.f;
		if (bPursuits)
		{
			if (A.bFamily || A.bKidsWith || A.bFriends)
			{
				Together = TogetherScore(P, A);
				if (Together < -1e8f)
				{
					return -1e9f;
				}
			}
			if ((A.bForWant && !bWant) || (A.bGet && A.GivesThing >= 0 && P.Things[A.GivesThing] >= Things[(size_t)A.GivesThing].Max && A.UsesThing != A.GivesThing)
				|| (A.bDue && !ThingDue(P, A.UsesThing)))
			{
				return -1e9f;
			}
			if (A.NeedsThing >= 0 && !P.Things[A.NeedsThing])
			{
				if (!OutLack)
				{
					return -1e9f;
				}
				*OutLack = A.NeedsThing;
			}
		}
		else if (A.bForWant || A.bDue || A.bGet || A.bFamily || A.bFriends)
		{
			return -1e9f;
		}
		if (A.OnceBit >= 0 && !Meet)
		{
			// a once-a-day errand (the pension, the market, the books back) waits while their date, the household's outing
			// or today's plan is due: done later in the day
			const auto Due = [this](int MeetAct, int OnDay, float AtH) { return MeetAct >= 0 && (OnDay < 0 || OnDay == Weekday) && Hour > AtH - 0.5f && Hour < AtH + 1.25f; };
			if (Due(P.DateAct, P.DateDay, P.DateHour) || Due(P.OutingAct, P.OutingDay, P.OutingHour) || Due(P.PlanAct, -1, P.PlanHour)
				|| (bPursuits && ((P.CircleDays >> Weekday) & 1) && Due(P.CircleAct, -1, P.CircleHour)))
			{
				return -1e9f;
			}
		}
		// (the curious stay on a little after the sun is down or up, the others go at once: not all on the same minute)
		if (A.bSunset && !(Hour > Sunset - 0.45f && Hour < Sunset + 0.08f + 0.3f * P.Curiosity))
		{
			return -1e9f;
		}
		if (A.bSunrise && !(Hour > Sunrise - 0.6f && Hour < Sunrise + 0.12f + 0.36f * P.Curiosity))
		{
			return -1e9f;
		}
		// what is done only aboard the motor ship (every place of its kinds is on island 4 or beyond) is nobody else's: the
		// town does not weigh it at all
		if (A.FarIsland >= 4 && P.Island != A.FarIsland)
		{
			return -1e9f;
		}
		float Minutes = 0.f;
		const int S = PickSlot(P, A, Minutes);
		if (S < 0)
		{
			return -1e9f;
		}
		// and nobody chooses across the sea: the ship's people nothing ashore, the town's nothing aboard (no way there)
		if ((P.Island >= 4 || Places[(size_t)Slots[(size_t)S].Place].Island >= 4) && Places[(size_t)Slots[(size_t)S].Place].Island != P.Island)
		{
			return -1e9f;
		}
		// a shelter (waiting out the weather under a roof) only where the weather pulls now
		if (A.bShelter && WeatherPull(Slots[(size_t)S].Place) < 0.3f)
		{
			return -1e9f;
		}
		// served at a counter (a queue's spot) and gone: not straight back into the line for the same errand within half an
		// hour (each turn at the front is a minute or two: in again and again, a dozen starts an hour; peoplesim week)
		if (Slots[(size_t)S].Queue >= 0 && P.PrevActivity >= 0 && &Activities[(size_t)P.PrevActivity] == &A && Time - P.PrevActivityEnd < 0.5 * HourS)
		{
			return -1e9f;
		}
		// nor one short errand after another at the same counter or stall (postcards, then the shop's line at the same kiosk,
		// then postcards again: a dozen turns an hour). P.Place, P.Slot: where they were last (kept till the next choice)
		if ((A.MaxMinutes <= 12.f || Slots[(size_t)S].Queue >= 0) && P.PrevActivity >= 0 && P.Place == Slots[(size_t)S].Place
			&& Time - P.PrevActivityEnd < 0.75 * HourS
			&& (Activities[(size_t)P.PrevActivity].MaxMinutes <= 12.f || (P.Slot >= 0 && Slots[(size_t)P.Slot].Queue >= 0)))
		{
			return -1e9f;
		}
		OutSlot = S;
		// time left before bed or the day's next duty: free time ends 20 minutes before it
		const float Left = FreeHoursLeft(P);
		const V3 From = Where(P);
		const FSlot& Sl = Slots[S];
		const float TravelH = WaySeconds(P, From, P.Island, S, Time) / HourS;
		const bool bHome = Sl.Place == P.Home;
		if (!bHome && Left - TravelH * 2.f - 0.33f < A.MinMinutes / 60.f)
		{
			return -1e9f;
		}
		// (nor sat down to a meal at home five minutes before the one at work or in the sanatorium's dining room: to be up
		// again at once; a rest at home, the end of the day's choices, is always there)
		if (bHome && A.Pose == EPose::Eat && Left * 60.f < A.MinMinutes * 0.6f)
		{
			return -1e9f;
		}
		// a session that starts at its hour (the Rassvet's film, a short window to begin in): not set out for when the way
		// there (the train off the island, its wait) would bring them in long after it began, to sit a whole film more
		{
			const bool bWkWin = A.WkFrom >= 0.f && Weekday >= 5;
			const float WinFrom = bWkWin ? A.WkFrom : A.From, WinTo = bWkWin ? A.WkTo : A.To;
			if (WinTo > WinFrom && WinTo - WinFrom < 1.f && Hour + TravelH > WinTo + 0.4f)
			{
				return -1e9f;
			}
		}
		// how much of each need it would meet over the time they'd spend on it; a need counts more the more urgent it is
		const float DurH = (A.MinMinutes + A.MaxMinutes) * 0.5f / 60.f;
		float Gain = 0.f;
		for (int N = 0; N < NumNeeds; N++)
		{
			const float Met = std::min(P.N[N], A.Need[N] * DurH);
			Gain += Met * (0.5f + P.N[N]) * 2.f - A.Cost[N] * DurH * 0.3f;
		}
		const float T = A.Trait.empty() ? 0.5f : Trait(P, A.Trait);
		float Score = A.Base + Gain * (0.6f + 0.8f * T) + A.DayMore[(Weekday % 7 + 7) % 7];
		for (const auto& L : P.Likes)
		{
			if (L.first == A.Id)
			{
				Score += L.second;
			}
		}
		// their ritual: the same thing at the same hour every day (crumbs for the birds at nine, the paper at four)
		if (P.RitualAct >= 0 && &A == &Activities[(size_t)P.RitualAct]
			&& !(bDays && ((uint32_t)(P.Id * 40503u) ^ (uint32_t)(TodayDay * 2654435761u)) % 6u == 0u))
		{
			float Off = std::fabs(Hour - P.RitualHour);
			Off = std::min(Off, 24.f - Off);
			if (Off < 0.75f)
			{
				Score += P.RitualMore * (1.f - Off / 0.75f * 0.5f);
			}
		}
		// the household's weekend outing: everybody of the flat is drawn to it together
		if (Meet)
		{
			Score += Meet == 3 ? 1.1f : (Meet == 4 ? 1.3f : 0.9f);
		}
		// the pursuits: the thing in hand that goes with it (a library book: a bench to read it on), and what they set
		// out to do when they went for what it needs
		if (bPursuits)
		{
			if (A.WithThing >= 0 && P.Things[A.WithThing])
			{
				Score += A.WithMore;
			}
			if (P.IntentAct >= 0 && &A == &Activities[(size_t)P.IntentAct] && Time < P.IntentUntil)
			{
				Score += 0.7f;
			}
			Score += Together;
		}
		// the days: their own weekday for it (the library on Thursdays), what today is for them (paid: the cafe; a cold:
		// nowhere but home and the clinic), and what they feel like today
		if (bDays)
		{
			if (A.OwnDay != 0.f && OwnDayOf(P, A) == Weekday)
			{
				Score += A.OwnDay;
			}
			for (int B = 0; P.Today && B < NumTodayBits; B++)
			{
				if (P.Today & (1 << B))
				{
					Score += A.TodayMore[B];
				}
			}
			if ((P.Today & TodayCold) && !bHome && A.TodayMore[0] <= 0.f)
			{
				return -1e9f;       // a cold: indoors at home (and the clinic on a weekday morning)
			}
			if (!Meet && !bMind)
			{
				Score += DayMood(P, A) * 0.3f;
			}
		}
		// their child is out at play: one of the grown-ups goes to stand by (the activity's own base keeps it from being
		// chosen for itself)
		if (bMind)
		{
			Score += 3.2f;
		}
		Score -= TravelH * Opt.WalkCostPerHour;
		// an activity of the wind (a kite): out of its range nobody thinks of it, in the middle of it it calls (wherever it
		// is had: the pier is a roofed place of the map's, and a delta kite went up off it in a wind that tore the others')
		if (A.WindMin >= 0.f || A.WindMax < 99.f)
		{
			if (Wind < A.WindMin || Wind > A.WindMax)
			{
				return -1e9f;
			}
			const float Mid = 0.5f * (A.WindMin + A.WindMax), Half = std::max(0.5f, 0.5f * (A.WindMax - A.WindMin));
			Score += 0.35f * (1.f - std::fabs(Wind - Mid) / Half);
		}
		// the weather: nobody chooses to be out in the rain (those who love the open air mind it less), the frost empties
		// the benches and the lookouts, a warm day draws to the water
		if (!Roofed(Sl.Place) && !A.bAway && !A.bGather)
		{
			// an activity of the season (the allotment's beds, a paper on a bench): not in the frost, not in the heat
			if (TempC < A.TempMin || TempC > A.TempMax)
			{
				return -1e9f;
			}
			if (bRain && !A.bRainOk)
			{
				// (an umbrella in the bag: a drizzle is no reason to give up a walk)
				const float Brolly = P.bUmbrella && Rain < 0.5f && (A.bWander || A.Pose == EPose::Stand || A.Pose == EPose::Look) ? 0.45f : 1.f;
				Score -= (0.9f + 0.8f * Rain) * (1.f - 0.35f * P.NatureLove) * Brolly;
			}
			// (sitting or standing about out of doors in the frost: a cold bench at -9 C held a third of the street, peoplesim
			// watch 2027-01-20; the cafes, the club, the reading room and home are where the winter sits. On the move a brisk
			// walk stays, less of it the harder the frost)
			if (TempC < 2.f && (IsSeated(A.Pose) || A.Pose == EPose::Look))
			{
				Score -= std::min(1.6f, (2.f - TempC) * 0.12f);
			}
			else if (TempC < 2.f && A.bTalk && (A.Pose == EPose::Stand || A.Pose == EPose::Talk))
			{
				// (a word on the corner, short in the frost: not half an hour on the pavement at -13 C)
				Score -= std::min(0.9f, (2.f - TempC) * 0.07f);
			}
			else if (TempC < -2.f && A.bWander && A.Pace <= 1.f)
			{
				Score -= std::min(0.7f, (-2.f - TempC) * 0.05f);
			}
			if (TempC > 20.f && bSunUp && !bRain)
			{
				const std::string& K = Places[Sl.Place].Kind;
				if (K == "beach" || K == "pier" || K == "promenade" || K == "fountain")
				{
					Score += 0.15f;
				}
			}
		}
		// and what it draws them to: the cafes, the library and the clubs fill in the rain, the ice-cream kiosk in the heat
		if (!A.bAway && !A.bGather && !bHome)
		{
			Score += WeatherPull(Sl.Place);
		}
		// a fine evening: the town comes out to walk the sea front (the warmer, the more of them; nobody in the rain)
		if (Hour >= 18.f && Hour < 21.5f && !bRain && TempC > 12.f && !A.bAway && !A.bGather && !Roofed(Sl.Place)
			&& (A.bWander || A.Pose == EPose::Look))
		{
			const std::string& K = Places[Sl.Place].Kind;
			if (K == "promenade" || K == "pier" || K == "fountain" || K == "square")
			{
				Score += 0.15f + 0.25f * std::min(1.f, (TempC - 12.f) / 10.f);
			}
		}
		// a holiday on: the town comes out (the sociable ones most; children and the old a little less late at night)
		if (A.bGather)
		{
			if (const FGathering* G = GatheringAt(Sl.Place))
			{
				const float Late = (Hour > 22.f || Hour < 5.f) && (P.bChild || P.Age > 70) ? 0.4f : 1.f;
				Score += G->Pull * (0.45f + 0.9f * P.Social) * Late;
			}
		}
		// friends there: company draws people (and the club's regulars)
		if (A.bTalk || Places[Sl.Place].Kind == "club")
		{
			int Friends = 0;
			for (const FPerson& Q : People)
			{
				if (Q.Id != P.Id && Q.Place == Sl.Place && Q.State != EState::Away && Has(P.Friends, Q.Key))
				{
					Friends++;
				}
			}
			Score += std::min(Friends, 3) * 0.08f * (0.5f + P.Social);
		}
		// done lately: they want a change (a gathering's, an appointment's, a duty's call aside)
		if (!bHome && !Meet && !bMind && !A.bGather)
		{
			Score -= SoonAgain(P, (int)(&A - Activities.data()), Sl.Place);
		}
		uint32_t R = P.Rng;
		for (const char Ch : A.Id)
		{
			R = R * 31u + (uint8_t)Ch;
		}
		R |= 1u;
		Score += (Rand(R) - 0.5f) * 2.f * Opt.Jitter;
		return Score;
	}

	V3 FWorld::Where(const FPerson& P) const
	{
		if (P.State == EState::Going || P.State == EState::Riding || P.State == EState::Waiting)
		{
			return P.Pos;
		}
		if (P.Slot >= 0 && Places[Slots[P.Slot].Place].bIndoor)
		{
			return Places[Slots[P.Slot].Place].Portal;    // indoors: counts from its door
		}
		return P.Pos;
	}

	float FWorld::YawAt(const FPerson& P, int Slot, EPose Pose) const
	{
		// lying on a sofa: along it, head to the sofa's left end (a bed's yaw is already head to foot)
		const FSlot& Sl = Slots[Slot];
		// (on their feet: their own spot's few degrees, StandTurnOf; a seat's, a bed's facing is the thing's)
		return Pose == EPose::Sleep && Sl.Kind != "bed" ? Sl.Yaw + 90.f : Sl.Yaw + StandTurnOf(P, Slot);
	}

	V3 FWorld::SpotOf(const FPerson& P, int Slot) const
	{
		// a double bed: each sleeper their own half
		const FSlot& Sl = Slots[Slot];
		if (Sl.Spots.size() > 1)
		{
			const auto It = std::find(Sl.Users.begin(), Sl.Users.end(), P.Id);
			const size_t I = It == Sl.Users.end() ? 0 : (size_t)(It - Sl.Users.begin());
			return Sl.Spots[std::min(I, Sl.Spots.size() - 1)];
		}
		// a bench for two given as one point (town_places.json "capacity": 2): each sits to one side of it, 0.36 m along
		// the bench (they were both drawn on the very spot; the chess board goes between them). The side not taken by
		// whoever sits there already, otherwise by the order they came.
		if (Sl.Capacity == 2 && Sl.Kind == "bench" && Sl.Height > 0.f)
		{
			const float A = Sl.Yaw / 57.29578f;
			const V3 Along(-std::sin(A) * 0.36f, std::cos(A) * 0.36f, 0.f);
			float Side = 0.f;
			for (const int U : Sl.Users)
			{
				if (U != P.Id && U >= 0 && U < (int)People.size() && People[(size_t)U].Slot == Slot
					&& (People[(size_t)U].State == EState::Doing || People[(size_t)U].State == EState::Settling))
				{
					Side = (People[(size_t)U].Pos - Sl.Pos).Dot(Along) > 0.f ? -1.f : 1.f;
				}
			}
			if (Side == 0.f)
			{
				const auto It = std::find(Sl.Users.begin(), Sl.Users.end(), P.Id);
				Side = It == Sl.Users.begin() ? -1.f : 1.f;
			}
			return Sl.Pos + Along * Side;
		}
		return P.StandI > 0 && P.Reserved == Slot && P.StandI <= (int)Sl.Stands.size() ? Sl.Stands[(size_t)P.StandI - 1] : Sl.Pos;
	}

	V3 FWorld::StandAt(const FPerson& P, int Slot) const
	{
		const FSlot& Sl = Slots[(size_t)Slot];
		if (Sl.Capacity == 2 && Sl.Kind == "bench" && Sl.Height > 0.f && P.Reserved == Slot && P.StandI >= 0)
		{
			// (a bench for two, stood by: each before their own half of it, as they'd sit)
			const float A = Sl.Yaw / 57.29578f;
			const V3 Along(-std::sin(A) * 0.36f, std::cos(A) * 0.36f, 0.f);
			return Sl.Approach + Along * (P.StandI == 1 ? 1.f : -1.f);
		}
		return P.StandI > 0 && P.Reserved == Slot && P.StandI <= (int)Sl.Stands.size() ? Sl.Stands[(size_t)P.StandI - 1] : Sl.Approach;
	}

	void FWorld::EndAtStand(const FPerson& P, int Slot, std::vector<FPerson::FWay>& Path) const
	{
		if (Slot < 0 || P.StandI < 0 || P.Reserved != Slot || Path.empty() || !Same(Path.back().P, Slots[(size_t)Slot].Approach))
		{
			return;
		}
		const V3 At = StandAt(P, Slot);
		Path.back().P = At;
		// (into a group from behind it, not through it: a way that would cross another of the slot's spots on its last
		// stretch comes to theirs from a step behind it, docs/people_spacing.md 4)
		const FSlot& Sl = Slots[(size_t)Slot];
		if (Sl.Stands.empty() || Path.back().Kind != 0 || Path.back().Bike || (bHasGround && OffWalkGrid(At)))
		{
			return;
		}
		const V3 From = Path.size() >= 2 ? Path[Path.size() - 2].P : P.Pos;
		auto Crosses = [&](const V3& A, const V3& B)
		{
			const V3 AB = (B - A).Flat();
			const float L2 = AB.X * AB.X + AB.Y * AB.Y;
			for (int K = 0; K <= (int)Sl.Stands.size(); K++)
			{
				const V3 O = K ? Sl.Stands[(size_t)K - 1] : Sl.Pos;
				if (K == P.StandI || (O - At).Len2D() < 0.05f)
				{
					continue;
				}
				const V3 AO = (O - A).Flat();
				const float T = L2 > 1e-4f ? std::max(0.f, std::min(1.f, (AO.X * AB.X + AO.Y * AB.Y) / L2)) : 0.f;
				if ((A + AB * T - O).Len2D() < 0.5f)
				{
					return true;
				}
			}
			return false;
		};
		if ((From - At).Len2D() < 1.2f || !Crosses(From, At))
		{
			return;
		}
		const float Face = (Sl.Yaw + StandTurnOf(P, Slot)) / 57.29578f;
		const V3 Behind = At - V3(std::cos(Face), std::sin(Face), 0.f) * 0.9f;
		if ((bHasGround && !Ground.Walkable(Behind.X, Behind.Y)) || Crosses(Behind, At) || Crosses(From, Behind))
		{
			return;
		}
		FPerson::FWay W = Path.back();
		W.P = V3(Behind.X, Behind.Y, At.Z);
		W.BikeAct = EBikeAct::None;
		Path.insert(Path.end() - 1, W);
	}

	void FWorld::Reserve(FPerson& P, int Slot)
	{
		Unreserve(P);
		if (Slot >= 0)
		{
			FSlot& Sl = Slots[Slot];
			// their own spot of it (LayStands): the first not held by another of its users, kept till they let it go
			if (!Sl.Stands.empty())
			{
				uint32_t Held = 0;
				for (const int U : Sl.Users)
				{
					const FPerson& Q = People[(size_t)U];
					if (Q.Reserved == Slot && Q.StandI >= 0 && Q.StandI < 32)
					{
						Held |= 1u << Q.StandI;
					}
				}
				int16_t Mine = 0;
				while (Mine <= (int16_t)Sl.Stands.size() && (Held >> Mine) & 1u)
				{
					Mine++;
				}
				// with one of theirs here (the household, the one they walk with or came to meet): the free spot nearest
				// theirs, so a family stands together, not across the group from each other
				const FPerson* Theirs = nullptr;
				for (const int U : Sl.Users)
				{
					const FPerson& Q = People[(size_t)U];
					if (Q.Reserved == Slot && Q.StandI >= 0 && Q.StandI <= (int)Sl.Stands.size()
						&& ((!P.Household.empty() && Q.Household == P.Household) || Q.Id == P.WalkWith || Q.WalkWith == P.Id
							|| Q.Id == P.DateWith || Q.Id == P.PlanWith || Q.Id == P.CompanyCall))
					{
						Theirs = &Q;
						break;
					}
				}
				if (Theirs && Mine <= (int16_t)Sl.Stands.size())
				{
					auto SpotK = [&](int K) { return K ? Sl.Stands[(size_t)K - 1] : Sl.Pos; };
					const V3 Them = SpotK(Theirs->StandI);
					float Best = 1e9f;
					for (int K = 0; K <= (int)Sl.Stands.size() && K < 32; K++)
					{
						const float D = (SpotK(K) - Them).Len2D();
						if (!((Held >> K) & 1u) && D < Best)
						{
							Best = D;
							Mine = (int16_t)K;
						}
					}
				}
				// (more than it has spots: one of them twice, only when somebody put them there over its capacity)
				P.StandI = Mine <= (int16_t)Sl.Stands.size() ? Mine : (int16_t)(Sl.Users.size() % (Sl.Stands.size() + 1));
			}
			else if (Sl.Capacity == 2 && Sl.Kind == "bench" && Sl.Height > 0.f)
			{
				// (a bench for two: the half the other has not)
				P.StandI = 0;
				for (const int U : Sl.Users)
				{
					P.StandI = People[(size_t)U].Reserved == Slot && People[(size_t)U].StandI == 0 ? 1 : P.StandI;
				}
			}
			else
			{
				P.StandI = 0;
			}
			Sl.Users.push_back(P.Id);
			P.Reserved = Slot;
			for (const int L : Sl.SameSeat)
			{
				Slots[(size_t)L].Blocked++;
			}
		}
	}

	void FWorld::Unreserve(FPerson& P)
	{
		// one slot at a time (Reserve): only that one to let go of (a slot's users cleared meanwhile: nothing there)
		if (P.Reserved >= 0 && P.Reserved < (int)Slots.size())
		{
			std::vector<int>& U = Slots[P.Reserved].Users;
			const size_t Was = U.size();
			U.erase(std::remove(U.begin(), U.end(), P.Id), U.end());
			if (U.size() != Was)
			{
				for (const int L : Slots[P.Reserved].SameSeat)
				{
					Slots[(size_t)L].Blocked = std::max(0, Slots[(size_t)L].Blocked - 1);
				}
			}
		}
		P.Reserved = -1;
		P.StandI = -1;
	}

	/** The outdoor way to a slot's approach; to a bench from a step out in front of it, so that the last of the way runs
	 *  square to the seat and nobody comes along the bench through its end. */
	void FWorld::WayToSlot(const V3& From, const FSlot& To, std::vector<FPerson::FWay>& Out) const
	{
		if (To.bFrontApproach && (From - To.Approach).Len2D() > 1.5f)
		{
			V3 Front = To.Pos + (To.Approach - To.Pos) * 3.f;
			Front.Z = To.Approach.Z;
			const size_t First = Out.size();
			OutdoorWay(From, Front, Out);
			// coming from behind the bench the way would run through it: round its end, on the side they come from
			const V3 Prev = Out.size() >= First + 2 ? Out[Out.size() - 2].P : From;
			const V3 Dir = (To.Approach - To.Pos) * (1.f / 0.3f);
			const V3 Rel = Prev - To.Pos;
			if (Rel.X * Dir.X + Rel.Y * Dir.Y < 0.3f)
			{
				const float Lat = -Rel.X * Dir.Y + Rel.Y * Dir.X >= 0.f ? 1.7f : -1.7f;
				FPerson::FWay Side;
				Side.P = To.Approach + V3(-Dir.Y * Lat, Dir.X * Lat, 0.f);
				// (before the step out in front; a way that added no point has no end to go before)
				if (Out.size() > First)
				{
					Out.insert(Out.end() - 1, Side);
				}
				else
				{
					Out.push_back(Side);
				}
			}
			FPerson::FWay Last;
			Last.P = To.Approach;
			Out.push_back(Last);
			return;
		}
		OutdoorWay(From, To.Approach, Out);
	}

	void FWorld::OutdoorWay(const V3& From, const V3& To, std::vector<FPerson::FWay>& Out) const
	{
		// off the walk grid (the sea island): straight, over its own ground
		for (const FPatch& Pa : Patches)
		{
			if (Pa.Has(From.X, From.Y) || Pa.Has(To.X, To.Y))
			{
				const float L = (To - From).Len2D();
				const int N = std::max(1, (int)std::ceil(L / 4.f));
				for (int K = 1; K <= N; K++)
				{
					FPerson::FWay W;
					W.P = From + (To - From) * ((float)K / N);
					W.P.Z = K == N ? To.Z : GroundAt(W.P);
					Out.push_back(W);
				}
				return;
			}
		}
		if (Town.Inside(From) && Town.Inside(To))
		{
			TownWay(From, To, Out);
			return;
		}
		// aboard the motor ship at both ends (far off the walk grid): straight. The grid's search would clamp both ends
		// to its edge and send them along the map's border and back.
		if (OffWalkGrid(From) && OffWalkGrid(To))
		{
			FPerson::FWay W;
			W.P = To;
			Out.push_back(W);
			return;
		}
		std::vector<V3> Pts;
		if (!bHasGround || !Ground.FindPath(From, To, LyudAnimals::EKind::Dog, Pts))
		{
			Pts.assign(1, To);
		}
		for (const V3& P : Pts)
		{
			FPerson::FWay W;
			W.P = V3(P.X, P.Y, bHasGround ? Ground.GroundZ(P.X, P.Y) : P.Z);
			W.Kind = 0;
			Out.push_back(W);
		}
		Out.back().P = To;
	}

	bool FWorld::Route(const FPerson& P, const V3& From, int FromSlot, int ToSlot, std::vector<FPerson::FWay>& Out) const
	{
		Out.clear();
		const FSlot& To = Slots[ToSlot];
		const FPlace& ToPl = Places[To.Place];
		const FSlot* Fr = FromSlot >= 0 ? &Slots[FromSlot] : nullptr;
		const bool bFromInside = Fr && Places[Fr->Place].bIndoor && !Fr->Inside.empty();
		auto Push = [&](const V3& Pt, uint8_t Kind)
		{
			FPerson::FWay W;
			W.P = Pt;
			W.Kind = Kind;
			Out.push_back(W);
		};
		// within one indoor place: back to where the two ways part, then on. Aboard the motor ship (island 4 and beyond)
		// every place of the one hull is walked like that: all their ways in start at the same point (the gangway)
		const bool bOneHull = bFromInside && Fr->Place != To.Place && ToPl.bIndoor && !To.Inside.empty() && ToPl.Island >= 4
			&& Places[Fr->Place].Island == ToPl.Island && !ToPl.Building.empty() && Places[Fr->Place].Building == ToPl.Building
			&& Same(Fr->Inside.front(), To.Inside.front());
		if (bFromInside && (Fr->Place == To.Place || bOneHull))
		{
			size_t Common = 0;
			while (Common < Fr->Inside.size() && Common < To.Inside.size() && Same(Fr->Inside[Common], To.Inside[Common]))
			{
				Common++;
			}
			for (int I = (int)Fr->Inside.size() - 2; I >= (int)Common - 1 && I >= 0; I--)
			{
				Push(Fr->Inside[I], 1);
			}
			for (size_t I = Common; I < To.Inside.size(); I++)
			{
				Push(To.Inside[I], 1);
			}
			if (Out.empty())
			{
				Push(To.Approach, 1);
			}
			return true;
		}
		// on a place's own ground off the walk grid (the rink's ice, the ice hole's water): on to another slot of it straight
		const bool bOffGrid = !bFromInside && P.OffGrid >= 0 && P.OffGrid < (int)Places.size();
		if (bOffGrid && P.OffGrid == To.Place && !ToPl.bIndoor)
		{
			Push(To.Approach, 4);
			return true;
		}
		V3 Out0 = From;
		int FromIsland = P.Island;
		if (bFromInside)
		{
			for (int I = (int)Fr->Inside.size() - 2; I >= 0; I--)
			{
				Push(Fr->Inside[I], 1);
			}
			Out0 = Places[Fr->Place].Portal;
			FromIsland = Places[Fr->Place].Island;
		}
		else if (bOffGrid)
		{
			// off it by the nearest of its slots' ways on, walked back (to the slot on the ice, then out over the kerb)
			const FPlace& Og = Places[(size_t)P.OffGrid];
			const FSlot* Ex = nullptr;
			float ExD = 1e30f;
			for (const int S : Og.Slots)
			{
				const float D = (Slots[(size_t)S].Pos - From).Len2D();
				if (!Slots[(size_t)S].Reach.empty() && D < ExD)
				{
					ExD = D;
					Ex = &Slots[(size_t)S];
				}
			}
			if (Ex)
			{
				for (int I = (int)Ex->Reach.size() - 1; I >= 0; I--)
				{
					Push(Ex->Reach[(size_t)I], 4);
				}
				Out0 = Ex->Reach.front();
				FromIsland = Og.Island;
			}
		}
		// a slot off the walk grid: to the start of its way on (the kerb, the deck), then along it
		const V3 Goal = ToPl.bIndoor ? ToPl.Portal : (To.Reach.empty() ? To.Approach : To.Reach.front());
		const int ToIsland = ToPl.Island;
		if (ToIsland < 0)
		{
			return false;
		}
		std::vector<FHop> H;
		if (FromIsland >= 0 && !Hops(FromIsland, ToIsland, H))
		{
			return false;
		}
		V3 Cur = Out0;
		for (const FHop& Hop : H)
		{
			const FPlace& A = Places[Hop.A];
			const FPlace& B = Places[Hop.B];
			if (Hop.Kind == 5)
			{
				// the trail: to its near end, then along its way in 3D to the far end
				const std::vector<V3>& Way = A.RailWay;
				const bool bUp = Hop.To == A.TrailTo;
				OutdoorWay(Cur, bUp ? Way.front() : Way.back(), Out);
				for (size_t I = 1; I < Way.size(); I++)
				{
					Push(Way[bUp ? I : Way.size() - 1 - I], 4);
				}
				Out.back().ToIsland = (int8_t)Hop.To;      // the trail's far end: on the other island from here on
				Cur = bUp ? Way.back() : Way.front();
				continue;
			}
			OutdoorWay(Cur, A.Portal, Out);
			if (Hop.Kind == 2)
			{
				// the cable car from this station to the other
				Out.back().Kind = 2;
				Out.back().Ride = Opt.RideSeconds;
				Out.back().ToIsland = (int8_t)Hop.To;
				Push(B.Portal, 0);
			}
			else
			{
				// the train: up onto the platform to a boarding point (people spread along it), the ride, out onto the other
				// halt's platform and down its stair
				const int SA = A.Slots[(size_t)(P.Id * 5) % A.Slots.size()];
				const int SB = B.Slots[(size_t)(P.Id * 3) % B.Slots.size()];
				for (size_t I = 1; I < A.RailWay.size(); I++)
				{
					Push(A.RailWay[I], 4);
				}
				Push(Slots[SA].Pos, 3);
				Out.back().ToIsland = (int8_t)Hop.To;
				Out.back().RailFrom = Hop.A;
				Out.back().RailTo = Hop.B;
				Push(Slots[SB].Pos, 4);
				for (int I = (int)B.RailWay.size() - 1; I >= 0; I--)
				{
					Push(B.RailWay[I], 4);
				}
				if (B.RailWay.empty())
				{
					Push(B.Portal, 4);
				}
			}
			Cur = B.Portal;
		}
		if (ToPl.bIndoor)
		{
			OutdoorWay(Cur, Goal, Out);
		}
		else
		{
			WayToSlot(Cur, To, Out);
		}
		if (ToPl.bIndoor)
		{
			for (size_t I = 1; I < To.Inside.size(); I++)
			{
				Push(To.Inside[I], 1);
			}
		}
		else if (!To.Reach.empty())
		{
			for (size_t I = 1; I < To.Reach.size(); I++)
			{
				Push(To.Reach[I], 4);
			}
			if (!Same(Out.back().P, To.Approach))
			{
				Push(To.Approach, 4);
			}
		}
		return !Out.empty();
	}

	bool FWorld::Start(FPerson& P, int Act, int Slot, double Minutes, bool bSnap, const char* Why)
	{
		if (Act < 0 || Slot < 0)
		{
			return false;
		}
		DropCompany(P, false);      // (off with whom they walked or stood: what they do now is their own)
		const FActivity& A = Activities[Act];
		const FSlot& Sl = Slots[Slot];
		const int FromSlot = P.Slot;
		const int FromAct = Time - P.PrevActivityEnd < 180.0 ? P.PrevActivity : -1;      // what they just got up from (Leave)
		DropSweep(P);       // (an order, a resettle: not through Leave)
		if (P.Partner >= 0)
		{
			FPerson& Q = People[P.Partner];
			if (Q.Partner == P.Id)
			{
				Q.Partner = -1;
				// (as Leave: the one left behind stops talking; they talked on to nobody till their own activity ended)
				if (Q.Pose == EPose::Talk)
				{
					Q.Pose = EPose::Stand;
				}
				Emit(EEvent::TalkEnd, Q, P.Id);
			}
			P.Partner = -1;
		}
		if (A.bAway)
		{
			Unreserve(P);       // gone from the world: holds no seat (any number go out by one door)
		}
		else
		{
			Reserve(P, Slot);
		}
		P.Activity = Act;
		P.Place = Sl.Place;
		P.Slot = Slot;
		P.Program = -1;     // (Think sets it again for a programme's part)
		P.DutyEnd = -1.0;   // (and the duty's end for a duty)
		P.Minutes = (float)Minutes;
		P.Why = Why;
		P.Choices++;
		// snapped asleep (a load, a clock jump): they've been asleep a while, no bedside lamp just switched on
		P.StateStart = bSnap && A.Id == "sleep" ? Time - 3600.0 : Time;
		Emit(EEvent::Start, P);
		// a new round of the rink, a new dip: nothing of the last one
		P.LoopAt = -1.f;
		P.LoopLeft = 0.f;
		P.bLoopStop = false;
		P.SkateWith = -1;
		P.Dips = 0;
		P.bCycleWait = false;       // (a ride's gate is waited at only from Arrive on: no flag of the last ride snapped onto this one)
		// nor a hold on the last (HoldStay): Leave lets it go, but a load or a clock jump (Resettle) starts them anew without
		// a Leave, and a hold left standing would call them off this one ~10 min in (the owner's bed, say)
		P.StayFor = 0.f;
		P.bStayHeld = false;
		if (bSnap)
		{
			P.Path.clear();
			P.PathI = 0;
			const EPose SnapPose = PoseAt(A, Slot);
			P.Pos = IsSeated(SnapPose) || SnapPose == EPose::Sleep || SnapPose == EPose::Work ? SpotOf(P, Slot) : StandAt(P, Slot);
			P.Yaw = YawAt(P, Slot, A.Pose);
			P.bIndoors = Roofed(Sl.Place);
			P.Island = std::max(0, Places[Sl.Place].Island);
			P.Until = Time + Minutes * 60.0;
			P.State = A.bAway ? EState::Away : EState::Doing;
			P.Pose = A.bAway ? EPose::Hidden : PoseAt(A, Slot);
			P.Speed = 0.f;
			P.OffGrid = Sl.Reach.empty() || A.bAway ? -1 : Sl.Place;
			P.WanderAt = Time + 60.0;
			CatchTrainBack(P);
			return true;
		}
		if (!Route(P, P.Pos, FromSlot, Slot, P.Path))
		{
			Unreserve(P);
			P.Activity = -1;
			P.Slot = -1;
			P.Why = std::string("no way: ") + Why;
			P.State = EState::Idle;
			P.Think = 30.f;
			return false;
		}
		EndAtStand(P, Slot, P.Path);
		P.OffGrid = -1;     // (the way starts with the way off the ice, out of the water)
		P.PathI = 0;
		P.State = EState::Going;
		P.Pose = EPose::Walk;
		if (FromAct >= 0 && (FromAct == PlayActs[0] || FromAct == PlayActs[1]) && P.Age < 12 && P.Home >= 0 && Sl.Place == P.Home && MindAct >= 0)
		{
			// a child goes home from play: the grown-up who stood by goes along
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				FPerson& Q = People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.State == EState::Doing && Q.Activity == MindAct && (Q.Pos - P.Pos).Len2D() < 80.f)
				{
					Q.HomeWith = Act;
					Q.Until = std::min(Q.Until, Time + 1.0 + 3.0 * Rand(P.Rng));
				}
			}
			// and a neighbour who stood by them in the yard: with nobody else's child left to mind, home with them (the same
			// house)
			const int House = Places[(size_t)P.Home].HouseI;
			for (const int R : MindersNow)
			{
				FPerson& Q = People[(size_t)R];
				if (Q.Household != P.Household && Q.State == EState::Doing && Q.Activity == MindAct && Q.Home >= 0 && House >= 0
					&& Places[(size_t)Q.Home].HouseI == House && (Q.Pos - P.Pos).Len2D() < 80.f && ChildToMind(Q) < 0)
				{
					Q.HomeWith = RestHomeAct;
					Q.Until = std::min(Q.Until, Time + 2.0 + 4.0 * Rand(P.Rng));
				}
			}
		}
		if ((Act == PlayActs[0] || Act == PlayActs[1]) && P.Age < 12 && P.Home >= 0 && MindAct >= 0 && Act != FromAct)
		{
			// a child goes out to play: the grown-ups of theirs who are by look up (Interrupt: one of them goes along)
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				FPerson& Q = People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.Age >= 18 && Q.State == EState::Doing && (Q.Pos - P.Pos).Len2D() < 30.f)
				{
					Q.Recheck = std::min(Q.Recheck, 1.f + 4.f * Rand(P.Rng));
				}
			}
		}
		if (FromAct >= 0 && FromAct == P.DateAct && Weekday == P.DateDay && P.DateWith >= 0 && P.DateWith < (int)People.size() && Act != FromAct)
		{
			// the date is over when one of the two gets up: the other doesn't sit on alone, and goes a few seconds after
			// (time for the goodbye)
			FPerson& Q = People[(size_t)P.DateWith];
			if (Q.State == EState::Doing && Q.Activity == FromAct && (Q.Pos - P.Pos).Len2D() < 12.f)
			{
				Q.Until = std::min(Q.Until, Time + 5.0 + 6.0 * Rand(P.Rng));
			}
		}
		if (FromAct >= 0 && FromAct == P.PlanAct && P.PlanWith >= 0 && P.PlanWith < (int)People.size() && Act != FromAct)
		{
			// today's plan is over when one of the two gets up (a guest's host stays at home all the same)
			FPerson& Q = People[(size_t)P.PlanWith];
			if (Q.State == EState::Doing && Q.PlanWith == P.Id && Q.Activity == Q.PlanAct && (Q.Pos - P.Pos).Len2D() < 12.f)
			{
				Q.Until = std::min(Q.Until, Time + 5.0 + 6.0 * Rand(P.Rng));
			}
		}
		if (Act == P.PlanAct && P.PlanWith >= 0 && P.PlanWith < (int)People.size() && Act != FromAct && MeetNow(P, A) == 3)
		{
			// setting out for it: whoever of theirs goes too and is by looks up within a few seconds (a couple leaves home
			// together), on foot
			FPerson& Q = People[(size_t)P.PlanWith];
			if (Q.Household == P.Household && !P.Household.empty())
			{
				DropBike(P);
				if (Q.State == EState::Doing && Q.Activity != Q.PlanAct && (Q.Pos - P.Pos).Len2D() < 25.f)
				{
					Q.Recheck = std::min(Q.Recheck, 1.f + 4.f * Rand(P.Rng));
				}
			}
		}
		if (bPursuits && (A.bFamily || A.bFriends) && Act != FromAct)
		{
			// setting out for the fair's evening with theirs, or to meet friends there: those near look up
			TogetherCall(P, Act);
		}
		if (bPursuits && FromAct >= 0 && Activities[(size_t)FromAct].bFamily && Act != FromAct && P.Age >= 18)
		{
			// a grown-up leaves the household's fair: the children with them don't stay on alone
			TogetherLeave(P, FromAct, Sl.Place == P.Home ? Act : -1);
		}
		if (Act == P.OutingAct && P.Home >= 0 && OutingNow(P, A))
		{
			// the household sets out for its outing together, on foot: those of theirs who are by look up from what they
			// do within a few seconds
			DropBike(P);
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				FPerson& Q = People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.State == EState::Doing && Q.Activity != Act && (Q.Pos - P.Pos).Len2D() < 25.f)
				{
					Q.Recheck = std::min(Q.Recheck, 1.f + 4.f * Rand(P.Rng));
				}
			}
		}
		else if (FromAct >= 0 && FromAct == P.OutingAct && Weekday == P.OutingDay && P.Home >= 0 && Sl.Place == P.Home && A.bFree)
		{
			// home from the outing: those of theirs still at it get up and come along (Think), on foot
			DropBike(P);
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				FPerson& Q = People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.State == EState::Doing && Q.Activity == FromAct
					&& (Q.Pos - P.Pos).Len2D() < 60.f)
				{
					Q.HomeWith = Act;
					Q.Until = std::min(Q.Until, Time + 1.0 + 4.0 * Rand(P.Rng));
				}
			}
		}
		else if (std::strcmp(Why, "home with theirs") == 0 || std::strcmp(Why, "company") == 0
			|| (bPursuits && A.Company > 0.f && FormCompany(P)))
		{
			DropBike(P);        // on foot, beside them (a walk asked along on: FormCompany)
		}
		else
		{
			PlanBike(P);
		}
		// late: a duty (not bed) that will have begun before they'd get there walking
		P.bHurry = false;
		float WayM = 0.f;
		bool bRide = false;
		for (int I = 0; I < (int)P.Path.size(); I++)
		{
			WayM += ((I ? P.Path[I - 1].P : P.Pos) - P.Path[I].P).Len();
			bRide |= P.Path[I].Kind == 2;
			WayM += P.Path[I].Kind == 3 ? Opt.TrainSeconds * P.WalkSpeed : 0.f;
		}
		const float ArriveH = Hour + (WayM / P.WalkSpeed + (bRide ? Opt.RideSeconds : 0.f)) / HourS;
		for (const FDuty& D : P.Duties)
		{
			if (D.Activity == A.Id && InHours(D.From - 0.5f, D.To, Hour) && InHours(D.From, D.To, std::fmod(ArriveH, 24.f)))
			{
				P.bHurry = true;
			}
		}
		// the old stop to get their breath back on a long way on foot: a little past the middle, out of doors
		P.BreathAt = -1;
		if (P.Age >= 68 && !P.bHurry && !bRain && P.Bike < 0 && !bRide && WayM > 250.f)
		{
			const float At = (0.4f + 0.25f * Rand(P.Rng)) * WayM;
			float Gone = 0.f;
			for (int I = 0; I + 1 < (int)P.Path.size(); I++)
			{
				Gone += ((I ? P.Path[I - 1].P : P.Pos) - P.Path[I].P).Len();
				if (Gone >= At && P.Path[I].Kind == 0 && P.Path[I + 1].Kind == 0)
				{
					P.BreathAt = I;
					P.BreathFor = 12.f + 20.f * Rand(P.Rng) + (P.Age > 78 ? 10.f : 0.f);
					break;
				}
			}
		}
		return true;
	}

	bool FWorld::Interrupt(FPerson& P, float Dt)
	{
		// now and then people look up from what they do: something much better to do now (the sun going down), or a need
		// that can't wait (hunger, sleep) that this doesn't meet
		P.Recheck -= Dt;
		if (P.Recheck > 0.f || P.Activity < 0)
		{
			return false;
		}
		P.Recheck = 90.f + 60.f * Rand(P.Rng);
		if (P.Activity == GoneAct)
		{
			return false;       // not in the town: nothing here calls them
		}
		if (P.Why == "ordered")
		{
			return false;
		}
		const FActivity& Cur = Activities[P.Activity];
		bool bSleep = false;
		const int Duty = DutyNow(P, bSleep);
		if (Duty == P.Activity && bSleep)
		{
			return false;
		}
		// a walrus at the hole: nothing calls them away (the visit is short; nobody runs off wet)
		if (Cur.DipMax > 0.f)
		{
			return false;
		}
		// a circle's meeting (the anglers' dawn on the pier) holds them till it ends: breakfast after, not halfway through it
		const float HungerOff = P.Activity >= 0 && P.Activity == P.CircleAct ? 0.97f : 0.85f;
		for (const ENeed N : { ENeed::Hunger, ENeed::Tired })
		{
			// (nothing open met it a moment ago: they were up from what they chose instead every couple of minutes, to
			// choose it again, all night)
			if (P.N[(int)N] > (N == ENeed::Hunger ? HungerOff : 0.96f) && Cur.Need[(int)N] <= 0.f
				&& !(P.UnmetNeed == (int8_t)N && Time < P.UnmetUntil))
			{
				// whoever works where food is (the restaurant's, the café's, the fair's people) eats there, in the kitchen
				if (N == ENeed::Hunger && Duty == P.Activity && P.Place >= 0 && (P.bTown || Places[(size_t)P.Place].Kind == "shop"))
				{
					auto FoodKind = [](const std::string& K)
					{
						// (and the grocer's: a bite in the back room, not a "break" at their own counter every half hour, a
						// minute's purchase that never settled the hunger, twenty times a shift)
						return K == "restaurant" || K == "cafe" || K == "fair_stall" || K == "kiosk" || K == "market" || K == "shop";
					};
					bool bFoodAhead = FoodKind(Places[P.Place].Kind);
					// (and whoever is at a little duty before their shift there, the shutters before the kiosk opens: they
					// eat at the counter in a moment, not off home and late for the shift)
					for (const FDuty& D : P.Duties)
					{
						const float In = D.From - Hour;
						bFoodAhead = bFoodAhead || (D.Place >= 0 && ((D.Days >> Weekday) & 1) && In >= 0.f && In < 0.75f && FoodKind(Places[(size_t)D.Place].Kind));
					}
					if (bFoodAhead)
					{
						P.N[(int)ENeed::Hunger] = 0.15f;
						return false;
					}
				}
				if (Duty == P.Activity)
				{
					// just back from a break for this very need that did not settle it (a cup of tea when worn out): not off
					// again at once, up and down every few minutes; the duty has them for half an hour first (the break kept
					// in mind across a change of duty too: the radio's hour, then the evening round, off again at once)
					if ((P.PrevActivity >= 0 && Time - P.PrevActivityEnd < 0.5 * HourS && Activities[(size_t)P.PrevActivity].Need[(int)N] > 0.f)
						|| (P.BreakAct >= 0 && Time - P.BreakEnd < 0.5 * HourS && Activities[(size_t)P.BreakAct].Need[(int)N] > 0.f))
					{
						continue;
					}
					P.bBreak = true;    // a break from work to eat; back to it after
				}
				return true;
			}
		}
		// what they would choose instead must be what Think lets them choose: worn out or hungry past what calls them away,
		// only what meets that need (worn out in the evening: at home), unless nothing open met it a moment ago. Called off
		// a rest at home for their child at play, today's visit or a better game, they chose the rest again at once (the
		// tiredness kept the others out of the choice) and were called off it again every couple of minutes all evening
		int Urgent = -1;
		if (P.N[(int)ENeed::Hunger] > 0.85f)
		{
			Urgent = (int)ENeed::Hunger;
		}
		else if (P.N[(int)ENeed::Tired] > 0.96f)
		{
			Urgent = (int)ENeed::Tired;
		}
		if (Urgent >= 0 && P.UnmetNeed == (int8_t)Urgent && Time < P.UnmetUntil)
		{
			Urgent = -1;
		}
		// and resting because worn out, eating because hungry: not called off it for what doesn't meet that need till the need
		// is well down (off the rest the moment the tiredness dipped under what calls them away, and back to it as it rose
		// over again: their guests, the rest, their guests, every couple of minutes)
		if (Urgent < 0 && Cur.Need[(int)ENeed::Tired] > 0.f && P.N[(int)ENeed::Tired] > 0.88f)
		{
			Urgent = (int)ENeed::Tired;
		}
		else if (Urgent < 0 && Cur.Need[(int)ENeed::Hunger] > 0.f && P.N[(int)ENeed::Hunger] > 0.7f)
		{
			Urgent = (int)ENeed::Hunger;
		}
		const bool bHomeOnly = Urgent == (int)ENeed::Tired && FreeHoursLeft(P) < 3.f;
		const auto Choosable = [&](const FActivity& X, int AtSlot)
		{
			return Urgent < 0 || (X.Need[Urgent] > 0.f && (!bHomeOnly || (AtSlot >= 0 && Slots[(size_t)AtSlot].Place == P.Home)));
		};
		// caught by the rain out of doors at something they chose: they don't sit it out (each looks up at their own
		// moment, so a square empties over a couple of minutes, not at once)
		// (whoever has an umbrella with them walks on under it in a drizzle: a walk, a look at the sea, a word standing)
		if (bRain && Cur.bFree && Duty < 0 && !Cur.bRainOk && !Cur.bGather && !P.bIndoors && P.Place >= 0 && !Roofed(P.Place)
			&& !(P.bUmbrella && Rain < 0.5f && (Cur.bWander || Cur.Pose == EPose::Stand || Cur.Pose == EPose::Look)))
		{
			return true;
		}
		// come out for a word and nobody to have it with: they don't stand there alone for half an hour (the warm wait a
		// little longer for somebody to come by)
		if (Cur.bTalk && Cur.bFree && Cur.Pose == EPose::Stand && Duty < 0 && P.Partner < 0 && P.Huddle < 0 && P.Pose == EPose::Stand
			&& Time - P.StateStart > (5.0 + 7.0 * P.Social) * 60.0)
		{
			return true;
		}
		// keeping an eye on their child: for as long as the child plays
		if (P.Activity == MindAct)
		{
			return ChildToMind(P) < 0;
		}
		// a gathering's chat: for as long as it goes on (FWorld::Socials)
		if (Cur.bHuddle)
		{
			return false;
		}
		// their child went out to play and nobody of theirs is by: they leave what they chose for it
		// (at once when the child is only setting out: they go out together)
		const int KidOut = MindAct >= 0 && Cur.bFree && Duty < 0 && !Cur.bGather ? ChildToMind(P) : -1;
		if (KidOut >= 0 && (Time - P.StateStart > 120.0 || People[(size_t)KidOut].State == EState::Going))
		{
			int SlotThere = -1, SlotHere = -1;
			if (Score(P, Activities[(size_t)MindAct], SlotThere) > Score(P, Cur, SlotHere, nullptr, Cur.bForWant) && Choosable(Activities[(size_t)MindAct], SlotThere))
			{
				return true;
			}
		}
		// the household's outing, a date with a friend: whoever is at it stays with their own; the others leave what they
		// chose for it
		for (const int MeetAct : { P.OutingAct, P.DateAct, P.PlanAct, P.CircleAct })
		{
			if (MeetAct < 0 || Duty >= 0 || !MeetNow(P, Activities[(size_t)MeetAct]))
			{
				continue;
			}
			if (P.Activity == MeetAct)
			{
				return false;
			}
			if (Cur.bFree && !Cur.bGather)
			{
				int SlotThere = -1, SlotHere = -1;
				if (Score(P, Activities[(size_t)MeetAct], SlotThere) > Score(P, Cur, SlotHere, nullptr, Cur.bForWant) && Choosable(Activities[(size_t)MeetAct], SlotThere))
				{
					return true;
				}
			}
		}
		// something they chose: they give it at least its shortest time first
		if (!Cur.bFree || Duty >= 0 || Time - P.StateStart < Cur.MinMinutes * 60.0)
		{
			return false;
		}
		int S = -1;
		const float Now = Score(P, Cur, S, nullptr, Cur.bForWant) + 0.25f;     // (bWant: an errand for a want scores as it did when chosen, not -1e9)
		for (int I = 0; I < (int)Activities.size(); I++)
		{
			if (I == P.Activity)
			{
				continue;
			}
			int S2 = -1;
			if (Score(P, Activities[I], S2) > Now + 0.6f && Choosable(Activities[I], S2))
			{
				return true;
			}
		}
		return false;
	}

	void FWorld::Think(FPerson& P, bool bSnap)
	{
		P.Think = Opt.ThinkEvery * (0.7f + 0.6f * Rand(P.Rng));
		// (on a break only for what this choice starts: a break whose way was not found left it set, and they went back to
		// their duty with it, never called to the next duty while at that one)
		P.bOnBreak = false;
		bool bSleep = false;
		int Duty = DutyNow(P, bSleep);
		const bool bBreakNow = P.bBreak && !bSleep;
		if (bBreakNow)
		{
			// a break: one free activity for the need that can't wait, then back to the duty
			P.bBreak = false;
			Duty = -1;
		}
		if (P.CompanyCall >= 0 && FollowCall(P, Duty < 0 && !bSnap))
		{
			return;     // asked along on a walk by one of theirs (FormCompany): after them
		}
		if (P.HomeWith >= 0)
		{
			// one of theirs got up to go home from the outing: they go along, to the same thing at home
			const int With = P.HomeWith;
			P.HomeWith = -1;
			if (Duty < 0 && !bSnap && P.Home >= 0)
			{
				// (what a child goes home to is not for a grown-up: they have a rest at home then)
				for (const int Try : { With, RestHomeAct })
				{
					int S = -1;
					if (Try >= 0 && Score(P, Activities[(size_t)Try], S) > -1e8f && S >= 0 && Slots[(size_t)S].Place == P.Home)
					{
						const FActivity& A = Activities[(size_t)Try];
						if (Start(P, Try, S, A.MinMinutes + (A.MaxMinutes - A.MinMinutes) * Rand(P.Rng), false, "home with theirs"))
						{
							return;
						}
					}
				}
			}
		}
		if (Duty >= 0)
		{
			float Minutes = 0.f;
			const int S = PickSlot(P, Activities[Duty], Minutes);
			// it lasts till the duty's end (sleep: till they wake)
			float End = bSleep ? WakeOf(P) : 0.f;
			bool bEndNow = false;
			for (const FDuty& D : P.Duties)
			{
				// (two duties of one activity, a morning and an afternoon watch: the one on now, not the day's last)
				if (D.Activity == Activities[Duty].Id && !bEndNow)
				{
					End = D.To;
					bEndNow = InHours(D.From - P.SetOff, D.To, Hour);
				}
			}
			// (and of today: the fair's crew vends till 22:12 on Saturday and 21:12 on Sunday; Saturday's row, first, held
			// them at their tents on Sunday an hour past their shift)
			float Span = 0.f;
			for (const FDuty& D : P.Duties)
			{
				if (D.Activity == Activities[Duty].Id && ((D.Days >> Weekday) & 1) && InHours(D.From - P.SetOff, D.To, Hour))
				{
					End = D.To;
					Span = D.To - D.From + (D.To < D.From ? 24.f : 0.f);
					break;
				}
			}
			float Left = End - Hour;
			if (Left < 0.f)
			{
				Left += 24.f;
			}
			if (Duty == GoneAct && P.StayCycle > 0)
			{
				// gone till the hour they come (again)
				float Days = P.StayArrive / 24.f - StayAt(P);
				Left = (Days <= 0.f ? Days + (float)P.StayCycle : Days) * 24.f;
			}
			int ProgG = -1;
			if (!bSleep && !P.Member.empty() && ProgramNow(P, &ProgG) == Duty && ProgG >= 0)
			{
				// a programme's part: till it changes (the Doing step calls them on), never past three hours
				if (S >= 0 && Start(P, Duty, S, 180.f, bSnap, "programme"))
				{
					P.Program = ProgG;
					return;
				}
			}
			else if (S >= 0)
			{
				// nobody downs tools on the stroke of a shift's end: the calm finish what they were at, a word at the door,
				// a few minutes more (each their own today; a short duty at its hour, a dog's walk, as it is)
				float Lag = 0.f;
				if (!bSleep && Span >= 2.f && !Activities[(size_t)Duty].bOnTime && Duty != GoneAct)
				{
					const uint32_t LagH = ((uint32_t)P.Id * 2654435761u) ^ ((uint32_t)TodayDay * 40503u) ^ ((uint32_t)Duty * 97u);
					Lag = (float)((LagH * 2246822519u >> 8) & 0xFFFF) / 65535.f * (1.5f + 6.f * (1.f - P.Nerve));
				}
				if (Start(P, Duty, S, Left * 60.f + 1.f + Lag, bSnap, bSleep ? "bedtime" : "duty"))
				{
					P.DutyEnd = Time + (Left * 60.0 + 1.0 + Lag) * 60.0;
				}
				return;
			}
			// nowhere for the duty now (its places full or cut off): free time for a while, not called back every step
			// (a retry meanwhile that finds it still full, a need looked up from, doesn't put the duty off further)
			if (Time >= P.DutyBlockedUntil || P.DutyBlockedUntil > Time + 900.0)   // (or the clock was set back)
			{
				P.DutyBlockedUntil = Time + 900.0;
			}
		}
		int Best = -1, BestSlot = -1;
		float BestScore = -1e8f;
		int Urgent = -1;
		// the pursuits: what they'd do if they had what it needs (Want, its score a little off for the errand first)
		int Want = -1, WantThing = -1;
		float WantScore = -1e8f;
		const bool bWantOk = bPursuits && !bBreakNow && !bSnap && FreeHoursLeft(P) > 1.4f && !AppointmentNear(P, 1.5f, false);
		bool bRestAtHome = false;
		if (bBreakNow)
		{
			// (hunger past what Interrupt calls them away for wins: a rest would be cut short by it within a couple of minutes)
			Urgent = P.N[(int)ENeed::Hunger] >= P.N[(int)ENeed::Tired] || P.N[(int)ENeed::Hunger] > 0.85f ? (int)ENeed::Hunger : (int)ENeed::Tired;
		}
		else if (P.N[(int)ENeed::Hunger] > 0.85f)
		{
			Urgent = (int)ENeed::Hunger;    // past what Interrupt calls them away for: not back to something that doesn't meet it
		}
		else if (P.N[(int)ENeed::Tired] > 0.96f)
		{
			// worn out, past what Interrupt calls them away for: something restful (they were called off their game and
			// went back to it every couple of minutes); the evening's tiredness (bed, or the next duty, near): rest at home
			Urgent = (int)ENeed::Tired;
			bRestAtHome = FreeHoursLeft(P) < 3.f;
		}
		// a break from work is taken at the work's own place when it has what's needed (the owner eats in the club, not
		// at home); otherwise anywhere
		const std::string WorkKind = bBreakNow && P.Slot >= 0 ? Places[Slots[P.Slot].Place].Kind : std::string();
		for (int Pass = WorkKind.empty() ? 1 : 0; Pass < 3 && Best < 0; Pass++)
		{
			if (Pass == 2)
			{
				// nothing open for the need that can't wait (not on a break): whatever is best then
				if (bBreakNow || Urgent < 0)
				{
					break;
				}
				P.UnmetNeed = (int8_t)Urgent;
				P.UnmetUntil = Time + 0.5 * HourS;
				// hungry with nothing open, and worn out too: a rest at home (the hunger had the tiredness forgotten, and they
				// went on with a night walk, called off it by the tiredness every few minutes to choose it again)
				Urgent = Urgent == (int)ENeed::Hunger && P.N[(int)ENeed::Tired] > 0.96f ? (int)ENeed::Tired : -1;
				bRestAtHome = true;
			}
			for (int I = 0; I < (int)Activities.size(); I++)
			{
				if (Urgent >= 0 && Activities[I].Need[Urgent] <= 0.f)
				{
					continue;
				}
				if (Pass == 0 && !Has(Activities[I].Places, WorkKind))
				{
					continue;
				}
				int S = -1;
				int Lack = -1;
				const float Sc = Score(P, Activities[I], S, bWantOk ? &Lack : nullptr);
				// a meal out in their own time (lunch at a cafe) is not had again straight after the last while they are still
				// full: whoever likes eating out had one after another at the same cafe from noon to its closing, ten hours
				// (peoplesim week; a break's bite, a hunger that can't wait and the table at home are what they are)
				if (!bBreakNow && Urgent < 0 && I == P.PrevActivity && S >= 0 && Slots[(size_t)S].Place != P.Home
					&& Time - P.PrevActivityEnd < 2.0 * HourS && P.N[(int)ENeed::Hunger] < 0.3f && Activities[I].Pose == EPose::Eat
					&& *std::max_element(Activities[I].Need, Activities[I].Need + NumNeeds) == Activities[I].Need[(int)ENeed::Hunger])
				{
					continue;
				}
				// a break is not spent in a counter's line: a turn there is a minute or two (StepQueues), the need as urgent
				// after it as before, and back at the duty they were off to the line again at once (Score keeps whoever
				// was just served out of the line for half an hour by what they last did: here that is the duty)
				if (bBreakNow && S >= 0 && Slots[(size_t)S].Queue >= 0)
				{
					continue;
				}
				// worn out (not on a break): rest at home, not a long way off to something restful (the North's hot spring);
				// nothing at home: the usual pick (Pass 2)
				if (Urgent == (int)ENeed::Tired && !bBreakNow && bRestAtHome && (S < 0 || Slots[(size_t)S].Place != P.Home))
				{
					continue;
				}
				if (Lack >= 0)
				{
					// they'd like to, but have not got what it takes (crumbs for the birds): remembered as a want
					// (only what an errand can get them: fish for the cats comes from the rod, not from a shop)
					if (Sc - 0.3f > WantScore && Lack < (int)Things.size() && Things[(size_t)Lack].bErrand)
					{
						WantScore = Sc - 0.3f;
						Want = I;
						WantThing = Lack;
					}
					continue;
				}
				if (Sc > BestScore)
				{
					BestScore = Sc;
					Best = I;
					BestSlot = S;
				}
			}
		}
		// their ritual needs a thing they have not got (crumbs for the birds at nine): they think of it beforehand, and are
		// off for it in good time, whatever else the hour offers
		if (bWantOk && Urgent < 0 && P.RitualAct >= 0 && Activities[(size_t)P.RitualAct].NeedsThing >= 0
			&& !P.Things[Activities[(size_t)P.RitualAct].NeedsThing] && Hour > P.RitualHour - 1.5f && Hour < P.RitualHour + 0.5f
			&& !(bDays && ((uint32_t)(P.Id * 40503u) ^ (uint32_t)(TodayDay * 2654435761u)) % 6u == 0u))
		{
			Want = P.RitualAct;
			WantThing = Activities[(size_t)P.RitualAct].NeedsThing;
			WantScore = 1e7f;
		}
		if (Want >= 0 && WantScore > BestScore && Urgent < 0)
		{
			// what they want most needs a thing they have not got: off for it first (the baker's for the birds' bread), by
			// the best of the errands that give it; the want is kept in mind for a few hours (Score: IntentAct)
			int Get = -1, GetSlot = -1;
			float GetScore = -1e8f;
			for (int I = 0; I < (int)Activities.size(); I++)
			{
				if (Activities[I].GivesThing == WantThing && Activities[I].bGet)
				{
					int S = -1;
					const float Sc = Score(P, Activities[I], S, nullptr, true);
					if (Sc > GetScore && S >= 0)
					{
						GetScore = Sc;
						Get = I;
						GetSlot = S;
					}
				}
			}
			if (Get >= 0)
			{
				float M = 0.f;
				PickSlot(P, Activities[Get], M);
				char WhyGet[96];
				std::snprintf(WhyGet, sizeof WhyGet, "for %s", Activities[Want].Id.c_str());
				if (Start(P, Get, GetSlot, M, bSnap, WhyGet))
				{
					P.IntentAct = Want;
					P.IntentUntil = Time + 4.0 * HourS;
					Wants++;
					return;
				}
			}
		}
		if (Best < 0)
		{
			// nothing to do: go home
			const int Home = RestHomeAct >= 0 ? RestHomeAct : FindActivity("rest_home");
			float M = 0.f;
			if (Home >= 0)
			{
				int S = PickSlot(P, Activities[Home], M);
				if (S < 0 && P.Home >= 0)
				{
					// (the sofa and the armchair taken by the rest of the household, past midnight on a festival's night: any
					// free seat at home, the kitchen's, the desk's. They stood where the dance had ended, or in the hall, for
					// as long as the night was kept up; run.sh soakflow)
					for (const int K : Places[(size_t)P.Home].Slots)
					{
						const FSlot& Sl = Slots[(size_t)K];
						if ((Sl.Kind == "kitchen_seat" || Sl.Kind == "desk_seat" || Sl.Kind == "dining_seat") && Sl.Free(P.Id) && (Sl.Owner < 0 || Sl.Owner == P.Id))
						{
							S = K;
							M = Activities[(size_t)Home].MinMinutes;
							break;
						}
					}
				}
				Start(P, Home, S, M, bSnap, "nothing else");
			}
			return;
		}
		float Minutes = 0.f;
		PickSlot(P, Activities[Best], Minutes);
		// free time ends before bed (or the next duty)
		const float Left = FreeHoursLeft(P);
		// (too little left for even half of it: they are at it till the duty or bed calls them, not up and at it again
		// every five minutes, the kettle on four times before the lamp)
		Minutes = Left * 60.f - 25.f < Activities[Best].MinMinutes * 0.5f ? std::min(Minutes, Left * 60.f + 5.f)
			: std::max(Activities[Best].MinMinutes * 0.5f, std::min(Minutes, Left * 60.f - 25.f));
		if (bBreakNow)
		{
			Minutes = std::min(Minutes, 35.f);
		}
		char Why[96];
		std::snprintf(Why, sizeof Why, bBreakNow ? "a break %.2f" : "free %.2f", BestScore);
		Start(P, Best, BestSlot, Minutes, bSnap, Why);
		P.bOnBreak = bBreakNow;
	}

	void FWorld::UpdateNeeds(FPerson& P, float Dt)
	{
		const float H = Dt / HourS;
		const FActivity* A = P.Activity >= 0 && (P.State == EState::Doing || P.State == EState::Away) ? &Activities[P.Activity] : nullptr;
		const bool bAsleep = A && A->Pose == EPose::Sleep && P.State == EState::Doing;
		// how fast each need grows for them now: worked out need by need first, then applied in one plain loop (this runs
		// for everybody every step; a chain of "which need is this" tests inside the loop cost more than the arithmetic)
		float G[NumNeeds];
		for (int N = 0; N < NumNeeds; N++)
		{
			G[N] = Grow[N];
		}
		G[(int)ENeed::Tired] = bAsleep ? 0.f : (P.bChild ? 0.072f : 0.062f);
		if (bAsleep)
		{
			G[(int)ENeed::Hunger] *= 0.3f;
		}
		G[(int)ENeed::Social] *= 0.5f + P.Social;
		G[(int)ENeed::Fun] *= 0.6f + 0.8f * P.Gamer;
		G[(int)ENeed::Nature] *= 0.5f + P.NatureLove;
		G[(int)ENeed::Mind] *= 0.3f + 1.2f * P.Studious;
		{
			// people miss the sun by day; it is enough to be out under it
			float& Sun = G[(int)ENeed::Sun];
			Sun = bSunUp ? Sun * (0.4f + 1.2f * P.SunLove) : 0.f;
			if (bSunUp && !P.bIndoors && P.State != EState::Away && P.State != EState::Riding)
			{
				Sun -= 0.35f;
			}
		}
		if (bAsleep)
		{
			for (int N = 0; N < NumNeeds; N++)
			{
				if (N != (int)ENeed::Hunger && N != (int)ENeed::Tired)
				{
					G[N] *= 0.2f;
				}
			}
		}
		const bool bFreshWay = !P.bIndoors && P.State == EState::Going;
		const bool bPartner = P.Partner >= 0;
		// (the same operations in the same order for each need as one loop with the tests inside, so the same floats; split
		// into plain loops without a branch in them)
		float V[NumNeeds];
		for (int N = 0; N < NumNeeds; N++)
		{
			V[N] = P.N[N] + G[N] * H;
		}
		if (A)
		{
			for (int N = 0; N < NumNeeds; N++)
			{
				V[N] -= A->Need[N] * H;
				V[N] += A->Cost[N] * H;
			}
		}
		if (bFreshWay)
		{
			V[(int)ENeed::Nature] -= 0.15f * H;     // the way there is fresh air too
		}
		if (bPartner)
		{
			V[(int)ENeed::Social] -= 0.9f * H;
		}
		for (int N = 0; N < NumNeeds; N++)
		{
			P.N[N] = Clamp01(V[N]);
		}
	}

	float FWorld::Pace(const FPerson& P) const
	{
		if (P.Bike >= 0 && P.BikeMode == 2)
		{
			return P.Age > 60 ? std::min(BikeSpeed, 3.6f) : BikeSpeed;
		}
		if (P.Bike >= 0 && P.BikeMode == 1)
		{
			return P.WalkSpeed * 0.95f;
		}
		// caught by the rain on the way: the young and the fidgety run for it, the old and whoever has an umbrella step out
		// briskly, the careless hardly mind a drizzle (only the late always run)
		if (!P.bHurry && bRain && !P.bIndoors && P.State == EState::Going)
		{
			// (how wet: the game calls it rain from 0.25)
			const float Wet = std::min(1.f, std::max(0.f, (Rain - 0.25f) / 0.6f));
			const float Run = (P.Age >= 65 ? 0.f : 0.3f + 0.7f * Wet) * (P.bUmbrella ? 0.25f : 1.f) * (0.55f + 0.9f * P.Nerve) * (P.Age < 14 ? 1.4f : 1.f);
			if (Run < 0.6f)
			{
				const float Brisk = P.bUmbrella ? 1.08f : 1.12f + 0.25f * Wet * (0.5f + P.Nerve);
				return P.WalkSpeed * std::min(1.4f, Brisk + (P.Age >= 65 ? 0.f : 0.25f * Run));
			}
		}
		const bool bRush = P.bHurry || (bRain && !P.bIndoors && P.State == EState::Going);
		if (!bRush)
		{
			bool bWith = false;
			const float Keep = WayTogether(P, &bWith);
			// a child off to play on their own runs there (with a grown-up of theirs along: at the grown-up's side)
			if (!bWith && P.Age < 12 && !P.bIndoors && P.State == EState::Going && P.Activity >= 0
				&& (P.Activity == PlayActs[0] || P.Activity == PlayActs[1]))
			{
				return std::max(2.3f, P.WalkSpeed * 1.8f);
			}
			return P.WalkSpeed * Keep * CompanyKeep(P);
		}
		// no running on stairs and in rooms; outdoors a jog (~2.4 m/s; children a little faster for their size)
		return P.bIndoors ? P.WalkSpeed * 1.25f : std::max(2.3f, P.WalkSpeed * 1.95f);
	}

	float FWorld::WayTogether(const FPerson& P, bool* bWith) const
	{
		// on the way to the household's outing, and on the way home, those of a household keep together: whoever is in
		// front dawdles, whoever fell behind steps out, and side by side they go at the slowest's walk
		const bool bOuting = (P.OutingAct >= 0 && P.Activity == P.OutingAct && Weekday == P.OutingDay)
			|| (P.PlanAct >= 0 && P.Activity == P.PlanAct);     // (today's plan with one of theirs: a couple's stroll)
		const bool bPlay = P.Activity >= 0 && (P.Activity == MindAct || (P.Age < 12 && (P.Activity == PlayActs[0] || P.Activity == PlayActs[1])));
		if (P.State != EState::Going || P.bIndoors || P.Home < 0 || P.Place < 0 || P.Household.empty() || (!bOuting && !bPlay && P.Place != P.Home))
		{
			return 1.f;
		}
		const V3& To = Places[(size_t)P.Place].Portal;
		const float Mine = (To - P.Pos).Len2D();
		float Slowest = P.WalkSpeed;
		bool bBehind = false, bAhead = false;
		for (const int R : Places[(size_t)P.Home].Residents)
		{
			const FPerson& Q = People[(size_t)R];
			// (the same place; the child going out to play and the grown-up going to stand by: near enough the same)
			const bool bSameWay = Q.Place == P.Place
				|| (bPlay && Q.Activity >= 0 && (Q.Activity == MindAct || Q.Activity == PlayActs[0] || Q.Activity == PlayActs[1]));
			if (R == P.Id || Q.Household != P.Household || !bSameWay || Q.State != EState::Going || Q.bIndoors || Q.Bike >= 0)
			{
				continue;
			}
			const float Apart = (Q.Pos - P.Pos).Len2D();
			if (Apart > 45.f)
			{
				continue;
			}
			if (bWith)
			{
				*bWith = true;
			}
			const float Theirs = (To - Q.Pos).Len2D();
			if (Apart < 4.f)
			{
				Slowest = std::min(Slowest, Q.WalkSpeed);
			}
			else if (Theirs > Mine)
			{
				bBehind = true;     // one of theirs is behind: wait for them
			}
			else
			{
				bAhead = true;
			}
		}
		if (bBehind)
		{
			return 0.55f;
		}
		return bAhead ? 1.3f : Slowest / P.WalkSpeed;
	}

	float FWorld::ActPace(const FPerson& P, const FActivity& A) const
	{
		// a run is a run whatever their walk (as Pace's hurry)
		return A.Pace > 1.5f ? std::max(2.3f, P.WalkSpeed * A.Pace) : P.WalkSpeed * A.Pace;
	}

	void FWorld::Separate()
	{
		// docs/people_spacing.md. Who is drawn out of doors goes into a bucket grid of 1 m cells (a hash of 4096 heads and
		// a next per person, kept between steps: nothing allocated). Each walker on the ground then looks at whoever is
		// within 0.9 m: somebody in front or beside them nearer than 0.65 m across the way makes them step aside (to the
		// side away from them; straight in front: to the right, so two coming at each other pass left side to left side;
		// two side by side on one line: the lower id to the right), and somebody standing right in front slows them while
		// they get round. Nobody standing is ever moved. Half the walkers look each step (the step aside holds between).
		const int NB = 4096;
		if (SepHead.size() != (size_t)NB)
		{
			SepHead.assign((size_t)NB, -1);
		}
		else
		{
			std::fill(SepHead.begin(), SepHead.end(), -1);
		}
		SepNext.resize(People.size());
		auto Cell = [](float X, float Y)
		{
			const uint32_t CX = (uint32_t)(int32_t)std::floor(X), CY = (uint32_t)(int32_t)std::floor(Y);
			return (int)((CX * 73856093u ^ CY * 19349663u) & 4095u);
		};
		int Walking = 0;
		// (the walkers whose turn it is to look, gathered here: the look below goes over them alone, not over the town again)
		const int LookTick = SepTick ^ 1;
		SepLook.clear();
		for (FPerson& P : People)
		{
			const bool bWalker = (P.State == EState::Going || (P.State == EState::Doing && !P.Path.empty() && P.WalkWith < 0))
				&& P.Pose == EPose::Walk && !P.bTether && P.Bike < 0;
			if (!bWalker)
			{
				P.SepSide = 0.f;
				P.SepPace = 1.f;
			}
			else if ((P.Id & 1) == LookTick)
			{
				SepLook.push_back(P.Id);
			}
			Walking += bWalker ? 1 : 0;
			if (P.bIndoors || P.Pose == EPose::Hidden || P.State == EState::Away || P.State == EState::Riding)
			{
				continue;
			}
			const int C = Cell(P.Pos.X, P.Pos.Y);
			SepNext[(size_t)P.Id] = SepHead[(size_t)C];
			SepHead[(size_t)C] = P.Id;
		}
		SepTick ^= 1;
		if (Walking == 0)
		{
			return;
		}
		for (const int Looker : SepLook)
		{
			FPerson& P = People[(size_t)Looker];
			if ((P.Id & 1) != SepTick || !(P.State == EState::Going || (P.State == EState::Doing && P.WalkWith < 0))
				|| P.Pose != EPose::Walk || P.bTether || P.Bike >= 0 || P.bIndoors
				|| P.OffGrid >= 0 || P.PathI >= (int)P.Path.size() || P.Path[(size_t)P.PathI].Kind != 0)
			{
				continue;
			}
			// (on the last stretch to their own spot: straight onto it, nobody to step round there but whoever is beyond it;
			// a step aside there would circle the spot)
			const bool bLast = P.PathI == (int)P.Path.size() - 1;
			const float ToEnd = bLast ? (P.Path.back().P - P.Pos).Len2D() : 1e9f;
			if (ToEnd < 1.2f)
			{
				P.SepSide = 0.f;
				P.SepPace = 1.f;
				continue;
			}
			const float A = P.Yaw / 57.29578f;
			const V3 Fwd(std::cos(A), std::sin(A), 0.f), Right(-std::sin(A), std::cos(A), 0.f);
			const float Ahead = std::min(1.2f, ToEnd - 0.3f);
			float Side = 0.f, Keep = 1.f;
			// (standing just ahead to either side of their line: a group they would cut through, docs/people_spacing.md 4)
			int GroupN = 0;
			int GroupWho[4] = { -1, -1, -1, -1 };
			float GroupLat[4] = {};
			const bool bLookGroup = ToEnd > 2.5f;
			const int CX = (int)std::floor(P.Pos.X), CY = (int)std::floor(P.Pos.Y);
			for (int DX = -1; DX <= 1; DX++)
			{
				for (int DY = -1; DY <= 1; DY++)
				{
					for (int J = SepHead[(size_t)Cell((float)(CX + DX), (float)(CY + DY))]; J >= 0; J = SepNext[(size_t)J])
					{
						if (J == P.Id)
						{
							continue;
						}
						const FPerson& Q = People[(size_t)J];
						const V3 Rel = Q.Pos - P.Pos;
						if (std::fabs(Rel.X) > 1.4f || std::fabs(Rel.Y) > 1.4f || std::fabs(Rel.Z) > 1.2f)
						{
							continue;   // (a hash cell of another place, or out of reach)
						}
						const float Along = Rel.X * Fwd.X + Rel.Y * Fwd.Y;
						const float Lat = Rel.X * Right.X + Rel.Y * Right.Y;
						const float Abs = std::fabs(Lat);
						const bool bWalks = Q.Pose == EPose::Walk && Q.Speed > 0.05f;
						if (bLookGroup && !bWalks && Along > 0.f && Along < 1.4f && Abs < 0.9f && GroupN < 4)
						{
							GroupWho[GroupN] = J;
							GroupLat[GroupN++] = Lat;
						}
						if (std::fabs(Rel.X) > 0.9f || std::fabs(Rel.Y) > 0.9f || Along < -0.3f || Along > Ahead || Abs > 0.65f)
						{
							continue;
						}
						const float QA = Q.Yaw / 57.29578f;
						const bool bSameWay = bWalks && std::cos(QA) * Fwd.X + std::sin(QA) * Fwd.Y > 0.5f;
						const float Way = Abs > 0.02f ? (Lat > 0.f ? -1.f : 1.f) : (bSameWay ? (P.Id < Q.Id ? 1.f : -1.f) : 1.f);
						const float W = (0.65f - Abs) / 0.65f * (1.f - std::max(0.f, Along) / 1.2f);
						Side += Way * 0.9f * W;
						if (!bWalks && Along > 0.f && Along < 0.55f && Abs < 0.4f)
						{
							Keep = std::min(Keep, 0.45f);   // (somebody standing just in front: slower round them)
						}
						else if (bSameWay && Along > 0.f && Along < 0.6f && Abs < 0.35f)
						{
							Keep = std::min(Keep, 0.8f);    // (somebody in front going the same way: not into their back)
						}
					}
				}
			}
			// two standing together on either side of their line (nearer each other than 1.5 m): round the group, by the side
			// it leans less to, not between them
			for (int GA = 0; GA < GroupN; GA++)
			{
				for (int GB = GA + 1; GB < GroupN; GB++)
				{
					if ((GroupLat[GA] > 0.f) != (GroupLat[GB] > 0.f)
						&& (People[(size_t)GroupWho[GA]].Pos - People[(size_t)GroupWho[GB]].Pos).Len2D() < 1.5f)
					{
						float Mid = 0.f;
						for (int G = 0; G < GroupN; G++)
						{
							Mid += GroupLat[G];
						}
						Side = Mid > 0.f ? -0.9f : 0.9f;
						Keep = std::min(Keep, 0.7f);
						GA = GroupN;
						break;
					}
				}
			}
			P.SepSide = std::max(-0.9f, std::min(0.9f, Side));
			P.SepPace = Keep;
		}
	}

	void FWorld::StepAside(FPerson& P, float Dt)
	{
		if (P.SepSide != 0.f && !P.bIndoors && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0)
		{
			// a step aside from whoever is in the way (Separate), on ground one can walk on: back onto the line by the next point
			// (never more than a third of the way left to the point they walk to: a step longer than that, a second's step
			// in the time-scaled game or the tools, carried them across the point and back each step, round and round a
			// point somebody stands near, never at it; run.sh soakflow)
			const float A = P.Yaw / 57.29578f;
			const float Most = (P.Path[(size_t)P.PathI].P - P.Pos).Len2D() / 3.f;
			const V3 To = P.Pos + V3(-std::sin(A), std::cos(A), 0.f) * std::max(-Most, std::min(Most, P.SepSide * Dt));
			if (!bHasGround || OffWalkGrid(To) || Ground.Walkable(To.X, To.Y))
			{
				P.Pos = To;
			}
		}
	}

	void FWorld::Move(FPerson& P, float Dt)
	{
		// a stop with the bike (taking it, getting on or off, parking): they stand there till it's done
		if (P.BikeAct != EBikeAct::None)
		{
			P.Speed = 0.f;
			if (Time < P.BikeActUntil)
			{
				return;
			}
			if (P.BikeAct == EBikeAct::Park && P.Bike >= 0)
			{
				Bikes[P.Bike].Rider = -1;
				P.Bike = -1;
				P.BikeMode = 0;
			}
			P.BikeAct = EBikeAct::None;
		}
		if (P.HoldFor > 0.f)
		{
			// stopped for a word with the hero (HoldWalk): they stand, then go on
			P.HoldFor -= Dt;
			P.Speed = 0.f;
			return;
		}
		if (P.WatchFor > 0.f)
		{
			// stopped to watch somebody at something (Onlookers): they stand turned to them while it goes on, then go on
			P.WatchFor -= bRain ? Dt * 4.f : Dt;
			const FPerson* Q = P.WatchWho >= 0 && P.WatchWho < (int)People.size() ? &People[(size_t)P.WatchWho] : nullptr;
			if (P.WatchFor > 0.f && Q && Q->State == EState::Doing && (Q->Pos - P.Pos).Len2D() < 14.f)
			{
				P.Speed = 0.f;
				P.Yaw = PeopleSimYawTo(P.Pos, Q->Pos);
				P.Pose = EPose::Look;
				return;
			}
			P.WatchFor = 0.f;
			P.WatchWho = -1;
			P.Pose = EPose::Walk;
		}
		if (P.MeetFor > 0.f || P.DoorFor > 0.f)
		{
			// a word with somebody they know met on the way (StreetMeets), a door held for whoever comes behind (HoldDoor):
			// they stand so long, turned to them, then go on. Over at once if the other has gone, in the rain a short word
			float& For = P.MeetFor > 0.f ? P.MeetFor : P.DoorFor;
			For -= bRain ? Dt * 3.f : Dt;
			const FPerson* Q = P.MeetWith >= 0 && P.MeetWith < (int)People.size() ? &People[(size_t)P.MeetWith] : nullptr;
			// (a door is held till they are in at it)
			const bool bStill = Q && Q->State == EState::Going && (Q->Pos - P.Pos).Len2D() < 9.f
				&& (P.DoorFor > 0.f ? !Q->bIndoors : Q->MeetWith == P.Id && Q->MeetFor > 0.f);
			if (For > 0.f && bStill)
			{
				P.Speed = 0.f;
				P.Yaw = PeopleSimYawTo(P.Pos, Q->Pos);
				P.Pose = P.DoorFor > 0.f ? EPose::Stand : EPose::Talk;
				if (P.MeetFor > 0.f && !P.bIndoors)
				{
					// a word is had a step apart (docs/people_spacing.md): met further off they step up to ~1 m (each half of
					// it), met nearer they step back; out of doors on ground one can walk on
					const V3 D = (Q->Pos - P.Pos).Flat();
					const float L = D.Len2D();
					const float Off = L > 1.15f ? std::min(0.55f * Dt, (L - 1.f) * 0.5f) : (L < 0.85f && L > 0.01f ? -std::min(0.35f * Dt, (1.f - L) * 0.5f) : 0.f);
					const V3 To = P.Pos + D * (Off / std::max(0.01f, L));
					if (Off != 0.f && (!bHasGround || OffWalkGrid(To) || Ground.Walkable(To.X, To.Y)))
					{
						P.Pos = To;
						P.Pos.Z = GroundAt(P.Pos);
						P.Speed = std::fabs(Off) / std::max(0.001f, Dt);
						P.Pose = Off > 0.f ? EPose::Walk : EPose::Talk;
					}
				}
				return;
			}
			if (P.Partner >= 0 && P.Partner == P.MeetWith)
			{
				P.Partner = -1;
			}
			P.MeetFor = P.DoorFor = 0.f;
			P.MeetWith = -1;
			P.Pose = EPose::Walk;
		}
		if (P.BreathAt >= 0 && P.PathI > P.BreathAt)
		{
			// getting their breath back (Start): they stand a while, then go on (not in the rain)
			P.BreathFor -= Dt;
			if (P.BreathFor > 0.f && !bRain && P.PathI < (int)P.Path.size())
			{
				P.Speed = 0.f;
				return;
			}
			P.BreathAt = -1;
		}
		const float Speed = Pace(P) * P.SepPace;
		float Budget = Speed * Dt;
		P.Speed = Speed;
		bool bLine = false;
		StepAside(P, Dt);
		while (Budget > 0.f && P.PathI < (int)P.Path.size())
		{
			const FPerson::FWay& W = P.Path[P.PathI];
			V3 D = W.P - P.Pos;
			const bool bIn = W.Kind == 1;
			bLine = bIn || W.Kind == 3 || W.Kind == 4;     // along a line in 3D (stairs, a halt's stair and platform)
			if (!bLine)
			{
				D.Z = 0.f;
			}
			const float L = bLine ? D.Len() : D.Len2D();
			if (L > 0.01f)
			{
				P.Yaw = PeopleSimYawTo(P.Pos, W.P);
			}
			P.bIndoors = bIn;
			if (L <= Budget)
			{
				P.Pos = W.P;
				Budget -= L;
				if (W.Kind == 2)
				{
					// at the station: the cable car
					P.State = EState::Riding;
					P.Pose = EPose::Hidden;
					P.StateStart = Time;
					P.PathI++;
					P.bRideExternal = RideHook && P.PathI < (int)P.Path.size() && RideHook(P.Id, P.Pos, P.Path[P.PathI].P);
					Emit(EEvent::Ride, P);
					return;
				}
				if (W.Kind == 3)
				{
					// at the boarding point: the train
					BoardTrain(P);
					return;
				}
				P.PathI++;
				if (W.Kind == 4 && W.ToIsland >= 0)
				{
					P.Island = W.ToIsland;                 // walked a trail to its end (rides set it in FinishRide)
				}
				if (bDays && W.Kind == 0 && !P.bHeld && !P.bHurry && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 1)
				{
					// at a door they go in by: somebody a few steps behind bound for the same door has it held
					HoldDoor(P);
					if (P.DoorFor > 0.f)
					{
						return;
					}
				}
				if (W.BikeAct != EBikeAct::None && P.Bike >= 0)
				{
					BikeStop(P, W.BikeAct);
					if (P.Bike >= 0 && P.BikeMode > 0)
					{
						Bikes[P.Bike].Pos = P.Pos;
						Bikes[P.Bike].Yaw = P.Yaw;
					}
					return;
				}
				continue;
			}
			P.Pos = P.Pos + D * (Budget / L);
			Budget = 0.f;
		}
		if (!P.bIndoors && !bLine)
		{
			P.Pos.Z = GroundAt(P.Pos);
		}
		if (P.Bike >= 0 && P.BikeMode > 0)
		{
			Bikes[P.Bike].Pos = P.Pos;
			Bikes[P.Bike].Yaw = P.Yaw;
		}
		if (P.PathI >= (int)P.Path.size())
		{
			Arrive(P);
		}
	}

	bool FWorld::ToFreeBoarding(FPerson& P)
	{
		// somebody waits on this very boarding point already (two whose ids fell on one point, a crowd for the last train):
		// along the platform to the nearest point nobody waits on, by a boarding point, and wait there
		FPerson::FWay& W = P.Path[(size_t)P.PathI];
		const int Halt = W.RailFrom;
		if (Halt < 0 || Halt >= (int)Places.size())
		{
			return false;
		}
		auto Taken = [&](const V3& At)
		{
			for (const FPerson& Q : People)
			{
				if (Q.Id != P.Id && Q.State == EState::Waiting && Q.RailFrom == Halt && (Q.Pos - At).Len() < 0.5f)
				{
					return true;
				}
			}
			return false;
		};
		if (!Taken(W.P))
		{
			return false;
		}
		// (by a door, as people wait for a train: each boarding point and a step or two either way along the platform)
		const std::vector<int>& On = Places[(size_t)Halt].Slots;
		if (On.empty())
		{
			return false;
		}
		V3 Along = On.size() >= 2 ? (Slots[(size_t)On.back()].Pos - Slots[(size_t)On.front()].Pos).Flat() : V3();
		if (Along.Len2D() < 0.1f)
		{
			const float A = Slots[(size_t)On.front()].Yaw / 57.29578f;
			Along = V3(-std::sin(A), std::cos(A), 0.f);
		}
		Along = Along * (0.7f / Along.Len2D());
		V3 Best;
		float BestD = 8.f;
		for (const int S : On)
		{
			for (const int K : { 0, 1, -1, 2, -2 })
			{
				const V3 C = Slots[(size_t)S].Pos + Along * (float)K;
				const float D = (C - W.P).Len();
				if (D > 0.05f && D < BestD && !Taken(C))
				{
					BestD = D;
					Best = C;
				}
			}
		}
		if (BestD >= 8.f)
		{
			return false;       // (the platform full: they wait where they came up)
		}
		W.P = Best;
		return true;
	}

	void FWorld::BoardTrain(FPerson& P)
	{
		if (ToFreeBoarding(P))
		{
			return;             // (on along the platform first: Move brings them to it)
		}
		const FPerson::FWay& W = P.Path[P.PathI];
		P.bTrain = true;
		P.RailFrom = W.RailFrom;
		P.RailTo = W.RailTo;
		P.PathI++;
		P.Speed = 0.f;
		P.StateStart = Time;
		const bool bStops = P.RailFrom >= 0 && P.RailTo >= 0;
		double Doors = 0.0;
		if (!bStops || !TrainNext || !TrainNext(Places[P.RailFrom].Stop, Places[P.RailTo].Stop, Time, Doors))
		{
			// no timetable (no railway in the level): gone for the ride, as the cable car once was
			P.State = EState::Riding;
			P.Pose = EPose::Hidden;
			P.RideUntil = Time + Opt.TrainSeconds;
			Emit(EEvent::Ride, P);
			return;
		}
		// wait on the platform facing the track
		P.DoorsAt = Doors;
		P.Think = 10.f;
		P.State = EState::Waiting;
		P.Pose = EPose::Stand;
		if (P.PathI < (int)P.Path.size())
		{
			for (const int S : Places[P.RailFrom].Slots)
			{
				if ((Slots[S].Pos - P.Pos).Len() < 0.05f)
				{
					P.Yaw = Slots[S].Yaw;
				}
			}
		}
	}

	void FWorld::CatchTrainBack(FPerson& P)
	{
		// on the sea island: they leave what they do in time to walk to the halt for a train back (the one nearest the
		// time they meant to stay, never less than half of what they came for)
		if (P.Slot < 0 || P.Activity < 0 || Places[Slots[P.Slot].Place].Island != 2 || !TrainNext)
		{
			return;
		}
		const int A = RailStopOf(2), B = RailStopOf(0);
		if (A < 0 || B < 0)
		{
			return;
		}
		const float Walk = (Places[A].Portal - Slots[P.Slot].Approach).Len2D() * 1.3f / P.WalkSpeed + 90.f;
		const double Earliest = Time + Activities[P.Activity].MinMinutes * 30.0;
		bool bBest = false;
		double Best = 0.0;
		for (const double From : { P.Until + Walk - 3600.0, P.Until + Walk })
		{
			double Doors = 0.0;
			if (!TrainNext(Places[A].Stop, Places[B].Stop, From, Doors))
			{
				continue;
			}
			const double Leave = Doors - Walk - 60.0;
			if (Leave >= Earliest && (!bBest || std::fabs(Leave - P.Until) < std::fabs(Best - P.Until)))
			{
				Best = Leave;
				bBest = true;
			}
		}
		double Doors = 0.0;
		if (!bBest && TrainNext(Places[A].Stop, Places[B].Stop, Earliest + Walk, Doors))
		{
			Best = Doors - Walk - 60.0;
			bBest = true;
		}
		if (bBest && Best > Time)
		{
			P.Until = Best;
		}
	}

	bool FWorld::CycleStands(const FActivity& A) const
	{
		if (!(A.CycleRun > 0.0))
		{
			return true;
		}
		double X = std::fmod(Time - A.CycleOffset, A.CycleRun + A.CycleStand);
		X += X < 0.0 ? A.CycleRun + A.CycleStand : 0.0;
		return X >= A.CycleRun;
	}

	double FWorld::CycleStandLeft(const FActivity& A) const
	{
		if (!(A.CycleRun > 0.0))
		{
			return 0.0;
		}
		double X = std::fmod(Time - A.CycleOffset, A.CycleRun + A.CycleStand);
		X += X < 0.0 ? A.CycleRun + A.CycleStand : 0.0;
		return X >= A.CycleRun ? A.CycleRun + A.CycleStand - X : 0.0;
	}

	static long long CycleIndexAt(const FActivity& A, double Time)
	{
		return (long long)std::floor((Time - A.CycleOffset) / (A.CycleRun + A.CycleStand));
	}

	void FWorld::LatchCycles()
	{
		if (CycleGo.size() != Activities.size())
		{
			CycleActs.clear();
			for (int I = 0; I < (int)Activities.size(); I++)
			{
				if (Activities[(size_t)I].CycleRun > 0.0)
				{
					CycleActs.push_back(I);
				}
			}
			CycleSeen.assign(Activities.size(), std::numeric_limits<long long>::min());
			CycleGo.assign(Activities.size(), 0);
		}
		for (const int I : CycleActs)
		{
			const FActivity& A = Activities[(size_t)I];
			if (CycleStands(A))
			{
				CycleSeen[(size_t)I] = CycleIndexAt(A, Time);
				CycleGo[(size_t)I] = ConditionOk(A) ? 1 : 0;
			}
		}
	}

	bool FWorld::CycleGoes(const FActivity& A) const
	{
		if (!(A.CycleRun > 0.0) || CycleStands(A))
		{
			return ConditionOk(A);
		}
		const size_t I = (size_t)(&A - Activities.data());
		// the run of cycle n follows the stand of cycle n - 1
		if (I < CycleSeen.size() && CycleSeen[I] == CycleIndexAt(A, Time) - 1)
		{
			return CycleGo[I] != 0;
		}
		return ConditionOk(A);
	}

	void FWorld::Arrive(FPerson& P)
	{
		DropBike(P);
		P.Speed = 0.f;
		P.bHurry = false;
		P.Path.clear();
		P.PathI = 0;
		if (P.Activity < 0 || P.Slot < 0)
		{
			P.State = EState::Idle;
			P.Pose = EPose::Stand;
			return;
		}
		const FActivity& A = Activities[P.Activity];
		const FSlot& Sl = Slots[P.Slot];
		P.bIndoors = Roofed(Sl.Place);
		P.Until = Time + P.Minutes * 60.0;
		if (P.DutyEnd >= 0.0)
		{
			// a duty is over at its end, not as long after it as the way there took (an hour's walk to the station: an hour
			// past the shift; there late, a minute and they go)
			P.Until = std::min(P.Until, std::max(P.DutyEnd, Time + 60.0));
		}
		if (A.OnceBit >= 0)
		{
			P.OnceDone |= 1u << A.OnceBit;      // done for today (the pension is not fetched twice)
		}
		P.MeetWith = -1;
		P.MeetFor = P.DoorFor = 0.f;
		P.WatchWho = -1;
		P.WatchFor = 0.f;
		P.bHeld = false;
		if (A.bOnTime)
		{
			// the way there was a part of it: home by the duty's end (a walk begun at seven is over at half past, wherever it led)
			for (const FDuty& D : P.Duties)
			{
				if (D.Activity == A.Id)
				{
					float Left = D.To - Hour;
					Left += Left < -12.f ? 24.f : 0.f;
					P.Until = std::min(P.Until, Time + std::max(1.f, Left * 60.f) * 60.0);
				}
			}
		}
		P.StateStart = Time;
		P.WanderAt = Time + (A.bPauseSet ? A.PauseMin + (A.PauseMax - A.PauseMin) * Rand(P.Rng) : 30.0 + 60.0 * Rand(P.Rng));
		Emit(EEvent::Arrive, P);
		CatchTrainBack(P);
		if (A.bAway)
		{
			P.State = EState::Away;
			P.Pose = EPose::Hidden;
			Emit(EEvent::Away, P);
			return;
		}
		P.bCycleWait = false;
		if (A.CycleRun > 0.0)
		{
			if (!CycleStands(A))
			{
				// the ride is turning: at its gate (the slot's approach) till it stops, then onto the seat (Step, Doing)
				P.bCycleWait = true;
				P.State = EState::Doing;
				P.Pose = EPose::Stand;
				// not all on the gate's one spot: a loose line outside it, three abreast, each seat's rider at their own place in it
				{
					V3 Out = Sl.Approach - Places[(size_t)P.Place].Portal;
					Out.Z = 0.f;
					const float OutLen = Out.Len2D();
					Out = OutLen > 0.1f ? Out * (1.f / OutLen) : V3(1.f, 0.f, 0.f);
					const int N = std::max(0, Sl.Seat);
					const float Back = 0.5f + 0.75f * (float)(N / 3), Lat = 0.7f * (float)(N % 3 - 1);
					P.Pos = Sl.Approach + Out * Back + V3(-Out.Y * Lat, Out.X * Lat, 0.f);
				}
				P.Yaw = PeopleSimYawTo(P.Pos, Places[(size_t)P.Place].Portal);
				// the wait is not the go: time for the stop to come and one whole go after it
				P.Until = std::max(P.Until, Time + A.CycleRun + A.CycleStand + A.CycleRun + 2.0);
				return;
			}
			// it stands: on they get, and one whole go at least
			P.Until = std::max(P.Until, Time + CycleStandLeft(A) + A.CycleRun + 2.0);
		}
		const EPose ArrivePose = PoseAt(A, P.Slot);
		if (IsSeated(ArrivePose) || ArrivePose == EPose::Sleep || ArrivePose == EPose::Work)
		{
			P.State = EState::Settling;
			// (Work is the owner's seat at his booth: a seat like any other, sat down on with the whole SitDown clip)
			P.Transit = ArrivePose == EPose::Sleep ? LieSeconds : SitSeconds;
			P.Pos = SpotOf(P, P.Slot);
			P.Yaw = YawAt(P, P.Slot, ArrivePose);
			P.Pose = ArrivePose;
			return;
		}
		P.State = EState::Doing;
		P.Pose = PoseAt(A, P.Slot);
		P.Yaw = A.Pose == EPose::Look ? (A.bSunrise ? SunriseYaw : SunYaw) + StandTurnOf(P, P.Slot, false) : Sl.Yaw + StandTurnOf(P, P.Slot);
		if (P.Pose == EPose::Talk && P.StandI > 0 && (Sl.Pos - P.Pos).Len2D() > 0.3f)
		{
			P.Yaw = PeopleSimYawTo(P.Pos, Sl.Pos);       // (a word with whoever stands at the slot's own point: turned to it)
		}
		// on the ice, in the water: the way out goes back by a slot's way on
		P.OffGrid = Sl.Reach.empty() ? -1 : Sl.Place;
		if (A.LoopMax > 0.f && !Places[Sl.Place].Loop.empty())
		{
			// onto the ice: a moment at the kerb's spot, facing the way round
			LoopPoint(Places[Sl.Place], LoopArc(Places[Sl.Place], P.Pos), &P.Yaw);
			P.WanderAt = Time + 4.0 + 16.0 * Rand(P.Rng);
		}
		if (A.DipMax > 0.f)
		{
			// in the water so long; on the deck first (the water's full): a moment to get ready
			const bool bIn = P.Pose == EPose::Walrus;
			P.WanderAt = Time + (bIn ? A.DipMin + (A.DipMax - A.DipMin) * Rand(P.Rng) : 10.0 + 30.0 * Rand(P.Rng));
		}
		if (A.bFacePlace && (Places[(size_t)Sl.Place].Portal - P.Pos).Len2D() > 0.3f)
		{
			P.Yaw = PeopleSimYawTo(P.Pos, Places[(size_t)Sl.Place].Portal);
		}
		if (A.bGather)
		{
			// a holiday: face the stage (or the fireworks over the sea) if there is one, else the spot's way
			const FGathering* G = GatheringAt(Sl.Place);
			P.Yaw = G && G->bFace ? PeopleSimYawTo(P.Pos, G->Face) : Sl.Yaw;
		}
	}

	void FWorld::Leave(FPerson& P)
	{
		const EPose Was = P.Pose;
		P.bCycleWait = false;
		if (bPursuits)
		{
			ThingsOnLeave(P);
		}
		DropCompany(P, true);
		P.StayFor = 0.f;
		P.bStayHeld = false;
		NoteLeft(P);
		P.PrevActivity = P.Activity;
		P.PrevActivityEnd = Time;
		if (P.bOnBreak)
		{
			P.BreakAct = P.Activity;
			P.BreakEnd = Time;
		}
		// called away half way along a stretch of snow: somebody else will finish it
		DropSweep(P);
		if (P.Partner >= 0)
		{
			FPerson& Q = People[P.Partner];
			if (Q.Partner == P.Id)
			{
				Q.Partner = -1;
				if (Q.Pose == EPose::Talk)
				{
					Q.Pose = EPose::Stand;
				}
				Emit(EEvent::TalkEnd, Q, P.Id);
			}
			P.Partner = -1;
		}
		Emit(EEvent::Leave, P);
		// (Work is seated too, the owner at his booth: he gets up out of the chair before walking off)
		if (IsSeated(Was) || Was == EPose::Sleep || Was == EPose::Work)
		{
			P.State = EState::Leaving;
			P.Transit = Was == EPose::Sleep ? LieSeconds : SitSeconds;
			P.StateStart = Time;
			return;
		}
		Finish(P);
	}

	void FWorld::Finish(FPerson& P)
	{
		// they stay reserved on their slot till the next choice moves them: a stood-up person is at its approach
		if (P.Slot >= 0)
		{
			const FSlot& Sl = Slots[P.Slot];
			if (IsSeated(P.Pose) || P.Pose == EPose::Sleep || P.Pose == EPose::Work)
			{
				P.Pos = Sl.Approach;
			}
		}
		P.State = EState::Idle;
		P.Pose = EPose::Stand;
		P.Think = 0.f;
		P.bOnBreak = false;
	}

	void FWorld::NoteLeft(FPerson& P) const
	{
		if (P.Activity < 0 || P.Activity >= (int)Activities.size() || !Activities[(size_t)P.Activity].bFree || (P.Place >= 0 && P.Place == P.Home))
		{
			return;
		}
		const int K = P.RecentI % FPerson::NumRecent;
		P.RecentAct[K] = (int16_t)P.Activity;
		P.RecentPlace[K] = P.Place;
		P.RecentEnd[K] = Time;
		P.RecentI = (uint8_t)((K + 1) % FPerson::NumRecent);
	}

	float FWorld::SoonAgain(const FPerson& P, int Act, int Place) const
	{
		// had enough of it for now: a short errand (a shop, a kiosk) is not done again for three hours whatever the shop
		// (it was the best of the day all day: the pension's, the cold's pull, and they went in twenty times); anything
		// else wants a change for a couple of hours, more for the curious, less for creatures of habit, and most at the
		// very same spot (the same bench, the same corner of the square all afternoon). Twice lately: twice as much
		const FActivity& A = Activities[(size_t)Act];
		const bool bShort = A.MaxMinutes <= 20.f;
		// (a coffee or a bite out is had once a mealtime: a pensioner fond of the cafe had six coffees a day, one every two
		// and a half hours, peoplesim watch)
		const bool bMeal = A.Pose == EPose::Eat;
		const double Window = (bShort ? 3.0 : bMeal ? 4.0 : 2.0 + 1.0 * P.Curiosity) * HourS;
		float Pen = 0.f, PenSame = 0.f;
		for (int K = 0; K < FPerson::NumRecent; K++)
		{
			if (P.RecentAct[K] != Act)
			{
				continue;
			}
			const double Ago = Time - P.RecentEnd[K];
			if (Ago < 0.0 || Ago >= Window)
			{
				continue;
			}
			const float Fade = 1.f - (float)(Ago / Window);
			const float Full = bShort ? 2.2f : bMeal ? 1.2f : (0.2f + 0.45f * P.Curiosity) * (P.RecentPlace[K] == Place ? 1.f : 0.35f);
			Pen += Full * Fade;
			// and up from it only to sit down on the same bench again a minute later: hardly ever
			if (!bShort && P.RecentPlace[K] == Place && Ago < 1200.0)
			{
				PenSame += 0.9f * (1.f - (float)(Ago / 1200.0));
			}
		}
		// what is theirs above all (a like: the beekeeper and his hives, the painter and the island) wants hardly any change:
		// the hives were left half the warm Saturday for a bench (peoplesim town, "the beekeeper at the hives"). A mild like
		// (a pensioner fond of benches) hardly softens it, and up only to sit down at the same spot again stays rare for all
		// (peoplesim alive: one of them sat down 16 times on a Saturday)
		// (and a fondness for the cafe is no reason for a seventh coffee: a like is a flat +0.75 to its score, and softened
		// the penalty was gone within the hour, peoplesim watch: coffee every hour at another cafe all day)
		if (Pen > 0.f && !bShort && !bMeal)
		{
			for (const auto& L : P.Likes)
			{
				if (L.first == A.Id && L.second > 0.f)
				{
					Pen /= 1.f + 0.5f * L.second * L.second;
				}
			}
		}
		Pen += PenSame;
		return Pen;
	}

	void FWorld::Wander(FPerson& P)
	{
		// a walk: on to another spot of the same kinds (within ~200 m, or the activity's wander_m) on this side of the cable car
		if (Time < P.WanderAt)
		{
			return;
		}
		// walking with some of theirs (FormCompany, Socials): on only once they have come up
		for (const int M : P.WalkMate)
		{
			if (M >= 0 && People[(size_t)M].WalkWith == P.Id && (People[(size_t)M].Pos - P.Pos).Len2D() > 4.5f
				&& (People[(size_t)M].Pos - P.Pos).Len2D() < 60.f)
			{
				P.WanderAt = Time + 2.0;
				return;
			}
		}
		const FActivity& A = Activities[P.Activity];
		const int Island = P.Island;
		// a round: on to the next free spot of this place in its order (the ranger's round goes out and back that way)
		if (A.bRound && P.Slot >= 0)
		{
			const std::vector<int>& Round = Places[Slots[P.Slot].Place].Slots;
			const auto It = std::find(Round.begin(), Round.end(), P.Slot);
			const int N = (int)Round.size();
			for (int K = 1; It != Round.end() && K < N; K++)
			{
				const int Next = Round[(size_t)(((It - Round.begin()) + K) % N)];
				if (!Slots[Next].Free(P.Id))
				{
					continue;
				}
				P.WanderAt = Time + 1e9;
				const int Was = P.Slot;
				Reserve(P, Next);
				P.Slot = Next;
				P.Place = Slots[Next].Place;
				P.Path.clear();
				// an indoor round (the cleaner's floors, the watchman's: docs/city_night.md) goes by the room's own ways
				if (!(Places[P.Place].bIndoor && !Slots[Was].Inside.empty() && !Slots[Next].Inside.empty()
					&& Route(P, P.Pos, Was, Next, P.Path)))
				{
					// out of doors past the spots taken (K > 1), not across: by each of them in turn, so a walk keeps to
					// its trail's bends on a crowded day
					P.Path.clear();
					V3 From = P.Pos;
					for (int J = 1; J < K; J++)
					{
						const FSlot& Past = Slots[(size_t)Round[(size_t)(((It - Round.begin()) + J) % N)]];
						WayToSlot(From, Past, P.Path);
						// (by it, not onto whoever stands there: a step to its side, the side away from where they'll stand)
						if (!P.Path.empty() && !Past.Users.empty())
						{
							const float PastYaw = Past.Yaw / 57.29578f;
							for (const float Side : { -0.8f, 0.8f })
							{
								const V3 By = Past.Approach + V3(-std::sin(PastYaw), std::cos(PastYaw), 0.f) * Side;
								if (!bHasGround || OffWalkGrid(By) || Ground.Walkable(By.X, By.Y))
								{
									P.Path.back().P = V3(By.X, By.Y, Past.Approach.Z);
									break;
								}
							}
						}
						From = P.Path.empty() ? Past.Approach : P.Path.back().P;
					}
					WayToSlot(From, Slots[Next], P.Path);
				}
				EndAtStand(P, Next, P.Path);
				P.PathI = 0;
				P.Pose = EPose::Walk;
				return;
			}
		}
		// on the household's outing they walk together: everybody goes where the first of them (the lowest id at it) goes,
		// to the free spot nearest theirs, setting off a few seconds after
		const FSlot* Toward = nullptr;
		float TowardBest = 25.f;
		const bool bWithHouse = P.Home >= 0 && ((P.OutingAct == P.Activity && Weekday == P.OutingDay) || (bPursuits && A.bFamily));
		const bool bWithFriend = P.DateAct == P.Activity && Weekday == P.DateDay && P.DateWith >= 0 && P.DateWith < P.Id;
		const bool bWithPlan = P.PlanAct == P.Activity && P.PlanWith >= 0 && P.PlanWith < P.Id;     // a couple's stroll
		if (bWithHouse || bWithFriend || bWithPlan)
		{
			const FPerson* Lead = nullptr;
			auto Leads = [&](int R)
			{
				const FPerson& Q = People[R];
				if (R < P.Id && (!Lead || R < Lead->Id) && Q.Activity == P.Activity && Q.State == EState::Doing && Q.Slot >= 0
					&& Q.Island == Island && (Q.Pos - P.Pos).Len2D() < 400.f)
				{
					Lead = &Q;
				}
			};
			if (bWithHouse)
			{
				for (const int R : Places[P.Home].Residents)
				{
					Leads(R);
				}
			}
			else
			{
				Leads(bWithPlan ? P.PlanWith : P.DateWith);      // the friend they walk with
			}
			if (Lead)
			{
				Toward = &Slots[Lead->Slot];
				// (by them: at their very spot, or one a few steps from it; a family stands together, docs/people_spacing.md 4)
				if (P.Slot >= 0 && (P.Slot == Lead->Slot || (Slots[P.Slot].Approach - Toward->Approach).Len2D() < 3.f))
				{
					// with them already (or on the way to where they stand): a look every few seconds for their going on
					P.WanderAt = Time + 3.0 + 2.0 * Rand(P.Rng);
					return;
				}
			}
		}
		// only the places of the activity's kinds (or the gatherings' places); one picked at random as they come, no list
		int S = -1, Seen = 0;
		auto Look = [&](int PlI)
		{
			const FPlace& Pl = Places[PlI];
			if (Pl.bIndoor || Pl.Island != Island || (A.bGather ? GatheringAt(PlI) == nullptr : !Has(A.Places, Pl.Kind)))
			{
				return;
			}
			for (const int SI : Pl.Slots)
			{
				const FSlot& Sl = Slots[SI];
				// (a friend's spot at the weekend fair is kept for the friend the game orders there: nobody wanders onto it; nor onto
				// the bench seat the hero sits on: HoldHeroSlot)
				if (SI == P.Slot || !Sl.Free(P.Id) || Sl.bHeld || (Pl.Kind == "snow" && Sl.SnowJob < 0) || (Pl.Kind.size() == 5 && Pl.Kind == "wfair" && Sl.Kind == "friend_spot"))
				{
					continue;
				}
				if (Toward)
				{
					// (their own spot first, if it has room for one more: Reserve puts them next to them)
					const float ToThem = &Sl == Toward ? 0.f : (Sl.Approach - Toward->Approach).Len2D();
					if (ToThem < TowardBest)
					{
						TowardBest = ToThem;
						S = SI;
					}
					continue;
				}
				const float D = (Sl.Approach - P.Pos).Len2D();
				if (D > A.WanderNear && D < A.WanderFar && Rand(P.Rng) * (float)(++Seen) < 1.f)
				{
					S = SI;
				}
			}
		};
		if (A.bGather)
		{
			for (size_t GI = 0; GI < Gatherings.size(); GI++)
			{
				for (const int PlI : Gatherings[GI].Places)
				{
					// a place in two gatherings counts once
					bool bEarlier = false;
					for (size_t GJ = 0; GJ < GI && !bEarlier; GJ++)
					{
						bEarlier = std::find(Gatherings[GJ].Places.begin(), Gatherings[GJ].Places.end(), PlI) != Gatherings[GJ].Places.end();
					}
					if (!bEarlier)
					{
						Look(PlI);
					}
				}
			}
		}
		else if (Indexed == Places.size())
		{
			for (const int PlI : A.PlaceIdx)
			{
				Look(PlI);
			}
		}
		else
		{
			for (int PlI = 0; PlI < (int)Places.size(); PlI++)
			{
				Look(PlI);
			}
		}
		P.WanderAt = Time + 1e9;
		// (no room by them just now; or none nearer them than where they stand: they stay)
		if (Toward && (S < 0 || (P.Slot >= 0 && (Slots[(size_t)S].Approach - Toward->Approach).Len2D() > (Slots[(size_t)P.Slot].Approach - Toward->Approach).Len2D() - 1.f)))
		{
			P.WanderAt = Time + 10.0;
			return;
		}
		if (S < 0)
		{
			if (A.bSnow)
			{
				P.Until = std::min(P.Until, Time);   // nothing more to clear near here
			}
			return;
		}
		Reserve(P, S);
		P.Slot = S;
		P.Place = Slots[S].Place;
		P.Path.clear();
		WayToSlot(P.Pos, Slots[S], P.Path);
		EndAtStand(P, S, P.Path);
		P.PathI = 0;
		P.Pose = EPose::Walk;
	}

	// --- winter play: round the rink, the dip in the ice hole, the regulars (docs/people.md "Winter play") --------

	float FWorld::LoopArc(const FPlace& Pl, const V3& At) const
	{
		const size_t N = Pl.Loop.size();
		float Best = 1e30f, BestS = 0.f;
		for (size_t I = 0; I < N; I++)
		{
			const V3& A = Pl.Loop[I];
			const V3& B = Pl.Loop[(I + 1) % N];
			const V3 D = (B - A).Flat();
			const float L2 = D.Dot(D);
			const float T = L2 > 1e-6f ? std::max(0.f, std::min(1.f, (At - A).Flat().Dot(D) / L2)) : 0.f;
			const float Off = (A + D * T - At).Len2D();
			if (Off < Best)
			{
				Best = Off;
				BestS = Pl.LoopS[I] + T * std::sqrt(L2);
			}
		}
		return Pl.LoopLen > 0.f ? std::fmod(BestS, Pl.LoopLen) : 0.f;
	}

	V3 FWorld::LoopPoint(const FPlace& Pl, float S, float* OutYaw) const
	{
		const size_t N = Pl.Loop.size();
		if (N == 0 || Pl.LoopLen <= 0.f)
		{
			return N ? Pl.Loop[0] : V3();
		}
		S = std::fmod(S, Pl.LoopLen);
		if (S < 0.f)
		{
			S += Pl.LoopLen;
		}
		size_t I = N - 1;
		for (size_t K = 1; K < N; K++)
		{
			if (Pl.LoopS[K] > S)
			{
				I = K - 1;
				break;
			}
		}
		const V3& A = Pl.Loop[I];
		const V3& B = Pl.Loop[(I + 1) % N];
		const float Seg = (I + 1 < N ? Pl.LoopS[I + 1] : Pl.LoopLen) - Pl.LoopS[I];
		const float T = Seg > 1e-4f ? (S - Pl.LoopS[I]) / Seg : 0.f;
		if (OutYaw)
		{
			*OutYaw = PeopleSimYawTo(A, B);
		}
		return A + (B - A) * T;
	}

	EPose FWorld::PoseAt(const FActivity& A, int Slot) const
	{
		// a dip's first slot kind is the water (the activity's pose there); its others are the deck, stood on
		if (A.DipMax > 0.f && !A.Slots.empty() && Slot >= 0 && Slot < (int)Slots.size())
		{
			const FSlot& Sl = Slots[(size_t)Slot];
			const bool bFirst = A.bK && Sl.K >= 0 && !A.SlotK.empty() ? Sl.K == A.SlotK[0] : Sl.Kind == A.Slots[0];
			return bFirst ? A.Pose : EPose::Stand;
		}
		// a sitting activity at a spot outdoors with nothing to sit on (mending the nets at the net racks, stood by): they
		// stand there (they sat down on the air at a chair's height)
		if (IsSeated(A.Pose) && Slot >= 0 && Slot < (int)Slots.size() && Slots[(size_t)Slot].Height <= 0.f
			&& !Places[(size_t)Slots[(size_t)Slot].Place].bIndoor)
		{
			return EPose::Stand;
		}
		// and the other way: a standing activity at a chair indoors (waiting out the rain in the hall, whose seats are its
		// "visit" slots): they sit on it, not stand at its approach in the row behind, in whoever sits there (run.sh soak)
		if (A.Pose == EPose::Stand && Slot >= 0 && Slot < (int)Slots.size() && Slots[(size_t)Slot].Height > 0.f
			&& Slots[(size_t)Slot].Seat < 0 && Slots[(size_t)Slot].Kind != "bed" && Places[(size_t)Slots[(size_t)Slot].Place].bIndoor)
		{
			return EPose::Sit;
		}
		return A.Pose;
	}

	bool FWorld::IsRegular(const FPerson& P, const FActivity& A) const
	{
		if (A.MembersG >= 0 && !IsMember(P, A.MembersG))
		{
			return false;       // a group's own (the parents of the school's children)
		}
		if (A.Regulars <= 0.f)
		{
			return true;
		}
		for (const auto& L : P.Likes)
		{
			if (L.first == A.Id && L.second > 0.f)
			{
				return true;
			}
		}
		// the same handful every game: by who they are and what it is, more of those with its temper
		uint32_t H = 2166136261u;
		for (const char Ch : P.Key)
		{
			H = (H ^ (uint8_t)Ch) * 16777619u;
		}
		for (const char Ch : A.Id)
		{
			H = (H ^ (uint8_t)Ch) * 16777619u;
		}
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		const float U = (H & 0xFFFFFF) / 16777216.f;
		const float T = A.Trait.empty() ? 0.5f : Trait(P, A.Trait);
		return U < A.Regulars * 2.f * T;
	}

	void FWorld::Skate(FPerson& P, float Dt)
	{
		const FActivity& A = Activities[(size_t)P.Activity];
		const int PiIdx = Slots[(size_t)P.Slot].Place;
		const FPlace& Pl = Places[(size_t)PiIdx];
		const float L = Pl.LoopLen;
		if (Pl.Loop.size() < 3 || L < 1.f)
		{
			P.Speed = 0.f;
			return;
		}
		// how far B is ahead of A round the loop
		auto Ahead = [L](float From, float To)
		{
			const float D = std::fmod(To - From, L);
			return D < 0.f ? D + L : D;
		};
		if (P.LoopAt < 0.f)
		{
			// standing at their slot on the ice: a breath, a word with whoever else stands there
			P.Speed = 0.f;
			P.Pose = EPose::Skate;
			for (const int U : Slots[(size_t)P.Slot].Users)
			{
				const FPerson& Q = People[(size_t)U];
				if (U != P.Id && Q.Activity == P.Activity && Q.State == EState::Doing && Q.LoopAt < 0.f && (Q.Pos - P.Pos).Len2D() < 3.f)
				{
					P.Pose = EPose::Talk;
					if ((Q.Pos - P.Pos).Len2D() > 0.05f)
					{
						P.Yaw = PeopleSimYawTo(P.Pos, Q.Pos);
					}
				}
			}
			if (Time < P.WanderAt)
			{
				return;
			}
			// off round again: a lap or a few, then a free slot ahead to stop at
			P.LoopAt = LoopArc(Pl, P.Pos);
			P.LoopRun = 0.f;
			P.bLoopStop = false;
			const float Slow = P.Age < 12 || P.Age > 60 ? 0.8f : 1.f;
			P.LoopGo = (A.LoopMin + (A.LoopMax - A.LoopMin) * Rand(P.Rng)) * Slow;
			P.LoopLeft = L * (1.f + 3.f * Rand(P.Rng));
			// one of theirs going round already (their household, their friend): beside them
			P.SkateWith = -1;
			for (const int S : Pl.Slots)
			{
				for (const int U : Slots[(size_t)S].Users)
				{
					const FPerson& Q = People[(size_t)U];
					if (U == P.Id || P.SkateWith >= 0 || Q.Activity != P.Activity || Q.State != EState::Doing || Q.LoopAt < 0.f || Q.bLoopStop
						|| Q.SkateWith >= 0)
					{
						continue;
					}
					if ((!P.Household.empty() && Q.Household == P.Household) || P.DateWith == U || Has(P.Friends, Q.Key))
					{
						P.SkateWith = U;
					}
				}
			}
		}
		// gliding round
		const FPerson* With = P.SkateWith >= 0 && P.SkateWith < (int)People.size() ? &People[(size_t)P.SkateWith] : nullptr;
		if (With && (With->Activity != P.Activity || With->State != EState::Doing || With->LoopAt < 0.f || With->bLoopStop || With->Slot < 0
			|| Slots[(size_t)With->Slot].Place != PiIdx))
		{
			// the one they skated with stops: they stop too, at the next free slot (theirs, if there's room for two)
			With = nullptr;
			P.SkateWith = -1;
			if (!P.bLoopStop)
			{
				P.LoopLeft = 0.f;
			}
		}
		float Want = P.LoopGo;
		if (With)
		{
			// side by side: close up to them, then keep their pace
			float Gap = Ahead(P.LoopAt, With->LoopAt);
			if (Gap > L * 0.5f)
			{
				Gap -= L;
			}
			Want = std::max(0.5f, std::min(A.LoopMax * 1.15f, With->Speed + Gap * 0.7f));
			P.LoopLeft = std::max(P.LoopLeft, 6.f);
		}
		if (!P.bLoopStop && P.LoopLeft <= 0.f)
		{
			// a slot to stop at: the first free one a few metres ahead or more
			int Best = -1;
			float BestD = 1e30f;
			for (const int S : Pl.Slots)
			{
				if (!Slots[(size_t)S].Free(P.Id))
				{
					continue;
				}
				float D = Ahead(P.LoopAt, LoopArc(Pl, Slots[(size_t)S].Pos));
				if (D < 4.f)
				{
					D += L;
				}
				if (D < BestD)
				{
					BestD = D;
					Best = S;
				}
			}
			if (Best >= 0)
			{
				Reserve(P, Best);
				P.Slot = Best;
				P.bLoopStop = true;
				P.LoopLeft = BestD;
			}
			else
			{
				P.LoopLeft = L * 0.25f;     // (none: their own is always theirs, so this can't be; a quarter more)
			}
		}
		// speed up and slow down as on skates (and to a stop at the slot: v^2 = 2 a d)
		const float Acc = 1.2f;
		if (P.bLoopStop)
		{
			Want = std::min(Want, std::sqrt(std::max(0.f, 2.f * Acc * P.LoopLeft)));
		}
		P.Speed = P.Speed < Want ? std::min(Want, P.Speed + Acc * Dt) : std::max(Want, P.Speed - 2.f * Acc * Dt);
		float Step = P.Speed * Dt;
		if (P.bLoopStop)
		{
			Step = std::min(P.LoopLeft, std::max(Step, 0.3f * Dt));
		}
		P.LoopAt = std::fmod(P.LoopAt + Step, L);
		P.LoopLeft -= Step;
		P.LoopRun += Step;
		float Yaw = 0.f;
		const V3 At = LoopPoint(Pl, P.LoopAt, &Yaw);
		// a lane of their own a little in or out of the line (people pass each other; beside theirs, on the other side of
		// them), eased in after setting off and out before the stop
		float Lane = (float)((P.Id * 7) % 5 - 2) * 0.5f;
		if (With)
		{
			const float Theirs = (float)((With->Id * 7) % 5 - 2) * 0.5f;
			Lane = Theirs + (Theirs > 0.f ? -0.9f : 0.9f);
		}
		const float Ease = std::min(1.f, std::min(P.LoopRun, P.bLoopStop ? P.LoopLeft : 1e9f) / 4.f);
		const float R = Yaw * 0.01745329f;
		const V3 Out(-std::sin(R), std::cos(R), 0.f);    // (the loop's outside: its middle is on the left going round)
		P.Pos = At + Out * (Lane * Ease);
		P.Pos.Z = At.Z;
		P.Yaw = Yaw;
		P.Pose = EPose::Skate;
		if (P.bLoopStop && P.LoopLeft <= 0.02f)
		{
			// at the slot: stand a while
			P.Pos = Slots[(size_t)P.Slot].Pos;
			P.LoopAt = -1.f;
			P.Speed = 0.f;
			P.bLoopStop = false;
			P.SkateWith = -1;
			P.WanderAt = Time + A.PauseMin + (A.PauseMax - A.PauseMin) * Rand(P.Rng);
		}
	}

	void FWorld::Dip(FPerson& P)
	{
		if (Time < P.WanderAt)
		{
			return;
		}
		const FActivity& A = Activities[(size_t)P.Activity];
		const FSlot& Sl = Slots[(size_t)P.Slot];
		const FPlace& Pl = Places[(size_t)Sl.Place];
		const EPose InWater = A.Pose;
		const bool bIn = PoseAt(A, P.Slot) == InWater;
		// on the deck: in if they haven't been yet, or once more if there's time; else they rub down till they go
		// (the hour over: nobody goes in any more)
		if (!bIn && (!ConditionOk(A) || !(P.Dips == 0 || (P.Dips < 2 && P.Until - Time > 600.0 && Rand(P.Rng) < 0.5f))))
		{
			P.WanderAt = Time + 1e9;
			return;
		}
		// out: the nearest free spot on the deck; in: the nearest free place in the water
		int Best = -1;
		float BestD = 1e30f;
		for (const int S : Pl.Slots)
		{
			if (S == P.Slot || (PoseAt(A, S) == InWater) == bIn || !SlotFits(P, A, S))
			{
				continue;
			}
			const float D = (Slots[(size_t)S].Pos - P.Pos).Len2D();
			if (D < BestD)
			{
				BestD = D;
				Best = S;
			}
		}
		if (Best < 0)
		{
			P.WanderAt = Time + 15.0 + 15.0 * Rand(P.Rng);     // no room just now: a little longer where they are
			return;
		}
		const FSlot& To = Slots[(size_t)Best];
		auto Push = [&P](const V3& Pt)
		{
			FPerson::FWay W;
			W.P = Pt;
			W.Kind = 4;
			P.Path.push_back(W);
		};
		P.Path.clear();
		P.PathI = 0;
		// by the hole's edge: up out of the water onto the deck, or down into it from the deck
		if (bIn)
		{
			if (!Sl.Reach.empty())
			{
				Push(Sl.Reach.front());
			}
			P.Dips++;
			P.OffGrid = -1;
		}
		else
		{
			if (!To.Reach.empty())
			{
				Push(To.Reach.front());
			}
			// (the first dip after waiting on the deck for room in the water: the visit lasts till it's done and they're dry)
			if (P.Dips == 0)
			{
				P.Until = std::max(P.Until, Time + A.DipMax + 300.0);
			}
		}
		Push(To.Approach);
		Reserve(P, Best);
		EndAtStand(P, Best, P.Path);
		P.Slot = Best;
		P.Pose = EPose::Walk;
		P.WanderAt = Time + 1e9;
	}

	void FWorld::DropSweep(FPerson& P)
	{
		if (P.SweepT >= 0.f && SnowProgress && P.Slot >= 0 && P.Slot < (int)Slots.size() && Slots[P.Slot].SnowJob >= 0)
		{
			SnowProgress(P.Id, Slots[P.Slot].SnowJob, -1.f);
		}
		P.SweepT = -1.f;
	}

	void FWorld::Sweep(FPerson& P, float Dt)
	{
		if (P.Slot < 0)
		{
			return;
		}
		FSlot& Sl = Slots[P.Slot];
		if (Sl.SnowJob < 0)
		{
			P.SweepT = -1.f;
			P.WanderAt = Time;
			Wander(P);
			return;
		}
		if (P.SweepT < 0.f)
		{
			// take the stretch (somebody else may have it after all)
			if (SnowProgress && !SnowProgress(P.Id, Sl.SnowJob, 0.f))
			{
				Sl.SnowJob = -1;
				P.WanderAt = Time;
				Wander(P);
				return;
			}
			P.SweepT = 0.f;
			P.SweepSent = 0.f;
		}
		// the pusher's pace (the Push clip's feet: 0.36 m/s); a long stretch takes a few minutes
		const float Pace = 0.36f;
		const float L = std::max((Sl.SnowTo - Sl.Pos).Len2D(), 0.5f);
		P.SweepT = std::min(1.f, P.SweepT + Pace * Dt / L);
		V3 At = Sl.Pos + (Sl.SnowTo - Sl.Pos) * P.SweepT;
		At.Z = GroundAt(At);
		P.Pos = At;
		P.Yaw = PeopleSimYawTo(Sl.Pos, Sl.SnowTo);
		P.Pose = EPose::Shovel;
		P.Speed = Pace;
		if (P.SweepT >= 1.f || P.SweepT - P.SweepSent > 0.04f)
		{
			if (SnowProgress)
			{
				SnowProgress(P.Id, Sl.SnowJob, P.SweepT);
			}
			P.SweepSent = P.SweepT;
		}
		if (P.SweepT >= 1.f)
		{
			// done: on to the next stretch near here, if there is one
			Sl.SnowJob = -1;
			P.SweepT = -1.f;
			P.Speed = 0.f;
			P.Pose = EPose::Stand;
			P.WanderAt = Time;
			Wander(P);
		}
	}

	void FWorld::UpdateSnowSlots(const V3& Near)
	{
		if (!SnowJobs)
		{
			return;
		}
		SlotsRound.clear();     // (the snow's slots move: PickSlot's circles round the slots are worked out afresh)
		int PiIdx = FindPlace("snow_jobs");
		if (PiIdx < 0)
		{
			// one outdoor place whose slots stand for the stretches of path that want clearing now
			FPlace Pl;
			Pl.Id = "snow_jobs";
			Pl.Kind = "snow";
			Pl.Portal = Near;
			PiIdx = (int)Places.size();
			Places.push_back(Pl);
			for (int K = 0; K < 6; K++)
			{
				FSlot Sl;
				Sl.Kind = "shovel";
				Sl.K = KindId(Sl.Kind);
				Sl.Place = PiIdx;
				Sl.Pos = Sl.Approach = Sl.SnowTo = Near;
				Places[PiIdx].Slots.push_back((int)Slots.size());
				Slots.push_back(Sl);
			}
			// the index stays whole (Index ran before this place was there): its kind, the activities that go to it.
			// Without this every choice of every person looked over all the places by name from here on
			Places[PiIdx].K = KindId(Places[PiIdx].Kind);
			for (FActivity& A : Activities)
			{
				if (Has(A.Places, Places[PiIdx].Kind))
				{
					A.PlaceIdx.push_back(PiIdx);
				}
			}
			if (FlatLit.size() == Indexed)
			{
				FlatLit.resize(Places.size(), -1);
			}
			if (Indexed + 1 == Places.size())
			{
				Indexed = Places.size();
			}
		}
		FPlace& Pl = Places[PiIdx];
		std::vector<int> Held, Free;
		for (const int S : Pl.Slots)
		{
			(Slots[S].Users.empty() ? Free : Held).push_back(S);
		}
		std::vector<FSnowJob> Jobs;
		SnowJobs(Near, (int)Pl.Slots.size() + 4, Jobs);
		size_t J = 0;
		for (const int S : Free)
		{
			FSlot& Sl = Slots[S];
			Sl.SnowJob = -1;
			for (; J < Jobs.size(); J++)
			{
				const FSnowJob& Jb = Jobs[J];
				// on the valley's side only; asked once per patch (a path search each), not for every job every few seconds
				int JobIsland = -2;
				if (Jb.Job >= 0)
				{
					if ((size_t)Jb.Job >= SnowJobIsland.size())
					{
						SnowJobIsland.resize((size_t)Jb.Job + 1, -2);
					}
					JobIsland = SnowJobIsland[(size_t)Jb.Job];
				}
				if (JobIsland == -2)
				{
					JobIsland = IslandOf(Jb.From);
					if (Jb.Job >= 0)
					{
						SnowJobIsland[(size_t)Jb.Job] = (int8_t)JobIsland;
					}
				}
				bool bTaken = JobIsland != 0;
				for (const int H : Held)
				{
					bTaken |= Slots[H].SnowJob == Jb.Job;
				}
				if (!bTaken)
				{
					Sl.SnowJob = Jb.Job;
					Sl.Pos = Sl.Approach = Jb.From;
					Sl.SnowTo = Jb.To;
					Sl.Yaw = PeopleSimYawTo(Jb.From, Jb.To);
					J++;
					break;
				}
			}
		}
		if (!Jobs.empty())
		{
			Pl.Portal = Jobs[0].From;
		}
	}

	bool FWorld::TalkSpotTaken(const V3& At, int Who, int With)
	{
		// everybody drawn by the cell they stand in (or are going to stand in), built once a step when first asked
		if (TalkCellsTime != Time)
		{
			TalkCellsTime = Time;
			TalkCells.clear();
			for (const FPerson& Q : People)
			{
				if (Q.Pose == EPose::Hidden || Q.State == EState::Away || Q.State == EState::Riding)
				{
					continue;
				}
				const V3 Q1 = Q.Pos;
				const V3 Q2 = !Q.Path.empty() ? Q.Path.back().P : Q.Pos;
				TalkCells[TalkCellKey(Q1)].push_back(Q.Id);
				if (TalkCellKey(Q2) != TalkCellKey(Q1))
				{
					TalkCells[TalkCellKey(Q2)].push_back(Q.Id);
				}
			}
		}
		const int CX = (int)std::floor(At.X), CY = (int)std::floor(At.Y);
		for (int DX = -1; DX <= 1; DX++)
		{
			for (int DY = -1; DY <= 1; DY++)
			{
				const auto It = TalkCells.find(((int64_t)(CX + DX) << 32) ^ (int64_t)(uint32_t)(CY + DY));
				if (It == TalkCells.end())
				{
					continue;
				}
				for (const int I : It->second)
				{
					const FPerson& Q = People[(size_t)I];
					if (I == Who || I == With)
					{
						continue;
					}
					const V3 Q2 = !Q.Path.empty() ? Q.Path.back().P : Q.Pos;
					if (((Q.Pos - At).Len2D() < 0.55f && std::fabs(Q.Pos.Z - At.Z) < 1.2f) || ((Q2 - At).Len2D() < 0.55f && std::fabs(Q2.Z - At.Z) < 1.2f))
					{
						return true;
					}
				}
			}
		}
		return false;
	}

	void FWorld::TalkPairs()
	{
		// people who came to talk find somebody free at the same place within a few metres; friends first.
		// Everybody doing something is bucketed by place first (a town of ~900: no all-pairs scan)
		static thread_local std::vector<int> Head, Next;
		Head.assign(Places.size() + 1, -1);
		Next.assign(People.size(), -1);
		for (int I = (int)People.size() - 1; I >= 0; I--)
		{
			const FPerson& Q = People[I];
			if (Q.State == EState::Doing && Q.Partner < 0 && Q.Activity >= 0 && Q.Place >= -1 && Q.Place < (int)Places.size())
			{
				Next[I] = Head[Q.Place + 1];
				Head[Q.Place + 1] = I;
			}
		}
		for (FPerson& P : People)
		{
			if (P.State != EState::Doing || P.Partner >= 0 || P.Activity < 0 || !Activities[P.Activity].bTalk
				|| P.Place < -1 || P.Place >= (int)Places.size())
			{
				continue;
			}
			int Best = -1;
			float BestD = 1e9f;
			for (int QI = Head[P.Place + 1]; QI >= 0; QI = Next[QI])
			{
				FPerson& Q = People[QI];
				if (Q.Id == P.Id || Q.State != EState::Doing || Q.Partner >= 0)
				{
					continue;
				}
				const FActivity& QA = Activities[Q.Activity];
				const bool bFree = QA.bTalk || QA.Pose == EPose::Stand || QA.Pose == EPose::Sit;
				if (!bFree)
				{
					continue;
				}
				float D = (Q.Pos - P.Pos).Len();
				if (D >= 24.f)
				{
					continue;
				}
				if (Has(P.Friends, Q.Key))
				{
					D *= 0.5f;
				}
				if (D < 12.f && D < BestD)
				{
					BestD = D;
					Best = Q.Id;
				}
			}
			if (Best >= 0)
			{
				FPerson& Q = People[Best];
				// the one who came walks up to the other: they stand ~1 m apart facing each other, on the side they come from
				// or a little round them, where nobody stands or is going to stand (a holiday's crowd: not onto a third)
				const V3 D = (Q.Pos - P.Pos).Flat();
				const float L = D.Len();
				const bool bWalkUp = L > 1.1f && !IsSeated(P.Pose);
				V3 Up;
				if (bWalkUp)
				{
					const V3 U = D * (1.f / L);
					static const float Turns[] = { 0.f, 0.45f, -0.45f, 0.9f, -0.9f, 1.4f, -1.4f };
					bool bFound = false;
					for (const float T : Turns)
					{
						const float C = std::cos(T), Sn = std::sin(T);
						const V3 Cand = Q.Pos - V3(U.X * C - U.Y * Sn, U.X * Sn + U.Y * C, 0.f);
						if (!P.bIndoors && bHasGround && !OffWalkGrid(Cand) && !Ground.Walkable(Cand.X, Cand.Y))
						{
							continue;
						}
						// (nor onto a seat or a spot of their places that somebody may come to: the promenade's kerb seats, a
						// gathering's spots, as JoinHuddle keeps off them; whoever comes to theirs would stand in them)
						bool bSeat = false;
						for (const int Pl : { P.Place, Q.Place })
						{
							for (size_t K = 0; Pl >= 0 && K < Places[(size_t)Pl].Slots.size() && !bSeat; K++)
							{
								const FSlot& Sl = Slots[(size_t)Places[(size_t)Pl].Slots[K]];
								if (Sl.bBack || std::fabs(Sl.Pos.Z - Q.Pos.Z) > 1.f)
								{
									continue;
								}
								bSeat = (Sl.Pos - Cand).Len2D() < 0.45f;
								for (size_t J = 0; J < Sl.Stands.size() && !bSeat; J++)
								{
									bSeat = (Sl.Stands[J] - Cand).Len2D() < 0.45f;
								}
							}
						}
						if (!bSeat && !TalkSpotTaken(Cand, P.Id, Q.Id))
						{
							Up = V3(Cand.X, Cand.Y, Q.Pos.Z);
							bFound = true;
							break;
						}
					}
					if (!bFound)
					{
						continue;       // (no room by them now: another, or later)
					}
				}
				P.Partner = Q.Id;
				Q.Partner = P.Id;
				if (bWalkUp)
				{
					P.Path.clear();
					FPerson::FWay W;
					W.P = Up;
					W.Kind = P.bIndoors ? 1 : 0;
					P.Path.push_back(W);
					P.PathI = 0;
					TalkCells[TalkCellKey(Up)].push_back(P.Id);     // (taken: the next pair this step goes elsewhere)
				}
				if (!IsSeated(P.Pose))
				{
					P.Pose = EPose::Talk;
				}
				if (!IsSeated(Q.Pose))
				{
					Q.Pose = EPose::Talk;
				}
				// (whoever sits keeps the seat's facing: turned to somebody standing behind the bench they sat through its
				// back, and stayed turned so for the rest of their sitting; the head turns by itself)
				if (!IsSeated(P.Pose))
				{
					P.Yaw = PeopleSimYawTo(P.Pos, Q.Pos);
				}
				if (!IsSeated(Q.Pose))
				{
					Q.Yaw = PeopleSimYawTo(Q.Pos, P.Pos);
				}
				Emit(EEvent::TalkStart, P, Q.Id);
			}
		}
	}

	// --- counters' queues (docs/counters.md) ------------------------------------------------------------------

	bool FWorld::QueueOpenFor(int S) const
	{
		// a line fills from the front: a spot is open only when every spot before it is taken (by somebody or the hero).
		// The hero holds his place in order: wherever he stands, even at the back of an empty line, nobody new takes a
		// spot in front of him; the line fills from just behind him
		const FSlot& Sl = Slots[(size_t)S];
		if (Sl.bHeld)
		{
			return false;
		}
		if (Sl.Queue < 0)
		{
			return true;
		}
		int HeroN = -1;
		for (const int T : Queues[(size_t)Sl.Queue])
		{
			if (Slots[(size_t)T].bHeld)
			{
				HeroN = std::max(HeroN, Slots[(size_t)T].QueueN);
			}
		}
		if (Sl.QueueN < HeroN)
		{
			return false;
		}
		for (const int T : Queues[(size_t)Sl.Queue])
		{
			const FSlot& Before = Slots[(size_t)T];
			if (Before.QueueN >= Sl.QueueN)
			{
				break;
			}
			if (Before.QueueN > HeroN && Before.Users.empty())
			{
				return false;
			}
		}
		return true;
	}

	void FWorld::HoldHeroSlot(int Slot)
	{
		if (Slot >= (int)Slots.size() || (Slot >= 0 && Slots[(size_t)Slot].Queue >= 0))
		{
			Slot = -1;
		}
		if (HeroSlot >= 0 && HeroSlot != Slot && HeroSlot < (int)Slots.size() && Slots[(size_t)HeroSlot].Queue < 0)
		{
			Slots[(size_t)HeroSlot].bHeld = false;
		}
		HeroSlot = Slot;
		if (Slot >= 0)
		{
			Slots[(size_t)Slot].bHeld = true;
		}
	}

	bool FWorld::SlotTaken(int Slot) const
	{
		return Slot >= 0 && Slot < (int)Slots.size() && !Slots[(size_t)Slot].Users.empty();
	}

	int FWorld::SeatSlotNear(const V3& Front) const
	{
		// (his frame is ahead of the cushion's middle, ~0.2 m: a seat's neighbour on a bench or in a row is 0.5 m or more
		// off; no slot within 0.45 m is a seat of the game the life has none of: a booth of the diner's own, a cabin. A ride's
		// seat is carried round (Seat): the rides keep his, seat 0, apart from the residents' own. A city thing's seat (Thing)
		// is held by the thing he sits on (UPeopleLifeSubsystem::UpdateThingHolds), not by where it is)
		int Best = -1;
		float BestD2 = 0.45f * 0.45f;
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			const FSlot& Sl = Slots[(size_t)S];
			if (Sl.Height <= 0.f || Sl.Queue >= 0 || Sl.Seat >= 0 || !Sl.Thing.empty() || std::fabs(Sl.Pos.Z - Front.Z) > 0.6f)
			{
				continue;
			}
			const float DX = Sl.Pos.X - Front.X, DY = Sl.Pos.Y - Front.Y;
			const float D2 = DX * DX + DY * DY;
			if (D2 < BestD2)
			{
				BestD2 = D2;
				Best = S;
			}
		}
		return Best;
	}

	void FWorld::SetHeroAt(const V3& P, bool bOn)
	{
		HeroAt = P;
		bHeroAt = bOn;
		for (const std::vector<int>& L : Queues)
		{
			for (const int S : L)
			{
				FSlot& Sl = Slots[(size_t)S];
				Sl.bHeld = bOn && (Sl.Pos - P).Len2D() < 0.6f && std::fabs(Sl.Pos.Z - P.Z) < 1.5f;
			}
		}
	}

	void FWorld::QueueState(int Q, std::vector<int>& Out) const
	{
		Out.clear();
		if (Q < 0 || Q >= (int)Queues.size())
		{
			return;
		}
		for (const int S : Queues[(size_t)Q])
		{
			const FSlot& Sl = Slots[(size_t)S];
			int Who = Sl.bHeld ? -2 : -1;
			for (const int U : Sl.Users)
			{
				if (People[(size_t)U].Slot == S)
				{
					Who = U;
				}
			}
			Out.push_back(Who);
		}
	}

	int FWorld::NearestQueue(const V3& P, float MaxM) const
	{
		int Best = -1;
		float BestD = MaxM;
		for (int Q = 0; Q < (int)Queues.size(); Q++)
		{
			const float D = (Slots[(size_t)Queues[(size_t)Q][0]].Pos - P).Len2D();
			if (!Queues[(size_t)Q].empty() && D < BestD && std::fabs(Slots[(size_t)Queues[(size_t)Q][0]].Pos.Z - P.Z) < 3.f)
			{
				Best = Q;
				BestD = D;
			}
		}
		return Best;
	}

	int FWorld::SendToQueue(int Q, int Count)
	{
		const int Act = FindActivity("shop_town");
		if (Q < 0 || Q >= (int)Queues.size() || Act < 0)
		{
			return 0;
		}
		const V3 Front = Slots[(size_t)Queues[(size_t)Q][0]].Pos;
		int Sent = 0;
		while (Sent < Count)
		{
			// the first open spot of the line, and the nearest grown-up out and about with nothing they must do
			int Spot = -1;
			for (const int S : Queues[(size_t)Q])
			{
				if (Spot < 0 && Slots[(size_t)S].Users.empty() && QueueOpenFor(S))
				{
					Spot = S;
				}
			}
			int Who = -1;
			float BestD = 250.f;
			for (const FPerson& P : People)
			{
				bool bSleep = false;
				const bool bFree = P.bTown && P.Age >= 14 && P.State == EState::Doing && P.Activity >= 0 &&
					!Activities[(size_t)P.Activity].bStaff && Activities[(size_t)P.Activity].Id != "sleep" && P.Island == Places[(size_t)Slots[(size_t)Queues[(size_t)Q][0]].Place].Island;
				const float D = (P.Pos - Front).Len2D();
				if (bFree && D < BestD && DutyNow(P, bSleep) < 0 && (P.Slot < 0 || Slots[(size_t)P.Slot].Queue < 0))
				{
					Who = P.Id;
					BestD = D;
				}
			}
			if (Spot < 0 || Who < 0 || !Start(People[(size_t)Who], Act, Spot, 10.0, false, "counter crowd"))
			{
				break;
			}
			Sent++;
		}
		return Sent;
	}

	void FWorld::StepQueues()
	{
		// the one at the front is served for a minute or two, then goes; the ones behind wait (up to ten minutes) and step up
		// into the spot before them as soon as it is free
		for (const std::vector<int>& L : Queues)
		{
			for (size_t N = 0; N < L.size(); N++)
			{
				FSlot& Sl = Slots[(size_t)L[N]];
				int Who = -1, Coming = -1;
				for (const int U : Sl.Users)
				{
					const FPerson& Q = People[(size_t)U];
					if (Q.Slot == L[N] && Q.State == EState::Doing && Q.Path.empty())
					{
						Who = U;
					}
					else if (Q.Slot == L[N] && !Q.Path.empty() && (Q.State == EState::Going || Q.State == EState::Doing))
					{
						Coming = U;
					}
				}
				if (N > 0 && Who < 0 && Coming >= 0)
				{
					// on the way to a spot whose one ahead has meanwhile come free: they make for that one instead
					FSlot& Ahead = Slots[(size_t)L[N - 1]];
					if (Ahead.Users.empty() && !Ahead.bHeld)
					{
						FPerson& P = People[(size_t)Coming];
						Reserve(P, L[N - 1]);
						P.Slot = L[N - 1];
						P.Path.back().P = Ahead.Approach;
						QueueMoves++;
					}
					continue;
				}
				if (N == 0)
				{
					if (Who != Sl.FrontWho)
					{
						Sl.FrontWho = Who;
						Sl.FrontSince = Time;
					}
					if (Who >= 0)
					{
						FPerson& P = People[(size_t)Who];
						const double Serve = 60.0 + (double)(((uint32_t)P.Id * 2654435761u) % 90u);
						P.Until = std::min(P.Until, Sl.FrontSince + Serve);
					}
					continue;
				}
				if (Who < 0)
				{
					continue;
				}
				FPerson& P = People[(size_t)Who];
				FSlot& Ahead = Slots[(size_t)L[N - 1]];
				if (Ahead.Users.empty() && !Ahead.bHeld)
				{
					// step up: the spot ahead is theirs, a short walk within what they are doing
					Reserve(P, L[N - 1]);
					P.Slot = L[N - 1];
					P.Path.clear();
					FPerson::FWay W;
					W.P = Ahead.Approach;
					W.Kind = P.bIndoors ? 1 : 0;
					P.Path.push_back(W);
					P.PathI = 0;
					P.Pose = EPose::Walk;
					QueueMoves++;
				}
				else if (Time - P.StateStart < 600.0)
				{
					P.Until = std::max(P.Until, Time + 30.0);      // still their turn to come: they wait
				}
			}
		}
	}

	void FWorld::SyncSunDuties()
	{
		if (DutySunrise == Sunrise && DutySunset == Sunset)
		{
			return;
		}
		DutySunrise = Sunrise;
		DutySunset = Sunset;
		auto Wrap = [](float H) { return std::fmod(std::fmod(H, 24.f) + 24.f, 24.f); };
		for (FPerson& P : People)
		{
			for (FDuty& D : P.Duties)
			{
				if (D.Sun)
				{
					const float At = D.Sun == 1 ? Sunset : Sunrise;
					D.From = Wrap(At + D.Off0);
					D.To = Wrap(At + D.Off1);
				}
			}
		}
	}

	void FWorld::Step(float Dt)
	{
		if (Dt <= 0.f)
		{
			return;
		}
		Time += Dt;
		SyncSunDuties();
		LatchCycles();
		if (!Queues.empty())
		{
			StepQueues();       // (a few dozen lines of a few spots: every step, so nobody stands behind a gap)
		}
		// everybody's day is rolled once a day at 14:00 (tonight's bedtime, tomorrow's waking)
		if (PrevHour >= 0.f && PrevHour < 14.f && Hour >= 14.f)
		{
			RollDays();
		}
		PrevHour = Hour;
		// the calendar's day changed (midnight, a clock jump): what today is for everybody, and the day's plans
		if (bDays && TodayDay != DayIndex())
		{
			RollToday();
		}
		if (bPursuits && ThingsDay != DayIndex())
		{
			RollThings();
		}
		// the circles' day: whether each meets, and where in this weather
		if (bPursuits && !Circles.empty())
		{
			CirclesNow();
		}
		for (int N = 0; N < Opt.SettleBatch && SettleI < SettleQueue.size(); N++)
		{
			FPerson& P = People[SettleQueue[SettleI++]];
			if (P.State == EState::Idle && P.Activity < 0)
			{
				Think(P, true);
			}
		}
		PairTimer -= Dt;
		if (PairTimer <= 0.f)
		{
			PairTimer = 3.f;
			TalkPairs();
		}
		MeetTimer -= Dt;
		if (bDays && MeetTimer <= 0.f)
		{
			MeetTimer = 2.f;
			StreetMeets();
		}
		WatchTimer -= Dt;
		if (bPursuits && WatchTimer <= 0.f)
		{
			WatchTimer = 3.f;
			Onlookers();
		}
		MindTimer -= Dt;
		if (MindTimer <= 0.f)
		{
			MindTimer = 2.f;
			RefreshMinding();
		}
		SocialTimer -= Dt;
		if (bPursuits && SocialTimer <= 0.f)
		{
			SocialTimer = 4.f;
			Socials();
		}
		Separate();
		for (FPerson& P : People)
		{
			UpdateNeeds(P, Dt);
			switch (P.State)
			{
			case EState::Idle:
				P.Think -= Dt;
				if (P.Think <= 0.f)
				{
					Think(P);
				}
				break;
			case EState::Going:
				// what they were going to do is off now (the rink shut, the banya cold): they think again where they are, unless
				// they are already stepping onto the ice (they'll be off it again within a minute) or have their bike in hand
				// (out of doors on the ground: not on a stair's flights or in a flat, where a way has to start from a slot)
				// (and so is a chat that was over before they got to it: a long way round to a seat beside one of theirs, the
				// one it gathered round sat on for an hour waiting for them)
				if (P.Activity >= 0 && (!ConditionOk(Activities[(size_t)P.Activity]) || (Activities[(size_t)P.Activity].bHuddle && Time > P.Until + 30.0))
					&& P.Bike < 0 && P.BikeAct == EBikeAct::None
					&& P.Slot >= 0 && !P.bIndoors && P.OffGrid < 0 && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0
					&& (int)P.Path.size() - P.PathI > std::max(0, (int)Slots[(size_t)P.Slot].Reach.size() - 1))
				{
					if (P.Huddle >= 0)
					{
						DropCompany(P, false);
					}
					// (and the word they were going to have: the other talks to nobody, as Start lets go of it; kept, the
					// other's next partner had them talking to a third: run.sh unique)
					if (P.Partner >= 0 && People[(size_t)P.Partner].Partner == P.Id)
					{
						FPerson& Q = People[(size_t)P.Partner];
						Q.Partner = -1;
						Q.Pose = Q.Pose == EPose::Talk ? EPose::Stand : Q.Pose;
						Emit(EEvent::TalkEnd, Q, P.Id);
					}
					P.Partner = -1;
					Unreserve(P);
					P.Path.clear();
					P.PathI = 0;
					P.Activity = -1;
					P.Slot = -1;
					P.State = EState::Idle;
					P.Pose = EPose::Stand;
					P.Speed = 0.f;
					P.bHurry = false;
					P.BreathAt = -1;
					P.Think = 1.f + 3.f * Rand(P.Rng);
					P.Why = "called off";
					break;
				}
				if (P.bTether)
				{
					break;      // beside the one they walk with: Accompany moves them, after everybody else
				}
				Move(P, Dt);
				break;
			case EState::Waiting:
				// the timetable may move under them (the railway's clock set): look again every 10 s till the doors are near
				P.Think -= Dt;
				if (P.Think <= 0.f && P.DoorsAt - Time > 15.0)
				{
					P.Think = 10.f;
					double Doors = 0.0;
					if (TrainNext && TrainNext(Places[P.RailFrom].Stop, Places[P.RailTo].Stop, Time, Doors))
					{
						P.DoorsAt = Doors;
					}
				}
				// the doors open: in they get (a few seconds apart); should no train come in two hours, gone as without one
				if (Time >= P.DoorsAt + 2.0 + (P.Id % 7) * 2.0 || Time - P.StateStart > 7200.0)
				{
					const bool bLate = Time < P.DoorsAt;
					const double Ride = TrainRide && P.RailFrom >= 0 && P.RailTo >= 0 ? TrainRide(Places[P.RailFrom].Stop, Places[P.RailTo].Stop) : -1.0;
					P.State = EState::Riding;
					P.Pose = EPose::Hidden;
					P.StateStart = Time;
					P.RideUntil = !bLate && Ride > 0.0 ? P.DoorsAt + Ride + 3.0 + (P.Id % 5) * 2.0 : Time + Opt.TrainSeconds;
					Emit(EEvent::Ride, P);
				}
				break;
			case EState::Riding:
				if (P.bTrain)
				{
					if (Time >= P.RideUntil)
					{
						FinishRide(P);
					}
				}
				else if (P.bRideExternal ? Time - P.StateStart >= 3600.0
					: Time - P.StateStart >= (P.PathI > 0 ? P.Path[P.PathI - 1].Ride : Opt.RideSeconds))
				{
					FinishRide(P);
				}
				break;
			case EState::Settling:
				P.Transit -= Dt;
				if (P.Transit <= 0.f)
				{
					P.Transit = 0.f;
					P.State = EState::Doing;
				}
				break;
			case EState::Doing:
			{
				bool bSleep = false;
				const int Duty = DutyNow(P, bSleep);
				// a duty starts (bed, work, school): drop what they're doing
				// (a break from work: the way there, 35 min at most, the way back)
				// (an ordered activity is kept till its time is up, as Interrupt keeps it: only bed calls them off it)
				const bool bDutyCalls = Duty >= 0 && Duty != P.Activity && !(P.bOnBreak && !bSleep) && (bSleep || Time >= P.DutyBlockedUntil)
					&& (bSleep || P.Why != "ordered");
				// their group's programme is over (the session ended, the coach on to the next part): they go
				if (P.Program >= 0 && Duty != P.Activity && P.Until > Time + 20.0)
				{
					P.Until = Time + 3.0 + 15.0 * Rand(P.Rng);
				}
				// what they do is off now (the rink shut, the walruses' hour over): they finish within a minute and go
				if (!ConditionOk(Activities[(size_t)P.Activity]) && P.Until > Time + 60.0)
				{
					P.Until = Time + 5.0 + 45.0 * Rand(P.Rng);
				}
				// a stretch of snow half cleared is finished first
				const bool bMidSweep = P.SweepT >= 0.f;
				// ... and so are the few steps between two spots of a visit (PeopleBrowse.cpp): nobody turns for the door
				// in the middle of the room, off the slot's way out
				const bool bMidBrowse = Browsing(P);
				// a fair ride (an activity with "cycle"): from its gate onto the seat when it stops; nobody gets off while it turns
				const FActivity& Ride = Activities[(size_t)P.Activity];
				if (Ride.CycleRun > 0.0)
				{
					const bool bStands = CycleStands(Ride);
					if (P.bCycleWait && bStands && Time < P.Until && ConditionOk(Ride) && P.Slot >= 0)
					{
						P.bCycleWait = false;
						P.Until = std::max(P.Until, Time + CycleStandLeft(Ride) + Ride.CycleRun + 2.0);
						P.StateStart = Time;
						if (IsSeated(Ride.Pose))
						{
							P.State = EState::Settling;
							P.Transit = SitSeconds;
						}
						P.Pos = SpotOf(P, P.Slot);
						P.Yaw = YawAt(P, P.Slot, Ride.Pose);
						P.Pose = Ride.Pose;
						break;
					}
					if (!P.bCycleWait && !bStands)
					{
						if (CycleGoes(Ride))
						{
							break;      // mid-go: whatever calls them waits for the stop (a go is two minutes)
						}
						// shut while it stood (the closing hour, a shower): the ride stays at rest, so off they get
						P.Until = std::min(P.Until, Time + 3.0);
					}
				}
				const bool bGo = (Time >= P.Until && !bMidSweep && !bMidBrowse) || (bDutyCalls && !bMidBrowse) || (P.Path.empty() && !bMidSweep && Interrupt(P, Dt));
				if (bGo || P.bStayHeld)
				{
					// (held there a while more, HoldStay: they go once it is let go, even if what called them is over)
					if (P.StayFor > 0.f)
					{
						P.StayFor = std::max(0.f, P.StayFor - Dt);
						P.bStayHeld = true;
					}
					else
					{
						Leave(P);
						break;
					}
				}
				if (P.WalkWith >= 0)
				{
					break;      // walking with somebody: Accompany keeps them at their side (after everybody else)
				}
				if (!P.Path.empty())
				{
					// a step within the activity (walking up to the one they talk to, a walk's next spot)
					const EPose Keep = P.Pose;
					const float Go = ActPace(P, Activities[P.Activity]) * CompanyKeep(P) * P.SepPace;
					float Budget = Go * Dt;
					bool bLine = false;
					StepAside(P, Dt);
					while (Budget > 0.f && P.PathI < (int)P.Path.size())
					{
						V3 D = P.Path[P.PathI].P - P.Pos;
						// (along a line in 3D: indoors, a stair's flight, the ladder out of the ice hole)
						bLine = P.Path[P.PathI].Kind == 1 || P.Path[P.PathI].Kind == 4;
						if (!bLine)
						{
							D.Z = 0.f;
						}
						const float L = D.Len();
						if (L > 0.01f)
						{
							P.Yaw = PeopleSimYawTo(P.Pos, P.Path[P.PathI].P);
						}
						if (L <= Budget)
						{
							P.Pos = P.Path[P.PathI].P;
							Budget -= L;
							P.PathI++;
						}
						else
						{
							P.Pos = P.Pos + D * (Budget / L);
							Budget = 0.f;
						}
					}
					if (!P.bIndoors && !bLine)
					{
						P.Pos.Z = GroundAt(P.Pos);
					}
					P.Speed = Go;
					if (P.PathI >= (int)P.Path.size())
					{
						P.Path.clear();
						P.PathI = 0;
						P.Speed = 0.f;
						const FActivity& A = Activities[P.Activity];
						if (A.DipMax > 0.f)
						{
							// at the next slot of a dip: in the water so long, or on the deck rubbing down a few minutes
							const FSlot& At = Slots[(size_t)P.Slot];
							P.Pose = PoseAt(A, P.Slot);
							P.Yaw = At.Yaw;
							P.OffGrid = At.Reach.empty() ? -1 : At.Place;
							P.WanderAt = Time + (P.Pose == EPose::Walrus ? A.DipMin + (A.DipMax - A.DipMin) * Rand(P.Rng) : 240.0 + 360.0 * Rand(P.Rng));
						}
						else if (A.bSnow)
						{
							P.Pose = EPose::Shovel;
							P.SweepT = -1.f;
						}
						else if (A.bWander)
						{
							P.Pose = EPose::Look;
							P.Yaw = bSunUp && Rand(P.Rng) < 0.5f ? SunYaw + StandTurnOf(P, P.Slot, false) : Slots[P.Slot].Yaw + StandTurnOf(P, P.Slot);
							P.WanderAt = Time + A.PauseMin + (A.PauseMax - A.PauseMin) * Rand(P.Rng);
							// a stop on a walk is for something: by a busker, a game of chess, a painter, whoever feeds the pigeons
							// they turn to it and stay to see it (a while longer). (Two thirds of those standing for nothing on Sun
							// Square were a stroll's stops, peoplesim watch; shorter stops with nothing to see put more walkers through
							// each other, run.sh spacing, so those stay as they were)
							if (A.Pace <= 1.f && !P.bChild)
							{
								const int Sh = ShowNear(P.Pos, 15.f);
								if (Sh >= 0 && Sh != P.Id)
								{
									P.Yaw = PeopleSimYawTo(P.Pos, People[(size_t)Sh].Pos);
									P.WanderAt += 0.5 * (A.PauseMax - A.PauseMin) * (0.5 + P.Curiosity);
								}
								// in the frost nobody stands long: a look round, then on to keep warm
								if (TempC < 0.f && P.Place >= 0 && !Roofed(P.Place))
								{
									P.WanderAt = Time + (P.WanderAt - Time) * std::max(0.35, 1.0 + TempC * 0.08);
								}

							}
						}
						else if (P.Partner >= 0)
						{
							P.Pose = EPose::Talk;
							P.Yaw = PeopleSimYawTo(P.Pos, People[P.Partner].Pos);
						}
						else if (A.bStaff && ShiftArrive(P))
						{
							// at a chore's spot, or back at a post (PeopleShift.cpp)
						}
						else if (BrowseArrive(P))
						{
							// at the next spot of a visit (PeopleBrowse.cpp)
						}
						else
						{
							P.Pose = PoseAt(A, P.Slot);
						}
					}
					else
					{
						P.Pose = Keep == EPose::Talk ? EPose::Walk : Keep;
					}
					break;
				}
				if (Activities[P.Activity].bSnow)
				{
					Sweep(P, Dt);
				}
				else if (Activities[P.Activity].LoopMax > 0.f)
				{
					Skate(P, Dt);
				}
				else if (Activities[P.Activity].DipMax > 0.f)
				{
					Dip(P);
				}
				else if (Activities[P.Activity].bWander)
				{
					Wander(P);
				}
				else if (Activities[P.Activity].bStaff && Opt.Chores > 0.f && P.Slot >= 0 && Places[(size_t)Slots[(size_t)P.Slot].Place].bChores)
				{
					Shift(P);       // a room's staff: a chore now and then (PeopleShift.cpp)
				}
				else if (P.Activity == MindAct)
				{
					// their eyes on the child: turned to wherever the child has run to
					const int Kid = ChildToMind(P);
					if (Kid >= 0 && (People[(size_t)Kid].Pos - P.Pos).Len2D() > 1.f)
					{
						P.Yaw = PeopleSimYawTo(P.Pos, People[(size_t)Kid].Pos);
					}
				}
				else if (Opt.Browse > 0.f && P.Slot >= 0 && Places[(size_t)Slots[(size_t)P.Slot].Place].bWays)
				{
					Browse(P);      // a room's visitor: on to another spot now and then (PeopleBrowse.cpp)
				}
				break;
			}
			case EState::Leaving:
				P.Transit -= Dt;
				if (P.Transit <= 0.f)
				{
					P.Transit = 0.f;
					Finish(P);
				}
				break;
			case EState::Away:
			{
				bool bSleep = false;
				const int Duty = DutyNow(P, bSleep);
				// (a break from a duty taken out of the world, a bite in town: the duty waits till it ends, as in Doing; called
				// back at once they left and came back every couple of minutes, never fed; a duty with nowhere to be done just
				// now doesn't call them back, as in Doing: they went to town again and were back from it every second)
				if (P.Activity == GoneAct ? !Gone(P) : Time >= P.Until || (Duty >= 0 && Duty != P.Activity && !(P.bOnBreak && !bSleep)
					&& (bSleep || Time >= P.DutyBlockedUntil)))
				{
					if (P.bOnBreak)
					{
						P.BreakAct = P.Activity;
						P.BreakEnd = Time;
					}
					P.bOnBreak = false;
					if (P.Activity == GoneAct)
					{
						// off the train after the journey: a little hungry, a little tired, nothing worse
						for (float& Need : P.N)
						{
							Need = std::min(Need, 0.35f);
						}
					}
					// back from town: out of the way they went
					P.PrevActivity = P.Activity;
					P.PrevActivityEnd = Time;
					P.State = EState::Idle;
					P.Pose = EPose::Stand;
					P.Think = 0.f;
					if (P.Slot >= 0)
					{
						P.Pos = StandAt(P, P.Slot);
					}
					Emit(EEvent::Back, P);
				}
				break;
			}
			default:
				break;
			}
		}
		// those who walk beside somebody: where that one has got to this step (backwards: Accompany may let one go)
		for (size_t I = Walkers.size(); I-- > 0;)
		{
			if (I < Walkers.size())
			{
				Accompany(People[(size_t)Walkers[I]], Dt);
			}
		}
	}

	void FWorld::Resettle()
	{
		// a festival night already over (SetStayUp(0)) whose end lies ahead of the clock: the clock was set back before it
		// (an older save loaded), and its "morning after" would make this morning a late one, everybody worn out
		if (StayUntil <= Time && StayEnd > Time)
		{
			StayUntil = 0.0;
			StayEnd = -1e18;
		}
		SyncSunDuties();
		if (bDays)
		{
			RollToday(true);    // (a load, a clock jump: the same day gives the same day)
		}
		if (bPursuits && !Circles.empty())
		{
			for (FCircle& Ci : Circles)
			{
				Ci.NowDay = INT_MIN;    // (the circles' day again, as at this hour)
			}
			CirclesNow();
		}
		for (FSlot& S : Slots)
		{
			S.Users.clear();
			S.Blocked = 0;
		}
		Walkers.clear();
		for (FPerson& P : People)
		{
			DropSweep(P);
			P.Path.clear();
			P.PathI = 0;
			P.Partner = -1;
			P.MeetWith = -1;
			P.MeetFor = P.DoorFor = 0.f;
			P.WatchWho = -1;
			P.WatchFor = 0.f;
			P.IntentAct = -1;
			P.MeetAgainAt = -1e18;
			P.bHeld = false;
			P.Activity = -1;
			P.Slot = -1;
			// (the slots' users were cleared above: what they held is let go of with them. Kept, a townsperson waiting in
			// SettleQueue held a slot that didn't list them for as many steps: run.sh unique, docs/audits/people-spacing/twin_body.md)
			P.Reserved = -1;
			P.StandI = -1;
			P.State = EState::Idle;
			P.bTrain = false;
			P.bRideExternal = false;
			P.Bike = -1;
			P.BikeMode = 0;
			P.BikeAct = EBikeAct::None;
			P.OffGrid = -1;
			P.LoopAt = -1.f;
			P.bLoopStop = false;
			P.SkateWith = -1;
			P.Speed = 0.f;
			// (company and gatherings: begun anew)
			P.WalkWith = P.CompanyCall = P.Huddle = -1;
			P.bStood = false;
			P.WalkMate[0] = P.WalkMate[1] = -1;
			P.bTether = false;
			P.HuddleN = 0;
			P.SocialAgainAt = -1e18;
			// times on the old clock: after a jump back (an older save loaded) they would lie in the future, a blocked duty
			// staying blocked and what they last left staying "just now" for as long as the jump
			P.DutyBlockedUntil = -1e18;
			P.PrevActivity = -1;
			P.PrevActivityEnd = -1e18;
			for (int K = 0; K < FPerson::NumRecent; K++)
			{
				P.RecentAct[K] = -1;
				P.RecentEnd[K] = -1e18;
			}
			P.BreakAct = -1;
			P.BreakEnd = -1e18;
			// (a break asked for as they got up from their work before the load: not the first thing they do after it)
			P.bBreak = false;
			P.UnmetNeed = -1;
			P.UnmetUntil = -1e18;
			// how tired and hungry they'd be at this hour
			float Awake = Hour - WakeOf(P);
			if (Awake < 0.f)
			{
				Awake += 24.f;
			}
			P.N[(int)ENeed::Tired] = Clamp01(Awake * 0.055f);
			if (InHours(BedOf(P), WakeOf(P), Hour))
			{
				// in bed at this hour: as tired as they went to bed, less what they have slept off since (counted as awake
				// since yesterday's waking they were all worn out an hour before getting up, and stayed so the whole day:
				// off their work again and again to rest)
				float Day = BedOf(P) - WakeOf(P), Slept = Hour - BedOf(P);
				Day += Day < 0.f ? 24.f : 0.f;
				Slept += Slept < 0.f ? 24.f : 0.f;
				P.N[(int)ENeed::Tired] = Clamp01(Clamp01(Day * 0.055f) - Slept * 0.16f);
			}
			const float SinceMeal = std::fmod(Awake + 24.f, 5.f);
			P.N[(int)ENeed::Hunger] = Clamp01(0.1f + SinceMeal * 0.15f);
			if (P.Home >= 0)
			{
				P.Pos = Places[P.Home].Portal;
				P.Island = std::max(0, Places[P.Home].Island);
			}
		}
		// the bikes back in their entrances (one the player has or left somewhere stays)
		for (FBike& B : Bikes)
		{
			B.Rider = -1;
			if (!B.bHeld && B.Pos.Len2D() > 0.f && !B.Stair.empty())
			{
				B.Pos = B.Home;
				B.Yaw = B.HomeYaw;
			}
		}
		SettleQueue.clear();
		SettleI = 0;
		for (FPerson& P : People)
		{
			if (P.bTown && Opt.SettleBatch > 0)
			{
				// placed over the next steps (a few hundred decisions at once is a long frame): unseen and still till then
				P.Pose = EPose::Hidden;
				P.Think = 1e9f;
				SettleQueue.push_back(P.Id);
				continue;
			}
			Think(P, true);
		}
		TalkPairs();
	}

	void FWorld::NewGame()
	{
		Resettle();
		for (FPerson& P : People)
		{
			const int A = FindActivity(P.StartActivity);
			if (A < 0)
			{
				continue;
			}
			bool bSleep = false;
			const int Duty = DutyNow(P, bSleep);
			float Minutes = 0.f;
			Unreserve(P);
			P.Slot = -1;
			const int S = PickSlot(P, Activities[A], Minutes);
			if (S < 0)
			{
				continue;
			}
			if (Duty == A)
			{
				Think(P, true);
				continue;
			}
			Minutes = P.StartMinutes[0] + (P.StartMinutes[1] - P.StartMinutes[0]) * Rand(P.Rng);
			Start(P, A, S, Minutes, true, "the club scene");
		}
	}

	bool FWorld::Order(int Person, const std::string& Activity, const std::string& PlaceId, const V3* Near)
	{
		if (Person < 0 || Person >= (int)People.size())
		{
			return false;
		}
		const int A = FindActivity(Activity);
		if (A < 0)
		{
			return false;
		}
		FPerson& P = People[Person];
		int Best = -1;
		float BestD = 1e30f;
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			if (!PlaceId.empty() && Places[Slots[S].Place].Id != PlaceId)
			{
				continue;
			}
			if (!SlotFits(P, Activities[A], S) && !(Activity == "sleep" && S == P.BedSlot))
			{
				continue;
			}
			const float D = (Slots[S].Approach - (Near ? *Near : Where(P))).Len2D() - (Slots[S].Tag == P.ClubSeat ? 1000.f : 0.f);
			if (D < BestD)
			{
				BestD = D;
				Best = S;
			}
		}
		if (Best < 0)
		{
			return false;
		}
		const FActivity& Act = Activities[A];
		return Start(P, A, Best, (Act.MinMinutes + Act.MaxMinutes) * 0.5f, false, "ordered");
	}

	void FWorld::HoldWalk(int Person, float Seconds)
	{
		if (Person >= 0 && Person < (int)People.size())
		{
			People[(size_t)Person].HoldFor = Seconds > 0.f ? Seconds : 0.f;
		}
	}

	void FWorld::HoldStay(int Person, float Seconds)
	{
		if (Person >= 0 && Person < (int)People.size())
		{
			People[(size_t)Person].StayFor = Seconds > 0.f ? Seconds : 0.f;
		}
	}

	bool FWorld::OrderBeside(int Person, const V3& Pos, float MaxDist, double Minutes)
	{
		if (Person < 0 || Person >= (int)People.size())
		{
			return false;
		}
		FPerson& P = People[Person];
		int BestSlot = -1, BestAct = -1;
		float BestD = MaxDist;
		for (int S = 0; S < (int)Slots.size(); S++)
		{
			const FSlot& Sl = Slots[S];
			if (Sl.Height <= 0.f || !Sl.Free(Person))
			{
				continue;
			}
			const float D = (Sl.Pos - Pos).Len();
			if (D >= BestD || D < 0.35f)
			{
				continue;
			}
			for (int A = 0; A < (int)Activities.size(); A++)
			{
				// something they sit at there (ULyudFriends waits for them to sit): a walk fitted a bench first (no slot kinds
				// of its own), and they came up, stood, and walked on to its next spot; nor one off now (out of its season), a
				// gathering's, a plan's (the chess board) or one that goes away
				const FActivity& Act = Activities[A];
				if (Act.Id == "sleep" || PoseAt(Act, S) != EPose::Sit || Act.bWander || Act.bGather || Act.bPlan || Act.bAway || !ConditionOk(Act))
				{
					continue;
				}
				if (SlotFits(P, Act, S))
				{
					BestSlot = S;
					BestAct = A;
					BestD = D;
					break;
				}
			}
		}
		return BestSlot >= 0 && Start(P, BestAct, BestSlot, Minutes, false, "sits with the player");
	}

	float BikeActSeconds(EBikeAct A)
	{
		switch (A)
		{
		case EBikeAct::Take: return 2.f;
		case EBikeAct::Mount: return 1.8f;
		case EBikeAct::Dismount: return 1.5f;
		case EBikeAct::Park: return 1.6f;
		case EBikeAct::TakeMount: return 3.6f;
		default: return 0.f;
		}
	}

	int FWorld::AddBike(const std::string& Id, const std::string& Stair, const V3& Pos, float Yaw)
	{
		FBike B;
		B.Id = Id;
		B.Stair = Stair;
		B.Home = B.Pos = Pos;
		B.HomeYaw = B.Yaw = Yaw;
		Bikes.push_back(B);
		return (int)Bikes.size() - 1;
	}

	void FWorld::AssignBikes()
	{
		std::vector<std::string> Has;
		for (FBike& B : Bikes)
		{
			B.Owner.clear();
		}
		for (FBike& B : Bikes)
		{
			if (B.Stair.empty())
			{
				continue;
			}
			// the households up this stair, the first that has a grown-up who'd ride and no bike yet
			for (const FPerson& P : People)
			{
				if (P.Home < 0 || P.bChild || P.Age > 76 || Places[P.Home].Stair != B.Stair
					|| std::find(Has.begin(), Has.end(), P.Household) != Has.end())
				{
					continue;
				}
				B.Owner = P.Household;
				Has.push_back(P.Household);
				break;
			}
		}
	}

	void FWorld::SetBikeHeld(int Bike, bool bHeld, const V3& Pos, float Yaw)
	{
		if (Bike < 0 || Bike >= (int)Bikes.size())
		{
			return;
		}
		FBike& B = Bikes[Bike];
		if (bHeld && B.Rider >= 0)
		{
			// taken from under its owner's nose (before they got to it): they go on foot
			FPerson& P = People[B.Rider];
			if (P.Bike == Bike)
			{
				for (FPerson::FWay& W : P.Path)
				{
					W.Bike = 0;
					W.BikeAct = EBikeAct::None;
				}
				P.Bike = -1;
				P.BikeMode = 0;
				P.BikeAct = EBikeAct::None;
			}
			B.Rider = -1;
		}
		B.bHeld = bHeld;
		B.Pos = Pos;
		B.Yaw = Yaw;
	}

	void FWorld::DropBike(FPerson& P)
	{
		if (P.Bike < 0)
		{
			return;
		}
		FBike& B = Bikes[P.Bike];
		if (P.BikeMode > 0)
		{
			B.Pos = P.Pos;
			B.Yaw = P.Yaw;
		}
		B.Rider = -1;
		P.Bike = -1;
		P.BikeMode = 0;
		P.BikeAct = EBikeAct::None;
	}

	void FWorld::BikeStop(FPerson& P, EBikeAct Act)
	{
		FBike& B = Bikes[P.Bike];
		switch (Act)
		{
		case EBikeAct::Take: P.BikeMode = 1; P.Yaw = B.Yaw; break;
		case EBikeAct::TakeMount: P.BikeMode = 2; P.Yaw = B.Yaw; break;
		case EBikeAct::Mount: P.BikeMode = 2; break;
		case EBikeAct::Dismount: P.BikeMode = 1; break;
		case EBikeAct::Park:
			// in its place in the entrance as it always stands, else facing the way they came
			if ((P.Pos - B.Home).Len() < 0.05f)
			{
				B.Pos = B.Home;
				B.Yaw = B.HomeYaw;
			}
			else
			{
				B.Pos = P.Pos;
				B.Yaw = P.Yaw;
			}
			break;
		default: break;
		}
		P.BikeAct = Act;
		P.BikeActStart = Time;
		P.BikeActUntil = Time + BikeActSeconds(Act);
	}

	void FWorld::PlanBike(FPerson& P)
	{
		DropBike(P);
		if (P.bChild || P.Age > 76 || P.Path.empty() || Bikes.empty())
		{
			return;
		}
		int Bi = -1;
		for (int I = 0; I < (int)Bikes.size() && Bi < 0; I++)
		{
			const FBike& B = Bikes[I];
			if (!B.Owner.empty() && B.Owner == P.Household && B.Rider < 0 && !B.bHeld)
			{
				Bi = I;
			}
		}
		if (Bi < 0)
		{
			return;
		}
		// on the valley's ground only (no cable car, no train), and far enough
		int First = -1, Last = -1;
		for (int I = 0; I < (int)P.Path.size(); I++)
		{
			if (P.Path[I].Kind >= 2)
			{
				return;
			}
			if (P.Path[I].Kind == 0)
			{
				if (First < 0)
				{
					First = I;
				}
				else if (Last != I - 1)
				{
					return;          // out, in and out again: not a single stretch
				}
				Last = I;
			}
		}
		if (First < 0 || Last <= First)
		{
			return;
		}
		float L = 0.f;
		for (int I = First + 1; I <= Last; I++)
		{
			L += (P.Path[I].P - P.Path[I - 1].P).Len2D();
		}
		if (L < MinBikeWay)
		{
			return;
		}
		FBike& Bk = Bikes[Bi];
		const bool bAtHome = (Bk.Pos - Bk.Home).Len() < 0.05f && !Bk.Stair.empty();
		int TakeAt = -1;
		const V3 Start = First > 0 ? P.Path[First - 1].P : P.Pos;
		if (bAtHome)
		{
			for (int I = 0; I < First; I++)
			{
				if ((P.Path[I].P - Bk.Home).Len() < 0.05f)
				{
					TakeAt = I;
					break;
				}
			}
			if (TakeAt < 0)
			{
				return;              // not setting off by its stair
			}
		}
		else if ((Bk.Pos - Start).Len2D() > 25.f)
		{
			return;
		}
		int HomeAt = -1;
		for (int I = Last + 1; I < (int)P.Path.size() && !Bk.Stair.empty(); I++)
		{
			if ((P.Path[I].P - Bk.Home).Len() < 0.05f)
			{
				HomeAt = I;
				break;
			}
		}
		std::vector<FPerson::FWay> Out;
		auto Copy = [&](int I, uint8_t Bike)
		{
			Out.push_back(P.Path[I]);
			Out.back().Bike = Bike;
		};
		if (TakeAt >= 0)
		{
			// down the stair to the bike, out of the door with it, on outside
			for (int I = 0; I <= TakeAt; I++)
			{
				Copy(I, 0);
			}
			Out.back().BikeAct = EBikeAct::Take;
			for (int I = TakeAt + 1; I < First; I++)
			{
				Copy(I, 1);
			}
			if (Out.back().BikeAct == EBikeAct::Take)
			{
				Out.back().BikeAct = EBikeAct::TakeMount;
			}
			else
			{
				Out.back().BikeAct = EBikeAct::Mount;
			}
		}
		else
		{
			for (int I = 0; I < First; I++)
			{
				Copy(I, 0);
			}
			FPerson::FWay W;
			W.P = Bk.Pos;
			W.BikeAct = EBikeAct::TakeMount;
			Out.push_back(W);
		}
		// riding, off a few metres short of the goal
		const V3 Goal = P.Path[Last].P;
		int D = First;
		for (int I = First; I < Last; I++)
		{
			if ((P.Path[I].P - Goal).Len2D() >= 4.f)
			{
				D = I;
			}
		}
		for (int I = First; I <= D; I++)
		{
			Copy(I, 2);
		}
		Out.back().BikeAct = EBikeAct::Dismount;
		if (HomeAt >= 0)
		{
			// home: led in through the door to its place
			for (int I = D + 1; I <= HomeAt; I++)
			{
				Copy(I, 1);
			}
			Out.back().BikeAct = EBikeAct::Park;
			for (int I = HomeAt + 1; I < (int)P.Path.size(); I++)
			{
				Copy(I, 0);
			}
		}
		else
		{
			// left on its stand beside the way, a step short of the door
			const V3 From = P.Path[D].P;
			V3 Dir = (Goal - From).Flat();
			Dir = Dir.Len2D() > 0.1f ? Dir.Norm() : V3(1.f, 0.f, 0.f);
			const V3 Right(-Dir.Y, Dir.X, 0.f);
			V3 Spot = Goal - Dir * 1.6f + Right * 1.3f;
			Spot.Z = GroundAt(Spot);
			FPerson::FWay W;
			W.P = Spot;
			W.Bike = 1;
			W.BikeAct = EBikeAct::Park;
			Out.push_back(W);
			for (int I = D + 1; I < (int)P.Path.size(); I++)
			{
				Copy(I, 0);
			}
		}
		P.Path = Out;
		P.PathI = 0;
		P.Bike = Bi;
		P.BikeMode = 0;
		Bk.Rider = P.Id;
	}

	float FWorld::Ground_Z(const V3& P) const
	{
		return GroundAt(P);
	}

	std::string FWorld::Describe(int Id) const
	{
		if (Id < 0 || Id >= (int)People.size())
		{
			return "no such person";
		}
		const FPerson& P = People[Id];
		char Buf[512];
		std::snprintf(Buf, sizeof Buf, "%s (%d, %s) %s %s at %s/%s pose %s pos %.1f %.1f %.1f home %s | ", P.Key.c_str(), P.Age,
			P.Occupation.c_str(), StateName(P.State), P.Activity >= 0 ? Activities[P.Activity].Id.c_str() : "-",
			P.Place >= 0 ? Places[P.Place].Id.c_str() : "-", P.Slot >= 0 ? Slots[P.Slot].Kind.c_str() : "-", PoseName(P.Pose),
			P.Pos.X, P.Pos.Y, P.Pos.Z, P.Home >= 0 ? Places[P.Home].Id.c_str() : "none");
		std::string S = Buf;
		for (int N = 0; N < NumNeeds; N++)
		{
			std::snprintf(Buf, sizeof Buf, "%s %.2f ", NeedName((ENeed)N), P.N[N]);
			S += Buf;
		}
		S += "| " + P.Why;
		return S;
	}

	std::string FWorld::Scores(int Id) const
	{
		std::string S;
		if (Id < 0 || Id >= (int)People.size())
		{
			return S;
		}
		char Buf[96];
		for (const FActivity& A : Activities)
		{
			int Slot = -1;
			const float Sc = Score(People[Id], A, Slot);
			if (Sc > -1e8f)
			{
				std::snprintf(Buf, sizeof Buf, "%s %.2f ", A.Id.c_str(), Sc);
				S += Buf;
			}
		}
		return S;
	}

	std::string FWorld::Report() const
	{
		std::string S;
		char Buf[64];
		std::snprintf(Buf, sizeof Buf, "%02d:%02d ", (int)Hour, (int)(std::fmod(Hour, 1.f) * 60.f));
		S = Buf;
		// the story's people one by one; the townsfolk counted by what they do (there are hundreds)
		std::vector<std::pair<std::string, int>> TownActs;
		int NTown = 0;
		for (const FPerson& P : People)
		{
			const std::string Act = P.Activity >= 0 ? Activities[P.Activity].Id : std::string("-");
			if (!P.bTown)
			{
				S += P.Key + "=" + Act + "/" + StateName(P.State) + " ";
				continue;
			}
			NTown++;
			auto It = std::find_if(TownActs.begin(), TownActs.end(), [&](const std::pair<std::string, int>& E) { return E.first == Act; });
			if (It == TownActs.end())
			{
				TownActs.emplace_back(Act, 1);
			}
			else
			{
				It->second++;
			}
		}
		if (NTown > 0)
		{
			std::sort(TownActs.begin(), TownActs.end(), [](const std::pair<std::string, int>& A, const std::pair<std::string, int>& B) { return A.second > B.second; });
			S += "| townsfolk " + std::to_string(NTown) + ":";
			for (const auto& E : TownActs)
			{
				S += " " + E.first + " " + std::to_string(E.second);
			}
		}
		return S;
	}
}

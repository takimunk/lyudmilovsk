// The pursuits of the people's life (docs/town_pursuits.md): what people set out to do by themselves, over more than
// one step, and with things in their hands. Part of LyudPeople::FWorld (PeopleSim.h), in plain C++ like the rest of it,
// so tools/peoplesim runs it outside the engine.
//
//  - Things (FWorld::Things, FPerson::Things): bread for the birds, a library book, flowers, a catch, the allotment's
//    harvest, a sweet from the fair. An activity gives one ("gives"), needs one ("needs"), uses one up ("uses") or is
//    liked more with one in hand ("with"). Whoever wants to do what needs a thing they have not got goes for it first
//    (FWorld::Think: the errand with "get" that gives it), and keeps the want in mind for a few hours (IntentAct): the
//    baker's, then the pond and the ducks. A library book is read on a bench and at home, is due back in a week or
//    three or once read, and is changed for another at the library.
//  - Circles (FWorld::Circles, circles.json): a handful of people who meet every week at the same place for the same
//    thing (the anglers on the pier at Saturday's dawn, the knitters at the pond, the painters, the young
//    naturalists, the guitar at the bonfire). A meeting works as a date does (FWorld::MeetNow gives 4).
//  - Onlookers (FWorld::Onlookers): whoever passes somebody at something worth a look (chess on a bench, an angler, a
//    painter, a kite, the birds fed) with time on their hands stops for a while to watch; children more.
//
// What people carry is not saved: when the world begins everybody has what they would have by then (RollThings, from
// the calendar's day and who they are), as the days are worked out (PeopleDays.cpp).
//
// Cost: the things are a few bytes a person and a few compares in Score; RollThings once a day; Onlookers every three
// seconds over those out walking and those at something that draws (a few hundred by a few dozen at most).
#include "PeopleSim.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace LyudPeople
{
	namespace
	{
		uint32_t PursuitMix(uint32_t A, uint32_t B, uint32_t C = 0x9e3779b9u)
		{
			uint32_t H = A * 2654435761u ^ (B + 0x7f4a7c15u) * 2246822519u ^ C * 3266489917u;
			H ^= H >> 15;
			H *= 2246822519u;
			H ^= H >> 13;
			H *= 3266489917u;
			H ^= H >> 16;
			return H;
		}

		/** 0 .. 1 */
		float PursuitUnit(uint32_t H) { return (float)(H >> 8) / 16777216.f; }

		// with time on their hands: not on the way to what is on only for a while (the kvass barrel on a hot day, the yard's
		// dominoes), to a line, to an errand or to what is done once a day
		bool PursuitIdle(const FWorld& W, const FPerson& P)
		{
			const FActivity& A = W.Activities[(size_t)P.Activity];
			return A.WhenId < 0 && !A.bGet && !A.bOnce && !A.bGather && !(P.Slot >= 0 && W.Slots[(size_t)P.Slot].Queue >= 0);
		}

		bool PursuitLikes(const FPerson& P, const std::string& Activity)
		{
			for (const auto& L : P.Likes)
			{
				if (L.first == Activity && L.second > 0.f)
				{
					return true;
				}
			}
			return false;
		}
	}

	int FWorld::ThingId(const std::string& Name, bool bAdd)
	{
		if (Name.empty())
		{
			return -1;
		}
		for (int I = 0; I < (int)Things.size(); I++)
		{
			if (Things[(size_t)I].Id == Name)
			{
				return I;
			}
		}
		if (!bAdd || (int)Things.size() >= FPerson::MaxThings)
		{
			return -1;
		}
		FThing T;
		T.Id = Name;
		Things.push_back(T);
		return (int)Things.size() - 1;
	}

	int FWorld::HasThing(int Person, const std::string& Name) const
	{
		if (Person < 0 || Person >= (int)People.size())
		{
			return 0;
		}
		for (int I = 0; I < (int)Things.size(); I++)
		{
			if (Things[(size_t)I].Id == Name)
			{
				return People[(size_t)Person].Things[I];
			}
		}
		return 0;
	}

	bool FWorld::ThingDue(const FPerson& P, int Thing) const
	{
		if (Thing < 0 || Thing >= (int)Things.size() || !P.Things[Thing])
		{
			return false;
		}
		const FThing& T = Things[(size_t)Thing];
		if (T.DoneMinutes > 0 && P.ThingUse[Thing] >= T.DoneMinutes)
		{
			return true;
		}
		if (T.DueMin <= 0)
		{
			return false;
		}
		const int Due = T.DueMin + (T.DueMax > T.DueMin ? (int)(P.ThingTag[Thing] % (uint32_t)(T.DueMax - T.DueMin + 1)) : 0);
		return DayIndex() - P.ThingDay[Thing] >= Due;
	}

	void FWorld::GiveThing(FPerson& P, int Thing, int N)
	{
		if (Thing < 0 || Thing >= (int)Things.size() || N <= 0)
		{
			return;
		}
		const bool bNew = P.Things[Thing] == 0;
		P.Things[Thing] = (uint8_t)std::min(Things[(size_t)Thing].Max, P.Things[Thing] + N);
		P.ThingDay[Thing] = DayIndex();
		if (bNew)
		{
			P.ThingTag[Thing] = (uint16_t)(PursuitMix((uint32_t)P.Id, (uint32_t)Thing, (uint32_t)(int64_t)(Time / 60.0)) >> 9);
			P.ThingUse[Thing] = 0;
		}
		Gots++;
		Events.push_back({ EEvent::Got, P.Id, Thing, P.Place });
	}

	void FWorld::TakeThing(FPerson& P, int Thing, int N)
	{
		if (Thing < 0 || Thing >= (int)Things.size() || !P.Things[Thing])
		{
			return;
		}
		P.Things[Thing] = (uint8_t)std::max(0, P.Things[Thing] - N);
		Useds++;
		Events.push_back({ EEvent::Used, P.Id, Thing, P.Place });
	}

	void FWorld::ThingsOnLeave(FPerson& P)
	{
		if (P.Activity < 0 || P.Activity >= (int)Activities.size() || P.State != EState::Doing)
		{
			return;
		}
		const FActivity& A = Activities[(size_t)P.Activity];
		if (P.IntentAct == P.Activity)
		{
			P.IntentAct = -1;       // done what they set out to do
		}
		if (A.NeedsThing < 0 && A.UsesThing < 0 && A.GivesThing < 0 && A.WithThing < 0)
		{
			return;
		}
		// (a walk's StateStart moves on with every spot: a walk left is a walk walked)
		const double Did = A.bWander ? 600.0 : Time - P.StateStart;
		if (Did < 60.0)
		{
			return;     // called away before anything came of it
		}
		if (A.WithThing >= 0 && P.Things[A.WithThing])
		{
			// time spent with it (a book read)
			P.ThingUse[A.WithThing] = (uint16_t)std::min(60000.0, P.ThingUse[A.WithThing] + Did / 60.0);
		}
		if (A.UsesThing >= 0 && P.Things[A.UsesThing])
		{
			TakeThing(P, A.UsesThing, 1);
		}
		if (A.GivesThing >= 0 && (A.GivesLikes.empty() || PursuitLikes(P, A.GivesLikes))
			&& P.Things[A.GivesThing] < Things[(size_t)A.GivesThing].Max
			&& PursuitUnit(PursuitMix((uint32_t)P.Id, (uint32_t)P.Activity, (uint32_t)(int64_t)(Time / 60.0))) < A.GivesChance)
		{
			GiveThing(P, A.GivesThing, A.GivesN);
		}
	}

	void FWorld::RollThings()
	{
		const int Day = DayIndex();
		const bool bJump = ThingsDay != INT_MIN && (Day < ThingsDay || Day > ThingsDay + 1);
		ThingsDay = Day;
		if (Things.empty())
		{
			return;
		}
		// what went stale is gone (yesterday's bread, the flowers), and a want nobody got round to
		for (FPerson& P : People)
		{
			for (int T = 0; T < (int)Things.size(); T++)
			{
				if (P.Things[T] && Things[(size_t)T].Keep > 0 && (Day - P.ThingDay[T] >= Things[(size_t)T].Keep || Day < P.ThingDay[T]))
				{
					P.Things[T] = 0;
				}
			}
		}
		// what the household's outing needs they take from home on its day (crumbs for the birds on Sunday at noon: nobody
		// sends the whole family round by the baker's)
		const auto FromHome = [this, Day]()
		{
			for (FPerson& P : People)
			{
				const int T = P.OutingAct >= 0 && Weekday == P.OutingDay ? Activities[(size_t)P.OutingAct].NeedsThing : -1;
				if (T >= 0 && T < (int)Things.size() && !P.Things[T])
				{
					P.Things[T] = 1;
					P.ThingDay[T] = Day;
					P.ThingUse[T] = 0;
				}
			}
		};
		if (bThingsSeeded && !bJump)
		{
			FromHome();
			return;
		}
		// the world begins (a new game, a load, the calendar set to another day): everybody has what they would have by now,
		// worked out from the day and who they are (the library's regulars a book borrowed some days ago and partly read,
		// those who feed the birds a crust)
		bThingsSeeded = true;
		for (FPerson& P : People)
		{
			if (!P.bTown || P.StayCycle > 0 || P.Home < 0)
			{
				continue;
			}
			for (int T = 0; T < (int)Things.size(); T++)
			{
				const FThing& Th = Things[(size_t)T];
				P.Things[T] = 0;
				if (Th.Seed <= 0.f)
				{
					continue;
				}
				// whoever one of its errands is for (by age, by its regulars); with seed_likes, whoever likes that activity
				bool bCould = false;
				if (!Th.SeedLikes.empty())
				{
					bCould = PursuitLikes(P, Th.SeedLikes);
				}
				else
				{
					for (const FActivity& A : Activities)
					{
						bCould |= A.bGet && A.GivesThing == T && P.Age >= A.MinAge && P.Age <= A.MaxAge && IsRegular(P, A);
					}
				}
				const uint32_t H = PursuitMix((uint32_t)P.Id, (uint32_t)T + 77u, Opt.Seed ^ (uint32_t)(Day / 7));
				if (!bCould || PursuitUnit(H) >= Th.Seed)
				{
					continue;
				}
				P.Things[T] = 1;
				P.ThingTag[T] = (uint16_t)(H >> 7);
				const int Span = Th.DueMin > 0 ? Th.DueMin : (Th.Keep > 0 ? Th.Keep : 1);
				P.ThingDay[T] = Day - (int)((H >> 3) % (uint32_t)Span);
				P.ThingUse[T] = Th.DoneMinutes > 0 ? (uint16_t)((H >> 11) % (uint32_t)(Th.DoneMinutes * 3 / 4 + 1)) : 0;
			}
		}
		FromHome();
	}

	bool FWorld::AppointmentNear(const FPerson& P, float Within, bool bRitual) const
	{
		const auto Near = [this, Within](float At) { return Hour > At - Within && Hour < At + 1.25f; };
		return (bRitual && P.RitualAct >= 0 && Near(P.RitualHour)) || (P.DateAct >= 0 && Weekday == P.DateDay && Near(P.DateHour))
			|| (P.PlanAct >= 0 && Near(P.PlanHour)) || (P.OutingAct >= 0 && Weekday == P.OutingDay && Near(P.OutingHour))
			|| (P.CircleAct >= 0 && ((P.CircleDays >> Weekday) & 1) && Near(P.CircleHour));
	}

	void FWorld::Onlookers()
	{
		if (bRain || Hour < 7.f || Hour > 22.5f)
		{
			return;
		}
		// whoever is at something worth a look, out of doors where they can be seen
		static thread_local std::vector<int> Shows, Walk;
		static thread_local std::vector<uint8_t> Crowd;
		Shows.clear();
		Walk.clear();
		for (const FPerson& P : People)
		{
			if (P.Activity < 0)
			{
				continue;
			}
			if (P.State == EState::Doing && !P.bIndoors && Activities[(size_t)P.Activity].Draws > 0.f && P.Slot >= 0 && !InsideShell(P) && Shows.size() < 96)
			{
				Shows.push_back(P.Id);
			}
			else if (P.State == EState::Going && !P.bIndoors && P.Pose == EPose::Walk && P.Bike < 0 && P.BikeAct == EBikeAct::None && !P.bHurry
				&& !P.bTrain && P.MeetFor <= 0.f && P.DoorFor <= 0.f && P.HoldFor <= 0.f && P.WatchFor <= 0.f && P.OffGrid < 0 && Time >= P.WatchAgainAt
				&& P.Activity != SleepAct && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0 && Activities[(size_t)P.Activity].bFree
				&& !(P.Today & TodayCold) && Walk.size() < 400 && !AppointmentNear(P, 0.6f) && PursuitIdle(*this, P))
			{
				Walk.push_back(P.Id);
			}
		}
		if (Shows.empty() || Walk.empty())
		{
			return;
		}
		// (how many stand watching each already: a few, not a crowd)
		Crowd.assign(Shows.size(), 0);
		for (const FPerson& P : People)
		{
			if (P.WatchFor > 0.f && P.WatchWho >= 0)
			{
				for (size_t S = 0; S < Shows.size(); S++)
				{
					Crowd[S] += Shows[S] == P.WatchWho ? 1 : 0;
				}
			}
		}
		const uint32_t Tick = (uint32_t)(int64_t)(Time / 3.0);
		for (const int W : Walk)
		{
			FPerson& P = People[(size_t)W];
			for (size_t S = 0; S < Shows.size(); S++)
			{
				const FPerson& Q = People[(size_t)Shows[S]];
				const V3 D = Q.Pos - P.Pos;
				if (std::fabs(D.X) > 9.f || std::fabs(D.Y) > 9.f || std::fabs(D.Z) > 1.5f || Crowd[S] >= 4)
				{
					continue;
				}
				const float Dist = D.Len2D();
				// (not on top of them, and not whoever is bound for the same thing: the circle's own, the chess partner)
				if (Dist > 9.f || Dist < 1.6f || P.Place == Q.Place || MeetNow(P, Activities[(size_t)P.Activity]))
				{
					continue;
				}
				const FActivity& Show = Activities[(size_t)Q.Activity];
				// the curious more (the same people every day), children most; a few seconds' chance at every look
				const float Curious = 0.5f + PursuitUnit(PursuitMix((uint32_t)P.Id, 0xc0deu, Opt.Seed));
				const float Chance = Show.Draws * 0.16f * Curious * (P.Age < 13 ? 2.2f : (P.Age > 60 ? 1.3f : 1.f));
				const uint32_t H = PursuitMix((uint32_t)P.Id, (uint32_t)Q.Id, Tick);
				if (PursuitUnit(H) >= Chance)
				{
					continue;
				}
				P.WatchWho = Q.Id;
				P.WatchFor = 18.f + 70.f * PursuitUnit(PursuitMix(H, 5u)) * (P.Age < 13 ? 1.5f : 1.f);
				P.WatchAgainAt = Time + 900.0;
				P.Speed = 0.f;
				P.Pose = EPose::Look;
				P.Yaw = std::atan2(D.Y, D.X) * 57.29578f;
				Crowd[S]++;
				Watches++;
				Events.push_back({ EEvent::Watch, P.Id, Q.Id, Q.Place });
				break;
			}
		}
	}

	bool FWorld::LoadCircles(const std::string& Text)
	{
		LyudJson::FValue J;
		if (!LyudJson::Parse(Text, J, LastError))
		{
			LastError = "circles.json: " + LastError;
			return false;
		}
		Circles.clear();
		for (const LyudJson::FValue& V : J["circles"].Items)
		{
			FCircle C;
			C.Id = V["id"].S();
			C.Activity = V["activity"].S();
			C.PlaceId = V["place"].S();
			C.Hour = V["hour"].F(12.f);
			for (const LyudJson::FValue& D : V["days"].Items)
			{
				C.Days |= 1 << (D.I() % 7);
			}
			for (const LyudJson::FValue& M : V["members"].Items)
			{
				C.Members.push_back(M.S());
			}
			for (const LyudJson::FValue& M : V["reserves"].Items)
			{
				C.Reserves.push_back(M.S());
			}
			// where it meets in bad weather (the first that fits)
			for (const LyudJson::FValue& A : V["weather"].Items)
			{
				FCircle::FAlt Alt;
				Alt.Rain = A.Find("rain") ? A["rain"].F() : 1e9f;
				Alt.Wind = A.Find("wind") ? A["wind"].F() : 1e9f;
				Alt.Below = A.Find("below") ? A["below"].F() : -1e9f;
				Alt.Activity = A["activity"].S();
				Alt.PlaceId = A["place"].S();
				C.Alts.push_back(Alt);
			}
			// the month's occasion
			if (const LyudJson::FValue* O = V.Find("occasion"))
			{
				const LyudJson::FValue& Ov = *O;
				C.Occ.Id = Ov["id"].S();
				C.Occ.Activity = Ov["activity"].S();
				C.Occ.PlaceId = Ov["place"].S();
				C.Occ.When = Ov["crowd"].S();
				C.Occ.Hour = Ov.Find("hour") ? Ov["hour"].F() : -1.f;
				C.Occ.CrowdFrom = Ov["crowd_hours"][size_t(0)].F(0.f);
				C.Occ.CrowdTo = Ov["crowd_hours"][size_t(1)].F(0.f);
				C.Occ.Rain = Ov.Find("rain") ? Ov["rain"].F() : -1.f;
				C.Occ.Wind = Ov.Find("wind") ? Ov["wind"].F() : -1.f;
				C.Occ.Below = Ov.Find("below") ? Ov["below"].F() : -1e9f;
				C.Occ.bFestival = Ov["day"].S() == "festival";
				C.Occ.Longer = Ov["longer"].F(0.f);
				for (const LyudJson::FValue& Mo : Ov["months"].Items)
				{
					C.Occ.Months |= Mo.I() >= 1 && Mo.I() <= 12 ? 1 << Mo.I() : 0;
				}
			}
			C.FestivalMore = V["festival_more"].F(0.f);
			if (!C.Id.empty() && !C.Activity.empty() && C.Days)
			{
				Circles.push_back(C);
			}
		}
		// what the things are: {"book": {"key": "book.title.", "ids": [...]}}
		for (FThing& Th : Things)
		{
			Th.TitleKey.clear();
			Th.Titles.clear();
			const LyudJson::FValue* T = J["titles"].Find(Th.Id);
			if (T)
			{
				Th.TitleKey = (*T)["key"].S();
				for (const LyudJson::FValue& Id : (*T)["ids"].Items)
				{
					Th.Titles.push_back(Id.S());
				}
			}
		}
		if (!bLoading)
		{
			IndexPursuits();
		}
		return true;
	}

	void FWorld::IndexPursuits()
	{
		for (FActivity& A : Activities)
		{
			A.NeedsThing = ThingId(A.NeedsName, true);
			A.UsesThing = ThingId(A.UsesName, true);
			A.GivesThing = ThingId(A.GivesName, true);
			A.WithThing = ThingId(A.WithName, true);
		}
		for (FThing& Th : Things)
		{
			Th.bErrand = false;
		}
		for (const FActivity& A : Activities)
		{
			if (A.bGet && A.GivesThing >= 0 && A.GivesThing < (int)Things.size())
			{
				Things[(size_t)A.GivesThing].bErrand = true;
			}
		}
		for (FPerson& P : People)
		{
			P.Circle = P.CircleAct = P.CirclePlace = -1;
			P.CircleDays = 0;
		}
		for (int C = 0; C < (int)Circles.size(); C++)
		{
			FCircle& Ci = Circles[(size_t)C];
			Ci.People.clear();
			const int Act = FindActivity(Ci.Activity);
			const int Place = FindPlace(Ci.PlaceId);
			Ci.Act = Act;
			Ci.Place = Place;
			Ci.NowDay = INT_MIN;        // (worked out again at the next step)
			for (FCircle::FAlt& Alt : Ci.Alts)
			{
				Alt.Act = FindActivity(Alt.Activity);
				Alt.Place = FindPlace(Alt.PlaceId);
			}
			Ci.Occ.Act = Ci.Occ.Activity.empty() ? -1 : FindActivity(Ci.Occ.Activity);
			Ci.Occ.Place = Ci.Occ.PlaceId.empty() ? -1 : FindPlace(Ci.Occ.PlaceId);
			Ci.Occ.WhenId = Ci.Occ.When.empty() ? -1 : ConditionId(Ci.Occ.When);
			if (Ci.Occ.WhenId >= 0)
			{
				CondOn[(size_t)Ci.Occ.WhenId] = 0;     // (CirclesNow puts it on while the occasion is)
				Ci.bCrowd = false;
			}
			if (Act < 0 || Place < 0)
			{
				continue;
			}
			for (const std::string& Key : Ci.Members)
			{
				const int Who = FindPerson(Key);
				// (one circle each: the first that names them)
				if (Who >= 0 && People[(size_t)Who].Circle < 0)
				{
					FPerson& P = People[(size_t)Who];
					P.Circle = C;
					P.CircleAct = Act;
					P.CirclePlace = Place;
					P.CircleDays = Ci.Days;
					P.CircleHour = Ci.Hour;
					Ci.People.push_back(Who);
				}
			}
		}
		// who would come in (docs/town_pursuits.md "Absent members"): those of a circle's reserves who are in no circle
		for (FCircle& Ci : Circles)
		{
			Ci.Founders = Ci.People;
			Ci.Pool.clear();
			Ci.Streak.assign(Ci.People.size(), 0);
			Ci.Since.assign(Ci.People.size(), INT_MIN);
			Ci.Away.assign(Ci.People.size(), 0);
			Ci.RosterDay = INT_MIN;
			Ci.Missing = Ci.Newcomer = -1;
			Ci.Dropped = 0;
			for (const std::string& Key : Ci.Reserves)
			{
				const int Who = FindPerson(Key);
				if (Who >= 0 && People[(size_t)Who].Circle < 0 && std::find(Ci.Pool.begin(), Ci.Pool.end(), Who) == Ci.Pool.end())
				{
					Ci.Pool.push_back(Who);
				}
			}
		}
	}

	namespace
	{
		uint32_t CircleRosterHash(const std::string& A, const std::string& B, int N)
		{
			uint32_t H = 2166136261u;
			for (const char Ch : A)
			{
				H = (H ^ (uint8_t)Ch) * 16777619u;
			}
			H = (H ^ 0x2Fu) * 16777619u;
			for (const char Ch : B)
			{
				H = (H ^ (uint8_t)Ch) * 16777619u;
			}
			H ^= (uint32_t)N * 0x9E3779B1u;
			H ^= H >> 15;
			H *= 0x85EBCA6Bu;
			H ^= H >> 13;
			return H;
		}
	}

	bool FWorld::CircleAway(const FCircle& C, int Who, int Day) const
	{
		if (Day < CircleEpoch || Who < 0 || Who >= (int)People.size())
		{
			return false;
		}
		const std::string& Key = People[(size_t)Who].Key;
		// a spell away: in one six-week stretch in twenty-five, from a day of its first three weeks for ten days to four and a half weeks
		const int Block = (Day - CircleEpoch) / 42;
		for (int B = Block - 1; B <= Block; B++)
		{
			if (B < 0)
			{
				continue;
			}
			const uint32_t H = CircleRosterHash(C.Id, Key, B);
			const int From = CircleEpoch + B * 42 + (int)((H >> 8) % 21u);
			const int Len = 10 + (int)((H >> 16) % 22u);
			if (H % 100u < 4u && Day >= From && Day < From + Len)
			{
				return true;
			}
		}
		// a meeting missed here and there
		return CircleRosterHash(C.Id, Key, Day + 1000000) % 100u < 7u;
	}

	void FWorld::CircleRoster(int Circle, int Day)
	{
		FCircle& Ci = Circles[(size_t)Circle];
		if (Ci.RosterDay == Day)
		{
			return;
		}
		Ci.RosterDay = Day;
		// the meetings from the epoch played over: who holds each place, how many they have missed running, since when
		std::vector<int> Hold = Ci.Founders, Line = Ci.Pool;
		std::vector<int> Run(Hold.size(), 0), From(Hold.size(), INT_MIN);
		int Dropped = 0;
		for (int D = CircleEpoch; D < Day; D++)
		{
			if (((Ci.Days >> (D % 7)) & 1) == 0)
			{
				continue;
			}
			for (size_t I = 0; I < Hold.size(); I++)
			{
				if (!CircleAway(Ci, Hold[I], D))
				{
					Run[I] = 0;
					continue;
				}
				if (++Run[I] >= CircleDropAfter && !Line.empty())
				{
					// dropped out: the first in line comes in from the next meeting, and the one who left joins the line's end
					const int In = Line.front();
					Line.erase(Line.begin());
					Line.push_back(Hold[I]);
					Hold[I] = In;
					Run[I] = 0;
					From[I] = D + 1;
					Dropped++;
				}
			}
		}
		// the people who left are told, then those who came in
		for (const int Who : Ci.People)
		{
			if (std::find(Hold.begin(), Hold.end(), Who) == Hold.end())
			{
				FPerson& P = People[(size_t)Who];
				P.Circle = P.CircleAct = P.CirclePlace = -1;
				P.CircleDays = 0;
				P.CircleLonger = 0.f;
				P.CircleMissed = 0;
			}
		}
		for (const int Who : Hold)
		{
			FPerson& P = People[(size_t)Who];
			P.Circle = Circle;
			P.CircleAct = Ci.Act;
			P.CirclePlace = Ci.Place;
			P.CircleHour = Ci.Hour;
		}
		Ci.People = Hold;
		Ci.Since = From;
		Ci.Dropped = Dropped;
		Ci.Streak.assign(Hold.size(), 0);
		Ci.Away.assign(Hold.size(), 0);
		Ci.Missing = Ci.Newcomer = -1;
		int Most = 1, NewFrom = Day - 28;
		for (size_t I = 0; I < Hold.size(); I++)
		{
			const bool bAway = Ci.bNow && CircleAway(Ci, Hold[I], Day);
			Ci.Away[I] = bAway ? 1 : 0;
			Ci.Streak[I] = Run[I] + (bAway ? 1 : 0);
			People[(size_t)Hold[I]].CircleMissed = Ci.Streak[I];
			if (bAway && Ci.Streak[I] > Most)
			{
				Most = Ci.Streak[I];
				Ci.Missing = Hold[I];
			}
			if (From[I] != INT_MIN && From[I] > NewFrom)
			{
				NewFrom = From[I];
				Ci.Newcomer = Hold[I];
			}
		}
	}

	int FWorld::AtCircleMeeting(int Person) const
	{
		if (Person < 0 || Person >= (int)People.size())
		{
			return -1;
		}
		const FPerson& P = People[(size_t)Person];
		if (P.Circle < 0 || P.Circle >= (int)Circles.size())
		{
			return -1;
		}
		const FCircle& Ci = Circles[(size_t)P.Circle];
		return Ci.bNow && Ci.NowAct >= 0 && P.Activity == Ci.NowAct && P.Place == Ci.NowPlace ? P.Circle : -1;
	}

	void FWorld::DateOfDay(int Day, int& Y, int& M, int& D)
	{
		// (days from 1 March 0000, H. Hinnant's civil_from_days; DayIndex 0 is 1 January 2001, 11323 days after 1970)
		const long long Z = (long long)Day + 11323 + 719468;
		const long long Era = (Z >= 0 ? Z : Z - 146096) / 146097;
		const unsigned Doe = (unsigned)(Z - Era * 146097);
		const unsigned Yoe = (Doe - Doe / 1460 + Doe / 36524 - Doe / 146096) / 365;
		const unsigned Doy = Doe - (365 * Yoe + Yoe / 4 - Yoe / 100);
		const unsigned Mp = (5 * Doy + 2) / 153;
		D = (int)(Doy - (153 * Mp + 2) / 5 + 1);
		M = (int)(Mp < 10 ? Mp + 3 : Mp - 9);
		Y = (int)(Yoe + Era * 400 + (M <= 2 ? 1 : 0));
	}

	int FWorld::CircleAltNow(const FCircle& C, bool bOcc) const
	{
		for (int I = 0; I < (int)C.Alts.size(); I++)
		{
			const FCircle::FAlt& A = C.Alts[(size_t)I];
			// (an occasion that has its own: the scarves are given out in the cold too)
			const float R = bOcc && C.Occ.Rain >= 0.f ? C.Occ.Rain : A.Rain;
			const float Wi = bOcc && C.Occ.Wind >= 0.f ? C.Occ.Wind : A.Wind;
			const float B = bOcc && C.Occ.Below > -1e8f ? C.Occ.Below : A.Below;
			if (A.Act >= 0 && A.Place >= 0 && (Rain >= R || Wind >= Wi || TempC < B))
			{
				return I;
			}
		}
		return -1;
	}

	int FWorld::CircleOccasionDay(const FCircle& C, int Day) const
	{
		if (C.Occ.Act < 0 || C.Occ.Place < 0)
		{
			return INT_MIN;
		}
		int Y = 0, M = 0, D = 0;
		DateOfDay(Day, Y, M, D);
		if (C.Occ.Months && !((C.Occ.Months >> M) & 1))
		{
			return INT_MIN;     // (not in its season: no scarves in July)
		}
		static const int Len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		const bool bLeap = (Y % 4 == 0 && Y % 100 != 0) || Y % 400 == 0;
		const int First = Day - (D - 1);
		const int Last = First + Len[M - 1] + (M == 2 && bLeap ? 1 : 0) - 1;
		if (C.Occ.bFestival)
		{
			// the last festival of the month's last ten days
			for (int K = Last; K >= Last - 9; K--)
			{
				if (std::binary_search(FestivalDays.begin(), FestivalDays.end(), K))
				{
					return K;
				}
			}
		}
		// its last meeting day of the month (DayIndex 0 is a Monday)
		for (int K = Last; K >= First; K--)
		{
			if ((C.Days >> (((K % 7) + 7) % 7)) & 1)
			{
				return K;
			}
		}
		return INT_MIN;
	}

	void FWorld::SetFestivalDays(const std::vector<int>& Days)
	{
		if (Days == FestivalDays)
		{
			return;
		}
		FestivalDays = Days;
		std::sort(FestivalDays.begin(), FestivalDays.end());
		for (FCircle& Ci : Circles)
		{
			Ci.NowDay = INT_MIN;    // (worked out again at the next step: a concert, a long rehearsal)
		}
	}

	void FWorld::TellCircle(int Circle)
	{
		const FCircle& Ci = Circles[(size_t)Circle];
		for (const int Who : Ci.People)
		{
			FPerson& P = People[(size_t)Who];
			P.CircleAct = Ci.NowAct;
			P.CirclePlace = Ci.NowPlace;
			P.CircleHour = Ci.NowHour;
			P.CircleLonger = Ci.NowLonger;
			P.CircleDays = 0;
		}
		for (size_t I = 0; I < Ci.People.size(); I++)
		{
			// (a member away today is told there is no meeting)
			const bool bAway = I < Ci.Away.size() && Ci.Away[I] != 0;
			People[(size_t)Ci.People[I]].CircleDays = Ci.bNow && !bAway ? 1 << Weekday : 0;
		}
	}

	void FWorld::CirclesNow()
	{
		const int Day = DayIndex();
		for (int C = 0; C < (int)Circles.size(); C++)
		{
			FCircle& Ci = Circles[(size_t)C];
			if (Ci.Act < 0 || Ci.Place < 0)
			{
				continue;
			}
			bool bTell = false;
			if (Ci.NowDay != Day)
			{
				// a new day: its own weekday, its own place and hour; or this month's occasion; or a long rehearsal with a
				// festival less than a week away
				Ci.NowDay = Day;
				Ci.bFixed = false;
				Ci.OccDay = CircleOccasionDay(Ci, Day);
				const bool bOcc = Ci.OccDay == Day;
				Ci.bNow = bOcc || ((Ci.Days >> Weekday) & 1) != 0;
				Ci.NowAct = bOcc ? Ci.Occ.Act : Ci.Act;
				Ci.NowPlace = bOcc ? Ci.Occ.Place : Ci.Place;
				Ci.NowHour = bOcc && Ci.Occ.Hour >= 0.f ? Ci.Occ.Hour : Ci.Hour;
				Ci.NowWhy = bOcc ? ECircleWhy::Occasion : ECircleWhy::Own;
				Ci.NowMore = 0.f;
				if (Ci.FestivalMore > 0.f && Ci.bNow && !bOcc)
				{
					const auto Soon = std::upper_bound(FestivalDays.begin(), FestivalDays.end(), Day);
					Ci.NowMore = Soon != FestivalDays.end() && *Soon <= Day + 7 ? Ci.FestivalMore : 0.f;
				}
				Ci.NowLonger = (Ci.NowMore + (bOcc ? Ci.Occ.Longer : 0.f)) / 60.f;
				CircleRoster(C, Day);
				bTell = true;
			}
			if (Ci.bNow && Hour < Ci.NowHour + 1.25f)
			{
				// the weather: before its members set out it may send the meeting under a roof and back out again; once they
				// are about to (three quarters of an hour before), it is fixed, and only a storm blowing up sends it indoors
				const bool bOcc = Ci.OccDay == Day;
				const int Alt = Ci.Alts.empty() ? -1 : CircleAltNow(Ci, bOcc);
				if (!Ci.bFixed || (Alt >= 0 && Ci.NowWhy != ECircleWhy::Weather))
				{
					const int Act = Alt >= 0 ? Ci.Alts[(size_t)Alt].Act : bOcc ? Ci.Occ.Act : Ci.Act;
					const int Place = Alt >= 0 ? Ci.Alts[(size_t)Alt].Place : bOcc ? Ci.Occ.Place : Ci.Place;
					if (Act != Ci.NowAct || Place != Ci.NowPlace)
					{
						Ci.NowAct = Act;
						Ci.NowPlace = Place;
						Ci.NowWhy = Alt >= 0 ? ECircleWhy::Weather : bOcc ? ECircleWhy::Occasion : ECircleWhy::Own;
						Ci.NowLonger = (Ci.NowMore + (Alt < 0 && bOcc ? Ci.Occ.Longer : 0.f)) / 60.f;
						// (the occasion's own hour stays: a concert put off by nothing, scarves at two all the same)
						bTell = true;
					}
				}
				Ci.bFixed |= Hour >= Ci.NowHour - 0.75f;
			}
			// the occasion's onlookers: its condition on while it is (and only while it is the occasion, not in the rain)
			if (Ci.Occ.WhenId >= 0)
			{
				const bool bCrowd = Ci.bNow && Ci.NowWhy == ECircleWhy::Occasion && Hour >= Ci.NowHour + Ci.Occ.CrowdFrom && Hour < Ci.NowHour + Ci.Occ.CrowdTo;
				if (bCrowd != Ci.bCrowd)
				{
					Ci.bCrowd = bCrowd;
					CondOn[(size_t)Ci.Occ.WhenId] = bCrowd ? 1 : 0;
				}
			}
			if (bTell)
			{
				TellCircle(C);
			}
		}
	}

	std::string FWorld::ThingTitle(int Person, const std::string& Thing) const
	{
		int T = -1;
		for (int I = 0; I < (int)Things.size(); I++)
		{
			T = Things[(size_t)I].Id == Thing ? I : T;
		}
		if (Person < 0 || Person >= (int)People.size() || T < 0 || T >= (int)Things.size() || !People[(size_t)Person].Things[T] || Things[(size_t)T].Titles.empty())
		{
			return std::string();
		}
		const FThing& Th = Things[(size_t)T];
		return Th.TitleKey + Th.Titles[(size_t)People[(size_t)Person].ThingTag[T] % Th.Titles.size()];
	}

	std::string FWorld::DescribeThings(int Person) const
	{
		if (Person < 0 || Person >= (int)People.size())
		{
			return std::string();
		}
		const FPerson& P = People[(size_t)Person];
		std::string Out;
		char Buf[160];
		for (int T = 0; T < (int)Things.size(); T++)
		{
			if (P.Things[T])
			{
				std::snprintf(Buf, sizeof Buf, "%s%s x%d (day %d, #%u, %u min%s)", Out.empty() ? "has " : ", ", Things[(size_t)T].Id.c_str(), (int)P.Things[T],
					DayIndex() - P.ThingDay[T], (unsigned)P.ThingTag[T], (unsigned)P.ThingUse[T], ThingDue(P, T) ? ", due" : "");
				Out += Buf;
				if (!Things[(size_t)T].Titles.empty())
				{
					Out += " " + ThingTitle(Person, Things[(size_t)T].Id);
				}
			}
		}
		if (P.IntentAct >= 0 && P.IntentAct < (int)Activities.size() && Time < P.IntentUntil)
		{
			Out += (Out.empty() ? "means to " : "; means to ") + Activities[(size_t)P.IntentAct].Id;
		}
		if (P.Circle >= 0 && P.Circle < (int)Circles.size())
		{
			std::snprintf(Buf, sizeof Buf, "%scircle %s at %d:%02d", Out.empty() ? "" : "; ", Circles[(size_t)P.Circle].Id.c_str(), (int)P.CircleHour,
				(int)((P.CircleHour - (int)P.CircleHour) * 60.f));
			Out += Buf;
		}
		return Out;
	}
}

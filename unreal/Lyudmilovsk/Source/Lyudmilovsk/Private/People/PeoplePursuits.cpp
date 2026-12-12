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
#include <cstdlib>
#include <iterator>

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
		// (only whoever could ever have been to it: a free hour on a day it is open, between their duties and their sleep;
		// the lifeguard on the beach from ten to seven every day never finds the library open, and a book seeded to him was
		// never taken back)
		const auto CanGo = [this](const FPerson& P, const FActivity& A)
		{
			for (int Wd = 0; Wd < 7; Wd++)
			{
				if (!((A.Days >> Wd) & 1))
				{
					continue;
				}
				const bool bWk = Wd >= 5 && A.WkFrom >= 0.f;
				int Free = 0;
				for (int Q = 0; Q < 96; Q++)
				{
					const float H = Q * 0.25f;
					bool bFree = InHours(bWk ? A.WkFrom : A.From, bWk ? A.WkTo : A.To, H) && !InHours(P.BedTime - 0.4f, P.Wake + 0.6f, H);
					for (const FDuty& D : P.Duties)
					{
						bFree &= !(((D.Days >> Wd) & 1) && InHours(D.From - 0.6f, D.To + 0.35f, H));
					}
					Free = bFree ? Free + 1 : 0;
					if (Free >= 4)
					{
						return true;
					}
				}
			}
			return false;
		};
		for (FPerson& P : People)
		{
			if (!P.bTown || P.StayCycle > 0 || P.Home < 0)
			{
				// (begun with nothing: and after a jump of the calendar nothing either, as a world begun on that day; a book kept
				// from another day was never due again)
				std::fill(std::begin(P.Things), std::end(P.Things), (uint8_t)0);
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
						bCould = bCould || (A.bGet && A.GivesThing == T && P.Age >= A.MinAge && P.Age <= A.MaxAge && IsRegular(P, A) && CanGo(P, A));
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
				&& !(P.Today & TodayCold) && Walk.size() < 400 && !AppointmentNear(P, 0.6f) && PursuitIdle(*this, P) && !P.bTether)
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
		HuddleAct = FindActivity("huddle_chat");
		HuddleSitAct = FindActivity("huddle_sit");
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
		if (P.WalkWith >= 0 && P.WalkWith < (int)People.size())
		{
			Out += (Out.empty() ? "walks with " : "; walks with ") + People[(size_t)P.WalkWith].Key;
		}
		if (P.Huddle >= 0 && P.Huddle < (int)People.size())
		{
			Out += (Out.empty() ? "in a chat round " : "; in a chat round ") + People[(size_t)P.Huddle].Key;
		}
		return Out;
	}

	// --- company and gatherings (docs/town_pursuits.md "Company") -------------------------------------------------------
	//
	// A walk is often walked with somebody: whoever sets out on one ("company" in activities.json) may ask one or two of
	// theirs who are by along (the household at home, a friend out of doors), and a passer-by who knows a walker may fall
	// in beside them. The followers keep a place at their leader's side (Accompany, after everybody's step: a look at the
	// leader's position and a few metres' move, no way searched), the leader dawdles for them (CompanyKeep) and waits for
	// them at the spots, and when the leader goes the others go too. A gathering's chat (Socials): whoever has time on
	// their hands and comes upon one of theirs standing or sitting about goes over and stops for a word (huddle_chat,
	// stood in a ring round them; or huddle_sit, sat down beside them), a few more who know them may come up, four at most.

	namespace
	{
		float PursuitYawTo(const V3& From, const V3& To) { return std::atan2(To.Y - From.Y, To.X - From.X) * 57.29578f; }
		V3 PursuitFwd(float Yaw) { const float R = Yaw / 57.29578f; return V3(std::cos(R), std::sin(R), 0.f); }
		V3 PursuitSide(float Yaw) { const float R = Yaw / 57.29578f; return V3(-std::sin(R), std::cos(R), 0.f); }
	}

	int FWorld::Kin(const FPerson& A, const FPerson& B) const
	{
		if (!A.Household.empty() && A.Household == B.Household)
		{
			return 2;
		}
		if ((A.bFriendIds && std::binary_search(A.FriendIds.begin(), A.FriendIds.end(), B.Id))
			|| (B.bFriendIds && std::binary_search(B.FriendIds.begin(), B.FriendIds.end(), A.Id)))
		{
			return 1;
		}
		// neighbours of one house, of an age (the old with the old, the children with the children)
		if (A.Home < 0 || B.Home < 0 || (A.Age < 14) != (B.Age < 14))
		{
			return -1;
		}
		const bool bOfAnAge = (A.Age >= 55 && B.Age >= 55) || std::abs(A.Age - B.Age) <= (A.Age < 14 ? 3 : 10);
		const std::string& HA = Places[(size_t)A.Home].Building;
		return bOfAnAge && !HA.empty() && HA == Places[(size_t)B.Home].Building ? 0 : -1;
	}

	int FWorld::SlotBeside(const FPerson& P, int Slot) const
	{
		// the free spot of the same place nearest theirs (the next spot of the promenade, the next bench at the pond)
		int Best = -1;
		float BestD = 30.f;
		const FSlot& Lead = Slots[(size_t)Slot];
		for (const int SI : Places[(size_t)Lead.Place].Slots)
		{
			if (SI == Slot || !Slots[(size_t)SI].Free(P.Id))
			{
				continue;
			}
			const float D = (Slots[(size_t)SI].Approach - Lead.Approach).Len2D();
			if (D < BestD)
			{
				BestD = D;
				Best = SI;
			}
		}
		return Best;
	}

	bool FWorld::FormCompany(FPerson& P)
	{
		if (P.Activity < 0 || P.Slot < 0 || P.WalkWith >= 0)
		{
			return false;
		}
		const FActivity& A = Activities[(size_t)P.Activity];
		// the children's thing (the swans): the children of theirs who are by come along; a walk: the sociable ask more often
		const bool bKids = A.bCompanyKids;
		const uint32_t H = PursuitMix((uint32_t)P.Id, (uint32_t)P.Activity, (uint32_t)(int64_t)(Time / 60.0) ^ 0xc0aau);
		if (P.Age < 14 || PursuitUnit(H) >= A.Company * (bKids ? 1.f : 0.6f + 0.8f * P.Social))
		{
			return false;
		}
		int Found = 0;
		const auto Ask = [&](int R)
		{
			if (Found >= 2 || R == P.Id || R < 0 || R >= (int)People.size() || !CanAsk(P, People[(size_t)R], A))
			{
				return;
			}
			FPerson& Q = People[(size_t)R];
			const int K = Kin(P, Q);
			// willing: their own more than a friend, the sociable more (a child always)
			if (!bKids && PursuitUnit(PursuitMix(H, (uint32_t)R, 0x5eedu)) >= (K == 2 ? 0.5f : 0.3f) + 0.45f * Q.Social)
			{
				return;
			}
			// they get up from what they do within a few seconds and come after them (Think: FollowCall)
			Q.CompanyCall = P.Id;
			if (Q.State == EState::Idle)
			{
				Q.Think = std::min(Q.Think, 0.5f + Rand(Q.Rng));
			}
			else
			{
				Q.Until = std::min(Q.Until, Time + 1.0 + 3.0 * Rand(Q.Rng));
			}
			P.WalkMate[Found++] = Q.Id;
		};
		// the household first (at home together, or out together), then friends near
		if (P.Home >= 0)
		{
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				if (People[(size_t)R].Household == P.Household)
				{
					Ask(R);
				}
			}
		}
		if (!bKids && P.bFriendIds)
		{
			for (const int R : P.FriendIds)
			{
				Ask(R);
			}
		}
		Companies += Found > 0 ? 1 : 0;
		return Found > 0;
	}

	bool FWorld::CanAsk(const FPerson& P, const FPerson& Q, const FActivity& A) const
	{
		// by them, free for an hour or more, at nothing that can't be left (a duty, a date, an errand, a gathering's chat)
		if (Q.Id == P.Id || (Q.State != EState::Doing && Q.State != EState::Idle) || Q.WalkWith >= 0 || Q.CompanyCall >= 0 || Q.WalkMate[0] >= 0
			|| Q.WalkMate[1] >= 0 || Q.Huddle >= 0 || Q.Island != P.Island || (Q.Pos - P.Pos).Len2D() > 25.f || (Q.Today & TodayCold))
		{
			return false;
		}
		// their own or a friend (a child: only their own); the children's thing: the children of theirs, 3 to 10
		const int K = Kin(P, Q);
		if (K < 1 || (A.bCompanyKids ? K != 2 || Q.Age < 3 || Q.Age > 10 : Q.Age < A.MinAge || Q.Age > A.MaxAge || (Q.Age < 12 && K != 2)))
		{
			return false;
		}
		if (Q.Activity >= 0)
		{
			const FActivity& QA = Activities[(size_t)Q.Activity];
			if (!QA.bFree || QA.bGather || QA.bHuddle || QA.bGet || Q.Activity == SleepAct || &QA == &A || MeetNow(Q, QA))
			{
				return false;
			}
		}
		bool bSleep = false;
		return DutyNow(Q, bSleep) < 0 && FreeHoursLeft(Q) >= 1.2f && !AppointmentNear(Q, 1.3f);
	}

	bool FWorld::KidAlong(const FPerson& P, const FActivity& A, bool bAny) const
	{
		// a child of theirs (3 to 10) at home or out with them and free: they'd take them to the swans
		if (P.Home < 0 || P.Age < 18)
		{
			return false;
		}
		for (const int R : Places[(size_t)P.Home].Residents)
		{
			const FPerson& Q = People[(size_t)R];
			if (bAny ? Q.Household == P.Household && Q.Age >= 3 && Q.Age <= 10 : Q.Age <= 10 && CanAsk(P, Q, A))
			{
				return true;
			}
		}
		return false;
	}

	bool FWorld::FollowCall(FPerson& P, bool bCan)
	{
		const int L = P.CompanyCall;
		P.CompanyCall = -1;
		if (L < 0 || L >= (int)People.size())
		{
			return false;
		}
		FPerson& Ld = People[(size_t)L];
		const int K = Ld.WalkMate[0] == P.Id ? 0 : (Ld.WalkMate[1] == P.Id ? 1 : -1);
		if (K >= 0 && bCan && Ld.Activity >= 0 && Ld.Slot >= 0 && (Ld.State == EState::Going || Ld.State == EState::Doing)
			&& (Ld.Pos - P.Pos).Len2D() < 60.f)
		{
			// (no free spot by theirs: theirs itself if it has room, only to go by till they are level; a full one: not along)
			const int Near = SlotBeside(P, Ld.Slot);
			const int S = Near >= 0 ? Near : (Slots[(size_t)Ld.Slot].Free(P.Id) ? Ld.Slot : -1);
			const FActivity& A = Activities[(size_t)Ld.Activity];
			if (S >= 0 && Start(P, Ld.Activity, S, std::max(A.MinMinutes, Ld.Minutes), false, "company"))
			{
				P.WalkWith = L;
				P.WalkSide = (uint8_t)K;
				P.bTether = false;
				Walkers.push_back(P.Id);
				return true;
			}
		}
		if (K >= 0)
		{
			Ld.WalkMate[K] = -1;
		}
		return false;
	}

	float FWorld::CompanyKeep(const FPerson& P) const
	{
		// a leader dawdles for those with them: waits while one is still coming up, then goes at the slowest's walk
		if (P.WalkMate[0] < 0 && P.WalkMate[1] < 0)
		{
			return 1.f;
		}
		float Keep = 1.f;
		for (const int M : P.WalkMate)
		{
			if (M < 0)
			{
				continue;
			}
			const FPerson& Q = People[(size_t)M];
			if (Q.WalkWith != P.Id && Q.CompanyCall != P.Id)
			{
				continue;
			}
			const float Apart = (Q.Pos - P.Pos).Len2D();
			if (Apart > 60.f)
			{
				continue;
			}
			if (Apart > 3.f)
			{
				Keep = std::min(Keep, Q.bTether ? 0.6f : 0.45f);
			}
			else
			{
				Keep = std::min(Keep, std::max(0.6f, Q.WalkSpeed / std::max(0.3f, P.WalkSpeed)));
			}
		}
		return Keep;
	}

	void FWorld::DropCompany(FPerson& P, bool bLeaving)
	{
		// a follower (or one asked along, unless it is the call they leave what they do for): off their leader's list
		const int L = P.WalkWith >= 0 ? P.WalkWith : (bLeaving ? -1 : P.CompanyCall);
		if (L >= 0 && L < (int)People.size())
		{
			FPerson& Ld = People[(size_t)L];
			for (int& M : Ld.WalkMate)
			{
				M = M == P.Id ? -1 : M;
			}
		}
		if (P.WalkWith >= 0)
		{
			const auto It = std::find(Walkers.begin(), Walkers.end(), P.Id);
			if (It != Walkers.end())
			{
				*It = Walkers.back();
				Walkers.pop_back();
			}
			// still on the way there beside them: on by their own way to their own spot
			if (P.bTether && P.State == EState::Going && !bLeaving && P.Slot >= 0)
			{
				P.PathI = 0;
				if (!Route(P, P.Pos, -1, P.Slot, P.Path))
				{
					// (no way found from where they stand: straight on to it, never "there" where they are)
					P.Path.clear();
					WayToSlot(P.Pos, Slots[(size_t)P.Slot], P.Path);
				}
			}
		}
		// (stood at the leader's spot without holding it: theirs now if it has room, else the free one next to it, or they go)
		if (P.WalkWith >= 0 && !bLeaving && P.State == EState::Doing && P.Slot >= 0 && P.Reserved != P.Slot)
		{
			const int Own = Slots[(size_t)P.Slot].Free(P.Id) ? P.Slot : SlotBeside(P, P.Slot);
			if (Own >= 0)
			{
				Reserve(P, Own);
				P.Slot = Own;
			}
			else
			{
				P.Until = std::min(P.Until, Time);
			}
		}
		P.WalkWith = -1;
		P.CompanyCall = bLeaving ? P.CompanyCall : -1;
		P.bTether = false;
		// a leader: the ones beside them stop with them (a word, and they go a few seconds after)
		for (int& M : P.WalkMate)
		{
			if (M < 0)
			{
				continue;
			}
			FPerson& Q = People[(size_t)M];
			M = -1;
			if (Q.WalkWith == P.Id || Q.CompanyCall == P.Id)
			{
				DropCompany(Q, false);
				if (Q.State == EState::Doing)
				{
					Q.Until = std::min(Q.Until, Time + 2.0 + 5.0 * Rand(Q.Rng));
				}
			}
		}
		// a gathering's chat
		if (P.Huddle >= 0)
		{
			const int Hd = P.Huddle;
			P.Huddle = -1;
			if (Hd == P.Id)
			{
				// the one it gathered round goes: the others don't stand on long either
				P.HuddleN = 0;
				for (FPerson& Q : People)
				{
					if (Q.Huddle == Hd)
					{
						Q.Huddle = -1;
						Q.Partner = Q.Partner == Hd ? -1 : Q.Partner;
						Q.Until = std::min(Q.Until, Time + 3.0 + 6.0 * Rand(Q.Rng));
					}
				}
			}
			else if (Hd < (int)People.size())
			{
				FPerson& A = People[(size_t)Hd];
				if (A.Huddle == Hd && A.HuddleN > 0 && --A.HuddleN == 0)
				{
					// the last one gone: back to what they were at (a walker on along their round)
					A.Huddle = -1;
					if (A.State == EState::Doing && A.Activity >= 0)
					{
						const FActivity& AA = Activities[(size_t)A.Activity];
						if (A.Pose == EPose::Talk && A.Partner < 0)
						{
							A.Pose = AA.bWander ? EPose::Look : PoseAt(AA, A.Slot);
						}
						if (AA.bWander)
						{
							A.WanderAt = std::min(A.WanderAt, Time + 4.0 + 8.0 * Rand(A.Rng));
						}
					}
				}
			}
		}
	}

	void FWorld::Accompany(FPerson& P, float Dt)
	{
		if (P.State == EState::Doing && P.StateStart >= Time && P.Reserved >= 0)
		{
			return;     // (come to their own spot this very step: they stand there a moment before they go up to them)
		}
		FPerson& L = People[(size_t)P.WalkWith];
		const float Apart = (L.Pos - P.Pos).Len2D();
		const bool bOn = L.Activity == P.Activity && (L.State == EState::Going || L.State == EState::Doing) && L.Island == P.Island
			&& (P.State == EState::Going || P.State == EState::Doing) && Apart < 80.f;
		if (!bOn)
		{
			const bool bDoing = P.State == EState::Doing;
			DropCompany(P, false);
			if (bDoing)
			{
				P.Until = std::min(P.Until, Time + 2.0 + 4.0 * Rand(P.Rng));
			}
			return;
		}
		// both out of doors on the ground (not on a stair's flights or in a flat, not on the ice, not on a bike) and near
		const bool bOut = !L.bIndoors && !P.bIndoors && L.OffGrid < 0 && P.OffGrid < 0 && L.Bike < 0
			&& (L.State == EState::Doing || (L.PathI < (int)L.Path.size() && L.Path[(size_t)L.PathI].Kind == 0))
			&& (P.State == EState::Doing || P.bTether || (P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0))
			&& (P.bTether || (Apart < 30.f && std::fabs(L.Pos.Z - P.Pos.Z) < 1.5f));     // (on their terrace, not one below)
		if (!bOut)
		{
			if (P.bTether && P.State == EState::Going && P.Slot >= 0)
			{
				// (the one in front went in at a door, onto a stair: on by their own way)
				P.PathI = 0;
				if (!Route(P, P.Pos, -1, P.Slot, P.Path))
				{
					// (no way found from where they stand: straight on to it, never "there" where they are)
					P.Path.clear();
					WayToSlot(P.Pos, Slots[(size_t)P.Slot], P.Path);
				}
			}
			P.bTether = false;
			if (P.State == EState::Doing)
			{
				// there before them: they wait where they stand
				P.Speed = 0.f;
				P.Pose = P.Pose == EPose::Walk ? EPose::Stand : P.Pose;
			}
			return;
		}
		P.bTether = true;
		// their place: a step to one side of them (a little more room standing: they turn to each other now and then)
		const bool bWalking = L.Speed > 0.05f && L.Pose == EPose::Walk;
		const float Side = (P.WalkSide ? -1.f : 1.f) * (bWalking ? 0.7f : 0.85f);
		const V3 To = L.Pos + PursuitSide(L.Yaw) * Side;
		const V3 D = (To - P.Pos).Flat();
		const float Far = D.Len2D();
		// (fallen behind: a quicker step till they are level again)
		const float Most = std::max(0.1f, std::max(L.Speed, P.WalkSpeed) * (Far > 1.5f ? 1.35f : 1.05f) * Dt);
		const float Stride = std::min(Far, Most);
		if (Far > 0.001f)
		{
			P.Pos = P.Pos + D * (Stride / Far);
		}
		// (the ground at the leader's height: the town's terraces are told apart by it)
		P.Pos.Z = GroundAt(V3(P.Pos.X, P.Pos.Y, L.Pos.Z));
		P.Speed = Stride / std::max(0.001f, Dt);
		if (bWalking || Far > 0.25f)
		{
			P.Pose = EPose::Walk;
			P.Yaw = Far > 1.f ? PursuitYawTo(P.Pos, To) : L.Yaw;
		}
		else
		{
			// stood beside them: looking where they look, now and then turned to them for a word
			const bool bWord = ((int64_t)(Time / 25.0) + P.Id) % 3 == 0;
			P.Speed = 0.f;
			P.Pose = bWord ? EPose::Talk : (L.Pose == EPose::Look ? EPose::Look : EPose::Stand);
			P.Yaw = bWord ? PursuitYawTo(P.Pos, L.Pos) : L.Yaw;
		}
		if (P.State == EState::Going && L.State == EState::Doing && Far < 1.5f)
		{
			// there together: the walk is theirs as the leader's is (their own spot let go)
			P.Path.clear();
			P.PathI = 0;
			P.State = EState::Doing;
			P.StateStart = Time;
			P.bHurry = false;
			const FActivity& A = Activities[(size_t)P.Activity];
			if (A.OnceBit >= 0)
			{
				P.OnceDone |= 1u << A.OnceBit;
			}
			// (an arrival where the leader's spot is; met half way along their walk it is no arrival, as one fallen in
			// with on the way: JoinWalk)
			if (L.Slot >= 0 && (Slots[(size_t)L.Slot].Approach - L.Pos).Len2D() < 1.5f)
			{
				Emit(EEvent::Arrive, P);
			}
		}
		if (P.State == EState::Doing)
		{
			// (come by their own way to their own spot: it is theirs till they are level with the leader)
			if (P.Reserved < 0 || Far < 2.f)
			{
				if (P.Reserved >= 0)
				{
					Unreserve(P);
				}
				P.Slot = L.Slot;
				P.Place = L.Place;
			}
			P.Until = std::max(P.Until, L.Until + 30.0);     // (the leader's end is theirs: Leave lets them go)
		}
	}

	void FWorld::SwitchTo(FPerson& J, int Act, const FPerson& A, double Minutes, const char* Why)
	{
		// what they were at is left where they stand: its end as Leave has it, without the getting up (they were stood)
		if (J.State == EState::Doing && J.Activity >= 0)
		{
			if (bPursuits)
			{
				ThingsOnLeave(J);
			}
			J.PrevActivity = J.Activity;
			J.PrevActivityEnd = Time;
			Emit(EEvent::Leave, J);
		}
		if (J.Partner >= 0)
		{
			FPerson& Q = People[(size_t)J.Partner];
			if (Q.Partner == J.Id)
			{
				Q.Partner = -1;
				Emit(EEvent::TalkEnd, Q, J.Id);
			}
			J.Partner = -1;
		}
		Unreserve(J);
		DropBike(J);
		J.Activity = Act;
		J.Place = A.Place;
		J.Slot = A.Slot;        // (theirs, not held: they stand by it)
		J.Program = -1;
		J.Minutes = (float)Minutes;
		J.Why = Why;
		J.Choices++;
		J.State = EState::Doing;
		J.StateStart = Time;
		J.Until = Time + Minutes * 60.0;
		J.Path.clear();
		J.PathI = 0;
		J.Pose = EPose::Walk;
		J.Speed = 0.f;
		J.bHurry = false;
		J.BreathAt = -1;
		J.bIndoors = false;
		J.OffGrid = -1;
		J.MeetFor = J.DoorFor = J.WatchFor = 0.f;
		J.MeetWith = J.WatchWho = -1;
		Emit(EEvent::Start, J);
	}

	bool FWorld::JoinWalk(FPerson& J, FPerson& A)
	{
		const FActivity& AA = Activities[(size_t)A.Activity];
		const int K = A.WalkMate[0] < 0 ? 0 : (A.WalkMate[1] < 0 ? 1 : -1);
		if (K < 0 || A.Slot < 0 || J.Age < AA.MinAge || J.Age > AA.MaxAge || (J.Age < 12 && Kin(J, A) != 2) || A.Until - Time < 600.0)
		{
			return false;
		}
		SwitchTo(J, A.Activity, A, (A.Until - Time) / 60.0 + 0.5, "fell in with theirs");
		J.WalkWith = A.Id;
		J.WalkSide = (uint8_t)K;
		J.bTether = false;
		J.SocialAgainAt = Time + 1800.0;
		A.WalkMate[K] = J.Id;
		Walkers.push_back(J.Id);
		if (A.Path.empty())
		{
			A.WanderAt = std::max(A.WanderAt, Time + 6.0);     // (waits for them to come up)
		}
		WalkJoins++;
		Emit(EEvent::StreetMeet, J, A.Id);
		return true;
	}

	bool FWorld::JoinHuddle(FPerson& J, FPerson& A)
	{
		const int N = A.Huddle == A.Id ? A.HuddleN : 0;
		// (four at most; and a chat on for twenty minutes is nearly over: nobody new comes up to it)
		if (N >= 3 || (N == 0 && A.Partner >= 0) || HuddleAct < 0 || A.Slot < 0 || (N > 0 && Time - A.HuddleFrom > 1200.0))
		{
			return false;
		}
		const float Yaw = N > 0 ? A.HuddleYaw : (IsSeated(A.Pose) ? A.Yaw : PursuitYawTo(A.Pos, J.Pos));
		const V3 F = PursuitFwd(Yaw), R = PursuitSide(Yaw);
		const double Minutes = 5.0 + 13.0 * PursuitUnit(PursuitMix((uint32_t)J.Id, (uint32_t)A.Id, (uint32_t)(int64_t)Time));
		bool bSeat = false;
		V3 To;
		if (IsSeated(A.Pose))
		{
			// a free seat beside them (the same bench, the next one along): they sit down with them
			int Seat = -1;
			float Best = 1.7f;
			const FSlot& Theirs = Slots[(size_t)A.Slot];
			for (const int SI : Places[(size_t)Theirs.Place].Slots)
			{
				const FSlot& S = Slots[(size_t)SI];
				const float D = (S.Pos - A.Pos).Len2D();
				if (SI != A.Slot && S.Kind == Theirs.Kind && D < Best && S.Free(J.Id))
				{
					Best = D;
					Seat = SI;
				}
			}
			bSeat = Seat >= 0 && HuddleSitAct >= 0 && Start(J, HuddleSitAct, Seat, Minutes, false, "sat down with theirs");
			// else stood before them
			To = A.Pos + F * 1.15f + R * (N == 0 ? 0.f : (N == 1 ? 0.75f : -0.75f));
		}
		else
		{
			// a ring: the first across from them, the next at the sides
			const V3 C = A.Pos + F * 0.6f;
			To = N == 0 ? C + F * 0.6f : C + R * (N == 1 ? 0.6f : -0.6f);
		}
		if (!bSeat)
		{
			SwitchTo(J, HuddleAct, A, Minutes, "stopped with theirs");
			To.Z = GroundAt(To);
			if ((To - J.Pos).Len2D() > 4.f)
			{
				OutdoorWay(J.Pos, To, J.Path);
			}
			else
			{
				FPerson::FWay W;
				W.P = To;
				J.Path.push_back(W);
			}
			J.PathI = 0;
		}
		J.Huddle = A.Id;
		A.HuddleFrom = N == 0 ? Time : A.HuddleFrom;
		A.Huddle = A.Id;
		A.HuddleN = (uint8_t)(N + 1);
		A.HuddleYaw = Yaw;
		J.Partner = A.Id;
		if (A.Partner < 0)
		{
			A.Partner = J.Id;
			Emit(EEvent::TalkStart, A, J.Id);
		}
		J.SocialAgainAt = Time + 2400.0;
		// the one they came to stays for the talk (a walker stops on their round, turned to them; not past a duty's end)
		const double End = Time + Minutes * 60.0 + 60.0;
		bool bSleep = false;
		if (DutyNow(A, bSleep) < 0)
		{
			A.Until = std::max(A.Until, std::min(End, A.Until + 1200.0));
		}
		if (Activities[(size_t)A.Activity].bWander)
		{
			A.WanderAt = std::max(A.WanderAt, End);
		}
		if (!IsSeated(A.Pose) && A.Activity != MindAct)
		{
			A.Pose = EPose::Talk;
			A.Yaw = Yaw;
		}
		Huddles += N == 0 ? 1 : 0;
		HuddleJoins++;
		return true;
	}

	namespace
	{
		/** Whether one of their household goes the same way beside them (home from the outing, a child from play): they
		 *  don't leave them for a chat with somebody else. */
		bool WithTheirs(const FWorld& W, const FPerson& P)
		{
			if (P.Home < 0 || P.Household.empty())
			{
				return false;
			}
			for (const int R : W.Places[(size_t)P.Home].Residents)
			{
				const FPerson& Q = W.People[(size_t)R];
				if (R != P.Id && Q.Household == P.Household && Q.State == EState::Going && Q.Place == P.Place && (Q.Pos - P.Pos).Len2D() < 15.f)
				{
					return true;
				}
			}
			return false;
		}
	}

	void FWorld::Socials()
	{
		if (bRain || Hour < 7.f || Hour > 22.5f || TempC < -6.f)
		{
			return;
		}
		// who may be gone up to (standing or sitting about out of doors, or on a walk somebody may fall in with), and who
		// has time on their hands to go up to one of theirs (on their way somewhere they chose, or standing about)
		static thread_local std::vector<int> Hosts, Comers;
		Hosts.clear();
		Comers.clear();
		for (const FPerson& P : People)
		{
			if (P.Activity < 0 || P.bIndoors || P.Age < 5 || P.WalkWith >= 0 || P.CompanyCall >= 0 || P.OffGrid >= 0 || (P.Today & TodayCold))
			{
				continue;
			}
			const FActivity& A = Activities[(size_t)P.Activity];
			if (!A.bFree || A.bGather || P.Activity == SleepAct || A.LoopMax > 0.f || A.DipMax > 0.f || A.bSnow)
			{
				continue;
			}
			if (P.State == EState::Doing)
			{
				if (P.Slot < 0 || MeetNow(P, A) || InsideShell(P))
				{
					continue;
				}
				const bool bWalk = A.Company > 0.f && A.bWander;
				const bool bStill = P.Path.empty() && (IsSeated(P.Pose) || P.Pose == EPose::Stand || P.Pose == EPose::Look || (P.Pose == EPose::Talk && P.Huddle == P.Id));
				if ((bStill || bWalk) && !A.bHuddle && (P.Huddle < 0 ? P.Partner < 0 : P.Huddle == P.Id && P.HuddleN < 3) && Hosts.size() < 240)
				{
					Hosts.push_back(P.Id);
				}
				bool bSleep = false;
				if (P.Path.empty() && P.Huddle < 0 && P.Partner < 0 && P.WalkMate[0] < 0 && P.WalkMate[1] < 0 && !A.bHuddle && P.Activity != MindAct
					&& !IsSeated(P.Pose) && Time - P.StateStart > 90.0 && Time >= P.SocialAgainAt && PursuitIdle(*this, P) && !AppointmentNear(P, 0.6f)
					&& Comers.size() < 400 && DutyNow(P, bSleep) < 0 && !MeetNow(P, A))
				{
					Comers.push_back(P.Id);     // (not one at a duty that is also a pastime: the starlings' counter)
				}
			}
			else if (P.State == EState::Going && P.Pose == EPose::Walk && P.Bike < 0 && P.BikeAct == EBikeAct::None && !P.bHurry && !P.bTrain
				&& P.MeetFor <= 0.f && P.DoorFor <= 0.f && P.HoldFor <= 0.f && P.WatchFor <= 0.f && Time >= P.SocialAgainAt && P.WalkMate[0] < 0
				&& P.WalkMate[1] < 0 && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0 && PursuitIdle(*this, P)
				&& !AppointmentNear(P, 0.6f) && FreeHoursLeft(P) > 0.75f && Comers.size() < 400 && !WithTheirs(*this, P))
			{
				Comers.push_back(P.Id);
			}
		}
		if (Hosts.empty() || Comers.empty())
		{
			return;
		}
		// (by their X: each comer looks only along the stretch of the list within reach)
		std::sort(Hosts.begin(), Hosts.end(), [this](int L, int R) { return People[(size_t)L].Pos.X < People[(size_t)R].Pos.X; });
		const uint32_t Tick = (uint32_t)(int64_t)(Time / 4.0);
		const float Evening = Hour > 17.f && Hour < 21.5f ? 1.5f : 1.f;
		for (const int C : Comers)
		{
			FPerson& J = People[(size_t)C];
			if (J.Huddle >= 0 || J.WalkWith >= 0 || J.Partner >= 0 || J.WalkMate[0] >= 0 || J.WalkMate[1] >= 0)
			{
				continue;       // (somebody came up to them this very look)
			}
			const float X0 = J.Pos.X - 12.f;
			size_t First = (size_t)(std::lower_bound(Hosts.begin(), Hosts.end(), X0, [this](int L, float X) { return People[(size_t)L].Pos.X < X; }) - Hosts.begin());
			for (size_t HI = First; HI < Hosts.size() && People[(size_t)Hosts[HI]].Pos.X <= J.Pos.X + 12.f; HI++)
			{
				const int H = Hosts[HI];
				FPerson& A = People[(size_t)H];
				const V3 D = A.Pos - J.Pos;
				if (H == C || std::fabs(D.X) > 12.f || std::fabs(D.Y) > 12.f || std::fabs(D.Z) > 2.f || A.Island != J.Island || A.WalkWith >= 0)
				{
					continue;
				}
				const float Dist = D.Len2D();
				if (Dist > 12.f || Dist < 0.4f || (A.Huddle == A.Id ? A.HuddleN >= 3 : A.Partner >= 0 || A.Huddle >= 0))
				{
					continue;
				}
				const int K = Kin(J, A);
				if (K < 0)
				{
					continue;
				}
				// a few seconds' chance at every look: friends and their own more, the sociable more, the evening most
				const float Chance = (K > 0 ? 0.08f : 0.035f) * (0.4f + J.Social) * Evening * (A.Huddle == A.Id ? 1.3f : 1.f);
				if (PursuitUnit(PursuitMix((uint32_t)J.Id, (uint32_t)A.Id, Tick ^ 0x5ca1u)) >= Chance)
				{
					continue;
				}
				const FActivity& AA = Activities[(size_t)A.Activity];
				const bool bWalk = AA.Company > 0.f && AA.bWander;
				const bool bStill = A.Path.empty() && A.Speed <= 0.05f;
				if ((bWalk && Dist < 10.f && JoinWalk(J, A)) || (bStill && (!bWalk || A.WalkMate[0] < 0) && JoinHuddle(J, A)))
				{
					break;
				}
			}
		}
	}
}

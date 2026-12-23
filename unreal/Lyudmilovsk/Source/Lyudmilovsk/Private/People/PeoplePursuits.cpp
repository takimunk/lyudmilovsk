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
		// (nothing from a tent that has shut meanwhile or sells none, and nothing for a child whose grown-up has walked off)
		if (A.GivesThing >= 0 && (A.GivesLikes.empty() || PursuitLikes(P, A.GivesLikes)) && ConditionOk(A)
			&& A.GivesHere(P.Slot >= 0 ? Slots[(size_t)P.Slot].Place : P.Place)
			&& !(A.bKidsWith && P.Age < 14 && !GrownUpBy(P, 40.f))
			&& P.Things[A.GivesThing] < Things[(size_t)A.GivesThing].Max
			&& PursuitUnit(PursuitMix((uint32_t)P.Id, (uint32_t)P.Activity, (uint32_t)(int64_t)(Time / 60.0))) < A.GivesChance)
		{
			GiveThing(P, A.GivesThing, A.GivesN);
			if (A.bTreat && P.Age >= 18 && P.Home >= 0 && !P.Household.empty())
			{
				// one for each of the children of their home who came along (a sweet at the fair's tent)
				for (const int R : Places[(size_t)P.Home].Residents)
				{
					FPerson& Q = People[(size_t)R];
					if (R != P.Id && Q.Household == P.Household && Q.Age < 14 && !Q.Things[A.GivesThing] && !Q.bIndoors
						&& (Q.State == EState::Doing || Q.State == EState::Going) && (Q.Pos - P.Pos).Len2D() < 40.f)
					{
						GiveThing(Q, A.GivesThing, 1);
						Treats++;
					}
				}
			}
		}
	}

	void FWorld::TogetherLeave(FPerson& P, int FromAct, int HomeAct)
	{
		if (P.Home < 0 || P.Household.empty())
		{
			return;
		}
		const auto At = [FromAct](const FPerson& Q) { return Q.Activity == FromAct && (Q.State == EState::Doing || Q.State == EState::Settling); };
		for (const int R : Places[(size_t)P.Home].Residents)
		{
			const FPerson& Q = People[(size_t)R];
			if (R != P.Id && Q.Household == P.Household && Q.Age >= 18 && At(Q))
			{
				return;     // another grown-up of theirs stays with them
			}
		}
		for (const int R : Places[(size_t)P.Home].Residents)
		{
			FPerson& Q = People[(size_t)R];
			if (R != P.Id && Q.Household == P.Household && Q.Age < 18 && At(Q) && (Q.Pos - P.Pos).Len2D() < 80.f)
			{
				Q.HomeWith = HomeAct >= 0 ? HomeAct : Q.HomeWith;
				Q.Until = std::min(Q.Until, Time + 1.0 + 4.0 * Rand(P.Rng));
			}
		}
	}

	bool FWorld::GrownUpBy(const FPerson& P, float Within) const
	{
		if (P.Home < 0 || P.Household.empty())
		{
			return false;
		}
		for (const int R : Places[(size_t)P.Home].Residents)
		{
			const FPerson& Q = People[(size_t)R];
			if (R != P.Id && Q.Household == P.Household && Q.Age >= 18 && Q.bIndoors == P.bIndoors && Q.Island == P.Island
				&& Q.State != EState::Away && Q.State != EState::Riding && Q.State != EState::Waiting && (Q.Pos - P.Pos).Len2D() < Within)
			{
				return true;
			}
		}
		return false;
	}

	float FWorld::TogetherScore(const FPerson& P, const FActivity& A) const
	{
		const int Ai = (int)(&A - Activities.data());
		const bool bHouse = P.Home >= 0 && !P.Household.empty();
		float More = 0.f;
		if (A.bKidsWith && P.Age < 14 && !GrownUpBy(P, 40.f))
		{
			return -1e9f;       // a ride, a sweet at a tent: a child only with a grown-up of theirs by
		}
		if (A.bFamily)
		{
			if (!bHouse)
			{
				return -1e9f;
			}
			// a child of theirs about (awake, near: to bring along), and whoever of theirs is at it or on the way already
			bool bKid = false, bGrownUpAt = false, bTheirsAt = false;
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				const FPerson& Q = People[(size_t)R];
				if (R == P.Id || Q.Household != P.Household)
				{
					continue;
				}
				const bool bAt = Q.Activity == Ai && (Q.State == EState::Going || Q.State == EState::Doing || Q.State == EState::Settling);
				bTheirsAt |= bAt;
				bGrownUpAt |= bAt && Q.Age >= 18;
				bKid |= Q.Age < 14 && Q.Activity != SleepAct && Q.State != EState::Away && Q.Island == P.Island && (Q.Pos - P.Pos).Len2D() < 60.f;
			}
			if (P.Age < 18)
			{
				// nobody under eighteen sets out for it: they come with theirs
				if (!bGrownUpAt)
				{
					return -1e9f;
				}
				More += 1.5f;
			}
			else if (!bTheirsAt && !bKid)
			{
				return -1e9f;       // no child of theirs about to take
			}
			else
			{
				More += bTheirsAt ? 1.f : 0.f;
			}
		}
		if (A.bFriends && !P.Friends.empty())
		{
			if (!P.bFriendIds)
			{
				P.bFriendIds = true;
				P.FriendIds.clear();
				for (const FPerson& Q : People)
				{
					if (Q.Id != P.Id && std::find(P.Friends.begin(), P.Friends.end(), Q.Key) != P.Friends.end())
					{
						P.FriendIds.push_back(Q.Id);
					}
				}
			}
			for (const int F : P.FriendIds)
			{
				const FPerson& Q = People[(size_t)F];
				if (Q.Activity == Ai && (Q.State == EState::Going || Q.State == EState::Doing || Q.State == EState::Settling))
				{
					More += 1.f;    // a friend of theirs there already: off to join them
					break;
				}
			}
		}
		return More;
	}

	void FWorld::TogetherCall(FPerson& P, int Act)
	{
		const FActivity& A = Activities[(size_t)Act];
		// (the look-up: what they do now is weighed again within a few seconds; whoever has better to do stays)
		const auto Call = [this, &P, Act](FPerson& Q, float Within)
		{
			if (Q.Id != P.Id && Q.Activity != Act && Q.State == EState::Doing && Q.Island == P.Island && (Q.Pos - P.Pos).Len2D() < Within
				&& Q.Activity >= 0 && Activities[(size_t)Q.Activity].bFree && !Activities[(size_t)Q.Activity].bStaff)
			{
				Q.Recheck = std::min(Q.Recheck, 1.f + 5.f * Rand(P.Rng));
			}
		};
		if (A.bFamily && P.Age >= 18 && P.Home >= 0 && !P.Household.empty())
		{
			// the grown-up takes the children (and whoever else of theirs is about)
			for (const int R : Places[(size_t)P.Home].Residents)
			{
				if (People[(size_t)R].Household == P.Household)
				{
					Call(People[(size_t)R], 60.f);
				}
			}
		}
		if (A.bFriends && P.bFriendIds)
		{
			// friends about town hear of it (a call, a word in passing): those not far off may come too
			for (const int F : P.FriendIds)
			{
				Call(People[(size_t)F], 300.f);
			}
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
			// what comes to the door every morning (the paper they take by post): the same people every day, those its
			// errand is for; the others buy theirs
			for (int T = 0; T < (int)Things.size(); T++)
			{
				const FThing& Th = Things[(size_t)T];
				if (Th.Daily <= 0.f)
				{
					continue;
				}
				for (FPerson& P : People)
				{
					if (P.Things[T] || !P.bTown || P.StayCycle > 0 || P.Home < 0 || PursuitUnit(PursuitMix((uint32_t)P.Id, (uint32_t)T + 211u, Opt.Seed)) >= Th.Daily)
					{
						continue;
					}
					bool bFor = false;
					for (const FActivity& A : Activities)
					{
						bFor |= A.bGet && A.GivesThing == T && P.Age >= A.MinAge && P.Age <= A.MaxAge;
					}
					if (bFor)
					{
						P.Things[T] = 1;
						P.ThingDay[T] = Day;
						P.ThingUse[T] = 0;
					}
				}
			}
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

	int FWorld::ShowNear(const V3& At, float Within) const
	{
		int Best = -1;
		float BestD = Within;
		for (const int Id : ShowsNow)
		{
			const FPerson& Q = People[(size_t)Id];
			const V3 D = Q.Pos - At;
			if (std::fabs(D.Z) > 1.5f || Q.State != EState::Doing)
			{
				continue;
			}
			const float Dist = D.Len2D();
			if (Dist < BestD)
			{
				BestD = Dist;
				Best = Id;
			}
		}
		return Best;
	}

	void FWorld::Onlookers()
	{
		ShowsNow.clear();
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
		ShowsNow.assign(Shows.begin(), Shows.end());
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
			// (nor the seat the hero sits on: FWorld::HoldHeroSlot)
			if (SI == Slot || !Slots[(size_t)SI].Free(P.Id) || Slots[(size_t)SI].bHeld)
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
			|| Q.WalkMate[1] >= 0 || Q.Huddle >= 0 || Q.Island != P.Island || (Q.Pos - P.Pos).Len2D() > 25.f || (Q.Today & TodayCold)
			|| Q.Why == "ordered")      // (sent to it by the game, a test, the console: kept till its time is up, as Interrupt keeps it)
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
				EndAtStand(P, P.Slot, P.Path);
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
		P.bStood = false;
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

	void FWorld::StandBy(FPerson& P, FPerson& L)
	{
		// docs/people_spacing.md 4: a couple close (0.5-0.6 m), a child by their own grown-up, a friend a step off; on the
		// side they walked on, else the other, else a little behind; not onto anybody else standing there (or coming to)
		const bool bHouse = !P.Household.empty() && P.Household == L.Household;
		const bool bKid = bHouse && (P.Age < 14 || L.Age < 14);
		const bool bCouple = bHouse && !bKid && P.Age >= 18 && L.Age >= 18 && std::abs(P.Age - L.Age) <= 15;
		const uint32_t H = PursuitMix((uint32_t)P.Id, (uint32_t)L.Id, 0x57a9du);
		const float U1 = PursuitUnit(H), U2 = PursuitUnit(PursuitMix(H, 1u, 2u)), U3 = PursuitUnit(PursuitMix(H, 3u, 4u));
		const float Gap = bCouple ? 0.5f + 0.1f * U1 : (bKid ? 0.55f + 0.12f * U1 : 0.72f + 0.25f * U1);
		const float Back = bKid ? 0.05f + 0.1f * U2 : (U2 - 0.5f) * 0.3f;
		const float First = P.WalkSide ? -1.f : 1.f;
		const V3 F = PursuitFwd(L.Yaw), R = PursuitSide(L.Yaw);
		const float Tries[4][2] = { { First * Gap, Back }, { -First * Gap, Back }, { First * 0.5f, 0.65f }, { -First * 0.5f, 0.65f } };
		int Pick = 0;
		for (int K = 0; K < 4; K++)
		{
			const V3 C = L.Pos + R * Tries[K][0] - F * Tries[K][1];
			bool bClear = !bHasGround || OffWalkGrid(C) || Ground.Walkable(C.X, C.Y);
			for (const FPerson& Q : People)
			{
				if (!bClear)
				{
					break;
				}
				if (Q.Id == P.Id || Q.Id == L.Id || Q.Pose == EPose::Hidden || Q.State == EState::Away || Q.State == EState::Riding
					|| std::fabs(Q.Pos.X - C.X) > 3.f || std::fabs(Q.Pos.Y - C.Y) > 3.f)
				{
					continue;
				}
				// (where they stand, or will: another of the leader's stood by them already, one walking to their spot)
				const V3 At = Q.WalkWith == L.Id && Q.bStood ? Q.StoodAt : (Q.State == EState::Going && !Q.Path.empty() ? Q.Path.back().P : Q.Pos);
				bClear = (At - C).Len2D() >= 0.6f || std::fabs(At.Z - C.Z) > 1.2f;
			}
			if (bClear)
			{
				Pick = K;
				break;
			}
		}
		P.bStood = true;
		P.StoodAt = L.Pos + R * Tries[Pick][0] - F * Tries[Pick][1];
		// turned to them a little (more a friend, who talks; a couple look the same way)
		const float Mag = bCouple ? 6.f + 10.f * U3 : 12.f + 18.f * U3;
		P.StoodTurn = (Tries[Pick][0] > 0.f ? -1.f : 1.f) * Mag;
		// and the leader a few degrees to them, as they come up (a look or a stand: a talk is turned already)
		if (L.Pose == EPose::Look || L.Pose == EPose::Stand)
		{
			L.Yaw += (Tries[Pick][0] > 0.f ? 1.f : -1.f) * (3.f + 5.f * U2);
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
				EndAtStand(P, P.Slot, P.Path);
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
		// their place: walking, a step to one side of them (one behind, a little to the side, where there is no ground
		// beside them: a narrow way); stood, a place by them picked once as the leader stops (StandBy) and kept
		const bool bWalking = L.Speed > 0.05f && L.Pose == EPose::Walk;
		V3 To;
		if (bWalking)
		{
			P.bStood = false;
			const float Side = (P.WalkSide ? -1.f : 1.f) * 0.7f;
			To = L.Pos + PursuitSide(L.Yaw) * Side;
			if (bHasGround && !OffWalkGrid(To) && !Ground.Walkable(To.X, To.Y))
			{
				To = L.Pos - PursuitFwd(L.Yaw) * 0.85f + PursuitSide(L.Yaw) * (Side * 0.3f);
			}
		}
		else
		{
			if (!P.bStood)
			{
				StandBy(P, L);
			}
			To = V3(P.StoodAt.X, P.StoodAt.Y, L.Pos.Z);
		}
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
			P.Yaw = Far > 1.f ? PursuitYawTo(P.Pos, To) : (bWalking ? L.Yaw : PursuitYawTo(P.Pos, To));
		}
		else
		{
			// stood by them: looking where they look, a little turned to them, now and then fully to them for a word
			const bool bWord = ((int64_t)(Time / 25.0) + P.Id) % 3 == 0;
			P.Speed = 0.f;
			P.Pose = bWord ? EPose::Talk : (L.Pose == EPose::Look ? EPose::Look : EPose::Stand);
			P.Yaw = bWord ? PursuitYawTo(P.Pos, L.Pos) : L.Yaw + P.StoodTurn;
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
			NoteLeft(J);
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
		// (nor one sent somewhere by the game, a test, the console: kept as CanAsk keeps it)
		if (K < 0 || A.Slot < 0 || J.Age < AA.MinAge || J.Age > AA.MaxAge || (J.Age < 12 && Kin(J, A) != 2) || A.Until - Time < 600.0
			|| J.Why == "ordered")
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
		// (nobody sent somewhere by the game, a test, the console: kept as CanAsk keeps it)
		if (N >= 3 || (N == 0 && A.Partner >= 0) || HuddleAct < 0 || A.Slot < 0 || (N > 0 && Time - A.HuddleFrom > 1200.0) || J.Why == "ordered")
		{
			return false;
		}
		// (not aboard the motor ship: its decks are off the walk grid and the ship has its own company, tools/ship)
		if (OffWalkGrid(A.Pos) || OffWalkGrid(J.Pos))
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
				if (SI != A.Slot && S.Kind == Theirs.Kind && D < Best && S.Free(J.Id) && !S.bHeld)
				{
					Best = D;
					Seat = SI;
				}
			}
			bSeat = Seat >= 0 && HuddleSitAct >= 0 && Start(J, HuddleSitAct, Seat, Minutes, false, "sat down with theirs");
		}
		if (!bSeat)
		{
			// a ring 1.2 m across (stood before them if they sit): the first across from them, the next at the sides. The
			// place in it is the first nobody stands on: not one of the ring's (one gone left a gap: the next comes into
			// it, not onto whoever stands at the side), nor somebody standing by (docs/people_spacing.md)
			// (and a wider ring after it, 1.5 m across, for when the near one is crowded)
			V3 Ring[8];
			if (IsSeated(A.Pose))
			{
				Ring[0] = A.Pos + F * 1.15f;
				Ring[1] = Ring[0] + R * 0.75f;
				Ring[2] = Ring[0] - R * 0.75f;
				Ring[3] = A.Pos + F * 1.45f;
				Ring[4] = Ring[3] + R * 0.85f;
				Ring[5] = Ring[3] - R * 0.85f;
				Ring[6] = A.Pos + F * 0.6f + R * 1.3f;
				Ring[7] = A.Pos + F * 0.6f - R * 1.3f;
			}
			else
			{
				const V3 C = A.Pos + F * 0.6f;
				Ring[0] = C + F * 0.6f;
				Ring[1] = C + R * 0.6f;
				Ring[2] = C - R * 0.6f;
				const V3 C2 = A.Pos + F * 0.75f;
				Ring[3] = C2 + F * 0.75f;
				Ring[4] = C2 + R * 0.75f;
				Ring[5] = C2 - R * 0.75f;
				// (or at their side, turned to them)
				Ring[6] = A.Pos + R * 0.9f;
				Ring[7] = A.Pos - R * 0.9f;
			}
			// (not a ruled ring: each place a hand's width this way or that, by who comes, docs/people_spacing.md 4)
			for (int K = 0; K < 8; K++)
			{
				const uint32_t RH = PursuitMix((uint32_t)J.Id, (uint32_t)A.Id, 0x41a7u + (uint32_t)K);
				Ring[K] = Ring[K] + F * ((PursuitUnit(RH) - 0.5f) * 0.2f) + R * ((PursuitUnit(PursuitMix(RH, 7u, 9u)) - 0.5f) * 0.2f);
			}
			// (the cost of a place: one of the ring on it, somebody standing there or on their way to stand there, a spot of
			// the place's that somebody may come to)
			int Pick = -1, PickCost = 1 << 30;
			const FPlace& Here = Places[(size_t)Slots[(size_t)A.Slot].Place];
			for (int K = 0; K < 8; K++)
			{
				int Cost = K < 3 ? 0 : 2;
				for (const FPerson& Q : People)
				{
					if (Q.Id == J.Id || Q.Id == A.Id || Q.Pose == EPose::Hidden || Q.State == EState::Away || Q.State == EState::Riding)
					{
						continue;
					}
					// (on the way: where they will stand)
					const V3 At = Q.State == EState::Going && !Q.Path.empty() ? Q.Path.back().P : Q.Pos;
					if (std::fabs(At.X - Ring[K].X) < 0.5f && std::fabs(At.Y - Ring[K].Y) < 0.5f && (At - Ring[K]).Len2D() < 0.5f)
					{
						Cost += Q.Huddle == A.Id ? 1000 : 10;
					}
				}
				for (const int SI : Here.Slots)
				{
					// (a spot somebody may come to: theirs to stand on, 10)
					const FSlot& Sl = Slots[(size_t)SI];
					const int Held = 10;
					Cost += (Sl.Pos - Ring[K]).Len2D() < 0.55f ? Held : 0;
					for (const V3& St : Sl.Stands)
					{
						Cost += (St - Ring[K]).Len2D() < 0.55f ? Held : 0;
					}
				}
				if (Cost < PickCost)
				{
					PickCost = Cost;
					Pick = K;
				}
			}
			if (Pick < 0 || PickCost >= 10)
			{
				return false;       // (no room for one more here)
			}
			To = Ring[Pick];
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
			// (not one on a break from their duty, on the way to its bite: fallen in with a friend's walk, the break was spent
			// walking, back at the duty still hungry they were off on the same break again within minutes)
			else if (P.State == EState::Going && P.Pose == EPose::Walk && P.Bike < 0 && P.BikeAct == EBikeAct::None && !P.bHurry && !P.bTrain
				&& !P.bOnBreak && P.MeetFor <= 0.f && P.DoorFor <= 0.f && P.HoldFor <= 0.f && P.WatchFor <= 0.f && Time >= P.SocialAgainAt && P.WalkMate[0] < 0
				&& P.WalkMate[1] < 0 && P.PathI < (int)P.Path.size() && P.Path[(size_t)P.PathI].Kind == 0 && PursuitIdle(*this, P)
				&& !AppointmentNear(P, 0.6f) && FreeHoursLeft(P) > 0.75f && Comers.size() < 400 && !WithTheirs(*this, P)
				&& !P.bOnBreak)     // (on their way to a bite in a break from work: not stopped for a chat, then off for it again)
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

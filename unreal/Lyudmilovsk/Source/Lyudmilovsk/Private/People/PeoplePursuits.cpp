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
		return Out;
	}
}

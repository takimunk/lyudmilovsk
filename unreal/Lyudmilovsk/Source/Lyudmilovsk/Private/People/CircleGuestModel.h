// The hero at the circles' meetings (docs/circles.md), in plain C++ (no Unreal types) so tools/peoplesim can run it outside
// the engine. The circles themselves are the people's life's (FWorld::Circles, circles.json, docs/town_pursuits.md): six
// handfuls of townsfolk who meet every week at the same place. This is the hero's side of them:
//  - the invitation: a member met in town a day or two before a meeting tells him when and where (TownInvite), or the
//    circle calls him over when he stands by a meeting (Tick);
//  - the meeting itself: "E" to join, then three rounds, each a member's line, something for him to do on "E" and his own
//    line; walking away ends it (two rounds of three still count);
//  - what comes of it: a visit a meeting day, the stamp of the first visit, the circle's gift on becoming a regular
//    (three visits), one of their own after six; a deed of the circle's kind done beside them (a fish caught on the pier
//    with the anglers, a tune at the bonfire) is remembered apart; the members' bonds grow (the game's side: ULyudFriends);
//  - the reminder on a meeting's day (the evening before for the dawn anglers), and "where have you been" after two
//    meetings missed;
//  - the month's occasion (the people's life decides its day: FWorld::CirclesNow; the game tells the model, SetToday):
//    its own three rounds (words numbered from OccWords + 1), and at its end the occasion counted; at the anglers'
//    contest whoever lands the most fish wins, and he may win the prize only as one of their own.
// Saved as a flat map. Data: Content/PeopleData/circle_guest.json (tools/circles/build_circles.py). The game's side:
// ULyudCircles (Public/People/LyudCircles.h).
//
// Days are whole game days since the game began (day 0 = 2026-10-20, a Tuesday); weekdays 0 Monday .. 6 Sunday.
#pragma once

#include "People/MiniJson.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace LyudCircleGuest
{
	struct FRules
	{
		/** A meeting is on while this many of its members are at it. */
		int MinThere = 2;
		/** How near a member at the meeting he must be for the circle to notice him, and for the rounds (m). */
		float NearM = 9.f;
		/** Standing by a meeting this long, he is called over (s). */
		float WatchSec = 4.f;
		/** A member met in town invites him from this near (m), after this long near them (s; at once if they know him). */
		float InviteNearM = 5.f;
		float InviteNearSec = 3.f;
		/** ... and only this many days before the circle's next meeting (0: on its day, before it begins). */
		int InviteAheadDays = 2;
		/** The first round begins this long after he joined, a round's "E" comes this long after its line, the next round
		 *  this long after his own line, the goodbye this long after the last (s). */
		float FirstRoundSec = 4.f;
		float PromptSec = 2.5f;
		float RoundGapSec = 8.f;
		float ByeSec = 4.f;
		/** This far from every member (m) for this long (s), or the meeting over: he has left. */
		float AwayM = 16.f;
		float AwaySec = 20.f;
		/** Rounds of a meeting that make it a visit when he leaves early. */
		int RoundsForVisit = 2;
		/** Visits that make him a regular (the circle's gift) and one of their own. */
		int RegularVisits = 3;
		int MemberVisits = 6;
		/** Meetings missed since his last visit before somebody asks where he has been. */
		int MissedAsk = 2;
		/** The reminder: this long before the meeting's hour (h); a meeting before EarlyHour is told the evening before,
		 *  from EveHour. */
		float RemindAheadH = 2.f;
		float EarlyHour = 8.f;
		float EveHour = 20.f;
		/** The life's window of a meeting round its hour (FWorld::MeetNow 4). */
		float Before = 0.5f;
		float After = 1.25f;
	};

	struct FCircle
	{
		std::string Id;
		/** Weekdays (bit 0 Monday) and the hour, as circles.json has them (Bind). */
		int Days = 0;
		float Hour = 0.f;
		std::string Place;
		int Rounds = 3;
		/** Sets of rounds ("sets"): the first visit plays the first, after it they take turns by his visits (FModel::SetNow). */
		int Sets = 1;
		/** A deed of the circle's kind: a game event (ULyudQuests::Notify) while he is at the meeting; "" none. Target "" any. */
		std::string DeedEvent, DeedTarget;
		/** The gift on becoming a regular: an item id and how many. */
		std::string Gift;
		int GiftCount = 1;
		/** Something of his pocket the circle is glad of ("bring": worms for the anglers), and what he is given for the road
		 *  at the goodbye when he brought it ("back"). "" none. Once a day. */
		std::string Bring, Back;
		int BackCount = 1;
		/** Who says the rounds when they can: "old" (the eldest there: the naturalists' leader), "" whoever's turn it is
		 *  (ULyudCircles::Say reads it from the json; kept here for the tests). */
		std::string Lead;
		/** How many wordings of the town invitation there are (line.town.circle.<id>.invite.<n>). */
		int Invites = 2;
		/** The month's occasion ("occasion": its id, "" none). Its rounds are words OccWords + 1 .. + Rounds. A contest
		 *  ("contest": the game event that counts, fish_caught): he wins when he lands more than the best of them that day
		 *  (BestOf), and is given Prize and the stamp PrizeStamp only as one of their own. */
		std::string Occasion, OccEvent, Prize, PrizeStamp;
		int PrizeCount = 1;
	};

	/** The number before an occasion's words: round n of it is r<OccWords + n>, do<..>, hero<..>. */
	constexpr int OccWords = 100;

	struct FData
	{
		FRules R;
		std::vector<FCircle> Circles;

		bool Load(const std::string& Json, std::string& Error)
		{
			LyudJson::FValue Root;
			if (!LyudJson::Parse(Json, Root, Error))
			{
				return false;
			}
			Circles.clear();
			R = FRules();
			const LyudJson::FValue& Ru = Root["rules"];
			if (Ru.Type == LyudJson::FValue::Object)
			{
				R.MinThere = Ru["min_there"].I(R.MinThere);
				R.NearM = Ru["near_m"].F(R.NearM);
				R.WatchSec = Ru["watch_sec"].F(R.WatchSec);
				R.InviteNearM = Ru["invite_near_m"].F(R.InviteNearM);
				R.InviteNearSec = Ru["invite_near_sec"].F(R.InviteNearSec);
				R.InviteAheadDays = Ru["invite_ahead_days"].I(R.InviteAheadDays);
				R.FirstRoundSec = Ru["first_round_sec"].F(R.FirstRoundSec);
				R.PromptSec = Ru["prompt_sec"].F(R.PromptSec);
				R.RoundGapSec = Ru["round_gap_sec"].F(R.RoundGapSec);
				R.ByeSec = Ru["bye_sec"].F(R.ByeSec);
				R.AwayM = Ru["away_m"].F(R.AwayM);
				R.AwaySec = Ru["away_sec"].F(R.AwaySec);
				R.RoundsForVisit = Ru["rounds_for_visit"].I(R.RoundsForVisit);
				R.RegularVisits = Ru["regular_visits"].I(R.RegularVisits);
				R.MemberVisits = Ru["member_visits"].I(R.MemberVisits);
				R.MissedAsk = Ru["missed_ask"].I(R.MissedAsk);
				R.RemindAheadH = Ru["remind_ahead_h"].F(R.RemindAheadH);
				R.EarlyHour = Ru["early_hour"].F(R.EarlyHour);
				R.EveHour = Ru["eve_hour"].F(R.EveHour);
			}
			for (const LyudJson::FValue& V : Root["circles"].Items)
			{
				FCircle C;
				C.Id = V["id"].Str;
				C.Rounds = std::max(1, V["rounds"].I(3));
				C.Sets = std::max(1, V["sets"].I(1));
				C.DeedEvent = V["deed"]["event"].Str;
				C.DeedTarget = V["deed"]["target"].Str;
				C.Gift = V["gift"]["item"].Str;
				C.GiftCount = std::max(1, V["gift"]["count"].I(1));
				C.Bring = V["bring"]["item"].Str;
				C.Back = V["bring"]["back"].Str;
				C.BackCount = std::max(1, V["bring"]["count"].I(1));
				C.Lead = V["lead"].Str;
				C.Invites = std::max(1, V["invites"].I(2));
				C.Occasion = V["occasion"]["id"].Str;
				C.OccEvent = V["occasion"]["contest"].Str;
				C.Prize = V["occasion"]["prize"].Str;
				C.PrizeStamp = V["occasion"]["stamp"].Str;
				C.PrizeCount = std::max(1, V["occasion"]["count"].I(1));
				// (the days, the hour and the place are circles.json's: Bind)
				for (const LyudJson::FValue& D : V["days"].Items)
				{
					C.Days |= 1 << (D.I(0) % 7);
				}
				C.Hour = V["hour"].F(0.f);
				C.Place = V["place"].Str;
				if (C.Id.empty())
				{
					Error = "circle_guest.json: a circle with no id";
					return false;
				}
				Circles.push_back(C);
			}
			if (Circles.empty())
			{
				Error = "circle_guest.json: no circles";
				return false;
			}
			return true;
		}

		int Find(const std::string& Id) const
		{
			for (int I = 0; I < (int)Circles.size(); I++)
			{
				if (Circles[(size_t)I].Id == Id)
				{
					return I;
				}
			}
			return -1;
		}

		/** The life's own days, hour and place of a circle (circles.json) over the data's copy. */
		void Bind(const std::string& Id, int DaysMask, float Hour, const std::string& Place)
		{
			const int I = Find(Id);
			if (I >= 0)
			{
				Circles[(size_t)I].Days = DaysMask;
				Circles[(size_t)I].Hour = Hour;
				Circles[(size_t)I].Place = Place;
			}
		}
	};

	/** What he is to a circle. */
	enum class ELevel : uint8_t { Stranger, Invited, Guest, Regular, Member };

	enum class EEvent : uint8_t
	{
		/** Invited (N 0: by a member met in town, wording Arg; 1: called over at the meeting). */
		Invited,
		/** He joined (N 0: again, 1: his first time, 2: after meetings missed, Arg how many). */
		Welcome,
		/** A member's line of round N (1-based), then "E" is offered (Prompt), then his own line of round N. */
		RoundLine,
		HeroLine,
		/** The meeting's goodbye (said only when he stayed to the end). */
		Bye,
		/** The meeting counts (N: his visits now). After Bye, or alone when he left after enough rounds. */
		Visit,
		/** His first visit: the circle's stamp. */
		FirstVisit,
		/** A regular now: the circle's gift. One of their own now. */
		Regular,
		Member,
		/** He walked away before it counted (N: the rounds done today; he may come back). */
		Left,
		/** A deed of the circle's kind beside them (N: how many so far; the first gives its stamp). */
		Deed,
		/** The reminder (N 0: today, 1: tomorrow at dawn). */
		Remind,
		/** Joining, he had the thing the circle is glad of: it leaves his pocket (N: how many times so far). With Welcome. */
		Brought,
		/** At the goodbye of a meeting he brought something to: the circle's thing for the road. */
		Back,
		/** An occasion he was at counted (N: how many of the circle's so far; Arg: 0 an occasion, a contest: 1 he won
		 *  (the first win gives the stamp: Won), 2 one of them landed more, 3 he fished out of the contest, not yet one of
		 *  their own). With Visit. */
		Occasion,
	};

	struct FEvent
	{
		EEvent What;
		int Circle;
		int N;
		int Arg;
	};

	/** What the game sees of the meetings this moment: the one he is nearest (none: Circle -1). */
	struct FSeen
	{
		int Circle = -1;
		/** Its members at it now. */
		int There = 0;
		/** The nearest of them (m). */
		float NearestM = 1e9f;
		/** He carries the thing this circle is glad of (FCircle::Bring). */
		bool bBring = false;
	};

	struct FState
	{
		int InvitedDay = -1;
		int Visits = 0;
		int LastDay = -1;       // his last visit
		int Deeds = 0;
		int DeedDay = -1;
		bool bGift = false;
		int RemindDay = -1;     // the meeting day last reminded of
		int RoundsDay = -1;     // the day RoundsDone is of
		int RoundsDone = 0;
		int Brought = 0;        // how many meetings he brought the circle's thing to
		int BringDay = -1;      // the last of them
		int BackDay = -1;       // the day he was last given the thing for the road
		int Occs = 0;           // the occasions he was at
		int OccDay = -1;        // the day of the last of them
		int Won = 0;            // the contests he won
		int CatchDay = -1;      // the day Catch is of (not saved: a load the same morning starts the count again)
		int Catch = 0;          // the contest's event (fish) counted by him at it today
		bool bVisitedToday(int Day) const { return LastDay == Day; }
	};

	/** The circle's day as the people's life has it (FWorld::CirclesNow; SetToday): whether it meets, from what hour,
	 *  and whether it is the month's occasion. Not saved: the game sends it again every second. */
	struct FToday
	{
		int Day = -1;
		bool bMeets = false;
		float Hour = 0.f;
		bool bOcc = false;
	};

	enum class EPhase : uint8_t { None, Welcome, Line, Prompt, Hero, Bye };

	struct FModel
	{
		FData Data;
		std::vector<FState> States;
		std::vector<FToday> Todays;
		/** One town invitation a day at most. */
		int LastInviteDay = -1;

		// --- the meeting he is in (not saved: a load puts him outside it; the day's rounds are kept)
		int In = -1;
		EPhase Phase = EPhase::None;
		int Round = 0;          // 1-based, the round being played
		float Clock = 0.f;
		float Away = 0.f;
		// --- the meeting he stands by
		int By = -1;
		float Watch = 0.f;
		bool bByBring = false;  // he carries what the circle he stands by is glad of (the last Tick's FSeen)
		/** The meeting he was at at the last Tick (a deed counts there), whether he joined or not. */
		int At = -1;
		/**
		 * Whether circle C's meeting DaysAhead days from today will be held in the weather forecast for it (the town's
		 * life keeps an outdoor circle home in the frost: the activity's "temp"). Null: always. The game sets it
		 * (ULyudCircles: the weather's forecast at the meeting's hour); nobody invites him to, or reminds him of, a
		 * meeting that won't happen.
		 */
		std::function<bool(int C, int DaysAhead)> WeatherFits;
		bool Fits(int C, int DaysAhead) const { return !WeatherFits || WeatherFits(C, DaysAhead); }

		void Reset()
		{
			States.assign(Data.Circles.size(), FState());
			LastInviteDay = -1;
			In = By = At = -1;
			Phase = EPhase::None;
			Round = 0;
			Clock = Away = Watch = 0.f;
		}

		FState& S(int C) { if (States.size() != Data.Circles.size()) { States.resize(Data.Circles.size()); } return States[(size_t)C]; }

		/** The people's life's day of circle C (ULyudCircles every second; the sim's test the same). */
		void SetToday(int C, int Day, bool bMeets, float Hour, bool bOcc)
		{
			if (!Ok(C))
			{
				return;
			}
			if (Todays.size() != Data.Circles.size())
			{
				Todays.resize(Data.Circles.size());
			}
			FToday& T = Todays[(size_t)C];
			T.Day = Day;
			T.bMeets = bMeets;
			T.Hour = Hour;
			T.bOcc = bOcc && !Data.Circles[(size_t)C].Occasion.empty();
		}
		const FToday* TodayOf(int C, int Day) const { return C >= 0 && C < (int)Todays.size() && Todays[(size_t)C].Day == Day ? &Todays[(size_t)C] : nullptr; }
		/** It meets today (the life's word when it has given it, else its weekdays) and from what hour. */
		bool MeetsToday(int C, int Day, int Weekday) const { const FToday* T = TodayOf(C, Day); return T ? T->bMeets : MeetsOn(C, Weekday); }
		float HourToday(int C, int Day) const { const FToday* T = TodayOf(C, Day); return T ? T->Hour : (Ok(C) ? Data.Circles[(size_t)C].Hour : 0.f); }
		/** Today is the circle's occasion. */
		bool OccToday(int C, int Day) const { const FToday* T = TodayOf(C, Day); return T && T->bOcc; }
		/** The best of the members' catches at the contest of that day (1 to 3: the same for the same day). */
		static int BestOf(int C, int Day) { return 1 + ((Day * 7 + C * 3) % 3 + 3) % 3; }
		const FState* Sc(int C) const { return C >= 0 && C < (int)States.size() ? &States[(size_t)C] : nullptr; }
		bool Ok(int C) const { return C >= 0 && C < (int)Data.Circles.size(); }

		ELevel Level(int C) const
		{
			const FState* St = Sc(C);
			if (!St)
			{
				return ELevel::Stranger;
			}
			if (St->Visits >= Data.R.MemberVisits) return ELevel::Member;
			if (St->Visits >= Data.R.RegularVisits) return ELevel::Regular;
			if (St->Visits >= 1) return ELevel::Guest;
			return St->InvitedDay >= 0 ? ELevel::Invited : ELevel::Stranger;
		}

		// --- the calendar

		bool MeetsOn(int C, int Weekday) const { return Ok(C) && ((Data.Circles[(size_t)C].Days >> (((Weekday % 7) + 7) % 7)) & 1) != 0; }
		/** The meeting's window by the clock (the life's own: half an hour before to an hour and a quarter after its hour). */
		bool WindowNow(int C, int Weekday, float Hour) const
		{
			return MeetsOn(C, Weekday) && Hour > Data.Circles[(size_t)C].Hour - Data.R.Before && Hour < Data.Circles[(size_t)C].Hour + Data.R.After;
		}
		/** Days to the circle's next meeting that has not begun (0: later today); -1 never. */
		int DaysToNext(int C, int Weekday, float Hour) const
		{
			if (!Ok(C) || !Data.Circles[(size_t)C].Days)
			{
				return -1;
			}
			for (int D = 0; D <= 7; D++)
			{
				if (MeetsOn(C, Weekday + D) && (D > 0 || Hour < Data.Circles[(size_t)C].Hour - Data.R.Before))
				{
					return D;
				}
			}
			return -1;
		}
		/** Meetings of the circle on the days strictly between two days (Weekday: Day's). */
		int MeetingsBetween(int C, int FromDay, int Day, int Weekday) const
		{
			int N = 0;
			for (int D = FromDay + 1; D < Day && D < FromDay + 400; D++)
			{
				N += MeetsOn(C, Weekday - (Day - D) + 7 * 60) ? 1 : 0;
			}
			return N;
		}

		// --- the invitation in town

		/** A member of circle C met in town now would invite him (nobody did today, the circle has not yet, its next meeting is near). */
		bool CouldInvite(int C, int Day, int Weekday, float Hour) const
		{
			const FState* St = Sc(C);
			if (!Ok(C) || !St || In >= 0 || LastInviteDay == Day || St->InvitedDay >= 0 || St->Visits > 0)
			{
				return false;
			}
			const int To = DaysToNext(C, Weekday, Hour);
			return To >= 0 && To <= Data.R.InviteAheadDays && Fits(C, To);
		}

		/**
		 * A member of circle C is NearSec seconds within InviteNearM of him somewhere in town (not at the meeting). bKnows:
		 * they know him already (acquainted or more). True (and the event): they invite him now.
		 */
		bool TownInvite(int C, int Day, int Weekday, float Hour, bool bKnows, float NearSec, std::vector<FEvent>& Out)
		{
			if (!CouldInvite(C, Day, Weekday, Hour) || (!bKnows && NearSec < Data.R.InviteNearSec))
			{
				return false;
			}
			S(C).InvitedDay = Day;
			LastInviteDay = Day;
			Out.push_back({ EEvent::Invited, C, 0, 1 + (Day + C) % std::max(1, Data.Circles[(size_t)C].Invites) });
			return true;
		}

		// --- the meeting

		/** 0 nothing offered, 1 "E — join", 2 "E — <the round's doing>". */
		int Prompt(int Day) const
		{
			if (In >= 0)
			{
				return Phase == EPhase::Prompt ? 2 : 0;
			}
			const FState* St = Sc(By);
			return St && St->InvitedDay >= 0 && !St->bVisitedToday(Day) ? 1 : 0;
		}
		/** Which set of rounds this day's meeting of the circle plays, from 0: by the visits he had before it, so the day's
		 *  set stays the same when the visit is counted, when he leaves and comes back, and over a save. */
		int SetNow(int C, int Day) const
		{
			const FState* St = Sc(C);
			if (!Ok(C) || !St)
			{
				return 0;       // (no state yet: before Reset)
			}
			const int Before = std::max(0, St->Visits - (St->LastDay == Day ? 1 : 0));
			return Before % std::max(1, Data.Circles[(size_t)C].Sets);
		}
		/** The number of a round's words (r<n>, do<n>, hero<n>): the sets one after another. */
		int WordsOf(int C, int Day, int RoundN) const
		{
			return !Ok(C) ? RoundN : OccToday(C, Day) ? OccWords + RoundN : SetNow(C, Day) * Data.Circles[(size_t)C].Rounds + RoundN;
		}
		/** The round whose "E" is offered (1-based; 0 none). */
		int PromptRound() const { return In >= 0 && Phase == EPhase::Prompt ? Round : 0; }

		void Tick(float Dt, int Day, int Weekday, const FSeen& Seen, std::vector<FEvent>& Out)
		{
			const FRules& R = Data.R;
			const bool bMeeting = Ok(Seen.Circle) && Seen.There >= R.MinThere;
			const bool bNear = bMeeting && Seen.NearestM <= R.NearM;
			At = bNear ? Seen.Circle : -1;
			bByBring = bMeeting && Seen.bBring;
			if (In >= 0)
			{
				// in a meeting: gone when it is over, or he is away from it too long
				const bool bHere = bMeeting && Seen.Circle == In && Seen.NearestM <= R.AwayM;
				Away = bHere ? 0.f : Away + Dt;
				if (!(bMeeting && Seen.Circle == In) || Away >= R.AwaySec)
				{
					Leave(Day, Out);
					return;
				}
				if (!bHere || Phase == EPhase::Prompt)
				{
					return;     // the rounds wait for him (and for his "E")
				}
				Clock -= Dt;
				if (Clock > 0.f)
				{
					return;
				}
				const FCircle& C = Data.Circles[(size_t)In];
				if (Phase == EPhase::Welcome || Phase == EPhase::Hero)
				{
					if (S(In).RoundsDone >= C.Rounds)
					{
						Finish(Day, true, Out);
						return;
					}
					Round = S(In).RoundsDone + 1;
					Phase = EPhase::Line;
					Clock = R.PromptSec;
					Out.push_back({ EEvent::RoundLine, In, Round, 0 });
				}
				else if (Phase == EPhase::Line)
				{
					Phase = EPhase::Prompt;
				}
				return;
			}
			// by a meeting: called over after a moment's watching
			if (!bNear)
			{
				By = -1;
				Watch = 0.f;
				return;
			}
			if (By != Seen.Circle)
			{
				By = Seen.Circle;
				Watch = 0.f;
			}
			FState& St = S(By);
			if (St.InvitedDay < 0)
			{
				Watch += Dt;
				if (Watch >= R.WatchSec)
				{
					St.InvitedDay = Day;
					Out.push_back({ EEvent::Invited, By, 1, 0 });
				}
			}
			(void)Weekday;
		}

		/** "E" pressed while Prompt() offers something. True when it was taken. */
		bool Press(int Day, int Weekday, std::vector<FEvent>& Out)
		{
			const FRules& R = Data.R;
			if (In >= 0)
			{
				if (Phase != EPhase::Prompt)
				{
					return false;
				}
				FState& St = S(In);
				St.RoundsDay = Day;
				St.RoundsDone = Round;
				Phase = EPhase::Hero;
				const bool bLast = Round >= Data.Circles[(size_t)In].Rounds;
				Clock = bLast ? R.ByeSec : R.RoundGapSec;
				Out.push_back({ EEvent::HeroLine, In, Round, 0 });
				return true;
			}
			if (Prompt(Day) != 1)
			{
				return false;
			}
			In = By;
			FState& St = S(In);
			if (St.RoundsDay != Day)
			{
				St.RoundsDay = Day;
				St.RoundsDone = 0;
			}
			Phase = EPhase::Welcome;
			Clock = R.FirstRoundSec;
			Away = 0.f;
			Round = 0;
			const int Missed = St.Visits > 0 ? MeetingsBetween(In, St.LastDay, Day, Weekday) : 0;
			// back the same day after a round or two and a walk away: not "the first time" again
			const bool bBackToday = St.RoundsDone > 0;
			Out.push_back({ EEvent::Welcome, In, St.Visits == 0 && !bBackToday ? 1 : (Missed >= R.MissedAsk && !bBackToday ? 2 : 0), Missed });
			if (bByBring && !Data.Circles[(size_t)In].Bring.empty() && St.BringDay != Day)
			{
				St.BringDay = Day;
				St.Brought++;
				Out.push_back({ EEvent::Brought, In, St.Brought, 0 });
			}
			return true;
		}

		/** A game event (ULyudQuests::Notify) while he is at a meeting: the circle's deed? */
		bool OnGameEvent(const std::string& Event, const std::string& Target, int Day, std::vector<FEvent>& Out)
		{
			const int C = In >= 0 ? In : At;
			if (!Ok(C))
			{
				return false;
			}
			const FCircle& Ci = Data.Circles[(size_t)C];
			FState& St = S(C);
			// the contest: every fish he lands at it today counts (whatever the deed's own once a day)
			if (!Ci.OccEvent.empty() && Ci.OccEvent == Event && OccToday(C, Day) && St.InvitedDay >= 0)
			{
				St.Catch = St.CatchDay == Day ? St.Catch + 1 : 1;
				St.CatchDay = Day;
			}
			if (Ci.DeedEvent.empty() || Ci.DeedEvent != Event || (!Ci.DeedTarget.empty() && Ci.DeedTarget != Target) || St.InvitedDay < 0 || St.DeedDay == Day)
			{
				return false;
			}
			St.DeedDay = Day;
			St.Deeds++;
			Out.push_back({ EEvent::Deed, C, St.Deeds, 0 });
			return true;
		}

		/** The reminders due now (call now and then): a circle he was invited to or has been to meets today or at dawn. */
		void Remind(int Day, int Weekday, float Hour, std::vector<FEvent>& Out)
		{
			const FRules& R = Data.R;
			for (int C = 0; C < (int)Data.Circles.size(); C++)
			{
				FState& St = S(C);
				const FCircle& Ci = Data.Circles[(size_t)C];
				if (St.InvitedDay < 0 || In == C)
				{
					continue;
				}
				// asked today, or standing by the meeting now: he knows (no "meets today" a second after the invitation)
				const bool bToday = MeetsToday(C, Day, Weekday);
				const float AtHour = HourToday(C, Day);
				if (bToday && (St.InvitedDay == Day || By == C || At == C))
				{
					St.RemindDay = std::max(St.RemindDay, Day);
					continue;
				}
				// (N 2: today is its occasion; the forecast asked only when the life has not said yet: its word has the weather in)
				if (bToday && St.RemindDay != Day && !St.bVisitedToday(Day) && Hour >= AtHour - R.RemindAheadH && Hour < AtHour - 0.25f
					&& (TodayOf(C, Day) || Fits(C, 0)))
				{
					St.RemindDay = Day;
					Out.push_back({ EEvent::Remind, C, OccToday(C, Day) ? 2 : 0, 0 });
				}
				else if (Ci.Hour < R.EarlyHour && MeetsOn(C, Weekday + 1) && St.RemindDay != Day + 1 && Hour >= R.EveHour && Fits(C, 1))
				{
					St.RemindDay = Day + 1;
					Out.push_back({ EEvent::Remind, C, 1, 0 });
				}
			}
		}

		/** Developer mode: a meeting of the circle counted as if he had stayed to its end (invited if he was not). */
		void CountVisit(int C, int Day, std::vector<FEvent>& Out)
		{
			if (!Ok(C) || In >= 0)
			{
				return;
			}
			FState& St = S(C);
			St.InvitedDay = St.InvitedDay < 0 ? Day : St.InvitedDay;
			St.LastDay = St.LastDay == Day ? Day - 1 : St.LastDay;
			In = C;
			Finish(Day, true, Out);
		}

		// --- saving

		void Save(std::map<std::string, std::string>& Out) const
		{
			Out.clear();
			char Buf[128];
			for (int C = 0; C < (int)Data.Circles.size() && C < (int)States.size(); C++)
			{
				const FState& St = States[(size_t)C];
				if (St.InvitedDay < 0 && St.Visits == 0)
				{
					continue;
				}
				std::snprintf(Buf, sizeof Buf, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", St.InvitedDay, St.Visits, St.LastDay, St.Deeds, St.DeedDay, St.bGift ? 1 : 0,
					St.RemindDay, St.RoundsDay, St.RoundsDone, St.Brought, St.BringDay, St.BackDay, St.Occs, St.OccDay, St.Won);
				Out[Data.Circles[(size_t)C].Id] = Buf;
			}
			std::snprintf(Buf, sizeof Buf, "%d", LastInviteDay);
			Out["_invite"] = Buf;
		}

		void LoadState(const std::map<std::string, std::string>& In_)
		{
			Reset();
			for (const std::pair<const std::string, std::string>& KV : In_)
			{
				if (KV.first == "_invite")
				{
					LastInviteDay = std::atoi(KV.second.c_str());
					continue;
				}
				const int C = Data.Find(KV.first);
				if (C < 0)
				{
					continue;       // a circle the data no longer has
				}
				// (saves from before the things brought have nine numbers, from before the occasions twelve: the rest keep these)
				int V[15] = { -1, 0, -1, 0, -1, 0, -1, -1, 0, 0, -1, -1, 0, -1, 0 };
				size_t At_ = 0;
				for (int I = 0; I < 15 && At_ <= KV.second.size(); I++)
				{
					const size_t End = std::min(KV.second.find(',', At_), KV.second.size());
					if (End > At_)
					{
						V[I] = std::atoi(KV.second.substr(At_, End - At_).c_str());
					}
					At_ = End + 1;
				}
				FState& St = States[(size_t)C];
				St.InvitedDay = V[0];
				St.Visits = std::max(0, V[1]);
				St.LastDay = V[2];
				St.Deeds = std::max(0, V[3]);
				St.DeedDay = V[4];
				St.bGift = V[5] != 0;
				St.RemindDay = V[6];
				St.RoundsDay = V[7];
				St.RoundsDone = std::max(0, std::min(V[8], Data.Circles[(size_t)C].Rounds));
				St.Brought = std::max(0, V[9]);
				St.BringDay = V[10];
				St.BackDay = V[11];
				St.Occs = std::max(0, V[12]);
				St.OccDay = V[13];
				St.Won = std::max(0, V[14]);
				// (a visit is never without an invitation)
				if (St.Visits > 0 && St.InvitedDay < 0)
				{
					St.InvitedDay = St.LastDay >= 0 ? St.LastDay : 0;
				}
			}
		}

	private:
		void Finish(int Day, bool bStayed, std::vector<FEvent>& Out)
		{
			const int C = In;
			FState& St = S(C);
			In = -1;
			Phase = EPhase::None;
			Round = 0;
			By = -1;
			Watch = 0.f;
			if (bStayed)
			{
				Out.push_back({ EEvent::Bye, C, 0, 0 });
				if (St.BringDay == Day && St.BackDay != Day && !Data.Circles[(size_t)C].Back.empty())
				{
					St.BackDay = Day;
					Out.push_back({ EEvent::Back, C, 0, 0 });
				}
			}
			if (St.bVisitedToday(Day))
			{
				return;
			}
			// one of their own already before today: he may win their contest
			const bool bOwn = St.Visits >= Data.R.MemberVisits;
			St.LastDay = Day;
			St.Visits++;
			Out.push_back({ EEvent::Visit, C, St.Visits, 0 });
			if (OccToday(C, Day) && St.OccDay != Day)
			{
				const FCircle& Ci = Data.Circles[(size_t)C];
				St.OccDay = Day;
				St.Occs++;
				int How = 0;
				if (!Ci.OccEvent.empty())
				{
					const int Mine = St.CatchDay == Day ? St.Catch : 0;
					How = !bOwn ? 3 : Mine > BestOf(C, Day) ? 1 : 2;
					St.Won += How == 1 ? 1 : 0;
				}
				Out.push_back({ EEvent::Occasion, C, St.Occs, How });
			}
			if (St.Visits == 1)
			{
				Out.push_back({ EEvent::FirstVisit, C, 0, 0 });
			}
			if (St.Visits >= Data.R.RegularVisits && !St.bGift)
			{
				St.bGift = true;
				Out.push_back({ EEvent::Regular, C, 0, 0 });
			}
			if (St.Visits == Data.R.MemberVisits)
			{
				Out.push_back({ EEvent::Member, C, 0, 0 });
			}
		}

		void Leave(int Day, std::vector<FEvent>& Out)
		{
			const int C = In;
			const FState& St = S(C);
			const int Done = St.RoundsDay == Day ? St.RoundsDone : 0;
			if (Done >= std::min(Data.R.RoundsForVisit, Data.Circles[(size_t)C].Rounds))
			{
				Finish(Day, false, Out);
				return;
			}
			In = -1;
			Phase = EPhase::None;
			Round = 0;
			By = -1;
			Watch = 0.f;
			Out.push_back({ EEvent::Left, C, Done, 0 });
		}
	};
}

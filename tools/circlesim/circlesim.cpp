// The hero at the circles' meetings (docs/circles.md) outside the engine: the rules of Private/People/CircleGuestModel.h
// (LyudCircleGuest::FModel) played as the game plays them (ULyudCircles::Tick and ::Handle, with a pocket of items
// standing in for ULyudInventory), and the data they stand on: circle_guest.json against circles.json, the activities'
// hours and the board's notices (tools/paper/strings_src.py), the words in ru/en/ja, the items, the bond (Friends.cpp:
// friends.json's "circle") and the collection «Кружки города» (CityThingsModel.h on Content/City/interiors.json).
//   tools/circlesim/run.sh [all]      everything (default)
//   tools/circlesim/run.sh rules      the rules alone (levels, leaving early, missed meetings, reminders, invitations,
//                                     the sets of rounds, things brought and given back, saving)
//   tools/circlesim/run.sh data       the data: times, notices, words, items, the bond, the collection
// Exit code 1 on a failure. Run from anywhere (it finds the repo from its own path, run.sh cds there).
#include "People/CircleGuestModel.h"
#include "People/Friends.h"
#include "City/CityThingsModel.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace CG = LyudCircleGuest;

static int Failures = 0;
static int Passed = 0;

#define CHECK(Cond, ...) do { if (Cond) { Passed++; } else { std::printf("  FAIL "); Failures++; std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
#define CHECKV(Cond, ...) do { if (Cond) { std::printf("  ok   "); Passed++; } else { std::printf("  FAIL "); Failures++; } std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static const std::string Content = "unreal/Lyudmilovsk/Content";

static std::string ReadFile(const std::string& Path)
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

static bool ParseFile(const std::string& Path, LyudJson::FValue& Out)
{
	std::string Error;
	const std::string Text = ReadFile(Path);
	return !Text.empty() && LyudJson::Parse(Text, Out, Error);
}

// day 0 of the game is 2026-10-20, a Tuesday (CircleGuestModel.h); weekdays 0 Monday .. 6 Sunday
static int Wd(int Day) { return (Day + 1) % 7; }

static int Count(const std::vector<CG::FEvent>& Ev, CG::EEvent What, int Circle = -1)
{
	int N = 0;
	for (const CG::FEvent& E : Ev)
	{
		N += E.What == What && (Circle < 0 || E.Circle == Circle) ? 1 : 0;
	}
	return N;
}

/** The first day from From on (inclusive) the circle meets. */
static int NextMeeting(const CG::FModel& M, int C, int From)
{
	for (int D = From; D < From + 8; D++)
	{
		if (M.MeetsOn(C, Wd(D)))
		{
			return D;
		}
	}
	return -1;
}

// ------------------------------------------------------------------------------------------------- the pocket (a stub)

/** ULyudInventory as ULyudCircles::Handle uses it: Brought takes one of the circle's thing, Back and Regular give. */
struct FPocket
{
	std::map<std::string, int> Items;
	int Lost = 0;       // a removal of something not there (Handle's Inv->Remove would fail: the circle got nothing)

	int Has(const std::string& Item) const
	{
		const auto It = Items.find(Item);
		return It == Items.end() ? 0 : It->second;
	}
	void Apply(const CG::FModel& M, const std::vector<CG::FEvent>& Ev, size_t From = 0)
	{
		for (size_t I = From; I < Ev.size(); I++)
		{
			const CG::FEvent& E = Ev[I];
			const CG::FCircle& Ci = M.Data.Circles[(size_t)E.Circle];
			if (E.What == CG::EEvent::Brought)
			{
				if (Has(Ci.Bring) > 0)
				{
					Items[Ci.Bring]--;
				}
				else
				{
					Lost++;
				}
			}
			else if (E.What == CG::EEvent::Back)
			{
				Items[Ci.Back] += Ci.BackCount;
			}
			else if (E.What == CG::EEvent::Regular && !Ci.Gift.empty())
			{
				Items[Ci.Gift] += Ci.GiftCount;
			}
		}
	}
};

// ------------------------------------------------------------------------------------------------ a meeting, played

struct FPlay
{
	/** He walks away (60 m) after this many of his "E"s in the rounds. */
	int LeaveAfter = 99;
	/** The meeting breaks up (one member left) after this many rounds. */
	int EndAfter = 99;
	/** He steps 20 m off for this long (s) before the first round's "E", then comes back. */
	float StrollSec = 0.f;
	int There = 4;
	FPocket* Pocket = nullptr;
};

/** Plays a meeting of circle C on Day as ULyudCircles::Tick does: he stands two metres from it, presses "E" whenever it is
 *  offered, the pocket says whether he carries the circle's thing. Returns the seconds until he is out of it. */
static float Play(CG::FModel& M, int C, int Day, std::vector<CG::FEvent>& Ev, const FPlay& P = FPlay())
{
	CG::FSeen Seen;
	Seen.Circle = C;
	Seen.There = P.There;
	Seen.NearestM = 2.f;
	float T = 0.f, Strolled = 0.f;
	int Rounds = 0;
	bool bJoined = false;
	for (; T < 900.f; T += 0.25f)
	{
		const size_t Before = Ev.size();
		Seen.bBring = P.Pocket && P.Pocket->Has(M.Data.Circles[(size_t)C].Bring) > 0;
		if (bJoined && Rounds >= P.LeaveAfter)
		{
			Seen.NearestM = 60.f;
		}
		else if (bJoined && Rounds == 0 && Strolled < P.StrollSec)
		{
			Seen.NearestM = 20.f;
			Strolled += 0.25f;
		}
		else
		{
			Seen.NearestM = 2.f;
		}
		if (bJoined && Rounds >= P.EndAfter)
		{
			Seen.There = 1;
		}
		M.Tick(0.25f, Day, Wd(Day), Seen, Ev);
		const int Offer = M.Prompt(Day);
		if (Offer && Seen.NearestM < M.Data.R.NearM)
		{
			if (M.Press(Day, Wd(Day), Ev))
			{
				Rounds += Offer == 2 ? 1 : 0;
				bJoined = true;
			}
		}
		if (P.Pocket)
		{
			P.Pocket->Apply(M, Ev, Before);
		}
		if (bJoined && M.In < 0)
		{
			break;
		}
		if (!bJoined && T > 60.f)
		{
			break;      // nothing offered
		}
	}
	return T;
}

static CG::FModel Fresh(const CG::FModel& Proto)
{
	CG::FModel M;
	M.Data = Proto.Data;
	M.Reset();
	return M;
}

// ------------------------------------------------------------------------------------------------------- the rules

static void RulesLevels(const CG::FModel& Proto)
{
	std::printf("levels: invited, a guest, a regular at %d visits, one of their own at %d\n", Proto.Data.R.RegularVisits, Proto.Data.R.MemberVisits);
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const std::string& Id = Proto.Data.Circles[(size_t)C].Id;
		CG::FModel M = Fresh(Proto);
		CHECK(M.Level(C) == CG::ELevel::Stranger && M.Prompt(0) == 0, "%s: a stranger at first", Id.c_str());
		std::vector<CG::FEvent> Ev;
		// called over at the meeting (no town invitation)
		int Day = NextMeeting(M, C, 0);
		Play(M, C, Day, Ev);
		CHECK(Count(Ev, CG::EEvent::Invited, C) == 1 && Ev[0].What == CG::EEvent::Invited && Ev[0].N == 1, "%s: called over standing by the meeting", Id.c_str());
		bool bOk = true;
		int Regulars = 0, Members = 0, Firsts = 0;
		for (int V = 1; V <= 9; V++)
		{
			if (V > 1)
			{
				Ev.clear();
				Day = NextMeeting(M, C, Day + 1);
				Play(M, C, Day, Ev);
			}
			const CG::ELevel Want = V >= M.Data.R.MemberVisits ? CG::ELevel::Member : V >= M.Data.R.RegularVisits ? CG::ELevel::Regular : CG::ELevel::Guest;
			Regulars += Count(Ev, CG::EEvent::Regular, C);
			Members += Count(Ev, CG::EEvent::Member, C);
			Firsts += Count(Ev, CG::EEvent::FirstVisit, C);
			const bool bVisit = Count(Ev, CG::EEvent::Visit, C) == 1 && Count(Ev, CG::EEvent::Bye, C) == 1 && M.S(C).Visits == V;
			const bool bEvents = Count(Ev, CG::EEvent::Regular, C) == (V == M.Data.R.RegularVisits ? 1 : 0) && Count(Ev, CG::EEvent::Member, C) == (V == M.Data.R.MemberVisits ? 1 : 0)
				&& Count(Ev, CG::EEvent::FirstVisit, C) == (V == 1 ? 1 : 0);
			if (!bVisit || M.Level(C) != Want || !bEvents)
			{
				bOk = false;
				std::printf("    %s visit %d: level %d (want %d), visits %d, events regular %d member %d first %d\n", Id.c_str(), V, (int)M.Level(C), (int)Want, M.S(C).Visits,
					Count(Ev, CG::EEvent::Regular, C), Count(Ev, CG::EEvent::Member, C), Count(Ev, CG::EEvent::FirstVisit, C));
			}
			if (Count(Ev, CG::EEvent::Invited) != 0 && V > 1)
			{
				bOk = false;
				std::printf("    %s visit %d: invited again\n", Id.c_str(), V);
			}
		}
		CHECK(bOk && Regulars == 1 && Members == 1 && Firsts == 1 && M.S(C).bGift, "%s: nine meetings: a guest, a regular at the third (the gift once), one of their own at the sixth, and so on", Id.c_str());
		// nothing more the same day; no invitation now, in town or at the meeting
		CHECK(M.Prompt(Day) == 0, "%s: no second visit the same day", Id.c_str());
		Ev.clear();
		CHECK(!M.CouldInvite(C, Day + 1, Wd(Day + 1), 9.f) && !M.TownInvite(C, Day + 1, Wd(Day + 1), 9.f, true, 60.f, Ev) && Ev.empty(), "%s: a member is not invited again in town",
			Id.c_str());
	}
	CHECKV(true, "levels and thresholds for every circle");
}

static void RulesLeaving(const CG::FModel& Proto)
{
	std::printf("leaving early, coming back, the meeting breaking up\n");
	const CG::FRules& R = Proto.Data.R;
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const std::string& Id = Proto.Data.Circles[(size_t)C].Id;
		const int Rounds = Proto.Data.Circles[(size_t)C].Rounds;
		CG::FModel M = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		const int Day = NextMeeting(M, C, 0);
		M.S(C).InvitedDay = Day - 1;
		// joined and walked away before the first "E": nothing, not even a round
		FPlay P0;
		P0.LeaveAfter = 0;
		{
			// (joins, then is away before the first round's "E": LeaveAfter 0 takes him off as soon as he joined)
			Play(M, C, Day, Ev, P0);
		}
		CHECK(Count(Ev, CG::EEvent::Left, C) == 1 && Count(Ev, CG::EEvent::Visit) == 0 && M.Level(C) == CG::ELevel::Invited && Ev.back().N == 0, "%s: away at once: left, no rounds",
			Id.c_str());
		// one round, then away: no visit, the round kept
		Ev.clear();
		FPlay P1;
		P1.LeaveAfter = 1;
		Play(M, C, Day, Ev, P1);
		CHECK(Count(Ev, CG::EEvent::Left, C) == 1 && Ev.back().N == 1 && Count(Ev, CG::EEvent::Visit) == 0 && M.S(C).RoundsDone == 1 && M.Level(C) == CG::ELevel::Invited,
			"%s: one round and away: no visit (%d rounds kept)", Id.c_str(), M.S(C).RoundsDone);
		// back the same day: on from the second round, not "the first time" again, and it counts
		Ev.clear();
		Play(M, C, Day, Ev);
		CHECK(!Ev.empty() && Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 0 && Count(Ev, CG::EEvent::RoundLine) == Rounds - 1 && Count(Ev, CG::EEvent::Visit) == 1
			&& Count(Ev, CG::EEvent::FirstVisit) == 1 && Count(Ev, CG::EEvent::Bye) == 1,
			"%s: back the same day: on from round 2 (%d lines), a plain hello, the visit and its stamp", Id.c_str(), Count(Ev, CG::EEvent::RoundLine));
		bool bFromTwo = false;
		for (const CG::FEvent& E : Ev)
		{
			if (E.What == CG::EEvent::RoundLine)
			{
				bFromTwo = E.N == 2;
				break;
			}
		}
		CHECK(bFromTwo, "%s: the first round played on coming back is the second", Id.c_str());
		// the next meeting: one round, then away; the next day's (or next week's) meeting starts from round one again
		const int Day2 = NextMeeting(M, C, Day + 1);
		Ev.clear();
		Play(M, C, Day2, Ev, P1);
		CHECK(Count(Ev, CG::EEvent::Left) == 1 && M.S(C).Visits == 1, "%s: a round and away at the next meeting", Id.c_str());
		const int Day3 = NextMeeting(M, C, Day2 + 1);
		Ev.clear();
		Play(M, C, Day3, Ev);
		bool bFromOne = false;
		for (const CG::FEvent& E : Ev)
		{
			if (E.What == CG::EEvent::RoundLine)
			{
				bFromOne = E.N == 1;
				break;
			}
		}
		CHECK(bFromOne && Count(Ev, CG::EEvent::RoundLine) == Rounds && M.S(C).Visits == 2, "%s: another day's meeting is played from its first round", Id.c_str());
		// two rounds and away: a visit, no goodbye; no coming back today
		const int Day4 = NextMeeting(M, C, Day3 + 1);
		Ev.clear();
		FPlay P2;
		P2.LeaveAfter = R.RoundsForVisit;
		Play(M, C, Day4, Ev, P2);
		CHECK(Count(Ev, CG::EEvent::Visit) == 1 && Count(Ev, CG::EEvent::Bye) == 0 && Count(Ev, CG::EEvent::Left) == 0 && M.Prompt(Day4) == 0 && M.S(C).Visits == 3,
			"%s: %d rounds and away: a visit all the same, no goodbye, nothing more today", Id.c_str(), R.RoundsForVisit);
		// the meeting breaks up after one round: left; after two: a visit
		const int Day5 = NextMeeting(M, C, Day4 + 1);
		Ev.clear();
		FPlay E1;
		E1.EndAfter = 1;
		Play(M, C, Day5, Ev, E1);
		CHECK(Count(Ev, CG::EEvent::Left) == 1 && Count(Ev, CG::EEvent::Visit) == 0 && M.In < 0, "%s: the meeting breaks up after a round: no visit", Id.c_str());
		const int Day6 = NextMeeting(M, C, Day5 + 1);
		Ev.clear();
		FPlay E2;
		E2.EndAfter = 2;
		Play(M, C, Day6, Ev, E2);
		CHECK(Count(Ev, CG::EEvent::Visit) == 1 && Count(Ev, CG::EEvent::Bye) == 0 && M.In < 0, "%s: the meeting breaks up after two rounds: it counts", Id.c_str());
		// a stroll of fifteen seconds twenty metres off is not leaving (AwaySec 20); the rounds wait for him
		const int Day7 = NextMeeting(M, C, Day6 + 1);
		Ev.clear();
		FPlay S1;
		S1.StrollSec = R.AwaySec - 5.f;
		const float Took = Play(M, C, Day7, Ev, S1);
		CHECK(Count(Ev, CG::EEvent::Left) == 0 && Count(Ev, CG::EEvent::Bye) == 1 && Count(Ev, CG::EEvent::RoundLine) == Rounds && Took > S1.StrollSec,
			"%s: a short stroll away is no leaving, the rounds wait", Id.c_str());
		const int Day8 = NextMeeting(M, C, Day7 + 1);
		Ev.clear();
		FPlay S2;
		S2.StrollSec = R.AwaySec + 5.f;
		Play(M, C, Day8, Ev, S2);
		CHECK(Count(Ev, CG::EEvent::Left) == 1 && Count(Ev, CG::EEvent::RoundLine) == 0, "%s: twenty seconds away and more: left", Id.c_str());
	}
	CHECKV(true, "leaving early for every circle");
}

static void RulesMissed(const CG::FModel& Proto)
{
	std::printf("meetings missed: \"where have you been\" after %d in a row\n", Proto.Data.R.MissedAsk);
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const std::string& Id = Proto.Data.Circles[(size_t)C].Id;
		CG::FModel M = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		int Day = NextMeeting(M, C, 0);
		M.S(C).InvitedDay = Day;
		Play(M, C, Day, Ev);
		// none missed
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		Play(M, C, Day, Ev);
		CHECK(!Ev.empty() && Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 0 && Ev[0].Arg == 0, "%s: the next meeting: a plain hello", Id.c_str());
		// one missed
		Day = NextMeeting(M, C, NextMeeting(M, C, Day + 1) + 1);
		Ev.clear();
		Play(M, C, Day, Ev);
		CHECK(!Ev.empty() && Ev[0].N == 0 && Ev[0].Arg == 1, "%s: one meeting missed is not asked about (%d)", Id.c_str(), Ev.empty() ? -1 : Ev[0].Arg);
		// two missed
		int Skip = Day;
		for (int K = 0; K < Proto.Data.R.MissedAsk; K++)
		{
			Skip = NextMeeting(M, C, Skip + 1);
		}
		Day = NextMeeting(M, C, Skip + 1);
		Ev.clear();
		Play(M, C, Day, Ev);
		CHECK(!Ev.empty() && Ev[0].N == 2 && Ev[0].Arg == Proto.Data.R.MissedAsk, "%s: %d missed: where have you been (%d, %d)", Id.c_str(), Proto.Data.R.MissedAsk,
			Ev.empty() ? -1 : Ev[0].N, Ev.empty() ? -1 : Ev[0].Arg);
		// a month away, then a leave and a return the same day: asked once, not twice
		Day = NextMeeting(M, C, Day + 30);
		Ev.clear();
		FPlay P1;
		P1.LeaveAfter = 1;
		Play(M, C, Day, Ev, P1);
		const int AskedFirst = Count(Ev, CG::EEvent::Welcome) == 1 && Ev[0].N == 2 ? 1 : 0;
		Ev.clear();
		Play(M, C, Day, Ev);
		CHECK(AskedFirst == 1 && !Ev.empty() && Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 0, "%s: asked where he has been once, not again on coming back the same day", Id.c_str());
	}
	CHECKV(true, "meetings missed for every circle");
}

static void RulesReminders(const CG::FModel& Proto)
{
	std::printf("reminders: two hours ahead on the day; the evening before for a circle before %.0f:00\n", Proto.Data.R.EarlyHour);
	const CG::FRules& R = Proto.Data.R;
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		const bool bEarly = Ci.Hour < R.EarlyHour;
		CG::FModel M = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		const int Day = NextMeeting(M, C, 3);
		// not invited: never reminded
		for (float H = 0.f; H < 24.f; H += 0.25f)
		{
			M.Remind(Day - 1, Wd(Day - 1), H, Ev);
			M.Remind(Day, Wd(Day), H, Ev);
		}
		CHECK(Ev.empty(), "%s: a stranger is not reminded", Ci.Id.c_str());
		// invited two days before: walk the eve and the day by the quarter hour
		M.S(C).InvitedDay = Day - 2;
		std::vector<std::pair<float, int>> When;     // hour (relative to the day of the meeting), N
		for (int D = Day - 1; D <= Day; D++)
		{
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				Ev.clear();
				M.Remind(D, Wd(D), H, Ev);
				for (const CG::FEvent& E : Ev)
				{
					CHECK(E.What == CG::EEvent::Remind && E.Circle == C, "%s: only its own reminders", Ci.Id.c_str());
					When.push_back({ H + (D - Day) * 24.f, E.N });
				}
			}
		}
		if (bEarly)
		{
			CHECK(When.size() == 1 && When[0].second == 1 && std::fabs(When[0].first - (R.EveHour - 24.f)) < 0.01f, "%s (%.2f): once, the evening before at %.0f:00 (%zu, at %.2f)",
				Ci.Id.c_str(), Ci.Hour, R.EveHour, When.size(), When.empty() ? -99.f : When[0].first);
		}
		else
		{
			const float From = std::ceil((Ci.Hour - R.RemindAheadH) * 4.f) / 4.f;
			CHECK(When.size() == 1 && When[0].second == 0 && std::fabs(When[0].first - From) < 0.01f && When[0].first < Ci.Hour - 0.25f,
				"%s (%.2f): once, on the day, %.0f hours ahead (%zu, at %.2f)", Ci.Id.c_str(), Ci.Hour, R.RemindAheadH, When.size(), When.empty() ? -99.f : When[0].first);
		}
		// another week: it reminds again (and not when invited the same day, nor after a visit that day)
		const int Next = NextMeeting(M, C, Day + 1);
		int Again = 0;
		for (int D = Next - 1; D <= Next; D++)
		{
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				Ev.clear();
				M.Remind(D, Wd(D), H, Ev);
				Again += Count(Ev, CG::EEvent::Remind, C);
			}
		}
		CHECK(Again == 1, "%s: reminded once at the next meeting too (%d)", Ci.Id.c_str(), Again);
		if (!bEarly)
		{
			CG::FModel M2 = Fresh(Proto);
			M2.S(C).InvitedDay = Day;
			Ev.clear();
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				M2.Remind(Day, Wd(Day), H, Ev);
			}
			CHECK(Ev.empty(), "%s: invited on the day itself: no \"meets today\" reminder", Ci.Id.c_str());
			// visited today already (a circle that meets twice the same day does not exist; a dev count): nothing
			CG::FModel M3 = Fresh(Proto);
			M3.S(C).InvitedDay = Day - 3;
			M3.S(C).LastDay = Day;
			M3.S(C).Visits = 1;
			Ev.clear();
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				M3.Remind(Day, Wd(Day), H, Ev);
			}
			CHECK(Ev.empty(), "%s: no reminder after the day's visit", Ci.Id.c_str());
		}
		// in the meeting, or standing by it: no reminder
		CG::FModel M4 = Fresh(Proto);
		M4.S(C).InvitedDay = Day - 3;
		M4.At = C;
		Ev.clear();
		for (float H = std::max(0.f, Ci.Hour - R.RemindAheadH); H < Ci.Hour; H += 0.25f)
		{
			M4.Remind(Day, Wd(Day), H, Ev);
		}
		CHECK(bEarly || Ev.empty(), "%s: standing by the meeting, nobody reminds him of it", Ci.Id.c_str());
	}
	CHECKV(true, "reminders for every circle");
}

static void RulesInvites(const CG::FModel& Proto)
{
	std::printf("invitations in town\n");
	const CG::FRules& R = Proto.Data.R;
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		CG::FModel M = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		const int Day = NextMeeting(M, C, 20);
		// a day of the fortnight before: invited in town exactly when a meeting not yet begun is at most InviteAheadDays off
		bool bAhead = true;
		for (int D = Day - 14; D <= Day; D++)
		{
			for (const float H : { 0.5f, Ci.Hour - 1.f, Ci.Hour + 0.6f, 23.f })
			{
				int To = -1;
				for (int K = 0; K <= 7 && To < 0; K++)
				{
					To = M.MeetsOn(C, Wd(D + K)) && (K > 0 || H < Ci.Hour - R.Before) ? K : -1;
				}
				const CG::FModel T = Fresh(Proto);
				if (T.CouldInvite(C, D, Wd(D), H) != (To >= 0 && To <= R.InviteAheadDays))
				{
					bAhead = false;
					std::printf("    %s day %d %.2f h: could invite %d, next meeting in %d days\n", Ci.Id.c_str(), D, H, (int)T.CouldInvite(C, D, Wd(D), H), To);
				}
			}
		}
		CHECK(bAhead, "%s: asked in town only when its next meeting is at most %d days off", Ci.Id.c_str(), R.InviteAheadDays);
		M = Fresh(Proto);
		Ev.clear();
		CHECK(!M.TownInvite(C, Day - 1, Wd(Day - 1), 12.f, false, R.InviteNearSec - 0.5f, Ev), "%s: a stranger near a member for a moment is not asked", Ci.Id.c_str());
		CHECK(M.TownInvite(C, Day - 1, Wd(Day - 1), 12.f, false, R.InviteNearSec, Ev) && Ev.size() == 1 && Ev[0].N == 0 && Ev[0].Arg >= 1 && Ev[0].Arg <= Ci.Invites,
			"%s: ... after %.0f s he is (wording %d of %d)", Ci.Id.c_str(), R.InviteNearSec, Ev.empty() ? 0 : Ev[0].Arg, Ci.Invites);
		CHECK(!M.TownInvite(C, Day - 1, Wd(Day - 1), 13.f, true, 99.f, Ev) && !M.TownInvite(C, Day, Wd(Day), 1.f, true, 99.f, Ev) && Ev.size() == 1,
			"%s: invited once: not again that day nor the next", Ci.Id.c_str());
		// standing by the meeting once invited: not called over again
		const size_t Had = Ev.size();
		CG::FSeen Seen;
		Seen.Circle = C;
		Seen.There = 3;
		Seen.NearestM = 3.f;
		for (int I = 0; I < 100; I++)
		{
			M.Tick(0.25f, Day, Wd(Day), Seen, Ev);
		}
		CHECK(Ev.size() == Had && M.Prompt(Day) == 1, "%s: invited, standing by: \"E\" to join, no second invitation", Ci.Id.c_str());
	}
	// the one-a-day rule spans the circles
	{
		CG::FModel M2 = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		int Asked = 0;
		for (int K = 0; K < (int)Proto.Data.Circles.size(); K++)
		{
			Asked += M2.TownInvite(K, 19, Wd(19), 1.f, true, 9.f, Ev) ? 1 : 0;
		}
		CHECK(Asked == 1, "one town invitation a day across the circles (%d)", Asked);
	}
	CHECKV(true, "invitations for every circle");
}

static void RulesSets(const CG::FModel& Proto)
{
	std::printf("the sets of rounds take turns by his visits\n");
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		CG::FModel M = Fresh(Proto);
		std::vector<CG::FEvent> Ev;
		int Day = NextMeeting(M, C, 0);
		M.S(C).InvitedDay = Day;
		std::set<int> Words;
		bool bSteady = true;
		for (int V = 0; V < Ci.Sets * 2 + 1; V++)
		{
			const int Want = V % Ci.Sets;
			const int Set0 = M.SetNow(C, Day);
			Ev.clear();
			// a round, away, back: the day's set holds over the walk, and over a save
			FPlay P1;
			P1.LeaveAfter = 1;
			Play(M, C, Day, Ev, P1);
			std::map<std::string, std::string> Saved;
			M.Save(Saved);
			CG::FModel L = Fresh(Proto);
			L.LoadState(Saved);
			const int SetLoaded = L.SetNow(C, Day);
			Play(L, C, Day, Ev);
			for (const CG::FEvent& E : Ev)
			{
				if (E.What == CG::EEvent::RoundLine || E.What == CG::EEvent::HeroLine)
				{
					Words.insert(Set0 * Ci.Rounds + E.N);
				}
			}
			const int SetAfter = L.SetNow(C, Day);
			if (Set0 != Want || SetLoaded != Want || SetAfter != Want || L.WordsOf(C, Day, 1) != Want * Ci.Rounds + 1)
			{
				bSteady = false;
				std::printf("    %s visit %d: set %d, after the save %d, after the visit %d (want %d)\n", Ci.Id.c_str(), V + 1, Set0, SetLoaded, SetAfter, Want);
			}
			M = L;
			Day = NextMeeting(M, C, Day + 1);
		}
		CHECK(bSteady, "%s: visit n plays set (n-1) mod %d, the same all that day", Ci.Id.c_str(), Ci.Sets);
		CHECK((int)Words.size() == Ci.Sets * Ci.Rounds && *Words.begin() == 1 && *Words.rbegin() == Ci.Sets * Ci.Rounds, "%s: every round's words are played (%zu of %d)", Ci.Id.c_str(),
			Words.size(), Ci.Sets * Ci.Rounds);
	}
	{
		CG::FModel Bare;
		Bare.Data = Proto.Data;     // (no Reset: no states yet)
		CHECKV(Bare.SetNow(0, 5) == 0 && Bare.WordsOf(0, 5, 2) == 2 && Bare.Level(0) == CG::ELevel::Stranger, "a model with no states yet answers the first set, a stranger");
	}
	CHECKV(true, "sets of rounds for every circle");
}

static void RulesBring(const CG::FModel& Proto)
{
	std::printf("something brought: taken at the hello, a thing for the road at the goodbye\n");
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		if (Ci.Bring.empty())
		{
			continue;
		}
		CG::FModel M = Fresh(Proto);
		FPocket Pocket;
		Pocket.Items[Ci.Bring] = 3;
		const int Start = 3;
		std::vector<CG::FEvent> Ev;
		int Day = NextMeeting(M, C, 0);
		M.S(C).InvitedDay = Day;
		// 1. to the end: one taken, the thing for the road
		FPlay P;
		P.Pocket = &Pocket;
		Play(M, C, Day, Ev, P);
		CHECK(Ci.Back != Ci.Bring && !Ci.Back.empty(), "%s: gives back something else than it is brought", Ci.Id.c_str());
		const int Back1 = Pocket.Has(Ci.Back);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 1 && Pocket.Has(Ci.Bring) == Start - 1 && Back1 == Ci.BackCount,
			"%s: with %s to the goodbye: one taken, %d %s given (%d left, %d given)", Ci.Id.c_str(), Ci.Bring.c_str(), Ci.BackCount, Ci.Back.c_str(), Pocket.Has(Ci.Bring), Back1);
		// the Welcome comes first, then Brought (the thanks in place of the hello: Handle reads both)
		size_t W = 0, B = 0;
		for (size_t I = 0; I < Ev.size(); I++)
		{
			W = Ev[I].What == CG::EEvent::Welcome && !W ? I + 1 : W;
			B = Ev[I].What == CG::EEvent::Brought && !B ? I + 1 : B;
		}
		CHECK(W && B == W + 1, "%s: Brought right after the Welcome", Ci.Id.c_str());
		// 2. the next meeting: a round and away (no visit), back the same day: not taken twice, the thing for the road at the end
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		const int Before2 = Pocket.Has(Ci.Bring), BackBefore2 = Pocket.Has(Ci.Back);
		FPlay P1 = P;
		P1.LeaveAfter = 1;
		Play(M, C, Day, Ev, P1);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Left) == 1 && Pocket.Has(Ci.Bring) == Before2 - 1,
			"%s: a round and away: taken, nothing back yet", Ci.Id.c_str());
		Play(M, C, Day, Ev, P);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 1 && Pocket.Has(Ci.Bring) == Before2 - 1 && Pocket.Has(Ci.Back) == BackBefore2 + Ci.BackCount,
			"%s: back the same day: not taken again, the thing for the road at the goodbye", Ci.Id.c_str());
		// 3. two rounds and away: the visit counts, taken, nothing for the road
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		const int Before3 = Pocket.Has(Ci.Bring), BackBefore3 = Pocket.Has(Ci.Back);
		FPlay P2 = P;
		P2.LeaveAfter = Proto.Data.R.RoundsForVisit;
		Play(M, C, Day, Ev, P2);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Visit) == 1 && Pocket.Has(Ci.Bring) == Before3 - 1
			&& Pocket.Has(Ci.Back) == BackBefore3 + (Count(Ev, CG::EEvent::Regular) && Ci.Gift == Ci.Back ? Ci.GiftCount : 0),
			"%s: two rounds and away: the visit counts, taken, nothing for the road", Ci.Id.c_str());
		// 4. the meeting breaks up before the goodbye: nothing for the road
		Pocket.Items[Ci.Bring] = 1;
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		FPlay PE = P;
		PE.EndAfter = Ci.Rounds;
		const int BackBefore4 = Pocket.Has(Ci.Back);
		Play(M, C, Day, Ev, PE);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Bye) == 0 && Pocket.Has(Ci.Bring) == 0
			&& Pocket.Has(Ci.Back) == BackBefore4 + (Count(Ev, CG::EEvent::Regular) && Ci.Gift == Ci.Back ? Ci.GiftCount : 0),
			"%s: the meeting breaks up before the goodbye: taken, nothing for the road", Ci.Id.c_str());
		// 5. empty-handed: nothing taken, nothing given
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		const int BackBefore5 = Pocket.Has(Ci.Back);
		Play(M, C, Day, Ev, P);
		CHECK(Count(Ev, CG::EEvent::Brought) == 0 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Bye) == 1
			&& Pocket.Has(Ci.Back) == BackBefore5 + (Count(Ev, CG::EEvent::Regular) && Ci.Gift == Ci.Back ? Ci.GiftCount : 0),
			"%s: empty-handed: nothing taken, nothing given", Ci.Id.c_str());
		CHECK(Pocket.Lost == 0, "%s: nothing taken that was not in his pocket", Ci.Id.c_str());
		// 6. the save between taking and giving back: the thing for the road still comes
		Pocket.Items[Ci.Bring] = 1;
		Day = NextMeeting(M, C, Day + 1);
		Ev.clear();
		Play(M, C, Day, Ev, P1);
		std::map<std::string, std::string> Saved;
		M.Save(Saved);
		CG::FModel L = Fresh(Proto);
		L.LoadState(Saved);
		const int BackBefore6 = Pocket.Has(Ci.Back);
		Ev.clear();
		Play(L, C, Day, Ev, P);
		CHECK(Count(Ev, CG::EEvent::Brought) == 0 && Count(Ev, CG::EEvent::Back) == 1 && Pocket.Has(Ci.Back) == BackBefore6 + Ci.BackCount + (Count(Ev, CG::EEvent::Regular) && Ci.Gift == Ci.Back ? Ci.GiftCount : 0),
			"%s: saved between the hello and the goodbye: not taken again, given back at the end", Ci.Id.c_str());
		CHECK(L.S(C).Brought == 5, "%s: five meetings brought to (%d)", Ci.Id.c_str(), L.S(C).Brought);
	}
	// a long run: items in = items out, by the events
	{
		CG::FModel M = Fresh(Proto);
		FPocket Pocket;
		int Taken = 0, Given = 0, Gifts = 0, Stayed = 0;
		std::vector<CG::FEvent> Ev;
		for (int C = 0; C < (int)M.Data.Circles.size(); C++)
		{
			M.S(C).InvitedDay = 0;
		}
		unsigned Seed = 12345;
		auto Rnd = [&Seed](int N) { Seed = Seed * 1103515245u + 12345u; return (int)((Seed >> 16) % (unsigned)N); };
		for (int Day = 1; Day < 120; Day++)
		{
			for (int C = 0; C < (int)M.Data.Circles.size(); C++)
			{
				if (!M.MeetsOn(C, Wd(Day)) || Rnd(4) == 0)
				{
					continue;
				}
				const CG::FCircle& Ci = M.Data.Circles[(size_t)C];
				Pocket.Items[Ci.Bring] += Rnd(2);
				FPlay P;
				P.Pocket = &Pocket;
				P.LeaveAfter = Rnd(3) == 0 ? Rnd(3) : 99;
				Ev.clear();
				Play(M, C, Day, Ev, P);
				if (Rnd(2) == 0 && Count(Ev, CG::EEvent::Left))
				{
					Play(M, C, Day, Ev, FPlay{ 99, 99, 0.f, 4, &Pocket });
				}
				Taken += Count(Ev, CG::EEvent::Brought);
				Given += Count(Ev, CG::EEvent::Back);
				Gifts += Count(Ev, CG::EEvent::Regular);
				Stayed += Count(Ev, CG::EEvent::Bye);
				const int Br = Count(Ev, CG::EEvent::Brought), Bk = Count(Ev, CG::EEvent::Back);
				CHECK(Br <= 1 && Bk <= 1 && (Bk == 0 || (M.S(C).BringDay == Day && Br == 1 && Count(Ev, CG::EEvent::Bye) == 1)), "%s day %d: once a day, given back only at a goodbye of a day he brought it (%d %d)",
					Ci.Id.c_str(), Day, Br, Bk);
			}
		}
		CHECKV(Pocket.Lost == 0 && Taken > 20 && Given > 10 && Given <= Taken && Gifts == (int)M.Data.Circles.size(),
			"four months of meetings, random leaving: %d things taken, %d given back at %d goodbyes, nothing taken that was not there, %d gifts", Taken, Given, Stayed, Gifts);
	}
	CHECKV(true, "things brought for every circle");
}

static void RulesSave(const CG::FModel& Proto)
{
	std::printf("saving: fifteen numbers a row (the occasions: circles-deeper), nine- and twelve-number rows still read\n");
	// a busy state: every circle somewhere different
	CG::FModel M = Fresh(Proto);
	unsigned Seed = 99;
	auto Rnd = [&Seed](int N) { Seed = Seed * 1103515245u + 12345u; return (int)((Seed >> 16) % (unsigned)N); };
	for (int C = 0; C < (int)M.Data.Circles.size(); C++)
	{
		CG::FState& St = M.S(C);
		if (C == 0)
		{
			continue;       // one never met: not saved
		}
		St.InvitedDay = Rnd(50);
		St.Visits = Rnd(9);
		St.LastDay = St.Visits ? St.InvitedDay + Rnd(40) : -1;
		St.Deeds = Rnd(4);
		St.DeedDay = St.Deeds ? Rnd(90) : -1;
		St.bGift = St.Visits >= 3;
		St.RemindDay = Rnd(90);
		St.RoundsDay = Rnd(90);
		St.RoundsDone = Rnd(4);
		St.Brought = Rnd(5);
		St.BringDay = St.Brought ? Rnd(90) : -1;
		St.BackDay = St.Brought ? Rnd(90) : -1;
		St.Occs = Rnd(3);
		St.OccDay = St.Occs ? Rnd(90) : -1;
		St.Won = St.Occs ? Rnd(2) : 0;
	}
	M.LastInviteDay = 77;
	std::map<std::string, std::string> Saved, Again;
	M.Save(Saved);
	bool bFifteen = true;
	for (const auto& KV : Saved)
	{
		if (KV.first != "_invite")
		{
			bFifteen &= std::count(KV.second.begin(), KV.second.end(), ',') == 14;
		}
	}
	CHECKV(bFifteen && Saved.size() == M.Data.Circles.size() && !Saved.count(M.Data.Circles[0].Id) && Saved["_invite"] == "77",
		"every row met has fifteen numbers; a circle never met is not saved; the day's invitation kept (%zu keys)", Saved.size());
	CG::FModel L = Fresh(Proto);
	L.In = 2;
	L.LoadState(Saved);
	L.Save(Again);
	bool bSame = Saved == Again && L.LastInviteDay == 77 && L.In < 0 && L.By < 0;
	for (int C = 0; C < (int)M.Data.Circles.size(); C++)
	{
		const CG::FState& A = M.States[(size_t)C];
		const CG::FState& B = L.States[(size_t)C];
		bSame &= A.InvitedDay == B.InvitedDay && A.Visits == B.Visits && A.LastDay == B.LastDay && A.Deeds == B.Deeds && A.DeedDay == B.DeedDay && A.bGift == B.bGift
			&& A.RemindDay == B.RemindDay && A.RoundsDay == B.RoundsDay && A.RoundsDone == B.RoundsDone && A.Brought == B.Brought && A.BringDay == B.BringDay && A.BackDay == B.BackDay
			&& A.Occs == B.Occs && A.OccDay == B.OccDay && A.Won == B.Won && M.Level(C) == L.Level(C);
	}
	CHECKV(bSame, "saved, read back, saved again: the same, every number, every level; out of any meeting");
	// the nine numbers of the saves from before the things brought
	{
		const int Knit = Proto.Data.Find("knitters");
		std::map<std::string, std::string> Nine;
		Nine["knitters"] = "3,4,26,1,32,1,25,26,2";
		Nine["_invite"] = "26";
		CG::FModel O = Fresh(Proto);
		O.LoadState(Nine);
		const CG::FState& St = O.S(Knit);
		CHECKV(St.InvitedDay == 3 && St.Visits == 4 && St.LastDay == 26 && St.Deeds == 1 && St.DeedDay == 32 && St.bGift && St.RemindDay == 25 && St.RoundsDay == 26 && St.RoundsDone == 2
			&& St.Brought == 0 && St.BringDay == -1 && St.BackDay == -1 && O.Level(Knit) == CG::ELevel::Regular,
			"a nine-number row: its nine read, the things brought at their defaults");
		std::map<std::string, std::string> Out;
		O.Save(Out);
		CHECKV(Out["knitters"] == "3,4,26,1,32,1,25,26,2,0,-1,-1,0,-1,0", "... and written back as fifteen (%s)", Out["knitters"].c_str());
		// a nine-number row of a day he left mid-meeting: he goes on from the next round, and it plays on with the things brought
		std::map<std::string, std::string> Mid;
		const int Day = NextMeeting(O, Knit, 40);
		char Row[96];
		std::snprintf(Row, sizeof Row, "%d,1,%d,0,-1,0,%d,%d,1", Day - 10, Day - 7, Day, Day);
		Mid["knitters"] = Row;
		CG::FModel Q = Fresh(Proto);
		Q.LoadState(Mid);
		FPocket Pocket;
		Pocket.Items[Q.Data.Circles[(size_t)Knit].Bring] = 1;
		std::vector<CG::FEvent> Ev;
		FPlay P;
		P.Pocket = &Pocket;
		Play(Q, Knit, Day, Ev, P);
		bool bFromTwo = false;
		for (const CG::FEvent& E : Ev)
		{
			if (E.What == CG::EEvent::RoundLine)
			{
				bFromTwo = E.N == 2;
				break;
			}
		}
		CHECKV(bFromTwo && Count(Ev, CG::EEvent::Visit) == 1 && Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 1 && Q.S(Knit).Visits == 2,
			"a nine-number row saved after a round: on from round 2, the visit counts, the thing brought and given back");
		// rows that are odd: short, empty fields, too many rounds, a visit with no invitation
		std::map<std::string, std::string> Odd;
		Odd["knitters"] = "7";
		Odd["guitar"] = ",,,,,,,,,";
		Odd["choir"] = "-1,2,11,0,-1,0,-1,11,9,1,11,11";
		Odd["nobody"] = "1,2,3";
		CG::FModel R = Fresh(Proto);
		R.LoadState(Odd);
		const int Gt = Proto.Data.Find("guitar"), Ch = Proto.Data.Find("choir");
		CHECKV(R.Level(Knit) == CG::ELevel::Invited && R.S(Knit).Visits == 0 && R.Level(Gt) == CG::ELevel::Stranger && R.S(Ch).RoundsDone == R.Data.Circles[(size_t)Ch].Rounds
			&& R.S(Ch).InvitedDay == 11 && R.Level(Ch) == CG::ELevel::Guest,
			"odd rows read without harm (a short one, empty fields, rounds over the count clamped, a visit without an invitation made invited)");
	}
	// the save mid-meeting: he is out of it, the rounds of the day kept
	{
		const int C = Proto.Data.Find("choir");
		CG::FModel A = Fresh(Proto);
		const int Day = NextMeeting(A, C, 5);
		A.S(C).InvitedDay = Day - 1;
		CG::FSeen Seen;
		Seen.Circle = C;
		Seen.There = 5;
		Seen.NearestM = 2.f;
		std::vector<CG::FEvent> Ev;
		int Presses = 0;
		for (int I = 0; I < 400 && Presses < 3; I++)
		{
			A.Tick(0.25f, Day, Wd(Day), Seen, Ev);
			if (A.Prompt(Day))
			{
				Presses += A.Press(Day, Wd(Day), Ev) ? 1 : 0;
			}
		}
		std::map<std::string, std::string> S;
		A.Save(S);
		CG::FModel B = Fresh(Proto);
		B.LoadState(S);
		CHECKV(A.In == C && B.In < 0 && B.S(C).RoundsDone == 2 && B.Prompt(Day) == 0, "saved in the middle of the second round: read back out of the meeting, two rounds done");
	}
}

static void RulesWeather(const CG::FModel& Proto)
{
	std::printf("the weather: no invitation to, and no reminder of, a meeting the forecast keeps home (WeatherFits)\n");
	const CG::FRules& R = Proto.Data.R;
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		const bool bEarly = Ci.Hour < R.EarlyHour;
		// a frost on the meeting's day only: the forecast is asked about that day, by how many days ahead it is
		CG::FModel M = Fresh(Proto);
		const int Day = NextMeeting(M, C, 3);
		int Asked = 0, AskedFrom = 0;
		M.WeatherFits = [&](int Cc, int Ahead) { Asked++; return !(Cc == C && AskedFrom + Ahead == Day); };
		std::vector<CG::FEvent> Ev;
		int Invites = 0;
		for (int D = Day - R.InviteAheadDays; D < Day; D++)
		{
			AskedFrom = D;
			CHECK(!M.CouldInvite(C, D, Wd(D), 12.f), "%s: not asked in town %d day(s) before a meeting in the frost", Ci.Id.c_str(), Day - D);
			Invites += M.TownInvite(C, D, Wd(D), 12.f, true, 99.f, Ev) ? 1 : 0;
		}
		CHECK(Invites == 0 && Ev.empty() && Asked > 0, "%s: nobody invites him to a meeting the frost calls off (asked %d)", Ci.Id.c_str(), Asked);
		// invited before the frost was forecast: no reminder either, the eve nor the day
		M.S(C).InvitedDay = Day - 5;
		for (int D = Day - 1; D <= Day; D++)
		{
			AskedFrom = D;
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				M.Remind(D, Wd(D), H, Ev);
			}
		}
		CHECK(Count(Ev, CG::EEvent::Remind, C) == 0, "%s: no reminder of a meeting the frost calls off", Ci.Id.c_str());
		// a later meeting is mild (not the day after the frost: the guitar meets two evenings running): invited and reminded
		const int Next = NextMeeting(M, C, Day + 2);
		CG::FModel M2 = Fresh(Proto);
		M2.WeatherFits = [&](int Cc, int Ahead) { return !(Cc == C && AskedFrom + Ahead == Day); };
		AskedFrom = Next - 1;
		Ev.clear();
		CHECK(M2.TownInvite(C, Next - 1, Wd(Next - 1), 12.f, true, 99.f, Ev) && Count(Ev, CG::EEvent::Invited, C) == 1, "%s: a mild week: invited", Ci.Id.c_str());
		Ev.clear();
		M2.S(C).InvitedDay = Next - 3;
		for (int D = Next - 1; D <= Next; D++)
		{
			AskedFrom = D;
			for (float H = 0.f; H < 24.f; H += 0.25f)
			{
				M2.Remind(D, Wd(D), H, Ev);
			}
		}
		CHECK(Count(Ev, CG::EEvent::Remind, C) == 1, "%s: a mild week: reminded once (%s)", Ci.Id.c_str(), bEarly ? "the eve" : "the day");
		// no forecast given (null): as before
		CG::FModel M3 = Fresh(Proto);
		M3.WeatherFits = nullptr;
		Ev.clear();
		CHECK(M3.TownInvite(C, Day - 1, Wd(Day - 1), 12.f, true, 99.f, Ev), "%s: without a forecast the invitation goes as before", Ci.Id.c_str());
	}
	CHECKV(true, "the weather gate for every circle");
}

static void Rules(const CG::FModel& Proto)
{
	RulesLevels(Proto);
	RulesLeaving(Proto);
	RulesMissed(Proto);
	RulesReminders(Proto);
	RulesInvites(Proto);
	RulesWeather(Proto);
	RulesSets(Proto);
	RulesBring(Proto);
	RulesSave(Proto);
}

// --------------------------------------------------------------------------------------------------------- the data

static std::map<std::string, std::string> Table(const std::string& Path)
{
	std::map<std::string, std::string> Out;
	LyudJson::FValue Root;
	if (ParseFile(Path, Root))
	{
		for (const auto& F : Root.Fields)
		{
			Out[F.first] = F.second.Str;
		}
	}
	return Out;
}

static const char* const DayEn[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
static const char* const DayRu[] = { "понедельник", "вторник", "сред", "четверг", "пятниц", "суббот", "воскресень" };
static const char* const DayJa[] = { "月曜", "火曜", "水曜", "木曜", "金曜", "土曜", "日曜" };
static const char* const NumEn[] = { "twelve", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve" };
static const char* const NumJa[] = { "零", "一", "二", "三", "四", "五", "六", "七", "八", "九", "十", "十一", "十二" };

/** The text after the tuple that opens with ("club", "<Key>" in strings_src.py's notices: ru, en, ja. */
static bool Notice(const std::string& Src, const std::string& Key, std::string Out[3])
{
	const std::string Open = "\"" + Key + "\", _monthly(";
	size_t At = Src.find(Open);
	if (At == std::string::npos)
	{
		const std::string Open2 = "\"" + Key + "\", (";
		At = Src.find(Open2);
		if (At == std::string::npos)
		{
			return false;
		}
	}
	At = Src.find('\n', At);
	for (int L = 0; L < 3 && At != std::string::npos; L++)
	{
		const size_t Q0 = Src.find('"', At);
		const size_t Q1 = Q0 == std::string::npos ? Q0 : Src.find('"', Q0 + 1);
		if (Q1 == std::string::npos)
		{
			return false;
		}
		Out[L] = Src.substr(Q0 + 1, Q1 - Q0 - 1);
		At = Src.find('\n', Q1);
	}
	return true;
}

static void DataTimes(const CG::FModel& Proto)
{
	std::printf("the meetings' days, hours and places: circle_guest.json, circles.json, the activities, the board\n");
	LyudJson::FValue Circles, Acts;
	CHECKV(ParseFile(Content + "/PeopleData/circles.json", Circles) && ParseFile(Content + "/PeopleData/activities.json", Acts), "circles.json and activities.json read");
	const std::string Src = ReadFile("tools/paper/strings_src.py");
	CHECKV(!Src.empty(), "tools/paper/strings_src.py read");
	CHECKV(Circles["circles"].Items.size() == Proto.Data.Circles.size(), "as many circles in the life as the hero may join (%zu, %zu)", Circles["circles"].Items.size(),
		Proto.Data.Circles.size());
	const CG::FRules& R = Proto.Data.R;
	for (size_t I = 0; I < Circles["circles"].Items.size(); I++)
	{
		const LyudJson::FValue& V = Circles["circles"].Items[I];
		const std::string Id = V["id"].Str, Act = V["activity"].Str;
		const int C = Proto.Data.Find(Id);
		CHECK(C == (int)I, "%s: in the same order in circle_guest.json (%d)", Id.c_str(), C);
		if (C < 0)
		{
			continue;
		}
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		int Days = 0;
		std::vector<int> List;
		for (const LyudJson::FValue& D : V["days"].Items)
		{
			Days |= 1 << (D.I(0) % 7);
			List.push_back(D.I(0) % 7);
		}
		const float Hour = V["hour"].F(-1.f);
		CHECKV(Ci.Days == Days && std::fabs(Ci.Hour - Hour) < 0.01f && Ci.Place == V["place"].Str && Ci.Rounds == 3 && Ci.Sets >= 2,
			"%s: %s at %02d:%02d, %s; three rounds a set, %d sets (circle_guest.json the same as circles.json)", Id.c_str(), V["days"].Items.size() == 1 ? DayEn[List[0]] : "twice a week",
			(int)Hour, (int)std::lround((Hour - std::floor(Hour)) * 60.f),
			Ci.Place.c_str(), Ci.Sets);
		// the activity's hours hold the whole window the life gives the meeting (FWorld::MeetNow 4)
		const LyudJson::FValue* A = nullptr;
		for (const LyudJson::FValue& Av : Acts["activities"].Items)
		{
			A = Av["id"].Str == Act ? &Av : A;
		}
		CHECK(A && (*A)["circle"].I(0) == 1 && (*A)["hours"].Items.size() == 2 && (*A)["hours"][0].F(99.f) <= Hour - R.Before && (*A)["hours"][1].F(0.f) >= Hour + R.After,
			"%s: the activity %s is a circle's and its hours hold the meeting (%.2f..%.2f)", Id.c_str(), Act.c_str(), A ? (*A)["hours"][0].F(0.f) : -1.f, A ? (*A)["hours"][1].F(0.f) : -1.f);
		// the board's notice says the same day and hour
		std::string Text[3];
		const bool bFound = Notice(Src, Act, Text) || Notice(Src, Id, Text);
		CHECK(bFound, "%s: a notice on the board (%s)", Id.c_str(), Act.c_str());
		if (!bFound)
		{
			continue;
		}
		bool bDaysOk = true;
		for (const int D : List)
		{
			bDaysOk &= Text[1].find(DayEn[D]) != std::string::npos && Text[0].find(DayRu[D]) != std::string::npos && Text[2].find(DayJa[D]) != std::string::npos;
		}
		// no other weekday named
		for (int D = 0; D < 7; D++)
		{
			if (!((Days >> D) & 1))
			{
				bDaysOk &= Text[1].find(DayEn[D]) == std::string::npos && Text[2].find(DayJa[D]) == std::string::npos;
			}
		}
		const int H = (int)std::floor(Hour);
		const bool bHalf = Hour - (float)H > 0.25f;
		const std::string En = bHalf ? std::string("half past ") + NumEn[H % 12] : std::string(NumEn[H % 12 ? H % 12 : 12]);
		// (ja: in kanji on the twelve-hour clock, or in figures on the twenty-four: 七時, 19時)
		const std::string Ja = std::string(NumJa[H > 12 ? H - 12 : H]) + "時" + (bHalf ? "半" : "");
		const std::string Ja24 = std::to_string(H) + "時" + (bHalf ? "半" : "");
		const bool bHourOk = Text[1].find(En) != std::string::npos && (Text[2].find(Ja) != std::string::npos || (H >= 10 && Text[2].find(Ja24) != std::string::npos));
		CHECKV(bDaysOk && bHourOk, "%s: the board says the same days and hour in en and ja (and the days in ru): \"%s\", \"%s\"", Id.c_str(), En.c_str(), Ja.c_str());
		if (!bDaysOk || !bHourOk)
		{
			std::printf("       en: %s\n       ja: %s\n", Text[1].c_str(), Text[2].c_str());
		}
	}
}

static void DataWords(const CG::FModel& Proto)
{
	std::printf("the words, ru/en/ja\n");
	const char* const Langs[] = { "ru", "en", "ja" };
	std::map<std::string, std::string> T[3], City[3];
	for (int L = 0; L < 3; L++)
	{
		T[L] = Table(Content + "/Localization/circles/strings_" + Langs[L] + ".json");
		City[L] = Table(Content + "/Localization/city/strings_" + Langs[L] + ".json");
		CHECKV(!T[L].empty() && !City[L].empty(), "Localization/circles and city strings_%s.json read (%zu)", Langs[L], T[L].size());
	}
	std::vector<std::string> Common = { "circles.toast.invited", "circles.toast.gift", "circles.toast.member", "circles.toast.left", "circles.toast.back", "circles.level.1",
		"circles.level.2", "circles.level.3", "circles.level.4" };
	int Missing = 0, Checked = 0;
	auto Need = [&](std::map<std::string, std::string>* Tab, const std::string& Key)
	{
		for (int L = 0; L < 3; L++)
		{
			Checked++;
			const auto It = Tab[L].find(Key);
			if (It == Tab[L].end() || It->second.empty())
			{
				if (Missing++ < 20)
				{
					std::printf("    missing %s: %s\n", Langs[L], Key.c_str());
				}
			}
		}
	};
	for (const std::string& K : Common)
	{
		Need(T, K);
	}
	LyudJson::FValue Guest;
	ParseFile(Content + "/PeopleData/circle_guest.json", Guest);
	for (int C = 0; C < (int)Proto.Data.Circles.size(); C++)
	{
		const CG::FCircle& Ci = Proto.Data.Circles[(size_t)C];
		const std::string P = "circles." + Ci.Id + ".", B = "line.town.circle." + Ci.Id + ".";
		// every round of every set (SetNow, WordsOf: r<k*3+n>, do<k*3+n>, hero<k*3+n>)
		for (int N = 1; N <= Ci.Sets * Ci.Rounds; N++)
		{
			Need(T, B + "r" + std::to_string(N));
			Need(T, P + "do" + std::to_string(N));
			Need(T, P + "hero" + std::to_string(N));
		}
		// and nothing past the last set (words that would never be said)
		const int Past = Ci.Sets * Ci.Rounds + 1;
		CHECK(!T[0].count(B + "r" + std::to_string(Past)) && !T[0].count(P + "do" + std::to_string(Past)), "%s: no round's words past the last set (%d)", Ci.Id.c_str(), Past);
		for (const char* K : { "name", "join", "brought", "remind", "note.invited", "note.first", "note.regular", "note.member", "note.brought" })
		{
			Need(T, P + K);
		}
		if (Ci.Hour < Proto.Data.R.EarlyHour)
		{
			Need(T, P + "eve");
		}
		if (!Ci.DeedEvent.empty())
		{
			Need(T, P + "deed");
			Need(T, P + "note.deed");
		}
		for (const char* K : { "come", "first", "again", "missed", "thanks", "bye", "regular", "member" })
		{
			Need(T, B + K);
		}
		for (int N = 1; N <= Ci.Invites; N++)
		{
			Need(T, B + "invite." + std::to_string(N));
		}
		// who says the rounds: "old" or anybody (ULyudCircles::Say knows no other)
		CHECK(Ci.Lead.empty() || Ci.Lead == "old", "%s: lead \"%s\" is one ULyudCircles::Say knows", Ci.Id.c_str(), Ci.Lead.c_str());
		// the children's lines name only lines there are
		for (const LyudJson::FValue& Y : Guest["circles"][(size_t)C]["young"].Items)
		{
			Need(T, B + Y.Str);
		}
		// the stamps' names and clues (the collection's page)
		Need(City, "city.coll.circles." + Ci.Id);
		Need(City, "city.coll.circles." + Ci.Id + ".hint");
		const std::string Stamp = Guest["circles"][(size_t)C]["deed"]["stamp"].Str;
		if (!Stamp.empty())
		{
			Need(City, "city.coll.circles." + Stamp);
			Need(City, "city.coll.circles." + Stamp + ".hint");
		}
	}
	Need(City, "city.coll.circles.title");
	Need(City, "city.coll.reward.circles.name");
	Need(City, "city.coll.reward.circles.note");
	// the "{0}" of the toasts that name something, in every language
	int Holes = 0;
	for (int L = 0; L < 3; L++)
	{
		for (const char* K : { "circles.toast.invited", "circles.toast.gift", "circles.toast.member", "circles.toast.back" })
		{
			Holes += T[L][K].find("{0}") == std::string::npos ? 1 : 0;
		}
	}
	CHECKV(Missing == 0, "every word the game asks for is there in ru, en and ja (%d looked up, %d missing)", Checked, Missing);
	CHECKV(Holes == 0, "the toasts that name a circle or a thing have their {0} in every language (%d without)", Holes);
	// the key sets are the same in the three languages
	bool bSameKeys = T[0].size() == T[1].size() && T[1].size() == T[2].size();
	for (const auto& KV : T[0])
	{
		bSameKeys &= T[1].count(KV.first) && T[2].count(KV.first);
	}
	CHECKV(bSameKeys, "the three tables have the same keys (%zu, %zu, %zu)", T[0].size(), T[1].size(), T[2].size());
}

static void DataItems(const CG::FModel& Proto)
{
	std::printf("the things: brought, given back, the gifts\n");
	const std::string Inv = ReadFile("unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/LyudInventory.cpp");
	const std::string Interiors = ReadFile(Content + "/City/interiors.json");
	const std::string Garden = ReadFile(Content + "/Garden/garden.json");
	CHECKV(!Inv.empty() && !Interiors.empty(), "LyudInventory.cpp and interiors.json read");
	for (const CG::FCircle& Ci : Proto.Data.Circles)
	{
		bool bItems = true;
		for (const std::string& It : { Ci.Bring, Ci.Back, Ci.Gift })
		{
			bItems &= !It.empty() && Inv.find("TEXT(\"" + It + "\")") != std::string::npos;
		}
		// what he is to bring can be had: a shop sells it, or the garden grows it
		const bool bCanHave = Interiors.find("\"item\": \"" + Ci.Bring + "\"") != std::string::npos || Garden.find("\"yield\": \"" + Ci.Bring + "\"") != std::string::npos;
		CHECKV(bItems && bCanHave && Ci.BackCount >= 1 && Ci.GiftCount >= 1, "%s: brings %s (to be had: %s), gives back %d %s, the gift %d %s: all items of the game", Ci.Id.c_str(), Ci.Bring.c_str(),
			bCanHave ? "yes" : "NO", Ci.BackCount, Ci.Back.c_str(), Ci.GiftCount, Ci.Gift.c_str());
	}
}

static void DataBond(const CG::FModel& Proto)
{
	std::printf("the bond: +%s a member there, once a day (friends.json \"circle\")\n", "5");
	LyudFriends::FModel F;
	std::string Error;
	const bool bLoad = F.Data.Load(ReadFile(Content + "/PeopleData/friends.json"), Error);
	CHECKV(bLoad, "friends.json read (%s)", bLoad ? "ok" : Error.c_str());
	LyudJson::FValue Guest;
	ParseFile(Content + "/PeopleData/circle_guest.json", Guest);
	CHECKV(F.Data.R.Circle == 5 && Guest["bond"].I(-1) == F.Data.R.Circle, "the rule is 5 points, and circle_guest.json says the same (%d, %d)", F.Data.R.Circle, Guest["bond"].I(-1));
	const std::string Key = "t_haile_maarja", Other = "t_ferrari_arkady";
	const int A = F.Circle(Key, 10), B = F.Circle(Key, 10), Cc = F.Circle(Other, 10);
	CHECKV(A == 5 && B == 0 && Cc == 5 && F.Find(Key)->Points == 5, "a meeting: +5 each member there, not twice the same day (%d %d %d)", A, B, Cc);
	// two meetings the same day (left after two rounds of one, a dev visit): still once
	CHECKV(F.Circle(Key, 10) == 0 && F.Circle(Key, 11) == 5 && F.Find(Key)->Points == 10, "the next day again");
	// over a save the same day: not again
	std::map<std::string, std::string> S;
	F.Save(S);
	LyudFriends::FModel G;
	G.Data = F.Data;
	G.LoadState(S);
	CHECKV(G.Circle(Key, 11) == 0 && G.Find(Key)->Points == 10 && G.Circle(Key, 12) == 5, "saved and read back: the day's bond is not given again (the day kept)");
	// a whole week of meetings by the model: one bond a visit a member
	CG::FModel M = Fresh(Proto);
	const int C = Proto.Data.Find("guitar");
	std::vector<CG::FEvent> Ev;
	LyudFriends::FModel H;
	H.Data = F.Data;
	int Points = 0;
	for (int Day = 1; Day < 30; Day++)
	{
		if (!M.MeetsOn(C, Wd(Day)))
		{
			continue;
		}
		M.S(C).InvitedDay = 0;
		Ev.clear();
		FPlay P1;
		P1.LeaveAfter = 2;
		Play(M, C, Day, Ev, P1);
		M.CountVisit(C, Day, Ev);      // (developer mode's visit on top: two Visit events that day)
		for (const CG::FEvent& E : Ev)
		{
			if (E.What == CG::EEvent::Visit)
			{
				Points += H.Circle(Key, Day);
			}
		}
	}
	CHECKV(Points == 5 * 8, "eight meetings of the guitar in four weeks, a visit and a dev visit each: +5 a day, %d points", Points);
}

static void DataCollection(const CG::FModel& Proto)
{
	std::printf("the collection «Кружки города»\n");
	LyudCity::FModel City;
	std::string Error;
	const bool bLoad = City.Load(ReadFile(Content + "/City/interiors.json"), Error);
	CHECKV(bLoad, "interiors.json read (%s)", bLoad ? "ok" : Error.c_str());
	const LyudCity::FCollection* Coll = City.FindCollection("circles");
	CHECKV(Coll != nullptr, "the collection \"circles\" is there");
	if (!Coll)
	{
		return;
	}
	LyudJson::FValue Guest, X;
	ParseFile(Content + "/PeopleData/circle_guest.json", Guest);
	ParseFile("tools/city/content/x_circles.json", X);
	const std::string Set = Guest["set"].Str;
	// the pieces are what ULyudCircles gives: a circle's id at the first visit, a deed's stamp
	std::vector<std::string> Given;
	for (const LyudJson::FValue& V : Guest["circles"].Items)
	{
		Given.push_back(V["id"].Str);
	}
	for (const LyudJson::FValue& V : Guest["circles"].Items)
	{
		if (!V["deed"]["stamp"].Str.empty())
		{
			Given.push_back(V["deed"]["stamp"].Str);
		}
		// (the month's occasion won: the anglers' contest, circles-deeper)
		if (!V["occasion"]["stamp"].Str.empty())
		{
			Given.push_back(V["occasion"]["stamp"].Str);
		}
	}
	std::set<std::string> A(Coll->Pieces.begin(), Coll->Pieces.end()), B(Given.begin(), Given.end());
	CHECKV(Set == "circles" && Coll->Pieces.size() == 11 && A == B && A.size() == 11, "eleven pieces, and each is a stamp the game gives (%zu pieces, %zu given)", Coll->Pieces.size(), B.size());
	CHECKV(Coll->Reward.Any() && Coll->Reward.Pay == 120 && X["rewards"]["circles"]["pay"].I(0) == 120, "it pays 120 roubles (%d; x_circles.json %d)", Coll->Reward.Pay,
		X["rewards"]["circles"]["pay"].I(0));
	// played: a hero at every circle and its deeds, stamp by stamp as Handle gives them; paid once, at the last
	CG::FModel M = Fresh(Proto);
	std::vector<CG::FEvent> Ev;
	int Paid = 0, PaidAt = -1, Stamps = 0;
	long long Pay = 0;
	const std::map<std::string, std::pair<std::string, std::string>> Deeds = {
		{ "anglers", { "fish_caught", "fish_cod" } }, { "painters", { "photo", "pier" } }, { "naturalists", { "bird_seen", "GreatTit" } }, { "guitar", { "play_tune", "bonfire" } } };
	for (int Day = 1; Day < 60; Day++)
	{
		for (int C = 0; C < (int)M.Data.Circles.size(); C++)
		{
			if (!M.MeetsOn(C, Wd(Day)))
			{
				continue;
			}
			const CG::FCircle& Ci = M.Data.Circles[(size_t)C];
			Ev.clear();
			Play(M, C, Day, Ev);
			// the deed, by the meeting (At is set by the last Tick: he stands by it); twice, a day apart
			CG::FSeen Seen;
			Seen.Circle = C;
			Seen.There = 3;
			Seen.NearestM = 3.f;
			M.Tick(0.25f, Day, Wd(Day), Seen, Ev);
			const auto D = Deeds.find(Ci.Id);
			if (D != Deeds.end())
			{
				M.OnGameEvent(D->second.first, D->second.second, Day, Ev);
			}
			for (const CG::FEvent& E : Ev)
			{
				const std::string Stamp = E.What == CG::EEvent::FirstVisit ? Ci.Id : E.What == CG::EEvent::Deed && E.N == 1 ? Guest["circles"][(size_t)C]["deed"]["stamp"].Str : "";
				if (!Stamp.empty())
				{
					Stamps += City.GiveStamp(Set + "/" + Stamp) ? 1 : 0;
					City.GiveStamp(Set + "/" + Stamp);     // (given twice: no harm)
				}
			}
			for (const LyudCity::FCollection* P : City.TakeRewards(Day))
			{
				if (P->Id == "circles")
				{
					Paid++;
					PaidAt = Day;
					Pay += P->Reward.Pay;
				}
			}
		}
	}
	// the eleventh: the anglers' contest won (no contest played here: Handle gives its stamp on the first win)
	const bool bTenUnpaid = Stamps == 10 && Paid == 0 && City.CountStamps("circles") == 10;
	Stamps += City.GiveStamp(Set + "/anglers_contest") ? 1 : 0;
	for (const LyudCity::FCollection* P : City.TakeRewards(60))
	{
		if (P->Id == "circles")
		{
			Paid++;
			PaidAt = 60;
			Pay += P->Reward.Pay;
		}
	}
	CHECKV(bTenUnpaid && Stamps == 11 && Paid == 1 && Pay == 120 && City.IsRewarded("circles") && City.CountStamps("circles") == 11,
		"eight weeks at every meeting, a deed at each that has one: ten stamps, nothing paid; the contest's eleventh pays 120 roubles once (day %d)", PaidAt);
	// over a save: not again
	std::map<std::string, std::string> S;
	City.SaveState(S);
	LyudCity::FModel City2;
	City2.Load(ReadFile(Content + "/City/interiors.json"), Error);
	City2.LoadState(S);
	City2.GiveStamp(Set + "/anglers");
	int Again = 0;
	for (const LyudCity::FCollection* P : City2.TakeRewards(200))
	{
		Again += P->Id == "circles" ? 1 : 0;
	}
	CHECKV(Again == 0 && City2.IsRewarded("circles"), "saved and read back: complete and paid, not paid again");
	// nine of ten: not yet
	LyudCity::FModel City3;
	City3.Load(ReadFile(Content + "/City/interiors.json"), Error);
	for (size_t I = 0; I + 1 < Coll->Pieces.size(); I++)
	{
		City3.GiveStamp(Set + "/" + Coll->Pieces[I]);
	}
	int Early = 0;
	for (const LyudCity::FCollection* P : City3.TakeRewards(5))
	{
		Early += P->Id == "circles" ? 1 : 0;
	}
	City3.GiveStamp(Set + "/" + Coll->Pieces.back());
	int Late = 0;
	for (const LyudCity::FCollection* P : City3.TakeRewards(6))
	{
		Late += P->Id == "circles" ? 1 : 0;
	}
	CHECKV(Early == 0 && Late == 1, "ten stamps of eleven pay nothing; the eleventh pays");
}

static void Data(const CG::FModel& Proto)
{
	DataTimes(Proto);
	DataWords(Proto);
	DataItems(Proto);
	DataBond(Proto);
	DataCollection(Proto);
}

int main(int Argc, char** Argv)
{
	const std::string Mode = Argc > 1 ? Argv[1] : "all";
	if (Mode != "all" && Mode != "rules" && Mode != "data" && Mode != "test")
	{
		std::printf("usage: circlesim [all|rules|data]\n");
		return 2;
	}
	CG::FModel Proto;
	std::string Error;
	const bool bData = Proto.Data.Load(ReadFile(Content + "/PeopleData/circle_guest.json"), Error);
	CHECKV(bData, "circle_guest.json read (%s): %zu circles", bData ? "ok" : Error.c_str(), Proto.Data.Circles.size());
	if (!bData)
	{
		return 1;
	}
	Proto.Reset();
	if (Mode != "data")
	{
		Rules(Proto);
	}
	if (Mode != "rules")
	{
		Data(Proto);
	}
	std::printf("\ncirclesim %s: %d passed, %d failed\n", Mode.c_str(), Passed, Failures);
	return Failures ? 1 : 0;
}

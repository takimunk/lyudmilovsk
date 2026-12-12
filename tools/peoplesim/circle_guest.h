// tools/peoplesim/run.sh circles [days]: the hero at the circles' meetings (docs/circles.md), the rules of
// Private/People/CircleGuestModel.h. First the rules alone (an invitation, the rounds, leaving early, the visits that make
// a regular, the deed, the reminders, meetings missed, saving), then the real town over two weeks (14 days) with a hero
// who comes to every meeting twenty minutes in, as the game sees it (ULyudCircles: who of the circle is at it), presses
// "E" when it is offered, once leaves after two rounds and once stays away.
// Included by peoplesim.cpp.

#include "People/CircleFestivals.h"
#include "People/CircleGuestModel.h"

namespace CircleGuestTest
{
	namespace CG = LyudCircleGuest;

	static int Count(const std::vector<CG::FEvent>& Ev, CG::EEvent What, int Circle = -1)
	{
		int N = 0;
		for (const CG::FEvent& E : Ev)
		{
			N += E.What == What && (Circle < 0 || E.Circle == Circle) ? 1 : 0;
		}
		return N;
	}

	/** The last occasion's event of the events (its N and outcome), {-1, -1} none. */
	static std::pair<int, int> OccOf(const std::vector<CG::FEvent>& Ev)
	{
		std::pair<int, int> R(-1, -1);
		for (const CG::FEvent& E : Ev)
		{
			R = E.What == CG::EEvent::Occasion ? std::make_pair(E.N, E.Arg) : R;
		}
		return R;
	}

	/** He carries what the circle is glad of (FSeen::bBring) in the meetings PlayMeeting plays. */
	static bool bCarries = false;
	/** Fish he lands in the meetings PlayMeeting plays (a contest's count), one a round from the first. */
	static int FishToLand = 0;

	/** Plays a whole meeting on the model alone: he stands by, joins, presses every "E". Returns the seconds it took. */
	static float PlayMeeting(CG::FModel& M, int C, int Day, int Weekday, std::vector<CG::FEvent>& Ev, int LeaveAfterRounds = 99)
	{
		CG::FSeen Seen;
		Seen.Circle = C;
		Seen.There = 4;
		Seen.NearestM = 2.f;
		Seen.bBring = bCarries;
		float T = 0.f;
		int Rounds = 0;
		for (; T < 600.f; T += 0.25f)
		{
			if (Rounds >= LeaveAfterRounds)
			{
				Seen.NearestM = 60.f;
			}
			M.Tick(0.25f, Day, Weekday, Seen, Ev);
			const int P = M.Prompt(Day);
			if (P && Seen.NearestM < 10.f)
			{
				Rounds += P == 2 ? 1 : 0;
				M.Press(Day, Weekday, Ev);
				for (int F = 0; F < 2 && FishToLand > 0 && P == 2; F++)
				{
					FishToLand--;
					M.OnGameEvent("fish_caught", "fish_perch", Day, Ev);
				}
			}
			if (M.In < 0 && (Count(Ev, CG::EEvent::Visit) || Count(Ev, CG::EEvent::Left)))
			{
				break;
			}
		}
		return T;
	}
}

static int CircleGuest(int Argc, char** Argv)
{
	using namespace CircleGuestTest;
	const int Fails0 = Failures;
	int NumDays = 14;
	for (int I = 0; I < Argc; I++)
	{
		if (std::atoi(Argv[I]) > 0)
		{
			NumDays = std::atoi(Argv[I]);
		}
	}
	CG::FModel M;
	std::string Error;
	const bool bData = M.Data.Load(ReadFile(std::string(DataDir) + "/circle_guest.json"), Error);
	CHECK(bData, "circle_guest.json is read (%s)", bData ? "ok" : Error.c_str());
	if (!bData)
	{
		return 1;
	}
	M.Reset();
	const CG::FRules& R = M.Data.R;
	const int Anglers = M.Data.Find("anglers"), Knit = M.Data.Find("knitters"), Guitar = M.Data.Find("guitar"), Choir = M.Data.Find("choir");
	CHECK(Anglers >= 0 && Knit >= 0 && Guitar >= 0 && Choir >= 0 && M.Data.Circles.size() == 6, "six circles (%zu)", M.Data.Circles.size());

	// ------------------------------------------------------------------------------------------------- the rules alone
	std::printf("the rules alone:\n");
	std::vector<CG::FEvent> Ev;
	// Monday (day 0): a knitter met in town (they meet Tuesday and Friday at 11)
	CHECK(!M.TownInvite(Knit, 0, 0, 12.f, false, 1.f, Ev), "a stranger passing a member for a second is not invited");
	CHECK(M.TownInvite(Knit, 0, 0, 12.f, false, 3.5f, Ev) && Count(Ev, CG::EEvent::Invited, Knit) == 1 && Ev.back().N == 0 && Ev.back().Arg >= 1 && Ev.back().Arg <= 2,
		"near a knitter on Monday he is invited for Tuesday");
	CHECK(!M.TownInvite(Guitar, 0, 0, 12.f, true, 9.f, Ev), "one invitation a day");
	CHECK(!M.TownInvite(Anglers, 1, 1, 12.f, true, 9.f, Ev), "the anglers (Saturday) do not invite on a Tuesday: too far ahead");
	CHECK(M.TownInvite(Anglers, 3, 3, 12.f, true, 0.f, Ev), "... but on a Thursday they do, at once if they know him");
	CHECK(M.DaysToNext(Knit, 1, 10.f) == 0 && M.DaysToNext(Knit, 1, 11.f) == 3 && M.DaysToNext(Anglers, 6, 12.f) == 6, "days to the next meeting (%d %d %d)",
		M.DaysToNext(Knit, 1, 10.f), M.DaysToNext(Knit, 1, 11.f), M.DaysToNext(Anglers, 6, 12.f));
	CHECK(M.Level(Knit) == CG::ELevel::Invited && M.Level(Guitar) == CG::ELevel::Stranger, "invited is a level");
	// the reminder on Tuesday morning, once
	Ev.clear();
	M.Remind(1, 1, 8.f, Ev);
	CHECK(Ev.empty(), "no reminder three hours ahead");
	M.Remind(1, 1, 9.5f, Ev);
	M.Remind(1, 1, 10.f, Ev);
	CHECK(Count(Ev, CG::EEvent::Remind, Knit) == 1 && Ev[0].N == 0, "one reminder on the day, within two hours of it (%zu)", Ev.size());
	// the anglers' the evening before (Friday day 4 for Saturday day 5), and not again at dawn
	Ev.clear();
	M.Remind(4, 4, 19.f, Ev);
	CHECK(Count(Ev, CG::EEvent::Remind, Anglers) == 0, "the dawn circle is not told at seven in the evening");
	M.Remind(4, 4, 20.5f, Ev);
	M.Remind(4, 4, 21.f, Ev);
	M.Remind(5, 5, 5.f, Ev);
	CHECK(Count(Ev, CG::EEvent::Remind, Anglers) == 1 && Ev.back().N == 1, "the dawn circle is told the evening before, once (%d)", Count(Ev, CG::EEvent::Remind, Anglers));
	// a whole meeting
	Ev.clear();
	const float Took = PlayMeeting(M, Knit, 1, 1, Ev);
	CHECK(Count(Ev, CG::EEvent::Welcome) == 1 && Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 1, "joining an invited circle: the first welcome");
	CHECK(Count(Ev, CG::EEvent::RoundLine) == 3 && Count(Ev, CG::EEvent::HeroLine) == 3 && Count(Ev, CG::EEvent::Bye) == 1, "three rounds, each a line and his own, then the goodbye");
	CHECK(Count(Ev, CG::EEvent::Visit) == 1 && Count(Ev, CG::EEvent::FirstVisit) == 1 && Count(Ev, CG::EEvent::Regular) == 0, "the first visit gives the stamp's event");
	CHECK(Took > 25.f && Took < 75.f, "a meeting's scene takes about a minute with every E pressed at once (%.0f s)", Took);
	CHECK(M.Level(Knit) == CG::ELevel::Guest && M.Prompt(1) == 0, "a guest now; no second visit the same day");
	{
		CG::FSeen Seen;
		Seen.Circle = Knit;
		Seen.There = 4;
		Seen.NearestM = 2.f;
		Ev.clear();
		for (int I = 0; I < 80; I++)
		{
			M.Tick(0.25f, 1, 1, Seen, Ev);
		}
		CHECK(M.Prompt(1) == 0 && Ev.empty(), "standing by the same meeting after it: nothing more is offered");
	}
	// a circle he was not invited to: called over after a moment's watching
	{
		CG::FSeen Seen;
		Seen.Circle = Guitar;
		Seen.There = 1;
		Seen.NearestM = 2.f;
		Ev.clear();
		for (int I = 0; I < 80; I++)
		{
			M.Tick(0.25f, 4, 4, Seen, Ev);
		}
		CHECK(Ev.empty() && M.Prompt(4) == 0, "one member alone is not a meeting");
		Seen.There = 3;
		Seen.NearestM = 30.f;
		for (int I = 0; I < 80; I++)
		{
			M.Tick(0.25f, 4, 4, Seen, Ev);
		}
		CHECK(Ev.empty() && M.Prompt(4) == 0, "thirty metres off nobody calls him");
		Seen.NearestM = 5.f;
		M.Tick(1.f, 4, 4, Seen, Ev);
		CHECK(Ev.empty() && M.Prompt(4) == 0, "not at once");
		for (int I = 0; I < 16; I++)
		{
			M.Tick(0.25f, 4, 4, Seen, Ev);
		}
		CHECK(Count(Ev, CG::EEvent::Invited, Guitar) == 1 && Ev[0].N == 1 && M.Prompt(4) == 1, "standing by a meeting four seconds he is called over, and may join");
		Ev.clear();
		M.Remind(4, 4, 19.f, Ev);
		CHECK(Count(Ev, CG::EEvent::Remind, Guitar) == 0, "no \"meets today\" a moment after the invitation, standing by it");
	}
	// leaving after one round: nothing counted, the round kept; back again: goes on from the second
	Ev.clear();
	PlayMeeting(M, Guitar, 4, 4, Ev, 1);
	CHECK(Count(Ev, CG::EEvent::Left) == 1 && Count(Ev, CG::EEvent::Visit) == 0 && M.Level(Guitar) == CG::ELevel::Invited, "walking away after one round: no visit");
	Ev.clear();
	PlayMeeting(M, Guitar, 4, 4, Ev);
	CHECK(Count(Ev, CG::EEvent::RoundLine) == 2 && Ev[1].What == CG::EEvent::RoundLine && Ev[1].N == 2 && Count(Ev, CG::EEvent::Visit) == 1,
		"back the same evening: the rounds go on from the second (%d lines)", Count(Ev, CG::EEvent::RoundLine));
	CHECK(Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 0, "... and he is not welcomed as the first time again (%d)", Ev.empty() ? -1 : Ev[0].N);
	// leaving after two rounds: it counts, with no goodbye
	Ev.clear();
	PlayMeeting(M, Guitar, 5, 5, Ev, 2);
	CHECK(Count(Ev, CG::EEvent::Visit) == 1 && Count(Ev, CG::EEvent::Bye) == 0 && Count(Ev, CG::EEvent::Left) == 0 && M.S(Guitar).Visits == 2, "two rounds of three and away: a visit all the same");
	// the sets of rounds take turns by his visits; the day's set holds when the visit is counted
	CHECK(M.Data.Circles[(size_t)Guitar].Sets >= 2 && M.SetNow(Guitar, 5) == 1 && M.WordsOf(Guitar, 5, 2) == 5 && M.SetNow(Guitar, 11) == 0 && M.WordsOf(Guitar, 11, 3) == 3,
		"the second visit played the second set of rounds, the third plays the first again (set %d on day 5, %d on day 11)", M.SetNow(Guitar, 5), M.SetNow(Guitar, 11));
	// the third visit: a regular, the gift once
	Ev.clear();
	PlayMeeting(M, Guitar, 11, 4, Ev);
	CHECK(Count(Ev, CG::EEvent::Regular) == 1 && M.Level(Guitar) == CG::ELevel::Regular && Ev[0].N == 0, "the third visit makes a regular (the gift)");
	Ev.clear();
	PlayMeeting(M, Guitar, 12, 5, Ev);
	CHECK(Count(Ev, CG::EEvent::Regular) == 0 && Count(Ev, CG::EEvent::Member) == 0, "the gift is given once");
	// two meetings missed (days 18 and 19): asked where he has been
	CHECK(M.MeetingsBetween(Guitar, 12, 25, 4) == 2 && M.MeetingsBetween(Guitar, 12, 18, 4) == 0 && M.MeetingsBetween(Guitar, 11, 12, 5) == 0, "meetings between two days (%d)",
		M.MeetingsBetween(Guitar, 12, 25, 4));
	Ev.clear();
	PlayMeeting(M, Guitar, 25, 4, Ev);
	CHECK(Ev[0].What == CG::EEvent::Welcome && Ev[0].N == 2 && Ev[0].Arg == 2, "after two meetings missed: where have you been");
	Ev.clear();
	PlayMeeting(M, Guitar, 26, 5, Ev);
	CHECK(Count(Ev, CG::EEvent::Member) == 1 && M.Level(Guitar) == CG::ELevel::Member && Ev[0].N == 0, "the sixth visit: one of their own");
	// the deed: a tune at the bonfire while he is at the meeting (joined or not), once a day; not elsewhere
	{
		Ev.clear();
		CG::FSeen Seen;
		M.Tick(0.25f, 32, 4, Seen, Ev);
		CHECK(!M.OnGameEvent("play_tune", "bonfire", 32, Ev), "a tune with no meeting near is no deed");
		Seen.Circle = Guitar;
		Seen.There = 3;
		Seen.NearestM = 3.f;
		M.Tick(0.25f, 32, 4, Seen, Ev);
		CHECK(!M.OnGameEvent("play_tune", "club_piano", 32, Ev) && !M.OnGameEvent("fish_caught", "fish_cod", 32, Ev), "another tune or a fish is not the guitar circle's deed");
		CHECK(M.OnGameEvent("play_tune", "bonfire", 32, Ev) && Count(Ev, CG::EEvent::Deed, Guitar) == 1 && Ev.back().N == 1, "a tune at the bonfire by the meeting is");
		CHECK(!M.OnGameEvent("play_tune", "bonfire", 32, Ev), "once a day");
		Seen.Circle = Anglers;
		M.Tick(0.25f, 33, 5, Seen, Ev);
		CHECK(M.OnGameEvent("fish_caught", "fish_cod", 33, Ev), "any fish by the anglers (he was invited)");
		Seen.Circle = M.Data.Find("naturalists");
		M.Tick(0.25f, 33, 5, Seen, Ev);
		CHECK(!M.OnGameEvent("bird_seen", "GreatTit", 33, Ev), "no deed with a circle that has not spoken to him yet");
	}
	// something brought for the circle: it is taken when he joins, a thing for the road at the goodbye, once a day
	{
		CHECK(!M.Data.Circles[(size_t)Guitar].Bring.empty() && !M.Data.Circles[(size_t)Guitar].Back.empty(), "the guitar circle is glad of something and gives something back");
		Ev.clear();
		bCarries = true;
		PlayMeeting(M, Guitar, 39, 4, Ev);
		CHECK(Ev.size() > 1 && Ev[0].What == CG::EEvent::Welcome && Ev[1].What == CG::EEvent::Brought && Ev[1].N == 1 && Count(Ev, CG::EEvent::Brought) == 1,
			"come with potatoes: they are taken with the hello, once");
		CHECK(Count(Ev, CG::EEvent::Back) == 1 && Count(Ev, CG::EEvent::Bye) == 1, "and a thing for the road at the goodbye");
		Ev.clear();
		PlayMeeting(M, Guitar, 40, 5, Ev, 2);
		CHECK(Count(Ev, CG::EEvent::Brought) == 1 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Visit) == 1 && M.S(Guitar).Brought == 2,
			"brought and gone before the goodbye: the visit counts, nothing for the road");
		Ev.clear();
		bCarries = false;
		PlayMeeting(M, Guitar, 46, 4, Ev);
		CHECK(Count(Ev, CG::EEvent::Brought) == 0 && Count(Ev, CG::EEvent::Back) == 0 && Count(Ev, CG::EEvent::Bye) == 1, "empty-handed: a meeting as ever");
		// a save from before the things brought (nine numbers) reads, the new numbers at their defaults
		CG::FModel Old;
		Old.Data = M.Data;
		std::map<std::string, std::string> Nine;
		Nine["guitar"] = "3,4,26,1,32,1,25,26,3";
		Old.LoadState(Nine);
		CHECK(Old.S(Guitar).Visits == 4 && Old.S(Guitar).Brought == 0 && Old.S(Guitar).BringDay == -1 && Old.S(Guitar).BackDay == -1, "an older save's row of nine numbers is read");
	}
	// the month's occasion (its day is the life's: SetToday, as ULyudCircles passes it on): its own rounds, the reminder
	// of its day, the contest's outcome (only one of their own can win), saved
	{
		CG::FModel O;
		O.Data = M.Data;
		O.Reset();
		const int Day = 60, Wd = 5;
		O.SetToday(Anglers, Day, true, 6.5f, true);
		O.SetToday(Knit, Day, false, 11.f, false);
		CHECK(O.OccToday(Anglers, Day) && !O.OccToday(Anglers, Day + 7) && !O.OccToday(Knit, Day) && !O.Data.Circles[(size_t)Anglers].OccEvent.empty(),
			"the occasion is the day the life gives, that circle's only; the anglers' is a contest");
		O.S(Anglers).InvitedDay = 50;
		O.S(Anglers).Visits = 2;
		O.S(Anglers).LastDay = 53;
		Ev.clear();
		O.Remind(Day - 1, Wd - 1, 21.f, Ev);
		O.Remind(Day, Wd, 5.f, Ev);
		CHECK(Count(Ev, CG::EEvent::Remind, Anglers) == 1 && Ev.back().N == 1, "the dawn contest is told the evening before as ever (%d)", Count(Ev, CG::EEvent::Remind, Anglers));
		O.S(Knit).InvitedDay = 50;
		O.SetToday(Knit, Day + 1, true, 14.f, true);
		Ev.clear();
		O.Remind(Day + 1, Wd + 1, 12.5f, Ev);
		CHECK(Count(Ev, CG::EEvent::Remind, Knit) == 1 && Ev.back().N == 2, "the knitters' scarves at two: the occasion's own reminder, by its own hour");
		Ev.clear();
		FishToLand = 4;
		PlayMeeting(O, Anglers, Day, Wd, Ev);
		int Words = 0;
		for (const CG::FEvent& E : Ev)
		{
			Words += E.What == CG::EEvent::RoundLine && O.WordsOf(Anglers, Day, E.N) == CG::OccWords + E.N ? 1 : 0;
		}
		CHECK(Words == 3 && Count(Ev, CG::EEvent::Occasion, Anglers) == 1 && OccOf(Ev).second == 3 && O.S(Anglers).Won == 0,
			"a guest at the contest: its own three rounds, and he fishes out of the contest (%d words, outcome %d)", Words, OccOf(Ev).second);
		O.S(Anglers).Visits = 6;
		O.SetToday(Anglers, Day + 28, true, 6.5f, true);
		Ev.clear();
		FishToLand = 4;
		PlayMeeting(O, Anglers, Day + 28, Wd, Ev);
		CHECK(Count(Ev, CG::EEvent::Occasion, Anglers) == 1 && OccOf(Ev).second == 1 && OccOf(Ev).first == 2 && O.S(Anglers).Won == 1,
			"one of their own with four fish beats the best of them (%d): he wins the prize", CG::FModel::BestOf(Anglers, Day + 28));
		O.SetToday(Anglers, Day + 56, true, 6.5f, true);
		Ev.clear();
		FishToLand = 0;
		PlayMeeting(O, Anglers, Day + 56, Wd, Ev);
		CHECK(Count(Ev, CG::EEvent::Occasion, Anglers) == 1 && OccOf(Ev).second == 2 && O.S(Anglers).Won == 1, "with nothing landed one of them wins");
		Ev.clear();
		PlayMeeting(O, Anglers, Day + 63, Wd, Ev);
		CHECK(Count(Ev, CG::EEvent::Occasion) == 0 && Count(Ev, CG::EEvent::Visit) == 1, "a Saturday the life gives no occasion is a meeting as ever");
		Ev.clear();
		PlayMeeting(O, Knit, Day + 1, Wd + 1, Ev);
		CHECK(Count(Ev, CG::EEvent::Occasion, Knit) == 1 && OccOf(Ev).second == 0, "the knitters' scarves: an occasion, no contest");
		std::map<std::string, std::string> Saved;
		O.Save(Saved);
		CG::FModel L;
		L.Data = O.Data;
		L.LoadState(Saved);
		CHECK(L.S(Anglers).Occs == 3 && L.S(Anglers).Won == 1 && L.S(Anglers).OccDay == Day + 56 && L.S(Knit).Occs == 1, "the occasions and the win are saved");
		std::map<std::string, std::string> Twelve;
		Twelve["anglers"] = "3,4,26,1,32,1,25,26,3,1,26,26";
		L.LoadState(Twelve);
		CHECK(L.S(Anglers).Visits == 4 && L.S(Anglers).Occs == 0 && L.S(Anglers).OccDay == -1 && L.S(Anglers).Won == 0, "a save from before the occasions (twelve numbers) is read");
	}
	// saving
	{
		std::map<std::string, std::string> Saved, Again;
		M.Save(Saved);
		CG::FModel L;
		L.Data = M.Data;
		L.LoadState(Saved);
		L.Save(Again);
		CHECK(Saved == Again && L.S(Guitar).Visits == M.S(Guitar).Visits && L.Level(Knit) == CG::ELevel::Guest && L.S(Guitar).Deeds == 1 && L.In < 0 && Saved.size() == 4,
			"saved and read back the same (%zu keys)", Saved.size());
		Saved["nobody"] = "1,2,3";
		Saved["choir"] = "7";
		L.LoadState(Saved);
		CHECK(L.Level(Choir) == CG::ELevel::Invited && L.S(Choir).Visits == 0, "a short or unknown row is read without harm");
	}

	// ---------------------------------------------------------------------------------------------------- the real town
	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	LyudPeople::FManners Manners;
	if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		Manners.Bind(W);
		Manners.ApplyLikes(W);
	}
	std::printf("the town over %d days, the hero at every meeting:\n", NumDays);
	CHECK(W.Circles.size() == M.Data.Circles.size(), "the town's circles are the data's (%zu, %zu)", W.Circles.size(), M.Data.Circles.size());
	M.Reset();
	bool bBound = true;
	for (const FWorld::FCircle& Ci : W.Circles)
	{
		const int C = M.Data.Find(Ci.Id);
		bBound &= C >= 0 && M.Data.Circles[(size_t)C].Days == Ci.Days && std::fabs(M.Data.Circles[(size_t)C].Hour - Ci.Hour) < 0.01f && M.Data.Circles[(size_t)C].Place == Ci.PlaceId
			&& W.FindPlace(Ci.PlaceId) >= 0 && !W.Places[(size_t)W.FindPlace(Ci.PlaceId)].bShell;
		if (C >= 0)
		{
			M.Data.Bind(Ci.Id, Ci.Days, Ci.Hour, Ci.PlaceId);
		}
	}
	CHECK(bBound, "each has the town's days, hour and place, and the place is one where people are drawn (no shell)");
	FClock C = FClock::At(0, 4.f);
	C.Set(W);
	W.TempC = 14.f;
	W.Resettle();
	static const char* DayNames[] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
	struct FMeet { int Circle; int Day; int There; bool bJoined; bool bVisit; float Sec; };
	std::vector<FMeet> Meets;
	std::vector<CG::FEvent> All;
	int Reminders = 0, Eves = 0, Asked = 0;
	std::vector<int> BondAdds(W.People.size(), 0);
	const float Dt = 2.f;
	// he skips the knitters' second Tuesday; he leaves the guitar's first Friday after two rounds
	const int SkipCircle = Knit, SkipDay = 8, EarlyCircle = Guitar, EarlyDay = 4;
	int Cur = -1;           // the meeting he is at (an index into Meets)
	int RoundsNow = 0;
	// the circles' own gathering, the hero aside (sampled every half minute): the most members at once at the circle's place in
	// its window, a day; anybody at a circle's activity on a day it does not meet; FWorld::MeetNow against the model's window;
	// the choir on its chairs on the stage
	std::map<std::pair<int, int>, int> Gathered;        // (the town's circle, day) -> the most at once
	std::map<std::pair<int, int>, std::set<int>> Came;  // ... -> who came at all
	int OffDay = 0, MeetMismatch = 0, Meet4 = 0, ChoirSeen = 0, ChoirBad = 0, ChoirShared = 0;
	std::string ChoirFirstBad;
	const int ChoirPlace = W.FindPlace("P-HALL-CHOIR");
	for (double T = 0.0; T < NumDays * 86400.0; T += Dt)
	{
		C.Seconds += Dt;
		C.Set(W);
		W.TempC = 14.f;
		W.Step(Dt);
		W.Events.clear();
		const int Day = (int)std::floor(C.Seconds / 86400.0);
		if (std::fmod(C.Seconds, 30.0) < Dt)
		{
			for (int Ci = 0; Ci < (int)W.Circles.size(); Ci++)
			{
				const FWorld::FCircle& Cc = W.Circles[(size_t)Ci];
				const int Mc = M.Data.Find(Cc.Id);
				const bool bDay = ((Cc.Days >> W.Weekday) & 1) != 0;
				const bool bWindow = Mc >= 0 && M.WindowNow(Mc, W.Weekday, W.Hour);
				int AtIt = 0;
				std::map<int, int> OnSlot;
				for (const int Who : Cc.People)
				{
					const FPerson& P = W.People[(size_t)Who];
					const bool bThere = P.Activity == P.CircleAct && P.Place == P.CirclePlace && (P.State == EState::Doing || P.State == EState::Settling) && !W.InsideShell(P);
					AtIt += bThere ? 1 : 0;
					if (bThere && bWindow)
					{
						Came[{ Ci, Day }].insert(Who);
					}
					OffDay += !bDay && P.Activity == P.CircleAct && P.CircleAct >= 0 ? 1 : 0;
					if (P.CircleAct >= 0)
					{
						const int Mn = W.MeetNow(P, W.Activities[(size_t)P.CircleAct]);
						Meet4 += Mn == 4 ? 1 : 0;
						// (1..3: an outing, a date or a plan of theirs comes first)
						MeetMismatch += (Mn == 4) != bWindow && !(Mn >= 1 && Mn <= 3) ? 1 : 0;
					}
					// the choir: on the stage's chairs, seated, one to a chair
					if (Cc.Id == "choir" && P.Activity == P.CircleAct && (P.State == EState::Doing || P.State == EState::Settling))
					{
						ChoirSeen++;
						const bool bSlot = P.Slot >= 0 && P.Slot < (int)W.Slots.size();
						const bool bOk = P.Place == ChoirPlace && ChoirPlace >= 0 && W.Places[(size_t)ChoirPlace].Kind == "choir_stand" && bSlot
							&& W.Slots[(size_t)P.Slot].Kind == "choir_seat" && W.Slots[(size_t)P.Slot].Place == ChoirPlace && (P.State != EState::Doing || P.Pose == EPose::Sit);
						if (!bOk)
						{
							ChoirBad++;
							if (ChoirFirstBad.empty())
							{
								char Buf[200];
								std::snprintf(Buf, sizeof Buf, "%s at %s slot %s pose %d", P.Key.c_str(), P.Place >= 0 ? W.Places[(size_t)P.Place].Id.c_str() : "-",
									bSlot ? W.Slots[(size_t)P.Slot].Kind.c_str() : "-", (int)P.Pose);
								ChoirFirstBad = Buf;
							}
						}
						if (bSlot && ++OnSlot[P.Slot] > W.Slots[(size_t)P.Slot].Capacity)
						{
							ChoirShared++;
						}
					}
				}
				if (bWindow)
				{
					int& Most = Gathered[{ Ci, Day }];
					Most = std::max(Most, AtIt);
				}
			}
		}
		// Monday noon: a knitter met in town
		if (Day == 0 && W.Hour >= 12.f && M.S(Knit).InvitedDay < 0)
		{
			M.TownInvite(Knit, Day, W.Weekday, W.Hour, false, 4.f, All);
		}
		Ev.clear();
		M.Remind(Day, W.Weekday, W.Hour, Ev);
		Reminders += Count(Ev, CG::EEvent::Remind);
		for (const CG::FEvent& E : Ev)
		{
			Eves += E.What == CG::EEvent::Remind && E.N == 1 ? 1 : 0;
		}
		// what the game would see: he comes twenty minutes into a meeting and stands two metres from them
		CG::FSeen Seen;
		for (int Ci = 0; Ci < (int)W.Circles.size(); Ci++)
		{
			const FWorld::FCircle& Cc = W.Circles[(size_t)Ci];
			const int Mc = M.Data.Find(Cc.Id);
			if (!((Cc.Days >> W.Weekday) & 1) || W.Hour < Cc.Hour + 0.33f || W.Hour > Cc.Hour + 1.2f || (Mc == SkipCircle && Day == SkipDay))
			{
				continue;
			}
			int There = 0;
			for (const int Who : Cc.People)
			{
				const FPerson& P = W.People[(size_t)Who];
				There += P.Activity == P.CircleAct && P.Place == P.CirclePlace && (P.State == EState::Doing || P.State == EState::Settling) && !W.InsideShell(P) ? 1 : 0;
			}
			if (Cur < 0 || Meets[(size_t)Cur].Circle != Mc || Meets[(size_t)Cur].Day != Day)
			{
				bool bHad = false;
				for (const FMeet& Mt : Meets)
				{
					bHad |= Mt.Circle == Mc && Mt.Day == Day;
				}
				if (bHad)
				{
					continue;       // this meeting is done with
				}
				Meets.push_back({ Mc, Day, There, false, false, 0.f });
				Cur = (int)Meets.size() - 1;
				RoundsNow = 0;
			}
			Seen.Circle = Mc;
			Seen.There = There;
			Seen.NearestM = Mc == EarlyCircle && Day == EarlyDay && RoundsNow >= 2 ? 80.f : 2.f;
		}
		if (Seen.Circle < 0)
		{
			Cur = -1;
		}
		Ev.clear();
		M.Tick(Dt, Day, W.Weekday, Seen, Ev);
		if (M.Prompt(Day) && Seen.NearestM < 10.f)
		{
			RoundsNow += M.Prompt(Day) == 2 ? 1 : 0;
			M.Press(Day, W.Weekday, Ev);
		}
		if (Cur >= 0)
		{
			FMeet& Mt = Meets[(size_t)Cur];
			Mt.bJoined |= Count(Ev, CG::EEvent::Welcome) > 0;
			Mt.Sec += M.In >= 0 ? Dt : 0.f;
			if (Count(Ev, CG::EEvent::Visit))
			{
				Mt.bVisit = true;
				// the bond: every member there (ULyudCircles does the same through ULyudFriends)
				for (const int Who : W.Circles[(size_t)Seen.Circle >= 0 ? (size_t)Seen.Circle : 0].People)
				{
					const FPerson& P = W.People[(size_t)Who];
					BondAdds[(size_t)Who] += P.Activity == P.CircleAct && P.Place == P.CirclePlace ? 1 : 0;
				}
			}
		}
		for (const CG::FEvent& E : Ev)
		{
			Asked += E.What == CG::EEvent::Welcome && E.N == 2 ? 1 : 0;
			All.push_back(E);
		}
	}
	int On = 0, Joined = 0, Visits = 0;
	std::printf("meetings (members there when he came / joined / counted):");
	for (const FMeet& Mt : Meets)
	{
		std::printf(" %s %s %d%s%s;", M.Data.Circles[(size_t)Mt.Circle].Id.c_str(), DayNames[Mt.Day % 7], Mt.There, Mt.bJoined ? " j" : "", Mt.bVisit ? " v" : "");
		On += Mt.There >= R.MinThere ? 1 : 0;
		Joined += Mt.bJoined ? 1 : 0;
		Visits += Mt.bVisit ? 1 : 0;
	}
	std::printf("\n");
	const int Weeks = NumDays / 7;
	if (Weeks >= 1)
	{
		CHECK((int)Meets.size() >= 8 * Weeks - 1 && On * 10 >= (int)Meets.size() * 9, "twenty minutes in, nine meetings in ten have two or more members at them (%d of %zu)", On, Meets.size());
		CHECK(Joined == On && Visits == On, "he joins every meeting that is on, and each counts (%d joined, %d counted of %d)", Joined, Visits, On);
		for (int Ci = 0; Ci < (int)M.Data.Circles.size(); Ci++)
		{
			CHECK(Count(All, CG::EEvent::FirstVisit, Ci) == 1 && Count(All, CG::EEvent::Invited, Ci) == 1, "%s: invited once, the first visit's stamp once (%d visits, level %d)",
				M.Data.Circles[(size_t)Ci].Id.c_str(), M.S(Ci).Visits, (int)M.Level(Ci));
		}
		CHECK(Count(All, CG::EEvent::Left) == 0 && Count(All, CG::EEvent::Bye) == Visits - 1, "he stays to the goodbye every time but the evening he left early (%d of %d)",
			Count(All, CG::EEvent::Bye), Visits);
		int Bonded = 0;
		for (const int N : BondAdds)
		{
			Bonded += N > 0 ? 1 : 0;
		}
		CHECK(Bonded >= 30, "most of the circles' members met him at a meeting (%d of 44)", Bonded);
	}
	// the circles gather by themselves
	{
		std::printf("the circles' own meetings (the most members at once in its window / who came at all):");
		int Thin = 0, Meetings = 0;
		std::string ThinList;
		std::vector<int> PerCircle(W.Circles.size(), 0);
		for (const auto& KV : Gathered)
		{
			const FWorld::FCircle& Cc = W.Circles[(size_t)KV.first.first];
			const int Who = (int)Came[KV.first].size();
			std::printf(" %s %s %d/%d;", Cc.Id.c_str(), DayNames[KV.first.second % 7], KV.second, Who);
			// a full meeting: three at once (the choir: half its chairs)
			const int Need = Cc.Id == "choir" ? 5 : 3;
			Meetings++;
			PerCircle[(size_t)KV.first.first]++;
			if (KV.second < Need)
			{
				Thin++;
				ThinList += " " + Cc.Id + "/" + std::to_string(KV.first.second);
			}
		}
		std::printf("\n");
		bool bEvery = true;
		for (int Ci = 0; Ci < (int)W.Circles.size(); Ci++)
		{
			int Days = 0;
			for (int D = 0; D < 7; D++)
			{
				Days += (W.Circles[(size_t)Ci].Days >> D) & 1;
			}
			bEvery &= PerCircle[(size_t)Ci] >= Days * Weeks;
		}
		CHECK(bEvery && Meetings >= 8 * Weeks, "every circle met on each of its days (%d meetings)", Meetings);
		CHECK(Thin == 0, "each meeting gathered three or more members at once, the choir five or more (%d thin:%s)", Thin, ThinList.c_str());
		CHECK(OffDay == 0, "nobody at a circle's activity on a day it does not meet (%d)", OffDay);
		CHECK((Meet4 > 0 || Weeks == 0) && MeetMismatch == 0, "FWorld::MeetNow is 4 exactly in the model's window round the hour, for every member (%d samples of 4, %d off)", Meet4, MeetMismatch);
		CHECK((ChoirSeen > 0 || Weeks == 0) && ChoirBad == 0 && ChoirShared == 0, "the choir sits on its chairs on the stage (P-HALL-CHOIR, choir_stand, choir_seat), one to a chair (%d samples, %d off%s%s, %d shared)",
			ChoirSeen, ChoirBad, ChoirBad ? ": " : "", ChoirFirstBad.c_str(), ChoirShared);
	}
	if (Weeks >= 2)
	{
		CHECK(M.Level(Knit) == CG::ELevel::Regular && M.Level(Guitar) >= CG::ELevel::Regular && Count(All, CG::EEvent::Regular) == 2,
			"two weeks: a regular of the circles that meet twice a week (knitters %d visits with one skipped, guitar %d), a guest of the rest", M.S(Knit).Visits, M.S(Guitar).Visits);
		CHECK(Asked == 0, "one meeting skipped is not asked about (%d)", Asked);
		CHECK(Reminders >= 6 && Eves == 1, "reminders from the second week on, the anglers' the evening before (%d, %d)", Reminders, Eves);
	}

	// -------------------------------------------------------------------- the circles over the weeks: the weather
	// (docs/town_pursuits.md "The circles over the weeks"; FWorld::CirclesNow): the week after, in the weather given
	std::printf("the weather's places:\n");
	const auto CircleOf = [&W](const char* Id) { int I = -1; for (int K = 0; K < (int)W.Circles.size(); K++) { I = W.Circles[(size_t)K].Id == Id ? K : I; } return I; };
	// who of a circle is at its meeting now, and where
	const auto AtMeeting = [&W](int Ci, const char* PlaceId)
	{
		if (Ci < 0)
		{
			return 0;
		}
		const int Pl = W.FindPlace(PlaceId);
		int N = 0;
		for (const int Who : W.Circles[(size_t)Ci].People)
		{
			const FPerson& P = W.People[(size_t)Who];
			N += P.Place == Pl && P.Activity == P.CircleAct && (P.State == EState::Doing || P.State == EState::Settling) ? 1 : 0;
		}
		return N;
	};
	struct FSky { float Rain, Wind, TempC; };
	// the clock run on to Day at Hour in the weather Sky gives for the hour; the most of each circle at the place given
	const auto RunTo = [&](int ToDay, float ToHour, const std::function<FSky(int, float)>& Sky, int Ci, const char* PlaceId, int* Most)
	{
		const double To = (ToDay * 24.0 + ToHour) * 3600.0;
		if (To - C.Seconds > 8.0 * 3600.0)
		{
			// (a long way: the clock jumps to six hours before, as a load does, and the town is settled there)
			C.Seconds = To - 6.0 * 3600.0;
			C.Set(W);
			W.Resettle();
		}
		for (; C.Seconds < To; C.Seconds += Dt)
		{
			C.Set(W);
			const FSky S = Sky((int)std::floor(C.Seconds / 86400.0), W.Hour);
			W.Rain = S.Rain;
			W.bRain = S.Rain > 0.25f;
			W.Wind = S.Wind;
			W.TempC = S.TempC;
			W.Step(Dt);
			W.Events.clear();
			if (Most)
			{
				*Most = std::max(*Most, AtMeeting(Ci, PlaceId));
			}
		}
	};
	const int CAnglers = CircleOf("anglers"), CKnit = CircleOf("knitters"), CNat = CircleOf("naturalists"), CGuitar = CircleOf("guitar");
	const auto Mild = [](int, float) { return FSky{ 0.f, 5.f, 12.f }; };
	// a cold wet Friday (day 18): the knitters at the library's round table, the guitar on the stage of the Vaults
	RunTo(18, 9.f, Mild, -1, "", nullptr);
	int KnitIn = 0, KnitOut = 0, GuitarIn = 0, GuitarOut = 0;
	const auto ColdWet = [](int, float) { return FSky{ 0.8f, 6.f, 5.f }; };
	RunTo(18, 12.f, ColdWet, CKnit, "P-HALL-DANCE", &KnitIn);
	CHECK(KnitIn >= 2 && W.Circles[(size_t)CKnit].NowPlace == W.FindPlace("P-HALL-DANCE"), "cold rain on a Friday: the knitters sit in the hall of the Vaults, not by the pond (%d there)", KnitIn);
	RunTo(18, 21.f, ColdWet, CGuitar, "P-HALL-CHOIR", &GuitarIn);
	CHECK(GuitarIn >= 2, "... and the guitar plays on the stage of the Vaults, not at a wet fire (%d there)", GuitarIn);
	// a storm on Saturday (day 19): the anglers mend their tackle at the Vaults, the naturalists go to school
	int AnglersIn = 0, NatIn = 0;
	const auto Storm = [](int, float) { return FSky{ 2.f, 16.f, 9.f }; };
	RunTo(19, 8.f, Storm, CAnglers, "P-HALL-DANCE", &AnglersIn);
	CHECK(AnglersIn >= 2, "a storm on Saturday: the anglers mend their tackle in the hall of the Vaults (%d there)", AnglersIn);
	RunTo(19, 12.5f, Storm, CNat, "P-SCHOOL", &NatIn);
	CHECK(NatIn >= 2, "... and the naturalists move indoors, to the school (%d there)", NatIn);
	// a mild dry Friday (day 25): the fire on the beach; then rain at twenty to nine sends the meeting under way to the
	// Vaults, and it does not go back out when the rain stops
	RunTo(25, 20.f, Mild, -1, "", nullptr);
	RunTo(25, 20.6f, Mild, CGuitar, "S-BONFIRE", &GuitarOut);
	CHECK(GuitarOut >= 2 && W.Circles[(size_t)CGuitar].NowWhy == FWorld::ECircleWhy::Own, "a mild dry Friday: the guitar is at the fire (%d there)", GuitarOut);
	int GuitarMoved = 0;
	RunTo(25, 21.f, [](int, float H) { return H < 20.85f ? FSky{ 1.5f, 6.f, 10.f } : FSky{ 0.f, 5.f, 10.f }; }, CGuitar, "P-HALL-CHOIR", &GuitarMoved);
	CHECK(GuitarMoved >= 1 && W.Circles[(size_t)CGuitar].NowPlace == W.FindPlace("P-HALL-CHOIR"), "rain blowing up mid-meeting sends it to the Vaults, and it stays there when the rain stops (%d there)",
		GuitarMoved);
	(void)KnitOut;

	// ---------------------------------------------------------------- the circles over the weeks: the month's occasions
	// the end of November 2026 and the start of December, mild and dry, the festivals as the game's calendar has them
	// (the choir's concert on the evening of Loy Krathong, Tuesday the 24th; its long rehearsal before the Science day)
	std::printf("the month's occasions (September, November 2026):\n");
	LyudFest::FCalendar Cal;
	const bool bCal = Cal.Load(ReadFile(std::string(DataDir) + "/festivals.json"));
	CHECK(bCal, "festivals.json is read (%s)", bCal ? "ok" : Cal.LastError.c_str());
	const int Nov23 = 9457;     // Monday 23 November 2026 (DayIndex: days since Monday 1 January 2001)
	std::vector<int> FestDays;
	int FestFor = INT_MIN;
	// who of the town is at an activity at a place now
	const auto Doing = [&W](const char* ActId, const char* PlaceId)
	{
		const int A = W.FindActivity(ActId), Pl = W.FindPlace(PlaceId);
		int N = 0;
		for (const FPerson& P : W.People)
		{
			N += A >= 0 && P.Activity == A && P.Place == Pl && (P.State == EState::Doing || P.State == EState::Settling) ? 1 : 0;
		}
		return N;
	};
	// the clock on to the day and hour, mild and dry; the most at the occasion and in its crowd; the model told the day
	const auto RunOcc = [&](int ToDay, float ToHour, const char* Act, const char* PlaceId, const char* Crowd, const char* Crowd2, const char* CrowdPlace, int& Most, int& MostCrowd)
	{
		const double To = (ToDay * 24.0 + ToHour) * 3600.0;
		if (To - C.Seconds > 8.0 * 3600.0)
		{
			C.Seconds = To - 6.0 * 3600.0;
			C.Set(W);
			LyudPeople::CircleFestivalDays(Cal, W.DayIndex(), FestDays);
			W.SetFestivalDays(FestDays);
			FestFor = W.DayIndex();
			W.Resettle();
		}
		for (; C.Seconds < To; C.Seconds += Dt)
		{
			C.Set(W);
			if (FestFor != W.DayIndex())
			{
				FestFor = W.DayIndex();
				LyudPeople::CircleFestivalDays(Cal, W.DayIndex(), FestDays);
				W.SetFestivalDays(FestDays);
			}
			W.Rain = 0.f;
			W.bRain = false;
			W.Wind = 5.f;
			W.TempC = 12.f;
			W.Step(Dt);
			W.Events.clear();
			if (Act)
			{
				Most = std::max(Most, Doing(Act, PlaceId));
				MostCrowd = std::max(MostCrowd, (Crowd ? Doing(Crowd, CrowdPlace) : 0) + (Crowd2 ? Doing(Crowd2, CrowdPlace) : 0));
			}
		}
	};
	int Most = 0, Crowd = 0, Dummy = 0;
	const int CChoir = CircleOf("choir"), CPaint = CircleOf("painters");
	// the end of September first: the guitar's long evening (the last Saturday, 26th), the painters' show (Sunday 27th)
	const int Sep26 = 9399;
	RunOcc(Sep26, 18.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	RunOcc(Sep26, 22.3f, "circle_guitar_long", "S-BONFIRE", "circle_crowd_bonfire", nullptr, "S-BONFIRE", Most, Crowd);
	const int StillAt = Doing("circle_guitar_long", "S-BONFIRE");
	CHECK(Most >= 3 && Crowd >= 2 && StillAt >= 2, "the last Saturday of September: the guitar's long evening by the fire (%d) draws the young (%d); %d still there at 22:18",
		Most, Crowd, StillAt);
	Most = Crowd = 0;
	RunOcc(Sep26 + 1, 9.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	RunOcc(Sep26 + 1, 13.f, "circle_paint_show", "S-PROM-EVENING", "circle_crowd_show", nullptr, "S-PROM-EVENING", Most, Crowd);
	CHECK(Most >= 2 && Crowd >= 2 && W.Circles[(size_t)CPaint].NowWhy == FWorld::ECircleWhy::Occasion, "... and Sunday the painters' show on the promenade (%d) and the people who stop by it (%d)",
		Most, Crowd);
	Most = Crowd = 0;
	RunOcc(Nov23 + 1, 15.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	CHECK(W.Circles[(size_t)CChoir].OccDay == Nov23 + 1 && W.Circles[(size_t)CChoir].bNow && W.Circles[(size_t)CChoir].NowHour == 18.f,
		"the choir's concert is on the month's last festival evening (Loy Krathong, Tuesday 24th, 18:00; day %d)", W.Circles[(size_t)CChoir].OccDay - Nov23 + 23);
	RunOcc(Nov23 + 1, 19.6f, "circle_choir_concert", "P-HALL-CHOIR", "circle_crowd_concert", "circle_crowd_concert_stand", "P-HALL-DANCE", Most, Crowd);
	CHECK(Most >= 6 && Crowd >= 8, "... the choir sings on the stage of the Vaults (%d) to an audience in the hall (%d at most)", Most, Crowd);
	Most = Crowd = 0;
	RunOcc(Nov23 + 4, 13.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	RunOcc(Nov23 + 4, 15.5f, "circle_knit_scarves", "S-PLAYGROUND", "circle_crowd_scarves", nullptr, "S-PLAYGROUND", Most, Crowd);
	CHECK(Most >= 3 && Crowd >= 2, "the last Friday at two: the knitters give out scarves at the playground (%d) to the little ones after school (%d)", Most, Crowd);
	Most = Crowd = 0;
	RunOcc(Nov23 + 5, 4.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	RunOcc(Nov23 + 5, 9.5f, "circle_anglers_contest", "S-PIER-HEAD", "circle_crowd_contest", nullptr, "S-PIER-HEAD", Most, Crowd);
	CHECK(Most >= 3 && Crowd >= 3, "the last Saturday: the anglers' contest on the pier (%d) with a crowd (%d)", Most, Crowd);
	Most = Crowd = 0;
	RunOcc(Nov23 + 5, 13.f, "circle_naturalists_trip", "S-BEACH-STONES", nullptr, nullptr, "", Most, Crowd);
	CHECK(Most >= 3, "... the naturalists' outing to the stony shore (%d)", Most);
	RunOcc(Nov23 + 5, 18.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	CHECK(W.Circles[(size_t)CGuitar].NowWhy == FWorld::ECircleWhy::Own && W.Circles[(size_t)CGuitar].OccDay == INT_MIN,
		"... but no long evening by the fire in November (in the warm months only)");
	RunOcc(Nov23 + 6, 9.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	CHECK(W.Circles[(size_t)CPaint].NowWhy == FWorld::ECircleWhy::Own, "nor a painters' show on the last Sunday of November");
	// the choir before the Science day (Saturday 5 December): Thursday the 3rd rehearses forty minutes longer
	RunOcc(Nov23 + 10, 16.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	const float More = W.Circles[(size_t)CChoir].NowMore;
	int Late = 0;
	RunOcc(Nov23 + 10, 20.9f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
	Late = Doing("circle_choir", "P-HALL-CHOIR");
	CHECK(More == 40.f && Late >= 3 && W.Circles[(size_t)CChoir].NowWhy == FWorld::ECircleWhy::Own, "with a festival two days off the choir rehearses longer (%.0f min more; %d still singing at 20:54)", More, Late);
	// the hero at the contest: one of their own, four fish landed while he is with them: the prize
	{
		M.Reset();
		const int Ang = M.Data.Find("anglers");
		M.S(Ang).InvitedDay = 1;
		M.S(Ang).Visits = 6;
		M.S(Ang).LastDay = Nov23 - 30;
		std::vector<CG::FEvent> Got;
		C.Seconds = ((Nov23 + 33) * 24.0 + 3.0) * 3600.0;     // Saturday 26 December: the last of the month
		C.Set(W);
		LyudPeople::CircleFestivalDays(Cal, W.DayIndex(), FestDays);
		W.SetFestivalDays(FestDays);
		W.Resettle();
		int Fish = 4;
		for (; C.Seconds < ((Nov23 + 33) * 24.0 + 9.5) * 3600.0; C.Seconds += Dt)
		{
			C.Set(W);
			W.TempC = 12.f;
			W.Step(Dt);
			W.Events.clear();
			const int Day = (int)std::floor(C.Seconds / 86400.0);
			const FWorld::FCircle& Ci = W.Circles[(size_t)CAnglers];
			M.SetToday(Ang, Day, Ci.bNow, Ci.NowHour, Ci.NowWhy == FWorld::ECircleWhy::Occasion);
			CG::FSeen Seen;
			if (W.Hour > Ci.NowHour + 0.33f)
			{
				Seen.Circle = Ang;
				Seen.There = AtMeeting(CAnglers, "S-PIER-HEAD");
				Seen.NearestM = 2.f;
			}
			Ev.clear();
			M.Tick(Dt, Day, W.Weekday, Seen, Ev);
			if (M.Prompt(Day) && Seen.NearestM < 10.f)
			{
				const bool bRound = M.Prompt(Day) == 2;
				M.Press(Day, W.Weekday, Ev);
				for (int F = 0; F < 2 && bRound && Fish > 0; F++, Fish--)
				{
					M.OnGameEvent("fish_caught", "fish_perch", Day, Ev);
				}
			}
			Got.insert(Got.end(), Ev.begin(), Ev.end());
		}
		int Won = -1;
		for (const CG::FEvent& E : Got)
		{
			Won = E.What == CG::EEvent::Occasion ? E.Arg : Won;
		}
		CHECK(M.OccToday(Ang, (Nov23 + 33)) && Won == 1 && M.S(Ang).Won == 1, "the hero, one of the anglers, lands four at their contest in the town and wins it (outcome %d)", Won);
	}

	// ---------------------------------------------------------------- who comes and who stays away (docs/town_pursuits.md
	// "Absent members"): the roster from the date alone, over the game's first year
	std::printf("absent members (from %d, the eve of the game's first day):\n", FWorld::CircleEpoch);
	{
		const int NC = (int)W.Circles.size();
		// the roster of circle K on day D as if it met that day (the test's own look: today's meeting is CirclesNow's)
		const auto RosterOn = [&W](int K, int D)
		{
			FWorld::FCircle& Ci = W.Circles[(size_t)K];
			const bool bWas = Ci.bNow;
			Ci.bNow = ((Ci.Days >> (D % 7)) & 1) != 0;
			Ci.RosterDay = INT_MIN;
			W.CircleRoster(K, D);
			Ci.bNow = bWas;
			Ci.RosterDay = INT_MIN;     // (CirclesNow works it out again for the clock's own day)
		};
		bool bFirst = true;
		size_t Sizes = 0;
		for (int K = 0; K < NC; K++)
		{
			RosterOn(K, FWorld::CircleEpoch - 1);
			const FWorld::FCircle& Ci = W.Circles[(size_t)K];
			bFirst &= Ci.People == Ci.Founders && Ci.Missing < 0 && std::find(Ci.Away.begin(), Ci.Away.end(), 1) == Ci.Away.end();
			Sizes += Ci.People.size();
		}
		CHECK(bFirst, "before the game's first day every member comes and nobody has left (%zu members)", Sizes);
		bool bReserves = true;
		for (const FWorld::FCircle& Ci : W.Circles)
		{
			bReserves &= Ci.Pool.size() == Ci.Reserves.size() && !Ci.Pool.empty();
		}
		CHECK(bReserves, "every circle has its line of reserves, people of the town in no circle (circles.json \"reserves\")");
		// the same day twice, another between: the same people, the same misses
		const int Probe = FWorld::CircleEpoch + 200;
		RosterOn(CKnit, Probe);
		const std::vector<int> People1 = W.Circles[(size_t)CKnit].People, Streak1 = W.Circles[(size_t)CKnit].Streak;
		RosterOn(CKnit, Probe + 90);
		RosterOn(CKnit, Probe);
		CHECK(People1 == W.Circles[(size_t)CKnit].People && Streak1 == W.Circles[(size_t)CKnit].Streak, "the roster is the date's alone: the same day worked out twice is the same");
		// a year of meetings: who is asked after, who drops out, who comes in
		int AskedDays = 0, Dropped = 0, MaxRun = 0, Strangers = 0, Twice = 0, Grown = 0;
		int MissDay = INT_MIN, MissC = -1, NewDay = INT_MIN, NewC = -1;
		const int Start = Nov23 + 34;      // (after the clock: the runs below go on from here)
		for (int D = FWorld::CircleEpoch; D < FWorld::CircleEpoch + 365; D++)
		{
			std::vector<int> Seen;
			for (int K = 0; K < NC; K++)
			{
				const FWorld::FCircle& Ci = W.Circles[(size_t)K];
				if (((Ci.Days >> (D % 7)) & 1) == 0)
				{
					continue;
				}
				RosterOn(K, D);
				AskedDays += Ci.Missing >= 0 ? 1 : 0;
				Grown += Ci.People.size() != Ci.Founders.size() ? 1 : 0;
				for (size_t I = 0; I < Ci.People.size(); I++)
				{
					const int Who = Ci.People[I];
					MaxRun = std::max(MaxRun, Ci.Streak[I] - (int)Ci.Away[I]);
					const bool bKnown = std::find(Ci.Founders.begin(), Ci.Founders.end(), Who) != Ci.Founders.end() ||
						std::find(Ci.Pool.begin(), Ci.Pool.end(), Who) != Ci.Pool.end();
					Strangers += bKnown ? 0 : 1;
					Twice += std::find(Seen.begin(), Seen.end(), Who) != Seen.end() ? 1 : 0;
					Seen.push_back(Who);
				}
				// a day for the runs below: one of the knitters or the guitar asked after (two or three in a row, still
				// a member), a newcomer at a meeting he comes to
				const bool bLate = D >= Start + 1 && D < Start + 120 && (K == CKnit || K == CGuitar || K == CChoir);
				if (bLate && MissDay == INT_MIN && Ci.Missing >= 0)
				{
					MissDay = D;
					MissC = K;
				}
				if (bLate && NewDay == INT_MIN && Ci.Newcomer >= 0 && D != MissDay)
				{
					for (size_t I = 0; I < Ci.People.size(); I++)
					{
						if (Ci.People[I] == Ci.Newcomer && !Ci.Away[I])
						{
							NewDay = D;
							NewC = K;
						}
					}
				}
			}
		}
		for (int K = 0; K < NC; K++)
		{
			RosterOn(K, FWorld::CircleEpoch + 365);
			Dropped += W.Circles[(size_t)K].Dropped;
		}
		CHECK(AskedDays >= 10, "over the year a member is missed at many a meeting, two or more running (%d meetings)", AskedDays);
		CHECK(Dropped >= 3 && Dropped <= (int)Sizes, "some drop out over the year after %d missed in a row (%d of %zu)", FWorld::CircleDropAfter, Dropped, Sizes);
		CHECK(MaxRun < FWorld::CircleDropAfter && Strangers == 0 && Twice == 0 && Grown == 0,
			"... and are replaced by a reserve: nobody keeps a place after %d missed, only members and reserves, nobody in two circles, no circle grows (%d, %d, %d, %d)",
			FWorld::CircleDropAfter, MaxRun, Strangers, Twice, Grown);
		// in the town: the day one of them is asked after, they stay home and the others meet
		CHECK(MissDay != INT_MIN && NewDay != INT_MIN, "a day with one missed and a day with a newcomer within the four months after (days %d, %d)", MissDay - Start, NewDay - Start);
		if (MissDay != INT_MIN)
		{
			const FWorld::FCircle& Ci = W.Circles[(size_t)MissC];
			RunOcc(MissDay, 1.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			const float H = Ci.NowHour;
			RunOcc(MissDay, H - 2.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			RunOcc(MissDay, H + 0.6f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			const int Gone = Ci.Missing;
			int There = 0, Asking = 0;
			for (const int Who : Ci.People)
			{
				const bool bAt = W.AtCircleMeeting(Who) == MissC;
				There += bAt ? 1 : 0;
				Asking += bAt && Who != Gone ? 1 : 0;
			}
			const FPerson* G = Gone >= 0 ? &W.People[(size_t)Gone] : nullptr;
			CHECK(G && G->CircleDays == 0 && W.AtCircleMeeting(Gone) < 0 && G->CircleMissed >= 2 && There >= 2 && Asking >= 1,
				"%s: %s stays away (%d in a row) while %d meet, who ask after them (today = circle_missing)", Ci.Id.c_str(), G ? G->Key.c_str() : "nobody",
				G ? G->CircleMissed : 0, There);
		}
		if (NewDay != INT_MIN)
		{
			const FWorld::FCircle& Ci = W.Circles[(size_t)NewC];
			RunOcc(NewDay, 1.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			const float H = Ci.NowHour;
			RunOcc(NewDay, H - 2.f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			RunOcc(NewDay, H + 0.6f, nullptr, "", nullptr, nullptr, "", Dummy, Dummy);
			const int New = Ci.Newcomer;
			CHECK(New >= 0 && W.People[(size_t)New].Circle == NewC && W.AtCircleMeeting(New) == NewC, "%s: the newcomer %s comes to the meeting (one of them now)", Ci.Id.c_str(),
				New >= 0 ? W.People[(size_t)New].Key.c_str() : "nobody");
		}
	}
	return Failures > Fails0 ? 1 : 0;
}

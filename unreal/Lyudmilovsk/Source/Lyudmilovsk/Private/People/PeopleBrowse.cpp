// Visitors browse in a public building's room (docs/town_rooms.md "Visitors browse"; a part of LyudPeople::FWorld, plain C++).
//
// A shopper used to stand at one spot of the department store for the whole twenty minutes, a library's visitor at one
// shelf. Now whoever stands at a plain visit spot of a walked room (not a seat, not a spot of a counter's line, not the
// back room) moves on to another free one every few minutes, along the room's ways, a few times a visit: to a spot near
// by they have not stood at yet, so they wander along the shelves and not across the building.
//
// They stay where they are while they are with somebody (talking, a date, a plan, a household's outing, a group's
// programme), while the hero has stopped them for a word, and in the last minute of the visit. A spot of a counter's
// line is never left and never taken: the line is StepQueues' business.
//
// Nothing is saved: a new stretch of the visit (FPerson::StateStart) begins standing, the first move a few minutes on.
#include "PeopleSim.h"

namespace LyudPeople
{
	namespace
	{
		constexpr double BrowseMin = 90.0;      // s between two moves at the default pace: 1.5 ...
		constexpr double BrowseMax = 300.0;     // ... to 5 minutes
		constexpr double LastMinute = 60.0;     // s before the visit's end nobody sets off (nor is still on the way)
		constexpr double TryAgain = 20.0;       // s till the next look when now is no time (talking, every spot taken)
		constexpr float FarWay = 50.f;          // m along the ways (a tree: the next shelf can be 40 m round): no spot further, none on another floor
		constexpr float SeenFar = 1000.f;       // m a spot they have stood at already counts further away
		constexpr float AtSpot = 0.3f;          // m: standing on their spot (not a step away, by somebody they talked to)
		constexpr float NoSeat = 0.05f;         // m: a slot higher than this is a seat
		constexpr double Never = 1e18;

		bool SamePoint(const V3& A, const V3& B)
		{
			return (A - B).Len() < 0.02f;
		}

		/** The way from one slot of a room to another along its tree of ways, m: back to where the two ways in part, then
		 *  on (what FWorld::Route walks). */
		float WayBetween(const FSlot& From, const FSlot& To)
		{
			size_t Common = 0;
			while (Common < From.Inside.size() && Common < To.Inside.size() && SamePoint(From.Inside[Common], To.Inside[Common]))
			{
				Common++;
			}
			if (Common == 0)
			{
				return 1e9f;        // not of one tree
			}
			float Len = 0.f;
			for (size_t I = Common; I < From.Inside.size(); I++)
			{
				Len += (From.Inside[I] - From.Inside[I - 1]).Len();
			}
			for (size_t I = Common; I < To.Inside.size(); I++)
			{
				Len += (To.Inside[I] - To.Inside[I - 1]).Len();
			}
			return Len;
		}

		/** A spot to browse at: a plain standing visit spot in sight, not of a counter's line. */
		bool BrowseSpot(const FSlot& Sl)
		{
			return !Sl.bBack && !Sl.bPost && !Sl.bChore && Sl.Queue < 0 && !Sl.bHeld && Sl.Height <= NoSeat && Sl.Owner == -1
				&& Sl.Capacity == 1 && Sl.Inside.size() >= 2 && Sl.Kind == "visit";
		}
	}

	bool FWorld::Browsing(const FPerson& P) const
	{
		return P.BrowseLeg == 1 && P.State == EState::Doing && P.BrowseFor == P.StateStart && !P.Path.empty();
	}

	void FWorld::BrowseWait(FPerson& P)
	{
		// each their own pace (some drift from shelf to shelf, some stand long at one), and no two stops the same
		uint32_t H = (uint32_t)(P.Id * 2654435761u) ^ 0x3c6ef372u;
		H |= 1u;
		const int Most = 2 + (int)(Rand(H) * 3.f);      // two to four moves a visit
		if ((int)P.BrowseN >= Most)
		{
			P.BrowseAt = Never;
			return;
		}
		const double Own = 110.0 + 130.0 * Rand(H);
		const double Wait = std::min(BrowseMax, std::max(BrowseMin, Own * (0.82 + 0.4 * Rand(P.BrowseRng))));
		P.BrowseAt = Time + Wait / std::max(0.05f, Opt.Browse);
	}

	bool FWorld::BrowseArrive(FPerson& P)
	{
		if (P.BrowseLeg != 1 || P.Slot < 0 || P.BrowseFor != P.StateStart)
		{
			return false;
		}
		// at the next spot: as they stood at the last one, turned to the shelf
		const FActivity& A = Activities[(size_t)P.Activity];
		P.BrowseLeg = 0;
		P.Pose = A.Pose;
		P.Yaw = YawAt(P, P.Slot, A.Pose);
		BrowseWait(P);
		return true;
	}

	void FWorld::Browse(FPerson& P)
	{
		if (P.BrowseFor != P.StateStart)
		{
			// a new stretch of the visit: standing, nowhere been yet, the first move a few minutes on. What they do never
			// browses (seated, a walk of its own, the staff's work, a gathering): not asked again this visit
			const FActivity& A = Activities[(size_t)P.Activity];
			P.BrowseFor = P.StateStart;
			P.BrowseLeg = 0;
			P.BrowseN = 0;
			// its own dice (the world's seed, who they are, this visit): the browsing draws nothing from FPerson::Rng, so
			// it does not shift what they choose to do afterwards
			P.BrowseRng = (Opt.Seed ^ (uint32_t)(P.Id * 2654435761u) ^ ((uint32_t)(int64_t)P.StateStart * 40503u) ^ 0x7f4a7c15u) | 1u;
			for (int& S : P.BrowseSeen)
			{
				S = -1;
			}
			if (A.bStaff || A.bWander || A.bGather || A.bVisit || A.bAway || A.Pose != EPose::Stand)
			{
				P.BrowseAt = Never;
			}
			else
			{
				BrowseWait(P);
			}
			return;
		}
		if (P.BrowseLeg == 1)
		{
			// (the way ended without BrowseArrive: somebody began to talk to them as they came) there now
			P.BrowseLeg = 0;
			BrowseWait(P);
			return;
		}
		if (Time < P.BrowseAt)
		{
			return;
		}
		const FActivity& A = Activities[(size_t)P.Activity];
		const FSlot& Here = Slots[(size_t)P.Slot];
		const FPlace& Pl = Places[(size_t)Here.Place];
		if (!BrowseSpot(Here))
		{
			P.BrowseAt = Never;     // a seat, the back room, a counter's line (theirs till they are served): no browsing from it
			return;
		}
		if (P.Until - Time < LastMinute + 10.0)
		{
			P.BrowseAt = Never;     // the visit is nearly over
			return;
		}
		// with somebody (a word with a neighbour, a date, a plan, the household's outing, a group's programme), stopped
		// by the hero, or a step off their spot after a talk: not now
		if (P.Partner >= 0 || P.MeetWith >= 0 || P.HomeWith >= 0 || P.Program >= 0 || P.HoldFor > 0.f || P.bExternal || P.Pose != A.Pose
			|| MeetNow(P, A) != 0 || (P.Pos - Here.Pos).Len() > AtSpot)
		{
			P.BrowseAt = Time + TryAgain + TryAgain * Rand(P.BrowseRng);
			return;
		}
		// a free spot of the room near by along its ways, one they have not stood at this visit first; a little chance
		// in it, so two people side by side do not go the same round
		const float Go = std::max(0.3f, ActPace(P, A));
		const float Within = std::min(FarWay, (float)(P.Until - Time - LastMinute) * Go);
		int Pick = -1;
		float Best = 1e30f;
		for (const int S : Pl.Slots)
		{
			const FSlot& Sl = Slots[(size_t)S];
			if (S == P.Slot || !Sl.Users.empty() || !BrowseSpot(Sl) || !SlotFits(P, A, S))
			{
				continue;
			}
			const float Len = WayBetween(Here, Sl);
			if (Len > Within)
			{
				continue;
			}
			bool bSeen = false;
			for (const int Old : P.BrowseSeen)
			{
				bSeen = bSeen || Old == S;
			}
			const float Score = Len + (bSeen ? SeenFar : 0.f) + 4.f * Rand(P.BrowseRng);
			if (Score < Best)
			{
				Best = Score;
				Pick = S;
			}
		}
		if (Pick < 0)
		{
			P.BrowseAt = Time + 2.0 * TryAgain + TryAgain * Rand(P.BrowseRng);     // every spot near taken: they stand on
			return;
		}
		const int Was = P.Slot;
		P.BrowseSeen[P.BrowseN % (sizeof P.BrowseSeen / sizeof P.BrowseSeen[0])] = Was;
		P.BrowseN++;
		Reserve(P, Pick);
		P.Slot = Pick;
		P.Path.clear();
		if (!Route(P, P.Pos, Was, Pick, P.Path) || P.Path.empty())
		{
			P.Path.clear();
			FPerson::FWay W;
			W.P = Slots[(size_t)Pick].Approach;
			W.Kind = 1;
			P.Path.push_back(W);
		}
		EndAtStand(P, Pick, P.Path);
		P.PathI = 0;
		P.Pose = EPose::Walk;
		P.BrowseLeg = 1;
	}
}

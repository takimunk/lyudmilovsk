// The staff's shift in a public building's room (docs/town_rooms.md "Chores"; a part of LyudPeople::FWorld, plain C++).
//
// A room made by tools/town/town_rooms.py has, beside the staff's posts behind the counters, chore slots: the stacks a
// librarian puts the returned books back on, the cafe's tables to wipe, the shop window to dress, the kettle in the office.
// Whoever is at work there (Doing a staff activity, standing still) leaves the post for one of them every few minutes,
// stays a minute or two and comes back. Somebody waiting at a counter with nobody behind it (the hero standing still by it,
// the front of a line) calls the nearest of them over at once: to the free post by that counter.
//
// Nothing is saved: a new stretch of the work (FPerson::StateStart) begins at the post.
#include "PeopleSim.h"

namespace LyudPeople
{
	namespace
	{
		constexpr float CounterNear = 3.f;      // m: a post this near a waiting customer serves them
		constexpr float SameFloor = 1.2f;       // m of height
		constexpr double LookEvery = 4.0;       // s between two looks for somebody waiting
		constexpr float SitDown = 2.4f;         // s (the SitDown clip, as PeopleSim's)

		/** Whether a chore slot's roles ("librarian,cleaner"; "" anybody) name this role. */
		bool ForRole(const std::string& Tag, const std::string& Role)
		{
			if (Tag.empty())
			{
				return true;
			}
			size_t At = 0;
			while (At <= Tag.size())
			{
				const size_t End = std::min(Tag.find(',', At), Tag.size());
				if (Tag.compare(At, End - At, Role) == 0)
				{
					return true;
				}
				At = End + 1;
			}
			return false;
		}

		bool Near(const V3& A, const V3& B, float M)
		{
			return (A - B).Len2D() < M && std::fabs(A.Z - B.Z) < SameFloor;
		}

		/** How long a chore takes, s: a look out of the window and the tea are longer than a wiped table. */
		void ChoreSeconds(const std::string& What, float& Min, float& Max)
		{
			if (What == "tea" || What == "window" || What == "watch")
			{
				Min = 150.f;
				Max = 330.f;
			}
			else if (What == "wipe" || What == "notice" || What == "call")
			{
				Min = 30.f;
				Max = 75.f;
			}
			else
			{
				Min = 50.f;
				Max = 150.f;
			}
		}
	}

	const std::string& FWorld::ChoreOf(const FPerson& P) const
	{
		static const std::string None;
		if (P.Chore != 2 || P.Slot < 0 || P.State != EState::Doing || P.ChoreFor != P.StateStart || !Slots[(size_t)P.Slot].bChore)
		{
			return None;
		}
		return Slots[(size_t)P.Slot].Chore;
	}

	const std::string& FWorld::RoleNow(const FPerson& P) const
	{
		static const std::string None;
		const FDuty* D = P.Activity >= 0 ? DutyFor(P, Activities[(size_t)P.Activity]) : nullptr;
		return D ? D->Role : None;
	}

	int FWorld::WantedPost(const FPerson& P) const
	{
		if (P.Slot < 0 || P.Activity < 0)
		{
			return -1;
		}
		const FDuty* D = DutyFor(P, Activities[(size_t)P.Activity]);
		const int PlI = Slots[(size_t)P.Slot].Place;
		const FPlace& Pl = Places[(size_t)PlI];
		if (!D)
		{
			return -1;
		}
		int Best = -1;
		float BestD = 1e30f;
		// whoever waits at C: the free post of this person's role nearest to them, unless somebody of the staff stands
		// (or is coming) behind that counter already
		auto Waits = [&](const V3& C)
		{
			for (const FPerson& Q : People)
			{
				if (Q.Id != P.Id && Q.Place == PlI && Q.Slot >= 0 && Q.Activity >= 0 && Activities[(size_t)Q.Activity].bStaff
					&& (Q.State == EState::Doing || Q.State == EState::Settling))
				{
					const FSlot& Qs = Slots[(size_t)Q.Slot];
					if (Qs.bPost && !Qs.bBack && Near(Qs.Pos, C, CounterNear))
					{
						return;
					}
				}
			}
			for (const int S : Pl.Slots)
			{
				const FSlot& Sl = Slots[(size_t)S];
				if (!Sl.bPost || Sl.bBack || !(Sl.Tag.empty() || Sl.Tag == D->Role) || !Near(Sl.Pos, C, CounterNear))
				{
					continue;
				}
				if (S != P.Slot && !Sl.Free(P.Id))
				{
					continue;
				}
				const float Dist = (Sl.Pos - C).Len2D();
				if (Dist < BestD)
				{
					BestD = Dist;
					Best = S;
				}
			}
		};
		if (bHeroAt)
		{
			Waits(HeroAt);
		}
		for (const int S : Pl.Slots)
		{
			const FSlot& Sl = Slots[(size_t)S];
			if (Sl.QueueN != 0 || Sl.Users.empty())
			{
				continue;
			}
			const FPerson& Q = People[(size_t)Sl.Users[0]];
			if (Q.Slot == S && Q.State == EState::Doing)
			{
				Waits(Sl.Pos);
			}
		}
		return Best;
	}

	bool FWorld::ShiftArrive(FPerson& P)
	{
		if (P.Chore == 0 || P.Slot < 0 || P.ChoreFor != P.StateStart)
		{
			return false;
		}
		const FActivity& A = Activities[(size_t)P.Activity];
		const FSlot& Sl = Slots[(size_t)P.Slot];
		if (P.Chore == 1 && Sl.bChore)
		{
			// at the chore: standing at it, turned to it
			float Min = 50.f, Max = 150.f;
			ChoreSeconds(Sl.Chore, Min, Max);
			P.Chore = 2;
			P.Pose = EPose::Stand;
			P.Yaw = Sl.Yaw;
			P.ChoreAt = Time + Min + (Max - Min) * Rand(P.Rng);
			P.ChoreLook = Time + LookEvery;
			return true;
		}
		// back at a post: as they stood (or sat) there before
		P.Chore = 0;
		P.Pose = A.Pose;
		P.Yaw = YawAt(P, P.Slot, A.Pose);
		if (IsSeated(A.Pose) && Sl.Height > 0.f)
		{
			P.Pos = SpotOf(P, P.Slot);
			P.State = EState::Settling;
			P.Transit = SitDown;
		}
		else if (IsSeated(A.Pose))
		{
			P.Pose = EPose::Stand;      // nothing to sit on at this post
		}
		// the next chore: 4 to 12 minutes on, sooner or later by who they are
		uint32_t H = (uint32_t)(P.Id * 2654435761u) ^ 0x51ed270bu;
		H |= 1u;
		const float Own = 0.7f + 0.7f * Rand(H);
		P.ChoreAt = Time + (240.0 + 480.0 * Rand(P.Rng)) * Own / std::max(0.05f, Opt.Chores);
		P.ChoreLook = Time + LookEvery;
		return true;
	}

	void FWorld::Shift(FPerson& P)
	{
		const FActivity& A = Activities[(size_t)P.Activity];
		const int PlI = Slots[(size_t)P.Slot].Place;
		const FPlace& Pl = Places[(size_t)PlI];
		if (P.ChoreFor != P.StateStart)
		{
			// a new stretch of the work: at the post, the first chore a few minutes on
			P.ChoreFor = P.StateStart;
			P.Chore = 0;
			P.Post = -1;
			P.ChoreAt = Time + (90.0 + 420.0 * Rand(P.Rng)) / std::max(0.05f, Opt.Chores);
			P.ChoreLook = Time + LookEvery;
			return;
		}
		if (P.Chore == 1 || P.Chore == 3)
		{
			// (the way ended without ShiftArrive: a way of no points) there now
			ShiftArrive(P);
			return;
		}
		auto Go = [&](int To, uint8_t As)
		{
			const int Was = P.Slot;
			const FSlot& From = Slots[(size_t)Was];
			if (IsSeated(P.Pose))
			{
				P.Pos = From.Approach;      // up from the chair
			}
			Reserve(P, To);
			P.Slot = To;
			P.Path.clear();
			if (!Route(P, P.Pos, Was, To, P.Path) || P.Path.empty())
			{
				P.Path.clear();
				FPerson::FWay W;
				W.P = Slots[(size_t)To].Approach;
				W.Kind = 1;
				P.Path.push_back(W);
			}
			EndAtStand(P, To, P.Path);
			P.PathI = 0;
			P.Pose = EPose::Walk;
			P.Chore = As;
		};
		const bool bLook = Time >= P.ChoreLook;
		if (bLook)
		{
			P.ChoreLook = Time + LookEvery;
		}
		if (P.Chore == 2)
		{
			// at a chore: done, or called to a counter somebody waits at
			const int Wanted = bLook ? WantedPost(P) : -1;
			if (Wanted < 0 && Time < P.ChoreAt)
			{
				return;
			}
			int To = Wanted;
			if (To < 0)
			{
				// back to the post they left, else a free one of their role (one in sight first)
				const FDuty* D = DutyFor(P, A);
				if (P.Post >= 0 && Slots[(size_t)P.Post].Place == PlI && Slots[(size_t)P.Post].Free(P.Id))
				{
					To = P.Post;
				}
				float BestD = 1e30f;
				for (const int S : Pl.Slots)
				{
					const FSlot& Sl = Slots[(size_t)S];
					if (To == P.Post && To >= 0)
					{
						break;
					}
					if (!Sl.bPost || !Sl.Free(P.Id) || !(Sl.Tag.empty() || !D || Sl.Tag == D->Role))
					{
						continue;
					}
					const float Dist = (Sl.Pos - P.Pos).Len2D() + (Sl.bBack ? 500.f : 0.f);
					if (Dist < BestD)
					{
						BestD = Dist;
						To = S;
					}
				}
			}
			if (To < 0)
			{
				P.ChoreAt = Time + 30.0;    // every post taken: a little longer at it
				return;
			}
			P.LastChore = P.Slot;
			Go(To, 3);
			return;
		}
		// at the post
		const FSlot& Here = Slots[(size_t)P.Slot];
		if (bLook)
		{
			// somebody waits at a counter nobody is behind, and nobody waits at this one: over to them
			const int Wanted = WantedPost(P);
			if (Wanted >= 0 && Wanted != P.Slot)
			{
				bool bBusy = !Here.bBack && bHeroAt && Near(HeroAt, Here.Pos, CounterNear);
				for (const int S : Pl.Slots)
				{
					const FSlot& Sl = Slots[(size_t)S];
					bBusy = bBusy || (!Here.bBack && Sl.QueueN == 0 && !Sl.Users.empty() && Near(Sl.Pos, Here.Pos, CounterNear));
				}
				if (!bBusy)
				{
					P.Post = P.Slot;
					Go(Wanted, 3);
					return;
				}
			}
			if (Wanted == P.Slot)
			{
				P.ChoreAt = std::max(P.ChoreAt, Time + 45.0);    // serving: no chore just now
			}
		}
		if (Time < P.ChoreAt)
		{
			return;
		}
		if (P.Until - Time < 200.0)
		{
			P.ChoreAt = Time + 1e9;     // the stretch is nearly over
			return;
		}
		// somebody at this counter: they are served first
		if (!Here.bBack)
		{
			bool bServing = bHeroAt && Near(HeroAt, Here.Pos, CounterNear);
			for (const int S : Pl.Slots)
			{
				const FSlot& Sl = Slots[(size_t)S];
				bServing = bServing || (Sl.QueueN == 0 && !Sl.Users.empty() && Near(Sl.Pos, Here.Pos, CounterNear));
			}
			if (bServing)
			{
				P.ChoreAt = Time + 40.0 + 40.0 * Rand(P.Rng);
				return;
			}
		}
		// a chore of their role, free, not the one they were at last: one at random
		const FDuty* D = DutyFor(P, A);
		int Pick = -1, Seen = 0;
		for (const int S : Pl.Slots)
		{
			const FSlot& Sl = Slots[(size_t)S];
			if (!Sl.bChore || S == P.LastChore || !Sl.Users.empty() || (D && !ForRole(Sl.Tag, D->Role)))
			{
				continue;
			}
			if (Rand(P.Rng) * (float)(++Seen) < 1.f)
			{
				Pick = S;
			}
		}
		if (Pick < 0)
		{
			P.LastChore = -1;
			P.ChoreAt = Time + 180.0 + 240.0 * Rand(P.Rng);
			return;
		}
		P.Post = P.Slot;
		Go(Pick, 1);
	}
}

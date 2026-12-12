// The festivals' days the circles' month knows (docs/town_pursuits.md "The circles over the weeks"): the choir sings its
// concert on the month's last festival evening and rehearses longer the week before one (FWorld::FestivalDays). Plain C++,
// shared by the game (UPeopleLifeSubsystem::UpdateClock) and tools/peoplesim (circle_guest.h), so both pick the same days.
#pragma once

#include "Festival/FestivalCalendar.h"

#include <algorithm>
#include <vector>

namespace LyudPeople
{
	/**
	 * The days (FWorld::DayIndex: days since Monday 1 January 2001) of the festivals that begin from 45 days before Day to
	 * 45 after, as Cal has them: a festival's first three days at most (the winter fair's weeks are not a festival evening
	 * each); the weekly ones (the Saturday market) and the triggered ones (the first snow, the amber morning) left out.
	 */
	inline void CircleFestivalDays(const LyudFest::FCalendar& Cal, int Day, std::vector<int>& Out)
	{
		Out.clear();
		LyudFest::FDate Epoch;
		Epoch.Y = 2001;
		Epoch.M = 1;
		Epoch.D = 1;
		const int Zero = LyudFest::DaysFromCivil(Epoch);
		for (const std::pair<LyudFest::FDate, int>& S : Cal.Upcoming(LyudFest::CivilFromDays(Zero + Day - 45), 90))
		{
			if (S.second < 0 || S.second >= (int)Cal.Festivals.size())
			{
				continue;
			}
			const LyudFest::FFestival& F = Cal.Festivals[(size_t)S.second];
			if (F.Rule == "weekly" || F.Rule == "trigger")
			{
				continue;
			}
			const int First = LyudFest::DaysFromCivil(S.first) - Zero;
			for (int K = 0; K < std::max(1, std::min(3, F.Days)); K++)
			{
				Out.push_back(First + K);
			}
		}
		std::sort(Out.begin(), Out.end());
		Out.erase(std::unique(Out.begin(), Out.end()), Out.end());
	}
}

// The things to do inside the town's buildings (docs/city_interiors.md), in plain C++ (no Unreal types) so the same
// rules run in the game (ULyudCityThings) and in the cloud (tools/citysim/run.sh).
//
// Data: Content/City/interiors.json (tools/city/interiors.py): things[] (a chair, a shelf, a counter... of a plot, in
// Unreal cm), acts{} (what E does there), shops{} (stock tables). A thing without an act gets its kind's default act.
// What this file decides: which thing the hero looks at (a grid by position, never a pass over all things), whether its
// act may run now (open hours and days, money, an item, staff on shift, the daily limit), and what running it yields
// (minutes, price, items, a line of text, a quest event, a pose, a sound, a shop, a stamp of a collection). What it remembers
// (the page each thing is on, the counts per day, the uses, the plots visited today, the stamps collected) goes into the
// save as a flat string map.
#pragma once

#include "../People/MiniJson.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace LyudCity
{
	struct FVec
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
	};

	/** The weather as the lines ask it (bits of FWhen::Weather; "weather": "rain" in the data). */
	enum EWeatherBit : uint8_t
	{
		WeatherRain = 1,
		WeatherSnow = 2,
		WeatherFog = 4,
		WeatherCold = 8,
		WeatherWarm = 16,
		WeatherClear = 32,
		WeatherWet = 64,
		WeatherDry = 128,
	};

	/** A weather word of the data as its bit; 0 for an unknown word. */
	inline uint8_t WeatherBit(const std::string& Word)
	{
		static const char* const Words[8] = { "rain", "snow", "fog", "cold", "warm", "clear", "wet", "dry" };
		for (int I = 0; I < 8; ++I)
		{
			if (Word == Words[I])
			{
				return (uint8_t)(1u << I);
			}
		}
		return 0;
	}

	/**
	 * The weather words of the moment from the weather's short summary (ULyudWeatherSubsystem::GetSky; the same thresholds as
	 * the townsfolk's talk, TownBarks WeatherWords): rain (> 0.2 mm/h, not snow), snow, fog, cold (< 2 C), warm (> 22 C),
	 * clear (few clouds, dry, no fog), wet ground, dry (nothing falling).
	 */
	inline uint8_t WeatherBits(float Cloud, float RainMmH, float Snow, float Fog, float TempC, float Wet)
	{
		uint8_t Bits = 0;
		Bits |= RainMmH > 0.2f && Snow < 0.5f ? WeatherRain : 0;
		Bits |= RainMmH > 0.1f && Snow >= 0.5f ? WeatherSnow : 0;
		Bits |= Fog > 0.45f ? WeatherFog : 0;
		Bits |= TempC < 2.f ? WeatherCold : 0;
		Bits |= TempC > 22.f ? WeatherWarm : 0;
		Bits |= Cloud < 0.35f && RainMmH < 0.05f && Fog <= 0.45f ? WeatherClear : 0;
		Bits |= Wet > 0.4f ? WeatherWet : 0;
		Bits |= RainMmH <= 0.1f ? WeatherDry : 0;
		return Bits;
	}

	/** The stamps collected: set -> pieces (docs/city_interiors.md "Collections"). */
	using FStamps = std::map<std::string, std::set<std::string>>;

	/** "set/piece" split at the first slash; false when there is none. */
	inline bool SplitStamp(const std::string& Stamp, std::string& Set, std::string& Piece)
	{
		const size_t Slash = Stamp.find('/');
		if (Slash == std::string::npos || Slash == 0 || Slash + 1 >= Stamp.size())
		{
			return false;
		}
		Set = Stamp.substr(0, Slash);
		Piece = Stamp.substr(Slash + 1);
		return true;
	}

	/** The game's date as the rules need it. */
	struct FWhen
	{
		/** Whole days since some fixed day (the daily limits reset when it changes). */
		long long Day = 0;
		/** 0..24. */
		float Hour = 12.f;
		/** Monday = 0 .. Sunday = 6. */
		int Weekday = 0;
		/** The calendar date as month * 100 + day (1231 = 31 December); 0: unknown (date conditions then hold). */
		int MonthDay = 0;
		/** Whole days since the game began (UGameCalendar::StartDate): 0 on the first day. */
		long long Since = 0;
		/** A holiday today (ULyudFestivalSubsystem::IsFestivalToday: not the weekly market), and the ids of every festival on
		 *  now (ActiveFestivals, the market included). Filled only when an act runs (it allocates). */
		bool bFestival = false;
		std::vector<std::string> Festivals;
		/** EWeatherBit words of the weather now; 0: unknown (every weather condition then fails). */
		uint8_t Weather = 0;
		/** The kinds of the rumours about the hero going round now (ULyudTownRumours, docs/town_rumours.md): the lines' "rumour"
		 *  condition. Null: none known (a "rumour" line then fails, a "!kind" line holds). */
		const std::vector<std::string>* Rumours = nullptr;
		/** Where the quests are now (ULyudQuests): "<quest>" while it is on, "<quest>.<stage>" for its stage, "<quest>.done"
		 *  once finished: the lines' "quest" condition. Null: none known (a "quest" line then fails, a "!..." line holds). */
		const std::set<std::string>* Quests = nullptr;
	};

	/** Is Hour inside [Open, Close)? Close below Open runs past midnight; Close - Open >= 24 is always. */
	inline bool InHours(float Hour, float Open, float Close)
	{
		if (Close - Open >= 24.f || (Open <= 0.f && Close >= 24.f))
		{
			return true;
		}
		const float O = std::fmod(Open + 48.f, 24.f);
		const float C = std::fmod(Close + 48.f, 24.f);
		if (O == C)
		{
			return true;
		}
		return O < C ? (Hour >= O && Hour < C) : (Hour >= O || Hour < C);
	}

	/** "MM-DD" (or "M-D") as month * 100 + day; -1 when it is not a date. */
	inline int ParseMonthDay(const std::string& Text)
	{
		const size_t Dash = Text.find('-');
		if (Dash == std::string::npos || Dash == 0 || Dash + 1 >= Text.size())
		{
			return -1;
		}
		const int M = std::atoi(Text.substr(0, Dash).c_str());
		const int D = std::atoi(Text.substr(Dash + 1).c_str());
		return M >= 1 && M <= 12 && D >= 1 && D <= 31 ? M * 100 + D : -1;
	}

	/** A line's festival condition: none given, "any" holiday, one of the ids in Festival, "none" (no holiday today). */
	enum class EFestivalCond : uint8_t
	{
		None,
		Any,
		Ids,
		NotToday,
	};

	/**
	 * One line of an act and when it may be shown. interiors.json writes a plain key when the line has no conditions, else
	 * {"k": key, "h": [from, to), "d": "mon-fri", "date": ["12-20", "01-10"] (or one "MM-DD"), "after": days since the game
	 * began, "before": days since the game began it stops, "once": true (shown once at a thing), "every": [n, r] (days since the
	 * game began % n == r), "festival": "any" | "none" | id | [ids], "weather": word |
	 * [words] (any of them; a "!word" must not be so now), "have": "set/piece", "count": ["set", n] (at least n stamps of the set), "collect": "set/piece"
	 * (not a condition: the stamp the hero gets when the line is shown), "pay": roubles (not a condition: a job's pay)}. Every condition given must hold.
	 */
	struct FLine
	{
		std::string Key;
		float HourFrom = -1.f, HourTo = -1.f;
		uint8_t Days = 0x7F;
		int DateFrom = -1, DateTo = -1;
		int After = 0;
		/** Shown only before this many days since the game began (0: no bound): with After, a notice's days on the board. */
		int Before = 0;
		/** Shown once at a thing, then skipped there (the model remembers it; saved). */
		bool bOnce = false;
		int Every = 0, EveryAt = 0;
		EFestivalCond Festival = EFestivalCond::None;
		std::vector<std::string> FestivalIds;
		/** Any of these EWeatherBit words (0: no weather condition). */
		uint8_t Weather = 0;
		/** None of these ("weather": ["dry", "!fog"]: a "!word" must not be so now; unknown weather has none of them). */
		uint8_t WeatherNot = 0;
		/** "set/piece" the hero must have (empty: none). */
		std::string Have;
		/** At least CountMin stamps of CountSet (CountMin 0: no condition). */
		std::string CountSet;
		int CountMin = 0;
		/** The stamp shown lines give ("set/piece", empty: none). */
		std::string Collect;
		/** "pay": the roubles the hero earns when a run shows this line (a small job's shift: the act's own line or a game's
		 *  result line; never a page turned with "next", a topic or a text). 0: none. */
		int Pay = 0;
		/** "read": the id of a text (FReadText) the hero must have read to the end (empty: no condition). */
		std::string ReadText;
		/** "did": an act's target (what the quests hear as "do") the hero has done at least once; "!target": not yet (empty: no condition). */
		std::string Did;
		/** "heard": the id of a staff talk topic (FTopic) the hero has asked about; "!id": not yet (empty: no condition). */
		std::string Heard;
		/** "stay": the id of a stay (a sanatorium's voucher: FStayDef) the hero is on today; "!id": not on it (empty: no condition). */
		std::string Stay;
		/** "rumour": a kind of rumour about the hero going round now (FWhen::Rumours), "any" any, "!kind" not (empty: no condition). */
		std::string Rumour;
		/** "flag": names of the game's flags (FModel::SetFlag: the cruise's "cruise_aboard", "cruise_ev_dinner1"...) that must
		 *  all be set; "!name": must not be set (empty: no condition). */
		std::vector<std::string> Flags;
		/** "quest": "<quest>" (on), "<quest>.<stage>" (on at that stage), "<quest>.done" (finished); "!...": not so (empty: no
		 *  condition). A topic that moves a quest on is offered only at the stage it moves (a stamp got before the quest began). */
		std::string Quest;

		bool IsFestive() const { return Festival == EFestivalCond::Any || Festival == EFestivalCond::Ids; }

		/** "did"/"heard" against a set: Name in it, or "!name": not in it (a null set holds nothing). */
		static bool HasName(const std::set<std::string>* Set, const std::string& Name)
		{
			if (!Name.empty() && Name[0] == '!')
			{
				return !Set || Set->count(Name.substr(1)) == 0;
			}
			return Set && Set->count(Name) > 0;
		}
		/** A "flag" condition against the flags set now: every name in the set, every "!name" not (a null set holds none). */
		static bool FlagsHold(const std::vector<std::string>& Names, const std::set<std::string>* FlagSet)
		{
			for (const std::string& Name : Names)
			{
				if (!HasName(FlagSet, Name))
				{
					return false;
				}
			}
			return true;
		}
		/** "flag": "name" | "!name" | [names]. */
		static void ReadFlags(const LyudJson::FValue& V, std::vector<std::string>& Out)
		{
			Out.clear();
			if (V.Type == LyudJson::FValue::String && !V.Str.empty())
			{
				Out.push_back(V.Str);
			}
			for (const LyudJson::FValue& Name : V.Items)
			{
				if (!Name.S().empty())
				{
					Out.push_back(Name.S());
				}
			}
		}

		/** Do the conditions hold? Stamps: the collections (null: none collected, so "have" and "count" fail); ReadMap: the
		 *  texts read to the end (text id -> plot; null: none read, so "read" fails); DoneSet: the targets done ("did"; null:
		 *  nothing done); HeardSet: the topics asked about ("heard"; null: none); StayMap: the stays, id -> the first day (since the
		 *  game began) they no longer hold ("stay"; null: on none). */
		bool Holds(const FWhen& W, const FStamps* Stamps = nullptr, const std::map<std::string, std::string>* ReadMap = nullptr,
			const std::set<std::string>* DoneSet = nullptr, const std::set<std::string>* HeardSet = nullptr,
			const std::map<std::string, long long>* StayMap = nullptr, const std::set<std::string>* FlagSet = nullptr) const
		{
			if (!Flags.empty() && !FlagsHold(Flags, FlagSet))
			{
				return false;
			}
			if (!Stay.empty())
			{
				const bool bNot = Stay[0] == '!';
				const auto It = StayMap ? StayMap->find(bNot ? Stay.substr(1) : Stay) : std::map<std::string, long long>::const_iterator();
				const bool bOn = StayMap && It != StayMap->end() && It->second > W.Since;
				if (bOn == bNot)
				{
					return false;
				}
			}
			if (!ReadText.empty() && (!ReadMap || ReadMap->count(ReadText) == 0))
			{
				return false;
			}
			if (!Did.empty() && !HasName(DoneSet, Did))
			{
				return false;
			}
			if (!Heard.empty() && !HasName(HeardSet, Heard))
			{
				return false;
			}
			if (!Quest.empty() && !HasName(W.Quests, Quest))
			{
				return false;
			}
			if (!Rumour.empty())
			{
				const bool bNot = Rumour[0] == '!';
				const std::string Kind = bNot ? Rumour.substr(1) : Rumour;
				const bool bOn = W.Rumours && (Kind == "any" ? !W.Rumours->empty()
					: std::find(W.Rumours->begin(), W.Rumours->end(), Kind) != W.Rumours->end());
				if (bOn == bNot)
				{
					return false;
				}
			}
			if (HourFrom >= 0.f && !InHours(W.Hour, HourFrom, HourTo))
			{
				return false;
			}
			if (Days != 0x7F && !(Days & (1u << (W.Weekday % 7))))
			{
				return false;
			}
			if (DateFrom > 0 && W.MonthDay > 0)
			{
				const bool bIn = DateFrom <= DateTo ? (W.MonthDay >= DateFrom && W.MonthDay <= DateTo) : (W.MonthDay >= DateFrom || W.MonthDay <= DateTo);
				if (!bIn)
				{
					return false;
				}
			}
			if (After > 0 && W.Since < After)
			{
				return false;
			}
			if (Before > 0 && W.Since >= Before)
			{
				return false;
			}
			if (Every > 1 && (((W.Since % Every) + Every) % Every) != EveryAt)
			{
				return false;
			}
			if (Festival == EFestivalCond::Any && !W.bFestival)
			{
				return false;
			}
			if (Festival == EFestivalCond::NotToday && W.bFestival)
			{
				return false;
			}
			if (Festival == EFestivalCond::Ids && std::find_first_of(W.Festivals.begin(), W.Festivals.end(), FestivalIds.begin(), FestivalIds.end()) == W.Festivals.end())
			{
				return false;
			}
			if (Weather != 0 && (W.Weather & Weather) == 0)
			{
				return false;
			}
			if ((W.Weather & WeatherNot) != 0)
			{
				return false;
			}
			if (!Have.empty() || CountMin > 0)
			{
				std::string Set, Piece;
				if (!Have.empty())
				{
					SplitStamp(Have, Set, Piece);
					const auto It = Stamps ? Stamps->find(Set) : FStamps::const_iterator();
					if (!Stamps || It == Stamps->end() || It->second.count(Piece) == 0)
					{
						return false;
					}
				}
				if (CountMin > 0)
				{
					const auto It = Stamps ? Stamps->find(CountSet) : FStamps::const_iterator();
					if (!Stamps || It == Stamps->end() || (int)It->second.size() < CountMin)
					{
						return false;
					}
				}
			}
			return true;
		}
	};

	/** A collection: a set of stamps the hero gathers (films seen, shelves read, kiosks visited), its title key and pieces. */
	/** What a complete collection gives, once (docs/city_interiors.md "A complete set pays"): a keepsake named in the diary
	 *  (Name, Note: text keys) and one thing to hold: roubles, an item, an item of a shop the hero does not have yet, or a
	 *  good that costs him nothing for some days. */
	struct FReward
	{
		std::string Name;
		std::string Note;
		int Pay = 0;
		std::string Item;
		int Count = 1;
		std::string ItemFrom;
		/** Only the shop's goods whose id begins so (the Wave's records, not its guitar); empty: any. */
		std::string Like;
		std::string Free;
		int Days = 0;
		bool Any() const { return !Name.empty(); }
	};
	struct FCollection
	{
		std::string Id;
		std::string Title;
		std::vector<std::string> Pieces;
		/** Per piece (docs/city_interiors.md "Piece names"): its name's key; the key of its clue, if it has one; the plot of
		 *  the thing that gives it ("" none). Each as long as Pieces, or empty. */
		std::vector<std::string> Names;
		std::vector<std::string> Hints;
		std::vector<std::string> Where;
		/** Bonus pieces ("bonus" in the data, each also in Pieces): shown and stamped, but the set is complete without them
		 *  (the comet of the sky set comes back once in years). */
		std::vector<std::string> Bonus;
		FReward Reward;
		bool IsBonus(const std::string& Piece) const { return std::find(Bonus.begin(), Bonus.end(), Piece) != Bonus.end(); }
		/** The pieces a complete set needs. */
		int Needed() const
		{
			int N = 0;
			for (const std::string& P : Pieces)
			{
				N += IsBonus(P) ? 0 : 1;
			}
			return N;
		}
	};
	/** A collection as the diary's page shows it: its slots in the data's order (filled or empty) and what it gave. */
	struct FCollectionRow
	{
		const FCollection* Of = nullptr;
		int Got = 0;
		std::vector<bool> Slots;
		bool bRewarded = false;
		long long Day = -1;
	};

	/** What an act is (the defaults of a kind are made the same way). */
	struct FAct
	{
		std::string Id;
		std::string Prompt;
		std::string Title;
		std::vector<FLine> Lines;
		/** "rotate": "daily": one line a game day, the next one on the next day it is read (notice boards, wall newspapers); else
		 *  the next line on every use (a shelf's pages). */
		bool bDaily = false;
		int Minutes = 0;
		/** The hour the act ends at (sleep till 7): the minutes from now to the next such hour; -1: use Minutes. */
		int Until = -1;
		int Price = 0;
		std::vector<std::pair<std::string, int>> Give;
		std::string NeedsItem;
		std::string NeedsStaff;
		std::string Pose = "stand";
		std::string Sound;
		std::string Event;
		std::string Target;
		int Daily = 0;
		std::string Shop;
		std::string Screen;
		/** "open": another system's screen opens instead of the page (ULyudCityThings::OnOpen: "books", the library's classics). */
		std::string Open;
		bool bFade = false;
		/** Usable whatever the plot's hours (seats, beds, doors: if the hero is in, he may sit down). */
		bool bAnyHour = false;
		/** The stamp every run gives ("set/piece", empty: none). */
		std::string Collect;
		/** Index into FModel::Games: the act plays a mini-game instead of showing its lines (-1: none). */
		int Game = -1;
		/** Index into FModel::Procs: the act is a procedure played as a short scene first (docs/sanatorium_procedures.md);
		 *  the act runs when the scene is done (-1: none). */
		int Proc = -1;
		/** "read": the texts (indices into FModel::Texts) the reading view opens instead of the lines: one per use in turn, or
		 *  (bReadDaily) one a game day. Empty: the act shows its lines. */
		std::vector<int> Texts;
		bool bReadDaily = false;
		/** "sleep": lying down, the hero chooses the hour he wakes at (a home's or a hotel's bed) instead of the act's minutes. */
		bool bSleep = false;
		/** "topics": what the staff here can be asked about (indices into FModel::Topics), besides the act itself. */
		std::vector<int> Topics;
		/** "stay": {"id", "days"}: running it puts the hero on that stay for so many days (a voucher bought at reception; on one
		 *  already: the days are added to it). Empty / 0: none. */
		std::string StayId;
		int StayDays = 0;
		/** "needs_stay": only for those on that stay; without it the thing does NoStayAct instead (words only, like a closed act:
		 *  "no_stay", an act id; -1: refused as closed). */
		std::string NeedsStay;
		int NoStayAct = -1;
		/** "flag": the game's flags that must all be set ("!name": not set) for the act (FLine::FlagsHold); while they are not,
		 *  the thing does NoFlagAct instead (words only: "no_flag", an act id or a line key; -1: refused as closed). */
		std::vector<std::string> Flags;
		int NoFlagAct = -1;
		/** "until": "<name>": the act lasts the minutes of a named wait the game keeps up to date (FModel::SetWaitMinutes: the
		 *  cruise's "cruise_event", to the next event of the programme); none set: its Minutes. Empty: not one. */
		std::string UntilName;
		/** "window": a window that opens (0..1, how wide: a vent 0.3, a casement 0.5, a balcony door 0.8); E opens or shuts it
		 *  and the open air comes into the room (docs/city_interiors.md "Windows that open"). 0: not one. */
		float Window = 0.f;
	};

	/**
	 * A stay ("stays" of interiors.json; docs/city_interiors.md "Stays"): a sanatorium's voucher. While the hero is on it, its plot
	 * keeps a curfew: in the curfew hours every thing there whose act is not a lying one or in Allow does CurfewAct instead (the
	 * duty nurse's words: off to bed).
	 */
	struct FStayDef
	{
		std::string Id;
		std::string Plot;
		float CurfewFrom = -1.f, CurfewTo = -1.f;
		int CurfewAct = -1;
		std::set<std::string> Allow;
	};

	/**
	 * A thing the staff at a counter can be asked about (docs/city_interiors.md "Staff talk"; "topics" of interiors.json): the
	 * chooser's entry, when it is offered (the line conditions), whether it goes once heard, the answer (every line that holds
	 * now, in order: by the hour, the weather, a holiday, what the hero did, read or collected), the stamp hearing it the first
	 * time gives. Asking reports the quest event "ask" with the topic's id.
	 */
	struct FTopic
	{
		std::string Id;
		std::string Title;
		/** The conditions under which the topic is offered (its Key unused). */
		FLine When;
		bool bOnce = false;
		/** "everywhere": offered by every counter that has staff talk (first; the talk of the town, docs/town_rumours.md). */
		bool bEverywhere = false;
		std::vector<FLine> Lines;
		std::string Collect;
	};

	/** What asking a topic yields (FModel::AskTopic). */
	struct FTopicAnswer
	{
		int Topic = -1;
		/** The answer's line keys, in order (empty: nothing to say now). */
		std::vector<std::string> Lines;
		/** Heard for the first time now (the chooser's "new" mark goes). */
		bool bFirst = false;
		std::vector<std::string> NewStamps;
		std::string Event = "ask";
		std::string Target;
	};

	/**
	 * A room's sound (docs/city_interiors.md "Room tones"; "tones" of interiors.json): a quiet loop (a soundscape pool's id and
	 * its asset, loaded once) at a volume, and now and then a one-shot of a pool (cups, pages) at a volume, every EveryMin..EveryMax
	 * seconds. While the plot is shut its Closed tone plays instead (-1: silence).
	 */
	struct FTone
	{
		std::string Id;
		std::string Loop;
		std::string Asset;
		float Volume = 0.3f;
		std::vector<std::string> Shots;
		float EveryMin = 12.f, EveryMax = 30.f;
		float ShotVolume = 0.5f;
		int Closed = -1;
		/** The room in a weather ("weather": {"rain": tone id}, docs/indoor_weather.md): while open and that word holds, the
		 *  first such tone plays instead (a full cafe in the rain, the keeper's radio in the storm). */
		std::vector<std::pair<uint8_t, int>> ByWeather;
		/** The room at night ("night": tone id, "night_hours": [from, to], 23..7 by default): that tone plays instead between
		 *  those hours (a block of flats' radios off, only a fridge humming; docs/audits/sound_places_1222.md). -1: none. */
		int Night = -1;
		float NightFrom = 23.f, NightTo = 7.f;
		/** How much of the rain on its windows is heard inside, 0..1 (the soundscape's glass voice, SetNearWindows). */
		float Windows = 0.f;
		/** What the hero's steps sound on in the room ("floor": wood, tile, lino, carpet): 1..4, 0 not said (the
		 *  soundscape's indoor default; ULyudSoundscapeSubsystem::SetIndoorFloor). */
		int Floor = 0;
	};

	/**
	 * A text the reading view shows ("texts" of interiors.json; docs/city_interiors.md "The reading page"): a title, pages
	 * (each a list of alternatives: the lines whose conditions hold now, one of them by the days since the game began: a
	 * newspaper's second page changes every day), what it is (book, notice, ledger, newspaper: the view's look), the game
	 * minutes a page takes, the stamp reading it to the end gives.
	 */
	struct FReadText
	{
		std::string Id;
		std::string Title;
		std::string Kind = "book";
		int Minutes = 2;
		std::string Collect;
		/** "gen": the game sets the pages itself (town_paper, paper_archive: ULyudTownPaper); Pages are shown only when it cannot. */
		std::string Gen;
		std::vector<std::vector<FLine>> Pages;
	};

	/** A page turned in the reading view (FModel::TurnPage). */
	struct FPageTurn
	{
		int Page = 0;
		/** The page changed (a turn past the first or last page does nothing). */
		bool bMoved = false;
		/** The last page was reached for the first time: the text is read (stamp, plot remembered). */
		bool bFinished = false;
		std::vector<std::string> NewStamps;
	};

	// --- mini-games (docs/city_interiors.md "Mini-games"): every rule and every die here, the game only draws and polls keys

	/** A small generator (splitmix64): the games' dice, the same numbers in the game and in citysim for one seed. */
	struct FRng
	{
		uint64_t State = 0;
		uint64_t Next()
		{
			State += 0x9E3779B97F4A7C15ull;
			uint64_t Z = State;
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
		/** [0, 1). */
		double Unit() { return (double)(Next() >> 11) * (1.0 / 9007199254740992.0); }
		/** 0 .. N - 1 (0 when N <= 0). */
		int Below(int N) { return N > 0 ? (int)(Next() % (uint64_t)N) : 0; }
	};

	/** The 32-bit FNV-1a state over Text, continued from H (2166136261 to begin): the first half of DayDie's key. */
	inline uint32_t Fnv32(const std::string& Text, uint32_t H = 2166136261u)
	{
		for (const char C : Text)
		{
			H ^= (uint32_t)(unsigned char)C;
			H *= 16777619u;
		}
		return H;
	}

	/** The stable die of a day, [0, 1): Seed = Fnv32("<plot>/<id>@"), the day's digits hashed on and mixed. The same number as
	 *  LyudCity::DressHash01(plot, id, day) (CityDressModel.h; citykit.dress_hash01), so a thing shut on a "broken" day and its
	 *  building's "broken" dressing set agree. No allocation. */
	inline float DayDie(uint32_t Seed, long long Day)
	{
		char Digits[24];
		int N = 0;
		unsigned long long V = Day < 0 ? (unsigned long long)(-Day) : (unsigned long long)Day;
		do
		{
			Digits[N++] = (char)('0' + (int)(V % 10ull));
			V /= 10ull;
		} while (V > 0ull && N < 22);
		if (Day < 0)
		{
			Digits[N++] = '-';
		}
		uint32_t H = Seed;
		while (N > 0)
		{
			H ^= (uint32_t)(unsigned char)Digits[--N];
			H *= 16777619u;
		}
		H ^= H >> 15;
		H *= 2246822519u;
		H ^= H >> 13;
		return (float)(H & 0xFFFFFFu) / (float)(1u << 24);
	}

	/** Developer mode ("interiors.soda_jam"): every scene step with a "chance" plays, past its die and its once a day (the soda
	 *  machine's swallowed coin and the thump, to test them). */
	inline bool GDevChanceSteps = false;

	/** FNV-1a of a text (a thing id into a game's seed). */
	inline uint64_t HashText(const std::string& Text)
	{
		uint64_t H = 1469598103934665603ull;
		for (const char C : Text)
		{
			H ^= (uint64_t)(unsigned char)C;
			H *= 1099511628211ull;
		}
		return H;
	}

	/** aim: a marker runs to and fro, E in the zone (darts, a cue shot, a free throw); rally: E when the ball arrives, the
	 *  window shrinking (table tennis, badminton); duel: three turns of three moves against a regular (chess, dominoes). */
	enum class EGameType : uint8_t
	{
		None,
		Aim,
		Rally,
		Duel,
	};

	inline EGameType GameTypeOf(const std::string& Word)
	{
		return Word == "aim" ? EGameType::Aim : Word == "rally" ? EGameType::Rally : Word == "duel" ? EGameType::Duel : EGameType::None;
	}

	enum class EGameResult : uint8_t
	{
		None,
		Win,
		Lose,
		Draw,
	};

	inline const char* GameResultName(EGameResult R)
	{
		return R == EGameResult::Win ? "win" : R == EGameResult::Lose ? "lose" : R == EGameResult::Draw ? "draw" : "none";
	}

	/** What just happened in a game: the panel's line (city.game.beat.<name>) and the sound. */
	enum class EGameBeat : uint8_t
	{
		None,
		Bull,
		Hit,
		Miss,
		Early,
		Late,
		OppMiss,
		TurnWon,
		TurnLost,
		TurnEven,
	};

	inline const char* GameBeatName(EGameBeat B)
	{
		switch (B)
		{
		case EGameBeat::Bull: return "bull";
		case EGameBeat::Hit: return "hit";
		case EGameBeat::Miss: return "miss";
		case EGameBeat::Early: return "early";
		case EGameBeat::Late: return "late";
		case EGameBeat::OppMiss: return "opp_miss";
		case EGameBeat::TurnWon: return "turn_won";
		case EGameBeat::TurnLost: return "turn_lost";
		case EGameBeat::TurnEven: return "turn_even";
		default: return "none";
		}
	}

	/** Duel moves go round like rock, paper, scissors: move I beats move (I + 2) % 3 (a push catches a slow plan, a plan
	 *  outflanks a wall, a wall stops a push). */
	inline bool MoveBeats(int Mine, int Theirs)
	{
		return Mine >= 0 && Mine < 3 && Theirs >= 0 && Theirs < 3 && Theirs == (Mine + 2) % 3;
	}

	/** One of a duel's three moves: its name, how many points it wins a turn, the opponent's look that betrays it. */
	struct FGameMove
	{
		std::string Key;
		std::string Tell;
		int Power = 1;
	};

	/** The "game" of an act (interiors.json writes every field). */
	struct FGameDef
	{
		EGameType Type = EGameType::None;
		std::string Title;
		/** The key line of the panel (E — throw); empty: the type's own. */
		std::string Keys;
		/** aim: throws; duel: turns (rally plays to Need). */
		int Rounds = 5;
		/** aim alone: points to win (a bull 2, the zone 1); rally: points of the match (with an opponent) or hits in a row (alone). */
		int Need = 5;
		/** aim: to-and-fro runs of the marker a second; rally: ball flights a second at the serve. */
		double Speed = 0.6;
		/** aim: the zone's width (part of the bar); rally: the first window round the ball's arrival (s). */
		double Zone = 0.2;
		/** rally: the window after every hit (x), and the ball's speed-up (x). */
		double Shrink = 0.88;
		double Pace = 1.05;
		/** The regulars who play it ("chess"): one of them is the opponent; empty: alone. */
		std::string Vs;
		std::vector<FGameMove> Moves;
		/** The lines on a win, a loss, a draw ([0] [1] [2]); they turn per thing like a shelf's pages. */
		FAct Results[3];
		/** The stamp a win gives ("chess_wins/{opponent}": the regular beaten). */
		std::string Collect;
		std::vector<std::pair<std::string, int>> Prize;
		/** "pay": roubles per point (aim) or hit (rally) the hero scored, whatever the result: a small job paid by the piece,
		 *  on top of the result line's own "pay". */
		int PayPoint = 0;
		/** Games a day (0: no limit); after them the act runs as a plain act (its own lines). */
		int Daily = 0;
		std::string SoundHit, SoundMiss, SoundEnd;
	};

	/** A regular of the town's clubs who plays against the hero: a real resident (npc.<key>.name), a style and words. */
	struct FRegular
	{
		std::string Id;
		std::string Name;
		std::string Style;
		float Skill = 0.5f;
		std::vector<std::string> Plays;
		/** Where they are found (empty: anywhere their game is). */
		std::vector<std::string> Plots;
		/** What they say at the start, when the hero wins, when he loses (keys; may be empty). */
		std::string Hello, SaysWin, SaysLose;
		/** How often they pick each duel move (from the style), and how often their look tells the truth. */
		double Lean[3] = { 1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0 };
		double Honesty = 0.7;
	};

	/** A game being played (the game keeps one; citysim many). Plain data: FModel::TickGame / PressGame move it on. */
	struct FGameState
	{
		int Thing = -1;
		int Act = -1;
		int Def = -1;
		/** Index into FModel::Regulars (-1: alone). */
		int Opponent = -1;
		uint64_t Seed = 0;
		FRng Rng;
		/** Seconds since the start, and the pause during which no press is taken (after a throw, a point, a turn). */
		double Clock = 0.0;
		double Wait = 0.0;
		/** aim: throws made; duel: turns played; rally: points played. */
		int Round = 0;
		int Score = 0;
		int OppScore = 0;
		EGameBeat Beat = EGameBeat::None;
		/** Counts every beat: the game plays a sound and rewrites the panel when it changes. */
		int BeatSerial = 0;
		bool bOver = false;
		EGameResult Result = EGameResult::None;
		// aim: the marker (0..1), the zone's middle, the marker's phase, when the throw began
		double Marker = 0.0;
		double ZoneAt = 0.5;
		double Phase = 0.0;
		double RoundFrom = 0.0;
		// rally: the window (s), a flight's time (s), when the ball was last hit, when it arrives at the hero; going away
		double Window = 0.4;
		double Flight = 1.0;
		double HitAt = 0.0;
		double Arrive = 0.0;
		int Hits = 0;
		bool bAway = false;
		bool bOppMisses = false;
		// duel: the opponent's move this turn, the move his look betrays, the hero's last move and the opponent's last
		int OppMove = -1;
		int Tell = -1;
		int HeroMove = -1;
		int LastOpp = -1;
	};

	/** What a finished game gives (FModel::FinishGame). */
	struct FGameEnd
	{
		EGameResult Result = EGameResult::None;
		/** The result line key (its {0} is the opponent's name), the opponent's name key and their words (may be empty). */
		std::string Line;
		std::string Opponent;
		std::string Says;
		std::vector<std::string> NewStamps;
		std::vector<std::pair<std::string, int>> Prize;
		std::string Target;
		/** Roubles earned (a job's result line and the pay per point): ULyudInventory::Earn. */
		int Pay = 0;
	};

	// --- procedures (docs/sanatorium_procedures.md): an act played as a short hands-on scene before it runs

	/** say: a line for some seconds (E goes on); pick: one of three (keys 1-3); pour: hold E, let go inside the mark; sip: E on
	 *  the clock's ticks; breathe: hold E while the ring grows, let go while it shrinks; tap: E so many times in time; cut: the
	 *  screen fades and game minutes pass; measure: the doctor's numbers; guest: a guest at the same procedure says a word;
	 *  news: the town's talk (an "everywhere" topic). */
	enum class EProcStep : uint8_t
	{
		Say,
		Pick,
		Pour,
		Sip,
		Breathe,
		Tap,
		Cut,
		Measure,
		Guest,
		News,
	};

	inline EProcStep ProcStepOf(const std::string& Word, bool* bKnown = nullptr)
	{
		static const char* const Names[] = { "say", "pick", "pour", "sip", "breathe", "tap", "cut", "measure", "guest", "news" };
		for (int I = 0; I < (int)(sizeof(Names) / sizeof(Names[0])); ++I)
		{
			if (Word == Names[I])
			{
				if (bKnown)
				{
					*bKnown = true;
				}
				return (EProcStep)I;
			}
		}
		if (bKnown)
		{
			*bKnown = false;
		}
		return EProcStep::Say;
	}

	/** Does a step score the scene (the hands-on ones)? */
	inline bool ProcStepScores(EProcStep S)
	{
		return S == EProcStep::Pour || S == EProcStep::Sip || S == EProcStep::Breathe || S == EProcStep::Tap;
	}

	/** One step of a procedure. Lines: the step's line set (the first that holds now; a "pick"'s options are its first three;
	 *  "by_pick": the line of the option picked earlier). Guests: "guest" lines by the guest's key, "" the line for anyone. */
	struct FProcStep
	{
		EProcStep Do = EProcStep::Say;
		FAct Lines;
		std::vector<std::pair<std::string, FAct>> Guests;
		bool bByPick = false;
		/** say/cut/measure/guest/news: how long it shows; pour: how long the cup takes to fill; tap: the time allowed. */
		double Secs = 4.0;
		/** sip: sips (ticks); breathe: breaths; tap: presses needed. */
		int Count = 5;
		/** sip: seconds between the clock's ticks; window: how near a tick a press counts (s, either side). */
		double Every = 1.0;
		double Window = 0.3;
		/** breathe: seconds breathing in (the ring grows) and out (it shrinks). */
		double In = 3.5;
		double Out = 4.5;
		/** pour: the mark on the cup (0..1 full). */
		double MarkLo = 0.72;
		double MarkHi = 0.86;
		/** cut: game minutes that pass in the dark (the robe and slippers). */
		int Minutes = 0;
		/** "chance" (< 1): the step is played only by the scene's die, at most once a game day at a thing (the coin a soda
		 *  machine swallows now and then, the thump on its side that frees it); else it is left out like a say with no line. */
		double Chance = 1.0;
		/** "stop_below": a hands-on step that scores under this ends the scene there (the coin never came back: no pouring,
		 *  no sipping); 0: never. */
		double StopBelow = 0.0;
	};

	/** A procedure ("proc" of an act): its steps, when it is played (else the act runs plainly), the result lines. */
	struct FProcDef
	{
		std::string Id;
		std::string Title;
		/** The key line of the panel (empty: by the step). */
		std::string Keys;
		FLine When;
		std::vector<FProcStep> Steps;
		/** good, fair, poor ([0] [1] [2]): by the share of the hands-on steps done well. */
		FAct Results[3];
		double Good = 0.7;
		double Fair = 0.35;
		/** A collection piece the first good result gives ("set/piece", may be empty). */
		std::string Collect;
		/** "vitals": the scene measures the hero (the doctor's check): the numbers go on the card. */
		bool bVitals = false;
		/** "scene": a small scene of the town (a payphone's dial, a street scale), not a cure: not counted as a procedure
		 *  (ProcCount, the numbers' course) and no "procedure" event. */
		bool bScene = false;
	};

	/** Someone at the same procedure now: a guest's key ("gromov") and their name key ("npc.t_gromov_pyotr.name"). */
	struct FProcCompanion
	{
		std::string Key;
		std::string Name;
	};

	/** The hero's numbers at the doctor's: weight (kg), pressure (upper, lower), pulse, the lungs' capacity (ml). */
	struct FVitals
	{
		double Weight = 0.0;
		int Sys = 0;
		int Dia = 0;
		int Pulse = 0;
		int Lungs = 0;
		bool Valid() const { return Weight > 0.0; }
	};

	enum class EProcBeat : uint8_t
	{
		None,
		Step,        // a new step began
		Good,        // a press in time, the cup filled to the mark, a breath in time
		Miss,        // a press off the beat, a spill, short of the mark
		Done,        // the scene is over
	};

	/** A procedure being played. Plain data: FModel::TickProc / PressProc move it on. */
	struct FProcState
	{
		int Thing = -1;
		int Act = -1;
		int Def = -1;
		int Step = -1;
		/** Seconds since the start, since the step began, and the pause before a press is taken. */
		double Clock = 0.0;
		double StepFrom = 0.0;
		double Wait = 0.0;
		/** The line shown now (key) and its arguments: "{0}".. ("@key": a text key the game looks up; else as is). */
		std::string Line;
		std::vector<std::string> Args;
		/** pick: the option chosen (0..2; -1 none yet); options' keys. */
		int Picked = -1;
		std::string Options[3];
		/** pour: the cup's level; breathe: the ring's size; sip: the clock hand (0..1 a tick); tap: presses made. */
		double Level = 0.0;
		bool bDown = false;
		bool bWasDown = false;
		int Hits = 0;
		int Tries = 0;
		double InTime = 0.0;
		double Timed = 0.0;
		/** The step's result (0..1) is added to Score; Scored counts the hands-on steps; LastGot: the last scored step's (-1 none). */
		double Score = 0.0;
		int Scored = 0;
		double LastGot = -1.0;
		/** The step is settled (pour: let go; tap: enough presses); the scene goes on after a short pause. */
		bool bSettled = false;
		EProcBeat Beat = EProcBeat::None;
		int BeatSerial = 0;
		bool bOver = false;
		/** Who is at the same procedure (the first is the one who speaks). */
		std::vector<FProcCompanion> Companions;
		/** Game minutes the cuts let pass (added to the act's at the end). */
		int CutMinutes = 0;
		FVitals Vitals;
		FRng Rng;
	};

	/** "{time}" in a line: the game's clock ("16:40"), for the wall clocks. */
	inline std::string FillTime(const std::string& Text, float Hour)
	{
		const size_t At = Text.find("{time}");
		if (At == std::string::npos)
		{
			return Text;
		}
		const int Minutes = ((int)std::floor(Hour * 60.f + 0.001f) % (24 * 60) + 24 * 60) % (24 * 60);
		char Buf[8];
		std::snprintf(Buf, sizeof(Buf), "%02d:%02d", Minutes / 60, Minutes % 60);
		std::string Out = Text;
		for (size_t P = At; P != std::string::npos; P = Out.find("{time}", P + 5))
		{
			Out.replace(P, 6, Buf);
		}
		return Out;
	}

	/** A storey link's stop (docs/city_interiors.md "Lifts and storey links"): the caption key (empty: a single "to") and the
	 *  door thing it takes the hero to (an index into FModel::Things). */
	struct FFloor
	{
		std::string Key;
		int To = -1;
	};

	/** A part of a thing that moves when it opens (a wardrobe's leaf, a cupboard's door, a window's sash, a drawer:
	 *  blender/city/moving_parts.py, docs/city_interiors.md "Doors, drawers and sashes that move"): its mesh type
	 *  (/Game/City/Parts/SM_CityPart_<Type>), the pivot (cm), the mesh's yaw (degrees), how far it goes when the thing is open
	 *  (Motion Swing: degrees about its Z; Tilt: degrees about its X; Slide: cm along its +Y) and where the hand takes it
	 *  (cm; bGrip false: none given). */
	struct FPart
	{
		enum EMotion : uint8_t { Swing, Tilt, Slide };
		std::string Type;
		FVec At;
		float Yaw = 0.f;
		EMotion Motion = Swing;
		float Amount = 0.f;
		FVec Grip;
		bool bGrip = false;
	};

	struct FThing
	{
		std::string Id;
		std::string Plot;
		std::string Kind;
		FVec At;
		float Yaw = 0.f;
		std::map<std::string, std::string> Props;
		/** Index into FModel::Acts (the named act, or the kind's default). */
		int Act = -1;
		/** The act it does instead while its plot is closed (the chairs on the tables; -1: none, it is just refused). */
		int ClosedAct = -1;
		/** The stamp using it gives ("kiosks/P-KIOSK1", empty: none). */
		std::string Collect;
		/** Open hours [Open, Close) (Close < Open: past midnight) and the weekdays (bit 0 = Monday). */
		bool bHours = false;
		float Open = 0.f, Close = 24.f;
		uint8_t Days = 0x7F;
		/** Months it works in (bit m-1 for month m; 0: all year): out of them it is shut, like out of its hours (a street soda
		 *  machine in winter). A rule's "months". */
		uint16_t Months = 0;
		/** The share of days it stands broken and shut (0: never; a rule's "broken"): DayDie(BrokenSeed, day) under it, the die of
		 *  its building's dressing set "broken" (BrokenSeed = Fnv32("<plot>/broken@"), made at load). */
		float Broken = 0.f;
		uint32_t BrokenSeed = 0;
		/** Topics of this thing's own (a rule's "topics"), offered after its act's (indices into FModel::Topics). */
		std::vector<int> Topics;
		/** A lift or a stair's door: where it takes the hero (one stop: at once; more: a chooser); empty: not a link. */
		std::vector<FFloor> Floors;
		/** No way back is asked of its stops (a slide, a hatch). */
		bool bOneWay = false;
		/** A sitting thing that is not a seat: the seat spot of its building the hero sits on for it ("seat": the cushion's point
		 *  (cm), the way he faces, the cushion's height over the floor (m)); false: none (a free seat thing by it, or standing). */
		bool bSeatSpot = false;
		FVec SeatAt;
		float SeatYaw = 0.f;
		float SeatHeightM = 0.45f;
		/** What moves when it opens (most things: nothing). */
		std::vector<FPart> Parts;

		std::string Prop(const std::string& Key, const std::string& Default = std::string()) const
		{
			const auto It = Props.find(Key);
			return It == Props.end() ? Default : It->second;
		}
		float PropF(const std::string& Key, float Default) const
		{
			const auto It = Props.find(Key);
			if (It == Props.end() || It->second.empty())
			{
				return Default;
			}
			char* End = nullptr;
			const double V = std::strtod(It->second.c_str(), &End);
			return End == It->second.c_str() ? Default : (float)V;
		}
	};

	struct FGood
	{
		std::string Item;
		int Price = 0;
		int Count = 1;
	};

	/** What the rules ask the game about the hero and the town. */
	struct FAsk
	{
		int Money = 0;
		/** Developer mode (interiors.open_all_hours): open hours, days and staff are not asked. */
		bool bOpenAll = false;
		std::function<int(const std::string& /*Item*/)> ItemCount;
		std::function<bool(const std::string& /*Plot*/, const std::string& /*Role*/)> StaffOnShift;
		/** A tournament match (FCups::MatchAt): the game is played whatever today's count of games is. */
		bool bFreeGame = false;
	};

	enum class EVerdict : uint8_t
	{
		Ok,
		Closed,
		NoMoney,
		NeedsItem,
		NoStaff,
		DailyDone,
		/** A townsperson holds the seat or bed (ClaimThing). */
		Taken,
		Unknown,
	};

	inline const char* VerdictName(EVerdict V)
	{
		switch (V)
		{
		case EVerdict::Ok: return "ok";
		case EVerdict::Closed: return "closed";
		case EVerdict::NoMoney: return "no_money";
		case EVerdict::NeedsItem: return "needs_item";
		case EVerdict::NoStaff: return "no_staff";
		case EVerdict::DailyDone: return "daily_done";
		case EVerdict::Taken: return "taken";
		default: return "unknown";
		}
	}

	/** The string key that tells the hero why an act was refused (city.act.<verdict>). */
	inline std::string RefusalKey(EVerdict V)
	{
		return V == EVerdict::Ok ? std::string() : std::string("city.act.") + VerdictName(V);
	}

	/** What running an act did; the game carries it out. */
	struct FOutcome
	{
		EVerdict Verdict = EVerdict::Unknown;
		int Thing = -1;
		int Act = -1;
		/** The line key shown now (empty: none), and the page title key (may be empty). */
		std::string Line;
		std::string Title;
		/** How many lines the act has (the page shows "next" while there are more to read this time). */
		int NumLines = 0;
		int Minutes = 0;
		int Price = 0;
		/** Roubles earned: the "pay" of the line shown (a small job; never on a closed thing's words). */
		int Pay = 0;
		bool bFade = false;
		std::vector<std::pair<std::string, int>> Give;
		std::string Event;
		std::string Target;
		std::string Pose;
		std::string Sound;
		std::string Shop;
		std::string Screen;
		std::string Open;
		/** The first use of anything in this plot today: report "visit" with the plot id. */
		bool bFirstVisitToday = false;
		/** The plot is closed and the thing did its closed act (no visit, no stamp). */
		bool bClosed = false;
		/** Stamps got for the first time by this run ("set/piece"). */
		std::vector<std::string> NewStamps;
		/** The act's mini-game starts (index into FModel::Games; -1: none, the line shows as usual). */
		int Game = -1;
		/** The reading view opens on this text (index into FModel::Texts; -1: none): no line, no act minutes (each page has its own). */
		int Text = -1;
		/** A bed of a "sleep" act: the hero chooses the hour he wakes at (FModel::SleepDefaultHour, SleepStep). */
		bool bSleep = false;
		std::string Plot;
		/** For the refusal line: the price or the item needed. */
		int NeedMoney = 0;
		std::string NeedItem;
	};

	/** What a finished procedure gives (FModel::FinishProc): the act's run, the result line, the numbers measured. */
	struct FProcEnd
	{
		FOutcome Run;
		/** good 0, fair 1, poor 2. */
		int Result = 0;
		std::string Line;
		std::vector<std::string> Args;
		std::vector<std::string> NewStamps;
		FVitals Vitals;
		FVitals First;
	};


	/** Parses a weekday list: "", "daily", "mon-sun", "tue-sun", "fri-mon", "mon,wed,fri", "sat-sun". Bit 0 = Monday. */
	inline uint8_t ParseDays(const std::string& Text)
	{
		static const char* const Names[7] = { "mon", "tue", "wed", "thu", "fri", "sat", "sun" };
		if (Text.empty() || Text == "daily" || Text == "all" || Text == "every")
		{
			return 0x7F;
		}
		auto DayOf = [](const std::string& W) -> int
		{
			for (int I = 0; I < 7; ++I)
			{
				if (W.compare(0, 3, Names[I]) == 0)
				{
					return I;
				}
			}
			return -1;
		};
		uint8_t Mask = 0;
		size_t Start = 0;
		while (Start <= Text.size())
		{
			size_t Comma = Text.find(',', Start);
			if (Comma == std::string::npos)
			{
				Comma = Text.size();
			}
			const std::string Part = Text.substr(Start, Comma - Start);
			const size_t Dash = Part.find('-');
			if (Dash == std::string::npos)
			{
				const int D = DayOf(Part);
				if (D >= 0)
				{
					Mask = (uint8_t)(Mask | (1u << D));
				}
			}
			else
			{
				const int A = DayOf(Part.substr(0, Dash));
				const int B = DayOf(Part.substr(Dash + 1));
				if (A >= 0 && B >= 0)
				{
					for (int D = A, Steps = 0; Steps < 7; D = (D + 1) % 7, ++Steps)
					{
						Mask = (uint8_t)(Mask | (1u << D));
						if (D == B)
						{
							break;
						}
					}
				}
			}
			Start = Comma + 1;
		}
		return Mask ? Mask : (uint8_t)0x7F;
	}

	/** A seat's or bed's surface over its own floor (m): the "height" prop when it is plausible, else the usual one. Some
	 *  exports gave the height over the building's base (6..33 m): sitting there would put the seat's frame metres under the
	 *  floor, and standing up drops the hero through it. */
	constexpr float MinSeatHeight = 0.05f;
	constexpr float MaxSeatHeight = 1.2f;

	/** The bytes of a UTF-8 character starting with Lead. */
	inline int Utf8Len(unsigned char Lead)
	{
		return Lead < 0x80 ? 1 : (Lead >> 5) == 0x6 ? 2 : (Lead >> 4) == 0xE ? 3 : (Lead >> 3) == 0x1E ? 4 : 1;
	}

	/**
	 * A line cut into subtitles for a screen (a film, a play, a TV programme): at the ends of sentences (". ", "! ", "? ",
	 * "… ", a closing quote after them, and the Japanese "。！？" with a closing bracket after them), a piece shorter than
	 * 10 bytes joined to its neighbour, then the shortest neighbours joined until there are at most MaxParts. UTF-8 in and out.
	 */
	inline std::vector<std::string> Subtitles(const std::string& Text, int MaxParts)
	{
		std::vector<std::string> Parts;
		// Japanese runs on without a space
		auto Joiner = [](const std::string& Prev) -> std::string
		{
			const size_t N = Prev.size();
			const bool bCjk = N >= 3 && ((unsigned char)Prev[N - 3] == 0xE3 || (unsigned char)Prev[N - 3] == 0xEF);
			return bCjk ? std::string() : std::string(" ");
		};
		auto IsCloser = [&Text](size_t I, size_t& Len) -> bool
		{
			const unsigned char C = (unsigned char)Text[I];
			if (C == '"' || C == ')' || C == '\'')
			{
				Len = 1;
				return true;
			}
			// » (C2 BB), ” (E2 80 9D), 」 (E3 80 8D), 』 (E3 80 8F)
			if (C == 0xC2 && I + 1 < Text.size() && (unsigned char)Text[I + 1] == 0xBB)
			{
				Len = 2;
				return true;
			}
			if (I + 2 < Text.size() && ((C == 0xE2 && (unsigned char)Text[I + 1] == 0x80 && (unsigned char)Text[I + 2] == 0x9D)
				|| (C == 0xE3 && (unsigned char)Text[I + 1] == 0x80 && ((unsigned char)Text[I + 2] == 0x8D || (unsigned char)Text[I + 2] == 0x8F))))
			{
				Len = 3;
				return true;
			}
			return false;
		};
		std::string Cur;
		size_t I = 0;
		while (I < Text.size())
		{
			const unsigned char C = (unsigned char)Text[I];
			const int Len = Utf8Len(C);
			Cur.append(Text, I, (size_t)Len);
			I += (size_t)Len;
			const bool bLatinEnd = C == '.' || C == '!' || C == '?';
			const bool bEllipsis = Len == 3 && C == 0xE2 && (unsigned char)Text[I - 2] == 0x80 && (unsigned char)Text[I - 1] == 0xA6;
			const bool bCjkEnd = Len == 3 && ((C == 0xE3 && (unsigned char)Text[I - 2] == 0x80 && (unsigned char)Text[I - 1] == 0x82)
				|| (C == 0xEF && (unsigned char)Text[I - 2] == 0xBC && ((unsigned char)Text[I - 1] == 0x81 || (unsigned char)Text[I - 1] == 0x9F)));
			if (!bLatinEnd && !bEllipsis && !bCjkEnd)
			{
				continue;
			}
			// more of the same mark ("?!", "...") and closing quotes stay with the sentence
			size_t CloserLen = 0;
			while (I < Text.size() && (Text[I] == '.' || Text[I] == '!' || Text[I] == '?' || IsCloser(I, CloserLen)))
			{
				const size_t Step = (Text[I] == '.' || Text[I] == '!' || Text[I] == '?') ? 1 : CloserLen;
				Cur.append(Text, I, Step);
				I += Step;
			}
			if (bCjkEnd || I >= Text.size() || Text[I] == ' ')
			{
				while (I < Text.size() && Text[I] == ' ')
				{
					++I;
				}
				Parts.push_back(Cur);
				Cur.clear();
			}
		}
		if (!Cur.empty())
		{
			Parts.push_back(Cur);
		}
		// a piece too short to stand alone ("No.", "Me too") goes with its neighbour
		for (size_t P = 0; P < Parts.size() && Parts.size() > 1;)
		{
			if (Parts[P].size() >= 10)
			{
				++P;
				continue;
			}
			if (P > 0)
			{
				Parts[P - 1] += Joiner(Parts[P - 1]) + Parts[P];
			}
			else
			{
				Parts[1] = Parts[0] + Joiner(Parts[0]) + Parts[1];
			}
			Parts.erase(Parts.begin() + (long)P);
		}
		const size_t Cap = (size_t)(MaxParts > 0 ? MaxParts : 1);
		while (Parts.size() > Cap)
		{
			size_t Best = 0;
			for (size_t P = 1; P + 1 < Parts.size(); ++P)
			{
				if (Parts[P].size() + Parts[P + 1].size() < Parts[Best].size() + Parts[Best + 1].size())
				{
					Best = P;
				}
			}
			Parts[Best] += Joiner(Parts[Best]) + Parts[Best + 1];
			Parts.erase(Parts.begin() + (long)Best + 1);
		}
		return Parts;
	}

	class FModel
	{
	public:
		std::vector<FThing> Things;
		std::vector<FAct> Acts;
		std::map<std::string, std::vector<FGood>> Shops;
		/** The collections of the data ("collections" of interiors.json), in their order. */
		std::vector<FCollection> Collections;
		/** The acts' mini-games (FAct::Game) and the regulars who play them ("regulars" of interiors.json, in id order). */
		std::vector<FGameDef> Games;
		/** The acts' procedures (FAct::Proc; docs/sanatorium_procedures.md). */
		std::vector<FProcDef> Procs;
		std::vector<FRegular> Regulars;
		/** The texts of the reading view ("texts" of interiors.json), in the file's order. */
		std::vector<FReadText> Texts;
		/** The staff talk's topics ("topics" of interiors.json) and the room tones ("tones"), in the file's order. */
		std::vector<FTopic> Topics;
		std::vector<FTone> Tones;
		/** The stays ("stays" of interiors.json). */
		std::vector<FStayDef> Stays;
		/** The topics every counter with staff talk offers (FTopic::bEverywhere), indices into Topics. */
		std::vector<int> Everywhere;
		/** The most topics a chooser offers at once. */
		static constexpr int MaxTopics = 8;
		/** The most lines an answer has. */
		static constexpr int MaxAnswerLines = 6;

		/** Grid cell size (cm): reach is a few metres, so a pick reads 3x3 cells. */
		static constexpr double CellCm = 400.0;

		/** Reads interiors.json; false (and Error) when it is not JSON. Replaces everything; the saved state is kept. */
		bool Load(const std::string& Text, std::string& Error)
		{
			Things.clear();
			Acts.clear();
			Shops.clear();
			Collections.clear();
			Games.clear();
			Procs.clear();
			Regulars.clear();
			Texts.clear();
			TextIndex.clear();
			Topics.clear();
			TopicIndex.clear();
			Everywhere.clear();
			Tones.clear();
			ToneIndex.clear();
			PlotTone.clear();
			Stays.clear();
			ActIndex.clear();
			ThingIndex.clear();
			Grid.clear();
			PlotThings.clear();
			HeldBy.clear();
			LyudJson::FValue Root;
			if (!LyudJson::Parse(Text, Root, Error))
			{
				return false;
			}
			if (Root.Type != LyudJson::FValue::Object)
			{
				Error = "interiors: the root is not an object";
				return false;
			}
			for (const auto& Field : Root["texts"].Fields)
			{
				FReadText T = ReadTextDef(Field.first, Field.second);
				if (!T.Pages.empty() && TextIndex.count(T.Id) == 0)
				{
					TextIndex[T.Id] = (int)Texts.size();
					Texts.push_back(std::move(T));
				}
			}
			for (const auto& Field : Root["topics"].Fields)
			{
				FTopic T = ReadTopic(Field.first, Field.second);
				if (!T.Lines.empty() && TopicIndex.count(T.Id) == 0)
				{
					TopicIndex[T.Id] = (int)Topics.size();
					if (T.bEverywhere)
					{
						Everywhere.push_back((int)Topics.size());
					}
					Topics.push_back(std::move(T));
				}
			}
			ReadTones(Root["tones"], Root["plot_tones"]);
			for (const auto& Field : Root["acts"].Fields)
			{
				FAct A = ReadAct(Field.first, Field.second);
				ReadTopicList(Field.second["topics"], A.Topics);
				// "read": {"texts": [ids], "rotate": "use" | "daily"}: an id the file does not have is left out
				const LyudJson::FValue& Read = Field.second["read"];
				for (const LyudJson::FValue& Id : Read["texts"].Items)
				{
					const int Found = FindText(Id.S());
					if (Found >= 0)
					{
						A.Texts.push_back(Found);
					}
				}
				A.bReadDaily = Read["rotate"].S() == "daily";
				const LyudJson::FValue& GameField = Field.second["game"];
				if (GameField.Type == LyudJson::FValue::Object)
				{
					FGameDef Def = ReadGame(GameField);
					if (Def.Type != EGameType::None)
					{
						A.Game = (int)Games.size();
						Games.push_back(std::move(Def));
					}
				}
				const LyudJson::FValue& ProcField = Field.second["proc"];
				if (ProcField.Type == LyudJson::FValue::Object)
				{
					FProcDef Def = ReadProc(Field.first, ProcField);
					if (!Def.Steps.empty())
					{
						A.Proc = (int)Procs.size();
						Procs.push_back(std::move(Def));
					}
				}
				ActIndex[A.Id] = (int)Acts.size();
				Acts.push_back(std::move(A));
			}
			for (const auto& Field : Root["acts"].Fields)
			{
				const auto Self = ActIndex.find(Field.first);
				const auto NoStay = ActIndex.find(Field.second["no_stay"].S());
				if (Self != ActIndex.end() && NoStay != ActIndex.end() && NoStay->second != Self->second)
				{
					Acts[(size_t)Self->second].NoStayAct = NoStay->second;
				}
				const auto NoFlag = ActIndex.find(Field.second["no_flag"].S());
				if (Self != ActIndex.end() && NoFlag != ActIndex.end() && NoFlag->second != Self->second)
				{
					Acts[(size_t)Self->second].NoFlagAct = NoFlag->second;
				}
			}
			for (const auto& Field : Root["stays"].Fields)
			{
				FStayDef D;
				D.Id = Field.first;
				D.Plot = Field.second["plot"].S();
				const LyudJson::FValue& Curfew = Field.second["curfew"];
				const auto CurfewAct = ActIndex.find(Field.second["act"].S());
				if (Curfew.Type == LyudJson::FValue::Array && Curfew.Size() >= 2 && CurfewAct != ActIndex.end())
				{
					D.CurfewFrom = Curfew[0].F(23.f);
					D.CurfewTo = Curfew[1].F(6.f);
					D.CurfewAct = CurfewAct->second;
				}
				for (const LyudJson::FValue& Id : Field.second["allow"].Items)
				{
					D.Allow.insert(Id.S());
				}
				if (!D.Id.empty() && FindStayDef(D.Id) == nullptr)
				{
					Stays.push_back(std::move(D));
				}
			}
			for (const auto& Field : Root["regulars"].Fields)
			{
				Regulars.push_back(ReadRegular(Field.first, Field.second));
			}
			for (const auto& Field : Root["shops"].Fields)
			{
				std::vector<FGood>& Goods = Shops[Field.first];
				const LyudJson::FValue& List = Field.second.Type == LyudJson::FValue::Object ? Field.second["goods"] : Field.second;
				for (const LyudJson::FValue& G : List.Items)
				{
					FGood Good;
					Good.Item = G["item"].S();
					Good.Price = G["price"].I(0);
					Good.Count = G["count"].I(1);
					if (!Good.Item.empty())
					{
						Goods.push_back(Good);
					}
				}
			}
			for (const auto& Field : Root["collections"].Fields)
			{
				FCollection C;
				C.Id = Field.first;
				C.Title = Field.second["title"].S();
				for (const LyudJson::FValue& P : Field.second["pieces"].Items)
				{
					if (P.Type == LyudJson::FValue::String && !P.Str.empty())
					{
						C.Pieces.push_back(P.Str);
					}
				}
				for (const LyudJson::FValue& P : Field.second["bonus"].Items)
				{
					if (P.Type == LyudJson::FValue::String && std::find(C.Pieces.begin(), C.Pieces.end(), P.Str) != C.Pieces.end())
					{
						C.Bonus.push_back(P.Str);
					}
				}
				// the pieces' names, clues and places, kept in step with the pieces ("" where the data has none)
				for (const char* PerPiece : { "names", "hints", "where" })
				{
					std::vector<std::string>& Into = PerPiece[0] == 'n' ? C.Names : PerPiece[0] == 'h' ? C.Hints : C.Where;
					const LyudJson::FValue& List = Field.second[PerPiece];
					if (List.Items.empty())
					{
						continue;
					}
					for (size_t PieceAt = 0; PieceAt < C.Pieces.size(); ++PieceAt)
					{
						const LyudJson::FValue* Item = PieceAt < List.Items.size() ? &List.Items[PieceAt] : nullptr;
						Into.push_back(Item && Item->Type == LyudJson::FValue::String ? Item->Str : std::string());
					}
				}
				const LyudJson::FValue& Rw = Field.second["reward"];
				C.Reward.Name = Rw["name"].S();
				C.Reward.Note = Rw["note"].S();
				C.Reward.Pay = std::max(0, Rw["pay"].I(0));
				C.Reward.Item = Rw["item"].S();
				C.Reward.Count = std::max(1, Rw["count"].I(1));
				C.Reward.ItemFrom = Rw["item_from"].S();
				C.Reward.Like = Rw["like"].S();
				C.Reward.Free = Rw["free"].S();
				C.Reward.Days = std::max(0, Rw["days"].I(0));
				Collections.push_back(std::move(C));
			}
			for (const LyudJson::FValue& T : Root["things"].Items)
			{
				FThing Th;
				Th.Id = T["id"].S();
				if (Th.Id.empty() || ThingIndex.count(Th.Id))
				{
					continue;
				}
				Th.Plot = T["plot"].S();
				if (Th.Plot.empty())
				{
					const size_t Slash = Th.Id.find('/');
					Th.Plot = Slash == std::string::npos ? std::string() : Th.Id.substr(0, Slash);
				}
				Th.Kind = T["kind"].S("board");
				const LyudJson::FValue& Ue = T["ue"];
				Th.At.X = Ue[0].Num;
				Th.At.Y = Ue[1].Num;
				Th.At.Z = Ue[2].Num;
				Th.Yaw = T["yaw"].F(0.f);
				for (const auto& P : T["props"].Fields)
				{
					Th.Props[P.first] = ScalarText(P.second);
				}
				const LyudJson::FValue& Hours = T["hours"];
				if (Hours.Type == LyudJson::FValue::Array && Hours.Size() >= 2)
				{
					Th.bHours = true;
					Th.Open = Hours[0].F(0.f);
					Th.Close = Hours[1].F(24.f);
				}
				Th.Days = ParseDays(T["days"].S());
				for (const LyudJson::FValue& M : T["months"].Items)
				{
					const int Month = M.I(0);
					if (Month >= 1 && Month <= 12)
					{
						Th.Months |= (uint16_t)(1u << (Month - 1));
					}
				}
				Th.Broken = std::min(1.f, std::max(0.f, T["broken"].F(0.f)));
				Th.BrokenSeed = Th.Broken > 0.f ? Fnv32(Th.Plot + "/broken@") : 0u;
				const std::string ActId = T["act"].S();
				const auto Found = ActIndex.find(ActId);
				Th.Act = ActId.empty() || Found == ActIndex.end() ? DefaultAct(Th) : Found->second;
				const auto Closed = ActIndex.find(T["closed"].S());
				Th.ClosedAct = Closed == ActIndex.end() ? -1 : Closed->second;
				Th.Collect = T["collect"].S();
				ReadTopicList(T["topics"], Th.Topics);
				Th.bOneWay = T["oneway"].Type == LyudJson::FValue::Bool ? T["oneway"].B : T["oneway"].I(0) != 0;
				const LyudJson::FValue& Spot = T["seat"];
				if (Spot.Type == LyudJson::FValue::Array && Spot.Size() >= 5)
				{
					Th.bSeatSpot = true;
					Th.SeatAt.X = Spot[0].Num;
					Th.SeatAt.Y = Spot[1].Num;
					Th.SeatAt.Z = Spot[2].Num;
					Th.SeatYaw = Spot[3].F(0.f);
					const float H = Spot[4].F(0.45f);
					Th.SeatHeightM = H >= MinSeatHeight && H <= MaxSeatHeight ? H : 0.45f;
				}
				if (T["floors"].Type == LyudJson::FValue::Array)
				{
					LiftPending.push_back(std::make_pair((int)Things.size(), &T["floors"]));
				}
				ReadParts(T["parts"], Th.Parts);
				ThingIndex[Th.Id] = (int)Things.size();
				Things.push_back(std::move(Th));
			}
			// the storey links, once every thing is known: "to" is a thing id ("<plot>/<id>"), or an id in the door's own plot
			for (const std::pair<int, const LyudJson::FValue*>& Pending : LiftPending)
			{
				FThing& Door = Things[(size_t)Pending.first];
				for (const LyudJson::FValue& F : Pending.second->Items)
				{
					FFloor Stop;
					Stop.Key = F["k"].S();
					Stop.To = FindLiftTarget(Door.Plot, F["to"].S());
					if (Stop.To >= 0 && Stop.To != Pending.first && (int)Door.Floors.size() < MaxFloors)
					{
						Door.Floors.push_back(Stop);
					}
				}
			}
			LiftPending.clear();
			BuildGrid();
			HeldBy.assign(Things.size(), 0);
			for (int I = 0; I < (int)Things.size(); ++I)
			{
				PlotThings[Things[(size_t)I].Plot].push_back(I);
			}
			return true;
		}

		/** At most this many moving parts a thing (a wardrobe has two leaves). */
		static constexpr size_t MaxParts = 6;
		/** A thing's "parts" (tools/city/interiors.py part_record): a part without a type, a motion or a sane amount is left out. */
		static void ReadParts(const LyudJson::FValue& In, std::vector<FPart>& Out)
		{
			for (const LyudJson::FValue& P : In.Items)
			{
				FPart Part;
				Part.Type = P["type"].S();
				const LyudJson::FValue& Ue = P["ue"];
				if (Part.Type.empty() || Ue.Type != LyudJson::FValue::Array || Ue.Size() < 3 || Out.size() >= MaxParts)
				{
					continue;
				}
				Part.At.X = Ue[0].Num;
				Part.At.Y = Ue[1].Num;
				Part.At.Z = Ue[2].Num;
				Part.Yaw = P["yaw"].F(0.f);
				if (P["swing"].Type == LyudJson::FValue::Number)
				{
					Part.Motion = FPart::Swing;
					Part.Amount = P["swing"].F(0.f);
				}
				else if (P["tilt"].Type == LyudJson::FValue::Number)
				{
					Part.Motion = FPart::Tilt;
					Part.Amount = P["tilt"].F(0.f);
				}
				else if (P["slide"].Type == LyudJson::FValue::Number)
				{
					Part.Motion = FPart::Slide;
					Part.Amount = P["slide"].F(0.f);
				}
				const float Limit = Part.Motion == FPart::Slide ? 120.f : 180.f;
				if (std::fabs(Part.Amount) < 0.01f || std::fabs(Part.Amount) > Limit)
				{
					continue;
				}
				const LyudJson::FValue& G = P["grip"];
				if (G.Type == LyudJson::FValue::Array && G.Size() >= 3)
				{
					Part.bGrip = true;
					Part.Grip.X = G[0].Num;
					Part.Grip.Y = G[1].Num;
					Part.Grip.Z = G[2].Num;
				}
				Out.push_back(std::move(Part));
			}
		}

		/** Where the hand takes Thing: its first part's grip; false when it has none. */
		bool PartGrip(int Thing, FVec& Out) const
		{
			if (Thing < 0 || Thing >= (int)Things.size())
			{
				return false;
			}
			for (const FPart& P : Things[(size_t)Thing].Parts)
			{
				if (P.bGrip)
				{
					Out = P.Grip;
					return true;
				}
			}
			return false;
		}

		int FindThing(const std::string& Id) const
		{
			const auto It = ThingIndex.find(Id);
			return It == ThingIndex.end() ? -1 : It->second;
		}
		int FindAct(const std::string& Id) const
		{
			const auto It = ActIndex.find(Id);
			return It == ActIndex.end() ? -1 : It->second;
		}
		const std::vector<FGood>* FindShop(const std::string& Id) const
		{
			const auto It = Shops.find(Id);
			return It == Shops.end() ? nullptr : &It->second;
		}
		const FAct* ActOf(int Thing) const
		{
			return Thing >= 0 && Thing < (int)Things.size() && Things[Thing].Act >= 0 ? &Acts[Things[Thing].Act] : nullptr;
		}

		/** The box round all things (cm); empty model: false. */
		bool Bounds(FVec& Min, FVec& Max) const
		{
			if (Things.empty())
			{
				return false;
			}
			Min = BoxMin;
			Max = BoxMax;
			return true;
		}
		/** Is P within Margin (cm) of the box round all things? (Outside: the game does nothing at all.) */
		bool InBounds(const FVec& P, double Margin) const
		{
			return !Things.empty() && P.X >= BoxMin.X - Margin && P.X <= BoxMax.X + Margin && P.Y >= BoxMin.Y - Margin
				&& P.Y <= BoxMax.Y + Margin && P.Z >= BoxMin.Z - Margin && P.Z <= BoxMax.Z + Margin;
		}

		/**
		 * The things in view from Eye along Dir (unit) within Reach (cm), best first, into Out (at most MaxOut); returns how
		 * many. A thing must be in front, close to the line of sight (more slack near and for big things) and on about the
		 * eye's floor. Reads only the grid cells round the eye; allocates nothing.
		 */
		int Pick(const FVec& Eye, const FVec& Dir, double Reach, int* Out, int MaxOut) const
		{
			if (Things.empty() || MaxOut <= 0)
			{
				return 0;
			}
			const int Cells = (int)std::ceil(Reach / CellCm);
			const long long CX = CellOf(Eye.X), CY = CellOf(Eye.Y);
			int Num = 0;
			double Scores[8];
			const int Cap = MaxOut < 8 ? MaxOut : 8;
			for (long long GX = CX - Cells; GX <= CX + Cells; ++GX)
			{
				for (long long GY = CY - Cells; GY <= CY + Cells; ++GY)
				{
					const auto Cell = Grid.find(Key(GX, GY));
					if (Cell == Grid.end())
					{
						continue;
					}
					for (const int I : Cell->second)
					{
						double Score = 0.0;
						if (!Score1(Things[I], Eye, Dir, Reach, Score))
						{
							continue;
						}
						// insert into the short sorted list
						int Slot = Num < Cap ? Num : Cap;
						while (Slot > 0 && Scores[Slot - 1] > Score)
						{
							if (Slot < Cap)
							{
								Scores[Slot] = Scores[Slot - 1];
								Out[Slot] = Out[Slot - 1];
							}
							--Slot;
						}
						if (Slot < Cap)
						{
							Scores[Slot] = Score;
							Out[Slot] = I;
							if (Num < Cap)
							{
								++Num;
							}
						}
					}
				}
			}
			return Num;
		}

		/** The N nearest things to P (console lists; allocates). Pairs of (thing, distance cm). */
		std::vector<std::pair<int, double>> Nearest(const FVec& P, int N) const
		{
			std::vector<std::pair<int, double>> All;
			All.reserve(Things.size());
			for (int I = 0; I < (int)Things.size(); ++I)
			{
				All.emplace_back(I, Dist(Things[I].At, P));
			}
			const size_t Keep = std::min(All.size(), (size_t)(N > 0 ? N : 0));
			std::partial_sort(All.begin(), All.begin() + (long)Keep, All.end(),
				[](const std::pair<int, double>& A, const std::pair<int, double>& B) { return A.second < B.second; });
			All.resize(Keep);
			return All;
		}

		/** Game minutes from Hour (0..24) to the next o'clock Until (0..23); a whole day when it is that hour already. */
		static int MinutesUntil(float Hour, int Until)
		{
			int M = (int)std::lround((Until - Hour) * 60.f) % (24 * 60);
			return M <= 0 ? M + 24 * 60 : M;
		}

		/** Is Thing's plot shut now (its open hours and days; developer mode's open-all: never)? */
		bool IsShut(int Thing, const FWhen& When, bool bOpenAll) const
		{
			if (Thing < 0 || Thing >= (int)Things.size() || bOpenAll)
			{
				return false;
			}
			const FThing& T = Things[Thing];
			if (T.Months != 0 && When.MonthDay >= 100 && !(T.Months & (1u << ((When.MonthDay / 100 - 1) % 12))))
			{
				return true;     // out of its season
			}
			if (T.Broken > 0.f && DayDie(T.BrokenSeed, When.Day) < T.Broken)
			{
				return true;     // broken today (its building shows the sign)
			}
			return T.bHours && (!(T.Days & (1u << (When.Weekday % 7))) || !InHours(When.Hour, T.Open, T.Close));
		}

		/** Is Thing broken today (a rule's "broken": the die of the day under its share)? */
		bool IsBroken(int Thing, const FWhen& When) const
		{
			return Thing >= 0 && Thing < (int)Things.size() && Things[(size_t)Thing].Broken > 0.f
				&& DayDie(Things[(size_t)Thing].BrokenSeed, When.Day) < Things[(size_t)Thing].Broken;
		}

		/** The act Thing does now: its closed act while its plot is shut (if it has one), else its own; -1 none. */
		int ActIndexNow(int Thing, const FWhen& When, bool bOpenAll) const
		{
			if (Thing < 0 || Thing >= (int)Things.size())
			{
				return -1;
			}
			const FThing& T = Things[Thing];
			if (T.ClosedAct >= 0 && IsShut(Thing, When, bOpenAll))
			{
				return T.ClosedAct;
			}
			if (T.Act < 0 || T.Act >= (int)Acts.size())
			{
				return T.Act;
			}
			// a stay's acts without the stay, and the stay's curfew (a voucher's holder off to bed): words only
			const FAct& A = Acts[(size_t)T.Act];
			if (!A.NeedsStay.empty() && A.NoStayAct >= 0 && !OnStay(A.NeedsStay, When.Since))
			{
				return A.NoStayAct;
			}
			// an act behind a flag (the launch to the ship only while she boards): its words instead
			if (!A.Flags.empty() && A.NoFlagAct >= 0 && !FLine::FlagsHold(A.Flags, &Flags))
			{
				return A.NoFlagAct;
			}
			if (!bOpenAll && !Stays.empty() && A.Pose != "lie" && A.StayDays == 0)
			{
				for (const FStayDef& D : Stays)
				{
					if (D.CurfewAct >= 0 && D.Plot == T.Plot && InHours(When.Hour, D.CurfewFrom, D.CurfewTo) && D.Allow.count(A.Id) == 0
						&& OnStay(D.Id, When.Since))
					{
						return D.CurfewAct;
					}
				}
			}
			return T.Act;
		}

		/** Does Thing's act Index only show words (its closed act, or a stay's no_stay / curfew act made from a line key: target
		 *  "closed")? A no_stay act that is a real act (a voucher sold to those without one) runs in full. */
		bool IsWordsOnly(int Thing, int Index) const
		{
			const FThing& T = Things[(size_t)Thing];
			if (Index != T.Act && T.Act >= 0 && T.Act < (int)Acts.size() && Index == Acts[(size_t)T.Act].NoFlagAct)
			{
				return true;     // a "no_flag" act: always words only
			}
			return Index != T.Act && (Index == T.ClosedAct || Index < 0 || Index >= (int)Acts.size() || Acts[(size_t)Index].Target == "closed");
		}

		// --- stays (docs/city_interiors.md "Stays"): a sanatorium's voucher for some days

		const FStayDef* FindStayDef(const std::string& Id) const
		{
			for (const FStayDef& D : Stays)
			{
				if (D.Id == Id)
				{
					return &D;
				}
			}
			return nullptr;
		}
		/** Is the hero on that stay on this day (days since the game began)? */
		bool OnStay(const std::string& Id, long long Since) const
		{
			const auto It = StayUntil.find(Id);
			return It != StayUntil.end() && It->second > Since;
		}
		/** The days of the stay left from this one on, today included (0: not on it). */
		int StayDaysLeft(const std::string& Id, long long Since) const
		{
			const auto It = StayUntil.find(Id);
			return It == StayUntil.end() || It->second <= Since ? 0 : (int)std::min<long long>(It->second - Since, 1000);
		}
		/** Puts the hero on a stay for Days from Since on (added to the days left of one he is on); Days <= 0 ends it. */
		void StartStay(const std::string& Id, int Days, long long Since)
		{
			if (Id.empty())
			{
				return;
			}
			if (Days <= 0)
			{
				StayUntil.erase(Id);
				return;
			}
			long long& Until = StayUntil[Id];
			Until = std::max(Until, Since) + Days;
		}
		const std::map<std::string, long long>& GetStays() const { return StayUntil; }

		// --- the game's flags and named waits (the cruise: ULyudCruise sets them; never saved, the game sets them again)

		/** Sets or clears a flag the "flag" conditions of lines, topics and acts ask about; true when it changed. */
		bool SetFlag(const std::string& Name, bool bOn)
		{
			if (Name.empty())
			{
				return false;
			}
			return bOn ? Flags.insert(Name).second : Flags.erase(Name) > 0;
		}
		bool HasFlag(const std::string& Name) const { return Flags.count(Name) > 0; }
		const std::set<std::string>& GetFlags() const { return Flags; }
		/** The minutes an act with "until": "<name>" lasts from now (0 or less: no such wait now, the act's own minutes pass). */
		void SetWaitMinutes(const std::string& Name, int Minutes)
		{
			if (Minutes > 0)
			{
				Waits[Name] = std::min(Minutes, 24 * 60);
			}
			else
			{
				Waits.erase(Name);
			}
		}
		int WaitMinutes(const std::string& Name) const
		{
			const auto It = Waits.find(Name);
			return It == Waits.end() ? 0 : It->second;
		}
		const FAct* ActNow(int Thing, const FWhen& When, bool bOpenAll) const
		{
			const int I = ActIndexNow(Thing, When, bOpenAll);
			return I >= 0 ? &Acts[(size_t)I] : nullptr;
		}

		/** May Thing's act (or its closed act) run now? No side effects (the prompt may ask this). */
		EVerdict Check(int Thing, const FWhen& When, const FAsk& Ask) const
		{
			const int Index = ActIndexNow(Thing, When, Ask.bOpenAll);
			if (Index < 0)
			{
				return EVerdict::Unknown;
			}
			const FAct* A = &Acts[(size_t)Index];
			const FThing& T = Things[Thing];
			if (IsWordsOnly(Thing, Index))
			{
				return EVerdict::Ok;     // the closed act (or a stay's words): only words, whenever
			}
			if (!A->bAnyHour && IsShut(Thing, When, Ask.bOpenAll))
			{
				return EVerdict::Closed;
			}
			if (!A->NeedsStay.empty() && !OnStay(A->NeedsStay, When.Since))
			{
				return EVerdict::Closed;
			}
			if (!A->Flags.empty() && !FLine::FlagsHold(A->Flags, &Flags))
			{
				return EVerdict::Closed;
			}
			if (!Ask.bOpenAll && !A->NeedsStaff.empty() && !(Ask.StaffOnShift && Ask.StaffOnShift(T.Plot, A->NeedsStaff)))
			{
				return EVerdict::NoStaff;
			}
			if ((A->Pose == "sit" || A->Pose == "lie") && Holder(Thing) != 0)
			{
				return EVerdict::Taken;
			}
			if (A->Daily > 0 && TodayCount(A->Id, When.Day) >= A->Daily)
			{
				return EVerdict::DailyDone;
			}
			if (!A->NeedsItem.empty() && !(Ask.ItemCount && Ask.ItemCount(A->NeedsItem) > 0))
			{
				return EVerdict::NeedsItem;
			}
			if (A->Price > 0 && Ask.Money < A->Price)
			{
				return EVerdict::NoMoney;
			}
			return EVerdict::Ok;
		}

		/** Runs Thing's act: checks it, and when it may run, counts it, turns its page and says what to do. */
		FOutcome Run(int Thing, const FWhen& When, const FAsk& Ask)
		{
			FOutcome O;
			O.Thing = Thing;
			O.Verdict = Check(Thing, When, Ask);
			const int Index = ActIndexNow(Thing, When, Ask.bOpenAll);
			if (Index < 0)
			{
				return O;
			}
			const FAct* A = &Acts[(size_t)Index];
			const FThing& T = Things[Thing];
			O.Act = Index;
			O.Plot = T.Plot;
			O.NeedMoney = A->Price;
			O.NeedItem = A->NeedsItem;
			O.bClosed = IsWordsOnly(Thing, Index);
			if (O.Verdict != EVerdict::Ok)
			{
				return O;
			}
			RollDay(When.Day);
			Today[A->Id] += 1;
			Uses[A->Id] += 1;
			if (!T.Plot.empty() && !O.bClosed)
			{
				long long& Last = Visited[T.Plot];
				O.bFirstVisitToday = Last != When.Day + 1;     // stored +1: 0 means never
				Last = When.Day + 1;
			}
			O.Title = A->Title;
			// a mini-game instead of the lines, while today's games last (then the act runs plainly: its lines tell of a game)
			const FGameDef* Def = !O.bClosed && A->Game >= 0 && A->Game < (int)Games.size() ? &Games[(size_t)A->Game] : nullptr;
			if (Def && (Ask.bFreeGame || Def->Daily <= 0 || TodayCount(GameCountKey(A->Id), When.Day) < Def->Daily))
			{
				Today[GameCountKey(A->Id)] += 1;
				O.Game = A->Game;
			}
			// the reading view instead of the lines: a text of the act's (in turn per use, or one a day)
			if (!O.bClosed && O.Game < 0 && !A->Texts.empty())
			{
				O.Text = PickText(PageIdOf(Thing, Index), *A, When);
			}
			const int Holding = O.Game >= 0 || O.Text >= 0 ? 0 : CountUsable(PageIdOf(Thing, Index), *A, When);
			// a daily board shows today's one; a shelf the pages that may be read now, one after another
			O.NumLines = A->bDaily ? (Holding > 0 ? 1 : 0) : Holding;
			if (Holding > 0)
			{
				O.Line = TakeLine(Thing, *A, When, &O.NewStamps, IsWordsOnly(Thing, Index) ? nullptr : &O.Pay);
			}
			// (a game's act stamps when the game is played out, FinishGame: E and Esc before the first move gave the try back
			// and kept the corner's stamp)
			if (!O.bClosed && O.Game < 0)
			{
				if (!IsLineStamp(A->Collect))
				{
					GiveStamp(A->Collect, &O.NewStamps);
				}
				GiveStamp(T.Collect, &O.NewStamps);
			}
			O.Minutes = A->Until >= 0 ? MinutesUntil(When.Hour, A->Until) : A->Minutes;
			if (!A->UntilName.empty())
			{
				const int Wait = WaitMinutes(A->UntilName);
				O.Minutes = Wait > 0 ? Wait : A->Minutes;
			}
			if (O.Text >= 0)
			{
				O.Minutes = 0;     // the pages take their own minutes as they are read
			}
			O.bSleep = A->bSleep && !O.bClosed;
			O.Price = A->Price;
			O.bFade = A->bFade;
			O.Give = A->Give;
			O.Event = A->Event.empty() ? std::string("do") : A->Event;
			O.Target = A->Target.empty() ? A->Id : A->Target;
			if (!O.bClosed)
			{
				Done.insert(O.Target);     // what the hero did ("did" lines: the staff know he saw the film)
				if (A->StayDays > 0)
				{
					StartStay(A->StayId, A->StayDays, When.Since);
				}
			}
			O.Pose = A->Pose;
			O.Sound = A->Sound;
			O.Shop = A->Shop;
			O.Screen = A->Screen;
			O.Open = O.bClosed ? std::string() : A->Open;
			return O;
		}

		/** The next page of Thing (the page panel's "next"): its line key, and the page turned (a daily act: today's line
		 *  again). Empty: no line may be shown now. A line's first-time stamps go into NewStamps (when given). */
		std::string NextLine(int Thing, const FWhen& When, std::vector<std::string>* NewStamps = nullptr, bool bOpenAll = false)
		{
			const int Index = ActIndexNow(Thing, When, bOpenAll);
			const FAct* A = Index >= 0 ? &Acts[(size_t)Index] : nullptr;
			if (!A || CountUsable(PageIdOf(Thing, Index), *A, When) == 0)
			{
				return std::string();
			}
			return TakeLine(Thing, *A, When, NewStamps);
		}

		/** How many of an act's lines may be shown now (Stamps: the collections the "have"/"count" lines ask; null none). */
		static int CountHolding(const FAct& A, const FWhen& When, const FStamps* InStamps = nullptr)
		{
			int N = 0;
			for (const FLine& L : A.Lines)
			{
				N += L.Holds(When, InStamps) ? 1 : 0;
			}
			return N;
		}

		/** The page a thing's act keeps (the thing's id; its closed act: "<id>#closed"). */
		std::string PageIdOf(int Thing, int Act) const
		{
			const FThing& T = Things[(size_t)Thing];
			if (Act < 0 || Act == T.Act)
			{
				return T.Id;
			}
			return Act == T.ClosedAct || Act >= (int)Acts.size() ? T.Id + "#closed" : T.Id + "#" + Acts[(size_t)Act].Id;
		}
		/** May this line be shown at this page now: its conditions hold and, a "once" line, it was not shown there yet. */
		bool Usable(const std::string& PageId, const FLine& L, const FWhen& When) const
		{
			return HoldsNow(L, When) && !(L.bOnce && OnceShown.count(PageId + "|" + L.Key));
		}
		/** Do a line's conditions hold now, the hero's stamps, texts read, deeds done and topics heard included? */
		bool HoldsNow(const FLine& L, const FWhen& When) const
		{
			return L.Holds(When, &Stamps, &ReadAt, &Done, &Heard, &StayUntil, &Flags);
		}

		// --- the staff talk (docs/city_interiors.md "Staff talk"): topics a counter's staff can be asked about besides the act

		int FindTopic(const std::string& Id) const
		{
			const auto It = TopicIndex.find(Id);
			return It == TopicIndex.end() ? -1 : It->second;
		}
		const FTopic* TopicAt(int Topic) const { return Topic >= 0 && Topic < (int)Topics.size() ? &Topics[(size_t)Topic] : nullptr; }
		/** Does Thing have topics at all (its act's or its own)? No allocation (the prompt may ask). */
		bool HasTopics(int Thing) const
		{
			const FAct* A = ActOf(Thing);
			return Thing >= 0 && Thing < (int)Things.size() && ((A && !A->Topics.empty()) || !Things[(size_t)Thing].Topics.empty());
		}
		/** Is the topic offered now: its conditions hold, a "once" topic not heard yet, and some answer line holds? */
		bool TopicOffered(int Topic, const FWhen& When) const
		{
			const FTopic* T = TopicAt(Topic);
			if (!T || !HoldsNow(T->When, When) || (T->bOnce && Heard.count(T->Id)))
			{
				return false;
			}
			const std::string Page = "topic:" + T->Id;
			for (const FLine& L : T->Lines)
			{
				if (Usable(Page, L, When))
				{
					return true;
				}
			}
			return false;
		}
		/** The topics Thing offers now (its act's, then its own; each once; at most MaxTopics), into Out; how many. Nothing while
		 *  its plot is shut and it only says its closed words. Allocates (asked when the chooser opens). */
		int TopicsNow(int Thing, const FWhen& When, std::vector<int>& Out, bool bOpenAll = false) const
		{
			Out.clear();
			const FAct* A = ActOf(Thing);
			if (!A || ActIndexNow(Thing, When, bOpenAll) != Things[(size_t)Thing].Act)
			{
				return 0;
			}
			auto Add = [this, &Out, &When](const std::vector<int>& From)
			{
				for (const int Topic : From)
				{
					if ((int)Out.size() < MaxTopics && std::find(Out.begin(), Out.end(), Topic) == Out.end() && TopicOffered(Topic, When))
					{
						Out.push_back(Topic);
					}
				}
			};
			Add(Everywhere);
			Add(A->Topics);
			Add(Things[(size_t)Thing].Topics);
			return (int)Out.size();
		}
		/** The role whose staff answer at Thing: its act's needs_staff, or "*" (anybody on shift at the plot). */
		std::string TalkRole(int Thing) const
		{
			const FAct* A = ActOf(Thing);
			return A && !A->NeedsStaff.empty() ? A->NeedsStaff : std::string("*");
		}
		/** May the hero talk at Thing now: the act would run (Check is ok, not its closed words), somebody of TalkRole is on
		 *  shift there (not asked in developer mode) and some topic is offered. The topics go into Out; how many (0: no talk). */
		int TalkReady(int Thing, const FWhen& When, const FAsk& Ask, std::vector<int>& Out) const
		{
			Out.clear();
			if (!HasTopics(Thing))
			{
				return 0;
			}
			// the staff still talk when the act itself is refused for the hero's own reasons (done today, no money, no item)
			const EVerdict Why = Check(Thing, When, Ask);
			if (Why != EVerdict::Ok && Why != EVerdict::DailyDone && Why != EVerdict::NoMoney && Why != EVerdict::NeedsItem)
			{
				return 0;
			}
			if (!Ask.bOpenAll && !(Ask.StaffOnShift && Ask.StaffOnShift(Things[(size_t)Thing].Plot, TalkRole(Thing))))
			{
				return 0;
			}
			return TopicsNow(Thing, When, Out, Ask.bOpenAll);
		}
		bool IsHeard(const std::string& TopicId) const { return Heard.count(TopicId) > 0; }
		const std::set<std::string>& GetHeard() const { return Heard; }
		/** The hero asks about Topic: every answer line that may be shown now (a "once" line then no more), heard (the first time:
		 *  its stamp), the quest event "ask"/<topic id>. */
		FTopicAnswer AskTopic(int Topic, const FWhen& When)
		{
			FTopicAnswer Out;
			const FTopic* T = TopicAt(Topic);
			if (!T)
			{
				return Out;
			}
			Out.Topic = Topic;
			Out.Target = T->Id;
			const std::string Page = "topic:" + T->Id;
			for (const FLine& L : T->Lines)
			{
				if ((int)Out.Lines.size() < MaxAnswerLines && Usable(Page, L, When))
				{
					Out.Lines.push_back(L.Key);
					if (L.bOnce)
					{
						OnceShown.insert(Page + "|" + L.Key);
					}
					GiveStamp(L.Collect, &Out.NewStamps);
				}
			}
			Out.bFirst = Heard.insert(T->Id).second;
			if (Out.bFirst)
			{
				GiveStamp(T->Collect, &Out.NewStamps);
			}
			return Out;
		}
		/** After a load: a "once" topic offered only at one quest stage ("quest": "<quest>.<stage>") that is heard while its quest
		 *  is still at that stage was heard before the gate existed, while the quest lagged (sand.discharge with all nine stamps):
		 *  hearing it at its stage moves the quest on, so it is unheard again to be said once more. Returns how many. */
		int UnhearStuckOnceTopics(const std::set<std::string>& QuestsNow)
		{
			int N = 0;
			for (const FTopic& T : Topics)
			{
				const std::string& Q = T.When.Quest;
				if (!T.bOnce || Q.empty() || Q[0] == '!' || Q.find('.') == std::string::npos
					|| (Q.size() >= 5 && Q.compare(Q.size() - 5, 5, ".done") == 0)
					|| !FLine::HasName(&QuestsNow, Q) || Heard.erase(T.Id) == 0)
				{
					continue;
				}
				++N;
				const std::string Page = "topic:" + T.Id + "|";
				for (auto It = OnceShown.begin(); It != OnceShown.end();)
				{
					It = It->compare(0, Page.size(), Page) == 0 ? OnceShown.erase(It) : std::next(It);
				}
			}
			return N;
		}
		/** Developer mode: every topic unheard again (and its "once" lines shown again). */
		void ForgetTopics()
		{
			Heard.clear();
			for (auto It = OnceShown.begin(); It != OnceShown.end();)
			{
				It = It->compare(0, 6, "topic:") == 0 ? OnceShown.erase(It) : std::next(It);
			}
		}
		/** The targets the hero has done ("did" lines). */
		bool HasDone(const std::string& Target) const { return Done.count(Target) > 0; }

		// --- lifts and storey links (docs/city_interiors.md "Lifts and storey links")

		static constexpr int MaxFloors = 9;
		/** How far in front of the arrival door the hero stands (cm), and how far under or over the door's point its floor
		 *  may be (cm): the door's point is somewhere between the floor and the lintel. */
		static constexpr double LiftStep = 60.0;
		static constexpr double LiftFloorBelow = 250.0;
		static constexpr double LiftFloorAbove = 50.0;

		bool IsLift(int Thing) const { return Thing >= 0 && Thing < (int)Things.size() && !Things[(size_t)Thing].Floors.empty(); }
		/** A storey link that is a lift car's door, not a stair, a ladder, a hatch or a gangway (the data says no more than
		 *  "a link"): a chooser of stops (two or more: only lifts have them), or a door whose own id says lift
		 *  (P-SERPENTINE/core0_lift, gallery_lift_0; the stairs are stair_*, ladder_*, *_hatch, *_gate). Stops of a link
		 *  (the arrival door) answer the same as the doors they are. */
		bool IsLiftCar(int Thing) const
		{
			if (!IsLift(Thing))
			{
				return false;
			}
			const FThing& T = Things[(size_t)Thing];
			const size_t Slash = T.Id.rfind('/');
			const std::string Short = Slash == std::string::npos ? T.Id : T.Id.substr(Slash + 1);
			return T.Floors.size() >= 2 || Short.find("lift") != std::string::npos;
		}
		/** A link's target by its data text: "<plot>/<id>" or "<id>" in Plot; -1 none. */
		int FindLiftTarget(const std::string& Plot, const std::string& To) const
		{
			if (To.empty())
			{
				return -1;
			}
			const int Local = Plot.empty() ? -1 : FindThing(Plot + "/" + To);
			return Local >= 0 ? Local : FindThing(To);
		}
		/** Where the hero may be put arriving at Dest (feet, z = the door's point; the game finds the floor under each and
		 *  tests his capsule there), the first that fits wins: 0.6 m straight in front, 1 m, then to the sides, then 1.4 m.
		 *  He faces away from the door (its yaw). How many went into Out. */
		int LiftSpots(int Dest, FVec* Out, int Max, float& OutYaw) const
		{
			if (Dest < 0 || Dest >= (int)Things.size() || !Out || Max <= 0)
			{
				return 0;
			}
			static constexpr double Spots[][2] = { { LiftStep, 0.0 }, { 100.0, 0.0 }, { LiftStep, 50.0 }, { LiftStep, -50.0 },
				{ 30.0, 75.0 }, { 30.0, -75.0 }, { 140.0, 0.0 } };
			const FThing& T = Things[(size_t)Dest];
			const double R = T.Yaw * 3.14159265358979323846 / 180.0;
			const double Fx = std::cos(R), Fy = std::sin(R);
			int N = 0;
			for (const auto& S : Spots)
			{
				if (N >= Max)
				{
					break;
				}
				FVec P;
				P.X = T.At.X + Fx * S[0] - Fy * S[1];
				P.Y = T.At.Y + Fy * S[0] + Fx * S[1];
				P.Z = T.At.Z;
				Out[N++] = P;
			}
			OutYaw = T.Yaw;
			return N;
		}
		/** Is a floor found under an arrival spot believable for a door whose point is at DoorZ? */
		static bool LiftFloorOk(double DoorZ, double FloorZ)
		{
			return FloorZ >= DoorZ - LiftFloorBelow && FloorZ <= DoorZ + LiftFloorAbove;
		}
		/** Can the hero come back from Dest to Door through the links (directly, or stop by stop: the roof's door to the street
		 *  floor's, that one to the ground)? Allocates (checks and the data tools only). */
		bool LiftReturns(int Door, int Dest) const
		{
			if (!IsLift(Dest) || Door < 0 || Door >= (int)Things.size())
			{
				return false;
			}
			std::vector<int> Todo(1, Dest);
			std::set<int> Seen;
			Seen.insert(Dest);
			while (!Todo.empty())
			{
				const int At = Todo.back();
				Todo.pop_back();
				for (const FFloor& F : Things[(size_t)At].Floors)
				{
					if (F.To == Door)
					{
						return true;
					}
					if (Seen.insert(F.To).second)
					{
						Todo.push_back(F.To);
					}
				}
			}
			return false;
		}

		// --- room tones (docs/city_interiors.md "Room tones")

		int FindTone(const std::string& Id) const
		{
			const auto It = ToneIndex.find(Id);
			return It == ToneIndex.end() ? -1 : It->second;
		}
		const FTone* ToneAt(int Tone) const { return Tone >= 0 && Tone < (int)Tones.size() ? &Tones[(size_t)Tone] : nullptr; }
		/** A plot's tone (-1 none). */
		int ToneOfPlot(const std::string& Plot) const
		{
			const auto It = PlotTone.find(Plot);
			return It == PlotTone.end() ? -1 : It->second;
		}
		/** The tone heard at Thing now: its plot's, or while the plot is shut that tone's closed one (-1: silence). */
		int ToneNow(int Thing, const FWhen& When, bool bOpenAll) const
		{
			if (Thing < 0 || Thing >= (int)Things.size())
			{
				return -1;
			}
			const int Tone = ToneOfPlot(Things[(size_t)Thing].Plot);
			const FTone* T = ToneAt(Tone);
			if (!T)
			{
				return -1;
			}
			if (IsShut(Thing, When, bOpenAll))
			{
				return T->Closed;
			}
			if (T->Night >= 0 && InHours(When.Hour, T->NightFrom, T->NightTo))
			{
				return T->Night;
			}
			for (const auto& W : T->ByWeather)
			{
				if (When.Weather & W.first)
				{
					return W.second;
				}
			}
			return Tone;
		}
		/** Seconds until a tone's next one-shot (EveryMin..EveryMax; -1: it has none). */
		double NextShotIn(int Tone, FRng& Rng) const
		{
			const FTone* T = ToneAt(Tone);
			if (!T || T->Shots.empty())
			{
				return -1.0;
			}
			return (double)T->EveryMin + Rng.Unit() * (double)std::max(0.f, T->EveryMax - T->EveryMin);
		}
		/** Which of a tone's one-shots plays (empty: none). */
		const std::string& PickShot(int Tone, FRng& Rng) const
		{
			static const std::string None;
			const FTone* T = ToneAt(Tone);
			return T && !T->Shots.empty() ? T->Shots[(size_t)Rng.Below((int)T->Shots.size())] : None;
		}
		/** How many of an act's lines may be shown at this page now. */
		int CountUsable(const std::string& PageId, const FAct& A, const FWhen& When) const
		{
			int N = 0;
			for (const FLine& L : A.Lines)
			{
				N += Usable(PageId, L, When) ? 1 : 0;
			}
			return N;
		}

		// --- the townsfolk's use of the things (docs/city_interiors.md "API for townsfolk")

		/** Who holds Thing (0: nobody; the game's holder ids are never 0). */
		uint64_t Holder(int Thing) const
		{
			return Thing >= 0 && Thing < (int)HeldBy.size() ? HeldBy[(size_t)Thing] : 0;
		}
		/** Who takes Thing: true when it was free or already theirs. */
		bool Claim(int Thing, uint64_t Who)
		{
			if (Who == 0 || Thing < 0 || Thing >= (int)HeldBy.size() || (HeldBy[(size_t)Thing] != 0 && HeldBy[(size_t)Thing] != Who))
			{
				return false;
			}
			HeldBy[(size_t)Thing] = Who;
			return true;
		}
		/** Who lets Thing go (nothing when somebody else holds it). */
		void Release(int Thing, uint64_t Who)
		{
			if (Thing >= 0 && Thing < (int)HeldBy.size() && HeldBy[(size_t)Thing] == Who)
			{
				HeldBy[(size_t)Thing] = 0;
			}
		}
		/** A new game or a level: nobody holds anything. */
		void ReleaseAll() { std::fill(HeldBy.begin(), HeldBy.end(), (uint64_t)0); }

		/**
		 * The nearest thing of Kind (empty: any) to P within Radius (cm), on about P's floor (|dz| <= MaxDz), that nobody holds
		 * and that is not Except (the hero's seat); -1 none. Reads only the grid cells round P (4 m cells), allocates nothing.
		 */
		int FindFree(const std::string& Kind, const FVec& P, double Radius, double MaxDz, int Except = -1) const
		{
			if (Things.empty() || Radius <= 0.0)
			{
				return -1;
			}
			const int Cells = (int)std::ceil(Radius / CellCm);
			const long long CX = CellOf(P.X), CY = CellOf(P.Y);
			int Best = -1;
			double BestD = Radius * Radius;
			for (long long GX = CX - Cells; GX <= CX + Cells; ++GX)
			{
				for (long long GY = CY - Cells; GY <= CY + Cells; ++GY)
				{
					const auto Cell = Grid.find(Key(GX, GY));
					if (Cell == Grid.end())
					{
						continue;
					}
					for (const int I : Cell->second)
					{
						const FThing& T = Things[(size_t)I];
						if (I == Except || HeldBy[(size_t)I] != 0 || (!Kind.empty() && T.Kind != Kind) || std::fabs(T.At.Z - P.Z) > MaxDz)
						{
							continue;
						}
						const double D2 = (T.At.X - P.X) * (T.At.X - P.X) + (T.At.Y - P.Y) * (T.At.Y - P.Y);
						if (D2 <= BestD)
						{
							BestD = D2;
							Best = I;
						}
					}
				}
			}
			return Best;
		}

		/** The things of a plot (indices, in the file's order); null for a plot without things. Built once at load. */
		const std::vector<int>* ThingsOfPlot(const std::string& Plot) const
		{
			const auto It = PlotThings.find(Plot);
			return It == PlotThings.end() ? nullptr : &It->second;
		}

		// --- collections

		const FCollection* FindCollection(const std::string& Set) const
		{
			for (const FCollection& C : Collections)
			{
				if (C.Id == Set)
				{
					return &C;
				}
			}
			return nullptr;
		}
		/** Is "set/piece" a piece of a collection of the data? */
		bool IsPiece(const std::string& Stamp) const
		{
			std::string Set, Piece;
			const FCollection* C = SplitStamp(Stamp, Set, Piece) ? FindCollection(Set) : nullptr;
			return C && std::find(C->Pieces.begin(), C->Pieces.end(), Piece) != C->Pieces.end();
		}
		bool HasStamp(const std::string& Stamp) const
		{
			std::string Set, Piece;
			if (!SplitStamp(Stamp, Set, Piece))
			{
				return false;
			}
			const auto It = Stamps.find(Set);
			return It != Stamps.end() && It->second.count(Piece) > 0;
		}
		/** How many pieces of Set the hero has (only pieces the data still declares). */
		int CountStamps(const std::string& Set) const
		{
			const FCollection* C = FindCollection(Set);
			const auto It = Stamps.find(Set);
			if (!C || It == Stamps.end())
			{
				return 0;
			}
			int N = 0;
			for (const std::string& P : C->Pieces)
			{
				N += It->second.count(P) ? 1 : 0;
			}
			return N;
		}
		/** As CountStamps, without the set's bonus pieces. */
		int CountNeededStamps(const std::string& Set) const
		{
			const FCollection* C = FindCollection(Set);
			const auto It = Stamps.find(Set);
			if (!C || It == Stamps.end())
			{
				return 0;
			}
			int N = 0;
			for (const std::string& P : C->Pieces)
			{
				N += !C->IsBonus(P) && It->second.count(P) ? 1 : 0;
			}
			return N;
		}
		const FStamps& GetStamps() const { return Stamps; }
		/** Gives "set/piece" (a piece the data declares); true when it is new. */
		bool GiveStamp(const std::string& Stamp, std::vector<std::string>* NewStamps = nullptr)
		{
			std::string Set, Piece;
			if (Stamp.empty() || !IsPiece(Stamp) || !SplitStamp(Stamp, Set, Piece) || !Stamps[Set].insert(Piece).second)
			{
				return false;
			}
			if (NewStamps)
			{
				NewStamps->push_back(Stamp);
			}
			return true;
		}
		// --- a complete set pays (once; "g:<set>" in the save: the day it paid)

		bool IsComplete(const std::string& Set) const
		{
			const FCollection* C = FindCollection(Set);
			return C && C->Needed() > 0 && CountNeededStamps(Set) >= C->Needed();
		}
		bool IsRewarded(const std::string& Set) const { return Rewarded.count(Set) > 0; }
		/** The collections complete and not yet paid for: marked paid on Day (since the game began) and handed back, for the
		 *  game to give what each Reward names. A set with no reward is left alone. */
		std::vector<const FCollection*> TakeRewards(long long Day)
		{
			std::vector<const FCollection*> Out;
			for (const FCollection& C : Collections)
			{
				if (C.Reward.Any() && !IsRewarded(C.Id) && IsComplete(C.Id))
				{
					Rewarded[C.Id] = Day;
					Out.push_back(&C);
				}
			}
			return Out;
		}
		/** Is Item free for the hero on Day: a paid collection's reward names it and its days are not over (Days 0: for good). */
		bool IsFree(const std::string& Item, long long Day) const
		{
			for (const FCollection& C : Collections)
			{
				const auto It = Rewarded.find(C.Id);
				if (It != Rewarded.end() && !C.Reward.Free.empty() && C.Reward.Free == Item && (C.Reward.Days <= 0 || Day < It->second + C.Reward.Days))
				{
					return true;
				}
			}
			return false;
		}
		/** The last day (exclusive) Item is free; -1: not free, or free for good. */
		long long FreeUntil(const std::string& Item, long long Day) const
		{
			long long Until = -1;
			for (const FCollection& C : Collections)
			{
				const auto It = Rewarded.find(C.Id);
				if (It != Rewarded.end() && C.Reward.Free == Item && C.Reward.Days > 0 && Day < It->second + C.Reward.Days)
				{
					Until = std::max(Until, It->second + C.Reward.Days);
				}
			}
			return Until;
		}
		int PriceOn(const FGood& Good, long long Day) const { return IsFree(Good.Item, Day) ? 0 : Good.Price; }
		/** The goods an "item_from" reward chooses among, in the shop's order (the game gives the first the hero has none of). */
		std::vector<std::string> RewardChoices(const FReward& R) const
		{
			std::vector<std::string> Out;
			if (const std::vector<FGood>* Stock = R.ItemFrom.empty() ? nullptr : FindShop(R.ItemFrom))
			{
				for (const FGood& G : *Stock)
				{
					if (R.Like.empty() || G.Item.rfind(R.Like, 0) == 0)
					{
						Out.push_back(G.Item);
					}
				}
			}
			return Out;
		}
		/** The diary's page: the sets paid for first (oldest first), then the ones begun (the fullest first), then the rest. */
		std::vector<FCollectionRow> CollectionRows() const
		{
			std::vector<FCollectionRow> Rows;
			for (const FCollection& C : Collections)
			{
				FCollectionRow R;
				R.Of = &C;
				const auto St = Stamps.find(C.Id);
				for (const std::string& P : C.Pieces)
				{
					const bool bHas = St != Stamps.end() && St->second.count(P) > 0;
					R.Slots.push_back(bHas);
					R.Got += bHas ? 1 : 0;
				}
				const auto It = Rewarded.find(C.Id);
				R.bRewarded = It != Rewarded.end();
				R.Day = R.bRewarded ? It->second : -1;
				Rows.push_back(std::move(R));
			}
			std::stable_sort(Rows.begin(), Rows.end(), [](const FCollectionRow& A, const FCollectionRow& B)
			{
				const int Ka = A.bRewarded ? 0 : A.Got > 0 ? 1 : 2;
				const int Kb = B.bRewarded ? 0 : B.Got > 0 ? 1 : 2;
				if (Ka != Kb)
				{
					return Ka < Kb;
				}
				if (Ka == 0)
				{
					return A.Day < B.Day;
				}
				// the fullest first: Got/All compared without dividing
				return Ka == 1 && (long long)A.Got * (long long)B.Slots.size() > (long long)B.Got * (long long)A.Slots.size();
			});
			return Rows;
		}

		/** Developer mode: every piece of Set ("*": of every set); false for an unknown set. */
		bool GrantSet(const std::string& Set)
		{
			bool bAny = false;
			for (const FCollection& C : Collections)
			{
				if (Set == "*" || C.Id == Set)
				{
					bAny = true;
					Stamps[C.Id].insert(C.Pieces.begin(), C.Pieces.end());
				}
			}
			return bAny;
		}
		/** Developer mode: Set ("*": every set) starts over. */
		void ClearSet(const std::string& Set)
		{
			if (Set == "*")
			{
				Stamps.clear();
				Rewarded.clear();
			}
			else
			{
				Stamps.erase(Set);
				Rewarded.erase(Set);
			}
		}

		/** A seat's or bed's surface over its floor, metres (see MinSeatHeight). */
		static float SeatHeight(const FThing& T, bool bLie)
		{
			const float Usual = bLie ? 0.5f : 0.45f;
			const float H = T.PropF("height", Usual);
			return H >= MinSeatHeight && H <= MaxSeatHeight ? H : Usual;
		}

		/**
		 * The thing nearest P within Radius (cm) on about P's floor (|dz| <= MaxDz), from the grid only (no allocation); -1
		 * none. The game asks it a few times a second for the plot the hero is in (a "visit" when it changes).
		 */
		int NearestThing(const FVec& P, double Radius, double MaxDz) const
		{
			if (Things.empty())
			{
				return -1;
			}
			const int Cells = (int)std::ceil(Radius / CellCm);
			const long long CX = CellOf(P.X), CY = CellOf(P.Y);
			int Best = -1;
			double BestD = Radius;
			for (long long GX = CX - Cells; GX <= CX + Cells; ++GX)
			{
				for (long long GY = CY - Cells; GY <= CY + Cells; ++GY)
				{
					const auto Cell = Grid.find(Key(GX, GY));
					if (Cell == Grid.end())
					{
						continue;
					}
					for (const int I : Cell->second)
					{
						const FVec& At = Things[I].At;
						if (std::fabs(At.Z - P.Z) > MaxDz)
						{
							continue;
						}
						const double D = std::sqrt((At.X - P.X) * (At.X - P.X) + (At.Y - P.Y) * (At.Y - P.Y));
						if (D <= BestD)
						{
							BestD = D;
							Best = I;
						}
					}
				}
			}
			return Best;
		}

		/** Is this act a screen show (a film, a play, the TV: the page in the screen style, its line as subtitles)? */
		/** A show to watch from a seat (a telescope's "scope..." is looked into, the cable car's "diagram" looked at, not watched). */
		static bool IsScreen(const FAct& A) { return !A.Screen.empty() && A.Screen.rfind("scope", 0) != 0 && A.Screen != "diagram"; }
		/** Does the hero sit on the thing itself (a seat, a bed, or anything with a seat height: the cinema's hall seats)? */
		static bool IsSeatThing(const FThing& T) { return T.Kind == "seat" || T.Kind == "bed" || T.Props.count("height") > 0; }

		/**
		 * The screen a hero seated on Seat watches: the nearest thing of the same plot within Radius (cm) whose act is a screen
		 * show and that is not a seat itself, in front of the seat (within 70 degrees of its yaw) and on about its floor; -1
		 * none. Asked once when he sits down (a pass over all things).
		 */
		int ScreenFrom(int Seat, double Radius) const
		{
			if (Seat < 0 || Seat >= (int)Things.size())
			{
				return -1;
			}
			const FThing& S = Things[Seat];
			const double R = S.Yaw * 3.14159265358979 / 180.0;
			const double FX = std::cos(R), FY = std::sin(R);
			int Best = -1;
			double BestD = Radius;
			for (int I = 0; I < (int)Things.size(); ++I)
			{
				const FThing& T = Things[I];
				const FAct* A = ActOf(I);
				if (I == Seat || T.Plot != S.Plot || !A || !IsScreen(*A) || IsSeatThing(T) || std::fabs(T.At.Z - S.At.Z) > 450.0)
				{
					continue;
				}
				const double DX = T.At.X - S.At.X, DY = T.At.Y - S.At.Y;
				const double D = std::sqrt(DX * DX + DY * DY);
				if (D > BestD || D < 1.0 || (DX * FX + DY * FY) / D < 0.34)
				{
					continue;
				}
				BestD = D;
				Best = I;
			}
			return Best;
		}

		/** Must the hero sit down first to watch Thing's show? A sitting screen act on a thing that is not a seat, in a plot
		 *  that has a seat within Radius (cm) to watch it from. */
		bool NeedsSeatFirst(int Thing, double Radius) const
		{
			const FAct* A = ActOf(Thing);
			if (!A || !IsScreen(*A) || A->Pose != "sit" || IsSeatThing(Things[Thing]))
			{
				return false;
			}
			const FThing& T = Things[Thing];
			for (int I = 0; I < (int)Things.size(); ++I)
			{
				const FThing& S = Things[I];
				if (I != Thing && S.Plot == T.Plot && S.Kind == "seat" && std::fabs(S.At.Z - T.At.Z) < 450.0
					&& std::sqrt((S.At.X - T.At.X) * (S.At.X - T.At.X) + (S.At.Y - T.At.Y) * (S.At.Y - T.At.Y)) <= Radius)
				{
					return true;
				}
			}
			return false;
		}

		/** How far (cm) from a thing that is not a seat, and how far over or under it, a free seat is taken for its sitting act. */
		static constexpr double SeatByRadius = 160.0;
		static constexpr double SeatByFloor = 150.0;
		/**
		 * Where the hero sits for Thing's act with "pose": "sit": the thing itself when it is one to sit on (IsSeatThing), else
		 * the nearest free seat of its plot by it (a chess table's chair, a piano's stool; never Except, the hero's own); with none,
		 * the thing itself when it has a seat spot (bSeatSpot: a barber's chair, a school desk's bench; Sit takes SeatFrame),
		 * else -1: he uses it standing (its point is the middle of a table or a machine, he would sit in it). Reads the grid round
		 * the thing only; no allocation.
		 */
		int SeatFor(int Thing, int Except = -1) const
		{
			if (Thing < 0 || Thing >= (int)Things.size())
			{
				return -1;
			}
			const FThing& T = Things[(size_t)Thing];
			if (IsSeatThing(T))
			{
				return Thing;
			}
			const int Seat = FindFree("seat", T.At, SeatByRadius, SeatByFloor, Except);
			if (Seat >= 0 && Things[(size_t)Seat].Plot == T.Plot)
			{
				return Seat;
			}
			return T.bSeatSpot ? Thing : -1;
		}

		/** Where the hero sits on Seat (one SeatFor gave, or a bed): its seat spot when it is not a seat itself and has one, else
		 *  the thing's own point, yaw and SeatHeight. At is the cushion's point (cm), HeightM over its floor. */
		void SeatFrame(int Seat, bool bLie, FVec& At, float& Yaw, float& HeightM) const
		{
			const FThing& T = Things[(size_t)Seat];
			const bool bSpot = !bLie && T.bSeatSpot && !IsSeatThing(T);
			At = bSpot ? T.SeatAt : T.At;
			Yaw = bSpot ? T.SeatYaw : T.Yaw;
			HeightM = bSpot ? T.SeatHeightM : SeatHeight(T, bLie);
		}

		// --- sitting and lying (docs/city_interiors.md "Sitting and lying"): what the game decides from the data and its traces

		/**
		 * The floor under a seat or bed whose surface is HeightCm over it, its cushion at AtZ: a trace down from just over the
		 * cushion met something at HitZ (bHit). A hit up near the cushion is the seat's own blocking box (a bench, a bed): the floor
		 * is its height below. A hit far from where the floor should be (a stairwell under a gallery bench, a hole in the mesh, a
		 * table's top) is not believed: the height from the data then. No hit: the height from the data.
		 */
		static double SeatFloor(double AtZ, double HeightCm, bool bHit, double HitZ)
		{
			const double Expected = AtZ - HeightCm;
			if (!bHit)
			{
				return Expected;
			}
			const double Floor = HitZ > AtZ - 0.5 * HeightCm ? HitZ - HeightCm : HitZ;
			return std::fabs(Floor - Expected) > SeatFloorSlack ? Expected : Floor;
		}
		/** How far (cm) a traced floor may be from the data's (the seat's height under its cushion) and still be believed. */
		static constexpr double SeatFloorSlack = 60.0;

		/** Half the cone (deg) the seated hero may look round within, about the seat's yaw: the thing's "cone" prop (30..170), else
		 *  110 (he turns his head and shoulders, not his back to the table). */
		static float LookCone(const FThing& T)
		{
			const float C = T.PropF("cone", 110.f);
			return C < 30.f ? 30.f : (C > 170.f ? 170.f : C);
		}
		/** Is Yaw within Half degrees of Center (any turns of 360)? */
		static bool InCone(float Yaw, float Center, float Half)
		{
			float D = std::fmod(Yaw - Center, 360.f);
			D = D > 180.f ? D - 360.f : (D < -180.f ? D + 360.f : D);
			return std::fabs(D) <= Half + 0.001f;
		}
		/** Yaw brought into the cone of Half degrees about Center (the nearest edge when outside). */
		static float ClampToCone(float Yaw, float Center, float Half)
		{
			float D = std::fmod(Yaw - Center, 360.f);
			D = D > 180.f ? D - 360.f : (D < -180.f ? D + 360.f : D);
			D = D > Half ? Half : (D < -Half ? -Half : D);
			return Center + D;
		}

		/**
		 * The window a hero lying on Bed looks toward: the nearest thing of its plot with "topic": "view" (the window views of the
		 * data) within Radius (cm) of it, on about its floor (it may be up to 2.5 m over the bed's surface: a view board's point is
		 * at eye height); -1 none (he looks at the ceiling). A pass over the plot's things only (the table built at load).
		 */
		int WindowFrom(int Bed, double Radius) const
		{
			if (Bed < 0 || Bed >= (int)Things.size())
			{
				return -1;
			}
			const FThing& B = Things[(size_t)Bed];
			const std::vector<int>* Of = ThingsOfPlot(B.Plot);
			int Best = -1;
			double BestD = Radius;
			for (size_t K = 0; Of && K < Of->size(); ++K)
			{
				const int I = (*Of)[K];
				const FThing& T = Things[(size_t)I];
				if (I == Bed || T.Prop("topic") != "view" || T.At.Z < B.At.Z - 100.0 || T.At.Z > B.At.Z + 250.0)
				{
					continue;
				}
				const double D = std::sqrt((T.At.X - B.At.X) * (T.At.X - B.At.X) + (T.At.Y - B.At.Y) * (T.At.Y - B.At.Y));
				if (D <= BestD)
				{
					BestD = D;
					Best = I;
				}
			}
			return Best;
		}

		/** The hour a "sleep" bed offers first: its act's "until" (sleep till 7), else now plus its minutes, to the next whole hour;
		 *  never the hour it is now (that would be a whole day). */
		static int SleepDefaultHour(const FAct& A, float Hour)
		{
			int H = A.Until >= 0 ? A.Until : (int)std::ceil(Hour + (float)(A.Minutes > 0 ? A.Minutes : 60) / 60.f - 0.001f);
			H = ((H % 24) + 24) % 24;
			return H == (int)std::floor(Hour) % 24 ? (H + 1) % 24 : H;
		}
		/** The hour chooser one step on (Delta +1 later, -1 earlier), going round the clock past the hour it is now. */
		static int SleepStep(int Chosen, int Delta, float Hour)
		{
			const int Now = ((int)std::floor(Hour) % 24 + 24) % 24;
			int H = (((Chosen + Delta) % 24) + 24) % 24;
			if (H == Now)
			{
				H = (((H + (Delta >= 0 ? 1 : -1)) % 24) + 24) % 24;
			}
			return H;
		}

		// --- the reading view (docs/city_interiors.md "The reading page"): a text's pages, the page each text was left on, the texts
		// read to the end (and where), saved with the rest

		int FindText(const std::string& Id) const
		{
			const auto It = TextIndex.find(Id);
			return It == TextIndex.end() ? -1 : It->second;
		}
		const FReadText* TextAt(int Text) const { return Text >= 0 && Text < (int)Texts.size() ? &Texts[(size_t)Text] : nullptr; }

		/** The pages of Text that may be shown now, each as its line key: of a page's alternatives those whose conditions hold, one
		 *  of them by the days since the game began; a page with none holding is left out. Allocates (asked when the view opens). */
		void TextPages(int Text, const FWhen& When, std::vector<std::string>& Out) const
		{
			Out.clear();
			const FReadText* T = TextAt(Text);
			if (!T)
			{
				return;
			}
			int Holding[16];
			for (const std::vector<FLine>& Page : T->Pages)
			{
				int N = 0;
				for (int I = 0; I < (int)Page.size() && N < 16; ++I)
				{
					if (HoldsNow(Page[(size_t)I], When))
					{
						Holding[N] = I;
						++N;
					}
				}
				if (N > 0)
				{
					const long long Pick = ((When.Since % N) + N) % N;
					Out.push_back(Page[(size_t)Holding[(size_t)Pick]].Key);
				}
			}
		}

		/** The page the view opens Text on (NumPages of them now): where it was left; the last one of a text read to the end starts
		 *  it over. */
		int OpenPage(int Text, int NumPages) const
		{
			const FReadText* T = TextAt(Text);
			if (!T || NumPages <= 0)
			{
				return 0;
			}
			const auto It = BookAt.find(T->Id);
			const int Left = It == BookAt.end() ? 0 : It->second;
			if (Left >= NumPages - 1 && ReadAt.count(T->Id) && NumPages > 1)
			{
				return 0;
			}
			return Left < 0 ? 0 : (Left > NumPages - 1 ? NumPages - 1 : Left);
		}

		/** The view turns from Page by Delta (-1, 0 at opening, +1) of NumPages: the page is remembered; reaching the last one the
		 *  first time reads the text (its stamp, the plot it was read in). */
		FPageTurn TurnPage(int Text, int Page, int Delta, int NumPages, const std::string& Plot)
		{
			FPageTurn Out;
			const FReadText* T = TextAt(Text);
			if (!T || NumPages <= 0)
			{
				return Out;
			}
			int To = Page + Delta;
			To = To < 0 ? 0 : (To > NumPages - 1 ? NumPages - 1 : To);
			Out.Page = To;
			Out.bMoved = To != Page;
			BookAt[T->Id] = To;
			if (To == NumPages - 1 && ReadAt.count(T->Id) == 0)
			{
				ReadAt[T->Id] = Plot;
				Out.bFinished = true;
				GiveStamp(T->Collect, &Out.NewStamps);
			}
			return Out;
		}

		bool IsRead(const std::string& TextId) const { return ReadAt.count(TextId) > 0; }
		/** The texts read to the end: text id -> the plot (where). */
		const std::map<std::string, std::string>& GetReadAt() const { return ReadAt; }
		/** The page each text opened was left on (text id -> page, from 0): the diary's «Прочитанное» shows the ones begun. */
		const std::map<std::string, int>& GetBookAt() const { return BookAt; }
		int CountRead() const
		{
			int N = 0;
			for (const FReadText& T : Texts)
			{
				N += ReadAt.count(T.Id) ? 1 : 0;
			}
			return N;
		}
		bool AllRead() const { return !Texts.empty() && CountRead() == (int)Texts.size(); }
		/** Developer mode: every text read (at Plot, its stamps given) or none (the pages left on forgotten too). */
		void MarkAllRead(bool bRead, const std::string& Plot)
		{
			if (!bRead)
			{
				ReadAt.clear();
				BookAt.clear();
				return;
			}
			for (const FReadText& T : Texts)
			{
				if (ReadAt.emplace(T.Id, Plot).second)
				{
					GiveStamp(T.Collect);
				}
			}
		}

		// --- mini-games (docs/city_interiors.md "Mini-games"): the game calls StartGame, then TickGame every frame and PressGame
		// on a key, draws GameBar, and calls FinishGame once bOver and the clock is past Wait. Nothing here allocates per frame.

		/** Pauses (s): before the first throw, serve or turn; after a throw; after a point; after a turn; before the result. */
		static constexpr double GameStartPause = 1.2;
		static constexpr double AimPause = 0.9;
		static constexpr double RallyPause = 1.0;
		static constexpr double DuelPause = 1.4;
		/** A regular who lost a duel's turn plays the move that beats a repeat of the hero's this often: base + skill x this. */
		static constexpr double DuelAdaptBase = 0.4;
		static constexpr double DuelAdaptSkill = 0.4;
		static constexpr double EndPause = 1.3;
		/** An aim throw not made in this long (s) is a miss. */
		static constexpr double AimRoundLimit = 8.0;
		/** The narrowest rally window and the shortest flight (s); a press in the first part of a flight is not taken. */
		static constexpr double MinWindow = 0.08;
		static constexpr double MinFlight = 0.35;
		static constexpr double RallyDeaf = 0.4;
		/** A tick moves a game's clock on at most this much (s): a hitch must not skip a whole window. */
		static constexpr double MaxGameStep = 0.25;

		const FGameDef* GameDef(int Def) const { return Def >= 0 && Def < (int)Games.size() ? &Games[(size_t)Def] : nullptr; }
		/** The game of Thing's own act (null: none). */
		const FGameDef* GameOfThing(int Thing) const
		{
			const FAct* A = ActOf(Thing);
			return A ? GameDef(A->Game) : nullptr;
		}
		const FRegular* RegularOf(const FGameState& G) const
		{
			return G.Opponent >= 0 && G.Opponent < (int)Regulars.size() ? &Regulars[(size_t)G.Opponent] : nullptr;
		}
		int FindRegular(const std::string& Id) const
		{
			for (int I = 0; I < (int)Regulars.size(); ++I)
			{
				if (Regulars[(size_t)I].Id == Id)
				{
					return I;
				}
			}
			return -1;
		}
		/** Today's games of an act are counted under this key (saved with the other counts). */
		static std::string GameCountKey(const std::string& ActId) { return "#g:" + ActId; }

		/**
		 * The regulars who may sit down against the hero at Plot for Def, into Out (at most Cap): those who play its game and
		 * are found at Plot (or anywhere), else everybody who plays it. Returns how many (0: Def is played alone).
		 */
		int Opponents(const FGameDef& Def, const std::string& Plot, int* Out, int Cap) const
		{
			int N = 0;
			if (Def.Vs.empty())
			{
				return 0;
			}
			for (int Pass = 0; Pass < 2 && N == 0; ++Pass)
			{
				for (int I = 0; I < (int)Regulars.size() && N < Cap; ++I)
				{
					const FRegular& R = Regulars[(size_t)I];
					const bool bPlays = std::find(R.Plays.begin(), R.Plays.end(), Def.Vs) != R.Plays.end();
					const bool bHere = R.Plots.empty() || std::find(R.Plots.begin(), R.Plots.end(), Plot) != R.Plots.end();
					if (bPlays && (Pass == 1 || bHere))
					{
						Out[N++] = I;
					}
				}
			}
			return N;
		}

		/** The act a game at Thing is played under: Act when it is one of the model's (the act Run chose, a no_stay act or the
		 *  like), else the thing's own; null: none. */
		const FAct* GameActOf(int Thing, int Act) const
		{
			if (Act >= 0 && Act < (int)Acts.size() && Thing >= 0 && Thing < (int)Things.size())
			{
				return &Acts[(size_t)Act];
			}
			return ActOf(Thing);
		}

		/** A game of Thing's act from this seed (the opponent and every die come from it); false when its act has no game.
		 *  Act: the act Run chose (FOutcome::Act); -1: the thing's own. */
		bool StartGameSeeded(int Thing, uint64_t Seed, FGameState& G, int Act = -1) const
		{
			const FAct* A = GameActOf(Thing, Act);
			const FGameDef* D = A ? GameDef(A->Game) : nullptr;
			G = FGameState();
			if (!D)
			{
				return false;
			}
			G.Thing = Thing;
			G.Act = (int)(A - Acts.data());
			G.Def = A->Game;
			G.Seed = Seed;
			G.Rng.State = Seed;
			int Pool[32];
			const int N = Opponents(*D, Things[(size_t)Thing].Plot, Pool, 32);
			G.Opponent = N > 0 ? Pool[G.Rng.Below(N)] : -1;
			BeginRound(*D, G, GameStartPause);
			return true;
		}

		/** A game of Thing's act now: the seed from the thing, the day and how often its act has run (every game its own).
		 *  Act: the act Run chose (FOutcome::Act); -1: the thing's own. */
		bool StartGame(int Thing, const FWhen& When, FGameState& G, int Act = -1) const
		{
			const FAct* A = GameActOf(Thing, Act);
			if (!A)
			{
				G = FGameState();
				return false;
			}
			const uint64_t Seed = HashText(Things[(size_t)Thing].Id) ^ ((uint64_t)When.Day * 0x9E3779B97F4A7C15ull)
				^ ((uint64_t)TotalUses(A->Id) * 0xC2B2AE3D27D4EB4Full);
			return StartGameSeeded(Thing, Seed, G, (int)(A - Acts.data()));
		}

		/** The game's clock moves on Dt seconds: the aim marker runs (a throw not made in time is a miss), a rally's ball flies
		 *  (not returned in its window: the point is lost; the opponent's miss: won). */
		void TickGame(FGameState& G, double Dt) const
		{
			const FGameDef* D = GameDef(G.Def);
			if (!D)
			{
				return;
			}
			G.Clock += Dt > 0.0 ? std::min(Dt, MaxGameStep) : 0.0;
			if (G.bOver || G.Clock < G.Wait)
			{
				return;
			}
			if (D->Type == EGameType::Aim)
			{
				G.Marker = MarkerAt(*D, G, G.Clock);
				if (G.Clock - G.RoundFrom > AimRoundLimit)
				{
					Throw(*D, G, false);
				}
			}
			else if (D->Type == EGameType::Rally)
			{
				if (!G.bAway && G.Clock > G.Arrive + G.Window * 0.5)
				{
					RallyPoint(*D, G, false, EGameBeat::Late);
				}
				else if (G.bAway && G.Clock >= G.HitAt + G.Flight)
				{
					if (G.bOppMisses)
					{
						RallyPoint(*D, G, true, EGameBeat::OppMiss);
					}
					else
					{
						// returned: the ball comes back as fast as it went
						G.bAway = false;
						G.HitAt += G.Flight;
						G.Arrive = G.HitAt + G.Flight;
					}
				}
			}
		}

		/** A key: E (Choice -1) throws (aim) or returns the ball (rally); a duel takes the move 0..2. Ignored in a pause. */
		void PressGame(FGameState& G, int Choice) const
		{
			const FGameDef* D = GameDef(G.Def);
			if (!D || G.bOver || G.Clock < G.Wait)
			{
				return;
			}
			if (D->Type == EGameType::Aim && Choice < 0)
			{
				G.Marker = MarkerAt(*D, G, G.Clock);
				Throw(*D, G, true);
			}
			else if (D->Type == EGameType::Rally && Choice < 0 && !G.bAway)
			{
				if (G.Clock < G.HitAt + RallyDeaf * G.Flight)
				{
					return;     // the ball has only just left the other bat: a press this early is not taken
				}
				if (std::fabs(G.Clock - G.Arrive) > G.Window * 0.5)
				{
					RallyPoint(*D, G, false, EGameBeat::Early);
					return;
				}
				++G.Hits;
				SetBeat(G, EGameBeat::Hit);
				G.HitAt = G.Clock;
				G.bAway = true;
				G.Window = std::max(MinWindow, G.Window * D->Shrink);
				G.Flight = std::max(MinFlight, G.Flight / std::max(1.0, D->Pace));
				if (const FRegular* R = RegularOf(G))
				{
					const double Back = std::min(0.96, std::max(0.25, 0.55 + 0.4 * (double)R->Skill - 0.05 * G.Hits));
					G.bOppMisses = G.Rng.Unit() >= Back;
				}
				else
				{
					G.bOppMisses = false;     // the wall returns everything
					G.Score = G.Hits;
					if (G.Hits >= D->Need)
					{
						EndGame(*D, G);
					}
				}
			}
			else if (D->Type == EGameType::Duel && Choice >= 0 && Choice < 3)
			{
				G.HeroMove = Choice;
				G.LastOpp = G.OppMove;
				if (MoveBeats(Choice, G.OppMove))
				{
					G.Score += MovePower(*D, Choice);
					SetBeat(G, EGameBeat::TurnWon);
				}
				else if (MoveBeats(G.OppMove, Choice))
				{
					G.OppScore += MovePower(*D, G.OppMove);
					SetBeat(G, EGameBeat::TurnLost);
				}
				else
				{
					SetBeat(G, EGameBeat::TurnEven);
				}
				++G.Round;
				if (G.Round >= std::max(1, D->Rounds))
				{
					EndGame(*D, G);
				}
				else
				{
					BeginRound(*D, G, DuelPause);
				}
			}
		}

		/** Developer mode: the game is won at once. */
		void WinGame(FGameState& G) const
		{
			const FGameDef* D = GameDef(G.Def);
			if (!D || G.bOver)
			{
				return;
			}
			G.Score = std::max(G.Score, std::max(D->Need, G.OppScore + 1));
			G.Hits = std::max(G.Hits, D->Need);
			G.bOver = true;
			G.Result = EGameResult::Win;
			G.Wait = G.Clock;
		}

		/** What the panel's bar shows: aim: the marker, the zone and its middle (the bull); rally: the ball (0 at the other
		 *  bat, 1 at the hero's) and the window as a stretch of its path before the hero. Duel: false (no bar). */
		bool GameBar(const FGameState& G, float& Marker, float& ZoneFrom, float& ZoneTo, float& InnerFrom, float& InnerTo) const
		{
			const FGameDef* D = GameDef(G.Def);
			Marker = ZoneFrom = ZoneTo = InnerFrom = InnerTo = 0.f;
			if (!D || D->Type == EGameType::Duel)
			{
				return false;
			}
			if (D->Type == EGameType::Aim)
			{
				Marker = (float)G.Marker;
				ZoneFrom = (float)std::max(0.0, G.ZoneAt - D->Zone * 0.5);
				ZoneTo = (float)std::min(1.0, G.ZoneAt + D->Zone * 0.5);
				InnerFrom = (float)std::max(0.0, G.ZoneAt - D->Zone / 6.0);
				InnerTo = (float)std::min(1.0, G.ZoneAt + D->Zone / 6.0);
				return true;
			}
			const double Along = G.Flight > 0.0 ? (G.Clock - G.HitAt) / G.Flight : 0.0;
			const double Pos = G.Clock < G.Wait ? 0.0 : (G.bAway ? 1.0 - Along : Along);
			Marker = (float)std::min(1.0, std::max(0.0, Pos));
			ZoneFrom = (float)std::max(0.0, 1.0 - (G.Window * 0.5) / std::max(0.01, G.Flight));
			ZoneTo = 1.f;
			InnerFrom = InnerTo = 1.f;
			return true;
		}

		/** The game is over (bOver): its result line turns (per thing and result), a win gives the stamp and the prize. Once. */
		FGameEnd FinishGame(FGameState& G, const FWhen& When)
		{
			FGameEnd E;
			const FGameDef* D = GameDef(G.Def);
			if (!D || !G.bOver || G.Thing < 0 || G.Thing >= (int)Things.size())
			{
				return E;
			}
			E.Result = G.Result;
			const int Slot = G.Result == EGameResult::Win ? 0 : G.Result == EGameResult::Lose ? 1 : 2;
			const FAct& Lines = D->Results[Slot].Lines.empty() ? D->Results[1] : D->Results[Slot];
			const std::string Page = Things[(size_t)G.Thing].Id + "#" + GameResultName(G.Result);
			if (CountUsable(Page, Lines, When) > 0)
			{
				E.Line = TakeLineAt(Page, Lines, When, &E.NewStamps, &E.Pay);
			}
			E.Pay += D->PayPoint * std::max(0, G.Score);
			const FRegular* R = RegularOf(G);
			if (R)
			{
				E.Opponent = R->Name;
				E.Says = G.Result == EGameResult::Win ? R->SaysWin : G.Result == EGameResult::Lose ? R->SaysLose : std::string();
			}
			if (G.Result == EGameResult::Win)
			{
				std::string Stamp = D->Collect;
				const size_t At = Stamp.find("{opponent}");
				if (At != std::string::npos)
				{
					Stamp = R ? Stamp.replace(At, 10, R->Id) : std::string();
				}
				GiveStamp(Stamp, &E.NewStamps);
				E.Prize = D->Prize;
			}
			const FAct* A = G.Act >= 0 && G.Act < (int)Acts.size() ? &Acts[(size_t)G.Act] : nullptr;
			E.Target = A ? (A->Target.empty() ? A->Id : A->Target) : std::string();
			// the act's own stamp and the thing's, held back by Run for a game: played out, whatever the result
			if (A && !IsLineStamp(A->Collect))
			{
				GiveStamp(A->Collect, &E.NewStamps);
			}
			GiveStamp(Things[(size_t)G.Thing].Collect, &E.NewStamps);
			G.Def = -1;     // given once
			return E;
		}

		// --- procedures (docs/sanatorium_procedures.md): the game asks ProcNow when E is pressed at a thing; when it gives a
		// procedure it calls StartProc, then TickProc every frame (with E held or not) and PressProc on a key, draws the step,
		// and calls FinishProc once bOver: the act runs then (its price, stamps and lines), with the scene's result line.
		// Walking off or any screen ends the scene with nothing given. Nothing here allocates per frame.

		static constexpr double ProcLead = 1.0;        // seconds before a timed step's first beat
		static constexpr double ProcGoOn = 0.9;        // the pause after a settled step
		static constexpr double ProcSkipAfter = 0.7;   // a line may be skipped with E after this long
		static constexpr double ProcIdle = 10.0;       // a pour or a pick never begun is settled after this long
		static constexpr double ProcBreathGrace = 0.45;
		/** The course's numbers improve over this many treatments (procedures done and course stamps). */
		static constexpr double VitalsCourse = 30.0;     // procedures to the full effect (a week of about five a day)

		const FProcDef* ProcDef(int Def) const { return Def >= 0 && Def < (int)Procs.size() ? &Procs[(size_t)Def] : nullptr; }

		/** The procedure Thing plays now when used (index into Procs), or -1: none, or the act would not run (closed, off its
		 *  hours, without the stay, done for today, no money...: the plain act answers then), or its "when" does not hold. */
		int ProcNow(int Thing, const FWhen& When, const FAsk& Ask) const
		{
			const int Index = ActIndexNow(Thing, When, Ask.bOpenAll);
			if (Index < 0 || Index != Things[(size_t)Thing].Act)
			{
				return -1;
			}
			const FAct& A = Acts[(size_t)Index];
			const FProcDef* D = ProcDef(A.Proc);
			if (!D || !HoldsNow(D->When, When) || Check(Thing, When, Ask) != EVerdict::Ok)
			{
				return -1;
			}
			return A.Proc;
		}

		/** Begins Thing's procedure now (ProcNow must have given it), with who else is at it. */
		bool StartProc(int Thing, const FWhen& When, const std::vector<FProcCompanion>& Companions, FProcState& G) const
		{
			G = FProcState();
			const FAct* A = ActOf(Thing);
			const FProcDef* D = A ? ProcDef(A->Proc) : nullptr;
			if (!D)
			{
				return false;
			}
			G.Thing = Thing;
			G.Act = Things[(size_t)Thing].Act;
			G.Def = A->Proc;
			G.Companions = Companions;
			G.Rng.State = HashText(Things[(size_t)Thing].Id) ^ ((uint64_t)When.Day * 0x9E3779B97F4A7C15ull)
				^ ((uint64_t)TotalUses(A->Id) * 0xC2B2AE3D27D4EB4Full);
			ProcWhen = When;
			BeginProcStep(*D, G, 0);
			return true;
		}

		/** The scene's clock moves on Dt seconds with E held (bDown) or not: a cup fills, the ring breathes, the clock ticks. */
		void TickProc(FProcState& G, double Dt, bool bDown) const
		{
			const FProcDef* D = ProcDef(G.Def);
			if (!D || G.bOver || G.Step < 0 || G.Step >= (int)D->Steps.size())
			{
				return;
			}
			const double Step = Dt > 0.0 ? std::min(Dt, MaxGameStep) : 0.0;
			G.Clock += Step;
			G.bDown = bDown;
			const FProcStep& S = D->Steps[(size_t)G.Step];
			const double T = G.Clock - G.StepFrom;
			if (G.bSettled)
			{
				if (G.Clock >= G.Wait)
				{
					NextProcStep(*D, G);
				}
				G.bWasDown = bDown;
				return;
			}
			switch (S.Do)
			{
			case EProcStep::Pour:
				if (bDown)
				{
					G.Tries = 1;
					G.Level = std::min(1.0, G.Level + Step / std::max(0.5, S.Secs));
					if (G.Level >= 1.0)
					{
						SettleProc(G, 0.0, EProcBeat::Miss);     // spilt over the brim
					}
				}
				else if (G.bWasDown)
				{
					const double Got = G.Level >= S.MarkLo && G.Level <= S.MarkHi ? 1.0
						: G.Level >= S.MarkLo - 0.12 && G.Level < S.MarkLo ? 0.5 : G.Level > S.MarkHi ? 0.3 : 0.0;
					SettleProc(G, Got, Got >= 1.0 ? EProcBeat::Good : EProcBeat::Miss);
				}
				else if (G.Tries == 0 && T > ProcIdle)
				{
					SettleProc(G, 0.0, EProcBeat::Miss);
				}
				break;
			case EProcStep::Sip:
			{
				const double From = ProcLead, End = ProcLead + S.Count * S.Every;
				G.Level = T < From ? 0.0 : std::fmod(T - From, S.Every) / S.Every;
				if (T > End + S.Window)
				{
					SettleProc(G, S.Count > 0 ? std::min(1.0, (double)G.Hits / S.Count) : 1.0, EProcBeat::None);
				}
				break;
			}
			case EProcStep::Breathe:
			{
				const double Period = S.In + S.Out, End = ProcLead + S.Count * Period;
				if (T >= ProcLead && T < End)
				{
					const double Ph = std::fmod(T - ProcLead, Period);
					const bool bGrow = Ph < S.In;
					G.Level = bGrow ? Ph / S.In : 1.0 - (Ph - S.In) / S.Out;
					const double SinceTurn = bGrow ? Ph : Ph - S.In;
					if (bGrow && bDown)
					{
						G.Tries |= 1;     // this breath was taken in (letting go then counts as breathing out)
					}
					if (SinceTurn > ProcBreathGrace)
					{
						G.Timed += Step;
						if (bDown == bGrow && (bGrow || (G.Tries & 1)))
						{
							G.InTime += Step;
						}
					}
					const int Breath = (int)((T - ProcLead) / Period);
					if (Breath != G.Hits)
					{
						G.Hits = Breath;
						G.Tries = 0;
						Beat(G, G.Timed > 0.0 && G.InTime / G.Timed > 0.7 ? EProcBeat::Good : EProcBeat::Miss);
					}
				}
				else if (T >= End)
				{
					G.Level = 0.0;
					SettleProc(G, G.Timed > 0.0 ? std::min(1.0, G.InTime / G.Timed / 0.85) : 0.0, EProcBeat::None);
				}
				break;
			}
			case EProcStep::Tap:
				G.Level = S.Count > 0 ? std::min(1.0, (double)G.Hits / S.Count) : 1.0;
				if (T > S.Secs)
				{
					SettleProc(G, G.Level, G.Level >= 1.0 ? EProcBeat::Good : EProcBeat::Miss);
				}
				break;
			case EProcStep::Pick:
				if (T > ProcIdle)
				{
					G.Picked = 0;
					SettleProc(G, -1.0, EProcBeat::None);
				}
				break;
			default:
				if (T >= S.Secs)
				{
					NextProcStep(*D, G);
				}
				break;
			}
			G.bWasDown = bDown;
		}

		/** A key: E (Choice -1) sips on the tick, taps, or goes on past a line; a pick takes 0..2. */
		void PressProc(FProcState& G, int Choice) const
		{
			const FProcDef* D = ProcDef(G.Def);
			if (!D || G.bOver || G.bSettled || G.Step < 0 || G.Step >= (int)D->Steps.size())
			{
				return;
			}
			const FProcStep& S = D->Steps[(size_t)G.Step];
			const double T = G.Clock - G.StepFrom;
			switch (S.Do)
			{
			case EProcStep::Pick:
				if (Choice >= 0 && Choice < 3 && !G.Options[Choice].empty())
				{
					G.Picked = Choice;
					SettleProc(G, -1.0, EProcBeat::Good);
				}
				break;
			case EProcStep::Sip:
			{
				if (Choice >= 0 || T < ProcLead - S.Window)
				{
					break;
				}
				const int K = (int)std::floor((T - ProcLead) / S.Every + 0.5);
				const double Off = std::fabs(T - ProcLead - K * S.Every);
				// a sip on the tick, each tick once (the bits of Tries hold the ticks sipped)
				if (K >= 0 && K < S.Count && K < 30 && Off <= S.Window && !(G.Tries & (1 << K)))
				{
					G.Tries |= 1 << K;
					G.Hits += 1;
					Beat(G, EProcBeat::Good);
				}
				else
				{
					Beat(G, EProcBeat::Miss);
				}
				break;
			}
			case EProcStep::Tap:
				if (Choice < 0)
				{
					G.Hits += 1;
					Beat(G, EProcBeat::Good);
					if (G.Hits >= S.Count)
					{
						G.Level = 1.0;
						SettleProc(G, 1.0, EProcBeat::Good);
					}
				}
				break;
			case EProcStep::Say:
			case EProcStep::Cut:
			case EProcStep::Measure:
			case EProcStep::Guest:
			case EProcStep::News:
				if (Choice < 0 && T > ProcSkipAfter)
				{
					NextProcStep(*D, G);
				}
				break;
			default:
				break;
			}
		}

		/** The scene is over: its result line by how well it went, the stamp a good one gives, the numbers measured. The act
		 *  itself is not run here (the game runs it as usual next: FinishProc does both). Given once. */
		FProcEnd EndProc(FProcState& G, const FWhen& When)
		{
			FProcEnd E;
			const FProcDef* D = ProcDef(G.Def);
			if (!D || !G.bOver || G.Thing < 0 || G.Thing >= (int)Things.size())
			{
				return E;
			}
			const double Share = G.Scored > 0 ? G.Score / G.Scored : 1.0;
			E.Result = Share >= D->Good ? 0 : Share >= D->Fair ? 1 : 2;
			const FAct& Lines = D->Results[E.Result].Lines.empty() ? D->Results[1] : D->Results[E.Result];
			const std::string Page = Things[(size_t)G.Thing].Id + "#proc" + std::to_string(E.Result);
			if (CountUsable(Page, Lines, When) > 0)
			{
				E.Line = TakeLineAt(Page, Lines, When, &E.NewStamps);
			}
			if (E.Result == 0)
			{
				GiveStamp(D->Collect, &E.NewStamps);
			}
			if (!D->bScene)
			{
				ProcDone[D->Id] += 1;
			}
			if (D->bVitals && G.Vitals.Valid())
			{
				if (!VitalsFirst.Valid())
				{
					VitalsFirst = G.Vitals;
				}
				VitalsLast = G.Vitals;
				E.Vitals = G.Vitals;
				E.First = VitalsFirst;
				E.Args = VitalsArgs(E.Vitals, E.First);
			}
			G.Def = -1;     // given once
			return E;
		}

		/** EndProc, then the act runs (its price, stamps, lines) less the minutes the scene's cuts let pass (citysim's way). */
		FProcEnd FinishProc(FProcState& G, const FWhen& When, const FAsk& Ask)
		{
			const int Thing = G.Thing, Cut = G.CutMinutes;
			if (!ProcDef(G.Def) || !G.bOver)
			{
				return FProcEnd();
			}
			FProcEnd E = EndProc(G, When);
			// the act is asked at the time the scene began: a scene that ran past closing (or midnight) still counts, it is
			// not scored and then refused
			E.Run = Run(Thing, ProcWhen, Ask);
			E.Run.Minutes = std::max(0, E.Run.Minutes - Cut);
			return E;
		}

		/** The day and hour the last procedure's scene began (the act after it is asked at that time). */
		const FWhen& ProcBegan() const
		{
			return ProcWhen;
		}

		/** How many times the hero went through a procedure (Id; empty: all of them). */
		int ProcCount(const std::string& Id = std::string()) const
		{
			if (!Id.empty())
			{
				const auto It = ProcDone.find(Id);
				return It == ProcDone.end() ? 0 : It->second;
			}
			int N = 0;
			for (const auto& P : ProcDone)
			{
				N += P.second;
			}
			return N;
		}

		/** The hero's numbers at the doctor's on Day: they get better with the procedures he has gone through, with a little of
		 *  the day's own in them. */
		FVitals VitalsOn(long long Day) const
		{
			const double F = std::min(1.0, ProcCount() / VitalsCourse);
			FRng R;
			R.State = HashText("vitals") ^ ((uint64_t)(Day + 1) * 0x9E3779B97F4A7C15ull);
			auto Jit = [&R](double Amp) { return (R.Unit() * 2.0 - 1.0) * Amp; };
			FVitals V;
			V.Weight = std::round((63.8 - 1.4 * F + Jit(0.2)) * 10.0) / 10.0;
			V.Sys = (int)std::lround(132.0 - 14.0 * F + Jit(2.0));
			V.Dia = (int)std::lround(86.0 - 8.0 * F + Jit(1.5));
			V.Pulse = (int)std::lround(82.0 - 10.0 * F + Jit(2.0));
			V.Lungs = (int)(std::lround((3100.0 + 500.0 * F + Jit(40.0)) / 10.0) * 10);
			return V;
		}
		/** The numbers measured first and last (Valid() false: never measured). */
		const FVitals& FirstVitals() const { return VitalsFirst; }
		const FVitals& LastVitals() const { return VitalsLast; }

		/** A line's arguments for the numbers: {0} weight, {1}/{2} pressure, {3} pulse, {4} lungs; {5}..{9} the first ones. */
		static std::vector<std::string> VitalsArgs(const FVitals& Now, const FVitals& First)
		{
			char Buf[32];
			std::vector<std::string> Out;
			for (const FVitals* V : { &Now, &First })
			{
				std::snprintf(Buf, sizeof(Buf), "%.1f", V->Weight);
				Out.push_back(Buf);
				Out.push_back(std::to_string(V->Sys));
				Out.push_back(std::to_string(V->Dia));
				Out.push_back(std::to_string(V->Pulse));
				Out.push_back(std::to_string(V->Lungs));
			}
			return Out;
		}

		// --- windows that open (docs/city_interiors.md "Windows that open"): for this visit, like the switches' lamps

		/** How wide Thing's window opens (its act's "window"); 0: not a window that opens. */
		float WindowShare(int Thing) const
		{
			if (Thing < 0 || Thing >= (int)Things.size())
			{
				return 0.f;
			}
			const int A = Things[(size_t)Thing].Act;
			return A >= 0 && A < (int)Acts.size() ? Acts[(size_t)A].Window : 0.f;
		}

		/** Opens Thing's window, or shuts it if open: true now open (false also for a thing that is no such window). */
		bool ToggleWindow(int Thing)
		{
			const float Share = WindowShare(Thing);
			if (Share <= 0.f)
			{
				return false;
			}
			const auto It = OpenWindows.find(Thing);
			if (It != OpenWindows.end())
			{
				OpenWindows.erase(It);
				return false;
			}
			OpenWindows[Thing] = Share;
			return true;
		}

		bool IsWindowOpen(int Thing) const { return OpenWindows.count(Thing) > 0; }

		/** How much of the open air is in the room: the widest open window (0: all shut). */
		float OpenAir() const
		{
			float Most = 0.f;
			for (const auto& W : OpenWindows)
			{
				Most = std::max(Most, W.second);
			}
			return Most;
		}

		/** He walked into another plot (or starts over): the windows he opened are shut behind him. */
		void ShutWindows() { OpenWindows.clear(); }

		/** The words on the prompt line as a window opens or shuts, by the weather and the hour: city.window.<open|shut>.<rain,
		 *  snow, fog, cold, warm, night, day>, the first that holds in that order. */
		static std::string WindowNote(bool bOpen, const FWhen& W)
		{
			const char* What = (W.Weather & WeatherRain) ? "rain" : (W.Weather & WeatherSnow) ? "snow" : (W.Weather & WeatherFog) ? "fog"
				: (W.Weather & WeatherCold) ? "cold" : (W.Weather & WeatherWarm) ? "warm" : (W.Hour >= 21.f || W.Hour < 6.f) ? "night" : "day";
			return std::string("city.window.") + (bOpen ? "open." : "shut.") + What;
		}

		/** A light switch's reach (cm): the thing's "switch" prop, "room" 7 m, "hall" 15 m or metres (1..30); a "what": "switch"
		 *  without it: its room; 0: not a switch. */
		static double SwitchRadiusCm(const FThing& T)
		{
			const std::string S = T.Prop("switch");
			if (S.empty())
			{
				return T.Prop("what") == "switch" ? 700.0 : 0.0;
			}
			if (S == "room")
			{
				return 700.0;
			}
			if (S == "hall")
			{
				return 1500.0;
			}
			char* End = nullptr;
			const double M = std::strtod(S.c_str(), &End);
			return End != S.c_str() && M >= 1.0 && M <= 30.0 ? M * 100.0 : 700.0;
		}

		int TodayCount(const std::string& ActId, long long Day) const
		{
			if (Day != CountDay)
			{
				return 0;
			}
			const auto It = Today.find(ActId);
			return It == Today.end() ? 0 : It->second;
		}
		int TotalUses(const std::string& ActId) const
		{
			const auto It = Uses.find(ActId);
			return It == Uses.end() ? 0 : It->second;
		}
		int LineIndex(const std::string& ThingId) const
		{
			const auto It = LineOf.find(ThingId);
			return It == LineOf.end() ? 0 : It->second;
		}
		/** Developer mode: today's counts start over. */
		void ResetToday() { Today.clear(); }
		/** A run taken back (a paid bed left before the hour was chosen): its use today and in all no longer count. */
		void Uncount(int Act, long long Day)
		{
			if (Act < 0 || Act >= (int)Acts.size())
			{
				return;
			}
			const std::string& Id = Acts[(size_t)Act].Id;
			const auto ItToday = Today.find(Id);
			if (Day == CountDay && ItToday != Today.end() && ItToday->second > 0)
			{
				ItToday->second -= 1;
			}
			const auto ItUses = Uses.find(Id);
			if (ItUses != Uses.end() && ItUses->second > 0)
			{
				ItUses->second -= 1;
			}
		}
		/** A mini-game left before anything was played: the run and today's game no longer count (FOutcome::Game took one). */
		void UncountGame(int Act, long long Day)
		{
			if (Act < 0 || Act >= (int)Acts.size())
			{
				return;
			}
			const auto ItGame = Today.find(GameCountKey(Acts[(size_t)Act].Id));
			if (Day == CountDay && ItGame != Today.end() && ItGame->second > 0)
			{
				ItGame->second -= 1;
			}
			Uncount(Act, Day);
		}
		/** A run whose minutes are still passing (a small job's shift behind its fade, a kettle on, a session's newsreel): its use
		 *  and its first-time stamps are held here until the caller says the minutes have passed (RunsDone). A save meanwhile
		 *  writes them ("j:", "x:") and the load takes them back: the use no longer counts (today and in all), the stamps are not
		 *  had. The caller gives the pay, the items and the quest event only once the minutes have passed, so the load has none
		 *  of them either. Act < 0: the stamps only (the cinema's paid session: its use comes back by SavedShowPaidAct). */
		void HoldRun(int Act, long long Day, const std::vector<std::string>& NewStamps)
		{
			if (Act >= 0 && Act < (int)Acts.size())
			{
				HeldRuns.push_back(std::make_pair(Acts[(size_t)Act].Id, Day));
			}
			HeldStamps.insert(HeldStamps.end(), NewStamps.begin(), NewStamps.end());
		}
		/** The held runs' minutes have passed: what they counted and stamped is had. */
		void RunsDone()
		{
			HeldRuns.clear();
			HeldStamps.clear();
		}
		bool HasHeldRuns() const { return !HeldRuns.empty() || !HeldStamps.empty(); }
		/** A new game: nothing used, nothing read. */
		void ResetState()
		{
			OpenWindows.clear();
			Today.clear();
			Uses.clear();
			LineOf.clear();
			ReadDay.clear();
			Visited.clear();
			Stamps.clear();
			OnceShown.clear();
			BookAt.clear();
			ReadAt.clear();
			Heard.clear();
			Done.clear();
			StayUntil.clear();
			Rewarded.clear();
			ProcDone.clear();
			VitalsFirst = FVitals();
			VitalsLast = FVitals();
			CountDay = 0;
			RunsDone();
		}

		/** The state as a flat map for the save: "day", "t:<act>", "u:<act>", "l:<thing>", "d:<thing>", "v:<plot>",
		 *  "c:<set>/<piece>" (a stamp), "o:<page>|<line>" (a once line shown), "b:<text>" (the page it was left on), "r:<text>"
		 *  (read to the end; the value is the plot), "h:<topic>" (a staff talk topic heard), "w:<target>" (done: "did" lines),
		 *  "s:<stay>" (on a stay until that day since the game began, exclusive), "g:<set>" (a complete collection paid: the day). */
		void SaveState(std::map<std::string, std::string>& Out) const
		{
			Out.clear();
			Out["day"] = std::to_string(CountDay);
			for (const auto& P : Today)
			{
				Out["t:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : Uses)
			{
				Out["u:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : LineOf)
			{
				if (P.second != 0)
				{
					Out["l:" + P.first] = std::to_string(P.second);
				}
			}
			for (const auto& P : ReadDay)
			{
				Out["d:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : Visited)
			{
				Out["v:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : Stamps)
			{
				for (const std::string& Piece : P.second)
				{
					Out["c:" + P.first + "/" + Piece] = "1";
				}
			}
			for (const std::string& Shown : OnceShown)
			{
				Out["o:" + Shown] = "1";
			}
			for (const auto& P : BookAt)
			{
				Out["b:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : ReadAt)
			{
				Out["r:" + P.first] = P.second;
			}
			for (const std::string& T : Heard)
			{
				Out["h:" + T] = "1";
			}
			for (const std::string& T : Done)
			{
				Out["w:" + T] = "1";
			}
			for (const auto& P : StayUntil)
			{
				Out["s:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : Rewarded)
			{
				Out["g:" + P.first] = std::to_string(P.second);
			}
			for (const auto& P : ProcDone)
			{
				Out["p:" + P.first] = std::to_string(P.second);
			}
			// a run whose minutes had not passed (HoldRun): "<day> <act>", and its stamps; the load takes them back
			for (size_t I = 0; I < HeldRuns.size(); ++I)
			{
				Out["j:" + std::to_string(I)] = std::to_string(HeldRuns[I].second) + " " + HeldRuns[I].first;
			}
			for (const std::string& Held : HeldStamps)
			{
				Out["x:" + Held] = "1";
			}
			for (const auto& P : { std::make_pair("first", &VitalsFirst), std::make_pair("last", &VitalsLast) })
			{
				if (P.second->Valid())
				{
					char Buf[96];
					std::snprintf(Buf, sizeof(Buf), "%.1f,%d,%d,%d,%d", P.second->Weight, P.second->Sys, P.second->Dia, P.second->Pulse,
						P.second->Lungs);
					Out[std::string("m:") + P.first] = Buf;
				}
			}
		}
		void LoadState(const std::map<std::string, std::string>& In)
		{
			ResetState();
			for (const auto& P : In)
			{
				const long long V = std::strtoll(P.second.c_str(), nullptr, 10);
				if (P.first == "day")
				{
					CountDay = V;
				}
				else if (P.first.size() > 2 && P.first[1] == ':')
				{
					const std::string Name = P.first.substr(2);
					switch (P.first[0])
					{
					case 't': Today[Name] = (int)V; break;
					case 'u': Uses[Name] = (int)V; break;
					case 'l': LineOf[Name] = (int)V; break;
					case 'd': ReadDay[Name] = V; break;
					case 'v': Visited[Name] = V; break;
					case 'o': OnceShown.insert(Name); break;
					case 'b': BookAt[Name] = (int)V; break;
					case 'r': ReadAt[Name] = P.second; break;
					case 'h': Heard.insert(Name); break;
					case 'w': Done.insert(Name); break;
					case 's': StayUntil[Name] = V; break;
					case 'g': Rewarded[Name] = V; break;
					case 'p': ProcDone[Name] = (int)V; break;
					case 'j':
					{
						const size_t Space = P.second.find(' ');
						if (Space != std::string::npos)
						{
							HeldRuns.push_back(std::make_pair(P.second.substr(Space + 1), V));
						}
						break;
					}
					case 'x': HeldStamps.push_back(Name); break;
					case 'm':
					{
						FVitals M;
						if (std::sscanf(P.second.c_str(), "%lf,%d,%d,%d,%d", &M.Weight, &M.Sys, &M.Dia, &M.Pulse, &M.Lungs) == 5)
						{
							(Name == "first" ? VitalsFirst : VitalsLast) = M;
						}
						break;
					}
					case 'c':
					{
						// kept even when the data no longer declares it (a piece may come back with the content)
						std::string Set, Piece;
						if (SplitStamp(Name, Set, Piece))
						{
							Stamps[Set].insert(Piece);
						}
						break;
					}
					default: break;
					}
				}
			}
			// a save from before "w:": the acts used stand for what was done (a staff copy "buy_x@seller" or a seated one is "buy_x")
			for (const auto& P : Uses)
			{
				std::string Target = P.first.substr(0, P.first.find('@'));
				if (Target.size() > 7 && Target.compare(Target.size() - 7, 7, "_seated") == 0)
				{
					Target.resize(Target.size() - 7);
				}
				Done.insert(Target);
			}
			// saved with a run's minutes still passing: the load has neither the minutes nor what they were for (a save from
			// before "j:"/"x:" has none: nothing is taken back)
			for (const std::pair<std::string, long long>& Held : HeldRuns)
			{
				Uncount(FindAct(Held.first), Held.second);
			}
			for (const std::string& Held : HeldStamps)
			{
				std::string Set, Piece;
				const auto It = SplitStamp(Held, Set, Piece) ? Stamps.find(Set) : Stamps.end();
				if (It != Stamps.end())
				{
					It->second.erase(Piece);
					if (It->second.empty())
					{
						Stamps.erase(It);
					}
				}
			}
			RunsDone();
		}

	private:
		/** The day and hour the scene began (its lines' conditions are asked at that time). */
		mutable FWhen ProcWhen;
		/** A "chance" step played today at a thing: "<thing>#<proc>#<step>" -> the game day + 1 (not saved: a load the same day
		 *  may roll it once more). */
		mutable std::map<std::string, long long> ProcRolled;
		std::map<std::string, int> ProcDone;
		FVitals VitalsFirst, VitalsLast;

		static void Beat(FProcState& G, EProcBeat B)
		{
			G.Beat = B;
			G.BeatSerial += 1;
		}
		/** The step is done: its result (0..1; < 0: it does not score) and the pause before the next. */
		static void SettleProc(FProcState& G, double Got, EProcBeat B)
		{
			G.bSettled = true;
			G.Wait = G.Clock + ProcGoOn;
			if (Got >= 0.0)
			{
				G.LastGot = std::min(1.0, std::max(0.0, Got));
				G.Score += G.LastGot;
				G.Scored += 1;
			}
			if (B != EProcBeat::None)
			{
				Beat(G, B);
			}
		}
		/** The first line of a set that holds now, or one of them by the scene's dice (empty: none holds). */
		std::string ProcLineOf(const FAct& Set, FProcState& G, bool bRandom) const
		{
			int N = 0;
			for (const FLine& L : Set.Lines)
			{
				N += HoldsNow(L, ProcWhen) ? 1 : 0;
			}
			if (N == 0)
			{
				return std::string();
			}
			int Pick = bRandom ? G.Rng.Below(N) : 0;
			for (const FLine& L : Set.Lines)
			{
				if (HoldsNow(L, ProcWhen) && Pick-- == 0)
				{
					return L.Key;
				}
			}
			return std::string();
		}
		void NextProcStep(const FProcDef& D, FProcState& G) const
		{
			if (G.Step >= 0 && G.Step < (int)D.Steps.size())
			{
				const FProcStep& S = D.Steps[(size_t)G.Step];
				if (S.StopBelow > 0.0 && ProcStepScores(S.Do) && G.LastGot >= 0.0 && G.LastGot < S.StopBelow)
				{
					G.bOver = true;     // it went wrong past mending: the scene ends here
					G.Step = (int)D.Steps.size();
					Beat(G, EProcBeat::Done);
					return;
				}
			}
			BeginProcStep(D, G, G.Step + 1);
		}
		void BeginProcStep(const FProcDef& D, FProcState& G, int Index) const
		{
			for (; Index < (int)D.Steps.size(); ++Index)
			{
				const FProcStep& S = D.Steps[(size_t)Index];
				if (S.Chance < 1.0 && !GDevChanceSteps && G.Thing >= 0 && G.Thing < (int)Things.size())
				{
					// at most once a game day at this thing, and then only by the scene's die
					const std::string Key = Things[(size_t)G.Thing].Id + "#" + D.Id + "#" + std::to_string(Index);
					long long& Rolled = ProcRolled[Key];
					if (Rolled == ProcWhen.Day + 1 || G.Rng.Unit() >= S.Chance)
					{
						continue;
					}
					Rolled = ProcWhen.Day + 1;
				}
				G.Step = Index;
				G.StepFrom = G.Clock;
				G.Wait = 0.0;
				G.Level = 0.0;
				G.bSettled = false;
				G.Hits = 0;
				G.Tries = 0;
				G.InTime = 0.0;
				G.Timed = 0.0;
				G.LastGot = -1.0;
				G.Line.clear();
				G.Args.clear();
				switch (S.Do)
				{
				case EProcStep::Guest:
				{
					if (G.Companions.empty())
					{
						continue;     // nobody else at it now
					}
					const FProcCompanion& C = G.Companions.front();
					const FAct* Set = nullptr;
					for (const auto& P : S.Guests)
					{
						if (P.first == C.Key || (P.first.empty() && !Set))
						{
							Set = &P.second;
							if (P.first == C.Key)
							{
								break;
							}
						}
					}
					G.Line = Set ? ProcLineOf(*Set, G, true) : std::string();
					G.Args.push_back("@" + C.Name);
					break;
				}
				case EProcStep::News:
					for (const int Topic : Everywhere)
					{
						const FTopic* T = TopicAt(Topic);
						if (!T || !HoldsNow(T->When, ProcWhen))
						{
							continue;
						}
						for (const FLine& L : T->Lines)
						{
							if (HoldsNow(L, ProcWhen))
							{
								G.Line = L.Key;
								break;
							}
						}
						if (!G.Line.empty())
						{
							break;
						}
					}
					if (G.Line.empty())
					{
						G.Line = ProcLineOf(S.Lines, G, true);
					}
					break;
				case EProcStep::Measure:
					G.Vitals = VitalsOn(ProcWhen.Since);
					G.Args = VitalsArgs(G.Vitals, VitalsFirst.Valid() ? VitalsFirst : G.Vitals);
					G.Line = ProcLineOf(S.Lines, G, false);
					break;
				case EProcStep::Pick:
				{
					G.Picked = -1;
					G.Line = ProcLineOf(S.Lines, G, false);
					// the options are the lines after the prompt: the first that holds is the prompt
					int K = 0;
					bool bPrompt = true;
					for (const FLine& L : S.Lines.Lines)
					{
						if (!HoldsNow(L, ProcWhen))
						{
							continue;
						}
						if (bPrompt)
						{
							bPrompt = false;
							continue;
						}
						if (K < 3)
						{
							G.Options[K++] = L.Key;
						}
					}
					for (; K < 3; ++K)
					{
						G.Options[K].clear();
					}
					break;
				}
				default:
					if (S.bByPick && G.Picked >= 0)
					{
						int K = 0;
						for (const FLine& L : S.Lines.Lines)
						{
							if (HoldsNow(L, ProcWhen) && K++ == G.Picked)
							{
								G.Line = L.Key;
								break;
							}
						}
					}
					if (G.Line.empty())
					{
						G.Line = ProcLineOf(S.Lines, G, S.Do == EProcStep::Say || S.Do == EProcStep::Cut);
					}
					break;
				}
				if (S.Do == EProcStep::Cut)
				{
					G.CutMinutes += S.Minutes;
				}
				if (S.Do == EProcStep::Say && G.Line.empty())
				{
					continue;     // nothing to say now
				}
				Beat(G, EProcBeat::Step);
				return;
			}
			G.bOver = true;
			G.Step = (int)D.Steps.size();
			Beat(G, EProcBeat::Done);
		}

		/** An act's "proc" (see FProcDef; interiors.py writes every field it knows). */
		static FProcDef ReadProc(const std::string& Id, const LyudJson::FValue& V)
		{
			FProcDef D;
			D.Id = V["id"].S(Id);
			D.Title = V["title"].S();
			D.Keys = V["keys"].S();
			const LyudJson::FValue& When = V["when"];
			if (When.Type == LyudJson::FValue::Object)
			{
				ReadLine(When, D.When);
			}
			D.Good = std::min(1.0, std::max(0.0, (double)V["good_share"].F(0.7f)));
			D.Fair = std::min(D.Good, std::max(0.0, (double)V["fair_share"].F(0.35f)));
			D.Collect = V["collect"].S();
			D.bVitals = V["vitals"].Type == LyudJson::FValue::Bool ? V["vitals"].B : V["vitals"].I(0) != 0;
			D.bScene = V["scene"].Type == LyudJson::FValue::Bool ? V["scene"].B : V["scene"].I(0) != 0;
			for (const LyudJson::FValue& St : V["steps"].Items)
			{
				bool bKnown = false;
				FProcStep S;
				S.Do = ProcStepOf(St["do"].S(), &bKnown);
				if (!bKnown)
				{
					continue;
				}
				ReadLines(St["lines"], S.Lines);
				for (const auto& G : St["guests"].Fields)
				{
					FAct Set;
					ReadLines(G.second, Set);
					if (!Set.Lines.empty())
					{
						S.Guests.emplace_back(G.first, std::move(Set));
					}
				}
				S.bByPick = St["by_pick"].Type == LyudJson::FValue::Bool ? St["by_pick"].B : St["by_pick"].I(0) != 0;
				const double DefSecs = S.Do == EProcStep::Pour ? 5.0 : S.Do == EProcStep::Tap ? 6.0 : S.Do == EProcStep::Cut ? 3.0 : 4.5;
				S.Secs = std::min(60.0, std::max(0.5, (double)St["secs"].F((float)DefSecs)));
				S.Count = std::min(24, std::max(1, St["count"].I(S.Do == EProcStep::Tap ? 8 : 5)));
				S.Every = std::min(4.0, std::max(0.4, (double)St["every"].F(1.0f)));
				S.Window = std::min(S.Every * 0.45, std::max(0.05, (double)St["window"].F(0.3f)));
				S.In = std::min(10.0, std::max(1.0, (double)St["in"].F(3.5f)));
				S.Out = std::min(12.0, std::max(1.0, (double)St["out"].F(4.5f)));
				const LyudJson::FValue& Mark = St["mark"];
				if (Mark.Type == LyudJson::FValue::Array && Mark.Size() >= 2)
				{
					S.MarkLo = std::min(0.95, std::max(0.2, (double)Mark[0].F(0.72f)));
					S.MarkHi = std::min(0.98, std::max(S.MarkLo + 0.03, (double)Mark[1].F(0.86f)));
				}
				S.Minutes = std::min(120, std::max(0, St["minutes"].I(0)));
				S.Chance = std::min(1.0, std::max(0.0, (double)St["chance"].F(1.0f)));
				S.StopBelow = std::min(1.0, std::max(0.0, (double)St["stop_below"].F(0.0f)));
				D.Steps.push_back(std::move(S));
			}
			static const char* const Names[3] = { "good", "fair", "poor" };
			for (int I = 0; I < 3; ++I)
			{
				D.Results[I].Id = Names[I];
				D.Results[I].Target = Names[I];
				ReadLines(V[Names[I]], D.Results[I]);
			}
			return D;
		}

		std::unordered_map<std::string, int> ActIndex;
		std::unordered_map<std::string, int> ThingIndex;
		std::unordered_map<std::string, int> TextIndex;
		std::unordered_map<long long, std::vector<int>> Grid;
		std::unordered_map<std::string, std::vector<int>> PlotThings;
		/** Who holds each thing (0 nobody): a townsperson sitting on it (not saved). */
		std::vector<uint64_t> HeldBy;
		FVec BoxMin, BoxMax;
		/** The game day Today counts (a new day clears it). */
		long long CountDay = 0;
		std::map<std::string, int> Today;
		/** The windows he opened on this visit (thing -> how wide; ToggleWindow): not saved. */
		std::map<int, float> OpenWindows;
		std::map<std::string, int> Uses;
		std::map<std::string, int> LineOf;
		/** A daily act's thing: the game day (+1) its line was last shown. */
		std::map<std::string, long long> ReadDay;
		std::map<std::string, long long> Visited;
		FStamps Stamps;
		/** HoldRun's: the runs (act id, game day) and the stamps whose minutes have not passed yet. */
		std::vector<std::pair<std::string, long long>> HeldRuns;
		std::vector<std::string> HeldStamps;
		/** "once" lines shown: "<page id>|<line key>". */
		std::set<std::string> OnceShown;
		/** The reading view: the page each text was left on, and the texts read to the end (text id -> the plot). */
		std::map<std::string, int> BookAt;
		std::map<std::string, std::string> ReadAt;
		/** The staff talk's topics heard (ids), and the targets the hero has done (acts' targets: "did"). */
		std::set<std::string> Heard;
		/** Load only: things whose "floors" wait for every thing to be read. */
		std::vector<std::pair<int, const LyudJson::FValue*>> LiftPending;
		std::set<std::string> Done;
		/** The stays the hero is on: id -> the first day (since the game began) it no longer holds. */
		std::map<std::string, long long> StayUntil;
		/** The game's flags set now, and its named waits (minutes). Not the hero's doing: kept over a load of the data or a save. */
		std::set<std::string> Flags;
		std::map<std::string, int> Waits;
		/** The complete collections paid for: set -> the day (since the game began). */
		std::map<std::string, long long> Rewarded;
		std::unordered_map<std::string, int> TopicIndex;
		std::unordered_map<std::string, int> ToneIndex;
		/** plot id -> index into Tones. */
		std::unordered_map<std::string, int> PlotTone;

		static double Dist(const FVec& A, const FVec& B)
		{
			const double DX = A.X - B.X, DY = A.Y - B.Y, DZ = A.Z - B.Z;
			return std::sqrt(DX * DX + DY * DY + DZ * DZ);
		}
		static long long CellOf(double V) { return (long long)std::floor(V / CellCm); }
		static long long Key(long long GX, long long GY) { return (GX + (1LL << 30)) * (1LL << 31) + (GY + (1LL << 30)); }

		static std::string ScalarText(const LyudJson::FValue& V)
		{
			switch (V.Type)
			{
			case LyudJson::FValue::String: return V.Str;
			case LyudJson::FValue::Bool: return V.B ? "1" : "0";
			case LyudJson::FValue::Number:
			{
				char Buf[32];
				std::snprintf(Buf, sizeof(Buf), "%g", V.Num);
				return Buf;
			}
			default: return std::string();
			}
		}

		void RollDay(long long Day)
		{
			if (Day != CountDay)
			{
				Today.clear();
				CountDay = Day;
			}
		}

		/** The first line at or after From (going round) that may be shown now; -1 none. */
		int FirstHolding(const std::string& PageId, const FAct& A, int From, const FWhen& When) const
		{
			const int N = (int)A.Lines.size();
			for (int Step = 0; Step < N; ++Step)
			{
				const int I = (((From + Step) % N) + N) % N;
				if (Usable(PageId, A.Lines[(size_t)I], When))
				{
					return I;
				}
			}
			return -1;
		}

		/** Which of an act's texts the view opens: one a game day (bReadDaily: by the days since the game began), else the next in
		 *  turn at every use (kept per thing as "<page id>#text" with the pages). */
		int PickText(const std::string& PageId, const FAct& A, const FWhen& When)
		{
			const int N = (int)A.Texts.size();
			if (N == 0)
			{
				return -1;
			}
			if (A.bReadDaily)
			{
				return A.Texts[(size_t)(((When.Since % N) + N) % N)];
			}
			int& Turn = LineOf[PageId + "#text"];
			const int Pick = ((Turn % N) + N) % N;
			Turn = (Pick + 1) % N;
			return A.Texts[(size_t)Pick];
		}

		/** A text of "texts": {"title", "kind", "minutes", "collect", "pages": [page]}, a page a key, a line {"k", conditions} or a
		 *  list of them (the alternatives). */
		static FReadText ReadTextDef(const std::string& Id, const LyudJson::FValue& V)
		{
			FReadText T;
			T.Id = Id;
			T.Title = V["title"].S();
			T.Kind = V["kind"].S("book");
			T.Minutes = std::max(0, std::min(30, V["minutes"].I(2)));
			T.Collect = V["collect"].S();
			T.Gen = V["gen"].S();
			auto One = [](const LyudJson::FValue& E, std::vector<FLine>& Into)
			{
				FLine Line;
				if (E.Type == LyudJson::FValue::String)
				{
					Line.Key = E.Str;
				}
				else if (E.Type == LyudJson::FValue::Object)
				{
					ReadLine(E, Line);
				}
				if (!Line.Key.empty())
				{
					Into.push_back(Line);
				}
			};
			for (const LyudJson::FValue& P : V["pages"].Items)
			{
				std::vector<FLine> Page;
				if (P.Type == LyudJson::FValue::Array)
				{
					for (const LyudJson::FValue& E : P.Items)
					{
						One(E, Page);
					}
				}
				else
				{
					One(P, Page);
				}
				if (!Page.empty())
				{
					T.Pages.push_back(std::move(Page));
				}
			}
			return T;
		}

		/** An act's stamp "set/{line}": every line it shows gives a piece of its own (the line's key). */
		static bool IsLineStamp(const std::string& Collect)
		{
			return Collect.size() > 7 && Collect.compare(Collect.size() - 7, 7, "/{line}") == 0;
		}

		/** A festival line of a daily act that holds now (it takes the day); -1 none. */
		int FestiveLine(const std::string& PageId, const FAct& A, const FWhen& When) const
		{
			for (size_t I = 0; I < A.Lines.size(); ++I)
			{
				if (A.Lines[I].IsFestive() && Usable(PageId, A.Lines[I], When))
				{
					return (int)I;
				}
			}
			return -1;
		}

		/** Shows a line of Thing's act and turns the page: the next one that may be shown now; a daily act keeps today's line
		 *  and goes on to the next one on the next day it is read (on a holiday its festival notice takes the day and the run
		 *  goes on after it, nothing skipped). The closed act keeps a page of its own. A line's stamp is given. Call only when
		 *  CountHolding > 0. */
		std::string TakeLine(int Thing, const FAct& A, const FWhen& When, std::vector<std::string>* NewStamps, int* Pay = nullptr)
		{
			return TakeLineAt(PageIdOf(Thing, (int)(&A - Acts.data())), A, When, NewStamps, Pay);
		}

		/** TakeLine on the page Id (a game's result lines keep "<thing>#win" and so on). */
		std::string TakeLineAt(const std::string& Id, const FAct& A, const FWhen& When, std::vector<std::string>* NewStamps, int* Pay = nullptr)
		{
			const int N = (int)A.Lines.size();
			const int Cur = LineIndex(Id);
			int Pos = -1;
			if (A.bDaily)
			{
				long long& Read = ReadDay[Id];
				const int Festive = FestiveLine(Id, A, When);
				if (Festive >= 0)
				{
					Pos = Festive;
					if (Read != 0)
					{
						Read = When.Day + 1;     // the run goes on tomorrow after the line shown last
					}
				}
				else if (Read == When.Day + 1 && Cur >= 0 && Cur < N && A.Lines[(size_t)Cur].bOnce && HoldsNow(A.Lines[(size_t)Cur], When))
				{
					Pos = Cur;     // today's "once" line stays today's: a story told a part a day is not skipped by reading it twice
				}
				else
				{
					Pos = FirstHolding(Id, A, Read != 0 && Read != When.Day + 1 ? Cur + 1 : Cur, When);
					Read = When.Day + 1;
					LineOf[Id] = Pos < 0 ? Cur : Pos;
				}
			}
			else
			{
				Pos = FirstHolding(Id, A, Cur, When);
				LineOf[Id] = Pos < 0 ? Cur : (Pos + 1) % N;
			}
			if (Pos < 0)
			{
				return std::string();
			}
			if (A.Lines[(size_t)Pos].bOnce)
			{
				OnceShown.insert(Id + "|" + A.Lines[(size_t)Pos].Key);
			}
			GiveStamp(A.Lines[(size_t)Pos].Collect, NewStamps);
			if (Pay)
			{
				*Pay += A.Lines[(size_t)Pos].Pay;
			}
			if (IsLineStamp(A.Collect))
			{
				// "films/{line}": the line shown is the piece (a film of the programme, a record of the jukebox)
				GiveStamp(A.Collect.substr(0, A.Collect.size() - 6) + A.Lines[(size_t)Pos].Key, NewStamps);
			}
			return A.Lines[(size_t)Pos].Key;
		}

		// --- the games' rules

		static void SetBeat(FGameState& G, EGameBeat B)
		{
			G.Beat = B;
			++G.BeatSerial;
		}

		static int MovePower(const FGameDef& D, int Move)
		{
			return Move >= 0 && Move < (int)D.Moves.size() ? std::max(1, D.Moves[(size_t)Move].Power) : 1;
		}

		/** The aim marker at time T: to and fro over the bar, Speed runs a second, from the throw's own phase. */
		static double MarkerAt(const FGameDef& D, const FGameState& G, double T)
		{
			const double X = std::max(0.0, T - G.RoundFrom) * D.Speed + G.Phase;
			const double F = X - std::floor(X);
			return 1.0 - std::fabs(2.0 * F - 1.0);
		}

		/** The next throw, serve or turn, after a pause. */
		void BeginRound(const FGameDef& D, FGameState& G, double Pause) const
		{
			G.Wait = G.Clock + Pause;
			if (D.Type == EGameType::Aim)
			{
				const double Z = std::min(0.95, std::max(0.02, D.Zone));
				G.ZoneAt = Z * 0.5 + G.Rng.Unit() * (1.0 - Z);
				G.Phase = G.Rng.Unit();
				G.RoundFrom = G.Wait;
				G.Marker = MarkerAt(D, G, G.Wait);
			}
			else if (D.Type == EGameType::Rally)
			{
				// a serve: the ball leaves the other bat (or the wall) when the pause ends
				G.bAway = false;
				G.bOppMisses = false;
				G.Hits = 0;
				G.Flight = 1.0 / std::min(5.0, std::max(0.1, D.Speed));
				G.Window = std::max(MinWindow, D.Zone);
				G.HitAt = G.Wait;
				G.Arrive = G.HitAt + G.Flight;
			}
			else if (D.Type == EGameType::Duel)
			{
				// the opponent's move by their style, and the look that may betray it (the honest ones show it more often)
				static const double Even[3] = { 1.0 / 3.0, 1.0 / 3.0, 1.0 / 3.0 };
				const FRegular* R = RegularOf(G);
				const double* Lean = R ? R->Lean : Even;
				double Roll = G.Rng.Unit() * (Lean[0] + Lean[1] + Lean[2]);
				int Move = 0;
				while (Move < 2 && Roll >= Lean[Move])
				{
					Roll -= Lean[Move];
					++Move;
				}
				// the hero's last move won the turn: a regular may expect it again and play the one that beats it (the better
				// they are, the likelier); their look still betrays the move they settle on as often as ever
				if (R && G.Round > 0 && G.HeroMove >= 0 && G.Beat == EGameBeat::TurnWon && G.Rng.Unit() < DuelAdaptBase + DuelAdaptSkill * (double)R->Skill)
				{
					Move = (G.HeroMove + 1) % 3;
				}
				G.OppMove = Move;
				const bool bHonest = G.Rng.Unit() < (R ? R->Honesty : 0.6);
				G.Tell = bHonest ? Move : (Move + 1 + G.Rng.Below(2)) % 3;
			}
		}

		/** An aim throw (bPressed false: not made in time): a bull 2, the zone 1; the opponent throws too. */
		void Throw(const FGameDef& D, FGameState& G, bool bPressed) const
		{
			int Points = 0;
			if (bPressed)
			{
				const double Off = std::fabs(G.Marker - G.ZoneAt);
				Points = Off <= D.Zone / 6.0 ? 2 : Off <= D.Zone * 0.5 ? 1 : 0;
			}
			G.Score += Points;
			SetBeat(G, Points == 2 ? EGameBeat::Bull : Points == 1 ? EGameBeat::Hit : EGameBeat::Miss);
			if (const FRegular* R = RegularOf(G))
			{
				const double Roll = G.Rng.Unit();
				G.OppScore += Roll < 0.3 * (double)R->Skill ? 2 : Roll < 0.25 + 0.6 * (double)R->Skill ? 1 : 0;
			}
			++G.Round;
			if (G.Round >= std::max(1, D.Rounds))
			{
				EndGame(D, G);
			}
			else
			{
				BeginRound(D, G, AimPause);
			}
		}

		/** A rally's point is over: with an opponent it is counted (first to Need); alone the rally was the game. */
		void RallyPoint(const FGameDef& D, FGameState& G, bool bWon, EGameBeat B) const
		{
			SetBeat(G, B);
			++G.Round;
			if (!RegularOf(G))
			{
				G.Score = G.Hits;
				EndGame(D, G);
				return;
			}
			if (bWon)
			{
				++G.Score;
			}
			else
			{
				++G.OppScore;
			}
			if (G.Score >= D.Need || G.OppScore >= D.Need)
			{
				EndGame(D, G);
			}
			else
			{
				BeginRound(D, G, RallyPause);
			}
		}

		/** Over: against somebody the higher score wins (equal: a draw); alone Need wins and half of it is a draw (close). */
		void EndGame(const FGameDef& D, FGameState& G) const
		{
			G.bOver = true;
			G.Wait = G.Clock + EndPause;
			if (RegularOf(G) || D.Type == EGameType::Duel)
			{
				G.Result = G.Score > G.OppScore ? EGameResult::Win : G.Score < G.OppScore ? EGameResult::Lose : EGameResult::Draw;
				return;
			}
			const int Got = D.Type == EGameType::Rally ? G.Hits : G.Score;
			G.Result = Got >= D.Need ? EGameResult::Win : Got * 2 >= D.Need ? EGameResult::Draw : EGameResult::Lose;
		}

		static void ReadLines(const LyudJson::FValue& List, FAct& Into)
		{
			for (const LyudJson::FValue& L : List.Items)
			{
				FLine Line;
				if (L.Type == LyudJson::FValue::String)
				{
					Line.Key = L.Str;
				}
				else if (L.Type == LyudJson::FValue::Object)
				{
					ReadLine(L, Line);
				}
				if (!Line.Key.empty())
				{
					Into.Lines.push_back(Line);
				}
			}
		}

		/** An act's "game" (see FGameDef; interiors.py writes every field). */
		static FGameDef ReadGame(const LyudJson::FValue& V)
		{
			FGameDef D;
			D.Type = GameTypeOf(V["type"].S());
			D.Title = V["title"].S();
			D.Keys = V["keys"].S();
			D.Rounds = std::max(1, V["rounds"].I(D.Type == EGameType::Duel ? 3 : 5));
			D.Need = std::max(1, V["need"].I(D.Type == EGameType::Rally ? 3 : 5));
			D.Speed = std::min(5.0, std::max(0.1, (double)V["speed"].F(D.Type == EGameType::Rally ? 0.9f : 0.6f)));
			D.Zone = std::min(1.5, std::max(0.02, (double)V["zone"].F(D.Type == EGameType::Rally ? 0.45f : 0.2f)));
			D.Shrink = std::min(1.0, std::max(0.5, (double)V["shrink"].F(0.88f)));
			D.Pace = std::min(1.5, std::max(1.0, (double)V["pace"].F(1.05f)));
			D.Vs = V["vs"].S();
			for (const LyudJson::FValue& M : V["moves"].Items)
			{
				FGameMove Move;
				Move.Key = M["k"].S();
				Move.Tell = M["tell"].S();
				Move.Power = std::max(1, M["power"].I(1));
				D.Moves.push_back(Move);
			}
			if (D.Type == EGameType::Duel)
			{
				D.Moves.resize(3);     // a duel always has three moves (an empty key shows nothing)
			}
			static const char* const Names[3] = { "win", "lose", "draw" };
			for (int I = 0; I < 3; ++I)
			{
				D.Results[I].Id = Names[I];
				D.Results[I].Target = Names[I];
				ReadLines(V[Names[I]], D.Results[I]);
			}
			D.Collect = V["collect"].S();
			for (const LyudJson::FValue& P : V["prize"].Items)
			{
				const std::string Item = P.Type == LyudJson::FValue::Array ? P[0].S() : P.S();
				const int Count = P.Type == LyudJson::FValue::Array ? P[1].I(1) : 1;
				if (!Item.empty() && Count > 0)
				{
					D.Prize.emplace_back(Item, Count);
				}
			}
			D.Daily = std::max(0, V["daily"].I(0));
			D.PayPoint = std::min(100, std::max(0, V["pay"].I(0)));
			const LyudJson::FValue& Sounds = V["sounds"];
			D.SoundHit = Sounds["hit"].S();
			D.SoundMiss = Sounds["miss"].S();
			D.SoundEnd = Sounds["end"].S();
			return D;
		}

		/** A regular: their style gives how they pick duel moves and how readable their look is (the better, the less). */
		static FRegular ReadRegular(const std::string& Id, const LyudJson::FValue& V)
		{
			FRegular R;
			R.Id = Id;
			R.Name = V["name"].S();
			R.Style = V["style"].S("steady");
			R.Skill = std::min(1.f, std::max(0.f, V["skill"].F(0.5f)));
			for (const LyudJson::FValue& P : V["plays"].Items)
			{
				R.Plays.push_back(P.S());
			}
			for (const LyudJson::FValue& P : V["plots"].Items)
			{
				R.Plots.push_back(P.S());
			}
			R.Hello = V["hello"].S();
			R.SaysWin = V["win"].S();
			R.SaysLose = V["lose"].S();
			const int Fav = R.Style == "bold" ? 0 : R.Style == "careful" ? 1 : R.Style == "tricky" ? 2 : -1;
			for (int I = 0; I < 3; ++I)
			{
				R.Lean[I] = Fav < 0 ? 1.0 / 3.0 : (I == Fav ? 0.6 : 0.2);
			}
			R.Honesty = std::min(0.85, std::max(0.35, 0.9 - 0.5 * (double)R.Skill - (R.Style == "tricky" ? 0.15 : 0.0)));
			return R;
		}

		/** How far off the line of sight a thing of this kind may be and still be looked at (cm, at the eye). */
		static double Slack(const FThing& T)
		{
			const std::string& K = T.Kind;
			if (K == "bed" || K == "counter" || K == "shelf" || K == "screen" || K == "sport" || K == "play")
			{
				return 45.0;
			}
			if (K == "take")
			{
				return 18.0;
			}
			return 30.0;
		}

		static bool Score1(const FThing& T, const FVec& Eye, const FVec& Dir, double Reach, double& Score)
		{
			const FVec D{ T.At.X - Eye.X, T.At.Y - Eye.Y, T.At.Z - Eye.Z };
			const double Len = std::sqrt(D.X * D.X + D.Y * D.Y + D.Z * D.Z);
			if (Len > Reach || std::fabs(D.Z) > 220.0)
			{
				return false;
			}
			const double Along = D.X * Dir.X + D.Y * Dir.Y + D.Z * Dir.Z;
			if (Along <= 1.0 && Len > 30.0)
			{
				return false;     // behind or beside the eye
			}
			const double LX = D.X - Along * Dir.X, LY = D.Y - Along * Dir.Y, LZ = D.Z - Along * Dir.Z;
			const double Lateral = std::sqrt(LX * LX + LY * LY + LZ * LZ);
			const double Allowed = Slack(T) + 0.22 * (Along > 0.0 ? Along : 0.0);
			if (Lateral > Allowed)
			{
				return false;
			}
			Score = Lateral / Allowed + 0.35 * Len / Reach;
			return true;
		}

		void BuildGrid()
		{
			Grid.clear();
			for (int I = 0; I < (int)Things.size(); ++I)
			{
				const FVec& P = Things[I].At;
				Grid[Key(CellOf(P.X), CellOf(P.Y))].push_back(I);
				if (I == 0)
				{
					BoxMin = BoxMax = P;
				}
				BoxMin.X = std::min(BoxMin.X, P.X);
				BoxMin.Y = std::min(BoxMin.Y, P.Y);
				BoxMin.Z = std::min(BoxMin.Z, P.Z);
				BoxMax.X = std::max(BoxMax.X, P.X);
				BoxMax.Y = std::max(BoxMax.Y, P.Y);
				BoxMax.Z = std::max(BoxMax.Z, P.Z);
			}
		}

		/** A line with its conditions: {"k", "h", "d", "date", "after", "every"} (see FLine). */
		static void ReadLine(const LyudJson::FValue& L, FLine& Line)
		{
			Line.Key = L["k"].S();
			const LyudJson::FValue& H = L["h"];
			if (H.Type == LyudJson::FValue::Array && H.Size() >= 2)
			{
				Line.HourFrom = H[0].F(0.f);
				Line.HourTo = H[1].F(24.f);
			}
			if (L["d"].Type == LyudJson::FValue::String)
			{
				Line.Days = ParseDays(L["d"].S());
			}
			const LyudJson::FValue& Date = L["date"];
			if (Date.Type == LyudJson::FValue::String)
			{
				Line.DateFrom = Line.DateTo = ParseMonthDay(Date.Str);
			}
			else if (Date.Type == LyudJson::FValue::Array && Date.Size() >= 2)
			{
				Line.DateFrom = ParseMonthDay(Date[0].S());
				Line.DateTo = ParseMonthDay(Date[1].S());
				if (Line.DateFrom < 0 || Line.DateTo < 0)
				{
					Line.DateFrom = Line.DateTo = -1;
				}
			}
			Line.After = L["after"].I(0);
			Line.Before = L["before"].I(0);
			Line.bOnce = L["once"].Type == LyudJson::FValue::Bool ? L["once"].B : L["once"].I(0) != 0;
			const LyudJson::FValue& Every = L["every"];
			if (Every.Type == LyudJson::FValue::Array && Every.Size() >= 1)
			{
				Line.Every = Every[0].I(0);
				Line.EveryAt = Every[1].I(0);
			}
			else
			{
				Line.Every = Every.I(0);
			}
			if (Line.Every > 1)
			{
				Line.EveryAt = ((Line.EveryAt % Line.Every) + Line.Every) % Line.Every;
			}
			const LyudJson::FValue& Fest = L["festival"];
			if (Fest.Type == LyudJson::FValue::String)
			{
				Line.Festival = Fest.Str == "any" ? EFestivalCond::Any : Fest.Str == "none" ? EFestivalCond::NotToday : EFestivalCond::Ids;
				if (Line.Festival == EFestivalCond::Ids)
				{
					Line.FestivalIds.push_back(Fest.Str);
				}
			}
			else if (Fest.Type == LyudJson::FValue::Array && Fest.Size() > 0)
			{
				Line.Festival = EFestivalCond::Ids;
				for (const LyudJson::FValue& F : Fest.Items)
				{
					Line.FestivalIds.push_back(F.S());
				}
			}
			const LyudJson::FValue& Wx = L["weather"];
			auto AddWeather = [&Line](const std::string& Word)
			{
				if (!Word.empty() && Word[0] == '!')
				{
					Line.WeatherNot = (uint8_t)(Line.WeatherNot | WeatherBit(Word.substr(1)));
				}
				else
				{
					Line.Weather = (uint8_t)(Line.Weather | WeatherBit(Word));
				}
			};
			if (Wx.Type == LyudJson::FValue::String)
			{
				AddWeather(Wx.Str);
			}
			for (const LyudJson::FValue& Word : Wx.Items)
			{
				AddWeather(Word.S());
			}
			if (Wx.Type != LyudJson::FValue::Null && Line.Weather == 0 && Line.WeatherNot == 0)
			{
				Line.Days = 0;     // only unknown words: never shown (not "no condition": a line for the snow must not show in July)
			}
			Line.Have = L["have"].S();
			const LyudJson::FValue& Count = L["count"];
			if (Count.Type == LyudJson::FValue::Array && Count.Size() >= 2)
			{
				Line.CountSet = Count[0].S();
				Line.CountMin = Count[1].I(0);
			}
			Line.Collect = L["collect"].S();
			Line.Pay = std::min(500, std::max(0, L["pay"].I(0)));
			Line.ReadText = L["read"].S();
			Line.Did = L["did"].S();
			Line.Heard = L["heard"].S();
			Line.Stay = L["stay"].S();
			Line.Rumour = L["rumour"].S();
			Line.Quest = L["quest"].S();
			FLine::ReadFlags(L["flag"], Line.Flags);
		}

		/** A topic of "topics": {"k": title key, "lines": [line], <line conditions: when it is offered>, "once": true (offered until
		 *  heard), "collect": "set/piece" (heard the first time)}. */
		static FTopic ReadTopic(const std::string& Id, const LyudJson::FValue& V)
		{
			FTopic T;
			T.Id = Id;
			T.Title = V["k"].S();
			ReadLine(V, T.When);
			T.When.Key.clear();
			T.When.bOnce = false;
			T.When.Collect.clear();
			T.bOnce = V["once"].Type == LyudJson::FValue::Bool ? V["once"].B : V["once"].I(0) != 0;
			T.bEverywhere = V["everywhere"].Type == LyudJson::FValue::Bool ? V["everywhere"].B : V["everywhere"].I(0) != 0;
			T.Collect = V["collect"].S();
			for (const LyudJson::FValue& L : V["lines"].Items)
			{
				FLine Line;
				if (L.Type == LyudJson::FValue::String)
				{
					Line.Key = L.Str;
				}
				else if (L.Type == LyudJson::FValue::Object)
				{
					ReadLine(L, Line);
				}
				if (!Line.Key.empty())
				{
					T.Lines.push_back(Line);
				}
			}
			return T;
		}

		/** A list of topic ids (an act's or a thing's "topics"): those the file has, each once. */
		void ReadTopicList(const LyudJson::FValue& List, std::vector<int>& Into) const
		{
			for (const LyudJson::FValue& Id : List.Items)
			{
				const int Found = FindTopic(Id.S());
				if (Found >= 0 && std::find(Into.begin(), Into.end(), Found) == Into.end())
				{
					Into.push_back(Found);
				}
			}
		}

		/** "tones": {"<id>": {"loop", "asset", "volume", "shots": [ids], "every": [min, max] s, "shot_volume", "closed": tone id}},
		 *  "plot_tones": {"<plot>": "<tone id>"}. Volumes are clamped to 0..1, the pause between one-shots to 2..600 s. */
		void ReadTones(const LyudJson::FValue& Defs, const LyudJson::FValue& ByPlot)
		{
			std::vector<std::string> ClosedIds;
			std::vector<std::string> NightIds;
			std::vector<std::vector<std::pair<uint8_t, std::string>>> WeatherIds;
			for (const auto& Field : Defs.Fields)
			{
				FTone T;
				T.Id = Field.first;
				const LyudJson::FValue& V = Field.second;
				T.Loop = V["loop"].S();
				T.Asset = V["asset"].S();
				T.Volume = std::min(1.f, std::max(0.f, V["volume"].F(0.3f)));
				for (const LyudJson::FValue& S : V["shots"].Items)
				{
					if (!S.S().empty())
					{
						T.Shots.push_back(S.S());
					}
				}
				const LyudJson::FValue& Every = V["every"];
				T.EveryMin = std::min(600.f, std::max(2.f, Every[0].F(12.f)));
				T.EveryMax = std::min(600.f, std::max(T.EveryMin, Every[1].F(T.EveryMin)));
				T.ShotVolume = std::min(1.f, std::max(0.f, V["shot_volume"].F(0.5f)));
				T.Windows = std::min(1.f, std::max(0.f, V["windows"].F(0.f)));
				T.NightFrom = std::min(24.f, std::max(0.f, V["night_hours"][0].F(23.f)));
				T.NightTo = std::min(24.f, std::max(0.f, V["night_hours"][1].F(7.f)));
				{
					const std::string ToneFloor = V["floor"].S();
					T.Floor = ToneFloor == "wood" ? 1 : ToneFloor == "tile" ? 2 : ToneFloor == "lino" ? 3 : ToneFloor == "carpet" ? 4 : 0;
				}
				if (ToneIndex.count(T.Id) == 0)
				{
					ToneIndex[T.Id] = (int)Tones.size();
					ClosedIds.push_back(V["closed"].S());
					NightIds.push_back(V["night"].S());
					std::vector<std::pair<uint8_t, std::string>> ByWord;
					for (const auto& Wx : V["weather"].Fields)
					{
						const uint8_t Bit = WeatherBit(Wx.first);
						if (Bit != 0 && !Wx.second.S().empty())
						{
							ByWord.emplace_back(Bit, Wx.second.S());
						}
					}
					WeatherIds.push_back(std::move(ByWord));
					Tones.push_back(std::move(T));
				}
			}
			for (size_t I = 0; I < Tones.size(); ++I)
			{
				const int C = ClosedIds[I].empty() ? -1 : FindTone(ClosedIds[I]);
				Tones[I].Closed = C == (int)I ? -1 : C;
				const int Nt = NightIds[I].empty() ? -1 : FindTone(NightIds[I]);
				Tones[I].Night = Nt == (int)I ? -1 : Nt;
				for (const auto& Wx : WeatherIds[I])
				{
					const int Alt = FindTone(Wx.second);
					if (Alt >= 0 && Alt != (int)I)
					{
						Tones[I].ByWeather.emplace_back(Wx.first, Alt);
					}
				}
			}
			for (const auto& Field : ByPlot.Fields)
			{
				const int Tone = FindTone(Field.second.S());
				if (Tone >= 0)
				{
					PlotTone[Field.first] = Tone;
				}
			}
		}

		static FAct ReadAct(const std::string& Id, const LyudJson::FValue& V)
		{
			FAct A;
			A.Id = Id;
			A.Prompt = V["prompt"].S("city.act.use.prompt");
			A.Title = V["title"].S();
			for (const LyudJson::FValue& L : V["lines"].Items)
			{
				FLine Line;
				if (L.Type == LyudJson::FValue::String)
				{
					Line.Key = L.Str;
				}
				else if (L.Type == LyudJson::FValue::Object)
				{
					ReadLine(L, Line);
				}
				if (!Line.Key.empty())
				{
					A.Lines.push_back(Line);
				}
			}
			A.bDaily = V["rotate"].S() == "daily";
			A.Minutes = V["minutes"].I(0);
			A.Until = V["until"].I(-1);
			if (A.Until > 23)
			{
				A.Until = -1;
			}
			A.UntilName = V["until"].S();
			A.Price = V["price"].I(0);
			for (const LyudJson::FValue& G : V["give"].Items)
			{
				// [["item", n]], ["item"] or [{"item": .., "count": ..}]
				std::string Item;
				int Count = 1;
				if (G.Type == LyudJson::FValue::Array)
				{
					Item = G[0].S();
					Count = G[1].I(1);
				}
				else if (G.Type == LyudJson::FValue::Object)
				{
					Item = G["item"].S();
					Count = G["count"].I(1);
				}
				else
				{
					Item = G.S();
				}
				if (!Item.empty() && Count > 0)
				{
					A.Give.emplace_back(Item, Count);
				}
			}
			A.NeedsItem = V["needs_item"].S();
			A.NeedsStaff = V["needs_staff"].S();
			A.Pose = V["pose"].S("stand");
			if (A.Pose.empty())
			{
				A.Pose = "stand";
			}
			A.Sound = V["sound"].S();
			A.Event = V["event"].S();
			A.Target = V["target"].S();
			A.Daily = V["daily"].I(0);
			A.Shop = V["shop"].S();
			A.Screen = V["screen"].S();
			A.Open = V["open"].S();
			A.bFade = V["fade"].Type == LyudJson::FValue::Bool ? V["fade"].B : V["fade"].I(0) != 0;
			A.bAnyHour = V["any_hour"].Type == LyudJson::FValue::Bool ? V["any_hour"].B : (A.Pose == "sit" || A.Pose == "lie");
			A.Collect = V["collect"].S();
			A.bSleep = V["sleep"].Type == LyudJson::FValue::Bool ? V["sleep"].B : V["sleep"].I(0) != 0;
			const LyudJson::FValue& StayField = V["stay"];
			A.StayId = StayField["id"].S();
			A.StayDays = A.StayId.empty() ? 0 : std::min(60, std::max(0, StayField["days"].I(0)));
			A.NeedsStay = V["needs_stay"].S();
			FLine::ReadFlags(V["flag"], A.Flags);
			A.Window = std::min(1.f, std::max(0.f, V["window"].F(0.f)));
			return A;
		}

		/** The default act of a thing's kind (made once per kind, per item for "take", per role for "counter"). */
		int DefaultAct(const FThing& T)
		{
			std::string Id = "_" + T.Kind;
			const std::string Item = T.Prop("item");
			const std::string Role = T.Prop("role");
			if (T.Kind == "take" && !Item.empty())
			{
				Id += ":" + Item;
			}
			if (T.Kind == "counter" && !Role.empty())
			{
				Id += ":" + Role;
			}
			const auto Found = ActIndex.find(Id);
			if (Found != ActIndex.end())
			{
				return Found->second;
			}
			FAct A;
			A.Id = Id;
			const std::string& K = T.Kind;
			auto Lines = [&A](const std::string& Base, int N)
			{
				for (int I = 1; I <= N; ++I)
				{
					FLine Line;
					Line.Key = Base + "." + std::to_string(I);
					A.Lines.push_back(Line);
				}
			};
			if (K == "seat")
			{
				A.Prompt = "city.act.sit.prompt";
				A.Pose = "sit";
				A.Event = "sit";
				A.bAnyHour = true;
			}
			else if (K == "bed")
			{
				A.Prompt = "city.act.bed.prompt";
				A.Pose = "lie";
				A.Minutes = (int)(T.PropF("rest_hours", 2.f) * 60.f);
				A.bFade = true;
				A.Event = "rest";
				A.bAnyHour = true;
				Lines("city.act.bed", 2);
			}
			else if (K == "shelf")
			{
				A.Prompt = "city.act.shelf.prompt";
				A.Minutes = 10;
				A.Sound = "diary_page";
				A.Event = "read";
				A.Target = T.Prop("topic");
				Lines("city.act.shelf", 3);
			}
			else if (K == "board")
			{
				A.Prompt = "city.act.board.prompt";
				A.Event = "look";
				A.Target = T.Prop("topic");
				Lines("city.act.board", 3);
			}
			else if (K == "counter")
			{
				A.Prompt = "city.act.counter.prompt";
				A.NeedsStaff = Role;
				A.Event = "talk";
				A.Target = Role;
				Lines("city.act.counter", 2);
			}
			else if (K == "machine")
			{
				A.Prompt = "city.act.machine.prompt";
				A.Minutes = 5;
				A.Event = "machine";
				A.Target = T.Prop("what");
				Lines("city.act.machine", 2);
			}
			else if (K == "play")
			{
				A.Prompt = "city.act.play.prompt";
				A.Minutes = 20;
				A.Event = "play";
				A.Target = T.Prop("what");
				Lines("city.act.play", 2);
			}
			else if (K == "sport")
			{
				A.Prompt = "city.act.sport.prompt";
				A.Minutes = 15;
				A.Event = "sport";
				A.Target = T.Prop("what");
				Lines("city.act.sport", 2);
			}
			else if (K == "craft")
			{
				A.Prompt = "city.act.craft.prompt";
				A.Minutes = 30;
				A.Event = "craft";
				A.Target = T.Prop("what");
				Lines("city.act.craft", 2);
			}
			else if (K == "screen")
			{
				A.Prompt = "city.act.screen.prompt";
				A.Minutes = 30;
				A.bFade = true;
				A.Event = "watch";
				A.Target = T.Prop("what");
				Lines("city.act.screen", 2);
			}
			else if (K == "take")
			{
				A.Prompt = "city.act.take.prompt";
				A.Daily = 1;
				A.Event = "take";
				A.Target = Item;
				if (!Item.empty())
				{
					A.Give.emplace_back(Item, 1);
				}
				Lines("city.act.take", 1);
			}
			else if (K == "door")
			{
				A.Prompt = "city.act.door.prompt";
				A.Event = "look";
				A.Target = T.Prop("to");
				A.bAnyHour = true;
				Lines("city.act.door", 1);
			}
			else
			{
				A.Prompt = "city.act.use.prompt";
				Lines("city.act.board", 3);
			}
			if (A.Target.empty())
			{
				A.Target = K;
			}
			const int Index = (int)Acts.size();
			ActIndex[Id] = Index;
			Acts.push_back(std::move(A));
			return Index;
		}
	};
}

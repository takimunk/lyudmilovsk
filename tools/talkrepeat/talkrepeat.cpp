// What a player hears from the townsfolk over a week (docs/audits/residents_talk_1222.md): the town's real people, the
// real line picker (Private/People/TownBarks.cpp) and the rules of ULyudTownTalkSubsystem (TownTalk.cpp: who is near
// enough, the greeting once a day within 3.5 m, a line every ~9 s from somebody in view within 14 m who hasn't spoken for
// 90 s, an exchange now and then, a word about him by the town's rumours, how well they know him by the days greeted),
// with the hero walking a typical route twice a day: the club, the streets, the market, the promenade, the beach, a bench.
//   tools/talkrepeat/run.sh [month] [lang]      (month 1..12, 10 by default; lang for the samples: ru, en, ja)
// Reports: lines heard a day; how soon the same line comes back (game minutes); the share of generic lines (no
// condition on the moment, on him or on who they are); lines by temper and by job; condition values never heard.
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleSim.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleManners.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/TownBarks.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/TownRumours.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace LyudPeople;
using LyudBarks::EKind;
using LyudBarks::FBook;
using LyudBarks::FNow;
using LyudBarks::FSet;
using LyudBarks::FWho;

static const char* DataDir = "unreal/Lyudmilovsk/Content/PeopleData";
static const char* AnimalsDir = std::getenv("LYUD_ANIMALS_DIR") && *std::getenv("LYUD_ANIMALS_DIR") ? std::getenv("LYUD_ANIMALS_DIR") : "unreal/Lyudmilovsk/Content/AnimalsData";
static const char* BarksFile = "unreal/Lyudmilovsk/Content/Dialogue/town_barks.txt";
static const char* LocDir = "unreal/Lyudmilovsk/Content/Localization";

static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream SS;
	SS << F.rdbuf();
	return SS.str();
}

static void LoadTable(const std::string& Path, std::map<std::string, std::string>& Out)
{
	LyudJson::FValue J;
	std::string Err;
	if (LyudJson::Parse(ReadFile(Path), J, Err) && J.Type == LyudJson::FValue::Object)
	{
		for (const auto& F : J.Fields)
		{
			Out[F.first] = F.second.S();
		}
	}
}

static uint32_t Rng = 12345u;
static float Rand01()
{
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return (float)(Rng & 0xFFFFFF) / (float)0x1000000;
}

/** A day's sky by the hour: what ULyudWeatherSubsystem would give. */
struct FSky { const char* Name; float Cloud, Rain, Snow, Fog, TempC, Wet, WindMs; };

/** The week's weather, a day each (morning, evening), for the month's season. */
static FSky SkyOf(int Month, int Day, float Hour)
{
	const bool bWinter = Month == 12 || Month <= 2;
	const bool bSummer = Month >= 6 && Month <= 8;
	const float Base = bWinter ? -3.f : bSummer ? 21.f : (Month == 3 || Month == 11) ? 3.f : 10.f;
	const bool bEve = Hour >= 15.f;
	switch (Day)
	{
	case 0: return { "clear", 0.15f, 0.f, 0.f, 0.f, Base, 0.f, 4.f };
	case 1: return bEve ? FSky{ bWinter ? "snow" : "rain", 0.95f, 2.f, bWinter ? 1.f : 0.f, 0.2f, Base - 1.f, 0.8f, 6.f }
	                    : FSky{ "overcast", 0.9f, 0.f, 0.f, 0.1f, Base - 1.f, 0.1f, 5.f };
	case 2: return { bWinter ? "snow" : "rain", 0.95f, 2.f, bWinter ? 1.f : 0.f, 0.2f, Base - 2.f, 0.8f, 7.f };
	case 3: return bEve ? FSky{ "clear", 0.2f, 0.f, 0.f, 0.f, Base, 0.3f, 2.f } : FSky{ "fog", 0.5f, 0.f, 0.f, 0.8f, Base - 2.f, 0.3f, 1.f };
	case 4: return { "windy", 0.4f, 0.f, 0.f, 0.f, Base, 0.f, 11.f };
	case 5: return { bSummer ? "hot" : "clear", 0.1f, 0.f, 0.f, 0.f, Base + (bSummer ? 5.f : 2.f), 0.f, 3.f };
	default: return bEve ? FSky{ "calm", 0.2f, 0.f, 0.f, 0.f, Base + 1.f, 0.f, 0.8f } : FSky{ "overcast", 0.85f, 0.f, 0.f, 0.f, Base, 0.f, 4.f };
	}
}

/** Sunrise and sunset by the month over the Baltic (55 N), roughly. */
static void SunOf(int Month, float& Rise, float& Set)
{
	static const float R[12] = { 9.0f, 8.2f, 7.2f, 6.1f, 5.1f, 4.6f, 4.9f, 5.8f, 6.8f, 7.75f, 8.4f, 9.1f };
	static const float S[12] = { 16.2f, 17.2f, 18.2f, 20.1f, 21.0f, 21.7f, 21.5f, 20.6f, 19.3f, 17.25f, 16.2f, 15.8f };
	Rise = R[(Month - 1) % 12];
	Set = S[(Month - 1) % 12];
}

/** A stop on the hero's way: a place of this kind (the nearest one to where he is), and how long he stays. */
struct FStop { const char* Kind; float Minutes; };
struct FOuting { float From; std::vector<FStop> Stops; };
/** The two outings of each day of the week (Monday first): from the club, round the town and back. */
static std::vector<FOuting> OutingsOf(int Day)
{
	switch (Day % 7)
	{
	case 0: return { { 9.5f, { { "club", 40 }, { "square", 15 }, { "market", 30 }, { "promenade", 30 }, { "club", 20 } } },
	                 { 17.f, { { "promenade", 30 }, { "bench", 20 }, { "cafe", 15 }, { "club", 40 } } } };
	case 1: return { { 10.f, { { "club", 30 }, { "shop_front", 15 }, { "library", 20 }, { "square", 20 }, { "club", 20 } } },
	                 { 16.5f, { { "beach", 30 }, { "promenade", 30 }, { "bench", 15 }, { "club", 30 } } } };
	case 2: return { { 9.f, { { "club", 40 }, { "market", 30 }, { "kiosk", 10 }, { "town_square", 20 }, { "club", 20 } } },
	                 { 18.f, { { "cafe", 20 }, { "promenade", 30 }, { "fountain", 15 }, { "club", 40 } } } };
	case 3: return { { 8.f, { { "promenade", 30 }, { "beach", 30 }, { "pier", 20 }, { "club", 30 } } },
	                 { 15.f, { { "square", 20 }, { "shop_front", 20 }, { "bench", 20 }, { "playground", 15 }, { "club", 30 } } } };
	case 4: return { { 10.f, { { "club", 30 }, { "market", 30 }, { "promenade", 20 }, { "beach", 20 }, { "club", 20 } } },
	                 { 18.f, { { "promenade", 40 }, { "square", 20 }, { "cafe", 20 }, { "club", 30 } } } };
	case 5: return { { 10.f, { { "market", 40 }, { "fair", 30 }, { "promenade", 30 }, { "beach", 30 } } },
	                 { 17.f, { { "fair", 30 }, { "square", 30 }, { "promenade", 40 }, { "club", 30 } } } };
	default: return { { 11.f, { { "promenade", 40 }, { "beach", 40 }, { "bench", 20 }, { "park", 20 } } },
	                  { 17.5f, { { "square", 30 }, { "promenade", 30 }, { "fountain", 15 }, { "club", 40 } } } };
	}
}

struct FHeard
{
	double At;          // sim seconds
	int Set;
	std::string Key;
	int Speaker;
	EKind Kind;
};

/** What a set's lines notice: the moment (hours, months, weekday, sun, weather, holiday), him (met, bond, a rumour, near),
 *  who they are (temper, job, age, the day they have), what they are at (doing, where, pose, gathering, hands, things). */
struct FSetClass { bool bMoment = false, bHero = false, bPersona = false, bDoing = false; };
static FSetClass Classify(const FSet& S)
{
	FSetClass C;
	C.bMoment = !S.Hours.Empty() || !S.Months.Empty() || !S.Weekday.Empty() || !S.Sun.Empty() || !S.Weather.Empty() || !S.Festival.Empty() || !S.Phase.Empty();
	C.bHero = !S.A.Met.Empty() || !S.A.Bond.Empty() || !S.A.Heard.Empty() || S.A.bNearHero || S.Kind == EKind::Greet;
	C.bPersona = !S.A.Temper.Empty() || !S.A.Job.Empty() || !S.A.Today.Empty() || !S.A.Chrono.Empty() || !S.A.Need.Empty();
	C.bDoing = !S.A.Doing.Empty() || !S.A.Pose.Empty() || !S.A.Gather.Empty() || !S.A.Manner.Empty() || !S.A.Has.Empty()
		|| std::any_of(S.A.At.Yes.begin(), S.A.At.Yes.end(), [](const std::string& A) { return A != "outdoors" && A != "indoors"; });
	return C;
}

int main(int Argc, char** Argv)
{
	const int Month = Argc > 1 ? std::max(1, std::min(12, std::atoi(Argv[1]))) : 10;
	const std::string Lang = Argc > 2 ? Argv[2] : "en";
	const bool bQuiet = std::getenv("TALK_QUIET") != nullptr;
	FBook Book;
	Book.Seed(20261222u);
	if (!Book.Parse(ReadFile(BarksFile)))
	{
		std::printf("town_barks.txt: %s\n", Book.LastError.c_str());
		return 1;
	}
	std::map<std::string, std::string> Words, Names;
	LoadTable(std::string(LocDir) + "/barks/strings_" + Lang + ".json", Words);
	LoadTable(std::string(LocDir) + "/town/strings_" + Lang + ".json", Names);

	FWorld W;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	FManners M;
	if (!M.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		std::printf("manners.json: %s\n", M.LastError.c_str());
		return 1;
	}
	M.Bind(W);
	M.ApplyLikes(W);
	LyudRumour::FTown Town;
	Town.Load(ReadFile(std::string(DataDir) + "/rumours.json"));
	LyudRumour::FTies Ties;
	LyudRumour::BuildTies(W, Ties, Town.FarM, Town.BigGroup, Town.GroupLinks);

	// the places he goes to, by kind
	std::map<std::string, std::vector<int>> ByKind;
	for (size_t I = 0; I < W.Places.size(); I++)
	{
		const FPlace& Pl = W.Places[I];
		if (Pl.Island == 0 || Pl.Island == 1)
		{
			ByKind[Pl.Kind].push_back((int)I);
		}
	}
	auto Nearest = [&](const char* Kind, const V3& From) -> V3
	{
		const auto It = ByKind.find(Kind);
		if (It == ByKind.end() || It->second.empty())
		{
			return From;
		}
		// not always the nearest: one of the three nearest, so the week sees a few benches, shops, stretches of the front
		std::vector<std::pair<float, int>> D;
		for (int I : It->second)
		{
			D.push_back({ (W.Places[(size_t)I].Portal - From).Len2D(), I });
		}
		std::sort(D.begin(), D.end());
		const size_t Pick = std::min(D.size() - 1, (size_t)(Rand01() * 3.f));
		return W.Places[(size_t)D[Pick].second].Portal;
	};
	V3 ClubAt = ByKind.count("club") ? W.Places[(size_t)ByKind["club"][0]].Portal : W.Places[0].Portal;

	float Rise = 7.75f, SetH = 17.25f;
	SunOf(Month, Rise, SetH);
	const int Num = (int)W.People.size();
	std::vector<int> GreetedDay(Num, -1), MetDays(Num, 0), MetLastDay(Num, -1);
	std::vector<double> LastSpoke(Num, -1e9);
	std::vector<FHeard> Heard;
	double LastRemark = -1e9;
	FWho Who, Other;
	FNow Now;
	FMannerNow MNow;
	std::vector<int> Near;
	int ExchangeLeft = 0;
	double NextBarkAt = 0.0, NextGreetAt = 0.0;
	// the hero's deeds that the town talks of (docs/town_rumours.md): one a day from Tuesday, witnessed by whoever is near
	struct FDeed { int Day; float Hour; const char* Event; const char* Target; };
	const FDeed Deeds[] = {
		{ 1, 11.f, "stamp", "work_book/kiosk" }, { 2, 10.f, "fish_caught", "fish_perch" }, { 3, 16.f, "cup_won", "cog_chess" },
		{ 4, 11.f, "bird_tamed", "herring_gull" }, { 5, 18.f, "beat", "npc.t_sorokin_gennady.name" }, { 6, 12.f, "play_tune", "fur_elise" },
	};
	std::set<int> DeedsDone;
	std::map<int, int> SamplesPrinted;
	const double Start = 4.0 * 3600.0;      // Monday 04:00
	W.Week = 0;
	W.Time = Start;
	W.Hour = 4.f;
	W.Weekday = 0;
	W.Resettle();
	V3 Hero = ClubAt, Heading(1.f, 0.f, 0.f);
	double HeroSeconds = 0.0;
	for (int Day = 0; Day < 7; Day++)
	{
		const std::vector<FOuting> Outings = OutingsOf(Day);
		for (double T = (Day == 0 ? 4.0 : 0.0) * 3600.0; T < 24.0 * 3600.0;)
		{
			const double Abs = Day * 86400.0 + T;
			const float H = (float)(T / 3600.0);
			// where the hero is now: on an outing, or at the club (not listening)
			bool bOut = false;
			{
				for (const FOuting& O : Outings)
				{
					float Clock = O.From;
					V3 From = ClubAt;
					// (the stops are fixed per outing: seeded by the day, so the same each run)
					uint32_t Keep = Rng;
					Rng = 1000u + (uint32_t)Day * 31u + (uint32_t)(O.From * 10.f);
					for (const FStop& S : O.Stops)
					{
						const V3 To = Nearest(S.Kind, From);
						const float Walk = (To - From).Len2D() / 1.3f / 3600.f;
						if (H >= Clock && H < Clock + Walk)
						{
							const float A = (H - Clock) / std::max(Walk, 1e-4f);
							Hero = From + (To - From) * A;
							const V3 D = To - From;
							const float L = std::max(0.01f, D.Len2D());
							Heading = V3(D.X / L, D.Y / L, 0.f);
							bOut = true;
							break;
						}
						Clock += Walk;
						if (H >= Clock && H < Clock + S.Minutes / 60.f)
						{
							// dwelling: wandering round the place, looking about
							const float Ang = (float)(Abs / 40.0);
							Hero = To + V3(6.f * std::cos(Ang * 0.3f), 6.f * std::sin(Ang * 0.3f), 0.f);
							Heading = V3(std::cos(Ang), std::sin(Ang), 0.f);
							bOut = true;
							break;
						}
						Clock += S.Minutes / 60.f;
						From = To;
					}
					Rng = Keep;
					if (bOut)
					{
						break;
					}
				}
			}
			const float Dt = bOut ? 1.f : 1.f;
			T += Dt;
			W.Time = Abs;
			W.Hour = (float)std::fmod(H, 24.f);
			W.Weekday = Day;
			W.Sunrise = Rise;
			W.Sunset = SetH;
			W.bSunUp = W.Hour > Rise && W.Hour < SetH;
			const FSky Sky = SkyOf(Month, Day, H);
			W.bRain = Sky.Rain > 0.f;
			W.Rain = Sky.Rain > 0.f ? 0.7f : 0.f;
			W.TempC = Sky.TempC;
			W.Wind = Sky.WindMs;
			W.SetCondition("hall_dances", Month >= 10 || Month <= 4);
			W.SetCondition("prom_band", (Month >= 5 && Month <= 9) && Day == 6 && H >= 15.f && H < 17.f);
			W.SetCondition("prom_evening", (Month >= 5 && Month <= 9) && H >= 18.5f && H < 22.5f);
			W.SetCondition("street_hot", Sky.TempC > 22.f);
			W.Step(Dt);
			W.Events.clear();
			if (!bOut)
			{
				continue;
			}
			HeroSeconds += Dt;
			// the moment
			const float DayLen = SetH - Rise;
			const float Tt = (W.Hour - Rise) / DayLen;
			const float Alt = Tt > 0.f && Tt < 1.f ? (Month >= 5 && Month <= 8 ? 55.f : 22.f) * std::sin(3.14159265f * Tt) : -12.f;
			Now.Hour = W.Hour;
			Now.Month = Month;
			Now.Weekday = Day;
			Now.Sun = LyudBarks::SunState(Alt, Sky.Cloud);
			Now.Weather.clear();
			LyudBarks::WeatherWords(Sky.Cloud, Sky.Rain, Sky.Snow, Sky.Fog, Sky.TempC, Sky.Wet, Now.Weather);
			LyudBarks::WindWords(Sky.WindMs, Now.Weather);
			// the Saturday market (festivals.json weekend_market, weekly on Saturdays) by day
			Now.Festival = Day == 5 && H >= 8.f && H < 16.f ? "weekend_market" : "";
			Now.Phase.clear();
			MNow.Clock = (float)Abs;
			MNow.Rain = W.Rain;
			MNow.TempC = Sky.TempC;
			MNow.SunAlt = Alt;
			MNow.Cloud = Sky.Cloud;
			const int Today = Day;
			// a deed of his: whoever is near knows at once, the rest by the ties
			for (int I = 0; I < (int)(sizeof(Deeds) / sizeof(Deeds[0])); I++)
			{
				if (Deeds[I].Day == Day && H >= Deeds[I].Hour && !DeedsDone.count(I))
				{
					DeedsDone.insert(I);
					int Kind = -1;
					std::string Detail;
					if (Town.Match(Deeds[I].Event, Deeds[I].Target, Kind, Detail))
					{
						std::vector<int> Wit;
						for (const FPerson& P : W.People)
						{
							if ((P.Pos - Hero).Len2D() < Town.WitnessM)
							{
								Wit.push_back(P.Id);
							}
						}
						Town.Add(Kind, Detail, Today, (int)(H * 60.f), Wit, Ties);
					}
				}
			}
			Town.Expire(Today);
			// who is near enough to be heard
			Near.clear();
			const V3 Cam = Hero - Heading * 3.f;
			for (const FPerson& P : W.People)
			{
				if (!P.bTown || P.bExternal || !LyudBarks::CanSpeak(W, P))
				{
					continue;
				}
				if ((P.Pos - Cam).Len() < 14.f)
				{
					Near.push_back(P.Id);
					M.Update(W, P.Id, MNow);
				}
			}
			auto InView = [&](const V3& At, float MinDot)
			{
				V3 D = At + V3(0.f, 0.f, 1.5f) - (Cam + V3(0.f, 0.f, 1.7f));
				const float L = std::max(0.01f, D.Len());
				return (D.X * Heading.X + D.Y * Heading.Y) / L > MinDot;
			};
			auto Fill = [&](const FPerson& P, FWho& Wh, bool bNearHero)
			{
				LyudBarks::FillWho(W, P, Wh);
				const FMannerState* St = M.StateOf(P.Id);
				Wh.Manner = St && St->Cur != EManner::None ? MannerName(St->Cur) : "";
				Wh.Met = MetDays[(size_t)P.Id] >= 5 ? "known" : MetDays[(size_t)P.Id] >= 1 ? "seen" : "new";
				Wh.Bond.clear();
				Wh.Temper.clear();
				if (const FPersona* Pe = M.PersonaOf(P.Id))
				{
					auto Side = [&Wh](float Tr, const char* Hi, const char* Lo)
					{
						if (Tr > 0.66f && Hi) Wh.Temper.push_back(Hi);
						else if (Tr < 0.34f && Lo) Wh.Temper.push_back(Lo);
					};
					Side(Pe->Warmth, "warm", "reserved");
					Side(Pe->Nerve, "nervy", "calm");
					Side(Pe->Curiosity, "curious", nullptr);
					Side(Pe->Tidy, "tidy", "careless");
				}
				Wh.bHeroNear = bNearHero;
				Wh.Heard.clear();
				if (bNearHero && Abs - LastRemark >= Town.RemarkEveryS)
				{
					std::vector<int> Ix;
					Town.Mentionable(P.Id, Today, Ix);
					for (int I : Ix)
					{
						Wh.Heard.push_back(Town.Kinds[(size_t)Town.Rumours[(size_t)I].Kind].Id);
					}
				}
			};
			auto Told = [&](const FSet& S, int Id, const FWho& Wh)
			{
				if (S.A.Heard.Empty() || Wh.Heard.empty())
				{
					return;
				}
				std::vector<int> Ix;
				Town.Mentionable(Id, Today, Ix);
				for (int I : Ix)
				{
					if (S.A.Heard.Match(Town.Kinds[(size_t)Town.Rumours[(size_t)I].Kind].Id))
					{
						Town.MarkTold(I, Id, Today);
						LastRemark = Abs;
						return;
					}
				}
			};
			auto Note = [&](int SetIx, const std::string& Key, int Id, EKind K)
			{
				Heard.push_back({ Abs, SetIx, Key, Id, K });
				// (the samples printed don't draw on the picks' random numbers: the same week with or without them)
				const int Hr = (int)H;
				if (!bQuiet && SamplesPrinted[Day * 100 + Hr] < 2 && (LyudRumour::Mix((uint32_t)Heard.size() * 2654435761u) % 20u) == 0u)
				{
					SamplesPrinted[Day * 100 + Hr]++;
					const FPerson& P = W.People[(size_t)Id];
					const auto Nm = Names.find("npc." + P.Key + ".name");
					const auto Wd = Words.find("line." + Key);
					std::printf("  d%d %02d:%02d %-10s %-22s %-11s [%s] %s\n", Day, Hr, (int)((H - (float)Hr) * 60.f), Sky.Name,
						Nm != Names.end() ? Nm->second.c_str() : P.Key.c_str(), P.Occupation.c_str(), Book.Sets[(size_t)SetIx].Name.c_str(),
						Wd != Words.end() ? Wd->second.c_str() : Key.c_str());
				}
			};
			// a greeting from somebody he walks past
			if (Abs >= NextGreetAt)
			{
				for (const int Id : Near)
				{
					const FPerson& P = W.People[(size_t)Id];
					if (GreetedDay[(size_t)Id] == Today || (P.Pos - Hero).Len2D() > 3.5f || std::fabs(P.Pos.Z - Hero.Z) > 2.5f || !InView(P.Pos, 0.f))
					{
						continue;
					}
					GreetedDay[(size_t)Id] = Today;
					const FPersona* Pe = M.PersonaOf(Id);
					const float Warmth = Pe ? Pe->Warmth : 0.5f;
					const int Met = MetDays[(size_t)Id];
					if (Rand01() > 0.3f + 0.7f * Warmth + (Met >= 5 ? 0.3f : (Met >= 1 ? 0.1f : 0.f)))
					{
						continue;
					}
					Fill(P, Who, true);
					int SetIx = -1;
					const std::string* Key = Book.PickLine(EKind::Greet, Who, Now, nullptr, &SetIx);
					if (Key && SetIx >= 0)
					{
						Note(SetIx, *Key, Id, EKind::Greet);
						Told(Book.Sets[(size_t)SetIx], Id, Who);
						if (MetLastDay[(size_t)Id] != Today)
						{
							MetLastDay[(size_t)Id] = Today;
							MetDays[(size_t)Id]++;
						}
						NextGreetAt = Abs + 4.0;
						break;
					}
				}
			}
			if (ExchangeLeft > 0)
			{
				ExchangeLeft--;
			}
			if (Abs < NextBarkAt || Near.empty())
			{
				continue;
			}
			const float Every = 9.f;
			if (ExchangeLeft == 0 && Rand01() < 0.45f)
			{
				bool bStarted = false;
				for (size_t I = 0; I < Near.size() && !bStarted; ++I)
				{
					const FPerson& A = W.People[(size_t)Near[I]];
					if (Abs - LastSpoke[(size_t)A.Id] < 60.0 || !InView(A.Pos, 0.35f) || (A.Pos - Cam).Len() > 10.f)
					{
						continue;
					}
					for (size_t J = I + 1; J < Near.size(); ++J)
					{
						const FPerson& B = W.People[(size_t)Near[J]];
						const bool bPair = A.Partner == B.Id && B.Partner == A.Id;
						const bool bSide = A.Place >= 0 && A.Place == B.Place && IsSeated(A.Pose) && IsSeated(B.Pose)
							&& A.State == EState::Doing && B.State == EState::Doing && (A.Pos - B.Pos).Len2D() < 2.f;
						if (!(bPair || bSide || LyudBarks::AtCounter(W, A, B) || LyudBarks::WithTheirOwn(W, A, B)) || Abs - LastSpoke[(size_t)B.Id] < 60.0)
						{
							continue;
						}
						Fill(A, Who, (A.Pos - Hero).Len() < 10.f);
						Fill(B, Other, (B.Pos - Hero).Len() < 10.f);
						bool bSwap = false;
						int SetIx = -1;
						const std::vector<std::string>* Talk = Book.PickTalk(Who, Other, Now, bSwap, &SetIx);
						if (!Talk || SetIx < 0)
						{
							continue;
						}
						for (size_t L = 0; L < Talk->size(); L++)
						{
							const int Sp = (L % 2 == 0) != bSwap ? A.Id : B.Id;
							Note(SetIx, (*Talk)[L], Sp, EKind::Talk);
						}
						Told(Book.Sets[(size_t)SetIx], bSwap ? B.Id : A.Id, bSwap ? Other : Who);
						LastSpoke[(size_t)A.Id] = LastSpoke[(size_t)B.Id] = Abs;
						ExchangeLeft = 4 * (int)Talk->size();
						bStarted = true;
						break;
					}
				}
				if (bStarted)
				{
					NextBarkAt = Abs + Every * (0.8f + 0.5f * Rand01()) + 4.0;
					continue;
				}
			}
			bool bSaid = false;
			for (int Try = 0; Try < 4 && !bSaid; ++Try)
			{
				const int Id = Near[(size_t)(Rand01() * (float)Near.size()) % Near.size()];
				const FPerson& P = W.People[(size_t)Id];
				if (Abs - LastSpoke[(size_t)Id] < 90.0 || !InView(P.Pos, 0.35f))
				{
					continue;
				}
				Fill(P, Who, (P.Pos - Hero).Len() < 10.f);
				int SetIx = -1;
				const std::string* Key = Book.PickLine(EKind::Say, Who, Now, nullptr, &SetIx);
				if (Key && SetIx >= 0)
				{
					Note(SetIx, *Key, Id, EKind::Say);
					Told(Book.Sets[(size_t)SetIx], Id, Who);
					LastSpoke[(size_t)Id] = Abs;
					NextBarkAt = Abs + Every * (0.75f + 0.55f * Rand01());
					bSaid = true;
				}
			}
			if (!bSaid)
			{
				NextBarkAt = Abs + 1.5;
			}
		}
	}

	// ---- the report
	if (const char* Log = std::getenv("TALK_LOG"))
	{
		// every line heard: minute, set, key, speaker, kind (for a closer look: which file, which person)
		if (FILE* F = std::fopen(Log, "w"))
		{
			for (const FHeard& Hd : Heard)
			{
				std::fprintf(F, "%.1f\t%s\t%s\t%s\t%d\n", Hd.At / 60.0, Book.Sets[(size_t)Hd.Set].Name.c_str(), Hd.Key.c_str(),
					W.People[(size_t)Hd.Speaker].Key.c_str(), (int)Hd.Kind);
			}
			std::fclose(F);
		}
	}
	const size_t N = Heard.size();
	std::printf("\nmonth %d: %.1f h out over 7 days, %zu lines heard (%.0f a day, %.0f an hour out)\n", Month, HeroSeconds / 3600.0, N,
		N / 7.0, N / std::max(1.0, HeroSeconds / 3600.0));
	int KindN[4] = {};
	for (const FHeard& Hd : Heard)
	{
		KindN[(int)Hd.Kind]++;
	}
	std::printf("  on their own %d, greetings %d, exchange lines %d\n", KindN[(int)EKind::Say], KindN[(int)EKind::Greet], KindN[(int)EKind::Talk]);
	std::printf("  per day:");
	for (int D = 0; D < 7; D++)
	{
		int C = 0;
		for (const FHeard& Hd : Heard) C += (int)(Hd.At >= D * 86400.0 && Hd.At < (D + 1) * 86400.0);
		std::printf(" %d", C);
	}
	std::printf("\n");
	// repeats
	std::map<std::string, std::vector<double>> When;
	for (const FHeard& Hd : Heard)
	{
		When[Hd.Key].push_back(Hd.At);
	}
	std::vector<double> Gaps, SameDayGaps;
	int Repeats = 0, Within30 = 0, Within60 = 0;
	for (const auto& Kv : When)
	{
		for (size_t I = 1; I < Kv.second.size(); I++)
		{
			const double G = (Kv.second[I] - Kv.second[I - 1]) / 60.0;
			Gaps.push_back(G);
			Repeats++;
			Within30 += G < 30.0;
			Within60 += G < 60.0;
			if ((int)(Kv.second[I] / 86400.0) == (int)(Kv.second[I - 1] / 86400.0)) SameDayGaps.push_back(G);
		}
	}
	std::sort(Gaps.begin(), Gaps.end());
	std::sort(SameDayGaps.begin(), SameDayGaps.end());
	auto Q = [](const std::vector<double>& V, double F) { return V.empty() ? 0.0 : V[(size_t)std::min<double>((double)V.size() - 1, F * (double)V.size())]; };
	std::printf("  distinct lines %zu of %zu heard; %d repeats (%.0f%% of what is heard)\n", When.size(), N, Repeats, N ? 100.0 * Repeats / N : 0.0);
	std::printf("  game minutes to a repeat: min %.1f, p10 %.1f, median %.1f; on the same day: median %.1f (%zu); within 30 min %d, within 60 min %d\n",
		Gaps.empty() ? 0.0 : Gaps[0], Q(Gaps, 0.1), Q(Gaps, 0.5), Q(SameDayGaps, 0.5), SameDayGaps.size(), Within30, Within60);
	// the most repeated
	std::vector<std::pair<int, std::string>> Top;
	for (const auto& Kv : When) Top.push_back({ (int)Kv.second.size(), Kv.first });
	std::sort(Top.rbegin(), Top.rend());
	std::printf("  heard most often:");
	for (size_t I = 0; I < std::min<size_t>(15, Top.size()); I++)
	{
		std::printf(" %s %d", Top[I].second.c_str(), Top[I].first);
	}
	std::printf("\n");
	// sets that carry most of what is heard, and their pool
	std::map<int, int> SetHeard;
	for (const FHeard& Hd : Heard) SetHeard[Hd.Set]++;
	std::vector<std::pair<int, int>> TopSets;
	for (const auto& Kv : SetHeard) TopSets.push_back({ Kv.second, Kv.first });
	std::sort(TopSets.rbegin(), TopSets.rend());
	std::printf("  sets heard most (heard/lines in the set):");
	for (size_t I = 0; I < std::min<size_t>(25, TopSets.size()); I++)
	{
		const FSet& S = Book.Sets[(size_t)TopSets[I].second];
		const size_t Lines = S.Lines.size() + S.Talks.size();
		std::printf("%s %s %d/%zu", I % 6 == 0 ? "\n   " : "", S.Name.c_str(), TopSets[I].first, Lines);
	}
	std::printf("\n");
	// generic
	int Generic = 0, Moment = 0, AboutHero = 0, Persona = 0, Doing = 0;
	for (const FHeard& Hd : Heard)
	{
		const FSetClass C = Classify(Book.Sets[(size_t)Hd.Set]);
		Moment += C.bMoment;
		AboutHero += C.bHero && Hd.Kind != EKind::Greet ? 1 : 0;
		Persona += C.bPersona;
		Doing += C.bDoing;
		Generic += !C.bMoment && !C.bPersona && !(C.bHero && Hd.Kind != EKind::Greet) && !C.bDoing;
	}
	auto Pc = [N](int X) { return N ? 100.0 * X / N : 0.0; };
	std::printf("  generic (no moment, no him, no persona, nothing they do or where): %.0f%%; notice the moment %.0f%%; him %.0f%%; who they are %.0f%%; what they do or where %.0f%%\n",
		Pc(Generic), Pc(Moment), Pc(AboutHero), Pc(Persona), Pc(Doing));
	// by temper
	std::map<std::string, int> TemperHeard, TemperLines;
	for (const FSet& S : Book.Sets)
	{
		for (const std::string& T : S.A.Temper.Yes) TemperLines[T] += (int)(S.Lines.size() + S.Talks.size());
	}
	for (const FHeard& Hd : Heard)
	{
		for (const std::string& T : Book.Sets[(size_t)Hd.Set].A.Temper.Yes) TemperHeard[T]++;
	}
	std::printf("  by temper (heard / lines written):");
	for (const char* T : { "warm", "reserved", "nervy", "calm", "curious", "tidy", "careless" })
	{
		std::printf(" %s %d/%d", T, TemperHeard[T], TemperLines[T]);
	}
	std::printf("\n");
	// by the speaker's job: lines heard, and how many were of a set for their job
	std::map<std::string, std::pair<int, int>> JobHeard;
	std::map<std::string, std::set<int>> JobSpeakers;
	for (const FHeard& Hd : Heard)
	{
		const FPerson& P = W.People[(size_t)Hd.Speaker];
		auto& J = JobHeard[P.Occupation];
		J.first++;
		J.second += Book.Sets[(size_t)Hd.Set].A.Job.Empty() ? 0 : 1;
		JobSpeakers[P.Occupation].insert(Hd.Speaker);
	}
	std::printf("  by job (heard, of them their job's own, speakers):");
	int Ji = 0;
	for (const auto& Kv : JobHeard)
	{
		std::printf("%s %s %d/%d/%zu", Ji++ % 6 == 0 ? "\n   " : "", Kv.first.c_str(), Kv.second.first, Kv.second.second, JobSpeakers[Kv.first].size());
	}
	std::printf("\n");
	// the condition values: written in sets, and heard
	std::map<std::string, int> ValWritten, ValHeard;
	auto Vals = [](const FSet& S, std::vector<std::string>& Out)
	{
		Out.clear();
		auto Add = [&Out](const char* K, const LyudBarks::FValues& V) { for (const std::string& X : V.Yes) Out.push_back(std::string(K) + "=" + X); };
		Add("weather", S.Weather); Add("sun", S.Sun); Add("weekday", S.Weekday); Add("festival", S.Festival);
		Add("met", S.A.Met); Add("bond", S.A.Bond); Add("heard_of", S.A.Heard); Add("temper", S.A.Temper); Add("today", S.A.Today);
		Add("chrono", S.A.Chrono); Add("need", S.A.Need); Add("manner", S.A.Manner);
		if (!S.Hours.Empty()) Out.push_back("hours");
		if (!S.Months.Empty()) Out.push_back("months");
	};
	std::vector<std::string> V;
	for (const FSet& S : Book.Sets)
	{
		if (!S.On.empty()) continue;        // a moment's lines (the hero runs, a friend waves): not this test's
		Vals(S, V);
		for (const std::string& X : V) ValWritten[X]++;
	}
	for (const FHeard& Hd : Heard)
	{
		Vals(Book.Sets[(size_t)Hd.Set], V);
		for (const std::string& X : V) ValHeard[X]++;
	}
	std::printf("  condition values (sets written / lines heard):");
	int Ci = 0;
	for (const auto& Kv : ValWritten)
	{
		std::printf("%s %s %d/%d", Ci++ % 6 == 0 ? "\n   " : "", Kv.first.c_str(), Kv.second, ValHeard[Kv.first]);
	}
	std::printf("\n  never heard this week:");
	for (const auto& Kv : ValWritten)
	{
		if (!ValHeard[Kv.first]) std::printf(" %s", Kv.first.c_str());
	}
	std::printf("\n");
	return 0;
}

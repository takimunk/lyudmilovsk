// The first three game days of a player who only feeds birds, in the game's own bird life (Private/Birds/BirdSim.cpp):
// tools/firstdays/birds.py writes the plan (where the player is when, what they buy, the feed's taste table) and reads
// the JSON this prints. The world is set up as the game sets it up (as tools/birdsim/birdsim.cpp's bench does), on the
// real dates of the first days (2026-10-20 on), with the sun's times of each day. Nothing of the balance is here: the
// birds notice, wait, trust and come to the palm by FWorld alone; this file only stands the player about and counts.
//
//   birds_days [--seed N] [--first-only] <plan.txt>   -> JSON on stdout (--first-only: one line at the first palm eat)
//
// Plan lines (hours are from 00:00 of the first day; # starts a comment):
//   start <hour> <rubles> <handfuls>          the clock, the money and the feed in the hand at the start
//   like <Species> <0..1>                     the feed's taste table (feeds.json bird_feed, default first as "like * v")
//   seg <t0> <t1> away                        indoors, asleep, on the cable car: no player in the birds' world
//   seg <t0> <t1> feed <x> <y> <place>        at a bird place (Unreal metres): walks in, stands with the bag, palm, throws
//   seg <t0> <t1> feeder <x> <y> <place>      the same beside the player's own feeder there (put up and filled on arrival)
//   buy <t> <price> <handfuls> <where>        a bag bought (if the money is there and the feed is low)
//   pay <t> <price> <what>                    something else bought (the feeder, the guide, binoculars), if affordable
//   earn <t> <rubles> <why>                   a quest's reward
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Birds/BirdSim.h"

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

using namespace LyudBirds;

namespace
{
	const float Pi = 3.14159265f;

	float SunAltitude(float DayOfYear, float Hour, float Lat = 54.96f, float Lon = 20.40f, float Utc = 2.f)
	{
		const float G = 2.f * Pi / 365.f * (DayOfYear - 1.f + (Hour - 12.f) / 24.f);
		const float Eq = 229.18f * (0.000075f + 0.001868f * std::cos(G) - 0.032077f * std::sin(G) - 0.014615f * std::cos(2 * G) - 0.040849f * std::sin(2 * G));
		const float Decl = 0.006918f - 0.399912f * std::cos(G) + 0.070257f * std::sin(G) - 0.006758f * std::cos(2 * G) + 0.000907f * std::sin(2 * G);
		const float TrueMin = Hour * 60.f + Eq + 4.f * Lon - 60.f * Utc;
		const float Ha = (TrueMin / 4.f - 180.f) * Pi / 180.f;
		const float La = Lat * Pi / 180.f;
		const float CosZ = std::sin(La) * std::sin(Decl) + std::cos(La) * std::cos(Decl) * std::cos(Ha);
		return 90.f - std::acos(CosZ) * 180.f / Pi;
	}

	void SunTimes(float Doy, float& Rise, float& Set)
	{
		Rise = 6.f;
		Set = 18.f;
		for (float H = 0.f; H < 24.f; H += 1.f / 60.f)
		{
			const float A = SunAltitude(Doy, H), B = SunAltitude(Doy, H + 1.f / 60.f);
			if (A < -0.83f && B >= -0.83f)
			{
				Rise = H;
			}
			if (A >= -0.83f && B < -0.83f)
			{
				Set = H;
			}
		}
	}

	std::string Dir()
	{
		const char* E = std::getenv("BIRD_DATA");
		return E ? E : "unreal/Lyudmilovsk/Content/BirdsData";
	}

	/** Who is away this month (species.json months), as tools/birdsim/birdsim.cpp ApplyMonths, without the stragglers' days. */
	void ApplyMonths(int Month)
	{
		std::ifstream F(Dir() + "/species.json");
		std::stringstream SS;
		SS << F.rdbuf();
		const std::string T = SS.str();
		for (FSpecies& S : MutableSpeciesTable())
		{
			const size_t At = T.find("\"id\": \"" + S.Id + "\"");
			if (At == std::string::npos)
			{
				continue;
			}
			const size_t End = std::min(T.find("\"id\":", At + 5), T.size());
			const size_t M = T.find("\"months\":", At);
			if (M == std::string::npos || M > End)
			{
				continue;
			}
			bool bHere = false;
			for (const char* P = T.c_str() + T.find('[', M); *P && *P != ']'; P++)
			{
				if (*P >= '0' && *P <= '9')
				{
					char* E;
					bHere |= std::strtol(P, &E, 10) == Month;
					P = E - 1;
				}
			}
			S.bMigrant = !bHere;
		}
	}

	struct FSeg
	{
		float T0 = 0.f, T1 = 0.f;
		std::string Kind, Place;
		float X = 0.f, Y = 0.f;
	};

	struct FTrade
	{
		float T = 0.f;
		std::string Kind, What;   // buy | pay | earn
		int Rubles = 0, Handfuls = 0;
	};

	struct FDay
	{
		int Bought = 0, Used = 0, Palm = 0, Thrown = 0, Feeder = 0, Spent = 0, Earned = 0, Refused = 0;
		int FeedStart = 0, MoneyStart = 0, FeedEnd = 0, MoneyEnd = 0;
		float PresentMin = 0.f;
		std::map<std::string, int> Came;          // species -> birds that came to the feed (hand or a thrown handful)
		std::map<std::string, float> FirstCame;   // species -> hour
		std::map<std::string, int> Tamed;         // species -> birds that ate from the palm
		std::map<std::string, int> AtFeeder;      // species -> birds that sat on the player's feeder's tray
		std::map<std::string, float> Trust;       // species -> best trust at the day's end among birds that met the player
		std::map<std::string, float> TrustPeak;   // species -> best trust any bird had toward the player during the day (per minute)
		std::map<std::string, int> Ready;         // species -> birds at palm trust (0.55+) at the day's end
		std::set<std::string> Seen;               // species within 35 m on a perch or the ground (binoculars could note them)
		std::set<std::string> Hand;               // species that came to the palm (the book's "hand" pages)
		std::vector<std::string> Idle;            // "place h0-h1" stretches with no bird within 40 m
		std::vector<std::string> NoFeedBird;      // "place h0-h1" stretches > 1 h with no bird coming to the feed
		std::vector<std::string> Log;
		std::map<std::string, std::vector<float>> PlaceBirds;   // place -> birds within 40 m, per minute
	};

	std::string Esc(const std::string& S)
	{
		std::string O;
		for (char C : S)
		{
			if (C == '"' || C == '\\')
			{
				O += '\\';
			}
			O += C;
		}
		return O;
	}

	std::string Clock(float T)
	{
		char B[16];
		const float H = std::fmod(T, 24.f);
		std::snprintf(B, sizeof B, "%02d:%02d", (int)H, (int)((H - (int)H) * 60.f + 0.5f) % 60);
		return B;
	}
}

int main(int Argc, char** Argv)
{
	// options (the harness's own, nothing of the balance): --seed N for the bird life's seed (default the suite's
	// 20261024), --first-only to stop at the first bird on the palm and print "<palm s> <species> <hour> <trust>"
	// (with --palm-cap S it stops after S s of palm with no eat and prints "S+")
	uint32_t Seed = 20261024u;
	bool bFirstOnly = false;
	float PalmCap = -1.f;           // --first-only --palm-cap S: give up once S s of palm passed with no eat (prints S+)
	const char* PlanPath = nullptr;
	for (int I = 1; I < Argc; I++)
	{
		if (std::strcmp(Argv[I], "--seed") == 0 && I + 1 < Argc)
		{
			Seed = (uint32_t)std::strtoul(Argv[++I], nullptr, 10);
		}
		else if (std::strcmp(Argv[I], "--palm-cap") == 0 && I + 1 < Argc)
		{
			PalmCap = (float)std::atof(Argv[++I]);
		}
		else if (std::strcmp(Argv[I], "--first-only") == 0)
		{
			bFirstOnly = true;
		}
		else
		{
			PlanPath = Argv[I];
		}
	}
	if (!PlanPath)
	{
		std::fprintf(stderr, "usage: birds_days [--seed N] [--first-only [--palm-cap S]] <plan.txt>\n");
		return 2;
	}
	std::ifstream In(PlanPath);
	if (!In)
	{
		std::fprintf(stderr, "birds_days: no plan %s\n", PlanPath);
		return 2;
	}
	float Start = 16.f;
	int Rubles = 100, Feed = 5;
	float LikeDefault = 0.f;
	std::map<std::string, float> Likes;
	std::vector<FSeg> Segs;
	std::vector<FTrade> Trades;
	std::string Line;
	while (std::getline(In, Line))
	{
		std::istringstream L(Line);
		std::string Cmd;
		if (!(L >> Cmd) || Cmd[0] == '#')
		{
			continue;
		}
		if (Cmd == "start")
		{
			L >> Start >> Rubles >> Feed;
		}
		else if (Cmd == "like")
		{
			std::string Sp;
			float V = 0.f;
			L >> Sp >> V;
			(Sp == "*" ? LikeDefault : Likes[Sp]) = V;
		}
		else if (Cmd == "seg")
		{
			FSeg S;
			L >> S.T0 >> S.T1 >> S.Kind;
			if (S.Kind != "away")
			{
				L >> S.X >> S.Y >> S.Place;
			}
			Segs.push_back(S);
		}
		else if (Cmd == "buy" || Cmd == "pay" || Cmd == "earn")
		{
			FTrade T;
			T.Kind = Cmd;
			L >> T.T;
			if (Cmd == "buy")
			{
				L >> T.Rubles >> T.Handfuls >> T.What;
			}
			else
			{
				L >> T.Rubles >> T.What;
			}
			Trades.push_back(T);
		}
	}
	std::sort(Trades.begin(), Trades.end(), [](const FTrade& A, const FTrade& B) { return A.T < B.T; });
	const float End = Segs.empty() ? Start : Segs.back().T1;

	FWorld W;
	if (!W.LoadHabitats(Dir()))
	{
		std::fprintf(stderr, "birds_days: %s\n", W.LastError.c_str());
		return 1;
	}
	W.Opt.Seed = Seed;
	W.Opt.bMigration = true;
	int DayIndex = (int)(Start / 24.f);
	auto Doy = [](int D) { return 293.f + (float)D; };   // 2026-10-20 is day 293
	W.DayOfYear = Doy(DayIndex);
	ApplyMonths(10);
	for (FSite& Site : W.Sites)
	{
		if (Site.Kind == EHabitat::Wire && (Site.B - Site.A).Len() > 5.f)
		{
			Site.Flags |= 8;
		}
	}
	W.RemoveSites(8);
	SunTimes(W.DayOfYear, W.Sunrise, W.Sunset);
	W.Hour = std::fmod(Start, 24.f);
	const V3 Door(-1.93f, 7.9f + 4.f, 0.f);
	W.Opt.Focus = V3(0.f, 12.f, 0.f);
	W.Opt.FocusShare = 0.2f;
	W.Camera = Door + V3(0.f, 0.f, 1.7f);
	W.Populate();
	for (int I = 0; I < 64; I++)
	{
		W.Player.OfferLike[I] = LikeDefault;
	}
	for (const auto& [Sp, V] : Likes)
	{
		const int I = FindSpecies(Sp);
		if (I >= 0 && I < 64)
		{
			W.Player.OfferLike[I] = V;
		}
	}
	const int NumSpecies = (int)SpeciesTable().size();
	auto SpName = [](int I) { return SpeciesTable()[I].Id; };

	std::vector<FDay> Days(4);
	auto DayOf = [&](float T) -> FDay& { return Days[std::min(3, std::max(0, (int)(T / 24.f)))]; };
	Days[DayIndex].FeedStart = Feed;
	Days[DayIndex].MoneyStart = Rubles;
	std::set<int> Friends;          // bird ids that ate from the palm
	std::set<int> Met;              // bird ids that came to the feed
	std::vector<int> CameDay(W.Birds.size(), -1);
	std::vector<int> FeederDay(W.Birds.size(), -1);
	size_t NextTrade = 0;
	std::vector<std::pair<float, std::string>> FirstTame;

	// the player's state in a stay
	size_t SegI = 0;
	float T = Start;
	float MigrationTimer = 0.f;
	float StatTimer = 0.f;
	int SegAt = -1;
	V3 Feet, From;
	float Walk = 0.f;               // m still to walk in
	float PalmFor = 0.f, RestFor = 0.f, NoLureFor = 0.f, BirdFor = 0.f;
	bool bOffer = false;
	int MyFeeder = -1;
	bool bHaveFeeder = false;
	float PalmTotal = 0.f, PalmToFirst = -1.f;   // s with the palm out, in all; and until the first bird ate from it       // bought (a "pay ... feeder" that could be paid)
	float FeederFilledAt = -1.f;
	float IdleFrom = -1.f, NoComeFrom = -1.f;
	std::vector<int> MyPiles;
	auto FeederBirds = [&]()
	{
		int N = 0;
		for (const FBird& B : W.Birds)
		{
			N += !B.bGone && MyFeeder >= 0 && B.Site == W.Feeders[MyFeeder].Site;
		}
		return N;
	};
	auto CloseStretches = [&](FDay& D, const std::string& Place, float Now)
	{
		if (IdleFrom >= 0.f && Now - IdleFrom > 1.f)
		{
			D.Idle.push_back(Place + " " + Clock(IdleFrom) + "-" + Clock(Now));
		}
		if (NoComeFrom >= 0.f && Now - NoComeFrom > 1.f)
		{
			D.NoFeedBird.push_back(Place + " " + Clock(NoComeFrom) + "-" + Clock(Now));
		}
		IdleFrom = NoComeFrom = -1.f;
	};

	while (T < End)
	{
		// the trades due by now
		while (NextTrade < Trades.size() && Trades[NextTrade].T <= T)
		{
			const FTrade& Tr = Trades[NextTrade++];
			FDay& D = DayOf(Tr.T);
			char B[200];
			if (Tr.Kind == "earn")
			{
				Rubles += Tr.Rubles;
				D.Earned += Tr.Rubles;
				std::snprintf(B, sizeof B, "%s +%d r (%s)", Clock(Tr.T).c_str(), Tr.Rubles, Tr.What.c_str());
			}
			else if (Tr.Kind == "buy" && Feed >= 15)
			{
				std::snprintf(B, sizeof B, "%s %s: feed left %d, no need to buy", Clock(Tr.T).c_str(), Tr.What.c_str(), Feed);
			}
			else if (Tr.Kind == "buy" && Rubles >= Tr.Rubles)
			{
				// bags until there are 15 handfuls, at most three (the grocery's sign: five packs a customer)
				int Bags = 0;
				while (Feed < 15 && Bags < 3 && Rubles >= Tr.Rubles)
				{
					Rubles -= Tr.Rubles;
					D.Spent += Tr.Rubles;
					Feed += Tr.Handfuls;
					D.Bought += Tr.Handfuls;
					Bags++;
				}
				std::snprintf(B, sizeof B, "%s -%d r: %d bag(s) of bird feed, %d handfuls (%s)", Clock(Tr.T).c_str(), Bags * Tr.Rubles, Bags, Bags * Tr.Handfuls, Tr.What.c_str());
			}
			else if (Tr.Kind == "pay" && bHaveFeeder && Tr.What == "feeder")
			{
				std::snprintf(B, sizeof B, "%s has a feeder already", Clock(Tr.T).c_str());
			}
			else if (Rubles >= Tr.Rubles)
			{
				Rubles -= Tr.Rubles;
				D.Spent += Tr.Rubles;
				bHaveFeeder |= Tr.What == "feeder";
				std::snprintf(B, sizeof B, "%s -%d r %s (bought)", Clock(Tr.T).c_str(), Tr.Rubles, Tr.What.c_str());
			}
			else
			{
				D.Refused++;
				std::snprintf(B, sizeof B, "%s can't afford %s (%d r, has %d)", Clock(Tr.T).c_str(), Tr.Kind == "buy" ? "bird feed" : Tr.What.c_str(), Tr.Rubles, Rubles);
			}
			D.Log.push_back(B);
		}
		while (SegI < Segs.size() && Segs[SegI].T1 <= T)
		{
			SegI++;
		}
		const FSeg* S = SegI < Segs.size() && Segs[SegI].T0 <= T ? &Segs[SegI] : nullptr;
		const bool bOut = S && S->Kind != "away";
		FDay& Day = DayOf(T);
		if ((S ? (int)SegI : -1) != SegAt)
		{
			// a new stay (or away)
			if (SegAt >= 0 && SegAt < (int)Segs.size() && Segs[SegAt].Kind != "away")
			{
				CloseStretches(DayOf(T - 0.01f), Segs[SegAt].Place, T);
			}
			SegAt = S ? (int)SegI : -1;
			bOffer = false;
			PalmFor = RestFor = NoLureFor = BirdFor = 0.f;
			if (bOut)
			{
				Feet = V3(S->X, S->Y, 0.f);
				Feet.Z = W.GroundZ(Feet.X, Feet.Y);
				From = Feet + V3(-30.f, -25.f, 0.f);
				From.Z = W.GroundZ(From.X, From.Y);
				Walk = (Feet - From).Len2D();
				IdleFrom = NoComeFrom = T;
				char B[200];
				std::snprintf(B, sizeof B, "%s at %s (feed %d, %d r)", Clock(T).c_str(), S->Place.c_str(), Feed, Rubles);
				Day.Log.push_back(B);
				if (S->Kind == "feeder" && bHaveFeeder)
				{
					if (MyFeeder < 0)
					{
						V3 Tray = Feet + V3(1.2f, 0.f, 0.f);
						Tray.Z = W.GroundZ(Tray.X, Tray.Y) + 1.12f;
						MyFeeder = W.AddFeeder(Tray, 0.2f, W.KindsAround(Tray));
						for (int I = 0; I < 64; I++)
						{
							W.Feeders[MyFeeder].Like[I] = W.Player.OfferLike[I];
						}
					}
					const int Put = std::min(Feed - 2, 5 - (int)std::ceil(W.Feeders[MyFeeder].Food - 0.01f));
					if (Put > 0)
					{
						if (W.Feeders[MyFeeder].Food <= 0.01f)
						{
							FeederFilledAt = T;
						}
						W.Feeders[MyFeeder].Food += (float)Put;
						Feed -= Put;
						Day.Used += Put;
						Day.Feeder += Put;
						std::snprintf(B, sizeof B, "%s %d handfuls into the feeder at %s", Clock(T).c_str(), Put, S->Place.c_str());
						Day.Log.push_back(B);
					}
				}
			}
		}
		if (MyFeeder >= 0)
		{
			// the game's ramp (BirdFeeder.cpp Ready: lyud.Feeder.FindHours 1.5)
			W.Feeders[MyFeeder].Ready = FeederFilledAt < 0.f ? 0.f : std::min(1.f, std::max(0.f, T - FeederFilledAt - 1.5f));
		}
		const float Dt = bOut ? 0.25f : 0.5f;

		// the player
		FPlayer& P = W.Player;
		if (bOut)
		{
			V3 Pos = Feet, Vel;
			if (Walk > 0.f)
			{
				Walk = std::max(0.f, Walk - 1.3f * Dt);
				const V3 Dir = (Feet - From).Norm();
				Pos = Feet - Dir * Walk;
				Pos.Z = W.GroundZ(Pos.X, Pos.Y);
				Vel = Walk > 0.f ? Dir * 1.3f : V3();
			}
			int Lured = 0;
			for (const FBird& B : W.Birds)
			{
				Lured += !B.bGone && B.Lure == -1 && (B.Pos - Pos).Len2D() < 14.f;
			}
			const bool bAsBird = BirdFor > 0.f;
			BirdFor = std::max(0.f, BirdFor - Dt);
			if (bAsBird || Walk > 0.f || Feed <= 0)
			{
				bOffer = false;
			}
			else if (bOffer)
			{
				PalmFor += Dt;
				PalmTotal += Dt;
				if (bFirstOnly && PalmCap > 0.f && PalmTotal >= PalmCap)
				{
					std::printf("%.0f+ none -1 0\n", PalmCap);   // censored: no eat within the cap
					return 0;
				}
				if (PalmFor > 180.f)
				{
					bOffer = false;          // the arm is tired: down for a minute
					RestFor = 60.f;
				}
			}
			else if (RestFor > 0.f)
			{
				RestFor -= Dt;
			}
			else if (Lured > 0 || (MyFeeder >= 0 && S->Kind == "feeder" && FeederBirds() > 0))
			{
				bOffer = true;               // birds wait round: crouch, the palm out
				PalmFor = 0.f;
			}
			NoLureFor = Lured > 0 ? 0.f : NoLureFor + Dt;
			if (!bAsBird && Walk <= 0.f && NoLureFor > 600.f && Feed > 2 && (S->Kind == "feed" || MyFeeder < 0))
			{
				// ten minutes with nobody at the feed: a handful thrown down 3.5 m ahead (G)
				V3 At = Pos + V3(3.5f, 0.f, 0.f);
				At.Z = W.GroundZ(At.X, At.Y);
				MyPiles.push_back(W.AddPile(At, 1.f, P.OfferLike));
				Feed--;
				Day.Used++;
				Day.Thrown++;
				NoLureFor = 0.f;
			}
			P.bPresent = true;
			P.bClaimedBird = bAsBird;
			P.Feet = Pos;
			P.bCrouched = bOffer;
			P.Eye = Pos + V3(0.f, 0.f, bOffer ? 1.0f : 1.65f);
			P.Vel = Vel;
			P.Facing = V3(1.f, 0.f, 0.f);
			P.TurnRate = 0.f;
			P.bFeed = Feed > 0 && !bAsBird;
			P.bOffer = bOffer;
			P.Palm = P.Eye + V3(0.45f, 0.f, -0.3f);
			P.HandSpeed = 0.f;
			W.Camera = P.Eye;
		}
		else
		{
			P.bPresent = false;
			P.bFeed = P.bOffer = false;
			W.Camera = Door + V3(0.f, 0.f, 1.7f);
		}

		MigrationTimer -= Dt;
		if (MigrationTimer <= 0.f)
		{
			MigrationTimer = 5.f;
			W.UpdateMigration();
		}
		W.Hour = std::fmod(T, 24.f);
		W.Step(Dt);
		for (const FEvent& E : W.Events)
		{
			if (!bOut || E.Bird < 0 || E.Bird >= (int)W.Birds.size())
			{
				continue;
			}
			const std::string Sp = SpName(W.Birds[E.Bird].Species);
			if (E.Kind == EEvent::Approach && (W.Birds[E.Bird].Pos - P.Palm).Len() < 16.f)
			{
				Day.Hand.insert(Sp);
			}
			if (E.Kind == EEvent::Eat && P.bOffer && (E.Pos - P.Palm).Len() < 1.f)
			{
				// the first peck: a handful gone, the view into the bird (BirdTame.cpp Eaten), a few minutes as the bird
				Feed = std::max(0, Feed - 1);
				Day.Used++;
				Day.Palm++;
				Day.Tamed[Sp]++;
				Day.Hand.insert(Sp);
				float& Peak = Day.TrustPeak[Sp];
				Peak = std::max(Peak, W.Birds[E.Bird].Trust);
				if (Friends.insert(E.Bird).second && FirstTame.size() < 12)
				{
					FirstTame.push_back({ T, Sp });
					if (FirstTame.size() == 1)
					{
						PalmToFirst = PalmTotal;
						if (bFirstOnly)
						{
							std::printf("%.0f %s %.2f %.3f\n", PalmToFirst, Sp.c_str(), T, W.Birds[E.Bird].Trust);
							return 0;
						}
					}
				}
				char B[200];
				std::snprintf(B, sizeof B, "%s a %s eats from the palm at %s (trust was %.2f)", Clock(T).c_str(), Sp.c_str(), S->Place.c_str(), W.Birds[E.Bird].Trust);
				Day.Log.push_back(B);
				bOffer = false;
				BirdFor = 240.f;
				RestFor = 30.f;
			}
		}
		W.Events.clear();
		if (bOut)
		{
			bool bCame = false;
			for (FBird& B : W.Birds)
			{
				if (B.bGone)
				{
					continue;
				}
				const bool bMine = B.Lure == -1 || (B.Lure >= 0 && std::find(MyPiles.begin(), MyPiles.end(), B.Lure) != MyPiles.end())
					|| (MyFeeder >= 0 && B.Site == W.Feeders[MyFeeder].Site);
				if (MyFeeder >= 0 && B.Site == W.Feeders[MyFeeder].Site && B.Id < (int)FeederDay.size() && FeederDay[B.Id] != (int)(T / 24.f))
				{
					FeederDay[B.Id] = (int)(T / 24.f);
					Day.AtFeeder[SpName(B.Species)]++;
				}
				if (bMine)
				{
					bCame = true;
					if (B.Id < (int)CameDay.size() && CameDay[B.Id] != (int)(T / 24.f))
					{
						CameDay[B.Id] = (int)(T / 24.f);
						const std::string Sp = SpName(B.Species);
						Day.Came[Sp]++;
						if (!Day.FirstCame.count(Sp))
						{
							Day.FirstCame[Sp] = T;
						}
						Met.insert(B.Id);
					}
				}
			}
			if (bCame)
			{
				if (NoComeFrom >= 0.f && T - NoComeFrom > 1.f)
				{
					Day.NoFeedBird.push_back(S->Place + " " + Clock(NoComeFrom) + "-" + Clock(T));
				}
				NoComeFrom = -1.f;
			}
			else if (NoComeFrom < 0.f)
			{
				NoComeFrom = T;
			}
			StatTimer -= Dt;
			if (StatTimer <= 0.f)
			{
				StatTimer = 60.f;
				Day.PresentMin += 1.f;
				int Near = 0;
				for (const FBird& B : W.Birds)
				{
					if (B.bGone)
					{
						continue;
					}
					const float D = (B.Pos - P.Feet).Len();
					if (B.Trust > 0.f && Met.count(B.Id))
					{
						float& Peak = Day.TrustPeak[SpName(B.Species)];
						Peak = std::max(Peak, B.Trust);
					}
					if (D < 40.f && B.Act != EAct::Sleep)
					{
						Near++;
						if (D < 35.f && !IsAirborne(B.Act))
						{
							Day.Seen.insert(SpName(B.Species));
						}
					}
				}
				Day.PlaceBirds[S->Place].push_back((float)Near);
				if (Near > 0)
				{
					if (IdleFrom >= 0.f && T - IdleFrom > 1.f)
					{
						Day.Idle.push_back(S->Place + " " + Clock(IdleFrom) + "-" + Clock(T));
					}
					IdleFrom = -1.f;
				}
				else if (IdleFrom < 0.f)
				{
					IdleFrom = T;
				}
			}
		}

		const float Next = T + Dt / 3600.f;
		if ((int)(Next / 24.f) != (int)(T / 24.f) && (int)(Next / 24.f) < 4)
		{
			// midnight: the day's end figures, a new day's sun
			FDay& D = Days[(int)(T / 24.f)];
			D.FeedEnd = Feed;
			D.MoneyEnd = Rubles;
			for (const FBird& B : W.Birds)
			{
				if (!B.bGone && Met.count(B.Id))
				{
					const std::string Sp = SpName(B.Species);
					D.Trust[Sp] = std::max(D.Trust.count(Sp) ? D.Trust[Sp] : 0.f, B.Trust);
					D.Ready[Sp] += B.Trust >= 0.55f;
				}
			}
			const int ND = (int)(Next / 24.f);
			Days[ND].FeedStart = Feed;
			Days[ND].MoneyStart = Rubles;
			W.DayOfYear = Doy(ND);
			SunTimes(W.DayOfYear, W.Sunrise, W.Sunset);
		}
		T = Next;
	}
	{
		FDay& D = DayOf(End - 0.01f);
		D.FeedEnd = Feed;
		D.MoneyEnd = Rubles;
		for (const FBird& B : W.Birds)
		{
			if (!B.bGone && Met.count(B.Id))
			{
				const std::string Sp = SpName(B.Species);
				D.Trust[Sp] = std::max(D.Trust.count(Sp) ? D.Trust[Sp] : 0.f, B.Trust);
				D.Ready[Sp] += B.Trust >= 0.55f;
			}
		}
	}
	(void)NumSpecies;

	// the JSON
	auto Map = [](const auto& M, const char* Fmt)
	{
		std::string O = "{";
		bool bFirst = true;
		for (const auto& [K, V] : M)
		{
			char B[64];
			std::snprintf(B, sizeof B, Fmt, (double)V);
			O += (bFirst ? "\"" : ", \"") + Esc(K) + "\": " + B;
			bFirst = false;
		}
		return O + "}";
	};
	auto List = [](const auto& L)
	{
		std::string O = "[";
		bool bFirst = true;
		for (const std::string& S : L)
		{
			O += (bFirst ? "\"" : ", \"") + Esc(S) + "\"";
			bFirst = false;
		}
		return O + "]";
	};
	if (bFirstOnly)
	{
		std::printf("-1 none -1 0\n");   // no bird ate from the palm in the three days
		return 0;
	}
	std::printf("{\"days\": [\n");
	const int Last = std::min(3, (int)((End - 0.01f) / 24.f));
	for (int I = DayIndex; I <= Last; I++)
	{
		const FDay& D = Days[I];
		float Rise = 0.f, Set = 0.f;
		SunTimes(Doy(I), Rise, Set);
		std::printf(" {\"day\": %d, \"sunrise\": %.2f, \"sunset\": %.2f, \"present_min\": %.0f, \"feed_start\": %d, \"bought\": %d, \"used\": %d, \"palm\": %d, \"thrown\": %d, \"feeder\": %d, \"feed_end\": %d,\n",
			I + 1, Rise, Set, D.PresentMin, D.FeedStart, D.Bought, D.Used, D.Palm, D.Thrown, D.Feeder, D.FeedEnd);
		std::printf("  \"money_start\": %d, \"spent\": %d, \"earned\": %d, \"money_end\": %d, \"refused\": %d,\n", D.MoneyStart, D.Spent, D.Earned, D.MoneyEnd, D.Refused);
		std::printf("  \"came\": %s,\n  \"first_came\": %s,\n  \"tamed\": %s,\n  \"at_feeder\": %s,\n  \"trust\": %s,\n  \"trust_peak\": %s,\n  \"ready\": %s,\n", Map(D.Came, "%.0f").c_str(),
			Map(D.FirstCame, "%.3f").c_str(), Map(D.Tamed, "%.0f").c_str(), Map(D.AtFeeder, "%.0f").c_str(), Map(D.Trust, "%.3f").c_str(), Map(D.TrustPeak, "%.3f").c_str(), Map(D.Ready, "%.0f").c_str());
		std::map<std::string, float> Mean;
		for (const auto& [Pl, V] : D.PlaceBirds)
		{
			float Sum = 0.f;
			for (float X : V)
			{
				Sum += X;
			}
			Mean[Pl] = V.empty() ? 0.f : Sum / (float)V.size();
		}
		std::printf("  \"birds_near_mean\": %s,\n  \"seen\": %s,\n  \"hand\": %s,\n  \"idle\": %s,\n  \"no_feed_bird\": %s,\n  \"log\": %s}%s\n",
			Map(Mean, "%.1f").c_str(), List(D.Seen).c_str(), List(D.Hand).c_str(), List(D.Idle).c_str(), List(D.NoFeedBird).c_str(), List(D.Log).c_str(),
			I < Last ? "," : "");
	}
	std::printf("], \"first_tame\": [");
	for (size_t I = 0; I < FirstTame.size(); I++)
	{
		std::printf("%s{\"t\": %.3f, \"species\": \"%s\"}", I ? ", " : "", FirstTame[I].first, FirstTame[I].second.c_str());
	}
	std::printf("], \"palm_s_to_first\": %.0f, \"palm_s\": %.0f, \"friends\": %zu, \"met\": %zu}\n", PalmToFirst, PalmTotal, Friends.size(), Met.size());
	return 0;
}

// The longer activities played start to finish outside the engine (docs/audits/long_activities_f_1222.md): fishing with the
// real session (Private/Fishing/FishingModel) and the film camera with the real film and contest models (Private/Photo),
// each beat checked against what the game plays for it: the sounds and words ULyudFishing::HandleEvents names (read from
// its source), the beats round 12 added (Private/Fishing/FishFeelModel.h, Private/Photo/PhotoFeelModel.h), that every sound
// pool named in the fishing and photo code is a pool of the soundscape with an imported sound or a stand-in that has one,
// and that every fish one can catch has a mesh and a skin to show (its own, or its look-alike's).
//   tools/longsim/run.sh           the checks
//   tools/longsim/run.sh trace     the beats as tables (the audit's "start to finish")
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Fishing/FishFeelModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Photo/PhotoContestModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Photo/PhotoFeelModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Photo/PhotoModel.h"
#include "../../unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Sea/FishModel.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

static int Checks = 0, Failed = 0;
static bool Trace = false;
#define CHECK(Cond, ...) do { ++Checks; if (!(Cond)) { ++Failed; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace
{
	std::string Root;

	std::string ReadFile(const std::string& Rel)
	{
		std::ifstream In(Root + "/" + Rel, std::ios::binary);
		std::stringstream Ss;
		Ss << In.rdbuf();
		return Ss.str();
	}

	bool Exists(const std::string& Rel)
	{
		struct stat St;
		return stat((Root + "/" + Rel).c_str(), &St) == 0;
	}

	/** Every TEXT("<id>") right after Call( in Text. */
	std::vector<std::string> Literals(const std::string& Text, const std::string& Call)
	{
		std::vector<std::string> Out;
		const std::string Key = Call + "(TEXT(\"";
		for (size_t At = Text.find(Key); At != std::string::npos; At = Text.find(Key, At + 1))
		{
			const size_t From = At + Key.size();
			const size_t To = Text.find('"', From);
			if (To != std::string::npos) Out.push_back(Text.substr(From, To - From));
		}
		return Out;
	}

	/** The body of a C++ function "Name(" defined in Text (to the first line that is a lone closing brace). */
	std::string Body(const std::string& Text, const std::string& Name)
	{
		const size_t At = Text.find(Name + "(");
		if (At == std::string::npos) return std::string();
		const size_t End = Text.find("\n}\n", At);
		return Text.substr(At, End == std::string::npos ? std::string::npos : End - At);
	}

	// ------------------------------------------------------------------ sounds: the soundscape's pools, the assets, the stand-ins

	std::map<std::string, std::string> PoolGroup;   // id -> group (Content/Audio/<group>)
	std::map<std::string, std::string> Alias;       // id -> stand-in id (Content/City/sound_alias.json)

	void ReadSounds()
	{
		const std::string Scape = ReadFile("unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Audio/LyudSoundscape.cpp");
		const std::string Key = "{ TEXT(\"";
		for (size_t At = Scape.find(Key); At != std::string::npos; At = Scape.find(Key, At + 1))
		{
			const size_t G0 = At + Key.size(), G1 = Scape.find('"', G0);
			const std::string Mid = "\"), TEXT(\"";
			if (G1 == std::string::npos || Scape.compare(G1, Mid.size(), Mid) != 0) continue;
			const size_t I0 = G1 + Mid.size(), I1 = Scape.find('"', I0);
			if (I1 == std::string::npos) continue;
			PoolGroup.emplace(Scape.substr(I0, I1 - I0), Scape.substr(G0, G1 - G0));
		}
		const std::string Json = ReadFile("unreal/Lyudmilovsk/Content/City/sound_alias.json");
		// "id": "stand-in", one a line (the _doc line has a long value: skipped by its key)
		std::istringstream Lines(Json);
		std::string L;
		while (std::getline(Lines, L))
		{
			const size_t A = L.find('"'), B = L.find('"', A + 1), C = L.find('"', B + 1), D = L.find('"', C + 1);
			if (A == std::string::npos || B == std::string::npos || C == std::string::npos || D == std::string::npos) continue;
			const std::string Id = L.substr(A + 1, B - A - 1);
			if (Id.empty() || Id[0] == '_') continue;
			Alias[Id] = L.substr(C + 1, D - C - 1);
		}
	}

	bool Imported(const std::string& Id)
	{
		const auto G = PoolGroup.find(Id);
		return G != PoolGroup.end() && Exists("unreal/Lyudmilovsk/Content/Audio/" + G->second + "/S_" + Id + "_01.uasset");
	}

	/** How a pool plays: "ok", "alias:<id>", or why it is silent. */
	std::string Plays(const std::string& Id)
	{
		if (PoolGroup.find(Id) == PoolGroup.end()) return "silent: no pool";
		if (Imported(Id)) return "ok";
		const auto A = Alias.find(Id);
		if (A == Alias.end()) return "silent: no sound, no stand-in";
		return Imported(A->second) ? "alias:" + A->second : "silent: stand-in " + A->second + " not imported";
	}

	void CheckPool(const std::string& Id, const char* Where)
	{
		const std::string How = Plays(Id);
		CHECK(How.compare(0, 6, "silent") != 0, "%s names the sound %s: %s", Where, Id.c_str(), How.c_str());
	}

	// ------------------------------------------------------------------ fishing

	using namespace LyudFishing;

	const char* EventName(EEvent E)
	{
		static const char* Names[] = { "CastStart", "Cast", "Landed", "Ashore", "Nibble", "Take", "Hooked", "Missed", "Gone", "BaitStolen",
			"Run", "Snapped", "Escaped", "Landing", "Caught", "Retrieved" };
		return Names[int(E)];
	}
	constexpr int NumEvents = int(EEvent::Retrieved) + 1;

	/** What ULyudFishing::HandleEvents plays for each event, read from its source: the sounds and whether a word is said. */
	struct FGameBeat
	{
		std::vector<std::string> Sounds;
		bool bSays = false;
		/** Seen, not heard, by design: the float twitching, the line flying out, the float back at the rod. */
		bool bSeen = false;
	};
	FGameBeat Game[NumEvents];

	void ReadHandleEvents()
	{
		const std::string Src = ReadFile("unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Fishing/LyudFishing.cpp");
		const std::string Handle = Body(Src, "void ULyudFishing::HandleEvents");
		const std::string CaughtBody = Body(Src, "void ULyudFishing::Caught");
		CHECK(!Handle.empty() && !CaughtBody.empty(), "HandleEvents and Caught found in LyudFishing.cpp");
		for (int E = 0; E < NumEvents; E++)
		{
			const std::string Key = std::string("case LyudF::EEvent::") + EventName(EEvent(E)) + ":";
			const size_t At = Handle.find(Key);
			CHECK(At != std::string::npos, "HandleEvents has a case for %s", EventName(EEvent(E)));
			if (At == std::string::npos) continue;
			// to the next case's label (cases that fall through share the next body: Hooked and Missed do not)
			size_t End = Handle.find("case LyudF::EEvent::", At + Key.size());
			while (End != std::string::npos && Handle.find_first_not_of(" \t\r\n", At + Key.size()) == End)
			{
				End = Handle.find("case LyudF::EEvent::", End + 1);
			}
			std::string Case = Handle.substr(At, End == std::string::npos ? std::string::npos : End - At);
			if (Case.find("Caught();") != std::string::npos) Case += CaughtBody;
			Game[E].Sounds = Literals(Case, "Sound");
			Game[E].bSays = Case.find("Say(") != std::string::npos;
		}
		Game[int(EEvent::Nibble)].bSeen = true;     // the float twitches (Draw: FloatDip)
		Game[int(EEvent::Cast)].bSeen = true;       // the float flies out (Fly), after CastStart's swish
		Game[int(EEvent::Retrieved)].bSeen = true;  // the float is back under the tip
	}

	std::vector<float> Weights()
	{
		std::vector<float> W(NumCatchable(), 0.f);
		W[FindCatchable("Perch")] = 1.f;
		W[FindCatchable("Herring")] = 0.6f;
		W[FindCatchable("RoundGoby")] = 0.5f;
		return W;
	}

	struct FRun
	{
		const char* Name;
		std::vector<std::pair<float, EEvent>> Events;
		int Caught = 0;
		bool bIdleAtEnd = false;
	};

	void Take(FSession& S, FRun& Run, float T)
	{
		for (EEvent E : S.Events()) Run.Events.push_back({ T, E });
	}

	/** One play: cast, then the script per state; Script returns the button for this frame (and may act on the session). */
	template <typename FScript>
	FRun Play(const char* Name, uint32_t Seed, const char* Rod, float Seconds, FScript Script)
	{
		FRun Run{ Name, {}, 0, false };
		FSession S(Seed);
		S.SetTackle(FindTackle(Rod));
		S.SetBait(FindBait("bait_worm"));
		S.Rebait();
		S.SetBiteWeights(Weights());
		const float Dt = 1.f / 30.f;
		for (float T = 0.f; T < Seconds; T += Dt)
		{
			FInput In;
			const int Before = int(S.Events().size());
			Script(S, In, T);
			// a Debug* call above emits at once: those are this frame's too
			if (int(S.Events().size()) > Before)
			{
				for (size_t I = size_t(Before); I < S.Events().size(); I++) Run.Events.push_back({ T, S.Events()[I] });
			}
			S.Step(Dt, In);
			Take(S, Run, T);
			for (EEvent E : S.Events()) if (E == EEvent::Caught) Run.Caught++;
		}
		Run.bIdleAtEnd = S.State() == EState::Idle;
		return Run;
	}

	/** A careful angler's fight: wind while the rod is not bent too far, let it run. */
	bool Fight(const FSession& S, bool& bHold)
	{
		if (bHold) bHold = S.Tension() < 0.8f;
		else bHold = S.Tension() < 0.5f && !S.IsRunning();
		return bHold;
	}

	void CheckFishing()
	{
		ReadHandleEvents();
		std::vector<FRun> Runs;
		// 1. the whole catch: cast, the float waits, a take, the strike a moment later, the fight, the landing, the fish in hand
		{
			bool bHold = false;
			float TakeAt = -1.f;
			Runs.push_back(Play("a perch, start to finish", 7, "fishing_rod", 240.f, [&](FSession& S, FInput& In, float T)
			{
				switch (S.State())
				{
				case EState::Idle: In.bButton = T < 0.5f; break;           // one cast only
				case EState::Charging: In.bButton = S.Charge() < 0.8f; break;
				case EState::Waiting: if (S.Time() > 3.f) S.DebugBite(FindCatchable("Perch")); break;
				case EState::Taking: if (TakeAt < 0.f) TakeAt = T; In.bButton = T - TakeAt > 0.3f; break;
				case EState::Fighting: In.bButton = Fight(S, bHold); break;
				default: break;
				}
			}));
		}
		// 2. struck too early at the float (nothing there yet), then too late at a take
		{
			int Phase = 0;
			Runs.push_back(Play("too early, then too late", 11, "fishing_rod", 40.f, [&](FSession& S, FInput& In, float T)
			{
				switch (S.State())
				{
				case EState::Idle: In.bButton = Phase < 2 && S.Time() > 0.5f; break;
				case EState::Charging: In.bButton = S.Charge() < 0.7f; break;
				case EState::Waiting:
					if (Phase == 0 && S.Time() > 2.f) { In.bButton = true; Phase = 1; }
					else if (Phase == 1 && S.Time() > 2.f) { S.DebugBite(FindCatchable("Perch")); Phase = 2; }
					break;
				default: break;
				}
				(void)T;
			}));
		}
		// 3. a salmon on the float rod wound against its runs (the line goes), and one left slack (it shakes the hook)
		Runs.push_back(Play("a salmon wound against its runs", 5, "fishing_rod", 200.f, [&](FSession& S, FInput& In, float T)
		{
			if (S.State() == EState::Idle && T < 0.1f) S.DebugHook(FindCatchable("Salmon"));
			In.bButton = S.State() == EState::Fighting;
		}));
		// (the first of a few anglers whose perch works the hook out of a slack line)
		for (uint32_t Seed = 1; Seed < 40; Seed++)
		{
			FRun Slack = Play("a perch left slack", Seed, "fishing_rod", 120.f, [&](FSession& S, FInput& In, float T)
			{
				if (S.State() == EState::Idle && T < 0.1f) S.DebugHook(FindCatchable("Perch"));
				In.bButton = false;
			});
			bool bOff = false;
			for (const auto& TE : Slack.Events) bOff = bOff || TE.second == EEvent::Escaped;
			if (bOff || Seed == 39)
			{
				Runs.push_back(Slack);
				break;
			}
		}
		// 4. walking off halfway through the fight: the game winds in (Reset) at 30 m: nothing comes, nothing is caught
		{
			bool bHold = false;
			Runs.push_back(Play("walked off mid-fight", 3, "rod_spinning", 60.f, [&](FSession& S, FInput& In, float T)
			{
				if (S.State() == EState::Idle && T < 0.1f) S.DebugHook(FindCatchable("Perch"));
				if (S.State() == EState::Fighting && T > 2.f) { S.Reset(); return; }
				if (S.State() == EState::Fighting) In.bButton = Fight(S, bHold);
			}));
		}
		// 5. a cast onto the pier's planks
		Runs.push_back(Play("onto the planks", 13, "fishing_rod", 12.f, [&](FSession& S, FInput& In, float T)
		{
			if (S.State() == EState::Idle) In.bButton = T < 0.5f;
			if (S.State() == EState::Charging) In.bButton = S.Charge() < 0.5f;
			if (S.State() == EState::Flying) S.SetLanded(false, 6.f);
		}));

		CHECK(Runs[0].Caught == 1, "the perch is landed (%d)", Runs[0].Caught);
		CHECK(Runs[4].Caught == 0 && Runs[4].bIdleAtEnd, "walking off mid-fight leaves nothing caught and the rod idle");
		std::set<int> Seen;
		for (const FRun& Run : Runs)
		{
			if (Trace) std::printf("\n%s\n  %-7s %-11s %-34s %-26s %s\n", Run.Name, "t, s", "event", "heard (HandleEvents)", "added (FishFeel)", "said");
			for (const auto& TE : Run.Events)
			{
				const int E = int(TE.second);
				Seen.insert(E);
				const LyudFishFeel::FCue Extra = LyudFishFeel::ExtraCue(TE.second);
				std::string Heard;
				for (const std::string& P : Game[E].Sounds) Heard += (Heard.empty() ? "" : ", ") + P;
				if (Trace)
				{
					std::printf("  %7.2f %-11s %-34s %-26s %s\n", TE.first, EventName(TE.second), Heard.empty() ? (Game[E].bSeen ? "(seen)" : "-") : Heard.c_str(),
						Extra.Pool ? Extra.Pool : "", Game[E].bSays ? "yes" : "");
				}
				CHECK(!Game[E].Sounds.empty() || Extra.Pool || Game[E].bSays || Game[E].bSeen, "%s (%s): the event goes by unheard and unsaid", EventName(TE.second), Run.Name);
			}
		}
		// every beat a player meets in those plays was met
		for (const EEvent E : { EEvent::CastStart, EEvent::Landed, EEvent::Take, EEvent::Hooked, EEvent::Missed, EEvent::Gone, EEvent::Landing, EEvent::Caught,
			EEvent::Ashore })
		{
			CHECK(Seen.count(int(E)) == 1, "the plays meet %s", EventName(E));
		}
		CHECK(Seen.count(int(EEvent::Snapped)) == 1 && Seen.count(int(EEvent::Escaped)) == 1, "the plays lose a fish both ways (a snap, an escape)");

		// the strike is heard whether or not a fish is on, and from the rod
		CHECK(LyudFishFeel::ExtraCue(EEvent::Hooked).Pool && LyudFishFeel::ExtraCue(EEvent::Missed).Pool
			&& LyudFishFeel::ExtraCue(EEvent::Missed).At == LyudFishFeel::EAt::Tip, "both strikes whip at the tip");
		// nothing doubled: an added sound is not one the event plays already
		for (int E = 0; E < NumEvents; E++)
		{
			const LyudFishFeel::FCue Extra = LyudFishFeel::ExtraCue(EEvent(E));
			for (const std::string& P : Game[E].Sounds) CHECK(!Extra.Pool || P != Extra.Pool, "%s plays %s twice", EventName(EEvent(E)), P.c_str());
		}
	}

	void CheckSale()
	{
		// the kitchen's door at 60 fps and at 4 fps: the paper then the coins, each once, within the hand's time out
		for (const float Dt : { 1.f / 60.f, 0.25f, 0.7f })
		{
			float T = 0.f;
			int Wrap = 0, Coins = 0;
			float WrapAt = -1.f, CoinsAt = -1.f, Clock = 0.f;
			for (int I = 0; I < 200 && T >= 0.f; I++)
			{
				Clock += Dt;
				const LyudFishFeel::ESale Cue = LyudFishFeel::StepSale(T, Dt);
				if (Cue == LyudFishFeel::ESale::Wrap) { Wrap++; WrapAt = Clock; }
				if (Cue == LyudFishFeel::ESale::Coins) { Coins++; CoinsAt = Clock; }
			}
			CHECK(Wrap == 1 && Coins == 1 && WrapAt < CoinsAt, "a sale at %.3f s a frame: paper %d (%.2f s), coins %d (%.2f s)", Dt, Wrap, WrapAt, Coins, CoinsAt);
			if (Dt < 0.1f) CHECK(CoinsAt <= LyudFishFeel::SaleHandSeconds, "the coins land while the hand is out (%.2f s of %.2f)", CoinsAt, LyudFishFeel::SaleHandSeconds);
			float Idle = -1.f;
			CHECK(LyudFishFeel::StepSale(Idle, Dt) == LyudFishFeel::ESale::None && Idle < 0.f, "no sale, no sound");
		}
		if (Trace)
		{
			std::printf("\nthe kitchen's door, Y\n  0.00 the hand out, palm up (%.2f s)\n  %.2f %s (the catch leaves the hand)\n  %.2f %s (into the palm)\n",
				LyudFishFeel::SaleHandSeconds, LyudFishFeel::SaleWrapAt, LyudFishFeel::SaleWrapPool, LyudFishFeel::SaleCoinsAt, LyudFishFeel::SaleCoinsPool);
		}
	}

	void CheckFishLooks()
	{
		int Own = 0, Like = 0;
		for (int C = 0; C < NumCatchable(); C++)
		{
			const std::string Id = Catchable(C).Id;
			const bool bOwn = Exists("unreal/Lyudmilovsk/Content/Sea/Fish/SM_" + Id + ".uasset") && Exists("unreal/Lyudmilovsk/Content/Sea/Fish/T_" + Id + "_D.uasset");
			const char* L = LyudFishFeel::LookAlike(Id.c_str());
			if (bOwn)
			{
				Own++;
				continue;
			}
			CHECK(L != nullptr, "%s has no mesh of its own and no look-alike: a grey stand-in sprat on the line", Id.c_str());
			if (!L) continue;
			Like++;
			const std::string Ls = L;
			CHECK(Exists("unreal/Lyudmilovsk/Content/Sea/Fish/SM_" + Ls + ".uasset") && Exists("unreal/Lyudmilovsk/Content/Sea/Fish/T_" + Ls + "_D.uasset"),
				"%s's look-alike %s has its mesh and skin", Id.c_str(), L);
			CHECK(LyudFish::FindSpecies(L) >= 0 && LyudFish::FindSpecies(Id.c_str()) >= 0, "%s and %s are fish of the sea's model (their lengths)", Id.c_str(), L);
			if (LyudFish::FindSpecies(L) >= 0 && LyudFish::FindSpecies(Id.c_str()) >= 0)
			{
				// a flatfish never stands in for a round one, nor the other way
				const bool bFlatA = LyudFish::Species(LyudFish::FindSpecies(L)).Way == LyudFish::EWay::Flat;
				const bool bFlatB = LyudFish::Species(LyudFish::FindSpecies(Id.c_str())).Way == LyudFish::EWay::Flat;
				CHECK(bFlatA == bFlatB, "%s and its look-alike %s are of one shape", Id.c_str(), L);
				if (Trace) std::printf("  %-22s shown as %-12s (%.0f cm built, scaled to the catch)\n", Id.c_str(), L, LyudFish::Species(LyudFish::FindSpecies(L)).Length * 100.f);
			}
		}
		if (Trace) std::printf("  catchables: %d with their own look, %d with a look-alike\n", Own, Like);
	}

	// ------------------------------------------------------------------ the film camera

	PhotoModel::FShot Frame(double Hours, float Sharp, const char* Place, const char* Tag)
	{
		PhotoModel::FShot S;
		S.Hours = Hours;
		S.Sharp = Sharp;
		S.Place = Place;
		if (Tag)
		{
			PhotoModel::FSubject Sub;
			Sub.Tag = Tag;
			Sub.Sharp = Sharp;
			S.Subjects.push_back(Sub);
		}
		return S;
	}

	void TraceCue(const char* What, const LyudPhotoFeel::FCue& Cue)
	{
		if (Trace && Cue.Pool) std::printf("  %5.2f %s (%s)\n", Cue.At, Cue.Pool, What);
	}

	void CheckPhoto()
	{
		PhotoModel::FState S;
		if (Trace) std::printf("\nthe film camera, start to finish\n");
		CHECK(S.LoadFilm() && S.FramesLeft() == PhotoModel::FramesPerFilm, "a fresh film: 36 frames");
		for (int I = 0; I < 18; I++) S.Shoot(Frame(14.0 + I * 0.01, 0.8f, "pier", I == 3 ? "maru" : nullptr));
		// walked away halfway (a save, a new session): the film is where it was
		PhotoModel::FState Back;
		CHECK(Back.Restore(S.Save()) && Back.FramesLeft() == 18 && Back.HasFilm(), "half a film survives a save (%d left)", Back.FramesLeft());
		S = Back;
		for (int I = 0; I < 18; I++) S.Shoot(Frame(15.0 + I * 0.01, 0.8f, "market", nullptr));
		CHECK(S.FramesLeft() == 0 && S.Shoot(Frame(16.0, 0.8f, "", nullptr)) == 0, "the 37th frame is refused");
		CHECK(S.Rewind() && S.Exposed() == 1, "rewound: one film in the pocket");
		// the studio: handed in (paid), back before ten (still being done), the morning after (the prints, the album)
		const LyudPhotoFeel::FStudio Pay = LyudPhotoFeel::StudioBeats(false, true);
		CHECK(S.HandIn(17.0) == 1 && Pay.Coins.Pool && !Pay.Paper.Pool && Pay.AlbumAt < 0.f, "handing in is heard paid for, no album");
		if (Trace) { std::printf(" the studio, 17:00: films in\n"); TraceCue("paid", Pay.Coins); }
		const PhotoModel::FDeveloped Early = S.Collect(20.0);
		const LyudPhotoFeel::FStudio Wait = LyudPhotoFeel::StudioBeats(Early.Prints > 0, false);
		CHECK(Early.Rolls.empty() && !Wait.Coins.Pool && !Wait.Paper.Pool && Wait.AlbumAt < 0.f, "before ten: nothing comes, nothing plays but the counter's bell");
		PhotoModel::FState AtStudio;
		CHECK(AtStudio.Restore(S.Save()) && AtStudio.AtStudio() == 1, "a film at the studio survives a save");
		S = AtStudio;
		CHECK(S.LoadFilm() && S.Shoot(Frame(30.0, 0.9f, "park", nullptr)) == 1 && S.Rewind(), "a second film shot meanwhile");
		const PhotoModel::FDeveloped Got = S.Collect(24.0 + 10.0);
		const LyudPhotoFeel::FStudio Both = LyudPhotoFeel::StudioBeats(Got.Prints > 0, S.Exposed() > 0);
		CHECK(Got.Prints == PhotoModel::FramesPerFilm && S.Album().size() == size_t(PhotoModel::FramesPerFilm), "the morning after: 36 prints in the album (%d)", Got.Prints);
		CHECK(Both.Paper.Pool && Both.Coins.Pool && Both.Paper.At < Both.Coins.At, "prints and a new film at once: the envelope, then the coins");
		CHECK(Both.AlbumAt > Both.Coins.At && Both.AlbumAt <= 1.5f, "the album opens on the new prints after the counter's sounds (%.2f s)", Both.AlbumAt);
		CHECK(LyudPhotoFeel::StudioWalkedOffCm >= 150.f && LyudPhotoFeel::StudioWalkedOffCm <= 400.f, "a step at the counter still opens the album, walking off does not");
		if (Trace) { std::printf(" the studio, the morning after: prints out, the second film in\n"); TraceCue("the envelope", Both.Paper); TraceCue("paid", Both.Coins);
			std::printf("  %5.2f the album opens on the newest page\n", Both.AlbumAt); }
		// the contest: a print in by the 25th, the jury on the 26th, the result told once with its prize
		PhotoContest::FState C;
		const PhotoModel::FShot* Print = S.Album().front();
		CHECK(C.CanEnter(2026, 11, 5) && C.Enter(2026, 11, 5, *Print), "a print goes in on the 5th");
		CHECK(!C.Untold(2026, 11, 20), "no result before the jury");
		PhotoContest::FState CBack;
		CHECK(CBack.Restore(C.Save()) && CBack.Find(PhotoContest::ContestOf(2026, 11)), "the entry survives a save");
		const PhotoContest::FEntry* Judged = CBack.Untold(2026, 11, PhotoContest::JudgeDay);
		CHECK(Judged != nullptr, "the result waits at the club from the 26th");
		if (Judged)
		{
			const int Place = PhotoContest::PlaceOf(Judged->Contest, Judged->Score);
			const int Prize = PhotoContest::PrizeOf(Place);
			const LyudPhotoFeel::FCue Coins = LyudPhotoFeel::PrizeCoins(Prize), Claps = LyudPhotoFeel::PrizeClaps(Place);
			CHECK((Prize > 0) == (Coins.Pool != nullptr), "a prize is counted out, no prize no coins (place %d, %d rub.)", Place, Prize);
			CHECK((Place == 1) == (Claps.Pool != nullptr), "a first place is applauded");
			CBack.Told(Judged->Contest);
			CHECK(!CBack.Untold(2026, 11, 27), "told once");
			if (Trace) { std::printf(" the contest box, the 26th: place %d, %d rub.\n", Place, Prize); TraceCue("the prize", Coins); TraceCue("first place", Claps); }
		}
		for (int Place = 1; Place <= PhotoContest::Rivals + 1; Place++)
		{
			const int Prize = PhotoContest::PrizeOf(Place);
			CHECK((Prize > 0) == (LyudPhotoFeel::PrizeCoins(Prize).Pool != nullptr), "place %d: the coins follow the prize", Place);
		}
		// the fair's photo board: held still till the shutter, the frame only with him in the hole
		CHECK(LyudPhotoFeel::InHole(0.f) && LyudPhotoFeel::InHole(20.f) && !LyudPhotoFeel::InHole(120.f), "in the hole, or carried off");
		CHECK(LyudPhotoFeel::BoardFadeIn > 0.1f && LyudPhotoFeel::BoardFadeIn < 0.5f, "the step behind the board fades in quickly");
	}

	void CheckPools()
	{
		ReadSounds();
		CHECK(PoolGroup.size() > 100 && !Alias.empty(), "the soundscape's pools (%zu) and stand-ins (%zu) read", PoolGroup.size(), Alias.size());
		// every sound the fishing and photo code names
		struct FSrc { const char* File; const char* Call; };
		const FSrc Srcs[] = {
			{ "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Fishing/LyudFishing.cpp", "Sound" },
			{ "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Fishing/LyudRowBoat.cpp", "PlayEffect" },
			{ "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Photo/LyudPhoto.cpp", "PlayPhotoSound" },
			{ "unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Photo/LyudPhoto.cpp", "PlayEffect" },
		};
		std::set<std::string> Named;
		for (const FSrc& F : Srcs)
		{
			const std::string Text = ReadFile(F.File);
			CHECK(!Text.empty(), "%s read", F.File);
			for (const std::string& Id : Literals(Text, F.Call))
			{
				if (Named.insert(Id).second) CheckPool(Id, F.File);
			}
		}
		// and the beats' own
		std::vector<const char*> Feel = { LyudFishFeel::BaitPool, LyudFishFeel::SaleWrapPool, LyudFishFeel::SaleCoinsPool, LyudFishFeel::BookOpenPool,
			LyudFishFeel::BookClosePool, LyudFishFeel::BookPagePool, LyudPhotoFeel::BoardBackPool };
		for (int E = 0; E < NumEvents; E++) if (const char* P = LyudFishFeel::ExtraCue(EEvent(E)).Pool) Feel.push_back(P);
		const LyudPhotoFeel::FStudio Both = LyudPhotoFeel::StudioBeats(true, true);
		Feel.push_back(Both.Coins.Pool);
		Feel.push_back(Both.Paper.Pool);
		Feel.push_back(LyudPhotoFeel::PrizeCoins(100).Pool);
		Feel.push_back(LyudPhotoFeel::PrizeClaps(1).Pool);
		for (const char* P : Feel)
		{
			if (Named.insert(P).second) CheckPool(P, "the round 12 beats");
		}
		if (Trace)
		{
			std::printf("\nsounds the fishing and photo code names (%zu)\n", Named.size());
			for (const std::string& Id : Named) std::printf("  %-22s %s\n", Id.c_str(), Plays(Id).c_str());
		}
	}
}

int main(int Argc, char** Argv)
{
	Trace = Argc > 1 && std::strcmp(Argv[1], "trace") == 0;
	const char* Here = std::getenv("LONGSIM_ROOT");
	Root = Here ? Here : ".";
	CheckFishing();
	CheckSale();
	if (Trace) std::printf("\nthe catch's look on the line and in the hand\n");
	CheckFishLooks();
	CheckPhoto();
	CheckPools();
	std::printf("longsim: %d checks, %d failed\n", Checks, Failed);
	return Failed == 0 ? 0 : 1;
}

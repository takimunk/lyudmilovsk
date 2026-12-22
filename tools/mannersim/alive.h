// tools/mannersim/run.sh alive: what somebody who stops and watches sees the townsfolk do with their bodies
// (docs/audits/people-alive/manners.md). A weekday with a shower and a Saturday, everybody drawn, a second a step:
//   - the same manner twice running by one person (with nothing or only idling between), and the same one as a neighbour's
//   - synchrony: in one view (a 16 m square with 6+ people out of doors) the most who start the same gesture in the same second
//   - whether the tempo and the choice go with the persona (the nervous, the calm)
//   - reactions: the rain's start and end, the low sun, friends passing (a greeting answered, both turning), and the player:
//     walking up to a group, standing in somebody's face, running through, creeping up behind
// Included by mannersim.cpp after its helpers (LoadAll, Drawn, FClock, CHECK). ALIVE_DEBUG=1 prints who made up each chorus.
#pragma once

#include <unordered_map>
#include <vector>

namespace LyudAlive
{
	/** A row for anybody anywhere (a fidget of the standing, the sitting): not tied to an activity, a place, a chore. */
	inline bool Generic(const FMannerDef& D)
	{
		return D.Doing.empty() && D.At.empty() && D.Chore.empty() && D.Gather < 0 && D.Going.empty() && D.After.empty() && !D.bSkyShow
			&& !D.bWaiting && !D.bLead && D.Has.empty() && !D.bForce && !D.bReactOnly;
	}

	struct FTercile
	{
		double Picks = 0.0, DrawnS = 0.0, IdleGapSum = 0.0;
		long IdleGaps = 0;
		double LookS = 0.0;
		long Looks = 0;
		long Greets = 0;
		double GreetDrawnS = 0.0;
	};

	struct FDayOut
	{
		const char* Name = "";
		int Weekday = 2;
		float RainFrom = -1.f, RainTo = -1.f;
		// repeats
		long Picks = 0, PickRepeats = 0, GenericPicks = 0, GenericRepeats = 0, GenericCopies = 0;
		std::map<std::string, long> RepeatBy;
		// synchrony (views of 6+ people out of doors)
		long ViewSeconds = 0, Choruses = 0;
		float WorstShare = 0.f, WorstShare8 = 0.f;       // (WorstShare8: views of 8+)
		int WorstCount = 0, WorstPop = 0;
		std::string WorstWhat;
		std::map<std::string, long> ChorusBy;
		// persona terciles (nerve) and curiosity's (looks), warmth's (greetings)
		FTercile ByNerve[3], ByCuriosity[3], ByWarmth[3];
		// rain
		int RainPeople = 0, RainFirstSecond = 0, RainEndPeople = 0, RainEndFirstSecond = 0;
		float RainT50 = 0.f, RainT90 = 0.f;
		// the low sun against noon (out of doors, standing or looking at something: shade_eyes, look_sky, photo)
		long SunLowSamples = 0, SunLowUp = 0, NoonSamples = 0, NoonUp = 0;
		// greetings
		long Greets = 0, Exchanges = 0, BothTurned = 0;
		// the player
		int Passes = 0, PassesAllAtOnce = 0, Seers = 0, Lookers = 0;
		double AllAtOnceSum = 0.0, LookDelaySum = 0.0;
		int CloseTargets = 0, CloseEvents = 0, CloseNervous = 0, CloseNervousReact = 0, CloseCalm = 0, CloseCalmReact = 0, CloseBackOff = 0;
		int CloseNervousShy = 0, CloseCalmShy = 0;     // stepped back, folded their arms or hugged themselves
		int RunPasses = 0, RunEvents = 0, RunGroupAllAtOnce = 0;
		int SneakPasses = 0, SneakEvents = 0, SneakStartles = 0;
		std::map<std::string, int> CloseReactBy;
		double UpdateNs = 0.0;
		long Updates = 0;
	};

	inline int Tercile(float V) { return V < 0.38f ? 0 : (V < 0.6f ? 1 : 2); }

	inline long long CellOf(const V3& P, float Size)
	{
		return ((long long)std::floor(P.X / Size) << 32) ^ (long long)(uint32_t)(int)std::floor(P.Y / Size);
	}

	/** Who could take part in a scene with the player: drawn, awake, out of doors, on their feet or seated. */
	inline bool Awake(const FWorld& W, const FPerson& P)
	{
		return Drawn(W, P) && !P.bIndoors && (P.State == EState::Doing || P.State == EState::Waiting)
			&& (P.Pose == EPose::Stand || P.Pose == EPose::Look || P.Pose == EPose::Sit || P.Pose == EPose::Talk);
	}

	/** One scene with the player (Kind 0: walks up to a group and stands in front of one of them; 1: runs through it;
	 *  2: creeps up behind one of them, crouched), Notice four times a second, as the game. */
	struct FScene
	{
		int Kind = 0;
		int Target = -1;
		float T0 = 0.f;
		V3 From, To, Stop;
		std::vector<int> Group;             // people within 6 m of the target
		std::vector<float> LookStart;       // per group member: when their look at him began (-1 not yet)
		std::vector<float> SeenAt;          // per group member: when he first came where they could see him (-1 never)
		std::vector<float> LookLen;
		std::vector<char> Event;
		std::vector<uint8_t> Reacted;       // per group member: a reaction (EManner) begun during the scene, 0 none
		bool bDone = false;
	};

	inline void RunAliveDay(FDayOut& D)
	{
		FWorld W;
		FManners M;
		if (!LoadAll(W, M))
		{
			Failures++;
			return;
		}
		FClock C;
		C.Seconds = (D.Weekday * 24.0 + 5.0) * 3600.0;
		C.Set(W);
		W.Resettle();
		const size_t N = W.People.size();
		std::vector<float> PrevStart(N, -1e9f), LastPickT(N, -1e9f), IdleFrom(N, -1.f), LookFrom(N, -1.f);
		std::vector<uint8_t> PrevCur(N, 0), LastPick(N, (uint8_t)EManner::Num);
		std::vector<int> PrevLook(N, -2);
		std::vector<char> WasRain(N, 0);
		std::vector<float> RainReact(N, -1.f), RainEndReact(N, -1.f);
		std::vector<char> WasOutAtRain(N, 0);
		struct FGreet { int Who; int LookAt; float T; bool bPaired; };
		std::vector<FGreet> Greets;
		std::vector<int> Shown;
		std::unordered_map<long long, int> Pop;
		std::map<std::pair<long long, int>, int> StartsIn;     // (cell * 131 + manner, the second it starts) -> how many
		std::map<std::pair<long long, int>, std::string> Who_; // (ALIVE_DEBUG: who they are)
		Pop.reserve(4096);
		FMannerNow Now;
		Now.TempC = W.TempC;
		FHeroNow Hero;
		FScene Sc;
		int SceneNo = 0;
		float RainOn = -1.f, RainOff = -1.f;     // the steps the rain began and stopped
		bool bWasRain = false;
		std::vector<char> Holding(N, 0);
		for (double T = 0.0; T < 19.0 * 3600.0; T += 1.0)
		{
			C.Seconds += 1.0;
			C.Set(W);
			const bool bRain = D.RainFrom >= 0.f && W.Hour >= D.RainFrom && W.Hour < D.RainTo;
			W.bRain = bRain;
			W.Rain = bRain ? 0.7f : 0.f;
			W.Step(1.f);
			W.Events.clear();
			Now.Clock = (float)T;
			RainOn = bRain && !bWasRain ? Now.Clock : RainOn;
			RainOff = !bRain && bWasRain ? Now.Clock : RainOff;
			bWasRain = bRain;
			Now.Rain = W.Rain;
			Now.SunAlt = C.SunAlt(W);
			Now.Cloud = bRain ? 0.95f : 0.3f;
			Shown.clear();
			for (const FPerson& P : W.People)
			{
				if (Drawn(W, P))
				{
					Shown.push_back(P.Id);
				}
				else
				{
					M.Release(P.Id, Now.Clock);
				}
			}
			const auto T0 = std::chrono::high_resolution_clock::now();
			for (const int Id : Shown)
			{
				M.Update(W, Id, Now);
			}
			D.UpdateNs += std::chrono::duration<double, std::nano>(std::chrono::high_resolution_clock::now() - T0).count();
			D.Updates += (long)Shown.size();
			const int Sec = (int)std::lround(T);
			if (Sec % 2 == 0)
			{
				M.Passing(W, Shown.data(), (int)Shown.size(), Now);
			}
			// ---- the player's scene: one every 10 minutes from 08:00 to 21:00
			if (!Sc.bDone && Sc.Target >= 0)
			{
				for (int Q = 0; Q < 4; Q++)
				{
					const float Tq = Now.Clock + Q * 0.25f;
					const float U = Tq - Sc.T0;
					const float Speed = Sc.Kind == 1 ? 5.f : (Sc.Kind == 2 ? 1.f : 1.3f);
					const V3 Dir = (Sc.Stop - Sc.From) * (1.f / std::max(0.01f, (Sc.Stop - Sc.From).Len2D()));
					const float Way = (Sc.Stop - Sc.From).Len2D();
					const float Walked = U * Speed;
					Hero = FHeroNow();
					Hero.bThere = true;
					Hero.bCrouch = Sc.Kind == 2;
					if (Walked < Way || Sc.Kind == 1)
					{
						Hero.Pos = Sc.From + Dir * Walked;
						Hero.Vel = Dir * Speed;
					}
					else
					{
						Hero.Pos = Sc.Stop;
						Hero.Vel = V3();
					}
					FMannerNow Nq = Now;
					Nq.Clock = Tq;
					for (const int Id : Shown)
					{
						const FPerson& P = W.People[(size_t)Id];
						if (std::fabs(P.Pos.X - Hero.Pos.X) > 30.f || std::fabs(P.Pos.Y - Hero.Pos.Y) > 30.f)
						{
							continue;
						}
						M.Notice(W, Id, Nq, Hero);
						const ENoticeEvent E = M.TakeEvent(Id);
						for (size_t G = 0; G < Sc.Group.size(); G++)
						{
							if (Sc.Group[G] != Id)
							{
								continue;
							}
							const FMannerState& S = *M.StateOf(Id);
							const V3 To = Hero.Pos - P.Pos;
							const float Yaw = std::atan2(To.Y, To.X) * 57.29578f;
							float Off = std::fabs(std::fmod(Yaw - P.Yaw + 540.f, 360.f) - 180.f);
							if (Sc.SeenAt[G] < 0.f && To.Len2D() < 6.f && Off < 100.f)
							{
								Sc.SeenAt[G] = Tq;
							}
							if (Sc.LookStart[G] < 0.f && S.LookAt == -1 && S.LookUntil > Tq)
							{
								Sc.LookStart[G] = Tq;
								Sc.LookLen[G] = S.LookUntil - Tq;
							}
							if (E != ENoticeEvent::None)
							{
								Sc.Event[G] = (char)E;
							}
							if (!Sc.Reacted[G] && S.bReact && S.Start >= Sc.T0 && S.Cur != EManner::Wave)
							{
								Sc.Reacted[G] = (uint8_t)S.Cur;
							}
						}
					}
				}
				const float Span = Sc.Kind == 1 ? 7.f : (Sc.Kind == 2 ? 14.f : 22.f);
				if (Now.Clock + 1.f - Sc.T0 >= Span)
				{
					Sc.bDone = true;
					// what the group did
					int Seen = 0, Looked = 0;
					std::vector<float> Starts;
					for (size_t G = 0; G < Sc.Group.size(); G++)
					{
						const int Id = Sc.Group[G];
						const FPersona& Who = *M.PersonaOf(Id);
						if (Sc.SeenAt[G] >= 0.f)
						{
							Seen++;
							if (Sc.LookStart[G] >= 0.f)
							{
								Looked++;
								Starts.push_back(Sc.LookStart[G]);
								D.LookDelaySum += std::max(0.f, Sc.LookStart[G] - Sc.SeenAt[G]);
								FTercile& Tc = D.ByCuriosity[Tercile(Who.Curiosity)];
								Tc.LookS += Sc.LookLen[G];
								Tc.Looks++;
							}
						}
						if (Sc.Kind == 0 && Id == Sc.Target)
						{
							D.CloseTargets++;
							const bool bEv = Sc.Event[G] == (char)ENoticeEvent::HeroTooClose;
							D.CloseEvents += bEv ? 1 : 0;
							const FMannerState& S = *M.StateOf(Id);
							const bool bReacted = Sc.Reacted[G] != 0;
							const bool bShy = S.BackOffUntil > Sc.T0 || Sc.Reacted[G] == (uint8_t)EManner::FoldArms || Sc.Reacted[G] == (uint8_t)EManner::HugSelf;
							D.CloseBackOff += S.BackOffUntil > Sc.T0 ? 1 : 0;
							if (bReacted)
							{
								D.CloseReactBy[MannerName((EManner)Sc.Reacted[G])]++;
							}
							if (bEv && Who.Nerve > 0.6f)
							{
								D.CloseNervous++;
								D.CloseNervousReact += bReacted || S.BackOffUntil > Sc.T0 ? 1 : 0;
								D.CloseNervousShy += bShy ? 1 : 0;
							}
							else if (bEv && Who.Nerve < 0.4f)
							{
								D.CloseCalm++;
								D.CloseCalmReact += bReacted || S.BackOffUntil > Sc.T0 ? 1 : 0;
								D.CloseCalmShy += bShy ? 1 : 0;
							}
						}
						if (Sc.Kind == 1 && Sc.Event[G] == (char)ENoticeEvent::HeroRuns)
						{
							D.RunEvents++;
						}
						if (Sc.Kind == 2 && Id == Sc.Target)
						{
							D.SneakEvents += Sc.Event[G] == (char)ENoticeEvent::HeroSneaks ? 1 : 0;
							D.SneakStartles += Sc.Reacted[G] != 0 ? 1 : 0;
						}
					}
					std::sort(Starts.begin(), Starts.end());
					int Most = 0;
					for (size_t A = 0; A < Starts.size(); A++)
					{
						size_t B = A;
						while (B < Starts.size() && Starts[B] - Starts[A] < 1.f)
						{
							B++;
						}
						Most = std::max(Most, (int)(B - A));
					}
					if (Seen >= 4)
					{
						if (Sc.Kind == 0)
						{
							D.Passes++;
							D.Seers += Seen;
							D.Lookers += Looked;
							D.AllAtOnceSum += (double)Most / Seen;
							D.PassesAllAtOnce += Most * 2 >= Seen && Most >= 3 ? 1 : 0;
						}
						else if (Sc.Kind == 1)
						{
							D.RunPasses++;
							D.RunGroupAllAtOnce += Most * 2 >= Seen && Most >= 3 ? 1 : 0;
						}
					}
					if (Sc.Kind == 2)
					{
						D.SneakPasses++;
					}
				}
			}
			if (Sec % 600 == 0 && W.Hour >= 8.f && W.Hour < 21.f && (Sc.Target < 0 || Sc.bDone))
			{
				// the busiest spot out of doors: the awake person with the most awake people within 6 m
				int Best = -1, BestN = 2;
				for (const int A : Shown)
				{
					const FPerson& PA = W.People[(size_t)A];
					if (!Awake(W, PA) || PA.Age < 14)
					{
						continue;
					}
					int Near = 0;
					for (const int B : Shown)
					{
						const FPerson& PB = W.People[(size_t)B];
						Near += B != A && Awake(W, PB) && std::fabs(PB.Pos.X - PA.Pos.X) < 6.f && std::fabs(PB.Pos.Y - PA.Pos.Y) < 6.f
							&& std::fabs(PB.Pos.Z - PA.Pos.Z) < 2.f && (PB.Pos - PA.Pos).Len2D() < 6.f ? 1 : 0;
					}
					if (Near > BestN)
					{
						Best = A;
						BestN = Near;
					}
				}
				if (Best >= 0)
				{
					Sc = FScene();
					Sc.Kind = SceneNo % 3;
					SceneNo++;
					Sc.Target = Best;
					Sc.T0 = Now.Clock + 1.f;
					const FPerson& PT = W.People[(size_t)Best];
					const float Yaw = PT.Yaw / 57.29578f;
					const V3 Fwd(std::cos(Yaw), std::sin(Yaw), 0.f), Side(-std::sin(Yaw), std::cos(Yaw), 0.f);
					if (Sc.Kind == 0)
					{
						// from 16 m off in front, at an angle, to 0.9 m in front of them
						Sc.From = PT.Pos + Fwd * 13.f + Side * 9.f;
						Sc.Stop = PT.Pos + Fwd * 0.9f;
					}
					else if (Sc.Kind == 1)
					{
						// running past 1.5 m in front of them, the length of the group
						Sc.From = PT.Pos + Side * 20.f + Fwd * 1.5f;
						Sc.Stop = PT.Pos - Side * 20.f + Fwd * 1.5f;
					}
					else
					{
						// creeping up from 8 m behind to their back
						Sc.From = PT.Pos - Fwd * 8.f;
						Sc.Stop = PT.Pos - Fwd * 0.7f;
					}
					Sc.From.Z = Sc.Stop.Z = PT.Pos.Z;
					for (const int B : Shown)
					{
						const FPerson& PB = W.People[(size_t)B];
						if (Awake(W, PB) && std::fabs(PB.Pos.Z - PT.Pos.Z) < 2.f && (PB.Pos - PT.Pos).Len2D() < 6.f)
						{
							Sc.Group.push_back(B);
						}
					}
					Sc.LookStart.assign(Sc.Group.size(), -1.f);
					Sc.SeenAt.assign(Sc.Group.size(), -1.f);
					Sc.LookLen.assign(Sc.Group.size(), 0.f);
					Sc.Event.assign(Sc.Group.size(), 0);
					Sc.Reacted.assign(Sc.Group.size(), 0);
				}
			}
			// ---- starts this second
			Pop.clear();
			for (const int Id : Shown)
			{
				const FPerson& P = W.People[(size_t)Id];
				if (!P.bIndoors)
				{
					Pop[CellOf(P.Pos, 16.f)]++;
				}
			}
			for (const int Id : Shown)
			{
				const FPerson& P = W.People[(size_t)Id];
				const FMannerState& S = *M.StateOf(Id);
				const FPersona& Who = *M.PersonaOf(Id);
				FTercile& Tn = D.ByNerve[Tercile(Who.Nerve)];
				Tn.DrawnS += 1.0;
				D.ByWarmth[Tercile(Who.Warmth)].GreetDrawnS += 1.0;
				const bool bStart = S.Cur != EManner::None && (S.Start != PrevStart[(size_t)Id] || (uint8_t)S.Cur != PrevCur[(size_t)Id]);
				if (S.Cur == EManner::None && PrevCur[(size_t)Id] != 0)
				{
					IdleFrom[(size_t)Id] = Now.Clock;
				}
				if (bStart)
				{
					const FMannerDef* Def = M.DefOf(S);
					const bool bPick = !S.bReact && Def && !Def->bForce;
					// (the persona's tempo is the idle stretch in their own time: at work the work sets it, 5-14 s for anybody,
					// so counting those measured who was at work that day, not how calm they are)
					const bool bAtWork = P.State == EState::Doing && P.Activity >= 0 && P.Activity < (int)W.Activities.size()
						&& !W.Activities[(size_t)P.Activity].bFree;
					if (IdleFrom[(size_t)Id] >= 0.f && bPick && !bAtWork)
					{
						Tn.IdleGapSum += Now.Clock - IdleFrom[(size_t)Id];
						Tn.IdleGaps++;
					}
					IdleFrom[(size_t)Id] = -1.f;
					if (bPick)
					{
						Tn.Picks += 1.0;
						D.Picks++;
						const bool bRepeat = LastPick[(size_t)Id] == (uint8_t)S.Cur;
						D.PickRepeats += bRepeat ? 1 : 0;
						if (Generic(*Def))
						{
							D.GenericPicks++;
							D.GenericRepeats += bRepeat ? 1 : 0;
							if (bRepeat)
							{
								D.RepeatBy[MannerName(S.Cur)]++;
							}
							// a neighbour within 8 m doing the same one now
							bool bCopy = false;
							for (const int B : Shown)
							{
								const FPerson& PB = W.People[(size_t)B];
								if (B != Id && B != P.Partner && std::fabs(PB.Pos.X - P.Pos.X) < 8.f && std::fabs(PB.Pos.Y - P.Pos.Y) < 8.f
									&& std::fabs(PB.Pos.Z - P.Pos.Z) < 2.f && M.StateOf(B)->Cur == S.Cur && (PB.Pos - P.Pos).Len2D() < 8.f)
								{
									bCopy = true;
									break;
								}
							}
							D.GenericCopies += bCopy ? 1 : 0;
						}
						LastPick[(size_t)Id] = (uint8_t)S.Cur;
						LastPickT[(size_t)Id] = Now.Clock;
					}
					if (!P.bIndoors && !(Def && Def->bSkyShow))
					{
						StartsIn[{ CellOf(P.Pos, 16.f) * 131 + (long long)S.Cur, (int)std::floor(S.Start) }]++;
						if (std::getenv("ALIVE_DEBUG"))
						{
							char Buf[200];
							std::snprintf(Buf, sizeof Buf, "%s start %.2f react %d look %d walk %d; ", P.Key.c_str(), S.Start, (int)S.bReact, S.LookAt, (int)(P.Pose == EPose::Walk));
							Who_[{ CellOf(P.Pos, 16.f) * 131 + (long long)S.Cur, (int)std::floor(S.Start) }] += Buf;
						}
					}
					if (S.bReact && (S.Cur == EManner::Wave || S.Cur == EManner::Nod))
					{
						D.Greets++;
						D.ByWarmth[Tercile(Who.Warmth)].Greets++;
						// answered: somebody within 5 m greeted within 2 s either way
						bool bPaired = false;
						for (FGreet& G : Greets)
						{
							if (!G.bPaired && G.Who != Id && Now.Clock - G.T <= 2.f && (W.People[(size_t)G.Who].Pos - P.Pos).Len2D() < 5.5f)
							{
								G.bPaired = bPaired = true;
								D.Exchanges++;
								D.BothTurned += (G.LookAt == Id || PrevLook[(size_t)G.Who] == Id) && S.LookAt == G.Who ? 1 : 0;
								break;
							}
						}
						Greets.push_back({ Id, S.LookAt, Now.Clock, bPaired });
					}
				}
				// rain
				const FMannerDef* CurDef = M.DefOf(S);
				const bool bRainRow = !S.bReact && CurDef && CurDef->bForce && CurDef->Rain == 1;
				if (RainOn >= 0.f && Now.Clock >= RainOn && Now.Clock < RainOn + 1.f && !P.bIndoors)
				{
					WasOutAtRain[(size_t)Id] = 1;
				}
				if (WasOutAtRain[(size_t)Id] && RainReact[(size_t)Id] < 0.f && bRainRow && Now.Clock < RainOn + 30.f)
				{
					RainReact[(size_t)Id] = Now.Clock - RainOn;
				}
				if (RainOff == Now.Clock)
				{
					WasRain[(size_t)Id] = Holding[(size_t)Id];
				}
				Holding[(size_t)Id] = S.Cur == EManner::Umbrella ? 1 : 0;
				if (WasRain[(size_t)Id] && RainEndReact[(size_t)Id] < 0.f && S.Cur != EManner::Umbrella && Now.Clock >= RainOff && Now.Clock < RainOff + 30.f)
				{
					RainEndReact[(size_t)Id] = Now.Clock - RainOff;
				}
				// the low sun
				if (Sec % 10 == 0 && !P.bIndoors && P.State == EState::Doing && (P.Pose == EPose::Stand || P.Pose == EPose::Look) && !bRain)
				{
					const bool bUp = S.Cur == EManner::ShadeEyes || S.Cur == EManner::LookSky || S.Cur == EManner::Photo;
					if (Now.SunAlt > 0.f && Now.SunAlt < 14.f && W.Hour > 12.f)
					{
						D.SunLowSamples++;
						D.SunLowUp += bUp ? 1 : 0;
					}
					else if (W.Hour >= 11.f && W.Hour < 13.f)
					{
						D.NoonSamples++;
						D.NoonUp += bUp ? 1 : 0;
					}
				}
				PrevStart[(size_t)Id] = S.Start;
				PrevCur[(size_t)Id] = (uint8_t)S.Cur;
				PrevLook[(size_t)Id] = S.LookAt;
			}
			Greets.erase(std::remove_if(Greets.begin(), Greets.end(), [&Now](const FGreet& G) { return Now.Clock - G.T > 3.f; }), Greets.end());
			for (auto It0 = StartsIn.begin(); It0 != StartsIn.end();)
			{
				// (a second is judged once nothing more can start in it)
				if (It0->first.second > Sec - 3)
				{
					++It0;
					continue;
				}
				const auto KV = *It0;
				It0 = StartsIn.erase(It0);
				const long long Cell = (KV.first.first - (KV.first.first % 131 + 131) % 131) / 131;
				const int Man = (int)((KV.first.first % 131 + 131) % 131);
				const auto It = Pop.find(Cell);
				if (It == Pop.end() || It->second < 6)
				{
					continue;
				}
				const float Share = (float)KV.second / It->second;
				if (KV.first.second < 120)
				{
					// (the first two minutes: everybody's state is set at once as the world begins, before anybody watches)
					continue;
				}
				if (KV.second >= 3)
				{
					D.Choruses++;
					D.ChorusBy[MannerName((EManner)Man)]++;
				}
				if (KV.second >= 3 && std::getenv("ALIVE_DEBUG"))
				{
					std::printf("    debug %s: %s\n", MannerName((EManner)Man), Who_[KV.first].c_str());
				}
				Who_.erase(KV.first);
				// (the 8+ worst leaves out greetings: a greeting and its answer are a pair by nature; their choruses count below)
				if (It->second >= 8 && Share > D.WorstShare8 && Man != (int)EManner::Nod && Man != (int)EManner::Wave)
				{
					D.WorstShare8 = Share;
				}
				if (Share > D.WorstShare && KV.second >= 2)
				{
					D.WorstShare = Share;
					D.WorstCount = KV.second;
					D.WorstPop = It->second;
					char Buf[96];
					const int At = KV.first.second + 5 * 3600;
					std::snprintf(Buf, sizeof Buf, "%s at %02d:%02d:%02d", MannerName((EManner)Man), At / 3600, At / 60 % 60, At % 60);
					D.WorstWhat = Buf;
				}
			}
			for (const auto& KV : Pop)
			{
				D.ViewSeconds += KV.second >= 6 && Sec >= 120 ? 1 : 0;
			}
		}
		std::vector<float> R;
		for (size_t I = 0; I < N; I++)
		{
			if (WasOutAtRain[I])
			{
				D.RainPeople++;
				if (RainReact[I] >= 0.f)
				{
					R.push_back(RainReact[I]);
					D.RainFirstSecond += RainReact[I] <= 1.f ? 1 : 0;
				}
			}
			if (WasRain[I])
			{
				D.RainEndPeople++;
				D.RainEndFirstSecond += RainEndReact[I] >= 0.f && RainEndReact[I] <= 1.f ? 1 : 0;
			}
		}
		std::sort(R.begin(), R.end());
		if (!R.empty())
		{
			D.RainT50 = R[R.size() / 2];
			D.RainT90 = R[R.size() * 9 / 10];
		}
	}

	inline double Pct(double A, double B) { return B > 0.0 ? 100.0 * A / B : 0.0; }

	inline void Report(const FDayOut& D)
	{
		std::printf("%s:\n", D.Name);
		std::printf("  picks %ld: the same manner as the last pick %.1f%%; generic (a fidget anybody does) %ld: twice running %.1f%%, the same as a neighbour within 8 m is doing %.1f%%\n",
			D.Picks, Pct((double)D.PickRepeats, (double)D.Picks), D.GenericPicks, Pct((double)D.GenericRepeats, (double)D.GenericPicks), Pct((double)D.GenericCopies, (double)D.GenericPicks));
		std::printf("    twice running, by manner:");
		for (const auto& KV : D.RepeatBy)
		{
			if (KV.second * 50 > D.GenericRepeats)
			{
				std::printf(" %s %ld", KV.first.c_str(), KV.second);
			}
		}
		std::printf("\n");
		std::printf("  synchrony: %ld view-seconds (16 m, 6+ out of doors); %ld times 3+ started the same gesture in one second; worst %d of %d (%.0f%%) %s; in views of 8+ %.0f%%\n",
			D.ViewSeconds, D.Choruses, D.WorstCount, D.WorstPop, D.WorstShare * 100.f, D.WorstWhat.c_str(), D.WorstShare8 * 100.f);
		std::printf("    choruses by manner:");
		for (const auto& KV : D.ChorusBy)
		{
			std::printf(" %s %ld", KV.first.c_str(), KV.second);
		}
		std::printf("\n");
		static const char* const Ter[] = { "low", "mid", "high" };
		std::printf("  by nerve: picks an hour drawn / mean idle gap s:");
		for (int I = 0; I < 3; I++)
		{
			const FTercile& T = D.ByNerve[I];
			std::printf("  %s %.0f / %.1f", Ter[I], T.Picks * 3600.0 / std::max(1.0, T.DrawnS), T.IdleGapSum / std::max(1L, T.IdleGaps));
		}
		std::printf("\n  by curiosity: looks at the player / mean length s:");
		for (int I = 0; I < 3; I++)
		{
			const FTercile& T = D.ByCuriosity[I];
			std::printf("  %s %ld / %.1f", Ter[I], T.Looks, T.LookS / std::max(1L, T.Looks));
		}
		std::printf("\n  by warmth: greetings an hour drawn:");
		for (int I = 0; I < 3; I++)
		{
			const FTercile& T = D.ByWarmth[I];
			std::printf("  %s %.2f", Ter[I], T.Greets * 3600.0 / std::max(1.0, T.GreetDrawnS));
		}
		std::printf("\n");
		if (D.RainFrom >= 0.f)
		{
			std::printf("  the rain: %d out of doors as it began, %d of them within the first second (%.0f%%), half by %.0f s, 90%% by %.0f s; at its end %d under it, %d done within the first second\n",
				D.RainPeople, D.RainFirstSecond, Pct(D.RainFirstSecond, D.RainPeople), D.RainT50, D.RainT90, D.RainEndPeople, D.RainEndFirstSecond);
		}
		std::printf("  the low sun: %.1f%% of those out standing look up or shade their eyes (noon %.1f%%)\n", Pct((double)D.SunLowUp, (double)D.SunLowSamples),
			Pct((double)D.NoonUp, (double)D.NoonSamples));
		std::printf("  greetings %ld: %ld answered (%.0f%% of greetings are half an exchange), %ld with both turned to each other\n", D.Greets, D.Exchanges,
			Pct(2.0 * D.Exchanges, (double)D.Greets), D.BothTurned);
		std::printf("  the player walks up to a group (%d scenes, groups of 4+ who could see him): %.0f%% looked, mean delay %.1f s; half the group or more (3+) turned within one second in %d (%.0f%%); on average %.0f%% of the group in its busiest second\n",
			D.Passes, Pct(D.Lookers, D.Seers), D.LookDelaySum / std::max(1, D.Lookers), D.PassesAllAtOnce, Pct(D.PassesAllAtOnce, D.Passes), 100.0 * D.AllAtOnceSum / std::max(1, D.Passes));
		std::printf("    stands in one's face: %d of %d said so (hero_close); of those nervous %d of %d reacted, calm %d of %d; stepped back %d; reactions:", D.CloseEvents, D.CloseTargets,
			D.CloseNervousReact, D.CloseNervous, D.CloseCalmReact, D.CloseCalm, D.CloseBackOff);
		for (const auto& KV : D.CloseReactBy)
		{
			std::printf(" %s %d", KV.first.c_str(), KV.second);
		}
		std::printf("\n    runs through: %d scenes, %d hero_runs, half the group (3+) turned within one second in %d; creeps up behind: %d scenes, %d felt it, %d started\n",
			D.RunPasses, D.RunEvents, D.RunGroupAllAtOnce, D.SneakPasses, D.SneakEvents, D.SneakStartles);
		std::printf("  an update costs %.0f ns\n", D.UpdateNs / std::max(1L, D.Updates));
	}

	inline void Run()
	{
		FDayOut Wed, Sat;
		Wed.Name = "a Wednesday, a shower at 14:00";
		Wed.Weekday = 2;
		Wed.RainFrom = 14.f;
		Wed.RainTo = 15.f;
		Sat.Name = "a Saturday";
		Sat.Weekday = 5;
		RunAliveDay(Wed);
		Report(Wed);
		RunAliveDay(Sat);
		Report(Sat);
		const long GP = Wed.GenericPicks + Sat.GenericPicks;
		const double Repeat = (double)(Wed.GenericRepeats + Sat.GenericRepeats) / std::max(1L, GP);
		const double Copy = (double)(Wed.GenericCopies + Sat.GenericCopies) / std::max(1L, GP);
		const float Worst = std::max(Wed.WorstShare8, Sat.WorstShare8);
		const long Choruses = Wed.Choruses + Sat.Choruses;
		const long Views = Wed.ViewSeconds + Sat.ViewSeconds;
		const int Passes = Wed.Passes + Sat.Passes;
		const double AllAtOnce = (double)(Wed.PassesAllAtOnce + Sat.PassesAllAtOnce) / std::max(1, Passes);
		const int Seers = Wed.Seers + Sat.Seers, Lookers = Wed.Lookers + Sat.Lookers;
		std::printf("checks:\n");
		CHECK(GP > 2000 && Repeat < 0.12, "a fidget isn't done twice running (%.1f%% of %ld generic picks)", Repeat * 100.0, GP);
		CHECK(Copy < 0.2, "a fidget isn't the one a neighbour within 8 m is doing (%.1f%%)", Copy * 100.0);
		CHECK(Worst <= 0.34f, "in one view (16 m, 8+ people) no more than a third start the same gesture (not a greeting) in the same second (worst %.0f%%; with 6+, any: %s)",
			Worst * 100.f, Wed.WorstShare >= Sat.WorstShare ? Wed.WorstWhat.c_str() : Sat.WorstWhat.c_str());
		CHECK(Choruses * 20000 < Views, "three or more starting the same gesture in one view in one second is rare (%ld in %ld view-seconds)", Choruses, Views);
		CHECK(Wed.RainPeople > 30 && Wed.RainFirstSecond * 3 < Wed.RainPeople && Wed.RainT90 > 2.f && Wed.RainT90 < 12.f,
			"the rain: not all at once, all within seconds (%d of %d in the first second, 90%% by %.0f s)", Wed.RainFirstSecond, Wed.RainPeople, Wed.RainT90);
		CHECK(Wed.RainEndPeople > 10 && Wed.RainEndFirstSecond * 3 < Wed.RainEndPeople, "the rain's end: umbrellas don't all close in one second (%d of %d)",
			Wed.RainEndFirstSecond, Wed.RainEndPeople);
		CHECK(Passes >= 20 && AllAtOnce < 0.15, "the player walking up to a group: half of it (3+) doesn't turn to him in the same second (%.0f%% of %d scenes)",
			AllAtOnce * 100.0, Passes);
		CHECK(Lookers * 10 > Seers * 4 && Lookers * 10 < Seers * 9, "... but many look, not everybody (%d of %d)", Lookers, Seers);
		const FTercile& CurLo = Wed.ByCuriosity[0];
		const FTercile& CurHi = Wed.ByCuriosity[2];
		CHECK(CurHi.Looks > 0 && CurLo.Looks > 0 && CurHi.LookS / CurHi.Looks > 1.3 * (CurLo.LookS / CurLo.Looks), "the curious look longer (%.1f s against %.1f)",
			CurHi.LookS / std::max(1L, CurHi.Looks), CurLo.LookS / std::max(1L, CurLo.Looks));
		const int Nerv = Wed.CloseNervous + Sat.CloseNervous, NervS = Wed.CloseNervousShy + Sat.CloseNervousShy;
		const int Calm = Wed.CloseCalm + Sat.CloseCalm, CalmS = Wed.CloseCalmShy + Sat.CloseCalmShy;
		const int CalmR = Wed.CloseCalmReact + Sat.CloseCalmReact;
		CHECK(Nerv > 3 && NervS * 2 > Nerv && CalmS * 4 <= Calm, "standing in their face (hero_close): the nervous step back, fold their arms (%d of %d), the calm don't (%d of %d; %d nodded)",
			NervS, Nerv, CalmS, Calm, CalmR - CalmS);
		const FTercile& NLo = Wed.ByNerve[0];
		const FTercile& NHi = Wed.ByNerve[2];
		const double GapLo = NLo.IdleGapSum / std::max(1L, NLo.IdleGaps), GapHi = NHi.IdleGapSum / std::max(1L, NHi.IdleGaps);
		// (at work the work sets the pace: the idle stretch is the persona's only in their own time)
		CHECK(GapLo > 1.25 * GapHi, "the calm idle longer between things than the nervous (%.1f s against %.1f)", GapLo, GapHi);
		const long Gr = Wed.Greets + Sat.Greets, Ex = Wed.Exchanges + Sat.Exchanges;
		CHECK(Gr > 20 && Ex * 2 * 10 > Gr * 5, "a greeting in passing is answered (%ld exchanges of %ld greetings)", Ex, Gr);
		CHECK(Wed.SunLowUp * (double)Wed.NoonSamples > 2.0 * Wed.NoonUp * (double)Wed.SunLowSamples && Wed.SunLowSamples > 0,
			"the low sun turns heads (%.1f%% of those standing out, %.1f%% at noon)", Pct((double)Wed.SunLowUp, (double)Wed.SunLowSamples), Pct((double)Wed.NoonUp, (double)Wed.NoonSamples));
	}
}

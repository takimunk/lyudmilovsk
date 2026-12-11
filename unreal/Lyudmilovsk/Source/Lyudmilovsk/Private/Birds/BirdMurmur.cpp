#include "BirdMurmur.h"
#include "../Common/LyudModelMath.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace LyudBirds
{
	namespace
	{
		constexpr float BirdMurmurPi = 3.14159265f;
		constexpr float BirdMurmurMass = 0.08f;          // kg, a starling
		constexpr float Grav = 9.81f;
		constexpr float BirdMurmurH = 1.f / 25.f;        // s, the flock's step
		constexpr float BirdMurmurV0 = 11.f;             // m/s cruise
		// StarDisplay's social weights (Hildenbrandt et al. 2010), as in Murmuration
		constexpr int BirdMurmurK = 7;
		constexpr int BirdMurmurKWide = 10;
		constexpr float Separation = 1.f, Alignment = 0.5f, Cohesion = 1.f;
		constexpr float HardRadius = 0.2f, BirdMurmurSigma = 1.37f, BlindAngle = 90.f, BirdMurmurMaxRange = 25.f, SpeedAlign = 1.f;
		constexpr float EscapeContagion = 40.f;
		constexpr float BirdMurmurMaxBank = 60.f * BirdMurmurPi / 180.f, MaxLift = 2.f, RollRate = 6.f, BirdMurmurNoise = 0.01f;
		constexpr float InformedFraction = 0.12f, LeaderWeight = 0.2f, FollowShare = 0.25f;
		constexpr float RoamR = 170.f;         // m round the roost the flock wanders
		constexpr float BirdMurmurCell = 2.f;
		constexpr int HBits = 14, HSize = 1 << HBits, HMask = HSize - 1;

		using LyudModelMath::F::Clamp;
		float Hyp3(float A, float B, float C) { return std::sqrt(A * A + B * B + C * C); }
		float BirdMurmurSmooth(float A, float B, float X) { const float T = Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }
		constexpr uint32_t BirdMurmurHX = 73856093u, BirdMurmurHY = 19349663u, BirdMurmurHZ = 83492791u;
		uint32_t BirdMurmurHash(int X, int Y, int Z) { return ((uint32_t)X * BirdMurmurHX ^ (uint32_t)Y * BirdMurmurHY ^ (uint32_t)Z * BirdMurmurHZ) & HMask; }

		/** The cells of the neighbour search's shells round a bird's cell, ring R = 0..MaxShell, in the order the nested
		 *  DX, DY, DZ loops met them (the shell's faces whole, its inside only at DZ = -R and R), each offset already
		 *  multiplied by its hash factor: (C + D) * F = C * F + D * F in unsigned arithmetic, so the bucket of a cell is
		 *  the same as Hash gives. One flat run per ring instead of three loops whose ends the CPU kept mispredicting. */
		constexpr int MaxShell = 8;
		struct FShellCell { uint32_t X, Y, Z; };
		struct FShells
		{
			std::vector<FShellCell> Cells;
			int Begin[MaxShell + 2] = {};
			FShells()
			{
				for (int R = 0; R <= MaxShell; R++)
				{
					Begin[R] = (int)Cells.size();
					for (int DX = -R; DX <= R; DX++)
					{
						for (int DY = -R; DY <= R; DY++)
						{
							const bool bShell = DX == -R || DX == R || DY == -R || DY == R;
							const int Step = bShell ? 1 : std::max(1, 2 * R);
							for (int DZ = -R; DZ <= R; DZ += Step)
							{
								Cells.push_back({ (uint32_t)DX * BirdMurmurHX, (uint32_t)DY * BirdMurmurHY, (uint32_t)DZ * BirdMurmurHZ });
							}
						}
					}
				}
				Begin[MaxShell + 1] = (int)Cells.size();
			}
		};
		constexpr int MaxRing = (2 * MaxShell + 1) * (2 * MaxShell + 1) * (2 * MaxShell + 1) - (2 * MaxShell - 1) * (2 * MaxShell - 1) * (2 * MaxShell - 1);
		const FShells& Shells()
		{
			static const FShells S;
			return S;
		}
		float HashRnd(uint32_t A, uint32_t B)
		{
			uint32_t Hh = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u;
			Hh ^= Hh >> 15; Hh *= 0x2C1B3C6Du; Hh ^= Hh >> 12; Hh *= 0x297A2D39u; Hh ^= Hh >> 15;
			return (Hh >> 8) * (1.f / 16777216.f);
		}
	}

	FMurmuration::FMurmuration(const FWorld& W, int Species, int RoostSite)
		: SpeciesIdx(Species)
	{
		// the reedbed: every site of the roost's kind within 60 m of it
		const FSite& R = W.Sites[RoostSite];
		V3 Sum;
		for (int I = 0; I < (int)W.Sites.size(); I++)
		{
			const FSite& S = W.Sites[I];
			if (S.Kind == R.Kind && (S.Center() - R.Center()).Len2D() < 60.f)
			{
				RoostSites.push_back(I);
				Sum += S.Center();
			}
		}
		RoostC = Sum * (1.f / std::max<size_t>(1, RoostSites.size()));
		for (int I : RoostSites)
		{
			RoostR = std::max(RoostR, (W.Sites[I].Center() - RoostC).Len2D() + W.Sites[I].Radius);
		}
		Goal = C = RoostC + V3(0.f, 0.f, 45.f);
		Span.assign(HSize, FSpan());
		Used.clear();
	}

	bool FMurmuration::IsRoostSite(int Site) const
	{
		return std::find(RoostSites.begin(), RoostSites.end(), Site) != RoostSites.end();
	}

	int FMurmuration::PickRoostSite(const FWorld& W, uint32_t& R) const
	{
		return RoostSites.empty() ? -1 : RoostSites[(size_t)(W.Rand(R) * RoostSites.size()) % RoostSites.size()];
	}

	V3 FMurmuration::Centre() const { return bFormed ? C : RoostC + V3(0.f, 0.f, 45.f); }

	float FMurmuration::Rnd()
	{
		Rng ^= Rng << 13;
		Rng ^= Rng >> 17;
		Rng ^= Rng << 5;
		return (Rng & 0xffffff) / 16777216.f;
	}

	float FMurmuration::BankOf(int Id) const
	{
		return Id >= 0 && Id < (int)SlotOf.size() && SlotOf[Id] >= 0 ? M[SlotOf[Id]].Bank : 0.f;
	}

	void FMurmuration::Add(FWorld& W, int Id)
	{
		if ((int)SlotOf.size() < (int)W.Birds.size())
		{
			SlotOf.resize(W.Birds.size(), -1);
		}
		if (SlotOf[Id] >= 0)
		{
			return;
		}
		FBird& B = W.Birds[Id];
		FM F;
		F.Id = Id;
		// each bird its own speed, height and roll rate (fixed ranks), and a slowly drifting mood
		F.Rank = std::fmod(Id * 0.6180339887f, 1.f);
		F.SpeedN = (std::fmod(Id * 0.7548776662f + 0.31f, 1.f) - 0.5f) * 2.f;
		F.AltN = (W.Rand(B.Rng) - 0.5f) * 2.f;
		F.RollN = (W.Rand(B.Rng) - 0.5f) * 2.f;
		F.Mood = (W.Rand(B.Rng) - 0.5f);
		SlotOf[Id] = (int)M.size();
		M.push_back(F);
		W.SetAct(B, EAct::Murmur, 0.f);
		B.Target = -1;
		B.Site = -1;
		B.Delay = 0.f;
		B.bFlushDue = false;
		B.bLook = false;
	}

	void FMurmuration::Remove(int Index)
	{
		SlotOf[M[Index].Id] = -1;
		if (Index != (int)M.size() - 1)
		{
			M[Index] = M.back();
			SlotOf[M[Index].Id] = Index;
		}
		M.pop_back();
	}

	void FMurmuration::Join(FWorld& W, int Id)
	{
		FBird& B = W.Birds[Id];
		if (B.Vel.Len() < 4.f)
		{
			B.Vel = (Centre() - B.Pos).Norm() * BirdMurmurV0;
		}
		Add(W, Id);
	}

	void FMurmuration::Place(FWorld& W, int Id)
	{
		FBird& B = W.Birds[Id];
		// a ball round the flock, all heading the same way
		const float A = W.Rand(B.Rng) * 2.f * BirdMurmurPi, R = 25.f * std::cbrt(W.Rand(B.Rng));
		const float E = (W.Rand(B.Rng) - 0.5f) * 0.6f;
		const V3 Ce = Centre();
		B.Pos = Ce + V3(std::cos(A) * R, std::sin(A) * R, E * R);
		B.Vel = V3(std::cos(GoalT + 1.f), std::sin(GoalT + 1.f), 0.f) * BirdMurmurV0;
		B.Yaw = std::atan2(B.Vel.Y, B.Vel.X);
		Add(W, Id);
		bFormed = true;
		C = Ce;
	}

	void FMurmuration::Clear()
	{
		for (const FM& F : M)
		{
			SlotOf[F.Id] = -1;
		}
		M.clear();
		bFormed = false;
		Impulses.clear();
	}

	int FMurmuration::RimBird(const FWorld& W, uint32_t& R) const
	{
		int Best = -1;
		float BestD = -1.f;
		for (int S = 0; S < 30 && !M.empty(); S++)
		{
			const FM& F = M[(size_t)(W.Rand(R) * M.size()) % M.size()];
			if (F.bDown)
			{
				continue;
			}
			const float D = (W.Birds[F.Id].Pos - C).Len();
			if (D > BestD)
			{
				BestD = D;
				Best = F.Id;
			}
		}
		return Best;
	}

	/** A new place for the flock to head for: over the roost and the land round it, out over the sea only along the coast. */
	void FMurmuration::NewGoal(const FWorld& W, float Hm)
	{
		const float MaxOff = W.Opt.MurmurOffshore;
		const bool bLate = Hm > DescendMinutes;
		for (int Try = 0; Try < 24; Try++)
		{
			const float A = Rnd() * 2.f * BirdMurmurPi, R = (bLate ? 60.f : RoamR) * std::sqrt(Rnd());
			V3 P = RoostC + V3(std::cos(A) * R, std::sin(A) * R, 0.f);
			if (W.Offshore(P.X, P.Y) > MaxOff * 0.3f)
			{
				continue;
			}
			const float Ground = std::max(W.TopZ(P.X, P.Y), W.SeaZ);
			P.Z = Ground + (bLate ? 25.f : 35.f + Rnd() * 40.f);
			Goal = P;
			GoalT = 9.f + Rnd() * 12.f;
			return;
		}
		Goal = RoostC + V3(0.f, 0.f, 45.f);
		GoalT = 8.f;
	}

	void FMurmuration::Step(FWorld& W, float Dt)
	{
		const auto T0 = std::chrono::steady_clock::now();
		struct FTime
		{
			const std::chrono::steady_clock::time_point& T0;
			double& Ms;
			~FTime() { Ms += std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count() * 1000.0; }
		} Timer{ T0, CpuMs };
		const FSpecies& S = SpeciesTable()[SpeciesIdx];
		const float Hm = (W.Hour - W.Sunset) * 60.f;
		const float End = S.RoostMinutes;
		const bool bOn = Hm > StartMinutes && Hm < End;
		if ((int)SlotOf.size() < (int)W.Birds.size())
		{
			SlotOf.resize(W.Birds.size(), -1);
		}
		// arrivals: groups flying in join the flock when they reach it; after the end they go straight to the reed
		for (FBird& B : W.Birds)
		{
			if (B.Species != SpeciesIdx || B.Target != -6 || B.bGone || B.Act == EAct::Murmur || !IsAirborne(B.Act))
			{
				continue;
			}
			if (!bOn)
			{
				B.Target = -1;
				const int Site = PickRoostSite(W, B.Rng);
				W.FlyTo(B, Site, W.SpotFor(B, Site));
				continue;
			}
			if ((B.Pos - Centre()).Len2D() < 160.f)
			{
				Join(W, B.Id);
			}
		}
		// birds taken out from elsewhere (the player became one)
		for (int I = (int)M.size() - 1; I >= 0; I--)
		{
			if (W.Birds[M[I].Id].Act != EAct::Murmur)
			{
				Remove(I);
			}
		}
		if (M.empty())
		{
			bFormed = false;
			Acc = 0.f;
			return;
		}
		if (!bFormed)
		{
			bFormed = true;
			C = W.Birds[M[0].Id].Pos;
			NewGoal(W, Hm);
		}
		Acc += Dt;
		int Steps = 0;
		while (Acc >= BirdMurmurH && Steps < 8)
		{
			Sub(W, BirdMurmurH, Hm);
			Acc -= BirdMurmurH;
			Steps++;
		}
		Acc = std::min(Acc, BirdMurmurH);
	}

	// --- social forces (StarDisplay, as Murmuration's StarlingFlock.cpp) -----------------------------------------

	void FMurmuration::BuildGrid(const FWorld& W)
	{
		const int N = (int)M.size();
		for (int Hh : Used)
		{
			Span[Hh] = FSpan();
		}
		Used.clear();
		CellOf.resize(N);
		Sorted.resize(N);
		SX.resize(N);
		SY.resize(N);
		SZ.resize(N);
		Box.resize(N * 6);
		Seen.assign(N, 0u);
		Query = 0;
		// count each bucket's birds (in E for now), then give the buckets their runs, then fill them in bird order, so
		// the birds of a bucket keep their order and the search meets them as before
		for (int I = 0; I < N; I++)
		{
			const V3& P = W.Birds[M[I].Id].Pos;
			const uint32_t Hh = BirdMurmurHash((int)std::floor(P.X / BirdMurmurCell), (int)std::floor(P.Y / BirdMurmurCell), (int)std::floor(P.Z / BirdMurmurCell));
			CellOf[I] = (int)Hh;
			if (Span[Hh].E++ == 0)
			{
				Used.push_back((int)Hh);
			}
		}
		int Run = 0;
		for (int Hh : Used)
		{
			const int Count = Span[Hh].E;
			Span[Hh].S = Span[Hh].E = Run;
			Run += Count;
		}
		for (int I = 0; I < N; I++)
		{
			FSpan& Sp = Span[CellOf[I]];
			const int O = Sp.E++;
			const V3& P = W.Birds[M[I].Id].Pos;
			Sorted[O] = I;
			SX[O] = P.X;
			SY[O] = P.Y;
			SZ[O] = P.Z;
			// the first bird into a bucket starts its box, so the boxes never need clearing between steps
			float* Lo = &Box[Sp.S * 6];
			float* Hi = Lo + 3;
			if (O == Sp.S)
			{
				Lo[0] = Hi[0] = P.X;
				Lo[1] = Hi[1] = P.Y;
				Lo[2] = Hi[2] = P.Z;
			}
			else
			{
				Lo[0] = std::min(Lo[0], P.X);
				Lo[1] = std::min(Lo[1], P.Y);
				Lo[2] = std::min(Lo[2], P.Z);
				Hi[0] = std::max(Hi[0], P.X);
				Hi[1] = std::max(Hi[1], P.Y);
				Hi[2] = std::max(Hi[2], P.Z);
			}
		}
	}

	/** The k nearest flock mates of bird i, in all directions; whether each is in front of the blind angle is recorded. */
	int FMurmuration::Knn(const FWorld& W, int I, int Kn, float CosBlind, int* NIdx, float* ND2, unsigned char* NVis) const
	{
		const FBird& B = W.Birds[M[I].Id];
		const float X = B.Pos.X, Y = B.Pos.Y, Z = B.Pos.Z;
		const float Sp = B.Vel.Len() + 1e-6f;
		const float Fx = B.Vel.X / Sp, Fy = B.Vel.Y / Sp, Fz = B.Vel.Z / Sp;
		const int Cx = (int)std::floor(X / BirdMurmurCell), Cy = (int)std::floor(Y / BirdMurmurCell), Cz = (int)std::floor(Z / BirdMurmurCell);
		const float Edge = std::min({ X - Cx * BirdMurmurCell, (Cx + 1) * BirdMurmurCell - X, Y - Cy * BirdMurmurCell, (Cy + 1) * BirdMurmurCell - Y, Z - Cz * BirdMurmurCell, (Cz + 1) * BirdMurmurCell - Z });
		const int MaxR = std::min(MaxShell, (int)std::ceil(BirdMurmurMaxRange / BirdMurmurCell));
		const FShells& Sh = Shells();
		const uint32_t CHX = (uint32_t)Cx * BirdMurmurHX, CHY = (uint32_t)Cy * BirdMurmurHY, CHZ = (uint32_t)Cz * BirdMurmurHZ;
		const float Range2 = BirdMurmurMaxRange * BirdMurmurMaxRange;
		const uint32_t Q = ++Query;
		// the list keeps the sorted slots of its birds; who they are and whether each is in front of the blind angle (a
		// square root and a division) is worked out once at the end for those that stayed in, not for every bird that
		// was listed on the way and pushed out again by nearer ones
		int NSlot[64];
		Kn = std::min(Kn, 64);
		int Run[MaxRing];
		int N = 0;
		for (int R = 0; R <= MaxR; R++)
		{
			// First the ring's buckets that have birds and that this search has not read yet, in the order its cells come,
			// without a branch per cell (half the cells are empty, at random, and the CPU guessed each one wrong half the
			// time); then those buckets, in that order. Nothing below changes what goes in the run, so the buckets are
			// read just as they were cell by cell.
			// A bucket this search has read already (another cell hashed into it) is passed over: each of its birds then
			// is either listed, or was turned away for being out of range or no nearer than the k-th, and that k-th
			// distance only shrinks, or was listed and pushed out by nearer ones, which again leaves the k-th no farther
			// than it. So no bird could be listed twice, and no duplicate check is needed.
			int NRun = 0;
			{
				const FShellCell* const CEnd = Sh.Cells.data() + Sh.Begin[R + 1];
				for (const FShellCell* Ce = Sh.Cells.data() + Sh.Begin[R]; Ce != CEnd; Ce++)
				{
					const uint32_t Hh = ((CHX + Ce->X) ^ (CHY + Ce->Y) ^ (CHZ + Ce->Z)) & HMask;
					const int S0 = Span[Hh].S;
					const int bNew = (int)(S0 != Span[Hh].E) & (int)(Seen[S0] != Q);    // (an empty bucket has S0 = 0, a real slot)
					Run[NRun] = (int)Hh;
					NRun += bNew;
					Seen[S0] = bNew ? Q : Seen[S0];
				}
			}
			for (int RI = 0; RI < NRun; RI++)
			{
				const int S0 = Span[Run[RI]].S, S1 = Span[Run[RI]].E;
				// Skip the bucket when even the nearest corner of its birds' box is out of range or no nearer than the
				// k-th neighbour found so far. Float subtraction, squaring and adding are monotonic, so every bird
				// in the box has a distance at least this large and would be turned away below anyway: the list
				// (and its order, ties included) comes out exactly as without the skip. The box is of the birds
				// themselves, not of the cell, so birds of other cells hashed into this bucket are covered too.
				{
					const float* Lo = &Box[S0 * 6];
					const float* Hi = Lo + 3;
					// (the gap past the low side, or the negative gap past the high side; at most one is not zero)
					const float GX = std::max(Lo[0] - X, 0.f) + std::min(Hi[0] - X, 0.f);
					const float GY = std::max(Lo[1] - Y, 0.f) + std::min(Hi[1] - Y, 0.f);
					const float GZ = std::max(Lo[2] - Z, 0.f) + std::min(Hi[2] - Z, 0.f);
					const float G2 = GX * GX + GY * GY + GZ * GZ;
					if (G2 > Range2 || (N == Kn && G2 >= ND2[Kn - 1]))
					{
						continue;
					}
				}
				for (int S = S0; S < S1; S++)
				{
					const float DDX = SX[S] - X, DDY = SY[S] - Y, DDZ = SZ[S] - Z;
					const float D2 = DDX * DDX + DDY * DDY + DDZ * DDZ;
					if (D2 > Range2 || D2 < 1e-8f || (N == Kn && D2 >= ND2[Kn - 1]))
					{
						continue;
					}
					int Pq = N < Kn ? N++ : Kn - 1;
					while (Pq > 0 && ND2[Pq - 1] > D2)
					{
						ND2[Pq] = ND2[Pq - 1];
						NSlot[Pq] = NSlot[Pq - 1];
						Pq--;
					}
					ND2[Pq] = D2;
					NSlot[Pq] = S;
				}
			}
			const float Reach = R * BirdMurmurCell + Edge;
			if (N == Kn && ND2[Kn - 1] <= Reach * Reach)
			{
				break;
			}
		}
		for (int Q2 = 0; Q2 < N; Q2++)
		{
			const int S = NSlot[Q2];
			const float DDX = SX[S] - X, DDY = SY[S] - Y, DDZ = SZ[S] - Z;
			NIdx[Q2] = Sorted[S];
			NVis[Q2] = (DDX * Fx + DDY * Fy + DDZ * Fz) / std::sqrt(ND2[Q2]) >= CosBlind ? 1 : 0;
		}
		return N;
	}

	/** One bird's social steering. Out: ax ay az, copy an escape (1/0), its direction xyz, follow the descent (1/0). */
	void FMurmuration::Solve(const FWorld& W, int I, float Rdt, float Hm, float* Out) const
	{
		const float CosBlind = -std::cos(BlindAngle * 0.5f * BirdMurmurPi / 180.f);
		const float Ws = Separation / BirdMurmurMass, Wa = Alignment / BirdMurmurMass, Wc = Cohesion / BirdMurmurMass;
		const float Sig2 = BirdMurmurSigma * BirdMurmurSigma;
		int NIdx[BirdMurmurKWide];
		float ND2[BirdMurmurKWide];
		unsigned char NVis[BirdMurmurKWide];
		for (int Q = 0; Q < 8; Q++)
		{
			Out[Q] = 0.f;
		}
		const FM& F = M[I];
		const FBird& B = W.Birds[F.Id];
		const float Sp = B.Vel.Len() + 1e-3f;
		const V3 Fw = B.Vel * (1.f / Sp);
		const int NCount = Knn(W, I, BirdMurmurKWide, CosBlind, NIdx, ND2, NVis);
		// the descent comes in waves: a bird follows descending neighbours (DownShare of those it flies with); late on,
		// everybody goes
		const auto Descent = [&](float DownShare)
		{
			if (Hm > DescendMinutes)
			{
				const float Late = BirdMurmurSmooth(DescendMinutes, SpeciesTable()[SpeciesIdx].RoostMinutes - 6.f, Hm);
				const bool bNear = (B.Pos - RoostC).Len2D() < RoamR + 60.f;
				if (bNear && HashRnd((uint32_t)F.Id + 7919u, Tick) < Rdt * (0.004f + 0.05f * Late + 2.f * DownShare))
				{
					Out[7] = 1.f;
				}
			}
		};
		if (NCount == 0)
		{
			// lost: back to the flock
			const V3 To = (C - B.Pos).Norm() * 3.f;
			Out[0] = To.X;
			Out[1] = To.Y;
			Out[2] = To.Z;
			// (and down to the reed like the rest when the time comes: the last bird in the air has nobody in reach, and
			// without this it flew round the roost alone all night)
			Descent(0.f);
			return;
		}
		V3 Sep, Hd, U, Co, All;
		float Vs = 0.f;
		int EscJ = -1, NSep = 0, NSoc = 0, NVisAll = 0, Down = 0;
		for (int Q = 0; Q < NCount; Q++)
		{
			const int J = NIdx[Q];
			const FBird& O = W.Birds[M[J].Id];
			const float D = std::sqrt(ND2[Q]);
			const V3 Dir = (O.Pos - B.Pos) * (1.f / D);
			if (Q < BirdMurmurK)
			{
				const float E = D <= HardRadius ? 1.f : std::exp(-(D - HardRadius) * (D - HardRadius) / Sig2);
				Sep -= Dir * E;
				All += Dir * D;
				NSep++;
			}
			if (!NVis[Q])
			{
				continue;
			}
			U += Dir;
			NVisAll++;
			if (NSoc >= BirdMurmurK)
			{
				continue;
			}
			NSoc++;
			const float Sj = O.Vel.Len() + 1e-6f;
			Hd += O.Vel * (1.f / Sj);
			Vs += Sj;
			if (D > HardRadius)
			{
				Co += Dir * D;
			}
			if (M[J].bEscape && M[J].EscT > 0.05f)
			{
				EscJ = J;
			}
			Down += M[J].bDown;
		}
		V3 A = Sep * (Ws / std::max(NSep, 1));
		const float Inv = 1.f / std::max(NSoc, 1);
		const float HL = Hd.Len();
		if (HL > 1e-6f)
		{
			A += (Hd * (1.f / HL) - Fw) * Wa;
		}
		// speed-ups and slow-downs pass through the flock as density waves
		if (NSoc > 0)
		{
			A += Fw * ((Vs * Inv - Sp) * SpeedAlign);
		}
		// centrality: ~0 deep inside the flock, ~1 at its rim: rim birds pull in hard
		const float Xc = NVisAll ? U.Len() / NVisAll : 0.f;
		A += NSoc > 0 ? Co * (Inv * Wc * Xc) : All * (Wc / std::max(NSep, 1));
		Out[0] = A.X;
		Out[1] = A.Y;
		Out[2] = A.Z;
		// escape rolls spread from neighbour to neighbour (Hemelrijk et al. 2015)
		if (EscJ >= 0 && !F.bEscape && HashRnd((uint32_t)F.Id, Tick) < EscapeContagion * Rdt)
		{
			Out[3] = 1.f;
			Out[4] = M[EscJ].Esc.X;
			Out[5] = M[EscJ].Esc.Y;
			Out[6] = M[EscJ].Esc.Z;
		}
		Descent(Down * Inv);
	}

	void FMurmuration::GoDown(FWorld& W, FM& F)
	{
		FBird& B = W.Birds[F.Id];
		F.bDown = true;
		F.Site = PickRoostSite(W, B.Rng);
		if (F.Site < 0)
		{
			return;
		}
		F.Perch = W.SpotOn(W.Sites[F.Site], B.Rng);
		F.Perch.Z += 0.6f + W.Rand(B.Rng) * 1.1f;       // on the reed stems
	}

	void FMurmuration::Sub(FWorld& W, float Hh, float Hm)
	{
		const FSpecies& Sp = SpeciesTable()[SpeciesIdx];
		Tick++;
		const int N = (int)M.size();
		// centroid and heading of the flying flock
		V3 Sum, SumV;
		int Fly = 0;
		for (const FM& F : M)
		{
			if (!F.bDown)
			{
				Sum += W.Birds[F.Id].Pos;
				SumV += W.Birds[F.Id].Vel;
				Fly++;
			}
		}
		if (Fly)
		{
			C = Sum * (1.f / Fly);
			Vm = SumV * (1.f / Fly);
		}
		GoalT -= Hh;
		if (GoalT <= 0.f || (Goal - C).Len2D() < 25.f)
		{
			NewGoal(W, Hm);
		}
		// the falcon(s) attacking now
		struct FHawk { V3 P, V; };
		FHawk Hawks[4];
		int NH = 0;
		for (const FWorld::FPredator& P : W.Predators)
		{
			const FBird& Hk = W.Birds[P.Bird];
			if (Hk.Act == EAct::Chase && NH < 4 && (Hk.Pos - C).Len() < 200.f)
			{
				Hawks[NH++] = { Hk.Pos, Hk.Vel };
			}
		}
		// spontaneous turns: a few birds on the rim swing off and their neighbours follow (every few seconds)
		ImpulseT -= Hh;
		if (ImpulseT <= 0.f && Fly > 30)
		{
			ImpulseT = 3.f + Rnd() * 5.f;
			int Seed = (int)(Rnd() * N) % N;
			for (int T = 0; T < 8 && M[Seed].bDown; T++)
			{
				Seed = (int)(Rnd() * N) % N;
			}
			const V3 V = W.Birds[M[Seed].Id].Vel;
			const float Ang = (Rnd() < 0.5f ? -1.f : 1.f) * (0.6f + Rnd() * 0.6f);
			const float Ca = std::cos(Ang), Sa = std::sin(Ang);
			V3 Dir(V.X * Ca - V.Y * Sa, V.X * Sa + V.Y * Ca, (Rnd() - 0.5f) * 3.f);
			Impulses.push_back({ M[Seed].Id, Dir.Norm(), 1.6f, 6.f + 0.02f * std::sqrt((float)Fly) * 20.f });
		}
		for (size_t Q = 0; Q < Impulses.size();)
		{
			Impulses[Q].T -= Hh;
			if (Impulses[Q].T <= 0.f || W.Birds[Impulses[Q].Seed].Act != EAct::Murmur)
			{
				Impulses[Q] = Impulses.back();
				Impulses.pop_back();
			}
			else
			{
				Q++;
			}
		}

		// social forces: each bird re-reads its neighbours every other step (reaction time 0.08 s), staggered
		BuildGrid(W);
		const float Rdt = Hh * 2.f;
		float Out[8];
		for (int I = (int)(Tick & 1); I < N; I += 2)
		{
			FM& F = M[I];
			// a bird gliding down to the reed steers for its perch alone and never reads its social force again, and
			// Solve changes nothing, so the (dearest) neighbour search is not run for it at all
			if (F.bDown)
			{
				continue;
			}
			Solve(W, I, Rdt, Hm, Out);
			F.Sf = V3(Out[0], Out[1], Out[2]);
			if (Out[3] > 0.f && F.Refractory <= 0.f && F.EscDelay <= 0.f)
			{
				F.EscDelay = 0.01f + Rnd() * 0.05f;
				F.NextEsc = V3(Out[4], Out[5], Out[6]);
			}
			if (Out[7] > 0.f)
			{
				GoDown(W, F);
			}
		}

		const float MaxOff = W.Opt.MurmurOffshore;
		const float LeadA = LeaderWeight / BirdMurmurMass, FollowA = LeadA * FollowShare, ImpA = 2.f * LeaderWeight / BirdMurmurMass;
		const float Pull = 10.f + 0.3f * std::sqrt((float)std::max(Fly, 1));
		const float Wing = Sp.Wingbeat > 0.f ? Sp.Wingbeat : 12.f;
		for (int I = N - 1; I >= 0; I--)
		{
			FM& F = M[I];
			FBird& B = W.Birds[F.Id];
			AdvancePhase(B.Phase, Hh * Wing);
			if (F.bDown)
			{
				// glide down into the reed, slowing, and hand the bird back to the bird life on the last metres
				const V3 To = F.Perch - B.Pos;
				const float DL = To.Len();
				if (DL < 3.f || F.Site < 0)
				{
					B.Site = F.Site;
					B.Spot = F.Perch;
					B.FlyFrom = B.Pos;
					B.Target = -1;
					W.SetAct(B, EAct::Land, 0.f);
					Landed++;
					Remove(I);
					continue;
				}
				const float Want = std::min(BirdMurmurV0, 2.f + DL * 0.35f);
				V3 Dv = To * (Want / DL) - B.Vel;
				const float Acc_ = 12.f * Hh;
				if (Dv.Len() > Acc_)
				{
					Dv = Dv * (Acc_ / Dv.Len());
				}
				B.Vel += Dv;
				B.Pos += B.Vel * Hh;
				// roofs and crowns are firm too while it is still more than a cell off its reed (it went through roofs)
				const float Under = To.Len2D() > 10.f ? W.TopZ(B.Pos.X, B.Pos.Y) : W.GroundZ(B.Pos.X, B.Pos.Y);
				const float Floor = std::max({ W.GroundZ(B.Pos.X, B.Pos.Y), Under, W.SeaZ }) + 0.3f;
				if (DL > 5.f && B.Pos.Z < Floor)
				{
					B.Pos.Z = Floor;
				}
				F.Bank *= 0.9f;
				if (B.Vel.Len2D() > 0.3f)
				{
					B.Yaw = std::atan2(B.Vel.Y, B.Vel.X);
				}
				continue;
			}

			const float Speed = B.Vel.Len() + 1e-3f;
			const V3 Fw = B.Vel * (1.f / Speed);
			V3 A = F.Sf;
			const float Ground = std::max(W.GroundZ(B.Pos.X, B.Pos.Y), W.SeaZ);

			// the roost's circle, and the coast: a turning force (lateral only), harder the farther out and the more it
			// heads away. Over the sea past MaxOff * 0.7 from the shore it turns back to the land whatever it does.
			{
				V3 D = (RoostC - B.Pos).Flat();
				const float Dist = D.Len2D();
				float Gain = Dist > RoamR ? (Dist - RoamR) / 25.f : 0.f;
				const V3 Ahead = B.Pos + B.Vel * 4.f;
				const float Off = std::max(W.Offshore(B.Pos.X, B.Pos.Y), W.Offshore(Ahead.X, Ahead.Y));
				if (Off > MaxOff * 0.45f)
				{
					Gain += 2.f + 14.f * (Off - MaxOff * 0.45f) / (MaxOff * 0.55f);
				}
				if (Gain > 0.f && Dist > 1.f)
				{
					D = D * (1.f / Dist);
					const float Away = -(D.X * Fw.X + D.Y * Fw.Y);
					const float S = (0.02f / BirdMurmurMass) * 2.f * Gain * (0.5f + 0.5f * Away);
					V3 L = D - Fw * D.Dot(Fw);
					if (L.Len() < 0.2f)
					{
						L = V3(-Fw.Y, Fw.X, 0.f);       // straight away: turn to one side
					}
					A += L.Norm() * S;
				}
			}
			// where the flock is going: the informed few steer for the goal, everyone else feels it a little
			float AltWant = Goal.Z;
			if (F.Rank < InformedFraction)
			{
				const V3 G = Goal - B.Pos;
				const float GH = G.Len2D() + 1e-3f;
				const float Gy = Clamp(G.Z / std::max(GH, 20.f), -0.25f, 0.25f);
				V3 Want(G.X / GH, G.Y / GH, Gy);
				Want = Want.Norm();
				A += (Want - Fw) * LeadA;
			}
			else
			{
				const V3 G = (Goal - C).Flat().Norm();
				const float HL = Fw.Len2D() + 1e-6f;
				A += V3(G.X - Fw.X / HL, G.Y - Fw.Y / HL, 0.f) * FollowA;
			}
			// stay with the flock: pulled back toward its centre from beyond its radius (never a brake)
			{
				V3 Cd = C - B.Pos;
				Cd.Z *= 0.5f;
				const float CD = Cd.Len();
				const float Over = CD / Pull - 0.6f;
				if (Over > 0.f)
				{
					V3 Q = Cd * (1.f * std::min(Over, 4.f) / CD);
					const float Along = Q.Dot(Fw);
					if (Along < 0.f)
					{
						Q -= Fw * Along;
					}
					A += Q;
				}
			}
			for (const FImpulse& Im : Impulses)
			{
				if ((B.Pos - W.Birds[Im.Seed].Pos).Len() < Im.R)
				{
					A += (Im.Dir - Fw) * ImpA;
				}
			}
			// height: the flock's band with the bird's own offset, firmly over roofs and crowns
			const float Alt = std::max(AltWant + F.AltN * 4.f, Ground + 6.f);
			A.Z += Clamp((0.01f / BirdMurmurMass) * (Alt - B.Pos.Z), -2.f, 2.f) - 0.3f * B.Vel.Z;
			float Urgency = 0.f;
			const float Top = W.TopZ(B.Pos.X, B.Pos.Y) + 8.f;
			if (B.Pos.Z < Top)
			{
				A.Z += std::min(8.f, (Top - B.Pos.Z) * 0.8f) + std::max(0.f, -B.Vel.Z) * 1.5f;
				Urgency = Clamp((Top - B.Pos.Z) / 8.f, 0.f, 1.f);
			}
			A += V3(Rnd() - 0.5f, Rnd() - 0.5f, (Rnd() - 0.5f) * 0.5f) * (1.15f * BirdMurmurNoise / BirdMurmurMass);

			// the falcon: roll away from its path, sideways and down
			if (!F.bEscape && F.Refractory <= 0.f)
			{
				for (int Q = 0; Q < NH; Q++)
				{
					const V3 D = B.Pos - Hawks[Q].P;
					const float Dd = D.Len();
					const bool bComing = D.Dot(Hawks[Q].V) > 0.f;
					if (Dd < 9.f || (Dd < 26.f && bComing))
					{
						const float PL = Hawks[Q].V.Len() + 1e-6f;
						const V3 Pv = Hawks[Q].V * (1.f / PL);
						V3 O = D - Pv * D.Dot(Pv);
						O = O.Norm();
						F.bNextEscape = true;
						F.NextEsc = V3(O.X, O.Y, O.Z - 0.3f);
						break;
					}
				}
			}
			if (F.bEscape)
			{
				A += F.Esc * (14.f * std::min(1.f, F.EscT * 3.f));
			}
			// the surface ahead: pull up harder the closer it is
			{
				const V3 Q = B.Pos + B.Vel;
				const float Clr = std::min(Q.Z - std::max(W.GroundZ(Q.X, Q.Y), W.SeaZ), B.Pos.Z - Ground) - 2.f;
				const float Hd = 1.5f + std::max(0.f, -B.Vel.Z) * 0.7f;
				if (Clr < Hd)
				{
					Urgency = std::max(Urgency, Clamp(1.f - Clr / Hd, 0.f, 1.5f));
					const float U1 = std::min(1.f, Urgency);
					A.Z += U1 * U1 * 25.f + U1 * std::max(0.f, -B.Vel.Z) * 5.f;
				}
			}

			// --- flight: lift from banked wings, thrust and drag toward its own speed ---
			const float Fpar = A.Dot(Fw);
			const V3 Perp = A - Fw * Fpar;
			V3 Lv(Perp.X - Grav * Fw.Z * Fw.X, Perp.Y - Grav * Fw.Z * Fw.Y, Perp.Z + Grav - Grav * Fw.Z * Fw.Z);
			float RX = Fw.Y, RY = -Fw.X;                  // side axis (horizontal)
			float RL = std::sqrt(RX * RX + RY * RY);
			if (RL < 1e-4f)
			{
				RX = 1.f;
				RY = 0.f;
				RL = 1.f;
			}
			RX /= RL;
			RY /= RL;
			// up without bank = right x forward
			const V3 U0(RY * Fw.Z, -RX * Fw.Z, RX * Fw.Y - RY * Fw.X);
			const float EscRoll = F.bEscape ? 1.6f : 1.f;
			const float Urg = std::min(1.f, Urgency);
			float Target = std::atan2(-(Lv.X * RX + Lv.Y * RY), std::max(Lv.Dot(U0), 0.25f * Grav));
			const float Lim = BirdMurmurMaxBank * EscRoll * (1.f - 0.75f * Urg);
			Target = Clamp(Target, -Lim, Lim);
			const float RollI = RollRate * Hh * Clamp(1.f + 0.3f * F.RollN, 0.4f, 1.8f) * (1.f + Urg);
			F.Bank += (Target - F.Bank) * std::min(1.f, RollI * EscRoll * 1.5f);
			const float CB = std::cos(F.Bank), SB = std::sin(F.Bank);
			const V3 Yb(-RX * SB + U0.X * CB, -RY * SB + U0.Y * CB, U0.Z * CB);
			const float LNeed = Lv.Dot(Yb);
			const float LMax = Grav * (MaxLift * EscRoll + 2.f * Urg) * (Speed / BirdMurmurV0) * (Speed / BirdMurmurV0);
			float L = Clamp(LNeed, 0.f, LMax);
			// well over the flock's band a bird carries no more lift than its way down asks for. Banked to its limit (the
			// flock passing far below pulls it hard sideways) the lift along its tilted back was more than that, and a bird
			// thrown up over the scarp hung there and crept higher for the rest of the evening, hundreds of metres up.
			if (B.Pos.Z > Alt + 60.f && Yb.Z > 0.1f)
			{
				L = std::min(L, std::max(0.f, Lv.Z) / Yb.Z);
			}
			const float Own = BirdMurmurV0 * Clamp(1.f + 0.07f * F.SpeedN + 0.05f * F.Mood, 0.6f, 1.5f);
			const float Vt = F.bEscape ? std::max(Own, BirdMurmurV0) * 1.3f : Own;
			const float Af = (Vt - Speed) / 1.f + Clamp(Fpar, -4.f, 4.f);
			V3 Nv = B.Vel + (Fw * Af + Yb * L - V3(0.f, 0.f, Grav)) * Hh;
			// no climb steeper than 60 degrees. Pulled straight up (over the scarp behind the reed) at its lowest speed a bird
			// had no gravity across its path and nothing to turn with, the speed floor below gave back what gravity took,
			// and it went on up for good: dozens of starlings kilometres over the flock. Tipped forward, it comes round.
			if (const float NL = Nv.Len(); Nv.Z > 0.866f * NL)
			{
				const float Hl = Nv.Len2D();
				const V3 Dir = Hl > 1e-3f ? V3(Nv.X / Hl, Nv.Y / Hl, 0.f) : V3(std::cos(B.Yaw), std::sin(B.Yaw), 0.f);
				Nv = Dir * (0.5f * NL) + V3(0.f, 0.f, 0.866f * NL);
			}
			const float NS = Nv.Len();
			if (NS < 7.5f || NS > 22.f)
			{
				Nv = Nv * (Clamp(NS, 7.5f, 22.f) / (NS + 1e-6f));
			}
			// the bounds are firm: a bird near the edge of the coastal strip, or far from the roost, turns back to it hard
			const float Off = W.Offshore(B.Pos.X, B.Pos.Y);
			const V3 Home = (RoostC - B.Pos).Flat();
			if ((Off > MaxOff * 0.8f || Home.Len2D() > RoamR * 2.f) && Nv.Flat().Norm().Dot(Home.Norm()) < 0.5f)
			{
				const float Turn = 1.2f * Hh * (Home.X * Nv.Y - Home.Y * Nv.X > 0.f ? -1.f : 1.f);
				const float Cs = std::cos(Turn), Sn = std::sin(Turn);
				Nv = V3(Nv.X * Cs - Nv.Y * Sn, Nv.X * Sn + Nv.Y * Cs, std::max(Nv.Z, 0.f));
			}
			B.Vel = Nv;
			B.Pos += Nv * Hh;
			// a hard floor over roofs and crowns as well as the ground: the push above is soft, and starlings went through roofs
			const float Floor = std::max({ W.GroundZ(B.Pos.X, B.Pos.Y), W.TopZ(B.Pos.X, B.Pos.Y), W.SeaZ }) + 0.3f;
			if (B.Pos.Z < Floor)
			{
				B.Pos.Z = Floor;
				B.Vel.Z = std::max(B.Vel.Z, 0.f);
			}
			if (B.Vel.Len2D() > 0.3f)
			{
				B.Yaw = std::atan2(B.Vel.Y, B.Vel.X);
			}
			MaxOffshore = std::max(MaxOffshore, W.Offshore(B.Pos.X, B.Pos.Y));
			MaxFromRoost = std::max(MaxFromRoost, (B.Pos - RoostC).Len2D());
		}
		// mood drifts (Ornstein-Uhlenbeck), an eighth of the flock a step
		{
			const float Am = std::exp(-8.f * Hh / 8.f), Bm = std::sqrt(1.f - Am * Am);
			for (int I = (int)(Tick & 7); I < (int)M.size(); I += 8)
			{
				M[I].Mood = M[I].Mood * Am + (Rnd() + Rnd() + Rnd() + Rnd() - 2.f) * 1.732f * Bm;
			}
		}
		// escapes: after the pass, all at once (the roll away 0.25 s and back 0.3 s)
		for (FM& F : M)
		{
			if (F.bEscape)
			{
				F.EscT -= Hh;
				if (F.EscT <= 0.f)
				{
					F.bEscape = false;
					F.Refractory = 1.f;
				}
			}
			else if (F.Refractory > 0.f)
			{
				F.Refractory -= Hh;
			}
			if (F.EscDelay > 0.f)
			{
				F.EscDelay -= Hh;
				if (F.EscDelay <= 0.f && !F.bEscape)
				{
					F.bNextEscape = true;
				}
			}
			if (F.bNextEscape && !F.bEscape && !F.bDown)
			{
				F.bEscape = true;
				F.EscT = 0.55f;
				F.Esc = F.NextEsc.Norm();
				Escapes++;
			}
			F.bNextEscape = false;
		}
	}

	std::string FMurmuration::Describe(const FWorld& W) const
	{
		int Down = 0;
		float R = 0.f;
		for (const FM& F : M)
		{
			Down += F.bDown;
			R = std::max(R, (W.Birds[F.Id].Pos - C).Len());
		}
		char Buf[256];
		std::snprintf(Buf, sizeof(Buf), "murmuration: %d birds (%d going down), centre %.0f %.0f %.0f, %.0f m across, %.0f m from the roost, "
			"%.0f m out over the sea (max %.0f), %d escapes, %d landed", (int)M.size(), Down, C.X, C.Y, C.Z, R * 2.f, (C - RoostC).Len2D(),
			W.Offshore(C.X, C.Y), MaxOffshore, Escapes, Landed);
		return Buf;
	}
}

// The cable-car metro's working (CablewaySim.h). Plain C++; tools/transportsim runs it outside the engine.
#include "CablewaySim.h"
#include "../People/MiniJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace LyudTransport
{
	const char* CabinStateName(ECabinState S)
	{
		static const char* Names[] = { "depot", "moving", "dwelling", "idle" };
		return Names[(int)S];
	}

	const char* EventName(EEvent E)
	{
		static const char* Names[] = { "Launch", "Arrive", "Depart", "Board", "Alight", "Done", "Park" };
		return (int)E < (int)EEvent::Num ? Names[(int)E] : "?";
	}

	// the lowest seat nobody aboard sits on (the count aboard put a newcomer on the seat of one who stayed when an
	// earlier rider had got off: two bodies on one cushion)
	static int FreeSeat(const std::vector<FRider>& All, const std::vector<int>& Aboard)
	{
		int Seat = 0;
		for (bool bTaken = true; bTaken; )
		{
			bTaken = false;
			for (const int RI : Aboard)
			{
				if (RI >= 0 && RI < (int)All.size() && All[RI].Seat == Seat)
				{
					bTaken = true;
					Seat++;
					break;
				}
			}
		}
		return Seat;
	}

	int FRider::Station() const
	{
		if (Legs.empty())
		{
			return -1;
		}
		const FLeg& L = Legs[std::min(LegI, (int)Legs.size() - 1)];
		return State == ERiderState::Done ? L.To : L.From;
	}

	// --- line geometry ---------------------------------------------------------------------------------------

	V3 FLine::At(float S, V3* OutDir) const
	{
		if (Loop.size() < 2 || Length <= 0.f)
		{
			if (OutDir)
			{
				*OutDir = V3(1, 0, 0);
			}
			return Loop.empty() ? V3() : Loop[0];
		}
		S = std::fmod(S, Length);
		if (S < 0.f)
		{
			S += Length;
		}
		const auto It = std::upper_bound(LoopS.begin(), LoopS.end(), S);
		int I = std::max(0, (int)(It - LoopS.begin()) - 1);
		I = std::min(I, (int)Loop.size() - 2);
		const float Seg = std::max(1e-4f, LoopS[I + 1] - LoopS[I]);
		const float T = std::min(1.f, std::max(0.f, (S - LoopS[I]) / Seg));
		// a smooth curve through the rope's points (cubic Hermite in S, the tangents from the neighbours): a cabin
		// passing a point of the rope keeps its velocity instead of kinking it (a jolt at every sample of the sag)
		const int N = (int)Loop.size();
		const bool bClosed = N > 2 && std::fabs(Loop[0].X - Loop[N - 1].X) + std::fabs(Loop[0].Y - Loop[N - 1].Y) + std::fabs(Loop[0].Z - Loop[N - 1].Z) < 0.01f;
		auto Pt = [&](int K, float& Sk) -> V3
		{
			if (K < 0)
			{
				if (!bClosed)
				{
					Sk = LoopS[0] - 1.f;
					return Loop[0] * 2.f - Loop[1];
				}
				Sk = LoopS[N - 1 + K] - Length;
				return Loop[N - 1 + K];
			}
			if (K > N - 1)
			{
				if (!bClosed)
				{
					Sk = LoopS[N - 1] + 1.f;
					return Loop[N - 1] * 2.f - Loop[N - 2];
				}
				Sk = LoopS[K - (N - 1)] + Length;
				return Loop[K - (N - 1)];
			}
			Sk = LoopS[K];
			return Loop[K];
		};
		float S0, S1, S2, S3;
		const V3 P0 = Pt(I - 1, S0), P1 = Pt(I, S1), P2 = Pt(I + 1, S2), P3 = Pt(I + 2, S3);
		const V3 M1 = (P2 - P0) * (1.f / std::max(1e-4f, S2 - S0)), M2 = (P3 - P1) * (1.f / std::max(1e-4f, S3 - S1));
		const float T2 = T * T, T3 = T2 * T;
		const float H00 = 2 * T3 - 3 * T2 + 1, H10 = T3 - 2 * T2 + T, H01 = -2 * T3 + 3 * T2, H11 = T3 - T2;
		if (OutDir)
		{
			const float D00 = 6 * T2 - 6 * T, D10 = 3 * T2 - 4 * T + 1, D01 = -6 * T2 + 6 * T, D11 = 3 * T2 - 2 * T;
			const V3 D = P1 * D00 + M1 * (D10 * Seg) + P2 * D01 + M2 * (D11 * Seg);
			const float L = std::sqrt(D.X * D.X + D.Y * D.Y + D.Z * D.Z);
			*OutDir = L > 1e-5f ? D * (1.f / L) : V3(1, 0, 0);
		}
		return P1 * H00 + M1 * (H10 * Seg) + P2 * H01 + M2 * (H11 * Seg);
	}

	float FLine::Ahead(float From, float To) const
	{
		float D = std::fmod(To - From, Length);
		if (D < 0.f)
		{
			D += Length;
		}
		return D;
	}

	int FLine::StopOf(int Station, int Dir) const
	{
		for (int I = 0; I < (int)Stops.size(); I++)
		{
			if (Stops[I].Station == Station && (Dir < 0 || Stops[I].Dir == Dir || Stops[I].bEnd))
			{
				return I;
			}
		}
		return -1;
	}

	// --- loading ---------------------------------------------------------------------------------------------

	bool FNetwork::Load(const std::string& Text)
	{
		LyudJson::FValue J;
		LyudJson::FParser Parser(Text);
		if (!Parser.Parse(J, LastError))
		{
			return false;
		}
		const LyudJson::FValue& D = J["defaults"];
		P.Speed = D["speed"].F(P.Speed);
		P.SpeedEmpty = D["speed_empty"].F(P.SpeedEmpty);
		P.SpeedStation = D["speed_station"].F(P.SpeedStation);
		P.Dwell = D["dwell"].F(P.Dwell);
		P.IdleReturn = D["idle_return"].F(P.IdleReturn);
		P.Headway = D["headway"].F(P.Headway);
		P.PlatformLen = D["platform_len"].F(P.PlatformLen);
		P.Capacity = D["capacity"].I(P.Capacity);
		const LyudJson::FValue& Fr = J["frame"]["portal_face_y"];
		bHasFrame = Fr.Type == LyudJson::FValue::Number;
		PortalFaceY = Fr.F();

		Stations.clear();
		Lines.clear();
		Cabins.clear();
		Riders.clear();
		FreeRiders.clear();
		Events.clear();
		const LyudJson::FValue& JS = J["stations"];
		for (size_t I = 0; I < JS.Size(); I++)
		{
			const LyudJson::FValue& S = JS[I];
			FStation St;
			St.Id = S["id"].S();
			St.Name = S["name"].S();
			St.Style = S["style"].S("saucer");
			St.X = S["at"][0].F();
			St.Y = S["at"][1].F();
			St.Ground = S["ground"].F();
			St.Deck = S["deck"].F();
			St.Lift = S["lift"].F();
			St.bOnGround = S["on_ground"].Type == LyudJson::FValue::Bool && S["on_ground"].B;
			St.CoreX = S["core"][0].F(St.X);
			St.CoreY = S["core"][1].F(St.Y);
			St.CoreGround = S["core_ground"].F(St.Ground);
			const LyudJson::FValue& Ve = S["vestibule"];
			if (Ve.Type == LyudJson::FValue::Object)
			{
				St.bHasVest = true;
				St.VestX = Ve["at"][0].F(St.X);
				St.VestY = Ve["at"][1].F(St.Y);
				St.VestZ = Ve["z"].F(St.CoreGround);
				St.VestYaw = Ve["yaw"].F();
				St.VestGroundMin = Ve["ground_min"].F(St.VestZ);
			}
			const LyudJson::FValue& Sc = S["schema"];
			if (Sc.Type == LyudJson::FValue::Array && Sc.Size() == 2)
			{
				St.SchemaX = Sc[0].I();
				St.SchemaY = Sc[1].I();
				St.bHasSchema = true;
			}
			Stations.push_back(St);
		}
		const LyudJson::FValue& JL = J["lines"];
		for (size_t I = 0; I < JL.Size(); I++)
		{
			const LyudJson::FValue& L = JL[I];
			FLine Ln;
			Ln.Id = L["id"].S();
			Ln.Name = L["name"].S();
			Ln.Color = L["color"].S("#E8962E");
			Ln.Number = L["number"].I();
			for (size_t K = 0; K < L["stops"].Size(); K++)
			{
				Ln.Stations.push_back(FindStation(L["stops"][K].S()));
			}
			Ln.Depot = FindStation(L["depot"].S());
			const LyudJson::FValue& Lp = L["loop"];
			for (size_t K = 0; K < Lp.Size(); K++)
			{
				Ln.Loop.push_back(V3(Lp[K][0].F(), Lp[K][1].F(), Lp[K][2].F()));
				Ln.LoopS.push_back(Lp[K][3].F());
			}
			Ln.Length = L["loop_length"].F(Ln.LoopS.empty() ? 0.f : Ln.LoopS.back());
			const LyudJson::FValue& Ss = L["stop_s"];
			for (size_t K = 0; K < Ss.Size(); K++)
			{
				FStop Sp;
				Sp.Station = FindStation(Ss[K]["station"].S());
				Sp.Dir = Ss[K]["dir"].I();
				Sp.S = Ss[K]["s"].F();
				Sp.bEnd = Ss[K]["end"].Type == LyudJson::FValue::Bool && Ss[K]["end"].B;
				Ln.Stops.push_back(Sp);
			}
			std::sort(Ln.Stops.begin(), Ln.Stops.end(), [](const FStop& A, const FStop& B) { return A.S < B.S; });
			const LyudJson::FValue& Py = L["pylons"];
			for (size_t K = 0; K < Py.Size(); K++)
			{
				FPylon Pl;
				Pl.X = Py[K]["x"].F();
				Pl.Y = Py[K]["y"].F();
				Pl.Ground = Py[K]["ground"].F();
				Pl.Top = Py[K]["top"].F();
				Pl.Height = Py[K]["height"].F();
				Pl.Yaw = Py[K]["yaw"].F();
				Pl.Turn = Py[K]["turn"].F();
				Pl.bCorner = Py[K]["kind"].S() == "corner";
				Ln.Pylons.push_back(Pl);
			}
			const LyudJson::FValue& Sp2 = L["spans"];
			for (size_t K = 0; K < Sp2.Size(); K++)
			{
				Ln.Spans.push_back({ Sp2[K][0].F(), Sp2[K][1].F() });
			}
			Ln.DepotStop = Ln.StopOf(Ln.Depot, -1);
			for (int K = 0; K < (int)Ln.Stops.size(); K++)
			{
				if (Ln.Stops[K].Station == Ln.Depot && Ln.Stops[K].bEnd)
				{
					Ln.DepotStop = K;
				}
			}
			if (Ln.Stations.size() < 2 || Ln.Loop.size() < 2 || Ln.DepotStop < 0)
			{
				LastError = "line " + Ln.Id + ": needs two stations, a loop and a depot";
				return false;
			}
			Lines.push_back(Ln);
		}
		for (int I = 0; I < (int)Stations.size(); I++)
		{
			FStation& St = Stations[I];
			St.AxisYaw.assign(Lines.size(), 0.f);
			St.Ends.assign(Lines.size(), 0);
			for (int L = 0; L < (int)Lines.size(); L++)
			{
				if (!Lines[L].Stations.empty() && Lines[L].Stations.front() == I)
				{
					St.Ends[L] = 1;
				}
				else if (!Lines[L].Stations.empty() && Lines[L].Stations.back() == I)
				{
					St.Ends[L] = -1;
				}
			}
		}
		for (size_t I = 0; I < JS.Size(); I++)
		{
			const LyudJson::FValue& Lv = JS[I]["levels"];
			for (size_t K = 0; K < Lv.Size(); K++)
			{
				FLevel Le;
				Le.Line = FindLine(Lv[K]["line"].S());
				Le.Z = Lv[K]["z"].F();
				Stations[I].Levels.push_back(Le);
			}
			Stations[I].Geo.assign(Lines.size(), FStationGeo());
			for (const auto& F : JS[I]["geo"].Fields)
			{
				const int L = FindLine(F.first);
				if (L < 0)
				{
					continue;
				}
				const LyudJson::FValue& G = F.second;
				FStationGeo& Ge = Stations[I].Geo[L];
				Ge.bValid = true;
				Ge.CX = G["centre"][0].F(Stations[I].X);
				Ge.CY = G["centre"][1].F(Stations[I].Y);
				Ge.Yaw = G["yaw"].F();
				Ge.Gap = G["gap"].F();
				Ge.Edge = G["edge"].F();
				Ge.Length = G["length"].F();
				Ge.StopX = G["stop_x"].F();
				Ge.Rope = G["rope"].F();
				if (G["wheel"].Type == LyudJson::FValue::Array)
				{
					Ge.bWheel = true;
					Ge.Wheel = V3(G["wheel"][0].F(), G["wheel"][1].F(), G["wheel"][2].F());
				}
				for (size_t K = 0; K < G["sheaves"].Size(); K++)
				{
					const LyudJson::FValue& Sh = G["sheaves"][K];
					FSheave S;
					S.X = Sh["at"][0].F();
					S.Y = Sh["at"][1].F();
					S.Z = Sh["z"].F();
					S.Yaw = Sh["yaw"].F();
					S.Turn = Sh["turn_deg"].F();
					S.Side = Sh["side"].I();
					S.bConverge = Sh["kind"].S() == "converge";
					Ge.Sheaves.push_back(S);
				}
			}
			const LyudJson::FValue& Ax = JS[I]["axes"];
			for (const auto& F : Ax.Fields)
			{
				const int L = FindLine(F.first);
				if (L >= 0)
				{
					Stations[I].AxisYaw[L] = F.second.F();
				}
			}
		}
		const LyudJson::FValue& JC = J["cabins"];
		for (size_t I = 0; I < JC.Size(); I++)
		{
			FCabin C;
			C.Id = JC[I]["id"].S();
			C.Name = JC[I]["name"].S();
			C.Number = JC[I]["number"].I();
			C.Line = FindLine(JC[I]["line"].S());
			if (C.Line < 0)
			{
				LastError = "cabin " + C.Id + ": no line";
				return false;
			}
			Cabins.push_back(C);
		}
		const LyudJson::FValue& B = J["club_board"];
		bHasClubBoard = B.Type == LyudJson::FValue::Object;
		if (bHasClubBoard)
		{
			ClubBoard = V3(B["at"][0].F(), B["at"][1].F(), B["z"].F());
			ClubBoardYaw = B["yaw"].F();
		}
		SpanMotion.clear();
		for (int L = 0; L < (int)Lines.size(); L++)
		{
			for (const auto& Sp : Lines[L].Spans)
			{
				FSpanMotion M;
				M.Line = L;
				M.S0 = Sp.first;
				M.S1 = Sp.second;
				// as StepMotion measured it: the middle of the span, at least a metre long
				V3 Dir;
				Lines[L].At(M.S0 + std::max(1.f, M.S1 - M.S0) * 0.5f, &Dir);
				M.MidDirX = Dir.X;
				M.MidDirY = Dir.Y;
				SpanMotion.push_back(M);
			}
		}
		// each point of a rope's loop: which span it hangs in and its place on it (RopeOffsetAt), found once here: the
		// game asks for every point near the viewer every frame, and RopeOffset searches the spans each time
		RopePoints.assign(Lines.size(), std::vector<FRopePoint>());
		for (int L = 0; L < (int)Lines.size(); L++)
		{
			const FLine& Ln = Lines[L];
			RopePoints[L].resize(Ln.Loop.size());
			for (int I = 0; I < (int)Ln.Loop.size() && I < (int)Ln.LoopS.size(); I++)
			{
				const float S = Ln.LoopS[I];
				for (int K = 0; K < (int)SpanMotion.size(); K++)
				{
					const FSpanMotion& M = SpanMotion[K];
					if (M.Line != L)
					{
						continue;
					}
					// as RopeOffset finds it: the first span of the line S lies in
					const float Len = M.S1 - M.S0;
					const float X = Ln.Ahead(M.S0, S);
					if (Len <= 0.f || X < 0.f || X > Len)
					{
						continue;
					}
					const float U = 3.14159265f * X / Len;
					V3 Dir;
					Ln.At(S, &Dir);
					const float H = std::sqrt(Dir.X * Dir.X + Dir.Y * Dir.Y);
					FRopePoint& Pt = RopePoints[L][I];
					Pt.Span = K;
					Pt.SinU = std::sin(U);
					Pt.Sin2U = std::sin(2.f * U);
					Pt.Nx = H > 1e-4f ? -Dir.Y / H : 0.f;
					Pt.Ny = H > 1e-4f ? Dir.X / H : 0.f;
					break;
				}
			}
		}
		Reset();
		return true;
	}

	void FNetwork::Reset()
	{
		Time = 0.0;
		Riders.clear();
		FreeRiders.clear();
		Events.clear();
		std::vector<int> Slot(Lines.size(), 0);
		std::vector<bool> Kept(Lines.size(), false);
		for (FCabin& C : Cabins)
		{
			const FLine& L = Lines[C.Line];
			C.Targets.clear();
			C.Riders.clear();
			C.Reserved = 0;
			C.Speed = 0.f;
			C.Acc = 0.f;
			C.Door = 0.f;
			C.bToDepot = C.bHold = C.bPlayerAboard = false;
			C.PlayerWait = 0.f;
			C.Odometer = C.EmptyMetres = 0.f;
			if (!Kept[C.Line])
			{
				// one cabin waits at the line's first station (its far end from the depot)
				Kept[C.Line] = true;
				const int K = L.StopOf(L.Stations.front(), -1);
				C.State = ECabinState::Idle;
				C.AtStop = K;
				C.S = L.Stops[K].S;
				C.IdleSince = 0.0;
			}
			else
			{
				C.State = ECabinState::Depot;
				C.AtStop = L.DepotStop;
				C.S = L.Stops[L.DepotStop].S;
				C.DepotSlot = Slot[C.Line]++;
			}
		}
	}

	int FNetwork::FindStation(const std::string& Id) const
	{
		for (int I = 0; I < (int)Stations.size(); I++)
		{
			if (Stations[I].Id == Id)
			{
				return I;
			}
		}
		return -1;
	}

	int FNetwork::FindLine(const std::string& Id) const
	{
		for (int I = 0; I < (int)Lines.size(); I++)
		{
			if (Lines[I].Id == Id)
			{
				return I;
			}
		}
		return -1;
	}

	int FNetwork::FindCabin(const std::string& Id) const
	{
		for (int I = 0; I < (int)Cabins.size(); I++)
		{
			if (Cabins[I].Id == Id)
			{
				return I;
			}
		}
		return -1;
	}

	// --- trips -----------------------------------------------------------------------------------------------

	static bool OnLine(const FLine& L, int St)
	{
		return std::find(L.Stations.begin(), L.Stations.end(), St) != L.Stations.end();
	}

	bool FNetwork::Plan(int From, int To, std::vector<FLeg>& Out) const
	{
		Out.clear();
		if (From < 0 || To < 0 || From == To)
		{
			return false;
		}
		auto Leg = [this](int L, int A, int B)
		{
			FLeg G;
			G.Line = L;
			G.From = A;
			G.To = B;
			const FLine& Ln = Lines[L];
			float Best = 1e30f;
			for (int I = 0; I < (int)Ln.Stops.size(); I++)
			{
				if (Ln.Stops[I].Station != A)
				{
					continue;
				}
				for (int K = 0; K < (int)Ln.Stops.size(); K++)
				{
					if (Ln.Stops[K].Station != B)
					{
						continue;
					}
					const float D = Ln.Ahead(Ln.Stops[I].S, Ln.Stops[K].S);
					if (D < Best)
					{
						Best = D;
						G.BoardStop = I;
						G.AlightStop = K;
					}
				}
			}
			return G;
		};
		// one line
		for (int L = 0; L < (int)Lines.size(); L++)
		{
			if (OnLine(Lines[L], From) && OnLine(Lines[L], To))
			{
				Out.push_back(Leg(L, From, To));
				return true;
			}
		}
		// two lines, changing at a shared station (the nearest change wins)
		float Best = 1e30f;
		std::vector<FLeg> Try;
		for (int A = 0; A < (int)Lines.size(); A++)
		{
			if (!OnLine(Lines[A], From))
			{
				continue;
			}
			for (int B = 0; B < (int)Lines.size(); B++)
			{
				if (B == A || !OnLine(Lines[B], To))
				{
					continue;
				}
				for (int X : Lines[A].Stations)
				{
					if (X == From || X == To || !OnLine(Lines[B], X))
					{
						continue;
					}
					Try = { Leg(A, From, X), Leg(B, X, To) };
					const float D = Lines[A].Ahead(Lines[A].Stops[Try[0].BoardStop].S, Lines[A].Stops[Try[0].AlightStop].S)
						+ Lines[B].Ahead(Lines[B].Stops[Try[1].BoardStop].S, Lines[B].Stops[Try[1].AlightStop].S);
					if (D < Best)
					{
						Best = D;
						Out = Try;
					}
				}
			}
		}
		return !Out.empty();
	}

	int FNetwork::AddRider(const FRider& R)
	{
		while (!FreeRiders.empty())
		{
			const int RI = FreeRiders.back();
			FreeRiders.pop_back();
			if (RI >= 0 && RI < (int)Riders.size() && Riders[RI].bFree)
			{
				Riders[RI] = R;
				Riders[RI].bFree = false;
				return RI;
			}
		}
		Riders.push_back(R);
		return (int)Riders.size() - 1;
	}

	void FNetwork::ReleaseRider(int RI)
	{
		if (bReuseRiders && RI >= 0 && RI < (int)Riders.size() && Riders[RI].State == ERiderState::Done && !Riders[RI].bFree)
		{
			// left as it is (state Done, its legs) till reused: every scan skips a Done trip
			Riders[RI].bFree = true;
			FreeRiders.push_back(RI);
		}
	}

	int FNetwork::FindRider(int Who) const
	{
		for (int I = 0; I < (int)Riders.size(); I++)
		{
			if (Riders[I].Who == Who && (Riders[I].State == ERiderState::Waiting || Riders[I].State == ERiderState::Riding))
			{
				return I;
			}
		}
		return -1;
	}

	void FNetwork::Cancel(int RI)
	{
		if (RI < 0 || RI >= (int)Riders.size())
		{
			return;
		}
		FRider& R = Riders[RI];
		if (R.State == ERiderState::Waiting && R.Cabin >= 0)
		{
			FCabin& C = Cabins[R.Cabin];
			C.Reserved = std::max(0, C.Reserved - 1);
		}
		if (R.State == ERiderState::Riding && R.Cabin >= 0)
		{
			FCabin& C = Cabins[R.Cabin];
			C.Riders.erase(std::remove(C.Riders.begin(), C.Riders.end(), RI), C.Riders.end());
		}
		R.State = ERiderState::Cancelled;
		R.Cabin = -1;
	}

	int FNetwork::Travel(int Who, int From, int To)
	{
		// the player asking from inside a cabin that stands at From (the route map in the cabin): the ride starts there, or
		// the one it was given when they walked in is changed. (It was refused as "already aboard", so a station picked
		// inside a cabin did nothing, and a trip asked for after getting there waited for them to walk in.)
		int Aboard = -1;
		if (Who == PlayerId)
		{
			for (int CI = 0; CI < (int)Cabins.size(); CI++)
			{
				const FCabin& C = Cabins[CI];
				if (C.bPlayerAboard && C.AtStop >= 0 && C.State != ECabinState::Moving && Lines[C.Line].Stops[C.AtStop].Station == From)
				{
					Aboard = CI;
				}
			}
		}
		const int Old = FindRider(Who);
		const bool bRiding = Old >= 0 && Riders[Old].State == ERiderState::Riding;
		if (bRiding && (Aboard < 0 || Riders[Old].Cabin != Aboard))
		{
			return -1;      // already aboard and under way: not from a platform
		}
		FRider R;
		R.Who = Who;
		if (!Plan(From, To, R.Legs))
		{
			if (Old >= 0 && !bRiding)
			{
				Cancel(Old);
			}
			return -1;
		}
		if (bRiding)
		{
			PlayerAlight(Aboard);
		}
		else if (Old >= 0)
		{
			Cancel(Old);
		}
		R.Asked = Time;
		const int RI = AddRider(R);
		StartLeg(Riders[RI]);
		if (Aboard >= 0 && Riders[RI].Legs[0].Line == Cabins[Aboard].Line)
		{
			return PlayerBoard(Aboard, Riders[RI].Legs[0].To);
		}
		Assign(Riders[RI], RI);
		return RI;
	}

	void FNetwork::StartLeg(FRider& R)
	{
		R.State = ERiderState::Waiting;
		R.Cabin = -1;
		R.Seat = -1;
		R.Since = Time;
	}

	float FNetwork::CostTo(const FCabin& C, int Line, int Stop) const
	{
		const FLine& L = Lines[Line];
		const float StopS = L.Stops[Stop].S;
		if (C.State == ECabinState::Depot)
		{
			return L.Ahead(L.Stops[L.DepotStop].S, StopS) / P.SpeedEmpty + 20.f;
		}
		if (C.AtStop == Stop && C.State != ECabinState::Moving)
		{
			return 0.f;
		}
		const float D = L.Ahead(C.S, StopS);
		int Between = 0;
		for (int T : C.Targets)
		{
			if (L.Ahead(C.S, L.Stops[T].S) < D)
			{
				Between++;
			}
		}
		const float V = (C.Riders.empty() && C.Reserved == 0 ? P.SpeedEmpty : P.Speed) * 0.85f;
		return D / V + Between * (P.Dwell + 8.f);
	}

	void FNetwork::Assign(FRider& R, int RI)
	{
		if (R.State != ERiderState::Waiting || R.Cabin >= 0)
		{
			return;
		}
		const FLeg& G = R.Legs[R.LegI];
		int Best = -1;
		float BestCost = 1e30f;
		for (int CI = 0; CI < (int)Cabins.size(); CI++)
		{
			const FCabin& C = Cabins[CI];
			if (C.Line != G.Line || (int)C.Riders.size() + C.Reserved >= P.Capacity)
			{
				continue;
			}
			// a cabin out of the depot costs a launch, so one already out and on its way is preferred a little
			const float Cost = CostTo(C, G.Line, G.BoardStop) + (C.State == ECabinState::Depot ? 10.f : 0.f);
			if (Cost < BestCost)
			{
				BestCost = Cost;
				Best = CI;
			}
		}
		if (Best < 0)
		{
			return;     // all full: tried again next step
		}
		FCabin& C = Cabins[Best];
		R.Cabin = Best;
		C.Reserved++;
		if (std::find(C.Targets.begin(), C.Targets.end(), G.BoardStop) == C.Targets.end())
		{
			C.Targets.push_back(G.BoardStop);
		}
		C.bToDepot = false;
		if (C.State == ECabinState::Depot)
		{
			// leaves the depot in Step, once the rope there is clear
		}
		else if (C.State == ECabinState::Idle)
		{
			// (called to another stop it stays Idle with its target: Step's Idle case shuts the doors, waits out a wind
			// stop and whoever stands in the doorway, for a clear rope, and says Depart; set Moving here it did none of it)
			if (C.AtStop == G.BoardStop)
			{
				ArriveAt(Best, G.BoardStop);
			}
		}
		else if (C.State == ECabinState::Dwelling && C.AtStop == G.BoardStop)
		{
			ArriveAt(Best, G.BoardStop);    // boards now
		}
	}


	int FNetwork::PlayerBoard(int CI, int ToStation)
	{
		if (CI < 0 || CI >= (int)Cabins.size())
		{
			return -1;
		}
		FCabin& C = Cabins[CI];
		const FLine& L = Lines[C.Line];
		if (C.AtStop < 0)
		{
			return -1;
		}
		int RI = FindRider(PlayerId);
		if (RI >= 0 && Riders[RI].State == ERiderState::Riding && Riders[RI].Cabin == CI)
		{
			return RI;
		}
		// their trip from this platform, if it goes on this line from here
		if (RI >= 0 && Riders[RI].State == ERiderState::Waiting && Riders[RI].Legs[Riders[RI].LegI].Line == C.Line
			&& L.Stops[Riders[RI].Legs[Riders[RI].LegI].BoardStop].Station == L.Stops[C.AtStop].Station)
		{
			FRider& R = Riders[RI];
			if (R.Cabin >= 0 && R.Cabin != CI)
			{
				Cabins[R.Cabin].Reserved = std::max(0, Cabins[R.Cabin].Reserved - 1);
			}
			else if (R.Cabin == CI)
			{
				C.Reserved = std::max(0, C.Reserved - 1);
			}
			// boarded where this cabin stands: it may go the other way round, so the stop to get off is found again
			FLeg& G = R.Legs[R.LegI];
			G.BoardStop = C.AtStop;
			float Best = 1e30f;
			for (int K = 0; K < (int)L.Stops.size(); K++)
			{
				if (L.Stops[K].Station == G.To && L.Ahead(L.Stops[C.AtStop].S, L.Stops[K].S) < Best)
				{
					Best = L.Ahead(L.Stops[C.AtStop].S, L.Stops[K].S);
					G.AlightStop = K;
				}
			}
			R.State = ERiderState::Riding;
			R.Cabin = CI;
			R.Seat = FreeSeat(Riders, C.Riders);
			C.Riders.push_back(RI);
			if (std::find(C.Targets.begin(), C.Targets.end(), G.AlightStop) == C.Targets.end())
			{
				C.Targets.push_back(G.AlightStop);
			}
			Emit(EEvent::Board, CI, C.AtStop, RI);
			return RI;
		}
		if (RI >= 0)
		{
			Cancel(RI);
		}
		const int From = L.Stops[C.AtStop].Station;
		if (ToStation < 0 || !OnLine(L, ToStation) || ToStation == From)
		{
			// the next station along the loop
			float Best = 1e30f;
			for (const FStop& Sp : L.Stops)
			{
				const float D = L.Ahead(L.Stops[C.AtStop].S, Sp.S);
				if (Sp.Station != From && D > 0.f && D < Best)
				{
					Best = D;
					ToStation = Sp.Station;
				}
			}
		}
		FRider R;
		R.Who = PlayerId;
		FLeg G;
		G.Line = C.Line;
		G.From = From;
		G.To = ToStation;
		G.BoardStop = C.AtStop;
		float Best = 1e30f;
		for (int K = 0; K < (int)L.Stops.size(); K++)
		{
			if (L.Stops[K].Station == ToStation && L.Ahead(L.Stops[C.AtStop].S, L.Stops[K].S) < Best)
			{
				Best = L.Ahead(L.Stops[C.AtStop].S, L.Stops[K].S);
				G.AlightStop = K;
			}
		}
		R.Legs.push_back(G);
		R.State = ERiderState::Riding;
		R.Cabin = CI;
		R.Asked = R.Since = Time;
		R.Seat = FreeSeat(Riders, C.Riders);
		RI = AddRider(R);
		C.Riders.push_back(RI);
		if (std::find(C.Targets.begin(), C.Targets.end(), G.AlightStop) == C.Targets.end())
		{
			C.Targets.push_back(G.AlightStop);
		}
		if (C.State == ECabinState::Idle)
		{
			C.State = ECabinState::Dwelling;
			C.DwellUntil = Time + 5.0;
		}
		Emit(EEvent::Board, CI, C.AtStop, RI);
		return RI;
	}

	void FNetwork::PlayerAlight(int CI)
	{
		const int RI = FindRider(PlayerId);
		if (RI < 0 || Riders[RI].Cabin != CI || Riders[RI].State != ERiderState::Riding)
		{
			return;
		}
		FCabin& C = Cabins[CI];
		C.Riders.erase(std::remove(C.Riders.begin(), C.Riders.end(), RI), C.Riders.end());
		Riders[RI].State = ERiderState::Done;
		Riders[RI].Cabin = -1;
		Emit(EEvent::Alight, CI, C.AtStop, RI);
		// the stops nobody needs any more go (the player's own one, if they got out early)
		std::vector<int> Keep;
		for (int T : C.Targets)
		{
			bool bNeeded = false;
			for (int R2 : C.Riders)
			{
				bNeeded |= Riders[R2].Legs[Riders[R2].LegI].AlightStop == T;
			}
			for (const FRider& R2 : Riders)
			{
				bNeeded |= R2.State == ERiderState::Waiting && R2.Cabin == CI && R2.Legs[R2.LegI].BoardStop == T;
			}
			if (bNeeded)
			{
				Keep.push_back(T);
			}
		}
		C.Targets = Keep;
	}

	// --- running ---------------------------------------------------------------------------------------------

	int FNetwork::NextTarget(const FCabin& C) const
	{
		const FLine& L = Lines[C.Line];
		int Best = -1;
		float BestD = 1e30f;
		for (int T : C.Targets)
		{
			const float D = (C.AtStop == T) ? 0.f : L.Ahead(C.S, L.Stops[T].S);
			if (D < BestD)
			{
				BestD = D;
				Best = T;
			}
		}
		if (Best < 0 && C.bToDepot)
		{
			Best = L.DepotStop;
		}
		return Best;
	}

	void FNetwork::ArriveAt(int CI, int Stop)
	{
		FCabin& C = Cabins[CI];
		const FLine& L = Lines[C.Line];
		C.S = L.Stops[Stop].S;
		C.Speed = 0.f;
		C.Acc = 0.f;
		C.AtStop = Stop;
		if (C.bToDepot && Stop == L.DepotStop && C.Targets.empty() && C.Riders.empty() && C.Reserved == 0 && !C.bPlayerAboard)
		{
			C.State = ECabinState::Depot;
			C.bToDepot = false;
			// the lowest free slot (the highest taken plus one only climbed: with the first slots empty and a far one
			// held, cabins were parked past the depot's end wall, which has a slot per cabin of the line)
			int Slot = 0;
			for (bool bTaken = true; bTaken;)
			{
				bTaken = false;
				for (const FCabin& O : Cabins)
				{
					if (&O != &C && O.Line == C.Line && O.State == ECabinState::Depot && O.DepotSlot == Slot)
					{
						bTaken = true;
						++Slot;
						break;
					}
				}
			}
			C.DepotSlot = Slot;
			Emit(EEvent::Park, CI, Stop, -1);
			return;
		}
		const bool bNew = C.State != ECabinState::Dwelling;
		C.State = ECabinState::Dwelling;
		if (bNew)
		{
			C.PlayerWait = 0.f;
			C.DwellUntil = Time + P.Dwell;
			Emit(EEvent::Arrive, CI, Stop, -1);
		}
		// out first
		for (int K = (int)C.Riders.size() - 1; K >= 0; K--)
		{
			const int RI = C.Riders[K];
			FRider& R = Riders[RI];
			if (R.Legs[R.LegI].AlightStop != Stop)
			{
				continue;
			}
			C.Riders.erase(C.Riders.begin() + K);
			R.Cabin = -1;
			Emit(EEvent::Alight, CI, Stop, RI);
			if (R.LegI + 1 < (int)R.Legs.size())
			{
				R.LegI++;
				StartLeg(R);
				Assign(R, RI);
			}
			else
			{
				R.State = ERiderState::Done;
				Emit(EEvent::Done, CI, Stop, RI);
			}
		}
		// then in: whoever waits here for this line (the player gets in by walking in: PlayerBoard)
		for (int RI = 0; RI < (int)Riders.size(); RI++)
		{
			FRider& R = Riders[RI];
			if (R.State != ERiderState::Waiting || R.Who == PlayerId)
			{
				continue;
			}
			const FLeg& G = R.Legs[R.LegI];
			if (G.Line != C.Line || G.BoardStop != Stop)
			{
				continue;
			}
			if (R.Cabin != CI)
			{
				if ((int)C.Riders.size() + C.Reserved >= P.Capacity)
				{
					continue;
				}
				if (R.Cabin >= 0)
				{
					Cabins[R.Cabin].Reserved = std::max(0, Cabins[R.Cabin].Reserved - 1);
				}
			}
			else
			{
				C.Reserved = std::max(0, C.Reserved - 1);
			}
			R.State = ERiderState::Riding;
			R.Cabin = CI;
			R.Seat = FreeSeat(Riders, C.Riders);
			C.Riders.push_back(RI);
			if (std::find(C.Targets.begin(), C.Targets.end(), G.AlightStop) == C.Targets.end())
			{
				C.Targets.push_back(G.AlightStop);
			}
			Emit(EEvent::Board, CI, Stop, RI);
			C.DwellUntil = std::max(C.DwellUntil, Time + 4.0);
		}
		// the stop is served (a player still due here keeps it until they get in or the cabin goes)
		bool bPlayerDue = false;
		for (const FRider& R : Riders)
		{
			if (R.Who == PlayerId && R.State == ERiderState::Waiting && R.Cabin == CI && R.Legs[R.LegI].BoardStop == Stop)
			{
				bPlayerDue = true;
			}
		}
		if (!bPlayerDue)
		{
			C.Targets.erase(std::remove(C.Targets.begin(), C.Targets.end(), Stop), C.Targets.end());
		}
	}

	void FNetwork::Leave(FCabin& C, int CI)
	{
		const int Stop = C.AtStop;
		C.bShutReq = false;
		C.Targets.erase(std::remove(C.Targets.begin(), C.Targets.end(), Stop), C.Targets.end());
		// a player who was to get in here and did not: their cabin is gone, another is found
		for (int RI = 0; RI < (int)Riders.size(); RI++)
		{
			FRider& R = Riders[RI];
			if (R.State == ERiderState::Waiting && R.Cabin == CI && R.Legs[R.LegI].BoardStop == Stop)
			{
				R.Cabin = -1;
				C.Reserved = std::max(0, C.Reserved - 1);
			}
		}
		Emit(EEvent::Depart, CI, Stop, -1);
		C.AtStop = -1;
		C.State = ECabinState::Moving;
		C.Speed = 0.f;
		C.Acc = 0.f;
	}

	bool FNetwork::Clear(int CI, float S) const
	{
		const FCabin& C = Cabins[CI];
		const FLine& L = Lines[C.Line];
		for (int O = 0; O < (int)Cabins.size(); O++)
		{
			const FCabin& Oc = Cabins[O];
			if (O != CI && Oc.Line == C.Line && Oc.State != ECabinState::Depot && Oc.State != ECabinState::Idle
				&& (L.Ahead(S, Oc.S) < P.Headway || L.Ahead(Oc.S, S) < P.Headway))
			{
				return false;
			}
		}
		return true;
	}

	int FNetwork::CabinsBetweenStations() const
	{
		int N = 0;
		for (const FCabin& C : Cabins)
		{
			N += C.State == ECabinState::Moving ? 1 : 0;
		}
		return N;
	}

	void FNetwork::Dispatch()
	{
		for (int RI = 0; RI < (int)Riders.size(); RI++)
		{
			FRider& R = Riders[RI];
			if (R.State == ERiderState::Waiting && R.Cabin < 0)
			{
				Assign(R, RI);
			}
		}
	}

	void FNetwork::Step(float Dt)
	{
		const int N = std::max(1, (int)std::ceil(Dt / 0.1f));
		const float H = Dt / N;
		for (int Sub = 0; Sub < N; Sub++)
		{
			Time += H;
			Dispatch();
			if (bWindHold != bWindHoldApplied)
			{
				bWindHoldApplied = bWindHold;
				if (bWindHold)
				{
					// the wind stop: every cabin on the rope stops at the next station it can still stop at
					for (FCabin& C : Cabins)
					{
						if (C.State != ECabinState::Moving)
						{
							continue;
						}
						const FLine& L = Lines[C.Line];
						const float Brake = C.Speed * C.Speed / (2.f * 0.6f * P.Accel) + 1.f;
						float Best = 1e30f;
						int K0 = -1;
						for (int K = 0; K < (int)L.Stops.size(); K++)
						{
							const float D = L.Ahead(C.S, L.Stops[K].S);
							if (D >= Brake && D < Best)
							{
								Best = D;
								K0 = K;
							}
						}
						if (K0 >= 0 && std::find(C.Targets.begin(), C.Targets.end(), K0) == C.Targets.end())
						{
							C.Targets.push_back(K0);
						}
					}
				}
			}
			for (int CI = 0; CI < (int)Cabins.size(); CI++)
			{
				FCabin& C = Cabins[CI];
				const FLine& L = Lines[C.Line];
				switch (C.State)
				{
				case ECabinState::Depot:
				{
					if (C.Targets.empty() || bWindHold)
					{
						break;
					}
					// out of the depot onto the loop when nobody is within the headway of the depot's stop
					const float DS = L.Stops[L.DepotStop].S;
					if (!Clear(CI, DS))
					{
						break;
					}
					C.State = ECabinState::Moving;
					C.AtStop = -1;
					C.S = DS;
					C.Speed = 0.f;
					C.Acc = 0.f;
					Emit(EEvent::Launch, CI, L.DepotStop, -1);
					if (NextTarget(C) == L.DepotStop)
					{
						ArriveAt(CI, L.DepotStop);
					}
					break;
				}
				case ECabinState::Idle:
				{
					// a cabin waiting at a station stands open (one walks in), unless someone shut it by hand; it shuts
					// before it leaves
					const bool bLeaving = (!C.Targets.empty() && NextTarget(C) != C.AtStop) || C.bToDepot;
					if (C.bPlayerAboard)
					{
						C.IdleSince = Time;
					}
					// (not on anyone standing in the doorway: it waits for them to step in or out)
					if ((bLeaving && !C.bHold) || (C.bShutReq && !C.bPlayerAboard))
					{
						C.Door = std::max(0.f, C.Door - H / P.DoorTime);
					}
					else
					{
						C.Door = std::min(1.f, C.Door + H / P.DoorTime);
					}
					if (!C.Targets.empty())
					{
						if (NextTarget(C) == C.AtStop)
						{
							ArriveAt(CI, C.AtStop);
						}
						else if (bWindHold)
						{
							C.Door = std::min(1.f, C.Door + H / P.DoorTime);     // the wind stop: stands open
						}
						else if (C.Door <= 0.f && Clear(CI, C.S))
						{
							Leave(C, CI);       // off the siding onto the rope when it is clear
						}
						break;
					}
					// one cabin may wait at each end station that has no depot; the others go home
					const FStop& Here = L.Stops[C.AtStop];
					bool bKeeper = Here.bEnd && Here.Station != L.Depot;
					for (int O = 0; O < CI && bKeeper; O++)
					{
						if (Cabins[O].Line == C.Line && Cabins[O].State == ECabinState::Idle && Cabins[O].AtStop == C.AtStop)
						{
							bKeeper = false;
						}
					}
					if (!bKeeper && !C.bPlayerAboard && !bWindHold && Time - C.IdleSince > P.IdleReturn)
					{
						C.bToDepot = true;
						if (C.AtStop == L.DepotStop)
						{
							ArriveAt(CI, C.AtStop);
						}
						else if (C.Door > 0.f)
						{
							// shut first (next steps), then go
						}
						else if (Clear(CI, C.S))
						{
							Leave(C, CI);
						}
						// (the rope not clear yet: it waits shut. Giving the way home up here opened the doors a step and
						// shut them the next, over and over, for as long as another cabin passed the station)
					}
					break;
				}
				case ECabinState::Dwelling:
					if ((Time < C.DwellUntil && !C.bShutReq) || C.bHold || bWindHold)
					{
						C.Door = std::min(1.f, C.Door + H / P.DoorTime);
						break;
					}
					C.Door = std::max(0.f, C.Door - H / P.DoorTime);
					if (C.Door > 0.f)
					{
						break;
					}
					{
						// anybody still to carry, or to fetch: go; else wait here
						C.Targets.erase(std::remove(C.Targets.begin(), C.Targets.end(), C.AtStop), C.Targets.end());
						bool bPlayerDue = false;
						for (const FRider& R : Riders)
						{
							if (R.Who == PlayerId && R.State == ERiderState::Waiting && R.Cabin == CI && R.Legs[R.LegI].BoardStop == C.AtStop)
							{
								bPlayerDue = true;
							}
						}
						if (bPlayerDue && C.PlayerWait < 25.f)
						{
							// the player asked for it here: give them a little longer, doors open (each turn moves
							// DwellUntil on, so the limit is counted apart: measured from DwellUntil it never ran out,
							// and a cabin called and not boarded stood there for good with the line shut behind it)
							C.Door = 1.f;
							C.DwellUntil = Time + 5.0;
							C.PlayerWait += 5.f + P.DoorTime;
							break;
						}
						if (bPlayerDue)
						{
							// they never came: the call lapses (a waiting trip would call this cabin straight back);
							// walking into a cabin later still starts a ride (PlayerBoard)
							for (int RI = 0; RI < (int)Riders.size(); RI++)
							{
								const FRider& R = Riders[RI];
								if (R.Who == PlayerId && R.State == ERiderState::Waiting && R.Cabin == CI && R.Legs[R.LegI].BoardStop == C.AtStop)
								{
									Cancel(RI);
								}
							}
						}
						if (C.Targets.empty() && C.Riders.empty() && C.Reserved == 0)
						{
							Leave(C, CI);
							C.State = ECabinState::Idle;
							C.AtStop = NextTarget(C) >= 0 ? C.AtStop : C.AtStop;
							// stays where it stood
							for (int K = 0; K < (int)L.Stops.size(); K++)
							{
								if (std::fabs(L.Stops[K].S - C.S) < 0.01f)
								{
									C.AtStop = K;
								}
							}
							C.IdleSince = Time;
						}
						else
						{
							Leave(C, CI);
						}
					}
					break;
				case ECabinState::Moving:
				{
					// sent off from a stop with its doors open (an idle cabin stands open): shut them before it goes
					if (C.Door > 0.f)
					{
						C.Door = std::max(0.f, C.Door - H / P.DoorTime);
						C.Speed = 0.f;
						C.Acc = 0.f;
						break;
					}
					const int T = NextTarget(C);
					if (T < 0)
					{
						// nothing to do: stop at the next stop and wait there
						float Best = 1e30f;
						int K0 = -1;
						for (int K = 0; K < (int)L.Stops.size(); K++)
						{
							const float D = L.Ahead(C.S, L.Stops[K].S);
							if (D < Best)
							{
								Best = D;
								K0 = K;
							}
						}
						C.Targets.push_back(K0);
						break;
					}
					const float Dist = L.Ahead(C.S, L.Stops[T].S);
					const bool bEmpty = C.Riders.empty();
					float V = bEmpty ? P.SpeedEmpty : P.Speed;
					// through a station slowly (off the rope, on the rail)
					for (const FStop& Sp : L.Stops)
					{
						const float Fwd = L.Ahead(C.S, Sp.S), Back = L.Ahead(Sp.S, C.S);
						const float Zone = P.PlatformLen * 0.5f + 6.f;
						if (Fwd < Zone || Back < Zone)
						{
							V = std::min(V, P.SpeedThrough);
						}
						else if (Fwd < Zone + 60.f)
						{
							V = std::min(V, std::sqrt(P.SpeedThrough * P.SpeedThrough + 2.f * P.Accel * (Fwd - Zone)));
						}
					}
					// round a bend (the end station's wheel, a sheave) no faster than a gentle sideways pull allows, slowing
					// before it
					// Each sample's far end is the next sample's near end, so the heading found there is kept for it: half
					// the rope look-ups of this loop, which ran for every moving cabin every step and was most of Step's
					// time. (The near end is now C.S + Ah reached as (C.S + Ah - 2) + 2, the same point but for the lowest bit.)
					V3 D1;
					L.At(C.S, &D1);
					for (float Ah = 0.f; Ah <= 48.f; Ah += 2.f)
					{
						const V3 D0 = D1;
						L.At(C.S + Ah + 2.f, &D1);
						const float Cos = std::max(-1.f, std::min(1.f, D0.X * D1.X + D0.Y * D1.Y + D0.Z * D1.Z));
						const float K = std::acos(Cos) / 2.f;          // 1/m
						if (K > 1e-4f)
						{
							const float VBend = std::sqrt(P.Lateral / K);
							V = std::min(V, std::sqrt(VBend * VBend + 2.f * 0.6f * P.Accel * Ah));
						}
					}
					// stopping at the target
					V = std::min(V, std::sqrt(2.f * 0.6f * P.Accel * std::max(0.f, Dist)) + 0.12f);
					// keep the headway to the cabin ahead (parked ones stand on the siding)
					float Gap = 1e30f;
					for (int O = 0; O < (int)Cabins.size(); O++)
					{
						const FCabin& Oc = Cabins[O];
						if (O == CI || Oc.Line != C.Line || Oc.State == ECabinState::Depot || Oc.State == ECabinState::Idle)
						{
							continue;
						}
						const float G = L.Ahead(C.S, Oc.S);
						if (G > 0.01f && G < Gap)
						{
							Gap = G;
						}
					}
					if (Gap < 1e29f)
					{
						V = std::min(V, std::sqrt(2.f * 0.6f * P.Accel * std::max(0.f, Gap - P.Headway)));
					}
					// the acceleration eases in and out (a limited jerk): smooth starts, stops and changes of pace
					{
						const float Want = std::max(-2.5f * P.Accel, std::min(P.Accel, (V - C.Speed) / 0.9f));
						C.Acc += std::max(-P.Jerk * H, std::min(P.Jerk * H, Want - C.Acc));
						if (V < C.Speed - 0.6f)
						{
							C.Acc = std::min(C.Acc, Want);  // a limit it must keep (a stop, the cabin ahead): brake at once
						}
						C.Speed = std::max(0.f, C.Speed + C.Acc * H);
						if (C.Speed > V + 0.3f)
						{
							C.Speed = std::max(V + 0.3f, C.Speed - 2.5f * P.Accel * H);
						}
					}
					const float Move = std::min(C.Speed * H, Dist);
					C.S = std::fmod(C.S + Move, L.Length);
					C.Odometer += Move;
					if (bEmpty)
					{
						C.EmptyMetres += Move;
					}
					if (Dist - Move < 0.02f)
					{
						ArriveAt(CI, T);
					}
					break;
				}
				}
			}
		}
	}

	// --- queries ---------------------------------------------------------------------------------------------

	float FNetwork::Eta(int St, int Li, int Dir, bool& bCalled) const
	{
		bCalled = false;
		if (Li < 0 || Li >= (int)Lines.size())
		{
			return -1.f;
		}
		const FLine& L = Lines[Li];
		float Best = 1e30f;
		for (int K = 0; K < (int)L.Stops.size(); K++)
		{
			if (L.Stops[K].Station != St || (Dir >= 0 && L.Stops[K].Dir != Dir && !L.Stops[K].bEnd))
			{
				continue;
			}
			for (const FCabin& C : Cabins)
			{
				if (C.Line != Li || std::find(C.Targets.begin(), C.Targets.end(), K) == C.Targets.end())
				{
					continue;
				}
				const float T = (C.AtStop == K && C.State != ECabinState::Moving) ? 0.f
					: L.Ahead(C.S, L.Stops[K].S) / std::max(1.f, (C.Riders.empty() ? P.SpeedEmpty : P.Speed) * 0.8f);
				if (T < Best)
				{
					Best = T;
					bCalled = true;
				}
			}
		}
		if (bCalled)
		{
			return Best;
		}
		for (int K = 0; K < (int)L.Stops.size(); K++)
		{
			if (L.Stops[K].Station != St || (Dir >= 0 && L.Stops[K].Dir != Dir && !L.Stops[K].bEnd))
			{
				continue;
			}
			for (const FCabin& C : Cabins)
			{
				if (C.Line == Li && (int)C.Riders.size() + C.Reserved < P.Capacity)
				{
					Best = std::min(Best, CostTo(C, Li, K));
				}
			}
		}
		return Best < 1e29f ? Best : -1.f;
	}

	int FNetwork::NextStation(int CI) const
	{
		const FCabin& C = Cabins[CI];
		const int T = NextTarget(C);
		return T >= 0 ? Lines[C.Line].Stops[T].Station : -1;
	}

	int FNetwork::Destination(int CI) const
	{
		const FCabin& C = Cabins[CI];
		const FLine& L = Lines[C.Line];
		// the farthest stop ahead that it has to stop at
		int Best = -1;
		float BestD = -1.f;
		for (int T : C.Targets)
		{
			const float D = L.Ahead(C.S, L.Stops[T].S);
			if (D > BestD)
			{
				BestD = D;
				Best = T;
			}
		}
		if (Best < 0 && C.bToDepot)
		{
			Best = L.DepotStop;
		}
		return Best >= 0 ? L.Stops[Best].Station : -1;
	}

	V3 FNetwork::CabinAt(int CI, V3* OutDir) const
	{
		const FCabin& C = Cabins[CI];
		return Lines[C.Line].At(C.S, OutDir) + RopeOffset(C.Line, C.S);
	}

	// the rope: a span of length L under tension behaves like a string; its first modes (sin(k pi x / L)) are springs
	// with periods of several seconds; a cabin's weight pulls the span down most under itself (~0.6 % of the span at its
	// middle), the wind pushes it sideways (~1 % of the span in a 10 m/s wind)
	static const float SagPerCabin = 0.006f;
	static const float SwayPerWind2 = 0.0001f;
	static const float WaveSpeed = 70.f;       // m/s along the rope
	static const float Damping = 0.08f;

	// Sets a rope motion value that has decayed below anything visible to exactly zero (see StepMotion).
	static inline void FlushTiny(float& V)
	{
		if (std::fabs(V) < 1e-30f)
		{
			V = 0.f;
		}
	}

	void FNetwork::StepMotion(float Dt, const V3& Wind)
	{
		Dt = std::min(Dt, 0.05f);
		if (Dt <= 0.f)
		{
			return;
		}
		for (FSpanMotion& M : SpanMotion)
		{
			const FLine& L = Lines[M.Line];
			const float Len = std::max(1.f, M.S1 - M.S0);
			// what the loads ask for, projected on the modes
			float Target[2] = { 0.f, 0.f };
			for (const FCabin& C : Cabins)
			{
				if (C.Line != M.Line || C.State == ECabinState::Depot || C.State == ECabinState::Idle)
				{
					continue;
				}
				const float X = L.Ahead(M.S0, C.S);
				if (X <= 0.f || X >= Len)
				{
					continue;
				}
				const float Load = 1.f + 0.25f * (float)C.Riders.size();
				for (int K = 0; K < 2; K++)
				{
					Target[K] += SagPerCabin * Len * Load * std::sin((K + 1) * 3.14159265f * X / Len) / (float)((K + 1) * (K + 1));
				}
			}
			// the wind across this span (its heading at the middle, found in Load)
			const float Across = Wind.X * -M.MidDirY + Wind.Y * M.MidDirX;
			const float TargetH = SwayPerWind2 * Len * Across * std::fabs(Across);
			for (int K = 0; K < 2; K++)
			{
				const float W = (K + 1) * 3.14159265f * WaveSpeed / Len;
				const float A = W * W * (Target[K] - M.Qv[K]) - 2.f * Damping * W * M.Vv[K];
				M.Vv[K] += A * Dt;
				M.Qv[K] += M.Vv[K] * Dt;
			}
			const float W1 = 3.14159265f * WaveSpeed / Len;
			M.Vh += (W1 * W1 * (TargetH - M.Qh) - 2.f * Damping * W1 * M.Vh) * Dt;
			M.Qh += M.Vh * Dt;
			// A span with no cabin and no wind rings down towards zero forever, and most of its values end up as
			// denormal floats, which x86 handles many times slower (the whole step went from ~3 to ~14 us). Anything
			// below 1e-30 m is never visible, so it is flushed to zero; the results differ only in the lowest bits.
			for (int K = 0; K < 2; K++)
			{
				FlushTiny(M.Qv[K]);
				FlushTiny(M.Vv[K]);
			}
			FlushTiny(M.Qh);
			FlushTiny(M.Vh);
		}
		// the cabins swing on their hangers: back when they speed up, forward when they slow, sideways in the wind
		const float G = 9.81f, Arm = 3.6f;
		const float W0 = std::sqrt(G / Arm);
		for (FCabin& C : Cabins)
		{
			const float Acc = C.State == ECabinState::Moving ? C.Acc : 0.f;
			C.LastSpeed = C.Speed;
			V3 Dir;
			Lines[C.Line].At(C.S, &Dir);
			// the heading's turn rate (a bend in the rope at a sheave, a station's spread): the cabin swings outward
			const float Yaw = std::atan2(Dir.Y, Dir.X);
			if (!C.bYawSet)
			{
				C.Yaw = Yaw;
				C.bYawSet = true;
			}
			float DYaw = Yaw - C.Yaw;
			DYaw -= 6.2831853f * std::floor((DYaw + 3.14159265f) / 6.2831853f);
			C.Yaw = Yaw;
			C.YawRate += (DYaw / Dt - C.YawRate) * std::min(1.f, Dt * 4.f);
			const float Lateral = C.State == ECabinState::Moving ? C.Speed * C.YawRate : 0.f;
			const float Across = Wind.X * -Dir.Y + Wind.Y * Dir.X;
			const float RollTarget = 0.0025f * Across * std::fabs(Across) / G - Lateral / G;   // drag on its side; outward in a bend
			C.PitchV += (-W0 * W0 * C.Pitch - 0.5f * Acc / Arm - 2.f * 0.2f * W0 * C.PitchV) * Dt;
			C.Pitch += C.PitchV * Dt;
			C.RollV += (W0 * W0 * (RollTarget - C.Roll) - 2.f * 0.12f * W0 * C.RollV) * Dt;
			C.Roll += C.RollV * Dt;
			C.Pitch = std::max(-0.08f, std::min(0.08f, C.Pitch));
			C.Roll = std::max(-0.08f, std::min(0.08f, C.Roll));
		}
	}

	V3 FNetwork::RopeOffset(int Li, float S) const
	{
		const FLine& L = Lines[Li];
		for (const FSpanMotion& M : SpanMotion)
		{
			if (M.Line != Li)
			{
				continue;
			}
			const float Len = M.S1 - M.S0;
			const float X = L.Ahead(M.S0, S);
			if (Len <= 0.f || X < 0.f || X > Len)
			{
				continue;
			}
			const float U = 3.14159265f * X / Len;
			const float Down = M.Qv[0] * std::sin(U) + M.Qv[1] * std::sin(2.f * U);
			const float Side = M.Qh * std::sin(U);
			V3 Dir;
			L.At(S, &Dir);
			const float H = std::sqrt(Dir.X * Dir.X + Dir.Y * Dir.Y);
			const V3 N = H > 1e-4f ? V3(-Dir.Y / H, Dir.X / H, 0.f) : V3(0, 0, 0);
			return V3(N.X * Side, N.Y * Side, -Down);
		}
		return V3();
	}

	int FNetwork::RopeSpanAt(int Li, int LoopI) const
	{
		if (Li < 0 || Li >= (int)RopePoints.size() || LoopI < 0 || LoopI >= (int)RopePoints[Li].size())
		{
			return -1;
		}
		return RopePoints[Li][LoopI].Span;
	}

	V3 FNetwork::RopeOffsetAt(int Li, int LoopI) const
	{
		const int K = RopeSpanAt(Li, LoopI);
		if (K < 0 || K >= (int)SpanMotion.size())
		{
			return V3();
		}
		const FRopePoint& Pt = RopePoints[Li][LoopI];
		const FSpanMotion& M = SpanMotion[K];
		const float Down = M.Qv[0] * Pt.SinU + M.Qv[1] * Pt.Sin2U;
		const float Side = M.Qh * Pt.SinU;
		return V3(Pt.Nx * Side, Pt.Ny * Side, -Down);
	}

	std::string FNetwork::Report() const
	{
		std::string Out;
		char Buf[256];
		for (int CI = 0; CI < (int)Cabins.size(); CI++)
		{
			const FCabin& C = Cabins[CI];
			const int Next = NextStation(CI);
			std::snprintf(Buf, sizeof(Buf), "%s %s %-8s s=%6.0f v=%4.1f riders=%d res=%d next=%s%s\n", C.Id.c_str(), Lines[C.Line].Id.c_str(),
				CabinStateName(C.State), C.S, C.Speed, (int)C.Riders.size(), C.Reserved, Next >= 0 ? Stations[Next].Id.c_str() : "-",
				C.bToDepot ? " (home)" : "");
			Out += Buf;
		}
		int Waiting = 0, Riding = 0;
		for (const FRider& R : Riders)
		{
			Waiting += R.State == ERiderState::Waiting;
			Riding += R.State == ERiderState::Riding;
		}
		std::snprintf(Buf, sizeof(Buf), "riders waiting %d, riding %d, t=%.0f\n", Waiting, Riding, Time);
		Out += Buf;
		return Out;
	}
}

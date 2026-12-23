// Headless check of the forest floor's incremental commit (docs/forest_floor.md, docs/perfhunt/spikes_1222.md #1).
// The commit functions are ForestFloor.cpp's own, copied out unchanged by run.sh (commit_extract.inc) and built against
// mock.h. The layout around them (cells laid round the camera by band, cells dropped behind, the near band laid again
// every few days, snow) follows AForestFloor::Tick. For a walk it checks after every commit that the kind's instances
// (transforms and custom data) are exactly what the full layout puts there, and counts the instances each 6 m relayout
// touches with lyud.ForestFloor.Incremental 1 and 0.
#include "mock.h"
#include <cstring>
#include <set>
#include <tuple>

FCVar CVarFloorIncremental;
bool UHierarchicalInstancedStaticMeshComponent::bSwapRemove = false;
ULyudWinterSubsystem* ULyudWinterSubsystem::GWinter = nullptr;

namespace
{
	enum class EKindType : uint8 { Herb, Grass, Seedling, Debris, Leaf, Falling };
	uint32 Hash(uint32 A, uint32 B = 0, uint32 C = 0, uint32 D = 0)
	{
		uint64 H = 0x9E3779B97F4A7C15ull ^ A;
		for (uint32 X : { B, C, D }) { H ^= X + 0x9E3779B97F4A7C15ull + (H << 6) + (H >> 2); H *= 0xBF58476D1CE4E5B9ull; H ^= H >> 31; }
		return (uint32)H;
	}
	float Hash01(uint32 A, uint32 B = 0, uint32 C = 0, uint32 D = 0) { return (Hash(A, B, C, D) & 0xFFFFFF) / 16777216.f; }
	constexpr float BandReach[3] = { 1800.f, 4200.f, 7000.f };
}

class AForestFloor
{
public:
	struct FCellItem
	{
		FTransform3f Xf;
		float Custom0 = 0.f, Custom1 = 0.f;
		float Top = 0.f;
		uint16 Kind = 0;
		int32 Slot = INDEX_NONE;
	};
	struct FSlotOwner
	{
		FIntPoint Cell = FIntPoint(0, 0);
		int32 Item = INDEX_NONE;
	};
	struct FCell
	{
		TArray<TArray<FCellItem>> ByKind;
		uint8 Bands = 0;
		TArray<int32> ShownByKind;
	};
	struct FKind
	{
		EKindType Type = EKindType::Debris;
		int32 Band = 1;
		float Cull = 3000.f;
		float Density = 0.f;
		bool bShadow = false;
		int32 Comp = INDEX_NONE;
		UStaticMesh* Mesh = nullptr;
		int32 Instances = 0;
		FVector CommittedAt = FVector(1e12);
		TArray<FSlotOwner> Slots;
		TArray<uint64> FallingKeys;
		TArray<int32> FreeSlots;
		bool bSnowAtCommit = false;
		int32 LastTouched = 0;
	};

	float CellSize = 800.f, Margin = 1200.f, Relayout = 600.f;
	FVector Centre = FVector(1e12);
	/** The far bands' centre (lyud.ForestFloor.IndoorHold), as in ForestFloor.h. */
	FVector FarCentre = FVector(1e12);
	FVector2D GridOrigin = { 37.0, -12.0 };
	TArray<FKind*> Kinds;
	TArray<UHierarchicalInstancedStaticMeshComponent*> Comps;
	TMap<FIntPoint, FCell> Cells;
	TArray<FTransform> CommitXfs;
	TArray<float> CommitCustom;
	TArray<int32> CommitHoles;
	TArray<FSlotOwner> CommitEnter;
	TArray<uint64> CommitKeys;
	TMap<uint64, int32> FallingWant;
	TArray<bool> FallingKept;
	int32 CommitCount = 0;
	int64 TouchedCount = 0;
	uint32 LaySeed = 1;
	UStaticMesh MeshStub;

	int32 CommitKind(int32 Index);
	int32 CommitKindFull(int32 Index);
	int32 CommitKindIncremental(int32 Index);
	int32 CommitFallingIncremental(int32 Index);
	void GatherFalling(TArray<uint64>* OutKeys);
	bool ReleaseCellKind(FCell& Cell, int32 Index);

	/** Trees for the falling leaves: one per 10 m square, in the walk's woods. */
	void GatherTrees(std::vector<std::tuple<float, float, int32>>& Out, float Radius) const
	{
		const int32 N = (int32)std::ceil(Radius / 1000.f);
		const int32 I0 = (int32)std::floor(Centre.X / 1000.0), J0 = (int32)std::floor(Centre.Y / 1000.0);
		for (int32 J = J0 - N; J <= J0 + N; J++)
			for (int32 I = I0 - N; I <= I0 + N; I++)
			{
				const float X = I * 1000.f + Hash01(I, J, 11) * 1000.f, Y = J * 1000.f + Hash01(I, J, 12) * 1000.f;
				if ((X - Centre.X) * (X - Centre.X) + (Y - Centre.Y) * (Y - Centre.Y) > Radius * Radius) continue;
				if (Hash01(I, J, 13) < 0.5f) continue;   // a conifer
				Out.push_back({ X, Y, (int32)(Hash01(I, J, 14) * 14.f) });
			}
	}

	void MakeKinds()
	{
		// ForestFloor.cpp EnsureKinds: band, cull (cm), density per m2 (a share of it is wanted: x0.35 here), shadow
		struct FK { EKindType T; int32 Band; float Cull, Density; bool bShadow; int32 Count; };
		const FK List[] = {
			{ EKindType::Herb, 1, 3200.f, 1.f, false, 3 }, { EKindType::Herb, 1, 2600.f, 1.33f, false, 3 }, { EKindType::Herb, 1, 3200.f, 0.53f, false, 3 },
			{ EKindType::Herb, 1, 4200.f, 0.3f, false, 3 }, { EKindType::Herb, 1, 4200.f, 0.1f, false, 3 }, { EKindType::Herb, 0, 1600.f, 2.33f, false, 3 },
			{ EKindType::Grass, 0, 1500.f, 10.f, false, 3 }, { EKindType::Grass, 0, 2400.f, 6.f, false, 1 },
			{ EKindType::Seedling, 1, 4200.f, 0.012f, false, 8 }, { EKindType::Leaf, 0, 1300.f, 22.f, false, 4 }, { EKindType::Falling, 0, 2500.f, 0.f, false, 1 },
			{ EKindType::Debris, 1, 3000.f, 0.023f, false, 3 }, { EKindType::Debris, 2, 7000.f, 0.00125f, true, 2 }, { EKindType::Debris, 1, 2600.f, 0.117f, false, 3 },
			{ EKindType::Debris, 2, 4500.f, 0.025f, true, 2 }, { EKindType::Debris, 2, 7000.f, 0.0013f, true, 3 }, { EKindType::Debris, 2, 6000.f, 0.0017f, true, 3 },
			{ EKindType::Debris, 1, 3500.f, 0.004f, true, 2 }, { EKindType::Debris, 0, 1700.f, 3.f, false, 1 }, { EKindType::Debris, 0, 1700.f, 2.f, false, 1 },
			{ EKindType::Debris, 0, 1600.f, 0.8f, false, 1 }, { EKindType::Debris, 2, 4500.f, 0.0075f, true, 2 },
		};
		for (const FK& L : List)
			for (int32 V = 0; V < L.Count; V++)
			{
				FKind* K = new FKind;
				K->Type = L.T; K->Band = L.Band; K->Cull = L.Cull; K->Density = L.Density; K->bShadow = L.bShadow;
				K->Mesh = &MeshStub;
				K->Comp = Comps.Add(new UHierarchicalInstancedStaticMeshComponent);
				Kinds.Add(K);
			}
	}

	/** LayCell's shape: a hashed count of pieces at hashed places in the cell (LaySeed stands for the day of the near band). */
	void LayCell(const FIntPoint& C, FCell& Cell, int32 Band)
	{
		const double X0 = GridOrigin.X + C.X * (double)CellSize, Y0 = GridOrigin.Y + C.Y * (double)CellSize;
		if (Cell.ByKind.Num() < Kinds.Num()) Cell.ByKind.SetNumZeroed(Kinds.Num());
		for (int32 KI = 0; KI < Kinds.Num(); KI++)
		{
			const FKind& K = *Kinds[KI];
			if (K.Band != Band || K.Type == EKindType::Falling) continue;
			const uint32 KS = Hash(C.X, C.Y, KI, Band == 0 ? LaySeed : 0);
			const float Expect = K.Density * 64.f * 0.35f;
			const int32 N = (int32)std::floor(Expect) + (Hash01(KS, 999) < Expect - std::floor(Expect) ? 1 : 0);
			for (int32 I = 0; I < N; I++)
			{
				if (Hash01(KS, I, 3) < 0.1f) continue;   // the ground says no
				FCellItem It;
				const float X = (float)(X0 + Hash01(KS, I, 1) * CellSize), Y = (float)(Y0 + Hash01(KS, I, 2) * CellSize);
				It.Xf.Loc = { X, Y, 100.f * Hash01(KS, I, 9) };
				It.Xf.Yaw = Hash01(KS, I, 4) * 360.f;
				It.Custom0 = Hash01(KS, I, 6); It.Custom1 = Hash01(KS, I, 7);
				It.Top = 2.f + 60.f * Hash01(KS, I, 8);
				It.Kind = (uint16)KI;
				Cell.ByKind[KI].Add(It);
			}
		}
		Cell.Bands |= (uint8)(1 << Band);
	}

	/** What the full layout shows of a kind at Centre (the full commit's test), as sorted tuples. */
	typedef std::tuple<float, float, float, float, float, float> FKey;
	std::vector<FKey> Expected(int32 Index)
	{
		std::vector<FKey> Out;
		FKind& K = *Kinds[Index];
		if (K.Type == EKindType::Falling)
		{
			CommitXfs.Reset(); CommitCustom.Reset();
			GatherFalling(nullptr);
			for (int32 I = 0; I < CommitXfs.Num(); I++)
				Out.push_back({ CommitXfs[I].Loc.X, CommitXfs[I].Loc.Y, CommitXfs[I].Loc.Z, CommitXfs[I].Yaw, CommitCustom[I * 2], CommitCustom[I * 2 + 1] });
		}
		else
		{
			const ULyudWinterSubsystem* W = ULyudWinterSubsystem::Get(this);
			const bool bSnow = W && W->IsReady() && W->GetNow().LevelCm > 0.5f;
			const double Reach2 = (double)FMath::Square(K.Cull + Margin);
			const FVector KC = K.Band > 0 ? FarCentre : Centre;
			for (TPair<FIntPoint, FCell>& P : Cells)
			{
				if (!(P.Value.Bands & (1 << K.Band)) || !P.Value.ByKind.IsValidIndex(Index)) continue;
				for (const FCellItem& It : P.Value.ByKind[Index])
				{
					const FVector At(It.Xf.GetLocation());
					if (FVector::DistSquared2D(At, KC) > Reach2) continue;
					if (bSnow && W->GetSnowDepthAt(At) > It.Top * (K.Type == EKindType::Debris ? 0.7f : 0.9f)) continue;
					Out.push_back({ It.Xf.Loc.X, It.Xf.Loc.Y, It.Xf.Loc.Z, It.Xf.Yaw, It.Custom0, It.Custom1 });
				}
			}
		}
		std::sort(Out.begin(), Out.end());
		return Out;
	}
	std::vector<FKey> Shown(int32 Index)
	{
		std::vector<FKey> Out;
		for (const auto& In : Comps[Kinds[Index]->Comp]->Inst) Out.push_back({ In.Xf.Loc.X, In.Xf.Loc.Y, In.Xf.Loc.Z, In.Xf.Yaw, In.Custom[0], In.Custom[1] });
		std::sort(Out.begin(), Out.end());
		return Out;
	}
	/**
	 * What the camera would see of the floor that is not shown: every piece of a fresh layout round Camera (the same
	 * hashed cells) within its kind's cull of the camera (the components' own distance cull), not among the kind's
	 * instances. The falling leaves (no margin, as before) are left out. Returns the count; OutShadow the shadow kinds'.
	 */
	int64 MissingInView(const FVector& Camera, int64& OutShadow)
	{
		int64 Missing = 0;
		OutShadow = 0;
		std::vector<std::set<std::pair<float, float>>> Have(Kinds.Num());
		for (int32 KI = 0; KI < Kinds.Num(); KI++)
			for (const auto& In : Comps[Kinds[KI]->Comp]->Inst) Have[KI].insert({ In.Xf.Loc.X, In.Xf.Loc.Y });
		float MaxCull = 0.f;
		for (auto* K : Kinds) if (K->Type != EKindType::Falling) MaxCull = FMath::Max(MaxCull, K->Cull);
		const int32 N = (int32)std::ceil(MaxCull / CellSize) + 1;
		const FIntPoint C0((int32)std::floor((Camera.X - GridOrigin.X) / CellSize), (int32)std::floor((Camera.Y - GridOrigin.Y) / CellSize));
		for (int32 Y = -N; Y <= N; Y++)
			for (int32 X = -N; X <= N; X++)
			{
				const FIntPoint C(C0.X + X, C0.Y + Y);
				FCell Fresh;
				for (int32 B = 0; B < 3; B++) LayCell(C, Fresh, B);
				for (int32 KI = 0; KI < Kinds.Num(); KI++)
				{
					const FKind& K = *Kinds[KI];
					if (K.Type == EKindType::Falling) continue;
					for (const FCellItem& It : Fresh.ByKind[KI])
					{
						if (FVector::DistSquared2D(FVector(It.Xf.GetLocation()), Camera) > (double)K.Cull * K.Cull) continue;
						if (Have[KI].count({ It.Xf.Loc.X, It.Xf.Loc.Y })) continue;
						Missing++;
						if (K.bShadow) OutShadow++;
					}
				}
			}
		return Missing;
	}
	/** The books agree with the component: every shown piece's slot shows it, every slot's owner points back. */
	bool BooksOk(int32 Index)
	{
		FKind& K = *Kinds[Index];
		if (K.Type == EKindType::Falling) return K.FallingKeys.Num() == Comps[K.Comp]->GetInstanceCount();
		if (K.Slots.Num() != Comps[K.Comp]->GetInstanceCount()) return false;
		int32 Live = 0;
		for (TPair<FIntPoint, FCell>& P : Cells)
		{
			if (!P.Value.ByKind.IsValidIndex(Index)) continue;
			int32 N = 0;
			for (int32 I = 0; I < P.Value.ByKind[Index].Num(); I++)
			{
				const FCellItem& It = P.Value.ByKind[Index][I];
				if (It.Slot == INDEX_NONE) continue;
				N++;
				const FSlotOwner& Who = K.Slots[It.Slot];
				if (Who.Cell.X != P.Key.X || Who.Cell.Y != P.Key.Y || Who.Item != I) return false;
				const auto& In = Comps[K.Comp]->Inst[It.Slot];
				if (In.Xf.Loc.X != It.Xf.Loc.X || In.Xf.Loc.Y != It.Xf.Loc.Y || In.Custom[0] != It.Custom0) return false;
			}
			if (N != (P.Value.ShownByKind.IsValidIndex(Index) ? P.Value.ShownByKind[Index] : 0)) return false;
			Live += N;
		}
		return Live == K.Slots.Num() && K.FreeSlots.IsEmpty();
	}
};

void AForestFloor::GatherFalling(TArray<uint64>* OutKeys)
{
	FKind* Falling = nullptr;
	for (FKind* Kd : Kinds) if (Kd->Type == EKindType::Falling) Falling = Kd;
	if (!Falling) return;
	std::vector<std::tuple<float, float, int32>> Trees;
	GatherTrees(Trees, Falling->Cull);
	for (const auto& T : Trees)
	{
		const float TX = std::get<0>(T), TY = std::get<1>(T);
		for (int32 I = 0; I < std::get<2>(T); I++)
		{
			FTransform Xf;
			Xf.Loc = { TX + 300.f * (Hash01(Hash((uint32)TX, (uint32)TY), I, 1) - 0.5f), TY + 300.f * (Hash01(Hash((uint32)TX, (uint32)TY), I, 2) - 0.5f), 0.f };
			Xf.Yaw = Hash01((uint32)TX, (uint32)TY, I, 3) * 360.f;
			CommitXfs.Add(Xf);
			CommitCustom.Add(Hash01((uint32)TX, I, 4));
			CommitCustom.Add(Hash01((uint32)TY, I, 5));
			uint32 BX, BY;
			std::memcpy(&BX, &TX, 4); std::memcpy(&BY, &TY, 4);
			if (OutKeys) OutKeys->Add(((uint64)Hash(BX, BY, I) << 32) | Hash(BY, BX, I, 7));
		}
	}
}

#include "commit_extract.inc"

/** One walk with the layout of AForestFloor::Tick round it. */
struct FRun
{
	int64 Steps = 0, Touched = 0, MaxTouched = 0, KindsSent = 0, Dirty = 0, Clears = 0, Errors = 0, Checks = 0, Instances = 0;
	int64 ShadowTouched = 0, ShadowKindsSent = 0;
};

static FRun Walk(bool bIncremental, bool bSwap, bool bSnowPhase, bool bRelay, int32 Metres, bool bVerbose)
{
	CVarFloorIncremental.Value = bIncremental ? 1 : 0;
	UHierarchicalInstancedStaticMeshComponent::bSwapRemove = bSwap;
	ULyudWinterSubsystem Winter;
	ULyudWinterSubsystem::GWinter = &Winter;
	AForestFloor F;
	F.MakeKinds();
	float MaxReach = 0.f;
	for (auto* K : F.Kinds) MaxReach = FMath::Max(MaxReach, K->Cull);
	TArray<int32> DirtyKinds;
	FRun R;
	bool bStarted = false;
	int64 StepTouched = 0;
	auto Check = [&](int32 Index)
	{
		R.Checks++;
		if (F.Shown(Index) != F.Expected(Index) || !F.BooksOk(Index))
		{
			if (R.Errors++ < 5) std::printf("  MISMATCH kind %d at step %lld (shown %zu, expected %zu, books %d)\n", Index, (long long)R.Steps, F.Shown(Index).size(), F.Expected(Index).size(), F.BooksOk(Index) ? 1 : 0);
		}
	};
	auto LayAll = [&]()
	{
		for (int32 B = 0; B < 3; B++)
		{
			const float Rr = BandReach[B] + F.Margin;
			const int32 N = (int32)std::ceil(Rr / F.CellSize);
			const FIntPoint C0((int32)std::floor((F.Centre.X - F.GridOrigin.X) / F.CellSize), (int32)std::floor((F.Centre.Y - F.GridOrigin.Y) / F.CellSize));
			for (int32 Y = -N; Y <= N; Y++)
				for (int32 X = -N; X <= N; X++)
				{
					const FIntPoint C(C0.X + X, C0.Y + Y);
					const FVector Mid(F.GridOrigin.X + (C.X + 0.5) * F.CellSize, F.GridOrigin.Y + (C.Y + 0.5) * F.CellSize, 0.0);
					if (FVector::DistSquared2D(Mid, F.Centre) > FMath::Square((double)Rr + F.CellSize)) continue;
					AForestFloor::FCell& Cell = F.Cells.FindOrAdd(C);
					if (!(Cell.Bands & (1 << B))) F.LayCell(C, Cell, B);
				}
		}
	};
	// a walk: 0.1 m a frame (3 m/s at 30 fps), turning now and then, through the woods
	double X = 0, Y = 0, Heading = 0.3;
	const double PerFrame = 0.1;
	const int32 Frames = (int32)(Metres / PerFrame);
	for (int32 Fr = 0; Fr < Frames; Fr++)
	{
		Heading += 0.003 * std::sin(Fr * 0.002) + (Fr % 5000 == 2500 ? 1.7 : 0.0);
		X += PerFrame * 100.0 * std::cos(Heading);
		Y += PerFrame * 100.0 * std::sin(Heading);
		const FVector Camera(X, Y, 0.0);
		if (!bStarted)
		{
			F.Centre = F.FarCentre = Camera;
			LayAll();
			for (int32 I = 0; I < F.Kinds.Num(); I++) { F.CommitKind(I); Check(I); }
			bStarted = true;
			continue;
		}
		// the near band laid again every few days of the calendar (here: every 3000 frames), snow coming and going
		if (bRelay && Fr % 3000 == 2999)
		{
			F.LaySeed++;
			for (TPair<FIntPoint, AForestFloor::FCell>& P : F.Cells)
			{
				for (int32 K = 0; K < P.Value.ByKind.Num() && K < F.Kinds.Num(); K++)
				{
					if (F.Kinds[K]->Band != 0) continue;
					F.ReleaseCellKind(P.Value, K);
					P.Value.ByKind[K].Reset();
				}
				P.Value.Bands &= ~1;
			}
			for (int32 I = 0; I < F.Kinds.Num(); I++) if (F.Kinds[I]->Band == 0) { bool bIn = false; for (int32 D : DirtyKinds) bIn |= D == I; if (!bIn) DirtyKinds.Add(I); }
		}
		if (bSnowPhase && Fr % 2000 == 1000)
		{
			Winter.Level = Winter.Level > 0.f ? (Winter.Level > 20.f ? 0.f : Winter.Level + 12.f) : 6.f;
			for (int32 I = 0; I < F.Kinds.Num(); I++) { bool bIn = false; for (int32 D : DirtyKinds) bIn |= D == I; if (!bIn) DirtyKinds.Add(I); }
		}
		bool bRelayout = false;
		if (FVector::DistSquared2D(Camera, F.Centre) > FMath::Square((double)F.Relayout))
		{
			bRelayout = true;
			F.Centre = F.FarCentre = Camera;
			for (int32 I = 0; I < F.Kinds.Num(); I++)
			{
				const AForestFloor::FKind& K = *F.Kinds[I];
				const float Step = K.Type == EKindType::Falling ? F.Relayout
					: std::min(std::max(0.2f * K.Cull, F.Relayout), FMath::Max(F.Relayout, F.Margin - F.Relayout));
				if (FVector::DistSquared2D(F.Centre, K.CommittedAt) > FMath::Square((double)Step)) { bool bIn = false; for (int32 D : DirtyKinds) bIn |= D == I; if (!bIn) DirtyKinds.Add(I); }
			}
			const double Drop2 = FMath::Square((double)MaxReach + F.Margin + 2.f * F.CellSize);
			std::vector<FIntPoint> Gone;
			for (TPair<FIntPoint, AForestFloor::FCell>& P : F.Cells)
			{
				const FVector Mid(F.GridOrigin.X + (P.Key.X + 0.5) * F.CellSize, F.GridOrigin.Y + (P.Key.Y + 0.5) * F.CellSize, 0.0);
				if (FVector::DistSquared2D(Mid, Camera) <= Drop2) continue;
				for (int32 K = 0; K < P.Value.ByKind.Num(); K++) if (F.ReleaseCellKind(P.Value, K)) { bool bIn = false; for (int32 D : DirtyKinds) bIn |= D == K; if (!bIn) DirtyKinds.Add(K); }
				Gone.push_back(P.Key);
			}
			for (const FIntPoint& G : Gone) F.Cells.Remove(G);
		}
		// (the sim lays every cell at once: in the game it takes a few frames, and the commits wait for it)
		LayAll();
		if (bRelayout)
		{
			if (R.Steps > 0)
			{
				R.Touched += StepTouched;
				R.MaxTouched = std::max(R.MaxTouched, StepTouched);
			}
			R.Steps++;
			StepTouched = 0;
		}
		const int32 MaxKinds = bIncremental ? 8 : 2;
		int32 FrameTouched = 0;
		for (int32 N = 0; N < MaxKinds && !DirtyKinds.IsEmpty() && (N < 2 || FrameTouched < 3000); N++)
		{
			const int32 I = DirtyKinds[0];
			const int32 T = F.CommitKind(I);
			FrameTouched += T;
			StepTouched += T;
			if (T > 0) { R.KindsSent++; if (F.Kinds[I]->bShadow) { R.ShadowKindsSent++; R.ShadowTouched += T; } }
			DirtyKinds.V.erase(DirtyKinds.V.begin());
			Check(I);
		}
	}
	for (auto* C : F.Comps) { R.Dirty += C->Dirty; R.Clears += C->Clears; }
	for (auto* K : F.Kinds) R.Instances += K->Instances;
	if (bVerbose) std::printf("  %d kinds, %d cells, %lld instances at the end\n", F.Kinds.Num(), F.Cells.Num(), (long long)R.Instances);
	for (auto* K : F.Kinds) delete K;
	for (auto* C : F.Comps) delete C;
	return R;
}

/**
 * lyud.ForestFloor.IndoorHold: a walk out of the woods into a building (the club: a corridor, a turn, the hall), a stand
 * inside, and out again, at walking pace (5 cm a frame: 1.5 m/s at 30 fps). AForestFloor::Tick's two centres: the near band
 * every Relayout, the far bands every HoldM under a roof (the roof trace at 10 Hz: two roofs to go in, the first sky out).
 * Checks every commit against the full layout round its kind's centre, and counts what a camera would see missing (pieces
 * within their kind's cull of the camera, laid fresh round it, not shown) indoors and, what matters, outdoors.
 */
struct FIndoorRun
{
	int64 Errors = 0, Checks = 0;
	int64 InFrames = 0, InChangeFrames = 0, InShadowFrames = 0, InTouched = 0, InNearSteps = 0, InFarSteps = 0;
	int64 StillFrames = 0, StillChangeFrames = 0;
	int64 OutFrames = 0, OutChangeFrames = 0, OutShadowFrames = 0;
	int64 OutMissing = 0, OutMissingShadow = 0, OutChecked = 0, InMissing = 0, InChecked = 0;
	double InMetres = 0.0, OutMetres = 0.0;
};

static FIndoorRun WalkIndoor(bool bIncremental, float HoldM, bool bSwap)
{
	CVarFloorIncremental.Value = bIncremental ? 1 : 0;
	UHierarchicalInstancedStaticMeshComponent::bSwapRemove = bSwap;
	ULyudWinterSubsystem Winter;
	ULyudWinterSubsystem::GWinter = &Winter;
	AForestFloor F;
	F.MakeKinds();
	float MaxReach = 0.f;
	for (auto* K : F.Kinds) MaxReach = FMath::Max(MaxReach, K->Cull);
	TArray<int32> DirtyKinds;
	auto AddDirty = [&](int32 I) { bool bIn = false; for (int32 D : DirtyKinds) bIn |= D == I; if (!bIn) DirtyKinds.Add(I); };
	FIndoorRun R;
	auto Check = [&](int32 Index)
	{
		R.Checks++;
		if (F.Shown(Index) != F.Expected(Index) || !F.BooksOk(Index))
		{
			if (R.Errors++ < 5) std::printf("  MISMATCH kind %d (shown %zu, expected %zu)\n", Index, F.Shown(Index).size(), F.Expected(Index).size());
		}
	};
	auto LayAll = [&]()
	{
		for (int32 B = 0; B < 3; B++)
		{
			const FVector BC = B > 0 ? F.FarCentre : F.Centre;
			const float Rr = BandReach[B] + F.Margin;
			const int32 N = (int32)std::ceil(Rr / F.CellSize);
			const FIntPoint C0((int32)std::floor((BC.X - F.GridOrigin.X) / F.CellSize), (int32)std::floor((BC.Y - F.GridOrigin.Y) / F.CellSize));
			for (int32 Y = -N; Y <= N; Y++)
				for (int32 X = -N; X <= N; X++)
				{
					const FIntPoint C(C0.X + X, C0.Y + Y);
					const FVector Mid(F.GridOrigin.X + (C.X + 0.5) * F.CellSize, F.GridOrigin.Y + (C.Y + 0.5) * F.CellSize, 0.0);
					if (FVector::DistSquared2D(Mid, BC) > FMath::Square((double)Rr + F.CellSize)) continue;
					AForestFloor::FCell& Cell = F.Cells.FindOrAdd(C);
					if (!(Cell.Bands & (1 << B))) F.LayCell(C, Cell, B);
				}
		}
	};
	// the path: legs of (metres, heading in degrees, indoors), at 5 cm a frame; a stand of 150 frames inside
	struct FLeg { double Metres, HeadingDeg; bool bIndoor; };
	const FLeg Legs[] = { { 60, 0, false }, { 4, 0, true }, { 22, -90, true }, { 6, 180, true }, { 10, 90, true }, { 0, 0, true },
		{ 12, 90, true }, { 5, 0, true }, { 80, 30, false } };
	std::vector<std::pair<FVector, bool>> Path;
	double X = 0, Y = 0;
	for (const FLeg& L : Legs)
	{
		const int32 N = L.Metres > 0 ? (int32)(L.Metres / 0.05) : 150;
		const double Step = L.Metres > 0 ? 5.0 : 0.0;
		for (int32 I = 0; I < N; I++)
		{
			X += Step * std::cos(L.HeadingDeg * 3.14159265358979 / 180.0);
			Y += Step * std::sin(L.HeadingDeg * 3.14159265358979 / 180.0);
			Path.push_back({ FVector(X, Y, 0.0), L.bIndoor });
		}
	}
	int32 RoofVotes = 0;
	bool bUnderRoof = false;
	int32 SinceOut = 1 << 30;
	FVector Last = Path[0].first;
	for (size_t Fr = 0; Fr < Path.size(); Fr++)
	{
		const FVector Camera = Path[Fr].first;
		const bool bIndoor = Path[Fr].second;
		const double Moved = std::sqrt(FVector::DistSquared2D(Camera, Last));
		Last = Camera;
		if (Fr == 0)
		{
			F.Centre = F.FarCentre = Camera;
			LayAll();
			for (int32 I = 0; I < F.Kinds.Num(); I++) { F.CommitKind(I); Check(I); }
			continue;
		}
		// AForestFloor::UpdateRoof: a sample every 3 frames
		if (HoldM > 0.f && Fr % 3 == 0)
		{
			RoofVotes = bIndoor ? std::min(RoofVotes + 1, 2) : 0;
			bUnderRoof = RoofVotes >= 2;
		}
		if (HoldM <= 0.f) bUnderRoof = false;
		const double HoldCm = std::min((double)HoldM * 100.0, (double)F.Margin - 200.0);
		const double FarRelayout = bUnderRoof ? std::max((double)F.Relayout, HoldCm) : (double)F.Relayout;
		const bool bNearStep = FVector::DistSquared2D(Camera, F.Centre) > FMath::Square((double)F.Relayout);
		const bool bFarStep = FVector::DistSquared2D(Camera, F.FarCentre) > FarRelayout * FarRelayout;
		if (bNearStep || bFarStep)
		{
			if (bNearStep) F.Centre = Camera;
			if (bFarStep) F.FarCentre = Camera;
			if (bIndoor) { R.InNearSteps += bNearStep; R.InFarSteps += bFarStep; }
			for (int32 I = 0; I < F.Kinds.Num(); I++)
			{
				const AForestFloor::FKind& K = *F.Kinds[I];
				const FVector KC = K.Band > 0 ? F.FarCentre : F.Centre;
				const float Step = K.Type == EKindType::Falling ? F.Relayout
					: std::min(std::max(0.2f * K.Cull, F.Relayout), FMath::Max(F.Relayout, F.Margin - F.Relayout));
				if ((K.Band > 0 ? bFarStep : bNearStep) && FVector::DistSquared2D(KC, K.CommittedAt) > FMath::Square((double)Step)) AddDirty(I);
			}
			const double Drop2 = FMath::Square((double)MaxReach + F.Margin + 2.f * F.CellSize);
			std::vector<FIntPoint> Gone;
			for (TPair<FIntPoint, AForestFloor::FCell>& P : F.Cells)
			{
				const FVector Mid(F.GridOrigin.X + (P.Key.X + 0.5) * F.CellSize, F.GridOrigin.Y + (P.Key.Y + 0.5) * F.CellSize, 0.0);
				if (FVector::DistSquared2D(Mid, Camera) <= Drop2 || FVector::DistSquared2D(Mid, F.FarCentre) <= Drop2) continue;
				for (int32 K = 0; K < P.Value.ByKind.Num(); K++) if (F.ReleaseCellKind(P.Value, K)) AddDirty(K);
				Gone.push_back(P.Key);
			}
			for (const FIntPoint& G : Gone) F.Cells.Remove(G);
		}
		LayAll();
		const int32 MaxKinds = bIncremental ? 8 : 2;
		int32 FrameTouched = 0;
		bool bShadowFrame = false;
		for (int32 N = 0; N < MaxKinds && !DirtyKinds.IsEmpty() && (N < 2 || FrameTouched < 3000); N++)
		{
			const int32 I = DirtyKinds[0];
			const int32 T = F.CommitKind(I);
			FrameTouched += T;
			bShadowFrame |= T > 0 && F.Kinds[I]->bShadow;
			DirtyKinds.V.erase(DirtyKinds.V.begin());
			Check(I);
		}
		const bool bChange = FrameTouched > 0;
		if (bIndoor)
		{
			R.InFrames++; R.InMetres += Moved / 100.0; R.InChangeFrames += bChange; R.InShadowFrames += bShadowFrame; R.InTouched += FrameTouched;
			if (Moved == 0.0) { R.StillFrames++; R.StillChangeFrames += bChange; }
			SinceOut = 0;
			if (Fr % 20 == 0) { int64 Sh = 0; R.InMissing += F.MissingInView(Camera, Sh); R.InChecked++; }
		}
		else
		{
			R.OutFrames++; R.OutMetres += Moved / 100.0; R.OutChangeFrames += bChange; R.OutShadowFrames += bShadowFrame;
			SinceOut++;
			// every frame for the first 3 s out of the door, then every 20th
			if (SinceOut < 90 || Fr % 20 == 0)
			{
				int64 Sh = 0;
				R.OutMissing += F.MissingInView(Camera, Sh);
				R.OutMissingShadow += Sh;
				R.OutChecked++;
			}
		}
	}
	for (auto* K : F.Kinds) delete K;
	for (auto* C : F.Comps) delete C;
	return R;
}

int main(int Argc, char** Argv)
{
	const int32 Metres = Argc > 1 ? std::atoi(Argv[1]) : 1200;
	int32 Bad = 0;
	std::printf("forestfloorsim: a %d m walk, relayout every 6 m, checking every commit against the full layout\n", Metres);
	struct { const char* Name; bool bInc, bSwap, bSnow, bRelay; } Cases[] = {
		{ "full (lyud.ForestFloor.Incremental 0)", false, false, false, false },
		{ "incremental, ordered remove", true, false, false, false },
		{ "incremental, swap remove", true, true, false, false },
		{ "full, near band relaid, snow", false, false, true, true },
		{ "incremental, near band relaid, snow", true, true, true, true },
	};
	for (const auto& C : Cases)
	{
		const FRun R = Walk(C.bInc, C.bSwap, C.bSnow, C.bRelay, Metres, !C.bInc && !C.bSnow);
		const double Steps = (double)std::max<int64>(R.Steps - 1, 1);
		std::printf("%-42s steps %lld: instances touched %.0f a step (max %lld), kinds sent %.1f a step (shadow kinds %.1f, %.0f instances), "
			"render state remade %lld, clears %lld; %lld checks, %lld mismatches\n",
			C.Name, (long long)R.Steps, R.Touched / Steps, (long long)R.MaxTouched, R.KindsSent / Steps, R.ShadowKindsSent / Steps, R.ShadowTouched / Steps,
			(long long)R.Dirty, (long long)R.Clears, (long long)R.Checks, (long long)R.Errors);
		Bad += R.Errors > 0;
	}
	std::printf("indoor walk (lyud.ForestFloor.IndoorHold): 60 m of woods, 59 m inside (a corridor, a turn, the hall, a 5 s stand), 80 m out\n");
	struct { const char* Name; bool bInc; float Hold; bool bSwap; } In[] = {
		{ "full, no hold", false, 0.f, false }, { "incremental, no hold", true, 0.f, false },
		{ "incremental, hold 10 m", true, 10.f, false }, { "incremental, hold 10 m, swap remove", true, 10.f, true },
		{ "full, hold 10 m", false, 10.f, false }, { "incremental, hold 30 m (clamped to 10)", true, 30.f, false },
	};
	for (const auto& C : In)
	{
		const FIndoorRun R = WalkIndoor(C.bInc, C.Hold, C.bSwap);
		std::printf("%-40s inside: %.1f m, relayouts near %lld far %lld, frames sending %lld (%.2f a metre; shadow kinds %lld), %lld instances; "
			"standing %lld frames, %lld sending | out: frames sending %.2f a metre | seen missing: out %lld (shadow %lld) in %lld checks, inside %lld in %lld | %lld checks, %lld mismatches\n",
			C.Name, R.InMetres, (long long)R.InNearSteps, (long long)R.InFarSteps, (long long)R.InChangeFrames, R.InChangeFrames / std::max(R.InMetres, 1.0),
			(long long)R.InShadowFrames, (long long)R.InTouched, (long long)R.StillFrames, (long long)R.StillChangeFrames,
			R.OutChangeFrames / std::max(R.OutMetres, 1.0), (long long)R.OutMissing, (long long)R.OutMissingShadow, (long long)R.OutChecked,
			(long long)R.InMissing, (long long)R.InChecked, (long long)R.Checks, (long long)R.Errors);
		Bad += R.Errors > 0 || R.OutMissing > 0;
	}
	std::printf(Bad ? "FAIL\n" : "OK: the incremental commit shows exactly the full layout's instances after every commit, and nothing within a cull is missing outdoors\n");
	return Bad ? 1 : 0;
}

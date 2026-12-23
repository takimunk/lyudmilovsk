// Headless check of the seabed's incremental commit (docs/underwater.md, lyud.Seabed.Incremental). The tile layout
// (LayTile, TileNear, HabitatAt, GroundZ, the hashes) and the commit (CommitBed, CommitBedFull, ReleaseTile) are
// LyudSeabed.cpp's own, copied out unchanged by extract.py and built against mock.h. The swim around them follows
// ULyudSeabedComponent::TickComponent / Rebuild: a commit on crossing into another tile and when the tide has moved a
// step, the bed's context as Rebuild makes it. Two components swim the same path: one incremental, one laying
// everything again at every commit (lyud.Seabed.Incremental 0). After every commit it checks that the incremental one
// holds exactly the full one's instances (the multiset of transforms per mesh) and that its books are right (instance
// I is the piece that says it is at I), and counts the instances each commit touches either way.
#include "mock.h"
#include <cstring>
#include <set>
#include <string>

bool UInstancedStaticMeshComponent::bSwapRemove = false;
int32 ALyudSea::GCommit = 0;

namespace
{
	ULyudTerrainMask GMask;
	bool GUseMask = true;
	const ULyudTerrainMask* Mask() { return GUseMask ? &GMask : nullptr; }
#include "seabed_extract_ns.inc"
}

class ULyudSeabedComponent
{
public:
#include "seabed_decl.inc"
	float TileSize = 800.f;
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kinds;
	mutable TMap<FVector2D, float> BedCache;
	TMap<FIntPoint, FBedTile> BedTiles;
	TArray<TArray<FBedSlot>> BedSlots;
	FBedCtx BuiltCtx;
	bool bBedBooks = false;
	TArray<TArray<int32>> CommitHoles;
	TArray<TArray<FBedSlot>> CommitEnter;
	TArray<FTransform> CommitXfs;
	TArray<FIntPoint> CommitGone;
	int32 LastRelaid = 0;
	ALyudSea* Owner = nullptr;
	ALyudSea* GetOwner() const { return Owner; }

	static void HabitatAt(double X, double Y, float Depth, float& Sand, float& Stone, float& Weed);
	float GroundZ(double X, double Y, bool& bOk) const;
	static float TileNear(int32 DX, int32 DY, float Tile, float Rad);
	static float FlatTopNow(const ALyudSea& Sea);
	void LayTile(const ALyudSea& Sea, int32 X, int32 Y, float Near, const FBedCtx& Ctx, FBedTile& Out) const;
	int32 CommitBed(const ALyudSea& Sea, const FIntPoint& EyeTile, const FBedCtx& Ctx, bool bIncremental);
	int32 CommitBedFull(const ALyudSea& Sea, const FIntPoint& EyeTile, const FBedCtx& Ctx);
	void ReleaseTile(FBedTile& T);

	explicit ULyudSeabedComponent(ALyudSea* Sea) : Owner(Sea)
	{
		for (int32 M = 0; M < NumKinds * Variants; M++) Kinds.Add(new UInstancedStaticMeshComponent());
	}
	~ULyudSeabedComponent() { for (auto& K : Kinds) delete K.Get(); }
	ULyudSeabedComponent(const ULyudSeabedComponent&) = delete;
	ULyudSeabedComponent& operator=(const ULyudSeabedComponent&) = delete;
};

#include "seabed_extract_fn.inc"

namespace
{
	struct FStats
	{
		int64 Commits = 0, Crossings = 0, Full = 0;
		int64 TouchedInc = 0, TouchedFull = 0, TouchedIncCross = 0, TouchedFullCross = 0;
		int64 RelaidInc = 0, RelaidCross = 0, Tiles = 0, Instances = 0, MaxTouchedInc = 0;
		int64 Dirty = 0, Clears = 0;
		int64 Mismatch = 0, BookErrors = 0;
	};

	/** The full one's instances and the incremental one's, mesh by mesh, as multisets; and the incremental one's books. */
	void Check(const ULyudSeabedComponent& Inc, const ULyudSeabedComponent& Ref, FStats& St, int32 Step)
	{
		for (int32 M = 0; M < Inc.Kinds.Num(); M++)
		{
			std::multiset<decltype(FTransform().Key())> A, B;
			for (const FTransform& X : Inc.Kinds[M]->Inst) A.insert(X.Key());
			for (const FTransform& X : Ref.Kinds[M]->Inst) B.insert(X.Key());
			if (A != B)
			{
				if (St.Mismatch < 10) std::printf("  MISMATCH commit %d mesh %d: incremental %zu, full %zu\n", Step, M, A.size(), B.size());
				St.Mismatch++;
			}
			St.Instances += (int64)B.size();
			if (!Inc.BedSlots.IsValidIndex(M)) continue;
			const TArray<ULyudSeabedComponent::FBedSlot>& Slots = Inc.BedSlots[M];
			if (Slots.Num() != Inc.Kinds[M]->GetInstanceCount()) { St.BookErrors++; continue; }
			for (int32 I = 0; I < Slots.Num(); I++)
			{
				ULyudSeabedComponent::FBedTile* T = const_cast<ULyudSeabedComponent&>(Inc).BedTiles.Find(Slots[I].Tile);
				if (!T || !T->Pieces.IsValidIndex(Slots[I].Piece) || T->Pieces[Slots[I].Piece].Slot != I || T->Pieces[Slots[I].Piece].Mesh != M
					|| !(T->Pieces[Slots[I].Piece].Xf == Inc.Kinds[M]->Inst[I]))
				{
					if (St.BookErrors < 10) std::printf("  BOOKS commit %d mesh %d instance %d\n", Step, M, I);
					St.BookErrors++;
				}
			}
		}
	}

	int32 Run(int32 Crossings, bool bSwap, bool bVerbose)
	{
		UInstancedStaticMeshComponent::bSwapRemove = bSwap;
		ALyudSea Sea;
		ULyudSeabedComponent Inc(&Sea), Ref(&Sea);
		FStats St;
		// a swim: out over the deep bed, along the reefs, in over the eelgrass to the tidal flat and back, turning now
		// and then; sometimes a jump of several tiles (a teleport, a fast boat)
		double X = 52000.0, Y = -6000.0, Heading = 1.2;
		uint32 Rng = bSwap ? 77u : 13u;
		auto Rand = [&Rng]() { Rng = Rng * 1664525u + 1013904223u; return double(Rng >> 8) / 16777216.0; };
		FIntPoint Built(INT32_MIN, INT32_MIN);
		float BuiltTop = 1e9f;
		const float Radius = 4000.f;
		int32 Step = 0;
		Sea.MissingUntil = 12;          // the ground east of here streams in only after the first commits
		Sea.MissingX = 54000.0;
		float Clado = 0.8f;
		uint64 MeshMask = 0;
		for (int32 M = 0; M < ULyudSeabedComponent::NumKinds * ULyudSeabedComponent::Variants; M++)
		{
			if (M / ULyudSeabedComponent::Variants != ULyudSeabedComponent::Jelly) MeshMask |= uint64(1) << M;
		}
		for (int32 Frame = 0; St.Crossings < Crossings; Frame++)
		{
			// 1.2 m/s, a frame of a third of a second
			const double Speed = 40.0;
			Heading += (Rand() - 0.5) * 0.25;
			if (Y > 33000.0) Heading = -1.4 + (Rand() - 0.5);
			if (Y < -9000.0) Heading = 1.4 + (Rand() - 0.5);
			X += std::cos(Heading) * Speed;
			Y += std::sin(Heading) * Speed;
			if (Rand() < 0.002) { X += (Rand() - 0.5) * 6000.0; Y += (Rand() - 0.5) * 6000.0; }
			// the tide: down 4.5 m and up again over the swim, faster than real so the flat's tiles go through many steps
			Sea.TideCm = float(-225.0 - 225.0 * std::cos(Frame * 0.004));
			// the season: Cladophora thins one day; a plant's mesh goes for the winter, comes back
			if (Frame == 3000) Clado = 0.6f;
			if (Frame == 5000) MeshMask &= ~(uint64(1) << (ULyudSeabedComponent::Cladophora * ULyudSeabedComponent::Variants + 1));
			if (Frame == 7000) MeshMask |= uint64(1) << (ULyudSeabedComponent::Cladophora * ULyudSeabedComponent::Variants + 1);
			if (Frame == 9000) GUseMask = false;     // (the other way round from the game, the same rule: the mask changed)
			if (Frame == 9500) GUseMask = true;
			const FIntPoint Tile(FMath::FloorToInt(X / 800.0), FMath::FloorToInt(Y / 800.0));
			const float Top = ULyudSeabedComponent::FlatTopNow(Sea);
			const bool bCross = Tile != Built;
			if (!bCross && Top == BuiltTop) continue;
			// Rebuild's context
			ULyudSeabedComponent::FBedCtx Ctx;
			Ctx.SeaZ = Sea.LowWaterZ();
			Ctx.Dens = 1.f;
			Ctx.Radius = Radius;
			Ctx.CladoNow = Clado;
			Ctx.LettuceNow = 0.9f;
			Ctx.EelNow = 0.95f;
			Ctx.FlatRise = Sea.DatumZ() - Ctx.SeaZ;
			Ctx.FlatTop = Top;
			Ctx.MeshMask = MeshMask;
			Ctx.MaskKey = Mask();
			ALyudSea::GCommit = Step;
			int64 DirtyBefore = 0, ClearsBefore = 0;
			for (auto& K : Inc.Kinds) { DirtyBefore += K->Dirty; ClearsBefore += K->Clears; }
			const bool bWasBooks = Inc.bBedBooks && Inc.BuiltCtx.SameBed(Ctx);
			const int32 TI = Inc.CommitBed(Sea, Tile, Ctx, true);
			const int32 TF = Ref.CommitBed(Sea, Tile, Ctx, false);
			int64 DirtyAfter = 0, ClearsAfter = 0;
			for (auto& K : Inc.Kinds) { DirtyAfter += K->Dirty; ClearsAfter += K->Clears; }
			Check(Inc, Ref, St, Step);
			St.Commits++;
			St.TouchedInc += TI;
			St.TouchedFull += TF;
			St.Tiles += Inc.BedTiles.Num();
			if (!bWasBooks) St.Full++;
			else
			{
				St.RelaidInc += Inc.LastRelaid;
				St.MaxTouchedInc = std::max<int64>(St.MaxTouchedInc, TI);
				St.Dirty += DirtyAfter - DirtyBefore;
				St.Clears += ClearsAfter - ClearsBefore;
			}
			if (bCross && bWasBooks)
			{
				St.Crossings++;
				St.TouchedIncCross += TI;
				St.TouchedFullCross += TF;
				St.RelaidCross += Inc.LastRelaid;
			}
			if (bVerbose) std::printf("commit %4d tile %4d,%4d tide %6.1f %s: tiles %3d laid %3d touched %6d (full %6d)\n", Step, Tile.X, Tile.Y, Sea.TideCm,
				bWasBooks ? "inc " : "FULL", Inc.BedTiles.Num(), Inc.LastRelaid, TI, TF);
			Built = Tile;
			BuiltTop = Top;
			Step++;
		}
		const int64 IncCommits = St.Commits - St.Full;
		std::printf("%s removal: %lld commits (%lld crossings, %lld tide steps, %lld full: first/season/mesh/mask), ~%lld tiles, ~%lld instances in the ring\n",
			bSwap ? "swap   " : "ordered", (long long)St.Commits, (long long)St.Crossings, (long long)(IncCommits - St.Crossings), (long long)St.Full,
			(long long)(St.Tiles / std::max<int64>(St.Commits, 1)), (long long)(St.Instances / std::max<int64>(St.Commits, 1)));
		std::printf("  instances touched per crossing: full %lld -> incremental %lld (max %lld in a commit); tiles laid per crossing %.1f, per tide step %.1f, of %lld\n",
			(long long)(St.TouchedFullCross / std::max<int64>(St.Crossings, 1)), (long long)(St.TouchedIncCross / std::max<int64>(St.Crossings, 1)),
			(long long)St.MaxTouchedInc, double(St.RelaidCross) / double(std::max<int64>(St.Crossings, 1)),
			double(St.RelaidInc - St.RelaidCross) / double(std::max<int64>(IncCommits - St.Crossings, 1)), (long long)(St.Tiles / std::max<int64>(St.Commits, 1)));
		std::printf("  incremental commits: %lld ClearInstances, %lld render states dirtied; mismatches %lld, book errors %lld\n",
			(long long)St.Clears, (long long)St.Dirty, (long long)St.Mismatch, (long long)St.BookErrors);
		return (St.Mismatch || St.BookErrors || St.Clears || St.Dirty) ? 1 : 0;
	}
}

int main(int argc, char** argv)
{
	int32 Crossings = 600;
	bool bVerbose = false;
	for (int32 A = 1; A < argc; A++)
	{
		if (!std::strcmp(argv[A], "-v")) bVerbose = true;
		else Crossings = std::atoi(argv[A]);
	}
	int32 Fail = 0;
	Fail |= Run(Crossings, false, bVerbose);
	Fail |= Run(Crossings, true, bVerbose);
	std::printf(Fail ? "FAIL\n" : "OK: the incremental seabed holds what the full layout lays, after every commit\n");
	return Fail;
}

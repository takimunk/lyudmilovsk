// The town dressed for a holiday and its summer air (Festival/LyudFestivalTown.h, docs/festivals.md): pennant strings
// across the lanes, kites over the beach, the poplars and their fluff.
#include "Festival/LyudFestivalTown.h"

#include "FestivalParts.h"
#include "../Transport/LyudMeshKit.h"
#include "../World/LyudJsonCache.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dev/LyudDev.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralPlant.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/LyudSky.h"
#include "Weather/LyudWeather.h"
#include "Weather/LyudWind.h"

static TAutoConsoleVariable<int32> CVarFluff(TEXT("lyud.Fluff"), 1,
	TEXT("The poplars' fluff in early summer (ULyudPoplarFluffSubsystem): 1 on, 0 off."));
static TAutoConsoleVariable<float> CVarFluffAmount(TEXT("lyud.Fluff.Amount"), -1.f,
	TEXT("Forces how much poplar fluff is in the air, 0..1 (negative: by the season, the weather and the poplars near)."));
static TAutoConsoleVariable<float> CVarFluffLying(TEXT("lyud.Fluff.Lying"), 1.f,
	TEXT("How many of the poplar fluff's drifts along the kerbs and the walls' feet are laid in June, 0..1 (0: none; scalability: 0 at Low)."),
	ECVF_Scalability);
static TAutoConsoleVariable<float> CVarFluffLyingAmount(TEXT("lyud.Fluff.LyingAmount"), -1.f,
	TEXT("Forces how much fluff lies in the drifts, 0..1 (negative: what has fallen this June and not been rained flat)."));
static TAutoConsoleVariable<int32> CVarTownPoplars(TEXT("lyud.Fluff.Poplars"), 1,
	TEXT("1: the town's own black poplars are planted when the map starts (Content/City/poplars.json); 0 not."));


namespace
{
	const TCHAR* TownFluffPath = TEXT("/Game/Festival/M_PoplarFluff.M_PoplarFluff");
	const TCHAR* TownPaintPath = TEXT("/Game/Transport/Materials/M_TR_Paint.M_TR_Paint");
	// the fluff's box round the camera, cm (its side divides the 4096 m the wind's drift wraps at): 32 m keeps the tufts
	// thick enough to read as a summer's fluff, not a stray speck now and then
	constexpr float FluffBoxXY = 3200.f, FluffBoxZ = 1600.f;
	// the fluff's own drift wraps at this many boxes (the material moves every tuft by it alike: a whole number of
	// boxes is no move at all)
	constexpr double FluffDriftWrapBoxes = 64.0;
	const TCHAR* TownFluffLyingPath = TEXT("/Game/Festival/M_PoplarFluffLying.M_PoplarFluffLying");
	// the drifts: laid on the lines within this reach of the camera, looked at again once it has gone FluffLayAgainCm,
	// a clump every FluffLyingStepCm along a line. A line is laid in blocks of FluffLyingBlockClumps clumps (~5.4 m)
	// into a fixed pool of FluffLyingPoolBlocks blocks (the busiest spot in town wants ~90 within reach), only the
	// blocks that came within reach written, FluffLyingBlocksPerFrame a frame
	constexpr double FluffLyingReachCm = 5500.0, FluffLayAgainCm = 600.0;
	constexpr float FluffLyingStepCm = 34.f;
	constexpr int32 FluffLyingBlockClumps = 16, FluffLyingPoolBlocks = 128, FluffLyingBlocksPerFrame = 6;
	/** A fixed random 0..1 for clump K of line L, draw D (the same clump every time it is laid). */
	float FluffLyingRand(int32 L, int32 K, uint32 D)
	{
		uint32 H = uint32(L) * 0x9E3779B1u ^ uint32(K) * 0x85EBCA77u ^ (D + 1u) * 0xC2B2AE3Du;
		H ^= H >> 16; H *= 0x7feb352du; H ^= H >> 15; H *= 0x846ca68bu; H ^= H >> 16;
		return float(H & 0xffffffu) / 16777216.f;
	}
	// m/s: the least wind the kites get on the beach (a sea breeze, onshore when the day is calm)
	constexpr float KiteBreeze = 3.5f;

	TSharedPtr<FJsonObject> TownJson(const FString& ContentFile)
	{
		FString Text;
		TSharedPtr<FJsonObject> Doc;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / ContentFile)) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc))
		{
			return nullptr;
		}
		return Doc;
	}

	/** A point of the plan's JSON: [x, y, z] numbers, times Scale. */
	bool TownPoint(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, FVector& Out, double Scale = 1.0)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O.IsValid() || !O->TryGetArrayField(Field, A) || A->Num() < 2)
		{
			return false;
		}
		Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), A->Num() > 2 ? (*A)[2]->AsNumber() : 0.0) * Scale;
		return true;
	}

	/** One string of pennants from A to B into a chunk's cloth and rope. */
	void TownPennantString(FLyudCloth& Cloth, FLyudMeshKit& Rope, const FVector& A, const FVector& B, float SagShare, uint32& Rng, int32& OutPennants)
	{
		const float Len = float(FVector::Dist(A, B));
		if (Len < 150.f)
		{
			return;
		}
		const float Sag = FMath::Min(Len * SagShare, 160.f);
		const int32 N = FMath::Clamp(FMath::CeilToInt(Len / 220.f), 4, 10);
		FVector Prev = A;
		for (int32 I = 1; I <= N; I++)
		{
			const FVector P = LyudFestParts::Hang(A, B, Sag, float(I) / N);
			Rope.Rod(TEXT("rope"), Prev, P, 0.7f, 3, false, false);
			Prev = P;
		}
		// a pennant every 46 cm, 26 wide and 36 long, colours in a run that starts anywhere
		const int32 NF = FMath::FloorToInt(Len / 46.f);
		const int32 First = int32(LyudFestParts::Rand01(Rng) * 6.f);
		for (int32 I = 1; I < NF; I++)
		{
			const float T0 = (I - 0.28f) / NF, T1 = (I + 0.28f) / NF;
			const FVector P0 = LyudFestParts::Hang(A, B, Sag, T0), P1 = LyudFestParts::Hang(A, B, Sag, T1);
			const FVector Tip = (P0 + P1) * 0.5 - FVector(0.f, 0.f, 36.f);
			Cloth.Pennant(P0, P1, Tip, LyudFestParts::ClothPalette[(First + I) % UE_ARRAY_COUNT(LyudFestParts::ClothPalette)], LyudFestParts::Rand01(Rng));
			OutPennants++;
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// the town's pennant strings

ALyudStreetBunting::ALyudStreetBunting()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALyudStreetBunting::Build(uint32 Seed)
{
	const double T0 = FPlatformTime::Seconds();
	// shared with the city windows, the fishing places, the festivals and the dev panel: parsed once a run, read-only
	const TSharedPtr<FJsonObject> Plan = LyudJsonCache::Get(TEXT("City/city_plan.json"));
	if (!Plan.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Festivals: no city plan, no street bunting"));
		return;
	}
	const double FaceY = Plan->HasField(TEXT("portal_face_y")) ? Plan->GetNumberField(TEXT("portal_face_y")) : 790.0;
	auto ToUE = [FaceY](double X, double Y, double Z) { return FVector(X * 100.0, FaceY + Y * 100.0, Z * 100.0); };
	uint32 Rng = Seed | 1u;

	TMap<FString, double> TerraceZ;
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Plan->TryGetArrayField(TEXT("terraces"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (O.IsValid())
			{
				TerraceZ.Add(O->GetStringField(TEXT("id")), O->GetNumberField(TEXT("z")));
			}
		}
	}
	// the walls' faces (map metres, south to north) and the terraces they stand between
	struct FWall { TArray<FVector2D> Line; double Lower = 0.0, Upper = 0.0; };
	TMap<FString, FWall> Walls;
	if (Plan->TryGetArrayField(TEXT("walls"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Line = nullptr;
			if (!O.IsValid() || !O->TryGetArrayField(TEXT("line"), Line))
			{
				continue;
			}
			FWall W;
			W.Lower = TerraceZ.FindRef(O->GetStringField(TEXT("below")));
			W.Upper = TerraceZ.FindRef(O->GetStringField(TEXT("above")));
			for (const TSharedPtr<FJsonValue>& P : *Line)
			{
				const TArray<TSharedPtr<FJsonValue>>& Xy = P->AsArray();
				if (Xy.Num() >= 2)
				{
					W.Line.Add(FVector2D(Xy[0]->AsNumber(), Xy[1]->AsNumber()));
				}
			}
			if (W.Line.Num() >= 2)
			{
				Walls.Add(O->GetStringField(TEXT("id")), MoveTemp(W));
			}
		}
	}
	// the nearest point of a wall's face to a map point
	auto Nearest = [](const FWall& W, const FVector2D& P, double& OutDist) -> FVector2D
	{
		FVector2D Best = W.Line[0];
		OutDist = TNumericLimits<double>::Max();
		for (int32 I = 0; I + 1 < W.Line.Num(); I++)
		{
			const FVector2D Q = FMath::ClosestPointOnSegment2D(P, W.Line[I], W.Line[I + 1]);
			const double D = FVector2D::Distance(P, Q);
			if (D < OutDist)
			{
				OutDist = D;
				Best = Q;
			}
		}
		return Best;
	};

	// chunks along the coast, a cloth and a rope mesh each
	struct FChunk { FLyudCloth Cloth; FLyudMeshKit Rope; };
	TMap<int32, FChunk> Chunks;
	auto ChunkAt = [&Chunks](const FVector& A, const FVector& B, int32 Row) -> FChunk&
	{
		return Chunks.FindOrAdd(Row * 1000 + FMath::FloorToInt32((A.Y + B.Y) * 0.5 / 18000.0));
	};
	auto String = [&](const FVector& A, const FVector& B, float SagShare, int32 Row)
	{
		FChunk& C = ChunkAt(A, B, Row);
		TownPennantString(C.Cloth, C.Rope, A, B, SagShare, Rng, Pennants);
		Strings++;
	};

	// 1. the lanes at the foot of W2..W5: lamp head -> a short mast on the parapet half way to the next lamp -> its head
	struct FLamp { FVector2D Foot; FVector Head; };
	TMap<FString, TArray<FLamp>> Lamps;
	if (Plan->TryGetArrayField(TEXT("lamps"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FVector Foot, Head;
			if (O.IsValid() && TownPoint(O, TEXT("foot"), Foot) && TownPoint(O, TEXT("head_ue"), Head))
			{
				Lamps.FindOrAdd(O->GetStringField(TEXT("wall"))).Add({ FVector2D(Foot.X, Foot.Y), Head });
			}
		}
	}
	int32 Row = 0;
	for (auto& It : Lamps)
	{
		Row++;
		const FWall* W = Walls.Find(It.Key);
		if (!W)
		{
			continue;
		}
		TArray<FLamp>& L = It.Value;
		L.Sort([](const FLamp& A, const FLamp& B) { return A.Foot.Y < B.Foot.Y; });
		for (int32 I = 0; I + 1 < L.Num(); I++)
		{
			const double Gap = FVector2D::Distance(L[I].Foot, L[I + 1].Foot);
			if (Gap > 48.0 || Gap < 6.0)
			{
				continue;       // a grand stair or the Cascade between them
			}
			double Dist = 0.0;
			const FVector2D Face = Nearest(*W, (L[I].Foot + L[I + 1].Foot) * 0.5, Dist);
			if (Dist < 3.0 || Dist > 18.0)
			{
				continue;
			}
			// the mast: 0.8 m of pipe on the parapet's top (1.05 m over the upper terrace)
			const FVector Base = ToUE(Face.X, Face.Y, W->Upper + 1.05);
			const FVector Top = Base + FVector(0.f, 0.f, 80.f);
			ChunkAt(Top, Top, Row).Rope.Rod(TEXT("rope"), Base - FVector(0.f, 0.f, 6.f), Top + FVector(0.f, 0.f, 4.f), 2.2f, 5, true, false);
			// the lamp's head carries the light: the strings tie on a hand under it
			const FVector HeadA = L[I].Head - FVector(0.f, 0.f, 22.f), HeadB = L[I + 1].Head - FVector(0.f, 0.f, 22.f);
			String(HeadA, Top, 0.05f, Row);
			String(Top, HeadB, 0.05f, Row);
		}
	}

	// 2. the promenade's arcade: swags along W1's top rail, bay after bay
	if (const FWall* W1 = Walls.Find(TEXT("W1")))
	{
		Row++;
		for (int32 I = 0; I + 1 < W1->Line.Num(); I++)
		{
			const FVector2D A = W1->Line[I], B = W1->Line[I + 1];
			// the face looks to the sea (+X): hung a hand in front of it, at the rail's height
			const FVector Pa = ToUE(A.X + 0.18, A.Y, W1->Upper + 1.0), Pb = ToUE(B.X + 0.18, B.Y, W1->Upper + 1.0);
			String(Pa, Pb, 0.07f, Row);
		}
	}

	// 3. between neighbouring houses of a terrace: found by looking from half way between two plots for each one's wall
	struct FPlot { FVector At; FString Terrace; };
	TArray<FPlot> Plots;
	if (Plan->TryGetArrayField(TEXT("plots"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FVector At;
			FString Building;
			if (O.IsValid() && O->TryGetStringField(TEXT("building"), Building) && !Building.IsEmpty() && TownPoint(O, TEXT("ue"), At))
			{
				Plots.Add({ At, O->GetStringField(TEXT("terrace")) });
			}
		}
	}
	Row++;
	UWorld* World = GetWorld();
	FCollisionQueryParams Q(TEXT("StreetBunting"), false, this);
	int32 Between = 0;
	for (int32 I = 0; I < Plots.Num() && World; I++)
	{
		for (int32 J = I + 1; J < Plots.Num(); J++)
		{
			const double D = FVector::Dist2D(Plots[I].At, Plots[J].At);
			if (Plots[I].Terrace != Plots[J].Terrace || D > 14000.0 || D < 1500.0)
			{
				continue;
			}
			const double Z = Plots[I].At.Z + 720.0;
			const FVector A(Plots[I].At.X, Plots[I].At.Y, Z), B(Plots[J].At.X, Plots[J].At.Y, Z);
			const FVector Mid = (A + B) * 0.5;
			FHitResult Ha, Hb, Clear;
			if (!World->LineTraceSingleByChannel(Ha, Mid, A, ECC_WorldStatic, Q) || !World->LineTraceSingleByChannel(Hb, Mid, B, ECC_WorldStatic, Q))
			{
				continue;
			}
			// walls only (not a roof's slope or the ground), with open air from one to the other
			if (Ha.bStartPenetrating || Hb.bStartPenetrating || FMath::Abs(Ha.ImpactNormal.Z) > 0.5f || FMath::Abs(Hb.ImpactNormal.Z) > 0.5f)
			{
				continue;
			}
			const FVector Pa = Ha.ImpactPoint + Ha.ImpactNormal * 6.f, Pb = Hb.ImpactPoint + Hb.ImpactNormal * 6.f;
			const double Span = FVector::Dist(Pa, Pb);
			if (Span < 600.0 || Span > 7000.0 || World->LineTraceSingleByChannel(Clear, Pa + (Pb - Pa).GetSafeNormal() * 30.f, Pb, ECC_WorldStatic, Q))
			{
				continue;
			}
			String(Pa, Pb, 0.06f, Row);
			Between++;
		}
	}

	// the meshes
	ClothMat = LyudFestParts::LoadCloth();
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TownPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	RopeMat = UMaterialInstanceDynamic::Create(Paint ? Paint : LoadObject<UMaterialInterface>(nullptr, LyudFestParts::BasicPath), this);
	RopeMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.05f));
	RopeMat->SetScalarParameterValue(TEXT("Roughness"), 0.7f);
	int32 Tris = 0;
	for (auto& It : Chunks)
	{
		FChunk& C = It.Value;
		if (!C.Cloth.IsEmpty())
		{
			const FName Name(*FString::Printf(TEXT("StreetPennants_%d"), It.Key));
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
			Comp->SetStaticMesh(C.Cloth.Build(this, Name));
			Comp->SetMaterial(0, ClothMat);
			Comp->SetMobility(EComponentMobility::Static);
			LyudFestParts::ClothComponent(Comp, 45000.f);
			Comp->SetupAttachment(RootComponent);
			Comp->RegisterComponent();
			AddInstanceComponent(Comp);
			Tris += C.Cloth.NumTriangles();
		}
		if (!C.Rope.IsEmpty())
		{
			const FName Name(*FString::Printf(TEXT("StreetRopes_%d"), It.Key));
			TArray<FName> Slots;
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
			Comp->SetStaticMesh(C.Rope.Build(this, Name, Slots));
			for (int32 S = 0; S < Slots.Num(); S++)
			{
				Comp->SetMaterial(S, RopeMat);
			}
			Comp->SetMobility(EComponentMobility::Static);
			LyudFestParts::ClothComponent(Comp, 20000.f);
			Comp->SetupAttachment(RootComponent);
			Comp->RegisterComponent();
			AddInstanceComponent(Comp);
			Tris += C.Rope.NumTriangles();
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Festivals: street bunting, %d strings (%d between houses), %d pennants, %d triangles in %d chunks, %.0f ms"),
		Strings, Between, Pennants, Tris, Chunks.Num(), (FPlatformTime::Seconds() - T0) * 1000.0);
}

// ---------------------------------------------------------------------------------------------------------------------
// kites

ALyudKites::ALyudKites()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALyudKites::Setup(const FVector& At, const FVector& InSeaDir, float Radius, double InEndsAt)
{
	EndsAt = InEndsAt;
	SeaDir = InSeaDir.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(1.0, 0.0, 0.0));
	ClothMat = LyudFestParts::LoadCloth();
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TownPaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	LineMat = UMaterialInstanceDynamic::Create(Paint ? Paint : LoadObject<UMaterialInterface>(nullptr, LyudFestParts::BasicPath), this);
	LineMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.8f, 0.8f, 0.78f));
	{
		// the line: a thin rod one metre long along X, stretched to each kite
		FLyudMeshKit K;
		K.Rod(TEXT("line"), FVector::ZeroVector, FVector(100.f, 0.f, 0.f), 0.5f, 3, false, false);
		TArray<FName> Slots;
		LineMesh = K.Build(this, TEXT("KiteLine"), Slots);
	}
	// three shapes: a diamond with a long tail, a delta with two streamers, a box of two bands. Built facing -X (the
	// kite's face looks down its line), Z up the kite
	for (int32 Shape = 0; Shape < 3; Shape++)
	{
		for (int32 Tint = 0; Tint < 2; Tint++)
		{
			FLyudCloth M;
			const FLinearColor C0 = LyudFestParts::ClothPalette[(Shape * 2 + Tint) % UE_ARRAY_COUNT(LyudFestParts::ClothPalette)];
			const FLinearColor C1 = LyudFestParts::ClothPalette[(Shape * 2 + Tint + 3) % UE_ARRAY_COUNT(LyudFestParts::ClothPalette)];
			const FVector N(-1.f, 0.f, 0.3f);
			auto V = [&M, &N](const FVector& P, const FLinearColor& C, float Flutter)
			{
				return M.Vert(P, N, { FVector2f(0.5f, 0.3f), FVector2f(0.f, Flutter), FVector2f::ZeroVector, FVector2f(C.R, C.G), FVector2f(C.B, 0.f) });
			};
			if (Shape == 0)
			{
				const int32 T = V(FVector(0.f, 0.f, 60.f), C0, 0.f), L = V(FVector(0.f, -45.f, 15.f), C0, 2.f), R = V(FVector(0.f, 45.f, 15.f), C0, 2.f);
				const int32 B = V(FVector(0.f, 0.f, -70.f), C1, 1.f), L2 = V(FVector(0.f, -45.f, 15.f), C1, 2.f), R2 = V(FVector(0.f, 45.f, 15.f), C1, 2.f);
				M.Tri(T, L, R);
				M.Tri(L2, B, R2);
				M.Ribbon(FVector(0.f, 0.f, -70.f), 320.f, 7.f, C0, 0.1f, 8);
			}
			else if (Shape == 1)
			{
				const int32 Nose = V(FVector(0.f, 0.f, 55.f), C0, 0.f), L = V(FVector(8.f, -95.f, -35.f), C0, 5.f), R = V(FVector(8.f, 95.f, -35.f), C0, 5.f);
				const int32 Keel = V(FVector(0.f, 0.f, -30.f), C1, 1.f), Nose2 = V(FVector(0.f, 0.f, 55.f), C1, 0.f);
				M.Tri(Nose, L, Keel);
				M.Tri(Nose2, Keel, R);
				M.Ribbon(FVector(6.f, -80.f, -35.f), 180.f, 5.f, C1, 0.4f, 5);
				M.Ribbon(FVector(6.f, 80.f, -35.f), 180.f, 5.f, C1, 0.7f, 5);
			}
			else
			{
				for (const float Z : { 30.f, -45.f })
				{
					const FLinearColor& C = Z > 0.f ? C0 : C1;
					const FVector P[4] = { FVector(-22.f, -22.f, 0.f), FVector(22.f, -22.f, 0.f), FVector(22.f, 22.f, 0.f), FVector(-22.f, 22.f, 0.f) };
					for (int32 S = 0; S < 4; S++)
					{
						const FVector A = P[S], Bq = P[(S + 1) % 4];
						const int32 A0 = V(A + FVector(0.f, 0.f, Z), C, 0.f), B0 = V(Bq + FVector(0.f, 0.f, Z), C, 0.f);
						const int32 B1 = V(Bq + FVector(0.f, 0.f, Z + 28.f), C, 0.f), A1 = V(A + FVector(0.f, 0.f, Z + 28.f), C, 0.f);
						M.Quad(A0, B0, B1, A1);
					}
				}
				M.Ribbon(FVector(0.f, 0.f, -45.f), 140.f, 6.f, C0, 0.6f, 4);
			}
			Meshes.Add(M.Build(this, *FString::Printf(TEXT("Kite_%d_%d"), Shape, Tint)));
		}
	}
	// the fliers stand along the beach, a little apart; the people's life brings the crowd, the kites fly by themselves
	uint32 Rng = GetTypeHash(At) | 1u;
	const FVector Along = FVector::CrossProduct(FVector::UpVector, SeaDir).GetSafeNormal();
	const int32 Count = 12;
	FCollisionQueryParams Q(TEXT("Kites"), false, this);
	for (int32 I = 0; I < Count; I++)
	{
		FKite K;
		FVector P = At + Along * ((I - (Count - 1) * 0.5f) * FMath::Max(Radius, 1500.f) * 0.22f + (LyudFestParts::Rand01(Rng) - 0.5f) * 300.f) + SeaDir * (LyudFestParts::Rand01(Rng) - 0.3f) * 700.f;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0.f, 0.f, 1500.f), P - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
		{
			P = Hit.ImpactPoint;
		}
		K.Hand = P + FVector(0.f, 0.f, 140.f);
		K.Line = 2600.f + LyudFestParts::Rand01(Rng) * 3800.f;
		K.Phase = LyudFestParts::Rand01(Rng) * 6.28f;
		K.At = K.Hand;
		Kites.Add(K);
		UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(this);
		Body->SetStaticMesh(Meshes[I % Meshes.Num()]);
		Body->SetMaterial(0, ClothMat);
		Body->SetMobility(EComponentMobility::Movable);
		LyudFestParts::ClothComponent(Body, 80000.f);
		Body->WorldPositionOffsetDisableDistance = 30000;
		Body->SetWorldScale3D(FVector(1.6f));
		Body->SetBoundsScale(3.f);      // its tail streams out of the mesh's own box
		Body->SetupAttachment(RootComponent);
		Body->RegisterComponent();
		Body->SetVisibility(false);
		Bodies.Add(Body);
		UStaticMeshComponent* Ln = NewObject<UStaticMeshComponent>(this);
		Ln->SetStaticMesh(LineMesh);
		Ln->SetMaterial(0, LineMat);
		Ln->SetMobility(EComponentMobility::Movable);
		LyudFestParts::ClothComponent(Ln, 12000.f);
		Ln->SetupAttachment(RootComponent);
		Ln->RegisterComponent();
		Ln->SetVisibility(false);
		Lines.Add(Ln);
	}
}

void ALyudKites::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	Clock += DeltaTime;
	const double Now = (UGameCalendar::NowIn(World) - FDateTime(2000, 1, 1)).GetTotalSeconds();
	const bool bFlying = EndsAt > Now;
	// far from the camera a couple of moves a second are enough
	if (!PlayerCam.IsValid())
	{
		PlayerCam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	}
	if (const APlayerCameraManager* Cam = PlayerCam.Get(); Cam && Kites.Num() > 0)
	{
		const bool bFar = FVector::DistSquared(Cam->GetCameraLocation(), Kites[0].Hand) > FMath::Square(60000.0);
		// (set on a change only: each call takes the tick out of the tick manager's lists and schedules it again)
		const float WantInterval = bFar ? 0.5f : 0.f;
		if (PrimaryActorTick.TickInterval != WantInterval)
		{
			SetActorTickInterval(WantInterval);
		}
	}
	const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(World);
	bool bAnyUp = false;
	for (int32 I = 0; I < Kites.Num(); I++)
	{
		FKite& K = Kites[I];
		FVector Air(0.0, 4.0, 0.0);
		float Speed = 4.f, Gust = 1.f;
		if (Wind)
		{
			const FLyudWindSample S = Wind->GetWindAt(K.Hand, 25.f, false);
			Air = S.Velocity;
			Speed = S.Speed;
			Gust = S.Gust;
		}
		// a fair afternoon on the beach has its sea breeze even when the day's wind is calm: the kites need it
		if (Speed < KiteBreeze)
		{
			Air = Speed > 0.5f ? Air.GetSafeNormal() * KiteBreeze : -SeaDir * KiteBreeze;
			Speed = KiteBreeze;
		}
		// under 2 m/s nothing stays up; the fliers pull them in when the hour is over
		const float Want = (bFlying && Speed > 2.f) ? 1.f : 0.f;
		K.Up = FMath::FInterpConstantTo(K.Up, Want, DeltaTime, Want > K.Up ? 0.12f : 0.2f);
		bAnyUp |= K.Up > 0.01f;
		const FVector Down = Air.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Down);
		// a kite stands the higher the harder it blows, weaves a slow figure of eight and nods in the gusts
		const float Elev = FMath::DegreesToRadians(FMath::Clamp(28.f + 4.5f * Speed, 30.f, 68.f) + 6.f * (Gust - 1.f) + 4.f * FMath::Sin(Clock * 0.9f + K.Phase * 2.f));
		const float Weave = FMath::Sin(Clock * 0.45f + K.Phase) * 0.16f;
		const float Out = K.Line * FMath::Max(K.Up, 0.02f);
		const FVector Dir = (Down * FMath::Cos(Elev) + Side * Weave + FVector::UpVector * FMath::Sin(Elev) * FMath::Lerp(0.15f, 1.f, K.Up)).GetSafeNormal();
		const FVector Goal = K.Hand + Dir * Out;
		K.At = FMath::VInterpTo(K.At, Goal, DeltaTime, 1.6f);
		const bool bShow = K.Up > 0.01f;
		Bodies[I]->SetVisibility(bShow);
		Lines[I]->SetVisibility(bShow);
		if (!bShow)
		{
			continue;
		}
		// its face down the line, leaning with the weave
		const FVector ToHand = (K.Hand - K.At).GetSafeNormal();
		FRotator Rot = FRotationMatrix::MakeFromXZ(-ToHand, FVector::UpVector).Rotator();
		Rot.Roll += Weave * 120.f;
		Bodies[I]->SetWorldLocationAndRotation(K.At, Rot);
		const float Len = float(FVector::Dist(K.Hand, K.At));
		Lines[I]->SetWorldTransform(FTransform((K.At - K.Hand).Rotation(), K.Hand, FVector(Len / 100.f, 1.f, 1.f)));
	}
	if (!bFlying && !bAnyUp && GetLifeSpan() <= 0.f)
	{
		SetLifeSpan(1.f);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// poplar fluff

ULyudPoplarFluffSubsystem* ULyudPoplarFluffSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudPoplarFluffSubsystem>() : nullptr;
}

bool ULyudPoplarFluffSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudPoplarFluffSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudPoplarFluffSubsystem, STATGROUP_Tickables);
}

float ULyudPoplarFluffSubsystem::SeasonAt(float DayOfYear)
{
	// the female poplars' seed down: from the last days of May, thick through the first three weeks of June, gone by July
	const float In = FMath::SmoothStep(146.f, 156.f, DayOfYear);
	const float Out = 1.f - FMath::SmoothStep(172.f, 184.f, DayOfYear);
	return In * Out;
}

void ULyudPoplarFluffSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarFluff.GetValueOnGameThread() == 0 || !InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")))
	{
		return;
	}
	bRunning = true;
	if (CVarTownPoplars.GetValueOnGameThread() != 0)
	{
		PlantTownPoplars(InWorld);
	}
}

void ULyudPoplarFluffSubsystem::Deinitialize()
{
	bRunning = false;
	if (IsValid(Holder))
	{
		Holder->Destroy();
	}
	if (IsValid(TownPoplars))
	{
		TownPoplars->Destroy();
	}
	if (IsValid(LyingHolder))
	{
		LyingHolder->Destroy();
	}
	LyingHolder = nullptr;
	Lying = nullptr;
	LyingMat = nullptr;
	Holder = nullptr;
	Tufts = nullptr;
	TuftMat = nullptr;
	TownPoplars = nullptr;
	Super::Deinitialize();
}

void ULyudPoplarFluffSubsystem::PlantTownPoplars(UWorld& World)
{
	// the town's own poplars (tools/town_poplars.py): one forest of hand-placed trees, like the public spaces' (shared
	// bakes, live plants only up close)
	const TSharedPtr<FJsonObject> Doc = TownJson(TEXT("City/poplars.json"));
	const TArray<TSharedPtr<FJsonValue>>* Trees = nullptr;
	if (!Doc.IsValid() || !Doc->TryGetArrayField(TEXT("trees"), Trees) || Trees->Num() == 0)
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	SP.bDeferConstruction = true;
	// a stable name: forests' picked fruit is saved under their names
	SP.Name = TEXT("LyudTownPoplars");
	SP.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	AProceduralForest* F = World.SpawnActor<AProceduralForest>(AProceduralForest::StaticClass(), FTransform(), SP);
	if (!F)
	{
		return;
	}
	F->bSnapToGround = false;
	F->Mix.Reset();
	F->Variants = 3;
	for (const TSharedPtr<FJsonValue>& V : *Trees)
	{
		const TSharedPtr<FJsonObject> T = V->AsObject();
		FVector At;
		if (T.IsValid() && TownPoint(T, TEXT("at"), At))
		{
			F->AddTree(FName(*T->GetStringField(TEXT("species"))), At, T->GetNumberField(TEXT("age")), (int32)T->GetNumberField(TEXT("variant")),
				T->GetNumberField(TEXT("yaw")), 1.f);
		}
	}
	F->Tags.Add(TEXT("City"));
	F->FinishSpawning(FTransform());
	TownPoplars = F;
	UE_LOG(LogTemp, Display, TEXT("Fluff: %d town poplars planted"), F->NumTrees());
}

void ULyudPoplarFluffSubsystem::FindPoplars()
{
	Poplars.Reset();
	UWorld* World = GetWorld();
	// a species' name is looked at once, not once a tree (the forests hold some hundred thousand)
	TMap<FName, bool> IsPoplar;
	for (TActorIterator<AProceduralForest> It(World); It; ++It)
	{
		It->ForEachTree([this, &IsPoplar](FName Species, const FTransform& Xf, float Age)
		{
			if (Age <= 8.f)
			{
				return;
			}
			const bool* Known = IsPoplar.Find(Species);
			if (Known ? *Known : IsPoplar.Add(Species, Species.ToString().Contains(TEXT("Poplar"))))
			{
				Poplars.Add(FVector2D(Xf.GetLocation()));
			}
		});
	}
	for (TActorIterator<AProceduralPlant> It(World); It; ++It)
	{
		if (It->Species.ToString().Contains(TEXT("Poplar")))
		{
			Poplars.Add(FVector2D(It->GetActorLocation()));
		}
	}
}

void ULyudPoplarFluffSubsystem::MakeMesh()
{
	bMeshTried = true;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TownFluffPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mat)
	{
		UE_LOG(LogTemp, Warning, TEXT("Fluff: %s is missing, no poplar fluff (run make_festival_materials.py)"), TownFluffPath);
		return;
	}
	// the tufts: their places in the box are seeds for the material; the vertices themselves stand spread over the box so
	// the component's bounds are the box's
	const FVector Box(FluffBoxXY, FluffBoxXY, FluffBoxZ);
	const int32 Count = 4200;
	FLyudPartMesh M;
	uint32 Rng = 20260613u;
	for (int32 I = 0; I < Count; I++)
	{
		const FVector Seed3(LyudFestParts::Rand01(Rng), LyudFestParts::Rand01(Rng), LyudFestParts::Rand01(Rng));
		// most are small, a few are clumps
		const float Size = LyudFestParts::Rand01(Rng) < 0.08f ? 5.f + 3.f * LyudFestParts::Rand01(Rng) : 1.5f + 2.2f * LyudFestParts::Rand01(Rng);
		const float Phase = LyudFestParts::Rand01(Rng), Threshold = (I + LyudFestParts::Rand01(Rng)) / Count;
		const FVector P = (Seed3 - FVector(0.5)) * Box;
		int32 Corner[4];
		const FVector2f Cs[4] = { FVector2f(-1.f, -1.f), FVector2f(1.f, -1.f), FVector2f(1.f, 1.f), FVector2f(-1.f, 1.f) };
		for (int32 K = 0; K < 4; K++)
		{
			Corner[K] = M.Vert(P, FVector::UpVector, { Cs[K], FVector2f(Seed3.X, Seed3.Y), FVector2f(Seed3.Z, Size), FVector2f(Phase, Threshold) });
		}
		M.Quad(Corner[0], Corner[1], Corner[2], Corner[3]);
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	if (!Holder)
	{
		return;
	}
	Tufts = NewObject<UStaticMeshComponent>(Holder, TEXT("PoplarFluff"));
	Holder->SetRootComponent(Tufts);
	Tufts->SetStaticMesh(M.Build(Holder, TEXT("PoplarFluff")));
	TuftMat = UMaterialInstanceDynamic::Create(Mat, Holder);
	Tufts->SetMaterial(0, TuftMat);
	Tufts->SetMobility(EComponentMobility::Movable);
	LyudFestParts::ClothComponent(Tufts, 0.f);
	Tufts->WorldPositionOffsetDisableDistance = 0;
	Tufts->SetBoundsScale(1.3f);
	Tufts->RegisterComponent();
	Tufts->SetVisibility(false);
}

void ULyudPoplarFluffSubsystem::UpdateAmount()
{
	UWorld* World = GetWorld();
	const float Forced = CVarFluffAmount.GetValueOnGameThread();
	const float ForcedLying = CVarFluffLyingAmount.GetValueOnGameThread();
	const float Day = UGameCalendar::DayOfYear(UGameCalendar::NowIn(World));
	Season = SeasonAt(Day);
	// what has fallen: it gathers from the first days of the shedding and lies on a fortnight after the last tuft flew
	const float LyingSeason = FMath::SmoothStep(149.f, 163.f, Day) * (1.f - FMath::SmoothStep(180.f, 195.f, Day));
	if (Forced < 0.f && Season <= 0.f && ForcedLying < 0.f && LyingSeason <= 0.f)
	{
		Target = 0.f;
		LyingTarget = 0.f;
		return;
	}
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(World, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
	// how near the poplars are: full within 40 m of one, a few tufts a third of a kilometre off, none a kilometre away
	double Best = TNumericLimits<double>::Max();
	const FVector2D Eye2(Eye);
	for (const FVector2D& P : Poplars)
	{
		Best = FMath::Min(Best, FVector2D::DistSquared(P, Eye2));
	}
	const float Dist = Poplars.Num() > 0 ? float(FMath::Sqrt(Best)) : 1e9f;
	Near = FMath::Lerp(1.f, 0.14f, FMath::SmoothStep(4000.f, 35000.f, Dist)) * (1.f - FMath::SmoothStep(60000.f, 100000.f, Dist));
	float Dry = 1.f, Blow = 0.7f;
	if (const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(World))
	{
		const FLyudSkyWeather Sky = Weather->GetSky();
		Dry = (1.f - FMath::Clamp(Sky.Rain / 0.3f, 0.f, 1.f)) * (1.f - 0.6f * FMath::Clamp(Sky.Wet, 0.f, 1.f));
	}
	if (const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(World))
	{
		// in still air it lies where it fell; a breeze lifts it
		Blow = 0.3f + 0.7f * FMath::Clamp(Wind->GetMeanSpeed() / 4.f, 0.f, 1.f);
	}
	// indoors there is none (the box would drift through the walls)
	bool bOutdoors = true;
	if (TActorIterator<ALyudSky> It(World); It)
	{
		bOutdoors = It->IsPlayerOutdoors();
	}
	Target = Forced >= 0.f ? FMath::Clamp(Forced, 0.f, 1.f) * (bOutdoors ? 1.f : 0.f) : (bOutdoors ? Season * Near * Dry * Blow : 0.f);
	// the drifts: everywhere in town the wind takes it, thickest near the poplars; rain mats them flat (they come back
	// as the lanes dry), a gale sweeps them on
	float Gale = 1.f;
	if (const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(World))
	{
		Gale = 1.f - 0.5f * FMath::SmoothStep(8.f, 14.f, Wind->GetMeanSpeed());
	}
	LyingTarget = ForcedLying >= 0.f ? FMath::Clamp(ForcedLying, 0.f, 1.f) : LyingSeason * FMath::Lerp(0.35f, 1.f, Near) * (0.15f + 0.85f * Dry) * Gale;
}

void ULyudPoplarFluffSubsystem::ReadDriftLines()
{
	bLinesRead = true;
	const TSharedPtr<FJsonObject> Doc = TownJson(TEXT("City/fluff_drifts.json"));
	const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
	if (!Doc.IsValid() || !Doc->TryGetArrayField(TEXT("lines"), Lines))
	{
		UE_LOG(LogTemp, Warning, TEXT("Fluff: no Content/City/fluff_drifts.json (python3 tools/town_fluff.py), no drifts"));
		return;
	}
	for (const TSharedPtr<FJsonValue>& V : *Lines)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* OutDir = nullptr;
		FDriftLine D;
		if (O.IsValid() && TownPoint(O, TEXT("a"), D.A) && TownPoint(O, TEXT("b"), D.B) && O->TryGetArrayField(TEXT("out"), OutDir) && OutDir->Num() >= 2)
		{
			D.Out = FVector2D((*OutDir)[0]->AsNumber(), (*OutDir)[1]->AsNumber());
			D.bWall = O->GetStringField(TEXT("kind")) == TEXT("wall");
			DriftLines.Add(D);
		}
	}
}

void ULyudPoplarFluffSubsystem::MakeLying()
{
	bLyingTried = true;
	if (!bLinesRead)
	{
		ReadDriftLines();
	}
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TownFluffLyingPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Card = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (!Mat || !Card || DriftLines.IsEmpty())
	{
		if (!Mat)
		{
			UE_LOG(LogTemp, Warning, TEXT("Fluff: %s is missing, no drifts (run make_festival_materials.py)"), TownFluffLyingPath);
		}
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	LyingHolder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	if (!LyingHolder)
	{
		return;
	}
	Lying = NewObject<UInstancedStaticMeshComponent>(LyingHolder, TEXT("PoplarFluffDrifts"));
	LyingHolder->SetRootComponent(Lying);
	Lying->SetStaticMesh(Card);
	LyingMat = UMaterialInstanceDynamic::Create(Mat, LyingHolder);
	Lying->SetMaterial(0, LyingMat);
	Lying->SetMobility(EComponentMobility::Movable);
	Lying->NumCustomDataFloats = 2;
	LyudFestParts::ClothComponent(Lying, 0.f);
	Lying->bReceivesDecals = false;
	Lying->bUseAsOccluder = false;
	Lying->LightingChannels.bChannel0 = true;
	// small things on the ground: gone by ~60 m, thinning from 40
	Lying->SetCullDistances(4000, 6000);
	Lying->RegisterComponent();
	Lying->SetVisibility(false);
}

void ULyudPoplarFluffSubsystem::LayLying(const FVector& Eye, float Share)
{
	// a pass for a stretch of the camera's way (not per frame): which blocks of the lines are within reach. Those laid
	// already stay as they are; the new ones are queued into the slots let go (a few written a frame, WriteLyingBlocks),
	// each clump where its own fixed randoms put it, so a block laid again stands as it stood. Never a rebuild.
	LaidAt = Eye;
	const int32 Slots = FluffLyingPoolBlocks * FluffLyingBlockClumps;
	if (PoolBlock.Num() != FluffLyingPoolBlocks || Lying->GetInstanceCount() != Slots)
	{
		// the pool, once a season: every slot parked (a speck at the eye) until a block is written into it
		Lying->ClearInstances();
		TArray<FTransform> Parked;
		Parked.Init(FTransform(FQuat::Identity, Eye, FVector(0.001)), Slots);
		Lying->AddInstances(Parked, false, true);
		PoolBlock.Init(-1, FluffLyingPoolBlocks);
		PoolKeep.Init(false, FluffLyingPoolBlocks);
		DriftPending.Reset();
		LaidShare = Share;
	}
	const bool bAll = Share != LaidShare;
	LaidShare = Share;
	DriftWant.Reset();
	const FVector2D E(Eye);
	for (int32 Li = 0; Li < DriftLines.Num(); ++Li)
	{
		const FDriftLine& D = DriftLines[Li];
		const FVector2D A(D.A), AB = FVector2D(D.B) - A;
		const double Len = AB.Size();
		if (Len < 1.0)
		{
			continue;
		}
		const FVector2D Dir = AB / Len;
		const double Along = FVector2D::DotProduct(E - A, Dir);
		const double Side = FVector2D::CrossProduct(Dir, E - A);
		if (FMath::Abs(Side) >= FluffLyingReachCm)
		{
			continue;
		}
		const double Chord = FMath::Sqrt(FluffLyingReachCm * FluffLyingReachCm - Side * Side);
		const double T0 = FMath::Max(Along - Chord, 0.0), T1 = FMath::Min(Along + Chord, Len);
		const int32 K0 = FMath::CeilToInt32(T0 / FluffLyingStepCm), K1 = FMath::FloorToInt32(T1 / FluffLyingStepCm);
		if (K1 < K0)
		{
			continue;
		}
		for (int32 Bi = K0 / FluffLyingBlockClumps; Bi <= K1 / FluffLyingBlockClumps; ++Bi)
		{
			const double Mid = FMath::Min((double(Bi) + 0.5) * FluffLyingBlockClumps * FluffLyingStepCm, Len);
			DriftWant.Add({ (int64(Li) << 32) | int64(Bi), -1, FVector2D::DistSquared(A + Dir * Mid, E) });
		}
	}
	// more than the pool holds (it holds the busiest corner of the town with room to spare): the nearest
	if (DriftWant.Num() > FluffLyingPoolBlocks)
	{
		DriftWant.Sort([](const FDriftLay& X, const FDriftLay& Y) { return X.D2 < Y.D2; });
		DriftWant.SetNum(FluffLyingPoolBlocks, EAllowShrinking::No);
	}
	for (int32 S = 0; S < FluffLyingPoolBlocks; ++S)
	{
		PoolKeep[S] = false;
	}
	DriftPending.Reset();
	for (const FDriftLay& W : DriftWant)
	{
		const int32 At = bAll ? INDEX_NONE : PoolBlock.Find(W.Key);
		if (At != INDEX_NONE)
		{
			PoolKeep[At] = true;
		}
		else
		{
			DriftPending.Add(W);
		}
	}
	DriftFreeSlots.Reset();
	for (int32 S = 0; S < FluffLyingPoolBlocks; ++S)
	{
		if (!PoolKeep[S])
		{
			DriftFreeSlots.Add(S);
		}
	}
	// the nearest come first; the slots let go and not taken again are parked (the old block shows until then)
	DriftPending.Sort([](const FDriftLay& X, const FDriftLay& Y) { return X.D2 < Y.D2; });
	int32 Free = 0;
	for (FDriftLay& W : DriftPending)
	{
		W.Slot = DriftFreeSlots[Free++];
		PoolBlock[W.Slot] = W.Key;
	}
	for (; Free < DriftFreeSlots.Num(); ++Free)
	{
		const int32 S = DriftFreeSlots[Free];
		if (PoolBlock[S] != -1 || bAll)
		{
			PoolBlock[S] = -1;
			DriftPending.Add({ -1, S, 0.0 });
		}
	}
}

void ULyudPoplarFluffSubsystem::WriteLyingBlock(int64 Key, int32 Slot)
{
	// the two scratch arrays keep their room from block to block (no allocation after the first)
	BlockXf.SetNumUninitialized(FluffLyingBlockClumps, EAllowShrinking::No);
	BlockCd.SetNumUninitialized(FluffLyingBlockClumps * 2, EAllowShrinking::No);
	const int32 Li = int32(Key >> 32), Bi = int32(Key & 0xffffffff);
	const float Share = LaidShare;
	if (Key < 0 || !DriftLines.IsValidIndex(Li))
	{
		// parked: a speck where it lay (the bounds stay near the town)
		for (int32 J = 0; J < FluffLyingBlockClumps; ++J)
		{
			BlockXf[J] = FTransform(FQuat::Identity, LaidAt, FVector(0.001));
			BlockCd[J * 2] = BlockCd[J * 2 + 1] = 0.f;
		}
	}
	else
	{
		const FDriftLine& D = DriftLines[Li];
		const FVector2D A(D.A), AB = FVector2D(D.B) - A;
		const double Len = FMath::Max(AB.Size(), 1.0);
		const FVector2D Dir = AB / Len;
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		const int32 KLast = FMath::FloorToInt32(Len / FluffLyingStepCm);
		for (int32 J = 0; J < FluffLyingBlockClumps; ++J)
		{
			const int32 Ki = Bi * FluffLyingBlockClumps + J;
			// the walls' corners hold a little less than the kerbs
			if (Ki > KLast || FluffLyingRand(Li, Ki, 0) > Share * (D.bWall ? 0.7f : 0.92f))
			{
				const double At = FMath::Min(double(Ki) * FluffLyingStepCm, Len);
				const FVector2D P = A + Dir * At;
				BlockXf[J] = FTransform(FQuat::Identity, FVector(P.X, P.Y, FMath::Lerp(D.A.Z, D.B.Z, At / Len)), FVector(0.001));
				BlockCd[J * 2] = BlockCd[J * 2 + 1] = 0.f;
				continue;
			}
			const double At = FMath::Clamp(double(Ki) * FluffLyingStepCm + double(FluffLyingRand(Li, Ki, 1) - 0.5f) * FluffLyingStepCm * 0.7, 0.0, Len);
			const float Long = 16.f + 42.f * FMath::Pow(FluffLyingRand(Li, Ki, 2), 1.5f);
			const float Wide = 7.f + 13.f * FluffLyingRand(Li, Ki, 3);
			// right against the step, a few strays further out
			const float Spread = FluffLyingRand(Li, Ki, 4);
			const float Off = Wide * 0.45f + 2.f + 26.f * Spread * Spread * Spread;
			const FVector2D P = A + Dir * At + D.Out * Off;
			// a hair's lift each, so the cards that overlap never fight for the same depth
			const double Z = FMath::Lerp(D.A.Z, D.B.Z, At / Len) + 0.4 + 1.1 * FluffLyingRand(Li, Ki, 5);
			BlockXf[J] = FTransform(FRotator(0.0, Yaw + (FluffLyingRand(Li, Ki, 6) - 0.5) * 34.0, 0.0), FVector(P.X, P.Y, Z), FVector(Long / 100.f, Wide / 100.f, 1.f));
			// which come first as the season goes on: the ones against the step
			BlockCd[J * 2] = FluffLyingRand(Li, Ki, 7) * (0.45f + 0.55f * Spread);
			BlockCd[J * 2 + 1] = FluffLyingRand(Li, Ki, 8);
		}
	}
	// in place (the instances' own update, no render state reset: the perf checklist); the custom data goes with it
	const int32 First = Slot * FluffLyingBlockClumps;
	Lying->BatchUpdateInstancesTransforms(First, BlockXf, true, false, true);
	for (int32 J = 0; J < FluffLyingBlockClumps; ++J)
	{
		Lying->SetCustomData(First + J, MakeArrayView(&BlockCd[J * 2], 2), false);
	}
}

void ULyudPoplarFluffSubsystem::WriteLyingBlocks(int32 Budget)
{
	// in queue order: the nearest blocks first, the slots to park last
	int32 Next = 0;
	for (; Next < DriftPending.Num() && Budget > 0; ++Next, --Budget)
	{
		WriteLyingBlock(DriftPending[Next].Key, DriftPending[Next].Slot);
	}
	DriftPending.RemoveAt(0, Next, EAllowShrinking::No);
}

void ULyudPoplarFluffSubsystem::StepLying(const FVector& Eye, float DeltaTime)
{
	// slow: the drifts fill over the days, a shower flattens them over minutes (forced values come in over ~20 s)
	LyingAmount = FMath::FInterpConstantTo(LyingAmount, LyingTarget, DeltaTime, 0.05f);
	const float Share = FMath::Clamp(CVarFluffLying.GetValueOnGameThread(), 0.f, 1.f);
	if (LyingAmount <= 0.005f || Share <= 0.f)
	{
		if (Lying && Lying->IsVisible())
		{
			Lying->SetVisibility(false);
		}
		// out of the season for good: the clumps are let go (laid again next June)
		if (Lying && LyingTarget <= 0.f && Lying->GetInstanceCount() > 0)
		{
			Lying->ClearInstances();
			LaidAt = FVector(1e12);
			PoolBlock.Empty();
			PoolKeep.Empty();
			DriftWant.Empty();
			DriftPending.Empty();
			DriftFreeSlots.Empty();
		}
		return;
	}
	if (!Lying)
	{
		if (bLyingTried)
		{
			return;
		}
		MakeLying();
		if (!Lying)
		{
			return;
		}
	}
	// a pass only once the last one is all written (a few blocks a frame)
	if (DriftPending.IsEmpty() && (FVector::DistSquared2D(Eye, LaidAt) > FluffLayAgainCm * FluffLayAgainCm || Share != LaidShare))
	{
		LayLying(Eye, Share);
	}
	if (!DriftPending.IsEmpty())
	{
		WriteLyingBlocks(FluffLyingBlocksPerFrame);
	}
	if (!Lying->IsVisible())
	{
		Lying->SetVisibility(true);
	}
	if (FMath::Abs(LyingAmount - LyingSent) > 0.01f)
	{
		LyingSent = LyingAmount;
		static const FName LyingName(TEXT("Lying"));
		LyingMat->SetVectorParameterValue(LyingName, FLinearColor(LyingAmount, 0.f, 0.f, 0.f));
	}
}

void ULyudPoplarFluffSubsystem::Tick(float DeltaTime)
{
	Timer -= DeltaTime;
	if (Timer <= 0.f)
	{
		Timer = 0.5f;
		// the forests lay their trees out over their first seconds: looked at a few times, then kept
		// (only when there can be fluff at all: out of its season the walk over every tree is for nothing)
		if (PoplarLooks < 4 && (CVarFluffAmount.GetValueOnGameThread() >= 0.f || SeasonAt(UGameCalendar::DayOfYear(UGameCalendar::NowIn(GetWorld()))) > 0.f))
		{
			PoplarTimer -= 0.5f;
			if (PoplarTimer <= 0.f)
			{
				PoplarTimer = 10.f;
				PoplarLooks++;
				FindPoplars();
			}
		}
		UpdateAmount();
		if (Target > 0.f && !bMeshTried)
		{
			MakeMesh();
		}
	}
	if (LyingTarget > 0.f || LyingAmount > 0.f || (Lying && Lying->GetInstanceCount() > 0))
	{
		if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			StepLying(Cam->GetCameraLocation(), DeltaTime);
		}
	}
	if (!Tufts)
	{
		Amount = Target;
		return;
	}
	Amount = FMath::FInterpConstantTo(Amount, Target, DeltaTime, 0.12f);
	const bool bShow = Amount > 0.003f;
	if (bShow != Tufts->IsVisible())
	{
		Tufts->SetVisibility(bShow);
	}
	if (!bShow)
	{
		return;
	}
	// the box rides on the camera (only its bounds matter: the material puts every tuft where it belongs)
	FVector Eye = FVector::ZeroVector;
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Eye = Cam->GetCameraLocation();
		Holder->SetActorLocation(Eye);
	}
	// the air the fluff rides is the local wind where he stands (docs/wind.md): it hangs in a house's lee, hurries through
	// a gap between the blocks, rises over a warm slope and tumbles in gusty air; eased over a second or two, integrated
	// here (a change of the wind eases the tufts on, never jumps them) and wrapped at whole boxes
	if (const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(this))
	{
		const FLyudLocalWind Here = Wind->GetLocalWind(Eye);
		const float Dt = FMath::Min(DeltaTime, 0.1f);
		const float Ease = 1.f - FMath::Exp(-Dt / 1.5f);
		AirWind += (FVector2D(Here.Velocity.X, Here.Velocity.Y) * Here.Gust - AirWind) * Ease;
		AirUp += (FMath::Clamp(float(Here.Velocity.Z), -0.6f, 0.8f) - AirUp) * Ease;
		AirTurb += (FMath::Clamp(Here.Turbulence / 1.5f, 0.f, 1.f) - AirTurb) * Ease;
		const double WrapXY = FluffBoxXY * FluffDriftWrapBoxes, WrapZ = FluffBoxZ * FluffDriftWrapBoxes;
		AirX = FMath::Fmod(AirX + AirWind.X * 100.0 * Dt + WrapXY, WrapXY);
		AirY = FMath::Fmod(AirY + AirWind.Y * 100.0 * Dt + WrapXY, WrapXY);
		AirZ = FMath::Fmod(AirZ + AirUp * 100.0 * Dt + WrapZ, WrapZ);
	}
	static const FName FluffName(TEXT("Fluff")), DriftName(TEXT("Drift"));
	TuftMat->SetVectorParameterValue(FluffName, FLinearColor(FluffBoxXY, FluffBoxZ, Amount, 9.f));
	TuftMat->SetVectorParameterValue(DriftName, FLinearColor(float(AirX), float(AirY), float(AirZ), AirTurb));
}

FString ULyudPoplarFluffSubsystem::Report() const
{
	int32 Laid = 0;
	for (const int64 Key : PoolBlock)
	{
		Laid += Key >= 0 ? 1 : 0;
	}
	return FString::Printf(TEXT("FLUFF amount %.2f (target %.2f) season %.2f near %.2f, %d poplars known, %d of the town's planted, mesh %s | air %.1f m/s up %.2f tumble %.2f | drifts %.2f (target %.2f) %d of %d blocks laid (%d queued) on %d lines"),
		Amount, Target, Season, Near, Poplars.Num(), TownPoplars ? TownPoplars->NumTrees() : 0, Tufts ? TEXT("made") : (bMeshTried ? TEXT("no material") : TEXT("not yet")),
		float(AirWind.Size()), AirUp, AirTurb, LyingAmount, LyingTarget, Laid, PoolBlock.Num(), DriftPending.Num(), DriftLines.Num());
}

static FAutoConsoleCommandWithWorld GFluffReport(TEXT("lyud.Fluff.Report"), TEXT("lyud.Fluff.Report: how much poplar fluff is in the air and why"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (const ULyudPoplarFluffSubsystem* F = ULyudPoplarFluffSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Display, TEXT("%s"), *F->Report());
		}
	}));

// developer mode (F7, Actions): a fluff storm on and off
static LyudDev::FAutoAction GDevFluff(TEXT("weather.fluff"), TEXT("weather"), TEXT("dev.action.weather.fluff"),
	[](UWorld* W)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Fluff.Amount")))
		{
			const float To = V->GetFloat() >= 0.f ? -1.f : 1.f;
			V->Set(To, ECVF_SetByConsole);
			// and the drifts along the kerbs filled, as at the season's height
			if (IConsoleVariable* Lie = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Fluff.LyingAmount")))
			{
				Lie->Set(To, ECVF_SetByConsole);
			}
		}
	},
	[](UWorld* W) { return CVarFluffAmount.GetValueOnGameThread() >= 0.f; });

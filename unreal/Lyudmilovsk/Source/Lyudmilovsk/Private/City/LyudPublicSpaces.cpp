#include "City/LyudPublicSpaces.h"

#include "World/LyudDrawDistance.h"
#include "CityKit.h"
#include "FunfairModel.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/LyudStreetLife.h"
#include "Plants/GameCalendar.h"
#include "Plants/PlantModel.h"
#include "Plants/PlantSpecies.h"
#include "Plants/ProceduralForest.h"
#include "Plants/ProceduralPlant.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/LyudSky.h"
#include "World/LyudFountain.h"

static TAutoConsoleVariable<int32> CVarPublicSpaces(TEXT("lyud.City.PublicSpaces"), 1,
	TEXT("The town's public spaces (ALyudPublicSpaces: promenade, square, park, fair, beach furniture): 1 built when the outdoor map starts, 0 not."));
static TAutoConsoleVariable<int32> CVarCityStreetLights(TEXT("lyud.City.StreetLights"), 12,
	TEXT("How many real (shadowless point) lights follow the camera from street lamp to street lamp at night; 0 = the lamps only glow."));
static TAutoConsoleVariable<int32> CVarCityNight(TEXT("lyud.City.Night"), -1,
	TEXT("Street lamps: -1 lit by the sun (under ~1 degree), 0 off, 1 on."));
static TAutoConsoleVariable<int32> CVarCitySummer(TEXT("lyud.City.Summer"), -1,
	TEXT("Beach umbrellas and loungers: -1 out from June to August, 0 never, 1 always."));
static TAutoConsoleVariable<int32> CVarCityShow(TEXT("lyud.City.Show"), 1,
	TEXT("1 the public spaces drawn, 0 all hidden (props, paving, their trees and flowers, the lamps' lights): for A/B frame times in one process."));
static TAutoConsoleVariable<int32> CVarCityHi3d(TEXT("lyud.City.Hi3d"), 1,
	TEXT("1 the hi3d town props drawn (statues, sundial, chandeliers...), 0 hidden: for A/B frame times in one process."));
static TAutoConsoleVariable<int32> CVarCityStreetKit(TEXT("lyud.City.StreetKit"), 1,
	TEXT("1 the lanes' eye-level kit built at start (footway, gas main, downpipes, window bars, doorsteps, lamp fittings: Content/City/street_kit.json), 0 not (A/B at the next start)."));
static TAutoConsoleVariable<int32> CVarCityRides(TEXT("lyud.City.Rides"), -1,
	TEXT("The fair's carousel and Ferris wheel: -1 by the fair's hours, 0 standing, 1 running."));
static TAutoConsoleVariable<int32> CVarCityIce(TEXT("lyud.City.Ice"), -1,
	TEXT("The park pond: -1 frozen from mid December to mid March, 0 water, 1 ice."));

namespace
{
	const TCHAR* PropMatPath = TEXT("/Game/City/M_CityProp.M_CityProp");
	const TCHAR* WaterMatPath = TEXT("/Game/Academgorodok/Fountain/M_FountainWater.M_FountainWater");
	const TCHAR* StreamMatPath = TEXT("/Game/Academgorodok/Fountain/M_FountainStream.M_FountainStream");
	const TCHAR* LayoutFile = TEXT("City/public_spaces.json");

	/** A vertex of a flowing sheet for M_FountainStream: UV0 = (across in strands, the water's flight time s),
	 *  UV1 = (0..1 along a fall, where it tears; kind 2 = a sheet). */
	void SheetVert(CityKit::FMesh& M, const FVector& P, const FVector& N, float Across, float Time, float Tear)
	{
		CityKit::FSkin S;
		M.Vert(P, N, S, FVector2f(Across * 14.f, Time));
		M.UV1.Last() = FVector2f(Tear, 2.f);
	}
	/** A strip of sheet between two cross-sections (each: left and right point, time, tear). */
	void SheetStrip(CityKit::FMesh& M, const FVector& L0, const FVector& R0, float T0, float A0, const FVector& L1, const FVector& R1,
		float T1, float A1, const FVector& N, float W)
	{
		const int32 B = M.Pos.Num();
		SheetVert(M, L0, N, 0.f, T0, A0);
		SheetVert(M, R0, N, W, T0, A0);
		SheetVert(M, R1, N, W, T1, A1);
		SheetVert(M, L1, N, 0.f, T1, A1);
		M.Tri(B, B + 1, B + 2, N);
		M.Tri(B, B + 2, B + 3, N);
	}

	FVector PublicSpacesVec(const TArray<TSharedPtr<FJsonValue>>& A, double Scale = 100.0)
	{
		return A.Num() >= 3 ? FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) * Scale : FVector::ZeroVector;
	}
	FVector VecField(const TSharedPtr<FJsonObject>& O, const TCHAR* K, double Scale = 100.0)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		return O->TryGetArrayField(K, A) ? PublicSpacesVec(*A, Scale) : FVector::ZeroVector;
	}
	TSharedPtr<FJsonObject> LoadLayout()
	{
		FString Text;
		TSharedPtr<FJsonObject> Doc;
		const FString Path = FPaths::ProjectContentDir() / LayoutFile;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) || !Doc)
		{
			UE_LOG(LogTemp, Warning, TEXT("LyudPublicSpaces: no %s (python3 tools/public_spaces.py)"), *Path);
			return nullptr;
		}
		return Doc;
	}
}

// --- the spaces -------------------------------------------------------------------------------------------------

ALyudPublicSpaces::ALyudPublicSpaces()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	Tags.Add(TEXT("NoTree"));
	Tags.Add(TEXT("NoGrass"));
	Tags.Add(TEXT("City"));
}

FName ALyudPublicSpaces::GetBlockSkin(const UPrimitiveComponent* Comp, int32 Item) const
{
	return Comp && Comp == BlocksColl.Get() && BlockSkins.IsValidIndex(Item) ? BlockSkins[Item] : NAME_None;
}

UInstancedStaticMeshComponent* ALyudPublicSpaces::MakeIsm(UStaticMesh* Mesh, const FString& Name, bool bCollide, UMaterialInterface* Mat, float CullCm)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, *Name);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	C->SetCanEverAffectNavigation(false);
	C->SetCachedMaxDrawDistance(CullCm);
	C->InstanceEndCullDistance = (int32)CullCm;
	C->LightingChannels.bChannel1 = true;
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	AddInstanceComponent(C);
	Comps.Add(C);
	return C;
}

UStaticMeshComponent* ALyudPublicSpaces::MakePart(UStaticMesh* Mesh, const FString& Name, bool bCollide, UMaterialInterface* Mat, float CullCm, const FTransform& Xf)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *Name);
	C->SetRelativeTransform(Xf);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	if (Mat) C->SetMaterial(0, Mat);
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	C->SetCanEverAffectNavigation(false);
	C->SetCachedMaxDrawDistance(CullCm);
	C->LightingChannels.bChannel1 = true;
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	AddInstanceComponent(C);
	Parts.Add(C);
	return C;
}

float ALyudPublicSpaces::NearestLitLampCm(const FVector& From) const
{
	if (!bNight || LampHeads.Num() == 0)
	{
		return -1.f;
	}
	double Best = TNumericLimits<double>::Max();
	for (const FVector& L : LampHeads)
	{
		Best = FMath::Min(Best, FVector::DistSquared(L, From));
	}
	return (float)FMath::Sqrt(Best);
}

bool ALyudPublicSpaces::Build(const TSharedPtr<FJsonObject>& Doc)
{
	if (!Doc) return false;
	const double T0 = FPlatformTime::Seconds();
	PropMaterial = LoadObject<UMaterialInterface>(nullptr, PropMatPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!PropMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("LyudPublicSpaces: no %s (unreal/scripts/make_city_materials.py)"), PropMatPath);
	}
	GlowMid = PropMaterial ? UMaterialInstanceDynamic::Create(PropMaterial, this) : nullptr;
	if (GlowMid) GlowMid->SetScalarParameterValue(TEXT("Glow"), 0.f);
	int32 NumBlocks = 0, NumProps = 0, Tris = 0;
	double Stamp = FPlatformTime::Seconds();
	TStringBuilder<512> Times;
	auto Lap = [&Stamp, &Times](const TCHAR* What)
	{
		const double Now = FPlatformTime::Seconds();
		Times.Appendf(TEXT(" %s %.0f"), What, (Now - Stamp) * 1000.0);
		Stamp = Now;
	};

	// the blocks: paving, steps, the stair. Drawn as merged meshes per skin and 100 m cell (true sizes, so the slab joints
	// meet the edges); their collision is a hidden instanced unit cube per block
	{
		struct FCell { CityKit::FMesh M; FVector Origin; };
		TMap<FString, FCell> Cells;
		UInstancedStaticMeshComponent* Coll = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Boxes = nullptr;
		if (Doc->TryGetArrayField(TEXT("boxes"), Boxes))
		{
			CityKit::FMesh Cube;
			CityKit::BuildBlock(Cube, TEXT("concrete"));
			UStaticMesh* CubeMesh = Cube.Build(this, TEXT("SM_CityBlockCollision"), true);
			Meshes.Add(CubeMesh);
			Coll = MakeIsm(CubeMesh, TEXT("BlocksCollision"), true, PropMaterial, 1000.f);
			Coll->SetVisibility(false);
			Coll->SetHiddenInGame(true);
			Coll->SetCastShadow(false);
			Coll->bAffectDistanceFieldLighting = false;
			Coll->bAffectDynamicIndirectLighting = false;
			BlocksColl = Coll;
			BlockSkins.Reset(Boxes->Num());
			for (const TSharedPtr<FJsonValue>& V : *Boxes)
			{
				const TSharedPtr<FJsonObject> B = V->AsObject();
				const FString Skin = B->GetStringField(TEXT("skin"));
				const FVector C = VecField(B, TEXT("c"), 1.0), S = VecField(B, TEXT("size"), 1.0);
				const float Yaw = B->GetNumberField(TEXT("yaw"));
				FIntPoint CellXY(FMath::FloorToInt(C.X / 100.0), FMath::FloorToInt(C.Y / 100.0));
				// "cell": [x, y] merges a block into another cell's mesh (the Sun Square's paving rays go into the
				// fountain's granite cell, no mesh of their own); "flush": stones lying a few mm proud take no collision
				const TArray<TSharedPtr<FJsonValue>>* CellPick = nullptr;
				if (B->TryGetArrayField(TEXT("cell"), CellPick) && CellPick->Num() == 2)
				{
					CellXY = FIntPoint((int32)(*CellPick)[0]->AsNumber(), (int32)(*CellPick)[1]->AsNumber());
				}
				FCell& Ce = Cells.FindOrAdd(FString::Printf(TEXT("%s_%d_%d"), *Skin, CellXY.X, CellXY.Y));
				if (Ce.M.Pos.Num() == 0) Ce.Origin = FVector(CellXY.X * 100.0 + 50.0, CellXY.Y * 100.0 + 50.0, C.Z);
				CityKit::AddBlock(Ce.M, C - Ce.Origin, Yaw, S, Skin, C.Z);
				if (!B->HasField(TEXT("flush")))
				{
					// BlockSkins is indexed by collision instance: add a skin only with an instance
					Coll->AddInstance(FTransform(FRotator(0.f, Yaw, 0.f), C * 100.0, S), true);
					BlockSkins.Add(FName(*Skin));
				}
				NumBlocks++;
			}
		}
		for (TPair<FString, FCell>& It : Cells)
		{
			UStaticMesh* Mesh = It.Value.M.Build(this, *(TEXT("SM_CityBlocks_") + It.Key.Replace(TEXT("-"), TEXT("m"))), false);
			Meshes.Add(Mesh);
			Tris += It.Value.M.Idx.Num() / 3;
			UStaticMeshComponent* C = MakePart(Mesh, TEXT("Blocks_") + It.Key.Replace(TEXT("-"), TEXT("m")), false, PropMaterial, 80000.f,
				FTransform(It.Value.Origin * 100.0));
			C->bAffectDistanceFieldLighting = false;
			C->SetCastShadow(It.Key.StartsWith(TEXT("granite")) || It.Key.StartsWith(TEXT("boards")));
		}
	}

	Lap(TEXT("blocks"));
	// the props: one mesh per kind (and variant / size), instanced; summer-only ones in their own sets
	{
		TMap<FString, int32> GroupOf;
		const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
		if (Doc->TryGetArrayField(TEXT("props"), Props))
		{
			for (const TSharedPtr<FJsonValue>& V : *Props)
			{
				const TSharedPtr<FJsonObject> P = V->AsObject();
				const FString Kind = P->GetStringField(TEXT("kind"));
				const int32 Variant = P->HasField(TEXT("variant")) ? (int32)P->GetNumberField(TEXT("variant")) : 0;
				const bool bSum = P->HasField(TEXT("season")) && P->GetStringField(TEXT("season")) == TEXT("summer");
				FString Key = FString::Printf(TEXT("%s_%d%s"), *Kind, Variant, bSum ? TEXT("_summer") : TEXT(""));
				if (Kind == TEXT("flowerbed") || Kind == TEXT("pond"))
				{
					FString R;
					const TArray<TSharedPtr<FJsonValue>>* RA = nullptr;
					if (P->TryGetArrayField(TEXT("r"), RA)) for (const auto& X : *RA) R += FString::Printf(TEXT("_%.2f"), X->AsNumber());
					else if (P->HasField(TEXT("r"))) R = FString::Printf(TEXT("_%.2f"), P->GetNumberField(TEXT("r")));
					Key += R;
				}
				int32* Gi = GroupOf.Find(Key);
				if (!Gi)
				{
					CityKit::FMesh M;
					CityKit::BuildProp(M, Kind, Variant, P);
					if (M.Idx.Num() == 0)
					{
						UE_LOG(LogTemp, Warning, TEXT("LyudPublicSpaces: no kit mesh for '%s'"), *Kind);
						GroupOf.Add(Key, INDEX_NONE);
						continue;
					}
					const bool bCollide = CityKit::PropCollides(Kind);
					UStaticMesh* Mesh = M.Build(this, *(TEXT("SM_City_") + Key.Replace(TEXT("."), TEXT("_"))), bCollide);
					Meshes.Add(Mesh);
					Tris += M.Idx.Num() / 3;
					FGroup G;
					G.Kind = Kind;
					G.bSummer = bSum;
					G.bGlow = CityKit::PropGlows(Kind);
					const bool bBig = Kind == TEXT("stage") || Kind == TEXT("carousel") || Kind == TEXT("pond") || Kind.StartsWith(TEXT("lamp"));
					G.Comp = MakeIsm(Mesh, TEXT("Props_") + Key.Replace(TEXT("."), TEXT("_")), bCollide,
						G.bGlow && GlowMid ? static_cast<UMaterialInterface*>(GlowMid.Get()) : PropMaterial.Get(), bBig ? 40000.f : 15000.f);
					// small things cast no shadow beyond the near ones (VSM pages), and no distance fields
					G.Comp.Get()->bAffectDistanceFieldLighting = false;
					G.Comp.Get()->bAffectDynamicIndirectLighting = bBig;
					Gi = &GroupOf.Add(Key, Groups.Add(G));
				}
				if (*Gi == INDEX_NONE) continue;
				Groups[*Gi].Comp.Get()->AddInstance(FTransform(FRotator(0.f, P->GetNumberField(TEXT("yaw")), 0.f), VecField(P, TEXT("at"))), true);
				NumProps++;
			}
		}
	}

	Lap(TEXT("props"));
	// the hi3d props (docs/city/hi3d_props.md): statues, sundial, drinking fountains outdoors, chandeliers in halls; imported
	// meshes with their own materials, one instanced set per prop, placed by tools/city/hi3d_props.py
	{
		FString Text;
		TSharedPtr<FJsonObject> H;
		const FString Path = FPaths::ProjectContentDir() / TEXT("City/hi3d_props.json");
		const TSharedPtr<FJsonObject>* MeshesObj = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), H) && H
			&& H->TryGetObjectField(TEXT("meshes"), MeshesObj) && H->TryGetArrayField(TEXT("items"), Items))
		{
			TMap<FString, UInstancedStaticMeshComponent*> Sets;
			for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : (*MeshesObj)->Values)
			{
				const TSharedPtr<FJsonObject> M = KV.Value->AsObject();
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *M->GetStringField(TEXT("mesh")), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Mesh)
				{
					UE_LOG(LogTemp, Log, TEXT("LyudPublicSpaces: hi3d prop '%s' not imported yet (unreal/scripts/import_hi3d_props.sh)"), *KV.Key);
					continue;
				}
				const bool bIndoor = M->HasField(TEXT("indoor")) && M->GetBoolField(TEXT("indoor"));
				UInstancedStaticMeshComponent* C = MakeIsm(Mesh, TEXT("Hi3d_") + KV.Key, M->GetBoolField(TEXT("collide")), nullptr,
					(float)M->GetNumberField(TEXT("cull")) * 100.f);
				C->SetCastShadow(M->GetBoolField(TEXT("cast_shadow")));
				C->bAffectDistanceFieldLighting = !bIndoor;
				Sets.Add(KV.Key, C);
				Hi3dSets.Add(C);
			}
			for (const TSharedPtr<FJsonValue>& V : *Items)
			{
				const TSharedPtr<FJsonObject> P = V->AsObject();
				if (UInstancedStaticMeshComponent** C = Sets.Find(P->GetStringField(TEXT("prop"))))
				{
					(*C)->AddInstance(FTransform(FRotator(0.f, P->GetNumberField(TEXT("yaw")), 0.f), VecField(P, TEXT("at"))), true);
					NumProps++;
				}
			}
		}
	}
	Lap(TEXT("hi3d"));
	// each prop set is spread over the town, and the engine measures a component's draw distance from its bounds' middle:
	// with the plain cull distance as the component's, a set vanished whole wherever the town's middle was beyond it
	// (60 m at Low). The fitted distance adds the set's radius, so a set goes only when its nearest prop does.
	for (FGroup& G : Groups)
	{
		LyudDraw::FitInstanced(G.Comp.Get());
	}
	for (UInstancedStaticMeshComponent* C : Hi3dSets)
	{
		LyudDraw::FitInstanced(C);
	}
	// the lanes' eye level (tools/street_kit.py, docs/city_plan.md "At eye level"): the footway, the gas main, downpipes,
	// window bars, doorsteps and the lamp poles' fittings, a few kit meshes given as vertex arrays in the CityKit's format
	// (M_CityProp: the flags' joints are its slabs pattern), one instanced set each, no collision, no distance fields; they
	// were copied bay by bay into the City_Lamps_* chunks before (round 9), ~6 MB more geometry and collision than this
	if (CVarCityStreetKit.GetValueOnGameThread() != 0)
	{
		FString KitText;
		TSharedPtr<FJsonObject> KitDoc;
		const FString Path = FPaths::ProjectContentDir() / TEXT("City/street_kit.json");
		const TArray<TSharedPtr<FJsonValue>>* KitSkins = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* KitMeshes = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* KitItems = nullptr;
		if (FFileHelper::LoadFileToString(KitText, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(KitText), KitDoc) && KitDoc
			&& KitDoc->TryGetArrayField(TEXT("skins"), KitSkins) && KitDoc->TryGetArrayField(TEXT("meshes"), KitMeshes)
			&& KitDoc->TryGetArrayField(TEXT("items"), KitItems))
		{
			auto KitNum = [](const TArray<TSharedPtr<FJsonValue>>& Arr, int32 Slot) { return (float)Arr[Slot]->AsNumber(); };
			TArray<UInstancedStaticMeshComponent*> KitSets;
			TArray<TArray<FTransform>> KitXfs;
			for (const TSharedPtr<FJsonValue>& MV : *KitMeshes)
			{
				KitSets.Add(nullptr);
				KitXfs.AddDefaulted();
				const TSharedPtr<FJsonObject> KM = MV->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* VP = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* VN = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* VS = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* VU = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* VI = nullptr;
				if (!KM || !KM->TryGetArrayField(TEXT("p"), VP) || !KM->TryGetArrayField(TEXT("n"), VN) || !KM->TryGetArrayField(TEXT("s"), VS)
					|| !KM->TryGetArrayField(TEXT("uv"), VU) || !KM->TryGetArrayField(TEXT("i"), VI))
				{
					continue;
				}
				const int32 NV = VP->Num() / 3;
				const FString KitName = KM->GetStringField(TEXT("name"));
				if (NV == 0 || VN->Num() != NV * 3 || VS->Num() != NV || VU->Num() != NV * 2 || VI->Num() % 3 != 0)
				{
					UE_LOG(LogTemp, Warning, TEXT("LyudPublicSpaces: street kit '%s' is malformed (python3 tools/street_kit.py)"), *KitName);
					continue;
				}
				CityKit::FMesh KitMesh;
				bool bOk = true;
				for (int32 V = 0; V < NV && bOk; V++)
				{
					const int32 Si = (int32)(*VS)[V]->AsNumber();
					const TArray<TSharedPtr<FJsonValue>>* Sk = nullptr;
					if (!KitSkins->IsValidIndex(Si) || !(*KitSkins)[Si]->TryGetArray(Sk) || Sk->Num() < 6)
					{
						bOk = false;
						break;
					}
					KitMesh.Pos.Add(FVector3f(KitNum(*VP, 3 * V), KitNum(*VP, 3 * V + 1), KitNum(*VP, 3 * V + 2)));
					KitMesh.Nrm.Add(FVector3f(KitNum(*VN, 3 * V), KitNum(*VN, 3 * V + 1), KitNum(*VN, 3 * V + 2)).GetSafeNormal());
					KitMesh.Col.Add(FVector4f(KitNum(*Sk, 0), KitNum(*Sk, 1), KitNum(*Sk, 2), KitNum(*Sk, 3)));
					KitMesh.UV0.Add(FVector2f(KitNum(*VU, 2 * V), KitNum(*VU, 2 * V + 1)));
					KitMesh.UV1.Add(FVector2f(KitNum(*Sk, 4), KitNum(*Sk, 5)));
					KitMesh.UV2.Add(FVector2f::ZeroVector);
				}
				for (int32 I = 0; I < VI->Num() && bOk; I++)
				{
					const int32 Ix = (int32)(*VI)[I]->AsNumber();
					bOk = Ix >= 0 && Ix < NV;
					KitMesh.Idx.Add(Ix);
				}
				if (!bOk)
				{
					UE_LOG(LogTemp, Warning, TEXT("LyudPublicSpaces: street kit '%s' has a bad skin or index"), *KitName);
					continue;
				}
				// the bays' footway flags and doorstep are walked on: their boxes ("col", m in the kit's frame) collide,
				// so feet stand on the step; the pipes and fittings stay collision-free (no box, no collision)
				const TArray<TSharedPtr<FJsonValue>>* KitCols = nullptr;
				if (KM->TryGetArrayField(TEXT("col"), KitCols))
				{
					for (const TSharedPtr<FJsonValue>& ColV : *KitCols)
					{
						const TArray<TSharedPtr<FJsonValue>>* Cb = nullptr;
						if (ColV.IsValid() && ColV->TryGetArray(Cb) && Cb->Num() >= 6)
						{
							KitMesh.Collide(FVector(KitNum(*Cb, 0), KitNum(*Cb, 1), KitNum(*Cb, 2)), FVector(KitNum(*Cb, 3), KitNum(*Cb, 4), KitNum(*Cb, 5)));
						}
					}
				}
				const bool bStreetKitWalked = KitMesh.Colliders.Num() > 0;
				UStaticMesh* Mesh = KitMesh.Build(this, *(TEXT("SM_Street_") + KitName), bStreetKitWalked);
				Meshes.Add(Mesh);
				Tris += KitMesh.Idx.Num() / 3;
				UInstancedStaticMeshComponent* C = MakeIsm(Mesh, TEXT("Street_") + KitName, bStreetKitWalked, PropMaterial,
					(float)KM->GetNumberField(TEXT("cull")) * 100.f);
				C->SetCastShadow(KM->GetBoolField(TEXT("shadow")));
				C->bAffectDistanceFieldLighting = false;
				C->bAffectDynamicIndirectLighting = false;
				KitSets.Last() = C;
			}
			for (const TSharedPtr<FJsonValue>& IV : *KitItems)
			{
				const TArray<TSharedPtr<FJsonValue>>* It = nullptr;
				if (!IV->TryGetArray(It) || It->Num() < 7) continue;
				const int32 Ki = (int32)(*It)[0]->AsNumber();
				if (!KitSets.IsValidIndex(Ki) || !KitSets[Ki]) continue;
				const FVector At((*It)[1]->AsNumber(), (*It)[2]->AsNumber(), (*It)[3]->AsNumber());     // Unreal metres
				KitXfs[Ki].Add(FTransform(FRotator(0.f, KitNum(*It, 4), 0.f), At * 100.0, FVector((*It)[5]->AsNumber(), 1.0, (*It)[6]->AsNumber())));
			}
			for (int32 Ki = 0; Ki < KitSets.Num(); Ki++)
			{
				if (!KitSets[Ki]) continue;
				KitSets[Ki]->AddInstances(KitXfs[Ki], false, true);
				NumProps += KitXfs[Ki].Num();
				LyudDraw::FitInstanced(KitSets[Ki]);
			}
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("LyudPublicSpaces: no street kit (%s: python3 tools/street_kit.py)"), *Path);
		}
	}
	Lap(TEXT("street kit"));
	// fountain stones built from their profiles (the water is ALyudFountain's, from the same numbers)
	{
		const TArray<TSharedPtr<FJsonValue>>* Fs = nullptr;
		if (Doc->TryGetArrayField(TEXT("fountains"), Fs))
		{
			for (const TSharedPtr<FJsonValue>& V : *Fs)
			{
				const TSharedPtr<FJsonObject> F = V->AsObject();
				if (!F->HasField(TEXT("build_stone")) || !F->GetBoolField(TEXT("build_stone"))) continue;
				CityKit::FMesh M;
				CityKit::BuildFountainStone(M, F->GetObjectField(TEXT("stone")));
				UStaticMesh* Mesh = M.Build(this, *(TEXT("SM_FountainStone_") + F->GetStringField(TEXT("id"))), true);
				Meshes.Add(Mesh);
				Tris += M.Idx.Num() / 3;
				MakePart(Mesh, TEXT("FountainStone_") + F->GetStringField(TEXT("id")), true, PropMaterial, 60000.f,
					FTransform(FRotator(0.f, F->GetNumberField(TEXT("yaw")), 0.f), VecField(F, TEXT("at"))));
			}
		}
	}

	Lap(TEXT("stones"));
	// the town fountains' water, drops and sound (ALyudFountain, the same as the Academgorodok's, from the same levels):
	// ours, so lyud.City.PublicSpaces 0 builds none and lyud.City.Show 0 hides them
	{
		const TArray<TSharedPtr<FJsonValue>>* Fs = nullptr;
		ULyudFountainSubsystem* FSub = GetWorld()->GetSubsystem<ULyudFountainSubsystem>();
		static IConsoleVariable* FountainOn = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Fountain"));
		if (Doc->TryGetArrayField(TEXT("fountains"), Fs) && (!FountainOn || FountainOn->GetInt() != 0))
		{
			for (const TSharedPtr<FJsonValue>& V : *Fs)
			{
				FActorSpawnParameters SP;
				SP.ObjectFlags |= RF_Transient;
				if (ALyudFountain* F = GetWorld()->SpawnActor<ALyudFountain>(SP))
				{
					if (F->Build(V->AsObject(), false))
					{
						F->Tags.Add(TEXT("City"));
						Fountains.Add(F);
						if (FSub) FSub->Register(F);
					}
					else
					{
						F->Destroy();
					}
				}
			}
		}
	}

	Lap(TEXT("fountains"));
	// still water: the pond (the fountains' water material, no landing ring) and its winter ice
	{
		const TArray<TSharedPtr<FJsonValue>>* Ws = nullptr;
		UMaterialInterface* WaterMat = LoadObject<UMaterialInterface>(nullptr, WaterMatPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Doc->TryGetArrayField(TEXT("waters"), Ws))
		{
			for (const TSharedPtr<FJsonValue>& V : *Ws)
			{
				const TSharedPtr<FJsonObject> W = V->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* RectF = nullptr;
				if (W->TryGetArrayField(TEXT("rect"), RectF))
				{
					// a rectangular basin of the Cascade: ripples from where the channel pours in
					const float Ln = (*RectF)[0]->AsNumber(), Wd = (*RectF)[1]->AsNumber();
					const FVector At = VecField(W, TEXT("at")), Ring = VecField(W, TEXT("ring"));
					const FRotator Rot(0.f, W->GetNumberField(TEXT("yaw")), 0.f);
					CityKit::FMesh Bm;
					CityKit::FSkin S;
					const FVector Rl = Rot.UnrotateVector(Ring - At) / 100.0;           // the pour point in the basin's frame, m
					const int32 NX = 8, NY = 4;
					for (int32 I = 0; I < NX; I++) for (int32 J = 0; J < NY; J++)
					{
						auto Pt = [&](int32 A, int32 B) { return FVector(-Ln * 0.5f + Ln * A / NX, -Wd * 0.5f + Wd * B / NY, 0.f); };
						auto Uv = [&](const FVector& Q) { return FVector2f(Q.X - Rl.X, Q.Y - Rl.Y); };
						const FVector Q0 = Pt(I, J), Q1 = Pt(I + 1, J), Q2 = Pt(I + 1, J + 1), Q3 = Pt(I, J + 1);
						Bm.QuadUV(Q0, Q1, Q2, Q3, Uv(Q0), Uv(Q1), Uv(Q2), Uv(Q3), S);
					}
					UStaticMesh* BMesh = Bm.Build(this, *(TEXT("SM_Basin_") + W->GetStringField(TEXT("id"))), false);
					Meshes.Add(BMesh);
					UMaterialInstanceDynamic* Mid = WaterMat ? UMaterialInstanceDynamic::Create(WaterMat, this) : nullptr;
					const bool bSpring = W->GetStringField(TEXT("kind")) == TEXT("spring");
					if (Mid) Mid->SetVectorParameterValue(TEXT("Ring"), bSpring ? FLinearColor(0.15f, 0.5f, 0.6f, 3.f) : FLinearColor(0.25f, 0.9f, 0.9f, 4.f));
					UStaticMeshComponent* C = MakePart(BMesh, TEXT("Basin_") + W->GetStringField(TEXT("id")), false, Mid, 30000.f, FTransform(Rot, At));
					C->SetCastShadow(false);
					C->bAffectDistanceFieldLighting = false;
					C->bAffectDynamicIndirectLighting = false;
					Cascade.Add(C);
					continue;
				}
				const TArray<TSharedPtr<FJsonValue>>& R = W->GetArrayField(TEXT("r"));
				const float Rx = R[0]->AsNumber(), Ry = R[1]->AsNumber();
				const FVector At = VecField(W, TEXT("at"));
				const FRotator Rot(0.f, W->GetNumberField(TEXT("yaw")), 0.f);
				CityKit::FMesh Wm;
				CityKit::FSkin S;
				for (int32 K = 0; K < 6; K++) Wm.Disc(FVector::ZeroVector, Rx * K / 6.f, Rx * (K + 1) / 6.f, 64, S, Ry * (K + 1) / 6.f);
				UStaticMesh* Mesh = Wm.Build(this, *(TEXT("SM_PondWater_") + W->GetStringField(TEXT("id"))), false);
				Meshes.Add(Mesh);
				UMaterialInstanceDynamic* Mid = WaterMat ? UMaterialInstanceDynamic::Create(WaterMat, this) : nullptr;
				if (Mid) Mid->SetVectorParameterValue(TEXT("Ring"), FLinearColor(0.f, 0.f, 0.f, FMath::Max(Rx, Ry) + 1.f));
				UStaticMeshComponent* C = MakePart(Mesh, TEXT("PondWater_") + W->GetStringField(TEXT("id")), false, Mid, 40000.f, FTransform(Rot, At));
				C->SetCastShadow(false);
				C->bAffectDistanceFieldLighting = false;
				C->bAffectDynamicIndirectLighting = false;
				PondWater.Add(C);
				CityKit::FMesh Im;
				CityKit::FSkin Ice;
				Ice.Color = CityKit::Srgb(196, 212, 222);
				Ice.Rough = 0.12f;
				Im.Disc(FVector(0, 0, 0.01f), 0.f, Rx, 64, Ice, Ry);
				UStaticMesh* IMesh = Im.Build(this, *(TEXT("SM_PondIce_") + W->GetStringField(TEXT("id"))), true);
				Meshes.Add(IMesh);
				UStaticMeshComponent* I = MakePart(IMesh, TEXT("PondIce_") + W->GetStringField(TEXT("id")), true, PropMaterial, 40000.f, FTransform(Rot, At));
				I->SetCastShadow(false);
				PondIce.Add(I);
			}
		}
	}

	Lap(TEXT("waters"));
	// the Cascade: water sheets down the stepped channels and along the rills (one mesh, the stream material), the
	// basins' still water above (with the pond); runs with the town's fountain
	{
		CityKit::FMesh Sheet;
		const TArray<TSharedPtr<FJsonValue>>* Cs = nullptr;
		if (Doc->TryGetArrayField(TEXT("cascades"), Cs))
		{
			for (const TSharedPtr<FJsonValue>& V : *Cs)
			{
				const TSharedPtr<FJsonObject> C = V->AsObject();
				const FVector Foot = VecField(C, TEXT("foot"), 1.0);
				const TArray<TSharedPtr<FJsonValue>>& Dn = C->GetArrayField(TEXT("down"));
				const TArray<TSharedPtr<FJsonValue>>& Ac = C->GetArrayField(TEXT("across"));
				const FVector Down(Dn[0]->AsNumber(), Dn[1]->AsNumber(), 0.0), Across(Ac[0]->AsNumber(), Ac[1]->AsNumber(), 0.0);
				const float W = C->GetNumberField(TEXT("width")) - 0.06f, Rise = C->GetNumberField(TEXT("rise")), Tread = C->GetNumberField(TEXT("tread"));
				const float Bed = C->GetNumberField(TEXT("bed_below"));
				const int32 N = (int32)C->GetNumberField(TEXT("steps"));
				const float Film = 0.018f, Vh = 0.7f;                 // a film 2 cm deep sliding at 0.7 m/s
				const float FallT = FMath::Sqrt(2.f * Rise / 9.81f);
				float T = 0.f;
				// from the head down: step k's tread spans (k+1)*tread .. k*tread from the foot, its bed at foot + (k+1)*rise - bed
				for (int32 K = N - 1; K >= 0; K--)
				{
					const float Z = (K + 1) * Rise - Bed + Film;
					const FVector A = Foot - Down * ((K + 1) * Tread) + FVector(0, 0, Z), B = Foot - Down * (K * Tread) + FVector(0, 0, Z);
					const float T1 = T + Tread / Vh;
					SheetStrip(Sheet, A - Across * W * 0.5f, A + Across * W * 0.5f, T, 0.f, B - Across * W * 0.5f, B + Across * W * 0.5f, T1, 0.02f,
						FVector::UpVector, W);
					T = T1;
					// over the lip: a short ballistic curve down to the next tread (or the basin), a few segments
					const float Zn = K > 0 ? K * Rise - Bed + Film : 0.27f;
					const float H = Z - Zn;
					const float Tf = FMath::Sqrt(2.f * FMath::Max(H, 0.02f) / 9.81f);
					FVector PrevL = B - Across * W * 0.5f, PrevR = B + Across * W * 0.5f;
					float PrevT = T;
					for (int32 J = 1; J <= 4; J++)
					{
						const float Tj = Tf * J / 4.f;
						const FVector P = B + Down * (Vh * Tj) - FVector(0, 0, 4.905f * Tj * Tj);
						const FVector Nn = (Down * (9.81f * Tj) + FVector(0, 0, Vh)).GetSafeNormal();
						SheetStrip(Sheet, PrevL, PrevR, PrevT, (J - 1) / 4.f * 0.6f, P - Across * W * 0.5f, P + Across * W * 0.5f, T + Tj,
							J / 4.f * 0.6f, Nn, W);
						PrevL = P - Across * W * 0.5f;
						PrevR = P + Across * W * 0.5f;
						PrevT = T + Tj;
					}
					T += Tf;
				}
				(void)FallT;
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Rs = nullptr;
		if (Doc->TryGetArrayField(TEXT("rills"), Rs))
		{
			for (const TSharedPtr<FJsonValue>& V : *Rs)
			{
				const TSharedPtr<FJsonObject> R = V->AsObject();
				const TArray<TSharedPtr<FJsonValue>>& Pts = R->GetArrayField(TEXT("points"));
				const float W = R->GetNumberField(TEXT("width")) - 0.05f;
				float T = 0.f;
				for (int32 I = 0; I + 1 < Pts.Num(); I++)
				{
					const FVector A = PublicSpacesVec(Pts[I]->AsArray(), 1.0), B = PublicSpacesVec(Pts[I + 1]->AsArray(), 1.0);
					const FVector D = (B - A).GetSafeNormal2D(), S(-D.Y, D.X, 0.0);
					const int32 Segs = FMath::Max(1, FMath::CeilToInt((B - A).Size2D() / 4.0));
					for (int32 J = 0; J < Segs; J++)
					{
						const FVector P0 = FMath::Lerp(A, B, double(J) / Segs), P1 = FMath::Lerp(A, B, double(J + 1) / Segs);
						const float T1 = T + (P1 - P0).Size() / 0.45f;            // a gentle rill, ~0.45 m/s
						SheetStrip(Sheet, P0 - S * W * 0.5f, P0 + S * W * 0.5f, T, 0.f, P1 - S * W * 0.5f, P1 + S * W * 0.5f, T1, 0.f, FVector::UpVector, W);
						T = T1;
					}
				}
			}
		}
		if (Sheet.Idx.Num() > 0)
		{
			UMaterialInterface* StreamMat = LoadObject<UMaterialInterface>(nullptr, StreamMatPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			UStaticMesh* Mesh = Sheet.Build(this, TEXT("SM_CascadeWater"), false);
			Meshes.Add(Mesh);
			Tris += Sheet.Idx.Num() / 3;
			UStaticMeshComponent* C = MakePart(Mesh, TEXT("CascadeWater"), false, StreamMat, 30000.f, FTransform::Identity);
			C->SetCastShadow(false);
			C->bAffectDistanceFieldLighting = false;
			C->bAffectDynamicIndirectLighting = false;
			Cascade.Add(C);
		}
	}

	// the fair's rides (their fixed parts are props above)
	{
		const TArray<TSharedPtr<FJsonValue>>* Rs = nullptr;
		if (Doc->TryGetArrayField(TEXT("rides"), Rs) && Rs->Num() > 0)
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			if (ALyudFairRides* A = GetWorld()->SpawnActor<ALyudFairRides>(SP))
			{
				for (const TSharedPtr<FJsonValue>& V : *Rs)
				{
					const TSharedPtr<FJsonObject> R = V->AsObject();
					A->AddRide(R->GetStringField(TEXT("kind")), VecField(R, TEXT("at")), R->GetNumberField(TEXT("yaw")), PropMaterial,
						GlowMid ? static_cast<UMaterialInterface*>(GlowMid.Get()) : PropMaterial.Get());
				}
				Rides = A;
			}
		}
	}
	Lap(TEXT("cascade"));
	// lamp heads for the light pool
	{
		const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
		if (Doc->TryGetArrayField(TEXT("lights"), Ls))
		{
			for (const TSharedPtr<FJsonValue>& V : *Ls)
			{
				LampHeads.Add(VecField(V->AsObject(), TEXT("at")));
				LampKinds.Add(FName(*V->AsObject()->GetStringField(TEXT("kind"))));
			}
		}
	}
	// the lamps' pools of light on the paving seen from afar (the cable car, the cliff, the far end of the promenade):
	// an additive quad on the ground under each street and park lamp, faded in from 80 m to 140 m off the camera
	// (nearer, the pooled point lights light the paving for real), its strength following the glass's Glow
	if (UMaterialInterface* PoolMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/City/Materials/M_City_LampPool.M_City_LampPool"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		TArray<FTransform> PoolXf;
		for (int32 I = 0; I < LampHeads.Num(); I++)
		{
			const bool bParkLamp = LampKinds[I] == TEXT("lamp_park");
			if (!bParkLamp && LampKinds[I] != TEXT("lamp"))
			{
				continue;      // the stage and the carousel light themselves
			}
			// heads 4.7 m (promenade lamp) and 3.5 m (park lamp) over their feet (tools/public_spaces.py)
			const float ReachM = bParkLamp ? 3.4f : 4.6f;
			const FVector Under = LampHeads[I] - FVector(0.0, 0.0, bParkLamp ? 350.0 : 470.0) + FVector(0.0, 0.0, 4.0);
			PoolXf.Add(FTransform(FRotator::ZeroRotator, Under, FVector(2.f * ReachM, 2.f * ReachM, 1.f)));
		}
		UStaticMesh* PoolPlane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		if (PoolXf.Num() && PoolPlane)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, TEXT("FakeLampPools"), RF_Transient | RF_DuplicateTransient);
			C->SetStaticMesh(PoolPlane);
			FakePoolMid = UMaterialInstanceDynamic::Create(PoolMat, this);
			FakePoolMid->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.72f, 0.43f));
			FakePoolMid->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			FakePoolMid->SetScalarParameterValue(TEXT("FadeFrom"), 8000.f);
			FakePoolMid->SetScalarParameterValue(TEXT("FadeTo"), 14000.f);
			C->SetMaterial(0, FakePoolMid);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetAffectDistanceFieldLighting(false);
			C->bAffectDynamicIndirectLighting = false;
			C->bVisibleInRayTracing = false;
			C->SetMobility(EComponentMobility::Movable);
			C->SetCullDistances(0, 60000);
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			C->AddInstances(PoolXf, false, true);
			C->SetVisibility(false);          // shown with the glass's Glow
			FakePools = C;
		}
	}
	// the pool is made once at its largest; lyud.City.StreetLights says how many of it are used (changeable in play)
	const int32 PoolN = FMath::Clamp(FMath::Max(CVarCityStreetLights.GetValueOnGameThread(), 24), 0, 64);
	for (int32 I = 0; I < PoolN; I++)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("LampLight%d"), I));
		L->SetMobility(EComponentMobility::Movable);
		L->SetCastShadows(false);
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetIntensity(1800.f);
		L->SetAttenuationRadius(1500.f);
		L->SetSourceRadius(20.f);
		// the lamp heads' own warm orange (ALyudCityWindows' lamp tint): orange pools on the snow under a blue dusk
		L->SetLightColor(FLinearColor(1.f, 0.72f, 0.43f));
		L->SetVisibility(false);
		L->bAffectsWorld = true;
		L->SetupAttachment(RootComponent);
		L->RegisterComponent();
		AddInstanceComponent(L);
		Pool.Add(L);
	}

	Lap(TEXT("lights"));
	// trees: one forest of hand-placed trees (shared bakes, live plants only up close)
	{
		const TArray<TSharedPtr<FJsonValue>>* Ts = nullptr;
		if (Doc->TryGetArrayField(TEXT("trees"), Ts) && Ts->Num() > 0)
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			SP.bDeferConstruction = true;
			// a stable name: its picked fruit is saved under it ("ForestFruit.<name>")
			SP.Name = TEXT("LyudPublicSpacesTrees");
			SP.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
			if (AProceduralForest* F = GetWorld()->SpawnActor<AProceduralForest>(AProceduralForest::StaticClass(), FTransform(), SP))
			{
				F->bSnapToGround = false;
				F->Mix.Reset();
				F->Variants = 3;
				// every tree of the plan has an age of its own (a street's maples 18-40 years, to a tenth): 129 baked kinds for
				// 138 trees, ~27 MB each for a grown maple (memreport 2026-12-04: 2.5 GB in the maples alone). The bake is
				// taken at the nearest five years and the tree scaled to its own height, so the street keeps its mixed
				// heights from ~30 kinds; the crown's shape differs from its true age's by a few percent at most
				for (const TSharedPtr<FJsonValue>& V : *Ts)
				{
					const TSharedPtr<FJsonObject> T = V->AsObject();
					const FName Species(*T->GetStringField(TEXT("species")));
					const float Age = (float)T->GetNumberField(TEXT("age"));
					float BakeAge = Age, Scale = 1.f;
					if (const FPlantSpecies* S = PlantSpeciesLibrary::Find(Species))
					{
						BakeAge = FMath::Max(5.f, 5.f * FMath::RoundToFloat(Age / 5.f));
						const float HBake = PlantModel::Height(*S, BakeAge);
						if (HBake > 0.1f)
						{
							Scale = FMath::Clamp(PlantModel::Height(*S, Age) / HBake, 0.7f, 1.3f);
						}
					}
					F->AddTree(Species, VecField(T, TEXT("at")), BakeAge, (int32)T->GetNumberField(TEXT("variant")), T->GetNumberField(TEXT("yaw")), Scale);
				}
				F->Tags.Add(TEXT("City"));
				F->FinishSpawning(FTransform());
				Forest = F;
			}
		}
	}
	Lap(TEXT("trees"));
	// flowers, shrubs and hedges: single procedural plants, queued and spawned a few per tick nearest the camera first
	// (each builds its mesh as it starts: ~100 ms apiece, all at once was a ~19 s hitch at the map's start)
	{
		const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
		if (Doc->TryGetArrayField(TEXT("plants"), Ps))
		{
			FRandomStream R(1958);
			for (const TSharedPtr<FJsonValue>& V : *Ps)
			{
				const TSharedPtr<FJsonObject> P = V->AsObject();
				FPendingPlant Q;
				Q.Species = FName(*P->GetStringField(TEXT("species")));
				Q.Seed = (int32)P->GetNumberField(TEXT("seed"));
				Q.Age = P->GetNumberField(TEXT("age"));
				Q.Xf = FTransform(FRotator(0.f, R.FRandRange(0.f, 360.f), 0.f), VecField(P, TEXT("at")));
				Q.Index = PendingPlants.Num();
				PendingPlants.Add(Q);
			}
		}
	}
	Lap(TEXT("plants"));

	// the festivals' contract: they build no stage / stalls of their own when the plan's are up (any actor with these tags)
	if (CountProps(TEXT("stage")) > 0) Tags.AddUnique(TEXT("PlanStage"));
	if (CountProps(TEXT("stall")) > 0) Tags.AddUnique(TEXT("PlanStalls"));
	UpdateSeason(true);
	UpdateNight(true);
	UE_LOG(LogTemp, Display, TEXT("LyudPublicSpaces: ms per part:%s"), Times.ToString());
	UE_LOG(LogTemp, Display, TEXT("LyudPublicSpaces: %d blocks, %d props in %d sets (%d kit triangles), %d lamps, %d trees, %d plants, built in %.0f ms"),
		NumBlocks, NumProps, Groups.Num(), Tris, LampHeads.Num(), Forest.IsValid() ? Forest->NumTrees() : 0, PendingPlants.Num(),
		(FPlatformTime::Seconds() - T0) * 1000.0);
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			CheckTimer = 0.f;     // night and season at the loaded hour on the next tick, not up to 2 s later
			PlantRecords.Reset();
			TSet<FName> Grown;
			for (const TWeakObjectPtr<AProceduralPlant>& Pw : Plants)
			{
				if (const AProceduralPlant* Pl = Pw.Get())
				{
					Grown.Add(Pl->GetFName());   // spawned already: the load restored it
				}
			}
			for (const TPair<FName, FLyudSaveRecord>& R : Save->Actors)
			{
				if (!Grown.Contains(R.Key) && R.Key.ToString().StartsWith(TEXT("LyudCityPlant_")))
				{
					PlantRecords.Add(R.Key, R.Value);
				}
			}
		});
		Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			// after the actors were written: only the plants that are still waiting to spawn
			for (const TPair<FName, FLyudSaveRecord>& R : PlantRecords)
			{
				if (!Save->Actors.Contains(R.Key))
				{
					Save->Actors.Add(R.Key, R.Value);
				}
			}
		});
	}
	return true;
}

void ALyudPublicSpaces::EndPlay(const EEndPlayReason::Type Reason)
{
	if (AProceduralForest* F = Forest.Get()) F->Destroy();
	for (const TObjectPtr<ALyudFountain>& F : Fountains) if (F) F->Destroy();
	Fountains.Reset();
	if (ALyudFairRides* R = Rides.Get()) R->Destroy();
	for (const TWeakObjectPtr<AProceduralPlant>& P : Plants) if (P.IsValid()) P->Destroy();
	Plants.Reset();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnAfterLoad.RemoveAll(this);
		Saves->OnBeforeSave.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void ALyudPublicSpaces::UpdateNight(bool bForce)
{
	bool bOn = bNight;
	const int32 Force = CVarCityNight.GetValueOnGameThread();
	if (Force >= 0)
	{
		bOn = Force > 0;
	}
	else
	{
		TActorIterator<ALyudSky> Sky(GetWorld());
		if (Sky)
		{
			const float Alt = Sky->SunAltitude();
			bOn = bNightKnown && bNight ? Alt < 2.5f : Alt < 0.5f;     // on a little after sunset, off a little after sunrise
		}
	}
	if (bForce || !bNightKnown || bOn != bNight)
	{
		bNight = bOn;
		bNightKnown = true;
		if (!bOn)
		{
			for (UPointLightComponent* L : Pool) L->SetVisibility(false);
		}
		LastPoolCam = FVector(1e9);
	}
}

void ALyudPublicSpaces::UpdateSeason(bool bForce)
{
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const int32 M = Now.GetMonth(), D = Now.GetDay();
	const int32 SF = CVarCitySummer.GetValueOnGameThread();
	const bool bSum = SF >= 0 ? SF > 0 : (M >= 6 && M <= 8);
	if (bForce || !bSummerKnown || bSum != bSummer)
	{
		bSummer = bSum;
		bSummerKnown = true;
		for (FGroup& G : Groups)
		{
			if (G.bSummer && G.Comp.IsValid())
			{
				G.Comp.Get()->SetVisibility(bSum);
				G.Comp.Get()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
	}
	const int32 IF = CVarCityIce.GetValueOnGameThread();
	const bool bFrozen = IF >= 0 ? IF > 0 : ((M == 12 && D >= 15) || M == 1 || M == 2 || (M == 3 && D < 15));
	if (bForce || !bIceKnown || bFrozen != bIce)
	{
		bIce = bFrozen;
		bIceKnown = true;
		for (UStaticMeshComponent* C : PondWater) C->SetVisibility(!bFrozen);
		for (UStaticMeshComponent* C : PondIce)
		{
			C->SetVisibility(bFrozen);
			C->SetCollisionEnabled(bFrozen ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}
}

void ALyudPublicSpaces::UpdatePool()
{
	if (Pool.Num() == 0 || !bNight || Glow < 0.05f) return;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const int32 UseNow = CVarCityStreetLights.GetValueOnGameThread();
	if (UseNow == PoolUse && FVector::DistSquared(Cam, LastPoolCam) < 150.f * 150.f) return;     // moved less than 1.5 m: same lamps
	PoolUse = UseNow;
	LastPoolCam = Cam;
	// the nearest lamp heads (a partial selection over ~150: cheap at 4 Hz)
	TArray<TPair<float, int32>>& Near = NearLamps;      // kept between calls: no allocation at 4 Hz
	Near.Reset();
	for (int32 I = 0; I < LampHeads.Num(); I++)
	{
		const float D = FVector::DistSquared(LampHeads[I], Cam);
		if (D < 9000.f * 9000.f) Near.Emplace(D, I);
	}
	Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	const int32 Use = FMath::Clamp(UseNow, 0, Pool.Num());
	const int32 Lit = FMath::Min(Use, Near.Num());
	// Each lamp keeps the pooled light it already has while it stays among the nearest, and only the lamps that newly
	// joined the set take the lights that were freed. Handing the K-th light to the K-th nearest lamp lit the same lamps,
	// but it moved nearly every light whenever the order shuffled (each move re-sends the light to the renderer). A light
	// hidden elsewhere (dawn, lyud.City.Show 0, the glow at zero) counts as free.
	if (PoolLamp.Num() != Pool.Num())
	{
		PoolLamp.Init(INDEX_NONE, Pool.Num());
	}
	if (LampWant.Num() != LampHeads.Num())
	{
		LampWant.Init(0, LampHeads.Num());
	}
	for (int32 K = 0; K < Lit; K++)
	{
		LampWant[Near[K].Value] = 1;     // wanted, not yet lit
	}
	for (int32 K = 0; K < Pool.Num(); K++)
	{
		const int32 I = PoolLamp[K];
		if (I != INDEX_NONE && Pool[K]->IsVisible() && LampWant.IsValidIndex(I) && LampWant[I] == 1)
		{
			LampWant[I] = 2;     // lit by its old light: stays where it is, only its brightness follows the glow
			Pool[K]->SetIntensity(LampBaseIntensity(LampKinds[I]) * Glow);
		}
		else
		{
			PoolLamp[K] = INDEX_NONE;
		}
	}
	int32 Free = 0;
	for (int32 K = 0; K < Lit; K++)
	{
		const int32 I = Near[K].Value;
		if (LampWant[I] == 1)
		{
			while (PoolLamp[Free] != INDEX_NONE) Free++;     // there are as many free lights as lamps waiting (Lit <= Pool)
			UPointLightComponent* L = Pool[Free];
			PoolLamp[Free] = I;
			const bool bPark = LampKinds[I] == TEXT("lamp_park");
			L->SetWorldLocation(LampHeads[I] - FVector(0, 0, bPark ? 8.f : 0.f));
			L->SetIntensity(LampBaseIntensity(LampKinds[I]) * Glow);
			L->SetAttenuationRadius(bPark ? 1100.f : 1500.f);
			L->SetVisibility(true);
		}
		LampWant[I] = 0;
	}
	for (int32 K = 0; K < Pool.Num(); K++)
	{
		if (PoolLamp[K] == INDEX_NONE) Pool[K]->SetVisibility(false);
	}
}

float ALyudPublicSpaces::LampBaseIntensity(const FName Kind)
{
	return Kind == TEXT("lamp_park") ? 1100.f : (Kind == TEXT("stage") || Kind == TEXT("carousel") ? 2600.f : 1800.f);
}

void ALyudPublicSpaces::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CheckTimer -= DeltaSeconds;
	if (CheckTimer <= 0.f)
	{
		CheckTimer = 2.f;
		UpdateNight(false);
		UpdateSeason(false);
		// the Cascade runs when the town's fountain does (its season, its switch)
		bool bRun = false;
		for (const TObjectPtr<ALyudFountain>& F : Fountains) if (F && F->IsRunning()) bRun = true;
		for (UStaticMeshComponent* C : Cascade) if (C) C->SetVisibility(bRun);
		// the fake pools follow lyud.CityWindows.Pools (the effects level; ALyudCityWindows owns the variable)
		static IConsoleVariable* const PoolsVar = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.CityWindows.Pools"));
		bool bPoolsWanted = !PoolsVar || PoolsVar->GetInt() != 0;
		// and only with the eye within their reach (their cull distance, 600 m): from the club, the North or out at sea
		// the component leaves the view's translucency altogether (same look)
		const APlayerController* FakePoolPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (bPoolsWanted && FakePools && FakePoolPC && FakePoolPC->PlayerCameraManager)
		{
			const double FakePoolReachCm = 61000.0;
			bPoolsWanted = FakePools->Bounds.GetBox().ComputeSquaredDistanceToPoint(FakePoolPC->PlayerCameraManager->GetCameraLocation()) < FakePoolReachCm * FakePoolReachCm;
		}
		if (bPoolsWanted != bFakePoolsWanted)
		{
			bFakePoolsWanted = bPoolsWanted;
			if (FakePools) FakePools->SetVisibility(bShown && bFakePoolsWanted && Glow > 0.001f);
		}
		const bool bShow = CVarCityShow.GetValueOnGameThread() != 0;
		if (bShow != bShown)
		{
			bShown = bShow;
			SetActorHiddenInGame(!bShow);
			if (AProceduralForest* F = Forest.Get()) F->SetActorHiddenInGame(!bShow);
			for (const TObjectPtr<ALyudFountain>& F : Fountains) if (F) F->SetActorHiddenInGame(!bShow);
			if (ALyudFairRides* R = Rides.Get()) R->SetActorHiddenInGame(!bShow);
			for (const TWeakObjectPtr<AProceduralPlant>& P : Plants) if (P.IsValid()) P->SetActorHiddenInGame(!bShow);
			if (!bShow) for (UPointLightComponent* L : Pool) L->SetVisibility(false);
			if (FakePools) FakePools->SetVisibility(bShown && bFakePoolsWanted && Glow > 0.001f);
			LastPoolCam = FVector(1e9);
			UpdateSeason(true);
		}
	}
	const bool bHi3d = CVarCityHi3d.GetValueOnGameThread() != 0;
	if (bHi3d != bHi3dShown)
	{
		bHi3dShown = bHi3d;
		for (UInstancedStaticMeshComponent* C : Hi3dSets) if (C) C->SetVisibility(bHi3d);
	}
	SpawnPendingPlants();
	if (!bShown) return;
	// the glass fades up over ~4 s (a lamp warming), the pooled lights with it
	const float Target = bNight ? 1.f : 0.f;
	if (!FMath::IsNearlyEqual(Glow, Target, 0.001f))
	{
		Glow = FMath::FInterpConstantTo(Glow, Target, DeltaSeconds, 0.25f);
		if (GlowMid) GlowMid->SetScalarParameterValue(TEXT("Glow"), Glow);
		if (FakePoolMid) FakePoolMid->SetScalarParameterValue(TEXT("Intensity"), 0.55f * Glow);
		if (FakePools) FakePools->SetVisibility(bShown && bFakePoolsWanted && Glow > 0.001f);
		LastPoolCam = FVector(1e9);
		if (Glow <= 0.001f) for (UPointLightComponent* L : Pool) L->SetVisibility(false);
	}
	UpdatePool();
}

void ALyudPublicSpaces::SpawnPendingPlants()
{
	if (PendingPlants.Num() == 0) return;
	FVector Cam = FVector::ZeroVector;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager) Cam = PC->PlayerCameraManager->GetCameraLocation();
	}
	const double Until = FPlatformTime::Seconds() + 0.004;      // ~4 ms a tick (the actor ticks 4 times a second)
	do
	{
		int32 Best = 0;
		double BestD = 1e30;
		for (int32 I = 0; I < PendingPlants.Num(); I++)
		{
			const double D = FVector::DistSquared(PendingPlants[I].Xf.GetLocation(), Cam);
			if (D < BestD) { BestD = D; Best = I; }
		}
		// none within 300 m of the camera: they wait in the queue (a bed is culled at 90 m), so a start far from the
		// town has no plant builds and no far plants ticking
		if (BestD > FMath::Square(30000.0))
		{
			return;
		}
		const FPendingPlant Q = PendingPlants[Best];
		PendingPlants.RemoveAtSwap(Best);
		// the save keys actors by name, and these spawn nearest the camera first: a name from the plan's order, not from the spawn order
		FActorSpawnParameters PlantSP;
		PlantSP.Name = FName(*FString::Printf(TEXT("LyudCityPlant_%d"), Q.Index));
		PlantSP.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
		PlantSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		PlantSP.bDeferConstruction = true;
		if (AProceduralPlant* Pl = GetWorld()->SpawnActor<AProceduralPlant>(AProceduralPlant::StaticClass(), Q.Xf, PlantSP))
		{
			Pl->Species = Q.Species;
			Pl->Seed = Q.Seed;
			Pl->AgeAtStart = Q.Age;
			Pl->bDemoGrowth = false;
			Pl->bSnapToGround = false;
			Pl->Pot = EPlantPot::None;
			Pl->SummaryDistance = 3500.f;
			Pl->Tags.Add(TEXT("City"));
			Pl->FinishSpawning(Q.Xf);
			Pl->SetActorHiddenInGame(!bShown);
			Plants.Add(Pl);
			// a loaded game's record for this plant (it spawned after the load was applied)
			FLyudSaveRecord Rec;
			if (PlantRecords.RemoveAndCopyValue(Pl->GetFName(), Rec))
			{
				ULyudSaveGame::Restore(Pl, Rec);
				ILyudSaveable::Execute_OnGameLoaded(Pl);
			}
		}
	} while (PendingPlants.Num() > 0 && FPlatformTime::Seconds() < Until);
}

int32 ALyudPublicSpaces::CountProps(const FString& Kind) const
{
	int32 N = 0;
	for (const FGroup& G : Groups) if (G.Kind == Kind && G.Comp.IsValid()) N += G.Comp.Get()->GetInstanceCount();
	return N;
}

FString ALyudPublicSpaces::DebugReport() const
{
	int32 Lit = 0;
	for (const UPointLightComponent* L : Pool) Lit += L->IsVisible() ? 1 : 0;
	int32 Props = 0;
	for (const FGroup& G : Groups) Props += G.Comp.IsValid() ? G.Comp->GetInstanceCount() : 0;
	return FString::Printf(TEXT("night %d glow %.2f, %d pooled lights lit of %d, summer %d, ice %d, %d props, %d trees (%d baked), %d plants (%d to come)"),
		bNight ? 1 : 0, Glow, Lit, Pool.Num(), bSummer ? 1 : 0, bIce ? 1 : 0, Props, Forest.IsValid() ? Forest->NumTrees() : 0,
		Forest.IsValid() ? Forest->NumBaked() : 0, Plants.Num(), PendingPlants.Num());
}

// --- the fair's rides -------------------------------------------------------------------------------------------

ALyudFairRides::ALyudFairRides()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("City"));
}

void ALyudFairRides::AddRide(const FString& Kind, const FVector& At, float Yaw, UMaterialInterface* Mat, UMaterialInterface* GlowMat)
{
	auto Moving = [this](UStaticMeshComponent* C)
	{
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);                      // a turning shadow would invalidate the shadow map's pages every frame
		C->bAffectDynamicIndirectLighting = false;    // movers out of Lumen (docs/benchmark.md)
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInRayTracing = false;              // (and out of the ray-traced scene: moved every frame)
		C->SetCachedMaxDrawDistance(30000.f);
		C->LightingChannels.bChannel1 = true;
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		Parts.Add(C);
	};
	FRide R;
	R.Yaw = Yaw;
	if (Kind == TEXT("carousel"))
	{
		CityKit::FMesh M;
		CityKit::BuildCarouselRotor(M);
		UStaticMesh* Mesh = M.Build(this, TEXT("SM_CarouselRotor"), false);
		Meshes.Add(Mesh);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("CarouselRotor%d"), Rides.Num()));
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, GlowMat);
		C->SetWorldLocationAndRotation(At, FRotator(0.f, Yaw, 0.f));
		Moving(C);
		R.Hub = At;
		R.Rotor = C;
	}
	else if (Kind == TEXT("wheel"))
	{
		R.bWheel = true;
		R.Radius = 7.5f;
		R.NumGondolas = 12;
		R.Hub = At + FVector(0, 0, 920.f);
		CityKit::FMesh M;
		CityKit::BuildWheelRotor(M, R.Radius, R.NumGondolas);
		UStaticMesh* Mesh = M.Build(this, TEXT("SM_WheelRotor"), false);
		Meshes.Add(Mesh);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("WheelRotor%d"), Rides.Num()));
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, GlowMat);
		C->SetWorldLocationAndRotation(R.Hub, FRotator(0.f, Yaw, 0.f));
		Moving(C);
		R.Rotor = C;
		CityKit::FMesh G;
		CityKit::BuildGondola(G, Rides.Num());
		UStaticMesh* GMesh = G.Build(this, TEXT("SM_Gondola"), false);
		Meshes.Add(GMesh);
		UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Gondolas%d"), Rides.Num()));
		I->SetStaticMesh(GMesh);
		I->SetMaterial(0, Mat);
		Moving(I);
		for (int32 K = 0; K < R.NumGondolas; K++) I->AddInstance(FTransform(R.Hub), true);
		R.Gondolas = I;
	}
	else
	{
		return;
	}
	Pose(R);
	Rides.Add(R);
}

bool ALyudFairRides::OpenNow() const
{
	const int32 Force = CVarCityRides.GetValueOnGameThread();
	if (Force >= 0) return Force > 0;
	// the street's condition (the town's riders go by the same one: their hours, not while a shower lasts)
	if (const ULyudStreetLife* Street = ULyudStreetLife::Get(this))
	{
		return Street->IsOn(TEXT("fair_rides"));
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const int32 M = Now.GetMonth(), H = Now.GetHour();
	const EDayOfWeek D = Now.GetDayOfWeek();
	const bool bWeekend = D == EDayOfWeek::Saturday || D == EDayOfWeek::Sunday;
	if (M >= 6 && M <= 8) return H >= 10 && H < 21;
	return bWeekend && H >= 10 && H < 19;
}

double ALyudFairRides::ClockSeconds() const
{
	return (UGameCalendar::NowIn(GetWorld()) - GetDefault<UGameCalendar>()->StartDate).GetTotalSeconds();
}

namespace LyudFairRidesImpl
{
	LyudFunfair::FTurning TurningOf(double Run, double Stand, double Offset, double Turns, double Ramp)
	{
		LyudFunfair::FTurning T;
		T.Cycle.Run = Run;
		T.Cycle.Stand = Stand;
		T.Cycle.Offset = Offset;
		T.Turns = Turns;
		T.Ramp = Ramp;
		return T;
	}
}

int32 ALyudFairRides::RideIndex(const FString& Kind) const
{
	const bool bWantWheel = Kind == TEXT("wheel");
	if (!bWantWheel && Kind != TEXT("carousel")) return INDEX_NONE;
	for (int32 I = 0; I < Rides.Num(); I++) if (Rides[I].bWheel == bWantWheel) return I;
	return INDEX_NONE;
}

void ALyudFairRides::SetCycle(int32 Ride, double Run, double Stand, double Offset, double Turns, double Ramp)
{
	if (!Rides.IsValidIndex(Ride) || !(Run > 0.0) || !(Stand > 0.0)) return;
	FRide& R = Rides[Ride];
	R.Run = Run;
	R.Stand = Stand;
	R.Offset = Offset;
	R.Turns = FMath::Max(1.0, FMath::RoundToDouble(Turns));      // whole turns: every seat back on its own spot
	R.Ramp = FMath::Max(0.5, Ramp);
}

bool ALyudFairRides::RideStands(int32 Ride) const
{
	if (!Rides.IsValidIndex(Ride)) return true;
	const FRide& R = Rides[Ride];
	return !R.bGo || LyudFunfair::Stands(LyudFairRidesImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp).Cycle, ClockSeconds());
}

double ALyudFairRides::RideUntilStand(int32 Ride) const
{
	if (!Rides.IsValidIndex(Ride) || !Rides[Ride].bGo) return 0.0;
	const FRide& R = Rides[Ride];
	return LyudFunfair::UntilStand(LyudFairRidesImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp).Cycle, ClockSeconds());
}

double ALyudFairRides::RideStandLeft(int32 Ride) const
{
	if (!Rides.IsValidIndex(Ride)) return 0.0;
	const FRide& R = Rides[Ride];
	return LyudFunfair::StandLeft(LyudFairRidesImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp).Cycle, ClockSeconds());
}

bool ALyudFairRides::SeatTransform(int32 Ride, int32 Seat, FTransform& Out) const
{
	if (!Rides.IsValidIndex(Ride) || Seat < 0) return false;
	const FRide& R = Rides[Ride];
	if (!R.bWheel)
	{
		// the deck's eight seats (CityKit::BuildCarouselRotor): 3.2 m out, their tops 1.18 m up, facing the way it turns
		const float A = FMath::DegreesToRadians(R.Yaw + 45.f * (Seat % 8) + (float)FMath::Fmod(R.Angle, 360.0));
		const FVector At = R.Hub + FVector(FMath::Cos(A) * 320.f, FMath::Sin(A) * 320.f, 118.f);
		Out = FTransform(FRotator(0.f, FMath::RadiansToDegrees(A) + 90.f, 0.f), At);
		return true;
	}
	// the gondola at the platform between goes (the rim's pivot 9 of 12: straight down) and its two benches (BuildGondola)
	const int32 K = (R.NumGondolas * 3) / 4;
	const float A = 2.f * PI * K / R.NumGondolas - FMath::DegreesToRadians((float)FMath::Fmod(R.Angle, 360.0));
	const FRotator Up(0.f, R.Yaw, 0.f);
	const FVector Pivot = R.Hub + Up.RotateVector(FVector(FMath::Cos(A) * R.Radius * 100.f, 0.f, FMath::Sin(A) * R.Radius * 100.f));
	const float Sx = (Seat & 2) ? 1.f : -1.f, Sy = (Seat & 1) ? 1.f : -1.f;
	Out = FTransform(FRotator(0.f, R.Yaw + (Sx < 0.f ? 0.f : 180.f), 0.f), Pivot + Up.RotateVector(FVector(Sx * 40.f, Sy * 25.f, -94.f)));
	return true;
}

USceneComponent* ALyudFairRides::HoldHeroSeat(int32 Ride, int32 Seat, float SeatCm)
{
	if (!Rides.IsValidIndex(Ride)) return nullptr;
	FRide& R = Rides[Ride];
	R.HeroSeatNo = Seat;
	R.HeroSeatCm = SeatCm;
	if (Seat < 0) return nullptr;
	USceneComponent* C = R.HeroSeat.Get();
	if (!C)
	{
		C = NewObject<USceneComponent>(this, *FString::Printf(TEXT("HeroSeat%d"), Ride));
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		Parts.Add(C);
		R.HeroSeat = C;
	}
	Pose(R);
	return C;
}

void ALyudFairRides::Pose(FRide& R)
{
	if (UStaticMeshComponent* C = R.Rotor.Get())
	{
		// the carousel turns about +Z; the wheel about its axle (its local Y)
		const float Ang = (float)FMath::Fmod(R.Angle, 360.0);
		const FRotator Rot = R.bWheel ? (FRotator(0.f, R.Yaw, 0.f).Quaternion() * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Ang))).Rotator()
			: FRotator(0.f, R.Yaw + Ang, 0.f);
		C->SetWorldRotation(Rot);
	}
	if (UInstancedStaticMeshComponent* I = R.Gondolas.Get())
	{
		const FRotator Up(0.f, R.Yaw, 0.f);
		for (int32 K = 0; K < R.NumGondolas; K++)
		{
			// the rim's pivot K sits at angle 2 pi K / N in the rotor's XZ plane; turning the rotor by Angle about its Y moves it to
			// (cos(a - Angle), sin(a - Angle)) (FQuat about +Y)
			const float A = 2.f * PI * K / R.NumGondolas - FMath::DegreesToRadians((float)FMath::Fmod(R.Angle, 360.0));
			const FVector Local(FMath::Cos(A) * R.Radius * 100.f, 0.f, FMath::Sin(A) * R.Radius * 100.f);
			// incremental update, no render-state rebuild (docs/benchmark.md "Live systems and Lumen")
			I->UpdateInstanceTransform(K, FTransform(Up, R.Hub + Up.RotateVector(Local)), true, false, true);
		}
	}
	// the hero's seat: its frame's origin under the seat's front edge, the seat's height below its top (AHeroCharacter::SitOn)
	if (USceneComponent* Seat = R.HeroSeatNo >= 0 ? R.HeroSeat.Get() : nullptr)
	{
		FTransform T;
		const int32 Me = Rides.IsEmpty() ? INDEX_NONE : int32(&R - Rides.GetData());
		if (Rides.IsValidIndex(Me) && SeatTransform(Me, R.HeroSeatNo, T))
		{
			const FQuat Q = T.GetRotation();
			Seat->SetWorldLocationAndRotation(T.GetLocation() + Q.GetForwardVector() * 18.f - FVector(0.0, 0.0, R.HeroSeatCm), Q);
		}
	}
}

void ALyudFairRides::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	OpenCheck -= DeltaSeconds;
	if (OpenCheck <= 0.f || !bOpenKnown)
	{
		OpenCheck = 2.f;
		bOpen = OpenNow();
		bOpenKnown = true;
		// the turning parts are drawn to 300 m: farther off the rides keep their time but move nothing
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		bNear = !PC || !PC->PlayerCameraManager || Rides.Num() == 0
			|| FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), Rides[0].Hub) < FMath::Square(35000.0);
	}
	// Each ride goes by the game's clock alone (Private/City/FunfairModel.h): a run of whole turns under a trapezoid of speed,
	// then a stand for boarding with every seat on its own spot and a gondola at the platform. The people's life counts the
	// same seconds (activities.json "cycle"), so its riders and the ride agree, and a clock set by hand leaves nothing out of step.
	const double Now = ClockSeconds();
	const bool bMay = bOpen && !IsHidden();
	float Fastest = 0.f;
	bool bHero = false;
	for (FRide& R : Rides)
	{
		const LyudFunfair::FTurning T = LyudFairRidesImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp);
		if (LyudFunfair::Stands(T.Cycle, Now))
		{
			R.bGo = bMay;       // (decided between goes: a go begun is finished though the hour struck)
		}
		const double Was = R.Angle, WasV = R.V;
		R.Angle = R.bGo ? LyudFunfair::AngleDeg(T, Now) : 0.0;
		R.V = R.bGo ? LyudFunfair::SpeedDeg(T, Now) : 0.0;
		bHero |= R.HeroSeatNo >= 0;
		if ((R.Angle != Was || R.V != WasV || R.HeroSeatNo >= 0) && (bNear || R.V <= 0.0))     // out of sight only the pose it rests in is set
		{
			Pose(R);
		}
		Fastest = FMath::Max(Fastest, float(R.V / FMath::Max(1e-3, LyudFunfair::CruiseDeg(T))));
	}
	Speed = Fastest;
	// every frame only while something moves in sight (set on a change only: each call takes the tick out of the tick
	// manager's lists and schedules it again)
	const float WantInterval = (Speed > 0.f && bNear) || bHero ? 0.f : 0.5f;
	if (PrimaryActorTick.TickInterval != WantInterval)
	{
		SetActorTickInterval(WantInterval);
	}
}

FString ALyudFairRides::DebugReport() const
{
	return FString::Printf(TEXT("rides %d, open %d, speed %.2f, angles %s"), Rides.Num(), bOpen ? 1 : 0, Speed,
		Rides.Num() ? *FString::Printf(TEXT("%.1f/%.1f"), FMath::Fmod(Rides[0].Angle, 360.0), FMath::Fmod(Rides.Last().Angle, 360.0)) : TEXT("-"));
}

// --- the spots --------------------------------------------------------------------------------------------------

ULyudPublicSpotsSubsystem* ULyudPublicSpotsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<ULyudPublicSpotsSubsystem>() : nullptr;
}

bool ULyudPublicSpotsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void ULyudPublicSpotsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Doc = LoadLayout();
	if (!Doc) return;
	const TArray<TSharedPtr<FJsonValue>>* Ss = nullptr;
	if (!Doc->TryGetArrayField(TEXT("spots"), Ss)) return;
	for (const TSharedPtr<FJsonValue>& V : *Ss)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FLyudPublicSpot S;
		S.Id = FName(*O->GetStringField(TEXT("id")));
		S.Kind = FName(*O->GetStringField(TEXT("kind")));
		FString Sub;
		if (O->TryGetStringField(TEXT("sub"), Sub)) S.Sub = FName(*Sub);
		S.Location = VecField(O, TEXT("pos"));
		S.Rotation = FRotator(0.f, O->GetNumberField(TEXT("yaw")), 0.f);
		S.Capacity = FMath::Max(1, (int32)O->GetNumberField(TEXT("seats")));
		FString Season;
		S.bSummerOnly = O->TryGetStringField(TEXT("season"), Season) && Season == TEXT("summer");
		const TArray<TSharedPtr<FJsonValue>>* Slots = nullptr;
		if (O->TryGetArrayField(TEXT("slots"), Slots))
		{
			for (const TSharedPtr<FJsonValue>& SV : *Slots)
			{
				const TSharedPtr<FJsonObject> SO = SV->AsObject();
				S.Seats.Add(FTransform(FRotator(0.f, SO->GetNumberField(TEXT("yaw")), 0.f), VecField(SO, TEXT("pos"))));
				S.SeatHeights.Add(SO->GetNumberField(TEXT("height")) * 100.f);
				FString SK;
				S.SeatKinds.Add(FName(SO->TryGetStringField(TEXT("kind"), SK) ? *SK : (SO->GetNumberField(TEXT("height")) > 0.0 ? TEXT("bench") : TEXT("stand"))));
			}
			S.Capacity = S.Seats.Num();
		}
		const TArray<TSharedPtr<FJsonValue>>* Path = nullptr;
		if (O->TryGetArrayField(TEXT("path"), Path))
		{
			for (const TSharedPtr<FJsonValue>& PV : *Path) S.Path.Add(PublicSpacesVec(PV->AsArray()));
		}
		S.Taken.SetNum(S.Capacity);
		ById.Add(S.Id, Spots.Add(MoveTemp(S)));
	}
}

void ULyudPublicSpotsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// the parsed layout (several MB of json values) is only needed here: not kept for the session
	const TSharedPtr<FJsonObject> Layout = Doc;
	Doc.Reset();
	if (!Layout || CVarPublicSpaces.GetValueOnGameThread() == 0 || !InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")))
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	if (ALyudPublicSpaces* A = InWorld.SpawnActor<ALyudPublicSpaces>(SP))
	{
		if (A->Build(Layout)) Spaces = A;
		else A->Destroy();
	}
}

TArray<FLyudPublicSpot> ULyudPublicSpotsSubsystem::GetSpots(FName Kind) const
{
	TArray<FLyudPublicSpot> Out;
	for (const FLyudPublicSpot& S : Spots) if (Kind.IsNone() || S.Kind == Kind) Out.Add(S);
	return Out;
}

bool ULyudPublicSpotsSubsystem::GetSpot(FName Id, FLyudPublicSpot& Out) const
{
	const int32* I = ById.Find(Id);
	if (!I) return false;
	Out = Spots[*I];
	return true;
}

int32 ULyudPublicSpotsSubsystem::FreePlaces(FName Id) const
{
	const int32* I = ById.Find(Id);
	if (!I) return 0;
	int32 N = 0;
	for (const TWeakObjectPtr<UObject>& T : Spots[*I].Taken) N += T.IsValid() ? 0 : 1;
	return N;
}

FName ULyudPublicSpotsSubsystem::FindNearestFree(FName Kind, FVector From, float MaxDistCm, FName Sub) const
{
	const ALyudPublicSpaces* A = Spaces.Get();
	const bool bSummerNow = A ? A->IsSummer() : false;
	float Best = MaxDistCm * MaxDistCm;
	FName Found;
	for (const FLyudPublicSpot& S : Spots)
	{
		if ((!Kind.IsNone() && S.Kind != Kind) || (!Sub.IsNone() && S.Sub != Sub)) continue;
		if (S.bSummerOnly && !bSummerNow) continue;
		const float D = FVector::DistSquared(S.Location, From);
		if (D >= Best) continue;
		bool bFree = false;
		for (const TWeakObjectPtr<UObject>& T : S.Taken) if (!T.IsValid()) { bFree = true; break; }
		if (bFree)
		{
			Best = D;
			Found = S.Id;
		}
	}
	return Found;
}

int32 ULyudPublicSpotsSubsystem::Reserve(FName Id, UObject* Who)
{
	const int32* I = ById.Find(Id);
	if (!I || !Who) return -1;
	FLyudPublicSpot& S = Spots[*I];
	for (int32 K = 0; K < S.Taken.Num(); K++) if (S.Taken[K].Get() == Who) return K;
	for (int32 K = 0; K < S.Taken.Num(); K++)
	{
		if (!S.Taken[K].IsValid())
		{
			S.Taken[K] = Who;
			return K;
		}
	}
	return -1;
}

void ULyudPublicSpotsSubsystem::Release(FName Id, UObject* Who)
{
	const int32* I = ById.Find(Id);
	if (!I) return;
	for (TWeakObjectPtr<UObject>& T : Spots[*I].Taken) if (T.Get() == Who) T.Reset();
}

void ULyudPublicSpotsSubsystem::ReleaseAll(UObject* Who)
{
	for (FLyudPublicSpot& S : Spots) for (TWeakObjectPtr<UObject>& T : S.Taken) if (T.Get() == Who) T.Reset();
}

FTransform ULyudPublicSpotsSubsystem::GetSeat(FName Id, int32 Place) const
{
	const int32* I = ById.Find(Id);
	if (!I) return FTransform::Identity;
	const FLyudPublicSpot& S = Spots[*I];
	if (S.Seats.IsValidIndex(Place)) return S.Seats[Place];
	// seatless: places spread on a sunflower spiral round the spot (crowds), or along its stroll line
	if (S.Path.Num() >= 2 && Place >= 0)
	{
		const int32 Seg = Place % (S.Path.Num() - 1);
		const float T = FMath::Frac(Place * 0.618034f);
		const FVector P = FMath::Lerp(S.Path[Seg], S.Path[Seg + 1], T);
		return FTransform((S.Path[Seg + 1] - S.Path[Seg]).Rotation(), P);
	}
	const float R = 90.f * FMath::Sqrt((float)FMath::Max(0, Place)), A = Place * 2.39996f;
	return FTransform(S.Rotation, S.Location + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 0.f));
}

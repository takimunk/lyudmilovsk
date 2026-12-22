#include "Sea/LyudSea.h"

#include "Components/BrushComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PhysicsVolume.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "LandscapeProxy.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "Sea/LyudSeabed.h"
#include "Sea/Tide.h"
#include "Plants/GameCalendar.h"
#include "Sky/LyudSky.h"
#include "StaticMeshAttributes.h"
#include "UObject/ConstructorHelpers.h"
#include "../Weather/WaveModel.h"
#include "../Cruise/SeascapeMath.h"
#include "../Cruise/ShipSeaMath.h"
#include "Weather/LyudWeather.h"
#include "Weather/LyudWind.h"
#include "Winter/LyudWinter.h"

namespace
{
	TAutoConsoleVariable<float> CVarSeaDepthMapMs(TEXT("lyud.Sea.DepthMapMs"), 12.f,
		TEXT("In play, read the sea's depth map for at most this many ms a frame (0: only the cell budget)."));
	TAutoConsoleVariable<int32> CVarSea(TEXT("lyud.Sea"), 1, TEXT("0: hide the sea (surface, seabed, underwater), for A/B benchmarks."));
	TAutoConsoleVariable<int32> CVarSeaQuality(TEXT("lyud.Sea.Quality"), -1,
		TEXT("Sea detail: 0 phone (64 x ~100 mesh, 20 + 16 wave trains), 1 medium, 2 desktop (128 x ~200, 64 + 48); -1 by platform (graphics levels: Effects)."), ECVF_Scalability);
	TAutoConsoleVariable<int32> CVarSeaReplacePlane(TEXT("lyud.Sea.ReplacePlane"), 1, TEXT("1: in play, swap an old flat sea plane (M_BalticSea) for an ALyudSea."));
	TAutoConsoleVariable<float> CVarSeaDebugFoam(TEXT("lyud.Sea.DebugFoam"), 0.f, TEXT("Make the foam glow by this much, to see where it is."));
	TAutoConsoleVariable<float> CVarSeaCapillary(TEXT("lyud.Sea.Capillary"), -1.f,
		TEXT("The capillary ripples' slope per train (tuning: the sun's glitter; < 0 = the material's own)."));
	TAutoConsoleVariable<int32> CVarSeaDebug(TEXT("lyud.Sea.Debug"), 0, TEXT("1: print the sea state on screen."));
	TAutoConsoleVariable<float> CVarTideOverride(TEXT("lyud.TideOverride"), -999.f,
		TEXT("Pin the tide: water level in metres over the datum (0 = spring high water, -4.5 = spring low); -999 or NaN = follow the sky."));
	TAutoConsoleVariable<float> CVarSeaMeanLevel(TEXT("lyud.Sea.MeanLevel"), -9999.f,
		TEXT("Force the mean sea level's offset, cm (as SetLevelOffset, at once; below -9000: what the game set)."));
	TAutoConsoleVariable<float> CVarSeaLookSeconds(TEXT("lyud.Sea.LookSeconds"), 120.f,
		TEXT("How many seconds the sea's colour takes to follow the weather and the light (0 = at once)."));
	TAutoConsoleVariable<int32> CVarUnderShafts(TEXT("lyud.Underwater.Shafts"), 0,
		TEXT("Samples along each view ray for the sun's shafts under the water (0: none; graphics levels: Effects, 0 / 0 / 3 / 4)."), ECVF_Scalability);
	TAutoConsoleVariable<float> CVarUnderCaustics(TEXT("lyud.Underwater.Caustics"), 1.f,
		TEXT("How strongly the waves' caustics play over things under the water (0: none)."));
	TAutoConsoleVariable<float> CVarTideSpeed(TEXT("lyud.TideSpeed"), 1.f,
		TEXT("The tide's clock runs this many times faster than the sky's (1 = with it; 3600 = an hour a second)."));

	const TCHAR* SeaCollectionPath = TEXT("/Game/Weather/MPC_LyudWeather.MPC_LyudWeather");
	constexpr int32 TableHalf = 64;   // columns per train set in the wave table (geometry 0..63, detail 64..127)

	struct FQuality
	{
		int32 Segments;
		float MinStepCm;
		int32 Geo, Detail;
	};
	const FQuality Qualities[3] = { { 64, 60.f, 20, 16 }, { 96, 40.f, 40, 32 }, { 128, 25.f, 64, 48 } };

	TWeakObjectPtr<ALyudSea> GSea;
	/** The world last searched that had no sea (an indoor level): Get is called every frame by the swim component and the
	 *  underwater tick, and must not walk the actor list each time to find nothing. A sea that begins play clears it. */
	TWeakObjectPtr<UWorld> GNoSeaWorld;

	/** One wave table on its way to the render thread (128 x 2 texels, 4 KB, with its region). The blocks are pooled: the
	 *  cruise's drift (SetSurfaceDrift) sends the table every frame while the ship is under way, and a frame must not
	 *  allocate. The render thread hands a block back when it has copied it; the pool grows to the few in flight at once. */
	struct FLyudWaveUpload
	{
		FLinearColor Data[TableHalf * 4];      // first: the cleanup gets this address and it is the block's
		FUpdateTextureRegion2D Region;
	};
	struct FLyudWaveUploadPool
	{
		FCriticalSection Lock;
		TArray<FLyudWaveUpload*> Free;
		~FLyudWaveUploadPool()
		{
			for (FLyudWaveUpload* Block : Free)
			{
				delete Block;
			}
		}
		FLyudWaveUpload* Take()
		{
			{
				FScopeLock Guard(&Lock);
				if (Free.Num() > 0)
				{
					return Free.Pop(EAllowShrinking::No);
				}
			}
			return new FLyudWaveUpload;
		}
		void Give(FLyudWaveUpload* Block)
		{
			FScopeLock Guard(&Lock);
			Free.Add(Block);
		}
	};
	FLyudWaveUploadPool GLyudWaveUploads;

	/** The sea material's and the collection's parameter names, made once (a TEXT name is hashed into an FName on each call). */
	struct FLyudSeaParamNames
	{
		FName WaveTable = TEXT("WaveTable");
		FName DepthMap = TEXT("DepthMap");
		FName LandSideX = TEXT("LandSideX");
		FName OpenSeaDepth = TEXT("OpenSeaDepth");
		FName Tide = TEXT("Tide");
		FName SeaParams = TEXT("SeaParams");
		FName DepthRect = TEXT("DepthRect");
		FName CalmA = TEXT("CalmA");
		FName CalmB = TEXT("CalmB");
		FName SeaLook = TEXT("SeaLook");
		FName Light = TEXT("Light");
		FName UnderLight = TEXT("UnderLight");
		FName DebugFoam = TEXT("DebugFoam");
		FName Glitter = TEXT("Glitter");
		FName SeaClock = TEXT("SeaClock");
		FName Sea = TEXT("Sea");
		FName SeaWave = TEXT("SeaWave");
		FName SeaWaveOmega = TEXT("SeaWaveOmega");
		FName SeaWavePhase = TEXT("SeaWavePhase");
		// PP_LyudUnderwater (and the sea's underside: UnderWaterColor)
		FName WaterColor = TEXT("WaterColor");
		FName UnderWaterColor = TEXT("UnderWaterColor");
		FName Tint = TEXT("Tint");
		FName UnderK = TEXT("UnderK");
		FName Open = TEXT("Open");
	};
	const FLyudSeaParamNames& LyudSeaNames()
	{
		static const FLyudSeaParamNames N;
		return N;
	}
}

ALyudSea::ALyudSea()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);

	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Surface->SetupAttachment(RootComponent);
	Surface->SetMobility(EComponentMobility::Movable);
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Surface->SetCastShadow(false);
	Surface->bAffectDistanceFieldLighting = false;
	Surface->bAffectDynamicIndirectLighting = false;
	Surface->SetGenerateOverlapEvents(false);
	// outdoors: the sun and the moon light channel 1 only (ALyudSky)
	Surface->LightingChannels.bChannel0 = true;
	Surface->LightingChannels.bChannel1 = true;
	Surface->bVisibleInRayTracing = false;

	Underwater = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Underwater"));
	Underwater->SetupAttachment(RootComponent);
	Underwater->bUnbound = true;
	Underwater->Priority = 900.f;
	Underwater->BlendWeight = 0.f;

	Seabed = CreateDefaultSubobject<ULyudSeabedComponent>(TEXT("Seabed"));
	Seabed->SetupAttachment(RootComponent);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SeaMat(TEXT("/Game/Sea/M_LyudSea.M_LyudSea"));
	if (SeaMat.Succeeded())
	{
		SeaMaterial = SeaMat.Object;
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnderMat(TEXT("/Game/Sea/PP_LyudUnderwater.PP_LyudUnderwater"));
	if (UnderMat.Succeeded())
	{
		UnderwaterMaterial = UnderMat.Object;
	}
	Field = MakePimpl<LyudWeather::FWaveField>();
	Calm = MakePimpl<LyudWeather::FCalmFootprint>();
}

ALyudSea::~ALyudSea() = default;

ALyudSea* ALyudSea::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}
	if (GSea.IsValid() && GSea->GetWorld() == World)
	{
		return GSea.Get();
	}
	if (GNoSeaWorld.Get() == World)
	{
		return nullptr;
	}
	TActorIterator<ALyudSea> It(World);
	GSea = It ? *It : nullptr;
	if (!GSea.IsValid())
	{
		GNoSeaWorld = World;
	}
	return GSea.Get();
}

void ALyudSea::ApplyQuality(int32 Quality)
{
	if (Quality < 0)
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		Quality = 0;
#else
		Quality = 2;
#endif
	}
	Quality = FMath::Clamp(Quality, 0, 2);
	if (Quality == AppliedQuality && SurfaceMesh)
	{
		return;
	}
	AppliedQuality = Quality;
	ForgetSample();
	const FQuality& Q = Qualities[Quality];
	Segments = Q.Segments;
	MinStepCm = Q.MinStepCm;
	LyudWeather::FWaveParams P;
	P.GeoCount = Q.Geo;
	P.DetailCount = Q.Detail;
	P.FetchKm = FetchKm;
	P.Choppiness = Choppiness;
	Field->Init(P);
	KeepBasePhases();
	HsCapWind = -1.f;
	AppliedFetch = FetchKm;
	AppliedChop = Choppiness;
	AppliedWind = -1.f;
	BuildSurfaceMesh();
	UpdateWaves(true);
}

void ALyudSea::BuildSurfaceMesh()
{
	// rings around the camera: a fine core of MinStep, then each ring a segment's width farther out, so
	// the cells stay square and grow with distance like the pixels they cover
	TArray<float> Radii;
	for (float R = MinStepCm; R < OuterRadius;)
	{
		Radii.Add(R);
		R += FMath::Max(MinStepCm, R * 2.f * PI / Segments);
	}
	Radii.Add(OuterRadius);

	FMeshDescription MD;
	FStaticMeshAttributes Attr(MD);
	Attr.Register();
	TVertexAttributesRef<FVector3f> VPos = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> VNrm = Attr.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> VTan = Attr.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> VSign = Attr.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> VUV = Attr.GetVertexInstanceUVs();
	VUV.SetNumChannels(1);
	const FPolygonGroupID PG = MD.CreatePolygonGroup();
	Attr.GetPolygonGroupMaterialSlotNames()[PG] = TEXT("Sea");
	TArray<FVertexInstanceID> Inst;
	Inst.Reserve(1 + Radii.Num() * Segments);
	auto Add = [&](const FVector3f& P)
	{
		const FVertexID V = MD.CreateVertex();
		VPos[V] = P;
		const FVertexInstanceID VI = MD.CreateVertexInstance(V);
		VNrm[VI] = FVector3f::UpVector;
		VTan[VI] = FVector3f::XAxisVector;
		VSign[VI] = 1.f;
		VUV.Set(VI, 0, FVector2f(P.X, P.Y) * 0.01f);
		Inst.Add(VI);
	};
	Add(FVector3f::ZeroVector);
	for (float R : Radii)
	{
		for (int32 I = 0; I < Segments; I++)
		{
			const float A = 2.f * PI * I / Segments;
			Add(FVector3f(R * FMath::Cos(A), R * FMath::Sin(A), 0.f));
		}
	}
	// Unreal's front face is the one where (P2 - P0) x (P1 - P0) points out: up here
	for (int32 I = 0; I < Segments; I++)
	{
		const int32 B = 1 + I, C = 1 + (I + 1) % Segments;
		MD.CreateTriangle(PG, { Inst[0], Inst[C], Inst[B] });
	}
	for (int32 J = 0; J + 1 < Radii.Num(); J++)
	{
		for (int32 I = 0; I < Segments; I++)
		{
			const int32 I1 = (I + 1) % Segments;
			const int32 A = 1 + J * Segments + I, B = 1 + J * Segments + I1;
			const int32 C = 1 + (J + 1) * Segments + I, D = 1 + (J + 1) * Segments + I1;
			MD.CreateTriangle(PG, { Inst[A], Inst[B], Inst[C] });
			MD.CreateTriangle(PG, { Inst[B], Inst[D], Inst[C] });
		}
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(this, MakeUniqueObjectName(this, UStaticMesh::StaticClass(), TEXT("SM_LyudSeaRings")),
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Sea")));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bMarkPackageDirty = false;
	Params.bBuildSimpleCollision = false;
	Params.bCommitMeshDescription = false;
	Params.bFastBuild = true;
	Params.bAllowCpuAccess = false;
	Mesh->BuildFromMeshDescriptions({ &MD }, Params);
	// the waves lift and sink it a few metres, never out of these bounds
	Mesh->SetExtendedBounds(FBoxSphereBounds(FBox(FVector(-OuterRadius, -OuterRadius, -3000.0), FVector(OuterRadius, OuterRadius, 3000.0))));
	SurfaceMesh = Mesh;
	Surface->SetStaticMesh(Mesh);
	EnsureMaterial();
	UE_LOG(LogTemp, Log, TEXT("LyudSea: surface %d rings x %d segments, %d vertices"), Radii.Num(), Segments, 1 + Radii.Num() * Segments);
}

void ALyudSea::EnsureMaterial()
{
	if (!SeaMaterial)
	{
		return;
	}
	if (!SeaMID || SeaMID->Parent != SeaMaterial)
	{
		SeaMID = UMaterialInstanceDynamic::Create(SeaMaterial, this);
	}
	// called every tick: the same instance on the surface with the same tables and coast sets nothing (five parameter
	// names hashed and looked up a frame before); the tide and the clock are the tick's own
	UTexture* const DepthMap = DepthTex && bDepthUploaded ? DepthTex.Get() : nullptr;
	FMaterialSent& Sent = MaterialSent;
	if (Sent.MID.Get() != SeaMID.Get() || Surface->GetMaterial(0) != SeaMID.Get() || Sent.WaveTable != WaveTable.Get() || Sent.Depth != DepthMap
		|| Sent.LandSideX != LandSideX || Sent.OpenSeaDepthM != OpenSeaDepthM)
	{
		Sent.MID = SeaMID.Get();
		Sent.WaveTable = WaveTable.Get();
		Sent.Depth = DepthMap;
		Sent.LandSideX = LandSideX;
		Sent.OpenSeaDepthM = OpenSeaDepthM;
		Surface->SetMaterial(0, SeaMID);
		if (WaveTable)
		{
			SeaMID->SetTextureParameterValue(LyudSeaNames().WaveTable, WaveTable);
		}
		if (DepthMap)
		{
			SeaMID->SetTextureParameterValue(LyudSeaNames().DepthMap, DepthMap);
		}
		SeaMID->SetScalarParameterValue(LyudSeaNames().LandSideX, LandSideX * 0.01f);
		SeaMID->SetScalarParameterValue(LyudSeaNames().OpenSeaDepth, OpenSeaDepthM);
		SeaMID->SetScalarParameterValue(LyudSeaNames().Tide, TideCm * 0.01f);
	}
	if (UnderwaterMaterial && !UnderMID)
	{
		UnderMID = UMaterialInstanceDynamic::Create(UnderwaterMaterial, this);
		// the water's own colour as the material has it (tools/sea/sea_hlsl.py UNDER_WATER_COLOR): the weather tints it
		UnderMID->GetVectorParameterValue(FHashedMaterialParameterInfo(LyudSeaNames().WaterColor), UnderBaseColor);
		Underwater->Settings.WeightedBlendables.Array.Reset();
		Underwater->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, UnderMID));
	}
}

void ALyudSea::UpdateWaves(bool bForce)
{
	ForgetSample();
	FVector Wind(0.0, 6.0, 0.0);
	if (const ULyudWindSubsystem* W = ULyudWindSubsystem::Get(this))
	{
		Wind = W->GetSeaStateWind();
	}
	Wind *= WindScale;
	const float Speed = Wind.Size2D();
	const FVector2D Dir = FVector2D(Wind).GetSafeNormal();
	if (FetchKm != AppliedFetch || Choppiness != AppliedChop)
	{
		LyudWeather::FWaveParams P = Field->Params;
		P.FetchKm = FetchKm;
		P.Choppiness = Choppiness;
		Field->Params = P;
		AppliedFetch = FetchKm;
		AppliedChop = Choppiness;
		HsCapWind = -1.f;
		bForce = true;
	}
	float GrowSpeed = Speed;
	if (HsCapM > 0.f)
	{
		// the cruise's cap: the wind that grows the capped height (found once per cap, fetch and quality)
		if (HsCapWind < 0.f)
		{
			HsCapWind = Field->WindForHs(HsCapM);
		}
		GrowSpeed = FMath::Min(Speed, HsCapWind);
	}
	if (!bForce && FMath::Abs(GrowSpeed - AppliedWind) < 0.02f && FVector2D::DotProduct(Dir, AppliedDir) > 0.9999f)
	{
		return;
	}
	AppliedWind = GrowSpeed;
	AppliedDir = Dir;
	Field->SetWind(GrowSpeed, Dir.X, Dir.Y);
	UploadWaveTable();
}

void ALyudSea::KeepBasePhases()
{
	// the phases as FWaveField::Init made them (SetWind never touches a phase); a pattern already carried stays carried
	BasePhaseGeo.SetNumUninitialized(int32(Field->Geo.size()));
	for (int32 I = 0; I < BasePhaseGeo.Num(); I++)
	{
		BasePhaseGeo[I] = Field->Geo[I].Phase;
	}
	BasePhaseDetail.SetNumUninitialized(int32(Field->Detail.size()));
	for (int32 I = 0; I < BasePhaseDetail.Num(); I++)
	{
		BasePhaseDetail[I] = Field->Detail[I].Phase;
	}
	if (bDrifted)
	{
		WriteDriftPhases();
	}
}

void ALyudSea::WriteDriftPhases()
{
	auto Shift = [this](std::vector<LyudWeather::FWaveTrain>& Set, const TArray<float>& Base)
	{
		const int32 N = FMath::Min<int32>(int32(Set.size()), Base.Num());
		for (int32 I = 0; I < N; I++)
		{
			LyudWeather::FWaveTrain& T = Set[I];
			T.Phase = float(LyudSeascape::DriftPhase(Base[I], T.K, T.DirX, T.DirY, DriftX, DriftY));
		}
	};
	Shift(Field->Geo, BasePhaseGeo);
	Shift(Field->Detail, BasePhaseDetail);
	ForgetSample();
}

void ALyudSea::ResetSurfaceDrift()
{
	DriftVel = FVector2D::ZeroVector;
	if (!bDrifted)
	{
		return;
	}
	bDrifted = false;
	DriftX = DriftY = 0.0;
	ForgetSample();
	for (int32 I = 0; I < FMath::Min<int32>(int32(Field->Geo.size()), BasePhaseGeo.Num()); I++)
	{
		Field->Geo[I].Phase = BasePhaseGeo[I];
	}
	for (int32 I = 0; I < FMath::Min<int32>(int32(Field->Detail.size()), BasePhaseDetail.Num()); I++)
	{
		Field->Detail[I].Phase = BasePhaseDetail[I];
	}
	UploadWaveTable();
}

void ALyudSea::UploadWaveTable()
{
	if (!WaveTable)
	{
		WaveTable = UTexture2D::CreateTransient(TableHalf * 2, 2, PF_A32B32G32R32F, TEXT("T_LyudWaveTable"));
		WaveTable->SRGB = false;
		WaveTable->Filter = TF_Nearest;
		WaveTable->NeverStream = true;
		WaveTable->AddressX = TA_Clamp;
		WaveTable->AddressY = TA_Clamp;
		WaveTable->UpdateResource();
		if (SeaMID)
		{
			SeaMID->SetTextureParameterValue(LyudSeaNames().WaveTable, WaveTable);
		}
	}
	const int32 W = TableHalf * 2;
	FLyudWaveUpload* Block = GLyudWaveUploads.Take();
	FLinearColor* Data = Block->Data;
	FMemory::Memzero(Data, sizeof(FLinearColor) * W * 2);
	auto Put = [&](const std::vector<LyudWeather::FWaveTrain>& Set, int32 Col0)
	{
		for (int32 I = 0; I < FMath::Min<int32>(Set.size(), TableHalf); I++)
		{
			const LyudWeather::FWaveTrain& T = Set[I];
			Data[Col0 + I] = FLinearColor(T.DirX, T.DirY, T.K, T.Amp);
			Data[W + Col0 + I] = FLinearColor(T.Omega, T.Phase, T.Lambda, 0.f);
		}
	};
	Put(Field->Geo, 0);
	Put(Field->Detail, TableHalf);
	Block->Region = FUpdateTextureRegion2D(0, 0, 0, 0, W, 2);
	WaveTable->UpdateTextureRegions(0, 1, &Block->Region, W * sizeof(FLinearColor), sizeof(FLinearColor), (uint8*)Data,
		[](uint8* Src, const FUpdateTextureRegion2D*) { GLyudWaveUploads.Give(reinterpret_cast<FLyudWaveUpload*>(Src)); });

	if (SeaMID)
	{
		SeaMID->SetVectorParameterValue(LyudSeaNames().SeaParams, FLinearColor(Field->Chop, Field->Hs, (float)Field->Geo.size(), (float)Field->Detail.size()));
	}
}

void ALyudSea::StepDepthMap(int32 Budget)
{
	UWorld* World = GetWorld();
	if (!World || IsDepthReady())
	{
		return;
	}
	if (!bDepthStarted)
	{
		FBox Box(ForceInit);
		for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
		{
			Box += It->GetComponentsBoundingBox(true);
		}
		// other ground the sea stands on (the railway's bank near the coast, its island: components tagged LyudSeaBed)
		if (Box.IsValid)
		{
			static const FName SeaBedTag(TEXT("LyudSeaBed"));   // built once, not per hit / component
			for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
			{
				if (It->GetWorld() == World && It->ComponentHasTag(SeaBedTag) && It->IsRegistered())
				{
					Box += It->Bounds.GetBox();
				}
			}
		}
		if (!Box.IsValid)
		{
			return;
		}
		bDepthStarted = true;
		DepthMin = FVector2D(Box.Min) * 0.01;
		const FVector2D Size = FVector2D(Box.Max - Box.Min) * 0.01;
		DepthW = FMath::Clamp(FMath::CeilToInt(Size.X / DepthCellM), 2, 1024);
		DepthH = FMath::Clamp(FMath::CeilToInt(Size.Y / DepthCellM), 2, 1024);
		DepthSize = Size;
		Depth.Init(OpenSeaDepthM, DepthW * DepthH);
		DepthRow = 0;
		DepthCol = 0;
	}
	const float SeaZ = GetActorLocation().Z;
	const double StartTime = FPlatformTime::Seconds();
	// in play also a time budget (a complex trace is ~5-12 us: 8000 of them were a 50-100 ms frame); the cells
	// and their values are the same, only spread over more frames
	const float MaxMs = World->IsGameWorld() ? CVarSeaDepthMapMs.GetValueOnGameThread() : 0.f;
	const double EndTime = MaxMs > 0.f ? StartTime + MaxMs * 0.001 : 0.0;
	int32 Done = 0;
	while (DepthRow < DepthH && Done < Budget)
	{
		const double Y = DepthMin.Y + (DepthRow + 0.5) * DepthSize.Y / DepthH;
		for (; DepthCol < DepthW && Done < Budget; DepthCol++, Done++)
		{
			const int32 X = DepthCol;
			const FVector P((DepthMin.X + (X + 0.5) * DepthSize.X / DepthW) * 100.0, Y * 100.0, 0.0);
			bool bOk;
			const float Ground = GroundZ(P.X, P.Y, bOk);
			Depth[DepthRow * DepthW + X] = bOk ? (SeaZ - Ground) * 0.01f : OpenSeaDepthM;
			if (EndTime > 0.0 && (Done & 31) == 31 && FPlatformTime::Seconds() > EndTime)
			{
				Done = Budget;   // out of time: go on from the next cell next frame
			}
		}
		if (DepthCol >= DepthW)
		{
			DepthCol = 0;
			DepthRow++;
		}
	}
	if (IsDepthReady())
	{
		UploadDepthMap();
		UE_LOG(LogTemp, Log, TEXT("LyudSea: depth map %dx%d over %.0fx%.0f m read (last slice %.1f ms)"), DepthW, DepthH, DepthSize.X, DepthSize.Y,
			(FPlatformTime::Seconds() - StartTime) * 1000.0);
	}
}

float ALyudSea::GroundZ(double X, double Y, bool& bOk) const
{
	// the ground only (the landscape, and what is tagged LyudSeaBed: the railway's bank and island): a pier, a boulder or a tree is not the bed
	bOk = false;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const float SeaZ = GetActorLocation().Z;
	// This runs per depth-map cell, per seabed sample and per fish bed cell, so the game thread reuses one hit list
	// instead of allocating a fresh one for every trace. Any other thread keeps its own local list.
	static TArray<FHitResult> GameThreadHits;
	TArray<FHitResult> LocalHits;
	TArray<FHitResult>& Hits = IsInGameThread() ? GameThreadHits : LocalHits;
	Hits.Reset();
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LyudSeaGround), true);
	World->LineTraceMultiByObjectType(Hits, FVector(X, Y, SeaZ + 15000.0), FVector(X, Y, SeaZ - 8000.0), Objects, Params);
	static const FName SeaBedTag(TEXT("LyudSeaBed"));   // built once, not per hit / component
	for (const FHitResult& H : Hits)
	{
		if (H.GetActor() && (H.GetActor()->IsA<ALandscapeProxy>() || (H.GetComponent() && H.GetComponent()->ComponentHasTag(SeaBedTag))))
		{
			bOk = true;
			return float(H.ImpactPoint.Z);
		}
	}
	return 0.f;
}

void ALyudSea::FindPools()
{
	// Priority flood (Barnes et al. 2014) from the water that never leaves (deeper than the lowest springs) and
	// the map's edges: each cell's spill level is the lowest rim it would have to climb over to reach the sea.
	// A cell under its spill level is in a hollow the ebb cannot drain; it keeps that much water (PoolW).
	const int32 N = DepthW * DepthH;
	PoolW.Init(0.f, N);
	TArray<float> Fill;
	Fill.SetNumUninitialized(N);
	TArray<uint8> Done;
	Done.Init(0, N);
	struct FCell { float H; int32 I; };
	struct FLower { bool operator()(const FCell& A, const FCell& B) const { return A.H < B.H; } };
	TArray<FCell> Heap;
	const float Always = -float(LyudTide::SpringLowM) + 0.3f;
	for (int32 I = 0; I < N; I++)
	{
		const int32 X = I % DepthW, Y = I / DepthW;
		if (Depth[I] > Always || X == 0 || Y == 0 || X == DepthW - 1 || Y == DepthH - 1)
		{
			Fill[I] = -Depth[I];
			Done[I] = 1;
			Heap.HeapPush({ Fill[I], I }, FLower());
		}
	}
	while (Heap.Num())
	{
		FCell C;
		Heap.HeapPop(C, FLower(), EAllowShrinking::No);
		const int32 X = C.I % DepthW, Y = C.I / DepthW;
		static const int32 DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
		for (int32 K = 0; K < 4; K++)
		{
			const int32 NX = X + DX[K], NY = Y + DY[K];
			if (NX < 0 || NY < 0 || NX >= DepthW || NY >= DepthH)
			{
				continue;
			}
			const int32 J = NY * DepthW + NX;
			if (Done[J])
			{
				continue;
			}
			Done[J] = 1;
			Fill[J] = FMath::Max(-Depth[J], C.H);
			Heap.HeapPush({ Fill[J], J }, FLower());
		}
	}
	// only on the tidal flat: the hollow's water under the datum, not ponds on dry land
	int32 Pools = 0;
	for (int32 I = 0; I < N; I++)
	{
		const float W = Fill[I] + Depth[I];
		if (W > 0.02f && Fill[I] < -0.05f && Depth[I] < Always)
		{
			PoolW[I] = W;
			Pools++;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LyudSea: %d depth cells hold tide pools at low water"), Pools);
}

void ALyudSea::UploadDepthMap()
{
	FindPools();
	DepthTex = UTexture2D::CreateTransient(DepthW, DepthH, PF_G16R16F, TEXT("T_LyudSeaDepth"));
	DepthTex->SRGB = false;
	DepthTex->Filter = TF_Bilinear;
	DepthTex->NeverStream = true;
	DepthTex->AddressX = TA_Clamp;
	DepthTex->AddressY = TA_Clamp;
	DepthTex->UpdateResource();
	// r = depth under the datum, g = water a hollow keeps at low tide (tools/sea/sea_hlsl.py Lyud.Water)
	FFloat16* Data = new FFloat16[DepthW * DepthH * 2];
	for (int32 I = 0; I < DepthW * DepthH; I++)
	{
		Data[I * 2] = FFloat16(Depth[I]);
		Data[I * 2 + 1] = FFloat16(PoolW[I]);
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, DepthW, DepthH);
	DepthTex->UpdateTextureRegions(0, 1, Region, DepthW * sizeof(FFloat16) * 2, sizeof(FFloat16) * 2, (uint8*)Data,
		[](uint8* Src, const FUpdateTextureRegion2D* Regions) { delete[] (FFloat16*)Src; delete Regions; });
	bDepthUploaded = true;
	if (SeaMID)
	{
		SeaMID->SetTextureParameterValue(LyudSeaNames().DepthMap, DepthTex);
		SeaMID->SetVectorParameterValue(LyudSeaNames().DepthRect, FLinearColor(DepthMin.X, DepthMin.Y, 1.0 / DepthSize.X, 1.0 / DepthSize.Y));
	}
	// the ground draws the pools the ebb leaves (M_Ground: standing water in the hollows over the sea's level)
	for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
	{
		It->SetLandscapeMaterialTextureParameterValue(TEXT("TidePools"), DepthTex);
		It->SetLandscapeMaterialVectorParameterValue(TEXT("PoolRect"), FLinearColor(DepthMin.X, DepthMin.Y, 1.0 / DepthSize.X, 1.0 / DepthSize.Y));
	}
}

float ALyudSea::DepthAtM(double XM, double YM) const
{
	if (XM * 100.0 < LandSideX)
	{
		return -10.f;
	}
	if (!IsDepthReady())
	{
		return OpenSeaDepthM;
	}
	// bilinear between cell centres, the same as the material's sampler
	const double U = (XM - DepthMin.X) / DepthSize.X * DepthW - 0.5, V = (YM - DepthMin.Y) / DepthSize.Y * DepthH - 0.5;
	if (U < -0.5 || V < -0.5 || U > DepthW - 0.5 || V > DepthH - 0.5)
	{
		return OpenSeaDepthM;
	}
	const int32 X0 = FMath::Clamp(FMath::FloorToInt(U), 0, DepthW - 1), Y0 = FMath::Clamp(FMath::FloorToInt(V), 0, DepthH - 1);
	const int32 X1 = FMath::Min(X0 + 1, DepthW - 1), Y1 = FMath::Min(Y0 + 1, DepthH - 1);
	const float FX = FMath::Clamp(float(U - X0), 0.f, 1.f), FY = FMath::Clamp(float(V - Y0), 0.f, 1.f);
	const float A = FMath::Lerp(Depth[Y0 * DepthW + X0], Depth[Y0 * DepthW + X1], FX);
	const float B = FMath::Lerp(Depth[Y1 * DepthW + X0], Depth[Y1 * DepthW + X1], FX);
	return FMath::Lerp(A, B, FY);
}

float ALyudSea::DepthAt(const FVector& Location) const
{
	return WaterDepthAtM(Location.X * 0.01, Location.Y * 0.01) * 100.f;
}

float ALyudSea::DepthAtLevel(const FVector& Location, float WaterZ) const
{
	return DepthAtM(Location.X * 0.01, Location.Y * 0.01) * 100.f + (WaterZ - DatumZ());
}

float ALyudSea::LowWaterZ() const
{
	return DatumZ() + float(LyudTide::SpringLowM) * 100.f;
}

void ALyudSea::UpdateTide(float DeltaSeconds)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float Speed = CVarTideSpeed.GetValueOnGameThread();
	if (Speed != 1.f)
	{
		TideExtraHours += double(Speed - 1.f) * DeltaSeconds / 3600.0;
	}
	TideAge += DeltaSeconds;
	// a hold on its way in or out moves the water every frame
	const bool bHoldWanted = bTideHoldWanted && TideHolder.IsValid();
	const bool bHoldMoving = TideHoldK != (bHoldWanted ? 1.f : 0.f);
	if (TideAge < 0.2f && Speed == 1.f && !bHoldMoving)
	{
		return;
	}
	// (an eased hold steps by real time: TideAge is also set huge to ask for an update at once)
	const float HoldStep = FMath::Min(TideAge, 0.25f);
	// the mean level eases to its target (winter's lower sea; lyud.Sea.MeanLevel pins it)
	const float MeanPin = CVarSeaMeanLevel.GetValueOnGameThread();
	if (MeanPin > -9000.f)
	{
		MeanOffsetNowCm = MeanOffsetTargetCm = MeanPin;
	}
	else
	{
		MeanOffsetNowCm = MeanOffsetRateCmS > 0.f ? FMath::FInterpConstantTo(MeanOffsetNowCm, MeanOffsetTargetCm, TideAge, MeanOffsetRateCmS) : MeanOffsetTargetCm;
	}
	TideAge = 0.f;
	if (!Sky.IsValid())
	{
		TActorIterator<ALyudSky> It(World);
		Sky = It ? *It : nullptr;
	}
	// the sky's clock (with lyud.SkyHourOffset), so a shot of a night shows that night's tide
	double Lon = 20.40, Utc = 2.0;
	FDateTime Local = UGameCalendar::NowIn(World);
	if (const ALyudSky* S = Sky.Get())
	{
		Local = S->ShownTime();
		Lon = S->LongitudeDeg;
		Utc = S->UtcOffsetHours;
	}
	const FDateTime When = Local - FTimespan::FromHours(Utc) + FTimespan::FromHours(TideExtraHours);
	const LyudTide::FState T = LyudTide::At(When, Lon);
	TideCm = float(T.LevelM) * 100.f + MeanOffsetNowCm;
	TideLowCm = float(T.LowM) * 100.f + MeanOffsetNowCm;
	TideSpringK = float(T.Spring);
	bTideRising = T.bRising;
	WetLineCm = float(LyudTide::RecentHighM(When, Lon, 1.0)) * 100.f + MeanOffsetNowCm;
	const float Pin = CVarTideOverride.GetValueOnGameThread();
	if (!FMath::IsNaN(Pin) && Pin > -900.f)
	{
		TideCm = FMath::Min(Pin, 0.f) * 100.f;
		// as if on the ebb: the sand a little above the pinned water is still wet
		WetLineCm = FMath::Min(TideCm + 120.f, 0.f);
	}
	// the cruise's hold: the water at the datum while the hero is at the standing ship (SetTideHold)
	TrueTideCm = TideCm;
	TideHoldK = float(LyudShipSea::StepHold(TideHoldK, bHoldWanted, HoldStep, TideHoldBlend));
	if (TideHoldK > 0.f)
	{
		TideCm = float(LyudShipSea::Held(TideCm, TideHoldK));
		WetLineCm = float(LyudShipSea::Held(WetLineCm, TideHoldK));
	}
	// the water volume's top rides the tide (moved only by whole centimetres: it is a big box)
	if (WaterVolume && FMath::Abs(VolumeTideCm - TideCm) > 2.f)
	{
		VolumeTideCm = TideCm;
		FVector At = WaterVolume->GetActorLocation();
		At.Z = SeaLevel() - WaterVolumeDepth * 0.5;
		WaterVolume->SetActorLocation(At);
	}
}

void ALyudSea::SetTideHold(const UObject* Owner, bool bHold, float BlendSeconds)
{
	if (!bHold && TideHolder.IsValid() && TideHolder.Get() != Owner)
	{
		return;   // another owner's hold is not this one's to lift
	}
	TideHolder = bHold ? Owner : nullptr;
	bTideHoldWanted = bHold;
	TideHoldBlend = FMath::Max(BlendSeconds, 0.f);
	if (TideHoldBlend <= 0.f)
	{
		TideAge = 1e9f;   // at once, on the next tick
	}
}

void ALyudSea::SetCalmFootprint(const FVector2D& CentreCm, float YawDeg, float HalfLenCm, float HalfWidCm, float EdgeCm, float KeepCm)
{
	const double Yaw = FMath::DegreesToRadians(double(YawDeg));
	Calm->CX = CentreCm.X * 0.01;
	Calm->CY = CentreCm.Y * 0.01;
	Calm->DirX = FMath::Cos(Yaw);
	Calm->DirY = FMath::Sin(Yaw);
	Calm->HalfLen = FMath::Max(HalfLenCm, 0.f) * 0.01;
	Calm->HalfWid = FMath::Max(HalfWidCm, 0.f) * 0.01;
	Calm->Edge = FMath::Max(EdgeCm, 10.f) * 0.01;
	CalmKeepM = FMath::Max(KeepCm, 0.f) * 0.01f;
	PushCalm();
}

void ALyudSea::PushCalm()
{
	// how much of this sea may stay inside the patch; the material and SampleSurface read the same eight numbers
	ForgetSample();
	Calm->Inner = LyudWeather::FCalmFootprint::InnerFor(Field->Hs, CalmKeepM);
	if (SeaMID)
	{
		SeaMID->SetVectorParameterValue(LyudSeaNames().CalmA, FLinearColor(float(Calm->CX), float(Calm->CY), float(Calm->DirX), float(Calm->DirY)));
		SeaMID->SetVectorParameterValue(LyudSeaNames().CalmB, FLinearColor(float(Calm->HalfLen), float(Calm->HalfWid), float(Calm->Edge), Calm->Inner));
	}
}

float ALyudSea::CalmAt(const FVector& Location) const
{
	return Calm->At(Location.X * 0.01, Location.Y * 0.01);
}

void ALyudSea::SetSeaStateCap(float MaxHsM)
{
	MaxHsM = FMath::Max(MaxHsM, 0.f);
	if (MaxHsM != HsCapM)
	{
		HsCapM = MaxHsM;
		HsCapWind = -1.f;
		WaveAge = 1e9f;   // grow the sea again on the next tick
	}
}

void ALyudSea::SetLevelOffset(float Cm, float BlendSeconds)
{
	if (bMeanOffsetSet && FMath::Abs(Cm - MeanOffsetTargetCm) < 0.1f)
	{
		return;
	}
	MeanOffsetTargetCm = Cm;
	MeanOffsetRateCmS = BlendSeconds > 0.f && bMeanOffsetSet ? FMath::Abs(Cm - MeanOffsetNowCm) / BlendSeconds : 0.f;
	if (MeanOffsetRateCmS <= 0.f)
	{
		MeanOffsetNowCm = Cm;
	}
	bMeanOffsetSet = true;
	TideAge = 1e9f;   // apply on the next tick
}

void ALyudSea::UpdateLook(float DeltaSeconds)
{
	// what the water's colour follows (the material's SeaLook): the cloud over it (grey-green, desaturated, darker),
	// the sea state (a storm: dark slate, turbid, more foam), the season (winter colder and greyer, summer brighter)
	// and the night. The light and the sky it mirrors change it by themselves (sunset, moonlight); this is the
	// water's own body colour.
	FLinearColor Want(0.f, 0.f, 0.f, 0.f);
	if (const ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		const FLyudSkyWeather Sky0 = W->GetSky();
		Want.R = FMath::Clamp(Sky0.Cloud + 0.3f * FMath::Min(Sky0.Rain / 4.f, 1.f), 0.f, 1.f);
		Want.G = FMath::Max(FMath::SmoothStep(1.6f, 3.5f, Field->Hs), 0.6f * Sky0.Thunder);
	}
	else
	{
		Want.G = FMath::SmoothStep(1.6f, 3.5f, Field->Hs);
	}
	FDateTime Local = UGameCalendar::NowIn(GetWorld());
	float SunAlt = 30.f;
	if (const ALyudSky* S = Sky.Get())
	{
		Local = S->ShownTime();
		SunAlt = S->SunAltitude();
	}
	// coldest water late February, warmest early August
	Want.B = FMath::Cos(2.f * PI * float(Local.GetDayOfYear() - 50) / 365.f);
	Want.A = 1.f - FMath::SmoothStep(-6.f, 4.f, SunAlt);
	const float T = CVarSeaLookSeconds.GetValueOnGameThread();
	if (!bLookSet || T <= 0.f)
	{
		LookNow = Want;
		bLookSet = true;
	}
	else
	{
		const float K = 1.f - FMath::Exp(-DeltaSeconds / T);
		LookNow = LookNow + (Want - LookNow) * K;
	}
	if (SeaMID)
	{
		SeaMID->SetVectorParameterValue(LyudSeaNames().SeaLook, LookNow);
	}
}

void ALyudSea::UpdateUnderLook(float LowSun, bool bOpen)
{
	// the water round a diver follows the same look as its colour from above (LookNow: overcast, storm, season,
	// night), eased over the same minutes:
	// - under cloud the light is the sky's alone: dimmer, greyer, and no sun to make caustics or shafts;
	// - a storm stirs up silt: murkier (shorter sight), a paler grey-green;
	// - the season: the summer's bloom turns the water a yellower green and cuts the sight a little; the winter's water
	//   is clearest and bluest;
	// - at night what light there is (the moon's) is a cold blue-grey; a low sun warms the light that comes down.
	const float Overcast = FMath::Clamp(LookNow.R, 0.f, 1.f);
	const float Storm = FMath::Clamp(LookNow.G, 0.f, 1.f);
	const float Summer = FMath::Clamp(-LookNow.B, 0.f, 1.f);
	const float Winter = FMath::Clamp(LookNow.B, 0.f, 1.f);
	const float Night = FMath::Clamp(LookNow.A, 0.f, 1.f);
	const FLinearColor Base(UnderBaseColor.R, UnderBaseColor.G, UnderBaseColor.B, 1.f);
	FLinearColor C = Base;
	C = FMath::Lerp(C, FLinearColor(0.17f, 0.27f, 0.17f, 1.f), 0.35f * Summer);
	C = FMath::Lerp(C, FLinearColor(0.13f, 0.24f, 0.26f, 1.f), 0.3f * Winter);
	const float Grey = (C.R + C.G + C.B) / 3.f;
	C = FMath::Lerp(C, FLinearColor(Grey, Grey, Grey, 1.f), FMath::Min(0.35f * Overcast + 0.3f * Storm, 0.6f));
	C *= (1.f - 0.25f * Overcast) * (1.f + 0.15f * Storm);
	const float Warm = LowSun * (1.f - Overcast) * 0.7f;
	C *= FMath::Lerp(FLinearColor::White, FLinearColor(1.25f, 1.f, 0.75f, 1.f), Warm);
	C = FMath::Lerp(C, FLinearColor(0.10f, 0.18f, 0.30f, 1.f), 0.6f * Night);
	C.A = 1.f;
	UnderFog = C;
	const float SunShare = bOpen ? FMath::Square(1.f - Overcast) * (1.f - 0.7f * Storm) * (1.f - Night) : 0.f;
	const FLinearColor SunTint = FMath::Lerp(FLinearColor::White, FLinearColor(1.2f, 0.95f, 0.7f, 1.f), LowSun);
	UnderSun = FLinearColor(SunTint.R, SunTint.G, SunTint.B, SunShare);
	const float Turbid = 0.25f * Storm + 0.06f * Summer;
	UnderK = FLinearColor(Turbid, (float)FMath::Clamp(CVarUnderShafts.GetValueOnGameThread(), 0, 8),
		FMath::Max(CVarUnderCaustics.GetValueOnGameThread(), 0.f), 0.35f);
}

double ALyudSea::WaveClock() const
{
	return Field->Wrap(Clock);
}

FLyudSeaSample ALyudSea::SampleSurface(const FVector& Location) const
{
	const float SeaZ = SeaLevel();
	if (SampleMemoFrame == GFrameCounter && SampleMemoAt == Location && SampleMemoSeaZ == SeaZ)
	{
		return SampleMemo;
	}
	FLyudSeaSample S;
	const double X = Location.X * 0.01, Y = Location.Y * 0.01;
	const float D = WaterDepthAtM(X, Y);
	S.Depth = D * 100.f;
	S.SurfaceZ = SeaZ;
	S.bIsSea = D > 0.f && Location.X >= LandSideX;
	if (S.bIsSea)
	{
		const LyudWeather::FSeaSurface W = Field->SurfaceAt(X, Y, WaveClock(), D, Calm->At(X, Y));
		S.SurfaceZ = SeaZ + W.Height * 100.f;
		S.Normal = FVector(W.Normal[0], W.Normal[1], W.Normal[2]);
		S.Velocity = FVector(W.Velocity[0], W.Velocity[1], W.Velocity[2]) * 100.f;
	}
	S.Immersion = S.SurfaceZ - Location.Z;
	SampleMemo = S;
	SampleMemoAt = Location;
	SampleMemoSeaZ = SeaZ;
	SampleMemoFrame = GFrameCounter;
	return S;
}

float ALyudSea::WaveHeight() const { return Field->Hs * 100.f; }
float ALyudSea::SeaWindSpeed() const { return Field->WindSpeed; }

bool ALyudSea::ViewLocation(FVector& Out) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (World->IsGameWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				Out = PC->PlayerCameraManager->GetCameraLocation();
				return true;
			}
		}
	}
	if (World->ViewLocationsRenderedLastFrame.Num() > 0)
	{
		Out = World->ViewLocationsRenderedLastFrame[0];
		return true;
	}
	return false;
}

void ALyudSea::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	GSea = this;
	GNoSeaWorld.Reset();
	AppliedQuality = -2;
	ApplyQuality(CVarSeaQuality.GetValueOnGameThread());
}

void ALyudSea::BeginPlay()
{
	Super::BeginPlay();
	GSea = this;
	GNoSeaWorld.Reset();
	if (!SurfaceMesh)
	{
		AppliedQuality = -2;
	}
	ApplyQuality(CVarSeaQuality.GetValueOnGameThread());
	Collection = LoadObject<UMaterialParameterCollection>(nullptr, SeaCollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (bWaterVolume)
	{
		SpawnWaterVolume();
	}
}

void ALyudSea::SpawnWaterVolume()
{
	UWorld* World = GetWorld();
	if (!World || WaterVolume)
	{
		return;
	}
	// a box of water from the land side out to the edge of the sea, sea level down to WaterVolumeDepth;
	// the volume's brush is a simple box body built here (no editor brush in a game)
	const double East = FMath::Max<double>(LandSideX, -OuterRadius), West = OuterRadius;
	const FVector Size(West - East, OuterRadius * 2.0, WaterVolumeDepth);
	const FVector Center((East + West) * 0.5, GetActorLocation().Y, SeaLevel() - WaterVolumeDepth * 0.5);
	FActorSpawnParameters P;
	P.Name = TEXT("LyudSeaWater");
	APhysicsVolume* V = World->SpawnActor<APhysicsVolume>(Center, FRotator::ZeroRotator, P);
	if (!V)
	{
		return;
	}
	V->bWaterVolume = true;
	V->FluidFriction = FluidFriction;
	V->Priority = 10;
	UBrushComponent* B = V->GetBrushComponent();
	UBodySetup* Body = NewObject<UBodySetup>(B, TEXT("SeaWaterBody"), RF_Transient);
	Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	Body->AggGeom.BoxElems.Add(FKBoxElem(Size.X, Size.Y, Size.Z));
	Body->CreatePhysicsMeshes();
	B->BrushBodySetup = Body;
	B->SetMobility(EComponentMobility::Movable);
	B->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	B->SetGenerateOverlapEvents(true);
	B->RecreatePhysicsState();
	B->UpdateBounds();
	WaterVolume = V;
	VolumeTideCm = TideCm;
	UE_LOG(LogTemp, Log, TEXT("LyudSea: water volume %s, %.0f x %.0f x %.0f m"), *Center.ToString(), Size.X * 0.01, Size.Y * 0.01, Size.Z * 0.01);
}

void ALyudSea::KeepSwimmerHeadUp(float DeltaSeconds)
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* C = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	UCharacterMovementComponent* Move = C ? C->GetCharacterMovement() : nullptr;
	USceneComponent* Root = C ? C->GetRootComponent() : nullptr;
	if (bHoldingSwimmer && Swimmer.Get() != C)
	{
		// the player took another body (a bird flown from the water): the one held lets the volumes find him again
		if (USceneComponent* OldRoot = Swimmer.IsValid() ? Swimmer->GetRootComponent() : nullptr)
		{
			OldRoot->SetShouldUpdatePhysicsVolume(true);
			OldRoot->UpdatePhysicsVolume(true);
		}
		bHoldingSwimmer = false;
		Swimmer.Reset();
	}
	if (!Move || !Root || !PC->PlayerCameraManager || !WaterVolume)
	{
		return;
	}
	// a dry room under the bed (the water volume reaches down past it) or a scripted move: not the sea's to hold
	// a holder that died while scripted: its weak key is stale, not null, so Remove(nullptr) never found it
	for (auto It = ScriptHolders.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	if (ScriptHolders.Num() > 0 || IsInDryZone(C->GetActorLocation()))
	{
		bHoldingSwimmer = false;
		Root->SetShouldUpdatePhysicsVolume(false);
		if (Root->GetPhysicsVolume() == WaterVolume)
		{
			Root->SetPhysicsVolume(World->GetDefaultPhysicsVolume(), true);
		}
		if (Move->IsSwimming() && ScriptHolders.Num() == 0)
		{
			Move->SetMovementMode(MOVE_Falling);
		}
		bKeptDry = true;
		return;
	}
	if (bKeptDry)
	{
		bKeptDry = false;
		Root->SetShouldUpdatePhysicsVolume(true);
		Root->UpdatePhysicsVolume(true);
	}
	// The water volume's flat top knows nothing of the waves: a swimmer lifted on a crest would pop out of
	// it, fall, drop back in. So while the player's body is in the sea and the water is deeper than a
	// standing man's chest, the sea holds them in its water itself; shallower, they find their feet.
	const FVector At = C->GetActorLocation();
	const FLyudSeaSample Here = SampleSurface(At);
	const float Bottom = At.Z - C->GetSimpleCollisionHalfHeight();
	// a body held with no movement (seated in a boat low on the water, AHeroCharacter::SitOn): the seat's, not the sea's
	// (made to swim, he was tugged between the seat and the water and swam on in the boat)
	const bool bInSea = Here.bIsSea && Here.Depth > SwimMinDepth && Bottom < Here.SurfaceZ - 10.f && Move->MovementMode != MOVE_None;
	if (!bInSea)
	{
		if (bHoldingSwimmer && Swimmer.Get() == C)
		{
			Root->SetShouldUpdatePhysicsVolume(true);
			Root->UpdatePhysicsVolume(true);
		}
		bHoldingSwimmer = false;
		return;
	}
	if (!bHoldingSwimmer || Swimmer.Get() != C)
	{
		bHoldingSwimmer = true;
		Swimmer = C;
		Root->SetShouldUpdatePhysicsVolume(false);
	}
	if (Root->GetPhysicsVolume() != WaterVolume)
	{
		Root->SetPhysicsVolume(WaterVolume, true);
	}
	if (!Move->IsSwimming())
	{
		Move->SetMovementMode(MOVE_Swimming);
	}
	if (SwimEyeClearance <= 0.f || bSwimmerDiving)
	{
		return;
	}
	// the eyes ride the waves: a swimming body floats with its head out, whatever put it in the water
	// (a fall, the hand-over from a drowned bird)
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	// under the winter's sea ice there is no surface to come up to (ULyudSwimComponent holds the head under it)
	if (const ULyudWinterSubsystem* Winter = ULyudWinterSubsystem::Get(this); Winter && Winter->GetIceAt(Eye) >= 0.5f)
	{
		return;
	}
	const FLyudSeaSample S = SampleSurface(Eye);
	const float Want = S.SurfaceZ + SwimEyeClearance;
	if (Eye.Z >= Want)
	{
		return;
	}
	const float NewZ = Want - Eye.Z > 40.f ? Want : FMath::FInterpTo(Eye.Z, Want, DeltaSeconds, 12.f);
	C->AddActorWorldOffset(FVector(0.0, 0.0, NewZ - Eye.Z), false, nullptr, ETeleportType::TeleportPhysics);
	FVector V = Move->Velocity;
	V.Z = FMath::Max(V.Z, S.Velocity.Z);
	Move->Velocity = V;
}

bool ALyudSea::IsSwimmable(const FVector& Location) const
{
	const FLyudSeaSample S = SampleSurface(Location);
	return S.bIsSea && S.Immersion > 0.f && Location.Z > SeaLevel() - S.Depth;
}

void ALyudSea::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GSea.Get() == this)
	{
		GSea.Reset();
	}
	if (WaterVolume)
	{
		WaterVolume->Destroy();
		WaterVolume = nullptr;
	}
	Super::EndPlay(Reason);
}

void ALyudSea::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bOn = CVarSea.GetValueOnGameThread() != 0;
	Surface->SetVisibility(bOn);
	Seabed->SetActive(bOn);
	if (!bOn)
	{
		Underwater->BlendWeight = 0.f;
		// (the soundscape's muffle reads it: off, it stayed muffled as if still under)
		bCameraUnder = false;
		return;
	}
	ApplyQuality(CVarSeaQuality.GetValueOnGameThread());
	Clock += DeltaSeconds;
	UpdateTide(DeltaSeconds);

	// the ground under the sea: a few dozen rows a frame until it is all read
	StepDepthMap(GetWorld() && GetWorld()->IsGameWorld() ? 8000 : 30000);

	WaveAge += DeltaSeconds;
	if (WaveAge > 0.5f)
	{
		WaveAge = 0.f;
		UpdateWaves(false);
	}
	if (!DriftVel.IsZero())
	{
		// the cruise: the pattern streams past the standing ship (the table is 4 KB, sent every frame while it moves, from
		// pooled blocks: UploadWaveTable allocates nothing once the pool is warm)
		DriftX += DriftVel.X * DeltaSeconds;
		DriftY += DriftVel.Y * DeltaSeconds;
		bDrifted = true;
		WriteDriftPhases();
		UploadWaveTable();
	}
	// the clock, the tide, the depth map and the waves have stepped: a sample taken earlier this frame is stale
	ForgetSample();
	EnsureMaterial();

	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		KeepSwimmerHeadUp(DeltaSeconds);
	}
	FVector Eye;
	if (ViewLocation(Eye))
	{
		// the rings follow the eye in whole fine cells, so the near water does not swim
		const double Snap = MinStepCm * 2.0;
		Surface->SetWorldLocation(FVector(FMath::GridSnap(Eye.X, Snap), FMath::GridSnap(Eye.Y, Snap), SeaLevel()));
		const FLyudSeaSample S = SampleSurface(Eye);
		bCameraUnder = S.bIsSea && S.Immersion > 2.f && !IsInDryZone(Eye);
		Underwater->BlendWeight = bCameraUnder ? 1.f : 0.f;
		float Light = 1.f;
		if (bCameraUnder)
		{
			// the light coming down through the surface: full by day, a glimmer at night
			if (!Sky.IsValid())
			{
				TActorIterator<ALyudSky> It(GetWorld());
				Sky = It ? *It : nullptr;
			}
			const float Alt = Sky.IsValid() ? Sky->SunAltitude() : 30.f;
			Light = 0.03f + 0.97f * FMath::SmoothStep(-4.f, 12.f, Alt);
			// under the sea bed (the flooded airlock and its shafts): lamps, not the sun, light it
			const bool bOpen = Eye.Z > SeaLevel() - S.Depth - 60.f;
			UpdateUnderLook(Sky.IsValid() ? Sky->LowSun() : 0.f, bOpen);
			if (UnderMID)
			{
				UnderMID->SetScalarParameterValue(LyudSeaNames().Light, Light);
				UnderMID->SetVectorParameterValue(LyudSeaNames().WaterColor, UnderFog);
				UnderMID->SetVectorParameterValue(LyudSeaNames().Tint, UnderSun);
				UnderMID->SetVectorParameterValue(LyudSeaNames().UnderK, UnderK);
				UnderMID->SetScalarParameterValue(LyudSeaNames().Open, bOpen ? 1.f : 0.f);
			}
		}
		if (SeaMID)
		{
			// the surface's underside (Snell's window, total reflection) is drawn while the camera is under
			SeaMID->SetVectorParameterValue(LyudSeaNames().UnderLight, FLinearColor(Light, bCameraUnder ? 1.f : 0.f, 0.f, 0.f));
			if (bCameraUnder)
			{
				// the deep water the underside mirrors outside Snell's window: the same water as the fog
				SeaMID->SetVectorParameterValue(LyudSeaNames().UnderWaterColor, UnderFog);
			}
		}
	}
	if (SeaMID)
	{
		SeaMID->SetScalarParameterValue(LyudSeaNames().DebugFoam, CVarSeaDebugFoam.GetValueOnGameThread());
		if (CVarSeaCapillary.GetValueOnGameThread() >= 0.f)
		{
			SeaMID->SetVectorParameterValue(LyudSeaNames().Glitter, FLinearColor(CVarSeaCapillary.GetValueOnGameThread(), 0.03f, 0.f, 0.f));
		}
		SeaMID->SetVectorParameterValue(LyudSeaNames().SeaClock, FLinearColor((float)WaveClock(), (float)Segments, MinStepCm * 0.01f, OpenSeaDepthM));
		SeaMID->SetScalarParameterValue(LyudSeaNames().Tide, TideCm * 0.01f);
		// the patch's numbers change only with the sea state (its Inner) or SetCalmFootprint (which pushes them itself):
		// a push forgets the frame's sample, so pushed every frame of the cruise's season it threw away the camera's
		// sample just taken above, and the seabed and the swim worked it out again
		const bool bCalm = Calm->IsSet();
		if ((bCalm || bCalmSent) && (bCalm != bCalmSent || CalmSentTo.Get() != SeaMID.Get()
			|| LyudWeather::FCalmFootprint::InnerFor(Field->Hs, CalmKeepM) != Calm->Inner))
		{
			bCalmSent = bCalm;
			CalmSentTo = SeaMID.Get();
			PushCalm();
		}
	}
	UpdateLook(DeltaSeconds);
	if (Collection)
	{
		// the dominant wave for things that sway with the sea (seabed weed, moored boats)
		LyudWeather::FWaveTrain Big;
		for (const LyudWeather::FWaveTrain& T : Field->Geo)
		{
			if (T.Amp > Big.Amp)
			{
				Big = T;
			}
		}
		UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, LyudSeaNames().Sea, FLinearColor(SeaLevel(), (float)WaveClock(), Field->Hs, Field->PeakLambda));
		// the tide for the ground (wet sand under the wet line): water now, datum, wet line (world cm), springs 0..1
		UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, LyudSeaNames().Tide, FLinearColor(SeaLevel(), DatumZ(), WetLineZ(), TideSpringK));
		UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, LyudSeaNames().SeaWave, FLinearColor(Big.DirX, Big.DirY, Big.K, Big.Amp));
		UKismetMaterialLibrary::SetScalarParameterValue(this, Collection, LyudSeaNames().SeaWaveOmega, Big.Omega);
		UKismetMaterialLibrary::SetScalarParameterValue(this, Collection, LyudSeaNames().SeaWavePhase, Big.Phase);
	}
	if (CVarSeaDebug.GetValueOnGameThread() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(0x53454121, 0.f, FColor::Cyan, GetDebugReport());
	}
}

FString ALyudSea::GetDebugReport() const
{
	FString Player;
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (const APawn* P = PC->GetPawn())
		{
			const APhysicsVolume* V = P->GetRootComponent() ? P->GetRootComponent()->GetPhysicsVolume() : nullptr;
			const ACharacter* C = Cast<ACharacter>(P);
			Player = FString::Printf(TEXT(", player in %s (water %d), movement %d"), V ? *V->GetName() : TEXT("none"), V ? (int32)V->bWaterVolume : -1,
				C && C->GetCharacterMovement() ? (int32)C->GetCharacterMovement()->MovementMode.GetValue() : -1);
		}
	}
	return Player.IsEmpty() ? GetDebugReportCore() : GetDebugReportCore() + Player;
}

FString ALyudSea::GetDebugReportCore() const
{
	const FString Ship = TideHoldK > 0.f || HsCapM > 0.f || Calm->IsSet()
		? FString::Printf(TEXT(", tide held %.2f (true %+.2f m), Hs cap %.1f m (wind %.1f), calm patch %s inner %.3f"), TideHoldK, TrueTideCm * 0.01f,
			HsCapM, HsCapWind, Calm->IsSet() ? TEXT("set") : TEXT("none"), Calm->Inner)
		: FString();
	return Ship.IsEmpty() ? GetDebugReportTide() : GetDebugReportTide() + Ship;
}

FString ALyudSea::GetDebugReportTide() const
{
	return FString::Printf(TEXT("sea: tide %+.2f m (low %.2f, wet line %+.2f, springs %.2f, %s), wind %.1f m/s, Hs %.2f m, peak %.0f m, chop %.2f, quality %d (%d geo + %d detail trains, %d segments), depth map %d/%d rows, camera %s, mean level %+.0f cm (to %+.0f), look cloud %.2f storm %.2f cold %+.2f night %.2f"),
		TideCm * 0.01f, TideLowCm * 0.01f, WetLineCm * 0.01f, TideSpringK, bTideRising ? TEXT("flood") : TEXT("ebb"),
		Field->WindSpeed, Field->Hs, Field->PeakLambda, Field->Chop, AppliedQuality, (int32)Field->Geo.size(), (int32)Field->Detail.size(), Segments,
		DepthRow, DepthH, bCameraUnder ? TEXT("under water") : TEXT("above water"), MeanOffsetNowCm, MeanOffsetTargetCm,
		LookNow.R, LookNow.G, LookNow.B, LookNow.A);
}

ULyudBuoyancyComponent::ULyudBuoyancyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	Points = { FVector(50, 50, 0), FVector(50, -50, 0), FVector(-50, 50, 0), FVector(-50, -50, 0) };
}

void ULyudBuoyancyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(GetAttachParent());
	const ALyudSea* Sea = ALyudSea::Get(this);
	if (!Body || !Sea || !Body->IsSimulatingPhysics() || Points.Num() == 0)
	{
		return;
	}
	const FTransform Xf = Body->GetComponentTransform();
	// water 1000 kg/m3: a litre under water lifts 9.81 N = 981 kg cm/s2
	const float LiftPerPoint = VolumeLitres * 981.f / Points.Num();
	int32 Under = 0;
	for (const FVector& Local : Points)
	{
		const FVector P = Xf.TransformPosition(Local);
		const FLyudSeaSample S = Sea->SampleSurface(P);
		const FVector V = Body->GetPhysicsLinearVelocityAtPoint(P);
		if (!S.bIsSea || S.Immersion <= -PointHeight * 0.5f)
		{
			Body->AddForceAtLocation(-V * AirDrag, P);
			continue;
		}
		const float Sub = FMath::Clamp(S.Immersion / PointHeight + 0.5f, 0.f, 1.f);
		Under += Sub > 0.5f;
		Body->AddForceAtLocation(FVector::UpVector * LiftPerPoint * Sub + (S.Velocity - V) * WaterDrag * Sub, P);
	}
	Submerged = float(Under) / Points.Num();
}

bool ULyudSeaSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void ULyudSeaSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!CVarSeaReplacePlane.GetValueOnGameThread() || ALyudSea::Get(&InWorld))
	{
		return;
	}
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		TArray<UStaticMeshComponent*> Comps;
		It->GetComponents(Comps);
		for (UStaticMeshComponent* C : Comps)
		{
			UMaterialInterface* M = C->GetMaterial(0);
			if (!M || !M->GetName().Contains(TEXT("M_BalticSea")))
			{
				continue;
			}
			const FBox Box = C->Bounds.GetBox();
			FActorSpawnParameters P;
			P.Name = TEXT("LyudSea");
			ALyudSea* Sea = InWorld.SpawnActor<ALyudSea>(FVector(0.0, Box.GetCenter().Y, C->GetComponentLocation().Z), FRotator::ZeroRotator, P);
			if (Sea)
			{
				Sea->LandSideX = Box.Min.X;
				C->SetVisibility(false);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				UE_LOG(LogTemp, Log, TEXT("LyudSea: replaced the flat sea %s (z %.0f, land side x %.0f)"), *It->GetName(), C->GetComponentLocation().Z, Box.Min.X);
			}
			return;
		}
	}
}

namespace
{
	/** lyud.Sea.SpawnFloat [x y z]: a 1 m wooden crate (half full of air) dropped on the water 6 m ahead of the camera, or at x y z (cm), tagged LyudFloat. */
	FAutoConsoleCommandWithWorldAndArgs GSpawnFloat(TEXT("lyud.Sea.SpawnFloat"),
		TEXT("Drop a floating 1 m crate on the sea 6 m ahead of the camera (or at x y z cm), tagged LyudFloat, to see buoyancy."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || !World->IsGameWorld())
			{
				return;
			}
			FVector At(0.0);
			if (Args.Num() >= 3)
			{
				At = FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
			}
			else if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
			{
				At = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 600.0;
				if (const ALyudSea* Sea = ALyudSea::Get(World))
				{
					At.Z = Sea->SeaLevel() + 150.0;
				}
			}
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(At, FRotator(10.0, 30.0, 5.0));
			if (!A || !Cube)
			{
				return;
			}
			A->Tags.Add(TEXT("LyudFloat"));
			UStaticMeshComponent* C = A->GetStaticMeshComponent();
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Cube);
			C->SetCollisionProfileName(TEXT("PhysicsActor"));
			C->SetSimulatePhysics(true);
			// 1 m3 of wood and air: ~450 kg, so it floats a little under half sunk
			C->SetMassOverrideInKg(NAME_None, 450.f, true);
			C->LightingChannels.bChannel1 = true;
			ULyudBuoyancyComponent* B = NewObject<ULyudBuoyancyComponent>(A, TEXT("Buoyancy"));
			B->VolumeLitres = 1000.f;
			B->PointHeight = 100.f;
			B->WaterDrag = 900.f;
			B->Points = { FVector(40, 40, -10), FVector(40, -40, -10), FVector(-40, 40, -10), FVector(-40, -40, -10),
				FVector(40, 40, 30), FVector(40, -40, 30), FVector(-40, 40, 30), FVector(-40, -40, 30) };
			B->SetupAttachment(C);
			B->RegisterComponent();
			UE_LOG(LogTemp, Log, TEXT("LyudSea: floating crate at %s"), *At.ToString());
		}));
}

void ALyudSea::SetDryZone(const UObject* Owner, const FBox& Box)
{
	if (Box.IsValid)
	{
		DryZones.Add(Owner, Box);
	}
	else
	{
		DryZones.Remove(Owner);
	}
}

bool ALyudSea::IsInDryZone(const FVector& Location) const
{
	for (const TPair<TWeakObjectPtr<const UObject>, FBox>& Z : DryZones)
	{
		if (Z.Key.IsValid() && Z.Value.IsInsideOrOn(Location))
		{
			return true;
		}
	}
	return false;
}

void ALyudSea::SetPlayerScripted(const UObject* Owner, bool bScripted)
{
	if (bScripted)
	{
		ScriptHolders.Add(Owner);
	}
	else
	{
		ScriptHolders.Remove(Owner);
	}
}

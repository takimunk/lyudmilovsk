#include "Sea/LyudUnderwater.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FishModel.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "Plants/GameCalendar.h"
#include "Sea/LyudEcosystem.h"
#include "Sea/LyudSea.h"
#include "Sea/LyudSeabed.h"
#include "Sea/LyudSwim.h"
#include "SeaCurrent.h"
#include "SeaLifeMeshes.h"
#include "Sky/LyudSky.h"
#include "StaticMeshAttributes.h"
#include "Weather/LyudWind.h"
#include "World/LyudPrefetch.h"

namespace
{
	TAutoConsoleVariable<int32> CVarSeaLife(TEXT("lyud.SeaLife"), 1, TEXT("0: no underwater life (fish, motes, the current's materials)."));
	TAutoConsoleVariable<int32> CVarSeaLifeFish(TEXT("lyud.SeaLife.Fish"), 1, TEXT("0: no fish."));
	TAutoConsoleVariable<float> CVarSeaLifeDensity(TEXT("lyud.SeaLife.Density"), 1.f, TEXT("Multiplies the fish's numbers (graphics levels: Effects)."), ECVF_Scalability);
	TAutoConsoleVariable<int32> CVarSeaLifeDebug(TEXT("lyud.SeaLife.Debug"), 0, TEXT("1: print the underwater life's state every second."));
	TAutoConsoleVariable<float> CVarCurrentSpeed(TEXT("lyud.Current.Speed"), -99.f, TEXT("Forces the current along the coast, m/s (+ north); -99 = the tide's and the wind's."));
	TAutoConsoleVariable<int32> CVarMotes(TEXT("lyud.SeaLife.Motes"), 1, TEXT("0: no motes drifting in the water (graphics levels: Effects)."), ECVF_Scalability);

	/** How each species' mesh swims in M_LyudFish (the generator's species are blender/fish/species/<Id>.py; the same
	 *  numbers are in blender/fish/swim_preview.py's look(), which plays the shader offline). */
	struct FUnderwaterLook
	{
		float Silver;
		float Amp;
		/** 1: the wave runs up and down (a porpoise's flukes), not side to side. */
		float Dorsal = 0.f;
		/** The paired fins', legs' or feet's stroke (x the fish's), its rate against the beat, and the legs' gait (1: left
		 *  against right in a wave running forward; 0: together). */
		float Paddle = 1.f, PadRate = 0.5f, Gait = 0.f;
	};

	FUnderwaterLook UnderwaterLookOf(const LyudFish::FSpecies& S)
	{
		using LyudFish::EWay;
		const FString Id = ANSI_TO_TCHAR(S.Id);
		const bool bSilver = (S.Way == EWay::School || S.Way == EWay::Surface || Id == TEXT("SeaTrout") || Id == TEXT("Salmon")
			|| Id == TEXT("Whitefish") || Id == TEXT("Roach") || Id == TEXT("Vimba"));
		// the crustaceans barely bend (a flick of the tail fan) and walk or paddle on their legs, a mysid glints and
		// beats its legs; a diving bird holds its body still and kicks with both feet at once; a porpoise beats its flukes
		// up and down; a grey seal sweeps its hind flippers side to side (a true seal), fore flippers held in
		if (S.Way == EWay::Crawler) return { 0.f, 0.02f, 0.f, 1.6f, 1.f, 1.f };
		if (S.Way == EWay::Swarm) return { 0.2f, 0.05f, 0.f, 1.6f, 1.f, 1.f };
		if (S.bBird) return { 0.f, 0.012f, 0.f, 2.6f, 1.f, 0.f };
		if (Id == TEXT("Porpoise")) return { 0.f, 0.1f, 1.f, 0.35f, 0.5f, 0.f };
		if (S.bBreathes) return { 0.f, 0.09f, 0.f, 0.35f, 0.5f, 0.f };
		return { bSilver ? 0.35f : 0.f, S.Bend > 0.8f ? 0.07f : 0.11f };
	}

	constexpr float MoteBox = 1400.f;
	constexpr int32 MoteCount = 1800;

	UStaticMesh* BuildMoteMesh(UObject* Outer)
	{
		// each mote a quad whose four corners sit on one random seed point in the box (the material spreads and wraps them)
		FMeshDescription MD;
		FStaticMeshAttributes Attr(MD);
		Attr.Register();
		TVertexAttributesRef<FVector3f> VPos = Attr.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> VNrm = Attr.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> VTan = Attr.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> VSign = Attr.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> VUV = Attr.GetVertexInstanceUVs();
		VUV.SetNumChannels(2);
		const FPolygonGroupID PG = MD.CreatePolygonGroup();
		Attr.GetPolygonGroupMaterialSlotNames()[PG] = TEXT("Motes");
		FRandomStream R(4242);
		static const FVector2f Corner[4] = { { -1.f, -1.f }, { 1.f, -1.f }, { 1.f, 1.f }, { -1.f, 1.f } };
		for (int32 M = 0; M < MoteCount; M++)
		{
			const FVector3f Seed(R.FRand() * MoteBox, R.FRand() * MoteBox, R.FRand() * MoteBox);
			const float Rnd = R.FRand();
			FVertexInstanceID VI[4];
			for (int32 K = 0; K < 4; K++)
			{
				const FVertexID V = MD.CreateVertex();
				VPos[V] = Seed;
				VI[K] = MD.CreateVertexInstance(V);
				VNrm[VI[K]] = FVector3f::UpVector;
				VTan[VI[K]] = FVector3f::XAxisVector;
				VSign[VI[K]] = 1.f;
				VUV.Set(VI[K], 0, Corner[K]);
				VUV.Set(VI[K], 1, FVector2f(Rnd, 0.f));
			}
			MD.CreateTriangle(PG, { VI[0], VI[1], VI[2] });
			MD.CreateTriangle(PG, { VI[0], VI[2], VI[3] });
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, TEXT("SM_LyudMotes"), RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Motes")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bMarkPackageDirty = false;
		Params.bBuildSimpleCollision = false;
		Params.bCommitMeshDescription = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions({ &MD }, Params);
		return Mesh;
	}

	/**
	 * lyud.Underwater.View X Y Z Pitch Yaw [Fov]: look from a camera of its own (world cm, degrees), the hero left where it is
	 * (the sea would hold a swimming hero's eyes over the waves); "lyud.Underwater.View off" gives the view back. For the
	 * offscreen tests and screenshots.
	 */
	FAutoConsoleCommandWithWorldAndArgs CmdView(TEXT("lyud.Underwater.View"), TEXT("X Y Z Pitch Yaw [Fov] (cm, deg): look from a free camera; off: back to the hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (!PC) return;
			static TWeakObjectPtr<ACameraActor> Cam;
			if (Args.Num() < 5)
			{
				if (Cam.IsValid()) Cam->Destroy();
				if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
				return;
			}
			if (!Cam.IsValid() || Cam->GetWorld() != World)
			{
				FActorSpawnParameters P;
				P.ObjectFlags |= RF_Transient;
				Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P);
				if (!Cam.IsValid()) return;
				Cam->GetCameraComponent()->bConstrainAspectRatio = false;
			}
			Cam->SetActorLocationAndRotation(FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2])),
				FRotator(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), 0.f));
			Cam->GetCameraComponent()->SetFieldOfView(Args.Num() > 5 ? FCString::Atof(*Args[5]) : 80.f);
			if (PC->GetViewTarget() != Cam.Get()) PC->SetViewTarget(Cam.Get());
		}));

	template <typename T>
	T* LoadIfThere(const TCHAR* Path)
	{
		// never load just to see whether it exists (the perf checklist): ask the package first
		const FString Package = FPackageName::ObjectPathToPackageName(FString(Path));
		return FPackageName::DoesPackageExist(Package) ? LoadObject<T>(nullptr, Path) : nullptr;
	}

	/** An asset ULyudPrefetch said is ready: in memory, never loaded here (null: it does not exist); with lyud.Prefetch 0
	 *  (the old synchronous loads, A/B) loaded now as before. */
	template <typename T>
	T* SeaLifeFind(const FString& Path)
	{
		if (T* Found = FindObject<T>(nullptr, *Path))
		{
			return Found;
		}
		static IConsoleVariable* Prefetch = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Prefetch"));
		return Prefetch && Prefetch->GetInt() == 0 ? LoadIfThere<T>(*Path) : nullptr;
	}
}

/** The water and bed the fish live in, from the sea, the ground (traced once per metre and kept) and the terrain mask. */
struct FLyudUnderwaterEnv : LyudFish::FEnv
{
	ULyudUnderwaterSubsystem* Owner = nullptr;
	TWeakObjectPtr<ALyudSea> Sea;
	float Level = 0.f;
	mutable TMap<FIntPoint, float> Beds;
	/** When a cell's trace found no ground (the landscape's collision not streamed in yet): asked again after a while. */
	mutable TMap<FIntPoint, double> Misses;

	float Cell(int32 X, int32 Y) const
	{
		const FIntPoint K(X, Y);
		if (const float* Z = Beds.Find(K))
		{
			if (*Z < 1e5f) return *Z;
			const double* At = Misses.Find(K);
			if (At && Owner->Clock - *At < 5.0) return *Z;
		}
		bool bOk = false;
		const float Z = Sea.IsValid() ? Sea->GroundZ(X * 100.0, Y * 100.0, bOk) * 0.01f : 0.f;
		if (Beds.Num() > 40000)
		{
			Beds.Reset();
			Misses.Reset();
		}
		if (bOk) Misses.Remove(K);
		else Misses.Add(K, Owner->Clock);
		return Beds.Add(K, bOk ? Z : 1e6f);
	}
	virtual bool Bed(float X, float Y, float& OutZ) const override
	{
		const int32 X0 = FMath::FloorToInt(X), Y0 = FMath::FloorToInt(Y);
		const float FX = X - X0, FY = Y - Y0;
		const float A = Cell(X0, Y0), B = Cell(X0 + 1, Y0), C = Cell(X0, Y0 + 1), D = Cell(X0 + 1, Y0 + 1);
		if (FMath::Max(FMath::Max(A, B), FMath::Max(C, D)) > 1e5f) return false;
		OutZ = FMath::Lerp(FMath::Lerp(A, B, FX), FMath::Lerp(C, D, FX), FY);
		return OutZ < Level - 0.1f;
	}
	virtual float SurfaceZ() const override { return Level; }
	virtual void Habitat(float X, float Y, float& Sand, float& Stone, float& Weed) const override
	{
		float Bz;
		const float Depth = Bed(X, Y, Bz) ? Level - Bz : 0.f;
		ULyudSeabedComponent::HabitatAt(X * 100.0, Y * 100.0, Depth, Sand, Stone, Weed);
	}
	virtual LyudFish::FV Current(const LyudFish::FV& P) const override
	{
		const FVector U = Owner->CurrentCm(FVector(P.X, P.Y, P.Z) * 100.f, false) * 0.01f;
		return LyudFish::FV(U.X, U.Y, U.Z);
	}
	TWeakObjectPtr<const ULyudEcosystem> Eco;
	virtual float Abundance(int Species, float X, float Y) const override
	{
		const ULyudEcosystem* E = Eco.Get();
		return E ? E->FishAbundance(Species, X, Y) : 1.f;
	}
};

ALyudSeaLife::ALyudSeaLife()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* ALyudSeaLife::SpeciesMesh(int32 Species)
{
	if (Fish.Num() < LyudFish::NumSpecies()) Fish.SetNum(LyudFish::NumSpecies());
	if (MeshLength.Num() < LyudFish::NumSpecies()) MeshLength.Init(0.f, LyudFish::NumSpecies());
	if (Fish[Species]) return Fish[Species];
	const LyudFish::FSpecies& S = LyudFish::Species(Species);
	const FString Id = ANSI_TO_TCHAR(S.Id);
	// its look loads in the background (ULyudPrefetch; all asked every time, so each starts at once): the species is drawn
	// from the frame it is in memory, never loaded here (a dozen species' packages read on the spot stopped the game on
	// the first frame at the water)
	const FString MeshPath = FString::Printf(TEXT("/Game/Sea/Fish/SM_%s.SM_%s"), *Id, *Id);
	const FString SkinPath = FString::Printf(TEXT("/Game/Sea/Fish/T_%s_D.T_%s_D"), *Id, *Id);
	const FString BodyPath(TEXT("/Game/Sea/Underwater/M_LyudFish.M_LyudFish"));
	const FString FinPath(TEXT("/Game/Sea/Underwater/M_LyudFishFin.M_LyudFishFin"));
	const FString StandInPath(TEXT("/Game/Sea/M_SeaFish.M_SeaFish"));
	const bool bMeshReady = ULyudPrefetch::Ready(this, MeshPath);
	const bool bSkinReady = ULyudPrefetch::Ready(this, SkinPath);
	const bool bBodyReady = ULyudPrefetch::Ready(this, BodyPath);
	const bool bFinReady = ULyudPrefetch::Ready(this, FinPath);
	const bool bStandInReady = ULyudPrefetch::Ready(this, StandInPath);
	if (!(bMeshReady && bSkinReady && bBodyReady && bFinReady && bStandInReady))
	{
		return nullptr;
	}
	UStaticMesh* Mesh = SeaLifeFind<UStaticMesh>(MeshPath);
	UTexture2D* Skin = Mesh ? SeaLifeFind<UTexture2D>(SkinPath) : nullptr;
	UMaterialInterface* Body = SeaLifeFind<UMaterialInterface>(BodyPath);
	UMaterialInterface* Fin = SeaLifeFind<UMaterialInterface>(FinPath);
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Fish_%s"), *Id), RF_Transient);
	C->SetupAttachment(GetRootComponent());
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCastShadow(false);
	// they move every frame: out of the Lumen scene and distance fields (the perf checklist)
	C->bAffectDynamicIndirectLighting = false;
	C->bAffectDistanceFieldLighting = false;
	// tiny things (mysids, amphipods, crabs) are not seen past a dozen metres anyway
	C->SetCullDistances(0, S.Length < 0.04f ? 1200 : 4500);
	C->SetNumCustomDataFloats(3);
	// the sun and moon light channel 1 only (LyudSky): outdoor meshes are 0 + 1, or the fish got no sun at all
	C->LightingChannels.bChannel1 = true;
	MeshLength[Species] = (Mesh && Body) ? S.Length : LyudSeaLife::FishLength;
	if (Mesh && Body)
	{
		C->SetStaticMesh(Mesh);
		const FUnderwaterLook L = UnderwaterLookOf(S);
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); Slot++)
		{
			const bool bFin = Mesh->GetStaticMaterials()[Slot].MaterialSlotName.ToString().Contains(TEXT("Fin"));
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(bFin && Fin ? Fin : Body, C);
			if (Skin) M->SetTextureParameterValue(TEXT("Skin"), Skin);
			M->SetScalarParameterValue(TEXT("BodyLength"), S.Length * 100.f);
			M->SetScalarParameterValue(TEXT("Waves"), S.Waves);
			M->SetScalarParameterValue(TEXT("Eel"), S.Bend > 0.8f ? 1.f : 0.f);
			M->SetScalarParameterValue(TEXT("Amp"), L.Amp);
			M->SetScalarParameterValue(TEXT("Flat"), S.Way == LyudFish::EWay::Flat ? 1.f : 0.f);
			M->SetScalarParameterValue(TEXT("Silver"), L.Silver);
			M->SetScalarParameterValue(TEXT("Dorsal"), L.Dorsal);
			M->SetScalarParameterValue(TEXT("Paddle"), L.Paddle);
			M->SetScalarParameterValue(TEXT("PadRate"), L.PadRate);
			M->SetScalarParameterValue(TEXT("Gait"), L.Gait);
			C->SetMaterial(Slot, M);
		}
	}
	else
	{
		// no model built for it yet: the old code-built fish (10 cm, scaled to the animal in DrawFish), so the behaviour still shows
		StandIns.AddUnique(FName(*Id));
		C->SetStaticMesh(LyudSeaLife::Fish());
		if (UMaterialInterface* Old = SeaLifeFind<UMaterialInterface>(StandInPath))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Old, C);
			M->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.5f, 0.52f, 0.5f));
			M->SetScalarParameterValue(TEXT("Wiggle"), 1.f);
			C->SetMaterial(0, M);
		}
	}
	C->RegisterComponent();
	Fish[Species] = C;
	return C;
}

ULyudUnderwaterSubsystem::ULyudUnderwaterSubsystem() = default;
ULyudUnderwaterSubsystem::~ULyudUnderwaterSubsystem() = default;

ULyudUnderwaterSubsystem* ULyudUnderwaterSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudUnderwaterSubsystem>() : nullptr;
}

bool ULyudUnderwaterSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULyudUnderwaterSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudUnderwaterSubsystem, STATGROUP_Tickables);
}

void ULyudUnderwaterSubsystem::Deinitialize()
{
	Release();
	Super::Deinitialize();
}

void ULyudUnderwaterSubsystem::Release()
{
	if (Sim) Sim->Clear();
	// (the bed's traced heights are kept: the bed does not change, the map is capped, and coming back traces nothing)
	if (ALyudSeaLife* L = Life.Get())
	{
		L->Destroy();
	}
	Life.Reset();
	for (TArray<FTransform>& X : Xf) X.Empty();
	for (TArray<float>& D : Data) D.Empty();
	FishShown.Reset();
	FishSpareTime.Reset();
	FishAdd.Empty();
	SlotFish.Reset();
	SlotSeen.Reset();
	SlotFree.Reset();
	SlotJump.Reset();
	FishSlotOf.Empty();
}

void ULyudUnderwaterSubsystem::UpdateDrive(ALyudSea* Sea, float Dt)
{
	// the waves' wind (the last hours' mean) drives the longshore current; the tide's rate the tidal stream
	if (const ULyudWindSubsystem* Wind = ULyudWindSubsystem::Get(this))
	{
		const FVector W = Wind->GetSeaStateWind();
		// GetSeaStateWind: direction the wind blows toward times speed (m/s) in X/Y
		WindX = W.X;
		WindY = W.Y;
	}
	const float Tide = Sea->TideOffsetCm();
	if (bTideSeen && Dt > 0.f)
	{
		// eased: the tide's level is stepped by the sky's clock, its rate is smooth over minutes
		const float Rate = FMath::Clamp((Tide - LastTideCm) * 0.01f / Dt, -2e-3f, 2e-3f);
		TideRate += (Rate - TideRate) * FMath::Clamp(Dt / 20.f, 0.f, 1.f);
	}
	LastTideCm = Tide;
	bTideSeen = true;
	Spring = Sea->TideSpring();
}

FVector ULyudUnderwaterSubsystem::CurrentCm(const FVector& Location, bool bEddies) const
{
	const ALyudSea* Sea = SeaRef.Get();
	if (!Sea) return FVector::ZeroVector;
	LyudSeaCurrent::FDrive D;
	D.WindX = WindX;
	D.WindY = WindY;
	D.TideRate = TideRate;
	D.Spring = Spring;
	D.Time = Clock;
	LyudSeaCurrent::FPlace P;
	P.X = Location.X * 0.01;
	P.Y = Location.Y * 0.01;
	P.Depth = Sea->DepthAt(Location) * 0.01f;
	const float Level = Sea->SeaLevel();
	P.OverBed = FMath::Max(P.Depth - (Level - Location.Z) * 0.01f, 0.f);
	float Sand, Stone, Weed;
	ULyudSeabedComponent::HabitatAt(Location.X, Location.Y, P.Depth, Sand, Stone, Weed);
	P.Rough = Stone;
	const float Forced = CVarCurrentSpeed.GetValueOnGameThread();
	if (Forced > -98.f)
	{
		// a forced current along the coast: the tide's rate that gives it at mid water
		D.WindX = D.WindY = 0.f;
		D.TideRate = 3.2e-4f * Forced / 0.32f;
	}
	const LyudSeaCurrent::FVec3 U = bEddies ? LyudSeaCurrent::At(D, P) : LyudSeaCurrent::Mean(D, P);
	return FVector(U.X, U.Y, U.Z) * 100.f;
}

FVector ULyudUnderwaterSubsystem::CurrentAt(const FVector& Location) const { return CurrentCm(Location, true); }
FVector ULyudUnderwaterSubsystem::MeanCurrentAt(const FVector& Location) const { return CurrentCm(Location, false); }

void ULyudUnderwaterSubsystem::UpdateCollection(ALyudSea* Sea, const FVector& Eye, bool bUnder, float Dt)
{
	if (!Collection)
	{
		Collection = LoadIfThere<UMaterialParameterCollection>(TEXT("/Game/Sea/Underwater/MPC_LyudUnderwater.MPC_LyudUnderwater"));
		if (!Collection) return;
	}
	// the current at the eye's depth, a metre over the bed when the eye is high (where the weed is)
	const float Level = Sea->SeaLevel();
	const float Depth = Sea->DepthAt(Eye);
	FVector At = Eye;
	At.Z = FMath::Min(Eye.Z, Level - FMath::Max(Depth - 100.f, 20.f));
	EyeCurrent = MeanCurrentAt(At);
	float Sand, Stone, Weed;
	ULyudSeabedComponent::HabitatAt(Eye.X, Eye.Y, Depth * 0.01f, Sand, Stone, Weed);
	LyudSeaCurrent::FDrive D;
	D.WindX = WindX; D.WindY = WindY; D.TideRate = TideRate;
	LyudSeaCurrent::FPlace P;
	P.Depth = Depth * 0.01f;
	P.OverBed = 1.f;
	P.Rough = Stone;
	const float Turb = LyudSeaCurrent::Turbulence(D, P);
	// the water's drift (m), wrapped far beyond the motes' box so they never jump
	Drift += EyeCurrent * 0.01f * Dt;
	for (int32 K = 0; K < 3; K++) if (FMath::Abs(Drift[K]) > 1000.0) Drift[K] -= FMath::Sign(Drift[K]) * 1400.0;
	const float T = float(FMath::Fmod(Clock, 3600.0));
	// the parameters' names made once (this runs every frame round the water)
	static const FName CurrentParam(TEXT("Current")), CurrentDriftParam(TEXT("CurrentDrift")), EyeParamName(TEXT("Eye"));
	UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, CurrentParam, FLinearColor(EyeCurrent.X * 0.01f, EyeCurrent.Y * 0.01f, EyeCurrent.Z * 0.01f, Turb));
	UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, CurrentDriftParam, FLinearColor(Drift.X, Drift.Y, Drift.Z, T));
	float Light = 1.f;
	if (const ALyudSky* Sky = FindSky())
	{
		Light = 0.03f + 0.97f * FMath::SmoothStep(-4.f, 12.f, Sky->SunAltitude());
	}
	// the light fades with depth too (the water takes it in a few metres)
	const float EyeDepthM = FMath::Max(Level - Eye.Z, 0.f) * 0.01f;
	UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, EyeParamName, FLinearColor(bUnder ? 1.f : 0.f, EyeDepthM, Level, Light * FMath::Exp(-EyeDepthM * 0.12f)));
	if (bUnder)
	{
		// the motes are lit by the same water as the fog round them (grey under cloud, yellower in the summer's bloom,
		// blue at night); a little brighter than the water, as the old fixed tint was
		static const FName WaterTintParam(TEXT("WaterTint"));
		const FLinearColor Fog = Sea->UnderFogColor();
		UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, WaterTintParam, FLinearColor(Fog.R * 1.07f, Fog.G * 1.2f, Fog.B * 1.09f, 1.f));
	}
}

ALyudSky* ULyudUnderwaterSubsystem::FindSky()
{
	ALyudSky* Sky = SkyRef.Get();
	if (!Sky)
	{
		if (TActorIterator<ALyudSky> It(GetWorld()); It)
		{
			Sky = *It;
			SkyRef = Sky;
		}
	}
	return Sky;
}

void ULyudUnderwaterSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;
	ALyudSea* Sea = ALyudSea::Get(World);
	const APlayerController* PC = World->GetFirstPlayerController();
	if (!Sea || !PC || !PC->PlayerCameraManager || CVarSeaLife.GetValueOnGameThread() == 0)
	{
		if (bActive || Life.IsValid()) Release();
		bActive = false;
		// the collection's last word must be "not under" (sea life turned off mid-dive, or the hero gone, left the
		// underwater look on the materials): written once, then left alone like far from the water
		if (Collection && !bCollectionFar)
		{
			FLinearColor EyeParam = UKismetMaterialLibrary::GetVectorParameterValue(this, Collection, TEXT("Eye"));
			EyeParam.R = 0.f;
			EyeParam.G = 0.f;
			UKismetMaterialLibrary::SetVectorParameterValue(this, Collection, TEXT("Eye"), EyeParam);
			bCollectionFar = true;
		}
		return;
	}
	SeaRef = Sea;
	Clock += DeltaTime;
	// the food web follows the calendar (it steps in whole game hours; a check every couple of seconds is plenty)
	ULyudEcosystem* Eco = ULyudEcosystem::Get(World);
	if (Eco && (EcoSyncTimer -= DeltaTime) <= 0.f)
	{
		EcoSyncTimer = 2.f;
		Eco->Sync(World);
	}
	UpdateDrive(Sea, DeltaTime);
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const bool bUnder = Sea->IsCameraUnderwater();
	// near: under the water, or over water at least a metre deep within a few metres over the surface (leaving a
	// little further out than coming in, so wading or a pier's edge does not flip it)
	const float Level = Sea->SeaLevel();
	const float EyeDepth = Sea->DepthAt(Eye);
	const bool bNear = bUnder || (bActive ? EyeDepth > 50.f && Eye.Z < Level + 700.f : EyeDepth > 100.f && Eye.Z < Level + 500.f);
	// the collection (current, drift, the eye) only matters round the water: the seabed's weed shows up to ~11 m over
	// it. Far away it is written once more (the eye out of the water) and then left alone
	const bool bCollect = bUnder || (EyeDepth > 20.f && Eye.Z < Level + 1500.f);
	if (bCollect || !bCollectionFar)
	{
		UpdateCollection(Sea, Eye, bUnder, DeltaTime);
		bCollectionFar = !bCollect;
	}
	if (!bNear || !Sea->IsDepthReady())
	{
		// hide at once, free after half a minute away
		if (ALyudSeaLife* L = Life.Get())
		{
			AwayTime += DeltaTime;
			if (AwayTime > 30.f)
			{
				Release();
			}
			else if (!L->IsHidden())
			{
				L->SetActorHiddenInGame(true);
			}
		}
		bActive = false;
		return;
	}
	bActive = true;
	AwayTime = 0.f;
	ALyudSeaLife* L = Life.Get();
	if (L && L->IsHidden())
	{
		L->SetActorHiddenInGame(false);
	}
	if (!L)
	{
		FActorSpawnParameters P;
		P.ObjectFlags |= RF_Transient;
		L = World->SpawnActor<ALyudSeaLife>(ALyudSeaLife::StaticClass(), FTransform::Identity, P);
		Life = L;
		if (!L) return;
	}
	// the motes round the eye (one mesh; the material places and carries them)
	if (!L->Motes)
	{
		L->MoteMesh = BuildMoteMesh(L);
		L->Motes = NewObject<UStaticMeshComponent>(L, TEXT("Motes"), RF_Transient);
		L->Motes->SetupAttachment(L->GetRootComponent());
		L->Motes->SetMobility(EComponentMobility::Movable);
		L->Motes->SetStaticMesh(L->MoteMesh);
		L->Motes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		L->Motes->SetCastShadow(false);
		L->Motes->bAffectDynamicIndirectLighting = false;
		L->Motes->bAffectDistanceFieldLighting = false;
		L->Motes->LightingChannels.bChannel1 = true;
		// the quads are moved to the eye in the material: never cull the mesh by its seed box
		L->Motes->SetBoundsScale(1.0e4f);
		if (UMaterialInterface* M = LoadIfThere<UMaterialInterface>(TEXT("/Game/Sea/Underwater/M_LyudSuspended.M_LyudSuspended")))
		{
			L->Motes->SetMaterial(0, M);
		}
		L->Motes->RegisterComponent();
	}
	L->Motes->SetVisibility(bUnder && CVarMotes.GetValueOnGameThread() != 0);

	// the fish
	if (!Sim)
	{
		Sim = MakePimpl<LyudFish::FSim>();
		Env = MakePimpl<FLyudUnderwaterEnv>();
		Env->Owner = this;
	}
	Env->Sea = Sea;
	Env->Eco = Eco;
	Env->Level = Level * 0.01f;
	if (Eco && !bDietSet)
	{
		// who eats whom among the fish: from the food web
		bDietSet = true;
		LyudFish::FSim* S = Sim.Get();
		Eco->ForEachFishDiet([S](int32 Predator, int32 Prey, float Share) { S->SetDiet(Predator, Prey, Share); });
	}
	Sim->Density = FMath::Max(CVarSeaLifeDensity.GetValueOnGameThread(), 0.f);
	// three 6 m cells of bottom fish a frame (each traces its bed the first time): the reach fills in half a second
	Sim->NewCellsPerSettle = 3;
	LyudFish::FClock FC;
	FDateTime Now = UGameCalendar::NowIn(World);
	float SunAlt = 30.f;
	if (const ALyudSky* Sky = FindSky())
	{
		Now = Sky->ShownTime();
		SunAlt = Sky->SunAltitude();
	}
	FC.Month = Now.GetMonth();
	FC.Daylight = FMath::SmoothStep(-6.f, 6.f, SunAlt);
	if (CVarSeaLifeFish.GetValueOnGameThread() != 0)
	{
		// a swimmer seen from behind (third person): the fish keep off the body, not the camera
		const ULyudSwimComponent* Swim = ULyudSwimComponent::Get(World);
		const AActor* Swimmer = Swim && Swim->IsSwimming() ? Swim->GetOwner() : nullptr;
		Sim->bDiver = Swimmer != nullptr;
		if (Swimmer)
		{
			const FVector Body = Swimmer->GetActorLocation();
			Sim->Diver = LyudFish::FV(Body.X, Body.Y, Body.Z) * 0.01f;
		}
		Sim->Step(DeltaTime, *Env, LyudFish::FV(Eye.X, Eye.Y, Eye.Z) * 0.01f, FC);
		if (SpeciesNames.Num() != LyudFish::NumSpecies() && !Sim->Eaten().empty())
		{
			SpeciesNames.Reset();
			for (int32 S = 0; S < LyudFish::NumSpecies(); S++) SpeciesNames.Add(FName(ANSI_TO_TCHAR(LyudFish::Species(S).Id)));
		}
		for (const LyudFish::FEaten& E : Sim->Eaten())
		{
			if (!SpeciesNames.IsValidIndex(E.Predator) || !SpeciesNames.IsValidIndex(E.Prey)) continue;
			const FName Predator = SpeciesNames[E.Predator], Prey = SpeciesNames[E.Prey];
			const FVector At = FVector(E.Pos.X, E.Pos.Y, E.Pos.Z) * 100.f;
			MealsSeen.FindOrAdd((uint32(E.Predator) << 16) | (uint32(E.Prey) << 1) | (E.bCaught ? 1u : 0u))++;
			OnFishHunt.Broadcast(Predator, Prey, At, E.bCaught);
			if (E.bCaught) OnFishEaten.Broadcast(Predator, Prey, At);
		}
	}
	else
	{
		Sim->Clear();
	}
	// where spare fish instances wait: under the eye, far below any bed
	FishPark = FVector(Eye.X, Eye.Y, Level - 9.0e5f);
	DrawFish(DeltaTime);

	if (CVarSeaLifeDebug.GetValueOnGameThread() != 0 && (DebugTimer -= DeltaTime) <= 0.f)
	{
		DebugTimer = 1.f;
		UE_LOG(LogTemp, Display, TEXT("LyudUnderwater: %s"), *GetDebugReport());
	}
}

void ULyudUnderwaterSubsystem::DrawFish(float Dt)
{
	ALyudSeaLife* L = Life.Get();
	if (!L || !Sim) return;
	const int32 NS = LyudFish::NumSpecies();
	Xf.SetNum(NS);
	Data.SetNum(NS);
	FishShown.SetNumZeroed(NS);
	FishSpareTime.SetNumZeroed(NS);
	SlotFish.SetNum(NS);
	SlotSeen.SetNum(NS);
	SlotFree.SetNum(NS);
	SlotJump.SetNum(NS);
	const std::vector<LyudFish::FFish>& All = Sim->Fish();
	// Every fish keeps one instance of its species while it lives (a free list, no allocations once warm): with the
	// instances following the life's list, a fish gone, come or hidden shifted every later one onto another instance, and
	// even a swap at the same count gave those two a motion vector across the water (a one-frame smear in TSR and motion
	// blur). An instance taken up or let go is moved as a teleport; all the others carry their own last place.
	for (int32 S = 0; S < NS; S++) FishShown[S] = 0;
	for (const LyudFish::FFish& F : All)
	{
		if (!F.bHidden && F.Species < NS) FishShown[F.Species]++;
	}
	if (++DrawStamp == 0) DrawStamp = 1;
	for (int32 S = 0; S < NS; S++)
	{
		SlotJump[S].Reset();
		// a species mostly spare for a while gives its instances back (see below): its fish start on fresh ones
		UInstancedStaticMeshComponent* C = L->Fish.IsValidIndex(S) && L->Fish[S] ? L->SpeciesMesh(S) : nullptr;
		const int32 Have = C ? C->GetInstanceCount() : 0;
		FishSpareTime[S] = Have > FishShown[S] * 2 + 32 ? FishSpareTime[S] + Dt : 0.f;
		if (C && FishSpareTime[S] > 20.f)
		{
			C->ClearInstances();
			FishSpareTime[S] = 0.f;
			for (const uint32 Id : SlotFish[S]) if (Id) FishSlotOf.Remove(Id);
			SlotFish[S].Reset();
			SlotSeen[S].Reset();
			SlotFree[S].Reset();
		}
	}
	// the fish that keep theirs
	for (const LyudFish::FFish& F : All)
	{
		if (F.bHidden || F.Species >= NS) continue;
		if (const int32* Slot = FishSlotOf.Find(F.Id))
		{
			if (SlotFish[F.Species].IsValidIndex(*Slot) && SlotFish[F.Species][*Slot] == F.Id) SlotSeen[F.Species][*Slot] = DrawStamp;
		}
	}
	// gone, eaten or hidden: their instances go to the park and are free
	for (int32 S = 0; S < NS; S++)
	{
		for (int32 K = 0; K < SlotFish[S].Num(); K++)
		{
			if (SlotFish[S][K] && SlotSeen[S][K] != DrawStamp)
			{
				FishSlotOf.Remove(SlotFish[S][K]);
				SlotFish[S][K] = 0;
				SlotFree[S].Add(K);
				SlotJump[S].Add(K);
			}
		}
	}
	// come or out of the sand: a free instance, or a new one at the end
	for (const LyudFish::FFish& F : All)
	{
		if (F.bHidden || F.Species >= NS) continue;
		const int32 S = F.Species;
		const int32* Slot = FishSlotOf.Find(F.Id);
		if (Slot && SlotFish[S].IsValidIndex(*Slot) && SlotFish[S][*Slot] == F.Id) continue;
		int32 K;
		if (SlotFree[S].Num())
		{
			K = SlotFree[S].Pop(EAllowShrinking::No);
		}
		else
		{
			K = SlotFish[S].Add(0);
			SlotSeen[S].Add(0);
		}
		SlotFish[S][K] = F.Id;
		SlotSeen[S][K] = DrawStamp;
		FishSlotOf.Add(F.Id, K);
		SlotJump[S].AddUnique(K);
	}
	// the transforms and the shader's data at each fish's own instance (the free ones parked far under the bed: out of
	// sight and past the cull distance; the fish materials only bend the body in its own frame, so a parked one draws
	// nothing)
	const FTransform Parked(FishPark);
	for (int32 S = 0; S < NS; S++)
	{
		Xf[S].Reset();      // (Init would reallocate whenever the count changes)
		for (int32 K = SlotFish[S].Num(); K > 0; K--) Xf[S].Add(Parked);
		Data[S].Reset();
		Data[S].SetNumZeroed(SlotFish[S].Num() * 3);
	}
	for (const LyudFish::FFish& F : All)
	{
		if (F.bHidden || F.Species >= NS) continue;
		const int32* Slot = FishSlotOf.Find(F.Id);
		if (!Slot || !Xf[F.Species].IsValidIndex(*Slot)) continue;
		const LyudFish::FSpecies& Sp = LyudFish::Species(F.Species);
		// the mesh is built at the species' length; a flatfish lies on the bed (its mesh is already flat)
		const FRotator R(FMath::RadiansToDegrees(F.Pitch), FMath::RadiansToDegrees(F.Yaw), FMath::RadiansToDegrees(F.Roll));
		Xf[F.Species][*Slot] = FTransform(R, FVector(F.Pos.X, F.Pos.Y, F.Pos.Z) * 100.f, FVector(F.Len / Sp.Length));
		float* D = Data[F.Species].GetData() + *Slot * 3;
		D[0] = FMath::Fmod(F.Phase, 2.f * PI * 16.f);
		D[1] = F.Beat;
		D[2] = F.Bend;
	}
	for (int32 S = 0; S < NS; S++)
	{
		const int32 Written = Xf[S].Num();
		// nothing here and nothing let go this frame: its parked instances stay as they are
		if (Written == 0 || (FishShown[S] == 0 && SlotJump[S].Num() == 0)) continue;
		UInstancedStaticMeshComponent* C = L->SpeciesMesh(S);
		if (!C) continue;
		// the transforms scale the species' length; a stand-in mesh (10 cm) is scaled to the animal's real size
		const float MeshLen = L->MeshLength.IsValidIndex(S) && L->MeshLength[S] > 0.f ? L->MeshLength[S] : LyudFish::Species(S).Length;
		const float Fix = LyudFish::Species(S).Length / MeshLen;
		if (!FMath::IsNearlyEqual(Fix, 1.f))
			for (FTransform& T : Xf[S]) T.SetScale3D(T.GetScale3D() * Fix);
		// A school coming or going changes the number nearly every second in busy water: the instances are never
		// rebuilt for that. The component grows by a quarter when it runs out and is only cut back after staying mostly
		// spare for a while (above). Spare ones past the highest instance ever used wait in the park as added.
		// New instances are added where their fish already are (from the park they would sweep up through the water).
		const int32 Have = C->GetInstanceCount();
		if (Written > Have)
		{
			FishAdd.Reset();
			FishAdd.Append(Xf[S].GetData() + Have, Written - Have);
			for (int32 K = FMath::Max(4, Written / 4); K > 0; K--) FishAdd.Add(Parked);
			C->AddInstances(FishAdd, false, true, false);
		}
		// move the instances in place (never mark the render state dirty: the perf checklist). Each instance is written
		// once a frame with its own flag: the runs that carry on without a teleport, those taken up or let go with one
		// (all were written without and the jumps again with: two writes of one instance in a frame, the outcome left to
		// how the engine version merges them)
		const TArrayView<const FTransform> Placed(Xf[S]);
		TArray<int32>& Jumps = SlotJump[S];
		Jumps.Sort();
		int32 From = 0;
		for (int32 J = 0; J < Jumps.Num(); J++)
		{
			const int32 K = Jumps[J];
			if (K < From || K >= Written) continue;
			int32 End = K + 1;      // a run of jumps side by side goes in one call
			while (J + 1 < Jumps.Num() && Jumps[J + 1] == End && End < Written) { End++; J++; }
			if (K > From) C->BatchUpdateInstancesTransforms(From, Placed.Slice(From, K - From), true, false, false);
			C->BatchUpdateInstancesTransforms(K, Placed.Slice(K, End - K), true, false, true);
			From = End;
		}
		if (From < Written) C->BatchUpdateInstancesTransforms(From, Placed.Slice(From, Written - From), true, false, false);
		C->SetCustomData(0, Written - 1, Data[S], false);
	}
	// free instances at the end are given up (parked now; past the end they are written no more)
	for (int32 S = 0; S < NS; S++)
	{
		while (SlotFish[S].Num() && SlotFish[S].Last() == 0)
		{
			SlotFree[S].RemoveSingleSwap(SlotFish[S].Num() - 1, EAllowShrinking::No);
			SlotFish[S].Pop(EAllowShrinking::No);
			SlotSeen[S].Pop(EAllowShrinking::No);
		}
	}
}

int32 ULyudUnderwaterSubsystem::GetFishCount(FName Species) const
{
	const int32 S = LyudFish::FindSpecies(TCHAR_TO_ANSI(*Species.ToString()));
	// while the life is parked (hidden, away from the water) there are no fish, as before it was kept
	return Sim && S >= 0 && bActive ? Sim->Count(S) : 0;
}

FVector ULyudUnderwaterSubsystem::FindNearestFish(FName Species, const FVector& From) const
{
	const int32 S = LyudFish::FindSpecies(TCHAR_TO_ANSI(*Species.ToString()));
	LyudFish::FV Out;
	if (Sim && S >= 0 && bActive && Sim->Nearest(S, LyudFish::FV(From.X, From.Y, From.Z) * 0.01f, Out))
	{
		return FVector(Out.X, Out.Y, Out.Z) * 100.f;
	}
	return From;
}

TArray<FName> ULyudUnderwaterSubsystem::GetSpecies() const
{
	TArray<FName> Out;
	for (int32 S = 0; S < LyudFish::NumSpecies(); S++) Out.Add(FName(ANSI_TO_TCHAR(LyudFish::Species(S).Id)));
	return Out;
}

FString ULyudUnderwaterSubsystem::GetDebugReport() const
{
	FString Out = FString::Printf(TEXT("underwater: %s, current at the eye %.2f m/s toward %.0f deg (tide rate %.2f mm/min, sea wind %.1f %.1f m/s), drift %.1f %.1f m;"),
		bActive ? TEXT("active") : TEXT("idle"), EyeCurrent.Size2D() * 0.01f, FMath::RadiansToDegrees(FMath::Atan2(EyeCurrent.Y, EyeCurrent.X)),
		TideRate * 60000.f, WindX, WindY, Drift.X, Drift.Y);
	int32 Total = 0;
	if (Sim)
	{
		for (int32 S = 0; S < LyudFish::NumSpecies(); S++)
		{
			const int32 N = Sim->Count(S);
			Total += N;
			if (N) Out += FString::Printf(TEXT(" %s %d"), ANSI_TO_TCHAR(LyudFish::Species(S).Id), N);
		}
	}
	Out += FString::Printf(TEXT("; fish %d"), Total);
	if (MealsSeen.Num())
	{
		Out += TEXT("; meals seen:");
		for (const TPair<uint32, int32>& M : MealsSeen)
		{
			const int32 Predator = int32(M.Key >> 16), Prey = int32((M.Key >> 1) & 0x7FFFu);
			if (Predator >= LyudFish::NumSpecies() || Prey >= LyudFish::NumSpecies()) continue;
			Out += FString::Printf(TEXT(" %s%s%s %d"), ANSI_TO_TCHAR(LyudFish::Species(Predator).Id), (M.Key & 1u) ? TEXT("<-") : TEXT("<-(missed)"),
				ANSI_TO_TCHAR(LyudFish::Species(Prey).Id), M.Value);
		}
	}
	if (const ALyudSeaLife* L = Life.Get())
	{
		if (L->StandIns.Num())
		{
			Out += TEXT("; stand-in meshes:");
			for (const FName& N : L->StandIns) Out += TEXT(" ") + N.ToString();
		}
	}
	return Out;
}

bool ULyudUnderwaterSubsystem::TakeFish(FName Species, const FVector& Location, float Reach)
{
	const int32 S = LyudFish::FindSpecies(TCHAR_TO_ANSI(*Species.ToString()));
	return bActive && Sim && S >= 0 && Sim->Take(S, LyudFish::FV(Location.X, Location.Y, Location.Z) * 0.01f, Reach * 0.01f);
}

#include "City/LyudFunfair.h"

#include "CityKit.h"
#include "FunfairModel.h"
#include "Audio/LyudSoundscape.h"
#include "Camera/PlayerCameraManager.h"
#include "City/LyudCityThings.h"
#include "City/LyudPublicSpaces.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Festival/LyudFestival.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/LyudStreetLife.h"
#include "People/PeopleLife.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/LyudGameScreen.h"
#include "../People/StreetLifeModel.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#define LYUD_FUNFAIR_DEV 1
#else
#define LYUD_FUNFAIR_DEV 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLyudFunfair, Log, All);

// The rides' stamps (tools/city/content/x_wfair.json, collection wfair_rides, "code"): GiveStamp("wfair_rides/" + id) with
// the ids "chain", "boats", "carousel", "wheel".

namespace LyudFunfairImpl
{
	const TCHAR* LayoutFile = TEXT("City/funfair.json");
	const TCHAR* FunfairPropMatPath = TEXT("/Game/City/M_CityProp.M_CityProp");
	/** Seconds of the stand that must be left to sit down. */
	const double MinBoard = 4.0;
	/** How much of his chair's or boat's lean the hero's view takes (the body takes all of it): a whole roll with a swing
	 *  chair's 30 degrees and a boat's 60 is hard on the stomach; a third tips the horizon enough to feel the ride. */
	TAutoConsoleVariable<float> CVarViewTilt(TEXT("lyud.Funfair.ViewTilt"), 0.3f,
		TEXT("lyud.Funfair.ViewTilt 0..1: the share of his seat's lean the hero's view takes on the chain swing and the boats (the body leans fully)"));
	/** The camera's distance within which the rides are posed every frame, cm. */
	const double FunfairNearCm = 35000.0;
	/** The bulbs in the evening: seconds between two sets of their scalars, the dusk fade (and the closing one), a breath
	 *  (one half swells while the other ebbs), its middle and depth, a chase's seconds (a ride's bell). */
	const float BulbStep = 0.15f;
	const float BulbFadeSeconds = 20.f;
	const float BulbBreath = 4.2f;
	const float BulbMid = 0.72f;
	const float BulbDepth = 0.28f;
	const float BulbChaseSeconds = 2.4f;
	/** A ride operator's gestures (manners.json ids) as a go starts and ends, and their duty's role. */
	const TCHAR* WaveName = TEXT("wave");
	const TCHAR* PointName = TEXT("point");
	const TCHAR* OperatorRole = TEXT("ride_operator");
	/** The warm lights under the strings at full glow, lumens. */
	const float FairLightLumens = 2600.f;
	/** The organ: the day's and the evening's loudness, the cross-fade between the two tunes and at closing, seconds. */
	const float OrganGain = 0.8f;
	const float OrganGainEve = 0.75f;
	const float OrganCrossfade = 4.f;
	/** The lane's own sounds (docs/weekend_fair.md "Sounds"): the camera's distance from the middle within which the
	 *  emitters and the machines play (the near fall-off reaches ~80 m from each), cm; the emitters' fades (on, off, the
	 *  evening's swell), s; the machines' sets of pitch and volume, s. */
	const double EarshotCm = 13000.0;
	const float LaneFadeIn = 2.f;
	const float LaneFadeOut = 3.f;
	const float LaneEveFade = 10.f;
	const float SoundStep = 0.1f;
	/** The chain swing's drive and chains: their gains, the drive's pitch standing and at full speed, its least level
	 *  while it turns (it hums from the first metre), the chains' pitch at full speed. */
	const TCHAR* MotorPool = TEXT("wfair_motor");
	const TCHAR* ChainsPool = TEXT("wfair_chains");
	const float MotorGain = 0.6f;
	const float ChainsGain = 0.7f;
	const float MotorPitchLo = 0.55f;
	const float MotorPitchHi = 1.05f;
	const float MotorFloor = 0.3f;
	const float ChainsPitchHi = 1.08f;
	/** The swing boats' creak where a swing turns back: the pool, the least swing (degrees) that creaks, the gain, the
	 *  share of turns that do (two a swing for every boat would be a chorus). */
	const TCHAR* CreakPool = TEXT("wfair_creak");
	const float CreakMinDeg = 10.f;
	const float CreakGain = 0.55f;
	const float CreakChance = 0.6f;
	/** Sunday's closing firework: the gathering's and the data's flag's name, its length when forced outside its hours
	 *  (developer mode), the seconds on the lane that earn the stamp, the organ's fade as it falls silent. */
	const TCHAR* FireworksName = TEXT("wfair_fireworks");
	const float FireworksForcedSeconds = 240.f;
	const float FireworksStampSeconds = 20.f;
	const float OrganSilence = 3.f;

	FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* K, double Scale = 100.0)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O || !O->TryGetArrayField(K, A) || A->Num() < 3)
		{
			return FVector::ZeroVector;
		}
		return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) * Scale;
	}

	double Num(const TSharedPtr<FJsonObject>& O, const TCHAR* K, double Default)
	{
		double V = Default;
		return O && O->TryGetNumberField(K, V) ? V : Default;
	}

	TSharedPtr<FJsonObject> LoadLayout()
	{
		FString Text;
		TSharedPtr<FJsonObject> Doc;
		const FString Path = FPaths::ProjectContentDir() / LayoutFile;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) || !Doc)
		{
			UE_LOG(LogLyudFunfair, Warning, TEXT("LyudFunfair: no %s (python3 tools/town/weekend_fair.py)"), *Path);
			return nullptr;
		}
		return Doc;
	}

	LyudFunfair::FCycle CycleOf(double Run, double Stand, double Offset)
	{
		LyudFunfair::FCycle C;
		C.Run = Run;
		C.Stand = Stand;
		C.Offset = Offset;
		return C;
	}

	LyudFunfair::FTurning TurningOf(double Run, double Stand, double Offset, double Turns, double Ramp)
	{
		LyudFunfair::FTurning T;
		T.Cycle = CycleOf(Run, Stand, Offset);
		T.Turns = Turns;
		T.Ramp = Ramp;
		return T;
	}

	/** A moving part: out of Lumen, shadowless, never collides (docs/benchmark.md "Live systems and Lumen"). */
	void MakeMoving(UPrimitiveComponent* C)
	{
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInRayTracing = false;
		C->SetCachedMaxDrawDistance(30000.f);
		C->LightingChannels.bChannel1 = true;
	}

	ALyudFunfair* FairOf(UWorld* W)
	{
		ULyudFunfairSubsystem* S = ULyudFunfairSubsystem::Get(W);
		return S ? S->Fair() : nullptr;
	}
}

// --- the actor ---------------------------------------------------------------------------------------------------

ALyudFunfair::ALyudFunfair()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("City"));
}

bool ALyudFunfair::Build(const TSharedPtr<FJsonObject>& Doc)
{
	using namespace LyudFunfairImpl;
	if (!Doc)
	{
		return false;
	}
	// the props are static: a movable root refused them ("AttachTo: Root is not static") and left them unattached
	RootComponent->SetMobility(EComponentMobility::Static);
	CondOut = Doc->GetStringField(TEXT("when"));
	CondOpen = Doc->GetStringField(TEXT("open"));
	CondEve = Doc->GetStringField(TEXT("evening"));
	PropMaterial = LoadObject<UMaterialInterface>(nullptr, FunfairPropMatPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (PropMaterial)
	{
		GlowA = UMaterialInstanceDynamic::Create(PropMaterial, this);
		GlowB = UMaterialInstanceDynamic::Create(PropMaterial, this);
		GlowProps = UMaterialInstanceDynamic::Create(PropMaterial, this);
	}
	UMaterialInterface* PropsMat = GlowProps ? static_cast<UMaterialInterface*>(GlowProps.Get()) : PropMaterial.Get();
	int32 Tris = 0;

	auto AddStatic = [this](UPrimitiveComponent* C, bool bCollide)
	{
		C->SetMobility(EComponentMobility::Static);
		C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		C->SetCanEverAffectNavigation(false);
		C->SetCachedMaxDrawDistance(40000.f);
		C->LightingChannels.bChannel1 = true;
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		Parts.Add(C);
	};
	auto AddMoving = [this](UPrimitiveComponent* C)
	{
		LyudFunfairImpl::MakeMoving(C);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		AddInstanceComponent(C);
		Parts.Add(C);
	};
	auto MeshOf = [this, &Tris](const CityKit::FMesh& M, const FString& Name) -> UStaticMesh*
	{
		UStaticMesh* Mesh = M.Build(this, FName(*Name), M.Colliders.Num() > 0);
		Meshes.Add(Mesh);
		Tris += M.Idx.Num() / 3;
		return Mesh;
	};

	// the props: one set of instances per kind and variant
	{
		TMap<FString, UInstancedStaticMeshComponent*> Sets;
		const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
		if (Doc->TryGetArrayField(TEXT("props"), Ps))
		{
			for (const TSharedPtr<FJsonValue>& V : *Ps)
			{
				const TSharedPtr<FJsonObject> P = V->AsObject();
				const FString Kind = P->GetStringField(TEXT("kind"));
				const int32 Variant = (int32)Num(P, TEXT("variant"), 0.0);
				const FString Key = FString::Printf(TEXT("%s_%d"), *Kind, Variant);
				UInstancedStaticMeshComponent* Set = Sets.FindRef(Key);
				if (!Set)
				{
					CityKit::FMesh M;
					if (!CityKit::BuildFairProp(M, Kind, Variant))
					{
						UE_LOG(LogLyudFunfair, Warning, TEXT("LyudFunfair: no prop kind '%s'"), *Kind);
						continue;
					}
					Set = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Fair_%s"), *Key));
					Set->SetStaticMesh(MeshOf(M, TEXT("SM_Fair_") + Key));
					if (PropsMat) Set->SetMaterial(0, PropsMat);
					AddStatic(Set, M.Colliders.Num() > 0);
					Sets.Add(Key, Set);
				}
				Set->AddInstance(FTransform(FRotator(0.f, (float)Num(P, TEXT("yaw"), 0.0), 0.f), Vec(P, TEXT("at"))), true);
				if (Kind == TEXT("photo_board"))
				{
					PhotoBoardAt = FTransform(FRotator(0.f, (float)Num(P, TEXT("yaw"), 0.0), 0.f), Vec(P, TEXT("at")));
					bPhotoBoard = true;
				}
			}
		}
	}

	// the strings of bulbs: the wires as one mesh, the bulbs as instances in two sets that take turns to glow
	{
		const TArray<TSharedPtr<FJsonValue>>* Gs = nullptr;
		if (Doc->TryGetArrayField(TEXT("garlands"), Gs) && Gs->Num() > 0)
		{
			const FVector Origin = Vec((*Gs)[0]->AsObject(), TEXT("from"));
			CityKit::FMesh Wires;
			const CityKit::FSkin Wire = CityKit::Paint(34, 34, 38, 0.7f);
			UInstancedStaticMeshComponent* Bulbs[2][4] = {};
			for (int32 Colour = 0; Colour < 4; Colour++)
			{
				CityKit::FMesh BulbMesh;
				CityKit::BuildFairBulb(BulbMesh, Colour);
				UStaticMesh* BulbSm = MeshOf(BulbMesh, FString::Printf(TEXT("SM_FairBulb%d"), Colour));
				for (int32 Half = 0; Half < 2; Half++)
				{
					UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("FairBulbs%d_%d"), Half, Colour));
					I->SetStaticMesh(BulbSm);
					UMaterialInstanceDynamic* Mid = Half ? GlowB.Get() : GlowA.Get();
					if (Mid) I->SetMaterial(0, Mid);
					AddStatic(I, false);
					I->SetCastShadow(false);
					I->SetCachedMaxDrawDistance(25000.f);
					Bulbs[Half][Colour] = I;
				}
			}
			int32 Count = 0;
			for (int32 G = 0; G < Gs->Num(); G++)
			{
				const TSharedPtr<FJsonObject> O = (*Gs)[G]->AsObject();
				const FVector A = Vec(O, TEXT("from")), B = Vec(O, TEXT("to"));
				const double Sag = Num(O, TEXT("sag"), 0.6) * 100.0, Step = FMath::Max(20.0, Num(O, TEXT("step"), 0.55) * 100.0);
				const double Len = FVector::Dist(A, B);
				auto At = [&](double T) { return FMath::Lerp(A, B, T) - FVector(0.0, 0.0, Sag * 4.0 * T * (1.0 - T)); };
				const int32 Segs = FMath::Clamp(FMath::CeilToInt32(Len / 120.0), 4, 24);
				for (int32 S = 0; S < Segs; S++)
				{
					Wires.Bar((At(double(S) / Segs) - Origin) / 100.0, (At(double(S + 1) / Segs) - Origin) / 100.0, 0.012f, 0.012f, Wire);
				}
				const int32 N = FMath::Max(1, FMath::FloorToInt32(Len / Step));
				for (int32 K = 0; K < N; K++)
				{
					const FVector P = At((K + 0.5) / N) - FVector(0.0, 0.0, 10.0);
					Bulbs[Count % 2][(G + K) % 4]->AddInstance(FTransform(P), true);
					Count++;
				}
			}
			UStaticMeshComponent* W = NewObject<UStaticMeshComponent>(this, TEXT("FairWires"));
			W->SetStaticMesh(MeshOf(Wires, TEXT("SM_FairWires")));
			if (PropMaterial) W->SetMaterial(0, PropMaterial);
			W->SetWorldLocation(Origin);
			AddStatic(W, false);
			W->SetCastShadow(false);
			W->SetCachedMaxDrawDistance(12000.f);
		}
	}

	// the warm light under the strings
	{
		const TArray<TSharedPtr<FJsonValue>>* Ls = nullptr;
		if (Doc->TryGetArrayField(TEXT("lights"), Ls))
		{
			for (const TSharedPtr<FJsonValue>& V : *Ls)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				UPointLightComponent* L = NewObject<UPointLightComponent>(this, *FString::Printf(TEXT("FairLight%d"), Lights.Num()));
				L->SetMobility(EComponentMobility::Movable);
				L->SetCastShadows(false);
				L->SetIntensityUnits(ELightUnits::Lumens);
				L->SetIntensity(FairLightLumens);
				L->SetAttenuationRadius((float)Num(O, TEXT("radius"), 14.0) * 100.f);
				L->SetSourceRadius(60.f);
				L->SetLightColor(FLinearColor(1.f, 0.74f, 0.46f));
				L->SetVisibility(false);
				L->SetWorldLocation(Vec(O, TEXT("at")));
				L->SetupAttachment(RootComponent);
				L->RegisterComponent();
				AddInstanceComponent(L);
				Lights.Add(L);
			}
		}
	}

	// the music's place
	{
		const TSharedPtr<FJsonObject>* Mu = nullptr;
		if (Doc->TryGetObjectField(TEXT("music"), Mu))
		{
			MusicPool = FName(*(*Mu)->GetStringField(TEXT("loop")));
			FString Eve;
			if ((*Mu)->TryGetStringField(TEXT("loop_eve"), Eve) && !Eve.IsEmpty())
			{
				MusicPoolEve = FName(*Eve);
			}
			MusicRadius = (float)Num(*Mu, TEXT("radius"), 55.0) * 100.f;
			MusicAt = NewObject<USceneComponent>(this, TEXT("FairMusic"));
			MusicAt->SetMobility(EComponentMobility::Movable);
			MusicAt->SetWorldLocation(Vec(*Mu, TEXT("at")));
			MusicAt->SetupAttachment(RootComponent);
			MusicAt->RegisterComponent();
			AddInstanceComponent(MusicAt);
		}
	}

	// the lane's loops (the crowd, the caramel pan, the floss drum)
	{
		const TArray<TSharedPtr<FJsonValue>>* Es = nullptr;
		if (Doc->TryGetArrayField(TEXT("emitters"), Es))
		{
			for (const TSharedPtr<FJsonValue>& V : *Es)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FEmitter E;
				E.Pool = FName(*O->GetStringField(TEXT("loop")));
				E.Gain = (float)Num(O, TEXT("gain"), 0.5);
				E.GainEve = (float)Num(O, TEXT("gain_eve"), E.Gain);
				O->TryGetBoolField(TEXT("close"), E.bClose);
				USceneComponent* At = NewObject<USceneComponent>(this, *FString::Printf(TEXT("FairSound%d"), Emitters.Num()));
				At->SetMobility(EComponentMobility::Movable);
				At->SetWorldLocation(Vec(O, TEXT("at")));
				At->SetupAttachment(RootComponent);
				At->RegisterComponent();
				AddInstanceComponent(At);
				E.At = At;
				Emitters.Add(MoveTemp(E));
			}
		}
	}

	// the frame and Sunday's closing firework
	{
		const TSharedPtr<FJsonObject>* Fr = nullptr;
		if (Doc->TryGetObjectField(TEXT("frame"), Fr))
		{
			FrameKerb = Vec(*Fr, TEXT("kerb"));
			const double SeaYaw = FMath::DegreesToRadians(Num(*Fr, TEXT("sea_yaw"), 0.0));
			FrameSea = FVector(FMath::Cos(SeaYaw), FMath::Sin(SeaYaw), 0.0);
			FrameAlong = FVector(-FrameSea.Y, FrameSea.X, 0.0);
		}
		const TSharedPtr<FJsonObject>* Fw = nullptr;
		if (Doc->TryGetObjectField(TEXT("fireworks"), Fw))
		{
			CondFireworks = (*Fw)->GetStringField(TEXT("when"));
			FireworksStamp = (*Fw)->GetStringField(TEXT("stamp"));
			FireworksWatch = Vec(*Fw, TEXT("watch"));
			FireworksPlace = FName(*(*Fw)->GetStringField(TEXT("place")));
			FireworksPull = (float)Num(*Fw, TEXT("pull"), 0.6);
			const TArray<TSharedPtr<FJsonValue>>* Box = nullptr;
			if ((*Fw)->TryGetArrayField(TEXT("a"), Box) && Box->Num() == 2)
			{
				LaneA = FVector2D((*Box)[0]->AsNumber(), (*Box)[1]->AsNumber());
			}
			if ((*Fw)->TryGetArrayField(TEXT("i"), Box) && Box->Num() == 2)
			{
				LaneI = FVector2D((*Box)[0]->AsNumber(), (*Box)[1]->AsNumber());
			}
		}
	}

	// the rides
	{
		const TArray<TSharedPtr<FJsonValue>>* Rs = nullptr;
		if (Doc->TryGetArrayField(TEXT("rides"), Rs))
		{
			for (const TSharedPtr<FJsonValue>& V : *Rs)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FRide R;
				R.Id = O->GetStringField(TEXT("id"));
				R.Kind = O->GetStringField(TEXT("kind"));
				R.Thing = O->GetStringField(TEXT("thing"));
				R.Place = O->GetStringField(TEXT("place"));
				R.When = O->GetStringField(TEXT("when"));
				FString Ticket;
				if (O->TryGetStringField(TEXT("ticket"), Ticket) && !Ticket.IsEmpty())
				{
					R.Ticket = FName(*Ticket);
				}
				R.Price = (int32)Num(O, TEXT("price"), 0.0);
				R.At = Vec(O, TEXT("at"));
				R.Gate = Vec(O, TEXT("gate"));
				R.Yaw = (float)Num(O, TEXT("yaw"), 0.0);
				R.SeatCm = (float)Num(O, TEXT("seat_h"), 0.45) * 100.f;
				const TArray<TSharedPtr<FJsonValue>>* Cy = nullptr;
				if (O->TryGetArrayField(TEXT("cycle"), Cy) && Cy->Num() >= 3)
				{
					R.Run = FMath::Max(10.0, (*Cy)[0]->AsNumber());
					R.Stand = FMath::Max(10.0, (*Cy)[1]->AsNumber());
					R.Offset = (*Cy)[2]->AsNumber();
				}
				R.Turns = FMath::Max(1.0, FMath::RoundToDouble(Num(O, TEXT("turns"), 10.0)));
				R.Ramp = FMath::Max(0.5, Num(O, TEXT("ramp"), 8.0));
				if (R.Kind == TEXT("chain"))
				{
					R.Seats = FMath::Clamp((int32)Num(O, TEXT("seats"), 12.0), 2, 32);
					R.Arm = (float)Num(O, TEXT("arm"), 3.0) * 100.f;
					R.Chain = (float)Num(O, TEXT("chain"), 3.3) * 100.f;
					R.Top = (float)Num(O, TEXT("top"), 3.95) * 100.f;
					R.Lift = (float)Num(O, TEXT("lift"), 1.5) * 100.f;
					R.TrailRadius = LyudFunfair::ChainTrailRadius(TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp), R.Arm / 100.0, R.Chain / 100.0);
					const float GateR = (float)FVector::Dist2D(R.Gate, R.At) / 100.f;
					CityKit::FMesh Foot;
					CityKit::BuildChainSwingFoot(Foot, FMath::Max(4.5f, GateR - 0.5f), (R.Top + R.Lift) / 100.f + 0.6f);
					UStaticMeshComponent* F = NewObject<UStaticMeshComponent>(this, TEXT("ChainSwingFoot"));
					F->SetStaticMesh(MeshOf(Foot, TEXT("SM_ChainSwingFoot")));
					if (PropsMat) F->SetMaterial(0, PropsMat);
					// the gate is toward the mesh's +X
					F->SetWorldLocationAndRotation(R.At, FRotator(0.f, (float)(R.Gate - R.At).Rotation().Yaw, 0.f));
					AddStatic(F, true);
					CityKit::FMesh Crown;
					CityKit::BuildChainSwingCrown(Crown, R.Arm / 100.f, R.Seats);
					UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, TEXT("ChainSwingCrown"));
					C->SetStaticMesh(MeshOf(Crown, TEXT("SM_ChainSwingCrown")));
					if (PropsMat) C->SetMaterial(0, PropsMat);
					AddMoving(C);
					R.Crown = C;
					CityKit::FMesh Chair;
					CityKit::BuildChainSeat(Chair, R.Chain / 100.f, 2);
					UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this, TEXT("ChainSwingChairs"));
					I->SetStaticMesh(MeshOf(Chair, TEXT("SM_ChainSwingChair")));
					if (PropMaterial) I->SetMaterial(0, PropMaterial);
					AddMoving(I);
					for (int32 K = 0; K < R.Seats; K++) I->AddInstance(FTransform(R.At), true);
					R.Chairs = I;
				}
				else if (R.Kind == TEXT("boats"))
				{
					R.Boats = FMath::Clamp((int32)Num(O, TEXT("boats"), 3.0), 1, 8);
					R.Gap = (float)Num(O, TEXT("gap"), 2.4) * 100.f;
					R.Beam = (float)Num(O, TEXT("beam"), 3.9) * 100.f;
					R.Hang = (float)Num(O, TEXT("hang"), 3.15) * 100.f;
					R.SeatOff = (float)Num(O, TEXT("seat_off"), 0.62) * 100.f;
					R.Swing = (float)Num(O, TEXT("swing"), 34.0);
					R.CreakDeg.Init(0.f, R.Boats);
					R.CreakDir.Init(0, R.Boats);
					CityKit::FMesh Frame;
					CityKit::BuildBoatsFrame(Frame, R.Boats, R.Gap / 100.f, R.Beam / 100.f);
					UStaticMeshComponent* F = NewObject<UStaticMeshComponent>(this, TEXT("SwingBoatsFrame"));
					F->SetStaticMesh(MeshOf(Frame, TEXT("SM_SwingBoatsFrame")));
					if (PropsMat) F->SetMaterial(0, PropsMat);
					F->SetWorldLocationAndRotation(R.At, FRotator(0.f, R.Yaw, 0.f));
					AddStatic(F, true);
					for (int32 B = 0; B < R.Boats; B++)
					{
						CityKit::FMesh Boat;
						CityKit::BuildSwingBoat(Boat, R.Hang / 100.f, B);
						UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("SwingBoat%d"), B));
						C->SetStaticMesh(MeshOf(Boat, FString::Printf(TEXT("SM_SwingBoat%d"), B)));
						if (PropsMat) C->SetMaterial(0, PropsMat);
						AddMoving(C);
						R.BoatParts.Add(C);
					}
				}
				Rides.Add(MoveTemp(R));
			}
		}
	}

	HeroSeat = NewObject<USceneComponent>(this, TEXT("FairHeroSeat"));
	HeroSeat->SetMobility(EComponentMobility::Movable);
	HeroSeat->SetupAttachment(RootComponent);
	HeroSeat->RegisterComponent();
	AddInstanceComponent(HeroSeat);

	const double Now = ClockSeconds();
	for (FRide& R : Rides)
	{
		PoseRide(R, Now, 0.f);
	}
	UpdateState(true);
	UE_LOG(LogLyudFunfair, Display, TEXT("LyudFunfair: %d parts, %d rides, %d lights, %d tris"), Parts.Num(), Rides.Num(), Lights.Num(), Tris);
	return Parts.Num() > 0;
}

void ALyudFunfair::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this))
	{
		for (const FRide& R : Rides)
		{
			People->ClearSeatCarrier(R.Place);
		}
	}
	if (MusicLoop)
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(MusicLoop, 0.f);
		MusicLoop = nullptr;
	}
	ReleaseSounds(0.f);
	if (bFireworks)
	{
		SetFireworks(false);
	}
	Super::EndPlay(Reason);
}

double ALyudFunfair::ClockSeconds() const
{
	return (UGameCalendar::NowIn(GetWorld()) - GetDefault<UGameCalendar>()->StartDate).GetTotalSeconds();
}

bool ALyudFunfair::CondOn(const FString& Cond) const
{
	const ULyudStreetLife* Street = ULyudStreetLife::Get(this);
	return Street && !Cond.IsEmpty() && Street->IsOn(Cond);
}

AHeroCharacter* ALyudFunfair::Hero() const
{
	return Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void ALyudFunfair::Toast(const FString& Key, const TArray<FStringFormatArg>& Args) const
{
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(LyudText::Get(Key, Args));
	}
}

void ALyudFunfair::StepGlow(float Dt, bool bSnap)
{
	using namespace LyudFunfairImpl;
	GlowClock += Dt;
	if (!bSnap && GlowClock < BulbStep * 0.9f)
	{
		return;
	}
	const float Step = GlowClock;
	GlowClock = 0.f;
	// at dusk the bulbs warm up over ~20 s, at closing they go down as slowly; out of sight (or at a build) at once
	const float Target = bEve && bOut ? 1.f : 0.f;
	const float WasFade = GlowFade;
	GlowFade = bSnap || !bNear ? Target : FMath::FInterpConstantTo(GlowFade, Target, Step, 1.f / BulbFadeSeconds);
	const bool bFadeMoved = bSnap || GlowFade != WasFade;
	if (bFadeMoved)
	{
		// the rides' and the props' lamps glow steadily, the warm lights under the strings come up with them
		for (UPointLightComponent* L : Lights)
		{
			if (!L) continue;
			L->SetVisibility(GlowFade > 0.f);
			L->SetIntensity(FairLightLumens * GlowFade);
		}
		if (GlowProps) GlowProps->SetScalarParameterValue(TEXT("Glow"), GlowFade);
	}
	float GlowOfA = BulbMid, GlowOfB = BulbMid;
	if (GlowFade > 0.f && bNear)
	{
		bGlowSteady = false;
		GlowPhase = FMath::Fmod(GlowPhase + Step, BulbBreath);
		if (GlowChase > 0.f)
		{
			// a chase: the halves swap at every step, bright against dim
			GlowChase -= Step;
			bChaseA = !bChaseA;
			GlowOfA = bChaseA ? 1.f : 0.2f;
			GlowOfB = bChaseA ? 0.2f : 1.f;
		}
		else
		{
			// a breath: one half swells while the other ebbs, never dark
			const float Swell = FMath::Sin(2.f * PI * GlowPhase / BulbBreath);
			GlowOfA = BulbMid + BulbDepth * Swell;
			GlowOfB = BulbMid - BulbDepth * Swell;
		}
	}
	else
	{
		// unlit, or too far to see a breath: one steady set, then none until the fade moves
		if (!bFadeMoved && bGlowSteady)
		{
			return;
		}
		bGlowSteady = true;
	}
	if (GlowA) GlowA->SetScalarParameterValue(TEXT("Glow"), GlowOfA * GlowFade);
	if (GlowB) GlowB->SetScalarParameterValue(TEXT("Glow"), GlowOfB * GlowFade);
}

void ALyudFunfair::ChaseBulbs()
{
	if (bEve && bNear && GlowFade > 0.5f)
	{
		GlowChase = LyudFunfairImpl::BulbChaseSeconds;
	}
}

void ALyudFunfair::SetMusic(bool bPlay)
{
	using namespace LyudFunfairImpl;
	if (!bPlay)
	{
		if (MusicLoop)
		{
			ULyudSoundscapeSubsystem::ReleaseLoop(MusicLoop, OrganSilence);
			MusicLoop = nullptr;
		}
		bMusicPlaysEve = false;
		return;
	}
	// the evening's tune once the bulbs are lit; asked once per change, so a tune not imported is not asked for every second
	const bool bWantEve = bEve && !MusicPoolEve.IsNone();
	if (MusicLoop && bWantEve == bMusicEve)
	{
		return;
	}
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (!Sound)
	{
		return;
	}
	const bool bFirst = !MusicLoop;
	UAudioComponent* Next = bWantEve ? Sound->AttachLoop(MusicPoolEve, MusicAt, OrganGainEve) : nullptr;
	const bool bGotEve = Next != nullptr;
	if (!Next && (bFirst || bMusicPlaysEve))
	{
		// the day's waltz (and in the evening while its own tune has no sound: a playing waltz just goes on)
		Next = Sound->AttachLoop(MusicPool, MusicAt, OrganGain);
	}
	bMusicEve = bWantEve;
	if (!Next)
	{
		return;
	}
	if (MusicLoop)
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(MusicLoop, OrganCrossfade);
	}
	Next->FadeIn(bFirst ? 1.5f : OrganCrossfade, 1.f);
	MusicLoop = Next;
	bMusicPlaysEve = bGotEve;
}

void ALyudFunfair::SetLaneSounds(bool bPlay)
{
	using namespace LyudFunfairImpl;
	if (!bPlay)
	{
		for (FEmitter& E : Emitters)
		{
			ULyudSoundscapeSubsystem::ReleaseLoop(E.Loop.Get(), LaneFadeOut);
			E.Loop = nullptr;
		}
		return;
	}
	const bool bSwell = bEve != bLaneEve;
	bLaneEve = bEve;
	ULyudSoundscapeSubsystem* Sound = nullptr;
	for (FEmitter& E : Emitters)
	{
		// made at the louder of its two gains, the day's level a share of it: the evening swells by the fader, no restart
		const float Top = FMath::Max3(E.Gain, E.GainEve, 0.01f);
		const float Level = (bEve ? E.GainEve : E.Gain) / Top;
		if (UAudioComponent* L = E.Loop.Get())
		{
			if (bSwell)
			{
				L->AdjustVolume(LaneEveFade, Level);
			}
			continue;
		}
		if (!Sound && !(Sound = ULyudSoundscapeSubsystem::Get(this)))
		{
			return;
		}
		// (a pool not imported yet gives nothing: asked again at the next check, a map lookup)
		if (UAudioComponent* L = E.At.IsValid() ? Sound->AttachLoop(E.Pool, E.At.Get(), Top, E.bClose, 0.f, 0.03f) : nullptr)
		{
			// each from its own place in the loop (every loop is 4 s or longer), so the crowd's two takes over three
			// points never speak in step
			L->FadeIn(LaneFadeIn, Level, FMath::FRandRange(0.f, 3.5f));
			E.Loop = L;
		}
	}
}

void ALyudFunfair::SetMachines()
{
	using namespace LyudFunfairImpl;
	ULyudSoundscapeSubsystem* Sound = nullptr;
	for (FRide& R : Rides)
	{
		if (R.Kind != TEXT("chain"))
		{
			continue;
		}
		if (!(bEarshot && R.bGo && R.V > 0.0) || !R.Crown.IsValid())
		{
			ULyudSoundscapeSubsystem::ReleaseLoop(R.Motor.Get(), 1.5f);
			ULyudSoundscapeSubsystem::ReleaseLoop(R.Jingle.Get(), 1.5f);
			R.Motor = nullptr;
			R.Jingle = nullptr;
			continue;
		}
		if (R.Motor.IsValid() && R.Jingle.IsValid())
		{
			continue;
		}
		if (!Sound && !(Sound = ULyudSoundscapeSubsystem::Get(this)))
		{
			return;
		}
		// the levels and the pitch follow at the next SoundStep (Tick)
		if (!R.Motor.IsValid())
		{
			R.Motor = Sound->AttachLoop(FName(MotorPool), R.Crown.Get(), MotorGain);
		}
		if (!R.Jingle.IsValid())
		{
			R.Jingle = Sound->AttachLoop(FName(ChainsPool), R.Crown.Get(), ChainsGain);
		}
	}
}

void ALyudFunfair::ReleaseSounds(float Fade)
{
	for (FEmitter& E : Emitters)
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(E.Loop.Get(), Fade);
		E.Loop = nullptr;
	}
	for (FRide& R : Rides)
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(R.Motor.Get(), Fade);
		ULyudSoundscapeSubsystem::ReleaseLoop(R.Jingle.Get(), Fade);
		R.Motor = nullptr;
		R.Jingle = nullptr;
	}
}

void ALyudFunfair::UpdateState(bool bForce)
{
	const bool bWasOut = bOut, bWasEve = bEve;
	bOut = CondOn(CondOut);
	bOpen = bOut && CondOn(CondOpen);
	bEve = bOut && CondOn(CondEve);
	if (bForce || !bStateKnown || bOut != bWasOut)
	{
		// put up or taken down: all of it at once (the things' plots go by the same condition, ULyudStreetLife)
		SetActorHiddenInGame(!bOut);
		SetActorEnableCollision(bOut);
	}
	const bool bSnapGlow = bForce || !bStateKnown || bOut != bWasOut;
	bStateKnown = true;

	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector(1e9);
	const FVector Middle = MusicAt ? MusicAt->GetComponentLocation() : GetActorLocation();
	bNear = !PC || !PC->PlayerCameraManager || FVector::DistSquared(Cam, Middle) < FMath::Square(LyudFunfairImpl::FunfairNearCm);
	if (bSnapGlow || bEve != bWasEve)
	{
		// put up or taken down: the glow at once; dusk and closing: the tick fades it (StepGlow)
		StepGlow(0.f, bSnapGlow);
	}

	// Sunday's closing firework: begun or over (the street's condition; the fair must stand)
	const bool bWasFireworks = bFireworks;
	bFireworks = bOut && !CondFireworks.IsEmpty() && CondOn(CondFireworks);
	if (bFireworks != bWasFireworks)
	{
		SetFireworks(bFireworks);
	}
	if (!bOpen)
	{
		bOrganDone = false;      // shut: next weekend the organ plays again
	}

	// the barrel organ plays while the fair is open and the hero is within earshot; silent from the firework to the closing
	SetMusic(bOpen && !bOrganDone && !MusicPool.IsNone() && MusicAt && FVector::DistSquared(Cam, Middle) < FMath::Square(double(MusicRadius) * 2.0));

	// the lane's own sounds: its crowd and stalls while open, the chain swing's machinery while it turns
	bEarshot = bOut && FVector::DistSquared(Cam, Middle) < FMath::Square(LyudFunfairImpl::EarshotCm);
	SetLaneSounds(bOpen && bEarshot);
	SetMachines();
}

void ALyudFunfair::SetFireworks(bool bOn)
{
	using namespace LyudFunfairImpl;
	UWorld* World = GetWorld();
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const FName GatherId(FireworksName);
	if (!bOn)
	{
		// over (its seven minutes, rain, the clock moved): the shells in the air burst and fade, the actor goes by itself
		if (ALyudFireworks* F = FireworksShow.Get())
		{
			F->StopShow();
		}
		FireworksShow = nullptr;
		if (People)
		{
			People->ClearGathering(GatherId);
		}
		StepFireworks(0.f);
		return;
	}
	// begun: for what is left of its hours (forced at another hour: a few minutes), from the festival's barge
	const FDateTime T = UGameCalendar::NowIn(World);
	const float Hour = T.GetHour() + T.GetMinute() / 60.f + T.GetSecond() / 3600.f;
	float Seconds = FireworksForcedSeconds;
	if (LyudStreet::InHours(Hour, LyudStreet::WfairFireworksAt, LyudStreet::WfairFireworksEnd))
	{
		Seconds = (LyudStreet::WfairFireworksEnd - Hour) * 3600.f;
	}
	if (ULyudFestivalSubsystem* Fest = ULyudFestivalSubsystem::Get(this))
	{
		FireworksShow = Fest->LaunchFireworks(FireworksWatch, Seconds);
	}
	// the people on the lane turn to the sea and watch (the festivals' gathering; the shells make it a sky show, so heads go
	// back, the curious point, photographers lift the camera: docs/town_manners.md)
	if (People && !FireworksPlace.IsNone())
	{
		const FVector Barge = FireworksShow.IsValid() ? FireworksShow->GetActorLocation() : FVector::ZeroVector;
		People->SetGathering(GatherId, FireworksPlace, Hour, FMath::Min(24.f, Hour + Seconds / 3600.f), FireworksPull, EPeopleGatherMode::Watch, Barge);
	}
	// the organ grinder stops for it and does not start again: it is the fair's last quarter of an hour
	bOrganDone = true;
	FireworksOnLane = 0.f;
	UE_LOG(LogLyudFunfair, Display, TEXT("LyudFunfair: the closing firework, %.0f s%s"), Seconds, FireworksShow.IsValid() ? TEXT("") : TEXT(" (no festival subsystem: no show)"));
	StepFireworks(0.f);
}

void ALyudFunfair::StepFireworks(float Dt)
{
	// the data's flag (the look-out's line of the firework): set again until the city things have read their data
	if (bFireworksFlag != bFireworks)
	{
		if (ULyudCityThings* City = ULyudCityThings::Get(this))
		{
			if (City->SetFlag(FName(LyudFunfairImpl::FireworksName), bFireworks))
			{
				bFireworksFlag = bFireworks;
			}
		}
	}
	// the hero on the lane for a while during it: the stamp (once; GiveStamp says no to one he has)
	if (bFireworks && Dt > 0.f && FireworksOnLane < LyudFunfairImpl::FireworksStampSeconds && HeroOnLane())
	{
		FireworksOnLane += Dt;
		if (FireworksOnLane >= LyudFunfairImpl::FireworksStampSeconds && !FireworksStamp.IsEmpty())
		{
			if (ULyudCityThings* City = ULyudCityThings::Get(this))
			{
				City->GiveStamp(FireworksStamp);
			}
		}
	}
}

bool ALyudFunfair::HeroOnLane() const
{
	const AHeroCharacter* H = Hero();
	if (!H)
	{
		return false;
	}
	// the frame's a (north along the kerb) and i (inland), metres
	const FVector D = (H->GetActorLocation() - FrameKerb) / 100.0;
	const double A = FVector::DotProduct(D, FrameAlong), I = -FVector::DotProduct(D, FrameSea);
	return A >= LaneA.X && A <= LaneA.Y && I >= LaneI.X && I <= LaneI.Y;
}

ALyudFairRides* ALyudFunfair::OldRides()
{
	return Old.Get();
}

int32 ALyudFunfair::OldIndex(const FRide& R)
{
	ALyudFairRides* O = OldRides();
	return O ? O->RideIndex(R.Kind) : INDEX_NONE;
}

void ALyudFunfair::RegisterCarriers()
{
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (!People)
	{
		return;
	}
	TWeakObjectPtr<ALyudFunfair> Self(this);
	for (int32 I = 0; I < Rides.Num(); I++)
	{
		People->SetSeatCarrier(Rides[I].Place, [Self, I](int32 Seat, FTransform& OutSeat) -> bool
		{
			ALyudFunfair* F = Self.Get();
			return F && F->Rides.IsValidIndex(I) && F->SeatOf(F->Rides[I], Seat, OutSeat);
		});
	}
	bCarriers = true;
}

FString ALyudFunfair::RideGateNear(const FVector& At, double MaxCm) const
{
	for (const FRide& R : Rides)
	{
		if ((R.Kind == TEXT("chain") || R.Kind == TEXT("boats")) && FVector::Dist2D(R.Gate, At) < MaxCm)
		{
			return R.Place;
		}
	}
	return FString();
}

bool ALyudFunfair::SeatOf(const FRide& R, int32 Seat, FTransform& Out) const
{
	if (Seat < 0)
	{
		return false;
	}
	if (R.Kind == TEXT("chain"))
	{
		const double Cruise = LyudFunfair::CruiseDeg(LyudFunfairImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp));
		const double U = FMath::Clamp(R.V / FMath::Max(1e-3, Cruise), 0.0, 1.0);
		const double Up01 = U * U * (3.0 - 2.0 * U);
		const double Psi = FMath::DegreesToRadians(double(R.Yaw) + FMath::Fmod(R.Angle, 360.0) + 360.0 * (Seat % R.Seats) / R.Seats);
		const FVector Radial(FMath::Cos(Psi), FMath::Sin(Psi), 0.0), Tangent(-FMath::Sin(Psi), FMath::Cos(Psi), 0.0);
		if (R.FlyV != R.V)
		{
			R.FlyV = R.V;
			R.FlyRad = LyudFunfair::FlyOutRad(R.V, R.Arm / 100.0, R.Chain / 100.0);
		}
		const double Fly = R.FlyRad;
		// out by the speed's fly-out angle, back (speeding up) or ahead (slowing down) by the trail, with a little sway
		const double Trail = R.bGo ? LyudFunfair::ChainTrailRadAt(LyudFunfairImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp),
			ClockSeconds(), R.TrailRadius, R.Chain / 100.0, Seat % R.Seats) : 0.0;
		const FVector Out0 = FVector::UpVector * FMath::Cos(Fly) - Radial * FMath::Sin(Fly);
		const FVector UpDir = Out0 * FMath::Cos(Trail) + Tangent * FMath::Sin(Trail);
		const FVector HangAt = R.At + FVector(0.0, 0.0, R.Top + R.Lift * Up01) + Radial * R.Arm;
		Out = FTransform(FRotationMatrix::MakeFromZX(UpDir, Tangent).ToQuat(), HangAt - UpDir * R.Chain);
		return true;
	}
	if (R.Kind == TEXT("boats"))
	{
		const int32 B = (Seat / 2) % R.Boats;
		const float Sx = (Seat % 2) ? 1.f : -1.f;
		const double Deg = B == 0 ? double(R.HeroBoatDeg)
			: (R.bGo ? LyudFunfair::BoatGoSwingDeg(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), ClockSeconds(), R.Hang / 100.0, R.Swing, B) : 0.0);
		const FQuat Base = FRotator(0.f, R.Yaw, 0.f).Quaternion();
		// a swing forward carries the keel toward the frame's +X: a turn of -Deg about its Y
		const FQuat Q = Base * FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Deg));
		const FVector Pivot = R.At + Base.RotateVector(FVector(0.0, (B - (R.Boats - 1) * 0.5) * R.Gap, R.Beam));
		Out = FTransform(FRotationMatrix::MakeFromXZ(Q.RotateVector(FVector(-Sx, 0.f, 0.f)), Q.RotateVector(FVector::UpVector)).ToQuat(),
			Pivot + Q.RotateVector(FVector(Sx * R.SeatOff, 0.f, -R.Hang)));
		return true;
	}
	if (const ALyudFairRides* O = Old.Get())
	{
		return O->SeatTransform(O->RideIndex(R.Kind), Seat, Out);
	}
	return false;
}

void ALyudFunfair::PoseRide(FRide& R, double Now, float Dt)
{
	if (R.Kind == TEXT("chain"))
	{
		const LyudFunfair::FTurning T = LyudFunfairImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp);
		const double Was = R.Angle, WasV = R.V;
		R.Angle = R.bGo ? LyudFunfair::AngleDeg(T, Now) : 0.0;
		R.V = R.bGo ? LyudFunfair::SpeedDeg(T, Now) : 0.0;
		// (the chairs' last swing settles in the first seconds of the stand: posed until it has)
		const bool bSettling = R.bGo && LyudFunfair::Phase(T.Cycle, Now) < R.Run + LyudFunfair::ChainSettle;
		if (R.bPosed && R.Angle == Was && R.V == WasV && !bSettling && !R.bSwaying)
		{
			return;
		}
		R.bSwaying = bSettling;
		if (R.bPosed && !bNear && R.V > 0.0)
		{
			return;     // out of sight only the pose it rests in is set
		}
		R.bPosed = true;
		const double U = FMath::Clamp(R.V / FMath::Max(1e-3, LyudFunfair::CruiseDeg(T)), 0.0, 1.0);
		const double Up01 = U * U * (3.0 - 2.0 * U);
		if (UStaticMeshComponent* C = R.Crown.Get())
		{
			C->SetWorldLocationAndRotation(R.At + FVector(0.0, 0.0, R.Top + R.Lift * Up01), FRotator(0.f, R.Yaw + (float)FMath::Fmod(R.Angle, 360.0), 0.f));
		}
		if (UInstancedStaticMeshComponent* I = R.Chairs.Get())
		{
			for (int32 K = 0; K < R.Seats; K++)
			{
				FTransform S;
				SeatOf(R, K, S);
				// the chair's mesh hangs from its origin: the seat's top is Chain below along its own up
				const FVector HangAt = S.GetLocation() + S.GetRotation().GetUpVector() * R.Chain;
				I->UpdateInstanceTransform(K, FTransform(S.GetRotation(), HangAt), true, false, true);
			}
		}
		return;
	}
	if (R.Kind == TEXT("boats"))
	{
		const bool bMoving = R.bGo && !LyudFunfair::Stands(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), Now);
		const bool bHeroBoat = HeroRide != INDEX_NONE && &Rides[HeroRide] == &R;
		if (R.bPosed && !bMoving && !bHeroBoat && R.HeroBoatDeg == 0.f && R.V == 0.0)
		{
			return;
		}
		if (R.bPosed && !bNear && bMoving && !bHeroBoat)
		{
			R.V = 1.0;      // (it runs, unseen: coming near in the middle of a go is not the go's beginning, no keeper's bell)
			return;
		}
		R.bPosed = true;
		R.V = bMoving ? 1.0 : 0.0;      // (remembers that it moved: one more pose brings the boats to rest)
		if (!bHeroBoat)
		{
			R.HeroBoatDeg = 0.f;
		}
		const FQuat Base = FRotator(0.f, R.Yaw, 0.f).Quaternion();
		const LyudFunfair::FCycle Cyc = LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset);
		for (int32 B = 0; B < R.BoatParts.Num(); B++)
		{
			if (UStaticMeshComponent* C = R.BoatParts[B].Get())
			{
				const double Deg = B == 0 ? double(R.HeroBoatDeg) : (bMoving ? LyudFunfair::BoatGoSwingDeg(Cyc, Now, R.Hang / 100.0, R.Swing, B) : 0.0);
				const FVector Pivot = R.At + Base.RotateVector(FVector(0.0, (B - (R.Boats - 1) * 0.5) * R.Gap, R.Beam));
				C->SetWorldLocationAndRotation(Pivot, Base * FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Deg)));
				if (bEarshot && R.CreakDeg.IsValidIndex(B))
				{
					// the beam creaks where the swing turns back (not every time), louder the higher it went
					const float D = (float)Deg;
					const int8 Way = D > R.CreakDeg[B] ? 1 : (D < R.CreakDeg[B] ? -1 : 0);
					if (Way != 0)
					{
						if (R.CreakDir[B] != 0 && Way != R.CreakDir[B] && FMath::Abs(D) > LyudFunfairImpl::CreakMinDeg
							&& FMath::FRand() < LyudFunfairImpl::CreakChance)
						{
							if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
							{
								Sound->PlayEffect(FName(LyudFunfairImpl::CreakPool), Pivot,
									LyudFunfairImpl::CreakGain * FMath::Clamp(FMath::Abs(D) / FMath::Max(1.f, R.Swing), 0.4f, 1.f));
							}
						}
						R.CreakDir[B] = Way;
					}
					R.CreakDeg[B] = D;
				}
			}
		}
	}
}

void ALyudFunfair::PhotoSights(TArray<TPair<FName, FVector>>& Out) const
{
	if (!bOut)
	{
		return;
	}
	// the lit lane: the warm lights fade up with the bulbs
	if (GlowFade > 0.5f)
	{
		for (const TObjectPtr<UPointLightComponent>& L : Lights)
		{
			if (L)
			{
				Out.Emplace(FName(TEXT("wfair_lights")), L->GetComponentLocation());
			}
		}
	}
	const double Now = ClockSeconds();
	for (const FRide& R : Rides)
	{
		if (!R.bGo)
		{
			continue;
		}
		const LyudFunfair::FCycle Cyc = LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset);
		if (R.Kind == TEXT("chain"))
		{
			const LyudFunfair::FTurning T = LyudFunfairImpl::TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp);
			const UStaticMeshComponent* Crown = R.Crown.Get();
			if (Crown && !LyudFunfair::Stands(Cyc, Now) && LyudFunfair::SpeedDeg(T, Now) >= 0.75 * LyudFunfair::CruiseDeg(T))
			{
				Out.Emplace(FName(TEXT("wfair_chain")), Crown->GetComponentLocation());
			}
		}
		else if (R.Kind == TEXT("boats"))
		{
			const FQuat Base = FRotator(0.f, R.Yaw, 0.f).Quaternion();
			for (int32 B = 0; B < R.Boats; B++)
			{
				bool bHigh = false;
				if (B == 0)
				{
					bHigh = FMath::Abs(R.HeroBoatDeg) >= 40.f;
				}
				else if (!LyudFunfair::Stands(Cyc, Now))
				{
					const double Top = R.Swing * LyudFunfair::BoatGoShare(Cyc, Now, B);
					bHigh = FMath::Abs(LyudFunfair::BoatGoSwingDeg(Cyc, Now, R.Hang / 100.0, R.Swing, B)) >= 0.8 * Top;
				}
				if (bHigh)
				{
					// the boat itself, under its pivot on the beam
					const FVector Pivot = R.At + Base.RotateVector(FVector(0.0, (B - (R.Boats - 1) * 0.5) * R.Gap, R.Beam));
					Out.Emplace(FName(TEXT("wfair_boats")), Pivot - FVector(0.0, 0.0, R.Hang * 0.8));
				}
			}
		}
	}
}

bool ALyudFunfair::PhotoBoard(FTransform& Out) const
{
	if (!bOut || !bPhotoBoard)
	{
		return false;
	}
	Out = PhotoBoardAt;
	return true;
}

bool ALyudFunfair::RideOpen(FRide& R)
{
	if (R.Kind == TEXT("chain") || R.Kind == TEXT("boats"))
	{
		return bOut && CondOn(R.When);
	}
	const ALyudFairRides* O = OldRides();
	return O && O->RidesOpen() && O->RideIndex(R.Kind) != INDEX_NONE;
}

bool ALyudFunfair::RideStands(FRide& R, double Now)
{
	if (R.Kind == TEXT("chain") || R.Kind == TEXT("boats"))
	{
		return !R.bGo || LyudFunfair::Stands(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), Now);
	}
	const ALyudFairRides* O = OldRides();
	return !O || O->RideStands(O->RideIndex(R.Kind));
}

double ALyudFunfair::RideStandLeft(FRide& R, double Now)
{
	return LyudFunfair::StandLeft(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), Now);
}

double ALyudFunfair::RideUntilStand(FRide& R, double Now)
{
	return RideStands(R, Now) ? 0.0 : LyudFunfair::UntilStand(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), Now);
}

// --- the hero's go -------------------------------------------------------------------------------------------------

bool ALyudFunfair::AskRide(const FString& ThingId)
{
	for (int32 I = 0; I < Rides.Num(); I++)
	{
		if (Rides[I].Thing == ThingId)
		{
			Board(I);
			return true;
		}
	}
	return false;
}

bool ALyudFunfair::HeroAshore(FTransform& Out) const
{
	if (!Rides.IsValidIndex(HeroRide))
	{
		return false;
	}
	// by his ride's gate, facing the ride, the capsule's middle a metre over the ground (as the cable car's platform spot)
	const FRide& R = Rides[HeroRide];
	Out = FTransform(FRotator(0.f, (float)(R.At - R.Gate).Rotation().Yaw, 0.f), R.Gate + FVector(0.0, 0.0, 100.0));
	return true;
}

bool ALyudFunfair::HeroFareOwed(FName& Ticket, int32& Rubles) const
{
	if (!Rides.IsValidIndex(HeroRide) || bHeroRan)
	{
		return false;
	}
	const FRide& R = Rides[HeroRide];
	Ticket = R.Ticket;
	Rubles = R.Ticket.IsNone() ? FMath::Max(0, R.Price) : 0;
	return !Ticket.IsNone() || Rubles > 0;
}

void ALyudFunfair::DropHeroGoForLoad()
{
	if (Rides.IsValidIndex(HeroRide))
	{
		bHeroRan = true;     // (no fare back: EndGo refunds only a go that has not run)
		EndGo(false);
	}
}

void ALyudFunfair::PlaceHeroSeat()
{
	if (!Rides.IsValidIndex(HeroRide) || !HeroSeat)
	{
		return;
	}
	const FRide& R = Rides[HeroRide];
	FTransform S;
	if (SeatOf(R, 0, S))
	{
		// the seat's frame for AHeroCharacter::SitOn: on the "floor" under the cushion's front edge, X the way he faces, all
		// of it leaning with the chair or the boat (SetSeatTilt: the body is rigid in this frame, the hips stay on the seat)
		const FQuat Q = S.GetRotation();
		HeroSeat->SetWorldLocationAndRotation(S.GetLocation() + Q.GetForwardVector() * 18.0 - Q.GetUpVector() * R.SeatCm, Q);
	}
}

void ALyudFunfair::Board(int32 Ride)
{
	AHeroCharacter* H = Hero();
	// (not from the saddle or with a bicycle led by hand: E there is the bike's)
	if (!H || !Rides.IsValidIndex(Ride) || HeroRide != INDEX_NONE || H->IsSeated() || H->IsOnBike() || H->IsLeadingBike())
	{
		return;
	}
	FRide& R = Rides[Ride];
	const double Now = ClockSeconds();
	const bool bOurs = R.Kind == TEXT("chain") || R.Kind == TEXT("boats");
	if (!RideOpen(R))
	{
		Toast(TEXT("wfair.ride.closed"));
		return;
	}
	if (!RideStands(R, Now))
	{
		Toast(TEXT("wfair.ride.wait"), { FStringFormatArg(FMath::CeilToInt32(RideUntilStand(R, Now))) });
		return;
	}
	const double Left = RideStandLeft(R, Now);
	if (Left < LyudFunfairImpl::MinBoard)
	{
		Toast(TEXT("wfair.ride.wait"), { FStringFormatArg(FMath::CeilToInt32(Left + R.Run)) });
		return;
	}
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Inv)
	{
		return;
	}
	if (!R.Ticket.IsNone())
	{
		if (Inv->Count(R.Ticket) < 1)
		{
			Toast(TEXT("wfair.ride.no_ticket"));
			return;
		}
		Inv->Remove(R.Ticket, 1);
	}
	else if (R.Price > 0 && !Inv->Spend(R.Price))
	{
		Toast(TEXT("wfair.ride.no_money"), { FStringFormatArg(R.Price) });
		return;
	}
	USceneComponent* Base = nullptr;
	ALyudFairRides* O = OldRides();
	HeroRide = Ride;
	if (bOurs)
	{
		R.HeroBoatDeg = 0.f;
		PlaceHeroSeat();
		Base = HeroSeat;
		H->AddTickPrerequisiteActor(this);
	}
	else if (O)
	{
		Base = O->HoldHeroSeat(O->RideIndex(R.Kind), 0, R.SeatCm);
		H->AddTickPrerequisiteActor(O);
	}
	if (Base)
	{
		H->SitOn(Base, FTransform::Identity, R.SeatCm, Base->GetComponentTransform().InverseTransformPosition(R.Gate));
		if (bOurs && H->IsSeated())
		{
			// he leans with the chair or the boat; the view takes only a share of it (lyud.Funfair.ViewTilt)
			H->SetSeatTilt(LyudFunfairImpl::CVarViewTilt.GetValueOnGameThread());
		}
	}
	if (!Base || !H->IsSeated())
	{
		// no seat after all: the fare back
		HeroRide = INDEX_NONE;
		if (!R.Ticket.IsNone()) Inv->Add(R.Ticket, 1, false);
		else if (R.Price > 0) Inv->Earn(R.Price);
		if (O && !bOurs) O->HoldHeroSeat(O->RideIndex(R.Kind), INDEX_NONE, R.SeatCm);
		return;
	}
	// the fare heard as it is paid, and the seat taking his weight
	FareSound(R);
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(FName(LyudFunfairImpl::CreakPool), Base->GetComponentLocation(), 0.5f);
	}
	HeroBase = Base;
	bHeroHolds = false;
	bHeroRan = false;
	bWantOff = false;
	bHeroPumpTold = false;
	HeroInput = 0.f;
	BoatAngle = BoatSpeed = BoatPeak = 0.0;
	BoatSwings = 0;
	bBoatBell = false;
	TWeakObjectPtr<ALyudFunfair> Self(this);
	H->SeatMove = [Self](const FVector2D& V)
	{
		if (ALyudFunfair* F = Self.Get()) F->HeroInput = (float)FMath::Clamp(V.Y, -1.0, 1.0);
	};
	// Space asks to get off: answered in the tick (only while the ride stands)
	H->SeatLeave = [Self]() -> bool
	{
		if (ALyudFunfair* F = Self.Get()) F->bWantOff = true;
		return false;
	};
	Toast(TEXT("wfair.ride.soon"), { FStringFormatArg(FMath::CeilToInt32(Left)) });
	SetActorTickInterval(0.f);
}

void ALyudFunfair::HoldOn(AHeroCharacter& H, const FRide& R)
{
	UHeroReachComponent* Reach = UHeroReachComponent::Get(&H);
	const USceneComponent* Base = HeroBase.Get();
	const APlayerController* PC = Cast<APlayerController>(H.GetController());
	// (a hand taken by something of its own, the diary held up over the hold: he lets go meanwhile)
	if (!Reach || !Base || !PC || H.IsHandTaken() || (Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this)))
	{
		LetGo(&H);
		return;
	}
	// the grips in the seat's frame (X the way he faces, Y to his right, Z up from under the cushion): the chair's chains
	// at his sides, the boat's rails before him (forward and back with the pump), the old rides' bar or pole
	const float Seat = R.SeatCm;
	FVector GripR, GripL;
	FVector Finger(1.f, 0.f, 0.f);
	if (R.Kind == TEXT("chain"))
	{
		GripR = FVector(-4.f, 24.f, Seat + 34.f);
		GripL = FVector(-4.f, -24.f, Seat + 34.f);
	}
	else if (R.Kind == TEXT("boats"))
	{
		const float Pull = 7.f * HeroInput;
		GripR = FVector(30.f - Pull, 20.f, Seat + 26.f);
		GripL = FVector(30.f - Pull, -20.f, Seat + 26.f);
	}
	else
	{
		GripR = FVector(28.f, 12.f, Seat + 24.f);
		GripL = FVector(28.f, -12.f, Seat + 24.f);
	}
	const FTransform SeatFrame = Base->GetComponentTransform();
	const FTransform Eyes(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f), H.EyeLocation());
	auto Pose = [&SeatFrame, &Eyes](const FVector& Grip, const FVector& InFinger, const FVector& InNormal)
	{
		FHeroHoldPose P;
		P.Pos = Eyes.InverseTransformPosition(SeatFrame.TransformPosition(Grip));
		P.FingerDir = Eyes.InverseTransformVectorNoScale(SeatFrame.TransformVectorNoScale(InFinger));
		P.PalmNormal = Eyes.InverseTransformVectorNoScale(SeatFrame.TransformVectorNoScale(InNormal));
		P.PitchFollow = 0.f;
		P.Curl = 0.85f;
		P.BlendTime = 0.35f;
		// the chain, the rail or the bar in the fist (palm frame: X the fingers, Z out of the palm, Y along the grip)
		P.Shape.AddCapsule(FVector(0.f, 0.f, 1.8f), FVector(0.f, 1.f, 0.f), 6.f, 1.4f);
		return P;
	};
	// the chains hang down by his sides: the palms toward him, the fingers forward round them; the rails and the bar lie
	// across: the palms down on them
	const bool bSides = R.Kind == TEXT("chain");
	Reach->SetOverrideHold(Pose(GripR, Finger, bSides ? FVector(0.f, -1.f, 0.f) : FVector(0.f, 0.f, -1.f)), this, EHeroHoldPriority::Grip);
	Reach->SetLeftHold(Pose(GripL, Finger, bSides ? FVector(0.f, 1.f, 0.f) : FVector(0.f, 0.f, -1.f)), this);
	bHeroHolds = true;
}

void ALyudFunfair::LetGo(AHeroCharacter* H)
{
	if (!bHeroHolds)
	{
		return;
	}
	bHeroHolds = false;
	if (UHeroReachComponent* Reach = H ? UHeroReachComponent::Get(H) : nullptr)
	{
		Reach->ClearOverrideHold(this);
		Reach->ClearLeftHold(this);
	}
}

void ALyudFunfair::FareSound(const FRide& R) const
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (!Sound || (R.Ticket.IsNone() && R.Price <= 0))
	{
		return;
	}
	// a ticket is paper (the menu card's rustle, the one paper take imported), the old rides' fare coins
	Sound->PlayEffect(R.Ticket.IsNone() ? TEXT("rest_coins") : TEXT("rest_menu"), R.Gate + FVector(0.0, 0.0, 100.0), R.Ticket.IsNone() ? 0.6f : 0.5f);
}

void ALyudFunfair::EndGo(bool bWhole)
{
	if (!Rides.IsValidIndex(HeroRide))
	{
		HeroRide = INDEX_NONE;
		return;
	}
	FRide& R = Rides[HeroRide];
	const bool bOurs = R.Kind == TEXT("chain") || R.Kind == TEXT("boats");
	AHeroCharacter* H = Hero();
	ALyudFairRides* O = OldRides();
	if (H)
	{
		LetGo(H);
		if (H->IsSeated())
		{
			H->StandUp();
			// off the seat: its creak as his weight leaves it
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(FName(LyudFunfairImpl::CreakPool), H->GetActorLocation(), 0.4f);
			}
		}
		if (AActor* Carrier = bOurs ? static_cast<AActor*>(this) : static_cast<AActor*>(O))
		{
			H->RemoveTickPrerequisiteActor(Carrier);
		}
	}
	if (O && !bOurs)
	{
		O->HoldHeroSeat(O->RideIndex(R.Kind), INDEX_NONE, R.SeatCm);
	}
	R.HeroBoatDeg = 0.f;
	R.bPosed = false;
	HeroRide = INDEX_NONE;
	HeroInput = 0.f;
	HeroBase.Reset();
	if (bWhole)
	{
		if (ULyudCityThings* Things = ULyudCityThings::Get(this))
		{
			Things->GiveStamp(TEXT("wfair_rides/") + R.Id);
		}
		Toast(TEXT("wfair.ride.done.") + R.Id);
	}
	else if (!bHeroRan)
	{
		// off before it started: the fare back
		if (ULyudInventory* Inv = ULyudInventory::Get(this))
		{
			if (!R.Ticket.IsNone()) Inv->Add(R.Ticket, 1, false);
			else if (R.Price > 0) Inv->Earn(R.Price);
			FareSound(R);
		}
	}
}

void ALyudFunfair::TickHero(double Now, float Dt)
{
	if (!Rides.IsValidIndex(HeroRide))
	{
		return;
	}
	FRide& R = Rides[HeroRide];
	AHeroCharacter* H = Hero();
	if (!H || !H->IsSeated())
	{
		// something else stood him up (a load, a teleport)
		EndGo(false);
		return;
	}
	const bool bStands = RideStands(R, Now);
	if (!bStands && !bHeroRan)
	{
		bHeroRan = true;
		Toast(TEXT("wfair.ride.go"));
	}
	if (R.Kind == TEXT("boats"))
	{
		if (bHeroRan)
		{
			// his own boat: a pendulum he pumps; the keeper's board brakes it as the go ends
			LyudFunfair::FBoat B;
			B.AngleRad = BoatAngle;
			B.SpeedRad = BoatSpeed;
			B.PeakRad = BoatPeak;
			B.bBell = bBoatBell;
			B.Swings = BoatSwings;
			const double Brake = bStands || RideUntilStand(R, Now) < 9.0 ? 1.0 : 0.0;
			LyudFunfair::StepBoat(B, Dt, Brake > 0.0 ? 0.0 : HeroInput, R.Hang / 100.0, Brake);
			if (B.bBell && !bBoatBell)
			{
				Toast(TEXT("wfair.ride.bell"));
				if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
				{
					Sound->PlayEffect(TEXT("wfair_bell"), R.At + FVector(0.0, 0.0, R.Beam), 1.f);
				}
				ChaseBulbs();
			}
			BoatAngle = B.AngleRad;
			BoatSpeed = B.SpeedRad;
			BoatPeak = B.PeakRad;
			bBoatBell = B.bBell;
			BoatSwings = B.Swings;
			R.HeroBoatDeg = (float)FMath::RadiansToDegrees(BoatAngle);
			if (!bHeroPumpTold && !bStands && RideUntilStand(R, Now) < R.Run - 4.0)
			{
				bHeroPumpTold = true;
				Toast(TEXT("wfair.ride.pump"));
			}
		}
		PoseRide(R, Now, Dt);
	}
	if (R.Kind == TEXT("chain") || R.Kind == TEXT("boats"))
	{
		PlaceHeroSeat();
	}
	HoldOn(*H, R);
	if (bStands && bHeroRan)
	{
		// the go is over once the ride stands (his boat: once the board has stilled it, or a few seconds on)
		const bool bStill = R.Kind != TEXT("boats") || FMath::Abs(R.HeroBoatDeg) < 1.5f || RideStandLeft(R, Now) < R.Stand - 8.0;
		if (bStill)
		{
			EndGo(true);
			return;
		}
	}
	if (bWantOff)
	{
		bWantOff = false;
		if (bStands)
		{
			EndGo(false);
		}
		else
		{
			Toast(TEXT("wfair.ride.wait"), { FStringFormatArg(FMath::CeilToInt32(RideUntilStand(R, Now))) });
		}
	}
}

void ALyudFunfair::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateCheck -= DeltaSeconds;
	if (StateCheck <= 0.f)
	{
		StateCheck = 1.f;
		UpdateState(false);
		if (bFireworks || bFireworksFlag)
		{
			StepFireworks(1.f);
		}
		OldSearch -= 1.f;
		if (!Old.IsValid() && OldSearch <= 0.f)
		{
			// the old fair's rides are spawned by the public spaces: found once, then given the json's cycles (looked for
			// every ten seconds while there are none, not every second all game)
			OldSearch = 10.f;
			TActorIterator<ALyudFairRides> It(GetWorld());
			if (It)
			{
				Old = *It;
				for (const FRide& R : Rides)
				{
					const int32 I = It->RideIndex(R.Kind);
					if (I != INDEX_NONE)
					{
						It->SetCycle(I, R.Run, R.Stand, R.Offset, R.Turns, R.Ramp);
					}
				}
			}
		}
		if (!bCarriers)
		{
			RegisterCarriers();
		}
	}
	StepGlow(DeltaSeconds, false);
	const double Now = ClockSeconds();
	bool bMoving = false;
	// the machines' pitch and volume: SoundStep apart while the actor ticks every frame, at each tick when slower
	SoundClock -= DeltaSeconds;
	const bool bSoundStep = SoundClock <= 0.f;
	if (bSoundStep)
	{
		SoundClock = LyudFunfairImpl::SoundStep;
	}
	for (FRide& R : Rides)
	{
		if (R.Kind != TEXT("chain") && R.Kind != TEXT("boats"))
		{
			continue;
		}
		const bool bStands = LyudFunfair::Stands(LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset), Now);
		if (bStands)
		{
			if (!R.bStood && R.bGo && bNear && bOut)
			{
				// a go is over: the operator points the next riders to the gate
				CueOperator(R, FName(LyudFunfairImpl::PointName), 3.f);
			}
			R.bGo = bOut && CondOn(R.When);       // (decided between goes: a go begun is finished though the hour struck)
		}
		else if (R.bGo && R.V == 0.0 && bNear && bOut)
		{
			// a go begins: the keeper's bell, and the operator's hand up for it
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("wfair_bell"), R.Gate + FVector(0.0, 0.0, 150.0), 0.7f);
			}
			ChaseBulbs();
			CueOperator(R, FName(LyudFunfairImpl::WaveName), 2.6f);
		}
		R.bStood = bStands;
		const bool bHeroBoat = HeroRide != INDEX_NONE && &Rides[HeroRide] == &R && R.Kind == TEXT("boats");
		if (!bHeroBoat)
		{
			PoseRide(R, Now, DeltaSeconds);
		}
		if (bSoundStep && (R.Motor.IsValid() || R.Jingle.IsValid()))
		{
			using namespace LyudFunfairImpl;
			const double U = FMath::Clamp(R.V / FMath::Max(1e-3, LyudFunfair::CruiseDeg(TurningOf(R.Run, R.Stand, R.Offset, R.Turns, R.Ramp))), 0.0, 1.0);
			if (UAudioComponent* M = R.Motor.Get())
			{
				M->SetPitchMultiplier(FMath::Lerp(MotorPitchLo, MotorPitchHi, (float)U));
				M->AdjustVolume(SoundStep, U > 0.0 ? FMath::Lerp(MotorFloor, 1.f, (float)U) : 0.f);
			}
			if (UAudioComponent* J = R.Jingle.Get())
			{
				J->SetPitchMultiplier(FMath::Lerp(0.9f, ChainsPitchHi, (float)U));
				J->AdjustVolume(SoundStep, (float)(U * U));
			}
		}
		bMoving |= (R.bGo && !bStands) || R.bSwaying;      // (the chairs' last swing settling: smooth, not twice a second)
	}
	TickHero(Now, DeltaSeconds);
	// the bulbs breathe while they are lit and seen (a set every BulbStep), otherwise twice a second is plenty
	// (taken down, or out of sight: nothing to pose or light but the state's check, once a second)
	const bool bBulbsLive = bNear && (bEve || GlowFade > 0.f);
	SetActorTickInterval((bMoving && bNear && bOut) || HeroRide != INDEX_NONE ? 0.f
		: (bBulbsLive ? LyudFunfairImpl::BulbStep : (bOut && bNear ? 0.5f : 1.f)));
}

void ALyudFunfair::CueOperator(const FRide& R, FName Gesture, float Secs)
{
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (!People || R.Place.IsEmpty())
	{
		return;
	}
	// (once a go, two rides: the list StaffOnShift makes is no per-frame cost)
	for (const int32 Id : People->StaffOnShift(FName(*R.Place), FName(LyudFunfairImpl::OperatorRole)))
	{
		People->ReactManner(Id, Gesture, Secs);
	}
}

FString ALyudFunfair::DebugReport() const
{
	int32 LaneLoops = 0;
	for (const FEmitter& E : Emitters)
	{
		LaneLoops += E.Loop.IsValid() ? 1 : 0;
	}
	FString S = FString::Printf(TEXT("FUNFAIR out %d open %d eve %d near %d, parts %d, lights %d, glow %.2f, music %d (evening tune %d), lane loops %d/%d (earshot %d), hero ride %d, "
		"firework %d (show %d, organ silent %d, hero on the lane %d, %.0f s)"),
		bOut ? 1 : 0, bOpen ? 1 : 0, bEve ? 1 : 0, bNear ? 1 : 0, Parts.Num(), Lights.Num(), GlowFade, MusicLoop ? 1 : 0, bMusicPlaysEve ? 1 : 0,
		LaneLoops, Emitters.Num(), bEarshot ? 1 : 0, HeroRide,
		bFireworks ? 1 : 0, FireworksShow.IsValid() ? 1 : 0, bOrganDone ? 1 : 0, HeroOnLane() ? 1 : 0, FireworksOnLane);
	const double Now = ClockSeconds();
	for (const FRide& R : Rides)
	{
		const LyudFunfair::FCycle C = LyudFunfairImpl::CycleOf(R.Run, R.Stand, R.Offset);
		S += FString::Printf(TEXT("\n  %s: go %d, stands %d (%.0f s left), till stand %.0f s, angle %.1f, v %.1f, machine sound %d"), *R.Id, R.bGo ? 1 : 0,
			LyudFunfair::Stands(C, Now) ? 1 : 0, LyudFunfair::StandLeft(C, Now), LyudFunfair::UntilStand(C, Now), FMath::Fmod(R.Angle, 360.0), R.V,
			(R.Motor.IsValid() || R.Jingle.IsValid()) ? 1 : 0);
	}
	return S;
}

// --- the subsystem -------------------------------------------------------------------------------------------------

ULyudFunfairSubsystem* ULyudFunfairSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<ULyudFunfairSubsystem>() : nullptr;
}

static TAutoConsoleVariable<int32> CVarFunfair(TEXT("lyud.Funfair"), 1, TEXT("lyud.Funfair 0: no weekend fair on the promenade (read when the level opens)"));

void ULyudFunfairSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarFunfair.GetValueOnGameThread() == 0 || !InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")))
	{
		return;
	}
	const TSharedPtr<FJsonObject> Doc = LyudFunfairImpl::LoadLayout();
	if (!Doc)
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	ALyudFunfair* A = InWorld.SpawnActor<ALyudFunfair>(SP);
	if (!A)
	{
		return;
	}
	if (!A->Build(Doc))
	{
		A->Destroy();
		return;
	}
	Actor = A;
	if (ULyudCityThings* Things = ULyudCityThings::Get(&InWorld))
	{
		OpenHandle = Things->OnOpen.AddUObject(this, &ULyudFunfairSubsystem::OnCityOpen);
	}
	// The rides are not saved (a loaded game finds them where the clock has them and the hero on his feet), and a seated
	// hero is saved where he would stand getting up: his seat's exit, which a turning ride carries round and up with the
	// seat (the wheel: 15 m into the air, and a fall on loading). Aboard, he is saved on the ground by his ride's gate.
	// Aboard before his go began, the save also owes him the fare (the record "Funfair"): the pocket it holds has paid for a
	// go the load does not give him, so loading it gives the ticket or the coins back; the running game keeps him aboard,
	// paid, as he was.
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			FTransform Ashore;
			if (Save && Save->bHasPlayer && Actor && Actor->HeroAshore(Ashore))
			{
				Save->PlayerTransform = Ashore;
			}
			if (Save && Actor && Actor->HeroFareOwed(FareTicket, FareRubles))
			{
				Save->WriteObject(TEXT("Funfair"), this);
			}
			FareTicket = NAME_None;
			FareRubles = 0;
		});
		// the live game's go ends first, its fare not given back: the load's pocket never paid it (else the "stood up by a
		// load" check in TickHero refunded it into the loaded pocket, on top of the save's own fare below)
		Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			if (Actor)
			{
				Actor->DropHeroGoForLoad();
			}
		});
		// (after the save's objects, the pocket among them, are restored)
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			FareTicket = NAME_None;
			FareRubles = 0;
			if (!Save || !Save->ReadObject(TEXT("Funfair"), this))
			{
				return;
			}
			if (ULyudInventory* Inv = ULyudInventory::Get(this))
			{
				if (!FareTicket.IsNone()) Inv->Add(FareTicket, 1, false);
				else if (FareRubles > 0) Inv->Earn(FareRubles);
				UE_LOG(LogLyudFunfair, Display, TEXT("FUNFAIR fare back on load: %s %d"), *FareTicket.ToString(), FareRubles);
			}
			FareTicket = NAME_None;
			FareRubles = 0;
		});
	}
}

void ULyudFunfairSubsystem::Deinitialize()
{
	if (ULyudCityThings* Things = ULyudCityThings::Get(this))
	{
		Things->OnOpen.Remove(OpenHandle);
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		// the save subsystem outlives the level: no hook into a fair that is gone (a left level's subsystem not yet collected
		// would otherwise give the fare back a second time on the load that left it)
		Saves->OnBeforeSave.RemoveAll(this);
		Saves->OnBeforeLoad.RemoveAll(this);
		Saves->OnAfterLoad.RemoveAll(this);
	}
	Actor = nullptr;
	Super::Deinitialize();
}

void ULyudFunfairSubsystem::OnCityOpen(FName Screen, int32 Thing)
{
	if (Screen != TEXT("ride") || !Actor)
	{
		return;
	}
	if (const ULyudCityThings* Things = ULyudCityThings::Get(this))
	{
		Actor->AskRide(Things->ThingId(Thing));
	}
}

namespace LyudFunfairConsole
{
	FAutoConsoleCommandWithWorld GInfo(TEXT("lyud.Funfair.Info"), TEXT("lyud.Funfair.Info: the weekend fair's state and its rides (FUNFAIR ...)"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W)
		{
			if (const ALyudFunfair* F = LyudFunfairImpl::FairOf(W))
			{
				UE_LOG(LogLyudFunfair, Display, TEXT("%s"), *F->DebugReport());
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs GRide(TEXT("lyud.Funfair.Ride"), TEXT("lyud.Funfair.Ride <thing id>: ask for a go at a ride's gate (P-WFAIR-CHAIN/chain_gate)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
		{
			ALyudFunfair* F = LyudFunfairImpl::FairOf(W);
			if (F && Args.Num() > 0 && !F->AskRide(Args[0]))
			{
				UE_LOG(LogLyudFunfair, Warning, TEXT("lyud.Funfair.Ride: no ride at '%s'"), *Args[0]);
			}
		}));
}

#if LYUD_FUNFAIR_DEV
namespace LyudFunfairDev
{
	using namespace LyudDev;
	bool IsForced(UWorld* W, const TCHAR* Cond)
	{
		const ULyudStreetLife* S = ULyudStreetLife::Get(W);
		return S && S->IsOn(Cond);
	}
	void ForceFair(UWorld* W, bool bEvening)
	{
		ULyudStreetLife* S = ULyudStreetLife::Get(W);
		if (!S)
		{
			return;
		}
		const bool bOn = !S->IsOn(bEvening ? TEXT("wfair_eve") : TEXT("wfair_open"));
		S->Force(TEXT("wfair_out"), bOn ? 1 : -1);
		S->Force(TEXT("wfair_open"), bOn ? 1 : -1);
		S->Force(TEXT("fair_rides"), bOn ? 1 : -1);
		if (bEvening || !bOn)
		{
			S->Force(TEXT("wfair_eve"), bOn ? 1 : -1);
		}
	}
	FAutoAction GOpen(TEXT("wfair.open"), TEXT("wfair"), TEXT("dev.action.wfair.open"),
		[](UWorld* W) { ForceFair(W, false); }, [](UWorld* W) { return IsForced(W, TEXT("wfair_open")); });
	FAutoAction GEvening(TEXT("wfair.evening"), TEXT("wfair"), TEXT("dev.action.wfair.evening"),
		[](UWorld* W) { ForceFair(W, true); }, [](UWorld* W) { return IsForced(W, TEXT("wfair_eve")); });
	/** Sunday's closing firework now, at any hour (the fair put up, open and lit with it): a four-minute show; again: back
	 *  to the date and the weather. */
	void ForceFireworks(UWorld* W)
	{
		ULyudStreetLife* S = ULyudStreetLife::Get(W);
		if (!S)
		{
			return;
		}
		const int32 V = S->IsOn(TEXT("wfair_fireworks")) ? -1 : 1;
		for (const TCHAR* C : { TEXT("wfair_out"), TEXT("wfair_open"), TEXT("wfair_eve"), TEXT("wfair_fireworks") })
		{
			S->Force(C, V);       // (the street looks again at its next tick)
		}
	}
	FAutoAction GFireworks(TEXT("wfair.fireworks"), TEXT("wfair"), TEXT("dev.action.wfair.fireworks"),
		[](UWorld* W) { ForceFireworks(W); }, [](UWorld* W) { return IsForced(W, TEXT("wfair_fireworks")); });
	FAutoAction GTicket(TEXT("wfair.ticket"), TEXT("wfair"), TEXT("dev.action.wfair.ticket"),
		[](UWorld* W)
		{
			if (ULyudInventory* Inv = ULyudInventory::Get(W))
			{
				Inv->Add(TEXT("fair_ticket"), 3);
				Inv->Earn(30);
			}
		});
}
#endif

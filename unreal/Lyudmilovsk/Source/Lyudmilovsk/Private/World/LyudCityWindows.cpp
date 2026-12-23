#include "World/LyudCityWindows.h"
#include "LyudJsonCache.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/LyudSky.h"

static TAutoConsoleVariable<int32> CVarCityWindows(TEXT("lyud.CityWindows"), 1,
	TEXT("The town's lit windows in the terrace walls (ALyudCityWindows): 1 on, 0 not spawned. "
		 "lyud.CityWindows.All 1 lights every window (a look at them all), 0 back to normal."));
static TAutoConsoleVariable<int32> CVarCityWindowsAll(TEXT("lyud.CityWindows.All"), 0,
	TEXT("1: every town window lit (a check), 0: the schedule or the town's life decides."));
static TAutoConsoleVariable<float> CVarCityWindowsRoom(TEXT("lyud.CityWindows.RoomDistance"), 45.f,
	TEXT("Metres: nearer than this a promenade unit's lit pane steps aside and the real room shows through the shop "
		 "glass (back 6 m further out). 0: the pane always covers the glass."));
static TAutoConsoleVariable<int32> CVarCityWindowsPools(TEXT("lyud.CityWindows.Pools"), 1,
	TEXT("1: a lit lane lamp lays a soft pool of light on the lane under it (an additive quad, no light), 0: none "
		 "(the Low effects level)."), ECVF_Scalability);

namespace
{
	// lamp colours behind the curtains: warm incandescent, a cooler LED, a TV's blue, the shops' strip lights
	struct FTint { FLinearColor Color; float Intensity; };
	const FTint CityWindowsTints[] = {
		{ FLinearColor(1.f, 0.58f, 0.24f), 3.2f },
		{ FLinearColor(1.f, 0.82f, 0.6f), 2.6f },
		{ FLinearColor(0.38f, 0.5f, 1.f), 1.2f },
		{ FLinearColor(1.f, 0.92f, 0.78f), 4.5f },
		{ FLinearColor(1.f, 0.72f, 0.42f), 8.f },      // street lamps (warm LED)
	};
	constexpr int32 NumTints = UE_ARRAY_COUNT(CityWindowsTints);
	// M_City_WindowGlow's room kinds (unreal/scripts/city_night_hlsl.py) and its per-instance custom data
	enum ECityWindowKind : int8 { CWK_Curtains = 0, CWK_Open = 1, CWK_Kitchen = 2, CWK_TV = 3, CWK_Shop = 4, CWK_Lens = 5, CWK_Blinds = 6 };
	constexpr int32 CityWindowsCustomFloats = 6;     // kind, hash, level, width m, height m, centre height cm
	constexpr float CityWindowsPoolRadiusM = 4.6f;   // the pool's half length along the lane (0.8 of it across)
	constexpr float CityWindowsPoolIntensity = 0.55f;
	constexpr double CityWindowsPoolCullCm = 40000.0;  // the pools' cull distance (Refresh hides them all beyond it)

	uint32 HashName(const FString& S)
	{
		uint32 H = 2166136261u;
		for (TCHAR C : S)
		{
			H = (H ^ uint32(C)) * 16777619u;
		}
		return H;
	}

	float Frac(uint32 H, uint32 Salt)
	{
		uint32 X = H ^ (Salt * 0x9E3779B9u);
		X ^= X >> 16; X *= 0x7feb352du; X ^= X >> 15; X *= 0x846ca68bu; X ^= X >> 16;
		return float(X & 0xffffff) / float(0xffffff);
	}

	FVector CityWindowsV3(const TArray<TSharedPtr<FJsonValue>>& A) { return FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()); }
}

ALyudCityWindows::ALyudCityWindows()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool ALyudCityWindows::Build()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("City/city_plan.json");
	// shared with the festival town, the fishing places, the festivals and the dev panel: parsed once a run, read-only
	const TSharedPtr<FJsonObject> Doc = LyudJsonCache::Get(TEXT("City/city_plan.json"));
	if (!Doc)
	{
		UE_LOG(LogTemp, Warning, TEXT("CITY windows: no %s"), *Path);
		return false;
	}
	auto AddWindows = [this](const TArray<TSharedPtr<FJsonValue>>& Owners, bool bShop)
	{
		for (const TSharedPtr<FJsonValue>& OV : Owners)
		{
			const TSharedPtr<FJsonObject> O = OV->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Ws = nullptr;
			if (!O || !O->TryGetArrayField(TEXT("windows"), Ws))
			{
				continue;
			}
			const double Yaw = O->GetNumberField(TEXT("yaw"));
			const FVector N(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)), 0.0);
			const FVector Along(-N.Y, N.X, 0.0);
			const FRotator Rot = FRotationMatrix::MakeFromZX(N, Along).Rotator();
			const uint32 FlatHash = HashName(O->GetStringField(TEXT("id")));
			for (const TSharedPtr<FJsonValue>& WV : *Ws)
			{
				const TSharedPtr<FJsonObject> W = WV->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* Ue = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
				if (!W || !W->TryGetArrayField(TEXT("ue"), Ue) || Ue->Num() < 3 || !W->TryGetArrayField(TEXT("size"), Size) || Size->Num() < 2)
				{
					continue;
				}
				FWindow Win;
				Win.Id = FName(*W->GetStringField(TEXT("id")));
				Win.Hash = FlatHash;
				Win.bShop = bShop;
				Win.bUpper = W->GetIntegerField(TEXT("storey")) > 0;
				// the pane: 1 cm in front of the glass, the size of the opening less its frame
				const FVector At = CityWindowsV3(*Ue) + N * 1.0;
				const FVector Scale((*Size)[0]->AsNumber() - 0.08, (*Size)[1]->AsNumber() - 0.08, 1.0);
				Win.Pane = FTransform(Rot, At, Scale);
				// each flat keeps one lamp colour, now and then a window shows the TV
				const uint32 WH = HashName(Win.Id.ToString());
				Win.WinHash = WH;
				Win.Tint = bShop ? 3 : (Frac(WH, 7) < 0.15f ? 2 : (Frac(FlatHash, 3) < 0.7f ? 0 : 1));
				Win.Size = FVector2f(float(Scale.X), float(Scale.Y));
				// what room it is (tools/city_night/window_view.py window_look keeps the same draws): a shop; a TV in
				// the dark; the lower window half the time the kitchen under its strip light (the cool lamps' mesh);
				// otherwise a room with curtains, an open room or blinds, its lamp from a 40 W bulb to a chandelier,
				// and one in ten only the hall light through the open door
				if (bShop)
				{
					Win.Kind = CWK_Shop;
					Win.Level = 0.85f + 0.3f * Frac(WH, 29);
				}
				else if (Win.Tint == 2)
				{
					Win.Kind = CWK_TV;
					Win.Level = 0.8f + 0.4f * Frac(WH, 29);
				}
				else if (!Win.bUpper && Frac(WH, 21) < 0.5f)
				{
					Win.Kind = CWK_Kitchen;
					Win.Tint = 1;
					Win.Level = 0.85f + 0.3f * Frac(WH, 29);
				}
				else
				{
					const float RoomDraw = Frac(WH, 23);
					Win.Kind = RoomDraw < 0.5f ? CWK_Curtains : (RoomDraw < 0.8f ? CWK_Open : CWK_Blinds);
					Win.Level = Frac(WH, 31) < 0.1f ? 0.3f : 0.55f + 0.7f * Frac(WH, 29);
				}
				const int32 Index = Windows.Add(Win);
				ById.Add(Win.Id, Index);
				ByFlat.FindOrAdd(FName(*O->GetStringField(TEXT("id")))).Add(Index);
			}
		}
	};
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Doc->TryGetArrayField(TEXT("wall_dwellings"), Arr))
	{
		AddWindows(*Arr, false);
	}
	if (Doc->TryGetArrayField(TEXT("promenade_units"), Arr))
	{
		AddWindows(*Arr, true);
	}
	// the street lamps along the lanes at the foot of the walls: a glowing lens under each head, lit whenever it is dark
	if (Doc->TryGetArrayField(TEXT("lamps"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& LV : *Arr)
		{
			const TSharedPtr<FJsonObject> L = LV->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Head = nullptr;
			if (!L || !L->TryGetArrayField(TEXT("head_ue"), Head) || Head->Num() < 3)
			{
				continue;
			}
			const double Yaw = L->GetNumberField(TEXT("yaw"));
			const FVector Along(-FMath::Sin(FMath::DegreesToRadians(Yaw)), FMath::Cos(FMath::DegreesToRadians(Yaw)), 0.0);
			FWindow Lamp;
			Lamp.Id = FName(*L->GetStringField(TEXT("id")));
			Lamp.Hash = HashName(Lamp.Id.ToString());
			Lamp.bLamp = true;
			Lamp.Tint = 4;
			Lamp.Pane = FTransform(FRotationMatrix::MakeFromZX(FVector(0.0, 0.0, -1.0), Along).Rotator(),
				CityWindowsV3(*Head) - FVector(0.0, 0.0, 9.0), FVector(0.4, 0.55, 1.0));
			Lamp.Kind = CWK_Lens;
			Lamp.Size = FVector2f(0.4f, 0.55f);
			// its pool: on the lane under the head (4 cm up, over the asphalt's grain), long along the lane
			const TArray<TSharedPtr<FJsonValue>>* Foot = nullptr;
			const double GroundZ = L->TryGetArrayField(TEXT("foot_ue"), Foot) && Foot->Num() >= 3 ? (*Foot)[2]->AsNumber() : CityWindowsV3(*Head).Z - 540.0;
			const FVector Under(CityWindowsV3(*Head).X, CityWindowsV3(*Head).Y, GroundZ + 4.0);
			Lamp.Pool = FTransform(Along.Rotation(), Under, FVector(2.f * CityWindowsPoolRadiusM, 1.6f * CityWindowsPoolRadiusM, 1.0));
			ById.Add(Lamp.Id, Windows.Add(Lamp));
		}
	}

	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	// the rooms' own glow (make_city_materials.window_glow); without it the transport's flat glow, as before
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/City/Materials/M_City_WindowGlow.M_City_WindowGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	bGlowMaterial = Base != nullptr;
	if (!Base)
	{
		Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Base)
	{
		Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	for (int32 T = 0; T < NumTints; T++)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("Panes%d"), T), RF_Transient | RF_DuplicateTransient);
		C->SetStaticMesh(Plane);
		if (bGlowMaterial)
		{
			C->SetNumCustomDataFloats(CityWindowsCustomFloats);
		}
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), CityWindowsTints[T].Color);
		M->SetScalarParameterValue(TEXT("Intensity"), CityWindowsTints[T].Intensity);
		C->SetMaterial(0, M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetAffectDistanceFieldLighting(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bVisibleInRayTracing = false;
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		Panes.Add(C);
		Mids.Add(M);
	}
	// the lamps' pools: one more instanced mesh, additive, lit only with its lamp
	if (UMaterialInterface* PoolMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/City/Materials/M_City_LampPool.M_City_LampPool"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, TEXT("LampPools"), RF_Transient | RF_DuplicateTransient);
		C->SetStaticMesh(Plane);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(PoolMat, this);
		M->SetVectorParameterValue(TEXT("Color"), CityWindowsTints[4].Color);
		M->SetScalarParameterValue(TEXT("Intensity"), CityWindowsPoolIntensity);
		C->SetMaterial(0, M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetAffectDistanceFieldLighting(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bVisibleInRayTracing = false;
		C->SetMobility(EComponentMobility::Movable);
		C->SetCullDistances(0, (int32)CityWindowsPoolCullCm);   // a pool 400 m off is a few pixels: not drawn
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		bPoolsShown = CVarCityWindowsPools.GetValueOnGameThread() != 0;
		C->SetVisibility(bPoolsShown);
		Pools = C;
	}
	bDirty = true;
	Refresh(true);
	UE_LOG(LogTemp, Log, TEXT("CITY windows: %d windows from %s"), Windows.Num(), *Path);
	return Windows.Num() > 0;
}

bool ALyudCityWindows::ScheduleLit(const FWindow& W, const FDateTime& Now, float SunAltitude, bool& bOutShut) const
{
	bOutShut = false;
	const float H = Now.GetHour() + Now.GetMinute() / 60.f;
	const bool bDark = SunAltitude < 2.f;
	const uint32 Day = uint32(Now.GetDayOfYear());
	if (W.bLamp)
	{
		return SunAltitude < 4.f;
	}
	if (W.bShop)
	{
		const float Close = 21.f + Frac(W.Hash, 11) * 1.5f;
		if (!bDark)
		{
			return false;
		}
		if (H >= 9.f && H < Close)
		{
			return true;
		}
		// after hours six shops in ten leave the window display lit (a spot or two on the goods, the tubes off) until
		// between 23:00 and 01:30, a quarter of those all night; none from 06:00 until opening
		const float HH = H < 12.f ? H + 24.f : H;
		const float Off = Frac(W.Hash, 12) < 0.25f ? 30.f : 23.f + Frac(W.Hash, 14) * 2.5f;
		bOutShut = Frac(W.Hash, 13) < 0.6f && HH >= Close && HH < Off;
		return bOutShut;
	}
	if (!bDark)
	{
		return false;
	}
	// a flat: some are empty this evening (away, out late), the rest light up at dusk and go to bed between 21:30 and 01:30.
	// The evening's draws are the evening's day's: after midnight (till noon) still yesterday's, or at 00:00 every flat
	// drew a new bedtime (those gone to bed lit up again, those still up went dark at once)
	const uint32 Evening = uint32((Now - FTimespan(12, 0, 0)).GetDayOfYear());
	if (Frac(W.Hash, 100 + Evening) < 0.12f)
	{
		return false;
	}
	const float Bed = 21.5f + Frac(W.Hash, 200 + Evening) * 4.f;      // 21:30 .. 01:30
	// 16:30 .. 19:30 (only matters once it is dark); a third are in already (the old, the children back from school,
	// the ones on the early shift), so a winter's dusk at four has its windows lit
	const float Home = Frac(W.Hash, 350 + Day) < 0.33f ? 14.5f : 16.5f + Frac(W.Hash, 300 + Day) * 3.f;
	const float Rise = 5.75f + Frac(W.Hash, 400 + Day) * 2.f;         // 05:45 .. 07:45
	bool bAwake;
	if (H >= 12.f)
	{
		bAwake = H >= Home && (Bed >= 24.f || H < Bed);
	}
	else
	{
		bAwake = (Bed > 24.f && H < Bed - 24.f) || (H >= Rise && H < 9.f);
	}
	if (!bAwake)
	{
		return false;
	}
	// not every room at once: the lower (kitchen) window most evenings, the upper rooms now and then. Each window
	// draws again once an hour at a minute of its own (not all of them on the hour: a street of windows blinking at
	// 21:00 sharp), so over an evening a light goes on or off somewhere every minute or two
	const float P = W.bUpper ? 0.55f : 0.85f;
	return Frac(W.WinHash, Day * 7 + uint32(H + Frac(W.WinHash, 17))) < P;
}

void ALyudCityWindows::Refresh(bool bForceRebuild)
{
	const UWorld* World = GetWorld();
	// the sky's shown time (the calendar plus lyud.SkyHourOffset), so the windows and the sun agree
	FDateTime Now = UGameCalendar::NowIn(World);
	// no sky in the level: a rough day from the calendar's hour (not night all day long)
	float SunAlt = (Now.GetHour() >= 7 && Now.GetHour() < 20) ? 10.f : -10.f;
	TActorIterator<ALyudSky> It(GetWorld());
	if (It)
	{
		Now = It->ShownTime();
		SunAlt = It->SunAltitude();
	}
	const bool bAll = CVarCityWindowsAll.GetValueOnGameThread() != 0;
	// the twilight's glow (the sun 4 degrees up to 12 down, most round -3..-7): set on the few tints' materials only
	// when it has moved by 2%
	{
		auto Ramp = [](float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); };
		const float Want = 1.f + 0.7f * Ramp(4.f, -1.f, SunAlt) * Ramp(-12.f, -6.f, SunAlt);
		if (FMath::Abs(Want - GlowBoost) > 0.02f || (Want == 1.f && GlowBoost != 1.f))
		{
			GlowBoost = Want;
			static const FName IntensityName(TEXT("Intensity"));
			for (int32 Ti = 0; Ti < Mids.Num() && Ti < NumTints; Ti++)
			{
				if (Mids[Ti])
				{
					Mids[Ti]->SetScalarParameterValue(IntensityName, CityWindowsTints[Ti].Intensity * GlowBoost);
				}
			}
		}
	}
	// the shop windows near the viewer: the pane steps aside so the lit room behind the glass is what he sees
	// (checked here, every CheckSeconds, never per frame; 6 m of slack so a window on the edge does not flicker)
	const float RoomCm = CVarCityWindowsRoom.GetValueOnGameThread() * 100.f;
	FVector Eye = FVector::ZeroVector;
	bool bEye = false;
	if (const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		if (PC->PlayerCameraManager)
		{
			Eye = PC->PlayerCameraManager->GetCameraLocation();
			bEye = RoomCm > 0.f;
		}
	}
	for (FWindow& W : Windows)
	{
		if (W.bShop)
		{
			const double D2 = bEye ? FVector::DistSquared(Eye, W.Pane.GetLocation()) : TNumericLimits<double>::Max();
			const double Limit = W.bNear ? RoomCm + 600.0 : RoomCm;
			const bool bNear = bEye && D2 < Limit * Limit;
			if (bNear != W.bNear)
			{
				W.bNear = bNear;
				W.bChanged = true;
				bDirty = true;
			}
		}
		// a window the town's life has set stays as it set it; every other window (and every lamp) keeps the schedule
		bool bShut = false;
		const bool bLit = bAll || (W.External >= 0 ? W.External == 1 : ScheduleLit(W, Now, SunAlt, bShut));
		bShut = bShut && !bAll && W.External < 0;
		if (bLit != W.bLit || bShut != W.bShut)
		{
			W.bLit = bLit;
			W.bShut = bShut;
			W.bChanged = true;
			bDirty = true;
		}
	}
	if (bForceRebuild)
	{
		RebuildInstances();
	}
	else if (bDirty)
	{
		ApplyChanges();
	}
	// the pools follow the effects level, and the whole component goes when none of them can be seen: no lane lamp lit
	// (by day), or the eye farther from all of them than their cull distance (the club, the North, out at sea). Hidden
	// instances and culled ones still keep a translucent primitive in the view; this keeps it out of the translucency
	// pass altogether. Read every CheckSeconds, a visibility set only on a change.
	if (Pools)
	{
		bool bAnyPoolLit = false;
		for (const FWindow& W : Windows)
		{
			if (W.PoolInstance >= 0 && W.bLit)
			{
				bAnyPoolLit = true;
				break;
			}
		}
		const double PoolReachCm = CityWindowsPoolCullCm + 1000.0;
		const bool bPoolsInReach = Eye.IsZero() || Pools->Bounds.GetBox().ComputeSquaredDistanceToPoint(Eye) < PoolReachCm * PoolReachCm;
		const bool bPoolsWanted = CVarCityWindowsPools.GetValueOnGameThread() != 0 && bAnyPoolLit && bPoolsInReach;
		if (bPoolsWanted != bPoolsShown)
		{
			bPoolsShown = bPoolsWanted;
			Pools->SetVisibility(bPoolsShown);
		}
	}
}

void ALyudCityWindows::ApplyChanges()
{
	// every window owns one instance for good (in its tint's mesh); unlit = scaled to nothing. Only the windows that
	// changed are touched. No MarkRenderStateDirty after: the instance update reaches the renderer by itself, and a
	// dirty render state would re-create the whole mesh's proxy on every change.
	bDirty = false;
	for (FWindow& W : Windows)
	{
		if (!W.bChanged || !Panes.IsValidIndex(W.Tint) || W.Instance < 0)
		{
			W.bChanged = false;
			continue;
		}
		W.bChanged = false;
		Panes[W.Tint]->UpdateInstanceTransform(W.Instance, W.bLit && !W.bNear ? W.Pane : Hidden(W.Pane), true, false, true);
		if (bGlowMaterial && W.bShop)
		{
			// a shop's open / shut display: one float of its instance, only when it changes (twice an evening)
			Panes[W.Tint]->SetCustomDataValue(W.Instance, 2, PaneLevel(W), false);
		}
		if (Pools && W.PoolInstance >= 0)
		{
			Pools->UpdateInstanceTransform(W.PoolInstance, W.bLit ? W.Pool : Hidden(W.Pool), true, false, true);
		}
	}
}

FTransform ALyudCityWindows::Hidden(const FTransform& Pane)
{
	return FTransform(Pane.GetRotation(), Pane.GetLocation(), FVector(0.0001));
}

void ALyudCityWindows::RebuildInstances()
{
	// once, at the start: every window gets its instance (lit or hidden) in its tint's mesh
	bDirty = false;
	TArray<TArray<FTransform>> ByTint;
	ByTint.SetNum(Panes.Num());
	TArray<FTransform> PoolXf;
	for (FWindow& W : Windows)
	{
		W.bChanged = false;
		if (Panes.IsValidIndex(W.Tint))
		{
			W.Instance = ByTint[W.Tint].Add(W.bLit && !W.bNear ? W.Pane : Hidden(W.Pane));
		}
		W.PoolInstance = Pools && W.bLamp ? PoolXf.Add(W.bLit ? W.Pool : Hidden(W.Pool)) : -1;
	}
	for (int32 T = 0; T < Panes.Num(); T++)
	{
		Panes[T]->ClearInstances();
		if (ByTint[T].Num())
		{
			Panes[T]->AddInstances(ByTint[T], false, true);
		}
	}
	if (Pools)
	{
		Pools->ClearInstances();
		if (PoolXf.Num())
		{
			Pools->AddInstances(PoolXf, false, true);
		}
	}
	// each pane's room, once (M_City_WindowGlow reads it; afterwards only a shop's level changes, open or shut)
	if (bGlowMaterial)
	{
		float Cd[CityWindowsCustomFloats];
		for (const FWindow& W : Windows)
		{
			if (!Panes.IsValidIndex(W.Tint) || W.Instance < 0)
			{
				continue;
			}
			Cd[0] = float(W.Kind);
			Cd[1] = Frac(W.WinHash, 5);
			Cd[2] = PaneLevel(W);
			Cd[3] = W.Size.X;
			Cd[4] = W.Size.Y;
			Cd[5] = float(W.Pane.GetLocation().Z);
			Panes[W.Tint]->SetCustomData(W.Instance, MakeArrayView(Cd, CityWindowsCustomFloats), false);
		}
	}
}

void ALyudCityWindows::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Accum += DeltaSeconds;
	if (Accum >= CheckSeconds)
	{
		Accum = 0.f;
		Refresh();
	}
}

void ALyudCityWindows::SetWindowLit(FName WindowId, bool bLit)
{
	if (const int32* I = ById.Find(WindowId))
	{
		Windows[*I].External = bLit ? 1 : 0;
		if (Windows[*I].bLit != bLit)
		{
			bDirty = true;               // applied at the next check (batched)
		}
	}
}

bool ALyudCityWindows::IsWindowLit(FName WindowId) const
{
	const int32* I = ById.Find(WindowId);
	return I && Windows[*I].bLit;
}

void ALyudCityWindows::UseSchedule()
{
	for (FWindow& W : Windows)
	{
		W.External = -1;
	}
	Refresh();
}

bool ULyudCityWindowsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void ULyudCityWindowsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarCityWindows.GetValueOnGameThread() == 0 || !InWorld.GetMapName().Contains(TEXT("Lvl_Scene01")))
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	if (ALyudCityWindows* A = InWorld.SpawnActor<ALyudCityWindows>(SP))
	{
		A->Build();
		Actor = A;
	}
}

ULyudCityWindowsSubsystem* ULyudCityWindowsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudCityWindowsSubsystem>() : nullptr;
}

void ULyudCityWindowsSubsystem::SetWindowLit(FName WindowId, bool bLit)
{
	if (ALyudCityWindows* A = Actor.Get())
	{
		A->SetWindowLit(WindowId, bLit);
	}
}

bool ULyudCityWindowsSubsystem::IsWindowLit(FName WindowId) const
{
	const ALyudCityWindows* A = Actor.Get();
	return A && A->IsWindowLit(WindowId);
}

void ULyudCityWindowsSubsystem::SetFlatLit(FName FlatId, bool bLit)
{
	if (ALyudCityWindows* A = Actor.Get())
	{
		A->SetFlatLit(FlatId, bLit);
	}
}

void ULyudCityWindowsSubsystem::SetDriven(bool bInDriven)
{
	if (!bInDriven)
	{
		if (ALyudCityWindows* A = Actor.Get())
		{
			A->UseSchedule();
		}
	}
}

void ALyudCityWindows::SetFlatLit(FName FlatId, bool bLit)
{
	if (const TArray<int32>* Is = ByFlat.Find(FlatId))
	{
		for (int32 I : *Is)
		{
			Windows[I].External = bLit ? 1 : 0;
		}
	}
}

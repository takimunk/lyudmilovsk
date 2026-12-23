// lyud.Academ 0/1: shows or hides the Academgorodok (every actor tagged "Academ", placed by
// unreal/scripts/import_academgorodok.py) so the benchmark can compare with and without it in one
// process: -LyudBenchPasses=on=lyud.Academ+1|off=lyud.Academ+0

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformTime.h"
#include "Components/LightComponent.h"
#include "Sky/LyudSky.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "LyudText.h"

namespace
{
	const FName AcademTag(TEXT("Academ"));

	// Academ actors that were ticking when lyud.Academ 0 hid them
	TSet<TWeakObjectPtr<AActor>> TickingBeforeHide;

	void ApplyToActor(AActor* A, bool bOn)
	{
		if (A && A->ActorHasTag(AcademTag))
		{
			A->SetActorHiddenInGame(!bOn);
			A->SetActorEnableCollision(bOn);
			if (!bOn)
			{
				// remember who was ticking, so showing again does not wake actors that keep their tick off
				if (A->IsActorTickEnabled())
				{
					TickingBeforeHide.Add(TWeakObjectPtr<AActor>(A));
				}
				A->SetActorTickEnabled(false);
			}
			else if (TickingBeforeHide.Remove(TWeakObjectPtr<AActor>(A)) > 0)
			{
				A->SetActorTickEnabled(true);
			}
		}
	}

	void ApplyToWorld(UWorld* World, bool bOn)
	{
		if (!World || !World->IsGameWorld())
		{
			return;
		}
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			ApplyToActor(*It, bOn);
		}
		if (bOn)
		{
			// drop entries of actors gone or of other worlds no longer loaded
			for (auto It = TickingBeforeHide.CreateIterator(); It; ++It)
			{
				if (!It->IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}
	}

	bool IsOn();

	void ApplyAll()
	{
		if (!GEngine)
		{
			return;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			ApplyToWorld(Context.World(), IsOn());
		}
	}

	TAutoConsoleVariable<int32> CVarAcadem(TEXT("lyud.Academ"), 1,
		TEXT("The Academgorodok before the town: shown (1) or hidden with no collision (0)."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { ApplyAll(); }), ECVF_Default);

	bool IsOn()
	{
		return CVarAcadem.GetValueOnGameThread() != 0;
	}

	// The flats' and the landings' lamps (tag "AcademLamp", import_academgorodok.py): from dusk to dawn those
	// tagged "AcademLit" burn (about a quarter of the rooms and every landing); by day only the lamps near
	// the player (the room they walk in), so from outside the windows of empty rooms stay dark.
	const FName LampTag(TEXT("AcademLamp"));
	const FName LitTag(TEXT("AcademLit"));
	const float NearLampCm = 650.f;
	bool bAcademToggleNight = false;

	// The room lamps cast shadows as placed (no light through the partitions): at night up to ~25 of them burn within
	// their 40 m draw distance, each a point light's six virtual shadow map faces drawn and sampled. The graphics levels
	// (Shadows) keep them only near the player below High (Low 8 m, Medium 15 m: the room one stands in and its
	// neighbours); High and up 0, the level's look.
	TAutoConsoleVariable<float> CVarAcademLampShadowCm(TEXT("lyud.Academ.LampShadowCm"), 0.f,
		TEXT("Academgorodok room lamps: 0 = every lamp casts shadows as placed; N > 0 = only the lamps within N cm of the player (e.g. 1500), the farther ones light without shadows (graphics levels: Shadows)."),
		ECVF_Scalability);
	// the lamps the level made shadow-casting (so the switch above never gives a shadow to a lamp that had none)
	TSet<TWeakObjectPtr<ULightComponent>> ShadowLamps;

	// Signs: a material slot named AC_Sign_<name> on an Academ mesh shows the picture
	// /Game/Academgorodok/Localized/<lang>/T_Sign_<name> of the player's language (tools/make_academ_signs.py).
	FString SignLanguage;

	void ApplySignsTo(AActor* A)
	{
		if (!A || !A->ActorHasTag(AcademTag))
		{
			return;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(A);
		for (UStaticMeshComponent* C : Meshes)
		{
			const TArray<FName> Slots = C->GetMaterialSlotNames();
			for (const FName& Slot : Slots)
			{
				const FString S = Slot.ToString();
				if (!S.StartsWith(TEXT("AC_Sign_")))
				{
					continue;
				}
				UTexture2D* Tex = LyudText::LoadTexture(TEXT("Academgorodok"), TEXT("T_Sign_") + S.Mid(8));
				const int32 Index = C->GetMaterialIndex(Slot);
				UMaterialInterface* Base = C->GetMaterial(Index);
				if (!Tex || !Base)
				{
					continue;
				}
				UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Base);
				if (!MID)
				{
					MID = UMaterialInstanceDynamic::Create(Base, C);
					C->SetMaterial(Index, MID);
				}
				MID->SetTextureParameterValue(TEXT("Image"), Tex);
			}
		}
	}

	void ApplySigns(UWorld* World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			ApplySignsTo(*It);
		}
	}

	// the lamps and the sky of a world, found once rather than walking every actor twice a second
	struct FLamp
	{
		TWeakObjectPtr<AActor> Actor;
		TArray<TWeakObjectPtr<ULightComponent>> Lights;
		bool bLit = false;
	};

	// The opal globes (slot AC_LampGlobe on any Academ mesh: the square's park lamps, the yard porches, the portals'
	// lamps; plan.square_lamps): mesh only, no light. One MID per world shared by every such slot, its Emissive set from
	// dusk to dawn and only on a change, so they glow at night at no light's cost (round 13).
	const FName GlobeSlot(TEXT("AC_LampGlobe"));
	TAutoConsoleVariable<float> CVarAcademGlobeGlow(TEXT("lyud.Academ.GlobeGlow"), 9.f,
		TEXT("Academgorodok opal lamp globes (the square's park lamps, the yard porches): their glow at night (the material's Emissive; 0 = dark)."),
		ECVF_Default);

	struct FLampCache
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<ALyudSky> Sky;
		TArray<FLamp> Lamps;
		TWeakObjectPtr<UMaterialInstanceDynamic> GlobeMID;
		float GlobeGlowSet = -1.f;    // the Emissive last given to GlobeMID (-1: not yet)
		double BuiltAt = -1.0;
		bool bStale = false;          // a level came into a world since: its lamps may be new
	};

	TArray<FLampCache> LampCaches;

	FLampCache& LampCacheFor(UWorld* World)
	{
		LampCaches.RemoveAll([](const FLampCache& C) { return !C.World.IsValid(); });
		FLampCache* Cache = LampCaches.FindByPredicate([World](const FLampCache& C) { return C.World.Get() == World; });
		if (!Cache)
		{
			Cache = &LampCaches.AddDefaulted_GetRef();
			Cache->World = World;
		}
		// found again at most once a minute, and only when a level was streamed in since or no lamp was found yet (the
		// sky: every 5 s till it is there); otherwise the lamps are the level's own and stay, so there is no walk over
		// every actor of the world each minute
		const double Now = FPlatformTime::Seconds();
		if (Cache->BuiltAt < 0.0 || (!Cache->Sky.IsValid() && Now - Cache->BuiltAt > 5.0)
			|| ((Cache->bStale || Cache->Lamps.Num() == 0) && Now - Cache->BuiltAt > 60.0))
		{
			Cache->BuiltAt = Now;
			Cache->bStale = false;
			Cache->Lamps.Reset();
			Cache->Sky.Reset();
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!Cache->Sky.IsValid())
				{
					if (ALyudSky* Sky = Cast<ALyudSky>(*It))
					{
						Cache->Sky = Sky;
					}
				}
				if (It->ActorHasTag(AcademTag))
				{
					TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
					for (UStaticMeshComponent* C : Meshes)
					{
						const int32 Index = C->GetMaterialIndex(GlobeSlot);
						if (Index == INDEX_NONE)
						{
							continue;
						}
						UMaterialInterface* Base = C->GetMaterial(Index);
						if (!Base || Base == Cache->GlobeMID.Get())
						{
							continue;
						}
						if (!Cache->GlobeMID.IsValid())
						{
							Cache->GlobeMID = UMaterialInstanceDynamic::Create(Base, World);
						}
						C->SetMaterial(Index, Cache->GlobeMID.Get());
						Cache->GlobeGlowSet = -1.f;
					}
				}
				if (!It->ActorHasTag(LampTag))
				{
					continue;
				}
				FLamp& Lamp = Cache->Lamps.AddDefaulted_GetRef();
				Lamp.Actor = *It;
				Lamp.bLit = It->ActorHasTag(LitTag);
				TInlineComponentArray<ULightComponent*> Lights(*It);
				for (ULightComponent* L : Lights)
				{
					Lamp.Lights.Add(L);
					if (L->CastShadows)
					{
						ShadowLamps.Add(L);
					}
				}
			}
		}
		return *Cache;
	}

	bool LampTick(float)
	{
		if (!GEngine)
		{
			return true;
		}
		// hooked here, not at static initialisation: the engine's delegate must exist first
		static bool bLevelHook = false;
		if (!bLevelHook)
		{
			bLevelHook = true;
			FWorldDelegates::LevelAddedToWorld.AddLambda([](ULevel* Level, UWorld* World)
			{
				for (FLampCache& Stale : LampCaches)
				{
					Stale.bStale = true;
				}
				// a streamed-in level's Academ actors: hidden if lyud.Academ is 0, their signs in the current language
				// (the full passes above run only on a cvar change, a new map or a language change)
				if (Level && World && World->IsGameWorld())
				{
					const bool bSigns = !SignLanguage.IsEmpty();
					for (AActor* A : Level->Actors)
					{
						if (!IsOn())
						{
							ApplyToActor(A, false);
						}
						if (bSigns)
						{
							ApplySignsTo(A);
						}
					}
				}
			});
			// a value set before the level loads (-dpcvars) applies once the map is there
			FCoreUObjectDelegates::PostLoadMapWithWorld.AddLambda([](UWorld* World)
			{
				SignLanguage.Reset();                    // the new map's signs get their language on the next tick
				LampCaches.Reset();                      // and its lamps are found again
				ShadowLamps.Reset();
				if (!IsOn())
				{
					ApplyToWorld(World, false);
				}
			});
			// the first map may have loaded before this first tick: the same for it (hiding twice does no harm)
			if (!IsOn())
			{
				ApplyAll();
			}
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || !World->IsGameWorld())
			{
				continue;
			}
			if (SignLanguage != LyudText::Language())          // first tick on a map, or lyud.Language changed
			{
				SignLanguage = LyudText::Language();
				ApplySigns(World);
			}
			FLampCache& Cache = LampCacheFor(World);
			if (ALyudSky* Sky = Cache.Sky.Get())
			{
				const float Alt = Sky->SunAltitude();
				bAcademToggleNight = bAcademToggleNight ? Alt < 3.f : Alt < 0.5f;     // a little hysteresis round sunset
			}
			if (UMaterialInstanceDynamic* Globe = Cache.GlobeMID.Get())
			{
				const float Glow = IsOn() && bAcademToggleNight ? FMath::Max(0.f, CVarAcademGlobeGlow.GetValueOnGameThread()) : 0.f;
				if (Glow != Cache.GlobeGlowSet)
				{
					Cache.GlobeGlowSet = Glow;
					Globe->SetScalarParameterValue(TEXT("Emissive"), Glow);
				}
			}
			const APlayerController* PC = World->GetFirstPlayerController();
			const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			const FVector Eye = Pawn ? Pawn->GetActorLocation() : FVector(1e12);
			const double ShadowCm = CVarAcademLampShadowCm.GetValueOnGameThread();
			for (const FLamp& Lamp : Cache.Lamps)
			{
				const AActor* A = Lamp.Actor.Get();
				if (!A)
				{
					continue;
				}
				const double EyeDistSq = FVector::DistSquared(A->GetActorLocation(), Eye);
				const bool bWant = IsOn() && ((bAcademToggleNight && Lamp.bLit) || EyeDistSq < NearLampCm * NearLampCm);
				const bool bShadow = ShadowCm <= 0.0 || EyeDistSq < ShadowCm * ShadowCm;
				for (const TWeakObjectPtr<ULightComponent>& Weak : Lamp.Lights)
				{
					ULightComponent* L = Weak.Get();
					if (!L)
					{
						continue;
					}
					// set only on a change (it re-creates the light's proxy)
					if (bool(L->CastShadows) != bShadow && ShadowLamps.Contains(Weak))
					{
						L->SetCastShadows(bShadow);
					}
					if (L->IsVisible() != bWant)
					{
						L->SetVisibility(bWant);
					}
				}
			}
		}
		return true;
	}

	// Only the ticker here (the core ticker is made on first use, so it is there whatever the order of the static
	// initialisers); the engine's delegates are hooked on its first tick (LampTick).
	struct FAcademOnLoad
	{
		FAcademOnLoad()
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&LampTick), 0.5f);
		}
	} AcademOnLoad;
}

#include "UI/LyudGraphics.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "CoreGlobals.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Optional.h"
#include "Misc/Parse.h"
#include "RHIGlobals.h"
#include "RHIStats.h"
#include "Scalability.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

static TAutoConsoleVariable<int32> CVarGfxMenuFps(
	TEXT("lyud.Gfx.MenuFps"), 30,
	TEXT("Frame-rate cap while the game menu is open over the paused world, with power saving on (0: none)."));

static TAutoConsoleVariable<int32> CVarGfxBackgroundFps(
	TEXT("lyud.Gfx.BackgroundFps"), 10,
	TEXT("Frame-rate cap while the game's window is in the background or minimized, with power saving on (0: none)."));

static TAutoConsoleVariable<int32> CVarGfxGovernor(
	TEXT("lyud.Gfx.Governor"), -1,
	TEXT("Menu and background frame-rate caps: 1 on, 0 off, -1 only in interactive runs (off with -RenderOffscreen, -unattended, -LyudBench)."));

static TAutoConsoleVariable<float> CVarGfxAutoRefHeight(
	TEXT("lyud.Gfx.AutoResolution.RefHeight"), 1080.f,
	TEXT("Auto render resolution: windows taller than this many pixels render at the level's share x sqrt(RefHeight / height)."));

static TAutoConsoleVariable<int32> CVarGfxAutoTSRHistory(
	TEXT("lyud.Gfx.AutoTSRHistory"), 1,
	TEXT("1: in windows taller than lyud.Gfx.AutoResolution.RefHeight TSR's history (r.TSR.History.ScreenPercentage, 200% at Epic and Cinematic) is the level's x sqrt(RefHeight / height), at least 100%, so a Retina window does not keep four times its own pixels. 0: the level's own."));

static TAutoConsoleVariable<int32> CVarGfxRefreshInstances(
	TEXT("lyud.Gfx.RefreshInstances"), 1,
	TEXT("1: when r.ViewDistanceScale changes (the View distance level) the world's instanced meshes go to the renderer again, since the engine bakes the scale into their draw and wind distances only then."));

static TAutoConsoleVariable<int32> CVarGfxRefreshPerFrame(
	TEXT("lyud.Gfx.RefreshInstances.PerFrame"), 20000,
	TEXT("Instances resent a frame after a view distance change (at least one component a frame), so the change spreads over frames instead of stalling one."));

static TAutoConsoleVariable<int32> CVarGfxHoldFps(
	TEXT("lyud.Gfx.HoldFps"), -1,
	TEXT("Auto render resolution gives way to hold the frame rate (while the GPU takes longer than a frame of lyud.Gfx.HoldFps.Target it steps down to 70% of the level's share, and back up when there is room): 1 on, 0 off, -1 the Graphics page's setting (by default on at the Low and Medium levels only)."));

static TAutoConsoleVariable<float> CVarGfxHoldFpsTarget(
	TEXT("lyud.Gfx.HoldFps.Target"), 30.f,
	TEXT("The frame rate lyud.Gfx.HoldFps holds (the frame limit when that is lower)."));

// a named namespace: unity builds put neighbouring files (LyudSettings.cpp has its own Section, bApplied, ...) in one unit
namespace LyudGraphics::Local
{
	const TCHAR* Section = TEXT("Lyudmilovsk.Graphics");

	const TCHAR* GroupNames[NumGroups] = {
		TEXT("view_distance"), TEXT("shadow"), TEXT("gi"), TEXT("reflection"), TEXT("foliage"),
		TEXT("effects"), TEXT("post_process"), TEXT("texture"), TEXT("shading"), TEXT("anti_aliasing") };

	/** Auto render resolution at a 1080p window per level (Low .. Cinematic), percent. */
	const float AutoBase[NumLevels] = { 50.f, 58.f, 67.f, 75.f, 100.f };

	struct FState
	{
		bool bLoaded = false;
		/**
		 * The player's levels are stored (Levels and Auto in the ini). Else a new install, or only the editor's Play so far:
		 * Levels are the engine's as they run (the editor's in Play) until Auto picks or the player does.
		 */
		bool bStored = false;
		bool bAuto = true;
		int32 Levels[NumGroups];
		/** The engine's levels when the game first looked (on phones and tablets the device profile's, unless stored ones came back over them). */
		int32 StartLevels[NumGroups];
		int32 Resolution = 0;
		int32 FrameLimit = 60;
		bool bVSync = false;
		bool bPowerSaving = true;
		/** Hold the frame rate by the render resolution: 1 on, 0 off, -1 not chosen (on at the Low and Medium levels). */
		int32 HoldMode = -1;
	};

	/** The editor's own state before a Play applied the player's, put back when Play stops. */
	struct FEditorSnapshot
	{
		/** Taken when Play starts (an FQualityLevels reads the scalability variables as it is built: nothing for static init). */
		TOptional<Scalability::FQualityLevels> Levels;
		int32 VSync = 0;
	};

	FState GState;
	FEditorSnapshot GSnapshot;
	bool bApplied = false;
	bool bMenuOpen = false;
	bool bWorldIsPIE = false;
	float LastFpsCap = -1.f;
	float LastPercent = -1.f;
	/** What UpdateTSRHistory last set (-1: never, the scalability levels own the variable) and what it went by. */
	float LastHistory = -1.f;
	/** Holding the frame rate: Auto's resolution x HoldScale (1 at rest), the GPU's smoothed ms, seconds over and under the budget. */
	float HoldScale = 1.f;
	float HoldGpuMs = 0.f;
	float HoldOverS = 0.f;
	float HoldUnderS = 0.f;
	int32 LastHistoryLevel = -1;
	int32 LastHistoryHeight = -1;
	int32 LastHistoryAuto = -1;

	int32& LevelRef(Scalability::FQualityLevels& Q, EGroup G)
	{
		switch (G)
		{
		case EGroup::ViewDistance: return Q.ViewDistanceQuality;
		case EGroup::Shadow: return Q.ShadowQuality;
		case EGroup::GlobalIllumination: return Q.GlobalIlluminationQuality;
		case EGroup::Reflection: return Q.ReflectionQuality;
		case EGroup::Foliage: return Q.FoliageQuality;
		case EGroup::Effects: return Q.EffectsQuality;
		case EGroup::PostProcess: return Q.PostProcessQuality;
		case EGroup::Texture: return Q.TextureQuality;
		case EGroup::Shading: return Q.ShadingQuality;
		default: return Q.AntiAliasingQuality;
		}
	}

	/** The levels the engine runs now. */
	void EngineLevels(int32 (&Out)[NumGroups])
	{
		Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		for (int32 I = 0; I < NumGroups; ++I)
		{
			Out[I] = FMath::Clamp(LevelRef(Q, static_cast<EGroup>(I)), 0, NumLevels - 1);
		}
	}

	FState& State()
	{
		FState& S = GState;
		if (S.bLoaded)
		{
			return S;
		}
		S.bLoaded = true;
		// until something is stored: the levels the engine started with (the device profile's, GameUserSettings.ini's
		// [ScalabilityGroups], Epic by default)
		EngineLevels(S.StartLevels);
		FMemory::Memcpy(S.Levels, S.StartLevels, sizeof(S.Levels));
		if (!GConfig)
		{
			return S;
		}
		FString Levels;
		if (GConfig->GetString(Section, TEXT("Levels"), Levels, GGameUserSettingsIni) && !Levels.IsEmpty())
		{
			TArray<FString> Parts;
			Levels.ParseIntoArray(Parts, TEXT(","));
			for (int32 I = 0; I < NumGroups && I < Parts.Num(); ++I)
			{
				S.Levels[I] = FMath::Clamp(FCString::Atoi(*Parts[I]), 0, NumLevels - 1);
			}
			S.bStored = true;
		}
		GConfig->GetBool(Section, TEXT("Auto"), S.bAuto, GGameUserSettingsIni);
		GConfig->GetInt(Section, TEXT("Resolution"), S.Resolution, GGameUserSettingsIni);
		GConfig->GetInt(Section, TEXT("FrameLimit"), S.FrameLimit, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("VSync"), S.bVSync, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("PowerSaving"), S.bPowerSaving, GGameUserSettingsIni);
		GConfig->GetInt(Section, TEXT("HoldFps"), S.HoldMode, GGameUserSettingsIni);
		S.Resolution = S.Resolution <= 0 ? 0 : FMath::Clamp(S.Resolution, 30, 100);
		S.FrameLimit = FMath::Max(0, S.FrameLimit);
		return S;
	}

	bool Interactive();

	/**
	 * Writes the settings to the player's ini. The levels only once they are the player's (bStored: picked by Auto or by
	 * the player): a frame limit changed in the editor's first Play must not store the editor's levels as the player's.
	 */
	void Store()
	{
		const FState& S = State();
		// a run nobody watches (an offscreen test calling lyud.Gfx.Preset) changes its own state only, not the player's ini
		if (!GConfig || !Interactive())
		{
			return;
		}
		if (S.bStored)
		{
			TArray<FString> Parts;
			for (int32 I = 0; I < NumGroups; ++I)
			{
				Parts.Add(FString::FromInt(S.Levels[I]));
			}
			GConfig->SetString(Section, TEXT("Levels"), *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
			GConfig->SetBool(Section, TEXT("Auto"), S.bAuto, GGameUserSettingsIni);
		}
		GConfig->SetInt(Section, TEXT("Resolution"), S.Resolution, GGameUserSettingsIni);
		GConfig->SetInt(Section, TEXT("FrameLimit"), S.FrameLimit, GGameUserSettingsIni);
		GConfig->SetBool(Section, TEXT("VSync"), S.bVSync, GGameUserSettingsIni);
		GConfig->SetBool(Section, TEXT("PowerSaving"), S.bPowerSaving, GGameUserSettingsIni);
		// (only once the player chose: until then it follows the level)
		if (S.HoldMode >= 0)
		{
			GConfig->SetInt(Section, TEXT("HoldFps"), S.HoldMode, GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	IConsoleVariable* Find(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}

	/** Whether a set with priority By would take (a value set from the console or the command line wins over the settings). */
	bool CanSet(const IConsoleVariable* V, EConsoleVariableFlags By)
	{
		return V && (static_cast<uint32>(V->GetFlags()) & ECVF_SetByMask) <= static_cast<uint32>(By);
	}

	void SetFloat(const TCHAR* Name, float Value, EConsoleVariableFlags By)
	{
		IConsoleVariable* V = Find(Name);
		if (CanSet(V, By) && !FMath::IsNearlyEqual(V->GetFloat(), Value, 0.001f))
		{
			V->Set(Value, By);
		}
	}

	/**
	 * Takes back what this file set with SetByCode: the variable falls back to the highest priority still set (the
	 * scalability's latest value, an ini's, the constructor's), as if the game had never set it. The engine records every
	 * Set, also the ones a higher priority turned away (ConsoleManager.cpp, TrackHistory), in every build.
	 */
	void UnsetCode(const TCHAR* Name)
	{
		if (IConsoleVariable* V = Find(Name))
		{
			V->Unset(ECVF_SetByCode);
		}
	}

	/** A run someone watches: not offscreen, not unattended, not a benchmark or a fixed-step recording, not a commandlet. */
	bool Interactive()
	{
		// what the command line decides, once; an automation test or a fixed-step recording (Movie Render Queue) can start later
		static const bool bByCommandLine = [] {
			const TCHAR* Cmd = FCommandLine::Get();
			return FApp::CanEverRender() && !FApp::IsUnattended() && !IsRunningCommandlet()
				&& !FParse::Param(Cmd, TEXT("RenderOffscreen")) && !FParse::Param(Cmd, TEXT("LyudBench"));
		}();
		return bByCommandLine && !GIsAutomationTesting && !FApp::UseFixedTimeStep();
	}

	/**
	 * The render resolution and TSR's history follow the settings in the player's runs and in the benchmark (it measures
	 * what a player gets); offscreen tests and recordings keep the project's (r.ScreenPercentage=75) and their own.
	 */
	bool ManagesResolution()
	{
		static const bool bBench = FParse::Param(FCommandLine::Get(), TEXT("LyudBench"));
		return Interactive() || bBench;
	}

	float ViewDistanceScale()
	{
		static IConsoleVariable* const V = Find(TEXT("r.ViewDistanceScale"));
		return V ? V->GetFloat() : 1.f;
	}

	bool GovernorOn()
	{
		const int32 Mode = CVarGfxGovernor.GetValueOnGameThread();
		return Mode > 0 || (Mode < 0 && Interactive());
	}

	UGameUserSettings* GameSettings()
	{
		// the editor's Play keeps the editor's own (its scalability is saved to EditorSettings.ini), and offscreen and
		// unattended runs leave GameUserSettings.ini alone: only the game's own window uses these
		return !GIsEditor && GEngine && Interactive() ? GEngine->GetGameUserSettings() : nullptr;
	}

	UGameViewportClient* GameViewport()
	{
		return GEngine ? GEngine->GameViewport : nullptr;
	}

	FIntPoint ViewSize()
	{
		UGameViewportClient* GV = GameViewport();
		return GV && GV->Viewport ? GV->Viewport->GetSizeXY() : FIntPoint(1920, 1080);
	}

	bool AppInBackground()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		if (!FSlateApplication::Get().IsActive())
		{
			return true;
		}
		UGameViewportClient* GV = GameViewport();
		TSharedPtr<SWindow> Window = GV ? GV->GetWindow() : nullptr;
		return Window.IsValid() && Window->IsWindowMinimized();
	}

	float AutoPercent(int32 Level, int32 Height)
	{
		const int32 L = FMath::Clamp(Level, 0, NumLevels - 1);
		if (L == NumLevels - 1)
		{
			return 100.f;
		}
		const float Ref = FMath::Max(240.f, CVarGfxAutoRefHeight.GetValueOnGameThread());
		const float Scale = Height > Ref ? FMath::Sqrt(Ref / static_cast<float>(Height)) : 1.f;
		return FMath::Clamp(FMath::RoundToFloat(AutoBase[L] * Scale), L == 0 ? 40.f : 50.f, 100.f);
	}

	/** The render resolution the player picked, percent, 0 Auto. The benchmark measures Auto whatever the player's ini says. */
	int32 ManualPercent()
	{
		return Interactive() ? State().Resolution : 0;
	}

	/** The render resolution the settings want for the window now. */
	float WantedPercent()
	{
		if (const int32 Manual = ManualPercent(); Manual > 0)
		{
			return static_cast<float>(Manual);
		}
		// Auto follows the anti-aliasing (TSR) level as it is now, so `scalability N` and the benchmark move it too
		static IConsoleVariable* const AA = Find(TEXT("sg.AntiAliasingQuality"));
		const float Auto = AutoPercent(AA ? AA->GetInt() : 3, ViewSize().Y);
		// less while the frame rate is being held (UpdateHold), never under a third of the window
		return HoldScale < 1.f ? FMath::Max(33.f, FMath::RoundToFloat(Auto * HoldScale)) : Auto;
	}

	void ResetHold()
	{
		HoldScale = 1.f;
		HoldGpuMs = 0.f;
		HoldOverS = 0.f;
		HoldUnderS = 0.f;
	}

	/**
	 * Holds the frame rate with the render resolution (docs/graphics.md, "Holding the frame rate"): while the GPU alone
	 * takes longer than a frame of the target for 4 s on end, Auto's resolution steps down by 15% (to 70% of the level's
	 * share at the lowest); once the GPU has taken under 60% of the frame for 15 s it steps back up (a step up costs up to
	 * 38% more pixels, so it still fits: no going back and forth). Only frames of play count: not the first half minute of a
	 * world (the forests bake, the town loads), not the menu, a pause or the background, and never with a fixed resolution,
	 * in the benchmark or in a run nobody watches.
	 */
	void UpdateHold(const UWorld* World)
	{
#if PLATFORM_IOS || PLATFORM_ANDROID
		// phones and tablets: the resolution is the device profile's
		return;
#else
		const int32 Mode = CVarGfxHoldFps.GetValueOnGameThread();
		const bool bOn = Mode < 0 ? HoldFps() : Mode != 0;
		if (!bOn || !bApplied || !Interactive() || ManualPercent() > 0)
		{
			ResetHold();
			return;
		}
		const float Dt = FMath::Min(0.25f, static_cast<float>(FApp::GetDeltaTime()));
		const float GpuMs = static_cast<float>(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		if (!World || World->IsPaused() || bMenuOpen || World->GetRealTimeSeconds() < 30.0 || Dt <= 0.f || GpuMs <= 0.f || AppInBackground())
		{
			HoldOverS = 0.f;
			HoldUnderS = 0.f;
			return;
		}
		float Fps = FMath::Max(10.f, CVarGfxHoldFpsTarget.GetValueOnGameThread());
		if (const int32 Limit = State().FrameLimit; Limit > 0)
		{
			Fps = FMath::Min(Fps, static_cast<float>(Limit));
		}
		const float BudgetMs = 1000.f / Fps;
		// smoothed over about a second
		HoldGpuMs = HoldGpuMs <= 0.f ? GpuMs : FMath::Lerp(HoldGpuMs, GpuMs, FMath::Min(1.f, Dt));
		const float MinScale = 0.7f;
		const float Step = 0.85f;
		if (HoldGpuMs > BudgetMs)
		{
			HoldUnderS = 0.f;
			HoldOverS += Dt;
			if (HoldOverS >= 4.f && HoldScale > MinScale)
			{
				HoldScale = FMath::Max(MinScale, HoldScale * Step);
				HoldOverS = 0.f;
				UE_LOG(LogTemp, Log, TEXT("Graphics: holding %.0f fps, the GPU took %.1f ms: Auto resolution x%.2f"), Fps, HoldGpuMs, HoldScale);
			}
		}
		else if (HoldScale < 1.f && HoldGpuMs < BudgetMs * 0.6f)
		{
			HoldOverS = 0.f;
			HoldUnderS += Dt;
			if (HoldUnderS >= 15.f)
			{
				HoldScale = FMath::Min(1.f, HoldScale / Step);
				HoldUnderS = 0.f;
				UE_LOG(LogTemp, Log, TEXT("Graphics: holding %.0f fps, the GPU takes %.1f ms: Auto resolution back to x%.2f"), Fps, HoldGpuMs, HoldScale);
			}
		}
		else
		{
			HoldOverS = FMath::Max(0.f, HoldOverS - Dt);
			HoldUnderS = 0.f;
		}
#endif
	}

	void UpdateScreenPercentage(bool bForce)
	{
		// only while a game world runs with the settings applied (not in the editor between Plays), in a player's or the
		// benchmark's run
		if (!bApplied || !ManagesResolution())
		{
			return;
		}
		// every frame: looked up once (FindConsoleVariable builds a string)
		static IConsoleVariable* const Sp = Find(TEXT("r.ScreenPercentage"));
#if PLATFORM_IOS || PLATFORM_ANDROID
		// phones and tablets: Auto is the device profile's resolution (r.MobileContentScaleFactor, its r.ScreenPercentage)
		if (ManualPercent() <= 0)
		{
			if (LastPercent >= 0.f)
			{
				UnsetCode(TEXT("r.ScreenPercentage"));
				LastPercent = -1.f;
			}
			return;
		}
#endif
		const float Want = WantedPercent();
		// set again when the variable lost the value too (given back to a lower priority); a value the console or the
		// command line set stays theirs
		const bool bCanSet = CanSet(Sp, ECVF_SetByCode);
		if (!bForce && FMath::IsNearlyEqual(Want, LastPercent) && (!bCanSet || FMath::IsNearlyEqual(Sp->GetFloat(), Want, 0.001f)))
		{
			return;
		}
		LastPercent = Want;
		if (bCanSet && !FMath::IsNearlyEqual(Sp->GetFloat(), Want, 0.001f))
		{
			Sp->Set(Want, ECVF_SetByCode);
		}
	}

	/** r.TSR.History.ScreenPercentage of an anti-aliasing level (Config/DefaultScalability.ini over the engine's), 0 when it sets none. */
	float LevelTSRHistory(int32 Level)
	{
		const int32 L = FMath::Clamp(Level, 0, NumLevels - 1);
		// the top level's section is <Group>@Cine (Scalability.cpp, GetScalabilitySectionString)
		const FString Name = L == NumLevels - 1 ? FString(TEXT("AntiAliasingQuality@Cine")) : FString::Printf(TEXT("AntiAliasingQuality@%d"), L);
		FString Value;
		return GConfig && GConfig->GetString(*Name, TEXT("r.TSR.History.ScreenPercentage"), Value, GScalabilityIni) ? FCString::Atof(*Value) : 0.f;
	}

	/**
	 * TSR keeps its history at the output's size x r.TSR.History.ScreenPercentage: Epic's 200% is 4x the window's pixels, on
	 * a fullscreen Retina Mac (3024x1964) a 6048x3928 history. Bigger windows get less of it, as they get less render resolution.
	 * Only when the window or the level changes (the ini lookup builds strings).
	 */
	void UpdateTSRHistory(bool bForce)
	{
		if (!bApplied || !ManagesResolution())
		{
			return;
		}
		static IConsoleVariable* const AA = Find(TEXT("sg.AntiAliasingQuality"));
		const int32 Level = AA ? AA->GetInt() : 3;
		const int32 Height = ViewSize().Y;
		const int32 Auto = CVarGfxAutoTSRHistory.GetValueOnGameThread();
		if (!bForce && Level == LastHistoryLevel && Height == LastHistoryHeight && Auto == LastHistoryAuto)
		{
			return;
		}
		LastHistoryLevel = Level;
		LastHistoryHeight = Height;
		LastHistoryAuto = Auto;
		const float Base = LevelTSRHistory(Level);
		if (Base <= 0.f)
		{
			// a level that sets no history size of its own: what the game set for the last one goes back
			if (LastHistory >= 0.f)
			{
				UnsetCode(TEXT("r.TSR.History.ScreenPercentage"));
				LastHistory = -1.f;
			}
			return;
		}
		const float Ref = FMath::Max(240.f, CVarGfxAutoRefHeight.GetValueOnGameThread());
		float Want = Base;
		if (Auto != 0 && Base > 100.f && Height > Ref)
		{
			Want = FMath::Max(100.f, FMath::RoundToFloat(Base * FMath::Sqrt(Ref / static_cast<float>(Height))));
		}
		// the level's own value is the scalability's: the game sets the variable only while it wants less, then gives it back
		if (Want != Base)
		{
			SetFloat(TEXT("r.TSR.History.ScreenPercentage"), Want, ECVF_SetByCode);
			LastHistory = Want;
		}
		else if (LastHistory >= 0.f)
		{
			UnsetCode(TEXT("r.TSR.History.ScreenPercentage"));
			LastHistory = -1.f;
		}
	}

	void UpdateFrameCap(bool bForce)
	{
		// the limit is the player's: offscreen, unattended and benchmark runs draw as fast as they can and keep their own t.MaxFPS;
		// and nothing after Play stopped (the game menu closing after this subsystem went must not cap the editor)
		if (!bApplied || (!Interactive() && CVarGfxGovernor.GetValueOnGameThread() <= 0))
		{
			return;
		}
		const FState& S = State();
		float Want = static_cast<float>(S.FrameLimit);
		auto Cap = [&Want](int32 Fps) { if (Fps > 0) { Want = Want > 0.f ? FMath::Min(Want, static_cast<float>(Fps)) : static_cast<float>(Fps); } };
		if (S.bPowerSaving && GovernorOn())
		{
			if (AppInBackground())
			{
				Cap(CVarGfxBackgroundFps.GetValueOnGameThread());
			}
			else if (bMenuOpen)
			{
				Cap(CVarGfxMenuFps.GetValueOnGameThread());
			}
		}
		if (!bForce && Want == LastFpsCap)
		{
			return;
		}
		LastFpsCap = Want;
		// by code, over the limit the engine took from GameUserSettings.ini at startup (UEngine::SetMaxFPS, at the
		// scalability's priority); t.MaxFPS from the console or -ExecCmds (the benchmark's 0) stays
		SetFloat(TEXT("t.MaxFPS"), Want, ECVF_SetByCode);
	}

	void ApplyVSync()
	{
		if (!bApplied || !Interactive())
		{
			return;
		}
		const FState& S = State();
		if (IConsoleVariable* V = Find(TEXT("r.VSync")); CanSet(V, ECVF_SetByGameSetting) && V->GetInt() != (S.bVSync ? 1 : 0))
		{
			V->Set(S.bVSync ? 1 : 0, ECVF_SetByGameSetting);
		}
		if (UGameUserSettings* GS = GameSettings())
		{
			GS->SetVSyncEnabled(S.bVSync);
			GS->SetFrameRateLimit(static_cast<float>(S.FrameLimit));
			GS->SaveSettings();
		}
	}

	void ApplyLevels()
	{
		// between Plays in the editor the levels are only stored; the next Play applies them
		if (!bApplied)
		{
			return;
		}
		const FState& S = State();
		Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		for (int32 I = 0; I < NumGroups; ++I)
		{
			LevelRef(Q, static_cast<EGroup>(I)) = S.Levels[I];
		}
		// the resolution and TSR's history are the game's by code, above the scalability: given back while the levels apply
		// (else every level change logs "ignored as it is lower priority than the previous 'SetByCode'"), set again below
		if (ManagesResolution())
		{
			UnsetCode(TEXT("r.ScreenPercentage"));
		}
		if (LastHistory >= 0.f)
		{
			UnsetCode(TEXT("r.TSR.History.ScreenPercentage"));
			LastHistory = -1.f;
		}
		Scalability::SetQualityLevels(Q);
		// other levels, another cost: the held resolution starts from the level's own again
		ResetHold();
		if (UGameUserSettings* GS = GameSettings())
		{
			// the game's own settings object keeps the same levels, so nothing that applies it later puts the old ones back
			GS->SetViewDistanceQuality(S.Levels[static_cast<int32>(EGroup::ViewDistance)]);
			GS->SetShadowQuality(S.Levels[static_cast<int32>(EGroup::Shadow)]);
			GS->SetGlobalIlluminationQuality(S.Levels[static_cast<int32>(EGroup::GlobalIllumination)]);
			GS->SetReflectionQuality(S.Levels[static_cast<int32>(EGroup::Reflection)]);
			GS->SetFoliageQuality(S.Levels[static_cast<int32>(EGroup::Foliage)]);
			GS->SetVisualEffectQuality(S.Levels[static_cast<int32>(EGroup::Effects)]);
			GS->SetPostProcessingQuality(S.Levels[static_cast<int32>(EGroup::PostProcess)]);
			GS->SetTextureQuality(S.Levels[static_cast<int32>(EGroup::Texture)]);
			GS->SetShadingQuality(S.Levels[static_cast<int32>(EGroup::Shading)]);
			GS->SetAntiAliasingQuality(S.Levels[static_cast<int32>(EGroup::AntiAliasing)]);
			GS->SaveSettings();
		}
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
	}

	void SetAllLevels(int32 Level)
	{
		FState& S = State();
		for (int32 I = 0; I < NumGroups; ++I)
		{
			S.Levels[I] = FMath::Clamp(Level, 0, NumLevels - 1);
		}
	}

	void TakeEditorSnapshot()
	{
		GSnapshot.Levels.Emplace(Scalability::GetQualityLevels());
		const IConsoleVariable* VSync = Find(TEXT("r.VSync"));
		GSnapshot.VSync = VSync ? VSync->GetInt() : 0;
		// t.MaxFPS, r.ScreenPercentage and TSR's history the game sets by code and gives back when Play stops (UnsetCode).
		// No need to turn r.Editor.Viewport.OverridePIEScreenPercentage off: a positive r.ScreenPercentage wins over the editor
		// viewports' settings in Play too (LegacyScreenPercentageDriver.cpp, PullRunTimeRenderingSettings).
	}

	void RestoreEditorSnapshot()
	{
		if (!GSnapshot.Levels.IsSet())
		{
			return;
		}
		const Scalability::FQualityLevels Levels = GSnapshot.Levels.GetValue();
		GSnapshot.Levels.Reset();
		// the game's own values first: the editor's ini and scalability values come back with their own priorities, so the
		// editor's later level changes move them again (a value restored by code would stay above the scalability)
		UnsetCode(TEXT("t.MaxFPS"));
		UnsetCode(TEXT("r.ScreenPercentage"));
		UnsetCode(TEXT("r.TSR.History.ScreenPercentage"));
		LastHistory = -1.f;
		Scalability::SetQualityLevels(Levels);
		if (IConsoleVariable* V = Find(TEXT("r.VSync")); CanSet(V, ECVF_SetByGameSetting))
		{
			V->Set(GSnapshot.VSync, ECVF_SetByGameSetting);
		}
	}

	/**
	 * The level the device profile gives each group (its sg.* values: on phones Config/IOS and Config/Android over the
	 * engine's profiles; desktops' profiles set none), Fallback's where it sets none.
	 */
	void DeviceProfileLevels(int32 (&Out)[NumGroups], const int32 (&Fallback)[NumGroups])
	{
		static const TCHAR* const Vars[NumGroups] = {
			TEXT("sg.ViewDistanceQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"),
			TEXT("sg.FoliageQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"),
			TEXT("sg.ShadingQuality"), TEXT("sg.AntiAliasingQuality") };
		UDeviceProfile* const Profile = UDeviceProfileManager::Get().GetActiveProfile();
		for (int32 I = 0; I < NumGroups; ++I)
		{
			int32 Value = Fallback[I];
			if (int32 FromProfile = 0; Profile && Profile->GetConsolidatedCVarValue(Vars[I], FromProfile))
			{
				Value = FromProfile;
			}
			Out[I] = FMath::Clamp(Value, 0, NumLevels - 1);
		}
	}

	/**
	 * A game run nobody watches (offscreen, unattended, the benchmark) starts where the engine starts without a player: the
	 * device profile's levels, Epic where it sets none, and no frame limit. The engine applied GameUserSettings.ini's
	 * [ScalabilityGroups] and frame limit before any game code (FEngineLoop::PreInit, UGameEngine::Init), and every -game
	 * run saves its levels back there when it exits (UGameEngine::PreExit, UGameUserSettings::SaveSettings): after any run
	 * of the checkout at Medium, windowed or a test's `scalability 1`, the next offscreen test would render at Medium.
	 * (-ExecCmds run at the first tick, after this: a test's own levels still apply.)
	 */
	void StartUnwatched()
	{
		int32 Epic[NumGroups];
		for (int32& L : Epic)
		{
			L = 3;
		}
		int32 Want[NumGroups];
		DeviceProfileLevels(Want, Epic);
		int32 Now[NumGroups];
		EngineLevels(Now);
		if (FMemory::Memcmp(Want, Now, sizeof(Want)) != 0)
		{
			Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
			for (int32 I = 0; I < NumGroups; ++I)
			{
				LevelRef(Q, static_cast<EGroup>(I)) = Want[I];
			}
			Scalability::SetQualityLevels(Q);
			UE_LOG(LogTemp, Log, TEXT("Graphics: a run nobody watches starts at the default levels, not GameUserSettings.ini's"));
		}
		// the engine's frame limit from that file came at the scalability's priority (UEngine::SetMaxFPS keeps the last
		// priority, the scalability's over the constructor's); one from the console or the command line stays
		if (IConsoleVariable* Fps = Find(TEXT("t.MaxFPS")); Fps && Fps->GetFloat() > 0.f
			&& (static_cast<uint32>(Fps->GetFlags()) & ECVF_SetByMask) == static_cast<uint32>(ECVF_SetByScalability))
		{
			Fps->Set(0.f, ECVF_SetByScalability);
		}
	}

	/** "Apple M5 Max" -> 5 (0 when not an M chip). */
	int32 AppleGeneration(const FString& Gpu)
	{
		for (int32 I = 0; I + 1 < Gpu.Len(); ++I)
		{
			if (Gpu[I] == TEXT('M') && FChar::IsDigit(Gpu[I + 1]) && (I == 0 || Gpu[I - 1] == TEXT(' ')))
			{
				return FCString::Atoi(*Gpu.Mid(I + 1, 2));
			}
		}
		return 0;
	}

	/**
	 * The highest level a desktop that is not Apple silicon may get from Auto, whatever the engine's quick test measured
	 * (Measured): that test times a few passes and knows nothing of what this world needs to hold. Graphics built into
	 * the processor share the system's memory and bandwidth: Low (Medium when the test gave High or better and there are
	 * 16 GB); a handheld (the Steam Deck): Low; a card by its own memory: under 3.5 GB Low, under 5.5 GB Medium, under
	 * 7.5 GB High; no SM6 (Direct3D 11, an old Vulkan driver: no virtual shadow maps, no Nanite): Medium at most;
	 * two cores: Low, four: High at most. All of it is logged, so a wrong pick on a machine we never saw can be read
	 * from the player's log.
	 */
	int32 HardwareCap(const FString& Gpu, int32 MemoryGB, int32 Measured)
	{
		const int32 Cores = FPlatformMisc::NumberOfCores();
		const bool bSM6 = GMaxRHIFeatureLevel >= ERHIFeatureLevel::SM6;
		// the RHI's word, or the names of the usual built-in graphics where a driver does not say
		const bool bIntegrated = GRHIDeviceIsIntegrated
			|| (Gpu.Contains(TEXT("Intel")) && !Gpu.Contains(TEXT("Arc")))
			|| Gpu.Contains(TEXT("Radeon(TM) Graphics")) || Gpu.Contains(TEXT("Radeon Graphics")) || Gpu.Contains(TEXT("Custom GPU"));
		// Steam's own variable on the Deck (and what SteamOS sets for other handhelds in its game mode)
		const bool bHandheld = FPlatformMisc::GetEnvironmentVariable(TEXT("SteamDeck")) == TEXT("1");
		int32 VideoMB = 0;
		if (GDynamicRHI)
		{
			FTextureMemoryStats Stats;
			GDynamicRHI->RHIGetTextureMemoryStats(Stats);
			VideoMB = Stats.DedicatedVideoMemory > 0 ? static_cast<int32>(Stats.DedicatedVideoMemory / (1024 * 1024)) : 0;
		}
		int32 Cap = 3;
		if (bHandheld)
		{
			Cap = 0;
		}
		else if (bIntegrated)
		{
			Cap = Measured >= 2 && MemoryGB >= 16 ? 1 : 0;
		}
		else if (VideoMB > 0)
		{
			Cap = VideoMB < 3500 ? 0 : VideoMB < 5500 ? 1 : VideoMB < 7500 ? 2 : 3;
		}
		if (!bSM6)
		{
			Cap = FMath::Min(Cap, 1);
		}
		if (Cores > 0 && Cores <= 4)
		{
			Cap = FMath::Min(Cap, Cores <= 2 ? 0 : 2);
		}
		UE_LOG(LogTemp, Log, TEXT("Graphics: Auto on %s: measured level %d, at most %d (built-in %d, handheld %d, video memory %d MB, SM6 %d, %d cores, %d GB)"),
			*Gpu, Measured, Cap, bIntegrated ? 1 : 0, bHandheld ? 1 : 0, VideoMB, bSM6 ? 1 : 0, Cores, MemoryGB);
		return Cap;
	}
}

namespace LyudGraphics
{
	using namespace Local;

	const TCHAR* GroupName(EGroup Group)
	{
		return GroupNames[FMath::Clamp(static_cast<int32>(Group), 0, NumGroups - 1)];
	}

	int32 DetectLevel(FString* OutGpu, int32* OutMemoryGB)
	{
		const FString Gpu = GRHIAdapterName.TrimStartAndEnd();
		const int32 MemoryGB = static_cast<int32>(FPlatformMemory::GetConstants().TotalPhysicalGB);
		if (OutGpu) { *OutGpu = Gpu; }
		if (OutMemoryGB) { *OutMemoryGB = MemoryGB; }
		int32 Level = 3;
#if PLATFORM_IOS || PLATFORM_ANDROID
		// phones and tablets: the device profile has chosen, group by group (PickAutoLevels); its lowest group stands for it.
		// No memory cap: the profile knows the phone, and phones have far less than a desktop anyway
		int32 Profile[NumGroups];
		DeviceProfileLevels(Profile, State().StartLevels);
		Level = NumLevels - 1;
		for (int32 I = 0; I < NumGroups; ++I)
		{
			Level = FMath::Min(Level, Profile[I]);
		}
#else
		const int32 Gen = AppleGeneration(Gpu);
		if (Gpu.StartsWith(TEXT("Apple")) && Gen > 0)
		{
			// Apple silicon by its tier: Max and Ultra carry Epic (the M5 Max ~20-25 ms on the route at 1080p), a Pro
			// High (Epic from the M4 Pro on), the plain chip Medium (High from the M5 on)
			const bool bMax = Gpu.Contains(TEXT("Max")) || Gpu.Contains(TEXT("Ultra"));
			const bool bPro = Gpu.Contains(TEXT("Pro"));
			Level = bMax ? 3 : bPro ? (Gen >= 4 ? 3 : 2) : (Gen >= 5 ? 2 : 1);
		}
		else if (FApp::CanEverRender())
		{
			// anything else: the engine's quick CPU and GPU test (the thresholds of [ScalabilitySettings])
			const Scalability::FQualityLevels Q = Scalability::BenchmarkQualityLevels();
			Level = FMath::Min3(Q.ShadowQuality, Q.GlobalIlluminationQuality, Q.PostProcessQuality);
			// and what the machine is: built-in graphics, a handheld, a card's memory, the feature level, the cores
			Level = FMath::Min(Level, HardwareCap(Gpu, MemoryGB, Level));
		}
		// the world holds ~13-20 GB (the forests' baked trees): less memory, lighter levels
		if (MemoryGB > 0 && MemoryGB < 12)
		{
			Level = 0;
		}
		else if (MemoryGB > 0 && MemoryGB < 16)
		{
			Level = FMath::Min(Level, 1);
		}
		else if (MemoryGB > 0 && MemoryGB < 24)
		{
			Level = FMath::Min(Level, 2);
		}
#endif
		return FMath::Clamp(Level, 0, 3);
	}

	/**
	 * Auto's levels into the state (and marks them the player's): on desktops DetectLevel's for every group, on phones and
	 * tablets the device profile's for each. Returns DetectLevel's.
	 */
	int32 PickAutoLevels(FString* OutGpu, int32* OutMemoryGB)
	{
		FState& S = State();
		const int32 Level = DetectLevel(OutGpu, OutMemoryGB);
#if PLATFORM_IOS || PLATFORM_ANDROID
		DeviceProfileLevels(S.Levels, S.StartLevels);
#else
		SetAllLevels(Level);
#endif
		S.bStored = true;
		return Level;
	}

	void ApplySaved(UWorld* World)
	{
		if (bApplied)
		{
			return;
		}
		bApplied = true;
		bWorldIsPIE = World && World->WorldType == EWorldType::PIE;
		// the stored levels, vsync and limit are the player's: offscreen tests, recordings and the benchmark (which share the
		// checkout's GameUserSettings.ini with Play) start at the default levels; the benchmark sets its own
		const bool bPlayer = Interactive();
		FState& S = State();
		if (!bPlayer && !bWorldIsPIE)
		{
			StartUnwatched();
		}
		if (!S.bStored || !bPlayer)
		{
			// nothing of the player's yet, or a run nobody watches: the page shows the levels the engine runs (in the
			// editor's Play the editor's)
			EngineLevels(S.Levels);
		}
		if (bWorldIsPIE && bPlayer)
		{
			TakeEditorSnapshot();
		}
		else if (!bWorldIsPIE && S.bAuto && bPlayer && GConfig)
		{
			// a new install, or the settings came to another machine: pick the level for this one
			FString Last;
			GConfig->GetString(Section, TEXT("DetectedGpu"), Last, GGameUserSettingsIni);
			if (!S.bStored || Last != GRHIAdapterName.TrimStartAndEnd())
			{
				FString Gpu;
				int32 Memory = 0;
				const int32 Level = PickAutoLevels(&Gpu, &Memory);
				GConfig->SetString(Section, TEXT("DetectedGpu"), *Gpu, GGameUserSettingsIni);
				Store();
				UE_LOG(LogTemp, Log, TEXT("Graphics: Auto picked level %d for %s, %d GB"), Level, *Gpu, Memory);
			}
		}
		// the editor's Play without settings of its own keeps the editor's levels
		if (bPlayer && (S.bStored || !bWorldIsPIE))
		{
			ApplyLevels();
		}
		ApplyVSync();
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
		UpdateFrameCap(true);
	}

	int32 Preset()
	{
		const FState& S = State();
		for (int32 I = 1; I < NumGroups; ++I)
		{
			if (S.Levels[I] != S.Levels[0])
			{
				return -1;
			}
		}
		return S.Levels[0];
	}

	bool IsAuto()
	{
		// the editor's Play before anything is stored runs the editor's levels, not Auto's
		const FState& S = State();
		return S.bAuto && (S.bStored || !bWorldIsPIE);
	}

	void SetPreset(int32 Level)
	{
		FState& S = State();
		S.bAuto = false;
		S.bStored = true;
		SetAllLevels(Level);
		Store();
		ApplyLevels();
	}

	void SetAuto()
	{
		FState& S = State();
		S.bAuto = true;
		FString Gpu;
		PickAutoLevels(&Gpu, nullptr);
		// (only a player's run writes the ini: the engine flushes what was set at exit, an offscreen run's too)
		if (GConfig && Interactive())
		{
			GConfig->SetString(Section, TEXT("DetectedGpu"), *Gpu, GGameUserSettingsIni);
		}
		Store();
		ApplyLevels();
	}

	int32 GroupLevel(EGroup Group)
	{
		return State().Levels[FMath::Clamp(static_cast<int32>(Group), 0, NumGroups - 1)];
	}

	void SetGroupLevel(EGroup Group, int32 Level)
	{
		FState& S = State();
		const int32 G = FMath::Clamp(static_cast<int32>(Group), 0, NumGroups - 1);
		const int32 L = FMath::Clamp(Level, 0, NumLevels - 1);
		// a press past either end of the range changes nothing (Auto stays, nothing is applied again)
		if (S.Levels[G] == L)
		{
			return;
		}
		S.bAuto = false;
		S.bStored = true;
		S.Levels[G] = L;
		Store();
		ApplyLevels();
	}

	int32 Resolution()
	{
		return State().Resolution;
	}

	void SetResolution(int32 Percent)
	{
		FState& S = State();
		S.Resolution = Percent <= 0 ? 0 : FMath::Clamp(Percent, 30, 100);
		Store();
		ResetHold();
		UpdateScreenPercentage(true);
	}

	float ScreenPercentage()
	{
		// the page asks at every paint: looked up once (FindConsoleVariable builds a string)
		static const IConsoleVariable* const Sp = Find(TEXT("r.ScreenPercentage"));
		return Sp ? Sp->GetFloat() : 100.f;
	}

	FIntPoint OutputSize()
	{
		return ViewSize();
	}

	FString MachineGpu()
	{
		return GRHIAdapterName.TrimStartAndEnd();
	}

	int32 MachineMemoryGB()
	{
		return static_cast<int32>(FPlatformMemory::GetConstants().TotalPhysicalGB);
	}

	int32 FrameLimit()
	{
		return State().FrameLimit;
	}

	void SetFrameLimit(int32 Fps)
	{
		State().FrameLimit = FMath::Max(0, Fps);
		Store();
		ApplyVSync();
		UpdateFrameCap(true);
	}

	bool VSync()
	{
		return State().bVSync;
	}

	void SetVSync(bool bOn)
	{
		State().bVSync = bOn;
		Store();
		ApplyVSync();
	}

	bool CanSetWindowMode()
	{
#if PLATFORM_DESKTOP
		return !GIsEditor && GameSettings() != nullptr;
#else
		return false;
#endif
	}

	bool Fullscreen()
	{
		const UGameUserSettings* GS = GameSettings();
		return GS && GS->GetFullscreenMode() != EWindowMode::Windowed;
	}

	void SetFullscreen(bool bOn)
	{
		UGameUserSettings* GS = GameSettings();
		if (!GS || !CanSetWindowMode())
		{
			return;
		}
		const FIntPoint Desktop = GS->GetDesktopResolution();
		GS->SetFullscreenMode(bOn ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		// a window three quarters of the screen, fullscreen at the screen's own size
		GS->SetScreenResolution(bOn ? Desktop : FIntPoint(Desktop.X * 3 / 4, Desktop.Y * 3 / 4));
		GS->ApplyResolutionSettings(false);
		GS->SaveSettings();
	}

	bool PowerSaving()
	{
		return State().bPowerSaving;
	}

	void SetPowerSaving(bool bOn)
	{
		State().bPowerSaving = bOn;
		Store();
		UpdateFrameCap(true);
	}

	bool CanHoldFps()
	{
#if PLATFORM_IOS || PLATFORM_ANDROID
		return false;
#else
		return true;
#endif
	}

	bool HoldFps()
	{
		const FState& S = State();
		if (!CanHoldFps())
		{
			return false;
		}
		// not chosen: on where the level is light already (there the frame rate matters more than the sharpness); High and
		// above keep their resolution unless the player asks
		return S.HoldMode >= 0 ? S.HoldMode != 0 : S.Levels[static_cast<int32>(EGroup::AntiAliasing)] <= 1;
	}

	void SetHoldFps(bool bOn)
	{
		State().HoldMode = bOn ? 1 : 0;
		Store();
		if (!bOn)
		{
			ResetHold();
			UpdateScreenPercentage(false);
		}
	}

	void SetMenuOpen(bool bOpen)
	{
		bMenuOpen = bOpen;
		UpdateFrameCap(false);
	}

	FString Describe()
	{
		const FState& S = State();
		TArray<FString> Levels;
		for (int32 I = 0; I < NumGroups; ++I)
		{
			Levels.Add(FString::Printf(TEXT("%s=%d"), GroupNames[I], S.Levels[I]));
		}
		FString Gpu;
		int32 Memory = 0;
#if PLATFORM_IOS || PLATFORM_ANDROID
		const int32 Detected = DetectLevel(&Gpu, &Memory);
#else
		// (the engine's GPU test is not run for a status line)
		const int32 Detected = GRHIAdapterName.StartsWith(TEXT("Apple")) ? DetectLevel(&Gpu, &Memory) : -1;
#endif
		const FIntPoint Size = ViewSize();
		const IConsoleVariable* Fps = Find(TEXT("t.MaxFPS"));
		const IConsoleVariable* History = Find(TEXT("r.TSR.History.ScreenPercentage"));
		return FString::Printf(TEXT("preset %d%s [%s] stored %d | render %.0f%% (%s) of %dx%d, tsr history %.0f%%, view distance x%.2f | fps cap %.0f (limit %d, menu %d, background %d, power saving %d, governor %d) vsync %d | detect %d (%s, %d GB) | hold fps %d x%.2f"),
			Preset(), IsAuto() ? TEXT(" auto") : TEXT(""), *FString::Join(Levels, TEXT(" ")), S.bStored ? 1 : 0,
			ScreenPercentage(), S.Resolution > 0 ? *FString::Printf(TEXT("%d%%"), S.Resolution) : TEXT("auto"), Size.X, Size.Y,
			History ? History->GetFloat() : 0.f, ViewDistanceScale(),
			Fps ? Fps->GetFloat() : 0.f, S.FrameLimit, bMenuOpen ? 1 : 0, AppInBackground() ? 1 : 0, S.bPowerSaving ? 1 : 0, GovernorOn() ? 1 : 0,
			S.bVSync ? 1 : 0, Detected, *Gpu, Memory, HoldFps() ? 1 : 0, HoldScale);
	}
}

bool ULyudGraphicsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudGraphicsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudGraphicsSubsystem, STATGROUP_Tickables);
}

void ULyudGraphicsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!FApp::CanEverRender() || IsRunningDedicatedServer())
	{
		return;
	}
	// the instanced meshes already in the level took the view distance in as it was before the settings
	SeenViewDistanceScale = LyudGraphics::Local::ViewDistanceScale();
	LyudGraphics::ApplySaved(&InWorld);
	bStarted = true;
}

void ULyudGraphicsSubsystem::Deinitialize()
{
	using namespace LyudGraphics::Local;
	if (bStarted && bWorldIsPIE)
	{
		// Play stopped (or travels to another level, which applies them again): the editor gets its own settings back
		RestoreEditorSnapshot();
		bApplied = false;
		bMenuOpen = false;
		LastFpsCap = -1.f;
		LastPercent = -1.f;
		LastHistoryLevel = -1;
		LastHistoryHeight = -1;
		ResetHold();
	}
	bStarted = false;
	Super::Deinitialize();
}

void ULyudGraphicsSubsystem::Tick(float DeltaTime)
{
	// (UTickableWorldSubsystem::Tick only checks that the subsystem is initialized)
	using namespace LyudGraphics::Local;
	// the window may be resized or the levels changed from the console: the resolution follows; the focus moves the frame cap
	UpdateHold(GetWorld());
	UpdateScreenPercentage(false);
	UpdateTSRHistory(false);
	UpdateFrameCap(false);
	const float Scale = ViewDistanceScale();
	if (Scale != SeenViewDistanceScale)
	{
		SeenViewDistanceScale = Scale;
		// two frames on, when the engine's scalability sink has cached the new scale for the renderer
		RefreshCountdown = 2;
	}
	if (RefreshCountdown > 0 && --RefreshCountdown == 0 && CVarGfxRefreshInstances.GetValueOnGameThread() != 0)
	{
		RefreshInstances();
	}
	if (RefreshNext < RefreshQueue.Num())
	{
		ResendQueued();
	}
}

void ULyudGraphicsSubsystem::RefreshInstances()
{
	// instanced meshes (forests, grass, the forest floor, the seabed, birds) carry their draw and wind distances x
	// r.ViewDistanceScale into the GPU scene when they are sent to the renderer, and a change of the scale alone resends
	// nothing (UnrealEngine.cpp, ScalabilityCVarsSinkCallback): once per change of the View distance level, never per frame,
	// and spread over frames (ResendQueued)
	const UWorld* World = GetWorld();
	RefreshQueue.Reset();
	RefreshNext = 0;
	RefreshSent = 0;
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		if (It->GetWorld() == World && It->IsRegistered())
		{
			RefreshQueue.Add(*It);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Graphics: view distance x%.2f, %d instanced meshes to resend"), SeenViewDistanceScale, RefreshQueue.Num());
}

void ULyudGraphicsSubsystem::ResendQueued()
{
	// a budget of instances a frame, at least one component: every forest, grass patch and bird at once would stall a frame
	const int32 Budget = FMath::Max(1, CVarGfxRefreshPerFrame.GetValueOnGameThread());
	int32 Instances = 0;
	while (RefreshNext < RefreshQueue.Num() && Instances < Budget)
	{
		if (UInstancedStaticMeshComponent* C = RefreshQueue[RefreshNext].Get(); C && C->IsRegistered())
		{
			C->MarkRenderStateDirty();
			Instances += FMath::Max(1, C->GetInstanceCount());
			++RefreshSent;
		}
		++RefreshNext;
	}
	if (RefreshNext >= RefreshQueue.Num())
	{
		UE_LOG(LogTemp, Log, TEXT("Graphics: %d instanced meshes resent to the renderer"), RefreshSent);
		RefreshQueue.Reset();
		RefreshNext = 0;
	}
}

static FAutoConsoleCommand GLyudGfxCmd(TEXT("lyud.Gfx"), TEXT("lyud.Gfx: prints the graphics settings and what they resolve to now."),
	FConsoleCommandDelegate::CreateLambda([]
	{
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxPresetCmd(TEXT("lyud.Gfx.Preset"),
	TEXT("lyud.Gfx.Preset auto|0..4: sets and stores the graphics preset as the Graphics page does (0 Low .. 4 Cinematic)."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num() && Args[0] == TEXT("auto"))
		{
			LyudGraphics::SetAuto();
		}
		else if (Args.Num())
		{
			LyudGraphics::SetPreset(FCString::Atoi(*Args[0]));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxGroupCmd(TEXT("lyud.Gfx.Group"),
	TEXT("lyud.Gfx.Group <view_distance|shadow|gi|reflection|foliage|effects|post_process|texture|shading|anti_aliasing> <0..4>: one group as the Graphics page sets it."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		for (int32 I = 0; Args.Num() > 1 && I < LyudGraphics::NumGroups; ++I)
		{
			const LyudGraphics::EGroup G = static_cast<LyudGraphics::EGroup>(I);
			if (Args[0] == LyudGraphics::GroupName(G))
			{
				LyudGraphics::SetGroupLevel(G, FCString::Atoi(*Args[1]));
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxResolutionCmd(TEXT("lyud.Gfx.Resolution"),
	TEXT("lyud.Gfx.Resolution <0 auto | 30..100>: the render resolution as the Graphics page sets it."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetResolution(FCString::Atoi(*Args[0]));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxFrameLimitCmd(TEXT("lyud.Gfx.FrameLimit"),
	TEXT("lyud.Gfx.FrameLimit <fps, 0 none>: the frame-rate limit as the Graphics page sets it."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetFrameLimit(FCString::Atoi(*Args[0]));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

#include "UI/LyudGraphics.h"

#include "World/LyudDrawDistance.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CoreGlobals.h"
#include "DynamicRHI.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Optional.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "RHIStats.h"
#include "Scalability.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "World/LyudFrontEnd.h"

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

static TAutoConsoleVariable<int32> CVarGfxDFAtlasDepth(
	TEXT("lyud.Gfx.DistanceFieldAtlasDepth"), 0,
	TEXT("Above 0: the mesh distance fields' brick atlas aims at this depth in bricks (r.DistanceFields.BrickAtlasMaxSizeZ, ")
	TEXT("128 x 128 bricks of 8^3 bytes a layer: 16 is ~128 MB, the engine's 32 ~256 MB); past it the farthest meshes keep ")
	TEXT("coarser mips. The engine's variable takes no scalability lines, so the game sets it by code from this one ")
	TEXT("(graphics levels: Global illumination, Low 16, where only distance field AO reads them). 0: the engine's own."),
	ECVF_Scalability);

// a named namespace: unity builds put neighbouring files (LyudSettings.cpp has its own Section, bApplied, ...) in one unit
namespace LyudGraphics::Local
{
	const TCHAR* GraphicsSection = TEXT("Lyudmilovsk.Graphics");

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
		bool bMotionBlur = true;
		/** Display gamma steps around 2.2 (MinBrightness..MaxBrightness). */
		int32 Brightness = 0;
		/** The hero's horizontal field of view, degrees; 0 the hero's own. */
		int32 Fov = 0;
		/** The window (EWindow); -1 nothing stored: the engine's own (GameUserSettings.ini's FullscreenMode). */
		int32 Window = -1;
		/** The resolution picked for the window; 0x0 the screen's own (a window: three quarters of it). */
		FIntPoint WindowSize = FIntPoint::ZeroValue;
	};

	/** The editor's own state before a Play applied the player's, put back when Play stops. */
	struct FEditorSnapshot
	{
		/** Taken when Play starts (an FQualityLevels reads the scalability variables as it is built: nothing for static init). */
		TOptional<Scalability::FQualityLevels> Levels;
		int32 VSync = 0;
		float DisplayGamma = 2.2f;
	};

	FState GState;
	FEditorSnapshot GSnapshot;
	bool bGraphicsApplied = false;
	/** The player's levels of this run are decided (-LyudSafe, Auto's pick): once a run, at engine init or the first world. */
	bool bLevelsResolved = false;
	bool bMenuOpen = false;
	bool bWorldIsPIE = false;
	float LastFpsCap = -1.f;
	float LastPercent = -1.f;
	/** What UpdateTSRHistory last set (-1: never, the scalability levels own the variable) and what it went by. */
	float LastHistory = -1.f;
	int32 LastHistoryLevel = -1;
	int32 LastHistoryHeight = -1;
	int32 LastHistoryAuto = -1;
	/** What UpdateOutputScale last set r.SecondaryScreenPercentage.GameViewport to (0: nothing, the engine's own). */
	float LastSecondary = 0.f;
	/** r.MotionBlur.Amount is the game's (set by code to 0) while motion blur is off. */
	bool bBlurSetByCode = false;
	/** lyud.Forest.Variants as the world's forests took it at its start (-1: not started); the page says when it differs. */
	int32 StartForestVariants = -1;
	/** The engine's display gamma (the `gamma` console command's): brightness steps of this much around it. */
	constexpr float DefaultGamma = 2.2f;
	constexpr float GammaStep = 0.1f;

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

	/** "1920x1080" -> 1920x1080; "desktop", anything else -> 0x0. */
	FIntPoint ParseSize(const FString& Text)
	{
		FString X, Y;
		if (Text.Split(TEXT("x"), &X, &Y, ESearchCase::IgnoreCase))
		{
			const FIntPoint Size(FCString::Atoi(*X), FCString::Atoi(*Y));
			if (Size.X >= 320 && Size.Y >= 240)
			{
				return Size;
			}
		}
		return FIntPoint::ZeroValue;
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
		if (GConfig->GetString(GraphicsSection, TEXT("Levels"), Levels, GGameUserSettingsIni) && !Levels.IsEmpty())
		{
			TArray<FString> Parts;
			Levels.ParseIntoArray(Parts, TEXT(","));
			for (int32 I = 0; I < NumGroups && I < Parts.Num(); ++I)
			{
				S.Levels[I] = FMath::Clamp(FCString::Atoi(*Parts[I]), 0, NumLevels - 1);
			}
			S.bStored = true;
		}
		GConfig->GetBool(GraphicsSection, TEXT("Auto"), S.bAuto, GGameUserSettingsIni);
		GConfig->GetInt(GraphicsSection, TEXT("Resolution"), S.Resolution, GGameUserSettingsIni);
		GConfig->GetInt(GraphicsSection, TEXT("FrameLimit"), S.FrameLimit, GGameUserSettingsIni);
		GConfig->GetBool(GraphicsSection, TEXT("VSync"), S.bVSync, GGameUserSettingsIni);
		GConfig->GetBool(GraphicsSection, TEXT("PowerSaving"), S.bPowerSaving, GGameUserSettingsIni);
		GConfig->GetBool(GraphicsSection, TEXT("MotionBlur"), S.bMotionBlur, GGameUserSettingsIni);
		GConfig->GetInt(GraphicsSection, TEXT("Brightness"), S.Brightness, GGameUserSettingsIni);
		GConfig->GetInt(GraphicsSection, TEXT("FieldOfView"), S.Fov, GGameUserSettingsIni);
		S.Brightness = FMath::Clamp(S.Brightness, MinBrightness, MaxBrightness);
		S.Fov = S.Fov <= 0 ? 0 : FMath::Clamp(S.Fov, 60, 120);
		S.Resolution = S.Resolution <= 0 ? 0 : FMath::Clamp(S.Resolution, 30, 100);
		S.FrameLimit = FMath::Max(0, S.FrameLimit);
		FString Window;
		if (GConfig->GetString(GraphicsSection, TEXT("Window"), Window, GGameUserSettingsIni))
		{
			S.Window = Window == TEXT("borderless") ? 0 : Window == TEXT("windowed") ? 1 : Window == TEXT("fullscreen") ? 2 : -1;
		}
		FString Size;
		if (GConfig->GetString(GraphicsSection, TEXT("WindowSize"), Size, GGameUserSettingsIni))
		{
			S.WindowSize = ParseSize(Size);
		}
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
			GConfig->SetString(GraphicsSection, TEXT("Levels"), *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
			GConfig->SetBool(GraphicsSection, TEXT("Auto"), S.bAuto, GGameUserSettingsIni);
		}
		GConfig->SetInt(GraphicsSection, TEXT("Resolution"), S.Resolution, GGameUserSettingsIni);
		GConfig->SetInt(GraphicsSection, TEXT("FrameLimit"), S.FrameLimit, GGameUserSettingsIni);
		GConfig->SetBool(GraphicsSection, TEXT("VSync"), S.bVSync, GGameUserSettingsIni);
		GConfig->SetBool(GraphicsSection, TEXT("PowerSaving"), S.bPowerSaving, GGameUserSettingsIni);
		GConfig->SetBool(GraphicsSection, TEXT("MotionBlur"), S.bMotionBlur, GGameUserSettingsIni);
		GConfig->SetInt(GraphicsSection, TEXT("Brightness"), S.Brightness, GGameUserSettingsIni);
		GConfig->SetInt(GraphicsSection, TEXT("FieldOfView"), S.Fov, GGameUserSettingsIni);
		if (S.Window >= 0)
		{
			GConfig->SetString(GraphicsSection, TEXT("Window"), WindowModeName(static_cast<EWindow>(S.Window)), GGameUserSettingsIni);
			GConfig->SetString(GraphicsSection, TEXT("WindowSize"), S.WindowSize.Y > 0 ? *FString::Printf(TEXT("%dx%d"), S.WindowSize.X, S.WindowSize.Y) : TEXT("desktop"), GGameUserSettingsIni);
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

	/**
	 * What TSR upscales to: the viewport x r.SecondaryScreenPercentage.GameViewport when that is set (the engine's game
	 * viewport takes it as the view family's secondary fraction, GameViewportClient.cpp, and spatially upscales the rest;
	 * 0, its default, is 1 in a game), else the viewport. The game sets it for a borderless window with a lower screen
	 * resolution picked (UpdateOutputScale); Auto's resolution and TSR's history go by this height, not the window's.
	 */
	FIntPoint OutputPixels()
	{
		const FIntPoint View = ViewSize();
		static const IConsoleVariable* const V = Find(TEXT("r.SecondaryScreenPercentage.GameViewport"));
		const float P = V ? V->GetFloat() : 0.f;
		if (P <= 0.f || P >= 100.f)
		{
			return View;
		}
		return FIntPoint(FMath::Max(1, FMath::RoundToInt(View.X * P / 100.f)), FMath::Max(1, FMath::RoundToInt(View.Y * P / 100.f)));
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

	/** The game window's DPI scale (1.5 on a 150% Windows screen when the game is DPI aware, 2 on a Retina Mac); 1 without one. */
	float WindowDPIScale()
	{
		UGameViewportClient* GV = GameViewport();
		TSharedPtr<SWindow> Window = GV ? GV->GetWindow() : nullptr;
		return Window.IsValid() ? Window->GetDPIScaleFactor() : 1.f;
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
		return AutoPercent(AA ? AA->GetInt() : 3, OutputPixels().Y);
	}

	void UpdateScreenPercentage(bool bForce)
	{
		// only while a game world runs with the settings applied (not in the editor between Plays), in a player's or the
		// benchmark's run
		if (!bGraphicsApplied || !ManagesResolution())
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
		if (!bGraphicsApplied || !ManagesResolution())
		{
			return;
		}
		static IConsoleVariable* const AA = Find(TEXT("sg.AntiAliasingQuality"));
		const int32 Level = AA ? AA->GetInt() : 3;
		const int32 Height = OutputPixels().Y;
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

	/**
	 * A borderless window with a lower screen resolution picked (desktops other than the Mac): the window stays the
	 * screen's size, TSR upscales to the resolution picked and a spatial upscale (cheap) takes it to the window, through
	 * r.SecondaryScreenPercentage.GameViewport by code. Anything else gives the variable back. A few reads a frame.
	 */
	void UpdateOutputScale()
	{
#if PLATFORM_DESKTOP && !PLATFORM_MAC
		float Want = 0.f;
		if (bGraphicsApplied && GameSettings() && CanSetWindowSize() && WindowMode() == EWindow::Borderless)
		{
			const FIntPoint Stored = State().WindowSize;
			const FIntPoint View = ViewSize();
			if (Stored.Y > 0 && View.Y > Stored.Y)
			{
				// a stored size this screen does not offer (another monitor) counts as the screen's own, as on the page
				// (WindowSize); asked again only when the stored size or the window changes, not every frame
				static FIntPoint CheckedStored = FIntPoint::ZeroValue;
				static FIntPoint CheckedView = FIntPoint::ZeroValue;
				static bool bOffered = false;
				if (Stored != CheckedStored || View != CheckedView)
				{
					CheckedStored = Stored;
					CheckedView = View;
					bOffered = WindowSize() == Stored;
				}
				if (bOffered)
				{
					Want = FMath::Clamp(FMath::RoundToFloat(1000.f * Stored.Y / View.Y) / 10.f, 25.f, 100.f);
				}
			}
		}
		if (Want > 0.f && Want < 100.f)
		{
			if (Want != LastSecondary)
			{
				SetFloat(TEXT("r.SecondaryScreenPercentage.GameViewport"), Want, ECVF_SetByCode);
				LastSecondary = Want;
			}
		}
		else if (LastSecondary > 0.f)
		{
			UnsetCode(TEXT("r.SecondaryScreenPercentage.GameViewport"));
			LastSecondary = 0.f;
		}
#endif
	}

	/**
	 * Puts the engine's window where the stored settings want it (UGameUserSettings in step, saved): borderless at the
	 * screen's size, a window of the size picked (three quarters of the screen for 0x0), exclusive fullscreen at the
	 * resolution picked (the screen's own for 0x0). Unless bForce, only when the engine's differ (it applied
	 * GameUserSettings.ini's before any game code). Nothing while no window mode is stored: the engine's stays.
	 */
	void ApplyWindow(bool bForce)
	{
		UGameUserSettings* GS = GameSettings();
		if (!GS || !CanSetWindowMode() || State().Window < 0)
		{
			return;
		}
		const EWindow Mode = WindowMode();
		const FIntPoint Picked = WindowSize();
		const FIntPoint Desktop = DesktopSize();
		EWindowMode::Type EngineMode = EWindowMode::WindowedFullscreen;
		FIntPoint Size = Desktop;
		if (Mode == EWindow::Windowed)
		{
			EngineMode = EWindowMode::Windowed;
			Size = Picked.Y > 0 ? Picked : DefaultWindowedSize();
		}
		else if (Mode == EWindow::Exclusive)
		{
			EngineMode = EWindowMode::Fullscreen;
			Size = Picked.Y > 0 ? Picked : Desktop;
		}
		if (!bForce && GS->GetFullscreenMode() == EngineMode && GS->GetScreenResolution() == Size)
		{
			return;
		}
		GS->SetFullscreenMode(EngineMode);
		GS->SetScreenResolution(Size);
		GS->ApplyResolutionSettings(false);
		GS->SaveSettings();
		UE_LOG(LogTemp, Log, TEXT("Graphics: window %s %dx%d (screen %dx%d)"), WindowModeName(Mode), Size.X, Size.Y, Desktop.X, Desktop.Y);
	}

	void UpdateFrameCap(bool bForce)
	{
		// the limit is the player's: offscreen, unattended and benchmark runs draw as fast as they can and keep their own t.MaxFPS;
		// and nothing after Play stopped (the game menu closing after this subsystem went must not cap the editor)
		if (!bGraphicsApplied || (!Interactive() && CVarGfxGovernor.GetValueOnGameThread() <= 0))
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
		if (!bGraphicsApplied || !Interactive())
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

	/**
	 * Motion blur off: r.MotionBlur.Amount 0 by code (over DefaultEngine.ini's [SystemSettings] 0.15; at 0 the engine skips
	 * the pass). On: the code's value is taken back, the ini's comes back. Only in a run someone watches: tests and the
	 * benchmark keep the project's.
	 */
	void ApplyMotionBlur()
	{
		if (!bGraphicsApplied || !Interactive())
		{
			return;
		}
		if (!State().bMotionBlur)
		{
			SetFloat(TEXT("r.MotionBlur.Amount"), 0.f, ECVF_SetByCode);
			bBlurSetByCode = true;
		}
		else if (bBlurSetByCode)
		{
			UnsetCode(TEXT("r.MotionBlur.Amount"));
			bBlurSetByCode = false;
		}
	}

	/**
	 * Brightness through the engine's display gamma (UEngine::DisplayGamma, what the `gamma` console command sets): the
	 * tonemapper's LUT raises the image to 2.2 / DisplayGamma, so a higher gamma is a brighter picture, the darks most.
	 * Only in a run someone watches.
	 */
	void ApplyBrightness()
	{
		if (!bGraphicsApplied || !Interactive() || !GEngine)
		{
			return;
		}
		const float Want = DefaultGamma + GammaStep * static_cast<float>(State().Brightness);
		if (!FMath::IsNearlyEqual(GEngine->DisplayGamma, Want, 0.001f))
		{
			GEngine->DisplayGamma = Want;
		}
	}

	/** lyud.Forest.Variants now (-1 when the variable is missing). */
	int32 ForestVariants()
	{
		static IConsoleVariable* const V = Find(TEXT("lyud.Forest.Variants"));
		return V ? V->GetInt() : -1;
	}

	void SyncGameSettingsLevels();

	void ApplyLevels()
	{
		// between Plays in the editor the levels are only stored; the next Play applies them
		if (!bGraphicsApplied)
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
		SyncGameSettingsLevels();
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
	}

	/**
	 * The game's own settings object (the game's window only) takes the state's levels and saves them: nothing that applies
	 * it later puts the old ones back, and the engine starts the next run at them (GameUserSettings.ini's [ScalabilityGroups],
	 * FEngineLoop::PreInit).
	 */
	void SyncGameSettingsLevels()
	{
		const LyudGraphics::Local::FState& S = State();
		if (UGameUserSettings* GS = GameSettings())
		{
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
		GSnapshot.DisplayGamma = GEngine ? GEngine->DisplayGamma : DefaultGamma;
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
		if (bBlurSetByCode)
		{
			UnsetCode(TEXT("r.MotionBlur.Amount"));
			bBlurSetByCode = false;
		}
		if (GEngine)
		{
			GEngine->DisplayGamma = GSnapshot.DisplayGamma;
		}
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
	/**
	 * -LyudLevel=N (0 Low .. 4 Cinematic) on the command line of a run nobody watches: it starts at that level at every
	 * group instead of the default levels, already at engine init (ApplyBeforeFirstFrame), so not a frame is drawn at Epic
	 * (tools/bench_mem.sh: a Low measurement without Epic's Lumen targets and heap slack). -1 without it. Not for a player's
	 * window, whose levels are the stored ones.
	 */
	int32 StartLevelSwitch()
	{
		static const int32 Level = [] {
			int32 V = -1;
			return FParse::Value(FCommandLine::Get(), TEXT("LyudLevel="), V) ? FMath::Clamp(V, 0, NumLevels - 1) : -1;
		}();
		return Level;
	}

	/** The engine's levels to Want's, true when they differed. */
	bool SetEngineLevels(const int32 (&Want)[NumGroups])
	{
		int32 Now[NumGroups];
		EngineLevels(Now);
		if (FMemory::Memcmp(Want, Now, sizeof(Want)) == 0)
		{
			return false;
		}
		Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
		for (int32 I = 0; I < NumGroups; ++I)
		{
			LevelRef(Q, static_cast<EGroup>(I)) = Want[I];
		}
		Scalability::SetQualityLevels(Q);
		return true;
	}

	/** Where a run nobody watches starts: -LyudLevel's level, else the device profile's levels (Epic where it sets none). */
	void UnwatchedStartLevels(int32 (&Want)[NumGroups])
	{
		const int32 Switch = StartLevelSwitch();
		int32 Base[NumGroups];
		for (int32& L : Base)
		{
			L = Switch >= 0 ? Switch : 3;
		}
		if (Switch >= 0)
		{
			FMemory::Memcpy(Want, Base, sizeof(Want));
			return;
		}
		DeviceProfileLevels(Want, Base);
	}

	void StartUnwatched()
	{
		int32 Want[NumGroups];
		UnwatchedStartLevels(Want);
		if (SetEngineLevels(Want))
		{
			if (StartLevelSwitch() >= 0)
			{
				UE_LOG(LogTemp, Log, TEXT("Graphics: a run nobody watches starts at -LyudLevel=%d, not GameUserSettings.ini's"), StartLevelSwitch());
			}
			else
			{
				UE_LOG(LogTemp, Log, TEXT("Graphics: a run nobody watches starts at the default levels, not GameUserSettings.ini's"));
			}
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
			// the test times a few shaders and knows nothing of video memory: a fast card with little of it passes for Epic
			// and then pages textures, Lumen's surface cache and the virtual shadow map over the bus. Cap by the card's own
			// memory (reported a little under its size: an 8 GB card ~8150 MB): under 5 GB (2-4 GB cards) Low, under
			// 7 GB (6 GB) Medium, under 11 GB (8 GB) High. An integrated GPU (Intel, AMD APUs) shares the system's memory
			// and reports a small or no dedicated part: it gets Low, which runs without Lumen.
			FTextureMemoryStats Mem;
			RHIGetTextureMemoryStats(Mem);
			const int64 VideoMB = Mem.DedicatedVideoMemory / (1024 * 1024);
			if (GRHIDeviceIsIntegrated)
			{
				Level = 0;
			}
			else if (VideoMB > 0)
			{
				Level = FMath::Min(Level, VideoMB < 5000 ? 0 : VideoMB < 7000 ? 1 : VideoMB < 11000 ? 2 : 3);
			}
			UE_LOG(LogTemp, Log, TEXT("Graphics: Auto: level %d (benchmark: shadows %d, GI %d, post %d), %lld MB video memory%s"),
				Level, Q.ShadowQuality, Q.GlobalIlluminationQuality, Q.PostProcessQuality, VideoMB,
				GRHIDeviceIsIntegrated ? TEXT(", integrated") : TEXT(""));
		}
		// the world's footprint is ~17-19 GB on the M5 Max (2026-12-04: Low 17.3, Medium 17.7, High 18.2, Epic 19.0 GB), and a
		// machine that has to swap stutters at any level: 16 GB and less get Low, the level that holds the fewest bodies and
		// baked trees, and anything under 24 GB (the 18 GB Macs) at most Medium. TotalPhysicalGB is rounded up: 16 for 16 GB.
		if (MemoryGB > 0 && MemoryGB <= 16)
		{
			Level = 0;
		}
		else if (MemoryGB > 0 && MemoryGB < 24)
		{
			Level = FMath::Min(Level, 1);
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
		LyudGraphics::Local::FState& S = State();
		const int32 Level = DetectLevel(OutGpu, OutMemoryGB);
#if PLATFORM_IOS || PLATFORM_ANDROID
		DeviceProfileLevels(S.Levels, S.StartLevels);
#else
		SetAllLevels(Level);
#endif
		S.bStored = true;
		return Level;
	}

	/**
	 * The game's own window, once a run: -LyudSafe's Low, or Auto's pick on a new install or another GPU, into the state and
	 * the player's ini. Not for the editor's Play nor a run nobody watches.
	 */
	void ResolvePlayerLevels()
	{
		if (bLevelsResolved)
		{
			return;
		}
		bLevelsResolved = true;
		LyudGraphics::Local::FState& S = State();
		if (FParse::Param(FCommandLine::Get(), TEXT("LyudSafe")))
		{
			// safe mode for a machine the stored or detected levels crash or crawl on: Low everywhere (no Lumen, the fewest
			// bodies and baked trees, half-resolution shadows) at Auto resolution, stored as the player's preset, so the next
			// start without the flag stays at Low until the player picks Auto or a level on the page. The RHI is the
			// engine's to choose before any game code: -dx11 or -sm5 go next to it on such a machine (docs/graphics.md)
			S.bAuto = false;
			S.bStored = true;
			SetAllLevels(0);
			S.Resolution = 0;
			Store();
			UE_LOG(LogTemp, Warning, TEXT("Graphics: -LyudSafe: Low at every group, stored as the player's preset"));
		}
		else if (S.bAuto && GConfig)
		{
			// a new install, or the settings came to another machine: pick the level for this one
			FString Last;
			GConfig->GetString(GraphicsSection, TEXT("DetectedGpu"), Last, GGameUserSettingsIni);
			if (!S.bStored || Last != GRHIAdapterName.TrimStartAndEnd())
			{
				FString Gpu;
				int32 Memory = 0;
				const int32 Level = PickAutoLevels(&Gpu, &Memory);
				GConfig->SetString(GraphicsSection, TEXT("DetectedGpu"), *Gpu, GGameUserSettingsIni);
				Store();
				UE_LOG(LogTemp, Log, TEXT("Graphics: Auto picked level %d for %s, %d GB"), Level, *Gpu, Memory);
			}
		}
	}

	/**
	 * The engine is up and no map is loaded yet (FCoreDelegates::OnPostEngineInit, before GEngine->Start browses to the
	 * default map): the game's own window takes the player's levels now, so its first rendered frame is already at them.
	 * The engine started at GameUserSettings.ini's [ScalabilityGroups] (FEngineLoop::PreInit) or, on a new install, the
	 * defaults (Epic); a view rendered once with Lumen keeps Lumen's targets (~80 MB) after a drop to a level without it
	 * (UE 5.8, docs/graphics.md), so a Low machine must never draw a frame at Epic. The RHI and the rendering thread are up
	 * (Auto's GPU name, video memory and the engine's quick benchmark work). The rest (resolution, window, frame cap)
	 * still applies when the first world begins (ApplySaved).
	 */
	void ApplyBeforeFirstFrame()
	{
		if (GIsEditor || bGraphicsApplied || !GEngine || !FApp::CanEverRender() || IsRunningDedicatedServer())
		{
			return;
		}
		if (!Interactive())
		{
			// a run nobody watches goes to its start levels at the first world (StartUnwatched); with -LyudLevel already
			// now, so its first frame is not drawn at the engine's (Epic without GameUserSettings.ini)
			if (StartLevelSwitch() >= 0)
			{
				int32 Want[NumGroups];
				UnwatchedStartLevels(Want);
				if (SetEngineLevels(Want))
				{
					UE_LOG(LogTemp, Log, TEXT("Graphics: -LyudLevel=%d applied before the first map"), StartLevelSwitch());
				}
			}
			return;
		}
		ResolvePlayerLevels();
		const LyudGraphics::Local::FState& S = State();
		if (!S.bStored)
		{
			return;
		}
		int32 Now[NumGroups];
		EngineLevels(Now);
		if (FMemory::Memcmp(Now, S.Levels, sizeof(Now)) != 0)
		{
			Scalability::FQualityLevels Q = Scalability::GetQualityLevels();
			for (int32 I = 0; I < NumGroups; ++I)
			{
				LevelRef(Q, static_cast<EGroup>(I)) = S.Levels[I];
			}
			Scalability::SetQualityLevels(Q);
			UE_LOG(LogTemp, Log, TEXT("Graphics: the player's levels applied before the first map (the engine had started at %d,%d,%d,%d,%d,%d,%d,%d,%d,%d)"),
				Now[0], Now[1], Now[2], Now[3], Now[4], Now[5], Now[6], Now[7], Now[8], Now[9]);
		}
		// also when they match: GameUserSettings.ini's [ScalabilityGroups] for the next start's PreInit
		SyncGameSettingsLevels();
	}

	void ApplySaved(UWorld* World)
	{
		if (bGraphicsApplied)
		{
			return;
		}
		bGraphicsApplied = true;
		bWorldIsPIE = World && World->WorldType == EWorldType::PIE;
		// the stored levels, vsync and limit are the player's: offscreen tests, recordings and the benchmark (which share the
		// checkout's GameUserSettings.ini with Play) start at the default levels; the benchmark sets its own
		const bool bPlayer = Interactive();
		LyudGraphics::Local::FState& S = State();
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
		else if (!bWorldIsPIE && bPlayer)
		{
			// normally done already at engine init (ApplyBeforeFirstFrame)
			ResolvePlayerLevels();
		}
		// the editor's Play without settings of its own keeps the editor's levels
		if (bPlayer && (S.bStored || !bWorldIsPIE))
		{
			ApplyLevels();
		}
		ApplyVSync();
		ApplyMotionBlur();
		ApplyBrightness();
		if (!bWorldIsPIE && bPlayer)
		{
			ApplyWindow(false);
			const FIntPoint Desktop = DesktopSize();
			const FIntPoint View = ViewSize();
			UE_LOG(LogTemp, Log, TEXT("Graphics: %s window %dx%d on a %dx%d screen, DPI scale %.2f%s"), WindowModeName(WindowMode()),
				View.X, View.Y, Desktop.X, Desktop.Y, WindowDPIScale(), State().Window < 0 ? TEXT(" (the engine's, none stored)") : TEXT(""));
		}
		UpdateOutputScale();
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
		UpdateFrameCap(true);
	}

	int32 Preset()
	{
		const LyudGraphics::Local::FState& S = State();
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
		const LyudGraphics::Local::FState& S = State();
		return S.bAuto && (S.bStored || !bWorldIsPIE);
	}

	void SetPreset(int32 Level)
	{
		LyudGraphics::Local::FState& S = State();
		S.bAuto = false;
		S.bStored = true;
		SetAllLevels(Level);
		Store();
		ApplyLevels();
	}

	void SetAuto()
	{
		LyudGraphics::Local::FState& S = State();
		S.bAuto = true;
		FString Gpu;
		PickAutoLevels(&Gpu, nullptr);
		// (only a player's run writes the ini: the engine flushes what was set at exit, an offscreen run's too)
		if (GConfig && Interactive())
		{
			GConfig->SetString(GraphicsSection, TEXT("DetectedGpu"), *Gpu, GGameUserSettingsIni);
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
		LyudGraphics::Local::FState& S = State();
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
		LyudGraphics::Local::FState& S = State();
		S.Resolution = Percent <= 0 ? 0 : FMath::Clamp(Percent, 30, 100);
		Store();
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
		return OutputPixels();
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

	TArray<EWindow> WindowModes()
	{
#if PLATFORM_WINDOWS
		// exclusive fullscreen switches the display's mode: a weak GPU draws and scans out fewer pixels than the desktop's
		return { EWindow::Borderless, EWindow::Exclusive, EWindow::Windowed };
#else
		// the Mac's fullscreen is borderless whatever is asked; Linux's exclusive (SDL's mode switch) is left out untested
		return { EWindow::Borderless, EWindow::Windowed };
#endif
	}

	const TCHAR* WindowModeName(EWindow Mode)
	{
		switch (Mode)
		{
		case EWindow::Windowed: return TEXT("windowed");
		case EWindow::Exclusive: return TEXT("fullscreen");
		default: return TEXT("borderless");
		}
	}

	EWindow WindowMode()
	{
		const LyudGraphics::Local::FState& S = State();
		EWindow Mode = EWindow::Borderless;
		if (S.Window >= 0)
		{
			Mode = static_cast<EWindow>(FMath::Clamp(S.Window, 0, 2));
		}
		else if (const UGameUserSettings* GS = GameSettings())
		{
			// nothing stored yet: what the engine runs (GameUserSettings.ini's, borderless on a new install)
			const EWindowMode::Type Engine = GS->GetFullscreenMode();
			Mode = Engine == EWindowMode::Windowed ? EWindow::Windowed : Engine == EWindowMode::Fullscreen ? EWindow::Exclusive : EWindow::Borderless;
		}
		return WindowModes().Contains(Mode) ? Mode : EWindow::Borderless;
	}

	bool CanSetWindowSize()
	{
#if PLATFORM_DESKTOP && !PLATFORM_MAC
		return CanSetWindowMode();
#else
		// the Mac keeps the screen's own size or three quarters of it
		return false;
#endif
	}

	namespace Local
	{
		/** The display's modes, asked once a run (the RHI walks the adapter's outputs; Kismet's GetSupportedFullscreenResolutions asks the same). */
		const TArray<FIntPoint>& DisplayModes()
		{
			static const TArray<FIntPoint> Modes = []
			{
				TArray<FIntPoint> Found;
#if PLATFORM_DESKTOP && !PLATFORM_MAC
				FScreenResolutionArray Resolutions;
				if (RHIGetAvailableResolutions(Resolutions, true))
				{
					for (const FScreenResolutionRHI& R : Resolutions)
					{
						Found.AddUnique(FIntPoint(static_cast<int32>(R.Width), static_cast<int32>(R.Height)));
					}
				}
#endif
				return Found;
			}();
			return Modes;
		}
	}

	FIntPoint DesktopSize()
	{
		const UGameUserSettings* GS = GameSettings();
		if (!GS)
		{
			return ViewSize();
		}
		FIntPoint Desktop = GS->GetDesktopResolution();
#if PLATFORM_WINDOWS
		// in exclusive fullscreen the desktop reads as the mode the game switched to: the screen's own is what it read before
		// the switch in this run, else its biggest mode (which may be a driver's super-resolution mode, DSR/VSR, bigger
		// than the panel: only for a run that starts in exclusive fullscreen)
		static FIntPoint SeenDesktop = FIntPoint::ZeroValue;
		if (GS->GetFullscreenMode() != EWindowMode::Fullscreen)
		{
			SeenDesktop = Desktop;
		}
		else if (SeenDesktop.Y > 0)
		{
			Desktop = SeenDesktop;
		}
		else
		{
			for (const FIntPoint& M : DisplayModes())
			{
				if (static_cast<int64>(M.X) * M.Y > static_cast<int64>(Desktop.X) * Desktop.Y)
				{
					Desktop = M;
				}
			}
		}
#endif
		return Desktop;
	}

	FIntPoint DefaultWindowedSize()
	{
		const FIntPoint Desktop = DesktopSize();
		return FIntPoint(Desktop.X * 3 / 4, Desktop.Y * 3 / 4);
	}

	TArray<FIntPoint> WindowSizes(EWindow Mode)
	{
		TArray<FIntPoint> Out;
		Out.Add(FIntPoint::ZeroValue);
#if PLATFORM_DESKTOP && !PLATFORM_MAC
		const FIntPoint Desktop = DesktopSize();
		if (!CanSetWindowSize() || Desktop.X <= 0 || Desktop.Y <= 0)
		{
			return Out;
		}
		const float DesktopAspect = static_cast<float>(Desktop.X) / static_cast<float>(Desktop.Y);
		TArray<FIntPoint> Candidates = DisplayModes();
		if (Mode != EWindow::Exclusive)
		{
			// a window and a borderless output take any size: the common heights at the screen's aspect too (a display
			// that lists no modes, Linux on some drivers)
			for (const int32 H : { 720, 768, 900, 1080, 1200, 1440, 1600, 1800, 2160, 2880 })
			{
				Candidates.Add(FIntPoint(FMath::RoundToInt(H * DesktopAspect * 0.5f) * 2, H));
			}
		}
		TArray<FIntPoint> Sizes;
		for (const FIntPoint& C : Candidates)
		{
			const bool bAspect = C.Y > 0 && FMath::Abs(static_cast<float>(C.X) / static_cast<float>(C.Y) - DesktopAspect) <= 0.02f * DesktopAspect;
			// a window must fit with its frame (smaller both ways); a full screen at most the screen's own, which is 0x0
			const bool bFits = Mode == EWindow::Windowed ? (C.X < Desktop.X && C.Y < Desktop.Y) : (C.X <= Desktop.X && C.Y <= Desktop.Y && C != Desktop);
			if (bAspect && bFits && C.Y >= 720 && !Sizes.ContainsByPredicate([&C](const FIntPoint& S) { return S.Y == C.Y; }))
			{
				Sizes.Add(C);
			}
		}
		Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.Y > B.Y; });
		Out.Append(Sizes);
#endif
		return Out;
	}

	FIntPoint WindowSize()
	{
		// a stored size the screen no longer offers (another monitor) counts as 0x0
		const FIntPoint Size = State().WindowSize;
		return Size.Y > 0 && WindowSizes(WindowMode()).Contains(Size) ? Size : FIntPoint::ZeroValue;
	}

	void SetWindowMode(EWindow Mode)
	{
		if (!CanSetWindowMode() || !WindowModes().Contains(Mode))
		{
			return;
		}
		LyudGraphics::Local::FState& S = State();
		S.Window = static_cast<int32>(Mode);
		// the size picked carries over when the new mode offers it (1080p borderless -> 1080p exclusive), else the default
		if (S.WindowSize.Y > 0 && !WindowSizes(Mode).Contains(S.WindowSize))
		{
			S.WindowSize = FIntPoint::ZeroValue;
		}
		Store();
		ApplyWindow(true);
		UpdateOutputScale();
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
	}

	void SetWindowSize(FIntPoint Size)
	{
		if (!CanSetWindowSize())
		{
			return;
		}
		LyudGraphics::Local::FState& S = State();
		if (S.Window < 0)
		{
			// the first pick stores the mode the engine runs now, so the two stay together
			S.Window = static_cast<int32>(WindowMode());
		}
		S.WindowSize = Size.Y > 0 && WindowSizes(WindowMode()).Contains(Size) ? Size : FIntPoint::ZeroValue;
		Store();
		ApplyWindow(true);
		UpdateOutputScale();
		UpdateScreenPercentage(true);
		UpdateTSRHistory(true);
	}

	FIntPoint WindowPixels()
	{
		return ViewSize();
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

	bool MotionBlur()
	{
		return State().bMotionBlur;
	}

	void SetMotionBlur(bool bOn)
	{
		State().bMotionBlur = bOn;
		Store();
		ApplyMotionBlur();
	}

	int32 Brightness()
	{
		return State().Brightness;
	}

	void SetBrightness(int32 Step)
	{
		State().Brightness = FMath::Clamp(Step, MinBrightness, MaxBrightness);
		Store();
		ApplyBrightness();
	}

	int32 FieldOfView()
	{
		return State().Fov;
	}

	void SetFieldOfView(int32 Degrees)
	{
		State().Fov = Degrees <= 0 ? 0 : FMath::Clamp(Degrees, 60, 120);
		Store();
	}

	float HeroFov(float Own)
	{
		// every frame from the hero's camera: the state is loaded once, Interactive() is a cached flag and two reads
		const int32 Fov = State().Fov;
		return Fov > 0 && Interactive() ? static_cast<float>(Fov) : Own;
	}

	bool NeedsRestart()
	{
		return bGraphicsApplied && StartForestVariants >= 0 && ForestVariants() != StartForestVariants;
	}

	void SetMenuOpen(bool bOpen)
	{
		bMenuOpen = bOpen;
		UpdateFrameCap(false);
	}

	FString Describe()
	{
		const LyudGraphics::Local::FState& S = State();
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
		const IConsoleVariable* Fps = Find(TEXT("t.MaxFPS"));
		const IConsoleVariable* History = Find(TEXT("r.TSR.History.ScreenPercentage"));
		const FIntPoint Out = OutputPixels();
		const FIntPoint Desktop = DesktopSize();
		const FIntPoint Picked = WindowSize();
		const FString Window = FString::Printf(TEXT(" | window %s %s%s, screen %dx%d, dpi %.2f, output %dx%d"), WindowModeName(WindowMode()),
			Picked.Y > 0 ? *FString::Printf(TEXT("%dx%d"), Picked.X, Picked.Y) : TEXT("desktop"), S.Window < 0 ? TEXT(" (engine's)") : TEXT(""),
			Desktop.X, Desktop.Y, WindowDPIScale(), Out.X, Out.Y);
		return FString::Printf(TEXT("preset %d%s [%s] stored %d | render %.0f%% (%s) of %dx%d, tsr history %.0f%%, view distance x%.2f | fps cap %.0f (limit %d, menu %d, background %d, power saving %d, governor %d) vsync %d | detect %d (%s, %d GB) | motion blur %d, brightness %d, fov %d"),
			Preset(), IsAuto() ? TEXT(" auto") : TEXT(""), *FString::Join(Levels, TEXT(" ")), S.bStored ? 1 : 0,
			ScreenPercentage(), S.Resolution > 0 ? *FString::Printf(TEXT("%d%%"), S.Resolution) : TEXT("auto"), Out.X, Out.Y,
			History ? History->GetFloat() : 0.f, ViewDistanceScale(),
			Fps ? Fps->GetFloat() : 0.f, S.FrameLimit, bMenuOpen ? 1 : 0, AppInBackground() ? 1 : 0, S.bPowerSaving ? 1 : 0, GovernorOn() ? 1 : 0,
			S.bVSync ? 1 : 0, Detected, *Gpu, Memory, S.bMotionBlur ? 1 : 0, S.Brightness, S.Fov) + Window;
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
	// what this world's forests lay their trees out with (actors begin after the world's subsystems): the page says when
	// a level change since then waits for the next start. The start-up front end has no forests yet: a change made on its
	// Settings page reaches the town, which is built after it (no "after restart" note there)
	if (!LyudWorld::IsFrontEnd(&InWorld))
	{
		LyudGraphics::Local::StartForestVariants = LyudGraphics::Local::ForestVariants();
	}
	bStarted = true;
}

void ULyudGraphicsSubsystem::Deinitialize()
{
	using namespace LyudGraphics::Local;
	if (bStarted && bWorldIsPIE)
	{
		// Play stopped (or travels to another level, which applies them again): the editor gets its own settings back
		RestoreEditorSnapshot();
		bGraphicsApplied = false;
		bMenuOpen = false;
		LastFpsCap = -1.f;
		LastPercent = -1.f;
		LastHistoryLevel = -1;
		LastHistoryHeight = -1;
	}
	bStarted = false;
	Super::Deinitialize();
}

void ULyudGraphicsSubsystem::Tick(float DeltaTime)
{
	// (UTickableWorldSubsystem::Tick only checks that the subsystem is initialized)
	using namespace LyudGraphics::Local;
	// the window may be resized or the levels changed from the console: the resolution follows; the focus moves the frame cap
	UpdateOutputScale();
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
			// a whole component's draw distance carries its bounds' radius / the scale (LyudDraw::FitInstanced)
			if (C->ComponentHasTag(LyudDraw::FitTag()))
			{
				LyudDraw::FitInstanced(C);
			}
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

namespace LyudGraphics::Local
{
	/** What lyud.Gfx.DistanceFieldAtlasDepth last came to (0: the game holds no value of r.DistanceFields.BrickAtlasMaxSizeZ). */
	int32 LastDFAtlasDepth = 0;

	/**
	 * r.DistanceFields.BrickAtlasMaxSizeZ follows the level's lyud.Gfx.DistanceFieldAtlasDepth. A console variable sink: the
	 * engine calls it on the game thread after any variable changed (a level applied, the editor's levels back after Play),
	 * never per frame otherwise; the engine's variable is looked up only when the value moves.
	 */
	void ApplyDFAtlasDepth()
	{
		const int32 Want = FMath::Max(0, CVarGfxDFAtlasDepth.GetValueOnGameThread());
		if (Want == LastDFAtlasDepth)
		{
			return;
		}
		IConsoleVariable* V = Find(TEXT("r.DistanceFields.BrickAtlasMaxSizeZ"));
		if (!V)
		{
			return;
		}
		LastDFAtlasDepth = Want;
		if (Want > 0)
		{
			// a value from the console or the command line stays theirs
			if (CanSet(V, ECVF_SetByCode) && V->GetInt() != Want)
			{
				V->Set(Want, ECVF_SetByCode);
			}
		}
		else
		{
			V->Unset(ECVF_SetByCode);
		}
	}
}

/** Binds ApplyBeforeFirstFrame to OnPostEngineInit (FCoreDelegates is not safe to touch from a static constructor; in the
 *  editor the module loads later and this runs at once, and ApplyBeforeFirstFrame does nothing there). */
static FDelayedAutoRegisterHelper GLyudGfxAtEngineInit(EDelayedRegisterRunPhase::StartOfEnginePreInit, []()
{
	FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
	{
		if (IsInGameThread() && !IsRunningCommandlet())
		{
			LyudGraphics::ApplyBeforeFirstFrame();
		}
	});
});

static FAutoConsoleVariableSink GLyudGfxDFAtlasSink(FConsoleCommandDelegate::CreateStatic(&LyudGraphics::Local::ApplyDFAtlasDepth));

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

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxWindowCmd(TEXT("lyud.Gfx.Window"),
	TEXT("lyud.Gfx.Window <borderless|windowed|fullscreen>: the window as the Graphics page sets it (fullscreen: exclusive, Windows only). Without an argument lists the modes and resolutions offered."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			for (const LyudGraphics::EWindow Mode : LyudGraphics::WindowModes())
			{
				if (Args[0] == LyudGraphics::WindowModeName(Mode) || Args[0] == FString::FromInt(static_cast<int32>(Mode)))
				{
					LyudGraphics::SetWindowMode(Mode);
				}
			}
		}
		TArray<FString> Modes, Sizes;
		for (const LyudGraphics::EWindow Mode : LyudGraphics::WindowModes())
		{
			Modes.Add(LyudGraphics::WindowModeName(Mode));
		}
		for (const FIntPoint& Size : LyudGraphics::WindowSizes(LyudGraphics::WindowMode()))
		{
			Sizes.Add(Size.Y > 0 ? FString::Printf(TEXT("%dx%d"), Size.X, Size.Y) : FString(TEXT("desktop")));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST window %s (modes: %s; sizes: %s)"), LyudGraphics::WindowModeName(LyudGraphics::WindowMode()),
			*FString::Join(Modes, TEXT(" ")), *FString::Join(Sizes, TEXT(" ")));
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST %s"), *LyudGraphics::Describe());
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxWindowSizeCmd(TEXT("lyud.Gfx.WindowSize"),
	TEXT("lyud.Gfx.WindowSize <desktop | WxH>: the screen resolution as the Graphics page sets it (desktops other than the Mac; only sizes lyud.Gfx.Window lists take)."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetWindowSize(LyudGraphics::Local::ParseSize(Args[0]));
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

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxMotionBlurCmd(TEXT("lyud.Gfx.MotionBlur"),
	TEXT("lyud.Gfx.MotionBlur <0|1>: motion blur off or on (the project's gentle amount) as the Graphics page sets it."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetMotionBlur(FCString::Atoi(*Args[0]) != 0);
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST motion blur %d"), LyudGraphics::MotionBlur() ? 1 : 0);
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxBrightnessCmd(TEXT("lyud.Gfx.Brightness"),
	TEXT("lyud.Gfx.Brightness <-4..4>: brightness as the Graphics page sets it (display gamma 2.2 + 0.1 a step; 0 the default)."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetBrightness(FCString::Atoi(*Args[0]));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST brightness %d (display gamma %.2f)"), LyudGraphics::Brightness(), GEngine ? GEngine->DisplayGamma : 0.f);
	}));

static FAutoConsoleCommandWithArgsAndOutputDevice GLyudGfxFovCmd(TEXT("lyud.Gfx.Fov"),
	TEXT("lyud.Gfx.Fov <0 the hero's own | 60..120>: the hero's horizontal field of view in degrees as the Graphics page sets it."),
	FConsoleCommandWithArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, FOutputDevice&)
	{
		if (Args.Num())
		{
			LyudGraphics::SetFieldOfView(FCString::Atoi(*Args[0]));
		}
		UE_LOG(LogTemp, Warning, TEXT("GFXTEST fov %d"), LyudGraphics::FieldOfView());
	}));

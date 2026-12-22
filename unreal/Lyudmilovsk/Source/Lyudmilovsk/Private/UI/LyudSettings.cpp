#include "UI/LyudSettings.h"

#include "HAL/IConsoleManager.h"
#include "Audio/LyudSoundscape.h"
#include "LyudText.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* SettingsSection = TEXT("Lyudmilovsk.Settings");

	void SettingsSetCVar(const TCHAR* Name, const FString& Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			V->Set(*Value, ECVF_SetByGameSetting);
		}
	}

	const TCHAR* VolumeKeys[] = { TEXT("MasterVolume"), TEXT("AmbienceVolume"), TEXT("MusicVolume"), TEXT("EffectsVolume") };
	// the soundscape's own defaults
	const float VolumeDefaults[] = { 1.f, 1.f, 0.45f, 1.f };

	void SettingsStore(const TCHAR* Key, const FString& Value, bool bFlush = true)
	{
		GConfig->SetString(SettingsSection, Key, *Value, GGameUserSettingsIni);
		if (bFlush)
		{
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}
}

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudSettingsTune
{
	/** An ETune's console variable, its ini key and its default (the variable's own, for when it is not registered). */
	struct FTuneVar
	{
		const TCHAR* CVarName;
		const TCHAR* IniKey;
		float Default;
	};

	const FTuneVar TuneVars[] =
	{
		{ TEXT("lyud.Cruise.Sway"), TEXT("ShipSway"), 0.5f },
		{ TEXT("lyud.Flight.Shake"), TEXT("CabinShake"), 1.f },
		{ TEXT("lyud.Diary.Speed"), TEXT("DiarySpeed"), 1.f },
		{ TEXT("lyud.Bird.HintSeconds"), TEXT("BirdHints"), 12.f },
		{ TEXT("lyud.Sail.Easy"), TEXT("SailHelp"), 1.f },
		{ TEXT("lyud.Camera.Motion"), TEXT("CameraMotion"), 1.f },
	};
	static_assert(static_cast<int32>(UE_ARRAY_COUNT(TuneVars)) == static_cast<int32>(LyudSettings::ETune::Count), "one TuneVars entry per ETune");

	const FTuneVar& TuneVar(LyudSettings::ETune Which)
	{
		return TuneVars[FMath::Clamp(static_cast<int32>(Which), 0, static_cast<int32>(LyudSettings::ETune::Count) - 1)];
	}

	/** Whole numbers as "2" (lyud.Sail.Easy is an int32 variable), the rest as "0.25". */
	FString TuneString(float TuneValue)
	{
		const int32 Whole = FMath::RoundToInt(TuneValue);
		return FMath::IsNearlyEqual(TuneValue, static_cast<float>(Whole)) ? FString::FromInt(Whole) : FString::SanitizeFloat(TuneValue);
	}
}

namespace LyudSettings
{
	void ApplySaved(UWorld*)
	{
		static bool bApplied = false;
		if (bApplied || !GConfig)
		{
			return;
		}
		bApplied = true;
		FString Value;
		if (GConfig->GetString(SettingsSection, TEXT("Language"), Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			SettingsSetCVar(TEXT("lyud.Language"), Value);
			LyudText::Prefetch();      // the saved language's tables on a worker before the first word in it (docs/startup.md finding 5)
		}
		if (GConfig->GetString(SettingsSection, TEXT("Hud"), Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			SettingsSetCVar(TEXT("lyud.Hud"), Value);
		}
		if (GConfig->GetString(SettingsSection, TEXT("SunGlare"), Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			SettingsSetCVar(TEXT("lyud.Sun.Glare"), Value);
		}
		if (GConfig->GetString(SettingsSection, TEXT("Hints"), Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			SettingsSetCVar(TEXT("lyud.Hints"), Value);
		}
		if (GConfig->GetString(SettingsSection, TEXT("HeadSteer"), Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			SettingsSetCVar(TEXT("lyud.Bird.HeadSteer"), Value);
		}
		for (const LyudSettingsTune::FTuneVar& TuneEntry : LyudSettingsTune::TuneVars)
		{
			if (GConfig->GetString(SettingsSection, TuneEntry.IniKey, Value, GGameUserSettingsIni) && !Value.IsEmpty())
			{
				SettingsSetCVar(TuneEntry.CVarName, Value);
			}
		}
	}

	void SetLanguage(const FString& Lang)
	{
		SettingsSetCVar(TEXT("lyud.Language"), Lang);
		LyudText::Reload();
		SettingsStore(TEXT("Language"), Lang);
	}

	bool HudShown()
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Hud"));
		return !V || V->GetInt() != 0;
	}

	void SetHudShown(bool bShow)
	{
		SettingsSetCVar(TEXT("lyud.Hud"), bShow ? TEXT("1") : TEXT("0"));
		SettingsStore(TEXT("Hud"), bShow ? TEXT("1") : TEXT("0"));
	}

	bool SunGlareOn()
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Sun.Glare"));
		return !V || V->GetInt() != 0;
	}

	void SetSunGlareOn(bool bOn)
	{
		SettingsSetCVar(TEXT("lyud.Sun.Glare"), bOn ? TEXT("1") : TEXT("0"));
		SettingsStore(TEXT("SunGlare"), bOn ? TEXT("1") : TEXT("0"));
	}

	bool HintsOn()
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Hints"));
		return !V || V->GetInt() != 0;
	}

	void SetHintsOn(bool bOn)
	{
		SettingsSetCVar(TEXT("lyud.Hints"), bOn ? TEXT("1") : TEXT("0"));
		SettingsStore(TEXT("Hints"), bOn ? TEXT("1") : TEXT("0"));
	}

	bool HeadSteerOn()
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Bird.HeadSteer"));
		return V && V->GetInt() != 0;
	}

	void SetHeadSteerOn(bool bOn)
	{
		SettingsSetCVar(TEXT("lyud.Bird.HeadSteer"), bOn ? TEXT("1") : TEXT("0"));
		SettingsStore(TEXT("HeadSteer"), bOn ? TEXT("1") : TEXT("0"));
	}

	float Tune(ETune Which)
	{
		const LyudSettingsTune::FTuneVar& TuneEntry = LyudSettingsTune::TuneVar(Which);
		const IConsoleVariable* Found = IConsoleManager::Get().FindConsoleVariable(TuneEntry.CVarName);
		return Found ? Found->GetFloat() : TuneEntry.Default;
	}

	void SetTune(ETune Which, float NewValue)
	{
		const LyudSettingsTune::FTuneVar& TuneEntry = LyudSettingsTune::TuneVar(Which);
		const FString Stored = LyudSettingsTune::TuneString(NewValue);
		SettingsSetCVar(TuneEntry.CVarName, Stored);
		SettingsStore(TuneEntry.IniKey, Stored);
	}

	const TArray<float>& TuneSteps(ETune Which)
	{
		// ShipSway, CabinShake, DiarySpeed, BirdHints, SailHelp, CameraMotion
		static const TArray<float> TuneStepLists[] =
		{
			{ 0.f, 0.25f, 0.5f, 0.75f, 1.f },
			{ 0.f, 0.25f, 0.5f, 0.75f, 1.f },
			{ 0.75f, 1.f, 1.5f, 2.f, 3.f },
			{ 4.f, 8.f, 12.f, 30.f, 60.f },
			{ 0.f, 1.f, 2.f },
			{ 0.f, 0.5f, 1.f },
		};
		static_assert(static_cast<int32>(UE_ARRAY_COUNT(TuneStepLists)) == static_cast<int32>(ETune::Count), "one step list per ETune");
		return TuneStepLists[FMath::Clamp(static_cast<int32>(Which), 0, static_cast<int32>(ETune::Count) - 1)];
	}

	void StepTune(ETune Which, int32 Dir)
	{
		const TArray<float>& Options = TuneSteps(Which);
		const float Now = Tune(Which);
		int32 Nearest = 0;
		for (int32 I = 1; I < Options.Num(); ++I)
		{
			if (FMath::Abs(Options[I] - Now) < FMath::Abs(Options[Nearest] - Now))
			{
				Nearest = I;
			}
		}
		const int32 Next = FMath::Clamp(Nearest + Dir, 0, Options.Num() - 1);
		if (Next != Nearest || !FMath::IsNearlyEqual(Options[Next], Now))
		{
			SetTune(Which, Options[Next]);
		}
	}

	float Volume(EVolume Which)
	{
		const int32 I = static_cast<int32>(Which);
		FString Value;
		if (GConfig && GConfig->GetString(SettingsSection, VolumeKeys[I], Value, GGameUserSettingsIni) && !Value.IsEmpty())
		{
			return FMath::Clamp(FCString::Atof(*Value), 0.f, 1.f);
		}
		return VolumeDefaults[I];
	}

	void SetVolume(UWorld* World, EVolume Which, float Value)
	{
		// a slider drag sets it every mouse move: keep it in memory, written to disk by FlushStored (drag end, menu close)
		SettingsStore(VolumeKeys[static_cast<int32>(Which)], FString::SanitizeFloat(FMath::Clamp(Value, 0.f, 1.f)), false);
		ApplyVolumes(World);
		// a tick as it moves, at the new level
		ULyudSoundscapeSubsystem::PlayUI(World, ELyudUISound::Slider, Value);
	}

	void FlushStored()
	{
		if (GConfig)
		{
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	void ApplyVolumes(UWorld* World)
	{
		if (ULyudSoundscapeSubsystem* Sound = World ? ULyudSoundscapeSubsystem::Get(World) : nullptr)
		{
			Sound->SetVolumes(Volume(EVolume::Master), Volume(EVolume::Ambience), Volume(EVolume::Music), Volume(EVolume::Effects));
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLyudVolumeCmd(TEXT("lyud.Settings.Volume"), TEXT("lyud.Settings.Volume master|ambience|music|effects <0..1>: sets and stores a volume as the Settings page does."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		static const TCHAR* Names[] = { TEXT("master"), TEXT("ambience"), TEXT("music"), TEXT("effects") };
		for (int32 I = 0; Args.Num() > 1 && I < 4; ++I)
		{
			if (Args[0] == Names[I])
			{
				LyudSettings::SetVolume(World, static_cast<LyudSettings::EVolume>(I), FCString::Atof(*Args[1]));
				LyudSettings::FlushStored();
				const ULyudSoundscapeSubsystem* S = ULyudSoundscapeSubsystem::Get(World);
				UE_LOG(LogTemp, Warning, TEXT("SETTINGSTEST %s %.2f -> soundscape %.2f %.2f %.2f %.2f"), Names[I], LyudSettings::Volume(static_cast<LyudSettings::EVolume>(I)),
					S ? S->MasterVolume : -1.f, S ? S->AmbienceVolume : -1.f, S ? S->MusicVolume : -1.f, S ? S->EffectsVolume : -1.f);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GLyudLanguageCmd(TEXT("lyud.Settings.Language"), TEXT("lyud.Settings.Language ru|en|ja: switches and stores the language as the Settings page does."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		if (Args.Num())
		{
			LyudSettings::SetLanguage(Args[0]);
		}
	}));

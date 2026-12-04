#pragma once

#include "CoreMinimal.h"

/**
 * The player's settings (the menu's Settings page): the language, the HUD, the sound volumes. Kept per machine, not per save,
 * in GameUserSettings.ini ([Lyudmilovsk.Settings]); applied once when the game starts. Every setting is also a console variable
 * (lyud.Language, lyud.Hud), so -ExecCmds and the console still override them for a run.
 */
namespace LyudSettings
{
	/** Applies what is stored (once per run; later calls do nothing). */
	void ApplySaved(UWorld* World);

	void SetLanguage(const FString& Lang);
	bool HudShown();
	void SetHudShown(bool bShow);
	/** The sun's glare, blinks and afterimages (lyud.Sun.Glare; off for players sensitive to flashes). */
	bool SunGlareOn();
	void SetSunGlareOn(bool bOn);
	/** Flying as a bird, tilting the head in AirPods banks the bird (lyud.Bird.HeadSteer; Mac only: FHeadTracker). */
	bool HeadSteerOn();
	void SetHeadSteerOn(bool bOn);
	/** The view's sway aboard the motor ship and its shake in the descent craft's cabin (lyud.Cruise.Sway, lyud.Flight.Shake;
	 *  off for players who get motion sick). */
	bool ViewShakeOn();
	void SetViewShakeOn(bool bOn);

	/** The sound volumes 0..1 (ULyudSoundscapeSubsystem::SetVolumes), stored and handed to every new world's soundscape. */
	enum class EVolume : uint8 { Master, Ambience, Music, Effects, Count };
	float Volume(EVolume Which);
	/** Sets and applies a volume; it reaches the ini on disk with the next FlushStored (or any other setting's change). */
	void SetVolume(UWorld* World, EVolume Which, float Value);
	/** Writes the stored settings to GameUserSettings.ini now. */
	void FlushStored();
	/** Gives World's soundscape the stored volumes (every level start). */
	void ApplyVolumes(UWorld* World);
}

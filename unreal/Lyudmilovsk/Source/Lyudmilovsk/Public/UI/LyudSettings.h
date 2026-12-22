#pragma once

#include "CoreMinimal.h"

/**
 * The player's settings (the menu's Settings page): the language, the HUD, the sound volumes. Kept per machine, not per save,
 * in GameUserSettings.ini ([Lyudmilovsk.Settings]); applied once when the game starts. Every setting is also a console variable
 * (lyud.Language, lyud.Hud, lyud.Cruise.Sway, ...), so -ExecCmds and the console still override them for a run.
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
	/** The first-use hints on the HUD (lyud.Hints; ULyudGameScreen: each key once, when it first helps). */
	bool HintsOn();
	void SetHintsOn(bool bOn);
	/** Flying as a bird, tilting the head in AirPods banks the bird (lyud.Bird.HeadSteer; Mac only: FHeadTracker). */
	bool HeadSteerOn();
	void SetHeadSteerOn(bool bOn);

	/**
	 * Comfort and play: console variables the Settings page steps through a few values of, stored like the toggles.
	 * ShipSway lyud.Cruise.Sway (the view's roll aboard the motor ship), CabinShake lyud.Flight.Shake (the spacecraft cabin),
	 * DiarySpeed lyud.Diary.Speed (taking the diary out and opening it), BirdHints lyud.Bird.HintSeconds (the bird's controls
	 * on screen), SailHelp lyud.Sail.Easy (help at the dinghy's helm 0..2), CameraMotion lyud.Camera.Motion (every bob, dip and
	 * sway of the view: 1 full, 0.5 reduced, 0 off; LyudMotion::CameraMotion).
	 */
	enum class ETune : uint8 { ShipSway, CabinShake, DiarySpeed, BirdHints, SailHelp, CameraMotion, Count };
	/** The variable's value now (its default if it is not registered). */
	float Tune(ETune Which);
	/** Sets, applies and stores the value. */
	void SetTune(ETune Which, float Value);
	/** The values the page steps through, ascending, the variable's default among them. */
	const TArray<float>& TuneSteps(ETune Which);
	/** Steps the value Dir places up or down TuneSteps (from the nearest one), stopping at the ends. */
	void StepTune(ETune Which, int32 Dir);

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

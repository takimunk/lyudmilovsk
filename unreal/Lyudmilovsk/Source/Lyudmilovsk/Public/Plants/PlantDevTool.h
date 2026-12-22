#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "PlantDevTool.generated.h"

class AProceduralPlant;
class SWidget;

/**
 * Developer mode, in play: F7 (fn+F7 on a Mac keyboard) opens a panel over the game. The world: the
 * calendar's date, time of day and time speed (UGameCalendar; plants, sky and sun, starlings and grass
 * all follow it). The weather: presets, weather types, phenomena forced on top (aurora, halo, snow, sea
 * ice...), values, and Auto to hand it back to the simulation (PlantDevWeather.cpp). A tree (the one in view, or step through them): its age, day of the year, how fast
 * each runs, species, seed, the far-away summary. Overrides live on the tree (DevAge / DevDay) and are
 * not saved. F7 is not consumed, and the game keeps its keyboard while the panel is open. Each section
 * folds by its title. H shows the game's keys, in any mode (SLyudKeysCard: reworded on a language switch, the F7 line only in
 * developer mode; F10 opens the menu in the editor, where Esc stops play).
 */
UCLASS(NotPlaceable)
class LYUDMILOVSK_API APlantDevTool : public AActor
{
	GENERATED_BODY()

public:
	APlantDevTool();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void Toggle();
	void ToggleHelp();
	/** Puts the keys card up (the game menu's "Keys"); nothing if it is up already. */
	static void ShowHelp(UWorld* World);
	void SelectInView();
	void Step(int32 Delta);
	AProceduralPlant* Selected() const { return Plant.Get(); }
	TSharedPtr<SWidget> GetPanel() const { return Panel; }
	TSharedPtr<SWidget> GetHelp() const { return Help; }

	/** Years per second added to the selected tree's age, and days per second to its day of the year. */
	float AgeSpeed = 0.f;
	float DaySpeed = 0.f;

	/** The weather the panel forced: a preset's name, "regime:<type>", "values", or empty for the live weather. */
	FString WeatherChoice;
	/** The panel's tab (0 World: date, weather, trees; then Teleport, Quests, Pocket, Birds, Actions: Private/Dev/LyudDevPanel.cpp). */
	int32 Tab = 0;
	/** The Pocket tab lists only what is held. */
	bool bPocketHeldOnly = false;
	/** Builds the panel again on the next tick (new teleport points, a bookmark); the tab stays. */
	void Rebuild() { bRebuild = true; }

	/** Which sections are unfolded (kept while the panel is closed and opened again). */
	bool bWorldOpen = true;
	bool bWeatherOpen = true;
	bool bTreesOpen = false;

private:
	bool TryBindInput();
	void Open();
	void Close();
	TArray<AProceduralPlant*> PlantsByDistance() const;

	TWeakObjectPtr<AProceduralPlant> Plant;
	TSharedPtr<SWidget> Panel;
	TSharedPtr<SWidget> Help;
	bool bBound = false;
	bool bRebuild = false;
};

/** Spawns the plants developer tool into every game world. */
UCLASS()
class LYUDMILOVSK_API UPlantDevSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
};

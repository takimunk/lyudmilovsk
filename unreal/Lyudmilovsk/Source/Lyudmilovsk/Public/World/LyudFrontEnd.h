#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LyudFrontEnd.generated.h"

class UWorld;

/**
 * The start-up front end (docs/startup.md, finding 1). When saves exist at the start of a packaged or standalone game,
 * the first world is the engine's empty /Engine/Maps/Entry with the main menu over black, and the town map is opened
 * once, after New game, Continue or Load. Without it a returning player waits for the town twice.
 *
 * lyud.FrontEnd 0 (or -LyudNoFrontEnd) turns it off: the menu over the built town, as before. It never runs in the
 * editor or PIE, in commandlets, unattended or offscreen runs, without rendering, with -LyudBench, or when a map is given
 * on the command line.
 *
 * Every town system is a ULyudTownSubsystem / ULyudTownTickableSubsystem, and those are not created on the front end's
 * world at all. Kept there: the menu (ULyudGameMenuSubsystem), the calendar and the graphics settings.
 */
namespace LyudWorld
{
	/** The front end's map (ships with the engine, no asset of ours). */
	inline constexpr const TCHAR* FrontEndMap = TEXT("/Engine/Maps/Entry");

	/** Called once from ULyudSaveSubsystem::Initialize, before the first map opens: true if the front end was switched on
	 *  (the game's default map and game mode now point at the front end's until RestoreDefaults). */
	LYUDMILOVSK_API bool StartFrontEnd(bool bHasSaves);
	/** The town's map, as the project's settings name it (the long package name); empty when the front end is off. */
	LYUDMILOVSK_API const FString& TownMap();
	/** Puts the project's default map and game mode back (the front end's world has its game mode by then). */
	LYUDMILOVSK_API void RestoreDefaults();
	/** The front end is over: the first other world has begun play. */
	LYUDMILOVSK_API void EndFrontEnd();

	/** True for the front end's world: nothing of the town may build or run in it. */
	LYUDMILOVSK_API bool IsFrontEnd(const UWorld* World);
	/** IsFrontEnd for a subsystem's Outer (ShouldCreateSubsystem). */
	LYUDMILOVSK_API bool IsFrontEndOuter(const UObject* Outer);
	/** The opposite, for guards that read better this way round. */
	inline bool IsGameWorld(const UWorld& World) { return !IsFrontEnd(&World); }
}

/** A world subsystem of the town: not created on the front end's world (LyudWorld::IsFrontEnd). */
UCLASS(Abstract)
class LYUDMILOVSK_API ULyudTownSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
};

/** A tickable world subsystem of the town: not created on the front end's world (LyudWorld::IsFrontEnd). */
UCLASS(Abstract)
class LYUDMILOVSK_API ULyudTownTickableSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
};

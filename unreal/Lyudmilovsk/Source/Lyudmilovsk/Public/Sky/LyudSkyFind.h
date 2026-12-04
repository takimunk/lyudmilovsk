#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Sky/LyudSky.h"

/** Finding the level's sky actor. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudSkyFind
{
	/** The world's first ALyudSky, or null. */
	inline ALyudSky* FirstSky(UWorld* World)
	{
		TActorIterator<ALyudSky> It(World);
		return It ? *It : nullptr;
	}
}

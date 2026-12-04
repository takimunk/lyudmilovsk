#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"

/** Settings shared by code-built components. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudPrimitive
{
	/** A small part that moves every frame and nothing touches (kites, windsock tails, rods, boat parts): no collision,
	 *  no overlaps, no navigation, and out of the Lumen scene and distance fields (the perf checklist). */
	inline void MovingNoLumen(UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetMobility(EComponentMobility::Movable);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetCanEverAffectNavigation(false);
	}
}

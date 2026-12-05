#pragma once

#include "CoreMinimal.h"

/** The tower stations' sides (LyudStationBuild, LyudStationFurnish). A named namespace, so unity builds never see two
 *  helpers of one name. */
namespace LyudStationSides
{
	/** Side K of the tower: its outward direction (core frame). */
	inline FVector SideOut(int32 K) { return FRotator(0.f, (K & 3) * 90.f, 0.f).Vector(); }

	/** The corner between side K and side K+1 (counterclockwise), at distance R on both axes. */
	inline FVector CornerAt(int32 K, float R, float Z) { return (SideOut(K) + SideOut(K + 1)) * R + FVector(0, 0, Z); }
}

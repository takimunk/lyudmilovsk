#pragma once

#include "CoreMinimal.h"

/** Between the plain-C++ sims' metres (their own V3s, with X, Y, Z) and Unreal's centimetres. A named namespace, so unity
 *  builds never see two helpers of one name. */
namespace LyudSimUnits
{
	/** A sim position (metres) in Unreal's centimetres. */
	template <typename TV3>
	inline FVector ToUE(const TV3& V)
	{
		return FVector(V.X, V.Y, V.Z) * 100.0;
	}

	/** An Unreal position (centimetres) in the sim's metres, as the sim's V3 (named at the call: FromUE<V3>(..)). */
	template <typename TV3>
	inline TV3 FromUE(const FVector& V)
	{
		return TV3((float)V.X * 0.01f, (float)V.Y * 0.01f, (float)V.Z * 0.01f);
	}
}

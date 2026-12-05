#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"

/**
 * Draw distances for the small things the code puts into the world at run time (furniture and dressing in rooms, street
 * props, the odd sign or towel). Without one a component is visibility-tested every frame and, when in the frustum, drawn
 * with its shadow views from across the map; the benchmarks found the frame bound by the render thread, so every one that
 * is not drawn counts. The distance follows the thing's own bounding sphere and is set once, at spawn, before the
 * component is registered (UPrimitiveComponent::SetCullDistance, which keeps LDMaxDrawDistance and the cached distance in
 * step); nothing here runs per frame.
 *
 * The engine multiplies every draw distance by r.ViewDistanceScale (DefaultScalability.ini, View distance: Low 0.4,
 * Medium 0.6, High 0.8, Epic 1). The numbers are chosen so that Low still looks right:
 *
 * | Kind     | Rule                         | Epic      | Low       |
 * |----------|------------------------------|-----------|-----------|
 * | Interior | 25 x radius, 40..80 m        | 40..80 m  | 16..32 m  |
 * | Prop     | 120 x radius, 150..250 m     | 150..250 m| 60..100 m |
 *
 * Something with a radius over LargeCm (a truck, a pavilion, a building's shell) is never culled by these rules: it
 * returns 0, which leaves the component without a draw distance, as it was.
 */
namespace LyudDraw
{
	/** Above this bounding radius (cm) a thing is large: seen from far and never given a draw distance here. */
	constexpr float LargeCm = 300.f;

	/** A thing's bounding radius in the world: its mesh's sphere times the largest scale it is placed with. */
	inline float RadiusCm(const UStaticMesh* Mesh, float Scale = 1.f)
	{
		return Mesh ? (float)Mesh->GetBounds().SphereRadius * FMath::Abs(Scale) : 0.f;
	}

	/** Inside a room (furniture, a dressing set, a cup): nobody sees it through a window from beyond the street. Rooms are
	 *  never culled whole by size, since their sets are small by design; a big set simply gets the longest distance. */
	inline float InteriorCm(float Radius)
	{
		return FMath::Clamp(Radius * 25.f, 4000.f, 8000.f);
	}

	/** Out of doors (a sign, a bench, a lounger, a towel on the sand): a bench goes at 150 m, a sign on a post at about
	 *  200 m; a large thing gets 0 (no draw distance). */
	inline float PropCm(float Radius)
	{
		return Radius > LargeCm ? 0.f : FMath::Clamp(Radius * 120.f, 15000.f, 25000.f);
	}

	/** Gives C the distance, or leaves it without one when Cm is 0. Call once, before RegisterComponent. */
	inline void Apply(UPrimitiveComponent* C, float Cm)
	{
		if (C && Cm > 0.f)
		{
			C->SetCullDistance(Cm);
		}
	}
}

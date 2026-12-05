#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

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

	/** The tag FitInstanced leaves on a component, so that a change of r.ViewDistanceScale fits it again
	 *  (ULyudGraphicsSubsystem::ResendQueued). */
	inline FName FitTag()
	{
		static const FName Tag(TEXT("LyudFitCull"));
		return Tag;
	}

	/** r.ViewDistanceScale now (looked up once; never below 0.1). */
	inline float ViewScale()
	{
		static IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
		return Var ? FMath::Max(0.1f, Var->GetFloat()) : 1.f;
	}

	/**
	 * An instanced component's own draw distance from its instances' end cull distance, so that the render thread drops the
	 * whole component (frustum test, occlusion query, draw commands, shadow views) once every instance is beyond its cull,
	 * instead of handing the GPU a draw whose instances all cull. Without it a forest's kind or a grass patch costs
	 * visibility work every frame from anywhere on the map: the instance cull happens only after the CPU's per-primitive
	 * work (docs/graphics.md, "Whole instanced components").
	 *
	 * The engine culls a primitive by the distance from the view to its bounds' centre, against its draw distance x
	 * r.ViewDistanceScale; an instance at the edge of the bounds is up to the bounds' radius nearer. So the distance is the
	 * end cull plus the radius / the scale: the component goes exactly when its nearest possible instance does. A
	 * component without instances is left as it is; one without an end cull (0) is left as it is unless it was fitted
	 * before, then its distance is taken off. Call after the instances are in (the bounds
	 * follow them) and after any SetCullDistances; it moves only the draw distance (no render state is made again), and
	 * the graphics subsystem fits every tagged component again when the scale changes. Never per frame.
	 */
	inline void FitInstanced(UInstancedStaticMeshComponent* C)
	{
		if (!C)
		{
			return;
		}
		if (C->InstanceEndCullDistance <= 0)
		{
			// a fitted component whose instances lost their end cull (a forest at lyud.Bench.ForestCullM 0, a level without
			// one): its old fitted distance would now hide instances that draw at any range, so it gets none
			if (C->ComponentHasTag(FitTag()) && C->CachedMaxDrawDistance > 0.f)
			{
				C->LDMaxDrawDistance = 0.f;
				C->SetCachedMaxDrawDistance(0.f);
			}
			return;
		}
		if (C->GetInstanceCount() == 0)
		{
			return;
		}
		C->ComponentTags.AddUnique(FitTag());
		const float Radius = (float)C->CalcBounds(C->GetComponentTransform()).SphereRadius;
		const float Cm = FMath::CeilToFloat((float)C->InstanceEndCullDistance + Radius / ViewScale());
		if (!FMath::IsNearlyEqual(Cm, C->CachedMaxDrawDistance, 1.f))
		{
			// both by hand: SetCullDistance keeps a smaller cached distance someone set before (a raw SetCachedMaxDrawDistance
			// at spawn), which on a component spread over a town hid it whenever the town's middle was far
			C->LDMaxDrawDistance = Cm;
			C->SetCachedMaxDrawDistance(Cm);
		}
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

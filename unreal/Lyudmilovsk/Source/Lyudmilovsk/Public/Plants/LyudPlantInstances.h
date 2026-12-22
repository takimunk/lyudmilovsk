#pragma once

#include "CoreMinimal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "LyudPlantInstances.generated.h"

/**
 * The plants' instanced meshes, with a say in their motion vectors (lyud.Plants.WindVelocity, graphics levels: Foliage).
 *
 * A primitive whose material has a world position offset (the wind) is drawn into the velocity pass every frame, so
 * that temporal upscaling (TSR) can follow the sway: every grass patch and forest floor kind round the camera, and every
 * tree kind whose tile is within the wind's reach. Without it the swaying leaves and blades keep their place in the
 * velocity buffer (a faint smear on their few centimetres of sway at a low resolution) and the pass draws only what
 * really moves. The engine reads SupportsWorldPositionOffsetVelocity when it makes a component's render state; a change
 * of the knob makes the plants' render states again, once.
 *
 * lyud.Plants.WindVelocity: 2 trees, grass and floor write their sway's velocity (as before); 1 the trees only; 0 none.
 */
UCLASS()
class LYUDMILOVSK_API ULyudHerbInstances : public UHierarchicalInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	/** Grass patches (AProceduralGrass) and forest floor kinds (AForestFloor): velocity for their wind at 2. */
	virtual bool SupportsWorldPositionOffsetVelocity() const override;
};

UCLASS()
class LYUDMILOVSK_API ULyudTreeInstances : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	/** Forest tree kinds (AProceduralForest): velocity for their wind at 1 and 2. */
	virtual bool SupportsWorldPositionOffsetVelocity() const override;
};

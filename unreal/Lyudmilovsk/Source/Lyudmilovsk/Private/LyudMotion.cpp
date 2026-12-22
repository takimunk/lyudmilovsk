#include "LyudMotion.h"

#include "Components/SkeletalMeshComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarAnimSmooth(TEXT("lyud.Anim.Smooth"), 1,
	TEXT("1: people, animals and birds follow their simulations smoothly (rounded corners, eased starts, stops and turns, steps ")
	TEXT("as long as the speed asks, clips that melt into each other). 0: as before, set straight onto the simulation (comparisons)."));

bool LyudMotion::Smooth()
{
	return CVarAnimSmooth.GetValueOnAnyThread() != 0;
}

static TAutoConsoleVariable<float> CVarAnimRateScale(TEXT("lyud.Anim.RateScale"), 1.f,
	TEXT("Scalability (View distance): the distances out to which people's, cats' and dogs' skeletons are posed every frame ")
	TEXT("(and every second frame), as a share of the townsfolk's ~20 m (~45 m). 1: the townsfolk by distance, the named ")
	TEXT("people and the animals every frame; below 1 all of them by the scaled distances (0.5 at Low). Looks only: where ")
	TEXT("a body stands and what it does come from its simulation, not its pose."),
	ECVF_Scalability);

float LyudMotion::AnimRateScale()
{
	return FMath::Clamp(CVarAnimRateScale.GetValueOnGameThread(), 0.1f, 1.f);
}

static TAutoConsoleVariable<int32> CVarAnimInterpRate(TEXT("lyud.Anim.InterpRate"), 4,
	TEXT("Scalability (View distance): a body posed every Nth frame by the update-rate bands (lyud.Anim.RateScale) has the ")
	TEXT("frames between interpolated while N is below this (the engine's MaxEvalRateForInterpolation). 4: every band ")
	TEXT("(every second and every third frame) interpolated, as always; 3: the every-third band (people past ~22 m at Low) ")
	TEXT("holds its pose between evaluations, so those frames cost no bone refresh, no moved eyes and props and no bone ")
	TEXT("upload. Taken with lyud.Anim.RateScale (a body made, or a change of that scale)."),
	ECVF_Scalability);

int32 LyudMotion::AnimInterpRate()
{
	return FMath::Clamp(CVarAnimInterpRate.GetValueOnGameThread(), 1, 8);
}

void LyudMotion::ApplyAnimRate(USkeletalMeshComponent* Mesh, bool bAlways)
{
	if (!Mesh)
	{
		return;
	}
	const float Scale = AnimRateScale();
	const bool bByDistance = bAlways || Scale < 0.999f;
	if (!bByDistance && !Mesh->bEnableUpdateRateOptimizations)
	{
		return;             // the named and the animals at High and up: every frame, as they always were
	}
	Mesh->bEnableUpdateRateOptimizations = true;
	FAnimUpdateRateParameters* Rate = Mesh->AnimUpdateRateParams;
	if (bAlways && !Smooth())
	{
		return;             // lyud.Anim.Smooth 0: the engine's own bands (the comparison runs)
	}
	if (!Rate)
	{
		return;
	}
	if (!bByDistance)
	{
		// a body that a lower level stepped down: every frame again (bands no body this size reaches within any draw distance)
		Rate->BaseVisibleDistanceFactorThesholds = { 1e-5f, 5e-6f };
		return;
	}
	// the bands are screen sizes (larger is nearer): the townsfolk's 0.05 (~20 m) and 0.022 (~45 m) over the scale
	// (the engine's own drop to every third frame from ~8 m: a street of people moving in jerks)
	Rate->BaseVisibleDistanceFactorThesholds = { 0.05f / Scale, 0.022f / Scale };
	Rate->MaxEvalRateForInterpolation = AnimInterpRate();
}

static TAutoConsoleVariable<float> CVarCameraMotion(TEXT("lyud.Camera.Motion"), 1.f,
	TEXT("Settings > Comfort > Camera motion: 1 full, 0.5 reduced, 0 off. Scales every bob, dip, sway and shake of the player's ")
	TEXT("view (steps, landings, rungs, skates, the dinghy's heel, the ship's roll, the cabin's shake); not the eases onto a thing."));

float LyudMotion::CameraMotion()
{
	return FMath::Clamp(CVarCameraMotion.GetValueOnGameThread(), 0.f, 1.f);
}

#pragma once

#include "CoreMinimal.h"
#include "HeroReachComponent.h"
#include "UObject/StrongObjectPtr.h"

class AHeroCharacter;
class AStaticMeshActor;
class UStaticMesh;
class UWorld;

/**
 * Where a thing held before the hero in both hands is this frame, and the two hands on it. Every position is in the look
 * frame FLyudHeldProp::LookFrame gives (forward, right, up from the eyes, turned with the look's yaw and its pitch held to
 * -45..20: the reach component's override frame with PitchFollow 1), so the prop and the palms never part however fast the
 * view turns.
 */
struct FLyudHeldPropPose
{
	/** The prop's own frame (its mesh's origin and axes) in the look frame. */
	FTransform Prop = FTransform::Identity;
	/** The right hand (the reach component's override hold): Pos, FingerDir, PalmNormal in the look frame; Curl, BlendTime. */
	FHeroHoldPose Right;
	/** The left hand (the left hold), as Right; bLeft false leaves the left arm to the animation. */
	FHeroHoldPose Left;
	bool bLeft = true;
	/** The prop is drawn (false: only the hands, the prop hidden: a thing already before the eye, out of the view anyway). */
	bool bShowProp = true;
};

/**
 * One of the townsfolk's props (/Game/Characters/Humans/Props/SM_Prop_<name>, blender/humans/props.py) in the hero's own
 * hands while something he does is up: the film camera raised to the eye, a library book read anywhere, the guitar played.
 * Hold() every frame while it is wanted (the right hand's override hold and the left hold, both named Owner, the fingers
 * closing on Shape); Release() on every way out, which lets go of both hands and hides the prop; Destroy() when the owner
 * goes (Deinitialize), which also takes the prop's actor away. The mesh is loaded in the background (ULyudPrefetch) the
 * first time it is asked for: until then only the hands move. One actor per holder, made the first time and hidden and
 * shown after, so nothing is spawned or allocated on a raise or a lower, nor per frame; the prop is a movable static mesh
 * out of the distance fields, Lumen and ray tracing, casting no shadow (it moves every frame).
 */
class LYUDMILOVSK_API FLyudHeldProp
{
public:
	/** Path: the mesh's object path ("/Game/Characters/Humans/Props/SM_Prop_camera.SM_Prop_camera"). Shape: what the
	 *  fingers close on, in the prop's own frame (cm). */
	FLyudHeldProp(const TCHAR* InPath, const FReachShape& InShape) : Path(InPath), Shape(InShape) {}

	void Hold(AHeroCharacter* Hero, const FLyudHeldPropPose& Pose, const UObject* Owner, EHeroHoldPriority Priority);
	/** Both hands let go (only Owner's holds) and the prop is hidden until the next Hold; nothing happens when nothing is held. */
	void Release(UWorld* World, const UObject* Owner);
	/** Release, then the prop's actor is destroyed and the mesh let go: for the owner's Deinitialize. */
	void Destroy(UWorld* World, const UObject* Owner);
	bool IsHeld() const { return bHeld; }

	/** The frame FLyudHeldPropPose is in, this frame. */
	static FTransform LookFrame(const AHeroCharacter* Hero);
	/** A palm frame's orientation (X the fingers, Z out of the palm) made square from two rough directions. */
	static void Square(FHeroHoldPose& Hand, const FVector& Fingers, const FVector& OutOfPalm);

private:
	const TCHAR* Path;
	FReachShape Shape;
	TWeakObjectPtr<AStaticMeshActor> Actor;
	bool bHeld = false;
	/** Held strongly once loaded: the prop is put away between holds, and a weak pointer would let it be collected. */
	TStrongObjectPtr<UStaticMesh> Mesh;
	/** The mesh is not there (an asset not imported): the hands hold nothing visible, and the load is not tried again. */
	bool bMissing = false;
};

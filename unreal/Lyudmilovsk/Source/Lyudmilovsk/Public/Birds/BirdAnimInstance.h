#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"
#include "BirdAnimInstance.generated.h"

class UAnimSequence;

/** One clip playing on a bird: where it is, how fast it goes, how much of the pose it is. */
USTRUCT()
struct FBirdClipLayer
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Seq;
	double Time = 0.0;
	float Rate = 1.f;
	float Weight = 0.f;
	/** Weight it is heading to, and how fast (per second). */
	float Target = 0.f;
	float FadeSpeed = 8.f;
	bool bLoop = true;
	FName Clip;
};

/** What the head should do this frame (component space, cm). */
USTRUCT()
struct FBirdLook
{
	GENERATED_BODY()

	FVector Target = FVector::ZeroVector;
	float Weight = 0.f;
	/** Extra roll of the head (one eye on the thing), degrees. */
	float Tilt = 0.f;
	/** 0..1: the neck raised and stretched, the head drawn up and back over the body (a bird looking down at its own
	 *  breast or round at its wing). */
	float NeckLift = 0.f;
	/** Where a fully lifted neck puts the head, from where the clip has it (component space, cm). */
	FVector NeckReach = FVector::ZeroVector;
	/** Worn from its own eye: the head turns exactly to the target, as far as a bird's neck goes, the neck taking more. */
	bool bDirect = false;
};

/** The feet closed round a branch (component space, cm): a point on its axis, its direction, its radius. */
USTRUCT()
struct FBirdGrip
{
	GENERATED_BODY()

	float Weight = 0.f;
	FVector Centre = FVector::ZeroVector;
	FVector Axis = FVector::YAxisVector;
	float Radius = 1.f;
};

/** The player's wings set directly each frame (ABirdActor::SetWingPose), instead of from the clips. */
USTRUCT()
struct FBirdWingPose
{
	GENERATED_BODY()

	/** 0..1 how much of the wings, tail and legs this pose drives (fades in and out). */
	float Weight = 0.f;
	float SpreadL = 1.f, SpreadR = 1.f;   // 0 folded on the back .. 1 spread (the bind pose)
	float StrokeL = 0.f, StrokeR = 0.f;   // phase 0..1, 0..0.5 the downstroke (0 = top)
	float StrokeAmp = 0.f;                // 0 gliding .. 1 a full beat
	/** TailFan: 1 fanned right out .. 0 as the bind pose .. below 0 closed tighter (a dive). */
	float Flare = 0.f, TailFan = 0.f, LegsDown = 0.f;
	/** 0..1, in the air: a part-folded wing is held out to the side in the wing's own plane (swept back, a falcon's "M"),
	 *  not hung down the flank on the way to the standing bird's fold. */
	float Level = 0.f;
	/** First person: the wings swept forward (degrees) and drooped (radians), added at the shoulder. */
	float SweepDeg = 0.f, DroopRad = 0.f;
};

/**
 * Plays a bird's clips without an anim graph (like the hero's): a few layers cross-faded by weight, then the neck and
 * head turned toward a look target in component space, split between the two bones, within the species' reach.
 * ABirdActor drives it; the layers live here and are copied to the worker thread each frame.
 */
USTRUCT()
struct FBirdAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FBirdAnimProxy() = default;
	FBirdAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
	void ApplyWingsLocal(FCompactPose& Pose);
	void ApplyWingsCS(FCSPose<FCompactPose>& CS) const;
	void ApplyGrip(FCSPose<FCompactPose>& CS) const;
	/** Samples FoldSeq's and TuckSeq's first frames into FoldLocal / TuckLocal when the clips or the bones changed. */
	void RefreshRest(const FCompactPose& Pose);
	/** The weather's and the water's pose (local): the torso puffed, the wings pressed to the fold, the legs tucked. */
	void ApplyRestLocal(FCompactPose& Pose);

	TArray<FBirdClipLayer, TInlineAllocator<4>> Layers;
	FBirdLook Look;
	/** Body roll / tail twist added on top (player flight), degrees. */
	float BankDeg = 0.f;
	float TailPitchDeg = 0.f;
	/** Length of the outermost tail feathers (a female swallow's shorter streamers). */
	float StreamerScale = 1.f;
	FBirdWingPose Wings;
	FBirdGrip Grip;
	/** 0..1, eased by the actor: fluffed up (the torso's feathers puffed out), the head drawn down into the shoulders and
	 *  the wings pressed to the fold (rain, cold), and the legs tucked up under a bird afloat. */
	float Puff = 0.f;
	float Duck = 0.f;
	float Swim = 0.f;
	/** How far the whole pose sits below the actor (mesh units, cm): a bird afloat down to its water line, bobbing. */
	float Sink = 0.f;
	/** Where the folded wings and the lowered legs come from (Idle) and the tucked legs (Glide), sampled at 0. */
	UAnimSequence* FoldSeq = nullptr;
	UAnimSequence* TuckSeq = nullptr;
	/** FoldSeq's and TuckSeq's first frames, local per compact bone: sampled again only when the clips or the bone container
	 *  (a LOD change) change, not on every evaluation. Compared by address only. */
	TArray<FTransform> FoldLocal, TuckLocal;
	const FBoneContainer* RestFor = nullptr;
	uint16 RestSerial = 0;
	const UAnimSequence* RestFold = nullptr;
	const UAnimSequence* RestTuck = nullptr;
	/** Looked up with the rest poses (compact indices): the wing bones the weather presses to the fold, the leg bones a bird
	 *  afloat tucks, the torso and the bones hung on it (ApplyRestLocal runs on every standing body in the frost). */
	TArray<int32> PressBones, TuckBones, BodyKids;
	int32 BodyBone = INDEX_NONE;
	FVector BodyCentre = FVector::ZeroVector;   // the torso's middle in the body bone's space (the puff swells round it)

	/** The bones the wings, the tail, the feet and the head work on (body, neck, head, tail, then each side's arm, primaries,
	 *  secondaries, legs, toe tips and tail feathers) as compact pose indices, worked out once per bone container (its serial
	 *  number changes with the LOD's bones): a flying bird otherwise made ~150 names and bone lookups per evaluation. */
	static constexpr int32 SideBones = 55;
	static constexpr int32 NumCachedBones = 4 + 2 * SideBones;
	int32 BoneIdx[NumCachedBones] = {};
	const FBoneContainer* BonesFor = nullptr;
	uint16 BonesSerial = 0;
	void CacheBoneIndices(const FBoneContainer& Bones);
	FCompactPoseBoneIndex Bone(int32 I) const { return FCompactPoseBoneIndex(BoneIdx[I]); }
};

UCLASS(Transient, NotBlueprintable)
class LYUDMILOVSK_API UBirdAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Fades every layer but Clip out and Clip in over BlendTime; Rate is clip seconds per second. */
	void Play(FName Clip, UAnimSequence* Seq, float Rate, bool bLoop, float BlendTime = 0.15f, bool bRestart = true);
	/** Sets a layer's weight target without touching the others (flight mixes: Flap + Glide + Bound). */
	void Mix(FName Clip, UAnimSequence* Seq, float Weight, float Rate, float BlendTime = 0.2f);
	void SetRate(FName Clip, float Rate);
	/** The leading layer's clip and how far through it (0..1); 1 when a one-shot has played out. */
	FName LeadClip() const;
	float LeadProgress() const;

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UPROPERTY(Transient) TArray<FBirdClipLayer> Layers;
	FBirdLook Look;
	float BankDeg = 0.f;
	float TailPitchDeg = 0.f;
	float StreamerScale = 1.f;
	FBirdWingPose Wings;
	FBirdGrip Grip;
	float Puff = 0.f;
	float Duck = 0.f;
	float Swim = 0.f;
	float Sink = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> FoldSeq;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> TuckSeq;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FBirdAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
};

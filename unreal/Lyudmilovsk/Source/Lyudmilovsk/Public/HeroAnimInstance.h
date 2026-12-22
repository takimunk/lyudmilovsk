#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "HandReach.h"
#include "Bikes/LyudBikeRider.h"
#include "HeroAnimInstance.generated.h"

class UAnimSequence;

/** What the hero's body is doing this frame (copied to the worker thread). */
USTRUCT()
struct FHeroBodyState
{
	GENERATED_BODY()

	/** Ground speed, cm/s. */
	float Speed = 0.f;
	/** Direction of travel relative to the body, degrees (0 ahead, 90 right, +-180 back). */
	float MoveAngle = 0.f;
	/** Look relative to the body: yaw (right +) and pitch (up +), degrees. */
	float LookYaw = 0.f;
	float LookPitch = 0.f;
	/** Ground covered, cm (drives the locomotion clips, so feet don't slip). */
	double Distance = 0.0;
	double IdleTime = 0.0;
	/** 0 standing, 1 in a deep crouch (HandReach::ApplyCrouch). */
	float Crouch = 0.f;
	/** 0 standing, 1 seated on a bench SeatZ cm high (HandReach::ApplySit; the train's benches). */
	float Sit = 0.f;
	float SeatZ = 42.f;
	/** 0 on land .. 1 swimming (the swim clips), how much of it is the forward stroke (0 treading water .. 1), the
	 *  body's pitch along the stroke (degrees, + head up) and the strokes' clock, s. */
	float Swim = 0.f;
	float SwimMove = 0.f;
	float SwimPitch = 0.f;
	double SwimTime = 0.0;
};

/**
 * The small things the body does by itself, set every frame on the game thread by UHeroBodyFeelSubsystem (HeroBodyFeel.h):
 * the breath, a shiver, what the right hand is doing, the reduce-motion scale. Left at its defaults (a calm breath, no
 * shiver) when nothing sets it.
 */
struct FHeroBodyFeel
{
	/** 0 breathed out .. 1 in, and how deep (1 at rest, more when out of breath). */
	float Breath = 0.5f;
	float BreathDepth = 1.f;
	/** 0..1 shivering: wet from the sea in cold air or wind. */
	float Shiver = 0.f;
	/** The right hand is in an ordinary hold (UHeroReachComponent::SetHold: a thing carried or held out), not an override
	 *  (a prop placed in the look's frame by its owner: the hand must stay exactly on it), not a reach. */
	bool bOrdinaryHold = false;
	/** Seconds since the hand swapped one held thing for another (ULyudInventory::Equip, a hand item for another): the hand
	 *  dips toward the pocket and comes back up. Large when there was no swap. */
	float SwitchAge = 100.f;
	/** lyud.Camera.Motion (Settings, "Camera motion"): 1 full, 0.5 reduced, 0 off. The body's own sways (the breath in the
	 *  shoulders and the held hand, the step's swing, the arms' lag behind a turn, the shiver) scale with it; the arcs of a
	 *  thing taken out or put away do not (they are where the hand goes, not a sway). */
	float Motion = 1.f;
};

/**
 * Locomotion without an anim graph: the template's idle + 8-way walk + 8-way jog (the mannequin's
 * clips retargeted onto the hero by unreal/scripts/import_hero.py), blended by speed and direction,
 * each clip played by distance over its own stride. Then, as in Murmuration's first-person body,
 * the spine, neck and head follow the look: up and sideways they share the pitch and the twist from
 * the hips, looking down past ~25 degrees the neck and head flex (a chin tuck), so the eyes come
 * forward and you see your chest, legs and shoes.
 */
USTRUCT()
struct FHeroAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FHeroAnimProxy() = default;
	FHeroAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	FHeroBodyState State;
	TObjectPtr<UAnimSequence> Idle;
	TArray<TObjectPtr<UAnimSequence>> Walk;    // Fwd, Fwd_Right, Right, Bwd_Right, Bwd, Bwd_Left, Left, Fwd_Left
	TArray<TObjectPtr<UAnimSequence>> Jog;
	TArray<float> WalkStride, JogStride;       // cm per clip loop
	/** Treading water and the forward stroke (UAL's, retargeted: blender/humans/clips.json SwimIdle, SwimFwd). */
	TObjectPtr<UAnimSequence> SwimIdle;
	TObjectPtr<UAnimSequence> SwimFwd;
	/** Where the head is standing (component space, the idle's first frame): the swimming body hangs from it. */
	FVector StandHead = FVector::ZeroVector;
	bool bStandHead = false;
	/** Turns the swimming body about the head: the swim clips' head put where the standing head is, pitched along the stroke. */
	void PlaceSwimmer(FCompactPose& Pose);
	float WalkClipSpeed = 290.f, JogClipSpeed = 580.f;
	FHeroReachPose Reach;
	FBikeRiderPose Bike;
	FBikeRiderPose Ladder;
	FBikeRiderPose Table;
	FBikeRiderPose Seat;
	FHeroBodyFeel Feel;
	/** The body's own motion, kept between frames on the game thread (PreUpdate): the free arms' lag behind a quick turn (a
	 *  critically damped spring, degrees), the body's last yaw, the step's phase (0..1 over a stride: two steps), how much the
	 *  hold walks (eased), the shiver's clock. */
	float ArmLag = 0.f;
	float ArmLagVel = 0.f;
	float LastBodyYaw = 0.f;
	bool bHasBodyYaw = false;
	float StepPhase = 0.f;
	float HoldWalk = 0.f;
	float HoldWalkVel = 0.f;
	float ShiverClock = 0.f;
	/** On the game thread, after the reach pose is copied: the ordinary hold walks, breathes and dips; a hand coming up or going
	 *  down takes a short arc round the clothes (mesh-space offsets of the palm and what it holds). */
	void ShapeReach(float Dt);
	/** After the look, before the arms: the shoulders breathe and shiver, the free arms lag behind a quick turn. */
	void ApplyBodyFeel(FCompactPose& Pose);
	/** How far the hips go down in a full crouch, cm. */
	static constexpr float CrouchDrop = 34.f;

	/** The clothes around the torso, cm from the mesh's midline / front-back centre (SK_Hero: oversized overshirt). */
	static constexpr float ClothesHalfWidth = 30.f;
	static constexpr float ClothesHalfDepth = 20.f;
	/** Swings each arm out from the shoulder just enough that the hand stays outside the clothes. */
	void KeepHandsOutsideClothes(FCompactPose& Pose);

	/** The bones the look, the clothes and the swimmer work on, in this order: spine_01, spine_02, spine_03, neck_01, head
	 *  (the look's shares, LookShares in the .cpp), pelvis, upperarm_l, upperarm_r, hand_l, hand_r, clavicle_l, clavicle_r
	 *  (the breath and the shiver). Kept as compact pose
	 *  indices, worked out once per bone container (its serial number changes with the LOD's bones), not looked up by name
	 *  a dozen times per evaluation. */
	static constexpr int32 HB_Spine1 = 0, HB_Spine3 = 2, HB_Head = 4, HB_Pelvis = 5, HB_UpperL = 6, HB_HandL = 8, HB_ClavL = 10, HB_Num = 12;
	int32 BoneIdx[HB_Num] = {};
	const FBoneContainer* BonesFor = nullptr;
	uint16 BonesSerial = 0;
	void CacheBoneIndices(const FBoneContainer& Bones);
	FCompactPoseBoneIndex Bone(int32 I) const { return FCompactPoseBoneIndex(BoneIdx[I]); }
};

UCLASS(Transient, NotBlueprintable)
class LYUDMILOVSK_API UHeroAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	FHeroBodyState State;

	/** Speeds the walk and jog clips were made for (their root motion), cm/s. */
	float WalkClipSpeed = 290.f;
	float JogClipSpeed = 580.f;

	virtual void NativeInitializeAnimation() override;

	/** Where the right hand goes (UHeroReachComponent sets it every frame; Weight 0 leaves the animation alone). */
	FHeroReachPose Reach;

	/** On a bicycle or leading one by the bars (UHeroBikeComponent every frame; Weight 0 leaves the body alone). */
	FBikeRiderPose Bike;

	/** On a ladder (ULyudLadderClimber every frame): hands round the rungs, feet on them; Weight 0 leaves the body alone. */
	FBikeRiderPose Ladder;

	/** Seated at a table (ALyudRestaurant every frame while eating): the left hand on a knife; only Hands are used, Weight 0 leaves
	 *  the body alone. */
	FBikeRiderPose Table;

	/** The breath, the shiver, the hand's state (UHeroBodyFeelSubsystem every frame; defaults: a calm breath). */
	FHeroBodyFeel Feel;

	/** Seated where the seat's own handles take the hands (a rowing boat's oars: ALyudRowBoat; a dinghy's tiller and mainsheet: ALyudDinghy; every frame while aboard);
	 *  only Hands and the axes are used, Weight 0 leaves the arms alone. */
	FBikeRiderPose Seat;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Idle;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> Walk;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> Jog;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> SwimIdle;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> SwimFwd;
	TArray<float> WalkStride, JogStride;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FHeroAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
};

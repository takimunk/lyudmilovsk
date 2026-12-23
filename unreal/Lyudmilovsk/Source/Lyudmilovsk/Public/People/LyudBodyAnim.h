#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Subsystems/WorldSubsystem.h"
#include "Bikes/LyudBikeRider.h"
#include "World/LyudFrontEnd.h"
#include "People/LyudBodyBones.h"
class APlayerCameraManager;

#include "LyudBodyAnim.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkeletalMeshComponent;

/** One clip playing: where in it, how fast, whether it loops. */
struct FLyudBodyClip
{
	TObjectPtr<UAnimSequence> Seq = nullptr;
	float Time = 0.f;
	float Rate = 1.f;
	bool bLoop = true;
};

/** Where a gesture wants a hand (Private/People/BodyGestures.h, docs/town_manners.md). Everything is in the mesh's own
 *  space (it faces +Y, its left is +X, up +Z), cm of a grown-up's body (Scale brings it to this one's). */
struct FLyudArmGoal
{
	/** 0: the clip's arm as it is .. 1: the hand at the goal. */
	float Weight = 0.f;
	/** What Offset is from: 0 the pelvis, 1 the chest (spine_03), 2 the head. */
	uint8 Anchor = 1;
	FVector Offset = FVector::ZeroVector;
	/** Which way the fingers point and the palm faces. */
	FVector Fingers = FVector::YAxisVector;
	FVector Palm = FVector(0.f, 0.f, -1.f);
	/** How far the fingers close, 0 open .. 1 a fist. */
	float Curl = 0.f;
};

/** A manner's pose on top of the clip: the arms (0 left, 1 right), the head and the back. */
struct FLyudGesturePose
{
	FLyudArmGoal Arm[2];
	float HeadPitch = 0.f, HeadYaw = 0.f, HeadRoll = 0.f;     // deg: up, toward the left, toward the left shoulder
	float SpinePitch = 0.f, SpineRoll = 0.f;                    // deg: bent forward, toward the left
	float Jaw = 0.f;                                            // a yawn
	bool bEyesShut = false;
	float Scale = 1.f;
	/** 0..1 per hand (0 left, 1 right): the fingers closed round something held in the clip's own hand (a dog's leash),
	 *  the arm left where the clip has it. */
	float Fist[2] = { 0.f, 0.f };
	/** The most a hand's goal moves (cm/s) as ULyudBodyAnimInstance follows it: a hand's pace (180) for most gestures,
	 *  quicker for a whip (BodyGestures' Throw, ~450). The fingers and the palm turn quicker by the same share. */
	float HandPace = 180.f;
	bool IsActive() const
	{
		return Arm[0].Weight > 0.002f || Arm[1].Weight > 0.002f || Fist[0] > 0.02f || Fist[1] > 0.02f || FMath::Abs(HeadPitch) + FMath::Abs(HeadYaw) + FMath::Abs(HeadRoll)
			+ FMath::Abs(SpinePitch) + FMath::Abs(SpineRoll) > 0.05f;
	}
};

/** The gesture layer's bones as compact pose indices (BodyGestures.cpp), looked up once per bone container. */
struct FLyudGestureBones
{
	const FBoneContainer* For = nullptr;
	uint16 Serial = 0;
	int32 Pelvis = INDEX_NONE, Spine[3] = { INDEX_NONE, INDEX_NONE, INDEX_NONE }, Neck = INDEX_NONE, Head = INDEX_NONE;
	/** Per side (0 left, 1 right): upper arm, lower arm, hand; the middle knuckle, the thumb's and little finger's bases, the
	 *  thumb's tip; the fingers' bones (index, middle, ring, little: three each), the thumb's three. */
	int32 Arm[2][3], Knuckle[2], ThumbBase[2], PinkyBase[2], ThumbTip[2], Finger[2][12], Thumb[2][3];
};

/** Worker-side state of ULyudBodyAnimInstance: the clip now, the one it is blending from, the head's turn. */
struct FLyudBodyAnimProxy : public FAnimInstanceProxy
{
	FLyudBodyAnimProxy() = default;
	explicit FLyudBodyAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	FLyudBodyClip Cur, Prev;
	/** 0 .. 1 from Prev to Cur. */
	float Alpha = 1.f;
	float BlendTime = 0.3f;
	/** lyud.Anim.Smooth: a new clip doesn't cross-fade from the old one (Prev) but starts at once and carries, fading, the
	 *  difference between the pose shown when it started and its own (Offset, per bone of the compact pose). Whatever
	 *  was on screen is where it starts from, so a blend cut short by the next clip never pops, and the new clip's own
	 *  motion is whole from its first frame. LastClip: the clips' pose of the last evaluation (before anything
	 *  procedural), for the bone container PoseFor / PoseSerial. */
	bool bTakeOffset = false;
	bool bOffset = false;
	/** How long (s of updates) bTakeOffset has waited for an evaluation: a body updated but not drawn (AlwaysTickPose, off
	 *  screen) would otherwise start the blend, whenever it is next drawn, from the stale pose it showed long before. */
	float TakeWait = 0.f;
	TArray<FTransform> LastClip, Offset;
	const FBoneContainer* PoseFor = nullptr;
	uint16 PoseSerial = 0;
	/** How long the steps are against the clip's (1 = the clip's own): the feet's reach fore and aft of the hips is
	 *  scaled by it (two-bone IK, with the feet on the ground), so a quicker walk takes longer steps and not only faster
	 *  ones, and a slow one short steps instead of slow motion. */
	float StrideScale = 1.f;
	/** The head's turn toward what the person looks at, on top of the clip (deg; yaw toward the character's left). */
	float HeadYaw = 0.f;
	float HeadPitch = 0.f;
	/** A look far round (over the shoulder): the back's twist under the neck (deg, toward the character's left; spine_01..03). */
	float ChestYaw = 0.f;
	/** eyeBlinkLeft, eyeBlinkRight, jawOpen, mouthFunnel, mouthSmile, browUp (morph target curves); off until a face sets them. */
	float FaceCurves[6] = {};
	bool bFaceCurves = false;
	/** Breathing: the phase (0 = breathed out, 1 = in) and depth (1 at rest, more after a walk). */
	float Breath = 0.f;
	float BreathDepth = 1.f;
	/** The upper body's lean into a start, a stop, a turn or a slope (deg; pitch forward, roll toward the turn). */
	float LeanPitch = 0.f;
	float LeanRoll = 0.f;
	/** Feet on uneven ground (standing and walking): how high the ground is under each foot against the floor the
	 *  clip stands on (cm, component space) and its normal; 0 alpha = off (sitting, lying). */
	float FootIKAlpha = 0.f;
	float FootOffset[2] = { 0.f, 0.f };
	FVector FootNormal[2] = { FVector::UpVector, FVector::UpVector };
	/** Hands on the desk at a computer: where each hand has to move to rest on the desk (component space, cm): down or
	 *  up onto the surface under it, forward to it when the chair stands back from the desk. */
	float HandIKAlpha = 0.f;
	FVector HandOffset[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** Where the clip itself put each hand at the last evaluation (component space, before any IK): the game side traces
	 *  the desk from here. */
	FVector ClipHand[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** The desk's top under each hand (component space z, cm) when one was found: the fingers are kept on it, not in it. */
	float DeskTopZ[2] = { 0.f, 0.f };
	bool bDeskTop[2] = { false, false };
	/** On a bicycle or leading one by the bars (ALyudBike::RiderPose): the body bent onto its saddle, pedals and bars. */
	FBikeRiderPose Bike;
	/** A manner's gesture on top of everything (ULyudBodyAnimInstance::SetGesture eases it in and out). */
	FLyudGesturePose Gesture;
	FLyudGestureBones GestureBones;

	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;
	/** The clips are held here only (not a UObject): GC has to be told, or a clip nobody else holds is freed under the worker. */
	virtual void AddReferencedObjects(UAnimInstance* InAnimInstance, FReferenceCollector& Collector) override;

	/** Procedural's bones as compact pose indices, worked out once per bone container (its serial number changes with the
	 *  LOD's bones): no name lookups per evaluation. */
	static constexpr int32 NumBones = 22;
	int32 BoneIdx[NumBones] = {};
	const FBoneContainer* BonesFor = nullptr;
	uint16 BonesSerial = 0;
	/** foot_l, ball_l, foot_r, ball_r: compact indices and the turn from the clips' rest (SK_Guy_a's) to this mesh's own,
	 *  in component space (lyud.Anim.Fix 64). A mesh whose feet were rigged with other bone axes (the hi3d cast's balls
	 *  56-158 deg off) gets the clip's local turns about the wrong axes: toes hanging down, soles off the ground. */
	int32 FeetIdx[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
	FQuat FeetRest[4] = { FQuat::Identity, FQuat::Identity, FQuat::Identity, FQuat::Identity };
	bool bFeetRest = false;
	/** Whether FeetRest was worked out with the clips' rest there (it loads in the background): again once it is. */
	bool bFeetRestRead = false;
	/** This mesh's rest ankle height (foot_l in component space): a standing or walking clip's lower ankle is brought to
	 *  it (lyud.Anim.Fix 128). The clips carry Guy_a's pelvis height; on other legs the soles hung 5-9 cm in the air. */
	float RestAnkleZ = 0.f;
	/** The hips' drop, eased over ~0.3 s: a stride's own rise and fall stays, a jump's or a step's lift isn't pulled down. */
	float HipDrop = 0.f;

private:
	/** Breathing, lean, the head's turn and the feet on the ground, on top of the clip, in component space. */
	void Procedural(FPoseContext& Output);
};

/**
 * A person's body without an animation blueprint (ANpcBody, the club's placed people; docs/people.md, docs/characters.md
 * "Face"): plays one clip at a time like EAnimationMode::AnimationSingleNode, but a new clip cross-fades in from the old
 * one (BlendTime, smoothstep) instead of popping. And the face lives (generated characters with face_rig.py's morph
 * targets and M_HumanFace):
 *  - blinks every 2-6 s (sometimes twice), eyes shut while asleep (SetEyesShut);
 *  - looks about: at the player now and then when they are near and in front (SetLookCandidate), else around; the head
 *    turns part of the way (neck and head on top of the clip), the eyes the rest with small saccades: real eyeballs
 *    behind the openings M_HumanFace cuts in the painted eyes (MakeEyes; blender/characters/eyes.py), the iris
 *    drawn where the gaze leaves the ball (M_HumanEyeball Gaze);
 *  - breathes (chest and shoulders, a period of ~4 s, deeper and quicker after walking or running);
 *  - on its feet, plants them on the ground under each foot (traces, two-bone IK, the pelvis down to the lower foot, the
 *    feet turned to the slope) and leans into starts, stops and turns;
 *  - at a computer, works through the person's own mix of loops (SetComputer), a gamepad in the hands when gaming;
 *  - speaks: a voice line's lip-sync curves (tools/lipsync.py -> Content/Dialogue/lipsync_<lang>.json) drive jawOpen,
 *    mouthFunnel and mouthSmile (SpeakLine); while chatting without a voice (SetChatter) the mouth moves in syllable-like
 *    bursts with pauses for the other one's turn.
 */
UCLASS(Transient, NotBlueprintable)
class LYUDMILOVSK_API ULyudBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Starts Seq (from StartTime) blending in over BlendTime seconds; the same clip again only changes the rate, unless
	 *  it is a one-off that has played out (or BlendTime is 0: "at once"), which starts again. A body whose pose has not
	 *  been updated for a while (unseen) takes the clip at once: the pose it would blend from is long gone. */
	void PlayClip(UAnimSequence* Seq, bool bLoop, float Rate, float BlendTime = 0.3f, float StartTime = 0.f);
	void SetClipRate(float Rate);
	UAnimSequence* CurrentClip() const;
	/** Where the current clip is, 0..1 of its length (0 with none; a one-off that has played out is at 1). */
	float CurrentClipPhase() const;

	/** Something worth a look (world cm), instead of the player's eyes when within 6 m (the default). Call every frame;
	 *  bValid false = nothing. */
	void SetLookCandidate(const FVector& Where, bool bValid);
	/** The candidate last given stays the one looked at for Seconds without being given again each frame (ANpcBody::LookAtPoint:
	 *  a kite's owner looking up at it, given every 2.5 s; it held for one update, then the look went back to the player). */
	void HoldLookCandidate(float Seconds) { CandidateUntil = Clock + Seconds; }
	/** Back to looking at the player now and then by itself. */
	void ClearLookCandidate() { bCandidateGiven = false; CandidateUntil = -1.f; }
	/** Asleep or lying with closed eyes. */
	void SetEyesShut(bool bShut) { bEyesShut = bShut; }
	/** Talking with someone without a voice line: the mouth moves on its own. */
	void SetChatter(bool bOn) { bChatter = bOn; }
	/** On their feet (standing, walking, running): the feet find the ground and the body leans with its motion. */
	void SetOnFeet(bool bOn) { bOnFeet = bOn; }
	/** At a computer: the person's mix of the PC_* loops (typing, gaming, scrolling, reading, leaning back,
	 *  stretching, a gamepad), changing every 6-18 s with cross-fades; NAME_None stops it. The style comes from the
	 *  person's seated clip name (StyleOfClip). */
	void SetComputer(FName Style);
	static FName StyleOfClip(const FString& ClipName);
	/** How out of breath (0 rest .. 1 after a run): deeper, quicker breaths, easing back over half a minute. */
	void AddExertion(float Amount) { Exertion = FMath::Clamp(Exertion + Amount, 0.f, 1.f); }
	/** Plays the lip-sync of a voice line (its strings key, the language's curves) from now; false if there are none. */
	bool Speak(const FString& LineKey);
	void StopSpeaking();

	/** Starts parsing the current language's lip-sync table on a worker (game thread; at world start, from
	 *  UPeopleLifeSubsystem::OnWorldBeginPlay): the first spoken line then takes it, waiting only if it is not done. */
	static void PrefetchLipSync();
	/** Starts the background load of the clips' rest (SK_Guy_a's feet and pelvis, lyud.Anim.Fix 64/128; game thread, at
	 *  world start from UPeopleLifeSubsystem): read once into five numbers, the mesh not held. */
	static void PrefetchFeetClipRest();
	/** True once that load is over (read, or failed: then read synchronously here, once, logged); starts it if not yet.
	 *  PeopleLife makes no body before it, so no body plays its first frames on the clips' own feet. Game thread. */
	static bool FeetClipRestSettled();
	/** Lip-sync for whatever shows a person: their mesh's instance if it is ours. */
	static bool SpeakLine(USkeletalMeshComponent* Mesh, const FString& LineKey);
	static void StopLine(USkeletalMeshComponent* Mesh);

	/** On a bicycle or leading one (ULyudBikeSubsystem every frame; Weight 0 = off): the targets of the saddle, the
	 *  pedals and the bars in this mesh's component space. */
	void SetBikeRider(const FBikeRiderPose& Pose) { BikePose = Pose; }
	/** A feature has the hands on its own targets (SetBikeRider with a hand's weight: a restaurant guest's card or fork, a
	 *  cook's pan, a rider's bars): the life shows no book or spoon of its own in them (ANpcBody::Drive). */
	bool HandsPosed() const { return BikePose.IsActive() && (BikePose.Hands[0].Weight > 0.f || BikePose.Hands[1].Weight > 0.f); }

	/** A manner's gesture (ANpcBody every frame; a default pose = none): eased toward, so one gesture melts into the next. */
	void SetGesture(const FLyudGesturePose& Pose) { GestureWant = Pose; }
	/** Whose idle fidgets this body does (docs/town_manners.md "Idle fidgets"): PeopleManners' FPersona traits (0..1), the
	 *  hand, and their own number so no two are in step. Optional: without it each body fidgets as an average person, by a
	 *  number of its own; call it when a person takes the body (after ResetForNewPerson). */
	void SetFidgetPersona(float InNerve, float InCuriosity, float InTidy, bool bInLeftHanded, uint32 InSeed)
	{
		FidgetNerve = InNerve;
		FidgetCuriosity = InCuriosity;
		FidgetTidy = InTidy;
		bFidgetLeft = bInLeftHanded;
		FidgetSeed = InSeed != 0u ? InSeed : 1u;
	}
	/** No idle fidgets while set (a walrus swimmer in the ice hole: no collar, sleeve or watch in swim trunks, no hand up
	 *  out of the water to the face). ANpcBody's Drive sets it every frame from the pose; ResetForNewPerson clears it. */
	void SetFidgetsOff(bool bOff) { bFidgetsOff = bOff; }
	/** The hand (0 left, 1 right) holds something as it swings (a leash): its fingers close round it for the next Seconds;
	 *  call it every frame it is held, and they open again by themselves when it no longer is. */
	void HoldInFist(int32 Side, float Seconds = 0.3f)
	{
		if (Side == 0 || Side == 1)
		{
			FistUntil[Side] = Clock + Seconds;
		}
	}
	/** How fast the person goes on their own legs (cm/s; ANpcBody::Drive every time it places them): breathlessness and the
	 *  lean into the motion go by it, not by how the body moves through the world (a cabin's, a train's riders are carried
	 *  at metres a second: they sat in it panting as after a run, and the standing ones leaned forward). Negative: by the
	 *  body's own motion through the world (the club's placed people, a rider on a bicycle). */
	void SetOwnSpeed(float CmS) { OwnSpeed = CmS; }
	/** The steps' length against the walk clip's (ANpcBody works it out from the speed; 1 = as the clip). Eased. */
	void SetStride(float Scale) { StrideWant = Scale; }
	/** Looks at the look candidate for Seconds from now (somebody noticed something), not when it happens to. */
	/** bWideLook: an over-the-shoulder look (a goodbye, an answer to a wave behind) may reach round past 70 deg, the back
	 *  twisting; every other look stays within the head's own reach (people-1222: every noticing look twisted the chest
	 *  over still legs, the hanging arms swung into the thighs). */
	void Attend(float Seconds, bool bWideLook = false) { bAttending = true; AttendUntil = Clock + Seconds; bWideAsked = bWideLook; }
	/** The body is given to somebody else (the town's body pool): no gesture, fist, desk hands, lean or breathlessness
	 *  of the last person's carried over (an unseen body's update doesn't run, so they would ease out on the new one). */
	void ResetForNewPerson();
	/** No computer: the last person's style, clip and gamepad gone (a pooled body, ANpcBody::ForgetPose). */
	void ForgetComputer();

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLyudBodyAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	/** The components this instance put on the owner (eyeballs, gamepad) destroyed, to be made again when needed. */
	void DropProps();
	FBikeRiderPose BikePose;
	FLyudGesturePose GestureWant, GestureNow;
	/** UpdateGesture's springs: each hand goal's velocity (cm/s), the head's pitch, yaw and roll (deg/s). */
	FVector GestureOffVel[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float GestureHeadVel[3] = { 0.f, 0.f, 0.f };
	/** HoldInFist: until when each hand holds (Clock), and how far its fingers are closed now. */
	float FistUntil[2] = { -1.f, -1.f };
	float FistNow[2] = { 0.f, 0.f };
	void UpdateGesture(float Dt);
	/** Idle fidgets (BodyGestures' EvalFidget): with no manner's gesture, no talk, nothing in the hands, on the stand or sit
	 *  idle clip, one now and then (8..25 s apart, 1..3 s long) by the persona; false (and none playing) otherwise.
	 *  Writes FidgetPose, which UpdateGesture then eases toward instead of GestureWant. */
	bool UpdateFidget();
	FLyudGesturePose FidgetPose;
	/** LyudGesture::EFidget playing (0 none), when it began and for how long (Clock), when the next is due (< 0: not yet
	 *  timed), how many so far (each one's random draw), and whether it is a seated one. */
	uint8 FidgetKind = 0;
	float FidgetStart = 0.f;
	float FidgetLen = 0.f;
	float FidgetNext = -1.f;
	uint32 FidgetCount = 0;
	bool bFidgetSeated = false;
	/** SetFidgetPersona's (0 seed: worked out from the instance on first use). */
	float FidgetNerve = 0.5f, FidgetCuriosity = 0.5f, FidgetTidy = 0.5f;
	bool bFidgetLeft = false;
	uint32 FidgetSeed = 0;
	/** SetFidgetsOff's: no fidget at all (an undressed or in-water pose). */
	bool bFidgetsOff = false;
	/** The mesh's hips against the clips' body (as KidTempo's, once per mesh): under 0.8 a child, who does no grown-up
	 *  fidget, and the hands' goals' scale. */
	float FidgetBodyScale = 1.f;
	bool bFace = false;
	/** The head, the feet and the hands as the mesh's bone indices (the look, the feet's traces, the gamepad every frame). */
	FLyudBodyBones Bones;
	bool bEyesShut = false;
	bool bChatter = false;
	FRandomStream Rng;
	float Clock = 0.f;
	/** The world's time at this body's last update (an unseen body's doesn't run): PlayClip tells from it that the pose
	 *  last evaluated is stale and not to be blended from. */
	double LastUpdateWorld = -1e9;
	// blinking
	float BlinkAt = 2.f;
	float BlinkStart = -10.f;
	bool bDouble = false;
	// looking
	FVector Candidate = FVector::ZeroVector;
	bool bCandidate = false;
	bool bCandidateGiven = false;
	/** The player's camera manager, found once and kept (the look, the feet and the eyes ask for it every frame). */
	TWeakObjectPtr<APlayerCameraManager> PlayerCam;
	const APlayerCameraManager* PlayerCamera();
	float CandidateUntil = -1.f;
	bool bAttending = false;
	bool bWideAsked = false;
	float AttendUntil = 0.f;
	float WanderAt = 0.f;
	FVector2D Wander = FVector2D::ZeroVector;      // yaw, pitch (deg) of an idle look about
	FVector2D Saccade = FVector2D::ZeroVector;
	float SaccadeAt = 0.f;
	FVector2D Head = FVector2D::ZeroVector;        // smoothed head yaw, pitch
	/** The candidate was given this update (SetLookCandidate), not the camera taken by default: with Attend, a look may
	 *  reach round past 70 deg, the back twisting (ChestYaw). */
	bool bLookExplicit = false;
	float Chest = 0.f;                             // smoothed back twist (deg, toward the left)
	float ChestVel = 0.f;
	FVector2D Eye = FVector2D::ZeroVector;         // smoothed eye yaw, pitch
	/** The gaze (yaw, pitch in degrees) last written to the eyeball instances. Every write re-uploads both instances'
	 *  uniform buffers on the render thread, so a gaze that has settled within a hundredth of a degree is not written again. */
	FVector2D SentEye = FVector2D(1e6, 1e6);
	// the eyeballs behind the cut openings: balls L, R, then the dark sockets behind them; their instances of M_HumanEyeball
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Eyeballs;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> EyeMIDs;
	/** The four instances of M_HumanEyeball this body's eyes draw with (balls L, R, sockets L, R), kept across DropProps:
	 *  each time the instance is initialised again (a pooled body re-registered, a new mesh) MakeEyes puts the same four
	 *  on the new eyeball components instead of making four more. Outered to this anim instance, not to the components
	 *  (which DropProps destroys), so a body holds at most four whatever happens to its eyes. */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> EyeMIDSlots;
	bool bEyesMade = false;
	/** The balls (Eyeballs 0, 1) are drawn: past lyud.People.EyeDistance they are hidden (no scene proxies, no gaze writes)
	 *  and the dark sockets behind them fill the openings; toggled only when the distance crosses (with a margin). */
	bool bBallsShown = true;
	float EyeYaw[2] = { 0.f, 0.f };                // each ball's turn (Blender's sense, deg)
	void MakeEyes(USkeletalMeshComponent* Mesh);
	// speaking
	TArray<uint8> Jaw, Funnel, Smile;
	float SpeakStart = -1.f;
	/** When the line started on the world's clock: the lips keep time with the voice even while the body went unseen
	 *  (an unseen body's update doesn't run, so Clock stands still). */
	double SpeakStartWorld = 0.0;
	float ChatterNext = 0.f;
	bool bChatterOn = false;
	/** This person's own moment of the voiceless chatter's syllables (s): two bodies made together don't mouth in step. */
	float MouthPhase = 0.f;
	/** This person's own tempo of the loops they idle in (0.93..1.07): two people side by side standing, sitting or reading
	 *  don't sway in step for ever. Not for the walk or the run (their rate is the speed: the feet would slide) nor the
	 *  one-offs (sitting down, standing up: timed to the life's transit). */
	float RateJitter = 1.f;
	/** A child's body (the mesh's hips under ~80 cm, as ANpcBody::BodyScale): the loops they idle in go up to 12% quicker
	 *  (a fidgety child, not a grown-up's slow sway). Worked out once per mesh asset (TempoMesh). */
	float KidTempo = 1.f;
	TWeakObjectPtr<const USkeletalMesh> TempoMesh;
	/** The rate the clip was last asked for (PlayClip, SetClipRate): ShownRate is applied to it again each update, so a
	 *  loop started while standing that turns out to be a walk on the move goes at its speed's rate after all. */
	float AskedRate = 1.f;
	float ShownRate(float Rate, bool bLoop) const;
	FVector Mouth = FVector::ZeroVector;           // smoothed jaw, funnel, smile
	float Morph[6] = {};                            // the face curves this frame (FaceCurveNames)

	// at a computer
	FName PcStyle;
	float PcUntil = 0.f;
	FName PcClip;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequence>> PcClips;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Gamepad;
	void UpdateComputer(USkeletalMeshComponent* Mesh);
	void UpdateGamepad(USkeletalMeshComponent* Mesh);
	// breathing, lean, feet
	bool bOnFeet = false;
	float Exertion = 0.f;
	float BreathPhase = 0.f;
	float BreathPeriod = 4.2f;
	FVector LastPos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	FVector Accel = FVector::ZeroVector;           // smoothed (cm/s2): the lean into a start and out of a stop
	float StrideWant = 1.f;
	float OwnSpeed = -1.f;
	float LastYaw = 0.f;
	float YawRate = 0.f;
	float FootAlpha = 0.f;
	float HandAlpha = 0.f;
	FVector HandOff[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** The desk traces' last find per hand: from where (world cm), which step forward hit (cm) and the desk's top there
	 *  (world z); a body sitting still keeps it for a while instead of tracing every frame (DeskFrom: its transform then). */
	FVector DeskH[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float DeskD[2] = { 0.f, 0.f };
	float DeskZ[2] = { 0.f, 0.f };
	bool bDeskHit[2] = { false, false };
	float DeskAge[2] = { 1e9f, 1e9f };
	FTransform DeskFrom = FTransform::Identity;
	/** The feet traces' last find (offset, normal, mesh space) and how long ago: far from the camera they are traced less often. */
	float FootHitOff[2] = { 0.f, 0.f };
	FVector FootHitNor[2] = { FVector::UpVector, FVector::UpVector };
	float FootTraceAge = 1e9f;
	float FootOff[2] = { 0.f, 0.f };
	FVector FootNor[2] = { FVector::UpVector, FVector::UpVector };
	FVector2D Lean = FVector2D::ZeroVector;
	bool bHasLast = false;

	void UpdateBody(USkeletalMeshComponent* Mesh, float Dt);
	void UpdateBlink(USkeletalMeshComponent* Mesh);
	void UpdateLook(USkeletalMeshComponent* Mesh, float Dt);
	void UpdateMouth(USkeletalMeshComponent* Mesh, float Dt);
};

/**
 * Gives the level's placed people (the club's SkeletalMeshActors on SK_Human_Skeleton playing a single clip) the same
 * body: their clip through ULyudBodyAnimInstance, so they blink, look about and can speak too.
 */
UCLASS()
class LYUDMILOVSK_API ULyudFaceSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
};

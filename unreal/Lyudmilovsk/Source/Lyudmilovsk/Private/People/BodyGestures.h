// The gestures of the townsfolk's manners (PeopleManners.h, docs/town_manners.md): what each manner does with the
// arms, the head and the back on top of the clip, and what it puts in the hands. No clips: a gesture is a few goals for
// the hands worked out from the time since it began (Eval), reached by the arms in the animation worker (Apply), so it
// goes with any pose and any body, melts into the next one, and a left-hander does it with the left hand.
#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"
#include "People/LyudBodyAnim.h"
#include "PeopleManners.h"

/** lyud.Anim.Fix bits (LyudBodyAnim.cpp, people-1222). */
int32 LyudAnimFixBits();

namespace LyudGesture
{
	/** What somebody's body is doing under the gesture. */
	struct FBody
	{
		bool bSeated = false;
		bool bWalking = false;
		bool bLeftHanded = false;
		/** Body size against the clips' body (ANpcBody::GetBodyScale). */
		float Scale = 1.f;
		/** Their own number: people side by side aren't in step. */
		uint32 Seed = 0;
		/** Something to see in the sky (a sky-show manner: look_sky, point_sky, photo at a show) and where: its bearing from
		 *  the body's facing, degrees, + to the body's right (as an actor's yaw grows). Without it they look straight ahead. */
		bool bSkyDir = false;
		float SkyYaw = 0.f;
	};

	/** The manner's pose T seconds after it began, with Left seconds to go (a negative Left: no end in sight). */
	void Eval(LyudPeople::EManner Manner, float T, float Left, const FBody& Body, FLyudGesturePose& Out);

	/** A clip that does the manner better than the goals can, for a body standing still (NAME_None: none). */
	FName ClipFor(LyudPeople::EManner Manner);
	/** ClipFor's clip is a seated one (on the house chair): it plays for a seated body, not a standing one. */
	bool ClipSeated(LyudPeople::EManner Manner);

	/** In the animation worker, after the clip and the feet: the back, the head, the arms, the fingers. */
	/** LookYawDeg / ChestYawDeg: the look's head (with the back) and back turns toward the left, applied before: hand goals
	 *  on the head or chest turn with them (lyud.Anim.Fix 8) and the neck's total stays within 75 deg (16). */
	void Apply(FCompactPose& Pose, const FLyudGesturePose& G, FLyudGestureBones& Bones, float LookYawDeg = 0.f, float ChestYawDeg = 0.f);

	/** How a prop sits in the hands. */
	enum class EHold : uint8
	{
		Upright,    // in the main hand, standing up whatever the hand does (an umbrella, a cone, a cup)
		Hanging,    // from the main hand, hanging down (a bag)
		Palm,       // lying in the main hand's palm along the fingers, its face out of the palm (a phone)
		Fingers,    // between the main hand's fingers, sticking out to the thumb's side (a cigarette, a brush)
		TwoHands,   // between both hands, its length from hand to hand, its face toward the head (a paper, a camera)
		Pointing,   // in the main hand, pointing on past the other hand (a rod)
		Shaft,      // gripped by both hands, running from the main hand through the other and on (a spade)
	};
	EHold HoldOf(LyudPeople::EProp Prop);

	/** An idle fidget (docs/town_manners.md "Idle fidgets"): a small thing done now and then by somebody standing or sitting
	 *  idle with no manner, nothing in the hands and nobody to talk to. Driven by ULyudBodyAnimInstance itself, so it
	 *  needs no clip and no caller. */
	enum class EFidget : uint8
	{
		None,
		// standing
		WeightShift,    // the weight onto the other leg: the back rolls a little, the head stays level
		Glance,         // the head turned to a side and back
		TouchFace,      // the main hand to the chin
		ScratchNeck,    // the main hand to the back of the neck
		Sleeve,         // the other hand's cuff pulled straight
		Collar,         // both hands to the collar
		HandsBack,      // hands clasped behind the back for a moment
		HandsFront,     // hands clasped in front
		Watch,          // a look at the watch on the other wrist
		// seated
		LeanBack,
		LeanForward,
		HandsKnees,     // the hands from the lap onto the knees
		SitGlance,
		SitStretch,     // the back arched, the head back: a small stretch without the arms
		Num
	};

	/** Whom the fidgets belong to (PeopleManners' FPersona; 0.5 each without one). */
	struct FFidgetTraits
	{
		float Nerve = 0.5f;
		float Curiosity = 0.5f;
		float Tidy = 0.5f;
		/** A child: nothing grown-up (no watch, no collar, no sleeve, no hands behind the back). */
		bool bChild = false;
	};

	/** The fidget to do, from a random Roll (0..1): by the persona's weights, for a seated or standing body. Avoid (the one
	 *  done last) is made much less likely, so the same fidget seldom comes twice running (docs/audits/people-alive/manners.md:
	 *  ULyudBodyAnimInstance is to pass its last pick). */
	EFidget PickFidget(const FFidgetTraits& Traits, bool bSeated, float Roll, EFidget Avoid = EFidget::None);
	/** Seconds to the next fidget (8..25: sooner for the nervous), from a random Roll (0..1). */
	float FidgetGap(const FFidgetTraits& Traits, float Roll);
	/** How long a fidget lasts (1..3 s), from a random Roll (0..1). */
	float FidgetLength(EFidget Fidget, float Roll);
	/** The fidget's pose T seconds into one Length long: small, easing in and out to nothing at both ends. Body.Seed picks
	 *  the side (a glance's, a weight shift's); the hands go by Body.bLeftHanded. */
	void EvalFidget(EFidget Fidget, float T, float Length, const FBody& Body, FLyudGesturePose& Out);
	/** A fidget fit for a child (PickFidget never gives them another). */
	bool FidgetForChild(EFidget Fidget);
}

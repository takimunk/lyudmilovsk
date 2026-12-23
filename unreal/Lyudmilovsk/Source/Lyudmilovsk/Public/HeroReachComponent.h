#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HandReach.h"
#include "HeroReachComponent.generated.h"

class AHeroCharacter;

/** A thing the hero can pick up: a capsule in the world (a sphere when HalfLength is 0), Axis pointing the way the item's "top" goes. */
USTRUCT()
struct FReachItem
{
	GENERATED_BODY()

	TWeakObjectPtr<AActor> Actor;
	FVector Center = FVector::ZeroVector;
	FVector Axis = FVector::UpVector;
	float HalfLength = 0.f;
	float Radius = 4.f;
	/** From the capsule's centre to the part that goes to the mouth (a bottle's neck tip), cm along Axis; 0 = HalfLength. */
	float MouthDistance = 0.f;
	/** The item's own direction that faces out of its front (a bottle's label); turned toward the viewer when held. */
	FVector Front = FVector::ForwardVector;
	/** Its solid shape in the world, if the caller knows it; otherwise it is taken from the actor's collision,
	 *  else the capsule above (Radius > 0), else the actor's bounds. Center stays where the hand aims. */
	FReachShape Shape;
};

/**
 * A pose the right hand keeps while the hero walks and looks around (nothing is locked): a bag carried at the hip, an
 * open palm with feed held out to a bird. Placed from the eyes in the look's frame (forward, right, up, cm), the frame
 * turning with the look's yaw and PitchFollow of its pitch.
 */
struct FHeroHoldPose
{
	FVector Pos = FVector(55.f, 10.f, -35.f);
	/** Fingers' direction and the way out of the palm, in the same frame. */
	FVector FingerDir = FVector::ForwardVector;
	FVector PalmNormal = FVector::UpVector;
	float Curl = 0.1f;
	float PitchFollow = 0.f;
	/** What the fingers close on, in the palm's frame (X the fingers, Z out of the palm, origin the palm), if anything. */
	FReachShape Shape;
	/** Seconds to blend in or out. */
	float BlendTime = 0.6f;
	/** 0..1: the left hand closes into a fist as well (a two-handed thing: a stunt kite's other handle in it). */
	float LeftFist = 0.f;
	/** The ring and little fingers' own closing (a cigarette between the index and middle fingers, those two tucked in);
	 *  below 0 they close as Curl. */
	float OuterCurl = -1.f;
};

/** Who wins the hand when two systems set a hold in the same frame (higher wins). */
enum class EHeroHoldPriority : uint8
{
	/** Something carried (the feed bag at the hip, a kite's reel, a thing held to eat or drink). */
	Carry,
	/** The hand held out to do something (the open palm with seeds, the call of a bird). */
	Offer,
	/** The fist closed on something in the world (a snagged kite's line): letting go of it for a bag would drop it. */
	Grip,
	/** The diary held up: it wins over any other override. */
	Book,
};

/**
 * The hero's arm: reaches for any item (its shape from its collision or bounds), closes the fingers on it and carries it, then does something with
 * it. The hand is placed by the animation (HandReach: arm IK, crouch and lean, fingers that stop on the
 * item's surface), so a bottle on a vending machine's tray, an apple in the grass and a book on a desk all
 * use the same calls:
 *
 *   Reach->Take(Item, [](){ item is in the hand: put it in the inventory });
 *   Reach->Drink(Bottle, Seconds, [](float Left){ liquid level }, [](){ done });
 *
 * While a move runs the hero cannot walk or look (the camera is nudged toward what the hand goes for).
 * Nothing here is saved: a move that is cut short by a load just ends with the level.
 */
UCLASS()
class LYUDMILOVSK_API UHeroReachComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroReachComponent();

	/** The hero's reach component, added on first use. */
	static UHeroReachComponent* Get(AHeroCharacter* Hero);
	static UHeroReachComponent* GetForPlayer(const UObject* WorldContext);

	bool IsBusy() const { return Steps.Num() > 0; }

	/** Reach out for Item (it stays where it is until the fingers close), pick it up and bring it up before the eyes, then OnHeld; the item is in the hand (attached to it). */
	bool Pick(const FReachItem& Item, TFunction<void()> OnHeld);

	/** Pick Item up and put it away: the hand goes to the pocket, the item is destroyed there, then OnStowed. */
	bool Take(const FReachItem& Item, TFunction<void()> OnStowed);

	/**
	 * Bring a bottle from the pocket (Item is spawned in front of the hand by the caller, not yet held), lift it to the mouth, tip it
	 * and drink for Seconds; OnLevel gets the share of the liquid left (1 to 0), OnDone comes when the hand is back down. The item
	 * stays held; the caller destroys or stows it (Stow).
	 */
	bool Drink(const FReachItem& Item, float Seconds, TFunction<void(float)> OnLevel, TFunction<void()> OnDone);

	/** A Drink cut short (Tab or Esc while it runs): the sip ends where it is (OnLevel is not called again), or, not at the
	 *  lips yet, the bottle comes down unsipped once the fingers have it; OnDone still comes when the hand is back down.
	 *  False when no drink runs or it is already on its way down. */
	bool CutShort();
	/** The drink running now (or the last one) was cut short. */
	bool WasCut() const { return bCut; }
	/** CutShort would take now (a drink runs and is not on its way down yet). */
	bool CanCutShort() const { return IsBusy() && !bCut && Steps.IsValidIndex(SipStep) && Steps.IsValidIndex(SipStep + 1) && Current <= SipStep; }

	/** Bring a food item to the mouth and bite it Bites times (OnBite gets the share left). */
	bool Eat(const FReachItem& Item, int32 Bites, TFunction<void(float)> OnBite, TFunction<void()> OnDone);

	/** The held item goes to the pocket (destroyed there) and the hand goes back to the animation. */
	void Stow(TFunction<void()> OnStowed);

	/** Held item: let go where it is (it drops; physics if it has any). */
	void Drop();

	AActor* HeldItem() const { return Held.Get(); }

	/**
	 * Keep the hand in Hold (blending over its BlendTime) until ClearHold; a reach (Take, Drink...) runs over it and the hold comes
	 * back after. Every system that keeps a hold sets it again every frame and names itself (Owner): when two want the hand in
	 * the same frame (a snagged kite's line in the fist and the feed bag equipped) the higher Priority wins that frame (the same
	 * one: the later call), and the switch blend starts only when the hold the hand goes to really changes, never again toward
	 * the pose it is already blending to (restarted every frame it froze the hand in the old pose). ClearHold(Owner) lets go of
	 * that owner's hold only (nullptr: whoever's).
	 */
	void SetHold(const FHeroHoldPose& Hold, const UObject* InOwner = nullptr, EHeroHoldPriority InPriority = EHeroHoldPriority::Carry);
	void ClearHold(const UObject* InOwner = nullptr);
	bool IsHolding() const { return bHold; }
	/** The hold is Owner's (set by it and the one the hand shows now): what it puts on the palm (a bag, seeds) goes there only then. */
	bool HoldIsFrom(const UObject* Who) const { return bHold && HoldOwner == Who && ShownOwner == Who && !bShowOverride; }
	/** Another owner keeps the ordinary hold (the one asking waits: its things stay in the pocket). */
	bool HoldTakenByOther(const UObject* Who) const { return bHold && HoldOwner != Who; }
	/**
	 * A hold that wins over SetHold while it is set (the diary in the hand: ULyudGameScreen sets it every frame from where the book is):
	 * placed exactly in the look's frame (the eyes, the look's yaw and pitch clamped to -45..20 times PitchFollow), without the
	 * ordinary hold's lag. Whoever keeps an ordinary hold leaves its things out of the hand meanwhile (HasOverrideHold).
	 * Owner and Priority as with SetHold: one owner's override per frame, the blend only when it is handed to another owner (or
	 * set again after a clear while the hand was still up in it), and ClearOverrideHold(Owner) clears only Owner's.
	 */
	void SetOverrideHold(const FHeroHoldPose& Hold, const UObject* InOwner = nullptr, EHeroHoldPriority InPriority = EHeroHoldPriority::Carry);
	void ClearOverrideHold(const UObject* InOwner = nullptr);
	bool HasOverrideHold() const { return bOverride; }
	bool OverrideIsFrom(const UObject* Who) const { return bOverride && OverrideOwner == Who; }
	/**
	 * The left hand to a pose of its own while the right one does something else (the lighter brought up to the cigarette the
	 * right fingers hold at the lips): placed exactly in the look's frame as an override is (Pos, FingerDir, PalmNormal for the
	 * left palm: X the fingers, Z out of the palm), its fingers closing by Curl, blending in and out over BlendTime. Set every
	 * frame while wanted; one owner at a time (ClearLeftHold(Owner) lets go of that owner's only).
	 */
	void SetLeftHold(const FHeroHoldPose& Hold, const UObject* InOwner);
	void ClearLeftHold(const UObject* InOwner);
	float LeftHoldWeight() const { return LeftW; }
	FVector LeftHoldNormal() const { return LeftNormalW; }
	FVector LeftHoldFinger() const { return LeftFingerW; }
	/**
	 * A short touch of something in the world (a light switch pressed, a door's handle taken, a window's latch turned): the
	 * hand goes to the palm frame Palm / FingerDir / PalmNormal (world, cm; PalmNormal out of the palm, toward what it
	 * touches) over a quarter second, its fingers closing by Curl, stays there Seconds in all and goes back to the animation.
	 * Kept in place while the hero turns (an override in the look's frame, set every frame here, owned by Owner). False when
	 * the hand is not free: a reach, another override, a hold held out or gripped (the palm with seeds, a kite's line in the
	 * fist), the bars or the rungs. A thing only carried (a Carry hold: the feed bag at the hip, a kite's reel) gives way when
	 * bOverCarry: its owner sees the override and puts it away for the touch (HasOverrideHold), and takes it back after, so
	 * the bare hand is what touches the door. A touch the player did not ask for (the hand on a railing) passes false: it
	 * leaves the bag where it is.
	 */
	bool Touch(const FVector& Palm, const FVector& FingerDir, const FVector& PalmNormal, float Curl, float Seconds, const UObject* InOwner,
		bool bOverCarry = true);
	/** Touch toward a point: the palm faces Target from the right shoulder, fingers up, a few cm short of it. False (no
	 *  touch: a hand waved in the air reads worse than none) when it is farther than MaxReach from the shoulder or behind him. */
	bool TouchToward(const FVector& Target, float Curl, float Seconds, const UObject* InOwner, float MaxReach = 72.f, bool bOverCarry = true);
	bool IsTouching() const { return TouchLeft > 0.f; }
	/** Whose the hand is now, for the engine runs (lyud.Run.Interact, docs/interact_run.md): the touch's, the override's, the
	 *  ordinary hold's and the left hand's owner; null when there is none of that (or it was set with no owner). */
	const UObject* GetTouchOwner() const { return TouchLeft > 0.f ? TouchOwner : nullptr; }
	const UObject* GetOverrideOwner() const { return bOverride ? OverrideOwner : nullptr; }
	const UObject* GetHoldOwner() const { return bHold ? HoldOwner : nullptr; }
	const UObject* GetLeftOwner() const { return bLeftHold ? LeftOwner : nullptr; }
	/** How far the hand is in the hold (0 the animation's own hand, 1 there). */
	float HoldWeight() const { return HoldW; }
	/** The palm frame the hold puts the hand in this frame (world): the palm's centre on the skin, out of the palm. */
	FVector HoldPalm() const { return HoldPalmW; }
	FVector HoldNormal() const { return HoldNormalW; }
	FVector HoldFinger() const { return HoldFingerW; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The reach pose the animation is being fed this frame (for tests). */
	const FHeroReachPose& GetPose() const { return Pose; }

	/** For tests: pose the hero's body meshes as if Reach was given, without running the game. */
	void DebugForcePose(const FHeroReachPose& InPose);

	/**
	 * Headless test of the reach solver: poses Hero (its mesh set, no game running) with the right hand sent to Palm (world,
	 * with FingerDir / PalmNormal, closing on the capsule ShapeCenter/ShapeAxis/HalfLength/Radius) and returns the bones' world
	 * positions as "name x y z" lines, first with the reach, then (after "---") the plain animation.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hero")
	static FString DebugReachTest(AHeroCharacter* Hero, FVector Palm, FVector FingerDir, FVector PalmNormal, float Curl,
		FVector ShapeCenter, FVector ShapeAxis, float ShapeHalfLength, float ShapeRadius, float LookPitch);

private:
	/** Where the item goes in a step: in the world or relative to the eyes (yaw frame), with an orientation. */
	struct FKey
	{
		bool bHead = false;
		FVector Pos = FVector::ZeroVector;     // world cm, or (forward, right, up) from the eye
		FQuat Rot = FQuat::Identity;           // world, or relative to the yaw frame
		float HandBack = 0.f;                  // cm the palm stays off the item, along -PalmNormal
		float Weight = 1.f;
		float Curl = 0.f;
		/** A drink's keys at the mouth (bHead only): above 0 the key is in the look's frame (the yaw and the look's pitch held
		 *  to -45..20) rather than the level yaw frame, so the bottle keeps its distance from the lens however the view is
		 *  pitched, and the head tips up toward DrinkViewPitch by this share (lyud.Camera.Motion of the way). */
		float Look = 0.f;
	};
	struct FStep
	{
		float Duration = 0.5f;
		FKey Target;
		TFunction<void()> OnStart;
		TFunction<void()> OnEnd;
		TFunction<void(float)> OnProgress;    // 0..1 within the step
		bool bAimCamera = false;
	};

	struct FGrip
	{
		FVector PalmLocal, FingerLocal, NormalLocal;
	};

	void Begin(const FReachItem& Item, bool bFromPocket);
	void PlanGrip(const FReachItem& Item);
	FKey CarryKey(const FReachItem& Item, float Weight = 1.f) const;
	FKey MouthKey(const FReachItem& Item, float Tilt, float Weight = 1.f) const;
	FKey PocketKey(const FReachItem& Item) const;
	FQuat HeldRotation(const FReachItem& Item, const FVector& NewUp, const FVector& FaceDir) const;
	void EvalKey(const FKey& K, FVector& OutItemPos, FQuat& OutItemRot) const;
	void AttachHeld();
	void Finish();
	void PushPose();
	FTransform YawFrame() const;
	/** YawFrame pitched with the look (its pitch held to -45..20): a key with Look above 0 is placed in it. */
	FTransform LookFrame() const;
	/** A drink tips the head up while the bottle is at the mouth (the keys' Look), from the pitch it began at, and back. */
	bool bDrinkLift = false;
	float DrinkPitch0 = 0.f;
	/** The item came out of the pocket (Drink, Eat): made hidden by the caller, it is shown when the fingers close on it. */
	bool bPocketItem = false;

	TObjectPtr<AHeroCharacter> Hero;
	TArray<FStep> Steps;
	/** A Drink's steps: the first one up to the mouth and the sip itself (CutShort); INDEX_NONE for any other move. */
	int32 MouthStep = INDEX_NONE;
	int32 SipStep = INDEX_NONE;
	bool bCut = false;
	int32 Current = 0;
	float StepTime = 0.f;
	FKey From;
	FReachItem Item;
	/** The item's shape in its own frame (Item0Rot at Center), moved with the item every frame. */
	FReachShape LocalShape;
	static FReachShape ShapeOf(const FReachItem& Item);
	FGrip Grip;
	FQuat Item0Rot;
	TWeakObjectPtr<AActor> Held;
	FHeroReachPose Pose;
	bool bLocked = false;
	/** Whose look and move input Begin locked: Finish gives it back to the same controller (the hero may have another one,
	 *  or none, by then: the player turned into a bird in the middle of a reach). */
	TWeakObjectPtr<class APlayerController> LockedPC;
	bool bPoseForced = false;
	void TickHold(float DeltaTime);
	FHeroHoldPose Hold;
	bool bHold = false;
	FHeroHoldPose Override;
	bool bOverride = false;
	/** Who set the hold and the override, at what priority, and whether it was set since the last tick (the priority counts
	 *  within one frame: next frame whoever sets first may have it again). */
	const UObject* HoldOwner = nullptr;
	const UObject* OverrideOwner = nullptr;
	EHeroHoldPriority HoldPriority = EHeroHoldPriority::Carry;
	EHeroHoldPriority OverridePriority = EHeroHoldPriority::Carry;
	bool bHoldSetNow = false;
	bool bOverrideSetNow = false;
	/** The override was cleared since the last tick (set again while the hand was still up in it: a switch). */
	bool bOverrideCleared = false;
	/** The pose the hand was last sent to (the target of the blend) and whose it was: a switch starts only when that changes. */
	struct FHoldSig
	{
		FVector Pos = FVector::ZeroVector;
		FVector FingerDir = FVector::ForwardVector;
		FVector PalmNormal = FVector::UpVector;
		float Curl = 0.f;
		float LeftFist = 0.f;
	};
	FHoldSig ShownSig;
	const UObject* ShownOwner = nullptr;
	bool bShownValid = false;
	/** Seconds since the last switch began (the switch is not restarted faster than this: a pose flipping every frame between
	 *  two would hold the hand in neither). */
	float SinceSwitch = 1.f;
	/** Touch's palm frame (world), how long it is kept and whose it is. */
	void TickTouch();
	FVector TouchPalm = FVector::ZeroVector;
	FVector TouchFinger = FVector::UpVector;
	FVector TouchNormal = FVector::ForwardVector;
	float TouchCurl = 0.f;
	float TouchLeft = 0.f;
	const UObject* TouchOwner = nullptr;
	/** The left hand's own pose (SetLeftHold) and how far the hand is in it. */
	FHeroHoldPose LeftHold;
	const UObject* LeftOwner = nullptr;
	bool bLeftHold = false;
	float LeftW = 0.f;
	float LeftIdle = 0.f;
	FVector LeftPalmW = FVector::ZeroVector;
	FVector LeftNormalW = FVector::UpVector;
	FVector LeftFingerW = FVector::ForwardVector;
	/** Moves LeftW and finds the left palm (world) for this frame; WriteLeft puts it into Pose. */
	void TickLeft(float DeltaTime);
	void WriteLeft();
	/** Seconds since the hold / the override was last set (a named owner's lapses when it stops setting it). */
	float HoldIdle = 0.f;
	float OverrideIdle = 0.f;
	/** The hold the hand shows (and fades out of when both are cleared): the override (true) or the ordinary one. */
	bool bShowOverride = false;
	/** A change of what the hand does while it is up (feed bag to open palm, one thing in the hand for another, a hold
	 *  handed over to a reach): the pose fades from SwitchFrom (mesh space, as it was) over SwitchBlendTime instead of
	 *  jumping in one frame. SwitchW 1 all the old pose .. 0 done. */
	void StartSwitchBlend();
	void ApplySwitchBlend(float DeltaTime);
	FHeroReachPose SwitchFrom;
	float SwitchW = 0.f;
	float HoldW = 0.f;
	FVector HoldEye = FVector::ZeroVector;
	FRotator HoldLook = FRotator::ZeroRotator;
	bool HoldLookValid = false;
	FVector HoldPalmW = FVector::ZeroVector;
	FVector HoldNormalW = FVector::UpVector;
	FVector HoldFingerW = FVector::ForwardVector;
	float PoseWeight = 0.f;
};

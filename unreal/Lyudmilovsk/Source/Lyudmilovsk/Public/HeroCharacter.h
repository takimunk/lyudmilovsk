#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HeroCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
class USkeletalMesh;
class USkeletalMeshComponent;
class UHeroShadowMesh;
class ULyudSwimComponent;
class UHeroBikeComponent;
class UHeroReachComponent;

/**
 * The player, seen from inside: the hero's whole body (SK_Hero: the Zoomer in Murmuration's clothes)
 * stands in the world and the camera sits at its eyes, as in Murmuration's first person. The head is
 * hidden (an invisible copy that follows the pose casts the shadow, head and all), looking down shows your
 * chest, arms, trousers and shoes. The body turns with the look the way a person does: standing
 * still the head and chest turn first and the feet follow past ~35 degrees, walking it faces where
 * you look. Movement is the template's: WASD / arrows run at 6 m/s, Shift walks, Space jumps, the mouse
 * looks; the template's locomotion clips animate the body. C (toggle) or Ctrl (held) crouches. In the sea he swims and
 * dives (ULyudSwimComponent: C / Ctrl go under, the move follows the look under water, Space rises).
 *
 * Look, move and jump use the template's own Enhanced Input actions and mapping contexts exactly as
 * TP_FirstPersonCharacter does (same scaling, no smoothing); Shift is read from the key. Other
 * actors' key bindings (E, F, Tab...) keep working alongside.
 */
UCLASS(config = Game)
class LYUDMILOVSK_API AHeroCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AHeroCharacter();

	/** The shadow's full body (head and all): the look's hair and cap sit on its head (ULyudLook). */
	UHeroShadowMesh* GetShadowBody() const { return ShadowBody.Get(); }
	/** The swimming component (no component search for callers asking every frame). */
	ULyudSwimComponent* GetSwim() const;

	UPROPERTY(EditAnywhere, Category = "Hero")
	TSoftObjectPtr<USkeletalMesh> BodyMesh;

	/** How far the shoes' thick soles reach below the body's floor (the mesh is lifted by this), cm. */
	UPROPERTY(EditAnywhere, Category = "Hero")
	float SoleDrop = 4.4f;

	UPROPERTY(EditAnywhere, Category = "Hero|Movement")
	float WalkSpeed = 290.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Movement")
	float RunSpeed = 600.f;

	/** Crouched (C toggles, Ctrl held): down on the haunches for sneaking up on birds; Shift creeps slower still. */
	UPROPERTY(EditAnywhere, Category = "Hero|Movement")
	float CrouchSpeed = 110.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Movement")
	float CrouchCreepSpeed = 55.f;

	/** The capsule's half height crouched (standing: CharacterStandard's), cm. */
	UPROPERTY(EditAnywhere, Category = "Hero|Movement")
	float CrouchHalfHeight = 72.f;

	/** How far into the crouch the body is (0 standing, 1 down), eased toward bIsCrouched. */
	float GetCrouchAlpha() const { return CrouchAlpha; }
	/** How far the body has gone down onto a seat (0 standing .. 1 seated; LyudSitFeel::Landed: the hips are on it). */
	float GetSitAlpha() const { return SitAlpha; }
	/** Crouch or stand up as if C was pressed (tests, and the way back from being a bird). */
	void SetCrouchToggled(bool bOn) { bCrouchToggled = bOn; }
	bool IsCrouchToggled() const { return bCrouchToggled; }

	/** How far a reach wants the body down (0..1, UHeroReachComponent for low items); the body crouches to the deeper of this and the crouch. */
	void SetReachCrouch(float Target) { ReachCrouchTarget = FMath::Clamp(Target, 0.f, 1.f); }

	/** Sits down on a bench seat that moves with Base (a train's car): SeatLocal is the seat's frame on Base (origin on
	 *  the floor under the cushion's front edge, X the way the sitter faces), SeatZ the cushion's height, cm. The hero
	 *  stays on it, carried with Base, until StandUp (any step, Space, or the seat's own key). */
	void SitOn(USceneComponent* Base, const FTransform& SeatLocal, float SeatZ);
	/** Where StandUp puts the feet, in the seat's frame (cm; the default a step forward off a bench). A chair at a table stands
	 *  up beside or behind itself: set after SitOn. */
	void SetStandUpOffset(const FVector& SeatFrameOffset) { StandOffset = SeatFrameOffset; }
	/** The same, getting up onto ExitLocal (a floor point in Base's frame, cm) instead of a step forward: a booth's seat
	 *  has its table in front, the way out is to the aisle. */
	void SitOn(USceneComponent* Base, const FTransform& SeatLocal, float SeatZ, const FVector& ExitLocal);
	/** The seat leans and rocks (a fair ride's swing chair or boat): set after SitOn, the body takes the seat frame's whole
	 *  rotation (it leans with the chair, the hips stay on the cushion) and the view ViewShare (0..1) of that lean, so the
	 *  horizon tips a little with the ride but not the whole way (a camera rolled with the chair is hard on the stomach).
	 *  Cleared when he gets up; without it a seat keeps him upright, turned only by its yaw. */
	void SetSeatTilt(float ViewShare) { SeatTiltView = FMath::Clamp(ViewShare, 0.f, 1.f); }
	/** Gets up and steps off the seat, forward (or onto the seat's exit). */
	void StandUp();
	/** The visible body's step off the seat (a moment behind the capsule after StandUp) ends at once: it is where the
	 *  capsule is. Anything that takes the mesh's relative transform as its rest (getting on a bike) calls this first. */
	void SettleStandUp() { EndStandGlide(true); }
	bool IsSeated() const { return SeatBase.IsValid(); }
	/** Puts the body on the seat's frame as it is now. A seat that something moves after the hero's own tick (a dinghy:
	 *  the yacht school ticks after the actors) calls this when it has moved it, so that he does not trail it by a frame. */
	void SyncSeat() { if (IsSeated()) { KeepSeated(); } }
	/** The cushion's height over the seat frame's floor (cm; a bed's surface when lying on one). */
	float GetSeatZ() const { return SeatZ; }
	/** Where his body (the capsule's middle) would stand if he got up now: off the seat as StandUp puts him, beside the
	 *  bike as getting off it does, at the foot or over the top of a ladder he climbs, else where he is. The save keeps this,
	 *  not the cushion, the saddle or the rungs. */
	FVector GetStandUpSpot() const;
	/** While seated, the seat's own use of the move keys (a rowing boat's oars: W/S row, A/D turn) instead of a step getting up,
	 *  and its say on Space getting up (false: not here, the hero stays seated). Cleared when the hero gets up. */
	TFunction<void(const FVector2D&)> SeatMove;
	TFunction<bool()> SeatLeave;
	/** On a bicycle (getting on, riding, getting off: UHeroBikeComponent moves the body), or leading one by the bars. */
	bool IsOnBike() const;
	bool IsLeadingBike() const;
	/** The right hand belongs to something else's own pose: the bars of a bike ridden or led, a ladder's rungs, the strokes in
	 *  the water. A thing held there would ride on the bar or the rung (the arm poses win over a hold): it is put away or hidden. */
	bool IsHandTaken() const;
	/** The bike / reach component if the hero has one (FindComponentByClass, remembered: the hero asks several times a frame). */
	UHeroBikeComponent* FindBike() const;
	UHeroReachComponent* FindReach() const;
	/** The ladder climber if the hero has one (remembered as FindBike: read on every frame of input). */
	class ULyudLadderClimber* FindClimber() const;
	/** The way the body faces (a bike turns it). */
	void SetBodyYaw(float Yaw) { BodyYaw = Yaw; }
	/** Keep the body at its yaw whatever the look (on a ladder: ULyudLadderClimber). */
	void HoldBodyYaw(bool bHold) { bBodyYawHeld = bHold; }
	/** The seat's frame in the world now (identity when not seated). */
	FTransform SeatWorld() const;

	/** Narrows the view toward Zoom (1 the normal field of view, 0.6 a third closer), eased over a second or so: a bird
	 *  eating from the palm is looked at closely. */
	void SetViewZoom(float Zoom) { ViewZoomTarget = FMath::Clamp(Zoom, 0.3f, 1.f); }

	/** Scales the walk, run and crouch speeds ReadInput sets every frame (1 normal; ULyudTopiMind slows him in the dunes). */
	void SetSpeedScale(float Scale) { SpeedScale = FMath::Clamp(Scale, 0.05f, 1.f); }
	float GetSpeedScale() const { return SpeedScale; }
	/** A second, separate scale on the same speeds: deep snow off the paths (ULyudWinterSubsystem::Wade). Kept apart from
	 *  SpeedScale so the dunes or the skates and the snow don't undo each other. */
	void SetWadeScale(float Scale) { WadeScale = FMath::Clamp(Scale, 0.05f, 1.f); }
	/** Scales the speed the legs' clips see (1 normal; on skates the body glides faster than the strides go, 0 a pure glide). */
	void SetAnimSpeedScale(float Scale) { AnimSpeedScale = FMath::Max(0.f, Scale); }

	UPROPERTY(EditAnywhere, Category = "Hero|Input")
	TSoftObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditAnywhere, Category = "Hero|Input")
	TSoftObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditAnywhere, Category = "Hero|Input")
	TSoftObjectPtr<UInputAction> MouseLookAction;
	UPROPERTY(EditAnywhere, Category = "Hero|Input")
	TSoftObjectPtr<UInputAction> JumpAction;
	/** Added if the player controller hasn't already. */
	UPROPERTY(EditAnywhere, Category = "Hero|Input")
	TArray<TSoftObjectPtr<UInputMappingContext>> MappingContexts;

	UPROPERTY(EditAnywhere, Category = "Hero|Look")
	float PitchMin = -80.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Look")
	float PitchMax = 83.f;

	/** Horizontal field of view; looking steeply down it widens by FovLookDownExtra (the eye sees its
	 *  own chest and shoes in a far wider field than the screen's). */
	UPROPERTY(EditAnywhere, Category = "Hero|Look")
	float Fov = 90.f;

	UPROPERTY(EditAnywhere, Category = "Hero|Look")
	float FovLookDownExtra = 16.f;

	/** The eye point in the world (between the eyes, after the animation). */
	FVector EyeLocation() const;

	/** Where the eyes are when the hero stands upright, whatever the body does now (a reach's crouch
	 *  and lean move EyeLocation; anything placed relative to the head uses this, or it chases itself). */
	FVector StandingEyeLocation() const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Hero")
	TObjectPtr<UCameraComponent> Camera;

	/** The full body, invisible, only for the shadow (the visible one has no head); it copies the body's pose. */
	UPROPERTY(VisibleAnywhere, Category = "Hero")
	TObjectPtr<UHeroShadowMesh> ShadowBody;

	/** Swimming, diving and the breath. */
	UPROPERTY(VisibleAnywhere, Category = "Hero")
	TObjectPtr<ULyudSwimComponent> Swim;

private:
	void ReadInput(float DeltaSeconds);
	void AddMappingContexts();
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void TurnBody(float DeltaSeconds);
	void FeedAnimation(float DeltaSeconds);

	float BodyYaw = 0.f;
	bool bBodyYawHeld = false;
	/** Eyes relative to the actor while standing upright (cached when no reach bends the body). */
	FVector StandEyeOffset = FVector(10.f, 0.f, 66.f);
	double Distance = 0.0;
	double IdleTime = 0.0;
	bool bWantsWalk = false;
	bool bCrouchToggled = false;
	float CrouchAlpha = 0.f;
	float ReachCrouchTarget = 0.f;
	float ReachCrouch = 0.f;
	float ViewZoomTarget = 1.f;
	float ViewZoom = 1.f;
	float SpeedScale = 1.f;
	float WadeScale = 1.f;
	float AnimSpeedScale = 1.f;
	double SwimClock = 0.0;
	bool bHeadShown = false;
	void OnJumpPressed();
	void KeepSeated();
	TWeakObjectPtr<USceneComponent> SeatBase;
	FTransform SeatLocal;
	float SeatZ = 42.f;
	TOptional<FVector> SeatExit;
	/** SetSeatTilt's share of the seat's lean the view takes; negative: the seat keeps him upright. */
	float SeatTiltView = -1.f;
	/** The seat's lean now: its rotation against the upright one of its yaw (identity on an upright seat). */
	FQuat SeatTilt() const;
	float SitAlpha = 0.f;
	/** Sitting down the body moves from where he stood onto the seat (and turns to face out of it) over SitGlideSeconds,
	 *  eased with the sit pose, instead of jumping there: where it started (in the seat base's frame) and how far it is
	 *  (1: on the seat). */
	FVector SitGlideFrom = FVector::ZeroVector;
	float SitGlideYaw = 0.f;
	float SitGlideT = 1.f;
	/** Getting up the capsule is put on its feet off the seat at once (it has to walk and collide); the far case (a seat's
	 *  exit more than a stride off) is a cut of the view instead: the eyes' jump, fading out (CalcCamera). */
	FVector StandEyeJump = FVector::ZeroVector;
	float StandEyeT = 1.f;
	/** Within a stride the visible body (and with it the eyes and the shadow) lags behind the capsule instead and rises
	 *  and steps off the cushion on an eased curve over StandGlideSeconds: the seat's body point and the stand spot, kept
	 *  in the seat base's frame (a moving train or cabin leaves a world point behind), the mesh's rest offset, and how far
	 *  the step is (1: done; nothing is written to the mesh then). TickStandGlide. */
	void TickStandGlide(float DeltaSeconds);
	void EndStandGlide(bool bRestoreMesh);
	TWeakObjectPtr<USceneComponent> StandGlideBase;
	FVector StandGlideFrom = FVector::ZeroVector;
	FVector StandGlideTo = FVector::ZeroVector;
	FVector StandGlideMeshRest = FVector::ZeroVector;
	float StandGlideT = 1.f;
	FVector StandOffset = FVector(38.f, 0.f, 0.f);
	TEnumAsByte<ECollisionEnabled::Type> SeatedCollision = ECollisionEnabled::QueryAndPhysics;
	/** Between SitOn and StandUp: the capsule's collision and the walking are off. SeatBase alone cannot tell (it is weak:
	 *  a seat that is destroyed under the hero would leave him seated on nothing, with no collision and no movement). */
	bool bSeatHeld = false;
	void LeaveLostSeat();
	/** FindBike / FindReach: what was found, and how many components the hero had when it last looked (a new one: look again). */
	mutable TWeakObjectPtr<UHeroBikeComponent> BikeCache;
	mutable TWeakObjectPtr<UHeroReachComponent> ReachCache;
	mutable TWeakObjectPtr<class ULyudLadderClimber> ClimberCache;
	mutable int32 ClimberScanCount = -1;
	mutable int32 BikeScanCount = -1;
	mutable int32 ReachScanCount = -1;
	/** EyeLocation's bones (eye_l, eye_r) as mesh bone indices, found once per body mesh: it is asked a few dozen times a
	 *  frame (the camera, the hand, the prompts of everything near), each time two socket searches and three name lookups.
	 *  INDEX_NONE while the mesh has no eyes or has sockets of those names (then the sockets are asked, as before). */
	mutable TWeakObjectPtr<const USkeletalMesh> EyeBonesMesh;
	mutable int32 EyeBoneL = INDEX_NONE;
	mutable int32 EyeBoneR = INDEX_NONE;
	mutable bool bEyeSockets = false;

	/** The view's own feel on foot, laid over the eyes in CalcCamera (docs/audits/hero_camera_feel_1222.md; lyud.Camera.*):
	 *  the walk clip's head bob kept only in part (the eyes over the feet, split by a low pass into the slow movement and the
	 *  step's bob), a stair's step or a kerb taken in a glide instead of a jump (FloorOffset), a landing's dip by the fall's
	 *  speed and a small settle as a run stops (Dip), a ladder's rhythm per rung. All off (the bare eyes, as before) while
	 *  seated, getting up, on a bicycle or on a ladder's blend; every amplitude scales with LyudMotion::CameraMotion. */
	void FeelCamera(float DeltaTime, struct FMinimalViewInfo& OutResult);
	/** The eyes over the feet in the body's frame (right, up), low-passed, and the low pass's own velocity. */
	FVector2D FeelLow = FVector2D::ZeroVector;
	FVector2D FeelLowVel = FVector2D::ZeroVector;
	/** How much of the bob's split applies (0 standing still or not on foot, 1 walking). */
	float FeelWeight = 0.f;
	/** A step's height still to be glided (cm, view below/above the eyes) and its spring's velocity. */
	float FloorOffset = 0.f;
	float FloorOffsetVel = 0.f;
	/** The landing's and the stop's dip (cm, down negative) and its spring's velocity. */
	float FeelDip = 0.f;
	float FeelDipVel = 0.f;
	/** Last view's feet height, capsule half height, vertical speed, movement mode, eased ground speed, game time. */
	double FeelFeetZ = 0.0;
	float FeelHalfH = 0.f;
	float FeelVelZ = 0.f;
	uint8 FeelMode = 0;
	float FeelRecentSpeed = 0.f;
	bool bFeelSettleArmed = false;
	double FeelTime = -1.0;
};

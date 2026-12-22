#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Birds/BirdSpecies.h"
#include "BirdActor.generated.h"

class USkeletalMeshComponent;
class UBirdAnimInstance;
class UAnimSequence;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBirdActionFinished, ABirdActor*, Bird, EBirdState, State);

/**
 * One bird up close: its species' skeletal mesh (/Game/Birds/<Id>/SK_<Id>, four LODs by screen size) and clips, played
 * by state. It only animates: whoever owns it (bird life, befriending, the bird's own flight) moves the actor and says
 * what the bird is doing. Forward +X, up +Z, the origin between the feet when perched.
 *
 *   SetState(Fly) flaps at the species' wingbeat rate and, by its flight style, mixes in the dips of tits and finches,
 *   the glides of thrushes, gulls, pigeons and swifts. SetVelocity scales hop / walk to the ground speed (no foot
 *   sliding) and the wingbeat to climbing. SetLookTarget aims the head (fast, in small jerks like a bird's).
 *   One-shot states (Peck Eat Preen Call Takeoff Land) end in OnActionFinished and go on by themselves
 *   (Takeoff -> Fly, Land -> Perch, the rest back to what the bird was doing).
 *   SetFlightInput is for a bird the player flies: wings and tail follow the controls instead of the flight style.
 *
 * Winter plumage (species.json winterMonths) is picked from the game calendar on SetSpecies; Sex picks the female's plumage,
 * size and tail where they differ.
 * Console: Bird.Spawn <Id> [state] spawns one in front of the camera (testing).
 */
UCLASS()
class LYUDMILOVSK_API ABirdActor : public AActor
{
	GENERATED_BODY()

public:
	ABirdActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bird")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** Species id (species.json); set before BeginPlay or call SetSpecies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	FName Species = TEXT("Starling");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	EBirdState InitialState = EBirdState::Perch;

	/** Male or female: her plumage where it differs (species.json dimorphism), her size, a swallow's shorter streamers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	EBirdSex Sex = EBirdSex::Male;

	/** The player's bird: the detailed body SK_<Id>_Hero (~3x the feathers, 4096 atlas) when the species has one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	bool bHeroBody = false;

	/** Random phase / pauses (birds of one flock must not move in lockstep). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	int32 Seed = 0;

	UPROPERTY(BlueprintAssignable, Category = "Bird")
	FOnBirdActionFinished OnActionFinished;

	UFUNCTION(BlueprintCallable, Category = "Bird")
	bool SetSpecies(FName Id);

	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetSex(EBirdSex NewSex);

	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetState(EBirdState NewState, float BlendTime = 0.15f);

	UFUNCTION(BlueprintPure, Category = "Bird")
	EBirdState GetState() const { return State; }

	/** World velocity, cm/s. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetVelocity(FVector WorldVelocity) { Velocity = WorldVelocity; }

	/** Its life's hop clock (one hop per unit, every frame while it is driven): the Hop clip is played on it, one hop of the
	 *  clip per lunge of the body. Without it (the player's bird) Hop and Walk play at speed / StrideCm. */
	void SetGroundPhase(float Phase) { GroundPhase = Phase; GroundPhaseAge = 0.f; }

	/** Coming in to land (its life, every frame of its Land): metres still to the spot. The Land clip then goes by the
	 *  distance (the glide, the flare a metre out, the feet put down on the spot) instead of the clock, however long the last
	 *  metres take: by the clock it was over 0.7 s in and the bird came down the last metre or two standing in the air.
	 *  The distances go by the bird's size (full flare 0.7 m out for a sparrow, 1 m a pigeon, 2.2 m a swan; Tick). */
	void SetLandingDistance(float Metres) { LandLeft = Metres; }
	/** Down on the spot: a Land still playing plays its settle (quickly), then Next; in any other state Next at once. */
	void LandThen(EBirdState Next);

	/** Off the ground now (a flushed bird, one its life launches at once): Takeoff from FromFrac of the clip (0.3: the legs
	 *  finishing their push as the body leaves) instead of from the crouch, then Fly as usual. (A plain SetState(Takeoff)
	 *  crouches and springs for 0.18 s, the clip's feet leaving at 0.36 of its 0.5 s: bird life's sim holds a near bird on
	 *  the spot as long, LyudBirds::TakeoffSpring.) */
	void Launch(float FromFrac);

	/** Aim the head at a world point (bActive false lets it go back to the clip's own head). */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetLookTarget(FVector WorldPoint, bool bActive = true);

	/** Opens the beak and calls once (bird life plays the sound). */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void PlayCall() { SetState(EBirdState::Call); }

	/** A bird the player flies: Flap 0..1 (0 glides), Fold 0..1 (wings in: a dive), Bank and Pitch -1..1. Call every
	 *  frame while flying; the clip mix follows. bPlayerControl false hands the wings back to the flight style. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetFlightInput(float Flap01, float Fold01, float Bank, float Pitch, bool bPlayerControl = true);

	/** The player's wings, tail and legs set directly (call every frame; ~0.25 s after the last call the clips take them
	 *  back). Spread 0 folded .. 1 spread; Stroke the phase 0..1 (0..0.5 the downstroke, 0 the top); StrokeAmp 0 glides ..
	 *  1 a full beat; Flare, TailFan, LegsDown 0..1. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetWingPose(float SpreadL, float SpreadR, float StrokeL, float StrokeR, float StrokeAmp, float Flare, float TailFan, float LegsDown);
	/** With SetWingPose, in the air (0..1): a part-folded wing stays out to the side, swept back in its own plane, and
	 *  does not swing down the flank toward the standing fold. TailFan below 0 (to -1) closes the tail tighter than the bind pose. */
	void SetWingLevel(float Level01);

	/** Seen from its own eye: hides the skull feathers (the material slot "Skull") and keeps the bill and the eyes' rims,
	 *  holds LOD0, keeps the bounds wide enough with the camera inside, and sweeps the wings forward by ViewSweepDeg and
	 *  down by ViewDroopRad at the shoulders (so they reach into the screen's edges). Needs a body with HasFirstPersonBody. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetFirstPerson(bool bOn);

	/** The first-person sweep and droop, changed every frame if need be (cheap: no LOD / section work). */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetViewSweep(float SweepDeg, float DroopRad);

	/** The player looking down or round: the neck raised and stretched, the head moved by Reach (world, cm) times
	 *  Lift (0..1) from where the clip has it, up and back over the body. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetNeckLift(float Lift, FVector Reach) { NeckLift = FMath::Clamp(Lift, 0.f, 1.f); NeckReach = Reach; }

	/** Perched on a branch: the toes close round it (a point on its axis, its direction, its radius; world, cm).
	 *  bOn false lets go. The actor's origin (between the feet) should be on top of the branch. */
	UFUNCTION(BlueprintCallable, Category = "Bird")
	void SetGrip(bool bOn, FVector AxisPoint, FVector Direction, float Radius, float Amount = 1.f);

	/** What the weather has it doing (bird life's EWeathering, or the cold): Puff 0..1 fluffed up, the wings pressed to
	 *  the fold; Duck 0..1 the head drawn down into the shoulders. Eased in and out by the body, shown while it stands. */
	void SetWeathering(float Puff, float Duck) { PuffWant = FMath::Clamp(Puff, 0.f, 1.f); DuckWant = FMath::Clamp(Duck, 0.f, 1.f); }

	/** Afloat: the legs tucked up, the body down to its water line (FloatDepth x the hip's height above the feet; the
	 *  actor's origin on the water), a gentle paddling bob by its speed. Eased in and out (out of the water up the shore). */
	void SetSwim(bool bOn, float FloatDepth = 0.8f) { bSwimWant = bOn; SwimDepth = FMath::Clamp(FloatDepth, 0.f, 1.5f); }

	/** The hips' height over the feet in the bind pose (mesh units, cm). */
	float GetHipCm() const { return HipCm; }

	/** Where a foot bone is now (world), e.g. "toes_L", "toetip_R"; zero if there is no such bone. */
	FVector GetBoneWorld(FName Bone) const;

	/** Where something held in the bill sits (world) and the way the bill points: the mesh's "beak" socket if it has one,
	 *  else just past the jaw bone along head-to-jaw. False without the bones. */
	bool GetBillHold(FVector& OutAt, FVector& OutAlong) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	float ViewSweepDeg = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	float ViewDroopRad = 0.2f;

	/** Feral pigeon colour morph (hero body): -1 picks one from the seed by how common it is in a city flock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bird")
	int32 Morph = -1;

	/** The bird's eyes: the middle of eye_l and eye_r, looking where the head looks. */
	UFUNCTION(BlueprintPure, Category = "Bird")
	FTransform GetEyeTransform() const;

	UFUNCTION(BlueprintPure, Category = "Bird")
	const FBirdSpecies& GetSpeciesData() const { return Data; }

	/** Where its life has it this frame (the life's renderer, every frame; not the player's bird). With lyud.Anim.Smooth
	 *  the body turns with a beginning and an end instead of snapping round (a hop's turn, the heading read off a
	 *  velocity that wobbles), noses up and down gently, and in the air banks into its turns as far as the turn and its
	 *  speed ask (tan bank = speed x turn rate / g). */
	void Place(const FVector& Location, float YawDeg, float PitchDeg, bool bAirborne);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool bPlaced = false;
	FVector PlacedAt = FVector::ZeroVector;
	float ShownYaw = 0.f, ShownPitch = 0.f, ShownRoll = 0.f, YawVel = 0.f, PitchVel = 0.f, RollVel = 0.f;
	/** The frame's length, smoothed: the wings never beat faster than the frames can show (TickFlight). */
	float FrameDt = 1.f / 60.f;
	FBirdSpecies Data;
	EBirdState State = EBirdState::Perch;
	EBirdState Resume = EBirdState::Perch;
	FVector Velocity = FVector::ZeroVector;
	float GroundPhase = 0.f;
	float GroundPhaseAge = 1e3f;
	/** SetLandingDistance's metres (below 0: the Land clip plays by the clock). */
	float LandLeft = -1.f;
	/** The next loop starts at its frame 0, not somewhere random: Takeoff ends on Flap's frame 0 and Land on Idle's. */
	bool bJoinStart = false;
	/** A small bird turning on the spot does it in a hop (Place): seconds into the hop (below 0: none), its yaws, its
	 *  length, and the beat before the next one. */
	float TurnHopT = -1.f, TurnHopFrom = 0.f, TurnHopTo = 0.f, TurnHopLen = 0.12f, TurnHopRest = 0.f;
	/** The head bone (SetSpecies), and the eye a watching bird looks with (+1 / -1; Tick). */
	int32 HeadBone = INDEX_NONE;
	float LookEye = 1.f;
	bool bLookActive = false;
	FVector LookWorld = FVector::ZeroVector;
	FVector LookShown = FVector::ZeroVector;   // component space, where the head is pointed now
	float LookWeight = 0.f;
	float LookHold = 0.f;                        // the head stays put this long, then jerks to the target
	float LookTilt = 0.f;
	bool bPlayer = false;
	bool bFirstPerson = false;
	float NeckLift = 0.f;
	FVector NeckReach = FVector::ZeroVector;
	bool bGrip = false;
	FVector GripPoint = FVector::ZeroVector, GripDir = FVector::YAxisVector;
	float GripRadius = 1.f;
	float GripAmount = 1.f;                      // how far the toes close (1 round the branch; less: partly, a guess)
	float PuffWant = 0.f, DuckWant = 0.f, PuffShown = 0.f, DuckShown = 0.f;   // SetWeathering, eased (linear, shown smoothstepped)
	bool bSwimWant = false;
	float SwimDepth = 0.8f, SwimShown = 0.f, PaddlePhase = 0.f;
	float HipCm = 0.f;                           // the hips above the feet in the bind pose (mesh units), from SetSpecies
	void TickRest(UBirdAnimInstance* A, float DeltaSeconds);
	float WingPoseAge = 1e3f;
	void ApplyMorph();
	float InFlap = 1.f, InFold = 0.f, InBank = 0.f, InPitch = 0.f;
	float FlightPhase = 0.f;                     // the flight style's burst / pause cycle
	float FlightSegment = 0.f;
	bool bFlightBurst = true;
	float StateTime = 0.f;
	FRandomStream Rng;
	/** Eating from the palm (Eat, as long as its life eats): bouts of pecks, a look up to swallow, now and then a glance
	 *  aside, entered with a moment looking down at the seeds. EatBeat: 0 pecking, 1 the look down before a bout, 2 the
	 *  look up, 3 the glance. EatPause: s left of a beat that is not a peck. */
	uint8 EatBeat = 0;
	int32 EatPecks = 0;
	float EatPause = 0.f;
	bool bEatGaze = false;
	FVector EatGaze = FVector::ZeroVector;        // the head's target then, in the actor's frame (cm)
	void EatStart(uint8 Beat, float BlendTime);
	void EatNext();

	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequence>> Clips;

	UBirdAnimInstance* Anim() const;
	UAnimSequence* Clip(FName Name) const;
	/** The species' materials for this sex and season (MI_<Id>_<Kind>[_Female][Winter] when there are such). */
	void ApplyPlumage();
	void StartClip(EBirdState S, float BlendTime);
	void TickFlight(float DeltaSeconds);
	static bool IsOneShot(EBirdState S);
};

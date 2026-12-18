#pragma once

// The weekend fair's things as the hand holds them (docs/weekend_fair.md "In the hand"): a candy apple on its stick, candy
// floss, the rooster lollipop, a paper cone of sugared nuts, a balloon on its string, a pinwheel, a paper lantern. Built from
// the engine's shapes in the item's tint (ALyudGoodsItem calls Build for the looks with a handle: ELyudItemLook Stick, Lolly,
// PaperCone, Balloon, Pinwheel, Lantern); the sweets are eaten as every food is (ULyudFoodSubsystem, with the grip from
// here), the toys are carried by ULyudFairToys and move by themselves (ULyudFairToyMotion).
//
// Frames: each is built round its handle: the actor's origin is the middle of what the fist closes on, +Z up the stick or
// the string, the stick's flat sweets face +X, a pinwheel's axle is +Y. In the palm (FLyudHandThing's frame: X the fingers,
// Z out of the palm, the thumb +Y) the handle runs across the palm and the thing stands out of the thumb's side: carried
// thumb up, as a candy apple is.

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"
#include "LyudFairGoods.generated.h"

class ALyudGoodsItem;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** How a fair thing sits in the fist and goes to the mouth (or up before the face: a toy). Poses in the look's frame. */
struct FLyudFairGrip
{
	/** Where the actor sits in the palm. */
	FTransform InPalm = FTransform::Identity;
	/** Actor frame: the point that goes to the lips whole and nearly eaten (a toy: the point brought up before the face). */
	FVector MouthFull = FVector::ZeroVector;
	FVector MouthEmpty = FVector::ZeroVector;
	/** The hand carrying it (the sweets keep the food's place for Pos and take the turn of the fist) and at the mouth. */
	FHeroHoldPose Carry;
	FHeroHoldPose Mouth;
	/** cm along the look at a use: a bite goes in; a toy is not pushed (0). */
	float Push = 1.4f;
};

namespace LyudFairGoods
{
	/** Builds Def's look on Item when it is one of the handled looks (false: not one of them, Item untouched). */
	bool Build(ALyudGoodsItem& Item, const FLyudItemDef& Def);
	/** A look held by its handle in the fist. */
	bool HasHandle(ELyudItemLook Look);
	/** The look of a fair toy (balloon, pinwheel, lantern): carried in the hand by ULyudFairToys, never eaten. */
	bool IsToy(ELyudItemLook Look);
	/** The grip of item Id (false: it has no handled look). */
	bool Grip(FName Id, FLyudFairGrip& Out);
}

/** What a toy's moving part does. */
enum class ELyudFairToyKind : uint8
{
	/** A balloon over the hand: the string trails in the air the hand moves through and in the wind, and sways slowly. */
	Float,
	/** A lantern under the hand: a short pendulum, and it glows after sunset. */
	Hang,
	/** A pinwheel: turns with the air along its axle (the walk, the wind) and fast when blown on. */
	Spin,
};

/**
 * The part of a fair toy that moves by itself. Float and Hang: this component is the pivot at the grip, the rest hangs on it and
 * it is turned in the world every frame (up for a balloon, down for a lantern) whatever the hand does; Spin: it is the wheel and
 * turns about its own Y.
 * Ticks after the animation (the hand bone has moved), only while the toy exists (in the hand, on a counter). The air: the
 * local wind (ULyudWindSubsystem::GetLocalWind, asked four times a second) less the toy's own motion.
 */
UCLASS(NotBlueprintable)
class LYUDMILOVSK_API ULyudFairToyMotion : public USceneComponent
{
	GENERATED_BODY()

public:
	ULyudFairToyMotion();

	/** Length: from the grip to the balloon's or lantern's middle (cm). A pinwheel's component is the wheel itself (its axle
	 *  local Y, the blades on it). Glow and Light: the lantern's lit shell (shown after sunset) and its light. */
	void Setup(ELyudFairToyKind InKind, float InLength, UStaticMeshComponent* InGlow = nullptr, UPointLightComponent* InLight = nullptr);
	/** Blown on (the pinwheel at the lips): Strength 1 a short puff. */
	void Blow(float Strength);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void StepSwing(float Dt, const FVector& AirRel, const FVector& Accel);
	void StepGlow(float Dt);

	ELyudFairToyKind Kind = ELyudFairToyKind::Float;
	float Length = 70.f;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glow;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;

	/** The pivot's world motion (cm/s, cm/s^2, filtered), and where it was. */
	FVector LastPos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	FVector Acc = FVector::ZeroVector;
	bool bHasLast = false;
	/** The wind here, world cm/s (asked every WindEvery seconds). */
	FVector Wind = FVector::ZeroVector;
	float WindIn = 0.f;
	/** The swing: the tip's sideways offset per unit of length (world X, Y) and its rate. */
	FVector2D Swing = FVector2D::ZeroVector;
	FVector2D SwingRate = FVector2D::ZeroVector;
	/** Pinwheel: the angle (rad), its rate (rad/s) and a puff's extra. */
	float Angle = 0.f;
	float Rate = 0.f;
	float Puff = 0.f;
	/** Lantern: how lit (0..1) and when to look at the sun again. */
	float Lit = 0.f;
	float SunIn = 0.f;
	float NightWant = 0.f;
	/** Its own phase for the slow sways (from where it was made). */
	float Phase = 0.f;
};

#pragma once

#include "CoreMinimal.h"

struct FCompactPose;

/** One solid piece of an item: a sphere, a capsule (along its local Z) or a box, posed by Xf (no scale), cm. */
struct FReachPrim
{
	enum class EKind : uint8 { Sphere, Capsule, Box };
	EKind Kind = EKind::Sphere;
	FTransform Xf;
	float Radius = 4.f;
	float HalfLength = 0.f;
	FVector Extent = FVector(4.f);

	float Distance(const FVector& P) const;
};

/**
 * What a hand closes on: the item's own solid shape, any item, as the union of a few primitives (taken
 * from its collision, or its bounds when it has none). The palm finds its real surface and each finger
 * folds until its skin touches it, so a bottle, an apple, a box or a book are held as they are shaped.
 */
struct FReachShape
{
	TArray<FReachPrim, TInlineAllocator<4>> Prims;

	bool IsEmpty() const { return Prims.Num() == 0; }
	/** Distance from P to the surface (negative inside). */
	float Distance(const FVector& P) const;
	/** Outward surface normal near P (the distance's gradient). */
	FVector Normal(const FVector& P) const;
	/** Where a ray from Start toward Target first meets the surface (sphere tracing); false if it misses. */
	bool Trace(const FVector& Start, const FVector& Target, FVector& OutHit) const;
	FReachShape Transformed(const FTransform& T) const;
	FBox Bounds() const;

	void AddCapsule(const FVector& Center, const FVector& Axis, float HalfLength, float Radius);
};

/**
 * Where the hero's right hand should be, in the mesh component space (the animation thread reads it).
 * The hand is pulled to Palm with Weight (0 = the animation's own hand); the upper body leans forward
 * (Posture) as far as the arm needs to get there, the hips and feet stay put.
 */
struct FHeroReachPose
{
	float Weight = 0.f;
	/** Palm centre and its frame: FingerDir from the wrist to the knuckles, PalmNormal out of the palm. */
	FVector Palm = FVector::ZeroVector;
	FVector FingerDir = FVector::ForwardVector;
	FVector PalmNormal = FVector::UpVector;
	/** 0 the fingers hang loose, 1 they close until they touch Shape (or all the way, with no shape). */
	float Curl = 0.f;
	bool bHasShape = false;
	FReachShape Shape;
	/** How much the upper body may lean to get the hand there (0 stand still). */
	float PostureWeight = 1.f;
	/** 0..1: the left hand's fingers close into a fist round something it holds (a stunt kite's other handle), wherever
	 *  the left arm is; 0 leaves the left hand to the animation. */
	float LeftFist = 0.f;
	/** The ring and little fingers' own closing (0..1), the index and middle ones keeping Curl: a cigarette between two
	 *  straight fingers, the other two tucked in. Below 0: as Curl. */
	float OuterCurl = -1.f;
	/** The left hand sent to a palm frame of its own (a lighter held up to the cigarette): 0 leaves the left arm to the
	 *  animation. Mesh space, as Palm/FingerDir/PalmNormal; its fingers close by LeftFist. */
	float LeftWeight = 0.f;
	FVector LeftPalm = FVector::ZeroVector;
	FVector LeftFingerDir = FVector::ForwardVector;
	FVector LeftPalmNormal = FVector::UpVector;
	/** What the left fingers close on (mesh space), when the left hold has a shape (the camera's other end, the book's
	 *  other half, the guitar's neck, the lighter): ApplyLeftArm closes them on it by LeftCurl, each finger stopping where its
	 *  skin meets it, instead of the fixed fold of ApplyLeftFist (LeftFist then only carries the right hold's own). */
	bool bHasLeftShape = false;
	float LeftCurl = 0.f;
	FReachShape LeftShape;

	bool IsActive() const { return Weight > 0.001f; }
};

/** A palm frame in the mesh component space (cm); NormalSign is the calibration of "out of the palm" for this skeleton. */
struct FPalmFrame
{
	FVector Palm = FVector::ZeroVector;
	FVector FingerDir = FVector::ForwardVector;
	FVector PalmNormal = FVector::UpVector;
	float NormalSign = 1.f;
	bool bValid = false;
};

/** The hero's reach, solved on the animation pose (the bone names are the hero's skeleton: UE mannequin style). */
namespace HandReach
{
	/** Bend the upper body forward so the right shoulder can reach Reach.Palm; hips and feet stay put. Call before the look. */
	void ApplyPosture(FCompactPose& Pose, const FHeroReachPose& Reach);

	/** Right arm to the palm, the hand turned to the palm frame, the fingers closed on the shape. Call after the look. */
	void ApplyArm(FCompactPose& Pose, const FHeroReachPose& Reach, const FPalmFrame& AnimPalm);

	/** A deep crouch on the pose as it is (standing or walking): the hips go down Drop cm and back, the back leans
	 *  forward, the legs bend so each foot stays where the animation put it, flat. Alpha 0 leaves the pose alone. */
	void ApplyCrouch(FCompactPose& Pose, float Alpha, float Drop);
	/** Seated on a bench SeatZ cm over the floor (the mesh's origin under the seat's front edge): hips back onto the
	 *  cushion, feet forward under the knees, hands on the thighs. */
	void ApplySit(FCompactPose& Pose, float Alpha, float SeatZ);
	/** How far behind the seat's front edge the hips rest, how high over the cushion, how far forward the feet go, cm. */
	constexpr float SitBack = 24.f;
	constexpr float SitHipOverSeat = 9.f;
	constexpr float SitFeetForward = 26.f;

	/** The right hand's palm in the pose as it is now (the animation's own): what a reach blends in from and out to. */
	FPalmFrame CurrentPalm(const FCompactPose& Pose);

	/** The left hand's fingers folded Amount (0..1) of the way into a fist, the thumb over them, about the palm's own axes
	 *  as the animation has the hand (the arm is not moved). */
	void ApplyLeftFist(FCompactPose& Pose, float Amount);

	/** The left arm to Reach's left palm frame (LeftWeight of the way from the animation's), the hand turned to it; with a
	 *  left shape its fingers close on it here (by LeftCurl), else they are ApplyLeftFist's. Call after the look. */
	void ApplyLeftArm(FCompactPose& Pose, const FHeroReachPose& Reach);
}

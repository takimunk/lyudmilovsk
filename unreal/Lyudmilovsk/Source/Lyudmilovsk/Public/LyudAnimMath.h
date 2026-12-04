#pragma once

#include "CoreMinimal.h"
#include "BoneContainer.h"
#include "BoneIndices.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"

/** Small pose helpers shared by the anim code. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudAnimMath
{
	/** Bone's reference-pose rotation in component space. */
	inline FQuat RefCS(const FBoneContainer& Bones, FCompactPoseBoneIndex B)
	{
		FQuat Q = FQuat::Identity;
		for (FCompactPoseBoneIndex I = B; I.IsValid(); I = Bones.GetParentBoneIndex(I))
		{
			Q = Bones.GetRefPoseTransform(I).GetRotation() * Q;
		}
		return Q;
	}

	/** A bone's transform in component space, by walking up its parents in the local-space pose. */
	inline FTransform ComponentSpace(const FCompactPose& P, FCompactPoseBoneIndex B)
	{
		FTransform T = P[B];
		for (FCompactPoseBoneIndex Up = P.GetParentBoneIndex(B); Up.IsValid(); Up = P.GetParentBoneIndex(Up))
		{
			T = T * P[Up];
		}
		return T;
	}

	/** The right palm's frame from the hand's bones (as BirdTame's HandPalm): X the fingers, Z out of the palm, world.
	 *  False (Out untouched) without a body or its hand_r / middle_01_r bones. */
	inline bool RightPalmFromBones(const USkeletalMeshComponent* Body, const FVector& Normal, const FVector& Finger, FTransform& Out)
	{
		if (!Body || Body->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE || Body->GetBoneIndex(TEXT("middle_01_r")) == INDEX_NONE)
		{
			return false;
		}
		const FVector Wrist = Body->GetBoneLocation(TEXT("hand_r")), Knuckle = Body->GetBoneLocation(TEXT("middle_01_r"));
		const FVector Fd = (Knuckle - Wrist).GetSafeNormal(UE_SMALL_NUMBER, Finger);
		const FVector Across = Body->GetBoneLocation(TEXT("thumb_01_r")) - Body->GetBoneLocation(TEXT("pinky_01_r"));
		FVector Pn = FVector::CrossProduct(Across, Fd).GetSafeNormal(UE_SMALL_NUMBER, Normal);
		// out of the palm is the way the hold asked for (a closed fist hides the thumb tip, so it can't tell)
		if (FVector::DotProduct(Pn, Normal) < 0.f)
		{
			Pn = -Pn;
		}
		Out = FTransform(FRotationMatrix::MakeFromZX(Pn, Fd).ToQuat(), Wrist + (Knuckle - Wrist) * 0.6f);
		return true;
	}
}

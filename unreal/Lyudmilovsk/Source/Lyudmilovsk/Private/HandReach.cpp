#include "HandReach.h"
#include "LyudAnimMath.h"
#include "SitFeelModel.h"

#include "BonePose.h"

namespace
{
	const FName HandReachPelvis(TEXT("pelvis"));
	const FName UpperArm(TEXT("upperarm_r"));
	const FName LowerArm(TEXT("lowerarm_r"));
	const FName HandReachHand(TEXT("hand_r"));
	const FName Thumb[] = { TEXT("thumb_01_r"), TEXT("thumb_02_r"), TEXT("thumb_03_r") };
	const FName Pinky(TEXT("pinky_01_r"));
	/** From the bones to the skin of the hero's palm and fingers, cm (SK_Hero's MakeHuman hand). */
	constexpr float HandReachPalmSkin = 1.7f;
	constexpr float HandReachFingerSkin = 0.9f;
	const FName HandReachMiddle[] = { TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r") };

	/** The fingers: bones from the knuckle out and how far each joint folds at a full closure (degrees). */
	struct FFingerDef { TArray<FName, TInlineAllocator<3>> Bones; TArray<float, TInlineAllocator<3>> MaxFold; float TipLength; };
	const TArray<FFingerDef>& Fingers()
	{
		static const TArray<FFingerDef> F = {
			{ { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r") }, { 75.f, 90.f, 60.f }, 2.2f },
			{ { TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r") }, { 75.f, 90.f, 60.f }, 2.4f },
			{ { TEXT("ring_01_r") }, { 150.f }, 5.f },
			{ { TEXT("pinky_01_r") }, { 150.f }, 4.2f },
		};
		return F;
	}

	/** The left hand's fingers (the right's, mirrored) and the palm's bones (wrist, middle knuckle, thumb root, thumb tip, pinky root). */
	const TArray<FFingerDef>& FingersL()
	{
		static const TArray<FFingerDef> F = {
			{ { TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l") }, { 75.f, 90.f, 60.f }, 2.2f },
			{ { TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l") }, { 75.f, 90.f, 60.f }, 2.4f },
			{ { TEXT("ring_01_l") }, { 150.f }, 5.f },
			{ { TEXT("pinky_01_l") }, { 150.f }, 4.2f },
			{ { TEXT("thumb_01_l"), TEXT("thumb_02_l"), TEXT("thumb_03_l") }, { 50.f, 40.f, 35.f }, 2.4f },
		};
		return F;
	}
	const FName PalmL[] = { TEXT("hand_l"), TEXT("middle_01_l"), TEXT("thumb_01_l"), TEXT("thumb_03_l"), TEXT("pinky_01_l") };

	/** Bone names the posture passes look up every evaluation: made once, not an FName from text each time. */
	namespace BoneName
	{
		const FName calf_l(TEXT("calf_l"));
		const FName calf_r(TEXT("calf_r"));
		const FName foot_l(TEXT("foot_l"));
		const FName foot_r(TEXT("foot_r"));
		const FName hand_l(TEXT("hand_l"));
		const FName hand_r(TEXT("hand_r"));
		const FName head(TEXT("head"));
		const FName lowerarm_l(TEXT("lowerarm_l"));
		const FName lowerarm_r(TEXT("lowerarm_r"));
		const FName spine_01(TEXT("spine_01"));
		const FName spine_02(TEXT("spine_02"));
		const FName spine_03(TEXT("spine_03"));
		const FName thigh_l(TEXT("thigh_l"));
		const FName thigh_r(TEXT("thigh_r"));
		const FName upperarm_l(TEXT("upperarm_l"));
		const FName upperarm_r(TEXT("upperarm_r"));
	}

	FCompactPoseBoneIndex HandReachFind(const FBoneContainer& Bones, FName Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}

	void SetComponentSpace(FCompactPose& P, FCompactPoseBoneIndex B, const FTransform& CS)
	{
		const FCompactPoseBoneIndex Up = P.GetParentBoneIndex(B);
		P[B] = Up.IsValid() ? CS.GetRelativeTransform(LyudAnimMath::ComponentSpace(P, Up)) : CS;
	}

	/** Turns a bone (and so everything below it) about its own joint by Delta, a rotation in component space. */
	void RotateBone(FCompactPose& P, FCompactPoseBoneIndex B, const FQuat& Delta)
	{
		FTransform CS = LyudAnimMath::ComponentSpace(P, B);
		CS.SetRotation((Delta * CS.GetRotation()).GetNormalized());
		SetComponentSpace(P, B, CS);
	}

	FVector Loc(const FCompactPose& P, FCompactPoseBoneIndex B)
	{
		return LyudAnimMath::ComponentSpace(P, B).GetLocation();
	}

	/** Bends a two-bone limb so its end reaches Target (clamped to the limb's length); Pole is the way the joint bends out. */
	void TwoBoneIK(FCompactPose& P, FCompactPoseBoneIndex A, FCompactPoseBoneIndex B, FCompactPoseBoneIndex C, const FVector& Target, const FVector& Pole)
	{
		const FVector a = Loc(P, A), b = Loc(P, B), c = Loc(P, C);
		const float L1 = (b - a).Size(), L2 = (c - b).Size();
		const FVector ToTarget = Target - a;
		const float Dist = FMath::Clamp((float)ToTarget.Size(), FMath::Abs(L1 - L2) + 0.5f, L1 + L2 - 0.05f);
		const FVector U = ToTarget.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		const float CosA = FMath::Clamp((L1 * L1 + Dist * Dist - L2 * L2) / (2.f * L1 * Dist), -1.f, 1.f);
		const float SinA = FMath::Sqrt(1.f - CosA * CosA);
		FVector N = Pole - U * FVector::DotProduct(Pole, U);
		if (N.SizeSquared() < 1e-4f)
		{
			N = (b - a) - U * FVector::DotProduct(b - a, U);
		}
		N = N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector NewB = a + U * (L1 * CosA) + N * (L1 * SinA);
		RotateBone(P, A, FQuat::FindBetweenVectors(b - a, NewB - a));
		const FVector b2 = Loc(P, B), c2 = Loc(P, C);
		RotateBone(P, B, FQuat::FindBetweenVectors(c2 - b2, (a + U * Dist) - b2));
	}

	/** The fingers' bones, the palm frame and everything else the hand solve reads, found once per call. */
	struct FHand
	{
		FCompactPoseBoneIndex Upper, Lower, Wrist, MiddleKnuckle, ThumbBase, PinkyBase;

		explicit FHand(const FBoneContainer& Bones)
			: Upper(HandReachFind(Bones, UpperArm)), Lower(HandReachFind(Bones, LowerArm)), Wrist(HandReachFind(Bones, HandReachHand))
			, MiddleKnuckle(HandReachFind(Bones, HandReachMiddle[0])), ThumbBase(HandReachFind(Bones, Thumb[0])), PinkyBase(HandReachFind(Bones, Pinky))
		{
		}
		bool IsValid() const { return Upper.IsValid() && Lower.IsValid() && Wrist.IsValid() && MiddleKnuckle.IsValid() && ThumbBase.IsValid() && PinkyBase.IsValid(); }
	};

	FPalmFrame PalmOf(const FCompactPose& P, const FHand& H, float NormalSign)
	{
		FPalmFrame F;
		const FVector Wrist = Loc(P, H.Wrist), Knuckle = Loc(P, H.MiddleKnuckle);
		F.FingerDir = (Knuckle - Wrist).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector Across = Loc(P, H.ThumbBase) - Loc(P, H.PinkyBase);
		Across -= F.FingerDir * FVector::DotProduct(Across, F.FingerDir);
		Across = Across.GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		F.PalmNormal = FVector::CrossProduct(Across, F.FingerDir) * NormalSign;
		F.Palm = Wrist + F.FingerDir * (0.6f * (Knuckle - Wrist).Size());
		F.NormalSign = NormalSign;
		F.bValid = true;
		return F;
	}

	float DistanceToShape(const FReachShape& S, const FVector& P)
	{
		return S.Distance(P);
	}

	/** A finger bent by Fold (0..1 of its full curl) about Axis: joints and tip in component space. */
	void FingerPoints(const FCompactPose& P, const FFingerDef& F, const TArray<FCompactPoseBoneIndex, TInlineAllocator<3>>& Idx, const FVector& Axis,
		float Fold, const FVector& FingerDir, TArray<FVector, TInlineAllocator<4>>& Out)
	{
		Out.Reset();
		TArray<FVector, TInlineAllocator<4>> Joint;
		for (FCompactPoseBoneIndex B : Idx)
		{
			Joint.Add(Loc(P, B));
		}
		// the tip lies one segment beyond the last joint (a finger of one bone has no further joint to measure)
		FVector Seg = Joint.Num() > 1 ? (Joint.Last() - Joint[Joint.Num() - 2]) : FingerDir * F.TipLength;
		Seg = Seg.GetSafeNormal() * F.TipLength;
		Joint.Add(Joint.Last() + Seg);
		// fold each joint about its own pivot, the folds of the joints before it carrying it along
		TArray<FVector, TInlineAllocator<4>> Pos = Joint;
		for (int32 J = 0; J < Idx.Num(); ++J)
		{
			const FQuat Q(Axis, FMath::DegreesToRadians(F.MaxFold[J] * Fold));
			for (int32 K = J + 1; K < Pos.Num(); ++K)
			{
				Pos[K] = Pos[J] + Q.RotateVector(Pos[K] - Pos[J]);
			}
		}
		Out = Pos;
	}

	/**
	 * Closes one finger: folded about Axis0 (its sign the one that brings the tip toward Toward) until its skin meets Shape,
	 * Closing at most; without a shape (nullptr) 0.9 of Closing. Either hand: the right one's ApplyArm, the left one's
	 * ApplyLeftArm.
	 */
	void HandReachCloseFinger(FCompactPose& Pose, const FBoneContainer& Bones, const FFingerDef& F, const FVector& Axis0, const FVector& Toward,
		const FVector& FingerDir, const FReachShape* Shape, float Closing)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<3>> Idx;
		for (FName N : F.Bones)
		{
			Idx.Add(HandReachFind(Bones, N));
			if (!Idx.Last().IsValid())
			{
				return;
			}
		}
		// the sign of the axis: the one that brings the tip toward the palm side
		TArray<FVector, TInlineAllocator<4>> A, B;
		FingerPoints(Pose, F, Idx, Axis0, 0.f, FingerDir, A);
		FingerPoints(Pose, F, Idx, Axis0, 0.5f, FingerDir, B);
		const FVector Axis = (B.Last() - Toward).SizeSquared() < (A.Last() - Toward).SizeSquared() ? Axis0 : -Axis0;
		float Amount = 0.9f * Closing;
		if (Shape)
		{
			Amount = 1.f;
			// the points already on the shape with the finger open (food lying across the palm over the fingers' roots) do not
			// stop it: counted, they held every finger flat under a braid or a cob in the carry pose
			TArray<bool, TInlineAllocator<24>> Start;
			TArray<FVector, TInlineAllocator<4>> Pts;
			auto TouchAt = [&](float At, bool bRecordStart) -> bool
			{
				FingerPoints(Pose, F, Idx, Axis, At, FingerDir, Pts);
				bool bTouch = false;
				int32 N = 0;
				for (int32 K = 1; K < Pts.Num() && !bTouch; ++K)
				{
					// along each bone, not only at the joints: a ~3 cm bone steps over a thin board (a book's cover) between them
					for (const float S : { 0.25f, 0.5f, 0.75f, 1.f })
					{
						const bool bOn = DistanceToShape(*Shape, FMath::Lerp(Pts[K - 1], Pts[K], S)) <= HandReachFingerSkin;   // the bone line is FingerSkin inside the finger's skin
						if (bRecordStart)
						{
							Start.Add(bOn);
						}
						else
						{
							bTouch |= bOn && !(Start.IsValidIndex(N) && Start[N]);
						}
						++N;
					}
				}
				return bTouch;
			};
			TouchAt(0.f, true);
			constexpr float FoldStep = 0.04f;
			for (float T = FoldStep; T <= 1.f; T += FoldStep)
			{
				if (TouchAt(T, false))
				{
					// the first touch lies within this step: halved three times, the skin stops on the surface (within ~0.005
					// of a fold) instead of anywhere up to a whole step inside it (~9 degrees of a long finger's three joints,
					// a centimetre at its tip: the fingertips sank into an apple or a reel's handle)
					float Lo = T - FoldStep, Hi = T;
					for (int32 Half = 0; Half < 3; ++Half)
					{
						const float Mid = 0.5f * (Lo + Hi);
						if (TouchAt(Mid, false))
						{
							Hi = Mid;
						}
						else
						{
							Lo = Mid;
						}
					}
					// a touch firm on the surface, not hovering at it
					Amount = Hi + 0.01f;
					break;
				}
			}
			Amount = FMath::Min(Amount, Closing);
		}
		for (int32 J = 0; J < Idx.Num(); ++J)
		{
			RotateBone(Pose, Idx[J], FQuat(Axis, FMath::DegreesToRadians(F.MaxFold[J] * Amount)));
		}
	}
}

float FReachPrim::Distance(const FVector& P) const
{
	const FVector L = Xf.InverseTransformPositionNoScale(P);
	switch (Kind)
	{
	case EKind::Sphere:
		return (float)L.Size() - Radius;
	case EKind::Capsule:
		return (float)(L - FVector(0.f, 0.f, FMath::Clamp((float)L.Z, -HalfLength, HalfLength))).Size() - Radius;
	default:
	{
		const FVector Q = L.GetAbs() - Extent;
		const FVector Outside(FMath::Max(Q.X, 0.0), FMath::Max(Q.Y, 0.0), FMath::Max(Q.Z, 0.0));
		return (float)Outside.Size() + FMath::Min((float)Q.GetMax(), 0.f);
	}
	}
}

float FReachShape::Distance(const FVector& P) const
{
	float D = TNumericLimits<float>::Max();
	for (const FReachPrim& Pr : Prims)
	{
		D = FMath::Min(D, Pr.Distance(P));
	}
	return D;
}

FVector FReachShape::Normal(const FVector& P) const
{
	constexpr float E = 0.2f;
	const FVector G(Distance(P + FVector(E, 0, 0)) - Distance(P - FVector(E, 0, 0)),
		Distance(P + FVector(0, E, 0)) - Distance(P - FVector(0, E, 0)),
		Distance(P + FVector(0, 0, E)) - Distance(P - FVector(0, 0, E)));
	return G.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
}

bool FReachShape::Trace(const FVector& Start, const FVector& Target, FVector& OutHit) const
{
	const FVector Dir = (Target - Start).GetSafeNormal();
	const float Len = (float)(Target - Start).Size() + 50.f;
	float T = 0.f;
	for (int32 i = 0; i < 128 && T < Len; ++i)
	{
		const FVector P = Start + Dir * T;
		const float D = Distance(P);
		if (D < 0.05f)
		{
			OutHit = P;
			return true;
		}
		T += FMath::Max(D, 0.05f);
	}
	return false;
}

FReachShape FReachShape::Transformed(const FTransform& T) const
{
	FReachShape Out;
	for (FReachPrim Pr : Prims)
	{
		Pr.Xf = Pr.Xf * FTransform(T.GetRotation(), T.GetTranslation());
		Out.Prims.Add(Pr);
	}
	return Out;
}

FBox FReachShape::Bounds() const
{
	FBox B(ForceInit);
	for (const FReachPrim& Pr : Prims)
	{
		const FVector E = Pr.Kind == FReachPrim::EKind::Box ? Pr.Extent
			: Pr.Kind == FReachPrim::EKind::Capsule ? FVector(Pr.Radius, Pr.Radius, Pr.HalfLength + Pr.Radius) : FVector(Pr.Radius);
		B += FBox(-E, E).TransformBy(Pr.Xf);
	}
	return B;
}

void FReachShape::AddCapsule(const FVector& Center, const FVector& Axis, float HalfLength, float Radius)
{
	FReachPrim Pr;
	Pr.Kind = HalfLength > 0.01f ? FReachPrim::EKind::Capsule : FReachPrim::EKind::Sphere;
	Pr.Xf = FTransform(FRotationMatrix::MakeFromZ(Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat(), Center);
	Pr.HalfLength = HalfLength;
	Pr.Radius = Radius;
	Prims.Add(Pr);
}

namespace HandReach
{
	FPalmFrame CurrentPalm(const FCompactPose& Pose)
	{
		const FHand H(Pose.GetBoneContainer());
		if (!H.IsValid())
		{
			return FPalmFrame();
		}
		// "out of the palm" is the side the thumb tip sits on (the thumb folds in front of the palm in any
		// relaxed hand). Judging it by where the palm faces in the animation flipped with the clip, and then
		// the hand turned its back to the item and the fingers folded the wrong way.
		FPalmFrame F = PalmOf(Pose, H, 1.f);
		const FCompactPoseBoneIndex ThumbTip = HandReachFind(Pose.GetBoneContainer(), Thumb[2]);
		const FVector Tip = ThumbTip.IsValid() ? Loc(Pose, ThumbTip) : Loc(Pose, H.ThumbBase);
		if (FVector::DotProduct(Tip - F.Palm, F.PalmNormal) < 0.f)
		{
			F = PalmOf(Pose, H, -1.f);
		}
		return F;
	}

	void ApplyLeftFist(FCompactPose& Pose, float Amount)
	{
		const float A = FMath::Clamp(Amount, 0.f, 1.f);
		if (A < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Wrist = HandReachFind(Bones, PalmL[0]), Knuckle = HandReachFind(Bones, PalmL[1]), ThumbRoot = HandReachFind(Bones, PalmL[2]),
			ThumbTip = HandReachFind(Bones, PalmL[3]), PinkyRoot = HandReachFind(Bones, PalmL[4]);
		if (!Wrist.IsValid() || !Knuckle.IsValid() || !ThumbRoot.IsValid() || !PinkyRoot.IsValid())
		{
			return;
		}
		// the palm's frame as the animation has it; "out of the palm" the side the thumb tip is on (as CurrentPalm)
		const FVector W = Loc(Pose, Wrist), K = Loc(Pose, Knuckle);
		const FVector Fd = (K - W).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		FVector Across = Loc(Pose, ThumbRoot) - Loc(Pose, PinkyRoot);
		Across = (Across - Fd * FVector::DotProduct(Across, Fd)).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		FVector Pn = FVector::CrossProduct(Across, Fd);
		const FVector Palm = W + Fd * (0.6f * (K - W).Size());
		const FVector Tip = ThumbTip.IsValid() ? Loc(Pose, ThumbTip) : Loc(Pose, ThumbRoot);
		if (FVector::DotProduct(Tip - Palm, Pn) < 0.f)
		{
			Pn = -Pn;
		}
		const FVector Curl = FVector::CrossProduct(Fd, Pn).GetSafeNormal();
		const TArray<FFingerDef>& Defs = FingersL();
		for (int32 D = 0; D < Defs.Num(); ++D)
		{
			const FFingerDef& F = Defs[D];
			const bool bThumb = D == Defs.Num() - 1;
			TArray<FCompactPoseBoneIndex, TInlineAllocator<3>> Idx;
			for (FName N : F.Bones)
			{
				Idx.Add(HandReachFind(Bones, N));
				if (!Idx.Last().IsValid())
				{
					break;
				}
			}
			if (Idx.Num() == 0 || !Idx.Last().IsValid())
			{
				continue;
			}
			// the sign of the axis that brings the tip in toward the palm (the thumb swings across it, about its normal)
			const FVector Axis0 = bThumb ? Pn : Curl;
			const FVector Toward = bThumb ? Palm + Pn * 3.f - Fd * 2.f : Palm + Pn * 6.f;
			TArray<FVector, TInlineAllocator<4>> P0, P1;
			FingerPoints(Pose, F, Idx, Axis0, 0.f, Fd, P0);
			FingerPoints(Pose, F, Idx, Axis0, 0.5f, Fd, P1);
			const FVector Axis = (P1.Last() - Toward).SizeSquared() < (P0.Last() - Toward).SizeSquared() ? Axis0 : -Axis0;
			// a fist round a handle, not a fist on nothing: as far as the right hand closes on its reel's
			const float Fold = 0.8f * A;
			for (int32 J = 0; J < Idx.Num(); ++J)
			{
				RotateBone(Pose, Idx[J], FQuat(Axis, FMath::DegreesToRadians(F.MaxFold[J] * Fold)));
			}
		}
	}

	void ApplyPosture(FCompactPose& Pose, const FHeroReachPose& Reach)
	{
		const float W = FMath::Clamp(Reach.Weight, 0.f, 1.f) * Reach.PostureWeight;
		if (W < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FHand H(Bones);
		const FCompactPoseBoneIndex Spine[] = { HandReachFind(Bones, BoneName::spine_01), HandReachFind(Bones, BoneName::spine_02), HandReachFind(Bones, BoneName::spine_03) };
		if (!H.IsValid() || !Spine[0].IsValid() || !Spine[1].IsValid() || !Spine[2].IsValid())
		{
			return;
		}
		// only the body above the legs bends: the feet stay where they stand, no crouch (Dima: just lean
		// and reach). The least forward bend about the lower spine that brings the shoulder within the arm's
		// length of the wrist target, the head not ending up over the hand.
		const FVector Shoulder = Loc(Pose, H.Upper);
		const float ArmLength = (float)((Loc(Pose, H.Lower) - Shoulder).Size() + (Loc(Pose, H.Wrist) - Loc(Pose, H.Lower)).Size());
		const FVector Pivot = Loc(Pose, Spine[0]);
		const float PalmReach = 0.6f * (float)(Loc(Pose, H.MiddleKnuckle) - Loc(Pose, H.Wrist)).Size();
		const FVector WristTarget = Reach.Palm - Reach.FingerDir * PalmReach;
		const FCompactPoseBoneIndex HeadBone = HandReachFind(Bones, BoneName::head);
		const FVector Head = HeadBone.IsValid() ? Loc(Pose, HeadBone) : Shoulder + FVector(0.f, 0.f, 20.f);
		constexpr float MaxLeanDeg = 100.f, HeadClear = 10.f;
		float Best = MaxLeanDeg, BestDist = TNumericLimits<float>::Max();
		for (float A = 0.f; A <= MaxLeanDeg; A += 2.f)
		{
			// the mesh faces +Y: a negative angle about +X tips the back forward
			const FQuat Tip(FVector::XAxisVector, -FMath::DegreesToRadians(A));
			const FVector Sh = Pivot + Tip.RotateVector(Shoulder - Pivot);
			const FVector Hd = Pivot + Tip.RotateVector(Head - Pivot);
			const float D = (float)(WristTarget - Sh).Size();
			if (D <= 0.95f * ArmLength && FVector::Dist2D(Hd, Reach.Palm) >= HeadClear)
			{
				Best = A;
				break;
			}
			if (D < BestDist)
			{
				BestDist = D;
				Best = A;
			}
		}
		const float Lean = Best * W;
		if (Lean < 0.01f)
		{
			return;
		}
		// a hinge at the hips takes most of it (the thighs turned back so the legs stay where they stand,
		// down to the floor), the back the rest, spread over the spine bones about their own joints
		const FCompactPoseBoneIndex Pel = HandReachFind(Bones, HandReachPelvis);
		const FCompactPoseBoneIndex Thighs[] = { HandReachFind(Bones, BoneName::thigh_l), HandReachFind(Bones, BoneName::thigh_r) };
		float Back = Lean;
		if (Pel.IsValid() && Thighs[0].IsValid() && Thighs[1].IsValid())
		{
			const float Hips = 0.55f * Lean;
			TArray<FTransform, TInlineAllocator<2>> ThighCS = { LyudAnimMath::ComponentSpace(Pose, Thighs[0]), LyudAnimMath::ComponentSpace(Pose, Thighs[1]) };
			RotateBone(Pose, Pel, FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Hips)));
			for (int32 i = 0; i < 2; ++i)
			{
				FTransform T = LyudAnimMath::ComponentSpace(Pose, Thighs[i]);
				T.SetRotation(ThighCS[i].GetRotation());
				SetComponentSpace(Pose, Thighs[i], T);
			}
			Back = Lean - Hips;
		}
		const float Share[] = { 0.45f, 0.3f, 0.25f };
		for (int32 i = 0; i < 3; ++i)
		{
			RotateBone(Pose, Spine[i], FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Back * Share[i])));
		}
	}

	void ApplyCrouch(FCompactPose& Pose, float Alpha, float Drop)
	{
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		if (A < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Pel = HandReachFind(Bones, HandReachPelvis);
		const FCompactPoseBoneIndex Spine1 = HandReachFind(Bones, BoneName::spine_01);
		struct FLeg { FCompactPoseBoneIndex Thigh, Calf, Foot; float Side; };
		const FLeg Legs[] = {
			{ HandReachFind(Bones, BoneName::thigh_l), HandReachFind(Bones, BoneName::calf_l), HandReachFind(Bones, BoneName::foot_l), 1.f },
			{ HandReachFind(Bones, BoneName::thigh_r), HandReachFind(Bones, BoneName::calf_r), HandReachFind(Bones, BoneName::foot_r), -1.f },
		};
		if (!Pel.IsValid())
		{
			return;
		}
		for (const FLeg& L : Legs)
		{
			if (!L.Thigh.IsValid() || !L.Calf.IsValid() || !L.Foot.IsValid())
			{
				return;
			}
		}
		const FTransform Feet[] = { LyudAnimMath::ComponentSpace(Pose, Legs[0].Foot), LyudAnimMath::ComponentSpace(Pose, Legs[1].Foot) };
		// the mesh faces +Y, its left is +X: hips down and a little back, tipped forward about +X (a negative angle)
		FTransform P = LyudAnimMath::ComponentSpace(Pose, Pel);
		P.AddToTranslation(FVector(0.f, -0.5f * Drop, -Drop) * A);
		P.SetRotation((FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(34.f * A)) * P.GetRotation()).GetNormalized());
		SetComponentSpace(Pose, Pel, P);
		// the back takes some of the lean back again, so the head stays over the feet and the eyes look ahead
		if (Spine1.IsValid())
		{
			RotateBone(Pose, Spine1, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(10.f * A)));
		}
		for (int32 I = 0; I < 2; ++I)
		{
			const FLeg& L = Legs[I];
			// knees forward and a little apart
			const FVector Pole = FVector(0.15f * L.Side, 1.f, 0.f).GetSafeNormal();
			TwoBoneIK(Pose, L.Thigh, L.Calf, L.Foot, Feet[I].GetLocation(), Pole);
			FTransform F = LyudAnimMath::ComponentSpace(Pose, L.Foot);
			F.SetRotation(Feet[I].GetRotation());
			SetComponentSpace(Pose, L.Foot, F);
		}
	}

	void ApplySit(FCompactPose& Pose, float Alpha, float SeatZ)
	{
		const float A = FMath::Clamp(Alpha, 0.f, 1.f);
		if (A < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Pel = HandReachFind(Bones, HandReachPelvis);
		struct FLimb { FCompactPoseBoneIndex A, B, C; float Side; };
		const FLimb Legs[] = {
			{ HandReachFind(Bones, BoneName::thigh_l), HandReachFind(Bones, BoneName::calf_l), HandReachFind(Bones, BoneName::foot_l), 1.f },
			{ HandReachFind(Bones, BoneName::thigh_r), HandReachFind(Bones, BoneName::calf_r), HandReachFind(Bones, BoneName::foot_r), -1.f },
		};
		const FLimb Arms[] = {
			{ HandReachFind(Bones, BoneName::upperarm_l), HandReachFind(Bones, BoneName::lowerarm_l), HandReachFind(Bones, BoneName::hand_l), 1.f },
			{ HandReachFind(Bones, BoneName::upperarm_r), HandReachFind(Bones, BoneName::lowerarm_r), HandReachFind(Bones, BoneName::hand_r), -1.f },
		};
		if (!Pel.IsValid())
		{
			return;
		}
		for (const FLimb& L : Legs)
		{
			if (!L.A.IsValid() || !L.B.IsValid() || !L.C.IsValid())
			{
				return;
			}
		}
		// the mesh faces +Y, its left is +X, the floor is Z 0 under the seat's front edge: the hips go back over the
		// cushion and down onto it, the feet step forward under the knees, a little apart
		const FTransform Feet[] = { LyudAnimMath::ComponentSpace(Pose, Legs[0].C), LyudAnimMath::ComponentSpace(Pose, Legs[1].C) };
		FTransform P = LyudAnimMath::ComponentSpace(Pose, Pel);
		const FVector Hip = P.GetLocation();
		P.SetLocation(FMath::Lerp(Hip, FVector(Hip.X, -SitBack, SeatZ + SitHipOverSeat), A));
		P.SetRotation((FQuat(FVector::XAxisVector, FMath::DegreesToRadians(4.f * A)) * P.GetRotation()).GetNormalized());
		SetComponentSpace(Pose, Pel, P);
		for (int32 I = 0; I < 2; ++I)
		{
			const FLimb& L = Legs[I];
			const FVector Foot = Feet[I].GetLocation();
			const FVector To = FMath::Lerp(Foot, FVector(Foot.X * 1.25f + 3.f * L.Side, SitFeetForward, Foot.Z), A);
			TwoBoneIK(Pose, L.A, L.B, L.C, To, FVector(0.1f * L.Side, 1.f, 0.6f).GetSafeNormal());
			FTransform F = LyudAnimMath::ComponentSpace(Pose, L.C);
			F.SetRotation(Feet[I].GetRotation());
			SetComponentSpace(Pose, L.C, F);
		}
		// the hands rest on the thighs, two thirds of the way to the knees, the elbows out and back: they come there as the
		// hips land (SitFeelModel.h), not on the way down, when they would reach for the knees of a body still in the air
		const float HandsA = LyudSitFeel::HandsShare(A);
		for (int32 I = 0; I < 2; ++I)
		{
			const FLimb& Arm = Arms[I];
			if (!Arm.A.IsValid() || !Arm.B.IsValid() || !Arm.C.IsValid())
			{
				continue;
			}
			const FVector Knee = Loc(Pose, Legs[I].B), Thigh = Loc(Pose, Legs[I].A);
			const FVector Rest = FMath::Lerp(Thigh, Knee, 0.62f) + FVector(3.f * Arm.Side, 0.f, 11.f);
			const FTransform Hand = LyudAnimMath::ComponentSpace(Pose, Arm.C);
			TwoBoneIK(Pose, Arm.A, Arm.B, Arm.C, FMath::Lerp(Hand.GetLocation(), Rest, HandsA), FVector(Arm.Side, -0.6f, -0.2f).GetSafeNormal());
		}
	}

	void ApplyLeftArm(FCompactPose& Pose, const FHeroReachPose& Reach)
	{
		const float W = FMath::Clamp(Reach.LeftWeight, 0.f, 1.f);
		if (W < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FCompactPoseBoneIndex Upper = HandReachFind(Bones, BoneName::upperarm_l), Lower = HandReachFind(Bones, BoneName::lowerarm_l),
			Wrist = HandReachFind(Bones, PalmL[0]), Knuckle = HandReachFind(Bones, PalmL[1]), ThumbRoot = HandReachFind(Bones, PalmL[2]), ThumbTip = HandReachFind(Bones, PalmL[3]),
			PinkyRoot = HandReachFind(Bones, PalmL[4]), Pel = HandReachFind(Bones, HandReachPelvis);
		if (!Upper.IsValid() || !Lower.IsValid() || !Wrist.IsValid() || !Knuckle.IsValid() || !ThumbRoot.IsValid() || !PinkyRoot.IsValid() || !Pel.IsValid())
		{
			return;
		}
		// the left palm's frame as the pose has it: "out of the palm" the side the thumb tip is on (as ApplyLeftFist, CurrentPalm)
		auto PalmNow = [&](FVector& OutPalm, FVector& OutFd, FVector& OutPn)
		{
			const FVector Wr = Loc(Pose, Wrist), Kn = Loc(Pose, Knuckle);
			OutFd = (Kn - Wr).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
			FVector Across = Loc(Pose, ThumbRoot) - Loc(Pose, PinkyRoot);
			Across = (Across - OutFd * FVector::DotProduct(Across, OutFd)).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			OutPn = FVector::CrossProduct(Across, OutFd);
			OutPalm = Wr + OutFd * (0.6f * (Kn - Wr).Size());
			const FVector Tip = ThumbTip.IsValid() ? Loc(Pose, ThumbTip) : Loc(Pose, ThumbRoot);
			if (FVector::DotProduct(Tip - OutPalm, OutPn) < 0.f)
			{
				OutPn = -OutPn;
			}
		};
		FVector AnimPalm, AnimFd, AnimPn;
		PalmNow(AnimPalm, AnimFd, AnimPn);
		const float Ease = FMath::SmoothStep(0.f, 1.f, W);
		FVector Palm = FMath::Lerp(AnimPalm, Reach.LeftPalm, Ease);
		FVector Fd = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(AnimFd, Reach.LeftFingerDir.GetSafeNormal()), Ease).RotateVector(AnimFd);
		FVector Pn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(AnimPn, Reach.LeftPalmNormal.GetSafeNormal()), Ease).RotateVector(AnimPn);
		Fd = Fd.GetSafeNormal();
		Pn = (Pn - Fd * FVector::DotProduct(Pn, Fd)).GetSafeNormal();
		// the palm's skin kept on what it holds, never in it (as the right hand's)
		const FReachShape* LeftHeld = Reach.bHasLeftShape && !Reach.LeftShape.IsEmpty() ? &Reach.LeftShape : nullptr;
		if (LeftHeld)
		{
			const float D = DistanceToShape(*LeftHeld, Palm + Pn * HandReachPalmSkin);
			if (D < 0.f)
			{
				Palm -= Pn * (-D);
			}
		}
		// the wrist where the palm minus the half-palm is; the elbow out and down (the right arm's, mirrored)
		const float PalmReach = 0.6f * (float)(Loc(Pose, Knuckle) - Loc(Pose, Wrist)).Size();
		const FVector WristAt = Palm - Fd * PalmReach;
		const FVector Shoulder = Loc(Pose, Upper);
		FVector Outward = Shoulder - Loc(Pose, Pel);
		Outward.Z = 0.f;
		const FVector Pole = Outward.GetSafeNormal() * 0.8f + FVector(0.f, 0.f, -1.f) + (WristAt - Shoulder).GetSafeNormal() * -0.2f;
		TwoBoneIK(Pose, Upper, Lower, Wrist, WristAt, Pole);
		// the hand turned to the frame
		FVector CurPalm, CurFd, CurPn;
		PalmNow(CurPalm, CurFd, CurPn);
		const FQuat Q1 = FQuat::FindBetweenNormals(CurFd, Fd);
		const FVector Pn1 = Q1.RotateVector(CurPn);
		const FVector P1 = (Pn1 - Fd * FVector::DotProduct(Pn1, Fd)).GetSafeNormal();
		const float Roll = FMath::Atan2((float)FVector::DotProduct(FVector::CrossProduct(P1, Pn), Fd), (float)FVector::DotProduct(P1, Pn));
		RotateBone(Pose, Wrist, FQuat(Fd, Roll) * Q1);

		// the fingers close on what the hand holds, each until its skin meets it, the thumb round the other side (the right
		// hand's closing, on the left palm's frame as the hand is now, out of the palm the side the hold asked for)
		const float LeftClosing = FMath::Clamp(Reach.LeftCurl, 0.f, 1.f);
		if (LeftHeld && LeftClosing > 0.001f)
		{
			FVector NowPalm, NowFd, NowPn;
			PalmNow(NowPalm, NowFd, NowPn);
			if (FVector::DotProduct(NowPn, Pn) < 0.f)
			{
				NowPn = -NowPn;
			}
			const FVector CurlAxis = FVector::CrossProduct(NowFd, NowPn).GetSafeNormal();
			const TArray<FFingerDef>& LeftDefs = FingersL();
			for (int32 LeftFinger = 0; LeftFinger < LeftDefs.Num(); ++LeftFinger)
			{
				const bool bThumb = LeftFinger == LeftDefs.Num() - 1;
				HandReachCloseFinger(Pose, Bones, LeftDefs[LeftFinger], bThumb ? NowPn : CurlAxis,
					bThumb ? NowPalm + NowPn * 3.f - NowFd * 2.f : NowPalm + NowPn * 6.f, NowFd, LeftHeld, LeftClosing);
			}
		}
	}

	void ApplyArm(FCompactPose& Pose, const FHeroReachPose& Reach, const FPalmFrame& AnimPalm)
	{
		const float W = FMath::Clamp(Reach.Weight, 0.f, 1.f);
		if (W < 0.001f)
		{
			return;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FHand H(Bones);
		if (!H.IsValid())
		{
			return;
		}
		const float Sign = AnimPalm.bValid ? AnimPalm.NormalSign : 1.f;
		const float Ease = FMath::SmoothStep(0.f, 1.f, W);
		// blend from the animation's palm to the wanted one
		FVector Palm = Reach.Palm, Fd = Reach.FingerDir, Pn = Reach.PalmNormal;
		if (AnimPalm.bValid && W < 1.f)
		{
			Palm = FMath::Lerp(AnimPalm.Palm, Reach.Palm, Ease);
			Fd = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(AnimPalm.FingerDir, Reach.FingerDir), Ease).RotateVector(AnimPalm.FingerDir);
			Pn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(AnimPalm.PalmNormal, Reach.PalmNormal), Ease).RotateVector(AnimPalm.PalmNormal);
		}
		Fd = Fd.GetSafeNormal();
		Pn = (Pn - Fd * FVector::DotProduct(Pn, Fd)).GetSafeNormal();
		// the palm frame runs along the bones, inside the hand: its skin is PalmSkin further out. Keep that
		// skin on the item's surface, never in it (else the hand sinks into the bottle)
		if (Reach.bHasShape && !Reach.Shape.IsEmpty())
		{
			const float D = DistanceToShape(Reach.Shape, Palm + Pn * HandReachPalmSkin);
			if (D < 0.f)
			{
				Palm -= Pn * (-D);
			}
		}

		// arm: the wrist goes where the palm minus the half-palm is; the elbow bends out and down
		const float PalmReach = 0.6f * (float)(Loc(Pose, H.MiddleKnuckle) - Loc(Pose, H.Wrist)).Size();
		const FVector Wrist = Palm - Fd * PalmReach;
		const FVector Shoulder = Loc(Pose, H.Upper);
		FVector Outward = Loc(Pose, H.Upper) - Loc(Pose, HandReachFind(Bones, HandReachPelvis));
		Outward.Z = 0.f;
		const FVector Pole = Outward.GetSafeNormal() * 0.8f + FVector(0.f, 0.f, -1.f) + (Wrist - Shoulder).GetSafeNormal() * -0.2f;
		TwoBoneIK(Pose, H.Upper, H.Lower, H.Wrist, Wrist, Pole);

		// the hand turns to the palm frame
		FPalmFrame Cur = PalmOf(Pose, H, Sign);
		const FQuat Q1 = FQuat::FindBetweenNormals(Cur.FingerDir, Fd);
		const FVector Pn1 = Q1.RotateVector(Cur.PalmNormal);
		const FVector P1 = (Pn1 - Fd * FVector::DotProduct(Pn1, Fd)).GetSafeNormal();
		const float Roll = FMath::Atan2((float)FVector::DotProduct(FVector::CrossProduct(P1, Pn), Fd), (float)FVector::DotProduct(P1, Pn));
		RotateBone(Pose, H.Wrist, FQuat(Fd, Roll) * Q1);
		Cur = PalmOf(Pose, H, Sign);

		// fingers: close each until it touches the shape, thumb across the palm
		const float Closing0 = FMath::Clamp(Reach.Curl, 0.f, 1.f);
		const FVector Curl = FVector::CrossProduct(Cur.FingerDir, Cur.PalmNormal).GetSafeNormal();
		const FReachShape* Shape = Reach.bHasShape ? &Reach.Shape : nullptr;
		const FVector TowardPalm = Cur.Palm + Cur.PalmNormal * 6.f;
		// the ring and little fingers (the last two) may close by their own amount (a cigarette's V: those two tucked in)
		const float OuterClosing = Reach.OuterCurl >= 0.f ? FMath::Clamp(Reach.OuterCurl, 0.f, 1.f) : Closing0;
		const TArray<FFingerDef>& Defs = Fingers();
		for (int32 D = 0; D < Defs.Num(); ++D)
		{
			HandReachCloseFinger(Pose, Bones, Defs[D], Curl, TowardPalm, Cur.FingerDir, Shape, D >= 2 ? OuterClosing : Closing0);
		}
		// thumb: swings across the palm (about the palm normal), then folds a little
		{
			FFingerDef Th;
			for (FName N : Thumb)
			{
				Th.Bones.Add(N);
			}
			Th.MaxFold = { 50.f, 40.f, 35.f };
			Th.TipLength = 2.4f;
			HandReachCloseFinger(Pose, Bones, Th, Cur.PalmNormal, Cur.Palm + Cur.PalmNormal * 3.f - Cur.FingerDir * 2.f, Cur.FingerDir, Shape, Closing0);
		}
	}
}

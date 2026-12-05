#include "Birds/BirdAnimInstance.h"
#include "LyudAnimMath.h"

#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"

void UBirdAnimInstance::Play(FName Clip, UAnimSequence* Seq, float Rate, bool bLoop, float BlendTime, bool bRestart)
{
	const float Speed = BlendTime > 1e-3f ? 1.f / BlendTime : 1000.f;
	FBirdClipLayer* Found = nullptr;
	for (FBirdClipLayer& L : Layers)
	{
		L.FadeSpeed = Speed;
		if (L.Clip == Clip)
		{
			Found = &L;
			L.Target = 1.f;
		}
		else
		{
			L.Target = 0.f;
		}
	}
	if (!Found)
	{
		FBirdClipLayer& L = Layers.AddDefaulted_GetRef();
		L.Clip = Clip;
		L.Seq = Seq;
		L.Weight = Layers.Num() == 1 ? 1.f : 0.f;
		L.Target = 1.f;
		L.FadeSpeed = Speed;
		Found = &L;
	}
	else if (bRestart)
	{
		Found->Time = 0.0;
	}
	Found->Seq = Seq;
	Found->Rate = Rate;
	Found->bLoop = bLoop;
}

void UBirdAnimInstance::Mix(FName Clip, UAnimSequence* Seq, float Weight, float Rate, float BlendTime)
{
	for (FBirdClipLayer& L : Layers)
	{
		if (L.Clip == Clip)
		{
			L.Target = Weight;
			L.Rate = Rate;
			L.Seq = Seq;
			L.FadeSpeed = BlendTime > 1e-3f ? 1.f / BlendTime : 1000.f;
			return;
		}
	}
	if (Weight <= 0.f)
	{
		return;
	}
	FBirdClipLayer& L = Layers.AddDefaulted_GetRef();
	L.Clip = Clip;
	L.Seq = Seq;
	L.Rate = Rate;
	L.Target = Weight;
	L.FadeSpeed = BlendTime > 1e-3f ? 1.f / BlendTime : 1000.f;
	L.bLoop = true;
}

void UBirdAnimInstance::SetRate(FName Clip, float Rate)
{
	for (FBirdClipLayer& L : Layers)
	{
		if (L.Clip == Clip)
		{
			L.Rate = Rate;
		}
	}
}

FName UBirdAnimInstance::LeadClip() const
{
	const FBirdClipLayer* Best = nullptr;
	for (const FBirdClipLayer& L : Layers)
	{
		if (!Best || L.Target > Best->Target || (L.Target == Best->Target && L.Weight > Best->Weight))
		{
			Best = &L;
		}
	}
	return Best ? Best->Clip : NAME_None;
}

float UBirdAnimInstance::LeadProgress() const
{
	const FName Lead = LeadClip();
	for (const FBirdClipLayer& L : Layers)
	{
		if (L.Clip == Lead && L.Seq)
		{
			const double Len = FMath::Max(1e-3, (double)L.Seq->GetPlayLength());
			return L.bLoop ? (float)FMath::Fmod(L.Time, Len) / Len : (float)FMath::Min(1.0, L.Time / Len);
		}
	}
	return 0.f;
}

void UBirdAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		FBirdClipLayer& L = Layers[i];
		L.Weight = FMath::FInterpConstantTo(L.Weight, L.Target, DeltaSeconds, L.FadeSpeed);
		if (L.Seq)
		{
			L.Time += DeltaSeconds * L.Rate;
			const double Len = L.Seq->GetPlayLength();
			if (!L.bLoop)
			{
				L.Time = FMath::Clamp(L.Time, 0.0, Len);
			}
		}
		if (L.Weight <= 1e-3f && L.Target <= 0.f)
		{
			Layers.RemoveAt(i);
		}
	}
}

void FBirdAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UBirdAnimInstance* Bird = CastChecked<UBirdAnimInstance>(InAnimInstance);
	Layers.Reset();
	for (const FBirdClipLayer& L : Bird->Layers)
	{
		if (L.Seq && L.Weight > 1e-3f)
		{
			Layers.Add(L);
		}
	}
	Look = Bird->Look;
	BankDeg = Bird->BankDeg;
	TailPitchDeg = Bird->TailPitchDeg;
	StreamerScale = Bird->StreamerScale;
	Wings = Bird->Wings;
	Grip = Bird->Grip;
	Puff = Bird->Puff;
	Duck = Bird->Duck;
	Swim = Bird->Swim;
	Sink = Bird->Sink;
	FoldSeq = Bird->FoldSeq;
	TuckSeq = Bird->TuckSeq;
}

namespace
{
	FCompactPoseBoneIndex BirdAnimInstanceFindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 M = Bones.GetPoseBoneIndexForBoneName(Name);
		return M == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(M));
	}

	/** A bone's name put together on the stack: text and numbers one after another. Used when a body's bone container
	 *  changes (FBirdAnimProxy::CacheBoneIndices), on a worker thread: no string is allocated for it. */
	struct FBoneNameBuf
	{
		TCHAR Text[32];
		int32 Len = 0;
		FBoneNameBuf() { Text[0] = 0; }
		void Add(const TCHAR* Part)
		{
			for (; *Part && Len < 31; ++Part)
			{
				Text[Len++] = *Part;
			}
			Text[Len] = 0;
		}
		void Add(int32 Number)
		{
			if (Number >= 10 && Len < 31)
			{
				Text[Len++] = (TCHAR)(TEXT('0') + (Number / 10) % 10);
			}
			if (Len < 31)
			{
				Text[Len++] = (TCHAR)(TEXT('0') + Number % 10);
			}
			Text[Len] = 0;
		}
		const TCHAR* operator*() const { return Text; }
	};

	template <typename... PartTypes>
	FBoneNameBuf BoneName(PartTypes... Parts)
	{
		FBoneNameBuf Name;
		(Name.Add(Parts), ...);
		return Name;
	}

	/** Adds a component-space rotation to bone B (keeps its children following). */
	void BirdAnimInstanceRotateCS(FCSPose<FCompactPose>& CS, FCompactPoseBoneIndex B, const FQuat& Delta)
	{
		FTransform T = CS.GetComponentSpaceTransform(B);
		T.SetRotation((Delta * T.GetRotation()).GetNormalized());
		// one bone: from the stack, no array allocated per call (a flying bird makes dozens of these a frame)
		const FBoneTransform Out(B, T);
		CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Out, 1));
	}
}

namespace
{
	const TCHAR* LegBones[] = { TEXT("thigh"), TEXT("shin"), TEXT("tarsus"), TEXT("toes"), TEXT("hallux") };

	void SampleAt0(UAnimSequence* Seq, FCompactPose& Pose)
	{
		FBlendedCurve Curve;
		Curve.InitFrom(Pose.GetBoneContainer());
		UE::Anim::FStackAttributeContainer Attr;
		FAnimationPoseData Data(Pose, Curve, Attr);
		Seq->GetAnimationPose(Data, FAnimExtractContext(0.0, false));
	}

	/** +1 for a bone on the bird's left (UE -Y), -1 on its right. */
	float SideSign(const TCHAR* Side) { return Side[0] == TEXT('L') ? 1.f : -1.f; }

	/** Where each bone sits in FBirdAnimProxy::BoneIdx: the four of the trunk, then a block of SideBones for the left side
	 *  and one for the right, laid out as below inside each block. */
	enum EBirdBone : int32 { BirdB_Body, BirdB_Neck, BirdB_Head, BirdB_Tail, BirdB_Sides };
	enum ESideBone : int32
	{
		SB_Humerus, SB_Forearm, SB_Hand, SB_Primaries,
		SB_P1,                       // p1_ .. p12_
		SB_S1 = SB_P1 + 12,          // s1_ .. s24_
		SB_Leg = SB_S1 + 24,         // LegBones, in their order
		SB_ToeTip = SB_Leg + 5,
		SB_HalluxTip,
		SB_Tail1,                    // tf_<side>_1 .. tf_<side>_8
		SB_Num = SB_Tail1 + 8
	};
	static_assert(SB_Num == FBirdAnimProxy::SideBones, "FBirdAnimProxy::SideBones must match the side block's layout");

	int32 SideBase(const TCHAR* Side) { return BirdB_Sides + (Side[0] == TEXT('L') ? 0 : FBirdAnimProxy::SideBones); }
}

void FBirdAnimProxy::CacheBoneIndices(const FBoneContainer& Bones)
{
	if (BonesFor == &Bones && BonesSerial == Bones.GetSerialNumber() && BonesSerial != 0)
	{
		return;
	}
	BonesFor = &Bones;
	BonesSerial = Bones.GetSerialNumber();
	BoneIdx[BirdB_Body] = BirdAnimInstanceFindBone(Bones, TEXT("body")).GetInt();
	BoneIdx[BirdB_Neck] = BirdAnimInstanceFindBone(Bones, TEXT("neck")).GetInt();
	BoneIdx[BirdB_Head] = BirdAnimInstanceFindBone(Bones, TEXT("head")).GetInt();
	BoneIdx[BirdB_Tail] = BirdAnimInstanceFindBone(Bones, TEXT("tail")).GetInt();
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		int32* Idx = BoneIdx + SideBase(Side);
		Idx[SB_Humerus] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("humerus_"), Side)).GetInt();
		Idx[SB_Forearm] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("forearm_"), Side)).GetInt();
		Idx[SB_Hand] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("hand_"), Side)).GetInt();
		Idx[SB_Primaries] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("primaries_"), Side)).GetInt();
		for (int32 i = 1; i <= 12; ++i)
		{
			Idx[SB_P1 + i - 1] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("p"), i, TEXT("_"), Side)).GetInt();
		}
		for (int32 i = 1; i <= 24; ++i)
		{
			Idx[SB_S1 + i - 1] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("s"), i, TEXT("_"), Side)).GetInt();
		}
		for (int32 L = 0; L < 5; ++L)
		{
			Idx[SB_Leg + L] = BirdAnimInstanceFindBone(Bones, *BoneName(LegBones[L], TEXT("_"), Side)).GetInt();
		}
		Idx[SB_ToeTip] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("toetip_"), Side)).GetInt();
		Idx[SB_HalluxTip] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("halluxtip_"), Side)).GetInt();
		for (int32 K = 1; K <= 8; ++K)
		{
			Idx[SB_Tail1 + K - 1] = BirdAnimInstanceFindBone(Bones, *BoneName(TEXT("tf_"), Side, TEXT("_"), K)).GetInt();
		}
	}
}

void FBirdAnimProxy::RefreshRest(const FCompactPose& Pose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const int32 NumBones = Pose.GetNumBones();
	if (RestFor != &Bones || RestSerial != Bones.GetSerialNumber() || RestSerial == 0 || RestFold != FoldSeq || RestTuck != TuckSeq
		|| (FoldSeq && FoldLocal.Num() != NumBones) || (TuckSeq && TuckLocal.Num() != NumBones))
	{
		RestFor = &Bones;
		RestSerial = Bones.GetSerialNumber();
		RestFold = FoldSeq;
		RestTuck = TuckSeq;
		FoldLocal.Reset();
		TuckLocal.Reset();
		FCompactPose Tmp;
		Tmp.SetBoneContainer(&Bones);
		for (int32 Which = 0; Which < 2; ++Which)
		{
			UAnimSequence* Seq = Which == 0 ? FoldSeq : TuckSeq;
			TArray<FTransform>& Out = Which == 0 ? FoldLocal : TuckLocal;
			if (Seq)
			{
				SampleAt0(Seq, Tmp);
				Out.SetNumUninitialized(NumBones);
				for (int32 I = 0; I < NumBones; ++I)
				{
					Out[I] = Tmp[FCompactPoseBoneIndex(I)];
				}
			}
		}
		PressBones.Reset();
		TuckBones.Reset();
		BodyKids.Reset();
		auto Note = [&Bones](TArray<int32>& To, const FBoneNameBuf& Name)
		{
			const FCompactPoseBoneIndex B = BirdAnimInstanceFindBone(Bones, *Name);
			if (B.IsValid())
			{
				To.Add(B.GetInt());
			}
		};
		for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
		{
			Note(PressBones, BoneName(TEXT("humerus_"), Side));
			Note(PressBones, BoneName(TEXT("forearm_"), Side));
			Note(PressBones, BoneName(TEXT("hand_"), Side));
			Note(PressBones, BoneName(TEXT("primaries_"), Side));
			for (int32 i = 1; i <= 12; ++i)
			{
				Note(PressBones, BoneName(TEXT("p"), i, TEXT("_"), Side));
			}
			for (int32 i = 1; i <= 24; ++i)
			{
				Note(PressBones, BoneName(TEXT("s"), i, TEXT("_"), Side));
			}
			for (const TCHAR* Leg : LegBones)
			{
				Note(TuckBones, BoneName(Leg, TEXT("_"), Side));
			}
		}
		const FCompactPoseBoneIndex Body = BirdAnimInstanceFindBone(Bones, TEXT("body"));
		BodyBone = Body.IsValid() ? Body.GetInt() : INDEX_NONE;
		for (int32 I = 0; Body.IsValid() && I < NumBones; ++I)
		{
			if (Bones.GetParentBoneIndex(FCompactPoseBoneIndex(I)) == Body)
			{
				BodyKids.Add(I);
			}
		}
		// the torso's middle, in the body bone's space: the middle of the box round the bones hung on it (the neck in front,
		// the tail behind, the wings above, the legs below); the body bone's own origin is at its rear end
		BodyCentre = FVector::ZeroVector;
		if (BodyKids.Num() > 0)
		{
			FBox Box(ForceInit);
			for (const int32 I : BodyKids)
			{
				Box += Bones.GetRefPoseTransform(FCompactPoseBoneIndex(I)).GetTranslation();
			}
			BodyCentre = Box.GetCenter();
		}
	}
}

void FBirdAnimProxy::ApplyRestLocal(FCompactPose& Pose)
{
	RefreshRest(Pose);
	const int32 NumBones = Pose.GetNumBones();
	const bool bFold = FoldSeq && FoldLocal.Num() == NumBones;
	const bool bTuck = TuckSeq && TuckLocal.Num() == NumBones;
	const float P = FMath::Clamp(Puff, 0.f, 1.f), D = FMath::Clamp(Duck, 0.f, 1.f), Sw = FMath::Clamp(Swim, 0.f, 1.f);
	// the wings pressed to the fold (the clip's breathing and shuffles kept a little)
	const float Tight = 0.85f * FMath::Max(P, D);
	if (bFold && Tight > 1e-3f)
	{
		for (const int32 I : PressBones)
		{
			const FCompactPoseBoneIndex B(I);
			const FTransform& F = FoldLocal[I];
			Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), F.GetRotation(), Tight).GetNormalized());
			Pose[B].SetTranslation(FMath::Lerp(Pose[B].GetTranslation(), F.GetTranslation(), Tight));
		}
	}
	// afloat: the legs drawn up under the belly as in the glide (they paddled in the air under the water line)
	if (bTuck && Sw > 1e-3f)
	{
		for (const int32 I : TuckBones)
		{
			const FCompactPoseBoneIndex B(I);
			Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), TuckLocal[I].GetRotation(), Sw).GetNormalized());
		}
	}
	// fluffed: the torso's skin (its body feathers) swells; the bones hung on it are scaled back, so the neck, the wings,
	// the tail and the legs keep their size and their places
	if (P > 1e-3f && BodyBone != INDEX_NONE && BodyBone < NumBones)
	{
		// it swells round the torso's middle, not round the bone's rear origin (the breast pushed forward): the bone moves
		// back by what the scale pushes its middle out, and the hung bones by the same, so they stay where they were
		const float S = 1.f + 0.14f * P;
		const FCompactPoseBoneIndex Body(BodyBone);
		const FVector Shift = BodyCentre * (1.f - S);   // in the body bone's space, before its scale
		const FTransform& BodyT = Pose[Body];
		Pose[Body].SetTranslation(BodyT.GetTranslation() + BodyT.GetRotation().RotateVector(BodyT.GetScale3D() * Shift));
		Pose[Body].SetScale3D(BodyT.GetScale3D() * S);
		for (const int32 I : BodyKids)
		{
			const FCompactPoseBoneIndex C(I);
			Pose[C].SetTranslation((Pose[C].GetTranslation() - Shift) / S);
			Pose[C].SetScale3D(Pose[C].GetScale3D() / S);
		}
	}
}

void FBirdAnimProxy::ApplyWingsLocal(FCompactPose& Pose)
{
	// spread = the bind pose, folded = Idle's first frame; the upstroke flexes the wrist a little (the hand comes in)
	RefreshRest(Pose);
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const float W = FMath::Clamp(Wings.Weight, 0.f, 1.f);
	const int32 NumBones = Pose.GetNumBones();
	const bool bFold = FoldSeq && FoldLocal.Num() == NumBones;
	const bool bTuck = TuckSeq && TuckLocal.Num() == NumBones;
	auto Fold = [this](FCompactPoseBoneIndex B) -> const FTransform& { return FoldLocal[B.GetInt()]; };
	auto Tuck = [this](FCompactPoseBoneIndex B) -> const FTransform& { return TuckLocal[B.GetInt()]; };
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		const bool bL = Side[0] == TEXT('L');
		const float Phase = bL ? Wings.StrokeL : Wings.StrokeR;
		const float Up = FMath::Max(0.f, FMath::Sin(2.f * PI * (Phase - 0.5f))) * Wings.StrokeAmp;   // > 0 on the upstroke
		const float Spread = FMath::Clamp((bL ? Wings.SpreadL : Wings.SpreadR) * (1.f - 0.35f * Up), 0.f, 1.f);
		const int32 Base = SideBase(Side);
		auto Set = [&](int32 SideBone, float SpreadOfBone)
		{
			const FCompactPoseBoneIndex B = Bone(Base + SideBone);
			if (!B.IsValid())
			{
				return;
			}
			const FQuat Ref = Bones.GetRefPoseTransform(B).GetRotation();
			const FQuat Folded = bFold ? Fold(B).GetRotation() : Ref;
			const FQuat Want = FQuat::Slerp(Folded, Ref, SpreadOfBone).GetNormalized();
			Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), Want, W).GetNormalized());
			if (bFold)
			{
				Pose[B].SetTranslation(FMath::Lerp(Pose[B].GetTranslation(), FMath::Lerp(Fold(B).GetTranslation(), Bones.GetRefPoseTransform(B).GetTranslation(), SpreadOfBone), W));
			}
		};
		// the hand folds first and opens last
		Set(SB_Humerus, FMath::Clamp(Spread * 1.4f, 0.f, 1.f));
		Set(SB_Forearm, FMath::Clamp(Spread * 1.2f - 0.1f, 0.f, 1.f));
		Set(SB_Hand, Spread);
		Set(SB_Primaries, Spread);
		for (int32 i = 1; i <= 12; ++i)
		{
			Set(SB_P1 + i - 1, Spread);
		}
		for (int32 i = 1; i <= 24; ++i)
		{
			Set(SB_S1 + i - 1, FMath::Clamp(Spread * 1.2f - 0.1f, 0.f, 1.f));
		}
		// legs: tucked under the belly (Glide) .. hanging down (Idle)
		for (int32 Leg = 0; Leg < 5; ++Leg)
		{
			const FCompactPoseBoneIndex B = Bone(Base + SB_Leg + Leg);
			if (B.IsValid() && bFold && bTuck)
			{
				const FQuat Q = FQuat::Slerp(Tuck(B).GetRotation(), Fold(B).GetRotation(), FMath::Clamp(Wings.LegsDown, 0.f, 1.f));
				Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), Q, W).GetNormalized());
			}
		}
	}
	// the tail closed as in the bind pose: the fan opens in ApplyWingsCS
	for (int32 K = 1; K <= 8; ++K)
	{
		for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
		{
			const FCompactPoseBoneIndex B = Bone(SideBase(Side) + SB_Tail1 + K - 1);
			if (B.IsValid())
			{
				Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), Bones.GetRefPoseTransform(B).GetRotation(), W).GetNormalized());
			}
		}
	}
}

void FBirdAnimProxy::ApplyWingsCS(FCSPose<FCompactPose>& CS) const
{
	const FBoneContainer& Bones = CS.GetPose().GetBoneContainer();
	const float W = FMath::Clamp(Wings.Weight, 0.f, 1.f);
	const FCompactPoseBoneIndex Body = Bone(BirdB_Body);
	// the body's own axes (it may be banked): forward, up
	const FQuat BodyQ = Body.IsValid() ? CS.GetComponentSpaceTransform(Body).GetRotation() * LyudAnimMath::RefCS(Bones, Body).Inverse() : FQuat::Identity;
	const FVector Fwd = BodyQ.RotateVector(FVector::XAxisVector), UpV = BodyQ.RotateVector(FVector::ZAxisVector);
	auto Turn = [&](FCompactPoseBoneIndex B, const FVector& Axis, float Rad)
	{
		if (B.IsValid() && FMath::Abs(Rad) > 1e-5f)
		{
			BirdAnimInstanceRotateCS(CS, B, FQuat(Axis, Rad * W));
		}
	};
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		const bool bL = Side[0] == TEXT('L');
		const float S = SideSign(Side);
		const float Phase = bL ? Wings.StrokeL : Wings.StrokeR;
		const float Spread = bL ? Wings.SpreadL : Wings.SpreadR;
		// elevation: top of the stroke at phase 0, bottom at 0.5; a pigeon's beat is ~110 degrees, a bit more up than down
		const float Elev = Wings.StrokeAmp * (FMath::DegreesToRadians(55.f) * FMath::Cos(2.f * PI * Phase) + FMath::DegreesToRadians(8.f));
		const int32 Base = SideBase(Side);
		const FCompactPoseBoneIndex Hum = Bone(Base + SB_Humerus);
		const FCompactPoseBoneIndex Hand = Bone(Base + SB_Hand);
		// in the air a part-folded wing is not half way to the standing fold (dropped down the flank): the shoulder rolls it
		// back up, so the arm stays out to the side in the wing's own plane and the fold is a sweep back (a falcon's "M")
		// (right in, it closes against the body as the standing fold has it: a finch's bound, a falcon's teardrop)
		const float Level = Wings.Level * (1.f - FMath::SmoothStep(0.6f, 0.9f, Spread)) * FMath::SmoothStep(0.06f, 0.16f, Spread);
		const FCompactPoseBoneIndex HumOther = Bone(SideBase(bL ? TEXT("R") : TEXT("L")) + SB_Humerus);
		if (Level > 1e-3f && Hum.IsValid() && Hand.IsValid() && HumOther.IsValid())
		{
			const FVector Shoulder = CS.GetComponentSpaceTransform(Hum).GetLocation();
			auto Frontal = [&](const FVector& V) { return V - Fwd * FVector::DotProduct(V, Fwd); };
			// the arm (shoulder to wrist) and the way out to this side, both seen from ahead
			const FVector Arm = Frontal(CS.GetComponentSpaceTransform(Hand).GetLocation() - Shoulder);
			FVector Out = Frontal(Shoulder - CS.GetComponentSpaceTransform(HumOther).GetLocation());
			Out -= UpV * FVector::DotProduct(Out, UpV);
			if (Arm.SizeSquared() > 1e-4f && Out.SizeSquared() > 1e-6f)
			{
				const FQuat Roll = FQuat::FindBetweenVectors(Arm, Out);
				BirdAnimInstanceRotateCS(CS, Hum, FQuat::Slerp(FQuat::Identity, Roll, Level * W));
			}
		}
		// first person sweep and droop, the flare's forward reach
		const float Sweep = FMath::DegreesToRadians(Wings.SweepDeg + 25.f * Wings.Flare) * Spread;
		Turn(Hum, UpV, S * Sweep);
		Turn(Hum, Fwd, -S * (Elev + FMath::DegreesToRadians(12.f) * Wings.Flare) + S * Wings.DroopRad * Spread);
		// the downstroke pronates (leading edge down), the flare supinates: twist about the wing's span
		if (Hum.IsValid() && Hand.IsValid())
		{
			const FVector Span = (CS.GetComponentSpaceTransform(Hand).GetLocation() - CS.GetComponentSpaceTransform(Hum).GetLocation()).GetSafeNormal();
			const float Twist = Wings.StrokeAmp * FMath::DegreesToRadians(14.f) * FMath::Sin(2.f * PI * Phase) - FMath::DegreesToRadians(30.f) * Wings.Flare;
			Turn(Hum, Span, S * Twist);
		}
		// the primaries part at the tips when spread
		const float Part = FMath::DegreesToRadians(1.6f) * FMath::Clamp(Spread * 2.f - 1.f, 0.f, 1.f);
		for (int32 i = 1; i <= 12; ++i)
		{
			Turn(Bone(Base + SB_P1 + i - 1), UpV, S * Part * (i - 6.f));
		}
		// the tail fans out from the middle pair
		for (int32 K = 1; K <= 8; ++K)
		{
			Turn(Bone(Base + SB_Tail1 + K - 1), UpV, S * FMath::DegreesToRadians(9.f) * (K - 0.5f) * Wings.TailFan);
		}
	}
}

bool FBirdAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Layers.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}
	auto Sample = [](const FBirdClipLayer& L, FCompactPose& Pose, FBlendedCurve& Curve, UE::Anim::FStackAttributeContainer& Attr)
	{
		const double Len = FMath::Max(1e-3, (double)L.Seq->GetPlayLength());
		const double T = L.bLoop ? FMath::Fmod(FMath::Fmod(L.Time, Len) + Len, Len) : FMath::Clamp(L.Time, 0.0, Len);
		FAnimationPoseData Data(Pose, Curve, Attr);
		L.Seq->GetAnimationPose(Data, FAnimExtractContext(T, false, FDeltaTimeRecord(), L.bLoop));
	};
	if (Layers.Num() == 1)
	{
		Sample(Layers[0], Output.Pose, Output.Curve, Output.CustomAttributes);
	}
	else
	{
		TArray<FCompactPose, TInlineAllocator<4>> Poses;
		TArray<FBlendedCurve, TInlineAllocator<4>> Curves;
		TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<4>> Attrs;
		TArray<float, TInlineAllocator<4>> Weights;
		Poses.SetNum(Layers.Num());
		Curves.SetNum(Layers.Num());
		Attrs.SetNum(Layers.Num());
		float Total = 0.f;
		for (const FBirdClipLayer& L : Layers)
		{
			Total += L.Weight;
		}
		for (int32 i = 0; i < Layers.Num(); ++i)
		{
			Poses[i].SetBoneContainer(&Output.Pose.GetBoneContainer());
			Curves[i].InitFrom(Output.Curve);
			Sample(Layers[i], Poses[i], Curves[i], Attrs[i]);
			Weights.Add(Layers[i].Weight / FMath::Max(Total, 1e-4f));
		}
		FAnimationPoseData OutData(Output);
		FAnimationRuntime::BlendPosesTogether(Poses, Curves, Attrs, Weights, OutData);
	}
	Output.Pose[FCompactPoseBoneIndex(0)].SetTranslation(FVector(0.f, 0.f, -Sink));

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	CacheBoneIndices(Bones);
	const FCompactPoseBoneIndex Body = Bone(BirdB_Body), Neck = Bone(BirdB_Neck), Head = Bone(BirdB_Head), Tail = Bone(BirdB_Tail);
	if (!Head.IsValid() || !Neck.IsValid())
	{
		return true;
	}
	// the outermost tail feather pair, shorter or longer (its bone scales along with the card). Bone names are as
	// Unreal imported them: Blender's "tf.L.6" became "tf_L_6"

	if (FMath::Abs(StreamerScale - 1.f) > 1e-3)
	{
		for (int32 K = 7; K >= 1; --K)
		{
			const FCompactPoseBoneIndex L = Bone(SideBase(TEXT("L")) + SB_Tail1 + K - 1);
			if (L.IsValid())
			{
				for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
				{
					const FCompactPoseBoneIndex B = Bone(SideBase(Side) + SB_Tail1 + K - 1);
					if (B.IsValid())
					{
						Output.Pose[B].SetScale3D(FVector(StreamerScale));
					}
				}
				break;
			}
		}
	}
	if (Puff > 1e-3f || Duck > 1e-3f || Swim > 1e-3f)
	{
		ApplyRestLocal(Output.Pose);
	}
	if (Wings.Weight > 1e-3f)
	{
		ApplyWingsLocal(Output.Pose);
	}
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	if (Wings.Weight > 1e-3f)
	{
		ApplyWingsCS(CS);
	}
	// banking (player flight): the body rolls about its length, the tail twists and pitches against it
	if (Body.IsValid() && (FMath::Abs(BankDeg) > 0.1f || FMath::Abs(TailPitchDeg) > 0.1f))
	{
		BirdAnimInstanceRotateCS(CS, Body, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(BankDeg * 0.35f)));
		if (Tail.IsValid())
		{
			BirdAnimInstanceRotateCS(CS, Tail, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-BankDeg * 0.5f)) *
				FQuat(FVector::YAxisVector, FMath::DegreesToRadians(TailPitchDeg)));
		}
	}
	// the head turns to the target: the neck takes a third, the head the rest; a bird can look ~150 degrees round
	// (worn from its own eye: as far as the neck goes, so the bill stays where the camera looks)
	if (Look.Weight > 1e-3f)
	{
		const FTransform HeadCS = CS.GetComponentSpaceTransform(Head);
		// the head's forward (its forward in the bind pose is the mesh's +X)
		const FVector Fwd0 = LyudAnimMath::RefCS(Bones, Head).Inverse().RotateVector(FVector::XAxisVector);
		const FVector Cur = HeadCS.GetRotation().RotateVector(Fwd0).GetSafeNormal();
		FVector Want = (Look.Target - HeadCS.GetLocation()).GetSafeNormal();
		if (!Want.IsNearlyZero())
		{
			// keep within reach of the body's forward (+X): yaw up to 150, pitch -70..60 degrees
			const FRotator R = Want.Rotation();
			const FRotator Clamped(FMath::Clamp(R.Pitch, Look.bDirect ? -88.f : -70.f, Look.bDirect ? 80.f : 60.f),
			                       FMath::Clamp(FRotator::NormalizeAxis(R.Yaw), Look.bDirect ? -170.f : -150.f, Look.bDirect ? 170.f : 150.f), 0.f);
			Want = Clamped.Vector();
			const FQuat Full = FQuat::FindBetweenNormals(Cur, Want);
			const FQuat Turn = FQuat::Slerp(FQuat::Identity, Full, FMath::Clamp(Look.Weight, 0.f, 1.f));
			if (Look.bDirect)
			{
				// worn from its own eye the neck only swings sideways (half the turn, about the body's up): pitched, it would
				// throw the head forward and down in front of the breast; the head does the rest
				const float Delta = FRotator::NormalizeAxis(Want.Rotation().Yaw - Cur.Rotation().Yaw);
				BirdAnimInstanceRotateCS(CS, Neck, FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(0.5f * Delta) * FMath::Clamp(Look.Weight, 0.f, 1.f)));
			}
			else
			{
				BirdAnimInstanceRotateCS(CS, Neck, FQuat::Slerp(FQuat::Identity, Turn, 0.35f));
			}
			const FTransform HeadAfterNeck = CS.GetComponentSpaceTransform(Head);
			const FVector Cur2 = HeadAfterNeck.GetRotation().RotateVector(Fwd0).GetSafeNormal();
			FQuat Rest = FQuat::FindBetweenNormals(Cur2, FQuat::Slerp(FQuat::Identity, Full, Look.Weight).RotateVector(Cur));
			if (FMath::Abs(Look.Tilt) > 0.1f)
			{
				Rest = FQuat(Want, FMath::DegreesToRadians(Look.Tilt)) * Rest;
			}
			BirdAnimInstanceRotateCS(CS, Head, Rest);
		}
	}
	// the neck lifts: the head goes to where NeckReach puts it, the neck swung round toward it from its root and
	// stretched to reach it (a bird's long neck comes out of its feathers), so the head rides up and back over the
	// breast; it keeps looking where it looked
	if (Look.NeckLift > 1e-3f && !Look.NeckReach.IsNearlyZero())
	{
		const float Lift = FMath::Clamp(Look.NeckLift, 0.f, 1.f);
		const FVector Base = CS.GetComponentSpaceTransform(Neck).GetLocation();
		const FTransform Was = CS.GetComponentSpaceTransform(Head);
		const FVector Want = Was.GetLocation() + Look.NeckReach * Lift;
		if (!(Was.GetLocation() - Base).IsNearlyZero() && !(Want - Base).IsNearlyZero())
		{
			BirdAnimInstanceRotateCS(CS, Neck, FQuat::FindBetweenVectors(Was.GetLocation() - Base, Want - Base));
			FTransform H = CS.GetComponentSpaceTransform(Head);
			H.SetLocation(Want);
			H.SetRotation(Was.GetRotation());
			const FBoneTransform Out(Head, H);
			CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Out, 1));
		}
	}
	// hunched: the head drawn down and back into the shoulders (the neck shortened under the feathers); it keeps looking
	// where it looked
	if (Duck > 1e-3f)
	{
		const float Dk = FMath::Clamp(Duck, 0.f, 1.f);
		const FVector Base = CS.GetComponentSpaceTransform(Neck).GetLocation();
		const FTransform Was = CS.GetComponentSpaceTransform(Head);
		const float Len = (float)(Was.GetLocation() - Base).Size();
		const FVector Want = Was.GetLocation() + FVector(-0.2f * Len, 0.f, -0.45f * Len) * Dk;
		if (Len > 1e-3f && !(Want - Base).IsNearlyZero())
		{
			BirdAnimInstanceRotateCS(CS, Neck, FQuat::FindBetweenVectors(Was.GetLocation() - Base, Want - Base));
			FTransform H = CS.GetComponentSpaceTransform(Head);
			H.SetLocation(Want);
			H.SetRotation(Was.GetRotation());
			const FBoneTransform Out(Head, H);
			CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Out, 1));
		}
	}
	if (Grip.Weight > 1e-3f)
	{
		ApplyGrip(CS);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	return true;
}

void FBirdAnimProxy::ApplyGrip(FCSPose<FCompactPose>& CS) const
{
	// each toe (two bones: the toe and its tip) bent round the branch, joint by joint: every piece a chord of the
	// circle the toe's own line runs on (the branch's radius plus the toe's thickness) in the plane across the branch
	const FVector A = Grip.Axis.GetSafeNormal();
	if (A.IsNearlyZero())
	{
		return;
	}
	const float W = FMath::Clamp(Grip.Weight, 0.f, 1.f);
	const FVector UpAcross = (FVector::ZAxisVector - A * A.Z).GetSafeNormal();
	for (const TCHAR* Side : { TEXT("L"), TEXT("R") })
	{
		// the leg first: knee to ankle to foot as two bones, the foot put on top of the branch right above its axis
		// (one foot may be higher than the other on a sloping branch), the knee bending the way it bent
		const int32 Base = SideBase(Side);
		const FCompactPoseBoneIndex Shin = Bone(Base + SB_Leg + 1);
		const FCompactPoseBoneIndex Tarsus = Bone(Base + SB_Leg + 2);
		const FCompactPoseBoneIndex Foot = Bone(Base + SB_Leg + 3);
		const FCompactPoseBoneIndex Tip = Bone(Base + SB_ToeTip);
		if (Shin.IsValid() && Tarsus.IsValid() && Foot.IsValid() && !UpAcross.IsNearlyZero())
		{
			const FVector Knee = CS.GetComponentSpaceTransform(Shin).GetLocation();
			const FVector Ankle = CS.GetComponentSpaceTransform(Tarsus).GetLocation();
			const FVector F = CS.GetComponentSpaceTransform(Foot).GetLocation();
			const float ToeHalf = Tip.IsValid() ? FVector::Dist(F, CS.GetComponentSpaceTransform(Tip).GetLocation()) : FVector::Dist(Ankle, F) * 0.3f;
			const FVector OnAxis = Grip.Centre + A * FVector::DotProduct(F - Grip.Centre, A);
			const FVector Target = FMath::Lerp(F, OnAxis + UpAcross * (Grip.Radius + ToeHalf * 0.12f), W);
			const float La = FVector::Dist(Knee, Ankle), Lb = FVector::Dist(Ankle, F);
			const FVector KT = Target - Knee;
			const float D = FMath::Clamp((float)KT.Size(), FMath::Abs(La - Lb) + 1e-3f, La + Lb - 1e-3f);
			const FVector Dk = KT.GetSafeNormal();
			FVector Pole = (Ankle - Knee) - Dk * FVector::DotProduct(Ankle - Knee, Dk);
			if (Pole.Normalize() && !Dk.IsNearlyZero())
			{
				const float X = (La * La - Lb * Lb + D * D) / (2.f * D);
				const FVector AnkleNew = Knee + Dk * X + Pole * FMath::Sqrt(FMath::Max(0.f, La * La - X * X));
				BirdAnimInstanceRotateCS(CS, Shin, FQuat::FindBetweenVectors(Ankle - Knee, AnkleNew - Knee));
				const FVector FootNow = CS.GetComponentSpaceTransform(Foot).GetLocation();
				const FVector AnkleNow = CS.GetComponentSpaceTransform(Tarsus).GetLocation();
				BirdAnimInstanceRotateCS(CS, Tarsus, FQuat::FindBetweenVectors(FootNow - AnkleNow, Knee + Dk * D - AnkleNow));
			}
		}
		// toes_ and toetip_, hallux_ and halluxtip_
		for (const bool bHallux : { false, true })
		{
			const FCompactPoseBoneIndex B0 = Bone(Base + SB_Leg + (bHallux ? 4 : 3));
			const FCompactPoseBoneIndex B1 = Bone(Base + (bHallux ? SB_HalluxTip : SB_ToeTip));
			if (!B0.IsValid() || !B1.IsValid())
			{
				continue;
			}
			const FVector Root = CS.GetComponentSpaceTransform(B0).GetLocation();
			const FVector Joint = CS.GetComponentSpaceTransform(B1).GetLocation();
			const float L = FVector::Dist(Root, Joint);   // the joint sits halfway: both pieces are this long
			if (L < 1e-3f)
			{
				continue;
			}
			FVector Dir = (Joint - Root) / L;
			// the circle: round the branch's axis, through the toe's root (never inside the wood plus the toe's thickness)
			const FVector OnAxis = Grip.Centre + A * FVector::DotProduct(Root - Grip.Centre, A);
			const float Rr = FMath::Max(FVector::Dist(Root, OnAxis), Grip.Radius + L * 0.12f);
			float Wrapped = 0.f;
			for (const FCompactPoseBoneIndex Bi : { B0, B1 })
			{
				const FVector P = CS.GetComponentSpaceTransform(Bi).GetLocation();
				const FVector C = Grip.Centre + A * FVector::DotProduct(P - Grip.Centre, A);
				const FVector Out = (P - C).GetSafeNormal();
				FVector Flat = Dir - A * FVector::DotProduct(Dir, A);
				const float LFlat = L * Flat.Size();
				Flat = Flat.GetSafeNormal();
				if (Out.IsNearlyZero() || Flat.IsNearlyZero())
				{
					break;
				}
				// the tangent at P the way the toe points, and the chord's angle in from it toward the axis
				FVector Tangent = FVector::CrossProduct(A, Out);
				if (FVector::DotProduct(Tangent, Flat) < 0.f) Tangent = -Tangent;
				float Phi = 2.f * FMath::Asin(FMath::Clamp(LFlat / (2.f * Rr), 0.f, 1.f));
				Phi = FMath::Min(Phi, FMath::Max(0.f, FMath::DegreesToRadians(300.f) - Wrapped));   // the claws stop short of the root
				Wrapped += Phi;
				const FVector Want = Tangent * FMath::Cos(Phi * 0.5f) - Out * FMath::Sin(Phi * 0.5f);
				const FQuat Q = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Flat, Want), W);
				BirdAnimInstanceRotateCS(CS, Bi, Q);
				Dir = Q.RotateVector(Dir);
			}
		}
	}
}

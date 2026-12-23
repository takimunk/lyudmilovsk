#include "Animals/AnimalAnimInstance.h"
#include "LyudAnimMath.h"

#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"

void UAnimalAnimInstance::Play(FName Clip, UAnimSequence* Seq, float Rate, bool bLoop, float BlendTime, bool bRestart)
{
	const float Speed = BlendTime > 1e-3f ? 1.f / BlendTime : 1000.f;
	FAnimalClipLayer* Found = nullptr;
	for (FAnimalClipLayer& L : Layers)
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
		FAnimalClipLayer& L = Layers.AddDefaulted_GetRef();
		L.Clip = Clip;
		L.Weight = Layers.Num() == 1 ? 1.f : 0.f;
		L.Target = 1.f;
		L.FadeSpeed = Speed;
		// a locomotion clip coming in picks up the phase of the one going out (no stumble on a gait change)
		if (bLoop && Seq && Layers.Num() > 1)
		{
			// (the one leading till now: the heaviest of the others, not whichever is oldest)
			int32 Lead = 0;
			for (int32 I = 1; I < Layers.Num() - 1; I++)
			{
				Lead = Layers[I].Weight > Layers[Lead].Weight ? I : Lead;
			}
			const FAnimalClipLayer& Prev = Layers[Lead];
			if (Prev.Seq && Prev.bLoop)
			{
				const double PL = FMath::Max(1e-3, (double)Prev.Seq->GetPlayLength());
				L.Time = FMath::Fmod(Prev.Time, PL) / PL * Seq->GetPlayLength();
			}
		}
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

void UAnimalAnimInstance::SetRate(FName Clip, float Rate)
{
	for (FAnimalClipLayer& L : Layers)
	{
		if (L.Clip == Clip)
		{
			L.Rate = Rate;
		}
	}
}

FName UAnimalAnimInstance::LeadClip() const
{
	const FAnimalClipLayer* Best = nullptr;
	for (const FAnimalClipLayer& L : Layers)
	{
		if (!Best || L.Target > Best->Target || (L.Target == Best->Target && L.Weight > Best->Weight))
		{
			Best = &L;
		}
	}
	return Best ? Best->Clip : NAME_None;
}

float UAnimalAnimInstance::LeadProgress() const
{
	const FName Lead = LeadClip();
	for (const FAnimalClipLayer& L : Layers)
	{
		if (L.Clip == Lead && L.Seq)
		{
			const double Len = FMath::Max(1e-3, (double)L.Seq->GetPlayLength());
			return L.bLoop ? (float)(FMath::Fmod(L.Time, Len) / Len) : (float)FMath::Min(1.0, L.Time / Len);
		}
	}
	return 0.f;
}

void UAnimalAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	for (int32 i = Layers.Num() - 1; i >= 0; --i)
	{
		FAnimalClipLayer& L = Layers[i];
		L.Weight = FMath::FInterpConstantTo(L.Weight, L.Target, DeltaSeconds, L.FadeSpeed);
		if (L.Seq)
		{
			L.Time += DeltaSeconds * L.Rate;
			if (!L.bLoop)
			{
				L.Time = FMath::Clamp(L.Time, 0.0, (double)L.Seq->GetPlayLength());
			}
		}
		if (L.Weight <= 1e-3f && L.Target <= 0.f)
		{
			Layers.RemoveAt(i);
		}
	}
	// the panting's clock (sin 14 t) wrapped every seven breaths: a float counting up for hours moves in visible steps
	Over.Time = FMath::Fmod(Over.Time + DeltaSeconds, UE_PI);
}

void FAnimalAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UAnimalAnimInstance* A = CastChecked<UAnimalAnimInstance>(InAnimInstance);
	Layers.Reset();
	for (const FAnimalClipLayer& L : A->Layers)
	{
		if (L.Seq && L.Weight > 1e-3f)
		{
			Layers.Add(L);
		}
	}
	Over = A->Over;
}

namespace
{
	FCompactPoseBoneIndex AnimalAnimInstanceFindBone(const FBoneContainer& Bones, const FName& Name)
	{
		const int32 M = Bones.GetPoseBoneIndexForBoneName(Name);
		return M == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(M));
	}

	// FAnimalAnimProxy::BoneIdx's order
	enum EAnimalBone { AB_Head, AB_Neck1, AB_Neck2, AB_Jaw, AB_Tail1, AB_EarL = AB_Tail1 + 9, AB_EarR, AB_LidL, AB_LidR, AB_Lid2L, AB_Lid2R, AB_Num };
	static_assert(AB_Num == FAnimalAnimProxy::NumBones, "FAnimalAnimProxy::NumBones");

	const FName& AnimalBoneName(int32 I)
	{
		static const FName Names[AB_Num] = { TEXT("head"), TEXT("neck_01"), TEXT("neck_02"), TEXT("jaw"),
			TEXT("tail_01"), TEXT("tail_02"), TEXT("tail_03"), TEXT("tail_04"), TEXT("tail_05"), TEXT("tail_06"), TEXT("tail_07"),
			TEXT("tail_08"), TEXT("tail_09"), TEXT("ear_l"), TEXT("ear_r"), TEXT("lid_l"), TEXT("lid_r"),
			TEXT("lid2_l"), TEXT("lid2_r") };
		return Names[I];
	}

	void AnimalAnimInstanceRotateCS(FCSPose<FCompactPose>& CS, FCompactPoseBoneIndex B, const FQuat& Delta)
	{
		if (!B.IsValid())
		{
			return;
		}
		FTransform T = CS.GetComponentSpaceTransform(B);
		T.SetRotation((Delta * T.GetRotation()).GetNormalized());
		// one bone: from the stack, no array allocated per call
		const FBoneTransform Out(B, T);
		CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Out, 1));
	}
}

bool FAnimalAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Layers.Num() == 0)
	{
		Output.ResetToRefPose();
		return true;
	}
	auto Sample = [](const FAnimalClipLayer& L, FCompactPose& Pose, FBlendedCurve& Curve, UE::Anim::FStackAttributeContainer& Attr)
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
		for (const FAnimalClipLayer& L : Layers)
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

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (BonesFor != &Bones || BonesSerial != Bones.GetSerialNumber() || BonesSerial == 0)
	{
		BonesFor = &Bones;
		BonesSerial = Bones.GetSerialNumber();
		for (int32 I = 0; I < AB_Num; I++)
		{
			BoneIdx[I] = AnimalAnimInstanceFindBone(Bones, AnimalBoneName(I)).GetInt();
		}
		const FCompactPoseBoneIndex HeadBone(BoneIdx[AB_Head]);
		const FQuat HeadRefInv = HeadBone.IsValid() ? LyudAnimMath::RefCS(Bones, HeadBone).Inverse() : FQuat::Identity;
		HeadFwd0 = HeadRefInv.RotateVector(FVector::XAxisVector);
		HeadSide0 = HeadRefInv.RotateVector(FVector::YAxisVector);
		HeadUp0 = HeadRefInv.RotateVector(FVector::ZAxisVector);
	}
	const FCompactPoseBoneIndex Head(BoneIdx[AB_Head]), Neck1(BoneIdx[AB_Neck1]), Neck2(BoneIdx[AB_Neck2]), Jaw(BoneIdx[AB_Jaw]);
	if (!Head.IsValid())
	{
		return true;
	}
	// the upper lids, in the local pose before the head turns (they ride on it): each eye's two lid bones (lid, and
	// lid2 on it: blender/animals/anatomy.py bones) turn half the closing each about the eyeball's middle (their head),
	// about the eye's own level side axis, and grow by the push as they shut. Only what the clip lacks is added (Sleep
	// keys them shut, Rest a little down: lid's turn off its reference is half the clip's closing)
	if (Over.LidCloseDeg > 1.f)
	{
		const float Want = FMath::Clamp(Over.Lid, 0.f, 1.f);
		for (int32 S = 0; S < 2; S++)
		{
			const FCompactPoseBoneIndex L1(BoneIdx[AB_LidL + S]), L2(BoneIdx[AB_Lid2L + S]);
			if (!L1.IsValid() || !L2.IsValid())
			{
				continue;
			}
			FTransform& T1 = Output.Pose[L1];
			FTransform& T2 = Output.Pose[L2];
			const FQuat ClipTurn = Bones.GetRefPoseTransform(L1).GetRotation().Inverse() * T1.GetRotation();
			const float ClipShut = FMath::Clamp(2.f * FMath::RadiansToDegrees(ClipTurn.GetAngle()) / Over.LidCloseDeg, 0.f, 1.f);
			const float Shut = FMath::Max(Want, ClipShut);
			const float AddRad = FMath::DegreesToRadians((Shut - ClipShut) * Over.LidCloseDeg * 0.5f);
			if (AddRad < 1e-3f)
			{
				continue;
			}
			// (the eye's side axis in the head's frame: the side turned by the eye's outward look; the left eye, lid_l,
			// looks out toward -Y here)
			const float Out = FMath::DegreesToRadians(Over.LidOutDeg[S]) * (S == 0 ? 1.f : -1.f);
			const FVector AxisHead = (HeadSide0 * FMath::Cos(Out) + HeadFwd0 * FMath::Sin(Out)).GetSafeNormal();
			T1.SetRotation((FQuat(AxisHead, AddRad) * T1.GetRotation()).GetNormalized());
			const FVector AxisLid = T1.GetRotation().Inverse().RotateVector(AxisHead);
			T2.SetRotation((FQuat(AxisLid, AddRad) * T2.GetRotation()).GetNormalized());
			if (Over.LidPush > 1.001f)
			{
				const FVector Grow(FMath::Sqrt(1.f + (Over.LidPush - 1.f) * Shut));
				T1.SetScale3D(Grow);
				T2.SetScale3D(Grow);
			}
		}
	}
	else
	{
		// lids off (AAnimalActor: a generated dog head with no lid skin, lyud.Animals.Lids 0): the clips' own lid keys
		// (Sleep shut, Rest heavy) are held open too, on a body already imported with weighted lid bones
		for (int32 I = AB_LidL; I <= AB_Lid2R; I++)
		{
			const FCompactPoseBoneIndex L(BoneIdx[I]);
			if (L.IsValid())
			{
				Output.Pose[L] = Bones.GetRefPoseTransform(L);
			}
		}
	}
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	// the tail wags: each bone turns about the up axis, the wave running out to the tip
	if (FMath::Abs(Over.WagDeg) > 0.05f)
	{
		for (int32 K = 1; K <= 9; K++)
		{
			const FCompactPoseBoneIndex T(BoneIdx[AB_Tail1 + K - 1]);
			if (!T.IsValid())
			{
				break;
			}
			const float A = Over.WagDeg * FMath::Sin(Over.WagPhase - K * 0.45f) * (0.6f + 0.1f * K);
			AnimalAnimInstanceRotateCS(CS, T, FQuat(FVector::UpVector, FMath::DegreesToRadians(A)));
		}
	}
	// the head to the look target: the neck takes a third, the head the rest, within the reach of a cat's or dog's neck
	if (Over.LookWeight > 1e-3f)
	{
		const FTransform HeadCS = CS.GetComponentSpaceTransform(Head);
		const FVector& Fwd0 = HeadFwd0;
		const FVector Cur = HeadCS.GetRotation().RotateVector(Fwd0).GetSafeNormal();
		FVector Want = (Over.Look - HeadCS.GetLocation()).GetSafeNormal();
		if (!Want.IsNearlyZero())
		{
			const FRotator R = Want.Rotation();
			Want = FRotator(FMath::Clamp(R.Pitch, -55.f, 45.f), FMath::Clamp(FRotator::NormalizeAxis(R.Yaw), -110.f, 110.f), 0.f).Vector();
			const FQuat Full = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Cur, Want), FMath::Clamp(Over.LookWeight, 0.f, 1.f));
			AnimalAnimInstanceRotateCS(CS, Neck1, FQuat::Slerp(FQuat::Identity, Full, 0.2f));
			AnimalAnimInstanceRotateCS(CS, Neck2, FQuat::Slerp(FQuat::Identity, Full, 0.2f));
			const FVector Cur2 = CS.GetComponentSpaceTransform(Head).GetRotation().RotateVector(Fwd0).GetSafeNormal();
			AnimalAnimInstanceRotateCS(CS, Head, FQuat::FindBetweenNormals(Cur2, Full.RotateVector(Cur)));
		}
	}
	// the jaw opens about the head's side axis; panting adds a slow open-close
	const float JawOpen = FMath::Clamp(Over.Jaw + Over.Pant * (0.35f + 0.15f * FMath::Sin(Over.Time * 14.f)), 0.f, 1.f);
	if (Jaw.IsValid() && JawOpen > 0.01f)
	{
		const FQuat HeadQ = CS.GetComponentSpaceTransform(Head).GetRotation();
		const FVector Side = HeadQ.RotateVector(HeadSide0);
		AnimalAnimInstanceRotateCS(CS, Jaw, FQuat(Side, FMath::DegreesToRadians(JawOpen * 26.f)));
	}
	// ears back (fear, a hiss) or forward (interest), about the head's side axis, a little outward
	if (FMath::Abs(Over.EarsBackDeg) > 0.5f)
	{
		const FQuat HeadQ = CS.GetComponentSpaceTransform(Head).GetRotation();
		const FVector Side = HeadQ.RotateVector(HeadSide0);
		const FVector Up = HeadQ.RotateVector(HeadUp0);
		for (int32 Ear = AB_EarL; Ear <= AB_EarR; Ear++)
		{
			const FCompactPoseBoneIndex E(BoneIdx[Ear]);
			if (!E.IsValid())
			{
				continue;
			}
			const bool bLeft = Ear == AB_EarL;
			AnimalAnimInstanceRotateCS(CS, E, FQuat(Up, FMath::DegreesToRadians(Over.EarsBackDeg * 0.4f * (bLeft ? -1.f : 1.f))) * FQuat(Side, FMath::DegreesToRadians(-Over.EarsBackDeg)));
		}
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
	return true;
}

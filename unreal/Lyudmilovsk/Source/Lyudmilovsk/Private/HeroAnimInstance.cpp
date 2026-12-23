#include "HeroAnimInstance.h"

#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"
#include "GameFramework/Actor.h"
#include "LyudMotion.h"

namespace
{
	UAnimSequence* LoadAnim(const FString& Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Hero/Anims/A_Hero_%s.A_Hero_%s"), *Name, *Name));
	}

	/** One of the cast's shared clips (same skeleton): /Game/Characters/Humans/Anims/A_Human_<Name>. */
	UAnimSequence* LoadHumanAnim(const TCHAR* Name)
	{
		return LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Humans/Anims/A_Human_%s.A_Human_%s"), Name, Name),
			nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	// clockwise from ahead, 45 degrees apart
	const TCHAR* Directions[] = { TEXT("Fwd"), TEXT("Fwd_Right"), TEXT("Right"), TEXT("Bwd_Right"),
		TEXT("Bwd"), TEXT("Bwd_Left"), TEXT("Left"), TEXT("Fwd_Left") };

	/** Ground one loop of the clip covers (its root motion), cm. */
	float StrideOf(const UAnimSequence* Seq)
	{
		if (!Seq)
		{
			return 100.f;
		}
		const double Len = Seq->GetPlayLength();
		const float Dist = Seq->ExtractRootMotionFromRange(0.0, Len, FAnimExtractContext()).GetTranslation().Size2D();
		return Dist > 10.f ? Dist : 100.f * Len;
	}

	/** Shares of the look carried by the spine, neck and head (Murmuration's first-person body):
	 *  pitch up, twist (yaw), and the forward flex at full look-down (degrees). */
	struct FLookShare { const TCHAR* Bone; float Up; float Twist; float FlexDeg; };
	/** In the order of FHeroAnimProxy's bones: share K is bone HB_Spine1 + K. */
	const FLookShare LookShares[] = {
		{ TEXT("spine_01"), 0.04f, 0.125f, 1.25f },
		{ TEXT("spine_02"), 0.04f, 0.125f, 1.25f },
		{ TEXT("spine_03"), 0.22f, 0.30f, 8.f },
		{ TEXT("neck_01"), 0.45f, 0.45f, 14.f },
		{ TEXT("head"), 0.f, 0.f, 5.f },
	};
	static_assert(UE_ARRAY_COUNT(LookShares) == FHeroAnimProxy::HB_Head + 1, "LookShares must match FHeroAnimProxy's first bones (HB_Spine1 .. HB_Head)");

	FCompactPoseBoneIndex HeroFindBone(const FBoneContainer& Bones, const TCHAR* Name)
	{
		const int32 M = Bones.GetPoseBoneIndexForBoneName(Name);
		return M == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(M));
	}

	/** Turns bone B about its own joint by Deg about a component-space Axis (the residents' Turn in LyudBodyAnim, on the
	 *  local pose: its children go with it). */
	void HeroFeelTurn(FCompactPose& Pose, FCompactPoseBoneIndex B, const FVector& Axis, float Deg)
	{
		if (!B.IsValid() || FMath::Abs(Deg) < 1e-3f)
		{
			return;
		}
		FQuat Parent = FQuat::Identity;
		for (FCompactPoseBoneIndex Up = Pose.GetParentBoneIndex(B); Up.IsValid(); Up = Pose.GetParentBoneIndex(Up))
		{
			Parent = Pose[Up].GetRotation() * Parent;
		}
		const FQuat Q(Axis, FMath::DegreesToRadians(Deg));
		Pose[B].SetRotation((Parent.Inverse() * Q * Parent * Pose[B].GetRotation()).GetNormalized());
	}

	/** Seconds a swap of one held thing for another takes: down toward the pocket and back up (FHeroBodyFeel::SwitchAge). */
	constexpr float HeroSwapDipSeconds = 0.6f;
}

void FHeroAnimProxy::CacheBoneIndices(const FBoneContainer& Bones)
{
	if (BonesFor == &Bones && BonesSerial == Bones.GetSerialNumber() && BonesSerial != 0)
	{
		return;
	}
	BonesFor = &Bones;
	BonesSerial = Bones.GetSerialNumber();
	for (int32 K = 0; K <= HB_Head; ++K)
	{
		BoneIdx[HB_Spine1 + K] = HeroFindBone(Bones, LookShares[K].Bone).GetInt();
	}
	BoneIdx[HB_Pelvis] = HeroFindBone(Bones, TEXT("pelvis")).GetInt();
	BoneIdx[HB_UpperL] = HeroFindBone(Bones, TEXT("upperarm_l")).GetInt();
	BoneIdx[HB_UpperL + 1] = HeroFindBone(Bones, TEXT("upperarm_r")).GetInt();
	BoneIdx[HB_HandL] = HeroFindBone(Bones, TEXT("hand_l")).GetInt();
	BoneIdx[HB_HandL + 1] = HeroFindBone(Bones, TEXT("hand_r")).GetInt();
	BoneIdx[HB_ClavL] = HeroFindBone(Bones, TEXT("clavicle_l")).GetInt();
	BoneIdx[HB_ClavL + 1] = HeroFindBone(Bones, TEXT("clavicle_r")).GetInt();
}

void FHeroAnimProxy::ShapeReach(float Dt)
{
	// the step's phase: one stride (two steps) per cycle, the walk's and the jog's strides blended as the gaits are, so the
	// held hand dips with the feet and does not jump when the walk turns into a jog
	const float Run = FMath::Clamp((State.Speed - WalkClipSpeed) / FMath::Max(JogClipSpeed - WalkClipSpeed, 1.f), 0.f, 1.f);
	const float WalkLen = WalkStride.Num() > 0 ? WalkStride[0] : 140.f;
	const float JogLen = JogStride.Num() > 0 ? JogStride[0] : WalkLen;
	StepPhase = FMath::Fmod(StepPhase + State.Speed * Dt / FMath::Max(FMath::Lerp(WalkLen, JogLen, Run), 30.f), 1.f);
	const float OnFeet = (1.f - FMath::Clamp(State.Swim, 0.f, 1.f)) * (1.f - FMath::Clamp(State.Sit, 0.f, 1.f));
	const float Walking = FMath::Clamp(State.Speed / 160.f, 0.f, 1.f) * OnFeet;
	HoldWalk = LyudMotion::Damp(HoldWalk, Walking, HoldWalkVel, 0.3f, Dt);

	// only the hand's own blends and holds: a reach (Take, Drink: PostureWeight 1) places the item itself
	if (!Reach.IsActive() || Reach.PostureWeight > 0.5f)
	{
		return;
	}
	const float W = FMath::Clamp(Reach.Weight, 0.f, 1.f);
	FVector Off = FVector::ZeroVector;
	if (W < 0.999f)
	{
		// coming up out of the pocket or going back down into it: a short arc out to the side and forward, round the
		// overshirt, not a straight line through it. ApplyArm blends from the animation's palm by E = SmoothStep(W): an
		// offset of 4 (1 - E) A on the target is a bump of 4 E (1 - E) A on the way, A at the middle, nothing at either end
		// (the mesh faces +Y; the right hand's outside is -X)
		const float E = FMath::SmoothStep(0.f, 1.f, W);
		Off += FVector(-6.f, 5.f, -2.f) * (4.f * (1.f - E));
	}
	if (Feel.bOrdinaryHold)
	{
		const float M = FMath::Clamp(Feel.Motion, 0.f, 1.f);
		// walking the held hand comes down a little and swings with the steps: down at each step, a little side to side
		// over the stride; standing it rises and falls with the breath
		const float Ph = StepPhase * 2.f * PI;
		const float Walk01 = HoldWalk * M;
		Off += FVector(0.8f * FMath::Sin(Ph), 0.f, -2.5f - 1.2f * (0.5f - 0.5f * FMath::Cos(2.f * Ph))) * Walk01;
		Off.Z += 0.45f * (Feel.Breath - 0.5f) * Feel.BreathDepth * M * (1.f - Walk01);
		if (Feel.SwitchAge < HeroSwapDipSeconds)
		{
			// one held thing for another: down toward the pocket and back up again, not straight across
			const float D = FMath::Sin(PI * FMath::Clamp(Feel.SwitchAge / HeroSwapDipSeconds, 0.f, 1.f));
			Off += FVector(-4.f, -6.f, -22.f) * D;
		}
	}
	if (Off.IsNearlyZero(0.01f))
	{
		return;
	}
	Reach.Palm += Off;
	if (Reach.bHasShape && !Reach.Shape.IsEmpty())
	{
		// what the fingers close on goes with the palm (an inline array: nothing allocated)
		Reach.Shape = Reach.Shape.Transformed(FTransform(Off));
	}
}

void FHeroAnimProxy::ApplyBodyFeel(FCompactPose& Pose)
{
	const float M = FMath::Clamp(Feel.Motion, 0.f, 1.f);
	const float Water = 1.f - FMath::Clamp(State.Swim, 0.f, 1.f);
	// the shoulders rise with the breath in (as the residents' do, LyudBodyAnim), and pull up and tremble when he is cold:
	// the clavicles only, so the head and the eyes (the camera) keep still. Left about +Y by minus, right by plus: up.
	const float Breathe = 1.6f * (Feel.Breath - 0.5f) * Feel.BreathDepth * M;
	const float Shiver = FMath::Clamp(Feel.Shiver, 0.f, 1.f) * Water;
	const float Tremble = Shiver * M * (0.7f * FMath::Sin(ShiverClock * 2.f * PI * 9.3f) + 0.45f * FMath::Sin(ShiverClock * 2.f * PI * 13.7f + 1.3f));
	const float Hunch = 4.f * Shiver;
	const float Up = (Breathe + Hunch) * Water;
	HeroFeelTurn(Pose, Bone(HB_ClavL), FVector::YAxisVector, -(Up + Tremble));
	HeroFeelTurn(Pose, Bone(HB_ClavL + 1), FVector::YAxisVector, Up + Tremble * 0.9f);

	// a free arm hangs behind a quick turn and catches up (ArmLag: + turning right). Turning right the left side (+X) goes
	// forward, so the left hand trails back (-Y) and the right one forward: about +X a hanging arm swings to +Y
	const bool bArmsTaken = Bike.Weight > 1e-3f || Ladder.Weight > 1e-3f || Table.Weight > 1e-3f || Seat.Weight > 1e-3f;
	const float Free = Water * (1.f - FMath::Clamp(State.Sit, 0.f, 1.f));
	if (bArmsTaken || Free < 1e-3f || FMath::Abs(ArmLag) < 0.02f)
	{
		return;
	}
	const float Lag = ArmLag * Free;
	if (Reach.LeftWeight < 1e-3f && Reach.LeftFist < 1e-3f)
	{
		HeroFeelTurn(Pose, Bone(HB_UpperL), FVector::XAxisVector, -Lag);
	}
	if (!Reach.IsActive())
	{
		HeroFeelTurn(Pose, Bone(HB_UpperL + 1), FVector::XAxisVector, Lag);
	}
}

void FHeroAnimProxy::KeepHandsOutsideClothes(FCompactPose& Pose)
{
	auto CS = [&](FCompactPoseBoneIndex B)
	{
		FTransform T = Pose[B];
		for (FCompactPoseBoneIndex Up = Pose.GetParentBoneIndex(B); Up.IsValid(); Up = Pose.GetParentBoneIndex(Up))
		{
			T = T * Pose[Up];
		}
		return T;
	};
	// the bones were found once for this bone container (CacheBoneIndices, before the evaluation's work)
	const FCompactPoseBoneIndex Pelvis = Bone(HB_Pelvis), Chest = Bone(HB_Spine3);
	if (!Pelvis.IsValid() || !Chest.IsValid())
	{
		return;
	}
	const float ZLow = (float)CS(Pelvis).GetLocation().Z - 25.f, ZHigh = (float)CS(Chest).GetLocation().Z + 15.f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FCompactPoseBoneIndex Upper = Bone(HB_UpperL + Side);
		const FCompactPoseBoneIndex Hand = Bone(HB_HandL + Side);
		if (!Upper.IsValid() || !Hand.IsValid())
		{
			continue;
		}
		const FTransform UpperCS = CS(Upper);
		const FVector Shoulder = UpperCS.GetLocation();
		const FVector H = CS(Hand).GetLocation();
		const float HZ = (float)H.Z, HY = (float)H.Y;
		const float Sign = Shoulder.X >= 0.f ? 1.f : -1.f;     // the mesh faces +Y: its left is +X
		// how much the hand is in the clothes' way: by height along the torso and depth in front of / behind it
		const float InBand = FMath::SmoothStep(ZLow - 10.f, ZLow, HZ) * (1.f - FMath::SmoothStep(ZHigh, ZHigh + 10.f, HZ));
		const float InDepth = 1.f - FMath::SmoothStep(ClothesHalfDepth, ClothesHalfDepth + 12.f, FMath::Abs(HY));
		const float Want = ClothesHalfWidth * InBand * InDepth;
		const float Out = Sign * (float)H.X;
		if (Want <= Out)
		{
			continue;
		}
		const FVector From = H - Shoulder;
		const FVector To = FVector(Sign * Want, H.Y, H.Z) - Shoulder;
		const FQuat Delta = FQuat::FindBetweenVectors(From, To.GetSafeNormal() * From.Size());
		FTransform NewCS = UpperCS;
		NewCS.SetRotation((Delta * UpperCS.GetRotation()).GetNormalized());
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Upper);
		Pose[Upper] = Parent.IsValid() ? NewCS.GetRelativeTransform(CS(Parent)) : NewCS;
	}
}

void FHeroAnimProxy::PlaceSwimmer(FCompactPose& Pose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	// found once for this bone container (CacheBoneIndices), not an FName made from text on every swimming frame
	const FCompactPoseBoneIndex Head = Bone(HB_Head);
	if (!Head.IsValid())
	{
		return;
	}
	auto HeadCS = [&](const FCompactPose& P)
	{
		FTransform T = P[Head];
		for (FCompactPoseBoneIndex Up = P.GetParentBoneIndex(Head); Up.IsValid(); Up = P.GetParentBoneIndex(Up))
		{
			T = T * P[Up];
		}
		return T.GetLocation();
	};
	if (!bStandHead && Idle)
	{
		FCompactPose Stand;
		Stand.SetBoneContainer(&Bones);
		FBlendedCurve Curve;
		Curve.InitFrom(Bones);
		UE::Anim::FStackAttributeContainer Attr;
		FAnimationPoseData Data(Stand, Curve, Attr);
		Idle->GetAnimationPose(Data, FAnimExtractContext(0.0, false));
		Stand[FCompactPoseBoneIndex(0)].SetTranslation(FVector::ZeroVector);
		StandHead = HeadCS(Stand);
		bStandHead = true;
	}
	// the head where a standing one is (the eyes, the camera, stay put), the body turned about it: lying along the
	// stroke (the mesh faces +Y, so pitching the head up is a turn about +X)
	const FVector H = HeadCS(Pose);
	const FQuat Q = FQuat::Slerp(FQuat::Identity, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(State.SwimPitch)), State.Swim);
	const FVector Want = FMath::Lerp(H, StandHead, State.Swim);
	const FTransform R(Q, Want - Q.RotateVector(H));
	const FCompactPoseBoneIndex Root(0);
	Pose[Root] = Pose[Root] * R;
}

void UHeroAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	Idle = LoadAnim(TEXT("Idle"));
	SwimIdle = LoadHumanAnim(TEXT("SwimIdle"));
	SwimFwd = LoadHumanAnim(TEXT("SwimFwd"));
	Walk.Reset();
	Jog.Reset();
	WalkStride.Reset();
	JogStride.Reset();
	for (const TCHAR* Dir : Directions)
	{
		Walk.Add(LoadAnim(FString(TEXT("Walk_")) + Dir));
		Jog.Add(LoadAnim(FString(TEXT("Jog_")) + Dir));
		WalkStride.Add(StrideOf(Walk.Last()));
		JogStride.Add(StrideOf(Jog.Last()));
	}
	// the speeds the clips were made for: the gaits blend between them
	if (Walk[0] && Jog[0])
	{
		WalkClipSpeed = WalkStride[0] / Walk[0]->GetPlayLength();
		JogClipSpeed = FMath::Max(WalkClipSpeed + 1.f, JogStride[0] / Jog[0]->GetPlayLength());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Hero: locomotion clips missing (unreal/scripts/import_hero.sh)"));
	}
}

void FHeroAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UHeroAnimInstance* Hero = CastChecked<UHeroAnimInstance>(InAnimInstance);
	State = Hero->State;
	Idle = Hero->Idle;
	Walk = Hero->Walk;
	Jog = Hero->Jog;
	WalkStride = Hero->WalkStride;
	JogStride = Hero->JogStride;
	SwimIdle = Hero->SwimIdle;
	SwimFwd = Hero->SwimFwd;
	WalkClipSpeed = Hero->WalkClipSpeed;
	JogClipSpeed = Hero->JogClipSpeed;
	Reach = Hero->Reach;
	Bike = Hero->Bike;
	Ladder = Hero->Ladder;
	Table = Hero->Table;
	Seat = Hero->Seat;
	Feel = Hero->Feel;

	// the body's own motion (game thread, nothing allocated): the arms' lag behind a turn of the body, the shiver's clock,
	// the step's phase and the hold's shape
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	const float M = FMath::Clamp(Feel.Motion, 0.f, 1.f);
	if (const AActor* Body = InAnimInstance->GetOwningActor())
	{
		const float Yaw = (float)Body->GetActorRotation().Yaw;
		const float Rate = bHasBodyYaw && Dt > 1e-4f ? FMath::FindDeltaAngleDegrees(LastBodyYaw, Yaw) / Dt : 0.f;
		LastBodyYaw = Yaw;
		bHasBodyYaw = true;
		// a quick turn of ~330 deg/s leaves the hands ~6 degrees behind; they catch up without a bounce
		ArmLag = LyudMotion::Damp(ArmLag, FMath::Clamp(Rate * 0.018f, -6.f, 6.f) * M, ArmLagVel, 0.16f, Dt);
	}
	ShiverClock = Feel.Shiver > 1e-3f ? FMath::Fmod(ShiverClock + Dt, 100.f) : 0.f;
	ShapeReach(Dt);
}

bool FHeroAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Idle)
	{
		Output.ResetToRefPose();
		return true;
	}
	CacheBoneIndices(Output.Pose.GetBoneContainer());

	// idle, walk and jog by speed, the two nearest of 8 directions by the direction of travel; every
	// clip is played by distance over its own stride, so the planted foot doesn't slip
	struct FEntry { const UAnimSequence* Seq; double Time; float Weight; };
	TArray<FEntry, TInlineAllocator<7>> Entries;
	// in the water the swim clips take over (treading water, the forward stroke), played by their own clock
	const float Swim = SwimIdle && SwimFwd ? State.Swim : 0.f;
	const float Land = 1.f - Swim;
	const bool bLoco = Walk.Num() == 8 && Jog.Num() == 8;
	// crouched the steps are short and slow: the walk plays in full from a slow creep on (played by distance its feet stay planted),
	// not half-blended with the idle, which would slide them
	const float Moving = bLoco ? FMath::Lerp(FMath::Clamp(State.Speed / WalkClipSpeed, 0.f, 1.f), FMath::Clamp(State.Speed / 30.f, 0.f, 1.f), State.Crouch) : 0.f;
	const float Run = FMath::Clamp((State.Speed - WalkClipSpeed) / (JogClipSpeed - WalkClipSpeed), 0.f, 1.f);
	if (Moving < 1.f && Land > 1e-3f)
	{
		Entries.Add({ Idle, FMath::Fmod(State.IdleTime, (double)Idle->GetPlayLength()), (1.f - Moving) * Land });
	}
	if (Moving > 0.f && Land > 1e-3f)
	{
		const float A = FMath::Fmod(State.MoveAngle + 360.f, 360.f) / 45.f;
		const int32 I0 = FMath::FloorToInt(A) % 8;
		const int32 I1 = (I0 + 1) % 8;
		const float F = A - FMath::FloorToFloat(A);
		auto Add = [&](const TArray<TObjectPtr<UAnimSequence>>& Set, const TArray<float>& Stride, int32 I, float W)
		{
			if (W * Land > 1e-3f && Set[I])
			{
				Entries.Add({ Set[I], FMath::Fmod(State.Distance, (double)Stride[I]) / Stride[I] * Set[I]->GetPlayLength(), W * Land });
			}
		};
		Add(Walk, WalkStride, I0, Moving * (1.f - Run) * (1.f - F));
		Add(Walk, WalkStride, I1, Moving * (1.f - Run) * F);
		Add(Jog, JogStride, I0, Moving * Run * (1.f - F));
		Add(Jog, JogStride, I1, Moving * Run * F);
	}
	if (Swim > 1e-3f)
	{
		const float Fwd = FMath::Clamp(State.SwimMove, 0.f, 1.f);
		if (Fwd < 1.f)
		{
			Entries.Add({ SwimIdle, FMath::Fmod(State.SwimTime, (double)SwimIdle->GetPlayLength()), Swim * (1.f - Fwd) });
		}
		if (Fwd > 0.f)
		{
			Entries.Add({ SwimFwd, FMath::Fmod(State.SwimTime, (double)SwimFwd->GetPlayLength()), Swim * Fwd });
		}
	}

	auto Sample = [](const FEntry& E, FCompactPose& Pose, FBlendedCurve& Curve, UE::Anim::FStackAttributeContainer& Attr)
	{
		FAnimationPoseData Data(Pose, Curve, Attr);
		E.Seq->GetAnimationPose(Data, FAnimExtractContext(E.Time, false, FDeltaTimeRecord(), true));
	};
	if (Entries.Num() == 1)
	{
		Sample(Entries[0], Output.Pose, Output.Curve, Output.CustomAttributes);
	}
	else
	{
		TArray<FCompactPose, TInlineAllocator<7>> Poses;
		TArray<FBlendedCurve, TInlineAllocator<7>> Curves;
		TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<7>> Attrs;
		TArray<float, TInlineAllocator<7>> Weights;
		Poses.SetNum(Entries.Num());
		Curves.SetNum(Entries.Num());
		Attrs.SetNum(Entries.Num());
		float Total = 0.f;
		for (const FEntry& E : Entries)
		{
			Total += E.Weight;
		}
		for (int32 i = 0; i < Entries.Num(); ++i)
		{
			Poses[i].SetBoneContainer(&Output.Pose.GetBoneContainer());
			Curves[i].InitFrom(Output.Curve);
			Sample(Entries[i], Poses[i], Curves[i], Attrs[i]);
			Weights.Add(Entries[i].Weight / Total);
		}
		FAnimationPoseData OutData(Output);
		FAnimationRuntime::BlendPosesTogether(Poses, Curves, Attrs, Weights, OutData);
	}

	// in place: the capsule moves the body
	const FCompactPoseBoneIndex RootIndex(0);
	Output.Pose[RootIndex].SetTranslation(FVector::ZeroVector);
	if (Swim > 1e-3f)
	{
		PlaceSwimmer(Output.Pose);
	}

	// the mannequin's arms swing close to its slim body; the hero's oversized overshirt and hoodie are
	// far wider, so the hands would pass through the clothes (and, running, in front of the eyes)
	KeepHandsOutsideClothes(Output.Pose);

	// sneaking up on a bird: down on the haunches, the walk's feet kept where they step
	HandReach::ApplyCrouch(Output.Pose, State.Crouch, CrouchDrop);
	// on a bench (a train's): the clips' idle stands, the body sits
	HandReach::ApplySit(Output.Pose, State.Sit, State.SeatZ);
	// on a bicycle: hips on the saddle, feet on the pedals, the trunk leaned to the bars (the arms come after the look)
	LyudBikeRider::ApplyBody(Output.Pose, Bike);
	// on a ladder: the hips out from it, the feet on its rungs (the hands come after the look)
	LyudBikeRider::ApplyBody(Output.Pose, Ladder);

	// reaching for something: the body crouches and leans to it first (the look builds on that)
	const FPalmFrame AnimPalm = Reach.IsActive() ? HandReach::CurrentPalm(Output.Pose) : FPalmFrame();
	if (Reach.IsActive())
	{
		HandReach::ApplyPosture(Output.Pose, Reach);
	}

	// the spine, neck and head follow the look (component space: the mesh faces +Y, up is +Z,
	// so look-right is +Z yaw and look-up a rotation about +X)
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const float LookUp = FMath::Max(0.f, State.LookPitch);
	const float LookDown = -FMath::Min(0.f, State.LookPitch);
	const float Flex = FMath::Square(FMath::SmoothStep(25.f, 80.f, LookDown));
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	FQuat ParentCS = FQuat::Identity;
	bool bFirst = true;
	for (int32 K = 0; K <= HB_Head; ++K)
	{
		const FLookShare& S = LookShares[K];
		const FCompactPoseBoneIndex B = Bone(HB_Spine1 + K);
		if (!B.IsValid())
		{
			break;
		}
		if (bFirst)
		{
			ParentCS = CS.GetComponentSpaceTransform(Bones.GetParentBoneIndex(B)).GetRotation();
			bFirst = false;
		}
		const float PitchDeg = LookUp * S.Up - Flex * S.FlexDeg;
		// twist about up, then pitch about the look's own sideways axis
		const FVector LookSide = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(State.LookYaw)).RotateVector(FVector::XAxisVector);
		const FQuat Q = FQuat(LookSide, FMath::DegreesToRadians(PitchDeg))
			* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(State.LookYaw * S.Twist));
		// local = parent^-1 * Q * parent * local
		const FQuat Local = Output.Pose[B].GetRotation();
		const FQuat NewLocal = (ParentCS.Inverse() * Q * ParentCS * Local).GetNormalized();
		Output.Pose[B].SetRotation(NewLocal);
		ParentCS = ParentCS * NewLocal;
	}
	// the shoulders' breath and shiver, the free arms' lag (before the arms are sent anywhere: the reach's IK starts from them)
	ApplyBodyFeel(Output.Pose);
	if (Reach.IsActive())
	{
		HandReach::ApplyArm(Output.Pose, Reach, AnimPalm);
	}
	// the left hand sent somewhere of its own (the lighter held up to the cigarette in the right fingers)
	if (Reach.LeftWeight > 1e-3f)
	{
		HandReach::ApplyLeftArm(Output.Pose, Reach);
	}
	// a two-handed thing: the other handle in the left fist (it rides on hand_l wherever the arm swings), or the lighter
	if ((Reach.IsActive() || Reach.LeftWeight > 1e-3f) && Reach.LeftFist > 1e-3f)
	{
		HandReach::ApplyLeftFist(Output.Pose, Reach.LeftFist);
	}
	LyudBikeRider::ApplyArms(Output.Pose, Bike);
	LyudBikeRider::ApplyArms(Output.Pose, Ladder);
	LyudBikeRider::ApplyArms(Output.Pose, Table);
	LyudBikeRider::ApplyArms(Output.Pose, Seat);
	return true;
}

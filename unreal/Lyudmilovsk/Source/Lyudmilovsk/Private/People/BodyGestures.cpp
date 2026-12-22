#include "BodyGestures.h"

#include "TwoBoneIK.h"

using LyudPeople::EManner;
using LyudPeople::EProp;

namespace
{
	/** A goal for an arm written for the right hand, "out" being away from the body's middle: (out, forward, up). */
	struct FV
	{
		float Out, Fwd, Up;
	};

	FVector Side(int32 S, const FV& V)
	{
		// the mesh's left is +X: the left arm's "out" is +X, the right arm's -X
		return FVector(S == 0 ? V.Out : -V.Out, V.Fwd, V.Up);
	}

	void BodyGesturesHand(FLyudGesturePose& G, int32 S, float Weight, uint8 Anchor, const FV& At, const FV& Fingers, const FV& Palm, float Curl)
	{
		FLyudArmGoal& A = G.Arm[S];
		A.Weight = Weight;
		A.Anchor = Anchor;
		A.Offset = Side(S, At);
		A.Fingers = Side(S, Fingers).GetSafeNormal();
		A.Palm = Side(S, Palm).GetSafeNormal();
		A.Curl = Curl;
	}

	FV BodyGesturesMix(const FV& A, const FV& B, float T)
	{
		return { FMath::Lerp(A.Out, B.Out, T), FMath::Lerp(A.Fwd, B.Fwd, T), FMath::Lerp(A.Up, B.Up, T) };
	}

	/** 0 .. 1 .. 0 over a gesture that begins and ends: in over In seconds, out over the last Out. */
	float Envelope(float T, float Left, float In, float Out)
	{
		const float A = FMath::SmoothStep(0.f, In, T);
		return Left < 0.f ? A : A * FMath::SmoothStep(0.f, Out, Left);
	}

	/** A hand's trip somewhere and back within a cycle: 0 at rest, 1 there (from At for Stay seconds, Move to get there). */
	float Trip(float T, float Cycle, float At, float Stay, float Move)
	{
		const float P = FMath::Fmod(T, Cycle);
		return FMath::SmoothStep(At - Move, At, P) * (1.f - FMath::SmoothStep(At + Stay, At + Stay + Move, P));
	}

	constexpr uint8 BodyGesturesPelvis = 0, BodyGesturesChest = 1, BodyGesturesHead = 2;

	// --- the worker's helpers: component space worked out from the local pose, bone by bone ---

	FTransform CS(const FCompactPose& Pose, FCompactPoseBoneIndex I)
	{
		FTransform T = Pose[I];
		for (FCompactPoseBoneIndex P = Pose.GetParentBoneIndex(I); P.IsValid(); P = Pose.GetParentBoneIndex(P))
		{
			T = T * Pose[P];
		}
		return T;
	}

	FTransform ParentCS(const FCompactPose& Pose, FCompactPoseBoneIndex I)
	{
		const FCompactPoseBoneIndex P = Pose.GetParentBoneIndex(I);
		return P.IsValid() ? CS(Pose, P) : FTransform::Identity;
	}

	/** Turns a bone (and so its children) by a component-space rotation about its own joint. */
	void TurnCS(FCompactPose& Pose, FCompactPoseBoneIndex I, const FQuat& Q)
	{
		const FTransform Parent = ParentCS(Pose, I);
		const FQuat Now = (Pose[I] * Parent).GetRotation();
		Pose[I].SetRotation((Parent.GetRotation().Inverse() * (Q * Now)).GetNormalized());
	}

	void TurnDeg(FCompactPose& Pose, int32 Bone, const FVector& Axis, float Deg)
	{
		if (Bone != INDEX_NONE && FMath::Abs(Deg) > 0.01f)
		{
			TurnCS(Pose, FCompactPoseBoneIndex(Bone), FQuat(Axis, FMath::DegreesToRadians(Deg)));
		}
	}

	void SetCS(FCompactPose& Pose, FCompactPoseBoneIndex I, const FTransform& Want)
	{
		Pose[I] = Want.GetRelativeTransform(ParentCS(Pose, I));
		Pose[I].NormalizeRotation();
	}

	int32 BodyGesturesFind(const FBoneContainer& Bones, const TCHAR* Name, const TCHAR* Suffix = nullptr)
	{
		const FName N(Suffix ? *FString::Printf(TEXT("%s_%s"), Name, Suffix) : Name);
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(N);
		return MeshIndex == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)).GetInt();
	}

	void FindBones(const FBoneContainer& Bones, FLyudGestureBones& B)
	{
		B.For = &Bones;
		B.Serial = Bones.GetSerialNumber();
		B.Pelvis = BodyGesturesFind(Bones, TEXT("pelvis"));
		B.Spine[0] = BodyGesturesFind(Bones, TEXT("spine_01"));
		B.Spine[1] = BodyGesturesFind(Bones, TEXT("spine_02"));
		B.Spine[2] = BodyGesturesFind(Bones, TEXT("spine_03"));
		B.Neck = BodyGesturesFind(Bones, TEXT("neck_01"));
		B.Head = BodyGesturesFind(Bones, TEXT("head"));
		static const TCHAR* Sides[2] = { TEXT("l"), TEXT("r") };
		static const TCHAR* Fingers[4] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
		for (int32 S = 0; S < 2; S++)
		{
			B.Arm[S][0] = BodyGesturesFind(Bones, TEXT("upperarm"), Sides[S]);
			B.Arm[S][1] = BodyGesturesFind(Bones, TEXT("lowerarm"), Sides[S]);
			B.Arm[S][2] = BodyGesturesFind(Bones, TEXT("hand"), Sides[S]);
			B.Knuckle[S] = BodyGesturesFind(Bones, TEXT("middle_01"), Sides[S]);
			B.ThumbBase[S] = BodyGesturesFind(Bones, TEXT("thumb_01"), Sides[S]);
			B.PinkyBase[S] = BodyGesturesFind(Bones, TEXT("pinky_01"), Sides[S]);
			B.ThumbTip[S] = BodyGesturesFind(Bones, TEXT("thumb_03"), Sides[S]);
			for (int32 F = 0; F < 4; F++)
			{
				for (int32 J = 0; J < 3; J++)
				{
					B.Finger[S][F * 3 + J] = BodyGesturesFind(Bones, *FString::Printf(TEXT("%s_0%d"), Fingers[F], J + 1), Sides[S]);
				}
			}
			for (int32 J = 0; J < 3; J++)
			{
				B.Thumb[S][J] = BodyGesturesFind(Bones, *FString::Printf(TEXT("thumb_0%d"), J + 1), Sides[S]);
			}
		}
	}

	/** The palm's frame of the pose now (as Bikes/LyudBikeRider's): the fingers' way from the wrist to the middle knuckle,
	 *  and "out of the palm", the side the thumb's tip is on. False without the hand's bones. */
	bool PalmFrame(const FCompactPose& Pose, const FLyudGestureBones& B, int32 S, FVector& Fd, FVector& Pn)
	{
		if (B.Arm[S][2] == INDEX_NONE || B.Knuckle[S] == INDEX_NONE || B.ThumbBase[S] == INDEX_NONE || B.PinkyBase[S] == INDEX_NONE)
		{
			return false;
		}
		const FVector Wr = CS(Pose, FCompactPoseBoneIndex(B.Arm[S][2])).GetLocation();
		const FVector Kn = CS(Pose, FCompactPoseBoneIndex(B.Knuckle[S])).GetLocation();
		Fd = (Kn - Wr).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		FVector Across = CS(Pose, FCompactPoseBoneIndex(B.ThumbBase[S])).GetLocation() - CS(Pose, FCompactPoseBoneIndex(B.PinkyBase[S])).GetLocation();
		Across = (Across - Fd * FVector::DotProduct(Across, Fd)).GetSafeNormal();
		Pn = FVector::CrossProduct(Across, Fd);
		if (LyudAnimFixBits() & 32)
		{
			// out of the palm by the hand's side (the mesh's left +X): a relaxed thumb's tip lies nearly in the palm's
			// plane, and its side flipped the palm and the fingers' curl from one frame to the next
			Pn *= S == 0 ? 1.f : -1.f;
			return true;
		}
		const int32 TipBone = B.ThumbTip[S] != INDEX_NONE ? B.ThumbTip[S] : B.ThumbBase[S];
		const FVector Tip = CS(Pose, FCompactPoseBoneIndex(TipBone)).GetLocation();
		if (FVector::DotProduct(Tip - (Wr + (Kn - Wr) * 0.6f), Pn) < 0.f)
		{
			Pn = -Pn;
		}
		return true;
	}

	/** P pushed out of the torso: a capsule from the pelvis to spine_03, 14 cm round for a grown-up (times Scale). */
	FVector BodyGesturesOutOfTorso(const FCompactPose& Pose, const FLyudGestureBones& B, const FVector& P, float Scale)
	{
		if (B.Pelvis == INDEX_NONE || B.Spine[2] == INDEX_NONE)
		{
			return P;
		}
		const FVector A = CS(Pose, FCompactPoseBoneIndex(B.Pelvis)).GetLocation(), C = CS(Pose, FCompactPoseBoneIndex(B.Spine[2])).GetLocation();
		const FVector Q = FMath::ClosestPointOnSegment(P, A, C);
		const FVector D = P - Q;
		const float R = 14.f * FMath::Clamp(Scale, 0.5f, 1.3f);
		if (D.SizeSquared() >= R * R)
		{
			return P;
		}
		// (straight out from the spine; a hand right on it goes forward, the mesh's face +Y)
		const FVector Dir = FVector(D.X, D.Y, 0.f).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		return Q + FVector(0.f, 0.f, D.Z) + Dir * R;
	}
}

namespace LyudGesture
{
	FName ClipFor(EManner Manner)
	{
		static const FName FoldArms(TEXT("FoldArms"));
		// the yacht school's (docs/yacht_school.md "Clips (part D)"), in EManner's order from SailRig
		static const FName Sail[] = { TEXT("Sail_Rig_Mast"), TEXT("Sail_Rig_Knot"), TEXT("Sail_Hose"), TEXT("Sail_Knots_Sit"),
			TEXT("Sail_Listen_Class"), TEXT("Sail_Coach_Point"), TEXT("Sail_Coach_Megaphone"), TEXT("Sail_Whistle"), TEXT("Sail_Flag_Hoist"),
			TEXT("Sail_Watch_Sea"), TEXT("Sail_Cheer") };
		// (the sail manners run from SailRig to SailCheer; the chores, the guitar and the promenade's after them have no clip of their own here)
		static_assert(sizeof(Sail) / sizeof(Sail[0]) == (int)EManner::SailCheer + 1 - (int)EManner::SailRig, "a clip per sail manner");
		if (Manner >= EManner::SailRig && Manner <= EManner::SailCheer)
		{
			return Sail[(int)Manner - (int)EManner::SailRig];
		}
		return Manner == EManner::FoldArms ? FoldArms : NAME_None;
	}

	bool ClipSeated(EManner Manner)
	{
		return Manner == EManner::SailKnots || Manner == EManner::SailListen;
	}

	EHold HoldOf(EProp Prop)
	{
		switch (Prop)
		{
		case EProp::Phone: return EHold::Palm;
		case EProp::Cigarette:
		case EProp::Brush: return EHold::Fingers;
		case EProp::Camera:
		case EProp::Binoculars:
		case EProp::Newspaper:
		case EProp::Book:
		case EProp::Knitting: return EHold::TwoHands;
		case EProp::Rod: return EHold::Pointing;
		case EProp::Spade:
		case EProp::Mop:
		case EProp::Broom:
		case EProp::Rake: return EHold::Shaft;
		case EProp::Torch: return EHold::Pointing;
		case EProp::Bag: return EHold::Hanging;
		case EProp::Suitcase: return EHold::Hanging;
		case EProp::CakeBox:                        // by its string's loop, as the bag
		case EProp::Flowers: return EHold::Hanging; // heads down by the side

		case EProp::Megaphone:
		case EProp::Stopwatch:
		case EProp::Clipboard:
		case EProp::Bailer: return EHold::Palm;
		case EProp::Whistle: return EHold::Fingers;
		case EProp::HoseNozzle: return EHold::Pointing;
		case EProp::KnotCord: return EHold::TwoHands;
		case EProp::Guitar: return EHold::TwoHands;
		default: return EHold::Upright;
		}
	}

	void Eval(EManner Manner, float T, float Left, const FBody& Body, FLyudGesturePose& G)
	{
		G = FLyudGesturePose();
		G.Scale = Body.Scale;
		// the main hand and the other one
		const int32 M = Body.bLeftHanded ? 0 : 1, O = 1 - M;
		// which way "toward the main hand's side" is for the head (yaw and roll are toward the left)
		const float MainSide = Body.bLeftHanded ? 1.f : -1.f;
		const float Ph = (float)(Body.Seed % 628u) * 0.01f;
		const float E = Envelope(T, Left, 0.5f, 0.5f);
		const float Sit = Body.bSeated ? 1.f : 0.f;
		// a sky show's bearing, degrees to the body's left (HeadYaw's way; 0 without one): the head turns to it as far as it
		// goes (the rest is the body's turn, the life's)
		const float ShowLeft = Body.bSkyDir ? FMath::Clamp(-FMath::UnwindDegrees(Body.SkyYaw), -60.f, 60.f) : 0.f;
		switch (Manner)
		{
		case EManner::HandsHips:
			for (int32 S = 0; S < 2; S++)
			{
				BodyGesturesHand(G, S, E, BodyGesturesPelvis, { 17.f, 1.f, 5.f }, { 0.1f, 0.5f, -0.85f }, { -1.f, 0.f, 0.f }, 0.25f);
			}
			break;
		case EManner::HandsBack:
			// one hand holds the other wrist behind the back
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 2.f, -15.f, -1.f }, { -0.8f, -0.1f, -0.6f }, { 0.f, -1.f, 0.f }, 0.5f);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 5.f, -14.f, 1.f }, { -0.8f, -0.1f, -0.6f }, { 0.f, -1.f, 0.f }, 0.3f);
			G.SpinePitch = (Body.bWalking ? 3.f : 1.f) * E;
			break;
		case EManner::Stretch:
		{
			const float W = Envelope(T, Left, 1.1f, 0.9f);
			for (int32 S = 0; S < 2; S++)
			{
				BodyGesturesHand(G, S, W, BodyGesturesHead, { 17.f, -3.f, 36.f }, { 0.25f, -0.1f, 1.f }, { 0.f, 1.f, 0.f }, 0.1f);
			}
			G.SpinePitch = -7.f * W;
			G.HeadPitch = 12.f * W;
			break;
		}
		case EManner::Yawn:
		{
			const float W = Envelope(T, Left, 0.8f, 0.7f);
			// (the hand's middle ~1.5 cm behind its palm: the palm on the lips ~12 cm ahead, not in them)
			BodyGesturesHand(G, M, W, BodyGesturesHead, { 1.f, 13.5f, 3.f }, { -0.7f, 0.f, 0.7f }, { 0.f, -1.f, 0.f }, 0.25f);
			G.HeadPitch = 9.f * W;
			G.Jaw = 0.85f * FMath::SmoothStep(0.5f, 1.3f, T) * (Left < 0.f ? 1.f : FMath::SmoothStep(0.2f, 0.9f, Left));
			G.bEyesShut = G.Jaw > 0.5f;
			break;
		}
		case EManner::ScratchHead:
		{
			const float Rub = FMath::Sin(T * 21.f) * 1.3f;
			BodyGesturesHand(G, M, E, BodyGesturesHead, { 7.f, -3.f + Rub, 19.f }, { -0.5f, 0.1f, -0.2f }, { -0.6f, 0.f, -0.8f }, 0.45f);
			G.HeadPitch = -6.f * E;
			G.HeadRoll = MainSide * 5.f * E;            // into the scratching hand (as it was drawn: the roll's sign is fixed in Apply)
			break;
		}
		case EManner::CheckWatch:
			// the watch is on the other wrist: the forearm across the chest, a look down at it
			BodyGesturesHand(G, O, E, BodyGesturesChest, { -3.f, 23.f, -9.f + 4.f * Sit }, { -1.f, 0.15f, 0.f }, { 0.f, 0.2f, -1.f }, 0.5f);
			G.HeadPitch = -24.f * E;
			G.HeadYaw = MainSide * 8.f * E;
			break;
		case EManner::LookSky:
			G.HeadPitch = (24.f + 3.f * FMath::Sin(T * 0.5f + Ph)) * E;
			// (at a show the eyes stay on it: a smaller wander round its bearing)
			G.HeadYaw = (ShowLeft + (Body.bSkyDir ? 6.f : 14.f) * FMath::Sin(T * 0.23f + Ph)) * E;
			G.SpinePitch = -4.f * E;
			break;
		case EManner::ShadeEyes:
			BodyGesturesHand(G, M, E, BodyGesturesHead, { 3.f, 11.f, 13.f }, { -1.f, 0.15f, 0.f }, { 0.f, 0.f, -1.f }, 0.1f);
			G.HeadPitch = 3.f * E;
			break;
		case EManner::RubHands:
		{
			const float R = FMath::Sin(T * 15.f) * 2.2f;
			// (each hand's middle ~1.5 cm behind its palm: 1.6 cm out each, the palms meet)
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 1.6f, 21.f + R, -7.f }, { -0.25f, 0.9f, 0.35f }, { -1.f, 0.f, 0.f }, 0.15f);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { 1.6f, 21.f - R, -7.f }, { -0.25f, 0.9f, 0.35f }, { -1.f, 0.f, 0.f }, 0.15f);
			G.SpinePitch = 5.f * E;
			G.HeadPitch = -8.f * E;
			break;
		}
		case EManner::HugSelf:
			// each hand on the other arm, shoulders up, a little hunched
			BodyGesturesHand(G, M, E, BodyGesturesChest, { -13.f, 13.f, -6.f - 3.f * Sit }, { -0.9f, 0.2f, 0.35f }, { 0.2f, -1.f, 0.f }, 0.45f);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { -11.f, 15.f, -11.f - 3.f * Sit }, { -0.9f, 0.2f, 0.3f }, { 0.2f, -1.f, 0.f }, 0.45f);
			G.SpinePitch = 6.f * E;
			G.HeadPitch = -7.f * E;
			break;
		case EManner::Wave:
		{
			const float W = Envelope(T, Left, 0.35f, 0.45f);
			BodyGesturesHand(G, M, W, BodyGesturesHead, { 24.f + 6.f * FMath::Sin(T * 13.f), 6.f, 17.f }, { 0.15f, 0.f, 1.f }, { 0.f, 1.f, 0.f }, 0.f);
			break;
		}
		case EManner::Nod:
			G.HeadPitch = -11.f * FMath::Max(0.f, FMath::Sin(T * 7.f)) * Envelope(T, Left, 0.15f, 0.3f);
			break;
		case EManner::Point:
		{
			const float W = Envelope(T, Left, 0.35f, 0.5f);
			BodyGesturesHand(G, M, W, BodyGesturesChest, { 13.f, 46.f, 3.f }, { 0.15f, 1.f, 0.05f }, { 0.f, 0.f, -1.f }, 0.1f);
			break;
		}
		case EManner::PointSky:
		{
			// the arm up and out at it, the head back after the hand; held a while, the hand not quite still
			const float W = Envelope(T, Left, 0.5f, 0.6f);
			const float Bob = 1.5f * FMath::Sin(T * 2.3f + Ph);
			if (!Body.bSkyDir)
			{
				BodyGesturesHand(G, M, W, BodyGesturesHead, { 22.f, 34.f, 26.f + Bob }, { 0.1f, 0.6f, 0.75f }, { 0.f, 0.f, -1.f }, 0.1f);
				G.HeadPitch = 20.f * W;
			}
			else
			{
				// at the show: the arm that has it on its own side points (the main one unless it is well off to the other
				// side), turned round the head toward its bearing; the head after it
				const float Toward = FMath::Clamp(-FMath::UnwindDegrees(Body.SkyYaw), -100.f, 100.f) * MainSide;   // + to the main side
				const int32 PS = Toward >= -25.f ? M : O;
				const float A = FMath::DegreesToRadians(FMath::Clamp(PS == M ? Toward : -Toward, -20.f, 80.f));
				const float SinA = FMath::Sin(A), CosA = FMath::Cos(A);
				BodyGesturesHand(G, PS, W, BodyGesturesHead, { 40.f * SinA, 40.f * CosA, 26.f + Bob }, { 0.6f * SinA, 0.6f * CosA, 0.75f }, { 0.f, 0.f, -1.f }, 0.1f);
				G.HeadPitch = 20.f * W;
				G.HeadYaw = ShowLeft * W;
			}
			G.SpinePitch = -3.f * W;
			break;
		}
		case EManner::Clap:
		{
			// the main hand claps into the other, which meets it a little; the palms touch at the clap (each hand's middle
			// ~1.5 cm behind its palm: 3.2 cm apart), never through each other
			const float C = 3.5f + 3.5f * FMath::Sin(T * 21.f + Ph);
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 1.6f + C, 25.f, 0.f }, { -0.2f, 0.75f, 0.6f }, { -1.f, 0.f, 0.f }, 0.05f);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { 1.6f + 0.6f * C, 25.f, 1.f }, { -0.2f, 0.75f, 0.6f }, { -1.f, 0.f, 0.f }, 0.05f);
			break;
		}
		case EManner::Sway:
			G.SpineRoll = 4.5f * FMath::Sin(T * 3.1f + Ph) * E;
			G.HeadRoll = 4.f * FMath::Sin(T * 3.1f + Ph + 0.6f) * E;
			G.HeadPitch = -4.f * FMath::Max(0.f, FMath::Sin(T * 6.2f + Ph)) * E;
			break;
		case EManner::Doze:
		{
			// the head sinks, jerks up a little now and then, sinks again
			const float W = Envelope(T, Left, 3.f, 0.8f);
			const float Jerk = FMath::Max(0.f, FMath::Sin(T * 0.37f + Ph) - 0.93f) * 14.f;
			G.HeadPitch = (-27.f + 22.f * Jerk + 1.5f * FMath::Sin(T * 1.4f)) * W;
			G.HeadRoll = 6.f * W;
			G.SpinePitch = 6.f * W;
			G.bEyesShut = W > 0.5f && Jerk < 0.3f;
			break;
		}
		case EManner::CoverHead:
			BodyGesturesHand(G, M, E, BodyGesturesHead, { 3.f, 6.f, 24.f }, { -1.f, 0.2f, 0.f }, { 0.f, 0.f, -1.f }, 0.15f);
			G.SpinePitch = 9.f * E;
			G.HeadPitch = -8.f * E;
			break;
		case EManner::PhoneCall:
			// (the phone lies ~3 cm in from the hand's middle, on the palm: at 12 cm out it is at the ear, not in the head)
			BodyGesturesHand(G, M, E, BodyGesturesHead, { 12.f, 2.f, 6.f }, { 0.f, -0.35f, 0.95f }, { -1.f, 0.f, 0.f }, 0.55f);
			G.HeadRoll = MainSide * 4.f * E;            // toward the phone at the ear (as it was drawn)
			break;
		case EManner::PhoneScroll:
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 6.f, 27.f, -8.f + 6.f * Sit }, { -0.25f, 0.6f, 0.75f }, { -0.15f, -0.75f, 0.65f }, 0.5f);
			G.HeadPitch = -22.f * E;
			break;
		case EManner::Smoke:
		{
			// the hand rests low, comes up for a drag every nine seconds or so
			const float Up = Trip(T + Ph, 9.f, 2.2f, 1.3f, 1.1f);
			const FV Rest = Body.bSeated ? FV{ 20.f, 26.f, 16.f } : FV{ 25.f, 12.f, 2.f };
			// (the mouth is ~3 cm over the head bone's joint, ~12 cm ahead of it)
			if (Up > 0.5f)
			{
				BodyGesturesHand(G, M, E, BodyGesturesHead, { 3.f, 13.5f, 3.f }, { -0.6f, 0.1f, 0.8f }, { 0.f, -1.f, 0.f }, 0.5f);
			}
			else
			{
				BodyGesturesHand(G, M, E * (Body.bSeated ? 1.f : 0.85f), BodyGesturesPelvis, Rest, { 0.2f, 0.8f, 0.5f }, { -0.6f, 0.f, 0.8f }, 0.5f);
			}
			break;
		}
		case EManner::Photo:
			// the camera between the hands (its middle ~3 cm up the fingers from theirs): its viewfinder, on its top, at the eye
			// (~9 cm over the head's joint, ~10 ahead), its back a finger off the face
			for (int32 S = 0; S < 2; S++)
			{
				BodyGesturesHand(G, S, E, BodyGesturesHead, { 7.5f, 12.f, 1.5f }, { -0.1f, 0.3f, 0.95f }, { -1.f, 0.f, 0.f }, 0.5f);
			}
			// at a sky show: the head (and the camera on it) up and round to it
			if (Body.bSkyDir)
			{
				G.HeadPitch = 16.f * E;
				G.HeadYaw = ShowLeft * E;
			}
			break;
		case EManner::FeedBirds:
		{
			// a pinch from the lap, a toss ahead
			const float Toss = Trip(T + Ph, 4.5f, 1.6f, 0.25f, 0.45f);
			const FV Lap = Body.bSeated ? FV{ 9.f, 20.f, 16.f } : FV{ 12.f, 18.f, 8.f };
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, BodyGesturesMix(Lap, { 16.f, 50.f, 22.f }, Toss), { 0.1f, 1.f, 0.f }, BodyGesturesMix({ 0.f, 0.f, 1.f }, { 0.f, 0.3f, -1.f }, Toss), 0.6f - 0.5f * Toss);
			G.HeadPitch = -10.f * E;
			break;
		}
		case EManner::Umbrella:
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 13.f, 20.f, -6.f + 4.f * Sit }, { -0.3f, 0.95f, 0.f }, { -0.95f, -0.3f, 0.f }, 0.9f);
			break;
		case EManner::Fish:
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 9.f, 24.f, 12.f }, { -0.5f, 0.6f, -0.2f }, { -0.3f, 0.2f, 0.9f }, 0.9f);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 4.f, 42.f, 20.f + 1.5f * FMath::Sin(T * 0.7f + Ph) }, { -0.6f, 0.5f, -0.2f }, { 0.2f, -0.2f, 0.95f }, 0.9f);
			break;
		case EManner::Paint:
		{
			// strokes on a canvas an arm's length ahead; a step back to look now and then
			const float Look = Trip(T + Ph, 17.f, 12.f, 2.5f, 1.f);
			BodyGesturesHand(G, M, E * (1.f - 0.6f * Look), BodyGesturesChest, { 10.f + 7.f * FMath::Sin(T * 1.7f + Ph), 46.f, 2.f + 6.f * FMath::Sin(T * 1.1f) }, { 0.f, 0.9f, 0.4f },
				{ -0.7f, 0.f, -0.7f }, 0.7f);
			G.HeadRoll = 7.f * Look;
			break;
		}
		case EManner::Binoculars:
			for (int32 S = 0; S < 2; S++)
			{
				// the eyepieces (~6 cm back from the glasses' middle) just off the eyes, not in them
				BodyGesturesHand(G, S, E, BodyGesturesHead, { 6.5f, 17.f, 6.5f }, { -0.2f, 0.2f, 0.95f }, { -1.f, 0.f, 0.f }, 0.6f);
			}
			G.HeadPitch = 6.f * E;
			G.HeadYaw = 18.f * FMath::Sin(T * 0.21f + Ph) * E;
			break;
		case EManner::Newspaper:
			for (int32 S = 0; S < 2; S++)
			{
				// held up open before the face (the sheet stands, ANpcBody::PlaceMannerProp), a little lower when seated
				BodyGesturesHand(G, S, E, BodyGesturesChest, { 21.f, 33.f, 3.f - 5.f * Sit }, { 0.f, 0.3f, 0.95f }, { -1.f, 0.f, 0.f }, 0.7f);
			}
			G.HeadPitch = -9.f * E;
			G.HeadYaw = 9.f * FMath::Sin(T * 0.35f + Ph) * E;
			break;
		case EManner::Knit:
		{
			const float K = FMath::Sin(T * 7.f + Ph);
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 5.f, 24.f + 1.2f * K, -22.f + 1.f * K }, { -0.6f, 0.75f, 0.2f }, { -0.5f, -0.3f, -0.8f }, 0.75f);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { 5.f, 24.f - 1.2f * K, -22.f - 1.f * K }, { -0.6f, 0.75f, 0.2f }, { -0.5f, -0.3f, -0.8f }, 0.75f);
			G.HeadPitch = -22.f * E;
			break;
		}
		case EManner::Guitar:
		{
			// the strumming hand low before the belly, down and up over the strings; the other up and out on the neck, a
			// chord changed now and then; the head a little to the fretboard, the body rocking with the beat
			const float Beat = FMath::Sin(T * 5.2f + Ph);
			const float Chord = FMath::Sin(T * 0.9f + Ph);
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 3.f, 23.f, -30.f + 3.2f * Beat }, { -0.75f, 0.15f, -0.6f }, { -0.1f, -0.95f, -0.2f }, 0.45f);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { 33.f + 2.5f * Chord, 17.f, -13.f }, { -0.55f, 0.35f, 0.75f }, { -0.3f, -0.8f, 0.5f }, 0.85f);
			G.HeadPitch = -8.f * E;
			G.HeadYaw = (M == 1 ? 14.f : -14.f) * E;
			G.HeadRoll = 3.f * Beat * E;
			break;
		}
		case EManner::IceCream:
		case EManner::Drink:
		{
			const bool bCone = Manner == EManner::IceCream;
			// the fingers round a 7 cm cup or a 3.5 cm cone
			const float Grip = bCone ? 0.85f : 0.6f;
			const float Up = Trip(T + Ph, bCone ? 6.f : 11.f, 2.f, bCone ? 1.4f : 1.1f, 0.9f);
			if (Up > 0.5f)
			{
				BodyGesturesHand(G, M, E, BodyGesturesHead, { 3.f, 14.f, bCone ? -2.f : 0.f }, { -0.5f, 0.85f, 0.f }, { -0.85f, -0.5f, 0.f }, Grip);
			}
			else
			{
				BodyGesturesHand(G, M, E, BodyGesturesChest, { 12.f, 24.f, -8.f + 5.f * Sit }, { -0.3f, 0.95f, 0.f }, { -0.95f, -0.3f, 0.f }, Grip);
			}
			G.HeadPitch = (bCone ? -8.f : 6.f) * Up;
			break;
		}
		case EManner::CarryBag:
			// the arm with the bag hangs still and heavy instead of swinging with the walk
			BodyGesturesHand(G, M, 0.85f * E, BodyGesturesPelvis, { 25.f, 2.f, -24.f }, { 0.f, 0.1f, -1.f }, { -1.f, 0.f, 0.f }, 0.85f);
			G.SpineRoll = -MainSide * 2.f * E;          // away from the bag, against its weight
			break;
		case EManner::SkipStone:
		{
			// a flat stone: the arm back and low at the side, the body bent, a whip forward at hip height, a look after it
			const float W = Envelope(T, Left, 0.35f, 0.6f);
			const float Throw = FMath::SmoothStep(0.95f, 1.2f, T);
			BodyGesturesHand(G, M, W, BodyGesturesPelvis, BodyGesturesMix({ 30.f, -24.f, 2.f }, { 18.f, 56.f, 6.f }, Throw), BodyGesturesMix({ 0.4f, -0.5f, -0.4f }, { 0.1f, 1.f, 0.1f }, Throw),
				{ 0.f, 0.f, -1.f }, 0.55f * (1.f - Throw));
			G.SpinePitch = (9.f + 6.f * Throw) * W;
			G.SpineRoll = MainSide * 7.f * (1.f - Throw) * W;  // the throwing shoulder down (as it was drawn)
			G.HeadPitch = 5.f * Throw * W;
			break;
		}
		case EManner::Dominoes:
		{
			// the tile lifted over the table and put down with a slap, the hand left on it a moment
			const float W = Envelope(T, Left, 0.3f, 0.45f);
			const float Down = FMath::SmoothStep(0.75f, 0.92f, T);
			BodyGesturesHand(G, M, W, BodyGesturesChest, BodyGesturesMix({ 12.f, 30.f, 4.f }, { 6.f, 42.f, -19.f }, Down), { 0.f, 1.f, -0.2f }, { 0.f, 0.f, -1.f }, 0.3f * (1.f - Down));
			G.SpinePitch = 5.f * Down * W;
			G.HeadPitch = -15.f * W;
			break;
		}
		case EManner::Piano:
			// both hands on the keys, wandering along them, the fingers going down in turn; the back sways with the phrase
			for (int32 S = 0; S < 2; S++)
			{
				const float Along = 13.f + 8.f * FMath::Sin(T * (S == M ? 1.3f : 0.8f) + Ph + 2.1f * S);
				const float Key = 1.6f * FMath::Abs(FMath::Sin(T * (S == M ? 7.f : 4.5f) + Ph + 1.7f * S));
				BodyGesturesHand(G, S, E, BodyGesturesChest, { Along, 37.f, -23.f + Key }, { 0.f, 1.f, -0.15f }, { 0.f, 0.f, -1.f }, 0.28f);
			}
			G.SpinePitch = (4.f + 2.f * FMath::Sin(T * 0.6f + Ph)) * E;
			G.SpineRoll = 2.f * FMath::Sin(T * 0.45f + Ph) * E;
			G.HeadPitch = -11.f * E;
			break;
		case EManner::Dig:
		{
			// the spade: the main hand on the handle's top, the other low on the shaft; pushed in, levered back, lifted
			const float C = 0.5f - 0.5f * FMath::Cos((T + Ph) * 1.8f);
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 6.f, 20.f + 8.f * C, 24.f - 18.f * C }, { 0.1f, 0.45f, -0.9f }, { -1.f, 0.f, 0.f }, 0.9f);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 3.f, 40.f + 8.f * C, -8.f - 18.f * C }, { 0.1f, 0.45f, -0.9f }, { -1.f, 0.f, 0.f }, 0.9f);
			G.SpinePitch = (10.f + 14.f * C) * E;
			G.HeadPitch = -12.f * E;
			break;
		}
		case EManner::Water:
			// the can held out over the bed, swung slowly along the row
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 14.f + 9.f * FMath::Sin(T * 0.8f + Ph), 44.f, 12.f }, { 0.1f, 1.f, -0.25f }, { -1.f, 0.f, 0.f }, 0.9f);
			G.SpinePitch = 8.f * E;
			G.HeadPitch = -17.f * E;
			break;
		case EManner::Weed:
		{
			// bent over the bed: a hand down among the leaves, a weed pulled up, thrown aside; the other hand on the knee
			const float Pull = Trip(T + Ph, 3.4f, 1.3f, 0.5f, 0.5f);
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 10.f + 14.f * Pull, 46.f - 10.f * Pull, -34.f + 18.f * Pull }, { 0.f, 0.5f, -0.85f }, { 0.f, -1.f, 0.f },
				0.25f + 0.6f * Pull);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 15.f, 10.f, -8.f }, { 0.2f, 0.3f, -0.9f }, { -1.f, 0.f, 0.f }, 0.3f);
			G.SpinePitch = (26.f - 7.f * Pull) * E;
			G.HeadPitch = -5.f * E;
			break;
		}
		case EManner::Mop:
		{
			// the mop: the main hand high on the shaft, the other lower and further out; standing, the head swept side to
			// side over the floor in a slow figure of eight; walking on, the mop carried still
			const float Sw = Body.bWalking ? 0.f : FMath::Sin((T + Ph) * 1.6f);
			const float Lift = Body.bWalking ? 0.f : 0.5f - 0.5f * FMath::Cos((T + Ph) * 3.2f);
			// (both hands go the same way: "out" is mirrored, so the other hand's out goes down as the main hand's goes up;
			// the low hand, nearer the mop's head, goes further)
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 4.f + 6.f * Sw, 22.f, 20.f + 3.f * Lift }, { 0.1f, 0.45f, -0.9f }, { -1.f, 0.f, 0.f }, 0.9f);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 2.f - 16.f * Sw, 40.f, -8.f + 3.f * Lift }, { 0.1f, 0.45f, -0.9f }, { -1.f, 0.f, 0.f }, 0.9f);
			G.SpinePitch = (Body.bWalking ? 4.f : 12.f) * E;
			G.SpineRoll = MainSide * 4.f * Sw * E;      // toward the main hand's side, as the hands go
			G.HeadPitch = -16.f * E;
			break;
		}
		case EManner::Shelve:
		{
			// the books in the crook of the other arm; one taken, lifted to the shelf at the eyes' height, pushed in, the
			// hand back for the next
			const float Up = Trip(T + Ph, 5.5f, 2.f, 1.1f, 0.9f);
			BodyGesturesHand(G, M, E, BodyGesturesChest, BodyGesturesMix({ 6.f, 24.f, -10.f }, { 13.f, 50.f, 17.f }, Up), { 0.f, 1.f, 0.25f * Up }, { -1.f, 0.f, 0.f }, 0.75f - 0.35f * Up);
			BodyGesturesHand(G, O, 0.9f * E, BodyGesturesChest, { 12.f, 20.f, -14.f }, { -0.5f, 0.85f, 0.1f }, { 0.f, 0.f, 1.f }, 0.5f);
			G.HeadPitch = (-7.f + 15.f * Up) * E;
			G.SpinePitch = -2.f * Up * E;
			break;
		}
		case EManner::Wipe:
		{
			// bent over the table: the flat hand round and round on its top, further along with every round; the other hand
			// propped on the table's edge
			const float A = (T + Ph) * 3.1f;
			const float Along = 9.f * FMath::Sin((T + Ph) * 0.45f);
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 12.f + Along + 9.f * FMath::Cos(A), 46.f + 7.f * FMath::Sin(A), -8.f }, { 0.f, 1.f, -0.1f }, { 0.f, 0.f, -1.f }, 0.12f);
			BodyGesturesHand(G, O, 0.8f * E, BodyGesturesPelvis, { 16.f, 30.f, -8.f }, { 0.1f, 1.f, -0.2f }, { 0.f, 0.f, -1.f }, 0.3f);
			G.SpinePitch = (22.f + 2.f * FMath::Sin(A)) * E;
			G.HeadPitch = -6.f * E;
			break;
		}
		case EManner::Sort:
		{
			// both hands before the chest: the one flips through, takes one out; the other holds, then they change over
			const float Flip = FMath::Sin((T + Ph) * 4.2f);
			const float Take = Trip(T + Ph, 4.6f, 1.6f, 0.5f, 0.6f);
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 8.f + 9.f * Take, 31.f + 3.f * Take, -13.f + 1.5f * Flip + 5.f * Take }, { -0.3f, 0.9f, -0.2f }, { -0.4f, 0.f, -0.9f }, 0.45f + 0.15f * Flip);
			BodyGesturesHand(G, O, E, BodyGesturesChest, { 7.f, 30.f, -14.f - 1.5f * Flip }, { -0.3f, 0.9f, -0.2f }, { -0.4f, 0.f, -0.9f }, 0.5f);
			G.HeadPitch = -13.f * E;
			G.SpinePitch = 3.f * E;
			break;
		}
		case EManner::Torch:
		{
			// the torch held out ahead at the chest, the beam swung slowly over the floor and into the corners
			const float Sw = FMath::Sin((T + Ph) * (Body.bWalking ? 0.5f : 0.35f));
			BodyGesturesHand(G, M, E, BodyGesturesChest, { 6.f + 12.f * Sw, 34.f, -10.f }, { 0.f, 1.f, -0.35f }, { 0.f, 0.f, -1.f }, 0.9f);
			G.HeadYaw = 14.f * Sw * MainSide * E;
			G.HeadPitch = -10.f * E;
			break;
		}
		case EManner::KeepTime:
		{
			// a musician of the band (no instrument mesh yet: nothing mimed in the air): the beat kept at ~100 a minute, the
			// back swaying on every other beat, the head nodding on each, the main hand patting the thigh, the other hanging
			// easy; now and then a bar or two rested, the pat stilled (seated: the thigh is ahead, the hand on the knee)
			// (the beat's phase over 4 pi, Seed % 1257 hundredths: the sway below is on every other beat, so a band's beat told
			// mod 2 pi only put the nods in step and left half the players swaying in mirror; PeopleLife tells it mod 4 pi)
			const float KeepPh = (float)(Body.Seed % 1257u) * 0.01f;
			const float Beat = T * 10.47f + KeepPh;             // 100 beats a minute, 2 pi a beat
			const float Rest = Trip(T + Ph, 13.f, 9.f, 2.5f, 0.6f);
			const float Pat = (1.f - Rest) * FMath::Max(0.f, FMath::Sin(Beat));
			if (Body.bSeated)
			{
				// on the top of the thighs, palms down, the fingers to the knees
				BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 13.f, 30.f, 9.f + 4.f * Pat }, { 0.05f, 1.f, -0.25f }, { 0.f, 0.f, -1.f }, 0.3f);
				BodyGesturesHand(G, O, 0.6f * E, BodyGesturesPelvis, { 13.f, 26.f, 9.f }, { 0.05f, 1.f, -0.25f }, { 0.f, 0.f, -1.f }, 0.35f);
			}
			else
			{
				// at the side of the thigh, the palm to it
				BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 15.f, 8.f, -20.f + 4.f * Pat }, { 0.05f, 0.3f, -0.95f }, { -1.f, 0.f, 0.f }, 0.3f);
				BodyGesturesHand(G, O, 0.6f * E, BodyGesturesPelvis, { 19.f, 3.f, -24.f }, { 0.05f, 0.1f, -1.f }, { -1.f, 0.f, 0.f }, 0.35f);
			}
			G.SpineRoll = (3.f - 1.5f * Rest) * FMath::Sin(Beat * 0.5f) * E;
			G.HeadRoll = 2.5f * FMath::Sin(Beat * 0.5f + 0.5f) * E;
			// (the nod's bottom on the pat: the hand is up while Sin(Beat) > 0 and lands at Beat = pi, where -Cos peaks; with
			// Sin the head went down as the hand went up, a nod against the beat)
			G.HeadPitch = -4.f * FMath::Max(0.f, -FMath::Cos(Beat)) * (1.f - Rest) * E;
			break;
		}
		case EManner::Serve:
		{
			// the kvass seller: the mug held under the tap at the counter's height, the other hand on the tap, a look down at
			// the filling; the full mug handed out over the counter; then held at the chest till the next one
			const float Pour = Trip(T + Ph, 11.f, 2.f, 2.6f, 0.7f);
			const float Hand = Trip(T + Ph, 11.f, 6.f, 1.4f, 0.6f);
			const FV Held{ 12.f, 24.f, -8.f };                  // as the drink's rest (chest)
			const FV Under{ 6.f, 34.f, -34.f };                 // a little over the counter's height ahead, by the tap
			const FV Out{ 5.f, 46.f, -12.f };                   // over the counter, at arm's length
			BodyGesturesHand(G, M, E, BodyGesturesChest, BodyGesturesMix(BodyGesturesMix(Held, Under, Pour), Out, Hand), { -0.3f, 0.95f, 0.f },
				{ -0.95f, -0.3f, 0.f }, 0.6f);
			// the tap's handle, over the mug and a little to the other side
			BodyGesturesHand(G, O, E * Pour, BodyGesturesChest, { 2.f, 36.f, -21.f }, { 0.f, 0.9f, -0.45f }, { 0.f, 0.f, -1.f }, 0.55f);
			G.SpinePitch = (2.f + 6.f * Pour + 3.f * Hand) * E;
			G.HeadPitch = (-6.f - 16.f * Pour + 4.f * Hand) * E;
			break;
		}
		case EManner::Throw:
		{
			// an overarm throw, a one-shot (ReactManner, ~0.9 s; the snowball fight launches the ball ~0.5 s in, as the hand comes
			// past the head): the ball held in front of the chest, the hand taken back up behind the shoulder (the palm to the
			// target, the other arm out toward it), whipped forward over the shoulder to the release, the follow-through down
			// across the body. All on the head's anchor (a change of anchor sends the hand back to the clip first); the steps
			// are ~45 cm apart; the hands move at 450 cm/s here (FLyudGesturePose::HandPace, the default 180 cm/s softened the whip),
			// so each step is crossed in ~0.1 s
			G.HandPace = 450.f;
			const float W = Envelope(T, Left, 0.15f, 0.2f);
			const float Wind = FMath::SmoothStep(0.f, 0.28f, T);
			const float Whip = FMath::SmoothStep(0.32f, 0.5f, T);
			const float Follow = FMath::SmoothStep(0.52f, 0.75f, T);
			const FV Hold{ 14.f, 18.f, -24.f }, Back{ 22.f, -14.f, 2.f }, Release{ 16.f, 30.f, 0.f }, Through{ -4.f, 30.f, -40.f };
			const FV At = BodyGesturesMix(BodyGesturesMix(BodyGesturesMix(Hold, Back, Wind), Release, Whip), Through, Follow);
			const FV Fingers = BodyGesturesMix(BodyGesturesMix(BodyGesturesMix({ 0.f, 1.f, 0.f }, { 0.2f, -0.4f, 0.9f }, Wind), { 0.f, 0.8f, 0.6f }, Whip),
				{ -0.4f, 0.5f, -0.77f }, Follow);
			const FV Palm = BodyGesturesMix(BodyGesturesMix(BodyGesturesMix({ 0.f, 0.f, 1.f }, { 0.f, 0.92f, 0.4f }, Wind), { 0.f, 0.6f, -0.8f }, Whip),
				{ 0.f, -0.84f, -0.55f }, Follow);
			// the fingers round the ball until it has gone, open after it
			BodyGesturesHand(G, M, W, BodyGesturesHead, At, Fingers, Palm, 0.55f * (1.f - Whip));
			// the other arm out ahead at the target, pulled in to the chest as the throwing arm comes through
			BodyGesturesHand(G, O, 0.7f * W * Wind, BodyGesturesHead, BodyGesturesMix({ 16.f, 34.f, -10.f }, { 12.f, 16.f, -32.f }, Whip), { 0.f, 1.f, 0.1f }, { 0.f, 0.f, -1.f }, 0.3f);
			G.SpinePitch = (-4.f * Wind * (1.f - Whip) + 12.f * Follow) * W;
			// the throwing shoulder dropped back in the wind-up, over the top in the follow-through (roll toward MainSide: that side down)
			G.SpineRoll = MainSide * (6.f * Wind * (1.f - Whip) - 4.f * Follow) * W;
			G.HeadPitch = -3.f * Follow * W;
			break;
		}
		default:
			break;
		}
	}

	void Apply(FCompactPose& Pose, const FLyudGesturePose& G, FLyudGestureBones& B, float LookYawDeg, float ChestYawDeg)
	{
		const int32 Fix = LyudAnimFixBits();
		if (!(Fix & 8))
		{
			LookYawDeg = ChestYawDeg = 0.f;
		}
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		if (B.For != &Bones || B.Serial != Bones.GetSerialNumber() || B.Serial == 0)
		{
			FindBones(Bones, B);
		}
		// the back first (the arms hang off it), then the head
		// (component space: the mesh faces +Y, its left is +X, up +Z. A turn by a positive angle about +Z takes the face
		// (+Y) toward -X, the right; about +Y it takes the top (+Z) toward +X, the left; about +X the face up. Yaw and roll
		// are toward the left (FLyudGesturePose), so the yaw is turned by minus its angle and the roll by plus, as the
		// look's head turn (FLyudBodyAnimProxy::Procedural). They were the other way: the torch's look went away from its
		// beam, the head turned away from a sky show, the watch and the mop's lean the other way from what was meant)
		const FVector X = FVector::XAxisVector, Y = FVector::YAxisVector, Z = FVector::UpVector;
		for (int32 I = 0; I < 3; I++)
		{
			TurnDeg(Pose, B.Spine[I], X, -G.SpinePitch / 3.f);
			TurnDeg(Pose, B.Spine[I], Y, G.SpineRoll / 3.f);
		}
		// (the neck's whole turn, the look's and this, within 75 deg: a glance on top of a look at the player went 85-110)
		const float GestYaw = (Fix & 16) ? FMath::Clamp(G.HeadYaw, -75.f - LookYawDeg, 75.f - LookYawDeg) : G.HeadYaw;
		for (const TPair<int32, float>& N : { TPair<int32, float>(B.Neck, 0.4f), TPair<int32, float>(B.Head, 0.6f) })
		{
			TurnDeg(Pose, N.Key, Z, -GestYaw * N.Value);
			TurnDeg(Pose, N.Key, X, G.HeadPitch * N.Value);
			TurnDeg(Pose, N.Key, Y, G.HeadRoll * N.Value);
		}
		const int32 Anchors[3] = { B.Pelvis, B.Spine[2], B.Head };
		// the fingers close toward the palm, knuckle by knuckle; the thumb comes across
		auto CloseFingers = [&Pose, &B](int32 S, float Amount)
		{
			FVector Fd, Pn;
			if (Amount > 0.02f && PalmFrame(Pose, B, S, Fd, Pn))
			{
				const FVector Axis = FVector::CrossProduct(Fd, Pn).GetSafeNormal();
				static const float Bend[3] = { 50.f, 60.f, 35.f };
				for (int32 F = 0; F < 12; F++)
				{
					TurnDeg(Pose, B.Finger[S][F], Axis, Bend[F % 3] * Amount);
				}
				for (int32 J = 0; J < 3; J++)
				{
					TurnDeg(Pose, B.Thumb[S][J], Fd, (S == 0 ? -1.f : 1.f) * 14.f * Amount);
				}
			}
		};
		for (int32 S = 0; S < 2; S++)
		{
			const FLyudArmGoal& A = G.Arm[S];
			const int32 AnchorBone = Anchors[FMath::Min<int32>(A.Anchor, 2)];
			const float Fist = FMath::Clamp(G.Fist[S], 0.f, 1.f);
			if (A.Weight < 0.003f || B.Arm[S][0] == INDEX_NONE || B.Arm[S][1] == INDEX_NONE || B.Arm[S][2] == INDEX_NONE || AnchorBone == INDEX_NONE)
			{
				// no goal for this arm: only a hand holding something in the clip's swing closes on it (a leash)
				CloseFingers(S, Fist);
				continue;
			}
			const float W = FMath::Clamp(A.Weight, 0.f, 1.f);
			const FCompactPoseBoneIndex Up(B.Arm[S][0]), Lo(B.Arm[S][1]), Ha(B.Arm[S][2]);
			FTransform U = CS(Pose, Up), L = CS(Pose, Lo), H = CS(Pose, Ha);
			const FVector Shoulder = U.GetLocation();
			const float Len = (float)((L.GetLocation() - Shoulder).Size() + (H.GetLocation() - L.GetLocation()).Size());
			// the goal in the anchor's own facing: a hand to the chin or the ear goes where the turned head has them, not where
			// they would be with the head straight (the face turned into the hand, the phone through the cheek)
			const float AnchorYaw = A.Anchor >= 2 ? LookYawDeg + GestYaw : (A.Anchor == 1 ? ChestYawDeg : 0.f);
			const FQuat Face(Z, FMath::DegreesToRadians(-AnchorYaw));
			const FVector Off = Face.RotateVector(A.Offset), Fing = Face.RotateVector(A.Fingers), PalmWant = Face.RotateVector(A.Palm);
			// the wrist sits a palm short of where the hand is wanted, back along the fingers
			FVector Goal = CS(Pose, FCompactPoseBoneIndex(AnchorBone)).GetLocation() + Off * G.Scale - Fing * (4.f * G.Scale);
			// never at full stretch, never inside the chest
			Goal = Shoulder + (Goal - Shoulder).GetClampedToSize(0.25f * Len, 0.96f * Len);
			FVector Want;
			if (Fix & 4)
			{
				// round the shoulder (the way slerped, the distance lerped), not the straight chord from the thigh through the
				// chest or the hip; then out of the torso (a capsule from the pelvis to spine_03)
				const FVector From = H.GetLocation() - Shoulder, To = Goal - Shoulder;
				const FQuat Arc = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(From, To), W);
				Want = Shoulder + Arc.RotateVector(From.GetSafeNormal()) * FMath::Lerp((float)From.Size(), (float)To.Size(), W);
				Want = BodyGesturesOutOfTorso(Pose, B, Want, G.Scale);
			}
			else
			{
				Want = FMath::Lerp(H.GetLocation(), Goal, W);
			}
			// the elbow out to the side and down, a little back (turned with the chest)
			const FVector Out = S == 0 ? X : -X;
			const FQuat ChestQ(Z, FMath::DegreesToRadians(-ChestYawDeg));
			const FVector Pole = Shoulder + ChestQ.RotateVector(Out * 0.75f - Z * 0.9f - Y * 0.35f) * 50.f;
			AnimationCore::SolveTwoBoneIK(U, L, H, Pole, Want, false, 1.0, 1.0);
			SetCS(Pose, Up, U);
			SetCS(Pose, Lo, L);
			SetCS(Pose, Ha, H);
			// the hand turned: the fingers' way first, then the roll that brings the palm round (as the bike's grip)
			FVector Fd, Pn;
			if (!PalmFrame(Pose, B, S, Fd, Pn))
			{
				continue;
			}
			const FVector WantFd = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Fd, Fing), W).RotateVector(Fd).GetSafeNormal();
			const FQuat Q1 = FQuat::FindBetweenNormals(Fd, WantFd);
			FVector PnTurned = Q1.RotateVector(Pn);
			PnTurned = (PnTurned - WantFd * FVector::DotProduct(PnTurned, WantFd)).GetSafeNormal();
			const FVector WantPn = (PalmWant - WantFd * FVector::DotProduct(PalmWant, WantFd)).GetSafeNormal(UE_SMALL_NUMBER, PnTurned);
			const float Roll = W * FMath::Atan2((float)FVector::DotProduct(FVector::CrossProduct(PnTurned, WantPn), WantFd), (float)FVector::DotProduct(PnTurned, WantPn));
			TurnCS(Pose, Ha, FQuat(WantFd, Roll) * Q1);
			CloseFingers(S, FMath::Max(A.Curl * W, Fist));
		}
	}
}

// --- idle fidgets (docs/town_manners.md "Idle fidgets"): small, rare, by the persona; no clips ---

namespace LyudGesture
{
	bool FidgetForChild(EFidget Fidget)
	{
		return Fidget != EFidget::Watch && Fidget != EFidget::Collar && Fidget != EFidget::Sleeve && Fidget != EFidget::HandsBack;
	}

	EFidget PickFidget(const FFidgetTraits& Traits, bool bSeated, float Roll, EFidget Avoid)
	{
		const float N = FMath::Clamp(Traits.Nerve, 0.f, 1.f), C = FMath::Clamp(Traits.Curiosity, 0.f, 1.f), Td = FMath::Clamp(Traits.Tidy, 0.f, 1.f);
		// each one's share: the nervous shift and touch their face, the curious look round, the tidy put their clothes right
		float W[(int32)EFidget::Num] = {};
		if (bSeated)
		{
			W[(int32)EFidget::LeanBack] = 0.8f + 0.5f * (1.f - N);
			W[(int32)EFidget::LeanForward] = 0.5f + 0.5f * N;
			W[(int32)EFidget::HandsKnees] = 0.4f + 0.4f * N;
			W[(int32)EFidget::SitGlance] = 0.6f + 1.4f * C;
			W[(int32)EFidget::SitStretch] = Traits.bChild ? 0.5f : 0.3f;
		}
		else
		{
			W[(int32)EFidget::WeightShift] = 1.f + 0.5f * N;
			W[(int32)EFidget::Glance] = 0.6f + 1.4f * C;
			W[(int32)EFidget::TouchFace] = 0.2f + 0.6f * N;
			W[(int32)EFidget::ScratchNeck] = 0.15f + 0.5f * N;
			W[(int32)EFidget::Sleeve] = 0.1f + 0.8f * Td;
			W[(int32)EFidget::Collar] = 0.1f + 0.6f * Td;
			W[(int32)EFidget::HandsBack] = 0.2f + 0.5f * (1.f - N);
			W[(int32)EFidget::HandsFront] = 0.3f + 0.3f * Td;
			W[(int32)EFidget::Watch] = 0.1f + 0.8f * N;
		}
		float Sum = 0.f;
		for (int32 I = 1; I < (int32)EFidget::Num; I++)
		{
			if (Traits.bChild && !FidgetForChild((EFidget)I))
			{
				W[I] = 0.f;
			}
			// (the one done last: seldom again straight away)
			W[I] *= (EFidget)I == Avoid ? 0.15f : 1.f;
			Sum += W[I];
		}
		float Pick = FMath::Clamp(Roll, 0.f, 0.9999f) * Sum;
		EFidget Last = EFidget::None;
		for (int32 I = 1; I < (int32)EFidget::Num; I++)
		{
			if (W[I] <= 0.f)
			{
				continue;
			}
			Last = (EFidget)I;
			if (Pick < W[I])
			{
				return Last;
			}
			Pick -= W[I];
		}
		return Last;
	}

	float FidgetGap(const FFidgetTraits& Traits, float Roll)
	{
		// 8..25 s, the nervous at the short end, the calm at the long
		const float N = FMath::Clamp(Traits.Nerve, 0.f, 1.f);
		return FMath::Clamp(FMath::Lerp(8.f, 25.f, FMath::Clamp(Roll, 0.f, 1.f)) * (1.25f - 0.5f * N), 8.f, 25.f);
	}

	float FidgetLength(EFidget Fidget, float Roll)
	{
		const float R = FMath::Clamp(Roll, 0.f, 1.f);
		switch (Fidget)
		{
		case EFidget::Glance:
		case EFidget::SitGlance: return FMath::Lerp(1.2f, 2.2f, R);
		case EFidget::TouchFace:
		case EFidget::ScratchNeck: return FMath::Lerp(1.4f, 2.4f, R);
		case EFidget::Watch: return FMath::Lerp(1.8f, 2.6f, R);
		default: return FMath::Lerp(1.8f, 3.f, R);
		}
	}

	void EvalFidget(EFidget Fidget, float T, float Length, const FBody& Body, FLyudGesturePose& G)
	{
		G = FLyudGesturePose();
		G.Scale = Body.Scale;
		const int32 M = Body.bLeftHanded ? 0 : 1, O = 1 - M;
		const float MainSide = Body.bLeftHanded ? 1.f : -1.f;
		// a side of its own for each fidget of each person (the seed changes from one to the next): + the left
		const float Way = (Body.Seed & 1u) ? 1.f : -1.f;
		const float Ph = (float)(Body.Seed % 628u) * 0.01f;
		const float Left = Length - T;
		const float Ramp = FMath::Clamp(Length * 0.3f, 0.3f, 0.6f);
		const float E = Left <= 0.f ? 0.f : Envelope(T, Left, Ramp, Ramp);
		// the hands went at 0.8 at most ("a fidget is half done"): on the straight way from the thigh that left them in the
		// chest or the hip for the whole fidget. Now all the way, round the shoulder (Apply)
		const float H = (LyudAnimFixBits() & 4) ? E : 0.8f * E;
		switch (Fidget)
		{
		case EFidget::WeightShift:
			G.SpineRoll = Way * 3.f * E;
			G.HeadRoll = -Way * 1.5f * E;           // the head kept level over it
			break;
		case EFidget::Glance:
		case EFidget::SitGlance:
		{
			// a quick turn, a look, back; the amount from the seed (20..34 deg), a little up or down
			const float Amount = 20.f + (float)((Body.Seed >> 3) % 15u);
			const float Q = Envelope(T, Left, 0.3f, 0.4f);
			G.HeadYaw = Way * Amount * Q;
			G.HeadPitch = (FMath::Sin(Ph) * 4.f) * Q;
			if (Fidget == EFidget::SitGlance)
			{
				G.SpinePitch = -1.5f * Q;
			}
			break;
		}
		case EFidget::TouchFace:
			// the fingers' backs along the chin, a thoughtful moment
			BodyGesturesHand(G, M, H, BodyGesturesHead, { 3.f, 12.f, -7.f }, { -0.5f, 0.2f, 0.85f }, { -0.3f, -0.9f, 0.f }, 0.55f);
			G.HeadPitch = -3.f * E;
			G.HeadRoll = MainSide * 2.f * E;
			break;
		case EFidget::ScratchNeck:
		{
			const float Rub = FMath::Sin(T * 17.f) * 1.f;
			BodyGesturesHand(G, M, H, BodyGesturesHead, { 5.f, -6.f + Rub, -8.f }, { -0.7f, -0.2f, 0.3f }, { -0.4f, 0.9f, 0.f }, 0.45f);
			G.HeadPitch = -6.f * E;
			G.HeadRoll = -MainSide * 3.f * E;
			break;
		}
		case EFidget::Sleeve:
		{
			// the other arm held out a little, the main hand tugging its cuff straight
			const float Tug = FMath::Max(0.f, FMath::Sin(T * 9.f)) * 1.2f;
			BodyGesturesHand(G, O, H, BodyGesturesChest, { 6.f, 24.f, -22.f }, { -0.5f, 0.85f, 0.f }, { 0.f, 0.f, -1.f }, 0.2f);
			BodyGesturesHand(G, M, H, BodyGesturesChest, { -8.f + Tug, 23.f, -20.f }, { -1.f, 0.2f, 0.f }, { 0.f, -0.3f, -0.9f }, 0.65f);
			G.HeadPitch = -14.f * E;
			break;
		}
		case EFidget::Collar:
			// both hands at the collar, a small pull down
			for (int32 S = 0; S < 2; S++)
			{
				BodyGesturesHand(G, S, H, BodyGesturesChest, { 7.f, 11.f, 9.f - 1.5f * FMath::Max(0.f, FMath::Sin(T * 6.f)) }, { -0.3f, 0.2f, 0.9f }, { 0.f, -1.f, 0.f }, 0.55f);
			}
			G.HeadPitch = 4.f * E;
			break;
		case EFidget::HandsBack:
			BodyGesturesHand(G, M, E, BodyGesturesPelvis, { 2.f, -15.f, -1.f }, { -0.8f, -0.1f, -0.6f }, { 0.f, -1.f, 0.f }, 0.5f);
			BodyGesturesHand(G, O, E, BodyGesturesPelvis, { 5.f, -14.f, 1.f }, { -0.8f, -0.1f, -0.6f }, { 0.f, -1.f, 0.f }, 0.3f);
			G.SpinePitch = 1.f * E;
			break;
		case EFidget::HandsFront:
			// one hand loosely in the other in front of the hips
			BodyGesturesHand(G, M, H, BodyGesturesPelvis, { 3.f, 15.f, -6.f }, { -0.8f, 0.2f, -0.5f }, { 0.f, 1.f, 0.f }, 0.45f);
			BodyGesturesHand(G, O, H, BodyGesturesPelvis, { 5.f, 14.f, -8.f }, { -0.8f, 0.2f, -0.5f }, { 0.f, 1.f, 0.f }, 0.35f);
			break;
		case EFidget::Watch:
			// as the CheckWatch manner, shorter: the watch is on the other wrist
			BodyGesturesHand(G, O, E, BodyGesturesChest, { -3.f, 23.f, -9.f }, { -1.f, 0.15f, 0.f }, { 0.f, 0.2f, -1.f }, 0.5f);
			G.HeadPitch = -22.f * E;
			G.HeadYaw = MainSide * 7.f * E;
			break;
		case EFidget::LeanBack:
			G.SpinePitch = -5.f * E;
			G.HeadPitch = 3.f * E;
			break;
		case EFidget::LeanForward:
			G.SpinePitch = 6.f * E;
			G.HeadPitch = -3.f * E;
			break;
		case EFidget::HandsKnees:
			for (int32 S = 0; S < 2; S++)
			{
				BodyGesturesHand(G, S, H, BodyGesturesPelvis, { 12.f, 38.f, 12.f }, { 0.f, 0.6f, -0.8f }, { 0.f, 0.f, -1.f }, 0.3f);
			}
			G.SpinePitch = 5.f * E;
			break;
		case EFidget::SitStretch:
			G.SpinePitch = -7.f * E;
			G.HeadPitch = 9.f * E;
			G.HeadRoll = Way * 3.f * E;
			break;
		default:
			break;
		}
	}
}

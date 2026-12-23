#include "People/LyudBodyAnim.h"
#include <atomic>
#include "People/LyudBodyBones.h"
#include "BodyGestures.h"
#include "LyudMotion.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/SkeletalMeshActor.h"
#include "AnimationRuntime.h"
#include "TwoBoneIK.h"
#include "GameFramework/Pawn.h"
#include "BonePose.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"
#include "Kismet/GameplayStatics.h"
#include "LyudText.h"
#include "World/LyudPrefetch.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tasks/Task.h"
#include "UObject/UObjectGlobals.h"
#include <atomic>

namespace
{
	void Advance(FLyudBodyClip& C, float Dt)
	{
		if (!C.Seq)
		{
			return;
		}
		const float Len = C.Seq->GetPlayLength();
		C.Time += Dt * C.Rate;
		if (Len <= 0.f)
		{
			C.Time = 0.f;
		}
		else if (C.bLoop)
		{
			C.Time = FMath::Fmod(C.Time, Len);
			if (C.Time < 0.f)
			{
				C.Time += Len;
			}
		}
		else
		{
			C.Time = FMath::Clamp(C.Time, 0.f, Len);
		}
	}

	void Sample(const FLyudBodyClip& C, FPoseContext& Out)
	{
		FAnimationPoseData Data(Out);
		C.Seq->GetAnimationPose(Data, FAnimExtractContext((double)C.Time, false, {}, C.bLoop));
	}

	/** The lip-sync curves of every voice line of a language (tools/lipsync.py), loaded once. */
	struct FLipSync
	{
		TArray<uint8> Jaw, Funnel, Smile;
	};

	FString LipSyncPath(const FString& Lang)
	{
		return FPaths::ProjectContentDir() / FString::Printf(TEXT("Dialogue/lipsync_%s.json"), *Lang);
	}

	/** Reads and parses one language's table into Out (left empty when the file is missing or bad). Plain data only, so
	 *  it may run on a worker (ULyudBodyAnimInstance::PrefetchLipSync). */
	void ParseLipSync(const FString& Path, TMap<FString, FLipSync>& Out)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			return;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return;
		}
		const TSharedPtr<FJsonObject>* Lines;
		if (!Root->TryGetObjectField(TEXT("lines"), Lines))
		{
			return;
		}
		auto Decode = [](const FString& S, TArray<uint8>& To)
		{
			To.SetNumUninitialized(S.Len());
			for (int32 I = 0; I < S.Len(); I++)
			{
				To[I] = (uint8)FMath::Clamp(S[I] - TEXT('0'), 0, 9);
			}
		};
		for (const auto& Pair : (*Lines)->Values)
		{
			const TSharedPtr<FJsonObject> L = Pair.Value->AsObject();
			if (L.IsValid())
			{
				FLipSync& S = Out.FindOrAdd(FString(Pair.Key));
				Decode(L->GetStringField(TEXT("jaw")), S.Jaw);
				Decode(L->GetStringField(TEXT("funnel")), S.Funnel);
				Decode(L->GetStringField(TEXT("smile")), S.Smile);
			}
		}
	}

	/** A table being parsed on a worker: the task holds the job (never the other way round), the game thread the task. */
	struct FLipSyncJob
	{
		TMap<FString, FLipSync> Table;
		double Ms = 0.0;
		/** Set last by the worker, with release order: the game thread reads Table only after an acquire load of it (as
		 *  FPeopleSimLoad::bDone; FTask::IsCompleted alone promises no ordering of the worker's writes). */
		std::atomic<bool> bDone{ false };
	};
	struct FLipSyncPending
	{
		UE::Tasks::FTask Task;
		TSharedPtr<FLipSyncJob, ESPMode::ThreadSafe> Job;
	};

	/** Game thread only, both: the finished tables by language, the ones still on a worker. */
	TMap<FString, TMap<FString, FLipSync>>& LipSyncCache()
	{
		static TMap<FString, TMap<FString, FLipSync>> Cache;
		return Cache;
	}
	TMap<FString, FLipSyncPending>& LipSyncPending()
	{
		static TMap<FString, FLipSyncPending> Pending;
		return Pending;
	}

	const TMap<FString, FLipSync>& LipSyncFor(const FString& Lang)
	{
		TMap<FString, TMap<FString, FLipSync>>& Cache = LipSyncCache();
		if (const TMap<FString, FLipSync>* Found = Cache.Find(Lang))
		{
			return *Found;
		}
		// prefetched at world start (docs/startup.md finding 5): take it, waiting if the worker is not done yet
		if (FLipSyncPending* Pending = LipSyncPending().Find(Lang))
		{
			if (!(Pending->Job.IsValid() && Pending->Job->bDone.load(std::memory_order_acquire)))
			{
				const double T0 = FPlatformTime::Seconds();
				Pending->Task.Wait();
				UE_LOG(LogTemp, Display, TEXT("LipSync: waited %.1f ms for the %s table"), (FPlatformTime::Seconds() - T0) * 1000.0, *Lang);
			}
			TSharedPtr<FLipSyncJob, ESPMode::ThreadSafe> Job = MoveTemp(Pending->Job);
			LipSyncPending().Remove(Lang);
			TMap<FString, FLipSync>& Out = Cache.Add(Lang);
			if (!Job.IsValid() || !Job->bDone.load(std::memory_order_acquire))
			{
				ParseLipSync(LipSyncPath(Lang), Out);    // not expected after Wait: parsed here rather than read half-written
				return Out;
			}
			UE_LOG(LogTemp, Display, TEXT("LipSync: %s table parsed on a worker in %.0f ms, %d lines"), *Lang, Job->Ms,
				Job->Table.Num());
			Out = MoveTemp(Job->Table);
			return Out;
		}
		TMap<FString, FLipSync>& Out = Cache.Add(Lang);
		ParseLipSync(LipSyncPath(Lang), Out);
		return Out;
	}

	float CurveAt(const TArray<uint8>& C, float Frame)
	{
		if (C.Num() == 0)
		{
			return 0.f;
		}
		const int32 I = FMath::Clamp((int32)Frame, 0, C.Num() - 1);
		const int32 J = FMath::Min(I + 1, C.Num() - 1);
		const float T = FMath::Clamp(Frame - (float)I, 0.f, 1.f);
		return FMath::Lerp((float)C[I], (float)C[J], T) / 9.f;
	}

	const FName BlinkL(TEXT("eyeBlinkLeft")), BlinkR(TEXT("eyeBlinkRight")), JawOpen(TEXT("jawOpen")),
		MouthFunnel(TEXT("mouthFunnel")), MouthSmile(TEXT("mouthSmile")), BrowUp(TEXT("browUp"));
	const FName NamePcGamepad(TEXT("PC_Gamepad")), NamePcType(TEXT("PC_Type")), NamePcGame(TEXT("PC_Game")), NamePcScroll(TEXT("PC_Scroll"));
	// the eyeball material's gaze, set for every person in view whose eyes move (made once, not each time from text)
	const FName NameGaze(TEXT("Gaze"));

	// FLyudBodyAnimProxy::BoneIdx's order: the legs and the arms (left, right; upper, lower, end), then the trunk and head
	enum EBodyBone
	{
		BB_Pelvis, BB_ThighL, BB_CalfL, BB_FootL, BB_ThighR, BB_CalfR, BB_FootR,
		BB_UpperarmL, BB_LowerarmL, BB_HandL, BB_UpperarmR, BB_LowerarmR, BB_HandR,
		BB_Spine1, BB_Spine2, BB_Spine3, BB_Head, BB_ClavicleL, BB_ClavicleR, BB_Neck, BB_MiddleTipL, BB_MiddleTipR, BB_Num
	};
	static_assert(BB_Num == FLyudBodyAnimProxy::NumBones, "FLyudBodyAnimProxy::NumBones");

	const FName& BodyBoneName(int32 I)
	{
		static const FName Names[BB_Num] = { TEXT("pelvis"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"),
			TEXT("calf_r"), TEXT("foot_r"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"),
			TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("head"),
			TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("neck_01"), TEXT("middle_03_l"), TEXT("middle_03_r") };
		return Names[I];
	}

	/** A gesture's goal followed (UpdateGesture): a stiff critically damped spring whose speed is held under MaxSpeed (per
	 *  s). The gesture's own quick motion (a clap, a wave, a nod) comes through nearly whole; a jump of the goal is crossed
	 *  at a hand's pace, starting and stopping softly. lyud.Anim.Smooth 0: the speed limit alone. */
	FVector BodyAnimFollow(const FVector& Cur, const FVector& Want, FVector& Vel, float SmoothTime, float MaxSpeed, float Dt)
	{
		const float MaxStep = MaxSpeed * Dt;
		if (!LyudMotion::Smooth())
		{
			Vel = FVector::ZeroVector;
			return Cur + (Want - Cur).GetClampedToMaxSize(MaxStep);
		}
		const FVector Next = LyudMotion::Damp(Cur, Want, Vel, SmoothTime, Dt);
		Vel = Vel.GetClampedToMaxSize(MaxSpeed);
		return Cur + (Next - Cur).GetClampedToMaxSize(MaxStep);
	}

	float BodyAnimFollow(float Cur, float Want, float& Vel, float SmoothTime, float MaxSpeed, float Dt)
	{
		const float MaxStep = MaxSpeed * Dt;
		if (!LyudMotion::Smooth())
		{
			Vel = 0.f;
			return Cur + FMath::Clamp(Want - Cur, -MaxStep, MaxStep);
		}
		const float Next = LyudMotion::Damp(Cur, Want, Vel, SmoothTime, Dt);
		Vel = FMath::Clamp(Vel, -MaxSpeed, MaxSpeed);
		return Cur + FMath::Clamp(Next - Cur, -MaxStep, MaxStep);
	}

	/** A direction (a hand's fingers, its palm) turned toward Want: most of the way each frame (1/20 s), at most MaxRadPerS. */
	FVector BodyAnimTurnDir(const FVector& Cur, const FVector& Want, float MaxRadPerS, float Dt)
	{
		const FVector B = Want.GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		const FVector A = Cur.GetSafeNormal(UE_SMALL_NUMBER, B);
		const float Angle = FMath::Acos(FMath::Clamp((float)FVector::DotProduct(A, B), -1.f, 1.f));
		if (Angle < 1e-3f)
		{
			return B;
		}
		const float Frac = FMath::Min3(1.f, Dt * 20.f, MaxRadPerS * Dt / Angle);
		return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(A, B), Frac).RotateVector(A).GetSafeNormal(UE_SMALL_NUMBER, B);
	}
}

static TAutoConsoleVariable<int32> CVarFaceLog(TEXT("lyud.Face.Log"), 0, TEXT("1: log each body's face values once a second."));
static TAutoConsoleVariable<int32> CVarEyeFix(TEXT("lyud.Face.EyeFix"), 0, TEXT("1: every eyeball looks at lyud.Face.EyeYaw/EyePitch (tests)."));
static TAutoConsoleVariable<float> CVarEyeYaw(TEXT("lyud.Face.EyeYaw"), 0.f, TEXT("Degrees toward the person's left (lyud.Face.EyeFix)."));
static TAutoConsoleVariable<float> CVarEyePitch(TEXT("lyud.Face.EyePitch"), 0.f, TEXT("Degrees up (lyud.Face.EyeFix)."));
// graphics levels (Config/DefaultScalability.ini, View distance): every face with real eyes is four movable primitives on
// the head bone (two balls, two dark sockets), moved with the head each time the pose is: past this distance the balls
// go (an eye is about a pixel there at Low's resolution) and the sockets, which cover the cut openings, stay
static TAutoConsoleVariable<float> CVarEyeDistance(TEXT("lyud.People.EyeDistance"), 0.f,
	TEXT("Past this many metres from the camera a face's eyeballs are hidden and only the dark sockets behind the eye openings ")
	TEXT("are drawn (half the face's eye primitives; no gaze writes). 0: always drawn (graphics levels: View distance; Low 12, Medium 20)."),
	ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarLyudFidgets(TEXT("lyud.Anim.Fidgets"), 1,
	TEXT("1: people idle with no manner fidget now and then (BodyGestures' EvalFidget, docs/town_manners.md); 0: never."));
// people-1222: the body layers' fixes, as bits, so each can be told from the old way in one run (A/B); and the layers
// themselves, as bits, to see a body with one of them off
static TAutoConsoleVariable<int32> CVarLyudAnimFix(TEXT("lyud.Anim.Fix"), 0xDF,
	TEXT("Bits (1-16, 64 and 128 on by default; 0: as before people-1222): 1 knees bend forward under the foot IK, 2 only an over-the-shoulder ")
	TEXT("look twists the back (20 deg on the feet), 4 gesture/fidget hands go round the shoulder and out of the torso at full ")
	TEXT("weight, 8 hand goals and the elbow turn with the head and chest, 16 the neck's total turn within 75 deg, ")
	TEXT("32 the palm's side by the hand, not the thumb's tip, 64 feet and toes turned from the clips' rest (SK_Guy_a) to the ")
	TEXT("mesh's own (meshes rigged with other foot/ball axes: toes hanging, soles off the ground), 128 a standing pelvis at ")
	TEXT("the body's own leg length (the clips' is SK_Guy_a's: shorter legs stood in the air)."));
static TAutoConsoleVariable<int32> CVarLyudAnimLayers(TEXT("lyud.Anim.Layers"), 0xFF,
	TEXT("Bits (A/B, all on by default): 1 foot IK, 2 desk hands, 4 breathing and lean, 8 the head's look, 16 the back's twist, ")
	TEXT("32 gestures and fidgets."));
int32 LyudAnimFixBits() { return CVarLyudAnimFix.GetValueOnAnyThread(); }
// the clips' rest: SK_Guy_a's foot and ball in component space (retarget_clips.py fits the clips on Guy_a's rig), read
// once on the game thread (NativeInitializeAnimation) for the workers' Procedural
static FQuat GFeetClipRest[4] = { FQuat::Identity, FQuat::Identity, FQuat::Identity, FQuat::Identity };
static std::atomic<bool> GFeetClipRestReady{ false };
static std::atomic<float> GClipPelvisZ{ 0.f };   // SK_Guy_a's rest pelvis height in component space (0: not read yet)
static const FName& FeetBoneName(int32 I)
{
	static const FName Names[4] = { TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r") };
	return Names[I];
}
static float RefCSPelvisZ(const FReferenceSkeleton& Ref, const TCHAR* Name = TEXT("pelvis"))
{
	int32 I = Ref.FindBoneIndex(Name);
	if (I == INDEX_NONE)
	{
		return 0.f;
	}
	FTransform T = FTransform::Identity;
	for (; I != INDEX_NONE; I = Ref.GetParentIndex(I))
	{
		T = T * Ref.GetRefBonePose()[I];
	}
	return (float)T.GetLocation().Z;
}
static bool RefCSRotations(const FReferenceSkeleton& Ref, FQuat Out[4])
{
	const TArray<FTransform>& Pose = Ref.GetRefBonePose();
	for (int32 K = 0; K < 4; K++)
	{
		int32 I = Ref.FindBoneIndex(FeetBoneName(K));
		if (I == INDEX_NONE)
		{
			return false;
		}
		FQuat Q = FQuat::Identity;
		for (; I != INDEX_NONE; I = Ref.GetParentIndex(I))
		{
			Q = Pose[I].GetRotation() * Q;
		}
		Out[K] = Q;
	}
	return true;
}
// SK_Guy_a is read once, in the background (LoadPackageAsync, as ULyudPrefetch does): PeopleLife asks for it at world
// start next to the lip-sync table, and every body's NativeInitializeAnimation asks again (a body with no PeopleLife).
// Only the five numbers above are kept; the mesh is not held. Until they arrive a body plays as before Fix 64/128 (the
// clips' own feet, Guy_a's pelvis height); its proxy works the feet out again once they are there. PeopleLife makes no
// body before FeetClipRestSettled (with its model and clips), so the town's never show those frames.
namespace FeetClipRestLocal
{
	const TCHAR* const GuyPackage = TEXT("/Game/Characters/Humans/Guy_a/SK_Guy_a");
	const TCHAR* const GuyObject = TEXT("/Game/Characters/Humans/Guy_a/SK_Guy_a.SK_Guy_a");
	enum class EState : uint8 { None, Loading, Done, Failed };
	EState State = EState::None;   // game thread only

	void ReadFrom(const USkeletalMesh* Guy)
	{
		GClipPelvisZ.store(RefCSPelvisZ(Guy->GetRefSkeleton()), std::memory_order_relaxed);
		if (RefCSRotations(Guy->GetRefSkeleton(), GFeetClipRest))
		{
			GFeetClipRestReady.store(true);   // after the rotations: the workers read them only once this says so
		}
		State = EState::Done;
	}
}
static void LoadFeetClipRest()
{
	namespace FL = FeetClipRestLocal;   // no using-directive: unity files bring other State/EState in through file-scope usings
	if (FL::State == FL::EState::Done || FL::State == FL::EState::Loading || !IsInGameThread())
	{
		return;
	}
	if (FL::State == FL::EState::Failed)
	{
		// the background load came back without it: one synchronous try (a missing asset costs nothing), then never again
		FL::State = FL::EState::Done;
		UE_LOG(LogTemp, Warning, TEXT("LyudBody: the background load of SK_Guy_a failed, loading it synchronously (feet rest)"));
		if (const USkeletalMesh* Guy = LoadObject<USkeletalMesh>(nullptr, FL::GuyObject, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			FL::ReadFrom(Guy);
		}
		return;
	}
	// already in memory (Guy_a is also a townsperson's look): read on the spot
	if (const USkeletalMesh* Guy = FindObject<USkeletalMesh>(nullptr, FL::GuyObject))
	{
		FL::ReadFrom(Guy);
		return;
	}
	FL::State = FL::EState::Loading;
	LoadPackageAsync(FL::GuyPackage, FLoadPackageAsyncDelegate::CreateLambda(
		[](const FName&, UPackage* Loaded, EAsyncLoadingResult::Type Result)
		{
			// game thread; nothing has collected the package since it arrived
			const USkeletalMesh* Guy = Loaded && Result == EAsyncLoadingResult::Succeeded
				? FindObject<USkeletalMesh>(nullptr, FL::GuyObject) : nullptr;
			if (Guy)
			{
				FL::ReadFrom(Guy);
			}
			else
			{
				FL::State = FL::EState::Failed;
			}
		}));
}

void ULyudBodyAnimInstance::PrefetchFeetClipRest()
{
	check(IsInGameThread());
	LoadFeetClipRest();
}

bool ULyudBodyAnimInstance::FeetClipRestSettled()
{
	LoadFeetClipRest();
	// a failed load is retried synchronously by the first body (it would only wait forever otherwise)
	return FeetClipRestLocal::State != FeetClipRestLocal::EState::Loading;
}
static int32 LyudAnimLayerBits() { return CVarLyudAnimLayers.GetValueOnAnyThread(); }
static TAutoConsoleVariable<int32> CVarEyesShut(TEXT("lyud.Face.Shut"), 0, TEXT("1: every face keeps its eyes shut (tests)."));

const TArray<FName>& FaceCurveNames()
{
	static const TArray<FName> Names = { BlinkL, BlinkR, JawOpen, MouthFunnel, MouthSmile, BrowUp };
	return Names;
}

// --- the game thread's bones ------------------------------------------------------------------------------

FName FLyudBodyBones::Name(EBone B)
{
	static const FName Names[Num] = { TEXT("head"), TEXT("foot_l"), TEXT("foot_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("middle_01_l"),
		TEXT("middle_01_r"), TEXT("thumb_01_l"), TEXT("thumb_01_r"), TEXT("pinky_01_l"), TEXT("pinky_01_r") };
	return Names[B];
}

void FLyudBodyBones::Refresh(const USkeletalMeshComponent* Mesh)
{
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (bFound && For.Get() == Asset)
	{
		return;
	}
	bFound = Asset != nullptr;
	For = Asset;
	SocketMask = 0;
	for (int32 B = 0; B < Num; B++)
	{
		Index[B] = Asset ? Mesh->GetBoneIndex(Name((EBone)B)) : INDEX_NONE;
		if (Asset && Asset->FindSocket(Name((EBone)B)))
		{
			SocketMask |= 1u << B;
		}
	}
}

FVector FLyudBodyBones::Bone(const USkeletalMeshComponent* Mesh, EBone B)
{
	Refresh(Mesh);
	return Index[B] == INDEX_NONE ? FVector::ZeroVector : Mesh->GetBoneTransform(Index[B]).GetLocation();
}

FVector FLyudBodyBones::Socket(const USkeletalMeshComponent* Mesh, EBone B)
{
	Refresh(Mesh);
	if (!Mesh)
	{
		return FVector::ZeroVector;
	}
	if (SocketMask & (1u << B))
	{
		return Mesh->GetSocketLocation(Name(B));
	}
	return Index[B] == INDEX_NONE ? Mesh->GetComponentLocation() : Mesh->GetBoneTransform(Index[B]).GetLocation();
}

// --- the worker side ------------------------------------------------------------------------------------

void FLyudBodyAnimProxy::Update(float DeltaSeconds)
{
	Advance(Cur, DeltaSeconds);
	if (Alpha < 1.f)
	{
		Advance(Prev, DeltaSeconds);
		// (a blend whose starting pose is still to be taken, at the next evaluation, hasn't begun: with a long frame or
		// updates without evaluations between, it began part of the way in, a step of the pose)
		if (!bTakeOffset)
		{
			Alpha = BlendTime > 0.f ? FMath::Min(1.f, Alpha + DeltaSeconds / BlendTime) : 1.f;
		}
		else
		{
			// ...but a body updated and not drawn (off screen, AlwaysTickPose: the sailing crews) has nothing on screen to
			// blend from: once a whole blend's time has gone by unevaluated, the new clip is simply on. (The update before the
			// first evaluation never counts: a body in view hitching through one long frame still blends.)
			if (TakeWait > FMath::Max(BlendTime, 0.25f))
			{
				bTakeOffset = bOffset = false;
				Alpha = 1.f;
			}
			TakeWait += DeltaSeconds;
		}
	}
}

bool FLyudBodyAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Cur.Seq)
	{
		Output.ResetToRefPose();
		return true;
	}
	Sample(Cur, Output);
	if (bTakeOffset || bOffset || !Prev.Seq)
	{
		// the new clip from its first frame, plus what is left of the difference to the pose it started from
		const FBoneContainer& BC = Output.Pose.GetBoneContainer();
		const int32 N = Output.Pose.GetNumBones();
		const bool bSame = PoseFor == &BC && PoseSerial == BC.GetSerialNumber() && LastClip.Num() == N;
		if (bTakeOffset)
		{
			bTakeOffset = false;
			bOffset = bSame && Alpha < 1.f;
			if (bOffset)
			{
				Offset.SetNumUninitialized(N, EAllowShrinking::No);
				for (int32 I = 0; I < N; I++)
				{
					const FTransform& Now = Output.Pose[FCompactPoseBoneIndex(I)];
					FQuat Q = LastClip[I].GetRotation() * Now.GetRotation().Inverse();
					if (Q.W < 0.0)
					{
						Q = Q * -1.0;                             // the short way round
					}
					Offset[I].SetComponents(Q, LastClip[I].GetTranslation() - Now.GetTranslation(), LastClip[I].GetScale3D() - Now.GetScale3D());
				}
			}
		}
		bOffset &= bSame && Alpha < 1.f;
		if (bOffset)
		{
			// smootherstep: the pose leaves where it was without a jolt and arrives without one
			const float A = Alpha;
			const float W = 1.f - A * A * A * (A * (A * 6.f - 15.f) + 10.f);
			for (int32 I = 0; I < N; I++)
			{
				FTransform& T = Output.Pose[FCompactPoseBoneIndex(I)];
				T.SetRotation((FQuat::Slerp(FQuat::Identity, Offset[I].GetRotation(), W) * T.GetRotation()).GetNormalized());
				T.SetTranslation(T.GetTranslation() + Offset[I].GetTranslation() * W);
				T.SetScale3D(T.GetScale3D() + Offset[I].GetScale3D() * W);
			}
		}
		LastClip.SetNumUninitialized(N, EAllowShrinking::No);
		for (int32 I = 0; I < N; I++)
		{
			LastClip[I] = Output.Pose[FCompactPoseBoneIndex(I)];
		}
		PoseFor = &BC;
		PoseSerial = BC.GetSerialNumber();
	}
	else
	{
		// lyud.Anim.Smooth 0's cross-fade: LastClip is not kept here, so it is no pose to start a later blend from
		PoseFor = nullptr;
		if (Alpha < 1.f && Prev.Seq)
		{
			FPoseContext From(Output);
			Sample(Prev, From);
			const float W = FMath::SmoothStep(0.f, 1.f, Alpha);
			FAnimationPoseData OutData(Output);
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(OutData, FAnimationPoseData(From), W);
		}
	}
	// the face's morph targets as curves (SK_Human_Skeleton marks them morph target curves, import_character.py)
	if (bFaceCurves)
	{
		for (int32 I = 0; I < (int32)UE_ARRAY_COUNT(FaceCurves); I++)
		{
			Output.Curve.Set(FaceCurveNames()[I], FaceCurves[I]);
		}
	}
	Procedural(Output);
	// a manner's gesture: the arms to where it wants the hands, the head and the back (BodyGestures.cpp)
	if ((LyudAnimLayerBits() & 32) && Gesture.IsActive())
	{
		LyudGesture::Apply(Output.Pose, Gesture, GestureBones, HeadYaw + ChestYaw, ChestYaw);
	}
	// on a bicycle: the hips on the saddle, the feet on the pedals, the hands on the bars (Bikes/LyudBikeRider)
	if (Bike.IsActive())
	{
		LyudBikeRider::ApplyBody(Output.Pose, Bike);
		LyudBikeRider::ApplyArms(Output.Pose, Bike);
	}
	return true;
}

void FLyudBodyAnimProxy::AddReferencedObjects(UAnimInstance* InAnimInstance, FReferenceCollector& Collector)
{
	FAnimInstanceProxy::AddReferencedObjects(InAnimInstance, Collector);
	Collector.AddReferencedObject(Cur.Seq, InAnimInstance);
	Collector.AddReferencedObject(Prev.Seq, InAnimInstance);
}

void FLyudBodyAnimProxy::Procedural(FPoseContext& Output)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	// (and once more when the clips' rest arrives from its background load, for a body made before it did)
	const bool bClipRestReady = GFeetClipRestReady.load();
	if (BonesFor != &Bones || BonesSerial != Bones.GetSerialNumber() || BonesSerial == 0 || bFeetRestRead != bClipRestReady)
	{
		bFeetRestRead = bClipRestReady;
		BonesFor = &Bones;
		BonesSerial = Bones.GetSerialNumber();
		for (int32 I = 0; I < BB_Num; I++)
		{
			const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(BodyBoneName(I));
			BoneIdx[I] = MeshIndex == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)).GetInt();
		}
		// the ankle's rest height of this mesh, for the standing pelvis
		RestAnkleZ = RefCSPelvisZ(Bones.GetReferenceSkeleton(), TEXT("foot_l"));
		// the feet's turn from the clips' rest to this mesh's: none (bFeetRest off) where they agree within 2 deg
		bFeetRest = false;
		FQuat Own[4];
		if (bClipRestReady && RefCSRotations(Bones.GetReferenceSkeleton(), Own))
		{
			for (int32 K = 0; K < 4; K++)
			{
				const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(FeetBoneName(K));
				FeetIdx[K] = MeshIndex == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)).GetInt();
				FeetRest[K] = GFeetClipRest[K].Inverse() * Own[K];
				bFeetRest |= FeetIdx[K] != INDEX_NONE && FMath::RadiansToDegrees(FeetRest[K].GetAngle()) > 2.f;
			}
		}
	}
	auto Bone = [this](int32 Which) { return FCompactPoseBoneIndex(BoneIdx[Which]); };
	// the pelvis at this body's own standing height: the clips stand Guy_a's hips over the floor, so other legs hung in
	// the air (or sank): the lower ankle goes to this mesh's rest ankle height. Only where the clip stands or walks (its
	// pelvis near its standing height): a seated pelvis stays on the seat. Set in the local pose, before the component
	// space pose is made (a pelvis set in component space leaves its already-read children where they were)
	const float ClipPelvisZ = GClipPelvisZ.load(std::memory_order_relaxed);
	if (RestAnkleZ > 0.f && ClipPelvisZ > 10.f && (LyudAnimFixBits() & 128) && BoneIdx[BB_Pelvis] != INDEX_NONE
		&& BoneIdx[BB_FootL] != INDEX_NONE && BoneIdx[BB_FootR] != INDEX_NONE)
	{
		// (only the pelvis, its parent and the two ankles are read: each worked out down its own chain from the root, in
		// FCSPose's order and arithmetic, instead of a second copy of the whole pose per body per evaluation)
		const FCompactPose& LocalPose = Output.Pose;
		auto ReadCS = [&LocalPose](FCompactPoseBoneIndex Of)
		{
			constexpr int32 MaxChain = 48;
			int32 Chain[MaxChain];
			int32 Depth = 0;
			for (FCompactPoseBoneIndex Up = Of; Up.IsValid() && Depth < MaxChain; Up = LocalPose.GetParentBoneIndex(Up))
			{
				Chain[Depth++] = Up.GetInt();
			}
			FTransform CST = LocalPose[FCompactPoseBoneIndex(Chain[Depth - 1])];
			for (int32 Down = Depth - 2; Down >= 0; --Down)
			{
				CST = LocalPose[FCompactPoseBoneIndex(Chain[Down])] * CST;
			}
			return CST;
		};
		const FCompactPoseBoneIndex PelvisI(BoneIdx[BB_Pelvis]);
		const FTransform T = ReadCS(PelvisI);
		const float W = FMath::SmoothStep(0.62f, 0.85f, (float)T.GetLocation().Z / ClipPelvisZ);
		if (W > 0.f)
		{
			const float Low = FMath::Min(ReadCS(FCompactPoseBoneIndex(BoneIdx[BB_FootL])).GetLocation().Z,
				ReadCS(FCompactPoseBoneIndex(BoneIdx[BB_FootR])).GetLocation().Z);
			// both feet well off the ground (a jump, a step up, the swing of a run) teach it nothing
			const float Off = (float)Low - RestAnkleZ;
			if (Off < 18.f)
			{
				HipDrop += (FMath::Clamp(Off, -6.f, 14.f) - HipDrop) * 0.05f;
			}
			const float Drop = HipDrop * W;
			if (FMath::Abs(Drop) > 0.05f)
			{
				FTransform Want = T;
				Want.AddToTranslation(FVector(0.f, 0.f, -Drop));
				const FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(PelvisI);
				Output.Pose[PelvisI] = Parent.IsValid() ? Want.GetRelativeTransform(ReadCS(Parent)) : Want;
			}
		}
	}
	FCSPose<FCompactPose> CS;
	CS.InitPose(Output.Pose);
	// the feet first of all: the clip's foot and toes onto this mesh's own bone axes (the skin follows bone * inverse bind:
	// world = clip's * Guy_a's rest^-1 * own rest), read before any is set (setting the foot moves the ball with it)
	if (bFeetRest && (LyudAnimFixBits() & 64))
	{
		FTransform Want[4];
		for (int32 K = 0; K < 4; K++)
		{
			if (FeetIdx[K] != INDEX_NONE)
			{
				Want[K] = CS.GetComponentSpaceTransform(FCompactPoseBoneIndex(FeetIdx[K]));
				Want[K].SetRotation((Want[K].GetRotation() * FeetRest[K]).GetNormalized());
			}
		}
		for (int32 K = 0; K < 4; K++)
		{
			if (FeetIdx[K] != INDEX_NONE)
			{
				CS.SetComponentSpaceTransform(FCompactPoseBoneIndex(FeetIdx[K]), Want[K]);
			}
		}
	}
	// turns a bone (and so its children) about a component-space axis through its joint; the mesh faces +Y, its left
	// is +X, up +Z
	auto Turn = [&CS](FCompactPoseBoneIndex I, const FVector& Axis, float Deg)
	{
		if (I.IsValid() && FMath::Abs(Deg) > 1e-3f)
		{
			FTransform T = CS.GetComponentSpaceTransform(I);
			T.SetRotation(FQuat(Axis, FMath::DegreesToRadians(Deg)) * T.GetRotation());
			CS.SetComponentSpaceTransform(I, T);
		}
	};
	// the feet first (they move the pelvis), then the upper body on top
	const FCompactPoseBoneIndex Pelvis = Bone(BB_Pelvis);
	const int32 Layers = LyudAnimLayerBits();
	const bool bKneeFix = (LyudAnimFixBits() & 1) != 0;
	// the knee's way for the leg IK: the clip's own bend only when it is clearly forward; else eased onto the body's
	// forward across the leg (the mesh faces +Y). The re-planted idles stand nearly straight, and a few mm of "bend",
	// sideways or back, folded the knee that way when the hips came down to a lower foot (retarget_clips' KNEE_FWD)
	auto KneeBend = [bKneeFix](const FVector& HipAt, const FVector& KneeAt, const FVector& AnkleAt)
	{
		const FVector Mid = (HipAt + AnkleAt) * 0.5f;
		const FVector Own = KneeAt - Mid;
		if (!bKneeFix)
		{
			return Own.SizeSquared() < 1.f ? FVector(0.f, 10.f, 0.f) : Own;
		}
		const FVector LegDir = (AnkleAt - HipAt).GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		const FVector Fwd = (FVector::YAxisVector - LegDir * LegDir.Y).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		const float Trust = FMath::Clamp(((float)Own.Size() - 1.f) / 2.f, 0.f, 1.f)
			* FMath::SmoothStep(-0.2f, 0.4f, (float)FVector::DotProduct(Own.GetSafeNormal(), Fwd));
		return FMath::Lerp(Fwd, Own.GetSafeNormal(UE_SMALL_NUMBER, Fwd), Trust);
	};
	if ((Layers & 1) && FootIKAlpha > 0.01f && Pelvis.IsValid())
	{
		FCompactPoseBoneIndex Leg[2][3];
		bool bOk = true;
		for (int32 S = 0; S < 2; S++)
		{
			for (int32 J = 0; J < 3; J++)
			{
				Leg[S][J] = Bone(BB_ThighL + S * 3 + J);
				bOk &= Leg[S][J].IsValid();
			}
		}
		if (bOk && LyudMotion::Smooth())
		{
			// the legs as the clip has them; how planted each foot is in it (a lifted foot in mid-stride follows the
			// difference between the two feet's ground half as much)
			FTransform Hip[2], Knee[2], Ankle[2];
			float Plant[2], Reach[2];
			FVector Want[2];
			const float A = FMath::Clamp(FootIKAlpha, 0.f, 1.f);
			const float Stride = FMath::Lerp(1.f, FMath::Clamp(StrideScale, 0.3f, 1.4f), A);
			// the hips go to the lower foot's ground, down or up (a body whose own height is a little off its ground, a
			// terrace's edge, the far people nobody traces the ground for, stands on it and doesn't crouch into it)
			float Shift = FMath::Clamp(FMath::Min(FootOffset[0], FootOffset[1]), -40.f, 25.f) * A;
			for (int32 S = 0; S < 2; S++)
			{
				Hip[S] = CS.GetComponentSpaceTransform(Leg[S][0]);
				Knee[S] = CS.GetComponentSpaceTransform(Leg[S][1]);
				Ankle[S] = CS.GetComponentSpaceTransform(Leg[S][2]);
				Plant[S] = FMath::Clamp(1.f - ((float)Ankle[S].GetLocation().Z - 10.f) / 15.f, 0.5f, 1.f);
				Reach[S] = 0.985f * (float)((Knee[S].GetLocation() - Hip[S].GetLocation()).Size() + (Ankle[S].GetLocation() - Knee[S].GetLocation()).Size());
				// longer or shorter steps: the foot's place fore and aft of its hip (the mesh faces +Y), scaled
				Want[S] = Ankle[S].GetLocation() + FVector(0.f, (Ankle[S].GetLocation().Y - Hip[S].GetLocation().Y) * (Stride - 1.f),
					Shift + (FootOffset[S] * A - Shift) * Plant[S]);
			}
			// a leg can't stretch: the hips come down as far as the longer reach asks (a long step lowers the body a little)
			float Drop = 0.f;
			for (int32 S = 0; S < 2; S++)
			{
				const FVector D = Want[S] - (Hip[S].GetLocation() + FVector(0.f, 0.f, Shift));
				const float Flat2 = (float)(D.X * D.X + D.Y * D.Y);
				if (D.SizeSquared() > Reach[S] * Reach[S] && Flat2 < Reach[S] * Reach[S])
				{
					Drop = FMath::Max(Drop, (float)-D.Z - FMath::Sqrt(Reach[S] * Reach[S] - Flat2));
				}
			}
			Shift -= FMath::Clamp(Drop, 0.f, 12.f);
			const FVector Move(0.f, 0.f, Shift);
			FTransform P = CS.GetComponentSpaceTransform(Pelvis);
			P.AddToTranslation(Move);
			CS.SetComponentSpaceTransform(Pelvis, P);
			for (int32 S = 0; S < 2; S++)
			{
				// (the legs are in component space already: they don't follow the pelvis by themselves)
				Hip[S].AddToTranslation(Move);
				Knee[S].AddToTranslation(Move);
				Ankle[S].AddToTranslation(Move);
				// the knee bends the way it already bends
				const FVector Bend = KneeBend(Hip[S].GetLocation(), Knee[S].GetLocation(), Ankle[S].GetLocation());
				const FVector Pole = Knee[S].GetLocation() + Bend.GetSafeNormal() * 60.f;
				const FQuat FootRot = Ankle[S].GetRotation();
				AnimationCore::SolveTwoBoneIK(Hip[S], Knee[S], Ankle[S], Pole, Want[S], false, 1.0, 1.0);
				// the foot keeps its clip's turn, tilted onto the slope as far as it is planted
				const FQuat Slope = FQuat::FindBetweenNormals(FVector::UpVector, FootNormal[S]);
				Ankle[S].SetRotation(FQuat::Slerp(FQuat::Identity, Slope, Plant[S] * A) * FootRot);
				CS.SetComponentSpaceTransform(Leg[S][0], Hip[S]);
				CS.SetComponentSpaceTransform(Leg[S][1], Knee[S]);
				CS.SetComponentSpaceTransform(Leg[S][2], Ankle[S]);
			}
		}
		else if (bOk)
		{
			// how planted each foot is in the clip (a lifted foot in mid-stride still follows the ground, half as much)
			float Plant[2];
			for (int32 S = 0; S < 2; S++)
			{
				const float Z = CS.GetComponentSpaceTransform(Leg[S][2]).GetLocation().Z;
				Plant[S] = FMath::Clamp(1.f - (Z - 10.f) / 15.f, 0.5f, 1.f);
			}
			// the pelvis goes down to the lower foot (a leg can't stretch), never up
			const float Down = FMath::Min3(FootOffset[0], FootOffset[1], 0.f) * FootIKAlpha;
			FTransform P = CS.GetComponentSpaceTransform(Pelvis);
			P.AddToTranslation(FVector(0.f, 0.f, Down));
			CS.SetComponentSpaceTransform(Pelvis, P);
			for (int32 S = 0; S < 2; S++)
			{
				FTransform Hip = CS.GetComponentSpaceTransform(Leg[S][0]);
				FTransform Knee = CS.GetComponentSpaceTransform(Leg[S][1]);
				FTransform Ankle = CS.GetComponentSpaceTransform(Leg[S][2]);
				const FVector Want = Ankle.GetLocation() + FVector(0.f, 0.f, (FootOffset[S] * Plant[S] - Down) * FootIKAlpha);
				// the knee bends the way it already bends
				const FVector Bend = KneeBend(Hip.GetLocation(), Knee.GetLocation(), Ankle.GetLocation());
				const FVector Pole = Knee.GetLocation() + Bend.GetSafeNormal() * 60.f;
				const FQuat FootRot = Ankle.GetRotation();
				AnimationCore::SolveTwoBoneIK(Hip, Knee, Ankle, Pole, Want, false, 1.0, 1.0);
				// the foot keeps its clip's turn, tilted onto the slope as far as it is planted
				const FQuat Slope = FQuat::FindBetweenNormals(FVector::UpVector, FootNormal[S]);
				Ankle.SetRotation(FQuat::Slerp(FQuat::Identity, Slope, Plant[S] * FootIKAlpha) * FootRot);
				CS.SetComponentSpaceTransform(Leg[S][0], Hip);
				CS.SetComponentSpaceTransform(Leg[S][1], Knee);
				CS.SetComponentSpaceTransform(Leg[S][2], Ankle);
			}
		}
	}
	// the hands onto the desk under them (club desks stand at their own heights, their chairs at their own distances)
	FCompactPoseBoneIndex Arm[2][3];
	for (int32 S = 0; S < 2; S++)
	{
		for (int32 J = 0; J < 3; J++)
		{
			Arm[S][J] = Bone(BB_UpperarmL + S * 3 + J);
		}
		// where the clip puts the hand, for the game side's desk traces (read after this evaluation)
		ClipHand[S] = Arm[S][2].IsValid() ? CS.GetComponentSpaceTransform(Arm[S][2]).GetLocation() : FVector::ZeroVector;
	}
	if ((Layers & 2) && HandIKAlpha > 0.01f)
	{
		// a desk further than the clip's (its keyboard 47 cm ahead of the seat): the body leans in toward it instead of the
		// arms reaching out straight; the head keeps most of its look at the screen
		const float Ahead = FMath::Max(HandOffset[0].Y, HandOffset[1].Y) * HandIKAlpha;
		const float DeskLean = FMath::Clamp((Ahead - 6.f) * 0.55f, 0.f, 14.f);
		Turn(Bone(BB_Spine1), FVector::XAxisVector, -DeskLean * 0.4f);
		Turn(Bone(BB_Spine2), FVector::XAxisVector, -DeskLean * 0.35f);
		Turn(Bone(BB_Spine3), FVector::XAxisVector, -DeskLean * 0.25f);
		Turn(Bone(BB_Head), FVector::XAxisVector, DeskLean * 0.6f);
		for (int32 S = 0; S < 2; S++)
		{
			const FCompactPoseBoneIndex A = Arm[S][0], Bi = Arm[S][1], C = Arm[S][2];
			if (!A.IsValid() || !Bi.IsValid() || !C.IsValid() || HandOffset[S].SizeSquared() < 0.04f)
			{
				continue;
			}
			FTransform Up = CS.GetComponentSpaceTransform(A), Lo = CS.GetComponentSpaceTransform(Bi), Ha = CS.GetComponentSpaceTransform(C);
			// the hand goes where the desk is from the clip's hand, the lean having brought the shoulder closer; never
			// further from the shoulder than an arm bent ~115 deg at the elbow (or the clip's own reach): an arm on a
			// desk is never locked straight
			FVector Want = FMath::Lerp(Ha.GetLocation(), ClipHand[S] + HandOffset[S], HandIKAlpha);
			const float Len = (Lo.GetLocation() - Up.GetLocation()).Size() + (Ha.GetLocation() - Lo.GetLocation()).Size();
			const float MaxReach = FMath::Max(0.84f * Len, (float)(Ha.GetLocation() - Up.GetLocation()).Size());
			Want = Up.GetLocation() + (Want - Up.GetLocation()).GetClampedToMaxSize(MaxReach);
			const FVector Mid = (Up.GetLocation() + Ha.GetLocation()) * 0.5f;
			const FVector Pole = Lo.GetLocation() + (Lo.GetLocation() - Mid).GetSafeNormal() * 40.f;
			const FQuat HandRot = Ha.GetRotation();
			AnimationCore::SolveTwoBoneIK(Up, Lo, Ha, Pole, Want, false, 1.0, 1.0);
			Ha.SetRotation(HandRot);
			CS.SetComponentSpaceTransform(A, Up);
			CS.SetComponentSpaceTransform(Bi, Lo);
			CS.SetComponentSpaceTransform(C, Ha);
			// the wrist on the desk keeps the clip's turn of the hand: a hand typing with its fingers down had them sunk
			// into the desk's top. The hand tips up at the wrist until the middle finger's last joint is on the top
			const FCompactPoseBoneIndex Tip = Bone(BB_MiddleTipL + S);
			if (bDeskTop[S] && Tip.IsValid())
			{
				const FVector HandAt = Ha.GetLocation();
				const FVector TipAt = CS.GetComponentSpaceTransform(Tip).GetLocation();
				const FVector Fd = TipAt - HandAt;
				const float L = (float)Fd.Size();
				const float Floor = DeskTopZ[S] + 1.2f;
				if (L > 2.f && TipAt.Z < Floor)
				{
					const FVector Axis = FVector::CrossProduct(Fd / L, FVector::UpVector);
					if (Axis.SizeSquared() > 1e-4f)
					{
						const float Lift = FMath::Min((Floor - (float)TipAt.Z) * HandIKAlpha, L);
						const float Ang = FMath::Min(FMath::Asin(FMath::Clamp(Lift / L, 0.f, 1.f)), FMath::DegreesToRadians(30.f));
						// (the finger's bones are in the cache now, read for TipAt: set safely, so they turn with the hand
						// instead of staying where they were, sunk, as the rest of the hand tips up)
						FTransform H = CS.GetComponentSpaceTransform(C);
						H.SetRotation(FQuat(Axis.GetSafeNormal(), Ang) * H.GetRotation());
						const FBoneTransform Tipped(C, H);
						CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Tipped, 1));
					}
				}
			}
		}
	}
	// breathing: the chest lifts and opens, the shoulders rise a little, the head keeps still
	const float B = (Layers & 4) ? (Breath - 0.5f) * BreathDepth : 0.f;
	const float Lean = (Layers & 4) ? 1.f : 0.f;
	Turn(Bone(BB_Spine2), FVector::XAxisVector, -0.9f * B);
	Turn(Bone(BB_Spine3), FVector::XAxisVector, -1.3f * B);
	Turn(Bone(BB_ClavicleL), FVector::YAxisVector, -1.6f * B);
	Turn(Bone(BB_ClavicleR), FVector::YAxisVector, 1.6f * B);
	Turn(Bone(BB_Neck), FVector::XAxisVector, 1.6f * B);
	// leaning with the motion: forward into a start or uphill, back when stopping, into a turn
	Turn(Bone(BB_Spine1), FVector::XAxisVector, -LeanPitch * 0.6f * Lean);
	Turn(Bone(BB_Spine1), FVector::YAxisVector, LeanRoll * 0.6f * Lean);
	Turn(Bone(BB_Spine3), FVector::XAxisVector, -LeanPitch * 0.4f * Lean);
	// HeadYaw and ChestYaw are toward the character's left (+X); a turn about +Z by a positive angle takes +Y (the face)
	// toward -X, the right (as the hero's look: "look-right is +Z yaw"), so both are turned by minus their angle. (It was
	// plus: everybody looking at the player turned the head away from them, the eyes the other way.)
	// a look far round (over the shoulder, a goodbye to somebody behind): the back twists, low to high, before the neck
	// (set safely: the spine, the clavicles, the arms and the neck are already in the cache here (ClipHand, the breathing),
	// and a plain set left them where they were: the chest took only spine_03's 0.35 share, the neck, the head and the
	// arms none, so the head and the eyes reached ~88 deg, not 125, and the nod's axis below was off by the twist)
	if ((Layers & 16) && FMath::Abs(ChestYaw) > 0.05f)
	{
		const TPair<int32, float> Twist[] = { TPair<int32, float>(BB_Spine1, 0.3f), TPair<int32, float>(BB_Spine2, 0.35f), TPair<int32, float>(BB_Spine3, 0.35f) };
		for (const TPair<int32, float>& W : Twist)
		{
			const FCompactPoseBoneIndex I = Bone(W.Key);
			if (I.IsValid())
			{
				FTransform T = CS.GetComponentSpaceTransform(I);
				T.SetRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(-ChestYaw * W.Value)) * T.GetRotation());
				const FBoneTransform Twisted(I, T);
				CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&Twisted, 1));
			}
		}
	}
	// the head's turn toward what the person looks at, a third in the neck and the rest in the head
	if ((Layers & 8) && FMath::Abs(HeadYaw) + FMath::Abs(HeadPitch) > 0.05f)
	{
		// (the nod about the head's own sideways axis as turned so far, the back's twist and the neck's share: about the
		// mesh's X it became a tilt toward the shoulder once the head faced far round)
		float YawSoFar = (Layers & 16) ? ChestYaw : 0.f;
		for (const TPair<int32, float>& N : { TPair<int32, float>(BB_Neck, 0.35f), TPair<int32, float>(BB_Head, 0.65f) })
		{
			const FCompactPoseBoneIndex I = Bone(N.Key);
			if (I.IsValid())
			{
				FTransform T = CS.GetComponentSpaceTransform(I);
				const FVector Side = FQuat(FVector::UpVector, FMath::DegreesToRadians(-YawSoFar)).RotateVector(FVector::XAxisVector);
				const FQuat Q = FQuat(FVector::UpVector, FMath::DegreesToRadians(-HeadYaw * N.Value))
					* FQuat(Side, FMath::DegreesToRadians(HeadPitch * N.Value));
				T.SetRotation(Q * T.GetRotation());
				CS.SetComponentSpaceTransform(I, T);
			}
			YawSoFar += HeadYaw * N.Value;
		}
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(CS), Output.Pose);
}

// --- the game side ---------------------------------------------------------------------------------------

void ULyudBodyAnimInstance::PlayClip(UAnimSequence* Seq, bool bLoop, float Rate, float BlendTime, float StartTime)
{
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	AskedRate = Rate;
	if (P.Cur.Seq == Seq)
	{
		P.Cur.Rate = ShownRate(Rate, bLoop);
		P.Cur.bLoop = bLoop;
		// a one-off asked for again after it played out (or "at once": a pooled body's next wearer sitting down as the last
		// one did) starts again: it used to stay on its last frame, and StartTime was dropped
		// (only once it has played out: asked "at once" every frame, a one-off restarted each frame and froze on its first)
		const bool bAgain = Seq && !bLoop && P.Cur.Time >= Seq->GetPlayLength() - 0.05f;
		if (!bAgain)
		{
			return;
		}
	}
	// an unseen body's pose isn't updated (OnlyTickPoseWhenRendered): what it showed last is from before it went out of
	// view, and blending from it had somebody come into view rising out of a walk into the seat they had sat in for a minute
	const UWorld* PlayWorld = GetWorld();
	const bool bStale = !PlayWorld || PlayWorld->GetTimeSeconds() - LastUpdateWorld > 0.6;
	if (bStale)
	{
		BlendTime = 0.f;
	}
	if (P.Cur.Seq && BlendTime > 0.f && LyudMotion::Smooth())
	{
		// from the pose on screen, whatever made it (FLyudBodyAnimProxy::Offset)
		P.Prev = FLyudBodyClip();
		P.bTakeOffset = true;
		P.TakeWait = 0.f;
		P.Alpha = 0.f;
	}
	else if (P.Cur.Seq && BlendTime > 0.f)
	{
		// blending from a blend: keep whichever weighs more as the old pose
		P.Prev = P.Alpha >= 0.5f ? P.Cur : P.Prev;
		P.bTakeOffset = P.bOffset = false;
		P.Alpha = 0.f;
	}
	else
	{
		P.Alpha = 1.f;
		P.bTakeOffset = P.bOffset = false;
	}
	P.BlendTime = BlendTime;
	P.Cur = FLyudBodyClip{ Seq, StartTime, ShownRate(Rate, bLoop), bLoop };
}

float ULyudBodyAnimInstance::ShownRate(float Rate, bool bLoop) const
{
	// a loop the body idles in (standing, sitting, reading, at a computer) goes at this person's own tempo; a gait on the
	// move keeps the rate its speed asks for (the steps would slide), a one-off the time its transit has
	const bool bGoing = bOnFeet && Vel.SizeSquared2D() > 20.f * 20.f;
	return bLoop && !bGoing ? Rate * RateJitter * KidTempo : Rate;
}

void ULyudBodyAnimInstance::SetClipRate(float Rate)
{
	AskedRate = Rate;
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	P.Cur.Rate = ShownRate(Rate, P.Cur.bLoop);
}

UAnimSequence* ULyudBodyAnimInstance::CurrentClip() const
{
	return GetProxyOnGameThread<FLyudBodyAnimProxy>().Cur.Seq;
}

float ULyudBodyAnimInstance::CurrentClipPhase() const
{
	const FLyudBodyClip& C = GetProxyOnGameThread<FLyudBodyAnimProxy>().Cur;
	const float L = C.Seq ? C.Seq->GetPlayLength() : 0.f;
	if (L <= 0.f)
	{
		return 0.f;
	}
	// (a one-off at its end is at 1, not wrapped round to 0)
	return C.bLoop ? FMath::Frac(C.Time / L) : FMath::Clamp(C.Time / L, 0.f, 1.f);
}

void ULyudBodyAnimInstance::DropProps()
{
	// the instance is initialised again (a new mesh, the component re-registered) or made anew for the same actor (a
	// new anim class): the eyes it made for the old face stayed on the owner, registered, and a second set went on top.
	// Not while collecting garbage or the world/owner is going anyway (they go with it)
	const UWorld* PropWorld = GetWorld();
	const AActor* PropOwner = GetOwningActor();
	const bool bDestroy = !IsGarbageCollecting() && PropWorld && !PropWorld->bIsTearingDown && PropOwner && !PropOwner->IsActorBeingDestroyed();
	for (UStaticMeshComponent* C : Eyeballs)
	{
		if (bDestroy && IsValid(C))
		{
			C->DestroyComponent();
		}
	}
	Eyeballs.Reset();
	EyeMIDs.Reset();
	bBallsShown = true;
	// the new eyeballs' instances start without a gaze: the first one is always written
	SentEye = FVector2D(1e6, 1e6);
	bEyesMade = false;
	if (bDestroy && IsValid(Gamepad))
	{
		Gamepad->DestroyComponent();
	}
	Gamepad = nullptr;
}

void ULyudBodyAnimInstance::NativeUninitializeAnimation()
{
	DropProps();
	Super::NativeUninitializeAnimation();
}

void ULyudBodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	LoadFeetClipRest();
	DropProps();
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	Rng.Initialize((int32)GetTypeHash(GetOuter()->GetName()) ^ (int32)GetUniqueID());
	BlinkAt = Rng.FRandRange(0.5f, 4.f);
	// each at their own moment of a breath (bodies made in one frame, a hall's people, the town's after a load, all
	// breathed in together)
	BreathPhase = Rng.FRand();
	MouthPhase = Rng.FRandRange(0.f, 60.f);
	RateJitter = Rng.FRandRange(0.93f, 1.07f);
	// a generated character with face_rig.py's morph targets
	bFace = Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetSkeletalMeshAsset()->FindMorphTarget(BlinkL) != nullptr;
	// a placed person (ULyudFaceSubsystem) keeps the clip it was given in the level; the instance can be made again
	// when the component re-initialises, so it is read here rather than handed over once
	if (Mesh && Mesh->AnimationData.AnimToPlay && !CurrentClip())
	{
		if (UAnimSequence* Clip = Cast<UAnimSequence>(Mesh->AnimationData.AnimToPlay))
		{
			// a person at a club computer (their own seated loop) works through the computer loops instead
			const float At = Mesh->AnimationData.SavedPosition > 0.f ? Mesh->AnimationData.SavedPosition
				: Rng.FRandRange(0.f, Clip->GetPlayLength());      // people in a row shouldn't move in step
			if (Mesh->AnimationData.bSavedPlaying && (Clip->GetName().Contains(TEXT("_Sit_")) || Clip->GetName().Contains(TEXT("Excel"))))
			{
				// their own seated loop meanwhile: the computer loops are loaded in the background (UpdateComputer), and
				// with no clip at all the body sat in its rest pose, arms out, until they came (for good if they never did)
				PlayClip(Clip, true, Mesh->AnimationData.SavedPlayRate > 0.f ? Mesh->AnimationData.SavedPlayRate : 1.f, 0.f, At);
				SetComputer(StyleOfClip(Clip->GetName()));
				return;
			}
			PlayClip(Clip, Mesh->AnimationData.bSavedLooping, Mesh->AnimationData.bSavedPlaying ? Mesh->AnimationData.SavedPlayRate : 0.f, 0.f, At);
		}
	}
}

void ULyudBodyAnimInstance::SetLookCandidate(const FVector& Where, bool bValid)
{
	Candidate = Where;
	bCandidate = bValid;
	bCandidateGiven = true;
}

void ULyudBodyAnimInstance::PrefetchLipSync()
{
	check(IsInGameThread());
	const FString Lang = LyudText::Language();
	if (LipSyncCache().Contains(Lang) || LipSyncPending().Contains(Lang))
	{
		return;
	}
	TSharedPtr<FLipSyncJob, ESPMode::ThreadSafe> Job = MakeShared<FLipSyncJob, ESPMode::ThreadSafe>();
	FLipSyncPending& Pending = LipSyncPending().Add(Lang);
	Pending.Job = Job;
	// the worker reads the file and fills the job's own table; the language's other tables are not touched
	Pending.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job, Path = LipSyncPath(Lang)]()
	{
		const double T0 = FPlatformTime::Seconds();
		ParseLipSync(Path, Job->Table);
		Job->Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		Job->bDone.store(true, std::memory_order_release);
	});
}

bool ULyudBodyAnimInstance::Speak(const FString& LineKey)
{
	const FLipSync* S = LipSyncFor(LyudText::Language()).Find(LineKey);
	if (!S)
	{
		S = LipSyncFor(TEXT("ru")).Find(LineKey);
	}
	if (!S)
	{
		return false;
	}
	Jaw = S->Jaw;
	Funnel = S->Funnel;
	Smile = S->Smile;
	SpeakStart = Clock;
	SpeakStartWorld = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	// the speaker looks at whom they talk to
	AttendUntil = Clock + 4.f;
	bAttending = bCandidate;
	return true;
}

void ULyudBodyAnimInstance::ResetForNewPerson()
{
	GestureWant = FLyudGesturePose();
	GestureNow = FLyudGesturePose();
	GestureOffVel[0] = GestureOffVel[1] = FVector::ZeroVector;
	GestureHeadVel[0] = GestureHeadVel[1] = GestureHeadVel[2] = 0.f;
	Chest = ChestVel = 0.f;
	Head = FVector2D::ZeroVector;
	bWideAsked = false;
	BikePose = FBikeRiderPose();       // a cook's pan grip, a rider's bars: the next person's hands are their own
	// the last person's fidget gone, the next one timed afresh; the persona the next person's (SetFidgetPersona) or average
	FidgetKind = 0;
	FidgetNext = -1.f;
	FidgetNerve = FidgetCuriosity = FidgetTidy = 0.5f;
	bFidgetLeft = false;
	FidgetSeed = 0;
	bFidgetsOff = false;
	ForgetComputer();
	for (int32 S = 0; S < 2; S++)
	{
		FistUntil[S] = -1.f;
		FistNow[S] = 0.f;
		HandOff[S] = FVector::ZeroVector;
		bDeskHit[S] = false;
		DeskAge[S] = 1e9f;
		FootOff[S] = 0.f;
		FootNor[S] = FVector::UpVector;
	}
	HandAlpha = 0.f;
	FootTraceAge = 1e9f;
	bHasLast = false;
	OwnSpeed = -1.f;
	Vel = FVector::ZeroVector;
	Accel = FVector::ZeroVector;
	YawRate = 0.f;
	Lean = FVector2D::ZeroVector;
	Exertion = 0.f;
	bCandidateGiven = false;
	CandidateUntil = -1.f;
	bAttending = false;
	SpeakStart = -1.f;
	bChatter = false;
	// the next person's own tempo, breath and voiceless mouth (NativeInitializeAnimation's for the first)
	RateJitter = Rng.FRandRange(0.93f, 1.07f);
	BreathPhase = Rng.FRand();
	MouthPhase = Rng.FRandRange(0.f, 60.f);
	// the next clip at once, whoever starts it (a computer's loop is started here, not by the body): no blend out of the
	// last wearer's pose
	LastUpdateWorld = -1e9;
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	P.HandIKAlpha = 0.f;
	P.HandOffset[0] = P.HandOffset[1] = FVector::ZeroVector;
	P.bDeskTop[0] = P.bDeskTop[1] = false;
}

void ULyudBodyAnimInstance::StopSpeaking()
{
	SpeakStart = -1.f;
}

bool ULyudBodyAnimInstance::SpeakLine(USkeletalMeshComponent* Mesh, const FString& LineKey)
{
	ULyudBodyAnimInstance* A = Mesh ? Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	return A && A->Speak(LineKey);
}

void ULyudBodyAnimInstance::StopLine(USkeletalMeshComponent* Mesh)
{
	if (ULyudBodyAnimInstance* A = Mesh ? Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()) : nullptr)
	{
		A->StopSpeaking();
	}
}

const APlayerCameraManager* ULyudBodyAnimInstance::PlayerCamera()
{
	if (!PlayerCam.IsValid())
	{
		PlayerCam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	}
	return PlayerCam.Get();
}

void ULyudBodyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	GetProxyOnGameThread<FLyudBodyAnimProxy>().Bike = BikePose;
	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh || DeltaSeconds <= 0.f)
	{
		return;
	}
	Clock += DeltaSeconds;
	// back in view after a while unseen with a blend still to begin: its starting pose is the one from before (PlayClip)
	const UWorld* BodyWorld = GetWorld();
	const double NowWorld = BodyWorld ? BodyWorld->GetTimeSeconds() : 0.0;
	if (NowWorld - LastUpdateWorld > 0.6)
	{
		FLyudBodyAnimProxy& Stale = GetProxyOnGameThread<FLyudBodyAnimProxy>();
		if (Stale.bTakeOffset)
		{
			Stale.bTakeOffset = Stale.bOffset = false;
			Stale.Alpha = 1.f;
		}
	}
	if (!bCandidateGiven && Clock >= CandidateUntil)
	{
		// nobody said what to look at: the player, when near (6 m)
		const APlayerCameraManager* Cam = PlayerCamera();
		Candidate = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
		bCandidate = Cam && FVector::DistSquared(Candidate, Mesh->GetComponentLocation()) < 600.f * 600.f;
	}
	bLookExplicit = bCandidateGiven;
	bCandidateGiven = false;
	UpdateComputer(Mesh);           // (may start a clip: before the update's time is noted, so after a gap it starts at once)
	LastUpdateWorld = NowWorld;
	UpdateGamepad(Mesh);
	UpdateLook(Mesh, DeltaSeconds);
	UpdateBody(Mesh, DeltaSeconds);
	UpdateGesture(DeltaSeconds);
	{
		// a child's body idles at a child's tempo (its mesh's hips, as ANpcBody::BodyScale; once per mesh)
		const USkeletalMesh* TempoAsset = Mesh->GetSkeletalMeshAsset();
		if (TempoAsset != TempoMesh.Get())
		{
			TempoMesh = TempoAsset;
			KidTempo = 1.f;
			if (TempoAsset)
			{
				const FReferenceSkeleton& HipsRef = TempoAsset->GetRefSkeleton();
				FTransform HipsAt = FTransform::Identity;
				for (int32 HipsBone = HipsRef.FindBoneIndex(TEXT("pelvis")); HipsBone != INDEX_NONE; HipsBone = HipsRef.GetParentIndex(HipsBone))
				{
					HipsAt = HipsAt * HipsRef.GetRefBonePose()[HipsBone];
				}
				const float HipsScale = (float)HipsAt.GetLocation().Z / 93.7f;    // the clips' Guy_a: hips 93.7 cm up
				KidTempo = HipsScale > 0.3f ? 1.f + 0.12f * FMath::Clamp((0.85f - HipsScale) / 0.2f, 0.f, 1.f) : 1.f;
				FidgetBodyScale = HipsScale > 0.3f ? FMath::Clamp(HipsScale, 0.5f, 1.3f) : 1.f;
			}
		}
		// the loop's rate as asked, through this person's tempo now (on the move or not: UpdateBody's Vel)
		FLyudBodyAnimProxy& RateP = GetProxyOnGameThread<FLyudBodyAnimProxy>();
		if (RateP.Cur.Seq)
		{
			RateP.Cur.Rate = ShownRate(AskedRate, RateP.Cur.bLoop);
		}
	}
	if (bFace)
	{
		UpdateBlink(Mesh);
		UpdateMouth(Mesh, DeltaSeconds);
		FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
		static_assert(sizeof(P.FaceCurves) == sizeof(Morph), "FaceCurves");
		FMemory::Memcpy(P.FaceCurves, Morph, sizeof(Morph));
		P.bFaceCurves = true;
	}
	else if (SpeakStart >= 0.f)
	{
		// no face to move, but the line still has to end: UpdateLook keeps a speaker's head on the listener while it lasts
		UpdateMouth(Mesh, DeltaSeconds);
	}
}

FName ULyudBodyAnimInstance::StyleOfClip(const FString& Clip)
{
	if (Clip.Contains(TEXT("Gamepad")))
	{
		return TEXT("Gamepad");
	}
	if (Clip.Contains(TEXT("Browse")))
	{
		return TEXT("Browse");
	}
	if (Clip.Contains(TEXT("ChinRest")))
	{
		return TEXT("Reader");
	}
	if (Clip.Contains(TEXT("Excel")))
	{
		return TEXT("Office");
	}
	if (Clip.Contains(TEXT("Sit_Idle")) || Clip.Contains(TEXT("LeanBack")))
	{
		return TEXT("Idle");
	}
	return TEXT("Gamer");                                    // KeyboardMouse, Stream
}

void ULyudBodyAnimInstance::ForgetComputer()
{
	// the last one's style and clip: else UpdateGamepad still saw PC_Gamepad playing and gave the next one a gamepad
	PcStyle = NAME_None;
	PcClip = NAME_None;
	PcUntil = 0.f;
	if (Gamepad && Gamepad->IsVisible())
	{
		Gamepad->SetVisibility(false);  // shown again only by the gamepad loop playing (UpdateGamepad)
	}
}

void ULyudBodyAnimInstance::SetComputer(FName Style)
{
	if (Style != PcStyle)
	{
		PcStyle = Style;
		PcUntil = 0.f;
		PcClip = NAME_None;
	}
}

void ULyudBodyAnimInstance::UpdateComputer(USkeletalMeshComponent* Mesh)
{
	if (PcStyle.IsNone())
	{
		PcClip = NAME_None;
		return;
	}
	if (Clock < PcUntil && !PcClip.IsNone())
	{
		return;
	}
	// each style's mix (weights) of the loops; the stretch is a one-off
	struct FPick { const TCHAR* Clip; float Weight; };
	static const TMap<FName, TArray<FPick>> Mix = {
		{ TEXT("Gamer"), { { TEXT("PC_Game"), 5.f }, { TEXT("PC_Type"), 1.5f }, { TEXT("PC_Scroll"), 1.5f }, { TEXT("PC_LeanBack"), 1.f }, { TEXT("PC_Stretch"), 0.5f }, { TEXT("PC_Read"), 0.5f } } },
		{ TEXT("Browse"), { { TEXT("PC_Scroll"), 4.f }, { TEXT("PC_Read"), 2.5f }, { TEXT("PC_Type"), 1.5f }, { TEXT("PC_LeanBack"), 1.5f }, { TEXT("PC_Stretch"), 0.7f } } },
		{ TEXT("Reader"), { { TEXT("PC_Read"), 4.f }, { TEXT("PC_Scroll"), 2.f }, { TEXT("PC_LeanBack"), 1.f }, { TEXT("PC_Stretch"), 0.5f } } },
		{ TEXT("Office"), { { TEXT("PC_Type"), 4.f }, { TEXT("PC_Scroll"), 2.f }, { TEXT("PC_Read"), 1.5f }, { TEXT("PC_Stretch"), 0.7f }, { TEXT("PC_LeanBack"), 0.5f } } },
		{ TEXT("Idle"), { { TEXT("PC_LeanBack"), 3.f }, { TEXT("PC_Scroll"), 2.5f }, { TEXT("PC_Read"), 1.5f }, { TEXT("PC_Type"), 1.f }, { TEXT("PC_Stretch"), 0.5f } } },
		{ TEXT("Gamepad"), { { TEXT("PC_Gamepad"), 8.f }, { TEXT("PC_LeanBack"), 0.8f }, { TEXT("PC_Stretch"), 0.4f } } } };
	const TArray<FPick>* Picks = Mix.Find(PcStyle);
	if (!Picks)
	{
		Picks = Mix.Find(TEXT("Gamer"));
	}
	float Sum = 0.f;
	for (const FPick& P : *Picks)
	{
		Sum += P.Clip == PcClip.ToString() ? 0.f : P.Weight;           // something else next (unless it's all there is)
	}
	float R = Rng.FRand() * Sum;
	FName Pick = PcClip;
	for (const FPick& P : *Picks)
	{
		if (P.Clip == PcClip.ToString())
		{
			continue;
		}
		R -= P.Weight;
		Pick = P.Clip;
		if (R <= 0.f)
		{
			break;
		}
	}
	if (PcStyle == TEXT("Gamepad") && PcClip != TEXT("PC_Gamepad") && !PcClip.IsNone())
	{
		Pick = TEXT("PC_Gamepad");                           // back to the game after a break
	}
	TObjectPtr<UAnimSequence>& Seq = PcClips.FindOrAdd(Pick);
	if (!Seq)
	{
		const FString Path = FString::Printf(TEXT("/Game/Characters/Humans/Anims/A_Human_%s.A_Human_%s"), *Pick.ToString(), *Pick.ToString());
		// the club's placed people don't have the shared clips prefetched (the life's bodies do): loaded in the
		// background, the pick made again shortly (a LoadObject here stalled the frame once per computer clip)
		if (!ULyudPrefetch::Ready(this, Path))
		{
			PcUntil = Clock + 0.5f;
			return;
		}
		Seq = LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
	if (!Seq)
	{
		PcUntil = Clock + 5.f;
		return;
	}
	PcClip = Pick;
	const bool bOnce = Pick == TEXT("PC_Stretch");
	const float PcRate = Rng.FRandRange(0.9f, 1.1f);
	PlayClip(Seq, !bOnce, PcRate, 0.6f, bOnce ? 0.f : Rng.FRandRange(0.f, Seq->GetPlayLength()));
	// (the stretch's end at the rate it is played: at 0.9 it was cut a tenth short, arms still up, into the next loop)
	PcUntil = Clock + (bOnce ? FMath::Max(Seq->GetPlayLength() / PcRate - 0.3f, 0.5f)
		: Rng.FRandRange(6.f, 18.f) * (Pick == TEXT("PC_Gamepad") || Pick == TEXT("PC_Game") ? 1.6f : 1.f));
}

void ULyudBodyAnimInstance::UpdateGamepad(USkeletalMeshComponent* Mesh)
{
	// the gamepad loop itself playing (not still blending in from another): PcClips holds the clip loaded for PC_Gamepad
	const TObjectPtr<UAnimSequence>* Pad = PcClip == NamePcGamepad ? PcClips.Find(NamePcGamepad) : nullptr;
	const bool bShow = Pad && *Pad && CurrentClip() == Pad->Get();
	if (bShow && !Gamepad && Mesh->GetOwner() && ULyudPrefetch::Ready(this, TEXT("/Game/Characters/Humans/Props/SM_Gamepad.SM_Gamepad")))
	{
		if (UStaticMesh* SM = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Gamepad.SM_Gamepad")))
		{
			// a unique name: a fixed one collides with the gamepad of an earlier instance on the same actor
			Gamepad = NewObject<UStaticMeshComponent>(Mesh->GetOwner(), MakeUniqueObjectName(Mesh->GetOwner(), UStaticMeshComponent::StaticClass(), TEXT("Gamepad")));
			Gamepad->SetStaticMesh(SM);
			Gamepad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			// moved every frame in the hands: out of the distance fields and Lumen (perf checklist)
			Gamepad->bAffectDistanceFieldLighting = false;
			Gamepad->bAffectDynamicIndirectLighting = false;
			Gamepad->SetupAttachment(Mesh);
			Gamepad->RegisterComponent();
		}
	}
	if (!Gamepad)
	{
		return;
	}
	Gamepad->SetVisibility(bShow);
	if (bShow)
	{
		// between the palms, its length from the right hand to the left, the sticks up toward the face
		using B = FLyudBodyBones;
		const FVector L = Bones.Socket(Mesh, B::HandL), R = Bones.Socket(Mesh, B::HandR);
		const FVector Ml = Bones.Socket(Mesh, B::MiddleL), Mr = Bones.Socket(Mesh, B::MiddleR);
		const FVector Mid = (L + R + Ml + Mr) * 0.25f;
		const FVector Across = (L - R).GetSafeNormal();
		const FVector Fwd = ((Ml + Mr) * 0.5f - (L + R) * 0.5f).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Across, Fwd).GetSafeNormal();
		// the mesh: length along X, far edge +Y (glTF -Z -> UE +Y), top +Z
		const FMatrix M = FRotationMatrix::MakeFromXZ(Across, Up.Z >= 0.f ? Up : -Up);
		// on the right hand's socket, placed relative to it as the last pose left it: the bone carries it in the frame
		// the pose is made (set in the world from the last pose's sockets it trailed the thumbs by a frame); its scale stays
		static const FName HandR(TEXT("hand_r"));
		if (Gamepad->GetAttachParent() != Mesh || Gamepad->GetAttachSocketName() != HandR)
		{
			Gamepad->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, HandR);
		}
		Gamepad->SetWorldLocationAndRotation(Mid + (Up.Z >= 0.f ? Up : -Up) * 2.f, M.ToQuat());
	}
}

void ULyudBodyAnimInstance::UpdateBody(USkeletalMeshComponent* Mesh, float Dt)
{
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	const FTransform C = Mesh->GetComponentTransform();
	const FVector Pos = C.GetLocation();
	const float Yaw = (float)C.Rotator().Yaw;
	// standing still where it stood last update (the feet's traces below: the ground under them hasn't moved either)
	const bool bStill = bHasLast && Pos.Equals(LastPos, 0.5) && FMath::Abs(FMath::FindDeltaAngleDegrees(LastYaw, Yaw)) < 0.5f;
	// motion: smoothed velocity and turn rate (cm/s, deg/s)
	if (bHasLast && Dt > 1e-4f)
	{
		const bool bSmooth = LyudMotion::Smooth();
		const FVector V = (Pos - LastPos) / Dt;
		const FVector VelWas = Vel;
		FVector Acc = (V - Vel) / FMath::Max(Dt, 0.016f);
		Vel += (V - Vel) * FMath::Min(1.f, Dt * 6.f);
		if (bSmooth)
		{
			// how the smoothed velocity changes, smoothed again: one frame's jitter of the position is not a push
			Accel += ((Vel - VelWas) / FMath::Max(Dt, 0.008f) - Accel) * FMath::Min(1.f, Dt * 5.f);
			Acc = Accel;
		}
		YawRate += (FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt - YawRate) * FMath::Min(1.f, Dt * 5.f);
		const float WorldSpeed = Vel.Size2D();
		// teleports (a person placed, a snap into a seat) aren't motion
		if (WorldSpeed > 800.f)
		{
			Vel = FVector::ZeroVector;
			Accel = FVector::ZeroVector;
		}
		// what their legs do (SetOwnSpeed); carried faster than that (a cabin, a train), the motion through the world is not
		// theirs: no lean into it, nor into its jolts
		const float Speed = OwnSpeed >= 0.f ? OwnSpeed : WorldSpeed;
		const bool bCarried = OwnSpeed >= 0.f && WorldSpeed > OwnSpeed + 100.f;
		// breathless after walking (a little) and running (a lot)
		Exertion = FMath::Clamp(Exertion + Dt * (Speed > 250.f ? 0.06f : Speed > 60.f ? 0.006f : -0.03f), 0.f, 1.f);
		if (bOnFeet)
		{
			const FVector Fwd = C.GetRotation().RotateVector(FVector::YAxisVector);     // the mesh faces +Y
			const float FwdAcc = bCarried ? 0.f : FMath::Clamp((float)FVector::DotProduct(Acc, Fwd), -300.f, 300.f);
			const FVector2D Want(FMath::Clamp(FwdAcc * 0.012f + Speed * 0.006f, -4.f, 6.f),
				bSmooth ? FMath::Clamp(-YawRate * Speed * 0.0006f, -4.f, 4.f) : FMath::Clamp(-YawRate * Speed * 0.0009f, -7.f, 7.f));
			Lean += (Want - Lean) * FMath::Min(1.f, Dt * 4.f);
		}
		else
		{
			Lean *= FMath::Max(0.f, 1.f - Dt * 4.f);
		}
	}
	LastPos = Pos;
	LastYaw = Yaw;
	bHasLast = true;
	// breathing: ~4.2 s at rest down to ~2 s out of breath, a little irregular
	BreathPeriod = FMath::Lerp(4.2f + 0.6f * FMath::Sin(Clock * 0.13f + Rng.GetInitialSeed()), 2.0f, Exertion);
	BreathPhase = FMath::Fmod(BreathPhase + Dt / BreathPeriod, 1.f);
	// in quicker than out
	const float Ph = BreathPhase < 0.4f ? BreathPhase / 0.4f * 0.5f : 0.5f + (BreathPhase - 0.4f) / 0.6f * 0.5f;
	P.Breath = 0.5f - 0.5f * FMath::Cos(Ph * 2.f * PI);
	P.BreathDepth = 1.f + 1.6f * Exertion;
	P.LeanPitch = Lean.X;
	P.LeanRoll = Lean.Y;
	P.StrideScale += ((LyudMotion::Smooth() ? StrideWant : 1.f) - P.StrideScale) * FMath::Min(1.f, Dt * 6.f);
	// the feet on the ground: a trace under each foot (where it was last frame)
	static const IConsoleVariable* FeetIK = IConsoleManager::Get().RegisterConsoleVariable(TEXT("lyud.Body.FeetIK"), 1,
		TEXT("0: no body plants its feet on the ground by traces (checks: is a pose's foot lifted by what is under it?)"));
	FootAlpha += ((bOnFeet && FeetIK->GetInt() != 0 ? 1.f : 0.f) - FootAlpha) * FMath::Min(1.f, Dt * 5.f);
	FootTraceAge += Dt;
	if (FootAlpha > 0.01f && GetWorld())
	{
		// near the camera (25 m) the feet are traced every frame; further off a few times a second (the smoothing below
		// carries them between), where a foot's few cm can't be told. Near, a body standing still (a crowd at the stalls,
		// people talking, waiting) is traced a few times a second too: its feet only shift their weight over the same
		// ground, and two traces a frame for each of them was most of the feet's cost
		const APlayerCameraManager* Cam = PlayerCamera();
		const bool bNear = !Cam || FVector::DistSquared(Cam->GetCameraLocation(), Pos) < 2500.f * 2500.f;
		const bool bTrace = (bNear && !bStill) || FootTraceAge >= 0.2f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudFeet), false, Mesh->GetOwner());
		if (bTrace)
		{
			FootTraceAge = 0.f;
			if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
			{
				Q.AddIgnoredActor(Player);
			}
		}
		for (int32 S = 0; S < 2; S++)
		{
			if (bTrace)
			{
				const FVector F = Bones.Socket(Mesh, S == 0 ? FLyudBodyBones::FootL : FLyudBodyBones::FootR);
				FHitResult Hit;
				float Off = 0.f;
				FVector N = FVector::UpVector;
				// only the ground itself: from a step's height (not from the knee, where a counter's plinth, a shelf or a
				// till stand) down, and only what stands still (not another person, a cat, a bag on the floor); a hit that
				// isn't something to stand on (a wall, a riser, a counter's side) leaves the foot where the clip has it
				if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(F.X, F.Y, Pos.Z + 30.f), FVector(F.X, F.Y, Pos.Z - 60.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)
					&& !Hit.bStartPenetrating)
				{
					const FVector Nw = C.InverseTransformVectorNoScale(Hit.ImpactNormal).GetSafeNormal();
					if (Nw.Z >= 0.7f)
					{
						Off = FMath::Clamp((float)(Hit.ImpactPoint.Z - Pos.Z), -40.f, 25.f);
						N = Nw;
					}
				}
				FootHitOff[S] = Off;
				FootHitNor[S] = N;
			}
			const float Off = FootHitOff[S];
			const FVector N = FootHitNor[S];
			FootOff[S] += (Off - FootOff[S]) * FMath::Min(1.f, Dt * 12.f);
			FootNor[S] = FMath::Lerp(FootNor[S], N, FMath::Min(1.f, Dt * 8.f)).GetSafeNormal();
			P.FootOffset[S] = FootOff[S] / FMath::Max((float)C.GetScale3D().Z, 0.1f);     // in the (scaled) mesh's own cm
			P.FootNormal[S] = FootNor[S];
		}
	}
	P.FootIKAlpha = FootAlpha;
	// at a computer with the hands on the desk: the surface under each hand
	const bool bDeskHands = PcClip == NamePcType || PcClip == NamePcGame || PcClip == NamePcScroll;
	// (off the computer altogether, standing up: the hands let go of the desk at once, not pulled onto it through the
	// first second of rising)
	HandAlpha += ((bDeskHands ? 1.f : 0.f) - HandAlpha) * FMath::Min(1.f, Dt * (bDeskHands || !PcStyle.IsNone() ? 3.f : 10.f));
	P.bDeskTop[0] = P.bDeskTop[1] = false;
	if (HandAlpha > 0.01f && GetWorld())
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudHands), false, Mesh->GetOwner());
		const FVector Fwd = C.GetRotation().RotateVector(FVector::YAxisVector);            // the mesh faces +Y
		// a body sitting still at its desk: the desk found last time stays where it was (traced again after a while, or
		// when the body or the hand moves on)
		const bool bBodyStill = C.GetLocation().Equals(DeskFrom.GetLocation(), 0.5f) && C.GetRotation().Equals(DeskFrom.GetRotation(), 1e-4f)
			&& C.GetScale3D().Equals(DeskFrom.GetScale3D(), 1e-3f);
		DeskFrom = C;
		for (int32 S = 0; S < 2; S++)
		{
			// where the clip puts the hand (before the IK, the last evaluation), then the desk: right under it, or a little
			// further forward (the chair stands back), its top within a hand's height of the clip's
			const FVector Clip = P.ClipHand[S];
			const FVector H = C.TransformPosition(Clip);
			FVector Off = FVector::ZeroVector;
			DeskAge[S] += Dt;
			if (!Clip.IsNearlyZero() && (!bBodyStill || DeskAge[S] > 0.25f || FVector::DistSquared(H, DeskH[S]) > 2.f * 2.f))
			{
				DeskAge[S] = 0.f;
				DeskH[S] = H;
				bDeskHit[S] = false;
				for (float D = 0.f; D <= 30.f; D += 5.f)
				{
					const FVector At = H + Fwd * D;
					FHitResult Hit;
					if (GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 12.f), At - FVector(0.f, 0.f, 20.f), ECC_Visibility, Q)
						&& Hit.ImpactNormal.Z > 0.8f)
					{
						bDeskHit[S] = true;
						DeskD[S] = D;
						DeskZ[S] = (float)Hit.ImpactPoint.Z;
						break;
					}
				}
			}
			if (!Clip.IsNearlyZero() && bDeskHit[S])
			{
				// the desk's top under (or ahead of) the clip's hand now: the flat desk keeps its height where it was found
				const float D = DeskD[S];
				const FVector At = H + Fwd * D;
				const FVector World(At.X + Fwd.X * (D > 0.f ? 4.f : 0.f), At.Y + Fwd.Y * (D > 0.f ? 4.f : 0.f), DeskZ[S] + 3.f);
				// in the mesh's own (scaled) space: a child's body is a scaled grown-up's
				Off = C.InverseTransformPosition(World) - Clip;
				Off.Z = FMath::Clamp((float)Off.Z, -12.f, 10.f);
				P.DeskTopZ[S] = (float)C.InverseTransformPosition(FVector(World.X, World.Y, DeskZ[S])).Z;
				P.bDeskTop[S] = true;
			}
			HandOff[S] += (Off - HandOff[S]) * FMath::Min(1.f, Dt * 4.f);
			P.HandOffset[S] = HandOff[S];
		}
	}
	P.HandIKAlpha = HandAlpha;
	if (CVarFaceLog.GetValueOnAnyThread() && FMath::FloorToInt(Clock) != FMath::FloorToInt(Clock - Dt))
	{
		UE_LOG(LogTemp, Warning, TEXT("LyudBody %s: hands %.2f (%.1f, %.1f cm), feet %.2f (%.1f, %.1f cm), lean (%.1f, %.1f), breath %.2f x%.2f, clip %s"),
			*GetNameSafe(Mesh->GetSkeletalMeshAsset()), HandAlpha, HandOff[0].Size(), HandOff[1].Size(), FootAlpha, FootOff[0], FootOff[1], Lean.X, Lean.Y, P.Breath, P.BreathDepth,
			*GetNameSafe(CurrentClip()));
	}
}

bool ULyudBodyAnimInstance::UpdateFidget()
{
	using LyudGesture::EFidget;
	// only standing or sitting idle (the stand and sit idle clips): not walking, talking (Talk, SitTalk), reading, eating,
	// at a computer, on a bike, nodding, the arms folded
	static const FName FidgetStandClip(TEXT("A_Human_StandIdle")), FidgetSitClip(TEXT("A_Human_SitIdle")), FidgetSitLoopClip(TEXT("A_Human_Sitting_Idle_Loop"));
	const UAnimSequence* FidgetSeq = CurrentClip();
	const FName FidgetClipName = FidgetSeq ? FidgetSeq->GetFName() : NAME_None;
	const bool bFidgetSeatedClip = FidgetClipName == FidgetSitClip || FidgetClipName == FidgetSitLoopClip;
	const bool bFidgetIdleClip = bFidgetSeatedClip || FidgetClipName == FidgetStandClip;
	// nothing shown on a hand's socket (LyudHandOff's thing held out to the hero after the reach is down, or just taken
	// from him; a manner's prop still shrinking away): a fidget would take that hand to the face or the collar with it
	// (the mesh's attached children only, looked at last: no allocation)
	auto FidgetHandHolds = [this]() -> bool
	{
		static const FName FidgetHandSockets[4] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("middle_01_l"), TEXT("middle_01_r") };
		const USkeletalMeshComponent* FidgetMesh = GetSkelMeshComponent();
		if (!FidgetMesh)
		{
			return false;
		}
		for (const USceneComponent* FidgetChild : FidgetMesh->GetAttachChildren())
		{
			if (!FidgetChild || !FidgetChild->IsVisible())
			{
				continue;
			}
			const FName FidgetSocket = FidgetChild->GetAttachSocketName();
			for (const FName& FidgetHandName : FidgetHandSockets)
			{
				if (FidgetSocket == FidgetHandName)
				{
					return true;
				}
			}
		}
		return false;
	};
	// and nothing else on: no manner's gesture (a manner-holder never fidgets), no feature's hands (a guest's fork, a
	// rider's bars), no leash in the fist, no voice line or chatter, no look given (somebody talked to, listened to,
	// noticed), not asleep, nothing in a hand
	const bool bFidgetFree = CVarLyudFidgets.GetValueOnGameThread() != 0 && !bFidgetsOff && bFidgetIdleClip && !GestureWant.IsActive() && !HandsPosed()
		&& Clock >= FistUntil[0] && Clock >= FistUntil[1] && SpeakStart < 0.f && !bChatter && !bEyesShut
		&& !(bLookExplicit && bCandidate) && !(bAttending && Clock < AttendUntil)
		&& !(FidgetKind != 0 && bFidgetSeated != bFidgetSeatedClip) && !FidgetHandHolds();
	if (FidgetSeed == 0u)
	{
		FidgetSeed = (uint32)GetUniqueID() * 2654435761u ^ 0x9E3779B9u;
		FidgetSeed = FidgetSeed != 0u ? FidgetSeed : 1u;
	}
	// this person's n-th draw, 0..1 (a hash: the same body draws the same, two bodies never in step)
	auto FidgetRoll = [this](uint32 FidgetSalt) -> float
	{
		uint32 FidgetHash = FidgetSeed ^ (FidgetCount * 0x85EBCA6Bu) ^ (FidgetSalt * 0xC2B2AE35u);
		FidgetHash ^= FidgetHash >> 16;
		FidgetHash *= 0x7FEB352Du;
		FidgetHash ^= FidgetHash >> 15;
		FidgetHash *= 0x846CA68Bu;
		FidgetHash ^= FidgetHash >> 16;
		return (float)(FidgetHash & 0xFFFFFFu) / 16777216.f;
	};
	LyudGesture::FFidgetTraits FidgetTraits;
	FidgetTraits.Nerve = FidgetNerve;
	FidgetTraits.Curiosity = FidgetCuriosity;
	FidgetTraits.Tidy = FidgetTidy;
	FidgetTraits.bChild = FidgetBodyScale < 0.8f;
	if (!bFidgetFree)
	{
		// stopped (it eases out as a gesture does); once free again, a few seconds' rest first, not a fidget at once
		FidgetKind = 0;
		if (FidgetNext < Clock + 4.f)
		{
			FidgetNext = Clock + 4.f + 6.f * FidgetRoll(1u);
		}
		return false;
	}
	if (FidgetNext < 0.f)
	{
		// the first one somewhere in a whole gap: bodies that came in together don't start together
		FidgetNext = Clock + 2.f + LyudGesture::FidgetGap(FidgetTraits, FidgetRoll(2u)) * FidgetRoll(3u);
	}
	if (FidgetKind == 0)
	{
		if (Clock < FidgetNext)
		{
			return false;
		}
		const EFidget FidgetPick = LyudGesture::PickFidget(FidgetTraits, bFidgetSeatedClip, FidgetRoll(4u));
		FidgetKind = (uint8)FidgetPick;
		FidgetStart = Clock;
		FidgetLen = LyudGesture::FidgetLength(FidgetPick, FidgetRoll(5u));
		bFidgetSeated = bFidgetSeatedClip;
		if (FidgetKind == 0)
		{
			FidgetNext = Clock + LyudGesture::FidgetGap(FidgetTraits, FidgetRoll(6u));
			FidgetCount++;
			return false;
		}
	}
	const float FidgetT = Clock - FidgetStart;
	if (FidgetT >= FidgetLen)
	{
		FidgetKind = 0;
		FidgetNext = Clock + LyudGesture::FidgetGap(FidgetTraits, FidgetRoll(6u));
		FidgetCount++;
		return false;
	}
	LyudGesture::FBody FidgetBody;
	FidgetBody.bSeated = bFidgetSeated;
	FidgetBody.bLeftHanded = bFidgetLeft;
	FidgetBody.Scale = FidgetBodyScale;
	// a side of its own per fidget (EvalFidget reads the low bits)
	FidgetBody.Seed = FidgetSeed ^ (FidgetCount * 0x9E3779B1u);
	FidgetBody.Seed ^= FidgetBody.Seed >> 13;
	LyudGesture::EvalFidget((EFidget)FidgetKind, FidgetT, FidgetLen, FidgetBody, FidgetPose);
	return true;
}

void ULyudBodyAnimInstance::UpdateGesture(float Dt)
{
	// the weights (a gesture coming in and going) and the back eased toward what is wanted; a hand's goal and the head
	// followed by a stiff spring held under a hand's or a head's pace: the gesture's own quick motion comes through (a
	// clap's hands meet, a wave waves, a nod nods: the old ease, ~0.14 s, left a third of them), while a goal that jumps
	// under a hand already at it is crossed at that pace instead of throwing the arm across
	const float K = FMath::Min(1.f, Dt * 5.f);
	// with no manner's gesture: an idle fidget now and then (UpdateFidget), eased toward as a gesture is
	const FLyudGesturePose& GW = UpdateFidget() ? FidgetPose : GestureWant;
	// the gesture's own pace (FLyudGesturePose::HandPace: a throw's whip ~450 cm/s; at 180 it came through late and short)
	const float HandPace = FMath::Clamp(GW.HandPace, 60.f, 600.f);
	const float TurnPace = 12.f * HandPace / 180.f;
	for (int32 S = 0; S < 2; S++)
	{
		FLyudArmGoal& N = GestureNow.Arm[S];
		const FLyudArmGoal& W = GW.Arm[S];
		if (N.Weight < 0.02f)
		{
			const float Was = N.Weight;
			N = W;
			N.Weight = Was;
			GestureOffVel[S] = FVector::ZeroVector;
		}
		else if (W.Weight > 0.f)
		{
			// between anchors the goal can't be followed: the hand goes back to the clip first
			if (N.Anchor != W.Anchor)
			{
				N.Weight += (0.f - N.Weight) * FMath::Min(1.f, Dt * 8.f);
				GestureOffVel[S] = FVector::ZeroVector;
				continue;
			}
			// 180 cm/s by default: a clap peaks at ~75, a wave at ~80; a 30 cm jump takes ~0.2 s
			N.Offset = BodyAnimFollow(N.Offset, W.Offset, GestureOffVel[S], 0.04f, HandPace, Dt);
			N.Fingers = BodyAnimTurnDir(N.Fingers, W.Fingers, TurnPace, Dt);
			N.Palm = BodyAnimTurnDir(N.Palm, W.Palm, TurnPace, Dt);
			N.Curl += (W.Curl - N.Curl) * FMath::Min(1.f, Dt * 14.f);
		}
		N.Weight += (W.Weight - N.Weight) * K;
	}
	// a nod (~2 Hz, +-10 deg) nearly whole; a head let go by a gesture comes back at no more than 150 deg/s
	GestureNow.HeadPitch = BodyAnimFollow(GestureNow.HeadPitch, GW.HeadPitch, GestureHeadVel[0], 0.06f, 150.f, Dt);
	GestureNow.HeadYaw = BodyAnimFollow(GestureNow.HeadYaw, GW.HeadYaw, GestureHeadVel[1], 0.06f, 150.f, Dt);
	GestureNow.HeadRoll = BodyAnimFollow(GestureNow.HeadRoll, GW.HeadRoll, GestureHeadVel[2], 0.06f, 150.f, Dt);
	GestureNow.SpinePitch += (GW.SpinePitch - GestureNow.SpinePitch) * K;
	GestureNow.SpineRoll += (GW.SpineRoll - GestureNow.SpineRoll) * K;
	GestureNow.Jaw += (GW.Jaw - GestureNow.Jaw) * FMath::Min(1.f, Dt * 8.f);
	GestureNow.bEyesShut = GW.bEyesShut;
	// (the scale only while something is wanted: with nothing, the hands still easing out stay at the size they had; a
	// child's fidget or manner ending into the default pose's 1 moved a hand still at 0.2..0.8 by a third of its reach)
	if (GW.IsActive())
	{
		GestureNow.Scale = GW.Scale;
	}
	// a hand closed round what it holds (HoldInFist) closes and opens over a fraction of a second, not in a frame
	for (int32 S = 0; S < 2; S++)
	{
		FistNow[S] += ((Clock < FistUntil[S] ? 1.f : 0.f) - FistNow[S]) * FMath::Min(1.f, Dt * 6.f);
		GestureNow.Fist[S] = FistNow[S] > 0.01f ? FistNow[S] : 0.f;
	}
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	P.Gesture = GestureNow;
}

void ULyudBodyAnimInstance::UpdateBlink(USkeletalMeshComponent* Mesh)
{
	float V = 0.f;
	if (bEyesShut || GestureNow.bEyesShut || CVarEyesShut.GetValueOnGameThread())
	{
		V = 1.f;
	}
	else
	{
		if (Clock >= BlinkAt)
		{
			BlinkStart = Clock;
			if (CVarFaceLog.GetValueOnAnyThread())
			{
				UE_LOG(LogTemp, Warning, TEXT("LyudFace %s: blink at %.2f s"), *GetNameSafe(Mesh->GetSkeletalMeshAsset()), Clock);
			}
			// now and then a double blink; more often while talking
			bDouble = Rng.FRand() < 0.12f;
			BlinkAt = Clock + (bDouble ? 0.32f : Rng.FRandRange(2.f, 6.f) * (SpeakStart >= 0.f || bChatter ? 0.7f : 1.f));
		}
		// 70 ms closing, 50 ms shut, 110 ms opening
		const float T = Clock - BlinkStart;
		V = T < 0.07f ? T / 0.07f : T < 0.12f ? 1.f : T < 0.23f ? 1.f - (T - 0.12f) / 0.11f : 0.f;
		V = FMath::SmoothStep(0.f, 1.f, V);
	}
	Morph[0] = Morph[1] = V;
}

void ULyudBodyAnimInstance::UpdateLook(USkeletalMeshComponent* Mesh, float Dt)
{
	// where the attention goes: the candidate (the player) for 2-6 s at a time, 3-8 s elsewhere, while they are in
	// front within 70 deg; otherwise an idle look about every 3-8 s
	const FTransform C = Mesh->GetComponentTransform();
	// (the bone's index found once per mesh: by name it was a socket search and a lookup in the mesh's bones for every body every frame)
	const FVector HeadAt = Bones.Socket(Mesh, FLyudBodyBones::Head);
	FVector2D Want = FVector2D::ZeroVector;
	float HeadShare = 0.55f;
	bool bTarget = false;
	// a look somebody asked for (ANpcBody::LookAtPoint: a goodbye to a friend just passed, an answer to a wave, a talk)
	// reaches round to 125 deg, over the shoulder, the back twisting; the camera taken by default only within 70
	const bool bWideFix = (LyudAnimFixBits() & 2) != 0;
	const bool bWide = bLookExplicit && bAttending && Clock < AttendUntil && BikePose.Weight <= 0.f && (bWideAsked || !bWideFix);
	if (bCandidate && !bEyesShut)
	{
		const FVector D = C.InverseTransformVectorNoScale(Candidate - HeadAt);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y));
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(D.Z, FVector2D(D.X, D.Y).Size()));
		if (FMath::Abs(Yaw) < (bWide ? 125.f : 70.f))
		{
			if (Clock >= AttendUntil)
			{
				bAttending = !bAttending;
				AttendUntil = Clock + (bAttending ? Rng.FRandRange(2.f, 6.f) : Rng.FRandRange(3.f, 8.f));
			}
			if (bAttending || SpeakStart >= 0.f)
			{
				Want = FVector2D(Yaw, FMath::Clamp(Pitch, -25.f, 25.f));
				bTarget = true;
			}
		}
	}
	if (!bTarget)
	{
		if (Clock >= WanderAt)
		{
			WanderAt = Clock + Rng.FRandRange(3.f, 8.f);
			Wander = Rng.FRand() < 0.4f ? FVector2D::ZeroVector : FVector2D(Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(-10.f, 6.f));
		}
		Want = bEyesShut ? FVector2D::ZeroVector : Wander;
		HeadShare = 0.35f;
	}
	// small saccades every 0.3-2 s
	if (Clock >= SaccadeAt)
	{
		SaccadeAt = Clock + Rng.FRandRange(0.3f, 2.f);
		Saccade = FVector2D(Rng.FRandRange(-4.f, 4.f), Rng.FRandRange(-2.5f, 2.5f));
	}
	// a wide look past 50 deg off: the back takes a share, up to 45 deg; the head as ever, but past what it and the eyes
	// (35 + 28) reach, round with the rest, up to 60: 125 deg = 45 + 52 + 28
	const float Far = FMath::Abs(Want.X) - 50.f;
	// (on the feet the back turns 20 at most: past that the shoulders faced away from the hips over still legs)
	const float ChestMax = bWideFix && bOnFeet ? 20.f : 45.f;
	const float ChestWant = bTarget && bWide && Far > 0.f ? FMath::Sign(Want.X) * FMath::Min(Far * 0.7f, ChestMax) : 0.f;
	if (LyudMotion::Smooth())
	{
		Chest = LyudMotion::Damp(Chest, ChestWant, ChestVel, 0.35f, Dt);
	}
	else
	{
		Chest += (ChestWant - Chest) * FMath::Min(1.f, Dt * 2.5f);
		ChestVel = 0.f;
	}
	const float Rest = Want.X - Chest;
	const float HeadYawWant = FMath::Sign(Rest) * FMath::Min(FMath::Max(FMath::Min(FMath::Abs(Rest) * HeadShare, 35.f), FMath::Abs(Rest) - 28.f), 60.f);
	const FVector2D HeadWant(HeadYawWant, FMath::Clamp(Want.Y * HeadShare, -12.f, 12.f));
	Head += (HeadWant - Head) * FMath::Min(1.f, Dt * 3.f);
	const FVector2D EyeWant(FMath::Clamp(Want.X - Chest - Head.X + Saccade.X, -28.f, 28.f), FMath::Clamp(Want.Y - Head.Y + Saccade.Y, -14.f, 14.f));
	Eye += (EyeWant - Eye) * FMath::Min(1.f, Dt * 25.f);     // eyes jump, heads follow
	FLyudBodyAnimProxy& P = GetProxyOnGameThread<FLyudBodyAnimProxy>();
	P.HeadYaw = Head.X;
	P.HeadPitch = Head.Y;
	P.ChestYaw = Chest;
	if (!bFace)
	{
		return;
	}
	if (!bEyesMade)
	{
		MakeEyes(Mesh);
	}
	if (EyeMIDs.Num() == 0)
	{
		return;
	}
	// far from the camera the balls go and the sockets fill the openings (lyud.People.EyeDistance); back within it they
	// come back with the gaze written anew. Visibility only on a crossing: a render state change then, never per frame
	const float EyeCm = CVarEyeDistance.GetValueOnGameThread() * 100.f;
	bool bBalls = true;
	if (EyeCm > 0.f)
	{
		if (const APlayerCameraManager* Cam = PlayerCamera())
		{
			// binoculars and the camera's zoom narrow the view: the eyes stay out to that much farther
			const float Zoom = 90.f / FMath::Clamp(Cam->GetFOVAngle(), 5.f, 90.f);
			const float Reach = (bBallsShown ? EyeCm * 1.15f : EyeCm) * Zoom;
			bBalls = FVector::DistSquared(Cam->GetCameraLocation(), HeadAt) < FMath::Square(Reach);
		}
	}
	// a SetVisibility(true, true) on the body (UPeopleLifeSubsystem::ShowPlaced, ABoothOwner::SetAway) shows the attached
	// balls again behind this flag's back: hidden balls found drawn are hidden again (else they'd stay, gaze frozen)
	const bool bStrayBalls = !bBallsShown && Eyeballs.Num() > 0 && IsValid(Eyeballs[0]) && Eyeballs[0]->GetVisibleFlag();
	if (bBalls != bBallsShown || bStrayBalls)
	{
		bBallsShown = bBalls;
		for (int32 K = 0; K < Eyeballs.Num() && K < 2; K++)
		{
			if (IsValid(Eyeballs[K]))
			{
				Eyeballs[K]->SetVisibility(bBalls);
			}
		}
		SentEye = FVector2D(1e6, 1e6);
	}
	if (!bBallsShown)
	{
		return;
	}
	// the gaze in mesh space (+Y forward, +X the character's left), then in each ball's frame (X forward, turned by
	// EyeYaw; Y across, Z up); Eye.X turns toward the character's left
	FVector2D E = Eye;
	if (CVarEyeFix.GetValueOnGameThread())
	{
		E = FVector2D(CVarEyeYaw.GetValueOnGameThread(), CVarEyePitch.GetValueOnGameThread());
	}
	// The eyes ease toward their target and settle there between saccades. Once they are still (well under a visible
	// step: a hundredth of a degree turns a 1 cm eyeball by two microns), the same gaze is not sent to the render thread
	// again, for every person in view.
	if (FMath::Abs(E.X - SentEye.X) < 0.01f && FMath::Abs(E.Y - SentEye.Y) < 0.01f)
	{
		return;
	}
	SentEye = E;
	const float Y = FMath::DegreesToRadians(E.X), Pt = FMath::DegreesToRadians(E.Y);
	const FVector D(FMath::Sin(Y) * FMath::Cos(Pt), FMath::Cos(Y) * FMath::Cos(Pt), FMath::Sin(Pt));
	for (int32 I = 0; I < 2; I++)
	{
		const FRotator R(0.f, 90.f - EyeYaw[I], 0.f);
		const FVector L = R.UnrotateVector(D);
		EyeMIDs[I]->SetVectorParameterValue(NameGaze, FLinearColor(L.X, L.Y, L.Z, 0.f));
	}
}

void ULyudBodyAnimInstance::MakeEyes(USkeletalMeshComponent* Mesh)
{
	// blender/characters/eyes.py -> unreal/scripts/set_eyes.py, in the face's MI (mesh cm): Ball (middle, turn about Z in
	// Blender's sense, the outer end back) and Size (depth, width, height, how much further back the dark socket sits
	// that fills the corners); the ball is the engine sphere stretched, its X looking forward (mesh +Y) before the turn
	bEyesMade = true;
	USkeletalMesh* SK = Mesh->GetSkeletalMeshAsset();
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* EyeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Humans/Materials/M_HumanEyeball.M_HumanEyeball"));
	const int32 HeadBone = SK ? SK->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
	UMaterialInterface* Face = Mesh->GetMaterial(0);
	if (!Sphere || !EyeMat || HeadBone == INDEX_NONE || !Mesh->GetOwner() || !Face)
	{
		return;
	}
	FLinearColor Ball[2], Size[2], Iris(0.05f, 0.03f, 0.02f, 1.f);
	for (int32 S = 0; S < 2; S++)
	{
		if (!Face->GetVectorParameterValue(FHashedMaterialParameterInfo(S ? TEXT("EyeR_Ball") : TEXT("EyeL_Ball")), Ball[S])
			|| !Face->GetVectorParameterValue(FHashedMaterialParameterInfo(S ? TEXT("EyeR_Size") : TEXT("EyeL_Size")), Size[S])
			|| Size[S].R <= 0.f)
		{
			return;                                       // no eyes set (glasses: the painted ones stay)
		}
	}
	Face->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("IrisColor")), Iris);
	const FTransform HeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(SK->GetRefSkeleton(), HeadBone);
	for (int32 K = 0; K < 4; K++)
	{
		const int32 S = K % 2;
		const bool bSocket = K >= 2;
		FVector Dim(Size[S].R, Size[S].G, Size[S].B);
		FVector At(Ball[S].R, Ball[S].G, Ball[S].B);
		if (bSocket)
		{
			At.Y -= Size[S].A;
			Dim = FVector(Dim.X * 0.7f, Dim.Y * 1.2f, Dim.Z * 1.35f);
		}
		// Blender's yaw t about Z (y flipped into UE): forward (sin t, cos t) -> UE yaw 90 - t
		EyeYaw[S] = Ball[S].A;
		const FTransform InMesh(FRotator(0.f, 90.f - Ball[S].A, 0.f), At, Dim / 50.f);
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Mesh->GetOwner());
		C->SetStaticMesh(Sphere);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetReceivesDecals(false);
		// they move with the head every frame: out of the distance fields and Lumen (perf checklist); a few cm, unshadowed
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		// An eyeball is under a pixel well before 60 m (24 m on Low, which scales draw distances by 0.4: a little over a pixel
		// there), the distance the things in a body's hands go at (ANpcBody): past it the two draws of each face are culled,
		// for the whole street of people drawn out to 110 m.
		C->SetCullDistance(6000.f);
		C->SetupAttachment(Mesh, TEXT("head"));
		C->SetRelativeTransform(InMesh.GetRelativeTransform(HeadRef));
		C->RegisterComponent();
		// the body's own instance for this slot, made once: reused when the eyes are made again (the instance initialised
		// anew, a pooled body handed out again), every parameter below set again, the gaze rewritten (SentEye was reset)
		if (EyeMIDSlots.Num() < 4)
		{
			EyeMIDSlots.SetNum(4);
		}
		UMaterialInstanceDynamic* M = EyeMIDSlots[K];
		if (!IsValid(M) || M->Parent != EyeMat)
		{
			M = UMaterialInstanceDynamic::Create(EyeMat, this);
			EyeMIDSlots[K] = M;
		}
		M->SetVectorParameterValue(TEXT("Size"), FLinearColor(Dim.X, Dim.Y, Dim.Z, bSocket ? 1.f : 0.f));
		M->SetVectorParameterValue(TEXT("IrisColor"), Iris);
		M->SetScalarParameterValue(TEXT("IrisR"), 0.49f * Size[S].R);
		M->SetScalarParameterValue(TEXT("PupilR"), 0.18f * Size[S].R);
		C->SetMaterial(0, M);
		Eyeballs.Add(C);
		if (!bSocket)
		{
			EyeMIDs.Add(M);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LyudFace %s: eyeballs (r %.2f, %.2f cm, turned %.0f, %.0f)"), *GetNameSafe(SK), Size[0].R, Size[1].R, Ball[0].A, Ball[1].A);
}

void ULyudBodyAnimInstance::UpdateMouth(USkeletalMeshComponent* Mesh, float Dt)
{
	FVector Want = FVector::ZeroVector;
	if (SpeakStart >= 0.f)
	{
		// on the world's clock (the voice's), not the body's own: an unseen body's Clock stands still
		const UWorld* World = GetWorld();
		const float Frame = (World ? (float)(World->GetTimeSeconds() - SpeakStartWorld) : Clock - SpeakStart) * 30.f;
		if (Frame >= (float)Jaw.Num())
		{
			SpeakStart = -1.f;
		}
		else
		{
			Want = FVector(CurveAt(Jaw, Frame), CurveAt(Funnel, Frame), CurveAt(Smile, Frame));
		}
	}
	else if (bChatter && !bEyesShut)
	{
		// talking without a voice: bursts of syllables (~5 a second) while it's their turn, quiet while the other talks
		if (Clock >= ChatterNext)
		{
			bChatterOn = !bChatterOn;
			ChatterNext = Clock + (bChatterOn ? Rng.FRandRange(1.f, 3.5f) : Rng.FRandRange(0.8f, 3.f));
		}
		if (bChatterOn)
		{
			const float Tc = Clock + MouthPhase;
			const float S = 0.5f + 0.5f * FMath::Sin(Tc * 31.f) * FMath::Sin(Tc * 7.3f + 1.f);
			Want = FVector(0.08f + 0.32f * S, 0.25f * (0.5f + 0.5f * FMath::Sin(Tc * 3.1f)), 0.2f * (0.5f + 0.5f * FMath::Sin(Tc * 4.7f + 2.f)));
		}
	}
	Mouth += (Want - Mouth) * FMath::Min(1.f, Dt * 18.f);
	if (CVarFaceLog.GetValueOnAnyThread() && FMath::FloorToInt(Clock) != FMath::FloorToInt(Clock - Dt))
	{
		UE_LOG(LogTemp, Warning, TEXT("LyudFace %s: jaw %.2f funnel %.2f smile %.2f, eyes (%.1f, %.1f), head (%.1f, %.1f), eyeballs %d"),
			*GetNameSafe(Mesh->GetSkeletalMeshAsset()), Mouth.X, Mouth.Y, Mouth.Z, Eye.X, Eye.Y, Head.X, Head.Y, Eyeballs.Num());
	}
	// a yawn opens the mouth whatever is being said
	Morph[2] = FMath::Max((float)Mouth.X, GestureNow.Jaw);
	Morph[3] = Mouth.Y;
	Morph[4] = Mouth.Z;
	// the brows lift a little on loud syllables
	Morph[5] = FMath::Clamp((Mouth.X - 0.35f) * 1.5f, 0.f, 0.4f);
}

// --- the level's placed people ----------------------------------------------------------------------------

bool ULyudFaceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && World->IsGameWorld();
}

void ULyudFaceSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	int32 N = 0;
	for (TActorIterator<ASkeletalMeshActor> It(&InWorld); It; ++It)
	{
		USkeletalMeshComponent* Mesh = It->GetSkeletalMeshComponent();
		USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset || !Asset->GetSkeleton() || Asset->GetSkeleton()->GetName() != TEXT("SK_Human_Skeleton")
			|| Mesh->GetAnimationMode() != EAnimationMode::AnimationSingleNode)
		{
			continue;
		}
		if (!Cast<UAnimSequence>(Mesh->AnimationData.AnimToPlay))
		{
			continue;
		}
		// hidden (their person away from the station, a stray copy) or off screen, they don't animate: the life's body or
		// nobody shows them meanwhile (ANpcBody does the same); the lips keep the voice's time on the world clock (Speak)
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		// the instance plays AnimationData's clip itself (NativeInitializeAnimation)
		Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Mesh->SetAnimInstanceClass(ULyudBodyAnimInstance::StaticClass());
		N++;
	}
	UE_LOG(LogTemp, Log, TEXT("LyudFace: %d placed people blink, look about and speak"), N);
}

// --- console (tests, unreal/scripts/test_faces.py) ------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GFaceSpeak(TEXT("lyud.Face.Speak"),
	TEXT("lyud.Face.Speak <mesh, e.g. SK_Nao> <line key>: that person's lips play the line's lip-sync (no sound)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 2 || !World)
		{
			return;
		}
		int32 N = 0;
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->GetSkeletalMeshAsset() && It->GetSkeletalMeshAsset()->GetName() == Args[0])
			{
				N += ULyudBodyAnimInstance::SpeakLine(*It, Args[1]) ? 1 : 0;
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("LyudFace: %s speaks %s on %d bodies"), *Args[0], *Args[1], N);
	}));

static FAutoConsoleCommandWithWorldAndArgs GFaceChatter(TEXT("lyud.Face.Chatter"),
	TEXT("lyud.Face.Chatter <0|1>: every body chatters without a voice (tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const bool bOn = Args.Num() > 0 && Args[0] != TEXT("0");
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			if (ULyudBodyAnimInstance* A = It->GetWorld() == World ? Cast<ULyudBodyAnimInstance>(It->GetAnimInstance()) : nullptr)
			{
				A->SetChatter(bOn);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBodyOnFeet(TEXT("lyud.Body.OnFeet"),
	TEXT("lyud.Body.OnFeet <0|1>: every body plants its feet on the ground (tests; ANpcBody sets it by its pose)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const bool bOn = Args.Num() == 0 || Args[0] != TEXT("0");
		for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
		{
			if (ULyudBodyAnimInstance* A = It->GetWorld() == World ? Cast<ULyudBodyAnimInstance>(It->GetAnimInstance()) : nullptr)
			{
				A->SetOnFeet(bOn);
			}
		}
	}));

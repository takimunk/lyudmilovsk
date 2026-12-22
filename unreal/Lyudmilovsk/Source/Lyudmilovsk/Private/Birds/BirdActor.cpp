#include "Birds/BirdActor.h"
#include "LyudMotion.h"

#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Birds/BirdAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Plants/GameCalendar.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace
{
	const TCHAR* BirdActorAllClips[] = { TEXT("Idle"), TEXT("Look"), TEXT("Alert"), TEXT("Hop"), TEXT("Walk"), TEXT("Peck"), TEXT("Eat"), TEXT("Preen"),
		TEXT("Call"), TEXT("Takeoff"), TEXT("Flap"), TEXT("Glide"), TEXT("Bound"), TEXT("Land"), TEXT("Sleep") };
}

namespace BirdActorPlumage
{
	/** A material variant by path (_Female, _Winter, a pigeon morph). Most slot/variant combinations do not exist, and
	 *  each body spawned for a bird coming near asks three times (SetSpecies, BeginPlay, SetSex): every miss was a
	 *  package lookup again. The misses are remembered (game thread only; bounded by species x slots x variants). */
	UMaterialInterface* LoadVariant(const FString& Path)
	{
		static TSet<FString> Missing;
		if (Missing.Contains(Path))
		{
			return nullptr;
		}
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!M)
		{
			Missing.Add(Path);
		}
		return M;
	}
}

ABirdActor::ABirdActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimInstanceClass(UBirdAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	Body->bCastDynamicShadow = true;
	// the outdoor sun and moon light channel 1 only (as the instanced birds have it): without it a bird changes
	// brightness when it switches between instance and body
	Body->LightingChannels.bChannel0 = true;
	Body->LightingChannels.bChannel1 = true;
	// a small animated body out of Lumen and the ray-traced scene (docs/benchmark.md): skinned meshes there get their
	// cards recaptured and their geometry rebuilt every frame, for no bounce light worth having (the instanced birds
	// and the player's own bird body are out already)
	Body->bAffectDynamicIndirectLighting = false;
	Body->bAffectDistanceFieldLighting = false;
	Body->bVisibleInRayTracing = false;
}

void ABirdActor::BeginPlay()
{
	Super::BeginPlay();
	Rng.Initialize(Seed ? Seed : GetUniqueID());
	if (SetSpecies(Species))
	{
		SetState(InitialState, 0.f);
		ApplyPlumage();   // now that the anim instance is up (the streamer length lives there)
	}
}

bool ABirdActor::SetSpecies(FName Id)
{
	const FBirdSpecies* S = UBirdSpeciesLibrary::Find(Id);
	USkeletalMesh* Mesh = bHeroBody ? UBirdSpeciesLibrary::LoadHeroMesh(Id) : nullptr;
	if (!Mesh)
	{
		Mesh = UBirdSpeciesLibrary::LoadSkeletalMesh(Id);
	}
	if (!S || !Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("Bird: no species or mesh for %s"), *Id.ToString());
		return false;
	}
	Species = Id;
	Data = *S;
	Body->SetSkinnedAssetAndUpdate(Mesh);
	Body->SetAnimInstanceClass(UBirdAnimInstance::StaticClass());
	Clips.Reset();
	for (const TCHAR* C : BirdActorAllClips)
	{
		if (UAnimSequence* Seq = UBirdSpeciesLibrary::LoadClip(Id, C))
		{
			Clips.Add(C, Seq);
		}
	}
	ApplyPlumage();
	// the hips' height over the feet in the bind pose: how far a bird afloat sits down to its water line
	{
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const TArray<FTransform>& Pose = Ref.GetRefBonePose();
		FTransform T = FTransform::Identity;
		for (int32 I = Ref.FindBoneIndex(TEXT("thigh_L")); I != INDEX_NONE && Pose.IsValidIndex(I); I = Ref.GetParentIndex(I))
		{
			T = T * Pose[I];
		}
		const float Guess = Data.LengthCm * 0.12f;
		HipCm = T.GetLocation().Z > 0.1 ? FMath::Min((float)T.GetLocation().Z, Data.LengthCm * 0.5f) : Guess;
	}
	HeadBone = Body->GetBoneIndex(TEXT("head"));
	if (UBirdAnimInstance* A = Anim())
	{
		A->FoldSeq = Clip(TEXT("Idle"));
		A->TuckSeq = Clip(TEXT("Glide"));
	}
	if (bFirstPerson)
	{
		SetFirstPerson(true);
	}
	return true;
}

void ABirdActor::SetSex(EBirdSex NewSex)
{
	Sex = NewSex;
	ApplyPlumage();
}

void ABirdActor::ApplyPlumage()
{
	USkinnedAsset* Mesh = Body ? Body->GetSkinnedAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const bool bFemale = Sex == EBirdSex::Female;
	const bool bWinter = Data.InWinterPlumage(UGameCalendar::NowIn(GetWorld()).GetMonth());
	// the most specific material set that exists: FemaleWinter, Female or Winter, else the base
	TArray<FString> Suffixes;
	if (bFemale && Data.bFemalePlumage && bWinter)
	{
		Suffixes.Add(TEXT("_FemaleWinter"));
	}
	if (bFemale && Data.bFemalePlumage)
	{
		Suffixes.Add(TEXT("_Female"));
	}
	if (bWinter)
	{
		Suffixes.Add(TEXT("_Winter"));
	}
	const FString N = Species.ToString();
	const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		UMaterialInterface* Base = Slots[i].MaterialInterface;
		UMaterialInterface* Use = Base;
		for (const FString& Sfx : Suffixes)
		{
			if (!Base)
			{
				break;
			}
			const FString P = FString::Printf(TEXT("/Game/Birds/%s/%s%s.%s%s"), *N, *Base->GetName(), *Sfx, *Base->GetName(), *Sfx);
			if (UMaterialInterface* M = BirdActorPlumage::LoadVariant(P))
			{
				Use = M;
				break;
			}
		}
		Body->SetMaterial(i, Use);
	}
	ApplyMorph();
	Body->SetRelativeScale3D(FVector(bFemale ? Data.FemaleScale : 1.f));
	UE_LOG(LogTemp, Verbose, TEXT("Bird %s: %s, %d material sets tried"), *N, bFemale ? TEXT("female") : TEXT("male"), Suffixes.Num());
	if (UBirdAnimInstance* A = Anim())
	{
		A->StreamerScale = bFemale ? Data.FemaleStreamer : 1.f;
	}
}

UBirdAnimInstance* ABirdActor::Anim() const
{
	return Body ? Cast<UBirdAnimInstance>(Body->GetAnimInstance()) : nullptr;
}

UAnimSequence* ABirdActor::Clip(FName Name) const
{
	const TObjectPtr<UAnimSequence>* P = Clips.Find(Name);
	return P ? P->Get() : nullptr;
}

bool ABirdActor::IsOneShot(EBirdState S)
{
	switch (S)
	{
	case EBirdState::Peck:
	case EBirdState::Eat:
	case EBirdState::Preen:
	case EBirdState::Call:
	case EBirdState::Takeoff:
	case EBirdState::Land:
		return true;
	default:
		return false;
	}
}

void ABirdActor::SetState(EBirdState NewState, float BlendTime)
{
	if (NewState == EBirdState::Eat && State == EBirdState::Eat)
	{
		// still eating (its life said so again: a new act key, a habit's bits): the loop goes on where it is instead of
		// cutting a look up or a glance into a fresh peck
		return;
	}
	if (!IsOneShot(State) && IsOneShot(NewState))
	{
		Resume = State;
	}
	if (NewState == EBirdState::Takeoff)
	{
		Resume = EBirdState::Fly;
	}
	else if (NewState == EBirdState::Land)
	{
		Resume = EBirdState::Perch;
	}
	const bool bEatBegins = NewState == EBirdState::Eat && State != EBirdState::Eat;
	State = NewState;
	StateTime = 0.f;
	LandLeft = -1.f;
	EatPause = 0.f;
	bEatGaze = false;
	if (bEatBegins)
	{
		// onto the palm (after the landing's settle, or from standing): a moment looking down at the seeds before the first
		// peck, not a cut from the landing into pecking
		EatStart(1, FMath::Max(BlendTime, 0.25f));
		return;
	}
	EatBeat = 0;
	StartClip(NewState, BlendTime);
}

void ABirdActor::EatStart(uint8 Beat, float BlendTime)
{
	EatBeat = Beat;
	StateTime = 0.f;
	bEatGaze = Beat >= 2;
	if (Beat == 0)
	{
		// a bout of one to three pecks
		EatPause = 0.f;
		EatPecks = Rng.RandRange(1, 3);
		StartClip(EBirdState::Eat, BlendTime);
		return;
	}
	if (Beat == 1)
	{
		// the head on the seeds (its life looks at the palm), standing
		EatPause = Rng.FRandRange(0.25f, 0.45f);
		StartClip(EBirdState::Perch, BlendTime);
	}
	else if (Beat == 2)
	{
		// head up, ahead (the bird faces the hero): the swallow
		EatPause = Rng.FRandRange(0.35f, 0.65f);
		EatGaze = FVector(35.f, Rng.FRandRange(-6.f, 6.f), 30.f);
		StartClip(EBirdState::Perch, BlendTime);
	}
	else
	{
		// a glance aside, an eye turned to the side
		EatPause = Rng.FRandRange(0.5f, 1.1f);
		EatGaze = FVector(15.f, Rng.FRand() < 0.5f ? 40.f : -40.f, 15.f);
		StartClip(EBirdState::Look, BlendTime);
	}
	LookHold = 0.f;   // the head goes there in a saccade, now
}

void ABirdActor::EatNext()
{
	if (EatBeat == 0 && --EatPecks > 0)
	{
		// the next peck of the bout, from where this one ends
		StateTime = 0.f;
		StartClip(EBirdState::Eat, 0.08f);
	}
	else if (EatBeat == 0)
	{
		EatStart(2, 0.15f);
	}
	else if (EatBeat == 2 && Rng.FRand() < 0.4f)
	{
		EatStart(3, 0.2f);
	}
	else
	{
		LookHold = 0.f;
		EatStart(0, 0.15f);
	}
}

void ABirdActor::LandThen(EBirdState Next)
{
	UBirdAnimInstance* A = Anim();
	// (a one-shot after the settle, a peck, comes round again until its life says otherwise: Resume stays what it is from
	// one one-shot to the next)
	if (State != EBirdState::Land || !A)
	{
		SetState(Next);
		return;
	}
	Resume = Next;
	LandLeft = -1.f;
	const FName Name = UBirdSpeciesLibrary::ClipForState(EBirdState::Land);
	for (FBirdClipLayer& L : A->Layers)
	{
		if (L.Clip == Name && L.Seq)
		{
			// the feet down at least where the clip puts them (0.7 of it), the rest (the settle) in a quarter second at most
			const double Len = FMath::Max(1e-3, (double)L.Seq->GetPlayLength());
			L.Time = FMath::Max(L.Time, 0.7 * Len);
			L.Rate = (float)FMath::Max(1.0, (Len - L.Time) / 0.25);
		}
	}
}

void ABirdActor::Launch(float FromFrac)
{
	SetState(EBirdState::Takeoff, 0.1f);
	UBirdAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	const FName Name = UBirdSpeciesLibrary::ClipForState(EBirdState::Takeoff);
	for (FBirdClipLayer& L : A->Layers)
	{
		if (L.Clip == Name && L.Seq)
		{
			L.Time = FMath::Max(L.Time, (double)FMath::Clamp(FromFrac, 0.f, 0.9f) * L.Seq->GetPlayLength());
		}
	}
}

void ABirdActor::StartClip(EBirdState S, float BlendTime)
{
	UBirdAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	const FName Name = UBirdSpeciesLibrary::ClipForState(S);
	UAnimSequence* Seq = Clip(Name);
	if (!Seq)
	{
		Seq = Clip(TEXT("Idle"));
	}
	float Rate = 1.f;
	if (S == EBirdState::Fly)
	{
		Rate = Data.WingbeatHz;
		FlightPhase = 0.f;
		bFlightBurst = true;
		FlightSegment = 4.f / FMath::Max(Data.WingbeatHz, 1.f);   // a few beats first (0 made the first frame a pause)
	}
	// loops start somewhere random, so a flock doesn't breathe and turn its heads together; a loop still fading out (Look
	// and Alert in turn, a hop and a pause) is taken up where it is: restarted or put somewhere else it jumped
	// (after a Takeoff or a Land the loop starts at its frame 0, where the one-shot ended: Flap's top of the stroke,
	// Idle's plain perched pose; somewhere random it was a 0.12 s blend between two different wing beats)
	const bool bFromStart = bJoinStart;
	bJoinStart = false;
	bool bShowing = false;
	if (!IsOneShot(S) && !bFromStart)
	{
		for (const FBirdClipLayer& L : A->Layers)
		{
			bShowing |= L.Clip == Name && L.Seq == Seq && L.Weight > 0.01f;
		}
	}
	A->Play(Name, Seq, Rate * (IsOneShot(S) ? 1.f : Rng.FRandRange(0.92f, 1.08f)), !IsOneShot(S), BlendTime, !bShowing);
	if (!IsOneShot(S) && !bShowing && !bFromStart)
	{
		for (FBirdClipLayer& L : A->Layers)
		{
			if (L.Clip == Name && Seq)
			{
				L.Time = Rng.FRandRange(0.f, Seq->GetPlayLength());
			}
		}
	}
}

void ABirdActor::SetLookTarget(FVector WorldPoint, bool bActive)
{
	LookWorld = WorldPoint;
	if (bActive && !bLookActive)
	{
		LookHold = 0.f;
	}
	bLookActive = bActive;
}

void ABirdActor::SetFlightInput(float Flap01, float Fold01, float Bank, float Pitch, bool bPlayerControl)
{
	bPlayer = bPlayerControl;
	InFlap = FMath::Clamp(Flap01, 0.f, 1.f);
	InFold = FMath::Clamp(Fold01, 0.f, 1.f);
	InBank = FMath::Clamp(Bank, -1.f, 1.f);
	InPitch = FMath::Clamp(Pitch, -1.f, 1.f);
	if (bPlayer && State != EBirdState::Fly && State != EBirdState::Glide)
	{
		SetState(EBirdState::Fly);
	}
}

void ABirdActor::SetWingPose(float SpreadL, float SpreadR, float StrokeL, float StrokeR, float StrokeAmp, float Flare, float TailFan, float LegsDown)
{
	UBirdAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	FBirdWingPose& W = A->Wings;
	W.SpreadL = FMath::Clamp(SpreadL, 0.f, 1.f);
	W.SpreadR = FMath::Clamp(SpreadR, 0.f, 1.f);
	W.StrokeL = FMath::Frac(StrokeL);
	W.StrokeR = FMath::Frac(StrokeR);
	W.StrokeAmp = FMath::Clamp(StrokeAmp, 0.f, 1.f);
	W.Flare = FMath::Clamp(Flare, 0.f, 1.f);
	W.TailFan = FMath::Clamp(TailFan, -1.f, 1.f);
	W.LegsDown = FMath::Clamp(LegsDown, 0.f, 1.f);
	WingPoseAge = 0.f;
}

void ABirdActor::SetWingLevel(float Level01)
{
	if (UBirdAnimInstance* A = Anim())
	{
		A->Wings.Level = FMath::Clamp(Level01, 0.f, 1.f);
	}
}

void ABirdActor::SetFirstPerson(bool bOn)
{
	bFirstPerson = bOn;
	USkinnedAsset* Mesh = Body ? Body->GetSkinnedAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const int32 Skull = Mesh->GetMaterials().IndexOfByPredicate([](const FSkeletalMaterial& M) { return M.MaterialSlotName.ToString().EndsWith(TEXT("Skull")); });
	if (Skull != INDEX_NONE)
	{
		// sections are per LOD (the hero body has one): every section drawn with the Skull slot
		const FSkeletalMeshRenderData* RD = Mesh->GetResourceForRendering();
		if (RD && RD->LODRenderData.Num() > 0)
		{
			const TArray<FSkelMeshRenderSection>& Sections = RD->LODRenderData[0].RenderSections;
			for (int32 Si = 0; Si < Sections.Num(); Si++)
			{
				if (Sections[Si].MaterialIndex == Skull)
				{
					Body->ShowMaterialSection(Skull, Si, !bOn, 0);
				}
			}
		}
	}
	Body->SetForcedLOD(bOn ? 1 : 0);
	Body->SetBoundsScale(bOn ? 4.f : 1.f);
	Body->bCastHiddenShadow = true;
	if (UBirdAnimInstance* A = Anim())
	{
		A->Wings.SweepDeg = bOn ? ViewSweepDeg : 0.f;
		A->Wings.DroopRad = bOn ? ViewDroopRad : 0.f;
	}
}

void ABirdActor::SetGrip(bool bOn, FVector AxisPoint, FVector Direction, float Radius, float Amount)
{
	bGrip = bOn;
	if (bOn)
	{
		GripAmount = FMath::Clamp(Amount, 0.f, 1.f);
		GripPoint = AxisPoint;
		GripDir = Direction.GetSafeNormal();
		GripRadius = FMath::Max(Radius, 0.05f);
	}
}

FVector ABirdActor::GetBoneWorld(FName Bone) const
{
	return Body && Body->GetBoneIndex(Bone) != INDEX_NONE ? Body->GetBoneLocation(Bone) : FVector::ZeroVector;
}

bool ABirdActor::GetBillHold(FVector& OutAt, FVector& OutAlong) const
{
	static const FName BeakName(TEXT("beak")), JawName(TEXT("jaw")), HeadName(TEXT("head"));
	if (!Body)
	{
		return false;
	}
	const FVector Head = GetBoneWorld(HeadName);
	if (Body->DoesSocketExist(BeakName) && Body->GetBoneIndex(BeakName) == INDEX_NONE)
	{
		const FTransform T = Body->GetSocketTransform(BeakName);
		OutAt = T.GetLocation();
		OutAlong = !Head.IsZero() ? (OutAt - Head).GetSafeNormal() : T.GetUnitAxis(EAxis::X);
		return true;
	}
	const FVector Jaw = GetBoneWorld(JawName);
	if (Jaw.IsZero() || Head.IsZero())
	{
		return false;
	}
	OutAlong = (Jaw - Head).GetSafeNormal();
	OutAt = Jaw + OutAlong * (Data.LengthCm * 0.07f * (float)Body->GetComponentScale().X);
	return true;
}

void ABirdActor::SetViewSweep(float SweepDeg, float DroopRad)
{
	ViewSweepDeg = SweepDeg;
	ViewDroopRad = DroopRad;
	if (UBirdAnimInstance* A = Anim())
	{
		A->Wings.SweepDeg = bFirstPerson ? ViewSweepDeg : 0.f;
		A->Wings.DroopRad = bFirstPerson ? ViewDroopRad : 0.f;
	}
}

void ABirdActor::ApplyMorph()
{
	// the hero pigeon's colour morphs: MI_FeralPigeon_Plumage_Hero_<Morph>, made from the base albedo by make_morphs.py
	if (!bHeroBody || Species != FName(TEXT("FeralPigeon")))
	{
		return;
	}
	USkinnedAsset* Mesh = Body ? Body->GetSkinnedAsset() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const int32 N = UBirdSpeciesLibrary::PigeonMorphCount();
	const int32 Pick = Morph >= 0 ? Morph % FMath::Max(N, 1) : UBirdSpeciesLibrary::PickPigeonMorph(Seed ? Seed : GetUniqueID());
	const FString Suffix = UBirdSpeciesLibrary::PigeonMorphName(Pick);
	const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const UMaterialInterface* Base = Slots[i].MaterialInterface;
		if (!Base || Suffix.IsEmpty() || !(Base->GetName().Contains(TEXT("Plumage")) || Base->GetName().Contains(TEXT("Feathers"))))
		{
			continue;
		}
		const FString P = FString::Printf(TEXT("/Game/Birds/FeralPigeon/%s_%s.%s_%s"), *Base->GetName(), *Suffix, *Base->GetName(), *Suffix);
		if (UMaterialInterface* M = BirdActorPlumage::LoadVariant(P))
		{
			Body->SetMaterial(i, M);
		}
	}
}

FTransform ABirdActor::GetEyeTransform() const
{
	const USkinnedAsset* Mesh = Body ? Body->GetSkinnedAsset() : nullptr;
	const int32 HeadIndex = Mesh ? Mesh->GetRefSkeleton().FindBoneIndex(TEXT("head")) : INDEX_NONE;
	if (HeadIndex == INDEX_NONE)
	{
		return GetActorTransform();
	}
	const FVector L = Body->GetSocketLocation(TEXT("eye_l")), R = Body->GetSocketLocation(TEXT("eye_r"));
	// the head bone's axes as they were in the bind pose (forward +X, up +Z), now
	const FQuat Ref = FAnimationRuntime::GetComponentSpaceTransformRefPose(Mesh->GetRefSkeleton(), HeadIndex).GetRotation();
	const FQuat Head = Body->GetSocketQuaternion(TEXT("head"));
	const FVector Fwd = Head * Ref.Inverse().RotateVector(FVector::XAxisVector);
	const FVector Up = Head * Ref.Inverse().RotateVector(FVector::ZAxisVector);
	return FTransform(FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat(), (L + R) * 0.5f);
}

void ABirdActor::Place(const FVector& Location, float YawDeg, float PitchDeg, bool bAirborne)
{
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	if (!LyudMotion::Smooth() || !bPlaced || Dt <= 0.f || FVector::DistSquared(PlacedAt, Location) > 600.0 * 600.0)
	{
		bPlaced = true;
		PlacedAt = Location;
		ShownYaw = YawDeg;
		ShownPitch = PitchDeg;
		ShownRoll = YawVel = PitchVel = RollVel = 0.f;
		TurnHopT = -1.f;
		SetActorLocationAndRotation(Location, FRotator(PitchDeg, YawDeg, 0.f));
		return;
	}
	const float Speed = (float)FVector::Dist(PlacedAt, Location) / Dt * 0.01f;      // m/s
	PlacedAt = Location;
	// a small bird standing about turns in hops (both feet off, the body round by up to ~100 degrees in each, a beat
	// between), not by spinning on the spot; a walker turns at its own size's pace (a swan's turn is slow), in the air the
	// heading eases a little more
	const bool bHopper = Data.Gait == EBirdGait::Hop || Data.Gait == EBirdGait::Both;
	const bool bStanding = !bAirborne && Speed < 0.05f && (State == EBirdState::Perch || State == EBirdState::Look
		|| State == EBirdState::Alert || State == EBirdState::Peck || State == EBirdState::Eat || State == EBirdState::Call);
	float HopLift = 0.f;
	TurnHopRest -= Dt;
	if (TurnHopT < 0.f && bHopper && bStanding && TurnHopRest <= 0.f && FMath::Abs(FMath::FindDeltaAngleDegrees(ShownYaw, YawDeg)) > 12.f)
	{
		TurnHopT = 0.f;
		TurnHopFrom = ShownYaw;
		TurnHopTo = ShownYaw + FMath::Clamp(FMath::FindDeltaAngleDegrees(ShownYaw, YawDeg), -100.f, 100.f);
		TurnHopLen = 0.1f + 0.0015f * Data.LengthCm;
	}
	if (TurnHopT >= 0.f)
	{
		TurnHopT += Dt;
		const float U = FMath::Min(TurnHopT / TurnHopLen, 1.f);
		ShownYaw = FRotator::NormalizeAxis(TurnHopFrom + (TurnHopTo - TurnHopFrom) * FMath::SmoothStep(0.f, 1.f, U));
		YawVel = 0.f;
		HopLift = HipCm * 0.35f * 4.f * U * (1.f - U) * (float)Body->GetComponentScale().Z;
		if (U >= 1.f || bAirborne)
		{
			TurnHopT = -1.f;
			TurnHopRest = 0.06f + 0.0008f * Data.LengthCm;
		}
	}
	else
	{
		const float Ease = bAirborne ? 0.12f : (bHopper ? 0.07f : 0.07f + 0.002f * FMath::Min(Data.LengthCm, 150.f));
		ShownYaw = FRotator::NormalizeAxis(LyudMotion::DampAngle(ShownYaw, YawDeg, YawVel, Ease, Dt));
	}
	ShownPitch = LyudMotion::Damp(ShownPitch, PitchDeg, PitchVel, 0.15f, Dt);
	// the bank of a coordinated turn (UE: yaw grows turning right, roll is the right wing down), a big bird's less eager
	float Bank = 0.f;
	if (bAirborne)
	{
		Bank = FMath::RadiansToDegrees(FMath::Atan(FMath::Min(Speed, 30.f) * FMath::DegreesToRadians(YawVel) / 9.81f));
		Bank = FMath::Clamp(Bank, -60.f, 60.f);
	}
	ShownRoll = LyudMotion::Damp(ShownRoll, Bank, RollVel, bAirborne ? 0.25f : 0.1f, Dt);
	SetActorLocationAndRotation(Location + FVector(0.0, 0.0, HopLift), FRotator(ShownPitch, ShownYaw, ShownRoll));
}

void ABirdActor::TickFlight(float DeltaSeconds)
{
	UBirdAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	// made once: an FName from a string per flying body per frame is a name-table lookup each
	static const FName FlapName(TEXT("Flap")), GlideName(TEXT("Glide")), BoundName(TEXT("Bound"));
	UAnimSequence* Flap = Clip(FlapName);
	UAnimSequence* Glide = Clip(GlideName);
	UAnimSequence* Bound = Clip(BoundName);
	const float Climb = FMath::Clamp(Velocity.Z / 300.f, -1.f, 1.f);
	if (bPlayer)
	{
		const float Beat = Data.WingbeatHz * (0.7f + 0.5f * InFlap + 0.15f * Climb);
		A->Mix(FlapName, Flap, InFlap * (1.f - InFold), Beat, 0.12f);
		A->Mix(GlideName, Glide, (1.f - InFlap) * (1.f - InFold), 1.f, 0.2f);
		A->Mix(BoundName, Bound, InFold, 1.f, 0.15f);
		A->BankDeg = InBank * 30.f;
		A->TailPitchDeg = -InPitch * 20.f;
		return;
	}
	A->BankDeg = 0.f;
	A->TailPitchDeg = 0.f;
	// slow (just up, braking for a perch, coming to the hand): flying costs most there, so it beats, a little faster;
	// a glide wants speed
	const float SpeedMs = (float)Velocity.Size() * 0.01f;
	const float Slow = FMath::Clamp(1.f - SpeedMs / FMath::Max(Data.CruiseMs * 0.6f, 1.f), 0.f, 1.f);
	const bool bFold = Data.Flight == EBirdFlightStyle::Bounding;
	const float Hz = FMath::Max(Data.WingbeatHz, 1.f);
	// going down steeply a glider stops beating at once (after a beat and a half), not at the end of its burst
	if (bFlightBurst && !bFold && Climb < -0.45f && Slow < 0.3f && FlightPhase > 1.5f / Hz)
	{
		FlightSegment = FlightPhase;
	}
	// the flight style: bursts of beats, then a pause (folded dip or open glide), lengths from the species. Climbing or
	// slow it keeps beating; going down the gliders glide on from one pause to the next, and even the steady flappers
	// (crows, the starling, the swan) set their wings on the way down
	FlightPhase += DeltaSeconds;
	if (FlightPhase >= FlightSegment)
	{
		FlightPhase = 0.f;
		const bool bDown = Climb < -0.3f;
		bool bNext = !bFlightBurst;
		if (Data.Flight == EBirdFlightStyle::Flapping)
		{
			bNext = !bDown || (!bFlightBurst && Rng.FRand() < 0.3f);
		}
		else if (bDown && !bFold)
		{
			bNext = !bFlightBurst && Rng.FRand() < 0.25f;      // now and then a few beats to hold the line
		}
		if (Climb > 0.3f || Slow > 0.5f)
		{
			bNext = true;
		}
		bFlightBurst = bNext;
		auto Beats = [&](int32 Lo, int32 Hi) { return Rng.RandRange(Lo, Hi) / Hz; };
		switch (Data.Flight)
		{
		case EBirdFlightStyle::Bounding: FlightSegment = bFlightBurst ? Beats(3, 7) : Rng.FRandRange(0.2f, 0.4f); break;
		case EBirdFlightStyle::Undulating: FlightSegment = bFlightBurst ? Beats(6, 11) : Rng.FRandRange(0.25f, 0.5f); break;
		case EBirdFlightStyle::Clapping: FlightSegment = bFlightBurst ? Beats(10, 30) : Rng.FRandRange(0.6f, 1.6f); break;
		case EBirdFlightStyle::Soaring: FlightSegment = bFlightBurst ? Beats(3, 7) : Rng.FRandRange(2.f, 5.f); break;
		case EBirdFlightStyle::Flicker: FlightSegment = bFlightBurst ? Beats(4, 9) : Rng.FRandRange(0.6f, 2.f); break;
		default: FlightSegment = bFlightBurst ? Beats(8, 20) : Rng.FRandRange(0.5f, 1.2f); break;
		}
		if (bFlightBurst && bDown)
		{
			FlightSegment = FMath::Min(FlightSegment, 3.f / Hz);
		}
	}
	float Beat = Data.WingbeatHz * (1.f + 0.15f * Climb + 0.15f * Slow);
	if (LyudMotion::Smooth())
	{
		// a beat needs four frames to be seen as a beat: a sparrow's 13 a second drawn 30 times a second is a wing
		// jumping between two or three places at random (and seems to stand or go backward); slower beats read as flight.
		// The wings open into a glide and shut into a bound over about half a beat, a gull's slower than a finch's
		FrameDt += (FMath::Clamp(DeltaSeconds, 1.f / 240.f, 0.1f) - FrameDt) * 0.1f;
		Beat = FMath::Min(Beat, 0.25f / FrameDt);
		const float Half = FMath::Clamp(0.5f / FMath::Max(Data.WingbeatHz, 1.f), 0.06f, 0.3f);
		A->Mix(FlapName, Flap, bFlightBurst ? 1.f : 0.f, Beat, Half);
		A->Mix(GlideName, Glide, !bFlightBurst && !bFold ? 1.f : 0.f, 1.f, Half * 1.3f);
		A->Mix(BoundName, Bound, !bFlightBurst && bFold ? 1.f : 0.f, 1.f, Half);
		return;
	}
	A->Mix(FlapName, Flap, bFlightBurst ? 1.f : 0.f, Beat, 0.08f);
	A->Mix(GlideName, Glide, !bFlightBurst && !bFold ? 1.f : 0.f, 1.f, 0.12f);
	A->Mix(BoundName, Bound, !bFlightBurst && bFold ? 1.f : 0.f, 1.f, 0.06f);
}

void ABirdActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UBirdAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	if (!bPlayer)
	{
		// off screen the pose is not evaluated (OnlyTickPoseWhenRendered), and a body that comes into view is drawn for a
		// frame in the pose it had when it went out (the flap it left in, on a bird now sitting): just outside the view
		// (the camera turning to it) it is posed as if seen
		bool bAtEdge = false;
		if (!IsHidden() && !Body->WasRecentlyRendered(0.1f))
		{
			const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
			if (const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr)
			{
				const FVector To = GetActorLocation() - Cam->GetCameraLocation();
				const double Dist = To.Size();
				const float Half = FMath::DegreesToRadians(FMath::Min(Cam->GetFOVAngle() * 0.5f + 20.f, 89.f));
				bAtEdge = Dist < 50.0 || FVector::DotProduct(To / Dist, Cam->GetCameraRotation().Vector()) > FMath::Cos(Half);
			}
			if (!bAtEdge)
			{
				// far out of view the anim does not update: a clip change made there is done at once (it faded in only once
				// seen), and a one-shot clip runs on, so a peck or a call ends unseen instead of waiting to be looked at
				for (FBirdClipLayer& L : A->Layers)
				{
					L.Weight = L.Target;
					if (!L.bLoop && L.Seq)
					{
						L.Time = FMath::Clamp(L.Time + (double)(DeltaSeconds * L.Rate), 0.0, (double)L.Seq->GetPlayLength());
					}
				}
			}
		}
		const EVisibilityBasedAnimTickOption Want = bAtEdge ? EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones
			: EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		if (Body->VisibilityBasedAnimTickOption != Want)
		{
			Body->VisibilityBasedAnimTickOption = Want;
		}
	}
	StateTime += DeltaSeconds;
	WingPoseAge += DeltaSeconds;
	GroundPhaseAge += DeltaSeconds;
	A->Wings.Weight = FMath::FInterpTo(A->Wings.Weight, WingPoseAge < 0.25f ? 1.f : 0.f, DeltaSeconds, 10.f);
	const float Speed2D = Velocity.Size2D();
	switch (State)
	{
	case EBirdState::Hop:
	case EBirdState::Walk:
	{
		const FName Name = UBirdSpeciesLibrary::ClipForState(State);
		if (State == EBirdState::Hop && GroundPhaseAge < 0.1f && Speed2D > 2.f)
		{
			// its life hops twice a second, lunging and pausing in each: played by speed / stride the clip raced through
			// several hops in the lunge and crawled in the pause (a sparrow's 108 cm/s over a 4 cm stride is 27 clips a
			// second). One clip (one hop) per hop of the body, on its clock
			for (FBirdClipLayer& L : A->Layers)
			{
				if (L.Clip == Name && L.Seq && L.bLoop)
				{
					L.Rate = 0.f;
					L.Time = FMath::Frac(GroundPhase) * (double)L.Seq->GetPlayLength();
				}
			}
		}
		else
		{
			A->SetRate(Name, Data.StrideCm > 0.f ? Speed2D / Data.StrideCm : 1.f);
		}
		break;
	}
	case EBirdState::Fly:
		TickFlight(DeltaSeconds);
		break;
	case EBirdState::Land:
		if (LandLeft >= 0.f)
		{
			// by the distance left, at the bird's own size (a sparrow flares well under a metre out, a swan two metres and
			// more; the sim starts every landing 4 m out): the glide from DStart (clip 0), standing up into the full flare
			// at DFull (0.45), the braking stroke on the clip's own clock but never past the legs reaching forward (0.6)
			// before DTouch, the legs onto the spot exactly as the body gets there (0.7). Played by distance alone the
			// stroke crawled at a quarter speed through the last slow metre; held at 0.6 the bird hangs, legs out, wings
			// up, as a landing bird does. Never backward
			const float BodyM = Data.LengthM();
			const float DFull = FMath::Clamp(0.45f + 1.6f * BodyM, 0.6f, 2.2f);
			const float DStart = FMath::Min(4.f, DFull * 3.2f);
			const float DTouch = FMath::Clamp(0.12f + 0.25f * BodyM, 0.12f, 0.5f);
			constexpr float FlareAt = 0.45f, ReachAt = 0.6f, TouchAt = 0.7f;
			const float D = FMath::Max(LandLeft, 0.f);
			float Lo = 0.f, Hi = 0.f;
			if (D >= DStart)
			{
				Lo = Hi = 0.f;
			}
			else if (D >= DFull)
			{
				Lo = Hi = FlareAt * (DStart - D) / FMath::Max(DStart - DFull, 1e-3f);
			}
			else if (D >= DTouch)
			{
				Lo = FlareAt + (ReachAt - FlareAt) * (DFull - D) / FMath::Max(DFull - DTouch, 1e-3f);
				Hi = ReachAt;
			}
			else
			{
				Lo = Hi = ReachAt + (TouchAt - ReachAt) * (1.f - D / DTouch);
			}
			const FName Name = UBirdSpeciesLibrary::ClipForState(EBirdState::Land);
			for (FBirdClipLayer& L : A->Layers)
			{
				if (L.Clip == Name && L.Seq)
				{
					const double Len = FMath::Max(1e-3, (double)L.Seq->GetPlayLength());
					const double Own = L.Time + DeltaSeconds;
					L.Rate = 0.f;
					L.Time = FMath::Max(L.Time, FMath::Clamp(Own, (double)Lo * Len, (double)Hi * Len));
				}
			}
		}
		break;
	default:
		break;
	}
	if (State == EBirdState::Eat && EatBeat != 0)
	{
		// a beat between the pecks
		EatPause -= DeltaSeconds;
		if (EatPause <= 0.f)
		{
			EatNext();
		}
	}
	else if (State == EBirdState::Eat && A->LeadProgress() >= 0.999f && StateTime > 0.05f)
	{
		// eating goes on as long as its life eats (a new state ends it): a peck leads to the next beat, not the same peck
		// again and again
		EatNext();
	}
	else if (IsOneShot(State) && A->LeadProgress() >= 0.999f && StateTime > 0.05f)
	{
		const EBirdState Done = State;
		bJoinStart = Done == EBirdState::Takeoff || Done == EBirdState::Land;
		SetState(Resume, 0.12f);
		OnActionFinished.Broadcast(this, Done);
	}
	// the head: holds still, then jerks to the target (a bird's head moves in saccades), with a tilt for one eye
	const FTransform CT = Body->GetComponentTransform();
	const bool bEatLook = bEatGaze && State == EBirdState::Eat;
	FVector WantCS = CT.InverseTransformPosition(bEatLook ? GetActorTransform().TransformPositionNoScale(EatGaze) : LookWorld);
	LookHold -= DeltaSeconds;
	const bool bSaccade = bLookActive && LookHold <= 0.f;
	if (!bFirstPerson && !bEatLook && HeadBone != INDEX_NONE && bLookActive)
	{
		// its eyes are on the sides of its head: something it watches a little way off (the hero, a cat, a hawk) it looks
		// at with one eye, the bill turned ~60 degrees off it (a pigeon's 70, a hawk's forward-set eyes 15); only what
		// is close (food on the palm, the ground at its feet) both eyes take in over the bill. Each saccade it may change
		// eyes: the one that needs the head turned least, now and then the other
		const FVector HeadCS = Body->GetBoneTransform(HeadBone, FTransform::Identity).GetLocation();
		const FVector Rel = WantCS - HeadCS;
		const float Near = FMath::Max(30.f, 2.5f * Data.LengthCm) / FMath::Max((float)CT.GetScale3D().X, 0.01f);
		if (Rel.SizeSquared() > Near * Near)
		{
			const float EyeDeg = Data.bPredator ? 15.f : (Data.Flight == EBirdFlightStyle::Clapping ? 70.f : 60.f);
			if (bSaccade)
			{
				const float Bearing = FMath::RadiansToDegrees(FMath::Atan2((float)Rel.Y, (float)Rel.X));
				const float Keep = FMath::Abs(FRotator::NormalizeAxis(Bearing + LookEye * EyeDeg));
				const float Other = FMath::Abs(FRotator::NormalizeAxis(Bearing - LookEye * EyeDeg));
				if (Other + 40.f < Keep || (Other < 120.f && Rng.FRand() < 0.15f))
				{
					LookEye = -LookEye;
				}
			}
			WantCS = HeadCS + FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(LookEye * EyeDeg)).RotateVector(Rel);
		}
	}
	if (bSaccade)
	{
		LookHold = Rng.FRandRange(0.25f, 0.9f);
		LookTilt = Rng.FRandRange(-25.f, 25.f);
		LookShown = LookShown.IsNearlyZero() ? WantCS : LookShown;
	}
	if (bFirstPerson)
	{
		// worn from its own eye the head is the camera: it goes exactly where the player looks, no saccades, no tilt
		LookShown = WantCS;
		LookTilt = 0.f;
	}
	else if (bLookActive)
	{
		LookShown = FMath::VInterpTo(LookShown, WantCS, DeltaSeconds, LookHold > 0.15f ? 18.f : 4.f);
	}
	// asleep or preening the clip has the head: let go of the target over a moment (cut to 0, the head jumped from the
	// thing it watched to the clip's in one frame)
	const bool bClipHead = !bFirstPerson && (State == EBirdState::Sleep || State == EBirdState::Preen);
	LookWeight = FMath::FInterpTo(LookWeight, bLookActive && !bClipHead ? 1.f : 0.f, DeltaSeconds, bFirstPerson ? 20.f : (bClipHead ? 10.f : 6.f));
	A->Look.Target = LookShown;
	A->Look.Weight = LookWeight;
	A->Look.Tilt = LookTilt * LookWeight;
	A->Look.bDirect = bFirstPerson;
	// the toes round the branch (fast: a bird's grip closes as it lands)
	// (let go for a turning hop, closed again as it comes down)
	const bool bHolds = bGrip && TurnHopT < 0.f;
	A->Grip.Weight = FMath::FInterpTo(A->Grip.Weight, bHolds ? GripAmount : 0.f, DeltaSeconds, bHolds ? 14.f : 25.f);
	if (bGrip)
	{
		A->Grip.Centre = CT.InverseTransformPosition(GripPoint);
		A->Grip.Axis = CT.InverseTransformVectorNoScale(GripDir);
		A->Grip.Radius = GripRadius / FMath::Max((float)CT.GetScale3D().X, 0.01f);
	}
	A->Look.NeckLift = bFirstPerson ? NeckLift : 0.f;
	A->Look.NeckReach = CT.InverseTransformVector(NeckReach);
	TickRest(A, DeltaSeconds);
}

void ABirdActor::TickRest(UBirdAnimInstance* A, float DeltaSeconds)
{
	// fluffed and hunched only while it stands about (a hop, a peck, a flight or the preen's own wing work sleek it again);
	// it fluffs up over a couple of seconds and sleeks down a little quicker
	const bool bStands = !bPlayer && (State == EBirdState::Perch || State == EBirdState::Look || State == EBirdState::Alert
		|| State == EBirdState::Sleep || State == EBirdState::Call);
	const float PuffTo = bStands ? PuffWant : 0.f;
	const float DuckTo = bStands && State != EBirdState::Sleep && State != EBirdState::Alert ? DuckWant : 0.f;
	PuffShown = FMath::FInterpConstantTo(PuffShown, PuffTo, DeltaSeconds, PuffTo > PuffShown ? 0.5f : 0.8f);
	DuckShown = FMath::FInterpConstantTo(DuckShown, DuckTo, DeltaSeconds, DuckTo > DuckShown ? 0.7f : 1.2f);
	// afloat: in over half a second (settling on the water after the landing's splash-down), out over 0.6 s as it walks
	// up the shore (the body rising onto its legs instead of popping up a hand's breadth)
	const bool bSwim = !bPlayer && bSwimWant && State != EBirdState::Takeoff && State != EBirdState::Fly && State != EBirdState::Glide;
	SwimShown = FMath::FInterpConstantTo(SwimShown, bSwim ? 1.f : 0.f, DeltaSeconds, bSwim ? 2.f : 1.6f);
	const float Swim = FMath::SmoothStep(0.f, 1.f, SwimShown);
	float Sink = 0.f;
	if (Swim > 1e-3f)
	{
		// the feet paddle faster the faster it goes: the body rises a little on each stroke
		const float Speed = FMath::Min((float)Velocity.Size2D() * 0.01f, 1.5f);   // m/s
		PaddlePhase += DeltaSeconds * (0.45f + 1.4f * Speed);
		PaddlePhase -= FMath::FloorToFloat(PaddlePhase);
		const float Bob = HipCm * (0.025f + 0.05f * FMath::Min(Speed / 0.6f, 1.f)) * FMath::Sin(2.f * PI * PaddlePhase);
		Sink = (HipCm * SwimDepth + Bob) * Swim;
	}
	A->Puff = FMath::SmoothStep(0.f, 1.f, PuffShown);
	A->Duck = FMath::SmoothStep(0.f, 1.f, DuckShown);
	A->Swim = Swim;
	A->Sink = Sink;
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GBirdSpawn(TEXT("Bird.Spawn"),
		TEXT("Bird.Spawn <SpeciesId> [State] [female]: a bird 1.5 m in front of the camera, on the ground (testing)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 1)
			{
				return;
			}
			APlayerController* PC = World->GetFirstPlayerController();
			FVector Loc = FVector::ZeroVector;
			FRotator Rot = FRotator::ZeroRotator;
			if (PC)
			{
				PC->GetPlayerViewPoint(Loc, Rot);
			}
			const FVector At = Loc + FRotator(0.f, Rot.Yaw, 0.f).Vector() * 150.f;
			FActorSpawnParameters P;
			P.bDeferConstruction = true;
			ABirdActor* B = World->SpawnActor<ABirdActor>(ABirdActor::StaticClass(), FTransform(FRotator(0.f, Rot.Yaw + 180.f, 0.f), At), P);
			if (!B)
			{
				return;
			}
			B->Species = FName(*Args[0]);
			if (Args.Num() > 1)
			{
				const int64 V = StaticEnum<EBirdState>()->GetValueByNameString(Args[1]);
				if (V != INDEX_NONE)
				{
					B->InitialState = (EBirdState)V;
				}
			}
			if (Args.Num() > 2 && Args[2].StartsWith(TEXT("f"), ESearchCase::IgnoreCase))
			{
				B->Sex = EBirdSex::Female;
			}
			B->FinishSpawning(B->GetActorTransform());
		}));
}

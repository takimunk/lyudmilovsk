#include "HeroReachComponent.h"
#include "LyudMath.h"
#include "LyudMotion.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HeroAnimInstance.h"
#include "HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"

namespace
{
	/** Where the item rests in the hand in front of the eyes, in the yaw frame (forward, right, up) from the eye, cm. */
	const FVector CarryPos(38.f, 14.f, -17.f);
	// the cargo pocket on the right thigh, outside the oversized overshirt; the hand gets there round the
	// side (PocketWay), not straight down through the clothes
	const FVector PocketPos(-2.f, 33.f, -72.f);
	const FVector PocketWay(14.f, 37.f, -46.f);
	const FVector MouthPos(8.f, 1.5f, -8.5f);
	// a drink's bottle neck at the mouth, in the look's frame (forward, right, up from the eyes along the view): 18 cm from
	// the eye, its glass no nearer than 13 cm in depth. At the lips themselves (MouthPos, in the level frame) the tipped
	// bottle's bottom came within 2.6 cm of the lens with the view pitched 38 degrees down, inside the 4 cm near plane:
	// cut open and see-through (tools/camfeelsim/fpview_sim.py)
	const FVector DrinkNeckPos(15.f, 2.f, -10.5f);
	const FVector NeckUpright = FVector(-0.1f, -0.5f, 0.85f).GetSafeNormal();
	// tipped back toward the mouth and to the left, the bottom up ahead (not up across the lens)
	const FVector NeckTipped = FVector(-0.45f, -0.45f, -0.75f).GetSafeNormal();
	/** The view's pitch while a drink is at the mouth: the head tipped back a little (lyud.Camera.Motion of the way). */
	constexpr float DrinkViewPitch = 8.f;
	/** The share of that tip on the way up with the bottle still upright, and at the sip. */
	constexpr float DrinkLookUpright = 0.6f;

	/** Seconds a hand already up takes to go from one hold (or a hold to a reach) to the next. */
	constexpr float SwitchBlendTime = 0.3f;

	/** Another pose, not the same one set again (the holds are set every frame). S: the component's FHoldSig. */
	template <typename S>
	bool HoldDiffers(const S& A, const FHeroHoldPose& B)
	{
		return FVector::DistSquared(A.Pos, B.Pos) > 4.0 || FVector::DotProduct(A.FingerDir.GetSafeNormal(), B.FingerDir.GetSafeNormal()) < 0.995
			|| FVector::DotProduct(A.PalmNormal.GetSafeNormal(), B.PalmNormal.GetSafeNormal()) < 0.995 || FMath::Abs(A.Curl - B.Curl) > 0.05f
			// the left fist alone (a stunt kite's other handle taken up or let go: the same right-hand pose) is a switch too, or
			// the left fingers snapped shut or open in one frame
			|| FMath::Abs(A.LeftFist - B.LeftFist) > 0.05f;
	}

	template <typename S>
	void TakeSig(S& Out, const FHeroHoldPose& P)
	{
		Out.Pos = P.Pos;
		Out.FingerDir = P.FingerDir;
		Out.PalmNormal = P.PalmNormal;
		Out.Curl = P.Curl;
		Out.LeftFist = P.LeftFist;
	}

	/** A switch is not begun again sooner than this after the last one (it would hold the hand in the old pose). */
	constexpr float MinSwitchInterval = 0.12f;

	/** Seconds after which a named owner's hold that is no longer set again lapses. */
	constexpr float StaleHoldSeconds = 1.f;
}

UHeroReachComponent::UHeroReachComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

UHeroReachComponent* UHeroReachComponent::Get(AHeroCharacter* InHero)
{
	if (!InHero)
	{
		return nullptr;
	}
	UHeroReachComponent* C = InHero->FindReach();
	if (!C)
	{
		C = NewObject<UHeroReachComponent>(InHero, TEXT("HeroReach"));
		C->Hero = InHero;
		C->RegisterComponent();
		// the body is posed after the arm's wish for this frame is set, not from the last frame's (a hand a frame behind
		// what it holds shows its fingers through it)
		if (USkeletalMeshComponent* Body = InHero->GetMesh())
		{
			Body->AddTickPrerequisiteComponent(C);
			for (USceneComponent* Child : Body->GetAttachChildren())
			{
				if (USkeletalMeshComponent* M = Cast<USkeletalMeshComponent>(Child))
				{
					M->AddTickPrerequisiteComponent(C);
				}
			}
		}
	}
	C->Hero = InHero;
	return C;
}

UHeroReachComponent* UHeroReachComponent::GetForPlayer(const UObject* WorldContext)
{
	return Get(Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(WorldContext, 0)));
}

FTransform UHeroReachComponent::YawFrame() const
{
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const float Yaw = PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw;
	// the upright eye point: the reach's own crouch moves the real eyes, and keys placed by them would chase it
	return FTransform(FRotator(0.f, Yaw, 0.f), Hero->StandingEyeLocation());
}

FQuat UHeroReachComponent::HeldRotation(const FReachItem& It, const FVector& NewUp, const FVector& FaceDir) const
{
	FVector Face = FaceDir - NewUp * FVector::DotProduct(FaceDir, NewUp);
	if (Face.SizeSquared() < 1e-4f)
	{
		Face = FVector::CrossProduct(NewUp, FVector::RightVector);
	}
	// the item's own front is its local X; the item stays turned the way it was gripped, only its top changes
	return FRotationMatrix::MakeFromZX(NewUp, Face.GetSafeNormal()).ToQuat();
}

FTransform UHeroReachComponent::LookFrame() const
{
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Look = PC ? PC->GetControlRotation() : Hero->GetActorRotation();
	return FTransform(FRotator(FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -45.f, 20.f), Look.Yaw, 0.f), Hero->StandingEyeLocation());
}

void UHeroReachComponent::EvalKey(const FKey& K, FVector& OutPos, FQuat& OutRot) const
{
	if (!K.bHead)
	{
		OutPos = K.Pos;
		OutRot = K.Rot;
		return;
	}
	const FTransform Frame = K.Look > 0.f ? LookFrame() : YawFrame();
	OutPos = Frame.TransformPosition(K.Pos);
	OutRot = Frame.GetRotation() * K.Rot;
}

UHeroReachComponent::FKey UHeroReachComponent::CarryKey(const FReachItem& It, float Weight) const
{
	FKey K;
	K.bHead = true;
	K.Pos = CarryPos;
	// neck up, the front turned back at the viewer (the yaw frame's -X)
	K.Rot = HeldRotation(It, FVector::UpVector, -FVector::ForwardVector);
	K.Weight = Weight;
	K.Curl = 1.f;
	return K;
}

UHeroReachComponent::FKey UHeroReachComponent::MouthKey(const FReachItem& It, float Tilt, float Weight) const
{
	FKey K;
	K.bHead = true;
	const FVector Neck = FMath::Lerp(NeckUpright, NeckTipped, Tilt).GetSafeNormal();
	K.Pos = DrinkNeckPos - Neck * FMath::Max((It.MouthDistance > 0.f ? It.MouthDistance : It.HalfLength) - 1.f, 0.f);
	K.Rot = HeldRotation(It, Neck, -FVector::ForwardVector);
	K.Weight = Weight;
	K.Curl = 1.f;
	K.Look = FMath::Lerp(DrinkLookUpright, 1.f, Tilt);
	return K;
}

UHeroReachComponent::FKey UHeroReachComponent::PocketKey(const FReachItem& It) const
{
	FKey K = CarryKey(It);
	K.Pos = PocketPos;
	return K;
}

FReachShape UHeroReachComponent::ShapeOf(const FReachItem& It)
{
	if (!It.Shape.IsEmpty())
	{
		return It.Shape;
	}
	FReachShape Out;
	TArray<UPrimitiveComponent*> Comps;
	if (AActor* A = It.Actor.Get())
	{
		A->GetComponents<UPrimitiveComponent>(Comps);
	}
	// 1. the item's own simple collision: spheres, capsules, boxes (a convex hull as its oriented box)
	for (UPrimitiveComponent* C : Comps)
	{
		const UBodySetup* BS = C ? C->GetBodySetup() : nullptr;
		if (!BS || !C->IsVisible())
		{
			continue;
		}
		const FTransform CT = C->GetComponentTransform();
		const FVector S = CT.GetScale3D().GetAbs();
		const FKAggregateGeom& G = BS->AggGeom;
		for (const FKSphereElem& E : G.SphereElems)
		{
			FReachPrim Pr;
			Pr.Kind = FReachPrim::EKind::Sphere;
			Pr.Xf = FTransform(CT.GetRotation(), CT.TransformPosition(E.Center));
			Pr.Radius = E.Radius * S.GetMax();
			Out.Prims.Add(Pr);
		}
		for (const FKSphylElem& E : G.SphylElems)
		{
			FReachPrim Pr;
			Pr.Kind = FReachPrim::EKind::Capsule;
			Pr.Xf = FTransform(CT.GetRotation() * E.Rotation.Quaternion(), CT.TransformPosition(E.Center));
			Pr.Radius = E.Radius * FMath::Max(S.X, S.Y);
			Pr.HalfLength = 0.5f * E.Length * S.Z;
			Out.Prims.Add(Pr);
		}
		for (const FKBoxElem& E : G.BoxElems)
		{
			FReachPrim Pr;
			Pr.Kind = FReachPrim::EKind::Box;
			Pr.Xf = FTransform(CT.GetRotation() * E.Rotation.Quaternion(), CT.TransformPosition(E.Center));
			Pr.Extent = 0.5f * FVector(E.X, E.Y, E.Z) * S;
			Out.Prims.Add(Pr);
		}
		for (const FKConvexElem& E : G.ConvexElems)
		{
			const FTransform ET = E.GetTransform();
			FReachPrim Pr;
			Pr.Kind = FReachPrim::EKind::Box;
			Pr.Xf = FTransform(CT.GetRotation() * ET.GetRotation(), CT.TransformPosition(ET.TransformPosition(E.ElemBox.GetCenter())));
			Pr.Extent = E.ElemBox.GetExtent() * S;
			Out.Prims.Add(Pr);
		}
	}
	if (!Out.IsEmpty())
	{
		return Out;
	}
	// 2. the shape the caller described
	if (It.Radius > 0.f)
	{
		Out.AddCapsule(It.Center, It.Axis, It.HalfLength, It.Radius);
		return Out;
	}
	// 3. the visible parts' own (local, oriented) bounds
	for (UPrimitiveComponent* C : Comps)
	{
		if (!C || !C->IsVisible())
		{
			continue;
		}
		const FTransform CT = C->GetComponentTransform();
		const FBox L = C->CalcBounds(FTransform::Identity).GetBox();
		FReachPrim Pr;
		Pr.Kind = FReachPrim::EKind::Box;
		Pr.Xf = FTransform(CT.GetRotation(), CT.TransformPosition(L.GetCenter()));
		Pr.Extent = L.GetExtent() * CT.GetScale3D().GetAbs();
		Out.Prims.Add(Pr);
	}
	if (Out.IsEmpty())
	{
		Out.AddCapsule(It.Center, It.Axis, 0.f, 4.f);
	}
	return Out;
}

void UHeroReachComponent::PlanGrip(const FReachItem& It)
{
	const FVector Z = FVector::UpVector;
	FVector H = (It.Center - Hero->GetActorLocation()).GetSafeNormal2D();
	if (H.IsNearlyZero())
	{
		H = Hero->GetActorForwardVector();
	}
	const FVector R = FVector::CrossProduct(Z, H);   // the hero's right when facing the item
	const FTransform Frame(Item0Rot, It.Center);
	const FReachShape World = LocalShape.Transformed(Frame);
	const FBox B = World.Bounds();
	const FVector Ext = B.GetExtent();
	// tall things (a bottle, a can) are taken from the right side, palm toward them; low or flat ones
	// (an apple, a book, a box) from above, palm down. Either way the palm goes onto the real surface.
	const bool bSide = Ext.Z > 1.25f * FMath::Max(Ext.X, Ext.Y);
	const FVector Approach = bSide ? R : Z;
	FVector Hit;
	if (!World.Trace(It.Center + Approach * 60.f, It.Center, Hit))
	{
		Hit = It.Center + Approach * FMath::Max(It.Radius, 3.f);
	}
	const FVector Out = World.Normal(Hit);
	const FVector Pn = -Out;
	FVector Fd = H;
	if (!bSide)
	{
		// fingers across a long item (a book, a stick), along the approach for a round one
		const FVector Long = Ext.X > 1.3f * Ext.Y ? FVector::XAxisVector : Ext.Y > 1.3f * Ext.X ? FVector::YAxisVector : FVector::ZeroVector;
		if (!Long.IsZero())
		{
			Fd = FVector::CrossProduct(Long, Z).GetSafeNormal();
			if (FVector::DotProduct(Fd, H) < 0.f)
			{
				Fd = -Fd;
			}
		}
	}
	Fd = (Fd - Pn * FVector::DotProduct(Fd, Pn)).GetSafeNormal(UE_SMALL_NUMBER, H);
	// the palm frame's point sits on the item's surface; the hand's own skin is kept outside by HandReach.
	// From above, the palm lies a little behind the centre so the fingers wrap over it.
	FVector Palm = Hit + Out * 0.8f;
	if (!bSide)
	{
		Palm -= Fd * (0.3f * FMath::Min(Ext.X, Ext.Y));
	}
	Grip.PalmLocal = Frame.InverseTransformPosition(Palm);
	Grip.FingerLocal = Frame.InverseTransformVectorNoScale(Fd);
	Grip.NormalLocal = Frame.InverseTransformVectorNoScale(Pn);
}

void UHeroReachComponent::Begin(const FReachItem& It, bool bFromPocket)
{
	Item = It;
	Item0Rot = FRotationMatrix::MakeFromZX(It.Axis.GetSafeNormal(), It.Front).ToQuat();
	LocalShape = ShapeOf(It).Transformed(FTransform(Item0Rot, It.Center).Inverse());
	PlanGrip(It);
	// something low (a vending machine's tray, an apple in the grass): the hero goes down on his haunches for it instead of
	// folding over it, which put the upper arm and the sleeve in front of the eyes
	const float Floor = Hero->GetActorLocation().Z - Hero->GetSimpleCollisionHalfHeight();
	Hero->SetReachCrouch(FMath::GetMappedRangeValueClamped(FVector2f(70.f, 35.f), FVector2f(0.f, 1.f), float(It.Center.Z - Floor)));
	Steps.Reset();
	Current = 0;
	StepTime = 0.f;
	MouthStep = INDEX_NONE;
	SipStep = INDEX_NONE;
	bCut = false;
	bDrinkLift = false;
	bPocketItem = bFromPocket;
	// the hand leaves the hold it was in for the reach smoothly (it dropped to the animation's in one frame) ...
	StartSwitchBlend();
	// ... and the hold blends back in after the move
	HoldW = 0.f;
	From = FKey();
	From.Weight = 0.f;
	if (!bLocked)
	{
		if (APlayerController* PC = Cast<APlayerController>(Hero->GetController()))
		{
			PC->SetIgnoreLookInput(true);
			PC->SetIgnoreMoveInput(true);
			LockedPC = PC;
			bLocked = true;
		}
	}
}

bool UHeroReachComponent::Pick(const FReachItem& It, TFunction<void()> OnHeld)
{
	// (not with the hand on the bars, a rung or in the water: their arm poses win over a reach, the thing rode on the bar)
	if (!Hero || IsBusy() || !It.Actor.IsValid() || Hero->IsHandTaken())
	{
		return false;
	}
	Begin(It, false);
	FKey Reach;
	Reach.Pos = It.Center;
	Reach.Rot = Item0Rot;
	Reach.Curl = 0.05f;
	{
		FStep S; S.Duration = 0.8f; S.Target = Reach; S.Target.HandBack = 11.f; S.bAimCamera = true;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.4f; S.Target = Reach; S.bAimCamera = true;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.35f; S.Target = Reach; S.Target.Curl = 1.f; S.bAimCamera = true;
		S.OnEnd = [this] { AttachHeld(); };
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.8f; S.Target = CarryKey(It);
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.3f; S.Target = CarryKey(It);
		S.OnEnd = OnHeld;
		Steps.Add(S);
	}
	return true;
}

bool UHeroReachComponent::Take(const FReachItem& It, TFunction<void()> OnStowed)
{
	return Pick(It, [this, OnStowed] { Stow(OnStowed); });
}

void UHeroReachComponent::Stow(TFunction<void()> OnStowed)
{
	const FReachItem It = Item;
	{
		FStep S; S.Duration = 0.3f; S.Target = PocketKey(It); S.Target.Pos = PocketWay;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.35f; S.Target = PocketKey(It);
		S.OnEnd = [this]
		{
			if (AActor* A = Held.Get())
			{
				A->Destroy();
			}
			Held.Reset();
		};
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.5f; S.Target = PocketKey(It); S.Target.Weight = 0.f; S.Target.Curl = 0.f;
		S.OnEnd = OnStowed;
		Steps.Add(S);
	}
}

bool UHeroReachComponent::Drink(const FReachItem& It, float Seconds, TFunction<void(float)> OnLevel, TFunction<void()> OnDone)
{
	// (not with the hand on the bars, a rung or in the water: their arm poses win over a reach, the thing rode on the bar)
	if (!Hero || IsBusy() || !It.Actor.IsValid() || Hero->IsHandTaken())
	{
		return false;
	}
	Begin(It, true);
	// the head tips up to drink from where the look was, and back down to it (the look is locked while the hand moves)
	if (const APlayerController* PC = LockedPC.Get())
	{
		bDrinkLift = true;
		DrinkPitch0 = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
	}
	FKey Reach;
	Reach.Pos = It.Center;
	Reach.Rot = Item0Rot;
	Reach.Curl = 0.05f;
	{
		FStep S; S.Duration = 0.55f; S.Target = Reach; S.Target.HandBack = 8.f;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.25f; S.Target = Reach;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.25f; S.Target = Reach; S.Target.Curl = 1.f;
		S.OnEnd = [this] { AttachHeld(); };
		Steps.Add(S);
	}
	MouthStep = Steps.Num();
	{
		FStep S; S.Duration = 0.75f; S.Target = MouthKey(It, 0.f);
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.9f; S.Target = MouthKey(It, 1.f);
		Steps.Add(S);
	}
	SipStep = Steps.Num();
	{
		FStep S; S.Duration = FMath::Max(Seconds, 0.5f); S.Target = MouthKey(It, 1.f);
		S.OnProgress = [OnLevel](float T) { if (OnLevel) { OnLevel(1.f - T); } };
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.7f; S.Target = MouthKey(It, 0.f);
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.6f; S.Target = CarryKey(It);
		S.OnEnd = OnDone;
		Steps.Add(S);
	}
	return true;
}

bool UHeroReachComponent::CutShort()
{
	if (!CanCutShort())
	{
		return false;
	}
	bCut = true;
	if (Current == SipStep)
	{
		// at the lips: this swallow is the last, the level stays where it is and the bottle tips back down
		FStep& Sip = Steps[SipStep];
		Sip.OnProgress = nullptr;
		Sip.Duration = FMath::Min(Sip.Duration, StepTime + 0.15f);
		return true;
	}
	// on the way: the fingers still close on it (the reach and the grip run as they were), then every move up to the mouth
	// and back goes to the carry instead, the first of them eased over half a second and the rest standing still
	const FKey Carry = CarryKey(Item);
	bool bFirst = true;
	for (int32 I = FMath::Max(Current + 1, MouthStep); I <= SipStep + 1; ++I)
	{
		FStep& S = Steps[I];
		S.Target = Carry;
		S.Duration = bFirst ? 0.5f : 0.05f;
		S.OnProgress = nullptr;
		bFirst = false;
	}
	return true;
}

bool UHeroReachComponent::Eat(const FReachItem& It, int32 Bites, TFunction<void(float)> OnBite, TFunction<void()> OnDone)
{
	// (not with the hand on the bars, a rung or in the water: their arm poses win over a reach, the thing rode on the bar)
	if (!Hero || IsBusy() || !It.Actor.IsValid() || Hero->IsHandTaken())
	{
		return false;
	}
	Begin(It, true);
	FKey Reach;
	Reach.Pos = It.Center;
	Reach.Rot = Item0Rot;
	Reach.Curl = 0.05f;
	{
		FStep S; S.Duration = 0.55f; S.Target = Reach; S.Target.HandBack = 8.f;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.25f; S.Target = Reach;
		Steps.Add(S);
	}
	{
		FStep S; S.Duration = 0.25f; S.Target = Reach; S.Target.Curl = 1.f;
		S.OnEnd = [this] { AttachHeld(); };
		Steps.Add(S);
	}
	FKey Near = MouthKey(It, 0.f);
	// (a bite is at the lips, in the level frame, the head kept as it is)
	Near.Look = 0.f;
	Near.Pos = MouthPos + FVector(5.f, 0.f, -3.f);
	Near.Rot = HeldRotation(It, FVector(0.f, -0.3f, 0.95f).GetSafeNormal(), -FVector::ForwardVector);
	FKey At = Near;
	At.Pos = MouthPos + FVector(0.f, 0.f, -1.f);
	{
		FStep S; S.Duration = 0.7f; S.Target = Near;
		Steps.Add(S);
	}
	for (int32 B = 0; B < FMath::Max(Bites, 1); ++B)
	{
		{ FStep S; S.Duration = 0.3f; S.Target = At; Steps.Add(S); }
		{
			FStep S; S.Duration = 0.4f; S.Target = Near;
			const float Left = 1.f - float(B + 1) / FMath::Max(Bites, 1);
			S.OnStart = [OnBite, Left] { if (OnBite) { OnBite(Left); } };
			Steps.Add(S);
		}
	}
	{
		FStep S; S.Duration = 0.6f; S.Target = CarryKey(It);
		S.OnEnd = OnDone;
		Steps.Add(S);
	}
	return true;
}

void UHeroReachComponent::AttachHeld()
{
	AActor* A = Item.Actor.Get();
	USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr;
	if (A && Body)
	{
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		{
			Prim->SetSimulatePhysics(false);
			Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		A->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
		// lit as the hand is: the sky sets the hero's channels only when he goes in or out, so a thing taken outdoors stayed
		// on channel 0 and missed the sun (dark in a sunlit hand)
		TInlineComponentArray<UPrimitiveComponent*> Prims(A);
		for (UPrimitiveComponent* P : Prims)
		{
			P->SetLightingChannels(Body->LightingChannels.bChannel0, Body->LightingChannels.bChannel1, Body->LightingChannels.bChannel2);
		}
		// out of the pocket: drawn from the moment the fingers have it, at the hip, already in the hand and lit as the hand is
		// (shown as it was made it stood unheld beside the hip, the cap in the corner of a view pitched down, dark on the
		// outdoor lighting channel indoors, until the hand got there a second later)
		if (bPocketItem && A->IsHidden())
		{
			A->SetActorHiddenInGame(false);
		}
		Held = A;
		// up again with it in the hand
		Hero->SetReachCrouch(0.f);
	}
}

void UHeroReachComponent::Drop()
{
	if (AActor* A = Held.Get())
	{
		A->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		{
			Prim->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Prim->SetSimulatePhysics(true);
		}
	}
	Held.Reset();
}

void UHeroReachComponent::Finish()
{
	Steps.Reset();
	Current = 0;
	Pose = FHeroReachPose();
	SwitchW = 0.f;
	PushPose();
	Hero->SetReachCrouch(0.f);
	if (bLocked)
	{
		// the controller that was locked, whoever it drives now (the locks are counted: one left behind is never given back)
		if (APlayerController* PC = LockedPC.Get())
		{
			PC->SetIgnoreLookInput(false);
			PC->SetIgnoreMoveInput(false);
		}
		LockedPC.Reset();
		bLocked = false;
	}
}

void UHeroReachComponent::PushPose()
{
	if (!Hero)
	{
		return;
	}
	USkeletalMeshComponent* Body = Hero->GetMesh();
	TArray<USkeletalMeshComponent*, TInlineAllocator<2>> Meshes;
	Meshes.Add(Body);
	for (USceneComponent* Child : Body->GetAttachChildren())
	{
		if (USkeletalMeshComponent* M = Cast<USkeletalMeshComponent>(Child))
		{
			Meshes.Add(M);
		}
	}
	for (USkeletalMeshComponent* M : Meshes)
	{
		if (UHeroAnimInstance* Anim = Cast<UHeroAnimInstance>(M->GetAnimInstance()))
		{
			Anim->Reach = Pose;
		}
	}
}

void UHeroReachComponent::SetHold(const FHeroHoldPose& InHold, const UObject* InOwner, EHeroHoldPriority InPriority)
{
	// one owner's hold per frame: a lower priority than what was already set this frame waits (its owner sees HoldTakenByOther);
	// whether the hand switches is decided once a frame in TickHold, against the pose it was last sent to
	if (bHoldSetNow && InPriority < HoldPriority)
	{
		return;
	}
	Hold = InHold;
	HoldOwner = InOwner;
	HoldPriority = InPriority;
	bHoldSetNow = true;
	bHold = true;
	HoldIdle = 0.f;
}

void UHeroReachComponent::ClearHold(const UObject* InOwner)
{
	if (!InOwner || InOwner == HoldOwner)
	{
		bHold = false;
		HoldOwner = nullptr;
		bHoldSetNow = false;
	}
}

void UHeroReachComponent::SetOverrideHold(const FHeroHoldPose& InHold, const UObject* InOwner, EHeroHoldPriority InPriority)
{
	if (bOverrideSetNow && InPriority < OverridePriority)
	{
		return;
	}
	Override = InHold;
	OverrideOwner = InOwner;
	OverridePriority = InPriority;
	bOverrideSetNow = true;
	bOverride = true;
	OverrideIdle = 0.f;
}

void UHeroReachComponent::ClearOverrideHold(const UObject* InOwner)
{
	if (bOverride && (!InOwner || InOwner == OverrideOwner))
	{
		bOverride = false;
		OverrideOwner = nullptr;
		bOverrideSetNow = false;
		bOverrideCleared = true;
	}
}

void UHeroReachComponent::SetLeftHold(const FHeroHoldPose& InHold, const UObject* InOwner)
{
	if (bLeftHold && LeftOwner != InOwner && LeftIdle <= 0.f)
	{
		return;      // another owner's this frame
	}
	// (the shape too: the left fingers close on it; its few primitives are inline, nothing is allocated)
	LeftHold.Pos = InHold.Pos;
	LeftHold.FingerDir = InHold.FingerDir;
	LeftHold.PalmNormal = InHold.PalmNormal;
	LeftHold.Curl = InHold.Curl;
	LeftHold.PitchFollow = InHold.PitchFollow;
	LeftHold.BlendTime = InHold.BlendTime;
	LeftHold.Shape = InHold.Shape;
	LeftOwner = InOwner;
	bLeftHold = true;
	LeftIdle = 0.f;
}

void UHeroReachComponent::ClearLeftHold(const UObject* InOwner)
{
	if (!InOwner || InOwner == LeftOwner)
	{
		bLeftHold = false;
		LeftOwner = nullptr;
	}
}

void UHeroReachComponent::TickLeft(float DeltaTime)
{
	LeftIdle += DeltaTime;
	if (bLeftHold && LeftOwner && LeftIdle > StaleHoldSeconds)
	{
		ClearLeftHold(LeftOwner);
	}
	const float Rate = DeltaTime / FMath::Max(LeftHold.BlendTime, 0.05f);
	LeftW = FMath::Clamp(LeftW + (bLeftHold ? Rate : -Rate), 0.f, 1.f);
	if (LeftW <= 0.f)
	{
		return;
	}
	// exactly in the look's frame (as an override: the lighter meets the cigarette's tip however the view turns)
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Look = PC ? PC->GetControlRotation() : Hero->GetActorRotation();
	const float Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -45.f, 20.f) * LeftHold.PitchFollow;
	const FTransform Frame(FRotator(Pitch, Look.Yaw, 0.f), Hero->EyeLocation());
	LeftPalmW = Frame.TransformPosition(LeftHold.Pos);
	LeftFingerW = Frame.TransformVectorNoScale(LeftHold.FingerDir).GetSafeNormal();
	LeftNormalW = Frame.TransformVectorNoScale(LeftHold.PalmNormal).GetSafeNormal();
	LeftFingerW = (LeftFingerW - LeftNormalW * FVector::DotProduct(LeftFingerW, LeftNormalW)).GetSafeNormal();
}

void UHeroReachComponent::WriteLeft()
{
	if (LeftW <= 0.f)
	{
		Pose.LeftWeight = 0.f;
		Pose.LeftCurl = 0.f;
		Pose.bHasLeftShape = false;
		return;
	}
	const FTransform ToMesh = Hero->GetMesh()->GetComponentTransform().Inverse();
	const float W = FMath::SmoothStep(0.f, 1.f, LeftW);
	Pose.LeftWeight = W;
	Pose.LeftPalm = ToMesh.TransformPosition(LeftPalmW);
	Pose.LeftFingerDir = ToMesh.TransformVectorNoScale(LeftFingerW).GetSafeNormal();
	Pose.LeftPalmNormal = ToMesh.TransformVectorNoScale(LeftNormalW).GetSafeNormal();
	// with a shape the fingers close on it (ApplyLeftArm), each stopping on its surface, closing as the hand comes up (W);
	// without one they fold into the fist by Curl as before
	Pose.bHasLeftShape = !LeftHold.Shape.IsEmpty();
	if (Pose.bHasLeftShape)
	{
		const FTransform LeftPalmFrame(FRotationMatrix::MakeFromXZ(LeftFingerW, LeftNormalW).ToQuat(), LeftPalmW);
		Pose.LeftShape = LeftHold.Shape.Transformed(LeftPalmFrame).Transformed(ToMesh);
		Pose.LeftCurl = LeftHold.Curl * W;
	}
	else
	{
		Pose.LeftShape.Prims.Reset();
		Pose.LeftCurl = 0.f;
		Pose.LeftFist = FMath::Max(Pose.LeftFist, LeftHold.Curl * W);
	}
}

void UHeroReachComponent::StartSwitchBlend()
{
	if (Pose.IsActive())
	{
		SwitchFrom = Pose;
		SwitchW = 1.f;
		SinceSwitch = 0.f;
	}
}

void UHeroReachComponent::ApplySwitchBlend(float DeltaTime)
{
	if (SwitchW <= 0.f)
	{
		return;
	}
	SwitchW = FMath::Max(0.f, SwitchW - DeltaTime / SwitchBlendTime);
	const float Old = 1.f - LyudMath::Ease(1.f - SwitchW);
	if (Old <= 0.f)
	{
		return;
	}
	const FQuat QNew = FRotationMatrix::MakeFromXZ(Pose.FingerDir, Pose.PalmNormal).ToQuat();
	const FQuat QOld = FRotationMatrix::MakeFromXZ(SwitchFrom.FingerDir, SwitchFrom.PalmNormal).ToQuat();
	const FQuat Q = FQuat::Slerp(QNew, QOld, Old).GetNormalized();
	Pose.Palm = FMath::Lerp(Pose.Palm, SwitchFrom.Palm, Old);
	Pose.FingerDir = Q.GetAxisX();
	Pose.PalmNormal = Q.GetAxisZ();
	Pose.Curl = FMath::Lerp(Pose.Curl, SwitchFrom.Curl, Old);
	Pose.Weight = FMath::Lerp(Pose.Weight, SwitchFrom.Weight, Old);
	Pose.PostureWeight = FMath::Lerp(Pose.PostureWeight, SwitchFrom.PostureWeight, Old);
	Pose.LeftFist = FMath::Lerp(Pose.LeftFist, SwitchFrom.LeftFist, Old);
	if (Pose.OuterCurl >= 0.f || SwitchFrom.OuterCurl >= 0.f)
	{
		const float OuterNew = Pose.OuterCurl >= 0.f ? Pose.OuterCurl : Pose.Curl;
		const float OuterOld = SwitchFrom.OuterCurl >= 0.f ? SwitchFrom.OuterCurl : SwitchFrom.Curl;
		Pose.OuterCurl = FMath::Lerp(OuterNew, OuterOld, Old);
	}
}

void UHeroReachComponent::TickHold(float DeltaTime)
{
	TickLeft(DeltaTime);
	// an override (the diary in the hand) wins over the ordinary hold while it lasts; with neither set the hand fades out of
	// the one it was in (the override's pose, not the ordinary hold's stale one: a thing put away jumped there first)
	const bool bWantOverride = bOverride || (!bHold && bShowOverride);
	bool bSwitch = false;
	if (bWantOverride != bShowOverride)
	{
		bSwitch = true;
		bShowOverride = bWantOverride;
	}
	const FHeroHoldPose& H = bShowOverride ? Override : Hold;
	// the hand goes to another pose only when what it is sent to changes: the ordinary hold's pose (the feed bag carried, then
	// the palm held out), or the override handed to another owner or set again after a clear while still up in it (the
	// override itself moves every frame, exactly where its owner puts the thing). Never again toward the pose it already
	// blends to, and not sooner than MinSwitchInterval after the last switch.
	const UObject* const ShowOwner = bShowOverride ? OverrideOwner : HoldOwner;
	if (bHold || bOverride)
	{
		if (!bSwitch && bShownValid && HoldDiffers(ShownSig, H))
		{
			bSwitch = bShowOverride ? (ShowOwner != ShownOwner || bOverrideCleared) : true;
		}
		if (bSwitch && HoldW > 0.f && SinceSwitch >= MinSwitchInterval)
		{
			StartSwitchBlend();
		}
		TakeSig(ShownSig, H);
		ShownOwner = ShowOwner;
		bShownValid = true;
	}
	bOverrideCleared = false;
	const float Rate = DeltaTime / FMath::Max(H.BlendTime, 0.05f);
	const float Was = HoldW;
	HoldW = FMath::Clamp(HoldW + (bHold || bOverride ? Rate : -Rate), 0.f, 1.f);
	if (HoldW <= 0.f)
	{
		// (the left hand may still be up in a hold of its own, or just let go of it)
		if (Was > 0.f || LeftW > 0.f || Pose.LeftWeight > 0.f)
		{
			Pose = FHeroReachPose();
			WriteLeft();
			PushPose();
		}
		SwitchW = 0.f;
		HoldEye = FVector::ZeroVector;
		HoldLookValid = false;
		bShownValid = false;
		ShownOwner = nullptr;
		return;
	}
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Look = PC ? PC->GetControlRotation() : Hero->GetActorRotation();
	const float Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -45.f, 20.f) * H.PitchFollow;
	// the eyes bob with the walk; the hand follows them softly, as an arm held out does
	// (relative to the body: the arm keeps up with a walk or a run, only the head's bob is smoothed)
	const FTransform Self = Hero->GetActorTransform();
	const FVector EyeLocal = Self.InverseTransformPositionNoScale(Hero->EyeLocation());
	HoldEye = HoldEye.IsZero() || bShowOverride ? EyeLocal : FMath::VInterpTo(HoldEye, EyeLocal, DeltaTime, 6.f);
	// the arm swings after a turn of the view instead of jumping with it (a jerk of the mouse would throw the hand, and what
	// lies on it, half a metre in one frame)
	const FRotator Want(Pitch, Look.Yaw, 0.f);
	// it swings fast and never trails the view by more than ~25 degrees, so the palm stays in sight
	// (an override places the hand where its owner put the thing: exactly in the look's frame, no lag)
	HoldLook = HoldLookValid && !bShowOverride ? FMath::RInterpTo(HoldLook, Want, DeltaTime, 12.f) : Want;
	const FRotator Lag = (Want - HoldLook).GetNormalized();
	HoldLook = Want - FRotator(FMath::Clamp(Lag.Pitch, -25.f, 25.f), FMath::Clamp(Lag.Yaw, -25.f, 25.f), 0.f);
	HoldLookValid = true;
	const FTransform Frame(HoldLook, Self.TransformPositionNoScale(HoldEye));
	HoldPalmW = Frame.TransformPosition(H.Pos);
	HoldFingerW = Frame.TransformVectorNoScale(H.FingerDir).GetSafeNormal();
	HoldNormalW = Frame.TransformVectorNoScale(H.PalmNormal).GetSafeNormal();
	HoldFingerW = (HoldFingerW - HoldNormalW * FVector::DotProduct(HoldFingerW, HoldNormalW)).GetSafeNormal();

	USkeletalMeshComponent* Body = Hero->GetMesh();
	const FTransform ToMesh = Body->GetComponentTransform().Inverse();
	const float W = FMath::SmoothStep(0.f, 1.f, HoldW);
	Pose.Weight = W;
	Pose.Palm = ToMesh.TransformPosition(HoldPalmW);
	Pose.FingerDir = ToMesh.TransformVectorNoScale(HoldFingerW).GetSafeNormal();
	Pose.PalmNormal = ToMesh.TransformVectorNoScale(HoldNormalW).GetSafeNormal();
	Pose.Curl = H.Curl * W;
	Pose.OuterCurl = H.OuterCurl >= 0.f ? H.OuterCurl * W : -1.f;
	Pose.LeftFist = H.LeftFist * W;
	Pose.bHasShape = !H.Shape.IsEmpty();
	if (Pose.bHasShape)
	{
		const FTransform PalmFrame(FRotationMatrix::MakeFromXZ(HoldFingerW, HoldNormalW).ToQuat(), HoldPalmW);
		Pose.Shape = H.Shape.Transformed(PalmFrame).Transformed(ToMesh);
	}
	else
	{
		Pose.Shape = FReachShape();
	}
	// the arm alone: the body does not lean while walking with it
	Pose.PostureWeight = 0.f;
	ApplySwitchBlend(DeltaTime);
	WriteLeft();
	PushPose();
}

bool UHeroReachComponent::Touch(const FVector& Palm, const FVector& FingerDir, const FVector& PalmNormal, float Curl, float Seconds, const UObject* InOwner,
	bool bOverCarry)
{
	const UObject* Who = InOwner ? InOwner : this;
	// the hand must be free: a thing in it (an override, or a hold held out or gripped), a reach going on, or the bars, the
	// rungs or the strokes holding the arm keep it where it is. A thing only carried (the feed bag at the hip) goes away for
	// a touch the player asked for: its owner leaves it out of the hand while an override is on, and takes it back after
	const bool bHoldInWay = bHold && (!bOverCarry || HoldPriority > EHeroHoldPriority::Carry);
	if (!Hero || bPoseForced || Steps.Num() > 0 || bHoldInWay || Hero->IsHandTaken() || (bOverride && OverrideOwner != Who))
	{
		return false;
	}
	TouchPalm = Palm;
	TouchNormal = PalmNormal.GetSafeNormal();
	TouchFinger = (FingerDir - TouchNormal * FVector::DotProduct(FingerDir, TouchNormal)).GetSafeNormal();
	if (TouchFinger.IsNearlyZero())
	{
		TouchFinger = FVector::UpVector;
	}
	TouchCurl = FMath::Clamp(Curl, 0.f, 1.f);
	TouchLeft = FMath::Clamp(Seconds, 0.2f, 3.f);
	TouchOwner = Who;
	TickTouch();
	return true;
}

bool UHeroReachComponent::TouchToward(const FVector& Target, float Curl, float Seconds, const UObject* InOwner, float MaxReach, bool bOverCarry)
{
	if (!Hero)
	{
		return false;
	}
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator YawOnly(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f);
	// the right shoulder, from the eyes (forward, right, up), as the carry poses are placed
	const FVector Shoulder = Hero->EyeLocation() + YawOnly.RotateVector(FVector(0.f, 17.f, -19.f));
	const FVector ToTarget = Target - Shoulder;
	const float Dist = (float)ToTarget.Size();
	if (Dist < 8.f || Dist > MaxReach + 22.f)
	{
		return false;
	}
	const FVector Dir = ToTarget / Dist;
	if (FVector::DotProduct(Dir, YawOnly.Vector()) < 0.15f)
	{
		return false;     // behind him or straight beside: no arm thrown back
	}
	// the palm's middle stays a few cm off the thing, so the fingertips are what touch it
	const FVector Palm = Shoulder + Dir * FMath::Min(Dist - 7.f, MaxReach);
	// fingers up (leaning a little the way he looks), the palm toward the thing
	const FVector Finger = (FVector::UpVector + YawOnly.Vector() * 0.25f).GetSafeNormal();
	return Touch(Palm, Finger, Dir, Curl, Seconds, InOwner, bOverCarry);
}

void UHeroReachComponent::TickTouch()
{
	// a reach began, another owner took the override, or the bars or the rungs took the arm: the touch gives way at once
	if (TouchLeft <= 0.f || Steps.Num() > 0 || (bOverride && OverrideOwner != TouchOwner) || Hero->IsHandTaken())
	{
		TouchLeft = 0.f;
		if (TouchOwner)
		{
			ClearOverrideHold(TouchOwner);
		}
		TouchOwner = nullptr;
		return;
	}
	// placed in the look's frame (the eyes, the look's yaw) every frame, as the diner's and the friends' hands are: the palm
	// stays on the thing while he turns his head
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FTransform Frame(FRotator(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f), Hero->EyeLocation());
	FHeroHoldPose H;
	H.Pos = Frame.InverseTransformPositionNoScale(TouchPalm);
	H.FingerDir = Frame.InverseTransformVectorNoScale(TouchFinger);
	H.PalmNormal = Frame.InverseTransformVectorNoScale(TouchNormal);
	H.Curl = TouchCurl;
	H.PitchFollow = 0.f;
	H.BlendTime = 0.24f;
	SetOverrideHold(H, TouchOwner, EHeroHoldPriority::Offer);
}

void UHeroReachComponent::DebugForcePose(const FHeroReachPose& InPose)
{
	bPoseForced = true;
	Pose = InPose;
	PushPose();
}

void UHeroReachComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceSwitch += DeltaTime;
	// a named owner's hold that has not been set again for a while is let go: its owner went away without a clear (a
	// subsystem torn down with its hold on), and the hand would stay up for good, every other system kept out of it
	HoldIdle += DeltaTime;
	OverrideIdle += DeltaTime;
	if (bHold && HoldOwner && HoldIdle > StaleHoldSeconds)
	{
		ClearHold(HoldOwner);
	}
	if (bOverride && OverrideOwner && OverrideIdle > StaleHoldSeconds)
	{
		ClearOverrideHold(OverrideOwner);
	}
	// the holds' priority counts within one frame: whoever sets first next frame may have the hand again
	ON_SCOPE_EXIT
	{
		bHoldSetNow = false;
		bOverrideSetNow = false;
	};
	if (!Hero || bPoseForced)
	{
		return;
	}
	if (TouchLeft > 0.f)
	{
		TouchLeft = FMath::Max(0.f, TouchLeft - DeltaTime);
		TickTouch();
	}
	if (Steps.Num() == 0)
	{
		TickHold(DeltaTime);
		return;
	}
	if (!Steps.IsValidIndex(Current))
	{
		Finish();
		return;
	}
	FStep& Step = Steps[Current];
	if (StepTime == 0.f && Step.OnStart)
	{
		TFunction<void()> Start = Step.OnStart;
		Start();
	}
	StepTime += DeltaTime;
	const float T = Step.Duration > 0.f ? FMath::Clamp(StepTime / Step.Duration, 0.f, 1.f) : 1.f;
	const float S = LyudMath::Ease(T);

	FVector P0, P1;
	FQuat R0, R1;
	EvalKey(From, P0, R0);
	EvalKey(Step.Target, P1, R1);
	// the first move has no earlier key: it starts where it ends, only the weight (and so the blend with the animation) grows
	if (Current == 0 && From.Weight == 0.f && From.Pos.IsZero())
	{
		P0 = P1;
		R0 = R1;
	}
	const FVector ItemPos = FMath::Lerp(P0, P1, S);
	const FQuat ItemRot = FQuat::Slerp(R0, R1, S).GetNormalized();
	const float HandBack = FMath::Lerp(From.HandBack, Step.Target.HandBack, S);

	const FTransform Frame(ItemRot, ItemPos);
	const FVector PalmW = Frame.TransformPosition(Grip.PalmLocal);
	const FVector FingerW = Frame.TransformVectorNoScale(Grip.FingerLocal);
	const FVector NormalW = Frame.TransformVectorNoScale(Grip.NormalLocal);

	USkeletalMeshComponent* Body = Hero->GetMesh();
	const FTransform ToMesh = Body->GetComponentTransform().Inverse();
	Pose.Weight = FMath::Lerp(From.Weight, Step.Target.Weight, S);
	Pose.Palm = ToMesh.TransformPosition(PalmW - NormalW * HandBack);
	Pose.FingerDir = ToMesh.TransformVectorNoScale(FingerW).GetSafeNormal();
	Pose.PalmNormal = ToMesh.TransformVectorNoScale(NormalW).GetSafeNormal();
	Pose.Curl = FMath::Lerp(From.Curl, Step.Target.Curl, S);
	Pose.bHasShape = true;
	Pose.Shape = LocalShape.Transformed(Frame).Transformed(ToMesh);
	Pose.PostureWeight = 1.f;
	Pose.LeftFist = 0.f;
	Pose.OuterCurl = -1.f;
	Pose.LeftWeight = 0.f;
	ApplySwitchBlend(DeltaTime);
	PushPose();

	if (bDrinkLift && (From.Look > 0.f || Step.Target.Look > 0.f))
	{
		// the head up with the bottle at the mouth and down again with it, eased with the hand (nothing else turns the look
		// meanwhile: it is locked); a drink cut short sends every key to the carry (Look 0), so the head comes back with it
		if (APlayerController* PC = LockedPC.Get())
		{
			const float LookW = FMath::Lerp(From.Look, Step.Target.Look, S);
			const float Up = FMath::Lerp(DrinkPitch0, DrinkViewPitch, LyudMotion::CameraMotion());
			FRotator Now = PC->GetControlRotation();
			Now.Pitch = FMath::Lerp(DrinkPitch0, Up, LookW);
			PC->SetControlRotation(Now);
		}
	}
	if (Step.bAimCamera)
	{
		if (APlayerController* PC = Cast<APlayerController>(Hero->GetController()))
		{
			const FRotator Want = (Item.Center - Hero->EyeLocation()).Rotation();
			FRotator Now = PC->GetControlRotation();
			Now = FMath::RInterpTo(Now, FRotator(FMath::Clamp(FRotator::NormalizeAxis(Want.Pitch), -75.f, 75.f), Want.Yaw, 0.f), DeltaTime, 2.2f);
			PC->SetControlRotation(Now);
		}
	}
	if (Step.OnProgress)
	{
		Step.OnProgress(T);
	}
	if (T >= 1.f)
	{
		TFunction<void()> End = Step.OnEnd;
		From = Step.Target;
		StepTime = 0.f;
		++Current;
		if (End)
		{
			End();
		}
		if (Current >= Steps.Num())
		{
			Finish();
		}
	}
}

FString UHeroReachComponent::DebugReachTest(AHeroCharacter* InHero, FVector Palm, FVector FingerDir, FVector PalmNormal, float Curl,
	FVector ShapeCenter, FVector ShapeAxis, float ShapeHalfLength, float ShapeRadius, float LookPitch)
{
	if (!InHero)
	{
		return TEXT("no hero");
	}
	USkeletalMeshComponent* Body = InHero->GetMesh();
	if (!Body->GetSkeletalMeshAsset())
	{
		Body->SetSkeletalMesh(InHero->BodyMesh.LoadSynchronous());
	}
	Body->bEnableUpdateRateOptimizations = false;
	Body->InitAnim(true);
	UHeroReachComponent* C = Get(InHero);
	FString Out;
	auto Dump = [&](const TCHAR* Label)
	{
		Out += Label;
		Out += TEXT("\n");
		for (const TCHAR* Name : { TEXT("pelvis"), TEXT("spine_03"), TEXT("neck_01"), TEXT("head"), TEXT("eye_l"), TEXT("eye_r"), TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
			TEXT("thumb_01_r"), TEXT("thumb_02_r"), TEXT("thumb_03_r"), TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"),
			TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"), TEXT("ring_01_r"), TEXT("pinky_01_r"),
			TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") })
		{
			const FVector P = Body->GetBoneLocation(Name, EBoneSpaces::WorldSpace);
			Out += FString::Printf(TEXT("%s %.2f %.2f %.2f\n"), Name, P.X, P.Y, P.Z);
		}
	};
	const FTransform ToMesh = Body->GetComponentTransform().Inverse();
	FHeroReachPose P;
	P.Weight = 1.f;
	P.Palm = ToMesh.TransformPosition(Palm);
	P.FingerDir = ToMesh.TransformVectorNoScale(FingerDir).GetSafeNormal();
	P.PalmNormal = ToMesh.TransformVectorNoScale(PalmNormal).GetSafeNormal();
	P.Curl = Curl;
	P.bHasShape = ShapeRadius > 0.f;
	P.Shape.Prims.Reset();
	if (P.bHasShape)
	{
		P.Shape.AddCapsule(ToMesh.TransformPosition(ShapeCenter), ToMesh.TransformVectorNoScale(ShapeAxis), ShapeHalfLength, ShapeRadius);
	}
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		if (Pass == 1)
		{
			P = FHeroReachPose();
		}
		C->DebugForcePose(P);
		if (UHeroAnimInstance* Anim = Cast<UHeroAnimInstance>(Body->GetAnimInstance()))
		{
			Anim->State.LookPitch = LookPitch;
		}
		Body->TickAnimation(0.f, false);
		Body->RefreshBoneTransforms();
		Dump(Pass == 0 ? TEXT("reach") : TEXT("---\nplain"));
	}
	return Out;
}

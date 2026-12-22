#include "Food/LyudHandUse.h"
#include "LyudMath.h"
#include "LyudAnimMath.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Food/LyudBite.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Photo/LyudPhoto.h"
#include "Sea/LyudSwim.h"
#include "UI/LyudGameScreen.h"
#include "World/LyudLadder.h"

namespace
{
	/** The engine's basic shapes the goods are built of (ALyudGoodsItem::Part): closed on as what they are. */
	const FName HandUseSphereMesh(TEXT("Sphere"));
	const FName HandUseCylinderMesh(TEXT("Cylinder"));
	const FName HandUseCubeMesh(TEXT("Cube"));

	/** The lips in the yaw frame from the eyes (forward, right, up), cm: where the reach component drinks (MouthPos) and a touch out. */
	const FVector LipsPos(9.f, 1.5f, -8.5f);

	TAutoConsoleVariable<int32> CVarHandUse(TEXT("lyud.HandUse"), 1,
		TEXT("Things in the hand used at the mouth with the left mouse button (food, cigarettes). 0: the button does nothing."));

	TAutoConsoleVariable<int32> CVarHandDebug(TEXT("lyud.HandUse.Debug"), 0, TEXT("1: log how far the thing at the lips is from them (HANDUSE debug)."));

	FHeroHoldPose HandUseBlend(const FHeroHoldPose& A, const FHeroHoldPose& B, float T)
	{
		FHeroHoldPose P = A;
		P.Pos = FMath::Lerp(A.Pos, B.Pos, T);
		const FQuat QA = FRotationMatrix::MakeFromXZ(A.FingerDir, A.PalmNormal).ToQuat();
		const FQuat QB = FRotationMatrix::MakeFromXZ(B.FingerDir, B.PalmNormal).ToQuat();
		const FQuat Q = FQuat::Slerp(QA, QB, T).GetNormalized();
		P.FingerDir = Q.GetAxisX();
		P.PalmNormal = Q.GetAxisZ();
		P.Curl = FMath::Lerp(A.Curl, B.Curl, T);
		P.PitchFollow = FMath::Lerp(A.PitchFollow, B.PitchFollow, T);
		// the ring and little fingers' own closing (a cigarette's V), from the pose that has one to the one that has not
		if (A.OuterCurl >= 0.f || B.OuterCurl >= 0.f)
		{
			P.OuterCurl = FMath::Lerp(A.OuterCurl >= 0.f ? A.OuterCurl : A.Curl, B.OuterCurl >= 0.f ? B.OuterCurl : B.Curl, T);
		}
		return P;
	}

	/**
	 * How far a thing placed in the palm (InPalmShape, in the palm's frame) must be lifted along the palm's normal so that it sits on
	 * the palm's skin instead of in the hand. The frame's origin is on the bone line (LyudAnimMath::RightPalmFromBones), the
	 * skin 1.7 cm out of it (HandReach's PalmSkin): a pack, a corn cob, a sweet's stick authored against the bone line
	 * (or "1 cm out") was sunk up to 1.5 cm into the palm, the fingers closing on the shape that far outside what is seen.
	 * Measured under a few points of the palm's skin, heel to knuckles, thumb's side to the little finger's; a thing through
	 * the fingers (a cigarette, beyond the knuckles) is not under any of them and is left where it is.
	 */
	float HandUseSkinLift(const FReachShape& InPalmShape)
	{
		constexpr float SkinCm = 1.7f, MaxLiftCm = 3.f, LiftStepCm = 0.1f;
		float Lift = 0.f;
		for (const float X : { -2.5f, -1.f, 0.f, 1.f, 2.f })
		{
			for (const float Y : { -2.5f, 0.f, 2.f })
			{
				const FVector P(X, Y, SkinCm);
				float Down = 0.f;
				while (Down < MaxLiftCm && InPalmShape.Distance(P - FVector(0.f, 0.f, Down)) < 0.f)
				{
					Down += LiftStepCm;
				}
				Lift = FMath::Max(Lift, Down);
			}
		}
		return Lift;
	}
}

ULyudHandUse* ULyudHandUse::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudHandUse>() : nullptr;
}

void ULyudHandUse::Deinitialize()
{
	if (bHas)
	{
		Drop(false);
	}
	Super::Deinitialize();
}

bool ULyudHandUse::Hold(FLyudHandThing InThing)
{
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Hero || !InThing.Actor.IsValid())
	{
		return false;
	}
	if (bHas)
	{
		Drop(false);
	}
	// one thing at the mouth at a time: a meal at a table ends first
	if (ULyudBiteSubsystem* Meal = ULyudBiteSubsystem::Get(this); Meal && Meal->IsEating())
	{
		Meal->EndMeal();
	}
	Thing = MoveTemp(InThing);
	bHas = true;
	HandHero = Hero;
	Phase = EPhase::Carry;
	AtLips = 0.f;
	PhaseTime = PressTime = SteadyTime = HoldTime = 0.f;
	bWasDown = bClickQueued = bClickDown = bAttached = bWaitUp = bReachedLips = bPinLips = false;
	// the fingers close on its shape (in the palm's frame); without one, on its visible parts' bounds
	if (Thing.Shape.IsEmpty())
	{
		AActor* A = Thing.Actor.Get();
		const FTransform ToLocal = A->GetActorTransform().Inverse();
		TArray<UPrimitiveComponent*> Comps;
		A->GetComponents<UPrimitiveComponent>(Comps);
		for (UPrimitiveComponent* C : Comps)
		{
			if (!C || !C->IsVisible())
			{
				continue;
			}
			const FTransform CT = C->GetComponentTransform() * ToLocal;
			const FBox L = C->CalcBounds(FTransform::Identity).GetBox();
			FReachPrim Pr;
			Pr.Kind = FReachPrim::EKind::Box;
			Pr.Xf = FTransform(CT.GetRotation(), CT.TransformPosition(L.GetCenter()));
			Pr.Extent = L.GetExtent() * CT.GetScale3D().GetAbs();
			// the goods' engine shapes as they are round: a ball (an apple, a tomato) and a cylinder (a cup, a can, a bottle's
			// body) closed on as a sphere and a capsule, not as their bounding boxes, whose corners held the fingers up to 1.5
			// cm off the curve
			const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(C);
			const FName MeshName = SMC && SMC->GetStaticMesh() ? SMC->GetStaticMesh()->GetFName() : NAME_None;
			if (MeshName == HandUseSphereMesh)
			{
				Pr.Kind = FReachPrim::EKind::Sphere;
				Pr.Radius = (float)(Pr.Extent.X + Pr.Extent.Y + Pr.Extent.Z) / 3.f;
			}
			else if (MeshName == HandUseCylinderMesh && Pr.Extent.Z >= FMath::Min(Pr.Extent.X, Pr.Extent.Y))
			{
				// (a flat one, a lid or a disc, stays a box: as a capsule it would be a ball as wide as the lid)
				Pr.Kind = FReachPrim::EKind::Capsule;
				Pr.Radius = (float)FMath::Min(Pr.Extent.X, Pr.Extent.Y);
				Pr.HalfLength = FMath::Max((float)Pr.Extent.Z - Pr.Radius, 0.f);
			}
			else if (MeshName != HandUseCubeMesh && MeshName != HandUseCylinderMesh)
			{
				// a mesh of its own (a corn cob, a cheese braid: the bite stages) long one way and round across it: a capsule
				// along its length, so the fingers wrap the round of it and not the box's corners a centimetre off it
				const FVector E = Pr.Extent;
				const int32 Long = E.X >= E.Y && E.X >= E.Z ? 0 : (E.Y >= E.Z ? 1 : 2);
				const float Cross1 = (float)(Long == 0 ? E.Y : E.X), Cross2 = (float)(Long == 2 ? E.Y : E.Z), Along = (float)E[Long];
				if (Along > 1.3f * FMath::Max(Cross1, Cross2) && FMath::Min(Cross1, Cross2) > 0.8f * FMath::Max(Cross1, Cross2))
				{
					const FVector Axis = Pr.Xf.GetRotation().RotateVector(Long == 0 ? FVector::XAxisVector : Long == 1 ? FVector::YAxisVector : FVector::ZAxisVector);
					Pr.Kind = FReachPrim::EKind::Capsule;
					Pr.Radius = 0.5f * (Cross1 + Cross2);
					Pr.HalfLength = Along - Pr.Radius;
					// a capsule runs along its frame's Z
					Pr.Xf.SetRotation(FRotationMatrix::MakeFromZ(Axis).ToQuat());
				}
			}
			Thing.Shape.Prims.Add(Pr);
		}
	}
	RefreshShape(Thing.Actor.Get());
	// hidden until the hand, coming up, has it
	SetHidden(true);
	if (UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(Thing.Actor->GetRootComponent()))
	{
		Prim->SetSimulatePhysics(false);
	}
	Thing.Actor->SetActorEnableCollision(false);
	UE_LOG(LogTemp, Display, TEXT("HANDUSE hold %s left %.2f"), *Thing.Item.ToString(), Thing.Left);
	return true;
}

void ULyudHandUse::PutAway()
{
	if (bHas)
	{
		Drop(false);
	}
}

void ULyudHandUse::Drop(bool bUsedUp)
{
	FLyudHandThing Was = MoveTemp(Thing);
	Thing = FLyudHandThing();
	bHas = false;
	Phase = EPhase::Carry;
	// a scripted press was for this thing (the smoking's steps hold the button for the pack, the cigarette, the lighter): it does
	// not stay down for whatever comes into the hand next
	bForced = bClickQueued = bClickDown = bPinLips = false;
	SetPrompted(false);
	if (AActor* A = Was.Actor.Get())
	{
		A->Destroy();
	}
	// the hero that took it, not the player's pawn of this moment (a bird, when the player has just become one: the hand's
	// hold would stay on the hero for good, the arm up, and nothing else could take the hand)
	if (AHeroCharacter* Hero = HandHero.Get())
	{
		if (UHeroReachComponent* Reach = Hero->FindReach())
		{
			Reach->ClearOverrideHold(this);
		}
	}
	HandHero.Reset();
	UE_LOG(LogTemp, Display, TEXT("HANDUSE %s %s left %.2f"), bUsedUp ? TEXT("usedup") : TEXT("putaway"), *Was.Item.ToString(), Was.Left);
	if (bUsedUp)
	{
		if (Was.OnUsedUp)
		{
			Was.OnUsedUp();
		}
	}
	else if (Was.OnPutAway)
	{
		Was.OnPutAway(Was.Left);
	}
}

void ULyudHandUse::SetHidden(bool bHide)
{
	bHidden = bHide;
	if (AActor* A = Thing.Actor.Get())
	{
		A->SetActorHiddenInGame(bHide);
	}
}

void ULyudHandUse::SetPrompted(bool bOn)
{
	// put up again once the one slot is free after a door or another line borrowed it (the line stayed gone while the thing
	// stayed in the hand), and rewritten after a language switch only while it is this line
	if (!bOn && !bPrompted)
	{
		return;
	}
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (bOn == bPrompted && !(bOn && UI && (!LineOwner || (LineOwner == this && PromptLang != LyudText::Language()))))
	{
		return;
	}
	bPrompted = bOn;
	PromptLang = LyudText::Language();
	if (UI)
	{
		UI->SetPrompt(this, bOn ? (Thing.Prompt.IsEmpty() ? LyudText::Get(TEXT("ui.hand.prompt")) : Thing.Prompt) : FText::GetEmpty());
	}
}

FVector ULyudHandUse::MouthPoint() const
{
	// as it is eaten the bite edge moves from the whole thing's point toward the empty one's
	return FMath::Lerp(Thing.MouthEmpty, Thing.MouthFull, FMath::Clamp(Thing.Left, 0.f, 1.f));
}

FTransform ULyudHandUse::InPalmNow() const
{
	return FTransform(Thing.InPalm.GetRotation(), Thing.InPalm.GetTranslation() * ShapeScale + FVector(0.f, 0.f, SkinLift),
		Thing.InPalm.GetScale3D() * ShapeScale);
}

void ULyudHandUse::RefreshShape(const AActor* A)
{
	ShapeScale = A ? FMath::Max((float)A->GetActorScale3D().X, 0.01f) : 1.f;
	FReachShape Scaled = Thing.Shape;
	for (FReachPrim& Pr : Scaled.Prims)
	{
		Pr.Xf.SetTranslation(Pr.Xf.GetTranslation() * ShapeScale);
		Pr.Radius *= ShapeScale;
		Pr.HalfLength *= ShapeScale;
		Pr.Extent *= ShapeScale;
	}
	// onto the palm's skin, at the size it is now (a thing that shrinks as it is eaten comes down toward the palm with it)
	SkinLift = 0.f;
	SkinLift = HandUseSkinLift(Scaled.Transformed(InPalmNow()));
	Thing.Carry.Shape = Scaled.Transformed(InPalmNow());
	Thing.Mouth.Shape = Thing.Carry.Shape;
}

FVector ULyudHandUse::LipsLocation() const
{
	return Lips;
}

FVector ULyudHandUse::LipsInLook()
{
	return LipsPos;
}

void ULyudHandUse::PinAtLips(bool bPin)
{
	if (bPinLips == bPin)
	{
		return;
	}
	bPinLips = bPin;
	if (!bPin)
	{
		Interrupt();
	}
}

void ULyudHandUse::Interrupt()
{
	if (!bHas)
	{
		return;
	}
	bWaitUp = true;
	if (Phase == EPhase::ToLips || Phase == EPhase::Use || Phase == EPhase::Steady)
	{
		Phase = EPhase::FromLips;
		PhaseTime = 0.f;
	}
}

FHeroHoldPose ULyudHandUse::PoseNow(float Push) const
{
	// at the lips: the palm turned as Mouth says, put where the thing's mouth point (in the palm) meets the lips
	FHeroHoldPose AtMouth = Thing.Mouth;
	AtMouth.PitchFollow = 0.f;
	const FQuat Q = FRotationMatrix::MakeFromXZ(AtMouth.FingerDir, AtMouth.PalmNormal).ToQuat();
	AtMouth.Pos = LipsPos - FVector(Push, 0.f, 0.f) - Q.RotateVector(InPalmNow().TransformPosition(MouthPoint()));
	// the way there arcs a little low and out, so the thing doesn't come up through the chin
	FHeroHoldPose P = HandUseBlend(Thing.Carry, AtMouth, LyudMath::Ease(AtLips));
	P.Pos += FVector(0.f, 4.f, -5.f) * FMath::Sin(PI * FMath::Clamp(AtLips, 0.f, 1.f));
	P.Shape = Thing.Carry.Shape;
	P.BlendTime = Thing.Carry.BlendTime;
	return P;
}

bool ULyudHandUse::ButtonDown(const APlayerController* PC)
{
	if (bClickQueued)
	{
		// a scripted click: down this frame, up the next
		bClickQueued = false;
		bClickDown = true;
		return true;
	}
	if (bClickDown)
	{
		bClickDown = false;
		return bForced;
	}
	// (not with the camera at the eye: the left button is its shutter)
	return bForced || (PC && CVarHandUse.GetValueOnGameThread() != 0 && PC->IsInputKeyDown(EKeys::LeftMouseButton) && !ULyudPhoto::IsUp(PC));
}

void ULyudHandUse::Use(ELyudMouthUse InKind)
{
	const float Want = InKind == ELyudMouthUse::Small ? Thing.Small : InKind == ELyudMouthUse::Big ? Thing.Big : Thing.SteadyEach;
	float Took = FMath::Min(Want, Thing.Left);
	Thing.Left -= Took;
	// a crumb left over is eaten with the last bite
	if (Thing.Left < 0.025f)
	{
		Took += Thing.Left;
		Thing.Left = 0.f;
	}
	UE_LOG(LogTemp, Display, TEXT("HANDUSE use %s %s took %.3f left %.3f"), *Thing.Item.ToString(),
		InKind == ELyudMouthUse::Small ? TEXT("small") : InKind == ELyudMouthUse::Big ? TEXT("big") : TEXT("steady"), Took, Thing.Left);
	if (Thing.OnUse)
	{
		Thing.OnUse(InKind, Took, Thing.Left);
	}
	OnUsed.Broadcast(Thing.Item, InKind, Thing.Left);
}

void ULyudHandUse::Tick(float DeltaTime)
{
	if (!bHas)
	{
		return;
	}
	UWorld* World = GetWorld();
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	AActor* A = Thing.Actor.Get();
	if (!Hero || !PC || !A)
	{
		Drop(false);
		return;
	}
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Reach)
	{
		Drop(false);
		return;
	}
	// the diary takes the hand: the thing goes back in the pocket
	ULyudGameScreen* Screen = ULyudGameScreen::Get(World);
	if (Screen && Screen->IsOpen())
	{
		Drop(false);
		return;
	}
	// another move of the hand (buying at a machine, a pick-up) or a screen up: hidden and waiting
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	// ... and the hand taken by something else: the bars of a bicycle, a ladder's rungs, the strokes in the water (the arm's own
	// poses win there, the thing would ride on the bar or the rung and be "eaten" from it)
	const bool bHandTaken = Hero->IsHandTaken();
	const bool bBusy = Reach->IsBusy() || (UI && UI->IsOpen()) || (Menu && Menu->IsOpen()) || Hero->IsHidden() || bHandTaken;
	if (bBusy)
	{
		if (bAttached)
		{
			A->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			bAttached = false;
		}
		SetHidden(true);
		SetPrompted(false);
		HoldTime = 0.f;
		Phase = EPhase::Carry;
		AtLips = 0.f;
		bWasDown = false;
		if (!Reach->IsBusy())
		{
			Reach->ClearOverrideHold(this);
		}
		return;
	}

	// Q: away with it
	if (PC->WasInputKeyJustPressed(EKeys::Q) && !PC->IsMoveInputIgnored())
	{
		Drop(false);
		return;
	}

	// the button: a press starts the hand to the lips; still down when it gets there makes it a big use, then on and on
	bool bDown = HoldTime > 0.35f && ButtonDown(PC);
	if (bWaitUp)
	{
		bWaitUp = bDown;
		bDown = false;
	}
	const bool bPressed = bDown && !bWasDown;
	bWasDown = bDown;
	if (bDown)
	{
		PressTime += DeltaTime;
	}
	PhaseTime += DeltaTime;
	switch (Phase)
	{
	case EPhase::Carry:
		AtLips = 0.f;
		if (bPressed)
		{
			Phase = EPhase::ToLips;
			PhaseTime = 0.f;
			PressTime = 0.f;
		}
		break;
	case EPhase::ToLips:
		AtLips = FMath::Min(1.f, AtLips + DeltaTime / FMath::Max(Thing.ToMouth, 0.05f));
		if (AtLips >= 1.f)
		{
			Kind = bDown ? ELyudMouthUse::Big : ELyudMouthUse::Small;
			Phase = EPhase::Use;
			bReachedLips = true;
			PhaseTime = 0.f;
			Use(Kind);
		}
		break;
	case EPhase::Use:
		AtLips = 1.f;
		if (bPinLips)
		{
			break;        // held there (the other hand lights it)
		}
		if (PhaseTime >= (Kind == ELyudMouthUse::Big ? Thing.BigAtLips : Thing.SmallAtLips))
		{
			if (Thing.Left <= 0.f)
			{
				Drop(true);
				return;
			}
			Phase = bDown && Kind != ELyudMouthUse::Small ? EPhase::Steady : EPhase::FromLips;
			PhaseTime = 0.f;
			SteadyTime = 0.f;
		}
		break;
	case EPhase::Steady:
		AtLips = 1.f;
		SteadyTime += DeltaTime;
		if (!bDown && !bPinLips)
		{
			Phase = EPhase::FromLips;
			PhaseTime = 0.f;
		}
		else if (SteadyTime >= Thing.SteadyEvery)
		{
			SteadyTime = 0.f;
			Use(ELyudMouthUse::Steady);
			if (Thing.Left <= 0.f)
			{
				Drop(true);
				return;
			}
		}
		break;
	case EPhase::FromLips:
		AtLips = FMath::Max(0.f, AtLips - DeltaTime / FMath::Max(Thing.FromMouth, 0.05f));
		if (bPressed || bPinLips)
		{
			// back up again from where it is
			Phase = EPhase::ToLips;
			PressTime = 0.f;
		}
		else if (AtLips <= 0.f)
		{
			Phase = EPhase::Carry;
		}
		break;
	}

	// pushed in at the moment of a use: in fast, out slower; a big one tears its piece off (out further, a little down)
	float Push = 0.f;
	if (Phase == EPhase::Use)
	{
		const float Dur = Kind == ELyudMouthUse::Big ? Thing.BigAtLips : Thing.SmallAtLips;
		const float T = PhaseTime / FMath::Max(Dur, 0.05f);
		Push = Thing.Push * (T < 0.3f ? LyudMath::Ease(T / 0.3f) : 1.f - LyudMath::Ease((T - 0.3f) / 0.7f));
		if (Kind == ELyudMouthUse::Big)
		{
			Push -= 1.5f * LyudMath::Ease((T - 0.45f) / 0.55f);
		}
	}
	else if (Phase == EPhase::Steady)
	{
		// eating on: little bites at the rhythm of the uses
		Push = Thing.Push * 0.6f * FMath::Square(FMath::Sin(PI * SteadyTime / FMath::Max(Thing.SteadyEvery, 0.1f)));
	}
	if (IsAtLips() && Thing.OnAtLips)
	{
		Thing.OnAtLips(DeltaTime);
	}

	// eaten smaller (the bites scale it down about its middle): back onto the palm, the fingers closing on what is left
	// (it hung off the palm in the air, the fingers round its whole size, and came into the hand whole again)
	const float Scale = (float)A->GetActorScale3D().X;
	if (FMath::Abs(Scale - ShapeScale) > 0.005f * ShapeScale)
	{
		RefreshShape(A);
		if (bAttached)
		{
			const FTransform Socket = Hero->GetMesh()->GetSocketTransform(TEXT("hand_r"));
			A->SetActorTransform(InPalmNow() * PalmInHand * FTransform(Socket.GetRotation(), Socket.GetLocation()));
		}
	}
	Reach->SetOverrideHold(PoseNow(Push), this);
	HoldTime += DeltaTime;
	// the thing rides on the hand once the hand is up: placed where its palm really is, then attached to the bone
	if (!bAttached && Reach->HoldWeight() > 0.6f)
	{
		FTransform Palm;
		if (LyudAnimMath::RightPalmFromBones(Hero->GetMesh(), Reach->HoldNormal(), Reach->HoldFinger(), Palm))
		{
			// (at its own scale: a whole transform here set a half-eaten one back to full size till the next bite)
			A->SetActorTransform(InPalmNow() * Palm);
			A->AttachToComponent(Hero->GetMesh(), FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
			const FTransform Socket = Hero->GetMesh()->GetSocketTransform(TEXT("hand_r"));
			PalmInHand = Palm.GetRelativeTransform(FTransform(Socket.GetRotation(), Socket.GetLocation()));
			// lit as the hand is (the sky sets the hero's channels only on going in or out: taken outdoors it missed the sun)
			const FLightingChannels& Lit = Hero->GetMesh()->LightingChannels;
			TInlineComponentArray<UPrimitiveComponent*> Prims(A);
			for (UPrimitiveComponent* P : Prims)
			{
				P->SetLightingChannels(Lit.bChannel0, Lit.bChannel1, Lit.bChannel2);
			}
			bAttached = true;
		}
	}
	if (bAttached && bHidden && (!Thing.bHiddenTillLips || bReachedLips))
	{
		SetHidden(false);
	}
	Lips = A->GetActorTransform().TransformPosition(MouthPoint());
	SetPrompted(bAttached);
	if (CVarHandDebug.GetValueOnGameThread() != 0 && (Phase == EPhase::Use || Phase == EPhase::Steady))
	{
		// where the lips are wanted vs where the thing's mouth point is, and where the palm was sent vs where the bones put it
		const APlayerController* P = Cast<APlayerController>(Hero->GetController());
		const FTransform Frame(FRotator(0.f, P ? P->GetControlRotation().Yaw : 0.f, 0.f), Hero->EyeLocation());
		const FVector Want = Frame.TransformPosition(LipsPos);
		FTransform Palm;
		LyudAnimMath::RightPalmFromBones(Hero->GetMesh(), Reach->HoldNormal(), Reach->HoldFinger(), Palm);
		UE_LOG(LogTemp, Display, TEXT("HANDUSE debug lips miss %.1f (%s local) palm miss %.1f w %.2f"), (Lips - Want).Size(),
			*Frame.InverseTransformVector(Lips - Want).ToString(), (Palm.GetLocation() - Reach->HoldPalm()).Size(), Reach->HoldWeight());
	}
}

// --- console: the button without a mouse (offscreen checks) ---
static FAutoConsoleCommandWithWorldAndArgs GHandPress(TEXT("lyud.Hand.Press"), TEXT("lyud.Hand.Press 1|0: holds the left mouse button down for the thing in the hand, or lets it go"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudHandUse* H = ULyudHandUse::Get(World))
		{
			Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0 ? H->Press() : H->Release();
		}
	}));

static FAutoConsoleCommandWithWorld GHandClick(TEXT("lyud.Hand.Click"), TEXT("lyud.Hand.Click: one click of the left mouse button for the thing in the hand"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ULyudHandUse* H = ULyudHandUse::Get(World))
		{
			H->Click();
		}
	}));

static FAutoConsoleCommandWithWorld GHandAway(TEXT("lyud.Hand.PutAway"), TEXT("lyud.Hand.PutAway: puts the thing in the hand away"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ULyudHandUse* H = ULyudHandUse::Get(World))
		{
			UE_LOG(LogTemp, Display, TEXT("HANDUSE state holding %d item %s left %.2f atlips %d"), H->IsHolding() ? 1 : 0, *H->HeldItem().ToString(), H->Left(), H->IsAtLips() ? 1 : 0);
			H->PutAway();
		}
	}));

#include "Doors/LyudDoor.h"
#include "Audio/LyudSoundscape.h"
#include "Doors/DoorFeelModel.h"

#include "NpcDialogue.h"
#include "CharacterStandard.h"
#include "City/LyudBenchSit.h"
#include "City/LyudCityThings.h"
#include "Birds/BirdFlightSubsystem.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "World/LyudLadder.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Between a leaf and the lining or the other leaf, cm. */
	constexpr float DoorGap = 0.3f;

	/** Where the leaves stand for an openness (0..1, which runs at a steady SwingSpeed): a swing starts from the latch
	 *  softly, carries through the middle and settles against its stop or into the frame, not a constant-speed slide that
	 *  starts and stops dead. 0 and 1 are themselves (the rest poses and IsPassable are unchanged). */
	float DoorSwingEase(float Openness01)
	{
		// (FMath::InterpEaseInOut, exponent 1.7, written out in DoorFeelModel.h so the offline checks can invert it)
		return LyudDoorFeel::SwingEase(Openness01);
	}

	/** Ray (Origin, unit Dir) against an axis-aligned box: entry distance in OutT (0 when Origin is inside). */
	bool RayBox(const FBox& Box, const FVector& Origin, const FVector& Dir, float MaxT, float& OutT)
	{
		float T0 = 0.f;
		float T1 = MaxT;
		for (int32 A = 0; A < 3; ++A)
		{
			if (FMath::Abs(Dir[A]) < 1e-6f)
			{
				if (Origin[A] < Box.Min[A] || Origin[A] > Box.Max[A])
				{
					return false;
				}
				continue;
			}
			float Near = (Box.Min[A] - Origin[A]) / Dir[A];
			float Far = (Box.Max[A] - Origin[A]) / Dir[A];
			if (Near > Far)
			{
				Swap(Near, Far);
			}
			T0 = FMath::Max(T0, Near);
			T1 = FMath::Min(T1, Far);
			if (T0 > T1)
			{
				return false;
			}
		}
		OutT = T0;
		return true;
	}

	float BodyRadius(const AActor* Actor)
	{
		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			if (const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent()))
			{
				return Capsule->GetScaledCapsuleRadius();
			}
		}
		return 35.f;
	}

	/** The player's body in a doorway: the pawn, but while the player flies as a bird the hero, who stands where he was
	 *  left (a door must not close through him; the small bird slips by either way). */
	const APawn* DoorPlayerBody(const UObject* Ctx)
	{
		const UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(Ctx);
		if (Flight && Flight->GetBird() && Flight->GetHero())
		{
			return Flight->GetHero();
		}
		return UGameplayStatics::GetPlayerPawn(Ctx, 0);
	}

	/** Is the hero on his feet and free, so that E may go to a door? Not under a screen, the menu or a reach (CanOpen); not
	 *  as a bird or hidden; not seated, on a bike, on a ladder or a bench; not in a mode that holds the move keys (cooking, the
	 *  telescope, a letter...) or in one of the town's modes that leave the screen free (a procedure, a lift, lying down). */
	bool HeroFreeForDoor(const UObject* Ctx, const APlayerController* PC)
	{
		const AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
		if (!Hero || Hero->IsHidden() || PC->IsMoveInputIgnored() || Hero->IsSeated() || Hero->IsOnBike())
		{
			return false;
		}
		if (const ULyudInventoryUI* UI = ULyudInventoryUI::Get(Ctx); UI && !UI->CanOpen(true))
		{
			return false;
		}
		if (const ULyudLadderClimber* Climber = Hero->FindClimber(); Climber && Climber->IsOnLadder())
		{
			return false;
		}
		if (const ULyudBenchSit* Bench = ULyudBenchSit::Get(Ctx); Bench && Bench->IsOnBench())
		{
			return false;
		}
		const ULyudCityThings* City = ULyudCityThings::Get(Ctx);
		return !(City && City->HasModeUp());
	}
}

// ------------------------------------------------------------------ ALyudDoorBase

ALyudDoorBase::ALyudDoorBase()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void ALyudDoorBase::BeginPlay()
{
	Super::BeginPlay();
	PrepareLeaves();
	bOpen = bStartOpen;
	bOpenedForPassage = false;
	Openness = bOpen ? 1.f : 0.f;
	ApplyOpenness(Openness);
	bLeavesBlock = false;
	SetLeavesBlockPawns(true);
	if (ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this))
	{
		Doors->RegisterDoor(this);
	}
}

void ALyudDoorBase::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this))
	{
		Doors->UnregisterDoor(this);
	}
	Super::EndPlay(Reason);
}

void ALyudDoorBase::OnGameLoaded_Implementation()
{
	// (the player is already back on his saved spot): a door saved while it waited to shut on somebody in its sweep comes
	// back still open and shuts once they are out, as it would have, not snapped shut onto them; and the leaves block only
	// with nobody where they rest, or a body inside a leaf is shoved out of it, through the wall at worst
	const bool bBodyInSweep = SomeoneInSweep();
	Openness = (bOpen || bBodyInSweep) ? 1.f : 0.f;
	// the holders are kept: the subsystem's agents still hold this door and let go of it themselves once they no longer
	// want it (Tick drops a dead one); cleared here, the door shut in the face of an NPC still walking through, then
	// opened again for him at once (a slam and an open sound)
	bWaitingToClose = bOpen && bOpenedForPassage && bCloseBehindNpcs;
	// a lever half turned, a latch about to click, a hand on the handle: all at rest again in the loaded world
	LeverClock = -1.f;
	bLatchWait = false;
	bLockedRattle = false;
	HandClock = -1.f;
	HandHero.Reset();
	ApplyLeverTurn(0.f);
	ApplyOpenness(Openness);
	SetLeavesBlockPawns(!bBodyInSweep);
	UpdateTick();
}

bool ALyudDoorBase::Open(AActor* By)
{
	return SetOpen(true, By, false);
}

bool ALyudDoorBase::Close(AActor* By)
{
	return SetOpen(false, By, false);
}

bool ALyudDoorBase::Toggle(AActor* By)
{
	return SetOpen(!bOpen, By, false);
}

void ALyudDoorBase::SetLocked(bool bInLocked)
{
	bLocked = bInLocked;
}

bool ALyudDoorBase::SetOpen(bool bInOpen, AActor* By, bool bForPassage)
{
	if (bInOpen == bOpen)
	{
		return false;
	}
	if (bInOpen && bLocked)
	{
		UE_LOG(LogTemp, Log, TEXT("Door %s is locked"), *GetName());
		if (!bLatchBeat)
		{
			PlayOr(LockedSound, LockedPool, 0.7f);
			return false;
		}
		// the lever tried: it goes half down and stops, and the rattle lands on that stop (TickLever), not on the press
		if (LeverClock < 0.f || !bLeverLocked || LeverClock > LyudDoorFeel::LockedStop)
		{
			LeverClock = 0.f;
			bLeverLocked = true;
			bLockedRattle = true;
		}
		UpdateTick();
		return false;
	}
	bOpen = bInOpen;
	bOpenedForPassage = bInOpen && bForPassage;
	bWaitingToClose = false;
	if (bOpen)
	{
		if (bLatchBeat && Openness <= 0.001f)
		{
			// from shut: the lever turns down first; the latch clicks and the leaf starts at LatchSeconds (Tick). The leaf
			// still blocks meanwhile: it has not moved
			LeverClock = 0.f;
			bLeverLocked = false;
			bLockedRattle = false;
			bLatchWait = true;
		}
		else
		{
			// the leaves let everyone through while they move: they never shove a body
			SetLeavesBlockPawns(false);
			if (!bLatchBeat)
			{
				PlayOr(OpenSound, OpenPool, 0.45f);
			}
		}
		OnOpening.Broadcast(this, By);
	}
	else
	{
		// shut again before the latch let go (E twice): the leaf never moved, nothing to swing back; the lever lets go from
		// where it is, back up (not on down to the click)
		if (bLatchWait && LeverClock >= 0.f && !bLeverLocked)
		{
			const float Turn = LyudDoorFeel::LeverOpening(LeverClock);
			LeverClock = LyudDoorFeel::LatchSeconds + LyudDoorFeel::LeverHoldSeconds + LyudDoorFeel::LeverBackSeconds * (1.f - Turn);
		}
		bLatchWait = false;
		Play(CloseSound);
		OnClosing.Broadcast(this, By);
	}
	UpdateTick();
	return true;
}

bool ALyudDoorBase::RequestPassage(AActor* Agent)
{
	if (!CanNpcsPass())
	{
		return false;
	}
	if (Agent && !PassageHolders.Contains(Agent))
	{
		PassageHolders.Add(Agent);
	}
	bWaitingToClose = false;
	if (!bOpen)
	{
		SetOpen(true, Agent, true);
	}
	UpdateTick();
	return IsPassable();
}

void ALyudDoorBase::ReleasePassage(AActor* Agent)
{
	PassageHolders.Remove(Agent);
	PassageHolders.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
	if (PassageHolders.IsEmpty() && bOpen && bOpenedForPassage && bCloseBehindNpcs)
	{
		bWaitingToClose = true;
		UpdateTick();
	}
}

FVector ALyudDoorBase::GetPassageCenter() const
{
	const FBox Box = GetDoorwayLocalBox();
	return GetActorTransform().TransformPosition(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z));
}

FVector ALyudDoorBase::GetPassageNormal() const
{
	return GetActorForwardVector().GetSafeNormal2D();
}

float ALyudDoorBase::GetClearWidth() const
{
	return GetDoorwayLocalBox().GetSize().Y * GetActorScale3D().Y;
}

float ALyudDoorBase::GetClearHeight() const
{
	return GetDoorwayLocalBox().GetSize().Z * GetActorScale3D().Z;
}

FVector ALyudDoorBase::GetWaitPoint(const FVector& From, float Radius) const
{
	const FTransform& T = GetActorTransform();
	const FVector Local = T.InverseTransformPosition(From);
	const FBox Door = GetDoorwayLocalBox();
	const FBox Sweep = GetSweepLocalBox();
	const float Margin = Radius + 15.f;
	// the swing side waits beyond the open leaf, the other side just short of the doorway
	const float X = Local.X > Door.GetCenter().X ? FMath::Max(Sweep.Max.X, Door.Max.X) + Margin : FMath::Min(Sweep.Min.X, Door.Min.X) - Margin;
	return T.TransformPosition(FVector(X, Door.GetCenter().Y, Local.Z));
}

bool ALyudDoorBase::CrossesSegment(const FVector& From, const FVector& To, float& OutAlpha) const
{
	const FTransform& T = GetActorTransform();
	const FVector A = T.InverseTransformPosition(From);
	const FVector B = T.InverseTransformPosition(To);
	const float Len = FVector::Dist(A, B);
	if (Len < 1.f)
	{
		return false;
	}
	FBox Box = GetDoorwayLocalBox();
	// bodies move at capsule height: let the segment run anywhere from the floor to above the head
	Box.Min.Z -= 100.f;
	float Hit = 0.f;
	if (!RayBox(Box, A, (B - A) / Len, Len, Hit))
	{
		return false;
	}
	OutAlpha = Hit / Len;
	return true;
}

bool ALyudDoorBase::IsInSweep(const FVector& P, float Radius) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(P);
	const FBox Box = GetSweepLocalBox();
	return FBox(Box.Min - FVector(Radius, Radius, 120.f), Box.Max + FVector(Radius, Radius, 20.f)).IsInside(Local);
}

bool ALyudDoorBase::PlayerCanUse(const APawn* Pawn, const FVector& Eye, const FVector& Dir, float& OutDistance) const
{
	if (!bPlayerCanUse)
	{
		return false;
	}
	bool bHit = false;
	float Best = InteractRange;
	const FTransform& T = GetActorTransform();
	// every door in the world is asked (DoorInView, several times a second from the things', the letters' pick): a far one
	// is dropped before the transforms and the leaf list. A leaf (at any angle) stays within twice the doorway-and-sweep box's
	// diagonal of its middle, and a hit counts only within InteractRange of the eye.
	{
		const FBox Near = GetDoorwayLocalBox() + GetSweepLocalBox();
		const float Reach = InteractRange + 2.f * (float)Near.GetSize().Size() * (float)T.GetScale3D().GetAbsMax();
		if (FVector::DistSquared(Eye, T.TransformPosition(Near.GetCenter())) > FMath::Square(Reach))
		{
			return false;
		}
	}
	// the doorway itself (closed leaf or the open hole) ...
	const FVector LocalEye = T.InverseTransformPosition(Eye);
	const FVector LocalDir = T.InverseTransformVector(Dir).GetSafeNormal();
	float Hit = 0.f;
	FBox Door = GetDoorwayLocalBox();
	Door = FBox(Door.Min - FVector(8.f, 0.f, 0.f), Door.Max + FVector(8.f, 0.f, 0.f));
	if (RayBox(Door, LocalEye, LocalDir, InteractRange, Hit))
	{
		// local distances are in actor units; doors are not scaled in practice
		Best = Hit;
		bHit = true;
	}
	// ... or the leaves where they are now (an open leaf against the wall). (A kept list, game thread only: DoorInView runs
	// many times a frame, from every E offer's prompt, and a fresh array per near door was a heap allocation each time.)
	static TArray<UPrimitiveComponent*> Leaves;
	Leaves.Reset();
	GetLeafPrimitives(Leaves);
	for (const UPrimitiveComponent* Leaf : Leaves)
	{
		if (Leaf && Leaf->IsVisible() && RayBox(Leaf->Bounds.GetBox(), Eye, Dir, Best, Hit))
		{
			Best = Hit;
			bHit = true;
		}
	}
	OutDistance = Best;
	return bHit;
}

FVector ALyudDoorBase::GetHandleLocation(const FVector& From) const
{
	const FTransform& T = GetActorTransform();
	const FBox Box = GetDoorwayLocalBox();
	const bool bPlusSide = T.InverseTransformPosition(From).X > Box.GetCenter().X;
	return T.TransformPosition(FVector(bPlusSide ? Box.Max.X + 4.f : Box.Min.X - 4.f, Box.GetCenter().Y, Box.Min.Z + 104.f));
}

void ALyudDoorBase::SetLeavesBlockPawns(bool bBlock)
{
	if (bLeavesBlock == bBlock)
	{
		return;
	}
	bLeavesBlock = bBlock;
	TArray<UPrimitiveComponent*> Leaves;
	GetLeafPrimitives(Leaves);
	for (UPrimitiveComponent* Leaf : Leaves)
	{
		if (Leaf && Leaf->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			Leaf->SetCollisionResponseToChannel(ECC_Pawn, bBlock ? ECR_Block : ECR_Ignore);
		}
	}
}

bool ALyudDoorBase::SomeoneInSweep() const
{
	const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this);
	if (!Doors)
	{
		return false;
	}
	// every tick while closing or waiting to close: the bodies are visited in place (no list), and a sphere round the
	// sweep box (grown by the body's radius) drops the far ones before the exact test
	const FTransform& T = GetActorTransform();
	const FBox Box = GetSweepLocalBox();
	const FVector Centre = T.TransformPosition(Box.GetCenter());
	const FVector Ext = Box.GetExtent();
	const FVector Scale = T.GetScale3D().GetAbs();
	return Doors->AnyBody([this, &Centre, &Ext, &Scale](const FVector& At, float Radius)
	{
		const float Reach = ((Ext + FVector(Radius, Radius, 120.f)) * Scale).Size();
		return FVector::DistSquared(At, Centre) <= FMath::Square(Reach) && IsInSweep(At, Radius);
	});
}

void ALyudDoorBase::Play(USoundBase* Sound) const
{
	if (Sound)
	{
		// through the soundscape: at the sliders, placed and fading with distance (played straight with no attenuation, every
		// door any townsman opened anywhere was heard at full level, unplaced, as if at the player's ear)
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			Scape->PlaySoundAt(Sound, GetPassageCenter() + FVector(0.f, 0.f, 100.f), 1.f, FMath::FRandRange(0.97f, 1.03f));
		}
	}
}

void ALyudDoorBase::PlayOr(USoundBase* Sound, FName Pool, float Volume) const
{
	if (Sound)
	{
		Play(Sound);
		return;
	}
	if (Pool.IsNone())
	{
		return;
	}
	// (the soundscape's effects volume and sliders, its near attenuation; a pool with no takes plays nothing)
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(Pool, GetPassageCenter() + FVector(0.f, 0.f, 100.f), Volume);
	}
}

void ALyudDoorBase::UpdateTick()
{
	const float Target = bOpen ? 1.f : 0.f;
	// (leaves at rest that don't block yet: somebody stood where they came to rest, Tick blocks them once he is out)
	SetActorTickEnabled(!FMath::IsNearlyEqual(Openness, Target) || bWaitingToClose || !bLeavesBlock || LeverClock >= 0.f || HandClock >= 0.f);
}

void ALyudDoorBase::TakeHandle(AHeroCharacter* Hero, bool bShutting)
{
	if (!Hero)
	{
		return;
	}
	HandHero = Hero;
	HandClock = 0.f;
	HandFor = bShutting ? LyudDoorFeel::HandFollowShutSeconds : (bLocked ? LyudDoorFeel::LockedEnd : LyudDoorFeel::HandFollowSeconds);
	if (!GripHandle())
	{
		// beyond his arm, behind him, or the hand is not free (something in it, the bars): no hand, the door works alone
		HandClock = -1.f;
		HandHero.Reset();
	}
	UpdateTick();
}

bool ALyudDoorBase::GripHandle()
{
	AHeroCharacter* Hero = HandHero.Get();
	UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
	if (!Reach)
	{
		return false;
	}
	const FVector Eye = Hero->EyeLocation();
	FVector At, Face, Up;
	if (GetLeverGrip(Eye, At, Face, Up))
	{
		// the palm on the lever from above, the fingers over it toward the leaf and closing under it: as the lever turns
		// down the palm goes down with it (At and Up are the lever's as it is turned now), and as the leaf swings the hand
		// rides it. Only within the arm (from the right shoulder, as TouchToward measures) and in front of him.
		const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
		const FRotator YawOnly(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f);
		const FVector Shoulder = Eye + YawOnly.RotateVector(FVector(0.f, 17.f, -19.f));
		const FVector Palm = At + Up * 2.6f;
		const FVector ToPalm = Palm - Shoulder;
		const float Dist = (float)ToPalm.Size();
		if (Dist > 10.f && Dist < 76.f && FVector::DotProduct(ToPalm / Dist, YawOnly.Vector()) > 0.15f)
		{
			return Reach->Touch(Palm, -Face, -Up, 0.62f, 0.2f, this);
		}
	}
	return Reach->TouchToward(GetHandleLocation(Eye), 0.55f, 0.2f, this, 78.f);
}

void ALyudDoorBase::TickLever(float DeltaSeconds)
{
	if (LeverClock < 0.f)
	{
		return;
	}
	LeverClock += DeltaSeconds;
	ApplyLeverTurn(bLeverLocked ? LyudDoorFeel::LeverLocked(LeverClock) : LyudDoorFeel::LeverOpening(LeverClock));
	if (bLockedRattle && LeverClock >= LyudDoorFeel::LockedStop)
	{
		bLockedRattle = false;
		PlayOr(LockedSound, LockedPool, 0.7f);
	}
	if (bLatchWait && LeverClock >= LyudDoorFeel::LatchSeconds)
	{
		// the latch is free: its click, and the leaf goes (the swing below, this same tick)
		bLatchWait = false;
		PlayOr(OpenSound, OpenPool, 0.45f);
	}
	if (LyudDoorFeel::LeverDone(LeverClock, bLeverLocked))
	{
		LeverClock = -1.f;
		ApplyLeverTurn(0.f);
	}
}

void ALyudDoorBase::TickHand(float DeltaSeconds)
{
	if (HandClock < 0.f)
	{
		return;
	}
	HandClock += DeltaSeconds;
	// the palm kept on the handle where it is now (the lever turning, the leaf swinging away or toward him) until its time
	// is up or the handle has left his reach; the touch then outlasts the last call a fifth of a second and blends out
	if (HandClock > HandFor || !GripHandle())
	{
		HandClock = -1.f;
		HandHero.Reset();
	}
}

float ALyudDoorBase::PlayerOpenCap() const
{
	const APawn* Body = DoorPlayerBody(this);
	if (!Body || Body->IsHidden())
	{
		return 1.f;
	}
	const FVector At = Body->GetActorLocation();
	const float Radius = BodyRadius(Body);
	return IsInSweep(At, Radius) ? GetOpenCapFor(At, Radius) : 1.f;
}

void ALyudDoorBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickLever(DeltaSeconds);
	TickHand(DeltaSeconds);
	if (bWaitingToClose)
	{
		PassageHolders.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
		if (!PassageHolders.IsEmpty() || !bOpen)
		{
			bWaitingToClose = false;
		}
		else if (IsPassable() && !SomeoneInSweep())
		{
			SetOpen(false, nullptr, false);
		}
	}
	const float Target = bOpen ? 1.f : 0.f;
	if (bLatchWait)
	{
		// the lever is still turning: the leaf has not let go of the frame
		UpdateTick();
		return;
	}
	if (!FMath::IsNearlyEqual(Openness, Target))
	{
		// a closing door waits for whoever stands where its leaves sweep
		if (!bOpen && SomeoneInSweep())
		{
			UpdateTick();
			return;
		}
		SetLeavesBlockPawns(false);
		float Next = FMath::FInterpConstantTo(Openness, Target, DeltaSeconds, SwingSpeed / 90.f);
		if (FMath::IsNearlyEqual(Next, Target, 1e-4f))
		{
			Next = Target;
		}
		if (bOpen)
		{
			// pulled toward him: the leaf stops where it meets his body instead of swinging through him, and while his hand
			// is on the handle he steps back with the pull (it goes on once he is out of its way)
			const float Cap = PlayerOpenCap();
			if (Cap < 1.f && DoorSwingEase(Next) > Cap)
			{
				Next = FMath::Max(Openness, LyudDoorFeel::SwingUnease(Cap));
				if (AHeroCharacter* Puller = HandHero.Get(); Puller && HandClock >= 0.f)
				{
					Puller->AddMovementInput(GetPassageNormal(), 0.6f);
				}
			}
		}
		Openness = Next;
		ApplyOpenness(DoorSwingEase(Openness));
		if (Openness == Target)
		{
			// a leaf that swung open onto somebody standing beside the doorway must not start to block inside him (he
			// would be shoved out of it, through the wall at worst): it blocks once the sweep is clear (below)
			SetLeavesBlockPawns(!SomeoneInSweep());
			if (bOpen)
			{
				OnOpened.Broadcast(this, nullptr);
			}
			else
			{
				PlayOr(ShutSound, ShutPool, 0.55f);
				if (bLatchBeat && !ShutSound)
				{
					// the latch catching as the leaf meets the frame, under the knock
					PlayOr(nullptr, OpenPool, 0.22f);
				}
				OnClosed.Broadcast(this, nullptr);
			}
		}
	}
	else if (!bLeavesBlock && !SomeoneInSweep())
	{
		SetLeavesBlockPawns(true);
	}
	UpdateTick();
}

// ------------------------------------------------------------------ ALyudDoor

namespace
{
	void MatchWallLighting(ALyudDoor* Door)
	{
		// the sun lights channel 1 only (ALyudSky): a door lit like the wall it stands in. A door in an outdoor building's wall
		// (channels 0 + 1, which also casts the sun's shadow indoors) takes 0 + 1, or it stands dark in a sunlit facade; a door
		// in the club or another channel-0 building stays on channel 0 (the sun would light it through walls that cast no sun
		// shadow). The wall is felt beside the casing on both sides, then above; nothing at all round it: open air.
		UWorld* World = Door->GetWorld();
		if (!World)
		{
			return;
		}
		const FTransform& T = Door->GetActorTransform();
		const float Half = Door->WallThickness * 0.5f;
		const float Side = Door->HoleWidth * 0.5f + (Door->bBuildFrame ? Door->CasingWidth : 0.f) + 15.f;
		const float Mid = Door->HoleHeight * 0.5f;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(LyudDoorWall), true, Door);
		bool bAny = false;
		bool bOutdoor = false;
		const FVector Probes[3][2] = {
			{ FVector(Half + 60.f, Side, Mid), FVector(-Half - 60.f, Side, Mid) },
			{ FVector(Half + 60.f, -Side, Mid), FVector(-Half - 60.f, -Side, Mid) },
			{ FVector(Half + 20.f, 0.f, Door->HoleHeight + 20.f), FVector(Half + 20.f, 0.f, Door->HoleHeight + 3000.f) },
		};
		for (const FVector(&P)[2] : Probes)
		{
			FHitResult Hit;
			if (World->LineTraceSingleByObjectType(Hit, T.TransformPosition(P[0]), T.TransformPosition(P[1]), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
			{
				bAny = true;
				const UPrimitiveComponent* Wall = Hit.GetComponent();
				if (Wall && Wall->LightingChannels.bChannel1)
				{
					bOutdoor = true;
					break;
				}
			}
		}
		if (bOutdoor || !bAny)
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(Door);
			for (UPrimitiveComponent* P : Prims)
			{
				P->SetLightingChannels(true, true, P->LightingChannels.bChannel2);
			}
		}
	}
}

namespace LyudDoorDraw
{
	void ApplyAll();

	// Every door is up to five primitives of the engine's cube (frame, two leaves, two handle sets): not Nanite, movable, each
	// with its own draw commands in the depth, base and shadow passes, and none had a draw distance. The Academgorodok
	// alone places 312 (288 of them inside the flats), the town 73 more.
	//
	// The Academgorodok's insides (its furnished flats and their clear glass) are drawn to 60 m (import_academgorodok.py
	// NEAR_CM, with r.ViewDistanceScale); past that the opaque far panes close the windows, so a door inside a flat is not
	// seen from farther away at any level. Its doors inside get the same distance.
	TAutoConsoleVariable<float> CVarInsideDrawCm(TEXT("lyud.Door.InsideDrawCm"), 6000.f,
		TEXT("Doors inside the Academgorodok's flats (leaf material MI_AC_ILeaf) are drawn within this many cm (x r.ViewDistanceScale), like the flats' insides (60 m). 0: no draw distance."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { ApplyAll(); }), ECVF_Scalability);
	// graphics levels (Config/DefaultScalability.ini, View distance): every other door, the street doors included
	TAutoConsoleVariable<float> CVarDrawCm(TEXT("lyud.Door.DrawCm"), 0.f,
		TEXT("Every door is drawn within this many cm of the camera (x r.ViewDistanceScale). 0: no draw distance, as placed (graphics levels: View distance)."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { ApplyAll(); }), ECVF_Scalability);
	// graphics levels (Shadows): a door's handles are a few cm of metal on the leaf; their shadow is a few pixels nearby
	TAutoConsoleVariable<int32> CVarHandleShadow(TEXT("lyud.Door.HandleShadow"), 1,
		TEXT("1: doors' handles cast shadows; 0: they do not (graphics levels: Shadows)."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { ApplyAll(); }), ECVF_Scalability);

	bool IsInside(const ALyudDoor& D)
	{
		static const FName DoorAcademTag(TEXT("Academ"));
		return D.ActorHasTag(DoorAcademTag) && D.LeafMaterial && D.LeafMaterial->GetName().EndsWith(TEXT("_ILeaf"));
	}

	/** The door's draw distance and handle shadows from the cvars; touches a component only when it changes. */
	void Apply(ALyudDoor& D)
	{
		float Cm = FMath::Max(0.f, CVarDrawCm.GetValueOnGameThread());
		const float InsideCm = IsInside(D) ? FMath::Max(0.f, CVarInsideDrawCm.GetValueOnGameThread()) : 0.f;
		if (InsideCm > 0.f && (Cm <= 0.f || InsideCm < Cm))
		{
			Cm = InsideCm;
		}
		UPrimitiveComponent* const Parts[] = { D.Frame.Get(), D.LeafA.Get(), D.LeafB.Get(), D.HandlesA.Get(), D.HandlesB.Get() };
		for (UPrimitiveComponent* P : Parts)
		{
			if (P && !FMath::IsNearlyEqual(P->LDMaxDrawDistance, Cm))
			{
				P->SetCullDistance(Cm);
			}
		}
		const bool bHandleShadow = CVarHandleShadow.GetValueOnGameThread() != 0;
		for (UInstancedStaticMeshComponent* P : { D.HandlesA.Get(), D.HandlesB.Get() })
		{
			if (P && P->CastShadow != bHandleShadow)
			{
				P->SetCastShadow(bHandleShadow);
			}
		}
	}

	/** A graphics level changed one of the cvars: every door of every game world again (once, not per frame). */
	void ApplyAll()
	{
		if (!GEngine)
		{
			return;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || !World->IsGameWorld())
			{
				continue;
			}
			for (TActorIterator<ALyudDoor> It(World); It; ++It)
			{
				if (It->HasActorBegunPlay())
				{
					Apply(**It);
				}
			}
		}
	}
}

ALyudDoor::ALyudDoor()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Frame = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Root);
	Frame->SetStaticMesh(Cube.Object);
	Frame->SetCollisionProfileName(TEXT("BlockAll"));

	UStaticMesh* CubeMesh = Cube.Object;
	auto MakeLeaf = [this, CubeMesh](const TCHAR* HingeName, const TCHAR* LeafName, const TCHAR* HandlesName,
		TObjectPtr<USceneComponent>& OutHinge, TObjectPtr<UStaticMeshComponent>& OutLeaf, TObjectPtr<UInstancedStaticMeshComponent>& OutHandles)
	{
		OutHinge = CreateDefaultSubobject<USceneComponent>(HingeName);
		OutHinge->SetupAttachment(Root);
		OutHinge->SetMobility(EComponentMobility::Movable);
		OutLeaf = CreateDefaultSubobject<UStaticMeshComponent>(LeafName);
		OutLeaf->SetupAttachment(OutHinge);
		OutLeaf->SetMobility(EComponentMobility::Movable);
		OutLeaf->SetStaticMesh(CubeMesh);
		OutLeaf->SetCollisionProfileName(TEXT("BlockAll"));
		// a navmesh runs through doorways: agents open the door when they get there
		OutLeaf->SetCanEverAffectNavigation(false);
		OutHandles = CreateDefaultSubobject<UInstancedStaticMeshComponent>(HandlesName);
		OutHandles->SetupAttachment(OutHinge);
		OutHandles->SetMobility(EComponentMobility::Movable);
		OutHandles->SetStaticMesh(CubeMesh);
		OutHandles->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutHandles->SetCanEverAffectNavigation(false);
	};
	MakeLeaf(TEXT("HingeA"), TEXT("LeafA"), TEXT("HandlesA"), HingeA, LeafA, HandlesA);
	MakeLeaf(TEXT("HingeB"), TEXT("LeafB"), TEXT("HandlesB"), HingeB, LeafB, HandlesB);
}

int32 ALyudDoor::NumLeaves() const
{
	switch (Size)
	{
	case ELyudDoorSize::Double: return 2;
	case ELyudDoorSize::Custom:
	case ELyudDoorSize::FitHole: return bDoubleLeaf ? 2 : 1;
	default: return 1;
	}
}

FVector2D ALyudDoor::HoleForClear(float InClearWidth, float InClearHeight, bool bTwoLeaves)
{
	using namespace LyudmilovskCharacter;
	return FVector2D(InClearWidth + 2.f * DoorLiningThickness + (bTwoLeaves ? 2.f : 1.f) * DoorLeafThickness, InClearHeight + DoorLiningThickness);
}

FVector2D ALyudDoor::ClearForHole(float InHoleWidth, float InHoleHeight, bool bTwoLeaves)
{
	using namespace LyudmilovskCharacter;
	return FVector2D(InHoleWidth - 2.f * DoorLiningThickness - (bTwoLeaves ? 2.f : 1.f) * DoorLeafThickness, InHoleHeight - DoorLiningThickness);
}

void ALyudDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void ALyudDoor::BeginPlay()
{
	// a loaded level does not run OnConstruction again outside the editor: the sizes (not saved) and the dynamic
	// materials are made here; the frame and leaves were laid out and saved by the editor
	ComputeSizes();
	ApplyLooks();
	MatchWallLighting(this);
	Super::BeginPlay();
	LyudDoorDraw::Apply(*this);
}

void ALyudDoor::ComputeSizes()
{
	using namespace LyudmilovskCharacter;
	const int32 N = NumLeaves();
	const float L = bBuildFrame ? DoorLiningThickness : 0.f;
	const float T = DoorLeafThickness;
	float Cw = StandardDoorClearWidth;
	float Ch = StandardDoorClearHeight;
	bBelowStandard = false;
	switch (Size)
	{
	case ELyudDoorSize::Wide: Cw = WideDoorClearWidth; break;
	case ELyudDoorSize::Double: Cw = DoubleDoorClearWidth; Ch = DoubleDoorClearHeight; break;
	case ELyudDoorSize::Custom:
		Cw = FMath::Max(ClearWidth, MinDoorClearWidth);
		Ch = FMath::Max(ClearHeight, MinDoorClearHeight);
		break;
	case ELyudDoorSize::FitHole:
		Cw = HoleWidth - 2.f * L - N * T;
		Ch = HoleHeight - L;
		bBelowStandard = Cw < MinDoorClearWidth - 0.01f || Ch < MinDoorClearHeight - 0.01f;
		if (bBelowStandard)
		{
			UE_LOG(LogTemp, Warning, TEXT("Door %s: hole %.0f x %.0f gives %.0f x %.0f clear, below the character standard %.0f x %.0f"),
				*GetName(), HoleWidth, HoleHeight, Cw, Ch, MinDoorClearWidth, MinDoorClearHeight);
		}
		break;
	default: break;
	}
	if (Size != ELyudDoorSize::FitHole)
	{
		HoleWidth = Cw + 2.f * L + N * T;
		HoleHeight = Ch + L;
	}
	ActualClearWidth = Cw;
	ActualClearHeight = Ch;
	InnerW = HoleWidth - 2.f * L;
	InnerH = HoleHeight - L;
	LeafW = (InnerW - (N + 1) * DoorGap) / N;
}

void ALyudDoor::Rebuild()
{
	using namespace LyudmilovskCharacter;
	ComputeSizes();
	const int32 N = NumLeaves();
	const float L = bBuildFrame ? DoorLiningThickness : 0.f;
	const float T = DoorLeafThickness;
	const float Gap = DoorGap;
	const float FloorGap = 1.f;
	const float LeafH = InnerH - FloorGap - Gap;
	const float Half = WallThickness * 0.5f;
	auto Cube = [](const FVector& Center, const FVector& Extent) { return FTransform(FQuat::Identity, Center, Extent / 100.f); };

	Frame->ClearInstances();
	if (bBuildFrame)
	{
		const float Cs = CasingWidth;
		Frame->AddInstance(Cube(FVector(0.f, InnerW * 0.5f + L * 0.5f, InnerH * 0.5f), FVector(WallThickness, L, InnerH)));
		Frame->AddInstance(Cube(FVector(0.f, -InnerW * 0.5f - L * 0.5f, InnerH * 0.5f), FVector(WallThickness, L, InnerH)));
		Frame->AddInstance(Cube(FVector(0.f, 0.f, InnerH + L * 0.5f), FVector(WallThickness, HoleWidth, L)));
		for (const float Face : { Half + 1.f, -Half - 1.f })
		{
			for (const float Side : { 1.f, -1.f })
			{
				Frame->AddInstance(Cube(FVector(Face, Side * (HoleWidth + Cs) * 0.5f, (HoleHeight + Cs) * 0.5f), FVector(2.f, Cs, HoleHeight + Cs)));
			}
			Frame->AddInstance(Cube(FVector(Face, 0.f, HoleHeight + Cs * 0.5f), FVector(2.f, HoleWidth + 2.f * Cs, Cs)));
		}
	}

	// leaf A on the hinge side asked for; leaf B (double doors) on the other jamb
	const float HingeYSign = Hinge == ELyudDoorHinge::Left ? 1.f : -1.f;
	FBox MeshBox(FVector(-50.f), FVector(50.f));
	if (LeafMesh)
	{
		MeshBox = LeafMesh->GetBoundingBox();
	}
	auto Lay = [&](USceneComponent* HingeC, UStaticMeshComponent* Leaf, UInstancedStaticMeshComponent* Handles, float YSign, bool bUsed)
	{
		HingeC->SetVisibility(bUsed, true);
		Leaf->SetCollisionEnabled(bUsed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		Handles->ClearInstances();
		if (!bUsed)
		{
			return;
		}
		// the hinge on the swing face's edge of the lining; the leaf runs from it across the opening (-YSign)
		HingeC->SetRelativeLocation(FVector(Half, YSign * InnerW * 0.5f, 0.f));
		const float S = -YSign;
		const FVector Box(T, LeafW, LeafH);
		const FVector Center(-T * 0.5f, S * (Gap + LeafW * 0.5f), FloorGap + LeafH * 0.5f);
		if (LeafMesh)
		{
			Leaf->SetStaticMesh(LeafMesh);
		}
		const FVector Scale = Box / MeshBox.GetSize().ComponentMax(FVector(0.01f));
		Leaf->SetRelativeTransform(FTransform(FQuat::Identity, Center - Scale * MeshBox.GetCenter(), Scale));
		// a lever handle on both faces near the free edge, on one spindle (ApplyLeverTurn turns the set about it): a small
		// boss round the spindle (it turns with the lever, under the hand: a tall back plate turning read as a fault), the
		// neck and the lever toward the hinge
		const float Y = S * (Gap + LeafW - 7.f);
		for (const float Face : { 1.f, -1.f })
		{
			const float X0 = Face > 0.f ? 0.f : -T;
			Handles->AddInstance(Cube(FVector(X0 + Face * 0.6f, Y, 104.f), FVector(1.2f, 5.5f, 5.5f)));
			Handles->AddInstance(Cube(FVector(X0 + Face * 3.f, Y, 104.f), FVector(4.f, 2.f, 2.f)));
			Handles->AddInstance(Cube(FVector(X0 + Face * 5.5f, Y + YSign * 5.f, 104.f), FVector(2.f, 12.f, 2.2f)));
		}
	};
	if (N == 2)
	{
		Lay(HingeA, LeafA, HandlesA, 1.f, true);
		Lay(HingeB, LeafB, HandlesB, -1.f, true);
	}
	else
	{
		Lay(HingeA, LeafA, HandlesA, HingeYSign, true);
		Lay(HingeB, LeafB, HandlesB, -HingeYSign, false);
	}
	ApplyLooks();
	ApplyLeverTurn(0.f);
	ApplyOpenness(DoorSwingEase(Openness));
}

float ALyudDoor::LeafYSign(bool bLeafB) const
{
	if (NumLeaves() == 2)
	{
		return bLeafB ? -1.f : 1.f;
	}
	const float HingeYSign = Hinge == ELyudDoorHinge::Left ? 1.f : -1.f;
	return bLeafB ? -HingeYSign : HingeYSign;
}

void ALyudDoor::ApplyLeverTurn(float Turn01)
{
	// the handle set of a leaf turns about its spindle (hinge space: through the leaf at the handles' height, Rebuild's
	// Y), the lever toward the hinge going down: a relative transform of the component, no instance touched
	const float T = LyudmilovskCharacter::DoorLeafThickness;
	const float Deg = FMath::Clamp(Turn01, 0.f, 1.f) * LyudDoorFeel::LeverDownDeg;
	auto TurnSet = [this, T, Deg](UInstancedStaticMeshComponent* Handles, float YSign)
	{
		if (!Handles)
		{
			return;
		}
		const FVector Pivot(-T * 0.5f, -YSign * (DoorGap + LeafW - 7.f), 104.f);
		const FQuat Q(FVector::XAxisVector, FMath::DegreesToRadians(-YSign * Deg));
		Handles->SetRelativeLocationAndRotation(Pivot - Q.RotateVector(Pivot), Q);
	};
	TurnSet(HandlesA, LeafYSign(false));
	if (NumLeaves() == 2)
	{
		TurnSet(HandlesB, LeafYSign(true));
	}
}

bool ALyudDoor::GetLeverGrip(const FVector& From, FVector& OutAt, FVector& OutFace, FVector& OutUp) const
{
	// the lever bar's middle on the face toward From (Rebuild: 5.5 cm out of the face, 5 cm from the spindle toward the
	// hinge), through the handle set's transform (turned with the lever) and the hinge's (swung with the leaf)
	const float T = LyudmilovskCharacter::DoorLeafThickness;
	const bool bPlusSide = GetActorTransform().InverseTransformPosition(From).X > 0.f;
	auto GripOf = [this, T, bPlusSide](const UInstancedStaticMeshComponent* Handles, float YSign, FVector& At, FVector& Face, FVector& Up)
	{
		const float Y = -YSign * (DoorGap + LeafW - 7.f);
		const float X = bPlusSide ? 5.5f : -T - 5.5f;
		const FTransform& W = Handles->GetComponentTransform();
		At = W.TransformPosition(FVector(X, Y + YSign * 5.f, 104.f));
		Face = W.TransformVectorNoScale(FVector(bPlusSide ? 1.f : -1.f, 0.f, 0.f)).GetSafeNormal();
		Up = W.TransformVectorNoScale(FVector::UpVector).GetSafeNormal();
	};
	if (!HandlesA)
	{
		return false;
	}
	GripOf(HandlesA, LeafYSign(false), OutAt, OutFace, OutUp);
	if (NumLeaves() == 2 && HandlesB)
	{
		FVector AtB, FaceB, UpB;
		GripOf(HandlesB, LeafYSign(true), AtB, FaceB, UpB);
		if (FVector::DistSquared(AtB, From) < FVector::DistSquared(OutAt, From))
		{
			OutAt = AtB;
			OutFace = FaceB;
			OutUp = UpB;
		}
	}
	return true;
}

float ALyudDoor::GetOpenCapFor(const FVector& BodyWorld, float Radius) const
{
	// each leaf turns about its hinge on the swing face (Rebuild: X Half, Y YSign * InnerW / 2), shut along -YSign * Y
	const FVector L = GetActorTransform().InverseTransformPosition(BodyWorld);
	const float Half = WallThickness * 0.5f;
	float Contact = 1e9f;
	auto Leaf = [&L, &Contact, Half, Radius, this](float YSign)
	{
		const float Out = (float)L.X - Half;
		const float Along = (YSign * InnerW * 0.5f - (float)L.Y) * YSign;
		Contact = FMath::Min(Contact, LyudDoorFeel::LeafContactDeg(Out, Along, Radius, LeafW + DoorGap));
	};
	Leaf(LeafYSign(false));
	if (NumLeaves() == 2)
	{
		Leaf(LeafYSign(true));
	}
	return LyudDoorFeel::OpenCap(Contact, OpenAngle * DoorSwingEase(Openness), OpenAngle);
}

void ALyudDoor::ApplyLooks()
{
	UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto Pick = [this, Basic](UMaterialInterface* Given, const FLinearColor& Color) -> UMaterialInterface*
	{
		if (Given || !Basic)
		{
			return Given;
		}
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Basic, this);
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		return Mid;
	};
	UMaterialInterface* Leaf = Pick(LeafMaterial, LeafColor);
	UMaterialInterface* FrameM = Pick(FrameMaterial, FrameColor);
	UMaterialInterface* Metal = Pick(HandleMaterial, FLinearColor(0.55f, 0.5f, 0.4f));
	// a supplied mesh keeps its own materials unless LeafMaterial says otherwise
	if (!LeafMesh || LeafMaterial)
	{
		LeafA->SetMaterial(0, Leaf);
		LeafB->SetMaterial(0, Leaf);
	}
	Frame->SetMaterial(0, FrameM);
	HandlesA->SetMaterial(0, Metal);
	HandlesB->SetMaterial(0, Metal);
}

void ALyudDoor::ApplyOpenness(float InOpenness)
{
	const float Angle = OpenAngle * InOpenness;
	// a hinge at +Y has its leaf along -Y: a positive yaw swings it out to +X; the -Y hinge mirrors it
	const bool bDouble = NumLeaves() == 2;
	const float SignA = bDouble ? 1.f : (Hinge == ELyudDoorHinge::Left ? 1.f : -1.f);
	HingeA->SetRelativeRotation(FRotator(0.f, SignA * Angle, 0.f));
	HingeB->SetRelativeRotation(FRotator(0.f, -SignA * Angle, 0.f));
}

void ALyudDoor::GetLeafPrimitives(TArray<UPrimitiveComponent*>& Out) const
{
	Out.Add(LeafA);
	if (NumLeaves() == 2)
	{
		Out.Add(LeafB);
	}
}

FBox ALyudDoor::GetDoorwayLocalBox() const
{
	// the clear opening: the lining's inside less the open leaves standing across it at their hinges
	const float Half = WallThickness * 0.5f;
	const float T = LyudmilovskCharacter::DoorLeafThickness;
	float Y0 = -InnerW * 0.5f;
	float Y1 = InnerW * 0.5f;
	if (NumLeaves() == 2)
	{
		Y0 += T;
		Y1 -= T;
	}
	else if (Hinge == ELyudDoorHinge::Left)
	{
		Y1 -= T;
	}
	else
	{
		Y0 += T;
	}
	return FBox(FVector(-Half, Y0, 0.f), FVector(Half, Y1, InnerH));
}

FVector ALyudDoor::GetHandleLocation(const FVector& From) const
{
	// the lever's rose on the face toward From (Rebuild's handles: near the free edge, 104 cm up), on the leaf nearer From
	// (both leaves of a double door have one), where the leaf stands now
	const float T = LyudmilovskCharacter::DoorLeafThickness;
	const bool bDouble = NumLeaves() == 2;
	const float HingeYSign = Hinge == ELyudDoorHinge::Left ? 1.f : -1.f;
	const bool bPlusSide = GetActorTransform().InverseTransformPosition(From).X > 0.f;
	const float X = bPlusSide ? 3.f : -T - 3.f;
	auto HandleOf = [this, X](const USceneComponent* HingeC, float YSign)
	{
		return HingeC->GetComponentTransform().TransformPosition(FVector(X, -YSign * (DoorGap + LeafW - 7.f), 104.f));
	};
	const FVector A = HandleOf(HingeA, bDouble ? 1.f : HingeYSign);
	if (!bDouble)
	{
		return A;
	}
	const FVector B = HandleOf(HingeB, -1.f);
	return FVector::DistSquared(A, From) <= FVector::DistSquared(B, From) ? A : B;
}

FBox ALyudDoor::GetSweepLocalBox() const
{
	const float Half = WallThickness * 0.5f;
	return FBox(FVector(-Half, -InnerW * 0.5f - 10.f, 0.f), FVector(Half + LeafW + 5.f, InnerW * 0.5f + 10.f, InnerH));
}

// ------------------------------------------------------------------ ULyudDoorSubsystem

ULyudDoorSubsystem* ULyudDoorSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudDoorSubsystem>() : nullptr;
}

void ULyudDoorSubsystem::RegisterDoor(ALyudDoorBase* Door)
{
	Doors.AddUnique(Door);
}

void ULyudDoorSubsystem::UnregisterDoor(ALyudDoorBase* Door)
{
	Doors.Remove(Door);
}

void ULyudDoorSubsystem::RegisterAgent(AActor* Agent, float Radius)
{
	if (!Agent)
	{
		return;
	}
	for (FAgent& A : Agents)
	{
		if (A.Actor == Agent)
		{
			A.bRegistered = true;
			A.Radius = Radius;
			return;
		}
	}
	FAgent& A = Agents.AddDefaulted_GetRef();
	A.Actor = Agent;
	A.Radius = Radius;
	A.bRegistered = true;
	A.LastPos = Agent->GetActorLocation();
}

void ULyudDoorSubsystem::UnregisterAgent(AActor* Agent)
{
	for (int32 i = Agents.Num() - 1; i >= 0; --i)
	{
		if (Agents[i].Actor == Agent)
		{
			for (const TWeakObjectPtr<ALyudDoorBase>& D : Agents[i].Holding)
			{
				if (D.IsValid())
				{
					D->ReleasePassage(Agent);
				}
			}
			Agents.RemoveAt(i);
		}
	}
}

ALyudDoorBase* ULyudDoorSubsystem::FindDoorOnSegment(const FVector& From, const FVector& To) const
{
	ALyudDoorBase* Best = nullptr;
	float BestAlpha = 2.f;
	for (const TWeakObjectPtr<ALyudDoorBase>& D : Doors)
	{
		float Alpha = 0.f;
		if (D.IsValid() && D->CrossesSegment(From, To, Alpha) && Alpha < BestAlpha)
		{
			BestAlpha = Alpha;
			Best = D.Get();
		}
	}
	return Best;
}

ALyudDoorBase* ULyudDoorSubsystem::DoorInView() const
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	// the door takes E only when the hero is free to use it: while he is busy (a standing procedure, a lift, seated, a bird)
	// no door is in view, so E stays with what holds him and the others don't step aside for a door that won't open
	if (!Pawn || !HeroFreeForDoor(this, PC))
	{
		return nullptr;
	}
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	// asked again this frame for the same view (the next offer stepping aside for a door): the same door
	if (ViewCacheFrame == GFrameCounter && ViewCacheDoors == Doors.Num() && ViewCachePawn.Get() == Pawn && ViewCacheEye.Equals(Eye, 0.01)
		&& ViewCacheRot.Equals(View, 0.001))
	{
		// (a door destroyed since is looked for again)
		if (ALyudDoorBase* Cached = ViewCacheDoor.Get(); Cached || ViewCacheDoor.IsExplicitlyNull())
		{
			return Cached;
		}
	}
	const FVector Dir = View.Vector();
	ALyudDoorBase* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<ALyudDoorBase>& D : Doors)
	{
		float Distance = 0.f;
		if (D.IsValid() && D->PlayerCanUse(Pawn, Eye, Dir, Distance) && Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = D.Get();
		}
	}
	ViewCacheFrame = GFrameCounter;
	ViewCacheDoors = Doors.Num();
	ViewCachePawn = Pawn;
	ViewCacheEye = Eye;
	ViewCacheRot = View;
	ViewCacheDoor = Best;
	return Best;
}

bool ULyudDoorSubsystem::PlayerInteract()
{
	ALyudDoorBase* Door = DoorInView();
	if (!Door)
	{
		return false;
	}
	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const bool bWasOpen = Door->IsOpen();
	Door->Toggle(Pawn);
	// the hand takes the handle (a locked one too: tried, and it does not give), turns the lever and goes with the leaf a
	// moment (ALyudDoorBase::TakeHandle); not when it is farther than an arm, or the hand holds something (Touch refuses then)
	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
	{
		UHeroReachComponent::Get(Hero);      // (added on first use: TakeHandle finds it)
		Door->TakeHandle(Hero, bWasOpen);
	}
	return true;
}

void ULyudDoorSubsystem::GetBodies(TArray<TPair<FVector, float>>& Out) const
{
	if (const APawn* Player = DoorPlayerBody(this))
	{
		Out.Add({ Player->GetActorLocation(), BodyRadius(Player) });
	}
	for (const FAgent& A : Agents)
	{
		// a hidden body (a pooled townsperson, somebody not drawn now) is in nobody's way
		if (A.Actor.IsValid() && !A.Actor->IsHidden())
		{
			Out.Add({ A.Actor->GetActorLocation(), A.Radius });
		}
	}
}

bool ULyudDoorSubsystem::AnyBody(TFunctionRef<bool(const FVector& At, float Radius)> Visit) const
{
	if (const APawn* Player = DoorPlayerBody(this))
	{
		if (Visit(Player->GetActorLocation(), BodyRadius(Player)))
		{
			return true;
		}
	}
	for (const FAgent& A : Agents)
	{
		// a hidden body stays where it was last drawn: it must not keep a door from closing till it is shown again
		if (const AActor* Actor = A.Actor.Get(); Actor && !Actor->IsHidden())
		{
			if (Visit(Actor->GetActorLocation(), A.Radius))
			{
				return true;
			}
		}
	}
	return false;
}

void ULyudDoorSubsystem::Tick(float DeltaTime)
{
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		// polled, never consumed: E belongs to several things at once; not while a screen is up or the hero is busy (DoorInView)
		if (ANpcTalkDirector::UsePressed(PC))
		{
			PlayerInteract();
		}
	}
	UpdatePrompt(UGameplayStatics::GetPlayerController(this, 0));
	AgentClock += DeltaTime;
	if (AgentClock >= 0.1f)
	{
		UpdateAgents(AgentClock);
		AgentClock = 0.f;
	}
}

void ULyudDoorSubsystem::Deinitialize()
{
	if (PromptShown != 0)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		PromptShown = 0;
	}
	Super::Deinitialize();
}

void ULyudDoorSubsystem::UpdatePrompt(const APlayerController* PC)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!UI)
	{
		return;
	}
	ALyudDoorBase* Door = PC ? DoorInView() : nullptr;
	if (Door)
	{
		// a talk offered (somebody in front of him) or going on has the E (UsePressed gives the door none then): no door line
		UWorld* World = GetWorld();
		if (!TalkDirector.IsValid() && World && World->GetTimeSeconds() >= TalkLookAt)
		{
			TalkLookAt = World->GetTimeSeconds() + 2.0;
			TActorIterator<ANpcTalkDirector> It(World);
			TalkDirector = It ? *It : nullptr;
		}
		if (const ANpcTalkDirector* Talk = TalkDirector.Get(); Talk && Talk->IsEngaged())
		{
			Door = nullptr;
		}
	}
	const int32 Want = !Door ? 0 : (Door->bLocked && !Door->IsOpen()) ? 3 : (Door->IsOpen() ? 2 : 1);
	if (Want == 0)
	{
		if (PromptShown != 0)
		{
			UI->SetPrompt(this, FText::GetEmpty());
			PromptShown = 0;
			PromptDoor.Reset();
		}
		return;
	}
	// written when it first comes or says something else (another door, opened, shut), again once the slot is free (another
	// line came up over ours and went: not taken back while it is up, or the two would trade the slot every frame), and after
	// a language switch while it is ours
	const UObject* LineOwner = UI->GetPromptOwner();
	const bool bChanged = Want != PromptShown || PromptDoor.Get() != Door;
	const bool bLangChanged = LineOwner == this && PromptLang != LyudText::Language();
	if (!bChanged && LineOwner && !bLangChanged)
	{
		return;
	}
	PromptShown = Want;
	PromptDoor = Door;
	PromptLang = LyudText::Language();
	static const TCHAR* const Keys[] = { TEXT(""), TEXT("ui.door.open"), TEXT("ui.door.close"), TEXT("ui.door.locked") };
	UI->SetPrompt(this, LyudText::Get(Keys[Want]));
}

void ULyudDoorSubsystem::UpdateAgents(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// pawns nobody plays are agents by themselves; others must register. New ones are looked for every 0.3 s (every
	// third update), not at every update: the sweep walks every pawn of the world and a pawn seldom appears
	if (--PawnSweepIn <= 0)
	{
		PawnSweepIn = 3;
		TSet<const AActor*>& Known = KnownScratch;
		Known.Reset();
		for (const FAgent& A : Agents)
		{
			Known.Add(A.Actor.Get());
		}
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			APawn* Pawn = *It;
			if (Pawn->IsPlayerControlled() || Known.Contains(Pawn))
			{
				continue;
			}
			Known.Add(Pawn);
			FAgent& A = Agents.AddDefaulted_GetRef();
			A.Actor = Pawn;
			A.Radius = BodyRadius(Pawn);
			A.LastPos = Pawn->GetActorLocation();
		}
		Known.Reset();   // no addresses kept past this call
	}
	// each door once: whether people pass it and a sphere (world) round its approach box; an agent outside the sphere
	// can't be in the box, so the transforms and the virtual box are skipped for it (the same answers, far cheaper)
	TArray<FDoorReach>& Reach = ReachScratch;
	Reach.Reset();
	for (const TWeakObjectPtr<ALyudDoorBase>& DoorPtr : Doors)
	{
		ALyudDoorBase* Door = DoorPtr.Get();
		if (!Door)
		{
			continue;
		}
		FDoorReach& R = Reach.AddDefaulted_GetRef();
		R.Door = Door;
		R.bPass = Door->CanNpcsPass();
		R.Centre = FVector::ZeroVector;
		R.Reach2 = -1.f;
		if (R.bPass)
		{
			const FTransform& T = Door->GetActorTransform();
			const FBox Way = Door->GetDoorwayLocalBox();
			const FBox Approach(Way.Min - FVector(160.f, 25.f, 150.f), Way.Max + FVector(160.f, 25.f, 50.f));
			R.Centre = T.TransformPosition(Approach.GetCenter());
			R.Reach2 = FMath::Square((Approach.GetExtent() * T.GetScale3D().GetAbs()).Size() + 1.f);
		}
	}
	for (int32 i = Agents.Num() - 1; i >= 0; --i)
	{
		FAgent& A = Agents[i];
		AActor* Actor = A.Actor.Get();
		const APawn* Pawn = Cast<APawn>(Actor);
		if (!Actor || (!A.bRegistered && Pawn && Pawn->IsPlayerControlled()))
		{
			for (const TWeakObjectPtr<ALyudDoorBase>& D : A.Holding)
			{
				if (D.IsValid())
				{
					D->ReleasePassage(Actor);
				}
			}
			Agents.RemoveAt(i);
			continue;
		}
		const FVector Pos = Actor->GetActorLocation();
		A.Velocity = (Pos - A.LastPos) / FMath::Max(DeltaTime, 1e-3f);
		A.LastPos = Pos;
		// a hidden body (a pooled townsperson gone indoors, a parked one) passes no door: it lets go of what it held
		const bool bHidden = Actor->IsHidden();
		if (bHidden && A.Holding.IsEmpty())
		{
			continue;
		}
		for (const FDoorReach& R : Reach)
		{
			ALyudDoorBase* Door = R.Door;
			const bool bNear = !bHidden && R.bPass && FVector::DistSquared(Pos, R.Centre) <= R.Reach2;
			if (!bNear && A.Holding.IsEmpty())
			{
				continue;
			}
			const bool bHolding = A.Holding.Contains(Door);
			// a hidden body lets go of its door at once: it doesn't move while hidden, and the door's own check of who
			// stands in its sweep (AnyBody) no longer counts it, so the door closes
			bool bWants = false;
			if (bNear)
			{
				const FTransform& T = Door->GetActorTransform();
				const FVector Local = T.InverseTransformPosition(Pos);
				const FVector LocalVel = T.InverseTransformVector(A.Velocity);
				const FBox Way = Door->GetDoorwayLocalBox();
				const FBox Approach(Way.Min - FVector(160.f, 25.f, 150.f), Way.Max + FVector(160.f, 25.f, 50.f));
				if (Approach.IsInside(Local))
				{
					const bool bInDoorway = FBox(Way.Min - FVector(A.Radius + 25.f, 0.f, 150.f), Way.Max + FVector(A.Radius + 25.f, 0.f, 50.f)).IsInside(Local);
					const float ToPlane = Way.GetCenter().X - Local.X;
					const bool bComing = LocalVel.X * ToPlane > 0.f && FMath::Abs(LocalVel.X) > 10.f;
					bWants = bInDoorway || bComing;
				}
			}
			if (bWants && (!bHolding || !Door->IsOpen()))
			{
				// (held but shut: the player or a script shut it in the walker's face, or it was unlocked since: asked again,
				// or the walker stood before it, "holding" a shut door, for as long as it wanted through)
				if (!bHolding)
				{
					A.Holding.Add(Door);
				}
				Door->RequestPassage(Actor);
			}
			else if (bWants && bHolding && !Door->IsOpen())
			{
				// shut on a body that holds it (the player's E, or it was locked when asked): asked again, or it waits there forever
				Door->RequestPassage(Actor);
			}
			else if (!bWants && bHolding)
			{
				A.Holding.Remove(Door);
				Door->ReleasePassage(Actor);
			}
		}
		A.Holding.RemoveAll([](const TWeakObjectPtr<ALyudDoorBase>& D) { return !D.IsValid(); });
	}
}

// ------------------------------------------------------------------ console

namespace
{
	TArray<ALyudDoorBase*> DoorsMatching(UWorld* World, const FString& Part)
	{
		TArray<ALyudDoorBase*> Out;
		if (const ULyudDoorSubsystem* S = ULyudDoorSubsystem::Get(World))
		{
			for (const TWeakObjectPtr<ALyudDoorBase>& D : S->GetDoors())
			{
				if (D.IsValid() && (Part.IsEmpty() || D->GetName().Contains(Part) || D->GetActorNameOrLabel().Contains(Part)))
				{
					Out.Add(D.Get());
				}
			}
		}
		return Out;
	}
}

static FAutoConsoleCommandWithWorldAndArgs GDoorList(TEXT("lyud.Door.List"), TEXT("lyud.Door.List [name part]: every door, open or not, its clear size"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		for (ALyudDoorBase* D : DoorsMatching(World, Args.IsValidIndex(0) ? Args[0] : FString()))
		{
			UE_LOG(LogTemp, Warning, TEXT("DOOR %s open %d openness %.2f locked %d clear %.0f x %.0f at %s"), *D->GetName(), D->IsOpen(),
				D->GetOpenness(), D->bLocked, D->GetClearWidth(), D->GetClearHeight(), *D->GetPassageCenter().ToString());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDoorToggle(TEXT("lyud.Door.Toggle"), TEXT("lyud.Door.Toggle <name part>: open or close those doors"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		for (ALyudDoorBase* D : DoorsMatching(World, Args.IsValidIndex(0) ? Args[0] : FString()))
		{
			D->Toggle(nullptr);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDoorLock(TEXT("lyud.Door.Lock"), TEXT("lyud.Door.Lock <name part> [1|0]: lock or unlock those doors"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		for (ALyudDoorBase* D : DoorsMatching(World, Args.IsValidIndex(0) ? Args[0] : FString()))
		{
			D->SetLocked(!Args.IsValidIndex(1) || FCString::Atoi(*Args[1]) != 0);
		}
	}));

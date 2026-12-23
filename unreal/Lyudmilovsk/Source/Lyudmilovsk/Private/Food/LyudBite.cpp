#include "Food/LyudBite.h"
#include "LyudPlayer.h"

#include "Food/BiteBeatsModel.h"
#include "Food/LyudHandUse.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/LyudSoundscape.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Photo/LyudPhoto.h"
#include "Sound/SoundBase.h"
#include "UI/LyudQuests.h"

namespace LyudBite
{
	/** Key poses in the yaw frame (forward, right, up from the eyes, cm); X of the rotation is the fork's tip / the cup's up. */
	const FVector RestPos(36.f, 11.f, -30.f);
	const FVector MouthPos(15.f, 2.5f, -8.f);

	/** A fork or a spoon laid by its plate (the meal put down) carries this tag: found there again, and gone with the plate. */
	const FName LaidTag(TEXT("LyudBiteLaid"));

	/** A utensil (or the fingers) brings a load from the dish to the mouth; Hand and Cup bring the dish itself. */
	bool HasLoad(ELyudUtensil U)
	{
		return U == ELyudUtensil::Fork || U == ELyudUtensil::Spoon || U == ELyudUtensil::Chopsticks || U == ELyudUtensil::Fingers;
	}
}

float ULyudBiteSubsystem::ScoopPhase() const
{
	if (!bActive || Phase != EPhase::Scoop)
	{
		return -1.f;
	}
	const float Dur = PhaseSeconds(Phase);
	return Dur > 0.f ? FMath::Clamp(PhaseT / Dur, 0.f, 1.f) : 1.f;
}

ULyudBiteSubsystem* ULyudBiteSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudBiteSubsystem>() : nullptr;
}

bool ULyudBiteSubsystem::BeginMeal(const FLyudMeal& InMeal)
{
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!Reach || Reach->IsBusy() || !InMeal.Dish.IsValid() || InMeal.Amount <= 0.f)
	{
		return false;
	}
	if (bActive)
	{
		Finish(false);
	}
	// one thing at the mouth at a time: a food or cigarette in the hand goes away first
	if (ULyudHandUse* Hand = ULyudHandUse::Get(this))
	{
		Hand->PutAway();
	}
	Meal = InMeal;
	MealHero = Hero;
	MealAssets.Reset();
	for (UObject* O : { (UObject*)Meal.LoadMesh, (UObject*)Meal.LoadMeshBig, (UObject*)Meal.LoadMaterial, (UObject*)Meal.UtensilMesh })
	{
		if (O) MealAssets.Add(O);
	}
	bActive = true;
	bPressed = bQueued = false;
	bLayEaten = bLaid = false;
	PressT = ChewLeft = 0.f;
	BiteCount = 0;
	StartLocation = Hero->GetActorLocation();
	// a fork laid by this plate at an earlier sitting is the one taken up again (the meal's own takes its place there)
	AActor* LaidBefore = nullptr;
	{
		TArray<AActor*> Kids;
		Meal.Dish->GetAttachedActors(Kids);
		for (AActor* Kid : Kids)
		{
			if (IsValid(Kid) && Kid->ActorHasTag(LyudBite::LaidTag))
			{
				LaidBefore = Kid;
				break;
			}
		}
	}
	TableWorld = TablePlace(LaidBefore);
	if (LaidBefore)
	{
		LaidBefore->Destroy();
	}
	DishHome = Meal.Dish->GetActorTransform();
	bEatenAfterPutDown = false;
	SipFrom = SipTo = Meal.Amount;
	// the bite's sound: a piece taken with the fingers has a chew to it, the rest off a fork or a spoon is soft
	BitePool = Meal.Utensil == ELyudUtensil::Fingers ? FName(TEXT("food_bite_chewy")) : FName(TEXT("food_bite_soft"));
	SpawnUtensil();
	if (Utensil)
	{
		Utensil->SetActorTransform(TableWorld);
	}
	// taken up from the table (the cup from its place, the fork from beside the plate), not put into the hand from nowhere
	Current = TableKey();
	StartPhase(EPhase::Take, 0.f);
	ShowMealPrompt(true);
	return true;
}

FTransform ULyudBiteSubsystem::TableKey() const
{
	return TableWorld.GetRelativeTransform(YawFrame());
}

FTransform ULyudBiteSubsystem::TablePlace(const AActor* LaidBefore) const
{
	const AActor* Dish = Meal.Dish.Get();
	if (!Dish)
	{
		return YawFrame();
	}
	if (Meal.Utensil == ELyudUtensil::Hand || Meal.Utensil == ELyudUtensil::Cup)
	{
		// the dish itself where it stands, in the held key's frame (X its up: PoseHand turns it by -90 in pitch)
		return FTransform(Dish->GetActorQuat() * FQuat(FRotator(-90.f, 0.f, 0.f)).Inverse(), Dish->GetActorLocation());
	}
	if (Meal.Utensil == ELyudUtensil::Fingers)
	{
		// the hand goes down to the dish first: over it, as a bite's way down
		return KeyFor(EPhase::Down) * YawFrame();
	}
	if (LaidBefore)
	{
		return LaidBefore->GetActorTransform();
	}
	// beside the plate on his right, flat on the table, the handle toward him and the tip a little in toward the plate
	// (where the guests lay theirs): the plate's size and the table's height from the dish's bounds, once
	const FTransform Yaw = YawFrame();
	const FVector Fwd = Yaw.GetRotation().GetForwardVector();
	const FVector Right = Yaw.GetRotation().GetRightVector();
	FVector Origin, Extent;
	Dish->GetActorBounds(false, Origin, Extent);
	const float Radius = FMath::Clamp((float)FMath::Max(Extent.X, Extent.Y), 5.f, 16.f);
	const FVector Grip = FVector(Origin.X, Origin.Y, Origin.Z - Extent.Z + 0.6f) + Right * (Radius + 3.f) - Fwd * 7.f;
	const FVector Tip = (Fwd * 0.96f - Right * 0.28f).GetSafeNormal();
	return FTransform(FRotationMatrix::MakeFromXZ(Tip, FVector::UpVector).ToQuat(), Grip);
}

void ULyudBiteSubsystem::ShowMealPrompt(bool bForce)
{
	// up when the meal starts; again only once the one slot is free after a door or a talk offer borrowed it (the line was gone
	// for the rest of the meal), and rewritten after a language switch only while it is still the meal's
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!UI)
	{
		return;
	}
	const UObject* LineOwner = UI->GetPromptOwner();
	if (!bForce && LineOwner && (LineOwner != this || MealPromptLang == LyudText::Language()))
	{
		return;
	}
	MealPromptLang = LyudText::Language();
	UI->SetPrompt(this, LyudText::Get(Meal.Utensil == ELyudUtensil::Cup ? TEXT("ui.eat.prompt_drink") : TEXT("ui.eat.prompt")));
}

void ULyudBiteSubsystem::EndMeal()
{
	if (bActive)
	{
		Finish(Meal.Amount <= 0.f);
	}
}

void ULyudBiteSubsystem::TakeBite(ELyudBiteSize InSize)
{
	if (bActive)
	{
		bQueued = true;
		QueuedSize = InSize;
	}
}

void ULyudBiteSubsystem::Deinitialize()
{
	if (bActive)
	{
		Finish(false);
	}
	Super::Deinitialize();
}

FTransform ULyudBiteSubsystem::YawFrame() const
{
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!Hero || !PC)
	{
		return FTransform::Identity;
	}
	return FTransform(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f), Hero->EyeLocation());
}

FTransform ULyudBiteSubsystem::KeyFor(EPhase P) const
{
	// rotations: X = the utensil's tip (Fork/Spoon) or the dish's up (Hand/Cup), in the yaw frame
	const bool bHeld = Meal.Utensil == ELyudUtensil::Hand || Meal.Utensil == ELyudUtensil::Cup;
	const bool bBig = Size == ELyudBiteSize::Big;
	switch (P)
	{
	case EPhase::Lay:
		// back to where it lay (Take goes from there to Rest: PoseHand blends from the table's key)
		return TableKey();
	case EPhase::PutDown:
	{
		// where the dish stood before the meal, in the yaw frame (PoseHand sets the dish to the key's rotation turned by
		// -90 pitch: the key's X is the dish's up)
		const FTransform Yaw = YawFrame();
		const FQuat DishRot = DishHome.GetRotation() * FQuat(FRotator(-90.f, 0.f, 0.f)).Inverse();
		return FTransform(Yaw.GetRotation().Inverse() * DishRot, Yaw.InverseTransformPosition(DishHome.GetLocation()));
	}
	case EPhase::Down:
	case EPhase::Scoop:
		if (!bHeld)
		{
			// over the plate (the dish's origin, a little off it bite by bite), the tines going down into it
			FVector At = YawFrame().InverseTransformPosition(Meal.Dish.IsValid() ? Meal.Dish->GetActorLocation() : FVector::ZeroVector);
			const float A = BiteCount * 2.4f;
			At += FVector(FMath::Cos(A) * 3.f, FMath::Sin(A) * 3.f - 2.f, P == EPhase::Scoop ? 2.5f : 7.f);
			const FVector Tip = FVector(0.55f, -0.25f, -0.8f).GetSafeNormal();
			return FTransform(FRotationMatrix::MakeFromXZ(Tip, FVector(0.f, -1.f, 0.f)).ToQuat(), At);
		}
		// a held dish has nothing to go down to: it comes up a little before the mouth
		return FTransform(FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector(1.f, 0.f, 0.f)).ToQuat(), LyudBite::RestPos + FVector(-6.f, -4.f, 8.f));
	case EPhase::Up:
	case EPhase::Mouth:
		if (Meal.Utensil == ELyudUtensil::Cup)
		{
			// the rim at the lips, the cup tipped toward the face (a gulp tips it further)
			const float Tilt = FMath::DegreesToRadians(bBig ? 62.f : 42.f);
			const FVector Up(-FMath::Sin(Tilt), 0.f, FMath::Cos(Tilt));
			return FTransform(FRotationMatrix::MakeFromXZ(Up, FVector(1.f, 0.f, 0.f)).ToQuat(),
				LyudBite::MouthPos + FVector(4.f, -1.5f, -Meal.DishHalfHeight * 0.8f));
		}
		if (bHeld)
		{
			return FTransform(FRotationMatrix::MakeFromXZ(FVector(-0.3f, -0.2f, 1.f).GetSafeNormal(), FVector(1.f, 0.f, 0.f)).ToQuat(),
				LyudBite::MouthPos + FVector(5.f, 0.f, -Meal.DishHalfHeight));
		}
		{
			// the tines at the lips: the fork points back at the mouth from the hand
			const FVector Tip = FVector(-0.75f, -0.55f, 0.35f).GetSafeNormal();
			return FTransform(FRotationMatrix::MakeFromXZ(Tip, FVector(0.f, 0.f, 1.f)).ToQuat(), LyudBite::MouthPos - Tip * 13.f);
		}
	default:
		if (bHeld)
		{
			return FTransform(FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector(1.f, 0.f, 0.f)).ToQuat(), LyudBite::RestPos);
		}
		return FTransform(FRotationMatrix::MakeFromXZ(FVector(0.75f, -0.5f, -0.35f).GetSafeNormal(), FVector(0.f, 0.f, 1.f)).ToQuat(), LyudBite::RestPos);
	}
}

float ULyudBiteSubsystem::PhaseSeconds(EPhase P) const
{
	const bool bBig = Size == ELyudBiteSize::Big;
	switch (P)
	{
	case EPhase::Down: return Meal.Utensil == ELyudUtensil::Cup ? 0.2f : 0.45f;
	case EPhase::Scoop: return LyudBite::HasLoad(Meal.Utensil) ? (bBig ? 0.55f : 0.3f) : 0.05f;
	case EPhase::Up: return 0.5f;
	case EPhase::Mouth: return Meal.Utensil == ELyudUtensil::Cup ? (bBig ? 1.3f : 0.7f) : 0.18f;
	case EPhase::Back: return 0.45f;
	case EPhase::Take: return 0.5f;
	case EPhase::Lay: return 0.45f;
	case EPhase::PutDown: return 0.5f;
	default: return 0.f;
	}
}

void ULyudBiteSubsystem::StartPhase(EPhase P, float)
{
	From = Current;
	Phase = P;
	PhaseT = 0.f;
	To = KeyFor(P);
}

void ULyudBiteSubsystem::Tick(float DeltaTime)
{
	TickJaw(DeltaTime);
	if (!bActive)
	{
		return;      // (the meal is over: only the last mouthful's jaw went on)
	}
	UWorld* World = GetWorld();
	AHeroCharacter* Hero = LyudPlayer::PawnHero(World);
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!Hero || !PC || !Meal.Dish.IsValid())
	{
		Finish(false);
		return;
	}
	if (FVector::Dist2D(Hero->GetActorLocation(), StartLocation) > LeaveDistance)
	{
		Finish(false);
		return;
	}
	if (Phase == EPhase::PutDown)
	{
		// carried back down onto the table: the meal ends once it stands there, with the saucer's (or the table's) touch
		PhaseT += DeltaTime;
		PoseHand(DeltaTime);
		if (PhaseT >= PhaseSeconds(EPhase::PutDown))
		{
			Play(TEXT("rest_clink"), 0.22f, DishHome.GetLocation());
			Finish(bEatenAfterPutDown, false);
		}
		return;
	}
	// the button, polled (never consumed); no eating while a screen is up
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	if (!(UI && UI->IsOpen()))
	{
		ShowMealPrompt(false);
	}
	// (nor with the camera at the eye: the left button is its shutter)
	const bool bDown = PC->IsInputKeyDown(EKeys::LeftMouseButton) && !(UI && UI->IsOpen()) && !ULyudPhoto::IsUp(World);
	ChewLeft = FMath::Max(0.f, ChewLeft - DeltaTime);

	PhaseT += DeltaTime;
	const float Dur = PhaseSeconds(Phase);
	switch (Phase)
	{
	case EPhase::Rest:
		// Q puts it down between bites: the fork, the spoon or the cup back, what is left stays on the plate for later (seated
		// at a table nothing else ended a meal before the plate was empty: E to get up waits while he eats)
		if (PC->WasInputKeyJustPressed(EKeys::Q) && !(UI && UI->IsOpen()) && !ULyudPhoto::IsUp(World))
		{
			UE_LOG(LogTemp, Display, TEXT("Bite: put down %s, left %.2f"), *Meal.Item.ToString(), Meal.Amount);
			// laid back where it was taken from, then the meal ends
			bLayEaten = false;
			StartPhase(EPhase::Lay, 0.f);
			break;
		}
		// a new bite: a press (held on from the last bite once the chewing allows it) or a queued one
		if ((bDown && !bPressed) || (bDown && bPressed && ChewLeft <= 0.f) || bQueued)
		{
			Size = bQueued ? QueuedSize : (bPressed ? ELyudBiteSize::Big : ELyudBiteSize::Small);
			PressT = bPressed ? ClickSeconds : 0.f;
			bPressed = bDown;
			bQueued = false;
			StartPhase(EPhase::Down, 0.f);
		}
		else if (!bDown)
		{
			bPressed = false;
		}
		break;
	case EPhase::Down:
		if (bPressed)
		{
			PressT += DeltaTime;
			bPressed = bDown;
			if (PressT >= ClickSeconds && bDown)
			{
				Size = ELyudBiteSize::Big;
			}
		}
		if (PhaseT >= Dur)
		{
			StartPhase(EPhase::Scoop, 0.f);
			To = KeyFor(EPhase::Scoop);
			if (LyudBite::HasLoad(Meal.Utensil) && Meal.Utensil != ELyudUtensil::Fingers && Meal.Dish.IsValid())
			{
				// the tines (the bowl of the spoon) touching the plate as they go into the food
				Play(TEXT("rest_clink"), 0.14f, Meal.Dish->GetActorLocation());
			}
		}
		break;
	case EPhase::Scoop:
		if (PhaseT >= Dur)
		{
			if (LoadC)
			{
				const bool bBigLoad = Size == ELyudBiteSize::Big && Meal.LoadMeshBig;
				if (Meal.LoadMesh)
				{
					LoadC->SetStaticMesh(bBigLoad ? Meal.LoadMeshBig : Meal.LoadMesh);
				}
				// a mesh of its own is made to size (a big bite on the small load's mesh is a bigger helping of it); the stand-in
				// engine sphere is 1 m across
				const float Base = Meal.LoadMesh ? 1.f : 0.035f;
				const float Big = Meal.LoadMesh ? 1.3f : 1.f, Small = Meal.LoadMesh ? 1.f : 0.55f;
				LoadC->SetRelativeScale3D(FVector(Base * (bBigLoad ? 1.f : (Size == ELyudBiteSize::Big ? Big : Small))));
				LoadC->SetVisibility(true);
			}
			// what the fork took is gone from the plate now, as it lifts (not later, while the fork is at the lips)
			if (LyudBite::HasLoad(Meal.Utensil) && Meal.OnBite)
			{
				Meal.OnBite(AmountAfterBite(), Size);
			}
			{
				// the jaw does not chew into the mouthful on its way up
				LyudBiteBeats::FJaw Jaw{ JawChewNext, JawOwed, JawSwallowIn, JawAgain };
				LyudBiteBeats::Expect(Jaw, PhaseSeconds(EPhase::Up));
				JawChewNext = Jaw.ChewNext;
			}
			StartPhase(EPhase::Up, 0.f);
		}
		break;
	case EPhase::Up:
		if (PhaseT >= Dur)
		{
			StartPhase(EPhase::Mouth, 0.f);
			ReachMouth();
		}
		break;
	case EPhase::Mouth:
		if (Meal.Utensil == ELyudUtensil::Cup && Meal.OnBite)
		{
			// the level goes down while the cup is tipped, not all at once at the rim
			const float A = Dur > 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(PhaseT / Dur, 0.f, 1.f)) : 1.f;
			Meal.OnBite(FMath::Lerp(SipFrom, SipTo, A), Size);
		}
		if (PhaseT >= Dur)
		{
			StartPhase(EPhase::Back, 0.f);
		}
		break;
	case EPhase::Back:
		if (PhaseT >= Dur)
		{
			Current = KeyFor(EPhase::Rest);
			if (Meal.Amount <= 0.f)
			{
				// the plate is empty: the fork (the cup) is laid down before the meal ends
				bLayEaten = true;
				StartPhase(EPhase::Lay, 0.f);
				break;
			}
			StartPhase(EPhase::Rest, 0.f);
			// still held from the last bite: the next big one follows when the chewing allows
			bPressed = bDown && bPressed;
		}
		break;
	case EPhase::Take:
		// a click while it comes up is the first bite (a click on the dish began the meal and took one before)
		if (bDown)
		{
			bQueued = true;
			QueuedSize = ELyudBiteSize::Small;
		}
		if (PhaseT >= Dur)
		{
			Current = KeyFor(EPhase::Rest);
			StartPhase(EPhase::Rest, 0.f);
		}
		break;
	case EPhase::Lay:
		if (PhaseT >= Dur)
		{
			bLaid = true;
			Finish(bLayEaten);
			return;
		}
		break;
	case EPhase::PutDown:
		break;      // (handled above)
	}
	PoseHand(DeltaTime);
}

float ULyudBiteSubsystem::AmountAfterBite() const
{
	const float Take = Size == ELyudBiteSize::Big ? Meal.BigBite : Meal.SmallBite;
	const float After = FMath::Max(0.f, Meal.Amount - Take);
	return After < 0.02f ? 0.f : After;
}

FVector ULyudBiteSubsystem::MouthAt() const
{
	return YawFrame().TransformPosition(LyudBite::MouthPos);
}

void ULyudBiteSubsystem::ReachMouth()
{
	const float Before = Meal.Amount;
	Meal.Amount = AmountAfterBite();
	++BiteCount;
	if (LoadC)
	{
		LoadC->SetVisibility(false);
	}
	const bool bBig = Size == ELyudBiteSize::Big;
	LyudBiteBeats::FJaw Jaw{ JawChewNext, JawOwed, JawSwallowIn, JawAgain };
	if (Meal.Utensil == ELyudUtensil::Cup)
	{
		// nothing at the rim: the level goes down while it is tipped (Tick) and the swallow lands while it is (the jaw)
		SipFrom = Before;
		SipTo = Meal.Amount;
		LyudBiteBeats::Sip(Jaw, bBig, PhaseSeconds(EPhase::Mouth));
		ChewLeft = 0.2f;
	}
	else
	{
		// the bite at the lips; the chewing comes after it (the jaw), never on it
		Play(BitePool, bBig ? 0.75f : 0.55f, MouthAt());
		LyudBiteBeats::Bite(Jaw, Before - Meal.Amount);
		ChewLeft = bBig ? 1.4f : 0.7f;
	}
	JawChewNext = Jaw.ChewNext;
	JawOwed = Jaw.Owed;
	JawSwallowIn = Jaw.SwallowIn;
	JawAgain = Jaw.Again;
	if (Meal.OnBite && Meal.Utensil != ELyudUtensil::Cup)
	{
		Meal.OnBite(Meal.Amount, Size);
	}
	OnBite.Broadcast(Meal.Item, Size, Meal.Amount);
	if (Meal.Amount <= 0.f)
	{
		// "use" once per dish: where the order took it out of the pocket (the diner) that was its "use"; "eat" is the plate emptied
		if (Meal.bReportUse)
		{
			ULyudQuests::Notify(this, TEXT("use"), Meal.Item.ToString());
		}
		ULyudQuests::Notify(this, TEXT("eat"), Meal.Item.ToString());
	}
}

void ULyudBiteSubsystem::PoseHand(float)
{
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!Reach)
	{
		return;
	}
	const float Dur = PhaseSeconds(Phase);
	const float A = Dur > 0.f ? FMath::SmoothStep(0.f, 1.f, FMath::Clamp(PhaseT / Dur, 0.f, 1.f)) : 1.f;
	// the key poses follow the dish and the eyes, so the blend is redone every frame from the phase's two keys (taken up
	// from the table: its place there in the eyes' frame of this frame, so a turn of the head meanwhile doesn't drag it)
	if (Phase == EPhase::Take)
	{
		From = TableKey();
	}
	To = KeyFor(Phase);
	Current.Blend(From, To, A);
	Current.NormalizeRotation();

	const FTransform Yaw = YawFrame();
	const FVector ItemPos = Yaw.TransformPosition(Current.GetLocation());
	const FQuat ItemRot = Yaw.GetRotation() * Current.GetRotation();
	const FVector Axis = ItemRot.GetAxisX();
	const bool bHeld = Meal.Utensil == ELyudUtensil::Hand || Meal.Utensil == ELyudUtensil::Cup;

	FVector Palm, Finger, Normal;
	FReachShape Shape;
	if (bHeld)
	{
		// the hand round the dish from its right side, fingers forward round the far side
		AActor* Dish = Meal.Dish.Get();
		Dish->SetActorLocationAndRotation(ItemPos, ItemRot * FQuat(FRotator(-90.f, 0.f, 0.f)));
		const FVector Side = (Yaw.GetRotation().GetRightVector() - Axis * FVector::DotProduct(Axis, Yaw.GetRotation().GetRightVector())).GetSafeNormal();
		Normal = -Side;
		Finger = FVector::CrossProduct(Axis, Side).GetSafeNormal();
		if (FVector::DotProduct(Finger, Yaw.GetRotation().GetForwardVector()) < 0.f)
		{
			Finger = -Finger;
		}
		Palm = ItemPos + Side * (Meal.DishRadius + 1.f);
		Shape.AddCapsule(ItemPos, Axis, Meal.DishHalfHeight * 0.7f, Meal.DishRadius);
	}
	else if (Utensil && Meal.Utensil == ELyudUtensil::Fingers)
	{
		// a piece between the thumb and the fingers: the palm behind it, the fingers along the way the "tip" points
		Utensil->SetActorLocationAndRotation(ItemPos, ItemRot);
		const FVector Up = ItemRot.GetAxisZ();
		Normal = -FVector::CrossProduct(Up, Axis).GetSafeNormal();
		Finger = Axis;
		Palm = ItemPos - Axis * 6.f - Normal * 2.5f;
		Shape.AddCapsule(ItemPos + Meal.LoadOffset.X * Axis, Up, 1.5f, 2.2f);
	}
	else if (Utensil && Meal.Utensil == ELyudUtensil::Chopsticks)
	{
		// held like a pen a third of the way down: the fingers wrap the pair, the palm on their right
		Utensil->SetActorLocationAndRotation(ItemPos, ItemRot);
		const FVector Up = ItemRot.GetAxisZ();
		Normal = -FVector::CrossProduct(Up, Axis).GetSafeNormal();
		Finger = (Up * 0.6f + Axis * 0.4f).GetSafeNormal();
		Palm = ItemPos - Axis * 3.f - Normal * 1.6f;
		Shape.AddCapsule(ItemPos - Axis * 2.f, Axis, 6.f, 0.9f);
	}
	else if (Utensil)
	{
		Utensil->SetActorLocationAndRotation(ItemPos, ItemRot);
		// over the plate: the handle across the palm, the palm on the handle's right, the fingers closing over it from above
		const FVector Up = ItemRot.GetAxisZ();
		const FVector OverNormal = -FVector::CrossProduct(Up, Axis).GetSafeNormal();
		// at the lips the wrist turns (docs/diner.md "Open"): the palm up toward the face, the thumb along the handle toward
		// the tines or the bowl, the fingers curled under it, instead of the fist held over it that pointed the knuckles
		// at the mouth; blended in on the way up and out on the way back, every frame from the phase
		const float Turn = Phase == EPhase::Up ? A : Phase == EPhase::Mouth ? 1.f : Phase == EPhase::Back ? 1.f - A : 0.f;
		const FVector FaceUp = Yaw.GetRotation().RotateVector(FVector(-0.15f, -0.55f, 0.8f));
		FVector UnderNormal = (FaceUp - Axis * FVector::DotProduct(FaceUp, Axis)).GetSafeNormal();
		if (UnderNormal.IsNearlyZero())
		{
			UnderNormal = OverNormal;
		}
		Normal = FMath::Lerp(OverNormal, UnderNormal, Turn).GetSafeNormal();
		if (Normal.IsNearlyZero())
		{
			Normal = OverNormal;
		}
		// the fingers across the handle in the palm's plane; the thumb (normal x fingers) then lies along the handle
		const FVector UnderFinger = FVector::CrossProduct(Axis, Normal).GetSafeNormal();
		Finger = Turn > 0.f ? FMath::Lerp(Up, UnderFinger, Turn).GetSafeNormal() : Up;
		Finger = (Finger - Normal * FVector::DotProduct(Finger, Normal)).GetSafeNormal();
		if (Finger.IsNearlyZero())
		{
			Finger = Up;
		}
		Palm = ItemPos - Axis * 5.f - Normal * 1.4f;
		Shape.AddCapsule(ItemPos - Axis * 5.f, Axis, 5.f, 0.7f);
	}
	else
	{
		return;
	}
	// at the table (taken up, laid down) a fork or a spoon lies flat: the palm comes down onto the handle from above, the
	// fingers across it toward the plate, and turns to the held grip on the way up (the side grip's fingers point up, its
	// wrist went through the table)
	const float TableW = Utensil && Meal.Utensil != ELyudUtensil::Fingers && !bHeld
		? (Phase == EPhase::Take ? 1.f - A : Phase == EPhase::Lay ? A : 0.f) : 0.f;
	if (TableW > 0.f)
	{
		const FVector Down = -ItemRot.GetAxisZ();
		const FVector Across = -ItemRot.GetAxisY();
		FVector N = FMath::Lerp(Normal, Down, TableW).GetSafeNormal();
		if (N.IsNearlyZero())
		{
			N = Down;
		}
		FVector F = FMath::Lerp(Finger, Across, TableW);
		F = (F - N * FVector::DotProduct(F, N)).GetSafeNormal();
		if (!F.IsNearlyZero())
		{
			Normal = N;
			Finger = F;
			Palm = ItemPos - Axis * 5.f - Normal * 1.4f;
		}
	}
	const FTransform HoldFrame(Yaw.GetRotation(), Yaw.GetLocation());
	FHeroHoldPose H;
	H.Pos = HoldFrame.InverseTransformPosition(Palm);
	H.FingerDir = HoldFrame.InverseTransformVectorNoScale(Finger);
	H.PalmNormal = HoldFrame.InverseTransformVectorNoScale(Normal);
	H.PitchFollow = 0.f;
	H.Curl = 1.f;
	H.BlendTime = 0.2f;
	const FTransform PalmFrame(FRotationMatrix::MakeFromXZ(Finger, Normal).ToQuat(), Palm);
	H.Shape = Shape.Transformed(PalmFrame.Inverse());
	Reach->SetOverrideHold(H, this);
}

void ULyudBiteSubsystem::SpawnUtensil()
{
	if (!LyudBite::HasLoad(Meal.Utensil))
	{
		return;
	}
	const bool bFingers = Meal.Utensil == ELyudUtensil::Fingers;
	UWorld* World = GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Meal.Dish->GetActorTransform(), P);
	A->SetMobility(EComponentMobility::Movable);
	UStaticMesh* M = Meal.UtensilMesh;
	if (!M && !bFingers)
	{
		M = LoadObject<UStaticMesh>(nullptr, Meal.Utensil == ELyudUtensil::Spoon ? TEXT("/Game/Food/Meshes/SM_Spoon.SM_Spoon") : TEXT("/Game/Food/Meshes/SM_Fork.SM_Fork"));
	}
	UStaticMeshComponent* C = A->GetStaticMeshComponent();
	if (!M && !bFingers)
	{
		// no utensil mesh yet: a thin steel rod
		M = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		C->SetRelativeScale3D(FVector(0.012f, 0.012f, 0.19f));
	}
	C->SetStaticMesh(M);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	// a moving thing: out of Lumen (docs/benchmark.md)
	C->bAffectDynamicIndirectLighting = false;
	C->bAffectDistanceFieldLighting = false;
	UStaticMeshComponent* L = NewObject<UStaticMeshComponent>(A);
	L->SetupAttachment(A->GetRootComponent());
	L->SetStaticMesh(Meal.LoadMesh ? Meal.LoadMesh : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (!Meal.LoadMesh)
	{
		L->SetRelativeScale3D(FVector(0.035f));
	}
	if (Meal.LoadMaterial)
	{
		L->SetMaterial(0, Meal.LoadMaterial);
	}
	else if (UMaterialInstanceDynamic* MID = L->CreateDynamicMaterialInstance(0))
	{
		MID->SetVectorParameterValue(TEXT("Color"), Meal.LoadTint);
	}
	// the load rides on the tines (12 cm out from the grip), under the chopsticks' tips, between the fingers
	L->SetRelativeLocation(Meal.LoadOffset);
	L->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	L->SetCastShadow(false);
	L->bAffectDynamicIndirectLighting = false;
	L->bAffectDistanceFieldLighting = false;
	L->SetVisibility(false);
	L->RegisterComponent();
	Utensil = A;
	UtensilMeshC = C;
	LoadC = L;
}

void ULyudBiteSubsystem::TickJaw(float DeltaTime)
{
	if (JawChewNext < 0.f && JawSwallowIn < 0.f)
	{
		return;
	}
	if (!LyudPlayer::PawnHero(GetWorld()))
	{
		// flown off as a bird, the pawn gone: no jaw heard at the world's origin
		JawChewNext = JawSwallowIn = JawAgain = -1.f;
		JawOwed = 0.f;
		return;
	}
	LyudBiteBeats::FJaw Jaw{ JawChewNext, JawOwed, JawSwallowIn, JawAgain };
	const LyudBiteBeats::EJaw Heard = LyudBiteBeats::Step(Jaw, DeltaTime);
	JawChewNext = Jaw.ChewNext;
	JawOwed = Jaw.Owed;
	JawSwallowIn = Jaw.SwallowIn;
	JawAgain = Jaw.Again;
	if (Heard == LyudBiteBeats::EJaw::Chew)
	{
		Play(TEXT("food_chew"), 0.4f, MouthAt());
	}
	else if (Heard == LyudBiteBeats::EJaw::Swallow)
	{
		Play(TEXT("food_swallow"), 0.35f, MouthAt());
	}
}

void ULyudBiteSubsystem::Finish(bool bEaten, bool bPutDown)
{
	if (!bActive || (Phase == EPhase::PutDown && bPutDown))
	{
		return;
	}
	const bool bHeldDish = Meal.Utensil == ELyudUtensil::Hand || Meal.Utensil == ELyudUtensil::Cup;
	if (bPutDown && bHeldDish && Meal.Dish.IsValid() && MealHero.IsValid())
	{
		// a cup or a held dish is carried back down to where it stood (Tick), and the meal ends there: put back at once, it
		// jumped from the hand onto the table
		bEatenAfterPutDown = bEaten;
		StartPhase(EPhase::PutDown, 0.f);
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this); UI && UI->GetPromptOwner() == this)
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		return;
	}
	bActive = false;
	// the hero who was eating, not the player's pawn of this moment (a bird, when the player has just become one: the hand's
	// hold would stay on the hero for good)
	if (AHeroCharacter* Hero = MealHero.Get())
	{
		if (UHeroReachComponent* Reach = Hero->FindReach())
		{
			Reach->ClearOverrideHold(this);
		}
	}
	MealHero.Reset();
	AActor* Dish = Meal.Dish.Get();
	if (IsValid(Utensil) && !bLaid && IsValid(Dish) && Meal.Utensil != ELyudUtensil::Fingers && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		// cut short (he walked off, stood up, another meal began): the fork, the spoon or the chopsticks are back
		// where they were taken from at once, not gone with the meal (the plate he left had none by it when he looked back)
		Utensil->SetActorTransform(TableWorld);
		bLaid = true;
	}
	if (Utensil && bLaid && Dish && Meal.Utensil != ELyudUtensil::Fingers)
	{
		// laid by the plate: it stays there (taken up again by the next sitting at it) and goes with the plate (the waiter's
		// tray takes it along; a plate cleared away takes it too)
		if (LoadC)
		{
			LoadC->SetVisibility(false);
		}
		Utensil->Tags.AddUnique(LyudBite::LaidTag);
		Utensil->AttachToActor(Dish, FAttachmentTransformRules::KeepWorldTransform);
		Dish->OnDestroyed.AddUniqueDynamic(this, &ULyudBiteSubsystem::OnDishGone);
	}
	else if (Utensil)
	{
		Utensil->Destroy();
	}
	Utensil = nullptr;
	UtensilMeshC = nullptr;
	LoadC = nullptr;
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	if ((Meal.Utensil == ELyudUtensil::Fork || Meal.Utensil == ELyudUtensil::Spoon || (bLaid && Meal.Utensil == ELyudUtensil::Cup))
		&& Meal.Dish.IsValid())
	{
		// the fork on the plate's rim, the cup back on its saucer
		Play(TEXT("rest_clink"), Meal.Utensil == ELyudUtensil::Cup ? 0.22f : 0.3f, Meal.Dish->GetActorLocation());
	}
	bLaid = false;
	TFunction<void(float)> Done = MoveTemp(Meal.OnEnd);
	const float Left = bEaten ? 0.f : Meal.Amount;
	Meal = FLyudMeal();
	MealAssets.Reset();
	if (Done)
	{
		Done(Left);
	}
}

void ULyudBiteSubsystem::OnDishGone(AActor* Gone)
{
	if (!Gone)
	{
		return;
	}
	TArray<AActor*> Kids;
	Gone->GetAttachedActors(Kids);
	for (AActor* Kid : Kids)
	{
		if (IsValid(Kid) && Kid->ActorHasTag(LyudBite::LaidTag))
		{
			Kid->Destroy();
		}
	}
}

void ULyudBiteSubsystem::Play(FName Pool, float Volume, const FVector& Where) const
{
	// the soundscape's pools (imported one-shots, at the sliders, placed): /Game/Audio/Food/S_<kind>_NN these used to load
	// were never made, and every table meal was silent
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(Pool, Where, Volume);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GBiteTake(TEXT("lyud.Bite.Take"),
	TEXT("lyud.Bite.Take small|big: one bite of the meal being eaten (tests)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudBiteSubsystem* B = ULyudBiteSubsystem::Get(World))
		{
			B->TakeBite(Args.Num() > 0 && Args[0] == TEXT("big") ? ELyudBiteSize::Big : ELyudBiteSize::Small);
			UE_LOG(LogTemp, Display, TEXT("Bite: %s %s left %.2f"), *B->MealItem().ToString(), B->IsEating() ? TEXT("eating") : TEXT("idle"), B->AmountLeft());
		}
	}));

static FAutoConsoleCommandWithWorld GBiteStop(TEXT("lyud.Bite.Stop"), TEXT("lyud.Bite.Stop: ends the meal being eaten"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ULyudBiteSubsystem* B = ULyudBiteSubsystem::Get(World))
		{
			B->EndMeal();
		}
	}));

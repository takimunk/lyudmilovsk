// The townspeople eating at «Янтарь» (docs/restaurant.md "Townspeople"): whoever of the people's life sits at one of the seats that are
// not the hero's while eating out (the town life's eat_out at Content/Restaurant/seats.json) opens a menu card in both hands, orders after a
// while (a main, sometimes a drink), is served by the same waiter off the same pass, and eats it with a fork from the plate to the mouth,
// bite by bite. When they get up (the life moves them on) they pay (coins on the saucer) and the table is cleared. With nobody serving
// (closed) a partly eaten dish just stands before them.

#include "Restaurant/LyudRestaurant.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LyudMotion.h"
#include "People/LyudBodyAnim.h"
#include "People/PeopleLife.h"

namespace LyudRestGuests
{
	constexpr float ReadSeconds = 14.f;      // with the menu card before ordering
	constexpr float CardTakeSeconds = 1.3f;  // the hands to the card lying on the table and up with it (or back down)
	constexpr float BitePeriod = 7.f;        // one bite every so often
	constexpr float DrawCm = 2500.f;         // the hands are only posed near the camera
	constexpr float SipSeconds = 3.6f;       // a sip of the drink: to the cup, up to the lips, down, let go

	AStaticMeshActor* SpawnStatic(UWorld* World, UStaticMesh* M, const FTransform& At)
	{
		if (!M)
		{
			return nullptr;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At, SP);
		A->SetMobility(EComponentMobility::Movable);
		A->Tags.Add(TEXT("Restaurant"));
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		C->SetStaticMesh(M);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		return A;
	}
}

void ALyudRestDish::LeaveSaucerOnTable()
{
	if (SaucerLeft || !Under || !Under->GetStaticMesh() || !GetWorld())
	{
		return;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	SaucerLeft = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Under->GetComponentTransform(), P);
	if (SaucerLeft)
	{
		SaucerLeft->SetMobility(EComponentMobility::Movable);
		SaucerLeft->GetStaticMeshComponent()->SetStaticMesh(Under->GetStaticMesh());
		SaucerLeft->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Under->SetVisibility(false);
	}
}

void ALyudRestaurant::GuestLeft(FProp& P, bool bPaid)
{
	// the hands go back to the body's own clips (TickGuests posed them on the card or the fork; nothing else clears that)
	if (const ANpcBody* GuestBody = P.Body.Get())
	{
		if (ULyudBodyAnimInstance* GuestAnim = GuestBody->Mesh ? Cast<ULyudBodyAnimInstance>(GuestBody->Mesh->GetAnimInstance()) : nullptr)
		{
			GuestAnim->SetBikeRider(FBikeRiderPose());
		}
	}
	if (ALyudRestDish* D = P.Dish.Get())
	{
		if (bPaid)
		{
			Effect(TEXT("rest_coins"), D->GetActorLocation(), 0.4f);
		}
		D->Destroy();
	}
	if (ALyudRestDish* C = P.Cup.Get())
	{
		C->Destroy();
	}
	if (AStaticMeshActor* C = P.Card.Get())
	{
		C->Destroy();
	}
	if (AStaticMeshActor* LyingCard = P.CardDown.Get())
	{
		LyingCard->Destroy();
	}
	if (AStaticMeshActor* F = P.Fork.Get())
	{
		F->Destroy();
	}
	// what they ordered and hasn't been carried yet is not needed any more
	for (int32 I = Orders.Num() - 1; I >= 0; --I)
	{
		FOrder& O = Orders[I];
		if (O.bGuest && O.Seat == P.Seat && O.State != FOrder::EState::Carried)
		{
			if (ALyudRestDish* D = O.Dish.Get())
			{
				D->Destroy();
			}
			Orders.RemoveAt(I);
		}
	}
}

void ALyudRestaurant::TickProps()
{
	// who of the life is eating here now, at which seat (not the hero's)
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	TSet<int32> Seen;
	const float Now = GetWorld()->GetTimeSeconds();
	if (People && People->IsRunning())
	{
		// the eating-out activities' indices, once per run of the people's life (the town life's eat_out, the old eat_restaurant)
		const void* Run = People->GetSim();
		if (Run != EatActsRun)
		{
			EatActsRun = Run;
			EatActs.Reset();
			for (const TCHAR* ActName : { TEXT("eat_out"), TEXT("eat_restaurant") })
			{
				const int32 ActIx = People->FindActivity(ActName);
				if (ActIx >= 0)
				{
					EatActs.Add(ActIx);
				}
			}
		}
		const int32 N = People->NumPeople();
		for (int32 Id = 0; Id < N; ++Id)
		{
			// a cheap read first (no strings): only those eating out and in the hall get the full record
			int32 Act = -1;
			bool bDoing = false;
			EPersonPose ActPose = EPersonPose::Hidden;
			FVector Loc = FVector::ZeroVector;
			if (!People->GetActivityState(Id, Act, bDoing, ActPose, Loc) || !EatActs.Contains(Act))
			{
				continue;
			}
			const FVector LP = ToLocal(Loc);
			if (FVector2D(LP.X, LP.Y).Size() > HallR || FMath::Abs(LP.Z) > 1.5f)
			{
				continue;
			}
			FPersonInfo P;
			// seated by now
			if (!People->GetPerson(Id, P) || (P.State != TEXT("doing") && P.State != TEXT("settling")))
			{
				continue;
			}
			int32 Best = -1;
			float BestD = 90.f;
			for (int32 S = 0; S < Seats.Num(); ++S)
			{
				const float D = (float)FVector::Dist2D(ToWorld(Seats[S].At), P.Location);
				if (!Tables[Seats[S].Table].bHero && D < BestD)
				{
					BestD = D;
					Best = S;
				}
			}
			if (Best < 0)
			{
				continue;
			}
			Seen.Add(Best);
			// somebody else in the chair already (the one before got up and this one sat down between two looks, or the
			// one before's leaving is still put off for their hands): the one before leaves first, else this one carried on
			// with their card, dish and bite timing under the old person's id
			const int32 OldGuestIx = Props.IndexOfByPredicate([Best, Id](const FProp& Pr) { return Pr.Seat == Best && Pr.Person != Id; });
			if (OldGuestIx != INDEX_NONE)
			{
				// (the one before still eating there: two sitting so close that both come nearest this chair. The first keeps
				// it; their dish and card were made and destroyed every look else)
				int32 OldAct = -1;
				bool bOldDoing = false;
				EPersonPose OldPose = EPersonPose::Hidden;
				FVector OldLoc = FVector::ZeroVector;
				if (People->GetActivityState(Props[OldGuestIx].Person, OldAct, bOldDoing, OldPose, OldLoc) && bOldDoing
					&& EatActs.Contains(OldAct) && FVector::Dist2D(OldLoc, ToWorld(Seats[Best].At)) < 90.f)
				{
					continue;
				}
				GuestLeft(Props[OldGuestIx], true);
				Props.RemoveAt(OldGuestIx);
			}
			if (FProp* Known = Props.FindByPredicate([Best](const FProp& Pr) { return Pr.Seat == Best; }))
			{
				ANpcBody* NowBody = Cast<ANpcBody>(P.Actor);
				if (Known->Body.Get() != NowBody)
				{
					// another body drawn for them now: its hands start from where its own clip has them. The one before lets go of
					// the pose (it goes back to the town's pool and to somebody else: it walked on with its arms out to a card)
					if (Known->bHandsOn)
					{
						const ANpcBody* OldBody = Known->Body.Get();
						if (ULyudBodyAnimInstance* OldAnim = OldBody && OldBody->Mesh ? Cast<ULyudBodyAnimInstance>(OldBody->Mesh->GetAnimInstance()) : nullptr)
						{
							OldAnim->SetBikeRider(FBikeRiderPose());
						}
					}
					Known->bHandsSet = false;
					Known->bHandsOn = false;
					Known->HandW = 0.f;
					Known->HandWVel = 0.f;
					if (Known->SipT >= 0.f)
					{
						// mid-sip: the cup stands back where it stood
						if (ALyudRestDish* SipCup = Known->Cup.Get())
						{
							SipCup->SetActorTransform(SipCup->RestTransform());
						}
						Known->SipT = -1.f;
					}
				}
				Known->Body = NowBody;
				continue;
			}
			FProp Pr;
			Pr.Seat = Best;
			Pr.Person = Id;
			Pr.SatAt = Now;
			Pr.BiteT = (Id % 7) * 0.9f;
			Pr.Body = Cast<ANpcBody>(P.Actor);
			if (!bOpen || Waiter == EWaiter::Off)
			{
				// nobody to serve: a dish of theirs is just there, partly eaten
				TArray<const FLyudRestDishDef*> Mains;
				for (const FLyudRestDishDef& D : Menu())
				{
					if (!D.bFree && !D.IsCup() && D.Stages > 0 && (D.Section == TEXT("mains") || D.Section == TEXT("soups")))
					{
						Mains.Add(&D);
					}
				}
				if (Mains.Num() > 0)
				{
					const FLyudRestDishDef* Pick = Mains[(Id * 7 + Best) % Mains.Num()];
					Pr.Dish = SpawnDish(Pick->Id, PlaceTransform(Best, 0, *Pick), 0.35f + 0.1f * (Id % 6));
				}
				Pr.bOrdered = true;
			}
			else
			{
				// the menu card in their hands first
				Pr.Card = LyudRestGuests::SpawnStatic(GetWorld(), RestMesh(TEXT("SM_RT_MenuCard")), GuestCardRest(Best));
			}
			UE_LOG(LogTemp, Display, TEXT("RESTTEST guest %d sits at seat %d (table %s)"), Id, Best, *Tables[Seats[Best].Table].Id.ToString());
			Props.Add(Pr);
		}
	}
	for (int32 I = Props.Num() - 1; I >= 0; --I)
	{
		FProp& Pr = Props[I];
		if (!Seen.Contains(Pr.Seat))
		{
			// got up with the hands still easing off the fork or the card (TickGuests lets go over about a second): one more
			// round (2 s, at most twice) for them to come down, else GuestLeft snapped the arms to the clip mid-ease
			if (Pr.bHandsOn && Pr.HandW > 0.01f && Pr.LeaveWaits < 2)
			{
				++Pr.LeaveWaits;
				continue;
			}
			UE_LOG(LogTemp, Display, TEXT("RESTTEST guest %d leaves seat %d"), Pr.Person, Pr.Seat);
			GuestLeft(Pr, true);
			Props.RemoveAt(I);
			continue;
		}
		// done reading: the order (a main by their id, every other one a drink too), cooked like the hero's
		if (!Pr.bOrdered && Now - Pr.SatAt > LyudRestGuests::ReadSeconds * FMath::Max(WaitScale, 0.2f))
		{
			Pr.bOrdered = true;
			if (bKitchenClosing || !bOpen)
			{
				// too late: they only sit a while. The card is put down (TickGuests takes it back down to the table with the
				// hands; it was destroyed in them, and the hands sprang down from nothing)
				Pr.bCardPutDown = true;
				if (!Pr.bHandsOn)
				{
					LayGuestCardDown(Pr);
				}
				continue;
			}
			TArray<const FLyudRestDishDef*> Mains, Drinks;
			for (const FLyudRestDishDef& D : Menu())
			{
				if (!IsOnMenuToday(this, D) || D.bFree)
				{
					continue;
				}
				(D.IsCup() ? Drinks : Mains).Add(&D);
			}
			auto Add = [&](const FLyudRestDishDef* D) { AddOrder(D->Id, Pr.Seat, Now + D->Cook * WaitScale, true); };
			if (Mains.Num() > 0)
			{
				Add(Mains[(Pr.Person * 5 + Pr.Seat) % Mains.Num()]);
			}
			if (Drinks.Num() > 0 && (Pr.Person % 2) == 0)
			{
				Add(Drinks[Pr.Person % Drinks.Num()]);
			}
			// the card back down on the table with the hands, then let go: the waiter takes it with the food
			Pr.bCardPutDown = true;
			if (!Pr.bHandsOn)
			{
				LayGuestCardDown(Pr);
			}
			UE_LOG(LogTemp, Display, TEXT("RESTTEST guest %d orders"), Pr.Person);
		}
	}
}

void ALyudRestaurant::ReleaseGuestHands(FProp& Pr)
{
	// a sip under way: the cup stands back where it stood
	if (Pr.SipT >= 0.f)
	{
		if (ALyudRestDish* SipCup = Pr.Cup.Get())
		{
			SipCup->SetActorTransform(SipCup->RestTransform());
		}
		Pr.SipT = -1.f;
	}
	if (Pr.bHandsOn)
	{
		if (const ANpcBody* HandsBody = Pr.Body.Get())
		{
			if (ULyudBodyAnimInstance* HandsAnim = HandsBody->Mesh ? Cast<ULyudBodyAnimInstance>(HandsBody->Mesh->GetAnimInstance()) : nullptr)
			{
				HandsAnim->SetBikeRider(FBikeRiderPose());
			}
		}
		Pr.bHandsOn = false;
		// what was in the hands is put down on the table, not left hanging in the air where the hands let go (the card flat
		// at their place as it was dealt, the fork beside the plate, its handle toward them)
		if (Seats.IsValidIndex(Pr.Seat))
		{
			const FSeat& DownSeat = Seats[Pr.Seat];
			if (AStaticMeshActor* DownCard = Pr.Card.Get())
			{
				DownCard->SetActorTransform(GuestCardRest(Pr.Seat));
			}
			AStaticMeshActor* DownFork = Pr.Fork.Get();
			const ALyudRestDish* DownDish = Pr.Dish.Get();
			if (DownFork && DownDish)
			{
				const float DownA = FMath::DegreesToRadians(DownSeat.Yaw);
				const FVector DownFwd = (ToWorld(DownSeat.At + FVector(FMath::Cos(DownA), FMath::Sin(DownA), 0.f)) - ToWorld(DownSeat.At)).GetSafeNormal2D();
				const FVector DownRight = FVector::CrossProduct(FVector::UpVector, DownFwd).GetSafeNormal();
				const FVector DishAt = DownDish->RestTransform().GetLocation();
				DownFork->SetActorLocationAndRotation(FVector(DishAt.X, DishAt.Y, ToWorld(DownSeat.Place).Z + 0.5f) + DownRight * 16.f - DownFwd * 9.f,
					FRotationMatrix::MakeFromXZ(DownFwd, FVector::UpVector).ToQuat());
			}
		}
	}
	// (the card lies at its rest now: next time the hands reach for it there first. Ordered: let go of it for good)
	Pr.CardHold = 0.f;
	if (Pr.bCardPutDown)
	{
		LayGuestCardDown(Pr);
	}
	Pr.HandW = 0.f;
	Pr.HandWVel = 0.f;
	Pr.bHandsSet = false;
}

FTransform ALyudRestaurant::GuestCardRest(int32 SeatIx) const
{
	if (!Seats.IsValidIndex(SeatIx))
	{
		return FTransform::Identity;
	}
	const FSeat& CardSeat = Seats[SeatIx];
	const float CardA = FMath::DegreesToRadians(CardSeat.Yaw);
	const FVector CardFwd = (ToWorld(CardSeat.At + FVector(FMath::Cos(CardA), FMath::Sin(CardA), 0.f)) - ToWorld(CardSeat.At)).GetSafeNormal2D();
	const FVector CardRight = FVector::CrossProduct(FVector::UpVector, CardFwd).GetSafeNormal();
	// (the same frame TickGuests holds it in, laid flat: taken up or put down, it doesn't turn on the table)
	return FTransform(FRotationMatrix::MakeFromZX(FVector::UpVector, CardRight).ToQuat(), ToWorld(CardSeat.Place));
}

void ALyudRestaurant::LayGuestCardDown(FProp& Pr)
{
	if (AStaticMeshActor* LaidCard = Pr.Card.Get())
	{
		LaidCard->SetActorTransform(GuestCardRest(Pr.Seat));
		Pr.CardDown = LaidCard;
	}
	Pr.Card.Reset();
	Pr.CardHold = 0.f;
}

void ALyudRestaurant::TickGuests(float DeltaTime)
{
	// the hands (the bike rider's arm IK on their body): the card held up to read by its side edges, then the fork between the
	// plate and the mouth with the other hand resting on the table, and both resting there while they wait for the food or
	// have eaten it. The grips spring from place to place and the pose eases in and out (LyudMotion): set at once, the arms
	// jumped from the lap up to the card, back, and up to the fork in one frame, and dropped the same way
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	FVector Cam = FVector::ZeroVector;
	FRotator CamRot;
	if (PC)
	{
		PC->GetPlayerViewPoint(Cam, CamRot);
	}
	if (!People)
	{
		return;
	}
	const bool bSmooth = LyudMotion::Smooth();
	// (the bones' names made once: from text they were hashed and looked up in the name table per guest every frame)
	static const FName GuestHeadBone(TEXT("head"));
	static const FName GuestHandBones[2] = { TEXT("hand_l"), TEXT("hand_r") };
	for (FProp& Pr : Props)
	{
		ANpcBody* Body = Pr.Body.Get();
		ULyudBodyAnimInstance* Anim = Body && Body->Mesh ? Cast<ULyudBodyAnimInstance>(Body->Mesh->GetAnimInstance()) : nullptr;
		if (!Anim)
		{
			continue;
		}
		const FSeat& S = Seats[Pr.Seat];
		// still sitting here (the seats are looked at every 2 s only: one who had got up walked off with an arm stretched back to
		// the plate) and near enough for the hands to be seen
		int32 NowAct = -1;
		bool bNowDoing = false;
		EPersonPose NowPose = EPersonPose::Hidden;
		FVector NowLoc = FVector::ZeroVector;
		const bool bAtTable = People->GetActivityState(Pr.Person, NowAct, bNowDoing, NowPose, NowLoc) && bNowDoing && EatActs.Contains(NowAct)
			&& NowPose != EPersonPose::Hidden && FVector::Dist2D(NowLoc, ToWorld(S.At)) < 90.f
			&& FVector::Dist(Body->GetActorLocation(), Cam) <= LyudRestGuests::DrawCm;
		const float WantW = bAtTable ? 1.f : 0.f;
		ALyudRestDish* Cup = Pr.Cup.Get();
		if (Pr.SipT >= 0.f && (!bAtTable || !Cup))
		{
			// they get up (or it was cleared) mid-sip: the cup stands back where it stood
			if (Cup)
			{
				Cup->SetActorTransform(Cup->RestTransform());
			}
			Pr.SipT = -1.f;
		}
		if (bSmooth)
		{
			Pr.HandW = FMath::Clamp(LyudMotion::Damp(Pr.HandW, WantW, Pr.HandWVel, 0.2f, DeltaTime), 0.f, 1.f);
		}
		else
		{
			Pr.HandW = WantW;
			Pr.HandWVel = 0.f;
		}
		if (!bAtTable && Pr.HandW < 0.01f)
		{
			// let go: the body's own clips again (not left frozen mid-bite)
			ReleaseGuestHands(Pr);
			continue;
		}
		const float A = FMath::DegreesToRadians(S.Yaw);
		// the building's frame -> the world: forward to the table, the sitter's right
		const FVector Fwd = (ToWorld(S.At + FVector(FMath::Cos(A), FMath::Sin(A), 0.f)) - ToWorld(S.At)).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
		const FVector Head = Body->Mesh->GetBoneLocation(GuestHeadBone);
		const FTransform CS = Body->Mesh->GetComponentTransform();

		// where each hand wants to be. At rest: on the table's near edge either side of the plate, palm down, the fingers a
		// little inward (the cup stands further in on the right). The life's Eat clip under it had them spooning air from the
		// bare table until the food came and after the plate was empty
		FVector WantGrip[2], WantAxis[2], WantPalm[2], WantFinger[2];
		float WantRadius[2], WantClose[2];
		const FVector TableTop = ToWorld(S.Place);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Sg = Side == 0 ? -1.f : 1.f;
			WantGrip[Side] = TableTop - Fwd * 10.f + Right * Sg * 19.f + FVector(0, 0, 1.f);
			// (the knuckles across, a little inward: the axis, palm and fingers square to each other)
			WantFinger[Side] = (Fwd - Right * Sg * 0.4f).GetSafeNormal();
			WantAxis[Side] = FVector::CrossProduct(FVector::UpVector, WantFinger[Side]).GetSafeNormal();
			WantPalm[Side] = -FVector::UpVector;
			WantRadius[Side] = 2.f;
			WantClose[Side] = 0.25f;
		}
		AStaticMeshActor* Card = Pr.Card.Get();
		// the card's face to the eyes (the cover's +Z), leaning back 45 degrees; "up the card" goes away and up
		FVector CardFace = (FVector::UpVector * 0.7f - Fwd * 0.7f).GetSafeNormal();
		FVector CardUp = (FVector::UpVector * 0.7f + Fwd * 0.7f).GetSafeNormal();
		// taken off the table and back: the hands go to its side edges where it lies (CardHold 0..0.35), then lift it to the
		// chest (..1); ordered, the same back down and let go there. How far it goes with the hands rather than lying at its
		// rest (CardCarry): it jumped from the table into the hands' first place (the clip's) the first frame, and was
		// destroyed in the hands when they ordered
		FTransform CardRest = FTransform::Identity;
		float CardCarry = 1.f;
		if (Card)
		{
			const float HoldWant = Pr.bCardPutDown ? 0.f : 1.f;
			if (!bSmooth)
			{
				Pr.CardHold = HoldWant;
			}
			else if (bAtTable)
			{
				Pr.CardHold = FMath::FInterpConstantTo(Pr.CardHold, HoldWant, DeltaTime, 1.f / LyudRestGuests::CardTakeSeconds);
			}
			if (Pr.bCardPutDown && Pr.CardHold <= 0.f)
			{
				LayGuestCardDown(Pr);
				Card = nullptr;
			}
		}
		ALyudRestDish* Dish = Pr.Dish.Get();
		AStaticMeshActor* Fork = Pr.Fork.Get();
		FVector ForkDir = FVector::ZeroVector;
		if (Card)
		{
			// open in front of the chest, a hand at the middle of each side edge (24 cm apart), the thumbs on the cover and
			// the fingers round the edge behind it (it was put 16 cm off the hands, past them, along its own face). Lying on
			// the table, flat: the hands' middle so the card's placement below gives back its rest
			CardRest = GuestCardRest(Pr.Seat);
			const float CardLift = FMath::SmoothStep(0.35f, 1.f, Pr.CardHold);
			CardCarry = FMath::SmoothStep(0.3f, 0.42f, Pr.CardHold);
			const float CardGrab = FMath::SmoothStep(0.18f, 0.3f, Pr.CardHold);
			CardFace = FMath::Lerp(FVector::UpVector, CardFace, CardLift).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			CardUp = FMath::Lerp(Fwd, CardUp, CardLift).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
			const FVector CardOnTable = CardRest.GetLocation() - Fwd * 6.f + FVector(0, 0, 0.6f);
			const FVector C = FMath::Lerp(CardOnTable, Head + Fwd * 30.f - FVector(0, 0, 34.f), CardLift);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const float Sg = Side == 0 ? -1.f : 1.f;
				WantGrip[Side] = C + Right * Sg * 12.f;
				WantAxis[Side] = CardUp;
				WantPalm[Side] = -Right * Sg;
				WantFinger[Side] = -CardFace;
				WantRadius[Side] = 0.6f;
				// (open as they reach for it lying there, closed on its edges before it leaves the table)
				WantClose[Side] = FMath::Lerp(0.3f, 0.9f, CardGrab);
			}
		}
		else if (Dish && !Dish->IsEmpty())
		{
			// (not while the right hand is at the cup: the food set down mid-sip waits for it, else a fork spawned now lay
			// in the middle of the plate, unheld, till the sip was done)
			if (!Fork && Pr.SipT < 0.f)
			{
				const FName U = Dish->GetDef().Utensil;
				const FName M = Dish->GetDef().IsCup() ? NAME_None : U == TEXT("spoon") || U == TEXT("teaspoon") ? FName(TEXT("SM_RT_Spoon"))
					: U == TEXT("chopsticks") ? FName(TEXT("SM_RT_Chopsticks")) : FName(TEXT("SM_RT_Fork"));
				Fork = M.IsNone() ? nullptr : LyudRestGuests::SpawnStatic(GetWorld(), RestMesh(M), Dish->GetActorTransform());
				Pr.Fork = Fork;
			}
		}
		else if (Fork)
		{
			// eaten: the fork is put away, the hands rest
			Fork->Destroy();
			Fork = nullptr;
		}
		if (!Card && Fork && Dish && Pr.SipT < 0.f)
		{
			// a bite: down to the plate (0..0.25), scoop (..0.35), up to the mouth (..0.55), there (..0.62), back down to rest
			// (..0.8). Each at their own pace (6-8.5 s a bite), so a table doesn't lift its forks together. Getting up, the
			// fork stays at rest in the hand and nothing more is eaten
			const float Period = LyudRestGuests::BitePeriod * (0.85f + 0.36f * FMath::Frac(float(Pr.Person) * 0.618034f));
			if (bAtTable)
			{
				Pr.BiteT += DeltaTime;
			}
			const float T = bAtTable ? FMath::Fmod(Pr.BiteT, Period) / Period : 0.9f;
			const FVector Plate = Dish->GetActorLocation() + FVector(0, 0, 5.f);
			const FVector Mouth = Head + Fwd * 9.f - FVector(0, 0, 6.f);
			const FVector Rest = Plate + FVector(0, 0, 8.f) + Right * 10.f - Fwd * 8.f;
			auto Smooth = [](float X, float A0, float A1) { return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((X - A0) / (A1 - A0), 0.f, 1.f)); };
			FVector Tip;
			if (T < 0.25f) { Tip = FMath::Lerp(Rest, Plate, Smooth(T, 0.f, 0.25f)); }
			else if (T < 0.35f) { Tip = Plate + Fwd * 2.f * Smooth(T, 0.25f, 0.35f); }
			else if (T < 0.55f) { Tip = FMath::Lerp(Plate, Mouth, Smooth(T, 0.35f, 0.55f)); }
			else if (T < 0.62f) { Tip = Mouth; }
			else { Tip = FMath::Lerp(Mouth, Rest, Smooth(T, 0.62f, 0.8f)); }
			if (bAtTable && T >= 0.55f && T - DeltaTime / Period < 0.55f)
			{
				Dish->SetLeft(Dish->GetLeft() - Dish->GetDef().SmallBite);
			}
			// the fork points from the hand at the tip: down onto the plate, back at the mouth near it
			const float AtMouth = Smooth(T, 0.4f, 0.55f) * (1.f - Smooth(T, 0.62f, 0.75f));
			ForkDir = FMath::Lerp((Fwd * 0.6f - FVector(0, 0, 0.8f) - Right * 0.2f).GetSafeNormal(), (-Fwd * 0.7f + FVector(0, 0, 0.3f) - Right * 0.5f).GetSafeNormal(), AtMouth).GetSafeNormal();
			const FVector Grip = Tip - ForkDir * 13.f;
			WantGrip[1] = Grip - ForkDir * 3.f;
			WantAxis[1] = ForkDir;
			WantPalm[1] = -FVector::CrossProduct(FVector::UpVector, ForkDir).GetSafeNormal();
			WantFinger[1] = FVector::UpVector;
			WantRadius[1] = 0.7f;
			WantClose[1] = 0.9f;
		}

		// a sip of the drink now and then, each on their own timer, with the right hand while it is free (no card, no fork: they
		// wait for the food, have eaten it, or only drink): out to the cup, round it, up to the lips and tipped, down, let go,
		// back to the table's edge. The drink goes down a little each time. Before, an ordered drink was never touched
		FQuat CupTilt = FQuat::Identity;
		bool bCupInHand = false;
		float Carry = 0.f;
		if (Pr.SipIn < 0.f)
		{
			Pr.SipIn = 5.f + 12.f * FMath::Frac(float(Pr.Person) * 0.754877f);
		}
		if (Pr.SipT < 0.f && bAtTable && !Card && !Fork && Cup && !Cup->IsEmpty())
		{
			Pr.SipIn -= DeltaTime;
			if (Pr.SipIn <= 0.f)
			{
				Pr.SipT = 0.f;
				Cup->LeaveSaucerOnTable();
			}
		}
		if (Pr.SipT >= 0.f && Cup)
		{
			const float Was = Pr.SipT;
			Pr.SipT += DeltaTime / LyudRestGuests::SipSeconds;
			const float St = FMath::Min(Pr.SipT, 1.f);
			auto SipEase = [St](float A0, float A1) { return FMath::SmoothStep(0.f, 1.f, FMath::Clamp((St - A0) / (A1 - A0), 0.f, 1.f)); };
			// the grip is the cup's own axis (the hand closes round it from its right side, the palm on it)
			const FTransform& CupRest = Cup->RestTransform();
			const float CupR = FMath::Clamp(Cup->Radius(), 2.f, 5.f);
			const FVector AtLips = Head + Fwd * (10.f + CupR) - FVector(0, 0, 9.f);
			const float Reach = SipEase(0.f, 0.22f) * (1.f - SipEase(0.88f, 1.f));     // the hand from the table's edge and back
			const float Lift = SipEase(0.30f, 0.50f) * (1.f - SipEase(0.64f, 0.78f));    // the cup off the table to the lips
			const float Tipped = SipEase(0.42f, 0.52f) * (1.f - SipEase(0.60f, 0.68f));   // tipped toward the face there
			const float Grab = SipEase(0.18f, 0.26f) * (1.f - SipEase(0.84f, 0.90f));
			// how far the cup goes with the sprung hand rather than standing at its rest: taken over while the hand is
			// still on it (0.24..0.30) and handed back after it is down again (0.78..0.84). Snapped to the hand at once, the
			// cup jumped the spring's lag (a few cm) as it was taken and set down
			Carry = SipEase(0.24f, 0.30f) * (1.f - SipEase(0.78f, 0.84f));
			CupTilt = FQuat(Right, -FMath::DegreesToRadians(35.f) * Tipped);
			const FVector CupGrip = FMath::Lerp(CupRest.GetLocation(), AtLips, Lift);
			WantGrip[1] = FMath::Lerp(WantGrip[1], CupGrip, Reach);
			WantAxis[1] = FMath::Lerp(WantAxis[1], CupTilt.RotateVector(FVector::UpVector), Reach).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			WantPalm[1] = FMath::Lerp(WantPalm[1], -Right, Reach).GetSafeNormal(UE_SMALL_NUMBER, -Right);
			WantFinger[1] = FMath::Lerp(WantFinger[1], CupTilt.RotateVector(Fwd), Reach).GetSafeNormal(UE_SMALL_NUMBER, Fwd);
			WantRadius[1] = FMath::Lerp(WantRadius[1], CupR, Reach);
			WantClose[1] = FMath::Lerp(WantClose[1], 1.f, Grab);
			bCupInHand = St > 0.24f && St < 0.84f;
			if (Was < 0.58f && Pr.SipT >= 0.58f)
			{
				Cup->SetLeft(Cup->GetLeft() - Cup->GetDef().SmallBite);
			}
			if (Was < 0.84f && Pr.SipT >= 0.84f)
			{
				Cup->SetActorTransform(CupRest);     // set down: let go of it where it stood
			}
			if (Pr.SipT >= 1.f)
			{
				Pr.SipT = -1.f;
				++Pr.Sips;
				Pr.SipIn = 14.f + 16.f * FMath::Frac(float(Pr.Person) * 0.618034f + float(Pr.Sips) * 0.381966f);
			}
		}

		// the grips spring there (from where the body's own clip has the hands, the first frame)
		if (!Pr.bHandsSet)
		{
			for (int32 Side = 0; Side < 2; ++Side)
			{
				Pr.HandAt[Side] = Body->Mesh->GetBoneIndex(GuestHandBones[Side]) != INDEX_NONE ? Body->Mesh->GetBoneLocation(GuestHandBones[Side]) : WantGrip[Side];
				Pr.HandVel[Side] = FVector::ZeroVector;
			}
			Pr.bHandsSet = true;
		}
		FBikeRiderPose Pose;
		Pose.Weight = Pr.HandW;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (bSmooth)
			{
				Pr.HandAt[Side] = LyudMotion::Damp(Pr.HandAt[Side], WantGrip[Side], Pr.HandVel[Side], 0.12f, DeltaTime);
			}
			else
			{
				Pr.HandAt[Side] = WantGrip[Side];
				Pr.HandVel[Side] = FVector::ZeroVector;
			}
			FBikeRiderPose::FHand& H = Pose.Hands[Side];
			H.Weight = 1.f;
			H.Grip = CS.InverseTransformPosition(Pr.HandAt[Side]);
			H.Axis = CS.InverseTransformVectorNoScale(WantAxis[Side]);
			H.PalmNormal = CS.InverseTransformVectorNoScale(WantPalm[Side]);
			H.FingerDir = CS.InverseTransformVectorNoScale(WantFinger[Side]);
			H.Radius = WantRadius[Side];
			H.Close = WantClose[Side];
		}
		// what they hold goes with the hands, not ahead of them
		if (Card)
		{
			// the lower half of the side edges in the hands; the cover's back face is the mesh's origin
			const FVector Mid = (Pr.HandAt[0] + Pr.HandAt[1]) * 0.5f;
			const FVector CardHeldAt = Mid + CardUp * 6.f - CardFace * 0.6f;
			const FQuat CardHeldRot = FRotationMatrix::MakeFromZX(CardFace, Right).ToQuat();
			Card->SetActorLocationAndRotation(FMath::Lerp(CardRest.GetLocation(), CardHeldAt, CardCarry), FQuat::Slerp(CardRest.GetRotation(), CardHeldRot, CardCarry));
		}
		else if (Fork && !ForkDir.IsZero())
		{
			Fork->SetActorLocationAndRotation(Pr.HandAt[1] + ForkDir * 1.f, FRotationMatrix::MakeFromXZ(ForkDir, FVector::UpVector).ToQuat());
		}
		if (bCupInHand && Cup)
		{
			// the cup's middle is its root and the grip's axis: it goes with the sprung hand
			Cup->SetActorLocationAndRotation(FMath::Lerp(Cup->RestTransform().GetLocation(), Pr.HandAt[1], Carry), CupTilt * Cup->RestTransform().GetRotation());
		}
		Anim->SetBikeRider(Pose);
		Pr.bHandsOn = true;
	}
}

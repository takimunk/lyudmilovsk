#include "People/LyudHandOff.h"
#include "Audio/LyudSoundscape.h"
#include "BottleItem.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGoodsItem.h"
#include "LyudInventory.h"
#include "NpcDialogue.h"
#include "People/PeopleLife.h"

namespace LyudHandOffImpl
{
	/** The farthest a person may stand from the hero for a hand-off to be shown (ANpcBody::ReachToward's own reach). */
	constexpr double NearCm = 260.0;
	/** Seconds a hand-off waits for the hero's hand to be free before it is let go unshown. */
	constexpr float WaitFor = 4.f;
	/** NpcGives: the person's hand is out (with the thing in it) this long before his hand goes for it. */
	constexpr float NpcHandOut = 0.7f;
	/** How long their hand stays out: until his fingers have closed on it (UHeroReachComponent::Pick: 1.55 s) and a little. */
	constexpr float NpcHoldOut = 2.8f;
	/** HeroGives: his hand held out, then the thing passes over in PassTime, and is gone from their hand KeepFor later. */
	constexpr float HeroHoldOut = 1.3f;
	constexpr float PassTime = 0.3f;
	constexpr float KeepFor = 1.5f;
	/** The coins: a moment after he paid (after the first thing's hand-over reach), for a few seconds. */
	constexpr float CoinsAfter = 1.6f;
	constexpr float CoinsStay = 3.5f;
	/** Seconds between two coins put down; after the last, how long they lie before his hand goes for them. */
	constexpr float CoinEvery = 0.24f;
	constexpr float SweepAfter = 0.5f;
	/** The sweep: the palm gets there in ~0.25 s (Touch's blend), the coins slide into it over SweepSlide, gone at the end. */
	constexpr float SweepReach = 0.25f;
	constexpr float SweepSlide = 0.3f;

	USkeletalMeshComponent* SkelOf(AActor* Body)
	{
		if (ANpcBody* Npc = Cast<ANpcBody>(Body))
		{
			return Npc->Mesh;
		}
		return Body ? Body->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	}

	/** Who wears a pooled body now (ANpcBody::GetWearer); 0 for any other actor. */
	uint32 WearerOf(const AActor* Body)
	{
		const ANpcBody* Npc = Cast<ANpcBody>(Body);
		return Npc ? Npc->GetWearer() : 0u;
	}

	FName HandOf(const AActor* Body)
	{
		static const FName HandR(TEXT("hand_r"));
		const ANpcBody* Npc = Cast<ANpcBody>(Body);
		return Npc ? Npc->ReachHandBone() : HandR;
	}

	/** The middle of the hand's palm (world) and the way out of it, as ANpcBody::PlaceMannerProp finds them. */
	bool PalmOf(const USkeletalMeshComponent* Mesh, FName Hand, float Scale, FVector& OutAt, FVector& OutOut)
	{
		static const FName HandL(TEXT("hand_l"));
		static const FName KnuckleN[2] = { TEXT("middle_01_l"), TEXT("middle_01_r") }, ThumbN[2] = { TEXT("thumb_01_l"), TEXT("thumb_01_r") },
			PinkyN[2] = { TEXT("pinky_01_l"), TEXT("pinky_01_r") };
		if (!Mesh)
		{
			return false;
		}
		const int32 I = Hand == HandL ? 0 : 1;
		if (Mesh->GetBoneIndex(Hand) == INDEX_NONE || Mesh->GetBoneIndex(KnuckleN[I]) == INDEX_NONE || Mesh->GetBoneIndex(ThumbN[I]) == INDEX_NONE
			|| Mesh->GetBoneIndex(PinkyN[I]) == INDEX_NONE)
		{
			return false;
		}
		const FVector H = Mesh->GetBoneLocation(Hand);
		const FVector Fingers = (Mesh->GetBoneLocation(KnuckleN[I]) - H).GetSafeNormal();
		const FVector ThumbWay = (Mesh->GetBoneLocation(ThumbN[I]) - Mesh->GetBoneLocation(PinkyN[I])).GetSafeNormal();
		OutOut = FVector::CrossProduct(Fingers, ThumbWay).GetSafeNormal() * (I == 1 ? 1.f : -1.f);
		OutAt = H + Fingers * (7.f * Scale) + OutOut * (2.5f * Scale);
		return true;
	}

	/** Moves Prop so its bounds sit on the palm (At, the way out of the palm Out) rather than through it. */
	void SitOnPalm(AActor* Prop, const FVector& At, const FVector& Out)
	{
		const FBox Box = Prop->GetComponentsBoundingBox(true);
		if (!Box.IsValid)
		{
			Prop->SetActorLocation(At);
			return;
		}
		const FVector Ext = Box.GetExtent();
		const double Half = FMath::Min3(Ext.X, Ext.Y, Ext.Z);
		Prop->AddActorWorldOffset(At + Out * Half - Box.GetCenter());
	}

	FReachItem ReachItemOf(AActor* Look, const FVector& HeroAt)
	{
		if (const ALyudGoodsItem* Goods = Cast<ALyudGoodsItem>(Look))
		{
			return Goods->MakeReachItem();
		}
		if (const ABottleItem* Bottle = Cast<ABottleItem>(Look))
		{
			return Bottle->MakeReachItem();
		}
		FReachItem Item;
		Item.Actor = Look;
		Item.Center = Look->GetComponentsBoundingBox(true).GetCenter();
		Item.Axis = FVector::UpVector;
		Item.Radius = 0.f;
		Item.Front = (HeroAt - Item.Center).GetSafeNormal2D();
		return Item;
	}

	/** The hero's right hand held out before him, palm up, the thing on it (a quest's "bring", a gift). */
	const FHeroHoldPose& OfferPose()
	{
		static const FHeroHoldPose Pose = []
		{
			FHeroHoldPose P;
			P.Pos = FVector(56.f, 8.f, -30.f);
			P.FingerDir = FVector(1.f, 0.f, -0.2f).GetSafeNormal();
			P.PalmNormal = FVector::UpVector;
			P.Curl = 0.35f;
			P.BlendTime = 0.4f;
			return P;
		}();
		return Pose;
	}
}

ULyudHandOff* ULyudHandOff::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudHandOff>() : nullptr;
}

void ULyudHandOff::NpcGives(AActor* Body, FName Item)
{
	if (!IsValid(Body) || Item.IsNone() || Gives.Num() >= 4)
	{
		return;
	}
	FGive& G = Gives.AddDefaulted_GetRef();
	G.Body = Body;
	G.Item = Item;
	G.Wearer = LyudHandOffImpl::WearerOf(Body);
}

bool ULyudHandOff::HeroGives(AActor* Body, FName Item, bool bReachIfDropped)
{
	if (Item.IsNone() || Gives.Num() >= 4)
	{
		return false;
	}
	FGive& G = Gives.AddDefaulted_GetRef();
	G.Body = Body;
	G.Item = Item;
	G.bHeroGives = true;
	G.bReachIfDropped = bReachIfDropped;
	G.Wearer = LyudHandOffImpl::WearerOf(Body);
	return true;
}

int32 ULyudHandOff::HeroGiveStage(FName Item) const
{
	for (const FGive& G : Gives)
	{
		if (G.bHeroGives && G.Item == Item)
		{
			// (phase 1 lasts while the hand comes out and is held out: the thing on the palm only once it is up)
			return G.Phase;
		}
	}
	return -1;
}

void ULyudHandOff::ShowChange(AActor* Server, const FVector& Where, int32 Count, float After)
{
	if (Count <= 0)
	{
		return;
	}
	bCoinsPending = true;
	bCoinReached = false;
	CoinServer = Server;
	CoinsAt = Where;
	CoinCount = FMath::Min(Count, 3);
	CoinsIn = After >= 0.f ? FMath::Max(After, 0.5f) : LyudHandOffImpl::CoinsAfter;
}

AActor* ULyudHandOff::SpawnProp(FName Item, const FVector& At) const
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	AActor* Prop = UI ? UI->SpawnHeld(Item, At) : nullptr;
	if (!Prop)
	{
		return nullptr;
	}
	// it rides on a hand: nothing to bump into or fall
	TInlineComponentArray<UPrimitiveComponent*> Prims(Prop);
	for (UPrimitiveComponent* P : Prims)
	{
		P->SetSimulatePhysics(false);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return Prop;
}

void ULyudHandOff::EndFront()
{
	if (Gives.Num() == 0)
	{
		return;
	}
	const FGive& G = Gives[0];
	AActor* Prop = G.Prop.Get();
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	// (not the one in his hand now: his reach put it there and puts it away)
	if (Prop && !(Reach && Reach->HeldItem() == Prop))
	{
		Prop->Destroy();
	}
	if (G.bHeroGives && Reach)
	{
		Reach->ClearHold(this);
	}
	if (G.bHeroGives && G.bReachIfDropped && !G.bTheyReached && Hero)
	{
		// given up before their hand came for it: they still put a hand out toward him
		ANpcBody* Npc = Cast<ANpcBody>(G.Body.Get());
		if (Npc && !Npc->IsHidden() && Npc->GetWearer() == G.Wearer && FVector::Dist2D(Npc->GetActorLocation(), Hero->GetActorLocation()) < 2.0 * LyudHandOffImpl::NearCm)
		{
			Npc->ReachToward(Hero->GetActorLocation(), 1.1f);
		}
	}
	Gives.RemoveAt(0);
}

void ULyudHandOff::Tick(float DeltaTime)
{
	TickCoins(DeltaTime);
	if (Gives.Num() == 0)
	{
		return;
	}
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Hero)
	{
		// (a bird now): nothing to hand to
		while (Gives.Num() > 0)
		{
			EndFront();
		}
		return;
	}
	FGive& G = Gives[0];
	if (G.bHeroGives)
	{
		TickHeroGives(G, Hero, DeltaTime);
	}
	else
	{
		TickNpcGives(G, Hero, DeltaTime);
	}
}

void ULyudHandOff::TickNpcGives(FGive& G, AHeroCharacter* Hero, float DeltaTime)
{
	AActor* Body = G.Body.Get();
	ANpcBody* Npc = Cast<ANpcBody>(Body);
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	// (a pooled body handed to somebody else, even within one frame of the life's: not the one who was giving)
	const bool bReworn = Npc && Npc->GetWearer() != G.Wearer;
	const bool bShown = Body && !Body->IsHidden() && !bReworn && FVector::Dist2D(Body->GetActorLocation(), Hero->GetActorLocation()) < LyudHandOffImpl::NearCm;
	if (!Reach || (!bShown && G.Phase < 2))
	{
		EndFront();
		return;
	}
	if (G.Phase == 0)
	{
		G.Waited += DeltaTime;
		// (both their hands on a newspaper, a spade, a rod: no free hand to hold it out in; waits as for his hand; and while a
		// screen is up, the diary opened at the counter: his reach for it ran under the page)
		const ULyudInventoryUI* GiveUI = ULyudInventoryUI::Get(this);
		if (Reach->IsBusy() || Hero->IsHandTaken() || (Npc && Npc->HandsFull()) || (GiveUI && GiveUI->IsOpen()))
		{
			if (G.Waited > LyudHandOffImpl::WaitFor)
			{
				EndFront();
			}
			return;
		}
		USkeletalMeshComponent* Skel = LyudHandOffImpl::SkelOf(Body);
		const FName Hand = LyudHandOffImpl::HandOf(Body);
		FVector At, Out;
		if (!LyudHandOffImpl::PalmOf(Skel, Hand, Npc ? Npc->GetBodyScale() : 1.f, At, Out))
		{
			EndFront();
			return;
		}
		AActor* Prop = SpawnProp(G.Item, At);
		if (!Prop)
		{
			EndFront();
			return;
		}
		LyudHandOffImpl::SitOnPalm(Prop, At, Out);
		Prop->AttachToComponent(Skel, FAttachmentTransformRules::KeepWorldTransform, Hand);
		G.Prop = Prop;
		if (Npc)
		{
			Npc->ReachToward(Hero->GetActorLocation(), LyudHandOffImpl::NpcHoldOut);
			Npc->GripReach(LyudHandOffImpl::NpcHoldOut);
		}
		G.Phase = 1;
		G.T = 0.f;
		return;
	}
	G.T += DeltaTime;
	AActor* Prop = G.Prop.Get();
	if (G.Phase == 1)
	{
		if (!Prop)
		{
			EndFront();
			return;
		}
		if (G.T < LyudHandOffImpl::NpcHandOut)
		{
			return;
		}
		// a screen came up while their hand was out (Tab, a shop again): his hand does not go for it under the page; it waits
		// as long as their hand stays out, then the hand-off is let go unshown (the thing is in the pocket already)
		if (const ULyudInventoryUI* TakeUI = ULyudInventoryUI::Get(this); TakeUI && TakeUI->IsOpen())
		{
			if (G.T > LyudHandOffImpl::NpcHoldOut)
			{
				EndFront();
			}
			return;
		}
		TWeakObjectPtr<ULyudHandOff> Self = this;
		const FVector At = Prop->GetActorLocation();
		if (!Reach->Take(LyudHandOffImpl::ReachItemOf(Prop, Hero->GetActorLocation()), [Self, At]
			{
				if (ULyudSoundscapeSubsystem* S = Self.IsValid() ? ULyudSoundscapeSubsystem::Get(Self.Get()) : nullptr)
				{
					S->PlayEffect(TEXT("diary_take"), At, 0.5f);
				}
			}))
		{
			EndFront();
			return;
		}
		G.Phase = 2;
		G.T = 0.f;
		return;
	}
	// his fingers have closed on it (it hangs on his hand now, or is already in the pocket): their hand opens, empty
	// (or they are gone, or their body was put back in the pool mid-way: hidden, maybe someone else's soon; a destroyed body
	// leaves the thing detached in the air)
	const bool bGone = !Body || Body->IsHidden() || bReworn;
	if (!Prop || Prop->GetAttachParentActor() != Body || G.T > 3.f || bGone)
	{
		if (Npc)
		{
			Npc->GripReach(0.f);
		}
		if (Prop && Reach->HeldItem() != Prop && Prop->GetAttachParentActor() != Hero)
		{
			Prop->Destroy();
		}
		Gives.RemoveAt(0);
	}
}

void ULyudHandOff::TickHeroGives(FGive& G, AHeroCharacter* Hero, float DeltaTime)
{
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Reach)
	{
		EndFront();
		return;
	}
	if (G.Phase == 0)
	{
		G.Waited += DeltaTime;
		if (!G.Body.IsValid())
		{
			// whom he is talking to (the quest's talk that took the thing is under way)
			G.Body = nullptr;
			if (UWorld* W = GetWorld())
			{
				TActorIterator<ANpcTalkDirector> Talk(W);
				G.Body = Talk ? const_cast<AActor*>((*Talk)->TalkingTo()) : nullptr;
			}
			G.Wearer = LyudHandOffImpl::WearerOf(G.Body.Get());
		}
		AActor* Body = G.Body.Get();
		const ANpcBody* Taker = Cast<ANpcBody>(Body);
		const bool bShown = Body && !Body->IsHidden() && (!Taker || Taker->GetWearer() == G.Wearer)
			&& FVector::Dist2D(Body->GetActorLocation(), Hero->GetActorLocation()) < LyudHandOffImpl::NearCm;
		// (both their hands on a newspaper, a spade, a rod: no free hand to take it with; waits as for his hand)
		if (!bShown || Reach->IsBusy() || Hero->IsHandTaken() || (Taker && Taker->HandsFull()))
		{
			if (G.Waited > (Body ? LyudHandOffImpl::WaitFor : 1.5f))
			{
				EndFront();
			}
			return;
		}
		G.Phase = 1;
		G.T = 0.f;
	}
	AActor* Body = G.Body.Get();
	ANpcBody* Npc = Cast<ANpcBody>(Body);
	// (a body put back in the pool is hidden, the thing on its hand would hang there in the air; he taken far off, a
	// teleport or a load, would draw it flying across the map)
	if (!Body || Body->IsHidden() || (Npc && Npc->GetWearer() != G.Wearer)
		|| (G.Phase < 3 && FVector::Dist2D(Body->GetActorLocation(), Hero->GetActorLocation()) > 2.0 * LyudHandOffImpl::NearCm))
	{
		EndFront();
		return;
	}
	G.T += DeltaTime;
	AActor* Prop = G.Prop.Get();
	if (G.Phase == 1)
	{
		// his hand out with it, palm up; their hand comes for it a moment later
		if (Reach->IsBusy())
		{
			EndFront();
			return;
		}
		Reach->SetHold(LyudHandOffImpl::OfferPose(), this, EHeroHoldPriority::Offer);
		if (!Prop && Reach->HoldIsFrom(this) && Reach->HoldWeight() > 0.9f)
		{
			// on the palm as it is drawn this frame (the hold's target is where it is going, not quite there yet: the thing
			// would hang off the fingers), else where the hold puts it
			static const FName HeroHand(TEXT("hand_r"));
			FVector At = Reach->HoldPalm(), Out = Reach->HoldNormal();
			FVector BoneAt, BoneOut;
			if (LyudHandOffImpl::PalmOf(Hero->GetMesh(), HeroHand, 1.f, BoneAt, BoneOut) && (BoneOut | Out) > 0.5)
			{
				At = BoneAt;
				Out = BoneOut;
			}
			Prop = SpawnProp(G.Item, At);
			if (!Prop)
			{
				EndFront();
				return;
			}
			LyudHandOffImpl::SitOnPalm(Prop, At, Out);
			Prop->AttachToComponent(Hero->GetMesh(), FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
			G.Prop = Prop;
			if (Npc)
			{
				Npc->ReachToward(Hero->GetActorLocation(), LyudHandOffImpl::HeroHoldOut + LyudHandOffImpl::PassTime + LyudHandOffImpl::KeepFor);
			}
			G.bTheyReached = true;
			G.T = 0.f;
		}
		if (!Prop)
		{
			if (G.T > 2.5f)
			{
				EndFront();
			}
			return;
		}
		if (G.T < LyudHandOffImpl::HeroHoldOut)
		{
			return;
		}
		Prop->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		G.From = Prop->GetActorLocation();
		Reach->ClearHold(this);
		G.Phase = 2;
		G.T = 0.f;
		return;
	}
	if (!Prop)
	{
		EndFront();
		return;
	}
	USkeletalMeshComponent* Skel = LyudHandOffImpl::SkelOf(Body);
	const FName Hand = LyudHandOffImpl::HandOf(Body);
	FVector At, Out;
	const bool bPalm = LyudHandOffImpl::PalmOf(Skel, Hand, Npc ? Npc->GetBodyScale() : 1.f, At, Out);
	if (G.Phase == 2)
	{
		// from his palm onto theirs
		if (!bPalm)
		{
			EndFront();
			return;
		}
		const float A = FMath::SmoothStep(0.f, 1.f, FMath::Min(G.T / LyudHandOffImpl::PassTime, 1.f));
		Prop->SetActorLocation(FMath::Lerp(G.From, At + Out * 2.f, A));
		if (A >= 1.f)
		{
			LyudHandOffImpl::SitOnPalm(Prop, At, Out);
			Prop->AttachToComponent(Skel, FAttachmentTransformRules::KeepWorldTransform, Hand);
			if (Npc)
			{
				Npc->GripReach(LyudHandOffImpl::KeepFor);
			}
			G.Phase = 3;
			G.T = 0.f;
		}
		return;
	}
	// in their hand for a moment, then gone (put away)
	if (G.T >= LyudHandOffImpl::KeepFor)
	{
		EndFront();
	}
}

AActor* ULyudHandOff::LayCoin(int32 Index)
{
	UWorld* World = GetWorld();
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!CoinMesh || !World || !Hero)
	{
		return nullptr;
	}
	const FVector To = (Hero->GetActorLocation() - CoinsAt).GetSafeNormal2D();
	const FVector Side(-To.Y, To.X, 0.0);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// a little pile pushed toward him: side by side, the last one on the others
	const FVector P = CoinsAt + Side * (3.2 * (Index % 2) - 1.6) + To * (2.0 * Index);
	AStaticMeshActor* Coin = World->SpawnActor<AStaticMeshActor>(P, FRotator(0.f, 37.f * Index, 0.f), Params);
	if (!Coin)
	{
		return nullptr;
	}
	Coin->SetMobility(EComponentMobility::Movable);
	UStaticMeshComponent* C = Coin->GetStaticMeshComponent();
	C->SetStaticMesh(CoinMesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->bAffectDynamicIndirectLighting = false;
	C->bAffectDistanceFieldLighting = false;
	C->MarkRenderStateDirty();
	// standing on the counter by its bottom
	const FBox Box = Coin->GetComponentsBoundingBox(true);
	if (Box.IsValid)
	{
		Coin->AddActorWorldOffset(FVector(0.0, 0.0, CoinsAt.Z - Box.Min.Z + 0.1 * Index));
	}
	return Coin;
}

void ULyudHandOff::ClearCoins()
{
	for (AActor* Coin : Coins)
	{
		if (IsValid(Coin))
		{
			Coin->Destroy();
		}
	}
	Coins.Reset();
	SweepT = -1.f;
}

void ULyudHandOff::TickCoins(float DeltaTime)
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (bCoinsPending)
	{
		CoinsIn -= DeltaTime;
		ANpcBody* Server = Cast<ANpcBody>(CoinServer.Get());
		if (!bCoinReached && CoinsIn <= 0.45f)
		{
			bCoinReached = true;
			// the hand goes down to the counter and stays over it while the coins are counted out
			if (Server && !Server->IsHidden())
			{
				Server->ReachTo(CoinsAt, 1.1f + LyudHandOffImpl::CoinEvery * (CoinCount - 1));
			}
		}
		if (CoinsIn <= 0.f)
		{
			bCoinsPending = false;
			if (!bCoinMeshTried)
			{
				bCoinMeshTried = true;
				CoinMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Birds/Items/SM_CorvidItem_Coin.SM_CorvidItem_Coin"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			}
			ClearCoins();
			CoinsLaid = 0;
			// a coin now and the rest one by one (below): laid while the server's hand is over the spot
			LayClock = LyudHandOffImpl::CoinEvery;
			CoinsLeft = LyudHandOffImpl::CoinsStay;
			if (!CoinMesh && Sound)
			{
				// (no look for the coins: the money is still heard on the counter)
				Sound->PlayEffect(TEXT("rest_coins"), CoinsAt, 0.5f);
			}
		}
	}
	if (!bCoinsPending && CoinMesh && CoinsLaid < CoinCount && CoinsLeft > 0.f)
	{
		LayClock += DeltaTime;
		if (LayClock >= LyudHandOffImpl::CoinEvery)
		{
			LayClock = 0.f;
			if (AActor* Coin = LayCoin(CoinsLaid))
			{
				Coins.Add(Coin);
				// each coin heard as it meets the counter (louder for the last: a little pile)
				if (Sound)
				{
					Sound->PlayEffect(TEXT("rest_clink"), Coin->GetActorLocation(), CoinsLaid + 1 == CoinCount ? 0.35f : 0.25f);
				}
			}
			++CoinsLaid;
			if (CoinsLaid >= CoinCount)
			{
				LayClock = 0.f;
			}
		}
		return;
	}
	if (Coins.Num() == 0)
	{
		return;
	}
	CoinsLeft -= DeltaTime;
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (SweepT < 0.f)
	{
		// they lie a moment, then his hand goes for them (when it is free: the bought thing's reach first). Not free in time,
		// walked off, or out of reach: they are simply gone (the purse counted them already)
		LayClock += DeltaTime;
		UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
		// the palm flat over the coins, fingers away from him, a few cm on his side of them (it gathers them toward itself),
		// only within an arm's length of the right shoulder (a hand waved short of them reads worse than none)
		bool bSweep = false;
		// (not under a screen opened meanwhile, the diary or the shop again: the touch would run under the page; nor for a
		// hero not shown, flying as the bird)
		const ULyudInventoryUI* SweepUI = ULyudInventoryUI::Get(this);
		if (LayClock >= LyudHandOffImpl::SweepAfter && Reach && !Reach->IsBusy() && Gives.Num() == 0 && !Hero->IsHidden()
			&& !(SweepUI && SweepUI->IsOpen()))
		{
			const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
			const FRotator Yaw(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f);
			const FVector Shoulder = Hero->EyeLocation() + Yaw.RotateVector(FVector(0.f, 17.f, -19.f));
			const FVector Away = (CoinsAt - Hero->GetActorLocation()).GetSafeNormal2D();
			bSweep = FVector::Dist(Shoulder, CoinsAt) < 82.f && (Away | Yaw.Vector()) > 0.2
				&& Reach->Touch(CoinsAt + FVector(0.0, 0.0, 3.5) - Away * 3.0, Away, -FVector::UpVector, 0.3f,
					LyudHandOffImpl::SweepReach + LyudHandOffImpl::SweepSlide + 0.15f, this);
		}
		if (bSweep)
		{
			SweepT = 0.f;
			for (int32 I = 0; I < Coins.Num() && I < 3; I++)
			{
				CoinFrom[I] = IsValid(Coins[I]) ? Coins[I]->GetActorLocation() : CoinsAt;
			}
		}
		else if (CoinsLeft <= 0.f)
		{
			ClearCoins();
		}
		return;
	}
	SweepT += DeltaTime;
	if (SweepT < LyudHandOffImpl::SweepReach || !Hero)
	{
		return;
	}
	// into the palm as it is (the touch holds it at the coins: they slide the last few cm to the heel of the hand)
	const UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	const FVector Palm = Reach && Reach->HasOverrideHold() ? Reach->HoldPalm() : CoinsAt;
	const float A = FMath::SmoothStep(0.f, 1.f, FMath::Min((SweepT - LyudHandOffImpl::SweepReach) / LyudHandOffImpl::SweepSlide, 1.f));
	for (int32 I = 0; I < Coins.Num() && I < 3; I++)
	{
		if (IsValid(Coins[I]))
		{
			FVector P = FMath::Lerp(CoinFrom[I], Palm, A);
			P.Z = FMath::Max(P.Z, CoinFrom[I].Z);
			Coins[I]->SetActorLocation(P);
		}
	}
	if (A >= 1.f)
	{
		// in the hand and into the pocket: a jingle
		if (Sound)
		{
			Sound->PlayEffect(TEXT("rest_coins"), Palm, 0.35f);
		}
		ClearCoins();
	}
}

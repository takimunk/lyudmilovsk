#include "City/LyudFairToys.h"

#include "Audio/LyudSoundscape.h"
#include "City/LyudFairGoods.h"
#include "Engine/World.h"
#include "Food/LyudBite.h"
#include "Food/LyudHandUse.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGoodsItem.h"
#include "LyudInventory.h"
#include "LyudText.h"

void ULyudFairToys::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	ULyudInventory* Inv = ULyudInventory::Get(World);
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	ULyudHandUse* Hand = ULyudHandUse::Get(World);
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!Inv || !UI || !Hand || !Hero)
	{
		return;
	}
	// the diary put a toy in the hand (or took it out, or put something else there)
	const FName Equipped = Inv->EquippedItem();
	const FLyudItemDef* Def = ULyudInventory::FindDef(Equipped);
	const bool bToy = Def && LyudFairGoods::IsToy(Def->Look);
	if (!Holding.IsNone() && (Holding != Equipped || Hand->HeldItem() != Holding))
	{
		if (Hand->HeldItem() == Holding)
		{
			Hand->PutAway();
		}
		Holding = NAME_None;
	}
	const ULyudBiteSubsystem* Meal = ULyudBiteSubsystem::Get(World);
	const UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (bToy && Holding.IsNone() && !UI->IsOpen() && Reach && !Reach->IsBusy() && !(Meal && Meal->IsEating()))
	{
		if (!HoldFromPocket(Equipped))
		{
			Inv->Equip(FName());
		}
	}
}

bool ULyudFairToys::HoldFromPocket(FName Id)
{
	UWorld* World = GetWorld();
	ULyudInventory* Inv = ULyudInventory::Get(World);
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	ULyudHandUse* Hand = ULyudHandUse::Get(World);
	const FLyudItemDef* Def = ULyudInventory::FindDef(Id);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	FLyudFairGrip Grip;
	if (!Inv || !UI || !Hand || !Def || !Pawn || Inv->Count(Id) < 1 || !LyudFairGoods::Grip(Id, Grip))
	{
		return false;
	}
	// out of sight under the hand until the hand has it (ULyudHandUse shows it then)
	ALyudGoodsItem* Goods = Cast<ALyudGoodsItem>(UI->SpawnHeld(Id, Pawn->GetActorLocation() - FVector(0.f, 0.f, 60.f)));
	if (!Goods)
	{
		return false;
	}
	const ELyudItemLook Look = Def->Look;
	FLyudHandThing T;
	T.Actor = Goods;
	T.Item = Id;
	T.InPalm = Grip.InPalm;
	T.Shape = Goods->GripShape();
	T.MouthFull = Grip.MouthFull;
	T.MouthEmpty = Grip.MouthEmpty;
	T.Carry = Grip.Carry;
	T.Mouth = Grip.Mouth;
	T.Push = Grip.Push;
	// nothing of it is used up: the uses only say when it is up before the face (a puff for the pinwheel, on and on while held)
	T.Small = T.Big = T.SteadyEach = 0.f;
	T.SteadyEvery = 0.7f;
	T.ToMouth = 0.45f;
	T.FromMouth = 0.5f;
	T.SmallAtLips = 0.5f;
	T.BigAtLips = 0.9f;
	T.Prompt = LyudText::Get(Look == ELyudItemLook::Pinwheel ? TEXT("ui.hand.prompt_blow")
		: Look == ELyudItemLook::Balloon ? TEXT("ui.hand.prompt_tug") : TEXT("ui.hand.prompt_lift"));
	TWeakObjectPtr<ALyudGoodsItem> Weak = Goods;
	if (Look == ELyudItemLook::Pinwheel)
	{
		T.OnUse = [Weak](ELyudMouthUse Kind, float, float)
		{
			ALyudGoodsItem* G = Weak.Get();
			ULyudFairToyMotion* Wheel = G ? G->FindComponentByClass<ULyudFairToyMotion>() : nullptr;
			if (!Wheel)
			{
				return;
			}
			Wheel->Blow(Kind == ELyudMouthUse::Big ? 1.6f : Kind == ELyudMouthUse::Steady ? 0.8f : 1.f);
			if (ULyudSoundscapeSubsystem* S = ULyudSoundscapeSubsystem::Get(G))
			{
				S->PlayEffect(TEXT("smoke_exhale"), Wheel->GetComponentLocation(), Kind == ELyudMouthUse::Steady ? 0.25f : 0.35f);
			}
		};
	}
	TWeakObjectPtr<ULyudFairToys> Self = this;
	T.OnPutAway = [Self, Id](float)
	{
		ULyudFairToys* S = Self.Get();
		ULyudInventory* I = S ? ULyudInventory::Get(S) : nullptr;
		if (!I)
		{
			return;
		}
		S->Holding = NAME_None;
		// Q or the diary: the hand is free (it is still in the pocket)
		if (I->Equipped == Id)
		{
			I->Equip(FName());
		}
	};
	if (!Hand->Hold(MoveTemp(T)))
	{
		Goods->Destroy();
		return false;
	}
	Holding = Id;
	Inv->Equip(Id);
	if (ULyudSoundscapeSubsystem* S = ULyudSoundscapeSubsystem::Get(this))
	{
		S->PlayEffect(Look == ELyudItemLook::Lantern ? TEXT("food_wrap") : TEXT("diary_take"), Pawn->GetActorLocation(), 0.4f);
	}
	return true;
}

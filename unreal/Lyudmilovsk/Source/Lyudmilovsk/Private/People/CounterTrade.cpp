#include "People/CounterTrade.h"

#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Audio/LyudSoundscape.h"
#include "City/LyudCityThings.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Fishing/LyudFishing.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kitchen/LyudKitchen.h"
#include "Kismet/GameplayStatics.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HeroReachComponent.h"
#include "People/CounterService.h"
#include "People/LyudHandOff.h"
#include "People/PeopleLife.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

ULyudCounterTradeSubsystem* ULyudCounterTradeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudCounterTradeSubsystem>() : nullptr;
}

void ULyudCounterTradeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Load();
}

void ULyudCounterTradeSubsystem::Deinitialize()
{
	SetPrompted(-1);
	Super::Deinitialize();
}

void ULyudCounterTradeSubsystem::Load()
{
	Counters.Reset();
	CacheRun = nullptr;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("PeopleData/counters.json"))))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("counters"), List))
	{
		UE_LOG(LogTemp, Warning, TEXT("CounterTrade: PeopleData/counters.json unreadable"));
		return;
	}
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid())
		{
			continue;
		}
		FLyudCounter C;
		C.Person = O->GetStringField(TEXT("person"));
		C.Activity = O->GetStringField(TEXT("activity"));
		O->TryGetStringField(TEXT("title"), C.TitleKey);
		O->TryGetBoolField(TEXT("buys_fish"), C.bBuysFish);
		O->TryGetNumberField(TEXT("cooks_fish"), C.CookFee);
		double Reach = 0.0;
		if (O->TryGetNumberField(TEXT("reach_cm"), Reach) && Reach > 0.0)
		{
			C.Reach = (float)Reach;
		}
		const TArray<TSharedPtr<FJsonValue>>* Goods = nullptr;
		if (O->TryGetArrayField(TEXT("goods"), Goods))
		{
			for (const TSharedPtr<FJsonValue>& G : *Goods)
			{
				const TSharedPtr<FJsonObject> GO = G->AsObject();
				FLyudShopGood Good;
				Good.Item = FName(*GO->GetStringField(TEXT("item")));
				Good.Price = GO->HasField(TEXT("price")) ? (int32)GO->GetNumberField(TEXT("price")) : 0;
				Good.Count = GO->HasField(TEXT("count")) ? (int32)GO->GetNumberField(TEXT("count")) : 1;
				if (ULyudInventory::FindDef(Good.Item))
				{
					C.Goods.Add(Good);
				}
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("CounterTrade: %s sells an unknown item %s"), *C.Person, *Good.Item.ToString());
				}
			}
		}
		if (!C.Person.IsEmpty() && C.Goods.Num() > 0)
		{
			Counters.Add(MoveTemp(C));
		}
	}
}

bool ULyudCounterTradeSubsystem::IsOpen(int32 Counter, FVector* Where) const
{
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (!People || !Counters.IsValidIndex(Counter))
	{
		return false;
	}
	// asked every frame: the seller's id and the activity's index once per run of the people's life, then a cheap read
	const void* Run = People->GetSim();
	if (!Run)
	{
		return false;  // the people's life hasn't started (or has stopped): nobody is at a counter
	}
	if (Run != CacheRun || CachePerson.Num() != Counters.Num() || CacheActivity.Num() != Counters.Num())
	{
		CacheRun = Run;
		CachePerson.SetNum(Counters.Num());
		CacheActivity.SetNum(Counters.Num());
		for (int32 I = 0; I < Counters.Num(); ++I)
		{
			CachePerson[I] = People->FindPerson(Counters[I].Person);
			CacheActivity[I] = People->FindActivity(Counters[I].Activity);
		}
	}
	int32 Activity = -1;
	bool bDoing = false;
	EPersonPose Pose = EPersonPose::Hidden;
	FVector At = FVector::ZeroVector;
	if (!People->GetActivityState(CachePerson[Counter], Activity, bDoing, Pose, At))
	{
		return false;
	}
	if (Where)
	{
		*Where = At;
	}
	// (an activity activities.json doesn't have never matches; none at all matches a person doing nothing)
	const bool bKnown = CacheActivity[Counter] >= 0 || Counters[Counter].Activity.IsEmpty();
	return bKnown && Activity == CacheActivity[Counter] && bDoing && Pose != EPersonPose::Hidden;
}

bool ULyudCounterTradeSubsystem::OpenCounter(int32 Counter)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!UI || !Counters.IsValidIndex(Counter))
	{
		return false;
	}
	const FLyudCounter& C = Counters[Counter];
	const FText Name = LyudText::Get(FString::Printf(TEXT("npc.%s.name"), *C.Person));
	UI->OpenShop(LyudText::Get(C.TitleKey, { FStringFormatArg(Name.ToString()) }), C.Goods);
	return UI->IsOpen();
}

void ULyudCounterTradeSubsystem::SetPrompted(int32 Counter)
{
	// a counter that buys the catch offers it while there are fish in the pocket; the diner's offers to fry the biggest one.
	// What decides the line is gathered first (numbers and names, no strings); the line is built only when it changes.
	FPromptKey Key;
	Key.Counter = Counter;
	if (Counters.IsValidIndex(Counter))
	{
		const FLyudCounter& C = Counters[Counter];
		const ULyudFishingState* State = ULyudFishingState::Get(this);
		if (State && C.bBuysFish)
		{
			Key.Fish = State->FishHeld(this, &Key.Roubles);
		}
		if (State && C.CookFee > 0)
		{
			Key.Biggest = State->BiggestHeld(this);
			Key.Fee = C.CookFee;
		}
		Key.Deal = Key.Fish > 0 && Key.Roubles > 0 ? EFishDeal::Sell : (!Key.Biggest.IsNone() ? EFishDeal::Cook : EFishDeal::None);
		// at a stove (a canteen's counter is one) or by the pot on the fire Y is the kitchen's: one press must not both sell
		// (or hand over) the fish and open the recipes, which want that fish; the counter's shop (T) stays
		const ULyudKitchen* Kitchen = ULyudKitchen::Get(this);
		if (Key.Deal != EFishDeal::None && Kitchen && Kitchen->ClaimsY())
		{
			Key.Deal = EFishDeal::None;
			Key.Fish = Key.Roubles = Key.Fee = 0;
			Key.Biggest = NAME_None;
		}
	}
	// a switch of the language in the menu rebuilds the line while it is this counter's (not over another line that is
	// up); and once the one slot is free again after a door or another prompt borrowed it, the line is put back (it was
	// gone for good while the hero stood at the same counter)
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	const bool bRelang = Counter >= 0 && LineOwner == this && PromptedLang != LyudText::Language();
	const bool bBack = Counter >= 0 && UI && !LineOwner;
	if (Key == PromptedKey && !bRelang && !bBack)
	{
		return;
	}
	PromptedLang = LyudText::Language();
	PromptedKey = Key;
	Prompted = Counter;
	Deal = Key.Deal;
	FText Line;
	if (Counter >= 0)
	{
		switch (Key.Deal)
		{
		case EFishDeal::Sell:
			Line = LyudText::Get(TEXT("ui.shop.prompt_sell_fish"), { FStringFormatArg(Key.Fish), FStringFormatArg(Key.Roubles) });
			break;
		case EFishDeal::Cook:
			Line = LyudText::Get(TEXT("ui.shop.prompt_cook_fish"), { FStringFormatArg(ULyudInventory::ItemName(Key.Biggest).ToString()), FStringFormatArg(Key.Fee) });
			break;
		default:
			Line = LyudText::Get(TEXT("ui.shop.prompt"));
			break;
		}
	}
	if (UI)
	{
		UI->SetPrompt(this, Line);
	}
}

void ULyudCounterTradeSubsystem::Tick(float)
{
	UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	// (the boy himself: a bird the player has become buys and sells nothing; a town mode up, a page, a game, a text being
	// typed, has the keys: its T or Y must not open the shop or sell the catch)
	const ULyudCityThings* City = ULyudCityThings::Get(World);
	// (nor from the saddle or with a bike led by the bars: the shop's screen would take the walk and the look from the ride)
	const AHeroCharacter* Shopper = Cast<AHeroCharacter>(Pawn);
	if (!PC || !UI || UI->IsOpen() || Pawn->IsHidden() || !Shopper || Shopper->IsOnBike() || Shopper->IsLeadingBike() || (City && City->HasModeUp()))
	{
		SetPrompted(-1);
		return;
	}
	// the nearest open counter whose seller the hero stands by and looks at
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector Look = PC->GetControlRotation().Vector();
	int32 Best = -1;
	float BestDist = TNumericLimits<float>::Max();
	for (int32 I = 0; I < Counters.Num(); ++I)
	{
		FVector At;
		if (!IsOpen(I, &At))
		{
			continue;
		}
		const float Dist = FVector::Dist2D(Pawn->GetActorLocation(), At);
		// a seated seller's chest is lower than a standing one's; either way the hero looks roughly at them
		const FVector ToSeller = (At + FVector(0.f, 0.f, 110.f) - Eye).GetSafeNormal();
		if (Dist < Counters[I].Reach && Dist < BestDist && FVector::DotProduct(Look, ToSeller) > 0.55f)
		{
			Best = I;
			BestDist = Dist;
		}
	}
	if (World->GetTimeSeconds() < SoldUntil)
	{
		return;
	}
	SetPrompted(Best);
	// (T and Y are not gated by PromptAllows: E is the key the other lines act on, and a city counter's E line in front of
	// the same seller may hold the slot for as long as he looks at it: gated, the trade there could not be opened)
	if (Best >= 0 && Deal != EFishDeal::None && PC->WasInputKeyJustPressed(EKeys::Y))
	{
		ULyudFishingState* State = ULyudFishingState::Get(this);
		FText Said;
		bool bFishTaken = false;      // the catch changed hands (not "no money"): the seller's hand goes out for it
		int32 Paid = 0;               // roubles the seller paid for the catch
		if (State && Deal == EFishDeal::Sell)
		{
			if (const int32 Got = State->SellAll(this); Got > 0)
			{
				Said = LyudText::Get(TEXT("ui.shop.sold_fish"), { FStringFormatArg(Got) });
				Paid = Got;
				bFishTaken = true;
			}
		}
		else if (State && Deal == EFishDeal::Cook)
		{
			const FName Fish = State->BiggestHeld(this);
			bFishTaken = State->Cook(this, Fish, Counters[Best].CookFee);
			Said = bFishTaken
				? LyudText::Get(TEXT("ui.shop.cooking_fish"), { FStringFormatArg(ULyudInventory::ItemName(Fish).ToString()) })
				: LyudText::Get(TEXT("ui.shop.nomoney"));
		}
		if (!Said.IsEmpty())
		{
			Prompted = -1;
			PromptedKey.Counter = -2;
			SoldUntil = World->GetTimeSeconds() + 2.5;
			UI->SetPrompt(this, Said);
			// the seller takes the catch from him: a hand out toward his, palm up (was: the fish changed hands with the
			// seller standing as before, not a move of theirs)
			const UPeopleLifeSubsystem* People = bFishTaken ? UPeopleLifeSubsystem::Get(this) : nullptr;
			if (ANpcBody* Seller = People && CachePerson.IsValidIndex(Best) ? Cast<ANpcBody>(People->GetShownBody(CachePerson[Best])) : nullptr)
			{
				Seller->ReachToward(Pawn->GetActorLocation(), 1.2f);
				// and his hand gives it over the counter, halfway to theirs (the catch left him with his arms hanging still)
				if (UHeroReachComponent* Hand = Shopper->FindReach())
				{
					const FVector Halfway = FMath::Lerp(Pawn->GetActorLocation(), Seller->GetActorLocation(), 0.5) + FVector(0.0, 0.0, 25.0);
					Hand->TouchToward(Halfway, 0.55f, 0.6f, this, 80.f);
				}
			}
			// money changed hands. The catch paid for: once the seller's hand is back with the fish, the money is counted out
			// onto the counter coin by coin and his hand sweeps it up (ULyudHandOff::ShowChange); the frying paid: his own
			// fingers put the coins down on the counter by the cook, heard as they get there
			ANpcBody* Payer = bFishTaken && Deal == EFishDeal::Sell && People && CachePerson.IsValidIndex(Best)
				? Cast<ANpcBody>(People->GetShownBody(CachePerson[Best])) : nullptr;
			const ULyudCounterService* Service = ULyudCounterService::Get(this);
			ULyudHandOff* HandOff = ULyudHandOff::Get(this);
			FVector CounterAt;
			if (Payer && Service && HandOff && Service->HandoverPointFrom(Payer, 3, CounterAt))
			{
				HandOff->ShowChange(Payer, CounterAt, FMath::Clamp((Paid + 9) / 10, 1, 3), 2.f);
			}
			else if (ULyudSoundscapeSubsystem* Sound = bFishTaken ? ULyudSoundscapeSubsystem::Get(this) : nullptr)
			{
				FVector SellerAt;
				const FVector CoinsAt = IsOpen(Best, &SellerAt) ? FMath::Lerp(Pawn->GetActorLocation(), SellerAt, 0.5) : Pawn->GetActorLocation();
				Sound->PlayEffect(TEXT("rest_coins"), CoinsAt + FVector(0.f, 0.f, 20.f), 0.5f);
				AHeroCharacter* PayingHero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
				UHeroReachComponent* PayReach = Deal == EFishDeal::Cook && PayingHero ? UHeroReachComponent::Get(PayingHero) : nullptr;
				if (PayReach && !PayReach->IsBusy())
				{
					PayReach->TouchToward(CoinsAt + FVector(0.f, 0.f, 20.f), 0.5f, 0.6f, this, 80.f);
				}
			}
		}
	}
	if (Best >= 0 && PC->WasInputKeyJustPressed(EKeys::T))
	{
		SetPrompted(-1);
		OpenCounter(Best);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GTradeOpen(TEXT("lyud.Trade.Open"),
	TEXT("lyud.Trade.Open <person>: opens that seller's counter (PeopleData/counters.json) wherever the hero is (checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudCounterTradeSubsystem* T = ULyudCounterTradeSubsystem::Get(World);
		if (!T)
		{
			return;
		}
		for (int32 I = 0; I < T->GetCounters().Num(); ++I)
		{
			if (Args.Num() == 0 || T->GetCounters()[I].Person == Args[0])
			{
				UE_LOG(LogTemp, Display, TEXT("Trade: %s %s"), *T->GetCounters()[I].Person, T->IsOpen(I) ? TEXT("at work") : TEXT("away"));
				T->OpenCounter(I);
				return;
			}
		}
	}));

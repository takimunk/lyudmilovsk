#include "VendingMachine.h"

#include "BirdFeedItem.h"
#include "BottleItem.h"
#include "Audio/LyudSoundscape.h"
#include "Doors/LyudDoor.h"
#include "LyudGoodsItem.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudMath.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NpcDialogue.h"
#include "Audio/LyudSoundscape.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"

namespace
{
	/** What the machine sells: four drinks and, in the fifth slot, a bag of bird feed (Flavor none; Count handfuls). */
	struct FDrink { const TCHAR* Item; const TCHAR* Flavor; int32 Price; int32 Count; };
	const FDrink Drinks[] = {
		{ TEXT("drink_baikal"), TEXT("baikal"), 25, 1 },
		{ TEXT("drink_dyushes"), TEXT("dyushes"), 25, 1 },
		{ TEXT("drink_buratino"), TEXT("buratino"), 25, 1 },
		{ TEXT("drink_tarkhun"), TEXT("tarkhun"), 25, 1 },
		{ TEXT("bird_feed"), nullptr, 15, 5 },
	};
	constexpr int32 NumDrinks = 4;
	constexpr int32 MaxSlots = 9;

	/** The bottle flavor of an item (empty if it is not a labelled bottle). */
	FName FlavorOf(FName Item)
	{
		const FLyudItemDef* D = ULyudInventory::FindDef(Item);
		return D ? D->Flavor : FName();
	}

	/** Content/Transport/lobby.json "stock" <Preset>: [{"item", "price", "count"}...] */
	TArray<FVendingSlot> LoadPreset(FName Preset)
	{
		TArray<FVendingSlot> Out;
		// every lobby's machine asks: parse the file once, again only when it changes on disk (an edit shows on the next Play)
		static TSharedPtr<FJsonObject> Root;
		static FDateTime Stamp;
		const FString File = FPaths::ProjectContentDir() / TEXT("Transport/lobby.json");
		const FDateTime Now = IFileManager::Get().GetTimeStamp(*File);
		if (!Root.IsValid() || Now != Stamp)
		{
			Root.Reset();
			Stamp = Now;
			FString Text;
			if (FFileHelper::LoadFileToString(Text, *File))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
			}
		}
		if (!Root.IsValid())
		{
			return Out;
		}
		const TSharedPtr<FJsonObject>* Stock = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Root->TryGetObjectField(TEXT("stock"), Stock) && (*Stock)->TryGetArrayField(Preset.ToString(), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FVendingSlot S;
				S.Item = FName(*O->GetStringField(TEXT("item")));
				S.Price = O->HasField(TEXT("price")) ? (int32)O->GetNumberField(TEXT("price")) : 0;
				S.Count = O->HasField(TEXT("count")) ? (int32)O->GetNumberField(TEXT("count")) : 1;
				if (ULyudInventory::FindDef(S.Item))
				{
					Out.Add(S);
				}
			}
		}
		return Out;
	}
	/** Out of the flap, down onto the tray, one small bounce and a roll to rest (Tick's Dispensing). */
	constexpr float DispenseTime = 0.9f;
	/** Dispensing's shares: out of the flap by VendSlideEnd, on the tray by VendFallEnd, the bounce after. */
	constexpr float VendSlideEnd = 0.4f;
	constexpr float VendFallEnd = 0.68f;
	/** Paying, seconds from E: the fingers at the slot and the coins heard going in; the motor starting (the drop's take); the
	 *  goods set off so that they hit the tray as the take's thud does (~0.7 s into vending_drop_01). */
	constexpr float VendCoinsAt = 0.3f;
	constexpr float VendMotorAt = 0.6f;
	constexpr float VendThudIn = 0.7f;
	constexpr float VendPayTime = VendMotorAt + VendThudIn - VendFallEnd * DispenseTime;
	/** The one take whose thud the goods are timed to (the pool's other take thuds at another moment). */
	const TCHAR* const VendDropTakePath = TEXT("/Game/Audio/Club/S_vending_drop_01.S_vending_drop_01");
}

AVendingMachine::AVendingMachine()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	UStaticMesh* Cube = nullptr;
	auto Plate = [this, Root, &Cube](const TCHAR* Name, const FVector& Loc, const FVector& Size)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		if (!Cube)
		{
			Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}
		C->SetStaticMesh(Cube);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Size / 100.f);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		return C;
	};
	// the delivery tray under the flap: a dark plastic shelf with a back lip, a hand's width deep
	Tray = Plate(TEXT("Tray"), FVector(37.5f + 7.f, 10.f, 12.f), FVector(14.f, 44.f, 1.6f));
	TrayBack = Plate(TEXT("TrayLip"), FVector(37.5f + 13.4f, 10.f, 14.f), FVector(1.2f, 44.f, 4.5f));
}

void AVendingMachine::BeginPlay()
{
	Super::BeginPlay();
	ResolveSlots();
	if (bStockShelves)
	{
		bClassic ? StockShelves() : StockShelvesUniversal();
	}
	// the drop as one known take (the Club group is in memory from the start: no load on the first buy)
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		DropTake = Sound->LoadOrStandIn(VendDropTakePath);
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (Base)
	{
		for (UStaticMeshComponent* C : { Tray.Get(), TrayBack.Get() })
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, this);
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.025f, 0.025f, 0.03f));
			C->SetMaterial(0, MID);
		}
	}
}

void AVendingMachine::ResolveSlots()
{
	if (Slots.IsEmpty() && !Preset.IsNone())
	{
		Slots = LoadPreset(Preset);
	}
	bClassic = Slots.IsEmpty();
	if (bClassic)
	{
		for (const FDrink& D : Drinks)
		{
			FVendingSlot S;
			S.Item = D.Item;
			S.Price = D.Flavor ? 0 : D.Price;
			S.Count = D.Count;
			Slots.Add(S);
		}
	}
	if (Slots.Num() > MaxSlots)
	{
		Slots.SetNum(MaxSlots);
	}
}

void AVendingMachine::StockShelvesUniversal()
{
	// goods lie behind the glass, one product per column and two of each, in rows three wide (the model's: lobby_props.py Vending, shelves 30 cm apart)
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	constexpr float ShelfZ0 = 58.f, ShelfPitch = 38.f, FrontX = 12.f, MidY = -9.f, ColPitch = 25.f;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		const FLyudItemDef* D = ULyudInventory::FindDef(Slots[I].Item);
		if (!D)
		{
			continue;
		}
		for (int32 Copy = 0; Copy < 2; ++Copy)
		{
			const FVector Local(FrontX - Copy * 12.f, MidY + ((I % 3) - 1) * ColPitch + (Copy ? 2.f : -2.f), ShelfZ0 + (I / 3) * ShelfPitch);
			AActor* G = nullptr;
			if (!D->Flavor.IsNone())
			{
				ABottleItem* B = World->SpawnActor<ABottleItem>(GetActorTransform().TransformPosition(Local + FVector(0, 0, ABottleItem::BodyRadius + 0.2f)), FRotator::ZeroRotator, Params);
				if (B)
				{
					B->Init(D->Flavor, 1.f);
					B->LieDown(B->GetActorLocation(), GetActorRightVector());
					B->SetActorScale3D(FVector(0.9f));
				}
				G = B;
			}
			else if (D->Look != ELyudItemLook::Auto)
			{
				ALyudGoodsItem* Shown = World->SpawnActor<ALyudGoodsItem>(GetActorTransform().TransformPosition(Local), GetActorRotation(), Params);
				if (Shown)
				{
					Shown->Init(Slots[I].Item);
					const float Tall = FMath::Max(D->Size.Y, D->Size.Z);
					const float Fit = FMath::Min(1.f, 30.f / Tall);
					Shown->SetActorScale3D(FVector(Fit));
					// stand it on the shelf; flat things lean against the back, picture out
					Shown->SetActorLocation(GetActorTransform().TransformPosition(Local + FVector(0, 0, Shown->HalfHeight() * Fit + 0.2f)));
				}
				G = Shown;
			}
			if (G)
			{
				G->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
				ALyudGoodsItem::SetShelfStock(G);
				Stock.Add(G);
			}
		}
	}
}

void AVendingMachine::StockShelves()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// five glass shelves behind the window (the model's own: 5 shelves 22 cm apart from 50 cm up, window 65 cm wide, centred 11.75 cm
	// to the machine's right); the bottles lie across them three high and three wide, labels out toward the glass
	constexpr float Scale = 0.9f, ShelfZ0 = 50.4f, ShelfPitch = 22.f, FrontX = 24.2f, MidY = 11.75f;
	const float Len = 2.f * ABottleItem::BottleHalfLength * Scale, R = ABottleItem::BodyRadius * Scale;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Shelf = 0; Shelf < 5; ++Shelf)
	{
		if (Shelf == 0)
		{
			// the bottom shelf: bags of bird feed standing in a row, fronts to the glass
			for (int32 Col = -2; Col <= 3; ++Col)
			{
				const FVector Local(FrontX + 0.6f, MidY + (Col - 0.5f) * (2.f * ABirdFeedBag::HalfWidth + 0.8f), ShelfZ0 + ABirdFeedBag::HalfHeight + 0.2f);
				ABirdFeedBag* Bag = World->SpawnActor<ABirdFeedBag>(GetActorTransform().TransformPosition(Local), GetActorRotation() + FRotator(0.f, (Col % 2) * 4.f - 2.f, 0.f), Params);
				if (Bag)
				{
					Bag->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
					ALyudGoodsItem::SetShelfStock(Bag);
					Stock.Add(Bag);
				}
			}
			continue;
		}
		const TCHAR* Kind = Drinks[(Shelf % NumDrinks)].Flavor;
		for (int32 Level = 0; Level < 3; ++Level)
		{
			for (int32 Col = -1; Col <= 1; ++Col)
			{
				const FVector Local(FrontX + (Level % 2) * 1.2f, MidY + Col * (Len + 0.4f), ShelfZ0 + Shelf * ShelfPitch + R + 0.2f + Level * 2.f * R * 0.96f);
				ABottleItem* B = World->SpawnActor<ABottleItem>(GetActorTransform().TransformPosition(Local), FRotator::ZeroRotator, Params);
				if (!B)
				{
					continue;
				}
				B->Init(Kind, 1.f);
				const FVector Neck = GetActorRightVector() * ((Shelf + Col + Level) % 2 ? 1.f : -1.f);
				B->SetActorRotation(FRotationMatrix::MakeFromZX(Neck, GetActorForwardVector()).Rotator());
				B->SetActorScale3D(FVector(Scale));
				B->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
				ALyudGoodsItem::SetShelfStock(B);
				Stock.Add(B);
			}
		}
	}
}

void AVendingMachine::EndPlay(const EEndPlayReason::Type Reason)
{
	ULyudSoundscapeSubsystem::ReleaseLoop(Hum, 0.f);
	Hum = nullptr;
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	Super::EndPlay(Reason);
}

FVector AVendingMachine::TrayRest() const
{
	// the bottle lies on the tray: across the machine, label up
	return GetActorTransform().TransformPosition(FVector(37.5f + 7.5f, 10.f, 13.f + ABottleItem::BodyRadius + 0.2f));
}

FVector AVendingMachine::CoinSlot() const
{
	// the classic hall machine (build_small.py: the red column on its right, slot at 1.32 m) and the lobbies' universal one
	// (lobby_props.py: the panel right of the window, slot at 1.14 m); both fronts at x 37.5
	return GetActorTransform().TransformPosition(bClassic ? FVector(38.6f, -35.f, 132.f) : FVector(38.7f, 39.f, 114.f));
}

FVector AVendingMachine::ButtonAt(int32 Index) const
{
	const int32 Row = Index / 3, Col = Index % 3;
	return GetActorTransform().TransformPosition(bClassic ? FVector(38.7f, -30.5f - 4.5f * Col, 113.f - 4.2f * Row)
		: FVector(38.9f, 32.5f + 6.5f * Col, 155.f - 7.5f * Row));
}

FText AVendingMachine::PromptFor(int32 Sel) const
{
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	const FText Name = ULyudInventory::ItemName(Slots[Sel].Item);
	const int32 Cost = PriceOf(Sel);
	FString Choose;
	if (bClassic)
	{
		TArray<FStringFormatArg> Names;
		for (const FVendingSlot& S : Slots)
		{
			Names.Add(FStringFormatArg(ULyudInventory::ItemName(S.Item).ToString()));
		}
		Choose = LyudText::Get(TEXT("ui.vending.choose"), Names).ToString();
	}
	else
	{
		Choose = LyudText::Get(TEXT("ui.vending.pick"), { FStringFormatArg(Sel + 1), FStringFormatArg(Slots.Num()) }).ToString();
	}
	if (Inv && Inv->Rubles < Cost)
	{
		return FText::FromString(LyudText::Get(TEXT("ui.vending.nomoney"), { FStringFormatArg(Name.ToString()), FStringFormatArg(Cost), FStringFormatArg(Inv->Rubles) }).ToString()
			+ TEXT("     ") + Choose);
	}
	return FText::FromString(LyudText::Get(TEXT("ui.vending.buy"), { FStringFormatArg(Name.ToString()), FStringFormatArg(Cost) }).ToString()
		+ TEXT("     ") + Choose);
}

int32 AVendingMachine::PriceOf(int32 Sel) const
{
	// a slot's own price; else, in the classic machine, bottles cost the machine's Price (set per machine); else the item's usual
	const FVendingSlot& S = Slots[Sel];
	if (S.Price > 0)
	{
		return S.Price;
	}
	if (!FlavorOf(S.Item).IsNone())
	{
		return Price;
	}
	const FLyudItemDef* D = ULyudInventory::FindDef(S.Item);
	return D && D->Price > 0 ? D->Price : Price;
}

void AVendingMachine::Buy()
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	UWorld* World = GetWorld();
	if (!Inv || !World || !Inv->Spend(PriceOf(Flavor)))
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Start = GetActorTransform().TransformPosition(FlapLocal - FVector(10.f, 0.f, 0.f));
	const FName Sold = Slots[Flavor].Item;
	// the goods go into the pocket as soon as they are paid for: the tray and the hand only show it (a save, a cut-short reach or
	// the level ending during those few seconds must not keep the money without the item)
	Inv->Add(Sold, Slots[Flavor].Count);
	if (!FlavorOf(Sold).IsNone())
	{
		ABottleItem* B = World->SpawnActor<ABottleItem>(Start, FRotator::ZeroRotator, Params);
		if (B)
		{
			B->Init(FlavorOf(Sold), 1.f);
			B->LieDown(B->GetActorLocation(), GetActorRightVector());
		}
		Goods = B;
	}
	else if (Sold != TEXT("bird_feed"))
	{
		ALyudGoodsItem* G = World->SpawnActor<ALyudGoodsItem>(Start, FRotator::ZeroRotator, Params);
		if (G)
		{
			G->Init(Sold);
			G->LieDown(Start, GetActorRightVector());
		}
		Goods = G;
	}
	else
	{
		ABirdFeedBag* Bag = World->SpawnActor<ABirdFeedBag>(Start, FRotator::ZeroRotator, Params);
		if (Bag)
		{
			Bag->LieDown(Start, GetActorRightVector());
		}
		Goods = Bag;
	}
	// where it starts its way out (a bottle turns only about its own long axis from here on the way down)
	if (Goods)
	{
		GoodsRot0 = Goods->GetActorQuat();
	}
	// the fingers go to the coin slot and feed it (Tick's Paying: the coins heard as they get there, then the motor, then the
	// goods come out timed to its thud); no hand (too far to the slot, the hand not free): the same beats without it
	if (AHeroCharacter* Payer = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)))
	{
		if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Payer))
		{
			Reach->TouchToward(CoinSlot(), 0.6f, VendMotorAt + 0.05f, this, 85.f);
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("VENDING bought %s for %d, rubles left %d"), *Sold.ToString(), PriceOf(Flavor), Inv->Rubles);
	State = EState::Paying;
	bCoinsHeard = false;
	bMotorOn = false;
	Clock = 0.f;
	// the slide out of the flap is animated per frame
	SetActorTickInterval(0.f);
}

FVector AVendingMachine::TrayRestFor(const AActor* Item) const
{
	// a bag lies on its back, thinner than a bottle
	if (const ALyudGoodsItem* G = Cast<ALyudGoodsItem>(Item))
	{
		return GetActorTransform().TransformPosition(FVector(37.5f + 7.5f, 10.f, 13.f + FMath::Min(G->HalfDepth(), 4.f) + 0.2f));
	}
	return Cast<ABirdFeedBag>(Item)
		? GetActorTransform().TransformPosition(FVector(37.5f + 7.5f, 10.f, 13.f + ABirdFeedBag::HalfDepth + 0.2f))
		: TrayRest();
}

bool AVendingMachine::HeroAtTray(const AHeroCharacter* Hero) const
{
	// (not from a seat: a bench or a waiting room's chair beside a machine; the goods wait on the tray till he is up)
	if (!Hero || Hero->IsHidden() || Hero->IsHandTaken() || Hero->IsSeated())
	{
		return false;
	}
	const FVector Flap = GetActorTransform().TransformPosition(FlapLocal);
	const float Flat = FVector::Dist2D(Hero->GetActorLocation(), Flap);
	const bool bFront = FVector::DotProduct(GetActorForwardVector(), (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()) > 0.3f;
	const UHeroReachComponent* Reach = Hero->FindReach();
	return bFront && Flat < UseDistance + 20.f && FMath::Abs((Hero->GetActorLocation() - Flap).Z) < 130.f && !(Reach && Reach->IsBusy());
}

bool AVendingMachine::TakeFromTray(AHeroCharacter* Hero)
{
	State = EState::Taking;
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	FReachItem Reachable;
	if (const ABottleItem* B = Cast<ABottleItem>(Goods.Get()))
	{
		Reachable = B->MakeReachItem();
	}
	else if (const ALyudGoodsItem* G = Cast<ALyudGoodsItem>(Goods.Get()))
	{
		Reachable = G->MakeReachItem();
	}
	else if (const ABirdFeedBag* Bag = Cast<ABirdFeedBag>(Goods.Get()))
	{
		Reachable = Bag->MakeReachItem();
	}
	// the hand's steps outlive a machine torn down mid-reach (level end): hold it weakly
	TWeakObjectPtr<AVendingMachine> Self(this);
	// (the item is already in the pocket since Buy: the hand only carries it there)
	if (!Goods || !Reach || !Reach->Take(Reachable, [Self]()
	{
		if (AVendingMachine* Me = Self.Get())
		{
			Me->State = EState::Idle;
		}
	}))
	{
		// the hand is busy: the bought thing is in the pocket already, just clear the tray
		if (Goods)
		{
			Goods->Destroy();
		}
		State = EState::Idle;
		return false;
	}
	return true;
}

void AVendingMachine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	// idle and the player far off (most machines, most of the time): nothing to show or hide, skip the rest
	const double HeroDistSq = Hero ? FVector::DistSquared2D(Hero->GetActorLocation(), GetActorTransform().TransformPosition(FlapLocal)) : 0.0;
	// 10 m past that, look in only four times a second: the hero cannot run 10 m in a quarter second, so the per-frame
	// tick is back before he can reach the machine (buying, which starts the dispense, also puts it back at once)
	// (no hero at all, the player flying as a bird: as far, or every machine in town ticked every frame for the whole flight)
	// (goods left on the tray wait the same way: they are only cleared once he is that far)
	const float Want = (State == EState::Idle || State == EState::OnTray) && !bPromptShown && (!Hero || HeroDistSq > FMath::Square(UseDistance + 1100.f)) ? 0.25f : 0.f;
	if (PrimaryActorTick.TickInterval != Want)
	{
		SetActorTickInterval(Want);
	}
	// its hum within ~10 m (the close attenuation: gone by ~16 m), let go past 14 m; started faded, from the machine's top
	const bool bHumNear = Hero && HeroDistSq < FMath::Square(Hum ? 1400.0 : 1000.0);
	if (bHumNear && !Hum)
	{
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Hum = Sound->AttachLoop(TEXT("vending_hum"), GetRootComponent(), 0.3f, true, 1.5f, 0.05f);
		}
	}
	else if (!bHumNear && Hum)
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(Hum, 1.5f);
		Hum = nullptr;
	}
	if (Hero && State == EState::Idle && !bPromptShown && HeroDistSq > FMath::Square(UseDistance + 100.f))
	{
		return;
	}
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!Hero || !PC || !UI)
	{
		// the player turned into a bird (or let go of the hero) in front of the machine: its line does not fly with him
		if (bPromptShown && UI)
		{
			UI->SetPrompt(this, FText::GetEmpty());
			bPromptShown = false;
		}
		return;
	}

	if (State == EState::Paying)
	{
		Clock += DeltaSeconds;
		ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
		if (!bCoinsHeard && Clock >= VendCoinsAt)
		{
			// the coins drop in behind the slot as the fingers are there
			bCoinsHeard = true;
			if (Sound)
			{
				Sound->PlayEffect(TEXT("rest_coins"), CoinSlot(), 0.35f);
			}
		}
		if (!bMotorOn && Clock >= VendMotorAt)
		{
			// the motor turns the spiral; its thud is the goods landing (Dispensing is started to meet it)
			bMotorOn = true;
			if (Sound)
			{
				const FVector Flap = GetActorTransform().TransformPosition(FlapLocal);
				if (DropTake)
				{
					Sound->PlaySoundAt(DropTake, Flap, 0.8f);
				}
				else
				{
					Sound->PlayEffect(TEXT("vending_drop"), Flap, 0.8f);
				}
			}
		}
		if (Clock >= VendPayTime)
		{
			State = EState::Dispensing;
			Clock = 0.f;
		}
		UI->SetPrompt(this, FText::GetEmpty());
		bPromptShown = false;
		return;
	}
	if (State == EState::Dispensing)
	{
		Clock += DeltaSeconds;
		const float T = FMath::Clamp(Clock / DispenseTime, 0.f, 1.f);
		if (AActor* Item = Goods.Get())
		{
			// the bottle (or the bag) slides out of the flap, drops the last few centimetres onto the tray (faster as it falls),
			// bounces once off it and settles; a bottle rolls a little about its long axis as it lands (not slid there and stopped)
			const FVector Start = GetActorTransform().TransformPosition(FlapLocal - FVector(10.f, 0.f, 0.f));
			const FVector Mid = GetActorTransform().TransformPosition(FlapLocal + FVector(3.f, 0.f, 0.f));
			const FVector End = TrayRestFor(Item);
			constexpr float SlideEnd = VendSlideEnd, FallEnd = VendFallEnd;
			const bool bBottle = Item->IsA<ABottleItem>();
			FVector P;
			if (T < SlideEnd)
			{
				P = FMath::Lerp(Start, Mid, FMath::SmoothStep(0.f, 1.f, T / SlideEnd));
			}
			else if (T < FallEnd)
			{
				P = FMath::Lerp(Mid, End, FMath::Square((T - SlideEnd) / (FallEnd - SlideEnd)));
			}
			else
			{
				const float U = (T - FallEnd) / (1.f - FallEnd);
				P = End + FVector(0.f, 0.f, (bBottle ? 1.4f : 0.7f) * FMath::Sin(PI * FMath::Min(U * 1.6f, 1.f)) * (1.f - U));
			}
			Item->SetActorLocation(P);
			if (bBottle)
			{
				// about 70 degrees in all, from the moment it leaves the flap's lip, slowing to rest
				const float Roll = FMath::DegreesToRadians(70.f) * LyudMath::Ease((T - SlideEnd) / (1.f - SlideEnd));
				Item->SetActorRotation(GoodsRot0 * FQuat(FVector::UpVector, Roll));
			}
		}
		if (T >= 1.f)
		{
			// he walked off while it dropped (or got on the bike, into the water): it waits on the tray for him, not taken
			// by an arm thrown out across the hall. Nor under the diary opened (Tab) while it dropped: the reach went on under
			// the page, the right hand off the diary's cover and the view turned to the tray behind it (OnTray waits for it)
			if (Goods && (!HeroAtTray(Hero) || UI->IsOpen()))
			{
				State = EState::OnTray;
				UE_LOG(LogTemp, Display, TEXT("VENDING left on the tray"));
			}
			else
			{
				TakeFromTray(Hero);
			}
		}
		UI->SetPrompt(this, FText::GetEmpty());
		bPromptShown = false;
		return;
	}
	if (State == EState::OnTray)
	{
		// back at the machine: the hand takes it now; gone far, or the goods gone with the level, the tray is only cleared
		// (it went into the pocket when it was paid for); meanwhile no new sale, the tray is full
		if (!Goods)
		{
			State = EState::Idle;
		}
		else if (HeroDistSq > FMath::Square(UseDistance + 1100.f))
		{
			Goods->Destroy();
			Goods = nullptr;
			State = EState::Idle;
		}
		else if (HeroAtTray(Hero) && !UI->IsOpen())
		{
			Clock = DispenseTime;
			TakeFromTray(Hero);
		}
		if (bPromptShown)
		{
			UI->SetPrompt(this, FText::GetEmpty());
			bPromptShown = false;
		}
		return;
	}
	if (State == EState::Taking)
	{
		// the hand's move was cut short (another reach took over, the hero became a bird): its stow never calls back, so the
		// machine does not stay waiting for it for good
		Clock += DeltaSeconds;
		const UHeroReachComponent* Taker = Hero->FindReach();
		if (Clock > DispenseTime + 2.f && !(Taker && Taker->IsBusy()))
		{
			State = EState::Idle;
		}
		UI->SetPrompt(this, FText::GetEmpty());
		bPromptShown = false;
		return;
	}

	// idle: is the player at the machine, looking at it?
	const FVector Flap = GetActorTransform().TransformPosition(FlapLocal);
	const FVector Eye = Hero->EyeLocation();
	const float Flat = FVector::Dist2D(Hero->GetActorLocation(), Flap);
	const FVector ToMachine = (GetActorLocation() + FVector(0.f, 0.f, 100.f) - Eye).GetSafeNormal();
	const bool bFront = FVector::DotProduct(GetActorForwardVector(), (Hero->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()) > 0.3f;
	const bool bLooking = FVector::DotProduct(PC->GetControlRotation().Vector(), ToMachine) > 0.55f;
	const bool bNear = Flat < UseDistance && Flat > 35.f && FMath::Abs((Hero->GetActorLocation() - Flap).Z) < 130.f;
	UHeroReachComponent* Reach = Hero->FindReach();
	// (not from the bicycle or leading it: E there is the bike's, getting off or on, and the hands are on the bars; nor from a
	// ladder's rungs or the water: IsHandTaken covers all of them, and the reach's Take would fight the arm's own pose there)
	// (and a door in view takes E: one press must not both open it and pay)
	const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(World);
	// (and not seated: E on a bench is the bench's, a book to read; the machine is used on his feet)
	const bool bFree = !UI->IsOpen() && !(Reach && Reach->IsBusy()) && !Hero->IsHidden() && !Hero->IsHandTaken()
		&& !Hero->IsSeated() && !(Doors && Doors->DoorInView());
	if (bNear && bFront && bLooking && bFree)
	{
		const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		static_assert(UE_ARRAY_COUNT(Keys) == MaxSlots, "a key per slot");
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			if (PC->WasInputKeyJustPressed(Keys[I]))
			{
				Flavor = I;
				// a finger presses that button (a short touch, fingers curled to point) and it clicks; out of reach: the click alone
				if (Reach)
				{
					Reach->TouchToward(ButtonAt(I), 0.8f, 0.4f, this, 85.f);
				}
				if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
				{
					Sound->PlayEffect(TEXT("sail_block_click"), ButtonAt(I), 0.25f);
				}
			}
		}
		const ULyudInventory* Inv = ULyudInventory::Get(this);
		// the prompt's words change only with the choice, the money or the language: format them only then
		const int32 Rubles = Inv ? Inv->Rubles : -1;
		// (the language only while the line is ours or the slot is free: another prompt up meanwhile keeps it)
		const UObject* VendLineOwner = UI->GetPromptOwner();
		const bool bChanged = !bPromptShown || Flavor != PromptSel || Rubles != PromptRubles
			|| (PromptLanguage != LyudText::Language() && (VendLineOwner == this || !VendLineOwner));
		if (bChanged)
		{
			PromptCache = PromptFor(Flavor);
			PromptSel = Flavor;
			PromptRubles = Rubles;
			PromptLanguage = LyudText::Language();
		}
		// put up on a change, and again once the line is free after another prompt took it: not every frame, or the
		// machine and that prompt (a bird feeder beside it) traded the one slot every frame
		if (bChanged || !UI->GetPromptOwner())
		{
			UI->SetPrompt(this, PromptCache);
		}
		bPromptShown = true;
		// one press buys at one machine (two side by side may both be looked at)
		static uint64 LastBuyFrame = 0;
		// (and only while the machine's line is the one showing: a line up over it, the bird feeder's, has that press)
		if (LastBuyFrame != GFrameCounter && UI->PromptAllows(this) && ANpcTalkDirector::UsePressed(PC) && Inv && Inv->Rubles >= PriceOf(Flavor))
		{
			LastBuyFrame = GFrameCounter;
			Buy();
		}
	}
	else if (bPromptShown)
	{
		UI->SetPrompt(this, FText::GetEmpty());
		bPromptShown = false;
	}
}

void AVendingMachine::DebugBuy(int32 Slot)
{
	if (State == EState::Idle && Slot >= 0 && Slot < Slots.Num())
	{
		Flavor = Slot;
		Buy();
	}
}

static FAutoConsoleCommandWithWorldAndArgs GVendingBuy(TEXT("Vending.Buy"),
	TEXT("Vending.Buy [slot 1-5]: the nearest machine sells to the hero as if E was pressed (headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
		AVendingMachine* Best = nullptr;
		for (TActorIterator<AVendingMachine> It(World); It && Pawn; ++It)
		{
			if (!Best || FVector::Dist(It->GetActorLocation(), Pawn->GetActorLocation()) < FVector::Dist(Best->GetActorLocation(), Pawn->GetActorLocation()))
			{
				Best = *It;
			}
		}
		if (Best)
		{
			Best->DebugBuy((Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 5) - 1);
		}
	}));

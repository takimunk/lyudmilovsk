#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VendingMachine.generated.h"

class ABottleItem;
class AHeroCharacter;
class ALyudGoodsItem;
class USoundBase;
class UStaticMeshComponent;

/** One selection button of a vending machine: Count units of Item (any item of the table) for Price roubles (0: the item's usual price). */
USTRUCT(BlueprintType)
struct FVendingSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Item;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Price = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Count = 1;
};

/**
 * The drinks machine in the hall. Look at it from about a metre away: 1..4 choose a drink, 5 a bag of bird feed, E pays and the machine
 * pushes a bottle onto its tray; the hero's hand takes it (UHeroReachComponent) and it goes into the pocket
 * (ULyudInventory), from where it can be drunk (Tab, then "Выпить"). The model is part of the scene; this actor adds the
 * tray and the behaviour. Its +X is the machine's front. It reads E and the number keys by polling and never takes them.
 */
UCLASS()
class LYUDMILOVSK_API AVendingMachine : public AActor
{
	GENERATED_BODY()

public:
	AVendingMachine();

	/**
	 * Universal machine: what it sells, slot by slot (keys 1..9), any item of the inventory table. Empty and no Preset: the hall's
	 * classic four drinks and a bag of bird feed. Bottles and bird feed are delivered as ABottleItem / ABirdFeedBag, everything else with
	 * a Look as ALyudGoodsItem (the item's icon on its face).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vending")
	TArray<FVendingSlot> Slots;

	/** A stock list from Content/Transport/lobby.json "stock" (drinks, snacks, press, ...); it fills Slots at BeginPlay when Slots is empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vending")
	FName Preset;

	/** Price of a bottle, roubles (the bird feed in slot 5 has its own). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Vending")
	int32 Price = 25;

	/** From the machine's origin (its middle on the floor): the front face, the delivery flap's centre. */
	UPROPERTY(EditAnywhere, Category = "Vending")
	FVector FlapLocal = FVector(37.5f, 10.f, 22.f);

	/** How far from the flap the player may stand to use it (cm, on the floor). */
	UPROPERTY(EditAnywhere, Category = "Vending")
	float UseDistance = 140.f;

	/** Lay the shelves with bottles (the same labelled ones the player buys) when play begins. */
	UPROPERTY(EditAnywhere, Category = "Vending")
	bool bStockShelves = true;

	virtual void Tick(float DeltaSeconds) override;

	/** Sell slot Slot (0-based) to the hero now, as choosing it and pressing E does (tests). */
	void DebugBuy(int32 Slot);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/** Paying: the hand at the coin slot, the coins heard going in, the motor starting; then the goods come out (Dispensing)
	 *  and the hand takes them off the tray (Taking). OnTray: paid for and dropped while he walked off, it waits on the tray
	 *  for his hand (TakeFromTray). */
	enum class EState : uint8 { Idle, Paying, Dispensing, Taking, OnTray };

	void Buy();
	/** The hand takes Goods off the tray into the pocket (it is there since Buy): State Taking; false (the tray cleared, Idle)
	 *  when the hand cannot. */
	bool TakeFromTray(AHeroCharacter* Hero);
	/** He stands at the machine's front within reach of the tray, his hand free for it. */
	bool HeroAtTray(const AHeroCharacter* Hero) const;
	void StockShelves();
	void StockShelvesUniversal();
	AActor* SpawnGoods(const FVendingSlot& Slot, const FVector& Start);
	FVector TrayRest() const;
	FText PromptFor(int32 Flavor) const;
	int32 PriceOf(int32 Slot) const;
	/** Slots (filled from Preset or the classic five). */
	void ResolveSlots();
	bool bClassic = true;
	FVector TrayRestFor(const AActor* Item) const;
	/** The coin slot and the Index-th selection button on the front (world): where the fingers go (the two models differ). */
	FVector CoinSlot() const;
	FVector ButtonAt(int32 Index) const;
	/** Paying's beats: the coins heard (once), the motor started (once). */
	bool bCoinsHeard = false;
	bool bMotorOn = false;
	/** The machine's drop as one take (its thud lands ~0.7 s in: the goods are timed to hit the tray with it); null: the pool. */
	UPROPERTY(Transient) TObjectPtr<USoundBase> DropTake;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Tray;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TrayBack;
	/** What was just bought, on its way to the tray: a bottle or a bag of bird feed. */
	UPROPERTY() TObjectPtr<AActor> Goods;
	/** Goods' turn as it was spawned on its side: a bottle rolls about its long axis from it on the way down. */
	FQuat GoodsRot0 = FQuat::Identity;
	UPROPERTY() TArray<TObjectPtr<AActor>> Stock;

	/** The compressor and the lit front humming while the player is within a few metres (docs/audits/sound_places_1222.md):
	 *  the club's and the station halls' machines stood silent. Started and let go by distance in Tick. */
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Hum;

	EState State = EState::Idle;
	int32 Flavor = 0;
	float Clock = 0.f;
	bool bPromptShown = false;
	/** The last prompt and what it was made for (PromptFor formats several strings). */
	FText PromptCache;
	FString PromptLanguage;
	int32 PromptSel = -1;
	int32 PromptRubles = -1;
};

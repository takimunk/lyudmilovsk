#pragma once

#include "CoreMinimal.h"
#include "CoreGlobals.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "LyudInventory.generated.h"

class SWidget;
class SLyudPrompt;
class SLyudShop;
class UTexture2D;
struct FSlateBrush;

/** What kind of thing an item is, which decides what the inventory offers to do with it. */
UENUM()
enum class ELyudItemKind : uint8
{
	Misc,
	Drink,
	Food,
	/** Carried in the hand (Tab: "Взять в руку"): bird feed. One unit is one handful. */
	Feed,
	/** Worn (clothes, the head lamp, binoculars): goes into its Slot. */
	Wear,
	/** Set up on the ground in front of the hero (Tab: "Поставить"): the bird feeder (UBirdFeederSubsystem). */
	Place,
};

/** How a thing looks in the hand and on a vending machine's tray (ALyudGoodsItem builds it from engine shapes; bottles keep ABottleItem). */
UENUM()
enum class ELyudItemLook : uint8
{
	/** The default: a bottle when Flavor is set (ABottleItem), else a ball. */
	Auto,
	/** A paper or foil packet standing up: Size is depth, width, height (cm). */
	Pack,
	/** A thin flat thing (magazine, newspaper, postcard, badge). */
	Flat,
	/** A paper cup with a lid. */
	Cup,
	/** A glass in a holder. */
	Glass,
	/** A glass bottle without a label texture (water). */
	Bottle,
	/** A cone with a scoop (ice cream). */
	Cone,
	/** The weekend fair's things with a handle (City/LyudFairGoods, docs/weekend_fair.md "In the hand"): held by it in the fist,
	 *  thumb up. A ball on a stick (a candy apple; Size X its width), and a big soft one (candy floss, Size X over 12 cm). */
	Stick,
	/** A flat sweet on a stick: the rooster lollipop, a round one. */
	Lolly,
	/** A paper cone twisted from a sheet, point down, a heap on top (sugared nuts). */
	PaperCone,
	/** A balloon on a string: floats over the hand, trails in the air and the wind. */
	Balloon,
	/** A pinwheel on a stick: turns in the air of the walk and the wind, fast when blown on. */
	Pinwheel,
	/** A paper lantern hung from its bail: swings, glows after sunset. */
	Lantern,
};

/** Where a worn thing goes (the inventory's figure, top to bottom). Hand is ULyudInventory::Equipped. */
UENUM()
enum class ELyudEquipSlot : uint8
{
	None,
	Head,
	Neck,
	Outer,
	Body,
	Legs,
	Feet,
	Hand,
	/** Over everything, coat included (the yacht school's life jacket): a slot of its own so a coat stays on under it. Last, so saved slot numbers keep. */
	Vest,
};

/** One kind of item (the table is in LyudInventory.cpp): its icon (/Game/Inventory/Localized/<lang>/T_Icon_<Id>) and what it leaves behind. The words are in the string tables (item.<Id>.name / .desc). */
struct FLyudItemDef
{
	FName Id;
	ELyudItemKind Kind = ELyudItemKind::Misc;
	/** What is left in the inventory after it is used (an empty bottle). */
	FName Leaves;
	/** Bottles: the label texture and glass tint; the shape is a capsule (cm). */
	FName Flavor;
	float Radius = 3.f;
	float HalfLength = 0.f;
	/** Worn things and things held in the hand (feed). */
	ELyudEquipSlot Slot = ELyudEquipSlot::None;
	/** Vending goods: how it looks (ALyudGoodsItem), its size (X depth, Y width, Z height, cm), its colour, and the usual price in roubles. */
	ELyudItemLook Look = ELyudItemLook::Auto;
	FVector Size = FVector(6.f, 6.f, 6.f);
	FLinearColor Tint = FLinearColor(0.5f, 0.5f, 0.5f);
	int32 Price = 0;
};

/** One thing a trader sells: Count units of Item for Price roubles. */
struct FLyudShopGood
{
	FName Item;
	int32 Price = 0;
	int32 Count = 1;
};

/**
 * What the hero carries. The game instance keeps it (it outlives the level) and every save slot stores it
 * ("Inventory"): the items and the roubles. A new game starts with a few roubles in the pocket.
 *
 * Other systems use it through Get(): Add / Remove / Count, and Spend for money. Picking up an apple off the
 * ground: UHeroReachComponent::Take(item, [] { ULyudInventory::Get(this)->Add("apple"); }).
 */
UCLASS()
class LYUDMILOVSK_API ULyudInventory : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULyudInventory* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UPROPERTY(SaveGame)
	TMap<FName, int32> Counts;

	UPROPERTY(SaveGame)
	int32 Rubles = 100;

	/** The item in the hero's hand (none: the hand is free). It goes when the last one is used up. */
	UPROPERTY(SaveGame)
	FName Equipped;

	/** What the hero wears, one thing per slot (the clothes he woke up in at first). */
	UPROPERTY(SaveGame)
	TArray<FName> Worn;

	/** A food (or anything used up bit by bit) begun and put back: the share of one unit left (ULyudFoodSubsystem). */
	UPROPERTY(SaveGame)
	TMap<FName, float> Started;

	/** The item table; null for an unknown id. */
	static const FLyudItemDef* FindDef(FName Id);
	static FText ItemName(FName Id);
	static FText ItemDescription(FName Id);
	static const TArray<FLyudItemDef>& AllDefs();

	/** bReport false: no "get" / "use" for the quests (the thing only moves between the pocket and a plate or the hand,
	 *  it was got or used already: the diner's order and its hand-held dish). */
	void Add(FName Id, int32 Count = 1, bool bReport = true);
	bool Remove(FName Id, int32 Count = 1, bool bReport = true);
	int32 Count(FName Id) const;
	bool Spend(int32 Amount);
	/** Put the item in the hand (it must be held); NAME_None empties the hand. */
	void Equip(FName Id);
	/** The item in the hand and how many of it are left (none when the hand is free). */
	FName EquippedItem() const { return Count(Equipped) > 0 ? Equipped : FName(); }
	/** How many times the hand has swapped one held thing straight for another (Equip with a thing in the hand): the hand
	 *  dips toward the pocket and comes back up (UHeroBodyFeelSubsystem watches it). Not saved; a load does not swap. */
	int32 HandSwaps() const { return HandSwapCount; }
	void Earn(int32 Amount);

	/** Puts on a worn thing (taking off whatever was in its slot); false if it is not held or not wearable. */
	bool Wear(FName Id);
	/** Takes off the thing in Slot (Hand empties the hand). */
	void TakeOff(ELyudEquipSlot Slot);
	bool IsWorn(FName Id) const { return Worn.Contains(Id); }
	/** The thing in a slot (none if empty). */
	FName InSlot(ELyudEquipSlot Slot) const;
	static ELyudEquipSlot SlotOf(FName Id);
	static FText SlotName(ELyudEquipSlot Slot);
	static const TArray<ELyudEquipSlot>& Slots();

	/** A new game: the pocket as it starts. */
	void Reset();

	/** Items held, in table order, with counts. */
	TArray<TPair<FName, int32>> Held() const;

	DECLARE_MULTICAST_DELEGATE(FChanged);
	FChanged OnChanged;
	/** Count of Id went into the pocket (the HUD shows it). */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FAdded, FName /*Id*/, int32 /*Count*/);
	FAdded OnAdded;

private:
	int32 HandSwapCount = 0;
};

/**
 * The inventory's actions (use, the trader's screen) and the little prompt line for things you can use ("[E] Купить газировку"). The screen
 * does not pause the game; it takes away walking and looking and shows the mouse. Reads keys by polling, so it never
 * eats a key another system wants (E, F, F7, F10).
 */
UCLASS()
class LYUDMILOVSK_API ULyudInventoryUI : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudInventoryUI* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudInventoryUI, STATGROUP_Tickables); }

	/** The game screen (inventory, journal, map) or a trader's screen is up (the hero can neither walk nor look). */
	bool IsOpen() const;
	bool IsShopOpen() const { return bShop; }
	/** A shop or another system's screen (SetExternalScreen) shut this frame: the press that shut it is spent. */
	bool ScreenShutThisFrame() const { return ShopClosedFrame == GFrameCounter; }
	/** A drink from the pocket runs and Tab / Esc would still put it down (the game menu lets that Esc through). */
	bool CanPutDrinkDown() const;
	/** Opens the game screen on the inventory (ULyudGameScreen). */
	void Open();

	/** Pays for and takes shop good Index (the buy button; headless tests); false if the hero cannot pay. */
	bool BuyShopGood(int32 Index);

	/** A trade screen: Goods to buy with the hero's roubles; Title names the trader. Closed with T, Tab, I or Esc. */
	void OpenShop(const FText& Title, const TArray<FLyudShopGood>& Goods);
	/** Shop.Open close (headless checks). */
	void CloseShopForTest() { CloseShop(); }
	/** The trade list: move the selection by Delta rows (into view), or scroll it by wheel notches (keys, Shop.Scroll checks). */
	void ShopSelect(int32 Delta);
	void ShopScroll(float Notches);
	/** Selected row, scroll offset and its end (px) of the open trade list, for checks; false when no trade screen. */
	bool ShopState(int32& OutSelected, float& OutOffset, float& OutEnd) const;
	/** Closes the game screen. */
	void Close();

	/** Uses one of the item (drinks it, eats it): the screen closes and the hero's hand does it. */
	void Use(FName Id);
	/** Sets a Place item up in front of the hero (the bird feeder): the screen closes first. */
	void Place(FName Id);

	/** A good was bought at the trade screen (ULyudFoodSubsystem hands it over across the counter when the screen shuts). */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FShopBought, FName /*Id*/, int32 /*Count*/);
	FShopBought OnShopBought;
	/** What the good OnShopBought is telling of cost, all its units together (set just before the broadcast; a refund gives back
	 *  this, not the item's usual price). */
	int32 LastBoughtPrice = 0;

	/** One line near the bottom of the screen for Key's interactable; an empty line takes it away. */
	void SetPrompt(const UObject* Key, const FText& Text);
	/** Whose line the prompt is now (null: none shown). */
	const UObject* GetPromptOwner() const { return Prompt ? PromptKey.Get() : nullptr; }
	/** E is Key's to act on: its line is the one showing, or no line is up at all. One press must never do a thing whose line
	 *  another system's line has covered (E does two things, one of them unseen). Doors and the dialogue keep their own
	 *  priority (DoorInView, ANpcTalkDirector::UsePressed) and need not ask. */
	bool PromptAllows(const UObject* Key) const { const UObject* Owner = GetPromptOwner(); return !Owner || Owner == Key; }

	/** The icon picture of an item for the world (the label on goods), null when it has none. */
	UTexture2D* IconTexture(FName Id);

	/** The icon of an item (a neutral square when it has none). */
	const FSlateBrush* IconBrush(FName Id);

	/** The item as the hero's hand holds it, spawned at Pos; null for items with no look. */
	AActor* SpawnHeld(FName Id, const FVector& Pos);

	/** Walking and looking off, the mouse shown (a screen is up), or back. Counted: each Lock(true) is undone by one
	 *  Lock(false), and the input comes back when the last screen lets go. */
	void Lock(bool bLock);
	/** Nothing else is going on that a screen would get in the way of. bNeedHero: only on foot (not as a bird). */
	bool CanOpen(bool bNeedHero = true) const;
	/** A screen of another system is up (the restaurant's menu card): IsOpen is true and no other screen opens over it; Key null
	 *  when it closes (its closing key press then opens nothing else this frame). */
	void SetExternalScreen(const UObject* Key);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	/** Closes the trade screen: the game has the keys back at once, the panel fades out (SLyudFade::FadeAway) unless bAtOnce
	 *  (the world going away). */
	void CloseShop(bool bAtOnce = false);

	TSharedPtr<SLyudShop> Shop;
	TArray<FLyudShopGood> ShopGoods;
	bool bShop = false;
	TSharedPtr<SLyudPrompt> Prompt;
	TWeakObjectPtr<const UObject> PromptKey;
	TWeakObjectPtr<const UObject> ExternalScreen;
	/** How many screens hold the lock (the shop, the diary, the restaurant's menu, the transit diagram, a naming box): one
	 *  closing must not free the walk and the look while another is still up. */
	int32 LockCount = 0;
	uint64 ShopClosedFrame = 0;
	/** The frame a shop opened: its own T press must not shut it again (the traders' ticks and this one run in any order). */
	uint64 ShopOpenedFrame = 0;
	bool bUsing = false;
	/** A drink from the pocket (Use): how much is left in it (OnLevel), the swallows heard so far, its "Tab — stop" line up
	 *  (and the language it was written in), and Tab / Esc cutting it short (UHeroReachComponent::CutShort). */
	bool bDrinking = false;
	/** The bottle's level now (1 full; an open one put back earlier starts lower) and the swallows heard so far. */
	float DrinkLeft = 1.f;
	int32 Gulps = 0;
	/** The item being drunk (its open level goes into the pocket's Started at each swallow, as a bitten food's at each bite). */
	FName DrinkId;
	/** How many of the drink's four swallows are due once the level is down to Level. */
	static int32 SwallowsDue(float Level);
	bool bDrinkLine = false;
	FString DrinkLineLang;
	void OnSip(float Left);
	void TickDrink(APlayerController* PC);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTexture2D>> Icons;
	TMap<FName, TSharedPtr<FSlateBrush>> Brushes;
	/** The language the icons were loaded in (a switch refills them). */
	FString IconLanguage;
	TSharedPtr<FSlateBrush> BlankBrush;
};

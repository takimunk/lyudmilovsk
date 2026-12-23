#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "LyudLookEase.h"
#include "Templates/PimplPtr.h"
#include "World/LyudFrontEnd.h"
#include "LyudKitchen.generated.h"

class APlayerController;
class AHeroCharacter;
class AStaticMeshActor;
class SLyudCityPage;
namespace LyudKitchen { struct FPot; }

/**
 * Cooking from what the hero grew and caught (docs/kitchen.md, backlog item 34). At a stove of the town (the commune
 * canteens' and the sanatorium's, reached at their counters; the town hall's kitchen, a few homes') Y opens the recipes:
 * ukha, fried potatoes with dill, fried fish, a salad, strawberry jam. The ingredients leave the pockets, the pot is on
 * the fire for half a minute or so and asks for a hand once or twice (Y: skim, stir, turn, salt); Y again takes it off when
 * it is done. A dish cooked without a slip gives a portion more; one left on the fire burns. The dishes are food items
 * (eaten by hand, gifts friends like). A jar of his own jam goes to the market's Sunday contest like the neighbour's. The
 * «Янтарь»'s kitchen door buys fresh vegetables with the fish (ULyudFishing asks VegOffer / SellVeg).
 *
 * The rules are LyudKitchen (Private/Kitchen/KitchenModel, plain C++, tools/kitchensim). Stamps "cook/<piece>", quest events
 * "cook dish" and "cook <recipe>", diary notes. A thing with what=hot_plate opens the same page with E (act "hot_plate",
 * "open": "cook"), as a one-ring plate (no jam). Nothing is placed in the level: the stoves are the town's own things;
 * while a dish cooks its vessel (the restaurant's pan or pot, the diner's bowl) stands on the stove's top;
 * lifted off when done, it is set back there empty and taken away once he has walked off. The pot is not saved: a game loaded mid-cooking gives back what went into it (PotBack*).
 *
 * Console: lyud.Kitchen.Info, lyud.Kitchen.Open, lyud.Kitchen.Cook <recipe>, lyud.Kitchen.Finish, lyud.Kitchen.Kit.
 */
UCLASS()
class LYUDMILOVSK_API ULyudKitchen : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	ULyudKitchen();
	virtual ~ULyudKitchen() override;

	static ULyudKitchen* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudKitchen, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bBegun; }

	/** The recipes' page is up (others who use the digits or Y step aside). */
	bool HasPageUp() const { return Page.IsValid(); }
	/** Y here is the kitchen's (its page is up, he stands at a stove, or by the pot on the fire): a counter's Y deal steps aside. */
	bool ClaimsY() const;

	/** What the «Янтарь»'s kitchen would take of the pockets' vegetables now (its day's want left): how many, for how much. */
	int32 VegOffer(int32* OutRoubles = nullptr) const;
	/** Sells it those; the roubles (0: nothing it wants). */
	int32 SellVeg();

	// --- console and developer mode
	FString Report() const;
	/** The recipes' page wherever he stands (as at a stove). */
	void DevOpen();
	/** Puts a recipe on the fire wherever he stands (as at a stove); false when the pockets lack something. */
	bool DevCook(const FString& Recipe);
	/** What is on the fire is done this moment, without a slip, and comes off; nothing on: cooks the first dish he can. */
	void DevFinish();
	/** Ingredients for all five dishes. */
	void DevKit();

	/** Recipes cooked at least once (a bit per recipe of LyudKitchen::Recipes), dishes cooked, dishes burnt. */
	UPROPERTY(SaveGame) int32 CookedBits = 0;
	UPROPERTY(SaveGame) int32 Dishes = 0;
	UPROPERTY(SaveGame) int32 Burnt = 0;
	/** The once-ever hints said (a bit each: the first stove, the first slip; LyudKitchenImpl::Taught*). */
	UPROPERTY(SaveGame) int32 TaughtBits = 0;
	/** The restaurant's buying of vegetables: the day it counts (days since 2000), things taken that day, all it paid. */
	UPROPERTY(SaveGame) int32 VegDay = -1;
	UPROPERTY(SaveGame) int32 VegTaken = 0;
	UPROPERTY(SaveGame) int32 VegRoubles = 0;
	/** What went into the pot on the fire, one entry a thing (a fish with its species and grams; none: not a fish). Kept while
	 *  it cooks, emptied at saving when nothing (or only a burnt pot) is on; given back to the pockets once after a load. */
	UPROPERTY(SaveGame) TArray<FName> PotBackItems;
	UPROPERTY(SaveGame) TArray<FName> PotBackSpecies;
	UPROPERTY(SaveGame) TArray<float> PotBackGrams;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	struct FSpot
	{
		FVector At = FVector::ZeroVector;
		/** 0 a hot plate, 1 a stove (LyudKitchen::EHeat). */
		uint8 Heat = 1;
		/** Its kitchen's hours [From, To). */
		int32 From = 0, To = 24;
		/** Opened with E by the thing's own act ("open": "cook"), not with Y. */
		bool bByAct = false;
	};

	void FindSpots();
	int32 NearestSpot(const FVector& From, float WithinCm, bool bByAct) const;
	bool SpotOpen(const FSpot& Spot) const;
	int32 Held(const FString& Item) const;
	/** Does he know the recipe (a start one, or the town's stamp "recipes/<id>" a resident's answer gave). */
	bool KnowsRecipe(int32 Recipe) const;
	void OnCityOpen(FName Screen, int32 Thing);
	void OpenPage(int32 Spot, uint8 Heat);
	void ClosePage();
	void TickPage(APlayerController* PC);
	bool Start(int32 Recipe, uint8 Heat, int32 Spot, const FVector& At);
	void TickPot(float DeltaTime, const AHeroCharacter* Hero);
	/** Off the fire (Y on a done or burnt pot): the dish into the pockets, the lift, the result told (ResultInstead's words, if
	 *  given, for the plain result line). */
	void TakeOffNow(const FText* ResultInstead = nullptr);
	/** The pan, the pot or the bowl of the dish put on the stove's top (a restaurant's or the diner's mesh, traced onto the
	 *  surface under the stove's point); nothing when no top is found or the mesh is not imported. Gone when it comes off. */
	void ShowVessel(const FVector& At);
	void HideVessel();
	/** The vessel settling onto the ring, and a tended step: the view eased to it, the hand at it stirring (or turning),
	 *  the vessel jostled. Runs only while one of them does. */
	void TickVessel(float DeltaTime, AHeroCharacter* Hero, APlayerController* PC);
	/** Y tended a step: the hand goes to the vessel for a moment. */
	void StartStir(AHeroCharacter* Hero, APlayerController* PC);
	/** Off the fire: the vessel lifted from the ring toward him, the hand on it, the view eased to it (false: no vessel). */
	bool StartLift(AHeroCharacter* Hero, APlayerController* PC);
	/** The lift is at its top (or there was none): the plate's knock and the result line, the taste a moment later, and the
	 *  vessel set back on the ring, where it stays empty until he walks off. */
	void EndLift();
	void SetPrompt(const FText& Text);
	void Toast(const FText& Text) const;
	int32 Today() const;

	bool bBegun = false;
	float SpotsIn = 0.f;
	float NearIn = 0.f;
	TArray<FSpot> Spots;
	int32 NearSpot = -1;
	bool bHinted = false;

	// the recipes' page
	TSharedPtr<SLyudCityPage> Page;
	int32 PageSpot = -1;
	uint8 PageHeat = 1;
	/** The recipes the page lists, by the digit (1 .. 9, 0): indexes into LyudKitchen::Recipes(). */
	TArray<int32> PageRecipes;
	uint64 PageFrame = 0;
	/** The language the page was last built in, and the pot prompt last looked up (its key, language and words): per world, not shared statics. */
	FString PageLang;
	int32 WantKey = MIN_int32;
	FString WantLang;
	FText WantText;
	TWeakObjectPtr<APlayerController> MoveBlockedBy;

	// the pot on the fire
	TPimplPtr<LyudKitchen::FPot> Pot;
	FVector PotAt = FVector::ZeroVector;
	int32 PotBerries = 2;
	float SoundIn = 0.f;
	/** The vessel on the fire (ShowVessel), where it stands, and its yaw at rest. */
	TWeakObjectPtr<AStaticMeshActor> Vessel;
	FVector VesselAt = FVector::ZeroVector;
	float VesselYaw = 0.f;
	/** The dish began before its mesh was in memory (prefetched from OpenPage): TickVessel shows it at VesselWaitAt once it is. */
	bool bVesselWaiting = false;
	FVector VesselWaitAt = FVector::ZeroVector;
	/** Seconds since it was put on (below 0: settled), since a step was tended (below 0: none), the view's ease to it. */
	float VesselT = -1.f;
	float StirT = -1.f;
	/** Seconds since the pot's second call or the smoke set the vessel rattling (below 0: still). */
	float RattleT = -1.f;
	/** Off the fire: seconds into the lift (below 0: none), from and to, whether it was a dish (not burnt), the result line
	 *  told when it ends, and the taste told TasteIn seconds after (below 0: none waiting). */
	float LiftT = -1.f;
	FVector LiftFrom = FVector::ZeroVector;
	FVector LiftTo = FVector::ZeroVector;
	bool bLiftOk = false;
	/** Served out: seconds into setting it back on the ring (below 0: none); then it stands there empty (bVesselCold) till he
	 *  walks off. */
	float LowerT = -1.f;
	bool bVesselCold = false;
	FText LiftResult;
	FText TasteText;
	float TasteIn = -1.f;
	bool bStirHand = false;
	FLyudLookEase StirLook;
	bool bAwayWarned = false;
	FText PromptText;
	FDelegateHandle OpenHandle;
	FDelegateHandle NewGameHandle;
	FDelegateHandle BeforeSaveHandle;
	FDelegateHandle AfterLoadHandle;
	FDelegateHandle BeforeLoadHandle;
};

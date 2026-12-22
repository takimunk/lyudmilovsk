#include "Kitchen/LyudKitchen.h"
#include "LyudStr.h"

#include "KitchenModel.h"
#include "Audio/LyudSoundscape.h"
#include "City/LyudCityThings.h"
#include "City/SLyudCityPage.h"
#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fishing/LyudFishing.h"
#include "Fishing/FishingModel.h"
#include "GameFramework/PlayerController.h"
#include "Garden/LyudGarden.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Misc/PackageName.h"
#include "Plants/GameCalendar.h"
#include "World/LyudPrefetch.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudLeaveKey.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#define LYUD_KITCHEN_DEV 1
#else
#define LYUD_KITCHEN_DEV 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLyudKitchen, Log, All);

namespace LyudKitchenImpl
{
	/** A stove is reached from this far (cm, flat) and this much up or down; the pot is tended from a little further. */
	constexpr float SpotReach = 260.f;
	constexpr float SpotHeight = 220.f;
	constexpr float PotReach = 380.f;
	/** He has walked off from a pot that wants him when he is this far. */
	constexpr float AwayCm = 900.f;
	/** The fire's sound is played again this often while the pot is on (s). */
	constexpr float SoundEvery = 3.5f;

	/** The town's things that are stoves: the act (without its "@role"), the fire, the kitchen's hours, opened by its own act. */
	struct FStoveAct
	{
		const TCHAR* Act;
		uint8 Heat;
		int32 From, To;
		bool bByAct;
	};
	const FStoveAct StoveActs[] = {
		{ TEXT("buy_canteen"), 1, 8, 19, false },              // the commune houses' canteens: the cook lets him to the second ring
		{ TEXT("buy_sanatorium_buffet"), 1, 7, 21, false },    // the sanatorium's dining room: the kitchen behind the buffet
		{ TEXT("hall_boil_soup"), 1, 0, 24, false },           // the town hall's kitchen
		{ TEXT("stove"), 1, 0, 24, false },
		{ TEXT("un_t_stove"), 1, 0, 24, false },
		{ TEXT("keeper_stove"), 0, 0, 24, false },             // the lighthouse keeper's ring
		{ TEXT("t1h1_cube_tea"), 0, 0, 24, false },
		{ TEXT("hot_plate"), 0, 0, 24, true },                 // a room's hot plate: E, the act's own "open": "cook"
	};

	FString CookBareAct(const FString& Act)
	{
		int32 At = INDEX_NONE;
		return Act.FindChar(TEXT('@'), At) ? Act.Left(At) : Act;
	}

	const FStoveAct* StoveOf(const FString& Act)
	{
		const FString Bare = CookBareAct(Act);
		for (const FStoveAct& A : StoveActs)
		{
			if (Bare == A.Act)
			{
				return &A;
			}
		}
		return nullptr;
	}

	/** What the dish is cooked in, by the fire's sound: the restaurant's frying pan or its stock pot (imported with the
	 *  restaurant, docs/restaurant.md), the diner's bowl for a cold dish. */
	const TCHAR* CookVesselPath(const std::string& Sound)
	{
		if (Sound == "pan_sizzle")
		{
			return TEXT("/Game/Restaurant/Meshes/SM_RT_FryPan");
		}
		if (Sound.empty())
		{
			return TEXT("/Game/Diner/Meshes/SM_Diner_Bowl");
		}
		return TEXT("/Game/Restaurant/Meshes/SM_RT_StockPot");
	}

	/** CookVesselPath's package as an object path (/Game/X/SM_X.SM_X), for ULyudPrefetch and FindObject. */
	FString CookVesselObject(const TCHAR* Package)
	{
		const FString Path(Package);
		return Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	/**
	 * The fire's sound, played as a one-shot every SoundEvery seconds. The recipes name the sounds wanted (pan_sizzle,
	 * steam_hiss), which have no imported take (pan_sizzle has no pool; steam_hiss stands in as the Winter banya's ladle,
	 * imported since 2026-12-22 but a splash on the stones, too much every few seconds: it is the boil-over's, TickPot),
	 * and the only frying sounds (rest_sizzle, wfair_sizzle) are loops, never for PlayEffect. Until
	 * real one-shots are imported these play instead: a drag's soft crackle of burning paper for the fat in the pan (2.5 s,
	 * not a loop), a slow stream of bubbles for the simmering pot (2 s, not a loop; muffled, as through the lid).
	 */
	FName CookFirePool(const std::string& Sound)
	{
		return Sound == "pan_sizzle" ? FName(TEXT("cig_drag")) : FName(TEXT("swim_bubbles"));
	}

	/** Seconds the vessel takes to settle onto the stove, and how far over it it starts (cm). */
	constexpr float VesselSettle = 0.3f;
	constexpr float VesselDrop = 6.f;
	/** A tended step: how long the hand stays at the vessel (s), how far the arm reaches from the eyes (cm). */
	constexpr float StirSeconds = 0.9f;
	constexpr float ArmCm = 62.f;

	/** The waiting step's line: its call ("The froth is up!   Y: skim it"), and once it has called twice "Quick!" before it. */
	FText PotLine(const LyudKitchen::FRecipe& R, const LyudKitchen::FPot& Pot)
	{
		if (Pot.OpenStep < 0 || Pot.OpenStep >= static_cast<int>(R.Steps.size()))
		{
			return FText::GetEmpty();
		}
		const FText Step = LyudText::Get(TEXT("ui.cook.step.") + LyudStr::Str(R.Steps[(size_t)Pot.OpenStep].What));
		return Pot.bUrged ? LyudText::Get(TEXT("ui.cook.urge"), { FStringFormatArg(Step.ToString()) }) : Step;
	}

	/** The lid's (the pan's) rattle at a second call or the smoke: how long (s), how far it turns (degrees) and hops (cm). */
	constexpr float RattleSeconds = 0.8f;
	constexpr float RattleDeg = 3.f;
	constexpr float RattleHop = 0.6f;

	/** ULyudKitchen::TaughtBits: the first stove's hint was said; the first slip's. */
	constexpr int32 TaughtStove = 1;
	constexpr int32 TaughtSlip = 2;

	/** Off the fire: the vessel lifted from the ring toward the cook (s, cm up, cm toward him); the taste comes this long after. */
	constexpr float LiftSeconds = 0.75f;
	constexpr float LiftUp = 20.f;
	constexpr float LiftToward = 16.f;
	constexpr float TasteAfter = 1.3f;
	/** Then (the dish told, served out) it is set back on the ring (s), and taken away once he is this far from it (cm). */
	constexpr float LowerSeconds = 0.45f;
	constexpr float ColdGoneCm = 600.f;

	/** The cook's fist at Target (world), as far as the arm reaches from the eyes: thumb up, the palm toward his middle, the
	 *  fingers forward and down (a spoon's or a handle's grip). */
	FHeroHoldPose CookHandAt(const AHeroCharacter& Hero, const APlayerController& PC, const FVector& Target, float Curl)
	{
		const FTransform Frame(FRotator(0.f, PC.GetControlRotation().Yaw, 0.f), Hero.EyeLocation());
		FVector Local = Frame.InverseTransformPosition(Target);
		if (Local.Size() > ArmCm)
		{
			Local = Local.GetSafeNormal() * ArmCm;
		}
		FHeroHoldPose H;
		H.Pos = Local;
		H.FingerDir = FVector(0.8f, 0.f, -0.6f);
		H.PalmNormal = FVector(0.f, -1.f, 0.f);
		H.Curl = Curl;
		H.PitchFollow = 0.f;
		H.BlendTime = 0.2f;
		return H;
	}

	FText RecipeName(const LyudKitchen::FRecipe& R)
	{
		return LyudText::Get(TEXT("ui.cook.recipe.") + LyudStr::Str(R.Id));
	}

	FString CookNeedName(const std::string& Item)
	{
		return Item == LyudKitchen::AnyFish ? LyudText::Get(TEXT("ui.cook.fish")).ToString() : ULyudInventory::ItemName(FName(*LyudStr::Str(Item))).ToString().ToLower();
	}

	FString CookNeedList(const std::vector<LyudKitchen::FNeed>& Needs)
	{
		FString Out;
		for (const LyudKitchen::FNeed& N : Needs)
		{
			if (!Out.IsEmpty())
			{
				Out += TEXT(", ");
			}
			Out += LyudText::Get(TEXT("ui.cook.need"), { FStringFormatArg(CookNeedName(N.Item)), FStringFormatArg(N.Count) }).ToString();
		}
		return Out;
	}
}

using namespace LyudKitchenImpl;

ULyudKitchen::ULyudKitchen() = default;
ULyudKitchen::~ULyudKitchen() = default;

ULyudKitchen* ULyudKitchen::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudKitchen>() : nullptr;
}

void ULyudKitchen::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Pot = MakePimpl<LyudKitchen::FPot>();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Kitchen"), this);
		NewGameHandle = Saves->OnNewGame.AddWeakLambda(this, [this]()
		{
			ClosePage();
			if (Pot)
			{
				*Pot = LyudKitchen::FPot();
			}
			HideVessel();
			TasteIn = -1.f;
			CookedBits = Dishes = Burnt = VegTaken = VegRoubles = TaughtBits = 0;
			VegDay = -1;
			PotBackItems.Reset();
			PotBackSpecies.Reset();
			PotBackGrams.Reset();
		});
		// the pot is not saved: what went into it is (a burnt pot's is gone), and comes back to the pockets after a load. On
		// OnAfterLoad, not OnGameLoaded: the pockets (inventory, the fish's weights) are read in by then, whatever the order.
		BeforeSaveHandle = Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			if (!Pot || !Pot->Busy() || Pot->State == LyudKitchen::EPot::Burnt)
			{
				PotBackItems.Reset();
				PotBackSpecies.Reset();
				PotBackGrams.Reset();
			}
		});
		// the live pot is the game being left: emptied before the save comes in (its things were taken from pockets the
		// load replaces; left on, it cooked a free dish, or one of a save made with the same pot on gave its things back twice)
		BeforeLoadHandle = Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			ClosePage();
			if (Pot)
			{
				*Pot = LyudKitchen::FPot();
			}
			HideVessel();
			TasteIn = -1.f;
			SetPrompt(FText::GetEmpty());
		});
		AfterLoadHandle = Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			ULyudInventory* Inv = ULyudInventory::Get(this);
			ULyudFishingState* Fish = ULyudFishingState::Get(this);
			for (int32 I = 0; Inv && I < PotBackItems.Num(); ++I)
			{
				if (PotBackItems[I].IsNone())
				{
					continue;
				}
				// (given back, not found: no "get" told to the quests again at every load of this save)
				Inv->Add(PotBackItems[I], 1, false);
				const FName Species = PotBackSpecies.IsValidIndex(I) ? PotBackSpecies[I] : NAME_None;
				if (Fish && !Species.IsNone() && PotBackGrams.IsValidIndex(I) && PotBackGrams[I] > 0.f)
				{
					Fish->Pocket(Species, PotBackGrams[I]);
				}
			}
			if (Inv && PotBackItems.Num() > 0)
			{
				UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN the pot left on the fire at saving: %d things back in the pockets"), PotBackItems.Num());
			}
			PotBackItems.Reset();
			PotBackSpecies.Reset();
			PotBackGrams.Reset();
		});
	}
	if (ULyudCityThings* Things = ULyudCityThings::Get(&InWorld))
	{
		OpenHandle = Things->OnOpen.AddUObject(this, &ULyudKitchen::OnCityOpen);
	}
	bBegun = true;
}

void ULyudKitchen::Deinitialize()
{
	ClosePage();
	HideVessel();
	SetPrompt(FText::GetEmpty());
	if (ULyudCityThings* Things = ULyudCityThings::Get(this))
	{
		Things->OnOpen.Remove(OpenHandle);
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnNewGame.Remove(NewGameHandle);
		Saves->OnBeforeSave.Remove(BeforeSaveHandle);
		Saves->OnAfterLoad.Remove(AfterLoadHandle);
		Saves->OnBeforeLoad.Remove(BeforeLoadHandle);
	}
	bBegun = false;
	Super::Deinitialize();
}

void ULyudKitchen::FindSpots()
{
	// the town's things are read in the background after play begins: asked again until they are there
	ULyudCityThings* Things = ULyudCityThings::Get(this);
	if (!Things)
	{
		return;
	}
	TArray<FCityThingRef> Refs;
	TArray<const FStoveAct*> Acts;
	Things->GetThingsByAct([&Acts](const FString& Act)
	{
		if (const FStoveAct* A = StoveOf(Act))
		{
			Acts.Add(A);
			return true;
		}
		return false;
	}, Refs);
	if (Refs.Num() != Acts.Num())
	{
		return;
	}
	Spots.Reset(Refs.Num());
	for (int32 I = 0; I < Refs.Num(); ++I)
	{
		FSpot S;
		S.At = Refs[I].Location;
		S.Heat = Acts[I]->Heat;
		S.From = Acts[I]->From;
		S.To = Acts[I]->To;
		S.bByAct = Acts[I]->bByAct;
		Spots.Add(S);
	}
	if (Spots.Num() > 0)
	{
		UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN %d stoves in town"), Spots.Num());
	}
}

int32 ULyudKitchen::NearestSpot(const FVector& From, float WithinCm, bool bByAct) const
{
	int32 Best = -1;
	float BestDist = WithinCm;
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		const float Dist = FVector::Dist2D(From, Spots[I].At);
		if (Spots[I].bByAct == bByAct && Dist < BestDist && FMath::Abs(From.Z - Spots[I].At.Z) < SpotHeight)
		{
			Best = I;
			BestDist = Dist;
		}
	}
	return Best;
}

bool ULyudKitchen::SpotOpen(const FSpot& Spot) const
{
	const int32 Hour = UGameCalendar::NowIn(GetWorld()).GetHour();
	return Hour >= Spot.From && Hour < Spot.To;
}

int32 ULyudKitchen::Today() const
{
	return static_cast<int32>((UGameCalendar::NowIn(GetWorld()) - FDateTime(2000, 1, 1)).GetTotalDays());
}

int32 ULyudKitchen::Held(const FString& Item) const
{
	if (Item == UTF8_TO_TCHAR(LyudKitchen::AnyFish))
	{
		// every caught fish in the pocket, as Start takes them (BiggestHeld over all kinds), not only those the Gastronom buys
		const ULyudInventory* Pocket = ULyudInventory::Get(this);
		int32 N = 0;
		for (int32 C = 0; Pocket && C < LyudFishing::NumCatchable(); ++C)
		{
			N += Pocket->Count(FName(ANSI_TO_TCHAR(LyudFishing::ItemOf(LyudFishing::Catchable(C).Id).c_str())));
		}
		return N;
	}
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	return Inv ? Inv->Count(FName(*Item)) : 0;
}

bool ULyudKitchen::KnowsRecipe(int32 Recipe) const
{
	const std::vector<LyudKitchen::FRecipe>& All = LyudKitchen::Recipes();
	if (Recipe < 0 || Recipe >= static_cast<int32>(All.size()))
	{
		return false;
	}
	const ULyudCityThings* Things = ULyudCityThings::Get(this);
	return LyudKitchen::Knows(All[(size_t)Recipe], [Things](const std::string& Stamp) { return Things && Things->HasStamp(LyudStr::Str(Stamp)); });
}

void ULyudKitchen::SetPrompt(const FText& Text)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// the same line again: written only when the slot has come free (another prompt, a door, the vending machine, took it
	// meanwhile and let go), else the pot's line stayed gone until its next event
	if (Text.EqualTo(PromptText) && (Text.IsEmpty() || !UI || UI->GetPromptOwner()))
	{
		return;
	}
	PromptText = Text;
	if (UI)
	{
		UI->SetPrompt(this, Text);
	}
}

void ULyudKitchen::Toast(const FText& Text) const
{
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(Text);
	}
}

void ULyudKitchen::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	if (!Hero || !Pot)
	{
		ClosePage();
		SetPrompt(FText::GetEmpty());
		return;
	}
	if (Spots.Num() == 0)
	{
		SpotsIn -= DeltaTime;
		if (SpotsIn <= 0.f)
		{
			SpotsIn = 2.f;
			FindSpots();
		}
	}
	TickPot(DeltaTime, Hero);
	TickVessel(DeltaTime, Hero, PC);
	if (Page)
	{
		TickPage(PC);
		return;
	}
	// which stove he stands at (looked for four times a second)
	NearIn -= DeltaTime;
	if (NearIn <= 0.f)
	{
		NearIn = 0.25f;
		const int32 Was = NearSpot;
		NearSpot = NearestSpot(Hero->GetActorLocation(), SpotReach, false);
		if (NearSpot != Was)
		{
			bHinted = false;
		}
		// said once an approach, and only when there is something to cook: the stove's own prompt line stays the thing's
		if (NearSpot >= 0 && !bHinted && !Pot->Busy() && SpotOpen(Spots[NearSpot])
			&& LyudKitchen::AnyToCook(static_cast<LyudKitchen::EHeat>(Spots[NearSpot].Heat), [this](const std::string& Item) { return Held(LyudStr::Str(Item)); },
				[Things = ULyudCityThings::Get(this)](const std::string& Stamp) { return Things && Things->HasStamp(LyudStr::Str(Stamp)); }))
		{
			bHinted = true;
			TaughtBits |= TaughtStove;
			Toast(LyudText::Get(Spots[NearSpot].Heat ? TEXT("ui.cook.hint") : TEXT("ui.cook.hint_plate")));
		}
		else if (NearSpot >= 0 && !bHinted && !(TaughtBits & TaughtStove) && Dishes == 0 && !Pot->Busy() && SpotOpen(Spots[NearSpot]))
		{
			// the first stove ever, with nothing to cook yet in the pockets: once, what Y does here and what it wants
			bHinted = true;
			TaughtBits |= TaughtStove;
			Toast(LyudText::Get(TEXT("ui.cook.hint_first")));
		}
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	const ULyudCityThings* City = ULyudCityThings::Get(World);
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	// (not from the saddle or with a bicycle led by hand: the hands are on its bars)
	const bool bCalm = UI && UI->CanOpen(true) && !(City && City->HasModeUp()) && !(Menu && Menu->IsOpen()) && !PC->IsMoveInputIgnored()
		&& !Hero->IsOnBike() && !Hero->IsLeadingBike();
	if (!bCalm || !PC->WasInputKeyJustPressed(EKeys::Y))
	{
		return;
	}
	if (Pot->Busy())
	{
		if (FVector::Dist2D(Hero->GetActorLocation(), PotAt) > PotReach)
		{
			if (NearSpot >= 0)
			{
				Toast(LyudText::Get(TEXT("ui.cook.busy")));
			}
			return;
		}
		if (LyudKitchen::Tend(*Pot))
		{
			StartStir(Hero, PC);
			// the spoon (or the spatula) against the pot or the pan: the step heard as done
			if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
			{
				Scape->PlayEffect(TEXT("rest_clink"), PotAt, 0.6f);
			}
			Toast(LyudText::Get(TEXT("ui.cook.tended")));
			SetPrompt(LyudText::Get(TEXT("ui.cook.cooking"), { FStringFormatArg(RecipeName(LyudKitchen::Recipes()[(size_t)Pot->Recipe]).ToString()) }));
		}
		else if (LyudKitchen::CanTakeOff(*Pot))
		{
			TakeOffNow();
		}
		return;
	}
	if (NearSpot >= 0)
	{
		const FSpot& Spot = Spots[NearSpot];
		if (!SpotOpen(Spot))
		{
			Toast(LyudText::Get(TEXT("ui.cook.closed"), { FStringFormatArg(Spot.From), FStringFormatArg(Spot.To) }));
			return;
		}
		OpenPage(NearSpot, Spot.Heat);
	}
}

bool ULyudKitchen::ClaimsY() const
{
	if (Page.IsValid() || NearSpot >= 0)
	{
		return true;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	return Pot && Pot->Busy() && Pawn && FVector::Dist2D(Pawn->GetActorLocation(), PotAt) <= PotReach;
}

// --- the recipes' page --------------------------------------------------------------------------------------------------

void ULyudKitchen::OnCityOpen(FName Screen, int32)
{
	if (Screen != TEXT("cook"))
	{
		return;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Pot && Pot->Busy())
	{
		Toast(LyudText::Get(TEXT("ui.cook.busy")));
		return;
	}
	const int32 Spot = Pawn ? NearestSpot(Pawn->GetActorLocation(), 2.f * SpotReach, true) : -1;
	OpenPage(Spot, Spot >= 0 ? Spots[Spot].Heat : 0);
}

void ULyudKitchen::OpenPage(int32 Spot, uint8 Heat)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || !Pot || Pot->Busy())
	{
		return;
	}
	const LyudKitchen::FPockets Pockets = [this](const std::string& Item) { return Held(LyudStr::Str(Item)); };
	FString Body;
	int32 Line = 0;
	int32 Unknown = 0;
	const int32 Month = UGameCalendar::NowIn(World).GetMonth();
	PageRecipes.Reset();
	const std::vector<LyudKitchen::FRecipe>& All = LyudKitchen::Recipes();
	for (int32 Index = 0; Index < static_cast<int32>(All.size()); ++Index)
	{
		const LyudKitchen::FRecipe& R = All[(size_t)Index];
		// only what he knows (the town teaches the rest), at most the ten digits
		if (!KnowsRecipe(Index) || PageRecipes.Num() >= LyudKitchen::MaxPage)
		{
			Unknown += KnowsRecipe(Index) ? 0 : 1;
			continue;
		}
		PageRecipes.Add(Index);
		Line = PageRecipes.Num() % 10;
		FString Name = RecipeName(R).ToString();
		if (!LyudKitchen::InSeason(R, Month))
		{
			Name = LyudText::Get(TEXT("ui.cook.off_season"), { FStringFormatArg(Name) }).ToString();
		}
		const FString Needs = CookNeedList(R.Needs);
		const std::vector<LyudKitchen::FNeed> Lack = LyudKitchen::Missing(R, Pockets);
		if (!LyudKitchen::CanCookOn(R, static_cast<LyudKitchen::EHeat>(Heat)))
		{
			Body += LyudText::Get(TEXT("ui.cook.line_stove"), { FStringFormatArg(Line), FStringFormatArg(Name), FStringFormatArg(Needs) }).ToString();
		}
		else if (Lack.empty())
		{
			Body += LyudText::Get(TEXT("ui.cook.line_ok"), { FStringFormatArg(Line), FStringFormatArg(Name), FStringFormatArg(Needs) }).ToString();
		}
		else
		{
			Body += LyudText::Get(TEXT("ui.cook.line_lack"), { FStringFormatArg(Line), FStringFormatArg(Name), FStringFormatArg(Needs), FStringFormatArg(CookNeedList(Lack)) }).ToString();
		}
		Body += TEXT("\n");
	}
	if (Unknown > 0)
	{
		Body += LyudText::Get(TEXT("ui.cook.unknown"), { FStringFormatArg(Unknown) }).ToString();
	}
	if (!Page)
	{
		Page = SNew(SLyudCityPage);
		Viewport->AddViewportWidgetContent(Page.ToSharedRef(), 61);
		// the recipes' page turned up (not on a rebuild after a language switch): its paper heard, as the restaurant's card
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			const APawn* Reader = UGameplayStatics::GetPlayerPawn(this, 0);
			Scape->PlayEffect(TEXT("rest_menu"), Reader ? Reader->GetActorLocation() + FVector(0.f, 0.f, 120.f) : (Spots.IsValidIndex(Spot) ? Spots[Spot].At : FVector::ZeroVector), 0.45f);
		}
	}
	Page->SetScreen(false);
	Page->SetPage(LyudText::Get(Heat ? TEXT("ui.cook.title") : TEXT("ui.cook.title_plate")), FText::FromString(Body.TrimEnd()), LyudText::Get(TEXT("ui.cook.keys")));
	PageSpot = Spot;
	PageHeat = Heat;
	PageFrame = GFrameCounter;
	// the pan, the pot and the bowl load in the background while he reads the page: ShowVessel finds them in memory
	// instead of stopping the game thread for a package read when he picks a dish
	ULyudPrefetch::Ready(this, CookVesselObject(CookVesselPath("pan_sizzle")));
	ULyudPrefetch::Ready(this, CookVesselObject(CookVesselPath("steam_hiss")));
	ULyudPrefetch::Ready(this, CookVesselObject(CookVesselPath(std::string())));
	SetPrompt(FText::GetEmpty());
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	if (PC && !MoveBlockedBy.IsValid())
	{
		PC->SetIgnoreMoveInput(true);
		MoveBlockedBy = PC;
	}
	// the page's keys are its own: E under it must not run the stove's (or the counter's) town thing again
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetExternalScreen(this);
	}
}

void ULyudKitchen::ClosePage()
{
	if (Page)
	{
		UWorld* World = GetWorld();
		if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(Page.ToSharedRef());
		}
		Page.Reset();
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetExternalScreen(nullptr);
		}
	}
	if (APlayerController* PC = MoveBlockedBy.Get())
	{
		PC->SetIgnoreMoveInput(false);
	}
	MoveBlockedBy.Reset();
	PageSpot = -1;
}

void ULyudKitchen::TickPage(APlayerController* PC)
{
	UWorld* World = GetWorld();
	// the inventory UI counts this page as its external screen: only the game screen (diary, pockets) closes it
	const ULyudGameScreen* GameScreen = World ? ULyudGameScreen::Get(World) : nullptr;
	if (!World || !PC || (GameScreen && GameScreen->IsOpen()))
	{
		ClosePage();
		return;
	}
	// the page's words are baked in when it is built: a change of the language (from the menu, under it) builds it again;
	// OpenPage keeps the widget, the move block and the screen hold it already has
	const bool bLangChanged = !PageLang.IsEmpty() && PageLang != LyudText::Language();
	PageLang = LyudText::Language();
	if (bLangChanged)
	{
		OpenPage(PageSpot, PageHeat);
		return;
	}
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	if ((Menu && Menu->IsOpen()) || GFrameCounter == PageFrame)
	{
		return;
	}
	if (LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::SpaceBar) || PC->WasInputKeyJustPressed(EKeys::Y)
		|| PC->WasInputKeyJustPressed(EKeys::Tab))
	{
		ClosePage();
		return;
	}
	static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero };
	const int32 Num = FMath::Min<int32>(PageRecipes.Num(), UE_ARRAY_COUNT(Digits));
	for (int32 I = 0; I < Num; ++I)
	{
		if (!PC->WasInputKeyJustPressed(Digits[I]))
		{
			continue;
		}
		const int32 Spot = PageSpot;
		const uint8 Heat = PageHeat;
		const APawn* Pawn = PC->GetPawn();
		const FVector At = Spots.IsValidIndex(Spot) ? Spots[Spot].At : (Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector);
		const int32 Recipe = PageRecipes[I];
		ClosePage();
		Start(Recipe, Heat, Spot, At);
		return;
	}
}

// --- the pot ------------------------------------------------------------------------------------------------------------

bool ULyudKitchen::Start(int32 Recipe, uint8 Heat, int32, const FVector& At)
{
	const std::vector<LyudKitchen::FRecipe>& All = LyudKitchen::Recipes();
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Pot || !Inv || Recipe < 0 || Recipe >= static_cast<int32>(All.size()))
	{
		return false;
	}
	const LyudKitchen::FRecipe& R = All[(size_t)Recipe];
	if (Pot->Busy())
	{
		Toast(LyudText::Get(TEXT("ui.cook.busy")));
		return false;
	}
	if (!LyudKitchen::CanCookOn(R, static_cast<LyudKitchen::EHeat>(Heat)))
	{
		return false;
	}
	const std::vector<LyudKitchen::FNeed> Lack = LyudKitchen::Missing(R, [this](const std::string& Item) { return Held(LyudStr::Str(Item)); });
	if (!Lack.empty())
	{
		Toast(LyudText::Get(TEXT("ui.cook.lack"), { FStringFormatArg(CookNeedList(Lack)) }));
		return false;
	}
	// the berries' quality is the bed's last picking (the jar is as good as the worse of berries and cooking)
	const ULyudGarden* Garden = ULyudGarden::Get(this);
	PotBerries = Garden ? Garden->HarvestQuality(TEXT("strawberries")) : 2;
	ULyudFishingState* Fish = ULyudFishingState::Get(this);
	// what goes in is noted (PotBack*), to be given back if the game is saved with it on the fire and loaded
	PotBackItems.Reset();
	PotBackSpecies.Reset();
	PotBackGrams.Reset();
	const auto TakeFish = [this, Inv, Fish](FName Item)
	{
		const int32 Had = Inv->Count(Item);
		const TMap<FName, float> Before = Fish->BagGrams;
		const float Grams = Fish->TakeOne(this, Item);
		if (Item.IsNone() || Inv->Count(Item) >= Had)
		{
			return;
		}
		// its species: the one whose weight in the bag went down
		FName Species;
		for (const TPair<FName, float>& B : Before)
		{
			const float* Now = Fish->BagGrams.Find(B.Key);
			if (!Now || *Now < B.Value - 0.001f)
			{
				Species = B.Key;
				break;
			}
		}
		PotBackItems.Add(Item);
		PotBackSpecies.Add(Species);
		PotBackGrams.Add(Grams);
	};
	for (const LyudKitchen::FNeed& N : R.Needs)
	{
		if (N.Item == LyudKitchen::AnyFish)
		{
			// the biggest fish of the catch goes into the pot (its weight leaves the bag with it)
			for (int32 K = 0; Fish && K < N.Count; ++K)
			{
				TakeFish(Fish->BiggestHeld(this));
			}
		}
		else if (N.Item.rfind("fish_", 0) == 0 && Fish)
		{
			// a recipe of one kind (the spring's smelt, the autumn's herring): those fish, their weight out of the bag too
			for (int32 K = 0; K < N.Count; ++K)
			{
				TakeFish(FName(*LyudStr::Str(N.Item)));
			}
		}
		else
		{
			const FName Item = FName(*LyudStr::Str(N.Item));
			if (Inv->Remove(Item, N.Count))
			{
				for (int32 K = 0; K < N.Count; ++K)
				{
					PotBackItems.Add(Item);
					PotBackSpecies.Add(NAME_None);
					PotBackGrams.Add(0.f);
				}
			}
		}
	}
	EndLift();     // the last dish's lift, if it is still coming off: told now, before the new vessel goes on
	LyudKitchen::Begin(*Pot, Recipe, static_cast<LyudKitchen::EHeat>(Heat));
	PotAt = At;
	ShowVessel(At);
	// the things go in: the hand to the vessel and the view to it as it is set on the ring, a stir to start it (the pockets
	// emptied into a pot nobody touched); a vessel still loading gets it when it is shown (TickVessel)
	{
		APlayerController* CookPC = UGameplayStatics::GetPlayerController(this, 0);
		StartStir(CookPC ? Cast<AHeroCharacter>(CookPC->GetPawn()) : nullptr, CookPC);
	}
	SoundIn = 0.f;
	bAwayWarned = false;
	const FString Name = RecipeName(R).ToString();
	Toast(LyudText::Get(R.Sound.empty() ? TEXT("ui.cook.begun_cold") : TEXT("ui.cook.begun"), { FStringFormatArg(Name) }));
	SetPrompt(LyudText::Get(TEXT("ui.cook.cooking"), { FStringFormatArg(Name) }));
	UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN on the fire: %s"), *LyudStr::Str(R.Id));
	return true;
}

void ULyudKitchen::TickPot(float DeltaTime, const AHeroCharacter* Hero)
{
	if (!Pot->Busy())
	{
		return;
	}
	const LyudKitchen::FRecipe& R = LyudKitchen::Recipes()[(size_t)Pot->Recipe];
	// The dish's name is wanted only when the pot speaks (a missed step, the hero walking off), not every frame it cooks:
	// it is made then, not copied into a new string every tick.
	auto DishName = [&R]() { return RecipeName(R).ToString(); };
	const float Dist = FVector::Dist2D(Hero->GetActorLocation(), PotAt);
	// the fire's sound, while it is on the fire (a pool the soundscape does not have plays nothing)
	if (!R.Sound.empty() && Pot->State != LyudKitchen::EPot::Burnt)
	{
		SoundIn -= DeltaTime;
		if (SoundIn <= 0.f)
		{
			SoundIn = SoundEvery;
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				const FName Pool = CookFirePool(R.Sound);
				Sound->PlayEffect(Pool, Vessel.IsValid() ? VesselAt : PotAt, Pool == FName(TEXT("swim_bubbles")) ? 0.45f : 0.6f);
			}
		}
	}
	const LyudKitchen::EPotEvent Event = LyudKitchen::Step(*Pot, FMath::Min(DeltaTime, 0.25f));
	FText Line;
	switch (Event)
	{
	case LyudKitchen::EPotEvent::StepOpened:
		Line = PotLine(R, *Pot);
		break;
	case LyudKitchen::EPotEvent::StepMissed:
		Toast(LyudText::Get(TEXT("ui.cook.missed")));
		if (!(TaughtBits & TaughtSlip))
		{
			// the first slip ever: how long a call waits, said once
			TaughtBits |= TaughtSlip;
			Toast(LyudText::Get(TEXT("ui.cook.hint_slip")));
		}
		SetPrompt(LyudText::Get(TEXT("ui.cook.cooking"), { FStringFormatArg(DishName()) }));
		break;
	case LyudKitchen::EPotEvent::Ready:
		Line = LyudText::Get(TEXT("ui.cook.ready"));
		break;
	case LyudKitchen::EPotEvent::Overdone:
		Line = LyudText::Get(TEXT("ui.cook.over"));
		break;
	case LyudKitchen::EPotEvent::Burnt:
		Line = LyudText::Get(TEXT("ui.cook.burnt"));
		break;
	case LyudKitchen::EPotEvent::StepUrged:
		// the step's second call, two seconds before it slips: louder, and the lid rattles
		Line = PotLine(R, *Pot);
		RattleT = 0.f;
		break;
	case LyudKitchen::EPotEvent::Scorching:
		Line = LyudText::Get(TEXT("ui.cook.scorching"));
		RattleT = 0.f;
		break;
	default:
		break;
	}
	const bool bUrgent = Event == LyudKitchen::EPotEvent::StepUrged || Event == LyudKitchen::EPotEvent::Scorching;
	if (!Line.IsEmpty())
	{
		// the pot calls: on the prompt line, and aloud once when he has walked off
		SetPrompt(Line);
		bAwayWarned = false;
		// the pot boiling over: steam_hiss (its pool has no take of its own; Content/City/sound_alias.json gives it the banya
		// ladle's hiss on the stones, a 2.6 s one-shot imported with Winter on the Mac); the fat spitting in the pan: a
		// cigarette's hiss on the wet ring; a cold dish's bowl only knocks: the spoon against it
		// (a second call, and the smoke, a little louder than the first)
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			const bool bSteam = R.Sound == "steam_hiss";
			const float Up = bUrgent ? 1.3f : 1.f;
			Sound->PlayEffect(R.Sound.empty() ? TEXT("rest_clink") : (bSteam ? TEXT("steam_hiss") : TEXT("cig_putout")), Vessel.IsValid() ? VesselAt : PotAt,
				FMath::Min(1.f, (R.Sound.empty() ? 0.5f : (bSteam ? 0.55f : 0.9f)) * Up));
		}
	}
	// burnt with him gone off: nothing is left to save, and a pot that stays on (Busy) keeps every other stove from him ("first
	// I take off what is on the fire") until he walks all the way back to this one. It is taken off by itself, told so.
	if (Pot->State == LyudKitchen::EPot::Burnt && Dist > AwayCm && !Page)
	{
		// (the vessel goes first: nobody is there to lift it, and the line is told at once)
		const FText Gone = LyudText::Get(TEXT("ui.cook.burnt_away"), { FStringFormatArg(DishName()) });
		HideVessel();
		TakeOffNow(&Gone);
		return;
	}
	if (Dist > AwayCm && !bAwayWarned && (Pot->OpenStep >= 0 || LyudKitchen::CanTakeOff(*Pot)))
	{
		bAwayWarned = true;
		Toast(LyudText::Get(TEXT("ui.cook.away"), { FStringFormatArg(DishName()) }));
	}
	// the prompt line follows the pot's state every tick: a language changed in the settings, or a line cleared while he was
	// out of the hero (Tick without a hero), comes back right instead of staying stale until the pot's next event. Its words
	// are looked up (and the dish's name formatted into them) only when the state, the step, the dish or the language change,
	// not every frame the pot is on
	const int32 Key = ((static_cast<int32>(Pot->State) * 256 + Pot->OpenStep + 1) * 256 + Pot->Recipe) * 4 + (Pot->bUrged ? 1 : 0) + (Pot->bScorching ? 2 : 0);
	// (a language switch rewrites the line only while it is ours or the slot is free: another prompt up meanwhile keeps it)
	const ULyudInventoryUI* PotUI = ULyudInventoryUI::Get(this);
	const UObject* PotLineOwner = PotUI ? PotUI->GetPromptOwner() : nullptr;
	if (Key == WantKey && (WantLang == LyudText::Language() || (PotLineOwner && PotLineOwner != this)))
	{
		if (!Page)
		{
			SetPrompt(WantText);
		}
		return;
	}
	WantKey = Key;
	WantLang = LyudText::Language();
	FText Want;
	switch (Pot->State)
	{
	case LyudKitchen::EPot::Cooking:
		Want = Pot->OpenStep >= 0 && Pot->OpenStep < static_cast<int>(R.Steps.size())
			? PotLine(R, *Pot)
			: LyudText::Get(TEXT("ui.cook.cooking"), { FStringFormatArg(DishName()) });
		break;
	case LyudKitchen::EPot::Ready:
		Want = LyudText::Get(TEXT("ui.cook.ready"));
		break;
	case LyudKitchen::EPot::Over:
		Want = LyudText::Get(Pot->bScorching ? TEXT("ui.cook.scorching") : TEXT("ui.cook.over"));
		break;
	case LyudKitchen::EPot::Burnt:
		Want = LyudText::Get(TEXT("ui.cook.burnt"));
		break;
	default:
		break;
	}
	WantText = Want;
	if (!Page)
	{
		SetPrompt(Want);
	}
}

void ULyudKitchen::StartStir(AHeroCharacter* Hero, APlayerController* PC)
{
	StirT = 0.f;
	if (RattleT >= 0.f)
	{
		// the rattle stops where the stir begins: back on the ring
		RattleT = -1.f;
		if (AStaticMeshActor* Was = Vessel.Get())
		{
			Was->SetActorLocation(VesselAt);
		}
	}
	// the hand only when it is free (not a bottle, a meal, the diary, a ladder or the water) and he stands within arm's
	// length of the vessel; the view eases down to it from close by
	const AStaticMeshActor* A = Vessel.Get();
	const FVector At = A ? VesselAt : PotAt;
	const FVector Eye = Hero ? Hero->EyeLocation() : FVector::ZeroVector;
	const float Dist = Hero ? (float)FVector::Dist2D(Eye, At) : 1.e6f;
	const UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	bStirHand = A && Reach && !Hero->IsHandTaken() && !(Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this)) && Dist < 140.f;
	if (PC && A && Dist < 250.f)
	{
		const FRotator To = (At - Eye).Rotation();
		StirLook.Start(PC, FRotator(FMath::Clamp((float)To.Pitch, -60.f, 5.f), (float)To.Yaw, 0.f), 0.3f);
	}
}

void ULyudKitchen::TickVessel(float DeltaTime, AHeroCharacter* Hero, APlayerController* PC)
{
	StirLook.Tick(DeltaTime);
	// the taste, a moment after the dish came off
	if (TasteIn >= 0.f)
	{
		TasteIn -= DeltaTime;
		if (TasteIn < 0.f)
		{
			Toast(TasteText);
			TasteText = FText::GetEmpty();
		}
	}
	AStaticMeshActor* A = Vessel.Get();
	if (LiftT >= 0.f)
	{
		// off the fire: up from the ring and toward him, the hand on it, then the plate's knock and the result
		LiftT += DeltaTime;
		const float K = (float)LyudMath::Ease(FMath::Clamp(LiftT / LiftSeconds, 0.f, 1.f));
		const FVector P = FMath::Lerp(LiftFrom, LiftTo, K);
		if (A)
		{
			A->SetActorLocation(P);
		}
		if (UHeroReachComponent* Reach = bStirHand && Hero ? UHeroReachComponent::Get(Hero) : nullptr)
		{
			if (Hero->IsHandTaken() || !PC)
			{
				Reach->ClearOverrideHold(this);
				bStirHand = false;
			}
			else
			{
				Reach->SetOverrideHold(CookHandAt(*Hero, *PC, P + FVector(0.f, 0.f, 9.f), 1.f), this, EHeroHoldPriority::Offer);
			}
		}
		if (!A || LiftT >= LiftSeconds)
		{
			EndLift();
		}
		return;
	}
	if (LowerT >= 0.f)
	{
		// served out: back down onto the ring from where the lift left it, the hand still on it, then let go
		LowerT += DeltaTime;
		const float K = (float)LyudMath::Ease(FMath::Clamp(LowerT / LowerSeconds, 0.f, 1.f));
		const FVector P = FMath::Lerp(LiftTo, VesselAt, K);
		if (A)
		{
			A->SetActorLocation(P);
		}
		if (UHeroReachComponent* Reach = bStirHand && Hero ? UHeroReachComponent::Get(Hero) : nullptr)
		{
			if (!Hero->IsHandTaken() && PC && A && LowerT < LowerSeconds)
			{
				Reach->SetOverrideHold(CookHandAt(*Hero, *PC, P + FVector(0.f, 0.f, 9.f), 1.f), this, EHeroHoldPriority::Offer);
			}
			else
			{
				Reach->ClearOverrideHold(this);
				bStirHand = false;
			}
		}
		if (!A || LowerT >= LowerSeconds)
		{
			LowerT = -1.f;
			if (A)
			{
				A->SetActorLocationAndRotation(VesselAt, FRotator(0.f, VesselYaw, 0.f));
				bVesselCold = true;
				// set back on the ring
				if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
				{
					Scape->PlayEffect(TEXT("rest_plate"), VesselAt, 0.35f);
				}
			}
		}
		return;
	}
	if (bVesselCold)
	{
		// the empty pan or pot stays on the ring where he put it, and is gone once he has walked off (not under his eyes)
		if (!A || !Hero || FVector::Dist2D(Hero->GetActorLocation(), VesselAt) > ColdGoneCm)
		{
			HideVessel();
		}
		return;
	}
	if (!A && bVesselWaiting)
	{
		// the mesh was still loading when the dish began: put it on once it is in (one FindObject a frame meanwhile)
		if (Pot && Pot->Busy())
		{
			const FVector WaitAt = VesselWaitAt;
			ShowVessel(WaitAt);
			A = Vessel.Get();
			if (A && Pot->T < 3.f)
			{
				// just begun: the things go in now that there is something to put them in (Start's stir had no vessel)
				StartStir(Hero, PC);
			}
		}
		else
		{
			bVesselWaiting = false;
		}
	}
	if (!A)
	{
		if (bStirHand)
		{
			if (UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr)
			{
				Reach->ClearOverrideHold(this);
			}
			bStirHand = false;
		}
		return;
	}
	// set down: from a few centimetres over the ring onto it
	if (VesselT >= 0.f)
	{
		VesselT += DeltaTime;
		const float K = (float)LyudMath::Ease(FMath::Clamp(VesselT / VesselSettle, 0.f, 1.f));
		A->SetActorLocation(VesselAt + FVector(0.f, 0.f, VesselDrop * (1.f - K)));
		if (VesselT >= VesselSettle)
		{
			VesselT = -1.f;
		}
	}
	// a second call or the smoke: the lid (the pan) rattles on the ring, dying away; a stir takes over from it
	if (RattleT >= 0.f && VesselT < 0.f && StirT < 0.f)
	{
		RattleT += DeltaTime;
		const float Fade = FMath::Clamp(1.f - RattleT / RattleSeconds, 0.f, 1.f);
		A->SetActorLocationAndRotation(VesselAt + FVector(0.f, 0.f, RattleHop * FMath::Abs(FMath::Sin(RattleT * 31.f)) * Fade),
			FRotator(0.f, VesselYaw + RattleDeg * FMath::Sin(RattleT * 23.f) * Fade, 0.f));
		if (RattleT >= RattleSeconds)
		{
			RattleT = -1.f;
			A->SetActorLocationAndRotation(VesselAt, FRotator(0.f, VesselYaw, 0.f));
		}
	}
	if (StirT < 0.f)
	{
		return;
	}
	StirT += DeltaTime;
	const float Left = FMath::Clamp(1.f - StirT / StirSeconds, 0.f, 1.f);
	// the vessel jostled by the spoon or the spatula, dying away
	A->SetActorRotation(FRotator(0.f, VesselYaw + 5.f * FMath::Sin(StirT * 17.f) * Left, 0.f));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (StirT >= StirSeconds || !Reach || !PC)
	{
		StirT = -1.f;
		A->SetActorRotation(FRotator(0.f, VesselYaw, 0.f));
		if (Reach && bStirHand)
		{
			Reach->ClearOverrideHold(this);
		}
		bStirHand = false;
		return;
	}
	if (!bStirHand)
	{
		return;
	}
	if (Hero->IsHandTaken())
	{
		Reach->ClearOverrideHold(this);
		bStirHand = false;
		return;
	}
	// the fist over the vessel's middle, toward him, going round in a small circle (the spoon in the pot, the spatula in
	// the pan), as far as the arm reaches
	const FVector Toward = (Hero->GetActorLocation() - VesselAt).GetSafeNormal2D();
	const float Round = StirT * 2.f * PI * 1.6f;
	const FVector Target = VesselAt + FVector(0.f, 0.f, 11.f) + Toward * 6.f + FVector(FMath::Cos(Round), FMath::Sin(Round), 0.f) * 3.5f;
	Reach->SetOverrideHold(CookHandAt(*Hero, *PC, Target, 0.8f), this, EHeroHoldPriority::Offer);
}

bool ULyudKitchen::StartLift(AHeroCharacter* Hero, APlayerController* PC)
{
	const AStaticMeshActor* A = Vessel.Get();
	if (!A || !Hero)
	{
		return false;
	}
	// whatever the ring was doing (settling, a stir, a rattle) stops: the vessel comes up from where it stands
	VesselT = -1.f;
	StirT = -1.f;
	RattleT = -1.f;
	LiftT = 0.f;
	LiftFrom = VesselAt;
	LiftTo = VesselAt + FVector(0.f, 0.f, LiftUp) + (Hero->GetActorLocation() - VesselAt).GetSafeNormal2D() * LiftToward;
	const FVector Eye = Hero->EyeLocation();
	const UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	bStirHand = Reach && !Hero->IsHandTaken() && !(Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this)) && FVector::Dist2D(Eye, VesselAt) < 140.f;
	if (PC && FVector::Dist2D(Eye, VesselAt) < 250.f)
	{
		const FRotator To = (LiftTo - Eye).Rotation();
		StirLook.Start(PC, FRotator(FMath::Clamp((float)To.Pitch, -60.f, 5.f), (float)To.Yaw, 0.f), 0.35f);
	}
	return true;
}

void ULyudKitchen::EndLift()
{
	if (LiftT < 0.f)
	{
		return;
	}
	LiftT = -1.f;
	const FVector At = Vessel.IsValid() ? Vessel->GetActorLocation() : PotAt;
	if (Vessel.IsValid())
	{
		// up and served out: it goes back down onto the ring (TickVessel), the hand on it till it is there; it vanished in the
		// air in front of him here
		LowerT = 0.f;
	}
	else if (bStirHand)
	{
		if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))))
		{
			Reach->ClearOverrideHold(this);
		}
		bStirHand = false;
	}
	// served onto the plate (or the burnt one hissing), and the result told: the dish's beat
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(bLiftOk ? TEXT("rest_plate") : TEXT("cig_putout"), At, bLiftOk ? 0.6f : 0.9f);
	}
	if (!LiftResult.IsEmpty())
	{
		Toast(LiftResult);
	}
	LiftResult = FText::GetEmpty();
	TasteIn = TasteText.IsEmpty() ? -1.f : TasteAfter;
}

void ULyudKitchen::ShowVessel(const FVector& At)
{
	HideVessel();
	UWorld* World = GetWorld();
	if (!World || !Pot || Pot->Recipe < 0)
	{
		return;
	}
	const TCHAR* Path = CookVesselPath(LyudKitchen::Recipes()[(size_t)Pot->Recipe].Sound);
	const FString ObjectPath = CookVesselObject(Path);
	// prefetched when the page opened (OpenPage); still on its way (a dish begun the moment the page came up, or from
	// the dev panel), it is shown by TickVessel once it is in, not loaded here on the spot
	UStaticMesh* Mesh = FindObject<UStaticMesh>(nullptr, *ObjectPath);
	if (!Mesh)
	{
		if (!ULyudPrefetch::Ready(this, ObjectPath))
		{
			bVesselWaiting = true;
			VesselWaitAt = At;
			return;
		}
		// Ready with nothing in memory: the package doesn't exist, or lyud.Prefetch 0 (the old load on the spot, A/B)
		if (!FPackageName::DoesPackageExist(Path))
		{
			return;
		}
		Mesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath);
		if (!Mesh)
		{
			return;
		}
	}
	// the stove's top under its point: a flat face from a little over the point down to a little under it (not the floor
	// under a stove whose point is its middle, not a hood over it); none found, nothing is shown
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(KitchenTop), false);
	if (Pawn)
	{
		Q.AddIgnoredActor(Pawn);
	}
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, 70.f), At - FVector(0.f, 0.f, 30.f), ECC_Visibility, Q)
		|| Hit.ImpactNormal.Z < 0.8f)
	{
		return;
	}
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// the handle toward the cook, a little to his right
	VesselYaw = Pawn ? (float)(Pawn->GetActorLocation() - Hit.ImpactPoint).GetSafeNormal2D().Rotation().Yaw + 25.f : 0.f;
	VesselAt = Hit.ImpactPoint + FVector(0.f, 0.f, 0.3f);
	AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
		FTransform(FRotator(0.f, VesselYaw, 0.f), VesselAt + FVector(0.f, 0.f, VesselDrop)), SP);
	if (!A)
	{
		return;
	}
	A->SetMobility(EComponentMobility::Movable);
	UStaticMeshComponent* C = A->GetStaticMeshComponent();
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->bAffectDynamicIndirectLighting = false;
	C->bAffectDistanceFieldLighting = false;
	// (it settles and jostles while it stands there: out of the ray-traced scene as well)
	C->SetVisibleInRayTracing(false);
	C->SetCanEverAffectNavigation(false);
	Vessel = A;
	VesselT = 0.f;
	// set down on the ring
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(TEXT("rest_plate"), VesselAt, 0.45f);
	}
}

void ULyudKitchen::HideVessel()
{
	if (AStaticMeshActor* A = Vessel.Get())
	{
		A->Destroy();
	}
	Vessel.Reset();
	VesselT = -1.f;
	StirT = -1.f;
	RattleT = -1.f;
	LiftT = -1.f;
	LowerT = -1.f;
	bVesselCold = false;
	bVesselWaiting = false;
	if (bStirHand)
	{
		// (taken away mid-stir or mid-lift: a load, a new game, the next dish's vessel)
		if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))))
		{
			Reach->ClearOverrideHold(this);
		}
		bStirHand = false;
	}
}

void ULyudKitchen::TakeOffNow(const FText* ResultInstead)
{
	const int32 Recipe = Pot->Recipe;
	const LyudKitchen::FRecipe& R = LyudKitchen::Recipes()[(size_t)Recipe];
	const FString Name = RecipeName(R).ToString();
	const LyudKitchen::FResult Out = LyudKitchen::TakeOff(*Pot);
	PotBackItems.Reset();
	PotBackSpecies.Reset();
	PotBackGrams.Reset();
	SetPrompt(FText::GetEmpty());
	// off the fire: the vessel lifted toward him first (StartLift), then the plate's knock (or a burnt one's hiss) and the
	// result line; the dish is in the pocket at once (a save during the lift keeps it)
	APlayerController* LiftPC = UGameplayStatics::GetPlayerController(this, 0);
	bLiftOk = Out.bOk;
	LiftResult = ResultInstead ? *ResultInstead : (Out.bOk
		? LyudText::Get(FString::Printf(TEXT("ui.cook.result.%d"), FMath::Clamp(Out.Quality, 1, 3)), { FStringFormatArg(Name), FStringFormatArg(Out.Count) })
		: LyudText::Get(TEXT("ui.cook.result.0")));
	// and, a moment later, the taste (by how it came out; the lines turn with the dishes cooked)
	static const int32 Tastes[4] = { 0, 2, 2, 3 };
	const int32 Q = Out.bOk ? FMath::Clamp(Out.Quality, 1, 3) : 0;
	TasteText = Q > 0 ? LyudText::Get(FString::Printf(TEXT("ui.cook.taste.%d.%d"), Q, Dishes % Tastes[Q] + 1)) : FText::GetEmpty();
	TasteIn = -1.f;
	if (!StartLift(Cast<AHeroCharacter>(LiftPC ? LiftPC->GetPawn() : nullptr), LiftPC))
	{
		LiftT = 0.f;     // no vessel on the ring: told at once
		EndLift();
	}
	ULyudCityThings* Things = ULyudCityThings::Get(this);
	ULyudQuests* Quests = ULyudQuests::Get(this);
	UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN off the fire: %s quality %d x%d"), *LyudStr::Str(R.Id), Out.Quality, Out.Count);
	if (!Out.bOk)
	{
		if (Burnt++ == 0 && Quests)
		{
			Quests->AddNote(TEXT("cook.diary.burnt"));
		}
		if (Things)
		{
			Things->GiveStamp(TEXT("cook/burnt"));
		}
		return;
	}
	if (ULyudInventory* Inv = ULyudInventory::Get(this))
	{
		Inv->Add(FName(*LyudStr::Str(Out.Dish)), Out.Count);
	}
	const int32 AllBits = (1 << static_cast<int32>(LyudKitchen::Recipes().size())) - 1;
	const bool bWasAll = (CookedBits & AllBits) == AllBits;
	if (Dishes++ == 0 && Quests)
	{
		Quests->AddNote(TEXT("cook.diary.first"), { Name });
	}
	CookedBits |= 1 << Recipe;
	if (!bWasAll && (CookedBits & AllBits) == AllBits && Quests)
	{
		Quests->AddNote(TEXT("cook.diary.all"));
	}
	if (Things)
	{
		Things->GiveStamp(TEXT("cook/") + LyudStr::Str(R.Id));
		if (Out.Quality >= 3)
		{
			Things->GiveStamp(TEXT("cook/fine"));
		}
	}
	if (R.Id == "jam")
	{
		if (ULyudGarden* Garden = ULyudGarden::Get(this))
		{
			Garden->OwnJam(LyudKitchen::JamQuality(PotBerries, Out.Quality));
		}
		// (said after the taste would be: the jar's own line instead)
		TasteText = LyudText::Get(TEXT("ui.cook.jam_jar"));
		TasteIn = LiftT >= 0.f ? -1.f : TasteAfter;
	}
	// a dish after the first is "more" too, told first: the quest's stage "three" counts those, its stage "first" the plain
	// "dish" (one event for both stages would let the first dish skip a stage)
	if (Dishes >= 2)
	{
		ULyudQuests::Notify(this, TEXT("cook"), TEXT("more"));
	}
	ULyudQuests::Notify(this, TEXT("cook"), TEXT("dish"));
	ULyudQuests::Notify(this, TEXT("cook"), LyudStr::Str(R.Id));
	// the diary's line of a day he cooked, by the dish's own name (tools/daylog/content.py, topic "cook")
	ULyudQuests::Notify(this, TEXT("cooked"), LyudStr::Str(Out.Dish));
	// a recipe the town taught him (quest "kitchen_recipes": cook what people showed him)
	if (!R.Learn.empty())
	{
		ULyudQuests::Notify(this, TEXT("cook"), TEXT("learnt"));
	}
}

// --- the restaurant buys fresh vegetables ------------------------------------------------------------------------------

int32 ULyudKitchen::VegOffer(int32* OutRoubles) const
{
	const int32 Left = LyudKitchen::VegPerDay - (VegDay == Today() ? VegTaken : 0);
	int Roubles = 0;
	int32 Things = 0;
	for (const LyudKitchen::FVegPick& P : LyudKitchen::VegOffer([this](const std::string& Item) { return Held(LyudStr::Str(Item)); }, Left, Roubles))
	{
		Things += P.Count;
	}
	if (OutRoubles)
	{
		*OutRoubles = Roubles;
	}
	return Things;
}

int32 ULyudKitchen::SellVeg()
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Inv)
	{
		return 0;
	}
	const int32 Day = Today();
	if (VegDay != Day)
	{
		VegDay = Day;
		VegTaken = 0;
	}
	int Roubles = 0;
	int32 Got = 0;
	for (const LyudKitchen::FVegPick& P : LyudKitchen::VegOffer([this](const std::string& Item) { return Held(LyudStr::Str(Item)); }, LyudKitchen::VegPerDay - VegTaken, Roubles))
	{
		if (Inv->Remove(FName(*LyudStr::Str(P.Item)), P.Count))
		{
			Got += P.Roubles;
			VegTaken += P.Count;
		}
	}
	if (Got > 0)
	{
		Inv->Earn(Got);
		if (VegRoubles == 0)
		{
			if (ULyudQuests* Quests = ULyudQuests::Get(this))
			{
				Quests->AddNote(TEXT("cook.diary.veg"));
			}
		}
		VegRoubles += Got;
		if (ULyudCityThings* Things = ULyudCityThings::Get(this))
		{
			Things->GiveStamp(TEXT("cook/veg"));
		}
		UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN vegetables sold for %d roubles (%d taken today)"), Got, VegTaken);
	}
	return Got;
}

// --- console and developer mode ----------------------------------------------------------------------------------------

FString ULyudKitchen::Report() const
{
	FString Out = FString::Printf(TEXT("KITCHEN stoves %d, near %d, dishes %d (bits %d), burnt %d, vegetables today %d (all %d roubles)"),
		Spots.Num(), NearSpot, Dishes, CookedBits, Burnt, VegDay == Today() ? VegTaken : 0, VegRoubles);
	if (Pot && Pot->Busy())
	{
		Out += FString::Printf(TEXT("; on the fire %s %.1f s state %d hit %d missed %d"), *LyudStr::Str(LyudKitchen::Recipes()[(size_t)Pot->Recipe].Id), Pot->T,
			static_cast<int32>(Pot->State), Pot->Hit, Pot->Missed);
	}
	return Out;
}

void ULyudKitchen::DevOpen()
{
	OpenPage(-1, 1);
}

bool ULyudKitchen::DevCook(const FString& Recipe)
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	return Pawn && Start(LyudKitchen::FindRecipe(LyudStr::Std(Recipe)), 1, -1, Pawn->GetActorLocation());
}

void ULyudKitchen::DevFinish()
{
	if (!Pot)
	{
		return;
	}
	if (!Pot->Busy())
	{
		const std::vector<LyudKitchen::FRecipe>& All = LyudKitchen::Recipes();
		for (size_t R = 0; R < All.size() && !Pot->Busy(); ++R)
		{
			if (LyudKitchen::Missing(All[R], [this](const std::string& Item) { return Held(LyudStr::Str(Item)); }).empty())
			{
				DevCook(LyudStr::Str(All[R].Id));
			}
		}
	}
	if (Pot->Busy())
	{
		const LyudKitchen::FRecipe& R = LyudKitchen::Recipes()[(size_t)Pot->Recipe];
		Pot->NextStep = static_cast<int>(R.Steps.size());
		Pot->OpenStep = -1;
		Pot->Missed = 0;
		Pot->T = R.Seconds;
		Pot->State = LyudKitchen::EPot::Ready;
		TakeOffNow();
	}
}

void ULyudKitchen::DevKit()
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Inv)
	{
		return;
	}
	Inv->Add(TEXT("potatoes"), 5);
	Inv->Add(TEXT("dill"), 3);
	Inv->Add(TEXT("tomatoes"), 2);
	Inv->Add(TEXT("radish"), 2);
	Inv->Add(TEXT("strawberries"), 6);
	// two perch for the ukha and the frying pan (their weight goes into the bag as a catch's would)
	Inv->Add(TEXT("fish_perch"), 2);
	if (ULyudFishingState* Fish = ULyudFishingState::Get(this))
	{
		Fish->Pocket(TEXT("Perch"), 300.f);
		Fish->Pocket(TEXT("Perch"), 300.f);
	}
	// the town's recipes (docs/kitchen.md "Recipes the town teaches"): their stamps, and enough for each once
	Inv->Add(TEXT("potatoes"), 7);
	Inv->Add(TEXT("dill"), 2);
	Inv->Add(TEXT("radish"), 2);
	Inv->Add(TEXT("kefir"), 1);
	Inv->Add(TEXT("carrot"), 2);
	Inv->Add(TEXT("apple"), 1);
	Inv->Add(TEXT("fish_smelt"), 3);
	Inv->Add(TEXT("fish_herring"), 2);
	if (ULyudFishingState* Fish = ULyudFishingState::Get(this))
	{
		for (int32 K = 0; K < 3; ++K)
		{
			Fish->Pocket(TEXT("Smelt"), 40.f);
		}
		Fish->Pocket(TEXT("Herring"), 120.f);
		Fish->Pocket(TEXT("Herring"), 120.f);
	}
	if (ULyudCityThings* Things = ULyudCityThings::Get(this))
	{
		for (const LyudKitchen::FRecipe& R : LyudKitchen::Recipes())
		{
			if (!R.Learn.empty())
			{
				Things->GiveStamp(LyudStr::Str(R.Learn));
			}
		}
	}
}

namespace LyudKitchenConsole
{
	ULyudKitchen* Of(UWorld* World) { return World ? World->GetSubsystem<ULyudKitchen>() : nullptr; }

	FAutoConsoleCommandWithWorldAndArgs GInfo(TEXT("lyud.Kitchen.Info"), TEXT("The kitchen: stoves found, what is on the fire, dishes cooked."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudKitchen* K = Of(World)) { UE_LOG(LogLyudKitchen, Display, TEXT("%s"), *K->Report()); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GOpen(TEXT("lyud.Kitchen.Open"), TEXT("The recipes' page wherever the hero stands (as at a stove)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudKitchen* K = Of(World)) { K->DevOpen(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GCook(TEXT("lyud.Kitchen.Cook"), TEXT("lyud.Kitchen.Cook <ukha|fried_potatoes|fried_fish|salad|jam>: puts it on the fire wherever the hero stands."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULyudKitchen* K = Of(World))
			{
				const bool bOk = Args.Num() > 0 && K->DevCook(Args[0]);
				UE_LOG(LogLyudKitchen, Display, TEXT("KITCHEN cook %s: %s"), Args.Num() > 0 ? *Args[0] : TEXT("?"), bOk ? TEXT("on the fire") : TEXT("no"));
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs GFinish(TEXT("lyud.Kitchen.Finish"), TEXT("What is on the fire is done now without a slip and comes off (nothing on: cooks the first dish the pockets allow)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudKitchen* K = Of(World)) { K->DevFinish(); }
		}));
	FAutoConsoleCommandWithWorldAndArgs GKit(TEXT("lyud.Kitchen.Kit"), TEXT("Ingredients for all five dishes into the pockets."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudKitchen* K = Of(World)) { K->DevKit(); }
		}));
}

#if LYUD_KITCHEN_DEV
namespace LyudKitchenDev
{
	using namespace LyudDev;
	FAutoAction GKitAction(TEXT("kitchen.kit"), TEXT("kitchen"), TEXT("dev.action.kitchen.kit"),
		[](UWorld* W) { if (ULyudKitchen* K = LyudKitchenConsole::Of(W)) { K->DevKit(); } });
	FAutoAction GCookAction(TEXT("kitchen.cook"), TEXT("kitchen"), TEXT("dev.action.kitchen.cook"),
		[](UWorld* W) { if (ULyudKitchen* K = LyudKitchenConsole::Of(W)) { K->DevFinish(); } });
}
#endif

#include "South/LyudSouthUses.h"
#include "LyudPlayer.h"

#include "Audio/LyudSoundscape.h"
#include "City/SLyudCityPage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Dev/LyudDev.h"
#include "Doors/LyudDoor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Food/LyudHandUse.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"
#include "BottleItem.h"
#include "LyudAnimMath.h"
#include "LyudMath.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NpcDialogue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "South/LyudSouthSpot.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudLeaveKey.h"

namespace
{
	/** The map's frame in Unreal (docs/world_map.md): X * 100, 790 + Y * 100, Z * 100 cm. */
	constexpr double SouthFaceY = 790.0;
	FVector SouthMapToWorld(double X, double Y, double Z) { return FVector(X * 100.0, SouthFaceY + Y * 100.0, Z * 100.0); }

	/** A page shuts when the reader has stepped this far beyond the spot's reach, cm. */
	constexpr float PageLetGo = 80.f;
	/** How long a drink takes (down to the water, up to the mouth, a mouthful, the hands down), s. */
	constexpr double DrinkSeconds = 2.2;

	const FName EmptyBottle(TEXT("empty_bottle"));
	const FName WaterItem(TEXT("water"));

	/** Of the spots in reach the nearest has the prompt (as ALyudSouthSpot does for the seats). */
	uint64 GUseFrame = 0;
	float GUseBestDist = 0.f;
	TWeakObjectPtr<const ALyudSouthUse> GUseBest;
	TWeakObjectPtr<const ALyudSouthUse> GUseWinner;

	bool SouthUsesClaimNearest(const ALyudSouthUse* Spot, float Dist)
	{
		if (GUseFrame != GFrameCounter)
		{
			GUseWinner = GUseFrame + 1 == GFrameCounter ? GUseBest : nullptr;
			GUseBest = nullptr;
			GUseFrame = GFrameCounter;
		}
		if (!GUseBest.IsValid() || Dist < GUseBestDist)
		{
			GUseBest = Spot;
			GUseBestDist = Dist;
		}
		return GUseWinner.Get() == Spot;
	}

	FAutoConsoleCommandWithWorldAndArgs GSouthUseCmd(TEXT("lyud.South.Use"),
		TEXT("lyud.South.Use [id]: goes to the Aton coast's spot (spring_1, fountain_1, read_trail, read_reeds, read_stele, read_view; "
			 "the nearest without an id) and uses it once; logs a SOUTH line"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = nullptr;
			AHeroCharacter* H = LyudPlayer::FirstHero(World, &PC);
			const ULyudSouthUses* Uses = ULyudSouthUses::Get(World);
			if (!H || !Uses)
			{
				return;
			}
			ALyudSouthUse* Best = nullptr;
			double BestD = 0.0;
			for (const TWeakObjectPtr<ALyudSouthUse>& W : Uses->GetUses())
			{
				ALyudSouthUse* U = W.Get();
				if (!U || (Args.Num() > 0 && U->SpotId != Args[0]))
				{
					continue;
				}
				const double D = FVector::DistSquared(U->GetActorLocation(), H->GetActorLocation());
				if (!Best || D < BestD)
				{
					Best = U;
					BestD = D;
				}
			}
			if (!Best)
			{
				UE_LOG(LogTemp, Display, TEXT("SOUTH use cmd: no such spot (%d spawned)"), Uses->GetUses().Num());
				return;
			}
			const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			H->TeleportTo(Best->GetActorLocation() - Best->GetActorForwardVector() * 40.0 + FVector(0.0, 0.0, Half + 5.0), Best->GetActorRotation());
			Best->Use(H);
			UE_LOG(LogTemp, Display, TEXT("SOUTH use cmd: %s"), *Best->SpotId);
		}));

	FAutoConsoleCommandWithWorld GSouthUsesCmd(TEXT("lyud.South.Uses"), TEXT("Lists the Aton coast's spawned things to do and boat seats"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const ULyudSouthUses* Uses = ULyudSouthUses::Get(World);
			if (!Uses)
			{
				return;
			}
			for (const TWeakObjectPtr<ALyudSouthUse>& W : Uses->GetUses())
			{
				if (const ALyudSouthUse* U = W.Get())
				{
					UE_LOG(LogTemp, Display, TEXT("SOUTH use %s (%s) at %s awake=%d near=%d"), *U->SpotId, *U->Kind.ToString(),
						*U->GetActorLocation().ToCompactString(), U->IsAwake() ? 1 : 0, U->IsNear() ? 1 : 0);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("SOUTH uses: %d spots, %d boat seats"), Uses->GetUses().Num(), Uses->NumSeats());
		}));

	/** Developer mode (F7, Actions, group south): an empty bottle in the pocket, to fill at the spring. */
	LyudDev::FAutoAction GSouthBottle(TEXT("south.empty_bottle"), TEXT("south"), TEXT("dev.action.south.empty_bottle"),
		[](UWorld* World)
		{
			if (ULyudInventory* Inv = ULyudInventory::Get(World))
			{
				Inv->Add(EmptyBottle);
			}
		});
}

// ---------------------------------------------------------------------------------------------------------------------
// a spot

ALyudSouthUse::ALyudSouthUse()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("South"));
}

void ALyudSouthUse::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetPrompt(nullptr);
	ClosePage();
	if (AHeroCharacter* D = StandAt > 0.0 ? Drinker.Get() : nullptr)
	{
		D->SetReachCrouch(0.f);
		EndDrinkHands(D);
	}
	Super::EndPlay(EndPlayReason);
}

void ALyudSouthUse::SetAwake(bool bInAwake, bool bInNear)
{
	Super::SetAwake(bInAwake, bInNear);
	// near: every frame (E is polled); else no tick at all
	SetActorTickEnabled(bNear || StandAt > 0.0);
	if (!bNear)
	{
		SetPrompt(nullptr);
		ClosePage();
	}
}

void ALyudSouthUse::SetPrompt(const TCHAR* Key)
{
	// (written again when the language was switched while it is up: it stayed in the old one)
	// (and once the one slot came free after a door or another prompt took it: the line was gone for good while E still
	// worked; not taken back while the other line is up, or the two would trade the slot every frame. A language switch
	// rewrites it only while it is still ours)
	const ULyudInventoryUI* OwnerUI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = OwnerUI ? OwnerUI->GetPromptOwner() : nullptr;
	if (Key == Prompted && (!Key || (LineOwner && (LineOwner != this || PromptedLanguage == LyudText::Language()))))
	{
		return;
	}
	Prompted = Key;
	PromptedLanguage = LyudText::Language();
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, Key ? LyudText::Get(Key) : FText::GetEmpty());
	}
}

void ALyudSouthUse::Use(AHeroCharacter* H)
{
	if (!H)
	{
		return;
	}
	if (Kind == TEXT("drink"))
	{
		Drink(H);
	}
	else if (Pages.Num() > 0)
	{
		if (PageIndex + 1 < Pages.Num())
		{
			ShowPage(PageIndex + 1);
		}
		else
		{
			ClosePage();
		}
	}
}

void ALyudSouthUse::Drink(AHeroCharacter* H)
{
	if (StandAt > 0.0 || H->IsSeated() || H->IsOnBike() || H->IsLeadingBike())
	{
		return;
	}
	ULyudInventory* Inv = ULyudInventory::Get(this);
	ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
	if (ULyudHandUse* Hand = ULyudHandUse::Get(this))
	{
		Hand->PutAway();
	}
	bool bFilled = false;
	if (bFill && Inv && Inv->Count(EmptyBottle) > 0)
	{
		bFilled = true;
		Inv->Remove(EmptyBottle);
		Inv->Add(WaterItem);
		if (Screen)
		{
			Screen->Toast(LyudText::Get(TEXT("southuse.fill.done")));
		}
		UE_LOG(LogTemp, Display, TEXT("SOUTH %s: filled a bottle"), *SpotId);
	}
	else
	{
		// a line of what it tastes like, round and round so two drinks running never say the same
		const bool bSpring = Water == TEXT("spring");
		const int32 Lines = bSpring ? 3 : 2;
		Sip = (Sip % Lines) + 1;
		if (Screen)
		{
			Screen->Toast(LyudText::Get(FString::Printf(TEXT("southuse.drink.%s.%d"), bSpring ? TEXT("spring") : TEXT("fountain"), Sip)));
		}
		UE_LOG(LogTemp, Display, TEXT("SOUTH %s: drank"), *SpotId);
	}
	ULyudQuests::Notify(this, TEXT("use"), Water);
	// heard: the bottle filling under the spout, or the water scooped up in the hands
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(bFilled ? TEXT("rest_pour") : TEXT("swim_stroke"), GetActorLocation() + FVector(0.f, 0.f, 40.f), bFilled ? 0.6f : 0.35f);
	}
	// bent over the water for a moment (the reach's crouch, as for a snowball or a low shelf), then up again; the hands go
	// down into it and come up cupped to the mouth (PoseDrinkHands), or hold the bottle under the spout
	H->SetReachCrouch(0.85f);
	Drinker = H;
	bFilling = bFilled;
	bSwallowed = bFilled;
	bDrinkHands = !H->IsHandTaken();
	// the bottle itself in the fist under the spout (the fingers closed round nothing there)
	if (AActor* Was = FillBottle.Get())
	{
		Was->Destroy();
	}
	FillBottle.Reset();
	if (bFilled && bDrinkHands)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			if (AActor* Bottle = UI->SpawnHeld(EmptyBottle, H->GetActorLocation()))
			{
				Bottle->SetActorEnableCollision(false);
				Bottle->SetActorHiddenInGame(true);
				FillBottle = Bottle;
			}
		}
	}
	StandAt = GetWorld()->GetTimeSeconds() + DrinkSeconds;
	SetActorTickEnabled(true);
}

void ALyudSouthUse::PoseDrinkHands(AHeroCharacter& Hero, float T)
{
	UHeroReachComponent* Arm = bDrinkHands ? UHeroReachComponent::Get(&Hero) : nullptr;
	if (!Arm || Hero.IsHandTaken())
	{
		EndDrinkHands(&Hero);
		return;
	}
	// the eyes' frame turning with the look's yaw only (the poses are forward, right, up from the eyes, cm)
	FHeroHoldPose R;
	R.PitchFollow = 0.f;
	R.BlendTime = 0.25f;
	if (bFilling)
	{
		// the fist round the bottle, held under the spout while it fills: the palm toward his middle, the fingers forward
		// round the glass, the bottle upright in it
		R.Pos = FVector(42.f, 6.f, -48.f);
		R.FingerDir = FVector(1.f, 0.f, 0.f);
		R.PalmNormal = FVector(0.f, -1.f, 0.f);
		R.Curl = 0.75f;
		// the bottle's body (ABottleItem: r 3.2) on the palm's skin, 1.7 cm out of the bone line the frame is on (at 3.6 it
		// was 1.3 cm inside the palm)
		R.Shape.AddCapsule(FVector(0.f, 0.f, 1.7f + ABottleItem::BodyRadius), FVector(0.f, 1.f, 0.f), 6.f, ABottleItem::BodyRadius);
		Arm->SetOverrideHold(R, this, EHeroHoldPriority::Offer);
		// the bottle where the fist really is (its bones, as everything carried rides on them), upright along the palm's Y,
		// its body's middle (3.6 cm under its own) in the fist; filling as the water runs in
		if (AActor* Bottle = FillBottle.Get())
		{
			FTransform Palm;
			const bool bShow = Arm->HoldWeight() > 0.5f && LyudAnimMath::RightPalmFromBones(Hero.GetMesh(), Arm->HoldNormal(), Arm->HoldFinger(), Palm);
			if (bShow)
			{
				const FTransform InPalm(FRotationMatrix::MakeFromZX(FVector(0.f, 1.f, 0.f), FVector(0.f, 0.f, 1.f)).ToQuat(),
					FVector(0.f, 3.6f, 1.7f + ABottleItem::BodyRadius));
				Bottle->SetActorTransform(InPalm * Palm);
				if (ABottleItem* Glass = Cast<ABottleItem>(Bottle))
				{
					Glass->SetLevel(FMath::Clamp((T - 0.15f) / 0.6f, 0.f, 1.f));
				}
			}
			if (Bottle->IsHidden() == bShow)
			{
				Bottle->SetActorHiddenInGame(!bShow);
			}
		}
		return;
	}
	// both hands cupped side by side: down into the water (0 .. 0.35), up to the mouth (.. 0.55), the mouthful there
	// (.. 0.9), then let go (the hold blends out)
	const FVector DownPos(40.f, 4.f, -58.f), MouthPos(15.f, 2.5f, -11.f);
	const FVector DownFinger(0.9f, 0.f, -0.45f), MouthFinger(0.85f, 0.f, 0.5f);
	const FVector DownNormal(0.25f, 0.f, 0.95f), MouthNormal(-0.5f, 0.f, 0.85f);
	const float Up = LyudMath::Ease(FMath::Clamp((T - 0.35f) / 0.2f, 0.f, 1.f));
	const float In = LyudMath::Ease(FMath::Clamp(T / 0.2f, 0.f, 1.f));
	if (T > 0.4f)
	{
		// straightening a little to bring the water up (still bent over the trough)
		Hero.SetReachCrouch(0.3f);
	}
	if (T > 0.6f && !bSwallowed)
	{
		bSwallowed = true;
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			Scape->PlayEffect(TEXT("food_swallow"), Hero.EyeLocation(), 0.5f);
		}
	}
	if (T > 0.9f)
	{
		EndDrinkHands(&Hero);
		return;
	}
	R.Pos = FMath::Lerp(DownPos + FVector(8.f, 0.f, 20.f) * (1.f - In), MouthPos, Up);
	R.FingerDir = FMath::Lerp(DownFinger, MouthFinger, Up).GetSafeNormal();
	R.PalmNormal = FMath::Lerp(DownNormal, MouthNormal, Up).GetSafeNormal();
	R.Curl = 0.4f;
	FHeroHoldPose L = R;
	L.Pos.Y = -R.Pos.Y;
	Arm->SetOverrideHold(R, this, EHeroHoldPriority::Offer);
	Arm->SetLeftHold(L, this);
}

void ALyudSouthUse::EndDrinkHands(AHeroCharacter* Hero)
{
	if (!bDrinkHands)
	{
		return;
	}
	bDrinkHands = false;
	if (AActor* Bottle = FillBottle.Get())
	{
		Bottle->Destroy();
	}
	FillBottle.Reset();
	if (UHeroReachComponent* Arm = Hero ? UHeroReachComponent::Get(Hero) : nullptr)
	{
		Arm->ClearOverrideHold(this);
		Arm->ClearLeftHold(this);
	}
}

void ALyudSouthUse::ShowPage(int32 Index)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || !Pages.IsValidIndex(Index))
	{
		return;
	}
	if (!Page)
	{
		Page = SNew(SLyudCityPage);
		Viewport->AddViewportWidgetContent(Page.ToSharedRef(), 61);
		Page->SetScreen(false);
		// the page holds the screen while it is up: a door or another offer in view no longer takes the E that turns it
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetExternalScreen(this);
		}
	}
	FString Body;
	for (const FString& Key : Pages[Index])
	{
		Body += (Body.IsEmpty() ? TEXT("") : TEXT("\n")) + LyudText::Get(Key).ToString();
	}
	const bool bMore = Index + 1 < Pages.Num();
	Page->SetPage(Index == 0 ? LyudText::Get(TitleKey) : FText::GetEmpty(), FText::FromString(Body),
		LyudText::Get(bMore ? TEXT("city.page.next") : TEXT("city.page.close")));
	// the board's paper (the menu card's rustle, the one paper take that has a sound)
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(TEXT("rest_menu"), GetActorLocation() + FVector(0.f, 0.f, 140.f), 0.4f);
	}
	if (Index == 0)
	{
		ULyudQuests::Notify(this, TEXT("read"), SpotId);
		UE_LOG(LogTemp, Display, TEXT("SOUTH %s: reading (%d pages)"), *SpotId, Pages.Num());
	}
	PageIndex = Index;
}

void ALyudSouthUse::ClosePage()
{
	PageIndex = -1;
	if (!Page)
	{
		return;
	}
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

void ALyudSouthUse::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (StandAt > 0.0 && World && World->GetTimeSeconds() >= StandAt)
	{
		StandAt = 0.0;
		if (AHeroCharacter* D = Drinker.Get())
		{
			D->SetReachCrouch(0.f);
			EndDrinkHands(D);
		}
		Drinker.Reset();
		if (!bNear)
		{
			SetActorTickEnabled(false);
			return;
		}
	}
	if (StandAt > 0.0 && World)
	{
		if (AHeroCharacter* D = Drinker.Get())
		{
			PoseDrinkHands(*D, FMath::Clamp(1.f - float((StandAt - World->GetTimeSeconds()) / DrinkSeconds), 0.f, 1.f));
		}
	}
	APlayerController* PC = nullptr;
	AHeroCharacter* H = LyudPlayer::FirstHero(World, &PC);
	if (!PC || !H)
	{
		SetPrompt(nullptr);
		ClosePage();
		return;
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const bool bScreen = UI && UI->IsOpen();
	const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = H->GetActorLocation() - FVector(0.0, 0.0, Half);
	const FVector Here = GetActorLocation();
	const float Dist = float(FVector::Dist2D(Feet, Here));
	if (PageIndex >= 0)
	{
		// reading: E turns the page, a step away, Esc, Tab or the inventory shuts it (the page's own hold is not another screen)
		const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this);
		const bool bOther = (GameScreen && GameScreen->IsOpen()) || (UI && UI->IsShopOpen());
		if (bOther || Dist > Reach + PageLetGo || LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Tab))
		{
			ClosePage();
			return;
		}
		SetPrompt(nullptr);
		if (ANpcTalkDirector::UsePressed(PC, true))
		{
			Use(H);
		}
		return;
	}
	const bool bClose = Dist < Reach && FMath::Abs(Feet.Z - Here.Z) < 160.0;
	bool bMine = bClose && !bScreen && StandAt <= 0.0 && !H->IsSeated() && !H->IsOnBike() && !H->IsLeadingBike() && SouthUsesClaimNearest(this, Dist);
	// a door in view takes E: no offer then, or one press opens it and drinks or reads too
	if (const ULyudDoorSubsystem* Doors = bMine ? ULyudDoorSubsystem::Get(this) : nullptr; Doors && Doors->DoorInView())
	{
		bMine = false;
	}
	const TCHAR* Key = nullptr;
	if (bMine)
	{
		if (Kind == TEXT("drink"))
		{
			const ULyudInventory* Inv = ULyudInventory::Get(this);
			Key = bFill && Inv && Inv->Count(EmptyBottle) > 0 ? TEXT("ui.southuse.fill")
				: Water == TEXT("spring") ? TEXT("ui.southuse.drink") : TEXT("ui.southuse.drink_fountain");
		}
		else
		{
			Key = SpotId == TEXT("read_view") ? TEXT("ui.southuse.look") : TEXT("ui.southuse.read");
		}
	}
	SetPrompt(Key);
	// only while this thing's line is the one showing: another line up over it (a talk offer, a bench) has that press, or one
	// E did that and drank, filled a bottle or opened a page unseen
	if (bMine && !(UI && !UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
	{
		Use(H);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// the spawner

ULyudSouthUses* ULyudSouthUses::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<ULyudSouthUses>() : nullptr;
}

void ULyudSouthUses::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// only where the Aton coast is placed (import_south.py's seats): a dev level gets nothing
	if (!TActorIterator<ALyudSouthSpot>(&InWorld))
	{
		return;
	}
	Spawn(InWorld);
}

void ULyudSouthUses::Spawn(UWorld& World)
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const FString Path = FPaths::ProjectContentDir() / TEXT("South/south_uses.json");
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("SOUTH uses: no %s"), *Path);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("uses"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid())
			{
				continue;
			}
			const FVector At = SouthMapToWorld(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")),
				O->GetNumberField(TEXT("z")) + (O->HasField(TEXT("z_floor")) ? O->GetNumberField(TEXT("z_floor")) : 0.0));
			const FRotator Rot(0.0, O->GetNumberField(TEXT("yaw")), 0.0);
			ALyudSouthUse* U = World.SpawnActorDeferred<ALyudSouthUse>(ALyudSouthUse::StaticClass(), FTransform(Rot, At), nullptr, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!U)
			{
				continue;
			}
			U->SpotId = O->GetStringField(TEXT("id"));
			U->Kind = FName(*O->GetStringField(TEXT("kind")));
			U->Reach = O->HasField(TEXT("reach")) ? (float)O->GetNumberField(TEXT("reach")) : 120.f;
			O->TryGetStringField(TEXT("water"), U->Water);
			U->bFill = O->HasField(TEXT("fill")) && O->GetNumberField(TEXT("fill")) > 0.0;
			O->TryGetStringField(TEXT("title"), U->TitleKey);
			const TArray<TSharedPtr<FJsonValue>>* PagesArr = nullptr;
			if (O->TryGetArrayField(TEXT("pages"), PagesArr))
			{
				for (const TSharedPtr<FJsonValue>& PV : *PagesArr)
				{
					const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
					if (PV.IsValid() && PV->TryGetArray(Lines))
					{
						TArray<FString>& Keys = U->Pages.AddDefaulted_GetRef();
						for (const TSharedPtr<FJsonValue>& L : *Lines)
						{
							Keys.Add(L->AsString());
						}
					}
				}
			}
			U->FinishSpawning(FTransform(Rot, At));
			Uses.Add(U);
		}
	}
	// the boats lying keel up: seats like the benches' (ALyudSouthSpot, the same [E] and prompt)
	if (Root->TryGetArrayField(TEXT("seats"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid())
			{
				continue;
			}
			const FVector At = SouthMapToWorld(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")), O->GetNumberField(TEXT("z")));
			const FRotator Rot(0.0, O->GetNumberField(TEXT("yaw")), 0.0);
			ALyudSouthSpot* S = World.SpawnActorDeferred<ALyudSouthSpot>(ALyudSouthSpot::StaticClass(), FTransform(Rot, At), nullptr, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!S)
			{
				continue;
			}
			S->Kind = TEXT("seat");
			S->SeatHeight = O->HasField(TEXT("seat_cm")) ? (float)O->GetNumberField(TEXT("seat_cm")) : 45.f;
			S->Reach = 110.f;
			S->FinishSpawning(FTransform(Rot, At));
			++Seats;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("SOUTH uses: %d things to do, %d boat seats"), Uses.Num(), Seats);
}

#include "Birds/CorvidLife.h"
#include "BirdTame.h"
#include "LyudSimUnits.h"

#include "Cruise/LyudCruise.h"
#include "NpcDialogue.h"
#include "BirdCorvid.h"
#include "BirdSim.h"
#include "Birds/BirdActor.h"
#include "Birds/BirdLife.h"
#include "Birds/BirdSpecies.h"
#include "BirdFeedItem.h"
#include "BirdTame.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Transport/LyudTransport.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "Doors/LyudDoor.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"

using namespace LyudBirds;

static TAutoConsoleVariable<int32> CVarCorvidItems(TEXT("lyud.Corvids.Items"), 1,
	TEXT("Draw the corvids' items (acorns, nuts, shells, finds, sticks) on the ground and in their bills (0 hides them, for A/B)."));
static TAutoConsoleVariable<float> CVarCorvidItemsDistance(TEXT("lyud.Corvids.ItemDistance"), 60.f,
	TEXT("How far (m) the corvids' small items are drawn (a dead fish twice as far)."));

namespace
{

	/** A placeholder's size (cm) per item kind, until /Game/Birds/Items is imported. */
	const FVector PlaceholderSize[NumItems] = {
		{ 2.5f, 1.6f, 1.6f }, { 1.8f, 1.6f, 1.6f }, { 3.5f, 3.2f, 3.2f }, { 5.f, 3.f, 3.f }, { 5.f, 2.5f, 2.f }, { 6.f, 4.f, 1.5f },
		{ 20.f, 4.f, 3.f }, { 12.f, 12.f, 0.6f }, { 2.6f, 2.6f, 0.6f }, { 4.f, 3.f, 1.5f }, { 2.f, 2.f, 0.4f }, { 2.f, 2.f, 0.4f },
		{ 2.f, 2.f, 0.3f }, { 5.f, 2.f, 0.4f }, { 2.5f, 2.f, 1.f }, { 30.f, 1.f, 1.f },
	};

	/** The species' name in the player's language (bird.<key>.name). */
	FText SpeciesName(const LyudBirds::FWorld& W, int32 Bird)
	{
		const FName Id(SpeciesTable()[W.Birds[Bird].Species].Id.c_str());
		const FBirdSpecies* R = UBirdSpeciesLibrary::Find(Id);
		return R ? LyudText::Get(FString::Printf(TEXT("bird.%s.name"), *R->Key)) : FText::FromName(Id);
	}
}

// --- the subsystem ------------------------------------------------------------------------------------

UCorvidLifeSubsystem* UCorvidLifeSubsystem::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UCorvidLifeSubsystem>() : nullptr;
}

bool UCorvidLifeSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer);
}

TStatId UCorvidLifeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UCorvidLifeSubsystem, STATGROUP_Tickables);
}

void UCorvidLifeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (ULyudSaveSubsystem* Save = ULyudSaveSubsystem::Get(&InWorld))
	{
		Save->RegisterSaveObject(TEXT("Corvids"), this);
		Save->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncFeelings(false); });
		Save->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*) { SyncFeelings(true); });
	}
}

void UCorvidLifeSubsystem::Deinitialize()
{
	// the save subsystem outlives the level: its hooks go with this world
	if (ULyudSaveSubsystem* Save = GetWorld() ? ULyudSaveSubsystem::Get(GetWorld()) : nullptr)
	{
		Save->OnAfterLoad.RemoveAll(this);
		Save->OnBeforeSave.RemoveAll(this);
	}
	if (ULyudInventoryUI* UI = GetWorld() ? ULyudInventoryUI::Get(GetWorld()) : nullptr)
	{
		UI->SetPrompt(this, FText());
	}
	Super::Deinitialize();
}

LyudBirds::FWorld* UCorvidLifeSubsystem::Sim() const
{
	const UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this);
	return Birds && Birds->IsRunning() ? Birds->GetSim() : nullptr;
}

FCorvids* UCorvidLifeSubsystem::Corvids() const
{
	const LyudBirds::FWorld* W = Sim();
	return W ? W->Corvids() : nullptr;
}

void UCorvidLifeSubsystem::Tick(float DeltaTime)
{
	LyudBirds::FWorld* W = Sim();
	FCorvids* C = W ? W->Corvids() : nullptr;
	const UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this);
	if (!C || !Birds)
	{
		if (Renderer)
		{
			Renderer->Destroy();
			Renderer = nullptr;
		}
		SimStart = -1;
		ClearThrown();
		// the bird life went away under a find's offer: its line does not stay up
		if (Prompted >= 0)
		{
			Prompted = -1;
			if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this)) { UI->SetPrompt(this, FText()); }
		}
		return;
	}
	if (SimStart != Birds->GetStartCount())
	{
		// the bird life (re)started: a fresh world, the saved feelings go back on
		SimStart = Birds->GetStartCount();
		ClearThrown();         // (the piles they lay for are gone with the old world)
		W->Step(0.f);          // (the minds are made on a step)
		SyncFeelings(false);
		if (!Renderer)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			Renderer = GetWorld()->SpawnActor<ACorvidItemsRenderer>(P);
			Renderer->Setup();
		}
	}
	Dispatch();
	UpdatePlayer();
	TickThrown(DeltaTime);
	if (Renderer)
	{
		if (CVarCorvidItems.GetValueOnGameThread() != 0)
		{
			Renderer->Draw(*W, LyudSimUnits::ToUE(W->Camera));
		}
		else
		{
			Renderer->SetActorHiddenInGame(true);
		}
	}
	SaveTimer -= DeltaTime;
	if (SaveTimer <= 0.f)
	{
		SaveTimer = 2.f;
		SyncFeelings(true);
	}
}

void UCorvidLifeSubsystem::SyncFeelings(bool bToSave)
{
	FCorvids* C = Corvids();
	if (!C)
	{
		return;
	}
	const LyudBirds::FWorld* W = Sim();
	if (bToSave)
	{
		SavedBond.Reset();
		SavedGrudge.Reset();
		SavedFeelingSpecies.Reset();
		for (int32 Id = 0; Id < (int32)C->Minds.size(); Id++)
		{
			const FCorvid& M = C->Minds[Id];
			if (M.Kind >= 0 && M.Bond > 0.01f)
			{
				SavedBond.Add(Id, M.Bond);
			}
			if (M.Kind >= 0 && M.Grudge > 0.01f)
			{
				SavedGrudge.Add(Id, M.Grudge);
			}
			if (M.Kind >= 0 && (M.Bond > 0.01f || M.Grudge > 0.01f) && W && Id < (int32)W->Birds.size())
			{
				SavedFeelingSpecies.Add(Id, W->Birds[Id].Species);
			}
		}
		return;
	}
	// loaded in another season the same id may be another bird: a jay's bond never goes onto a crow (as with the trust)
	auto SameBird = [this, W](int32 Id)
	{
		const int32* WasSpecies = SavedFeelingSpecies.Find(Id);
		return !WasSpecies || !W || Id < 0 || Id >= (int32)W->Birds.size() || *WasSpecies == W->Birds[Id].Species;
	};
	for (const TPair<int32, float>& It : SavedBond)
	{
		if (FCorvid* M = C->Mind(It.Key); M && FMath::IsFinite(It.Value) && SameBird(It.Key))
		{
			M->Bond = FMath::Clamp(It.Value, 0.f, 1.f);     // a hand-edited slot stays in range
		}
	}
	for (const TPair<int32, float>& It : SavedGrudge)
	{
		if (FCorvid* M = C->Mind(It.Key); M && FMath::IsFinite(It.Value) && SameBird(It.Key))
		{
			M->Grudge = FMath::Clamp(It.Value, 0.f, 1.f);     // a hand-edited slot stays in range
		}
	}
}

/** The corvids' events: the feed a magpie snatched leaves the pocket, presents and scolding get a word on the HUD. */
void UCorvidLifeSubsystem::Dispatch()
{
	LyudBirds::FWorld& W = *Sim();
	FCorvids& C = *W.Corvids();
	const std::vector<FCorvidEvent> Events = C.Events;       // (handlers may call back in)
	C.Events.clear();
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FCorvidEvent& E : Events)
	{
		if ((E.Pos - W.Camera).Len() > 120.f)
		{
			continue;
		}
		const FName What(CorvidEventName(E.Kind));
		OnCorvid.Broadcast(E.Bird, What, E.Item);
		if (E.Bird < 0)
		{
			continue;
		}
		switch (E.Kind)
		{
		case ECorvidEvent::Snatch:
			if (ULyudInventory* Inv = ULyudInventory::Get(this))
			{
				const FName Feed = Inv->EquippedItem();
				const FLyudItemDef* Def = ULyudInventory::FindDef(Feed);
				if (Def && Def->Kind == ELyudItemKind::Feed)
				{
					Inv->Remove(Feed, 1);
				}
			}
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
			{
				Screen->Toast(LyudText::Get(TEXT("corvid.snatch"), { SpeciesName(W, E.Bird).ToString() }));
			}
			ULyudQuests::Notify(this, TEXT("corvid_snatch"), FString(SpeciesTable()[W.Birds[E.Bird].Species].Id.c_str()));
			break;
		case ECorvidEvent::Gift:
			if (Now - LastGiftToast > 20.0)
			{
				LastGiftToast = Now;
				if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
				{
					Screen->Toast(LyudText::Get(TEXT("corvid.gift"), { SpeciesName(W, E.Bird).ToString() }));
				}
			}
			ULyudQuests::Notify(this, TEXT("corvid_gift"), FString(SpeciesTable()[W.Birds[E.Bird].Species].Id.c_str()));
			break;
		case ECorvidEvent::Scold:
			if (Now - LastScoldToast > 300.0)
			{
				LastScoldToast = Now;
				if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
				{
					Screen->Toast(LyudText::Get(TEXT("corvid.scold"), { SpeciesName(W, E.Bird).ToString() }));
				}
			}
			break;
		default:
			break;
		}
	}
}

/** E picks up the find in front of the hero (a present, an acorn, a shell, a store they watched being dug in); G throws feed. */
void UCorvidLifeSubsystem::UpdatePlayer()
{
	LyudBirds::FWorld& W = *Sim();
	FCorvids& C = *W.Corvids();
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ACharacter* Hero = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	int32 Best = -1;
	// (not under the game menu or in a talk that holds the hero still: E and G there are not for the finds and the feed)
	const ULyudGameMenuSubsystem* Menu = GetWorld()->GetSubsystem<ULyudGameMenuSubsystem>();
	if (Hero && PC && UI && !UI->IsOpen() && !(Menu && Menu->IsOpen()) && !PC->IsMoveInputIgnored() && !W.Player.bClaimedBird)
	{
		// a door in view takes E: the find beside it is not offered (one press opened the door and took the find)
		const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(GetWorld());
		// nor from the saddle or with a bicycle led by hand, a ladder's rungs or in the water: E there is the bike's (one press
		// got him off and took the find too)
		const AHeroCharacter* Picker = Cast<AHeroCharacter>(Hero);
		Best = (Doors && Doors->DoorInView()) || (Picker && Picker->IsHandTaken()) ? -1 : Pickable();
		// only while the find's line is the one showing: another line up over it (a talk offer, a bench) has that press
		if (Best >= 0 && UI->PromptAllows(this) && ANpcTalkDirector::UsePressed(PC))
		{
			Take(Best);
			Best = -1;
		}
		// not aboard the motor ship: there G at the stern rail is for the gulls (ULyudCruiseScenery), no pile on the deck
		// nor under a page that only holds the hero still, nor the game menu (the keys other G/R uses ask the same)
		const ULyudGameMenuSubsystem* GameMenu = GetWorld() ? GetWorld()->GetSubsystem<ULyudGameMenuSubsystem>() : nullptr;
		// nor with the hands on a bicycle's bars, a ladder's rungs or in the water, nor out of a cable-car cabin's window
		const AHeroCharacter* HeroCh = Cast<AHeroCharacter>(Hero);
		const ULyudTransportSubsystem* Cable = ULyudTransportSubsystem::Get(this);
		const bool bHandsFree = !(HeroCh && HeroCh->IsHandTaken()) && !(Cable && Cable->IsSeated());
		if (bHandsFree && PC->WasInputKeyJustPressed(EKeys::G) && !ULyudCruise::IsHeroAboard(this) && !PC->IsMoveInputIgnored()
			&& !(GameMenu && GameMenu->IsOpen()))
		{
			ThrowFeed(true);
		}
	}
	// (and again in the new language when the settings change it while the same find is in front of him)
	// (and once the one slot came free after a door or another prompt took it: the line was gone for good while E still
	// worked; not taken back while the other line is up, or the two would trade the slot every frame. A language switch
	// rewrites it only while it is still ours)
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (UI && (Best != Prompted || (Best >= 0 && (!LineOwner || (LineOwner == this && PromptedLanguage != LyudText::Language())))))
	{
		Prompted = Best;
		PromptedLanguage = LyudText::Language();
		if (Best < 0)
		{
			UI->SetPrompt(this, FText());
		}
		else
		{
			const FItem& It = C.Items[Best];
			const FText Name = ULyudInventory::ItemName(FindItemId((int32)It.Kind));
			UI->SetPrompt(this, LyudText::Get(It.State == EItemState::Cached ? TEXT("corvid.prompt.dig") : TEXT("corvid.prompt.take"), { Name.ToString() }));
		}
	}
}

/** The find in front of the hero within reach (looked at), -1 if none. */
int32 UCorvidLifeSubsystem::Pickable() const
{
	const LyudBirds::FWorld* W = Sim();
	const FCorvids* C = W ? W->Corvids() : nullptr;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ACharacter* Hero = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!C || !PC || !Hero)
	{
		return -1;
	}
	const FVector Loc = Hero->GetActorLocation();
	const float Half = Hero->GetCapsuleComponent() ? Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	const LyudBirds::V3 Feet = LyudSimUnits::FromUE<LyudBirds::V3>(Loc - FVector(0.0, 0.0, Half));
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	std::vector<int> Near;
	C->PickableNear(*W, Feet, 1.8f, Near);
	int32 Best = -1;
	float BestDot = 0.8f;
	for (int I : Near)
	{
		if (FindItemId((int32)C->Items[I].Kind).IsNone())
		{
			continue;
		}
		const float Dot = (float)FVector::DotProduct(View.Vector(), (LyudSimUnits::ToUE(C->Items[I].Pos) - Eye).GetSafeNormal());
		if (Dot > BestDot)
		{
			BestDot = Dot;
			Best = I;
		}
	}
	return Best;
}

FName UCorvidLifeSubsystem::TakeNearest()
{
	const int32 I = Pickable();
	if (I < 0)
	{
		return FName();
	}
	const FName Id = FindItemId((int32)Corvids()->Items[I].Kind);
	Take(I);
	return Id;
}

TArray<int32> UCorvidLifeSubsystem::GetCarriers(FVector Location, float Radius) const
{
	TArray<int32> Out;
	const LyudBirds::FWorld* W = Sim();
	const FCorvids* C = W ? W->Corvids() : nullptr;
	if (!C)
	{
		return Out;
	}
	for (int32 Id = 0; Id < (int32)C->Minds.size(); Id++)
	{
		if (C->Minds[Id].Kind >= 0 && C->Minds[Id].Held >= 0 && FVector::Dist(LyudSimUnits::ToUE(W->Birds[Id].Pos), Location) < Radius)
		{
			Out.Add(Id);
		}
	}
	Out.Sort([W, &Location](int32 A, int32 B) { return FVector::DistSquared(LyudSimUnits::ToUE(W->Birds[A].Pos), Location) < FVector::DistSquared(LyudSimUnits::ToUE(W->Birds[B].Pos), Location); });
	return Out;
}

FString UCorvidLifeSubsystem::DescribeCorvid(int32 BirdId) const
{
	const LyudBirds::FWorld* W = Sim();
	const FCorvids* C = W ? W->Corvids() : nullptr;
	const FCorvid* M = C ? C->Mind(BirdId) : nullptr;
	if (!M)
	{
		return FString();
	}
	const FBird& B = W->Birds[BirdId];
	const float PlayerD = W->Player.bPresent ? (B.Pos - W->Player.Feet).Len() : -1.f;
	return FString::Printf(TEXT("%s step %d holds %s bond %.2f grudge %.2f; %s alert %.2f tier %d plan %d player %.0f m cool %.1f"),
		UTF8_TO_TCHAR(TaskName(M->Task)), M->Step, M->Held >= 0 ? UTF8_TO_TCHAR(ItemName(C->Items[M->Held].Kind)) : TEXT("-"), M->Bond,
		M->Grudge, UTF8_TO_TCHAR(LyudBirds::ActName(B.Act)), B.Alert, (int32)B.Tier, (int32)W->Groups[B.Group].Plan, PlayerD, M->Cooldown);
}

void UCorvidLifeSubsystem::Take(int32 Item)
{
	LyudBirds::FWorld& W = *Sim();
	FCorvids& C = *W.Corvids();
	const FItem It = C.Items[Item];
	const FName Id = FindItemId((int32)It.Kind);
	const bool bGift = (It.Flags & ItemGift) != 0;
	if (Id.IsNone() || !C.PlayerTake(W, Item))
	{
		return;
	}
	ULyudQuests::Notify(this, bGift ? TEXT("corvid_gift_taken") : (It.State == EItemState::Cached ? TEXT("corvid_store_dug") : TEXT("corvid_find")), Id.ToString());
	// the hand reaches down for it and puts it in the pocket (a stand-in actor of its mesh); without a hand, straight in
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	UStaticMesh* Mesh = Renderer ? Renderer->MeshOf((int32)It.Kind) : nullptr;
	if (Reach && !Reach->IsBusy() && Mesh)
	{
		FActorSpawnParameters P;
		P.ObjectFlags |= RF_Transient;
		AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>(LyudSimUnits::ToUE(It.Pos), FRotator(0.f, FMath::RadiansToDegrees(It.Yaw), 0.f), P);
		if (A)
		{
			A->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			A->GetStaticMeshComponent()->SetStaticMesh(Mesh);
			A->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			A->GetStaticMeshComponent()->LightingChannels.bChannel1 = true;
			FReachItem R;
			R.Actor = A;
			R.Center = A->GetActorLocation();
			R.Radius = 2.f;
			TWeakObjectPtr<UCorvidLifeSubsystem> Self(this);
			if (Reach->Take(R, [Self, Id]()
				{
					if (Self.IsValid())
					{
						if (ULyudInventory* Inv = ULyudInventory::Get(Self.Get()))
						{
							Inv->Add(Id, 1);
						}
					}
				}))
			{
				return;
			}
			A->Destroy();
		}
	}
	if (ULyudInventory* Inv = ULyudInventory::Get(this))
	{
		Inv->Add(Id, 1);
	}
}

bool UCorvidLifeSubsystem::ThrowFeed(bool bFromInventory)
{
	LyudBirds::FWorld* W = Sim();
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!W || !PC)
	{
		return false;
	}
	// (one throw at a time: G again while the seeds are still in the air waits for them, it does not throw the next one unseen)
	if (const UBirdTameSubsystem* Tossing = UBirdTameSubsystem::Get(this); Tossing && Tossing->IsTossing())
	{
		return false;
	}
	FName Feed = TEXT("bird_feed");
	if (bFromInventory)
	{
		ULyudInventory* Inv = ULyudInventory::Get(this);
		Feed = Inv ? Inv->EquippedItem() : FName();
		const FLyudItemDef* Def = ULyudInventory::FindDef(Feed);
		if (!Def || Def->Kind != ELyudItemKind::Feed || !Inv->Remove(Feed, 1))
		{
			return false;
		}
	}
	// a few metres ahead on the ground
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Ahead = Eye + FRotator(0.f, View.Yaw, 0.f).Vector() * 350.0;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CorvidThrow), false, PC->GetPawn());
	FVector At = Ahead - FVector(0.0, 0.0, 170.0);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Ahead + FVector(0.0, 0.0, 200.0), Ahead - FVector(0.0, 0.0, 1000.0), ECC_Visibility, Q))
	{
		At = Hit.ImpactPoint;
	}
	if (UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this))
	{
		Birds->AddPlayerThreat(0.25f);       // the throw itself makes them look up
	}
	// the hand dips for the seeds and swings them out in an arc (UBirdTameSubsystem::Toss); they are the birds' food once
	// they are down (a beat later than the key: the first bird comes to grains on the ground, not to a key press). No hand
	// for it: down at once
	TWeakObjectPtr<UCorvidLifeSubsystem> Self(this);
	UBirdTameSubsystem* Tame = UBirdTameSubsystem::Get(this);
	if (!(Tame && Tame->Toss(At, [Self, At, Feed](ASeedHandful* Grains)
		{
			if (UCorvidLifeSubsystem* Me = Self.Get())
			{
				Me->LandFeed(At, Feed, Grains);
			}
			else if (Grains)
			{
				Grains->Destroy();
			}
		})))
	{
		LandFeed(At, Feed, nullptr);
	}
	ULyudQuests::Notify(this, TEXT("corvid_feed_thrown"));
	return true;
}

void UCorvidLifeSubsystem::LandFeed(const FVector& At, FName Feed, ASeedHandful* Grains)
{
	LyudBirds::FWorld* W = Sim();
	FCorvids* C = W ? W->Corvids() : nullptr;
	if (W && C)
	{
		C->PlayerDrop(*W, EItem::FeedPile, LyudSimUnits::FromUE<LyudBirds::V3>(At));      // (the crows' own heap of it, which they find and take)
	}
	int32 Pile = -1;
	if (UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this))
	{
		Pile = Birds->AddFeedPile(At, Feed, 1.f);   // and every bird round about that eats it comes down to it
	}
	UWorld* World = GetWorld();
	if (!Grains && World)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Grains = World->SpawnActor<ASeedHandful>(At, FRotator::ZeroRotator, Params);
		if (Grains)
		{
			Grains->LieScattered(At, 14.f);
		}
	}
	if (!Grains)
	{
		return;
	}
	if (!W || Pile < 0 || Pile >= (int32)W->Piles.size())
	{
		Grains->SetLifeSpan(20.f);      // (no birds' world to eat them: they lie a while and go)
		return;
	}
	// a few at most on the ground at once (the oldest goes: its pile is mostly eaten by then)
	if (Thrown.Num() >= 6)
	{
		if (ASeedHandful* Old = Thrown[0].Seeds.Get())
		{
			Old->Destroy();
		}
		Thrown.RemoveAt(0);
	}
	FThrown& T = Thrown.AddDefaulted_GetRef();
	T.Seeds = Grains;
	T.Pile = Pile;
	T.Full = FMath::Max(W->Piles[(size_t)Pile].Food, 0.05f);
	T.Shown = 1.f;
}

void UCorvidLifeSubsystem::TickThrown(float DeltaTime)
{
	if (Thrown.Num() == 0)
	{
		return;
	}
	ThrownClock += DeltaTime;
	if (ThrownClock < 0.5f)
	{
		return;
	}
	ThrownClock = 0.f;
	const LyudBirds::FWorld* W = Sim();
	for (int32 I = Thrown.Num() - 1; I >= 0; --I)
	{
		FThrown& T = Thrown[I];
		ASeedHandful* Grains = T.Seeds.Get();
		const bool bLive = W && T.Pile >= 0 && T.Pile < (int32)W->Piles.size() && W->Piles[(size_t)T.Pile].bActive
			&& W->Piles[(size_t)T.Pile].Food > 0.01f;
		if (!Grains || !bLive)
		{
			// eaten up (or blown away, trodden in): the last grains go
			if (Grains)
			{
				Grains->Destroy();
			}
			Thrown.RemoveAt(I);
			continue;
		}
		// thinner as the birds peck it (only ever fewer grains: SetLeft would rebuild a heap for more)
		const float Left = FMath::Clamp(W->Piles[(size_t)T.Pile].Food / T.Full, 0.f, 1.f);
		if (Left < T.Shown - 0.02f)
		{
			T.Shown = Left;
			Grains->SetLeft(Left);
		}
	}
}

void UCorvidLifeSubsystem::ClearThrown()
{
	for (const FThrown& T : Thrown)
	{
		if (ASeedHandful* Grains = T.Seeds.Get())
		{
			Grains->Destroy();
		}
	}
	Thrown.Reset();
}

int32 UCorvidLifeSubsystem::SpawnItem(FName Kind, FVector Location)
{
	LyudBirds::FWorld* W = Sim();
	FCorvids* C = W ? W->Corvids() : nullptr;
	if (!C)
	{
		return -1;
	}
	for (int32 K = 0; K < NumItems; K++)
	{
		if (Kind == FName(ItemName((EItem)K)))
		{
			return (EItem)K == EItem::Fish ? C->WashUp(*W, LyudSimUnits::FromUE<LyudBirds::V3>(Location)) : C->Spawn(*W, (EItem)K, LyudSimUnits::FromUE<LyudBirds::V3>(Location));
		}
	}
	return -1;
}

FName UCorvidLifeSubsystem::FindItemId(int32 Kind)
{
	switch ((EItem)Kind)
	{
	case EItem::Acorn: return TEXT("find_acorn");
	case EItem::Hazelnut: return TEXT("find_hazelnut");
	case EItem::Walnut: return TEXT("find_walnut");
	case EItem::PineCone: return TEXT("find_pinecone");
	case EItem::Mussel: return TEXT("find_mussel");
	case EItem::BottleCap: return TEXT("find_bottlecap");
	case EItem::Foil: return TEXT("find_foil");
	case EItem::Ring: return TEXT("find_ring");
	case EItem::Button: return TEXT("find_button");
	case EItem::Coin: return TEXT("find_coin");
	case EItem::Key: return TEXT("find_key");
	case EItem::SeaGlass: return TEXT("find_seaglass");
	default: return FName();
	}
}

void UCorvidLifeSubsystem::SetFeelings(FVector Location, float Radius, float Bond, float Grudge)
{
	LyudBirds::FWorld* W = Sim();
	FCorvids* C = W ? W->Corvids() : nullptr;
	if (!C)
	{
		return;
	}
	for (int32 Id = 0; Id < (int32)C->Minds.size(); Id++)
	{
		if (C->Minds[Id].Kind >= 0 && (LyudSimUnits::ToUE(W->Birds[Id].Pos) - Location).Size() < Radius)
		{
			C->Minds[Id].Bond = Bond;
			C->Minds[Id].Grudge = Grudge;
			C->Minds[Id].Cooldown = 0.f;
		}
	}
}

FString UCorvidLifeSubsystem::Report() const
{
	const LyudBirds::FWorld* W = Sim();
	const FCorvids* C = W ? W->Corvids() : nullptr;
	if (!C)
	{
		return TEXT("corvids: off");
	}
	return FString(UTF8_TO_TCHAR(C->Report(*W).c_str())) + FString::Printf(TEXT("; items drawn %d"), Renderer ? Renderer->DrawnLastFrame : 0);
}

// --- console --------------------------------------------------------------------------------------------

static FAutoConsoleCommandWithWorldAndArgs GCorvidReportCmd(TEXT("lyud.Corvids.Report"), TEXT("What the corvids hold, hide and do."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UCorvidLifeSubsystem* S = UCorvidLifeSubsystem::Get(World))
		{
			UE_LOG(LogTemp, Display, TEXT("CORVIDS %s"), *S->Report());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GCorvidSpawnCmd(TEXT("lyud.Corvids.Spawn"),
	TEXT("lyud.Corvids.Spawn <Acorn|Walnut|Mussel|Crust|Fish|BottleCap|Foil|Ring|Coin|Key|SeaGlass|Stick|...> [count]: on the ground in front of the player."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UCorvidLifeSubsystem* S = UCorvidLifeSubsystem::Get(World);
		APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
		if (!S || !PC || Args.Num() < 1)
		{
			return;
		}
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye, View);
		const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1;
		for (int32 I = 0; I < FMath::Max(1, N); I++)
		{
			const FVector Ahead = Eye + FRotator(0.f, View.Yaw, 0.f).Vector() * (250.0 + I * 40.0) + FRotator(0.f, View.Yaw + 90.f, 0.f).Vector() * ((I % 3) - 1) * 40.0;
			FHitResult Hit;
			FVector At = Ahead - FVector(0.0, 0.0, 170.0);
			if (World->LineTraceSingleByChannel(Hit, Ahead + FVector(0.0, 0.0, 200.0), Ahead - FVector(0.0, 0.0, 1000.0), ECC_Visibility,
				FCollisionQueryParams(SCENE_QUERY_STAT(CorvidSpawn), false, PC->GetPawn())))
			{
				At = Hit.ImpactPoint;
			}
			S->SpawnItem(FName(*Args[0]), At);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GCorvidFeelCmd(TEXT("lyud.Corvids.Feel"),
	TEXT("lyud.Corvids.Feel <bond 0..1> <grudge 0..1> [radius m, 80]: how the corvids near the player feel about them (tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UCorvidLifeSubsystem* S = UCorvidLifeSubsystem::Get(World);
		const APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
		if (S && Pawn && Args.Num() >= 2)
		{
			S->SetFeelings(Pawn->GetActorLocation(), (Args.Num() > 2 ? FCString::Atof(*Args[2]) : 80.f) * 100.f, FCString::Atof(*Args[0]), FCString::Atof(*Args[1]));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GCorvidTakeCmd(TEXT("lyud.Corvids.Take"), TEXT("Picks up the find in front of the player, as E does (tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UCorvidLifeSubsystem* S = UCorvidLifeSubsystem::Get(World))
		{
			const FName Id = S->TakeNearest();
			const ULyudInventory* Inv = ULyudInventory::Get(World);
			UE_LOG(LogTemp, Display, TEXT("CORVIDS take: %s (now %d in the pocket)"), Id.IsNone() ? TEXT("nothing in reach") : *Id.ToString(), Inv && !Id.IsNone() ? Inv->Count(Id) : 0);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GCorvidThrowCmd(TEXT("lyud.Corvids.Throw"), TEXT("Throws a handful of feed in front of the player (no feed needed; tests)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (UCorvidLifeSubsystem* S = UCorvidLifeSubsystem::Get(World))
		{
			S->ThrowFeed(false);
		}
	}));

// --- the items ------------------------------------------------------------------------------------------

ACorvidItemsRenderer::ACorvidItemsRenderer()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMesh* ACorvidItemsRenderer::MeshOf(int32 Kind) const
{
	return Kinds.IsValidIndex(Kind) && Kinds[Kind] ? Kinds[Kind]->GetStaticMesh() : nullptr;
}

void ACorvidItemsRenderer::Setup()
{
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Kinds.SetNum(NumItems);
	Xf.SetNum(NumItems);
	Last.SetNum(NumItems);
	PlaceholderScale.SetNum(NumItems);
	for (int32 K = 0; K < NumItems; K++)
	{
		const FString Name = FString::Printf(TEXT("SM_CorvidItem_%s"), UTF8_TO_TCHAR(ItemName((EItem)K)));
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Birds/Items/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		PlaceholderScale[K] = Mesh ? FVector::OneVector : PlaceholderSize[K] / 100.0;
		UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, *FString::Printf(TEXT("ISM_%s"), *Name));
		ISM->SetupAttachment(RootComponent);
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->bDisableCollision = true;
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetCastShadow(K == (int32)EItem::Fish || K == (int32)EItem::Stick || K == (int32)EItem::PineCone || K == (int32)EItem::Walnut);
		ISM->LightingChannels.bChannel1 = true;       // the outdoor sun
		// small, and some move every frame (in a bill, falling): out of Lumen (docs/benchmark.md)
		ISM->bAffectDynamicIndirectLighting = false;
		ISM->bAffectDistanceFieldLighting = false;
		ISM->bVisibleInRayTracing = false;
		ISM->SetStaticMesh(Mesh ? Mesh : Sphere);
		ISM->RegisterComponent();
		Kinds[K] = ISM;
	}
}

void ACorvidItemsRenderer::Draw(const LyudBirds::FWorld& World, const FVector& Camera)
{
	SetActorHiddenInGame(false);
	const FCorvids* C = World.Corvids();
	if (!C)
	{
		return;
	}
	const float Far = FMath::Max(5.f, CVarCorvidItemsDistance.GetValueOnGameThread()) * 100.f;
	for (TArray<FTransform>& A : Xf)
	{
		A.Reset();
	}
	const UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this);
	const float Dt = FMath::Clamp(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f, 0.f, 0.25f);
	for (const FItem& It : C->Items)
	{
		// hidden in the ground (cached) from the bill: drawn on for a moment, eased down to its spot and pushed in (it
		// vanished from the bill in one frame), only if it was drawn up to now
		const double Burying = It.State == EItemState::Cached ? World.Time - It.Since : 1e9;
		if (It.State != EItemState::Ground && It.State != EItemState::Carried && It.State != EItemState::Falling
			&& !(Burying < 0.5 && Shown.Contains(It.Id) && Shown[It.Id].Frame + 2 >= GFrameCounter))
		{
			continue;
		}
		FVector P = LyudSimUnits::ToUE(It.Pos);
		if (FVector::DistSquared(P, Camera) > FMath::Square(It.Kind == EItem::Fish ? Far * 2.f : Far))
		{
			continue;
		}
		FRotator R(0.f, FMath::RadiansToDegrees(It.Yaw), 0.f);
		FVector Scale = PlaceholderScale[(int32)It.Kind];
		bool bOnBody = false;
		if (It.State == EItemState::Carried && It.Holder >= 0 && Birds)
		{
			// in the bill of a near body: on its beak socket (just past the jaw bone without one), along the bill
			FBirdLifeInfo Info;
			if (Birds->GetBird(It.Holder, Info))
			{
				if (const ABirdActor* Body = Cast<ABirdActor>(Info.Actor))
				{
					FVector Bill;
					if (Body->GetBillHold(P, Bill))
					{
						R = Bill.Rotation() + FRotator(0.f, 90.f, 0.f);    // held across the bill
						bOnBody = true;
					}
				}
			}
		}
		else if (It.State == EItemState::Falling)
		{
			R.Pitch = (float)FMath::Fmod(World.Time * 400.0 + It.Id * 37, 360.0);    // tumbling down
		}
		// let go (put down, dropped), picked up, or its bird's body coming or going: drawn on from where it was and eased
		// to where its life has it (it jumped from the bill to the ground under the bird's breast or to where its life
		// holds it ahead of the body, and turned flat in one frame)
		FShown* Sh = Shown.Find(It.Id);
		if (Sh && Sh->Frame + 2 < GFrameCounter)
		{
			Shown.Remove(It.Id);       // not drawn for a while (out of range, or a new item under an old number)
			Sh = nullptr;
		}
		if (!Sh && It.State == EItemState::Carried && LooseFrame.IsValidIndex(It.Id) && LooseFrame[It.Id] + 2 >= GFrameCounter
			&& FVector::DistSquared(LooseAt[It.Id], P) < 100.0 * 100.0)
		{
			// just picked up: drawn on from where it lay (the life has already put it in the bill; a new item under the
			// number of one that lay far off is not)
			Sh = &Shown.Add(It.Id, FShown{ LooseAt[It.Id], LooseRot[It.Id], FVector::ZeroVector, FQuat::Identity, (uint8)EItemState::Ground, false, GFrameCounter });
		}
		if (Sh || It.State == EItemState::Carried)
		{
			const FQuat Q = R.Quaternion();
			if (!Sh)
			{
				Sh = &Shown.Add(It.Id, FShown{ P, Q, FVector::ZeroVector, FQuat::Identity, (uint8)It.State, bOnBody, GFrameCounter });
			}
			else if (Sh->State != (uint8)It.State || Sh->bOnBody != bOnBody)
			{
				Sh->Off = Sh->At - P;
				Sh->RotOff = Sh->Rot * Q.Inverse();
				Sh->State = (uint8)It.State;
				Sh->bOnBody = bOnBody;
			}
			const float Ease = FMath::Exp(-Dt * 10.f);
			Sh->Off *= Ease;
			Sh->RotOff = FQuat::Slerp(FQuat::Identity, Sh->RotOff, Ease);
			P += Sh->Off;
			const FQuat Shown_ = Sh->RotOff * Q;
			R = Shown_.Rotator();
			Sh->At = P;
			Sh->Rot = Shown_;
			Sh->Frame = GFrameCounter;
			if (It.State != EItemState::Carried && It.State != EItemState::Cached && Sh->Off.SizeSquared() < 0.01 && Sh->RotOff.AngularDistance(FQuat::Identity) < 0.01f)
			{
				Shown.Remove(It.Id);   // settled where its life has it
			}
		}
		if (It.State != EItemState::Carried && It.Id >= 0)
		{
			// where a loose one is drawn, for the frame a bird picks it up
			if (LooseFrame.Num() <= It.Id)
			{
				LooseAt.SetNumZeroed(It.Id + 1);
				LooseRot.SetNumZeroed(It.Id + 1);
				LooseFrame.SetNumZeroed(It.Id + 1);
			}
			LooseAt[It.Id] = P;
			LooseRot[It.Id] = R.Quaternion();
			LooseFrame[It.Id] = GFrameCounter;
		}
		if (It.State == EItemState::Cached)
		{
			Scale *= FMath::Clamp(1.f - (float)Burying / 0.5f, 0.05f, 1.f);
		}
		if (It.Kind == EItem::FeedPile || It.Kind == EItem::Fish)
		{
			Scale *= FMath::Clamp(FMath::Sqrt(FMath::Max(It.Food, 0.f)) * (It.Kind == EItem::Fish ? 1.f : 1.1f), 0.25f, 1.f);   // eaten down
		}
		if (It.Kind == EItem::FeedPile && It.State == EItemState::Carried)
		{
			Scale *= 0.35f;          // a beakful
		}
		Xf[(int32)It.Kind].Add(FTransform(R, P, Scale));
	}
	if (Shown.Num() > 32)
	{
		for (auto It = Shown.CreateIterator(); It; ++It)
		{
			if (It.Value().Frame + 2 < GFrameCounter)
			{
				It.RemoveCurrent();    // items gone from its life
			}
		}
	}
	int32 Drawn = 0;
	for (int32 K = 0; K < NumItems; K++)
	{
		TArray<FTransform>& Want = Xf[K];
		TArray<FTransform>& Had = Last[K];
		Drawn += Want.Num();
		// nothing moved, came or went: leave the component alone (no proxy update, docs/benchmark.md)
		bool bSame = Want.Num() == Had.Num();
		for (int32 I = 0; bSame && I < Want.Num(); I++)
		{
			bSame = Want[I].Equals(Had[I], 0.01);
		}
		if (bSame)
		{
			continue;
		}
		Had = Want;
		UInstancedStaticMeshComponent* ISM = Kinds[K];
		const int32 Have = ISM->GetInstanceCount();
		// spares are parked at zero scale where an item of the kind is (none: by the camera), not at the world origin: a
		// zero-scale instance still counts in the component's bounds, and parking them at the origin stretched the bounds
		// of every kind from the origin to its items (as ABirdLifeRenderer::Sync parks its spares)
		const FTransform Hidden(FQuat::Identity, Want.Num() > 0 ? Want[0].GetTranslation() : Camera, FVector::ZeroVector);
		if (Want.Num() > Have)
		{
			TArray<FTransform> Extra;
			Extra.Init(Hidden, Want.Num() - Have + 8);
			ISM->AddInstances(Extra, false);
		}
		// the spare instances hidden on the end of this frame's own list (it is emptied at the start of the next Draw, and
		// Last has its copy already): a carried item moves every frame, and a fresh copy of the list each time was an
		// allocation a frame
		const int32 NumWanted = Want.Num();
		Want.SetNum(ISM->GetInstanceCount(), EAllowShrinking::No);
		for (int32 I = NumWanted; I < Want.Num(); I++)
		{
			Want[I] = Hidden;
		}
		ISM->BatchUpdateInstancesTransforms(0, Want, true, false, true);
	}
	DrawnLastFrame = Drawn;
}

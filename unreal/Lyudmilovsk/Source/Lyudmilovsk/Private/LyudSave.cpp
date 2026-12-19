#include "LyudSave.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Plants/GameCalendar.h"
#include "Plants/ProceduralForest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "TimerManager.h"
#include "World/LyudFrontEnd.h"

static const TCHAR* IndexSlot = TEXT("lyud_index");

/**
 * A forest's live plants come and go with the camera under auto-generated names: a record of one would land on another
 * tree after a load (or on none), so they are neither saved nor restored.
 */
static bool LyudIsTransientSaveable(const AActor* Actor)
{
	return Actor->GetOwner() && Actor->GetOwner()->IsA<AProceduralForest>();
}

void ULyudSaveGame::Store(UObject* Object, FLyudSaveRecord& Out)
{
	Out.Data.Reset();
	FMemoryWriter Writer(Out.Data, true);
	FObjectAndNameAsStringProxyArchive Ar(Writer, true);
	Ar.ArIsSaveGame = true;
	Ar.ArNoDelta = true;
	Object->Serialize(Ar);
}

void ULyudSaveGame::Restore(UObject* Object, const FLyudSaveRecord& In)
{
	FMemoryReader Reader(In.Data, true);
	FObjectAndNameAsStringProxyArchive Ar(Reader, true);
	Ar.ArIsSaveGame = true;
	Ar.ArNoDelta = true;
	Object->Serialize(Ar);
}

void ULyudSaveGame::WriteObject(FName Key, UObject* Object)
{
	if (Object)
	{
		Store(Object, Records.FindOrAdd(Key));
	}
}

bool ULyudSaveGame::ReadObject(FName Key, UObject* Object) const
{
	const FLyudSaveRecord* Record = Records.Find(Key);
	if (!Record || !Object)
	{
		return false;
	}
	Restore(Object, *Record);
	return true;
}

ULyudSaveSubsystem* ULyudSaveSubsystem::Get(const UObject* WorldContext)
{
	const UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContext);
	return GI ? GI->GetSubsystem<ULyudSaveSubsystem>() : nullptr;
}

void ULyudSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// the slot index lists slots whose files may be gone: the front end only for a save that is really there
	bool bHasSaves = false;
	for (const FLyudSlotInfo& Info : LoadIndex()->Slots)
	{
		if (UGameplayStatics::DoesSaveGameExist(Info.Slot, 0))
		{
			bHasSaves = true;
			break;
		}
	}
	LyudWorld::StartFrontEnd(bHasSaves);
	if (GEngine)
	{
		GEngine->OnTravelFailure().AddUObject(this, &ULyudSaveSubsystem::OnTravelFailed);
	}
}

void ULyudSaveSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	Super::Deinitialize();
}

void ULyudSaveSubsystem::OnTravelFailed(UWorld* World, ETravelFailure::Type FailureType, const FString& Reason)
{
	if (!bTravelling || (World && World->GetGameInstance() != GetGameInstance()))
	{
		return;
	}
	// no BeginPlay will come to clear the flag if the old world stays: without this nothing could be saved, loaded or paused
	// for the rest of the run. If the engine falls back to another map, its BeginPlay finds nothing pending.
	UE_LOG(LogTemp, Warning, TEXT("Save: the level did not open (%s): %s"), ETravelFailure::ToString(FailureType), *Reason);
	bTravelling = false;
	bPendingNewGame = false;
	Pending = nullptr;
}

double ULyudSaveSubsystem::GetGameTimeSeconds() const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	return ClockBase + (World ? World->GetTimeSeconds() : 0.0);
}

FString ULyudSaveSubsystem::MapOf(const UWorld* World)
{
	return UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
}

ULyudSlotIndex* ULyudSaveSubsystem::LoadIndex() const
{
	if (ULyudSlotIndex* Index = Cast<ULyudSlotIndex>(UGameplayStatics::LoadGameFromSlot(IndexSlot, 0)))
	{
		return Index;
	}
	return Cast<ULyudSlotIndex>(UGameplayStatics::CreateSaveGameObject(ULyudSlotIndex::StaticClass()));
}

void ULyudSaveSubsystem::SaveIndex(ULyudSlotIndex* Index) const
{
	UGameplayStatics::SaveGameToSlot(Index, IndexSlot, 0);
}

TArray<FLyudSlotInfo> ULyudSaveSubsystem::GetSlots() const
{
	TArray<FLyudSlotInfo> Slots = LoadIndex()->Slots;
	Slots.Sort([](const FLyudSlotInfo& A, const FLyudSlotInfo& B) { return A.SavedAt > B.SavedAt; });
	return Slots;
}

FString ULyudSaveSubsystem::SaveToSlot(const FString& Title, const FString& InSlot)
{
	UWorld* World = GetGameInstance()->GetWorld();
	// nothing to save on the start-up front end (an empty map)
	if (!World || bTravelling || LyudWorld::IsFrontEnd(World))
	{
		return FString();
	}
	// The whole save runs here, on the game thread, in one frame: the log line at the end says how long each part took.
	const double SaveBegan = FPlatformTime::Seconds();
	ULyudSlotIndex* Index = LoadIndex();
	FString Slot = InSlot;
	if (Slot.IsEmpty())
	{
		// a lost or unreadable index restarts NextId at 1: never overwrite a slot that is already on disk
		do
		{
			Slot = FString::Printf(TEXT("lyud_save_%03d"), Index->NextId++);
		}
		while (UGameplayStatics::DoesSaveGameExist(Slot, 0));
	}

	ULyudSaveGame* Save = Cast<ULyudSaveGame>(UGameplayStatics::CreateSaveGameObject(ULyudSaveGame::StaticClass()));
	Save->Title = Title;
	Save->SavedAt = FDateTime::Now();
	Save->Map = MapOf(World);
	Save->GameTimeSeconds = GetGameTimeSeconds();
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		Save->ControlRotation = PC->GetControlRotation();
		if (const APawn* Pawn = PC->GetPawn())
		{
			Save->bHasPlayer = true;
			Save->PlayerTransform = Pawn->GetActorTransform();
			// seated or on a bike: where he would stand getting up, not in the furniture or over the saddle (the live hero
			// stays put). Before OnBeforeSave: a listener that puts him somewhere else (the cable car's station) still wins
			if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
			{
				Save->PlayerTransform.SetLocation(Hero->GetStandUpSpot());
			}
		}
	}
	int32 ActorsSeen = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		++ActorsSeen;
		if (It->Implements<ULyudSaveable>() && !LyudIsTransientSaveable(*It))
		{
			ILyudSaveable::Execute_OnGameSaving(*It);
			ULyudSaveGame::Store(*It, Save->Actors.FindOrAdd(It->GetFName()));
		}
	}
	const double ActorsDone = FPlatformTime::Seconds();
	// the hero's own place first (a bird flown from him), then whatever moves him on (a cable car's station)
	OnPlacePlayer.Broadcast(Save);
	// before the objects are written: listeners copy their live state into SaveGame fields here
	OnBeforeSave.Broadcast(Save);
	for (const TPair<FName, TWeakObjectPtr<UObject>>& Pair : SaveObjects)
	{
		if (UObject* Object = Pair.Value.Get())
		{
			if (Object->Implements<ULyudSaveable>())
			{
				ILyudSaveable::Execute_OnGameSaving(Object);
			}
			Save->WriteObject(Pair.Key, Object);
		}
	}

	const double ObjectsDone = FPlatformTime::Seconds();
	if (!UGameplayStatics::SaveGameToSlot(Save, Slot, 0))
	{
		UE_LOG(LogTemp, Warning, TEXT("Save: could not write slot %s"), *Slot);
		return FString();
	}
	const double FileDone = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Display, TEXT("Save: \"%s\" to %s took %.1f ms on the game thread (%d actors walked, %d kept: %.1f ms; %d objects and listeners: %.1f ms; file: %.1f ms)"),
		*Title, *Slot, (FileDone - SaveBegan) * 1000.0, ActorsSeen, Save->Actors.Num(), (ActorsDone - SaveBegan) * 1000.0,
		SaveObjects.Num(), (ObjectsDone - ActorsDone) * 1000.0, (FileDone - ObjectsDone) * 1000.0);
	FLyudSlotInfo* Info = Index->Slots.FindByPredicate([&](const FLyudSlotInfo& S) { return S.Slot == Slot; });
	if (!Info)
	{
		Info = &Index->Slots.AddDefaulted_GetRef();
		Info->Slot = Slot;
	}
	Info->Title = Title;
	Info->SavedAt = Save->SavedAt;
	Info->GameTimeSeconds = Save->GameTimeSeconds;
	SaveIndex(Index);
	return Slot;
}

bool ULyudSaveSubsystem::LoadSlot(const FString& Slot)
{
	ULyudSaveGame* Save = Cast<ULyudSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Save || Save->Map.IsEmpty() || bTravelling)
	{
		return false;
	}
	Pending = Save;
	bPendingNewGame = false;
	bTravelling = true;
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(*Save->Map));
	return true;
}

void ULyudSaveSubsystem::NewGame()
{
	UWorld* World = GetGameInstance()->GetWorld();
	if (!World || bTravelling)
	{
		return;
	}
	// from the start-up front end the town is opened, the first time
	const FString Map = LyudWorld::IsFrontEnd(World) && !LyudWorld::TownMap().IsEmpty() ? LyudWorld::TownMap() : MapOf(World);
	Pending = nullptr;
	bPendingNewGame = true;
	bTravelling = true;
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(*Map));
}

void ULyudSaveSubsystem::DeleteSlot(const FString& Slot)
{
	UGameplayStatics::DeleteGameInSlot(Slot, 0);
	ULyudSlotIndex* Index = LoadIndex();
	Index->Slots.RemoveAll([&](const FLyudSlotInfo& S) { return S.Slot == Slot; });
	SaveIndex(Index);
}

void ULyudSaveSubsystem::RegisterSaveObject(FName Key, UObject* Object)
{
	SaveObjects.Add(Key, Object);
}

void ULyudSaveSubsystem::UnregisterSaveObject(FName Key)
{
	SaveObjects.Remove(Key);
}

void ULyudSaveSubsystem::NotifyWorldEnding(UWorld& World)
{
	// The next level's clock starts from zero again.
	ClockBase += World.GetTimeSeconds();
	Applied = nullptr;
	AppliedWorld.Reset();
}

void ULyudSaveSubsystem::NotifyWorldBeginPlay(UWorld& World)
{
	bTravelling = false;
	if (LyudWorld::IsFrontEnd(&World))
	{
		// the front end has its game mode by now: the project's default map and game mode are back for everything later
		LyudWorld::RestoreDefaults();
	}
	else
	{
		LyudWorld::EndFrontEnd();
	}
	if (bPendingNewGame)
	{
		bPendingNewGame = false;
		ClockBase = -World.GetTimeSeconds();
		OnNewGame.Broadcast();
	}
	if (Pending && MapOf(&World) == Pending->Map)
	{
		// the clock and the date at once: what is built in BeginPlay (plants, the sky, the weather) is built for the save's
		// day, not for the session's that was left and then again a tick later. ApplyPending sets both again with the rest.
		if (!FMath::IsFinite(Pending->GameTimeSeconds) || Pending->GameTimeSeconds < 0.0)
		{
			Pending->GameTimeSeconds = 0.0;
		}
		ClockBase = Pending->GameTimeSeconds - World.GetTimeSeconds();
		if (UGameCalendar* Calendar = World.GetSubsystem<UGameCalendar>())
		{
			if (Pending->ReadObject(TEXT("Calendar"), Calendar))
			{
				Calendar->ClampLoaded();
			}
		}
	}
	if (Pending)
	{
		// After every actor's BeginPlay, so loaded state is not overwritten by start-up defaults.
		World.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ULyudSaveSubsystem::ApplyPending, TWeakObjectPtr<UWorld>(&World)));
	}
}

bool ULyudSaveSubsystem::GetPendingPlayerLocation(const UWorld& World, FVector& Out) const
{
	if (!Pending || !Pending->bHasPlayer || Pending->PlayerTransform.ContainsNaN() || MapOf(&World) != Pending->Map)
	{
		return false;
	}
	Out = Pending->PlayerTransform.GetLocation();
	return true;
}

void ULyudSaveSubsystem::ApplyPending(TWeakObjectPtr<UWorld> WeakWorld)
{
	UWorld* World = WeakWorld.Get();
	ULyudSaveGame* Save = Pending;
	Pending = nullptr;
	if (!World || !Save)
	{
		return;
	}
	// the save's level is gone or renamed and the engine opened another one: nothing of the save belongs here
	if (MapOf(World) != Save->Map)
	{
		UE_LOG(LogTemp, Warning, TEXT("Save: \"%s\" is for %s, not for %s: not applied"), *Save->Title, *Save->Map, *MapOf(World));
		return;
	}
	// a corrupt or hand-edited slot must not feed NaN into the clock or the player
	if (!FMath::IsFinite(Save->GameTimeSeconds) || Save->GameTimeSeconds < 0.0)
	{
		Save->GameTimeSeconds = 0.0;
	}
	ClockBase = Save->GameTimeSeconds - World->GetTimeSeconds();
	Applied = Save;
	AppliedWorld = World;
	OnBeforeLoad.Broadcast(Save);

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (!Save->ControlRotation.ContainsNaN())
		{
			PC->SetControlRotation(Save->ControlRotation);
		}
		if (APawn* Pawn = PC->GetPawn(); Pawn && Save->bHasPlayer && !Save->PlayerTransform.ContainsNaN())
		{
			Pawn->SetActorTransform(Save->PlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	int32 Restored = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (!It->Implements<ULyudSaveable>() || LyudIsTransientSaveable(*It))
		{
			continue;
		}
		if (const FLyudSaveRecord* Record = Save->Actors.Find(It->GetFName()))
		{
			ULyudSaveGame::Restore(*It, *Record);
			ILyudSaveable::Execute_OnGameLoaded(*It);
			++Restored;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Save: loaded \"%s\", %d of %d actors restored, game time %.0f s"), *Save->Title, Restored, Save->Actors.Num(), Save->GameTimeSeconds);
	for (const TPair<FName, TWeakObjectPtr<UObject>>& Pair : SaveObjects)
	{
		UObject* Object = Pair.Value.Get();
		if (Object && Save->ReadObject(Pair.Key, Object) && Object->Implements<ULyudSaveable>())
		{
			ILyudSaveable::Execute_OnGameLoaded(Object);
		}
	}
	OnAfterLoad.Broadcast(Save);
}

// Console: lyud.Saves lists the slots, lyud.Save [title] saves to a new slot, lyud.Load [n] loads the n-th newest (0 = latest).
static FAutoConsoleCommandWithWorldAndArgs GLyudSavesCmd(TEXT("lyud.Saves"), TEXT("List save slots, newest first."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			const TArray<FLyudSlotInfo> Slots = Saves->GetSlots();
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				UE_LOG(LogTemp, Display, TEXT("Save %d: %s \"%s\" %s, game time %.0f s"), i, *Slots[i].Slot, *Slots[i].Title, *Slots[i].SavedAt.ToString(), Slots[i].GameTimeSeconds);
			}
			UE_LOG(LogTemp, Display, TEXT("Save: %d slots, game time now %.1f s"), Slots.Num(), Saves->GetGameTimeSeconds());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GLyudSaveCmd(TEXT("lyud.Save"), TEXT("lyud.Save [title]: save to a new slot."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			const FString Title = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : FDateTime::Now().ToString();
			UE_LOG(LogTemp, Display, TEXT("Save: wrote \"%s\" to %s"), *Title, *Saves->SaveToSlot(Title));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GLyudLoadCmd(TEXT("lyud.Load"), TEXT("lyud.Load [n]: load the n-th newest slot (0, the latest, by default)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			const TArray<FLyudSlotInfo> Slots = Saves->GetSlots();
			const int32 N = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			if (Slots.IsValidIndex(N))
			{
				Saves->LoadSlot(Slots[N].Slot);
			}
		}
	}));

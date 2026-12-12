#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/Interface.h"
#include "LyudSave.generated.h"

/**
 * Saving and loading the game in named slots (USaveGame + UGameplayStatics, so it works on every platform).
 *
 * What gets saved:
 *  - the game clock (ULyudSaveSubsystem::GetGameTimeSeconds), the level, the player's position and view;
 *  - every actor in the level that implements ILyudSaveable: its UPROPERTY(SaveGame) fields, keyed by actor name;
 *  - every object registered with RegisterSaveObject (subsystems, managers): its UPROPERTY(SaveGame) fields;
 *  - anything a system writes itself in OnBeforeSave (ULyudSaveGame::Records) and reads back in OnAfterLoad.
 * Loading reopens the saved level, then restores the above on the first tick after BeginPlay.
 */

USTRUCT()
struct FLyudSaveRecord
{
	GENERATED_BODY()

	/** UPROPERTY(SaveGame) fields as tagged properties: fields added or removed later load fine. */
	UPROPERTY()
	TArray<uint8> Data;
};

UINTERFACE(MinimalAPI, BlueprintType)
class ULyudSaveable : public UInterface
{
	GENERATED_BODY()
};

/** An actor (or registered object) whose UPROPERTY(SaveGame) fields go into the save. */
class LYUDMILOVSK_API ILyudSaveable
{
	GENERATED_BODY()

public:
	/** Just before the SaveGame fields are written: copy any runtime state into them. */
	UFUNCTION(BlueprintNativeEvent, Category = "Save")
	void OnGameSaving();
	virtual void OnGameSaving_Implementation() {}

	/** The SaveGame fields have just been restored: make the world match them (snap, no animation). */
	UFUNCTION(BlueprintNativeEvent, Category = "Save")
	void OnGameLoaded();
	virtual void OnGameLoaded_Implementation() {}
};

UCLASS()
class LYUDMILOVSK_API ULyudSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 Version = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FDateTime SavedAt;

	/** Long package name of the level, without the PIE prefix, e.g. /Game/Scene01/Lvl_Scene01. */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString Map;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	double GameTimeSeconds = 0.0;

	UPROPERTY()
	bool bHasPlayer = false;

	UPROPERTY()
	FTransform PlayerTransform;

	UPROPERTY()
	FRotator ControlRotation = FRotator::ZeroRotator;

	/** ILyudSaveable actors of the level, by actor name. */
	UPROPERTY()
	TMap<FName, FLyudSaveRecord> Actors;

	/** Objects registered with RegisterSaveObject and free-form records written in OnBeforeSave, by key. */
	UPROPERTY()
	TMap<FName, FLyudSaveRecord> Records;

	/** Writes Object's UPROPERTY(SaveGame) fields into Records[Key]. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void WriteObject(FName Key, UObject* Object);

	/** Restores Object's UPROPERTY(SaveGame) fields from Records[Key]; false if the save has no such record. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool ReadObject(FName Key, UObject* Object) const;

	static void Store(UObject* Object, FLyudSaveRecord& Out);
	static void Restore(UObject* Object, const FLyudSaveRecord& In);
};

/** One slot as the menu lists it. */
USTRUCT(BlueprintType)
struct FLyudSlotInfo
{
	GENERATED_BODY()

	/** The UGameplayStatics slot name. */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString Slot;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FDateTime SavedAt;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	double GameTimeSeconds = 0.0;
};

/** The list of slots, itself a save slot: not every platform can enumerate save files. */
UCLASS()
class LYUDMILOVSK_API ULyudSlotIndex : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FLyudSlotInfo> Slots;

	UPROPERTY()
	int32 NextId = 1;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FLyudSaveEvent, ULyudSaveGame* /*Save*/);

UCLASS()
class LYUDMILOVSK_API ULyudSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULyudSaveSubsystem* Get(const UObject* WorldContext);

	/** Before the first map opens: with saves on disk, may switch the start-up front end on (World/LyudFrontEnd.h). */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Seconds of play since the new game began: runs while the game is unpaused, saved and restored with the slot. */
	UFUNCTION(BlueprintPure, Category = "Save")
	double GetGameTimeSeconds() const;

	/** Slots, newest first. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	TArray<FLyudSlotInfo> GetSlots() const;

	/** Saves the current game. Empty Slot makes a new slot; an existing one is overwritten. Returns the slot, empty on failure. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	FString SaveToSlot(const FString& Title, const FString& Slot = TEXT(""));

	/** Reopens the slot's level and restores the slot into it. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool LoadSlot(const FString& Slot);

	UFUNCTION(BlueprintCallable, Category = "Save")
	void DeleteSlot(const FString& Slot);

	/** Reopens the current level fresh, with the clock at zero (from the start-up front end: opens the town). */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void NewGame();

	/** Registers a non-actor object (a subsystem, a manager) whose UPROPERTY(SaveGame) fields are saved under Key. */
	void RegisterSaveObject(FName Key, UObject* Object);
	void UnregisterSaveObject(FName Key);

	/** Before OnBeforeSave: where the player stands in the save when the pawn is not the hero himself (a bird he flies:
	 *  the hero's body). OnBeforeSave's listeners may still move him on from there (aboard a cable car: to its station),
	 *  whatever order they were added in. */
	FLyudSaveEvent OnPlacePlayer;

	/** Before a save is written; systems may add their own records to it. */
	FLyudSaveEvent OnBeforeSave;

	/** A save is about to be restored into the world (before any actor or object is read). Objects that outlive the level
	 *  (game instance subsystems) start over here: a field their record lacks (a save made before it existed) is then the
	 *  new game's, not the one of the game played before this load. */
	FSimpleMulticastDelegate OnBeforeLoad;

	/** After a save has been restored into the world. */
	FLyudSaveEvent OnAfterLoad;

	/** A New Game's level has begun play (systems that outlive levels start over). */
	FSimpleMulticastDelegate OnNewGame;

	/** Called by the menu subsystem: the world has begun play / is going away. */
	void NotifyWorldBeginPlay(UWorld& World);
	void NotifyWorldEnding(UWorld& World);

	/** The start-up main menu is shown once per run, not after every level reload. */
	bool bMainMenuShown = false;

	/** A level reload for a load or a new game is under way. */
	bool IsTravelling() const { return bTravelling; }

	/** A Continue or Load into this world that has not been applied yet: where its player will stand (ULyudStartupQueue builds
	 *  near there first). False when no save is pending for World's map or it has no player. */
	bool GetPendingPlayerLocation(const UWorld& World, FVector& Out) const;

	/** The save last restored into World (null after a new game, or in another world): for what is built after the load
	 *  was applied (a forest of the yards, put up once the townsfolk live) to read its own record from. */
	const ULyudSaveGame* GetAppliedSave(const UWorld* World) const { return World && AppliedWorld.Get() == World ? Applied.Get() : nullptr; }

private:
	ULyudSlotIndex* LoadIndex() const;
	void SaveIndex(ULyudSlotIndex* Index) const;
	void ApplyPending(TWeakObjectPtr<UWorld> World);
	/** The level of a load or a new game did not open: the old world plays on, so saving, loading and the menu come back. */
	void OnTravelFailed(UWorld* World, ETravelFailure::Type FailureType, const FString& Reason);
	static FString MapOf(const UWorld* World);

	UPROPERTY()
	TObjectPtr<ULyudSaveGame> Pending;

	/** The save ApplyPending restored, and into which world (GetAppliedSave). */
	UPROPERTY()
	TObjectPtr<ULyudSaveGame> Applied;
	TWeakObjectPtr<UWorld> AppliedWorld;

	UPROPERTY()
	TMap<FName, TWeakObjectPtr<UObject>> SaveObjects;

	/** Game time accumulated before the current world, minus anything a load subtracted. */
	double ClockBase = 0.0;
	bool bPendingNewGame = false;
	bool bTravelling = false;
};

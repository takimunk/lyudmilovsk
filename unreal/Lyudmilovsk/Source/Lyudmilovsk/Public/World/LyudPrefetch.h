#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudPrefetch.generated.h"

/**
 * Loads assets in the background before the game needs them. A LoadObject of an asset not yet in memory stops the
 * game thread until its package is read (FlushAsyncLoading): people, cats, dogs and bird species coming into view did
 * that dozens of times in the first minutes of play, each a visible hitch. Callers ask Ready() each frame and spawn
 * the body only once it says yes; the load meanwhile runs off the game thread. What was loaded is held until the
 * world ends (it would be collected before it is used otherwise), except a body's folder (FolderReady bLetGo) nobody
 * asked for in lyud.Prefetch.ForgetFolderMinutes (a bird species or a breed left behind: its bodies hold what they use).
 * lyud.Prefetch 0 always answers yes (the old synchronous loads, A/B).
 */
UCLASS()
class LYUDMILOVSK_API ULyudPrefetch : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	/** True when the object (full path, /Game/X/SK_X.SK_X) is in memory or doesn't exist; otherwise starts loading its
	 *  package in the background (once) and returns false. bLetGo: a body's model that its body holds once made (Release):
	 *  if no body is made (the person went out of reach while it loaded), it is let go after lyud.People.BodyAssetSeconds
	 *  without a Ready, and past lyud.People.BodyAssetCache such models the least recently asked go first. */
	static bool Ready(const UObject* WorldContext, const FString& ObjectPath, bool bLetGo = false);
	/** Ready() for every asset in a content folder and its subfolders whose name doesn't contain Skip. bLetGo: the folder
	 *  is a body's set that its bodies hold themselves once made (a bird species, a breed), so it may be let go after
	 *  lyud.Prefetch.ForgetFolderMinutes without a FolderReady; a folder anyone asked for without bLetGo stays held. */
	static bool FolderReady(const UObject* WorldContext, const FString& Folder, const TCHAR* Skip = nullptr, bool bLetGo = false);

	/** Lets go of a loaded object once its user holds it itself (a body with its mesh): the garbage collector frees it
	 *  after that user goes. For the one-off assets (a townsperson's own look), not the shared ones. */
	static void Release(const UObject* WorldContext, const FString& ObjectPath);
	/** Lets go of everything FolderReady(Folder, Skip) held (the flight home's set after the flight, ULyudSpaceflightSubsystem):
	 *  the garbage collector frees what nothing else uses; a later FolderReady loads it again. */
	static void ReleaseFolder(const UObject* WorldContext, const FString& Folder, const TCHAR* Skip = nullptr);

	int32 NumLoading() const { return Loading.Num(); }

private:
	bool ReadyPackage(FName Package, const FString& ObjectPath);
	/** Lets go of the folders no FolderReady asked for in a while (looked at every 30 s at most). */
	void ForgetOldFolders(double Now);
	/** Lets go of the bLetGo models no Ready asked for in a while, and of the oldest past the cap (every 2 s at most). */
	void ForgetOldModels(double Now);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Held;

	TSet<FName> Loading;
	TSet<FName> Missing;
	/** Packages asked for one by one (Ready): held until the world ends or Release, whatever folder they are also in. */
	TSet<FName> Singles;
	struct FFolder
	{
		TArray<FString> Paths;     // object paths, from the asset registry
		TArray<FName> Packages;    // their packages, made once
		bool bReady = false;       // everything was there once: held since, so no more checks
		double AskedAt = 0.0;      // FPlatformTime::Seconds() of the last FolderReady for it
		bool bKeep = false;        // someone asked without bLetGo: held until the world ends
	};
	TMap<FString, FFolder> Folders;
	double SweptAt = 0.0;
	/** Packages asked for with Ready(bLetGo) and not released yet: their object path and the last time asked. */
	struct FLetGo
	{
		FString Path;
		double AskedAt = 0.0;
	};
	TMap<FName, FLetGo> LetGo;
	double ModelsSweptAt = 0.0;
	/** Released while still loading: not held when the load arrives (else held until the world ends). */
	TSet<FName> DropOnArrival;
};

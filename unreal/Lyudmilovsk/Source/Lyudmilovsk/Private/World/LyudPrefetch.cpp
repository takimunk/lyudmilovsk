#include "World/LyudPrefetch.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"

static TAutoConsoleVariable<int32> CVarPrefetch(TEXT("lyud.Prefetch"), 1,
	TEXT("1: people, animals and birds load their bodies in the background before they show (no hitches); 0: load them on the spot."));

static TAutoConsoleVariable<float> CVarPrefetchForgetFolder(TEXT("lyud.Prefetch.ForgetFolderMinutes"), 10.f,
	TEXT("A prefetched body folder (a bird species, an animal breed) nobody asked for in this many minutes is let go: the ")
	TEXT("garbage collector frees what no body holds, and the next body loads it in the background again. 0: held until the world ends (old)."));

// a body's model asked for with Ready(bLetGo) (a townsperson's own look, a rider's, a guest's) is held until its body is
// made and holds it (Release). A person who went out of reach while it loaded never got the body, and their model was
// held to the end of the world: over an evening's walk, a share of the ~900 residents' own meshes (docs/perfhunt/
// memory_bodies_1222.md). Those no one asked for again are let go; the ones still asked for (a body waiting) never are.
static TAutoConsoleVariable<int32> CVarBodyAssetCache(TEXT("lyud.People.BodyAssetCache"), 32,
	TEXT("Body models (a townsperson's own look) loaded for a body that wasn't made yet, held at most: past it the least ")
	TEXT("recently asked for (not in the last 2 s) are let go. 0: held until the world ends (old)."));
static TAutoConsoleVariable<float> CVarBodyAssetSeconds(TEXT("lyud.People.BodyAssetSeconds"), 30.f,
	TEXT("A body model loaded for a body that wasn't made is let go after this many seconds without being asked for ")
	TEXT("again (its person went out of reach; coming back, it loads again in the background). 0: only the cap (lyud.People.BodyAssetCache)."));

bool ULyudPrefetch::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void ULyudPrefetch::Deinitialize()
{
	Held.Reset();
	Loading.Reset();
	Missing.Reset();
	Singles.Reset();
	Folders.Reset();
	LetGo.Reset();
	DropOnArrival.Reset();
	Super::Deinitialize();
}

bool ULyudPrefetch::Ready(const UObject* WorldContext, const FString& ObjectPath, bool bLetGo)
{
	if (CVarPrefetch.GetValueOnGameThread() == 0)
	{
		return true;
	}
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	ULyudPrefetch* Self = World ? World->GetSubsystem<ULyudPrefetch>() : nullptr;
	if (!Self)
	{
		return true;
	}
	const FName Package(FPackageName::ObjectPathToPackageName(ObjectPath));
	if (CVarBodyAssetCache.GetValueOnGameThread() > 0)
	{
		const double Now = FPlatformTime::Seconds();
		if (!bLetGo)
		{
			Self->LetGo.Remove(Package);       // somebody wants it held: held as before
		}
		else if (FLetGo* Entry = Self->LetGo.Find(Package))
		{
			Entry->AskedAt = Now;
		}
		else if (!Self->Singles.Contains(Package))
		{
			Self->LetGo.Add(Package, FLetGo{ ObjectPath, Now });
		}
		Self->ForgetOldModels(Now);
	}
	Self->Singles.Add(Package);
	Self->DropOnArrival.Remove(Package);
	return Self->ReadyPackage(Package, ObjectPath);
}

bool ULyudPrefetch::ReadyPackage(FName Package, const FString& ObjectPath)
{
	if (Missing.Contains(Package))
	{
		return true;
	}
	if (Loading.Contains(Package))
	{
		return false;
	}
	if (FindObject<UObject>(nullptr, *ObjectPath))
	{
		return true;
	}
	Loading.Add(Package);
	TWeakObjectPtr<ULyudPrefetch> Weak(this);
	LoadPackageAsync(Package.ToString(), FLoadPackageAsyncDelegate::CreateLambda(
		[Weak, ObjectPath](const FName& Name, UPackage* Loaded, EAsyncLoadingResult::Type Result)
		{
			ULyudPrefetch* Self = Weak.Get();
			if (!Self)
			{
				return;
			}
			Self->Loading.Remove(Name);
			// let go of while it loaded (Release): nobody waits for it any more
			const bool bDrop = Self->DropOnArrival.Remove(Name) > 0;
			UObject* Asset = Loaded && Result == EAsyncLoadingResult::Succeeded ? FindObject<UObject>(nullptr, *ObjectPath) : nullptr;
			if (Asset)
			{
				if (!bDrop)
				{
					Self->Held.Add(Asset);   // or the garbage collector takes it back before the body is made
				}
			}
			else
			{
				Self->Missing.Add(Name);
			}
		}));
	return false;
}

void ULyudPrefetch::Release(const UObject* WorldContext, const FString& ObjectPath)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	ULyudPrefetch* Self = World ? World->GetSubsystem<ULyudPrefetch>() : nullptr;
	if (!Self)
	{
		return;
	}
	const FName Package(FPackageName::ObjectPathToPackageName(ObjectPath));
	Self->LetGo.Remove(Package);
	if (Self->Loading.Contains(Package))
	{
		// still loading: not held when it arrives (it was, to the end of the world)
		Self->DropOnArrival.Add(Package);
		Self->Singles.Remove(Package);
	}
	if (UObject* Asset = FindObject<UObject>(nullptr, *ObjectPath))
	{
		Self->Held.RemoveSwap(Asset, EAllowShrinking::No);
		Self->Singles.Remove(Package);
	}
}

void ULyudPrefetch::ForgetOldModels(double Now)
{
	if (LetGo.IsEmpty() || Now - ModelsSweptAt < 2.0)
	{
		return;
	}
	ModelsSweptAt = Now;
	const int32 Cap = FMath::Max(0, CVarBodyAssetCache.GetValueOnGameThread());
	const double MaxAge = FMath::Max(0.f, CVarBodyAssetSeconds.GetValueOnGameThread());
	// the loaded ones, the least recently asked for first (one still loading is looked at once it is in)
	TArray<TPair<double, FName>, TInlineAllocator<64>> Order;
	for (const TPair<FName, FLetGo>& E : LetGo)
	{
		if (!Loading.Contains(E.Key))
		{
			Order.Emplace(E.Value.AskedAt, E.Key);
		}
	}
	Order.Sort([](const TPair<double, FName>& A, const TPair<double, FName>& B) { return A.Key < B.Key; });
	int32 Over = LetGo.Num() - Cap;
	int32 Gone = 0;
	for (const TPair<double, FName>& O : Order)
	{
		const double Age = Now - O.Key;
		// not asked for in a while (nobody waits for its body), or past the cap and not asked for this moment (a body
		// waiting asks every frame it is wanted: never let go under it)
		const bool bStale = MaxAge > 0.0 && Age > MaxAge;
		const bool bOver = Over > 0 && Age > 2.0;
		if (!bStale && !bOver)
		{
			break;      // the rest were asked for later still
		}
		if (const FLetGo* Entry = LetGo.Find(O.Value))
		{
			if (UObject* Asset = FindObject<UObject>(nullptr, *Entry->Path))
			{
				Held.RemoveSwap(Asset, EAllowShrinking::No);
			}
		}
		Singles.Remove(O.Value);
		LetGo.Remove(O.Value);
		Over--;
		Gone++;
	}
	if (Gone > 0)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Prefetch: let go of %d body models with no body (%d still held for one)"), Gone, LetGo.Num());
	}
}

void ULyudPrefetch::ReleaseFolder(const UObject* WorldContext, const FString& Folder, const TCHAR* Skip)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	ULyudPrefetch* Self = World ? World->GetSubsystem<ULyudPrefetch>() : nullptr;
	const FString Key = Skip ? Folder + TEXT("|") + Skip : Folder;
	const FFolder* Entry = Self ? Self->Folders.Find(Key) : nullptr;
	if (!Entry)
	{
		return;
	}
	for (const FString& Path : Entry->Paths)
	{
		if (UObject* Asset = FindObject<UObject>(nullptr, *Path))
		{
			Self->Held.RemoveSwap(Asset, EAllowShrinking::No);
		}
	}
	Self->Folders.Remove(Key);
}

bool ULyudPrefetch::FolderReady(const UObject* WorldContext, const FString& Folder, const TCHAR* Skip, bool bLetGo)
{
	if (CVarPrefetch.GetValueOnGameThread() == 0)
	{
		return true;
	}
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	ULyudPrefetch* Self = World ? World->GetSubsystem<ULyudPrefetch>() : nullptr;
	if (!Self)
	{
		return true;
	}
	const double Now = FPlatformTime::Seconds();
	Self->ForgetOldFolders(Now);
	const FString Key = Skip ? Folder + TEXT("|") + Skip : Folder;
	FFolder* Entry = Self->Folders.Find(Key);
	if (!Entry)
	{
		Entry = &Self->Folders.Add(Key);
		TArray<FAssetData> Assets;
		if (IAssetRegistry* Registry = IAssetRegistry::Get())
		{
			Registry->GetAssetsByPath(FName(Folder), Assets, true);
			// an uncooked -game (bench, soak, offscreen tests) may ask before the registry's background scan reached the
			// folder: scan it once, so the prefetch isn't silently empty there
			if (Assets.IsEmpty() && !GIsEditor && !FPlatformProperties::RequiresCookedData())
			{
				Registry->ScanPathsSynchronous({ Folder });
				Registry->GetAssetsByPath(FName(Folder), Assets, true);
			}
			UE_LOG(LogTemp, Log, TEXT("Prefetch: %s has %d assets"), *Folder, Assets.Num());
		}
		for (const FAssetData& A : Assets)
		{
			if (!Skip || !A.AssetName.ToString().Contains(Skip))
			{
				Entry->Paths.Add(A.GetObjectPathString());
				Entry->Packages.Add(A.PackageName);
			}
		}
	}
	Entry->AskedAt = Now;
	Entry->bKeep |= !bLetGo;
	if (Entry->bReady)
	{
		return true;
	}
	bool bAll = true;
	for (int32 I = 0; I < Entry->Paths.Num(); ++I)
	{
		bAll &= Self->ReadyPackage(Entry->Packages[I], Entry->Paths[I]);
	}
	if (bAll)
	{
		// hold what someone else had loaded too, so the answer stays true (a GC would take it otherwise)
		for (const FString& P : Entry->Paths)
		{
			if (UObject* Asset = FindObject<UObject>(nullptr, *P))
			{
				Self->Held.AddUnique(Asset);
			}
		}
		Entry->bReady = true;
	}
	return bAll;
}

void ULyudPrefetch::ForgetOldFolders(double Now)
{
	// every bird species and animal breed the player ever came near stayed loaded to the end (meshes, clips, coats, calls;
	// docs/perfhunt/plants.md PL-17). A folder FolderReady hasn't been asked for in a while has no body waiting on it: the
	// bodies made from it hold their own mesh, clips and materials (ABirdActor, AAnimalActor load them all when made)
	const float Minutes = CVarPrefetchForgetFolder.GetValueOnGameThread();
	if (Minutes <= 0.f || Now - SweptAt < 30.0)
	{
		return;
	}
	SweptAt = Now;
	TArray<FString> Old;
	for (const TPair<FString, FFolder>& F : Folders)
	{
		if (F.Value.bReady && !F.Value.bKeep && Now - F.Value.AskedAt > Minutes * 60.0)
		{
			Old.Add(F.Key);
		}
	}
	if (Old.IsEmpty())
	{
		return;
	}
	// what a folder still kept (a species' calls inside its body's folder) or a single Ready holds stays held
	TSet<FString> Kept;
	for (const TPair<FString, FFolder>& F : Folders)
	{
		if (!Old.Contains(F.Key))
		{
			Kept.Append(F.Value.Paths);
		}
	}
	for (const FString& Key : Old)
	{
		const FFolder& Entry = Folders[Key];
		for (int32 I = 0; I < Entry.Paths.Num(); ++I)
		{
			if (Kept.Contains(Entry.Paths[I]) || Singles.Contains(Entry.Packages[I]))
			{
				continue;
			}
			if (UObject* Asset = FindObject<UObject>(nullptr, *Entry.Paths[I]))
			{
				Held.RemoveSwap(Asset, EAllowShrinking::No);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("Prefetch: let go of %s (not asked for in %.0f min)"), *Key, Minutes);
		Folders.Remove(Key);
	}
}

#include "LyudJsonCache.h"

#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace LyudJsonCacheImpl
{
	struct FEntry
	{
		TSharedPtr<FJsonObject> Root;
		LyudJsonCache::EResult Result = LyudJsonCache::EResult::NoFile;
		FDateTime Stamp;
		int64 Size = -1;
		int32 IdleChecks = 0;     // idle checks (DropIdle) passed since the last Get: let go of at IdleChecksToDrop
	};

	/** A DOM nobody has asked for in six checks ten seconds apart (a minute of play) is let go of: the readers are BeginPlay's,
	 *  a late one parses it again. Counted in checks, not clock time, so a long map load (no ticks) drops nothing. */
	constexpr int32 IdleChecksToDrop = 6;
	constexpr float CheckEvery = 10.f;

	FCriticalSection& Lock()
	{
		static FCriticalSection L;
		return L;
	}

	TMap<FString, FEntry>& Entries()
	{
		static TMap<FString, FEntry> E;
		return E;
	}

	/** Set while the idle check is on the core ticker (it takes itself off once the cache is empty). Under Lock. */
	bool& Checking()
	{
		static bool B = false;
		return B;
	}

	/** The core ticker's check: drops the entries not asked for in IdleChecksToDrop checks; stays on while any is left. */
	bool DropIdle(float /*Dt*/)
	{
		FScopeLock Guard(&Lock());
		for (auto It = Entries().CreateIterator(); It; ++It)
		{
			if (++It.Value().IdleChecks >= IdleChecksToDrop)
			{
				It.RemoveCurrent();
			}
		}
		Checking() = Entries().Num() > 0;
		return Checking();
	}
}

namespace LyudJsonCache
{
	TSharedPtr<FJsonObject> Get(const FString& ContentRelative, EResult* OutResult)
	{
		using namespace LyudJsonCacheImpl;
		const FString Path = FPaths::ProjectContentDir() / ContentRelative;
		IFileManager& Files = IFileManager::Get();
		const FDateTime Stamp = Files.GetTimeStamp(*Path);
		const int64 Size = Files.FileSize(*Path);

		FScopeLock Guard(&Lock());
		FEntry* E = Entries().Find(ContentRelative);
		if (!E || E->Stamp != Stamp || E->Size != Size)
		{
			FEntry Fresh;
			Fresh.Stamp = Stamp;
			Fresh.Size = Size;
			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *Path))
			{
				Fresh.Result = EResult::NoFile;
			}
			else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Fresh.Root) || !Fresh.Root.IsValid())
			{
				Fresh.Root.Reset();
				Fresh.Result = EResult::BadJson;
			}
			else
			{
				Fresh.Result = EResult::Ok;
			}
			E = &Entries().Add(ContentRelative, MoveTemp(Fresh));
		}
		E->IdleChecks = 0;
		if (!Checking())
		{
			Checking() = true;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&LyudJsonCacheImpl::DropIdle), LyudJsonCacheImpl::CheckEvery);
		}
		if (OutResult)
		{
			*OutResult = E->Result;
		}
		return E->Root;
	}

	void Invalidate()
	{
		using namespace LyudJsonCacheImpl;
		FScopeLock Guard(&Lock());
		Entries().Reset();
	}
}

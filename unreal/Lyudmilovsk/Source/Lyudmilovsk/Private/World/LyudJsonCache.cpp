#include "LyudJsonCache.h"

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
	};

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

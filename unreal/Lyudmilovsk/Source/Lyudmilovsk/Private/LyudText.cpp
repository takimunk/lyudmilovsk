#include "LyudText.h"

#include "Engine/Texture2D.h"
#include "Sound/SoundBase.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Tasks/Task.h"
#include "Misc/ScopeLock.h"
#include "World/LyudPrefetch.h"

#include <atomic>

static TAutoConsoleVariable<FString> CVarLanguage(
	TEXT("lyud.Language"), TEXT("ru"),
	TEXT("Language of the game's words and of the textures that carry words: ru, en, or any strings_<lang>.json in Content/Localization."));

namespace
{
	/** The tiny subset of JSON the string tables use: one flat object of string values. Pure: also runs on workers. */
	TMap<FString, FString> ParseFlat(const FString& Json)
	{
		TMap<FString, FString> Out;
		int32 I = 0;
		const int32 N = Json.Len();
		auto ReadString = [&](FString& S) -> bool
		{
			while (I < N && Json[I] != TEXT('"')) { ++I; }
			if (I >= N) { return false; }
			++I;
			S.Reset();
			while (I < N && Json[I] != TEXT('"'))
			{
				TCHAR C = Json[I++];
				if (C == TEXT('\\') && I < N)
				{
					const TCHAR E = Json[I++];
					switch (E)
					{
					case TEXT('n'): C = TEXT('\n'); break;
					case TEXT('t'): C = TEXT('\t'); break;
					case TEXT('u'):
					{
						C = (TCHAR)FCString::Strtoi(*Json.Mid(I, 4), nullptr, 16);
						I += 4;
						break;
					}
					default: C = E; break;
					}
				}
				S.AppendChar(C);
			}
			++I;
			return true;
		};
		while (I < N)
		{
			FString Key, Value;
			if (!ReadString(Key))
			{
				break;
			}
			while (I < N && Json[I] != TEXT(':')) { ++I; }
			if (!ReadString(Value))
			{
				break;
			}
			Out.Add(Key, Value);
		}
		return Out;
	}

	/**
	 * One language's table being read, on a worker or (if nobody started one) on the game thread. The job owns everything it
	 * touches: the worker writes only into it, and the game thread reads it only after the task has completed (docs/startup.md
	 * finding 5). Signature lists every file the table is made of with its size and time: a re-check at level start (Reload) whose
	 * files have not changed keeps the parsed table instead of parsing 3.5 MB again.
	 */
	struct FTableJob
	{
		// in
		FString Dir;              // Content/Localization, resolved on the game thread
		FString Lang;
		FString PrevSignature;    // empty: parse whatever the files say
		// out
		FString Signature;
		bool bUnchanged = false;  // the files match PrevSignature: Table is empty and the cached table stays
		TMap<FString, FString> Table;
		int32 Files = 0;
		double Ms = 0.0;
	};

	void RunTableJob(FTableJob& Job)
	{
		const double T0 = FPlatformTime::Seconds();
		IFileManager& FM = IFileManager::Get();
		const FString File = FString::Printf(TEXT("strings_%s.json"), *Job.Lang);
		// generated tables (the townsfolk's names and roles, tools/town/town_life.py) live in subfolders and are merged in
		TArray<FString> Subs;
		FM.FindFiles(Subs, *(Job.Dir / TEXT("*")), false, true);
		TArray<FString> Paths;
		Paths.Add(Job.Dir / File);
		for (const FString& Sub : Subs)
		{
			Paths.Add(Job.Dir / Sub / File);
		}
		for (const FString& Path : Paths)
		{
			const FFileStatData Stat = FM.GetStatData(*Path);
			if (Stat.bIsValid && !Stat.bIsDirectory)
			{
				Job.Signature += FString::Printf(TEXT("%s|%lld|%lld;"), *Path, Stat.FileSize, Stat.ModificationTime.GetTicks());
			}
		}
		if (!Job.PrevSignature.IsEmpty() && Job.Signature == Job.PrevSignature)
		{
			Job.bUnchanged = true;
			Job.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
			return;
		}
		// same reads and merge order as before: the main table first, then each subfolder's; hand-written keys win
		FString Text;
		if (FFileHelper::LoadFileToString(Text, *Paths[0]))
		{
			++Job.Files;
		}
		Job.Table = ParseFlat(Text);
		for (int32 P = 1; P < Paths.Num(); ++P)
		{
			FString More;
			if (FFileHelper::LoadFileToString(More, *Paths[P]))
			{
				++Job.Files;
				for (const TPair<FString, FString>& KV : ParseFlat(More))
				{
					if (!Job.Table.Contains(KV.Key))
					{
						Job.Table.Add(KV.Key, KV.Value);
					}
				}
			}
		}
		Job.Table.Shrink();     // ~32k keys added one by one: the slack the growth left goes (kept for the run)
		Job.Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
	}

	struct FCachedTable
	{
		FString Signature;
		TMap<FString, FString> Table;
	};
	struct FPendingTable
	{
		UE::Tasks::FTask Task;
		TSharedPtr<FTableJob, ESPMode::ThreadSafe> Job;
	};

	/** Game thread only, both (as the one table map was): the finished tables by language, and the ones still on a worker. */
	TMap<FString, FCachedTable>& Tables()
	{
		static TMap<FString, FCachedTable> T;
		return T;
	}
	TMap<FString, FPendingTable>& PendingTables()
	{
		static TMap<FString, FPendingTable> P;
		return P;
	}

	FString LocalizationDir()
	{
		return FPaths::ProjectContentDir() / TEXT("Localization");
	}

	/** Starts reading Lang on a worker unless it is already being read; PrevSignature non-empty: re-check a cached table. */
	void StartTableJob(const FString& Lang, const FString& PrevSignature)
	{
		if (PendingTables().Contains(Lang))
		{
			return;
		}
		TSharedPtr<FTableJob, ESPMode::ThreadSafe> Job = MakeShared<FTableJob, ESPMode::ThreadSafe>();
		Job->Dir = LocalizationDir();
		Job->Lang = Lang;
		Job->PrevSignature = PrevSignature;
		FPendingTable& Pending = PendingTables().Add(Lang);
		Pending.Job = Job;
		Pending.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job]() { RunTableJob(*Job); });
	}

	const TMap<FString, FString>& TextTable(const FString& Lang)
	{
		// a read started earlier (at engine init, a level start or a language change): take it, waiting if the worker is not done.
		// A pending re-check is taken before the cached table is used, so an edited file shows from the first Get, as before.
		if (FPendingTable* Pending = PendingTables().Find(Lang))
		{
			if (!Pending->Task.IsCompleted())
			{
				const double T0 = FPlatformTime::Seconds();
				Pending->Task.Wait();
				UE_LOG(LogTemp, Display, TEXT("LyudText: waited %.1f ms for the %s table"), (FPlatformTime::Seconds() - T0) * 1000.0, *Lang);
			}
			TSharedPtr<FTableJob, ESPMode::ThreadSafe> Job = MoveTemp(Pending->Job);
			PendingTables().Remove(Lang);
			FCachedTable& Cached = Tables().FindOrAdd(Lang);
			if (Job.IsValid() && Job->bUnchanged)
			{
				UE_LOG(LogTemp, Verbose, TEXT("LyudText: %s table unchanged on disk (checked on a worker in %.1f ms)"), *Lang, Job->Ms);
			}
			else if (Job.IsValid())
			{
				UE_LOG(LogTemp, Display, TEXT("LyudText: %s table parsed on a worker in %.0f ms, %d files, %d keys"), *Lang, Job->Ms, Job->Files,
					Job->Table.Num());
				Cached.Signature = MoveTemp(Job->Signature);
				Cached.Table = MoveTemp(Job->Table);
			}
			return Cached.Table;
		}
		if (const FCachedTable* Cached = Tables().Find(Lang))
		{
			return Cached->Table;
		}
		// nobody asked for it ahead (a language set from the console): read it here, as before
		FTableJob Job;
		Job.Dir = LocalizationDir();
		Job.Lang = Lang;
		RunTableJob(Job);
		UE_LOG(LogTemp, Display, TEXT("LyudText: %s table parsed on the game thread in %.0f ms, %d files, %d keys"), *Lang, Job.Ms, Job.Files,
			Job.Table.Num());
		FCachedTable& Out = Tables().Add(Lang);
		Out.Signature = MoveTemp(Job.Signature);
		Out.Table = MoveTemp(Job.Table);
		return Out.Table;
	}
}

namespace
{
	/**
	 * The current language as an immutable, never-freed string: Language() is called every frame by the HUD and screens and may be
	 * read off the game thread, so a cvar change swaps an atomic pointer to an interned copy instead of rewriting a shared string.
	 */
	std::atomic<const FString*> GLanguage{ nullptr };

	const FString* InternLanguage(const FString& Raw)
	{
		static FCriticalSection Lock;
		static TArray<const FString*> Interned;   // leaked on purpose: readers may hold a reference
		// lower case: the language names loose files (strings_<lang>.json, lipsync_<lang>.json), and "EN" from an ini or a
		// command line finds them on the Mac's disk but not on Linux, Android or iOS
		const FString Trimmed = Raw.TrimStartAndEnd().ToLower();
		const FString L = Trimmed.IsEmpty() ? FString(TEXT("ru")) : Trimmed;
		FScopeLock Guard(&Lock);
		for (const FString* S : Interned)
		{
			if (S->Equals(L, ESearchCase::CaseSensitive))
			{
				return S;
			}
		}
		const FString* S = new FString(L);
		Interned.Add(S);
		return S;
	}

	void RefreshLanguage(IConsoleVariable* Var)
	{
		GLanguage.store(InternLanguage(Var ? Var->GetString() : FString()));
	}

	/** Paths LoadObject already failed for: a missing label or voice is not looked up on disk again (cleared by Reload). */
	TSet<FString>& Missing()
	{
		static TSet<FString> M;
		return M;
	}

	/** PathOf(lang) in the current language, else in Russian (tried once: not again when the language is Russian). */
	template <typename T, typename FPathOf>
	T* LoadLocalized(FPathOf PathOf)
	{
		const FString Lang = LyudText::Language();
		const bool bGameThread = IsInGameThread();
		const FString Langs[2] = { Lang, FString(TEXT("ru")) };
		const int32 Tries = Lang == TEXT("ru") ? 1 : 2;
		for (int32 I = 0; I < Tries; ++I)
		{
			const FString Path = PathOf(Langs[I]);
			if (bGameThread && Missing().Contains(Path))
			{
				continue;
			}
			if (T* Obj = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				return Obj;
			}
			if (bGameThread)
			{
				Missing().Add(Path);
			}
		}
		return nullptr;
	}
}

namespace LyudText
{
	const FString& Language()
	{
		static const bool bBound = []
		{
			IConsoleVariable* Var = CVarLanguage.AsVariable();
			RefreshLanguage(Var);
			Var->OnChangedDelegate().AddStatic(&RefreshLanguage);
			return true;
		}();
		(void)bBound;
		return *GLanguage.load();
	}

	void Prefetch()
	{
		if (!IsInGameThread())
		{
			return;
		}
		// the current language and Russian, its fallback for a key it lacks
		const FString Lang = Language();
		const FString Langs[2] = { Lang, FString(TEXT("ru")) };
		for (int32 I = 0; I < (Lang == TEXT("ru") ? 1 : 2); ++I)
		{
			if (!Tables().Contains(Langs[I]))
			{
				StartTableJob(Langs[I], FString());
			}
		}
	}

	void Reload()
	{
		Missing().Reset();
		// a table of a language left behind by a switch (neither the current one nor Russian, the fallback) goes: ~8 MB
		// each; switching back reads it again, as a first switch does
		{
			const FString Lang = Language();
			for (auto It = Tables().CreateIterator(); It; ++It)
			{
				if (It.Key() != Lang && It.Key() != TEXT("ru"))
				{
					It.RemoveCurrent();
				}
			}
		}
		// every table already read is re-checked on a worker (re-parsed only if one of its files changed); one still being read
		// stays as it is. Language switches keep working: the new language is not cached, so Prefetch starts it.
		for (const TPair<FString, FCachedTable>& KV : Tables())
		{
			StartTableJob(KV.Key, KV.Value.Signature.IsEmpty() ? FString(TEXT("-")) : KV.Value.Signature);
		}
		Prefetch();
	}

	FText Get(const FString& Key, const TArray<FStringFormatArg>& Args)
	{
		const FString* Found = TextTable(Language()).Find(Key);
		if (!Found)
		{
			Found = TextTable(TEXT("ru")).Find(Key);
		}
		if (!Found)
		{
			return FText::FromString(Key);
		}
		return FText::FromString(Args.Num() ? FString::Format(**Found, Args) : *Found);
	}

	UTexture2D* LoadTexture(const FString& Folder, const FString& Name)
	{
		return LoadLocalized<UTexture2D>([&](const FString& Lang) { return FString::Printf(TEXT("/Game/%s/Localized/%s/%s.%s"), *Folder, *Lang, *Name, *Name); });
	}

	USoundBase* LoadVoice(const FString& Key)
	{
		const FString Name = Key.Replace(TEXT("."), TEXT("_"));
		return LoadLocalized<USoundBase>([&](const FString& Lang) { return FString::Printf(TEXT("/Game/Voice/%s/V_%s.V_%s"), *Lang, *Name, *Name); });
	}

	void WarmVoice(const UObject* WorldContext, const FString& Key)
	{
		const FString Name = Key.Replace(TEXT("."), TEXT("_"));
		const FString Lang = Language();
		ULyudPrefetch::Ready(WorldContext, FString::Printf(TEXT("/Game/Voice/%s/V_%s.V_%s"), *Lang, *Name, *Name));
		if (Lang != TEXT("ru"))
		{
			ULyudPrefetch::Ready(WorldContext, FString::Printf(TEXT("/Game/Voice/ru/V_%s.V_%s"), *Name, *Name));
		}
	}

	void CoolVoice(const UObject* WorldContext, const FString& Key, const FString* InLanguage)
	{
		// ULyudPrefetch held every warmed line until the world ended: an evening of talk kept hundreds of voices in memory
		const FString Name = Key.Replace(TEXT("."), TEXT("_"));
		const FString Lang = InLanguage ? *InLanguage : Language();
		ULyudPrefetch::Release(WorldContext, FString::Printf(TEXT("/Game/Voice/%s/V_%s.V_%s"), *Lang, *Name, *Name));
		if (Lang != TEXT("ru"))
		{
			ULyudPrefetch::Release(WorldContext, FString::Printf(TEXT("/Game/Voice/ru/V_%s.V_%s"), *Name, *Name));
		}
	}
}

namespace
{
	/** The engine is up: start reading the tables before the first map loads (the language from the ini or the command line, and
	 *  Russian; a saved language set later at the first level start is started by LyudSettings::ApplySaved).
	 *  OnPostEngineInit, not EDelayedRegisterRunPhase::EndOfEngineInit: a packaged game browses to its default map in
	 *  GEngine->Start(), which FEngineLoop::Init runs after OnPostEngineInit and before EndOfEngineInit, so EndOfEngineInit
	 *  came after the first level had already asked for its words. The binding itself is made at StartOfEnginePreInit (or at
	 *  once when the module DLL loads later, in the editor): FCoreDelegates is not safe to touch from a static constructor. */
	FDelayedAutoRegisterHelper GPrefetchAtEngineInit(EDelayedRegisterRunPhase::StartOfEnginePreInit, []()
	{
		FCoreDelegates::GetOnPostEngineInit().AddLambda([]()
		{
			if (IsInGameThread() && !IsRunningCommandlet())     // not for the cook
			{
				LyudText::Prefetch();
			}
		});
	});
}

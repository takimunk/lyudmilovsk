#include "World/LyudFrontEnd.h"

#include "CoreGlobals.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/Package.h"

static TAutoConsoleVariable<int32> CVarFrontEnd(TEXT("lyud.FrontEnd"), 1,
	TEXT("1 (default): when saves exist, a packaged or standalone game starts on the empty /Engine/Maps/Entry with the main menu ")
	TEXT("over black, and the town is built once, after New game / Continue / Load (docs/startup.md, finding 1). 0: the menu over ")
	TEXT("the built town, as before. Read once at start-up: set it in [ConsoleVariables] of Engine.ini, with -dpcvars=lyud.FrontEnd=0, ")
	TEXT("or pass -LyudNoFrontEnd. Never on in the editor or PIE, commandlets, unattended or offscreen runs, -LyudBench, or with a map on the command line."),
	ECVF_Default);

namespace LyudWorld
{
	namespace
	{
		bool bActive = false;
		FString Town;
		FString SavedGameMode;

		/** A map named on the command line (every test script passes one): StartGameInstance opens it, not the default map. */
		bool MapOnCommandLine()
		{
			// the test UGameInstance::StartGameInstance makes: a first token that is not a switch is the map. Looked at in
			// every configuration (shipping ignores the token): a token there only turns the front end off, never on.
			const TCHAR* Cmd = FCommandLine::Get();
			FString Token;
			if (!FParse::Token(Cmd, Token, false))
			{
				return false;
			}
			// the project file, if the launcher left it in front ("UnrealEditor Lyudmilovsk.uproject /Game/... -game"): the next token
			if (Token.EndsWith(TEXT(".uproject")) && !FParse::Token(Cmd, Token, false))
			{
				return false;
			}
			return !Token.IsEmpty() && Token[0] != TEXT('-');
		}

		/** Why the front end stays off, or null. */
		const TCHAR* WhyOff(bool bHasSaves)
		{
			const TCHAR* Cmd = FCommandLine::Get();
			if (CVarFrontEnd.GetValueOnGameThread() == 0 || FParse::Param(Cmd, TEXT("LyudNoFrontEnd")))
			{
				return TEXT("lyud.FrontEnd 0");
			}
			if (GIsEditor)
			{
				return TEXT("the editor");
			}
			if (IsRunningCommandlet() || IsRunningDedicatedServer() || !FApp::CanEverRender())
			{
				return TEXT("no window");
			}
			if (FApp::IsUnattended() || FParse::Param(Cmd, TEXT("RenderOffscreen")))
			{
				return TEXT("unattended or offscreen");
			}
			if (FParse::Param(Cmd, TEXT("LyudBench")))
			{
				return TEXT("-LyudBench");
			}
			if (MapOnCommandLine())
			{
				return TEXT("a map on the command line");
			}
			// the start-up menu itself is off (tests): nothing to show on the front end
			const IConsoleVariable* MainMenu = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.MainMenuOnStart"));
			if (MainMenu && MainMenu->GetInt() == 0)
			{
				return TEXT("lyud.MainMenuOnStart 0");
			}
			if (!bHasSaves)
			{
				return TEXT("no saves");
			}
			return nullptr;
		}
	}

	bool StartFrontEnd(bool bHasSaves)
	{
		if (bActive)
		{
			return true;
		}
		if (const TCHAR* Why = WhyOff(bHasSaves))
		{
			UE_LOG(LogTemp, Log, TEXT("FrontEnd: off (%s)"), Why);
			return false;
		}
		const FString DefaultMap = UGameMapsSettings::GetGameDefaultMap();
		if (DefaultMap.IsEmpty() || DefaultMap == FrontEndMap)
		{
			UE_LOG(LogTemp, Log, TEXT("FrontEnd: off (the default map is \"%s\")"), *DefaultMap);
			return false;
		}
		Town = DefaultMap;
		SavedGameMode = UGameMapsSettings::GetGlobalDefaultGameMode();
		// the engine's own game mode there: no hero, no hero HUD, a hidden default pawn in an empty, paused world
		UGameMapsSettings::SetGameDefaultMap(FString(FrontEndMap) + TEXT(".") + FPackageName::GetShortName(FrontEndMap));
		UGameMapsSettings::SetGlobalDefaultGameMode(TEXT("/Script/Engine.GameModeBase"));
		bActive = true;
		UE_LOG(LogTemp, Display, TEXT("FrontEnd: on (saves exist): the main menu opens on %s, the town (%s) is built after the choice. lyud.FrontEnd 0 turns this off."),
			FrontEndMap, *Town);
		return true;
	}

	const FString& TownMap()
	{
		return Town;
	}

	void RestoreDefaults()
	{
		if (Town.IsEmpty())
		{
			return;
		}
		UGameMapsSettings::SetGameDefaultMap(Town + TEXT(".") + FPackageName::GetShortName(Town));
		if (!SavedGameMode.IsEmpty())
		{
			UGameMapsSettings::SetGlobalDefaultGameMode(SavedGameMode);
		}
	}

	void EndFrontEnd()
	{
		bActive = false;
	}

	bool IsFrontEnd(const UWorld* World)
	{
		return bActive && World && World->IsGameWorld() && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == FrontEndMap;
	}

	bool IsFrontEndOuter(const UObject* Outer)
	{
		return IsFrontEnd(Cast<UWorld>(Outer));
	}
}

bool ULyudTownSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer) && !LyudWorld::IsFrontEndOuter(Outer);
}

bool ULyudTownTickableSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Super::ShouldCreateSubsystem(Outer) && !LyudWorld::IsFrontEndOuter(Outer);
}

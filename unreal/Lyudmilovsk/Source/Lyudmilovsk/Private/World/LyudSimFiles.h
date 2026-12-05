// How the plain-C++ simulations (people, birds, animals) read their data in the game (docs/packaging.md F2).
#pragma once

#include "CoreMinimal.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include <string>

/**
 * The simulations' models are shared with host tools (tools/peoplesim, birdsim, animalsim) and keep std::string paths
 * and a std::ifstream fallback. The game gives each model's ReadFileFn this reader instead: it goes through the engine's
 * file layer (pak/IoStore, Unicode install paths on Windows, the APK/OBB on Android, the iOS bundle).
 *
 * Dir is left as FPaths::ProjectContentDir() gives it (relative to the binary on a package): the platform file resolves
 * that on every platform, while a ConvertRelativePathToFull path is not a real path on iOS/Android.
 */
namespace LyudSimFiles
{
	/** Content/<Folder> as a UTF-8 path for a model's Load (call on the game thread: FPaths reads the base dir once). */
	inline std::string ContentDir(const TCHAR* Folder)
	{
		return std::string(TCHAR_TO_UTF8(*(FPaths::ProjectContentDir() / Folder)));
	}

	/** A whole file into Out; false if it cannot be opened. Safe on any thread. */
	inline bool Read(const std::string& Path, std::string& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, UTF8_TO_TCHAR(Path.c_str()), FILEREAD_Silent))
		{
			return false;
		}
		Out.assign((const char*)Bytes.GetData(), (size_t)Bytes.Num());
		return true;
	}
}

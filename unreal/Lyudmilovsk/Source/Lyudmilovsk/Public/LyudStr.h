#pragma once

#include "CoreMinimal.h"
#include <string>

/** Between FString and the plain-C++ models' UTF-8 std::string. A named namespace, so unity builds never see two helpers
 *  of one name. */
namespace LyudStr
{
	/** UTF-8 to FString. */
	inline FString Str(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	/** FString to UTF-8. */
	inline std::string Std(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
}

#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

/** Setting the game's console variables from code. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudCVar
{
	/** Sets the console variable Name to V as if typed at the console (ECVF_SetByConsole); nothing if there's no such variable. */
	inline void SetFloat(const TCHAR* Name, float V)
	{
		if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			C->Set(V, ECVF_SetByConsole);
		}
	}
}

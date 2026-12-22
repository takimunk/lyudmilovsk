#pragma once

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

/**
 * "Leave": the one key that closes or ends the topmost thing (a page, a talk, the bed, a procedure, a chooser, a seat at the
 * lab's terminal). Esc on a keyboard, B on a gamepad, Back on Android: every page and scene that closes on Esc reads it
 * through here, so the three always do the same, one press one thing. With nothing up, B stays the game's (it puts a
 * bottle down) and Esc / Back open the pause menu (ULyudGameMenuSubsystem::HandleKey decides which reaches the game).
 */
namespace LyudLeave
{
	inline bool IsKey(const FKey& Key)
	{
		return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Android_Back;
	}

	/** Whether "leave" went down this frame (the polled pages' Esc). */
	inline bool Pressed(const APlayerController* PC)
	{
		return PC && (PC->WasInputKeyJustPressed(EKeys::Escape) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)
			|| PC->WasInputKeyJustPressed(EKeys::Android_Back));
	}
}

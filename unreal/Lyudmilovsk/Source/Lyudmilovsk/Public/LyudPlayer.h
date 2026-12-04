#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "Kismet/GameplayStatics.h"

/** Finding the player's hero and camera. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudPlayer
{
	/** The first player controller's pawn as the hero (null without a world, a controller or a hero); OutPC gets the
	 *  controller, hero or not. */
	inline AHeroCharacter* FirstHero(const UWorld* World, APlayerController** OutPC = nullptr)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (OutPC)
		{
			*OutPC = PC;
		}
		return PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	}

	/** As FirstHero, any character. */
	inline ACharacter* FirstCharacter(const UWorld* World, APlayerController** OutPC = nullptr)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (OutPC)
		{
			*OutPC = PC;
		}
		return PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	}

	/** Player 0's pawn as the hero (UGameplayStatics::GetPlayerPawn), or null. */
	inline AHeroCharacter* PawnHero(const UWorld* World)
	{
		return Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	}

	/** The first player's camera location; false (Out untouched) without a world, a controller or its camera manager. */
	inline bool CameraLocation(const UWorld* World, FVector& Out)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			Out = PC->PlayerCameraManager->GetCameraLocation();
			return true;
		}
		return false;
	}
}

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Styling/SlateBrush.h"

/** Small Slate helpers shared by the game's overlays. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudSlate
{
	/** A flat white brush (one for the whole game, never changed); tint it where it is drawn. */
	inline const FSlateBrush* Flat()
	{
		static FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}
}

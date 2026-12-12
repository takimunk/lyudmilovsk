#pragma once

#include "CoreMinimal.h"
#include "World/LyudFrontEnd.h"
#include "LyudFairToys.generated.h"

/**
 * The fair's toys in the hero's hand (docs/weekend_fair.md "In the hand"): a balloon, a pinwheel, a paper lantern (items whose
 * look LyudFairGoods::IsToy). Taken in the hand from the diary ("Hold in hand": they are hand-slot things), each comes up out of
 * the pocket into the right fist, thumb up, and stays there while he walks (ULyudHandUse carries it: Q puts it away, a screen or
 * another move of the hand hides it meanwhile). The left button brings it up before the face: the pinwheel is blown on (it
 * whirls), the balloon's string is tugged, the lantern lifted to see by. Nothing is used up. The toy moves by itself
 * (ULyudFairToyMotion: the balloon floats and trails, the pinwheel turns in the air of the walk and the wind, the lantern swings
 * and glows after sunset). Console: lyud.Food.Hold <item> works for them too (gives one and puts it in the hand).
 */
UCLASS()
class LYUDMILOVSK_API ULyudFairToys : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudFairToys, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	/** Puts one Id from the pocket in the hand; false if it could not. */
	bool HoldFromPocket(FName Id);

	/** The toy this put in the hand (none: the hand is not ours). */
	FName Holding;
};

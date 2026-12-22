#pragma once

#include "CoreMinimal.h"
#include "World/LyudFrontEnd.h"
#include "HeroBodyFeel.generated.h"

class AHeroCharacter;
class ALyudSky;
class ALyudSmokeFx;
struct IConsoleVariable;
class UHeroReachComponent;

/**
 * The hero's small bodily answers to the world (docs/audits/hero_hands_motion_1222.md), from states the game already has.
 * Every frame it feeds UHeroAnimInstance::Feel (FHeroBodyFeel): the breath's clock (quicker after a run), whether the right
 * hand is in an ordinary hold, a swap of one held thing for another (ULyudInventory::HandSwaps: the hand dips toward the
 * pocket and comes back up), the reduce-motion scale (lyud.Camera.Motion, read by name: 1 full, 0.5 reduced, 0 off).
 *
 * In the cold (the weather's air under 7 C, under the open sky: ALyudSky::IsPlayerOutdoors) each breath out shows as a
 * faint mist from the mouth: the cigarettes' puff pool (ALyudSmokeFx, a fixed instanced pool that sleeps when empty), one
 * of its own, made at the first cold breath.
 *
 * Out of the sea into cold air or wind he shivers for a while: there is no "wet" or "cold" state in the game, so it is
 * worked out here from the ones there are (ULyudSwimComponent::IsSwimming, the weather's air and wind, the open sky) and
 * not saved: wet when he leaves the water, dry in about two minutes (sooner indoors, in warm air, at a fire).
 *
 * Walking along a railing (the promenade's, the pier's, the old stair up to the club: ALyudPublicSpaces' "railing" and
 * "railing_post" runs from Content/City/public_spaces.json, read once as segments of their handrails) the near hand rests
 * on it and slides along it: the right one through UHeroReachComponent::Touch (renewed every frame, so it lapses a moment
 * after he leaves the rail), the left one through SetLeftHold. Only a free hand: nothing in it, no reach, no other hold.
 *
 * Dazzled by the sun (ULyudSunGlare: a stare into the unadapted star, or a flash blind) the left hand comes up over the
 * brow, the palm down over the eyes, and goes down a moment after he looks away or the eye adapts.
 *
 * Standing still at a lit fire (the North's campfire, ALyudCampfire::IsLit; a beach bonfire, ALyudBonfire, there only while
 * it burns), facing it, with both hands free, he holds both palms out to it (an ordinary hold for the right, the left
 * hand's own); he dries sooner there and does not shiver. A step away and they come down.
 *
 * Nothing is allocated per frame and nothing is saved; the heavier looks (the air, the railings, the fires) run a few
 * times a second. lyud.Hero.Feel 0 turns it all off (the body as the clips and the holds alone make it).
 */
UCLASS()
class LYUDMILOVSK_API UHeroBodyFeelSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static UHeroBodyFeelSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Wet from the sea, 0..1 (lyud.Hero.Feel.Wet: as if just out of it). */
	void SetWet(float InWet) { Wet = FMath::Clamp(InWet, 0.f, 1.f); }

	/** The state in one line (lyud.Hero.Feel.Debug, tests). */
	FString GetDebugLine() const;

private:
	/** Lets go of every hold this keeps (the hero changed, the feel was turned off, the world goes). */
	void LetGo();
	/** lyud.Camera.Motion, if the console has it (the camera's setting); 1 until it does. */
	float MotionScale();

	TWeakObjectPtr<AHeroCharacter> HeroFor;
	TWeakObjectPtr<UHeroReachComponent> ReachFor;

	// the breath: its phase (0..0.4 in, 0.4..1 out), how out of breath he is (0..1)
	float BreathPhase = 0.3f;
	float Exertion = 0.f;
	float Clock = 0.f;

	// a swap of one held thing for another: the inventory's count last seen, seconds since the last one
	int32 SwapsSeen = -1;
	float SinceSwap = 100.f;

	/** The air where he is, looked at once a second: its temperature (C), the wind (m/s), whether he is under the open sky. */
	void LookAtAir(UWorld* World);
	float AirClock = 0.f;
	float AirC = 10.f;
	float WindMs = 0.f;
	bool bOutdoors = false;
	/** No air where he is (Europa: the sky's space view): no breath's mist, no shiver. */
	bool bNoAir = false;
	TWeakObjectPtr<ALyudSky> Sky;
	float SkyRetry = 0.f;

	/** One breath out as mist in cold air (Cold 0..1). */
	void BreatheOut(AHeroCharacter* Hero, float Cold);
	TWeakObjectPtr<ALyudSmokeFx> Mist;
	bool bBreathingOut = false;
	float ColdNow = 0.f;

	/** Wet from the sea (1 just out of it) and the shiver it gives now (eased, 0..1); by a fire it dries sooner. */
	float Wet = 0.f;
	/** The calendar's seconds at the last drying step (-1: none yet): a jump of the clock dries him too. */
	double WetClock = -1.0;
	float ShiverNow = 0.f;
	bool bByFire = false;

	/** Seconds the right hand has been free for these poses (no other owner, no reach, nothing equipped). */
	float RightFreeFor = 0.f;
	/** What this put into the hand this frame (Used*) and keeps now (*Mine): what is no longer used is let go at the end of
	 *  the frame. */
	bool bTouchMine = false;
	bool bLeftMine = false;
	bool bHoldMine = false;
	bool bUsedTouch = false;
	bool bUsedLeft = false;
	bool bUsedHold = false;
	void ReleaseUnused(UHeroReachComponent* Reach);

	/** A railing's handrail, world cm: its top from end to end. */
	struct FRail
	{
		FVector A = FVector::ZeroVector;
		FVector B = FVector::ZeroVector;
	};
	TArray<FRail> Rails;
	bool bRailsRead = false;
	float RailsRetry = 0.f;
	void ReadRails(UWorld* World);
	/** The nearest handrail beside him at a hand's height and reach, and on which side (+1 right, -1 left). */
	bool FindRail(const AHeroCharacter* Hero, int32& OutIdx, float& OutSide) const;
	/** The near hand on the rail while he walks along it (and stays beside it); false when it is not. */
	bool HandOnRail(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bRightFree, bool bLeftFree, float Dt);
	int32 RailIdx = INDEX_NONE;
	float RailSide = 0.f;
	float RailScan = 0.f;
	float RailLost = 1.f;
	bool bRailOn = false;

	/** The left hand over the brow against the sun; seconds it stays up after the glare lets go. */
	bool ShadeEyes(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bLeftFree, float Dt);
	float SunKeep = 0.f;

	/** Both palms to a fire he stands at; the fire found (twice a second), how long he has stood still. */
	bool WarmHands(AHeroCharacter* Hero, UHeroReachComponent* Reach, bool bRightFree, bool bLeftFree, float Dt);
	FVector FireAt = FVector::ZeroVector;
	float FireNear = 0.f;
	float FireFar = 0.f;
	float FireDist = 0.f;
	bool bFire = false;
	float FireScan = 0.f;
	float StillFor = 0.f;
	bool bWarmOn = false;

	IConsoleVariable* MotionVar = nullptr;
	float MotionRetry = 0.f;
};

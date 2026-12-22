#pragma once

#include "CoreMinimal.h"
#include "World/LyudFrontEnd.h"
#include "HeroBodyFeel.generated.h"

class AHeroCharacter;
class IConsoleVariable;
class UHeroReachComponent;

/**
 * The hero's small bodily answers to the world (docs/audits/hero_hands_motion_1222.md), from states the game already has.
 * Every frame it feeds UHeroAnimInstance::Feel (FHeroBodyFeel): the breath's clock (quicker after a run), whether the right
 * hand is in an ordinary hold, a swap of one held thing for another (ULyudInventory::HandSwaps: the hand dips toward the
 * pocket and comes back up), the reduce-motion scale (lyud.Camera.Motion, read by name: 1 full, 0.5 reduced, 0 off).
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

	IConsoleVariable* MotionVar = nullptr;
	float MotionRetry = 0.f;
};

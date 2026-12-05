#pragma once

#include "CoreMinimal.h"
#include "GameFramework/RotatingMovementComponent.h"
#include "LyudSpinComponent.generated.h"

/**
 * A rotating movement for purely decorative spinners (fan blades and the like) that costs nothing while nobody sees it.
 *
 * The stock URotatingMovementComponent moves its primitive every frame, and every move re-registers the primitive in the
 * navigation octree and sends a new transform to the render thread, even when the spinner is off screen or behind a
 * wall. This one does three things on top of it:
 *  - At BeginPlay it takes the spinning primitive out of navigation, the distance fields and Lumen's surface cache,
 *    because something that moves every frame must not dirty either of them.
 *  - While the primitive has not been rendered recently it skips the move and ticks only now and then.
 *  - It remembers when it last turned and, when it is seen again, turns by the whole time it missed, so the angle is
 *    exactly where an uninterrupted spin would have put it.
 */
UCLASS(ClassGroup = Movement, meta = (BlueprintSpawnableComponent))
class LYUDMILOVSK_API ULyudSpinComponent : public URotatingMovementComponent
{
	GENERATED_BODY()

public:
	ULyudSpinComponent();

	/** Seconds without being rendered after which the spinner counts as unseen and stops moving. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spin")
	float UnseenAfter = 0.2f;

	/**
	 * Tick interval while unseen. It bounds how long a spinner that comes back into view keeps its old angle before it
	 * catches up (a few frames), so it stays short.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spin")
	float UnseenTickInterval = 1.f / 15.f;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** World time of the last applied turn: the next turn covers everything since then. */
	double LastTurnTime = 0.0;
};

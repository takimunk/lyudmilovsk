#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CurtainPusher.generated.h"

class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class ACharacter;

/**
 * Feeds the positions of up to two nearby characters into a material parameter collection, so
 * curtain materials can bend their strips away from whoever walks through (vertex offset).
 */
UCLASS()
class LYUDMILOVSK_API ACurtainPusher : public AActor
{
	GENERATED_BODY()

public:
	ACurtainPusher();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Curtain")
	TObjectPtr<UMaterialParameterCollection> Collection;

	/** Only characters closer than this to the curtain count, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Curtain")
	float Range = 400.f;

	virtual void Tick(float DeltaSeconds) override;

private:
	/** The world's instance of Collection (looked up once). */
	TWeakObjectPtr<UMaterialParameterCollectionInstance> CollectionInstance;
	/** The "nobody near" value is in the collection: no write until someone comes in range. */
	bool bWroteFar = false;
	/** Characters near enough to matter, from a sweep of every character a few times a second (not every frame). */
	TArray<TWeakObjectPtr<ACharacter>> Nearby;
	float SweepIn = 0.f;
	/** What the strips are pushed by: the two bodies' places followed through a short spring (the strips give way and swing
	 *  back a moment after the body, not stuck to it), each slot keeping the body it had (two people crossing do not trade). */
	FVector Shown[2] = { FVector(0.f, 0.f, -100000.f), FVector(0.f, 0.f, -100000.f) };
	FVector ShownVel[2] = { FVector::ZeroVector, FVector::ZeroVector };
};

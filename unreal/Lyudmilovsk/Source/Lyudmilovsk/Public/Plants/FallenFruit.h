#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "FallenFruit.generated.h"

class AProceduralPlant;
class UPrimitiveComponent;
class UMaterialInterface;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * A fruit that has dropped from an AProceduralPlant: a physics ball on the ground (its skin drawn
 * with the tree's fruit mesh) until it rots or the player picks it up (E, looking at it). Its tree
 * spawns and removes it; nothing about it is saved but whether it was picked (on the tree).
 */
UCLASS(NotPlaceable)
class LYUDMILOVSK_API AFallenFruit : public AActor
{
	GENERATED_BODY()

public:
	AFallenFruit();

	/** Diameter in cm; Data: the fruit's five skin numbers (M_PlantFruit's Fruit0..4). */
	void Init(UStaticMesh* FruitMesh, UMaterialInterface* Material, float Diameter, const float* Data, int32 NumData);
	/** Rots away: sinks into the grass and shrinks over a few seconds, then is gone. */
	void Rot();
	/** Stops its physics where it lies (it still takes the pick's trace): on sleep, after SettleAfterSeconds, or at once
	 *  for a fruit laid in the grass because it fell before the player came (ProceduralPlant::SyncFallenFruit). */
	void Settle();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, Category = "Fruit") TObjectPtr<USphereComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Fruit") TObjectPtr<UStaticMeshComponent> Mesh;

	/** The tree it fell from and its key there (year and twig). */
	UPROPERTY(Transient) TWeakObjectPtr<AProceduralPlant> Tree;
	int32 Key = 0;

private:
	UFUNCTION() void OnBodySleep(UPrimitiveComponent* Sleeper, FName Bone);
	static constexpr float SettleAfterSeconds = 6.f;
	FTimerHandle SettleTimer;
	float RotTime = -1.f;
	FVector RotFrom = FVector::ZeroVector;
};

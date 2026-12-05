#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "LyudTrainWake.generated.h"

class ALyudSea;
class UInstancedStaticMeshComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;

/**
 * The water's answer to a train running through it (docs/railway.md): where the sea stands over the rails (the bank's
 * crest under the surface: ALyudSea::SampleSurface at each wheel, so the tide and the waves decide, never a fixed
 * flag) every wheel throws spray to both sides, which falls back in small spreading rings; the bank's flanks push
 * rings of foam outward and lay a foamy trail of streaks along both sides that widens and drifts off behind the train;
 * a hiss of water follows the front bogie. Out of the water (low tide, the beach, the island) nothing.
 *
 * Particles are instanced meshes (droplets, rings of foam, streaks of the trail) simulated here, a few hundred at
 * most, only near the camera.
 */
UCLASS(ClassGroup = (Lyudmilovsk))
class LYUDMILOVSK_API ULyudTrainWake : public USceneComponent
{
	GENERATED_BODY()

public:
	ULyudTrainWake();

	/** Every frame from the train: its wheels' rail-head points (world cm), its velocity (cm/s). */
	void Feed(const TArray<FVector>& Wheels, const FVector& Velocity, float DeltaSeconds);

	/** 0..1 how much of the train ran through water in the last frame (tests). */
	UFUNCTION(BlueprintPure, Category = "Train") float GetWetness() const { return Wet; }
	UFUNCTION(BlueprintPure, Category = "Train") int32 NumDroplets() const { return Drops.Num(); }
	UFUNCTION(BlueprintPure, Category = "Train") int32 NumFoam() const { return Foam.Num(); }

	/** Beyond this distance from the camera no particles are made (cm). */
	float NearCm = 25000.f;

	/** Nothing in the air or on the water, nothing drawn, no hiss: a Feed now would only sample the sea under the wheels. */
	bool IsIdle() const;

private:
	struct FDrop { FVector P, V; float Life, Size; };
	/** Kind 0: a ring of foam spreading on the water; 1: a streak of the foamy trail along the bank, Yaw its way. */
	struct FFoam { FVector P, V; float Age, Life, Size; uint8 Kind = 0; float Yaw = 0.f; };
	TArray<FDrop> Drops;
	TArray<FFoam> Foam;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> DropIsm;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> FoamIsm;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> TrailIsm;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> RingMesh;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> PatchMesh;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Hiss;
	TWeakObjectPtr<ALyudSea> Sea;
	float Wet = 0.f;
	float EmitDebt = 0.f, FoamDebt = 0.f;
	double TrailAt = 0.0;     // distance run (cm) when the trail last laid a streak
	FRandomStream Rnd;
	// per-frame scratch kept between frames (Reset, not reallocated)
	TArray<TPair<FVector, float>> WetWheels;
	TArray<FTransform> DropTs, FoamTs, TrailTs;
	/** How many instances of each ISM were shown last frame: the pool only grows, the slots past the live ones are
	 * hidden with a zero scale instead of being removed (adding/removing rebuilds the instance buffers). */
	int32 DropUsed = 0, FoamUsed = 0, TrailUsed = 0;
	void EnsureParts();
};

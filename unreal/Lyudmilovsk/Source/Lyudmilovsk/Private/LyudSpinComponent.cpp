#include "LyudSpinComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"

ULyudSpinComponent::ULyudSpinComponent()
{
	// The level script sets the rate; local space matches what the fans were built with.
	bRotationInLocalSpace = true;
}

void ULyudSpinComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const UWorld* World = GetWorld())
	{
		LastTurnTime = World->GetTimeSeconds();
	}
	// A spinner moves every frame, so it must neither re-register in the navigation octree on every move nor be baked
	// into the distance fields and Lumen's cards, which would then be stale (and re-captured) all the time. The level
	// script already sets these on the saved actors; doing it here as well covers any spinner placed by other means.
	if (UPrimitiveComponent* P = UpdatedPrimitive)
	{
		P->SetCanEverAffectNavigation(false);
		if (P->bAffectDistanceFieldLighting || P->bAffectDynamicIndirectLighting)
		{
			P->bAffectDistanceFieldLighting = false;
			P->bAffectDynamicIndirectLighting = false;
			P->MarkRenderStateDirty();
		}
	}
}

void ULyudSpinComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const bool bSeen = !UpdatedPrimitive || UpdatedPrimitive->WasRecentlyRendered(UnseenAfter);
	if (!bSeen)
	{
		// Nobody sees it: skip the move (and with it the transform update) and only look in now and then for the moment
		// it comes back into view. LastTurnTime stays put, so the time missed is owed to the next turn.
		if (PrimaryComponentTick.TickInterval != UnseenTickInterval)
		{
			SetComponentTickInterval(UnseenTickInterval);
		}
		return;
	}
	if (PrimaryComponentTick.TickInterval != 0.f)
	{
		SetComponentTickInterval(0.f);
	}
	// While seen this is just the frame's delta; after a hidden stretch it is the whole stretch, which puts the blades
	// where a spin that never stopped would have them. World time does not advance while paused, like the tick itself.
	const double Now = World->GetTimeSeconds();
	const float Owed = (float)FMath::Max(Now - LastTurnTime, 0.0);
	LastTurnTime = Now;
	Super::TickComponent(Owed, TickType, ThisTickFunction);
}

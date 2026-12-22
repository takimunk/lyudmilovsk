#include "Plants/LyudPlantInstances.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** Made again: the plants' render states, so the engine reads their velocity anew (a change of level, never per frame). */
	template <typename TComp>
	void RemakePlantRenderStates()
	{
		for (TObjectIterator<TComp> It; It; ++It)
		{
			TComp* Comp = *It;
			const UWorld* CompWorld = Comp->GetWorld();
			if (Comp->IsRegistered() && CompWorld && CompWorld->IsGameWorld())
			{
				Comp->MarkRenderStateDirty();
			}
		}
	}

	/** The value the plants' render states were last made with: the delegate fires on every set, also of the same value
	 *  (each time a level is applied), and only a real change makes them again. */
	int32 PlantWindVelocityMade = 2;

	void OnPlantWindVelocityChanged(IConsoleVariable* Var)
	{
		const int32 Want = Var ? Var->GetInt() : 2;
		if (Want == PlantWindVelocityMade)
		{
			return;
		}
		PlantWindVelocityMade = Want;
		RemakePlantRenderStates<ULyudHerbInstances>();
		RemakePlantRenderStates<ULyudTreeInstances>();
	}

	TAutoConsoleVariable<int32> CVarPlantWindVelocity(TEXT("lyud.Plants.WindVelocity"), 2,
		TEXT("Motion vectors for the plants' wind: 2 trees, grass and forest floor (as before); 1 the trees only; 0 none (the sway smears a little under TSR, the velocity pass draws only what moves). Graphics levels: Foliage."),
		FConsoleVariableDelegate::CreateStatic(&OnPlantWindVelocityChanged), ECVF_Scalability);

	/** Read when a render state is made, which may be on a worker thread (concurrent render state creation). */
	int32 PlantWindVelocityNow()
	{
		return CVarPlantWindVelocity.GetValueOnAnyThread();
	}
}

bool ULyudHerbInstances::SupportsWorldPositionOffsetVelocity() const
{
	return PlantWindVelocityNow() >= 2 && Super::SupportsWorldPositionOffsetVelocity();
}

bool ULyudTreeInstances::SupportsWorldPositionOffsetVelocity() const
{
	return PlantWindVelocityNow() >= 1 && Super::SupportsWorldPositionOffsetVelocity();
}

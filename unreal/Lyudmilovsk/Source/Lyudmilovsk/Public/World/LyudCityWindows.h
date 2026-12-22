#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudCityWindows.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * The lit windows of the town's terrace walls (docs/city_plan.md): the flats built into the retaining walls W2..W5 and
 * the shop units in W1 have their windows listed in Content/City/city_plan.json (tools/city_plan.py); the glass itself
 * is drawn dark by the wall meshes (tools/city_mesh.py). A lit window is an emissive pane just in front of the glass,
 * one instance in one of a few instanced meshes (warm lamp, cool lamp, TV flicker colour, shop light).
 * The promenade units' shop glass is see-through and the real room stands behind it: within
 * lyud.CityWindows.RoomDistance of the viewer the pane steps aside and the room with its own lamp shows.
 *
 * Who decides which windows burn: whoever calls ULyudCityWindowsSubsystem::SetWindowLit / SetFlatLit (the town's
 * life: a flat lights up when its people are home and awake) decides for the windows it sets; every other window keeps
 * a schedule of its own from a hash of its id: lights on from dusk until a bedtime between 21:30 and 01:30, some again
 * from 06:00 before dawn; shops lit while open (9..21) in the dark; the street lamps whenever it is dark.
 *
 * By night (docs/city_night.md "The town after dark"): the panes draw M_City_WindowGlow (make_city_materials.py), which
 * shades each window as its own room from per-instance custom data set once at Build (kind: curtains, an open room,
 * a kitchen's strip light, a TV's jumping blue, blinds, a shop, a lamp's lens; its hash; its lamp's strength; size and
 * height); a lit lane lamp lays a fake pool of light on the lane under it (Pools: an additive quad, M_City_LampPool,
 * lyud.CityWindows.Pools; no light component). Without those materials (the Mac has not run the script) the panes
 * fall back to M_TR_Glow's flat tints and no pools.
 *
 * Perf (perf checklist): nothing per frame. The state is checked every CheckSeconds of real time. Every window
 * owns one instance for good (unlit = scaled to nothing); a change updates only the changed instances (no proxy
 * rebuild). The panes cast no shadows, have no collision and stay out of Lumen's scene and the distance
 * fields.
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudCityWindows : public AActor
{
	GENERATED_BODY()

public:
	ALyudCityWindows();

	/** Reads city_plan.json; false if it is missing. */
	bool Build();

	virtual void Tick(float DeltaSeconds) override;

	/** External control: lights or darkens one window (city_plan.json window id). Turns the built-in schedule off. */
	void SetWindowLit(FName WindowId, bool bLit);
	/** Every window of a flat or a promenade unit (its city_plan.json id). */
	void SetFlatLit(FName FlatId, bool bLit);
	bool IsWindowLit(FName WindowId) const;
	/** Back to the built-in schedule for all windows. */
	void UseSchedule();

	int32 NumWindows() const { return Windows.Num(); }

	/** Re-evaluate now (tests, the console). */
	void Refresh(bool bForceRebuild = false);

	UPROPERTY(EditAnywhere, Category = "City") float CheckSeconds = 2.f;

private:
	struct FWindow
	{
		FName Id;
		FTransform Pane;          // the plane's transform (unit 1 m plane scaled to the window)
		uint32 Hash = 0;          // of its flat
		uint32 WinHash = 0;       // of the window itself
		bool bShop = false;
		bool bLamp = false;        // a street lamp's head (city_plan.json "lamps"): lit in the dark, not the life's
		bool bUpper = false;
		bool bLit = false;
		bool bShut = false;        // a shop after hours with its window display left on (custom data 2 < 0)
		bool bNear = false;        // a shop window the viewer stands near: its pane is put away, the room shows (the glass is see-through)
		int8 Tint = 0;            // which instanced mesh when lit
		int8 External = -1;       // -1 = schedule, 0 / 1 = set from outside
		bool bChanged = false;    // lit state changed since the instances were last updated
		int32 Instance = -1;      // its instance in Panes[Tint] (kept for good; unlit = scaled to nothing)
		int8 Kind = 0;            // M_City_WindowGlow's room kind (custom data 0)
		float Level = 1.f;        // its lamp's strength (custom data 2)
		FVector2f Size = FVector2f(1.f, 1.f);   // the opening less its frame, m (custom data 3, 4)
		FTransform Pool;          // a lamp's pool of light on the lane under it
		int32 PoolInstance = -1;  // its instance in Pools
	};
	TArray<FWindow> Windows;
	/** The panes' glow over their own intensity now: up to ~1.7x in the twilight (the blue hour's sky is bright, the
	 *  eye not yet adapted to the night: a lit window must still read warm against it), 1 by night and by day. */
	float GlowBoost = 1.f;
	TMap<FName, int32> ById;
	TMap<FName, TArray<int32>> ByFlat;
	bool bDirty = true;
	float Accum = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Panes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	/** The lane lamps' fake pools of light (null without M_City_LampPool). */
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Pools;
	bool bPoolsShown = true;
	bool bGlowMaterial = false;   // M_City_WindowGlow found: the panes carry custom data

	bool ScheduleLit(const FWindow& W, const FDateTime& Now, float SunAltitude, bool& bOutShut) const;
	/** Custom data 2 of a pane: its lamp's strength, negative for a shut shop's display. */
	static float PaneLevel(const FWindow& W) { return W.bShut ? -0.4f : W.Level; }
	void RebuildInstances();
	void ApplyChanges();
	static FTransform Hidden(const FTransform& Pane);
};

/** Spawns the town's window lights when the outdoor map starts (lyud.CityWindows 0: not at all). */
UCLASS()
class LYUDMILOVSK_API ULyudCityWindowsSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	static ULyudCityWindowsSubsystem* Get(const UObject* WorldContext);

	/** The town's life calls this: a window by its city_plan.json id ("W3-D017-w2", "W1-U04-w1"). */
	UFUNCTION(BlueprintCallable, Category = "City") void SetWindowLit(FName WindowId, bool bLit);
	UFUNCTION(BlueprintPure, Category = "City") bool IsWindowLit(FName WindowId) const;
	/** Every window of a flat ("W3-D017") at once. */
	UFUNCTION(BlueprintCallable, Category = "City") void SetFlatLit(FName FlatId, bool bLit);
	/** The town's life calls this by name (as ULyudWindowLights::SetDriven): false = it has stopped, so every window
	 *  it had set goes back to the built-in schedule instead of keeping its last state. */
	UFUNCTION(BlueprintCallable, Category = "City") void SetDriven(bool bInDriven);

	ALyudCityWindows* GetActor() const { return Actor.Get(); }

private:
	TWeakObjectPtr<ALyudCityWindows> Actor;
};

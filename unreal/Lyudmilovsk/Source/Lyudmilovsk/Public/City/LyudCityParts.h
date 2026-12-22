#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "World/LyudFrontEnd.h"
#include "LyudCityParts.generated.h"

class AActor;
class UStaticMesh;
class UStaticMeshComponent;
class ULyudCityThings;
struct FStreamableHandle;

/** One moving part of a town thing as ULyudCityThings::GetParts gives it (Content/City/interiors.json, a thing's "parts"). */
struct FLyudCityPartDef
{
	/** The thing it belongs to (ULyudCityThings' index) and its plot. */
	int32 Thing = -1;
	FName Plot;
	/** The mesh: /Game/City/Parts/SM_CityPart_<Type>. */
	FName Type;
	/** The pivot (world cm) and the mesh's yaw (degrees) when shut. */
	FVector At = FVector::ZeroVector;
	float Yaw = 0.f;
	/** 0 swing (degrees about its Z), 1 tilt (degrees about its X), 2 slide (cm along its +Y): how far when open. */
	uint8 Motion = 0;
	float Amount = 0.f;
	/** A window's sash (its open state is the window's: FModel::ToggleWindow, its sounds are ToggleWindow's). */
	bool bWindow = false;
};

/**
 * Doors, drawers and sashes that move (docs/city_interiors.md "Doors, drawers and sashes that move"): the wardrobes' leaves,
 * the kitchen cupboards' doors, the inner windows' casements and vents, the drawers of the town's homes. Blender cuts them
 * out of the building's detail mesh (blender/city/moving_parts.py) and exports one small mesh per part type
 * (/Game/City/Parts/SM_CityPart_<type>); the things carry the instances (ULyudCityThings::GetParts).
 *
 * Nothing exists for a home far away: every half second the hero's distance to each plot's parts is looked at, and a plot
 * within 25 m gets its parts as plain static mesh components (made then, destroyed past 35 m), movable, out of Lumen and the
 * distance fields, interior draw distance, no navigation; a leaf or a drawer blocks the pawn only (a sash blocks nothing).
 * Every tenth of a second the shown parts ask their thing whether it is open (ULyudCityThings::IsThingOpen: a window opened
 * this visit, a wardrobe or a cupboard whose page is up) and ease toward it over about half a second (a short wait first
 * when opening, so the hand reaches the handle as the leaf starts to move); the subsystem ticks only while something moves.
 * A shut leaf, door or drawer knocks softly as it meets the frame (a sash's knock is ToggleWindow's). Nothing is saved: the
 * state follows the things (windows shut behind the hero when he leaves the plot, a page is never up after a load).
 * The townsfolk don't run acts, so their use of a thing moves nothing.
 *
 * Console: lyud.City.Parts.Report, lyud.City.Parts.Open 1|0|-1 (all shown parts open / shut / as their things say).
 */
UCLASS()
class LYUDMILOVSK_API ULyudCityParts : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudCityParts* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Moving.Num() > 0; }
	virtual bool DoesSupportWorldType(const EWorldType::Type T) const override { return T == EWorldType::Game || T == EWorldType::PIE; }

	/** Developer mode and the console: every shown part open (1), shut (0), or as its thing says (-1). */
	void SetForced(int32 Mode);
	int32 GetForced() const { return Forced; }
	FString Report() const;

private:
	/** A tenth of a second: the data, the plots near the hero (every fifth call), the shown parts' targets. */
	void Poll();
	void Rebuild(const ULyudCityThings& Things);
	void UpdateNear();
	void ShowGroup(int32 G);
	void HideGroup(int32 G);
	/** Puts part P where its opening Open (0 shut .. 1 open) has it. */
	void Place(int32 P) const;
	void LoadMeshes();
	UStaticMesh* MeshOf(FName Type) const;

	/** The parts of one plot: Defs[First .. First + Num), a sphere round their pivots, whether they are in the world. */
	struct FGroup
	{
		FName Plot;
		FVector Centre = FVector::ZeroVector;
		float Radius = 0.f;
		int32 First = 0;
		int32 Num = 0;
		bool bShown = false;
	};
	/** A part's state: how far open now, where it goes, the ease's start, its progress and length, a wait before it starts. */
	struct FState
	{
		float Open = 0.f;
		float From = 0.f;
		float Target = 0.f;
		float T = 1.f;
		float Seconds = 0.5f;
		float Wait = 0.f;
		bool bMoving = false;
	};

	TArray<FLyudCityPartDef> Defs;
	TArray<FState> States;
	TArray<FGroup> Groups;
	/** The parts moving now (indices into Defs): the tick walks only these. */
	TArray<int32> Moving;
	/** Per part: its component while its plot is near (null otherwise). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Comps;
	/** The part meshes by type, once loaded (off the game thread). */
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMesh>> Meshes;
	TSharedPtr<FStreamableHandle> MeshLoad;
	TWeakObjectPtr<AActor> Owner;
	FTimerHandle PollTimer;
	int32 DataVersion = -1;
	int32 PollCount = 0;
	int32 Forced = -1;
	int32 ShownParts = 0;
	int32 MissingTypes = 0;
	bool bMeshesReady = false;
};

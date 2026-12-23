#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudCityDress.h"
#include "World/LyudFrontEnd.h"
#include "LyudCityBuilding.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UMaterialInstanceDynamic;

/** What a window belongs to: a flat (lit by its people), the stair (lit from dusk to dawn) or a public room
 * (lit in the building's open hours). */
UENUM(BlueprintType)
enum class ELyudWindowKind : uint8 { Flat, Stair, Public };

/**
 * One town building (docs/city_buildings.md): the shell (Nanite, exact collision), its small details and its window
 * cards, placed on a plot of the town plan by unreal/scripts/import_city.py, which also fills the window table from
 * blender/export/city/<type>.json (slot order). Each window card's UV 1 points at one texel of LightTex (64 x 64);
 * ULyudWindowLights writes a texel when that window turns on or off, nothing per frame.
 */
UCLASS()
class LYUDMILOVSK_API ALyudCityBuilding : public AActor
{
	GENERATED_BODY()

public:
	ALyudCityBuilding();

	UPROPERTY(VisibleAnywhere, Category = "City") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(VisibleAnywhere, Category = "City") TObjectPtr<UStaticMeshComponent> Detail;
	UPROPERTY(VisibleAnywhere, Category = "City") TObjectPtr<UStaticMeshComponent> Windows;

	/** The town plan's plot ("P-CAPSULE") and the building type ("capsule_tower"). */
	UPROPERTY(EditAnywhere, Category = "City") FName PlotId;
	UPROPERTY(EditAnywhere, Category = "City") FString TypeId;

	/** Per light slot (index = slot): the window id without the plot ("3-02/w1", "stair/w4", "pub/w2"), its kind,
	 * and its flat ("3-02"; empty for stair and public windows). Filled by import_city.py. */
	UPROPERTY(EditAnywhere, Category = "City") TArray<FString> WindowIds;
	UPROPERTY(EditAnywhere, Category = "City") TArray<ELyudWindowKind> WindowKinds;
	UPROPERTY(EditAnywhere, Category = "City") TArray<FString> WindowFlats;

	/** Real lamps inside the enterable rooms (B.lamp in blender/city), in the actor's local space (cm); kind 0 = on in the
	 * open hours, 1 = dusk to dawn, 2 = the night lamp of a shut public room (dusk to dawn while closed). The building makes no light components: ULyudWindowLights lends the nearest lit
	 * lamps around the camera a small shared pool of point lights (lyud.City.LampBudget, no shadows). */
	UPROPERTY(EditAnywhere, Category = "City") TArray<FVector> LampPositions;
	UPROPERTY(EditAnywhere, Category = "City") TArray<float> LampLumens;
	UPROPERTY(EditAnywhere, Category = "City") TArray<FLinearColor> LampColors;
	UPROPERTY(EditAnywhere, Category = "City") TArray<float> LampRadii;
	UPROPERTY(EditAnywhere, Category = "City") TArray<uint8> LampKinds;
	/** Per lamp (empty: none has them): a kind 0 lamp's own hours, LampFrom to LampTo (local time; LampTo may pass 24:
	 * 25.03 is 1:03), instead of OpenHour..CloseHour; LampFrom < 0: the building's hours. A home's room lamp keeps its
	 * household's day, up to bed (import_city.py from Content/PeopleData/townsfolk.json, tools/city/lamp_data.py). */
	UPROPERTY(EditAnywhere, Category = "City") TArray<float> LampFrom;
	UPROPERTY(EditAnywhere, Category = "City") TArray<float> LampTo;
	/** Per lamp (empty: none has one): the way a street pole's head shines, in the actor's local space (zero: a room lamp,
	 * lit all round). The pool gives such a lamp a spot light aimed that way (LampSpotOuter round it): it lights the
	 * pavement and the street, and nothing behind and above its head, so not the rooms behind the wall it stands at
	 * (no lamp casts a shadow). import_city.py from the export's "aim" (blender/city/buildings/_surrounds.py) or, for
	 * older exports, tools/city/lamp_data.py's guess. */
	UPROPERTY(EditAnywhere, Category = "City") TArray<FVector> LampAims;
	bool IsLampAimed(int32 Lamp) const { return LampAims.IsValidIndex(Lamp) && !LampAims[Lamp].IsNearlyZero(); }
	/** The lamps' opal glass (CT_Opal*, in Detail): per material slot of Detail, the lamp kind whose lamps light it (0 open
	 * hours, 1 dusk to dawn, 2 a shut room's night lamp; 3 any lamp of the building but the street poles). The slot glows
	 * (Emissive = OpalGlow) while one of those lamps is lit and is dark otherwise. import_city.py, by slot name. */
	UPROPERTY(EditAnywhere, Category = "City") TArray<int32> OpalSlots;
	UPROPERTY(EditAnywhere, Category = "City") TArray<uint8> OpalKinds;
	UPROPERTY(EditAnywhere, Category = "City") float OpalGlow = 3.f;
	/** Turns the lamps of one kind on or off (a flag only: the shared pool reads it). */
	void SetLamps(uint8 Kind, bool bOn);
	/** The lamps with their own hours (LampFrom / LampTo) on or off for this hour (Mode: lyud.City.Lights, 1 all on, 2 all
	 * off). Flags only, like SetLamps. */
	void SetLampHours(float Hour, int32 Mode);
	/** The opal glass on or off as its lamps are now (a material parameter, set only when it changes). */
	void UpdateOpal();
	bool IsLampOn(int32 Lamp) const
	{
		if (LampSwitched.IsValidIndex(Lamp) && LampSwitched[Lamp] >= 0)
		{
			return LampSwitched[Lamp] == 1;     // the hero's light switch, for now
		}
		if (LampOwn.IsValidIndex(Lamp) && LampOwn[Lamp] >= 0)
		{
			return LampOwn[Lamp] == 1;          // its own hours (a home's lamp)
		}
		const uint8 K = LampKinds.IsValidIndex(Lamp) ? LampKinds[Lamp] : 0;
		return K <= 2 && LampState[K] == 1;
	}
	/** The hero's light switch (ULyudWindowLights::SwitchLampsNear): this lamp on (1), off (0) or as the hours say (-1). A flag
	 *  only, like SetLamps. Not saved. */
	void SetLampSwitched(int32 Lamp, int8 State);
	/** Every lamp back to the hours (the hero left the building). */
	void ClearLampsSwitched() { LampSwitched.Reset(); }
	bool HasLampsSwitched() const { return LampSwitched.Num() > 0; }

	/** The swappable dressing (docs/city_dress.md, B.dress in blender/city): per set its id, its mesh (SM_<type>_Dress_<id>,
	 * in the building's frame like Detail) and when it shows. Filled by import_city.py; ULyudCityDress shows and hides them. */
	UPROPERTY(EditAnywhere, Category = "City|Dress") TArray<FName> DressIds;
	UPROPERTY(EditAnywhere, Category = "City|Dress") TArray<TObjectPtr<UStaticMesh>> DressMeshes;
	UPROPERTY(EditAnywhere, Category = "City|Dress") TArray<FLyudDressWhen> DressWhen;
	/** Per set: its component once it has been shown (made on demand by ULyudCityDress; null until then). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> DressComps;
	int32 NumDress() const { return FMath::Min(DressIds.Num(), FMath::Min(DressMeshes.Num(), DressWhen.Num())); }

	/** Public rooms are lit from OpenHour to CloseHour (local game time). */
	UPROPERTY(EditAnywhere, Category = "City") float OpenHour = 8.f;
	UPROPERTY(EditAnywhere, Category = "City") float CloseHour = 21.f;

	/** Light level of a slot, 0..1 (quantised to a byte). Marks the texture for upload. */
	void SetSlot(int32 Slot, float Level);
	float GetSlot(int32 Slot) const;
	/** Uploads the changed texels (once, by ULyudWindowLights after a batch of changes). */
	void Flush();
	int32 NumWindows() const { return WindowIds.Num(); }
	/** The life simulation has set this slot (it keeps it while driven; other slots follow the seeded pattern). */
	void SetOwned(int32 Slot, bool bOwned) { if (Owned.IsValidIndex(Slot)) { Owned[Slot] = bOwned; } }
	bool IsOwned(int32 Slot) const { return Owned.IsValidIndex(Slot) && Owned[Slot]; }
	void ClearOwned() { Owned.Init(false, WindowIds.Num()); }

	/** Per slot, fixed at BeginPlay (no strings or hashes per update): the seeded household of its flat and whether
	 * this room burns when the flat is lit. */
	struct FWindowSeed { float Nobody = 1.f, Home = 0.f, Bed = 0.f, Early = 1.f, Up = 0.f; bool bRoom = false; };
	TArray<FWindowSeed> Seeds;

	static constexpr int32 LightTexSize = 64;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void MakeLightTexture();
	void MakeOpalMaterials();

	UPROPERTY(Transient) TObjectPtr<UTexture2D> LightTex;
	int8 LampState[3] = {-1, -1, -1};
	/** Per lamp, made on the first switch (empty: none switched): -1 as the hours say, 0 off, 1 on. */
	TArray<int8> LampSwitched;
	/** Per lamp, by SetLampHours (empty: no lamp has hours of its own): -1 its kind's, 0 off, 1 on. */
	TArray<int8> LampOwn;
	/** Per OpalSlots entry: its material (null: the slot had none) and whether it glows (-1 not set yet). */
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> OpalMIDs;
	TArray<int8> OpalLit;
	TBitArray<> Owned;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WindowMID;
	/** BGRA texels: R = light (the shader's red channel is B in memory order: we write [2]), G = warmth, B = curtain. */
	TArray<uint8> Texels;
	int32 DirtyMin = INT32_MAX;
	int32 DirtyMax = -1;
};

/**
 * The town's lit windows. Who is home is the town life's business (UPeopleLifeSubsystem): it calls SetDriven(true)
 * and then SetFlatLit / SetWindowLit with full ids ("<plot>/<flat>" or "<plot>/<flat>/w<n>") whenever a light goes on
 * or off. Only the windows it has set are its own: every other flat keeps the seeded pattern, and when the life
 * simulation goes away (lyud.People 0, no UPeopleLifeSubsystem) or calls SetDriven(false) all windows go back to it.
 * The seeded evening: flats light up at dusk and go dark between 21:30 and 01:30, some early risers before dawn.
 * Stair windows burn from dusk to dawn, public rooms in their open hours. Window textures are uploaded in batches
 * (at most four times a second, only buildings with a changed window), never once per call.
 *
 * Room lamps: a pool of at most lyud.City.LampBudget point lights (default 24, no shadows; one shared night budget with the street lamps) is handed every half
 * second to the lit lamps nearest the camera within 45 m (a held lamp keeps its light unless another is 4 m nearer;
 * a new one comes up over two updates); a building owns no light components. A street pole's lamp (LampAims) gets a
 * spot light of the pool aimed off the wall it stands at, a room lamp a point light. A building's opal glass glows only
 * while its lamps are lit (UpdateOpal, at the same 1 s pass as the windows).
 *
 * Console: lyud.City 0|1 (hide/show every town building), lyud.City.Lights auto|on|off, lyud.City.LampBudget N,
 * lyud.City.Report.
 */
UCLASS()
class LYUDMILOVSK_API ULyudWindowLights : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudWindowLights* Get(const UObject* WorldContext);

	/** The life simulation says it decides the flats' lights from now on (false: back to the seeded pattern). */
	UFUNCTION(BlueprintCallable, Category = "City") void SetDriven(bool bInDriven);
	/** "<plot>/<flat>": every window of that flat. Returns false if no such flat. */
	UFUNCTION(BlueprintCallable, Category = "City") bool SetFlatLit(const FString& FlatId, bool bOn);
	/** "<plot>/<flat>/w<n>" (or "<plot>/stair/w<n>", "<plot>/pub/w<n>"). */
	UFUNCTION(BlueprintCallable, Category = "City") bool SetWindowLit(const FString& WindowId, bool bOn);
	UFUNCTION(BlueprintPure, Category = "City") bool IsWindowLit(const FString& WindowId) const;
	/** Every flat id in the town ("<plot>/<flat>"), for the life simulation's homes. */
	UFUNCTION(BlueprintCallable, Category = "City") TArray<FString> AllFlats() const;
	UFUNCTION(BlueprintPure, Category = "City") bool IsNight() const { return bNight; }

	/**
	 * A light switch in a room (ULyudCityThings, a thing with "switch"): the room lamps of the town's buildings within RadiusCm
	 * of At and within FloorCm of its height (its floor) go on (bOn) or off whatever the hours say, until ClearSwitched. Only
	 * flags (the lamp pool reads them on its next pass, asked for at once); no windows, no components. Returns how many lamps.
	 */
	int32 SwitchLampsNear(const FVector& At, float RadiusCm, float FloorCm, bool bOn);
	/** Of the lamps SwitchLampsNear would switch: how many there are and how many are lit now. */
	void CountLampsNear(const FVector& At, float RadiusCm, float FloorCm, int32& OutLamps, int32& OutLit) const;
	/** Every switched lamp back to the hours (the hero has left the building, a new game). */
	void ClearSwitched();

	void Register(ALyudCityBuilding* B);
	void Unregister(ALyudCityBuilding* B);
	FString Report() const;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Buildings.Num() > 0; }
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type T) const override { return T == EWorldType::Game || T == EWorldType::PIE; }

private:
	struct FSlotRef { TWeakObjectPtr<ALyudCityBuilding> B; int32 Slot = 0; };
	struct FLampRef { TWeakObjectPtr<ALyudCityBuilding> B; int32 Lamp = -1; int32 Ramp = 0; };
	void Rebuild();
	void UpdateLamps();
	/** A new hidden light of the pool on Owner: a point light for room lamps, a spot light (bSpot) for street poles. */
	void AddPoolLight(AActor* Owner, bool bSpot);
	void FlushPending();
	bool LifeAlive() const;
	void UpdateAll(bool bForce);
	static float SeededFlat(const ALyudCityBuilding::FWindowSeed& D, float Hour, float SunAlt);

	TArray<TWeakObjectPtr<ALyudCityBuilding>> Buildings;
	TMap<FString, FSlotRef> WindowIndex;               // "<plot>/<id>" -> slot
	TMap<FString, TArray<FSlotRef>> FlatIndex;          // "<plot>/<flat>" -> slots
	TSet<TWeakObjectPtr<ALyudCityBuilding>> Pending;   // buildings with texels changed by SetFlatLit / SetWindowLit
	TArray<TWeakObjectPtr<ALyudCityBuilding>> Switched; // buildings with lamps the hero has switched (SwitchLampsNear)
	UPROPERTY(Transient) TArray<TObjectPtr<class UPointLightComponent>> LampPool;
	TArray<FLampRef> PoolLamp;                          // which building lamp each pool light shows (Lamp -1: none)
	TSet<TPair<const ALyudCityBuilding*, int32>> HeldScratch;   // UpdateLamps' scratch: the lamps the pool holds, kept between calls
	TWeakObjectPtr<AActor> PoolOwner;
	TWeakObjectPtr<class ALyudSky> Sky;
	int32 LampCandidates = 0;
	bool bIndexDirty = true;
	bool bDriven = false;
	bool bNight = false;
	float Accum = 1e9f;
	float FlushAccum = 0.f;
	float LampAccum = 1e9f;
	int32 LastMode = -1;
	float LastHourBucket = -1.f;
};

#pragma once

#include "CoreMinimal.h"
#include "North/LyudNorth.h"
#include "World/LyudFireLight.h"
#include "LyudSave.h"
#include "LyudCampfire.generated.h"

class AHeroCharacter;
class ALyudSky;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The campsite's fire in its stone ring (north.json camp "camp_fire"; the ring itself is SM_North_Fire_ring): a few logs,
 * tongues of flame flickering by their own clocks (the festival bonfire's way, ALyudBonfire), a warm flickering point light
 * without shadows, embers rising, grey smoke into the shared steam pool, a crackle loop. It burns from dusk (the sun under
 * LightSunAltitude) until OutHour after midnight; the hero lights it or puts it out with E (polled, never consumed) and his
 * choice holds until the schedule itself changes. Sleeps with the rest of the North when the player is far.
 */
UCLASS()
class LYUDMILOVSK_API ALyudCampfire : public ALyudNorthThing, public ILyudSaveable
{
	GENERATED_BODY()

public:
	ALyudCampfire();

	/** Lit when the sun goes under this many degrees in the evening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "North") float LightSunAltitude = 2.f;
	/** Put out at this local hour after midnight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "North") float OutHour = 1.5f;
	/** The light at full fire, candelas (LyudFireLight.h: a street lamp's pool a few metres out, not three noon suns). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "North") float LightCandelas = LyudFireLight::CampfireCandelas;

	UFUNCTION(BlueprintPure, Category = "North") bool IsLit() const { return bLit; }
	/** 0 out .. 1 burning (it takes a few seconds to catch and to die down). */
	UFUNCTION(BlueprintPure, Category = "North") float GetBurn() const { return Burn; }
	/** The hero's E: lights it when out, puts it out when lit. */
	UFUNCTION(BlueprintCallable, Category = "North") void Toggle();
	/** -1 by the schedule (and the hero), 0 forced out, 1 forced burning (lyud.North.Fire). */
	UFUNCTION(BlueprintCallable, Category = "North") void SetForced(int32 Mode);

	virtual void SetAwake(bool bInAwake, bool bInNear) override;
	virtual void Tick(float DeltaTime) override;

	/** The hero's choice and the schedule it was made under are saved: a fire he lit before dusk (or put out at night) comes
	 *  back as he left it, not as the schedule has it. Snapped on load (no catching, no dying down). */
	virtual void OnGameLoaded_Implementation() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FEmber
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.f;
		float Life = -1.f;
	};

	void Build();
	/** The schedule now (SeenHour: the local hour it went by). */
	bool Scheduled(float* SeenHour = nullptr);
	/** A look at the schedule (every 2 s while awake, and on waking): bScheduled follows it, and the hero's choice gives
	 *  way once it has changed since the last look, however long ago that was (LyudNorthModel::FireScheduleChanged). */
	void CheckSchedule();
	void UpdatePrompt();
	void ShowFire(bool bOn);
	void SetPrompt(bool bOn);
	/** E lit it or put it out: he crouches to it and his hand goes out over the logs for a moment (TickTend). */
	bool StartTend(AHeroCharacter* Hero);
	void TickTend(float DeltaTime);
	/** What lighting it or putting it out sounds and looks like at once (the strike; the logs knocked apart, the hiss and
	 *  the smothered embers' smoke): at the press, or when the tending hand reaches the logs (bTendSound). */
	void ToggleHeard(bool bLitNow, float BurnWas);
	bool bTendSound = false;
	bool bTendSoundLit = false;
	float TendSoundBurn = 0.f;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> EmberParts;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Logs;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlameMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EmberMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CharMat;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Crackle;
	TWeakObjectPtr<ALyudSky> Sky;
	TArray<FEmber> Embers;
	float Burn = 0.f;
	float Clock = 0.f;
	float ScheduleTimer = 0.f;
	float SmokeDebt = 0.f;
	/** Seconds left of the white-grey gush off the embers the hero has just put out (raked apart and smothered). */
	float Smother = 0.f;
	float SmotherDebt = 0.f;
	/** The exposure the embers' glow was last set for (it is set again only when that moves). */
	float EmberOpenEV = 0.f;
	uint32 Rng = 77u;
	int32 Forced = -1;
	bool bLit = false;
	UPROPERTY(SaveGame) bool bScheduled = false;
	UPROPERTY(SaveGame) bool bHeroChose = false;
	UPROPERTY(SaveGame) bool bHeroLit = false;
	/** The last look at the schedule (CheckSchedule): the calendar's hours since 2000 (-1 none yet) and the local hour it
	 *  went by. Saved: a save made with the hero far off (the fire asleep) still knows when it was last seen. */
	UPROPERTY(SaveGame) double ScheduleSeenAt = -1.0;
	UPROPERTY(SaveGame) float ScheduleSeenHour = 0.f;
	bool bPrompt = false;
	bool bPromptLit = false;
	/** The language the prompt's words were put up in (a language switch rewrites them). */
	FString PromptLanguage;
	bool bFireShown = false;
	bool bBuilt = false;
	/** The hero tending it (StartTend): seconds left, whether the hand is in it (an override hold of ours). */
	TWeakObjectPtr<AHeroCharacter> FireTender;
	float TendFor = 0.f;
	bool bTendHand = false;
};

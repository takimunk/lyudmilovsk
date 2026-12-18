#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudSkyEvents.generated.h"

class ALyudMeteors;
class ALyudSky;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * The real night sky's events in the game (docs/sky_events.md): the plain model LyudSkyEvents (Private/Sky/SkyEventsModel)
 * says what the sky over the coast holds tonight, this actor puts it where the hero can see it:
 *   - meteors: the year's showers on their real dates (Orionids the game's first night, Leonids, Geminids...) and the
 *     sporadic ones, as many an hour as somebody watching would count under tonight's twilight, Europa and clouds,
 *     streaking away from the shower's real radiant (an ALyudMeteors of its own, not the festival's);
 *   - satellites: a slow star crossing the dusk sky while the model's Mir, Meteor or Zarya is up and sunlit;
 *   - planets side by side: two of Venus, Mars, Jupiter and Saturn within 3 degrees in a dark sky.
 * The hero outdoors and looking that way counts it: the diary (journal.sky.eye_*), the collection "night_sky"
 * (ULyudCityThings::GiveStamp night_sky/<piece>), the quests ("observe meteor|shower|satellite|conjunction"); on a
 * shower's night a line in the diary at dusk says it is worth staying up. Once-only things are kept in ULyudSkyLog's
 * Sights ("eye_*"), so they are saved with the log.
 * ULyudSkyEventsSubsystem spawns one in any game world that has an ALyudSky.
 *
 * Console: lyud.SkyEvents.Debug 1 (the state on the log every update), lyud.SkyEvents.Rate <per hour> (force the
 * meteors' rate; negative: the model's), lyud.SkyEvents.Satellite <mir|meteor|zarya> (a pass now, straight overhead).
 */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudSkyEvents : public AActor
{
	GENERATED_BODY()

public:
	ALyudSkyEvents();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Meteors an hour the hero would count now (the shower's and the sporadic ones), and the shower's id (empty: none). */
	float GetMeteorsPerHour() const { return PerHour; }
	const FString& GetShower() const { return ShowerId; }
	/** A staged satellite pass for tests: Seconds long, rising in the west and setting in the east over the top. */
	void StageSatellite(int32 Index, float Seconds);
	FString DebugReport() const;
	/** Ask the model again on the next tick (a forced rate is seen at once, not up to 20 s later). */
	void LookAgain() { ModelIn = 0.f; }

private:
	void UpdateModel();
	void UpdateSatellite(float DeltaSeconds, const FVector& Cam, const FVector& Look);
	void CheckMeteor(const FVector& Cam, const FVector& Look);
	/** Once ever (kept in the sky log's Sights). */
	bool Once(const FString& Id);
	void Count(const FString& Piece, const FString& JournalKey, const TArray<FString>& Args, const FString& Say);
	FVector SkyDir(double AltDeg, double AzDeg) const;

	UPROPERTY(Transient) TObjectPtr<ALyudSky> Sky;
	UPROPERTY(Transient) TObjectPtr<ALyudMeteors> Meteors;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SatDot;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SatGlow;

	float ModelIn = 0.f;
	float PerHour = 0.f;
	FString ShowerId;
	FVector Radiant = FVector::ZeroVector;
	bool bDark = false;
	bool bClear = false;
	/** The night (game days since 2000, from noon to noon) the counts below are for. */
	int32 Night = -1;
	int32 SeenTonight = 0;
	int32 LastFallen = 0;
	bool bDuskNoted = false;
	/** The satellite drawn now (-1: none), its last direction and brightness, how long the hero has had it in view. */
	int32 SatShown = -1;
	FVector SatDirNow = FVector::ZeroVector;
	float SatMag = 99.f;
	float SatWatched = 0.f;
	/** A staged pass (tests). */
	int32 StagedSat = -1;
	float StagedT = 0.f, StagedLen = 0.f;
	/** Planets side by side tonight (their ids, "venus_jupiter"), the middle between them. */
	FString PairNow;
	FVector PairDir = FVector::ZeroVector;
	float PairWatched = 0.f;
};

/** Puts an ALyudSkyEvents into every game world that has an ALyudSky. */
UCLASS()
class LYUDMILOVSK_API ULyudSkyEventsSubsystem : public ULyudTownSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override { return Super::ShouldCreateSubsystem(Outer); }
	virtual void OnWorldBeginPlay(UWorld& World) override;
};

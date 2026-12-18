#pragma once

#include "CoreMinimal.h"
#include "World/LyudFrontEnd.h"
#include "LyudWolves.generated.h"

class AAnimalActor;
class ALyudSky;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;

namespace LyudWolves { class FPack; struct FInput; struct FHowlEvent; }

/**
 * The North's wolf pack (docs/wolves.md): six wolves that lie up by day in their den in the stone-birch wood east of the
 * Old Cone and at night climb an open top (the Old Cone's summit over the meadow and the hut, then the High Cone's rim)
 * and howl together, every wolf turned to the moon while it is up. The life is plain C++ (Private/Animals/WolfPack.h,
 * tested by tools/wolfsim); this draws the bodies (AAnimalActor, breed Wolf), traces them onto the ground, and plays the
 * voices: each howl from its wolf's head (/Game/Audio/Wolves: low, high, yip pools at the wolf's pitch), heard up to
 * 3 km off through the air (an attenuation that dulls the far ones), an echo off the other cone a second later, and
 * from afar a chorus bed under them. The pack and the routes: Content/AnimalsData/wolves.json (tools/wolves/wolves_map.py).
 *
 * Console: lyud.Wolves 0|1, lyud.Wolves.Shy 0|1, lyud.Wolves.Howl [rock], lyud.Wolves.Report,
 * lyud.Wolves.Shot [rock] [distance m] [height m] [days ahead]: the trailer's shot (the clock moved to the next night with
 * a bright moon low over the rock, the pack on the top in a line across the moon, howling back to back, the player
 * downhill on the far side looking up at them against it). Dev panel: actions wolves.howl, wolves.shot.
 */
UCLASS()
class LYUDMILOVSK_API ULyudWolvesSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudWolvesSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** A howling session now (the pack put on the rock if it isn't on one). Rock: "old_cone", "high_rim" or none. */
	void Howl(FName Rock = NAME_None);
	/** The trailer's shot; false if no moonlit night was found within DaysAhead. */
	bool SetUpShot(FName Rock, float DistanceM, float HeightM, int32 DaysAhead);
	/** Ends the shot mode (sessions back to normal, shyness back). */
	void EndShot();
	FString Report() const;

	/** World cm <-> map metres (docs/world_map.md). */
	FVector ToWorld(float MapX, float MapY, float WorldZ) const { return FVector(MapX * 100.0, PortalFaceY + MapY * 100.0, WorldZ); }
	FVector2D ToMap(const FVector& W) const { return FVector2D(W.X / 100.0, (W.Y - PortalFaceY) / 100.0); }

	/** The middle of the pack (world cm, on the ground). */
	FVector GetPackCentre() const;
	bool IsHowling() const;

private:
	/** Shared (not unique) so the generated code never needs FPack's size: its deleter is made where it is made. */
	TSharedPtr<LyudWolves::FPack> Pack;
	bool bLoaded = false;
	bool bReset = false;
	FDateTime LastClock;
	double PortalFaceY = 790.0;
	TArray<float> GroundZ;          // world cm under each wolf, last traced
	TArray<float> GroundPitch;      // degrees, the slope along its heading
	TArray<double> TracedAt;
	TArray<bool> bHaveGround;
	/** Land heights the data gives (map x, y; world cm z): route points, rocks, the den. Where a trace starts. */
	TArray<FVector> KnownZ;
	float DenZ = 0.f;
	/** SetUpShot moved the clock itself: the next tick must not put the pack back where the hour would have it. */
	bool bShotClock = false;
	float DebugT = 0.f;
	TWeakObjectPtr<ALyudSky> Sky;

	UPROPERTY(Transient) TArray<TObjectPtr<AAnimalActor>> Bodies;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Voices;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Echoes;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Bed;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Air;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PoolLow;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PoolHigh;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PoolYip;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PoolChorus;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> PoolFar;
	bool bSoundsLoaded = false;
	FName BodyBreed;

	struct FPendingEcho
	{
		int32 Wolf = 0;
		double At = 0.0;
		TWeakObjectPtr<USoundBase> Sound;
		float Pitch = 1.f;
		float Volume = 0.3f;
	};
	TArray<FPendingEcho> PendingEchoes;

	bool LoadData();
	void LoadSounds();
	void BuildAttenuation();
	ALyudSky* FindSky();
	void MakeInput(LyudWolves::FInput& In, float Dt) const;
	void PlayHowl(const LyudWolves::FHowlEvent& E, float ListenerDist);
	void UpdateBodies(float Dt, const FVector& Camera);
	void HideBodies();
	float TraceGround(float MapX, float MapY, float FromZ) const;
	float GuessZ(float MapX, float MapY) const;
	FVector HeadOf(int32 Wolf) const;
	int32 RockIndex(FName Rock) const;
};

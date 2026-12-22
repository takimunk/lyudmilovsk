#pragma once

#include "CoreMinimal.h"
#include "Food/LyudHandUse.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudSmoking.generated.h"

class ACigaretteButt;
class ACigaretteItem;
class ACigarettePack;
class ALighterItem;
class ALyudSmokeFx;

/** What of smoking outlives the level and goes into the save ("Smoking"): the started pack lying on the club's terrace. The hero's
 *  own packs are inventory items ("cigarettes", one per pack; the open one's share left in ULyudInventory::Started). */
UCLASS()
class LYUDMILOVSK_API ULyudSmokingState : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static ULyudSmokingState* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	void Reset() { bTerraceTaken = false; bUnlitOut = false; bCigInHand = false; bCigLit = false; CigLeft = 1.f; }

	UPROPERTY(SaveGame) bool bTerraceTaken = false;
	/** An unlit cigarette was out of the pack (the lips, the fingers) when the game was saved: the pack is already one short,
	 *  and a load has no hand to hold it, so it goes back into the pack after the load (ULyudSmoking). */
	UPROPERTY(SaveGame) bool bUnlitOut = false;
	/** A cigarette was between his fingers (or at his lips being lit) when the game was saved: after the load it is put back
	 *  between them as it was, lit or not, with what was left of it (ULyudSmoking::RestoreCigarette). An older save without
	 *  these settles it as bUnlitOut says. */
	UPROPERTY(SaveGame) bool bCigInHand = false;
	UPROPERTY(SaveGame) bool bCigLit = false;
	UPROPERTY(SaveGame) float CigLeft = 1.f;
	/** How many the terrace's pack still has. */
	static constexpr int32 TerraceLeft = 7;
};

/**
 * Cigarettes (docs/smoking.md). "Взять в руку" on the pack (or Inventory.Equip cigarettes) takes one out: the pack comes up, the
 * lid opens, a cigarette is shaken up and taken with the lips, the pack goes back, the hand takes the cigarette from the lips.
 * Then, with the cigarette between the fingers (ULyudHandUse carries it, between the index and
 * middle fingers, the other two tucked in):
 *   unlit  LMB      to the lips; the fingers keep it there while the left hand brings the lighter up from the pocket to its
 *                   tip, lights it and takes the lighter back down (no lighter: "nothing to light it with")
 *          RMB / Q  back into the pack
 *   lit    click    to the lips and down;  hold: a drag (the ember brightens, the paper burns down, breath out after);
 *                   a drag held too long makes the hero cough (his voice, smoke, the hand down)
 *          RMB / Q  put out and flicked away: a butt on the ground
 * Smoke: a thin stream from the burning tip, a breath out of the mouth after a drag (ALyudSmokeFx's fixed pool).
 * One started pack with a lighter lies on the club's terrace (E takes them).
 * Console: lyud.Smoke.Give, lyud.Smoke.Take, lyud.Smoke.Out, lyud.Smoke.State; the button: lyud.Hand.Press 1|0, lyud.Hand.Click.
 * Log lines "SMOKE ..." for tests.
 */
UCLASS()
class LYUDMILOVSK_API ULyudSmoking : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudSmoking* Get(const UObject* WorldContext);
	static const FName PackId;
	static const FName LighterId;

	/** A cigarette is in the hand or the lips, or one is being taken out or lit: the right mouse button is the cigarette's. */
	static bool HasHand(const UObject* WorldContext);

	/** Cigarettes left in the hero's open pack (0 with no pack). */
	int32 PackLeft() const;
	/** Starts taking one out (as the inventory's "take in hand" does); false if there is none or the hand is busy. */
	bool TakeOut();
	/** RMB: put out and away (lit) or back into the pack (unlit). */
	void PutOut();
	bool IsLit() const { return bLit; }
	FString DebugState() const;
	/** Takes the terrace's pack next tick as E would, from anywhere (checks). */
	void ForcePick() { bForcePick = true; }

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudSmoking, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	enum class EStep : uint8
	{
		None,
		PackUp,        // the pack in the hand, the lid opening, a cigarette shaken up, then to the lips
		PackDown,      // the lips have it; the pack goes back to the pocket
		FromMouth,     // the hand comes up and takes the cigarette from the lips
		Held,          // between the fingers (ULyudHandUse: clicks and drags)
		LighterUp,     // the fingers keep the unlit cigarette at the lips; the lighter comes up to its tip in the left hand
		Lighting,      // the flame at the tip
		LighterDown,   // the left hand takes the lighter back down to the pocket
	};

	void Go(EStep Next);
	/** After a load: the cigarette he held when he saved, between the fingers again (lit: smouldering); false if the hand
	 *  could not take it (the caller settles it the old way). */
	bool RestoreCigarette(bool bWasLit, float WasLeft);
	FLyudHandThing CigaretteThing(bool bFromMouth);
	void HoldCigarette(bool bFromMouth);
	void HoldPack();
	/** The lighter into the left hand (hidden until the hand has it); DropLighter: gone, the left hand let go. */
	void HoldLighter();
	void DropLighter();
	/** The left hand's pose that puts the lighter's flame by the tip of the cigarette the right fingers hold at the lips;
	 *  Rise cm under it on the way up. */
	FHeroHoldPose LighterHandPose(float Rise) const;
	/** The lighter rides on the left hand once the hand is up (attached to hand_l where the palm really is). */
	bool bLighterOnHand = false;
	/** The cigarette in the lips: where the hand's cigarette is when it is at the lips (look frame), and placing it there. */
	FTransform MouthInLook() const;
	FTransform LookFrame() const;
	void PlaceMouthCig(float DeltaTime);
	void Smoke(float DeltaTime);
	void Cough();
	void Exhale(float Amount);
	void ThrowButt(const FTransform& From, bool bLitEnd);
	void TickButts(float DeltaTime);
	void TakeOneFromPack();
	void ReturnOneToPack();
	void Sound(FName Pool, float Volume = 1.f);
	void Say(const TCHAR* Key, float Seconds);
	ALyudSmokeFx* Fx();
	void SpawnTerrace();
	void TickTerrace();

	EStep Step = EStep::None;
	float StepTime = 0.f;
	bool bLit = false;
	/** The cigarette's own part left (1 whole .. 0 at the filter); ULyudHandUse's Left follows it while it is in the hand. */
	float Left = 1.f;
	float Glow = 0.f;
	float DragTime = 0.f;
	float ExhaleIn = -1.f;
	float ExhaleAmount = 0.f;
	float StreamTimer = 0.f;
	float CoughTime = -1.f;
	float SayLeft = 0.f;
	bool bWasAtLips = false;
	bool bDrag = false;
	/** Our own moves put a thing away (the pack after the lips took the cigarette): its OnPutAway is ours, not the player's. */
	bool bInternal = false;
	bool bAtLipsEvent = false;
	FTransform LastCigXf;
	/** From where the lips took it (the pack) to where it rests in them, over a moment. */
	FTransform MouthFrom;
	float MouthBlend = 1.f;

	TWeakObjectPtr<ACigarettePack> Pack;
	TWeakObjectPtr<ACigaretteItem> Cig;
	TWeakObjectPtr<ACigaretteItem> MouthCig;
	TWeakObjectPtr<ALighterItem> Lighter;
	TWeakObjectPtr<ALyudSmokeFx> SmokeFx;

	struct FFlying
	{
		TWeakObjectPtr<ACigaretteButt> Butt;
		FVector Pos, Vel;
		FRotator Spin;
		float Smoke = 0.f;
		bool bLanded = false;
		float Age = 0.f;
	};
	TArray<FFlying> Butts;

	TWeakObjectPtr<ACigarettePack> TerracePack;
	TWeakObjectPtr<ALighterItem> TerraceLighter;
	bool bTerracePrompt = false;
	FString TerracePromptLang;          // the language the take-the-pack line was written in
	bool bForcePick = false;
};

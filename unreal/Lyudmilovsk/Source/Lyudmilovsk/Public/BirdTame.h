#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "BirdTame.generated.h"

class ABirdFeedBag;
class AHeroCharacter;
class ASeedHandful;
class FLyudHeldProp;
class SLyudHeldItem;
struct FSlateBrush;

/**
 * Befriending a bird with feed, from the hero's side. Buy a bag of feed at the vending machine (slot 5), take it in the
 * hand from the inventory (Tab: "Взять в руку"): the hero carries the bag at the hip. F holds the open palm out with a
 * handful of seeds on it (and F again takes it back); C or Ctrl crouches, Shift creeps. The birds themselves decide
 * (UBirdLifeSubsystem: they see how fast the hero moves, how sharply the view turns, whether he is crouched and the hand
 * still): a bird that notices turns, watches, moves its head, may call, and if nothing scares it flies onto the palm and
 * pecks. At the first peck one handful is used up and the camera goes into the bird (UBirdFlightSubsystem::BecomeBird);
 * the hero waits where he crouched until the player comes back. The starlings' murmuration comes to the same hand.
 *
 * Every key is polled, never consumed (E, F, Tab are shared). lyud.Tame 0 switches all of it off (A/B benchmarks).
 * The words are string-table keys (ui.tame.*, ui.held.*); the bird's name is bird.<species_snake>.name.
 */
UCLASS()
class LYUDMILOVSK_API UBirdTameSubsystem : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static UBirdTameSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBirdTameSubsystem, STATGROUP_Tickables); }

	/** The vending machine's bird feed (seeds and millet); any ELyudItemKind::Feed item can be held out (the grocery's feeds). */
	static const FName FeedId;
	/** The feed in the hand (none when the hand holds no feed). */
	FName HeldFeed() const;

	/** Is the palm held out with feed on it (fully out, birds can see it)? */
	bool IsOffering() const;
	/** Hold the hand out or take it back, as F does (false if there is no feed). */
	bool SetOffering(bool bOn);
	/** Where the feed is on the palm, world (valid while offering). */
	FVector OfferLocation() const { return OfferAt; }

	/** The bird that is coming to the hand or eating from it (-1 none). */
	int32 FocusBird() const { return Focus; }

	/**
	 * Calls a befriended bird (the diary's birds page): the hero holds out his empty palm and the bird flies to it from wherever it
	 * is, sits on it a moment and the view goes into it, as after a befriending. F (or another bird coming) gives up the call; so
	 * does waiting 45 s. False, with a note on the screen, when it can't come: indoors, away for the winter, already the player.
	 */
	bool Summon(int32 BirdId);
	void CancelSummon(const TCHAR* SayKey = nullptr);
	bool IsCalling() const { return Phase == EPhase::Calling || (Phase == EPhase::Eating && bCalled); }
	int32 CalledBird() const { return IsCalling() ? CallId : -1; }

	/** G threw a handful of the feed in the hand onto the ground at At (UCorvidLifeSubsystem::ThrowFeed): the arm swings it out
	 *  of the bag and the seeds fly there. The feed, the pile and the birds are the corvids' and the bird life's business. */
	void OnFeedThrown(const FVector& At);

	/**
	 * A handful thrown down to At (G with feed in the hand: UCorvidLifeSubsystem::ThrowFeed): the hand dips for the seeds and
	 * swings forward, the seeds leave the open palm in an arc, open out as they fly and come down scattered at At; OnLand then
	 * gets them, lying there (it puts the feed down for the birds, from that moment). False when the hand can't (busy, a bird
	 * on the palm, flying as a bird): the caller puts the feed down at once itself.
	 */
	bool Toss(const FVector& At, TFunction<void(ASeedHandful*)> OnLand);
	bool IsTossing() const { return TossT >= 0.f; }
	/** The hand carrying the feed bag is lent for Seconds to a touch of somebody else's (the feeder's pour): the carry hold is
	 *  let go now (so the touch can be had this frame) and the bag stays on the hand while it goes there. False when the hand
	 *  is not this subsystem's to lend (nothing carried, the palm out, a throw). */
	bool LendHand(float Seconds);

	/** Dev/test: give the hero feed (handfuls) and put it in the hand. */
	void DebugGiveFeed(int32 Handfuls);

	/** Dev/test: move the hero toward a world point at Speed cm/s, crouched or not, the view turning to it at TurnRate deg/s
	 *  (a sharp turn scares birds), stopping StopAt cm short; the scripted approach the offscreen recordings use. */
	void DebugWalkTo(const FVector& Target, float Speed, bool bCrouch, float TurnRate, float StopAt);
	void DebugStop();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

	UFUNCTION() void HandleNotice(int32 BirdId);
	UFUNCTION() void HandleTurn(int32 BirdId);
	UFUNCTION() void HandleWatch(int32 BirdId);
	UFUNCTION() void HandleCall(int32 BirdId);
	UFUNCTION() void HandleApproach(int32 BirdId);
	UFUNCTION() void HandleEat(int32 BirdId);
	UFUNCTION() void HandleFlee(int32 BirdId);
	UFUNCTION() void HandleReturnedToHero(APawn* Hero);

private:
	enum class EPhase : uint8 { Idle, Eating, Bird, Calling };

	void BindBirds();
	void UnbindBirds();
	void UpdateHand(AHeroCharacter* Hero, float DeltaTime);
	/** The throw's beats (Toss): the hand, the seeds on it, their flight, the landing. */
	void UpdateToss(AHeroCharacter* Hero, class UHeroReachComponent* Reach, float DeltaTime);
	void EndToss();
	void UpdateHud(AHeroCharacter* Hero);
	void TellBirds(bool bOn);
	void Say(const TCHAR* Key, int32 BirdId, float Seconds = 3.f);
	FText BirdName(int32 BirdId) const;
	void LogEvent(const TCHAR* What, int32 BirdId) const;
	bool IsNearOffer(int32 BirdId) const;
	void Eaten();
	void Reset();
	void DriveDebugWalk(AHeroCharacter* Hero, float DeltaTime);
	void UpdateCall(AHeroCharacter* Hero, float DeltaTime);
	/** The binoculars held on a bird for a moment write its species in the bird book. */
	void UpdateBinoculars(float DeltaTime);
	/** The arm's swing of a throw (OnFeedThrown), an override of this subsystem's own over the bag's hold. */
	void UpdateThrow(AHeroCharacter* Hero, float DeltaTime);
	/** The binoculars (ULyudGameScreen::BinocularsAmount) brought up to the eyes in both hands as the view narrows. */
	void UpdateGlassHands(AHeroCharacter* Hero);
	/** A resident near says a word as a bird comes onto the palm (the town talk's "watch" moment). */
	void RemarkNear();
	double NextRemarkAt = 0.0;
	void ReleaseGlassHands();

	UPROPERTY(Transient) TObjectPtr<ABirdFeedBag> Bag;
	UPROPERTY(Transient) TObjectPtr<ASeedHandful> Handful;
	/** The thrown handful, from the palm until it lies on the ground (handed to Toss's OnLand then). */
	UPROPERTY(Transient) TObjectPtr<ASeedHandful> TossSeeds;
	TFunction<void(ASeedHandful*)> TossLand;
	FVector TossTarget = FVector::ZeroVector;
	/** Seconds since G (-1: no throw); the seeds have left the palm; they are down. */
	float TossT = -1.f;
	bool bTossFlown = false;
	/** Seconds the hand is still lent (LendHand). */
	float LendLeft = 0.f;
	bool bTossLanded = false;
	TSharedPtr<SLyudHeldItem> Hud;
	/** What the held-item line was last built from (rebuilt only when one of them changes, not every frame). */
	FName HudItem;
	int32 HudCount = -1;
	int32 HudHint = -1;
	int32 HudWaiting = -1;
	const FSlateBrush* HudBrush = nullptr;
	FString HudLanguage;
	/** The focused bird's name as last formatted, by its species and the language (asked every frame while offering). */
	FName HudBirdSpecies;
	FString HudBirdLanguage;
	FText HudBirdName;
	/** The murmurations, found when the palm goes out (not searched every frame while it is out). */
	TArray<TWeakObjectPtr<class AStarlingMurmuration>> Murmurations;

	bool bWantOffer = false;
	/** The hand's hold is this subsystem's own (the seeds, the empty palm): only then is it cleared here, so a kite's reel
	 *  or anything else held is not let go every frame. */
	bool bOwnHold = false;
	bool bApproaching = false;
	bool bTold = false;
	bool bBound = false;
	bool bFlightBound = false;
	EPhase Phase = EPhase::Idle;
	float PhaseTime = 0.f;
	int32 Focus = -1;
	/** The feed the bird on the palm is eating (taken from the pocket when it is done, whatever the hand holds by then). */
	FName EatFeed;
	FVector OfferAt = FVector::ZeroVector;
	FVector BirdOfferAt = FVector::ZeroVector;
	float SayLeft = 0.f;
	float LogTimer = 0.f;
	float SpillCooldown = 0.f;

	// a befriended bird called from the diary
	int32 CallId = -1;
	float CallTime = 0.f;
	bool bCalled = false;
	// the eyes' turn to the palm a bird comes to, deg/s now (eased in and out, never past 35)
	float EyesRate = 0.f;
	// a throw of feed (G): how far into the swing (below 0: none), where it lands, the seeds let go of yet
	float ThrowT = -1.f;
	FVector ThrowAt = FVector::ZeroVector;
	bool bThrowLet = false;
	// the binoculars in the hands: the prop and both holds, whether this raise has the hands (decided as it starts), the
	// raise's amount last frame
	TPimplPtr<FLyudHeldProp> GlassHands;
	bool bGlassHands = false;
	float GlassWas = 0.f;
	// the bird the binoculars rest on, and for how long
	int32 GlassBird = -1;
	float GlassTime = 0.f;
	float GlassTimer = 0.f;

	bool bDebugWalk = false;
	FVector DebugTarget = FVector::ZeroVector;
	float DebugSpeed = 0.f;
	float DebugTurnRate = 90.f;
	float DebugStopAt = 0.f;
};

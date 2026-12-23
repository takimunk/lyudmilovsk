#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "LyudHandOff.generated.h"

class AActor;
class AHeroCharacter;
class UStaticMesh;

/**
 * Things handed from one hand to another (docs/counters.md, "Hand to hand"). Only the look: what the inventory and the
 * quests do happens where it always did, at once; this shows it afterwards.
 *
 * - NpcGives: a person gives the hero something (a city act's ticket or book, the conductor's punched ticket). The thing
 *   (its world look, ULyudInventoryUI::SpawnHeld) appears in their free hand, the hand goes out toward him
 *   (ANpcBody::ReachToward) and his hand takes it (UHeroReachComponent::Take): it leaves their palm as his fingers close.
 * - HeroGives: the hero gives somebody something (a quest's "bring", a friend's gift). His right hand holds it out (an Offer
 *   hold), their hand comes for it, it passes from his palm to theirs and is gone from it 1.5 s later.
 * - ShowChange: the coins of the change are put on the counter one by one after he paid (SM_CorvidItem_Coin), a clink
 *   each, the server's hand over them; his hand then sweeps them off the counter into the pocket.
 *
 * One hand-off runs at a time (the hero has one hand for them); the rest wait in turn. A thing with no world look, or a
 * person not drawn or too far off, is skipped: nothing is shown.
 */
UCLASS()
class LYUDMILOVSK_API ULyudHandOff : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	static ULyudHandOff* Get(const UObject* WorldContext);

	/** Body gives Item to the hero (Body: the person's drawn body). */
	void NpcGives(AActor* Body, FName Item);
	/** The hero gives Item to Body; null: whoever he is talking to now (UNpcDialogueSubsystem::TalkingTo), looked up a moment later.
	 *  bReachIfDropped: if the hand-off is given up before their hand came for it (he busy too long, no look for the thing),
	 *  Body still puts a hand out toward him (ANpcBody::ReachToward). False: not taken (no item, too many queued). */
	bool HeroGives(AActor* Body, FName Item, bool bReachIfDropped = false);
	/** How far the hero's giving of Item has got (the first such hand-off queued): -1 none (never queued, done or given
	 *  up), 0 waiting for his hand, 1 held out, 2 passing over, 3 in their hand. A scene can time its next beat on it (the
	 *  conductor punches the ticket once it is in his hand). */
	int32 HeroGiveStage(FName Item) const;
	/** Coins (up to 3 shown) put on the counter at Where by Server's hand, a moment after he paid (After seconds; below 0
	 *  the usual moment, after the first bought thing's hand-over). */
	void ShowChange(AActor* Server, const FVector& Where, int32 Count, float After = -1.f);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudHandOff, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return Gives.Num() > 0 || bCoinsPending || Coins.Num() > 0; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	struct FGive
	{
		TWeakObjectPtr<AActor> Body;
		TWeakObjectPtr<AActor> Prop;
		FName Item;
		bool bHeroGives = false;
		/** HeroGives: their plain reach if it is given up before their hand came for it; set once it did. */
		bool bReachIfDropped = false;
		bool bTheyReached = false;
		/** 0 waiting for the hero's hand, then the steps of the hand-off (Tick). */
		int32 Phase = 0;
		float T = 0.f;
		float Waited = 0.f;
		FVector From = FVector::ZeroVector;
		/** The person the body was given to when it was named (ANpcBody::GetWearer): a pooled body handed on is not them. */
		uint32 Wearer = 0;
	};

	void TickNpcGives(FGive& G, AHeroCharacter* Hero, float DeltaTime);
	void TickHeroGives(FGive& G, AHeroCharacter* Hero, float DeltaTime);
	void TickCoins(float DeltaTime);
	/** Done with the front hand-off: its thing gone if still about, the hold let go. */
	void EndFront();
	/** The thing's world look at At, without collision, or null (no look for it). */
	AActor* SpawnProp(FName Item, const FVector& At) const;

	TArray<FGive> Gives;

	/** The change: where, how many, and when it appears; the coins lying there now and how long they stay. */
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CoinMesh;
	bool bCoinMeshTried = false;
	bool bCoinsPending = false;
	TWeakObjectPtr<AActor> CoinServer;
	FVector CoinsAt = FVector::ZeroVector;
	int32 CoinCount = 0;
	float CoinsIn = 0.f;
	bool bCoinReached = false;
	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Coins;
	float CoinsLeft = 0.f;
	/** The coins are put down one by one (each with its clink, the server's hand over them): how many so far, the clock. */
	int32 CoinsLaid = 0;
	float LayClock = 0.f;
	/** His hand sweeps them off the counter (a touch): -1 not yet, else seconds since it went; where each coin lay. */
	float SweepT = -1.f;
	FVector CoinFrom[3];
	/** One coin of the change on the counter (its look, standing on its bottom). */
	AActor* LayCoin(int32 Index);
	void ClearCoins();
};

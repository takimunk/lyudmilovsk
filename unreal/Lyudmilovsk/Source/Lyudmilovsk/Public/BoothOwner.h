#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LyudInventory.h"
#include "BoothOwner.generated.h"

class UAnimSequence;
class UBoxComponent;
class USkeletalMeshComponent;

/**
 * The club owner in his booth. He sits at his computer; when the player steps up to the booth
 * window (CallZone) he stands up, walks over to the window and keeps looking at the player; when
 * the player leaves, he walks back and sits down again. The actor sits at the window; Body moves.
 * The mesh faces +Y at yaw 0 (MeshYawOffset turns it to face +X like the rest of the logic).
 */
UCLASS()
class LYUDMILOVSK_API ABoothOwner : public AActor
{
	GENERATED_BODY()

public:
	ABoothOwner();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Owner")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** Where the player stands to call him (in the hall, in front of the window). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Owner")
	TObjectPtr<UBoxComponent> CallZone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	FVector SeatLocation = FVector::ZeroVector;

	/** Facing while seated (degrees, +X = 0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float SeatYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	FVector WindowLocation = FVector::ZeroVector;

	/** Facing at the window toward the hall; he turns from it toward the player within LookLimit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float WindowYaw = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float LookLimit = 70.f;

	/** Added to the facing to orient the mesh (meshes face +Y at yaw 0 -> -90). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float MeshYawOffset = -90.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float WalkSpeed = 75.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float TurnSpeed = 180.f;

	/** Standing up ends this far forward of the chair point; sitting down starts there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float StandOffset = 12.f;

	/** Seconds the player must be gone before he heads back to his computer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner")
	float ReturnDelay = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Anim")
	TObjectPtr<UAnimSequence> SitAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Anim")
	TObjectPtr<UAnimSequence> StandUpAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Anim")
	TObjectPtr<UAnimSequence> WalkAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Anim")
	TObjectPtr<UAnimSequence> StandAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Anim")
	TObjectPtr<UAnimSequence> SitDownAnim;

	/** Standing at the window, ready to talk. */
	bool IsAtWindow() const { return State == EState::AtWindow && !bAway; }

	/**
	 * Out of the club (the people's life, docs/people.md: he goes home at night and on breaks): hidden, nobody at the
	 * window, no trade. Back: seated at his computer.
	 */
	void SetAway(bool bInAway);
	bool IsAway() const { return bAway; }
	/** The people's life, every frame he is at the booth: his hour there is over (or something calls him off it). He no
	 *  longer comes to the window, and from it (or on his way) he goes back to his chair and sits down; the life hands him
	 *  back to its own body only once he is seated (IsUp), so its StandUp starts where he sits. */
	void SetHourOver(bool bOver) { bHourOver = bOver; HourToldAgo = 0.f; HourUntoldTicks = 0; }
	/** Up from his chair: standing up, on his way, at the window or sitting down (the life holds his hour meanwhile). */
	bool IsUp() const { return State != EState::Seated; }

	/** What he sells at the window (T): bird feed, one bag of Count handfuls for Price roubles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Trade")
	int32 FeedPrice = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Trade")
	int32 FeedCount = 5;

	/** Things to wear he sells too (the game screen's inventory puts them on). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Trade")
	int32 HeadLampPrice = 40;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Owner|Trade")
	int32 BinocularsPrice = 60;

	/** What he sells, as the trade screen lists it. */
	TArray<FLyudShopGood> Goods() const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EState : uint8 { Seated, StandingUp, ToWindow, AtWindow, ToSeat, SittingDown };

	void Enter(EState NewState);
	void Play(UAnimSequence* Anim, bool bLoop);
	bool PlayerAtWindow() const;
	bool TurnTo(float Yaw, float DeltaSeconds);
	bool WalkTo(const FVector& Target, float DeltaSeconds);
	void SetPose(const FVector& Loc, float Yaw);
	void TickTrade();
	/** A good bought on his trade screen (ULyudInventoryUI::OnShopBought): the coins go down on the window's ledge. */
	void OnBought(FName Item, int32 Count);
	/** Where the window's ledge is for the hero standing at it: a forearm ahead of him toward the owner, at the counter's height. */
	FVector LedgeAt() const;

	/** His trade screen is the one open (T at the window), what was bought on it, and the hero's hand taking it off the ledge
	 *  once it shuts (the take's sound when the fingers get there). */
	bool bShopHere = false;
	bool bShopBound = false;
	int32 BoughtHere = 0;
	float TakeSoundIn = -1.f;

	bool bTradePrompt = false;
	/** The language the trade prompt was shown in. */
	FString PromptLanguage;
	bool bAway = false;
	bool bHourOver = false;
	/** Seconds and ticks since the life last told the hour (SetHourOver): untold for over a second (and a few frames), it
	 *  is not over. */
	float HourToldAgo = 0.f;
	int32 HourUntoldTicks = 0;
	/** On his way (ToWindow, ToSeat): the walk plays only while he steps; turning on the spot first, and once there, he
	 *  stands (not walking in place). */
	bool bStepping = false;

	EState State = EState::Seated;
	float StateTime = 0.f;
	float AwayTime = 0.f;
	FVector Pos = FVector::ZeroVector;
	FVector StandSpot() const;
	float Facing = 0.f;
	/** The length (s, at the rate played) of the one-shot clip really played last (the people's shared StandUp / SitDown
	 *  stand in for the level's own clips): when standing up or sitting down is over. -1: none (the level's own clip). */
	float PlayedLength = -1.f;
	/** The people's body anim plays the shared clips (their stand-up ends a step in front of the chair: StandSpot). */
	bool SharedClips() const;
	/** Between the chair's point and StandSpot the body is eased, not put (as ANpcBody's seat lead): the clip's own 30 cm
	 *  step blends out (or in) while the body comes over, so neither the stand-up's end nor the sit-down's start pops.
	 *  SlideOffset: where the body was shown from Pos when it began, gone over SlideFor s (SlideAge so far). */
	void StartSlide(const FVector& ShownFrom, float Seconds);
	FVector SlideNow() const;
	FVector SlideOffset = FVector::ZeroVector;
	float SlideFor = 0.f;
	float SlideAge = 0.f;
	/** The people's shared clips Play has looked up (StandUp, SitDown, Walk, StandIdle): found once, kept. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UAnimSequence>> SharedClipCache;
};

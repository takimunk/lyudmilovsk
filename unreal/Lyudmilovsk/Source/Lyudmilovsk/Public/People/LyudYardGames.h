// Children's games in the yards (docs/yard_games.md, interactives backlog item 32): the game side of LyudYard::FYard
// (Private/People/YardGames.h). Offers the children the people's life has at play near a play area to the model every
// second, draws the ones in a game near the camera with their own bodies (ANpcBody, taken over from the life the way the
// allotment's neighbour is) and their gestures on the hand-goal layer, draws the chalked squares, the rope and the ball,
// builds the yards' own things (benches, a sandpit, trees, bushes), shows the children's shouts over their heads, and
// lets the hero join hide-and-seek (E near a game), be found, and seek in turn.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/LyudFrontEnd.h"
#include "LyudSave.h"
#include "LyudLookEase.h"
#include "LyudYardGames.generated.h"

namespace LyudYard { class FYard; struct FGame; struct FKid; struct FEvent; struct FCandidate; }
class ANpcBody;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** The yards' own things and the games' props: one actor, built once when the town's life starts. */
UCLASS(NotPlaceable, Transient)
class LYUDMILOVSK_API ALyudYardThings : public AActor
{
	GENERATED_BODY()

public:
	ALyudYardThings();

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Root;
	/** The kit props by kind (CityKit meshes, as the town's own benches), static. */
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Kit;
	/** The chalked squares of every yard that plays hopscotch: thin strips on the ground, static. */
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Chalk;
	/** The rope's segments, one pool for the ropes being turned near the camera (moved each frame, not instanced). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Rope;
	/** A ball per football game drawn; the goals' bags (two a goal). */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Balls;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Posts;
};

UCLASS()
class LYUDMILOVSK_API ULyudYardGames : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	ULyudYardGames();
	virtual ~ULyudYardGames() override;
	static ULyudYardGames* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudYardGames, STATGROUP_Tickables); }

	/** Starts a game of Kind (hopscotch, rope, hide, football, tag; "" any the area fits) at the play area nearest the
	 *  hero, with the children nearest it (developer mode, the bench: they come whatever their life was doing, and stay
	 *  till it ends). False if there is no area or too few children. */
	bool StartNearHero(const FString& Kind, int32 Players = 6);
	/** Three games at the three areas nearest the hero (the bench: three groups playing). How many started. */
	int32 StartThreeNearHero();
	/** The hero is the seeker of the hide-and-seek game nearest him (one is started first if there is none). */
	bool HeroSeekNear();
	void EndAll();
	/** One line per game (console lyud.Yard.Report). */
	FString Report() const;
	int32 NumGames() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	/** Shared: its deleter is made where the type is whole (LyudYardGames.cpp). */
	TSharedPtr<LyudYard::FYard> Model;
	bool bTriedLoad = false;
	float OfferClock = 0.f;
	TWeakObjectPtr<ALyudYardThings> Things;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PropMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;

	/** A child drawn by us: their body, the ground under them (traced when they have moved), walking back to the life's
	 *  place when they leave a game before being handed back. */
	struct FShown
	{
		TWeakObjectPtr<ANpcBody> Body;
		FVector2D GroundAt = FVector2D(1e9, 1e9);
		float GroundZ = 0.f;
		float Back = -1.f;      // s left walking back (-1: in a game)
		FVector Feet = FVector::ZeroVector;
		float Yaw = 0.f;
		bool bSeen = false;
	};
	TMap<int32, FShown> Shown;
	/** The games drawn now (their Uids), nearest the camera first. */
	TArray<int32> Drawn;
	/** Bushes waiting to be planted (one a tick near the camera). */
	struct FBush { FName Species; int32 Seed = 0; float Age = 0.f; FVector At = FVector::ZeroVector; int32 Index = 0; };
	TArray<FBush> PendingBushes;
	/** A loaded game's records of the bushes not planted yet (the save keys them by their names, "LyudYardBush_<n>" in the
	 *  data's order): restored as each is planted, and written again into a save made before that. */
	TMap<FName, FLyudSaveRecord> BushRecords;

	// the hero's part (hide-and-seek)
	bool bHeroFoundThisRound = false;
	int32 HeroGameUid = -1;
	float HeroCountShown = -1.f;
	bool bHeroWasCounting = false;
	/** Called after as he walked past the yard's edge mid-game (once until he is back inside). */
	bool bHeroCalledBack = false;
	/** Found while hiding: the view eased round to the one who found him (ticked in UpdateHero, idle otherwise). */
	FLyudLookEase FoundLook;
	/** He counts at the wall this frame (UpdateHero), and his hand is up over his eyes for it (HoldCountingHand). */
	bool bHeroCountingNow = false;
	bool bCountHand = false;
	FText LastPrompt;
	/** PromptByKey's last key (a literal's address: compared, never read) and number. */
	const TCHAR* PromptKey = nullptr;
	/** The language the prompt line was last written in (a switch writes it again). */
	FString YardPromptLang;
	int32 PromptArg = MIN_int32;
	/** Children whose body could not be made (the spawn or its setup failed: a missing mesh): not tried again every frame. */
	TSet<int32> NoBody;
	/** The ground under the things that stay put while a game is drawn (a rope's middle, the goals' bags): traced when
	 *  first drawn and once a second after, not every frame. */
	TArray<FShown> RopeGround, PostGround;
	/** Per ball drawn: whose game it was last frame, its speed and place then (m/s, m): a sudden turn is a kick, heard. */
	TArray<int32> BallUidWas;
	TArray<FVector2D> BallVelWas, BallPosWas;

	bool Ensure();
	/** A load or a new game: the hero is out of whatever game he was in, quietly (no toast, no prompt). */
	void ForgetHero();
	void BuildThings();
	void PlantBushes();
	void OfferChildren();
	void UpdateHero(float DeltaTime);
	void HoldCountingHand();
	void HandleEvents();
	/** His round of hide-and-seek is over (RoundEnd of his game; Left: hiders never found): kept as the town keeps deeds. */
	void NoteHeroRound(const LyudYard::FGame& G, int32 Left);
	void Present(float DeltaTime);
	void DriveKid(const LyudYard::FGame& G, const LyudYard::FKid& K, FShown& S, float DeltaTime);
	void DrawProps();
	void Release(int32 Id);
	float GroundAt(FShown& S, const FVector2D& At, float ZHint);
	void SayLine(int32 Id, const FString& Key);
	void Prompt(const FText& Text);
	/** The prompt by its LyudText key (null: none), with a number for {0} if given: looked up only when it changes. */
	void PromptByKey(const TCHAR* Key, int32 Arg = MIN_int32);
	FVector CameraLocation() const;
	FVector HeroLocation(FVector* OutVel = nullptr) const;
	int32 NearestArea(const FVector& Where, uint32 GameMask) const;
	TArray<LyudYard::FCandidate> NearestChildren(const FVector& Where, int32 N) const;
};

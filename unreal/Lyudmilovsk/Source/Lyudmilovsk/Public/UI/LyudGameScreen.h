#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "UI/LyudQuests.h"
#include "World/LyudFrontEnd.h"
#include "LyudGameScreen.generated.h"

class ALyudDiaryBook;
class ANpcTalkDirector;
class SLyudDiaryScreen;
class SLyudHud;
class USpotLightComponent;
class UTexture2D;
class UTextureRenderTarget2D;

UENUM()
enum class ELyudScreenTab : uint8
{
	Inventory,
	Journal,
	Map,
	/** The diary's entries (its newest spread). */
	Diary,
	/** The birds met and befriended (K; B is the bird guide). */
	Birds,
};

/**
 * The game screen and the HUD (docs/ui.md, docs/diary.md).
 *
 * The game screen is the hero's diary, an A4 planner: things (what he wears and carries, Tab or I), to do (the quests, J), the
 * diary's entries, the map (M). A key takes the diary out of his bag: the right hand brings it up shut, it falls open in front
 * of the eyes, and the pages are the screen (laid exactly over the 3D book's paper); another section's key turns the pages to
 * it, the open section's key or Esc shuts it and puts it away. A and D (or the arrows) turn a page; the tabs on the fore-edge
 * and the dog-eared corners can be clicked. A bird has no hands: the diary just shows. Like the inventory before it, it does
 * not pause the game: walking and looking stop and the mouse shows. Keys are polled, so it never eats a key another system wants.
 *
 * The HUD: the date and time, the quest being followed and its next step, and short notes (a quest begun, a place found, an item
 * got). lyud.Hud 0 hides it.
 *
 * It also runs what worn things do: the head lamp lights the way (L switches it), the binoculars bring things close while the right
 * mouse button is held.
 */
UCLASS()
class LYUDMILOVSK_API ULyudGameScreen : public ULyudTownTickableSubsystem
{
	GENERATED_BODY()

public:
	/** Where the diary is: taken out shut, falling open, the pages fading in over the book, read, and back. */
	enum class EPhase : uint8 { Closed, TakeOut, Opening, FadeIn, Reading, FadeOut, Closing, PutAway };

	static ULyudGameScreen* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudGameScreen, STATGROUP_Tickables); }

	/** Takes the diary out on a section (or turns to it if it is out). */
	void Open(ELyudScreenTab Tab);
	/** Shuts the diary and puts it away. */
	void Close();
	/** Shuts it and runs Then once it is away (a drink taken from the pocket needs the hand). */
	void CloseThen(TFunction<void()> Then);
	/** From the moment a key takes it out until it is put away. */
	bool IsOpen() const { return Phase != EPhase::Closed; }
	/** Open and readable (not being taken out or put away). */
	bool IsReading() const { return Phase == EPhase::Reading; }
	ELyudScreenTab CurrentTab() const { return Tab; }
	/** Opens the map centred on a place (the journal's "show on the map"). */
	void ShowOnMap(FName Place);
	/** Opens the journal on the diary. */
	void ShowDiary();
	/** Turns the open diary N spreads on (back if negative). */
	void TurnBy(int32 N);

	/** A short note on the HUD for a few seconds. */
	void Toast(const FText& Text, bool bQuest = false);

	/** The world map picture (/Game/UI/T_WorldMap) and other UI textures; null when missing. */
	UTexture2D* MapTexture();
	UTexture2D* BinocularsMask();

	/** The pictures of the diary's pages: 0 and 1 for a turning page, 2 on the 3D book. */
	UTextureRenderTarget2D* PictureTarget(int32 Index);
	/** The diary screen shows another spread (the 3D book's tabs and picture follow). */
	void OnSpreadShown();
	/** A diary sound (diary_take, diary_open, diary_close, diary_page, diary_pages) at the book. */
	void PlayDiarySound(FName Pool);
	ALyudDiaryBook* GetBook() const { return Book; }

	/** Where the player is on the map (metres) and which way he looks (a unit vector in the map frame). */
	bool PlayerOnMap(FVector2D& At, FVector2D& Facing) const;

	bool IsHeadLampOn() const;
	/** 0..1 how far the binoculars are up. */
	float BinocularsAmount() const { return Binoculars; }
	/** A fixed viewer (a coin telescope on a lookout: ALyudSouthSpot) holds the binoculars' view up for the hero, worn or not,
	 *  until Release or until By dies. One holder at a time: the last to ask. */
	void HoldViewer(const UObject* By) { Viewer = By; }
	void ReleaseViewer(const UObject* By) { if (Viewer.Get() == By) { Viewer.Reset(); } }
	bool IsViewerHeld(const UObject* By) const { return By && Viewer.Get() == By; }
	/** A fixed viewer (a lookout's coin telescope) holds the narrowed view up: BinocularsAmount is not the worn binoculars. */
	bool HasViewer() const { return Viewer.IsValid(); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	void OnNews(ELyudQuestNews What, FName Id);
	void OnItemAdded(FName Id, int32 Count);
	/** What the quest waits for now (its stage's first objective not met), for its HUD note. */
	FText NextStepText(FName Quest) const;
	/** The first-use hints on the HUD (docs/ui.md "First-use hints"): each key once, when it first helps, one at a time. */
	void UpdateHints(APlayerController* PC, float DeltaTime);
	/** Something else asks for the eyes (the diary, a menu, a page or trade, a talk, a seat's cutscene): no hint now. */
	bool HintsBusy(APlayerController* PC);
	void UpdateWear(float DeltaTime);
	void UpdateHud();
	void UpdateDiary(float DeltaTime);
	void SetPhase(EPhase InPhase);
	void PlaceBook(float DeltaTime);
	void Finish();
	bool KeysOnDiary(APlayerController* PC);

	TSharedPtr<SLyudDiaryScreen> Screen;
	TSharedPtr<SLyudHud> Hud;
	ELyudScreenTab Tab = ELyudScreenTab::Inventory;
	EPhase Phase = EPhase::Closed;
	float PhaseTime = 0.f;
	/** The hero's hands bring the book (false: a bird, or the hero hidden in a seat: the pages just show). */
	bool bWithBook = false;
	float PitchBefore = 0.f;
	float PitchRead = -14.f;
	TArray<TFunction<void()>> AfterClose;

	float PlaceTimer = 0.f;
	bool bWasBird = false;
	/** Where the mouse was on the last frame of reading (it moving hides the keys' cursor on the pages). */
	FVector2D DiaryMouse = FVector2D::ZeroVector;
	bool bDiaryMouseSeen = false;
	/** The head lamp is switched on (L); kept over a save (written by hand in OnBeforeSave: this is a world subsystem). */
	UPROPERTY(SaveGame) bool bLampOn = true;
	float Binoculars = 0.f;
	/** The right button is held from a press a hand's thing took (the cigarette put out): no binoculars till it is let go. */
	bool bRmbTaken = false;
	bool bHadHandRmb = false;
	TWeakObjectPtr<const UObject> Viewer;
	float NormalFov = 0.f;
	/** Seconds after the level starts in which item notes stay quiet (the starting pocket, a load). */
	float QuietFor = 2.f;
	/** The new game's first quest was named on the HUD (or a load made that moot). */
	bool bAnnounced = false;
	/** The first-use hints already shown in this game (ids of LyudFirstHints; kept with the save, a new game starts empty). */
	UPROPERTY(SaveGame) TArray<FName> HintsShown;
	/** 1 in a save written since the hints are kept: an older save (or one with no GameScreen record) is a game under way,
	 *  its player shown none of them again. */
	UPROPERTY(SaveGame) int32 HintsKept = 0;
	/** The hint on the HUD now (an index of LyudFirstHints), INDEX_NONE when none. */
	int32 HintUp = INDEX_NONE;
	/** Seconds before the next hint may come up (a pause between two), and the hints' own clock (unpaused, none up or not). */
	float HintGap = 3.f;
	float HintClock = 0.f;
	/** HintClock when the diary's hint came up (the keys card's hint follows it a while later); <0 not yet. */
	float DiaryHintAt = -1.f;
	/** A quest's step has moved on since the level began (the map's hint). */
	bool bQuestMoved = false;
	/** Birds round the hero, looked for once a second while a bird hint waits: within reach of the palm, of the binoculars. */
	float BirdLookAt = 0.f;
	bool bBirdNear = false;
	bool bBirdFar = false;
	/** The level's talk director (a hint waits while a talk is on), looked for at most every 2 s while there is none. */
	TWeakObjectPtr<ANpcTalkDirector> TalkDirector;
	float TalkDirectorLookAt = 0.f;
	/** Where the player stood when the level began; "walk" is reported once he is 2.5 m from it. */
	FVector WalkFrom = FVector::ZeroVector;
	bool bWalkFromSet = false;
	bool bWalked = false;

	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> Lamp;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MapTex;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MaskTex;
	UPROPERTY(Transient)
	TObjectPtr<ALyudDiaryBook> Book;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> Pictures;
};

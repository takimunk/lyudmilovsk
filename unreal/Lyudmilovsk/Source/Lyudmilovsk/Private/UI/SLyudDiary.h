#pragma once

#include "CoreMinimal.h"
#include "UI/LyudDiaryStyle.h"
#include "UI/LyudGameScreen.h"
#include "People/LyudFriends.h"
#include "City/LyudCityThings.h"
#include "UI/LyudDayLog.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SBox;
class SScrollBox;
class SLyudInkButton;
class SLyudMapView;
class UTextureRenderTarget2D;
class ULyudInventory;
class ULyudInventoryUI;
class FWidgetRenderer;

/** One spread of the diary: which section and which of its spreads (the diary's entries run over several). */
struct FLyudDiarySpread
{
	LyudDiary::ESection Section = LyudDiary::ESection::Things;
	int32 Part = 0;
};

/** A run of one collection on a diary page (docs/city_interiors.md "Piece names"): the set (index into Collections) and its
 *  pieces [FirstPiece, EndPiece), two to a row; the set's head goes with every run, its keepsake with the last. */
struct FLyudDiaryCollRun
{
	int32 Set = 0;
	int32 FirstPiece = 0;
	int32 EndPiece = 0;
};

/** What the reader chose, kept across the spreads, the rebuilds and the pictures of the pages. */
struct FLyudDiaryState
{
	FName SelectedItem;
	FName SelectedQuest;
	FVector2D MapCenter = FVector2D::ZeroVector;
	float MapZoom = 1.f;
	bool bMapSet = false;
	/** The diary's entries on each page (indices into ULyudQuests::Entries), oldest first. */
	TArray<TArray<int32>> DiaryPages;
	/** The birds section: the species on each page (ULyudBirdBook::Seen order), BirdsPerPage a page. */
	TArray<TArray<FName>> BirdPages;
	/** The diary's «Люди» pages after its entries (docs/friends.md): the friends (ULyudFriends::DiaryFriends) and which go on
	 *  each page; the spread the people start on within the diary's section. */
	TArray<ULyudFriends::FDiaryFriend> People;
	TArray<TArray<int32>> PeoplePages;
	/** The diary's «Дни» pages between its entries and «Люди» (docs/diary.md, Days): the entry the hero wrote for each day
	 *  (ULyudDayLog::Entries) and which go on each page. */
	TArray<ULyudDayLog::FEntry> Days;
	TArray<TArray<int32>> DayPages;
	int32 DiarySpreads = 1;
	/** The diary's «Коллекции» pages after the people (docs/city_interiors.md "A complete set pays"): every set of stamps
	 *  (ULyudCityThings::CollectionViews), the runs of its pieces on each page (measured: a long set goes on over the page),
	 *  and how many spreads the people take before them. */
	TArray<ULyudCityThings::FCollectionView> Collections;
	TArray<TArray<FLyudDiaryCollRun>> CollectionPages;
	int32 PeopleSpreads = 1;
	int32 CollectionSpreads = 1;
	/** The «Прочитанное» and «Услышанное» pages after the collections (ULyudCityThings::ReadViews, HeardViews): their rows,
	 *  which go on each page (each list starts on a page of its own), and the counts under their titles. */
	TArray<ULyudCityThings::FMemoryRow> ReadRows;
	TArray<ULyudCityThings::FMemoryRow> HeardRows;
	TArray<TArray<int32>> ReadPages;
	TArray<TArray<int32>> HeardPages;
	int32 ReadCount = 0, ReadAll = 0, HeardCount = 0, HeardAll = 0;
	/** The «Книги» pages between the people's and the collections' (docs/books.md "Reading anywhere"): indices into
	 *  ULyudBooks::GetQuotes on each page, and how many spreads they take. */
	TArray<TArray<int32>> QuotePages;
	int32 BookSpreads = 1;
	/** The friends' pages after the birds' (the cats and dogs, ULyudAnimalFriends order): animal ids on each. */
	TArray<TArray<int32>> FriendPages;
	int32 DaySpreads = 1;
	/** How far each scrolled list was scrolled (the pockets, the quests...): a rebuild after a click keeps the place. */
	TMap<FName, float> Scrolls;
};

/** What the live spread holds for the keyboard and the gamepad (filled while it is built; the pictures of pages add nothing):
 *  the buttons on its pages in the order they were made (left page first, top down), and its keyed lists that scroll. */
struct FLyudDiaryPad
{
	TArray<TWeakPtr<SLyudInkButton>> Targets;
	TArray<TPair<FName, TWeakPtr<SScrollBox>>> Scrolls;
	/** Targets [First, End) made one after another in a list or a grid that scrolls, Columns a row: up and down go along it
	 *  by its order (a row out of sight has no place on the screen to go by). */
	struct FRun
	{
		int32 First = 0;
		int32 End = 0;
		int32 Columns = 1;
	};
	TArray<FRun> Runs;
};

/** A hand-drawn mark over whatever it is laid over (an overlay slot): an underline, a circle, a tick... */
class SLyudInkMark : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudInkMark) : _Kind(LyudDiary::EMark::Underline), _Color(LyudDiary::Ink), _Thickness(2.2f), _Seed(1), _Show(true) {}
		SLATE_ARGUMENT(LyudDiary::EMark, Kind)
		SLATE_ARGUMENT(FLinearColor, Color)
		SLATE_ARGUMENT(float, Thickness)
		SLATE_ARGUMENT(uint32, Seed)
		SLATE_ATTRIBUTE(bool, Show)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	LyudDiary::EMark Kind = LyudDiary::EMark::Underline;
	FLinearColor Color;
	float Thickness = 2.f;
	uint32 Seed = 1;
	TAttribute<bool> Show;
};

/** Something on a page that can be clicked: a word underlined on hover, a sketch boxed in pencil; chosen, it is circled or highlighted. */
class SLyudInkButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudInkButton) : _HoverMark(LyudDiary::EMark::Underline), _SelectedMark(LyudDiary::EMark::Highlight), _Selected(false),
		_Seed(1), _MarkColor(LyudDiary::Ink), _SelectedColor(LyudDiary::Highlight), _Inset(FMargin(0.f)), _PadTarget(true) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_ARGUMENT(LyudDiary::EMark, HoverMark)
		SLATE_ARGUMENT(LyudDiary::EMark, SelectedMark)
		SLATE_ARGUMENT(bool, Selected)
		SLATE_ARGUMENT(uint32, Seed)
		SLATE_ARGUMENT(FLinearColor, MarkColor)
		SLATE_ARGUMENT(FLinearColor, SelectedColor)
		/** The mark goes round the content less this. */
		SLATE_ARGUMENT(FMargin, Inset)
		/** False: the keyboard's and the gamepad's cursor passes it by (the index tabs, the dog-ears: the pages turn by keys). */
		SLATE_ARGUMENT(bool, PadTarget)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

	/** The keyboard's or the gamepad's cursor is on it: a warm ring round it (the game menu's focus ring) and its hover mark. */
	void SetPadCursor(bool bOn);
	bool IsSelected() const { return bSelected; }
	/** What a click does (the cursor's Enter / A). */
	void Press();

private:
	LyudDiary::EMark HoverMark = LyudDiary::EMark::Underline;
	LyudDiary::EMark SelectedMark = LyudDiary::EMark::Highlight;
	bool bSelected = false;
	bool bPressed = false;
	bool bPadCursor = false;
	uint32 Seed = 1;
	FLinearColor MarkColor, SelectedColor;
	FMargin Inset;
	FSimpleDelegate OnClicked;
};

/** One spread's two pages with what is written on them; the live one on the screen and the ones drawn into pictures are the same. */
class SLyudDiarySpread : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudDiarySpread) : _Owner(nullptr), _PageNumber(1) {}
		SLATE_ARGUMENT(ULyudGameScreen*, Owner)
		SLATE_ARGUMENT(FLyudDiarySpread, Spread)
		SLATE_ARGUMENT(TSharedPtr<FLyudDiaryState>, State)
		/** The left page's number (the right one's is the next). */
		SLATE_ARGUMENT(int32, PageNumber)
		/** Something chosen on the page: the screen builds the spread again. */
		SLATE_EVENT(FSimpleDelegate, OnChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	TSharedPtr<SLyudMapView> GetMap() const { return Map; }

private:
	TSharedRef<SWidget> Page(bool bRight, TSharedRef<SWidget> Content);
	TSharedRef<SWidget> ThingsLeft();
	TSharedRef<SWidget> ThingsRight();
	TSharedRef<SWidget> QuestsLeft();
	TSharedRef<SWidget> QuestsRight();
	TSharedRef<SWidget> DiaryPage(int32 PageIndex);
	TSharedRef<SWidget> BirdsPage(int32 PageIndex);
	TSharedRef<SWidget> PeoplePage(int32 PageIndex);
	TSharedRef<SWidget> CollectionsPage(int32 PageIndex);
	TSharedRef<SWidget> MemoryPage(int32 PageIndex);
	TSharedRef<SWidget> BooksPage(int32 PageIndex);
	TSharedRef<SWidget> DaysPage(int32 PageIndex);
	TSharedRef<SWidget> BirdCard(FName Species);
	TSharedRef<SWidget> FriendsPage(int32 PageIndex);
	TSharedRef<SWidget> FriendCard(int32 AnimalId);
	TSharedRef<SWidget> MapSpread();
	TSharedRef<SWidget> MapNote();
	void Changed() { OnChanged.ExecuteIfBound(); }

	TWeakObjectPtr<ULyudGameScreen> Owner;
	TWeakObjectPtr<ULyudInventory> Inventory;
	TWeakObjectPtr<ULyudInventoryUI> InventoryUI;
	FLyudDiarySpread Spread;
	TSharedPtr<FLyudDiaryState> State;
	int32 PageNumber = 1;
	FSimpleDelegate OnChanged;
	TSharedPtr<SLyudMapView> Map;
};

/**
 * A page being turned, from pictures of the two spreads: the sheet is a strip bent round as it goes over (its outer edge
 * leading, the bottom corner most), seen in perspective from the reader's eyes, shaded by how it faces the light; the
 * spread under it shows on either side. Drawn with custom vertices from the render targets.
 */
class SLyudDiaryFlip : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudDiaryFlip) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** From (the spread now) and To (the one coming); bForward turns a right page to the left. Sheets: how many go over (a riffle shows up to 3). */
	void Start(UTextureRenderTarget2D* From, UTextureRenderTarget2D* To, bool bForward, int32 Sheets);
	/** 0..1 through the turn. */
	void SetProgress(float T) { Progress = T; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(LyudDiary::SpreadW, LyudDiary::PageH); }

private:
	void DrawSheet(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float T, bool bFrontContent, bool bBackContent) const;

	FSlateBrush FromBrush, ToBrush, BlankBrush;
	bool bForward = true;
	int32 Sheets = 1;
	float Progress = 0.f;
};

/**
 * The diary on the screen: the open spread laid exactly over the 3D book's pages (or in the middle when there is no book: a
 * bird has no hands), the index tabs on the fore-edges, the dog-ears to turn a page, the turning page. The game screen
 * (ULyudGameScreen) drives it: where the pages are, how visible it is, which spread.
 */
class SLyudDiaryScreen : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudDiaryScreen) : _Owner(nullptr) {}
		SLATE_ARGUMENT(ULyudGameScreen*, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SLyudDiaryScreen() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** Where the spread's paper is on the viewport, pixels (top left, size); a zero size: in the middle, 84% of the height. */
	void SetPageRect(const FVector2D& Pos, const FVector2D& Size) { RectPos = Pos; RectSize = Size; }
	void SetAlpha(float A);

	/** The spreads again from the inventory and the quests (they changed, or the language did). */
	void Rebuild();
	/** The spread for a tab of the game screen (the diary tab: its newest spread). */
	int32 SpreadFor(ELyudScreenTab Tab) const;
	int32 CurrentSpread() const { return Current; }
	int32 NumSpreads() const { return Spreads.Num(); }
	const FLyudDiarySpread& SpreadAt(int32 I) const { return Spreads[I]; }
	/** Shows a spread at once (no turning). */
	void SetSpread(int32 I);
	/** Turns the pages over to spread I (one sheet, or a riffle for a jump). False if it is already there or a turn runs. */
	bool TurnTo(int32 I);
	bool IsTurning() const { return bTurning; }
	/** How many index tabs lie on the left of the spread shown. */
	int32 TabsOnLeft() const;

	void ShowPlace(FName Place);
	void CenterMapOnPlayer();

	/** The keyboard's and the gamepad's cursor on the pages: shown by the first key that moves it, hidden when the mouse moves.
	 *  PadMove goes to the nearest button that way (up and down also along a list that scrolls); false if there is none there
	 *  (left and right then turn the page). PadUse presses the one under the cursor (or shows the cursor). */
	bool PadShown() const { return bPadShown; }
	bool PadMove(int32 DX, int32 DY);
	void PadUse();
	void PadHide();
	/** The map on a gamepad: the stick moves it (Stick -1..1, up is north), the triggers zoom (Zoom -1..1). */
	void PadMap(const FVector2D& Stick, float Zoom, float DeltaTime);

	/** Draws a spread's two pages into a render target (the picture on the 3D book, the pages of a turn). */
	void DrawSpread(int32 I, UTextureRenderTarget2D* Target);

	/** The render target size for a spread's picture. */
	static FIntPoint PictureSize();

private:
	TSharedRef<SLyudDiarySpread> MakeSpread(int32 I);
	TSharedRef<SWidget> MakeTabs();
	TSharedRef<SWidget> MakeCorner(bool bRight);
	void Paginate();
	void PaginateBirds();
	void PaginatePeople();
	void PaginateCollections();
	void PaginateMemory();
	void PaginateQuotes();
	void PaginateFriends();
	void PaginateDays();
	void Refresh();
	void PadSet(int32 I);
	int32 PadDefault() const;
	FVector2D LocalPos() const;
	float LocalScale() const;

	TWeakObjectPtr<ULyudGameScreen> Owner;
	TSharedPtr<FLyudDiaryState> State;
	TArray<FLyudDiarySpread> Spreads;
	int32 Current = 0;
	TSharedPtr<SBox> LiveBox;
	TSharedPtr<SBox> TabsBox;
	TSharedPtr<SLyudDiarySpread> Live;
	TSharedPtr<SLyudDiaryFlip> Flip;
	TUniquePtr<FWidgetRenderer> Renderer;
	FLyudDiaryPad Pad;
	int32 PadIndex = INDEX_NONE;
	bool bPadShown = false;

	FVector2D RectPos = FVector2D::ZeroVector, RectSize = FVector2D::ZeroVector;
	FVector2D ViewSize = FVector2D(1920, 1080);
	float ViewScale = 1.f;
	bool bTurning = false;
	float TurnTime = 0.f, TurnLength = 0.5f;
	int32 TurnTarget = 0;
	FString Language;
};

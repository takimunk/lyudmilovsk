#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class ULyudGameMenuSubsystem;
class ULyudSaveSubsystem;
class SEditableTextBox;
class SLyudFade;
class SScrollBox;
class SVerticalBox;
class SWidgetSwitcher;

/** The menu's screens: main menu, pause menu, save to a slot, load a slot, settings, graphics. */
class SLyudGameMenu : public SCompoundWidget
{
public:
	enum class EScreen : uint8 { Main, Pause, Save, Load, Settings, Graphics };

	SLATE_BEGIN_ARGS(SLyudGameMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ULyudGameMenuSubsystem>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Shows a root screen (Main or Pause). bStartup: the main menu that opens with the game, "Новая игра" just starts it. */
	void ShowRoot(EScreen Root, bool bStartup);

	/** Opens a screen over the current one (Esc comes back). */
	void Push(EScreen NewScreen) { Show(NewScreen); }

	/** Esc: one screen back; false at the root (the caller closes the menu). */
	bool Back();

	EScreen GetScreen() const { return Screen; }

	/** Gives keyboard focus to the current page's row RowId (the ids are in docs/ui.md, "Settings") and scrolls it into
	 *  sight at once (lyud.Menu settings hints); false (with the page's ids in the log) when the page has no such row. */
	bool FocusRow(const FString& RowId);

	/** The widget keyboard focus should go to. */
	TSharedPtr<SWidget> GetFocusTarget() const;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	/** Settings and Graphics: up / down (arrows, d-pad, stick, Tab) go through the page's rows in order, scrolled into
	 *  sight (Slate's own navigation only finds what is on screen); left / right between the language buttons. */
	virtual FNavigationReply OnNavigation(const FGeometry& MyGeometry, const FNavigationEvent& InNavigationEvent) override;

private:
	/** Builds every screen (again after the language changes). */
	void BuildContent();
	void Show(EScreen NewScreen);
	void Activate(EScreen NewScreen);
	void RebuildSlots();
	ULyudSaveSubsystem* Saves() const;
	FString DefaultTitle() const;
	void SetStatus(const FString& Text);

	/** Takes W into the current page's focus order (arrows, Tab and the d-pad go through it) and frames it with the
	 *  focus ring; Visible: whether it counts now (a hidden item is skipped when the page takes focus). */
	TSharedRef<SWidget> Focusable(const TSharedRef<SWidget>& W, TAttribute<EVisibility> Visible = EVisibility::Visible);
	/** Puts W into the focus order; Frame: what is scrolled into sight for it (W with its ring and margin). */
	void AddFocusItem(const TSharedRef<SWidget>& W, const TSharedRef<SWidget>& Frame, TAttribute<EVisibility> Visible);
	/** Names the item added last (lyud.Menu settings <id>). */
	void TagRow(const TCHAR* Id);
	/** Scrolls the page's item Index into sight (the first and the last row: to the scroll's start or end). */
	void ScrollToItem(int32 Page, int32 Index, bool bAnimate);
	/** Gives keyboard and gamepad focus to the page's first item (or the one it had when a sub-page was opened). */
	void FocusPage();
	TSharedRef<SWidget> MakeButton(const FText& Label, TFunction<void()> OnClick, TAttribute<EVisibility> Visible = EVisibility::Visible);
	/** The same with a small second line under the label (Continue: which save, from when). */
	TSharedRef<SWidget> MakeButtonWithNote(const FText& Label, const FText* Note, TFunction<void()> OnClick, TAttribute<EVisibility> Visible);
	TSharedRef<SWidget> MakeMain();
	TSharedRef<SWidget> MakePause();
	TSharedRef<SWidget> MakeSave();
	TSharedRef<SWidget> MakeLoad();
	TSharedRef<SWidget> MakeSettings();
	TSharedRef<SWidget> MakeGraphics();
	/** A row "label  < value >": the arrows step the value back (-1) or on (+1). */
	/** State: a number for what Value shows; Value is asked again only when it or the language changes (not every frame). */
	TSharedRef<SWidget> MakeCycler(const FText& Label, TFunction<int32()> State, TFunction<FText()> Value, TFunction<void(int32)> Step, TAttribute<EVisibility> Visible = EVisibility::Visible);

	TWeakObjectPtr<ULyudGameMenuSubsystem> Owner;
	TSharedPtr<SWidgetSwitcher> Switcher;
	TSharedPtr<SEditableTextBox> TitleBox;
	TSharedPtr<SVerticalBox> SaveList;
	TSharedPtr<SVerticalBox> LoadList;
	FText Status;
	/** Slot whose "Удалить" was pressed once and waits for the confirming second press. */
	FString ArmedDelete;
	/** Screens opened since the root, the current one last; Esc pops. */
	TArray<EScreen> History;
	EScreen Screen = EScreen::Pause;
	bool bStartup = false;
	bool bHasSaves = false;
	/** Under Continue: the newest save's name, when it was made and the time played (taken with bHasSaves). */
	FText ContinueNote;
	struct FFocusItem
	{
		TWeakPtr<SWidget> Widget;
		TAttribute<EVisibility> Visible;
		TWeakPtr<SWidget> Frame;
		/** Items with the same Row sit side by side (the language buttons). */
		int32 Row = 0;
		FName Id;
		/** A cycler row's label: `lyud.Menu settings <row>` finds an untagged row by its words (ui.settings.<row>). */
		FText Label;
	};
	/** Each page's focusable items in order, filled while BuildContent makes the page BuildingScreen. */
	TArray<FFocusItem> FocusOrder[6];
	EScreen BuildingScreen = EScreen::Main;
	/** The next Focusable item joins the row of the one before it. */
	bool bJoinRow = false;
	/** Settings' and Graphics' scrolled rows (others: none) and how many of the page's items are inside it (the first). */
	TSharedPtr<SScrollBox> PageScroll[6];
	int32 ScrollEnd[6] = { 0, 0, 0, 0, 0, 0 };
	/** What had focus on a page when another was opened over it (Back returns there). */
	TWeakPtr<SWidget> LastFocus[6];
	/** The first slot on the Load page (made again with the list). */
	TWeakPtr<SWidget> FirstLoadSlot;
	/** The whole menu fades in when it opens; the page fades and rises in when it changes. */
	TSharedPtr<SLyudFade> RootFade;
	TSharedPtr<SLyudFade> PageFade;
	/** The language the screens were built in (a switch from the console rebuilds them on the next open). */
	FString BuiltLanguage;
};

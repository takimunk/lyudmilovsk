#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SLyudFade;
class STextBlock;
class SVerticalBox;
class ULyudGameScreen;
struct FSlateBrush;

/** What a HUD note is about: how it looks and sounds, and what it may be merged with. */
enum class ELyudToast : uint8
{
	Note,       // a place, a word from a system (pale, the note's tick)
	Item,       // something got: the same thing again soon after counts up in the same note
	QuestNew,   // a quest begun: several begun at once are named in one note
	Quest,      // a quest's next step (warm, the quest's chime)
	QuestDone,  // a quest done (warm, the done chime and the quest's)
};

/** The HUD: the date and time and the followed quest's next step (top right), short notes (top left), the binoculars' view. */
class SLyudHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudHud) {}
		SLATE_ARGUMENT(ULyudGameScreen*, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** A note top left (bQuest: warm, a quest's news). The same words still up are not shown twice: they stay up longer. */
	void Toast(const FText& Text, bool bQuest);
	/** A quest's news: the headline, and under it the step it now waits for (may be empty). */
	void QuestToast(ELyudToast Kind, const FText& Headline, const FText& Step);
	/** A quest begun (its title, its first step): begun together with others, they share one note. */
	void NewQuestToast(const FString& Title, const FText& Step);
	/** Something got (Count of it): got again while its note is up, the note counts up instead of a new one. */
	void ItemToast(FName Id, int32 Count);
	/** A first-steps hint bottom centre: a row of "key — words" chips, up Seconds at most (EndHint takes it away sooner). */
	void Hint(const TArray<FText>& Chips, float Seconds);
	void EndHint();
	bool HasHint() const { return HintLife.IsValid(); }
	/** The date and time line, rebuilt once a game minute. */
	FText ClockText() const;
	/** The quest lines changed. */
	void RefreshQuest();

private:
	/** When a note (or the hint) came up and how long it stays: shared with its fade-out lambda, so a merge can extend it. */
	struct FLife
	{
		double Born = 0.0;
		double Seconds = 0.0;
		double Left(double Now) const { return Seconds - (Now - Born); }
	};

	struct FToast
	{
		ELyudToast Kind = ELyudToast::Note;
		FString Words;
		FText Headline;
		FText Step;
		FName Item;
		int32 Count = 0;
		/** Quests begun in the same moment (NewQuestToast), named together. */
		TArray<FString> Titles;
		TSharedPtr<FLife> Life;
		/** Its row in ToastBox (made once, removed when it expires: the others do not slide in again). */
		TSharedPtr<SWidget> Widget;
		TSharedPtr<STextBlock> Line;
		TSharedPtr<SLyudFade> Fade;
	};

	/** Puts a note up now (from the queue). */
	void ShowToast(FToast& T);
	/** A new entry at the end of Pending; a full queue lets its oldest plain note go first (a quest's news last). */
	FToast& AddPending();
	static bool IsQuestKind(ELyudToast Kind) { return Kind != ELyudToast::Note && Kind != ELyudToast::Item; }
	static FText ItemWords(FName Id, int32 Count);
	static FText NewQuestWords(const FToast& T);

	TWeakObjectPtr<ULyudGameScreen> Owner;
	TSharedPtr<SVerticalBox> ToastBox;
	TSharedPtr<SVerticalBox> QuestBox;
	TArray<FToast> Toasts;
	/** Notes waiting their turn: one comes up every ToastGap, so a burst (a quest done and four begun) is read one by one
	 *  and none is pushed off before it is seen. */
	TArray<FToast> Pending;
	double LastToastAt = -1e9;
	TSharedPtr<SBox> HintBox;
	TSharedPtr<FLife> HintLife;
	/** The hint plate's height over the screen's foot: HintRest, or over the prompt / talk panel / subtitles under it. */
	FMargin HintPadding() const;
	static constexpr float HintRest = 226.f;
	static constexpr float HintMargin = 26.f;
	float HintLift = HintRest;
	TSharedPtr<FSlateBrush> MaskBrush;
	FString Language;
	/** What the quest box shows now (its title and steps), to rebuild it only when that changes. */
	FString QuestShown;
	mutable FText ClockCache;
	mutable FString ClockLanguage;
	mutable int64 ClockMinute = -1;
};

#include "UI/SLyudHud.h"
#include "UI/LyudHudLayout.h"

#include "Audio/LyudSoundscape.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Plants/GameCalendar.h"
#include "Rendering/SlateRenderer.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIStyle.h"
#include "UI/LyudUIText.h"
#include "UI/SLyudFade.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


namespace
{
	const double ToastLife = 6.0;
	const double QuestToastLife = 8.0;
	const int32 MaxToasts = 5;
	/** A burst of notes comes up one by one, this many seconds apart. */
	const double ToastGap = 0.55;
	/** At most this many notes wait: the queue only drains while the HUD is drawn (hidden under the diary, a shop, the
	 *  menu, or turned off in the settings it does not tick), so it must not grow without end meanwhile. */
	const int32 MaxPending = 8;
	/** The HUD's corner columns: the followed quest (top right), the notes (top left). */
	constexpr float QuestColumn = 420.f;
	constexpr float ToastColumn = 500.f;
}

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudHudFit
{
	/** Face at Size, or a point or two smaller (down to MinSize) until T fits Width on one line: a title shrinks before
	 *  it wraps (Japanese would break it anywhere, "水路 / 誌"). Measured once, when the box is built. */
	FSlateFontInfo Fit(const FText& T, int32 Size, const char* Face, float Width, int32 MinSize)
	{
		FSlateFontInfo Out = LyudUI::Font(Size, Face);
		if (!FSlateApplication::IsInitialized())
		{
			return Out;
		}
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FString Line = T.ToString();
		for (int32 Smaller = Size - 1; Smaller >= MinSize && Measure->Measure(Line, Out).X > Width; --Smaller)
		{
			Out = LyudUI::Font(Smaller, Face);
		}
		return Out;
	}
}

void SLyudHud::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Language = LyudText::Language();
	SetVisibility(EVisibility::HitTestInvisible);
	MaskBrush = MakeShared<FSlateBrush>();
	if (ULyudGameScreen* O = Owner.Get())
	{
		if (UTexture2D* Tex = O->BinocularsMask())
		{
			MaskBrush->SetResourceObject(Tex);
		}
	}
	TWeakObjectPtr<ULyudGameScreen> WeakOwner = Owner;

	ChildSlot
	[
		SNew(SOverlay)
		// the binoculars: two round lenses, dark around them
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(MaskBrush.Get())
			.Visibility_Lambda([WeakOwner]() { return WeakOwner.IsValid() && WeakOwner->BinocularsAmount() > 0.01f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.ColorAndOpacity_Lambda([WeakOwner]() { return FLinearColor(1.f, 1.f, 1.f, WeakOwner.IsValid() ? FMath::SmoothStep(0.f, 1.f, WeakOwner->BinocularsAmount()) : 0.f); })
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0, 22, 26, 0))
		[
			// (420: a quest's step in Japanese, which wraps anywhere, takes one line more seldom)
			SNew(SBox).WidthOverride(QuestColumn)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(12, 5))
					[
						SNew(STextBlock).Font(LyudUI::Font(16)).ColorAndOpacity(LyudUI::Bright).ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f))
						.Text(this, &SLyudHud::ClockText)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)[SAssignNew(QuestBox, SVerticalBox)]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(26, 22, 0, 0))
		[
			SNew(SBox).WidthOverride(ToastColumn)[SAssignNew(ToastBox, SVerticalBox)]
		]
		// first steps' hints: bottom centre, over the use prompt (bottom 120), the talk panel's top (about bottom 200) and
		// subtitles; lifted higher while any of them stands taller (HintLift, LyudHudLayout)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom)
		[
			SAssignNew(HintBox, SBox).Padding(this, &SLyudHud::HintPadding)
		]
	];
	RefreshQuest();
}

FText SLyudHud::ClockText() const
{
	// the text changes once a game minute (or with the language): build it only then, not every paint
	const ULyudGameScreen* O = Owner.Get();
	const FDateTime Now = UGameCalendar::NowIn(O ? O->GetWorld() : nullptr);
	const int64 Minute = Now.GetTicks() / ETimespan::TicksPerMinute;
	const FString& Lang = LyudText::Language();
	if (Minute != ClockMinute || Lang != ClockLanguage)
	{
		ClockMinute = Minute;
		ClockLanguage = Lang;
		ClockCache = LyudUIText::DateTime(Now);
	}
	return ClockCache;
}

void SLyudHud::RefreshQuest()
{
	const ULyudQuests* Q = ULyudQuests::Get(Owner.Get());
	const FName Quest = Q ? Q->ShownQuest() : FName();
	// what the box would show: rebuilt (and faded in) only when that changes, not on every quest event
	FString Shown;
	TArray<TPair<FText, bool>, TInlineAllocator<8>> Steps;
	FText Title;
	if (!Quest.IsNone())
	{
		Title = ULyudQuests::QuestTitle(Quest);
		Shown = Title.ToString();
		for (const TPair<const FLyudQuestObjective*, int32>& O : Q->CurrentObjectives(Quest))
		{
			const bool bMet = O.Value >= O.Key->Need;
			Steps.Emplace(ULyudQuests::ObjectiveText(Quest, *O.Key, O.Value), bMet);
			Shown += TEXT("\n");
			Shown += Steps.Last().Key.ToString();
			Shown += bMet ? TEXT("+") : TEXT("-");
		}
	}
	if (Shown.Equals(QuestShown, ESearchCase::CaseSensitive) && QuestBox->NumSlots() == (Quest.IsNone() ? 0 : 1))
	{
		return;
	}
	QuestShown = Shown;
	QuestBox->ClearChildren();
	if (Quest.IsNone())
	{
		return;
	}
	// The box is as wide as its words (right-aligned) up to the column's width: the lines wrap at a fixed width, not
	// AutoWrapText, which in a box sized by its own words takes last frame's width and can break a short title
	// ("目覚 / め") or a Japanese word in two.
	const float WrapAt = QuestColumn - 24.f;
	TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	Lines->AddSlot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(STextBlock).Text(Title).Font(LyudHudFit::Fit(Title, 15, "Bold", WrapAt, 12)).ColorAndOpacity(LyudUI::Text).Justification(ETextJustify::Right).WrapTextAt(WrapAt)
		.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.4f))
	];
	for (const TPair<FText, bool>& Step : Steps)
	{
		Lines->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 2, 0, 0)
		[
			SNew(STextBlock).Text(Step.Key).Font(LyudUI::Font(14)).WrapTextAt(WrapAt).Justification(ETextJustify::Right)
			.ColorAndOpacity(Step.Value ? LyudUI::Faint : LyudUI::Body)
		];
	}
	// a new step slides in from the right edge it sits against
	QuestBox->AddSlot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(SLyudFade).Duration(0.3f).Offset(FVector2f(16.f, 0.f))
		[
			SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(12, 7))[Lines]
		]
	];
}

FText SLyudHud::ItemWords(FName Id, int32 Count)
{
	const FString Name = ULyudInventory::ItemName(Id).ToString();
	return Count > 1 ? LyudText::Get(TEXT("ui.toast.items"), { FStringFormatArg(Name), FStringFormatArg(Count) })
	                 : LyudText::Get(TEXT("ui.toast.item"), { FStringFormatArg(Name) });
}

FText SLyudHud::NewQuestWords(const FToast& T)
{
	if (T.Titles.Num() <= 1)
	{
		return LyudText::Get(TEXT("ui.toast.quest_new"), { FStringFormatArg(T.Titles.Num() == 1 ? T.Titles[0] : FString()) });
	}
	return LyudText::Get(TEXT("ui.toast.quests_new"), { FStringFormatArg(FString::Join(T.Titles, *LyudText::Get(TEXT("ui.toast.list_sep")).ToString())) });
}

SLyudHud::FToast& SLyudHud::AddPending()
{
	while (Pending.Num() >= MaxPending)
	{
		const int32 Drop = Pending.IndexOfByPredicate([](const FToast& T) { return !IsQuestKind(T.Kind); });
		Pending.RemoveAt(Drop == INDEX_NONE ? 0 : Drop);
	}
	return Pending.AddDefaulted_GetRef();
}

void SLyudHud::Toast(const FText& T, bool bQuest)
{
	const FString Words = T.ToString();
	const double Now = FPlatformTime::Seconds();
	// the same words still up (a door's "locked" pressed twice): that note stays up longer, no second one
	for (FToast& Old : Toasts)
	{
		if (Old.Words.Equals(Words, ESearchCase::CaseSensitive) && Old.Life->Left(Now) > 1.2)
		{
			Old.Life->Born = Now;
			return;
		}
	}
	for (const FToast& Old : Pending)
	{
		if (Old.Words.Equals(Words, ESearchCase::CaseSensitive))
		{
			return;
		}
	}
	FToast& New = AddPending();
	New.Kind = bQuest ? ELyudToast::Quest : ELyudToast::Note;
	New.Words = Words;
	New.Headline = T;
}

void SLyudHud::QuestToast(ELyudToast Kind, const FText& Headline, const FText& Step)
{
	FToast& New = AddPending();
	New.Kind = Kind;
	New.Words = Headline.ToString();
	New.Headline = Headline;
	New.Step = Step;
}

void SLyudHud::NewQuestToast(const FString& Title, const FText& Step)
{
	// begun in the same moment as the one before it (a quest's reward starts several): one note names them all
	if (Pending.Num() > 0 && Pending.Last().Kind == ELyudToast::QuestNew)
	{
		FToast& Last = Pending.Last();
		Last.Titles.Add(Title);
		Last.Step = FText::GetEmpty();
		Last.Headline = NewQuestWords(Last);
		Last.Words = Last.Headline.ToString();
		return;
	}
	FToast& New = AddPending();
	New.Kind = ELyudToast::QuestNew;
	New.Titles.Add(Title);
	New.Headline = NewQuestWords(New);
	New.Words = New.Headline.ToString();
	New.Step = Step;
}

void SLyudHud::ItemToast(FName Id, int32 Count)
{
	const double Now = FPlatformTime::Seconds();
	// the same thing again while its note is up (a handful of berries one by one): the note counts up and nudges in again
	for (FToast& Old : Toasts)
	{
		if (Old.Kind == ELyudToast::Item && Old.Item == Id && Old.Life->Left(Now) > 1.2)
		{
			Old.Count += Count;
			Old.Headline = ItemWords(Id, Old.Count);
			Old.Words = Old.Headline.ToString();
			Old.Life->Born = Now;
			if (Old.Line)
			{
				Old.Line->SetText(Old.Headline);
			}
			if (Old.Fade)
			{
				Old.Fade->Restart();
			}
			return;
		}
	}
	for (FToast& Old : Pending)
	{
		if (Old.Kind == ELyudToast::Item && Old.Item == Id)
		{
			Old.Count += Count;
			Old.Headline = ItemWords(Id, Old.Count);
			Old.Words = Old.Headline.ToString();
			return;
		}
	}
	FToast& New = AddPending();
	New.Kind = ELyudToast::Item;
	New.Item = Id;
	New.Count = Count;
	New.Headline = ItemWords(Id, Count);
	New.Words = New.Headline.ToString();
}

void SLyudHud::ShowToast(FToast& T)
{
	const bool bQuest = IsQuestKind(T.Kind);
	const double Now = FPlatformTime::Seconds();
	T.Life = MakeShared<FLife>();
	T.Life->Born = Now;
	// a note with a step under it has two lines to read
	T.Life->Seconds = bQuest ? QuestToastLife + (T.Step.IsEmpty() ? 0.0 : 1.5) : ToastLife;
	TSharedRef<FLife> Life = T.Life.ToSharedRef();
	// out over the last second (the way in is the slide's)
	auto FadeOut = [Life]() { return FLinearColor(1, 1, 1, FMath::Clamp(Life->Left(FPlatformTime::Seconds()) / 1.0, 0.0, 1.0)); };
	// a plate as wide as its words, up to the column's width (less the bar and padding): wrapped at a fixed width, not
	// AutoWrapText (last frame's width in a box sized by its words: a short Japanese title could break in two)
	const float WrapAt = ToastColumn - 40.f;
	TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(T.Line, STextBlock).Text(T.Headline).Font(LyudHudFit::Fit(T.Headline, bQuest ? 16 : 15, bQuest ? "Bold" : "Regular", WrapAt, 13))
			.ColorAndOpacity(bQuest ? LyudUI::Text : LyudUI::Body).WrapTextAt(WrapAt)
			.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.4f))
		];
	if (!T.Step.IsEmpty())
	{
		// what the quest waits for now: the note says it, not only that something changed
		Words->AddSlot().AutoHeight().Padding(0, 2, 0, 0)
		[
			SNew(STextBlock).Text(T.Step).Font(LyudUI::Font(14)).ColorAndOpacity(LyudUI::Body).WrapTextAt(WrapAt)
			.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.4f))
		];
	}
	TSharedRef<SWidget> Plate = SNew(SBox).Padding(FMargin(0, 0, 0, 6)).HAlign(HAlign_Left)
		[
			// slides in from the left while it fades in; the toasts already up stay where they are
			SAssignNew(T.Fade, SLyudFade).Duration(0.28f).Offset(FVector2f(-28.f, 0.f))
			[
				SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(bQuest ? 0 : 12, 6, 14, 6))
				.ColorAndOpacity_Lambda(FadeOut).BorderBackgroundColor_Lambda([FadeOut]() { return FSlateColor(FadeOut()); })
				[
					SNew(SHorizontalBox)
					// a quest's news: a warm bar in front (a done quest's in the green of a tick)
					+ SHorizontalBox::Slot().AutoWidth().Padding(8, 1, 10, 1)
					[
						SNew(SBox).WidthOverride(3).Visibility(bQuest ? EVisibility::Visible : EVisibility::Collapsed)
						[
							SNew(SBorder).BorderImage(LyudUI::RoundBrush()).BorderBackgroundColor(T.Kind == ELyudToast::QuestDone ? LyudUI::Good : LyudUI::Text)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Words]
				]
			]
		];
	T.Widget = Plate;
	ToastBox->AddSlot().AutoHeight()[Plate];
	ULyudGameScreen* O = Owner.Get();
	if (T.Kind == ELyudToast::QuestDone)
	{
		ULyudSoundscapeSubsystem::PlayUI(O, ELyudUISound::Done);
	}
	ULyudSoundscapeSubsystem::PlayUI(O, bQuest ? ELyudUISound::Quest : ELyudUISound::Note);
}

void SLyudHud::Hint(const TArray<FText>& Chips, float Seconds)
{
	if (!HintBox || Chips.IsEmpty())
	{
		return;
	}
	// a new plate comes up clear of what is under it (no slide from where the last one stood)
	HintLift = FMath::Max(HintRest, LyudHudLayout::BottomTop() + HintMargin);
	HintLife = MakeShared<FLife>();
	HintLife->Born = FPlatformTime::Seconds();
	HintLife->Seconds = FMath::Max(1.0, (double)Seconds);
	TSharedRef<FLife> Life = HintLife.ToSharedRef();
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 I = 0; I < Chips.Num(); ++I)
	{
		// "W A S D — идти" / "J：任務": the key as a cap, the words after it
		const FString Line = Chips[I].ToString();
		FString Key, Rest;
		if (!Line.Split(TEXT(" \u2014 "), &Key, &Rest) && !Line.Split(TEXT("\uFF1A"), &Key, &Rest))
		{
			Key.Reset();
			Rest = Line;
		}
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(I > 0 ? 22.f : 0.f, 0.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBorder).BorderImage(LyudUI::KeyCapBrush()).Padding(FMargin(7.f, 1.f, 7.f, 2.f))
				.Visibility(Key.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
				[
					SNew(STextBlock).Text(FText::FromString(Key)).Font(LyudUI::Font(14, "Bold")).ColorAndOpacity(LyudUI::Text)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Rest)).Font(LyudUI::Font(16)).ColorAndOpacity(LyudUI::Bright)
				.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.5f))
			]
		];
	}
	// rises in softly; goes over its last 0.6 s (EndHint shortens its life to that)
	auto FadeOut = [Life]() { return FLinearColor(1, 1, 1, FMath::Clamp(Life->Left(FPlatformTime::Seconds()) / 0.6, 0.0, 1.0)); };
	TSharedRef<SWidget> Plate = SNew(SLyudFade).Duration(0.45f).Offset(FVector2f(0.f, 10.f))
		[
			SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(16.f, 9.f, 18.f, 9.f))
			.ColorAndOpacity_Lambda(FadeOut).BorderBackgroundColor_Lambda([FadeOut]() { return FSlateColor(FadeOut()); })
			[Row]
		];
	HintBox->SetContent(Plate);
}

void SLyudHud::EndHint()
{
	if (HintLife.IsValid())
	{
		const double Now = FPlatformTime::Seconds();
		HintLife->Seconds = FMath::Min(HintLife->Seconds, (Now - HintLife->Born) + 0.6);
	}
}

FMargin SLyudHud::HintPadding() const
{
	return FMargin(0.f, 0.f, 0.f, HintLift);
}

void SLyudHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const double Now = FPlatformTime::Seconds();
	// the hint stands clear of the prompt, the talk panel and subtitles under it: above the highest one up, with a margin
	// (eased, so a prompt coming up under a hint moves it, not jolts it); at rest where it always stood
	if (HintLife.IsValid())
	{
		const float Wanted = FMath::Max(HintRest, LyudHudLayout::BottomTop() + HintMargin);
		HintLift = FMath::FInterpTo(HintLift, Wanted, InDeltaTime, 14.f);
	}
	for (int32 I = Toasts.Num() - 1; I >= 0; --I)
	{
		if (Toasts[I].Life->Left(Now) <= 0.0)
		{
			ToastBox->RemoveSlot(Toasts[I].Widget.ToSharedRef());
			Toasts.RemoveAt(I);
		}
	}
	// the next waiting note, one at a time
	if (Pending.Num() > 0 && Now - LastToastAt >= ToastGap)
	{
		LastToastAt = Now;
		FToast Next = MoveTemp(Pending[0]);
		Pending.RemoveAt(0);
		ShowToast(Next);
		Toasts.Add(MoveTemp(Next));
		// too many up: a plain note goes first, a quest's news last
		while (Toasts.Num() > MaxToasts)
		{
			int32 Drop = Toasts.IndexOfByPredicate([](const FToast& T) { return !IsQuestKind(T.Kind); });
			Drop = Drop == INDEX_NONE ? 0 : Drop;
			ToastBox->RemoveSlot(Toasts[Drop].Widget.ToSharedRef());
			Toasts.RemoveAt(Drop);
		}
	}
	if (HintLife.IsValid() && HintLife->Left(Now) <= 0.0)
	{
		HintLife.Reset();
		HintBox->SetContent(SNullWidget::NullWidget);
	}
	if (Language != LyudText::Language())
	{
		Language = LyudText::Language();
		RefreshQuest();
	}
}

namespace LyudHudLayout
{
	struct FBottomPiece
	{
		TWeakPtr<SWidget> Piece;
		float Bottom = 0.f;
		TFunction<bool()> IsUp;
	};

	static TArray<FBottomPiece>& BottomPieces()
	{
		static TArray<FBottomPiece> Pieces;
		return Pieces;
	}

	void AddBottomPiece(const TSharedRef<SWidget>& Piece, float Bottom, TFunction<bool()> IsUp)
	{
		TArray<FBottomPiece>& Pieces = BottomPieces();
		Pieces.RemoveAll([](const FBottomPiece& P) { return !P.Piece.IsValid(); });
		FBottomPiece& Added = Pieces.AddDefaulted_GetRef();
		Added.Piece = Piece;
		Added.Bottom = Bottom;
		Added.IsUp = MoveTemp(IsUp);
	}

	float BottomTop()
	{
		float Top = 0.f;
		for (const FBottomPiece& P : BottomPieces())
		{
			const TSharedPtr<SWidget> W = P.Piece.Pin();
			if (!W || !(P.IsUp ? P.IsUp() : W->GetVisibility().IsVisible()))
			{
				continue;
			}
			Top = FMath::Max(Top, P.Bottom + static_cast<float>(W->GetDesiredSize().Y));
		}
		return Top;
	}
}

#include "UI/SLyudHud.h"

#include "Engine/Texture2D.h"
#include "LyudText.h"
#include "Plants/GameCalendar.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIStyle.h"
#include "UI/LyudUIText.h"
#include "UI/SLyudFade.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


namespace
{
	const double ToastLife = 6.0;
	const double QuestToastLife = 8.0;
	const int32 MaxToasts = 4;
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
			SNew(SBox).WidthOverride(360.f)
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
			SNew(SBox).WidthOverride(460.f)[SAssignNew(ToastBox, SVerticalBox)]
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
	TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
	Lines->AddSlot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(STextBlock).Text(Title).Font(LyudUI::Font(15, "Bold")).ColorAndOpacity(LyudUI::Text).Justification(ETextJustify::Right).AutoWrapText(true)
		.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.4f))
	];
	for (const TPair<FText, bool>& Step : Steps)
	{
		Lines->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 2, 0, 0)
		[
			SNew(STextBlock).Text(Step.Key).Font(LyudUI::Font(14)).AutoWrapText(true).Justification(ETextJustify::Right)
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

void SLyudHud::Toast(const FText& T, bool bQuest)
{
	const double Born = FPlatformTime::Seconds();
	const double Life = bQuest ? QuestToastLife : ToastLife;
	// out over the last second (the way in is the slide's)
	auto FadeOut = [Born, Life]() { const double Left = Life - (FPlatformTime::Seconds() - Born);
		return FLinearColor(1, 1, 1, FMath::Clamp(Left / 1.0, 0.0, 1.0)); };
	TSharedRef<SWidget> Widget = SNew(SBox).Padding(FMargin(0, 0, 0, 6)).HAlign(HAlign_Left)
		[
			// slides in from the left while it fades in; the toasts already up stay where they are
			SNew(SLyudFade).Duration(0.28f).Offset(FVector2f(-28.f, 0.f))
			[
				SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(bQuest ? 0 : 12, 6, 14, 6))
				.ColorAndOpacity_Lambda(FadeOut).BorderBackgroundColor_Lambda([FadeOut]() { return FSlateColor(FadeOut()); })
				[
					SNew(SHorizontalBox)
					// a quest's news: a warm bar in front
					+ SHorizontalBox::Slot().AutoWidth().Padding(8, 1, 10, 1)
					[
						SNew(SBox).WidthOverride(3).Visibility(bQuest ? EVisibility::Visible : EVisibility::Collapsed)
						[
							SNew(SBorder).BorderImage(LyudUI::RoundBrush()).BorderBackgroundColor(LyudUI::Text)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(T).Font(LyudUI::Font(bQuest ? 16 : 15, bQuest ? "Bold" : "Regular"))
						.ColorAndOpacity(bQuest ? LyudUI::Text : LyudUI::Body).AutoWrapText(true)
						.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.4f))
					]
				]
			]
		];
	Toasts.Add({ T, bQuest, Born, Widget });
	ToastBox->AddSlot().AutoHeight()[Widget];
	while (Toasts.Num() > MaxToasts)
	{
		ToastBox->RemoveSlot(Toasts[0].Widget.ToSharedRef());
		Toasts.RemoveAt(0);
	}
}

void SLyudHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const double Now = FPlatformTime::Seconds();
	for (int32 I = Toasts.Num() - 1; I >= 0; --I)
	{
		const FToast& Old = Toasts[I];
		if (Now - Old.Born > (Old.bQuest ? QuestToastLife : ToastLife))
		{
			ToastBox->RemoveSlot(Old.Widget.ToSharedRef());
			Toasts.RemoveAt(I);
		}
	}
	if (Language != LyudText::Language())
	{
		Language = LyudText::Language();
		RefreshQuest();
	}
}

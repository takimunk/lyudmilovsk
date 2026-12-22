#include "UI/SLyudDiary.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "BirdTame.h"
#include "Animals/AnimalFriends.h"
#include "Birds/BirdBook.h"
#include "Birds/BirdSpecies.h"
#include "Books/LyudBooks.h"
#include "Fishing/LyudFishBook.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Music/LyudInstruments.h"
#include "Plants/GameCalendar.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "UI/LyudBirdGuide.h"
#include "UI/LyudDayLog.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIText.h"
#include "UI/LyudUIStyle.h"
#include "UI/SLyudMapView.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


/** The live spread's keyboard and gamepad targets while it is being built (null otherwise: the pictures of the pages). */
static FLyudDiaryPad* GLyudDiaryPadCollect = nullptr;

namespace
{
	/** How many targets the live spread has so far (where a list's run starts). */
	int32 DiaryPadMark()
	{
		return GLyudDiaryPadCollect ? GLyudDiaryPadCollect->Targets.Num() : 0;
	}

	/** The targets made since First are one list (Columns 1) or grid. */
	void DiaryPadRun(int32 First, int32 Columns)
	{
		if (GLyudDiaryPadCollect && GLyudDiaryPadCollect->Targets.Num() > First)
		{
			FLyudDiaryPad::FRun& R = GLyudDiaryPadCollect->Runs.AddDefaulted_GetRef();
			R.First = First;
			R.End = GLyudDiaryPadCollect->Targets.Num();
			R.Columns = FMath::Max(1, Columns);
		}
	}

	TAutoConsoleVariable<float> CVarPictureScale(TEXT("lyud.Diary.PictureScale"), 1.5f,
		TEXT("The pictures of the diary's pages (the 3D book, a turning page): render-target pixels per design unit."));
	TAutoConsoleVariable<int32> CVarPictureGamma(TEXT("lyud.Diary.PictureGamma"), 0,
		TEXT("1: the page pictures are drawn with gamma correction (if the turning page looks lighter or darker than the page)."));

	uint32 SeedOf(const FString& S)
	{
		return GetTypeHash(S) | 1u;
	}

	uint32 SeedOf(FName N, uint32 Salt = 0)
	{
		return (GetTypeHash(N) ^ (Salt * 2654435761u)) | 1u;
	}

	TSharedRef<STextBlock> Words(const FText& T, float Size, const FLinearColor& Color, bool bBold = false, bool bWrap = false)
	{
		return SNew(STextBlock).Text(T).Font(LyudDiary::Hand(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(bWrap);
	}

	TSharedRef<STextBlock> DiaryKey(const TCHAR* K, float Size, const FLinearColor& Color, bool bBold = false, bool bWrap = false)
	{
		return Words(LyudText::Get(K), Size, Color, bBold, bWrap);
	}

	/** A word with a hand-drawn mark on it (a title underlined twice, a done task struck through). */
	TSharedRef<SWidget> Marked(TSharedRef<SWidget> W, LyudDiary::EMark Kind, const FLinearColor& Color, uint32 Seed, float Thickness = 2.2f)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()[W]
			+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(Kind).Color(Color).Seed(Seed).Thickness(Thickness)];
	}

	TSharedRef<SWidget> Title(const FText& T)
	{
		return SNew(SBox).Padding(FMargin(0, 0, 0, 18)).HAlign(HAlign_Left)
		[
			Marked(Words(T, 50.f, LyudDiary::Ink, true), LyudDiary::EMark::DoubleUnderline, LyudDiary::InkSoft, SeedOf(T.ToString()), 2.6f)
		];
	}

	TSharedRef<SWidget> Subtitle(const FText& T)
	{
		return SNew(SBox).Padding(FMargin(0, 10, 0, 8)).HAlign(HAlign_Left)
		[
			Marked(Words(T, 34.f, LyudDiary::Pencil, true), LyudDiary::EMark::Underline, LyudDiary::PencilFaint, SeedOf(T.ToString()) + 3, 1.6f)
		];
	}

	/** bWrap only where the link is given a width (a filled slot): in a wrap box a wrapping text shrinks to its last width. */
	TSharedRef<SWidget> Link(const FText& T, TFunction<void()> Do, uint32 Seed, float Size = 30.f, bool bWrap = false)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(bWrap ? VAlign_Top : VAlign_Center)[Words(FText::FromString(TEXT("→ ")), Size, LyudDiary::InkSoft)];
		if (bWrap)
		{
			Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Top)[Words(T, Size, LyudDiary::Ink, true, true)];
		}
		else
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Words(T, Size, LyudDiary::Ink, true)];
		}
		return SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Underline).Seed(Seed)
			.OnClicked_Lambda([Do]() { Do(); })
			[
				SNew(SBox).Padding(FMargin(4, 0))[Row]
			];
	}

	/** A pencil sketch of an item; the coloured icon, pale, when it has no sketch yet. */
	TSharedRef<SWidget> Sketch(ULyudInventoryUI* UI, FName Id, float Size)
	{
		const FSlateBrush* B = Id.IsNone() ? nullptr : LyudDiary::SketchBrush(Id);
		TSharedRef<SWidget> Img = B ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(B))
			: UI && !Id.IsNone() ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(UI->IconBrush(Id)).ColorAndOpacity(FLinearColor(1.f, 0.96f, 0.88f, 0.85f)))
			: StaticCastSharedRef<SWidget>(SNew(SSpacer));
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[Img];
	}

	/** A list that scrolls; with a key, it keeps its place in the diary's state across the rebuilds (a click rebuilds the spread). */
	TSharedRef<SWidget> Scroll(TSharedRef<SWidget> W, const TSharedPtr<FLyudDiaryState>& St = nullptr, FName ScrollKey = NAME_None)
	{
		if (!St.IsValid() || ScrollKey.IsNone())
		{
			return SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[W];
		}
		TWeakPtr<FLyudDiaryState> WeakSt = St;
		TSharedRef<SScrollBox> Box = SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed)
			.OnUserScrolled_Lambda([WeakSt, ScrollKey](float Offset) { if (TSharedPtr<FLyudDiaryState> S = WeakSt.Pin()) { S->Scrolls.Add(ScrollKey, Offset); } })
			+ SScrollBox::Slot()[W];
		if (const float* Was = St->Scrolls.Find(ScrollKey))
		{
			Box->SetScrollOffset(*Was);
		}
		if (GLyudDiaryPadCollect)
		{
			GLyudDiaryPadCollect->Scrolls.Emplace(ScrollKey, Box);
		}
		return Box;
	}

	const TCHAR* SectionKey(LyudDiary::ESection S)
	{
		switch (S)
		{
		case LyudDiary::ESection::Things: return TEXT("ui.diary.things");
		case LyudDiary::ESection::Quests: return TEXT("ui.diary.quests");
		case LyudDiary::ESection::Diary: return TEXT("ui.diary.diary");
		case LyudDiary::ESection::Birds: return TEXT("ui.diary.birds");
		default: return TEXT("ui.diary.map");
		}
	}
}

// ------------------------------------------------------------------ marks and buttons

void SLyudInkMark::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	Color = InArgs._Color;
	Thickness = InArgs._Thickness;
	Seed = InArgs._Seed;
	Show = InArgs._Show;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SLyudInkMark::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Show.Get(true))
	{
		LyudDiary::DrawMark(Out, LayerId, G, Kind, FVector2D::ZeroVector, G.GetLocalSize(), Color * InWidgetStyle.GetColorAndOpacityTint(), Thickness, Seed);
	}
	return LayerId + 1;
}

void SLyudInkButton::Construct(const FArguments& InArgs)
{
	HoverMark = InArgs._HoverMark;
	SelectedMark = InArgs._SelectedMark;
	bSelected = InArgs._Selected;
	Seed = InArgs._Seed;
	MarkColor = InArgs._MarkColor;
	SelectedColor = InArgs._SelectedColor;
	Inset = InArgs._Inset;
	OnClicked = InArgs._OnClicked;
	ChildSlot[InArgs._Content.Widget];
	if (InArgs._PadTarget && GLyudDiaryPadCollect)
	{
		GLyudDiaryPadCollect->Targets.Add(StaticCastSharedRef<SLyudInkButton>(AsShared()));
	}
}

void SLyudInkButton::SetPadCursor(bool bOn)
{
	if (bPadCursor != bOn)
	{
		bPadCursor = bOn;
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void SLyudInkButton::Press()
{
	// a copy: the press may rebuild the page this button is on
	FSimpleDelegate Do = OnClicked;
	Do.ExecuteIfBound();
}

int32 SLyudInkButton::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D Pos(Inset.Left, Inset.Top), Size = G.GetLocalSize() - FVector2D(Inset.Left + Inset.Right, Inset.Top + Inset.Bottom);
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	// the highlighter goes under the words, a circle or a box over them
	// and stays inside the button: its broad strokes would run onto the next row's words
	if (bSelected && SelectedMark == LyudDiary::EMark::Highlight)
	{
		Out.PushClip(FSlateClippingZone(G.MakeChild(Size + FVector2D(16.f, 0.f), FSlateLayoutTransform(Pos - FVector2D(8.f, 0.f))).ToPaintGeometry()));
		LyudDiary::DrawMark(Out, LayerId, G, SelectedMark, Pos, Size, SelectedColor * Tint, 3.f, Seed);
		Out.PopClip();
	}
	const int32 Top = SCompoundWidget::OnPaint(Args, G, MyCullingRect, Out, LayerId + 1, InWidgetStyle, bParentEnabled);
	if (bSelected && SelectedMark != LyudDiary::EMark::Highlight)
	{
		LyudDiary::DrawMark(Out, Top + 1, G, SelectedMark, Pos, Size, SelectedColor * Tint, 2.6f, Seed);
	}
	if ((IsHovered() || bPadCursor) && !(bSelected && SelectedMark == HoverMark))
	{
		LyudDiary::DrawMark(Out, Top + 1, G, HoverMark, Pos, Size, MarkColor * Tint * FLinearColor(1, 1, 1, bPressed ? 1.f : 0.75f), 2.f, Seed + 11);
	}
	if (bPadCursor)
	{
		// the game menu's focus ring, a little outside the mark, so a key's cursor reads the same on every screen
		const FVector2D RingPos = Pos - FVector2D(6.f, 4.f), RingSize = Size + FVector2D(12.f, 8.f);
		FSlateDrawElement::MakeBox(Out, Top + 2, G.ToPaintGeometry(FVector2f(RingSize), FSlateLayoutTransform(FVector2f(RingPos))), LyudUI::FocusRingBrush(),
			ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Tint.A));
	}
	return Top + 3;
}

FReply SLyudInkButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	if (E.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bPressed = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SLyudInkButton::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		return FReply::Unhandled();
	}
	bPressed = false;
	if (MyGeometry.IsUnderLocation(E.GetScreenSpacePosition()))
	{
		// a copy: the click may rebuild the page this button is on
		FSimpleDelegate Do = OnClicked;
		Do.ExecuteIfBound();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FCursorReply SLyudInkButton::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(EMouseCursor::Hand);
}

// ------------------------------------------------------------------ a spread

void SLyudDiarySpread::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Inventory = ULyudInventory::Get(Owner.Get());
	InventoryUI = ULyudInventoryUI::Get(Owner.Get());
	Spread = InArgs._Spread;
	State = InArgs._State.IsValid() ? InArgs._State : MakeShared<FLyudDiaryState>();
	PageNumber = InArgs._PageNumber;
	OnChanged = InArgs._OnChanged;

	TSharedRef<SWidget> L = SNew(SSpacer), R = SNew(SSpacer);
	switch (Spread.Section)
	{
	case LyudDiary::ESection::Things:
		L = ThingsLeft();
		R = ThingsRight();
		break;
	case LyudDiary::ESection::Quests:
		L = QuestsLeft();
		R = QuestsRight();
		break;
	case LyudDiary::ESection::Diary:
		if (Spread.Part >= State->DiarySpreads + State->DaySpreads + State->PeopleSpreads)
		{
			const int32 B = Spread.Part - State->DiarySpreads - State->DaySpreads - State->PeopleSpreads;
			if (B >= State->BookSpreads + State->CollectionSpreads)
			{
				// last: what he read and what he heard at the counters
				const int32 M = B - State->BookSpreads - State->CollectionSpreads;
				L = MemoryPage(M * 2);
				R = MemoryPage(M * 2 + 1);
			}
			else if (B >= State->BookSpreads)
			{
				// the sets of stamps and what each gave
				L = CollectionsPage((B - State->BookSpreads) * 2);
				R = CollectionsPage((B - State->BookSpreads) * 2 + 1);
			}
			else
			{
				// after the people: the books he read and the quotes he copied
				L = BooksPage(B * 2);
				R = BooksPage(B * 2 + 1);
			}
		}
		else if (Spread.Part >= State->DiarySpreads + State->DaySpreads)
		{
			// after the days: the people he knows
			const int32 P = Spread.Part - State->DiarySpreads - State->DaySpreads;
			L = PeoplePage(P * 2);
			R = PeoplePage(P * 2 + 1);
		}
		else if (Spread.Part >= State->DiarySpreads)
		{
			// after the entries: what each day was (docs/diary.md, Days)
			L = DaysPage((Spread.Part - State->DiarySpreads) * 2);
			R = DaysPage((Spread.Part - State->DiarySpreads) * 2 + 1);
		}
		else
		{
			L = DiaryPage(Spread.Part * 2);
			R = DiaryPage(Spread.Part * 2 + 1);
		}
		break;
	case LyudDiary::ESection::Birds:
		L = BirdsPage(Spread.Part * 2);
		R = BirdsPage(Spread.Part * 2 + 1);
		break;
	default:
		break;
	}
	if (Spread.Section == LyudDiary::ESection::Map)
	{
		ChildSlot
		[
			SNew(SBox).WidthOverride(LyudDiary::SpreadW).HeightOverride(LyudDiary::PageH)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[Page(false, SNew(SSpacer))]
					+ SHorizontalBox::Slot().AutoWidth()[Page(true, SNew(SSpacer))]
				]
				+ SOverlay::Slot()[MapSpread()]
			]
		];
		return;
	}
	ChildSlot
	[
		SNew(SBox).WidthOverride(LyudDiary::SpreadW).HeightOverride(LyudDiary::PageH)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Page(false, L)]
			+ SHorizontalBox::Slot().AutoWidth()[Page(true, R)]
		]
	];
}

TSharedRef<SWidget> SLyudDiarySpread::Page(bool bRight, TSharedRef<SWidget> Content)
{
	// the header: the date on the left page, the money on the right, in pencil; the page number at the foot
	const ULyudInventory* Inv = Inventory.Get();
	TSharedRef<SWidget> Head = bRight
		? StaticCastSharedRef<SWidget>(Words(LyudText::Get(TEXT("ui.inventory.money"), { FStringFormatArg(Inv ? Inv->Rubles : 0) }), 28.f, LyudDiary::Pencil))
		: StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(LyudDiary::Hand(28.f)).ColorAndOpacity(LyudDiary::Pencil)
			.Text(LyudUIText::DateTime(UGameCalendar::NowIn(Owner.IsValid() ? Owner->GetWorld() : nullptr))));
	return SNew(SBox).WidthOverride(LyudDiary::PageW).HeightOverride(LyudDiary::PageH)
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SImage).Image(LyudDiary::PaperBrush(bRight))]
		+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(bRight ? HAlign_Right : HAlign_Left).Padding(FMargin(LyudDiary::Margin + (bRight ? 0 : 24), 30, LyudDiary::Margin + (bRight ? 24 : 0), 0))
		[
			Head
		]
		+ SOverlay::Slot().Padding(FMargin(bRight ? LyudDiary::Margin + 20 : LyudDiary::Margin + 8, 96, bRight ? LyudDiary::Margin + 8 : LyudDiary::Margin + 20, 80))
		[
			Content
		]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(bRight ? HAlign_Right : HAlign_Left).Padding(FMargin(LyudDiary::Margin, 0, LyudDiary::Margin, 30))
		[
			Words(FText::AsNumber(PageNumber + (bRight ? 1 : 0)), 26.f, LyudDiary::PencilFaint)
		]
	];
}

// ------------------------------------------------------------------ things: what is worn, the chosen thing / what is in the pockets

TSharedRef<SWidget> SLyudDiarySpread::ThingsLeft()
{
	ULyudInventory* Inv = Inventory.Get();
	ULyudInventoryUI* UI = InventoryUI.Get();
	if (!Inv)
	{
		return SNew(SSpacer);
	}
	const TArray<TPair<FName, int32>> Held = Inv->Held();
	FName& Selected = State->SelectedItem;
	if (Selected.IsNone() || !Inv->Count(Selected))
	{
		Selected = Held.Num() ? Held[0].Key : FName();
	}

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("ui.diary.things")))];
	Box->AddSlot().AutoHeight()[Subtitle(LyudText::Get(TEXT("ui.diary.worn")))];

	// what is worn: two columns of slots
	TSharedRef<SWrapBox> Worn = SNew(SWrapBox).PreferredSize(LyudDiary::PageW - 2 * LyudDiary::Margin - 28).InnerSlotPadding(FVector2D(10.f, 6.f));
	for (const ELyudEquipSlot Slot : ULyudInventory::Slots())
	{
		const FName Id = Inv->InSlot(Slot);
		Worn->AddSlot()
		[
			SNew(SBox).WidthOverride(334.f)
			[
				SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Box).SelectedMark(LyudDiary::EMark::Highlight).Selected(!Id.IsNone() && Id == Selected).Seed(SeedOf(Id, 1))
				.MarkColor(LyudDiary::PencilFaint).Inset(FMargin(2.f))
				.OnClicked_Lambda([this, Id]() { if (!Id.IsNone()) { State->SelectedItem = Id; Changed(); } })
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Sketch(UI, Id, 64.f)]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(10, 0, 0, 0)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[Words(ULyudInventory::SlotName(Slot), 22.f, LyudDiary::PencilFaint)]
						+ SVerticalBox::Slot().AutoHeight()
						[
							Id.IsNone() ? StaticCastSharedRef<SWidget>(DiaryKey(TEXT("ui.inventory.slot_empty"), 28.f, LyudDiary::PencilFaint))
								: StaticCastSharedRef<SWidget>(Words(ULyudInventory::ItemName(Id), 28.f, LyudDiary::Ink, false, true))
						]
					]
				]
			]
		];
	}
	Box->AddSlot().AutoHeight()[Worn];

	// the chosen thing, drawn big, what it is and what can be done with it
	const FLyudItemDef* Def = ULyudInventory::FindDef(Selected);
	if (!Def)
	{
		Box->AddSlot().AutoHeight().Padding(0, 30, 0, 0)[DiaryKey(TEXT("ui.inventory.none_chosen"), 30.f, LyudDiary::PencilFaint, false, true)];
		return Box;
	}
	const FName Id = Def->Id;
	TWeakObjectPtr<ULyudInventory> WeakInv = Inventory;
	TWeakObjectPtr<ULyudInventoryUI> WeakUI = InventoryUI;
	TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(18.f, 4.f));
	auto AddAction = [&Actions, Id](const TCHAR* K, TFunction<void()> Do) { Actions->AddSlot()[Link(LyudText::Get(K), Do, SeedOf(Id, 7))]; };
	if (Def->Kind == ELyudItemKind::Wear)
	{
		const bool bOn = Inv->IsWorn(Id);
		const ELyudEquipSlot Slot = Def->Slot;
		AddAction(bOn ? TEXT("ui.use.take_off") : TEXT("ui.use.put_on"), [WeakInv, Id, bOn, Slot]
		{
			if (ULyudInventory* I = WeakInv.Get())
			{
				bOn ? I->TakeOff(Slot) : (void)I->Wear(Id);
			}
		});
	}
	else if (Def->Kind == ELyudItemKind::Feed || Def->Kind == ELyudItemKind::Food || Def->Slot == ELyudEquipSlot::Hand)
	{
		const bool bInHand = Inv->EquippedItem() == Id;
		// a food comes up into the hand to be eaten there with the mouse (ULyudFoodSubsystem), so it says "eat" (docs/food.md)
		const TCHAR* TakeKey = Def->Kind == ELyudItemKind::Food ? TEXT("ui.use.eat") : TEXT("ui.use.equip");
		AddAction(bInHand ? TEXT("ui.use.unequip") : TakeKey, [WeakInv, WeakUI, Id, bInHand]
		{
			if (ULyudInventory* I = WeakInv.Get())
			{
				I->Equip(bInHand ? FName() : Id);
			}
			if (ULyudInventoryUI* U = WeakUI.Get(); U && !bInHand)
			{
				U->Close();
			}
		});
	}
	else if (Def->Kind == ELyudItemKind::Place)
	{
		AddAction(TEXT("ui.use.place"), [WeakUI, Id]
		{
			if (ULyudInventoryUI* U = WeakUI.Get())
			{
				U->Place(Id);
			}
		});
	}
	else if (Def->Kind == ELyudItemKind::Drink)
	{
		AddAction(TEXT("ui.use.drink"), [WeakUI, Id]
		{
			if (ULyudInventoryUI* U = WeakUI.Get())
			{
				U->Use(Id);
			}
		});
	}
	else if (Id == ULyudBirdGuide::ItemId)
	{
		// the guide is a book of its own: the diary goes back into the bag and the guide comes out
		AddAction(TEXT("ui.use.open_guide"), [WeakUI]
		{
			UWorld* World = WeakUI.IsValid() ? WeakUI->GetWorld() : nullptr;
			TWeakObjectPtr<UWorld> WeakWorld = World;
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(World))
			{
				Screen->CloseThen([WeakWorld] { if (ULyudBirdGuideScreen* Guide = ULyudBirdGuideScreen::Get(WeakWorld.Get())) { Guide->Open(); } });
			}
		});
	}
	else if (Id == ULyudBooks::ItemId)
	{
		// a library book: the one he has, or his books to choose from (docs/books.md)
		AddAction(TEXT("ui.use.read"), [WeakUI]
		{
			UWorld* World = WeakUI.IsValid() ? WeakUI->GetWorld() : nullptr;
			TWeakObjectPtr<UWorld> WeakWorld = World;
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(World))
			{
				Screen->CloseThen([WeakWorld] { if (ULyudBookScreen* Books = ULyudBookScreen::Get(WeakWorld.Get())) { Books->OpenReader(FString()); } });
			}
		});
	}
	else if (Id == ULyudInstruments::GuitarItem)
	{
		// his guitar: played where he stands, best by a bonfire (docs/instruments.md)
		AddAction(TEXT("ui.use.play"), [WeakUI]
		{
			UWorld* World = WeakUI.IsValid() ? WeakUI->GetWorld() : nullptr;
			TWeakObjectPtr<UWorld> WeakWorld = World;
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(World))
			{
				Screen->CloseThen([WeakWorld] { if (ULyudInstruments* Instr = ULyudInstruments::Get(WeakWorld.Get())) { Instr->Open(true); } });
			}
		});
	}
	else if (Id == ULyudFishBookScreen::ItemId)
	{
		// the angler's book, a book of its own like the bird guide (docs/fishing.md)
		AddAction(TEXT("ui.use.open_fishbook"), [WeakUI]
		{
			UWorld* World = WeakUI.IsValid() ? WeakUI->GetWorld() : nullptr;
			TWeakObjectPtr<UWorld> WeakWorld = World;
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(World))
			{
				Screen->CloseThen([WeakWorld] { if (ULyudFishBookScreen* Book = ULyudFishBookScreen::Get(WeakWorld.Get())) { Book->Open(); } });
			}
		});
	}
	// a line that is there only when it has words (an empty one would still take a line of the hand's height)
	auto Line = [](const FText& T, const FLinearColor& Color, bool bBold) -> TSharedRef<SWidget>
	{
		return T.IsEmpty() ? SNullWidget::NullWidget : StaticCastSharedRef<SWidget>(Words(T, 24.f, Color, bBold));
	};
	const FText Status = Inv->IsWorn(Id) ? LyudText::Get(TEXT("ui.inventory.badge_on"))
		: Inv->EquippedItem() == Id ? LyudText::Get(TEXT("ui.inventory.badge_hand")) : FText::GetEmpty();
	const int32 Have = Inv->Count(Id);
	const FText HowMany = Have > 1 ? LyudText::Get(TEXT("ui.inventory.count"), { FStringFormatArg(Have) }) : FText::GetEmpty();
	Box->AddSlot().AutoHeight().Padding(0, 26, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[Sketch(UI, Id, 190.f)]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(18, 6, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Marked(Words(ULyudInventory::ItemName(Id), 40.f, LyudDiary::Ink, true, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(Id, 3))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				Line(Def->Slot != ELyudEquipSlot::None ? ULyudInventory::SlotName(Def->Slot) : FText::GetEmpty(), LyudDiary::PencilFaint, false)
			]
			// worn or in the hand (green, as on its cell), and how many of it are in the pockets
			+ SVerticalBox::Slot().AutoHeight()[Line(Status, LyudDiary::Green, true)]
			+ SVerticalBox::Slot().AutoHeight()[Line(HowMany, LyudDiary::Pencil, false)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 12)[Words(ULyudInventory::ItemDescription(Id), 28.f, LyudDiary::Pencil, false, true)]
			+ SVerticalBox::Slot().AutoHeight()[Actions]
		]
	];
	return Box;
}

TSharedRef<SWidget> SLyudDiarySpread::ThingsRight()
{
	ULyudInventory* Inv = Inventory.Get();
	ULyudInventoryUI* UI = InventoryUI.Get();
	if (!Inv)
	{
		return SNew(SSpacer);
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 22, 0, 0)[Subtitle(LyudText::Get(TEXT("ui.diary.pockets")))];
	const TArray<TPair<FName, int32>> Held = Inv->Held();
	if (!Held.Num())
	{
		Box->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[DiaryKey(TEXT("ui.inventory.empty"), 30.f, LyudDiary::PencilFaint)];
		return Box;
	}
	TSharedRef<SWrapBox> Grid = SNew(SWrapBox).PreferredSize(LyudDiary::PageW - 2 * LyudDiary::Margin - 28).InnerSlotPadding(FVector2D(8.f, 10.f));
	// an item's name under its sketch: two lines of the cell's width at most (the hand's own line height is tall: pressed
	// together), a smaller hand for a long name
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const float NameW = 142.f;
	auto NameText = [&Measure, NameW](const FText& Name)
	{
		FString Str = Name.ToString();
		float Size = 24.f;
		float W = Measure->Measure(Str, LyudDiary::Hand(Size)).X;
		if (!Str.Contains(TEXT(" ")))
		{
			// no spaces (Japanese): broken by hand into two even lines, the second not starting with a small kana, a long
			// mark or a closing bracket, in a smaller hand until both lines fit (Slate's own breaking left a lone ツ or
			// a third line, clipped)
			// a break where the script changes (干し|ナナカマド, 穀物ミックス|「ハト」) is taken over an even one when both lines fit
			auto NoStart = [](TCHAR C) { return FString(TEXT("ーッャュョァィゥェォっゃゅょぁぃぅぇぉ」』）。、・")).Contains(FString(1, &C)); }; // lyud:not-text
			auto Script = [](TCHAR C) { return (C >= 0x30A0 && C <= 0x30FF) ? 1 : (C >= 0x3040 && C <= 0x309F) ? 2 : (C >= 0x4E00 && C <= 0x9FFF) ? 3 : 0; };
			int32 Best = -1;
			float BestW = W;
			bool bBestAtChange = false;
			for (int32 I = 1; W > NameW && I < Str.Len(); ++I)
			{
				const float Wide = FMath::Max(Measure->Measure(Str.Left(I), LyudDiary::Hand(Size)).X, Measure->Measure(Str.Mid(I), LyudDiary::Hand(Size)).X);
				const bool bAtChange = Script(Str[I - 1]) != Script(Str[I]) && Wide <= NameW;
				if (!NoStart(Str[I]) && (bAtChange && !bBestAtChange || (bAtChange == bBestAtChange && Wide < BestW)))
				{
					Best = I;
					BestW = Wide;
					bBestAtChange = bAtChange;
				}
			}
			if (Best > 0)
			{
				Str = Str.Left(Best) + TEXT("\n") + Str.Mid(Best);
				W = BestW;
			}
			while (Size > 17.f && W > NameW)
			{
				W *= (Size - 3.5f) / Size;
				Size -= 3.5f;
			}
		}
		else
		{
			while (Size > 17.f && W > 2.f * NameW * 0.92f)
			{
				Size -= 3.5f;
				W = Measure->Measure(Str, LyudDiary::Hand(Size)).X;
			}
		}
		constexpr float LineH = 0.8f;
		return SNew(SBox).MaxDesiredHeight(2.f * LineH * Measure->GetMaxCharacterHeight(LyudDiary::Hand(Size)) + 4.f).Clipping(EWidgetClipping::ClipToBounds)
		[
			SNew(STextBlock).Text(FText::FromString(Str)).Font(LyudDiary::Hand(Size)).ColorAndOpacity(LyudDiary::Ink).WrapTextAt(NameW).LineHeightPercentage(LineH)
			.WrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping).Justification(ETextJustify::Center)
		];
	};
	const int32 PadFirst = DiaryPadMark();
	for (const TPair<FName, int32>& P : Held)
	{
		const FName Id = P.Key;
		const bool bOn = Inv->IsWorn(Id) || Inv->EquippedItem() == Id;
		Grid->AddSlot()
		[
			SNew(SBox).WidthOverride(170.f).HeightOverride(224.f)
			[
				SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Box).SelectedMark(LyudDiary::EMark::Highlight).Selected(Id == State->SelectedItem).Seed(SeedOf(Id, 2))
				.MarkColor(LyudDiary::PencilFaint).SelectedColor(LyudDiary::Highlight).Inset(FMargin(10.f, 6.f))
				.OnClicked_Lambda([this, Id]() { State->SelectedItem = Id; Changed(); })
				[
					// worn or in the hand, and how many, on a line of their own above the sketch
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(8, 2, 8, 0)
					[
						SNew(SBox).HeightOverride(34.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
							[
								Words(bOn ? LyudText::Get(Inv->IsWorn(Id) ? TEXT("ui.inventory.badge_on") : TEXT("ui.inventory.badge_hand")) : FText::GetEmpty(), 22.f, LyudDiary::Green, true)
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								Words(P.Value > 1 ? FText::FromString(FString::Printf(TEXT("x%d"), P.Value)) : FText::GetEmpty(), 26.f, LyudDiary::Red, true)
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Sketch(UI, Id, 108.f)]
					// the name at the cell's width, two lines at most: AutoWrapText in a centred slot wraps at the text's own last
					// width, which for Japanese (no spaces) collapsed to a character a line running over the next row
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill).Padding(4, 2, 4, 0)
					[
						NameText(ULyudInventory::ItemName(Id))
					]
				]
			]
		];
	}
	// the cells a row (170 wide, 8 apart in the wrap box's width)
	DiaryPadRun(PadFirst, FMath::FloorToInt((LyudDiary::PageW - 2 * LyudDiary::Margin - 28 + 8.f) / 178.f));
	Box->AddSlot().FillHeight(1.f)[Scroll(Grid, State, TEXT("things"))];
	return Box;
}

// ------------------------------------------------------------------ quests: the list / the chosen one

TSharedRef<SWidget> SLyudDiarySpread::QuestsLeft()
{
	ULyudQuests* Quests = ULyudQuests::Get(Owner.Get());
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("ui.diary.quests")))];
	if (!Quests)
	{
		return Box;
	}
	TArray<FName> Active, Done;
	for (const bool bMain : { true, false })
	{
		for (const FLyudQuestProgress& P : Quests->Progress)
		{
			const FLyudQuestDef* D = ULyudQuests::FindDef(P.Quest);
			if (D && D->bMain == bMain)
			{
				(P.State == ELyudQuestState::Done ? Done : Active).AddUnique(P.Quest);
			}
		}
	}
	Active.RemoveAll([Quests](FName Q) { return Quests->State(Q) != ELyudQuestState::Active; });
	FName& Selected = State->SelectedQuest;
	if (Selected.IsNone() || Quests->State(Selected) == ELyudQuestState::Inactive)
	{
		Selected = Active.Num() ? Active[0] : Done.Num() ? Done[0] : FName();
	}
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	auto AddQuests = [&](const TArray<FName>& Qs, const TCHAR* Heading, bool bDone)
	{
		if (!Qs.Num())
		{
			return;
		}
		List->AddSlot().AutoHeight()[Subtitle(LyudText::Get(Heading))];
		for (const FName Q : Qs)
		{
			const FLyudQuestDef* D = ULyudQuests::FindDef(Q);
			const bool bMain = D && D->bMain;
			const bool bShown = Quests->ShownQuest() == Q;
			const FText Name = ULyudQuests::QuestTitle(Q);
			// a box to tick before each, the followed one with an arrow in the margin, the done ones ticked and struck through
			TSharedRef<SWidget> Box2 = SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Box).Color(LyudDiary::Pencil).Seed(SeedOf(Q, 4)).Thickness(1.8f)]
					+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Tick).Color(LyudDiary::Ink).Seed(SeedOf(Q, 5)).Thickness(3.f).Show(bDone)]
				];
			TSharedRef<SWidget> Label = Words(Name, bMain ? 34.f : 31.f, bDone ? LyudDiary::PencilFaint : LyudDiary::Ink, bMain, true);
			// an open quest says what it waits for now under its name, in pencil (the list reads as a to-do list, not
			// only titles); a done one is struck through and faint
			FText Step;
			if (!bDone)
			{
				for (const TPair<const FLyudQuestObjective*, int32>& O : Quests->CurrentObjectives(Q))
				{
					if (O.Key && O.Value < O.Key->Need)
					{
						Step = ULyudQuests::ObjectiveText(Q, *O.Key, O.Value);
						break;
					}
				}
			}
			TSharedRef<SWidget> Entry = Label;
			if (!Step.IsEmpty())
			{
				TSharedRef<SVerticalBox> TwoLines = SNew(SVerticalBox);
				TwoLines->AddSlot().AutoHeight()[Label];
				TwoLines->AddSlot().AutoHeight().Padding(2, 0, 0, 2)[Words(Step, 24.f, LyudDiary::Pencil, false, true)];
				Entry = TwoLines;
			}
			List->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SNew(SBox).WidthOverride(40.f).HeightOverride(22.f)
					[
						SNew(SLyudInkMark).Kind(LyudDiary::EMark::Arrow).Color(LyudDiary::Red).Seed(SeedOf(Q, 6)).Thickness(2.4f).Show(bShown)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(Step.IsEmpty() ? VAlign_Center : VAlign_Top).Padding(0, Step.IsEmpty() ? 0 : 8, 12, 0)[Box2]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Underline).SelectedMark(LyudDiary::EMark::Highlight).Selected(Q == Selected).Seed(SeedOf(Q, 8))
					.OnClicked_Lambda([this, Q]() { State->SelectedQuest = Q; Changed(); })
					[
						bDone ? Marked(Label, LyudDiary::EMark::Strike, LyudDiary::InkSoft, SeedOf(Q, 9), 1.8f) : Entry
					]
				]
			];
		}
	};
	const int32 PadFirst = DiaryPadMark();
	AddQuests(Active, TEXT("ui.diary.active"), false);
	AddQuests(Done, TEXT("ui.diary.done"), true);
	DiaryPadRun(PadFirst, 1);
	if (!Active.Num() && !Done.Num())
	{
		List->AddSlot().AutoHeight()[DiaryKey(TEXT("ui.journal.none"), 30.f, LyudDiary::PencilFaint)];
	}
	Box->AddSlot().FillHeight(1.f)[Scroll(List, State, TEXT("quests"))];
	return Box;
}

TSharedRef<SWidget> SLyudDiarySpread::QuestsRight()
{
	ULyudQuests* Quests = ULyudQuests::Get(Owner.Get());
	const FName Quest = State->SelectedQuest;
	const FLyudQuestDef* Def = ULyudQuests::FindDef(Quest);
	const FLyudQuestProgress* P = Quests ? Quests->FindProgress(Quest) : nullptr;
	if (!Def || !P)
	{
		return SNew(SSpacer);
	}
	const bool bActive = P->State == ELyudQuestState::Active;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[DiaryKey(Def->bMain ? TEXT("ui.diary.main") : TEXT("ui.diary.side"), 26.f, LyudDiary::PencilFaint)];
	Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
	[
		SNew(SBox).HAlign(HAlign_Left)[Marked(Words(ULyudQuests::QuestTitle(Quest), 44.f, LyudDiary::Ink, true, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(Quest, 10), 2.4f)]
	];
	Box->AddSlot().AutoHeight().Padding(0, 4, 0, 6)[Words(LyudText::Get(FString::Printf(TEXT("quest.%s.desc"), *Quest.ToString())), 28.f, LyudDiary::Pencil, false, true)];

	FName MarkerPlace;
	if (bActive)
	{
		Box->AddSlot().AutoHeight()[Subtitle(LyudText::Get(TEXT("ui.diary.now")))];
		int32 N = 0;
		for (const TPair<const FLyudQuestObjective*, int32>& O : Quests->CurrentObjectives(Quest))
		{
			const bool bMet = O.Value >= O.Key->Need;
			if (!bMet && MarkerPlace.IsNone())
			{
				MarkerPlace = O.Key->Place;
			}
			const uint32 S = SeedOf(Quest, 20 + N++);
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(4, 8, 14, 0)
				[
					SNew(SBox).WidthOverride(24.f).HeightOverride(24.f)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Box).Color(LyudDiary::Pencil).Seed(S).Thickness(1.8f)]
						+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Tick).Color(LyudDiary::Green).Seed(S + 1).Thickness(3.f).Show(bMet)]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)[Words(ULyudQuests::ObjectiveText(Quest, *O.Key, O.Value), 30.f, bMet ? LyudDiary::PencilFaint : LyudDiary::Ink, false, true)]
			];
		}
		TSharedRef<SWrapBox> Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(22.f, 4.f));
		TWeakObjectPtr<ULyudQuests> WeakQ = Quests;
		if (Quests->ShownQuest() != Quest)
		{
			Actions->AddSlot()[Link(LyudText::Get(TEXT("ui.journal.track")), [WeakQ, Quest] { if (ULyudQuests* Q = WeakQ.Get()) { Q->Tracked = Quest; Q->OnChanged.Broadcast(); } }, SeedOf(Quest, 30))];
		}
		if (!MarkerPlace.IsNone())
		{
			TWeakObjectPtr<ULyudGameScreen> WeakOwner = Owner;
			Actions->AddSlot()[Link(LyudText::Get(TEXT("ui.journal.on_map")), [WeakOwner, MarkerPlace] { if (ULyudGameScreen* O = WeakOwner.Get()) { O->ShowOnMap(MarkerPlace); } }, SeedOf(Quest, 31))];
		}
		Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Actions];
	}

	TSharedRef<SVerticalBox> Story = SNew(SVerticalBox);
	for (const FLyudJournalEntry& E : Quests->Entries)
	{
		if (E.Quest != Quest)
		{
			continue;
		}
		Story->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Words(LyudUIText::Date(E.When), 22.f, LyudDiary::PencilFaint)]
			+ SVerticalBox::Slot().AutoHeight()[Words(E.Text(), 28.f, LyudDiary::Ink, false, true)]
		];
	}
	Box->AddSlot().AutoHeight()[Subtitle(LyudText::Get(TEXT("ui.diary.story")))];
	Box->AddSlot().FillHeight(1.f)[Scroll(Story, State, FName(*(TEXT("story.") + Quest.ToString())))];
	return Box;
}

// ------------------------------------------------------------------ the diary: entries by day, oldest first

TSharedRef<SWidget> SLyudDiarySpread::DiaryPage(int32 PageIndex)
{
	ULyudQuests* Quests = ULyudQuests::Get(Owner.Get());
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("ui.diary.diary")))];
	}
	if (!Quests || !State->DiaryPages.IsValidIndex(PageIndex))
	{
		if (PageIndex == 0)
		{
			Box->AddSlot().AutoHeight()[DiaryKey(TEXT("ui.journal.diary_empty"), 30.f, LyudDiary::PencilFaint)];
		}
		return Box;
	}
	FDateTime Day;
	const TArray<int32>& On = State->DiaryPages[PageIndex];
	// a page that goes on with the day of the page before does not repeat its date
	if (On.Num() && On[0] > 0 && Quests->Entries.IsValidIndex(On[0] - 1))
	{
		Day = Quests->Entries[On[0] - 1].When.GetDate();
	}
	for (const int32 I : On)
	{
		if (!Quests->Entries.IsValidIndex(I))
		{
			continue;
		}
		const FLyudJournalEntry& E = Quests->Entries[I];
		if (E.When.GetDate() != Day)
		{
			Day = E.When.GetDate();
			const FText D = LyudUIText::Date(E.When);
			Box->AddSlot().AutoHeight().Padding(0, 14, 0, 6).HAlign(HAlign_Left)[Marked(Words(D, 36.f, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(D.ToString()))];
		}
		TSharedRef<SVerticalBox> Line = SNew(SVerticalBox);
		if (!E.Quest.IsNone())
		{
			Line->AddSlot().AutoHeight()[Words(ULyudQuests::QuestTitle(E.Quest), 22.f, LyudDiary::PencilFaint)];
		}
		Line->AddSlot().AutoHeight()[Words(E.Text(), 29.f, LyudDiary::Ink, false, true)];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 4, 12, 0)[SNew(SBox).WidthOverride(64.f)[Words(FText::FromString(LyudUIText::Clock(E.When)), 24.f, LyudDiary::Pencil)]]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Line]
		];
	}
	return Box;
}

// ------------------------------------------------------------------ birds: a card for each species met, the friends under it

namespace
{
	/** Cards on a page (the first page has the title and the count instead of one). */
	constexpr int32 BirdsPerPage = 3;
}

TSharedRef<SWidget> SLyudDiarySpread::BirdsPage(int32 PageIndex)
{
	const ULyudBirdBook* Book = ULyudBirdBook::Get(Owner.Get());
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("ui.diary.birds")))];
		const int32 NSeen = Book ? Book->Seen.Num() : 0;
		const int32 NFriends = Book ? Book->Friends.Num() : 0;
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
		[
			Words(LyudText::Get(TEXT("ui.birds.count"), { FStringFormatArg(NSeen), FStringFormatArg(UBirdSpeciesLibrary::All().Num()), FStringFormatArg(NFriends) }), 26.f, LyudDiary::Pencil, false, true)
		];
		if (!NSeen)
		{
			Box->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[DiaryKey(TEXT("ui.birds.empty"), 30.f, LyudDiary::PencilFaint, false, true)];
			return Box;
		}
	}
	if (!State->BirdPages.IsValidIndex(PageIndex))
	{
		// after the birds: the cats and dogs that are friends
		return State->FriendPages.IsValidIndex(PageIndex - State->BirdPages.Num()) ? FriendsPage(PageIndex - State->BirdPages.Num()) : StaticCastSharedRef<SWidget>(Box);
	}
	for (const FName Species : State->BirdPages[PageIndex])
	{
		Box->AddSlot().AutoHeight().Padding(0, 6, 0, 14)[BirdCard(Species)];
	}
	if (PageIndex == State->BirdPages.Num() - 1)
	{
		Box->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
		Box->AddSlot().AutoHeight()[DiaryKey(TEXT("ui.birds.hint"), 22.f, LyudDiary::PencilFaint, false, true)];
	}
	return Box;
}

// ------------------------------------------------------------------ people: what he knows of each friend (docs/friends.md)

namespace
{
	constexpr int32 PeoplePerPage = 4;
}

TSharedRef<SWidget> SLyudDiarySpread::PeoplePage(int32 PageIndex)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("friends.diary.title")))];
		if (State->People.Num() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[DiaryKey(TEXT("friends.diary.empty"), 30.f, LyudDiary::PencilFaint, false, true)];
			return Box;
		}
	}
	if (!State->PeoplePages.IsValidIndex(PageIndex))
	{
		return Box;
	}
	for (const int32 I : State->PeoplePages[PageIndex])
	{
		if (!State->People.IsValidIndex(I))
		{
			continue;
		}
		const ULyudFriends::FDiaryFriend& F = State->People[I];
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
		Card->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Marked(Words(F.Name, 34.f, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(F.Name.ToString()))]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Bottom)[Words(F.Level, 24.f, LyudDiary::Pencil)]
		];
		for (const FText& Fact : F.Facts)
		{
			Card->AddSlot().AutoHeight().Padding(10, 1, 0, 0)[Words(Fact, 24.f, LyudDiary::Ink, false, true)];
		}
		Box->AddSlot().AutoHeight().Padding(0, 8, 0, 14)[Card];
	}
	return Box;
}

// ------------------------------------------------------------------ collections: every set of stamps, its slots and its reward

namespace
{
	// a set's head (title and count), its pieces two to a row (a box and the name or the hint beside it), its keepsake
	constexpr float DiaryCollHeadSize = 30.f;
	constexpr float DiaryCollPieceSize = 21.f;
	constexpr float DiaryCollNoteSize = 23.f;
	constexpr float DiaryCollBox = 18.f;
	constexpr float DiaryCollBoxGap = 6.f;
	constexpr float DiaryCollColGap = 14.f;
	constexpr float DiaryCollRowGap = 4.f;

	float DiaryCollRowWidth()
	{
		return LyudDiary::PageW - 2.f * LyudDiary::Margin - 28.f - 4.f;
	}

	float DiaryCollTextWidth()
	{
		return (DiaryCollRowWidth() - DiaryCollColGap) * 0.5f - DiaryCollBox - DiaryCollBoxGap - 2.f;
	}

	float DiaryCollTitleWidth()
	{
		return DiaryCollRowWidth() - 130.f;
	}

	FText DiaryCollTitle(const ULyudCityThings::FCollectionView& V, bool bGoingOn)
	{
		return bGoingOn ? LyudText::Get(TEXT("city.coll.page.more"), { FStringFormatArg(V.Title.ToString()) }) : V.Title;
	}

	FText DiaryCollKeepsake(const ULyudCityThings::FCollectionView& V)
	{
		return LyudText::Get(V.bRewarded ? TEXT("city.coll.page.reward") : TEXT("city.coll.page.promise"), { FStringFormatArg(V.Reward.ToString()) });
	}
}

TSharedRef<SWidget> SLyudDiarySpread::CollectionsPage(int32 PageIndex)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("city.coll.page.title")))];
		int32 Complete = 0, Begun = 0;
		for (const ULyudCityThings::FCollectionView& V : State->Collections)
		{
			Complete += V.bComplete ? 1 : 0;     // (the sky set is whole without its bonus comet)
			Begun += V.Got > 0 ? 1 : 0;
		}
		if (State->Collections.Num() > 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
			[
				Words(LyudText::Get(TEXT("city.coll.page.sum"), { FStringFormatArg(Complete), FStringFormatArg(State->Collections.Num()) }), 26.f, LyudDiary::Pencil)
			];
		}
		if (Begun == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 10, 0, 10)[DiaryKey(TEXT("city.coll.page.empty"), 28.f, LyudDiary::PencilFaint, false, true)];
		}
	}
	if (!State->CollectionPages.IsValidIndex(PageIndex))
	{
		return Box;
	}
	for (const FLyudDiaryCollRun& Run : State->CollectionPages[PageIndex])
	{
		if (!State->Collections.IsValidIndex(Run.Set))
		{
			continue;
		}
		const ULyudCityThings::FCollectionView& V = State->Collections[Run.Set];
		const uint32 Seed = SeedOf(V.Title.ToString());
		const bool bBegun = V.Got > 0;
		const bool bLastRun = Run.EndPiece >= V.Slots.Num();
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
		const FText Head = DiaryCollTitle(V, Run.FirstPiece > 0);
		Card->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SBox).HAlign(HAlign_Left)
				[
					V.bRewarded ? Marked(Words(Head, DiaryCollHeadSize, LyudDiary::Ink, true, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, Seed)
						: StaticCastSharedRef<SWidget>(Words(Head, DiaryCollHeadSize, bBegun ? LyudDiary::Ink : LyudDiary::PencilFaint, bBegun, true))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10, 0, 0, 0)
			[
				Words(LyudText::Get(TEXT("city.coll.page.count"), { FStringFormatArg(V.GotNeeded), FStringFormatArg(V.Needed) }), 24.f, bBegun ? LyudDiary::Pencil : LyudDiary::PencilFaint)
			]
		];
		// the pieces, two to a row: a box (ticked when he has it) and the name, or the hint of one still missing
		auto PieceCell = [&V, Seed](int32 K) -> TSharedRef<SWidget>
		{
			if (!V.Slots.IsValidIndex(K))
			{
				return SNew(SBox);
			}
			const bool bHasPiece = V.Slots[K];
			const FText Label = V.Labels.IsValidIndex(K) ? V.Labels[K] : FText::GetEmpty();
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, DiaryCollBoxGap, 0)
				[
					SNew(SBox).WidthOverride(DiaryCollBox).HeightOverride(DiaryCollBox)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Box).Color(bHasPiece ? LyudDiary::Pencil : LyudDiary::PencilFaint).Seed(Seed + (uint32)K * 2u + 2u).Thickness(1.4f)]
						+ SOverlay::Slot()[SNew(SLyudInkMark).Kind(LyudDiary::EMark::Tick).Color(V.bRewarded ? LyudDiary::Green : LyudDiary::Ink).Seed(Seed + (uint32)K * 2u + 4u).Thickness(2.4f).Show(bHasPiece)]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBox).WidthOverride(DiaryCollTextWidth())
					[
						Words(Label, DiaryCollPieceSize, bHasPiece ? LyudDiary::Ink : LyudDiary::PencilFaint, false, true)
					]
				];
		};
		TSharedRef<SVerticalBox> Pieces = SNew(SVerticalBox);
		for (int32 K = Run.FirstPiece; K < Run.EndPiece; K += 2)
		{
			Pieces->AddSlot().AutoHeight().Padding(0, 0, 0, DiaryCollRowGap)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, DiaryCollColGap, 0)[PieceCell(K)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[K + 1 < Run.EndPiece ? PieceCell(K + 1) : StaticCastSharedRef<SWidget>(SNew(SBox))]
			];
		}
		Card->AddSlot().AutoHeight().Padding(4, 6, 0, 4)[Pieces];
		if (bLastRun && !V.Reward.IsEmpty())
		{
			Card->AddSlot().AutoHeight().Padding(4, 0, 0, 0)
			[
				Words(DiaryCollKeepsake(V), DiaryCollNoteSize, V.bRewarded ? LyudDiary::Green : LyudDiary::PencilFaint, false, true)
			];
		}
		if (bLastRun && V.FreeDays > 0)
		{
			Card->AddSlot().AutoHeight().Padding(4, 0, 0, 0)[Words(LyudText::Get(TEXT("city.coll.page.free"), { FStringFormatArg(V.FreeDays) }), 22.f, LyudDiary::Pencil)];
		}
		Box->AddSlot().AutoHeight().Padding(0, 6, 0, 12)[Card];
	}
	return Box;
}

// ------------------------------------------------------------------ memory: the texts read in town, the topics heard at the counters

namespace
{
	constexpr float DiaryMemHeadSize = 28.f;
	constexpr float DiaryMemBodySize = 25.f;

	float DiaryMemTextWidth()
	{
		return LyudDiary::PageW - 2.f * LyudDiary::Margin - 28.f - 4.f;
	}
}

TSharedRef<SWidget> SLyudDiarySpread::MemoryPage(int32 PageIndex)
{
	// «Прочитанное» first, then «Услышанное» on a page of its own
	const bool bRead = PageIndex < State->ReadPages.Num();
	const int32 At = bRead ? PageIndex : PageIndex - State->ReadPages.Num();
	const TArray<TArray<int32>>& MemPages = bRead ? State->ReadPages : State->HeardPages;
	const TArray<ULyudCityThings::FMemoryRow>& MemRows = bRead ? State->ReadRows : State->HeardRows;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (!MemPages.IsValidIndex(At))
	{
		return Box;
	}
	if (At == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(bRead ? TEXT("city.mem.read.title") : TEXT("city.mem.heard.title")))];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
		[
			Words(LyudText::Get(bRead ? TEXT("city.mem.read.sum") : TEXT("city.mem.heard.sum"),
				{ FStringFormatArg(bRead ? State->ReadCount : State->HeardCount), FStringFormatArg(bRead ? State->ReadAll : State->HeardAll) }), 26.f, LyudDiary::Pencil)
		];
		if (MemRows.Num() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 10, 0, 10)[DiaryKey(bRead ? TEXT("city.mem.read.empty") : TEXT("city.mem.heard.empty"), 28.f, LyudDiary::PencilFaint, false, true)];
		}
	}
	for (const int32 I : MemPages[At])
	{
		if (!MemRows.IsValidIndex(I))
		{
			continue;
		}
		const ULyudCityThings::FMemoryRow& Row = MemRows[I];
		Box->AddSlot().AutoHeight().Padding(0, 6, 0, 2).HAlign(HAlign_Left)
		[
			Marked(Words(Row.Head, DiaryMemHeadSize, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(Row.Head.ToString()), 1.6f)
		];
		Box->AddSlot().AutoHeight().Padding(4, 0, 0, 8)[Words(Row.Body, DiaryMemBodySize, LyudDiary::Ink, false, true)];
	}
	return Box;
}

// ------------------------------------------------------------------ books: what he read, the quotes he copied (docs/books.md)

namespace
{
	constexpr int32 QuotesFirstPage = 2;
	constexpr int32 QuotesPerPage = 4;
}

TSharedRef<SWidget> SLyudDiarySpread::BooksPage(int32 PageIndex)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	ULyudBooks* Books = ULyudBooks::Get(Owner.Get());
	if (!Books)
	{
		return Box;
	}
	auto Arg = [](const FText& T) { return FStringFormatArg(T.ToString()); };
	auto TitleOf = [Books](const FString& BookKey)
	{
		const FLyudBookInfo* B = Books->Find(BookKey);
		FString Lang, Work;
		return B ? FText::FromString(B->TitleNow()) : LyudText::Get(TEXT("book.title.") + (BookKey.Split(TEXT("/"), &Lang, &Work) ? Work : BookKey));
	};
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("reading.diary.title")))];
		Box->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
		[
			Words(LyudText::Get(TEXT("reading.diary.stats"), { FStringFormatArg(Books->NumFinished()), FStringFormatArg(Books->PagesRead()) }), 28.f, LyudDiary::Ink, false, true)
		];
		int32 LongPages = 0;
		const FString Longest = Books->LongestFinished(&LongPages);
		if (!Longest.IsEmpty())
		{
			Box->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
			[
				Words(LyudText::Get(TEXT("reading.diary.longest"), { Arg(TitleOf(Longest)), FStringFormatArg(LongPages) }), 26.f, LyudDiary::Ink, false, true)
			];
		}
		for (const FString& BookKey : Books->Borrowed())
		{
			const FLyudBookInfo* B = Books->Find(BookKey);
			if (B && B->Chars > 0 && Books->Bookmark(BookKey) > 0 && !Books->IsFinished(BookKey))
			{
				const int32 Pct = FMath::Clamp(FMath::RoundToInt(100.f * Books->Bookmark(BookKey) / (float)B->Chars), 1, 99);
				Box->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
				[
					Words(LyudText::Get(TEXT("reading.diary.reading_now"), { Arg(TitleOf(BookKey)), FStringFormatArg(Pct) }), 26.f, LyudDiary::Pencil, false, true)
				];
			}
		}
		if (Books->ClubMonths.Num() > 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
			[
				Words(LyudText::Get(TEXT("reading.diary.club"), { FStringFormatArg(Books->ClubMonths.Num()) }), 26.f, LyudDiary::Green, false, true)
			];
		}
		Box->AddSlot().AutoHeight().Padding(0, 22, 0, 6)[Subtitle(LyudText::Get(TEXT("reading.diary.quotes")))];
		if (Books->GetQuotes().Num() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[DiaryKey(TEXT("reading.diary.empty"), 26.f, LyudDiary::PencilFaint, false, true)];
			return Box;
		}
	}
	if (!State->QuotePages.IsValidIndex(PageIndex))
	{
		return Box;
	}
	const TArray<FLyudBookQuote>& Quotes = Books->GetQuotes();
	for (const int32 I : State->QuotePages[PageIndex])
	{
		if (!Quotes.IsValidIndex(I))
		{
			continue;
		}
		const FLyudBookQuote& Q = Quotes[I];
		TSharedRef<SVerticalBox> Card = SNew(SVerticalBox);
		Card->AddSlot().AutoHeight()[Words(FText::FromString(Q.Text), 25.f, LyudDiary::Ink, false, true)];
		Card->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 2, 0, 0)
		[
			Words(LyudText::Get(TEXT("reading.diary.quote_src"), { Arg(TitleOf(Q.Book)), Arg(LyudUIText::Date(Q.When)) }), 22.f, LyudDiary::Pencil)
		];
		Box->AddSlot().AutoHeight().Padding(0, 8, 0, 14)[Card];
	}
	return Box;
}

// ------------------------------------------------------------------ days: the entry the hero wrote for each day (docs/diary.md, Days)

namespace
{
	constexpr float DayBody = 27.f, DayDate = 34.f, DoodleSize = 132.f, DoodleGap = 18.f;

	/** A doodle in the margin drawn in pencil for the day's weather: a sun, a cloud with rain, a snowflake... (100 x 100 units). */
	class SLyudDoodle : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLyudDoodle) : _Seed(1) {}
			SLATE_ARGUMENT(FString, Code)
			SLATE_ARGUMENT(uint32, Seed)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Code = InArgs._Code;
			Seed = InArgs._Seed;
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(DoodleSize, DoodleSize); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
			int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const float K = FMath::Min(G.GetLocalSize().X, G.GetLocalSize().Y) / 100.f;
			const FLinearColor Lead = LyudDiary::Pencil * InWidgetStyle.GetColorAndOpacityTint();
			uint32 S = Seed;
			auto Line = [&](TArray<FVector2D> P, const FLinearColor& C, float Th = 2.f)
			{
				for (FVector2D& V : P)
				{
					V *= K;
				}
				LyudDiary::DrawStroke(Out, LayerId, G, P, C, Th, ++S, 1.1f);
			};
			auto Arc = [&](FVector2D C, float R, float From, float To, const FLinearColor& Col, float Th = 2.f)
			{
				TArray<FVector2D> P;
				const int32 N = FMath::Max(4, FMath::CeilToInt(FMath::Abs(To - From) / 15.f));
				for (int32 I = 0; I <= N; ++I)
				{
					const float A = FMath::DegreesToRadians(FMath::Lerp(From, To, float(I) / N));
					P.Add(C + FVector2D(FMath::Cos(A), -FMath::Sin(A)) * R);
				}
				Line(P, Col, Th);
			};
			auto Sun = [&](FVector2D C, float R)
			{
				Arc(C, R, 0.f, 370.f, Lead);
				for (int32 I = 0; I < 9; ++I)
				{
					const float A = I * 40.f + LyudDiary::Hash(Seed, I) * 10.f;
					const FVector2D D(FMath::Cos(FMath::DegreesToRadians(A)), -FMath::Sin(FMath::DegreesToRadians(A)));
					Line({ C + D * (R + 6.f), C + D * (R + 15.f) }, Lead);
				}
			};
			auto Cloud = [&](FVector2D C)
			{
				// three bumps on a flat bottom
				Arc(C + FVector2D(-18, 4), 12.f, 90.f, 260.f, Lead);
				Arc(C + FVector2D(0, -6), 17.f, 20.f, 165.f, Lead);
				Arc(C + FVector2D(20, 3), 13.f, -80.f, 70.f, Lead);
				Line({ C + FVector2D(-21, 16), C + FVector2D(22, 16) }, Lead);
			};
			const FVector2D Mid(50, 50);
			if (Code == TEXT("clear") || Code == TEXT("hot"))
			{
				Sun(Mid + FVector2D(0, Code == TEXT("hot") ? -8 : 0), 17.f);
				if (Code == TEXT("hot"))
				{
					for (int32 I = 0; I < 3; ++I)
					{
						Line({ FVector2D(28 + I * 16, 92), FVector2D(32 + I * 16, 84), FVector2D(28 + I * 16, 76) }, Lead, 1.6f);
					}
				}
			}
			else if (Code == TEXT("mixed"))
			{
				Sun(FVector2D(38, 38), 13.f);
				Cloud(FVector2D(58, 58));
			}
			else if (Code == TEXT("cloudy"))
			{
				Cloud(FVector2D(42, 40));
				Cloud(FVector2D(60, 66));
			}
			else if (Code == TEXT("rain") || Code == TEXT("drizzle") || Code == TEXT("thunder") || Code == TEXT("snow"))
			{
				Cloud(FVector2D(50, 36));
				for (int32 I = 0; I < 5; ++I)
				{
					const FVector2D P(30 + I * 10, 64 + (I % 2) * 10);
					if (Code == TEXT("rain"))
					{
						Line({ P, P + FVector2D(-5, 13) }, LyudDiary::Ink * InWidgetStyle.GetColorAndOpacityTint(), 1.8f);
					}
					else if (Code == TEXT("drizzle"))
					{
						Line({ P, P + FVector2D(-1.5f, 4) }, LyudDiary::Ink * InWidgetStyle.GetColorAndOpacityTint(), 1.8f);
					}
					else if (Code == TEXT("snow"))
					{
						Line({ P + FVector2D(-4, 0), P + FVector2D(4, 0) }, Lead, 1.5f);
						Line({ P + FVector2D(-2.5f, -3.5f), P + FVector2D(2.5f, 3.5f) }, Lead, 1.5f);
						Line({ P + FVector2D(2.5f, -3.5f), P + FVector2D(-2.5f, 3.5f) }, Lead, 1.5f);
					}
				}
				if (Code == TEXT("thunder"))
				{
					Line({ FVector2D(54, 54), FVector2D(44, 72), FVector2D(54, 72), FVector2D(44, 92) }, LyudDiary::Red * InWidgetStyle.GetColorAndOpacityTint(), 2.4f);
				}
			}
			else if (Code == TEXT("fog"))
			{
				for (int32 I = 0; I < 4; ++I)
				{
					TArray<FVector2D> P;
					for (int32 X = 0; X <= 6; ++X)
					{
						P.Add(FVector2D(18 + X * 11, 30 + I * 14 + ((X % 2) ? -3.f : 3.f)));
					}
					Line(P, Lead, 1.7f);
				}
			}
			else if (Code == TEXT("rainbow"))
			{
				const FLinearColor Cols[3] = { LyudDiary::Red, FLinearColor(0.85f, 0.62f, 0.1f), LyudDiary::Ink };
				for (int32 I = 0; I < 3; ++I)
				{
					Arc(FVector2D(50, 78), 38.f - I * 8.f, 0.f, 180.f, Cols[I] * InWidgetStyle.GetColorAndOpacityTint(), 2.4f);
				}
			}
			else if (Code == TEXT("aurora"))
			{
				for (int32 I = 0; I < 5; ++I)
				{
					TArray<FVector2D> P;
					for (int32 Y = 0; Y <= 4; ++Y)
					{
						P.Add(FVector2D(22 + I * 13 + ((Y % 2) ? 4.f : -4.f), 24 + Y * 13));
					}
					Line(P, LyudDiary::Green * InWidgetStyle.GetColorAndOpacityTint(), 2.f);
				}
				Line({ FVector2D(20, 88), FVector2D(80, 88) }, Lead);
			}
			else if (Code == TEXT("frost"))
			{
				for (int32 I = 0; I < 6; ++I)
				{
					const float A = FMath::DegreesToRadians(I * 60.f + 90.f);
					const FVector2D D(FMath::Cos(A), -FMath::Sin(A)), N(-D.Y, D.X);
					Line({ Mid, Mid + D * 32.f }, LyudDiary::Ink * InWidgetStyle.GetColorAndOpacityTint(), 1.8f);
					Line({ Mid + D * 18.f, Mid + D * 24.f + N * 7.f }, LyudDiary::Ink * InWidgetStyle.GetColorAndOpacityTint(), 1.5f);
					Line({ Mid + D * 18.f, Mid + D * 24.f - N * 7.f }, LyudDiary::Ink * InWidgetStyle.GetColorAndOpacityTint(), 1.5f);
				}
			}
			return LayerId + 1;
		}

	private:
		FString Code;
		uint32 Seed = 1;
	};

	/** The margin picture of a day: the bird met (its drawing), the thing caught or eaten (its sketch), else the weather. */
	TSharedRef<SWidget> DayDoodle(const FString& Doodle, const FString& Weather, uint32 Seed)
	{
		FString Kind, Id;
		Doodle.Split(TEXT(":"), &Kind, &Id);
		const FSlateBrush* B = nullptr;
		if (Kind == TEXT("bird"))
		{
			B = ULyudBirdBook::Drawing(FName(*Id), false);
		}
		else if (Kind == TEXT("item"))
		{
			B = LyudDiary::SketchBrush(FName(*Id));
		}
		TSharedRef<SWidget> W = B ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(B))
			: StaticCastSharedRef<SWidget>(SNew(SLyudDoodle).Code(Kind == TEXT("weather") ? Id : Weather).Seed(Seed));
		return SNew(SBox).WidthOverride(DoodleSize).HeightOverride(DoodleSize)[W];
	}

	FString WeatherOfDoodle(const ULyudDayLog::FEntry& E)
	{
		// a bird or a thing with no picture falls back on the day's own weather, not a stock sun-and-cloud
		return E.Doodle.StartsWith(TEXT("weather:")) ? E.Doodle.Mid(8) : !E.Weather.IsEmpty() ? E.Weather : FString(TEXT("mixed"));
	}

	/** How many lines a text takes at a width in a font (words wrapped greedily; Japanese, with no spaces, by its width). */
	int32 WrappedLines(const FSlateFontMeasure& Measure, const FString& Text, const FSlateFontInfo& Font, float Width)
	{
		TArray<FString> List;
		Text.ParseIntoArray(List, TEXT(" "));
		if (List.Num() <= 1)
		{
			return FMath::Max(1, FMath::CeilToInt(Measure.Measure(Text, Font).X / Width));
		}
		const float Space = Measure.Measure(TEXT(" "), Font).X;
		float X = 0.f;
		int32 Lines = 1;
		for (const FString& W : List)
		{
			const float Wd = Measure.Measure(W, Font).X;
			if (X > 0.f && X + Space + Wd > Width)
			{
				++Lines;
				X = Wd;
			}
			else
			{
				X += (X > 0.f ? Space : 0.f) + Wd;
			}
		}
		return Lines;
	}

	float DayTextWidth()
	{
		return LyudDiary::PageW - 2.f * LyudDiary::Margin - 28.f - DoodleSize - DoodleGap;
	}
}

TSharedRef<SWidget> SLyudDiarySpread::DaysPage(int32 PageIndex)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("diary.days.title")))];
		if (State->Days.Num() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(0, 20, 0, 0)[DiaryKey(TEXT("diary.days.empty"), 30.f, LyudDiary::PencilFaint, false, true)];
			return Box;
		}
	}
	if (!State->DayPages.IsValidIndex(PageIndex))
	{
		return Box;
	}
	for (const int32 I : State->DayPages[PageIndex])
	{
		if (!State->Days.IsValidIndex(I))
		{
			continue;
		}
		const ULyudDayLog::FEntry& E = State->Days[I];
		const FText D = E.bToday ? LyudText::Get(TEXT("diary.days.today"), { FStringFormatArg(LyudUIText::Date(E.Day).ToString()) }) : LyudUIText::Date(E.Day);
		const uint32 Seed = SeedOf(D.ToString());
		TSharedRef<SVerticalBox> Text = SNew(SVerticalBox);
		Text->AddSlot().AutoHeight().Padding(0, 0, 0, 4).HAlign(HAlign_Left)[Marked(Words(D, DayDate, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, Seed)];
		for (const FText& L : E.Lines)
		{
			Text->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Words(L, DayBody, LyudDiary::Ink, false, true)];
		}
		// the doodle on the outer side, a little tilted by hand: left on even days, right on odd
		const bool bLeft = (I % 2) == 0;
		TSharedRef<SWidget> Pic = SNew(SBox).Padding(FMargin(0, 8, 0, 0)).RenderTransformPivot(FVector2D(0.5f, 0.5f))
			.RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians((LyudDiary::Hash(Seed, 3) - 0.5f) * 10.f))))
			[DayDoodle(E.Doodle, WeatherOfDoodle(E), Seed)];
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		if (bLeft)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, DoodleGap, 0)[Pic];
		}
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Top)[Text];
		if (!bLeft)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Top).Padding(DoodleGap, 0, 0, 0)[Pic];
		}
		Box->AddSlot().AutoHeight().Padding(0, 6, 0, 18)[Row];
	}
	return Box;
}

TSharedRef<SWidget> SLyudDiarySpread::BirdCard(FName Species)
{
	const ULyudBirdBook* Book = ULyudBirdBook::Get(Owner.Get());
	const FLyudBirdSeen* Seen = Book ? Book->FindSeen(Species) : nullptr;
	if (!Seen)
	{
		return SNew(SSpacer);
	}
	const TArray<const FLyudBirdFriend*> Friends = Book->FriendsOf(Species);
	// the drawing: the female's when only she has been met (or the first friend is one)
	const bool bFemale = Friends.Num() ? Friends[0]->bFemale : Seen->Sexes == 2;
	const FSlateBrush* Pic = ULyudBirdBook::Drawing(Species, bFemale);
	FString Latin;
	if (const FBirdSpecies* Sp = UBirdSpeciesLibrary::Find(Species))
	{
		Latin = Sp->Latin;
	}

	TSharedRef<SVerticalBox> Text = SNew(SVerticalBox);
	Text->AddSlot().AutoHeight()[Marked(Words(ULyudBirdBook::SpeciesName(Species), 36.f, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, SeedOf(Species, 7))];
	if (!Latin.IsEmpty())
	{
		Text->AddSlot().AutoHeight()[Words(FText::FromString(Latin), 22.f, LyudDiary::Pencil)];
	}
	// when and where it was first met, and how
	const FText Where = Seen->Place.IsNone() ? FText::GetEmpty() : ULyudQuests::PlaceName(Seen->Place);
	const TCHAR* HowKey = Seen->How == TEXT("binoculars") ? TEXT("ui.birds.how_binoculars") : Seen->How == TEXT("telescope") ? TEXT("ui.birds.how_telescope") : Seen->How == TEXT("bird") ? TEXT("ui.birds.how_bird") : TEXT("ui.birds.how_hand");
	Text->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		Words(LyudText::Get(Where.IsEmpty() ? TEXT("ui.birds.first") : TEXT("ui.birds.first_at"),
			{ FStringFormatArg(LyudUIText::Date(Seen->When).ToString()), FStringFormatArg(Where.ToString()), FStringFormatArg(LyudText::Get(HowKey).ToString()) }), 26.f, LyudDiary::Ink, false, true)
	];
	// its habits: the ones he has watched with the day, the others still a blank to fill (docs/bird_habits.md)
	const TArray<FName> HabitNames = ULyudBirdBook::HabitsOfSpecies(Species);
	if (HabitNames.Num())
	{
		Text->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Words(LyudText::Get(TEXT("ui.birds.habits")), 24.f, LyudDiary::InkSoft, true)];
		for (const FName Habit : HabitNames)
		{
			if (const FLyudBirdHabitSeen* H = Book->FindHabit(Habit))
			{
				Text->AddSlot().AutoHeight().Padding(0, 2, 0, 0)
				[
					Words(LyudText::Get(TEXT("ui.birds.habit_seen"),
						{ FStringFormatArg(LyudText::Get(*(FString(TEXT("bird.habit.")) + Habit.ToString())).ToString()), FStringFormatArg(LyudUIText::Date(H->When).ToString()) }), 24.f, LyudDiary::Ink, false, true)
				];
			}
			else
			{
				Text->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Words(LyudText::Get(TEXT("ui.birds.habit_unknown")), 24.f, LyudDiary::PencilFaint, false, true)];
			}
		}
	}
	// the friends: when each first ate from the hand, how often it came, and the call
	for (const FLyudBirdFriend* F : Friends)
	{
		const int32 Id = F->BirdId;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				Words(LyudText::Get(F->bFemale ? TEXT("ui.birds.friend_f") : TEXT("ui.birds.friend_m"),
					{ FStringFormatArg(LyudUIText::Date(F->Tamed).ToString()), FStringFormatArg(F->Visits) }), 25.f, LyudDiary::Green, false, true)
			];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
		[
			Link(LyudText::Get(TEXT("ui.birds.call")), [this, Id]()
			{
				// the diary goes back in the bag first: the hand that held it is the one held out
				if (ULyudGameScreen* S = Owner.Get())
				{
					TWeakObjectPtr<ULyudGameScreen> WeakS = S;
					S->CloseThen([WeakS, Id]()
					{
						if (UBirdTameSubsystem* Tame = WeakS.IsValid() ? UBirdTameSubsystem::Get(WeakS.Get()) : nullptr)
						{
							Tame->Summon(Id);
						}
					});
				}
			}, (uint32)Id * 31u + 5u, 25.f)
		];
		Text->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Row];
	}

	const float PicSize = 250.f;
	TSharedRef<SWidget> Img = Pic ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(Pic))
		: StaticCastSharedRef<SWidget>(SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[Words(FText::FromString(TEXT("?")), 90.f, LyudDiary::PencilFaint)]);
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 18, 0)
		[
			SNew(SBox).WidthOverride(PicSize).HeightOverride(PicSize)[Img]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)[Text];
}

// ------------------------------------------------------------------ friends: the cats and dogs, after the birds

namespace
{
	/** Cards on a page (the first page has the title where one card would be). */
	constexpr int32 FriendsPerPage = 3;
}

TSharedRef<SWidget> SLyudDiarySpread::FriendsPage(int32 PageIndex)
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (PageIndex == 0)
	{
		Box->AddSlot().AutoHeight()[Title(LyudText::Get(TEXT("ui.diary.friends")))];
	}
	if (State->FriendPages.IsValidIndex(PageIndex))
	{
		for (const int32 Id : State->FriendPages[PageIndex])
		{
			Box->AddSlot().AutoHeight().Padding(0, 6, 0, 14)[FriendCard(Id)];
		}
	}
	if (PageIndex == State->FriendPages.Num() - 1)
	{
		Box->AddSlot().FillHeight(1.f)[SNew(SSpacer)];
		Box->AddSlot().AutoHeight()[DiaryKey(TEXT("ui.friends.hint"), 22.f, LyudDiary::PencilFaint, false, true)];
	}
	return Box;
}

TSharedRef<SWidget> SLyudDiarySpread::FriendCard(int32 AnimalId)
{
	const ULyudAnimalFriends* Book = ULyudAnimalFriends::Get(Owner.Get());
	const FLyudAnimalFriend* F = Book ? Book->Find(AnimalId) : nullptr;
	if (!F)
	{
		return SNew(SSpacer);
	}
	const bool bNameless = F->Name.IsEmpty() && F->NameKey.IsEmpty();
	TSharedRef<SVerticalBox> Text = SNew(SVerticalBox);
	Text->AddSlot().AutoHeight().HAlign(HAlign_Left)[Marked(Words(ULyudAnimalFriends::DisplayName(*F), 36.f, LyudDiary::Ink, true), LyudDiary::EMark::Underline, LyudDiary::InkSoft, (uint32)AnimalId * 131u + 7u)];
	// what it is, under a name
	if (!bNameless)
	{
		Text->AddSlot().AutoHeight()
		[
			Words(LyudText::Get(F->bCat ? (F->bFemale ? TEXT("animal.kind.cat_f") : TEXT("animal.kind.cat_m")) : (F->bFemale ? TEXT("animal.kind.dog_f") : TEXT("animal.kind.dog_m"))), 22.f, LyudDiary::Pencil)
		];
	}
	// how we met: the day, the place, the hand or the treat
	const FText Where = F->Place.IsNone() ? FText::GetEmpty() : ULyudQuests::PlaceName(F->Place);
	const TCHAR* HowKey = F->How == TEXT("food") ? TEXT("ui.friends.how_food") : (F->bFemale ? TEXT("ui.friends.how_hand_f") : TEXT("ui.friends.how_hand_m"));
	Text->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		Words(LyudText::Get(Where.IsEmpty() ? TEXT("ui.friends.met") : TEXT("ui.friends.met_at"),
			{ FStringFormatArg(LyudUIText::Date(F->Met).ToString()), FStringFormatArg(Where.ToString()), FStringFormatArg(LyudText::Get(HowKey).ToString()) }), 26.f, LyudDiary::Ink, false, true)
	];
	Text->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		Words(LyudText::Get(F->bCat ? TEXT("ui.friends.counts_cat") : TEXT("ui.friends.counts_dog"),
			{ FStringFormatArg(F->Strokes), FStringFormatArg(F->Treats), FStringFormatArg(F->Walks) }), 25.f, LyudDiary::Green, false, true)
	];
	// a name of the hero's own for one that has none of its own
	if (F->NameKey.IsEmpty())
	{
		Text->AddSlot().AutoHeight().Padding(0, 4, 0, 0).HAlign(HAlign_Left)
		[
			Link(LyudText::Get(bNameless ? TEXT("ui.friends.name") : TEXT("ui.friends.rename")), [this, AnimalId]()
			{
				// the diary goes back in the bag first: the name is typed in a box of its own
				if (ULyudGameScreen* S = Owner.Get())
				{
					TWeakObjectPtr<ULyudGameScreen> WeakS = S;
					S->CloseThen([WeakS, AnimalId]()
					{
						if (UAnimalFriendSubsystem* Friends = WeakS.IsValid() ? UAnimalFriendSubsystem::Get(WeakS.Get()) : nullptr)
						{
							Friends->BeginNaming(AnimalId);
						}
					});
				}
			}, (uint32)AnimalId * 31u + 11u, 25.f)
		];
	}
	const FSlateBrush* Pic = ULyudAnimalFriends::Portrait(F->Breed);
	if (!Pic)
	{
		return Text;
	}
	const float PicSize = 250.f;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 0, 18, 0)
		[
			SNew(SBox).WidthOverride(PicSize).HeightOverride(PicSize)[SNew(SImage).Image(Pic)]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)[Text];
}

// ------------------------------------------------------------------ the map across the spread, with a sticky note

TSharedRef<SWidget> SLyudDiarySpread::MapSpread()
{
	SAssignNew(Map, SLyudMapView).Owner(Owner.Get()).bInk(true);
	if (State->bMapSet)
	{
		Map->CenterOn(State->MapCenter, State->MapZoom);
	}
	TWeakPtr<FLyudDiaryState> WeakState = State;
	Map->OnMoved = [WeakState](const FVector2D& C, float Z)
	{
		if (TSharedPtr<FLyudDiaryState> S = WeakState.Pin())
		{
			S->MapCenter = C;
			S->MapZoom = Z;
			S->bMapSet = true;
		}
	};
	return SNew(SOverlay)
		+ SOverlay::Slot().Padding(FMargin(LyudDiary::Margin, 100, LyudDiary::Margin, 70))[Map.ToSharedRef()]
		// the title heads the right page: the left one's top line has the date
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(LyudDiary::PageW + LyudDiary::Margin + 20, 22, 0, 0))[Title(LyudText::Get(TEXT("ui.diary.map")))]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(LyudDiary::Margin + 30, 0, 0, 22))[DiaryKey(TEXT("ui.diary.hint.map"), 24.f, LyudDiary::PencilFaint)]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, LyudDiary::Margin + 10, 90))[MapNote()];
}

TSharedRef<SWidget> SLyudDiarySpread::MapNote()
{
	ULyudQuests* Quests = ULyudQuests::Get(Owner.Get());
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	FVector2D At, Facing;
	if (Owner.IsValid() && Owner->PlayerOnMap(At, Facing))
	{
		FName Near;
		double Best = 1e18;
		for (const FLyudMapPlace& P : ULyudQuests::Places())
		{
			const double D = FVector2D::DistSquared(P.At, At);
			if (Quests && Quests->IsFound(P.Id) && P.Kind != TEXT("water") && P.Kind != TEXT("land") && D < Best)
			{
				Best = D;
				Near = P.Id;
			}
		}
		Box->AddSlot().AutoHeight()[DiaryKey(TEXT("ui.diary.here"), 30.f, LyudDiary::Ink, true)];
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			Words(Near.IsNone() ? FText::GetEmpty() : LyudText::Get(TEXT("ui.map.near"), { FStringFormatArg(ULyudQuests::PlaceName(Near).ToString()),
				FStringFormatArg(FMath::RoundToInt(FMath::Sqrt(Best))) }), 26.f, LyudDiary::Ink, false, true)
		];
		Box->AddSlot().AutoHeight().HAlign(HAlign_Fill)[Link(LyudText::Get(TEXT("ui.diary.to_me")), [this] { if (Map) { Map->CenterOnPlayer(); } }, 77, 26.f, true)];
	}
	// with the bird guide: its birds on this map too, switched here
	if (ULyudBirdGuide::IsOwned(Owner.Get()))
	{
		TWeakObjectPtr<ULyudGameScreen> WeakOwner = Owner;
		Box->AddSlot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 4, 0, 0)
		[
			SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Underline).Seed(91)
			.OnClicked_Lambda([WeakOwner]() { if (ULyudBirdGuide* G = ULyudBirdGuide::Get(WeakOwner.Get())) { G->bMapLayer = !G->bMapLayer; } })
			[
				SNew(SBox).Padding(FMargin(4, 0))
				[
					SNew(STextBlock).Font(LyudDiary::Hand(26.f, true)).ColorAndOpacity(LyudDiary::Ink).AutoWrapText(true).Text_Lambda([WeakOwner, Words = MakeShared<LyudUIText::FKeyedText>()]()
					{
						// asked every frame: a new FText only when the switch flips (a new one re-lays the wrapped line out)
						const ULyudBirdGuide* G = ULyudBirdGuide::Get(WeakOwner.Get());
						return Words->Get(G && G->bMapLayer ? TEXT("ui.diary.birds_on") : TEXT("ui.diary.birds_off"));
					})
				]
			]
		];
	}
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	int32 NFound = 0, NAll = 0;
	const int32 PadFirst = DiaryPadMark();
	for (const FLyudMapPlace& P : ULyudQuests::Places())
	{
		if (P.Kind == TEXT("water") || P.Kind == TEXT("land"))
		{
			continue;
		}
		++NAll;
		if (!Quests || !Quests->IsFound(P.Id))
		{
			continue;
		}
		++NFound;
		const FName Id = P.Id;
		const FVector2D PlaceAt = P.At;
		List->AddSlot().AutoHeight()
		[
			SNew(SLyudInkButton).Seed(SeedOf(Id, 40)).OnClicked_Lambda([this, PlaceAt]() { if (Map) { Map->CenterOn(PlaceAt, 1.5f); } })
			[
				Words(FText::FromString(TEXT("· ") + ULyudQuests::PlaceName(Id).ToString()), 26.f, LyudDiary::Ink, false, true)
			]
		];
	}
	DiaryPadRun(PadFirst, 1);
	Box->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[DiaryKey(TEXT("ui.diary.places"), 30.f, LyudDiary::Ink, true)];
	Box->AddSlot().AutoHeight()[SNew(SBox).MaxDesiredHeight(190.f)[Scroll(List, State, TEXT("places"))]];
	Box->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Words(LyudText::Get(TEXT("ui.map.found"), { FStringFormatArg(NFound), FStringFormatArg(NAll) }), 22.f, LyudDiary::Pencil)];

	// the note, a little crooked, held by a strip of tape
	return SNew(SBox).WidthOverride(330.f).RenderTransformPivot(FVector2D(0.5f, 0.f)).RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(-2.f))))
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(LyudDiary::StickyBrush())]
			+ SOverlay::Slot().Padding(FMargin(22, 30, 18, 18))[Box]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0, -14, 0, 0))
			[
				SNew(SBox).WidthOverride(120.f).HeightOverride(34.f)
				[
					SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FLinearColor(0.95f, 0.95f, 0.9f, 0.55f))
				]
			]
		];
}

// ------------------------------------------------------------------ a turning page

void SLyudDiaryFlip::Construct(const FArguments& InArgs)
{
	// shown (HitTestInvisible) only while a page turns: idle it has no pictures and would cover the page in white
}

void SLyudDiaryFlip::Start(UTextureRenderTarget2D* From, UTextureRenderTarget2D* To, bool bInForward, int32 InSheets)
{
	FromBrush = FSlateBrush();
	ToBrush = FSlateBrush();
	FromBrush.SetResourceObject(From);
	ToBrush.SetResourceObject(To);
	FromBrush.ImageSize = ToBrush.ImageSize = FVector2D(LyudDiary::SpreadW, LyudDiary::PageH);
	bForward = bInForward;
	Sheets = FMath::Clamp(InSheets, 1, 3);
	Progress = 0.f;
}

namespace
{
	/** One row of the sheet (v down the page) at turn t: points across it in the page's frame (x from the spine, z toward the reader). */
	void SheetRow(float T, float V, int32 NU, TArray<FVector2f>& XZ, TArray<float>& Angle)
	{
		XZ.SetNum(NU + 1);
		Angle.SetNum(NU + 1);
		const float Theta = PI * FMath::SmoothStep(0.f, 1.f, T);
		// the outer edge leads, the bottom corner most (the thumb lifts it), most in the middle of the turn
		const float Curl = 1.05f * FMath::Sin(PI * T);
		float X = 0.f, Z = 0.f;
		for (int32 I = 0; I <= NU; ++I)
		{
			const float U = float(I) / NU;
			const float Phi = FMath::Clamp(Theta + Curl * U * U * (0.55f + 0.45f * V) - Curl * 0.25f * U, 0.f, PI);
			Angle[I] = Phi;
			if (I > 0)
			{
				const float Du = LyudDiary::PageW / NU;
				X += Du * FMath::Cos(Phi);
				Z += Du * FMath::Sin(Phi);
			}
			XZ[I] = FVector2f(X, Z);
		}
	}
}

void SLyudDiaryFlip::DrawSheet(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float T, bool bFrontContent, bool bBackContent) const
{
	constexpr int32 NU = 26, NV = 8;
	const float Eye = LyudDiary::PageH * 1.12f;      // the reader's eyes over the spread (the book at ~33 cm), design units
	const FVector2f Mid(LyudDiary::SpreadW * 0.5f, LyudDiary::PageH * 0.5f);
	const float Dir = bForward ? 1.f : -1.f;
	const FSlateRenderTransform& RT = G.GetAccumulatedRenderTransform();
	// the sheet's front is the page being turned, its back the page that lands on the other side
	const FSlateBrush* FrontB = bFrontContent ? &FromBrush : LyudDiary::PaperBrush(bForward);
	const FSlateBrush* BackB = bBackContent ? &ToBrush : LyudDiary::PaperBrush(!bForward);
	auto UVFront = [&](float U, float V)
	{
		if (!bFrontContent)
		{
			return FVector2f(bForward ? U : 1.f - U, V);
		}
		return FVector2f(0.5f + Dir * 0.5f * U, V);
	};
	auto UVBack = [&](float U, float V)
	{
		if (!bBackContent)
		{
			return FVector2f(bForward ? 1.f - U : U, V);
		}
		return FVector2f(0.5f - Dir * 0.5f * U, V);
	};
	TArray<FVector2f> P;
	TArray<float> Shade;
	P.SetNum((NU + 1) * (NV + 1));
	Shade.SetNum(P.Num());
	TArray<FVector2f> XZ;
	TArray<float> Ang;
	for (int32 J = 0; J <= NV; ++J)
	{
		const float V = float(J) / NV;
		SheetRow(T, V, NU, XZ, Ang);
		for (int32 I = 0; I <= NU; ++I)
		{
			const float X = Mid.X + Dir * XZ[I].X;
			const float Y = V * LyudDiary::PageH;
			const float K = Eye / FMath::Max(Eye - XZ[I].Y, 1.f);
			P[J * (NU + 1) + I] = FVector2f(Mid.X + (X - Mid.X) * K, Mid.Y + (Y - Mid.Y) * K);
			// lit from in front: flat it is as bright as the page, on edge darker
			Shade[J * (NU + 1) + I] = 0.7f + 0.3f * FMath::Abs(FMath::Cos(Ang[I]));
		}
	}
	TArray<FSlateVertex> FrontV, BackV;
	TArray<SlateIndex> FrontI, BackI;
	auto Vert = [&](TArray<FSlateVertex>& Vs, int32 Idx, const FVector2f& UV)
	{
		const uint8 S = uint8(FMath::Clamp(Shade[Idx], 0.f, 1.f) * 255.f);
		Vs.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RT, P[Idx], UV, FColor(S, S, S, 255)));
		return SlateIndex(Vs.Num() - 1);
	};
	for (int32 J = 0; J < NV; ++J)
	{
		for (int32 I = 0; I < NU; ++I)
		{
			const int32 A = J * (NU + 1) + I, B = A + 1, C = A + NU + 1, D = C + 1;
			const float U0 = float(I) / NU, U1 = float(I + 1) / NU, V0 = float(J) / NV, V1 = float(J + 1) / NV;
			// which side faces the reader: the winding on the screen against the flat page's
			const FVector2f E1 = P[B] - P[A], E2 = P[C] - P[A];
			const bool bFront = (E1.X * E2.Y - E1.Y * E2.X) * Dir > 0.f;
			TArray<FSlateVertex>& Vs = bFront ? FrontV : BackV;
			TArray<SlateIndex>& Is = bFront ? FrontI : BackI;
			auto UV = [&](float U, float V) { return bFront ? UVFront(U, V) : UVBack(U, V); };
			const SlateIndex Ia = Vert(Vs, A, UV(U0, V0)), Ib = Vert(Vs, B, UV(U1, V0)), Ic = Vert(Vs, C, UV(U0, V1)), Id = Vert(Vs, D, UV(U1, V1));
			Is.Append({ Ia, Ib, Ic, Ib, Id, Ic });
		}
	}
	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (FrontI.Num())
	{
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(*FrontB), FrontV, FrontI, nullptr, 0, 0);
	}
	if (BackI.Num())
	{
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(*BackB), BackV, BackI, nullptr, 0, 0);
	}
}

int32 SLyudDiaryFlip::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// under the sheets: the page not turned (from the spread now) and the page being uncovered (from the coming one)
	FSlateBrush StayB = FromBrush, ComeB = ToBrush;
	StayB.SetUVRegion(bForward ? FBox2f(FVector2f(0.f, 0.f), FVector2f(0.5f, 1.f)) : FBox2f(FVector2f(0.5f, 0.f), FVector2f(1.f, 1.f)));
	ComeB.SetUVRegion(bForward ? FBox2f(FVector2f(0.5f, 0.f), FVector2f(1.f, 1.f)) : FBox2f(FVector2f(0.f, 0.f), FVector2f(0.5f, 1.f)));
	const FVector2D Half(LyudDiary::PageW, LyudDiary::PageH);
	const FVector2D StayAt = bForward ? FVector2D::ZeroVector : FVector2D(LyudDiary::PageW, 0.f), ComeAt = bForward ? FVector2D(LyudDiary::PageW, 0.f) : FVector2D::ZeroVector;
	const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
	FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(FVector2f(Half), FSlateLayoutTransform(FVector2f(StayAt))), &StayB, ESlateDrawEffect::None, Tint);
	FSlateDrawElement::MakeBox(Out, LayerId, G.ToPaintGeometry(FVector2f(Half), FSlateLayoutTransform(FVector2f(ComeAt))), &ComeB, ESlateDrawEffect::None, Tint);

	// the sheets, staggered; one alone carries both pictures, in a riffle the first carries the old page and the last the new
	const float Stagger = Sheets > 1 ? 0.16f : 0.f;
	TArray<TPair<float, int32>> Order;
	for (int32 K = 0; K < Sheets; ++K)
	{
		const float T = FMath::Clamp((Progress - K * Stagger) / (1.f - (Sheets - 1) * Stagger), 0.f, 1.f);
		Order.Add({ T, K });
	}
	// over the spine (past half way) the earliest lies lowest; before it, the latest
	Order.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B)
	{
		const bool AOver = A.Key > 0.5f, BOver = B.Key > 0.5f;
		if (AOver != BOver)
		{
			return AOver;
		}
		return AOver ? A.Key > B.Key : A.Key < B.Key;
	});
	int32 Layer = LayerId + 1;
	for (const TPair<float, int32>& O : Order)
	{
		const float T = O.Key;
		if (T <= 0.f || T >= 1.f)
		{
			continue;
		}
		// the shadow the sheet throws on the page it is about to cover
		const float Lift = FMath::Sin(PI * T);
		const float Land = bForward ? LyudDiary::PageW * (1.f - FMath::Clamp((T - 0.5f) * 2.f, 0.f, 1.f)) : LyudDiary::PageW + LyudDiary::PageW * FMath::Clamp((T - 0.5f) * 2.f, 0.f, 1.f);
		TArray<FSlateGradientStop> Stops;
		if (bForward)
		{
			Stops = { FSlateGradientStop(FVector2D(FMath::Max(Land - 160.f, 0.f), 0.f), FLinearColor(0, 0, 0, 0)), FSlateGradientStop(FVector2D(LyudDiary::PageW, 0.f), FLinearColor(0, 0, 0, 0.28f * Lift)) };
			FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(FVector2f(Half), FSlateLayoutTransform()), Stops, Orient_Vertical);
		}
		else
		{
			Stops = { FSlateGradientStop(FVector2D(0.f, 0.f), FLinearColor(0, 0, 0, 0.28f * Lift)), FSlateGradientStop(FVector2D(FMath::Min(Land - LyudDiary::PageW + 160.f, LyudDiary::PageW), 0.f), FLinearColor(0, 0, 0, 0)) };
			FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(FVector2f(Half), FSlateLayoutTransform(FVector2f(LyudDiary::PageW, 0.f))), Stops, Orient_Vertical);
		}
		DrawSheet(Out, Layer + 1, G, T, O.Value == 0, O.Value == Sheets - 1);
		Layer += 2;
	}
	return Layer;
}

// ------------------------------------------------------------------ the screen

FIntPoint SLyudDiaryScreen::PictureSize()
{
	const float S = FMath::Clamp(CVarPictureScale.GetValueOnGameThread(), 0.5f, 3.f);
	return FIntPoint(FMath::RoundToInt(LyudDiary::SpreadW * S), FMath::RoundToInt(LyudDiary::PageH * S));
}

void SLyudDiaryScreen::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	State = MakeShared<FLyudDiaryState>();
	Language = LyudText::Language();
	SetVisibility(EVisibility::SelfHitTestInvisible);

	ChildSlot
	[
		SNew(SCanvas)
		+ SCanvas::Slot()
		.Position_Lambda([this]() { return LocalPos(); })
		.Size_Lambda([this]() { return FVector2D(LyudDiary::SpreadW + 2.f * LyudDiary::TabRoom, LyudDiary::PageH) * LocalScale(); })
		[
			SNew(SDPIScaler).DPIScale_Lambda([this]() { return LocalScale(); })
			[
				SNew(SBox).WidthOverride(LyudDiary::SpreadW + 2.f * LyudDiary::TabRoom).HeightOverride(LyudDiary::PageH)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SAssignNew(TabsBox, SBox)]
					+ SOverlay::Slot().Padding(FMargin(LyudDiary::TabRoom, 0.f))[SAssignNew(LiveBox, SBox)]
					+ SOverlay::Slot().Padding(FMargin(LyudDiary::TabRoom, 0.f))[SAssignNew(Flip, SLyudDiaryFlip).Visibility(EVisibility::Collapsed)]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(LyudDiary::TabRoom, 0.f))[MakeCorner(false)]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(LyudDiary::TabRoom, 0.f))[MakeCorner(true)]
				]
			]
		]
	];
	Rebuild();
}

SLyudDiaryScreen::~SLyudDiaryScreen() = default;

float SLyudDiaryScreen::LocalScale() const
{
	// the paper's height on the screen in Slate units over its design height
	const float H = RectSize.Y > 1.f ? RectSize.Y / ViewScale : ViewSize.Y * 0.84f;
	return FMath::Max(H / LyudDiary::PageH, 0.05f);
}

FVector2D SLyudDiaryScreen::LocalPos() const
{
	const float S = LocalScale();
	if (RectSize.Y > 1.f)
	{
		return RectPos / ViewScale - FVector2D(LyudDiary::TabRoom * S, 0.f);
	}
	const FVector2D Size = FVector2D(LyudDiary::SpreadW + 2.f * LyudDiary::TabRoom, LyudDiary::PageH) * S;
	return (ViewSize - Size) * 0.5f;
}

void SLyudDiaryScreen::SetAlpha(float A)
{
	SetRenderOpacity(FMath::Clamp(A, 0.f, 1.f));
	SetVisibility(A > 0.02f ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
}

void SLyudDiaryScreen::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	ViewSize = AllottedGeometry.GetLocalSize();
	ViewScale = FMath::Max(AllottedGeometry.Scale, 0.01f);
	if (Language != LyudText::Language())
	{
		Rebuild();
	}
	if (bTurning)
	{
		TurnTime += InDeltaTime;
		const float T = FMath::Clamp(TurnTime / TurnLength, 0.f, 1.f);
		Flip->SetProgress(T);
		if (T >= 1.f)
		{
			bTurning = false;
			Flip->SetVisibility(EVisibility::Collapsed);
			SetSpread(TurnTarget);
		}
	}
}

void SLyudDiaryScreen::Paginate()
{
	// the diary's entries laid out the way a page takes them: the date line when the day changes, the quest's name, the
	// lines of the entry wrapped at the page's width (measured in the hand's font)
	State->DiaryPages.Reset();
	const ULyudQuests* Quests = ULyudQuests::Get(Owner.Get());
	if (!Quests || !Quests->Entries.Num())
	{
		return;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Body = LyudDiary::Hand(29.f), Small = LyudDiary::Hand(22.f), DateF = LyudDiary::Hand(36.f, true);
	const float TextW = LyudDiary::PageW - 2.f * LyudDiary::Margin - 28.f - 76.f;
	const float LineH = Measure->GetMaxCharacterHeight(Body) * 1.02f;
	const float Room0 = LyudDiary::PageH - 96.f - 80.f - 110.f, Room = LyudDiary::PageH - 96.f - 80.f;
	float Left = Room0;
	FDateTime Day;
	State->DiaryPages.AddDefaulted();
	for (int32 I = 0; I < Quests->Entries.Num(); ++I)
	{
		const FLyudJournalEntry& E = Quests->Entries[I];
		float H = 10.f;
		if (E.When.GetDate() != Day)
		{
			H += Measure->GetMaxCharacterHeight(DateF) + 20.f;
		}
		if (!E.Quest.IsNone())
		{
			H += Measure->GetMaxCharacterHeight(Small);
		}
		// words wrapped greedily
		const FString Text = E.Text().ToString();
		TArray<FString> WordsList;
		Text.ParseIntoArray(WordsList, TEXT(" "));
		float X = 0.f;
		int32 Lines = 1;
		const float Space = Measure->Measure(TEXT(" "), Body).X;
		for (const FString& W : WordsList)
		{
			const float Wd = Measure->Measure(W, Body).X;
			if (X > 0.f && X + Space + Wd > TextW)
			{
				++Lines;
				X = Wd;
			}
			else
			{
				X += (X > 0.f ? Space : 0.f) + Wd;
			}
		}
		// Japanese has no spaces: wrap by its width
		if (WordsList.Num() <= 1)
		{
			Lines = FMath::Max(1, FMath::CeilToInt(Measure->Measure(Text, Body).X / TextW));
		}
		H += Lines * LineH;
		if (H > Left && State->DiaryPages.Last().Num())
		{
			State->DiaryPages.AddDefaulted();
			Left = Room;
			// a new page names its day again only when the day changes on it (SLyudDiarySpread::DiaryPage)
		}
		Day = E.When.GetDate();
		State->DiaryPages.Last().Add(I);
		Left -= H;
	}
}

void SLyudDiaryScreen::PaginateBirds()
{
	// a page of cards each; the first page has the title and the count where one card would be
	State->BirdPages.Reset();
	State->BirdPages.AddDefaulted();
	const ULyudBirdBook* Book = ULyudBirdBook::Get(Owner.Get());
	if (!Book)
	{
		return;
	}
	for (const FLyudBirdSeen& S : Book->Seen)
	{
		const int32 Room = State->BirdPages.Num() == 1 ? BirdsPerPage - 1 : BirdsPerPage;
		if (State->BirdPages.Last().Num() >= Room)
		{
			State->BirdPages.AddDefaulted();
		}
		State->BirdPages.Last().Add(S.Species);
	}
}

void SLyudDiaryScreen::PaginatePeople()
{
	// four friends a page; the first page has the title where one would be
	State->People.Reset();
	State->PeoplePages.Reset();
	if (const ULyudFriends* Friends = ULyudFriends::Get(Owner.Get()))
	{
		Friends->DiaryFriends(State->People);
	}
	State->PeoplePages.AddDefaulted();
	for (int32 I = 0; I < State->People.Num(); ++I)
	{
		const int32 Room = State->PeoplePages.Num() == 1 ? PeoplePerPage - 1 : PeoplePerPage;
		if (State->PeoplePages.Last().Num() >= Room)
		{
			State->PeoplePages.AddDefaulted();
		}
		State->PeoplePages.Last().Add(I);
	}
}

void SLyudDiaryScreen::PaginateCollections()
{
	// measured like «Дни» and «Прочитанное»: a set's head, then its pieces two to a row (each row as tall as its longer
	// wrapped label), its keepsake after the last; a set that does not fit goes on over the page under its head again
	State->Collections.Reset();
	State->CollectionPages.Reset();
	if (const ULyudCityThings* Things = ULyudCityThings::Get(Owner.Get()))
	{
		Things->CollectionViews(State->Collections);
	}
	State->CollectionPages.AddDefaulted();
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo CollHeadFont = LyudDiary::Hand(DiaryCollHeadSize, true), CollPieceFont = LyudDiary::Hand(DiaryCollPieceSize), CollNoteFont = LyudDiary::Hand(DiaryCollNoteSize);
	const float CollHeadLineH = Measure->GetMaxCharacterHeight(CollHeadFont) * 1.02f;
	const float CollPieceLineH = Measure->GetMaxCharacterHeight(CollPieceFont) * 1.02f;
	const float CollNoteLineH = Measure->GetMaxCharacterHeight(CollNoteFont) * 1.02f;
	// the first page has the title, the count of complete sets and (nothing begun) a line more
	const float CollRoom0 = LyudDiary::PageH - 96.f - 80.f - 170.f, CollRoom = LyudDiary::PageH - 96.f - 80.f;
	float Left = CollRoom0;
	for (int32 I = 0; I < State->Collections.Num(); ++I)
	{
		const ULyudCityThings::FCollectionView& V = State->Collections[I];
		const int32 N = V.Slots.Num();
		auto LabelLines = [&](int32 K)
		{
			return V.Labels.IsValidIndex(K) ? WrappedLines(*Measure, V.Labels[K].ToString(), CollPieceFont, DiaryCollTextWidth()) : 1;
		};
		auto RowH = [&](int32 K)
		{
			const int32 Lines = FMath::Max(LabelLines(K), K + 1 < N ? LabelLines(K + 1) : 1);
			return FMath::Max(Lines * CollPieceLineH, DiaryCollBox + 3.f) + DiaryCollRowGap;
		};
		float TailH = 0.f;
		if (!V.Reward.IsEmpty())
		{
			TailH += WrappedLines(*Measure, DiaryCollKeepsake(V).ToString(), CollNoteFont, DiaryCollRowWidth()) * CollNoteLineH;
		}
		if (V.FreeDays > 0)
		{
			TailH += CollNoteLineH;
		}
		int32 K = 0;
		for (;;)
		{
			const float HeadH = WrappedLines(*Measure, DiaryCollTitle(V, K > 0).ToString(), CollHeadFont, DiaryCollTitleWidth()) * CollHeadLineH
				+ 6.f + 10.f + 18.f;   // the rows' and the card's padding
			const float FirstH = K < N ? RowH(K) + (K + 2 >= N ? TailH : 0.f) : TailH;
			if (HeadH + FirstH > Left && State->CollectionPages.Last().Num() > 0)
			{
				State->CollectionPages.AddDefaulted();
				Left = CollRoom;
			}
			FLyudDiaryCollRun& Run = State->CollectionPages.Last().AddDefaulted_GetRef();
			Run.Set = I;
			Run.FirstPiece = K;
			Left -= HeadH;
			while (K < N)
			{
				const float H = RowH(K) + (K + 2 >= N ? TailH : 0.f);
				if (H > Left && K > Run.FirstPiece)
				{
					break;
				}
				Left -= H;
				K += 2;
			}
			K = FMath::Min(K, N);
			Run.EndPiece = K;
			if (K >= N)
			{
				if (N == 0)
				{
					Left -= TailH;
				}
				break;
			}
			// the rest of the set on the next page
			State->CollectionPages.AddDefaulted();
			Left = CollRoom;
		}
	}
}

void SLyudDiaryScreen::PaginateMemory()
{
	// each list from a page of its own: the title and the count first, then the rows as a page takes them (head + wrapped body)
	State->ReadRows.Reset();
	State->HeardRows.Reset();
	State->ReadPages.Reset();
	State->HeardPages.Reset();
	State->ReadCount = State->ReadAll = State->HeardCount = State->HeardAll = 0;
	if (const ULyudCityThings* Things = ULyudCityThings::Get(Owner.Get()))
	{
		Things->ReadViews(State->ReadRows, State->ReadCount, State->ReadAll);
		Things->HeardViews(State->HeardRows, State->HeardCount, State->HeardAll);
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo HeadFont = LyudDiary::Hand(DiaryMemHeadSize, true), BodyFont = LyudDiary::Hand(DiaryMemBodySize);
	const float LineH = Measure->GetMaxCharacterHeight(BodyFont) * 1.02f;
	const float HeadH = Measure->GetMaxCharacterHeight(HeadFont) + 8.f;
	const float Room0 = LyudDiary::PageH - 96.f - 80.f - 110.f, Room = LyudDiary::PageH - 96.f - 80.f;
	auto Lay = [&](const TArray<ULyudCityThings::FMemoryRow>& MemRows, TArray<TArray<int32>>& MemPages)
	{
		MemPages.AddDefaulted();
		float Left = Room0;
		for (int32 I = 0; I < MemRows.Num(); ++I)
		{
			const float H = HeadH + WrappedLines(*Measure, MemRows[I].Body.ToString(), BodyFont, DiaryMemTextWidth()) * LineH + 8.f;
			if (H > Left && MemPages.Last().Num())
			{
				MemPages.AddDefaulted();
				Left = Room;
			}
			MemPages.Last().Add(I);
			Left -= H;
		}
	};
	Lay(State->ReadRows, State->ReadPages);
	Lay(State->HeardRows, State->HeardPages);
}

void SLyudDiaryScreen::PaginateQuotes()
{
	// the newest quotes first: two under the stats on the first page, four a page after it
	State->QuotePages.Reset();
	State->QuotePages.AddDefaulted();
	const ULyudBooks* Books = ULyudBooks::Get(Owner.Get());
	if (!Books)
	{
		return;
	}
	for (int32 I = Books->GetQuotes().Num() - 1; I >= 0; --I)
	{
		const int32 Room = State->QuotePages.Num() == 1 ? QuotesFirstPage : QuotesPerPage;
		if (State->QuotePages.Last().Num() >= Room)
		{
			State->QuotePages.AddDefaulted();
		}
		State->QuotePages.Last().Add(I);
	}
}

void SLyudDiaryScreen::PaginateFriends()
{
	// the friends start on a page of their own after the birds'; none: no pages
	State->FriendPages.Reset();
	const ULyudAnimalFriends* Book = ULyudAnimalFriends::Get(Owner.Get());
	if (!Book || !Book->Friends.Num())
	{
		return;
	}
	State->FriendPages.AddDefaulted();
	for (const FLyudAnimalFriend& F : Book->Friends)
	{
		const int32 Room = State->FriendPages.Num() == 1 ? FriendsPerPage - 1 : FriendsPerPage;
		if (State->FriendPages.Last().Num() >= Room)
		{
			State->FriendPages.AddDefaulted();
		}
		State->FriendPages.Last().Add(F.AnimalId);
	}
}

void SLyudDiaryScreen::PaginateDays()
{
	// the days as a page takes them: the date line, the entry's lines wrapped beside the doodle, at least the doodle's height
	State->Days.Reset();
	State->DayPages.Reset();
	State->DayPages.AddDefaulted();
	if (const ULyudDayLog* Log = ULyudDayLog::Get(Owner.Get()))
	{
		Log->Entries(State->Days);
	}
	if (!State->Days.Num())
	{
		return;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const FSlateFontInfo Body = LyudDiary::Hand(DayBody), DateF = LyudDiary::Hand(DayDate, true);
	const float LineH = Measure->GetMaxCharacterHeight(Body) * 1.02f;
	const float Room0 = LyudDiary::PageH - 96.f - 80.f - 110.f, Room = LyudDiary::PageH - 96.f - 80.f;
	float Left = Room0;
	for (int32 I = 0; I < State->Days.Num(); ++I)
	{
		float Text = Measure->GetMaxCharacterHeight(DateF) + 4.f;
		for (const FText& L : State->Days[I].Lines)
		{
			Text += WrappedLines(*Measure, L.ToString(), Body, DayTextWidth()) * LineH + 2.f;
		}
		const float H = FMath::Max(Text, DoodleSize + 8.f) + 24.f;
		if (H > Left && State->DayPages.Last().Num())
		{
			State->DayPages.AddDefaulted();
			Left = Room;
		}
		State->DayPages.Last().Add(I);
		Left -= H;
	}
}

void SLyudDiaryScreen::Rebuild()
{
	Language = LyudText::Language();
	Paginate();
	PaginateBirds();
	PaginateFriends();
	const int32 DiarySpreads = FMath::Max(1, (State->DiaryPages.Num() + 1) / 2);
	PaginatePeople();
	PaginateDays();
	State->DiarySpreads = DiarySpreads;
	State->DaySpreads = FMath::Max(1, (State->DayPages.Num() + 1) / 2);
	const int32 PeopleSpreads = FMath::Max(1, (State->PeoplePages.Num() + 1) / 2);
	State->PeopleSpreads = PeopleSpreads;
	PaginateQuotes();
	const int32 BookSpreads = FMath::Max(1, (State->QuotePages.Num() + 1) / 2);
	State->BookSpreads = BookSpreads;
	PaginateCollections();
	const int32 CollectionSpreads = FMath::Max(1, (State->CollectionPages.Num() + 1) / 2);
	State->CollectionSpreads = CollectionSpreads;
	PaginateMemory();
	const int32 MemorySpreads = FMath::Max(1, (State->ReadPages.Num() + State->HeardPages.Num() + 1) / 2);
	const int32 BirdSpreads = FMath::Max(1, (State->BirdPages.Num() + State->FriendPages.Num() + 1) / 2);
	const FLyudDiarySpread Was = Spreads.IsValidIndex(Current) ? Spreads[Current] : FLyudDiarySpread();
	Spreads.Reset();
	Spreads.Add({ LyudDiary::ESection::Things, 0 });
	Spreads.Add({ LyudDiary::ESection::Quests, 0 });
	for (int32 P = 0; P < DiarySpreads + State->DaySpreads + PeopleSpreads + BookSpreads + CollectionSpreads + MemorySpreads; ++P)
	{
		Spreads.Add({ LyudDiary::ESection::Diary, P });
	}
	for (int32 P = 0; P < BirdSpreads; ++P)
	{
		Spreads.Add({ LyudDiary::ESection::Birds, P });
	}
	Spreads.Add({ LyudDiary::ESection::Map, 0 });
	// stay on the same spread (or the same section's last one, if it got shorter)
	Current = 0;
	for (int32 I = 0; I < Spreads.Num(); ++I)
	{
		if (Spreads[I].Section == Was.Section && Spreads[I].Part <= Was.Part)
		{
			Current = I;
		}
	}
	Refresh();
}

void SLyudDiaryScreen::Refresh()
{
	// the live spread's buttons and lists, for the keys (the cursor stays on the same place in the list after a click)
	Pad.Targets.Reset();
	Pad.Scrolls.Reset();
	Pad.Runs.Reset();
	GLyudDiaryPadCollect = &Pad;
	Live = MakeSpread(Current);
	GLyudDiaryPadCollect = nullptr;
	LiveBox->SetContent(Live.ToSharedRef());
	TabsBox->SetContent(MakeTabs());
	if (bPadShown)
	{
		const int32 Keep = Pad.Targets.IsValidIndex(PadIndex) ? PadIndex : PadDefault();
		PadIndex = INDEX_NONE;
		PadSet(Keep);
	}
}

int32 SLyudDiaryScreen::PadDefault() const
{
	// the thing chosen on the page, else the first one
	for (int32 I = 0; I < Pad.Targets.Num(); ++I)
	{
		const TSharedPtr<SLyudInkButton> B = Pad.Targets[I].Pin();
		if (B.IsValid() && B->IsSelected())
		{
			return I;
		}
	}
	return Pad.Targets.Num() ? 0 : INDEX_NONE;
}

void SLyudDiaryScreen::PadSet(int32 I)
{
	if (Pad.Targets.IsValidIndex(PadIndex))
	{
		if (const TSharedPtr<SLyudInkButton> Was = Pad.Targets[PadIndex].Pin())
		{
			Was->SetPadCursor(false);
		}
	}
	PadIndex = Pad.Targets.IsValidIndex(I) ? I : INDEX_NONE;
	TSharedPtr<SLyudInkButton> Now;
	if (PadIndex != INDEX_NONE)
	{
		Now = Pad.Targets[PadIndex].Pin();
	}
	if (!Now.IsValid())
	{
		return;
	}
	Now->SetPadCursor(bPadShown);
	if (!bPadShown)
	{
		return;
	}
	// a row of a list that scrolls is brought into sight
	static const FName ScrollType(TEXT("SScrollBox"));
	for (TSharedPtr<SWidget> Up = Now->GetParentWidget(); Up.IsValid(); Up = Up->GetParentWidget())
	{
		if (Up->GetType() == ScrollType)
		{
			StaticCastSharedPtr<SScrollBox>(Up)->ScrollDescendantIntoView(Now, true, EDescendantScrollDestination::IntoView);
			break;
		}
	}
}

bool SLyudDiaryScreen::PadMove(int32 DX, int32 DY)
{
	if (!bPadShown || !Pad.Targets.IsValidIndex(PadIndex) || !Pad.Targets[PadIndex].IsValid())
	{
		// the first key shows the cursor where it would start
		bPadShown = true;
		PadIndex = INDEX_NONE;
		PadSet(PadDefault());
		return PadIndex != INDEX_NONE;
	}
	// in a list or a grid that scrolls: along it by its order while there is a row that way
	const FLyudDiaryPad::FRun* Run = Pad.Runs.FindByPredicate([this](const FLyudDiaryPad::FRun& R) { return PadIndex >= R.First && PadIndex < R.End; });
	if (Run)
	{
		const int32 InRun = PadIndex - Run->First;
		int32 Next = INDEX_NONE;
		if (DY != 0)
		{
			Next = PadIndex + DY * Run->Columns;
		}
		else if (Run->Columns > 1 && (DX > 0 ? InRun % Run->Columns < Run->Columns - 1 : InRun % Run->Columns > 0))
		{
			Next = PadIndex + DX;
		}
		if (Next >= Run->First && Next < Run->End && Pad.Targets[Next].IsValid())
		{
			PadSet(Next);
			return true;
		}
	}
	const TSharedPtr<SLyudInkButton> FromButton = Pad.Targets[PadIndex].Pin();
	const FGeometry& From = FromButton->GetTickSpaceGeometry();
	const FVector2D FromSize(From.GetAbsoluteSize());
	const FVector2D C = FVector2D(From.GetAbsolutePosition()) + FromSize * 0.5;
	const FVector2D Dir(static_cast<double>(DX), static_cast<double>(DY));
	// how far a target has to be past this one's middle to count as "that way" (rows of one line side by side are not above)
	const double Edge = FMath::Abs(Dir.X) * FromSize.X * 0.25 + FMath::Abs(Dir.Y) * FromSize.Y * 0.25;
	int32 Best = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();
	for (int32 I = 0; I < Pad.Targets.Num(); ++I)
	{
		// (leaving a list: not back into it by the places its rows had before it scrolled)
		if (I == PadIndex || (Run && I >= Run->First && I < Run->End))
		{
			continue;
		}
		const TSharedPtr<SLyudInkButton> B = Pad.Targets[I].Pin();
		if (!B.IsValid())
		{
			continue;
		}
		const FGeometry& G = B->GetTickSpaceGeometry();
		const FVector2D Size(G.GetAbsoluteSize());
		if (Size.X < 1.0 || Size.Y < 1.0)
		{
			// not drawn yet
			continue;
		}
		const FVector2D D = FVector2D(G.GetAbsolutePosition()) + Size * 0.5 - C;
		const double Along = D.X * Dir.X + D.Y * Dir.Y;
		const double Across = FMath::Abs(D.X * Dir.Y - D.Y * Dir.X);
		// within a wide cone that way (down from the foot of the left page is not the top of the right one)
		if (Along <= Edge || Across > Along * 2.5 + 40.0)
		{
			continue;
		}
		const double Score = Along + Across * 2.5;
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = I;
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	PadSet(Best);
	return true;
}

void SLyudDiaryScreen::PadUse()
{
	const TSharedPtr<SLyudInkButton> B = bPadShown && Pad.Targets.IsValidIndex(PadIndex) ? Pad.Targets[PadIndex].Pin() : TSharedPtr<SLyudInkButton>();
	if (!B.IsValid())
	{
		PadMove(0, 0);
		return;
	}
	// the lists keep their place across the rebuild a press may ask for
	for (const TPair<FName, TWeakPtr<SScrollBox>>& S : Pad.Scrolls)
	{
		if (const TSharedPtr<SScrollBox> Box = S.Value.Pin())
		{
			State->Scrolls.Add(S.Key, Box->GetScrollOffset());
		}
	}
	B->Press();
}

void SLyudDiaryScreen::PadHide()
{
	if (bPadShown)
	{
		bPadShown = false;
		PadSet(PadIndex);
	}
}

void SLyudDiaryScreen::PadMap(const FVector2D& Stick, float InZoom, float DeltaTime)
{
	if (Live && Live->GetMap())
	{
		// a full stick crosses about half the page in a second; a full trigger zooms one wheel step in a quarter second
		Live->GetMap()->PadNudge(Stick * (520.0 * DeltaTime), InZoom * 4.f * DeltaTime);
	}
}

TSharedRef<SLyudDiarySpread> SLyudDiaryScreen::MakeSpread(int32 I)
{
	TWeakPtr<SLyudDiaryScreen> Weak = StaticCastSharedRef<SLyudDiaryScreen>(AsShared());
	return SNew(SLyudDiarySpread).Owner(Owner.Get()).Spread(Spreads[FMath::Clamp(I, 0, Spreads.Num() - 1)]).State(State).PageNumber(2 * I + 2)
		.OnChanged_Lambda([Weak]()
		{
			// rebuilt next frame: the click that asked for it is still running in the old page
			if (TSharedPtr<SLyudDiaryScreen> S = Weak.Pin())
			{
				S->Language.Reset();
			}
		});
}

int32 SLyudDiaryScreen::SpreadFor(ELyudScreenTab Tab) const
{
	const LyudDiary::ESection S = Tab == ELyudScreenTab::Inventory ? LyudDiary::ESection::Things : Tab == ELyudScreenTab::Journal ? LyudDiary::ESection::Quests
		: Tab == ELyudScreenTab::Diary ? LyudDiary::ESection::Diary : Tab == ELyudScreenTab::Birds ? LyudDiary::ESection::Birds : LyudDiary::ESection::Map;
	int32 Found = 0;
	for (int32 I = 0; I < Spreads.Num(); ++I)
	{
		// the diary's newest entries (its last spread before the «Люди» pages that follow them)
		if (Spreads[I].Section == S && !(S == LyudDiary::ESection::Diary && Spreads[I].Part >= State->DiarySpreads))
		{
			Found = I;
			if (S != LyudDiary::ESection::Diary)
			{
				break;
			}
		}
	}
	return Found;
}

void SLyudDiaryScreen::SetSpread(int32 I)
{
	Current = FMath::Clamp(I, 0, Spreads.Num() - 1);
	// a new spread: the cursor starts again on its chosen thing (or its first)
	PadIndex = INDEX_NONE;
	Refresh();
	if (ULyudGameScreen* O = Owner.Get())
	{
		O->OnSpreadShown();
	}
}

int32 SLyudDiaryScreen::TabsOnLeft() const
{
	if (!Spreads.IsValidIndex(Current))
	{
		return 0;
	}
	const FLyudDiarySpread& S = Spreads[Current];
	return static_cast<int32>(S.Section) + (S.Part > 0 ? 1 : 0);
}

bool SLyudDiaryScreen::TurnTo(int32 I)
{
	I = FMath::Clamp(I, 0, Spreads.Num() - 1);
	if (I == Current || bTurning)
	{
		return false;
	}
	ULyudGameScreen* O = Owner.Get();
	UTextureRenderTarget2D* From = O ? O->PictureTarget(0) : nullptr;
	UTextureRenderTarget2D* To = O ? O->PictureTarget(1) : nullptr;
	const int32 Sheets = FMath::Abs(I - Current);
	if (!From || !To)
	{
		SetSpread(I);
		return true;
	}
	DrawSpread(Current, From);
	DrawSpread(I, To);
	Flip->Start(From, To, I > Current, Sheets);
	Flip->SetVisibility(EVisibility::HitTestInvisible);
	LiveBox->SetContent(SNew(SSpacer));
	TurnTarget = I;
	TurnTime = 0.f;
	TurnLength = Sheets > 1 ? 0.62f : 0.48f;
	bTurning = true;
	O->PlayDiarySound(Sheets > 1 ? TEXT("diary_pages") : TEXT("diary_page"));
	return true;
}

void SLyudDiaryScreen::ShowPlace(FName Place)
{
	if (const FLyudMapPlace* P = ULyudQuests::FindPlace(Place))
	{
		State->MapCenter = P->At;
		State->MapZoom = 1.5f;
		State->bMapSet = true;
		if (Live && Live->GetMap())
		{
			Live->GetMap()->CenterOn(P->At, 1.5f);
		}
	}
}

void SLyudDiaryScreen::CenterMapOnPlayer()
{
	if (Live && Live->GetMap())
	{
		Live->GetMap()->CenterOnPlayer();
	}
}

void SLyudDiaryScreen::DrawSpread(int32 I, UTextureRenderTarget2D* Target)
{
	if (!Target || !Spreads.IsValidIndex(I))
	{
		return;
	}
	const bool bGamma = CVarPictureGamma.GetValueOnGameThread() != 0;
	if (!Renderer)
	{
		Renderer = MakeUnique<FWidgetRenderer>(bGamma, true);
	}
	const FVector2D Size(Target->SizeX, Target->SizeY);
	TSharedRef<SWidget> W = SNew(SDPIScaler).DPIScale(Size.Y / LyudDiary::PageH)
		[
			SNew(SBox).WidthOverride(LyudDiary::SpreadW).HeightOverride(LyudDiary::PageH)[MakeSpread(I)]
		];
	// twice: the first pass lays the text out (wrapped lines know their width only after a layout)
	Renderer->DrawWidget(Target, W, Size, 0.f, false);
	Renderer->DrawWidget(Target, W, Size, 0.f, false);
}

TSharedRef<SWidget> SLyudDiaryScreen::MakeTabs()
{
	// a card tab for each section on the fore-edges: right of the spread for what is ahead, left for what is behind
	TSharedRef<SCanvas> C = SNew(SCanvas);
	const int32 OnLeft = TabsOnLeft();
	for (int32 K = 0; K < static_cast<int32>(LyudDiary::ESection::Num); ++K)
	{
		const LyudDiary::ESection S = static_cast<LyudDiary::ESection>(K);
		const bool bLeft = K < OnLeft;
		const float H = 184.f, W = LyudDiary::TabRoom - 8.f;
		const float Y = LyudDiary::TabY(K) - H * 0.5f + 92.f;
		const float X = bLeft ? 8.f : LyudDiary::TabRoom + LyudDiary::SpreadW;
		const bool bHere = Spreads.IsValidIndex(Current) && Spreads[Current].Section == S;
		C->AddSlot().Position(FVector2D(X, Y)).Size(FVector2D(W, H))
		[
			SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Box).Selected(false).Seed(900 + K).MarkColor(LyudDiary::PencilFaint).PadTarget(false)
			.OnClicked_Lambda([this, S]()
			{
				for (int32 I = 0; I < Spreads.Num(); ++I)
				{
					if (Spreads[I].Section == S)
					{
						TurnTo(S == LyudDiary::ESection::Diary ? SpreadFor(ELyudScreenTab::Diary) : I);
						break;
					}
				}
			})
			[
				SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(LyudDiary::TabColor(S) * (bHere ? 1.f : 0.86f))
			]
		];
		// the name written along the tab: laid out the tab's length wide, then turned onto it
		const FVector2D LabelSize(H - 16.f, W);
		C->AddSlot().Position(FVector2D(X + W * 0.5f, Y + H * 0.5f) - LabelSize * 0.5f).Size(LabelSize)
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center).Visibility(EVisibility::HitTestInvisible)
			.RenderTransformPivot(FVector2D(0.5f, 0.5f)).RenderTransform(FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(bLeft ? -90.f : 90.f))))
			[
				SNew(STextBlock).Text(LyudText::Get(SectionKey(S))).Font(LyudDiary::Hand(26.f, true)).ColorAndOpacity(LyudDiary::Ink).Justification(ETextJustify::Center)
			]
		];
	}
	return C;
}

TSharedRef<SWidget> SLyudDiaryScreen::MakeCorner(bool bRight)
{
	// a dog-ear at the bottom corner: turns a page forward (right) or back (left)
	return SNew(SBox).WidthOverride(120.f).HeightOverride(110.f)
		[
			SNew(SLyudInkButton).HoverMark(LyudDiary::EMark::Circle).Seed(bRight ? 501 : 502).MarkColor(LyudDiary::PencilFaint).Inset(FMargin(30.f, 30.f)).PadTarget(false)
			.OnClicked_Lambda([this, bRight]() { TurnTo(Current + (bRight ? 1 : -1)); })
			[
				SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Visibility_Lambda([this, bRight]() { return (bRight ? Current + 1 < Spreads.Num() : Current > 0) ? EVisibility::Visible : EVisibility::Hidden; })
				[
					SNew(SBox).WidthOverride(48.f).HeightOverride(22.f)
					.RenderTransformPivot(FVector2D(0.5f, 0.5f)).RenderTransform(FSlateRenderTransform(FScale2D(bRight ? 1.f : -1.f, 1.f)))
					[
						SNew(SLyudInkMark).Kind(LyudDiary::EMark::Arrow).Color(LyudDiary::Pencil).Seed(bRight ? 503 : 504).Thickness(2.4f)
					]
				]
			]
		];
}

#include "UI/LyudBirdGuide.h"
#include "UI/SLyudFade.h"

#include "Audio/LyudSoundscape.h"
#include "Birds/BirdLife.h"
#include "Birds/BirdSpecies.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fishing/LyudFishBook.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Hand/LyudHeldProp.h"
#include "HeroCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIStyle.h"
#include "UI/SLyudMapView.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/LyudLeaveKey.h"

namespace
{
	TAutoConsoleVariable<float> CVarGuideRadius(TEXT("lyud.BirdGuide.Radius"), 300.f,
		TEXT("How far round the hero the bird guide (and the map's bird layer) sees the live birds, metres."));

	/** The guide's printing: dark green ink on a warm off-white page. */
	const FLinearColor GuideInk(0.08f, 0.2f, 0.14f);
	const FLinearColor GuideInkSoft(0.25f, 0.33f, 0.28f);
	const FLinearColor GuidePaper(0.93f, 0.91f, 0.84f);

	/** A species' printed colour: its most colourful plumage tone, darkened or lightened enough to read on paper and on the map. */
	FLinearColor PrintColor(const FBirdSpecies& S)
	{
		FLinearColor Best = FLinearColor(0.2f, 0.2f, 0.2f);
		float BestChroma = -1.f;
		for (const FLinearColor& C : S.Palette)
		{
			const FLinearColor Srgb = C.ToFColorSRGB().ReinterpretAsLinear();
			const float Chroma = FMath::Max3(Srgb.R, Srgb.G, Srgb.B) - FMath::Min3(Srgb.R, Srgb.G, Srgb.B);
			if (Chroma > BestChroma)
			{
				BestChroma = Chroma;
				Best = C;
			}
		}
		FLinearColor Hsv = Best.LinearRGBToHSV();
		// no paler than mid-tone (a jackdaw's grey or a gull's cream vanish on the paper)
		Hsv.B = FMath::Clamp(Hsv.B, 0.12f, 0.4f);
		Hsv.G = FMath::Max(Hsv.G, 0.35f);
		return Hsv.HSVToLinearRGB();
	}
}

// ------------------------------------------------------------------ the guide's state

const FName ULyudBirdGuide::ItemId(TEXT("bird_guide"));

ULyudBirdGuide* ULyudBirdGuide::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULyudBirdGuide>() : nullptr;
}

void ULyudBirdGuide::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULyudSaveSubsystem* Saves = Collection.InitializeDependency<ULyudSaveSubsystem>())
	{
		Saves->RegisterSaveObject(TEXT("BirdGuide"), this);
		// this object outlives the level: a new game begins with the map's bird layer on again, not as the last game left it
		Saves->OnNewGame.AddWeakLambda(this, [this]() { bMapLayer = true; });
		// and a load whose save has no record of the guide (made before it) too
		Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { bMapLayer = true; });
	}
}

bool ULyudBirdGuide::IsOwned(const UObject* WorldContext)
{
	const ULyudInventory* Inv = ULyudInventory::Get(WorldContext);
	return Inv && Inv->Count(ItemId) > 0;
}

float ULyudBirdGuide::Radius()
{
	return FMath::Max(20.f, CVarGuideRadius.GetValueOnGameThread());
}

TArray<FLyudGuideBird> ULyudBirdGuide::BirdsNearHero(const UObject* WorldContext, FVector2D* HeroAt)
{
	TArray<FLyudGuideBird> Out;
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(WorldContext);
	if (!Pawn)
	{
		return Out;
	}
	// the hero as a bird (bird flight) is the pawn too: the guide sees round wherever he is
	const FVector Feet = Pawn->GetActorLocation();
	const FLyudMapFrame& F = ULyudQuests::Frame();
	if (HeroAt)
	{
		*HeroAt = F.FromWorld(Feet);
	}
	if (!Life || !Life->IsRunning())
	{
		return Out;
	}
	// a cylinder, not a ball: the birds high over the hero count as near
	const float R = Radius() * 100.f;
	for (const int32 Id : Life->FindBirdsNear(Feet, R * 1.5f))
	{
		FBirdLifeInfo B;
		if (!Life->GetBird(Id, B) || FVector::Dist2D(B.Location, Feet) > R || B.Activity == EBirdActivity::Claimed)
		{
			continue;
		}
		FLyudGuideBird G;
		G.Id = Id;
		G.Species = B.SpeciesId;
		G.At = F.FromWorld(B.Location);
		G.Velocity = FVector2D(B.Velocity.X, B.Velocity.Y) / 100.0;
		switch (B.Activity)
		{
		case EBirdActivity::Takeoff: case EBirdActivity::Fly: case EBirdActivity::Land: case EBirdActivity::Hawk:
		case EBirdActivity::Soar: case EBirdActivity::Flee: case EBirdActivity::Chase: case EBirdActivity::Mob: case EBirdActivity::Murmur:
			G.bFlying = true;
			break;
		case EBirdActivity::Swim:
			G.bOnWater = true;
			break;
		case EBirdActivity::Sleep:
			G.bAsleep = true;
			break;
		default:
			break;
		}
		if (const FBirdSpecies* S = UBirdSpeciesLibrary::Find(B.SpeciesId))
		{
			G.Color = PrintColor(*S);
			G.LengthCm = S->LengthCm;
		}
		Out.Add(G);
	}
	return Out;
}

// ------------------------------------------------------------------ the open guide

/** The guide's spread: its map round the hero on the left, the species near him listed on the right. */
class SLyudBirdGuidePage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudBirdGuidePage) {}
		SLATE_ARGUMENT(ULyudGameScreen*, Screen)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Screen = InArgs._Screen;
		BuildPage();
		RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
		{
			// the language changed in the menu (F10 over the open guide): the printed headings follow it, not only the list
			if (PageLanguage != LyudText::Language())
			{
				BuildPage();
			}
			RebuildLegend();
			return EActiveTimerReturnType::Continue;
		}));
	}

	/** The keys' and the pad's cursor on the list: the next species up or down (the first press picks the top one); its
	 *  birds are ringed on the map. */
	void PadStep(int32 Step)
	{
		int32 At = RowSpecies.IndexOfByKey(Picked);
		At = At == INDEX_NONE ? 0 : FMath::Clamp(At + Step, 0, RowSpecies.Num() - 1);
		SetPicked(RowSpecies.IsValidIndex(At) ? RowSpecies[At] : FName());
		if (RowWidgets.IsValidIndex(At) && LegendScroll)
		{
			LegendScroll->ScrollDescendantIntoView(RowWidgets[At], true, EDescendantScrollDestination::IntoView);
		}
	}

	/** The triggers zoom the guide's map (wheel steps). */
	void PadZoom(float Steps)
	{
		if (Map)
		{
			Map->PadNudge(FVector2D::ZeroVector, Steps);
		}
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
	{
		// the mouse takes over from the keys: its hover names the birds
		if (!Picked.IsNone() && MouseEvent.GetCursorDelta().SizeSquared() > 4.f)
		{
			SetPicked(FName());
		}
		return SCompoundWidget::OnMouseMove(MyGeometry, MouseEvent);
	}

private:
	TWeakObjectPtr<ULyudGameScreen> Screen;
	TSharedPtr<SVerticalBox> Legend;
	TSharedPtr<SScrollBox> LegendScroll;
	TSharedPtr<SLyudMapView> Map;
	/** The legend's species in their order, and each row's widget (to scroll to it). */
	TArray<FName> RowSpecies;
	TArray<TSharedRef<SWidget>> RowWidgets;
	/** The species under the keys' cursor (none: the mouse's hover rules). */
	FName Picked;

	void SetPicked(FName Species)
	{
		Picked = Species;
		if (Map)
		{
			Map->SetPicked(Species);
		}
	}
	/** What the legend shows now (language and rows), to rebuild it only when that changes. */
	FString LegendShown;
	bool bLegendBuilt = false;
	/** The language the page's headings were printed in. */
	FString PageLanguage;

	void BuildPage()
	{
		PageLanguage = LyudText::Language();
		static const FSlateRoundedBoxBrush Page(GuidePaper, 8.f, FLinearColor(0.3f, 0.36f, 0.3f), 2.f);
		static const FSlateRoundedBoxBrush Frame(FLinearColor(0.f, 0.f, 0.f, 0.f), 2.f, GuideInk, 2.f);
		Legend = SNew(SVerticalBox);
		bLegendBuilt = false;
		RebuildLegend();
		const int32 R = FMath::RoundToInt(ULyudBirdGuide::Radius());
		const FName WasPicked = Picked;
		ChildSlot
		[
			SNew(SLyudFade).Duration(LyudFadeTime::In).Offset(FVector2f(0.f, 0.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(LyudUI::ShadeBrush())]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBorder).BorderImage(&Page).Padding(FMargin(30.f, 22.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(LyudUI::Font(30, "Bold")).ColorAndOpacity(GuideInk).Text(LyudText::Get(TEXT("ui.guide.title")))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 14)
						[
							SNew(STextBlock).Font(LyudUI::Font(16, "Italic")).ColorAndOpacity(GuideInkSoft)
							.Text(LyudText::Get(TEXT("ui.guide.subtitle"), { FStringFormatArg(R) }))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBorder).BorderImage(&Frame).Padding(2.f)
								[
									SNew(SBox).WidthOverride(700.f).HeightOverride(640.f)[SAssignNew(Map, SLyudMapView).Owner(Screen.Get()).bGuide(true)]
								]
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(26, 0, 0, 0)
							[
								SNew(SBox).WidthOverride(340.f).HeightOverride(644.f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
									[
										SNew(STextBlock).Font(LyudUI::Font(20, "Bold")).ColorAndOpacity(GuideInk).Text(LyudText::Get(TEXT("ui.guide.near")))
									]
									+ SVerticalBox::Slot().FillHeight(1.f)[SAssignNew(LegendScroll, SScrollBox) + SScrollBox::Slot()[Legend.ToSharedRef()]]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
						[
							SNew(STextBlock).Font(LyudUI::Font(14)).ColorAndOpacity(GuideInkSoft).AutoWrapText(true).Text(LyudText::Get(TEXT("ui.guide.hint")))
						]
					]
				]
			]
		];
		// (a new map on a language change: it rings the same species)
		SetPicked(WasPicked);
	}

	void RebuildLegend()
	{
		struct FRow { FName Species; int32 N = 0; int32 Flying = 0; FLinearColor Color; FName Voice; };
		TArray<FRow> Rows;
		const TArray<FLyudGuideBird> Birds = ULyudBirdGuide::BirdsNearHero(Screen.Get());
		for (const FLyudGuideBird& B : Birds)
		{
			FRow* Row = Rows.FindByPredicate([&B](const FRow& R) { return R.Species == B.Species; });
			if (!Row)
			{
				Row = &Rows.AddDefaulted_GetRef();
				Row->Species = B.Species;
				Row->Color = B.Color;
			}
			++Row->N;
			Row->Flying += B.bFlying ? 1 : 0;
		}
		Rows.Sort([](const FRow& A, const FRow& B) { return A.N != B.N ? A.N > B.N : A.Species.LexicalLess(B.Species); });
		// what each species here last said, and what it means (docs/bird_voices.md)
		if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(Screen.Get()))
		{
			for (FRow& Row : Rows)
			{
				Life->LastVoiceOf(Row.Species, Row.Voice);
			}
		}
		// the same rows as last time (the usual case): keep the widgets, don't rebuild them every half second
		FString Shown = LyudText::Language();
		for (const FRow& Row : Rows)
		{
			Shown += FString::Printf(TEXT("|%s %d %d %s %s"), *Row.Species.ToString(), Row.N, Row.Flying, *Row.Color.ToString(), *Row.Voice.ToString());
		}
		if (bLegendBuilt && Shown == LegendShown)
		{
			return;
		}
		bLegendBuilt = true;
		LegendShown = MoveTemp(Shown);
		Legend->ClearChildren();
		RowSpecies.Reset();
		RowWidgets.Reset();
		if (Rows.Num() == 0)
		{
			Legend->AddSlot().AutoHeight()
			[
				SNew(STextBlock).Font(LyudUI::Font(16, "Italic")).ColorAndOpacity(GuideInkSoft).AutoWrapText(true).Text(LyudText::Get(TEXT("ui.guide.none")))
			];
			return;
		}
		for (const FRow& Row : Rows)
		{
			const FBirdSpecies* S = UBirdSpeciesLibrary::Find(Row.Species);
			const FText Name = S ? S->DisplayName() : FText::FromName(Row.Species);
			const FText Latin = S ? FText::FromString(S->Latin) : FText::GetEmpty();
			// the number level with the name, how many of them fly under it, level with the Latin
			// a fixed wrap width: the rows are rebuilt twice a second, and an auto-wrapping text sizes itself a frame late
			constexpr float NameWidth = 190.f;
			const FText Flying = Row.Flying > 0 ? LyudText::Get(TEXT("ui.guide.n_flying"), { FStringFormatArg(Row.Flying) }) : FText::GetEmpty();
			const FText Voice = Row.Voice.IsNone() ? FText::GetEmpty() : LyudText::Get(*FString::Printf(TEXT("ui.guide.voice.%s"), *Row.Voice.ToString()));
			const FName Species = Row.Species;
			TSharedRef<SWidget> RowWidget = SNew(SBorder).Padding(FMargin(6.f, 3.f))
				.BorderImage_Lambda([this, Species]() { return Picked == Species ? LyudUI::FocusRingBrush() : LyudUI::NoBrush(); })
				[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
				[
					SNew(SBox).WidthOverride(14.f).HeightOverride(14.f)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(Row.Color)]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(LyudUI::Font(16, "Bold")).ColorAndOpacity(GuideInk).WrapTextAt(NameWidth).Text(Name)]
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(LyudUI::Font(12, "Italic")).ColorAndOpacity(GuideInkSoft).WrapTextAt(NameWidth).Text(Latin)]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(LyudUI::Font(12)).ColorAndOpacity(GuideInk).WrapTextAt(NameWidth).Text(Voice)
						.Visibility(Row.Voice.IsNone() ? EVisibility::Collapsed : EVisibility::HitTestInvisible)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 14, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock).Font(LyudUI::Font(16, "Bold")).ColorAndOpacity(GuideInk).Text(FText::AsNumber(Row.N))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock).Font(LyudUI::Font(12, "Italic")).ColorAndOpacity(GuideInkSoft).Text(Flying)
					]
				]
				];
			RowSpecies.Add(Species);
			RowWidgets.Add(RowWidget);
			Legend->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[RowWidget];
		}
		Legend->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(STextBlock).Font(LyudUI::Font(14, "Italic")).ColorAndOpacity(GuideInkSoft)
			.Text(LyudText::Get(TEXT("ui.guide.total"), { FStringFormatArg(Birds.Num()), FStringFormatArg(Rows.Num()) }))
		];
	}
};

ULyudBirdGuideScreen* ULyudBirdGuideScreen::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudBirdGuideScreen>() : nullptr;
}

void ULyudBirdGuideScreen::Deinitialize()
{
	bGoing = true;
	Close();
	if (GuideHands.IsValid())
	{
		GuideHands->Destroy(GetWorld(), this);
	}
	Super::Deinitialize();
}

void ULyudBirdGuideScreen::PlayGuideSound(FName Pool) const
{
	// the cover and the pages, a little below and before the eyes where the book is (as the library's books, LyudBooks.cpp)
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Sound && Pawn)
	{
		Sound->PlayEffect(Pool, Pawn->GetPawnViewLocation() + Pawn->GetActorForwardVector() * 40.f - FVector(0.f, 0.f, 30.f), 0.7f);
	}
}

void ULyudBirdGuideScreen::HoldGuide(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(World);
	// the diary taking the hands (it holds its own book at the same priority) or the hands on the bars or the rungs: no guide
	const bool bDiary = GameScreen && GameScreen->IsOpen();
	const bool bWant = IsOpen() && Hero && !Hero->IsHandTaken() && !bDiary;
	if (!bWant && GuideUp <= 0.f)
	{
		return;     // (nothing to do on every other frame of the game)
	}
	GuideUp = bDiary || !Hero ? 0.f : FMath::FInterpConstantTo(GuideUp, bWant ? 1.f : 0.f, DeltaTime, bWant ? 3.f : 2.6f);
	if (GuideUp <= 0.f)
	{
		if (GuideHands.IsValid())
		{
			GuideHands->Release(World, this);
		}
		return;
	}
	// the open book's halves leaning up 12 degrees about the spine, as the library's book (blender/humans/props.py book())
	constexpr float BirdGuideHalfCos = 0.97815f, BirdGuideHalfSin = 0.20791f;
	if (!GuideHands.IsValid())
	{
		FReachShape GuideShape;
		for (const float Side : { 1.f, -1.f })
		{
			const FVector Along(BirdGuideHalfCos, 0.f, Side * BirdGuideHalfSin);
			const FVector Out(-Side * BirdGuideHalfSin, 0.f, BirdGuideHalfCos);
			FReachPrim Half;
			Half.Kind = FReachPrim::EKind::Box;
			Half.Xf = FTransform(FRotationMatrix::MakeFromXZ(Along * Side, Out).ToQuat(), Along * (Side * 6.25f) - Out * 0.8f);
			Half.Extent = FVector(6.25f, 9.5f, 0.8f);
			GuideShape.Prims.Add(Half);
		}
		GuideHands = MakePimpl<FLyudHeldProp>(TEXT("/Game/Characters/Humans/Props/SM_Prop_book.SM_Prop_book"), GuideShape);
	}
	// from the right hip up to before the chest, the pages toward the eyes, as a book is read (ULyudBookScreen::HoldBook):
	// under the guide's page on the screen its lower edge and the two hands frame the page from beneath; seated, off the
	// thighs, a little lower and flatter
	const bool bSeatedRead = Hero->IsSeated();
	const float K = FMath::SmoothStep(0.f, 1.f, GuideUp);
	const FVector At = bSeatedRead ? FMath::Lerp(FVector(34.f, 1.f, -60.f), FVector(42.f, 0.f, -16.f), K)
		: FMath::Lerp(FVector(24.f, 9.f, -60.f), FVector(39.f, 0.f, -13.f), K);
	const FVector ReadFace = bSeatedRead ? FVector(-0.848f, 0.f, 0.530f) : FVector(-0.883f, 0.f, 0.469f);
	const FVector Face = FMath::Lerp(bSeatedRead ? FVector(-0.1f, 0.f, 1.f) : FVector(-0.25f, 0.f, 0.97f), ReadFace, K).GetSafeNormal();
	FLyudHeldPropPose Pose;
	Pose.Prop = FTransform(FRotationMatrix::MakeFromXZ(FVector(0.f, -1.f, 0.f), Face).ToQuat(), At);
	const FVector Across = Pose.Prop.GetUnitAxis(EAxis::X), Up = Pose.Prop.GetUnitAxis(EAxis::Y), Pages = Pose.Prop.GetUnitAxis(EAxis::Z);
	// a palm under each half's back cover toward its outer edge and lower corner, the fingers spread up behind it
	Pose.Right.Pos = Pose.Prop.TransformPosition(FVector(-9.f, -5.5f, -1.2f));
	FLyudHeldProp::Square(Pose.Right, Up * 0.8f - Across * 0.35f, Pages * BirdGuideHalfCos + Across * BirdGuideHalfSin);
	Pose.Right.Curl = 0.45f;
	Pose.Right.BlendTime = 0.3f;
	Pose.Left.Pos = Pose.Prop.TransformPosition(FVector(9.f, -5.5f, -1.2f));
	FLyudHeldProp::Square(Pose.Left, Up * 0.8f + Across * 0.35f, Pages * BirdGuideHalfCos - Across * BirdGuideHalfSin);
	Pose.Left.Curl = 0.4f;
	Pose.Left.BlendTime = 0.3f;
	GuideHands->Hold(Hero, Pose, this, EHeroHoldPriority::Book);
}

void ULyudBirdGuideScreen::Lock(bool bLock)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	PC->SetIgnoreLookInput(bLock);
	PC->SetIgnoreMoveInput(bLock);
	PC->bShowMouseCursor = bLock;
	if (bLock)
	{
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void ULyudBirdGuideScreen::Open()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(World);
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	// one book open at a time: not over the angler's book
	const ULyudFishBookScreen* FishBook = ULyudFishBookScreen::Get(World);
	if (IsOpen() || !Viewport || !ULyudBirdGuide::IsOwned(World) || (GameScreen && GameScreen->IsOpen()) || (UI && UI->IsOpen())
		|| (FishBook && FishBook->IsOpen()))
	{
		return;
	}
	Page = SNew(SLyudBirdGuidePage).Screen(ULyudGameScreen::Get(World));
	Viewport->AddViewportWidgetContent(Page.ToSharedRef(), 65);
	OpenedFrame = GFrameCounter;
	PlayGuideSound(TEXT("diary_open"));
	Lock(true);
	// the guide's keys are its own: E under it must not run the town's thing the hero stands at
	if (ULyudInventoryUI* ScreenUI = ULyudInventoryUI::Get(World))
	{
		ScreenUI->SetExternalScreen(this);
	}
}

void ULyudBirdGuideScreen::Close()
{
	if (!Page)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			const TSharedRef<SWidget> Going = Page.ToSharedRef();
			if (bGoing)
			{
				Viewport->RemoveViewportWidgetContent(Going);
			}
			else
			{
				// fades in place with its shade and leaves the viewport then (the keys are the game's at once)
				SLyudFade::FadeAway(Going, [WeakViewport = TWeakObjectPtr<UGameViewportClient>(Viewport), WeakGoing = TWeakPtr<SWidget>(Going)]
				{
					UGameViewportClient* V = WeakViewport.Get();
					if (const TSharedPtr<SWidget> G = WeakGoing.Pin(); V && G.IsValid())
					{
						V->RemoveViewportWidgetContent(G.ToSharedRef());
					}
				}, LyudFadeTime::Out, FVector2f(0.f, 0.f));
			}
		}
	}
	Page.Reset();
	if (ULyudInventoryUI* ScreenUI = ULyudInventoryUI::Get(GetWorld()))
	{
		ScreenUI->SetExternalScreen(nullptr);
	}
	Lock(false);
	if (!bGoing)
	{
		PlayGuideSound(TEXT("diary_close"));
	}
}

void ULyudBirdGuideScreen::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !World->IsGameWorld())
	{
		return;
	}
	HoldGuide(DeltaTime);
	const bool bB = PC->WasInputKeyJustPressed(EKeys::B);
	if (IsOpen())
	{
		const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
		const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(World);
		const bool bOther = (Menu && Menu->IsOpen()) || (GameScreen && GameScreen->IsOpen());
		// (the pad's B shuts it like the key B; its View is the diary's Tab)
		const bool bShut = bB || LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Tab)
			|| PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right) || PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Left);
		if (OpenedFrame != GFrameCounter && (bShut || bOther || !ULyudBirdGuide::IsOwned(World)))
		{
			Close();
			return;
		}
		// up and down (arrows, d-pad, stick) walk the list, its birds ringed on the map; the triggers zoom the map
		const TSharedPtr<SLyudBirdGuidePage> Guide = StaticCastSharedPtr<SLyudBirdGuidePage>(Page);
		const bool bDown = PC->WasInputKeyJustPressed(EKeys::Down) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down) || PC->WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Down);
		const bool bUp = PC->WasInputKeyJustPressed(EKeys::Up) || PC->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up) || PC->WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Up);
		if (bDown || bUp)
		{
			Guide->PadStep(bDown ? 1 : -1);
		}
		const float ZoomIn = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) - PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
		if (FMath::Abs(ZoomIn) > 0.1f)
		{
			Guide->PadZoom(ZoomIn * 4.f * World->GetDeltaSeconds());
		}
		return;
	}
	if (bB && !UGameplayStatics::IsGamePaused(World))
	{
		// (nor while another system holds the walk: a seat's cutscene, a scripted move, a naming box being typed in; nor
		// while the hand is busy or another page shut on this very key)
		const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
		const ULyudInventoryUI* ScreenUI = ULyudInventoryUI::Get(World);
		if (!(Menu && Menu->IsOpen()) && ScreenUI && ScreenUI->CanOpen(false) && !PC->IsMoveInputIgnored())
		{
			Open();
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GGuideOpen(TEXT("lyud.BirdGuide.Open"),
	TEXT("lyud.BirdGuide.Open [close]: opens the bird guide (gives it first if the hero has none; checks), or shuts it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 0 && Args[0] == TEXT("close"))
		{
			if (ULyudBirdGuideScreen* S = ULyudBirdGuideScreen::Get(World))
			{
				S->Close();
			}
			return;
		}
		if (ULyudInventory* Inv = ULyudInventory::Get(World); Inv && !ULyudBirdGuide::IsOwned(World))
		{
			Inv->Add(ULyudBirdGuide::ItemId);
		}
		if (ULyudBirdGuideScreen* S = ULyudBirdGuideScreen::Get(World))
		{
			S->Open();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GGuideLayer(TEXT("lyud.BirdGuide.MapLayer"), TEXT("lyud.BirdGuide.MapLayer 0|1: the diary map's bird layer"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudBirdGuide* G = ULyudBirdGuide::Get(World))
		{
			G->bMapLayer = Args.Num() == 0 ? !G->bMapLayer : FCString::Atoi(*Args[0]) != 0;
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GGuideReport(TEXT("lyud.BirdGuide.Report"), TEXT("lyud.BirdGuide.Report: the birds the guide sees round the hero"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		FVector2D At;
		const TArray<FLyudGuideBird> Birds = ULyudBirdGuide::BirdsNearHero(World, &At);
		TMap<FName, int32> N;
		for (const FLyudGuideBird& B : Birds)
		{
			++N.FindOrAdd(B.Species);
		}
		FString S;
		for (const TPair<FName, int32>& P : N)
		{
			S += FString::Printf(TEXT(" %s=%d"), *P.Key.ToString(), P.Value);
		}
		UE_LOG(LogTemp, Display, TEXT("BirdGuide: hero at (%.0f, %.0f) m, radius %.0f m, %d birds:%s"), At.X, At.Y, ULyudBirdGuide::Radius(), Birds.Num(), *S);
	}));

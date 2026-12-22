#include "GameMenu/SLyudGameMenu.h"
#include "UI/LyudUIStyle.h"
#include "Audio/LyudSoundscape.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LyudGameMenu.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "UI/LyudGraphics.h"
#include "UI/LyudSettings.h"
#include "UI/LyudUIText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Text/STextBlock.h"
#include "World/LyudFrontEnd.h"


// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudMenuText
{
	/** A line made again only when the values it shows (Key) or the language change: the menu's Text_Lambdas are asked
	 *  every frame it is up, and a new FText each time is formatted and laid out again. */
	template <typename KeyType>
	struct TMemo
	{
		template <typename MakeType>
		FText Get(const KeyType& Key, MakeType&& Make)
		{
			const FString* Lang = &LyudText::Language();
			if (!bSet || Lang != Language || !(Key == Shown))
			{
				bSet = true;
				Language = Lang;
				Shown = Key;
				Text = Make();
			}
			return Text;
		}

	private:
		bool bSet = false;
		const FString* Language = nullptr;
		KeyType Shown{};
		FText Text;
	};
}

namespace LyudMenuStyle
{
	// Warm lamp light on dark painted metal, like the corridor.
	static const FLinearColor Text(1.f, 0.78f, 0.47f);
	static const FLinearColor Dim(0.62f, 0.5f, 0.36f);
	static const FLinearColor Shade(0.f, 0.f, 0.f, 0.72f);
	static const FLinearColor Panel(0.035f, 0.03f, 0.025f, 0.96f);

	static const FButtonStyle& Button()
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.09f, 0.075f, 0.06f), 3.f, FLinearColor(0.3f, 0.22f, 0.13f), 1.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.22f, 0.15f, 0.07f), 3.f, Text, 1.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.32f, 0.21f, 0.09f), 3.f, Text, 1.f))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.045f, 0.04f), 3.f))
			.SetNormalPadding(FMargin(18.f, 9.f))
			.SetPressedPadding(FMargin(18.f, 10.f, 18.f, 8.f));
		return Style;
	}

	/** The small arrow buttons of a row of choices. */
	static const FButtonStyle& Arrow()
	{
		static const FButtonStyle Style = FButtonStyle(Button())
			.SetNormalPadding(FMargin(9.f, 3.f))
			.SetPressedPadding(FMargin(9.f, 4.f, 9.f, 2.f));
		return Style;
	}

	static const FSlateBrush* ShadeBrush()
	{
		static const FSlateColorBrush Brush(Shade);
		return &Brush;
	}

	static const FSlateBrush* PanelBrush()
	{
		static const FSlateRoundedBoxBrush Brush(Panel, 6.f, FLinearColor(0.35f, 0.25f, 0.14f), 1.f);
		return &Brush;
	}
}

static FText GameTimeText(double Seconds)
{
	const int32 Minutes = FMath::FloorToInt32(Seconds / 60.0);
	return LyudText::Get(TEXT("ui.menu.game_time"), { FStringFormatArg(Minutes / 60), FStringFormatArg(FString::Printf(TEXT("%02d"), Minutes % 60)) });
}

static FText SlotSubtitle(const FLyudSlotInfo& Info)
{
	return LyudText::Get(TEXT("ui.menu.slot_subtitle"), { FStringFormatArg(Info.SavedAt.ToString(TEXT("%d.%m.%Y %H:%M"))), FStringFormatArg(GameTimeText(Info.GameTimeSeconds).ToString()) });
}

void SLyudGameMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	BuildContent();
}

void SLyudGameMenu::BuildContent()
{
	using namespace LyudMenuStyle;
	BuiltLanguage = LyudText::Language();
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(LyudMenuStyle::ShadeBrush())
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.Padding(16.f)
		[
			SNew(SBox)
			.WidthOverride(560.f)
			.MaxDesiredHeight(640.f)
			[
				SNew(SBorder)
				.BorderImage(LyudMenuStyle::PanelBrush())
				.Padding(FMargin(32.f, 26.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
					[
						SNew(STextBlock)
						.Text(LyudText::Get(TEXT("ui.menu.title")))
						.Font(LyudUI::Font(30, "Bold"))
						.ColorAndOpacity(LyudMenuStyle::Text)
						.Justification(ETextJustify::Center)
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SAssignNew(Switcher, SWidgetSwitcher)
						+ SWidgetSwitcher::Slot()[MakeMain()]
						+ SWidgetSwitcher::Slot()[MakePause()]
						+ SWidgetSwitcher::Slot()[MakeSave()]
						+ SWidgetSwitcher::Slot()[MakeLoad()]
						+ SWidgetSwitcher::Slot()[MakeSettings()]
						+ SWidgetSwitcher::Slot()[MakeGraphics()]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text_Lambda([this] { return Status; })
						.Font(LyudUI::Font(14))
						.ColorAndOpacity(LyudMenuStyle::Dim)
						.Justification(ETextJustify::Center)
						.AutoWrapText(true)
					]
				]
			]
		]
	];
}

ULyudSaveSubsystem* SLyudGameMenu::Saves() const
{
	return Owner.IsValid() ? ULyudSaveSubsystem::Get(Owner->GetWorld()) : nullptr;
}

void SLyudGameMenu::SetStatus(const FString& Text)
{
	Status = FText::FromString(Text);
}

FString SLyudGameMenu::DefaultTitle() const
{
	return LyudText::Get(TEXT("ui.menu.default_title"), { FStringFormatArg(FDateTime::Now().ToString(TEXT("%d.%m %H:%M"))) }).ToString();
}

TSharedRef<SWidget> SLyudGameMenu::MakeButton(const FText& Label, TFunction<void()> OnClick, TAttribute<EVisibility> Visible)
{
	using namespace LyudMenuStyle;
	return SNew(SBox)
		.Padding(0.f, 5.f)
		.Visibility(Visible)
		[
			SNew(SButton)
			.ButtonStyle(&LyudMenuStyle::Button())
			.HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick, Menu = Owner] { ULyudSoundscapeSubsystem::PlayUI(Menu.Get(), ELyudUISound::Click); OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Label).Font(LyudUI::Font(20)).ColorAndOpacity(LyudMenuStyle::Text)
			]
		];
}

TSharedRef<SWidget> SLyudGameMenu::MakeMain()
{
	TWeakObjectPtr<ULyudGameMenuSubsystem> O = Owner;
	const bool bCanQuit = !PLATFORM_IOS;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(LyudText::Get(TEXT("ui.menu.continue")), [this]
			{
				const TArray<FLyudSlotInfo> Slots = Saves() ? Saves()->GetSlots() : TArray<FLyudSlotInfo>();
				// the newest slot's file may be gone or unreadable (the list comes from the index): say so, as the slot list does
				if (Slots.Num() > 0 && !Saves()->LoadSlot(Slots[0].Slot))
				{
					SetStatus(LyudText::Get(TEXT("ui.menu.load_failed"), { FStringFormatArg(Slots[0].Title) }).ToString());
				}
			},
			TAttribute<EVisibility>::CreateLambda([this] { return bHasSaves ? EVisibility::Visible : EVisibility::Collapsed; }))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(LyudText::Get(TEXT("ui.menu.new_game")), [this, O]
			{
				// at start-up over the built town New game only closes the menu; on the front end it opens the town
				if (bStartup && !(O.IsValid() && LyudWorld::IsFrontEnd(O->GetWorld())))
				{
					if (O.IsValid()) { O->Close(); }
				}
				else if (Saves())
				{
					Saves()->NewGame();
				}
			})
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.load")), [this] { Show(EScreen::Load); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.settings")), [this] { Show(EScreen::Settings); })]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(LyudText::Get(TEXT("ui.menu.quit")), [O]
			{
				if (O.IsValid())
				{
					UKismetSystemLibrary::QuitGame(O->GetWorld(), O->GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
				}
			}, bCanQuit ? EVisibility::Visible : EVisibility::Collapsed)
		];
}

TSharedRef<SWidget> SLyudGameMenu::MakePause()
{
	TWeakObjectPtr<ULyudGameMenuSubsystem> O = Owner;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.resume")), [O] { if (O.IsValid()) { O->Close(); } })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.save")), [this] { Show(EScreen::Save); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.load")), [this] { Show(EScreen::Load); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.settings")), [this] { Show(EScreen::Settings); })]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.main_menu")), [this] { Show(EScreen::Main); })];
}

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudSettingsPage
{
	/** A share 0..1 as "50%", nothing as "Off". */
	FText ShareText(float Share)
	{
		const int32 Percent = FMath::RoundToInt(Share * 100.f);
		return Percent > 0 ? LyudText::Get(TEXT("ui.gfx.percent"), { FStringFormatArg(Percent) }) : LyudText::Get(TEXT("ui.gfx.off"));
	}
}

TSharedRef<SWidget> SLyudGameMenu::MakeSettings()
{
	using namespace LyudMenuStyle;
	using namespace LyudSettingsPage;
	// the language: each named in itself, the current one lit
	TSharedRef<SHorizontalBox> Langs = SNew(SHorizontalBox);
	for (const TCHAR* Lang : { TEXT("ru"), TEXT("en"), TEXT("ja") })
	{
		const FString L = Lang;
		const bool bOn = LyudText::Language() == L;
		Langs->AddSlot().FillWidth(1.f).Padding(4.f, 0.f)
		[
			SNew(SButton)
			.ButtonStyle(&LyudMenuStyle::Button())
			.HAlign(HAlign_Center)
			.OnClicked_Lambda([this, L]
			{
				LyudSettings::SetLanguage(L);
				// every screen's words again, staying here
				BuildContent();
				Activate(EScreen::Settings);
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(LyudText::Get(TEXT("ui.settings.lang.") + L)).Font(LyudUI::Font(18, bOn ? "Bold" : "Regular")).ColorAndOpacity(bOn ? LyudMenuStyle::Text : LyudMenuStyle::Dim)
			]
		];
	}
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LyudText::Get(TEXT("ui.settings.language"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[Langs];

	// the volumes: a slider each, applied and stored as it moves
	TWeakObjectPtr<ULyudGameMenuSubsystem> O = Owner;
	const TCHAR* VolumeNames[] = { TEXT("ui.settings.volume.master"), TEXT("ui.settings.volume.ambience"), TEXT("ui.settings.volume.music"), TEXT("ui.settings.volume.effects") };
	for (int32 I = 0; I < static_cast<int32>(LyudSettings::EVolume::Count); ++I)
	{
		const LyudSettings::EVolume Which = static_cast<LyudSettings::EVolume>(I);
		Box->AddSlot().AutoHeight().Padding(0.f, 3.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LyudText::Get(VolumeNames[I])).Font(LyudUI::Font(16)).ColorAndOpacity(LyudMenuStyle::Text)
			]
			+ SHorizontalBox::Slot().FillWidth(0.46f).VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.Value_Lambda([Which] { return LyudSettings::Volume(Which); })
				.SliderBarColor(LyudMenuStyle::Dim)
				.SliderHandleColor(LyudMenuStyle::Text)
				.OnValueChanged_Lambda([O, Which](float V) { LyudSettings::SetVolume(O.IsValid() ? O->GetWorld() : nullptr, Which, V); })
				.OnMouseCaptureEnd_Lambda([] { LyudSettings::FlushStored(); })
			]
			+ SHorizontalBox::Slot().FillWidth(0.12f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(LyudUI::Font(15)).ColorAndOpacity(LyudMenuStyle::Dim).Justification(ETextJustify::Right)
				.Text_Lambda([Which, Memo = MakeShared<LyudMenuText::TMemo<float>>()]
				{
					const float V = LyudSettings::Volume(Which);
					return Memo->Get(V, [V] { return FText::AsPercent(V); });
				})
			]
		];
	}

	// the HUD on or off
	Box->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
	[
		SNew(SButton)
		.ButtonStyle(&LyudMenuStyle::Button())
		.HAlign(HAlign_Center)
		.OnClicked_Lambda([] { LyudSettings::SetHudShown(!LyudSettings::HudShown()); return FReply::Handled(); })
		[
			SNew(STextBlock).Font(LyudUI::Font(18)).ColorAndOpacity(LyudMenuStyle::Text)
			.Text_Lambda([Words = MakeShared<LyudUIText::FKeyedText>()] { return Words->Get(LyudSettings::HudShown() ? TEXT("ui.settings.hud_on") : TEXT("ui.settings.hud_off")); })
		]
	];
	// the sun's glare, blinks and afterimages on or off (flashes)
	Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(SButton)
		.ButtonStyle(&LyudMenuStyle::Button())
		.HAlign(HAlign_Center)
		.OnClicked_Lambda([] { LyudSettings::SetSunGlareOn(!LyudSettings::SunGlareOn()); return FReply::Handled(); })
		[
			SNew(STextBlock).Font(LyudUI::Font(18)).ColorAndOpacity(LyudMenuStyle::Text)
			.Text_Lambda([Words = MakeShared<LyudUIText::FKeyedText>()] { return Words->Get(LyudSettings::SunGlareOn() ? TEXT("ui.settings.sun_glare_on") : TEXT("ui.settings.sun_glare_off")); })
		]
	];
#if PLATFORM_MAC
	// flying as a bird: AirPods' head tilt banks the bird (the tracker is a small Mac app, FHeadTracker)
	Box->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(SButton)
		.ButtonStyle(&LyudMenuStyle::Button())
		.HAlign(HAlign_Center)
		.OnClicked_Lambda([] { LyudSettings::SetHeadSteerOn(!LyudSettings::HeadSteerOn()); return FReply::Handled(); })
		[
			SNew(STextBlock).Font(LyudUI::Font(18)).ColorAndOpacity(LyudMenuStyle::Text)
			.Text_Lambda([Words = MakeShared<LyudUIText::FKeyedText>()] { return Words->Get(LyudSettings::HeadSteerOn() ? TEXT("ui.settings.head_steer_on") : TEXT("ui.settings.head_steer_off")); })
		]
	];
#endif

	// comfort: the view's sway aboard the motor ship and its shake in the spacecraft cabin (motion sickness)
	Box->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 4.f)
	[
		SNew(STextBlock).Text(LyudText::Get(TEXT("ui.settings.comfort"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
	];
	Box->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.settings.ship_sway")),
			[] { return FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::ShipSway) * 1000.f); },
			[] { return ShareText(LyudSettings::Tune(LyudSettings::ETune::ShipSway)); },
			[](int32 Dir) { LyudSettings::StepTune(LyudSettings::ETune::ShipSway, Dir); })
	];
	Box->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.settings.cabin_shake")),
			[] { return FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::CabinShake) * 1000.f); },
			[] { return ShareText(LyudSettings::Tune(LyudSettings::ETune::CabinShake)); },
			[](int32 Dir) { LyudSettings::StepTune(LyudSettings::ETune::CabinShake, Dir); })
	];

	// play: the diary's pace, the bird's controls on screen, help at the dinghy's helm
	Box->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)
	[
		SNew(STextBlock).Text(LyudText::Get(TEXT("ui.settings.play"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
	];
	Box->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.settings.diary_speed")),
			[] { return FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::DiarySpeed) * 1000.f); },
			[] { return LyudText::Get(TEXT("ui.settings.speed_value"), { FStringFormatArg(FText::AsNumber(LyudSettings::Tune(LyudSettings::ETune::DiarySpeed)).ToString()) }); },
			[](int32 Dir) { LyudSettings::StepTune(LyudSettings::ETune::DiarySpeed, Dir); })
	];
	Box->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.settings.bird_hints")),
			[] { return FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::BirdHints) * 1000.f); },
			[] { return LyudText::Get(TEXT("ui.settings.seconds_value"), { FStringFormatArg(FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::BirdHints))) }); },
			[](int32 Dir) { LyudSettings::StepTune(LyudSettings::ETune::BirdHints, Dir); })
	];
	Box->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.settings.sail_help")),
			[] { return FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::SailHelp) * 1000.f); },
			[] { return LyudText::Get(FString::Printf(TEXT("ui.settings.sail_help.%d"), FMath::Clamp(FMath::RoundToInt(LyudSettings::Tune(LyudSettings::ETune::SailHelp)), 0, 2))); },
			[](int32 Dir) { LyudSettings::StepTune(LyudSettings::ETune::SailHelp, Dir); })
	];

	// the page scrolls under its two buttons (the panel is at most 640 high)
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[Box]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeButton(LyudText::Get(TEXT("ui.settings.graphics")), [this] { Show(EScreen::Graphics); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeButton(LyudText::Get(TEXT("ui.menu.back")), [this] { Back(); })];
}

TSharedRef<SWidget> SLyudGameMenu::MakeCycler(const FText& Label, TFunction<int32()> State, TFunction<FText()> Value, TFunction<void(int32)> Step, TAttribute<EVisibility> Visible)
{
	using namespace LyudMenuStyle;
	Step = [Inner = MoveTemp(Step), Menu = Owner](int32 Dir) { ULyudSoundscapeSubsystem::PlayUI(Menu.Get(), ELyudUISound::Click); Inner(Dir); };
	auto ArrowButton = [Step](const TCHAR* Key, int32 Dir) -> TSharedRef<SWidget>
	{
		return SNew(SButton)
			.ButtonStyle(&Arrow())
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([Step, Dir] { Step(Dir); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(LyudText::Get(Key)).Font(LyudUI::Font(15, "Bold")).ColorAndOpacity(LyudMenuStyle::Text)
			];
	};
	return SNew(SBox)
		.Padding(0.f, 2.f)
		.Visibility(Visible)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(Label).Font(LyudUI::Font(15)).ColorAndOpacity(LyudMenuStyle::Text).AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ArrowButton(TEXT("ui.gfx.prev"), -1)]
			+ SHorizontalBox::Slot().FillWidth(0.5f).VAlign(VAlign_Center).Padding(6.f, 0.f)
			[
				SNew(STextBlock).Font(LyudUI::Font(15)).ColorAndOpacity(LyudMenuStyle::Text).Justification(ETextJustify::Center)
				.Text_Lambda([State, Value, Memo = MakeShared<LyudMenuText::TMemo<int32>>()] { return Memo->Get(State(), Value); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ArrowButton(TEXT("ui.gfx.next"), 1)]
		];
}

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudGfxPage
{
	FText LevelName(int32 Level)
	{
		return LyudText::Get(FString::Printf(TEXT("ui.gfx.level.%d"), FMath::Clamp(Level, 0, LyudGraphics::NumLevels - 1)));
	}

	FText OnOff(bool bOn)
	{
		return LyudText::Get(bOn ? TEXT("ui.gfx.on") : TEXT("ui.gfx.off"));
	}

	/** The index of Value in Options, else of the nearest one. */
	int32 OptionIndex(const TArray<int32>& Options, int32 Value)
	{
		int32 Best = 0;
		for (int32 I = 0; I < Options.Num(); ++I)
		{
			if (FMath::Abs(Options[I] - Value) < FMath::Abs(Options[Best] - Value))
			{
				Best = I;
			}
		}
		return Best;
	}
}

TSharedRef<SWidget> SLyudGameMenu::MakeGraphics()
{
	using namespace LyudMenuStyle;
	using namespace LyudGfxPage;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);

	// the preset: Auto (this machine's pick), Low .. Cinematic; "custom" once a group differs
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.preset")),
			[] { return LyudGraphics::Preset() * 2 + (LyudGraphics::IsAuto() ? 1 : 0); },
			[]
			{
				const int32 P = LyudGraphics::Preset();
				if (LyudGraphics::IsAuto())
				{
					// a phone's device profile may give its groups different levels: "Auto (Custom)"
					const FText Level = P >= 0 ? LevelName(P) : LyudText::Get(TEXT("ui.gfx.preset.custom"));
					return LyudText::Get(TEXT("ui.gfx.preset.auto"), { FStringFormatArg(Level.ToString()) });
				}
				return P >= 0 ? LevelName(P) : LyudText::Get(TEXT("ui.gfx.preset.custom"));
			},
			[](int32 Dir)
			{
				const int32 P = LyudGraphics::Preset();
				if (!LyudGraphics::IsAuto() && P < 0)
				{
					// from a custom mix: the lowest or the highest of its levels for all
					int32 Lo = LyudGraphics::NumLevels - 1, Hi = 0;
					for (int32 I = 0; I < LyudGraphics::NumGroups; ++I)
					{
						const int32 L = LyudGraphics::GroupLevel(static_cast<LyudGraphics::EGroup>(I));
						Lo = FMath::Min(Lo, L);
						Hi = FMath::Max(Hi, L);
					}
					LyudGraphics::SetPreset(Dir > 0 ? Hi : Lo);
					return;
				}
				// 0 Auto, 1..5 Low..Cinematic
				const int32 Index = LyudGraphics::IsAuto() ? 0 : P + 1;
				const int32 Next = FMath::Clamp(Index + Dir, 0, LyudGraphics::NumLevels);
				if (Next == Index)
				{
					return;
				}
				if (Next == 0)
				{
					LyudGraphics::SetAuto();
				}
				else
				{
					LyudGraphics::SetPreset(Next - 1);
				}
			})
	];

	// the render resolution: Auto (by the level and the window) or a fixed share of the window
	static const TArray<int32> Resolutions = { 0, 50, 58, 67, 75, 85, 100 };
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.resolution")),
			// a fixed share, or Auto with the share it comes to now (negative)
			[] { const int32 R = LyudGraphics::Resolution(); return R > 0 ? R : -1 - FMath::RoundToInt(LyudGraphics::ScreenPercentage()); },
			[]
			{
				const int32 R = LyudGraphics::Resolution();
				const int32 Now = FMath::RoundToInt(LyudGraphics::ScreenPercentage());
				return R > 0 ? LyudText::Get(TEXT("ui.gfx.percent"), { FStringFormatArg(R) }) : LyudText::Get(TEXT("ui.gfx.resolution.auto"), { FStringFormatArg(Now) });
			},
			[](int32 Dir)
			{
				const int32 I = OptionIndex(Resolutions, LyudGraphics::Resolution());
				LyudGraphics::SetResolution(Resolutions[FMath::Clamp(I + Dir, 0, Resolutions.Num() - 1)]);
			})
	];

	// the frame-rate limit
	static const TArray<int32> Limits = { 30, 60, 90, 120, 0 };
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.fps")),
			[] { return LyudGraphics::FrameLimit(); },
			[]
			{
				const int32 F = LyudGraphics::FrameLimit();
				return F > 0 ? LyudText::Get(TEXT("ui.gfx.fps.value"), { FStringFormatArg(F) }) : LyudText::Get(TEXT("ui.gfx.fps.none"));
			},
			[](int32 Dir)
			{
				const int32 F = LyudGraphics::FrameLimit();
				const int32 I = F > 0 ? OptionIndex(Limits, F) : Limits.Num() - 1;
				LyudGraphics::SetFrameLimit(Limits[FMath::Clamp(I + Dir, 0, Limits.Num() - 1)]);
			})
	];
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.vsync")), [] { return LyudGraphics::VSync() ? 1 : 0; }, [] { return OnOff(LyudGraphics::VSync()); }, [](int32) { LyudGraphics::SetVSync(!LyudGraphics::VSync()); })
	];
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.window")),
			[] { return static_cast<int32>(LyudGraphics::WindowMode()); },
			[]
			{
				switch (LyudGraphics::WindowMode())
				{
				case LyudGraphics::EWindow::Windowed: return LyudText::Get(TEXT("ui.gfx.window.windowed"));
				case LyudGraphics::EWindow::Exclusive: return LyudText::Get(TEXT("ui.gfx.window.exclusive"));
				// "Fullscreen" where it is the only full screen (the Mac), "Borderless" next to exclusive and a resolution
				default: return LyudText::Get(LyudGraphics::CanSetWindowSize() ? TEXT("ui.gfx.window.borderless") : TEXT("ui.gfx.window.full"));
				}
			},
			[](int32 Dir)
			{
				// round the modes (two on the Mac and Linux, three on Windows)
				const TArray<LyudGraphics::EWindow> Modes = LyudGraphics::WindowModes();
				const int32 I = FMath::Max(0, Modes.IndexOfByKey(LyudGraphics::WindowMode()));
				LyudGraphics::SetWindowMode(Modes[(I + (Dir < 0 ? Modes.Num() - 1 : 1)) % Modes.Num()]);
			},
			LyudGraphics::CanSetWindowMode() ? EVisibility::Visible : EVisibility::Collapsed)
	];
	// the screen resolution (desktops but the Mac): a window's size, exclusive fullscreen's display mode, or what a
	// borderless window's TSR upscales to; the screen's own (a window: three quarters of it) first
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.window_size")),
			// the size chosen, or (none chosen) the mode and the default it comes to
			[]
			{
				const FIntPoint Size = LyudGraphics::WindowSize();
				if (Size.Y > 0)
				{
					return static_cast<int32>(GetTypeHash(Size));
				}
				const bool bWindowed = LyudGraphics::WindowMode() == LyudGraphics::EWindow::Windowed;
				const FIntPoint Default = bWindowed ? LyudGraphics::DefaultWindowedSize() : LyudGraphics::DesktopSize();
				return static_cast<int32>(HashCombine(GetTypeHash(Default), bWindowed ? 1u : 2u));
			},
			[]
			{
				const FIntPoint Size = LyudGraphics::WindowSize();
				if (Size.Y > 0)
				{
					return LyudText::Get(TEXT("ui.gfx.window_size.value"), { FStringFormatArg(Size.X), FStringFormatArg(Size.Y) });
				}
				if (LyudGraphics::WindowMode() == LyudGraphics::EWindow::Windowed)
				{
					const FIntPoint Default = LyudGraphics::DefaultWindowedSize();
					return LyudText::Get(TEXT("ui.gfx.window_size.default"), { FStringFormatArg(Default.X), FStringFormatArg(Default.Y) });
				}
				const FIntPoint Desktop = LyudGraphics::DesktopSize();
				return LyudText::Get(TEXT("ui.gfx.window_size.desktop"), { FStringFormatArg(Desktop.X), FStringFormatArg(Desktop.Y) });
			},
			[](int32 Dir)
			{
				const TArray<FIntPoint> Sizes = LyudGraphics::WindowSizes(LyudGraphics::WindowMode());
				const int32 I = FMath::Max(0, Sizes.IndexOfByKey(LyudGraphics::WindowSize()));
				const int32 Next = FMath::Clamp(I + Dir, 0, Sizes.Num() - 1);
				if (Next != I)
				{
					LyudGraphics::SetWindowSize(Sizes[Next]);
				}
			},
			LyudGraphics::CanSetWindowSize() ? EVisibility::Visible : EVisibility::Collapsed)
	];
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.power")), [] { return LyudGraphics::PowerSaving() ? 1 : 0; }, [] { return OnOff(LyudGraphics::PowerSaving()); }, [](int32) { LyudGraphics::SetPowerSaving(!LyudGraphics::PowerSaving()); })
	];
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.motion_blur")), [] { return LyudGraphics::MotionBlur() ? 1 : 0; }, [] { return OnOff(LyudGraphics::MotionBlur()); }, [](int32) { LyudGraphics::SetMotionBlur(!LyudGraphics::MotionBlur()); })
	];
	// brightness: display gamma steps around the default, shown as -4 .. +4
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.brightness")),
			[] { return LyudGraphics::Brightness(); },
			[]
			{
				const int32 B = LyudGraphics::Brightness();
				return B == 0 ? LyudText::Get(TEXT("ui.gfx.brightness.default")) : LyudText::Get(TEXT("ui.gfx.brightness.value"), { FStringFormatArg(FString::Printf(TEXT("%+d"), B)) });
			},
			[](int32 Dir) { LyudGraphics::SetBrightness(FMath::Clamp(LyudGraphics::Brightness() + Dir, LyudGraphics::MinBrightness, LyudGraphics::MaxBrightness)); })
	];
	// the hero's field of view, horizontal degrees (nothing stored: the hero's own 90)
	static const TArray<int32> Fovs = { 75, 80, 85, 90, 95, 100, 105, 110 };
	Rows->AddSlot().AutoHeight()
	[
		MakeCycler(LyudText::Get(TEXT("ui.gfx.fov")),
			[] { return FMath::RoundToInt(LyudGraphics::HeroFov(90.f)); },
			[] { return LyudText::Get(TEXT("ui.gfx.fov.value"), { FStringFormatArg(FMath::RoundToInt(LyudGraphics::HeroFov(90.f))) }); },
			[](int32 Dir)
			{
				const int32 F = LyudGraphics::FieldOfView();
				const int32 I = OptionIndex(Fovs, F > 0 ? F : 90);
				LyudGraphics::SetFieldOfView(Fovs[FMath::Clamp(I + Dir, 0, Fovs.Num() - 1)]);
			})
	];

	// each group on its own
	Rows->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)
	[
		SNew(STextBlock).Text(LyudText::Get(TEXT("ui.gfx.details"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
	];
	for (int32 I = 0; I < LyudGraphics::NumGroups; ++I)
	{
		const LyudGraphics::EGroup G = static_cast<LyudGraphics::EGroup>(I);
		Rows->AddSlot().AutoHeight()
		[
			MakeCycler(LyudText::Get(FString(TEXT("ui.gfx.group.")) + LyudGraphics::GroupName(G)),
				[G] { return LyudGraphics::GroupLevel(G); },
				[G] { return LevelName(LyudGraphics::GroupLevel(G)); },
				[G](int32 Dir) { LyudGraphics::SetGroupLevel(G, FMath::Clamp(LyudGraphics::GroupLevel(G) + Dir, 0, LyudGraphics::NumLevels - 1)); })
		];
	}

	// a level change that waits for the next start (the forests' seeds per species, Plants)
	Rows->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
	[
		SNew(STextBlock).Font(LyudUI::Font(13)).ColorAndOpacity(LyudMenuStyle::Text).AutoWrapText(true)
		.Text(LyudText::Get(TEXT("ui.gfx.restart_note")))
		.Visibility_Lambda([] { return LyudGraphics::NeedsRestart() ? EVisibility::Visible : EVisibility::Collapsed; })
	];

	// what it comes to: the machine, the pixels drawn for the window
	Rows->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(STextBlock).Font(LyudUI::Font(13)).ColorAndOpacity(LyudMenuStyle::Dim).AutoWrapText(true)
		.Text_Lambda([Memo = MakeShared<LyudMenuText::TMemo<TPair<FIntRect, FIntPoint>>>()]
		{
			// asked every frame: formatted only when the window or the share changes
			const FIntPoint Out = LyudGraphics::OutputSize();
			const FIntPoint WindowPx = LyudGraphics::WindowPixels();
			const float Share = LyudGraphics::ScreenPercentage() / 100.f;
			const TPair<FIntRect, FIntPoint> Key(FIntRect(FMath::RoundToInt(Out.X * Share), FMath::RoundToInt(Out.Y * Share), Out.X, Out.Y), WindowPx);
			return Memo->Get(Key, [&Key]
			{
				const FIntRect& Drawn = Key.Key;
				const FIntPoint& Win = Key.Value;
				if (Drawn.Max != Win)
				{
					// a borderless window at a lower screen resolution: TSR's output, then a spatial upscale to the window
					return LyudText::Get(TEXT("ui.gfx.render_now_scaled"), { FStringFormatArg(Drawn.Min.X), FStringFormatArg(Drawn.Min.Y),
						FStringFormatArg(Drawn.Max.X), FStringFormatArg(Drawn.Max.Y), FStringFormatArg(Win.X), FStringFormatArg(Win.Y) });
				}
				return LyudText::Get(TEXT("ui.gfx.render_now"), { FStringFormatArg(Drawn.Min.X), FStringFormatArg(Drawn.Min.Y), FStringFormatArg(Drawn.Max.X), FStringFormatArg(Drawn.Max.Y) });
			});
		})
	];
	Rows->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Font(LyudUI::Font(13)).ColorAndOpacity(LyudMenuStyle::Dim).AutoWrapText(true)
		.Text(LyudText::Get(TEXT("ui.gfx.machine"), { FStringFormatArg(LyudGraphics::MachineGpu()), FStringFormatArg(LyudGraphics::MachineMemoryGB()) }))
	];

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
		[
			SNew(STextBlock).Text(LyudText::Get(TEXT("ui.settings.graphics"))).Font(LyudUI::Font(18, "Bold")).ColorAndOpacity(LyudMenuStyle::Text).Justification(ETextJustify::Center)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[Rows]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[MakeButton(LyudText::Get(TEXT("ui.menu.back")), [this] { Back(); })];
}

TSharedRef<SWidget> SLyudGameMenu::MakeSave()
{
	using namespace LyudMenuStyle;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock).Text(LyudText::Get(TEXT("ui.menu.save_name"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(TitleBox, SEditableTextBox)
			.Font(LyudUI::Font(18))
			.SelectAllTextWhenFocused(true)
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Commit)
			{
				if (Commit == ETextCommit::OnEnter && Saves())
				{
					const FString Title = TitleBox->GetText().ToString().TrimStartAndEnd();
					const FString Slot = Saves()->SaveToSlot(Title.IsEmpty() ? DefaultTitle() : Title);
					SetStatus(Slot.IsEmpty() ? LyudText::Get(TEXT("ui.menu.save_failed")).ToString() : LyudText::Get(TEXT("ui.menu.saved"), { FStringFormatArg(Title.IsEmpty() ? DefaultTitle() : Title) }).ToString());
					Back();
				}
			})
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeButton(LyudText::Get(TEXT("ui.menu.save_new")), [this]
			{
				if (!Saves())
				{
					return;
				}
				FString Title = TitleBox->GetText().ToString().TrimStartAndEnd();
				if (Title.IsEmpty())
				{
					Title = DefaultTitle();
				}
				const FString Slot = Saves()->SaveToSlot(Title);
				SetStatus(Slot.IsEmpty() ? LyudText::Get(TEXT("ui.menu.save_failed")).ToString() : LyudText::Get(TEXT("ui.menu.saved"), { FStringFormatArg(Title) }).ToString());
				Back();
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 4.f)
		[
			SNew(STextBlock).Text(LyudText::Get(TEXT("ui.menu.overwrite"))).Font(LyudUI::Font(14)).ColorAndOpacity(LyudMenuStyle::Dim)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(SaveList, SVerticalBox)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.back")), [this] { Back(); })];
}

TSharedRef<SWidget> SLyudGameMenu::MakeLoad()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(LoadList, SVerticalBox)]
		]
		+ SVerticalBox::Slot().AutoHeight()[MakeButton(LyudText::Get(TEXT("ui.menu.back")), [this] { Back(); })];
}

void SLyudGameMenu::RebuildSlots()
{
	using namespace LyudMenuStyle;
	const TArray<FLyudSlotInfo> Slots = Saves() ? Saves()->GetSlots() : TArray<FLyudSlotInfo>();

	for (const bool bSaving : { true, false })
	{
		TSharedPtr<SVerticalBox> List = bSaving ? SaveList : LoadList;
		List->ClearChildren();
		if (Slots.Num() == 0)
		{
			List->AddSlot().AutoHeight().Padding(0.f, 8.f)
			[
				SNew(STextBlock).Text(LyudText::Get(TEXT("ui.menu.no_saves"))).Font(LyudUI::Font(16)).ColorAndOpacity(LyudMenuStyle::Dim).Justification(ETextJustify::Center)
			];
		}
		for (const FLyudSlotInfo& Info : Slots)
		{
			const FString Slot = Info.Slot;
			const FString Title = Info.Title;
			List->AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SButton)
					.ButtonStyle(&LyudMenuStyle::Button())
					.OnClicked_Lambda([this, Slot, Title, bSaving]
					{
						if (Saves())
						{
							if (bSaving)
							{
								const bool bOk = !Saves()->SaveToSlot(Title, Slot).IsEmpty();
								SetStatus(bOk ? LyudText::Get(TEXT("ui.menu.overwritten"), { FStringFormatArg(Title) }).ToString() : LyudText::Get(TEXT("ui.menu.save_failed")).ToString());
								Back();
							}
							else if (!Saves()->LoadSlot(Slot))
							{
								SetStatus(LyudText::Get(TEXT("ui.menu.load_failed"), { FStringFormatArg(Title) }).ToString());
							}
						}
						return FReply::Handled();
					})
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(Title)).Font(LyudUI::Font(18)).ColorAndOpacity(LyudMenuStyle::Text)]
						+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(SlotSubtitle(Info)).Font(LyudUI::Font(13)).ColorAndOpacity(LyudMenuStyle::Dim)]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
				[
					SNew(SButton)
					.ButtonStyle(&LyudMenuStyle::Button())
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([this, Slot]
					{
						if (ArmedDelete != Slot)
						{
							ArmedDelete = Slot;
							return FReply::Handled();
						}
						ArmedDelete.Reset();
						if (Saves())
						{
							Saves()->DeleteSlot(Slot);
						}
						RebuildSlots();
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text_Lambda([this, Slot, Words = MakeShared<LyudUIText::FKeyedText>()] { return Words->Get(ArmedDelete == Slot ? TEXT("ui.menu.delete_sure") : TEXT("ui.menu.delete")); })
						.Font(LyudUI::Font(14))
						.ColorAndOpacity(LyudMenuStyle::Dim)
					]
				]
			];
		}
	}
}

void SLyudGameMenu::Show(EScreen NewScreen)
{
	History.Add(NewScreen);
	Activate(NewScreen);
}

void SLyudGameMenu::Activate(EScreen NewScreen)
{
	Screen = NewScreen;
	ArmedDelete.Reset();
	if (NewScreen == EScreen::Main)
	{
		// Continue is offered by the saves there are now: the first save made from this pause menu, or the last one deleted
		// on the Load page, was not seen (the count was taken once, when the menu opened)
		bHasSaves = Saves() && Saves()->GetSlots().Num() > 0;
	}
	if (NewScreen == EScreen::Save || NewScreen == EScreen::Load)
	{
		RebuildSlots();
		Status = FText::GetEmpty();
	}
	if (NewScreen == EScreen::Save)
	{
		TitleBox->SetText(FText::FromString(DefaultTitle()));
	}
	Switcher->SetActiveWidgetIndex(static_cast<int32>(NewScreen));
	if (TSharedPtr<SWidget> Target = GetFocusTarget())
	{
		FSlateApplication::Get().SetAllUserFocus(Target, EFocusCause::SetDirectly);
	}
}

void SLyudGameMenu::ShowRoot(EScreen Root, bool bInStartup)
{
	bStartup = bInStartup;
	if (BuiltLanguage != LyudText::Language())
	{
		BuildContent();
	}
	// (bHasSaves: Activate counts the saves whenever the main page comes up)
	Status = FText::GetEmpty();
	History.Reset();
	Show(Root);
}

bool SLyudGameMenu::Back()
{
	if (History.Num() <= 1)
	{
		return false;
	}
	History.Pop();
	ULyudSoundscapeSubsystem::PlayUI(Owner.Get(), ELyudUISound::Back);
	Activate(History.Last());
	return true;
}

TSharedPtr<SWidget> SLyudGameMenu::GetFocusTarget() const
{
	switch (Screen)
	{
	case EScreen::Save: return TitleBox;
	default: return SharedThis(const_cast<SLyudGameMenu*>(this));
	}
}


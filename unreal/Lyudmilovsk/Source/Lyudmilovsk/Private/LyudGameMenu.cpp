#include "LyudGameMenu.h"

#include "AtonComputer.h"
#include "AtonLab.h"
#include "Audio/LyudSoundscape.h"
#include "City/LyudCityThings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameMenu/SLyudGameMenu.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "NpcDialogue.h"
#include "UI/LyudGraphics.h"
#include "UI/LyudSettings.h"
#include "UI/LyudUIStyle.h"
#include "UI/LyudUIText.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"
#include "World/LyudFrontEnd.h"
#include "UI/LyudLeaveKey.h"

static TAutoConsoleVariable<int32> CVarMainMenuOnStart(
	TEXT("lyud.MainMenuOnStart"), -1,
	TEXT("Show the main menu when the game starts: 1 always, 0 never, -1 only outside the editor."));

static TAutoConsoleVariable<int32> CVarMenuButton(
	TEXT("lyud.MenuButton"), -1,
	TEXT("On-screen \"Меню\" button: 1 always, 0 never, -1 only on phones and tablets.")); // lyud:not-text

/** Sees keys before the game and the widgets do, so the menu opens from the game, the ATON OS or a cutscene alike. */
class FLyudMenuInput : public IInputProcessor
{
public:
	explicit FLyudMenuInput(ULyudGameMenuSubsystem* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& InKeyEvent) override
	{
		ULyudGameMenuSubsystem* Menu = Owner.Get();
		return Menu && !InKeyEvent.IsRepeat() && Menu->HandleKey(InKeyEvent.GetKey());
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("LyudGameMenu"); }

private:
	TWeakObjectPtr<ULyudGameMenuSubsystem> Owner;
};

void ULyudGameMenuSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	// the player's settings: the language and the HUD once per run, the volumes into every new world's soundscape
	LyudSettings::ApplySaved(&World);
	LyudSettings::ApplyVolumes(&World);
	ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&World);
	if (Saves)
	{
		Saves->NotifyWorldBeginPlay(World);
	}
	UGameViewportClient* Viewport = World.GetGameViewport();
	if (!Viewport || !FSlateApplication::IsInitialized())
	{
		return;
	}

	Menu = SNew(SLyudGameMenu).Owner(this);
	Input = MakeShared<FLyudMenuInput>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Input);

	// the start-up front end (an empty map, no game to pause): only the main menu, no pause menu and no button for it
	const bool bFrontEnd = LyudWorld::IsFrontEnd(&World);
	const int32 ButtonMode = CVarMenuButton.GetValueOnGameThread();
	if (!bFrontEnd && (ButtonMode == 1 || (ButtonMode < 0 && (PLATFORM_IOS || PLATFORM_ANDROID))))
	{
		TWeakObjectPtr<ULyudGameMenuSubsystem> Self(this);
		MenuButton = SNew(SBox)
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.f, 24.f, 24.f, 0.f))
			[
				SNew(SButton)
				.ButtonStyle(&LyudUI::Button())
				.OnClicked_Lambda([Self] { if (Self.IsValid() && !Self->IsOpen()) { Self->Open(false); } return FReply::Handled(); })
				[
					// (follows a language switched in the menu's settings: the button stays up under the menu)
					SNew(STextBlock).Font(LyudUI::Font(20)).ColorAndOpacity(LyudUI::Text)
					.Text_Lambda([Words = MakeShared<LyudUIText::FKeyedText>(), Key = FString(TEXT("ui.menu.button"))] { return Words->Get(Key); })
				]
			];
		Viewport->AddViewportWidgetContent(MenuButton.ToSharedRef(), 90);
	}

	const int32 MainMode = CVarMainMenuOnStart.GetValueOnGameThread();
	const bool bWantMain = MainMode == 1 || (MainMode < 0 && !GIsEditor);
	if (Saves && (bFrontEnd || (!Saves->bMainMenuShown && bWantMain)))
	{
		Saves->bMainMenuShown = true;
		Open(true);
	}
	else
	{
		if (Saves)
		{
			Saves->bMainMenuShown = true;
		}
		// The viewport outlives the level: after a load from the menu it would still be in the menu's UI-only mode.
		RestoreGameInput();
	}
}

void ULyudGameMenuSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			Saves->NotifyWorldEnding(*World);
		}
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			if (Menu && bOpen)
			{
				Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
			}
			if (MenuButton)
			{
				Viewport->RemoveViewportWidgetContent(MenuButton.ToSharedRef());
			}
		}
	}
	if (Input && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
	Menu.Reset();
	MenuButton.Reset();
	if (bOpen)
	{
		LyudGraphics::SetMenuOpen(false);
	}
	bOpen = false;
	Super::Deinitialize();
}

void ULyudGameMenuSubsystem::Open(bool bMain)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Menu || !Viewport)
	{
		return;
	}
	// the front end has no game under the menu: always its main page (lyud.Menu pause|settings land here too)
	if (LyudWorld::IsFrontEnd(World))
	{
		bMain = true;
	}
	if (!bOpen)
	{
		bOpen = true;
		bWasPaused = UGameplayStatics::IsGamePaused(World);
		// a screen with the mouse on it is up under the menu (the diary, a shop, the bird guide, a route map): see RestoreGameInput
		const APlayerController* Player = World->GetFirstPlayerController();
		bCursorBefore = Player && Player->bShowMouseCursor;
		Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 100);
		UGameplayStatics::SetGamePaused(World, true);
		// the world stands still behind the menu: fewer frames of it (power saving)
		LyudGraphics::SetMenuOpen(true);
		// its sounds pause with it; the music goes on lower and the outdoors is heard muffled, not cut dead
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(World))
		{
			Sound->SetMenuPause(true);
		}
	}
	Menu->ShowRoot(bMain ? SLyudGameMenu::EScreen::Main : SLyudGameMenu::EScreen::Pause, bMain);
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetShowMouseCursor(true);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Menu->GetFocusTarget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
}

void ULyudGameMenuSubsystem::Close()
{
	UWorld* World = GetWorld();
	// the front end's menu stays until New game, Continue or Load opens the town: under it is only a black, empty map
	if (!bOpen || !World || LyudWorld::IsFrontEnd(World))
	{
		return;
	}
	bOpen = false;
	// the volume sliders keep their values in memory while they move
	LyudSettings::FlushStored();
	LyudGraphics::SetMenuOpen(false);
	if (UGameViewportClient* Viewport = World->GetGameViewport())
	{
		Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
	}
	UGameplayStatics::SetGamePaused(World, bWasPaused);
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(World))
	{
		Sound->SetMenuPause(false);
	}
	RestoreGameInput();
}

void ULyudGameMenuSubsystem::RestoreGameInput()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	// Back at the computer: the OS takes the mouse and keyboard again.
	for (TActorIterator<AAtonComputer> It(World); It; ++It)
	{
		if (It->IsActive())
		{
			bCursorBefore = false;
			It->Activate(PC);
			return;
		}
	}
	// The menu was opened over a screen that had the mouse (its button can be clicked with the diary or a shop open). That
	// screen is still up, and it could not have closed meanwhile (the game stood paused): give it the cursor back, in the
	// mode ULyudInventoryUI::Lock sets for such screens. Game-only input here left it on screen with no cursor.
	if (bCursorBefore)
	{
		bCursorBefore = false;
		PC->SetShowMouseCursor(true);
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
		return;
	}
	PC->SetShowMouseCursor(false);
	PC->SetInputMode(FInputModeGameOnly());
}

bool ULyudGameMenuSubsystem::GameHasFocus() const
{
	// Outside the editor every key is the game's. In PIE, keys typed into other editor panels are not.
	if (!GIsEditor)
	{
		return true;
	}
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	TSharedPtr<SViewport> ViewportWidget = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
	if (!ViewportWidget)
	{
		return false;
	}
	for (TSharedPtr<SWidget> W = FSlateApplication::Get().GetUserFocusedWidget(0); W; W = W->GetParentWidget())
	{
		if (W == ViewportWidget)
		{
			return true;
		}
	}
	// The ATON OS lives on a world-space widget, outside the viewport's widget tree.
	for (TActorIterator<AAtonComputer> It(World); It; ++It)
	{
		if (It->IsActive())
		{
			return true;
		}
	}
	return false;
}

bool ULyudGameMenuSubsystem::HandleKey(const FKey& Key)
{
	UWorld* World = GetWorld();
	if (!Menu || !World)
	{
		return false;
	}
	ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World);
	if (Saves && Saves->IsTravelling())
	{
		return false;
	}
	// at one of the lab's terminals (ATON OS on a desk, no chair: only «Встать» left it) Esc and Tab get up from it. The
	// key is taken here, before the OS and the game see it, so the same press neither opens this menu nor the diary. Esc
	// closes the OS start menu first, and in the editor it still stops PIE. B and Android's Back do what Esc does (LyudLeave).
	if (!bOpen && (LyudLeave::IsKey(Key) || Key == EKeys::Tab) && GameHasFocus() && !LyudWorld::IsFrontEnd(World))
	{
		for (TActorIterator<ALyudLabTerminal> It(World); It; ++It)
		{
			if (!It->IsActive())
			{
				continue;
			}
			if (Key == EKeys::Escape && (It->IsOSMenuOpen() || World->WorldType == EWorldType::PIE))
			{
				return false;
			}
			if (Key != EKeys::Escape && LyudLeave::IsKey(Key) && It->IsOSMenuOpen())
			{
				return false;
			}
			It->StopUsing();
			return true;
		}
	}
	// the gamepad's B steps back like Esc inside the open menu; with the menu shut it never opens it (in play B is the game's:
	// it puts a bottle down), but it reaches every page and scene that closes on Esc (they read LyudLeave::Pressed)
	const bool bEsc = Key == EKeys::Escape || Key == EKeys::Android_Back || (bOpen && Key == EKeys::Gamepad_FaceButton_Right);
	const bool bToggle = Key == EKeys::F10 || Key == EKeys::Gamepad_Special_Right;
	if (!bEsc && !bToggle)
	{
		return false;
	}
	if (bOpen)
	{
		// Esc steps back a screen; at the pause menu it resumes. The start-up main menu stays until a choice is made.
		if (!Menu->Back() && Menu->GetScreen() == SLyudGameMenu::EScreen::Pause)
		{
			Close();
		}
		return true;
	}
	if (!GameHasFocus() || LyudWorld::IsFrontEnd(World))
	{
		return false;
	}
	// In the editor Esc stops PIE, so there the menu opens with F10.
	if (bEsc && World->WorldType == EWorldType::PIE)
	{
		return false;
	}
	// Esc first closes the ATON OS start menu, if it is open.
	if (bEsc)
	{
		// A page is up (the game screen, a shop, the transit diagram, a book, the restaurant's card...): Esc is its "close",
		// read by the page itself; taken here it opened the menu over the page instead. F10 still opens the menu.
		// Android's Back is the same key (LyudLeave): it closes the page, ends the talk, gets him up, and opens the menu
		// only when nothing is up.
		if (Key == EKeys::Escape || Key == EKeys::Android_Back)
		{
			if (const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World); UI && (UI->IsOpen() || UI->CanPutDrinkDown()))
			{
				// a drink from the pocket: Esc puts the bottle down (ULyudInventoryUI::TickDrink), the next Esc opens the menu
				return false;
			}
			// a talk going on: Esc is its "leave" (the talk box says so; ANpcTalkDirector reads it), the next Esc opens the menu
			for (TActorIterator<ANpcTalkDirector> It(World); It; ++It)
			{
				if (It->TalkingTo())
				{
					return false;
				}
			}
			// Lying on a bed or a bench (the sleep's fade, the ceiling after it, a nap): Esc gets him up (TickLie reads it),
			// as it does in the editor, where Esc never reaches the menu. F10 still opens the menu.
			// A procedure (pouring, a breath, a sip: SLyudCityProc) holds no screen, but Esc ends it without a result
			// (TickProcedure reads it), as in the editor; taken here it paused the game over the half-poured glass instead.
			if (const ULyudCityThings* Things = ULyudCityThings::Get(World); Things && (Things->IsLyingOnThing() || Things->IsInProc()))
			{
				return false;
			}
			// a talk with a resident going on: Esc is its "leave" (the hint under the line says so), taken here, or the pause
			// menu opened over the talk and the talk went on under it after the menu was shut. F10 still opens the menu.
			for (TActorIterator<ANpcTalkDirector> It(World); It; ++It)
			{
				if (It->LeaveByEsc())
				{
					return true;
				}
			}
		}
		for (TActorIterator<AAtonComputer> It(World); It; ++It)
		{
			if (It->IsActive() && It->IsOSMenuOpen())
			{
				return false;
			}
		}
	}
	Open(false);
	return true;
}

void ULyudGameMenuSubsystem::OpenSettings(const FString& Row)
{
	Open(false);
	if (Menu && bOpen)
	{
		Menu->Push(SLyudGameMenu::EScreen::Settings);
		if (!Row.IsEmpty())
		{
			Menu->FocusRow(Row);
		}
	}
}

void ULyudGameMenuSubsystem::OpenGraphics(const FString& Row)
{
	OpenSettings();
	if (Menu && bOpen)
	{
		Menu->Push(SLyudGameMenu::EScreen::Graphics);
		if (!Row.IsEmpty())
		{
			Menu->FocusRow(Row);
		}
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLyudMenuCmd(TEXT("lyud.Menu"), TEXT("lyud.Menu pause|main|settings [row]|graphics [row]|close: opens a page of the game menu; settings / graphics with a row id (hints, sail_help, fov... docs/ui.md) focus that row and scroll to it (headless checks, shots)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudGameMenuSubsystem* Menu = World ? World->GetSubsystem<ULyudGameMenuSubsystem>() : nullptr;
		const FString Page = Args.Num() ? Args[0] : TEXT("pause");
		const FString Row = Args.Num() > 1 ? Args[1] : FString();
		if (!Menu)
		{
			return;
		}
		if (Page == TEXT("close"))
		{
			Menu->Close();
		}
		else if (Page == TEXT("settings"))
		{
			Menu->OpenSettings(Row);
		}
		else if (Page == TEXT("graphics"))
		{
			Menu->OpenGraphics(Row);
		}
		else
		{
			Menu->Open(Page == TEXT("main"));
		}
	}));

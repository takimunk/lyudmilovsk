#include "UI/LyudGameScreen.h"
#include "LyudMath.h"
#include "Kite/LyudKite.h"

#include "Dev/LyudDev.h"

#include "Camera/PlayerCameraManager.h"
#include "Cruise/LyudCruise.h"
#include "Cruise/SeascapeMath.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Misc/PackageName.h"
#include "NpcDialogue.h"
#include "EngineUtils.h"
#include "Audio/LyudSoundscape.h"
#include "Animals/AnimalFriends.h"
#include "Birds/BirdBook.h"
#include "Birds/BirdFeeder.h"
#include "Birds/BirdLife.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fishing/LyudFishing.h"
#include "Food/LyudBite.h"
#include "HeroReachComponent.h"
#include "Photo/LyudPhoto.h"
#include "Slate/WidgetRenderer.h"
#include "Smoking/LyudSmoking.h"
#include "UI/LyudBirdGuide.h"
#include "UI/LyudDiaryBook.h"
#include "UI/SLyudDiary.h"
#include "UI/SLyudHud.h"
#include "World/LyudPrefetch.h"
#include "UI/LyudLeaveKey.h"

namespace
{
	TAutoConsoleVariable<int32> CVarHud(TEXT("lyud.Hud"), 1, TEXT("The HUD: the date and time, the followed quest, short notes (0 = hidden)."));

	TAutoConsoleVariable<int32> CVarFirstHints(TEXT("lyud.Hints"), 1, TEXT("First-use hints: each main key once, when it first helps (0 = none; the Settings page)."));

	TAutoConsoleVariable<int32> CVarBinoculars(TEXT("lyud.BinocularsHold"), 0, TEXT("Holds the binoculars up as if the right mouse button were down (headless checks)."));

	const float BinocularsZoom = 5.f;

	/** A text box has the keys (the dev panel's search, a name being typed): its letters reach the game's input too, and
	 *  must not take the diary out. */
	bool TypingInTextBox()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetKeyboardFocusedWidget();
		const FName Type = Focused ? Focused->GetType() : NAME_None;
		return Type == TEXT("SEditableText") || Type == TEXT("SMultiLineEditableText");
	}

	TAutoConsoleVariable<float> CVarDiarySpeed(TEXT("lyud.Diary.Speed"), 1.f, TEXT("How fast the hero takes the diary out, opens it and puts it away (2 = twice as fast)."));
	TAutoConsoleVariable<float> CVarDiaryHeight(TEXT("lyud.Diary.Height"), 0.84f, TEXT("How much of the screen's height the open diary's pages take."));
	TAutoConsoleVariable<float> CVarDiaryBright(TEXT("lyud.Diary.PageBright"), 1.f, TEXT("The brightness of the pages on the 3D book (1: as the screen draws them)."));

	/** Seconds of each phase of the diary (EPhase order); with no book (a bird) only the fades. */
	float PhaseLength(ULyudGameScreen::EPhase P, bool bBook)
	{
		using E = ULyudGameScreen::EPhase;
		switch (P)
		{
		case E::TakeOut: return 0.55f;
		case E::Opening: return 0.5f;
		case E::FadeIn: return bBook ? 0.18f : 0.22f;
		case E::FadeOut: return bBook ? 0.14f : 0.2f;
		case E::Closing: return 0.35f;
		case E::PutAway: return 0.45f;
		default: return 0.f;
		}
	}

	/** The book in the eyes' frame (forward, right, up; cm) at the three keys of its way: at the hip, shut in front, open. */
	struct FBookKey { FVector Pos; FRotator Rot; };
	FBookKey HipKey() { return { FVector(24.f, 34.f, -56.f), FRotator(-10.f, 180.f + 75.f, 30.f) }; }
	FBookKey ShutKey(float Dist) { return { FVector(Dist + 5.f, -6.5f, -4.f), FRotator(-6.f, 180.f + 16.f, 4.f) }; }
	FBookKey OpenKey(float Dist) { return { FVector(Dist, 0.f, 0.f), FRotator(0.f, 180.f, 0.f) }; }

	FBookKey GameScreenBlend(const FBookKey& A, const FBookKey& B, float T)
	{
		return { FMath::Lerp(A.Pos, B.Pos, T), FQuat::Slerp(A.Rot.Quaternion(), B.Rot.Quaternion(), T).Rotator() };
	}
}

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudFirstHints
{
	/** The first-use hints, in the order they go when two are due at once (docs/ui.md "First-use hints"). */
	enum class EHint : uint8 { Walk, Use, Diary, Keys, Map, Sneak, Feed, Binoculars, Guide, Camera, Count };
	constexpr int32 NumHints = static_cast<int32>(EHint::Count);

	/** A hint's id (kept in the save), the "key — words" chips it shows, and how long it stays up at most. */
	struct FHintDef
	{
		const TCHAR* Id;
		const TCHAR* Chips[2];
		float Seconds;
	};

	const FHintDef HintDefs[] =
	{
		{ TEXT("walk"), { TEXT("ui.hint.walk"), TEXT("ui.hint.look") }, 14.f },
		{ TEXT("use"), { TEXT("ui.hint.use"), nullptr }, 9.f },
		{ TEXT("diary"), { TEXT("ui.hint.journal"), TEXT("ui.hint.things") }, 11.f },
		{ TEXT("keys"), { TEXT("ui.hint.keys"), TEXT("ui.hint.menu") }, 10.f },
		{ TEXT("map"), { TEXT("ui.hint.map_quest"), nullptr }, 10.f },
		{ TEXT("sneak"), { TEXT("ui.hint.walk_slow"), TEXT("ui.hint.crouch") }, 10.f },
		{ TEXT("feed"), { TEXT("ui.hint.feed"), TEXT("ui.hint.throw") }, 11.f },
		{ TEXT("binoculars"), { TEXT("ui.hint.binoculars"), nullptr }, 9.f },
		{ TEXT("guide"), { TEXT("ui.hint.guide"), nullptr }, 9.f },
		{ TEXT("camera"), { TEXT("ui.hint.camera"), nullptr }, 9.f },
	};
	static_assert(static_cast<int32>(UE_ARRAY_COUNT(HintDefs)) == NumHints, "one HintDefs entry per EHint");

	/** The ids as names, made once (this is asked every frame a hint waits). */
	const FName& HintId(EHint Which)
	{
		static const TArray<FName> HintNames = []
		{
			TArray<FName> Made;
			for (const FHintDef& Def : HintDefs)
			{
				Made.Add(FName(Def.Id));
			}
			return Made;
		}();
		return HintNames[static_cast<int32>(Which)];
	}

	/** Seconds between one hint going and the next coming up; and from the diary's hint to the keys card's. */
	constexpr float HintPause = 4.f;
	constexpr float KeysAfterDiary = 25.f;
	/** Birds this near (cm) are near enough to creep up on and feed; this near, to look at through the binoculars. */
	constexpr float BirdNearCm = 1500.f;
	constexpr float BirdFarCm = 5000.f;
}

ULyudGameScreen* ULyudGameScreen::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudGameScreen>() : nullptr;
}

void ULyudGameScreen::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LyudDev::Reload();
	if (ULyudQuests* Q = ULyudQuests::Get(&InWorld))
	{
		// every level start is a new game unless a load restores the quests right after (like the pocket)
		Q->Reset();
		Q->OnNews.AddUObject(this, &ULyudGameScreen::OnNews);
		Q->OnChanged.AddWeakLambda(this, [this]
		{
			if (Hud) { Hud->RefreshQuest(); }
			if (Screen && !Screen->IsTurning()) { Screen->Rebuild(); }
		});
	}
	if (ULyudBirdBook* Birds = ULyudBirdBook::Get(&InWorld))
	{
		// a new game like the quests (a load fills it back)
		Birds->Reset();
		Birds->OnChanged.AddWeakLambda(this, [this] { if (Screen && !Screen->IsTurning()) { Screen->Rebuild(); } });
	}
	if (ULyudAnimalFriends* AnimalFriends = ULyudAnimalFriends::Get(&InWorld))
	{
		// a new game like the birds' book (a load fills it back)
		AnimalFriends->Reset();
		AnimalFriends->OnChanged.AddWeakLambda(this, [this] { if (Screen && !Screen->IsTurning()) { Screen->Rebuild(); } });
	}
	if (ULyudInventory* Inv = ULyudInventory::Get(&InWorld))
	{
		Inv->OnAdded.AddUObject(this, &ULyudGameScreen::OnItemAdded);
		Inv->OnChanged.AddWeakLambda(this, [this] { if (Screen && !Screen->IsTurning()) { Screen->Rebuild(); } });
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		// the head lamp switched off stays off over a save, and the first-use hints shown are not shown again (bLampOn,
		// HintsShown and HintsKept are this object's SaveGame fields)
		Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			if (Save)
			{
				HintsKept = 1;
				Save->WriteObject(TEXT("GameScreen"), this);
			}
		});
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame* Save)
		{
			bAnnounced = true;
			HintsShown.Reset();
			HintsKept = 0;
			const bool bRead = Save && Save->ReadObject(TEXT("GameScreen"), this);
			if (!bRead || HintsKept == 0)
			{
				// a save from before the hints were kept (or with no record of this screen at all): a game under way,
				// whose player has found the keys by now
				for (int32 I = 0; I < static_cast<int32>(LyudFirstHints::EHint::Count); ++I)
				{
					HintsShown.AddUnique(LyudFirstHints::HintId(static_cast<LyudFirstHints::EHint>(I)));
				}
			}
			DiaryHintAt = -1.f;
			bQuestMoved = false;
			if (HintUp != INDEX_NONE && Hud)
			{
				Hud->EndHint();
			}
		});
	}
	if (UGameViewportClient* Viewport = InWorld.GetGameViewport())
	{
		Hud = SNew(SLyudHud).Owner(this);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 40);
	}
	QuietFor = 2.f;
	bAnnounced = false;
	// the first-use hints start over with the level (a new game; a load brings the shown ones back in OnAfterLoad)
	HintsShown.Reset();
	HintUp = INDEX_NONE;
	HintGap = 3.f;
	HintClock = 0.f;
	DiaryHintAt = -1.f;
	bQuestMoved = false;
	BirdLookAt = 0.f;
	bWalked = false;
	bWalkFromSet = false;
	// what the diary's first opening loads (its handwriting, paper, page material, the maps) and the binoculars' mask (the
	// HUD's first look through them: BinocularsMask): read in the background from the level's start and held by ULyudPrefetch,
	// so that MapTexture/BinocularsMask's LoadObject only finds them in memory (it still loads them itself if asked sooner)
	static const TCHAR* const DiaryAssets[] = {
		TEXT("/Game/UI/Diary/Fonts/FF_Caveat_Regular"), TEXT("/Game/UI/Diary/Fonts/FF_Caveat_Bold"), TEXT("/Game/UI/Diary/Fonts/FF_Yomogi_Regular"),
		TEXT("/Game/UI/Diary/T_PaperLeft"), TEXT("/Game/UI/Diary/T_PaperRight"), TEXT("/Game/UI/Diary/T_MapInk"), TEXT("/Game/UI/Diary/M_DiaryPage"),
		TEXT("/Game/UI/T_WorldMap"), TEXT("/Game/UI/T_Binoculars") };
	for (const TCHAR* Package : DiaryAssets)
	{
		if (FPackageName::DoesPackageExist(Package))
		{
			ULyudPrefetch::Ready(&InWorld, FString(Package) + TEXT(".") + FPackageName::GetShortName(Package));
		}
	}
}

void ULyudGameScreen::Deinitialize()
{
	AfterClose.Reset();
	Finish();
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Hud)
		{
			Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
		}
		if (ULyudQuests* Q = ULyudQuests::Get(World))
		{
			Q->OnNews.RemoveAll(this);
			Q->OnChanged.RemoveAll(this);
		}
		if (ULyudBirdBook* Birds = ULyudBirdBook::Get(World))
		{
			Birds->OnChanged.RemoveAll(this);
		}
		if (ULyudAnimalFriends* AnimalFriends = ULyudAnimalFriends::Get(World))
		{
			AnimalFriends->OnChanged.RemoveAll(this);
		}
		if (ULyudInventory* Inv = ULyudInventory::Get(World))
		{
			Inv->OnAdded.RemoveAll(this);
			Inv->OnChanged.RemoveAll(this);
		}
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			Saves->OnBeforeSave.RemoveAll(this);
			Saves->OnAfterLoad.RemoveAll(this);
		}
	}
	Hud.Reset();
	Super::Deinitialize();
}

void ULyudGameScreen::Open(ELyudScreenTab InTab)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	if (!Viewport || !UI)
	{
		return;
	}
	Tab = InTab;
	bDiaryMouseSeen = false;
	if (IsOpen())
	{
		if (Screen && Phase == EPhase::Reading)
		{
			Screen->TurnTo(Screen->SpreadFor(Tab));
		}
		else if (Screen && Phase < EPhase::Reading)
		{
			// not readable yet: the book just opens there
			Screen->SetSpread(Screen->SpreadFor(Tab));
		}
		return;
	}
	Screen = SNew(SLyudDiaryScreen).Owner(this);
	Screen->SetSpread(Screen->SpreadFor(Tab));
	Screen->SetAlpha(0.f);
	// over the interactables' own prompts
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), 85);
	UI->Lock(true);

	APlayerController* PC = World->GetFirstPlayerController();
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	// at a meal the right hand has the fork, the spoon, the cup or the piece (ULyudBiteSubsystem's override, set every frame):
	// the diary opens as pages without the book in the hand, or the two fought over the hand frame by frame (the fork left
	// hanging in the air or the book held by nothing)
	const ULyudBiteSubsystem* Meal = ULyudBiteSubsystem::Get(World);
	// (and with the hands on a bicycle's bars, a ladder's rungs or in the water: those arm poses come after the hold, the book
	// floated in front of a hand that stayed on the bar)
	bWithBook = Hero && !Hero->IsHidden() && !Hero->IsHandTaken() && !(Meal && Meal->IsEating());
	if (bWithBook)
	{
		if (!Book)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			Book = World->SpawnActor<ALyudDiaryBook>(ALyudDiaryBook::StaticClass(), FTransform(Hero->EyeLocation()), Params);
			// placed after the hero moves and before his hand is posed: a frame placed later leaves the fingers where the
			// book was a frame ago (closed round the open spread's edge, through the shut board)
			Book->OnTick = [this](float Dt) { if (bWithBook) { PlaceBook(Dt); } };
			Book->AddTickPrerequisiteComponent(Hero->GetCharacterMovement());
			if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
			{
				Reach->AddTickPrerequisiteActor(Book);
			}
		}
		// lit as his hand is (the sky sets only what is attached to him when he goes in or out: outdoors the cover missed the sun)
		if (const USkeletalMeshComponent* Body = Hero->GetMesh())
		{
			TInlineComponentArray<UPrimitiveComponent*> Prims(Book.Get());
			for (UPrimitiveComponent* P : Prims)
			{
				P->SetLightingChannels(Body->LightingChannels.bChannel0, Body->LightingChannels.bChannel1, Body->LightingChannels.bChannel2);
			}
		}
		Book->SetCover(180.f);
		Book->SetPages(nullptr);
		Book->SetPageBrightness(CVarDiaryBright.GetValueOnGameThread());
		Book->SetTabs(Screen->TabsOnLeft());
		// the eyes go down to the book (a look far up or down comes back to a reading angle), and back up after
		PitchBefore = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
		PitchRead = FMath::Clamp(PitchBefore, -30.f, -10.f);
		SetPhase(EPhase::TakeOut);
		PlaceBook(0.f);
		PlayDiarySound(TEXT("diary_take"));
	}
	else
	{
		SetPhase(EPhase::FadeIn);
	}
	UE_LOG(LogTemp, Log, TEXT("GameScreen: diary out on tab %d (%s)"), (int32)Tab, bWithBook ? TEXT("in the hand") : TEXT("no hands"));
}

void ULyudGameScreen::Close()
{
	if (!IsOpen() || Phase >= EPhase::FadeOut)
	{
		return;
	}
	// shut before it was open (Esc right after Tab): it goes back the way it came from where it is now; the fade-out
	// from here showed the pages at full strength for a moment and snapped the book wide open before shutting it
	const float PhaseLen = PhaseLength(Phase, bWithBook);
	const float Done = PhaseLen > 0.f ? FMath::Clamp(PhaseTime / PhaseLen, 0.f, 1.f) : 1.f;
	if (bWithBook && Book && (Phase == EPhase::TakeOut || Phase == EPhase::Opening))
	{
		const EPhase Back = Phase == EPhase::TakeOut ? EPhase::PutAway : EPhase::Closing;
		SetPhase(Back);
		PhaseTime = (1.f - Done) * PhaseLength(Back, true);
		return;
	}
	const float FadeFrom = Phase == EPhase::FadeIn ? 1.f - Done : 0.f;
	if (Book && Screen)
	{
		// the book shows the pages as they are now while it shuts
		Screen->DrawSpread(Screen->CurrentSpread(), PictureTarget(2));
		Book->SetPages(PictureTarget(2));
		Book->SetTabs(Screen->TabsOnLeft());
	}
	SetPhase(EPhase::FadeOut);
	// (half faded in: it fades out from as far as it got)
	PhaseTime = FadeFrom * PhaseLength(EPhase::FadeOut, bWithBook);
}

void ULyudGameScreen::CloseThen(TFunction<void()> Then)
{
	if (!IsOpen())
	{
		Then();
		return;
	}
	AfterClose.Add(MoveTemp(Then));
	Close();
}

void ULyudGameScreen::Finish()
{
	const bool bWas = Phase != EPhase::Closed || Screen.IsValid();
	Phase = EPhase::Closed;
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Screen)
		{
			Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
		}
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World); UI && bWas)
		{
			UI->Lock(false);
		}
		if (UHeroReachComponent* Reach = UHeroReachComponent::GetForPlayer(World))
		{
			Reach->ClearOverrideHold(this);
		}
	}
	Screen.Reset();
	if (bWas)
	{
		// the pages are gone: the bird drawings and friends' portraits they showed need not stay in memory until the next
		// opening (the pages load them again then)
		ULyudBirdBook::ReleaseDrawings();
		ULyudAnimalFriends::ReleasePortraits();
		// and the three pictures of a spread (the turning pages' two and the book's own; at the default picture scale each
		// a whole spread's size): only the open diary draws into them, PictureTarget makes them again at the next opening
		Pictures.Reset();
	}
	if (Book)
	{
		if (UHeroReachComponent* Reach = UHeroReachComponent::GetForPlayer(GetWorld()))
		{
			Reach->RemoveTickPrerequisiteActor(Book);
		}
		Book->Destroy();
		Book = nullptr;
	}
	TArray<TFunction<void()>> Then = MoveTemp(AfterClose);
	AfterClose.Reset();
	for (TFunction<void()>& F : Then)
	{
		F();
	}
}

void ULyudGameScreen::SetPhase(EPhase InPhase)
{
	Phase = InPhase;
	PhaseTime = 0.f;
	if (Phase == EPhase::Opening && Book && Screen)
	{
		// the pages it falls open on
		Screen->DrawSpread(Screen->CurrentSpread(), PictureTarget(2));
		Book->SetPages(PictureTarget(2));
		Book->SetTabs(Screen->TabsOnLeft());
		PlayDiarySound(TEXT("diary_open"));
	}
	else if (Phase == EPhase::Closing)
	{
		PlayDiarySound(TEXT("diary_close"));
	}
}

UTextureRenderTarget2D* ULyudGameScreen::PictureTarget(int32 Index)
{
	const FIntPoint Size = SLyudDiaryScreen::PictureSize();
	while (Pictures.Num() <= Index)
	{
		Pictures.Add(nullptr);
	}
	UTextureRenderTarget2D* T = Pictures[Index];
	if (!T || T->SizeX != Size.X || T->SizeY != Size.Y)
	{
		T = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Trilinear, false);
		if (T)
		{
			T->ClearColor = FLinearColor(0.95f, 0.93f, 0.87f, 1.f);
		}
		Pictures[Index] = T;
	}
	return T;
}

void ULyudGameScreen::OnSpreadShown()
{
	if (Book && Screen)
	{
		Book->SetTabs(Screen->TabsOnLeft());
	}
}

void ULyudGameScreen::PlayDiarySound(FName Pool)
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Sound && Pawn)
	{
		Sound->PlayEffect(Pool, Book ? Book->GetActorLocation() : Pawn->GetActorLocation(), 0.8f);
	}
}

void ULyudGameScreen::PlaceBook(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	if (!Book || !Hero || !PC->PlayerCameraManager)
	{
		return;
	}
	// the eyes' frame as the hero's camera has it (HeroCharacter::CalcCamera: the eyes, the look)
	const FRotator Look = PC->GetControlRotation();
	const FTransform Eye(FRotator(FRotator::NormalizeAxis(Look.Pitch), Look.Yaw, 0.f), Hero->EyeLocation());
	FVector2D ViewPx(1920.0, 1080.0);
	if (World->GetGameViewport())
	{
		World->GetGameViewport()->GetViewportSize(ViewPx);
	}
	const float HalfTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 20.f, 170.f) * 0.5f));
	const float Focal = ViewPx.X * 0.5f / HalfTan;       // pixels per unit of (sideways / forward)
	const float Height = FMath::Clamp(CVarDiaryHeight.GetValueOnGameThread(), 0.3f, 1.f);
	const float Dist = ALyudDiaryBook::PageH * Focal / (Height * ViewPx.Y);

	const float T = PhaseLength(Phase, true) > 0.f ? FMath::Clamp(PhaseTime / PhaseLength(Phase, true), 0.f, 1.f) : 1.f;
	FBookKey K = OpenKey(Dist);
	float Cover = 0.f;
	float Pitch = PitchRead;
	switch (Phase)
	{
	case EPhase::TakeOut:
		K = GameScreenBlend(HipKey(), ShutKey(Dist), LyudMath::Ease(T));
		Cover = 180.f;
		Pitch = FMath::Lerp(PitchBefore, PitchRead, LyudMath::Ease(T * 1.4f));
		break;
	case EPhase::Opening:
		// it falls open: quick at first, settling flat
		K = GameScreenBlend(ShutKey(Dist), OpenKey(Dist), LyudMath::Ease(T));
		Cover = 180.f * (1.f - FMath::Sin(FMath::Clamp(T, 0.f, 1.f) * HALF_PI));
		break;
	case EPhase::Closing:
		K = GameScreenBlend(OpenKey(Dist), ShutKey(Dist), LyudMath::Ease(T));
		Cover = 180.f * LyudMath::Ease(T);
		break;
	case EPhase::PutAway:
		K = GameScreenBlend(ShutKey(Dist), HipKey(), LyudMath::Ease(T));
		Cover = 180.f;
		Pitch = FMath::Lerp(PitchRead, PitchBefore, LyudMath::Ease(T));
		break;
	default:
		break;
	}
	if (Phase == EPhase::TakeOut || Phase == EPhase::PutAway)
	{
		PC->SetControlRotation(FRotator(Pitch, Look.Yaw, 0.f));
	}
	Book->SetCover(Cover);
	Book->SetActorTransform(FTransform(K.Rot, K.Pos) * Eye);

	// the right hand under it (UHeroReachComponent: the override hold, in the same frame)
	if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
	{
		FVector Palm, Finger, Normal;
		Book->HoldFrame(Palm, Finger, Normal);
		const FTransform HoldFrame(FRotator(FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -45.f, 20.f), Look.Yaw, 0.f), Hero->EyeLocation());
		FHeroHoldPose H;
		H.Pos = HoldFrame.InverseTransformPosition(Palm);
		H.FingerDir = HoldFrame.InverseTransformVectorNoScale(Finger);
		H.PalmNormal = HoldFrame.InverseTransformVectorNoScale(Normal);
		H.PitchFollow = 1.f;
		// shut, the book rests on the flat of the hand: fingers curled round its edge come out through the front board (they
		// close on the open spread's edge only)
		H.Curl = FMath::Lerp(0.85f, 0.12f, FMath::SmoothStep(0.f, 0.6f, Cover / 180.f));
		H.BlendTime = 0.25f;
		const FTransform PalmFrame(FRotationMatrix::MakeFromXZ(Finger, Normal).ToQuat(), Palm);
		H.Shape = Book->Shape().Transformed(PalmFrame.Inverse());
		if (Phase == EPhase::PutAway && T > 0.7f)
		{
			Reach->ClearOverrideHold(this);
		}
		else
		{
			Reach->SetOverrideHold(H, this, EHeroHoldPriority::Book);
		}
	}

	// where the open pages are on the screen: the diary screen lies over them
	if (Screen)
	{
		FVector C[4];
		Book->SpreadCorners(C);
		FVector2D Min(1e9, 1e9), Max(-1e9, -1e9);
		bool bAll = true;
		for (const FVector& W : C)
		{
			const FVector L = Eye.InverseTransformPosition(W);
			if (L.X < 1.f)
			{
				bAll = false;
				break;
			}
			const FVector2D S(ViewPx.X * 0.5 + L.Y / L.X * Focal, ViewPx.Y * 0.5 - L.Z / L.X * Focal);
			Min = FVector2D::Min(Min, S);
			Max = FVector2D::Max(Max, S);
		}
		if (bAll)
		{
			Screen->SetPageRect(Min, Max - Min);
		}
	}
}

void ULyudGameScreen::UpdateDiary(float DeltaTime)
{
	if (Phase == EPhase::Closed)
	{
		return;
	}
	PhaseTime += DeltaTime * FMath::Clamp(CVarDiarySpeed.GetValueOnGameThread(), 0.1f, 10.f);
	const float Len = PhaseLength(Phase, bWithBook);
	const float T = Len > 0.f ? FMath::Clamp(PhaseTime / Len, 0.f, 1.f) : 1.f;
	if (bWithBook && !Book)
	{
		// the book went with the level or a seat hid the hero: the pages just fade
		bWithBook = false;
	}
	if (Screen)
	{
		Screen->SetAlpha(Phase == EPhase::FadeIn ? LyudMath::Ease(T) : Phase == EPhase::Reading ? 1.f : Phase == EPhase::FadeOut ? 1.f - LyudMath::Ease(T) : 0.f);
	}
	if (T < 1.f || Phase == EPhase::Reading)
	{
		return;
	}
	switch (Phase)
	{
	case EPhase::TakeOut: SetPhase(EPhase::Opening); break;
	case EPhase::Opening: SetPhase(EPhase::FadeIn); break;
	case EPhase::FadeIn: SetPhase(EPhase::Reading); break;
	case EPhase::FadeOut: bWithBook ? SetPhase(EPhase::Closing) : Finish(); break;
	case EPhase::Closing: SetPhase(EPhase::PutAway); break;
	case EPhase::PutAway: Finish(); break;
	default: break;
	}
}

void ULyudGameScreen::ShowOnMap(FName Place)
{
	if (Screen)
	{
		Screen->ShowPlace(Place);
	}
	Open(ELyudScreenTab::Map);
	if (Screen)
	{
		Screen->ShowPlace(Place);
	}
}

void ULyudGameScreen::ShowDiary()
{
	Open(ELyudScreenTab::Diary);
}

void ULyudGameScreen::Toast(const FText& Text, bool bQuest)
{
	if (Hud)
	{
		// (the HUD plays the note's sound when it comes up: a burst of notes is heard one by one, as it is read)
		Hud->Toast(Text, bQuest);
	}
}

FText ULyudGameScreen::NextStepText(FName Quest) const
{
	// the first objective of the quest's stage that is not met yet: what the player is to do now
	const ULyudQuests* Q = ULyudQuests::Get(GetWorld());
	if (!Q)
	{
		return FText::GetEmpty();
	}
	for (const TPair<const FLyudQuestObjective*, int32>& O : Q->CurrentObjectives(Quest))
	{
		if (O.Key && O.Value < O.Key->Need)
		{
			return ULyudQuests::ObjectiveText(Quest, *O.Key, O.Value);
		}
	}
	return FText::GetEmpty();
}

void ULyudGameScreen::OnNews(ELyudQuestNews What, FName Id)
{
	if (!Hud)
	{
		return;
	}
	const FString Title = ULyudQuests::QuestTitle(Id).ToString();
	switch (What)
	{
	case ELyudQuestNews::Started:
		if (QuietFor <= 0.f)
		{
			Hud->NewQuestToast(Title, NextStepText(Id));
		}
		break;
	case ELyudQuestNews::Stage:
		bQuestMoved = bQuestMoved || QuietFor <= 0.f;
		Hud->QuestToast(ELyudToast::Quest, LyudText::Get(TEXT("ui.toast.quest_stage"), { FStringFormatArg(Title) }), NextStepText(Id));
		break;
	case ELyudQuestNews::Done:
		Hud->QuestToast(ELyudToast::QuestDone, LyudText::Get(TEXT("ui.toast.quest_done"), { FStringFormatArg(Title) }), FText::GetEmpty());
		break;
	case ELyudQuestNews::Place:
		Hud->Toast(LyudText::Get(TEXT("ui.toast.place"), { FStringFormatArg(ULyudQuests::PlaceName(Id).ToString()) }), false);
		break;
	default:
		break;
	}
}

void ULyudGameScreen::OnItemAdded(FName Id, int32 Count)
{
	if (QuietFor > 0.f || !Hud)
	{
		return;
	}
	Hud->ItemToast(Id, Count);
}

bool ULyudGameScreen::HintsBusy(APlayerController* PC)
{
	UWorld* World = GetWorld();
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	// (the diary, the menu, a trade or another system's page, a pause, a seat's cutscene or a scripted walk, the camera at the eye)
	if (IsOpen() || (Menu && Menu->IsOpen()) || (UI && UI->IsOpen()) || UGameplayStatics::IsGamePaused(World) || PC->IsMoveInputIgnored()
		|| ULyudPhoto::IsUp(World))
	{
		return true;
	}
	// (a talk's panel is where the hint would be read; the director is kept, not iterated for each frame a hint waits:
	// TActorIterator gathers the class's objects into a new array each time)
	if (!TalkDirector.IsValid() && TalkDirectorLookAt <= 0.f)
	{
		TalkDirectorLookAt = 2.f;
		TActorIterator<ANpcTalkDirector> DirectorIt(World);
		TalkDirector = DirectorIt ? *DirectorIt : nullptr;
	}
	const ANpcTalkDirector* Director = TalkDirector.Get();
	return Director && Director->IsTalking();
}

void ULyudGameScreen::UpdateHints(APlayerController* PC, float DeltaTime)
{
	// Each main key once, at the moment it first helps, one at a time and never over a talk, the diary, a menu or a trade:
	// walking and looking (until he walks), E (the first line that offers it), the diary's keys (once he walks), the map
	// (once a quest moves on), the keys card H (a while after the diary's), creeping and feeding (birds near; feed in the
	// hand), the binoculars (worn, birds about outdoors), the bird guide and the camera (once he has them). A hint whose
	// key the player has used already is never shown. The shown ones go with the save (HintsShown); lyud.Hints 0 (the
	// Settings page) shows none.
	using namespace LyudFirstHints;
	UWorld* World = GetWorld();
	if (!Hud || !World || QuietFor > 0.f)
	{
		return;
	}
	TalkDirectorLookAt -= DeltaTime;
	HintClock += DeltaTime;
	AHeroCharacter* Hero = Cast<AHeroCharacter>(PC->GetPawn());
	const ULyudInventory* Inv = ULyudInventory::Get(World);
	auto IsShown = [this](EHint Which) { return HintsShown.Contains(HintId(Which)); };
	auto MarkShown = [this](EHint Which)
	{
		HintsShown.AddUnique(HintId(Which));
		if (Which == EHint::Diary)
		{
			DiaryHintAt = HintClock;
		}
	};
	// the player found the key by himself (or did what the hint asks): that hint has done its work
	auto Learned = [&](EHint Which) -> bool
	{
		switch (Which)
		{
		case EHint::Walk: return bWalked;
		case EHint::Use: return PC->WasInputKeyJustPressed(EKeys::E);
		case EHint::Diary: return IsOpen();
		case EHint::Keys: return PC->WasInputKeyJustPressed(EKeys::H);
		case EHint::Map: return IsOpen() && Tab == ELyudScreenTab::Map;
		case EHint::Sneak: return Hero && (Hero->bIsCrouched || PC->IsInputKeyDown(EKeys::LeftShift));
		case EHint::Feed: return PC->WasInputKeyJustPressed(EKeys::F) || PC->WasInputKeyJustPressed(EKeys::G);
		case EHint::Binoculars: return Binoculars > 0.f;
		case EHint::Guide: return PC->WasInputKeyJustPressed(EKeys::B) && ULyudBirdGuide::IsOwned(World);
		case EHint::Camera: return PC->WasInputKeyJustPressed(EKeys::V) && Inv && Inv->Count(ULyudPhoto::CameraId) > 0;
		default: return false;
		}
	};
	for (int32 I = 0; I < NumHints; ++I)
	{
		const EHint Which = static_cast<EHint>(I);
		if (!IsShown(Which) && Learned(Which))
		{
			MarkShown(Which);
		}
	}

	const bool bOn = CVarFirstHints.GetValueOnGameThread() != 0;
	const bool bBusy = HintsBusy(PC);
	if (HintUp != INDEX_NONE)
	{
		// the one up goes when its key is used, when something else takes the eyes, or when its time is over
		if (!bOn || bBusy || Learned(static_cast<EHint>(HintUp)))
		{
			Hud->EndHint();
		}
		if (!Hud->HasHint())
		{
			HintUp = INDEX_NONE;
			HintGap = HintPause;
		}
		return;
	}
	HintGap -= DeltaTime;
	if (!bOn || bBusy || HintGap > 0.f || !Hero)
	{
		return;
	}

	// birds about (outdoors), looked for once a second while a bird's hint is still to come
	static const FName BinocularsItem(TEXT("binoculars"));
	const bool bWantBirds = !IsShown(EHint::Sneak) || !IsShown(EHint::Feed) || (!IsShown(EHint::Binoculars) && Inv && Inv->IsWorn(BinocularsItem));
	if (bWantBirds && (BirdLookAt -= DeltaTime) <= 0.f)
	{
		BirdLookAt = 1.f;
		bBirdNear = bBirdFar = false;
		const ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(World);
		const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(World);
		if (Life && Life->IsRunning() && Sound && Sound->GetOutdoors() > 0.5f && !Hero->IsHidden())
		{
			const FVector At = Hero->GetActorLocation();
			bBirdNear = Life->FindBirdsNear(At, BirdNearCm).Num() > 0;
			bBirdFar = bBirdNear || Life->FindBirdsNear(At, BirdFarCm).Num() > 0;
		}
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	const bool bHandFree = !Hero->IsHandTaken();
	auto Ready = [&](EHint Which) -> bool
	{
		switch (Which)
		{
		case EHint::Walk: return true;
		case EHint::Use: return UI && UI->GetPromptOwner() != nullptr;
		case EHint::Diary: return bWalked;
		case EHint::Keys: return IsShown(EHint::Diary) && (DiaryHintAt < 0.f || HintClock - DiaryHintAt >= KeysAfterDiary);
		case EHint::Map: return bQuestMoved;
		case EHint::Sneak: return bBirdNear;
		case EHint::Feed: return bBirdNear && bHandFree && Inv && LyudBirdFeeds::IsFeed(Inv->EquippedItem());
		case EHint::Binoculars: return bBirdFar && bHandFree && Inv && Inv->IsWorn(BinocularsItem);
		case EHint::Guide: return ULyudBirdGuide::IsOwned(World);
		case EHint::Camera: return Inv && Inv->Count(ULyudPhoto::CameraId) > 0;
		default: return false;
		}
	};
	for (int32 I = 0; I < NumHints; ++I)
	{
		const EHint Which = static_cast<EHint>(I);
		if (IsShown(Which) || !Ready(Which))
		{
			continue;
		}
		const FHintDef& Def = HintDefs[I];
		TArray<FText> Chips;
		for (const TCHAR* Key : Def.Chips)
		{
			if (Key)
			{
				Chips.Add(LyudText::Get(Key));
			}
		}
		Hud->Hint(Chips, Def.Seconds);
		HintUp = I;
		MarkShown(Which);
		UE_LOG(LogTemp, Log, TEXT("GameScreen: hint %s"), Def.Id);
		break;
	}
}

UTexture2D* ULyudGameScreen::MapTexture()
{
	if (!MapTex)
	{
		MapTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_WorldMap.T_WorldMap"));
	}
	return MapTex;
}

UTexture2D* ULyudGameScreen::BinocularsMask()
{
	if (!MaskTex)
	{
		MaskTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_Binoculars.T_Binoculars"));
	}
	return MaskTex;
}

bool ULyudGameScreen::PlayerOnMap(FVector2D& At, FVector2D& Facing) const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	const FVector Where = Pawn->GetActorLocation();
	float Yaw = PC->GetControlRotation().Yaw;
	At = ULyudQuests::Frame().FromWorld(Where);
	// aboard the motor ship he stands on her standing copy at the cruise stage, 26 km out (docs/ship.md): on the map he is
	// where the ship is on her chart (the map's own frame), his place on deck (or on the Far Light's rock) turned from the
	// stage's axes into the chart's, not at the stage in an empty sea
	if (const ULyudCruise* Cruise = ULyudCruise::Get(World); Cruise && Cruise->View().bHeroAboard)
	{
		const FTransform Stage = Cruise->StageTransform();
		// the ship's chart place is her middle (ULyudCruiseSeascape::Place)
		const FVector Pivot = Stage.TransformPosition(FVector(3100.0, 0.0, 0.0));
		if (FVector::DistSquared2D(Where, Pivot) < FMath::Square(200000.0))
		{
			LyudSeascape::FShip Ship;
			Ship.Chart = { Cruise->View().ChartPosM.X, Cruise->View().ChartPosM.Y };
			Ship.Heading = Cruise->View().HeadingRad;
			Ship.StageYaw = FMath::DegreesToRadians(Stage.GetRotation().Rotator().Yaw);
			const LyudSeascape::FVec2 OnChart = LyudSeascape::StageToChart(Ship, { (Where.X - Pivot.X) / 100.0, (Where.Y - Pivot.Y) / 100.0 });
			At = FVector2D(OnChart.X, OnChart.Y);
			Yaw = float(FMath::RadiansToDegrees(LyudSeascape::YawToChart(Ship, FMath::DegreesToRadians(double(Yaw)))));
		}
	}
	const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
	// the map frame's axes are Unreal's X and Y
	Facing = FVector2D(Dir.X, Dir.Y).GetSafeNormal();
	return true;
}

bool ULyudGameScreen::IsHeadLampOn() const
{
	return Lamp && Lamp->IsVisible();
}

void ULyudGameScreen::UpdateWear(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	const ULyudInventory* Inv = ULyudInventory::Get(World);
	APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Inv || !Cam)
	{
		return;
	}
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	// (another system's screen counts too: L is a key of the piano's keyboard, docs/instruments.md)
	const ULyudInventoryUI* ScreensUI = ULyudInventoryUI::Get(World);
	const bool bFree = Hero && !IsOpen() && !(ScreensUI && ScreensUI->IsOpen()) && !(Menu && Menu->IsOpen()) && !UGameplayStatics::IsGamePaused(World);

	// the worn things' ids are made once: this runs every frame, and an FName from text is hashed each time it is made
	static const FName HeadLampId(TEXT("head_lamp")), BinocularsId(TEXT("binoculars"));
	// the head lamp: a warm narrow beam from the forehead along the view
	const bool bLampWorn = Hero && Inv->IsWorn(HeadLampId);
	// (not a letter typed into a text box: a pet's name, the dev panel's search)
	if (bLampWorn && bFree && PC->WasInputKeyJustPressed(EKeys::L) && !TypingInTextBox())
	{
		bLampOn = !bLampOn;
	}
	if (bLampWorn && (!Lamp || Lamp->GetOwner() != Hero))
	{
		Lamp = NewObject<USpotLightComponent>(Hero, TEXT("HeadLamp"));
		Lamp->SetIntensityUnits(ELightUnits::Lumens);
		Lamp->SetIntensity(180.f);
		Lamp->SetUseTemperature(true);
		Lamp->SetTemperature(4300.f);
		Lamp->SetAttenuationRadius(2200.f);
		Lamp->SetInnerConeAngle(10.f);
		Lamp->SetOuterConeAngle(26.f);
		Lamp->SetSourceRadius(1.f);
		Lamp->SetCastShadows(true);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetupAttachment(Hero->GetRootComponent());
		Lamp->RegisterComponent();
	}
	if (Lamp)
	{
		const bool bOn = bLampWorn && bLampOn && Lamp->GetOwner() == Hero;
		Lamp->SetVisibility(bOn);
		if (bOn)
		{
			const FRotator R = Cam->GetCameraRotation();
			Lamp->SetWorldLocationAndRotation(Cam->GetCameraLocation() + R.RotateVector(FVector(8.f, 0.f, 9.f)), R);
		}
	}

	// the binoculars: held to the eyes while the right mouse button is down
	// (not while a cigarette is in the hand: its right button puts it out, ULyudSmoking)
	// (nor with the film camera at the eye: both turn the view's angle, ULyudPhoto; or a lookout's fixed viewer holds the same view up: HoldViewer)
	// (a press that one of them took, e.g. putting the cigarette out, stays theirs until it is let go: the binoculars want a fresh one;
	// the frame before counts too, as the hand may already be empty by the time this runs)
	const bool bHandRmb = ULyudSmoking::HasHand(this) || ULyudFishing::HasHand(this) || ULyudKiteFlying::HasHand(this);
	const bool bRmb = PC->IsInputKeyDown(EKeys::RightMouseButton);
	// "leave" (Esc, gamepad B, Android Back: LyudLeave) lowers held binoculars like everything else it closes; they stay down
	// until the button is let go and pressed again
	bRmbTaken = bRmb && (bRmbTaken || bHandRmb || bHadHandRmb || (Binoculars > 0.f && !Viewer.IsValid() && LyudLeave::Pressed(PC)));
	bHadHandRmb = bHandRmb;
	// (nor under a page or a scripted move that holds the walk without holding the screen: a city book read standing, a talk, a climb)
	// (and not with the hands on a bicycle's bars, a ladder's rungs or in the water: they hold the binoculars up; seated on a
	// bench, in a cabin or a boat they work)
	const bool bHandsFree = Hero && !Hero->IsHandTaken();
	const bool bLook = bFree && !PC->IsMoveInputIgnored() && !ULyudPhoto::IsUp(this) && (Viewer.IsValid() || (bHandsFree && Inv->IsWorn(BinocularsId) && ((bRmb && !bRmbTaken) || CVarBinoculars.GetValueOnGameThread() != 0)));
	const float Before = Binoculars;
	Binoculars = FMath::FInterpConstantTo(Binoculars, bLook ? 1.f : 0.f, DeltaTime, 3.5f);
	if (Binoculars > 0.f)
	{
		if (Before <= 0.f || NormalFov <= 0.f)
		{
			Cam->UnlockFOV();
			NormalFov = Cam->GetFOVAngle();
		}
		const float K = FMath::SmoothStep(0.f, 1.f, Binoculars);
		Cam->SetFOV(FMath::Lerp(NormalFov, NormalFov / BinocularsZoom, K));
	}
	else if (Before > 0.f)
	{
		Cam->UnlockFOV();
		NormalFov = 0.f;
	}
}

void ULyudGameScreen::UpdateHud()
{
	if (!Hud)
	{
		return;
	}
	const UWorld* World = GetWorld();
	const ULyudGameMenuSubsystem* Menu = World ? World->GetSubsystem<ULyudGameMenuSubsystem>() : nullptr;
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	const bool bShow = CVarHud.GetValueOnGameThread() != 0 && !IsOpen() && !(Menu && Menu->IsOpen()) && !(UI && UI->IsShopOpen());
	Hud->SetVisibility(bShow ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
}

void ULyudGameScreen::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (QuietFor > 0.f && (QuietFor -= DeltaTime) <= 0.f && !bAnnounced)
	{
		// a new game: name the quest it begins with, and what it asks first
		bAnnounced = true;
		if (const ULyudQuests* Q = ULyudQuests::Get(World); Q && !Q->ShownQuest().IsNone() && Hud)
		{
			Hud->NewQuestToast(ULyudQuests::QuestTitle(Q->ShownQuest()).ToString(), NextStepText(Q->ShownQuest()));
		}
	}
	// ...and, one at a time, the keys as they first help (a load's too: the ones its game has not shown yet)
	UpdateHints(PC, DeltaTime);

	// the keys: a section's key takes the diary out on it, turns to it, or (on it) puts the diary away
	ELyudScreenTab Want = Tab;
	bool bKey = false;
	// (the gamepad's View/Back button is the diary's Tab)
	if (PC->WasInputKeyJustPressed(EKeys::Tab) || PC->WasInputKeyJustPressed(EKeys::I) || PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Left)) { Want = ELyudScreenTab::Inventory; bKey = true; }
	else if (PC->WasInputKeyJustPressed(EKeys::J)) { Want = ELyudScreenTab::Journal; bKey = true; }
	else if (PC->WasInputKeyJustPressed(EKeys::M)) { Want = ELyudScreenTab::Map; bKey = true; }
	else if (PC->WasInputKeyJustPressed(EKeys::K)) { Want = ELyudScreenTab::Birds; bKey = true; }
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	if (IsOpen())
	{
		if (LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right) || (Menu && Menu->IsOpen()))
		{
			Close();
		}
		else if (bKey && Screen)
		{
			// the key of the section that is open shuts the diary; another one turns to its section
			const int32 To = Screen->SpreadFor(Want);
			const bool bHere = Screen->SpreadAt(Screen->CurrentSpread()).Section == Screen->SpreadAt(To).Section;
			// (also while it is still coming out, as Esc does: a second tap of the key put it away only once it was open)
			if (bHere && Phase < EPhase::FadeOut && !Screen->IsTurning())
			{
				Close();
			}
			else if (!bHere)
			{
				Open(Want);
			}
		}
		else if (Phase == EPhase::Reading && Screen && !Screen->IsTurning())
		{
			KeysOnDiary(PC);
		}
	}
	else if (bKey)
	{
		// the journal and the map open as a bird too; the inventory needs the hero's hands
		// (not while another system holds the walk: a seat's cutscene, a scripted move, a time jump, a naming box that is
		// being typed in; nor under a camera fade)
		const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		const APlayerCameraManager* FadeCam = PC->PlayerCameraManager.Get();
		const bool bFading = FadeCam && FadeCam->bEnableFading && FadeCam->FadeAmount > 0.01f;
		if (UI && UI->CanOpen(Want == ELyudScreenTab::Inventory) && !PC->IsMoveInputIgnored() && !bFading && !TypingInTextBox())
		{
			Open(Want);
		}
	}
	UpdateDiary(DeltaTime);

	// where the player is: places found, reach objectives, becoming a bird
	if (APawn* Pawn = PC->GetPawn())
	{
		const bool bBird = !Pawn->IsA<AHeroCharacter>();
		if (bBird && !bWasBird)
		{
			ULyudQuests::Notify(World, TEXT("bird"));
		}
		bWasBird = bBird;
		// the first few steps on foot (the game starts standing in the club; sitting down hides the hero)
		if (!bWalked && !Pawn->IsHidden())
		{
			if (!bWalkFromSet)
			{
				WalkFrom = Pawn->GetActorLocation();
				bWalkFromSet = true;
			}
			else if (FVector::Dist2D(WalkFrom, Pawn->GetActorLocation()) > 250.f)
			{
				bWalked = true;
				ULyudQuests::Notify(World, TEXT("walk"));
			}
		}
		if ((PlaceTimer -= DeltaTime) <= 0.f)
		{
			PlaceTimer = 0.25f;
			if (ULyudQuests* Q = ULyudQuests::Get(World))
			{
				Q->UpdatePosition(World, Pawn->GetActorLocation(), !bBird);
			}
		}
	}
	UpdateWear(DeltaTime);
	UpdateHud();
}

void ULyudGameScreen::TurnBy(int32 N)
{
	if (Screen && Phase == EPhase::Reading)
	{
		Screen->TurnTo(FMath::Clamp(Screen->CurrentSpread() + N, 0, Screen->NumSpreads() - 1));
	}
}

bool ULyudGameScreen::KeysOnDiary(APlayerController* PC)
{
	// the mouse moved: its hover marks take over from the keys' cursor
	float MouseX = 0.f, MouseY = 0.f;
	if (PC->GetMousePosition(MouseX, MouseY))
	{
		const FVector2D MouseNow(MouseX, MouseY);
		if (bDiaryMouseSeen && FVector2D::DistSquared(MouseNow, DiaryMouse) > 9.0)
		{
			Screen->PadHide();
		}
		DiaryMouse = MouseNow;
		bDiaryMouseSeen = true;
	}
	auto Pressed = [PC](std::initializer_list<FKey> Keys)
	{
		for (const FKey& K : Keys)
		{
			if (PC->WasInputKeyJustPressed(K))
			{
				return true;
			}
		}
		return false;
	};
	const bool bOnMap = Screen->SpreadAt(Screen->CurrentSpread()).Section == LyudDiary::ESection::Map;
	// a page forward or back: A / D, PgUp / PgDn, the shoulders always; the arrows and the d-pad move the cursor on the
	// page once it shows (up, down, Enter or the pad's A show it) and turn the page where there is nothing more that way
	// (on the map the left stick moves the map, not the cursor)
	int32 Turn = Pressed({ EKeys::D, EKeys::PageDown, EKeys::Gamepad_RightShoulder }) ? 1
		: Pressed({ EKeys::A, EKeys::PageUp, EKeys::Gamepad_LeftShoulder }) ? -1 : 0;
	const bool bSideNext = Pressed({ EKeys::Right, EKeys::Gamepad_DPad_Right }) || (!bOnMap && Pressed({ EKeys::Gamepad_LeftStick_Right }));
	const bool bSidePrev = Pressed({ EKeys::Left, EKeys::Gamepad_DPad_Left }) || (!bOnMap && Pressed({ EKeys::Gamepad_LeftStick_Left }));
	if (!Turn && (bSideNext || bSidePrev) && !(Screen->PadShown() && Screen->PadMove(bSideNext ? 1 : -1, 0)))
	{
		Turn = bSideNext ? 1 : -1;
	}
	if (Turn != 0)
	{
		const int32 To = Screen->CurrentSpread() + Turn;
		if (Screen->TurnTo(To))
		{
			const LyudDiary::ESection S = Screen->SpreadAt(To).Section;
			Tab = S == LyudDiary::ESection::Things ? ELyudScreenTab::Inventory : S == LyudDiary::ESection::Quests ? ELyudScreenTab::Journal
				: S == LyudDiary::ESection::Diary ? ELyudScreenTab::Diary : S == LyudDiary::ESection::Birds ? ELyudScreenTab::Birds : ELyudScreenTab::Map;
		}
		return true;
	}
	const bool bDown = Pressed({ EKeys::Down, EKeys::Gamepad_DPad_Down }) || (!bOnMap && Pressed({ EKeys::Gamepad_LeftStick_Down }));
	const bool bUp = Pressed({ EKeys::Up, EKeys::Gamepad_DPad_Up }) || (!bOnMap && Pressed({ EKeys::Gamepad_LeftStick_Up }));
	if (bDown || bUp)
	{
		Screen->PadMove(0, bDown ? 1 : -1);
		return true;
	}
	if (Pressed({ EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom }))
	{
		Screen->PadUse();
		return true;
	}
	if (Pressed({ EKeys::C, EKeys::Gamepad_FaceButton_Top }) && bOnMap)
	{
		Screen->CenterMapOnPlayer();
		return true;
	}
	if (bOnMap)
	{
		// the left stick moves the map, the triggers zoom it (right in, left out)
		FVector2D Stick(PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX), PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY));
		const float ZoomIn = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) - PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
		const double Tilt = Stick.Size();
		if (Tilt > 0.2 || FMath::Abs(ZoomIn) > 0.1f)
		{
			// past the dead zone, eased in (small tilts move it slowly)
			Stick = Tilt > 0.2 ? Stick / Tilt * FMath::Square((FMath::Min(Tilt, 1.0) - 0.2) / 0.8) : FVector2D::ZeroVector;
			const float Dt = PC->GetWorld() ? PC->GetWorld()->GetDeltaSeconds() : 1.f / 60.f;
			Screen->PadMap(Stick, FMath::Abs(ZoomIn) > 0.1f ? ZoomIn : 0.f, Dt);
			return true;
		}
	}
	return false;
}

// --- dev commands for headless checks ---
static FAutoConsoleCommandWithWorldAndArgs GScreenTurn(TEXT("Screen.Turn"), TEXT("Screen.Turn [n]: turns the open diary n spreads on (back if negative)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudGameScreen* S = ULyudGameScreen::Get(World))
		{
			S->TurnBy(Args.Num() ? FCString::Atoi(*Args[0]) : 1);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GScreenOpen(TEXT("Screen.Open"), TEXT("Screen.Open inventory|journal|map|diary|birds|none [place]: takes the diary out on a section (map: centred on a place), or puts it away"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudGameScreen* S = ULyudGameScreen::Get(World);
		if (!S)
		{
			return;
		}
		const FString Page = Args.Num() ? Args[0] : TEXT("inventory");
		if (Page == TEXT("none"))
		{
			S->Close();
		}
		else if (Page == TEXT("map") && Args.Num() > 1)
		{
			S->ShowOnMap(*Args[1]);
		}
		else
		{
			S->Open(Page == TEXT("map") ? ELyudScreenTab::Map : Page == TEXT("journal") ? ELyudScreenTab::Journal : Page == TEXT("diary") ? ELyudScreenTab::Diary
				: Page == TEXT("birds") ? ELyudScreenTab::Birds : ELyudScreenTab::Inventory);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GScreenToast(TEXT("Screen.Toast"), TEXT("Screen.Toast <key>: shows a string key's text as a HUD note"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudGameScreen* S = ULyudGameScreen::Get(World); S && Args.Num())
		{
			S->Toast(LyudText::Get(Args[0]), false);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GWear(TEXT("Inventory.Wear"), TEXT("Inventory.Wear <item id> [n]: gives n (default 1) and puts it on; Inventory.Wear -<slot number> takes a slot off"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudInventory* Inv = ULyudInventory::Get(World);
		if (!Inv || !Args.Num())
		{
			return;
		}
		if (Args[0].StartsWith(TEXT("-")))
		{
			Inv->TakeOff(static_cast<ELyudEquipSlot>(FCString::Atoi(*Args[0].Mid(1))));
			return;
		}
		if (Inv->Count(*Args[0]) < 1)
		{
			Inv->Add(*Args[0], Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1);
		}
		Inv->Wear(*Args[0]);
	}));

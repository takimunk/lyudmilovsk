#include "Photo/LyudPhoto.h"
#include "UI/LyudUIStyle.h"
#include "UI/SLyudFade.h"
#include "LyudPlayer.h"

#include "Animals/AnimalLife.h"
#include "Async/Async.h"
#include "Audio/LyudSoundscape.h"
#include "Birds/BirdBook.h"
#include "Birds/BirdLife.h"
#include "Birds/BirdSpecies.h"
#include "Camera/PlayerCameraManager.h"
#include "City/LyudCityThings.h"
#include "City/LyudFunfair.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dev/LyudDev.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Festival/LyudFestival.h"
#include "Fishing/LyudFishing.h"
#include "Food/LyudHandUse.h"
#include "GameFramework/PlayerController.h"
#include "Hand/LyudHeldProp.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kite/LyudKite.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "NpcDialogue.h"
#include "People/PeopleLife.h"
#include "Photo/PhotoContestModel.h"
#include "Photo/PhotoFeelModel.h"
#include "Photo/PhotoModel.h"
#include "Plants/GameCalendar.h"
#include "Rendering/DrawElements.h"
#include "Sky/LyudRareSky.h"
#include "Sky/LyudSky.h"
#include "Sky/LyudSunset.h"
#include "Sea/LyudSea.h"
#include "Sea/LyudSwim.h"
#include "Styling/CoreStyle.h"
#include "Tasks/Task.h"
#include "TimerManager.h"
#include "TextureResource.h"
#include "UI/LyudDiaryStyle.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIText.h"
#include "Weather/LyudWeather.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/LyudFonts.h"
#include "UI/LyudLeaveKey.h"

const FName ULyudPhoto::CameraId(TEXT("camera"));
const FName ULyudPhoto::FilmId(TEXT("photo_film"));

namespace LyudPhotoDetail
{
	/** The print: a 3:2 frame, small enough to capture and keep by the hundred. */
	constexpr int32 PrintW = 720, PrintH = 480;
	/** The view's angle with the camera at the eye (the frame lines sit inside it), degrees. */
	constexpr float RaisedFov = 48.f;
	constexpr float RaiseSpeed = 4.f;
	/** How long the finder stays dark after the shutter, seconds. */
	constexpr float ShutterSeconds = 0.35f;
	/** From the shutter to the next frame wound on: the finder opens again, then the thumb's stroke of the lever. */
	constexpr float WindSeconds = 0.7f;
	/** Subjects further than this are dots on a 50 mm frame, cm. */
	constexpr float BirdReach = 2500.f, AnimalReach = 3000.f, PersonReach = 1500.f;
	/** A bird fills the same share of the frame at a distance that grows with its wings: BirdReach holds for a
	 * BirdReachSpanCm bird (a pigeon) and smaller; an eagle or a swan still reads as a bird up to BirdReachMaxScale times as far. */
	constexpr float BirdReachSpanCm = 60.f, BirdReachMaxScale = 4.f;

	float BirdReachFor(FName SpeciesId)
	{
		const FBirdSpecies* PhotoBirdRow = UBirdSpeciesLibrary::Find(SpeciesId);
		const float PhotoBirdScale = PhotoBirdRow ? FMath::Clamp(PhotoBirdRow->WingspanCm / BirdReachSpanCm, 1.f, BirdReachMaxScale) : 1.f;
		return BirdReach * PhotoBirdScale;
	}
	/** People this near know they are being photographed. */
	constexpr float PoseReach = 800.f;
	/** The weekend fair's sights (ALyudFunfair::PhotoSights) further than this are lost in the frame, cm. */
	constexpr float FairReach = 12000.f;
	/** The fair's photo board (docs/weekend_fair.md "Photographs"): its holes' middles along its Y (CityKitFair's BoardHoleY;
	 *  they are 1.62 m up), where the hero stands behind it (his capsule clear of the board's collision), where the
	 *  passer-by's lens is before it and what it aims at, cm in the board's frame; when the head is shown and when the
	 *  passer-by takes, seconds (the hero's move behind the board is drawn first). */
	constexpr float BoardHoleY = 45.f, BoardBehind = 44.f;
	const FVector BoardLens(550.0, 0.0, 150.0), BoardAim(0.0, 0.0, 135.0);
	constexpr float BoardShowHead = 0.5f, BoardShutter = 0.12f;

	/** The weekend fair's actor, when it is in this world. */
	const ALyudFunfair* FunfairOf(const UObject* WorldContext)
	{
		const ULyudFunfairSubsystem* Funfair = ULyudFunfairSubsystem::Get(WorldContext);
		return Funfair ? Funfair->Fair() : nullptr;
	}
	constexpr int32 AlbumPerPage = 4;

	const TCHAR* RegimeTag(ELyudWeatherRegime Regime)
	{
		switch (Regime)
		{
		case ELyudWeatherRegime::High: return TEXT("high");
		case ELyudWeatherRegime::WarmFront: return TEXT("warm_front");
		case ELyudWeatherRegime::WarmSector: return TEXT("warm_sector");
		case ELyudWeatherRegime::ColdFront: return TEXT("cold_front");
		case ELyudWeatherRegime::Showery: return TEXT("showery");
		case ELyudWeatherRegime::Occluded: return TEXT("occluded");
		case ELyudWeatherRegime::ArcticHigh: return TEXT("arctic_high");
		default: return TEXT("thundery_low");
		}
	}

	std::string Utf8(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	FString Wide(const std::string& Text)
	{
		return FString(UTF8_TO_TCHAR(Text.c_str()));
	}

	/** The finder: the world dimmed round the bright frame lines, the frame's corners, the dark of the shutter. */
	class SLyudViewfinder : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLyudViewfinder) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, ULyudPhoto* InOwner)
		{
			Owner = InOwner;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16, 16); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const ULyudPhoto* Photo = Owner.Get();
			if (!Photo || Photo->RaiseAmount() <= 0.02f)
			{
				return Layer;
			}
			const float K = FMath::SmoothStep(0.f, 1.f, Photo->RaiseAmount());
			const FVector2f Size(Geo.GetLocalSize());
			const float FrameH = Size.Y * ULyudPhoto::FrameHeightShare;
			const float FrameW = FMath::Min(FrameH * 1.5f, Size.X * 0.94f);
			const FVector2f A((Size.X - FrameW) * 0.5f, (Size.Y - FrameH) * 0.5f);
			const FVector2f B(A.X + FrameW, A.Y + FrameH);
			// Looked up per paint, not cached in a static: FCoreStyle::SetStyle / a style reset can replace the set and free its brushes.
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const FLinearColor Dim(0.f, 0.f, 0.f, 0.62f * K);
			auto Box = [&](const FVector2f& At, const FVector2f& BoxSize, const FLinearColor& Color, int32 OnLayer)
			{
				if (BoxSize.X > 0.f && BoxSize.Y > 0.f)
				{
					FSlateDrawElement::MakeBox(Out, OnLayer, Geo.ToPaintGeometry(BoxSize, FSlateLayoutTransform(At)), White, ESlateDrawEffect::None, Color);
				}
			};
			// the finder's own body round the window
			Box(FVector2f(0.f, 0.f), FVector2f(Size.X, A.Y), Dim, Layer);
			Box(FVector2f(0.f, B.Y), FVector2f(Size.X, Size.Y - B.Y), Dim, Layer);
			Box(FVector2f(0.f, A.Y), FVector2f(A.X, FrameH), Dim, Layer);
			Box(FVector2f(B.X, A.Y), FVector2f(Size.X - B.X, FrameH), Dim, Layer);
			// the bright frame lines: four corners and the rangefinder's patch in the middle
			const FLinearColor Line(1.f, 0.96f, 0.78f, 0.9f * K);
			const float Arm = FrameH * 0.09f;
			const float Thick = 2.f;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const bool bRight = (Corner & 1) != 0, bLow = (Corner & 2) != 0;
				const FVector2f P(bRight ? B.X : A.X, bLow ? B.Y : A.Y);
				Box(FVector2f(bRight ? P.X - Arm : P.X, bLow ? P.Y - Thick : P.Y), FVector2f(Arm, Thick), Line, Layer + 1);
				Box(FVector2f(bRight ? P.X - Thick : P.X, bLow ? P.Y - Arm : P.Y), FVector2f(Thick, Arm), Line, Layer + 1);
			}
			const FVector2f Mid = Size * 0.5f;
			const float Patch = FrameH * 0.05f;
			Box(FVector2f(Mid.X - Patch, Mid.Y - Patch * 0.6f), FVector2f(Patch * 2.f, Patch * 1.2f), FLinearColor(1.f, 0.9f, 0.55f, 0.16f * K), Layer + 1);
			// the slow shutter: the window goes dark and opens again
			if (Photo->ShutterDark() > 0.f)
			{
				Box(A, FVector2f(FrameW, FrameH), FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(Photo->ShutterDark() * 1.6f, 0.f, 1.f)), Layer + 2);
			}
			return Layer + 3;
		}

	private:
		TWeakObjectPtr<ULyudPhoto> Owner;
	};

	/** One page of the album: its prints' brushes live as long as the page is on the screen. */
	class SLyudAlbumPage : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLyudAlbumPage) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, const TSharedRef<SWidget>& Content, TArray<TSharedPtr<FSlateBrush>> InBrushes)
		{
			Brushes = MoveTemp(InBrushes);
			ChildSlot[Content];
		}

	private:
		TArray<TSharedPtr<FSlateBrush>> Brushes;
	};

	FAutoConsoleCommandWithWorldAndArgs GPhotoRaise(TEXT("lyud.Photo.Raise"), TEXT("0 | 1: the camera down or at the eye."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				Photo->SetRaised(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoShoot(TEXT("lyud.Photo.Shoot"), TEXT("Fires the shutter (the camera must be at the eye)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				const bool bShot = Photo->Shoot();
				UE_LOG(LogTemp, Display, TEXT("PHOTO shoot %s, %d frames left"), bShot ? TEXT("ok") : TEXT("refused"), Photo->FramesLeft());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoDevelop(TEXT("lyud.Photo.Develop"), TEXT("Every film becomes prints now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				Photo->DevelopAllNow();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoAlbum(TEXT("lyud.Photo.Album"), TEXT("Opens or closes the album."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				Photo->ToggleAlbum();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoState(TEXT("lyud.Photo.State"), TEXT("Logs the films, the prints and the stamps."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				const PhotoModel::FState& S = Photo->State();
				UE_LOG(LogTemp, Display, TEXT("PHOTO state: %d rolls, %d frames left, %d exposed, %d at the studio, %d prints, %d stamps"),
					(int32)S.Rolls().size(), S.FramesLeft(), S.Exposed(), S.AtStudio(), (int32)S.Album().size(), (int32)S.Stamps().size());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoContest(TEXT("lyud.Photo.Contest"), TEXT("The photo club's contest box: the result, or the album to pick a print from."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				Photo->UseContest();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GPhotoWall(TEXT("lyud.Photo.Wall"), TEXT("The photo club's wall of winners."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(World))
			{
				Photo->ShowWall();
			}
		}));

	// developer mode (docs/dev_mode.md)
	LyudDev::FAutoAction GDevGive(TEXT("photo.give"), TEXT("photo"), TEXT("dev.action.photo.give"),
		[](UWorld* W)
		{
			if (ULyudInventory* Inv = ULyudInventory::Get(W))
			{
				if (Inv->Count(ULyudPhoto::CameraId) == 0)
				{
					Inv->Add(ULyudPhoto::CameraId);
				}
				Inv->Add(ULyudPhoto::FilmId, 3);
				Inv->Earn(200);
			}
		});
	LyudDev::FAutoAction GDevDevelop(TEXT("photo.develop"), TEXT("photo"), TEXT("dev.action.photo.develop"),
		[](UWorld* W)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(W))
			{
				Photo->DevelopAllNow();
			}
		});
	LyudDev::FAutoAction GDevContest(TEXT("photo.contest"), TEXT("photo"), TEXT("dev.action.photo.contest"),
		[](UWorld* W)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(W))
			{
				Photo->UseContest();
			}
		});
	LyudDev::FAutoAction GDevWall(TEXT("photo.wall"), TEXT("photo"), TEXT("dev.action.photo.wall"),
		[](UWorld* W)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(W))
			{
				Photo->ShowWall();
			}
		});
	LyudDev::FAutoAction GDevAlbum(TEXT("photo.album"), TEXT("photo"), TEXT("dev.action.photo.album"),
		[](UWorld* W)
		{
			if (ULyudPhoto* Photo = ULyudPhoto::Get(W))
			{
				Photo->ToggleAlbum();
			}
		});
}

ULyudPhoto::ULyudPhoto()
{
}

ULyudPhoto::~ULyudPhoto()
{
}

ULyudPhoto* ULyudPhoto::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine && WorldContext ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudPhoto>() : nullptr;
}

bool ULyudPhoto::IsUp(const UObject* WorldContext)
{
	const ULyudPhoto* Photo = Get(WorldContext);
	return Photo && (Photo->bRaised || Photo->Raise > 0.f);
}

void ULyudPhoto::DropCamera()
{
	bRaised = false;
	ReleaseCamera();
	if (Raise > 0.f)
	{
		Raise = 0.f;
		Dark = 0.f;
		APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->UnlockFOV();
		}
		NormalFov = 0.f;
	}
}

PhotoModel::FState& ULyudPhoto::State()
{
	if (!Model.IsValid())
	{
		Model = MakePimpl<PhotoModel::FState>();
	}
	return *Model;
}

PhotoContest::FState& ULyudPhoto::Contest()
{
	if (!ContestModel.IsValid())
	{
		ContestModel = MakePimpl<PhotoContest::FState>();
	}
	return *ContestModel;
}

void ULyudPhoto::Today(int32& Year, int32& Month, int32& Day) const
{
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	Year = Now.GetYear();
	Month = Now.GetMonth();
	Day = Now.GetDay();
}

bool ULyudPhoto::ContestNews(const UObject* WorldContext, int32 Year, int32 Month, int32& OutPlace, FString& OutShotPlace)
{
	ULyudPhoto* Photo = Get(WorldContext);
	const PhotoContest::FEntry* Entry = Photo ? Photo->Contest().Find(PhotoContest::ContestOf(Year, Month)) : nullptr;
	if (!Entry)
	{
		return false;
	}
	OutPlace = PhotoContest::PlaceOf(Entry->Contest, Entry->Score);
	OutShotPlace = LyudPhotoDetail::Wide(Entry->Place);
	return true;
}

void ULyudPhoto::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	State();
	// the ring rests at infinity
	FocusIndex = PhotoModel::FocusStops() - 1;
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Photo"), this);
		Saves->OnNewGame.AddUObject(this, &ULyudPhoto::StartOver);
	}
	if (ULyudCityThings* Things = ULyudCityThings::Get(&InWorld))
	{
		// the studio's counter and the darkrooms are city acts that hand over to us
		Things->OnOpen.AddWeakLambda(this, [this](FName Screen, int32)
		{
			if (Screen == TEXT("photo_lab"))
			{
				UseStudio();
			}
			else if (Screen == TEXT("photo_darkroom"))
			{
				StartDarkroom();
			}
			else if (Screen == TEXT("photo_contest"))
			{
				UseContest();
			}
			else if (Screen == TEXT("photo_wall"))
			{
				ShowWall();
			}
			else if (Screen == TEXT("photo_pose"))
			{
				PoseAtBoard();
			}
		});
	}
}

void ULyudPhoto::Deinitialize()
{
	if (GEngine && GEngine->GameViewport)
	{
		for (const TSharedPtr<SWidget>& W : { Finder, Album })
		{
			if (W.IsValid())
			{
				GEngine->GameViewport->RemoveViewportWidgetContent(W.ToSharedRef());
			}
		}
	}
	ReleaseCamera();
	if (CameraHands.IsValid())
	{
		CameraHands->Destroy(GetWorld(), this);
	}
	Finder.Reset();
	Album.Reset();
	PagePrints.Reset();
	if (Capture)
	{
		Capture->DestroyComponent();
		Capture = nullptr;
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		// the save subsystem outlives the level: no hook into a world that is gone
		Saves->OnNewGame.RemoveAll(this);
	}
	Super::Deinitialize();
}

void ULyudPhoto::StartOver()
{
	State() = PhotoModel::FState();
	Contest() = PhotoContest::FState();
	// a new life gets a folder of its own; the old pictures stay on the disk with their save
	GameId.Reset();
	DropCamera();
	WindLeft = 0.f;
	if (Album.IsValid())
	{
		CloseAlbum();
	}
	if (Bath >= 0)
	{
		LockHero(false);
	}
	Bath = -1;
	DryingLeft = 0.f;
	FreeTray();
}

void ULyudPhoto::OnGameSaving_Implementation()
{
	Saved = LyudPhotoDetail::Wide(State().Save());
	SavedContest = LyudPhotoDetail::Wide(Contest().Save());
}

void ULyudPhoto::OnGameLoaded_Implementation()
{
	// a game loaded over the camera at the eye, the album or a bath (the pause menu's load): the loaded game starts with
	// the camera down and the view's angle its own, no page up, no darkroom running on a film that may not be in it
	DropCamera();
	WindLeft = 0.f;
	if (Album.IsValid())
	{
		CloseAlbum();
	}
	if (Bath >= 0)
	{
		Bath = -1;
		DryingLeft = 0.f;
		FreeTray();
		LockHero(false);
	}
	PhotoModel::FState Loaded;
	if (!Saved.IsEmpty() && Loaded.Restore(LyudPhotoDetail::Utf8(Saved)))
	{
		State() = Loaded;
	}
	else
	{
		State() = PhotoModel::FState();
	}
	PhotoContest::FState Entered;
	if (SavedContest.IsEmpty() || !Entered.Restore(LyudPhotoDetail::Utf8(SavedContest)))
	{
		Entered = PhotoContest::FState();
	}
	Contest() = Entered;
}

double ULyudPhoto::NowHours() const
{
	const UWorld* World = GetWorld();
	const UGameCalendar* Calendar = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
	const FDateTime Start = Calendar ? Calendar->StartDate : FDateTime(2026, 10, 20, 16, 0, 0);
	return (UGameCalendar::NowIn(World) - Start.GetDate()).GetTotalHours();
}

FString ULyudPhoto::PhotoDir() const
{
	return FPaths::ProjectSavedDir() / TEXT("Photos") / (GameId.IsEmpty() ? FString(TEXT("game")) : GameId);
}

FString ULyudPhoto::PhotoFile(int32 Roll, int32 Frame) const
{
	return PhotoDir() / FString::Printf(TEXT("film%03d_%02d.jpg"), Roll, Frame);
}

UTexture2D* ULyudPhoto::LoadPrint(int32 Roll, int32 Frame)
{
	for (const PhotoModel::FShot* Shot : State().Album())
	{
		if (Shot->Roll == Roll && Shot->Frame == Frame)
		{
			const FString File = PhotoFile(Roll, Frame);
			return FPaths::FileExists(File) ? FImageUtils::ImportFileAsTexture2D(File) : nullptr;
		}
	}
	return nullptr;
}

void ULyudPhoto::NewestPrints(int32 Max, TArray<FIntPoint>& Out)
{
	const std::vector<const PhotoModel::FShot*> All = State().Album();
	for (size_t I = All.size(); I > 0 && Out.Num() < Max; --I)
	{
		Out.Add(FIntPoint(All[I - 1]->Roll, All[I - 1]->Frame));
	}
}

float ULyudPhoto::FocusDistance() const
{
	return PhotoModel::FocusStop(FocusIndex);
}

int32 ULyudPhoto::FramesLeft() const
{
	return Model.IsValid() ? Model->FramesLeft() : 0;
}

bool ULyudPhoto::HasFilm() const
{
	return Model.IsValid() && Model->HasFilm();
}

float ULyudPhoto::DarkroomIdeal() const
{
	return Bath >= 0 ? PhotoModel::BathIdeal(Bath) : 0.f;
}

float ULyudPhoto::TrayDensityNow() const
{
	return Bath < 0 ? 0.f : PhotoModel::TrayDensity(Bath == 0 ? BathSeconds : BathTimes[0]);
}

const FSlateBrush* ULyudPhoto::TrayImage() const
{
	return TrayPrint && TrayBrush.IsValid() ? TrayBrush.Get() : nullptr;
}

float ULyudPhoto::TrayQuality() const
{
	// the baths still to come count as good ones: the tone shows what has gone wrong so far
	float Times[PhotoModel::Baths];
	for (int32 I = 0; I < PhotoModel::Baths; ++I)
	{
		Times[I] = I < Bath ? BathTimes[I] : PhotoModel::BathIdeal(I);
	}
	return PhotoModel::DarkroomQuality(Times);
}

void ULyudPhoto::Say(const TCHAR* Key, const TArray<FStringFormatArg>& Args)
{
	if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
	{
		Screen->Toast(LyudText::Get(Key, Args));
	}
	UE_LOG(LogTemp, Display, TEXT("PHOTO %s"), Key);
}

void ULyudPhoto::LockHero(bool bLock)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || bLocked == bLock)
	{
		return;
	}
	bLocked = bLock;
	PC->SetIgnoreLookInput(bLock);
	PC->SetIgnoreMoveInput(bLock);
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		// the other screens and prompts stand back while ours is up
		UI->SetExternalScreen(bLock ? this : nullptr);
	}
}

namespace LyudPhotoDetail
{
	/** What a finder line last showed, so the per-frame Text_Lambda formats only when it changes. */
	struct FFinderTextCache
	{
		bool bValid = false;
		int32 FocusKey = 0;
		int32 FilmKey = 0;
		FString Lang;
		FText Text;
	};
}

void ULyudPhoto::EnsureOverlay()
{
	if (Finder.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	TWeakObjectPtr<ULyudPhoto> Self(this);
	const FSlateFontInfo Font = LyudUI::Font(15);
	Finder = SNew(SOverlay)
		.Visibility_Lambda([Self] { return Self.IsValid() && (Self->RaiseAmount() > 0.02f || Self->InDarkroom()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		+ SOverlay::Slot()
		[
			SNew(LyudPhotoDetail::SLyudViewfinder, this)
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, 0, 34))
		[
			// the focus ring and the frame counter, read off the top of the camera
			SNew(STextBlock)
			.Font(Font)
			.ColorAndOpacity(FLinearColor(1.f, 0.96f, 0.8f))
			.ShadowOffset(FVector2D(1, 1))
			.ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.7f))
			.Visibility_Lambda([Self] { return Self.IsValid() && Self->RaiseAmount() > 0.5f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.Text_Lambda([Self, Cache = MakeShared<LyudPhotoDetail::FFinderTextCache>()]
			{
				if (!Self.IsValid())
				{
					return FText::GetEmpty();
				}
				// read every frame while the camera is up: format only when what it shows changes
				const float Focus = Self->FocusDistance();
				const int32 FocusKey = Focus > 1.e6f ? MAX_int32 : Focus < 10.f ? FMath::RoundToInt(Focus * 10.f) : 1000000 + FMath::RoundToInt(Focus);
				const int32 FilmKey = Self->HasFilm() ? Self->FramesLeft() : -1;
				const FString& Lang = LyudText::Language();
				if (Cache->bValid && Cache->FocusKey == FocusKey && Cache->FilmKey == FilmKey && Cache->Lang == Lang)
				{
					return Cache->Text;
				}
				const FText Ring = Focus > 1.e6f
					? LyudText::Get(TEXT("ui.photo.focus.inf"))
					: LyudText::Get(TEXT("ui.photo.focus.m"), { FStringFormatArg(Focus < 10.f ? FString::Printf(TEXT("%.1f"), Focus) : FString::Printf(TEXT("%.0f"), Focus)) });
				Cache->Text = !Self->HasFilm()
					? LyudText::Get(TEXT("ui.photo.finder.no_film"), { FStringFormatArg(Ring.ToString()) })
					: LyudText::Get(TEXT("ui.photo.finder"), { FStringFormatArg(Ring.ToString()),
						FStringFormatArg(PhotoModel::FramesPerFilm - Self->FramesLeft()), FStringFormatArg(PhotoModel::FramesPerFilm) });
				Cache->bValid = true;
				Cache->FocusKey = FocusKey;
				Cache->FilmKey = FilmKey;
				Cache->Lang = Lang;
				return Cache->Text;
			})
		]
		+ SOverlay::Slot()
		[
			// the darkroom: the red lamp over everything, the bath and its seconds
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			// the red lamp; on the drying line the plain light comes on
			.BorderBackgroundColor_Lambda([Self]
			{
				return FSlateColor(Self.IsValid() && Self->IsDrying() ? FLinearColor(0.1f, 0.09f, 0.08f, 0.86f) : FLinearColor(0.16f, 0.f, 0.f, 0.86f));
			})
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.Visibility_Lambda([Self] { return Self.IsValid() && Self->InDarkroom() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Font(LyudUI::Font(26, "Bold")).ColorAndOpacity(FLinearColor(1.f, 0.42f, 0.3f))
					.Text_Lambda([Self, Cache = MakeShared<LyudPhotoDetail::FFinderTextCache>()]
					{
						if (!Self.IsValid() || !Self->InDarkroom())
						{
							return FText::GetEmpty();
						}
						// The bath changes a few times a session: build its key and look it up only when it (or the language) does.
						const int32 Bath = Self->DarkroomBath();
						const FString& Lang = LyudText::Language();
						if (!Cache->bValid || Cache->FocusKey != Bath || Cache->Lang != Lang)
						{
							Cache->Text = LyudText::Get(FString::Printf(TEXT("ui.photo.dark.bath.%d"), Bath));
							Cache->bValid = true;
							Cache->FocusKey = Bath;
							Cache->Lang = Lang;
						}
						return Cache->Text;
					})
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 14, 0, 0)
				[
					// the tray: the paper under the red lamp, the frame coming up on it as the developer works (darker past
					// its time), held through the stop and the fixer; on the line it shows the film's real tone
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.Padding(FMargin(10.f))
					.BorderBackgroundColor_Lambda([Self]
					{
						const bool bLine = Self.IsValid() && Self->IsDrying();
						return FSlateColor(bLine ? FLinearColor(0.86f, 0.84f, 0.8f) : FLinearColor(0.72f, 0.34f, 0.3f));
					})
					[
						SNew(SBox).WidthOverride(360.f).HeightOverride(240.f)
						[
							SNew(SImage)
							.Image_Lambda([Self]() -> const FSlateBrush*
							{
								const FSlateBrush* Print = Self.IsValid() ? Self->TrayImage() : nullptr;
								return Print ? Print : FCoreStyle::Get().GetBrush("WhiteBrush");
							})
							.ColorAndOpacity_Lambda([Self]
							{
								if (!Self.IsValid())
								{
									return FSlateColor(FLinearColor::Transparent);
								}
								const float D = Self->TrayDensityNow();
								// a lost picture comes up as a grey sheet
								const float Grey = Self->TrayImage() ? 1.f : 0.45f;
								if (Self->IsDrying())
								{
									const float Tone = FMath::Lerp(0.5f, 1.f, FMath::Clamp(Self->TrayQuality(), 0.f, 1.f)) * Grey;
									return FSlateColor(FLinearColor(Tone, Tone, Tone, FMath::Clamp(D, 0.f, 1.f)));
								}
								const float Deep = (1.f - 0.6f * FMath::Clamp(D - 1.f, 0.f, 1.f)) * Grey;
								return FSlateColor(FLinearColor(1.f * Deep, 0.55f * Deep, 0.48f * Deep, FMath::Clamp(D, 0.f, 1.f)));
							})
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 14)
				[
					SNew(STextBlock).Font(LyudFonts::Get("Mono", 40)).ColorAndOpacity(FLinearColor(1.f, 0.55f, 0.42f))
					.Text_Lambda([Self, Cache = MakeShared<LyudPhotoDetail::FFinderTextCache>()]
					{
						if (!Self.IsValid() || !Self->InDarkroom() || Self->IsDrying())
						{
							return FText::GetEmpty();
						}
						const int32 SecondsKey = FMath::RoundToInt(Self->DarkroomSeconds() * 10.f);
						const int32 IdealKey = FMath::RoundToInt(Self->DarkroomIdeal());
						const FString& Lang = LyudText::Language();
						if (!Cache->bValid || Cache->FocusKey != SecondsKey || Cache->FilmKey != IdealKey || Cache->Lang != Lang)
						{
							Cache->Text = LyudText::Get(TEXT("ui.photo.dark.seconds"), { FStringFormatArg(FString::Printf(TEXT("%.1f"), Self->DarkroomSeconds())),
								FStringFormatArg(FString::Printf(TEXT("%.0f"), Self->DarkroomIdeal())) });
							Cache->bValid = true;
							Cache->FocusKey = SecondsKey;
							Cache->FilmKey = IdealKey;
							Cache->Lang = Lang;
						}
						return Cache->Text;
					})
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					// read as it is drawn (the overlay outlives a change of the language): looked up again only after a switch
					SNew(STextBlock).Font(Font).ColorAndOpacity(FLinearColor(1.f, 0.42f, 0.3f, 0.85f))
					.Text_Lambda([Self, Cache = MakeShared<LyudPhotoDetail::FFinderTextCache>()]
					{
						if (!Self.IsValid() || !Self->InDarkroom() || Self->IsDrying())
						{
							return FText::GetEmpty();
						}
						// each bath's own line, looked up again only when the bath or the language changes
						const int32 Bath = Self->DarkroomBath();
						const FString& Lang = LyudText::Language();
						if (!Cache->bValid || Cache->FocusKey != Bath || Cache->Lang != Lang)
						{
							Cache->Text = LyudText::Get(FString::Printf(TEXT("ui.photo.dark.hint.%d"), Bath));
							Cache->bValid = true;
							Cache->FocusKey = Bath;
							Cache->Lang = Lang;
						}
						return Cache->Text;
					})
				]
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(Finder.ToSharedRef(), 41);
}

void ULyudPhoto::SetRaised(bool bUp)
{
	if (bUp == bRaised)
	{
		return;
	}
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (bUp && !(Inv && Inv->Count(CameraId) > 0))
	{
		return;
	}
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	// (or the binoculars' view is still up without the button: a lookout's coin viewer holds it, ULyudGameScreen::HoldViewer,
	// or they are still coming down from the eyes. Raised over the viewer, the camera took its narrow view for the normal one:
	// lowered, the view zoomed in as it came down, and the viewer's view came back narrowed again by that much)
	const ULyudGameScreen* GlassScreen = ULyudGameScreen::Get(this);
	if (bUp && ((Player && Player->IsInputKeyDown(EKeys::RightMouseButton)) || (GlassScreen && GlassScreen->BinocularsAmount() > 0.f)))
	{
		// the binoculars are at the eyes: both would turn the view's angle and each take the other's for the normal one
		return;
	}
	bRaised = bUp;
	// the strap's buckle as it comes up to the eye and goes down to the chest (it was raised and lowered in silence)
	PlayPhotoSound(TEXT("sail_buckle"), bUp ? 0.25f : 0.18f);
	if (!bUp)
	{
		return;
	}
	EnsureOverlay();
	// a fresh film goes in by itself when the camera is empty
	if (Inv && !State().HasFilm() && Inv->Count(FilmId) > 0 && Inv->Remove(FilmId) && State().LoadFilm())
	{
		Say(TEXT("ui.photo.loaded"));
		// the film's carton opened and the cassette clicked in (it went in in silence)
		PlayPhotoSound(TEXT("pack_open"), 0.4f);
	}
}

float ULyudPhoto::CaptureFov(const APlayerController& PC) const
{
	// the frame lines take a part of the raised view's width: the film sees that part
	int32 W = 16, H = 9;
	PC.GetViewportSize(W, H);
	const float FrameW = FMath::Min(float(H) * FrameHeightShare * 1.5f, float(W) * 0.94f);
	const float Share = W > 0 ? FrameW / float(W) : 0.6f;
	const float Half = FMath::DegreesToRadians(LyudPhotoDetail::RaisedFov * 0.5f);
	return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(Half) * Share));
}

void ULyudPhoto::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = nullptr;
	AHeroCharacter* Hero = LyudPlayer::FirstHero(World, &PC);
	if (!PC)
	{
		return;
	}

	if (Album.IsValid() || Bath >= 0)
	{
		// (the camera was put down for these pages: its hands let go at once)
		ReleaseCamera();
	}
	if (Album.IsValid())
	{
		if (PC->WasInputKeyJustPressed(EKeys::P) || LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Q)
			|| PC->WasInputKeyJustPressed(EKeys::Tab))
		{
			// the album's cover shut (it opened and shut in silence while its leaves were heard)
			PlayPhotoSound(TEXT("diary_close"), 0.45f);
			CloseAlbum();
		}
		else
		{
			const int32 Step = (PC->WasInputKeyJustPressed(EKeys::D) || PC->WasInputKeyJustPressed(EKeys::Right) ? 1 : 0)
				- (PC->WasInputKeyJustPressed(EKeys::A) || PC->WasInputKeyJustPressed(EKeys::Left) ? 1 : 0);
			// the page's words are baked in when it is built: a change of the language builds it again
			const bool bLangChanged = AlbumLang != LyudText::Language();
			if (bLangChanged)
			{
				AlbumLang = LyudText::Language();
			}
			if (Step != 0 || bLangChanged)
			{
				// ShowAlbumPage holds the page to what there is
				const int32 PageWas = AlbumPage;
				AlbumPage = FMath::Max(0, AlbumPage + Step);
				ShowAlbumPage();
				// the album's leaf turns over (it changed in silence; not at either end, where nothing turns)
				if (Step != 0 && AlbumPage != PageWas)
				{
					PlayPhotoSound(TEXT("diary_page"), 0.6f);
				}
			}
			else if (AlbumMode == 1)
			{
				const FKey Digits[LyudPhotoDetail::AlbumPerPage] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
				for (int32 I = 0; I < LyudPhotoDetail::AlbumPerPage; ++I)
				{
					if (PC->WasInputKeyJustPressed(Digits[I]))
					{
						PickPrint(I);
						return;
					}
				}
			}
		}
		return;
	}

	if (Bath >= 0)
	{
		if (IsDrying())
		{
			// the print hangs on its line a moment, under the plain light, before the prints are given over (E or Esc hurries it)
			DryingLeft -= DeltaTime;
			if (DryingLeft <= 0.f || PC->WasInputKeyJustPressed(EKeys::E) || LyudLeave::Pressed(PC))
			{
				FinishDarkroom();
			}
			return;
		}
		// Esc or Tab: out of the darkroom with the film undeveloped (the screen is ours: it closes itself)
		if (LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Tab))
		{
			CancelDarkroom();
			return;
		}
		// the bath runs; E takes the film out (not the very press that began it)
		BathSeconds += DeltaTime;
		if (!bBathClicked && BathSeconds >= PhotoModel::BathIdeal(Bath))
		{
			// the darkroom timer's soft click at the bath's time (the picture in the tray says the same to a watching eye)
			bBathClicked = true;
			PlayPhotoSound(TEXT("jukebox_click"), 0.3f);
		}
		if (BathSeconds > 0.4f && PC->WasInputKeyJustPressed(EKeys::E))
		{
			BathTimes[Bath] = BathSeconds;
			BathSeconds = 0.f;
			bBathClicked = false;
			if (++Bath >= PhotoModel::Baths)
			{
				// out of the fixer and pegged on the line
				DryingLeft = 1.8f;
				PlayPhotoSound(TEXT("sail_cleat_snap"), 0.5f);
			}
			else
			{
				// lifted dripping and slid into the next bath
				PlayPhotoSound(TEXT("sail_wave_slap_small"), 0.3f);
			}
		}
		return;
	}

	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const bool bFree = Hero && !(UI && UI->IsOpen()) && !UGameplayStatics::IsGamePaused(World);
	// on a bicycle or leading one (the hands on the bars), on a ladder's rungs or in the water the camera stays down (asked only
	// while it is up or V goes); seated (a bench, a cabin, a boat) it works
	const bool bAskBody = Hero && (bRaised || PC->WasInputKeyJustPressed(EKeys::V));
	// a talk going on (E in front of somebody started one while the camera was up): it comes down for the talk, eased, and
	// V does not raise it over one (the narrowed view and the frame lines stayed over the whole conversation)
	const bool bBodyBusy = bAskBody && (Hero->IsHandTaken() || InTalk());
	if (!bFree || bBodyBusy)
	{
		// down for whatever took him (the strap's buckle heard as it goes down, as V lowers it)
		SetRaised(false);
	}
	else
	{
		if (PC->WasInputKeyJustPressed(EKeys::V))
		{
			SetRaised(!bRaised);
		}
		else if (bRaised && LyudLeave::Pressed(PC))
		{
			// "leave" (Esc, gamepad B, Android Back: LyudLeave) lowers the camera from the eye, as it closes everything else
			SetRaised(false);
		}
		// (not over a page that holds the keys: a letter, the allotment's or the kitchen's page)
		if (!bRaised && Raise <= 0.f && !PC->IsMoveInputIgnored() && PC->WasInputKeyJustPressed(EKeys::P))
		{
			ToggleAlbum();
			return;
		}
	}

	if (WindLeft > 0.f)
	{
		// the film wound on to the next frame: the lever's ratchet as the finder opens again (the shot was followed by
		// silence); wound whether or not the camera stays up
		WindLeft = FMath::Max(0.f, WindLeft - DeltaTime);
		if (!bWindHeard && WindLeft <= LyudPhotoDetail::WindSeconds - LyudPhotoDetail::ShutterSeconds)
		{
			bWindHeard = true;
			PlayPhotoSound(TEXT("reel_click"), 0.32f);
		}
	}
	const float Before = Raise;
	Raise = FMath::FInterpConstantTo(Raise, bRaised ? 1.f : 0.f, DeltaTime, LyudPhotoDetail::RaiseSpeed);
	HoldCamera(Hero);
	if (Raise <= 0.f && Before <= 0.f)
	{
		// the camera is down: nothing more to do
		return;
	}
	APlayerCameraManager* Cam = PC->PlayerCameraManager;
	if (Cam)
	{
		if (Raise > 0.f)
		{
			if (Before <= 0.f || NormalFov <= 0.f)
			{
				Cam->UnlockFOV();
				NormalFov = Cam->GetFOVAngle();
			}
			Cam->SetFOV(FMath::Lerp(NormalFov, LyudPhotoDetail::RaisedFov, FMath::SmoothStep(0.f, 1.f, Raise)));
		}
		else
		{
			Cam->UnlockFOV();
			NormalFov = 0.f;
		}
	}
	Dark = FMath::Max(0.f, Dark - DeltaTime / LyudPhotoDetail::ShutterSeconds);
	if (!bRaised || Raise < 0.9f)
	{
		return;
	}
	const int32 Ring = (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : 0) - (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : 0);
	if (Ring != 0)
	{
		const int32 FocusWas = FocusIndex;
		FocusIndex = FMath::Clamp(FocusIndex + Ring, 0, PhotoModel::FocusStops() - 1);
		// the focus ring's detent under the fingers
		if (FocusIndex != FocusWas)
		{
			PlayPhotoSound(TEXT("slide_click"), 0.3f);
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		Shoot();
	}
	else if (PC->WasInputKeyJustPressed(EKeys::R))
	{
		Rewind();
	}
}

void ULyudPhoto::HoldCamera(AHeroCharacter* Hero)
{
	// the right hand already has something on it (the rod, food or a cigarette riding on its bone would come up to the eye
	// with it), or it is on the bars or the rungs: the camera is raised without the hands
	const ULyudHandUse* InHand = ULyudHandUse::Get(this);
	// (or the kite's reel: its hold would be taken over by the camera's hands while the kite flies on from nothing)
	if (!Hero || Raise <= 0.f || Hero->IsHandTaken() || ULyudFishing::HasHand(this) || ULyudKiteFlying::HasHand(this) || (InHand && InHand->IsHolding()))
	{
		ReleaseCamera();
		return;
	}
	if (!CameraHands.IsValid())
	{
		// what the fingers close on: the body between the ends (blender/humans/props.py camera(): 13.6 x 8.3 x 4 cm)
		FReachShape Body;
		FReachPrim Box;
		Box.Kind = FReachPrim::EKind::Box;
		Box.Xf = FTransform(FVector(0.f, 0.15f, 0.f));
		Box.Extent = FVector(6.8f, 4.15f, 2.f);
		Body.Prims.Add(Box);
		CameraHands = MakePimpl<FLyudHeldProp>(TEXT("/Game/Characters/Humans/Props/SM_Prop_camera.SM_Prop_camera"), Body);
	}
	// from the chest up to just under the eye as the view narrows to the lens (at the eye it is out of the narrowed view):
	// its length across between the hands (+X to his left), the eyepiece toward his face (+Z), the top up (+Y); low down it
	// is tipped back toward the eyes as one looks down at a camera in the hands
	const float K = FMath::SmoothStep(0.f, 1.f, Raise);
	const FVector At = FMath::Lerp(FVector(30.f, 5.f, -30.f), FVector(17.f, 0.f, -8.5f), K);
	const FVector Face = FMath::Lerp(FVector(-0.7f, 0.f, 0.7f), FVector(-1.f, 0.f, 0.05f), K).GetSafeNormal();
	FLyudHeldPropPose Pose;
	Pose.Prop = FTransform(FRotationMatrix::MakeFromXZ(FVector(0.f, -1.f, 0.f), Face).ToQuat(), At);
	const FVector Left = Pose.Prop.GetUnitAxis(EAxis::X), Top = Pose.Prop.GetUnitAxis(EAxis::Y), Back = Pose.Prop.GetUnitAxis(EAxis::Z);
	// each hand flat on an end of the body, the fingers up round its front (the right index by the shutter button), the
	// thumbs behind: the right palm faces left into the camera, the left palm right
	Pose.Right.Pos = Pose.Prop.TransformPosition(FVector(-7.6f, -0.5f, 0.f));
	FLyudHeldProp::Square(Pose.Right, Top * 0.75f - Back * 0.65f, Left);
	Pose.Right.Curl = 0.8f;
	Pose.Right.BlendTime = 0.22f;
	Pose.Left.Pos = Pose.Prop.TransformPosition(FVector(7.6f, -0.8f, 0.f));
	FLyudHeldProp::Square(Pose.Left, Top * 0.6f - Back * 0.8f, -Left);
	// (enough to reach round the front: the left fingers now stop on the body, and at 0.6 the middle, ring and little ones
	// stopped short of it, ~1 cm off the front)
	Pose.Left.Curl = 0.85f;
	Pose.Left.BlendTime = 0.22f;
	CameraHands->Hold(Hero, Pose, this, EHeroHoldPriority::Grip);
}

bool ULyudPhoto::InTalk()
{
	const UWorld* World = GetWorld();
	if (!TalkDirector.IsValid())
	{
		// one director in the level: looked for only while the camera is asked about (raised, or V), then kept; a level
		// without one is looked at again only every few seconds
		if (!World || World->GetTimeSeconds() < TalkSearchAt)
		{
			return false;
		}
		TalkSearchAt = World->GetTimeSeconds() + 5.0;
		TActorIterator<ANpcTalkDirector> It(World);
		if (!It)
		{
			return false;
		}
		TalkDirector = *It;
	}
	return TalkDirector->IsTalking();
}

void ULyudPhoto::ReleaseCamera()
{
	if (CameraHands.IsValid())
	{
		CameraHands->Release(GetWorld(), this);
	}
}

void ULyudPhoto::PlayPhotoSound(FName Pool, float Volume)
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Sound && Pawn)
	{
		Sound->PlayEffect(Pool, Pawn->GetPawnViewLocation(), Volume);
	}
}

bool ULyudPhoto::Rewind()
{
	if (!State().Rewind())
	{
		Say(TEXT("ui.photo.rewind.nothing"));
		return false;
	}
	Say(TEXT("ui.photo.rewound"), { FStringFormatArg(State().Exposed()) });
	// the crank winds the film back into its cassette
	PlayPhotoSound(TEXT("reel_click"), 0.5f);
	// the next film, if the pocket has one
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (Inv && Inv->Count(FilmId) > 0 && Inv->Remove(FilmId) && State().LoadFilm())
	{
		// its carton opened and the cassette clicked in, once the crank has wound the old one back
		if (UWorld* World = GetWorld())
		{
			FTimerHandle Loaded;
			World->GetTimerManager().SetTimer(Loaded, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				PlayPhotoSound(TEXT("pack_open"), 0.4f);
			}), 0.8f, false);
		}
	}
	return true;
}

bool ULyudPhoto::Shoot()
{
	UWorld* World = GetWorld();
	APlayerController* PC = nullptr;
	AHeroCharacter* Hero = LyudPlayer::FirstHero(World, &PC);
	if (!Hero || !PC || !PC->PlayerCameraManager || !bRaised || Raise < 0.9f || Dark > 0.f || WindLeft > 0.f)
	{
		return false;
	}
	PhotoModel::FState& S = State();
	if (!S.HasFilm())
	{
		Say(TEXT("ui.photo.no_film"));
		return false;
	}
	if (S.FramesLeft() <= 0)
	{
		Say(TEXT("ui.photo.film_end"));
		return false;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator Look = PC->PlayerCameraManager->GetCameraRotation();
	PhotoModel::FShot Shot;
	Shot.Hours = NowHours();
	LookThrough(*Hero, Eye, Look, Shot);
	const float Sharp = Shot.Sharp;
	const int32 Subjects = (int32)Shot.Subjects.size();
	const int32 Frame = S.Shoot(MoveTemp(Shot));
	if (Frame <= 0 || S.Rolls().empty())
	{
		return false;
	}
	if (GameId.IsEmpty())
	{
		GameId = FGuid::NewGuid().ToString(EGuidFormats::Short);
	}
	TakePicture(Eye, Look, Sharp, PhotoFile(S.Rolls().back().Id, Frame));
	Dark = 1.f;
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("camera_flash"), Eye, 0.8f);
	}
	UE_LOG(LogTemp, Display, TEXT("PHOTO frame %d: sharp %.2f, %d subjects, %d left"), Frame, Sharp, Subjects, S.FramesLeft());
	if (S.FramesLeft() <= 0)
	{
		// the lever stops short at the film's end: nothing to wind
		Say(TEXT("ui.photo.film_end"));
	}
	else
	{
		WindLeft = LyudPhotoDetail::WindSeconds;
		bWindHeard = false;
	}
	return true;
}

void ULyudPhoto::PoseAtBoard()
{
	UWorld* World = GetWorld();
	APlayerController* PC = nullptr;
	AHeroCharacter* Hero = LyudPlayer::FirstHero(World, &PC);
	const ALyudFunfair* Fair = LyudPhotoDetail::FunfairOf(this);
	FTransform Board;
	// (held still already: a pose going on, E pressed again in the hole, or a page that holds the keys)
	if (!World || !Hero || !PC || !Fair || !Fair->PhotoBoard(Board) || Dark > 0.f || IsAlbumOpen() || InDarkroom() || PC->IsMoveInputIgnored())
	{
		return;
	}
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Inv || Inv->Count(CameraId) <= 0)
	{
		Say(TEXT("ui.photo.pose.no_camera"));
		return;
	}
	PhotoModel::FState& S = State();
	if (!S.HasFilm() && Inv->Count(FilmId) > 0 && Inv->Remove(FilmId) && S.LoadFilm())
	{
		Say(TEXT("ui.photo.loaded"));
	}
	if (!S.HasFilm())
	{
		Say(TEXT("ui.photo.no_film"));
		return;
	}
	if (S.FramesLeft() <= 0)
	{
		Say(TEXT("ui.photo.film_end"));
		return;
	}
	DropCamera();
	// behind the hole on his side of the board's middle, facing the lane: his face in it
	const float HoleY = Board.InverseTransformPosition(Hero->GetActorLocation()).Y < 0.0 ? -LyudPhotoDetail::BoardHoleY : LyudPhotoDetail::BoardHoleY;
	const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
	const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 96.f;
	const FRotator Face(0.f, float(Board.Rotator().Yaw), 0.f);
	const FVector InHole = Board.TransformPosition(FVector(-LyudPhotoDetail::BoardBehind, HoleY, HalfHeight + 2.f));
	Hero->SetActorLocationAndRotation(InHole, Face, false, nullptr, ETeleportType::TeleportPhysics);
	PC->SetControlRotation(Face);
	// the step behind the board under a short fade from black (he was carried there in one frame), and he holds still in the
	// hole until the passer-by's shutter has fallen (LyudPhotoFeel; he could walk off and still be "taken" in it)
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, LyudPhotoFeel::BoardFadeIn, FLinearColor::Black, false, false);
	}
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	Say(TEXT("ui.photo.pose.smile"));
	// the first-person view hides the hero's head: shown for the capture (drawn a frame first), hidden again after it
	TWeakObjectPtr<AHeroCharacter> WeakHero(Hero);
	FTimerHandle ShowHead;
	TWeakObjectPtr<APlayerController> WeakPC(PC);
	World->GetTimerManager().SetTimer(ShowHead, FTimerDelegate::CreateWeakLambda(this, [this, WeakHero, WeakPC, Board, HoleY, InHole]()
	{
		const FName HeadBone(TEXT("head"));
		AHeroCharacter* Posed = WeakHero.Get();
		USkeletalMeshComponent* Body = Posed ? Posed->GetMesh() : nullptr;
		const bool bWasHidden = Body && Body->IsBoneHiddenByName(HeadBone);
		if (bWasHidden)
		{
			Body->UnHideBoneByName(HeadBone);
		}
		UWorld* ShotWorld = GetWorld();
		if (!ShotWorld)
		{
			return;
		}
		FTimerHandle Shutter;
		ShotWorld->GetTimerManager().SetTimer(Shutter, FTimerDelegate::CreateWeakLambda(this, [this, WeakHero, WeakPC, Board, HoleY, InHole, bWasHidden, HeadBone]()
		{
			// he stood still for it; the frame only with him still in the hole (a load or a push carried him off: no frame)
			if (APlayerController* Posing = WeakPC.Get())
			{
				Posing->SetIgnoreMoveInput(false);
				Posing->SetIgnoreLookInput(false);
			}
			const AHeroCharacter* Stood = WeakHero.Get();
			if (Stood && LyudPhotoFeel::InHole(float(FVector::Dist(Stood->GetActorLocation(), InHole))))
			{
				ShootBoard(Board, HoleY);
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("PHOTO the photo board: the hero is no longer in the hole, no frame"));
			}
			AHeroCharacter* Again = WeakHero.Get();
			USkeletalMeshComponent* Mesh = Again ? Again->GetMesh() : nullptr;
			if (bWasHidden && Mesh)
			{
				Mesh->HideBoneByName(HeadBone, PBO_None);
			}
		}), LyudPhotoDetail::BoardShutter, false);
	}), LyudPhotoDetail::BoardShowHead, false);
}

void ULyudPhoto::ShootBoard(const FTransform& Board, float HoleY)
{
	UWorld* World = GetWorld();
	APlayerController* PC = nullptr;
	AHeroCharacter* Hero = LyudPlayer::FirstHero(World, &PC);
	PhotoModel::FState& S = State();
	if (!Hero || !PC || !S.HasFilm() || S.FramesLeft() <= 0)
	{
		return;
	}
	// the passer-by stands on the lane a little toward the hero's hole, sets the ring for the board (the hero's own setting
	// is given back) and holds still
	const FVector Lens = Board.TransformPosition(LyudPhotoDetail::BoardLens + FVector(0.0, HoleY * 0.5, 0.0));
	const FRotator Look = (Board.TransformPosition(LyudPhotoDetail::BoardAim + FVector(0.0, HoleY * 0.35, 0.0)) - Lens).Rotation();
	const int32 HeroFocus = FocusIndex;
	const float BoardM = float(LyudPhotoDetail::BoardLens.X) / 100.f;
	FocusIndex = PhotoModel::FocusStopFor(BoardM);
	const float FaceSharp = PhotoModel::Sharpness(FocusDistance(), BoardM, 0.f, 0.f);
	PhotoModel::FShot Shot;
	Shot.Hours = NowHours();
	LookThrough(*Hero, Lens, Look, Shot);
	FocusIndex = HeroFocus;
	PhotoModel::FSubject InHole;
	InHole.Tag = "wfair_board";
	InHole.Sharp = FaceSharp;
	Shot.Subjects.push_back(InHole);
	Shot.Sharp = FaceSharp;
	const int32 Frame = S.Shoot(MoveTemp(Shot));
	if (Frame <= 0 || S.Rolls().empty())
	{
		return;
	}
	if (GameId.IsEmpty())
	{
		GameId = FGuid::NewGuid().ToString(EGuidFormats::Short);
	}
	TakePicture(Lens, Look, FaceSharp, PhotoFile(S.Rolls().back().Id, Frame), true);
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("camera_flash"), Lens, 0.8f);
	}
	UE_LOG(LogTemp, Display, TEXT("PHOTO frame %d: the hero in the fair's photo board, sharp %.2f, %d left"), Frame, FaceSharp, S.FramesLeft());
	Say(TEXT("ui.photo.pose.taken"), { FStringFormatArg(S.FramesLeft()) });
	// the camera handed back: its strap's buckle
	PlayPhotoSound(FName(LyudPhotoFeel::BoardBackPool), LyudPhotoFeel::BoardBackVolume);
}

void ULyudPhoto::LookThrough(const AHeroCharacter& Hero, const FVector& Eye, const FRotator& Look, PhotoModel::FShot& Shot)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	const float HalfH = FMath::DegreesToRadians((PC ? CaptureFov(*PC) : 30.f) * 0.5f);
	const float HalfV = FMath::Atan(FMath::Tan(HalfH) / 1.5f);
	const float FocusM = FocusDistance();
	const float HeroSpeed = float(Hero.GetVelocity().Size()) / 100.f;
	const FVector Forward = Look.Vector();

	auto InFrame = [&](const FVector& Point, float& OutDist)
	{
		const FVector Local = Look.UnrotateVector(Point - Eye);
		OutDist = float(Local.Size());
		return Local.X > 10.0 && FMath::Abs(FMath::Atan2(Local.Y, Local.X)) < HalfH && FMath::Abs(FMath::Atan2(Local.Z, Local.X)) < HalfV;
	};
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PhotoSight), true, &Hero);
	auto Seen = [&](const FVector& Point)
	{
		FHitResult Hit;
		return !World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params) || FVector::DistSquared(Hit.ImpactPoint, Point) < FMath::Square(80.0);
	};
	float MainSharp = -1.f, MainDist = 1.e9f;
	auto Add = [&](const FString& Tag, float Sharp, float Dist, bool bMain)
	{
		for (PhotoModel::FSubject& Old : Shot.Subjects)
		{
			if (Old.Tag == LyudPhotoDetail::Utf8(Tag))
			{
				Old.Sharp = FMath::Max(Old.Sharp, Sharp);
				return;
			}
		}
		PhotoModel::FSubject Subject;
		Subject.Tag = LyudPhotoDetail::Utf8(Tag);
		Subject.Sharp = Sharp;
		Shot.Subjects.push_back(Subject);
		if (bMain && Dist < MainDist)
		{
			MainDist = Dist;
			MainSharp = Sharp;
		}
	};
	float Dist = 0.f;

	// birds
	if (const UBirdLifeSubsystem* Birds = UBirdLifeSubsystem::Get(this))
	{
		int32 Looked = 0, Scanned = 0;
		for (const int32 Id : Birds->FindBirdsNear(Eye, LyudPhotoDetail::BirdReach * LyudPhotoDetail::BirdReachMaxScale))
		{
			FBirdLifeInfo Info;
			if (++Scanned > 600)
			{
				break;
			}
			// small birds beyond their own reach are dots: skipped before they use up the looks
			if (!Birds->GetBird(Id, Info) || FVector::DistSquared(Info.Location, Eye) > FMath::Square(LyudPhotoDetail::BirdReachFor(Info.SpeciesId)))
			{
				continue;
			}
			if (++Looked > 60)
			{
				break;
			}
			if (InFrame(Info.Location, Dist) && Seen(Info.Location))
			{
				Add(TEXT("bird:") + Info.SpeciesId.ToString(), PhotoModel::Sharpness(FocusM, Dist / 100.f, HeroSpeed, float(Info.Velocity.Size()) / 100.f), Dist, true);
			}
		}
	}
	// Maru
	if (const UAnimalLifeSubsystem* Animals = UAnimalLifeSubsystem::Get(this))
	{
		for (const int32 Id : Animals->FindAnimalsNear(Eye, LyudPhotoDetail::AnimalReach))
		{
			FAnimalInfo Info;
			const FVector Body = FVector(0, 0, 30);
			if (Animals->GetAnimal(Id, Info) && Info.Breed == TEXT("Maru") && InFrame(Info.Location + Body, Dist) && Seen(Info.Location + Body))
			{
				Add(TEXT("maru"), PhotoModel::Sharpness(FocusM, Dist / 100.f, HeroSpeed, float(Info.Velocity.Size()) / 100.f), Dist, true);
			}
		}
	}
	// people: in the frame they are subjects; near, they notice the lens and answer it each in their own way
	if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this))
	{
		const int32 Num = People->NumPeople();
		// a face in the weekend fair's photo board: a resident posing behind it (wfair_pose), the lens before its painted face
		const int32 PoseAct = People->FindActivity(TEXT("wfair_pose"));
		const ALyudFunfair* PoseFair = PoseAct >= 0 ? LyudPhotoDetail::FunfairOf(this) : nullptr;
		FTransform Board;
		const bool bBoard = PoseFair && PoseFair->PhotoBoard(Board) && Board.InverseTransformPosition(Eye).X > 50.0;
		for (int32 Id = 0; Id < Num; ++Id)
		{
			int32 Activity = -1;
			bool bDoing = false;
			EPersonPose Pose = EPersonPose();
			FVector Where = FVector::ZeroVector;
			if (!People->GetActivityState(Id, Activity, bDoing, Pose, Where) || FVector::DistSquared(Where, Eye) > FMath::Square(LyudPhotoDetail::PersonReach))
			{
				continue;
			}
			const FVector Chest = Where + FVector(0, 0, 110);
			FPersonInfo Info;
			if (!InFrame(Chest, Dist) || !Seen(Chest) || !People->GetPerson(Id, Info))
			{
				continue;
			}
			const float PersonSharp = PhotoModel::Sharpness(FocusM, Dist / 100.f, HeroSpeed, 0.f);
			Add(TEXT("person:") + Info.Key, PersonSharp, Dist, true);
			if (bBoard && bDoing && Activity == PoseAct && Board.InverseTransformPosition(Where).X < 0.0)
			{
				Add(TEXT("wfair_board"), PersonSharp, Dist, true);
			}
			if (bDoing)
			{
				// busy with something: "people at work" for the club's contest
				Add(TEXT("work"), PersonSharp, Dist, false);
			}
			if (Dist < LyudPhotoDetail::PoseReach)
			{
				const float Warmth = People->GetTrait(Id, TEXT("warmth")), Nerve = People->GetTrait(Id, TEXT("nerve")), Curiosity = People->GetTrait(Id, TEXT("curiosity"));
				// the warm wave, the shy fold their arms, the curious strike a pose, the rest nod
				const FName Manner = Warmth > 0.62f ? TEXT("wave") : (Nerve < 0.38f ? TEXT("fold_arms") : (Curiosity > 0.6f ? TEXT("hands_hips") : TEXT("nod")));
				People->ReactManner(Id, Manner, 3.f);
			}
		}
	}
	// a fish just landed, still in the hands
	const float SceneSharp = PhotoModel::Sharpness(FocusM, 1.e9f, HeroSpeed, 0.f);
	if (const ULyudFishingState* Fishing = ULyudFishingState::Get(this))
	{
		if (Fishing->Journal.Num() > 0 && ULyudFishing::HasHand(this)
			&& (UGameCalendar::NowIn(World) - Fishing->Journal.Last().When).GetTotalMinutes() < 4.0)
		{
			Add(TEXT("fish"), PhotoModel::Sharpness(FocusM, 0.9f, HeroSpeed, 0.f), 90.f, true);
		}
	}
	// the sky: the sun's height for the light of the frame, the sunset of this weather when the lens looks toward the
	// sun, the aurora when it looks up at it
	TActorIterator<ALyudSky> SkyIt(World);
	const ALyudSky* Sky = SkyIt ? *SkyIt : nullptr;
	if (Sky)
	{
		Add(FString::Printf(TEXT("sun:%d"), FMath::RoundToInt(Sky->SunAltitude())), 1.f, 1.e9f, false);
	}
	// the sea: the lens looks at open water (the sight line reaches the sea's level with nothing in the way)
	if (const ALyudSea* SeaActor = ALyudSea::Get(this))
	{
		FVector Down = Forward;
		Down.Z = FMath::Min(Down.Z, -0.05);
		Down.Normalize();
		const double Fall = Eye.Z - double(SeaActor->SeaLevel());
		if (Look.Pitch < 12.f && Fall > 0.0 && Fall / -Down.Z < 200000.0)
		{
			const FVector OnWater = Eye + Down * (Fall / -Down.Z);
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Eye, OnWater + FVector(0, 0, 30), ECC_Visibility, Params))
			{
				Add(TEXT("sea"), SceneSharp, 1.e9f, false);
			}
		}
	}
	if (const ULyudSunset* Sunset = ULyudSunset::Get(this))
	{
		const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(this);
		if (Sky && Weather && Sunset->GetLook().Weight > 0.35f && Sky->SunAltitude() < 12.f
			&& FVector::DotProduct(Forward, Sky->SunDirection().GetSafeNormal()) > 0.8)
		{
			Add(FString(TEXT("sunset:")) + LyudPhotoDetail::RegimeTag(Weather->GetState().Regime), SceneSharp, 1.e9f, false);
		}
	}
	TActorIterator<ALyudRareSky> RareIt(World);
	if (RareIt && RareIt->GetNow().Aurora > 0.15f && Look.Pitch > 8.f)
	{
		Add(TEXT("aurora"), SceneSharp, 1.e9f, false);
	}
	// the weekend fair: its lit lane in the evening, the chain swing running, a swing boat at the top of its swing
	if (const ALyudFunfair* Fair = LyudPhotoDetail::FunfairOf(this))
	{
		TArray<TPair<FName, FVector>> Sights;
		Fair->PhotoSights(Sights);
		for (const TPair<FName, FVector>& Sight : Sights)
		{
			if (FVector::DistSquared(Sight.Value, Eye) < FMath::Square(LyudPhotoDetail::FairReach) && InFrame(Sight.Value, Dist) && Seen(Sight.Value))
			{
				Add(Sight.Key.ToString(), PhotoModel::Sharpness(FocusM, Dist / 100.f, HeroSpeed, 0.f), Dist, false);
			}
		}
	}
	// a festival's show: its running part, taken at its venue
	const FVector2D OnMap = ULyudQuests::Frame().FromWorld(Hero.GetActorLocation());
	if (const ULyudFestivalSubsystem* Festivals = ULyudFestivalSubsystem::Get(this))
	{
		for (const FLyudFestivalNow& F : Festivals->ActiveFestivals())
		{
			if (F.Phase.IsNone())
			{
				continue;
			}
			bool bThere = true;
			for (const FLyudMapPlace& P : ULyudQuests::Places())
			{
				if (P.Id == F.Venue)
				{
					bThere = FVector2D::Distance(P.At, OnMap) < FMath::Max(double(P.Radius), 150.0);
				}
			}
			if (bThere)
			{
				Add(TEXT("festival:") + F.Id.ToString(), SceneSharp, 1.e9f, false);
			}
		}
	}
	// the place: every map place the hero stands in is in the picture; the nearest names the print
	double Best = FMath::Square(400.0);
	for (const FLyudMapPlace& P : ULyudQuests::Places())
	{
		if (P.Kind == TEXT("land"))
		{
			continue;
		}
		const double D = FVector2D::DistSquared(P.At, OnMap);
		if (D < FMath::Square(FMath::Max(double(P.Radius), 80.0)))
		{
			Add(TEXT("place:") + P.Id.ToString(), SceneSharp, 1.e9f, false);
		}
		if (D < Best)
		{
			Best = D;
			Shot.Place = LyudPhotoDetail::Utf8(P.Id.ToString());
		}
	}
	Shot.Sharp = MainSharp >= 0.f ? MainSharp : SceneSharp;
}

void ULyudPhoto::TakePicture(const FVector& Eye, const FRotator& Look, float Sharp, const FString& File, bool bWithHero)
{
	constexpr int32 PrintW = LyudPhotoDetail::PrintW, PrintH = LyudPhotoDetail::PrintH;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!World || !PC)
	{
		return;
	}
	if (!Target)
	{
		Target = NewObject<UTextureRenderTarget2D>(this);
		Target->ClearColor = FLinearColor::Black;
		Target->InitCustomFormat(PrintW, PrintH, PF_B8G8R8A8, false);
		Target->UpdateResourceImmediate(true);
	}
	if (!Capture)
	{
		// made at the first shot, used only at a shot: it never captures by itself
		Capture = NewObject<USceneCaptureComponent2D>(World->GetWorldSettings());
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->bAlwaysPersistRenderingState = true;
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->TextureTarget = Target;
		Capture->RegisterComponentWithWorld(World);
	}
	Capture->HiddenActors.Reset();
	AActor* Pawn = PC->GetPawn();
	if (Pawn && !bWithHero)
	{
		Capture->HiddenActors.Add(Pawn);
	}
	Capture->FOVAngle = CaptureFov(*PC);
	Capture->SetWorldLocationAndRotation(Eye, Look);
	// every shot is a cut: the kept render state still holds the last shot's exposure and temporal history, taken
	// minutes ago somewhere else (the flag clears itself after the capture)
	Capture->bCameraCutThisFrame = true;
	Capture->CaptureScene();

	FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
	TArray<FColor> Pixels;
	if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != PrintW * PrintH)
	{
		UE_LOG(LogTemp, Warning, TEXT("PHOTO the frame could not be read back"));
		return;
	}
	// black-and-white film: luma, a little more contrast
	TArray<uint8> Grey, Line;
	Grey.SetNumUninitialized(Pixels.Num());
	for (int32 I = 0; I < Pixels.Num(); ++I)
	{
		const FColor& C = Pixels[I];
		const float Y = (0.299f * C.R + 0.587f * C.G + 0.114f * C.B) / 255.f;
		Grey[I] = uint8(FMath::Clamp(FMath::SmoothStep(0.f, 1.f, Y) * 0.7f + Y * 0.3f, 0.f, 1.f) * 255.f);
	}
	// an unsharp frame is unsharp on the print: a box blur, wider the worse the focus or the steadier the hand was not
	const int32 Radius = FMath::RoundToInt((1.f - FMath::Clamp(Sharp, 0.f, 1.f)) * 7.f);
	if (Radius > 0)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const bool bRows = Pass == 0;
			const int32 Len = bRows ? PrintW : PrintH, Lines = bRows ? PrintH : PrintW, Step = bRows ? 1 : PrintW;
			Line.SetNumUninitialized(Len);
			for (int32 L = 0; L < Lines; ++L)
			{
				uint8* Row = Grey.GetData() + (bRows ? L * PrintW : L);
				int32 Sum = 0;
				for (int32 K = -Radius; K <= Radius; ++K)
				{
					Sum += Row[FMath::Clamp(K, 0, Len - 1) * Step];
				}
				for (int32 X = 0; X < Len; ++X)
				{
					Line[X] = uint8(Sum / (2 * Radius + 1));
					Sum += Row[FMath::Min(X + Radius + 1, Len - 1) * Step] - Row[FMath::Max(X - Radius, 0) * Step];
				}
				for (int32 X = 0; X < Len; ++X)
				{
					Row[X * Step] = Line[X];
				}
			}
		}
	}
	// the film's grain, the same for the same frame
	uint32 Seed = GetTypeHash(File);
	for (int32 I = 0; I < Pixels.Num(); ++I)
	{
		Seed = Seed * 1664525u + 1013904223u;
		const int32 V = FMath::Clamp(int32(Grey[I]) + int32((Seed >> 24) & 15) - 7, 0, 255);
		Pixels[I] = FColor(uint8(V), uint8(V), uint8(V), 255);
	}
	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Jpeg = Wrappers.CreateImageWrapper(EImageFormat::JPEG);
	if (Jpeg.IsValid() && Jpeg->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), PrintW, PrintH, ERGBFormat::BGRA, 8))
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		const TArray64<uint8>& Bytes = Jpeg->GetCompressed(86);
		if (!FFileHelper::SaveArrayToFile(Bytes, *File))
		{
			UE_LOG(LogTemp, Warning, TEXT("PHOTO could not write %s"), *File);
		}
	}
}

void ULyudPhoto::HandOut(const PhotoModel::FDeveloped& Got)
{
	UWorld* World = GetWorld();
	if (ULyudCityThings* Things = ULyudCityThings::Get(World))
	{
		for (const std::string& Stamp : Got.Stamps)
		{
			// false for a subject the town keeps no stamp of: the print is in the album all the same
			Things->GiveStamp(LyudPhotoDetail::Wide(Stamp));
		}
	}
	const AHeroCharacter* Hero = LyudPlayer::FirstHero(World);
	if (ULyudBirdBook* Book = ULyudBirdBook::Get(this))
	{
		for (const std::string& Species : Got.Birds)
		{
			// a sharp photograph is as good as a look through the binoculars
			Book->NoteSeen(this, FName(*LyudPhotoDetail::Wide(Species)), false, TEXT("camera"), Hero ? Hero->GetActorLocation() : FVector::ZeroVector);
		}
	}
	TellPlaces();
	UE_LOG(LogTemp, Display, TEXT("PHOTO developed %d films: %d prints, %d stamps, %d birds, %d places"),
		(int32)Got.Rolls.size(), Got.Prints, (int32)Got.Stamps.size(), (int32)Got.Birds.size(), (int32)Got.Places.size());
}

void ULyudPhoto::TellPlaces()
{
	// every place there is a print of, each time: a quest that began after the film was developed still gets its views
	std::set<std::string> Told;
	for (const PhotoModel::FShot* Shot : State().Album())
	{
		if (!Shot->Place.empty())
		{
			Told.insert(Shot->Place);
		}
		for (const PhotoModel::FSubject& Subject : Shot->Subjects)
		{
			if (Subject.Tag.compare(0, 6, "place:") == 0 && Subject.Tag.size() > 6)
			{
				Told.insert(Subject.Tag.substr(6));
			}
			else if (Subject.Sharp >= PhotoModel::SharpEnough && Subject.Tag == "maru")
			{
				// a sharp print of Maru or of a resident is a quest's "photo maru" / "photo <resident key>"
				Told.insert(Subject.Tag);
			}
			else if (Subject.Sharp >= PhotoModel::SharpEnough && Subject.Tag.compare(0, 7, "person:") == 0 && Subject.Tag.size() > 7)
			{
				Told.insert(Subject.Tag.substr(7));
			}
			else if (Subject.Sharp >= PhotoModel::SharpEnough && Subject.Tag.compare(0, 6, "wfair_") == 0)
			{
				// the weekend fair's sights and its photo board: "photo wfair_lights", "photo wfair_board"...
				Told.insert(Subject.Tag);
			}
		}
	}
	for (const std::string& Place : Told)
	{
		ULyudQuests::Notify(this, TEXT("photo"), LyudPhotoDetail::Wide(Place));
	}
}

void ULyudPhoto::UseStudio()
{
	PhotoModel::FState& S = State();
	const double Now = NowHours();
	const PhotoModel::FDeveloped Got = S.Collect(Now);
	if (!Got.Rolls.empty())
	{
		HandOut(Got);
		Say(TEXT("ui.photo.studio.prints"), { FStringFormatArg(Got.Prints) });
	}
	const int32 Films = S.Exposed();
	ULyudInventory* Inv = ULyudInventory::Get(this);
	bool bPaid = false;
	if (Films > 0 && Inv)
	{
		const int32 Cost = Films * PhotoModel::StudioPrice;
		if (Inv->Spend(Cost))
		{
			S.HandIn(Now);
			bPaid = true;
			Say(TEXT("ui.photo.studio.taken"), { FStringFormatArg(Films), FStringFormatArg(Cost) });
		}
		else
		{
			Say(TEXT("ui.photo.studio.no_money"), { FStringFormatArg(Cost) });
		}
	}
	else if (Got.Rolls.empty())
	{
		Say(S.AtStudio() > 0 ? TEXT("ui.photo.studio.wait") : TEXT("ui.photo.studio.nothing"));
	}
	// the counter's beat (LyudPhotoFeel::StudioBeats): the envelope's paper and the coins heard, and the new prints shown in
	// the album a moment later (they went in as a line of text)
	const LyudPhotoFeel::FStudio Beats = LyudPhotoFeel::StudioBeats(Got.Prints > 0, bPaid);
	PlayPhotoCue(Beats.Paper);
	PlayPhotoCue(Beats.Coins);
	UWorld* World = GetWorld();
	const APawn* AtCounter = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (Beats.AlbumAt >= 0.f && AtCounter)
	{
		FTimerHandle ShowPrints;
		const FVector StoodAt = AtCounter->GetActorLocation();
		World->GetTimerManager().SetTimer(ShowPrints, FTimerDelegate::CreateWeakLambda(this, [this, StoodAt]()
		{
			// not over anything that came up meanwhile (a screen, the pockets, the pause, a page that holds the keys), nor
			// when he has walked off from the counter (the prints are in the album: P)
			const UWorld* ShowWorld = GetWorld();
			const ULyudGameScreen* ShowScreen = ULyudGameScreen::Get(this);
			const ULyudInventoryUI* ShowUI = ULyudInventoryUI::Get(this);
			const APlayerController* ShowPC = ShowWorld ? ShowWorld->GetFirstPlayerController() : nullptr;
			const APawn* ShowPawn = ShowPC ? ShowPC->GetPawn() : nullptr;
			if (!ShowWorld || !ShowPawn || Album.IsValid() || Bath >= 0 || (ShowScreen && ShowScreen->IsOpen()) || (ShowUI && ShowUI->IsOpen())
				|| UGameplayStatics::IsGamePaused(ShowWorld) || ShowPC->IsMoveInputIgnored()
				|| FVector::Dist2D(ShowPawn->GetActorLocation(), StoodAt) > LyudPhotoFeel::StudioWalkedOffCm)
			{
				return;
			}
			ToggleAlbum();
		}), Beats.AlbumAt, false);
	}
}

void ULyudPhoto::PlayPhotoCue(const LyudPhotoFeel::FCue& Cue)
{
	if (!Cue.Pool)
	{
		return;
	}
	if (Cue.At <= 0.f)
	{
		PlayPhotoSound(FName(Cue.Pool), Cue.Volume);
		return;
	}
	if (UWorld* World = GetWorld())
	{
		FTimerHandle Later;
		const FName Pool(Cue.Pool);
		const float Volume = Cue.Volume;
		World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Pool, Volume]() { PlayPhotoSound(Pool, Volume); }), Cue.At, false);
	}
}

static TAutoConsoleVariable<int32> CVarPhotoAsyncTray(TEXT("lyud.Photo.AsyncTray"), 1,
	TEXT("1: the darkroom's tray print (a 720x480 JPEG) is read and decoded on a worker and shows in the tray a few frames after the darkroom opens. ")
	TEXT("0: read and decoded on the game thread as the darkroom opens (2-5 ms), as before."));

void ULyudPhoto::ShowTray()
{
	if (!TrayPrint)
	{
		return;
	}
	if (!TrayBrush.IsValid())
	{
		TrayBrush = MakeShared<FSlateBrush>();
		TrayBrush->ImageSize = FVector2D(360, 240);
		TrayBrush->DrawAs = ESlateBrushDrawType::Image;
	}
	TrayBrush->SetResourceObject(TrayPrint);
}

void ULyudPhoto::LoadTrayAsync(const FString& File)
{
	// the module on the game thread (loaded already: the prints are written with it); a worker reads the file and decodes it
	// as FImageUtils::ImportFileAsTexture2D does (IImageWrapperModule::DecompressImage), the texture is made back here from
	// the same image (FImageUtils::CreateTexture2DFromImage): the same picture
	IImageWrapperModule* Wrappers = &FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const uint32 Want = ++TrayLoad;
	const TWeakObjectPtr<ULyudPhoto> Weak(this);
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak, Want, File, Wrappers]()
	{
		TSharedPtr<FImage, ESPMode::ThreadSafe> Decoded = MakeShared<FImage, ESPMode::ThreadSafe>();
		TArray64<uint8> Bytes;
		const bool bDecoded = FFileHelper::LoadFileToArray(Bytes, *File) && Wrappers->DecompressImage(Bytes.GetData(), Bytes.Num(), *Decoded);
		AsyncTask(ENamedThreads::GameThread, [Weak, Want, Decoded, bDecoded]()
		{
			// the darkroom left (or opened again) meanwhile, or the subsystem gone: dropped
			ULyudPhoto* Self = Weak.Get();
			if (!Self || !bDecoded || Self->TrayLoad != Want || !Self->InDarkroom())
			{
				return;
			}
			Self->TrayPrint = FImageUtils::CreateTexture2DFromImage(*Decoded);
			Self->ShowTray();
		});
	});
}

void ULyudPhoto::StartDarkroom()
{
	if (Bath >= 0)
	{
		return;
	}
	if (State().Exposed() <= 0)
	{
		Say(TEXT("ui.photo.dark.nothing"));
		return;
	}
	DropCamera();
	// the panel lives in the finder's overlay
	EnsureOverlay();
	// the film's sharpest frame comes up in the tray: loaded once here, freed when the darkroom ends
	FreeTray();
	if (const PhotoModel::FRoll* Roll = State().NextToDevelop())
	{
		const PhotoModel::FShot* Best = nullptr;
		for (const PhotoModel::FShot& Shot : Roll->Shots)
		{
			if (!Best || Shot.Sharp > Best->Sharp)
			{
				Best = &Shot;
			}
		}
		const FString File = Best ? PhotoFile(Roll->Id, Best->Frame) : FString();
		if (!File.IsEmpty() && CVarPhotoAsyncTray.GetValueOnGameThread() != 0)
		{
			// (TrayImage gives none till it is ready: the tray is empty for those few frames)
			LoadTrayAsync(File);
		}
		else
		{
			TrayPrint = !File.IsEmpty() && FPaths::FileExists(File) ? FImageUtils::ImportFileAsTexture2D(File) : nullptr;
			ShowTray();
		}
	}
	Bath = 0;
	BathSeconds = 0.f;
	DryingLeft = 0.f;
	bBathClicked = false;
	LockHero(true);
	// the paper slides into the developer
	PlayPhotoSound(TEXT("rest_pour"), 0.45f);
}

void ULyudPhoto::FreeTray()
{
	// a decode still on its way is dropped when it lands
	++TrayLoad;
	if (TrayBrush.IsValid())
	{
		TrayBrush->SetResourceObject(nullptr);
	}
	TrayPrint = nullptr;
}

void ULyudPhoto::CancelDarkroom()
{
	if (Bath < 0)
	{
		return;
	}
	Bath = -1;
	DryingLeft = 0.f;
	FreeTray();
	LockHero(false);
	Say(TEXT("ui.photo.dark.cancel"));
}

void ULyudPhoto::FinishDarkroom()
{
	Bath = -1;
	DryingLeft = 0.f;
	FreeTray();
	LockHero(false);
	const float Quality = PhotoModel::DarkroomQuality(BathTimes);
	const PhotoModel::FDeveloped Got = State().DevelopSelf(Quality);
	if (Got.Rolls.empty())
	{
		return;
	}
	HandOut(Got);
	if (Quality < PhotoModel::RuinedBelow)
	{
		Say(TEXT("ui.photo.dark.ruined"));
	}
	else
	{
		Say(Quality < 0.6f ? TEXT("ui.photo.dark.pale") : TEXT("ui.photo.dark.done"), { FStringFormatArg(Got.Prints) });
		// the diary's photo day (Content/UI/daylog.json: do photo_*)
		ULyudQuests::Notify(this, TEXT("do"), TEXT("photo_darkroom"));
	}
	// a film that came out short of its best: one tip, naming the bath that spoilt it and which way
	bool bLong = false;
	const int32 Worst = Quality < 1.f ? PhotoModel::WorstBath(BathTimes, bLong) : -1;
	if (Worst >= 0)
	{
		Say(*FString::Printf(TEXT("ui.photo.dark.tip.%d.%s"), Worst, bLong ? TEXT("long") : TEXT("short")));
	}
}

void ULyudPhoto::DevelopAllNow()
{
	PhotoModel::FState& S = State();
	const double Now = NowHours();
	S.Rewind();
	S.HandIn(Now);
	const PhotoModel::FDeveloped Got = S.Collect(Now + 72.0);
	HandOut(Got);
	Say(TEXT("ui.photo.studio.prints"), { FStringFormatArg(Got.Prints) });
}

void ULyudPhoto::ToggleAlbum()
{
	if (Album.IsValid())
	{
		PlayPhotoSound(TEXT("diary_close"), 0.45f);
		CloseAlbum();
		return;
	}
	OpenPages(0);
	TellPlaces();
}

void ULyudPhoto::OpenPages(int32 Mode)
{
	DropCamera();
	AlbumMode = Mode;
	// it opens on the newest prints (ShowAlbumPage holds the page to what there is)
	AlbumPage = MAX_int32 / 2;
	LockHero(true);
	ShowAlbumPage();
	// the album's hard cover swung open
	PlayPhotoSound(TEXT("diary_open"), 0.45f);
}

void ULyudPhoto::ShowWall()
{
	if (!Album.IsValid() && Bath < 0)
	{
		OpenPages(2);
	}
}

void ULyudPhoto::UseContest()
{
	if (Album.IsValid() || Bath >= 0)
	{
		return;
	}
	int32 Year = 0, Month = 0, Day = 0;
	Today(Year, Month, Day);
	PhotoContest::FState& C = Contest();
	if (const PhotoContest::FEntry* Judged = C.Untold(Year, Month, Day))
	{
		// the jury has sat: the place and the prize
		const int32 Place = PhotoContest::PlaceOf(Judged->Contest, Judged->Score);
		const int32 Prize = PhotoContest::PrizeOf(Place);
		const FText Was = LyudText::Get(FString(TEXT("ui.photo.contest.theme.")) + UTF8_TO_TCHAR(PhotoContest::ThemeId(PhotoContest::ThemeOf(PhotoContest::MonthOf(Judged->Contest)))));
		const int32 Of = PhotoContest::Rivals + 1;
		C.Told(Judged->Contest);
		if (Prize > 0)
		{
			if (ULyudInventory* Inv = ULyudInventory::Get(this))
			{
				Inv->Earn(Prize);
			}
			// the prize counted out, a first place applauded by the club (it was a line of text)
			PlayPhotoCue(LyudPhotoFeel::PrizeCoins(Prize));
			PlayPhotoCue(LyudPhotoFeel::PrizeClaps(Place));
			Say(Place == 1 ? TEXT("ui.photo.contest.won") : TEXT("ui.photo.contest.prize"),
				{ FStringFormatArg(Was.ToString()), FStringFormatArg(Place), FStringFormatArg(Prize) });
		}
		else
		{
			Say(TEXT("ui.photo.contest.placed"), { FStringFormatArg(Was.ToString()), FStringFormatArg(Place), FStringFormatArg(Of) });
		}
		ULyudQuests::Notify(this, TEXT("do"), Prize > 0 ? TEXT("photo_contest_prize") : TEXT("photo_contest_result"));
		return;
	}
	const FText Theme = LyudText::Get(FString(TEXT("ui.photo.contest.theme.")) + UTF8_TO_TCHAR(PhotoContest::ThemeId(PhotoContest::ThemeOf(Month))));
	if (C.CanEnter(Year, Month, Day))
	{
		if (State().Album().empty())
		{
			Say(TEXT("ui.photo.contest.no_prints"), { FStringFormatArg(Theme.ToString()), FStringFormatArg(PhotoContest::LastEntryDay) });
			return;
		}
		OpenPages(1);
	}
	else if (C.Find(PhotoContest::ContestOf(Year, Month)))
	{
		Say(TEXT("ui.photo.contest.wait"), { FStringFormatArg(PhotoContest::JudgeDay) });
	}
	else
	{
		const FText Next = LyudText::Get(FString(TEXT("ui.photo.contest.theme.")) + UTF8_TO_TCHAR(PhotoContest::ThemeId(PhotoContest::ThemeOf(Month % 12 + 1))));
		Say(TEXT("ui.photo.contest.closed"), { FStringFormatArg(Next.ToString()) });
	}
}

void ULyudPhoto::PickPrint(int32 Index)
{
	const std::vector<const PhotoModel::FShot*> Shots = State().Album();
	const int32 At = AlbumPage * LyudPhotoDetail::AlbumPerPage + Index;
	if (AlbumMode != 1 || At < 0 || At >= (int32)Shots.size())
	{
		return;
	}
	int32 Year = 0, Month = 0, Day = 0;
	Today(Year, Month, Day);
	const bool bEntered = Contest().Enter(Year, Month, Day, *Shots[(size_t)At]);
	PlayPhotoSound(TEXT("diary_close"), 0.45f);
	CloseAlbum();
	if (bEntered)
	{
		Say(TEXT("ui.photo.contest.entered"), { FStringFormatArg(PhotoContest::JudgeDay) });
		ULyudQuests::Notify(this, TEXT("do"), TEXT("photo_contest_enter"));
	}
}

void ULyudPhoto::CloseAlbum()
{
	if (Album.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Album.ToSharedRef());
	}
	Album.Reset();
	PagePrints.Reset();
	LockHero(false);
}

void ULyudPhoto::ShowAlbumPage()
{
	constexpr int32 AlbumPerPage = LyudPhotoDetail::AlbumPerPage;
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}
	if (Album.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Album.ToSharedRef());
		Album.Reset();
	}
	PagePrints.Reset();
	const PhotoModel::FState& S = State();
	std::vector<const PhotoModel::FShot*> Shots = S.Album();
	// the wall: only the prints that took a prize, each with its place
	std::vector<const PhotoContest::FEntry*> Hung;
	if (AlbumMode == 2)
	{
		int32 Year = 0, Month = 0, Day = 0;
		Today(Year, Month, Day);
		std::vector<const PhotoModel::FShot*> OnWall;
		for (const PhotoContest::FEntry* Entry : Contest().Wall(Year, Month, Day))
		{
			for (const PhotoModel::FShot* Print : Shots)
			{
				if (Print->Roll == Entry->Roll && Print->Frame == Entry->Frame)
				{
					OnWall.push_back(Print);
					Hung.push_back(Entry);
				}
			}
		}
		Shots = OnWall;
	}
	const int32 Num = (int32)Shots.size();
	const int32 Pages = FMath::Max(1, (Num + AlbumPerPage - 1) / AlbumPerPage);
	AlbumPage = FMath::Clamp(AlbumPage, 0, Pages - 1);
	const UWorld* World = GetWorld();
	const UGameCalendar* Calendar = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
	const FDateTime Day0 = (Calendar ? Calendar->StartDate : FDateTime(2026, 10, 20, 16, 0, 0)).GetDate();

	TArray<TSharedPtr<FSlateBrush>> Brushes;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Row;
	for (int32 I = AlbumPage * AlbumPerPage; I < FMath::Min(Num, (AlbumPage + 1) * AlbumPerPage); ++I)
	{
		const PhotoModel::FShot& Shot = *Shots[(size_t)I];
		float Quality = 1.f;
		for (const PhotoModel::FRoll& Roll : S.Rolls())
		{
			if (Roll.Id == Shot.Roll)
			{
				Quality = Roll.Quality;
			}
		}
		// the print itself, from this game's folder (a grey card when the file is gone)
		TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
		Brush->ImageSize = FVector2D(396, 264);
		Brush->DrawAs = ESlateBrushDrawType::Image;
		UTexture2D* Print = FImageUtils::ImportFileAsTexture2D(PhotoFile(Shot.Roll, Shot.Frame));
		if (Print)
		{
			PagePrints.Add(Print);
			Brush->SetResourceObject(Print);
		}
		Brushes.Add(Brush);
		// a hurried darkroom prints grey and flat
		const float Tone = FMath::Lerp(0.5f, 1.f, FMath::Clamp(Quality, 0.f, 1.f));
		TSharedPtr<SWidget> Picture;
		if (Print)
		{
			Picture = SNew(SImage).Image(Brush.Get()).ColorAndOpacity(FLinearColor(Tone, Tone, Tone, 1.f));
		}
		else
		{
			Picture = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.35f, 0.35f, 0.35f));
		}
		const FDateTime When = Day0 + FTimespan::FromHours(Shot.Hours);
		const FText Place = Shot.Place.empty() ? LyudText::Get(TEXT("ui.photo.album.nowhere")) : ULyudQuests::PlaceName(FName(*LyudPhotoDetail::Wide(Shot.Place)));
		FText Caption = LyudText::Get(TEXT("ui.photo.album.caption"), { FStringFormatArg(LyudUIText::Date(When).ToString()), FStringFormatArg(Place.ToString()) });
		if (AlbumMode == 1)
		{
			// the number to press for this print
			Caption = LyudText::Get(TEXT("ui.photo.contest.pick.caption"), { FStringFormatArg(I - AlbumPage * AlbumPerPage + 1), FStringFormatArg(Caption.ToString()) });
		}
		else if (AlbumMode == 2)
		{
			const PhotoContest::FEntry& Entry = *Hung[(size_t)I];
			const FText HungTheme = LyudText::Get(FString(TEXT("ui.photo.contest.theme.")) + UTF8_TO_TCHAR(PhotoContest::ThemeId(PhotoContest::ThemeOf(PhotoContest::MonthOf(Entry.Contest)))));
			Caption = LyudText::Get(TEXT("ui.photo.contest.wall.caption"), { FStringFormatArg(PhotoContest::PlaceOf(Entry.Contest, Entry.Score)),
				FStringFormatArg(HungTheme.ToString()), FStringFormatArg(Place.ToString()) });
		}
		if (!Row.IsValid() || (I - AlbumPage * AlbumPerPage) % 2 == 0)
		{
			Rows->AddSlot().AutoHeight().Padding(0, 6)[SAssignNew(Row, SHorizontalBox)];
		}
		Row->AddSlot().AutoWidth().Padding(14, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				// the white border of the paper
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.97f, 0.96f, 0.93f)).Padding(FMargin(8.f))
				[
					SNew(SBox).WidthOverride(396).HeightOverride(264)
					[
						Picture.ToSharedRef()
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(4, 4, 0, 0)
			[
				SNew(STextBlock).Font(LyudDiary::Hand(20.f)).ColorAndOpacity(LyudDiary::Ink)
				.Text(Caption)
			]
		];
	}
	if (Num == 0)
	{
		Rows->AddSlot().AutoHeight().Padding(0, 120).HAlign(HAlign_Center)
		[
			SNew(STextBlock).Font(LyudDiary::Hand(26.f)).ColorAndOpacity(LyudDiary::Pencil)
			.Text(LyudText::Get(AlbumMode == 2 ? TEXT("ui.photo.contest.wall.empty") : TEXT("ui.photo.album.empty")))
		];
	}

	FText Title = LyudText::Get(TEXT("ui.photo.album.title"));
	if (AlbumMode == 1)
	{
		int32 Year = 0, Month = 0, Day = 0;
		Today(Year, Month, Day);
		Title = LyudText::Get(TEXT("ui.photo.contest.pick.title"), { FStringFormatArg((LyudText::Get(FString(TEXT("ui.photo.contest.theme.")) + UTF8_TO_TCHAR(PhotoContest::ThemeId(PhotoContest::ThemeOf(Month))))).ToString()) });
	}
	else if (AlbumMode == 2)
	{
		Title = LyudText::Get(TEXT("ui.photo.contest.wall.title"));
	}
	const TSharedRef<SWidget> Page = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage).Image(LyudUI::ShadeBrush())
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			// each page comes in softly (a page is built anew when it turns)
			SNew(SLyudFade).Duration(0.14f).Offset(FVector2f(0.f, 6.f))
			[
			SNew(SBox).WidthOverride(940).HeightOverride(790)
			[
				SNew(SBorder).BorderImage(LyudUI::RoundBrush()).BorderBackgroundColor(LyudDiary::Paper).Padding(FMargin(26, 16))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(LyudDiary::Hand(34.f, true)).ColorAndOpacity(LyudDiary::Ink).Text(Title)
					]
					+ SVerticalBox::Slot().FillHeight(1).HAlign(HAlign_Center)
					[
						Rows
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1)
						[
							SNew(STextBlock).Font(LyudDiary::Hand(18.f)).ColorAndOpacity(LyudDiary::Pencil).AutoWrapText(true).Text(LyudText::Get(AlbumMode == 1 ? TEXT("ui.photo.contest.pick.keys") : TEXT("ui.photo.album.keys")))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(STextBlock).Font(LyudDiary::Hand(18.f)).ColorAndOpacity(LyudDiary::Pencil)
							.Text(LyudText::Get(TEXT("ui.photo.album.page"), { FStringFormatArg(AlbumPage + 1), FStringFormatArg(Pages) }))
						]
					]
				]
			]
			]
		];
	Album = SNew(LyudPhotoDetail::SLyudAlbumPage, Page, MoveTemp(Brushes));
	GEngine->GameViewport->AddViewportWidgetContent(Album.ToSharedRef(), 67);
}

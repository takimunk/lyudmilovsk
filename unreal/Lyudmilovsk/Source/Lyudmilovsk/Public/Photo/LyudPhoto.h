#pragma once

#include "CoreMinimal.h"
#include "LyudSave.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "World/LyudFrontEnd.h"
#include "LyudPhoto.generated.h"

class APlayerController;
class AHeroCharacter;
class USceneCaptureComponent2D;
class UTexture2D;
class UTextureRenderTarget2D;
class SWidget;
struct FSlateBrush;
class FLyudHeldProp;
class ANpcTalkDirector;
namespace PhotoModel
{
	class FState;
	struct FShot;
	struct FDeveloped;
}
namespace PhotoContest
{
	class FState;
}
namespace LyudPhotoFeel
{
	struct FCue;
}

/**
 * The hero's film camera (docs/photo.md, backlog item 2). V raises it to the eye when the pocket holds a `camera`:
 * the view narrows to a 50 mm lens, bright frame lines show what the film will take, the mouse wheel turns the focus
 * ring, the left button fires the slow shutter, R winds the film back. A frame is a real picture of the view: one scene
 * capture into a small render target at the moment of the shot, made black-and-white, blurred by how sharp the frame
 * came out and written as a jpg under Saved/Photos/<game id>/. Nothing is captured and nothing ticks beyond a key poll
 * while the camera is down.
 *
 * The film's rules (36 frames, sharpness, the studio's next-morning prints, the hero's own darkroom, the album, the
 * photo goals) are plain C++ in Private/Photo/PhotoModel (tools/photosim). This subsystem is their hands in the world:
 * what is in the frame when the shutter falls (birds, the sunset, the aurora, a festival, a fresh catch, Maru, people,
 * the place), the studio's counter and the darkroom (city acts with "open": "photo_lab" / "photo_darkroom"), the album
 * (P), and what a development hands out: stamps, bird sightings, the quest event "photo <place>".
 *
 * The photo club's monthly contest (docs/photo.md "The contest"; rules in Private/Photo/PhotoContestModel): the club's
 * contest box is a city act with "open": "photo_contest" (hand in one print of the album by the 25th, hear the result from
 * the 26th), the wall of winners one with "open": "photo_wall".
 *
 * The weekend fair (docs/weekend_fair.md "Photographs"): its lit lane in the evening, the chain swing running and the swing
 * boats at the top of their swing are subjects (ALyudFunfair::PhotoSights), and so is a face in the photo board's hole (a
 * resident posing there, or the hero, taken by a passer-by: the act "open": "photo_pose").
 *
 * Console: lyud.Photo.Contest, lyud.Photo.Wall, lyud.Photo.Raise 0|1, lyud.Photo.Shoot, lyud.Photo.Develop (every film, at once), lyud.Photo.Album, lyud.Photo.State.
 */
UCLASS()
class LYUDMILOVSK_API ULyudPhoto : public ULyudTownTickableSubsystem, public ILyudSaveable
{
	GENERATED_BODY()

public:
	ULyudPhoto();
	virtual ~ULyudPhoto() override;

	static ULyudPhoto* Get(const UObject* WorldContext);
	static const FName CameraId;
	static const FName FilmId;

	/** 0 down .. 1 at the eye. */
	float RaiseAmount() const { return Raise; }
	bool IsRaised() const { return bRaised; }
	/** The camera is at the eye or on its way: the left button is the shutter's, so the hand's other uses (a bite, a
	 *  drink, the binoculars) stand back. */
	static bool IsUp(const UObject* WorldContext);
	void SetRaised(bool bUp);
	/** The focus ring's distance, metres (1e9: infinity). */
	float FocusDistance() const;
	int32 FramesLeft() const;
	bool HasFilm() const;
	/** The frame lines' size as a share of the viewport's height (width = 1.5 x that height). */
	static constexpr float FrameHeightShare = 0.72f;
	/** 1 just after the shutter, falling to 0: the viewfinder goes dark for the slow shutter. */
	float ShutterDark() const { return Dark; }

	/** Fires the shutter (the left button while raised): false with no film or no frame left. */
	bool Shoot();
	/** Winds the film back and takes it out. */
	bool Rewind();
	/** The studio's counter: prints that are ready come back, exposed films go in (StudioPrice each). */
	void UseStudio();
	/** The darkroom: starts the three baths when the pocket holds an exposed film. */
	void StartDarkroom();
	bool InDarkroom() const { return Bath >= 0; }
	/** The bath running now (0 developer, 1 stop, 2 fixer; -1 none), its seconds so far and its ideal. */
	int32 DarkroomBath() const { return Bath; }
	float DarkroomSeconds() const { return BathSeconds; }
	float DarkroomIdeal() const;
	/** The print on its line to dry after the fixer: a short beat before the darkroom gives the prints over. */
	bool IsDrying() const { return Bath >= 3; }
	/** How far the picture has come up in the tray (PhotoModel::TrayDensity of the developer's seconds so far). */
	float TrayDensityNow() const;
	/** The frame coming up in the tray (the film's sharpest), nullptr when its picture is gone or none was loaded. */
	const FSlateBrush* TrayImage() const;
	/** The film's quality as the baths have gone so far (the drying print's tone). */
	float TrayQuality() const;
	void ToggleAlbum();
	bool IsAlbumOpen() const { return Album.IsValid(); }
	/** Developer mode: every film, in the camera or the pocket or at the studio, becomes prints now. */
	void DevelopAllNow();
	PhotoModel::FState& State();
	/** A print of the album as a texture, from this game's folder (null: no such print, or its file is gone). Read from the
	 *  disk each call: the caller keeps it (the hero's room, for a print on its wall). */
	UTexture2D* LoadPrint(int32 Roll, int32 Frame);
	/** The album's prints, the newest first, as (roll, frame): at most Max. */
	void NewestPrints(int32 Max, TArray<FIntPoint>& Out);

	/** The contest's box at the club: the result of a judged contest and its prize, or the album to pick this month's print from. */
	void UseContest();
	/** The club's wall: the hero's prints that took a prize. */
	void ShowWall();
	/**
	 * The weekend fair's photo board (a city act with "open": "photo_pose", docs/weekend_fair.md "Photographs"): the hero
	 * stands behind it with his face in the hole nearer to him, and a passer-by takes a frame of him with his own camera
	 * from the lane. Needs the camera and a frame on its film (a film in the pocket goes in).
	 */
	void PoseAtBoard();
	PhotoContest::FState& Contest();
	/**
	 * For the paper: true when the hero entered the contest of that month; the place the print took, 1..6 (worked out from
	 * its score, so it is known from the 26th whether or not the hero has been to the club), and the map place it was taken at.
	 */
	static bool ContestNews(const UObject* WorldContext, int32 Year, int32 Month, int32& OutPlace, FString& OutShotPlace);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudPhoto, STATGROUP_Tickables); }
	virtual void OnGameSaving_Implementation() override;
	virtual void OnGameLoaded_Implementation() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	void StartOver();
	double NowHours() const;
	FString PhotoDir() const;
	FString PhotoFile(int32 Roll, int32 Frame) const;
	/** What stands in the frame now, into the shot; the whole frame's sharpness. */
	void LookThrough(const AHeroCharacter& Hero, const FVector& Eye, const FRotator& Look, PhotoModel::FShot& Shot);
	/** The passer-by's frame of the hero in the fair's photo board (PoseAtBoard's second step): HoleY the hole's side, cm. */
	void ShootBoard(const FTransform& Board, float HoleY);
	/** The picture itself: one capture of the view, to a jpg. bWithHero: the hero is in it (his head shown for the capture). */
	void TakePicture(const FVector& Eye, const FRotator& Look, float Sharp, const FString& File, bool bWithHero = false);
	void HandOut(const PhotoModel::FDeveloped& Got);
	/** The quest event "photo <place>" for every place the album has a print of. */
	void TellPlaces();
	void Say(const TCHAR* Key, const TArray<FStringFormatArg>& Args = TArray<FStringFormatArg>());
	void ShowAlbumPage();
	/** A sound of the camera or the album (an existing pool) at the hero's eyes. */
	void PlayPhotoSound(FName Pool, float Volume);
	/** A beat's sound (LyudPhotoFeel): now, or Cue.At seconds later; nothing for an empty cue. */
	void PlayPhotoCue(const LyudPhotoFeel::FCue& Cue);
	void OpenPages(int32 Mode);
	/** The pick mode's choice: the print Index of the open page goes to the contest. */
	void PickPrint(int32 Index);
	/** The year, month and day of the game now. */
	void Today(int32& Year, int32& Month, int32& Day) const;
	void CloseAlbum();
	void FinishDarkroom();
	/** Esc or Tab in the darkroom before the print is on the line: the film goes back in the pocket undeveloped. */
	void CancelDarkroom();
	/** Lets the tray's picture go (the texture and the brush's hold on it). */
	void FreeTray();
	/** The tray print's brush, once TrayPrint is made. */
	void ShowTray();
	/** lyud.Photo.AsyncTray: File read and decoded on a worker, TrayPrint made on the game thread when it lands (if TrayLoad is unchanged). */
	void LoadTrayAsync(const FString& File);
	void LockHero(bool bLock);
	/** The camera down at once, the view's angle given back (a screen of ours opens over it). */
	void DropCamera();
	void EnsureOverlay();
	float CaptureFov(const APlayerController& PC) const;
	/** The camera in both hands while it is up or on its way (from the chest to under the eye as it rises); let go at 0. */
	void HoldCamera(AHeroCharacter* Hero);
	void ReleaseCamera();
	/** A talk with somebody is going on (the camera comes down for it: E started one while it was raised). */
	bool InTalk();

	UPROPERTY(SaveGame)
	FString Saved;

	/** Names this game's folder of pictures (a save slot has no name of its own until it is written). */
	UPROPERTY(SaveGame)
	FString GameId;

	UPROPERTY(SaveGame)
	FString SavedContest;

	UPROPERTY()
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Target;

	/** The prints of the album page that is open. */
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> PagePrints;

	/** The darkroom's frame in the tray, loaded once when the darkroom starts and freed when it ends. */
	UPROPERTY()
	TObjectPtr<UTexture2D> TrayPrint;
	TSharedPtr<FSlateBrush> TrayBrush;
	/** Counts the tray loads started and freed: a decode that lands under another count is dropped. */
	uint32 TrayLoad = 0;

	TPimplPtr<PhotoModel::FState> Model;
	TPimplPtr<PhotoContest::FState> ContestModel;
	/** The camera's body in his hands (SM_Prop_camera) while it is raised. */
	TPimplPtr<FLyudHeldProp> CameraHands;
	/** What the open pages are: 0 the album, 1 the album to pick the contest's print from, 2 the club's wall of winners. */
	int32 AlbumMode = 0;
	TSharedPtr<SWidget> Finder;
	TSharedPtr<SWidget> Album;
	bool bRaised = false;
	float Raise = 0.f;
	float NormalFov = 0.f;
	float Dark = 0.f;
	/** After a shot with frames still on the film: seconds until the thumb has wound it on to the next one (the lever's
	 *  ratchet heard as the finder opens again); the shutter waits for it. 0: wound. */
	float WindLeft = 0.f;
	bool bWindHeard = false;
	/** The level's talk director, found the first time the camera is raised. */
	TWeakObjectPtr<ANpcTalkDirector> TalkDirector;
	double TalkSearchAt = 0.0;
	int32 FocusIndex = 0;
	int32 AlbumPage = 0;
	/** The language the album page was last built in. */
	FString AlbumLang;
	int32 Bath = -1;
	float BathSeconds = 0.f;
	float BathTimes[3] = { 0.f, 0.f, 0.f };
	/** Seconds left of the print's beat on the drying line (Bath 3). */
	float DryingLeft = 0.f;
	/** The darkroom timer's click at the bath's ideal second has been heard (once a bath). */
	bool bBathClicked = false;
	bool bLocked = false;
};

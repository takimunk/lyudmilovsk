#pragma once

#include "CoreMinimal.h"
#include "LyudSave.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "Tickable.h"
#include "World/LyudFrontEnd.h"
#include "LyudCircles.generated.h"

class AHeroCharacter;
class APlayerController;
namespace LyudCircleGuest { struct FModel; struct FEvent; struct FSeen; }

/**
 * The hero at the circles' meetings (docs/circles.md). The circles are the people's life's (docs/town_pursuits.md: the
 * Saturday anglers on the pier, the knitters by the pond, the Sunday painters, the young naturalists, the guitar at the
 * bonfire, the choir on the stage of the Vaults); this is his side of them, and nothing of theirs is moved by it.
 *
 * - The invitation. A member he comes near in town a day or two before a meeting tells him when and where (a line over
 *   their head, a note in the diary); standing by a meeting for a few seconds, he is called over.
 * - The meeting. With two or more members at it and him near: "E" to join, then three rounds, each a member's line, an
 *   "E" of his own (hold the skein, mix the paint, clap in time) and his own line. Walking away ends it; two rounds of
 *   three still count, and he may come back while they are there.
 * - What comes of it. Every member there knows him a little better (ULyudFriends::OnCircle); the first visit gives the
 *   circle's stamp (the collection "circles"), the third the circle's gift, the sixth makes him one of their own. A deed
 *   of the circle's kind done beside them (a fish landed on the pier with the anglers there, a tune at the bonfire, a new
 *   bird by the naturalists, a photograph by the painters) has a stamp of its own. Quest events: "circle <id>" for a
 *   visit, "circle_deed <id>".
 * - A reminder on the day of a meeting of a circle that asked him (the evening before for the dawn anglers); after two
 *   meetings missed they ask where he has been.
 *
 * The rules are Private/People/CircleGuestModel.h (tools/peoplesim/run.sh circles); the data and the words
 * tools/circles/build_circles.py writes (Content/PeopleData/circle_guest.json, Content/Localization/circles).
 * Console: lyud.Circles report | meet | invite | visit | reset. Developer mode: group "circles".
 */
UCLASS()
class LYUDMILOVSK_API ULyudCircles : public ULyudTownTickableSubsystem, public ILyudSaveable
{
	GENERATED_BODY()

public:
	ULyudCircles();
	virtual ~ULyudCircles() override;

	static ULyudCircles* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudCircles, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bLoaded; }

	virtual void OnGameSaving_Implementation() override;
	virtual void OnGameLoaded_Implementation() override;

	/** "E" is offered on the prompt line now (join, or a round's doing), or was taken by us this frame: others who use E
	 *  on people (a talk, a bench) step aside. */
	bool IsOffering() const;
	/** He is in a meeting's rounds. */
	bool IsInMeeting() const;
	/** What he is to a circle (its id): 0 a stranger, 1 invited, 2 a guest, 3 a regular, 4 one of their own. */
	int32 LevelOf(const FString& Circle) const;

	/** A game event (ULyudQuests::Notify): a deed of the circle he is at? */
	static void OnGameEvent(const UObject* WorldContext, FName Event, const FString& Target);

	// --- console and developer mode
	FString Report() const;
	/** The circle whose place is nearest him meets now (its members are sent there), and he is invited to it. */
	void DevMeetNow();
	void DevInviteAll();
	/** Counts a meeting of the nearest circle as he had been at it to the end (its members there or not). */
	void DevVisit();
	void DevReset();

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

	/** The model's state as a flat map ("Circles"). */
	UPROPERTY(SaveGame) TMap<FString, FString> Saved;

private:
	struct FThere
	{
		int32 Person = -1;
		AActor* Body = nullptr;
		int32 Age = 0;
	};

	void Load();
	void Bind();
	/** The hero's hand (a short touch toward the meeting) and the doing's one-shot for round words Words of circle C. */
	void DoWithHand(int32 C, int32 Words, const TArray<FThere>& There);
	int32 Today(float* Hour = nullptr, int32* Weekday = nullptr) const;
	/** The meeting he is nearest (the model's FSeen) and who of it is there with a body to speak from. */
	void Look(const AHeroCharacter* Hero, LyudCircleGuest::FSeen& Seen, TArray<FThere>& There);
	void TickTown(const AHeroCharacter* Hero, float DeltaTime);
	/** The events, with who of the nearest meeting is there (ThereIn: the people of circle ThereCircle; other circles'
	 *  events have nobody to speak or count). */
	void Handle(const TArray<LyudCircleGuest::FEvent>& Events, const TArray<FThere>& ThereIn, int32 ThereCircle);
	/** A member says a line of the circle's (line.town.circle.<id>.<What>): the leader, the youngest or whoever's turn it is. */
	void Say(int32 Circle, const FString& What, const TArray<FThere>& There);
	void SetPrompt(int32 What, int32 Circle = -1, int32 Round = 0);
	void Toast(const FText& Text) const;
	int32 NearestCircle() const;

	TPimplPtr<LyudCircleGuest::FModel> Model;
	bool bLoaded = false;
	bool bBound = false;
	bool bSavedPending = false;
	/** Per circle (the data's order): the lines the youngest there says, who leads. */
	TArray<TArray<FString>> YoungLines;
	TArray<FString> Lead;
	TArray<FString> DeedStamp;
	/** Per circle (the data's order): what it is glad of as an item's name (NAME_None nothing), made once in Load(). */
	TArray<FName> BringItem;
	FString Set;
	int32 PromptShown = 0;
	/** The frame our "E" was taken in: nobody else acts on the same press (GFrameCounter). */
	uint64 TookFrame = 0;
	/** Kept between ticks (no allocation a frame near a meeting): who of the nearest meeting is there, and the scratch. */
	TArray<FThere> ThereNow;
	TArray<FThere> LookScratch;
	/** The sim's circles (FWorld::Circles' order) to the model's index, made once in Bind(). */
	TArray<int32> SimToModel;
	/** Per circle (the data's order): its activity's "temp" range, C (Bind); the forecasts asked, by day << 8 | circle. */
	TArray<FVector2f> CircleTemp;
	TMap<int64, bool> FitsCache;
	/** The model's WeatherFits: the forecast at the meeting's hour DaysAhead days on is inside the activity's "temp". */
	bool MeetingWeatherFits(int32 C, int32 DaysAhead);
	/** The people last seen at the meeting he is in (and its circle): a meeting that breaks up under him still counts them. */
	TArray<int32> MeetingPeople;
	int32 MeetingCircle = -1;
	int32 PromptCircle = -1;
	int32 PromptRound = 0;
	FString PromptLang;
	/** While he is near no meeting the town is looked over only twice a second. */
	bool bNear = false;
	float ScanClock = 0.f;
	float SlowClock = 0.f;
	/** The town invitation: the circle whose member he is near, and for how long. */
	int32 TownCircle = -1;
	int32 TownPerson = -1;
	float TownNear = 0.f;
	int32 Turn = 0;
};

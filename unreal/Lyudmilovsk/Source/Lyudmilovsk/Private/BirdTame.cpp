#include "BirdTame.h"

#include "Transport/LyudTransport.h"
#include "BirdFeedItem.h"
#include "Animals/AnimalFriends.h"
#include "Birds/BirdBook.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "Hand/LyudHeldProp.h"
#include "Food/LyudHandUse.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudMath.h"
#include "LyudText.h"
#include "StarlingMurmuration.h"
#include "People/TownTalk.h"
#include "Audio/LyudSoundscape.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudUIStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

// the wild birds (bird-life thread) and playing as a bird (bird-flight thread): wired in when their code is in the build
#if __has_include("Birds/BirdLife.h")
#include "Birds/BirdLife.h"
#include "Birds/BirdFeeder.h"
#define LYUD_HAS_BIRDLIFE 1
#else
#define LYUD_HAS_BIRDLIFE 0
#endif
#if __has_include("Birds/BirdFlightSubsystem.h")
#include "Birds/BirdFlightSubsystem.h"
#define LYUD_HAS_BIRDFLIGHT 1
#else
#define LYUD_HAS_BIRDFLIGHT 0
#endif

const FName UBirdTameSubsystem::FeedId(TEXT("bird_feed"));

namespace
{
	/** How long the bird pecks from the palm before the view goes into it, s. */
	constexpr float EatSeconds = 2.4f;

	TAutoConsoleVariable<int32> CVarTame(TEXT("lyud.Tame"), 1,
		TEXT("Befriending birds with feed (hold out the hand, crouch). 0 switches it off: no hand, no offer to the birds."));

	TAutoConsoleVariable<int32> CVarTameLog(TEXT("lyud.Tame.Log"), 0,
		TEXT("1 logs every notice/turn/watch/call/approach/eat/flee/focus of birds near the hero (LogTemp Log). Off: only at LogTemp Verbose."));

	/** The open palm held out with the seeds: an arm's length in front, a little right, below the eyes, toward the bird;
	 *  it dips a little with a look down (not much: a palm pulled in toward the shoes offers nothing). */
	FHeroHoldPose OfferPose()
	{
		FHeroHoldPose P;
		P.Pos = FVector(54.f, 8.f, -30.f);
		P.FingerDir = FVector(1.f, -0.1f, 0.05f);
		P.PalmNormal = FVector(-0.05f, -0.1f, 1.f);
		// the fingers as the animation holds them (relaxed, a little cupped): any fold on top bent them up into a "stop"
		P.Curl = 0.f;
		P.PitchFollow = 0.25f;
		P.BlendTime = 0.8f;
		return P;
	}

	/** The bag carried at the right hip, gripped across its waist, the palm on its broad side. */
	FHeroHoldPose CarryPose()
	{
		FHeroHoldPose P;
		P.Pos = FVector(16.f, 25.f, -72.f);
		P.FingerDir = FVector(1.f, 0.f, -0.35f);
		P.PalmNormal = FVector(0.f, -1.f, 0.f);
		P.Curl = 1.f;
		P.PitchFollow = 0.f;
		P.BlendTime = 0.6f;
		// the bag in the palm's frame (X the fingers, Z out of the palm): its thickness along Z, its width along X
		FReachPrim Box;
		Box.Kind = FReachPrim::EKind::Box;
		Box.Xf = FTransform(FVector(1.5f, 0.f, ABirdFeedBag::HalfDepth + 1.7f));
		Box.Extent = FVector(ABirdFeedBag::HalfWidth, ABirdFeedBag::HalfHeight, ABirdFeedBag::HalfDepth);
		P.Shape.Prims.Add(Box);
		return P;
	}

	/** The throw (G): the hand down at the right hip, palm up and cupped, as the seeds are taken from the bag... */
	FHeroHoldPose TossGatherPose()
	{
		FHeroHoldPose P;
		P.Pos = FVector(30.f, 20.f, -58.f);
		P.FingerDir = FVector(1.f, 0.f, -0.15f);
		P.PalmNormal = FVector(0.15f, 0.f, 1.f);
		P.Curl = 0.45f;
		P.PitchFollow = 0.f;
		P.BlendTime = 0.25f;
		return P;
	}

	/** ... then swung forward and up underarm, the palm opening toward where they go. */
	FHeroHoldPose TossSwingPose()
	{
		FHeroHoldPose P;
		P.Pos = FVector(62.f, 10.f, -22.f);
		P.FingerDir = FVector(0.95f, 0.f, -0.3f);
		P.PalmNormal = FVector(0.3f, 0.f, 0.95f);
		P.Curl = 0.1f;
		P.PitchFollow = 0.2f;
		P.BlendTime = 0.16f;
		return P;
	}

	/** The throw's moments (s from G): the swing starts, the seeds leave the palm, how long they fly, the hand back. */
	constexpr float TossSwingAt = 0.32f;
	constexpr float TossReleaseAt = 0.44f;
	constexpr float TossFlight = 0.55f;
	constexpr float TossHandEnd = 0.62f;

	/** "HerringGull" -> "herring_gull" (the string tables' bird.<id>.name). */
	FString Snake(const FString& Camel)
	{
		FString Out;
		for (int32 I = 0; I < Camel.Len(); ++I)
		{
			const TCHAR C = Camel[I];
			if (FChar::IsUpper(C) && I > 0)
			{
				Out.AppendChar(TEXT('_'));
			}
			Out.AppendChar(FChar::ToLower(C));
		}
		return Out;
	}

	/** The palm's centre on the skin from the hand's bones (as HandReach measures it), world. */
	bool PalmFromBones(const AHeroCharacter* Hero, FVector& OutPalm)
	{
		const USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr;
		if (!Body || Body->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE || Body->GetBoneIndex(TEXT("middle_01_r")) == INDEX_NONE)
		{
			return false;
		}
		const FVector Wrist = Body->GetBoneLocation(TEXT("hand_r"));
		const FVector Knuckle = Body->GetBoneLocation(TEXT("middle_01_r"));
		OutPalm = Wrist + (Knuckle - Wrist) * 0.6f;
		return true;
	}
}

namespace
{
	/** The right palm's frame from the hand's bones (X the fingers, Z out of the palm the way Normal points, origin the palm's
	 *  middle on the bones), world; false without the bones. */
	bool BirdTameHandPalm(const USkeletalMeshComponent* Body, const FVector& Normal, const FVector& Finger, FTransform& Out)
	{
		// the names are made once: a call to a bird asks this every frame while the palm is held out
		static const FName HandR(TEXT("hand_r")), Middle1R(TEXT("middle_01_r")), Thumb1R(TEXT("thumb_01_r")), Pinky1R(TEXT("pinky_01_r")), Thumb3R(TEXT("thumb_03_r"));
		if (!Body || Body->GetBoneIndex(HandR) == INDEX_NONE || Body->GetBoneIndex(Middle1R) == INDEX_NONE)
		{
			return false;
		}
		const FVector Wrist = Body->GetBoneLocation(HandR), Knuckle = Body->GetBoneLocation(Middle1R);
		const FVector Fd = (Knuckle - Wrist).GetSafeNormal(UE_SMALL_NUMBER, Finger);
		FVector Across = Body->GetBoneLocation(Thumb1R) - Body->GetBoneLocation(Pinky1R);
		FVector Pn = FVector::CrossProduct(Across, Fd).GetSafeNormal(UE_SMALL_NUMBER, Normal);
		// out of the palm is the side the thumb tip is on (as HandReach measures it), whatever way the hand is turned now
		const FVector Palm = Wrist + (Knuckle - Wrist) * 0.6f;
		if (Body->GetBoneIndex(Thumb3R) != INDEX_NONE && FVector::DotProduct(Body->GetBoneLocation(Thumb3R) - Palm, Pn) < 0.f)
		{
			Pn = -Pn;
		}
		Out = FTransform(FRotationMatrix::MakeFromZX(Pn, Fd).ToQuat(), Palm);
		return true;
	}
}

namespace
{
	/** A handful flung from From to land at At (G): a seed heap that leaves the hand and spreads as it flies, gone as it lands. */
	void BirdTameTossSeeds(UWorld* World, const FVector& From, const FVector& At)
	{
		if (!World)
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		ASeedHandful* Flung = World->SpawnActor<ASeedHandful>(From, FRotator::ZeroRotator, Params);
		if (!Flung)
		{
			return;
		}
		// about a second in the air (the heap is gone 1.2 s after it leaves the hand), on a throw's arc
		constexpr double Flight = 0.95;
		const FVector Flat = FVector(At.X - From.X, At.Y - From.Y, 0.0);
		const double Up = (At.Z - From.Z + 0.5 * 980.0 * Flight * Flight) / Flight;
		Flung->Toss(Flat / Flight + FVector(0.0, 0.0, Up));
	}
}

namespace
{
	/** The eyes turned to the palm a bird comes to, as the player would: at most 35 deg/s (a slow turn doesn't frighten it:
	 *  the birds mind a view turning faster than 60), easing in over 0.4 s and out over the last degrees (it started and
	 *  stopped at the full rate, a mechanical pan). The mouse moved: the player looks himself, and the turn starts over. */
	void BirdTameEyesTo(APlayerController& PC, const FVector& Eye, const FVector& Target, float DeltaTime, float& Rate)
	{
		float MouseX = 0.f, MouseY = 0.f;
		PC.GetInputMouseDelta(MouseX, MouseY);
		if (FMath::Abs(MouseX) + FMath::Abs(MouseY) >= 0.01f)
		{
			Rate = 0.f;
			return;
		}
		const FRotator Want = (Target - Eye).Rotation();
		const FRotator Now = PC.GetControlRotation();
		const FRotator Goal(FMath::Clamp(FRotator::NormalizeAxis(Want.Pitch), -70.f, 20.f), Want.Yaw, 0.f);
		const FRotator Delta = (Goal - Now).GetNormalized();
		const float Left = (float)FMath::Max(FMath::Abs(Delta.Pitch), FMath::Abs(Delta.Yaw));
		Rate = FMath::Min3(35.f, Rate + 90.f * DeltaTime, FMath::Max(2.f, Left * 3.f));
		PC.SetControlRotation(FMath::RInterpConstantTo(Now, Goal, DeltaTime, Rate));
	}
}

/** Bottom left: what is in the hand, how much is left and what the keys do with it. */
class SLyudHeldItem : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudHeldItem) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		ChildSlot
		[
			SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(36.f, 0.f, 0.f, 36.f)).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SBorder)
				.BorderImage(LyudUI::HudBrush())
				.Padding(FMargin(10.f, 8.f, 16.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
					[
						SNew(SBox).WidthOverride(48.f).HeightOverride(48.f)
						[
							SAssignNew(Icon, SImage)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(Title, STextBlock).Font(LyudUI::Font(16, "Bold")).ColorAndOpacity(LyudUI::Text)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(Hint, STextBlock).Font(LyudUI::Font(13)).ColorAndOpacity(LyudUI::Body)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
						[
							SAssignNew(Meters, SVerticalBox).Visibility(EVisibility::Collapsed)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(BirdLabel, STextBlock).Font(LyudUI::Font(13, "Bold")).ColorAndOpacity(LyudUI::Text)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
							[
								Meter(AlertLabel, Alert, LyudUI::Bad)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
							[
								Meter(TrustLabel, Trust, LyudUI::Good)
							]
						]
					]
				]
			]
		];
	}

	/** The bird the palm is held out to: its name, how alarmed it is and how much it trusts the hero (0..1); Bird empty hides it. */
	void SetBird(const FText& Bird, float InAlert, float InTrust)
	{
		Meters->SetVisibility(Bird.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		BirdLabel->SetText(Bird);
		// the meters' words: looked up again only when the language changes (this is handed over every frame)
		if (const FString* Lang = &LyudText::Language(); Lang != MeterLanguage)
		{
			MeterLanguage = Lang;
			AlertLabel->SetText(LyudText::Get(TEXT("ui.tame.alert")));
			TrustLabel->SetText(LyudText::Get(TEXT("ui.tame.trust")));
		}
		Alert->SetPercent(FMath::Clamp(InAlert, 0.f, 1.f));
		Trust->SetPercent(FMath::Clamp(InTrust, 0.f, 1.f));
	}

	void Set(const FSlateBrush* Brush, const FText& InTitle, const FText& InHint)
	{
		Icon->SetImage(Brush);
		Title->SetText(InTitle);
		Hint->SetText(InHint);
	}

private:
	const FString* MeterLanguage = nullptr;

	static TSharedRef<SWidget> Meter(TSharedPtr<STextBlock>& Label, TSharedPtr<SProgressBar>& Bar, const FLinearColor& Color)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(80.f)
				[
					SAssignNew(Label, STextBlock).Font(LyudUI::Font(12)).ColorAndOpacity(LyudUI::Body)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(140.f).HeightOverride(7.f)
				[
					SAssignNew(Bar, SProgressBar).FillColorAndOpacity(Color).BarFillType(EProgressBarFillType::LeftToRight)
				]
			];
	}

	TSharedPtr<SVerticalBox> Meters;
	TSharedPtr<STextBlock> BirdLabel, AlertLabel, TrustLabel;
	TSharedPtr<SProgressBar> Alert, Trust;
	TSharedPtr<SImage> Icon;
	TSharedPtr<STextBlock> Title;
	TSharedPtr<STextBlock> Hint;
};

UBirdTameSubsystem* UBirdTameSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UBirdTameSubsystem>() : nullptr;
}

void UBirdTameSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Reset();
}

void UBirdTameSubsystem::Deinitialize()
{
	UnbindBirds();
	if (GlassHands.IsValid())
	{
		GlassHands->Destroy(GetWorld(), this);
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Hud)
		{
			Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
		}
	}
	Hud.Reset();
	Super::Deinitialize();
}

void UBirdTameSubsystem::Reset()
{
	if (CallId >= 0)
	{
		CancelSummon();
	}
	bWantOffer = false;
	Phase = EPhase::Idle;
	PhaseTime = 0.f;
	Focus = -1;
	ThrowT = -1.f;
	TellBirds(false);
	if (Bag)
	{
		Bag->Destroy();
		Bag = nullptr;
	}
	if (Handful)
	{
		Handful->Destroy();
		Handful = nullptr;
	}
	EndToss();
	LendLeft = 0.f;
}

void UBirdTameSubsystem::EndToss()
{
	// (cut short: a load, the world going, the tame switched off; the feed it would have put down goes with it, as a thrown
	// pile does with a load)
	if (TossSeeds && !bTossLanded)
	{
		TossSeeds->Destroy();
	}
	TossSeeds = nullptr;
	TossLand = nullptr;
	TossT = -1.f;
}

bool UBirdTameSubsystem::Toss(const FVector& At, TFunction<void(ASeedHandful*)> OnLand)
{
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!Hero || !Reach || Hero->IsHidden() || TossT >= 0.f || Phase != EPhase::Idle || IsCalling() || CVarTame.GetValueOnGameThread() == 0
		|| Reach->IsBusy() || Reach->HasOverrideHold() || Hero->IsHandTaken() || Reach->HoldTakenByOther(this))
	{
		return false;
	}
	TossT = 0.f;
	TossTarget = At;
	TossLand = MoveTemp(OnLand);
	bTossFlown = false;
	bTossLanded = false;
	// the palm held out with seeds on it: those are the ones thrown (the offer is over)
	bWantOffer = false;
	if (Handful)
	{
		TossSeeds = Handful;
		Handful = nullptr;
		OfferAt = FVector::ZeroVector;
		BirdOfferAt = FVector::ZeroVector;
	}
	// a pinch out of the bag: its paper
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("food_wrap"), Reach->IsHolding() ? Reach->HoldPalm() : Hero->GetActorLocation(), 0.4f);
	}
	return true;
}

bool UBirdTameSubsystem::LendHand(float Seconds)
{
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!Reach || !Bag || bWantOffer || TossT >= 0.f || Phase != EPhase::Idle || !Reach->HoldIsFrom(this))
	{
		return false;
	}
	Reach->ClearHold(this);
	bOwnHold = false;
	LendLeft = FMath::Clamp(Seconds, 0.1f, 2.f);
	return true;
}

void UBirdTameSubsystem::UpdateToss(AHeroCharacter* Hero, UHeroReachComponent* Reach, float DeltaTime)
{
	TossT += DeltaTime;
	static const FHeroHoldPose Gather = TossGatherPose();
	static const FHeroHoldPose Swing = TossSwingPose();
	// the hand down for the seeds and swung forward; let go of at once if a reach, an override or the bars take it
	const bool bHand = TossT < TossHandEnd && !Reach->IsBusy() && !Reach->HasOverrideHold() && !Hero->IsHandTaken();
	if (bHand)
	{
		Reach->SetHold(TossT < TossSwingAt ? Gather : Swing, this, EHeroHoldPriority::Offer);
		bOwnHold = true;
	}
	else if (bOwnHold)
	{
		Reach->ClearHold(this);
		bOwnHold = false;
	}
	UWorld* World = GetWorld();
	// the pinch on the cupped palm once it is turned up there (on the hand bone, as the offered handful)
	if (!TossSeeds && !bTossFlown && World && Reach->HoldIsFrom(this) && Reach->HoldWeight() > 0.5f)
	{
		FTransform PalmXf;
		if (BirdTameHandPalm(Hero->GetMesh(), Reach->HoldNormal(), Reach->HoldFinger(), PalmXf) && PalmXf.GetUnitAxis(EAxis::Z).Z > 0.4f)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			TossSeeds = World->SpawnActor<ASeedHandful>(PalmXf.TransformPosition(FVector(0.f, 0.f, 1.7f)), PalmXf.Rotator(), Params);
			if (TossSeeds)
			{
				TossSeeds->AttachToComponent(Hero->GetMesh(), FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
			}
		}
	}
	if (!bTossFlown && TossT >= TossReleaseAt)
	{
		// off the open palm, in an arc to where they come down (no pinch on the hand, it was too quick: from the palm's place)
		bTossFlown = true;
		const FVector From = TossSeeds ? TossSeeds->GetActorLocation() : (Reach->IsHolding() ? Reach->HoldPalm() : Hero->EyeLocation() - FVector(0.0, 0.0, 40.0));
		if (!TossSeeds && World)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			TossSeeds = World->SpawnActor<ASeedHandful>(From, FRotator::ZeroRotator, Params);
		}
		if (TossSeeds)
		{
			const FVector Velocity = (TossTarget - From) / TossFlight + FVector(0.0, 0.0, 0.5 * 980.0 * TossFlight);
			TossSeeds->Fly(Velocity, TossFlight, TossTarget);
		}
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("food_wrap"), From, 0.25f);
		}
	}
	if (bTossFlown && !bTossLanded && (!TossSeeds || TossSeeds->HasLanded() || TossT > TossReleaseAt + TossFlight + 1.f))
	{
		// down: the feed is the birds' from now (OnLand puts it into their world); the grains are its to keep
		bTossLanded = true;
		if (TossSeeds && !TossSeeds->HasLanded())
		{
			TossSeeds->LieScattered(TossTarget, 14.f);
		}
		TFunction<void(ASeedHandful*)> Land = MoveTemp(TossLand);
		TossLand = nullptr;
		ASeedHandful* Down = TossSeeds;
		TossSeeds = nullptr;
		if (Land)
		{
			Land(Down);
		}
		else if (Down)
		{
			Down->Destroy();
		}
	}
	if (bTossLanded && TossT >= TossHandEnd)
	{
		TossT = -1.f;
	}
}

// ------------------------------------------------------------------ the birds' side

void UBirdTameSubsystem::BindBirds()
{
#if LYUD_HAS_BIRDLIFE
	if (bBound)
	{
		return;
	}
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		Life->OnBirdNotice.AddDynamic(this, &UBirdTameSubsystem::HandleNotice);
		Life->OnBirdTurn.AddDynamic(this, &UBirdTameSubsystem::HandleTurn);
		Life->OnBirdWatch.AddDynamic(this, &UBirdTameSubsystem::HandleWatch);
		Life->OnBirdCall.AddDynamic(this, &UBirdTameSubsystem::HandleCall);
		Life->OnBirdApproach.AddDynamic(this, &UBirdTameSubsystem::HandleApproach);
		Life->OnBirdEat.AddDynamic(this, &UBirdTameSubsystem::HandleEat);
		Life->OnBirdFlee.AddDynamic(this, &UBirdTameSubsystem::HandleFlee);
		bBound = true;
	}
#endif
#if LYUD_HAS_BIRDFLIGHT
	if (UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(this); Flight && !bFlightBound)
	{
		Flight->OnReturnedToHero.AddUObject(this, &UBirdTameSubsystem::HandleReturnedToHero);
		bFlightBound = true;
	}
#endif
}

void UBirdTameSubsystem::UnbindBirds()
{
#if LYUD_HAS_BIRDLIFE
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		Life->OnBirdNotice.RemoveAll(this);
		Life->OnBirdTurn.RemoveAll(this);
		Life->OnBirdWatch.RemoveAll(this);
		Life->OnBirdCall.RemoveAll(this);
		Life->OnBirdApproach.RemoveAll(this);
		Life->OnBirdEat.RemoveAll(this);
		Life->OnBirdFlee.RemoveAll(this);
	}
#endif
	bBound = false;
#if LYUD_HAS_BIRDFLIGHT
	if (UBirdFlightSubsystem* Flight = UBirdFlightSubsystem::Get(this))
	{
		Flight->OnReturnedToHero.RemoveAll(this);
	}
	bFlightBound = false;
#endif
}

void UBirdTameSubsystem::TellBirds(bool bOn)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
#if LYUD_HAS_BIRDLIFE
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && (bOn || bTold))
	{
		// every frame while the palm is out: the birds read the hand's speed from the successive points
		Life->SetOffer(BirdOfferAt.IsZero() ? OfferAt : BirdOfferAt, HeldFeed(), bOn);
		if (bOn)
		{
			// a bird standing on the palm stands on the hand itself (the smoothed point above is only for the hand's speed)
			Life->SetPalmNow(OfferAt);
		}
	}
#endif
	if (bOn != bTold)
	{
		Murmurations.Reset();
		for (TActorIterator<AStarlingMurmuration> It(World); It; ++It)
		{
			It->SetFeeding(bOn);
			Murmurations.Add(*It);
		}
	}
	if (bOn)
	{
		for (const TWeakObjectPtr<AStarlingMurmuration>& M : Murmurations)
		{
			if (AStarlingMurmuration* Flock = M.Get())
			{
				Flock->SetFeedHand(OfferAt);
			}
		}
	}
	bTold = bOn;
}

void UBirdTameSubsystem::LogEvent(const TCHAR* What, int32 BirdId) const
{
#if LYUD_HAS_BIRDLIFE
	// flocks make dozens of these a second: build nothing unless someone reads it
	const bool bLogOn = CVarTameLog.GetValueOnGameThread() != 0;
	if (!bLogOn && !UE_LOG_ACTIVE(LogTemp, Verbose))
	{
		return;
	}
	// only the birds near the hero (the log is for checking a befriending, not the whole coast)
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	FBirdLifeInfo Info;
	if (Pawn && Life && Life->GetBird(BirdId, Info) && FVector::Dist2D(Info.Location, Pawn->GetActorLocation()) < 3000.f)
	{
		const float Dist = FVector::Dist2D(Info.Location, Pawn->GetActorLocation());
		const int32 Offering = IsOffering() ? 1 : 0;
		if (bLogOn)
		{
			UE_LOG(LogTemp, Log, TEXT("Tame: bird %d %s at %.0f cm, alarm %.2f trust %.2f, offering %d"), BirdId, What,
				Dist, Info.Alertness, Info.Trust, Offering);
		}
		else
		{
			UE_LOG(LogTemp, Verbose, TEXT("Tame: bird %d %s at %.0f cm, alarm %.2f trust %.2f, offering %d"), BirdId, What,
				Dist, Info.Alertness, Info.Trust, Offering);
		}
	}
#endif
}

FText UBirdTameSubsystem::BirdName(int32 BirdId) const
{
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		FBirdLifeInfo Info;
		if (Life->GetBird(BirdId, Info))
		{
			return LyudText::Get(FString::Printf(TEXT("bird.%s.name"), *Snake(Info.SpeciesId.ToString())));
		}
	}
#endif
	return LyudText::Get(TEXT("ui.tame.a_bird"));
}

bool UBirdTameSubsystem::IsNearOffer(int32 BirdId) const
{
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		FBirdLifeInfo Info;
		// the events of birds far off (another flock across the bay) are not the player's business
		return Life->GetBird(BirdId, Info) && FVector::Dist(Info.Location, OfferAt) < 2500.f;
	}
#endif
	return false;
}

void UBirdTameSubsystem::Say(const TCHAR* Key, int32 BirdId, float Seconds)
{
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, BirdId >= 0 ? LyudText::Get(Key, { FStringFormatArg(BirdName(BirdId).ToString()) }) : LyudText::Get(Key));
		SayLeft = Seconds;
	}
}

void UBirdTameSubsystem::HandleNotice(int32 BirdId)
{
	LogEvent(TEXT("notice"), BirdId);
	if (IsOffering() && Focus < 0 && IsNearOffer(BirdId))
	{
		Focus = BirdId;
		Say(TEXT("ui.tame.notice"), BirdId);
	}
}

void UBirdTameSubsystem::HandleTurn(int32 BirdId)
{
	LogEvent(TEXT("turn"), BirdId);
	if (IsOffering() && (Focus < 0 || Focus == BirdId) && IsNearOffer(BirdId))
	{
		Focus = BirdId;
		Say(TEXT("ui.tame.turn"), BirdId);
	}
}

void UBirdTameSubsystem::HandleWatch(int32 BirdId)
{
	LogEvent(TEXT("watch"), BirdId);
	if (IsOffering() && Focus == BirdId)
	{
#if LYUD_HAS_BIRDLIFE
		// it looks, but this is not its food (Content/BirdsData/feeds.json): it won't come for it
		FBirdLifeInfo Info;
		if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && Life->GetBird(BirdId, Info)
			&& LyudBirdFeeds::Like(HeldFeed(), Info.SpeciesId) < 0.3f)
		{
			Say(TEXT("ui.tame.dislike"), BirdId, 4.f);
			return;
		}
#endif
		Say(TEXT("ui.tame.watch"), BirdId, 4.f);
	}
}

void UBirdTameSubsystem::HandleCall(int32 BirdId)
{
	LogEvent(TEXT("call"), BirdId);
	if (IsOffering() && Focus == BirdId)
	{
		Say(TEXT("ui.tame.call"), BirdId);
	}
}

void UBirdTameSubsystem::HandleApproach(int32 BirdId)
{
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && IsNearOffer(BirdId))
	{
		// a bird coming to the hand is one the hero has met, whether it eats or not
		FBirdLifeInfo Info;
		if (ULyudBirdBook* Book = ULyudBirdBook::Get(this); Book && Life->GetBird(BirdId, Info))
		{
			Book->NoteSeen(this, Info.SpeciesId, Info.bFemale, TEXT("hand"), Info.Location);
		}
	}
#endif
	if (IsOffering() && IsNearOffer(BirdId))
	{
		bApproaching = true;
	}
	LogEvent(TEXT("approach"), BirdId);
	if (IsOffering() && IsNearOffer(BirdId))
	{
		Focus = BirdId;
		Say(TEXT("ui.tame.approach"), BirdId);
	}
}

void UBirdTameSubsystem::HandleEat(int32 BirdId)
{
	LogEvent(TEXT("eat"), BirdId);
	if (Phase == EPhase::Calling)
	{
		if (BirdId == CallId)
		{
			// the called bird is on the palm: a moment with it, then the view goes into it
			Focus = BirdId;
			Phase = EPhase::Eating;
			bCalled = true;
			PhaseTime = 0.f;
			Say(TEXT("ui.tame.summon_arrived"), BirdId);
			RemarkNear();
		}
		return;
	}
	if (!IsOffering() || Phase != EPhase::Idle)
	{
		return;
	}
	Focus = BirdId;
	Phase = EPhase::Eating;
	PhaseTime = 0.f;
	EatFeed = HeldFeed();
	Say(TEXT("ui.tame.eat"), BirdId);
	RemarkNear();
}

void UBirdTameSubsystem::RemarkNear()
{
	// somebody near who sees the bird on his hand says a word (the town talk's onlooker moment, "watch"): now and then, never
	// a chorus, and nobody from across the square
	const UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	if (!World || !Pawn || !Talk || World->GetTimeSeconds() < NextRemarkAt)
	{
		return;
	}
	NextRemarkAt = World->GetTimeSeconds() + 12.0;
	AActor* Speaker = nullptr;
	const int32 Person = Talk->NearestSpeaker(Speaker);
	if (Speaker && FVector::Dist2D(Speaker->GetActorLocation(), Pawn->GetActorLocation()) < 900.0 && Talk->SayEvent(Speaker, TEXT("watch"), Person))
	{
		NextRemarkAt = World->GetTimeSeconds() + 150.0;
	}
}

void UBirdTameSubsystem::HandleFlee(int32 BirdId)
{
	if (Focus == BirdId)
	{
		bApproaching = false;
	}
	LogEvent(TEXT("flee"), BirdId);
	if (Focus == BirdId && Phase == EPhase::Idle)
	{
		Say(TEXT("ui.tame.flee"), BirdId);
		Focus = -1;
	}
	// scared off the palm while it ate (a fast turn of the view): the meal is over, nothing eaten, nobody befriended
	// (the eating ran on by its clock alone: the feed went, the journal wrote it tamed and the view jumped into a bird
	// already twenty metres away)
	else if (Focus == BirdId && Phase == EPhase::Eating && !bCalled)
	{
		Phase = EPhase::Idle;
		PhaseTime = 0.f;
		EatFeed = NAME_None;
		Focus = -1;
		Say(TEXT("ui.tame.flee"), BirdId);
	}
}

void UBirdTameSubsystem::HandleReturnedToHero(APawn* Pawn)
{
	// back in the hero, where he crouched: he stands up with an empty palm
	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
	{
		Hero->SetCrouchToggled(false);
		Hero->SetViewZoom(1.f);
		if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
		{
			Reach->ClearHold(this);
		}
	}
	Phase = EPhase::Idle;
	bWantOffer = false;
	bCalled = false;
	CallId = -1;
	Focus = -1;
}

void UBirdTameSubsystem::Eaten()
{
	// one handful is gone (a called bird came for the hand, not the feed); the camera goes into the bird
	const int32 Bird = Focus;
	if (ULyudInventory* Inv = ULyudInventory::Get(this); Inv && !bCalled)
	{
		// the handful it ate, even if the feed was put away from the hand (Tab) while it pecked
		Inv->Remove(EatFeed.IsNone() ? HeldFeed() : EatFeed);
	}
	EatFeed = NAME_None;
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		FBirdLifeInfo Info;
		if (ULyudBirdBook* Book = ULyudBirdBook::Get(this); Book && Life->GetBird(Bird, Info))
		{
			Book->NoteTamed(this, Bird, Info.SpeciesId, Info.bFemale, Info.Location);
		}
	}
#endif
	bWantOffer = false;
	TellBirds(false);
	if (Handful)
	{
		Handful->Destroy();
		Handful = nullptr;
	}
	UE_LOG(LogTemp, Log, TEXT("Tame: bird %d befriended"), Bird);
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	SayLeft = 0.f;
	bool bBird = false;
#if LYUD_HAS_BIRDFLIGHT
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	bBird = PC && UBirdFlightSubsystem::BecomeBird(PC, Bird);
#endif
	Phase = bBird ? EPhase::Bird : EPhase::Idle;
	if (!bBird)
	{
		Focus = -1;
#if LYUD_HAS_BIRDLIFE
		if (bCalled)
		{
			if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
			{
				Life->CancelSummon();
			}
		}
#endif
		bCalled = false;
		CallId = -1;
	}
}

// ------------------------------------------------------------------ the hero's side

bool UBirdTameSubsystem::IsOffering() const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const UHeroReachComponent* Reach = Hero ? Hero->FindComponentByClass<UHeroReachComponent>() : nullptr;
	return bWantOffer && Handful && Reach && Reach->HoldIsFrom(this) && Reach->HoldWeight() > 0.95f && !Reach->IsBusy();
}

FName UBirdTameSubsystem::HeldFeed() const
{
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	const FName Id = Inv ? Inv->EquippedItem() : FName();
	const FLyudItemDef* Def = ULyudInventory::FindDef(Id);
	return Def && Def->Kind == ELyudItemKind::Feed ? Id : FName();
}

bool UBirdTameSubsystem::SetOffering(bool bOn)
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (bOn && Inv && HeldFeed().IsNone())
	{
		// nothing in the hand: the seeds from the pocket, else any other feed there
		FName Any = Inv->Count(FeedId) > 0 ? FeedId : FName();
		for (const TPair<FName, int32>& It : Inv->Held())
		{
			const FLyudItemDef* Def = ULyudInventory::FindDef(It.Key);
			if (Any.IsNone() && Def && Def->Kind == ELyudItemKind::Feed)
			{
				Any = It.Key;
			}
		}
		if (!Any.IsNone())
		{
			Inv->Equip(Any);
		}
	}
	if (bOn && (!Inv || HeldFeed().IsNone()))
	{
		Say(TEXT("ui.tame.nofeed"), -1);
		return false;
	}
	bWantOffer = bOn;
	return true;
}

void UBirdTameSubsystem::DebugGiveFeed(int32 Handfuls)
{
	if (ULyudInventory* Inv = ULyudInventory::Get(this))
	{
		Inv->Add(FeedId, FMath::Max(Handfuls, 1));
		Inv->Equip(FeedId);
	}
}

void UBirdTameSubsystem::UpdateHand(AHeroCharacter* Hero, float DeltaTime)
{
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Reach || !Inv)
	{
		return;
	}
	if (IsCalling())
	{
		UpdateCall(Hero, DeltaTime);
		return;
	}
	if (LendLeft > 0.f)
	{
		// lent to a touch (the feeder's pour): the bag goes with the hand, the carry comes back after
		LendLeft -= DeltaTime;
		if (LendLeft > 0.f && Bag && !Reach->IsBusy())
		{
			return;
		}
		LendLeft = 0.f;
	}
	if (TossT >= 0.f)
	{
		// a throw has the hand (the bag is not drawn at the hip meanwhile)
		UpdateToss(Hero, Reach, DeltaTime);
		if (Bag)
		{
			Bag->Destroy();
			Bag = nullptr;
		}
		if (TossT >= 0.f)
		{
			return;
		}
	}
	const bool bEquipped = !HeldFeed().IsNone();
	if (!bEquipped)
	{
		bWantOffer = false;
	}
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// a move of the hand (buying a drink, drinking) takes it over; the feed waits in the pocket meanwhile (and while the hand is
	// on a bike's bars, a ladder's rungs or swimming: the bag rode on the bar, the seeds sat on the rung)
	// ... and while another system keeps the hand's hold (a snagged kite's line in the fist): one thing in the hand at a time
	// ... save the feeder's own moment with the bag: tipped over its tray as a handful goes in (UBirdFeederSubsystem::TickPour),
	// the bag stays in the hand and the hold under it
#if LYUD_HAS_BIRDLIFE
	const UBirdFeederSubsystem* Feeders = UBirdFeederSubsystem::Get(this);
	const bool bPouring = Feeders && Reach->OverrideIsFrom(Feeders);
#else
	const bool bPouring = false;
#endif
	// (and its own swing of a throw, G: the bag stays in the hand that scatters from it)
	const bool bThrowing = ThrowT >= 0.f && Reach->OverrideIsFrom(this);
	const bool bFree = !Reach->IsBusy() && (!Reach->HasOverrideHold() || bPouring || bThrowing) && !Hero->IsHandTaken() && !Reach->HoldTakenByOther(this) && !Hero->IsHidden();
	// in a cable-car cabin the bag may be carried, but no palm is held out to birds through its walls
	const ULyudTransportSubsystem* Cable = ULyudTransportSubsystem::Get(GetWorld());
	const bool bInCabin = Cable && Cable->IsSeated();
	const bool bOffer = bEquipped && bWantOffer && bFree && !bInCabin;
	const bool bCarry = bEquipped && (!bWantOffer || bInCabin) && bFree;
	// made once: the carry pose holds an array (the bag's shape), and this runs every frame the feed is out
	static const FHeroHoldPose OfferHold = OfferPose();
	static const FHeroHoldPose CarryHold = CarryPose();
	if (bOffer)
	{
		Reach->SetHold(OfferHold, this, EHeroHoldPriority::Offer);
	}
	else if (bCarry)
	{
		Reach->SetHold(CarryHold, this, EHeroHoldPriority::Carry);
	}
	else if (bOwnHold)
	{
		// only its own hold: the kite's reel is held through the same component and was let go here every frame
		Reach->ClearHold(this);
	}
	bOwnHold = bOffer || bCarry;

	// what the hand shows: the bag while carried, the handful while held out
	// (they are fixed on the hand where its palm is when they appear)
	const bool bShowBag = bCarry && (Reach->HoldIsFrom(this) || ((bPouring || bThrowing) && Bag)) && Reach->HoldWeight() > 0.95f;
	// the seeds as soon as the palm, coming out, is turned up. The palm's bones are read only when that is the question:
	// this runs every frame the hero is about, and the hand is held out with seeds only now and then
	auto PalmUp = [&]()
	{
		FTransform PalmNow;
		return BirdTameHandPalm(Hero->GetMesh(), Reach->HoldNormal(), Reach->HoldFinger(), PalmNow) && PalmNow.GetUnitAxis(EAxis::Z).Z > 0.5f;
	};
	const bool bShowSeeds = bOffer && Reach->HoldIsFrom(this) && Reach->HoldWeight() > 0.5f && (Handful || PalmUp());
	if (bShowBag && !Bag)
	{
		Bag = World->SpawnActor<ABirdFeedBag>(Reach->HoldPalm(), FRotator::ZeroRotator, Params);
	}
	else if (!bShowBag && Bag)
	{
		Bag->Destroy();
		Bag = nullptr;
	}
	SpillCooldown = FMath::Max(0.f, SpillCooldown - DeltaTime);
	if (bShowSeeds && !Handful && SpillCooldown <= 0.f)
	{
		Handful = World->SpawnActor<ASeedHandful>(Reach->HoldPalm(), FRotator::ZeroRotator, Params);
		// shaken out of the bag onto the palm: a rustle (the handful is made again only after a spill's cooldown)
		if (ULyudSoundscapeSubsystem* Sound = Handful ? ULyudSoundscapeSubsystem::Get(this) : nullptr)
		{
			Sound->PlayEffect(TEXT("food_wrap"), Reach->HoldPalm(), 0.4f);
		}
	}
	else if (!bShowSeeds && Handful && Phase != EPhase::Eating)
	{
		// the palm tipped over the feeder's tray: what lay on it goes in (falls off the hand) instead of vanishing
		if (bPouring && Handful->GetAttachParentActor())
		{
			Handful->Spill();
			SpillCooldown = 0.6f;
		}
		else
		{
			Handful->Destroy();
		}
		Handful = nullptr;
	}
	if (!Handful)
	{
		BirdOfferAt = FVector::ZeroVector;
		OfferAt = FVector::ZeroVector;
	}

	// the bag and the seeds ride on the hand bone (attached once, where the hand's own palm is), so they move with the hand
	// in the same frame: placed from last frame's bones they trailed a fast hand by a frame and vanished from it on a jerk
	const FVector N = Reach->HoldNormal();
	const FVector F = Reach->HoldFinger();
	USkeletalMeshComponent* Body = Hero->GetMesh();
	auto AttachToPalm = [Body, N, F](AActor* Item, const FVector& Offset, bool bAcross)
	{
		FTransform PalmXf;
		if (!Item || Item->GetAttachParentActor() || !BirdTameHandPalm(Body, N, F, PalmXf))
		{
			return;
		}
		// Offset: the item's middle in the palm's frame (fingers, across, out of the palm). A bag lies across the palm: its
		// thickness (X) out of the palm, its width (Y) along the fingers, its top (Z) across
		const FQuat Rot = bAcross ? FRotationMatrix::MakeFromXY(PalmXf.GetUnitAxis(EAxis::Z), PalmXf.GetUnitAxis(EAxis::X)).ToQuat() : PalmXf.GetRotation();
		Item->SetActorTransform(FTransform(Rot, PalmXf.TransformPosition(Offset)));
		Item->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, TEXT("hand_r"));
		// lit as the hand is (the sky switches the hero's channels only when he goes in or out, so an item attached
		// outdoors would otherwise stay on channel 0 and miss the sun)
		TInlineComponentArray<UPrimitiveComponent*> Prims(Item);
		for (UPrimitiveComponent* P : Prims)
		{
			P->SetLightingChannels(Body->LightingChannels.bChannel0, Body->LightingChannels.bChannel1, Body->LightingChannels.bChannel2);
		}
	};
	if (Bag)
	{
		AttachToPalm(Bag, FVector(1.5f, 0.f, ABirdFeedBag::HalfDepth + 1.7f), true);
	}
	// a palm turned over (a jerk of the hand, the arm swung round) spills what is on it; a fresh handful from the bag
	// appears once it is up again (the bag holds plenty: no handful is used up)
	if (Handful && Phase != EPhase::Eating && Handful->GetAttachParentActor() && Handful->GetActorUpVector().Z < 0.25f)
	{
		Handful->Spill();
		Handful = nullptr;
		BirdOfferAt = FVector::ZeroVector;
		SpillCooldown = 0.6f;
	}
	if (Handful)
	{
		AttachToPalm(Handful, FVector(0.f, 0.f, 1.7f), false);
		OfferAt = Handful->GetActorLocation();
		// what the birds are told: the palm smoothed over ~0.1 s, so the frame-to-frame wobble of the bones and uneven frame
		// times (a 3 ms frame after a 100 ms one) don't read as a hand jerked at the bird; a steady move keeps its speed
		BirdOfferAt = BirdOfferAt.IsZero() ? OfferAt : FMath::VInterpTo(BirdOfferAt, OfferAt, DeltaTime, 10.f);
	}

	// a bird coming to the palm: the eyes go to the palm, slowly (a slow turn doesn't frighten it), unless the player looks
	// somewhere himself
	APlayerController* EyesPC = Cast<APlayerController>(Hero->GetController());
	if ((bApproaching || Phase == EPhase::Eating) && Handful && EyesPC)
	{
		BirdTameEyesTo(*EyesPC, Hero->EyeLocation(), OfferAt + FVector(0.f, 0.f, 6.f), DeltaTime, EyesRate);
	}
	else
	{
		EyesRate = 0.f;
	}
	if (!IsOffering() && Phase != EPhase::Eating)
	{
		bApproaching = false;
	}
	if (Phase != EPhase::Eating)
	{
		Hero->SetViewZoom(1.f);
	}

	if (Phase == EPhase::Eating)
	{
		// the bird pecks the heap down for a moment, looked at closely (the view narrows onto the palm), then the view
		// goes into it
		PhaseTime += DeltaTime;
		Hero->SetViewZoom(0.55f);
		if (Handful)
		{
			Handful->SetLeft(1.f - 0.5f * FMath::Clamp(PhaseTime / EatSeconds, 0.f, 1.f));
		}
		TellBirds(true);
		if (PhaseTime >= EatSeconds)
		{
			Eaten();
		}
		return;
	}
	TellBirds(IsOffering());
	if (!IsOffering() && Phase == EPhase::Idle)
	{
		Focus = -1;
	}
}

void UBirdTameSubsystem::UpdateHud(AHeroCharacter* Hero)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	const ULyudInventory* Inv = ULyudInventory::Get(this);
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// (not while his hand is on something else: bars, rungs, a dinghy's tiller; the keys of the hint do nothing then)
	const bool bShow = Hero && Inv && UI && !UI->IsOpen() && !Inv->EquippedItem().IsNone() && Phase != EPhase::Bird && !Hero->IsHandTaken();
	if (!Viewport)
	{
		return;
	}
	if (!bShow)
	{
		if (Hud)
		{
			Viewport->RemoveViewportWidgetContent(Hud.ToSharedRef());
			Hud.Reset();
		}
		return;
	}
	if (!Hud)
	{
		Hud = SNew(SLyudHeldItem);
		Viewport->AddViewportWidgetContent(Hud.ToSharedRef(), 55);
		HudItem = NAME_None;     // a new widget: filled below
	}
	const FName Id = Inv->EquippedItem();
	const int32 Count = Inv->Count(Id);
	// calling a friend holds the empty palm out too (F lowers it)
	static const TCHAR* const HintKeys[] = { TEXT("ui.held.hint_out"), TEXT("ui.held.hint_crouched"), TEXT("ui.held.hint") };
	const int32 Hint = bWantOffer || IsCalling() ? 0 : Hero->bIsCrouched ? 1 : 2;
	const FSlateBrush* Brush = UI->IconBrush(Id);
	// the birds that spotted the feed and came for it (they wait round the hero, docs/bird_taming.md "Birds come to the feed")
	int32 Waiting = 0;
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		Waiting = FMath::Max(0, Life->NumAtFeed(false));
	}
#endif
	// the texts are formatted only when something in them changes (the item, its count, the hint, the waiting birds, the language)
	if (Id != HudItem || Count != HudCount || Hint != HudHint || Waiting != HudWaiting || Brush != HudBrush || LyudText::Language() != HudLanguage)
	{
		HudItem = Id;
		HudCount = Count;
		HudHint = Hint;
		HudWaiting = Waiting;
		HudBrush = Brush;
		HudLanguage = LyudText::Language();
		const FText Title = LyudText::Get(TEXT("ui.held.item"), { FStringFormatArg(ULyudInventory::ItemName(Id).ToString()), FStringFormatArg(Count) });
		FText HintText = LyudText::Get(HintKeys[Hint]);
		if (Waiting > 0)
		{
			HintText = FText::FromString(HintText.ToString() + TEXT("\n") + LyudText::Get(TEXT("ui.held.waiting"), { FStringFormatArg(Waiting) }).ToString());
		}
		Hud->Set(Brush, Title, HintText);
	}
	// the bird the palm is held out to: how it feels about the hero, so creeping can be judged
	FText Bird;
	float Alert = 0.f, Trust = 0.f;
#if LYUD_HAS_BIRDLIFE
	if (const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && bWantOffer && Focus >= 0)
	{
		FBirdLifeInfo Info;
		if (Life->GetBird(Focus, Info))
		{
			// formatted again only for another species or language (a key built, looked up and formatted every frame)
			if (Info.SpeciesId != HudBirdSpecies || HudBirdName.IsEmpty() || LyudText::Language() != HudBirdLanguage)
			{
				HudBirdSpecies = Info.SpeciesId;
				HudBirdLanguage = LyudText::Language();
				HudBirdName = BirdName(Focus);
			}
			Bird = HudBirdName;
			Alert = Info.Alertness;
			Trust = Info.Trust;
		}
	}
#endif
	Hud->SetBird(Bird, Alert, Trust);
	LogTimer -= World->GetDeltaSeconds();
	if (bWantOffer && LogTimer <= 0.f)
	{
		LogTimer = 1.f;
		if (!Bird.IsEmpty())
		{
			LogEvent(TEXT("focus"), Focus);
		}
	}
}

void UBirdTameSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	if (CVarTame.GetValueOnGameThread() == 0)
	{
		if (bWantOffer || Bag || Handful || bTold)
		{
			Reset();
			if (AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
			{
				if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
				{
					Reach->ClearHold(this);
					Reach->ClearOverrideHold(this);
				}
			}
		}
		ReleaseGlassHands();
		UpdateHud(nullptr);
		return;
	}
	BindBirds();
	AHeroCharacter* Hero = Cast<AHeroCharacter>(PC->GetPawn());
	if (!Hero || Hero->IsHidden())
	{
		// flying as the bird (or sitting at the computer): the hero's hand waits as it was
		ReleaseGlassHands();
		UpdateHud(nullptr);
		// (but a word said to the hero does not stay on the screen: its countdown below is skipped here)
		if (SayLeft > 0.f)
		{
			SayLeft = 0.f;
			if (ULyudInventoryUI* SayUI = ULyudInventoryUI::Get(this)) { SayUI->SetPrompt(this, FText::GetEmpty()); }
		}
		return;
	}
	if (Phase == EPhase::Bird)
	{
		// back in the hero without the flight's event (the flight code went another way)
		HandleReturnedToHero(Hero);
	}

	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
	const bool bInUI = (UI && UI->IsOpen()) || (Menu && Menu->IsOpen());
	// F at a cat or a dog with a treat for it is the animal's: the seeds are not pulled out of the pocket with it (only while
	// the animal's line is the one showing: under another line, a bench's or a fruit's, the animal does nothing with F either,
	// and the press was lost to both)
	const UAnimalFriendSubsystem* AnimalFriends = UAnimalFriendSubsystem::Get(this);
	const bool bAnimalTakesF = AnimalFriends && AnimalFriends->TakesF() && (!UI || UI->PromptAllows(AnimalFriends));
	if (!bInUI && !PC->IsMoveInputIgnored() && PC->WasInputKeyJustPressed(EKeys::F) && Phase == EPhase::Calling)
	{
		CancelSummon(TEXT("ui.tame.summon_stop"));
	}
	else if (!bInUI && !PC->IsMoveInputIgnored() && PC->WasInputKeyJustPressed(EKeys::F) && Phase == EPhase::Idle
		&& (bWantOffer || !bAnimalTakesF))
	{
		SetOffering(!bWantOffer);
	}
	UpdateBinoculars(DeltaTime);
	UpdateGlassHands(Hero);
	DriveDebugWalk(Hero, DeltaTime);
	UpdateThrow(Hero, DeltaTime);
	UpdateHand(Hero, DeltaTime);
	UpdateHud(Hero);
	if (SayLeft > 0.f)
	{
		SayLeft -= DeltaTime;
		if (SayLeft <= 0.f)
		{
			if (ULyudInventoryUI* UI2 = ULyudInventoryUI::Get(this))
			{
				UI2->SetPrompt(this, FText::GetEmpty());
			}
		}
	}
}

// ------------------------------------------------------------------ a handful thrown (G)

void UBirdTameSubsystem::OnFeedThrown(const FVector& At)
{
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!Reach || !PC)
	{
		return;
	}
	const FTransform Frame(FRotator(0.0, PC->GetControlRotation().Yaw, 0.0), Hero->EyeLocation());
	// a fistful out of the bag: its paper's rustle (the throw went in silence, and nothing left the hand: a pile appeared
	// three metres off)
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("food_wrap"), Frame.TransformPosition(FVector(20.0, 22.0, -60.0)), 0.45f);
	}
	ThrowAt = At;
	// the arm swings it from the bag carried at the hip; with the palm out to a bird (or one on it, or a friend called) the
	// palm stays as it is and the seeds leave from beside it, as from the other hand
	if (Phase == EPhase::Idle && !bWantOffer && bOwnHold && Reach->HoldIsFrom(this) && !Reach->IsBusy() && !Reach->HasOverrideHold()
		&& !Hero->IsHandTaken())
	{
		ThrowT = 0.f;
		bThrowLet = false;
		return;
	}
	BirdTameTossSeeds(GetWorld(), Frame.TransformPosition(FVector(40.0, -18.0, -45.0)), At);
}

void UBirdTameSubsystem::UpdateThrow(AHeroCharacter* Hero, float DeltaTime)
{
	if (ThrowT < 0.f)
	{
		return;
	}
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	ThrowT += DeltaTime;
	// back by the hip, then forward and out, the bag's mouth tipping up as the seeds fly; over in 0.6 s
	constexpr float Back = 0.16f, Let = 0.32f, End = 0.6f;
	if (!Reach || !PC || ThrowT >= End || Reach->IsBusy() || Hero->IsHandTaken() || Hero->IsHidden()
		|| (Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this)))
	{
		ThrowT = -1.f;
		if (Reach)
		{
			Reach->ClearOverrideHold(this);
		}
		return;
	}
	// the carry pose's place (CarryPose), the swing back and the end of the throw, in the look's yaw frame from the eyes
	const FVector CarryAt(16.0, 25.0, -72.0), BackAt(2.0, 27.0, -66.0), OutAt(56.0, 12.0, -36.0);
	const FVector CarryFingers(1.0, 0.0, -0.35), BackFingers(0.5, 0.0, -0.85), OutFingers(1.0, 0.0, 0.15);
	const FVector CarryPalm(0.0, -1.0, 0.0), OutPalm(0.15, -0.55, 0.8);
	static const FHeroHoldPose Carry = CarryPose();
	FHeroHoldPose H = Carry;
	if (ThrowT < Back)
	{
		const double K = LyudMath::Ease(ThrowT / Back);
		H.Pos = FMath::Lerp(CarryAt, BackAt, K);
		H.FingerDir = FMath::Lerp(CarryFingers, BackFingers, K).GetSafeNormal();
		H.PalmNormal = CarryPalm;
	}
	else
	{
		const double K = LyudMath::Ease((ThrowT - Back) / (Let - Back));
		H.Pos = FMath::Lerp(BackAt, OutAt, K);
		H.FingerDir = FMath::Lerp(BackFingers, OutFingers, K).GetSafeNormal();
		H.PalmNormal = FMath::Lerp(CarryPalm, OutPalm, K).GetSafeNormal();
	}
	H.PitchFollow = 0.f;
	H.BlendTime = 0.12f;
	Reach->SetOverrideHold(H, this, EHeroHoldPriority::Offer);
	if (!bThrowLet && ThrowT >= Let)
	{
		bThrowLet = true;
		BirdTameTossSeeds(GetWorld(), Reach->HoldPalm() + Reach->HoldNormal() * 6.0, ThrowAt);
	}
}

// ------------------------------------------------------------------ calling a befriended bird (the diary)

bool UBirdTameSubsystem::Summon(int32 BirdId)
{
#if LYUD_HAS_BIRDLIFE
	UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	FBirdLifeInfo Info;
	if (!Life || !Hero || Hero->IsHidden() || !Life->GetBird(BirdId, Info))
	{
		Say(TEXT("ui.tame.summon_cant"), -1);
		return false;
	}
	// a friend from a save made before the ids stopped moving with the date (the autumn stragglers): its id may now be a
	// bird of another species, which must not come to the hand in its place
	// (the id's new bird, palm-fed since, is a friend of its own under the same id: that one may come)
	if (const ULyudBirdBook* Book = ULyudBirdBook::Get(this); Book && Book->FindFriend(BirdId))
	{
		const FName CalledSpecies = Info.SpeciesId;
		if (!Book->Friends.ContainsByPredicate([BirdId, CalledSpecies](const FLyudBirdFriend& F) { return F.BirdId == BirdId && F.Species == CalledSpecies; }))
		{
			Say(TEXT("ui.tame.summon_cant"), -1);
			return false;
		}
	}
	if (Life->IsBirdAway(BirdId))
	{
		Say(TEXT("ui.tame.summon_away"), BirdId);
		return false;
	}
	// under a roof the bird can't get to the hand
	if (const ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this); Sound && Sound->GetOutdoors() < 0.5f)
	{
		Say(TEXT("ui.tame.summon_indoors"), BirdId);
		return false;
	}
	if (Phase != EPhase::Idle)
	{
		return false;
	}
	bWantOffer = false;
	if (Handful)
	{
		Handful->Destroy();
		Handful = nullptr;
	}
	// the palm is empty: the bag carried in it goes back to the pocket (UpdateHand isn't run while calling)
	if (Bag)
	{
		Bag->Destroy();
		Bag = nullptr;
	}
	TellBirds(false);
	CallId = BirdId;
	CallTime = 0.f;
	bCalled = false;
	Phase = EPhase::Calling;
	Focus = BirdId;
	// the bird answers as soon as the hand is out; until then it is told where the hero is
	OfferAt = Hero->EyeLocation() + FRotator(0.f, Hero->GetControlRotation().Yaw, 0.f).Vector() * 54.f - FVector(0.f, 0.f, 30.f);
	if (!Life->SummonBird(BirdId, OfferAt))
	{
		Phase = EPhase::Idle;
		CallId = -1;
		Focus = -1;
		Say(TEXT("ui.tame.summon_cant"), -1);
		return false;
	}
	Say(TEXT("ui.tame.summon"), BirdId, 5.f);
	UE_LOG(LogTemp, Log, TEXT("Tame: calling bird %d (%s) from %.0f m"), BirdId, *Info.SpeciesId.ToString(), FVector::Dist(Info.Location, OfferAt) / 100.f);
	return true;
#else
	return false;
#endif
}

void UBirdTameSubsystem::CancelSummon(const TCHAR* SayKey)
{
#if LYUD_HAS_BIRDLIFE
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this))
	{
		Life->CancelSummon();
	}
#endif
	const int32 Was = CallId;
	if (Phase == EPhase::Calling || (Phase == EPhase::Eating && bCalled))
	{
		Phase = EPhase::Idle;
	}
	CallId = -1;
	bCalled = false;
	Focus = -1;
	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Hero->SetViewZoom(1.f);
		if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
		{
			Reach->ClearHold(this);
		}
	}
	if (SayKey)
	{
		Say(SayKey, Was);
	}
}

void UBirdTameSubsystem::UpdateCall(AHeroCharacter* Hero, float DeltaTime)
{
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Reach)
	{
		return;
	}
	// the empty palm held out, as with the seeds; a move of the hand (a drink) gives up the call
	const ULyudTransportSubsystem* Cable = ULyudTransportSubsystem::Get(GetWorld());
	if (Reach->IsBusy() || Reach->HasOverrideHold() || Reach->HoldTakenByOther(this) || Hero->IsHandTaken() || Hero->IsHidden() || (Cable && Cable->IsSeated()))
	{
		CancelSummon(TEXT("ui.tame.summon_stop"));
		return;
	}
	static const FHeroHoldPose CallHold = OfferPose();
	Reach->SetHold(CallHold, this, EHeroHoldPriority::Offer);
	bOwnHold = true;
	FTransform PalmNow;
	if (Reach->HoldIsFrom(this) && Reach->HoldWeight() > 0.5f && BirdTameHandPalm(Hero->GetMesh(), Reach->HoldNormal(), Reach->HoldFinger(), PalmNow))
	{
		// where the bird's feet go: on the skin of the palm
		OfferAt = PalmNow.TransformPosition(FVector(0.f, 0.f, 1.2f));
	}
#if LYUD_HAS_BIRDLIFE
	UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	if (!Life || !Life->SummonBird(CallId, OfferAt))
	{
		CancelSummon(TEXT("ui.tame.summon_cant"));
		return;
	}
	FBirdLifeInfo Info;
	const bool bNear = Life->GetBird(CallId, Info) && FVector::Dist(Info.Location, OfferAt) < 1500.f;
#else
	const bool bNear = false;
#endif
	// the eyes follow it in the last metres (slowly; the mouse wins)
	if (APlayerController* PC = Cast<APlayerController>(Hero->GetController()); PC && (bNear || Phase == EPhase::Eating))
	{
		BirdTameEyesTo(*PC, Hero->EyeLocation(), OfferAt + FVector(0.f, 0.f, 6.f), DeltaTime, EyesRate);
	}
	else
	{
		EyesRate = 0.f;
	}
	if (Phase == EPhase::Eating)
	{
		PhaseTime += DeltaTime;
		Hero->SetViewZoom(0.55f);
		if (PhaseTime >= EatSeconds)
		{
			Eaten();
		}
		return;
	}
	Hero->SetViewZoom(1.f);
#if LYUD_HAS_BIRDLIFE
	if (FMath::FloorToInt(CallTime) != FMath::FloorToInt(CallTime + DeltaTime) && Life->GetBird(CallId, Info))
	{
		UE_LOG(LogTemp, Log, TEXT("Tame: called bird %d at %.1f m, %s"), CallId, FVector::Dist(Info.Location, OfferAt) / 100.f, *UEnum::GetValueAsString(Info.Activity));
	}
#endif
	CallTime += DeltaTime;
	if (CallTime > 45.f)
	{
		CancelSummon(TEXT("ui.tame.summon_nobody"));
	}
}

void UBirdTameSubsystem::UpdateBinoculars(float DeltaTime)
{
#if LYUD_HAS_BIRDLIFE
	const ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
	const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	ULyudBirdBook* Book = ULyudBirdBook::Get(this);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Screen || !Life || !Book || !PC || !PC->PlayerCameraManager || Screen->BinocularsAmount() < 0.95f)
	{
		GlassBird = -1;
		GlassTime = 0.f;
		return;
	}
	// a few times a second: the bird nearest the middle of the view (within a couple of degrees, 150 m)
	GlassTime += DeltaTime;
	if ((GlassTimer -= DeltaTime) > 0.f)
	{
		return;
	}
	GlassTimer = 0.2f;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	int32 Best = -1;
	float BestCos = FMath::Cos(FMath::DegreesToRadians(2.5f));
	for (const int32 Id : Life->FindBirdsNear(Eye, 15000.f))
	{
		FBirdLifeInfo Info;
		if (!Life->GetBird(Id, Info) || Life->IsBirdAway(Id))
		{
			continue;
		}
		const FVector To = Info.Location - Eye;
		const float D = To.Size();
		if (D < 100.f)
		{
			continue;
		}
		const float C = FVector::DotProduct(To / D, Fwd);
		if (C > BestCos)
		{
			BestCos = C;
			Best = Id;
		}
	}
	if (Best != GlassBird)
	{
		GlassBird = Best;
		GlassTime = 0.f;
		return;
	}
	// held on it for a second and a half: the hero has had a good look
	FBirdLifeInfo Info;
	if (GlassBird >= 0 && GlassTime > 1.5f && Life->GetBird(GlassBird, Info))
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdGlass), false, PC->GetPawn());
		if (Info.Actor)
		{
			Q.AddIgnoredActor(Info.Actor);
		}
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Info.Location + FVector(0.f, 0.f, 5.f), ECC_Visibility, Q)
			&& Book->NoteSeen(this, Info.SpeciesId, Info.bFemale, TEXT("binoculars"), Info.Location))
		{
			Say(TEXT("ui.tame.seen"), GlassBird, 3.f);
			// written into the bird book: the pencil heard under the line (a new species came in silence)
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("pencil_scratch"), Eye - FVector(0.0, 0.0, 30.0), 0.3f);
			}
		}
		GlassTime = -1e6f;
	}
#endif
}

void UBirdTameSubsystem::ReleaseGlassHands()
{
	if (GlassHands.IsValid())
	{
		GlassHands->Release(GetWorld(), this);
	}
	bGlassHands = false;
}

void UBirdTameSubsystem::UpdateGlassHands(AHeroCharacter* Hero)
{
	const ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
	const float Amount = Screen ? Screen->BinocularsAmount() : 0.f;
	const float Was = GlassWas;
	GlassWas = Amount;
	// a lookout's fixed viewer narrows the same view (ALyudSouthSpot holds its own hands on its eyepieces): no binoculars
	// come out of the pocket, now or as that view lets go (Was follows the amount meanwhile, so no raise begins on the way down)
	if (Screen && Screen->HasViewer())
	{
		if (bGlassHands)
		{
			ReleaseGlassHands();
		}
		return;
	}
	if (Amount <= 0.f)
	{
		if (Was > 0.f || bGlassHands)
		{
			ReleaseGlassHands();
		}
		return;
	}
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (Was <= 0.f)
	{
		// a raise begins: the hands take them up only when they are free (not the bag's palm held out to a bird, one on it or
		// a friend called, a throw's swing, a bun or a cup in the hand, a stroke of a cat, the bars or the rungs); else the view
		// narrows as before, without the hands
		const ULyudHandUse* InHand = ULyudHandUse::Get(this);
		bGlassHands = Reach && !Hero->IsHandTaken() && !Reach->IsBusy() && !Reach->HasOverrideHold() && Phase == EPhase::Idle && !bWantOffer
			&& ThrowT < 0.f && !(InHand && InHand->IsHolding());
		// the strap and the leather of the case: a soft handling sound as they come up
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("diary_take"), Hero->EyeLocation() - FVector(0.0, 0.0, 25.0), 0.3f);
		}
	}
	// something else took the hand meanwhile (a reach, the bars), or the hold was lost: the rest of this raise without the hands
	if (bGlassHands && (!Reach || Reach->IsBusy() || Hero->IsHandTaken() || (Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this))))
	{
		ReleaseGlassHands();
	}
	if (!bGlassHands)
	{
		return;
	}
	if (!GlassHands.IsValid())
	{
		// what the fingers close on: the two barrels (blender/humans/props.py binoculars(): 3.4 cm either side of the middle,
		// their wide part 2.4..2.8 cm round from 1 to 8 cm before the eyepieces)
		FReachShape Barrels;
		Barrels.AddCapsule(FVector(3.4f, 0.f, -4.f), FVector(0.f, 0.f, 1.f), 3.f, 2.6f);
		Barrels.AddCapsule(FVector(-3.4f, 0.f, -4.f), FVector(0.f, 0.f, 1.f), 3.f, 2.6f);
		GlassHands = MakePimpl<FLyudHeldProp>(TEXT("/Game/Characters/Humans/Props/SM_Prop_binoculars.SM_Prop_binoculars"), Barrels);
	}
	// from before the chest (looked down at, the eyepieces tipped up toward the face) up to the eyes as the view narrows into
	// them; in the last of it they are at the eye, where the round mask shows them, and the prop itself is not drawn (its
	// eyepieces would come through the lens). The barrels across between the hands (+X to his left), the eyepieces toward the
	// face (+Z), the top up (+Y), as the film camera is held (ULyudPhoto::HoldCamera)
	const float K = FMath::SmoothStep(0.f, 1.f, Amount);
	const FVector At = FMath::Lerp(FVector(30.f, 4.f, -34.f), FVector(14.f, 0.f, -3.f), K);
	const FVector Face = FMath::Lerp(FVector(-0.6f, 0.f, 0.8f), FVector(-1.f, 0.f, 0.02f), K).GetSafeNormal();
	FLyudHeldPropPose Pose;
	Pose.Prop = FTransform(FRotationMatrix::MakeFromXZ(FVector(0.f, -1.f, 0.f), Face).ToQuat(), At);
	Pose.bShowProp = Amount < 0.85f;
	const FVector Left = Pose.Prop.GetUnitAxis(EAxis::X), Top = Pose.Prop.GetUnitAxis(EAxis::Y), Back = Pose.Prop.GetUnitAxis(EAxis::Z);
	// a hand round each barrel from its outer side, the fingers over its top toward the far end, the thumbs under it
	Pose.Right.Pos = Pose.Prop.TransformPosition(FVector(-6.4f, -0.6f, -4.f));
	FLyudHeldProp::Square(Pose.Right, Top * 0.7f - Back * 0.7f, Left);
	Pose.Right.Curl = 0.75f;
	Pose.Right.BlendTime = 0.2f;
	Pose.Left.Pos = Pose.Prop.TransformPosition(FVector(6.4f, -0.6f, -4.f));
	FLyudHeldProp::Square(Pose.Left, Top * 0.7f - Back * 0.7f, -Left);
	Pose.Left.Curl = 0.75f;
	Pose.Left.BlendTime = 0.2f;
	GlassHands->Hold(Hero, Pose, this, EHeroHoldPriority::Grip);
}

// ------------------------------------------------------------------ scripted approach (offscreen recordings, tests)

void UBirdTameSubsystem::DebugWalkTo(const FVector& Target, float Speed, bool bCrouch, float TurnRate, float StopAt)
{
	bDebugWalk = true;
	DebugTarget = Target;
	DebugSpeed = Speed;
	DebugTurnRate = TurnRate;
	DebugStopAt = StopAt;
	if (AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Hero->SetCrouchToggled(bCrouch);
	}
}

void UBirdTameSubsystem::DebugStop()
{
	bDebugWalk = false;
}

void UBirdTameSubsystem::DriveDebugWalk(AHeroCharacter* Hero, float DeltaTime)
{
	if (!bDebugWalk)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	if (!PC)
	{
		return;
	}
	const float Left = FVector::Dist2D(Hero->GetActorLocation(), DebugTarget) - DebugStopAt;
	if (Left <= 0.f)
	{
		return;
	}
	// the view turns toward the target (eyes on its ground point, pitched down at it) at the given rate
	const FVector Eye = Hero->EyeLocation();
	const FRotator Want = (DebugTarget + FVector(0.f, 0.f, 25.f) - Eye).Rotation();
	const FRotator Now = PC->GetControlRotation();
	const FRotator Next(FMath::FixedTurn(Now.Pitch, FMath::Clamp(FRotator::NormalizeAxis(Want.Pitch), -35.f, 30.f), DebugTurnRate * DeltaTime),
		FMath::FixedTurn(Now.Yaw, Want.Yaw, DebugTurnRate * DeltaTime), 0.f);
	PC->SetControlRotation(Next);
	const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const float Max = FMath::Max(Hero->bIsCrouched ? Move->MaxWalkSpeedCrouched : Move->MaxWalkSpeed, 1.f);
	Hero->AddMovementInput((DebugTarget - Hero->GetActorLocation()).GetSafeNormal2D(), FMath::Clamp(DebugSpeed / Max, 0.f, 1.f) * FMath::Clamp(Left / 30.f, 0.2f, 1.f));
}

static FAutoConsoleCommandWithWorldAndArgs GTameGive(TEXT("Tame.Give"), TEXT("Tame.Give [handfuls=5]: bird feed into the pocket and the hand"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBirdTameSubsystem* T = UBirdTameSubsystem::Get(World))
		{
			T->DebugGiveFeed(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 5);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GTameOffer(TEXT("Tame.Offer"), TEXT("Tame.Offer 1|0: hold the palm with feed out (as F), or take it back"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBirdTameSubsystem* T = UBirdTameSubsystem::Get(World))
		{
			T->SetOffering(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GTameWalk(TEXT("Tame.Walk"),
	TEXT("Tame.Walk x y z speed crouch(0|1) turnrate stopat | off: the hero walks to a world point (scripted approach)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBirdTameSubsystem* T = UBirdTameSubsystem::Get(World);
		if (!T)
		{
			return;
		}
		if (Args.Num() < 3)
		{
			T->DebugStop();
			return;
		}
		auto F = [&Args](int32 I, float Def) { return Args.IsValidIndex(I) ? FCString::Atof(*Args[I]) : Def; };
		T->DebugWalkTo(FVector(F(0, 0.f), F(1, 0.f), F(2, 0.f)), F(3, 80.f), F(4, 1.f) != 0.f, F(5, 60.f), F(6, 90.f));
	}));

// ------------------------------------------------------------------ headless self-test (unreal/scripts/test_tame.py)

namespace
{
	/** Steps run one after another on the game's ticker, each after its delay; each logs TAMETEST PASS|FAIL <what>. */
	struct FTameTest
	{
		TWeakObjectPtr<UWorld> World;
		TArray<TPair<float, TFunction<void()>>> Steps;
		int32 Next = 0;
		float Wait = 0.f;
		int32 Fails = 0;
		float EyeStanding = 0.f;
	};
	TSharedPtr<FTameTest> GTameTest;

	void BirdTameCheck(bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Warning, TEXT("TAMETEST %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
		if (!bOk && GTameTest)
		{
			++GTameTest->Fails;
		}
	}
}

static FAutoConsoleCommandWithWorld GTameSelfTest(TEXT("Tame.SelfTest"),
	TEXT("Runs the befriending checks in the running game (vending machine sells feed, Tab equips it, F offers it, C crouches, lyud.Tame 0 switches off); logs TAMETEST lines"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		GTameTest = MakeShared<FTameTest>();
		FTameTest& T = *GTameTest;
		T.World = World;
		auto Hero = [&T]() { return T.World.IsValid() ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(T.World.Get(), 0)) : nullptr; };
		auto Inv = [&T]() { return ULyudInventory::Get(T.World.Get()); };
		auto Tame = [&T]() { return UBirdTameSubsystem::Get(T.World.Get()); };
		auto Run = [&T](const TCHAR* Cmd) { GEngine->Exec(T.World.Get(), Cmd); };
		T.Steps.Add({ 0.5f, [Inv, Tame, Run]()
		{
			// empty pockets for the test (a new game starts with feed while lyud.StartFeed is on)
			Run(TEXT("lyud.StartFeed 0"));
			Inv()->Reset();
			Run(TEXT("lyud.StartFeed 5"));
			BirdTameCheck(!Tame()->SetOffering(true), TEXT("no feed: the palm stays in"));
			Run(TEXT("Vending.Buy 5"));
		} });
		T.Steps.Add({ 6.f, [Inv]()
		{
			BirdTameCheck(Inv()->Count(UBirdTameSubsystem::FeedId) == 5, FString::Printf(TEXT("bought a bag: 5 handfuls (%d)"), Inv()->Count(UBirdTameSubsystem::FeedId)));
			BirdTameCheck(Inv()->Rubles == 85, FString::Printf(TEXT("paid 15 roubles (%d left)"), Inv()->Rubles));
			Inv()->Equip(UBirdTameSubsystem::FeedId);
			BirdTameCheck(Inv()->EquippedItem() == UBirdTameSubsystem::FeedId, TEXT("equipped from the inventory"));
		} });
		T.Steps.Add({ 1.5f, [Hero, &T]()
		{
			const UHeroReachComponent* R = Hero()->FindComponentByClass<UHeroReachComponent>();
			BirdTameCheck(R && R->IsHolding() && R->HoldWeight() > 0.99f && !R->IsBusy(), TEXT("the bag is carried at the hip (hold, nothing locked)"));
			T.EyeStanding = Hero()->EyeLocation().Z - (Hero()->GetActorLocation().Z - Hero()->GetSimpleCollisionHalfHeight());
			Hero()->SetCrouchToggled(true);
		} });
		T.Steps.Add({ 1.5f, [Hero, Tame, &T]()
		{
			const float Eye = Hero()->EyeLocation().Z - (Hero()->GetActorLocation().Z - Hero()->GetSimpleCollisionHalfHeight());
			BirdTameCheck(Hero()->bIsCrouched && Hero()->GetCrouchAlpha() > 0.99f, TEXT("C crouches"));
			BirdTameCheck(T.EyeStanding - Eye > 30.f, FString::Printf(TEXT("the eyes went down %.0f cm"), T.EyeStanding - Eye));
			BirdTameCheck(Hero()->GetCharacterMovement()->MaxWalkSpeedCrouched <= 110.f, TEXT("crouched speed is a creep"));
			BirdTameCheck(Tame()->SetOffering(true), TEXT("F with feed: the palm goes out"));
		} });
		T.Steps.Add({ 1.5f, [Hero, Tame]()
		{
			UBirdTameSubsystem* S = Tame();
			BirdTameCheck(S->IsOffering(), TEXT("offering once the hand is out"));
			// out in front of the body (the crouch leans the head forward over the shoulders, so not measured from the eyes),
			// below the eyes, palm up
			const FVector Eye = Hero()->EyeLocation();
			const FVector At = S->OfferLocation();
			const FRotator Yaw(0.f, Hero()->GetControlRotation().Yaw, 0.f);
			const FVector Body = Yaw.UnrotateVector(At - Hero()->GetActorLocation());
			const float Below = float(Eye.Z - At.Z);
			const UHeroReachComponent* R = Hero()->FindComponentByClass<UHeroReachComponent>();
			BirdTameCheck(Body.X > 40.f && Body.X < 90.f && Below > 5.f && Below < 70.f && FMath::Abs(Body.Y) < 35.f && R && R->HoldNormal().Z > 0.8f,
				FString::Printf(TEXT("the palm is out in front of the body, below the eyes, up (fwd %.0f right %.0f, %.0f below the eyes, normal z %.2f)"),
					Body.X, Body.Y, Below, R ? R->HoldNormal().Z : 0.f));
			FVector Palm;
			BirdTameCheck(PalmFromBones(Hero(), Palm) && FVector::Dist(Palm, At) < 6.f, FString::Printf(TEXT("the seeds lie on the hand (%.1f cm off the palm)"), FVector::Dist(Palm, At)));
			S->SetOffering(false);
		} });
		T.Steps.Add({ 1.5f, [Hero, Tame, Run]()
		{
			BirdTameCheck(!Tame()->IsOffering(), TEXT("F again: the palm comes back"));
			Run(TEXT("lyud.Tame 0"));
		} });
		T.Steps.Add({ 1.f, [Hero, Run]()
		{
			const UHeroReachComponent* R = Hero()->FindComponentByClass<UHeroReachComponent>();
			BirdTameCheck(R && !R->IsHolding(), TEXT("lyud.Tame 0: the hand is free"));
			Run(TEXT("lyud.Tame 1"));
			Hero()->SetCrouchToggled(false);
		} });
		T.Steps.Add({ 1.f, []()
		{
			UE_LOG(LogTemp, Warning, TEXT("TAMETEST DONE %d failed"), GTameTest ? GTameTest->Fails : -1);
		} });
		T.Wait = T.Steps[0].Key;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Dt)
		{
			if (!GTameTest || !GTameTest->World.IsValid())
			{
				return false;
			}
			FTameTest& X = *GTameTest;
			X.Wait -= Dt;
			if (X.Wait > 0.f)
			{
				return true;
			}
			X.Steps[X.Next].Value();
			if (++X.Next >= X.Steps.Num())
			{
				return false;
			}
			X.Wait = X.Steps[X.Next].Key;
			return true;
		}));
	}));

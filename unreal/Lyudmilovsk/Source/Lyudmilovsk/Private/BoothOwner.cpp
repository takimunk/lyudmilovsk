#include "BoothOwner.h"

#include "Animation/AnimSequence.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "Audio/LyudSoundscape.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "HeroCharacter.h"
#include "NpcDialogue.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "People/LyudBodyAnim.h"

ABoothOwner::ABoothOwner()
{
	PrimaryActorTick.bCanEverTick = true;
	CallZone = CreateDefaultSubobject<UBoxComponent>(TEXT("CallZone"));
	CallZone->SetBoxExtent(FVector(60.f, 200.f, 90.f));
	CallZone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CallZone->SetCollisionResponseToAllChannels(ECR_Ignore);
	CallZone->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CallZone->SetGenerateOverlapEvents(true);
	RootComponent = CallZone;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(CallZone);
	Body->SetUsingAbsoluteLocation(true);
	Body->SetUsingAbsoluteRotation(true);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// the people's body (People/LyudBodyAnim.h): clips cross-fade, he breathes, blinks, looks about, works his computer
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(ULyudBodyAnimInstance::StaticClass());
	// away (SetAway hides him) or off screen he doesn't animate (as ANpcBody)
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

void ABoothOwner::BeginPlay()
{
	Super::BeginPlay();
	Enter(EState::Seated);
}

void ABoothOwner::SetPose(const FVector& Loc, float Yaw)
{
	Pos = Loc;
	Facing = FRotator::NormalizeAxis(Yaw);
	Body->SetWorldLocationAndRotation(Pos + SlideNow(), FRotator(0.f, Facing + MeshYawOffset, 0.f));
}

void ABoothOwner::StartSlide(const FVector& ShownFrom, float Seconds)
{
	SlideOffset = ShownFrom - Pos;
	SlideFor = Seconds;
	SlideAge = 0.f;
}

FVector ABoothOwner::SlideNow() const
{
	if (SlideFor <= 0.f || SlideAge >= SlideFor)
	{
		return FVector::ZeroVector;
	}
	// what is left of the offset, smootherstep (as ANpcBody's seat lead)
	const float K = 1.f - SlideAge / SlideFor;
	return SlideOffset * (K * K * K * (K * (K * 6.f - 15.f) + 10.f));
}

void ABoothOwner::Play(UAnimSequence* Anim, bool bLoop)
{
	if (!Anim)
	{
		return;
	}
	ULyudBodyAnimInstance* Body2 = Cast<ULyudBodyAnimInstance>(Body->GetAnimInstance());
	PlayedLength = -1.f;
	if (!Body2)
	{
		Body->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Body->PlayAnimation(Anim, bLoop);
		return;
	}
	// seated at his booth: the computer loops of an idler; otherwise the shared clips of the same kind (his own old
	// standing and walking clips were made on the MakeHuman body: they don't fit the generated one)
	const FString Name = Anim->GetName();
	if (Name.Contains(TEXT("_Sit_")))
	{
		Body2->SetComputer(ULyudBodyAnimInstance::StyleOfClip(Name));
		return;
	}
	Body2->SetComputer(NAME_None);
	Body2->SetOnFeet(State == EState::ToWindow || State == EState::ToSeat || State == EState::AtWindow);
	const TCHAR* Shared = Name.Contains(TEXT("StandUp")) ? TEXT("StandUp") : Name.Contains(TEXT("SitDown")) ? TEXT("SitDown")
		: Name.Contains(TEXT("Walk")) ? TEXT("Walk") : TEXT("StandIdle");
	// (looked up once each: Play runs at every start and stop of his steps now, not only at a state's change)
	TObjectPtr<UAnimSequence>& Cached = SharedClipCache.FindOrAdd(FName(Shared));
	if (!Cached)
	{
		Cached = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Humans/Anims/A_Human_%s.A_Human_%s"), Shared, Shared));
	}
	UAnimSequence* Clip = Cached.Get();
	UAnimSequence* Played = Clip ? Clip : Anim;
	// the shared walk covers ~93 cm/s at rate 1 (ANpcBody::Drive): played at his pace (at rate 1 the feet slid ahead of the
	// 75 cm/s he moves at)
	const bool bWalkClip = Clip && FCString::Strcmp(Shared, TEXT("Walk")) == 0;
	const float Rate = bWalkClip ? FMath::Clamp(WalkSpeed / 93.f, 0.4f, 1.6f) : 1.f;
	Body2->PlayClip(Played, bLoop, Rate, 0.3f);
	// (standing up and sitting down end with the clip really played, not with the level's own clip's length)
	PlayedLength = bLoop ? -1.f : Played->GetPlayLength() / Rate;
}

void ABoothOwner::Enter(EState NewState)
{
	State = NewState;
	StateTime = 0.f;
	switch (State)
	{
	case EState::Seated:
		SlideFor = 0.f;
		SetPose(SeatLocation, SeatYaw);
		Play(SitAnim, true);
		break;
	case EState::StandingUp:
		Play(StandUpAnim, false);
		break;
	case EState::ToWindow:
	case EState::ToSeat:
		// (he turns to the way first, standing: WalkTo starts the walk with the first step)
		bStepping = false;
		Play(StandAnim, true);
		break;
	case EState::AtWindow:
		Play(StandAnim, true);
		break;
	case EState::SittingDown:
		// the shared sit-down is made from the chair's point (its first frame stands StandSpot's step in front of it, where
		// he walked to): the body goes there for it, not seated a step in front of the chair and moved back after
		if (SharedClips())
		{
			// (eased back under the chair as the sit-down's first frame, a step ahead of its point, blends in: no pop back;
			// from where he is shown, a stand-up's slide maybe not over yet: his hour ended as he got up)
			const FVector Was = Pos + SlideNow();
			SetPose(SeatLocation, SeatYaw);
			StartSlide(Was, 0.3f);
			SetPose(Pos, Facing);
		}
		Play(SitDownAnim, false);
		break;
	}
}

bool ABoothOwner::SharedClips() const
{
	return Body && Cast<ULyudBodyAnimInstance>(Body->GetAnimInstance()) != nullptr;
}

FVector ABoothOwner::StandSpot() const
{
	// the shared stand-up ends (and the sit-down starts) 30 cm in front of the chair's point (ANpcBody::Drive's seat lead):
	// from the old 12 cm he stepped back 18 cm at once as he set off, and sat down 18 cm short of his chair
	const float Lead = SharedClips() ? FMath::Max(StandOffset, 30.f) : StandOffset;
	return SeatLocation + FRotator(0.f, SeatYaw, 0.f).Vector() * Lead;
}

bool ABoothOwner::PlayerAtWindow() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	// the boy himself calls him to the window: a bird the player flies, perched in the zone, does not
	return Pawn && Pawn->IsA<AHeroCharacter>() && CallZone->IsOverlappingActor(Pawn);
}

bool ABoothOwner::TurnTo(float Yaw, float DeltaSeconds)
{
	const float Delta = FRotator::NormalizeAxis(Yaw - Facing);
	const float Step = FMath::Clamp(Delta, -TurnSpeed * DeltaSeconds, TurnSpeed * DeltaSeconds);
	SetPose(Pos, Facing + Step);
	return FMath::Abs(Delta - Step) < 1.f;
}

bool ABoothOwner::WalkTo(const FVector& Target, float DeltaSeconds)
{
	const FVector To = Target - Pos;
	const float Dist = To.Size2D();
	if (Dist < 2.f)
	{
		SetPose(Target, Facing);
		if (bStepping)
		{
			// there: standing (a last turn to the chair is a turn on the spot, not a walk in place)
			bStepping = false;
			Play(StandAnim, true);
		}
		return true;
	}
	// face the way he walks before moving off (standing: the walk's steps would go nowhere)
	if (!TurnTo(To.Rotation().Yaw, DeltaSeconds))
	{
		if (bStepping)
		{
			bStepping = false;
			Play(StandAnim, true);
		}
		return false;
	}
	if (!bStepping)
	{
		bStepping = true;
		Play(WalkAnim, true);
	}
	const FVector Step = To.GetSafeNormal2D() * FMath::Min(Dist, WalkSpeed * DeltaSeconds);
	SetPose(Pos + Step, Facing);
	return false;
}

void ABoothOwner::SetAway(bool bInAway)
{
	if (bAway == bInAway)
	{
		return;
	}
	bAway = bInAway;
	if (bAway)
	{
		// (not on the way in: the life tells the hour every frame before it tells him he is here, and that frame's word stood)
		bHourOver = false;
	}
	Body->SetVisibility(!bAway, true);
	// (gone with his screen still up: nothing is left on the ledge for the hand to take on the next visit)
	bShopHere = false;
	BoughtHere = 0;
	TakeSoundIn = -1.f;
	if (bAway && bTradePrompt)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		bTradePrompt = false;
	}
	Enter(EState::Seated);
}

void ABoothOwner::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
		UI->OnShopBought.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

FVector ABoothOwner::LedgeAt() const
{
	const ACharacter* Hero = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Hero)
	{
		return Pos + FVector(0.f, 0.f, 100.f);
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return Feet + (Pos - Feet).GetSafeNormal2D() * 48.f + FVector(0.f, 0.f, 102.f);
}

void ABoothOwner::OnBought(FName /*Item*/, int32 Count)
{
	if (!bShopHere)
	{
		return;
	}
	BoughtHere += Count;
	// the money counted down onto the ledge as the sale is made (the shop screen is over the view: it is heard)
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		Sound->PlayEffect(TEXT("rest_coins"), LedgeAt(), 0.45f);
	}
}

void ABoothOwner::TickTrade()
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!UI || !PC)
	{
		return;
	}
	if (TakeSoundIn >= 0.f)
	{
		TakeSoundIn -= GetWorld()->GetDeltaSeconds();
		if (TakeSoundIn < 0.f)
		{
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("diary_take"), LedgeAt(), 0.5f);
			}
		}
	}
	if (bShopHere && !UI->IsShopOpen())
	{
		// his screen shut: what was bought lies on the ledge, and the hand takes it off (a short reach, the fingers closing
		// as they get there, heard then); out of reach (he stepped back) it is in the pocket all the same
		bShopHere = false;
		if (BoughtHere > 0)
		{
			UHeroReachComponent* Reach = UHeroReachComponent::GetForPlayer(this);
			if (Reach && Reach->TouchToward(LedgeAt(), 0.75f, 0.55f, this, 85.f))
			{
				TakeSoundIn = 0.25f;
			}
		}
		BoughtHere = 0;
	}
	// he trades when he stands at the window and the player at it looks at him
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector ToOwner = (Pos + FVector(0.f, 0.f, 150.f) - Eye).GetSafeNormal();
	// (the boy himself: a bird the player has become, perched at the window, buys nothing; nor from the saddle or with a bike led:
	// the trade screen would take the walk and the look from the ride)
	const AHeroCharacter* Buyer = Cast<AHeroCharacter>(Pawn);
	const bool bReady = State == EState::AtWindow && PlayerAtWindow() && !UI->IsOpen() && !Pawn->IsHidden() && Buyer
		&& !Buyer->IsOnBike() && !Buyer->IsLeadingBike() && FVector::DotProduct(PC->GetControlRotation().Vector(), ToOwner) > 0.5f;
	if (!bReady)
	{
		if (bTradePrompt)
		{
			UI->SetPrompt(this, FText::GetEmpty());
			bTradePrompt = false;
		}
		return;
	}
	// (once, not a new text every frame: again only when the slot came free after another prompt took it,
	// never taken back from a prompt that is up: two such lines would trade the slot every frame)
	// (and again when the language was switched, or the old words would stay)
	const UObject* LineOwner = UI->GetPromptOwner();
	if (!bTradePrompt || !LineOwner || (LineOwner == this && PromptLanguage != LyudText::Language()))
	{
		UI->SetPrompt(this, LyudText::Get(TEXT("ui.shop.prompt")));
		PromptLanguage = LyudText::Language();
	}
	bTradePrompt = true;
	// (not over a talk going on with him: the shop screen came up over the talk's panel with his voice still going; T after it)
	bool bTalking = false;
	if (PC->WasInputKeyJustPressed(EKeys::T))
	{
		for (TActorIterator<ANpcTalkDirector> It(GetWorld()); It; ++It)
		{
			bTalking = bTalking || It->IsTalking();
		}
	}
	if (PC->WasInputKeyJustPressed(EKeys::T) && !bTalking)
	{
		UI->SetPrompt(this, FText::GetEmpty());
		bTradePrompt = false;
		UI->OpenShop(LyudText::Get(TEXT("ui.shop.title"), { FStringFormatArg(LyudText::Get(TEXT("npc.owner.name")).ToString()) }),
			Goods());
		if (!bShopBound)
		{
			bShopBound = true;
			UI->OnShopBought.AddUObject(this, &ABoothOwner::OnBought);
		}
		bShopHere = UI->IsShopOpen();
		BoughtHere = 0;
	}
}

void ABoothOwner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bAway)
	{
		return;
	}
	StateTime += DeltaSeconds;
	// the hour is told every frame he is at the booth: untold for a while (the life stopped with him up, its Stop only
	// SetAway(false)), it is not over, or he never came to the window again
	// (seconds and frames both: one long frame of a hitch is no silence)
	HourToldAgo += DeltaSeconds;
	HourUntoldTicks = FMath::Min(HourUntoldTicks + 1, 100);
	if (HourToldAgo > 1.f && HourUntoldTicks > 3)
	{
		bHourOver = false;
	}
	if (SlideAge < SlideFor)
	{
		SlideAge += DeltaSeconds;
		SetPose(Pos, Facing);
	}
	const bool bCalled = PlayerAtWindow();
	AwayTime = bCalled ? 0.f : AwayTime + DeltaSeconds;
	// without walking animations he just stays at his computer
	const bool bCanGetUp = WalkAnim && StandAnim;
	auto AnimDone = [this](UAnimSequence* Anim) { return !Anim || StateTime >= (PlayedLength > 0.f ? PlayedLength : Anim->GetPlayLength()); };

	switch (State)
	{
	case EState::Seated:
		if (bCalled && bCanGetUp && !bHourOver)
		{
			Enter(EState::StandingUp);
		}
		break;
	case EState::StandingUp:
		if (AnimDone(StandUpAnim))
		{
			// (the stand-up's last frame stands a step ahead of the chair: the body is eased there as the walk blends in,
			// not put there at once with that step still in the pose, 30 cm too far for a moment)
			const FVector Was = Pos + SlideNow();
			SetPose(StandSpot(), Facing);
			if (SharedClips())
			{
				StartSlide(Was, 0.5f);
				SetPose(Pos, Facing);
			}
			Enter(EState::ToWindow);
		}
		break;
	case EState::ToWindow:
		if (bHourOver)
		{
			Enter(EState::ToSeat);
		}
		else if (WalkTo(WindowLocation, DeltaSeconds))
		{
			Enter(EState::AtWindow);
		}
		break;
	case EState::AtWindow:
	{
		// (his hour over: back to the chair now, a sale on the shop screen finished first)
		const ULyudInventoryUI* ShopUI = bHourOver ? ULyudInventoryUI::Get(this) : nullptr;
		if (AwayTime > ReturnDelay || (bHourOver && !(ShopUI && ShopUI->IsOpen() && bCalled)))
		{
			Enter(EState::ToSeat);
			break;
		}
		float Look = WindowYaw;
		if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const float ToPlayer = (Pawn->GetActorLocation() - Pos).Rotation().Yaw;
			Look = WindowYaw + FMath::Clamp(FRotator::NormalizeAxis(ToPlayer - WindowYaw), -LookLimit, LookLimit);
		}
		TurnTo(Look, DeltaSeconds);
		break;
	}
	case EState::ToSeat:
		if (bCalled && !bHourOver)
		{
			Enter(EState::ToWindow);
		}
		else if (WalkTo(StandSpot(), DeltaSeconds) && TurnTo(SeatYaw, DeltaSeconds))
		{
			Enter(EState::SittingDown);
		}
		break;
	case EState::SittingDown:
		if (AnimDone(SitDownAnim))
		{
			Enter(EState::Seated);
		}
		break;
	}
	TickTrade();
}

TArray<FLyudShopGood> ABoothOwner::Goods() const
{
	return { FLyudShopGood{ TEXT("bird_feed"), FeedPrice, FeedCount }, FLyudShopGood{ TEXT("head_lamp"), HeadLampPrice, 1 },
		FLyudShopGood{ TEXT("binoculars"), BinocularsPrice, 1 } };
}

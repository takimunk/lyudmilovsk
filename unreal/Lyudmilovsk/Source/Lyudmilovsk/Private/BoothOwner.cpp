#include "BoothOwner.h"

#include "Animation/AnimSequence.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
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
	Body->SetWorldLocationAndRotation(Pos, FRotator(0.f, Facing + MeshYawOffset, 0.f));
}

void ABoothOwner::Play(UAnimSequence* Anim, bool bLoop)
{
	if (!Anim)
	{
		return;
	}
	ULyudBodyAnimInstance* Body2 = Cast<ULyudBodyAnimInstance>(Body->GetAnimInstance());
	// how long the clip really played lasts (Tick waits for the standing up and the sitting down by it)
	ClipSeconds = Anim->GetPlayLength();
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
	UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Humans/Anims/A_Human_%s.A_Human_%s"), Shared, Shared));
	// the shared walk covers ~93 cm/s at rate 1 (ANpcBody::Drive), he walks at WalkSpeed (his old clip's 75): played at
	// rate 1 his feet slid back a fifth of every step
	const bool bSharedWalk = Clip && Name.Contains(TEXT("Walk"));
	if (Clip && SharedSeatLead <= 0.f && (Name.Contains(TEXT("StandUp")) || Name.Contains(TEXT("SitDown"))))
	{
		// the shared seat clips stand 30 cm in front of the chair point (ANpcBody::Drive), baked on a pelvis 93.7 cm up
		// (ANpcBody::Setup): he stood up there and was moved back to StandOffset after it, and sat down from StandOffset
		// with the clip's first frame a step further on, then was put back on the chair (a jump each way)
		float Scale = 1.f;
		if (const USkeletalMesh* Asset = Body->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
			int32 Bone = Ref.FindBoneIndex(TEXT("pelvis"));
			FTransform T = FTransform::Identity;
			while (Bone != INDEX_NONE)
			{
				T = T * Ref.GetRefBonePose()[Bone];
				Bone = Ref.GetParentIndex(Bone);
			}
			if (T.GetLocation().Z > 1.0)
			{
				Scale = FMath::Clamp((float)T.GetLocation().Z / 93.7f, 0.5f, 1.3f);
			}
		}
		SharedSeatLead = 30.f * Scale;
	}
	const float Rate = bSharedWalk ? FMath::Clamp(WalkSpeed / 93.f, 0.5f, 1.6f) : 1.f;
	// (the shared clip is not as long as his own it stands in for: he was moved on before it ended, or stood waiting after)
	ClipSeconds = (Clip ? Clip : Anim)->GetPlayLength();
	Body2->PlayClip(Clip ? Clip : Anim, bLoop, Rate, 0.3f);
}

void ABoothOwner::Enter(EState NewState)
{
	State = NewState;
	StateTime = 0.f;
	switch (State)
	{
	case EState::Seated:
		SetPose(SeatLocation, SeatYaw);
		Play(SitAnim, true);
		break;
	case EState::StandingUp:
		Play(StandUpAnim, false);
		break;
	case EState::ToWindow:
	case EState::ToSeat:
		Play(WalkAnim, true);
		break;
	case EState::AtWindow:
		Play(StandAnim, true);
		break;
	case EState::SittingDown:
		Play(SitDownAnim, false);
		if (SharedSeatLead > 0.f)
		{
			// the shared clip sits him down from its first frame's standing point (StandSpot) onto the chair point itself
			SetPose(SeatLocation, SeatYaw);
		}
		break;
	}
}

FVector ABoothOwner::StandSpot() const
{
	return SeatLocation + FRotator(0.f, SeatYaw, 0.f).Vector() * (SharedSeatLead > 0.f ? SharedSeatLead : StandOffset);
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
		return true;
	}
	// face the way he walks before moving off
	if (!TurnTo(To.Rotation().Yaw, DeltaSeconds))
	{
		return false;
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
	Body->SetVisibility(!bAway, true);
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
	}
	Super::EndPlay(Reason);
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
	// he trades when he stands at the window and the player at it looks at him
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector ToOwner = (Pos + FVector(0.f, 0.f, 150.f) - Eye).GetSafeNormal();
	// (the boy himself: a bird the player has become, perched at the window, buys nothing)
	const bool bReady = State == EState::AtWindow && PlayerAtWindow() && !UI->IsOpen() && !Pawn->IsHidden() && Pawn->IsA<AHeroCharacter>()
		&& FVector::DotProduct(PC->GetControlRotation().Vector(), ToOwner) > 0.5f;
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
	if (PC->WasInputKeyJustPressed(EKeys::T))
	{
		UI->SetPrompt(this, FText::GetEmpty());
		bTradePrompt = false;
		UI->OpenShop(LyudText::Get(TEXT("ui.shop.title"), { FStringFormatArg(LyudText::Get(TEXT("npc.owner.name")).ToString()) }),
			Goods());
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
	const bool bCalled = PlayerAtWindow();
	AwayTime = bCalled ? 0.f : AwayTime + DeltaSeconds;
	// without walking animations he just stays at his computer
	const bool bCanGetUp = WalkAnim && StandAnim;
	auto AnimDone = [this](UAnimSequence* Anim) { return !Anim || StateTime >= (ClipSeconds > 0.f ? ClipSeconds : Anim->GetPlayLength()); };

	switch (State)
	{
	case EState::Seated:
		if (bCalled && bCanGetUp)
		{
			Enter(EState::StandingUp);
		}
		break;
	case EState::StandingUp:
		if (AnimDone(StandUpAnim))
		{
			SetPose(StandSpot(), Facing);
			Enter(EState::ToWindow);
		}
		break;
	case EState::ToWindow:
		if (WalkTo(WindowLocation, DeltaSeconds))
		{
			Enter(EState::AtWindow);
		}
		break;
	case EState::AtWindow:
	{
		if (AwayTime > ReturnDelay)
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
		if (bCalled)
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

#include "Animals/AnimalNameTags.h"
#include "UI/LyudUIStyle.h"
#include "LyudSlate.h"

#include "AnimalSim.h"
#include "Animals/AnimalActor.h"
#include "Animals/AnimalFriends.h"
#include "Animals/AnimalLife.h"
#include "Birds/BirdFlightSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroSeat.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "NpcDialogue.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

struct FAnimalTagView
{
	struct FLabel
	{
		int32 Id = -1;
		FVector2D Pixel;
		FText Name;
		bool bTarget = false;
		float Alpha = 1.f;
	};
	FVector2D ViewportSize = FVector2D(1, 1);
	TArray<FLabel> Labels;

	/** An animal's label as last built: rebuilt only when her name, her name's key or the language changes. */
	struct FNameCache
	{
		std::string Name;
		std::string NameKey;
		const FString* Language = nullptr;
		FText Text;
	};
	TMap<int32, FNameCache> Names;

	/** The call hint under the target's name, kept per language for the same reason. */
	const FString* HintLanguage = nullptr;
	FText Hint;
};

namespace
{
	// the people's labels' colours (NpcDialogue.cpp)
	const FLinearColor AnimalNameTagsWarm(1.f, 0.78f, 0.45f);
	const FLinearColor AnimalNameTagsPaper(0.96f, 0.94f, 0.9f);
	const FLinearColor AnimalNameTagsShade(0.f, 0.f, 0.f, 0.62f);

	class SAnimalTags : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAnimalTags) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedRef<FAnimalTagView> InView) { View = InView; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			// The overlay stays in the viewport all game; most frames no animal is near enough to be named.
			if (View->Labels.IsEmpty())
			{
				return Layer;
			}
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FSlateFontInfo NameFont = LyudUI::Font(15, "Bold");
			const FSlateFontInfo HintFont = LyudUI::Font(12, "Bold");
			const FString* Lang = &LyudText::Language();
			if (View->HintLanguage != Lang)
			{
				View->HintLanguage = Lang;
				View->Hint = LyudText::Get(TEXT("ui.animal.call"));
			}
			const FText& Hint = View->Hint;
			const FVector2D Scale = Geometry.GetLocalSize() / View->ViewportSize;
			for (const FAnimalTagView::FLabel& L : View->Labels)
			{
				const FVector2D NameSize = Measure->Measure(L.Name, NameFont);
				const FVector2D HintSize = L.bTarget ? Measure->Measure(Hint, HintFont) : FVector2D::ZeroVector;
				const FVector2D Box(FMath::Max(NameSize.X, HintSize.X), NameSize.Y + HintSize.Y);
				const FVector2D Pad(10, 5);
				const FVector2D Anchor = L.Pixel * Scale;
				const FVector2D TopLeft(Anchor.X - Box.X * 0.5f - Pad.X, Anchor.Y - Box.Y - Pad.Y * 2);
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Box + Pad * 2, FSlateLayoutTransform(TopLeft)),
					LyudUI::RoundBrush(), ESlateDrawEffect::None, AnimalNameTagsShade * FLinearColor(1, 1, 1, L.Alpha * (L.bTarget ? 1.f : 0.7f)));
				float Y = TopLeft.Y + Pad.Y;
				FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(NameSize, FSlateLayoutTransform(FVector2D(Anchor.X - NameSize.X * 0.5f, Y))),
					L.Name, NameFont, ESlateDrawEffect::None, AnimalNameTagsWarm * FLinearColor(1, 1, 1, L.Alpha));
				if (L.bTarget)
				{
					Y += NameSize.Y;
					FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(HintSize, FSlateLayoutTransform(FVector2D(Anchor.X - HintSize.X * 0.5f, Y))),
						Hint, HintFont, ESlateDrawEffect::None, AnimalNameTagsPaper * FLinearColor(1, 1, 1, L.Alpha));
				}
			}
			return Layer + 1;
		}

	private:
		TSharedPtr<FAnimalTagView> View;
	};
}

AAnimalNameTags::AAnimalNameTags()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // after the camera and the bodies moved
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

int32 AAnimalNameTags::NumLabels() const
{
	return View.IsValid() ? View->Labels.Num() : 0;
}

void AAnimalNameTags::BeginPlay()
{
	Super::BeginPlay();
	View = MakeShared<FAnimalTagView>();
	if (GEngine && GEngine->GameViewport)
	{
		Overlay = SNew(SAnimalTags, View.ToSharedRef()).Visibility(EVisibility::HitTestInvisible);
		GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 4);
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		EnableInput(PC);
		if (InputComponent)
		{
			// several actors listen for E (doors, people, the hero's seat); none may swallow it
			InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AAnimalNameTags::Call).bConsumeInput = false;
		}
	}
}

void AAnimalNameTags::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Overlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::EndPlay(Reason);
}

bool AAnimalNameTags::PlayerBusy() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Pawn || Pawn->IsHidden())     // the sit-down cutscene, ATON OS
	{
		return true;
	}
	if (UBirdFlightSubsystem::IsBird(this))     // as a bird E is the peck
	{
		return true;
	}
	// from the saddle or with a bicycle led by hand E is the bike's (one press got him off or on and called her too)
	if (const AHeroCharacter* Rider = Cast<AHeroCharacter>(Pawn); Rider && (Rider->IsOnBike() || Rider->IsLeadingBike()))
	{
		return true;
	}
	if (const UAnimalFriendSubsystem* Friends = UAnimalFriendSubsystem::Get(this))
	{
		if (Friends->TakesE())      // E there is the hand held out, a stroke, "come along"
		{
			return true;
		}
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - SeatsAt > 2.0 || Now < SeatsAt)
	{
		SeatsAt = Now;
		Seats.Reset();
		for (TActorIterator<AHeroSeat> It(GetWorld()); It; ++It)
		{
			Seats.Add(*It);
		}
	}
	for (const TWeakObjectPtr<AHeroSeat>& Seat : Seats)
	{
		if (Seat.IsValid() && Seat->IsPlayerInRange())     // E there means "sit down"
		{
			return true;
		}
	}
	return false;
}

void AAnimalNameTags::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CallCooldown = FMath::Max(0.f, CallCooldown - DeltaSeconds);
	View->Labels.Reset();
	Target = -1;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	if (!PC || !PC->PlayerCameraManager || !Life || !Life->GetSim())
	{
		return;
	}
	int32 SizeX = 1, SizeY = 1;
	PC->GetViewportSize(SizeX, SizeY);
	View->ViewportSize = FVector2D(FMath::Max(SizeX, 1), FMath::Max(SizeY, 1));
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Dir = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const bool bBusy = PlayerBusy();
	float BestDot = 0.8f;
	for (const LyudAnimals::FAnimal& A : Life->GetSim()->Animals)
	{
		if (A.NameKey.empty() && A.Name.empty())
		{
			continue;
		}
		// not drawn: too far (asked first, without strings: GetAnimal builds her name, breed and text every call)
		AAnimalActor* Body = Life->BodyOf(A.Id);
		if (!Body)
		{
			continue;
		}
		// far past the label's range by her root (the body, at her feet; the head is within a couple of metres of it):
		// skipped before the head bone's transform is worked out (every named animal in town, every frame)
		if (FVector::DistSquared(Body->GetActorLocation(), Cam) > FMath::Square(LabelRange + 500.f))
		{
			continue;
		}
		// over her head; GetAnimal (strings and all) only for a body without a head bone, which needs her sim position
		static const FName HeadBone(TEXT("head"));
		FVector Head;
		if (Body->Body && Body->Body->GetBoneIndex(HeadBone) != INDEX_NONE)
		{
			Head = Body->Body->GetBoneLocation(HeadBone) + FVector(0, 0, 28.f);
		}
		else
		{
			FAnimalInfo Info;
			if (!Life->GetAnimal(A.Id, Info))
			{
				continue;
			}
			Head = Info.Location + FVector(0, 0, 70.f);
		}
		const float Dist = (float)FVector::Dist(Head, Cam);
		if (Dist > LabelRange || FVector::DotProduct(Head - Cam, Dir) <= 0.f)
		{
			continue;
		}
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(AnimalTagSight), false, Body);
		if (const APawn* Pawn = PC->GetPawn())
		{
			Q.AddIgnoredActor(Pawn);
		}
		if (GetWorld()->LineTraceSingleByChannel(Hit, Cam, Head, ECC_Visibility, Q))
		{
			continue;      // behind a wall
		}
		FVector2D Pixel;
		if (!PC->ProjectWorldLocationToScreen(Head, Pixel, true))
		{
			continue;
		}
		FAnimalTagView::FLabel& L = View->Labels.AddDefaulted_GetRef();
		L.Id = A.Id;
		L.Pixel = Pixel;
		// the same words GetAnimal gives her (her own name, else her name's key), built again only when they change
		const FString* Lang = &LyudText::Language();
		FAnimalTagView::FNameCache& Cached = View->Names.FindOrAdd(A.Id);
		if (Cached.Language != Lang || Cached.Name != A.Name || Cached.NameKey != A.NameKey)
		{
			Cached.Language = Lang;
			Cached.Name = A.Name;
			Cached.NameKey = A.NameKey;
			Cached.Text = FText::FromString(!A.Name.empty() ? FString(UTF8_TO_TCHAR(A.Name.c_str()))
				: (!A.NameKey.empty() ? LyudText::Get(FString(UTF8_TO_TCHAR(A.NameKey.c_str()))).ToString() : FString()));
		}
		L.Name = Cached.Text;
		L.Alpha = FMath::Clamp((LabelRange - Dist) / 500.f, 0.f, 1.f);
		const float Dot = (float)FVector::DotProduct((Head - Cam).GetSafeNormal(), Dir);
		if (!bBusy && Dist < CallRange && Dot > BestDot)
		{
			BestDot = Dot;
			Target = A.Id;
		}
	}
	for (FAnimalTagView::FLabel& L : View->Labels)
	{
		L.bTarget = L.Id == Target;
		L.Alpha = L.bTarget ? 1.f : L.Alpha;
	}
}

void AAnimalNameTags::Call()
{
	// (the same press is not also the next line of a talk with somebody of the town)
	if (Target < 0 || CallCooldown > 0.f || PlayerBusy() || !ANpcTalkDirector::UsePressed(UGameplayStatics::GetPlayerController(this, 0)))
	{
		return;
	}
	// the call has no line of its own: while another system's line is up (a bench, a pick-up, a talk offer) that press is
	// that line's, and one E did it and called her unseen as well
	if (const ULyudInventoryUI* LineUI = ULyudInventoryUI::Get(this); LineUI && LineUI->GetPromptOwner())
	{
		return;
	}
	if (UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this))
	{
		if (Life->Hail(Target))
		{
			CallCooldown = 1.2f;
			// called by her name, the hand beckons her too (it said nothing: only the bark back showed the call was made)
			if (UAnimalFriendSubsystem* Friends = UAnimalFriendSubsystem::Get(this))
			{
				Friends->Beckon(false);
			}
			UE_LOG(LogTemp, Log, TEXT("AnimalLife: the player called %d"), Target);
		}
	}
}

#include "Birds/BirdFeeder.h"
#include "UI/LyudQuests.h"

#include "NpcDialogue.h"
#include "Audio/LyudSoundscape.h"
#include "BirdSim.h"
#include "Birds/BirdLife.h"
#include "BirdFeedItem.h"
#include "BirdTame.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Doors/LyudDoor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/LyudGameScreen.h"

// ------------------------------------------------------------------ the feeds' table

namespace LyudBirdFeeds
{
	namespace
	{
		struct FFeed
		{
			float Default = 0.f;
			TMap<FName, float> Like;
		};

		const TMap<FName, FFeed>& Table()
		{
			static TMap<FName, FFeed> Feeds;
			static bool bRead = false;
			if (bRead)
			{
				return Feeds;
			}
			bRead = true;
			FString Text;
			const FString Path = FPaths::ProjectContentDir() / TEXT("BirdsData/feeds.json");
			TSharedPtr<FJsonObject> Root;
			if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
			{
				UE_LOG(LogTemp, Warning, TEXT("Feeds: can't read %s"), *Path);
				return Feeds;
			}
			const TSharedPtr<FJsonObject>* List = nullptr;
			if (!Root->TryGetObjectField(TEXT("feeds"), List))
			{
				return Feeds;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& It : (*List)->Values)
			{
				const TSharedPtr<FJsonObject> O = It.Value->AsObject();
				if (!O)
				{
					continue;
				}
				FFeed F;
				O->TryGetNumberField(TEXT("default"), F.Default);
				const TSharedPtr<FJsonObject>* Like = nullptr;
				if (O->TryGetObjectField(TEXT("like"), Like))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& L : (*Like)->Values)
					{
						F.Like.Add(FName(*L.Key), (float)L.Value->AsNumber());
					}
				}
				Feeds.Add(FName(*It.Key), MoveTemp(F));
			}
			return Feeds;
		}
	}

	bool IsFeed(FName Id)
	{
		return Table().Contains(Id);
	}

	float Like(FName Feed, FName Species, float Unknown)
	{
		const FFeed* F = Table().Find(Feed);
		if (!F)
		{
			return Unknown;
		}
		const float* L = F->Like.Find(Species);
		return FMath::Clamp(L ? *L : F->Default, 0.f, 1.f);
	}

	void LikeTable(FName Feed, float Out[64], float Unknown)
	{
		const std::vector<LyudBirds::FSpecies>& Species = LyudBirds::SpeciesTable();
		const int32 NumSpecies = FMath::Min<int32>((int32)Species.size(), 64);
		// the species' names made once (63 FNames from UTF-8 per table was the cost)
		static TArray<FName> Names;
		// a table per feed and unknown value: the hand (unknown 1) and the feeders (unknown 0) ask in turn every frame,
		// which kept missing a one-entry cache (the feeds' file is read once, so a table never goes stale)
		struct FRow { float V[64]; };
		static TMap<TPair<FName, float>, FRow> Cache;
		if (Names.Num() != NumSpecies)
		{
			Names.Reset(NumSpecies);
			for (int32 I = 0; I < NumSpecies; ++I)
			{
				Names.Add(FName(UTF8_TO_TCHAR(Species[I].Id.c_str())));
			}
			Cache.Reset();
		}
		const TPair<FName, float> Key(Feed, Unknown);
		const FRow* Row = Cache.Find(Key);
		if (!Row)
		{
			FRow New;
			for (int32 I = 0; I < 64; ++I)
			{
				New.V[I] = I < NumSpecies ? Like(Feed, Names[I], Unknown) : Unknown;
			}
			Row = &Cache.Add(Key, New);
		}
		FMemory::Memcpy(Out, Row->V, sizeof(Row->V));
	}
}

namespace
{
	TAutoConsoleVariable<float> CVarFeederFindHours(TEXT("lyud.Feeder.FindHours"), 1.5f,
		TEXT("Game hours after a feed goes into a feeder before the first birds round about find it (all of them have an hour later)."));

	UMaterialInstanceDynamic* BirdFeederPaint(UPrimitiveComponent* C, UObject* Outer, const FLinearColor& Color)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Base || !C)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Outer);
		MID->SetVectorParameterValue(TEXT("Color"), Color);
		for (int32 I = 0; I < C->GetNumMaterials(); ++I)
		{
			C->SetMaterial(I, MID);
		}
		return MID;
	}

	/** The colour of a feed's grains on the tray (sunflower seeds dark, rowan red, mealworms brown...). */
	FLinearColor GrainColor(FName Feed, int32 I)
	{
		const FString F = Feed.ToString();
		if (F == TEXT("feed_rowan"))
		{
			return I % 4 ? FLinearColor(0.55f, 0.08f, 0.03f) : FLinearColor(0.75f, 0.35f, 0.05f);
		}
		if (F == TEXT("feed_mealworm"))
		{
			return FLinearColor(0.42f, 0.27f, 0.12f);
		}
		if (F == TEXT("feed_niger"))
		{
			return FLinearColor(0.03f, 0.03f, 0.03f);
		}
		if (F == TEXT("feed_grain"))
		{
			return I % 3 ? FLinearColor(0.62f, 0.45f, 0.18f) : FLinearColor(0.7f, 0.65f, 0.22f);
		}
		if (F == TEXT("feed_peanuts"))
		{
			return FLinearColor(0.78f, 0.6f, 0.36f);
		}
		if (F == TEXT("feed_suet"))
		{
			return FLinearColor(0.86f, 0.8f, 0.62f);
		}
		return I % 3 ? FLinearColor(0.03f, 0.028f, 0.026f) : FLinearColor(0.72f, 0.55f, 0.25f);
	}

	/** Grain size (cm): a suet cake and peanuts are big lumps, niger tiny. */
	FVector GrainSize(FName Feed)
	{
		const FString F = Feed.ToString();
		if (F == TEXT("feed_suet"))
		{
			return FVector(3.f, 3.f, 1.6f);
		}
		if (F == TEXT("feed_peanuts"))
		{
			return FVector(1.4f, 0.9f, 0.9f);
		}
		if (F == TEXT("feed_rowan"))
		{
			return FVector(0.8f);
		}
		if (F == TEXT("feed_mealworm"))
		{
			return FVector(2.2f, 0.4f, 0.4f);
		}
		if (F == TEXT("feed_niger"))
		{
			return FVector(0.4f, 0.2f, 0.15f);
		}
		return FVector(1.f, 0.5f, 0.3f);
	}
}

// ------------------------------------------------------------------ the feeder

ABirdFeeder::ABirdFeeder()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto Part = [this, Root, Cube](const FName Name, const FVector& Loc, const FVector& Size, const FRotator& Rot = FRotator::ZeroRotator, bool bSolid = false)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Cube);
		C->SetRelativeLocationAndRotation(Loc, Rot);
		C->SetRelativeScale3D(Size / 100.f);
		if (bSolid)
		{
			// the hero walks round it; the birds' ground probes (visibility traces) and the camera see through it
			C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			C->SetCollisionResponseToAllChannels(ECR_Ignore);
			C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		}
		else
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return C;
	};
	const float T = TrayTop, H = TrayHalf;
	// a 7 cm post sunk a little into the ground, two braces under the tray, the tray (a 2 cm board) with a 2.5 cm rim
	Post = Part(TEXT("Post"), FVector(0.f, 0.f, (T - 2.f) / 2.f - 5.f), FVector(7.f, 7.f, T - 2.f + 10.f), FRotator::ZeroRotator, true);
	Tray = Part(TEXT("Tray"), FVector(0.f, 0.f, T - 1.f), FVector(2.f * H, 2.f * H, 2.f), FRotator::ZeroRotator, true);
	int32 N = 0;
	auto W = [&](const FVector& Loc, const FVector& Size, const FRotator& Rot = FRotator::ZeroRotator)
	{
		Wood.Add(Part(FName(*FString::Printf(TEXT("Wood%d"), N++)), Loc, Size, Rot));
	};
	W(FVector(0.f, 0.f, T - 12.f), FVector(4.f, 30.f, 3.f), FRotator(0.f, 0.f, 0.f));
	W(FVector(0.f, 9.f, T - 8.f), FVector(3.f, 3.f, 16.f), FRotator(0.f, 0.f, -40.f));
	W(FVector(0.f, -9.f, T - 8.f), FVector(3.f, 3.f, 16.f), FRotator(0.f, 0.f, 40.f));
	for (int32 S = -1; S <= 1; S += 2)
	{
		W(FVector(S * (H - 0.75f), 0.f, T + 1.25f), FVector(1.5f, 2.f * H, 2.5f));
		W(FVector(0.f, S * (H - 0.75f), T + 1.25f), FVector(2.f * H - 3.f, 1.5f, 2.5f));
	}
	// corner posts and the roof: two planks meeting over the middle, a ridge board
	constexpr float PostH = 30.f;
	for (int32 X = -1; X <= 1; X += 2)
	{
		for (int32 Y = -1; Y <= 1; Y += 2)
		{
			W(FVector(X * (H - 2.f), Y * (H - 2.f), T + PostH / 2.f), FVector(3.f, 3.f, PostH));
		}
	}
	constexpr float Pitch = 32.f;
	const float Half = (H + 6.f) / FMath::Cos(FMath::DegreesToRadians(Pitch));
	const float Rise = (H + 6.f) * FMath::Tan(FMath::DegreesToRadians(Pitch));
	for (int32 S = -1; S <= 1; S += 2)
	{
		Roof.Add(Part(FName(*FString::Printf(TEXT("Roof%d"), S > 0 ? 1 : 0)), FVector(0.f, S * (H + 6.f) / 2.f, T + PostH + Rise / 2.f + 1.f),
			FVector(2.f * H + 10.f, Half, 1.6f), FRotator(0.f, 0.f, S * Pitch)));      // (roll +: +Y side down)
	}
	Roof.Add(Part(TEXT("Ridge"), FVector(0.f, 0.f, T + PostH + Rise + 1.8f), FVector(2.f * H + 12.f, 3.f, 2.f)));
	Heap = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Heap"));
	Heap->SetupAttachment(Root);
	Heap->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Heap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Heap->SetRelativeLocation(FVector(0.f, 0.f, T));
}

void ABirdFeeder::BeginPlay()
{
	Super::BeginPlay();
	// weathered pine, the roof a shade darker
	BirdFeederPaint(Post, this, FLinearColor(0.36f, 0.27f, 0.17f));
	BirdFeederPaint(Tray, this, FLinearColor(0.5f, 0.38f, 0.24f));
	for (UStaticMeshComponent* C : Wood)
	{
		BirdFeederPaint(C, this, FLinearColor(0.46f, 0.35f, 0.22f));
	}
	for (UStaticMeshComponent* C : Roof)
	{
		BirdFeederPaint(C, this, FLinearColor(0.3f, 0.22f, 0.14f));
	}
}

void ABirdFeeder::ShowFeed(FName Feed, float Handfuls)
{
	// asked every frame for every feeder: the same feed and handfuls as the last time is the same heap (and no feed
	// name made into a string to size its grains)
	if (Feed == Shown && Handfuls == ShownHandfuls)
	{
		return;
	}
	ShownHandfuls = Handfuls;
	// a heap that grows with the handfuls: 40 grains a handful (bigger lumps fewer), the newest on top
	const FVector Size = GrainSize(Feed);
	const float PerHandful = FMath::Clamp(40.f / FMath::Max(Size.X * Size.Y, 0.3f), 2.f, 60.f);
	const int32 Grains = FMath::CeilToInt(FMath::Max(Handfuls, 0.f) * PerHandful);
	if (Feed == Shown && Grains == ShownGrains)
	{
		return;
	}
	Shown = Feed;
	ShownGrains = Grains;
	Heap->ClearInstances();
	if (Grains <= 0)
	{
		return;
	}
	if (!HeapMat)
	{
		HeapMat = BirdFeederPaint(Heap, this, GrainColor(Feed, 1));
		HeapFeed = Feed;
	}
	else if (HeapFeed != Feed)
	{
		HeapMat->SetVectorParameterValue(TEXT("Color"), GrainColor(Feed, 1));
		HeapFeed = Feed;
	}
	FRandomStream Rand(2026);
	// all at once (one add for the heap, not one per grain)
	TArray<FTransform> Xf;
	Xf.Reserve(Grains);
	const float Radius = FMath::Min(TrayHalf - 4.f, 6.f + 2.2f * FMath::Sqrt((float)Grains));
	for (int32 I = 0; I < Grains; ++I)
	{
		const float R = Radius * FMath::Sqrt(Rand.FRand());
		const float A = Rand.FRand() * 2.f * PI;
		const float Top = 0.04f * Radius * (1.f - FMath::Square(R / Radius)) * FMath::Min(Handfuls, 3.f);
		const FVector P(R * FMath::Cos(A), R * FMath::Sin(A), Top * FMath::Sqrt(Rand.FRand()) + Size.Z * 0.5f);
		const FRotator Rot(Rand.FRandRange(-20.f, 20.f), Rand.FRand() * 360.f, Rand.FRandRange(-20.f, 20.f));
		Xf.Add(FTransform(Rot, P, Size * 0.01f * Rand.FRandRange(0.85f, 1.15f)));
	}
	Heap->AddInstances(Xf, false);
}

// ------------------------------------------------------------------ the feeders

const FName UBirdFeederSubsystem::FeederItem(TEXT("feeder"));

UBirdFeederSubsystem* UBirdFeederSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UBirdFeederSubsystem>() : nullptr;
}

void UBirdFeederSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(TEXT("Feeders"), this);
	}
}

void UBirdFeederSubsystem::Deinitialize()
{
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(GetWorld()))
	{
		Saves->UnregisterSaveObject(TEXT("Feeders"));
	}
	Super::Deinitialize();
}

void UBirdFeederSubsystem::OnGameSaving_Implementation()
{
	// (States is kept up to date as the birds eat: nothing to copy)
}

void UBirdFeederSubsystem::OnGameLoaded_Implementation()
{
	// a feeder being taken back as the save was loaded is not taken from the loaded ones (its index is the old list's; the
	// pocket it went into is the loaded one too)
	TakeIndex = -1;
	TakeLeft = 0.f;
	// a corrupt or hand-edited slot must not put a feeder at a NaN place or feed NaN handfuls to the bird life
	States.RemoveAll([](const FBirdFeederState& F) { return F.Location.ContainsNaN(); });
	for (FBirdFeederState& F : States)
	{
		F.Yaw = FMath::IsFinite(F.Yaw) ? F.Yaw : 0.f;
		F.Handfuls = FMath::IsFinite(F.Handfuls) ? FMath::Max(F.Handfuls, 0.f) : 0.f;
	}
	SpawnAll();
}

void UBirdFeederSubsystem::SpawnAll()
{
	for (ABirdFeeder* A : Actors)
	{
		if (A)
		{
			A->Destroy();
		}
	}
	Actors.Reset();
	UWorld* World = GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.ObjectFlags |= RF_Transient;
	for (const FBirdFeederState& S : States)
	{
		ABirdFeeder* A = World ? World->SpawnActor<ABirdFeeder>(S.Location, FRotator(0.f, S.Yaw, 0.f), P) : nullptr;
		if (A)
		{
			A->ShowFeed(S.Feed, S.Handfuls);
		}
		Actors.Add(A);
	}
	// put them up in the bird life again: take the old trays down first, or they stay there with the old feed
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && Life->IsRunning() && SimStart == Life->GetStartCount())
	{
		for (int32 Id : SimIds)
		{
			Life->RemoveFeeder(Id);
		}
	}
	SimIds.Reset();
	SimStart = -1;
}

void UBirdFeederSubsystem::Register()
{
	UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	if (!Life || !Life->IsRunning())
	{
		SimStart = -1;
		return;
	}
	if (SimStart == Life->GetStartCount() && SimIds.Num() < States.Num() && Actors.Num() == States.Num())
	{
		// a feeder put up: only its tray goes up (the others stay as they are, birds and all)
		for (int32 I = SimIds.Num(); I < States.Num(); ++I)
		{
			SimIds.Add(Actors[I] ? Life->AddFeeder(Actors[I]->TrayLocation(), ABirdFeeder::TrayHalf - 5.f) : -1);
		}
	}
	else if (SimStart != Life->GetStartCount() || SimIds.Num() != States.Num())
	{
		if (SimStart == Life->GetStartCount())
		{
			for (int32 Id : SimIds)
			{
				Life->RemoveFeeder(Id);
			}
		}
		SimIds.Reset();
		for (int32 I = 0; I < States.Num(); ++I)
		{
			SimIds.Add(Actors.IsValidIndex(I) && Actors[I] ? Life->AddFeeder(Actors[I]->TrayLocation(), ABirdFeeder::TrayHalf - 5.f) : -1);
		}
		SimStart = Life->GetStartCount();
	}
}

float UBirdFeederSubsystem::Ready(const FBirdFeederState& S) const
{
	if (S.Feed.IsNone() || S.Handfuls <= 0.f)
	{
		return 0.f;
	}
	const double Hours = (UGameCalendar::NowIn(GetWorld()) - S.FilledAt).GetTotalHours();
	return FMath::Clamp((float)(Hours - CVarFeederFindHours.GetValueOnGameThread()), 0.f, 1.f);
}

void UBirdFeederSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (Actors.Num() != States.Num())
	{
		SpawnAll();
	}
	Register();
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && SimIds.Num() == States.Num())
	{
		for (int32 I = 0; I < States.Num(); ++I)
		{
			FBirdFeederState& S = States[I];
			S.Handfuls = FMath::Max(0.f, S.Handfuls - Life->TakeFeederEaten(SimIds[I]));
			Life->SetFeeder(SimIds[I], S.Feed, S.Handfuls, Ready(S));
			if (Actors[I])
			{
				Actors[I]->ShowFeed(S.Feed, S.Handfuls);
			}
		}
	}
	UpdatePrompt(World->GetFirstPlayerController());
	TickPour(DeltaTime);
	if (TakeLeft > 0.f && (TakeLeft -= DeltaTime) <= 0.f)
	{
		TakeLeft = 0.f;
		if (States.IsValidIndex(TakeIndex))
		{
			TakeBack(TakeIndex);
		}
		TakeIndex = -1;
	}
}

void UBirdFeederSubsystem::StartPour(const FVector& TrayAt)
{
	PourLeft = 0.85f;
	PourAt = TrayAt;
	const UBirdTameSubsystem* Tame = UBirdTameSubsystem::Get(this);
	bPourPalm = Tame && Tame->IsOffering();
}

void UBirdFeederSubsystem::TickPour(float DeltaTime)
{
	if (PourLeft <= 0.f)
	{
		return;
	}
	PourLeft -= DeltaTime;
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	// over, or a reach, the bars, the rungs or another thing's override took the hand: let go (only this one's)
	if (PourLeft <= 0.f || !Reach || !PC || Reach->IsBusy() || Hero->IsHandTaken() || Hero->IsHidden()
		|| (Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this)))
	{
		PourLeft = 0.f;
		if (Reach)
		{
			Reach->ClearOverrideHold(this);
		}
		return;
	}
	// the hand reaches toward the tray as far as the arm goes (from the right shoulder, as the touch does), a hand's height
	// over its floor, the bag lying in the palm turned up and out so its rolled top tips down over the tray; placed in the
	// look's yaw frame from the eyes every frame, as the touches are, so it stays over the tray while he turns his head
	const FTransform Frame(FRotator(0.0, PC->GetControlRotation().Yaw, 0.0), Hero->EyeLocation());
	const FVector Shoulder = Frame.TransformPosition(FVector(0.0, 17.0, -19.0));
	const FVector Over = PourAt + FVector(0.0, 0.0, 16.0);
	const FVector To = Over - Shoulder;
	const double Dist = To.Size();
	const FVector Palm = Dist > 1.0 ? Shoulder + To / Dist * FMath::Min(Dist - 6.0, 66.0) : Over;
	FHeroHoldPose Pose;
	Pose.Pos = Frame.InverseTransformPositionNoScale(Palm);
	Pose.FingerDir = FVector(1.0, 0.0, -0.2);
	Pose.PalmNormal = FVector(0.0, 0.5, 0.87);
	Pose.Curl = 1.f;
	Pose.PitchFollow = 0.f;
	Pose.BlendTime = 0.28f;
	// the bag in the palm's frame, as it is carried (UBirdTameSubsystem's CarryPose): the fingers close on it
	static const FReachShape BagShape = []()
	{
		FReachShape Shape;
		FReachPrim Box;
		Box.Kind = FReachPrim::EKind::Box;
		Box.Xf = FTransform(FVector(1.5f, 0.f, ABirdFeedBag::HalfDepth + 1.7f));
		Box.Extent = FVector(ABirdFeedBag::HalfWidth, ABirdFeedBag::HalfHeight, ABirdFeedBag::HalfDepth);
		Shape.Prims.Add(Box);
		return Shape;
	}();
	if (bPourPalm)
	{
		// the open palm turned over toward the tray (the seeds slide off it, UBirdTameSubsystem lets them fall)
		Pose.PalmNormal = FVector(0.0, 0.7, 0.2);
		Pose.Curl = 0.1f;
	}
	else
	{
		Pose.Shape = BagShape;
	}
	Reach->SetOverrideHold(Pose, this, EHeroHoldPriority::Offer);
}

int32 UBirdFeederSubsystem::FeederInReach() const
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!Hero || !PC || Hero->IsHidden())
	{
		return -1;
	}
	const FVector Eye = Hero->EyeLocation();
	const FVector Look = PC->GetControlRotation().Vector();
	int32 Best = -1;
	float BestD = 230.f;
	for (int32 I = 0; I < Actors.Num(); ++I)
	{
		if (!Actors[I])
		{
			continue;
		}
		const FVector TrayAt = Actors[I]->TrayLocation();
		const FVector Foot = Actors[I]->GetActorLocation();
		const float D = FVector::Dist2D(Eye, Foot);
		// at arm's length and looking at it (anywhere from its foot to its roof)
		const FVector Mid = (TrayAt + Foot) * 0.5f;
		if (D < BestD && FVector::DotProduct(Look, (Mid - Eye).GetSafeNormal()) > 0.55f)
		{
			BestD = D;
			Best = I;
		}
	}
	return Best;
}

void UBirdFeederSubsystem::UpdatePrompt(APlayerController* PC)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	ULyudInventory* Inv = ULyudInventory::Get(this);
	const ULyudGameMenuSubsystem* Menu = GetWorld()->GetSubsystem<ULyudGameMenuSubsystem>();
	// a door in view takes E: the feeder beside it steps aside (else one press opened the door and filled or took the feeder)
	const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(GetWorld());
	// nor from the saddle or with a bicycle led by hand: E there is the bike's (one press got him off or on and filled or
	// emptied the feeder too)
	const AHeroCharacter* Filler = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	const int32 At = PC && UI && Inv && !UI->IsOpen() && !(Menu && Menu->IsOpen()) && !PC->IsMoveInputIgnored()
		&& !(Doors && Doors->DoorInView()) && !(Filler && (Filler->IsOnBike() || Filler->IsLeadingBike())) ? FeederInReach() : -1;
	if (At < 0)
	{
		if (bPrompt && UI)
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		bPrompt = false;
		return;
	}
	const FBirdFeederState& S = States[At];
	const FName Held = Inv->EquippedItem();
	const FLyudItemDef* Def = ULyudInventory::FindDef(Held);
	const bool bFeed = Def && Def->Kind == ELyudItemKind::Feed;
	const bool bHas = !S.Feed.IsNone() && S.Handfuls > 0.01f;
	// (full as Fill counts it: no whole handful fits; between 4 and 5 left the line offered to fill and E did nothing)
	const bool bFull = FMath::FloorToInt(Capacity - S.Handfuls + 0.01f) <= 0 && S.Feed == Held;
	const int32 Handfuls = FMath::CeilToInt(S.Handfuls);
	const int32 Case = (bFeed ? 1 : 0) | (bHas ? 2 : 0) | (bFull ? 4 : 0);
	// formatted only when what it says changes (standing at a feeder it was every frame)
	const bool bChanged = Held != PromptHeld || S.Feed != PromptFeed || Handfuls != PromptLeft || Case != PromptCase;
	const bool bRelang = LyudText::Language() != PromptLanguage;
	if (bChanged || bRelang)
	{
		PromptHeld = Held;
		PromptFeed = S.Feed;
		PromptLeft = Handfuls;
		PromptCase = Case;
		PromptLanguage = LyudText::Language();
		const FStringFormatArg In(bHas ? ULyudInventory::ItemName(S.Feed).ToString() : FString());
		const FStringFormatArg Left(Handfuls);
		if (bFeed)
		{
			const FStringFormatArg What(ULyudInventory::ItemName(Held).ToString());
			PromptText = bFull ? LyudText::Get(TEXT("ui.feeder.full"), { In, Left })
				: bHas ? LyudText::Get(TEXT("ui.feeder.fill"), { In, Left, What }) : LyudText::Get(TEXT("ui.feeder.fill_empty"), { What });
		}
		else
		{
			PromptText = bHas ? LyudText::Get(TEXT("ui.feeder.take"), { In, Left }) : LyudText::Get(TEXT("ui.feeder.take_empty"));
		}
	}
	// put up on a change, on coming to the feeder, and again once the line is free after another prompt (a door,
	// the vending machine) took it meanwhile; not every frame, or the feeder and that prompt traded the slot each frame;
	// after a language switch rewritten only while the line is the feeder's (it snatched the slot from whatever was up)
	const UObject* LineOwner = UI->GetPromptOwner();
	if (bChanged || !bPrompt || !LineOwner || (bRelang && LineOwner == this))
	{
		UI->SetPrompt(this, PromptText);
	}
	bPrompt = true;
	// (only while the feeder's line is the one showing: the vending machine's or a talk offer's line up over it has the press)
	// (not again while the hand is still on its way to a feeder being taken back)
	if (TakeLeft <= 0.f && UI->PromptAllows(this) && ANpcTalkDirector::UsePressed(PC))
	{
		// the hand goes to the tray: a handful poured in (the seeds rustle out of the bag), or the feeder lifted off its foot
		const FVector TrayAt = Actors.IsValidIndex(At) && Actors[At] ? Actors[At]->TrayLocation()
			: S.Location + FVector(0.f, 0.f, ABirdFeeder::TrayTop);
		const bool bDone = bFeed ? Fill(At, Held, 1) > 0 : true;
		if (!bFeed)
		{
			// taken once the hand is on it (it went in the frame of the press, before the hand had moved)
			TakeIndex = At;
			TakeLeft = 0.3f;
		}
		if (bDone)
		{
			AHeroCharacter* Hand = Cast<AHeroCharacter>(PC->GetPawn());
			if (UHeroReachComponent* Reach = Hand ? Hand->FindReach() : nullptr)
			{
				// the feed bag carried at the hip is on that hand: lent to the pour, it goes to the tray in it (the carry's own
				// hold refused the touch: the hand stayed at the hip while the seeds went in)
				if (bFeed)
				{
					if (UBirdTameSubsystem* Tame = UBirdTameSubsystem::Get(this))
					{
						Tame->LendHand(0.85f);
					}
				}
				// (still refused, the bag carried in it: the bag itself is tipped over the tray)
				// (never over the carried bag: the pour wants it in the hand, tipped over the tray)
				if (!Reach->TouchToward(TrayAt, bFeed ? 0.35f : 0.7f, bFeed ? 0.8f : 0.6f, this, 80.f, false) && bFeed && Reach->IsHolding()
					&& !Reach->IsBusy() && !Reach->HasOverrideHold() && !Hand->IsHandTaken())
				{
					StartPour(TrayAt);
				}
			}
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(bFeed ? FName(TEXT("food_wrap")) : FName(TEXT("sail_bump_wood")), TrayAt, bFeed ? 0.7f : 0.4f);
			}
		}
	}
}

bool UBirdFeederSubsystem::PlaceFromPocket()
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
	auto Note = [Screen](const TCHAR* Key) { if (Screen) { Screen->Toast(LyudText::Get(Key)); } };
	if (!Inv || !Hero || !PC || Inv->Count(FeederItem) < 1)
	{
		return false;
	}
	// on the ground a metre and a bit ahead, level enough, not in the water, not against another feeder or a wall
	const float Yaw = PC->GetControlRotation().Yaw;
	const FVector Ahead = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
	const FVector Spot = Feet + Ahead * 120.f;
	UWorld* World = GetWorld();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(FeederPlace), false, Hero);
	FHitResult Hit;
	const bool bGround = World->LineTraceSingleByChannel(Hit, Spot + FVector(0.f, 0.f, 150.f), Spot - FVector(0.f, 0.f, 200.f), ECC_Visibility, Q);
	FHitResult Wall;
	const bool bBlocked = World->SweepSingleByChannel(Wall, Hero->GetActorLocation(), Spot + FVector(0.f, 0.f, 80.f), FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(30.f), Q);
	bool bNear = false;
	for (const FBirdFeederState& S : States)
	{
		bNear |= FVector::Dist2D(S.Location, Hit.ImpactPoint) < 150.f;
	}
	const bool bWater = Hit.GetActor() && Hit.GetActor()->GetName().Contains(TEXT("Sea"));
	if (!bGround || bBlocked || bNear || bWater || Hit.ImpactNormal.Z < 0.8f)
	{
		Note(TEXT("ui.feeder.cant_place"));
		return false;
	}
	PlaceAt(Hit.ImpactPoint, Yaw + 180.f);
	Inv->Remove(FeederItem);
	Note(TEXT("ui.feeder.placed"));
	return true;
}

int32 UBirdFeederSubsystem::PlaceAt(const FVector& Location, float Yaw)
{
	FBirdFeederState S;
	S.Location = Location;
	S.Yaw = Yaw;
	S.FilledAt = UGameCalendar::NowIn(GetWorld());
	States.Add(S);
	if (Actors.Num() == States.Num() - 1)
	{
		// only the new one: SpawnAll takes every tray down in the bird life too, and the birds feeding on the others flew
		// up as if the feeder had gone
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		P.ObjectFlags |= RF_Transient;
		ABirdFeeder* A = GetWorld() ? GetWorld()->SpawnActor<ABirdFeeder>(S.Location, FRotator(0.f, S.Yaw, 0.f), P) : nullptr;
		if (A)
		{
			A->ShowFeed(S.Feed, S.Handfuls);
		}
		Actors.Add(A);
	}
	else
	{
		SpawnAll();
	}
	UE_LOG(LogTemp, Display, TEXT("Feeder: %d put up at %s"), States.Num() - 1, *Location.ToString());
	return States.Num() - 1;
}

int32 UBirdFeederSubsystem::Fill(int32 Index, FName Feed, int32 Count)
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	// none of it in the pocket: nothing happens (the feed already in the feeder is not thrown out for nothing)
	if (!Inv || !States.IsValidIndex(Index) || Feed.IsNone() || Inv->Count(Feed) <= 0)
	{
		return 0;
	}
	FBirdFeederState& S = States[Index];
	if (S.Feed != Feed || S.Handfuls <= 0.01f)
	{
		// another feed (or none left): the old one is thrown out, and the birds must find the new one
		S.Feed = Feed;
		S.Handfuls = 0.f;
		S.FilledAt = UGameCalendar::NowIn(GetWorld());
	}
	const int32 N = FMath::Min3(Count, Inv->Count(Feed), FMath::FloorToInt(Capacity - S.Handfuls + 0.01f));
	if (N <= 0)
	{
		return 0;
	}
	Inv->Remove(Feed, N);
	S.Handfuls += N;
	if (Actors.IsValidIndex(Index) && Actors[Index])
	{
		Actors[Index]->ShowFeed(S.Feed, S.Handfuls);
	}
	UE_LOG(LogTemp, Display, TEXT("Feeder: %d gets %d of %s (%.1f)"), Index, N, *Feed.ToString(), S.Handfuls);
	// reported as every game event is (ULyudQuests::Notify): the quests, the diary's day and the town's rumours hear it
	ULyudQuests::Notify(this, TEXT("feeder_fill"), Feed.ToString(), N);
	if (const ULyudQuests* Quests = ULyudQuests::Get(this))
	{
		// and where: "feed_rowan@rowan_grove" for a quest that wants the feeder in a certain place
		for (const FName& Place : Quests->InsidePlaces())
		{
			ULyudQuests::Notify(this, TEXT("feeder_fill_at"), Feed.ToString() + TEXT("@") + Place.ToString(), N);
		}
	}
	return N;
}

void UBirdFeederSubsystem::TakeBack(int32 Index)
{
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Inv || !States.IsValidIndex(Index))
	{
		return;
	}
	const FBirdFeederState S = States[Index];
	if (UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this); Life && SimIds.IsValidIndex(Index) && SimStart == Life->GetStartCount())
	{
		Life->RemoveFeeder(SimIds[Index]);
		SimIds.RemoveAt(Index);
	}
	if (Actors.IsValidIndex(Index))
	{
		if (Actors[Index])
		{
			Actors[Index]->Destroy();
		}
		Actors.RemoveAt(Index);
	}
	States.RemoveAt(Index);
	Inv->Add(FeederItem);
	if (!S.Feed.IsNone() && S.Handfuls >= 1.f)
	{
		Inv->Add(S.Feed, FMath::FloorToInt(S.Handfuls));
	}
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	bPrompt = false;
}

TArray<int32> UBirdFeederSubsystem::BirdsOn(int32 Index) const
{
	const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(this);
	return Life && SimIds.IsValidIndex(Index) ? Life->BirdsOnFeeder(SimIds[Index]) : TArray<int32>();
}

void UBirdFeederSubsystem::Age(int32 Index, float Hours)
{
	if (States.IsValidIndex(Index))
	{
		States[Index].FilledAt = UGameCalendar::NowIn(GetWorld()) - FTimespan::FromHours(Hours);
	}
}

// ------------------------------------------------------------------ console

static FAutoConsoleCommandWithWorldAndArgs GFeederPlaceCmd(TEXT("lyud.Feeder.Place"),
	TEXT("Sets a feeder up in front of the hero (gives one if the pocket has none)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		ULyudInventory* Inv = ULyudInventory::Get(World);
		UBirdFeederSubsystem* F = UBirdFeederSubsystem::Get(World);
		if (Inv && F)
		{
			if (Inv->Count(UBirdFeederSubsystem::FeederItem) < 1)
			{
				Inv->Add(UBirdFeederSubsystem::FeederItem);
			}
			UE_LOG(LogTemp, Display, TEXT("FEEDER place %s"), F->PlaceFromPocket() ? TEXT("ok") : TEXT("refused"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GFeederFillCmd(TEXT("lyud.Feeder.Fill"),
	TEXT("lyud.Feeder.Fill <feed> [handfuls] [feeder]: pours feed (given to the hero if missing) into a feeder (default the newest)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudInventory* Inv = ULyudInventory::Get(World);
		UBirdFeederSubsystem* F = UBirdFeederSubsystem::Get(World);
		if (!Inv || !F || F->Num() == 0)
		{
			return;
		}
		const FName Feed(Args.Num() > 0 ? *Args[0] : TEXT("bird_feed"));
		const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 5;
		const int32 Index = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : F->Num() - 1;
		if (Inv->Count(Feed) < N)
		{
			Inv->Add(Feed, N - Inv->Count(Feed));
		}
		UE_LOG(LogTemp, Display, TEXT("FEEDER fill %d %s: %d"), Index, *Feed.ToString(), F->Fill(Index, Feed, N));
	}));

static FAutoConsoleCommandWithWorldAndArgs GFeederAgeCmd(TEXT("lyud.Feeder.Age"),
	TEXT("lyud.Feeder.Age <hours> [feeder]: as if the feed went into the feeder that many game hours ago."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBirdFeederSubsystem* F = UBirdFeederSubsystem::Get(World); F && F->Num() > 0)
		{
			F->Age(Args.Num() > 1 ? FCString::Atoi(*Args[1]) : F->Num() - 1, Args.Num() > 0 ? FCString::Atof(*Args[0]) : 3.f);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GFeederReportCmd(TEXT("lyud.Feeder.Report"),
	TEXT("Logs every feeder: its feed, handfuls, and the birds on it (FEEDER lines)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		const UBirdFeederSubsystem* F = UBirdFeederSubsystem::Get(World);
		const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(World);
		if (!F)
		{
			return;
		}
		for (int32 I = 0; I < F->Num(); ++I)
		{
			const FBirdFeederState& S = F->State(I);
			FString Birds;
			for (int32 Id : F->BirdsOn(I))
			{
				FBirdLifeInfo Info;
				if (Life && Life->GetBird(Id, Info))
				{
					Birds += FString::Printf(TEXT(" %s(%d, trust %.2f)"), *Info.SpeciesId.ToString(), Id, Info.Trust);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("FEEDER %d at %s: %s x%.2f, filled %.2f h ago; on it:%s"), I, *S.Location.ToString(), *S.Feed.ToString(),
				S.Handfuls, (UGameCalendar::NowIn(World) - S.FilledAt).GetTotalHours(), *Birds);
		}
	}));

static TWeakObjectPtr<ACameraActor> GFeederCamera;
static FAutoConsoleCommandWithWorldAndArgs GFeederCamCmd(TEXT("lyud.Feeder.Cam"),
	TEXT("lyud.Feeder.Cam [feeder] [cm away] [cm up] [deg round] | off: views a feeder's tray from a camera beside it (headless checks)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UBirdFeederSubsystem* F = UBirdFeederSubsystem::Get(World);
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!F || !PC)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0] == TEXT("off"))
		{
			PC->SetViewTarget(PC->GetPawn());
			return;
		}
		const ABirdFeeder* A = F->Actor(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : F->Num() - 1);
		if (!A)
		{
			return;
		}
		const float Dist = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 130.f;
		const float Up = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 35.f;
		const float Round = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 40.f;
		const FVector Tray = A->TrayLocation() + FVector(0.f, 0.f, 4.f);
		const FVector At = Tray + FRotator(0.f, A->GetActorRotation().Yaw + Round, 0.f).Vector() * Dist + FVector(0.f, 0.f, Up);
		// one per world: a camera left in another world (the editor's, another PIE client's) is not looked through from this one
		if (!GFeederCamera.IsValid() || GFeederCamera->GetWorld() != World)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			GFeederCamera = World->SpawnActor<ACameraActor>(At, (Tray - At).Rotation(), P);
			if (GFeederCamera.IsValid())
			{
				GFeederCamera->GetCameraComponent()->SetFieldOfView(50.f);
				GFeederCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
			}
		}
		if (GFeederCamera.IsValid())
		{
			GFeederCamera->SetActorLocationAndRotation(At, (Tray - At).Rotation());
			PC->SetViewTarget(GFeederCamera.Get());
		}
	}));

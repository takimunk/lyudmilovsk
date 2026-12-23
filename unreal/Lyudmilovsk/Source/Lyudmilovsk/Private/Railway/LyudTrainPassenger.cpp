#include "Railway/LyudTrainPassenger.h"
#include "LyudStr.h"

#include "RailTicketModel.h"
#include "../City/CityKit.h"
#include "City/SLyudCityPage.h"
#include "Audio/LyudSoundscape.h"
#include "Dev/LyudDev.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "LyudGoodsItem.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "NpcDialogue.h"
#include "People/PeopleLife.h"
#include "People/LyudHandOff.h"
#include "Plants/GameCalendar.h"
#include "Railway/LyudRailway.h"
#include "Railway/LyudTrain.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudQuests.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudPassenger, Log, All);

namespace LyudPassengerImpl
{
	/** The conductor's body (a shared crowd look), only once its model is in memory (a body made on the spot stalls the
	 *  frame); null meanwhile, or if the model doesn't exist (not loaded: no spawn and failed Setup every frame). */
	ANpcBody* ConductorBody(UObject* Ctx, UWorld* World, const FString& ModelName, const FVector& At)
	{
		const FString Path = FString::Printf(TEXT("/Game/Characters/Humans/%s/SK_%s.SK_%s"), *ModelName, *ModelName, *ModelName);
		if (ModelName.IsEmpty() || !World || !ANpcBody::IsModelReady(Ctx, ModelName) || !FindObject<UObject>(nullptr, *Path))
		{
			return nullptr;
		}
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANpcBody* Body = World->SpawnActor<ANpcBody>(At, FRotator::ZeroRotator, SP);
		if (Body && !Body->Setup(ModelName, FString()))
		{
			Body->Destroy();
			Body = nullptr;
		}
		if (Body)
		{
			ANpcBody::ReleaseModel(Ctx, ModelName);      // the body holds it now
			Body->Tags.Add(TEXT("NoTalk"));
			// (the conductor wears a look of one of the story's people: a lookalike to lyud.People.Unique, not them)
			if (const UPeopleLifeSubsystem* Life = UPeopleLifeSubsystem::Get(World))
			{
				Life->MarkBorrowedLook(Body, -1, ModelName);
			}
		}
		return Body;
	}

	const TCHAR* DataFile = TEXT("Railway/passenger.json");
	const TCHAR* BuiltFile = TEXT("Railway/railway_built.json");
	const TCHAR* PropMat = TEXT("/Game/City/M_CityProp.M_CityProp");
	const FName SaveKey(TEXT("TrainPassenger"));
	const FName Ticket(TEXT("rail_ticket"));
	const FName TicketPunched(TEXT("rail_ticket_punched"));
	constexpr float BoxUseCm = 170.f;        // how near the box's front the hero must stand
	constexpr float StandOffCm = 95.f;       // the conductor stops this short of the hero, along the aisle
	constexpr double AskSeconds = 2.6;       // "your ticket?" before the verdict
	constexpr double AnswerSeconds = 4.5;
	constexpr float BoxBackCm = 45.f;        // the box against the platform's railing (as the nameboard)
	constexpr double BoxAlongM = -4.5;       // metres along the line from the halt's middle (between the board and the shelter)
	/** On the box (its frame, cm: BuildTicketBox's metres): the coin slot and the ticket's mouth, a little proud of the face. */
	const FVector BoxSlotLocal(18.2f, 12.f, 136.f);
	const FVector BoxMouthLocal(18.4f, -8.f, 102.f);
	/** Buying, seconds from E: the fingers at the slot and the coins heard; the box clacks and the ticket comes out of the mouth
	 *  over BuyPrintFor; the hand takes it then (gone, for good, after BuyGiveUp). */
	constexpr float BuyCoinsAt = 0.3f;
	constexpr float BuyPrintAt = 0.7f;
	constexpr float BuyPrintFor = 0.4f;
	constexpr float BuyGiveUp = 4.f;
	constexpr float TicketHalfCm = 2.85f;    // half the ticket's length (LyudInventory: rail_ticket 3 x 5.7 cm)

	FText Key(const std::string& S) { return LyudText::Get(LyudStr::Str(S)); }

	/** The ticket box, a Showa country halt's machine: an iron foot, a green pedestal and cabinet with a rounded lid, the
	 *  cream face in a chrome frame (a lit price strip at its top, the coin slot on a chrome plate, three brass buttons,
	 *  the ticket's mouth over a chrome lip, the coin return cup), an amber lamp with a little iron hat on top (the lamp
	 *  and the strip glow from UV2, the material's Glow). One mesh, one material. Front +X, origin on the deck, metres. */
	void BuildTicketBox(CityKit::FMesh& M)
	{
		using namespace CityKit;
		const FSkin Green = Paint(46, 92, 64, 0.5f);
		const FSkin Cream = Paint(232, 222, 196, 0.6f);
		const FSkin Dark = Paint(30, 30, 30, 0.4f);
		const FSkin Chrome = Paint(196, 198, 200, 0.22f);
		const FSkin Brass = Paint(180, 130, 50, 0.3f);
		FSkin Lamp = Paint(255, 190, 90, 0.2f);
		Lamp.Glow = 1.f;
		FSkin Strip = Paint(250, 236, 200, 0.3f);
		Strip.Glow = 1.f;
		Strip.GlowTint = 1.f;
		const FSkin Foot = Iron();
		M.Box(FVector(0, 0, 0.03), FVector(0.17, 0.25, 0.03), Foot, FRotator::ZeroRotator, true);
		M.Box(FVector(0, 0, 0.47), FVector(0.08, 0.13, 0.41), Green);
		M.Box(FVector(0, 0, 0.9), FVector(0.15, 0.25, 0.02), Green);
		M.Box(FVector(0, 0, 1.22), FVector(0.17, 0.27, 0.34), Green);
		M.Tube(FVector(0, -0.272, 1.56), FVector(0, 0.272, 1.56), 0.17, 0.17, 16, Green, true, true);
		// the face and its frame
		M.Box(FVector(0.172, 0, 1.25), FVector(0.004, 0.22, 0.25), Cream);
		for (const float Zf : { 0.995f, 1.505f })
		{
			M.Bar(FVector(0.178, -0.235, Zf), FVector(0.178, 0.235, Zf), 0.012f, 0.02f, Chrome);
		}
		for (const float Yf : { -0.228f, 0.228f })
		{
			M.Bar(FVector(0.178, Yf, 0.985), FVector(0.178, Yf, 1.515), 0.02f, 0.012f, Chrome, FVector::ForwardVector);
		}
		M.Box(FVector(0.179, 0.0, 1.44), FVector(0.003, 0.16, 0.035), Strip);                // the price strip
		M.Box(FVector(0.178, 0.12, 1.34), FVector(0.002, 0.05, 0.035), Chrome);              // the coin plate
		M.Box(FVector(0.182, 0.12, 1.345), FVector(0.002, 0.028, 0.005), Dark);              // the coin slot
		for (const float Yb : { -0.1f, 0.0f, 0.1f })
		{
			M.Tube(FVector(0.176, Yb, 1.2), FVector(0.192, Yb, 1.2), 0.018f, 0.016f, 10, Brass, false, true);
		}
		M.Box(FVector(0.179, -0.06, 1.05), FVector(0.003, 0.08, 0.012), Dark);               // where the ticket comes out
		M.Box(FVector(0.2, -0.06, 1.03), FVector(0.025, 0.09, 0.006), Chrome);               // its lip
		M.Box(FVector(0.19, 0.13, 1.04), FVector(0.016, 0.04, 0.028), Dark);                 // the coin return cup
		// the lamp on the lid
		M.Tube(FVector(0, 0, 1.70), FVector(0, 0, 1.74), 0.045f, 0.04f, 10, Foot, false, true);
		M.Sphere(FVector(0.0, 0, 1.79), 0.055f, 10, Lamp);
		M.Tube(FVector(0, 0, 1.835), FVector(0, 0, 1.87), 0.07f, 0.015f, 10, Foot, true, true);
		M.Collide(FVector(0, 0, 0.88), FVector(0.2, 0.3, 0.88));
	}

	/** Years by the sea on the box (its colour is in the vertex colour, so this is free): grime and splashes rising from the
	 *  deck, the iron foot rusty, the green sun-faded on top and rubbed to dark primer at the front corners, the cream face
	 *  greyed by hands round the buttons and the coin plate, a little unevenness from vertex to vertex. Glass left alone. */
	void WeatherTicketBox(CityKit::FMesh& M)
	{
		const FVector4f RustCol(0.11f, 0.045f, 0.02f, 0.9f);
		auto Mix = [](const FVector4f& A, const FVector4f& B, float T) { return A + (B - A) * T; };
		for (int32 I = 0; I < M.Pos.Num(); I++)
		{
			if (M.UV2[I].X > 0.f)
			{
				continue;
			}
			const FVector3f Pm = M.Pos[I] / 100.f;
			FVector4f& C = M.Col[I];
			const float Lum = C.X * 0.3f + C.Y * 0.59f + C.Z * 0.11f;
			const bool bGreen = C.Y > C.X * 1.3f && C.Y > C.Z;
			const bool bCream = Lum > 0.5f && C.X > C.Z * 1.1f;
			// unevenness: a hash of where the vertex is (the same on every build)
			const uint32 Hh = HashCombine(GetTypeHash(FMath::RoundToInt(Pm.X * 400.f)), HashCombine(GetTypeHash(FMath::RoundToInt(Pm.Y * 400.f)), GetTypeHash(FMath::RoundToInt(Pm.Z * 400.f))));
			const float Mottle = 0.93f + 0.1f * float(Hh % 1000u) / 1000.f;
			float Shade = FMath::Lerp(0.55f, 1.f, FMath::SmoothStep(0.f, 1.1f, Pm.Z)) * Mottle;
			if (bGreen && M.Nrm[I].Z > 0.5f)
			{
				// sun-faded lid and ledges
				C = Mix(C, FVector4f(Lum * 1.25f + 0.04f, Lum * 1.35f + 0.05f, Lum * 1.2f + 0.04f, C.W), 0.3f);
			}
			if (bGreen && Pm.X > 0.13f && FMath::Abs(Pm.Y) > 0.24f)
			{
				C = Mix(C, FVector4f(0.075f, 0.075f, 0.07f, 0.8f), 0.4f);
			}
			if (bCream && Pm.X > 0.16f && Pm.Z > 1.0f && Pm.Z < 1.42f)
			{
				Shade *= 0.82f;      // hands
			}
			if (Pm.Z < 0.07f)
			{
				C = Mix(C, RustCol, 0.55f);
			}
			C.X *= Shade;
			C.Y *= Shade;
			C.Z *= Shade;
			C.W = FMath::Min(1.f, C.W + (1.f - Shade) * 0.5f);
		}
	}
}

ULyudTrainPassenger::ULyudTrainPassenger() = default;
ULyudTrainPassenger::~ULyudTrainPassenger() = default;

ULyudTrainPassenger* ULyudTrainPassenger::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudTrainPassenger>() : nullptr;
}

void ULyudTrainPassenger::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld())
	{
		return;
	}
	bWorld = true;
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&InWorld))
	{
		Saves->RegisterSaveObject(LyudPassengerImpl::SaveKey, this);
	}
}

void ULyudTrainPassenger::Deinitialize()
{
	EndBuy();
	EndConductor();
	Unsay();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->UnregisterSaveObject(LyudPassengerImpl::SaveKey);
	}
	bWorld = false;
	Super::Deinitialize();
}

bool ULyudTrainPassenger::LoadModel()
{
	if (bLoaded)
	{
		return Model.IsValid();
	}
	bLoaded = true;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / LyudPassengerImpl::DataFile)))
	{
		UE_LOG(LogLyudPassenger, Display, TEXT("Passenger: no %s"), LyudPassengerImpl::DataFile);
		return false;
	}
	TPimplPtr<LyudTicket::FModel> M = MakePimpl<LyudTicket::FModel>();
	if (!M->Load(std::string(TCHAR_TO_UTF8(*Text))))
	{
		UE_LOG(LogLyudPassenger, Warning, TEXT("Passenger: %s"), *LyudStr::Str(M->LastError));
		return false;
	}
	Model = MoveTemp(M);
	return true;
}

// --- the ticket boxes on the halts

void ULyudTrainPassenger::BuildBoxes()
{
	UWorld* World = GetWorld();
	ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(World);
	if (!World || !R || !R->IsRunning())
	{
		return;
	}
	bBoxesBuilt = true;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / LyudPassengerImpl::BuiltFile)))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return;
	}
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, LyudPassengerImpl::PropMat, nullptr, LOAD_NoWarn | LOAD_Quiet);
	CityKit::FMesh Kit;
	LyudPassengerImpl::BuildTicketBox(Kit);
	LyudPassengerImpl::WeatherTicketBox(Kit);
	UStaticMesh* Mesh = Kit.Build(this, TEXT("SM_RailTicketBox"), true);
	const TArray<TSharedPtr<FJsonValue>>* Stops = nullptr;
	if (!Root->TryGetArrayField(TEXT("stops"), Stops) || !Stops)
	{
		return;
	}
	const double Edge = ULyudRailwaySubsystem::PlatformEdge * 100.0, Wd = ULyudRailwaySubsystem::PlatformWidth * 100.0;
	for (const TSharedPtr<FJsonValue>& V : *Stops)
	{
		const TSharedPtr<FJsonObject> St = V->AsObject();
		if (!St.IsValid())
		{
			continue;
		}
		const double Sm = St->GetNumberField(TEXT("s")) + LyudPassengerImpl::BoxAlongM;
		const int32 Side = int32(St->GetNumberField(TEXT("side")));
		const FVector At = R->LineToWorld(Sm, Side * (Edge + Wd - LyudPassengerImpl::BoxBackCm) / 100.0, ULyudRailwaySubsystem::PlatformOverRail);
		const FVector Rail = R->LineToWorld(Sm, 0.0, 0.0);
		const FVector Facing = FVector(Rail.X - At.X, Rail.Y - At.Y, 0.0).GetSafeNormal();
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), At, Facing.Rotation(), SP);
		if (!A)
		{
			continue;
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A, TEXT("TicketBox"));
		A->SetRootComponent(C);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		C->RegisterComponent();
		C->SetWorldLocationAndRotation(At, Facing.Rotation());
		if (Mat)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Mat, C);
			MID->SetScalarParameterValue(TEXT("Glow"), 0.6f);
			C->SetMaterial(0, MID);
		}
		BoxActors.Add(A);
		Boxes.Add({ At + Facing * 20.0 + FVector(0, 0, 120.0), Facing });
	}
	UE_LOG(LogLyudPassenger, Display, TEXT("Passenger: %d ticket boxes on the halts"), Boxes.Num());
}

void ULyudTrainPassenger::TickBoxes(AHeroCharacter* Hero, APlayerController* PC)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	ULyudInventory* Inv = ULyudInventory::Get(this);
	int32 Near = -1;
	// (not from the saddle or with a bicycle led by hand: E there is the bike's, one press got him off and bought a ticket)
	if (Hero && PC && UI && Inv && !UI->IsOpen() && !Hero->IsSeated() && !Hero->IsOnBike() && !Hero->IsLeadingBike())
	{
		const FVector Eye = Hero->GetPawnViewLocation();
		const FVector View = PC->GetControlRotation().Vector();
		for (int32 I = 0; I < Boxes.Num(); ++I)
		{
			const FVector To = Boxes[I].Front - Eye;
			if (FVector::Dist2D(Hero->GetActorLocation(), Boxes[I].Front) < LyudPassengerImpl::BoxUseCm
				&& FVector::DotProduct(To.GetSafeNormal(), View) > 0.55 && FVector::DotProduct(-Boxes[I].Facing, View) > 0.0)
			{
				Near = I;
			}
		}
	}
	const int32 Fare = Model ? Model->Fare : 5;
	// (said again after a language switch while the line is still ours, and once the one slot came free after a door or
	// another prompt took it: the line was gone for good, E still buying; not taken back while the other line is up, or the
	// two would trade the slot every frame)
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (UI && (Near != PromptBox
		|| (Near >= 0 && (!LineOwner || (LineOwner == this && PromptBoxLanguage != LyudText::Language())))))
	{
		PromptBox = Near;
		PromptBoxLanguage = LyudText::Language();
		const bool bHave = Inv && Inv->Count(LyudPassengerImpl::Ticket) > 0;
		UI->SetPrompt(this, Near >= 0 ? LyudText::Get(bHave ? TEXT("rail.ticket.have") : TEXT("rail.ticket.prompt"), { FStringFormatArg(Fare) }) : FText::GetEmpty());
	}
	// a press that moves a talk on (somebody waiting on the platform) does not also buy a ticket; nor one while another line is
	// up over the ticket line (a door, a talk offer, a bench): one E did that and paid a fare unseen
	// (nor while the last ticket is still coming out: one at a time)
	if (Near >= 0 && BuyBox < 0 && UI->PromptAllows(this) && ANpcTalkDirector::UsePressed(PC))
	{
		ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
		if (!Inv->Spend(Fare))
		{
			if (Screen)
			{
				Screen->Toast(LyudText::Get(TEXT("rail.ticket.no_money"), { FStringFormatArg(Fare) }));
			}
			return;
		}
		Inv->Add(LyudPassengerImpl::Ticket, 1);
		// the fingers to the coin slot (the coins heard as they get there), then the box prints the ticket and the hand takes
		// it out of the mouth (TickBuy); out of the arm's reach: the same beats without the hand
		BuyBox = BoxActors.IsValidIndex(Near) && IsValid(BoxActors[Near]) ? Near : -1;
		BuyClock = 0.f;
		bBuyCoins = false;
		bBuyTaken = false;
		if (BuyBox >= 0)
		{
			if (UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero))
			{
				if (!Reach->IsBusy())
				{
					Reach->TouchToward(BoxActors[BuyBox]->GetActorTransform().TransformPosition(LyudPassengerImpl::BoxSlotLocal), 0.6f, 0.55f, this, 85.f);
				}
			}
		}
		else if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("rest_coins"), Boxes[Near].Front, 0.7f);
		}
		if (Screen)
		{
			Screen->Toast(LyudText::Get(TEXT("rail.ticket.bought"), { FStringFormatArg(Fare) }));
		}
		PromptBox = -2;      // the prompt is said again (now "you have a ticket")
	}
}

void ULyudTrainPassenger::EndBuy()
{
	if (BuyTicket && !bBuyTaken)
	{
		BuyTicket->Destroy();
	}
	BuyTicket = nullptr;
	BuyBox = -1;
}

void ULyudTrainPassenger::TickBuy(AHeroCharacter* Hero, float DeltaTime)
{
	if (BuyBox < 0)
	{
		return;
	}
	const AActor* Box = BoxActors.IsValidIndex(BuyBox) ? BoxActors[BuyBox].Get() : nullptr;
	UWorld* World = GetWorld();
	// (gone a bird, the box gone, or the hand never came for it: what came out goes; it is in his pocket already)
	if (!Hero || !Box || !World || BuyClock > LyudPassengerImpl::BuyGiveUp)
	{
		EndBuy();
		return;
	}
	BuyClock += DeltaTime;
	const FTransform BoxXf = Box->GetActorTransform();
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (!bBuyCoins && BuyClock >= LyudPassengerImpl::BuyCoinsAt)
	{
		bBuyCoins = true;
		if (Sound)
		{
			Sound->PlayEffect(TEXT("rest_coins"), BoxXf.TransformPosition(LyudPassengerImpl::BoxSlotLocal), 0.6f);
		}
	}
	const FVector Out = BoxXf.GetUnitAxis(EAxis::X);
	const FVector Mouth = BoxXf.TransformPosition(LyudPassengerImpl::BoxMouthLocal);
	if (!BuyTicket && !bBuyTaken && BuyClock >= LyudPassengerImpl::BuyPrintAt)
	{
		// the box clacks and the card starts out of its mouth, lying flat, its top first
		if (Sound)
		{
			Sound->PlayEffect(TEXT("sail_block_click"), Mouth, 0.5f);
		}
		ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
		BuyTicket = UI ? UI->SpawnHeld(LyudPassengerImpl::Ticket, Mouth - Out * LyudPassengerImpl::TicketHalfCm) : nullptr;
		if (ALyudGoodsItem* Card = Cast<ALyudGoodsItem>(BuyTicket.Get()))
		{
			Card->LieDown(Mouth - Out * LyudPassengerImpl::TicketHalfCm, Out);
		}
		else if (BuyTicket)
		{
			BuyTicket->Destroy();
			BuyTicket = nullptr;
		}
		if (!BuyTicket)
		{
			bBuyTaken = true;     // no look for it: nothing to take
		}
	}
	if (!BuyTicket || bBuyTaken)
	{
		if (bBuyTaken && (!BuyTicket || !IsValid(BuyTicket)))
		{
			BuyTicket = nullptr;
			BuyBox = -1;
		}
		return;
	}
	const float A = FMath::Clamp((BuyClock - LyudPassengerImpl::BuyPrintAt) / LyudPassengerImpl::BuyPrintFor, 0.f, 1.f);
	// pushed out in little jerks, as a ticket printer's rollers feed it (three steps), then it stops, most of it out
	const float Steps = (FMath::Floor(A * 3.f) + FMath::SmoothStep(0.f, 1.f, FMath::Frac(A * 3.f))) / 3.f;
	BuyTicket->SetActorLocation(Mouth + Out * FMath::Lerp(-LyudPassengerImpl::TicketHalfCm, LyudPassengerImpl::TicketHalfCm * 0.55f, Steps));
	if (A < 1.f)
	{
		return;
	}
	// out: the fingers take it from the mouth into the pocket (a card's soft sound as it goes in); walked off, it waits
	// (BuyGiveUp)
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	const ALyudGoodsItem* Card = Cast<ALyudGoodsItem>(BuyTicket.Get());
	if (!Reach || !Card || Reach->IsBusy() || Hero->IsHandTaken()
		|| FVector::Dist2D(Hero->GetActorLocation(), Mouth) > LyudPassengerImpl::BoxUseCm + 30.f)
	{
		return;
	}
	TWeakObjectPtr<ULyudTrainPassenger> Self(this);
	const FVector At = Mouth;
	if (Reach->Take(Card->MakeReachItem(), [Self, At]()
		{
			if (ULyudSoundscapeSubsystem* S = Self.IsValid() ? ULyudSoundscapeSubsystem::Get(Self.Get()) : nullptr)
			{
				S->PlayEffect(TEXT("diary_take"), At, 0.45f);
			}
		}))
	{
		// the reach owns it now (stowed and destroyed in the pocket)
		bBuyTaken = true;
		BuyTicket = nullptr;
		BuyBox = -1;
	}
}

// --- the ride: announcements, the conductor's turn

FText ULyudTrainPassenger::StopName(int32 Stop) const
{
	const ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	return R && Stop >= 0 ? LyudText::Get(R->GetStopNameKey(Stop)) : FText::GetEmpty();
}

int32 ULyudTrainPassenger::NextStop(int32 Stop, int32 Dir) const
{
	const ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	const int32 N = R ? R->NumStops() : 0;
	const int32 Next = Stop + (Dir >= 0 ? 1 : -1);
	return Stop >= 0 && Next >= 0 && Next < N ? Next : -1;
}

float ULyudTrainPassenger::AlongOf(const FVector& World) const
{
	const ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	const ALyudTrain* T = R && RideTrain >= 0 ? R->GetTrain(RideTrain) : nullptr;
	if (!T)
	{
		return 0.f;
	}
	const double S = T->GetInfo().S;
	return (float)FVector::DotProduct(World - R->LineToWorld(S, 0.0, 0.0), R->LineDir(S));
}

void ULyudTrainPassenger::TickTrain(AHeroCharacter* Hero, float DeltaTime)
{
	UWorld* World = GetWorld();
	ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	if (!World || !R || !R->IsRunning())
	{
		return;
	}
	if (!Hero)
	{
		// the player flies as a bird, the body they left rides on (ALyudTrain carries it): the conductor on his way to it is
		// not walked any more, so he goes (left as he was, he stood where the train had been, out over the sea, and jumped
		// back into the car when the player came back). The ride itself stands: he comes again on the next stretch.
		if (Walk != EWalk::None)
		{
			EndConductor();
		}
		return;
	}
	// which car he is in (none: the ride is over)
	int32 In = -1;
	for (int32 T = 0; T < R->NumTrains() && In < 0; ++T)
	{
		const ALyudTrain* Tr = R->GetTrain(T);
		if (Tr && Tr->IsInside(Hero->GetActorLocation()))
		{
			In = T;
		}
	}
	if (In != RideTrain)
	{
		if (In < 0)
		{
			EndConductor();
		}
		RideTrain = In;
		LastStop = -2;
		bPunchedThisRide = In >= 0 && In == PunchedTrain;   // still punched for the train he was in when the game was saved
		if (!bPunchedThisRide)
		{
			PunchedTrain = -1;
		}
		// punched (a game saved on the ride and loaded) counts as checked on this stretch: else the next departure took the
		// punch away and the conductor wanted a new ticket for the ride he had paid
		bCheckedThisRide = bPunchedThisRide;
		// warned or fined on this ride before the game was saved: still so after the load (forgotten, the next stretch's
		// check counted the same ride as one more offence and took the fine a second time)
		bOffenceThisRide = In >= 0 && In == OffenceTrain;
		if (!bOffenceThisRide)
		{
			OffenceTrain = -1;
			bOffenceSettled = false;
		}
		bSettledThisRide = bOffenceThisRide && bOffenceSettled;
		ConductorAt = -1.0;
	}
	if (RideTrain < 0)
	{
		return;
	}
	const FLyudTrainInfo Info = R->GetTrain(RideTrain)->GetInfo();
	if (LastStop == -2)
	{
		LastStop = Info.Stop;
		bLastDoors = Info.bDoorsOpen;
		LastDir = Info.Dir;
	}
	const double Now = World->GetTimeSeconds();
	// the announcer's title is looked up only when something is said (not every frame of the ride)
	const auto Title = [] { return LyudText::Get(TEXT("rail.announce.title")); };
	if (bLastDoors && !Info.bDoorsOpen)
	{
		Say(Title(), LyudText::Get(TEXT("rail.announce.doors")), 3.5f);
	}
	if (LastStop >= 0 && Info.Stop < 0)
	{
		// off from a halt: the next one, and the conductor's round of this stretch
		const int32 Next = NextStop(LastStop, Info.Dir);
		if (Next >= 0)
		{
			// the Yellow Arrow's announcer names the train first (docs/railway.md "The Yellow Arrow")
			Say(Title(), LyudText::Get(Info.bYellowArrow ? TEXT("rail.announce.next_arrow") : TEXT("rail.announce.next"),
				{ FStringFormatArg(StopName(Next).ToString()) }), 5.f);
		}
		// a punched ticket holds for the whole stay aboard (one ride): it is not taken away because the conductor missed a
		// stretch (still walking out from the last check when the train left), or the next check wanted a new ticket
		bCheckedThisRide = false;
		// one warning or one fine a ride: he was fined again on every stretch (four times on a round trip)
		if (Model && Walk == EWalk::None && !bSettledThisRide)
		{
			ConductorAt = Now + Model->StartAfter;
		}
	}
	if (LastStop < 0 && Info.Stop >= 0)
	{
		const bool bEnd = Info.Dir < 0 && NextStop(Info.Stop, Info.Dir) < 0;
		Say(Title(), bEnd ? LyudText::Get(TEXT("rail.announce.last"))
			: LyudText::Get(TEXT("rail.announce.arrive"), { FStringFormatArg(StopName(Info.Stop).ToString()) }), 5.f);
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("radio_chime"), Hero->GetActorLocation(), 0.5f);
		}
	}
	LastStop = Info.Stop;
	bLastDoors = Info.bDoorsOpen;
	LastDir = Info.Dir;
	if (ConductorAt > 0.0 && Now >= ConductorAt && !bCheckedThisRide)
	{
		ConductorAt = -1.0;
		StartConductor();
	}
	TickConductor(Hero, DeltaTime);
}

bool ULyudTrainPassenger::CallConductor()
{
	if (RideTrain < 0 || !LoadModel())
	{
		return false;
	}
	bCheckedThisRide = false;
	bOffenceThisRide = false;
	bSettledThisRide = false;
	EndConductor();
	StartConductor();
	return Walk != EWalk::None;
}

void ULyudTrainPassenger::StartConductor()
{
	UWorld* World = GetWorld();
	ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	const ALyudTrain* T = R && RideTrain >= 0 ? R->GetTrain(RideTrain) : nullptr;
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (!World || !T || !Hero || !Model || T->NumSeats() == 0)
	{
		return;
	}
	// the car's span from its seats, the hero's place in it
	WalkLo = TNumericLimits<float>::Max();
	WalkHi = TNumericLimits<float>::Lowest();
	for (int32 I = 0; I < T->NumSeats(); ++I)
	{
		FTransform Seat;
		if (T->GetSeat(I, Seat))
		{
			const float A = AlongOf(Seat.GetLocation());
			WalkLo = FMath::Min(WalkLo, A);
			WalkHi = FMath::Max(WalkHi, A);
		}
	}
	const float At = AlongOf(Hero->GetActorLocation());
	LyudTicket::FModel::Walk(WalkLo, WalkHi, At, LyudPassengerImpl::StandOffCm, WalkFrom, WalkTo);
	bFromHi = WalkFrom == WalkHi;
	WalkD = WalkFrom;
	Conductor = Model->ConductorOn((long long)(UGameCalendar::NowIn(World).GetDate().GetTicks() / ETimespan::TicksPerDay));
	Walk = EWalk::Coming;
	// the body: a shared crowd look, only once its model is loaded (a body made on the spot stalls the frame)
	const FString ModelName = Conductor >= 0 ? LyudStr::Str(Model->Conductors[(size_t)Conductor].Model) : FString();
	Body = LyudPassengerImpl::ConductorBody(this, World, ModelName, Hero->GetActorLocation());
	bConductorYaw = false;
	UE_LOG(LogLyudPassenger, Display, TEXT("Passenger: conductor %s down the car (%.0f -> %.0f cm)%s"),
		Conductor >= 0 ? *LyudStr::Str(Model->Conductors[(size_t)Conductor].Id) : TEXT("?"), WalkFrom, WalkTo, Body ? TEXT("") : TEXT(", no body (a voice)"));
}

bool ULyudTrainPassenger::TicketStillComing(double Now) const
{
	// on its way from his pocket to the conductor's palm (and not waited on for more than a few seconds past the question)
	const ULyudHandOff* HandOff = ULyudHandOff::Get(this);
	const int32 Stage = HandOff ? HandOff->HeroGiveStage(LyudPassengerImpl::Ticket) : -1;
	return Stage >= 0 && Stage < 3 && Now < PhaseUntil + 3.5;
}

void ULyudTrainPassenger::EndConductor()
{
	Walk = EWalk::None;
	bTicketHeldOut = false;
	if (Body)
	{
		Body->Destroy();
	}
	Body = nullptr;
}

void ULyudTrainPassenger::TickConductor(AHeroCharacter* Hero, float DeltaTime)
{
	UWorld* World = GetWorld();
	ULyudRailwaySubsystem* R = ULyudRailwaySubsystem::Get(this);
	const ALyudTrain* T = R && RideTrain >= 0 ? R->GetTrain(RideTrain) : nullptr;
	if (Walk == EWalk::None || !World || !T || !Model || Conductor < 0)
	{
		return;
	}
	const LyudTicket::FConductor& C = Model->Conductors[(size_t)Conductor];
	const double Now = World->GetTimeSeconds();
	const float Speed = Model->WalkCms;
	EPersonPose Pose = EPersonPose::Stand;
	float Pace = 0.f;
	if (Walk == EWalk::Coming)
	{
		// toward the hero as he is now (he may stand and move)
		const float At = AlongOf(Hero->GetActorLocation());
		WalkTo = FMath::Clamp(bFromHi ? At + LyudPassengerImpl::StandOffCm : At - LyudPassengerImpl::StandOffCm, WalkLo, WalkHi);
		const float Step = Speed * DeltaTime;
		if (FMath::Abs(WalkTo - WalkD) <= Step)
		{
			WalkD = WalkTo;
			Walk = EWalk::Asking;
			PhaseUntil = Now + LyudPassengerImpl::AskSeconds;
			Say(LyudPassengerImpl::Key(C.Name), LyudPassengerImpl::Key(C.Ask), (float)LyudPassengerImpl::AskSeconds + 0.3f);
			if (Body)
			{
				Body->Chatter(2.f);
			}
			// "your ticket?": his hand brings it out of the pocket and holds it out, the conductor's comes for it (the verdict and
			// the punch wait until it is in that hand)
			const ULyudInventory* Pocket = ULyudInventory::Get(this);
			ULyudHandOff* HandOff = ULyudHandOff::Get(this);
			bTicketHeldOut = Body && !Body->IsHidden() && !bPunchedThisRide && HandOff && Pocket && Pocket->Count(LyudPassengerImpl::Ticket) > 0
				&& HandOff->HeroGives(Body.Get(), LyudPassengerImpl::Ticket);
		}
		}
		else
		{
			WalkD += WalkTo > WalkD ? Step : -Step;
			Pose = EPersonPose::Walk;
			Pace = Speed;
		}
	}
	else if (Walk == EWalk::Asking && Now >= PhaseUntil && !(bTicketHeldOut && TicketStillComing(Now)))
	{
		ULyudInventory* Inv = ULyudInventory::Get(this);
		const int32 Tickets = Inv ? Inv->Count(LyudPassengerImpl::Ticket) : 0;
		const int32 Money = Inv ? Inv->Rubles : 0;
		LyudTicket::FCheck Res = Model->Check(Conductor, Tickets, bPunchedThisRide, Offences, Money);
		ULyudGameScreen* Screen = ULyudGameScreen::Get(this);
		if (Res.Verdict == LyudTicket::EVerdict::Fine && (!Inv || !Inv->Spend(Res.Fine)))
		{
			Res = Model->Check(Conductor, 0, false, Offences, 0);     // the purse came up short: put off at the next halt
		}
		else if (Res.Verdict == LyudTicket::EVerdict::Fine && Screen)
		{
			Screen->Toast(LyudText::Get(TEXT("rail.fine.paid"), { FStringFormatArg(Res.Fine) }));
		}
		if (Res.Verdict == LyudTicket::EVerdict::Fine)
		{
			ULyudQuests::Notify(this, TEXT("fined"), TEXT("conductor"));    // the passengers tell the town (docs/town_rumours.md)
		}
		if (Res.bTakeTicket && Inv && Inv->Remove(LyudPassengerImpl::Ticket, 1))
		{
			Inv->Add(LyudPassengerImpl::TicketPunched, 1);
			bPunchedThisRide = true;
			PunchedTrain = RideTrain;
			++Punched;
			// the punch clicks in the conductor's hand, where the ticket is now (held out by the hero: ULyudHandOff), else
			// between them
			FVector PunchAt = Hero->GetActorLocation();
			if (Body && !Body->IsHidden())
			{
				PunchAt = FMath::Lerp(Hero->GetActorLocation(), Body->GetActorLocation(), 0.6) + FVector(0.0, 0.0, 15.0);
			}
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("ticket_punch"), PunchAt, 0.8f);
			}
			// not held out (his hand was busy): the conductor's hand goes out for the ticket as it is punched (the hands hung at
			// his sides while the punch clicked), toward the hero at waist height, halfway between them but no further than his
			// forearm (ReachToward: nothing past 2.6 m)
			if (Body && !Body->IsHidden())
			{
				if (!bTicketHeldOut || !ULyudHandOff::Get(this) || ULyudHandOff::Get(this)->HeroGiveStage(LyudPassengerImpl::Ticket) < 3)
				{
					Body->ReachToward(Hero->GetActorLocation(), 1.3f);
				}
				// the punched ticket in that hand, given back: his hand takes it (it is in his bag already)
				if (ULyudHandOff* HandOff = ULyudHandOff::Get(this))
				{
					HandOff->NpcGives(Body.Get(), LyudPassengerImpl::TicketPunched);
				}
			}
		}
		if (LyudTicket::FModel::IsOffence(Res.Verdict))
		{
			// counted once a ride (the warnings are per ride, not per stretch between two halts)
			if (!bOffenceThisRide)
			{
				++Offences;
			}
			bOffenceThisRide = true;
			bSettledThisRide = Res.Verdict != LyudTicket::EVerdict::Broke;
			OffenceTrain = RideTrain;
			bOffenceSettled = bSettledThisRide;
		}
		bCheckedThisRide = true;
		bTicketHeldOut = false;
		const FText Line = Res.Verdict == LyudTicket::EVerdict::Fine ? LyudText::Get(LyudStr::Str(Res.Line), { FStringFormatArg(Res.Fine) })
			: LyudPassengerImpl::Key(Res.Line);
		Say(LyudPassengerImpl::Key(C.Name), Line, (float)LyudPassengerImpl::AnswerSeconds);
		if (Body)
		{
			Body->Chatter(3.f);
		}
		Walk = EWalk::Answer;
		PhaseUntil = Now + LyudPassengerImpl::AnswerSeconds;
		UE_LOG(LogLyudPassenger, Display, TEXT("Passenger: check: verdict %d, fine %d, offences %d, punched %d"), (int32)Res.Verdict, Res.Fine, Offences, Punched);
	}
	else if (Walk == EWalk::Answer && Now >= PhaseUntil)
	{
		Walk = EWalk::Leaving;
	}
	else if (Walk == EWalk::Leaving)
	{
		// back the way he came, gone through the end door
		const float Step = Speed * DeltaTime;
		if (FMath::Abs(WalkFrom - WalkD) <= Step)
		{
			EndConductor();
			return;
		}
		WalkD += WalkFrom > WalkD ? Step : -Step;
		Pose = EPersonPose::Walk;
		Pace = Speed;
	}
	if (!Body && Walk != EWalk::Leaving)
	{
		// its model was still loading when the walk began: made as soon as it is in memory
		Body = LyudPassengerImpl::ConductorBody(this, World, LyudStr::Str(C.Model), Hero->GetActorLocation());
		bConductorYaw = false;
	}
	if (Body)
	{
		const double S = T->GetInfo().S;
		const FVector Dir = R->LineDir(S);
		FTransform Seat;
		const double FloorZ = T->GetSeat(0, Seat) ? Seat.GetLocation().Z : Hero->GetActorLocation().Z - 90.0;
		FVector At = R->LineToWorld(S, 0.0, 0.0) + Dir * WalkD;
		At.Z = FloorZ;
		float Yaw = 0.f;
		if (Pose == EPersonPose::Walk)
		{
			const bool bForward = (Walk == EWalk::Coming) == !bFromHi;
			Yaw = (bForward ? Dir : -Dir).Rotation().Yaw;
		}
		else
		{
			Yaw = (Hero->GetActorLocation() - At).GetSafeNormal2D().Rotation().Yaw;
			// eyes on the hero's while he asks and says the verdict (the head stayed level ahead, the hero seated below his
			// eye line; the mouth and hands go with his lines: Chatter)
			Body->LookAtPoint(Hero->GetPawnViewLocation(), 0.5f);
		}
		// (the body is snapped onto the car every frame, which snaps its facing too: he swung round to the hero in a frame
		// as he stopped, and back again to leave; he turns at a walking turn's pace)
		ConductorYaw = bConductorYaw ? FMath::FixedTurn(ConductorYaw, Yaw, 270.f * DeltaTime) : Yaw;
		bConductorYaw = true;
		Body->SetActorHiddenInGame(false);
		Body->Drive(At, ConductorYaw, Pose, 0, Pace, 0.f, DeltaTime, true);
	}
}

// --- the subtitles (the city's screen-style page)

void ULyudTrainPassenger::Say(const FText& Title, const FText& Line, float Seconds)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	if (!Page)
	{
		Page = SNew(SLyudCityPage);
		Viewport->AddViewportWidgetContent(Page.ToSharedRef(), 60);
		Page->SetScreen(true);
	}
	Page->SetPage(Title, Line, FText::GetEmpty());
	PageUntil = World->GetTimeSeconds() + Seconds;
}

void ULyudTrainPassenger::Unsay()
{
	if (!Page)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Page.ToSharedRef());
	}
	Page.Reset();
}

void ULyudTrainPassenger::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !LoadModel())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (!bBoxesBuilt && Now >= NextBoxTry)
	{
		NextBoxTry = Now + 2.0;
		BuildBoxes();
	}
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	TickBoxes(Hero, PC);
	TickBuy(Hero, DeltaTime);
	TickTrain(Hero, DeltaTime);
	if (Page && Now >= PageUntil)
	{
		Unsay();
	}
}

FString ULyudTrainPassenger::Report() const
{
	return FString::Printf(TEXT("Passenger: %d ticket boxes, in train %d, conductor %d walking %d at %.0f cm, punched this ride %d, offences %d, punched %d"),
		Boxes.Num(), RideTrain, Conductor, (int32)Walk, WalkD, bPunchedThisRide ? 1 : 0, Offences, Punched);
}

static FAutoConsoleCommandWithWorldAndArgs GRailConductor(TEXT("lyud.Rail.Conductor"),
	TEXT("lyud.Rail.Conductor: the day's conductor walks down the car to the hero now (he must be inside a car)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudTrainPassenger* P = ULyudTrainPassenger::Get(World))
		{
			UE_LOG(LogLyudPassenger, Display, TEXT("lyud.Rail.Conductor: %s"), P->CallConductor() ? TEXT("coming") : TEXT("not in a car"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GRailPassenger(TEXT("lyud.Rail.Passenger"),
	TEXT("lyud.Rail.Passenger: the ticket boxes, the ride, the conductor, offences"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudTrainPassenger* P = ULyudTrainPassenger::Get(World))
		{
			UE_LOG(LogLyudPassenger, Display, TEXT("%s"), *P->Report());
		}
	}));

static LyudDev::FAutoAction GRailDevConductor(TEXT("rail.conductor"), TEXT("transport"), TEXT("dev.action.rail.conductor"), [](UWorld* W)
{
	if (ULyudTrainPassenger* P = ULyudTrainPassenger::Get(W))
	{
		P->CallConductor();
	}
});

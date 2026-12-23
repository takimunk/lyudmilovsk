// The cable-car stations' halls, v3: the dressing, lamps and people of Content/Transport/halls.json (blender/transport/halls.py).
// docs/transport.md "Halls v3".

#include "Transport/LyudStationHall.h"
#include "LyudJson.h"
#include "../World/LyudDrawDistance.h"

#include "Transport/LyudCableway.h"
#include "Transport/LyudTransport.h"
#include "Transport/LyudFrontDoor.h"
#include "Doors/LyudDoor.h"
#include "Audio/LyudSoundscape.h"
#include "FrontDoor.h"
#include "SLyudFrontDoorWidgets.h"
#include "StationLife.h"
#include "HallWalk.h"
#include "../People/PeopleManners.h"
#include "People/CounterService.h"
#include "People/PeopleLife.h"
#include "People/TownTalk.h"
#include "Plants/GameCalendar.h"
#include "Weather/LyudWeather.h"
#include "World/LyudPrefetch.h"
#include "UI/LyudGameScreen.h"
#include "HeroCharacter.h"
#include "LyudInventory.h"
#include "NpcDialogue.h"
#include "LyudText.h"

#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "UI/LyudWidgetComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

static TAutoConsoleVariable<int32> CVarHallPeople(TEXT("lyud.Transport.HallPeople"), 1,
	TEXT("1: the stations' halls have their staff and waiting passengers near the player (docs/transport.md 'Halls v3'); 0: none."));
static TAutoConsoleVariable<int32> CVarHallWalk(TEXT("lyud.Transport.HallWalk"), 1,
	TEXT("1: the station halls' walkers go round the stairwell, the furniture and the people (HallWalk.h); 0: the old straight walks (compare)."));
static TAutoConsoleVariable<int32> CVarHallWalkDebug(TEXT("lyud.Transport.HallWalkDebug"), 0,
	TEXT("1: the station halls' walkers' routes drawn (green), held up: red; the bodies they keep off (circles, MinSep)."));
static TAutoConsoleVariable<int32> CVarHallBodiesPerFrame(TEXT("lyud.Transport.HallBodiesPerFrame"), 1,
	TEXT("How many of a station hall's people get their body in one frame, each once its model is loaded in the background ")
	TEXT("(docs/perfhunt/hall_1222.md); 0: all at once with a synchronous load (the old way, A/B)."));

namespace
{
	// how near the player must be (cm, to the hall's middle) for its lamps, and for its people (with a margin to let go)
	constexpr float LightsOn = 4500.f;
	// (42 m, was 35: the bodies now come one a frame, each once its model is loaded, so they start a little farther off)
	constexpr float PeopleOn = 4200.f;
	constexpr float PeopleOff = 5000.f;
	// the models of the staff on shift and the riders in the hall are asked for in the background from here on
	constexpr float PrefetchOn = 9000.f;
	// the props in the hands of the hall's readers, eaters and coffee drinkers (SpawnPerson's book, spoon, cup and paper)
	const TCHAR* const HallPropPaths[] = {
		TEXT("/Game/Characters/Humans/Props/SM_Prop_book.SM_Prop_book"),
		TEXT("/Game/Food/Meshes/SM_Spoon.SM_Spoon"),
		TEXT("/Game/Characters/Humans/Props/SM_Prop_cup.SM_Prop_cup"),
		TEXT("/Game/Characters/Humans/Props/SM_Prop_newspaper.SM_Prop_newspaper"),
	};
	// the hall's people only while the player is about level with it (the tower's stair below, the platforms beside)
	constexpr float LevelBand = 1200.f;

	TSharedPtr<FJsonObject> AllHalls()
	{
		static TSharedPtr<FJsonObject> All;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			FString Text;
			if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Transport/halls.json"))))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), All);
			}
		}
		return All;
	}

	TArray<FLyudShopGood> StockOf(const FString& Name)
	{
		// lobby.json "stock" (the vending machines' presets): the buffet sells from its own list there
		TArray<FLyudShopGood> Out;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Transport/lobby.json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return Out;
		}
		const TSharedPtr<FJsonObject>* Stock = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Root->TryGetObjectField(TEXT("stock"), Stock) && (*Stock)->TryGetArrayField(Name, List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FLyudShopGood G;
				G.Item = FName(*O->GetStringField(TEXT("item")));
				G.Price = O->HasField(TEXT("price")) ? (int32)O->GetNumberField(TEXT("price")) : 0;
				G.Count = O->HasField(TEXT("count")) ? (int32)O->GetNumberField(TEXT("count")) : 1;
				Out.Add(G);
			}
		}
		return Out;
	}

	FString ModelPath(const FString& Model)
	{
		// as PeopleLife.cpp's PeopleModelPath: "Dir/Name" -> /Game/Characters/Humans/Dir/Name/SK_Name
		const FString Name = FPaths::GetCleanFilename(Model);
		return FString::Printf(TEXT("/Game/Characters/Humans/%s/SK_%s.SK_%s"), *Model, *Name, *Name);
	}

	bool ModelExists(const FString& Model)
	{
		return !Model.IsEmpty() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(ModelPath(Model)));
	}

	UStaticMesh* LoadPath(const FString& Path)
	{
		if (Path.IsEmpty())
		{
			return nullptr;
		}
		const FString Name = FPaths::GetCleanFilename(Path);
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

namespace LyudHallWalkUE
{
	/** Content/Transport/<Name> as UTF-8 text, read once (the walkers' floor is made of halls.json and vestibules.json). */
	const std::string& HallWalkText(const TCHAR* Name, std::string& Cache, bool& bRead)
	{
		if (!bRead)
		{
			bRead = true;
			FString Text;
			if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Transport"), Name)))
			{
				Cache = TCHAR_TO_UTF8(*Text);
			}
		}
		return Cache;
	}

	/** A world point in the hall's frame (the station frame of halls.json), on the floor's plane. */
	inline LyudHallWalk::FV2 HallLocal(const FTransform& Frame, const FVector& World)
	{
		const FVector L = Frame.InverseTransformPosition(World);
		return LyudHallWalk::FV2((float)L.X, (float)L.Y);
	}

	inline FVector HallWorld(const FTransform& Frame, const LyudHallWalk::FV2& P, float LocalZ)
	{
		return Frame.TransformPosition(FVector(P.X, P.Y, LocalZ));
	}
}

ALyudStationHall::ALyudStationHall()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

TSharedPtr<FJsonObject> ALyudStationHall::HallData(const FString& Style)
{
	const TSharedPtr<FJsonObject> All = AllHalls();
	const TSharedPtr<FJsonObject>* H = nullptr;
	return All.IsValid() && All->TryGetObjectField(Style.ToLower(), H) ? *H : nullptr;
}

bool ALyudStationHall::HasDressing(const FString& Style)
{
	const TSharedPtr<FJsonObject> H = HallData(Style);
	FString Path;
	return H.IsValid() && H->TryGetStringField(TEXT("detail"), Path) && LoadPath(Path) != nullptr;
}

void ALyudStationHall::Setup(ALyudCableway* InWay, int32 InStation, const FString& InStyle, const FTransform& C, const TSharedPtr<FJsonObject>& Hall)
{
	Way = InWay;
	Station = InStation;
	Style = InStyle;
	Frame = C;
	Seed = GetTypeHash(InStyle) ^ (uint32)(InStation * 7919);
	// (spawned at C: the root is static and stays put)
	if (!Hall.IsValid())
	{
		return;
	}
	// the dressing: the furniture (no collision, Nanite) and the hidden cores that stop the walkers at counters and tables
	FString Path;
	if (Hall->TryGetStringField(TEXT("detail"), Path))
	{
		if (UStaticMesh* M = LoadPath(Path))
		{
			Detail = NewObject<UStaticMeshComponent>(this, TEXT("HallDetail"));
			Detail->SetupAttachment(RootComponent);
			Detail->SetMobility(EComponentMobility::Static);
			Detail->SetStaticMesh(M);
			Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Detail->bAffectDistanceFieldLighting = false;
			Detail->RegisterComponent();
		}
	}
	if (Hall->TryGetStringField(TEXT("mesh"), Path))
	{
		if (UStaticMesh* M = LoadPath(Path))
		{
			Cores = NewObject<UStaticMeshComponent>(this, TEXT("HallCores"));
			Cores->SetupAttachment(RootComponent);
			Cores->SetMobility(EComponentMobility::Static);
			Cores->SetStaticMesh(M);
			Cores->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Cores->SetCollisionResponseToAllChannels(ECR_Block);
			Cores->SetCastShadow(false);
			Cores->SetHiddenInGame(true);
			Cores->bAffectDistanceFieldLighting = false;
			Cores->RegisterComponent();
		}
	}
	// the lamps: warm, shadowless, off until the player comes near
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	FVector Sum = FVector::ZeroVector;
	if (Hall->TryGetArrayField(TEXT("lamps"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			UPointLightComponent* L = NewObject<UPointLightComponent>(this);
			L->SetupAttachment(RootComponent);
			L->SetMobility(EComponentMobility::Movable);
			L->SetRelativeLocation(LyudJson::Vec3Upto(O, TEXT("at")));
			L->SetIntensityUnits(ELightUnits::Lumens);
			L->SetIntensity(O->HasField(TEXT("lumens")) ? O->GetNumberField(TEXT("lumens")) : 800.f);
			L->SetAttenuationRadius(O->HasField(TEXT("radius")) ? O->GetNumberField(TEXT("radius")) : 600.f);
			L->SetSourceRadius(6.f);
			const FColor Col = FColor::FromHex(O->HasField(TEXT("colour")) ? O->GetStringField(TEXT("colour")) : TEXT("#FFD9A8"));
			L->SetLightColor(FLinearColor(Col));
			L->SetCastShadows(false);
			L->SetVisibility(false);
			L->RegisterComponent();
			Lights.Add(L);
			Sum += LyudJson::Vec3Upto(O, TEXT("at"));
		}
	}
	Middle = C.TransformPosition(Lights.Num() ? FVector(Sum.X / Lights.Num(), Sum.Y / Lights.Num(), 150.f) : FVector(0, 0, 150.f));
	// the walkers' floor (HallWalk.h): the room, the stairwell, the furniture, from the hall's own data
	{
		static std::string HallsText, VestText;
		static bool bHallsRead = false, bVestRead = false;
		LyudHallWalk::FLayout Floor;
		std::string FloorError;
		if (LyudHallWalk::LoadLayout(LyudHallWalkUE::HallWalkText(TEXT("halls.json"), HallsText, bHallsRead),
			LyudHallWalkUE::HallWalkText(TEXT("vestibules.json"), VestText, bVestRead), TCHAR_TO_UTF8(*InStyle.ToLower()), Floor, FloorError))
		{
			Nav = MakePimpl<LyudHallWalk::FNav>();
			Nav->Build(Floor);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Transport: hall %d (%s): no walkers' floor: %s"), InStation, *InStyle, UTF8_TO_TCHAR(FloorError.c_str()));
		}
	}
	// the passengers' places
	auto AddSlots = [&](const TCHAR* Field, bool bSeat)
	{
		if (!Hall->TryGetArrayField(Field, Arr))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FSlot S;
			S.At = C.TransformPosition(LyudJson::Vec3Upto(O, TEXT("at")));
			S.Yaw = C.Rotator().Yaw + O->GetNumberField(TEXT("yaw"));
			if (bSeat)
			{
				S.SeatHeight = O->HasField(TEXT("height")) ? O->GetNumberField(TEXT("height")) : 45.f;
				S.Kind = O->HasField(TEXT("table")) ? 1 : 0;
			}
			else
			{
				const FString K = O->HasField(TEXT("kind")) ? O->GetStringField(TEXT("kind")) : FString();
				S.Kind = K == TEXT("counter") ? 2 : K == TEXT("rail") ? 3 : K == TEXT("window") ? 4 : K == TEXT("diagram") ? 5
					: K == TEXT("read") ? 6 : 7;
				// a standing place by another (Mayak's railing spot 36 cm from its diagram's) or in the furniture (Zenit's
				// railing spot in the attendant's desk): left out, two people stood in each other there (tools/hallwalk)
				bool bNearPlace = false;
				for (const FSlot& Placed : Slots)
				{
					bNearPlace = bNearPlace || FVector::Dist2D(Placed.At, S.At) < 50.f;
				}
				if (bNearPlace || (S.Kind != 2 && Nav && Nav->Clearance(LyudHallWalkUE::HallLocal(Frame, S.At)) < 10.f))
				{
					continue;
				}
			}
			Slots.Add(S);
		}
	};
	AddSlots(TEXT("seats"), true);
	AddSlots(TEXT("stands"), false);
	// the staff's places
	if (Hall->TryGetArrayField(TEXT("staff"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			FPerson P;
			P.Role = FName(*O->GetStringField(TEXT("role")));
			P.At = C.TransformPosition(LyudJson::Vec3Upto(O, TEXT("at")));
			P.Yaw = C.Rotator().Yaw + O->GetNumberField(TEXT("yaw"));
			P.Pose = (uint8)(P.Role == TEXT("attendant") ? EPersonPose::Look : EPersonPose::Stand);
			StaffPlan.Add(P);
		}
	}
	const TSharedPtr<FJsonObject>* Counter = nullptr;
	if (Hall->TryGetObjectField(TEXT("counter"), Counter))
	{
		CounterAt = C.TransformPosition(LyudJson::Vec3Upto(*Counter, TEXT("at")));
		(*Counter)->TryGetStringField(TEXT("shop"), Shop);
	}
	// the models (halls.py: away townsfolk, each with a pool model to fall back on)
	const TSharedPtr<FJsonObject>* Models = nullptr;
	if (Hall->TryGetObjectField(TEXT("models"), Models))
	{
		auto First = [&](const TCHAR* Role, int32 Salt) -> FString
		{
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if ((*Models)->TryGetArrayField(Role, L) && L->Num())
			{
				const TSharedPtr<FJsonObject> O = (*L)[Salt % L->Num()]->AsObject();
				const FString Body = O->GetStringField(TEXT("body"));
				return ModelExists(Body) ? Body : O->GetStringField(TEXT("mesh"));
			}
			return FString();
		};
		for (FPerson& P : StaffPlan)
		{
			P.Model = First(*P.Role.ToString(), 0);
		}
	}
	for (FPerson& P : StaffPlan)
	{
		if (P.Model.IsEmpty() || !ModelExists(P.Model))
		{
			P.Model = PickModel(P.Role == TEXT("barista") ? 1 : 2);
		}
	}
	// stagger the halls' ticks (they only look at the player's distance until near)
	PrimaryActorTick.TickInterval = 0.25f + 0.03f * (InStation % 5);
}

FString ALyudStationHall::PickModel(int32 Salt) const
{
	// a passenger's body: one of the hall's away townsfolk (their own model when imported), else a pool model
	const TSharedPtr<FJsonObject> Hall = HallData(Style);
	const TSharedPtr<FJsonObject>* Models = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (Hall.IsValid() && Hall->TryGetObjectField(TEXT("models"), Models) && (*Models)->TryGetArrayField(TEXT("passengers"), L) && L->Num())
	{
		const TSharedPtr<FJsonObject> O = (*L)[(uint32)(Salt + Seed) % (uint32)L->Num()]->AsObject();
		const FString Body = O->GetStringField(TEXT("body"));
		if (ModelExists(Body))
		{
			return Body;
		}
		const FString Mesh = O->GetStringField(TEXT("mesh"));
		if (ModelExists(Mesh))
		{
			return Mesh;
		}
	}
	static const TCHAR* Pool[] = { TEXT("Crowd_11"), TEXT("Crowd_12"), TEXT("Crowd_13") };
	return Pool[(uint32)(Salt + Seed) % 3];
}

bool ALyudStationHall::StaffOnDuty() const
{
	// the station life's rota: the attendant opens the hall and locks it at night
	if (const ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this); T && T->GetLife())
	{
		return T->GetLife()->OnShift(Station, "attendant", T->LifeWeekday(), T->LifeHour()) >= 0;
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const float H = Now.GetHour() + Now.GetMinute() / 60.f;
	return H >= 6.f;
}

bool ALyudStationHall::LifeOpen() const
{
	const ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this);
	return !T || !T->GetLife() || T->GetLife()->IsOpen(T->LifeHour());
}

LyudTransport::FHallMood ALyudStationHall::Mood() const
{
	LyudTransport::FHallMood M;
	const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
	const LyudTransport::FStationLife* Life = Tr ? Tr->GetLife() : nullptr;
	int32 Weekday = 0;
	if (Life)
	{
		M.Hour = FMath::Fmod(Tr->LifeHour(), 24.f);
		Weekday = Tr->LifeWeekday();
		M.bWindy = Life->LastWind() >= Life->WindWarn;
		M.bStopped = Life->IsWindStopped();
		M.bBuffet = Life->OnShift(Station, "barista", Weekday, Tr->LifeHour()) >= 0;
	}
	else
	{
		const FDateTime Now = UGameCalendar::NowIn(GetWorld());
		M.Hour = Now.GetHour() + Now.GetMinute() / 60.f;
		Weekday = ((int32)Now.GetDayOfWeek()) % 7;   // EDayOfWeek: 0 Monday
		M.bBuffet = StaffOnDuty();
	}
	M.bWeekend = Weekday >= 5;
	if (const ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		M.bRain = W->GetState().PrecipRate > 0.1f;
	}
	return M;
}

int32 ALyudStationHall::PickSlot(const FString& Key, int32 Age, bool bOut, const TFunctionRef<bool(const FVector&)>& Unseen, uint32 Salt) const
{
	std::vector<LyudTransport::FHallPlace> Places;
	Places.reserve(Slots.Num());
	for (const FSlot& S : Slots)
	{
		LyudTransport::FHallPlace P;
		P.Kind = (LyudTransport::EHallSpot)S.Kind;
		P.bTaken = S.Who >= 0;
		P.Queue = S.Line > 0 ? S.Line : 0;
		// (the line fills by itself; nobody appears where a walker is passing)
		P.bOpen = !P.bTaken && S.Kind != (uint8)LyudTransport::EHallSpot::Queue && Unseen(S.At) && !WalkerNear(S.At, 90.f);
		Places.push_back(P);
	}
	return LyudTransport::HallPick(Places, TCHAR_TO_UTF8(*Key), Age, bOut, Mood(), Salt);
}

static EPersonPose PersonPose(LyudTransport::EHallPose P)
{
	switch (P)
	{
	case LyudTransport::EHallPose::Talk: return EPersonPose::Talk;
	case LyudTransport::EHallPose::Look: return EPersonPose::Look;
	case LyudTransport::EHallPose::Sit: return EPersonPose::Sit;
	case LyudTransport::EHallPose::Eat: return EPersonPose::Eat;
	case LyudTransport::EHallPose::Read: return EPersonPose::Read;
	case LyudTransport::EHallPose::Work: return EPersonPose::Work;
	default: return EPersonPose::Stand;
	}
}

uint8 ALyudStationHall::PoseAt(int32 K, int32 Age, float Roll) const
{
	if (!Slots.IsValidIndex(K))
	{
		return (uint8)EPersonPose::Stand;
	}
	EPersonPose P = PersonPose(LyudTransport::HallPose(Age, (LyudTransport::EHallSpot)Slots[K].Kind, Mood(), Roll));
	// a seat holds a seated pose (Sit, Read, Eat play seated; a word with the neighbour stays Talk here and is played seated,
	// in turns, by DriveBody); a standing place never sits
	if (Slots[K].SeatHeight > 0.f && P != EPersonPose::Read && P != EPersonPose::Eat && P != EPersonPose::Talk)
	{
		P = EPersonPose::Sit;
	}
	else if (Slots[K].SeatHeight <= 0.f && P == EPersonPose::Sit)
	{
		P = EPersonPose::Stand;
	}
	// in the counter's line (the counter place too) they stand and wait their turn; the barista does the talking
	if (Slots[K].Line >= 0 && P == EPersonPose::Talk)
	{
		P = EPersonPose::Stand;
	}
	return (uint8)P;
}

void ALyudStationHall::DriveBody(FPerson& P, ANpcBody* B, const FVector& At, float InYaw, EPersonPose InPose, float Speed, float InSeatHeight, float DeltaTime, bool bSnap)
{
	using LyudPeople::EManner;
	using LyudPeople::EProp;
	static const FName HallPassengerRole(TEXT("passenger"));      // (found once, not looked up in the name table each frame)
	const ULyudCounterService* CounterService = ULyudCounterService::Get(this);
	EPersonPose Want = InPose;
	// serving him now (the buffet open at this hall's counter, or its goods still being put down after): at work with a
	// hand free for the counter (ULyudFoodSubsystem's ReachTo), not reading the paper with both hands or idling. Only on
	// their feet: Work at a seat is the seated desk (ANpcBody's computer loops), typing at a hall table
	if (CounterService && CounterService->GetServerBody() == B && !CounterKey.IsEmpty() && CounterService->OpenCounter() == CounterKey
		&& InSeatHeight <= 0.f && (Want == EPersonPose::Read || Want == EPersonPose::Stand || Want == EPersonPose::Look))
	{
		Want = EPersonPose::Work;
	}
	EPersonPose Shown = Want;
	EManner M = EManner::None;
	EProp Prop = EProp::None;
	UStaticMesh* PropMesh = nullptr;
	if (InSeatHeight <= 0.f)
	{
		// Work, Read and Eat are seated clips (the desk's computer loops, the book in the lap, the spoon at a table): on
		// their feet at a counter, a desk or a standing table they would type, read or eat sitting on nothing
		if (Want == EPersonPose::Work)
		{
			// the barista working the counter: a cup held under the tap, filled, handed over (the kvass seller's Serve)
			Shown = EPersonPose::Stand;
			if (HallCup)
			{
				M = EManner::Serve;
				Prop = EProp::Cup;
				PropMesh = HallCup;
			}
		}
		else if (Want == EPersonPose::Read)
		{
			// the paper read standing (the barista on a quiet evening, the attendant's logbook, a rider at the rail); no
			// paper loaded, or a child (no newspaper for them): a look about instead
			const bool bPaper = HallPaper && P.Age >= 14;
			Shown = bPaper ? EPersonPose::Stand : EPersonPose::Look;
			if (bPaper)
			{
				M = EManner::Newspaper;
				Prop = EProp::Newspaper;
				PropMesh = HallPaper;
			}
		}
		else if (Want == EPersonPose::Eat)
		{
			// a coffee at the standing table or the counter
			Shown = EPersonPose::Stand;
			if (HallCup)
			{
				M = EManner::Drink;
				Prop = EProp::Cup;
				PropMesh = HallCup;
			}
		}
		else if (P.bServed && HallCup && P.Role == HallPassengerRole && (Want == EPersonPose::Stand || Want == EPersonPose::Walk || Want == EPersonPose::Look))
		{
			// served at the counter: the cup goes with them to their place, and is drunk from there
			M = EManner::Drink;
			Prop = EProp::Cup;
			PropMesh = HallCup;
		}
	}
	uint8 ReactM = 0;
	float ReactSince = 0.f, ReactLeft = 0.f;
	if (CounterService && CounterService->ReactionOf(B, ReactM, ReactSince, ReactLeft))
	{
		// the counter service's nod as the shop opens, the point at the change: over whatever the hands did (the cup put
		// down for it), the hands' own manner starting afresh after it
		B->SetManner(ReactM, 0, ReactSince, ReactLeft, false, nullptr, nullptr);
		P.HallManner = 0;
		P.MannerFrom = Clock;
	}
	else
	{
		if ((uint8)M != P.HallManner)
		{
			P.HallManner = (uint8)M;
			P.MannerFrom = Clock;
		}
		B->SetManner((uint8)M, (uint8)Prop, Clock - P.MannerFrom, -1.f, false, PropMesh, nullptr);
	}
	// a word with the neighbour on a seat (PoseAt keeps Talk there): played seated, the pair taking turns as the town's own
	// talking pairs do (ANpcBody plays SitTalk only in a turn told: with nobody near they sit quiet, not talking at nobody),
	// the head to the other one's
	if (Shown == EPersonPose::Talk && InSeatHeight > 0.f)
	{
		Shown = EPersonPose::Sit;
		// the nearest other seated talker within 1.8 m; a pair only when each is the other's nearest (three in a row: the
		// middle one talks with the nearer, the third sits quiet rather than talking at somebody who talks with another).
		// Only seated talkers are looked at (a few in a hall of at most a few dozen), nothing kept or allocated
		auto HallNearestTalker = [this](const FPerson& Of) -> const FPerson*
		{
			const FPerson* Nearest = nullptr;
			float NearestD2 = FMath::Square(180.f);
			for (const FPerson& O : People)
			{
				if (&O == &Of || O.Slot < 0 || O.bWalking || O.SeatHeight <= 0.f || O.Pose != (uint8)EPersonPose::Talk || !O.Body.IsValid())
				{
					continue;
				}
				const float D2 = (float)FVector::DistSquared2D(O.At, Of.At);
				if (D2 < NearestD2)
				{
					NearestD2 = D2;
					Nearest = &O;
				}
			}
			return Nearest;
		};
		const FPerson* HallMate = P.Slot >= 0 ? HallNearestTalker(P) : nullptr;
		if (HallMate && HallNearestTalker(*HallMate) != &P)
		{
			HallMate = nullptr;
		}
		if (HallMate && P.Slot >= 0)
		{
			// (the same turns seen from both sides: the pair's own slow, uneven rhythm on the world's clock, ~4-8 s a turn)
			const int32 HallTalkLo = FMath::Min(P.Slot, HallMate->Slot), HallTalkHi = FMath::Max(P.Slot, HallMate->Slot);
			const uint32 HallPairKey = ((uint32)HallTalkLo * 2654435761u) ^ (((uint32)HallTalkHi + 0x9E3779B9u) * 40503u) ^ (uint32)Station * 97u;
			const double HallTalkW = 2.0 * UE_DOUBLE_PI / (9.0 + 6.0 * (double)(HallPairKey & 1023u) / 1023.0);
			const double HallTalkPh = 2.0 * UE_DOUBLE_PI * (double)((HallPairKey >> 10) & 1023u) / 1023.0;
			const double HallTalkT = GetWorld() ? GetWorld()->GetTimeSeconds() : (double)Clock;
			const bool bHallLoSpeaks = FMath::Sin(HallTalkT * HallTalkW + HallTalkPh) + 0.55 * FMath::Sin(HallTalkT * HallTalkW * 2.37 + HallTalkPh * 3.0) > 0.0;
			// (a line said over the head, TownTalk's bubble: the one saying it has the turn)
			const ANpcBody* HallMateBody = HallMate->Body.Get();
			B->SetTalkTurn(B->IsChattering() ? 1 : HallMateBody && HallMateBody->IsChattering() ? 0 : bHallLoSpeaks == (P.Slot == HallTalkLo) ? 1 : 0);
			// (At is the floor under the seat: the other's head ~75 cm over their seat)
			B->LookAtPoint(HallMate->At + FVector(0.f, 0.f, HallMate->SeatHeight + 75.f), 0.5f);
		}
	}
	// (just sat down at a seat: the sit-down clip plays out, SitLeft, before the seated loop)
	B->Drive(At, InYaw, Shown, InSeatHeight > 0.f && P.SitLeft > 0.f ? 1 : 0, Speed, InSeatHeight, DeltaTime, bSnap);
}

void ALyudStationHall::TickStaff()
{
	// every 20..45 s each of the staff changes a little: the barista works the counter while anyone waits at it, else wipes,
	// looks about, reads late; the attendant keeps the logbook in a quiet hour, speaks to the hall at a wind stop
	const LyudTransport::FHallMood M = Mood();
	int32 Customers = 0, Waiting = 0;
	for (const FPerson& P : People)
	{
		if (P.Role == TEXT("passenger") && P.Body.IsValid() && P.GoneSince < 0.0)
		{
			Waiting++;
			if (Slots.IsValidIndex(P.Slot) && (Slots[P.Slot].Kind == (uint8)LyudTransport::EHallSpot::Counter
				|| Slots[P.Slot].Kind == (uint8)LyudTransport::EHallSpot::Queue))
			{
				Customers++;
			}
		}
	}
	for (FPerson& P : People)
	{
		if (P.Role == TEXT("passenger") || !P.Body.IsValid())
		{
			continue;
		}
		const bool bBarista = P.Role == TEXT("barista");
		// a queue forming: the barista gets to work at once
		const bool bNow = bBarista && Customers > 0 && P.BasePose != (uint8)EPersonPose::Work && P.BasePose != (uint8)EPersonPose::Talk;
		if (Clock < P.NextRoutine && !bNow)
		{
			continue;
		}
		const float Roll = LyudTransport::LifeHash(TCHAR_TO_UTF8(*P.Role.ToString()), (uint32)(Clock * 10.f) + Seed);
		P.NextRoutine = Clock + 20.f + 25.f * Roll;
		// the staff stand: the logbook and the late quiet read are a look down, not the seated reading clip (it sat them on the air)
		const LyudTransport::EHallPose HP = LyudTransport::HallStaffPose(bBarista ? LyudTransport::BaristaPose(Customers, M, Roll) : LyudTransport::AttendantPose(Waiting, M, Roll),
			P.SeatHeight > 0.f);
		P.BasePose = (uint8)PersonPose(HP);
		if (P.TalkLeft <= 0.f)
		{
			P.Pose = P.BasePose;
		}
	}
}

FString ALyudStationHall::LifeModel(const FString& Key, const FString& Mesh, int32& OutPid) const
{
	// their own face: the model the town shows them by (their body, or the stand-in nobody else wears), else the pool's
	OutPid = -1;
	if (UPeopleLifeSubsystem* PeopleLife = UPeopleLifeSubsystem::Get(GetWorld()))
	{
		OutPid = PeopleLife->FindPerson(Key);
		const FString Shown = OutPid >= 0 ? PeopleLife->ShownModel(OutPid) : FString();
		if (ModelExists(Shown))
		{
			return Shown;
		}
	}
	return ModelExists(Mesh) ? Mesh : FString();
}

void ALyudStationHall::Unpresent(FPerson& P)
{
	if (P.Pid >= 0 && !P.bPending)      // a body still to come was never presented
	{
		// counted with the cabins' riders (the same person may sit in a cabin while their hall body waits to go unseen)
		if (ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this))
		{
			Tr->PresentPerson(P.Pid, false);
		}
		else if (UPeopleLifeSubsystem* PeopleLife = UPeopleLifeSubsystem::Get(GetWorld()))
		{
			PeopleLife->SetPresentedExternally(P.Pid, false);
		}
		P.Pid = -1;
	}
}

int32 ALyudStationHall::WantPassengers() const
{
	if (const ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this); T && T->GetLife())
	{
		// the riders come by the station life (SyncLife); a passer-by or two besides (in for the buffet, out of the rain)
		if (!LifeOpen())
		{
			return 0;
		}
		// (the rain brings more in: docs/transport.md "Hall moods")
		const int32 H = (int32)T->LifeHour();
		return FMath::Min(LyudTransport::HallFiller(Mood(), Seed + (uint32)T->LifeWeekday() * 7u + (uint32)H * 131u), Slots.Num() / 2);
	}
	// by the hour: the morning and the evening rush, a quiet afternoon, almost nobody at night
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	const int32 H = Now.GetHour();
	int32 N = H < 6 ? 0 : H < 7 ? 2 : H < 10 ? 7 : H < 17 ? 4 : H < 20 ? 7 : H < 23 ? 3 : 1;
	N += (int32)((Seed + Now.GetDay() * 31 + H) % 3) - 1;
	N += Mood().bRain && H >= 6 ? 3 : 0;
	return FMath::Clamp(N, 0, FMath::Min(9, Slots.Num()));
}

bool ALyudStationHall::SpawnPerson(FPerson& P)
{
	// the hall's people were all made in one frame as the player came near (a spawn, a mesh, an anim instance each, and a
	// synchronous load of any model not in memory: 10-100 ms once an approach); now the body comes in a later frame, one a
	// frame, each once its model is loaded in the background (MakeWaitingBodies), asked for here. The caller keeps P as
	// before; P has no body until then (the town keeps showing a person of its life meanwhile)
	if (CVarHallBodiesPerFrame.GetValueOnGameThread() <= 0)
	{
		return MakeBody(P);
	}
	P.Body = nullptr;
	P.bPending = true;
	AskModel(P.Model);
	return true;
}

bool ALyudStationHall::AskModel(const FString& Model)
{
	if (Model.IsEmpty())
	{
		return true;
	}
	const bool bReady = ANpcBody::IsModelReady(this, Model);
	if (!bReady)
	{
		AskedModels.Add(Model);
	}
	return bReady;
}

void ALyudStationHall::ReleaseAskedModels()
{
	// every one at once: ULyudPrefetch::Release marks one still loading to be dropped on arrival (DropOnArrival), and one
	// a body waits for elsewhere is held again by that body's next ask. No IsModelReady probe here: for a model the
	// prefetch already let go (lyud.People.BodyAssetSeconds) and the collector freed, it started a fresh load nobody wanted
	for (const FString& Model : AskedModels)
	{
		ANpcBody::ReleaseModel(this, Model);
	}
	AskedModels.Reset();
}

void ALyudStationHall::MakeWaitingBodies()
{
	const int32 Budget = FMath::Max(1, CVarHallBodiesPerFrame.GetValueOnGameThread());
	int32 NewBodies = 0;
	for (int32 I = 0; I < People.Num() && NewBodies < Budget; I++)
	{
		FPerson& P = People[I];
		if (!P.bPending || !ANpcBody::IsModelReady(this, P.Model))
		{
			continue;       // asked again next frame
		}
		P.bPending = false;
		NewBodies++;
		if (MakeBody(P))
		{
			ANpcBody::ReleaseModel(this, P.Model);      // the body holds it now
		}
		else
		{
			// no model to show them by (as a body that could not be made before: a staff role is held, a place freed)
			P.Pid = -1;
			if (Slots.IsValidIndex(P.Slot) && Slots[P.Slot].Who == I)
			{
				Slots[P.Slot].Who = -1;
			}
		}
	}
}

void ALyudStationHall::PrefetchPeople()
{
	for (const TCHAR* const PropPath : HallPropPaths)
	{
		ULyudPrefetch::Ready(this, PropPath);
	}
	const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
	const LyudTransport::FStationLife* Life = Tr ? Tr->GetLife() : nullptr;
	int32 PrefetchPid = -1;
	// the staff as SpawnPeople makes them (the rota's on shift, else the plan's own)
	for (const FPerson& Plan : StaffPlan)
	{
		FString StaffModel = Plan.Model;
		if (Life)
		{
			const int32 OnShift = Life->OnShift(Station, TCHAR_TO_UTF8(*Plan.Role.ToString()), Tr->LifeWeekday(), Tr->LifeHour());
			if (OnShift < 0)
			{
				continue;
			}
			const LyudTransport::FLifeStaff& St = Life->Staff[OnShift];
			const FString M = LifeModel(UTF8_TO_TCHAR(St.Key.c_str()), UTF8_TO_TCHAR(St.Mesh.c_str()), PrefetchPid);
			if (!M.IsEmpty())
			{
				StaffModel = M;
			}
		}
		AskModel(StaffModel);
	}
	// the riders waiting in the hall now (SyncLife's own faces; a filler's pool model is drawn only when the people are made)
	if (Life)
	{
		std::vector<int> Here;
		Life->InHall(Station, Here);
		for (const int I : Here)
		{
			const LyudTransport::FLifeRider& Rd = Life->Riders[Life->Trips[Life->Today[I].Trip].Rider];
			const FString M = LifeModel(UTF8_TO_TCHAR(Rd.Key.c_str()), UTF8_TO_TCHAR(Rd.Mesh.c_str()), PrefetchPid);
			AskModel(M);
		}
	}
}

bool ALyudStationHall::MakeBody(FPerson& P)
{
	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// a townsperson, or one of the hall's own, in a look of one of the story's people: not with that person seen near
	// (the life's rule for its townsfolk, PickTownBodies; docs/audits/people-spacing/twin_body.md)
	const UPeopleLifeSubsystem* LookLife = UPeopleLifeSubsystem::Get(GetWorld());
	if (LookLife)
	{
		P.Model = LookLife->FeatureLook(P.Pid, P.Model, P.At, 10000.f);
	}
	ANpcBody* B = GetWorld()->SpawnActor<ANpcBody>(P.At, FRotator(0.f, P.Yaw, 0.f), SP);
	if (!B)
	{
		return false;
	}
	if (!B->Setup(P.Model, FString()))
	{
		B->Destroy();
		return false;
	}
	B->Tags.Add(TEXT("StationHall"));
	if (LookLife)
	{
		LookLife->MarkBorrowedLook(B, P.Pid, P.Model);
	}
	// the book and the spoon of those who read or eat in the hall (the Read and Eat clips hold their hands round them: only
	// the town's life gives its own bodies theirs); found once for the hall, loaded at most once
	if (!bPosePropsLooked)
	{
		bPosePropsLooked = true;
		static const TCHAR* const HallBookPath = HallPropPaths[0];
		static const TCHAR* const HallSpoonPath = HallPropPaths[1];
		HallBook = FindObject<UStaticMesh>(nullptr, HallBookPath);
		if (!HallBook)
		{
			HallBook = LoadObject<UStaticMesh>(nullptr, HallBookPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		HallSpoon = FindObject<UStaticMesh>(nullptr, HallSpoonPath);
		if (!HallSpoon)
		{
			HallSpoon = LoadObject<UStaticMesh>(nullptr, HallSpoonPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		// the manners' cup and paper (DriveBody: the barista serving, coffee and the paper on their feet)
		static const TCHAR* const HallCupPath = HallPropPaths[2];
		static const TCHAR* const HallPaperPath = HallPropPaths[3];
		HallCup = FindObject<UStaticMesh>(nullptr, HallCupPath);
		if (!HallCup)
		{
			HallCup = LoadObject<UStaticMesh>(nullptr, HallCupPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		HallPaper = FindObject<UStaticMesh>(nullptr, HallPaperPath);
		if (!HallPaper)
		{
			HallPaper = LoadObject<UStaticMesh>(nullptr, HallPaperPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
	}
	B->SetPoseProps(HallBook, HallSpoon);
	// a person of the town's life (Pid): their own idle fidgets, as the town draws them (UPeopleLifeSubsystem::Present: the
	// persona's traits and hand, the same number); the hall's own fillers fidget as an average person, by the body's number.
	// Once: the body is this person's alone, and the anim instance keeps it
	if (P.Pid >= 0)
	{
		const UPeopleLifeSubsystem* FidgetLife = UPeopleLifeSubsystem::Get(GetWorld());
		const LyudPeople::FManners* FidgetManners = FidgetLife ? FidgetLife->GetManners() : nullptr;
		if (const LyudPeople::FPersona* FidgetOf = FidgetManners ? FidgetManners->PersonaOf(P.Pid) : nullptr)
		{
			B->SetFidgetPersona(FidgetOf->Nerve, FidgetOf->Curiosity, FidgetOf->Tidy, FidgetOf->bLeftHanded, (uint32)P.Pid * 2654435761u + 1u);
		}
	}
	B->Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// its people stand until the camera is 50 m off (PeopleOff), seen across the hall and through its glass: posed every
	// frame within ~20 m, as the townsfolk are
	B->UseCrowdUpdateRate();
	DriveBody(P, B, P.At, P.Yaw, (EPersonPose)P.Pose, 0.f, P.SeatHeight, 0.f, true);
	P.Body = B;
	Bodies.Add(B);
	// the counter service knows them (who serves, who is whom): the barista sells through it, owners are found by it
	if (ULyudCounterService* CounterService = ULyudCounterService::Get(this))
	{
		CounterService->RegisterBody(B, P.Pid, P.Role == TEXT("barista"));
	}
	if (P.Pid >= 0)
	{
		if (ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this))
		{
			Tr->PresentPerson(P.Pid, true);
		}
		else if (UPeopleLifeSubsystem* PeopleLife = UPeopleLifeSubsystem::Get(GetWorld()))
		{
			PeopleLife->SetPresentedExternally(P.Pid, true);
		}
	}
	P.BaseYaw = P.Yaw;
	P.BasePose = P.Pose;
	return true;
}

void ALyudStationHall::SpawnPeople()
{
	bPeopleOn = true;
	const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
	const LyudTransport::FStationLife* Life = Tr ? Tr->GetLife() : nullptr;
	bDutyAtSpawn = StaffOnDuty();
	if (bDutyAtSpawn)
	{
		for (const FPerson& Plan : StaffPlan)
		{
			FPerson P = Plan;
			if (Life)
			{
				// whoever's shift it is (the barista's buffet opens at 6:30)
				P.StaffIndex = Life->OnShift(Station, TCHAR_TO_UTF8(*P.Role.ToString()), Tr->LifeWeekday(), Tr->LifeHour());
				if (P.StaffIndex < 0)
				{
					continue;
				}
				const LyudTransport::FLifeStaff& St = Life->Staff[P.StaffIndex];
				const FString M = LifeModel(UTF8_TO_TCHAR(St.Key.c_str()), UTF8_TO_TCHAR(St.Mesh.c_str()), P.Pid);
				if (!M.IsEmpty())
				{
					P.Model = M;
				}
			}
			if (SpawnPerson(P))
			{
				People.Add(P);
			}
		}
	}
	// the passengers: places by the hall's mood (the hour, the weather; docs/transport.md "Hall moods"), each their own; the
	// line's places behind the counter fill by the line itself
	const int32 Want = WantPassengers();
	FRandomStream R(Seed ^ (uint32)(GetWorld()->GetTimeSeconds() * 10.0));
	for (FSlot& S : Slots)
	{
		S.Who = -1;
	}
	const uint32 Visit = R.GetUnsignedInt();
	for (int32 Made = 0, Tries = 0; Made < Want && Tries < Want + 4; Tries++)
	{
		const FString Key = FString::Printf(TEXT("hall_%d_%u_%d"), Station, Visit, Tries);
		const int32 Age = 18 + (int32)(LyudTransport::LifeHash(TCHAR_TO_UTF8(*Key), 3u) * 60.f);
		const int32 K = PickSlot(Key, Age, false, [](const FVector&) { return true; }, Visit);
		if (K < 0)
		{
			break;
		}
		FPerson P;
		P.Role = TEXT("passenger");
		P.Slot = K;
		P.Age = Age;
		P.At = Slots[K].At;
		P.Yaw = Slots[K].Yaw;
		P.SeatHeight = Slots[K].SeatHeight;
		P.Pose = PoseAt(K, Age, R.FRand());
		P.Model = PickModel(K * 13 + Made);
		if (SpawnPerson(P))
		{
			Slots[K].Who = People.Add(P);
			Made++;
		}
	}
	ChurnTimer = R.FRandRange(35.f, 80.f);
	LifeTimer = 0.f;
}

void ALyudStationHall::ClearPeople()
{
	bPeopleOn = false;
	for (FPerson& P : People)
	{
		Unpresent(P);
	}
	ULyudCounterService* CounterService = ULyudCounterService::Get(this);
	for (ANpcBody* B : Bodies)
	{
		if (IsValid(B))
		{
			if (CounterService)
			{
				CounterService->UnregisterBody(B);
			}
			B->Destroy();
		}
	}
	Bodies.Reset();
	People.Reset();
	if (Nav)
	{
		// every walker let go (none marked)
		Nav->BeginMarks();
		Nav->EndMarks();
	}
	// the models asked for and not made into a body (gone while pending, foreseen and never shown) were held for the
	// world's lifetime; the bodies just destroyed held their own
	ReleaseAskedModels();
	for (FSlot& S : Slots)
	{
		S.Who = -1;
	}
	if (Prompted >= 0)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		Prompted = -1;
	}
}

void ALyudStationHall::Churn(const FVector& Cam, const FVector& Look)
{
	// one passenger goes (out of the player's sight) and another comes to a free place (also unseen), the count drifting
	// toward the hour's
	auto Unseen = [&](const FVector& P)
	{
		const FVector D = P + FVector(0, 0, 100.f) - Cam;
		return FVector::DotProduct(D.GetSafeNormal(), Look) < 0.35f || D.Size() > 2500.f;
	};
	int32 Have = 0;
	for (const FPerson& P : People)
	{
		Have += P.Role == TEXT("passenger") && P.Run < 0 && (P.Body.IsValid() || P.bPending) ? 1 : 0;
	}
	const int32 Want = WantPassengers();
	FRandomStream R(Seed ^ (uint32)(Clock * 100.f));
	if (Have >= Want || R.FRand() < 0.5f)
	{
		for (int32 Tries = 0; Tries < 6; Tries++)
		{
			const int32 I = R.RandRange(0, People.Num() - 1);
			if (People.IsValidIndex(I) && People[I].Role == TEXT("passenger") && People[I].Run < 0 && People[I].Body.IsValid() && Unseen(People[I].At))
			{
				People[I].Body->Destroy();
				People[I].Body = nullptr;
				if (Slots.IsValidIndex(People[I].Slot))
				{
					Slots[People[I].Slot].Who = -1;
				}
				Have--;
				break;
			}
		}
	}
	if (Have < Want)
	{
		const FString Key = FString::Printf(TEXT("hall_%d_%u"), Station, R.GetUnsignedInt());
		const int32 Age = 18 + (int32)(LyudTransport::LifeHash(TCHAR_TO_UTF8(*Key), 3u) * 60.f);
		const int32 K = PickSlot(Key, Age, false, Unseen, (uint32)Clock);
		if (K >= 0)
		{
			FPerson P;
			P.Role = TEXT("passenger");
			P.Slot = K;
			P.Age = Age;
			P.At = Slots[K].At;
			P.Yaw = Slots[K].Yaw;
			P.SeatHeight = Slots[K].SeatHeight;
			P.Pose = PoseAt(K, Age, R.FRand());
			P.Model = PickModel(K * 17 + (int32)Clock);
			if (SpawnPerson(P))
			{
				Slots[K].Who = People.Add(P);
			}
		}
	}
	// the dead entries (gone people) out of the list now and then, the slots' indices kept right
	if (People.Num() > 24)
	{
		TArray<FPerson> Kept;
		for (FSlot& S : Slots)
		{
			S.Who = -1;
		}
		for (const FPerson& P : People)
		{
			if (P.Body.IsValid() || P.bPending)
			{
				const int32 I = Kept.Add(P);
				if (Slots.IsValidIndex(P.Slot))
				{
					Slots[P.Slot].Who = I;
				}
			}
		}
		People = MoveTemp(Kept);
		// and the destroyed bodies out of the kept list (it grew by one for every passenger that ever came)
		Bodies.RemoveAll([](const TObjectPtr<ANpcBody>& B) { return !IsValid(B.Get()); });
	}
}

void ALyudStationHall::SyncLife(const FVector& Cam, const FVector& Look)
{
	const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
	const LyudTransport::FStationLife* Life = Tr ? Tr->GetLife() : nullptr;
	if (!Life)
	{
		return;
	}
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (Life->Day != GreetedDay)
	{
		// a new day: the attendant greets her regulars again (once a day each)
		GreetedDay = Life->Day;
		GreetedRegulars.Reset();
	}
	auto Unseen = [&](const FVector& P)
	{
		const FVector D = P + FVector(0, 0, 100.f) - Cam;
		return FVector::DotProduct(D.GetSafeNormal(), Look) < 0.35f || D.Size() > 2500.f;
	};
	// the staff: the next shift takes over (out of the player's sight)
	for (FPerson& P : People)
	{
		if (P.Role == TEXT("passenger") || P.StaffIndex < 0)
		{
			continue;
		}
		const int32 Want = Life->OnShift(Station, TCHAR_TO_UTF8(*P.Role.ToString()), Tr->LifeWeekday(), Tr->LifeHour());
		if (!P.Body.IsValid())
		{
			if (P.bPending && Want != P.StaffIndex)
			{
				P.bPending = false; // their shift ended before their body came: never shown
				P.Pid = -1;
			}
			// a body that could not be made holds the role till their shift ends (then the plan below may bring the next)
			P.StaffIndex = Want == P.StaffIndex ? P.StaffIndex : -1;
			continue;
		}
		if (Want != P.StaffIndex && Unseen(P.At))
		{
			P.Body->Destroy();
			P.Body = nullptr;
			Unpresent(P);
			if (Want < 0)
			{
				P.StaffIndex = -1;  // nobody after them: this entry is done (a later shift comes in by the plan, below)
			}
			else
			{
				const LyudTransport::FLifeStaff& St = Life->Staff[Want];
				P.StaffIndex = Want;
				P.bGreeted = false;
				const FString M = LifeModel(UTF8_TO_TCHAR(St.Key.c_str()), UTF8_TO_TCHAR(St.Mesh.c_str()), P.Pid);
				if (!M.IsEmpty())
				{
					P.Model = M;
				}
				if (!SpawnPerson(P))
				{
					P.Pid = -1;     // not presented: nothing to take back
				}
			}
		}
	}
	// a role with nobody standing for it whose shift starts now (the barista's buffet opening after the hall did, the next
	// shift after a gap): they come in out of the player's sight, not only when the hall is next entered
	for (const FPerson& Plan : StaffPlan)
	{
		bool bHas = false;
		for (const FPerson& P : People)
		{
			bHas = bHas || (P.Role == Plan.Role && (P.StaffIndex >= 0 || P.Body.IsValid()));
		}
		if (bHas || !Unseen(Plan.At))
		{
			continue;
		}
		const int32 Want = Life->OnShift(Station, TCHAR_TO_UTF8(*Plan.Role.ToString()), Tr->LifeWeekday(), Tr->LifeHour());
		if (Want < 0)
		{
			continue;
		}
		{
			FPerson P = Plan;
			P.StaffIndex = Want;
			const LyudTransport::FLifeStaff& St = Life->Staff[Want];
			const FString M = LifeModel(UTF8_TO_TCHAR(St.Key.c_str()), UTF8_TO_TCHAR(St.Mesh.c_str()), P.Pid);
			if (!M.IsEmpty())
			{
				P.Model = M;
			}
			// kept even when the body can't be made (the role is then taken till the shift changes, not tried every second)
			if (!SpawnPerson(P))
			{
				P.Pid = -1;         // not presented: nothing to take back
			}
			People.Add(P);
		}
	}
	// the riders: those waiting here before the platform and those walking out from a cabin
	std::vector<int> Here;
	Life->InHall(Station, Here);
	TSet<int32> Want;
	for (const int I : Here)
	{
		Want.Add(I);
	}
	TSet<int32> Have;
	for (FPerson& P : People)
	{
		if (P.Run < 0 || (!P.Body.IsValid() && !P.bPending))
		{
			continue;
		}
		// the index is only good for the day it was taken on (a new day or a clock jump makes Today again, and the same
		// index is then another rider: their body would stand here with this one's face)
		const bool bSameRun = P.RunDay == Life->Day && P.Run < (int32)Life->Today.size() && Life->Today[P.Run].Trip == P.RunTrip;
		if (bSameRun)
		{
			Have.Add(P.Run);
		}
		if (bSameRun && Want.Contains(P.Run))
		{
			P.GoneSince = -1.0;
			continue;
		}
		if (P.bPending)
		{
			// gone before their body came (never shown): at once
			P.bPending = false;
			P.Pid = -1;
			if (Slots.IsValidIndex(P.Slot))
			{
				Slots[P.Slot].Who = -1;
			}
			continue;
		}
		// gone to the platform, or out into the town: when the player doesn't see (or after a while anyway)
		if (P.GoneSince < 0.0)
		{
			P.GoneSince = Now;
		}
		if (Unseen(P.At) || Now - P.GoneSince > 25.0)
		{
			P.Body->Destroy();
			P.Body = nullptr;
			Unpresent(P);
			if (Slots.IsValidIndex(P.Slot))
			{
				Slots[P.Slot].Who = -1;
			}
		}
	}
	const bool bBuffet = Life->OnShift(Station, "barista", Tr->LifeWeekday(), Tr->LifeHour()) >= 0;
	for (const int I : Here)
	{
		if (Have.Contains(I))
		{
			continue;
		}
		const LyudTransport::FLifeRun& R = Life->Today[I];
		const LyudTransport::FLifeTrip& T = Life->Trips[R.Trip];
		const LyudTransport::FLifeRider& Rd = Life->Riders[T.Rider];
		const bool bOut = R.Phase == LyudTransport::ELifePhase::Out;
		// a place: the counter's line in a rush, else by the mood and who they are (a child to the window, the old to a
		// seat and the paper; walking out: a standing place, a look at the window or the diagram)
		int32 K = -1;
		const uint32 H0 = GetTypeHash(FString(UTF8_TO_TCHAR(Rd.Key.c_str())));
		// the morning rush (and the evening one, and a wind stop's tea): most of them queue for a coffee first (behind whoever
		// is at the counter, never before the hero)
		const LyudTransport::FHallMood M = Mood();
		const bool bQueueHour = Tr->LifeHour() < 10.5f || M.IsRush() || M.bStopped;
		if (!bOut && bBuffet && LineSlots.Num() > 1 && bQueueHour && LyudTransport::LifeHash(Rd.Key, 211u + (uint32)I) < 0.6f)
		{
			TArray<int32> State;
			LineState(State);
			const std::vector<int> V(State.GetData(), State.GetData() + State.Num());
			const int J = LyudFrontDoor::JoinSpot(V);
			if (J >= 0 && Unseen(Slots[LineSlots[J]].At) && !WalkerNear(Slots[LineSlots[J]].At, 90.f))
			{
				K = LineSlots[J];
			}
		}
		if (K < 0)
		{
			K = PickSlot(UTF8_TO_TCHAR(Rd.Key.c_str()), Rd.Age, bOut, Unseen, (uint32)Life->Day * 17u + (uint32)I);
		}
		if (K < 0)
		{
			continue;       // full, or every free place in sight: next time
		}
		FPerson P;
		P.Role = TEXT("passenger");
		P.Run = I;
		P.RunDay = Life->Day;
		P.RunTrip = R.Trip;
		P.Slot = K;
		P.At = Slots[K].At;
		P.Yaw = Slots[K].Yaw;
		P.SeatHeight = Slots[K].SeatHeight;
		P.Age = Rd.Age;
		P.Pose = PoseAt(K, Rd.Age, LyudTransport::LifeHash(Rd.Key, 53u + (uint32)I));
		P.Model = LifeModel(UTF8_TO_TCHAR(Rd.Key.c_str()), UTF8_TO_TCHAR(Rd.Mesh.c_str()), P.Pid);
		if (P.Model.IsEmpty())
		{
			P.Model = PickModel(K * 13 + I);
			P.Pid = -1;
		}
		if (!SpawnPerson(P))
		{
			continue;
		}
		Slots[K].Who = People.Add(P);
		// off a cabin: the attendant looks up at who comes in
		if (bOut)
		{
			for (FPerson& A : People)
			{
				if (A.Role == TEXT("attendant") && A.Body.IsValid() && A.TalkLeft <= 0.f && FVector::Dist(A.At, P.At) < 1500.f)
				{
					A.TalkLeft = 4.f;
					A.Yaw = (P.At - A.At).Rotation().Yaw;
					A.Pose = (uint8)EPersonPose::Look;
					break;
				}
			}
		}
		// a regular: the attendant turns to them for a word (once a day each)
		if (Rd.bRegular && !bOut && !GreetedRegulars.Contains(T.Rider))
		{
			for (FPerson& A : People)
			{
				if (A.Role == TEXT("attendant") && A.Body.IsValid() && A.TalkLeft <= 0.f && FVector::Dist(A.At, P.At) < 1200.f)
				{
					GreetedRegulars.Add(T.Rider);
					A.TalkLeft = 6.f;
					A.Yaw = (P.At - A.At).Rotation().Yaw;
					A.Pose = (uint8)EPersonPose::Talk;
					if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
					{
						Talk->SayLine(A.Body.Get(), FString::Printf(TEXT("line.transport.attendant.regular.%d"), 1 + (int32)(H0 % 4u)));
					}
					break;
				}
			}
		}
	}
}

void ALyudStationHall::TickBarks(float DeltaTime, const FVector& Cam)
{
	// the people waiting say a word now and then while the player is in the hall: the wind, the cabins, the day
	BarkTimer -= DeltaTime;
	if (BarkTimer > 0.f || FVector::Dist(Cam, Middle) > 1500.f)
	{
		return;
	}
	BarkTimer = 35.f + (float)((Seed + (uint32)Clock * 7u) % 40u);
	const FString What = UTF8_TO_TCHAR(LyudTransport::HallBark(Mood()));   // the stop, the wind, the rain, the hour
	TArray<FPerson*> Can;
	for (FPerson& P : People)
	{
		if (P.Role == TEXT("passenger") && P.Body.IsValid() && P.GoneSince < 0.0 && FVector::Dist(P.At, Cam) < 1400.f)
		{
			Can.Add(&P);
		}
	}
	if (Can.Num() == 0)
	{
		return;
	}
	FPerson* P = Can[(int32)((Seed + (uint32)Clock) % (uint32)Can.Num())];
	if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
	{
		Talk->SayLine(P->Body.Get(), FString::Printf(TEXT("line.transport.wait.%s.%d"), *What, 1 + (int32)(((uint32)Clock / 3u) % 4u)));
	}
}

void ALyudStationHall::SetLights(bool bOn)
{
	bLightsOn = bOn;
	for (UPointLightComponent* L : Lights)
	{
		if (L)
		{
			L->SetVisibility(bOn);
		}
	}
}

void ALyudStationHall::TickPrompt(float DeltaTime)
{
	// the barista sells over the counter (T) and pours a regular's usual (E); the attendant shows the route diagram (E), and at
	// the front door gives the travel card first; the punch on the desk (E) stamps the card; the lost and found shelf (E): the
	// attendant hands over what lies there. Each greets the player once a visit.
	UWorld* World = GetWorld();
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	ULyudFrontDoor* FrontDoor = ULyudFrontDoor::Get(this);
	int32 Best = -1;
	FPerson* BestP = nullptr;
	FPerson* Attendant = nullptr;
	// (not from the saddle or with a bicycle led by hand: E there is the bike's, one press got him off or on and opened the
	// map, stamped the card or rang the bell too)
	const AHeroCharacter* HallHero = Cast<AHeroCharacter>(Pawn);
	if (PC && UI && !UI->IsOpen() && HallHero && !Pawn->IsHidden() && !HallHero->IsOnBike() && !HallHero->IsLeadingBike())
	{
		const FVector Eye = Pawn->GetPawnViewLocation();
		const FVector Look = PC->GetControlRotation().Vector();
		const FVector Feet = Pawn->GetActorLocation();
		// (the role names made once: compared for every person every frame the hall's people are up)
		static const FName PassengerRole(TEXT("passenger")), AttendantRole(TEXT("attendant")), BaristaRole(TEXT("barista"));
		for (FPerson& P : People)
		{
			if (P.Role == PassengerRole || !P.Body.IsValid())
			{
				continue;
			}
			Attendant = P.Role == AttendantRole ? &P : Attendant;
			const float Dist = FVector::Dist2D(Feet, P.At);
			const FVector To = (P.At + FVector(0, 0, 140.f) - Eye).GetSafeNormal();
			const bool bLooks = FVector::DotProduct(Look, To) > 0.6f;
			if (!P.bGreeted && Dist < 600.f && bLooks && FMath::Abs(Feet.Z - P.At.Z) < 250.f)
			{
				P.bGreeted = true;
				if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
				{
					const int32 N = 1 + (int32)((Seed + (uint32)Clock) % 3);
					// a regular of the buffet (he has a usual here): the barista says so
					const bool bKnown = P.Role == TEXT("barista") && FrontDoor && !CounterKey.IsEmpty() && FrontDoor->UsualAt(CounterKey) != NAME_None;
					Talk->SayLine(P.Body.Get(), bKnown ? FString::Printf(TEXT("line.frontdoor.barista_regular.%d"), 1 + (N % 2))
						: FString::Printf(TEXT("line.transport.%s.hello.%d"), *P.Role.ToString(), N));
				}
				if (P.Role == TEXT("barista"))
				{
					if (ULyudCounterService* CounterService = ULyudCounterService::Get(this))
					{
						CounterService->NoteGreeted(P.Body.Get());
					}
				}
			}
			if (Dist < 330.f && bLooks)
			{
				Best = P.Role == BaristaRole ? 0 : 1;
				BestP = &P;
			}
		}
		// the small things win over the people behind them: the punch on the desk, the shelf by it
		auto Aimed = [&](const FVector& At, float Reach)
		{
			return !At.IsZero() && FVector::Dist2D(Feet, At) < Reach && FMath::Abs(Feet.Z - At.Z) < 200.f &&
				FVector::DotProduct(Look, (At - Eye).GetSafeNormal()) > 0.8f;
		};
		if (FrontDoor && Aimed(PunchAt, 170.f))
		{
			Best = 2;
		}
		else if (FrontDoor && bFront && Aimed(ShelfAt + FVector(0, 0, 90.f), 190.f))
		{
			Best = 3;
		}
		// the hall shut for the night: a bell on the attendant's empty desk (between her place and the hall)
		for (const FPerson& Plan : StaffPlan)
		{
			if (Best < 0 && !Attendant && Plan.Role == TEXT("attendant"))
			{
				const FVector Desk = Plan.At + FRotator(0.f, Plan.Yaw, 0.f).Vector() * 75.f;
				if (FVector::Dist2D(Feet, Desk) < 260.f && FMath::Abs(Feet.Z - Plan.At.Z) < 250.f
					&& FVector::DotProduct(Look, (Desk + FVector(0, 0, 90.f) - Eye).GetSafeNormal()) > 0.7f)
				{
					Best = 4;
					BellAt = Desk + FVector(0, 0, 95.f);
				}
			}
		}
	}
	// the vestibule's door in view takes E (ULyudDoorSubsystem): the staff and the desk behind it step aside, or one press
	// both swung the door and opened the map or stamped the card
	if (Best >= 0)
	{
		if (const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(this); Doors && Doors->DoorInView())
		{
			Best = -1;
			BestP = nullptr;
		}
	}
	// the barista's prompt names his usual; the attendant's is the card's until he has one
	FName Usual = NAME_None;
	int32 UsualPrice = 0;
	if (Best == 0 && FrontDoor && !CounterKey.IsEmpty())
	{
		Usual = FrontDoor->UsualAt(CounterKey);
		if (Usual != NAME_None)
		{
			// the stock is lobby.json read from the disk and parsed (StockOf): asked once per usual, not on every frame
			// he stands at the counter
			if (Usual != UsualLooked)
			{
				UsualLooked = Usual;
				UsualLookedPrice = -1;
				for (const FLyudShopGood& G : StockOf(Shop))
				{
					if (G.Item == Usual)
					{
						UsualLookedPrice = FMath::Max(G.Price, 0);
					}
				}
			}
			UsualPrice = FMath::Max(UsualLookedPrice, 0);
			Usual = UsualLookedPrice >= 0 ? Usual : NAME_None;
		}
	}
	const bool bCardFirst = Best == 1 && bFront && FrontDoor && !FrontDoor->HasCard();
	const int32 Shown = Best == 0 && Usual != NAME_None ? 10 : Best == 1 && bCardFirst ? 11 : Best;
	// a language switch (the menu) rewrites the prompt too: the shown key alone doesn't change
	// (the language only while the line is still ours: another prompt up meanwhile keeps the slot, and ours comes back in
	// the new words once it is free, below)
	if (Prompted >= 0 && ((PromptLangSeen != LyudText::Language() && UI && UI->GetPromptOwner() == this) || (Shown == 10 && Usual != PromptedUsual)))
	{
		Prompted = -2;      // differs from any Shown (-1 included): set again below, or cleared
	}
	// (and once more when another prompt took the slot meanwhile and has let it go: the line stayed gone till he looked away)
	if (UI && (Shown != Prompted || (Shown >= 0 && !UI->GetPromptOwner())))
	{
		Prompted = Shown;
		PromptLangSeen = LyudText::Language();
		PromptedUsual = Usual;
		FText Text = FText::GetEmpty();
		switch (Shown)
		{
		case 0: Text = LyudText::Get(TEXT("ui.shop.prompt")); break;
		case 10:
			Text = FText::FromString(LyudText::Get(TEXT("ui.shop.prompt")).ToString() + TEXT("\n") + LyudText::Get(TEXT("frontdoor.usual.prompt"),
				{ FStringFormatArg(LyudText::Get(FString::Printf(TEXT("item.%s.name"), *Usual.ToString())).ToString()), FStringFormatArg(UsualPrice) }).ToString());
			break;
		case 1: Text = LyudText::Get(TEXT("transport.hall.attendant_prompt")); break;
		case 11: Text = LyudText::Get(TEXT("frontdoor.card.prompt")); break;
		case 2: Text = LyudText::Get(TEXT("frontdoor.punch.prompt")); break;
		case 3: Text = LyudText::Get(TEXT("frontdoor.shelf.prompt")); break;
		case 4: Text = LyudText::Get(TEXT("transport.hall.bell_prompt")); break;
		default: break;
		}
		UI->SetPrompt(this, Text);
	}
	if (!PC || Best < 0)
	{
		return;
	}
	// E below only while the hall's line is the one showing: another line up over it (a talk offer, a bench) has that press,
	// or one E bought the usual, stamped the card or rang the bell unseen as well
	const bool bLineOurs = UI->PromptAllows(this);
	// E below as the talk's asks (only a talk going on holds it: the staff in front of him must not hold every press)
	auto Done = [&]()
	{
		Prompted = -1;
		UI->SetPrompt(this, FText::GetEmpty());
	};
	// (only when the trade screen can open: with the hand busy, a drink at the lips, it stays shut, and she took the order,
	// said her word and turned to the machine for nothing)
	if (Best == 0 && PC->WasInputKeyJustPressed(EKeys::T) && UI->CanOpen())
	{
		const TArray<FLyudShopGood> Goods = StockOf(Shop);
		if (Goods.Num())
		{
			FText StationName = FText::GetEmpty();
			if (ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this))
			{
				StationName = T->StationName(Station);
			}
			// the counter service serves it as a scene (the cup on the counter, the change), and the front door counts his usual
			if (ULyudCounterService* CounterService = ULyudCounterService::Get(this))
			{
				CounterService->OpenedAt(CounterKey, BestP->Body.Get(), BestP->Pid);
			}
			UI->OpenShop(LyudText::Get(TEXT("ui.shop.title_station_buffet"), { FStringFormatArg(StationName.ToString()) }), Goods);
			Done();
			// she takes the order: a word and to work at the counter for a moment
			if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
			{
				Talk->SayLine(BestP->Body.Get(), FString::Printf(TEXT("line.transport.barista.order.%d"), 1 + (int32)((uint32)(Clock * 3.f) % 3u)));
			}
			BestP->TalkLeft = 6.f;
			BestP->Pose = (uint8)EPersonPose::Work;
		}
	}
	else if (Best == 0 && Usual != NAME_None && bLineOurs && ANpcTalkDirector::UsePressed(PC, true))
	{
		FrontDoor->BuyUsual(CounterKey, Usual, UsualPrice, BestP->Body.Get(), BestP->Pid);
		if (BestP->Body.IsValid())
		{
			BestP->TalkLeft = 3.f;
			BestP->Yaw = (Pawn->GetActorLocation() - BestP->At).Rotation().Yaw;
			BestP->Pose = (uint8)EPersonPose::Talk;
		}
		Done();
	}
	else if (Best == 1 && bLineOurs && ANpcTalkDirector::UsePressed(PC, true))
	{
		if (bCardFirst)
		{
			FrontDoor->GiveCard(BestP->Body.Get(), BestP->Pid);
		}
		else
		{
			if (ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this))
			{
				T->OpenDiagram(Station);
			}
			if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
			{
				Talk->SayLine(BestP->Body.Get(), FString::Printf(TEXT("line.transport.attendant.help.%d"), 1 + (int32)((uint32)Clock % 3)));
			}
		}
		Done();
	}
	else if (Best == 2 && bLineOurs && ANpcTalkDirector::UsePressed(PC, true))
	{
		FrontDoor->Punch(Station, PunchAt);
		Done();
	}
	else if (Best == 3 && bLineOurs && ANpcTalkDirector::UsePressed(PC, true))
	{
		// the attendant (when on shift) says whose it is; without them he takes it all the same
		FrontDoor->TakeFromShelf(Attendant ? Attendant->Body.Get() : nullptr, Attendant ? Attendant->Pid : -1);
		ShelfShown = -1;
		Done();
	}
	else if (Best == 4 && bLineOurs && ANpcTalkDirector::UsePressed(PC, true) && Clock > BellQuiet)
	{
		// nobody comes: the hall opens in the morning
		BellQuiet = Clock + 2.5f;
		if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
		{
			Sound->PlayEffect(TEXT("station_chime"), BellAt, 0.5f);
		}
		float Open = 5.75f;
		if (const ULyudTransportSubsystem* T = ULyudTransportSubsystem::Get(this); T && T->GetLife())
		{
			Open = T->GetLife()->OpenHour;
		}
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
		{
			const int32 Min = FMath::RoundToInt(Open * 60.f);
			Screen->Toast(LyudText::Get(TEXT("transport.hall.closed_note"), { FStringFormatArg(FString::Printf(TEXT("%d:%02d"), Min / 60, Min % 60)) }));
		}
	}
}

void ALyudStationHall::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock += DeltaTime;
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float D = FVector::Dist2D(Cam, Middle);
	const bool bLevel = FMath::Abs(Cam.Z - Middle.Z) < LevelBand;
	// the front door's lamps at dusk: seen from across the forecourt (docs/front_door.md)
	const ULyudFrontDoor* FrontDoor = bFront ? ULyudFrontDoor::Get(this) : nullptr;
	const float LightsReach = FrontDoor && FrontDoor->IsDusk() ? 25000.f : LightsOn;
	const bool bWantLights = D < LightsReach && FMath::Abs(Cam.Z - Middle.Z) < (FrontDoor && FrontDoor->IsDusk() ? 6000.f : LevelBand * 2.f);
	if (bWantLights != bLightsOn)
	{
		SetLights(bWantLights);
	}
	// the line, the punch, the board and the shelf: placed once the player first comes near (the cores are there to test against)
	if (!bFrontBuilt && D < LightsOn)
	{
		BuildFrontDoor();
	}
	if (bFrontBuilt)
	{
		TickFront(DeltaTime, Cam, PC->PlayerCameraManager->GetCameraRotation().Vector());
	}
	const bool bAllowed = CVarHallPeople.GetValueOnGameThread() != 0;
	// coming near: the models the hall will show loaded in the background first (once a second at most)
	PrefetchTimer -= DeltaTime;
	if (!bPeopleOn && bAllowed && D < PrefetchOn && FMath::Abs(Cam.Z - Middle.Z) < LevelBand * 2.f && PrefetchTimer <= 0.f)
	{
		PrefetchTimer = 1.f;
		PrefetchPeople();
	}
	if (!bPeopleOn && bAllowed && D < PeopleOn && bLevel)
	{
		SpawnPeople();
	}
	else if (!bPeopleOn && AskedModels.Num() > 0 && D > PrefetchOn * 1.5f)
	{
		// went past without coming in: what the prefetch foresaw is let go (the next approach asks again)
		ReleaseAskedModels();
	}
	else if (bPeopleOn && (!bAllowed || D > PeopleOff || FMath::Abs(Cam.Z - Middle.Z) > LevelBand * 1.5f))
	{
		ClearPeople();
	}
	// near: every frame (the prompt, the greetings); far: four times a second is plenty
	// (set on a change only: each call takes the tick out of the tick manager's lists and schedules it again)
	const float WantInterval = bPeopleOn ? 0.f : 0.25f + 0.03f * (Station % 5);
	if (PrimaryActorTick.TickInterval != WantInterval)
	{
		SetActorTickInterval(WantInterval);
	}
	if (!bPeopleOn)
	{
		return;
	}
	// staff come on at six and go at midnight, while the player is about (against the duty the people were made with,
	// not against the bodies standing: a staff body that could not be made would have every frame make them all again)
	const bool bDuty = StaffOnDuty();
	if (bDuty != bDutyAtSpawn && D > 1500.f)
	{
		ClearPeople();
		SpawnPeople();
		return;
	}
	// the bodies still to come, one a frame
	MakeWaitingBodies();
	// the station life: riders in and out, the next shift
	LifeTimer -= DeltaTime;
	if (LifeTimer <= 0.f)
	{
		LifeTimer = 1.f;
		SyncLife(Cam, PC->PlayerCameraManager->GetCameraRotation().Vector());
		TickStaff();
	}
	// the bodies hold their pose (the clip's variants change by themselves); a tick keeps their animation's clock going
	for (FPerson& P : People)
	{
		if (P.TalkLeft > 0.f)
		{
			P.TalkLeft -= DeltaTime;
			if (P.TalkLeft <= 0.f)
			{
				P.Yaw = P.BaseYaw;
				P.Pose = P.BasePose;
			}
		}
		if (ANpcBody* B = P.Body.Get(); B && !P.bWalking)
		{
			P.SitLeft = FMath::Max(P.SitLeft - DeltaTime, 0.f);
			if (B->WasRecentlyRendered(0.5f))
			{
				DriveBody(P, B, P.At, P.Yaw, (EPersonPose)P.Pose, 0.f, P.SeatHeight, DeltaTime, false);
			}
		}
	}
	ChurnTimer -= DeltaTime;
	if (ChurnTimer <= 0.f)
	{
		ChurnTimer = 40.f + (float)((Seed + (uint32)Clock) % 50);
		Churn(Cam, PC->PlayerCameraManager->GetCameraRotation().Vector());
	}
	TickWalks(DeltaTime, Cam, PC->PlayerCameraManager->GetCameraRotation().Vector());
	TickPrompt(DeltaTime);
	TickBarks(DeltaTime, Cam);
}

void ALyudStationHall::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearPeople();
	Super::EndPlay(Reason);
}

// --- the club's front door (docs/front_door.md) -----------------------------------------------------------------------

namespace LyudHallFront
{
	constexpr float LineGap = 85.f;         // cm between people in the counter's line
	constexpr int32 LineMax = 4;            // places behind the counter place
	constexpr float WalkSpeed = 110.f;      // cm/s stepping up or off with the cup
	constexpr float BoardNear = 4000.f;     // the board is drawn within this of the camera
	constexpr float ClackNear = 2500.f;

	FString Paint(FName Lost)
	{
		// the lost things' looks on the shelf (LyudInventory's tints, roughly)
		static const TMap<FName, FString> Paints = {
			{ TEXT("lost_umbrella"), TEXT("#1F3A5F") }, { TEXT("lost_mitten"), TEXT("#B03030") }, { TEXT("lost_scarf"), TEXT("#D9A441") },
			{ TEXT("lost_glasses"), TEXT("#202020") }, { TEXT("lost_keys"), TEXT("#B8A040") }, { TEXT("lost_bear"), TEXT("#8A5A2B") },
		};
		const FString* P = Paints.Find(Lost);
		return P ? *P : FString(TEXT("#888888"));
	}

	FVector Size(FName Lost)
	{
		static const TMap<FName, FVector> Sizes = {
			{ TEXT("lost_umbrella"), FVector(8.f, 34.f, 8.f) }, { TEXT("lost_mitten"), FVector(10.f, 14.f, 5.f) }, { TEXT("lost_scarf"), FVector(16.f, 26.f, 7.f) },
			{ TEXT("lost_glasses"), FVector(6.f, 14.f, 4.f) }, { TEXT("lost_keys"), FVector(6.f, 8.f, 2.f) }, { TEXT("lost_bear"), FVector(14.f, 14.f, 20.f) },
		};
		const FVector* S = Sizes.Find(Lost);
		return S ? *S : FVector(10.f);
	}
}

UStaticMeshComponent* ALyudStationHall::PropBox(const FVector& At, const FRotator& R, const FVector& SizeCm, const FString& Paint, bool bCollide)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		return nullptr;
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(RootComponent);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Cube);
	C->SetWorldLocationAndRotation(At, R);
	C->SetWorldScale3D(SizeCm / 100.f);
	if (Way)
	{
		C->SetMaterial(0, Way->Mat(FName(*Paint)));
	}
	C->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bCollide)
	{
		C->SetCollisionResponseToAllChannels(ECR_Block);
	}
	C->SetCastShadow(SizeCm.GetMax() > 40.f);
	C->bAffectDistanceFieldLighting = false;
	// The hall's small props (the ticket punch, the timetable board, the lost-property shelf) are seen only inside it, so
	// they take the interior draw distance (World/LyudDrawDistance.h: 40..80 m, 16..32 m on Low) from the cube's sphere
	// at their size, instead of being tested and drawn from anywhere in town.
	LyudDraw::Apply(C, LyudDraw::InteriorCm(LyudDraw::RadiusCm(Cube, (float)SizeCm.GetMax() / 100.f)));
	C->RegisterComponent();
	Props.Add(C);
	return C;
}

bool ALyudStationHall::Clear(const FVector& Floor, float Radius) const
{
	// room for somebody standing here: nothing of the hall in the way (its cores, walls), floor under the feet
	UWorld* World = GetWorld();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HallFrontClear), false, this);
	for (ANpcBody* B : Bodies)
	{
		Q.AddIgnoredActor(B);
	}
	if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		Q.AddIgnoredActor(Pawn);
	}
	if (World->OverlapAnyTestByChannel(Floor + FVector(0, 0, 100.f), FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeCapsule(Radius, 80.f), Q))
	{
		return false;
	}
	FHitResult H;
	return World->LineTraceSingleByChannel(H, Floor + FVector(0, 0, 40.f), Floor - FVector(0, 0, 60.f), ECC_WorldStatic, Q);
}

void ALyudStationHall::BuildLine()
{
	// the counter's line: the counter place first, then spots behind it, one way that is clear of the furniture and of the
	// hall's other places (away from the counter, or along it)
	LineSlots.Reset();
	int32 Front = -1;
	for (int32 I = 0; I < Slots.Num() && Front < 0; I++)
	{
		Front = Slots[I].Kind == 2 ? I : -1;
	}
	if (Front < 0)
	{
		return;
	}
	Slots[Front].Line = 0;
	LineSlots.Add(Front);
	const FVector Customer = Slots[Front].At;
	FVector Away = Customer - CounterAt;
	Away.Z = 0.f;
	if (CounterAt.IsZero() || Away.Size() < 10.f)
	{
		Away = -FRotator(0.f, Slots[Front].Yaw, 0.f).Vector();
	}
	Away = Away.GetSafeNormal2D();
	const FVector Side = FRotator(0.f, Slots[Front].Yaw + 90.f, 0.f).Vector();
	const FVector Ways[] = { Away, Side, -Side, (Away + Side).GetSafeNormal2D(), (Away - Side).GetSafeNormal2D() };
	auto FarFromPlaces = [&](const FVector& P)
	{
		for (int32 I = 0; I < Slots.Num(); I++)
		{
			if (I != Front && FVector::Dist2D(Slots[I].At, P) < 60.f)
			{
				return false;
			}
		}
		for (const FPerson& S : StaffPlan)
		{
			if (FVector::Dist2D(S.At, P) < 70.f)
			{
				return false;
			}
		}
		return true;
	};
	int32 BestWay = -1, BestCount = 0;
	for (int32 W = 0; W < (int32)UE_ARRAY_COUNT(Ways); W++)
	{
		int32 N = 0;
		while (N < LyudHallFront::LineMax)
		{
			const FVector P = Customer + Ways[W] * LyudHallFront::LineGap * (N + 1);
			if (!FarFromPlaces(P) || !Clear(P, 28.f) || (Nav && Nav->Clearance(LyudHallWalkUE::HallLocal(Frame, P)) < 28.f))
			{
				break;
			}
			N++;
		}
		if (N > BestCount)
		{
			BestCount = N;
			BestWay = W;
		}
	}
	for (int32 N = 0; N < BestCount; N++)
	{
		FSlot S;
		S.At = Customer + Ways[BestWay] * LyudHallFront::LineGap * (N + 1);
		S.Yaw = (-Ways[BestWay]).Rotation().Yaw;
		S.Kind = 8;
		S.Line = N + 1;
		LineSlots.Add(Slots.Add(S));
	}
}

void ALyudStationHall::BuildFrontDoor()
{
	bFrontBuilt = true;
	CounterKey = FString::Printf(TEXT("hall:%d"), Station);
	BuildLine();
	const FPerson* Desk = nullptr;
	for (const FPerson& P : StaffPlan)
	{
		Desk = P.Role == TEXT("attendant") ? &P : Desk;
	}
	ULyudFrontDoor* FrontDoor = ULyudFrontDoor::Get(this);
	bFront = FrontDoor && FrontDoor->FrontStation() == Station;
	if (!Desk)
	{
		return;
	}
	const FRotator Facing(0.f, Desk->Yaw, 0.f);
	const FVector Fwd = Facing.Vector();
	const FVector Right = FRotator(0.f, Desk->Yaw + 90.f, 0.f).Vector();
	// the punch on the attendant's desk: on the desk's top where the cores have one, else at a desk's height
	{
		const FVector Over = Desk->At + Fwd * 55.f + Right * 45.f;
		float Top = Desk->At.Z + 95.f;
		FHitResult H;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HallPunch), false);
		if (GetWorld()->LineTraceSingleByChannel(H, Over + FVector(0, 0, 150.f), Over + FVector(0, 0, 40.f), ECC_WorldStatic, Q) &&
			H.ImpactPoint.Z - Desk->At.Z > 60.f && H.ImpactPoint.Z - Desk->At.Z < 130.f)
		{
			Top = H.ImpactPoint.Z;
		}
		PunchAt = FVector(Over.X, Over.Y, Top);
		PropBox(PunchAt + FVector(0, 0, 6.f), Facing, FVector(9.f, 13.f, 12.f), TEXT("#2E4A3A"), false);
		PropBox(PunchAt + FVector(0, 0, 13.f) + Fwd * 3.f, Facing + FRotator(-12.f, 0.f, 0.f), FVector(16.f, 2.5f, 2.5f), TEXT("#B4B4B0"), false);
		PropBox(PunchAt + FVector(0, 0, 0.6f) - Right * 14.f, Facing, FVector(6.f, 9.f, 1.2f), TEXT("#E8D9B0"), false);   // a card blank
	}
	if (!bFront)
	{
		return;
	}
	// the departures board over the desk, facing the hall
	if (const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this); Tr && Tr->GetNet())
	{
		const int32 SunLine = Tr->GetNet()->FindLine("sun");
		BoardAt = Desk->At + Fwd * 30.f + FVector(0, 0, 238.f);
		// a ULyudWidgetComponent: its 1200x560 render target (2.7 MB) goes back while the player is out of the hall
		Board = NewObject<ULyudWidgetComponent>(this, TEXT("FlapBoard"));
		Board->SetupAttachment(RootComponent);
		Board->SetMobility(EComponentMobility::Movable);
		Board->SetWidgetSpace(EWidgetSpace::World);
		Board->SetDrawSize(FVector2D(1200.f, 560.f));
		Board->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Board->SetBlendMode(EWidgetBlendMode::Opaque);
		Board->SetCastShadow(false);
		Board->bAffectDistanceFieldLighting = false;
		Board->RegisterComponent();
		Board->SetWorldLocationAndRotation(BoardAt, Facing);
		Board->SetWorldScale3D(FVector(0.12f));
		FlapBoard = SNew(SLyudFlapBoard).Station(Station).Line(SunLine);
		Board->SetSlateWidget(FlapBoard);
		Board->SetRedrawTime(1.f);
		Board->SetVisibility(false);
		// its frame and the two rods it hangs by
		PropBox(BoardAt - Fwd * 2.f, Facing, FVector(2.f, 150.f, 73.f), TEXT("#2A2A2C"), false);
		for (const float Y : { -60.f, 60.f })
		{
			PropBox(BoardAt - Fwd * 2.f + Right * Y + FVector(0, 0, 55.f), Facing, FVector(1.5f, 1.5f, 40.f), TEXT("#5A5A5E"), false);
		}
	}
	// the lost and found: a little rack beside the desk, where there is room for it
	const FVector Tries[] = { Right * 120.f, -Right * 120.f, Right * 160.f - Fwd * 20.f, -Right * 160.f - Fwd * 20.f, Fwd * 140.f + Right * 120.f };
	for (const FVector& T : Tries)
	{
		const FVector P = Desk->At + T;
		if (Clear(P, 40.f))
		{
			ShelfAt = P;
			break;
		}
	}
	if (ShelfAt.IsZero())
	{
		return;
	}
	if (Nav)
	{
		// the walkers keep off it (its back and sides: 34 x 92 cm)
		LyudHallWalk::FObstacle Rack;
		Rack.bBox = true;
		Rack.At = LyudHallWalkUE::HallLocal(Frame, ShelfAt - Fwd * 2.f);
		Rack.Yaw = Desk->Yaw - (float)Frame.Rotator().Yaw;
		Rack.HalfX = 19.f;
		Rack.HalfY = 48.f;
		Rack.Why = "lost and found";
		Nav->AddObstacle(Rack);
	}
	const TCHAR* Wood = TEXT("#6B4A2E");
	PropBox(ShelfAt - Fwd * 16.f + FVector(0, 0, 75.f), Facing, FVector(3.f, 92.f, 150.f), Wood, true);
	for (const float Y : { -45.f, 45.f })
	{
		PropBox(ShelfAt + Right * Y + FVector(0, 0, 75.f), Facing, FVector(34.f, 2.5f, 150.f), Wood, true);
	}
	for (const float Z : { 12.f, 72.f, 122.f })
	{
		PropBox(ShelfAt + FVector(0, 0, Z), Facing, FVector(32.f, 88.f, 2.5f), TEXT("#7A5636"), false);
	}
	// its card: «Бюро находок» is painted on the rack's top (a plain plate; the words are the prompt's)
	PropBox(ShelfAt - Fwd * 14.f + FVector(0, 0, 160.f), Facing, FVector(2.f, 70.f, 18.f), TEXT("#E8E0C8"), false);
	ShelfShown = -1;
}

bool ALyudStationHall::HeroHolds(const FVector& At) const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Pawn || !Pawn->IsA<AHeroCharacter>() || Pawn->IsHidden())
	{
		return false;
	}
	const FVector H = Pawn->GetActorLocation();
	return FVector::Dist2D(H, At) < 60.f && FMath::Abs(H.Z - At.Z) < 150.f;
}

int32 ALyudStationHall::PersonIndexAt(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return -1;
	}
	const int32 W = Slots[SlotIndex].Who;
	return People.IsValidIndex(W) && People[W].Body.IsValid() && People[W].Slot == SlotIndex ? W : -1;
}

void ALyudStationHall::LineState(TArray<int32>& Out) const
{
	Out.Reset();
	for (const int32 S : LineSlots)
	{
		const int32 W = PersonIndexAt(S);
		// one whose body is still to come holds their spot as the hero does (nobody steps into it or past it meanwhile)
		const int32 Coming = Slots[S].Who;
		const bool bComing = People.IsValidIndex(Coming) && People[Coming].bPending && People[Coming].Slot == S;
		Out.Add(W >= 0 ? W : (bComing || HeroHolds(Slots[S].At)) ? -2 : -1);
	}
}

FVector ALyudStationHall::WalkEnd(int32 K, float Scale) const
{
	// to a seat: up to where the sit-down clip stands (30 cm in front of the seat's point, ANpcBody::Drive), not through the
	// chair onto the seat; there the clip sits them down
	if (!Slots.IsValidIndex(K))
	{
		return FVector::ZeroVector;
	}
	const FSlot& S = Slots[K];
	return S.SeatHeight > 0.f ? S.At + FRotator(0.f, S.Yaw, 0.f).Vector() * (30.f * Scale) : S.At;
}

void ALyudStationHall::FillWalkBodies()
{
	// everyone in the hall as the walkers see them, in the hall's frame: the walkers where they are now, the others at
	// their places (a seated one's knees too), the hero. Nav's own scratch (reserved): nothing allocated per frame
	std::vector<LyudHallWalk::FBody>& Out = Nav->Scratch;
	Out.clear();
	for (FPerson& P : People)
	{
		P.WalkBody = -1;
		if (!P.Body.IsValid() || (int32)Out.size() >= LyudHallWalk::MaxBodies - 2)
		{
			continue;
		}
		LyudHallWalk::FBody B;
		const LyudHallWalk::FWalker* W = P.bWalking ? Nav->Walker(P.Walk) : nullptr;
		B.At = W ? W->Pos : LyudHallWalkUE::HallLocal(Frame, P.bWalking ? FMath::Lerp(P.WalkFrom, P.At, FMath::Clamp(P.WalkT, 0.f, 1.f)) : P.At);
		B.Vel = W ? W->Vel : LyudHallWalk::FV2();
		B.Walker = W ? P.Walk : -1;
		P.WalkBody = (int32)Out.size();
		Out.push_back(B);
		if (!P.bWalking && P.SeatHeight > 0.f)
		{
			LyudHallWalk::FBody Knee;
			Knee.At = LyudHallWalkUE::HallLocal(Frame, P.At + FRotator(0.f, P.Yaw, 0.f).Vector() * 30.f);
			Knee.Sep = LyudHallWalk::KneeSep;
			Knee.bKnee = true;
			Out.push_back(Knee);
		}
	}
	// the hero in the hall: kept off as anybody standing (he walks where he likes: only the walkers give way)
	if (const APawn* Hero = UGameplayStatics::GetPlayerPawn(GetWorld(), 0); Hero && !Hero->IsHidden() && (int32)Out.size() < LyudHallWalk::MaxBodies)
	{
		const FVector H = Hero->GetActorLocation();
		if (FVector::Dist2D(H, Middle) < 1500.f && FMath::Abs(H.Z - Middle.Z) < 300.f)
		{
			LyudHallWalk::FBody B;
			B.At = LyudHallWalkUE::HallLocal(Frame, H);
			Out.push_back(B);
		}
	}
}

bool ALyudStationHall::CanWalkTo(const FPerson& P, int32 K)
{
	if (!Nav || !Nav->IsBuilt() || CVarHallWalk.GetValueOnGameThread() == 0 || !Slots.IsValidIndex(K))
	{
		return true;
	}
	FillWalkBodies();
	const ANpcBody* B = P.Body.Get();
	const LyudHallWalk::FWalker* W = P.bWalking ? Nav->Walker(P.Walk) : nullptr;
	const LyudHallWalk::FV2 From = W ? W->Pos : LyudHallWalkUE::HallLocal(Frame, P.At);
	return Nav->CanReach(From, LyudHallWalkUE::HallLocal(Frame, WalkEnd(K, B ? B->GetBodyScale() : 1.f)), Nav->Scratch.data(), (int)Nav->Scratch.size(), P.WalkBody);
}

bool ALyudStationHall::WalkerNear(const FVector& At, float R) const
{
	for (const FPerson& P : People)
	{
		if (!P.bWalking || !P.Body.IsValid())
		{
			continue;
		}
		const LyudHallWalk::FWalker* W = Nav ? Nav->Walker(P.Walk) : nullptr;
		const FVector Now = W ? LyudHallWalkUE::HallWorld(Frame, W->Pos, 0.f) : FMath::Lerp(P.WalkFrom, P.At, FMath::Clamp(P.WalkT, 0.f, 1.f));
		if (FVector::Dist2D(Now, At) < R)
		{
			return true;
		}
	}
	return false;
}

void ALyudStationHall::StartWalk(FPerson& P, const FVector& To, float Yaw, uint8 Pose)
{
	// on the way already (one more step up the line): on from where they are
	const LyudHallWalk::FWalker* Was = P.bWalking && Nav ? Nav->Walker(P.Walk) : nullptr;
	const float WasLocalZ = (float)Frame.InverseTransformPosition(P.WalkFrom).Z;
	P.WalkFrom = Was ? LyudHallWalkUE::HallWorld(Frame, Was->Pos, WasLocalZ + ((float)Frame.InverseTransformPosition(P.At).Z - WasLocalZ) * FMath::Clamp(Was->Total > 1.f ? Was->Travelled / Was->Total : 1.f, 0.f, 1.f))
		: P.bWalking ? FMath::Lerp(P.WalkFrom, P.At, FMath::Clamp(P.WalkT, 0.f, 1.f)) : P.At;
	P.At = To;
	P.Yaw = Yaw;
	P.BaseYaw = Yaw;
	P.WalkPose = Pose;
	P.BasePose = Pose;
	P.WalkT = 0.f;
	P.bWalking = true;
	P.SeatHeight = 0.f;
	P.TalkLeft = 0.f;
	P.SitLeft = 0.f;
	P.StuckLeft = LyudHallWalk::FNav::StuckSeconds;
	// the walker (HallWalk.h): a route round the stairwell, the furniture and the people, then kept off everyone on the way
	if (Nav && Nav->IsBuilt() && CVarHallWalk.GetValueOnGameThread() != 0)
	{
		FillWalkBodies();
		const ANpcBody* B = P.Body.Get();
		const bool bSeat = Slots.IsValidIndex(P.Slot) && Slots[P.Slot].SeatHeight > 0.f;
		const LyudHallWalk::FV2 End = LyudHallWalkUE::HallLocal(Frame, bSeat ? WalkEnd(P.Slot, B ? B->GetBodyScale() : 1.f) : To);
		const LyudHallWalk::FV2 Seat = LyudHallWalkUE::HallLocal(Frame, To);
		const float LocalYaw = Yaw - (float)Frame.Rotator().Yaw;
		if (LyudHallWalk::FWalker* W = Nav->Walker(P.Walk))
		{
			W->Self = P.WalkBody;
			W->Pos = LyudHallWalkUE::HallLocal(Frame, P.WalkFrom);
			Nav->Retarget(P.Walk, End, Nav->Scratch.data(), (int)Nav->Scratch.size(), bSeat, Seat, LocalYaw);
		}
		else
		{
			P.Walk = Nav->StartWalk(LyudHallWalkUE::HallLocal(Frame, P.WalkFrom), End, P.WalkBody, Nav->Scratch.data(), (int)Nav->Scratch.size(), bSeat, Seat, LocalYaw);
		}
	}
	else
	{
		if (Nav)
		{
			Nav->EndWalk(P.Walk);
		}
		P.Walk = -1;
	}
}

void ALyudStationHall::TickWalks(float DeltaTime, const FVector& Cam, const FVector& Look)
{
	const bool bNav = Nav && Nav->IsBuilt();
	const bool bDebug = CVarHallWalkDebug.GetValueOnGameThread() != 0;
	if (bNav)
	{
		// the walkers of people gone (the churn, the station life) let go; the rest stepped in turn, each seeing where the
		// ones before it went this frame
		Nav->BeginMarks();
		for (const FPerson& P : People)
		{
			if (P.bWalking && P.Body.IsValid())
			{
				Nav->Mark(P.Walk);
			}
		}
		Nav->EndMarks();
		FillWalkBodies();
	}
	const FRotator FrameRot = Frame.Rotator();
	// one held-up walker's search for another place a frame (each is up to five routes, ~0.1-0.25 ms apiece): two stuck
	// on the same frame (usually face to face) take turns, a frame apart
	bool bStuckSearched = false;
	for (int32 I = 0; I < People.Num(); I++)
	{
		FPerson& P = People[I];
		ANpcBody* B = P.Body.Get();
		if (!P.bWalking || !B)
		{
			continue;
		}
		const bool bToSeat = Slots.IsValidIndex(P.Slot) && Slots[P.Slot].SeatHeight > 0.f;
		LyudHallWalk::FWalker* W = bNav ? Nav->Walker(P.Walk) : nullptr;
		if (W)
		{
			W->Self = P.WalkBody;
			const bool bThere = Nav->Step(P.Walk, Nav->Scratch.data(), (int)Nav->Scratch.size(), DeltaTime);
			if (!bThere)
			{
				// the floor's heights: from where they set off to the place, by the way gone
				const float Z0 = (float)Frame.InverseTransformPosition(P.WalkFrom).Z, Z1 = (float)Frame.InverseTransformPosition(P.At).Z;
				const float F = FMath::Clamp(W->Total > 1.f ? W->Travelled / W->Total : 1.f, 0.f, 1.f);
				const FVector Now = LyudHallWalkUE::HallWorld(Frame, W->Pos, Z0 + (Z1 - Z0) * F);
				const float Speed = FMath::Sqrt(W->Vel.X * W->Vel.X + W->Vel.Y * W->Vel.Y);
				DriveBody(P, B, Now, W->Yaw + (float)FrameRot.Yaw, Speed > 8.f ? EPersonPose::Walk : EPersonPose::Stand, Speed, 0.f, DeltaTime, false);
				if (bDebug)
				{
					FVector Prev = Now + FVector(0, 0, 5.f);
					for (int32 K = W->Next; K < W->NumPath; K++)
					{
						const FVector Q = LyudHallWalkUE::HallWorld(Frame, W->Path[K], Z1 + 5.f);
						DrawDebugLine(GetWorld(), Prev, Q, W->BlockedFor > 0.5f ? FColor::Red : FColor::Green, false, -1.f, 0, 2.f);
						Prev = Q;
					}
					DrawDebugCircle(GetWorld(), Now + FVector(0, 0, 3.f), LyudHallWalk::MinSep * 0.5f, 16, FColor::Yellow, false, -1.f, 0, 1.f, FVector(0, 1, 0), FVector(1, 0, 0), false);
				}
				// held up for good: another free place they can get to (the counter's line and its front excepted); none
				// for long, out to the platform when nobody sees (as the churn sends passengers)
				P.StuckLeft -= DeltaTime;
				if (!bStuckSearched && W->BlockedFor > LyudHallWalk::FNav::StuckSeconds && P.StuckLeft <= 0.f && P.Role == TEXT("passenger"))
				{
					P.StuckLeft = LyudHallWalk::FNav::StuckSeconds;
					const bool bInLine = Slots.IsValidIndex(P.Slot) && (Slots[P.Slot].Kind == 2 || Slots[P.Slot].Kind == 8);
					bStuckSearched = !bInLine;
					int32 Other = -1;
					for (int32 K = 0, Tries = 0; K < Slots.Num() && Other < 0 && !bInLine && Tries < 4; K++)
					{
						const FSlot& S = Slots[K];
						if (S.Who < 0 && S.Kind != 2 && S.Kind != 8)
						{
							Tries++;        // (a route looked for each: four at most, once in StuckSeconds)
							Other = CanWalkTo(P, K) ? K : -1;
						}
					}
					if (Other >= 0)
					{
						if (Slots.IsValidIndex(P.Slot) && Slots[P.Slot].Who == I)
						{
							Slots[P.Slot].Who = -1;
						}
						Slots[Other].Who = I;
						P.Slot = Other;
						const FSlot& S = Slots[Other];
						StartWalk(P, S.At, S.Yaw, (uint8)(S.Kind == 1 ? EPersonPose::Eat : S.SeatHeight > 0.f ? EPersonPose::Sit : EPersonPose::Stand));
					}
					else if (!bInLine && P.Run < 0 && W->BlockedFor > 2.f * LyudHallWalk::FNav::StuckSeconds)
					{
						const FVector D = Now + FVector(0, 0, 100.f) - Cam;
						if (FVector::DotProduct(D.GetSafeNormal(), Look) < 0.35f || D.Size() > 2500.f)
						{
							if (Slots.IsValidIndex(P.Slot) && Slots[P.Slot].Who == I)
							{
								Slots[P.Slot].Who = -1;
							}
							Nav->EndWalk(P.Walk);
							P.Walk = -1;
							P.bWalking = false;
							P.Body->Destroy();
							P.Body = nullptr;
							Unpresent(P);
						}
					}
				}
				continue;
			}
			Nav->EndWalk(P.Walk);
			P.Walk = -1;
		}
		else
		{
			// no floor for the walkers (or lyud.Transport.HallWalk 0): the old straight walk
			const FVector End = bToSeat ? WalkEnd(P.Slot, B->GetBodyScale()) : P.At;
			const float Len = FVector::Dist(P.WalkFrom, End);
			P.WalkT = Len < 1.f ? 1.f : P.WalkT + DeltaTime * LyudHallFront::WalkSpeed / Len;
			if (P.WalkT < 1.f)
			{
				const FVector Now = FMath::Lerp(P.WalkFrom, End, P.WalkT);
				DriveBody(P, B, Now, (P.At - P.WalkFrom).Rotation().Yaw, EPersonPose::Walk, LyudHallFront::WalkSpeed, 0.f, DeltaTime, false);
				continue;
			}
		}
		// there: the pose of the place (a seat: the sit-down clip from the point in front of it)
		P.bWalking = false;
		P.Pose = P.WalkPose;
		P.SeatHeight = Slots.IsValidIndex(P.Slot) ? Slots[P.Slot].SeatHeight : 0.f;
		P.SitLeft = bToSeat ? ANpcBody::SitSeconds : 0.f;
		DriveBody(P, B, P.At, P.Yaw, (EPersonPose)P.Pose, 0.f, P.SeatHeight, DeltaTime, false);
	}
}

void ALyudStationHall::StepLine(const FVector& Cam, const FVector& Look)
{
	if (LineSlots.Num() == 0)
	{
		return;
	}
	auto Unseen = [&](const FVector& P)
	{
		const FVector D = P + FVector(0, 0, 100.f) - Cam;
		return FVector::DotProduct(D.GetSafeNormal(), Look) < 0.35f || D.Size() > 2500.f;
	};
	// one step up a look: whoever has a free spot before them moves into it (never past the hero's spot)
	TArray<int32> State;
	LineState(State);
	std::vector<int> V(State.GetData(), State.GetData() + State.Num());
	int To = -1;
	const int From = LyudFrontDoor::StepUp(V, To);
	if (From >= 0 && To >= 0 && People.IsValidIndex(State[From]))
	{
		const int32 W = State[From];
		FPerson& P = People[W];
		Slots[LineSlots[From]].Who = -1;
		Slots[LineSlots[To]].Who = W;
		P.Slot = LineSlots[To];
		P.FrontSince = -1.0;
		StartWalk(P, Slots[P.Slot].At, Slots[P.Slot].Yaw, (uint8)EPersonPose::Stand);
	}
	// the front: the barista serves them in a minute or so, then they take their cup to a free table (or a standing place)
	const int32 W = PersonIndexAt(LineSlots[0]);
	if (W < 0 || People[W].bWalking || People[W].bServed || People[W].Role != TEXT("passenger"))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FPerson* Barista = nullptr;
	for (FPerson& S : People)
	{
		Barista = S.Role == TEXT("barista") && S.Body.IsValid() ? &S : Barista;
	}
	FPerson& P = People[W];
	const uint32 H = GetTypeHash(P.Model) ^ (uint32)(W * 2654435761u);
	if (P.FrontSince < 0.0)
	{
		P.FrontSince = Now;
		if (Barista)
		{
			Barista->TalkLeft = 4.f;
			Barista->Yaw = (P.At - Barista->At).Rotation().Yaw;
			Barista->Pose = (uint8)EPersonPose::Talk;
		}
		// a regular at the front: the barista knows what they'll have
		const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
		const LyudTransport::FStationLife* Life = Tr ? Tr->GetLife() : nullptr;
		if (Barista && Life && P.Run >= 0 && P.Run < (int32)Life->Today.size() && P.RunDay == Life->Day
			&& Life->Today[P.Run].Trip == P.RunTrip && Now >= NextUsualBark && FVector::Dist(Cam, P.At) < 1500.f)
		{
			const LyudTransport::FLifeTrip& T = Life->Trips[Life->Today[P.Run].Trip];
			if (Life->Riders[T.Rider].bRegular)
			{
				NextUsualBark = Now + 90.0;
				if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
				{
					Talk->SayLine(Barista->Body.Get(), FString::Printf(TEXT("line.frontdoor.usual_regular.%d"), 1 + (int32)(H % 3u)));
				}
			}
		}
		return;
	}
	if (Now - P.FrontSince < 45.0 + (double)(H % 40u))
	{
		return;
	}
	// the nearest free place, a table first, that can be got to now (round the furniture and the people: a chair between
	// two sitters facing a desk 60 cm off is not, tools/hallwalk); the first three tried
	int32 Best = -1;
	int32 Tried[3] = { -1, -1, -1 };
	for (int32 Try = 0; Try < 3 && Best < 0; Try++)
	{
		int32 Cand = -1;
		float BestD = 2000.f;
		for (int32 I = 0; I < Slots.Num(); I++)
		{
			const FSlot& S = Slots[I];
			if (S.Who >= 0 || S.Kind == 2 || S.Kind == 8 || S.Kind == 5 || S.Kind == 6 || I == Tried[0] || I == Tried[1])
			{
				continue;
			}
			const float D = FVector::Dist(S.At, P.At) * (S.Kind == 1 || S.Kind == 7 ? 0.6f : 1.f);   // a table first
			if (D < BestD)
			{
				BestD = D;
				Cand = I;
			}
		}
		if (Cand < 0)
		{
			break;
		}
		Tried[Try] = Cand;
		Best = CanWalkTo(P, Cand) ? Cand : -1;
	}
	if (Best < 0)
	{
		// nowhere to sit: out to the platform (when nobody sees them go)
		if (Unseen(P.At) && P.Run < 0)
		{
			P.Body->Destroy();
			P.Body = nullptr;
			Unpresent(P);
			Slots[LineSlots[0]].Who = -1;
		}
		return;
	}
	P.bServed = true;
	Slots[LineSlots[0]].Who = -1;
	Slots[Best].Who = W;
	P.Slot = Best;
	const FSlot& S = Slots[Best];
	StartWalk(P, S.At, S.Yaw, (uint8)(S.Kind == 1 ? EPersonPose::Eat : S.SeatHeight > 0.f ? EPersonPose::Sit : EPersonPose::Stand));
	if (Barista)
	{
		Barista->TalkLeft = 3.f;
		Barista->Pose = (uint8)EPersonPose::Talk;
	}
}

void ALyudStationHall::ShowShelf()
{
	ULyudFrontDoor* FrontDoor = ULyudFrontDoor::Get(this);
	if (!FrontDoor || ShelfAt.IsZero())
	{
		return;
	}
	TArray<FName> Items;
	FrontDoor->ShelfItems(Items);
	uint32 H = (uint32)Items.Num();
	for (const FName& N : Items)
	{
		H = HashCombineFast(H, GetTypeHash(N));
	}
	if ((int32)H == ShelfShown)
	{
		return;
	}
	ShelfShown = (int32)H;
	for (UStaticMeshComponent* C : ShelfThings)
	{
		if (C)
		{
			Props.Remove(C);
			C->DestroyComponent();
		}
	}
	ShelfThings.Reset();
	const FPerson* Desk = nullptr;
	for (const FPerson& P : StaffPlan)
	{
		Desk = P.Role == TEXT("attendant") ? &P : Desk;
	}
	const float DeskYaw = Desk ? Desk->Yaw : 0.f;
	const FVector Right = FRotator(0.f, DeskYaw + 90.f, 0.f).Vector();
	for (int32 I = 0; I < Items.Num() && I < 4; I++)
	{
		// two on the middle board, two on the top one, the long umbrella lying along it
		const FVector Sz = LyudHallFront::Size(Items[I]);
		const float Z = (I < 2 ? 72.f : 122.f) + 1.25f + Sz.Z * 0.5f;
		const FVector At = ShelfAt + Right * ((I % 2) ? 22.f : -20.f) + FVector(0, 0, Z);
		if (UStaticMeshComponent* C = PropBox(At, FRotator(0.f, DeskYaw + (float)(I * 17 % 23) - 11.f, 0.f), Sz, LyudHallFront::Paint(Items[I]), false))
		{
			ShelfThings.Add(C);
		}
	}
}

void ALyudStationHall::TickFront(float DeltaTime, const FVector& Cam, const FVector& Look)
{
	// the board: drawn while near, redrawn every frame while its letters turn, a clack when a row starts turning
	if (Board && FlapBoard.IsValid())
	{
		const bool bNear = FVector::Dist(Cam, BoardAt) < LyudHallFront::BoardNear;
		// every tick, near or not: while it stays hidden this is what frees its render target (ULyudWidgetComponent)
		ULyudWidgetComponent::Show(Board, bNear);
		if (bNear)
		{
			Board->SetRedrawTime(FlapBoard->IsFlipping() ? 0.f : 1.f);
			if (FlapBoard->Flips() > BoardFlips)
			{
				BoardFlips = FlapBoard->Flips();
				if (FVector::Dist(Cam, BoardAt) < LyudHallFront::ClackNear)
				{
					if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
					{
						Sound->PlayEffect(TEXT("board_flap"), BoardAt, 0.8f);
					}
				}
			}
		}
	}
	FrontClock -= DeltaTime;
	if (FrontClock > 0.f)
	{
		return;
	}
	FrontClock = 0.5f;
	if (bPeopleOn)
	{
		StepLine(Cam, Look);
	}
	if (bFront)
	{
		ShowShelf();
	}
}

FString ALyudStationHall::Report() const
{
	int32 Pass = 0, Staff = 0;
	for (const FPerson& P : People)
	{
		if (P.Body.IsValid())
		{
			(P.Role == TEXT("passenger") ? Pass : Staff)++;
		}
	}
	int32 Riders = 0;
	FString Who;
	for (const FPerson& P : People)
	{
		if (P.Body.IsValid() && (P.Run >= 0 || P.StaffIndex >= 0))
		{
			Riders += P.Run >= 0 ? 1 : 0;
			Who += FString::Printf(TEXT(" %s%s"), *P.Role.ToString().Left(1), P.Pid >= 0 ? TEXT("*") : TEXT(""));
		}
	}
	std::vector<int> Here;
	const ULyudTransportSubsystem* Tr = ULyudTransportSubsystem::Get(this);
	if (Tr && Tr->GetLife())
	{
		Tr->GetLife()->InHall(Station, Here);
	}
	TArray<int32> State;
	LineState(State);
	FString LineWords;
	for (const int32 W : State)
	{
		LineWords += W >= 0 ? TEXT("P") : W == -2 ? TEXT("H") : TEXT(".");
	}
	const FString FrontWords = FString::Printf(TEXT("; front door: %s, counter %s, line [%s], punch %s, board %s (%d flips), shelf %s"),
		bFront ? TEXT("yes") : TEXT("no"), CounterKey.IsEmpty() ? TEXT("-") : *CounterKey, *LineWords, PunchAt.IsZero() ? TEXT("no") : TEXT("yes"),
		Board ? TEXT("yes") : TEXT("no"), FlapBoard.IsValid() ? FlapBoard->Flips() : 0, ShelfAt.IsZero() ? TEXT("no") : TEXT("yes"));
	int32 Walking = 0;
	for (const FPerson& P : People)
	{
		Walking += P.bWalking && P.Body.IsValid() ? 1 : 0;
	}
	const FString WalkWords = Nav && Nav->IsBuilt()
		? FString::Printf(TEXT("; walkers: %d walking, %d routes (%d none), %d stepped aside, floor %d furniture"), Walking, (int32)Nav->PlansMade,
			(int32)Nav->PlansFailed, (int32)Nav->Asides, (int32)Nav->Layout().Obstacles.size())
		: FString::Printf(TEXT("; walkers: %d walking, no floor (straight walks)"), Walking);
	return FString::Printf(TEXT("hall %d %s: dressing %s, cores %s, %d lamps (%s), %d places, staff %d/%d, passengers %d (%d riders of the station life, %d in the hall by it, filler want %d)%s; open %s%s%s%s"),
		Station, *Style, Detail ? TEXT("yes") : TEXT("no"), Cores ? TEXT("yes") : TEXT("no"), Lights.Num(), bLightsOn ? TEXT("on") : TEXT("off"),
		Slots.Num(), Staff, StaffPlan.Num(), Pass, Riders, (int32)Here.size(), WantPassengers(), *Who, LifeOpen() ? TEXT("yes") : TEXT("no"),
		Tr && Tr->GetLife() ? *FString::Printf(TEXT(", %s"), UTF8_TO_TCHAR(Tr->GetLife()->Report(*Tr->GetNet()).c_str())) : TEXT(""), *FrontWords, *WalkWords);
}

static FAutoConsoleCommandWithWorldAndArgs GTransportHall(TEXT("Transport.Hall"),
	TEXT("Transport.Hall [station index]: the stations' halls v3 (dressing, lamps, staff, passengers)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		for (TActorIterator<ALyudStationHall> It(World); It; ++It)
		{
			if (Args.Num() == 0 || FCString::Atoi(*Args[0]) == It->Station)
			{
				UE_LOG(LogTemp, Display, TEXT("TRANSPORTTEST %s"), *It->Report());
			}
		}
	}));

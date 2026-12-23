// The cable-car metro in the game (LyudTransport.h): the network running, the cabins and the people on it, the
// player's calls, rides and announcements.
#include "Transport/LyudTransport.h"
#include "LyudStr.h"

#include "NpcDialogue.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "RideFeelModel.h"

#include "Audio/LyudSoundscape.h"
#include "Books/LyudBooks.h"
#include "Photo/LyudPhoto.h"
#include "CablewaySim.h"
#include "StationLife.h"
#include "../Audio/SoundscapePlaces.h"
#include "Festival/LyudFestival.h"
#include "Plants/GameCalendar.h"
#include "Weather/LyudWeather.h"
#include "World/LyudPrefetch.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "UI/LyudWidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/PeopleLife.h"
#include "People/TownTalk.h"
#include "../People/PeopleSim.h"
#include "SLyudTransitWidgets.h"
#include "Transport/LyudCableway.h"
#include "Doors/LyudDoor.h"
#include "TransportStd.h"
#include "UI/LyudGameScreen.h"
#include "Weather/LyudWind.h"

namespace LT = LyudTransport;

static TAutoConsoleVariable<int32> CVarTransport(TEXT("lyud.Transport"), 1,
	TEXT("The cable-car metro (ULyudTransportSubsystem): 1 on in Lvl_Scene01, 0 off; 2 also in any other game level (tests)."));
static TAutoConsoleVariable<float> CVarTransportSpeedup(TEXT("lyud.Transport.Speedup"), 1.f,
	TEXT("Runs the cable car's simulation this many times faster (tests)."));

namespace
{
	const float PanelReach = 220.f;

	FLinearColor TransportLineColor(const LT::FLine& L)
	{
		return FLinearColor(FColor::FromHex(LyudStr::Str(L.Color)));
	}

	ULyudTransportSubsystem* ForConsole()
	{
		for (const FWorldContext& C : GEngine->GetWorldContexts())
		{
			if (C.World() && (C.WorldType == EWorldType::Game || C.WorldType == EWorldType::PIE))
			{
				if (ULyudTransportSubsystem* T = C.World()->GetSubsystem<ULyudTransportSubsystem>())
				{
					return T;
				}
			}
		}
		return nullptr;
	}

	FAutoConsoleCommand TransportCmdReport(TEXT("Transport.Report"), TEXT("Prints every cabin of the cable car and the trips."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (ULyudTransportSubsystem* T = ForConsole())
			{
				UE_LOG(LogTemp, Display, TEXT("Transport:\n%s"), *T->Report());
			}
		}));
	FAutoConsoleCommand CmdRide(TEXT("Transport.Ride"), TEXT("Transport.Ride <from> <to>: puts the player on the platform of station <from> and calls a cabin to <to>."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (ULyudTransportSubsystem* T = ForConsole(); T && Args.Num() >= 2)
			{
				T->TestRide(FName(*Args[0]), FName(*Args[1]));
			}
		}));
	FAutoConsoleCommand CmdGoto(TEXT("Transport.Goto"), TEXT("Transport.Goto <station> [vestibule|gallery|platform|outside]: puts the player there (tests, looking round)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			ULyudTransportSubsystem* T = ForConsole();
			APlayerController* PC = T && T->GetWorld() ? T->GetWorld()->GetFirstPlayerController() : nullptr;
			if (!T || !PC || !PC->GetPawn() || !Args.Num() || !T->GetCableway())
			{
				return;
			}
			const int32 S = T->FindStation(FName(*Args[0]));
			if (!T->GetCableway()->Built.IsValidIndex(S))
			{
				return;
			}
			const FLyudBuiltStation& B = T->GetCableway()->Built[S];
			const FString Where = Args.Num() > 1 ? Args[1] : TEXT("vestibule");
			// "vestibule": 6 m into the vestibule from its connector, facing the gallery; "gallery": its middle facing the
			// tower; "outside": by the street entrance looking in; "platform": by the call panel
			FTransform At = B.Room.GetLocation().IsZero() ? FTransform(FRotator(0.f, 0.f, 0.f), FVector(-600.f, 0.f, 100.f)) * B.Connector : B.Room;
			if (Where == TEXT("gallery"))
			{
				At = FTransform(FRotator::ZeroRotator, FVector(-120.f, 0.f, 100.f)) * B.Vestibule;
			}
			else if (Where == TEXT("outside"))
			{
				// 9 m out of the street entrance along its way out, looking back at the vestibule's room
				const FVector Out = B.EntranceOut.IsNearlyZero() ? (B.Entrance - B.Connector.GetLocation()).GetSafeNormal2D() : B.EntranceOut;
				const FVector Eye = B.Entrance + Out * 900.f + FVector(0, 0, 170.f);
				const FVector Look = (B.Room.GetLocation().IsZero() ? B.Entrance : B.Room.GetLocation()) - Eye;
				At = FTransform(FRotator(FMath::Clamp(Look.Rotation().Pitch, -15.f, 10.f), Look.Rotation().Yaw, 0.f), Eye);
			}
			else if (Where == TEXT("platform") && B.Panels.Num())
			{
				At = FTransform(FRotator(0.f, 180.f, 0.f), FVector(-250.f, 0.f, 100.f)) * B.Panels.Last();
			}
			else
			{
				T->GetCableway()->View(S, Where, At);
			}
			PC->GetPawn()->SetActorLocation(At.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(At.Rotator());
		}));
	FAutoConsoleCommand CmdProbe(TEXT("Transport.Probe"), TEXT("Transport.Probe [station]: traces down at the stations' landings, platforms, galleries (STATIONPROBE lines)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			ULyudTransportSubsystem* T = ForConsole();
			if (!T || !T->GetCableway())
			{
				return;
			}
			int32 Fails = 0;
			for (int32 S = 0; S < T->GetCableway()->Built.Num(); S++)
			{
				if (!Args.Num() || T->FindStation(FName(*Args[0])) == S)
				{
					Fails += T->GetCableway()->Probe(S);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("STATIONPROBE done, %d fails"), Fails);
		}));
	FAutoConsoleCommand CmdCall(TEXT("Transport.Call"), TEXT("Transport.Call <from> <to> [who]: a trip for a person id (default 900) without a body."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			ULyudTransportSubsystem* T = ForConsole();
			if (T && T->GetNet() && Args.Num() >= 2)
			{
				const int32 A = T->FindStation(FName(*Args[0])), B = T->FindStation(FName(*Args[1]));
				const int32 Who = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 900;
				UE_LOG(LogTemp, Display, TEXT("Transport.Call %s -> %s: rider %d"), *Args[0], *Args[1], T->GetNet()->Travel(Who, A, B));
			}
		}));
	FAutoConsoleCommand CmdSit(TEXT("Transport.Sit"), TEXT("Transport.Sit [seat|up]: the player in a cabin sits on a seat (the nearest free one), or stands up."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			ULyudTransportSubsystem* T = ForConsole();
			if (!T || T->PlayerCabin() < 0)
			{
				return;
			}
			if (Args.Num() && Args[0] == TEXT("up"))
			{
				T->StandUp();
			}
			else
			{
				T->SitDown(T->PlayerCabin(), Args.Num() ? FCString::Atoi(*Args[0]) : 0);
			}
		}));
	FAutoConsoleCommand CmdDiagram(TEXT("Transport.Diagram"), TEXT("Transport.Diagram [station|close]: opens the route diagram (from a station: to pick where to go), or closes it."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (ULyudTransportSubsystem* T = ForConsole())
			{
				if (Args.Num() && Args[0] == TEXT("close"))
				{
					T->CloseDiagram();
				}
				else
				{
					T->OpenDiagram(Args.Num() ? T->FindStation(FName(*Args[0])) : -1);
				}
			}
		}));
}

ULyudTransportSubsystem::ULyudTransportSubsystem() = default;
ULyudTransportSubsystem::~ULyudTransportSubsystem() = default;

ULyudTransportSubsystem* ULyudTransportSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudTransportSubsystem>() : nullptr;
}

bool ULyudTransportSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && !LyudWorld::IsFrontEnd(World) && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudTransportSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudTransportSubsystem, STATGROUP_Tickables);
}

void ULyudTransportSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const int32 Mode = CVarTransport.GetValueOnGameThread();
	const bool bScene = InWorld.GetMapName().Contains(TEXT("Lvl_Scene01"));
	if (Mode == 0 || (!bScene && Mode < 2))
	{
		return;
	}
	Start(InWorld);
}

bool ULyudTransportSubsystem::Start(UWorld& World)
{
	FString Text;
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Transport/network_built.json"));
#if WITH_EDITOR
	// network_built.json is made per checkout from its terrain (not committed): make it now if this one has none
	if (!FPaths::FileExists(Path))
	{
		const FString Script = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../../tools/transport.py")));
		int32 Code = -1;
		FString Out, Err;
		FPlatformProcess::ExecProcess(TEXT("/usr/bin/python3"), *FString::Printf(TEXT("\"%s\""), *Script), &Code, &Out, &Err);
		UE_LOG(LogTemp, Warning, TEXT("Transport: no network_built.json in this checkout: ran tools/transport.py (exit %d)%s%s"), Code,
			Err.IsEmpty() ? TEXT("") : TEXT(": "), *Err.Left(400));
	}
#endif
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogTemp, Error, TEXT("Transport: OFF: no %s. Run python3 tools/transport.py (build_scene01.sh does) and play again."), *Path);
		return false;
	}
	TPimplPtr<LT::FNetwork> N = MakePimpl<LT::FNetwork>();
	if (!N->Load(TCHAR_TO_UTF8(*Text)))
	{
		UE_LOG(LogTemp, Error, TEXT("Transport: OFF: %s"), UTF8_TO_TCHAR(N->LastError.c_str()));
		return false;
	}
	// finished trips' slots are reused (HandleEvents releases them once handled), or Riders grows all session
	N->bReuseRiders = true;
	Net = MoveTemp(N);
	LyudTransit::SetActive(this);
	// a level built before the network had world_mesh's placeholder cable car: hide it
	for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
	{
		const UStaticMesh* M = It->GetStaticMeshComponent() ? It->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
		if (M && M->GetName().Contains(TEXT("World_CableCar")))
		{
			It->SetActorHiddenInGame(true);
			It->SetActorEnableCollision(false);
		}
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Cableway = World.SpawnActor<ALyudCableway>(ALyudCableway::StaticClass(), FTransform::Identity, SP);
	Cableway->Build(this, *Net);
	for (int32 I = 0; I < SimNum(Net->Cabins); I++)
	{
		const LT::FCabin& C = Net->Cabins[I];
		ALyudCabin* A = World.SpawnActor<ALyudCabin>(ALyudCabin::StaticClass(), FTransform::Identity, SP);
		A->Setup(Cableway, I, C.Number, LyudText::Get(LyudStr::Str(C.Name)), TransportLineColor(Net->Lines[C.Line]));
		Cabins.Add(A);
	}
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(&World))
	{
		Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame* Save) { SaveRiderAshore(Save); });
	}
	StartLife();
	Tick(0.f);
	UE_LOG(LogTemp, Display, TEXT("Transport: %d stations, %d lines, %d cabins\n%s"), SimNum(Net->Stations), SimNum(Net->Lines), SimNum(Net->Cabins), *Report());
	return true;
}

void ULyudTransportSubsystem::SaveRiderAshore(ULyudSaveGame* Save)
{
	// The cabins are not saved (a loaded game starts them at their stands), so a hero saved aboard was put back in the
	// air where the cabin had been and fell off the rope. He is saved on the platform his cabin stands at or goes to next.
	// (The one hook that moves him: the save holds a player whatever pawn he plays now, a bird flown from the cabin too.)
	if (!Save || !Save->bHasPlayer || !Net || !Cableway || RidingCabin < 0 || RidingCabin >= SimNum(Net->Cabins))
	{
		return;
	}
	const LT::FCabin& C = Net->Cabins[RidingCabin];
	if (!SimValid(Net->Lines, C.Line))
	{
		return;
	}
	const LT::FLine& L = Net->Lines[C.Line];
	int32 Station = SimValid(L.Stops, C.AtStop) ? L.Stops[C.AtStop].Station : Net->NextStation(RidingCabin);
	if (Station < 0)
	{
		// going nowhere in particular: the next stop along the rope
		float Best = 1e30f;
		for (const LT::FStop& Sp : L.Stops)
		{
			const float D = L.Ahead(C.S, Sp.S);
			if (D < Best)
			{
				Best = D;
				Station = Sp.Station;
			}
		}
	}
	if (!Cableway->Built.IsValidIndex(Station) || Cableway->Built[Station].DeckLines.Find(C.Line) == INDEX_NONE)
	{
		return;
	}
	const FTransform Spot = Cableway->WaitSpot(Station, C.Line, 0);
	if (Spot.GetLocation().IsNearlyZero())
	{
		return;     // the station not built
	}
	Save->PlayerTransform = FTransform(Spot.GetRotation(), Spot.GetLocation() + FVector(0.f, 0.f, 100.f));
	Save->ControlRotation = Spot.Rotator();
}

void ULyudTransportSubsystem::Deinitialize()
{
	CloseDiagram();
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		// the save subsystem outlives the level: no hook into a network that is gone
		Saves->OnBeforeSave.RemoveAll(this);
	}
	if (LyudTransit::Active() == this)
	{
		LyudTransit::SetActive(nullptr);
	}
	if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this); People && People->GetSim())
	{
		People->GetSim()->RideHook = nullptr;
	}
	for (const TPair<int32, TWeakObjectPtr<AActor>>& B : LifeBodies)
	{
		if (AActor* A = B.Value.Get())
		{
			A->Destroy();
		}
	}
	LifeBodies.Reset();
	LifeNoBody.Reset();
	PresentCount.Reset();
	Life.Reset();
	Net.Reset();
	Super::Deinitialize();
}

FVector ULyudTransportSubsystem::MapToWorld(float X, float Y, float Z) const
{
	const float Face = Net ? Net->PortalFaceY : 790.f;
	return FVector(X * 100.f, Face + Y * 100.f, Z * 100.f);
}

FVector2D ULyudTransportSubsystem::WorldToMap(const FVector& P) const
{
	const float Face = Net ? Net->PortalFaceY : 790.f;
	return FVector2D(P.X / 100.0, (P.Y - Face) / 100.0);
}

// --- queries -----------------------------------------------------------------------------------------------

int32 ULyudTransportSubsystem::FindStation(FName Id) const
{
	return Net ? Net->FindStation(TCHAR_TO_UTF8(*Id.ToString())) : -1;
}

FText ULyudTransportSubsystem::StationName(int32 Station) const
{
	return Net && SimValid(Net->Stations, Station) ? LyudText::Get(LyudStr::Str(Net->Stations[Station].Name)) : FText::GetEmpty();
}

TArray<FLyudTransitStation> ULyudTransportSubsystem::GetStations() const
{
	TArray<FLyudTransitStation> Out;
	if (!Net)
	{
		return Out;
	}
	for (int32 S = 0; S < SimNum(Net->Stations); S++)
	{
		const LT::FStation& St = Net->Stations[S];
		FLyudTransitStation& O = Out.AddDefaulted_GetRef();
		O.Id = FName(LyudStr::Str(St.Id));
		O.NameKey = LyudStr::Str(St.Name);
		O.MapAt = FVector2D(St.X, St.Y);
		O.Schema = FVector2D(St.SchemaX, St.SchemaY);
		for (const LT::FLevel& Lv : St.Levels)
		{
			O.Lines.Add(FName(LyudStr::Str(Net->Lines[Lv.Line].Id)));
		}
		O.Entrance = Cableway && Cableway->Built.IsValidIndex(S) ? Cableway->Built[S].Entrance : MapToWorld(St.CoreX, St.CoreY, St.CoreGround);
	}
	return Out;
}

TArray<FLyudTransitLine> ULyudTransportSubsystem::GetLines() const
{
	TArray<FLyudTransitLine> Out;
	if (!Net)
	{
		return Out;
	}
	for (const LT::FLine& L : Net->Lines)
	{
		FLyudTransitLine& O = Out.AddDefaulted_GetRef();
		O.Id = FName(LyudStr::Str(L.Id));
		O.NameKey = LyudStr::Str(L.Name);
		O.Number = L.Number;
		O.Color = TransportLineColor(L);
		O.Depot = L.Depot;
		for (int32 S : L.Stations)
		{
			O.Stations.Add(S);
		}
		// the way out only (the first half of the loop, up to the turn at the last station)
		const float Half = L.Stops.empty() ? L.Length : L.Length * 0.5f;
		for (int32 I = 0; I < SimNum(L.Loop); I++)
		{
			if (L.LoopS[I] > Half + 30.f)
			{
				break;
			}
			if (I % 3 == 0)
			{
				O.Path.Add(FVector2D(L.Loop[I].X, L.Loop[I].Y));
			}
		}
	}
	return Out;
}

TArray<FLyudTransitCabin> ULyudTransportSubsystem::GetCabins() const
{
	TArray<FLyudTransitCabin> Out;
	if (!Net)
	{
		return Out;
	}
	for (int32 I = 0; I < SimNum(Net->Cabins); I++)
	{
		const LT::FCabin& C = Net->Cabins[I];
		FLyudTransitCabin& O = Out.AddDefaulted_GetRef();
		O.Id = FName(LyudStr::Str(C.Id));
		O.Number = C.Number;
		O.NameKey = LyudStr::Str(C.Name);
		O.Line = C.Line;
		const LT::V3 P = Net->CabinAt(I);
		O.MapAt = FVector2D(P.X, P.Y);
		O.State = FName(LT::CabinStateName(C.State));
		O.Riders = SimNum(C.Riders);
		O.NextStation = Net->NextStation(I);
		O.Destination = Net->Destination(I);
	}
	return Out;
}

void ULyudTransportSubsystem::CabinMapDots(TArray<FVector2D>& Out) const
{
	Out.Reset();
	if (!Net)
	{
		return;
	}
	for (int32 I = 0; I < SimNum(Net->Cabins); I++)
	{
		const LT::FCabin& C = Net->Cabins[I];
		if (C.State == LT::ECabinState::Depot || C.Line < 0 || C.Line >= SimNum(Net->Lines))
		{
			continue;
		}
		const LT::V3 P = Net->CabinAt(I);
		Out.Add(FVector2D(P.X, P.Y));
	}
}

bool ULyudTransportSubsystem::CallCabin(int32 From, int32 To)
{
	if (!Net)
	{
		return false;
	}
	// picked from inside the cabin standing here ("where to"): the trip he rides on (made as he walked in, to the next
	// station) is changed for this one; Travel alone refused it (already aboard) and the pick did nothing
	if (RidingCabin >= 0 && RidingCabin < SimNum(Net->Cabins))
	{
		const LT::FCabin& C = Net->Cabins[RidingCabin];
		const LT::FLine& L = Net->Lines[C.Line];
		if (C.AtStop >= 0 && C.AtStop < (int32)L.Stops.size() && C.State != LT::ECabinState::Moving && L.Stops[C.AtStop].Station == From
			&& To >= 0 && To != From)
		{
			const int32 Cabin = RidingCabin;
			Net->PlayerAlight(Cabin);
			const bool bOnLine = std::find(L.Stations.begin(), L.Stations.end(), To) != L.Stations.end();
			int32 R = -1;
			if (bOnLine)
			{
				R = Net->PlayerBoard(Cabin, To);
			}
			else
			{
				// a change on the way: the trip from here, and aboard this cabin if its first leg is this line (else he
				// gets out and waits on the other line's platform)
				R = Net->Travel(LT::PlayerId, From, To);
				if (R >= 0 && Net->Riders[R].Legs[Net->Riders[R].LegI].Line == C.Line)
				{
					R = Net->PlayerBoard(Cabin, To);
				}
			}
			// the seat he sits on stays his
			if (SimValid(Net->Riders, R) && SeatedCabin == Cabin && Net->Riders[R].Cabin == Cabin && Net->Riders[R].State == LT::ERiderState::Riding)
			{
				Net->Riders[R].Seat = SeatedK;
			}
			UE_LOG(LogTemp, Display, TEXT("Transport: the player aboard changes the trip to %s (rider %d)"), *StationName(To).ToString(), R);
			return R >= 0;
		}
	}
	const int32 R = Net->Travel(LT::PlayerId, From, To);
	UE_LOG(LogTemp, Display, TEXT("Transport: the player calls a cabin %s -> %s (rider %d)"), *StationName(From).ToString(), *StationName(To).ToString(), R);
	return R >= 0;
}

void ULyudTransportSubsystem::CallHeard()
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Sound || !Pawn)
	{
		return;
	}
	// the panel he pressed (still by it: a map opened from the club's board or aboard has none) takes the call with its ding;
	// a trip changed from inside the cabin is a click of the cabin's own panel
	const bool bPanel = !CallPanelAt.IsZero() && FVector::Dist(CallPanelAt, Pawn->GetActorLocation()) < 400.f;
	const FVector At = bPanel ? CallPanelAt : Pawn->GetPawnViewLocation() + Pawn->GetActorForwardVector() * 60.f - FVector(0.f, 0.f, 40.f);
	Sound->PlayEffect(bPanel ? TEXT("lift_ding") : TEXT("sail_block_click"), At, bPanel ? 0.35f : 0.3f);
}

float ULyudTransportSubsystem::WaitAt(int32 Station, int32 Line, bool& bCalled) const
{
	bCalled = false;
	return Net ? Net->Eta(Station, Line, -1, bCalled) : -1.f;
}

int32 ULyudTransportSubsystem::PlayerStation() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	return Pawn && Cableway ? Cableway->StationAt(Pawn->GetActorLocation()) : -1;
}

bool ULyudTransportSubsystem::PlayerTrip(int32& From, int32& To) const
{
	From = To = -1;
	const int32 R = Net ? Net->FindRider(LT::PlayerId) : -1;
	if (R < 0)
	{
		return false;
	}
	const LT::FRider& Rd = Net->Riders[R];
	From = Rd.Legs.front().From;
	To = Rd.Legs.back().To;
	return true;
}

FString ULyudTransportSubsystem::Report() const
{
	return Net ? FString(UTF8_TO_TCHAR(Net->Report().c_str())) : FString(TEXT("off"));
}

// --- the diagram -------------------------------------------------------------------------------------------

void ULyudTransportSubsystem::OpenDiagram(int32 FromStation, const FText& Caption)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || !Net)
	{
		return;
	}
	CloseDiagram();
	ScreenStation = FromStation;
	Screen = SNew(SLyudTransitScreen).From(FromStation).Caption(Caption);
	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), 86);
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
	{
		UI->Lock(true);
		UI->SetPrompt(this, FText::GetEmpty());
		// a page up: E under it is not the town's (a ticket box, a door, a shop behind the map)
		UI->SetExternalScreen(this);
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetKeyboardFocus(Screen);
	}
}

void ULyudTransportSubsystem::CloseDiagram()
{
	if (!Screen.IsValid())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
		}
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
		{
			UI->SetExternalScreen(nullptr);
			UI->Lock(false);
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
	}
	Screen.Reset();
	PromptCooldown = 0.3f;
}

// --- people ------------------------------------------------------------------------------------------------

bool ULyudTransportSubsystem::BeginRide(int32 Person, const FVector& From, const FVector& To)
{
	if (!Net)
	{
		return false;
	}
	auto Nearest = [this](const FVector& P)
	{
		const FVector2D M = WorldToMap(P);
		int32 Best = -1;
		float BestD = 120.f;     // metres: the people's map has the stations' doors near their old spots
		for (int32 S = 0; S < SimNum(Net->Stations); S++)
		{
			const float D = FVector2D::Distance(M, FVector2D(Net->Stations[S].X, Net->Stations[S].Y));
			if (D < BestD)
			{
				BestD = D;
				Best = S;
			}
		}
		return Best;
	};
	const int32 A = Nearest(From), B = Nearest(To);
	if (A < 0 || B < 0 || A == B)
	{
		return false;
	}
	const int32 R = Net->Travel(Person, A, B);
	if (R < 0)
	{
		return false;
	}
	PeopleRides.Add(Person, R);
	UE_LOG(LogTemp, Display, TEXT("Transport: person %d rides %s -> %s (rider %d)"), Person, *StationName(A).ToString(), *StationName(B).ToString(), R);
	return true;
}

bool ULyudTransportSubsystem::RiderPose(int32 Person, FVector& Location, float& Yaw, bool& bSeated) const
{
	const int32* R = PeopleRides.Find(Person);
	if (!R || !Net || !SimValid(Net->Riders, *R) || !Cableway)
	{
		return false;
	}
	const LT::FRider& Rd = Net->Riders[*R];
	if (Rd.State == LT::ERiderState::Riding && Cabins.IsValidIndex(Rd.Cabin) && Cabins[Rd.Cabin])
	{
		const FTransform T = Cabins[Rd.Cabin]->Seat(Rd.Seat % 4);
		Location = T.GetLocation();
		Yaw = T.Rotator().Yaw;
		bSeated = true;
		return true;
	}
	if (Rd.State == LT::ERiderState::Waiting)
	{
		const LT::FLeg& G = Rd.Legs[Rd.LegI];
		// a spot of their own on the platform: the town's riders waiting there for this line take theirs in the order of their
		// rider numbers, each its own spot of eight (the number's own if free, else the next free one). By the number mod 6
		// alone two of them six numbers apart stood on one spot, one inside the other, for the whole wait. Only a collision
		// moves anybody: the rest keep their own spot as others come and go. Worked out once a frame for every waiter
		// (WaitSpotsFrame): asked per rider it rescanned all the rides once per earlier waiter, every frame
		if (WaitSpotsFrame != GFrameCounter)
		{
			WaitSpotsFrame = GFrameCounter;
			WaitOrder.Reset();
			for (const TPair<int32, int32>& Ride : PeopleRides)
			{
				if (!SimValid(Net->Riders, Ride.Value))
				{
					continue;
				}
				const LT::FRider& Waiter = Net->Riders[Ride.Value];
				if (Waiter.State == LT::ERiderState::Waiting && SimValid(Waiter.Legs, Waiter.LegI))
				{
					WaitOrder.Add(Ride.Value);
				}
			}
			WaitOrder.Sort();
			WaitSpotOf.Reset();
			// (a handful of lines and stations: the spots taken per line and station, kept beside the order)
			WaitTaken.Reset();
			for (const int32 RiderIndex : WaitOrder)
			{
				const LT::FLeg& Leg = Net->Riders[RiderIndex].Legs[Net->Riders[RiderIndex].LegI];
				const int64 LineKey = ((int64)Leg.From << 32) | (uint32)Leg.Line;
				uint32& Taken = WaitTaken.FindOrAdd(LineKey);
				int32 Spot = RiderIndex % 8;
				for (int32 Tries = 0; Tries < 8 && (Taken & (1u << Spot)); Tries++)
				{
					Spot = (Spot + 1) % 8;
				}
				Taken |= 1u << Spot;
				WaitSpotOf.Add(RiderIndex, Spot);
			}
		}
		const int32* Found = WaitSpotOf.Find(*R);
		const int32 MySpot = Found ? *Found : *R % 8;
		const FTransform T = Cableway->WaitSpot(G.From, G.Line, MySpot);
		Location = T.GetLocation();
		Yaw = T.Rotator().Yaw;
		bSeated = false;
		return true;
	}
	return false;
}

// --- the stations' day (docs/transport.md "Station life") ------------------------------------------------------

void ULyudTransportSubsystem::StartLife()
{
	FString Text;
	if (!Net || !FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Transport/station_life.json"))))
	{
		return;
	}
	TPimplPtr<LT::FStationLife> L = MakePimpl<LT::FStationLife>();
	if (!L->Load(TCHAR_TO_UTF8(*Text), *Net))
	{
		UE_LOG(LogTemp, Warning, TEXT("Transport: station_life.json: %s"), UTF8_TO_TCHAR(L->LastError.c_str()));
		return;
	}
	Life = MoveTemp(L);
	UE_LOG(LogTemp, Display, TEXT("Transport: station life: %d riders, %d trips, %d staff"), SimNum(Life->Riders), SimNum(Life->Trips), SimNum(Life->Staff));
}

void ULyudTransportSubsystem::StepLife(float DeltaTime)
{
	if (!Life || !Net)
	{
		return;
	}
	UWorld* World = GetWorld();
	// the stations' day turns at 4:00 (the halls shut at 0:15, the last rides are home by then)
	const FDateTime Now = UGameCalendar::NowIn(World);
	const FDateTime DayStart = (Now - FTimespan::FromHours(4.0)).GetDate();
	LifeClock = (float)(Now - DayStart).GetTotalHours();
	LifeDayOfWeek = (int32)DayStart.GetDayOfWeek();     // Monday = 0
	const int32 DayIndex = (int32)(DayStart.GetTicks() / ETimespan::TicksPerDay);
	const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(this);
	if (DayIndex != LifeDayIndex)
	{
		LifeDayIndex = DayIndex;
		bool bWarm = false;
		if (Weather)
		{
			// a beach day: warm and dry around noon
			const FLyudWeatherState Noon = Weather->GetStateAt(DayStart + FTimespan::FromHours(13.0));
			bWarm = Noon.TempC >= 20.f && Noon.PrecipRate < 0.1f;
		}
		Life->StartDay(DayIndex, LifeDayOfWeek, bWarm);
		UE_LOG(LogTemp, Display, TEXT("Transport: station life: day %d (weekday %d%s), %d trips today"), DayIndex, LifeDayOfWeek,
			bWarm ? TEXT(", warm") : TEXT(""), SimNum(Life->Today));
	}
	// the slow parts four times a second: the wind, the festival's end
	LifeSlow -= DeltaTime;
	if (LifeSlow <= 0.f)
	{
		LifeSlow = 0.25f;
		if (Weather)
		{
			const FLyudWeatherState W = Weather->GetState();
			Life->SetWind(*Net, W.WindSpeed * (1.f + 0.35f * W.WindGustiness));
		}
		if (const ULyudFestivalSubsystem* Fest = ULyudFestivalSubsystem::Get(this))
		{
			const bool bOn = Fest->ActiveFestivals().Num() > 0;
			if (bFestivalWasOn && !bOn && LifeClock > 17.f)
			{
				Life->FestivalEnded(LifeClock);
				UE_LOG(LogTemp, Display, TEXT("Transport: station life: a festival ended at %.2f, its crowd rides home"), LifeClock);
			}
			bFestivalWasOn = bOn;
		}
		// the wind stop: said in the player's cabin
		if (Life->IsWindStopped() != bWindWasStopped)
		{
			bWindWasStopped = Life->IsWindStopped();
			UE_LOG(LogTemp, Display, TEXT("Transport: wind %.1f m/s: the line %s"), Life->LastWind(), bWindWasStopped ? TEXT("STOPS") : TEXT("goes again"));
			if (RidingCabin >= 0)
			{
				Announce(RidingCabin, bWindWasStopped ? FName(TEXT("wind_stop")) : FName(TEXT("wind_go")), -1);
			}
		}
	}
	Life->Step(*Net, LifeClock);
}

void ULyudTransportSubsystem::PresentPerson(int32 Pid, bool bShown)
{
	if (Pid < 0)
	{
		return;
	}
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (bShown)
	{
		int32& Count = PresentCount.FindOrAdd(Pid);
		if (Count++ == 0 && People)
		{
			People->SetPresentedExternally(Pid, true);
		}
		return;
	}
	const int32* Count = PresentCount.Find(Pid);
	if (!Count)
	{
		return;             // not shown by us (an unmatched let-go must not clear another place's flag)
	}
	if (*Count > 1)
	{
		PresentCount.Add(Pid, *Count - 1);
		return;
	}
	PresentCount.Remove(Pid);
	if (People)
	{
		People->SetPresentedExternally(Pid, false);
	}
}

void ULyudTransportSubsystem::TickCabinTalk(float DeltaTime)
{
	if (!Life || !Net || RidingCabin < 0 || RidingCabin >= SimNum(Net->Cabins))
	{
		ReplyIn = -1.f;
		return;
	}
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	if (!Talk)
	{
		return;
	}
	// the answer a few seconds after
	if (ReplyIn > 0.f)
	{
		ReplyIn -= DeltaTime;
		if (ReplyIn <= 0.f && ReplyBody.IsValid())
		{
			Talk->SayLine(ReplyBody.Get(), FString::Printf(TEXT("line.transport.ride.reply.%d"), 1 + (int32)((uint32)(LifeClock * 97.f) % 4u)));
		}
	}
	CabinTalkTimer -= DeltaTime;
	if (CabinTalkTimer > 0.f)
	{
		return;
	}
	CabinTalkTimer = 30.f + 30.f * LT::LifeHash("cabin_talk", (uint32)(LifeClock * 60.f));
	// the riders of the station life aboard with the player (their bodies)
	AActor* Say[8];
	int32 N = 0;
	for (const int RI : Net->Cabins[RidingCabin].Riders)
	{
		if (N < 8 && SimValid(Net->Riders, RI))
		{
			if (const TWeakObjectPtr<AActor>* B = LifeBodies.Find(Net->Riders[RI].Who); B && B->IsValid())
			{
				Say[N++] = B->Get();
			}
		}
	}
	if (N == 0)
	{
		return;
	}
	LT::FCabinMood Mood;
	Mood.Hour = FMath::Fmod(LifeHour(), 24.f);
	if (const ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		const FLyudWeatherState WS = W->GetState();
		Mood.bFog = WS.VisibilityM < 1500.f;
		Mood.bRain = WS.PrecipRate > 0.1f;
	}
	const float Roll = LT::LifeHash("cabin_say", (uint32)(LifeClock * 600.f));
	int32 Who = (int32)(Roll * 1000.f) % N;
	const FString What = UTF8_TO_TCHAR(LT::CabinBark(Mood, bKidAtGlass && GlassKid.IsValid(), Roll));
	if (What == TEXT("kid"))
	{
		// the child at the glass says it
		for (int32 I = 0; I < N; I++)
		{
			Who = Say[I] == GlassKid.Get() ? I : Who;
		}
	}
	Talk->SayLine(Say[Who], FString::Printf(TEXT("line.transport.ride.%s.%d"), *What, 1 + (int32)((uint32)(Roll * 4000.f) % 4u)));
	// a neighbour answers (two or more aboard)
	ReplyIn = N > 1 ? 3.5f : -1.f;
	ReplyBody = N > 1 ? Say[(Who + 1) % N] : nullptr;
}

void ULyudTransportSubsystem::DrawLifeRiders(const FVector& View, float DeltaTime)
{
	if (!Life || !Net)
	{
		return;
	}
	// the riders of the stations' day aboard the cabins near the player (the life's own people are drawn by
	// UPeopleLifeSubsystem through RiderPose; these are townsfolk out of the town's sight on their trip)
	constexpr float Draw = 9000.f;
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	TSet<int32>& Seen = LifeSeen;      // kept between frames (no allocation each frame)
	Seen.Reset();
	// the ride's weather and hour: who stands at the glass, who reads (docs/transport.md "Cabin life")
	LT::FCabinMood Mood;
	Mood.Hour = FMath::Fmod(LifeHour(), 24.f);
	if (const ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		const FLyudWeatherState WS = W->GetState();
		Mood.bFog = WS.VisibilityM < 1500.f;
		Mood.bRain = WS.PrecipRate > 0.1f;
	}
	bKidAtGlass = false;
	// a cabin coming within reach made all its riders' bodies in one frame (spawn, mesh, anim instance: a few ms each, up to
	// eight aboard); one a frame now, the rest in the next frames, while the cabin is still ~90 m off
	int32 NewRiderBodies = 0;
	for (int32 C = 0; C < Cabins.Num() && C < SimNum(Net->Cabins); C++)
	{
		ALyudCabin* A = Cabins[C];
		if (!A || FVector::Dist(A->GetActorLocation(), View) > Draw)
		{
			continue;
		}
		// this cabin's acts: each rider's for the ride, at most two at the glass (one each side), the children first
		constexpr int32 MaxAboard = 8;
		int32 Aboard = 0, Ages[MaxAboard];
		uint8 Acts[MaxAboard];
		for (const int RI : Net->Cabins[C].Riders)
		{
			if (Aboard < MaxAboard && SimValid(Net->Riders, RI) && Net->Riders[RI].Who >= LT::FStationLife::Base
				&& SimValid(Life->Riders, Net->Riders[RI].Who - LT::FStationLife::Base))
			{
				const LT::FLifeRider& Rd = Life->Riders[Net->Riders[RI].Who - LT::FStationLife::Base];
				Ages[Aboard] = Rd.Age;
				Acts[Aboard] = (uint8)LT::CabinAct(Rd.Age, (int)Net->Cabins[C].Riders.size(), Mood, LT::LifeHash(Rd.Key, 401u + (uint32)RI));
				Aboard++;
			}
		}
		for (int32 Pass = 0, Glass = 0; Pass < 2; Pass++)
		{
			for (int32 I = 0; I < Aboard; I++)
			{
				if (Acts[I] == (uint8)LT::ECabinAct::Window && (Ages[I] < 13) == (Pass == 0) && ++Glass > 2)
				{
					Acts[I] = (uint8)LT::ECabinAct::Sit;
				}
			}
		}
		int32 K = -1, Side = 0;
		for (const int RI : Net->Cabins[C].Riders)
		{
			if (!SimValid(Net->Riders, RI) || Net->Riders[RI].Who < LT::FStationLife::Base)
			{
				continue;
			}
			if (SimValid(Life->Riders, Net->Riders[RI].Who - LT::FStationLife::Base))
			{
				K++;
			}
			const int32 Who = Net->Riders[RI].Who;
			const int32 Rider = Who - LT::FStationLife::Base;
			if (!SimValid(Life->Riders, Rider))
			{
				continue;
			}
			Seen.Add(Who);
			TWeakObjectPtr<AActor>& Slot = LifeBodies.FindOrAdd(Who);
			ANpcBody* Body = Cast<ANpcBody>(Slot.Get());
			const FTransform T = A->Seat(FMath::Max(0, Net->Riders[RI].Seat) % 4);
			if (!Body)
			{
				if (LifeNoBody.Contains(Who))
				{
					continue;       // no model to show them by: not tried again every frame
				}
				if (NewRiderBodies >= 1)
				{
					continue;       // made in a later frame
				}
				// their own face: the model the town shows them by, else their pool model
				const FString Key = UTF8_TO_TCHAR(Life->Riders[Rider].Key.c_str());
				const int32 Pid = People ? People->FindPerson(Key) : -1;
				FString Model = Pid >= 0 ? People->ShownModel(Pid) : FString();
				if (Model.IsEmpty())
				{
					Model = UTF8_TO_TCHAR(Life->Riders[Rider].Mesh.c_str());
				}
				// a townsperson rides in a look they borrow from one of the story's people (or the rider's pool look is one):
				// not past that person seen near (the cabin goes on 90 m about the view with the rider as made; the
				// unique_people test saw Masha's look and Misha's riding over the Aton slope 42 m from Masha herself:
				// docs/audits/people-spacing/twin_body.md)
				if (People)
				{
					Model = People->FeatureLook(Pid, Model, T.GetLocation(), Draw + 6000.f);
				}
				// the model loaded in the background first (asked again next frame): Setup's load stalled the frame
				if (!ANpcBody::IsModelReady(this, Model))
				{
					continue;
				}
				FActorSpawnParameters SP;
				SP.ObjectFlags |= RF_Transient;
				SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Body = GetWorld()->SpawnActor<ANpcBody>(T.GetLocation(), T.Rotator(), SP);
				NewRiderBodies++;
				if (Body && !Body->Setup(Model, FString()))
				{
					Body->Destroy();
					Body = nullptr;
				}
				if (!Body)
				{
					LifeNoBody.Add(Who);
					continue;
				}
				ANpcBody::ReleaseModel(this, Model);      // the body holds it now
				Body->Tags.Add(TEXT("StationLife"));
				if (People)
				{
					People->MarkBorrowedLook(Body, Pid, Model);      // (a lookalike to lyud.People.Unique, not the look's owner)
				}
				// the book in the hands of those who read on the way (the Read clip held its two hands round nothing: only the
				// town's life gives its bodies their book)
				// (loaded in the background: the first rider's synchronous load of it stalled that frame; the riders made
				// meanwhile go without it)
				if (!bRiderBookLooked && ULyudPrefetch::Ready(this, TEXT("/Game/Characters/Humans/Props/SM_Prop_book.SM_Prop_book")))
				{
					bRiderBookLooked = true;
					RiderBook = FindObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_book.SM_Prop_book"));
				}
				Body->SetPoseProps(RiderBook, nullptr);
				// seated in a cabin seen mostly from the ground below or the next pylon: posed every frame only within ~20 m
				Body->UseCrowdUpdateRate();
				Slot = Body;
				PresentPerson(Pid, true);
				Body->Drive(T.GetLocation(), T.Rotator().Yaw, EPersonPose::Sit, 0, 0.f, 44.f, 0.f, true);
			}
			const LT::ECabinAct Act = K >= 0 && K < Aboard ? (LT::ECabinAct)Acts[K] : LT::ECabinAct::Sit;
			if (Act == LT::ECabinAct::Window)
			{
				// up at the side glass, facing out (a child's nose to it): the first one on the left, the next on the right
				const FTransform& AT = A->GetActorTransform();
				const FVector L = AT.InverseTransformPosition(T.GetLocation());
				const float Y = Side++ == 0 ? 60.f : -60.f;
				const FVector At = AT.TransformPosition(FVector(L.X * 0.4f, Y, L.Z));
				const float Yaw = A->GetActorRotation().Yaw + (Y > 0.f ? 90.f : -90.f);
				Body->Drive(At, Yaw, EPersonPose::Look, 0, 0.f, 0.f, DeltaTime, true);
				if (C == RidingCabin && Ages[K] < 13)
				{
					bKidAtGlass = true;
					GlassKid = Body;
				}
			}
			else
			{
				Body->Drive(T.GetLocation(), T.Rotator().Yaw, Act == LT::ECabinAct::Read ? EPersonPose::Read : EPersonPose::Sit, 0, 0.f, 44.f, DeltaTime, true);
			}
		}
	}
	// the ones off the cabins (or out of range): gone
	for (auto It = LifeBodies.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			// (only a rider whose body was made was counted as shown: one whose model was still loading, or who has none,
			// has an entry here too, and its let-go took the count of the hall's body of the same person)
			if (AActor* B = It.Value().Get())
			{
				B->Destroy();
				const int32 Rider = It.Key() - LT::FStationLife::Base;
				if (People && SimValid(Life->Riders, Rider))
				{
					const int32 Pid = People->FindPerson(UTF8_TO_TCHAR(Life->Riders[Rider].Key.c_str()));
					PresentPerson(Pid, false);
				}
			}
			It.RemoveCurrent();
		}
	}
}

// --- running -----------------------------------------------------------------------------------------------

void ULyudTransportSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Net)
	{
		return;
	}
	UWorld* World = GetWorld();
	// the people's rides wait for real cabins (installed once their life runs)
	if (UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this); People && People->GetSim() && !People->GetSim()->RideHook)
	{
		TWeakObjectPtr<ULyudTransportSubsystem> Self(this);
		People->GetSim()->RideHook = [Self](int Person, const LyudPeople::V3& From, const LyudPeople::V3& To)
		{
			ULyudTransportSubsystem* T = Self.Get();
			return T && T->BeginRide(Person, FVector(From.X, From.Y, From.Z) * 100.f, FVector(To.X, To.Y, To.Z) * 100.f);
		};
	}
	const float Dt = FMath::Min(DeltaTime, 0.2f) * FMath::Max(0.f, CVarTransportSpeedup.GetValueOnGameThread());
	if (Dt > 0.f)
	{
		Net->Step(Dt);
		StepLife(Dt);
		// the ropes sag and sway, the cabins swing: in the wind over the viewer
		FVector Wind = FVector::ZeroVector;
		if (const ULyudWindSubsystem* WS = ULyudWindSubsystem::Get(this))
		{
			FVector V;
			FRotator R;
			if (const APlayerController* P = World ? World->GetFirstPlayerController() : nullptr)
			{
				P->GetPlayerViewPoint(V, R);
				Wind = WS->GetWindAt(V, 25.f).Velocity;
			}
		}
		Net->StepMotion(FMath::Min(DeltaTime, 0.05f), LT::V3(Wind.X, Wind.Y, 0.f));
	}
	HandleEvents();

	FVector View = FVector::ZeroVector;
	FRotator ViewRot;
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC)
	{
		PC->GetPlayerViewPoint(View, ViewRot);
	}
	DrawLifeRiders(View, DeltaTime);
	TickCabinTalk(DeltaTime);
	if (ViewTimer > 0.f)
	{
		ViewTimer -= DeltaTime;
		if (ViewTimer <= 0.f && RidingCabin >= 0 && Net->Cabins[RidingCabin].State == LT::ECabinState::Moving)
		{
			Announce(RidingCabin, ViewWhat, -1);
			ViewWhat = NAME_None;      // (Announce let go of its warm hold)
		}
		else if (ViewTimer <= 0.f)
		{
			DropView();      // a short stretch: arrived before it was said
		}
	}
	WarmNextAnnouncement();
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (SupportTrains.Num() != SimNum(Net->Lines))
	{
		// each line's supports along its loop, once: the ends of its free spans (pylons, a station's ends, a convergence's
		// sheaves), those a few metres apart one sheave train
		SupportTrains.SetNum(SimNum(Net->Lines));
		for (int32 L = 0; L < SimNum(Net->Lines); L++)
		{
			TArray<float> Ends;
			for (const std::pair<float, float>& Span : Net->Lines[L].Spans)
			{
				Ends.Add(Span.first);
				Ends.Add(Span.second);
			}
			Ends.Sort();
			TArray<float>& Trains = SupportTrains[L];
			Trains.Reset();
			for (const float E : Ends)
			{
				if (Trains.Num() == 0 || E - Trains.Last() > LyudAudio::Places::SheaveTrainM)
				{
					Trains.Add(E);
				}
			}
		}
	}
	if (CabinLastS.Num() != Cabins.Num())
	{
		CabinLastS.Init(-1.f, Cabins.Num());
	}
	// aboard: the cabin's terrazzo under the feet, its glass all round (the rain ticks on it), a small hard box that
	// hardly rings (docs/sound.md "Indoors")
	if (Sound)
	{
		Sound->SetPlace(this, RidingCabin >= 0 ? 2 : 0, 5, 1.f);
	}
	for (int32 I = 0; I < Cabins.Num() && I < SimNum(Net->Cabins); I++)
	{
		ALyudCabin* A = Cabins[I];
		const LT::FCabin& C = Net->Cabins[I];
		if (!A)
		{
			continue;
		}
		if (CabinParked.Num() != Cabins.Num()) CabinParked.Init(-1, Cabins.Num());
		if (C.State != LT::ECabinState::Depot)
		{
			CabinParked[I] = -1;
		}
		if (C.State == LT::ECabinState::Depot && CabinParked[I] == C.DepotSlot)
		{
			// standing in its depot slot since it was put there: nothing to move (all night, every parked cabin)
		}
		else if (C.State == LT::ECabinState::Depot)
		{
			// parked in a row on the depot's storage rail
			const LT::FLine& Ln = Net->Lines[C.Line];
			const FLyudBuiltStation* B = Cableway && Cableway->Built.IsValidIndex(Ln.Depot) ? &Cableway->Built[Ln.Depot] : nullptr;
			const int32 K = B ? B->DeckLines.Find(C.Line) : INDEX_NONE;
			if (B && K != INDEX_NONE)
			{
				// past the turn wheel (DepotAt: the depot's frame, X away from the station)
				const FTransform& Dep = B->DepotAt.IsValidIndex(K) ? B->DepotAt[K] : B->Decks[K];
				const FVector Grip = Dep.TransformPosition(FVector(200.f + 560.f * C.DepotSlot, 0.f, ALyudCabin::GripOverFloor()));
				A->Drive(Grip, Dep.GetRotation().Vector(), 0.f, 0.f);
				// (marked only once it was put there: with no depot deck to stand on it is tried again next frame)
				CabinParked[I] = C.DepotSlot;
			}
		}
		else
		{
			// a cabin far from the view moves 20 (beyond 300 m) or 10 (beyond 1.5 km) times a second: a few cm a step at
			// cable speed, a few hundredths of a pixel there. Each move carries its meshes, widgets, lamp and seats (every
			// cabin of every line, every frame, wherever the player was)
			if (CabinUndriven.Num() != Cabins.Num()) CabinUndriven.Init(0.f, Cabins.Num());
			const double ViewDistSq = FVector::DistSquared(A->GetActorLocation(), View);
			const float Every = I == RidingCabin || ViewDistSq < FMath::Square(30000.0) ? 0.f : ViewDistSq < FMath::Square(150000.0) ? 0.05f : 0.1f;
			CabinUndriven[I] += DeltaTime;
			if (CabinUndriven[I] < Every) continue;
			const float DriveDt = CabinUndriven[I];
			CabinUndriven[I] = 0.f;
			LT::V3 D;
			const LT::V3 P = Net->CabinAt(I, &D);
			const FTransform Before = A->GetActorTransform();
			A->Drive(MapToWorld(P.X, P.Y, P.Z), FVector(D.X, D.Y, D.Z), C.Door, DriveDt,
				FMath::RadiansToDegrees(C.Pitch), FMath::RadiansToDegrees(C.Roll));
			// the player aboard goes with it (unless the character's own moving base already carries them)
			if (I == RidingCabin)
			{
				Carry(Before, A->GetActorTransform(), A);
			}
		}
		// the motor's hum near the player while it moves
		const float Dist = FVector::Dist(A->GetActorLocation(), View);
		// the door's hiss and thump as its leaf sets off, opening or shutting (DoorTime 1.6 s, the take ~1.9 s: the thump
		// lands as it gets there); not for a jump (a load, a cabin put back), and only within earshot
		if (CabinDoorWas.Num() != Cabins.Num())
		{
			CabinDoorWas.Init(-1.f, Cabins.Num());
			CabinDoorWay.Init(0, Cabins.Num());
		}
		{
			// (RideFeelModel.h: checked by tools/firsthourssim)
			LyudRideFeel::FDoorBeat Beat;
			Beat.Was = CabinDoorWas[I];
			Beat.Way = CabinDoorWay[I];
			if (Beat.Step(C.Door) && Dist < 6000.f && Sound)
			{
				Sound->PlayEffect(TEXT("cabin_door"), A->DoorPoint() + FVector(0, 0, 120.f), Beat.Way > 0 ? 0.8f : 0.7f);
			}
			CabinDoorWas[I] = Beat.Was;
			CabinDoorWay[I] = (int8)Beat.Way;
		}
		const bool bHum = C.State == LT::ECabinState::Moving && Dist < 15000.f;
		if (bHum && !A->Hum && Sound)
		{
			// the drive spinning up as the cabin leaves the station, not a motor switched on at full
			A->Hum = Sound->AttachLoop(TEXT("cabin_motor"), A->GetRootComponent(), 0.6f, false, 1.2f, 0.02f);
			A->HumPitch = -1.f;
		}
		else if (!bHum && A->Hum)
		{
			// and running down as it comes in (cut dead, the arrival had a hole in it); the fade ends the component
			ULyudSoundscapeSubsystem::ReleaseLoop(A->Hum, 1.5f);
			A->Hum = nullptr;
		}
		// a command to the audio thread: only when the speed moved it (it runs at line speed between stations)
		if (A->Hum && FMath::Abs(0.8f + 0.04f * C.Speed - A->HumPitch) > 0.002f)
		{
			A->HumPitch = 0.8f + 0.04f * C.Speed;
			A->Hum->SetPitchMultiplier(A->HumPitch);
		}
		// the player's own cabin: the drive's 12 s loop is heard for minutes, so its level breathes a little, slowly
		// (never during its spin-up: an adjustment would cut the fade short)
		if (I == RidingCabin && A->Hum && A->Hum->GetPlayState() == EAudioComponentPlayState::Playing)
		{
			HumDriftIn -= DeltaTime;
			if (HumDriftIn <= 0.f)
			{
				float Level = 1.f;
				LyudAudio::Places::Drift(FMath::FRand(), FMath::FRand(), 0.85f, 1.05f, 5.f, 11.f, Level, HumDriftIn);
				A->Hum->AdjustVolume(4.f, Level);
			}
		}
		// the grip rolling over a support's sheave train (a pylon, a station's end): its clack-clack and the hanger's creak,
		// for the cabins near the view (aboard, on a platform, under a pylon)
		if (Sound && C.State == LT::ECabinState::Moving && Dist < 8000.f && CabinLastS[I] >= 0.f && SupportTrains.IsValidIndex(C.Line)
			&& SimValid(Net->Lines, C.Line))
		{
			const TArray<float>& Trains = SupportTrains[C.Line];
			if (LyudAudio::Places::SupportsCrossed(Trains.GetData(), Trains.Num(), CabinLastS[I], C.S, Net->Lines[C.Line].Length) > 0)
			{
				Sound->PlayEffect(TEXT("cabin_sheave"), A->GetActorLocation() + FVector(0, 0, ALyudCabin::GripOverFloor()), I == RidingCabin ? 0.7f : 0.55f);
			}
		}
		CabinLastS[I] = C.S;
		A->Lamp->SetVisibility(Dist < 8000.f);
		// the cabin's widgets draw into render targets: the inside board and posters only near or aboard, the hull plates
		// within 300 m (a few pixels further), like UpdateBoards does for the stations' boards
		{
			// Show also frees a widget's render target once it has stayed hidden for a while (ULyudWidgetComponent), so
			// it is called every frame, hidden or not
			auto ShowWidget = [](UWidgetComponent* W, bool bOn)
			{
				ULyudWidgetComponent::Show(W, bOn);
			};
			const bool bInsideNear = I == RidingCabin || Dist < 6000.f;
			ShowWidget(A->Board, bInsideNear);
			for (UWidgetComponent* W : A->Posters)
			{
				ShowWidget(W, bInsideNear);
			}
			for (UWidgetComponent* W : A->Plates)
			{
				ShowWidget(W, Dist < 30000.f);
			}
		}
		// the box cabin's shell (an old kit) gets in the view from inside: the player aboard sees the boxes only; the
		// hollow cabin is seen from inside as it is
		if (!A->bRoom && A->Shell->GetStaticMesh() && A->Shell->IsVisible() == (I == RidingCabin))
		{
			A->Shell->SetVisibility(I != RidingCabin);
		}
	}
	RiderIgnoresWay(RidingCabin >= 0 && RidingCabin < SimNum(Net->Cabins) && Net->Cabins[RidingCabin].State == LT::ECabinState::Moving);
	KeepSeated();
	if (Cableway)
	{
		Cableway->UpdateBoards(*Net, View, DeltaTime);
		Cableway->UpdateRopes(*Net, View);
	}
	UpdatePlayer(DeltaTime);
}

int32 ULyudTransportSubsystem::FreeSeatNear(int32 Cabin, const FVector& P) const
{
	if (!Net || !Cabins.IsValidIndex(Cabin) || !Cabins[Cabin])
	{
		return -1;
	}
	// the seats others sit on, found in one pass over the riders (it runs every frame the player stands in a cabin,
	// and the riders are the whole stations' day: four passes, one per seat, were four times the walk)
	uint32 TakenMask = 0;
	for (const LT::FRider& R : Net->Riders)
	{
		const int32 S = R.Seat % 4;
		if (S >= 0 && R.Who != LT::PlayerId && R.State == LT::ERiderState::Riding && R.Cabin == Cabin)
		{
			TakenMask |= 1u << S;
		}
	}
	int32 Best = -1;
	float BestD = 95.f;
	for (int32 K = 0; K < 4; K++)
	{
		const bool bTaken = (TakenMask & (1u << K)) != 0;
		const float D = FVector::Dist2D(Cabins[Cabin]->Seat(K).GetLocation(), P);
		if (!bTaken && D < BestD)
		{
			BestD = D;
			Best = K;
		}
	}
	return Best;
}

void ULyudTransportSubsystem::SitDown(int32 Cabin, int32 K)
{
	// the hero's own seat (AHeroCharacter::SitOn, as on the train): carried with the cabin, its swing included
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	// not from a bike's saddle: the seat would keep the collision the bike took off (none) and hand it back on standing up
	if (!Hero || Hero->IsOnBike() || !Cabins.IsValidIndex(Cabin) || !Cabins[Cabin])
	{
		return;
	}
	// the seat's frame on the cabin: on the floor under the cushion's front edge, facing the other bench
	const FTransform Seat = Cabins[Cabin]->Seat(K).GetRelativeTransform(Cabins[Cabin]->GetActorTransform());
	const FTransform Front(Seat.GetRotation(), Seat.GetLocation() + Seat.GetRotation().GetForwardVector() * 25.f);
	Hero->SitOn(Cabins[Cabin]->GetRootComponent(), Front, 45.f);
	SeatedCabin = Cabin;
	SeatedK = K;
	// his trip holds the seat he took (it had the count aboard when he got in): people boarding later sit elsewhere, not
	// into his lap
	if (Net)
	{
		const int32 R = Net->FindRider(LT::PlayerId);
		if (SimValid(Net->Riders, R) && Net->Riders[R].Cabin == Cabin && Net->Riders[R].State == LT::ERiderState::Riding)
		{
			Net->Riders[R].Seat = K;
		}
	}
}

void ULyudTransportSubsystem::StandUp()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr; Hero && Hero->IsSeated())
	{
		Hero->StandUp();
	}
	SeatedCabin = SeatedK = -1;
}

void ULyudTransportSubsystem::KeepSeated()
{
	// the hero stands up by itself too (a step, Space): follow it (the body the player left to fly as a bird sits on)
	bool bAway = false;
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(PlayerBody(bAway));
	if (SeatedCabin >= 0 && (!Hero || !Hero->IsSeated()))
	{
		SeatedCabin = SeatedK = -1;
	}
}

void ULyudTransportSubsystem::RiderIgnoresWay(bool bIgnore)
{
	bool bAway = false;
	ACharacter* Char = PlayerBody(bAway);
	if (!Char || !Cableway || bIgnore == bRiderIgnoresWay)
	{
		return;
	}
	bRiderIgnoresWay = bIgnore;
	Char->GetCapsuleComponent()->IgnoreActorWhenMoving(Cableway, bIgnore);
}

ACharacter* ULyudTransportSubsystem::PlayerBody(bool& bAway)
{
	bAway = false;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (ACharacter* Char = Cast<ACharacter>(Pawn))
	{
		RiderBody = Char;
		return Char;
	}
	// another pawn (the player flies as a bird): the hero stands where they left him, and rides on if that is a cabin
	ACharacter* Left = Pawn ? RiderBody.Get() : nullptr;
	bAway = Left != nullptr;
	return Left;
}

void ULyudTransportSubsystem::Carry(const FTransform& Before, const FTransform& After, AActor* Cabin)
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	bool bAway = false;
	ACharacter* Char = PlayerBody(bAway);
	if (!Char || Before.Equals(After, 0.01f))
	{
		return;
	}
	// (GetMovementBase is deprecated; the base object is a component when it is one of ours)
	const UActorComponent* Base = Cast<UActorComponent>(Char->GetMovementBaseObject());
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Char);
	// a body nobody plays (the player flies as a bird) has no movement of its own, so no base carries it: by hand
	if (Hero && Hero->IsSeated() && SeatedCabin >= 0 && Cabins.IsValidIndex(SeatedCabin) && Cabins[SeatedCabin].Get() == Cabin)
	{
		// the seat carries him, but in his own Tick, which ran before the cabins moved (this subsystem ticks after the
		// actors): put him on the seat where it is now, or he is drawn a frame behind the moving cabin and the view shakes
		const FTransform W = Hero->SeatWorld();
		Char->SetActorLocationAndRotation(W.GetLocation() + FVector(0.f, 0.f, Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
			FRotator(0.f, W.Rotator().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	if ((!bAway && Base && Base->GetOwner() == Cabin) || (Hero && Hero->IsSeated()))
	{
		return;     // its own base carries it, or it sits (the seat carries it)
	}
	const FVector P = After.TransformPosition(Before.InverseTransformPosition(Char->GetActorLocation()));
	const float Turn = After.Rotator().Yaw - Before.Rotator().Yaw;
	Char->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
	if (FMath::Abs(Turn) > 0.001f)
	{
		Char->AddActorWorldRotation(FRotator(0.f, Turn, 0.f));
		if (PC && !bAway)
		{
			PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, Turn, 0.f));
		}
	}
}

void ULyudTransportSubsystem::HandleEvents()
{
	const std::vector<LT::FEvent> Events = Net->Events;
	Net->Events.clear();
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	for (const LT::FEvent& E : Events)
	{
		static const TCHAR* Names[] = { TEXT("Launch"), TEXT("Arrive"), TEXT("Depart"), TEXT("Board"), TEXT("Alight"), TEXT("Done"), TEXT("Park") };
		const int32 Who = SimValid(Net->Riders, E.Rider) ? Net->Riders[E.Rider].Who : -1;
		OnTransportEvent.Broadcast(FName(Names[(int)E.Kind]), E.Cabin, E.Station, Who);
		ALyudCabin* A = Cabins.IsValidIndex(E.Cabin) ? Cabins[E.Cabin].Get() : nullptr;
		if (A && Sound)
		{
			// (the door's own sound goes with its leaf, Tick: the departure's was heard after the doors had shut, and a door
			// opened or shut by hand was silent)
			if (E.Kind == LT::EEvent::Arrive)
			{
				Sound->PlayEffect(TEXT("station_chime"), A->DoorPoint() + FVector(0, 0, 300.f), 0.5f);
			}
		}
		if (E.Cabin == RidingCabin && RidingCabin >= 0)
		{
			if (E.Kind == LT::EEvent::Depart)
			{
				const int32 Next = Net->NextStation(E.Cabin);
				if (Next >= 0)
				{
					Announce(E.Cabin, FName(*FString::Printf(TEXT("next_%s"), *LyudStr::Str(Net->Stations[Next].Id))), Next);
					// Announce let go of that line once playing; another warmed for a stop it didn't leave for is let go too
					if (WarmedNext >= 0 && WarmedNext != Next && SimValid(Net->Stations, WarmedNext))
					{
						LyudText::CoolVoice(this, FString::Printf(TEXT("line.transport.next_%s.1"), *LyudStr::Str(Net->Stations[WarmedNext].Id)));
					}
					WarmedNext = -1;
					DropView();      // the last stretch's line, if it never came to be said
					if (SimValid(Net->Stations, E.Station))
					{
						ViewWhat = FName(*FString::Printf(TEXT("view_%s_%s"), *LyudStr::Str(Net->Stations[E.Station].Id), *LyudStr::Str(Net->Stations[Next].Id)));
						ViewTimer = 20.f;
						// the view's line (in 20 s) and the arrival's below start loading in the background now:
						// Announce's LoadVoice read each on the spot, a hitch on the ride
						LyudText::WarmVoice(this, FString::Printf(TEXT("line.transport.%s.1"), *ViewWhat.ToString()));
					}
					LyudText::WarmVoice(this, FString::Printf(TEXT("line.transport.arrive_%s.1"), *LyudStr::Str(Net->Stations[Next].Id)));
				}
			}
			else if (E.Kind == LT::EEvent::Arrive && SimValid(Net->Stations, E.Station))
			{
				Announce(E.Cabin, FName(*FString::Printf(TEXT("arrive_%s"), *LyudStr::Str(Net->Stations[E.Station].Id))), E.Station);
			}
		}
		// a person's trip is over: on along their way from the station
		if (E.Kind == LT::EEvent::Done && Who >= 0 && PeopleRides.Contains(Who))
		{
			PeopleRides.Remove(Who);
			if (People && People->GetSim())
			{
				People->GetSim()->EndRide(Who);
			}
		}
	}
	// the trips that ended in these events: nothing points at them any more (PeopleRides dropped them above, the
	// player's is found by FindRider), so their slots go to the next trips
	for (const LT::FEvent& E : Events)
	{
		if (E.Kind == LT::EEvent::Done || E.Kind == LT::EEvent::Alight)
		{
			Net->ReleaseRider(E.Rider);
		}
	}
}

void ULyudTransportSubsystem::WarmNextAnnouncement()
{
	// "Next: <station>" is said the moment the player's cabin departs: LoadVoice read it synchronously right then, a
	// hitch as the cabin pulled out. While it stands, the stop it will leave for (the nearest target ahead other than
	// the one it stands at, what NextStation answers once it has left) is loaded in the background; a stop that changes
	// (a rider got in for a nearer one) lets go of the old one.
	int32 Want = -1;
	if (RidingCabin >= 0 && SimValid(Net->Cabins, RidingCabin) && Net->Cabins[RidingCabin].State != LT::ECabinState::Moving)
	{
		const LT::FCabin& C = Net->Cabins[RidingCabin];
		const LT::FLine& L = Net->Lines[C.Line];
		int32 Best = -1;
		float BestD = 1e30f;
		for (const int T : C.Targets)
		{
			if (T == C.AtStop)
			{
				continue;
			}
			const float D = L.Ahead(C.S, L.Stops[T].S);
			if (D < BestD)
			{
				BestD = D;
				Best = T;
			}
		}
		if (Best < 0 && C.bToDepot)
		{
			Best = L.DepotStop;
		}
		Want = Best >= 0 ? L.Stops[Best].Station : -1;
	}
	if (Want == WarmedNext || (Want < 0 && RidingCabin >= 0))
	{
		return;     // the same stop, or moving (its line was said at the departure) / nowhere to go aboard
	}
	if (WarmedNext >= 0 && SimValid(Net->Stations, WarmedNext))
	{
		LyudText::CoolVoice(this, FString::Printf(TEXT("line.transport.next_%s.1"), *LyudStr::Str(Net->Stations[WarmedNext].Id)));
	}
	WarmedNext = Want;
	if (Want >= 0 && SimValid(Net->Stations, Want))
	{
		LyudText::WarmVoice(this, FString::Printf(TEXT("line.transport.next_%s.1"), *LyudStr::Str(Net->Stations[Want].Id)));
	}
}

void ULyudTransportSubsystem::DropView()
{
	// the view's line was warmed at the departure; not said, it is let go here (held, it stayed in memory till the level
	// ended: one more voice for every short stretch and every ride left before the 20 s were up)
	if (!ViewWhat.IsNone())
	{
		LyudText::CoolVoice(this, FString::Printf(TEXT("line.transport.%s.1"), *ViewWhat.ToString()));
		ViewWhat = NAME_None;
	}
	ViewTimer = 0.f;
}

void ULyudTransportSubsystem::Announce(int32 Cabin, FName What, int32 Station)
{
	// the voice (line.transport.<what>) and the same words as a note on the screen
	const FString LineKey = FString::Printf(TEXT("line.transport.%s.1"), *What.ToString());
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this); Sound && Cabins.IsValidIndex(Cabin) && Cabins[Cabin])
	{
		Sound->PlayVoiceAt(LyudText::LoadVoice(LineKey), Cabins[Cabin]->GetActorLocation() + FVector(0, 0, 180.f), 0.9f);
	}
	// warmed a stop ahead (the view and the arrival): the playing voice holds it from here
	LyudText::CoolVoice(this, LineKey);
	if (ULyudGameScreen* GS = ULyudGameScreen::Get(this))
	{
		GS->Toast(LyudText::Get(LineKey));
	}
}

void ULyudTransportSubsystem::UpdatePlayer(float DeltaTime)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
	if (!Pawn || !Net)
	{
		return;
	}
	// flying as a bird the player rides nothing: the rider is the body they left (it stays aboard and is carried on;
	// taken as "got out", it hung in the air where the cabin had been and fell from there on the way back)
	bool bAway = false;
	ACharacter* Body = PlayerBody(bAway);
	const FVector P = bAway && Body ? Body->GetActorLocation() : Pawn->GetActorLocation();
	AHeroCharacter* BodyHero = Cast<AHeroCharacter>(Body);
	const bool bOnBike = BodyHero && BodyHero->IsOnBike();
	// in a cabin?
	int32 In = -1;
	for (int32 I = 0; I < Cabins.Num() && I < SimNum(Net->Cabins); I++)
	{
		LT::FCabin& C = Net->Cabins[I];
		const bool bIn = Cabins[I] && Cabins[I]->Contains(P - FVector(0, 0, 90.f));
		const bool bStanding = C.State == LT::ECabinState::Dwelling || C.State == LT::ECabinState::Idle;
		if (bIn && bOnBike)
		{
			// ridden in on a bike: no rider (the bike holds him on its saddle and stays where it is, so the cabin left
			// without him through its own walls, or he was put back into it on the rope every frame): the doors wait
			// for him to ride out
			C.bPlayerAboard = false;
			C.bHold = bStanding;
			continue;
		}
		C.bPlayerAboard = bIn;
		// standing in the doorway holds the doors: outside by the sill, or just inside with the body still in the door's
		// plane (counted as aboard, he was left out and the shutting leaf's box closed on his capsule)
		const float DoorReach = bIn ? 58.f : 110.f;      // inside: the sill ~20 cm out of the wall, the capsule 34 cm round
		C.bHold = Cabins[I] && bStanding && FVector::Dist2D(Cabins[I]->DoorPoint(), P) < DoorReach;
		// the route map opened in here ("where to"): it does not leave while he picks (the pick changes this cabin's trip)
		C.bHold |= bIn && bStanding && Screen.IsValid() && ScreenStation >= 0 && I == RidingCabin;
		if (bIn)
		{
			In = I;
		}
	}
	// on the rope with the doors shut nobody gets out: a body outside the cabin it rides is a frame behind it (the cabin
	// moved after his own tick; his base carries him in the next one), or was pushed out through a wall at speed; either
	// way he still rides (counted out, his trip ended between stations and Carry let the cabin fly off from under him)
	if (In < 0 && RidingCabin >= 0 && Cabins.IsValidIndex(RidingCabin) && Cabins[RidingCabin] && RidingCabin < SimNum(Net->Cabins)
		&& Net->Cabins[RidingCabin].State == LT::ECabinState::Moving && Body && !bOnBike
		&& FVector::Dist(Cabins[RidingCabin]->GetActorLocation(), P) < 800.f)      // further: taken away (a teleport)
	{
		ALyudCabin* A = Cabins[RidingCabin];
		In = RidingCabin;
		Net->Cabins[RidingCabin].bPlayerAboard = true;
		const UActorComponent* Base = Cast<UActorComponent>(Body->GetMovementBaseObject());
		const bool bBased = !bAway && Base && Base->GetOwner() == A;
		if (!bBased && !(BodyHero && BodyHero->IsSeated()) && !A->Contains(Body->GetActorLocation() - FVector(0, 0, 90.f)))
		{
			// really out: back onto the floor in its middle (the actor's origin), standing still
			const FVector Back = A->GetActorLocation() + FVector(0.f, 0.f, Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f);
			Body->SetActorLocation(Back, false, nullptr, ETeleportType::TeleportPhysics);
			if (UCharacterMovementComponent* Move = Body->GetCharacterMovement())
			{
				Move->Velocity = FVector::ZeroVector;
			}
			UE_LOG(LogTemp, Warning, TEXT("Transport: the player was out of the moving cabin %d: put back in"), RidingCabin);
		}
	}
	if (In != RidingCabin)
	{
		if (RidingCabin >= 0)
		{
			Net->PlayerAlight(RidingCabin);
		}
		if (In >= 0)
		{
			int32 From = -1, To = -1;
			PlayerTrip(From, To);
			const int32 R = Net->FindRider(LT::PlayerId);
			const int32 LegTo = R >= 0 ? Net->Riders[R].Legs[Net->Riders[R].LegI].To : To;
			Net->PlayerBoard(In, LegTo);
			const LT::FCabin& C = Net->Cabins[In];
			const int32 Dest = Net->Destination(In);
			if (ULyudGameScreen* GS = ULyudGameScreen::Get(this))
			{
				GS->Toast(LyudText::Get(TEXT("transport.cabin.welcome"), { FStringFormatArg(LyudText::Get(LyudStr::Str(C.Name)).ToString()),
					FStringFormatArg(Dest >= 0 ? StationName(Dest).ToString() : FString()) }));
			}
		}
		RidingCabin = In;
		DropView();      // the last ride's "on the left you see" is not said in the next cabin
	}
	else if (!bAway && In >= 0 && Net->FindRider(LT::PlayerId) < 0 && Net->Cabins[In].AtStop >= 0 && Net->Cabins[In].State != LT::ECabinState::Moving
		&& Net->Time > Net->Cabins[In].DwellUntil - 1.0)
	{
		// still aboard after their stop: they ride on to the next (a body left by a bird asks for nothing: it waits in
		// the cabin where its trip ended)
		Net->PlayerBoard(In, -1);
	}

	// prompts: a station's call panel, the club's board
	PromptCooldown = FMath::Max(0.f, PromptCooldown - DeltaTime);
	if (Screen.IsValid() || !UI)
	{
		return;
	}
	// what the prompt says, as a key (kind, a, b); its text is made below only when the key changes
	enum : int32 { PNone, PDoor, PSeatUp, PSeatSit, PWhere, PCall, PBoard, PRide };
	if (bAway)
	{
		// nobody at the doors, the seats or the panels: no prompt, and E is the bird's
		if (PromptShown.X != PNone)
		{
			PromptShown = FIntVector(PNone, 0, 0);
			PromptText = FText::GetEmpty();
			UI->SetPrompt(this, PromptText);
		}
		return;
	}
	FIntVector Want(PNone, 0, 0);
	int32 PanelStation = -1;
	int32 PanelIndex = -1;
	bool bClubBoard = false;
	// a cabin standing at a station: E at its door opens or shuts it, like any door (before the call panel there,
	// which stands at the same spot); E inside, away from the door, asks where to go
	int32 DoorCabin = -1, WhereCabin = -1;
	float Best = 1e9f;
	for (int32 I = 0; I < Cabins.Num() && I < SimNum(Net->Cabins); I++)
	{
		const LT::FCabin& C = Net->Cabins[I];
		if (!Cabins[I] || C.AtStop < 0 || (C.State != LT::ECabinState::Idle && C.State != LT::ECabinState::Dwelling))
		{
			continue;
		}
		const FVector D = Cabins[I]->DoorPoint();
		const float Dist = FVector::Dist2D(D, P);
		if (Dist < (I == In ? 140.f : 220.f) && FMath::Abs(P.Z - 90.f - D.Z) < 160.f && Dist < Best)
		{
			Best = Dist;
			DoorCabin = I;
		}
	}
	// a seat: sit on a free one (E), stand up from it (E)
	int32 SeatK = -1;
	if (SeatedCabin >= 0)
	{
		DoorCabin = -1;
	}
	else if (In >= 0 && DoorCabin < 0)
	{
		SeatK = FreeSeatNear(In, P);
	}
	if (DoorCabin < 0 && SeatK < 0 && SeatedCabin < 0 && In >= 0 && Net->Cabins[In].AtStop >= 0 && Net->Cabins[In].State != LT::ECabinState::Moving)
	{
		WhereCabin = In;
	}
	if (DoorCabin >= 0)
	{
		Want = FIntVector(PDoor, DoorCabin, Net->Cabins[DoorCabin].Door > 0.5f ? 1 : 0);
	}
	else if (SeatedCabin >= 0)
	{
		// (with a library book on loan the line says R reads it: the seat's own line holds the prompt, so "E — read" never showed)
		const ULyudBooks* Books = ULyudBooks::Get(World);
		Want = FIntVector(PSeatUp, Books && Books->Borrowed().Num() > 0 ? 1 : 0, 0);
	}
	else if (SeatK >= 0)
	{
		Want = FIntVector(PSeatSit, 0, 0);
	}
	else if (WhereCabin >= 0)
	{
		Want = FIntVector(PWhere, 0, 0);
	}
	if (Cableway && Want.X == PNone)
	{
		const int32 S = Cableway->StationAt(P);
		if (S >= 0 && (PanelIndex = Cableway->PanelNear(S, P, PanelReach)) >= 0)
		{
			PanelStation = S;
			Want = FIntVector(PCall, 0, 0);
		}
		else if (const int32 V = Cableway->VestibuleBoardNear(P, 250.f); V >= 0)
		{
			PanelStation = V;
			Want = FIntVector(PCall, 0, 0);
		}
		else if (Cableway->ClubBoardNear(P, 350.f))
		{
			bClubBoard = true;
			Want = FIntVector(PBoard, 0, 0);
		}
	}
	// a station's door in view takes E (ULyudDoorSubsystem): the panel, the board or a cabin's door by it step aside, or
	// one press both swung the door and opened the map
	if (Want.X != PNone && Want.X != PSeatUp)
	{
		if (const ULyudDoorSubsystem* Doors = ULyudDoorSubsystem::Get(World); Doors && Doors->DoorInView())
		{
			Want = FIntVector(PNone, 0, 0);
			DoorCabin = WhereCabin = PanelStation = SeatK = -1;
			bClubBoard = false;
		}
	}
	// in the saddle E is the bike's (it gets him off): no panel, board or cabin door offered over it, or one press got him
	// down and opened the route map (or shut a cabin's door) as well
	if (bOnBike && Want.X != PNone)
	{
		Want = FIntVector(PNone, 0, 0);
		DoorCabin = WhereCabin = PanelStation = SeatK = -1;
		bClubBoard = false;
	}
	if (RidingCabin >= 0 && Want.X == PNone)
	{
		Want = FIntVector(PRide, RidingCabin, Net->Destination(RidingCabin));
	}
	PromptRefresh -= DeltaTime;
	// a language switch rewrites the text too (the key alone doesn't change)
	// (only while the line is ours or the slot is free: another prompt up meanwhile keeps it, ours comes back in the new
	// words once it lets go)
	const UObject* CabinLineOwner = UI->GetPromptOwner();
	const bool bLangChanged = PromptLang != LyudText::Language() && (CabinLineOwner == this || !CabinLineOwner);
	// (the refresh puts the line back only once the slot is free: taking it back from another prompt that is up
	// made the two trade the slot four times a second)
	if (Want != PromptShown || bLangChanged || (Want.X != PNone && PromptRefresh <= 0.f && !UI->GetPromptOwner()))
	{
		if (Want != PromptShown || bLangChanged)
		{
			switch (Want.X)
			{
			case PDoor:
				PromptText = LyudText::Get(Want.Z ? TEXT("transport.prompt.cabin_shut") : TEXT("transport.prompt.cabin_open"),
					{ FStringFormatArg(LyudText::Get(LyudStr::Str(Net->Cabins[Want.Y].Name)).ToString()) });
				break;
			case PSeatUp: PromptText = LyudText::Get(Want.Y ? TEXT("transport.prompt.seat_up_read") : TEXT("transport.prompt.seat_up")); break;
			case PSeatSit: PromptText = LyudText::Get(TEXT("transport.prompt.seat_sit")); break;
			case PWhere: PromptText = LyudText::Get(TEXT("transport.prompt.cabin_where")); break;
			case PCall: PromptText = LyudText::Get(TEXT("transport.prompt.call")); break;
			case PBoard: PromptText = LyudText::Get(TEXT("transport.prompt.board")); break;
			case PRide:
				PromptText = LyudText::Get(TEXT("transport.prompt.ride"), { FStringFormatArg(LyudText::Get(LyudStr::Str(Net->Cabins[Want.Y].Name)).ToString()),
					FStringFormatArg(Want.Z >= 0 ? StationName(Want.Z).ToString() : LyudText::Get(TEXT("transport.cabin.idle")).ToString()) });
				break;
			default: PromptText = FText::GetEmpty(); break;
			}
			PromptShown = Want;
			PromptLang = LyudText::Language();
		}
		UI->SetPrompt(this, PromptText);
		PromptRefresh = 0.25f;
	}
	// (only while the cable car's line, or none, is showing: another line up over it, a bench's, a ticket box's, the bike's
	// own while it is led by the bars, has that press, or one E did that and opened the map or a cabin's door unseen)
	const bool bEAny = PromptCooldown <= 0.f && ANpcTalkDirector::UsePressed(PC, true) && !UI->IsOpen();
	const bool bE = bEAny && UI->PromptAllows(this);
	// the right hand goes to what E works (a short touch: the door's leaf at the height of its edge, the panel's call strip);
	// out of reach (the line shows from two metres) the press is enough, no hand waved in the air
	UHeroReachComponent* Reach = BodyHero ? UHeroReachComponent::Get(BodyHero) : nullptr;
	if (bE && DoorCabin >= 0)
	{
		LT::FCabin& C = Net->Cabins[DoorCabin];
		const bool bShut = C.Door > 0.5f;
		if (ALyudCabin* Cab = Cabins[DoorCabin].Get(); Reach && Cab)
		{
			// shut, the leaf's middle; open, its edge by the jamb (the plug door's leaf is slid along the side by its own
			// offset, LyudCableway Drive: the edge is about half the opening on from where the leaf is now)
			const float Along = Cab->bRoom && Cab->DoorLeaf ? (float)Cab->DoorLeaf->GetRelativeLocation().X + (bShut ? 50.f : 0.f) : 0.f;
			Reach->TouchToward(Cab->DoorPoint() + Cab->GetActorForwardVector() * Along + FVector(0.f, 0.f, 105.f), 0.55f, 0.35f, this, 85.f);
		}
		C.bShutReq = bShut;
		if (!bShut && C.State == LT::ECabinState::Dwelling && Net->Time >= C.DwellUntil)
		{
			C.DwellUntil = Net->Time + 6.0;     // opened again by hand: a little longer before it goes
		}
		PromptCooldown = 0.3f;
	}
	// (up from the cabin's bench on E whatever line is up, as on the train: none offers E to a seated hero, but a bun or a
	// cigarette taken out while he sits puts its own line over the seat's, and E then never got him up)
	else if (bEAny && SeatedCabin >= 0)
	{
		StandUp();
		PromptCooldown = 0.3f;
	}
	else if (SeatedCabin >= 0 && Want.X == PSeatUp && Want.Y && PromptCooldown <= 0.f && !UI->IsOpen() && UI->PromptAllows(this)
		&& PC->WasInputKeyJustPressed(EKeys::R) && !ULyudPhoto::IsUp(World))
	{
		// R on the cabin's bench: the book on loan opens (the light is judged there)
		if (ULyudBookScreen* BookScreen = ULyudBookScreen::Get(World))
		{
			BookScreen->OpenReader(FString());
		}
		PromptCooldown = 0.3f;
	}
	else if (bE && SeatK >= 0)
	{
		SitDown(In, SeatK);
		PromptCooldown = 0.3f;
	}
	else if (bE && WhereCabin >= 0)
	{
		const LT::FCabin& C = Net->Cabins[WhereCabin];
		CallPanelAt = FVector::ZeroVector;
		OpenDiagram(Net->Lines[C.Line].Stops[C.AtStop].Station);
	}
	else if (bE && (PanelStation >= 0 || bClubBoard))
	{
		CallPanelAt = FVector::ZeroVector;
		if (PanelIndex >= 0 && Cableway && Cableway->Built.IsValidIndex(PanelStation) && Cableway->Built[PanelStation].Panels.IsValidIndex(PanelIndex))
		{
			// a finger on the call strip under the panel's screen (LyudStationBuild: the screen at 100 cm, the amber strip at
			// 72, on its +X face) and its click, as the map comes up over it
			CallPanelAt = Cableway->Built[PanelStation].Panels[PanelIndex].TransformPosition(FVector(16.f, 0.f, 78.f));
			if (Reach)
			{
				Reach->TouchToward(CallPanelAt, 0.8f, 0.4f, this, 85.f);
			}
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("sail_block_click"), CallPanelAt, 0.3f);
			}
		}
		OpenDiagram(PanelStation);
	}
}

bool ULyudTransportSubsystem::TestRide(FName From, FName To)
{
	const int32 A = FindStation(From), B = FindStation(To);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Net || !Cableway || A < 0 || B < 0 || !Pawn)
	{
		return false;
	}
	// on the platform of the first leg's line, at the panel
	std::vector<LT::FLeg> Legs;
	const int32 R = Net->Travel(LT::PlayerId, A, B);
	if (R < 0)
	{
		return false;
	}
	const LT::FLeg& G = Net->Riders[R].Legs[0];
	const FTransform Spot = Cableway->WaitSpot(A, G.Line, 0);
	Pawn->SetActorLocation(Spot.GetLocation() + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	PC->SetControlRotation(Spot.Rotator());
	UE_LOG(LogTemp, Display, TEXT("Transport.Ride: the player on %s's platform, a cabin called to %s (rider %d)"), *From.ToString(), *To.ToString(), R);
	return true;
}

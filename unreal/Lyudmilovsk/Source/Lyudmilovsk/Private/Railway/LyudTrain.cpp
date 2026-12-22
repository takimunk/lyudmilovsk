#include "Railway/LyudTrain.h"

#include "NpcDialogue.h"
#include "Birds/BirdActor.h"
#include "Books/LyudBooks.h"
#include "Photo/LyudPhoto.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "People/PeopleLife.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RailMaterials.h"
#include "Railway/LyudTrainWake.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/LyudSky.h"
#include "Audio/LyudSoundscape.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "World/LyudPrefetch.h"

namespace
{
// the kit's frame is Blender's (Y left): Unreal's Y is its -Y
FVector KitToUE(double X, double Y, double Z)
{
	return FVector(X * 100.0, -Y * 100.0, Z * 100.0);
}

USoundBase* RailSound(const TCHAR* Name)
{
	return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Railway/S_%s.S_%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

constexpr double JointM = 25.0;       // rail lengths: a joint every 25 m
constexpr double BogieX = 5.6;        // bogie centres from a car's middle, m
constexpr double AxleX = 1.05;        // axles from a bogie's centre
constexpr double DoorLeafX = 0.31;        // a shut door leaf's middle from the doorway's (the two meet edge to edge)
}

ALyudTrain::ALyudTrain()
{
	PrimaryActorTick.bCanEverTick = true;
	// the cars move before physics and before the player's character (it is made to tick after this actor), so the
	// character's movement base carries someone standing in a car in the same frame
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	Tags.Add(TEXT("NoGrass"));
	Tags.Add(TEXT("NoTree"));
}

void ALyudTrain::Setup(ULyudRailwaySubsystem* InRailway, int32 InIndex)
{
	Railway = InRailway;
	Index = InIndex;
	// the kit's sockets (blender/railway/rail_kit.py writes Content/Railway/kit.json)
	FString Text;
	TSharedPtr<FJsonObject> Kit;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Railway/kit.json"))))
	{
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Kit);
	}
	const TSharedPtr<FJsonObject> Car = Kit.IsValid() ? Kit->GetObjectField(TEXT("car")) : nullptr;
	if (Car.IsValid())
	{
		CarLength = Car->GetNumberField(TEXT("length"));
	}
	TSharedPtr<FJsonObject> Built;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Railway->BuiltJson), Built);
	if (Built.IsValid())
	{
		NumCars = int32(Built->GetObjectField(TEXT("train"))->GetNumberField(TEXT("cars")));
	}
	for (int32 C = 0; C < NumCars; C++)
	{
		BuildCar(C);
	}
	// seats and doors from the kit, per car (car 1 runs turned round: its seats mirror)
	if (Car.IsValid())
	{
		for (int32 C = 0; C < NumCars; C++)
		{
			const double Turn = C % 2 ? -1.0 : 1.0;
			for (const TSharedPtr<FJsonValue>& V : Car->GetArrayField(TEXT("seats")))
			{
				const TSharedPtr<FJsonObject> S = V->AsObject();
				const FVector P = KitToUE(S->GetNumberField(TEXT("x")), S->GetNumberField(TEXT("y")), S->GetNumberField(TEXT("z")));
				const FVector Face = KitToUE(0.0, S->GetNumberField(TEXT("face_y")), 0.0).GetSafeNormal();
				FSeat Seat;
				Seat.Car = C;
				Seat.Local = FTransform(FRotationMatrix::MakeFromXZ(Face * Turn, FVector::UpVector).Rotator(), P * FVector(Turn, Turn, 1.0));
				Seats.Add(Seat);
			}
		}
	}
	Wake = NewObject<ULyudTrainWake>(this, TEXT("Wake"));
	Wake->SetupAttachment(RootComponent);
	Wake->RegisterComponent();
	AddInstanceComponent(Wake);
	// how far each sound carries (no attenuation means heard at full strength everywhere, the club included): the
	// running gear's loops fade out over ~500 m and lose their top, the joints' ta-tan ~300 m, the horn ~2.5 km
	auto Atten = [&](float Full, float Falloff)
	{
		USoundAttenuation* At = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& A = At->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(Full, 0.f, 0.f);
		A.FalloffDistance = Falloff;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = Full * 2.f;
		A.LPFRadiusMax = Falloff;
		return At;
	};
	RunAtten = Atten(1500.f, 50000.f);
	JointAtten = Atten(800.f, 30000.f);
	HornAtten = Atten(3000.f, 250000.f);
	auto Loop = [&](const TCHAR* Sound, const TCHAR* Name)
	{
		UAudioComponent* A = NewObject<UAudioComponent>(this, Name);
		A->SetSound(RailSound(Sound));
		A->bOverrideAttenuation = false;
		A->AttenuationSettings = RunAtten;
		A->bAutoActivate = false;
		A->SetupAttachment(CarRoots.Num() ? CarRoots[0].Get() : RootComponent.Get());
		A->RegisterComponent();
		A->SetRelativeLocation(FVector(BogieX * 100.0, 0.0, 60.0));
		AddInstanceComponent(A);
		return A;
	};
	Motor = Loop(TEXT("motor_01"), TEXT("Motor"));
	Wheels = Loop(TEXT("roll_01"), TEXT("Wheels"));
	for (const TCHAR* N : { TEXT("joint_01"), TEXT("joint_02"), TEXT("joint_03"), TEXT("horn_01"), TEXT("door_01"), TEXT("door_02") })
	{
		Sounds.Add(N, RailSound(N));
	}
	// hidden until Place shows it, its floors off with it: bWasVisible was left true, so a train out on the line at the
	// start (a game loaded on the ride, a session begun mid-run) stayed invisible, floors solid, until its next tunnel
	SetActorHiddenInGame(true);
	for (UBoxComponent* B : Floors)
	{
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	bWasVisible = false;
}

void ALyudTrain::BuildCar(int32 C)
{
	USceneComponent* Root = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Car%d"), C));
	Root->SetMobility(EComponentMobility::Movable);
	Root->SetupAttachment(RootComponent);
	Root->RegisterComponent();
	AddInstanceComponent(Root);
	CarRoots.Add(Root);
	FCar Car;
	Car.Root = Root;
	Cars.Add(Car);
	// car 1 runs turned round (its cab at the train's other end)
	const FRotator Turn(0.0, C % 2 ? 180.0 : 0.0, 0.0);
	auto Piece = [&](const TCHAR* Name, const FVector& At, const FRotator& R, bool bShadow = true) -> UStaticMeshComponent*
	{
		UStaticMesh* M = LyudRailMat::KitMesh(Name);
		if (!M)
		{
			return nullptr;
		}
		UStaticMeshComponent* S = NewObject<UStaticMeshComponent>(this);
		S->SetMobility(EComponentMobility::Movable);
		S->SetStaticMesh(M);
		LyudRailMat::Dress(this, S, Mats);
		S->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		S->SetCastShadow(bShadow);
		S->LightingChannels.bChannel0 = true;
		S->LightingChannels.bChannel1 = true;
		// the train moves every frame: out of Lumen's cards and the distance fields (perf checklist: movers out of Lumen)
		S->bAffectDynamicIndirectLighting = false;
		S->bAffectDistanceFieldLighting = false;
		S->SetupAttachment(Root);
		S->RegisterComponent();
		S->SetRelativeLocationAndRotation(At, R);
		AddInstanceComponent(S);
		return S;
	};
	UStaticMeshComponent* Body = Piece(TEXT("SM_RL_Car"), FVector::ZeroVector, Turn);
	if (!Body)
	{
		// the kit isn't imported: a plain box the train's size so the line still works
		UStaticMeshComponent* B = NewObject<UStaticMeshComponent>(this);
		B->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		B->SetupAttachment(Root);
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->bAffectDynamicIndirectLighting = false;
		B->bAffectDistanceFieldLighting = false;
		B->RegisterComponent();
		B->SetRelativeLocation(FVector(0, 0, 250.0));
		B->SetRelativeScale3D(FVector(CarLength, 2.8, 2.9));
		AddInstanceComponent(B);
		Bodies.Add(B);
		return;
	}
	Bodies.Add(Body);
	LiveryParts.Add(Body);
	UStaticMeshComponent* Glass = Piece(TEXT("SM_RL_CarGlass"), FVector::ZeroVector, Turn, false);
	UStaticMeshComponent* Trim = Piece(TEXT("SM_RL_CarTrim"), FVector::ZeroVector, Turn);
	if (Trim)
	{
		LiveryParts.Add(Trim);
	}
	Piece(TEXT("SM_RL_Underframe"), FVector::ZeroVector, Turn);
	UStaticMeshComponent* Inside = Piece(TEXT("SM_RL_CarInterior"), FVector::ZeroVector, Turn, false);
	for (const double Bx : { -BogieX, BogieX })
	{
		Piece(TEXT("SM_RL_Bogie"), FVector(Bx * 100.0, 0.0, 0.0), FRotator::ZeroRotator);
	}
	if (C == 0)
	{
		Piece(TEXT("SM_RL_Pantograph"), FVector(280.0, 0.0, 395.0), FRotator::ZeroRotator);
	}
	if (C + 1 < NumCars)
	{
		Piece(TEXT("SM_RL_Gangway"), FVector(-(CarLength + CarGap) * 50.0, 0.0, 0.0), FRotator::ZeroRotator, false);
	}
	// glass, the lamps and the lit signs on the game's own materials (driven by day and night)
	auto Swap = [&](UStaticMeshComponent* S, const TCHAR* Contains, UMaterialInterface* M)
	{
		if (!S || !M)
		{
			return;
		}
		const TArray<FName> Names = S->GetMaterialSlotNames();
		for (int32 I = 0; I < Names.Num(); I++)
		{
			if (Names[I].ToString().Contains(Contains))
			{
				S->SetMaterial(I, M);
			}
		}
	};
	Swap(Glass, TEXT("glass"), LyudRailMat::Get(this, TEXT("glass"), Mats));
	Swap(Trim, TEXT("glass"), LyudRailMat::Get(this, TEXT("glass"), Mats));
	// the inside's own panes (the cab partition's windows, the gangway door's)
	Swap(Inside, TEXT("glass"), LyudRailMat::Get(this, TEXT("glass"), Mats));
	// the inside's baked shade (rail_kit.py bake_ao, the mesh's vertex colour): the train moves, so it is out of Lumen
	// and its inside casts no shadows; M_TR_Surface multiplies by the shade where VertexAO = 1. The train's own
	// surface MIDs only (its cache): meshes without vertex colours (the body, the leaves) read white, unchanged
	for (const TPair<FName, TObjectPtr<UMaterialInterface>>& Entry : Mats)
	{
		if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Entry.Value.Get()); Mid && Entry.Key.ToString().StartsWith(TEXT("tx_")))
		{
			Mid->SetScalarParameterValue(TEXT("VertexAO"), 1.f);
		}
	}
	UMaterialInstanceDynamic* Lamp = LyudRailMat::Glow(this, FLinearColor(1.f, 0.78f, 0.5f), 2.f);
	UMaterialInstanceDynamic* Head = LyudRailMat::Glow(this, FLinearColor(1.f, 0.95f, 0.82f), 0.f);
	UMaterialInstanceDynamic* Tail = LyudRailMat::Glow(this, FLinearColor(1.f, 0.05f, 0.02f), 0.f);
	UMaterialInstanceDynamic* Sign = LyudRailMat::Glow(this, FLinearColor(0.98f, 0.95f, 0.85f), 1.5f);
	Swap(Inside, TEXT("RL_lamp"), Lamp);
	Swap(Trim, TEXT("RL_head"), Head);
	Swap(Trim, TEXT("RL_tail"), Tail);
	Swap(Trim, TEXT("RL_sign"), Sign);
	FCarMats CM;
	CM.Lamp = Lamp;
	CM.Head = Head;
	CM.Tail = Tail;
	CM.Sign = Sign;
	CarMats.Add(CM);
	KeepMats.Append({ Lamp, Head, Tail, Sign });   // the struct above isn't seen by the GC
	// warm light in the car (three lamps' worth), the headlamp's beam at the cab end
	for (const double Lx : { -5.0, 0.0, 5.0 })
	{
		UPointLightComponent* P = NewObject<UPointLightComponent>(this);
		P->SetupAttachment(Root);
		P->SetMobility(EComponentMobility::Movable);
		P->SetLightColor(FLinearColor(1.f, 0.78f, 0.52f));
		P->SetIntensityUnits(ELightUnits::Lumens);
		P->SetIntensity(0.f);
		P->SetAttenuationRadius(650.f);
		P->SetSourceRadius(20.f);
		P->SetCastShadows(false);
		P->LightingChannels.bChannel0 = true;
		P->LightingChannels.bChannel1 = true;
		P->RegisterComponent();
		P->SetRelativeLocation(FVector(Lx * 100.0, 0.0, 330.0));
		AddInstanceComponent(P);
		CabinLights.Add(P);
	}
	USpotLightComponent* Spot = NewObject<USpotLightComponent>(this);
	Spot->SetupAttachment(Root);
	Spot->SetMobility(EComponentMobility::Movable);
	Spot->SetLightColor(FLinearColor(1.f, 0.93f, 0.8f));
	Spot->SetIntensityUnits(ELightUnits::Lumens);
	Spot->SetIntensity(0.f);
	Spot->SetAttenuationRadius(9000.f);
	Spot->SetOuterConeAngle(14.f);
	Spot->SetInnerConeAngle(6.f);
	Spot->SetCastShadows(false);
	Spot->LightingChannels.bChannel1 = true;
	Spot->RegisterComponent();
	// the cab end: +X for car 0, -X for car 1 (turned)
	const double CabX = (C % 2 ? -1.0 : 1.0) * (CarLength * 50.0 + 15.0);
	Spot->SetRelativeLocationAndRotation(FVector(CabX, 0.0, 160.0), FRotator(-3.0, C % 2 ? 180.0 : 0.0, 0.0));
	AddInstanceComponent(Spot);
	HeadLights.Add(Spot);
	// door leaves: two per doorway, both sides (the kit's leaf faces Blender +Y = world -Y)
	const double Hw = 1.40 - 0.03;
	for (const double Dx : { -4.55, 4.55 })
	{
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			FDoor D;
			D.Car = C;
			D.X = Dx * (C % 2 ? -1.0 : 1.0);
			D.Side = Side;
			for (int32 E = -1; E <= 1; E += 2)
			{
				UStaticMeshComponent* Leaf = Piece(TEXT("SM_RL_DoorLeaf"), FVector((D.X + E * DoorLeafX) * 100.0, Side * Hw * 100.0, 115.0),
					FRotator(0.0, Side > 0 ? 180.0 : 0.0, 0.0), false);
				(E < 0 ? D.LeafA : D.LeafB) = Leaf;
				if (Leaf)
				{
					LiveryParts.Add(Leaf);
				}
			}
			Doors.Add(D);
		}
	}
	// collision: the floor, the walls between the doorways, the ends, the roof (so the player can ride inside)
	auto Box = [&](const FVector& Centre, const FVector& Half)
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(Root);
		B->SetBoxExtent(Half);
		B->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		B->SetCanEverAffectNavigation(false);
		B->RegisterComponent();
		B->SetRelativeLocation(Centre);
		AddInstanceComponent(B);
		Floors.Add(B);
	};
	const double HalfL = CarLength * 50.0;
	Box(FVector(0.0, 0.0, 105.0), FVector(HalfL, 137.0, 10.0));
	Box(FVector(0.0, 0.0, 420.0), FVector(HalfL, 140.0, 20.0));
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		// wall pieces round the doorways at -4.55 and +4.55 (1.2 m wide)
		const double Edges[] = { -HalfL, -515.0, -395.0, 395.0, 515.0, HalfL };
		for (int32 K = 0; K < 6; K += 2)
		{
			Box(FVector((Edges[K] + Edges[K + 1]) * 0.5, Side * 137.0, 260.0), FVector((Edges[K + 1] - Edges[K]) * 0.5, 4.0, 140.0));
		}
	}
	// the doorways' shut leaves: a box each, solid while the doors are shut (UpdateDoors), so nobody walks out of a
	// moving car through them into the sea (the leaves are meshes without collision)
	for (FDoor& D : Doors)
	{
		if (D.Car != C)
		{
			continue;
		}
		UBoxComponent* G = NewObject<UBoxComponent>(this);
		G->SetupAttachment(Root);
		G->SetBoxExtent(FVector(60.0, 4.0, 140.0));
		G->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		G->SetCanEverAffectNavigation(false);
		G->RegisterComponent();
		G->SetRelativeLocation(FVector(D.X * 100.0, D.Side * 137.0, 260.0));
		AddInstanceComponent(G);
		D.Gate = G;
	}
	for (int32 E = -1; E <= 1; E += 2)
	{
		// the end toward a neighbouring car (car C couples to C + 1 at -X and to C - 1 at +X) has the gangway's door:
		// 0.9 m wide, 2 m high, the wall round it
		const bool bGangway = E < 0 ? C + 1 < NumCars : C > 0;
		if (!bGangway)
		{
			Box(FVector(E * (HalfL - 4.0), 0.0, 260.0), FVector(4.0, 140.0, 140.0));
			continue;
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Box(FVector(E * (HalfL - 4.0), Side * 95.0, 260.0), FVector(4.0, 45.0, 140.0));
		}
		Box(FVector(E * (HalfL - 4.0), 0.0, 357.5), FVector(4.0, 50.0, 42.5));
		if (E < 0)
		{
			// over the gap to the next car: the gangway's floor plate and the bellows' sides (carried with this car)
			const double Gx = -(HalfL + CarGap * 50.0);
			Box(FVector(Gx, 0.0, 105.0), FVector(CarGap * 50.0 + 12.0, 46.0, 10.0));
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				Box(FVector(Gx, Side * 50.0, 215.0), FVector(CarGap * 50.0 + 12.0, 4.0, 100.0));
			}
		}
	}
}

FTransform ALyudTrain::CarFrame(double S) const
{
	// a car's middle at S along the line, pitched to the rail heads under its two bogies
	const FVector A = Railway->LineToWorld(S - BogieX, 0.0, 0.0), B = Railway->LineToWorld(S + BogieX, 0.0, 0.0);
	const FVector Mid = (A + B) * 0.5;
	return FTransform(FRotationMatrix::MakeFromXZ(B - A, FVector::UpVector).Rotator(), Mid);
}

void ALyudTrain::ApplyLivery(bool bYellow)
{
	bYellowLivery = bYellow;
	UMaterialInterface* Yellow = bYellow ? LyudRailMat::Get(this, TEXT("arrow_yellow"), Mats) : nullptr;
	UMaterialInterface* Band = bYellow ? LyudRailMat::Get(this, TEXT("arrow_band"), Mats) : nullptr;
	for (UStaticMeshComponent* S : LiveryParts)
	{
		if (!S)
		{
			continue;
		}
		const TArray<FName> Names = S->GetMaterialSlotNames();
		for (int32 I = 0; I < Names.Num(); I++)
		{
			const FString N = Names[I].ToString();
			// null takes the override off: the kit's own paint shows again
			if (N.Contains(TEXT("RL_cream")) || N.Contains(TEXT("RL_green")))
			{
				S->SetMaterial(I, Yellow);
			}
			else if (N.Contains(TEXT("RL_orange")))
			{
				S->SetMaterial(I, Band);
			}
		}
	}
}

void ALyudTrain::Place(const FLyudTrainInfo& InInfo, float DeltaSeconds)
{
	const FLyudTrainInfo Prev = Info;
	Info = InInfo;
	if (Info.bYellowArrow != bYellowLivery)
	{
		ApplyLivery(Info.bYellowArrow);
	}
	bool bAboard = Rider.IsValid();
	if (!bAboard && !Info.bVisible)
	{
		// hidden (the tunnel, the haze) with nobody known aboard: somebody put straight into a car (a game saved on the
		// ride and loaded, a teleport) is aboard too. Unnoticed, the cars stayed hidden without their floors and the
		// player fell through the line.
		if (ACharacter* Body = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			const FVector BodyAt = Body->GetActorLocation();
			for (int32 K = 0; K < Cars.Num() && !bAboard; K++)
			{
				const double Along = Info.S + (double(Cars.Num() - 1) * 0.5 - K) * (CarLength + CarGap);
				const FVector InCar = CarFrame(Along).InverseTransformPosition(BodyAt);
				bAboard = FMath::Abs(InCar.X) < CarLength * 50.0 && FMath::Abs(InCar.Y) < 135.0 && InCar.Z > 100.0 && InCar.Z < 400.0;
			}
			if (bAboard)
			{
				Rider = Body;
			}
		}
	}
	const bool bShow = Info.bVisible || bAboard;
	// (or placed afresh after a load: the clock was set back to the save's, the cars jump back along the line; carried by
	// that jump, a rider just put on his saved spot landed metres behind it, in a wall or off the last car)
	const bool bJustShown = bShow && (!bWasVisible || bPlaceAfresh);
	bPlaceAfresh = false;
	if (bShow != bWasVisible)
	{
		SetActorHiddenInGame(!bShow);
		for (UBoxComponent* B : Floors)
		{
			B->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
		for (const FDoor& D : Doors)
		{
			if (UBoxComponent* G = D.Gate.Get())
			{
				const bool bShut = D.Side >= 0 || DoorOpen < 0.5f;
				G->SetCollisionEnabled(bShow && bShut ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			}
		}
		bWasVisible = bShow;
	}
	// the cars along the line (car 0 leads outbound); hidden (nobody aboard), only where they are along it: moving ~35
	// components a car for nothing is skipped, they're placed again on the frame the train shows
	// far from the camera with nobody aboard, the cars move 20 (beyond 300 m) or 10 (beyond 1.5 km) times a second, as the
	// cable car's cabins do: a step of a metre or two there is a pixel or so, and each move carries ~35 components a car
	bool bPlaceNow = true;
	if (bShow && bCarsPlaced && !bJustShown && !bAboard && Cars.Num() > 0 && Cars[Cars.Num() / 2].Root)
	{
		const APlayerCameraManager* PlaceCam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const double CamDistSq = PlaceCam ? FVector::DistSquared(Cars[Cars.Num() / 2].Root->GetComponentLocation(), PlaceCam->GetCameraLocation()) : 0.0;
		const float PlaceEvery = CamDistSq < FMath::Square(30000.0) ? 0.f : CamDistSq < FMath::Square(150000.0) ? 0.05f : 0.1f;
		CarsUnplaced += DeltaSeconds;
		bPlaceNow = CarsUnplaced >= PlaceEvery;
	}
	if (bPlaceNow)
	{
		CarsUnplaced = 0.f;
	}
	// cars left behind on a skipped frame are placed on the next placing one even if the train has stopped since
	const bool bWereBehind = bCarsBehind;
	bCarsBehind = false;
	TArray<FTransform>& Old = OldCars;
	Old.Reset();
	for (int32 C = 0; C < Cars.Num(); C++)
	{
		const double Off = (double(Cars.Num() - 1) * 0.5 - C) * (CarLength + CarGap);
		const double WasS = Cars[C].S;
		Cars[C].S = Info.S + Off;
		if (bShow && bCarsPlaced && !bJustShown && Cars[C].S == WasS && !bWereBehind)
		{
			// standing (a halt's dwell, laid up): already there, no two line lookups and ~35 child transforms a car
			Old.Add(Cars[C].Root->GetComponentTransform());
			continue;
		}
		if (bShow && bCarsPlaced && !bJustShown && !bPlaceNow)
		{
			// far: left where it was this frame
			Old.Add(Cars[C].Root->GetComponentTransform());
			bCarsBehind = true;
			continue;
		}
		if (bShow)
		{
			const FTransform T = CarFrame(Cars[C].S);
			// just shown: the roots are where the train was hidden, nothing to carry the player by
			Old.Add(bJustShown ? T : Cars[C].Root->GetComponentTransform());
			Cars[C].Root->SetWorldTransform(T, false, nullptr, bJustShown ? ETeleportType::TeleportPhysics : ETeleportType::None);
		}
	}
	bCarsPlaced |= bShow;
	if (!bShow)
	{
		// gone into the tunnel or the haze: its loops stop with it (they kept playing from the tunnel's end, under the
		// club)
		for (UAudioComponent* A : { Motor.Get(), Wheels.Get() })
		{
			if (A && A->IsPlaying())
			{
				A->Stop();
			}
		}
		LastS = Info.S;
		return;
	}
	CarryPlayer(Old);
	UpdateDoors(DeltaSeconds);
	UpdateLights();
	UpdateSound(DeltaSeconds, Prev);
	// the wheels in the water (wake and spray). Standing, or far past what the wake, the hiss and the gulls (600 m) ask
	// of it, with nothing of it left to draw: no line lookups and sea samples for each of the train's wheels every frame
	bool bWakeRests = false;
	if (Wake && Wake->IsIdle() && Cars.Num() > 0 && Cars[Cars.Num() / 2].Root)
	{
		const APlayerCameraManager* WakeCam = UGameplayStatics::GetPlayerCameraManager(this, 0);
		const FVector CamAt = WakeCam ? WakeCam->GetCameraLocation() : FVector::ZeroVector;
		bWakeRests = FMath::Abs(Info.Speed) < 0.1f
			|| FVector::DistSquared(Cars[Cars.Num() / 2].Root->GetComponentLocation(), CamAt) > FMath::Square(90000.0);
	}
	if (Wake && !bWakeRests)
	{
		TArray<FVector>& Pts = WakeWheels;
		Pts.Reset();
		const int32 Lead = Info.Dir >= 0 ? 0 : Cars.Num() - 1;
		for (int32 K = 0; K < Cars.Num(); K++)
		{
			const int32 C = Info.Dir >= 0 ? K : Cars.Num() - 1 - K;
			for (const double Bx : { BogieX, -BogieX })
			{
				for (const double Ax : { AxleX, -AxleX })
				{
					Pts.Add(Railway->LineToWorld(Cars[C].S + Info.Dir * (Bx + Ax), 0.0, 0.0));
				}
			}
		}
		(void)Lead;
		Wake->Feed(Pts, Railway->LineDir(Info.S) * Info.Speed * 100.0, DeltaSeconds);
	}
	UpdateGulls(DeltaSeconds);
	LastS = Info.S;
}

void ALyudTrain::CarryPlayer(const TArray<FTransform>& Old)
{
	// Riding as games do it: a character standing on a car's floor has that floor as its movement base, and
	// CharacterMovement moves it with the base (position and yaw) before its own move, keeping its walking velocity
	// relative to the car. That needs the cars placed before the character ticks: this actor ticks pre-physics and
	// the player's character is made to tick after it. Only off the floor (a jump, a stumble) is the player moved here,
	// with the car, so the car doesn't run out from under them; never both, or the rider slides along at the train's
	// speed (as the first version did: it moved the player and the base moved them again).
	ACharacter* Char = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// the player is another pawn (flies as a bird): the body they left aboard rides on. Nobody plays it, so it has no
	// movement of its own and no base carries it: it is moved with its car by hand below. (Before, the train kept the
	// last rider for good in this case, never hid again, and the body hung over the sea where the car had been.)
	bool bAway = false;
	if (!Char)
	{
		Char = Cast<ACharacter>(Rider.Get());
		bAway = Char != nullptr;
	}
	if (!Char)
	{
		Rider.Reset();
		return;
	}
	if (!bAway && TickOrderFor != Char)
	{
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			Move->AddTickPrerequisiteActor(this);
		}
		Char->AddTickPrerequisiteActor(this);
		TickOrderFor = Char;
	}
	const FVector P = Char->GetActorLocation();
	int32 InCar = -1;
	for (int32 C = 0; C < Cars.Num() && C < Old.Num(); C++)
	{
		const FVector L = Old[C].InverseTransformPosition(P);
		// in the car, or in its half of a gangway (toward a coupled neighbour)
		const double Reach = CarLength * 50.0 + ((L.X < 0.0 ? C + 1 < Cars.Num() : C > 0) ? CarGap * 50.0 : -5.0);
		if (FMath::Abs(L.X) < Reach && FMath::Abs(L.Y) < 135.0 && L.Z > 100.0 && L.Z < 400.0)
		{
			InCar = C;
			break;
		}
	}
	if (InCar < 0)
	{
		Rider.Reset();
		return;
	}
	Rider = Char;
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Char); Hero && Hero->IsSeated())
	{
		return;
	}
	// (GetMovementBase is deprecated; the base object is a component when it is one of ours)
	const UActorComponent* Base = Cast<UActorComponent>(Char->GetMovementBaseObject());
	if (!bAway && Base && Base->GetOwner() == this)
	{
		return;
	}
	const FTransform& Now = Cars[InCar].Root->GetComponentTransform();
	const FVector NewP = Now.TransformPosition(Old[InCar].InverseTransformPosition(P));
	if (!NewP.Equals(P, 0.01))
	{
		Char->SetActorLocation(NewP, false, nullptr, ETeleportType::TeleportPhysics);
		const float Turn = Now.Rotator().Yaw - Old[InCar].Rotator().Yaw;
		if (FMath::Abs(Turn) > 0.001f)
		{
			Char->AddActorWorldRotation(FRotator(0.f, Turn, 0.f));
			if (AController* C = Char->GetController())
			{
				C->SetControlRotation(C->GetControlRotation() + FRotator(0.f, Turn, 0.f));
			}
		}
	}
}

void ALyudTrain::UpdateDoors(float DeltaSeconds)
{
	const float Target = Info.bDoorsOpen ? 1.f : 0.f;
	const float Was = DoorOpen;
	DoorOpen = FMath::FInterpConstantTo(DoorOpen, Target, DeltaSeconds, 1.f / 1.6f);
	if (Was == DoorOpen && !bDoorsInit)
	{
		return;
	}
	bDoorsInit = false;
	if ((Was == 0.f && DoorOpen > 0.f) || (Was == 1.f && DoorOpen < 1.f))
	{
		const bool bOpening = DoorOpen > Was;
		if (USoundBase* S = Sounds.FindRef(bOpening ? TEXT("door_01") : TEXT("door_02")))
		{
			// at the player's volume sliders (played straight, not through the soundscape)
			const ULyudSoundscapeSubsystem* DoorScape = ULyudSoundscapeSubsystem::Get(this);
			const float DoorVolume = 0.7f * (DoorScape ? DoorScape->MasterVolume * DoorScape->EffectsVolume : 1.f);
			for (int32 C = 0; C < Cars.Num(); C++)
			{
				UGameplayStatics::PlaySoundAtLocation(this, S, Cars[C].Root->GetComponentLocation() + FVector(0, -100.0, 200.0), DoorVolume, 1.f, 0.f, JointAtten);
			}
		}
	}
	const float E = DoorOpen * DoorOpen * (3.f - 2.f * DoorOpen);
	// the halts' platforms are on the line's south side (world -Y): only those leaves open
	for (const FDoor& D : Doors)
	{
		const float Open = D.Side < 0 ? E : 0.f;
		const double Hw = 1.40 - 0.03;
		if (UBoxComponent* G = D.Gate.Get())
		{
			const ECollisionEnabled::Type Want = Open < 0.5f ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision;
			if (G->GetCollisionEnabled() != Want)
			{
				G->SetCollisionEnabled(Want);
			}
		}
		if (UStaticMeshComponent* A = D.LeafA.Get())
		{
			A->SetRelativeLocation(FVector((D.X - DoorLeafX - 0.60 * Open) * 100.0, D.Side * Hw * 100.0, 115.0));
		}
		if (UStaticMeshComponent* B = D.LeafB.Get())
		{
			B->SetRelativeLocation(FVector((D.X + DoorLeafX + 0.60 * Open) * 100.0, D.Side * Hw * 100.0, 115.0));
		}
	}
	// the doorway's collision: the side wall boxes leave the openings free, each doorway's Gate (BuildCar) shuts it
}

void ALyudTrain::UpdateLights()
{
	if (!Sky.IsValid())
	{
		TActorIterator<ALyudSky> It(GetWorld());
		if (It)
		{
			Sky = *It;
		}
	}
	const ALyudSky* S = Cast<ALyudSky>(Sky.Get());
	const float Alt = S ? S->SunAltitude() : 20.f;
	const float Dark = FMath::Clamp((4.f - Alt) / 8.f, 0.f, 1.f);       // 0 day .. 1 night
	const float Dusk = FMath::Clamp((12.f - Alt) / 14.f, 0.f, 1.f);
	const int32 LeadCar = Info.Dir >= 0 ? 0 : Cars.Num() - 1;
	// a hundredth of the twilight is about a one per cent step of the lamps' brightness, too small to see; the full day
	// and night values (0 and 1) are always reached exactly
	auto Near = [](float Now, float Was) { return Now == Was || (FMath::Abs(Now - Was) < 0.01f && Now > 0.f && Now < 1.f); };
	if (LeadCar == LitLead && CarMats.Num() == LitCars && Near(Dusk, LitDusk) && Near(Dark, LitDark))
	{
		return;
	}
	LitDusk = Dusk;
	LitDark = Dark;
	LitLead = LeadCar;
	LitCars = CarMats.Num();
	for (UPointLightComponent* L : CabinLights)
	{
		L->SetIntensity(150.f + 520.f * Dusk + 600.f * Dark);
	}
	for (int32 C = 0; C < CarMats.Num(); C++)
	{
		const bool bLead = C == LeadCar;
		const FCarMats& M = CarMats[C];
		if (M.Lamp)
		{
			// at night the lamps must read through the windows from out on the water
			M.Lamp->SetScalarParameterValue(TEXT("Intensity"), 1.f + 3.f * Dusk + 9.f * Dark);
		}
		if (M.Head)
		{
			M.Head->SetScalarParameterValue(TEXT("Intensity"), bLead ? 8.f + 12.f * Dark : 0.f);
		}
		if (M.Tail)
		{
			M.Tail->SetScalarParameterValue(TEXT("Intensity"), bLead ? 0.f : 18.f);
		}
		if (M.Sign)
		{
			M.Sign->SetScalarParameterValue(TEXT("Intensity"), 1.f + 5.f * Dusk);
		}
		if (HeadLights.IsValidIndex(C))
		{
			HeadLights[C]->SetIntensity(bLead ? 5000.f * Dusk : 0.f);
		}
	}
}

void ALyudTrain::UpdateSound(float DeltaSeconds, const FLyudTrainInfo& Prev)
{
	const float Speed = FMath::Abs(Info.Speed);
	// a listener indoors (the club, a flat) hears the train faintly through the walls, aboard it fully
	// (and at the player's volume sliders: the train's sounds play straight, not through the soundscape, so nothing else
	// applies the master and effects levels to them)
	const ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
	const float Sliders = Scape ? Scape->MasterVolume * Scape->EffectsVolume : 1.f;
	float Through = Sliders;
	if (!Rider.IsValid() && Scape)
	{
		Through *= FMath::Lerp(0.06f, 1.f, Scape->GetOutdoors());
	}
	// each setter sends a command to the audio thread: only when the value moved enough to be heard (standing at a
	// halt or running at line speed, nothing moves)
	auto Send = [](UAudioComponent* A, float Volume, float Pitch, float& SentVolume, float& SentPitch)
	{
		if (FMath::Abs(Volume - SentVolume) > 0.004f)
		{
			SentVolume = Volume;
			A->SetVolumeMultiplier(Volume);
		}
		if (FMath::Abs(Pitch - SentPitch) > 0.002f)
		{
			SentPitch = Pitch;
			A->SetPitchMultiplier(Pitch);
		}
	};
	if (Motor)
	{
		// out of service it was at volume 0 and kept playing: stopped instead
		if (!Info.bInService)
		{
			if (Motor->IsPlaying())
			{
				Motor->Stop();
			}
		}
		else
		{
			Send(Motor, Through * (0.12f + 0.5f * FMath::Min(1.f, Speed / 8.f)), 0.45f + Speed / 16.f * 1.25f, SentMotorVolume, SentMotorPitch);
			if (!Motor->IsPlaying())
			{
				Motor->Play();
			}
		}
	}
	if (Wheels)
	{
		// the rolling is silent standing still (a halt's dwell, the depot): stopped there, started again as it moves off
		if (Speed < 0.02f)
		{
			if (Wheels->IsPlaying())
			{
				Wheels->Stop();
			}
		}
		else if (Wheels->IsPlaying() || (Info.bInService && Speed > 0.05f))
		{
			Send(Wheels, Through * FMath::Min(1.f, Speed / 10.f) * 0.8f, 0.7f + Speed / 16.f * 0.5f, SentWheelsVolume, SentWheelsPitch);
			if (!Wheels->IsPlaying())
			{
				Wheels->Play();
			}
		}
	}
	// ta-tan: each bogie over a rail joint
	if (Speed > 0.5f)
	{
		static const TCHAR* Joints[] = { TEXT("joint_01"), TEXT("joint_02"), TEXT("joint_03") };
		for (int32 C = 0; C < Cars.Num(); C++)
		{
			for (const double Bx : { -BogieX, BogieX })
			{
				const double Now = Cars[C].S + Bx, Before = Now - (Info.S - LastS);
				if (FMath::FloorToDouble(Now / JointM) != FMath::FloorToDouble(Before / JointM))
				{
					if (USoundBase* S = Sounds.FindRef(Joints[(C * 2 + (Bx > 0 ? 1 : 0)) % 3]))
					{
						UGameplayStatics::PlaySoundAtLocation(this, S, Railway->LineToWorld(Now, 0.0, 0.3), Through * FMath::Clamp(Speed / 12.f, 0.25f, 1.f),
							0.9f + Speed / 60.f, 0.f, JointAtten);
					}
				}
			}
		}
	}
	// the horn: coming out of the tunnel, and leaving a halt
	const bool bAppear = Info.bVisible && !Prev.bVisible && Info.Dir > 0 && Info.S < 400.0;
	const bool bLeave = Prev.Stop >= 0 && Info.Stop < 0;
	if ((bAppear || bLeave) && Sounds.FindRef(TEXT("horn_01")))
	{
		const int32 Lead = Info.Dir >= 0 ? 0 : Cars.Num() - 1;
		UGameplayStatics::PlaySoundAtLocation(this, Sounds.FindRef(TEXT("horn_01")), Cars[Lead].Root->GetComponentLocation() + FVector(0, 0, 350.0),
			FMath::Max(Through, 0.15f * Sliders), 1.f, 0.f, HornAtten);
	}
}

void ALyudTrain::UpdateGulls(float DeltaSeconds)
{
	// a few gulls follow the train over the sea by day, calling, as gulls follow a ferry; near the camera only
	APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamP = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
	const int32 Tail = Info.Dir >= 0 ? Cars.Num() - 1 : 0;
	const FVector Rear = Cars[Tail].Root->GetComponentLocation();
	const ALyudSky* S = Cast<ALyudSky>(Sky.Get());
	const bool bDay = !S || S->SunAltitude() > -2.f;
	const bool bWant = bDay && Info.bInService && FMath::Abs(Info.Speed) > 2.f && Wake && Wake->GetWetness() > 0.05f
		&& FVector::Dist(Rear, CamP) < 60000.f;
	if (!bWant)
	{
		GullAway = FMath::Min(GullAway + DeltaSeconds, 30.f);
	}
	else
	{
		GullAway = 0.f;
	}
	// the three gulls' bodies, clips and calls load in the background first (the same folders the bird life asks for):
	// the flock is made once they are in memory, not with LoadObjects on the spot at the train's first pass
	bool bGullsLoaded = bWant && Gulls.Num() == 0;
	if (bGullsLoaded)
	{
		for (const TCHAR* Folder : { TEXT("/Game/Birds/HerringGull"), TEXT("/Game/Birds/BlackHeadedGull"), TEXT("/Game/Birds/CommonGull") })
		{
			bGullsLoaded &= ULyudPrefetch::FolderReady(this, Folder, TEXT("_Hero"));
		}
	}
	if (bGullsLoaded)
	{
		static const FName Species[] = { TEXT("HerringGull"), TEXT("BlackHeadedGull"), TEXT("HerringGull"), TEXT("CommonGull"), TEXT("BlackHeadedGull") };
		for (int32 I = 0; I < 5; I++)
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			P.bDeferConstruction = true;
			const FVector At = Rear + FVector(FMath::FRandRange(-3000.f, 3000.f), FMath::FRandRange(-2500.f, 2500.f), FMath::FRandRange(1500.f, 2500.f));
			ABirdActor* B = GetWorld()->SpawnActor<ABirdActor>(ABirdActor::StaticClass(), FTransform(At), P);
			if (B)
			{
				B->Species = Species[I];
				B->InitialState = EBirdState::Glide;
				B->Seed = 7000 + I;
				B->FinishSpawning(FTransform(At));
				FGull G;
				G.Bird = B;
				G.Phase = I * 1.3f;
				G.Vel = FVector::ZeroVector;
				G.NextCall = FMath::FRandRange(2.f, 9.f);
				G.Offset = FVector(FMath::FRandRange(-900.f, 300.f), FMath::FRandRange(-1400.f, 1400.f), FMath::FRandRange(500.f, 1500.f));
				Gulls.Add(G);
			}
		}
	}
	if (Gulls.Num() == 0)
	{
		return;
	}
	const FVector Fwd = Railway->LineDir(Info.S) * (Info.Dir >= 0 ? 1.0 : -1.0);
	const FVector TrainV = Railway->LineDir(Info.S) * Info.Speed * 100.0;
	const float T = GetWorld()->GetTimeSeconds();
	bool bAllGone = true;
	for (int32 I = 0; I < Gulls.Num(); I++)
	{
		FGull& G = Gulls[I];
		ABirdActor* B = G.Bird.Get();
		if (!B)
		{
			continue;
		}
		FVector Target;
		if (GullAway > 0.f)
		{
			// they peel off and climb away, then go
			Target = B->GetActorLocation() + FVector(-Fwd.Y, Fwd.X, 0.0) * (I % 2 ? 4000.0 : -4000.0) + FVector(0, 0, 2500.0);
		}
		else
		{
			// hanging over the last car and its wake: slow figure-eights round a spot behind and above it
			const FVector Side(-Fwd.Y, Fwd.X, 0.0);
			Target = Rear - Fwd * (800.0 - G.Offset.X) + Side * G.Offset.Y + FVector(0, 0, G.Offset.Z)
				+ Side * 600.0 * FMath::Sin(T * 0.35f + G.Phase) + Fwd * 400.0 * FMath::Sin(T * 0.7f + G.Phase * 2.f)
				+ FVector(0, 0, 200.0 * FMath::Sin(T * 0.5f + G.Phase));
		}
		const FVector P = B->GetActorLocation();
		const FVector Want = TrainV * (GullAway > 0.f ? 0.3 : 1.0) + (Target - P) * 0.6;
		G.Vel = FMath::VInterpTo(G.Vel, Want.GetClampedToMaxSize(2600.0), DeltaSeconds, 1.5f);
		const FVector NewP = P + G.Vel * DeltaSeconds;
		const FVector Rel = G.Vel - TrainV * 0.0;
		const float Bank = FMath::Clamp(float(FVector::DotProduct((Want - G.Vel), FVector(-Rel.Y, Rel.X, 0.0).GetSafeNormal())) * 0.02f, -35.f, 35.f);
		B->SetActorLocationAndRotation(NewP, FRotator(FMath::Clamp(float(-G.Vel.Z * 0.02f), -20.f, 20.f), G.Vel.Rotation().Yaw, Bank));
		B->SetVelocity(G.Vel);
		// glide most of the time, a few wingbeats now and then
		const bool bFlap = FMath::Frac(T * 0.08f + G.Phase * 0.2f) < 0.22f || G.Vel.Z > 120.f;
		if (bFlap != G.bFlap)
		{
			B->SetState(bFlap ? EBirdState::Fly : EBirdState::Glide, 0.4f);
			G.bFlap = bFlap;
		}
		G.NextCall -= DeltaSeconds;
		if (G.NextCall <= 0.f && GullAway <= 0.f)
		{
			G.NextCall = FMath::FRandRange(4.f, 14.f);
			TObjectPtr<USoundBase>* Known = GullCalls.Find(B->Species);
			if (!Known)
			{
				const FString Sp = B->Species.ToString();
				const TCHAR* Call = Sp == TEXT("HerringGull") ? TEXT("kyow") : (Sp == TEXT("BlackHeadedGull") ? TEXT("kree") : TEXT("kee_ya"));
				const FString Path = FString::Printf(TEXT("/Game/Birds/%s/Sounds/S_%s_%s.S_%s_%s"), *Sp, *Sp, Call, *Sp, Call);
				USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (Loaded)
				{
					GullSounds.AddUnique(Loaded);
				}
				Known = &GullCalls.Add(B->Species, Loaded);
			}
			if (USoundBase* Snd = Known->Get())
			{
				// at the player's volume sliders (played straight, not through the soundscape)
				const ULyudSoundscapeSubsystem* CallScape = ULyudSoundscapeSubsystem::Get(this);
				const float CallVolume = CallScape ? CallScape->MasterVolume * CallScape->EffectsVolume : 1.f;
				UGameplayStatics::PlaySoundAtLocation(this, Snd, NewP, CallVolume, FMath::FRandRange(0.92f, 1.08f), 0.f, JointAtten);
			}
		}
		if (GullAway < 20.f)
		{
			bAllGone = false;
		}
	}
	if (bAllGone)
	{
		for (FGull& G : Gulls)
		{
			if (ABirdActor* B = G.Bird.Get())
			{
				B->Destroy();
			}
		}
		Gulls.Reset();
	}
}

void ALyudTrain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Railway)
	{
		Railway->StepTrain(Index, DeltaSeconds);
	}
	UpdateSeatPrompt(DeltaSeconds);
}

void ALyudTrain::BeginPlay()
{
	Super::BeginPlay();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		EnableInput(PC);
		if (InputComponent)
		{
			// several actors listen for E (doors, the hero's seat, the train): none may swallow it
			InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ALyudTrain::OnUse).bConsumeInput = false;
			InputComponent->BindKey(EKeys::R, IE_Pressed, this, &ALyudTrain::OnRead).bConsumeInput = false;
		}
	}
}

FTransform ALyudTrain::SeatWorld(int32 Seat) const
{
	FTransform T;
	GetSeat(Seat, T);
	return T;
}

int32 ALyudTrain::SeatInView() const
{
	// any free seat of the car the player stands in, within reach (1.4 m) and where they look
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Hero || !Cam || Hero->IsSeated() || Hero->IsOnBike() || !Rider.IsValid())
	{
		return -1;
	}
	const FVector Eye = Cam->GetCameraLocation(), Look = Cam->GetCameraRotation().Vector();
	const FVector Feet = Hero->GetActorLocation();
	auto InReach = [&](const FVector& Cushion)
	{
		return FVector::Dist2D(Cushion, Feet) <= 140.0 && FMath::Abs(Cushion.Z - Feet.Z) <= 150.0;
	};
	// The prompt asks this about seven times a second the whole ride, mostly with the player standing in a gangway or
	// a vestibule away from the benches. The walk over all the town's bodies below (and its array) is only worth doing
	// when some seat is within reach at all.
	bool bAnyInReach = false;
	for (int32 I = 0; I < Seats.Num() && !bAnyInReach; I++)
	{
		bAnyInReach = InReach(SeatWorld(I).TransformPosition(FVector(-24.0, 0.0, SeatHeight)));
	}
	if (!bAnyInReach)
	{
		return -1;
	}
	TArray<FVector, TInlineAllocator<64>> Taken;
	for (TActorIterator<ANpcBody> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden())
		{
			Taken.Add(It->GetActorLocation());
		}
	}
	int32 Best = -1;
	float BestDot = 0.55f;
	for (int32 I = 0; I < Seats.Num(); I++)
	{
		const FTransform T = SeatWorld(I);
		const FVector Cushion = T.TransformPosition(FVector(-24.0, 0.0, SeatHeight));
		if (!InReach(Cushion))
		{
			continue;
		}
		if (Taken.ContainsByPredicate([&](const FVector& P) { return FVector::Dist2D(P, Cushion) < 40.0; }))
		{
			continue;
		}
		const float Dot = FVector::DotProduct(Look, (Cushion - Eye).GetSafeNormal());
		if (Dot > BestDot)
		{
			BestDot = Dot;
			Best = I;
		}
	}
	return Best;
}

bool ALyudTrain::SitPlayer(int32 Seat)
{
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// not from a bike's saddle: the seat would keep the collision the bike took off (none) and hand it back on standing up
	if (!Hero || Hero->IsOnBike() || !Seats.IsValidIndex(Seat) || !CarRoots.IsValidIndex(Seats[Seat].Car))
	{
		return false;
	}
	Hero->SitOn(CarRoots[Seats[Seat].Car], Seats[Seat].Local, SeatHeight);
	PlayerSeat = Seat;
	return true;
}

void ALyudTrain::OnUse()
{
	// a press that moves a talk on does not also sit him down or stand him up
	if (!ANpcTalkDirector::UsePressed(GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, true))
	{
		return;
	}
	// nor under a page (the game screen, a shop, a reading): that E is the page's
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (UI && UI->IsOpen())
	{
		return;
	}
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Hero)
	{
		return;
	}
	if (Hero->IsSeated())
	{
		if (PlayerSeat >= 0)
		{
			Hero->StandUp();
			PlayerSeat = -1;
		}
		return;
	}
	// down onto a seat only while the seat's line (or none) is showing: with the conductor's, a door's or the led bike's line
	// up over it, one E did that and sat him down as well, unseen
	if (UI && !UI->PromptAllows(this))
	{
		return;
	}
	const int32 Seat = SeatInView();
	if (Seat >= 0)
	{
		SitPlayer(Seat);
	}
}

void ALyudTrain::OnRead()
{
	// only from this train's seat, with a book on loan, under no page and while the seat's line (or none) is showing
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const ULyudBooks* Books = ULyudBooks::Get(this);
	// (nor with the film camera at the eye: R there winds the film back)
	if (PlayerSeat < 0 || !Hero || !Hero->IsSeated() || !Books || Books->Borrowed().Num() == 0 || (UI && (UI->IsOpen() || !UI->PromptAllows(this)))
		|| ULyudPhoto::IsUp(this))
	{
		return;
	}
	if (ULyudBookScreen* Screen = ULyudBookScreen::Get(this))
	{
		// (the light is judged there: too dark in the car at night with its lamps out, it says so and stays shut)
		Screen->OpenReader(FString());
	}
}

void ALyudTrain::UpdateSeatPrompt(float DeltaSeconds)
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// no hero: the player flies as a bird, the body they left sits on (E gets it up again when they are back)
	if (PlayerSeat >= 0 && Hero && !Hero->IsSeated())
	{
		PlayerSeat = -1;          // got up by a step or Space
	}
	PromptTimer -= DeltaSeconds;
	if (PromptTimer > 0.f)
	{
		return;
	}
	PromptTimer = 0.15f;
	const bool bSeated = PlayerSeat >= 0 && Hero;
	const bool bCan = !bSeated && SeatInView() >= 0;
	if (bSeated || bCan || bPromptShown)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
		{
			// written on a change (sit / stand / none, or the language), and again once the line is free after another
			// prompt took it: not taken back from a line that is up, or the two traded the slot every refresh
			// (seated with a library book on loan the line says R reads it: a train ride passes in pages)
			const ULyudBooks* Books = bSeated ? ULyudBooks::Get(this) : nullptr;
			const int32 Kind = bSeated ? (Books && Books->Borrowed().Num() > 0 ? 3 : 2) : (bCan ? 1 : 0);
			const UObject* LineOwner = UI->GetPromptOwner();
			if (Kind == 0)
			{
				UI->SetPrompt(this, FText::GetEmpty());
			}
			else if (Kind != SeatPromptKind || !LineOwner || (LineOwner == this && SeatPromptLanguage != LyudText::Language()))
			{
				UI->SetPrompt(this, LyudText::Get(Kind == 3 ? TEXT("ui.train.stand_read") : (Kind == 2 ? TEXT("ui.train.stand") : TEXT("ui.train.sit"))));
				SeatPromptLanguage = LyudText::Language();
			}
			SeatPromptKind = Kind;
			bPromptShown = Kind != 0;
		}
	}
}

bool ALyudTrain::GetSeat(int32 Seat, FTransform& Out) const
{
	if (!Seats.IsValidIndex(Seat) || !Cars.IsValidIndex(Seats[Seat].Car) || !Cars[Seats[Seat].Car].Root)
	{
		return false;
	}
	Out = Seats[Seat].Local * Cars[Seats[Seat].Car].Root->GetComponentTransform();
	return true;
}

int32 ALyudTrain::GetSeatCar(int32 Seat) const
{
	return Seats.IsValidIndex(Seat) ? Seats[Seat].Car : -1;
}

FVector ALyudTrain::GetDoorPoint(int32 Door) const
{
	if (!Doors.IsValidIndex(Door) || !Cars.IsValidIndex(Doors[Door].Car))
	{
		return FVector::ZeroVector;
	}
	const FDoor& D = Doors[Door];
	return Cars[D.Car].Root->GetComponentTransform().TransformPosition(FVector(D.X * 100.0, D.Side * 145.0, 115.0));
}

bool ALyudTrain::IsInside(const FVector& Location) const
{
	for (int32 C = 0; C < Cars.Num(); C++)
	{
		const FVector L = Cars[C].Root->GetComponentTransform().InverseTransformPosition(Location);
		// the car, or its half of a gangway toward a coupled neighbour (as CarryPlayer): walking from car to car is no
		// getting off (the passenger's ride ended there, the punched ticket with it, and the conductor fined him)
		const double Reach = CarLength * 50.0 + ((L.X < 0.0 ? C + 1 < Cars.Num() : C > 0) ? CarGap * 50.0 + 5.0 : 0.0);
		if (FMath::Abs(L.X) < Reach && FMath::Abs(L.Y) < 140.0 && L.Z > 90.0 && L.Z < 420.0)
		{
			return true;
		}
	}
	return false;
}

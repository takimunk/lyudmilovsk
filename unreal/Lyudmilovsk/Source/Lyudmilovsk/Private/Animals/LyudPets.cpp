#include "Animals/LyudPets.h"
#include "LyudSimUnits.h"

#include "Animals/AnimalActor.h"
#include "Animals/AnimalLife.h"
#include "AnimalSim.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LyudSave.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/LyudBodyAnim.h"
#include "People/PeopleLife.h"
#include "People/TownTalk.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/LyudQuests.h"
#include "Weather/LyudWeather.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudPets, Log, All);


namespace LyudPetsImpl
{
	/** Leashes and hedgehogs are drawn this near the camera (cm). */
	constexpr double DrawCm = 7000.0;
	/** The cable: its radius (cm), the collar over the dog's feet and ahead of its middle (cm, for a dog of size 1). */
	constexpr double LeashRadius = 0.45;
	constexpr double CollarUp = 40.0;
	constexpr double CollarAhead = 24.0;
	/** The owner's hand when their body is not drawn (cm over the feet). */
	constexpr double HandUp = 85.0;

	LyudAnimals::V3 ToSim(const FVector& V) { return LyudAnimals::V3((float)(V.X / 100.0), (float)(V.Y / 100.0), (float)(V.Z / 100.0)); }

	bool ReadV3(const TSharedPtr<FJsonObject>& O, const TCHAR* Field, LyudAnimals::V3& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!O || !O->TryGetArrayField(Field, Arr) || Arr->Num() < 3)
		{
			return false;
		}
		Out = LyudAnimals::V3((float)(*Arr)[0]->AsNumber(), (float)(*Arr)[1]->AsNumber(), (float)(*Arr)[2]->AsNumber());
		return true;
	}

	int32 DayOf(const UWorld* World)
	{
		return int32(UGameCalendar::NowIn(World).GetTicks() / ETimespan::TicksPerDay);
	}
}

ULyudPets* ULyudPets::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudPets>() : nullptr;
}

void ULyudPets::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Maru's once-a-day journal lines and her wait/gift cooldowns go into the save (the load lands before the animals start)
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->RegisterSaveObject(TEXT("Pets"), this);
		Saves->OnBeforeSave.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			const UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
			const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
			if (Sim && !bMaruRestore && Sim->HeroDog >= 0 && Sim->HeroDog < (int)Sim->Animals.size())
			{
				MaruNoWait = Sim->Animals[Sim->HeroDog].NoWait;
				MaruNoGift = Sim->Animals[Sim->HeroDog].NoGift;
			}
		});
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { bMaruRestore = true; });
	}
}

void ULyudPets::Deinitialize()
{
	// (the save subsystem outlives the world: its hooks to this one go with it)
	if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(this))
	{
		Saves->OnBeforeSave.RemoveAll(this);
		Saves->OnAfterLoad.RemoveAll(this);
	}
	Leashes.Reset();
	Hogs.Reset();
	Holder = nullptr;
	Super::Deinitialize();
}

UStaticMeshComponent* ULyudPets::NewPart(UStaticMesh* Mesh)
{
	if (!IsValid(Holder))
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Holder = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!Holder)
		{
			return nullptr;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"), RF_Transient);
		Root->SetMobility(EComponentMobility::Movable);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetAffectDistanceFieldLighting(false);
	C->bAffectDynamicIndirectLighting = false;
	C->bVisibleInRayTracing = false;
	C->SetVisibility(false);
	C->SetupAttachment(Holder->GetRootComponent());
	C->RegisterComponent();
	return C;
}

bool ULyudPets::Load()
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !People || !People->IsRunning())
	{
		return false;
	}
	bTried = true;
	const FString Path = FPaths::ProjectContentDir() / TEXT("AnimalsData/pets.json");
	FString Text;
	TSharedPtr<FJsonObject> Doc;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) || !Doc)
	{
		UE_LOG(LogLyudPets, Warning, TEXT("PETS no %s (python3 tools/town/town_pets.py)"), *Path);
		return false;
	}
	auto ReadActs = [&](const TCHAR* Field, TArray<int32>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Ids = nullptr;
		if (Doc->TryGetArrayField(Field, Ids))
		{
			for (const TSharedPtr<FJsonValue>& V : *Ids)
			{
				const int32 Act = People->FindActivity(V->AsString());
				if (Act >= 0)
				{
					Out.Add(Act);
				}
			}
		}
	};
	ReadActs(TEXT("walk"), WalkActs);
	ReadActs(TEXT("feed"), FeedActs);
	Lady = People->FindPerson(Doc->GetStringField(TEXT("lady")));
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Doc->TryGetArrayField(TEXT("dogs"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudAnimals::V3 Door;
			const int32 Person = O ? People->FindPerson(O->GetStringField(TEXT("owner"))) : -1;
			if (Person < 0 || WalkActs.IsEmpty() || !LyudPetsImpl::ReadV3(O, TEXT("door"), Door))
			{
				continue;
			}
			const int Id = Sim->AddAnimal(LyudAnimals::EKind::Dog, O->GetIntegerField(TEXT("breed")), O->GetIntegerField(TEXT("coat")), Door);
			if (!Sim->AdoptDog(Id, Person, Door))
			{
				continue;
			}
			LyudAnimals::FAnimal& A = Sim->Animals[Id];
			A.bFemale = O->GetIntegerField(TEXT("female")) != 0;
			A.NameKey = TCHAR_TO_UTF8(*O->GetStringField(TEXT("name")));
			A.Friendly = FMath::Max(A.Friendly, 0.6f);
			FDog D;
			D.Animal = Id;
			D.Person = Person;
			Dogs.Add(D);
		}
	}
	if (Doc->TryGetArrayField(TEXT("cats"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudAnimals::V3 Door, Sill;
			if (!LyudPetsImpl::ReadV3(O, TEXT("door"), Door) || !LyudPetsImpl::ReadV3(O, TEXT("sill"), Sill))
			{
				continue;
			}
			const int32 Person = People->FindPerson(O->GetStringField(TEXT("owner")));
			const int Id = Sim->AddAnimal(LyudAnimals::EKind::Cat, 0, O->GetIntegerField(TEXT("coat")), Door);
			if (!Sim->AdoptCat(Id, Person, Sill, (float)O->GetNumberField(TEXT("yaw")), Door))
			{
				continue;
			}
			LyudAnimals::FAnimal& A = Sim->Animals[Id];
			A.bFemale = O->GetIntegerField(TEXT("female")) != 0;
			A.NameKey = TCHAR_TO_UTF8(*O->GetStringField(TEXT("name")));
			FCat C;
			C.Animal = Id;
			C.Person = Person;
			Cats.Add(C);
		}
	}
	if (Doc->TryGetArrayField(TEXT("hedgehogs"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudAnimals::V3 At;
			if (LyudPetsImpl::ReadV3(O, TEXT("pos"), At))
			{
				Sim->AddHedgehog(At, (float)O->GetNumberField(TEXT("range")));
			}
		}
	}
	// the yard cats and the townsfolk: each resident's cat is the free yard cat nearest their door
	int32 Moved = 0;
	if (Doc->TryGetArrayField(TEXT("friends"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudAnimals::V3 Door;
			const int32 Person = O ? People->FindPerson(O->GetStringField(TEXT("person"))) : -1;
			if (Person < 0 || !LyudPetsImpl::ReadV3(O, TEXT("door"), Door))
			{
				UE_LOG(LogLyudPets, Warning, TEXT("PETS cat friend %s: %s"), O ? *O->GetStringField(TEXT("person")) : TEXT("?"), Person < 0 ? TEXT("no such person") : TEXT("no door"));
				continue;
			}
			int32 Best = -1;
			float BestD = 120.f;
			float NearestFree = TNumericLimits<float>::Max();
			int32 Far = -1;
			for (const LyudAnimals::FAnimal& A : Sim->Animals)
			{
				const float D = (A.Pos - Door).Len2D();
				if (A.Kind == LyudAnimals::EKind::Cat && A.Pet == LyudAnimals::EPet::None && A.Favourite < 0 && !A.bYoung && D < NearestFree)
				{
					NearestFree = D;
					Far = A.Id;
				}
				if (A.Kind == LyudAnimals::EKind::Cat && A.Pet == LyudAnimals::EPet::None && A.Favourite < 0 && D < BestD)
				{
					Best = A.Id;
					BestD = D;
				}
			}
			if (Best < 0 && Far >= 0)
			{
				// the town's yard cats live where the animal map put them, seldom by these doors (seen in the engine: the
				// nearest free one 170..750 m off, so nobody was ever seen home): the nearest grown one moves house to a
				// cat's place by the door
				int32 Place = -1;
				float PlaceD = 80.f;
				for (int32 I = 0; I < (int32)Sim->Places.size(); I++)
				{
					const LyudAnimals::FPlace& Pl = Sim->Places[I];
					const bool bHomely = Pl.Kind == LyudAnimals::EPlace::Doorstep || Pl.Kind == LyudAnimals::EPlace::Bins || Pl.Kind == LyudAnimals::EPlace::WarmHatch
						|| Pl.Kind == LyudAnimals::EPlace::Bench || Pl.Kind == LyudAnimals::EPlace::SunnyWall || Pl.Kind == LyudAnimals::EPlace::Basement;
					const float D = (Pl.Pos - Door).Len2D();
					if (bHomely && D < PlaceD)
					{
						Place = I;
						PlaceD = D;
					}
				}
				if (Place >= 0)
				{
					LyudAnimals::FAnimal& A = Sim->Animals[Far];
					A.Home = Place;
					A.Pos = Sim->Places[Place].Pos;
					A.Vel = LyudAnimals::V3();
					A.Path.clear();
					A.Goal = LyudAnimals::EGoal::None;
					A.GoalPlace = -1;
					Best = Far;
					Moved++;
				}
			}
			if (Best >= 0)
			{
				Sim->SetFavourite(Best, Person);
				FCatFriend F;
				F.Person = Person;
				F.Animal = Best;
				F.Door = LyudSimUnits::ToUE(Door);
				CatFriends.Add(F);
			}
			else
			{
				UE_LOG(LogLyudPets, Display, TEXT("PETS cat friend %s: no free yard cat and no cat's place by the door (the nearest cat is %.0f m away)"), *O->GetStringField(TEXT("person")), NearestFree);
			}
		}
		UE_LOG(LogLyudPets, Display, TEXT("PETS cat friends: %d, of them %d cats moved house to the resident's door"), CatFriends.Num(), Moved);
	}
	if (Doc->TryGetArrayField(TEXT("stalls"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudAnimals::V3 At;
			if (LyudPetsImpl::ReadV3(O, TEXT("pos"), At))
			{
				FFishStall St;
				St.Stall = Sim->AddStall(At, (float)O->GetNumberField(TEXT("yaw")), (float)O->GetNumberField(TEXT("front")));
				St.At = LyudSimUnits::ToUE(At);
				FishStalls.Add(St);
			}
		}
	}
	auto ReadPeople = [&](const TCHAR* Field, TArray<int32>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
		if (Doc->TryGetArrayField(Field, Keys))
		{
			for (const TSharedPtr<FJsonValue>& V : *Keys)
			{
				const int32 Person = People->FindPerson(V->AsString());
				if (Person >= 0)
				{
					Out.Add(Person);
				}
			}
		}
	};
	ReadPeople(TEXT("fishmongers"), Fishmongers);
	ReadPeople(TEXT("shooers"), Shooers);
	ReadActs(TEXT("shoo"), ShooActs);
	// the lady fills the feeders now, not the clock (without her in the town they stay the clock's)
	Sim->bFeedByPerson = Lady >= 0 && !FeedActs.IsEmpty();
	HogMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_hedgehog.SM_Prop_hedgehog"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	HogBall = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Characters/Humans/Props/SM_Prop_hedgehog_ball.SM_Prop_hedgehog_ball"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		LeashMat = UMaterialInstanceDynamic::Create(Base, this);
		LeashMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.035f, 0.022f, 0.015f));
	}
	UE_LOG(LogLyudPets, Display, TEXT("PETS %d dogs, %d cats, %d hedgehogs, the lady %d (walks %d, rounds %d, hedgehog meshes %d); yard cats: %d see a resident home, %d fish stalls, %d fishmongers, %d with a broom"),
		Dogs.Num(), Cats.Num(), (int32)Sim->Hedgehogs.size(), Lady, WalkActs.Num(), FeedActs.Num(), (HogMesh ? 1 : 0) + (HogBall ? 1 : 0),
		CatFriends.Num(), FishStalls.Num(), Fishmongers.Num(), Shooers.Num());
	return true;
}

void ULyudPets::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	if (!bLoaded)
	{
		// once the two lives run (a failed read is not tried again)
		if (bTried)
		{
			return;
		}
		bLoaded = Load();
		if (!bLoaded)
		{
			return;
		}
	}
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector Camera = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const double Now = World->GetTimeSeconds();
	TickDogs(DeltaTime, Camera);
	TickHedgehogs(Camera);
	if (Now >= NextTownCats)
	{
		const float Dt = NextTownCats > 0.0 ? (float)(Now - NextTownCats + 0.25) : 0.25f;
		NextTownCats = Now + 0.25;
		TickTownCats(Dt);
	}
	if (Now >= NextSlow)
	{
		NextSlow = Now + 1.0;
		// (the console's look at them forces the month only: they still wait for dusk)
		Sim->Month = bHedgehogsNow ? 7 : UGameCalendar::NowIn(World).GetMonth();
		Sim->CalendarDay = LyudPetsImpl::DayOf(World);
		TickLady();
		if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			TickRemarks(Pawn->GetActorLocation());
		}
	}
}

void ULyudPets::TickDogs(float DeltaTime, const FVector& Camera)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !People)
	{
		return;
	}
	int32 Drawn = 0;
	for (FDog& D : Dogs)
	{
		int32 Act = -1;
		bool bDoing = false;
		EPersonPose Pose = EPersonPose::Hidden;
		FVector At = FVector::ZeroVector;
		const bool bOut = People->GetActivityState(D.Person, Act, bDoing, Pose, At) && WalkActs.Contains(Act) && Pose != EPersonPose::Hidden
			&& Pose != EPersonPose::Sleep;
		if (!bOut)
		{
			if (D.bOut)
			{
				D.bOut = false;
				Sim->OwnerWalk(D.Animal, false, LyudAnimals::V3(), LyudAnimals::V3(), LyudAnimals::V3());
			}
			continue;
		}
		const AActor* Body = People->GetShownBody(D.Person);
		// the person's place is their body's middle when one is drawn; the sim wants the feet (the ground under them)
		FVector Feet = At;
		FVector Hand = At + FVector(0.0, 0.0, LyudPetsImpl::HandUp);
		if (Body)
		{
			const USkeletalMeshComponent* Mesh = D.MeshBody.Get() == Body ? D.BodyMesh.Get() : nullptr;
			if (!Mesh)
			{
				Mesh = Body->FindComponentByClass<USkeletalMeshComponent>();
				D.MeshBody = Body;
				D.BodyMesh = Mesh;
			}
			if (Mesh)
			{
				// (made once: a name built from text is hashed and looked up, for every dog out each frame)
				static const FName HandL(TEXT("hand_l")), KnuckleL(TEXT("middle_01_l"));
				if (Mesh->GetBoneIndex(HandL) != INDEX_NONE)
				{
					// the leash in the fist: the palm's middle (the wrist joint left it hanging off the back of the hand)
					const FVector Wrist = Mesh->GetSocketLocation(HandL);
					Hand = Mesh->GetBoneIndex(KnuckleL) != INDEX_NONE ? FMath::Lerp(Wrist, Mesh->GetSocketLocation(KnuckleL), 0.6) : Wrist;
				}
				// and the fingers closed round it (they hung open through the leash)
				if (ULyudBodyAnimInstance* Anim = Cast<ULyudBodyAnimInstance>(Mesh->GetAnimInstance()))
				{
					Anim->HoldInFist(0);
				}
				// and the manner's prop (a left-hander's umbrella, phone) and its gesture to the other hand
				if (ANpcBody* Walker = Cast<ANpcBody>(People->GetShownBody(D.Person)))
				{
					Walker->HoldLeash();
				}
			}
		}
		const FVector Vel = D.bOut && DeltaTime > 1e-4f ? (At - D.LastAt) / DeltaTime : FVector::ZeroVector;
		// a jump of the clock or a teleport is not a speed; the rest is eased over a quarter of a second: a walker the town's
		// life moves in uneven steps (a frame without a step, then a double one) read as stopping and starting every other
		// frame, and the dog at heel stopped and went with it
		const FVector RawVel = Vel.SizeSquared() < FMath::Square(600.0) ? Vel : FVector::ZeroVector;
		D.Vel = D.bOut ? FMath::Lerp(D.Vel, RawVel, (double)(1.f - FMath::Exp(-DeltaTime / 0.25f))) : FVector::ZeroVector;
		D.LastAt = At;
		D.bOut = true;
		const FVector SafeVel = D.Vel;
		Sim->OwnerWalk(D.Animal, true, LyudPetsImpl::ToSim(Feet), LyudPetsImpl::ToSim(SafeVel), LyudPetsImpl::ToSim(Hand));

		// the leash: one stretched cylinder from the hand to the collar, near the camera only
		const LyudAnimals::FAnimal& A = Sim->Animals[D.Animal];
		const FVector DogAt = LyudSimUnits::ToUE(Sim->RenderPos(A));
		if (!Body || !Cylinder || FVector::DistSquared(DogAt, Camera) > FMath::Square(LyudPetsImpl::DrawCm))
		{
			continue;
		}
		if (!Leashes.IsValidIndex(Drawn))
		{
			UStaticMeshComponent* C = NewPart(Cylinder);
			if (!C)
			{
				continue;
			}
			if (LeashMat)
			{
				C->SetMaterial(0, LeashMat);
			}
			Leashes.Add(C);
		}
		FVector Collar = DogAt + FVector(FMath::Cos(A.Yaw), FMath::Sin(A.Yaw), 0.0) * (LyudPetsImpl::CollarAhead * A.Size)
			+ FVector(0.0, 0.0, LyudPetsImpl::CollarUp * A.Size);
		// the dog drawn: its own neck, where its body is shown (eased off its life's place) and its head is (the sim's
		// place and heading left the leash's end off the collar, in the air ahead of a sniffing dog or behind a turning one)
		if (const AAnimalActor* DogBody = Life->BodyOf(D.Animal); DogBody && DogBody->Body && !DogBody->IsHidden())
		{
			static const FName Neck1(TEXT("neck_01")), Neck2(TEXT("neck_02"));
			const USkeletalMeshComponent* DogMesh = DogBody->Body;
			if (DogMesh->GetBoneIndex(Neck1) != INDEX_NONE && DogMesh->GetBoneIndex(Neck2) != INDEX_NONE)
			{
				Collar = FMath::Lerp(DogMesh->GetSocketLocation(Neck1), DogMesh->GetSocketLocation(Neck2), 0.5);
			}
			else
			{
				// (by its turn only: the body's own scale is the size already)
				Collar = DogBody->GetActorLocation() + DogBody->GetActorQuat().RotateVector(FVector(LyudPetsImpl::CollarAhead * A.Size, 0.0, LyudPetsImpl::CollarUp * A.Size));
			}
		}
		const FVector Along = Collar - Hand;
		const double Len = Along.Size();
		UStaticMeshComponent* C = Leashes[Drawn++];
		if (Len < 1.0)
		{
			C->SetVisibility(false);
			continue;
		}
		// the engine's cylinder is 100 cm tall along Z with a radius of 50
		C->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Along / Len).ToQuat(), (Hand + Collar) * 0.5,
			FVector(LyudPetsImpl::LeashRadius / 50.0, LyudPetsImpl::LeashRadius / 50.0, Len / 100.0)));
		C->SetVisibility(true);
	}
	for (int32 I = Drawn; I < Leashes.Num(); I++)
	{
		if (Leashes[I] && Leashes[I]->IsVisible())
		{
			Leashes[I]->SetVisibility(false);
		}
	}
}

void ULyudPets::TickLady()
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !People || Lady < 0 || FeedActs.IsEmpty())
	{
		return;
	}
	int32 Act = -1;
	bool bDoing = false;
	EPersonPose Pose = EPersonPose::Hidden;
	FVector At = FVector::ZeroVector;
	if (!People->GetActivityState(Lady, Act, bDoing, Pose, At) || !FeedActs.Contains(Act) || !bDoing)
	{
		return;
	}
	// at a feeder: the bowls go down (a full feeder is left alone), and she calls the cats
	std::vector<int> Near;
	Sim->FeedersNear(LyudPetsImpl::ToSim(At), 4.f, Near);
	for (const int Place : Near)
	{
		if (Sim->Places[Place].FoodLeft < Sim->Places[Place].Capacity - 0.5f && LyudAnimals::FWorld::FeedingTime(Sim->Hour))
		{
			Sim->PutFood(Place);
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now >= NextCall)
			{
				NextCall = Now + 20.0;
				if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
				{
					if (AActor* Body = People->GetShownBody(Lady))
					{
						Talk->SayEvent(Body, TEXT("cat_call"), Lady);
					}
				}
			}
		}
	}
}

void ULyudPets::Say(int32 Person, const TCHAR* Event)
{
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	if (AActor* Body = People && Talk ? People->GetShownBody(Person) : nullptr)
	{
		Talk->SayEvent(Body, Event, Person);
	}
}

void ULyudPets::TickTownCats(float Dt)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !People)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// the weather on the window sills
	if (const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(this))
	{
		const FLyudWeatherState St = Weather->GetState();
		const bool bDay = Sim->Hour > Sim->Sunrise + 0.5f && Sim->Hour < Sim->Sunset - 0.5f;
		Sim->Weather.bThunder = St.PrecipRate > 4.f;       // a downpour stands for the storm (the state has no thunder of its own)
		Sim->Weather.bRain = St.PrecipRate > 0.05f;
		Sim->Weather.TempC = St.TempC;
		Sim->Weather.Sun = bDay ? FMath::Clamp(1.f - St.CloudCover, 0.f, 1.f) : 0.f;
	}
	// the hero's dog (Maru) and her moments with him (docs/animals.md "Maru's moments"): what happened goes into the journal,
	// each kind once a day
	if (Sim->HeroDog < 0)
	{
		for (const LyudAnimals::FAnimal& A : Sim->Animals)
		{
			if (A.Kind == LyudAnimals::EKind::Dog && A.NameKey == "animal.maru.name")
			{
				Sim->HeroDog = A.Id;
				break;
			}
		}
	}
	if (bMaruRestore && Sim->HeroDog >= 0 && Sim->HeroDog < (int)Sim->Animals.size())
	{
		bMaruRestore = false;
		LyudAnimals::FAnimal& Maru = Sim->Animals[Sim->HeroDog];
		Maru.NoWait = FMath::IsFinite(MaruNoWait) ? FMath::Clamp(MaruNoWait, 0.f, 6.f * 3600.f) : 0.f;
		Maru.NoGift = FMath::IsFinite(MaruNoGift) ? FMath::Clamp(MaruNoGift, 0.f, 24.f * 3600.f) : 0.f;
	}
	if (!Sim->MomentNotes.empty())
	{
		const int32 Day = LyudPetsImpl::DayOf(GetWorld());
		for (const std::string& Note : Sim->MomentNotes)
		{
			const FString Key = FString(TEXT("journal.maru.")) + UTF8_TO_TCHAR(Note.c_str());
			int32& Last = MaruNoted.FindOrAdd(Key, -1);
			if (Last != Day)
			{
				Last = Day;
				if (ULyudQuests* Quests = ULyudQuests::Get(this))
				{
					Quests->AddNote(Key);
				}
			}
		}
		Sim->MomentNotes.clear();
	}
	auto Where = [&](int32 Person, int32& Act, bool& bDoing, FVector& At)
	{
		EPersonPose Pose = EPersonPose::Hidden;
		return People->GetActivityState(Person, Act, bDoing, Pose, At) && Pose != EPersonPose::Hidden && Pose != EPersonPose::Sleep;
	};
	// a resident on the way home, near their door: the cat that likes them falls in behind and sees them in
	for (FCatFriend& F : CatFriends)
	{
		int32 Act = -1;
		bool bDoing = false;
		FVector At = FVector::ZeroVector;
		if (!Where(F.Person, Act, bDoing, At))
		{
			F.bSeen = false;
			F.bWith = false;
			continue;
		}
		const FVector Vel = F.bSeen && Dt > 1e-3f ? (At - F.LastAt) / Dt : FVector::ZeroVector;
		F.LastAt = At;
		F.bSeen = true;
		const FVector ToDoor = FVector(F.Door.X - At.X, F.Door.Y - At.Y, 0.0);
		const double Far = ToDoor.Size();
		// a jump of the clock or a teleport is not a speed
		const bool bWalking = Vel.SizeSquared() < FMath::Square(600.0) && Vel.Size2D() > 40.0;
		const bool bHomeward = bWalking && Far > 1.0 && FVector::DotProduct(Vel, ToDoor / Far) > 50.0;
		if (Far > 6000.0 || !(bHomeward || (F.bWith && Far < 4500.0)))
		{
			F.bWith = false;
			continue;
		}
		const bool bWith = Sim->FavouriteHome(F.Animal, LyudPetsImpl::ToSim(At), LyudPetsImpl::ToSim(bWalking ? Vel : FVector::ZeroVector),
			LyudPetsImpl::ToSim(F.Door));
		if (bWith && (!F.bWith || Now >= F.NextSay))
		{
			if (Now >= F.NextSay)
			{
				F.NextSay = Now + 45.0;
				Say(F.Person, TEXT("cat_friend"));
			}
		}
		F.bWith = bWith;
	}
	// the fish stalls: open while a fishmonger stands there; a begging cat gets a scrap now and then, or the broom
	for (FFishStall& St : FishStalls)
	{
		int32 Seller = -1;
		for (const int32 Person : Fishmongers)
		{
			int32 Act = -1;
			bool bDoing = false;
			FVector At = FVector::ZeroVector;
			if (Where(Person, Act, bDoing, At) && bDoing && FVector::DistSquared2D(At, St.At) < FMath::Square(300.0))
			{
				Seller = Person;
				break;
			}
		}
		if (Seller >= 0 && St.Seller < 0)
		{
			St.NextThrow = Now + 40.0;
		}
		St.Seller = Seller;
		Sim->StallOpen(St.Stall, Seller >= 0);
		if (Seller >= 0 && Now >= St.NextThrow && Sim->Begging(St.Stall) > 0)
		{
			St.NextThrow = Now + FMath::FRandRange(50.f, 120.f);
			const float Roll = FMath::FRand();
			if (Roll < 0.55f)
			{
				if (Sim->ThrowScrap(St.Stall))
				{
					Say(Seller, TEXT("cat_scrap"));
				}
			}
			else if (Roll < 0.75f)
			{
				const LyudAnimals::FStall& S = Sim->Stalls[St.Stall];
				if (Sim->Shoo(S.Pos + LyudAnimals::V3(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0.f) * S.Front, 2.5f, true) > 0)
				{
					Say(Seller, TEXT("cat_shoo"));
				}
			}
		}
	}
	// cleaners and the watchman at their work: a cat within a broom's reach gets out of the way
	for (const int32 Person : Shooers)
	{
		int32 Act = -1;
		bool bDoing = false;
		FVector At = FVector::ZeroVector;
		if (Where(Person, Act, bDoing, At) && ShooActs.Contains(Act) && Sim->Shoo(LyudPetsImpl::ToSim(At), 2.2f) > 0 && Now >= NextShooSay)
		{
			NextShooSay = Now + 30.0;
			Say(Person, TEXT("cat_shoo"));
		}
	}
}

void ULyudPets::TickHedgehogs(const FVector& Camera)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !HogMesh)
	{
		return;
	}
	const int32 N = (int32)Sim->Hedgehogs.size();
	while (Hogs.Num() < N)
	{
		Hogs.Add(NewPart(HogMesh));
	}
	if (HogWaddle.Num() < N)
	{
		HogWaddle.SetNumZeroed(N);
	}
	if (HogSniff.Num() < N)
	{
		HogSniff.SetNumZeroed(N);
	}
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	const float Clock = GetWorld() ? (float)FMath::Fmod(GetWorld()->GetTimeSeconds(), 3600.0) : 0.f;
	for (int32 I = 0; I < N; I++)
	{
		UStaticMeshComponent* C = Hogs[I];
		if (!C)
		{
			continue;
		}
		const LyudAnimals::FHedgehog& H = Sim->Hedgehogs[I];
		const FVector At = LyudSimUnits::ToUE(H.Pos);
		const bool bShow = H.State != LyudAnimals::EHog::Away && FVector::DistSquared(At, Camera) < FMath::Square(LyudPetsImpl::DrawCm);
		if (bShow != C->IsVisible())
		{
			C->SetVisibility(bShow);
		}
		if (!bShow)
		{
			HogWaddle[I] = 0.f;
			HogSniff[I] = 0.f;
			continue;
		}
		const bool bBall = H.Curl > 0.5f && HogBall;
		UStaticMesh* Want = bBall ? HogBall.Get() : HogMesh.Get();
		if (C->GetStaticMesh() != Want)
		{
			C->SetStaticMesh(Want);
		}
		// curling up is not a cut from one mesh to the other: the standing one hunches (shorter, lower, the nose tucked
		// down) up to half way, the ball comes in at that size and puffs up its spines to full; uncurling the other way
		FVector Scale(1.f);
		float Tuck = 0.f;
		if (!bBall)
		{
			const float T = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(H.Curl * (HogBall ? 2.f : 1.f), 0.f, 1.f));
			Scale = FVector(1.f - 0.2f * T, 1.f + 0.05f * T, 1.f - 0.3f * T);
			Tuck = -14.f * T;
		}
		else
		{
			const float T = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((H.Curl - 0.5f) * 2.f, 0.f, 1.f));
			Scale = FVector(0.82f + 0.18f * T, 0.86f + 0.14f * T, 0.72f + 0.28f * T);
		}
		// the shuffle: a little waddle from side to side with the steps, eased in and out (it dropped level in the frame
		// the hog stopped, and tipped up to 5 deg in the frame it set off)
		float& W = HogWaddle[I];
		W = FMath::FInterpTo(W, H.State == LyudAnimals::EHog::Shuffle ? 1.f : 0.f, Dt, 6.f);
		const float Waddle = FMath::Sin(H.Phase) * 5.f * W;
		// (2026-12-22 pets) its legs are hidden under the skirt of hair, so a scurry reads as a quick patter: the body
		// bobs with every step (four to a waddle) and pitches a touch with it; stopped to sniff, the nose goes down and
		// works at the ground
		float& Sn = HogSniff[I];
		Sn = FMath::FInterpTo(Sn, H.State == LyudAnimals::EHog::Sniff ? 1.f : 0.f, Dt, 4.f);
		const float Patter = 0.5f - 0.5f * FMath::Cos(4.f * H.Phase);
		const float Nose = -2.5f * Sn * (1.f + 0.5f * FMath::Sin(Clock * 11.f + (float)I)) - 1.2f * W * Patter;
		const FVector Bob(0.0, 0.0, 0.35 * W * Patter);
		C->SetWorldTransform(FTransform(FRotator(Tuck + Nose * (1.f - FMath::Clamp(H.Curl * 2.f, 0.f, 1.f)), FMath::RadiansToDegrees(H.Yaw), Waddle), At + Bob, Scale));
	}
}

void ULyudPets::TickRemarks(const FVector& HeroAt)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !People || !Talk)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// an owner talks to the dog now and then (heard when the hero is near)
	for (FDog& D : Dogs)
	{
		if (!D.bOut || Now < D.NextTalk || FVector::DistSquared(D.LastAt, HeroAt) > FMath::Square(1400.0))
		{
			continue;
		}
		const LyudAnimals::FLeash* L = Sim->LeashOf(D.Animal);
		if (L && (L->Sniff > 0.f || L->Greet > 0.f))
		{
			if (AActor* Body = People->GetShownBody(D.Person))
			{
				D.NextTalk = Now + (Talk->SayEvent(Body, TEXT("pet_talk"), D.Person) ? 45.0 : 8.0);
			}
		}
	}
	// under a window with the flat's cat on the sill, its owner close by: a word about it
	if (Now >= NextSill)
	{
		NextSill = Now + 6.0;
		for (const FCat& C : Cats)
		{
			const LyudAnimals::FAnimal& A = Sim->Animals[C.Animal];
			if (A.Pet != LyudAnimals::EPet::Sill || C.Person < 0 || FVector::DistSquared2D(LyudSimUnits::ToUE(A.Pos), HeroAt) > FMath::Square(600.0))
			{
				continue;
			}
			AActor* Body = People->GetShownBody(C.Person);
			if (Body && FVector::DistSquared(Body->GetActorLocation(), HeroAt) < FMath::Square(800.0) && Talk->SayEvent(Body, TEXT("cat_sill"), C.Person))
			{
				NextSill = Now + 180.0;
				break;
			}
		}
	}
	// a hedgehog near the hero and somebody of the town near both
	if (Now >= NextHog)
	{
		NextHog = Now + 8.0;
		for (const LyudAnimals::FHedgehog& H : Sim->Hedgehogs)
		{
			if (H.State == LyudAnimals::EHog::Away || FVector::DistSquared(LyudSimUnits::ToUE(H.Pos), HeroAt) > FMath::Square(900.0))
			{
				continue;
			}
			AActor* Speaker = nullptr;
			const int32 Person = Talk->NearestSpeaker(Speaker);
			if (Speaker && FVector::DistSquared(Speaker->GetActorLocation(), HeroAt) < FMath::Square(700.0) && Talk->SayEvent(Speaker, TEXT("hedgehog"), Person))
			{
				NextHog = Now + 240.0;
			}
			break;
		}
	}
}

int32 ULyudPets::OwnerOf(int32 AnimalId) const
{
	for (const FDog& D : Dogs)
	{
		if (D.Animal == AnimalId)
		{
			return D.Person;
		}
	}
	for (const FCat& C : Cats)
	{
		if (C.Animal == AnimalId)
		{
			return C.Person;
		}
	}
	return -1;
}

bool ULyudPets::NeedsAsking(int32 AnimalId) const
{
	const UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || AnimalId < 0 || AnimalId >= (int32)Sim->Animals.size())
	{
		return false;
	}
	const LyudAnimals::FAnimal& A = Sim->Animals[AnimalId];
	return A.Pet == LyudAnimals::EPet::Leash && A.Sniffed <= 0.f;
}

bool ULyudPets::AskToStroke(int32 AnimalId)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	FDog* Dog = Dogs.FindByPredicate([AnimalId](const FDog& D) { return D.Animal == AnimalId; });
	if (!Sim || !People || !Dog || !NeedsAsking(AnimalId))
	{
		return false;
	}
	// most owners say yes; one in four not today (the same answer all day), and nobody while the dogs are nose to nose
	const int32 Day = LyudPetsImpl::DayOf(GetWorld());
	const LyudAnimals::FLeash* L = Sim->LeashOf(AnimalId);
	const bool bBusy = L && L->Greet > 0.f;
	const bool bNo = bBusy || Dog->AskedDay == Day || (GetTypeHash(FIntPoint(Dog->Person, Day)) % 4u) == 0u;
	if (ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this))
	{
		if (AActor* Body = People->GetShownBody(Dog->Person))
		{
			Talk->SayEvent(Body, bNo ? TEXT("pet_stroke_no") : TEXT("pet_stroke_yes"), Dog->Person);
		}
	}
	if (bNo)
	{
		Dog->AskedDay = bBusy ? Dog->AskedDay : Day;
		return false;
	}
	Sim->Animals[AnimalId].Trust = FMath::Max(Sim->Animals[AnimalId].Trust, 0.4f);
	return Sim->AllowStroke(AnimalId);
}

bool ULyudPets::SendOut(int32 Index)
{
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	return People && Dogs.IsValidIndex(Index) && People->Order(Dogs[Index].Person, TEXT("walk_dog"));
}

void ULyudPets::Where(int32 Index, bool bGo)
{
	const UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (!Sim || !People || !Dogs.IsValidIndex(Index))
	{
		UE_LOG(LogLyudPets, Display, TEXT("PETS where %d: no such dog"), Index);
		return;
	}
	const FDog& D = Dogs[Index];
	const FVector DogAt = LyudSimUnits::ToUE(Sim->Animals[D.Animal].Pos);
	int32 Act = -1;
	bool bDoing = false;
	EPersonPose Pose = EPersonPose::Hidden;
	FVector At = FVector::ZeroVector;
	People->GetActivityState(D.Person, Act, bDoing, Pose, At);
	UE_LOG(LogLyudPets, Display, TEXT("PETS where %d: dog (%.0f %.0f %.0f), owner (%.0f %.0f %.0f) activity %d doing %d pose %d, out %d"), Index,
		DogAt.X, DogAt.Y, DogAt.Z, At.X, At.Y, At.Z, Act, bDoing ? 1 : 0, (int32)Pose, D.bOut ? 1 : 0);
	if (bGo)
	{
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			const FVector To = D.bOut ? At : DogAt;
			Pawn->SetActorLocation(To + FVector(300.0, 0.0, 120.0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
}

void ULyudPets::Try(const FString& What)
{
	UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim)
	{
		return;
	}
	if (What == TEXT("gift"))
	{
		if (Sim->HeroDog >= 0 && Sim->HeroDog < (int32)Sim->Animals.size())
		{
			LyudAnimals::FAnimal& A = Sim->Animals[Sim->HeroDog];
			const FVector At = LyudSimUnits::ToUE(A.Pos);
			if (A.Moment == LyudAnimals::EMoment::None)
			{
				// (the hand's business with her over: a moment does not begin while she comes to the hand)
				A.Bond = 1.f;
				A.NoGift = 0.f;
				A.Friend = LyudAnimals::EFriend::None;
			}
			UE_LOG(LogLyudPets, Display, TEXT("PETS try gift: the hero's dog %d at (%.0f %.0f %.0f), moment %d carry %d act %d"), A.Id, At.X, At.Y, At.Z, (int32)A.Moment, A.Carry, (int32)A.Act);
		}
		else
		{
			UE_LOG(LogLyudPets, Display, TEXT("PETS try gift: no hero's dog"));
		}
		return;
	}
	if (What == TEXT("beg"))
	{
		for (LyudAnimals::FStall& S : Sim->Stalls)
		{
			if (!S.bOpen)
			{
				continue;
			}
			LyudAnimals::FAnimal* Best = nullptr;
			float BestD = TNumericLimits<float>::Max();
			for (LyudAnimals::FAnimal& A : Sim->Animals)
			{
				const float D = (A.Pos - S.Pos).Len2D();
				if (A.Kind == LyudAnimals::EKind::Cat && A.Pet == LyudAnimals::EPet::None && D < BestD)
				{
					Best = &A;
					BestD = D;
				}
			}
			if (Best)
			{
				Best->Pos = S.Pos + LyudAnimals::V3(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0.f) * (S.Front + 6.f);
				Best->Vel = LyudAnimals::V3();
				Best->Path.clear();
				Best->Hunger = 0.8f;
				Best->Bold = 0.8f;
				Best->NoStall = 0.f;
				Best->Fear = 0.f;
				Best->Act = LyudAnimals::EAct::Rest;
				Best->ActTime = 0.f;
				Best->Do = LyudAnimals::ECatDo::None;
				S.Next = 0.f;
				const FVector At = LyudSimUnits::ToUE(Best->Pos);
				UE_LOG(LogLyudPets, Display, TEXT("PETS try beg: cat %d (was %.0f m away) put at (%.0f %.0f %.0f) before stall %d"), Best->Id, BestD, At.X, At.Y, At.Z, S.Id);
			}
			return;
		}
		UE_LOG(LogLyudPets, Display, TEXT("PETS try beg: no fish stall is open"));
	}
}

FString ULyudPets::Report() const
{
	const UAnimalLifeSubsystem* Life = UAnimalLifeSubsystem::Get(this);
	const LyudAnimals::FWorld* Sim = Life ? Life->GetSim() : nullptr;
	if (!Sim || !bLoaded)
	{
		return TEXT("pets: not started");
	}
	int32 Out = 0, Sill = 0, Door = 0, Hog = 0;
	for (const FDog& D : Dogs)
	{
		Out += D.bOut ? 1 : 0;
	}
	for (const FCat& C : Cats)
	{
		Sill += Sim->Animals[C.Animal].Pet == LyudAnimals::EPet::Sill ? 1 : 0;
		Door += Sim->Animals[C.Animal].Pet == LyudAnimals::EPet::Door ? 1 : 0;
	}
	for (const LyudAnimals::FHedgehog& H : Sim->Hedgehogs)
	{
		Hog += H.State != LyudAnimals::EHog::Away ? 1 : 0;
	}
	int32 Tail = 0, Beg = 0, Open = 0;
	for (const LyudAnimals::FAnimal& A : Sim->Animals)
	{
		Tail += A.Do == LyudAnimals::ECatDo::Tail || A.Do == LyudAnimals::ECatDo::SeeIn ? 1 : 0;
		Beg += A.Do == LyudAnimals::ECatDo::Beg || A.Do == LyudAnimals::ECatDo::Scrap ? 1 : 0;
	}
	for (const LyudAnimals::FStall& S : Sim->Stalls)
	{
		Open += S.bOpen ? 1 : 0;
	}
	return FString::Printf(TEXT("pets: %d dogs (%d out on the leash), %d cats (%d on a sill, %d at a door), %d of %d hedgehogs about, feeders by the lady %d; ")
		TEXT("yard cats: %d of %d seeing somebody home, %d begging at %d open fish stalls of %d; sills: rain %d, %.0f C, sun %.1f"),
		Dogs.Num(), Out, Cats.Num(), Sill, Door, Hog, (int32)Sim->Hedgehogs.size(), Sim->bFeedByPerson ? 1 : 0,
		Tail, CatFriends.Num(), Beg, Open, FishStalls.Num(), Sim->Weather.bRain ? 1 : 0, Sim->Weather.TempC, Sim->Weather.Sun);
}

static FAutoConsoleCommandWithWorldAndArgs GPetsReport(TEXT("lyud.Pets.Report"), TEXT("Animals with people: who is out, on a sill, at a door; the hedgehogs."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (const ULyudPets* P = ULyudPets::Get(World))
		{
			UE_LOG(LogLyudPets, Display, TEXT("%s"), *P->Report());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPetsWalk(TEXT("lyud.Pets.Walk"), TEXT("lyud.Pets.Walk [n]: the n-th dog's owner goes out with it now."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudPets* P = ULyudPets::Get(World))
		{
			const int32 N = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			UE_LOG(LogLyudPets, Display, TEXT("PETS walk %d: %d"), N, P->SendOut(N) ? 1 : 0);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPetsWhere(TEXT("lyud.Pets.Where"), TEXT("lyud.Pets.Where [n] [go]: where the n-th dog and its owner are; go puts the hero 3 m from them."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudPets* P = ULyudPets::Get(World))
		{
			P->Where(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0, Args.Num() > 1 && Args[1] == TEXT("go"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPetsTry(TEXT("lyud.Pets.Try"), TEXT("lyud.Pets.Try gift|beg: Maru is ready to bring a gift now (stand within 12 m of her by day); the nearest yard cat is put 8 m before the first open fish stall, hungry and bold."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudPets* P = ULyudPets::Get(World))
		{
			P->Try(Args.Num() > 0 ? Args[0] : FString());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GPetsHogs(TEXT("lyud.Pets.Hedgehogs"), TEXT("The hedgehogs' month is forced to July (they still wait for dusk: lyud.Birds.Time 21)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudPets* P = ULyudPets::Get(World))
		{
			P->bHedgehogsNow = true;
		}
	}));

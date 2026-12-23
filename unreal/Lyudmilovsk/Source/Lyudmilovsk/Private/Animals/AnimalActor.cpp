#include "Animals/AnimalActor.h"

#include "Animals/AnimalAnimInstance.h"
#include "LyudMotion.h"
#include "Animals/AnimalCollar.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* AnimalActorAllClips[] = { TEXT("Idle"), TEXT("Walk"), TEXT("Trot"), TEXT("Run"), TEXT("Stalk"), TEXT("Watch"), TEXT("Sniff"), TEXT("Eat"),
		TEXT("Sit"), TEXT("Rest"), TEXT("Sleep"), TEXT("Groom"), TEXT("Crouch"), TEXT("Pounce"), TEXT("Hiss"), TEXT("Climb"), TEXT("Perch"),
		TEXT("Rub"), TEXT("Bark"), TEXT("PlayBow"), TEXT("Play"), TEXT("Beg") };

	/** Content/AnimalsData/animal_bodies.json (written by unreal/scripts/import_animals.py): per breed its coats, eye
	 *  textures and the stride speeds of its locomotion clips. */
	struct FBreedData
	{
		TArray<FString> Coats;
		int32 Eyes = 1;
		TMap<FName, float> Speeds;
		/** A collar (blender/animals/collar.py), in the breed's frame (cm). */
		bool bCollar = false;
		FAnimalCollarSpec Collar;
		/** Runtime eyeballs (blender/animals/gen/<Breed>/eyes.json): middle and look per eye (cm, the breed's frame). */
		TArray<FVector> EyeAt, EyeLook;
		/** Her own painted eyes (build_animal.py painted_eyes): middle, radius and outward normal per eye, her frame. */
		TArray<FVector4> PaintedAt;
		TArray<FVector> PaintedN;
		float EyeRadius = 1.f, EyePush = 0.f, IrisR = 0.85f, PupilR = 0.4f;
		/** The eyelid bones (build_animal.py measure_lids): the shutting turn (degrees; 0: no lids on this body), their
		 *  growth by shut, each eye's outward look (degrees, left first). */
		float LidCloseDeg = 0.f, LidPush = 1.f;
		float LidOutDeg[2] = { 0.f, 0.f };
		/** The lids switched off for this breed (no lid skin on its head: Breeds()), and a body with real lid shells. */
		bool bLidsOff = false, bLidGeometry = false;
		FLinearColor Iris = FLinearColor(0.07f, 0.03f, 0.012f), Sclera = FLinearColor(0.1f, 0.06f, 0.045f);
	};

	const TMap<FName, FBreedData>& Breeds()
	{
		static TMap<FName, FBreedData> Table;
		static bool bLoaded = false;
		if (bLoaded)
		{
			return Table;
		}
		bLoaded = true;
		FString Text;
		const FString Path = FPaths::ProjectContentDir() / TEXT("AnimalsData/animal_bodies.json");
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("Animals: no %s"), *Path);
			return Table;
		}
		for (const auto& KV : Root->Values)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (!KV.Value->TryGetObject(O))
			{
				continue;
			}
			FBreedData D;
			const TArray<TSharedPtr<FJsonValue>>* Coats = nullptr;
			if ((*O)->TryGetArrayField(TEXT("coats"), Coats))
			{
				for (const TSharedPtr<FJsonValue>& C : *Coats)
				{
					D.Coats.Add(C->AsString());
				}
			}
			(*O)->TryGetNumberField(TEXT("eyes"), D.Eyes);
			const TSharedPtr<FJsonObject>* Sp = nullptr;
			if ((*O)->TryGetObjectField(TEXT("speeds_cms"), Sp))
			{
				for (const auto& S : (*Sp)->Values)
				{
					D.Speeds.Add(FName(*S.Key), (float)S.Value->AsNumber());
				}
			}
			const TSharedPtr<FJsonObject>* Co = nullptr;
			if ((*O)->TryGetObjectField(TEXT("collar"), Co))
			{
				auto Vec = [&](const TCHAR* Field, FVector& Out)
				{
					const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
					if ((*Co)->TryGetArrayField(Field, A) && A->Num() == 3)
					{
						Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
					}
				};
				FString Bone;
				(*Co)->TryGetStringField(TEXT("bone"), Bone);
				D.Collar.Bone = FName(*Bone);
				Vec(TEXT("hang"), D.Collar.Hang);
				Vec(TEXT("chest_center"), D.Collar.ChestCenter);
				Vec(TEXT("forward"), D.Collar.Forward);
				double V = 0.0;
				if ((*Co)->TryGetNumberField(TEXT("chest_radius_cm"), V)) { D.Collar.ChestRadius = (float)V; }
				if ((*Co)->TryGetNumberField(TEXT("com_cm"), V)) { D.Collar.TagLength = (float)V; }
				D.bCollar = true;
			}
			const TSharedPtr<FJsonObject>* Li = nullptr;
			if ((*O)->TryGetObjectField(TEXT("lids"), Li))
			{
				double V = 0.0;
				if ((*Li)->TryGetNumberField(TEXT("close_deg"), V)) { D.LidCloseDeg = FMath::Clamp((float)V, 0.f, 150.f); }
				if ((*Li)->TryGetNumberField(TEXT("push"), V)) { D.LidPush = FMath::Clamp((float)V, 1.f, 2.f); }
				const TArray<TSharedPtr<FJsonValue>>* OutA = nullptr;
				if ((*Li)->TryGetArrayField(TEXT("out_deg"), OutA) && OutA->Num() == 2)
				{
					D.LidOutDeg[0] = (float)(*OutA)[0]->AsNumber();
					D.LidOutDeg[1] = (float)(*OutA)[1]->AsNumber();
				}
				(*Li)->TryGetBoolField(TEXT("geometry"), D.bLidGeometry);
			}
			// lids off (2026-12-23): the generated dog heads have no lid skin of their own, so turning the skin above
			// the eye down drew a hard edge and stretched the brow (Shepherd), half covered the eye (Mutt) or hardly
			// moved (Laika); Maru's eyes are painted. Their lids stay open unless the body brings real lid geometry
			// ("lids": {"geometry": true}, build_animal.py lid_shells), whatever an older animal_bodies.json or an
			// already imported mesh with lid bones says. A breed's rig can switch its own off too ("lids_off": true).
			{
				bool bOff = false;
				(*O)->TryGetBoolField(TEXT("lids_off"), bOff);
				static const FName NoLidSkin[] = { TEXT("Laika"), TEXT("Mutt"), TEXT("Shepherd"), TEXT("Maru") };
				const FName Breed(*KV.Key);
				for (const FName& N : NoLidSkin)
				{
					bOff |= Breed == N && !D.bLidGeometry;
				}
				D.bLidsOff = bOff;
			}
			const TArray<TSharedPtr<FJsonValue>>* Pe = nullptr;
			if ((*O)->TryGetArrayField(TEXT("painted_eyes"), Pe))
			{
				for (const TSharedPtr<FJsonValue>& E : *Pe)
				{
					const TArray<TSharedPtr<FJsonValue>>& V = E->AsArray();
					if (V.Num() == 7)
					{
						D.PaintedAt.Add(FVector4(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber(), V[3]->AsNumber()));
						D.PaintedN.Add(FVector(V[4]->AsNumber(), V[5]->AsNumber(), V[6]->AsNumber()).GetSafeNormal());
					}
				}
			}
			const TSharedPtr<FJsonObject>* Ey = nullptr;
			if ((*O)->TryGetObjectField(TEXT("eyeballs"), Ey))
			{
				auto Arr = [](const TSharedPtr<FJsonObject>& J, const TCHAR* Field, FVector& Out)
				{
					const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
					if (J->TryGetArrayField(Field, A) && A->Num() == 3)
					{
						Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
						return true;
					}
					return false;
				};
				const TArray<TSharedPtr<FJsonValue>>* Balls = nullptr;
				if ((*Ey)->TryGetArrayField(TEXT("balls"), Balls))
				{
					for (const TSharedPtr<FJsonValue>& B : *Balls)
					{
						FVector At, Look;
						if (Arr(B->AsObject(), TEXT("at"), At) && Arr(B->AsObject(), TEXT("look"), Look))
						{
							D.EyeAt.Add(At);
							D.EyeLook.Add(Look.GetSafeNormal());
						}
					}
				}
				double V = 0.0;
				if ((*Ey)->TryGetNumberField(TEXT("radius"), V)) { D.EyeRadius = (float)V; }
				if ((*Ey)->TryGetNumberField(TEXT("push"), V)) { D.EyePush = (float)V; }
				if ((*Ey)->TryGetNumberField(TEXT("iris_r"), V)) { D.IrisR = (float)V; }
				if ((*Ey)->TryGetNumberField(TEXT("pupil_r"), V)) { D.PupilR = (float)V; }
				FVector C;
				if (Arr(*Ey, TEXT("iris"), C)) { D.Iris = FLinearColor(C.X, C.Y, C.Z); }
				if (Arr(*Ey, TEXT("sclera"), C)) { D.Sclera = FLinearColor(C.X, C.Y, C.Z); }
			}
			Table.Add(FName(*KV.Key), D);
		}
		return Table;
	}

	FString Root(FName Breed) { return FString::Printf(TEXT("/Game/Animals/%s"), *Breed.ToString()); }

	bool IsMovingActivity(EAnimalActivity A)
	{
		switch (A)
		{
		case EAnimalActivity::Walk: case EAnimalActivity::Trot: case EAnimalActivity::Run: case EAnimalActivity::Sniff:
		case EAnimalActivity::Approach: case EAnimalActivity::Stalk: case EAnimalActivity::Chase: case EAnimalActivity::Flee:
		case EAnimalActivity::Play: case EAnimalActivity::Follow: case EAnimalActivity::Rub: case EAnimalActivity::Swim:
			return true;
		default:
			return false;
		}
	}

	/** The clip names SetActivity and the body's tick ask for. They are made once: an FName built from text hashes it
	 *  and looks it up in the name table, and UpdateClip ran through a dozen of them per body twice a frame. */
	struct FClipNames
	{
		FName Idle = TEXT("Idle"), Walk = TEXT("Walk"), Trot = TEXT("Trot"), Run = TEXT("Run"), Stalk = TEXT("Stalk");
		FName Watch = TEXT("Watch"), Sniff = TEXT("Sniff"), Eat = TEXT("Eat"), Sit = TEXT("Sit"), Rest = TEXT("Rest");
		FName Sleep = TEXT("Sleep"), Groom = TEXT("Groom"), Crouch = TEXT("Crouch"), Pounce = TEXT("Pounce"), Hiss = TEXT("Hiss");
		FName Climb = TEXT("Climb"), Perch = TEXT("Perch"), Rub = TEXT("Rub"), Bark = TEXT("Bark"), PlayBow = TEXT("PlayBow");
		FName Play = TEXT("Play"), Beg = TEXT("Beg"), SniffHand = TEXT("SniffHand"), Petted = TEXT("Petted"), RollOver = TEXT("RollOver");
		FName SitDown = TEXT("SitDown"), StandUp = TEXT("StandUp"), LieDown = TEXT("LieDown"), GetUp = TEXT("GetUp");
		// 2026-12-22 pets: a cat rubbing the legs on the spot; Maru's moments (AAnimalLifeRenderer::Drive)
		FName RubStand = TEXT("RubStand"), Wiggle = TEXT("Wiggle"), SitWag = TEXT("SitWag"), Nestle = TEXT("Nestle"), ChinRest = TEXT("ChinRest");
	};

	const FClipNames& ClipNames()
	{
		static const FClipNames Names;
		return Names;
	}
}

static void SpawnAnimalCmd(const TArray<FString>& Args, UWorld* World)
{
	if (!World || Args.Num() < 1)
	{
		return;
	}
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC)
	{
		return;
	}
	FVector Loc;
	FRotator Rot;
	PC->GetPlayerViewPoint(Loc, Rot);
	FHitResult Hit;
	const FVector Ahead = Loc + FRotator(0.f, Rot.Yaw, 0.f).Vector() * 250.f;
	FVector At = Ahead;
	if (World->LineTraceSingleByChannel(Hit, Ahead + FVector(0, 0, 300), Ahead - FVector(0, 0, 3000), ECC_Visibility))
	{
		At = Hit.ImpactPoint;
	}
	float Yaw = Rot.Yaw + 180.f;
	if (Args.Num() >= 6)
	{
		At = FVector(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), FCString::Atof(*Args[5]));
		Yaw = Args.Num() >= 7 ? FCString::Atof(*Args[6]) : Yaw;
	}
	const FTransform T(FRotator(0.f, Yaw, 0.f), At);
	AAnimalActor* A = World->SpawnActorDeferred<AAnimalActor>(AAnimalActor::StaticClass(), T);
	if (!A)
	{
		return;
	}
	A->Breed = FName(*Args[0]);
	A->Coat = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
	if (Args.Num() > 2)
	{
		if (const UEnum* E = StaticEnum<EAnimalActivity>())
		{
			const int64 V = E->GetValueByNameString(Args[2]);
			if (V != INDEX_NONE)
			{
				A->InitialActivity = (EAnimalActivity)V;
			}
		}
	}
	A->FinishSpawning(T);
}

static TAutoConsoleVariable<int32> CVarAnimalLids(TEXT("lyud.Animals.Lids"), 1, TEXT("Eyelids and blinks: 0 off, 1 as each breed says (off on the generated dog heads with no lid skin), 2 every body with lid bones (tests; a new body)."));
static TAutoConsoleVariable<int32> CVarAnimalEyes(TEXT("lyud.Animals.Eyes"), 1, TEXT("0: the eyeballs joined into the bodies, not the runtime ones (a new body)."));
static TAutoConsoleVariable<float> CVarAnimalEyePush(TEXT("lyud.Animals.EyePush"), 0.f, TEXT("Extra cm the runtime eyeballs sit forward (tuning; a new body)."));
static TAutoConsoleVariable<float> CVarAnimalEyeScale(TEXT("lyud.Animals.EyeScale"), 1.f, TEXT("Scales the runtime eyeballs (tuning; a new body)."));
static TAutoConsoleVariable<int32> CVarAnimalEyeFix(TEXT("lyud.Animals.EyeFix"), 0, TEXT("1: every animal's eyes look lyud.Animals.EyeYaw off its body's forward (tests)."));
static TAutoConsoleVariable<float> CVarAnimalEyeYaw(TEXT("lyud.Animals.EyeYaw"), 0.f, TEXT("Degrees (lyud.Animals.EyeFix)."));

static FAutoConsoleCommandWithWorldAndArgs GAnimalSpawnCmd(TEXT("Animal.Spawn"),
	TEXT("Animal.Spawn <Cat|Laika|Shepherd|Mutt> [coat] [activity] [x y z [yaw]]: an animal body 2.5 m in front of the camera, or there (testing)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SpawnAnimalCmd));

AAnimalActor::AAnimalActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimInstanceClass(UAnimalAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	// On before the mesh registers, so that it is given its update rate parameters; FitAnimRate sets them (or turns
	// this off again without lyud.Anim.Smooth).
	Body->bEnableUpdateRateOptimizations = true;
	Body->bCastDynamicShadow = true;
	Body->SetCanEverAffectNavigation(false);
	// Scene 01's lights: the club's on channel 0, the outdoor sun and moon on channel 1 only
	Body->LightingChannels.bChannel0 = true;
	Body->LightingChannels.bChannel1 = true;
}

void AAnimalActor::BeginPlay()
{
	Super::BeginPlay();
	Rng.Initialize(Seed ? Seed : GetUniqueID());
	WagPhase = Rng.FRand() * 6.28f;
	if (SetBreed(Breed, Coat))
	{
		SetActivity(InitialActivity, 0.f);
	}
}

bool AAnimalActor::SetBreed(FName InBreed, int32 InCoat)
{
	if (InBreed == Breed && Clips.Num() > 0 && Body->GetSkeletalMeshAsset())
	{
		// the same breed in another coat (a spare body taken for another animal): the mesh, the clips, the collar and
		// the eyeballs are the breed's and stay; only the coat's materials change (and the painted eyes' material
		// instances, which are made of them). The clip starts afresh, as it always did here.
		Coat = InCoat;
		const bool bPaintedEyes = BodyMIDs.Num() > 0;
		ApplyCoat();
		if (bPaintedEyes)
		{
			UpdateEyes();
		}
		PlayingClip = NAME_None;
		PendingClip = NAME_None;
		UpdateClip(0.f);
		return true;
	}
	const FString R = Root(InBreed);
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s/SK_%s.SK_%s"), *R, *InBreed.ToString(), *InBreed.ToString()));
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("Animal: no mesh for %s"), *InBreed.ToString());
		return false;
	}
	Breed = InBreed;
	Coat = InCoat;
	Body->SetSkinnedAssetAndUpdate(Mesh);
	Body->SetAnimInstanceClass(UAnimalAnimInstance::StaticClass());
	Body->SetRelativeScale3D(FVector(Size));
	Clips.Reset();
	for (const TCHAR* C : AnimalActorAllClips)
	{
		if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s/Anims/A_%s_%s.A_%s_%s"), *R, *InBreed.ToString(), C, *InBreed.ToString(), C)))
		{
			Clips.Add(C, Seq);
		}
	}
	// the transitions between standing, sitting and lying (gaits.py, 2026-12-22), and the clips of the pets' round (a
	// cat's RubStand, Petted and SniffHand; Maru's moments): a breed imported before them has none, and each breed has
	// only some, so its packages are looked for once per breed (not a failed load, and a log line, for every body taken)
	{
		static TMap<FName, uint16> OptionalMask;
		const FClipNames& CN = ClipNames();
		const FName Tr[] = { CN.SitDown, CN.StandUp, CN.LieDown, CN.GetUp, CN.SniffHand, CN.Petted, CN.RubStand, CN.Wiggle,
			CN.SitWag, CN.Nestle, CN.ChinRest };
		constexpr int32 NumOptional = UE_ARRAY_COUNT(Tr);
		static_assert(NumOptional <= 16, "OptionalMask is 16 bits");
		const uint16* Mask = OptionalMask.Find(InBreed);
		if (!Mask)
		{
			uint16 M = 0;
			for (int32 I = 0; I < NumOptional; I++)
			{
				if (FPackageName::DoesPackageExist(FString::Printf(TEXT("%s/Anims/A_%s_%s"), *R, *InBreed.ToString(), *Tr[I].ToString())))
				{
					M |= (uint16)(1u << I);
				}
			}
			Mask = &OptionalMask.Add(InBreed, M);
		}
		for (int32 I = 0; I < NumOptional; I++)
		{
			if (*Mask & (1u << I))
			{
				if (UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s/Anims/A_%s_%s.A_%s_%s"), *R, *InBreed.ToString(), *Tr[I].ToString(), *InBreed.ToString(), *Tr[I].ToString())))
				{
					Clips.Add(Tr[I], Seq);
				}
			}
		}
	}
	ClipSpeeds.Reset();
	LidCloseDeg = 0.f;
	LidPush = 1.f;
	if (const FBreedData* D = Breeds().Find(InBreed))
	{
		ClipSpeeds = D->Speeds;
		// (lyud.Animals.Lids: 0 none blink, 1 as the breeds say, 2 every body with lid bones, even those switched off)
		const int32 LidMode = CVarAnimalLids.GetValueOnGameThread();
		LidCloseDeg = LidMode == 0 || (D->bLidsOff && LidMode != 2) ? 0.f : D->LidCloseDeg;
		LidPush = D->LidPush;
		LidOutDeg[0] = D->LidOutDeg[0];
		LidOutDeg[1] = D->LidOutDeg[1];
	}
	BlinkT = -1.f;
	BlinkWait = Rng.FRandRange(0.5f, 4.f);
	// the highest play rate a gait may take: enough for the breed's run to cover the fastest flight its life drives a
	// body of it at, per metre of its size: a young one's sprint (AnimalSim.cpp BodyOf/GaitSpeed: 8 m/s for a cat, 8.5 x
	// the breed's 0.75 / 1 / 1.1 for a dog, x 0.8 young) on the smallest young body (0.6 x 0.92), never under the old 2.7.
	// Round 2's shorter runs (the cat's 4.5 -> 3.4 m/s, the Mutt's 3.7 -> 1.8) had the smallest fleeing kittens and pups
	// at the 2.7 cap, their feet sliding. Made once per breed; until the Mac reimport the old speeds keep it at 2.7-3.5
	{
		static const FName MuttBreed(TEXT("Mutt")), ShepherdBreed(TEXT("Shepherd"));
		const float* RunCms = ClipSpeeds.Find(ClipNames().Run);
		const float TopPerSize = IsCat() ? 1160.f : (InBreed == MuttBreed ? 925.f : (InBreed == ShepherdBreed ? 1355.f : 1235.f));
		MaxGaitRate = FMath::Clamp(TopPerSize * 1.05f / FMath::Max(RunCms ? *RunCms : 400.f, 50.f), 2.7f, 6.f);
	}
	ApplyCoat();
	UpdateCollar();
	UpdateEyes();
	FitAnimRate();
	PlayingClip = NAME_None;
	PendingClip = NAME_None;
	UpdateClip(0.f);
	return true;
}

void AAnimalActor::FitAnimRate()
{
	USkeletalMesh* SK = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	FAnimUpdateRateParameters* Rate = SK && LyudMotion::Smooth() ? Body->AnimUpdateRateParams : nullptr;
	if (!Rate)
	{
		// without lyud.Anim.Smooth the engine's own thresholds would go to every third frame from a few metres: posed
		// every frame, as before
		if (Body)
		{
			Body->bEnableUpdateRateOptimizations = false;
		}
		return;
	}
	Body->bEnableUpdateRateOptimizations = true;
	// The townsfolk's thresholds (PeopleLife.cpp BodyFor: every frame within ~20 m, every second one to ~45 m, every
	// third beyond, the frames between interpolated), made for a body a metre round. The engine compares them with the
	// square of the bounds' radius on screen, so a cat half that size would reach them at half the distance: they are
	// scaled by the square of its radius to a person's, never above a person's, to keep the same distances.
	const float K = FMath::Clamp(SK->GetBounds().SphereRadius * Size / 100.f, 0.1f, 1.f);
	Rate->BaseVisibleDistanceFactorThesholds = { 0.05f * K * K, 0.022f * K * K };
	Rate->MaxEvalRateForInterpolation = LyudMotion::AnimInterpRate();
}

void AAnimalActor::SetFarTick(bool bFar)
{
	const float Want = bFar ? 0.05f : 0.f;
	if (PrimaryActorTick.TickInterval != Want)
	{
		SetActorTickInterval(Want);
	}
	if (Collar)
	{
		Collar->SetFar(bFar);
		// drawn again: a collar that stopped while the body was in the pool ticks again
		if (!Collar->IsComponentTickEnabled())
		{
			Collar->SetComponentTickEnabled(true);
		}
		// far off (50 m on) the tag only hangs at rest under the neck, and is not drawn past 30 m (its draw distance,
		// MakePart): a few looks a second there, not every frame
		const float CollarWant = bFar ? 0.2f : 0.f;
		if (Collar->PrimaryComponentTick.TickInterval != CollarWant)
		{
			Collar->SetComponentTickInterval(CollarWant);
		}
	}
}

void AAnimalActor::UpdateCollar()
{
	const FBreedData* D = Breeds().Find(Breed);
	if (!D || !D->bCollar)
	{
		if (Collar)
		{
			Collar->DestroyComponent();
			Collar = nullptr;
		}
		return;
	}
	if (!Collar)
	{
		Collar = NewObject<UAnimalCollarComponent>(this, TEXT("Collar"));
		Collar->RegisterComponent();
	}
	Collar->Setup(Body, D->Collar, Root(Breed) / FString::Printf(TEXT("SM_%s_Collar.SM_%s_Collar"), *Breed.ToString(), *Breed.ToString()),
		Root(Breed) / FString::Printf(TEXT("SM_%s_Tag.SM_%s_Tag"), *Breed.ToString(), *Breed.ToString()));
}

void AAnimalActor::UpdateEyes()
{
	for (UStaticMeshComponent* C : Eyeballs)
	{
		if (C)
		{
			C->DestroyComponent();
		}
	}
	Eyeballs.Reset();
	EyeMIDs.Reset();
	BodyMIDs.Reset();
	// the new instances start without a gaze: the first one is always written
	SentGaze[0] = SentGaze[1] = SentShift[0] = SentShift[1] = FVector(1e6);
	const FBreedData* D = Breeds().Find(Breed);
	USkeletalMesh* SK = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (D && D->PaintedAt.Num() == 2 && SK && SK->GetRefSkeleton().FindBoneIndex(TEXT("head")) != INDEX_NONE)
	{
		// her painted eyes look about: M_AnimalBody reads the texture shifted inside each eye (EyeX_At, EyeX_Shift)
		const FTransform HeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(SK->GetRefSkeleton(), SK->GetRefSkeleton().FindBoneIndex(TEXT("head")));
		const TArray<FName> BodySlots = Body->GetMaterialSlotNames();
		for (int32 i = 0; i < BodySlots.Num(); i++)
		{
			if (!BodySlots[i].ToString().Contains(TEXT("Fur")) && !BodySlots[i].ToString().Contains(TEXT("Eye")))
			{
				if (UMaterialInstanceDynamic* M = Body->CreateDynamicMaterialInstance(i))
				{
					for (int32 S = 0; S < 2; S++)
					{
						const FVector4& A = D->PaintedAt[S];
						M->SetVectorParameterValue(S ? TEXT("EyeR_At") : TEXT("EyeL_At"), FLinearColor(A.X, A.Y, A.Z, A.W));
					}
					BodyMIDs.Add(M);
				}
			}
		}
		for (int32 S = 0; S < 2; S++)
		{
			const FVector4& A = D->PaintedAt[S];
			PaintedInHead[S] = FTransform(FVector(A.X, A.Y, A.Z)).GetRelativeTransform(HeadRef).GetLocation();
			PaintedNInHead[S] = HeadRef.InverseTransformVectorNoScale(D->PaintedN[S]);
			PaintedR[S] = A.W;
		}
		return;
	}
	if (!D || D->EyeAt.Num() != 2 || !SK || CVarAnimalEyes.GetValueOnGameThread() == 0)
	{
		return;
	}
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* EyeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Characters/Humans/Materials/M_HumanEyeball.M_HumanEyeball"));
	const int32 HeadBone = SK->GetRefSkeleton().FindBoneIndex(TEXT("head"));
	if (!Sphere || !EyeMat || HeadBone == INDEX_NONE)
	{
		return;
	}
	// the eyeballs build_animal.py joined into the body stay in the mesh, hidden
	const TArray<FName> Slots = Body->GetMaterialSlotNames();
	if (const FSkeletalMeshRenderData* RD = SK->GetResourceForRendering())
	{
		for (int32 L = 0; L < RD->LODRenderData.Num(); L++)
		{
			for (int32 S = 0; S < RD->LODRenderData[L].RenderSections.Num(); S++)
			{
				const int32 Mi = RD->LODRenderData[L].RenderSections[S].MaterialIndex;
				if (Slots.IsValidIndex(Mi) && Slots[Mi].ToString().Contains(TEXT("Eye")))
				{
					Body->ShowMaterialSection(Mi, S, false, L);
				}
			}
		}
	}
	const FTransform HeadRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(SK->GetRefSkeleton(), HeadBone);
	const float R = D->EyeRadius * CVarAnimalEyeScale.GetValueOnGameThread();
	const float Push = D->EyePush + CVarAnimalEyePush.GetValueOnGameThread();
	for (int32 S = 0; S < 2; S++)
	{
		const FVector At = D->EyeAt[S] + D->EyeLook[S] * Push;
		const FTransform InMesh(D->EyeLook[S].Rotation(), At, FVector(R / 50.f));
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Sphere);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetReceivesDecals(false);
		// they move with the head every frame: out of the distance fields and Lumen (perf checklist)
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->SetLightingChannels(true, true, false);       // the sun is channel 1, as on the body
		// a dog's eyeball, a couple of centimetres, is under a pixel well before 50 m (20 m on Low, which scales draw
		// distances by 0.4: about a pixel there): past it its two draws are culled, as the townsfolk's (60 m for theirs)
		C->SetCullDistance(5000.f);
		C->SetupAttachment(Body, TEXT("head"));
		C->SetRelativeTransform(InMesh.GetRelativeTransform(HeadRef));
		C->RegisterComponent();
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(EyeMat, C);
		M->SetVectorParameterValue(TEXT("Size"), FLinearColor(R, R, R, 0.f));
		M->SetVectorParameterValue(TEXT("IrisColor"), D->Iris);
		M->SetVectorParameterValue(TEXT("ScleraColor"), D->Sclera);
		M->SetScalarParameterValue(TEXT("IrisR"), D->IrisR * R);
		M->SetScalarParameterValue(TEXT("PupilR"), D->PupilR * R);
		C->SetMaterial(0, M);
		Eyeballs.Add(C);
		EyeMIDs.Add(M);
	}
}

void AAnimalActor::TickLids(float DeltaSeconds)
{
	UAnimalAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	FAnimalOverlay& O = A->Over;
	O.LidCloseDeg = LidCloseDeg;
	O.LidPush = LidPush;
	O.LidOutDeg[0] = LidOutDeg[0];
	O.LidOutDeg[1] = LidOutDeg[1];
	if (LidCloseDeg <= 0.f)
	{
		// (a body imported before the lid bones, or painted eyes: nothing to move)
		O.Lid = 0.f;
		return;
	}
	// where the lids rest: shut asleep (the Sleep clip keys them shut too, the overlay only adds what it lacks), heavy
	// lying or sitting in the sun and being stroked, a little down lying at ease, wide open when afraid
	const bool bAsleep = Act == EAnimalActivity::Sleep || Act == EAnimalActivity::Lap;
	const bool bLying = Act == EAnimalActivity::Rest || Act == EAnimalActivity::Perch;
	const bool bSunSitting = bBasking && (Act == EAnimalActivity::Sit || Act == EAnimalActivity::Groom);
	float RestWant = bAsleep ? 1.f : Act == EAnimalActivity::Petted ? 0.55f : (bBasking && bLying) ? 0.6f : bSunSitting ? 0.45f
		: bLying ? 0.12f : 0.f;
	if (Fear > 0.4f)
	{
		RestWant = 0.f;
	}
	// (falling asleep the eyes close slowly; they open quicker, woken)
	LidRest = FMath::FInterpTo(LidRest, RestWant, DeltaSeconds, RestWant > LidRest ? 1.2f : 4.f);
	// blinks: a quick one every 2-6 s (one in six doubled); drowsy (in the sun, stroked, lying) a slow, long one less
	// often; a cat at ease looking at someone it is not afraid of gives the slow blink, a cat's sign of trust
	const bool bDrowsy = bBasking || Act == EAnimalActivity::Petted || bLying;
	if (BlinkT >= 0.f)
	{
		BlinkT += DeltaSeconds;
		if (BlinkT >= BlinkLen)
		{
			BlinkT = -1.f;
			if (bBlinkAgain)
			{
				bBlinkAgain = false;
				BlinkWait = 0.1f;
			}
		}
	}
	else if (!bAsleep && (BlinkWait -= DeltaSeconds) <= 0.f)
	{
		const bool bTrustBlink = IsCat() && bLookActive && Fear < 0.2f && Excite < 0.4f && Rng.FRand() < 0.35f;
		BlinkT = 0.f;
		if (bTrustBlink || (bDrowsy && Rng.FRand() < 0.6f))
		{
			BlinkLen = bTrustBlink ? Rng.FRandRange(0.9f, 1.3f) : Rng.FRandRange(0.45f, 0.75f);
			BlinkWait = Rng.FRandRange(3.f, 7.f);
		}
		else
		{
			BlinkLen = Rng.FRandRange(0.15f, 0.22f);
			BlinkWait = Rng.FRandRange(2.f, 6.f);
			bBlinkAgain = Rng.FRand() < 0.17f;
		}
	}
	// a blink: down fast (a third of it), held a moment, up slower
	float Blink = 0.f;
	if (BlinkT >= 0.f)
	{
		const float U = BlinkT / FMath::Max(BlinkLen, 0.05f);
		Blink = U < 0.35f ? FMath::SmoothStep(0.f, 0.35f, U) : U < 0.45f ? 1.f : 1.f - FMath::SmoothStep(0.45f, 1.f, U);
	}
	O.Lid = FMath::Max(LidRest, Blink);
}

void AAnimalActor::TickEyes(float DeltaSeconds)
{
	if (EyeMIDs.Num() != 2 && BodyMIDs.Num() == 0)
	{
		return;
	}
	EyeClock += DeltaSeconds;
	// The material instances are only written for an animal on screen, and only when the value moved visibly.
	const bool bSeen = Body->WasRecentlyRendered(0.2f);
	if (EyeClock >= EyeSaccadeAt)
	{
		EyeSaccadeAt = EyeClock + Rng.FRandRange(0.4f, 2.5f);
		EyeSaccade = FVector2D(Rng.FRandRange(-5.f, 5.f), Rng.FRandRange(-3.f, 3.f));
	}
	// Out of sight the gaze is not worked out at all (the head's socket transform and the eye maths per body a frame):
	// seen again, it eases from where it was to where she looks in about a tenth of a second, as after a saccade.
	if (!bSeen)
	{
		return;
	}
	if (BodyMIDs.Num() > 0)
	{
		// the painted iris slides across the eye toward what she looks at: the target's direction off the eye's own
		// outward normal, at most ~35 deg, a quarter of the eye's radius at that (more smears the pupil)
		static const FName HeadName(TEXT("head"));
		const FTransform HeadW = Body->GetSocketTransform(HeadName);
		for (int32 S = 0; S < 2; S++)
		{
			const FVector At = HeadW.TransformPosition(PaintedInHead[S]);
			const FVector N = HeadW.TransformVectorNoScale(PaintedNInHead[S]);
			FVector Dir = N;
			if (CVarAnimalEyeFix.GetValueOnGameThread())
			{
				Dir = FRotator(0.f, CVarAnimalEyeYaw.GetValueOnGameThread(), 0.f).RotateVector(N);
			}
			else if (LookWeight > 0.05f)
			{
				Dir = FMath::Lerp(N, (LookWorld - At).GetSafeNormal(), LookWeight).GetSafeNormal();
			}
			// small saccades on top, in the eye's own plane
			const FVector Side = FVector::CrossProduct(N, FVector::UpVector).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Side, N);
			Dir = (Dir + Side * FMath::DegreesToRadians(EyeSaccade.X) + Up * FMath::DegreesToRadians(EyeSaccade.Y)).GetSafeNormal();
			FVector T = Dir - N * FVector::DotProduct(Dir, N);              // across the eye
			const float Off = FMath::Min(T.Size(), 0.57f) / 0.57f;          // sin 35 deg = all the way
			T = T.GetSafeNormal() * Off * PaintedR[S] * 0.25f;
			PaintShift[S] = FMath::Lerp(PaintShift[S], T, FMath::Min(1.f, DeltaSeconds * 20.f));
		}
		// (a thousandth of a centimetre is far under a pixel on an iris a centimetre wide)
		if (!PaintShift[0].Equals(SentShift[0], 1e-3f) || !PaintShift[1].Equals(SentShift[1], 1e-3f))
		{
			static const FName EyeLShiftName(TEXT("EyeL_Shift")), EyeRShiftName(TEXT("EyeR_Shift"));
			SentShift[0] = PaintShift[0];
			SentShift[1] = PaintShift[1];
			for (UMaterialInstanceDynamic* M : BodyMIDs)
			{
				M->SetVectorParameterValue(EyeLShiftName, FLinearColor(PaintShift[0].X, PaintShift[0].Y, PaintShift[0].Z, 0.f));
				M->SetVectorParameterValue(EyeRShiftName, FLinearColor(PaintShift[1].X, PaintShift[1].Y, PaintShift[1].Z, 0.f));
			}
		}
		return;
	}
	for (int32 S = 0; S < 2; S++)
	{
		const FTransform T = Eyeballs[S]->GetComponentTransform();
		// straight on (the ball's X) or toward what she looks at, at most 35 deg off; a little wander on top
		FVector Want = FVector::ForwardVector;
		if (CVarAnimalEyeFix.GetValueOnGameThread())
		{
			const FVector F = Body->GetComponentTransform().TransformVectorNoScale(FRotator(0.f, CVarAnimalEyeYaw.GetValueOnGameThread(), 0.f).Vector());
			Want = T.InverseTransformVectorNoScale(F);
		}
		else if (LookWeight > 0.05f)
		{
			Want = FMath::Lerp(FVector::ForwardVector, T.InverseTransformVectorNoScale((LookWorld - T.GetLocation()).GetSafeNormal()), LookWeight);
		}
		FRotator Rot = Want.GetSafeNormal().Rotation();
		Rot.Yaw = FMath::Clamp(FRotator::NormalizeAxis(Rot.Yaw + EyeSaccade.X), -35.f, 35.f);
		Rot.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rot.Pitch + EyeSaccade.Y), -20.f, 20.f);
		EyeGaze[S] = FMath::Lerp(EyeGaze[S], Rot.Vector(), FMath::Min(1.f, DeltaSeconds * 20.f));
		// (a unit vector moved by 1e-4 is a turn of under a hundredth of a degree)
		if (!EyeGaze[S].Equals(SentGaze[S], 1e-4f))
		{
			static const FName GazeName(TEXT("Gaze"));
			SentGaze[S] = EyeGaze[S];
			EyeMIDs[S]->SetVectorParameterValue(GazeName, FLinearColor(EyeGaze[S].X, EyeGaze[S].Y, EyeGaze[S].Z, 0.f));
		}
	}
}

void AAnimalActor::ApplyCoat()
{
	const FBreedData* D = Breeds().Find(Breed);
	if (!D || D->Coats.Num() == 0)
	{
		return;
	}
	const FString& CoatName = D->Coats[FMath::Clamp(Coat, 0, D->Coats.Num() - 1)];
	const FString R = Root(Breed);
	const FString B = Breed.ToString();
	UMaterialInterface* BodyM = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/MI_%s_%s_Body.MI_%s_%s_Body"), *R, *B, *CoatName, *B, *CoatName));
	UMaterialInterface* FurM = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/MI_%s_%s_Fur.MI_%s_%s_Fur"), *R, *B, *CoatName, *B, *CoatName));
	const int32 EyeI = FMath::Clamp(Coat, 0, FMath::Max(D->Eyes, 1) - 1);
	UMaterialInterface* EyeM = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s/MI_%s_Eye_%d.MI_%s_Eye_%d"), *R, *B, EyeI, *B, EyeI));
	const TArray<FName> Slots = Body->GetMaterialSlotNames();
	for (int32 i = 0; i < Slots.Num(); i++)
	{
		const FString S = Slots[i].ToString();
		UMaterialInterface* M = S.Contains(TEXT("Fur")) ? FurM : (S.Contains(TEXT("Eye")) ? EyeM : BodyM);
		if (M)
		{
			Body->SetMaterial(i, M);
		}
	}
}

UAnimalAnimInstance* AAnimalActor::Anim() const
{
	return Body ? Cast<UAnimalAnimInstance>(Body->GetAnimInstance()) : nullptr;
}

UAnimSequence* AAnimalActor::Clip(FName Name) const
{
	const TObjectPtr<UAnimSequence>* S = Clips.Find(Name);
	return S ? S->Get() : nullptr;
}

void AAnimalActor::SetActivity(EAnimalActivity Activity, float SpeedCms)
{
	if (Activity == EAnimalActivity::Pounce && bPounceDone)
	{
		// its life's pounce outlasts the clip: it grooms after it instead of pouncing again from the start every frame
		// the clip ends (the one-shot restarted with a fresh blend)
		Speed = SpeedCms;
		return;
	}
	bPounceDone = false;
	const bool bChanged = Activity != Act;
	// lying down and getting up take a moment: curled asleep to standing in 0.3 s was a snap (a sleeping cat woken, a
	// dog lying down at the door)
	auto Lying = [](EAnimalActivity X) { return X == EAnimalActivity::Sleep || X == EAnimalActivity::Rest || X == EAnimalActivity::Lap; };
	// (lyud.Anim.Smooth 0: 0.3 s for every change, as it was)
	const float Blend = LyudMotion::Smooth() && bChanged && (Lying(Act) || Lying(Activity)) && Activity != EAnimalActivity::Flee ? 0.7f : 0.3f;
	Act = Activity;
	Speed = SpeedCms;
	if (bChanged && Activity == EAnimalActivity::Pounce)
	{
		PlayingClip = NAME_None;      // restart the one-shot
	}
	UpdateClip(bChanged ? Blend : 0.25f);
}

FName AAnimalActor::TransitionFor(FName From, FName To) const
{
	const FClipNames& N = ClipNames();
	// standing still (or about to): a walk stopping to sit or lie counts; into a walk or a run it only cross-fades (the
	// body moves off at once, and a second of getting up would slide it)
	// (the pets' round's clips are standing (Wiggle, SniffHand), sitting (SitWag, Nestle, Petted: a cat's and a dog's are
	// sat) or lying (ChinRest) ones like the rest)
	const bool bFromStand = From == N.Idle || From == N.Watch || From == N.Sniff || From == N.Eat || From == N.Bark
		|| From == N.Walk || From == N.Trot || From == N.Wiggle || From == N.SniffHand;
	const bool bToStand = To == N.Idle || To == N.Watch || To == N.Sniff || To == N.Eat || To == N.Bark || To == N.Wiggle
		|| To == N.SniffHand;
	const bool bFromSit = From == N.Sit || From == N.Beg || From == N.Groom || From == N.SitWag || From == N.Nestle
		|| From == N.Petted;
	const bool bToSit = To == N.Sit || To == N.Beg || To == N.Groom || To == N.SitWag || To == N.Nestle || To == N.Petted;
	const bool bFromLie = From == N.Rest || From == N.Sleep || From == N.ChinRest;
	const bool bToLie = To == N.Rest || To == N.Sleep || To == N.ChinRest;
	if (bFromStand && bToSit)
	{
		return N.SitDown;
	}
	if (bFromSit && bToStand)
	{
		return N.StandUp;
	}
	if (bFromStand && bToLie)
	{
		return N.LieDown;
	}
	if (bFromLie && bToStand)
	{
		return N.GetUp;
	}
	return NAME_None;
}

FName AAnimalActor::ClipFor(EAnimalActivity A) const
{
	const FClipNames& N = ClipNames();
	const bool bCat = IsCat();
	switch (A)
	{
	case EAnimalActivity::Sleep: return N.Sleep;
	case EAnimalActivity::Rest: return N.Rest;
	case EAnimalActivity::Sit: return N.Sit;
	case EAnimalActivity::Groom: return N.Groom;
	case EAnimalActivity::Eat: return N.Eat;
	case EAnimalActivity::Watch: return N.Watch;
	case EAnimalActivity::Greet: return N.Sniff;
	case EAnimalActivity::Beg: return bCat ? N.Sit : N.Beg;
	case EAnimalActivity::PlayBow: return bCat ? N.Crouch : N.PlayBow;
	case EAnimalActivity::Crouch: return bCat ? N.Crouch : N.PlayBow;
	case EAnimalActivity::Pounce: return bCat ? N.Pounce : N.Play;
	case EAnimalActivity::Hiss: return bCat ? N.Hiss : N.Bark;
	case EAnimalActivity::Bark: return bCat ? N.Watch : N.Bark;
	case EAnimalActivity::Climb: return bCat ? N.Climb : N.Idle;
	case EAnimalActivity::Perch: return bCat ? N.Perch : N.Rest;
	// with a friend (the stroke's lean and the roll onto the side are the renderer's; own clips can take these names later)
	case EAnimalActivity::SniffHand: return Clip(N.SniffHand) ? N.SniffHand : N.Sniff;
	case EAnimalActivity::Petted: return Clip(N.Petted) ? N.Petted : N.Sit;
	case EAnimalActivity::RollOver: return Clip(N.RollOver) ? N.RollOver : N.Rest;
	case EAnimalActivity::Lap: return N.Sleep;
	default: return N.Idle;
	}
}

void AAnimalActor::UpdateClip(float BlendTime)
{
	UAnimalAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	const FClipNames& N = ClipNames();
	FName Want;
	float Rate = 1.f;
	bool bLoop = true;
	// the gait goes by the ground the body really covers (the spring's speed, a turn on the spot counted as steps), not
	// by the life's speed alone: walking on the spot against a wall it stands, and a slow creep is a slow walk instead
	// of an Idle sliding along (lyud.Anim.Smooth 0: the life's speed, as it was)
	const bool bReal = LyudMotion::Smooth() && bPlaced;
	const float S = (bReal ? GaitSpeed : Speed) / FMath::Max(Size, 0.3f);    // a kitten's stride is shorter
	const bool bWasGait = PlayingClip == TEXT("Walk") || PlayingClip == TEXT("Trot") || PlayingClip == TEXT("Run")
		|| PlayingClip == TEXT("Stalk") || PlayingClip == TEXT("Rub");
	const bool bGait = bReal ? S > (bWasGait ? 3.f : 6.f) : Speed > 8.f;
	// standing and turning round on the spot (its life turning it to something, Place easing a jump in its heading):
	// the walk's steps at the turn's pace, as an animal steps round, instead of Idle skating about its middle
	const bool bStepRound = bReal && bTurnStep && !IsMovingActivity(Act) && bGait && MomentClip.IsNone()
		&& (Act == EAnimalActivity::Stand || Act == EAnimalActivity::Watch);
	if (bStepRound)
	{
		const float* W = ClipSpeeds.Find(N.Walk);
		Want = N.Walk;
		Rate = FMath::Clamp(S / (W ? *W : 60.f), 0.5f, 1.4f);
	}
	else if (IsMovingActivity(Act) && bGait)
	{
		// the gait by speed (hysteresis round the switch points), at a rate that keeps the feet planted
		const float* W = ClipSpeeds.Find(N.Walk);
		const float* T = ClipSpeeds.Find(N.Trot);
		const float* R = ClipSpeeds.Find(N.Run);
		const float* St = ClipSpeeds.Find(N.Stalk);
		const float Ws = W ? *W : 60.f, Ts = T ? *T : 150.f, Rs = R ? *R : 400.f;
		if (Act == EAnimalActivity::Stalk && St && Clip(N.Stalk))
		{
			Want = N.Stalk;
			Rate = S / *St;
		}
		else if (bReal && Act == EAnimalActivity::Swim)
		{
			// paddling is the walk's stride whatever the pace (a small dog or a pup keeping up in the sea broke into a trot
			// in the water) (lyud.Anim.Smooth 0: by speed, as it was)
			Want = N.Walk;
			Rate = FMath::Max(S / Ws, 0.6f);     // never slower than treading water (below)
		}
		else if (Act == EAnimalActivity::Rub && Clip(N.Rub))
		{
			Want = N.Rub;
			Rate = FMath::Clamp(S / (Ws * 0.5f), 0.5f, 1.5f);
		}
		else
		{
			const float Up1 = (Ws + Ts) * 0.5f, Up2 = (Ts + Rs) * 0.5f;
			const bool bWas = PlayingClip == N.Trot || PlayingClip == N.Run;
			if (S > Up2 * (PlayingClip == N.Run ? 0.9f : 1.05f))
			{
				Want = N.Run;
				Rate = S / Rs;
			}
			else if (S > Up1 * (bWas ? 0.9f : 1.05f))
			{
				Want = N.Trot;
				Rate = S / Ts;
			}
			else
			{
				Want = N.Walk;
				Rate = S / Ws;
			}
		}
		// (the old floor of 0.35 slid the feet below a third of the stride speed: 20 cm/s for a cat, 43 for a big dog)
		// (and the old ceiling of 2.2 slid a kitten's feet in a flat-out flight: 6.4 m/s on a body of 0.6, 2.6 times the
		// run's stride speed; a grown animal's sprint stays under 1.9. The ceiling now comes from the breed's run speed:
		// MaxGaitRate, SetBreed)
		Rate = FMath::Clamp(Rate, bReal ? 0.05f : 0.35f, bReal ? MaxGaitRate : 2.2f);
	}
	else
	{
		Want = ClipFor(Act);
		bLoop = Act != EAnimalActivity::Pounce;
		// a clip of its own for the moment (Maru's: AAnimalLifeRenderer::Drive), when the breed has it and it stands still
		if (!MomentClip.IsNone() && !IsMovingActivity(Act) && Act != EAnimalActivity::Pounce && Clip(MomentClip))
		{
			Want = MomentClip;
		}
		// a still play act for a dog bounces on the spot; stopped mid-walk: stands
		if (IsMovingActivity(Act))
		{
			Want = Act == EAnimalActivity::Play && !IsCat() ? N.Play : (Act == EAnimalActivity::Sniff ? N.Sniff : N.Idle);
			// a cat rubbing the legs it stands at (its life keeps it on the spot: 6-14 s of Idle with a purr) rubs in place
			// (lyud.Anim.Smooth 0: Idle, as it was)
			// (its own clip of rubbing on the spot when the breed has one: the walk's steps played in place skated)
			if (bReal && Act == EAnimalActivity::Rub && (Clip(N.RubStand) || Clip(N.Rub)))
			{
				Want = Clip(N.RubStand) ? N.RubStand : N.Rub;
			}
			// a stalking cat held up stays low (it stood up tall in Idle between creeps); a dog afloat beside the swimmer
			// treads water (it hung still in the sea, legs straight down in Idle) (lyud.Anim.Smooth 0: Idle, as it was)
			else if (bReal && Act == EAnimalActivity::Stalk && IsCat())
			{
				Want = N.Crouch;
			}
			else if (bReal && Act == EAnimalActivity::Swim)
			{
				Want = N.Walk;
				Rate = 0.6f;
			}
		}
	}
	UAnimSequence* Seq = Clip(Want);
	if (!Seq)
	{
		Want = N.Idle;
		Seq = Clip(Want);
		if (!Seq)
		{
			return;
		}
	}
	// standing to sitting or lying down and back: a transition clip plays first, Tick hands over to the loop when it is
	// done (lyud.Anim.Smooth 0: the cross-fade alone, as it was)
	if (!PendingClip.IsNone())
	{
		if (Want == PendingClip)
		{
			return;
		}
		PendingClip = NAME_None;          // something else is wanted meanwhile: it fades in over the transition
	}
	// (not unseen: a body just made, sitting or asleep from the start, played SitDown/LieDown, and Tick's hand-over then
	// faded the loop in from the transition's standing first frame as it came into view)
	// (nor a body not yet placed for the animal it shows: a spare body handed to another animal in the frame it was let
	// go is still "rendered", and with a coat to change SetBreed put it in the old animal's clip first: the new one stood
	// up or lay down from the last one's pose as it appeared)
	else if (Want != PlayingClip && BlendTime > 0.f && bReal && Body->WasRecentlyRendered(0.25f))
	{
		const FName T = TransitionFor(PlayingClip, Want);
		if (UAnimSequence* TSeq = T.IsNone() ? nullptr : Clip(T))
		{
			// the transitions start on Idle's, Sit's or Rest's first frame and end on Sit's, Rest's or Idle's: from or into
			// anything else (curled asleep, begging, grooming) the activity's own fade (0.7 s for sleep), not a snap
			// (LieDown into the curled ring in 0.25 s, the ring to GetUp's first frame in 0.2)
			const bool bFromItsStart = PlayingClip != N.Sleep && PlayingClip != N.Beg && PlayingClip != N.Groom;
			const bool bToItsEnd = Want != N.Sleep && Want != N.Beg && Want != N.Groom;
			A->Play(T, TSeq, 1.f, false, bFromItsStart ? 0.2f : FMath::Max(BlendTime, 0.2f), true);
			PlayingClip = T;
			PendingClip = Want;
			PendingBlend = bToItsEnd ? 0.25f : FMath::Max(BlendTime, 0.25f);
			return;
		}
	}
	if (Want != PlayingClip)
	{
		A->Play(Want, Seq, Rate, bLoop, BlendTime, !bLoop);
		PlayingClip = Want;
	}
	else
	{
		A->SetRate(Want, Rate);
	}
}

void AAnimalActor::Place(const FVector& Location, float YawDeg, float PitchDeg, float RollDeg, bool bFar, float InDt)
{
	const float Dt = InDt >= 0.f ? InDt : (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	const bool bFar4m = FVector::DistSquared(ShownPos, Location) > 400.0 * 400.0;
	if (LyudMotion::Smooth() && bPlaced && Dt <= 0.f && !bFar4m)
	{
		// no time went by (a paused or stepped world): the body stays where it is shown (snapping it onto its life's place
		// threw it the springs' lag, a few cm, and dropped their speeds)
		return;
	}
	if (!LyudMotion::Smooth() || !bPlaced || Dt <= 0.f || bFar4m)
	{
		// a body shown anew or put somewhere else (a load, a teleport, a catch-up out of sight): the gait goes by its
		// life's speed till its own is known (the old one kept a trot going on the spot for a moment)
		const bool bFresh = !bPlaced || bFar4m;
		bPlaced = true;
		ShownPos = Location;
		ShownVel = FVector::ZeroVector;
		ShownYaw = YawDeg;
		LastYawTarget = YawDeg;
		bYawCatchUp = false;
		ShownPitch = PitchDeg;
		ShownRoll = RollDeg;
		YawVel = PitchVel = RollVel = 0.f;
		bTurnStep = false;
		GroundHeld = (float)Location.Z;
		GroundHeldFor = 0.f;
		if (bFresh)
		{
			GaitSpeed = Speed;      // a body shown anew: the life's speed till its own is known
			GaitVel = 0.f;
		}
		SetActorLocationAndRotation(Location, FRotator(PitchDeg, YawDeg, RollDeg));
		return;
	}
	// near, its life steps it every frame with turns and speeds of its own easing: only the height (the ground under it
	// read anew each step) and the lie on the slope are eased, and a touch of the place; far off all of it
	FVector2D Flat(ShownPos.X, ShownPos.Y), FlatVel(ShownVel.X, ShownVel.Y);
	Flat = LyudMotion::Damp(Flat, FVector2D(Location.X, Location.Y), FlatVel, bFar ? 0.3f : 0.04f, Dt);
	float Z = (float)ShownPos.Z, ZVel = (float)ShownVel.Z;
	// standing still, a jump of its ground (the probe under a body standing on a stair's edge flips between the two
	// steps from frame to frame: it shook) is taken once it has held for 0.15 s; a flip back cancels it. Moving, up a
	// tree, leaping or on the lap: at once, as before
	float ZWant = (float)Location.Z;
	const bool bStill = GaitSpeed < 15.f && !IsMovingActivity(Act) && Act != EAnimalActivity::Climb && Act != EAnimalActivity::Perch
		&& Act != EAnimalActivity::Pounce && Act != EAnimalActivity::Lap;
	if (bStill && FMath::Abs(ZWant - GroundHeld) > 3.f)
	{
		GroundHeldFor += Dt;
		if (GroundHeldFor < 0.15f)
		{
			ZWant = GroundHeld;
		}
		else
		{
			GroundHeld = ZWant;
			GroundHeldFor = 0.f;
		}
	}
	else
	{
		GroundHeld = ZWant;
		GroundHeldFor = 0.f;
	}
	Z = LyudMotion::Damp(Z, ZWant, ZVel, bFar ? 0.3f : 0.08f, Dt);
	ShownPos = FVector(Flat.X, Flat.Y, Z);
	ShownVel = FVector(FlatVel.X, FlatVel.Y, ZVel);
	// a jump in its life's yaw while it is (nearly) standing (Arrive laying it down to face out from a wall, a turn set
	// outright) is turned round in a third of a second, stepping on the spot, instead of the near spring's 0.05 s snap;
	// its own eased turns (at most 5 rad/s, under 30 degrees a frame even at 10 fps) are followed closely as before
	if (FMath::Abs(FRotator::NormalizeAxis(YawDeg - LastYawTarget)) > 40.f && Speed < 60.f)
	{
		bYawCatchUp = true;
	}
	LastYawTarget = YawDeg;
	if (bYawCatchUp && (FMath::Abs(FRotator::NormalizeAxis(YawDeg - ShownYaw)) < 2.f || Speed >= 60.f))
	{
		bYawCatchUp = false;
	}
	const float YawTime = bFar ? 0.3f : (bYawCatchUp ? 0.3f : 0.05f);
	ShownYaw = FRotator::NormalizeAxis(LyudMotion::DampAngle(ShownYaw, YawDeg, YawVel, YawTime, Dt));
	bTurnStep = FMath::Abs(YawVel) > (bTurnStep ? 25.f : 60.f);
	ShownPitch = LyudMotion::Damp(ShownPitch, PitchDeg, PitchVel, 0.22f, Dt);
	ShownRoll = LyudMotion::Damp(ShownRoll, RollDeg, RollVel, 0.22f, Dt);
	// the gait's speed: the ground covered, plus a turn on the spot as the steps of the legs round the middle (a cat
	// turning round on the spot steps round instead of skating in Idle), eased so a step of its life is not a stutter
	const float Arm = (IsCat() ? 12.f : 22.f) * FMath::Max(Size, 0.3f);
	const float Covered = (float)FlatVel.Size() + FMath::Abs(YawVel) * (UE_PI / 180.f) * Arm;
	GaitSpeed = FMath::Max(0.f, LyudMotion::Damp(GaitSpeed, Covered, GaitVel, 0.12f, Dt));
	if (ShakeT >= 0.f)
	{
		// shaking itself dry: the body rolls to and fro about its middle (not its feet) at ~4.5 Hz, swelling and dying
		// away over the 0.8 s; the rest of its place goes on as it was
		constexpr float ShakeLen = 0.8f;
		ShakeT += Dt;
		if (ShakeT >= ShakeLen)
		{
			ShakeT = -1.f;
		}
		else
		{
			const float Env = FMath::Sin(UE_PI * ShakeT / ShakeLen);
			const float Wobble = 16.f * Env * FMath::Sin(UE_TWO_PI * 4.5f * ShakeT);
			const FRotator Shown(ShownPitch, ShownYaw, ShownRoll), Shaken(ShownPitch, ShownYaw, ShownRoll + Wobble);
			const FVector Mid(0.0, 0.0, 30.0 * FMath::Max(Size, 0.3f));
			SetActorLocationAndRotation(ShownPos + Shown.RotateVector(Mid) - Shaken.RotateVector(Mid), Shaken);
			return;
		}
	}
	SetActorLocationAndRotation(ShownPos, FRotator(ShownPitch, ShownYaw, ShownRoll));
}

void AAnimalActor::SetWet(bool bInWater)
{
	if (!LyudMotion::Smooth())
	{
		ShakeT = -1.f;      // (lyud.Anim.Smooth 0: as it was, no shake)
	}
	else if (bWet && !bInWater && !IsCat())
	{
		ShakeT = 0.f;
	}
	bWet = bInWater;
}

void AAnimalActor::ResetMotion()
{
	bPlaced = false;
	PlayingClip = NAME_None;
	PendingClip = NAME_None;
	MomentClip = NAME_None;
	bTurnStep = false;
	GroundHeldFor = 0.f;
	bPounceDone = false;
	bLookActive = false;
	LookWeight = 0.f;
	LookShownVel = FVector::ZeroVector;
	JawPulse = JawHold = 0.f;
	JawTrain = 0;
	Pant = 0.f;
	LidRest = 0.f;
	BlinkT = -1.f;
	bBlinkAgain = false;
	bBasking = false;
	bWet = false;
	ShakeT = -1.f;
	if (UAnimalAnimInstance* A = Anim())
	{
		A->Layers.Reset();
		A->Over = FAnimalOverlay();
	}
}

void AAnimalActor::SetLookTarget(FVector WorldPoint, bool bActive)
{
	bLookActive = bActive;
	LookWorld = WorldPoint;
}

void AAnimalActor::SetMood(float InExcite, float InFear, float InFriendly)
{
	Excite = InExcite;
	Fear = InFear;
	Friendly = InFriendly;
}

void AAnimalActor::Vocalize(FName Sound)
{
	// the mouth opens for the call (a bark is short and wide, a meow longer, a hiss held)
	if (Sound == TEXT("Bark"))
	{
		JawPulse = 1.f;
		JawHold = 0.12f;
	}
	else if (Sound == TEXT("BarkHappy"))
	{
		// the glad call is two or three quick barks (audio dog_bark_happy): the mouth snaps open with each
		JawPulse = 1.f;
		JawHold = 0.1f;
		JawTrain = 2;
		JawTrainTimer = 0.32f;
	}
	else if (Sound == TEXT("Meow") || Sound == TEXT("Whine"))
	{
		JawPulse = 0.55f;
		JawHold = 0.45f;
	}
	else if (Sound == TEXT("Hiss") || Sound == TEXT("Growl"))
	{
		JawPulse = Sound == TEXT("Hiss") ? 0.9f : 0.25f;
		JawHold = 1.2f;
	}
}

void AAnimalActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UAnimalAnimInstance* A = Anim();
	if (!A)
	{
		return;
	}
	if (!Body->WasRecentlyRendered(0.25f))
	{
		// off screen its pose does not tick (OnlyTickPoseWhenRendered), so a change of clip made meanwhile would fade in
		// only when it comes into view (a cat seen walking off while still half curled from its sleep): unseen, the fades
		// are done at once
		for (FAnimalClipLayer& L : A->Layers)
		{
			L.Weight = L.Target;
		}
	}
	if (Act == EAnimalActivity::Pounce && A->LeadProgress() >= 1.f)
	{
		SetActivity(EAnimalActivity::Groom);
		bPounceDone = true;
	}
	// a transition played out: on into the loop it leads to, from its first frame (the transition ends on it); unseen
	// (its pose does not tick, the transition would wait to be looked at) at once
	if (!PendingClip.IsNone() && (A->LeadProgress() >= 1.f || !Body->WasRecentlyRendered(0.25f)))
	{
		const FName Next = PendingClip;
		PendingClip = NAME_None;
		if (UAnimSequence* Seq = Clip(Next))
		{
			A->Play(Next, Seq, 1.f, true, PendingBlend, true);
			PlayingClip = Next;
		}
	}
	FAnimalOverlay& O = A->Over;
	// the head: it eases onto the target and off it. The point it looks at follows a new target through a spring (the
	// head turned from one thing to the next instead of snapping across at once), and a target going round behind it is
	// let go: the neck's reach is clamped at 110 deg either side, so a target crossing straight behind threw the head
	// from one shoulder to the other in a frame
	if (!LyudMotion::Smooth() || LookWeight <= 1e-3f || DeltaSeconds <= 0.f)
	{
		LookShown = LookWorld;
		LookShownVel = FVector::ZeroVector;
	}
	else
	{
		LookShown = LyudMotion::Damp(LookShown, LookWorld, LookShownVel, 0.12f, DeltaSeconds);
	}
	const FVector LookLocal = Body->GetComponentTransform().InverseTransformPosition(LookShown);
	const float LookYaw = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2((float)LookLocal.Y, (float)LookLocal.X)));
	// (lyud.Anim.Smooth 0: never let go, as it was)
	const float Reach = LyudMotion::Smooth() ? 1.f - FMath::Clamp((LookYaw - 115.f) / 35.f, 0.f, 1.f) : 1.f;
	// (the head laid down (ChinRest) or resting against him (Nestle): only the eyes and a little of the head follow, or
	// the look lifted the chin off the paws)
	const bool bHeadResting = PlayingClip == ClipNames().ChinRest || PlayingClip == ClipNames().Nestle;
	LookWeight = FMath::FInterpTo(LookWeight, bLookActive ? Reach * (bHeadResting ? 0.3f : 1.f) : 0.f, DeltaSeconds, 4.f);
	O.LookWeight = LookWeight;
	if (LookWeight > 1e-3f)
	{
		O.Look = LookLocal;
	}
	TickEyes(DeltaSeconds);
	TickLids(DeltaSeconds);
	// the mouth
	if (JawTrain > 0 && (JawTrainTimer -= DeltaSeconds) <= 0.f)
	{
		JawPulse = 0.9f + 0.1f * Rng.FRand();
		JawHold = 0.1f;
		JawTrainTimer = 0.28f + 0.1f * Rng.FRand();
		JawTrain--;
	}
	if (JawHold > 0.f)
	{
		JawHold -= DeltaSeconds;
	}
	else
	{
		JawPulse = FMath::FInterpTo(JawPulse, 0.f, DeltaSeconds, 10.f);
	}
	O.Jaw = JawPulse + (Act == EAnimalActivity::Hiss ? 0.6f : 0.f);
	// a dog pants after a run (and in play), a cat doesn't
	const bool bExerting = Act == EAnimalActivity::Run || Act == EAnimalActivity::Chase || Act == EAnimalActivity::Play || Act == EAnimalActivity::Flee;
	Pant = FMath::FInterpTo(Pant, (!IsCat() && (bExerting || (Excite > 0.5f && Act != EAnimalActivity::Sleep))) ? 1.f : 0.f, DeltaSeconds, bExerting ? 1.f : 0.08f);
	O.Pant = Pant * 0.8f;
	// the tail: a dog wags when friendly and excited (fast and wide in play, slow and low when calm); a cat's lashes when
	// it's worked up and flicks when it watches
	float Amp, Hz;
	if (IsCat())
	{
		Amp = Excite * 9.f + (Act == EAnimalActivity::Watch || Act == EAnimalActivity::Crouch ? 3.f : 0.f);
		Hz = 0.6f + Excite * 1.2f;
	}
	else
	{
		const bool bWag = Act != EAnimalActivity::Sleep && Act != EAnimalActivity::Flee;
		Amp = bWag ? (Friendly * 4.f + Excite * 10.f) * (1.f - Fear) : 0.f;
		Hz = 1.2f + Excite * 2.6f;
	}
	WagPhase = FMath::Fmod(WagPhase + DeltaSeconds * Hz * UE_TWO_PI, UE_TWO_PI);     // kept small: no float steps after hours
	O.WagDeg = FMath::FInterpTo(O.WagDeg, Amp, DeltaSeconds, 3.f);
	O.WagPhase = WagPhase;
	O.EarsBackDeg = FMath::FInterpTo(O.EarsBackDeg, Fear * 55.f - (Act == EAnimalActivity::Watch ? 8.f : 0.f), DeltaSeconds, 5.f);
	// (The gait is not picked again here: UpdateClip reads only the activity, the speed and the size, and SetActivity,
	// the one way they change, picks it the moment they do. Asked again each tick it found the same clip at the same rate.)
}

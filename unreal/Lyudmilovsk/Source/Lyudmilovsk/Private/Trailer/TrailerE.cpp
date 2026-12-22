// Trailer, shooting unit E (the river and Nao, friends, the flight with a flock, the Moon). Nothing here runs until one of
// its commands is typed; the game itself is unchanged.
//
//   lyud.Trailer.E.Person <tag> <SK asset|short name> <clip|none> <x> <y> <z|topi|trace> <facing yaw> [scale] [rate] [start s]
//                                              a person's body (real eyes, breathing) standing anywhere, at any distance
//   lyud.Trailer.E.PersonDo <tag> clip <name> [rate] | chatter <0|1> | look <x y z> | nolook
//   lyud.Trailer.E.PersonOff <tag|all>
//   lyud.Trailer.E.River <half width m> [lift m] | off      a wider ribbon of the river Ural's light over the plain
//   lyud.Trailer.E.Planet <diameter deg|0> [spin deg] [spin deg/s] [tilt deg] [air 0|1] [elevation deg] [yaw deg] | off    the planet over Europa
//   lyud.Trailer.E.Murmur <x> <y> <z sea> <birds> [half x m] [half y m] [yaw] [clock h] [gather] [min px] [altitude m] | off
//                                              a big murmuration of starlings over the sea (the old AStarlingMurmuration)
//   lyud.Trailer.E.PlanetTex <albedo png|-> [clouds png|-] | off     the planet's surface and clouds from files
//   lyud.Trailer.E.Light <tag> <x> <y> <z> <radius> <cd> [r g b] | off <tag|all>
//   lyud.Trailer.E.Path clear | add <x> <y> <z> [speed m/s]  the flight's way (cm), a smooth curve through the points
//   lyud.Trailer.E.Lead <Species> [hero body 0|1]
//   lyud.Trailer.E.Flock <n> <Species[,Species...]> [spread] [seed]
//   lyud.Trailer.E.View chase <back> <up> <side> [fov] [ahead] [roll share] [lag s] | fp [fov] [roll share] [eye up] | off
//   lyud.Trailer.E.Fly <t0 s> | off | report                starts (or jumps to) the flight at t0 seconds; off removes the birds

#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Birds/BirdActor.h"
#include "Birds/BirdSpecies.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/StrongObjectPtr.h"
#include "Europa/LyudEuropa.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "People/LyudBodyAnim.h"
#include "ProceduralMeshComponent.h"
#include "Sea/LyudSea.h"
#include "StarlingMurmuration.h"
#include "Topi/LyudTopi.h"
#include "../Topi/TopiModel.h"

namespace LyudTrailerE
{
	double NumE(const TArray<FString>& Args, int32 I, double Def)
	{
		return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : Def;
	}

	void TickE(UWorld* World, ELevelTick, float Dt);
	FDelegateHandle GTickHandle;
	void NeedTick()
	{
		if (!GTickHandle.IsValid())
		{
			GTickHandle = FWorldDelegates::OnWorldPostActorTick.AddStatic(&TickE);
		}
	}

	// ---- people ---------------------------------------------------------------------------------------------------
	TMap<FName, TWeakObjectPtr<ASkeletalMeshActor>> GPeople;

	ULyudBodyAnimInstance* BodyOf(ASkeletalMeshActor* A)
	{
		return A ? Cast<ULyudBodyAnimInstance>(A->GetSkeletalMeshComponent()->GetAnimInstance()) : nullptr;
	}

	UAnimSequence* HumanClip(const FString& Name)
	{
		if (Name.IsEmpty() || Name == TEXT("none"))
		{
			return nullptr;
		}
		FString Path = Name;
		if (!Path.Contains(TEXT("/")))
		{
			const FString Asset = Name.StartsWith(TEXT("A_")) ? Name : TEXT("A_Human_") + Name;
			Path = FString::Printf(TEXT("/Game/Characters/Humans/Anims/%s.%s"), *Asset, *Asset);
		}
		return LoadObject<UAnimSequence>(nullptr, *Path);
	}

	FAutoConsoleCommandWithWorldAndArgs GEPerson(TEXT("lyud.Trailer.E.Person"),
		TEXT("lyud.Trailer.E.Person <tag> <SK asset|short name like Nao> <clip like StandIdle|none> <x> <y> <z|topi|trace> <facing yaw> [scale] [rate] [start s]: a person's body there (cm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 7)
			{
				return;
			}
			const FName Tag(*Args[0]);
			FString Path = Args[1];
			if (!Path.Contains(TEXT("/")))
			{
				Path = FString::Printf(TEXT("/Game/Characters/Humans/%s/SK_%s.SK_%s"), *Args[1], *Args[1], *Args[1]);
			}
			USkeletalMesh* SK = LoadObject<USkeletalMesh>(nullptr, *Path);
			if (!SK)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER E person %s: no skeletal mesh %s"), *Args[0], *Path);
				return;
			}
			FVector At(NumE(Args, 3, 0), NumE(Args, 4, 0), NumE(Args, 5, 0));
			if (Args[5] == TEXT("topi"))
			{
				if (const ALyudTopi* Topi = ALyudTopi::Get(World))
				{
					At.Z = Topi->SandZ(At);
				}
			}
			else if (Args[5] == TEXT("trace"))
			{
				FHitResult Hit;
				if (World->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, 200000.0), FVector(At.X, At.Y, -200000.0), ECC_Visibility))
				{
					At.Z = Hit.ImpactPoint.Z;
				}
			}
			if (TWeakObjectPtr<ASkeletalMeshActor>* Old = GPeople.Find(Tag))
			{
				if (Old->IsValid())
				{
					(*Old)->Destroy();
				}
			}
			// the people's meshes face +Y
			const FRotator Rot(0.0, NumE(Args, 6, 0) - 90.0, 0.0);
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ASkeletalMeshActor* A = World->SpawnActor<ASkeletalMeshActor>(At, Rot, P);
			if (!A)
			{
				return;
			}
			USkeletalMeshComponent* Mesh = A->GetSkeletalMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetSkeletalMesh(SK);
			Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			Mesh->SetAnimInstanceClass(ULyudBodyAnimInstance::StaticClass());
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->LightingChannels.bChannel0 = true;
			Mesh->LightingChannels.bChannel1 = true;
			Mesh->bCastDynamicShadow = true;
			Mesh->bNeverDistanceCull = true;
			Mesh->SetCullDistance(0.f);
			Mesh->MarkRenderStateDirty();
			A->SetActorScale3D(FVector(NumE(Args, 7, 1.0)));
			if (ULyudBodyAnimInstance* Body = BodyOf(A))
			{
				if (UAnimSequence* Clip = HumanClip(Args[2]))
				{
					Body->PlayClip(Clip, true, float(NumE(Args, 8, 1.0)), 0.f, float(NumE(Args, 9, 0.0)));
				}
				Body->SetOnFeet(true);
			}
			GPeople.Add(Tag, A);
			UE_LOG(LogTemp, Display, TEXT("TRAILER E person %s %s at %s"), *Args[0], *SK->GetName(), *At.ToString());
		}));

	FAutoConsoleCommandWithWorldAndArgs GEPersonDo(TEXT("lyud.Trailer.E.PersonDo"),
		TEXT("lyud.Trailer.E.PersonDo <tag> clip <name> [rate] | chatter <0|1> | look <x y z> | nolook"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() < 2)
			{
				return;
			}
			TWeakObjectPtr<ASkeletalMeshActor>* Found = GPeople.Find(FName(*Args[0]));
			ULyudBodyAnimInstance* Body = Found ? BodyOf(Found->Get()) : nullptr;
			if (!Body)
			{
				return;
			}
			if (Args[1] == TEXT("clip") && Args.Num() > 2)
			{
				if (UAnimSequence* Clip = HumanClip(Args[2]))
				{
					Body->PlayClip(Clip, true, float(NumE(Args, 3, 1.0)), 0.35f);
				}
			}
			else if (Args[1] == TEXT("chatter"))
			{
				Body->SetChatter(NumE(Args, 2, 1.0) != 0.0);
			}
			else if (Args[1] == TEXT("look") && Args.Num() > 4)
			{
				Body->SetLookCandidate(FVector(NumE(Args, 2, 0), NumE(Args, 3, 0), NumE(Args, 4, 0)), true);
				Body->HoldLookCandidate(3600.f);
			}
			else if (Args[1] == TEXT("nolook"))
			{
				Body->ClearLookCandidate();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GEPersonOff(TEXT("lyud.Trailer.E.PersonOff"),
		TEXT("lyud.Trailer.E.PersonOff <tag|all>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const bool bAll = Args.Num() < 1 || Args[0] == TEXT("all");
			for (auto It = GPeople.CreateIterator(); It; ++It)
			{
				if (bAll || It.Key() == FName(*Args[0]))
				{
					if (It.Value().IsValid())
					{
						It.Value()->Destroy();
					}
					It.RemoveCurrent();
				}
			}
		}));

	// ---- the river, wider -----------------------------------------------------------------------------------------
	TWeakObjectPtr<UProceduralMeshComponent> GWideRiver;

	void RiverOff()
	{
		if (GWideRiver.IsValid())
		{
			GWideRiver->DestroyComponent();
		}
		GWideRiver.Reset();
	}

	FAutoConsoleCommandWithWorldAndArgs GERiver(TEXT("lyud.Trailer.E.River"),
		TEXT("lyud.Trailer.E.River <half width m> [lift m over the river's level] | off: a wider ribbon of the river's light (the river's own material)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			RiverOff();
			ALyudTopi* Topi = World ? ALyudTopi::Get(World) : nullptr;
			if (!Topi || Args.Num() < 1 || Args[0] == TEXT("off") || !Topi->River)
			{
				UE_LOG(LogTemp, Display, TEXT("TRAILER E river off%s"), Topi && !Topi->River ? TEXT(" (the river is not built yet)") : TEXT(""));
				return;
			}
			const double Half = FMath::Max(NumE(Args, 0, 60.0), 1.0);
			const double Lift = NumE(Args, 1, 1.2);
			const double Reach = 7000.0, Step = 16.0;
			const int32 Steps = int32(2.0 * Reach / Step);
			const int32 Across = 9;
			const LyudTopi::FVec2 Mid0 = LyudTopi::FModel::RiverPoint(0.0);
			const FVector Origin = Topi->ToWorld(Mid0.X, Mid0.Y, LyudTopi::RiverZ + Lift);
			TArray<FVector> V;
			TArray<int32> T;
			TArray<FVector> N;
			TArray<FVector2D> UV;
			TArray<FLinearColor> C;
			for (int32 S = 0; S <= Steps; ++S)
			{
				const double Down = Reach - S * Step;
				const LyudTopi::FVec2 Mid = LyudTopi::FModel::RiverPoint(Down);
				const LyudTopi::FVec2 D = LyudTopi::FModel::RiverDirection(Down);
				const FVector2D Side(-D.Y, D.X);
				const float K = FMath::SmoothStep(0.f, 1.f, float(S) / 60.f) * (1.f - FMath::SmoothStep(0.f, 1.f, float(S - Steps + 60) / 60.f));
				for (int32 A = 0; A < Across; ++A)
				{
					const double W = -1.0 + 2.0 * A / (Across - 1);
					// thinner light toward the edges, so the new shore is soft
					const float Edge = 1.f - FMath::Pow(FMath::Abs(float(W)), 3.f);
					V.Add(Topi->ToWorld(Mid.X + Side.X * W * Half, Mid.Y + Side.Y * W * Half, LyudTopi::RiverZ + Lift) - Origin);
					N.Add(FVector::UpVector);
					UV.Add(FVector2D(-Down, W));
					C.Add(FLinearColor(0.f, 0.f, 0.f, K * Edge));
				}
			}
			for (int32 S = 0; S < Steps; ++S)
			{
				for (int32 A = 0; A + 1 < Across; ++A)
				{
					const int32 I0 = S * Across + A, I1 = I0 + 1, I2 = I0 + Across, I3 = I2 + 1;
					T.Append({ I0, I1, I2, I1, I3, I2 });
				}
			}
			UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Topi, TEXT("TrailerWideRiver"), RF_Transient);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetupAttachment(Topi->GetRootComponent());
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
			Mesh->bAffectDistanceFieldLighting = false;
			Mesh->bVisibleInRayTracing = false;
			Mesh->SetBoundsScale(1.5f);
			Mesh->RegisterComponent();
			Mesh->SetWorldLocation(Origin);
			Mesh->SetMaterial(0, Topi->River->GetMaterial(0));
			Mesh->TranslucencySortPriority = 2;
			Mesh->CreateMeshSection_LinearColor(0, V, T, N, UV, C, TArray<FProcMeshTangent>(), false, false);
			GWideRiver = Mesh;
			UE_LOG(LogTemp, Display, TEXT("TRAILER E river half %.0f m lift %.1f m"), Half, Lift);
		}));

	// ---- the planet over Europa -----------------------------------------------------------------------------------
	struct FPlanetE
	{
		bool bOn = false;
		float Diameter = 0.f, Spin0 = 0.f, SpinRate = 0.f, Tilt = 0.f, T = 0.f, HomeDiameter = 26.f;
		bool bAir = true;
		bool bMoved = false;
		float Elev = 0.f, Yaw = 0.f;
	} GPlanet;

	FAutoConsoleCommandWithWorldAndArgs GEPlanet(TEXT("lyud.Trailer.E.Planet"),
		TEXT("lyud.Trailer.E.Planet <diameter deg|0 = its own> [spin deg] [spin deg/s] [tilt deg] [air 0|1] [elevation deg] [yaw deg] | off: the planet seen from Europa, turned about its pole and tipped toward us; with an elevation it hangs there in the sky instead."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudEuropaSubsystem* Eu = World ? ULyudEuropaSubsystem::Get(World) : nullptr;
			ALyudEuropaSite* Site = Eu ? Eu->GetSite() : nullptr;
			if (Args.Num() < 1 || Args[0] == TEXT("off"))
			{
				if (GPlanet.bOn && Site)
				{
					Site->PlanetDiameterDeg = GPlanet.HomeDiameter;
					if (Site->PlanetAir)
					{
						Site->PlanetAir->SetVisibility(true);
					}
				}
				GPlanet.bOn = false;
				return;
			}
			if (!GPlanet.bOn && Site)
			{
				GPlanet.HomeDiameter = Site->PlanetDiameterDeg;
			}
			GPlanet.bOn = true;
			GPlanet.Diameter = float(NumE(Args, 0, 0.0));
			GPlanet.Spin0 = float(NumE(Args, 1, 0.0));
			GPlanet.SpinRate = float(NumE(Args, 2, 0.0));
			GPlanet.Tilt = float(NumE(Args, 3, 0.0));
			GPlanet.bAir = NumE(Args, 4, 1.0) != 0.0;
			GPlanet.bMoved = Args.Num() > 6;
			GPlanet.Elev = float(NumE(Args, 5, 35.0));
			GPlanet.Yaw = float(NumE(Args, 6, 0.0));
			GPlanet.T = 0.f;
			NeedTick();
		}));

	void TickPlanet(UWorld* World, float Dt)
	{
		if (!GPlanet.bOn)
		{
			return;
		}
		ULyudEuropaSubsystem* Eu = ULyudEuropaSubsystem::Get(World);
		ALyudEuropaSite* Site = Eu ? Eu->GetSite() : nullptr;
		if (!Site || !Site->Planet)
		{
			return;
		}
		GPlanet.T += Dt;
		Site->PlanetDiameterDeg = GPlanet.Diameter > 0.f ? GPlanet.Diameter : GPlanet.HomeDiameter;
		const FQuat Q = Site->GetSky().PlanetTurn;
		const FVector Pole = Q.GetAxisZ();
		const FQuat Spin(Pole, FMath::DegreesToRadians(GPlanet.Spin0 + GPlanet.SpinRate * GPlanet.T));
		const FVector Across = FVector::CrossProduct(Site->PlanetDir, Pole).GetSafeNormal();
		const FQuat Tilt = Across.IsNearlyZero() ? FQuat::Identity : FQuat(Across, FMath::DegreesToRadians(GPlanet.Tilt));
		FQuat Move = FQuat::Identity;
		if (GPlanet.bMoved)
		{
			const FVector Dir = FRotator(GPlanet.Elev, GPlanet.Yaw, 0.f).Vector();
			Move = FQuat::FindBetweenNormals(Site->GetSky().Planet.GetSafeNormal(), Dir);
			Site->Place(Dir, Site->PlanetDistance, Site->PlanetDiameterDeg);
		}
		const FQuat R = (Move * Tilt * Spin * Q).GetNormalized();
		Site->Planet->SetWorldRotation(R);
		if (Site->PlanetAir)
		{
			Site->PlanetAir->SetWorldRotation(R);
			if (!GPlanet.bAir && Site->PlanetAir->IsVisible())
			{
				Site->PlanetAir->SetVisibility(false);
			}
		}
	}

	// ---- the planet's pictures and loose lights ---------------------------------------------------------------------
	TStrongObjectPtr<UTexture2D> GPlanetAlbedo, GPlanetClouds;

	FAutoConsoleCommandWithWorldAndArgs GEPlanetTex(TEXT("lyud.Trailer.E.PlanetTex"),
		TEXT("lyud.Trailer.E.PlanetTex <albedo png|-> [clouds png|-] | off: the planet over Europa takes its surface and clouds from these files (equirectangular, as T_EU_planet_C / T_EU_clouds)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULyudEuropaSubsystem* Eu = World ? ULyudEuropaSubsystem::Get(World) : nullptr;
			ALyudEuropaSite* Site = Eu ? Eu->GetSite() : nullptr;
			UMaterialInstanceDynamic* MID = Site && Site->Planet ? Cast<UMaterialInstanceDynamic>(Site->Planet->GetMaterial(0)) : nullptr;
			if (!MID || Args.Num() < 1)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER E planettex: no planet here"));
				return;
			}
			if (Args[0] == TEXT("off"))
			{
				MID->ClearParameterValues();
				GPlanetAlbedo.Reset();
				GPlanetClouds.Reset();
				return;
			}
			if (Args[0] != TEXT("-"))
			{
				if (UTexture2D* T = FImageUtils::ImportFileAsTexture2D(Args[0]))
				{
					T->SRGB = true;
					T->AddressX = TA_Wrap;
					T->UpdateResource();
					GPlanetAlbedo.Reset(T);
					MID->SetTextureParameterValue(TEXT("Albedo"), T);
				}
			}
			if (Args.Num() > 1 && Args[1] != TEXT("-"))
			{
				if (UTexture2D* T = FImageUtils::ImportFileAsTexture2D(Args[1]))
				{
					T->SRGB = false;
					T->AddressX = TA_Wrap;
					T->UpdateResource();
					GPlanetClouds.Reset(T);
					MID->SetTextureParameterValue(TEXT("Clouds"), T);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER E planettex albedo %d clouds %d"), GPlanetAlbedo.IsValid() ? 1 : 0, GPlanetClouds.IsValid() ? 1 : 0);
		}));

	TMap<FString, TWeakObjectPtr<APointLight>> GLights;

	FAutoConsoleCommandWithWorldAndArgs GELight(TEXT("lyud.Trailer.E.Light"),
		TEXT("lyud.Trailer.E.Light <tag> <x> <y> <z> <radius cm> <intensity cd> [r g b] | off <tag|all>: a shadowless point light (cm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 2)
			{
				return;
			}
			if (Args[0] == TEXT("off"))
			{
				for (auto It = GLights.CreateIterator(); It; ++It)
				{
					if (Args[1] == TEXT("all") || It.Key() == Args[1])
					{
						if (It.Value().IsValid())
						{
							It.Value()->Destroy();
						}
						It.RemoveCurrent();
					}
				}
				return;
			}
			if (Args.Num() < 6)
			{
				return;
			}
			const FVector At(NumE(Args, 1, 0), NumE(Args, 2, 0), NumE(Args, 3, 0));
			APointLight* L = GLights.FindRef(Args[0]).Get();
			if (!L)
			{
				FActorSpawnParameters P;
				P.ObjectFlags |= RF_Transient;
				L = World->SpawnActor<APointLight>(APointLight::StaticClass(), FTransform(At), P);
				GLights.Add(Args[0], L);
			}
			UPointLightComponent* C = L ? Cast<UPointLightComponent>(L->GetLightComponent()) : nullptr;
			if (!C)
			{
				return;
			}
			C->SetMobility(EComponentMobility::Movable);
			L->SetActorLocation(At);
			C->SetIntensityUnits(ELightUnits::Candelas);
			C->SetAttenuationRadius(float(NumE(Args, 4, 3000.0)));
			C->SetIntensity(float(NumE(Args, 5, 100.0)));
			C->SetLightColor(FLinearColor(float(NumE(Args, 6, 0.3)), float(NumE(Args, 7, 1.0)), float(NumE(Args, 8, 0.9))));
			C->SetCastShadows(false);
			C->SetSourceRadius(200.f);
			C->SetLightingChannels(true, true, false);
		}));

	// ---- a big murmuration ----------------------------------------------------------------------------------------
	TWeakObjectPtr<AStarlingMurmuration> GMurmur;

	FAutoConsoleCommandWithWorldAndArgs GEMurmur(TEXT("lyud.Trailer.E.Murmur"),
		TEXT("lyud.Trailer.E.Murmur <x> <y> <z of the sea> <birds> [half x m 300] [half y m 180] [yaw] [clock h 16.9] [gather -1] [min px 2] [altitude m 60] [peregrine 0|1] | off: a murmuration over the sea (cm)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (GMurmur.IsValid())
			{
				GMurmur->Destroy();
			}
			GMurmur.Reset();
			if (!World || Args.Num() < 4 || Args[0] == TEXT("off"))
			{
				return;
			}
			IConsoleVariable* Legacy = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Starlings.Legacy"));
			const int32 Was = Legacy ? Legacy->GetInt() : 0;
			if (Legacy)
			{
				Legacy->Set(1, ECVF_SetByConsole);
			}
			FActorSpawnParameters P;
			P.bDeferConstruction = true;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FTransform Xf(FRotator(0.0, NumE(Args, 6, 0.0), 0.0), FVector(NumE(Args, 0, 0), NumE(Args, 1, 0), NumE(Args, 2, 0)));
			AStarlingMurmuration* M = World->SpawnActor<AStarlingMurmuration>(AStarlingMurmuration::StaticClass(), Xf, P);
			if (M)
			{
				M->BirdCount = FMath::Clamp(int32(NumE(Args, 3, 4000.0)), 1, 20000);
				M->AreaHalfSize = FVector2D(NumE(Args, 4, 300.0), NumE(Args, 5, 180.0));
				M->ClockOverride = float(NumE(Args, 7, 16.9));
				M->Params.Gather = float(NumE(Args, 8, -1.0));
				M->MinPixels = float(NumE(Args, 9, 2.0));
				M->Params.Altitude = float(NumE(Args, 10, 60.0));
				M->bPeregrine = NumE(Args, 11, 1.0) != 0.0;
				M->FinishSpawning(Xf);
				GMurmur = M;
				const float Warm = float(NumE(Args, 12, 0.0));
				if (Warm > 0.f)
				{
					M->DebugRun(FMath::Min(Warm, 600.f), -1.f, 0.f, 100000.f);      // the flocks find each other before the take
				}
				UE_LOG(LogTemp, Display, TEXT("TRAILER E murmuration of %d at %s"), M->BirdCount, *Xf.GetLocation().ToString());
			}
			if (Legacy)
			{
				Legacy->Set(Was, ECVF_SetByConsole);
			}
		}));

	// ---- the flight with a flock ----------------------------------------------------------------------------------
	struct FWay
	{
		FVector P = FVector::ZeroVector;
		float Speed = 14.f;   // m/s
	};

	struct FMate
	{
		TWeakObjectPtr<ABirdActor> Actor;
		// along the way (cm; + ahead of the lead), across it (+ right), up
		FVector Base = FVector::ZeroVector, Amp = FVector::ZeroVector, Freq = FVector::ZeroVector, Phase = FVector::ZeroVector;
		FVector Amp2 = FVector::ZeroVector, Freq2 = FVector::ZeroVector, Phase2 = FVector::ZeroVector;
		FVector Prev = FVector::ZeroVector;
		bool bHasPrev = false;
		float Yaw = 0.f, Pitch = 0.f, Roll = 0.f, YawRate = 0.f, Lift = 0.f;
	};

	struct FFlightE
	{
		TArray<FWay> Way;
		TArray<double> Len;        // cumulative length (cm) at every SubN-th of a span
		static constexpr int32 SubN = 32;
		bool bBuilt = false;

		FName LeadSpecies = TEXT("Starling");
		bool bLeadHero = true;
		int32 MateCount = 0;
		TArray<FName> MateSpecies;
		float Spread = 1.f;
		int32 Seed = 1;

		bool bFlying = false;
		double S = 0.0;            // cm along the way
		float T = 0.f;
		TWeakObjectPtr<ABirdActor> Lead;
		TArray<FMate> Mates;
		float LeadYaw = 0.f, LeadPitch = 0.f, LeadRoll = 0.f, LeadYawRate = 0.f, LeadFlap = 1.f;
		bool bLeadHas = false;
		float MinClear = 1e9f, MinClearT = 0.f;

		// view: 0 off, 1 chase, 2 first person
		int32 View = 0;
		float Back = 260.f, Up = 70.f, Side = 0.f, Fov = 70.f, Ahead = 300.f, RollShare = 0.3f, Lag = 0.5f, EyeUp = 1.5f;
		float CamYaw = 0.f;
		bool bCamHas = false, bFirstPersonSet = false;
		FVector EyeLocal = FVector::ZeroVector;
		bool bEyeHas = false;
		FVector CamAt = FVector(0, 0, -1e9);
	} GF;

	FVector Span(int32 I, double U, FVector* OutTangent = nullptr)
	{
		const int32 N = GF.Way.Num();
		const FVector& P0 = GF.Way[FMath::Clamp(I - 1, 0, N - 1)].P;
		const FVector& P1 = GF.Way[FMath::Clamp(I, 0, N - 1)].P;
		const FVector& P2 = GF.Way[FMath::Clamp(I + 1, 0, N - 1)].P;
		const FVector& P3 = GF.Way[FMath::Clamp(I + 2, 0, N - 1)].P;
		const FVector A = 2.0 * P1, B = P2 - P0, C = 2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3, D = -P0 + 3.0 * P1 - 3.0 * P2 + P3;
		if (OutTangent)
		{
			*OutTangent = 0.5 * (B + 2.0 * C * U + 3.0 * D * U * U);
		}
		return 0.5 * (A + B * U + C * U * U + D * U * U * U);
	}

	void BuildWay()
	{
		GF.Len.Reset();
		GF.bBuilt = GF.Way.Num() >= 2;
		if (!GF.bBuilt)
		{
			return;
		}
		double L = 0.0;
		FVector Prev = GF.Way[0].P;
		GF.Len.Add(0.0);
		for (int32 I = 0; I + 1 < GF.Way.Num(); I++)
		{
			for (int32 K = 1; K <= FFlightE::SubN; K++)
			{
				const FVector P = Span(I, double(K) / FFlightE::SubN);
				L += FVector::Dist(Prev, P);
				Prev = P;
				GF.Len.Add(L);
			}
		}
	}

	/** The point S cm along the way (before its start and past its end: straight on), its unit direction and the speed there. */
	FVector WayAt(double S, FVector& OutDir, float& OutSpeed)
	{
		const double Total = GF.Len.Last();
		const int32 Spans = GF.Way.Num() - 1;
		if (S <= 0.0)
		{
			FVector Tan;
			const FVector P = Span(0, 0.0, &Tan);
			OutDir = Tan.GetSafeNormal();
			OutSpeed = GF.Way[0].Speed;
			return P + OutDir * S;
		}
		if (S >= Total)
		{
			FVector Tan;
			const FVector P = Span(Spans - 1, 1.0, &Tan);
			OutDir = Tan.GetSafeNormal();
			OutSpeed = GF.Way.Last().Speed;
			return P + OutDir * (S - Total);
		}
		int32 Lo = 0, Hi = GF.Len.Num() - 1;
		while (Hi - Lo > 1)
		{
			const int32 Mid = (Lo + Hi) / 2;
			(GF.Len[Mid] <= S ? Lo : Hi) = Mid;
		}
		const double Cell = GF.Len[Hi] - GF.Len[Lo];
		const double F = (Lo + (Cell > 1e-6 ? (S - GF.Len[Lo]) / Cell : 0.0)) / FFlightE::SubN;   // spans from the start
		const int32 I = FMath::Clamp(int32(F), 0, Spans - 1);
		const double U = F - I;
		FVector Tan;
		const FVector P = Span(I, U, &Tan);
		OutDir = Tan.GetSafeNormal();
		OutSpeed = FMath::Lerp(GF.Way[I].Speed, GF.Way[I + 1].Speed, float(FMath::SmoothStep(0.0, 1.0, U)));
		return P;
	}

	ABirdActor* SpawnBird(UWorld* World, FName Species, bool bHero, int32 Seed, const FVector& At)
	{
		FActorSpawnParameters P;
		P.bDeferConstruction = true;
		P.ObjectFlags |= RF_Transient;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABirdActor* B = World->SpawnActor<ABirdActor>(ABirdActor::StaticClass(), FTransform(At), P);
		if (!B)
		{
			return nullptr;
		}
		B->Species = Species;
		B->InitialState = EBirdState::Fly;
		B->bHeroBody = bHero;
		B->Seed = Seed;
		B->FinishSpawning(FTransform(At));
		if (B->Body)
		{
			B->Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			B->Body->bNeverDistanceCull = true;
		}
		return B;
	}

	void FlightOff()
	{
		if (GF.Lead.IsValid())
		{
			GF.Lead->Destroy();
		}
		for (FMate& M : GF.Mates)
		{
			if (M.Actor.IsValid())
			{
				M.Actor->Destroy();
			}
		}
		GF.Lead.Reset();
		GF.Mates.Reset();
		GF.bFlying = false;
		GF.bFirstPersonSet = false;
	}

	void MakeBirds(UWorld* World)
	{
		FVector Dir;
		float Speed;
		const FVector At = WayAt(GF.S, Dir, Speed);
		if (!GF.Lead.IsValid())
		{
			GF.Lead = SpawnBird(World, GF.LeadSpecies, GF.bLeadHero && UBirdSpeciesLibrary::HasFirstPersonBody(GF.LeadSpecies), GF.Seed * 131 + 7, At);
			GF.bFirstPersonSet = false;
		}
		if (GF.Mates.Num() != GF.MateCount)
		{
			for (FMate& M : GF.Mates)
			{
				if (M.Actor.IsValid())
				{
					M.Actor->Destroy();
				}
			}
			GF.Mates.Reset();
			FRandomStream R(GF.Seed * 7919 + 13);
			const float K = GF.Spread;
			for (int32 I = 0; I < GF.MateCount; I++)
			{
				FMate M;
				// the first few close by on both sides and just ahead (they are the ones the lens sees), the rest all round
				const bool bNear = I < 6;
				const float SideSign = (I % 2) ? 1.f : -1.f;
				M.Base.X = (bNear ? R.FRandRange(-150.f, 420.f) : R.FRandRange(-1500.f, 1300.f)) * K;
				M.Base.Y = SideSign * (bNear ? R.FRandRange(110.f, 330.f) : R.FRandRange(150.f, 1000.f)) * K;
				M.Base.Z = (bNear ? R.FRandRange(-60.f, 110.f) : R.FRandRange(-260.f, 380.f)) * K;
				M.Amp = FVector(R.FRandRange(250.f, 650.f), R.FRandRange(120.f, bNear ? 380.f : 600.f), R.FRandRange(50.f, 170.f)) * K;
				M.Freq = FVector(2.f * PI / R.FRandRange(9.f, 17.f), 2.f * PI / R.FRandRange(6.f, 13.f), 2.f * PI / R.FRandRange(4.f, 9.f));
				M.Phase = FVector(R.FRandRange(0.f, 6.283f), R.FRandRange(0.f, 6.283f), R.FRandRange(0.f, 6.283f));
				M.Amp2 = FVector(R.FRandRange(15.f, 45.f), R.FRandRange(15.f, 40.f), R.FRandRange(10.f, 30.f));
				M.Freq2 = FVector(2.f * PI / R.FRandRange(1.6f, 3.2f), 2.f * PI / R.FRandRange(1.4f, 3.f), 2.f * PI / R.FRandRange(1.2f, 2.6f));
				M.Phase2 = FVector(R.FRandRange(0.f, 6.283f), R.FRandRange(0.f, 6.283f), R.FRandRange(0.f, 6.283f));
				const FName Sp = GF.MateSpecies.Num() ? GF.MateSpecies[I % GF.MateSpecies.Num()] : GF.LeadSpecies;
				M.Actor = SpawnBird(World, Sp, false, GF.Seed * 977 + I * 31 + 1, At);
				GF.Mates.Add(M);
			}
		}
	}

	/** How far the ground, a roof, a crown or the water is under a point (cm; big when nothing is found). */
	float ClearUnder(UWorld* World, const FVector& P)
	{
		FHitResult Hit;
		float Top = -1e9f;
		if (World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 1500.0), P - FVector(0, 0, 20000.0), ECC_Visibility))
		{
			Top = float(Hit.ImpactPoint.Z);
		}
		if (const ALyudSea* Sea = ALyudSea::Get(World))
		{
			Top = FMath::Max(Top, Sea->SurfaceZ(P));
		}
		return float(P.Z) - Top;
	}

	void TickFlight(UWorld* World, float Dt)
	{
		if (!GF.bFlying || !GF.bBuilt || Dt <= 0.f)
		{
			return;
		}
		ABirdActor* Lead = GF.Lead.Get();
		if (!Lead)
		{
			return;
		}
		FVector Dir;
		float Speed = 14.f;
		WayAt(GF.S, Dir, Speed);
		GF.S += Speed * 100.0 * Dt;
		GF.T += Dt;
		const FVector At = WayAt(GF.S, Dir, Speed);
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.0, 1.0)));
		if (!GF.bLeadHas)
		{
			GF.bLeadHas = true;
			GF.LeadYaw = Yaw;
			GF.LeadYawRate = 0.f;
			GF.LeadRoll = 0.f;
		}
		const float Rate = FMath::FindDeltaAngleDegrees(GF.LeadYaw, Yaw) / Dt;
		GF.LeadYawRate += (Rate - GF.LeadYawRate) * (1.f - FMath::Exp(-Dt / 0.3f));
		GF.LeadYaw = Yaw;
		GF.LeadPitch = Pitch;
		const float Bank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(Speed * FMath::DegreesToRadians(GF.LeadYawRate) / 9.81f)) * 1.15f, -68.f, 68.f);
		GF.LeadRoll += (Bank - GF.LeadRoll) * (1.f - FMath::Exp(-Dt / 0.22f));
		Lead->SetActorLocationAndRotation(At, FRotator(Pitch, Yaw, GF.LeadRoll));
		Lead->SetVelocity(Dir * Speed * 100.0);
		// the lead's wings: rowing on the level and up, open on the way down, and a short glide now and then
		const bool bGlide = Pitch < -7.f || FMath::Fmod(GF.T + 2.1f, 6.3f) > 5.4f;
		GF.LeadFlap += ((bGlide ? 0.f : 1.f) - GF.LeadFlap) * (1.f - FMath::Exp(-Dt / 0.18f));
		if (Lead->GetState() != EBirdState::Fly)
		{
			Lead->SetState(EBirdState::Fly);
		}
		Lead->SetFlightInput(GF.LeadFlap, 0.f, FMath::Clamp(GF.LeadRoll / 45.f, -1.f, 1.f), FMath::Clamp(-Pitch / 60.f, -1.f, 1.f), true);
		const float Clear = ClearUnder(World, At);
		if (Clear < GF.MinClear)
		{
			GF.MinClear = Clear;
			GF.MinClearT = GF.T;
		}

		// the others: each at its own place along the way (so the ones behind fly where the lead flew), swinging slowly
		// ahead and back, across and up and down; the inside of a turn lower
		const float SinRoll = FMath::Sin(FMath::DegreesToRadians(GF.LeadRoll));
		for (FMate& M : GF.Mates)
		{
			ABirdActor* B = M.Actor.Get();
			if (!B)
			{
				continue;
			}
			const FVector O(
				M.Base.X + M.Amp.X * FMath::Sin(M.Freq.X * GF.T + M.Phase.X) + M.Amp2.X * FMath::Sin(M.Freq2.X * GF.T + M.Phase2.X),
				M.Base.Y + M.Amp.Y * FMath::Sin(M.Freq.Y * GF.T + M.Phase.Y) + M.Amp2.Y * FMath::Sin(M.Freq2.Y * GF.T + M.Phase2.Y),
				M.Base.Z + M.Amp.Z * FMath::Sin(M.Freq.Z * GF.T + M.Phase.Z) + M.Amp2.Z * FMath::Sin(M.Freq2.Z * GF.T + M.Phase2.Z));
			FVector D2;
			float Sp2;
			FVector P = WayAt(GF.S + O.X, D2, Sp2);
			const FVector Right = FVector(-D2.Y, D2.X, 0.0).GetSafeNormal();
			P += Right * O.Y + FVector(0, 0, O.Z - O.Y * SinRoll * 0.55f);
			// not through the lead, and not through the lens
			const FVector FromLead = P - At;
			if (FromLead.SizeSquared() < 90.0 * 90.0)
			{
				P = At + FromLead.GetSafeNormal(1e-4, Right) * 90.0;
			}
			const FVector FromCam = P - GF.CamAt;
			if (GF.View != 0 && FromCam.SizeSquared() < 130.0 * 130.0)
			{
				P = GF.CamAt + FromCam.GetSafeNormal(1e-4, Right) * 130.0;
			}
			// over the ground, roofs, crowns and the water, here and half a second on
			const FVector Vel0 = M.bHasPrev ? (P + FVector(0, 0, M.Lift) - M.Prev) / Dt : D2 * Sp2 * 100.0;
			const float Need = FMath::Max(0.f, 130.f - FMath::Min(ClearUnder(World, P), ClearUnder(World, P + FVector(Vel0.X, Vel0.Y, 0.0) * 0.5)));
			M.Lift += (Need - M.Lift) * (1.f - FMath::Exp(-Dt / (Need > M.Lift ? 0.22f : 0.9f)));
			P.Z += M.Lift;
			FVector Vel = M.bHasPrev ? (P - M.Prev) / Dt : D2 * Sp2 * 100.0;
			if (Vel.SizeSquared() < 100.0)
			{
				Vel = D2 * Sp2 * 100.0;
			}
			const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(Vel.Y, Vel.X));
			const float WantPitch = FMath::RadiansToDegrees(FMath::Atan2(Vel.Z, FVector2D(Vel.X, Vel.Y).Size()));
			if (!M.bHasPrev)
			{
				M.Yaw = WantYaw;
				M.Pitch = WantPitch;
				M.YawRate = 0.f;
				M.Roll = 0.f;
			}
			const float A1 = 1.f - FMath::Exp(-Dt / 0.14f);
			const float OldYaw = M.Yaw;
			M.Yaw = FRotator::NormalizeAxis(M.Yaw + FMath::FindDeltaAngleDegrees(M.Yaw, WantYaw) * A1);
			M.Pitch += (FMath::Clamp(WantPitch, -50.f, 50.f) - M.Pitch) * A1;
			const float MyRate = FMath::FindDeltaAngleDegrees(OldYaw, M.Yaw) / Dt;
			M.YawRate += (MyRate - M.YawRate) * (1.f - FMath::Exp(-Dt / 0.25f));
			const float MyBank = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(float(Vel.Size()) * 0.01f * FMath::DegreesToRadians(M.YawRate) / 9.81f)) * 1.2f, -70.f, 70.f);
			M.Roll += (MyBank - M.Roll) * (1.f - FMath::Exp(-Dt / 0.2f));
			B->SetActorLocationAndRotation(P, FRotator(M.Pitch, M.Yaw, M.Roll));
			B->SetVelocity(Vel);
			if (B->GetState() != EBirdState::Fly && B->GetState() != EBirdState::Glide)
			{
				B->SetState(EBirdState::Fly);
			}
			M.Prev = P;
			M.bHasPrev = true;
		}

		// the view
		if (GF.View == 0)
		{
			if (GF.bFirstPersonSet)
			{
				Lead->SetFirstPerson(false);
				GF.bFirstPersonSet = false;
			}
			return;
		}
		const FTransform Xf = Lead->GetActorTransform();
		const FVector EyeNow = Xf.InverseTransformPosition(Lead->GetEyeTransform().GetLocation());
		if (!GF.bEyeHas)
		{
			GF.bEyeHas = true;
			GF.EyeLocal = EyeNow;
		}
		GF.EyeLocal += (EyeNow - GF.EyeLocal) * (1.f - FMath::Exp(-Dt / 0.25f));
		FVector CamAt;
		FRotator CamRot;
		if (GF.View == 2)
		{
			if (!GF.bFirstPersonSet)
			{
				Lead->SetFirstPerson(true);
				GF.bFirstPersonSet = true;
			}
			CamAt = Xf.TransformPosition(GF.EyeLocal) + Xf.GetRotation().GetUpVector() * GF.EyeUp;
			// the head leads into the turn a little, and is steadier than the body
			CamRot = FRotator(Pitch * 0.85f, Yaw + FMath::Clamp(GF.LeadYawRate * 0.22f, -14.f, 14.f), GF.LeadRoll * GF.RollShare);
		}
		else
		{
			if (GF.bFirstPersonSet)
			{
				Lead->SetFirstPerson(false);
				GF.bFirstPersonSet = false;
			}
			if (!GF.bCamHas)
			{
				GF.bCamHas = true;
				GF.CamYaw = Yaw;
			}
			GF.CamYaw = FRotator::NormalizeAxis(GF.CamYaw + FMath::FindDeltaAngleDegrees(GF.CamYaw, Yaw) * (1.f - FMath::Exp(-Dt / FMath::Max(GF.Lag, 0.01f))));
			const FVector Centre = Xf.TransformPosition(FVector(GF.EyeLocal.X * 0.3, 0.0, GF.EyeLocal.Z * 0.8));
			const FRotator Frame(Pitch * 0.5f, GF.CamYaw, 0.f);
			const FVector Fwd = Frame.Vector();
			const FVector Right = FVector(-FMath::Sin(FMath::DegreesToRadians(GF.CamYaw)), FMath::Cos(FMath::DegreesToRadians(GF.CamYaw)), 0.0);
			const float Breath = GF.Back + FMath::Abs(GF.Side);
			CamAt = Centre - Fwd * GF.Back + FVector(0, 0, GF.Up + 0.05f * Breath * FMath::Sin(GF.T * 0.43f + 1.f))
				+ Right * (GF.Side + 0.07f * Breath * FMath::Sin(GF.T * 0.31f));
			const FVector Aim = Centre + Dir * GF.Ahead;
			CamRot = (Aim - CamAt).Rotation();
			CamRot.Roll = GF.LeadRoll * GF.RollShare;
		}
		GF.CamAt = CamAt;
		if (GEngine)
		{
			GEngine->Exec(World, *FString::Printf(TEXT("lyud.Trailer.Cam %.3f %.3f %.3f %.4f %.4f %.3f %.4f"), CamAt.X, CamAt.Y, CamAt.Z, CamRot.Pitch, CamRot.Yaw, GF.Fov, CamRot.Roll));
		}
	}

	void TickE(UWorld* World, ELevelTick, float Dt)
	{
		if (!World || !World->IsGameWorld())
		{
			return;
		}
		TickPlanet(World, Dt);
		TickFlight(World, Dt);
	}

	FAutoConsoleCommandWithWorldAndArgs GEPath(TEXT("lyud.Trailer.E.Path"),
		TEXT("lyud.Trailer.E.Path clear | add <x> <y> <z> [speed m/s]: the flight's way (cm), a smooth curve through the points."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() >= 4 && Args[0] == TEXT("add"))
			{
				FWay W;
				W.P = FVector(NumE(Args, 1, 0), NumE(Args, 2, 0), NumE(Args, 3, 0));
				W.Speed = float(NumE(Args, 4, GF.Way.Num() ? GF.Way.Last().Speed : 14.0));
				GF.Way.Add(W);
			}
			else
			{
				GF.Way.Reset();
			}
			BuildWay();
		}));

	FAutoConsoleCommandWithWorldAndArgs GELead(TEXT("lyud.Trailer.E.Lead"),
		TEXT("lyud.Trailer.E.Lead <Species> [hero body 0|1]: the bird the flight is seen from."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() > 0)
			{
				GF.LeadSpecies = FName(*Args[0]);
				GF.bLeadHero = NumE(Args, 1, 1.0) != 0.0;
				if (GF.Lead.IsValid())
				{
					GF.Lead->Destroy();
					GF.Lead.Reset();
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GEFlock(TEXT("lyud.Trailer.E.Flock"),
		TEXT("lyud.Trailer.E.Flock <n> <Species[,Species...]> [spread 1] [seed 1]: the birds that fly with the lead."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			GF.MateCount = FMath::Clamp(int32(NumE(Args, 0, 0.0)), 0, 400);
			GF.MateSpecies.Reset();
			if (Args.Num() > 1)
			{
				TArray<FString> Names;
				Args[1].ParseIntoArray(Names, TEXT(","));
				for (const FString& N : Names)
				{
					GF.MateSpecies.Add(FName(*N));
				}
			}
			GF.Spread = float(NumE(Args, 2, 1.0));
			GF.Seed = int32(NumE(Args, 3, 1.0));
			for (FMate& M : GF.Mates)
			{
				if (M.Actor.IsValid())
				{
					M.Actor->Destroy();
				}
			}
			GF.Mates.Reset();
		}));

	FAutoConsoleCommandWithWorldAndArgs GEView(TEXT("lyud.Trailer.E.View"),
		TEXT("lyud.Trailer.E.View chase <back cm> <up cm> <side cm> [fov 70] [ahead cm 300] [roll share 0.3] [lag s 0.5] | fp [fov 100] [roll share 0.6] [eye up cm 1.5] | off"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const FString Mode = Args.Num() ? Args[0] : TEXT("off");
			if (Mode == TEXT("chase"))
			{
				GF.View = 1;
				GF.Back = float(NumE(Args, 1, 260.0));
				GF.Up = float(NumE(Args, 2, 70.0));
				GF.Side = float(NumE(Args, 3, 0.0));
				GF.Fov = float(NumE(Args, 4, 70.0));
				GF.Ahead = float(NumE(Args, 5, 300.0));
				GF.RollShare = float(NumE(Args, 6, 0.3));
				GF.Lag = float(NumE(Args, 7, 0.5));
				GF.bCamHas = false;
			}
			else if (Mode == TEXT("fp"))
			{
				GF.View = 2;
				GF.Fov = float(NumE(Args, 1, 100.0));
				GF.RollShare = float(NumE(Args, 2, 0.6));
				GF.EyeUp = float(NumE(Args, 3, 1.5));
			}
			else
			{
				GF.View = 0;
				GF.CamAt = FVector(0, 0, -1e9);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GEFly(TEXT("lyud.Trailer.E.Fly"),
		TEXT("lyud.Trailer.E.Fly <t0 s> | off | report: starts the flight (or jumps to t0 seconds into it); off removes its birds."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World)
			{
				return;
			}
			if (Args.Num() > 0 && Args[0] == TEXT("report"))
			{
				UE_LOG(LogTemp, Display, TEXT("TRAILER E flight t %.2f s, %.0f m of %.0f m, lowest %.1f m over things at t %.2f, %d birds"),
					GF.T, GF.S * 0.01, GF.Len.Num() ? GF.Len.Last() * 0.01 : 0.0, GF.MinClear * 0.01f, GF.MinClearT, GF.Mates.Num());
				return;
			}
			if (Args.Num() > 0 && Args[0] == TEXT("off"))
			{
				FlightOff();
				return;
			}
			if (!GF.bBuilt)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER E fly: the way needs two points (lyud.Trailer.E.Path add ...)"));
				return;
			}
			// to t0 at the way's own speeds, in small steps (the same place every time)
			const float T0 = float(FMath::Max(NumE(Args, 0, 0.0), 0.0));
			GF.S = 0.0;
			for (float T = 0.f; T < T0; T += 1.f / 120.f)
			{
				FVector D;
				float Sp;
				WayAt(GF.S, D, Sp);
				GF.S += Sp * 100.0 / 120.0;
			}
			GF.T = T0;
			GF.bLeadHas = false;
			GF.bCamHas = false;
			GF.bEyeHas = false;
			GF.MinClear = 1e9f;
			MakeBirds(World);
			for (FMate& M : GF.Mates)
			{
				M.bHasPrev = false;
				M.Lift = 0.f;
			}
			GF.bFlying = true;
			NeedTick();
			UE_LOG(LogTemp, Display, TEXT("TRAILER E fly from %.1f s (%.0f m of %.0f m), lead %s, %d with it"), T0, GF.S * 0.01, GF.Len.Last() * 0.01, *GF.LeadSpecies.ToString(), GF.Mates.Num());
		}));
}

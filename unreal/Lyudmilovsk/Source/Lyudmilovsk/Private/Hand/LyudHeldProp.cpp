#include "Hand/LyudHeldProp.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "World/LyudPrefetch.h"

FTransform FLyudHeldProp::LookFrame(const AHeroCharacter* Hero)
{
	if (!Hero)
	{
		return FTransform::Identity;
	}
	// as UHeroReachComponent places an override hold with PitchFollow 1: the control rotation's yaw, its pitch held to -45..20
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Look = PC ? PC->GetControlRotation() : Hero->GetActorRotation();
	return FTransform(FRotator(FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), -45.f, 20.f), Look.Yaw, 0.f), Hero->EyeLocation());
}

void FLyudHeldProp::Square(FHeroHoldPose& Hand, const FVector& Fingers, const FVector& OutOfPalm)
{
	const FVector N = OutOfPalm.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Hand.PalmNormal = N;
	Hand.FingerDir = (Fingers - N * FVector::DotProduct(Fingers, N)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
}

void FLyudHeldProp::Hold(AHeroCharacter* Hero, const FLyudHeldPropPose& Pose, const UObject* Owner, EHeroHoldPriority Priority)
{
	UWorld* World = Hero ? Hero->GetWorld() : nullptr;
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!World || !Reach)
	{
		return;
	}
	bHeld = true;
	const FTransform Frame = LookFrame(Hero);

	// the prop: loaded off the game thread first (a LoadObject of a package not in memory would stop the game for it),
	// made once and kept hidden between holds (Release), so raising the camera or opening a book again spawns nothing
	AStaticMeshActor* A = Actor.Get();
	if (!A && Pose.bShowProp && !bMissing && (Mesh.IsValid() || ULyudPrefetch::Ready(Hero, Path)))
	{
		if (!Mesh.IsValid())
		{
			// in memory by now (Ready): this finds it; held here so it is not collected while the prop is put away
			Mesh.Reset(LoadObject<UStaticMesh>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
		}
		if (UStaticMesh* M = Mesh.Get())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			A = World->SpawnActor<AStaticMeshActor>(Frame.TransformPosition(Pose.Prop.GetLocation()), Frame.GetRotation().Rotator(), Params);
			if (A)
			{
				A->SetMobility(EComponentMobility::Movable);
				UStaticMeshComponent* C = A->GetStaticMeshComponent();
				C->SetStaticMesh(M);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				// in the hands it moves every frame: out of the distance fields and Lumen, no shadow of its own
				C->bAffectDistanceFieldLighting = false;
				C->bAffectDynamicIndirectLighting = false;
				C->SetCastShadow(false);
				C->SetVisibleInRayTracing(false);
				Actor = A;
			}
		}
		else
		{
			// not imported in this build: the hands alone, and not asked again every frame
			bMissing = true;
			UE_LOG(LogTemp, Display, TEXT("LyudHeldProp: %s is not imported (unreal/scripts/import_props.sh): only the hands hold it"), Path);
		}
	}
	if (A)
	{
		if (A->IsHidden() == Pose.bShowProp)
		{
			A->SetActorHiddenInGame(!Pose.bShowProp);
		}
		if (Pose.bShowProp)
		{
			A->SetActorTransform(Pose.Prop * Frame, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	// the hands, in the same frame: the right one's fingers close on the prop's shape seen from its palm
	FHeroHoldPose R = Pose.Right;
	R.PitchFollow = 1.f;
	// (a prop not shown has nothing for the fingers either: the hands alone, by their curl)
	if (!Shape.IsEmpty() && Pose.bShowProp)
	{
		const FTransform Palm(FRotationMatrix::MakeFromXZ(R.FingerDir, R.PalmNormal).ToQuat(), R.Pos);
		R.Shape = Shape.Transformed(Pose.Prop * Palm.Inverse());
	}
	Reach->SetOverrideHold(R, Owner, Priority);
	if (Pose.bLeft)
	{
		FHeroHoldPose L = Pose.Left;
		L.PitchFollow = 1.f;
		// the left fingers close on the same prop, seen from the left palm (the camera's other end, the book's other half)
		if (!Shape.IsEmpty() && Pose.bShowProp)
		{
			const FTransform LeftPalm(FRotationMatrix::MakeFromXZ(L.FingerDir, L.PalmNormal).ToQuat(), L.Pos);
			L.Shape = Shape.Transformed(Pose.Prop * LeftPalm.Inverse());
		}
		Reach->SetLeftHold(L, Owner);
	}
	else
	{
		Reach->ClearLeftHold(Owner);
	}
}

void FLyudHeldProp::Release(UWorld* World, const UObject* Owner)
{
	if (!bHeld)
	{
		return;
	}
	bHeld = false;
	if (UHeroReachComponent* Reach = World ? UHeroReachComponent::GetForPlayer(World) : nullptr)
	{
		Reach->ClearOverrideHold(Owner);
		Reach->ClearLeftHold(Owner);
	}
	// put away, not destroyed: the next Hold shows it again (Destroy when the owner goes)
	if (AStaticMeshActor* A = Actor.Get())
	{
		if (!A->IsHidden())
		{
			A->SetActorHiddenInGame(true);
		}
	}
}

void FLyudHeldProp::Destroy(UWorld* World, const UObject* Owner)
{
	Release(World, Owner);
	if (AStaticMeshActor* A = Actor.Get())
	{
		A->Destroy();
	}
	Actor.Reset();
	Mesh.Reset();
}

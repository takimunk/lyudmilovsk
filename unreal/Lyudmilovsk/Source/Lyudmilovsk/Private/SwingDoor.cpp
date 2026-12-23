#include "SwingDoor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"

ASwingDoor::ASwingDoor()
{
	// the club's doors stood open by default before the shared door core
	bStartOpen = true;
	// the club's leaves are steel (the blast door) or heavy partitions: a hatch's sounds, not a flat's wooden door
	OpenPool = TEXT("hatch_open");
	ShutPool = TEXT("hatch_close");
	// (a hatch's sounds are the whole unlatching and swing, from the press: no lever beat of the flat's doors)
	bLatchBeat = false;
	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	Zone->SetBoxExtent(FVector(120.f, 150.f, 110.f));
	Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Zone->SetCollisionResponseToAllChannels(ECR_Ignore);
	Zone->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Zone->SetGenerateOverlapEvents(true);
	RootComponent = Zone;
}

void ASwingDoor::PrepareLeaves()
{
	ClosedRotations.Reset();
	for (int32 i = 0; i < Leaves.Num(); ++i)
	{
		AActor* Leaf = Leaves[i];
		const float Open = OpenAngles.IsValidIndex(i) ? OpenAngles[i] : 90.f;
		FRotator Closed = Leaf ? Leaf->GetActorRotation() : FRotator::ZeroRotator;
		if (bLeavesPlacedOpen)
		{
			Closed.Yaw -= Open;
		}
		ClosedRotations.Add(Closed);
		if (Leaf)
		{
			if (UStaticMeshComponent* Mesh = Leaf->FindComponentByClass<UStaticMeshComponent>())
			{
				Mesh->SetMobility(EComponentMobility::Movable);
			}
		}
	}
	// the leaves' bounds shut and open (and a little between), in actor space
	SweepBox = FBox(ForceInit);
	const FTransform& T = GetActorTransform();
	TArray<UPrimitiveComponent*> Prims;
	GetLeafPrimitives(Prims);
	for (const float O : { 0.f, 0.5f, 1.f })
	{
		ApplyOpenness(O);
		for (UPrimitiveComponent* P : Prims)
		{
			if (P && P->IsRegistered() && P->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
			{
				P->UpdateBounds();
				SweepBox += P->Bounds.GetBox().InverseTransformBy(T);
			}
		}
	}
}

void ASwingDoor::ApplyOpenness(float InOpenness)
{
	for (int32 i = 0; i < Leaves.Num(); ++i)
	{
		if (Leaves[i] && ClosedRotations.IsValidIndex(i))
		{
			const float Open = OpenAngles.IsValidIndex(i) ? OpenAngles[i] : 90.f;
			Leaves[i]->SetActorRotation(ClosedRotations[i] + FRotator(0.f, Open * InOpenness, 0.f));
		}
	}
}

void ASwingDoor::GetLeafPrimitives(TArray<UPrimitiveComponent*>& Out) const
{
	for (AActor* Leaf : Leaves)
	{
		if (!Leaf)
		{
			continue;
		}
		// the leaf and what rides on it (the blast door's wheel)
		TArray<AActor*> Parts;
		Leaf->GetAttachedActors(Parts, true, true);
		Parts.Add(Leaf);
		for (AActor* Part : Parts)
		{
			// An inline list: the leaves are gathered several times a second for every door near the player's aim.
			TInlineComponentArray<UPrimitiveComponent*> Prims(Part);
			Out.Append(Prims);
		}
	}
}

FBox ASwingDoor::GetDoorwayLocalBox() const
{
	// the Zone is centred on the doorway a metre up; its box stands in for the doorway
	const FVector E = Zone->GetUnscaledBoxExtent();
	return FBox(FVector(-E.X, -E.Y, -100.f), FVector(E.X, E.Y, E.Z * 2.f - 100.f));
}

namespace SwingDoorLook
{
	/** Ray (Origin, unit Dir) against an axis-aligned box within MaxT: the entry distance (0 from inside). */
	bool Ray(const FBox& Box, const FVector& Origin, const FVector& Dir, float MaxT, float& OutT)
	{
		float T0 = 0.f;
		float T1 = MaxT;
		for (int32 A = 0; A < 3; ++A)
		{
			if (FMath::Abs(Dir[A]) < 1e-6f)
			{
				if (Origin[A] < Box.Min[A] || Origin[A] > Box.Max[A])
				{
					return false;
				}
				continue;
			}
			float Near = (Box.Min[A] - Origin[A]) / Dir[A];
			float Far = (Box.Max[A] - Origin[A]) / Dir[A];
			if (Near > Far)
			{
				Swap(Near, Far);
			}
			T0 = FMath::Max(T0, Near);
			T1 = FMath::Min(T1, Far);
			if (T0 > T1)
			{
				return false;
			}
		}
		OutT = T0;
		return true;
	}
}

bool ASwingDoor::PlayerCanUse(const APawn* Pawn, const FVector& Eye, const FVector& Dir, float& OutDistance) const
{
	// in or near the doorway (the Zone, or within reach of it) and looking at the door: at a leaf where it stands now, or
	// into the doorway's opening (a slab across the Zone's middle, the leaves' closed plane). Standing in the doorway looking
	// away along the wall offered it before (anywhere in the Zone); E did it unseen
	if (!bPlayerCanUse || !Pawn)
	{
		return false;
	}
	const FTransform& T = GetActorTransform();
	const FBox Doorway = GetDoorwayLocalBox();
	const FVector LocalEye = T.InverseTransformPosition(Eye);
	const bool bInZone = Zone->IsOverlappingActor(Pawn);
	if (!bInZone && Doorway.ComputeSquaredDistanceToPoint(LocalEye) > FMath::Square(InteractRange))
	{
		return false;
	}
	const float Range = InteractRange + (bInZone ? (float)Doorway.GetExtent().Size() : 0.f);
	float Best = Range;
	bool bHit = false;
	float Hit = 0.f;
	// (a kept list, game thread only, as the base's: DoorInView asks every near door many times a frame)
	static TArray<UPrimitiveComponent*> Prims;
	Prims.Reset();
	GetLeafPrimitives(Prims);
	for (const UPrimitiveComponent* Leaf : Prims)
	{
		if (Leaf && Leaf->IsVisible() && SwingDoorLook::Ray(Leaf->Bounds.GetBox(), Eye, Dir, Best, Hit) && Hit > 1.f)
		{
			Best = Hit;
			bHit = true;
		}
	}
	// the opening: the eye in it (in the very doorway) counts only when it looks through, along the door's axis
	const FVector LocalDir = T.InverseTransformVector(Dir).GetSafeNormal();
	const FBox Slab(FVector(-25.f, Doorway.Min.Y, Doorway.Min.Z), FVector(25.f, Doorway.Max.Y, Doorway.Max.Z));
	const bool bInSlab = Slab.IsInsideOrOn(LocalEye);
	if (SwingDoorLook::Ray(Slab, LocalEye, LocalDir, Best, Hit) && (!bInSlab || FMath::Abs(LocalDir.X) > 0.5f))
	{
		Best = Hit;
		bHit = true;
	}
	OutDistance = Best;
	return bHit;
}

FVector ASwingDoor::GetHandleLocation(const FVector& From) const
{
	// (asked on E only: a list of its own is fine here)
	TArray<UPrimitiveComponent*> Prims;
	GetLeafPrimitives(Prims);
	const FVector Hand = From - FVector(0.f, 0.f, 55.f);
	FVector Best = FVector::ZeroVector;
	double BestD = TNumericLimits<double>::Max();
	for (const UPrimitiveComponent* P : Prims)
	{
		if (!P || !P->IsVisible() || P->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
		{
			continue;
		}
		const FVector On = P->Bounds.GetBox().GetClosestPointTo(Hand);
		const double D = FVector::DistSquared(On, Hand);
		if (D < BestD)
		{
			BestD = D;
			Best = On;
		}
	}
	return BestD < TNumericLimits<double>::Max() ? Best : Super::GetHandleLocation(From);
}

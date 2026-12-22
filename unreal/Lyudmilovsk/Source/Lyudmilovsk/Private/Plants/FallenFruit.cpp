#include "Plants/FallenFruit.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

AFallenFruit::AFallenFruit()
{
	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	// the player walks through apples rather than kicking them about
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCanEverAffectNavigation(false);
	Body->SetLinearDamping(0.6f);
	Body->SetAngularDamping(1.5f);
	Body->CanCharacterStepUpOn = ECB_No;
	// a few cm ball dropping metres from a crown moves farther than its size in a frame: without CCD it could pass through the ground
	Body->BodyInstance.bUseCCD = true;
	// nothing listens for a fruit's overlaps (the pick is a trace): without this every awake ball ran UpdateOverlaps on
	// itself and its mesh each frame it moved, for every fallen fruit of the world
	Body->SetGenerateOverlapEvents(false);
	// its sleep is what settles it (OnBodySleep)
	Body->BodyInstance.bGenerateWakeEvents = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Body);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->LightingChannels.bChannel0 = true;
	Mesh->LightingChannels.bChannel1 = true;
	// An apple or a plum in the grass is lost to the eye past 40 m (16 m on Low, r.ViewDistanceScale 0.4), and an orchard
	// drops dozens of them, so none is tested or drawn beyond that. Set once, here.
	Mesh->SetCullDistance(4000.f);
	// It rolls under physics when it drops: a few centimetres that bounce no light worth having and would make the
	// distance fields and Lumen's scene update under it every frame it moves (perf checklist: movers out of both).
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->bAffectDynamicIndirectLighting = false;
	SetCanBeDamaged(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AFallenFruit::Settle()
{
	GetWorldTimerManager().ClearTimer(SettleTimer);
	if (RotTime >= 0.f || !Body->IsSimulatingPhysics())
	{
		return;
	}
	// it lies where it came to rest and is never moved again (still hit by the pick's trace): a ball left simulating
	// stays awake on a slope, a kerb or against its neighbours and was moved, with its mesh, every frame
	Body->SetSimulatePhysics(false);
}

void AFallenFruit::OnBodySleep(UPrimitiveComponent* /*Sleeper*/, FName /*Bone*/)
{
	// not inside the physics scene's notification: the next tick
	GetWorldTimerManager().SetTimerForNextTick(this, &AFallenFruit::Settle);
}

void AFallenFruit::Rot()
{
	GetWorldTimerManager().ClearTimer(SettleTimer);
	if (RotTime >= 0.f)
	{
		return;
	}
	Body->SetSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RotTime = 0.f;
	RotFrom = Mesh->GetRelativeScale3D();
	SetActorTickEnabled(true);
}

void AFallenFruit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	constexpr float Duration = 3.f;
	RotTime += DeltaSeconds;
	const float T = FMath::Clamp(RotTime / Duration, 0.f, 1.f);
	Mesh->SetRelativeScale3D(RotFrom * (1.f - 0.7f * T));
	AddActorWorldOffset(FVector(0.f, 0.f, -2.f * DeltaSeconds));
	if (T >= 1.f)
	{
		Destroy();
	}
}

void AFallenFruit::Init(UStaticMesh* FruitMesh, UMaterialInterface* Material, float Diameter, const float* Data, int32 NumData)
{
	Body->SetSphereRadius(Diameter * 0.45f);
	Mesh->SetStaticMesh(FruitMesh);
	Mesh->SetRelativeScale3D(FVector(Diameter / 100.f));
	// the tree hands over its own dynamic instance, which cannot be a parent: make ours from the base material and copy what the tree set
	UMaterialInterface* Base = Material ? Material->GetMaterial() : nullptr;
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base ? Base : Material, this);
	if (const UMaterialInstance* From = Cast<UMaterialInstance>(Material))
	{
		M->CopyParameterOverrides(const_cast<UMaterialInstance*>(From));
	}
	// parameter names made once, not an FString and an FName per fruit per value
	static const TArray<FName> Names = []()
	{
		TArray<FName> Out;
		for (int32 I = 0; I < 32; I++)
		{
			Out.Add(FName(*FString::Printf(TEXT("Fruit%d"), I)));
		}
		return Out;
	}();
	for (int32 I = 0; I < NumData; I++)
	{
		M->SetScalarParameterValue(Names.IsValidIndex(I) ? Names[I] : FName(*FString::Printf(TEXT("Fruit%d"), I)), Data[I]);
	}
	Mesh->SetMaterial(0, M);
	Body->SetSimulatePhysics(true);
	// settles once it sleeps, and in any case a few seconds after it fell (a drop from a crown lands in ~1 s)
	Body->OnComponentSleep.AddDynamic(this, &AFallenFruit::OnBodySleep);
	GetWorldTimerManager().SetTimer(SettleTimer, this, &AFallenFruit::Settle, SettleAfterSeconds, false);
}

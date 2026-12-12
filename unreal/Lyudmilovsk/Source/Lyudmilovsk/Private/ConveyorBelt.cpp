#include "ConveyorBelt.h"

#include "Audio/LyudSoundscape.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

AConveyorBelt::AConveyorBelt()
{
	PrimaryActorTick.bCanEverTick = true;

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	Zone->SetBoxExtent(FVector(80.f, 3900.f, 60.f));
	Zone->SetCollisionProfileName(UCollisionProfile::CustomCollisionProfileName);
	Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Zone->SetCollisionResponseToAllChannels(ECR_Ignore);
	Zone->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Zone->SetGenerateOverlapEvents(true);
	RootComponent = Zone;

	Motor = CreateDefaultSubobject<UAudioComponent>(TEXT("Motor"));
	Motor->SetupAttachment(Zone);
	Motor->bAutoActivate = false;
}

void AConveyorBelt::BeginPlay()
{
	Super::BeginPlay();

	TArray<AActor*> Belts = {BeltActor.Get()};
	for (AActor* Extra : ExtraBelts)
	{
		Belts.Add(Extra);
	}
	for (AActor* Belt : Belts)
	{
		UStaticMeshComponent* Mesh = Belt ? Belt->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		if (Mesh)
		{
			BeltMaterials.Add(Mesh->CreateAndSetMaterialInstanceDynamic(0));
		}
	}
	if (MotorSound)
	{
		// started by Tick when the belt moves, stopped when it halts: it played at volume 0 from BeginPlay for good
		Motor->SetSound(MotorSound);
	}
}

void AConveyorBelt::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// stopped and nobody in the zone: nothing to move, scroll or hum (no overlap lists built)
	if (bIdleWritten && Speed == 0.f && Zone->GetOverlapInfos().Num() == 0)
	{
		return;
	}

	// read straight from the zone's overlaps (no list allocated every frame while someone stands in the zone)
	TArray<ACharacter*, TInlineAllocator<4>> Riders;
	for (const FOverlapInfo& Info : Zone->GetOverlapInfos())
	{
		ACharacter* Character = Cast<ACharacter>(Info.OverlapInfo.GetActor());
		if (IsValid(Character) && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsMovingOnGround())
		{
			Riders.AddUnique(Character);
		}
	}

	// How the riders themselves walk along the belt (their own movement, not the belt's push).
	const FVector Axis = Direction.GetSafeNormal();
	float Walk = 0.f;
	for (ACharacter* Rider : Riders)
	{
		Walk += FVector::DotProduct(Rider->GetCharacterMovement()->Velocity, Axis);
	}
	Walk = Riders.Num() > 0 ? Walk / Riders.Num() : 0.f;

	if (FMath::Abs(Walk) > WalkThreshold)
	{
		// Speed up the way they walk, harder the faster they go; walking against it brakes and reverses it.
		const float Push = FMath::Clamp(Walk / RunSpeed, -1.f, 1.f);
		Speed = FMath::Clamp(Speed + Push * Acceleration * DeltaSeconds, -MaxSpeed, MaxSpeed);
	}
	else
	{
		// Nobody on it, or they stopped: ease to a halt.
		Speed = FMath::FInterpConstantTo(Speed, 0.f, DeltaSeconds, Deceleration);
	}

	if (FMath::Abs(Speed) > KINDA_SMALL_NUMBER)
	{
		const FVector Step = Axis * Speed * DeltaSeconds;
		for (ACharacter* Rider : Riders)
		{
			Rider->AddActorWorldOffset(Step, true);
		}
	}

	static const FName OffsetName(TEXT("Offset"));
	Offset = FMath::Fmod(Offset + Speed * DeltaSeconds / TreadSpacing, 1.f);
	for (UMaterialInstanceDynamic* Material : BeltMaterials)
	{
		Material->SetScalarParameterValue(OffsetName, Offset);
	}
	if (Speed == 0.f)
	{
		// halted: the hum was at volume 0 already
		if (Motor->IsPlaying())
		{
			Motor->Stop();
		}
	}
	else if (MotorSound)
	{
		const float Load = FMath::Abs(Speed) / MaxSpeed;
		// at the player's volume sliders (set every tick the belt runs, so a moved slider is heard at once)
		const ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
		Motor->SetVolumeMultiplier(0.6f * Load * (Scape ? Scape->MasterVolume * Scape->EffectsVolume : 1.f));
		Motor->SetPitchMultiplier(0.8f + 0.6f * Load);
		if (!Motor->IsPlaying())
		{
			Motor->Play();
		}
	}
	bIdleWritten = Speed == 0.f;
}

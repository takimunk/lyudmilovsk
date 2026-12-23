#include "HeroCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "CharacterStandard.h"
#include "SitFeelModel.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HeroAnimInstance.h"
#include "Bikes/HeroBike.h"
#include "HeroReachComponent.h"
#include "HeroSeat.h"
#include "HeroShadowMesh.h"
#include "LyudMath.h"
#include "LyudMotion.h"
#include "LyudInventory.h"
#include "Sailing/LyudDinghy.h"
#include "Sea/LyudSwim.h"
#include "UI/LyudGraphics.h"
#include "World/LyudLadder.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "DrawDebugHelpers.h"

namespace
{
	TAutoConsoleVariable<float> CVarHeroViewBehind(TEXT("lyud.Hero.ViewBehind"), 0.f,
		TEXT("Pulls the camera this many cm back from the eyes and shows the head (checks of the body: swimming, crouching)."));
	// the view's feel on foot (AHeroCharacter::FeelCamera; docs/audits/hero_camera_feel_1222.md): live tuning on the Mac
	TAutoConsoleVariable<float> CVarHeroCamBob(TEXT("lyud.Camera.Bob"), 0.6f,
		TEXT("Share of the walk clip's up-and-down head bob the view keeps at full camera motion (1 the bare eyes, 0 none)."));
	TAutoConsoleVariable<float> CVarHeroCamSway(TEXT("lyud.Camera.Sway"), 0.4f,
		TEXT("Share of the walk clip's side-to-side head sway the view keeps at full camera motion (1 the bare eyes, 0 none)."));
	TAutoConsoleVariable<float> CVarHeroCamBobFilter(TEXT("lyud.Camera.BobFilter"), 0.2f,
		TEXT("Seconds: the low pass that tells the eyes' slow movement (a crouch, a bend) from a step's bob. Longer keeps less bob."));
	TAutoConsoleVariable<float> CVarHeroCamSwayFilter(TEXT("lyud.Camera.SwayFilter"), 0.45f,
		TEXT("Seconds: the same for the side's sway (it comes once a stride, half the bob's rate)."));
	TAutoConsoleVariable<float> CVarHeroCamStep(TEXT("lyud.Camera.StepSmooth"), 0.1f,
		TEXT("Seconds: a stair's step or a kerb is taken in a glide of the view this long (0: the eyes jump with the capsule)."));
	TAutoConsoleVariable<float> CVarHeroCamStepMax(TEXT("lyud.Camera.StepMax"), 14.f,
		TEXT("cm: the most the view lags a step-up or a step-down (it stays inside the hidden head)."));
	TAutoConsoleVariable<float> CVarHeroCamLand(TEXT("lyud.Camera.Land"), 1.f,
		TEXT("Scale of the landing's dip (about 2 cm after a jump on the flat, 5 cm off 2 m, at most lyud.Camera.LandMax)."));
	TAutoConsoleVariable<float> CVarHeroCamLandMax(TEXT("lyud.Camera.LandMax"), 8.f, TEXT("cm: the deepest landing dip."));
	TAutoConsoleVariable<float> CVarHeroCamLandTime(TEXT("lyud.Camera.LandTime"), 0.16f,
		TEXT("Seconds: the landing's and the stop's spring (the dip bottoms out in half of it and is gone in about three times it)."));
	TAutoConsoleVariable<float> CVarHeroCamSettle(TEXT("lyud.Camera.Settle"), 1.2f, TEXT("cm: the view's settle as he stops from full speed (a run's is about 0.7 cm, a walk's 0.3)"));
	TAutoConsoleVariable<float> CVarHeroCamRung(TEXT("lyud.Camera.LadderRhythm"), 0.3f,
		TEXT("A ladder's rhythm: the climb's pace swells and eases this much within each rung (0 a steady glide; below 1 it never goes back)."));
	TAutoConsoleVariable<float> CVarHeroCamSwim(TEXT("lyud.Camera.SwimSmooth"), 0.25f,
		TEXT("Seconds: the water's rise and fall under the swimmer and the way in and out of it, smoothed for the view."));
	TAutoConsoleVariable<int32> CVarHeroCamDebug(TEXT("lyud.Camera.Debug"), 0, TEXT("1: the view's feel on screen (bob kept, step glide, dip, weight)."));
	TAutoConsoleVariable<int32> CVarHeroDebugBones(TEXT("lyud.HeroDebugBones"), 0, TEXT("Draws the hero's leg bones over the body (checks of the crouch and the skin)"));
	const FName EyeL(TEXT("eye_l"));
	const FName EyeR(TEXT("eye_r"));
	const FName HeroCharacterHeadBone(TEXT("head"));
	/** Murmuration's near plane: your own hands and chest are a few centimetres from the eye. */
	constexpr float HeroCharacterNearClip = 4.f;

	float Wrap180(float A)
	{
		return FRotator::NormalizeAxis(A);
	}
}

ULyudSwimComponent* AHeroCharacter::GetSwim() const
{
	return Swim;
}

AHeroCharacter::AHeroCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	BodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Hero/SK_Hero.SK_Hero")));
	// the template character's input
	MoveAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/Input/Actions/IA_Move.IA_Move")));
	LookAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/Input/Actions/IA_Look.IA_Look")));
	MouseLookAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/Input/Actions/IA_MouseLook.IA_MouseLook")));
	JumpAction = TSoftObjectPtr<UInputAction>(FSoftObjectPath(TEXT("/Game/Input/Actions/IA_Jump.IA_Jump")));
	MappingContexts.Add(TSoftObjectPtr<UInputMappingContext>(FSoftObjectPath(TEXT("/Game/Input/IMC_Default.IMC_Default"))));
	MappingContexts.Add(TSoftObjectPtr<UInputMappingContext>(FSoftObjectPath(TEXT("/Game/Input/IMC_MouseLook.IMC_MouseLook"))));

	GetCapsuleComponent()->InitCapsuleSize(LyudmilovskCharacter::PlayerCapsuleRadius, LyudmilovskCharacter::PlayerCapsuleHalfHeight);

	// the body turns on its own (TurnBody), not with the mouse
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	// the template's movement (character movement defaults + its falling settings)
	Move->MaxWalkSpeed = RunSpeed;
	Move->BrakingDecelerationFalling = 1500.f;
	Move->AirControl = 0.5f;
	// in the sea's water volume (ALyudSea): a calm breaststroke, floating with the head out; out of it on a beach
	Move->MaxSwimSpeed = 160.f;
	Move->Buoyancy = 1.06f;
	Move->GetNavAgentPropertiesRef().bCanSwim = true;
	Move->OutofWaterZ = 520.f;
	Move->NavAgentProps.bCanCrouch = true;
	Move->SetCrouchedHalfHeight(CrouchHalfHeight);
	Move->MaxWalkSpeedCrouched = CrouchSpeed;
	// leaving a crouch under a low ceiling waits (the engine's own check), it never pops through
	Move->bCanWalkOffLedgesWhenCrouching = true;
	// the step and the slope every public stair is checked against (CharacterStandard.h, tools/check_stairs.py)
	Move->MaxStepHeight = LyudmilovskCharacter::PlayerMaxStepHeight;
	Move->SetWalkableFloorAngle(LyudmilovskCharacter::PlayerWalkableFloorDeg);

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -LyudmilovskCharacter::PlayerCapsuleHalfHeight + SoleDrop), FRotator(0.f, -90.f, 0.f));
	Body->SetAnimInstanceClass(UHeroAnimInstance::StaticClass());
	// the shadow is ShadowBody's, which has the head; the body casts it only with lyud.HeroShadowHead 0
	Body->SetCastShadow(false);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->bEnableUpdateRateOptimizations = false;


	ShadowBody = CreateDefaultSubobject<UHeroShadowMesh>(TEXT("ShadowBody"));
	ShadowBody->SetupAttachment(Body);

	Swim = CreateDefaultSubobject<ULyudSwimComponent>(TEXT("Swim"));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(Fov);
}

void AHeroCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (USkeletalMesh* Mesh = BodyMesh.LoadSynchronous())
	{
		GetMesh()->SetSkeletalMesh(Mesh);
		GetMesh()->HideBoneByName(HeroCharacterHeadBone, PBO_None);
		ShadowBody->Follow(GetMesh());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Hero: %s not found (import it with unreal/scripts/import_hero.sh)"), *BodyMesh.ToString());
	}
	if (GEngine && !FMath::IsNearlyEqual(GNearClippingPlane, HeroCharacterNearClip))
	{
		GEngine->Exec(GetWorld(), *FString::Printf(TEXT("r.SetNearClipPlane %g"), HeroCharacterNearClip));
	}
	BodyYaw = GetActorRotation().Yaw;
}

void AHeroCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	BodyYaw = GetActorRotation().Yaw;
	AddMappingContexts();
}

void AHeroCharacter::AddMappingContexts()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Input)
	{
		return;
	}
	for (const TSoftObjectPtr<UInputMappingContext>& Soft : MappingContexts)
	{
		if (UInputMappingContext* IMC = Soft.LoadSynchronous(); IMC && !Input->HasMappingContext(IMC))
		{
			Input->AddMappingContext(IMC, 0);
		}
	}
}

void AHeroCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogTemp, Warning, TEXT("Hero: no Enhanced Input component, no look or move"));
		return;
	}
	if (UInputAction* A = JumpAction.LoadSynchronous())
	{
		Input->BindAction(A, ETriggerEvent::Started, this, &AHeroCharacter::OnJumpPressed);
		Input->BindAction(A, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	}
	if (UInputAction* A = MoveAction.LoadSynchronous())
	{
		Input->BindAction(A, ETriggerEvent::Triggered, this, &AHeroCharacter::OnMove);
	}
	for (const TSoftObjectPtr<UInputAction>& Soft : { LookAction, MouseLookAction })
	{
		if (UInputAction* A = Soft.LoadSynchronous())
		{
			Input->BindAction(A, ETriggerEvent::Triggered, this, &AHeroCharacter::OnLook);
		}
	}
}

namespace
{
	/** A's component of class T, remembered in Cache; looked up again only when A's set of components changes size. */
	template <typename T>
	T* FindCachedComponent(const AActor* A, TWeakObjectPtr<T>& Cache, int32& ScanCount)
	{
		if (T* C = Cache.Get())
		{
			return C;
		}
		const int32 Num = A->GetComponents().Num();
		if (Num == ScanCount)
		{
			return nullptr;
		}
		ScanCount = Num;
		T* C = A->FindComponentByClass<T>();
		Cache = C;
		return C;
	}
}

UHeroBikeComponent* AHeroCharacter::FindBike() const
{
	return FindCachedComponent(this, BikeCache, BikeScanCount);
}

UHeroReachComponent* AHeroCharacter::FindReach() const
{
	return FindCachedComponent(this, ReachCache, ReachScanCount);
}

ULyudLadderClimber* AHeroCharacter::FindClimber() const
{
	return FindCachedComponent(this, ClimberCache, ClimberScanCount);
}

bool AHeroCharacter::IsOnBike() const
{
	const UHeroBikeComponent* B = FindBike();
	return B && B->IsOnBike();
}

bool AHeroCharacter::IsLeadingBike() const
{
	const UHeroBikeComponent* B = FindBike();
	return B && B->IsLeading();
}

bool AHeroCharacter::IsHandTaken() const
{
	// (at a dinghy's helm: the tiller and the sheet; the left button there lets the sheet fly, Q and E move his weight)
	if (IsOnBike() || IsLeadingBike() || (Swim && Swim->IsSwimming()) || ALyudDinghy::HeroBoat(this))
	{
		return true;
	}
	const ULyudLadderClimber* Climber = FindClimber();
	return Climber && Climber->IsOnLadder();
}

void AHeroCharacter::OnJumpPressed()
{
	if (IsOnBike())
	{
		return;
	}
	// held still by a screen or by a reach of the hand (the move input is ignored): Space typed then neither jumps nor gets him up
	if (const APlayerController* PC = Cast<APlayerController>(GetController()); PC && PC->IsMoveInputIgnored())
	{
		return;
	}
	if (IsSeated())
	{
		if (!SeatLeave || SeatLeave())
		{
			StandUp();
		}
		return;
	}
	// on a ladder Space lets go (ULyudLadderSubsystem); a scripted climb ignores it
	if (const ULyudLadderClimber* Climber = FindClimber(); Climber && Climber->IsOnLadder())
	{
		return;
	}
	Jump();
}

void AHeroCharacter::OnMove(const FInputActionValue& Value)
{
	// as the template, but along the look (the body turns on its own)
	const FVector2D V = Value.Get<FVector2D>();
	// a page is up or something else holds the walk (the controller ignores the move input, but this action still fires):
	// the keys pressed there are the page's (A / D turn the diary's leaves, W / S pick a row in a shop), not the bars and
	// pedals of the bicycle under him nor a climb up the rungs. The walk and the strokes below are held by the controller.
	const APlayerController* HeldPC = Cast<APlayerController>(GetController());
	const bool bMoveHeld = HeldPC && HeldPC->IsMoveInputIgnored();
	if (UHeroBikeComponent* Bike = FindBike(); Bike && Bike->IsOnBike())
	{
		// pedals, brakes and bars
		if (!bMoveHeld)
		{
			Bike->SetMoveInput(V);
		}
		return;
	}
	if (ULyudLadderClimber* Climber = FindClimber(); Climber && Climber->IsPlayerClimbing())
	{
		// W and S climb
		if (!bMoveHeld)
		{
			Climber->SetClimbInput(V.Y);
		}
		return;
	}
	if (IsSeated() && SeatMove)
	{
		SeatMove(V);
		return;
	}
	if (IsSeated())
	{
		// a step gets you up (not a key typed into a screen, nor while a reach holds the hero still)
		if (V.Size() > 0.5f && !bMoveHeld)
		{
			StandUp();
		}
		return;
	}
	// under water the stroke follows the look, up and down too
	if (Swim && Swim->SwimMove(V))
	{
		return;
	}
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(Yaw.RotateVector(FVector::ForwardVector), V.Y);
	AddMovementInput(Yaw.RotateVector(FVector::RightVector), V.X);
}

void AHeroCharacter::OnLook(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	AddControllerYawInput(V.X);
	AddControllerPitchInput(V.Y);
}

void AHeroCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ReadInput(DeltaSeconds);
	UHeroBikeComponent* Bike = FindBike();
	if (Bike && Bike->IsLeading() && Swim && Swim->IsSwimming())
	{
		// walked into deep water with a bicycle by the bars: it is let go (the arms kept to its bars through the strokes)
		Bike->LetGo(true);
	}
	if (bSeatHeld && !IsSeated())
	{
		// the seat went from under him (its actor was destroyed): on his feet again where he is
		LeaveLostSeat();
	}
	if (IsSeated())
	{
		SitGlideT = FMath::Min(1.f, SitGlideT + DeltaSeconds / LyudSitFeel::GlideSeconds);
		KeepSeated();
	}
	else if (bBodyYawHeld)
	{
		SetActorRotation(FRotator(0.f, BodyYaw, 0.f));
	}
	else if (!(Bike && Bike->IsOnBike()))
	{
		TurnBody(DeltaSeconds);
	}
	TickStandGlide(DeltaSeconds);
	// the hips go down once he has mostly turned to face out of the seat (SitFeelModel.h), not while he is still turning
	// round; seated already (from one seat onto another) they stay where they are meanwhile
	const float SitTarget = !IsSeated() ? 0.f : LyudSitFeel::MayLower(SitGlideT) ? 1.f : SitAlpha;
	SitAlpha = FMath::FInterpConstantTo(SitAlpha, SitTarget, DeltaSeconds, LyudSitFeel::LowerRate);
	FeedAnimation(DeltaSeconds);
	// a bicycle moves the body and bends it onto the saddle, pedals and bars (after the animation's state, before it runs)
	if (Bike)
	{
		Bike->HeroTick(DeltaSeconds);
	}
	if (CVarHeroDebugBones.GetValueOnGameThread())
	{
		const FColor Colors[] = { FColor::Red, FColor::Yellow, FColor::Green, FColor::Cyan };
		// the right hand: wrist to the middle knuckle (yellow), thumb base to little finger base (cyan)
		auto BoneAt = [this](const TCHAR* N) { return GetMesh()->GetBoneLocation(N); };
		DrawDebugLine(GetWorld(), BoneAt(TEXT("hand_r")), BoneAt(TEXT("middle_01_r")), FColor::Yellow, false, -1.f, 100, 1.f);
		DrawDebugLine(GetWorld(), BoneAt(TEXT("thumb_01_r")), BoneAt(TEXT("pinky_01_r")), FColor::Cyan, false, -1.f, 100, 1.f);
		DrawDebugLine(GetWorld(), BoneAt(TEXT("middle_01_r")), BoneAt(TEXT("middle_03_r")), FColor::Magenta, false, -1.f, 100, 1.f);
		for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
		{
			int32 K = 0;
			FVector Prev = FVector::ZeroVector;
			for (const TCHAR* B : { TEXT("thigh"), TEXT("calf"), TEXT("foot"), TEXT("ball") })
			{
				const FVector P = GetMesh()->GetBoneLocation(*FString::Printf(TEXT("%s_%s"), B, Side));
				DrawDebugPoint(GetWorld(), P, 14.f, Colors[K], false, -1.f, 100);
				if (K > 0)
				{
					DrawDebugLine(GetWorld(), Prev, P, Colors[K], false, -1.f, 100, 1.5f);
				}
				Prev = P;
				++K;
			}
		}
	}
	const UHeroReachComponent* Reach = FindReach();
	// (nor while the body's step off a seat still lags behind the capsule: that offset is not where the eyes stand)
	if ((!Reach || !Reach->IsBusy()) && StandGlideT >= 1.f)
	{
		StandEyeOffset = GetActorTransform().InverseTransformPosition(EyeLocation());
	}
}

void AHeroCharacter::ReadInput(float DeltaSeconds)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || IsHidden())
	{
		return;
	}
	if (APlayerCameraManager* Cam = PC->PlayerCameraManager)
	{
		Cam->ViewPitchMin = PitchMin;
		Cam->ViewPitchMax = PitchMax;
	}

	// leading a bike by the bars is a walk
	bWantsWalk = IsLeadingBike() || (!PC->IsMoveInputIgnored() && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift)));
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// SpeedScale: SetSpeedScale (ULyudTopiMind slows him in the dunes); WadeScale: SetWadeScale (deep snow)
	Move->MaxWalkSpeed = (bWantsWalk ? WalkSpeed : RunSpeed) * SpeedScale * WadeScale;
	Move->MaxWalkSpeedCrouched = (bWantsWalk ? CrouchCreepSpeed : CrouchSpeed) * SpeedScale * WadeScale;

	if (IsSeated() || IsOnBike() || IsLeadingBike())
	{
		bCrouchToggled = false;
		CrouchAlpha = FMath::FInterpConstantTo(CrouchAlpha, 0.f, DeltaSeconds, 2.2f);
		return;
	}
	// on a ladder the rungs hold the body: taken crouched (the movement is off there, so the crouch could not end) he climbed
	// folded on his haunches, the trunk tipped into the rungs
	if (const ULyudLadderClimber* OnLadder = FindClimber(); OnLadder && OnLadder->IsOnLadder())
	{
		bCrouchToggled = false;
		CrouchAlpha = FMath::FInterpConstantTo(CrouchAlpha, 0.f, DeltaSeconds, 2.2f);
		return;
	}
	// in the water C and Ctrl dive and sink (ULyudSwimComponent): no crouch
	if (Swim && Swim->IsSwimming())
	{
		bCrouchToggled = false;
		if (bIsCrouched)
		{
			UnCrouch();
		}
		CrouchAlpha = FMath::FInterpConstantTo(CrouchAlpha, 0.f, DeltaSeconds, 2.2f);
		return;
	}
	// crouch: C toggles it, Ctrl held crouches while it is down (polled: other systems may read the same keys)
	if (!PC->IsMoveInputIgnored() && PC->WasInputKeyJustPressed(EKeys::C))
	{
		bCrouchToggled = !bCrouchToggled;
	}
	const bool bWantCrouch = bCrouchToggled || (!PC->IsMoveInputIgnored() && (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl)));
	if (bWantCrouch && !bIsCrouched && Move->IsMovingOnGround())
	{
		Crouch();
	}
	else if (!bWantCrouch && bIsCrouched)
	{
		UnCrouch();
	}
	// the body goes down and comes up in about half a second (the capsule changes at once, the mesh stays on the floor)
	CrouchAlpha = FMath::FInterpConstantTo(CrouchAlpha, bIsCrouched ? 1.f : 0.f, DeltaSeconds, 2.2f);
}

void AHeroCharacter::TurnBody(float DeltaSeconds)
{
	// Murmuration: standing still the head and chest take the first ~35 degrees, then the feet step
	// round; moving, the body faces where you look at once (the 8-way clips do the strafing)
	const float LookYaw = GetControlRotation().Yaw;
	const bool bMoving = GetVelocity().Size2D() > 5.f;
	const float Dead = bMoving ? 7.f : 34.f;
	float D = Wrap180(LookYaw - BodyYaw);
	if (FMath::Abs(D) > Dead)
	{
		const float Over = D - FMath::Sign(D) * Dead;
		BodyYaw += Over * FMath::Min(1.f, DeltaSeconds * (bMoving ? 12.f : 5.f));
	}
	if (bMoving)
	{
		BodyYaw += Wrap180(LookYaw - BodyYaw) * FMath::Min(1.f, DeltaSeconds * 15.f);
	}
	BodyYaw = Wrap180(BodyYaw);
	SetActorRotation(FRotator(0.f, BodyYaw, 0.f));
}

void AHeroCharacter::FeedAnimation(float DeltaSeconds)
{
	const FVector Vel = GetVelocity();
	// AnimSpeedScale: SetAnimSpeedScale (ULyudWinterPlay: on skates the strides are slower than the glide)
	const float Speed = Vel.Size2D() * AnimSpeedScale;
	FHeroBodyState S;
	S.Speed = Speed;
	const FVector Local = GetActorRotation().UnrotateVector(Vel);
	S.MoveAngle = Speed > 1.f ? FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) : 0.f;
	Distance += Speed * DeltaSeconds;
	IdleTime += DeltaSeconds;
	const FRotator Look = GetControlRotation();
	S.LookYaw = Wrap180(Look.Yaw - BodyYaw);
	S.LookPitch = Wrap180(Look.Pitch);
	if (Swim)
	{
		// swimming: the body lies along the stroke (pitched), the strokes run by the speed through the water
		S.Swim = Swim->GetBodySwim();
		S.SwimPitch = Swim->GetBodyPitch() * S.Swim;
		const float Through = float(Vel.Size()) / FMath::Max(1.f, Swim->DiveSpeed);
		S.SwimMove = FMath::Clamp(Through * 1.6f, 0.f, 1.f);
		SwimClock += DeltaSeconds * (0.75f + 0.6f * FMath::Clamp(Through, 0.f, 1.2f));
		S.SwimTime = SwimClock;
		S.LookPitch = Wrap180(S.LookPitch - S.SwimPitch);
	}
	S.Distance = Distance;
	S.IdleTime = IdleTime;
	ReachCrouch = FMath::FInterpConstantTo(ReachCrouch, ReachCrouchTarget, DeltaSeconds, 1.6f);
	S.Crouch = FMath::SmoothStep(0.f, 1.f, FMath::Max(CrouchAlpha, ReachCrouch));
	S.Sit = FMath::SmoothStep(0.f, 1.f, SitAlpha);
	// the mesh's origin is SoleDrop over the floor (the soles reach below it)
	S.SeatZ = SeatZ - SoleDrop;
	if (UHeroAnimInstance* Anim = Cast<UHeroAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		Anim->State = S;
	}
}

void AHeroCharacter::SitOn(USceneComponent* Base, const FTransform& InSeatLocal, float InSeatZ)
{
	// a body on a bicycle is the bicycle's (it moves the body and holds its collision off): no seat takes it
	if (!Base || IsOnBike())
	{
		return;
	}
	// a bicycle led by the bars is stood on its stand first: seated, his arms stayed out on its bars and it stood glued to the seat
	if (UHeroBikeComponent* LedBike = FindBike(); LedBike && LedBike->IsLeading())
	{
		LedBike->LetGo(true);
	}
	// a ladder lets go of him first (a seat taken from the rungs: the climb went on placing the body, and its end dropped him
	// through the seat with the movement handed back)
	// (LetGo does nothing unless the climb is his own; the step over the top is still the climb's)
	if (ULyudLadderClimber* Rungs = FindClimber())
	{
		Rungs->LetGo();
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	bCrouchToggled = false;
	// from one seat straight onto another: the first seat's keys do not follow him
	SeatMove = nullptr;
	SeatLeave = nullptr;
	SeatTiltView = -1.f;
	SeatBase = Base;
	StandOffset = FVector(38.f, 0.f, 0.f);
	SeatExit.Reset();
	SeatLocal = InSeatLocal;
	SeatZ = InSeatZ;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->StopMovementImmediately();
	// no walking, no falling: the seat holds the body (KeepSeated each frame, after the seat has moved)
	Move->SetMovementMode(MOVE_None);
	if (!bSeatHeld)
	{
		// what StandUp gives back: remembered once (seated already, the capsule's collision is off and would be "given back" off)
		SeatedCollision = GetCapsuleComponent()->GetCollisionEnabled();
	}
	bSeatHeld = true;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// from where he stands, a step back onto the cushion (eased in KeepSeated); a seat far off (a console's sit from across
	// the room, a load) is taken at once
	const FVector GlideTo = SeatWorld().GetLocation() + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	// (kept in the seat base's frame: on a moving train or cabin a world point is left behind while he sits down)
	SitGlideFrom = Base->GetComponentTransform().InverseTransformPosition(GetActorLocation());
	SitGlideYaw = BodyYaw;
	SitGlideT = FVector::DistSquared(GetActorLocation(), GlideTo) < FMath::Square(220.f) ? 0.f : 1.f;
	KeepSeated();
}

void AHeroCharacter::LeaveLostSeat()
{
	bSeatHeld = false;
	SeatBase.Reset();
	SeatExit.Reset();
	SeatMove = nullptr;
	SeatLeave = nullptr;
	SeatTiltView = -1.f;
	SetActorRotation(FRotator(0.f, BodyYaw, 0.f));      // (upright again after a leaning seat)
	GetCapsuleComponent()->SetCollisionEnabled(SeatedCollision);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->MovementMode == MOVE_None)
	{
		Move->SetMovementMode(MOVE_Falling);
	}
}

void AHeroCharacter::SitOn(USceneComponent* Base, const FTransform& InSeatLocal, float InSeatZ, const FVector& ExitLocal)
{
	SitOn(Base, InSeatLocal, InSeatZ);
	if (IsSeated())
	{
		SeatExit = ExitLocal;
	}
}

void AHeroCharacter::StandUp()
{
	if (!IsSeated())
	{
		return;
	}
	// a step forward off the cushion (or out to the seat's exit), standing on the floor
	const FVector At = GetStandUpSpot();
	const FVector BodyWas = GetActorLocation();
	USceneComponent* WasOn = SeatBase.Get();
	SeatBase.Reset();
	bSeatHeld = false;
	SeatMove = nullptr;
	SeatLeave = nullptr;
	SeatExit.Reset();
	SeatTiltView = -1.f;
	GetCapsuleComponent()->SetCollisionEnabled(SeatedCollision);
	// (upright on his feet, whatever the seat leaned)
	const FVector EyeWas = EyeLocation();
	SetActorLocationAndRotation(At, FRotator(0.f, BodyYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	// within a stride the visible body rises and steps off the cushion over a moment behind the capsule, and the eyes with it
	// (TickStandGlide); a far stand-up spot (an aisle's exit, a cabin's door) is a cut the eyes ease out of
	EndStandGlide(true);
	StandEyeJump = FVector::ZeroVector;
	StandEyeT = 1.f;
	if (FVector::DistSquared2D(BodyWas, At) < FMath::Square(120.f) && !IsOnBike())
	{
		const FTransform Frame = WasOn ? WasOn->GetComponentTransform() : FTransform::Identity;
		StandGlideBase = WasOn;
		StandGlideFrom = Frame.InverseTransformPosition(BodyWas);
		StandGlideTo = Frame.InverseTransformPosition(At);
		StandGlideMeshRest = GetMesh()->GetRelativeLocation();
		StandGlideT = 0.f;
		TickStandGlide(0.f);
	}
	else
	{
		const FVector Jump = EyeWas - EyeLocation();
		StandEyeJump = Jump.SizeSquared() < FMath::Square(240.f) ? Jump : FVector::ZeroVector;
		StandEyeT = StandEyeJump.IsNearlyZero() ? 1.f : 0.f;
	}
}

void AHeroCharacter::EndStandGlide(bool bRestoreMesh)
{
	if (StandGlideT < 1.f && bRestoreMesh)
	{
		GetMesh()->SetRelativeLocation(StandGlideMeshRest);
	}
	StandGlideT = 1.f;
	StandGlideBase.Reset();
}

void AHeroCharacter::TickStandGlide(float DeltaSeconds)
{
	if (StandGlideT >= 1.f)
	{
		return;
	}
	// a crouch (C) or a bicycle sets the mesh's offset itself: theirs from here on. The crouch writes only its height, so
	// the step's part along the floor is given back (or the body stood that far off the capsule for good)
	if (bIsCrouched || IsOnBike())
	{
		if (bIsCrouched && !IsOnBike())
		{
			const FVector Crouched = GetMesh()->GetRelativeLocation();
			GetMesh()->SetRelativeLocation(FVector(StandGlideMeshRest.X, StandGlideMeshRest.Y, Crouched.Z));
		}
		EndStandGlide(false);
		return;
	}
	const USceneComponent* B = StandGlideBase.Get();
	const FTransform Frame = B ? B->GetComponentTransform() : FTransform::Identity;
	const FVector To = Frame.TransformPosition(StandGlideTo);
	// seated again, or something moved him off the stand spot by more than a stride (a teleport, a load, a door's link):
	// the body is where the capsule is, now
	StandGlideT = FMath::Min(1.f, StandGlideT + DeltaSeconds / 0.45f);
	if (IsSeated() || StandGlideT >= 1.f || FVector::DistSquared(GetActorLocation(), To) > FMath::Square(160.f))
	{
		EndStandGlide(true);
		return;
	}
	// what is left of the step: the hips come up off the cushion first (eased out), the feet carry the body forward after
	// (eased in and out), so it reads as rising and stepping off rather than sliding
	const FVector Left = Frame.TransformPosition(StandGlideFrom) - To;
	const float Along = 1.f - LyudMath::Ease(StandGlideT);
	const float Up = FMath::Square(1.f - FMath::Min(1.f, StandGlideT * 1.6f));
	const FVector World(Left.X * Along, Left.Y * Along, Left.Z * Up);
	GetMesh()->SetRelativeLocation(StandGlideMeshRest + GetActorQuat().UnrotateVector(World));
}

FVector AHeroCharacter::GetStandUpSpot() const
{
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (IsSeated())
	{
		const FTransform W = SeatWorld();
		const USceneComponent* B = SeatBase.Get();
		const FVector Floor = SeatExit.IsSet() && B ? B->GetComponentTransform().TransformPosition(*SeatExit) : W.TransformPosition(StandOffset);
		return Floor + FVector(0.f, 0.f, Half + 2.f);
	}
	// on a ladder he climbs himself: at its foot, or where the climb steps off over its top when he is nearer that (saved
	// by the rungs, he loaded hanging in the air there with nothing to hold, and fell)
	if (const ULyudLadderClimber* Climber = FindClimber(); Climber && Climber->IsPlayerClimbing())
	{
		if (const ULyudLadderComponent* OnLadder = Climber->GetLadder(); OnLadder && OnLadder->bInteractive)
		{
			const bool bNearTop = Climber->GetFeetZ() > OnLadder->TopRungZ() * 0.5f;
			const FVector LadderFeet = bNearTop ? OnLadder->ToWorld(OnLadder->TopExit + FVector(0.f, 0.f, OnLadder->TopRungZ() + OnLadder->RungSpacing * 0.5f))
				: OnLadder->ToWorld(FVector(OnLadder->BodyStandoff, 0.f, 0.f));
			return LadderFeet + FVector(0.f, 0.f, Half + 2.f);
		}
	}
	const UHeroBikeComponent* BikeComp = FindBike();
	if (BikeComp && BikeComp->IsOnBike())
	{
		// as UHeroBikeComponent::Release stands him: on the bike's left (its right if the left is a wall); on it, the body
		// stands over the bike's ground point facing its way
		const FRotator R(0.f, GetActorRotation().Yaw, 0.f);
		const FVector Off(-6.f, -40.f, 0.f);
		const FVector Here = GetActorLocation() + FVector(0.f, 0.f, 2.f);
		const FVector Left = Here + R.RotateVector(Off);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HeroStandUpSpot), false, this);
		if (const AActor* Ridden = BikeComp->GetBike())
		{
			Q.AddIgnoredActor(Ridden);
		}
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius(), Half);
		if (const UWorld* World = GetWorld(); World && World->OverlapBlockingTestByChannel(Left, FQuat::Identity, ECC_Pawn, Shape, Q))
		{
			const FVector Right = Here + R.RotateVector(Off * FVector(1.f, -1.f, 1.f));
			if (!World->OverlapBlockingTestByChannel(Right, FQuat::Identity, ECC_Pawn, Shape, Q))
			{
				return Right;
			}
		}
		return Left;
	}
	return GetActorLocation();
}

FTransform AHeroCharacter::SeatWorld() const
{
	const USceneComponent* B = SeatBase.Get();
	return B ? SeatLocal * B->GetComponentTransform() : FTransform::Identity;
}

void AHeroCharacter::KeepSeated()
{
	// the body's origin (the capsule's middle) over the floor under the seat's front edge, facing out of it
	const FTransform W = SeatWorld();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	BodyYaw = W.Rotator().Yaw;
	if (SeatTiltView >= 0.f)
	{
		// a leaning seat (SetSeatTilt): the body rigid in the seat's frame, so it leans with the chair about the cushion
		SetActorLocationAndRotation(W.TransformPosition(FVector(0.f, 0.f, Half)), W.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	FVector At = W.GetLocation() + FVector(0.f, 0.f, Half);
	if (SitGlideT < 1.f)
	{
		// still sitting down: turning round to face out of the seat first, then the step back onto it from where he stood
		// (SitFeelModel.h: a turn and a slide at once read as being carried onto the seat)
		const USceneComponent* GlideBase = SeatBase.Get();
		const FVector GlideFrom = GlideBase ? GlideBase->GetComponentTransform().TransformPosition(SitGlideFrom) : At;
		At = FMath::Lerp(GlideFrom, At, LyudSitFeel::StepShare(SitGlideT));
		BodyYaw = SitGlideYaw + FMath::FindDeltaAngleDegrees(SitGlideYaw, BodyYaw) * LyudSitFeel::TurnShare(SitGlideT);
	}
	SetActorLocationAndRotation(At, FRotator(0.f, BodyYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

FQuat AHeroCharacter::SeatTilt() const
{
	const FTransform W = SeatWorld();
	return W.GetRotation() * FRotator(0.f, W.Rotator().Yaw, 0.f).Quaternion().Inverse();
}

FVector AHeroCharacter::EyeLocation() const
{
	const USkeletalMeshComponent* Body = GetMesh();
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return GetActorLocation() + FVector(0.f, 0.f, 70.f);
	}
	if (EyeBonesMesh.Get() != Asset)
	{
		EyeBonesMesh = Asset;
		EyeBoneL = Body->GetBoneIndex(EyeL);
		EyeBoneR = Body->GetBoneIndex(EyeR);
		// a socket of the same name would win over the bone in GetSocketLocation: such a mesh keeps asking by name
		bEyeSockets = Asset->FindSocket(EyeL) != nullptr || Asset->FindSocket(EyeR) != nullptr;
	}
	if (EyeBoneL == INDEX_NONE)
	{
		return GetActorLocation() + FVector(0.f, 0.f, 70.f);
	}
	if (bEyeSockets || EyeBoneR == INDEX_NONE)
	{
		return 0.5f * (Body->GetSocketLocation(EyeL) + Body->GetSocketLocation(EyeR));
	}
	return 0.5f * (Body->GetBoneTransform(EyeBoneL).GetLocation() + Body->GetBoneTransform(EyeBoneR).GetLocation());
}

FVector AHeroCharacter::StandingEyeLocation() const
{
	return GetActorTransform().TransformPosition(StandEyeOffset);
}

void AHeroCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	// up off a seat and moved on by somebody in the same frame (a station's arrival, a load): the body's step is let go
	// before the eyes are read from it, not a frame later
	if (StandGlideT < 1.f)
	{
		TickStandGlide(0.f);
	}
	OutResult.Location = EyeLocation();
	if (UHeroBikeComponent* Bike = FindBike())
	{
		OutResult.Location = Bike->SmoothEye(OutResult.Location, DeltaTime);
	}
	if (StandEyeT < 1.f)
	{
		// just up off a seat: the eyes ease from where they were on it (StandUp)
		StandEyeT = IsSeated() ? 1.f : FMath::Min(1.f, StandEyeT + DeltaTime / 0.35f);
		OutResult.Location += StandEyeJump * (1.f - FMath::SmoothStep(0.f, 1.f, StandEyeT));
	}
	// the feel of walking in him: a calm part of the step's bob, stairs in a glide, a landing's weight, a ladder's rungs
	FeelCamera(DeltaTime, OutResult);
	const float Behind = CVarHeroViewBehind.GetValueOnGameThread();
	if ((Behind > 0.f) != bHeadShown && GetMesh()->GetSkeletalMeshAsset())
	{
		bHeadShown = Behind > 0.f;
		bHeadShown ? GetMesh()->UnHideBoneByName(HeroCharacterHeadBone) : GetMesh()->HideBoneByName(HeroCharacterHeadBone, PBO_None);
	}
	if (SeatTiltView > 0.f && IsSeated())
	{
		// on a leaning seat the view tips with it, but only SeatTiltView of the way (the look stays the player's own)
		OutResult.Rotation = (FQuat::Slerp(FQuat::Identity, SeatTilt(), SeatTiltView) * OutResult.Rotation.Quaternion()).Rotator();
	}
	if (Behind > 0.f)
	{
		OutResult.Location -= OutResult.Rotation.Vector() * Behind;
	}
	const float Down = -Wrap180(OutResult.Rotation.Pitch);
	ViewZoom = FMath::FInterpTo(ViewZoom, ViewZoomTarget, DeltaTime, 2.f);
	// the player's field of view from the Graphics page, else the hero's own (tests and the benchmark keep the hero's)
	OutResult.FOV = (LyudGraphics::HeroFov(Fov) + FovLookDownExtra * FMath::SmoothStep(40.f, 80.f, Down)) * ViewZoom;
}

void AHeroCharacter::FeelCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	const UWorld* ViewWorld = GetWorld();
	const double Now = ViewWorld ? ViewWorld->GetTimeSeconds() : 0.0;
	// the first view, back from another view target (a bird, the side camera) or after a pause: nothing carried over
	const bool bFresh = FeelTime < 0.0 || Now < FeelTime || Now - FeelTime > 0.25;
	FeelTime = Now;
	const float Dt = FMath::Clamp(DeltaTime, 0.f, 0.1f);
	const UCharacterMovementComponent* Moves = GetCharacterMovement();
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	// the feet, not the capsule's middle: a crouch moves the middle (and the eyes over it), never the feet
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, HalfH);
	const FVector Vel = GetVelocity();
	const float Speed2D = float(Vel.Size2D());
	const uint8 NowMode = Moves ? static_cast<uint8>(Moves->MovementMode.GetValue()) : static_cast<uint8>(MOVE_None);
	const uint8 WasMode = FeelMode;
	const float WasVelZ = FeelVelZ;
	const float DZ = float(Feet.Z - FeelFeetZ);
	FeelMode = NowMode;
	FeelVelZ = float(Vel.Z);
	FeelFeetZ = Feet.Z;
	// a crouch keeps the feet where they are on the ground; should the capsule's change ever move them, it is no step
	const bool bResized = !FMath::IsNearlyEqual(HalfH, FeelHalfH, 0.1f);
	FeelHalfH = HalfH;
	// a teleport, a load, a door's link: a cut, not a glide
	const bool bCut = bFresh || FMath::Abs(DZ) > 80.f;
	const ULyudLadderClimber* Climb = FindClimber();
	// on his own feet: not seated or getting up (SitGlide, StandGlide and StandEyeJump ease those), not on a bicycle (its
	// SmoothEye), not taking to a ladder or leaving it (its rhythm is below)
	const bool bFoot = !IsSeated() && !bSeatHeld && StandGlideT >= 1.f && StandEyeT >= 1.f && !IsOnBike()
		&& !(Climb && Climb->GetWeight() > 0.f);
	const float Motion = LyudMotion::CameraMotion();
	const FVector Eye = OutResult.Location;

	// 1. the step's bob: the eyes over the feet in the body's frame, split by a low pass into the slow movement (kept
	// whole: a crouch, a bend, a look down) and the bob (kept in part); only while walking, so a look round standing still
	// is the bare eyes
	const FQuat BodyQuat = GetActorQuat();
	const FVector Rel = BodyQuat.UnrotateVector(Eye - Feet);
	const FVector2D Raw(Rel.Y, Rel.Z);
	if (bCut || FVector2D::DistSquared(FeelLow, Raw) > FMath::Square(40.f))
	{
		FeelLow = Raw;
		FeelLowVel = FVector2D::ZeroVector;
	}
	else
	{
		// the side's sway comes once a stride (half the bob's rate): its low pass is slower
		FeelLow.X = LyudMotion::Damp(FeelLow.X, Raw.X, FeelLowVel.X, FMath::Max(0.02f, CVarHeroCamSwayFilter.GetValueOnGameThread()), Dt);
		FeelLow.Y = LyudMotion::Damp(FeelLow.Y, Raw.Y, FeelLowVel.Y, FMath::Max(0.02f, CVarHeroCamBobFilter.GetValueOnGameThread()), Dt);
	}
	const float WantWeight = bFoot ? FMath::SmoothStep(20.f, 150.f, Speed2D) : 0.f;
	FeelWeight = bCut ? WantWeight : FMath::FInterpConstantTo(FeelWeight, WantWeight, Dt, 3.f);
	const float KeepUp = FMath::Lerp(1.f, FMath::Clamp(CVarHeroCamBob.GetValueOnGameThread(), 0.f, 1.f) * Motion, FeelWeight);
	const float KeepSide = FMath::Lerp(1.f, FMath::Clamp(CVarHeroCamSway.GetValueOnGameThread(), 0.f, 1.f) * Motion, FeelWeight);
	const float BobSide = FMath::Clamp(float(FeelLow.X - Raw.X) * (1.f - KeepSide), -4.f, 4.f);
	const float BobUp = FMath::Clamp(float(FeelLow.Y - Raw.Y) * (1.f - KeepUp), -5.f, 5.f);
	OutResult.Location += BodyQuat.RotateVector(FVector(0.f, BobSide, BobUp));

	// 2. a stair's step, a kerb: the capsule jumps up (or snaps down) in one frame, the view glides after it. Only what a
	// slope's steady climb can't explain is taken; in the water all of the rise and fall under him (and the way in and out
	// of it) is smoothed
	if (!bFoot || bCut)
	{
		FloorOffset = 0.f;
		FloorOffsetVel = 0.f;
	}
	else
	{
		const bool bWater = NowMode == MOVE_Swimming || WasMode == MOVE_Swimming;
		const float StepTime = FMath::Max(0.f, CVarHeroCamStep.GetValueOnGameThread());
		if (bWater)
		{
			FloorOffset -= DZ;
		}
		else if (NowMode == MOVE_Walking && WasMode == MOVE_Walking && StepTime > 0.f && !bResized)
		{
			const float Allow = 2.5f + 0.25f * Speed2D * Dt;
			FloorOffset -= DZ - FMath::Clamp(DZ, -Allow, Allow);
		}
		const float MaxLag = bWater ? 8.f : FMath::Max(0.f, CVarHeroCamStepMax.GetValueOnGameThread());
		FloorOffset = FMath::Clamp(FloorOffset, -MaxLag, MaxLag);
		FloorOffset = LyudMotion::Damp(FloorOffset, 0.f, FloorOffsetVel, bWater ? CVarHeroCamSwim.GetValueOnGameThread() : StepTime, Dt);
	}
	OutResult.Location.Z += FloorOffset;

	// 3. weight: a landing dips the view by the fall's speed (about 2 cm after a jump on the flat, 5 off two metres, into
	// water a little less) and a stop from a run settles it a centimetre; a critically damped spring, so it bottoms out
	// quickly and comes back without a bounce
	const float LandTime = FMath::Max(0.03f, CVarHeroCamLandTime.GetValueOnGameThread());
	// the spring's kick whose dip bottoms out at 1 cm (x = v t e^(-2t/T): deepest v T / 2e)
	const float Kick = 2.f / LandTime * 2.7182818f;
	const float LandMax = FMath::Max(0.f, CVarHeroCamLandMax.GetValueOnGameThread());
	if (!bFoot || bCut)
	{
		FeelDip = 0.f;
		FeelDipVel = 0.f;
		bFeelSettleArmed = false;
		FeelRecentSpeed = Speed2D;
	}
	else
	{
		if (WasMode == MOVE_Falling && (NowMode == MOVE_Walking || NowMode == MOVE_Swimming))
		{
			const float Depth = FMath::Min(FMath::Max(0.f, (-WasVelZ - 250.f) / 80.f) * CVarHeroCamLand.GetValueOnGameThread(), LandMax);
			FeelDipVel -= Depth * (NowMode == MOVE_Swimming ? 0.6f : 1.f) * Motion * Kick;
			bFeelSettleArmed = false;
		}
		// the speed he had a moment ago (falls slower than he brakes)
		FeelRecentSpeed = FMath::Max(Speed2D, FeelRecentSpeed - 900.f * Dt);
		if (NowMode == MOVE_Walking && Speed2D > 150.f)
		{
			bFeelSettleArmed = true;
		}
		else if (bFeelSettleArmed && NowMode == MOVE_Walking && Speed2D < 15.f)
		{
			bFeelSettleArmed = false;
			FeelDipVel -= CVarHeroCamSettle.GetValueOnGameThread() * FMath::Clamp((FeelRecentSpeed - 60.f) / 440.f, 0.f, 1.f) * Motion * Kick;
		}
		FeelDip = FMath::Max(LyudMotion::Damp(FeelDip, 0.f, FeelDipVel, LandTime, Dt), -(LandMax + 2.f));
	}
	OutResult.Location.Z += FeelDip;
	// the head nods with it a little (0.6 degrees at 5 cm)
	OutResult.Rotation.Pitch += FeelDip * 0.12f;

	// 4. a ladder: the climb swells and eases within each rung (hand over hand), never backwards (the climber's feet rise
	// steadily); taking hold and letting go blend it in and out with the body
	if (Climb && Climb->IsPlayerClimbing())
	{
		if (const ULyudLadderComponent* Rungs = Climb->GetLadder(); Rungs && Rungs->RungSpacing > 1.f)
		{
			const float Phase = (Climb->GetFeetZ() - Rungs->FirstRungZ) / Rungs->RungSpacing;
			const float Amp = Rungs->RungSpacing / UE_TWO_PI * FMath::Clamp(CVarHeroCamRung.GetValueOnGameThread(), 0.f, 0.9f) * Motion
				* FMath::SmoothStep(0.f, 1.f, Climb->GetWeight());
			OutResult.Location.Z -= Amp * FMath::Sin(UE_TWO_PI * FMath::Frac(Phase));
		}
	}

	// 5. a low ceiling, a door's lintel: nothing above lifts the view out of the capsule's top
	const double Top = GetActorLocation().Z + HalfH - 8.0;
	if (OutResult.Location.Z > Eye.Z && OutResult.Location.Z > Top)
	{
		OutResult.Location.Z = FMath::Max(Eye.Z, Top);
	}

	if (CVarHeroCamDebug.GetValueOnGameThread() != 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(int32(0x4CA3), 0.f, FColor::Cyan, FString::Printf(
			TEXT("Camera feel  motion %.2f  weight %.2f  bob side %.2f up %.2f  step %.1f  dip %.2f  mode %d  speed %.0f  (cm)"),
			Motion, FeelWeight, BobSide, BobUp, FloorOffset, FeelDip, int32(NowMode), Speed2D));
	}
}

// --- dev commands for headless checks (offscreen -game runs): reach for a test item, sit down ---
static FAutoConsoleCommandWithWorldAndArgs GHeroTestTake(TEXT("Hero.TestTake"),
	TEXT("Hero.TestTake [forward cm] [up cm from the eyes] [cylinder|cube|sphere|book]: spawns a test item in front of the hero and takes it; ")
	TEXT("the hand takes its shape from the item's own collision"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
		UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
		const FString Kind = Args.Num() > 2 ? Args[2] : TEXT("cylinder");
		const bool bCube = Kind == TEXT("cube") || Kind == TEXT("book");
		const TCHAR* Path = bCube ? TEXT("/Engine/BasicShapes/Cube.Cube") : Kind == TEXT("sphere") ? TEXT("/Engine/BasicShapes/Sphere.Sphere") : TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!Reach || !Mesh)
		{
			return;
		}
		const float Fwd = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 45.f;
		const float Up = Args.Num() > 1 ? FCString::Atof(*Args[1]) : -45.f;
		const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
		const FVector At = Hero->EyeLocation() + Yaw.Vector() * Fwd + FVector(0.f, 0.f, Up) + Yaw.RotateVector(FVector(0.f, 12.f, 0.f));
		AStaticMeshActor* Item = World->SpawnActor<AStaticMeshActor>(At, Yaw + FRotator(0.f, 20.f, 0.f));
		Item->SetMobility(EComponentMobility::Movable);
		Item->GetStaticMeshComponent()->SetStaticMesh(Mesh);
		Item->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// the basic shapes are 1 m: a 7 x 25 cm bottle, an 8 cm cube or apple, a 15 x 21 x 3 cm book
		Item->SetActorScale3D(Kind == TEXT("book") ? FVector(0.15f, 0.21f, 0.03f) : bCube || Kind == TEXT("sphere") ? FVector(0.08f) : FVector(0.07f, 0.07f, 0.25f));
		FReachItem R;
		R.Actor = Item;
		R.Center = At;
		R.Axis = FVector::UpVector;
		R.Front = -Yaw.Vector();
		R.MouthDistance = 12.f;
		Reach->Take(R, []() { UE_LOG(LogTemp, Log, TEXT("Hero.TestTake: stowed")); });
	}));

static FAutoConsoleCommandWithWorld GHeroSit(TEXT("Hero.Sit"), TEXT("Sits the hero down at the nearest AHeroSeat"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		AHeroSeat* Best = nullptr;
		for (TActorIterator<AHeroSeat> It(World); It && Pawn; ++It)
		{
			if (!Best || FVector::Dist(It->GetActorLocation(), Pawn->GetActorLocation()) < FVector::Dist(Best->GetActorLocation(), Pawn->GetActorLocation()))
			{
				Best = *It;
			}
		}
		if (Best)
		{
			Best->StartSit(PC);
		}
	}));

static TWeakObjectPtr<ACameraActor> GHeroSideCamera;
static FAutoConsoleCommandWithWorldAndArgs GHeroSideCam(TEXT("Hero.SideCam"),
	TEXT("Hero.SideCam [right cm] [forward cm] [up cm] [follow] | off: view the hero from a camera beside him (headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			return;
		}
		// seen from outside the hero has his head (the first-person camera hides it)
		USkeletalMeshComponent* Body = Cast<ACharacter>(Pawn) ? Cast<ACharacter>(Pawn)->GetMesh() : nullptr;
		if (Args.Num() > 0 && Args[0] == TEXT("off"))
		{
			if (Body)
			{
				Body->HideBoneByName(HeroCharacterHeadBone, PBO_None);
			}
			PC->SetViewTarget(Pawn);
			return;
		}
		if (Body)
		{
			Body->UnHideBoneByName(HeroCharacterHeadBone);
		}
		const float R = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 200.f;
		const float F = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 120.f;
		const float U = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 30.f;
		const FVector Target = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 30.f;
		const FVector At = Pawn->GetActorLocation() + Pawn->GetActorRightVector() * R + Pawn->GetActorForwardVector() * F + FVector(0.f, 0.f, U);
		// placed once per world (later calls just look through it again), unless asked to follow the hero; a camera left in
		// another world (the editor's, another PIE client's) is not looked through from this one
		if (!GHeroSideCamera.IsValid() || GHeroSideCamera->GetWorld() != World)
		{
			GHeroSideCamera = World->SpawnActor<ACameraActor>(At, (Target - At).Rotation());
		}
		else if (Args.Num() > 3 && Args[3] == TEXT("follow"))
		{
			GHeroSideCamera->SetActorLocationAndRotation(At, (Target - At).Rotation());
		}
		if (GHeroSideCamera.IsValid())
		{
			PC->SetViewTarget(GHeroSideCamera.Get());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GHeroTestDrink(TEXT("Hero.TestDrink"),
	TEXT("Hero.TestDrink [item id, default drink_baikal]: puts the item in the inventory and uses it (the drink animation)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const FName Id(Args.Num() > 0 ? *Args[0] : TEXT("drink_baikal"));
		ULyudInventory* Inv = ULyudInventory::Get(World);
		ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		if (Inv && UI)
		{
			Inv->Add(Id);
			UI->Use(Id);
		}
	}));

static FAutoConsoleCommandWithWorld GHeroDumpBones(TEXT("Hero.DumpBones"), TEXT("Logs the hero's main bones (world, cm) and the capsule (headless checks of the body's pose)"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AHeroCharacter* Hero = PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
		if (!Hero)
		{
			return;
		}
		const USkeletalMeshComponent* Body = Hero->GetMesh();
		const FVector A = Hero->GetActorLocation();
		UE_LOG(LogTemp, Warning, TEXT("HEROBONES yaw %.0f actor %.1f %.1f %.1f half %.1f crouched %d alpha %.2f mesh %.1f %.1f %.1f"), Hero->GetActorRotation().Yaw, A.X, A.Y, A.Z,
			Hero->GetSimpleCollisionHalfHeight(), Hero->bIsCrouched ? 1 : 0, Hero->GetCrouchAlpha(),
			Body->GetComponentLocation().X, Body->GetComponentLocation().Y, Body->GetComponentLocation().Z);
		static bool bListed = false;
		for (int32 I = 0; I < Body->GetNumBones() && !bListed; ++I)
		{
			UE_LOG(LogTemp, Warning, TEXT("HEROBONELIST %d %s <- %s"), I, *Body->GetBoneName(I).ToString(), *Body->GetParentBone(Body->GetBoneName(I)).ToString());
		}
		bListed = true;
		if (const UHeroReachComponent* R = Hero->FindReach(); R && R->HoldWeight() > 0.f)
		{
			const FTransform A2 = Hero->GetActorTransform();
			const FVector F = A2.InverseTransformVectorNoScale(R->HoldFinger()), N = A2.InverseTransformVectorNoScale(R->HoldNormal());
			const FVector W = Body->GetBoneLocation(TEXT("hand_r")), K = Body->GetBoneLocation(TEXT("middle_01_r"));
			const FVector T = Body->GetBoneLocation(TEXT("thumb_01_r")), P = Body->GetBoneLocation(TEXT("pinky_01_r"));
			const FVector Fd = A2.InverseTransformVectorNoScale((K - W).GetSafeNormal());
			const FVector Across = A2.InverseTransformVectorNoScale((T - P).GetSafeNormal());
			UE_LOG(LogTemp, Warning, TEXT("HEROBONES hold w %.2f want finger %s normal %s | bones finger %s thumb-pinky %s"), R->HoldWeight(),
				*F.ToCompactString(), *N.ToCompactString(), *Fd.ToCompactString(), *Across.ToCompactString());
		}
		for (const TCHAR* Name : { TEXT("pelvis"), TEXT("spine_03"), TEXT("head"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"),
			TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("hand_r") })
		{
			// in the hero's own frame: forward, right, up from the capsule's centre
			const FVector P = Hero->GetActorTransform().InverseTransformPositionNoScale(Body->GetBoneLocation(Name, EBoneSpaces::WorldSpace));
			UE_LOG(LogTemp, Warning, TEXT("HEROBONES %s fwd %.1f right %.1f up %.1f"), Name, P.X, P.Y, P.Z);
		}
	}));

#include "North/LyudCampfire.h"

#include "../Transport/LyudMeshKit.h"
#include "Audio/LyudSoundscape.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Doors/LyudDoor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "North/LyudNorthFx.h"
#include "North/NorthModel.h"
#include "NpcDialogue.h"
#include "Plants/GameCalendar.h"
#include "Sky/LyudSky.h"

namespace
{
	const TCHAR* FirePaintPath = TEXT("/Game/Transport/Materials/M_TR_Paint.M_TR_Paint");
	const TCHAR* FireGlowPath = TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow");
	constexpr int32 FireEmbers = 8;
	/** The hero lights or puts out the fire within this distance of it (cm, flat). */
	constexpr float FireReach = 260.f;
}

ALyudCampfire::ALyudCampfire()
{
	PrimaryActorTick.TickInterval = 0.05f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ALyudCampfire::BeginPlay()
{
	Build();
	Super::BeginPlay();
}

void ALyudCampfire::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetPrompt(false);
	if (Crackle)
	{
		// faded and destroyed, or destroyed at once if it is not playing (a FadeOut that never runs left it behind)
		ULyudSoundscapeSubsystem::ReleaseLoop(Crackle, 0.5f);
		Crackle = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ALyudCampfire::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, FirePaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, FireGlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	auto Add = [this](UStaticMesh* Mesh, UMaterialInterface* M, bool bMoving)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(Mesh);
		if (bMoving)
		{
			LyudNorthFx::Lightweight(C);
		}
		else
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetGenerateOverlapEvents(false);
		}
		C->SetLightingChannels(true, true, false);
		if (M)
		{
			for (int32 I = 0; I < C->GetNumMaterials(); I++) C->SetMaterial(I, M);
		}
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		return C;
	};
	TArray<FName> Slots;
	// six charred logs leaning together (the ring of stones is the imported SM_North_Fire_ring)
	FLyudMeshKit L;
	for (int32 I = 0; I < 6; I++)
	{
		const FVector D = FRotator(0.f, I * 60.f + 15.f, 0.f).Vector();
		L.Rod(TEXT("wood"), D * 48.f + FVector(0.f, 0.f, 4.f), D * 6.f + FVector(0.f, 0.f, 52.f), 5.f, 6, true, false);
	}
	CharMat = Paint ? UMaterialInstanceDynamic::Create(Paint, this) : nullptr;
	if (CharMat)
	{
		CharMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.09f, 0.055f, 0.035f));
		CharMat->SetScalarParameterValue(TEXT("Roughness"), 0.92f);
	}
	Logs = Add(L.Build(this, TEXT("CampfireLogs"), Slots), CharMat, false);
	// three tongues of flame, each flickering by its own clock (as the festival bonfire's)
	FlameMat = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
	if (FlameMat)
	{
		FlameMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.42f, 0.08f));
		FlameMat->SetScalarParameterValue(TEXT("Intensity"), LyudFireLight::CampfireFlameEmissive);
	}
	for (int32 I = 0; I < 3; I++)
	{
		FLyudMeshKit F;
		const float H = 50.f + I * 16.f, R = 24.f - I * 4.f;
		const TArray<FVector2D> P = { { 0.f, 0.f }, { R, 8.f }, { R * 0.55f, H * 0.55f }, { 0.f, H } };
		const TArray<FName> M = { TEXT("glow"), TEXT("glow"), TEXT("glow") };
		F.Lathe(FTransform(FRotator(0.f, I * 40.f, 0.f), FVector(FMath::Cos(I * 2.1f) * 6.f, FMath::Sin(I * 2.1f) * 6.f, 6.f)), P, M, 7, false, false);
		UStaticMeshComponent* C = Add(F.Build(this, *FString::Printf(TEXT("CampfireFlame%d"), I), Slots), FlameMat, true);
		C->SetVisibility(false);
		Flames.Add(C);
	}
	// embers: tiny glowing bits rising off the fire
	EmberMat = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
	if (EmberMat)
	{
		EmberMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.35f, 0.05f));
		EmberMat->SetScalarParameterValue(TEXT("Intensity"), LyudFireLight::CampfireEmberEmissive);
	}
	FLyudMeshKit E;
	E.Box(TEXT("glow"), FTransform::Identity, FVector(0.6f, 0.6f, 0.6f), false);
	UStaticMesh* Bit = E.Build(this, TEXT("CampfireEmber"), Slots);
	for (int32 I = 0; I < FireEmbers; I++)
	{
		UStaticMeshComponent* C = Add(Bit, EmberMat, true);
		C->SetVisibility(false);
		EmberParts.Add(C);
	}
	Embers.SetNum(FireEmbers);
	// the light: warm, flickering, no shadows (perf checklist)
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(RootComponent);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetLightColor(FLinearColor(1.f, 0.55f, 0.25f));
	Light->SetAttenuationRadius(LyudFireLight::CampfireRadiusCm);
	Light->SetCastShadows(false);
	// outdoors only, like the sun and the festival's fires: a shadowless light would shine through walls into rooms
	Light->LightingChannels.bChannel0 = false;
	Light->LightingChannels.bChannel1 = true;
	Light->SetRelativeLocation(FVector(0.f, 0.f, LyudFireLight::CampfireLightZ));
	Light->SetVisibility(false);
	Light->RegisterComponent();
	AddInstanceComponent(Light);
}

bool ALyudCampfire::Scheduled(float* SeenHour)
{
	float SunAlt = 10.f;
	FDateTime Now = UGameCalendar::NowIn(GetWorld());
	if (!Sky.IsValid())
	{
		TActorIterator<ALyudSky> It(GetWorld());
		Sky = It ? *It : nullptr;
	}
	if (const ALyudSky* S = Sky.Get())
	{
		SunAlt = S->SunAltitude();
		Now = S->ShownTime();                          // the hour the sky shows, so the fire and the dusk agree
	}
	else
	{
		// no sky: by the clock (8 pm .. 5 am counts as dark)
		const float H = Now.GetHour() + Now.GetMinute() / 60.f;
		SunAlt = (H >= 20.f || H < 5.f) ? -5.f : 10.f;
	}
	const float Hour = Now.GetHour() + Now.GetMinute() / 60.f;
	if (SeenHour)
	{
		*SeenHour = Hour;
	}
	return LyudNorthModel::FireScheduled(bScheduled, SunAlt, Hour, LightSunAltitude, OutHour);
}

void ALyudCampfire::CheckSchedule()
{
	float Hour = 0.f;
	const bool bNow = Scheduled(&Hour);
	const double At = (UGameCalendar::NowIn(GetWorld()) - FDateTime(2000, 1, 1)).GetTotalHours();
	// the evening came or the night ended: the hero's last choice gives way to the schedule. Also when the fire slept
	// through it (the hero far off, a night slept through): he lit it by day, walked to town and came back by day a day
	// later, and it still burned; put it out at night and it was still out the next night
	if (bNow != bScheduled || (ScheduleSeenAt >= 0.0 && LyudNorthModel::FireScheduleChanged(bScheduled, bNow, ScheduleSeenHour, At - ScheduleSeenAt, OutHour)))
	{
		bHeroChose = false;
	}
	bScheduled = bNow;
	ScheduleSeenAt = At;
	ScheduleSeenHour = Hour;
}

void ALyudCampfire::Toggle()
{
	Forced = -1;
	bHeroChose = true;
	bHeroLit = !bLit;
	bLit = bHeroLit;
	if (FireTender.IsValid() && bTendHand && TendFor > 0.f)
	{
		// the hand on its way to the logs: heard when it gets there (TickTend)
		bTendSound = true;
		bTendSoundLit = bLit;
		TendSoundBurn = Burn;
	}
	else
	{
		ToggleHeard(bLit, Burn);
	}
	UE_LOG(LogTemp, Display, TEXT("NORTH campfire %s by the hero"), bLit ? TEXT("lit") : TEXT("put out"));
}

void ALyudCampfire::ToggleHeard(bool bLitNow, float BurnWas)
{
	// before the flames catch or die down: the strike that lights it; the burning logs knocked apart and the hiss of the
	// embers smothered (the hiss alone, a cigarette's, was too small for a fire)
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		const FVector At = GetActorLocation() + FVector(0.f, 0.f, 20.f);
		Scape->PlayEffect(bLitNow ? TEXT("lighter_flick") : TEXT("cig_putout"), At, bLitNow ? 0.8f : 1.f);
		if (!bLitNow && BurnWas > 0.2f)
		{
			Scape->PlayEffect(TEXT("sail_bump_wood"), At, 0.45f);
		}
	}
	// put out while it burned: a gush of white-grey smoke off the smothered embers for a few seconds (it only thinned)
	Smother = !bLitNow && BurnWas > 0.2f ? 4.f : 0.f;
}

bool ALyudCampfire::StartTend(AHeroCharacter* Hero)
{
	if (!Hero || Hero->IsSeated() || Hero->IsHandTaken())
	{
		return false;
	}
	const UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	FireTender = Hero;
	TendFor = 1.1f;
	bTendHand = Reach && !(Reach->HasOverrideHold() && !Reach->OverrideIsFrom(this));
	// down on his heels to the logs (the reach's own crouch, eased by the hero)
	Hero->SetReachCrouch(0.8f);
	return bTendHand;
}

void ALyudCampfire::TickTend(float DeltaTime)
{
	AHeroCharacter* Hero = FireTender.Get();
	if (!Hero)
	{
		TendFor = 0.f;
		bTendHand = false;
		if (bTendSound)
		{
			bTendSound = false;
			ToggleHeard(bTendSoundLit, TendSoundBurn);
		}
		return;
	}
	TendFor -= DeltaTime;
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	const APlayerController* Ctl = Cast<APlayerController>(Hero->GetController());
	const bool bEnds = TendFor <= 0.f || !Reach || !Ctl || Hero->IsHandTaken();
	if (bTendSound && (bEnds || TendFor <= 0.7f))
	{
		// the hand is at the logs (0.4 s: the crouch and the reach's blend), or the tending was cut short: heard now
		bTendSound = false;
		ToggleHeard(bTendSoundLit, TendSoundBurn);
	}
	if (bEnds)
	{
		if (Reach && bTendHand)
		{
			Reach->ClearOverrideHold(this);
		}
		Hero->SetReachCrouch(0.f);
		FireTender.Reset();
		TendFor = 0.f;
		bTendHand = false;
		return;
	}
	if (!bTendHand)
	{
		return;
	}
	// the hand out over the logs (the strike held to the kindling, or the embers raked apart), a hand's span above them,
	// as far as the arm goes; in the eyes' frame turning with the look's yaw
	const FTransform Eyes(FRotator(0.f, Ctl->GetControlRotation().Yaw, 0.f), Hero->EyeLocation());
	FVector Local = Eyes.InverseTransformPosition(GetActorLocation() + FVector(0.f, 0.f, 25.f));
	if (Local.Size() > 62.f)
	{
		Local = Local.GetSafeNormal() * 62.f;
	}
	FHeroHoldPose Pose;
	Pose.Pos = Local;
	Pose.FingerDir = FVector(0.75f, 0.f, -0.65f);
	Pose.PalmNormal = FVector(0.f, -0.3f, -1.f);
	// lighting: the fist closed round the lighter held to the kindling; putting it out: the hand open, raking the logs apart
	Pose.Curl = bLit ? 0.85f : 0.35f;
	Pose.PitchFollow = 0.f;
	Pose.BlendTime = 0.25f;
	Reach->SetOverrideHold(Pose, this, EHeroHoldPriority::Offer);
}

void ALyudCampfire::SetForced(int32 Mode)
{
	Forced = Mode;
	if (Mode < 0)
	{
		bHeroChose = false;
	}
	// wake it up enough to show the change at once when the player is here
	ScheduleTimer = 0.f;
}

void ALyudCampfire::OnGameLoaded_Implementation()
{
	// the hero's choice came back with the schedule it was made under (the clock came back with them): the fire at its level
	// at once, the next schedule check two seconds on (a restored bScheduled equal to the schedule now keeps the choice)
	ScheduleTimer = 2.f;
	bLit = Forced >= 0 ? Forced == 1 : (bHeroChose ? bHeroLit : bScheduled);
	Burn = bLit ? 1.f : 0.f;
	bTendSound = false;
}

void ALyudCampfire::SetAwake(bool bInAwake, bool bInNear)
{
	const bool bWasAwake = bAwake;
	Super::SetAwake(bInAwake, bInNear);
	// near: every frame (E is polled); else the flames' 20 Hz is enough
	SetActorTickInterval(bNear ? 0.f : 0.05f);
	if (bAwake && !bWasAwake)
	{
		// arriving at night finds it burning already: the schedule now, the fire at its level
		ScheduleTimer = 0.f;
		CheckSchedule();
		const bool bWant = Forced >= 0 ? Forced == 1 : (bHeroChose ? bHeroLit : bScheduled);
		bLit = bWant;
		Burn = bWant ? 1.f : 0.f;
	}
	if (!bAwake)
	{
		// (a strike still waiting for the hand is not heard from afar, nor left to hold the fire's level)
		bTendSound = false;
		ShowFire(false);
		SetPrompt(false);
		for (FEmber& Em : Embers)
		{
			Em.Life = -1.f;
		}
		for (UStaticMeshComponent* C : EmberParts)
		{
			C->SetVisibility(false);
		}
	}
	if (!bNear && Crackle)
	{
		// faded and destroyed, or destroyed at once if it is not playing (a FadeOut that never runs left it behind)
		ULyudSoundscapeSubsystem::ReleaseLoop(Crackle, 1.f);
		Crackle = nullptr;
	}
}

void ALyudCampfire::ShowFire(bool bOn)
{
	if (bOn == bFireShown)
	{
		return;
	}
	bFireShown = bOn;
	for (UStaticMeshComponent* C : Flames)
	{
		C->SetVisibility(bOn);
	}
	if (Light)
	{
		Light->SetVisibility(bOn);
		if (!bOn)
		{
			Light->SetIntensity(0.f);
		}
	}
	if (!bOn)
	{
		// Tick stops stepping the embers once the fire is out: the ones in the air would hang there
		for (FEmber& Em : Embers)
		{
			Em.Life = -1.f;
		}
		for (UStaticMeshComponent* C : EmberParts)
		{
			C->SetVisibility(false);
		}
	}
}

void ALyudCampfire::SetPrompt(bool bOn)
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	// up already: again only when another thing took the screen's one line and let it go (the line was gone for good)
	if (bOn == bPrompt && !(bOn && UI && !UI->GetPromptOwner()))
	{
		return;
	}
	bPrompt = bOn;
	bPromptLit = bLit;
	PromptLanguage = LyudText::Language();
	if (UI)
	{
		UI->SetPrompt(this, bOn ? LyudText::Get(bLit ? TEXT("ui.north.fire_out") : TEXT("ui.north.fire_light")) : FText::GetEmpty());
	}
}

void ALyudCampfire::UpdatePrompt()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ACharacter* Hero = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	bool bShow = false;
	// (not from the saddle or with a bicycle led by hand: E there is the bike's, one press got him off or on and lit the fire)
	const AHeroCharacter* Stoker = Cast<AHeroCharacter>(Hero);
	if (Hero && !(UI && UI->IsOpen()) && !(Stoker && (Stoker->IsOnBike() || Stoker->IsLeadingBike())))
	{
		const FVector Me = GetActorLocation();
		const FVector Feet = Hero->GetActorLocation();
		if (FVector::Dist2D(Me, Feet) < FireReach && FMath::Abs(Feet.Z - Me.Z) < 250.f)
		{
			// looking down at it, roughly
			const FVector Eye = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Hero->GetPawnViewLocation();
			bShow = FVector::DotProduct((Me + FVector(0.f, 0.f, 30.f) - Eye).GetSafeNormal(), PC->GetControlRotation().Vector()) > 0.55f;
		}
	}
	// a door in view takes E: no fire offered then, or one press opens it and lights the fire
	if (const ULyudDoorSubsystem* Doors = bShow ? ULyudDoorSubsystem::Get(this) : nullptr; Doors && Doors->DoorInView())
	{
		bShow = false;
	}
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (bShow && bPrompt && UI && (bPromptLit != bLit || !LineOwner || (LineOwner == this && PromptLanguage != LyudText::Language())))
	{
		// the words follow the fire (lit / out) while the prompt stays up, and the language while the line is the fire's
		// (a switch took the slot from whatever other line was up); put back once the slot is free after a door or another
		// prompt borrowed it (the line stayed gone while he stood by the fire)
		bPromptLit = bLit;
		PromptLanguage = LyudText::Language();
		if (ULyudInventoryUI* Ui = ULyudInventoryUI::Get(this))
		{
			Ui->SetPrompt(this, LyudText::Get(bLit ? TEXT("ui.north.fire_out") : TEXT("ui.north.fire_light")));
		}
	}
	SetPrompt(bShow);
	// polled, never consumed: E belongs to several things at once (a talk in front of him keeps it); and only while the fire's
	// line is the one showing (another line up over it, a talk offer or a bench, has that press: one E lit it unseen)
	// (not again while the hand is still at the logs: a quick second E lit it and put it straight out again, the strike
	// never heard)
	if (bShow && !FireTender.IsValid() && !(UI && !UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
	{
		// the hand first (so its sound waits for it), then the fire's change
		StartTend(Cast<AHeroCharacter>(PC->GetPawn()));
		Toggle();
	}
}

void ALyudCampfire::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FireTender.IsValid())
	{
		TickTend(DeltaTime);
	}
	Clock += DeltaTime;
	ScheduleTimer -= DeltaTime;
	if (ScheduleTimer <= 0.f)
	{
		ScheduleTimer = 2.f;
		CheckSchedule();
	}
	bLit = Forced >= 0 ? Forced == 1 : (bHeroChose ? bHeroLit : bScheduled);
	// it takes a few seconds to catch and longer to die down (not before the hand is at the logs: the flames rose, or
	// sank, before the strike or the rake was heard)
	if (!bTendSound)
	{
		Burn = FMath::Clamp(Burn + DeltaTime * (bLit ? 1.f / 3.f : -1.f / 6.f), 0.f, 1.f);
	}
	ShowFire(Burn > 0.01f);
	if (bNear)
	{
		UpdatePrompt();
	}
	else
	{
		SetPrompt(false);
	}
	// the crackle while near and burning
	if (bNear && Burn > 0.2f && !Crackle)
	{
		if (ULyudSoundscapeSubsystem* S = ULyudSoundscapeSubsystem::Get(this))
		{
			// faded in as the flames catch (it came in at full volume in one frame); arriving at a fire already burning it
			// fades in over a moment too
			Crackle = S->AttachLoop(TEXT("north_campfire"), RootComponent, 0.7f, false, 2.f, 0.04f);
		}
	}
	else if (Crackle && (!bNear || Burn < 0.1f))
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(Crackle, 1.5f);
		Crackle = nullptr;
	}
	if (!bFireShown)
	{
		// the embers still in the air go out with the fire (nothing moved them after this: they hung over the dead fire, glowing)
		for (int32 I = 0; I < Embers.Num() && I < EmberParts.Num(); I++)
		{
			if (Embers[I].Life >= 0.f)
			{
				Embers[I].Life = -1.f;
				EmberParts[I]->SetVisibility(false);
			}
		}
		return;
	}
	for (int32 I = 0; I < Flames.Num(); I++)
	{
		const float F = 0.8f + 0.2f * FMath::Sin(Clock * (8.f + I * 2.3f) + I) * FMath::Sin(Clock * (3.3f + I) + I * 2.f);
		Flames[I]->SetRelativeScale3D(FVector(0.85f + 0.15f * F * Burn, 0.85f + 0.15f * F * Burn, F * Burn));
	}
	const float Flick = 0.78f + 0.22f * FMath::Sin(Clock * 11.f) * FMath::Sin(Clock * 4.3f) + 0.05f * FMath::Sin(Clock * 23.f);
	if (Light)
	{
		Light->SetIntensity(LightCandelas * Flick * Burn);
	}
	// the flames and the embers keep their orange as the night's exposure opens (they blew out white with a halo)
	const float OpenEV = Sky.IsValid() ? Sky->GetExposureOpenEV() : 0.f;
	if (FlameMat)
	{
		FlameMat->SetScalarParameterValue(TEXT("Intensity"),
			LyudFireLight::EmissiveFor(LyudFireLight::CampfireFlameEmissive, OpenEV) * (0.8f + 0.2f * Flick));
	}
	if (EmberMat && FMath::Abs(OpenEV - EmberOpenEV) > 0.05f)
	{
		EmberOpenEV = OpenEV;
		EmberMat->SetScalarParameterValue(TEXT("Intensity"), LyudFireLight::EmissiveFor(LyudFireLight::CampfireEmberEmissive, OpenEV));
	}
	// grey smoke into the North's steam pool
	if (ULyudNorthSubsystem* N = ULyudNorthSubsystem::Get(this))
	{
		if (Smother > 0.f)
		{
			// the smothered embers' gush: thicker and whiter than the fire's own smoke, falling off over its seconds
			SmotherDebt += DeltaTime * 7.f * (Smother / 4.f);
			Smother = FMath::Max(0.f, Smother - DeltaTime);
			while (SmotherDebt >= 1.f)
			{
				SmotherDebt -= 1.f;
				if (ALyudNorthSteam* Fx = N->Steam())
				{
					const float A = LyudNorthModel::Rand01(Rng) * 2.f * PI;
					const float R = 25.f * LyudNorthModel::Rand01(Rng);
					Fx->Emit(GetActorLocation() + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 25.f), FVector(FMath::Cos(A) * 20.f, FMath::Sin(A) * 20.f, 140.f),
						45.f, 260.f + 100.f * LyudNorthModel::Rand01(Rng), 0.3f, 4.5f, 20.f, 0.9f, 0.3f, 0.8f);
				}
			}
		}
		SmokeDebt += DeltaTime * 2.5f * Burn;
		while (SmokeDebt >= 1.f)
		{
			SmokeDebt -= 1.f;
			if (ALyudNorthSteam* Fx = N->Steam())
			{
				const float A = LyudNorthModel::Rand01(Rng) * 2.f * PI;
				Fx->Emit(GetActorLocation() + FVector(FMath::Cos(A) * 10.f, FMath::Sin(A) * 10.f, 90.f), FVector(0.f, 0.f, 90.f),
					30.f, 220.f + 80.f * LyudNorthModel::Rand01(Rng), 0.18f, 6.f, 15.f, 0.8f, 0.55f, 0.9f);
			}
		}
	}
	// embers: now and then one jumps off and rises, fading
	for (int32 I = 0; I < Embers.Num() && I < EmberParts.Num(); I++)
	{
		FEmber& Em = Embers[I];
		UStaticMeshComponent* C = EmberParts[I];
		if (Em.Life < 0.f)
		{
			if (Burn > 0.3f && LyudNorthModel::Rand01(Rng) < DeltaTime * 0.8f)
			{
				const float A = LyudNorthModel::Rand01(Rng) * 2.f * PI;
				Em.Pos = FVector(FMath::Cos(A) * 12.f, FMath::Sin(A) * 12.f, 30.f);
				Em.Vel = FVector(FMath::Cos(A) * 15.f, FMath::Sin(A) * 15.f, 90.f + 70.f * LyudNorthModel::Rand01(Rng));
				Em.Age = 0.f;
				Em.Life = 1.2f + 1.3f * LyudNorthModel::Rand01(Rng);
				C->SetVisibility(true);
			}
			continue;
		}
		Em.Age += DeltaTime;
		if (Em.Age >= Em.Life)
		{
			Em.Life = -1.f;
			C->SetVisibility(false);
			continue;
		}
		Em.Vel *= FMath::Exp(-0.6f * DeltaTime);
		Em.Pos += (Em.Vel + FVector(FMath::Sin(Clock * 3.f + I) * 12.f, FMath::Cos(Clock * 2.6f + I) * 12.f, 0.f)) * DeltaTime;
		C->SetRelativeLocation(Em.Pos);
		C->SetRelativeScale3D(FVector(1.f - Em.Age / Em.Life));
	}
}

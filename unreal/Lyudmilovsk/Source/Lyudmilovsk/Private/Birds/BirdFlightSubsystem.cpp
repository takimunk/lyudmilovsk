#include "Birds/BirdFlightSubsystem.h"
#include "Birds/BirdBook.h"

#include "BirdAir.h"
#include "Birds/BirdActor.h"
#include "Birds/BirdPawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "LyudGameMenu.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Birds/BirdSpecies.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/LyudSoundscape.h"
#include "LyudText.h"
#include "Photo/LyudPhoto.h"
#include "Sea/LyudSea.h"
#include "Sound/SoundBase.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudUIStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#if __has_include("Birds/BirdLife.h")
#include "Birds/BirdLife.h"
#define LYUD_HAS_BIRDLIFE 1
#else
#define LYUD_HAS_BIRDLIFE 0
#endif

namespace
{
	TAutoConsoleVariable<int32> CVarForceAnswer(TEXT("lyud.Bird.ForceAnswer"), 0, TEXT("Tests: how a called bird answers (1 look, 2 court, 3 fight, 4 call back; 0 by chance)."));
	TAutoConsoleVariable<int32> CVarQuitAfterLoad(TEXT("lyud.Bird.QuitAfterLoad"), 0, TEXT("1: quit two seconds after a save is loaded (the save test)."));
	const FName SaveKey(TEXT("BirdFlight"));
	const FName BirdFlightSubsystemHeadBone(TEXT("head"));
	/** The hero's view (AHeroCharacter::Fov). */
	constexpr float HeroFov = 90.f;
	/** The portal face's Y in Unreal (tools/world_map.py frame, as ULyudBenchmark's Map). */
	constexpr double BirdFlightSubsystemPortalFaceY = 790.0;

	APlayerController* FirstPC(UWorld* World)
	{
		return World ? World->GetFirstPlayerController() : nullptr;
	}
}

// ------------------------------------------------------------------ scripted flights

/** A scripted flight: steps that set the controls, each until it says it is done or its time is up. */
struct UBirdFlightSubsystem::FScript
{
	struct FCtx
	{
		UBirdFlightSubsystem* Sys = nullptr;
		ABirdPawn* Bird = nullptr;
		APlayerController* PC = nullptr;
		float T = 0.f;           // in this step
		float Dt = 0.f;
		FBirdControls C;
		bool bAim = false;
		FRotator Aim;            // where the "mouse" should turn the gaze (absolute)
		float AimRate = 140.f;   // deg/s, a hand on a mouse
	};
	struct FStep
	{
		float Max = 1.f;
		TFunction<bool(FCtx&)> Run;
	};
	FString Name;
	TArray<FStep> Steps;
	int32 Index = 0;
	float StepT = 0.f;
	float Clock = 0.f;

	void Add(float Max, TFunction<bool(FCtx&)> Run) { Steps.Add({ Max, MoveTemp(Run) }); }

	static TSharedPtr<FScript> Make(const FString& Name);
};

namespace
{
	using FBirdFlightSubsystemCtx = UBirdFlightSubsystem::FScript::FCtx;

	/** The hero on the terrace in front of the club's door, facing the sea (west, +X), and a bird on his hand. */
	void Start(UBirdFlightSubsystem::FScript& S, FName Species, float MapX = 0.f, float MapY = 30.f)
	{
		S.Add(0.1f, [MapX, MapY](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(MapX, MapY, 0.f); return true; });
		S.Add(0.6f, [](FBirdFlightSubsystemCtx&) { return false; });
		S.Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			APawn* HP = X.Sys->GetHero();
			if (!HP && X.PC) HP = X.PC->GetPawn();
			const AHeroCharacter* H = Cast<AHeroCharacter>(HP);
			if (!H || !X.PC) return true;
			const FRotator Yaw(0.f, X.PC->GetControlRotation().Yaw, 0.f);
			const FVector Hand = H->EyeLocation() + Yaw.Vector() * 38.f - FVector(0, 0, 32.f);
			X.Sys->BecomeSpecies(X.PC, Species, Hand, Yaw.Yaw, FVector::ZeroVector, true);
			return true;
		});
		S.Add(UBirdFlightSubsystem::ArrivalSeconds + 0.3f, [](FBirdFlightSubsystemCtx&) { return false; });
	}

	void CVar(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(Value);
	}

	/** Clicking both buttons in a steady rhythm (a player flapping by hand). */
	void Rhythm(FBirdFlightSubsystemCtx& X, float Period)
	{
		const bool Down = FMath::Fmod(X.T, Period) < Period * 0.35f;
		X.C.Left = X.C.Right = Down;
	}
}

TSharedPtr<UBirdFlightSubsystem::FScript> UBirdFlightSubsystem::FScript::Make(const FString& Name)
{
	TSharedPtr<FScript> S = MakeShared<FScript>();
	S->Name = Name;
	TArray<FString> Parts;
	Name.ParseIntoArray(Parts, TEXT(":"));
	const FString Kind = Parts.IsValidIndex(0) ? Parts[0] : Name;
	const FName Species = Parts.IsValidIndex(1) ? FName(*Parts[1]) : FName(TEXT("Starling"));

	if (Kind == TEXT("showcase"))
	{
		// everything once: off the hand, out over the cliff, the wind on the cliff, a look at the wing,
		// rowing, a dive, back to the hero, landing, hopping, home
		Start(*S, Species);
		S->Add(2.6f, [](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.AimRate = 90.f; X.Aim = X.T < 1.3f ? FRotator(-8.f, -70.f, 0.f) : FRotator(-4.f, 0.f, 0.f); return false; });
		S->Add(3.2f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(14.f, 0.f, 0.f); return false; });
		S->Add(25.f, [](FBirdFlightSubsystemCtx& X)
		{
			// out to the cliff edge into the sea wind: flapping in the species' rhythm, then a glide
			X.bAim = true; X.Aim = FRotator(X.Bird->GetAirspeed() > 11.f ? -6.f : 3.f, 0.f, 0.f);
			X.C.Space = X.Bird->GetActorLocation().X < 6000.f || X.Bird->GetAirspeed() < 9.f;
			return X.Bird && X.Bird->GetActorLocation().X > 8600.f;
		});
		S->Add(1.6f, [](FBirdFlightSubsystemCtx& X) { Rhythm(X, 0.32f); X.bAim = true; X.Aim = FRotator(4.f, 20.f, 0.f); return false; });
		S->Add(4.5f, [](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.AimRate = 60.f; X.Aim = FRotator(-2.f, 90.f, 0.f); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X)
		{
			X.bAim = true; X.Aim = FRotator(-2.f, 90.f, 0.f);
			const float A = FMath::Sin(PI * FMath::Clamp(X.T / 3.f, 0.f, 1.f));
			X.Bird->SetFakeHead(FRotator(-12.f * A, -88.f * A, -6.f * A), X.T < 2.95f);
			return false;
		});
		S->Add(1.6f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = FMath::Fmod(X.T, 0.5f) < 0.12f; X.bAim = true; X.Aim = FRotator(-2.f, 110.f, 0.f); return false; });
		S->Add(1.3f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = X.C.Right = true; X.bAim = true; X.Aim = FRotator(-35.f, 150.f, 0.f); return false; });
		S->Add(2.2f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(12.f, 170.f, 0.f); return false; });
		S->Add(20.f, [](FBirdFlightSubsystemCtx& X)
		{
			// home: a spot two metres in front of the hero, braking from twelve metres out
			const APawn* H = X.Sys->GetHero();
			if (!H || !X.Bird) return true;
			const FVector Spot = H->GetActorLocation() + H->GetActorForwardVector() * 250.f - FVector(0, 0, 80.f);
			const FVector To = Spot - X.Bird->GetActorLocation();
			X.bAim = true; X.AimRate = 160.f;
			X.Aim = To.Rotation();
			X.Aim.Pitch = FMath::Clamp(X.Aim.Pitch, To.Size2D() > 2500.f && To.Z > -300.f ? 2.f : -30.f, 20.f);
			X.C.Space = To.Size() > 1800.f && (X.Bird->GetAirspeed() < 10.f || FMath::Fmod(X.T, 3.f) < 1.2f);
			X.C.Shift = To.Size() < 1200.f;
			return X.Bird->GetMode() == EBirdMode::Ground;
		});
		S->Add(4.f, [](FBirdFlightSubsystemCtx& X)
		{
			X.C.Move = X.T < 1.4f ? FVector2D(0, 1) : FVector2D::ZeroVector;
			X.C.Peck = FMath::Abs(X.T - 1.9f) < X.Dt * 0.5f || FMath::Abs(X.T - 2.6f) < X.Dt * 0.5f;
			X.bAim = true; X.AimRate = 100.f;
			X.Aim = X.T < 3.f ? FRotator(-10.f, X.Bird->GetActorRotation().Yaw + (X.T < 1.4f ? 0.f : 70.f), 0.f) : FRotator(10.f, 180.f, 0.f);
			return false;
		});
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.C.Return = true; return X.Bird->GetMode() == EBirdMode::Leaving; });
		S->Add(3.5f, [](FBirdFlightSubsystemCtx& X) { return X.Bird == nullptr; });
	}
	else if (Kind == TEXT("ridge"))
	{
		// hands off in front of the sea cliff, along it: the cliff wind should hold the bird up
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const FVector At(10500.f, BirdFlightSubsystemPortalFaceY + 3000.f, 0.f);
			X.Sys->BecomeSpecies(X.PC, Species, At + FVector(0, 0, FBirdAir::SeaZ + 4500.f), 90.f, FVector(0, 1000.f, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-3.f, 90.f, 0.f));
			return true;
		});
		S->Add(30.f, [](FBirdFlightSubsystemCtx& X)
		{
			X.bAim = true; X.Aim = FRotator(-3.f, 90.f, 0.f);
			if (FMath::Fmod(X.T, 1.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD ridge t=%.0f %s z=%.1f m"), X.T, *X.Bird->DebugLine(), X.Bird->GetActorLocation().Z / 100.f);
			return false;
		});
	}
	else if (Kind == TEXT("stoop"))
	{
		// high over the sea off the cliff, hands off: a glide, a look straight down (the wings fold by themselves and the
		// bird falls as fast as its kind does), a look back to level (they open, it pulls out), a look up (the speed
		// zooms back into height on spread wings)
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const FVector At(26000.f, BirdFlightSubsystemPortalFaceY + 3000.f, FBirdAir::SeaZ + 42000.f);
			X.Sys->BecomeSpecies(X.PC, Species, At, 90.f, FVector(0, 1200.f, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-3.f, 90.f, 0.f));
			return true;
		});
		auto Log = [](FBirdFlightSubsystemCtx& X, const TCHAR* Phase)
		{
			if (X.Bird && FMath::Fmod(X.T, 0.5f) < X.Dt)
			{
				UE_LOG(LogTemp, Warning, TEXT("BIRD stoop %s t=%.1f z=%.0f m %s"), Phase, X.T, (X.Bird->GetActorLocation().Z - FBirdAir::SeaZ) / 100.f, *X.Bird->DebugLine());
			}
		};
		S->Add(3.f, [Log](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.Aim = FRotator(-3.f, 90.f, 0.f); Log(X, TEXT("glide")); return false; });
		S->Add(25.f, [Log](FBirdFlightSubsystemCtx& X)
		{
			X.bAim = true; X.Aim = FRotator(-78.f, 90.f, 0.f); Log(X, TEXT("dive"));
			// (out in time: the faster it falls, the more room the pull-out needs)
			return !X.Bird || X.Bird->GetActorLocation().Z - FBirdAir::SeaZ < 6000.f + X.Bird->GetAirspeed() * 180.f;
		});
		S->Add(3.f, [Log](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.AimRate = 220.f; X.Aim = FRotator(0.f, 90.f, 0.f); Log(X, TEXT("pull-out")); return false; });
		S->Add(7.f, [Log](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.Aim = FRotator(32.f, 90.f, 0.f); Log(X, TEXT("zoom")); return false; });
		S->Add(4.f, [Log](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.Aim = FRotator(-4.f, 90.f, 0.f); Log(X, TEXT("glide")); return false; });
	}
	else if (Kind == TEXT("styles"))
	{
		// each flight style from behind: flapping by Space, a glide, an oar turn
		static const TCHAR* Ids[] = { TEXT("HouseSparrow"), TEXT("Goldfinch"), TEXT("GreatTit"), TEXT("Starling"), TEXT("SongThrush"), TEXT("FeralPigeon"),
		                              TEXT("Rook"), TEXT("Magpie"), TEXT("HerringGull"), TEXT("CommonSwift"), TEXT("BarnSwallow"), TEXT("Cormorant"),
		                              TEXT("WhiteTailedEagle"), TEXT("BlackBrowedAlbatross"), TEXT("GreyHeron") };
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); CVar(TEXT("lyud.Bird.ChaseCam"), 1); return true; });
		for (const TCHAR* Id : Ids)
		{
			const FName Sp(Id);
			S->Add(0.1f, [Sp](FBirdFlightSubsystemCtx& X)
			{
				X.Sys->ReturnToHero(true);
				X.Sys->BecomeSpecies(X.PC, Sp, FVector(2000.f, BirdFlightSubsystemPortalFaceY + 3000.f, 2500.f), 0.f, FVector(1000.f, 0, 0), false, nullptr, true);
				X.PC->SetControlRotation(FRotator(0.f, 0.f, 0.f));
				return true;
			});
			S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(2.f, 0.f, 0.f); return false; });
			S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.bAim = true; X.Aim = FRotator(-6.f, 0.f, 0.f); return false; });
			S->Add(1.2f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = FMath::Fmod(X.T, 0.6f) < 0.12f; return false; });
		}
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->ReturnToHero(true); CVar(TEXT("lyud.Bird.ChaseCam"), 0); return true; });
	}
	else if (Kind == TEXT("pose"))
	{
		// the bird held still in the air: round it from outside, then its own wings from its eye
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			X.Sys->ReturnToHero(true);
			X.Sys->BecomeSpecies(X.PC, Species, FVector(0.f, 0.f, 600.f), 0.f, FVector(1000.f, 0, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator::ZeroRotator);
			CVar(TEXT("lyud.Bird.Freeze"), 1); CVar(TEXT("lyud.Bird.ChaseCam"), 1); CVar(TEXT("lyud.Bird.ChasePitch"), 12); CVar(TEXT("lyud.Bird.ChaseDist"), 0.6f);
			return true;
		});
		S->Add(4.f, [](FBirdFlightSubsystemCtx& X) { CVar(TEXT("lyud.Bird.ChaseYaw"), X.T / 4.f * 360.f); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; CVar(TEXT("lyud.Bird.ChaseYaw"), X.T / 3.f * 180.f); return false; });
		S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = X.C.Right = true; CVar(TEXT("lyud.Bird.ChaseYaw"), 90.f); return false; });
		S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Shift = true; CVar(TEXT("lyud.Bird.ChaseYaw"), 60.f); return false; });
		S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = X.T > 0.2f && X.T < 0.3f; CVar(TEXT("lyud.Bird.ChaseYaw"), 180.f); CVar(TEXT("lyud.Bird.ChasePitch"), 25); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { CVar(TEXT("lyud.Bird.ChaseCam"), 0); X.Bird->SetFakeHead(FRotator(-30.f, -95.f, 0.f), true); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.Bird->SetFakeHead(FRotator(-30.f, -95.f, 0.f), true); return false; });
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.Bird->SetFakeHead(FRotator(-70.f, 0.f, 0.f), true); return false; });
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.Bird->SetFakeHead(FRotator(-10.f, 100.f, 0.f), true); return false; });
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.Bird->SetFakeHead(FRotator::ZeroRotator, false); return false; });
		S->Add(0.1f, [](FBirdFlightSubsystemCtx&) { CVar(TEXT("lyud.Bird.Freeze"), 0); CVar(TEXT("lyud.Bird.ChaseYaw"), 0); CVar(TEXT("lyud.Bird.ChaseDist"), 1); CVar(TEXT("lyud.Bird.ChasePitch"), 12); return true; });
	}
	else if (Kind == TEXT("savetest"))
	{
		// G7: save as a bird in the air, load, and be that bird again where it was (the log says)
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			X.Sys->PlaceHero(0.f, 30.f, 0.f);
			const APawn* H = X.PC ? X.PC->GetPawn() : nullptr;
			if (!H) return true;
			X.Sys->BecomeSpecies(X.PC, Species, H->GetActorLocation() + FVector(300.f, 0.f, 400.f), 0.f, FVector(900.f, 0, 0), false, nullptr, true);
			return true;
		});
		S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; return false; });
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X)
		{
			UE_LOG(LogTemp, Warning, TEXT("BIRD saving as %s at %s, hero at %s"), *X.Bird->GetSpecies().ToString(), *X.Bird->FeetLocation().ToCompactString(),
				X.Sys->GetHero() ? *X.Sys->GetHero()->GetActorLocation().ToCompactString() : TEXT("-"));
			GEngine->Exec(X.Sys->GetWorld(), TEXT("lyud.Save birdflight_test"));
			return true;
		});
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { CVar(TEXT("lyud.Bird.QuitAfterLoad"), 1); GEngine->Exec(X.Sys->GetWorld(), TEXT("lyud.Load 0")); return true; });
	}
	else if (Kind == TEXT("water"))
	{
		// over the sea low and slow: settle on the water, paddle, patter off it (swans) and fly
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			X.Sys->BecomeSpecies(X.PC, Species, FVector(40000.f, BirdFlightSubsystemPortalFaceY + 3000.f, FBirdAir::SeaZ + 300.f), 0.f, FVector(900.f, 0, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-15.f, 0.f, 0.f));
			return true;
		});
		S->Add(8.f, [](FBirdFlightSubsystemCtx& X) { X.C.Shift = true; X.bAim = true; X.Aim = FRotator(-15.f, 0.f, 0.f); return X.Bird->GetMode() == EBirdMode::Swimming; });
		S->Add(4.f, [](FBirdFlightSubsystemCtx& X) { X.C.Move = FVector2D(0.f, 1.f); X.bAim = true; X.Aim = FRotator(-5.f, 60.f, 0.f); return false; });
		S->Add(10.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(8.f, 60.f, 0.f); return X.Bird->GetMode() == EBirdMode::Air && X.Bird->GetActorLocation().Z > FBirdAir::SeaZ + 400.f; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; return false; });
	}
	else if (Kind == TEXT("drown"))
	{
		// a land bird into the sea: the hero is in the water there and swims; ashore he can call the bird back
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			X.Sys->BecomeSpecies(X.PC, Species, FVector(40000.f, BirdFlightSubsystemPortalFaceY + 3000.f, FBirdAir::SeaZ + 300.f), 0.f, FVector(900.f, 0, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-30.f, 0.f, 0.f));
			return true;
		});
		S->Add(10.f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = X.C.Right = true; X.bAim = true; X.Aim = FRotator(-40.f, 0.f, 0.f); return X.Bird == nullptr; });
		S->Add(4.f, [](FBirdFlightSubsystemCtx& X)
		{
			if (FMath::Fmod(X.T, 1.f) < X.Dt && X.Sys->GetHero())
			{
				const ACharacter* H = Cast<ACharacter>(X.Sys->GetHero());
				UE_LOG(LogTemp, Warning, TEXT("BIRD hero at %s swimming %d"), *X.Sys->GetHero()->GetActorLocation().ToCompactString(),
					H && H->GetCharacterMovement() ? (int32)H->GetCharacterMovement()->IsSwimming() : -1);
			}
			return false;
		});
	}
	else if (Kind == TEXT("tire"))
	{
		// Space held level until the wings are spent: the bird must glide down
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			X.Sys->BecomeSpecies(X.PC, Species, FVector(-20000.f, BirdFlightSubsystemPortalFaceY + 60000.f, 3000.f), 90.f, FVector(0, 900.f, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(0.f, 90.f, 0.f));
			return true;
		});
		S->Add(120.f, [](FBirdFlightSubsystemCtx& X)
		{
			X.C.Space = true; X.bAim = true; X.Aim = FRotator(2.f, 90.f, 0.f);
			if (FMath::Fmod(X.T, 5.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD tire t=%.0f energy %.2f z=%.0f"), X.T, X.Bird ? X.Bird->GetEnergy() : -1.f, X.Bird ? X.Bird->GetActorLocation().Z : 0.f);
			return !X.Bird || X.Bird->GetEnergy() < 0.01f;
		});
	}
	else if (Kind == TEXT("magnet"))
	{
		// over the upland's forest, then Q held: pulled onto the nearest twig or treetop; off again, Q onto the next
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const FVector At(-6000.f, BirdFlightSubsystemPortalFaceY - 9000.f, 0.f);
			FBirdAir A; A.Init(X.Sys->GetWorld());
			X.Sys->BecomeSpecies(X.PC, Species, At + FVector(0, 0, A.GroundZ(FVector2D(At)) + 2500.f), -100.f, FVector(-200.f, -1000.f, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-20.f, -100.f, 0.f));
			return true;
		});
		for (int32 K = 0; K < 3; K++)
		{
			S->Add(15.f, [](FBirdFlightSubsystemCtx& X)
			{
				X.C.Magnet = true;
				if (FMath::Fmod(X.T, 1.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD magnet t=%.0f %s at %s"), X.T, *X.Bird->DebugLine().Left(60), *X.Bird->GetActorLocation().ToCompactString());
				return X.Bird->GetMode() == EBirdMode::Ground;
			});
			S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { if (FMath::Fmod(X.T, 1.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD perched at %s"), *X.Bird->FeetLocation().ToCompactString()); return false; });
			S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(10.f, -100.f + 60.f * FMath::FRand(), 0.f); return false; });
		}
	}
	else if (Kind == TEXT("perch"))
	{
		// Q onto a branch of the upland's forest; the feet checked against the branch's surface (within 1 cm), then the
		// feet seen from the eye and from beside; off again and onto another branch
		auto Check = [](FBirdFlightSubsystemCtx& X)
		{
			FVector Axis, Dir;
			float R = 0.f;
			ABirdActor* A = X.Bird->GetOutsideBody();
			if (!X.Bird->GetGrip(Axis, Dir, R) || !A)
			{
				UE_LOG(LogTemp, Warning, TEXT("BIRDPERCH no branch: %s at %s"), *X.Bird->DebugLine().Left(60), *X.Bird->FeetLocation().ToCompactString());
				return;
			}
			float Worst = 0.f;
			FString Line;
			for (const TCHAR* B : { TEXT("toes_L"), TEXT("toetip_L"), TEXT("hallux_L"), TEXT("halluxtip_L"), TEXT("toes_R"), TEXT("toetip_R"), TEXT("hallux_R"), TEXT("halluxtip_R") })
			{
				const FVector P = A->GetBoneWorld(B);
				if (P.IsZero()) continue;
				const float D = FMath::PointDistToLine(P, Dir, Axis) - R;
				Worst = FMath::Max(Worst, FMath::Abs(D));
				Line += FString::Printf(TEXT(" %s %.2f"), B, D);
			}
			const float Feet = FMath::PointDistToLine(A->GetActorLocation(), Dir, Axis) - R;
			Worst = FMath::Max(Worst, FMath::Abs(Feet));
			UE_LOG(LogTemp, Warning, TEXT("BIRDPERCH branch r=%.2f cm at %s; feet %.2f;%s -> worst %.2f cm %s"), R, *Axis.ToCompactString(), Feet, *Line, Worst,
				Worst <= 1.f ? TEXT("PASS") : TEXT("FAIL"));
		};
		auto Mark = [](FBirdFlightSubsystemCtx& X, const TCHAR* Name, float Len)
		{
			if (X.T + X.Dt >= Len) UE_LOG(LogTemp, Warning, TEXT("BIRD fpv %s frame %d"), Name, X.Sys->GetRecordFrame());
		};
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const FVector At(-6000.f, BirdFlightSubsystemPortalFaceY - 9000.f, 0.f);
			FBirdAir A; A.Init(X.Sys->GetWorld());
			X.Sys->BecomeSpecies(X.PC, Species, At + FVector(0, 0, A.GroundZ(FVector2D(At)) + 2500.f), -100.f, FVector(-200.f, -1000.f, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-20.f, -100.f, 0.f));
			return true;
		});
		for (int32 K = 0; K < 2; K++)
		{
			S->Add(20.f, [](FBirdFlightSubsystemCtx& X)
			{
				X.C.Magnet = true;
				if (FMath::Fmod(X.T, 1.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD magnet t=%.0f %s at %s"), X.T, *X.Bird->DebugLine().Left(60), *X.Bird->GetActorLocation().ToCompactString());
				return X.Bird->GetMode() == EBirdMode::Ground;
			});
			S->Add(1.5f, [Mark, K](FBirdFlightSubsystemCtx& X) { Mark(X, K == 0 ? TEXT("perch1_landed") : TEXT("perch2_landed"), 1.5f); return false; });
			S->Add(0.05f, [Check](FBirdFlightSubsystemCtx& X) { Check(X); return true; });
			S->Add(2.f, [Mark, K](FBirdFlightSubsystemCtx& X)
			{
				X.Bird->SetFakeHead(FRotator(-75.f, 0.f, 0.f) * FMath::SmoothStep(0.f, 1.f, X.T), true);
				Mark(X, K == 0 ? TEXT("perch1_fp_down") : TEXT("perch2_fp_down"), 2.f);
				return false;
			});
			S->Add(2.f, [Mark, K](FBirdFlightSubsystemCtx& X)
			{
				X.Bird->SetFakeHead(FRotator::ZeroRotator, false);
				CVar(TEXT("lyud.Bird.ChaseCam"), 1); CVar(TEXT("lyud.Bird.ChaseDist"), 0.22f); CVar(TEXT("lyud.Bird.ChasePitch"), 8); CVar(TEXT("lyud.Bird.ChaseYaw"), 90);
				Mark(X, K == 0 ? TEXT("perch1_side") : TEXT("perch2_side"), 2.f);
				return false;
			});
			S->Add(2.f, [Mark, K](FBirdFlightSubsystemCtx& X)
			{
				CVar(TEXT("lyud.Bird.ChaseYaw"), 30); CVar(TEXT("lyud.Bird.ChasePitch"), -12);
				Mark(X, K == 0 ? TEXT("perch1_below") : TEXT("perch2_below"), 2.f);
				return false;
			});
			S->Add(0.05f, [Check](FBirdFlightSubsystemCtx& X)
			{
				Check(X);
				CVar(TEXT("lyud.Bird.ChaseCam"), 0); CVar(TEXT("lyud.Bird.ChaseDist"), 1); CVar(TEXT("lyud.Bird.ChasePitch"), 12); CVar(TEXT("lyud.Bird.ChaseYaw"), 0);
				return true;
			});
			S->Add(1.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(15.f, -100.f + 120.f * FMath::FRand(), 0.f); return false; });
		}
	}
	else if (Kind == TEXT("call"))
	{
		// on the ground among birds of the kind (lyud.Birds.SpawnNear puts them there): call, three times
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const APawn* H = X.PC ? X.PC->GetPawn() : nullptr;
			if (!H) return true;
			const FVector At = H->GetActorLocation() + FVector(300.f, 0.f, 0.f);
			for (int32 K = 0; K < 3; K++)
			{
				GEngine->Exec(X.Sys->GetWorld(), *FString::Printf(TEXT("lyud.Birds.SpawnNear %s %.0f %.0f %.0f"), *Species.ToString(), At.X + 60.f + 40.f * K, At.Y - 40.f + 40.f * K, At.Z - 90.f));
			}
			X.Sys->BecomeSpecies(X.PC, Species, At - FVector(0, 0, 95.f), 0.f, FVector::ZeroVector, true, nullptr, true);
			return true;
		});
		for (int32 K = 0; K < 3; K++)
		{
			S->Add(8.f, [](FBirdFlightSubsystemCtx& X) { X.C.Call = X.T < X.Dt * 1.5f; if (FMath::Fmod(X.T, 1.f) < X.Dt) UE_LOG(LogTemp, Warning, TEXT("BIRD call t=%.0f energy %.2f note %s"), X.T, X.Bird->GetEnergy(), *X.Bird->GetNote()); return false; });
		}
	}
	else if (Kind == TEXT("fpv"))
	{
		// the first-person view held still: ahead, a wing, down at the breast, a beat; then standing on the ground.
		// "BIRD fpv <view> frame <n>" marks the frame to look at
		S->Add(0.1f, [](FBirdFlightSubsystemCtx& X) { X.Sys->PlaceHero(0.f, 30.f, 0.f); return true; });
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const APawn* H = X.PC ? X.PC->GetPawn() : nullptr;
			const FVector At = (H ? H->GetActorLocation() : FVector::ZeroVector) + FVector(400.f, 0.f, 500.f);
			X.Sys->BecomeSpecies(X.PC, Species, At, 0.f, FVector(1000.f, 0, 0), false, nullptr, true);
			X.PC->SetControlRotation(FRotator(-5.f, 0.f, 0.f));
			CVar(TEXT("lyud.Bird.Freeze"), 1);
			return true;
		});
		struct FView { const TCHAR* Name; FRotator Head; bool bBeat; };
		auto Hold = [](FBirdFlightSubsystemCtx& X, const FView& V, float Len)
		{
			X.C.Space = V.bBeat;
			const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(X.T / (Len * 0.5f), 0.f, 1.f));
			X.Bird->SetFakeHead(V.Head * A, true);
			if (X.T + X.Dt >= Len)
			{
				// where the eye is on the body (cm: forward, right, up from between the feet), to check the neck
				const ABirdActor* OB = X.Bird->GetOutsideBody();
				const FVector Eye = OB ? OB->GetActorTransform().InverseTransformPositionNoScale(OB->GetEyeTransform().GetLocation()) : FVector::ZeroVector;
				UE_LOG(LogTemp, Warning, TEXT("BIRD fpv %s frame %d eye %s"), V.Name, X.Sys->GetRecordFrame(), *Eye.ToCompactString());
			}
			return false;
		};
		for (const FView V : { FView{ TEXT("air_ahead"), FRotator::ZeroRotator, false }, FView{ TEXT("air_side"), FRotator(-15.f, -85.f, 0.f), false },
		                        FView{ TEXT("air_down"), FRotator(-70.f, 0.f, 0.f), false }, FView{ TEXT("air_beat"), FRotator::ZeroRotator, true } })
		{
			S->Add(2.f, [V, Hold](FBirdFlightSubsystemCtx& X) { return Hold(X, V, 2.f); });
		}
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			CVar(TEXT("lyud.Bird.Freeze"), 0);
			X.Bird->SetFakeHead(FRotator::ZeroRotator, false);
			X.Sys->ReturnToHero(true);
			return true;
		});
		S->Add(0.3f, [](FBirdFlightSubsystemCtx&) { return false; });
		S->Add(0.1f, [Species](FBirdFlightSubsystemCtx& X)
		{
			const APawn* H = X.PC ? X.PC->GetPawn() : nullptr;
			if (!H) return true;
			const FVector At = H->GetActorLocation() + FVector(300.f, 0.f, 0.f);
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdFpv), false, H);
			const FVector Ground = X.Sys->GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 100.f), At - FVector(0, 0, 500.f), ECC_Visibility, Q) ? Hit.ImpactPoint : At - FVector(0, 0, 95.f);
			X.Sys->BecomeSpecies(X.PC, Species, Ground, 0.f, FVector::ZeroVector, true, nullptr, true);
			X.PC->SetControlRotation(FRotator(-5.f, 0.f, 0.f));
			return true;
		});
		S->Add(0.5f, [](FBirdFlightSubsystemCtx&) { return false; });
		for (const FView V : { FView{ TEXT("ground_ahead"), FRotator::ZeroRotator, false }, FView{ TEXT("ground_down"), FRotator(-65.f, 0.f, 0.f), false },
		                        FView{ TEXT("ground_side"), FRotator(-10.f, 90.f, 0.f), false } })
		{
			S->Add(2.f, [V, Hold](FBirdFlightSubsystemCtx& X) { return Hold(X, V, 2.f); });
		}
	}
	else if (Kind == TEXT("look"))
	{
		// perched on the hand: the wing, the breast and the feet up close, from the bird's eye
		Start(*S, Species);
		S->Add(1.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = X.T < 0.05f; return false; });
		S->Add(2.5f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; X.bAim = true; X.Aim = FRotator(8.f, 0.f, 0.f); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { X.C.Space = true; const float A = FMath::Sin(PI * FMath::Clamp(X.T / 3.f, 0.f, 1.f)); X.Bird->SetFakeHead(FRotator(-25.f * A, -95.f * A, 0.f), X.T < 2.95f); return false; });
		S->Add(3.f, [](FBirdFlightSubsystemCtx& X) { const float A = FMath::Sin(PI * FMath::Clamp(X.T / 3.f, 0.f, 1.f)); X.Bird->SetFakeHead(FRotator(-20.f * A, 100.f * A, 0.f), X.T < 2.95f); return false; });
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.C.Left = X.C.Right = true; return false; });
		S->Add(2.f, [](FBirdFlightSubsystemCtx& X) { X.C.Shift = true; return false; });
	}
	else
	{
		return nullptr;
	}
	return S;
}

// ------------------------------------------------------------------ the subsystem

UBirdFlightSubsystem* UBirdFlightSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UBirdFlightSubsystem>() : nullptr;
}

bool UBirdFlightSubsystem::IsBird(const UObject* WorldContext)
{
	const UBirdFlightSubsystem* S = Get(WorldContext);
	return S && S->Bird.IsValid();
}

ABirdPawn* UBirdFlightSubsystem::GetBird() const
{
	return Bird.Get();
}

bool UBirdFlightSubsystem::BecomeBird(APlayerController* PC, int32 BirdId)
{
	UBirdFlightSubsystem* S = PC ? Get(PC) : nullptr;
	if (!S || S->Bird.IsValid())
	{
		return false;
	}
#if LYUD_HAS_BIRDLIFE
	UBirdLifeSubsystem* Life = PC->GetWorld()->GetSubsystem<UBirdLifeSubsystem>();
	FBirdLifeInfo Info;
	if (!Life || !Life->GetBird(BirdId, Info))
	{
		return false;
	}
	AActor* Actor = Life->ClaimBird(BirdId);
	// a bird that has just eaten from the palm stands on it (the palm is Info.Location), even if bird life still
	// gives it a little speed from the approach
	const bool bStanding = Info.Activity == EBirdActivity::Eat || Info.Activity == EBirdActivity::Approach || Info.Activity == EBirdActivity::Perch
		|| Info.Activity == EBirdActivity::Peck || Info.Velocity.Size() < 30.f;
	// standing (on the palm), it turns round after eating and faces the way the hero looks
	const float Yaw = bStanding ? PC->GetControlRotation().Yaw : Info.Velocity.Rotation().Yaw;
	// bird life keeps a claimed bird's own body hidden (it draws nothing for it): the pawn spawns its own
	// the sex first: BecomeSpecies notes the bird in the book with it
	const bool bWasFemale = S->bOurFemale;
	S->bOurFemale = Info.bFemale;
	if (!S->BecomeSpecies(PC, Info.SpeciesId, Info.Location, Yaw, Info.Velocity, bStanding, nullptr))
	{
		S->bOurFemale = bWasFemale;
		Life->ReleaseBird(BirdId);
		return false;
	}
	S->ClaimedId = BirdId;
	S->LastClaimId = BirdId;
	(void)Actor;
	if (ABirdPawn* BP = S->Bird.Get(); BP && BP->GetOutsideBody())
	{
		BP->GetOutsideBody()->SetSex(Info.bFemale ? EBirdSex::Female : EBirdSex::Male);
	}
	return true;
#else
	UE_LOG(LogTemp, Warning, TEXT("Bird flight: BecomeBird(%d) without bird life in this build"), BirdId);
	return false;
#endif
}

FMinimalViewInfo UBirdFlightSubsystem::HeroView() const
{
	FMinimalViewInfo V;
	V.FOV = HeroFov;
	V.Rotation = HeroControl;
	if (const AHeroCharacter* H = Cast<AHeroCharacter>(Hero.Get()))
	{
		V.Location = H->EyeLocation();
	}
	else if (const APawn* P = Hero.Get())
	{
		V.Location = P->GetPawnViewLocation();
	}
	return V;
}

void UBirdFlightSubsystem::SetHeroHeadShown(bool bShown)
{
	// the hero's head is hidden for his own first person; from the bird you see his face
	if (ACharacter* C = Cast<ACharacter>(Hero.Get()))
	{
		if (USkeletalMeshComponent* M = C->GetMesh(); M && M->GetSkeletalMeshAsset())
		{
			if (bShown) M->UnHideBoneByName(BirdFlightSubsystemHeadBone);
			else M->HideBoneByName(BirdFlightSubsystemHeadBone, PBO_None);
		}
	}
}

bool UBirdFlightSubsystem::BecomeSpecies(APlayerController* PC, FName Species, const FVector& Where, float Yaw, const FVector& VelocityCm, bool bStanding, AActor* Shown, bool bInstant)
{
	UWorld* World = GetWorld();
	if (!PC || !World || Bird.IsValid())
	{
		return false;
	}
	FMinimalViewInfo From;
	if (PC->PlayerCameraManager)
	{
		From = PC->PlayerCameraManager->GetCameraCacheView();
	}
	Player = PC;
	Hero = PC->GetPawn();
	HeroControl = PC->GetControlRotation();

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABirdPawn* B = World->SpawnActor<ABirdPawn>(ABirdPawn::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Where), P);
	if (!B)
	{
		return false;
	}
	// bird life's own body for this bird stays its body seen from outside
	B->Setup(Species, Where, Yaw, VelocityCm, bStanding, Cast<ABirdActor>(Shown));
	ShownActor = Shown;
	Bird = B;
	if (Hero.IsValid())
	{
		// the bird flies past the hero, never into him
		B->GetRootPrimitive()->IgnoreActorWhenMoving(Hero.Get(), true);
	}
	PC->Possess(B);
	PC->SetControlRotation(FRotator(bStanding ? -4.f : 0.f, Yaw, 0.f));
	SetHeroHeadShown(true);
	if (bInstant || !Hero.IsValid())
	{
		B->SkipArrival();
	}
	else
	{
		B->BeginArrival(From, ArrivalSeconds);
	}
	B->OnReturnRequested = [this]() { ReturnToHero(); };
	B->OnFate = [this](EBirdFate F, const FVector& At) { HandleFate(F, At); };
	B->OnCall = [this]() { HandleCall(); };
	LastSpecies = Species;
	if (ULyudBirdBook* Book = ULyudBirdBook::Get(this))
	{
		// being one of them is the closest acquaintance there is
		Book->NoteSeen(this, Species, bOurFemale, TEXT("bird"), Where);
	}
	SetHeroHint(FText::GetEmpty());
	// after a befriending the bird hops down off the palm onto the ground before you fly it
	if (bStanding && Hero.IsValid() && !bInstant)
	{
		B->bDescendFirst = true;
	}
	UE_LOG(LogTemp, Log, TEXT("Bird flight: the player is a %s"), *Species.ToString());
	OnBecameBird.Broadcast(Hero.Get());
	return true;
}

void UBirdFlightSubsystem::ReturnToHero(bool bInstant)
{
	ABirdPawn* B = Bird.Get();
	if (!B)
	{
		return;
	}
	if (bInstant || !Hero.IsValid())
	{
		FinishReturn();
		return;
	}
	if (B->GetMode() == EBirdMode::Leaving)
	{
		return;
	}
	B->BeginLeaving(HeroView(), [this]() { FinishReturn(); });
}

void UBirdFlightSubsystem::FinishReturn()
{
	ABirdPawn* B = Bird.Get();
	APlayerController* PC = Player.Get();
	const FVector Where = B ? B->GetActorLocation() : FVector::ZeroVector;
	if (PC && Hero.IsValid())
	{
		PC->Possess(Hero.Get());
		PC->SetControlRotation(HeroControl);
	}
	SetHeroHeadShown(false);
	if (bHeroHiddenForReturn)
	{
		if (ACharacter* HC = Cast<ACharacter>(Hero.Get()))
		{
			HC->GetMesh()->SetVisibility(true, true);
		}
		bHeroHiddenForReturn = false;
	}
#if LYUD_HAS_BIRDLIFE
	if (ClaimedId >= 0)
	{
		if (UBirdLifeSubsystem* Life = GetWorld()->GetSubsystem<UBirdLifeSubsystem>())
		{
			Life->SetClaimedBirdLocation(ClaimedId, Where, B ? B->GetVelocityCm() : FVector::ZeroVector);
			Life->ReleaseBird(ClaimedId);
		}
	}
#endif
	if (AActor* Shown = ShownActor.Get())
	{
		Shown->SetActorLocation(Where);
		Shown->SetActorHiddenInGame(false);
	}
	ClaimedId = -1;
	ShownActor = nullptr;
	Bird = nullptr;
	Meet.T = 1e9f;
	TickEncounter(0.f);
	HintShowT = 8.f;
	if (B)
	{
		B->Destroy();
	}
	OnReturnedToHero.Broadcast(Hero.Get());
}

void UBirdFlightSubsystem::PlaceHero(float MapX, float MapY, float YawDeg)
{
	APlayerController* PC = FirstPC(GetWorld());
	APawn* H = Hero.Get();
	if (!H && PC) H = PC->GetPawn();
	if (!H)
	{
		return;
	}
	FBirdAir A;
	A.Init(GetWorld());
	const FVector2D XY(MapX * 100.0, BirdFlightSubsystemPortalFaceY + MapY * 100.0);
	const float Z = A.GroundZ(XY);
	const float Half = Cast<ACharacter>(H) ? Cast<ACharacter>(H)->GetDefaultHalfHeight() : 96.f;
	H->SetActorLocation(FVector(XY, Z + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
	H->SetActorRotation(FRotator(0.f, YawDeg, 0.f));
	if (PC && PC->GetPawn() == H)
	{
		PC->SetControlRotation(FRotator(0.f, YawDeg, 0.f));
	}
}

void UBirdFlightSubsystem::RunScript(const FString& Name, const FString& Record, bool bQuitAfter, float WarmSeconds)
{
	WarmUntil = FPlatformTime::Seconds() + WarmSeconds;
	Script = FScript::Make(Name);
	if (!Script)
	{
		UE_LOG(LogTemp, Warning, TEXT("Bird flight: no script %s (showcase|ridge|look|pose|savetest|water|drown|tire[:Species], styles)"), *Name);
		return;
	}
	RecordDir = Record;
	RecordFrame = 0;
	bQuitAfterScript = bQuitAfter;
	UE_LOG(LogTemp, Warning, TEXT("BIRD script %s start (%d steps)%s"), *Name, Script->Steps.Num(), RecordDir.IsEmpty() ? TEXT("") : *(TEXT(" recording to ") + RecordDir));
}

void UBirdFlightSubsystem::Tick(float DeltaTime)
{
	TickEncounter(DeltaTime);
	TickHero(DeltaTime);
	if (QuitIn > 0.f)
	{
		QuitIn -= DeltaTime;
		if (QuitIn <= 0.f && GEngine)
		{
			GEngine->Exec(GetWorld(), TEXT("quit"));
		}
	}
	if (!Script)
	{
		return;
	}
	if (FPlatformTime::Seconds() < WarmUntil)
	{
		// shaders compiling, forests baking: nothing to record yet
		return;
	}
	if (!RecordDir.IsEmpty() && !FApp::UseFixedTimeStep())
	{
		// one frame per 1/30 s of game time, however long the rendering takes
		FApp::SetUseFixedTimeStep(true);
		FApp::SetFixedDeltaTime(1.0 / 30.0);
		return;
	}
	FScript& S = *Script;
	APlayerController* PC = FirstPC(GetWorld());
	if (S.Index >= S.Steps.Num())
	{
		UE_LOG(LogTemp, Warning, TEXT("BIRD script %s done after %.1f s, %d frames"), *S.Name, S.Clock, RecordFrame);
		Script.Reset();
		if (ABirdPawn* B = Bird.Get())
		{
			B->bScripted = false;
			B->SetFakeHead(FRotator::ZeroRotator, false);
		}
		if (bQuitAfterScript)
		{
			QuitIn = 0.5f;
		}
		return;
	}
	FScript::FCtx X;
	X.Sys = this;
	X.Bird = Bird.Get();
	X.PC = PC;
	X.T = S.StepT;
	X.Dt = DeltaTime;
	const bool bDone = S.Steps[S.Index].Run(X);
	S.StepT += DeltaTime;
	S.Clock += DeltaTime;
	if (bDone || S.StepT >= S.Steps[S.Index].Max)
	{
		S.Index++;
		S.StepT = 0.f;
	}
	if (ABirdPawn* B = Bird.Get())
	{
		B->bScripted = true;
		if (X.bAim && PC)
		{
			// turn the gaze like a hand on a mouse: at most AimRate degrees a second
			const FRotator Cur = PC->GetControlRotation();
			const float DYaw = FRotator::NormalizeAxis(X.Aim.Yaw - Cur.Yaw);
			const float DPitch = FRotator::NormalizeAxis(X.Aim.Pitch) - FRotator::NormalizeAxis(Cur.Pitch);
			const float Max = X.AimRate * DeltaTime;
			X.C.Look = FVector2D(FMath::Clamp(DYaw, -Max, Max), FMath::Clamp(DPitch, -Max, Max));
		}
		B->Script = X.C;
	}
	if (ABirdPawn* B = Bird.Get(); B && FMath::Fmod(S.Clock, 0.5f) < DeltaTime)
	{
		UE_LOG(LogTemp, Warning, TEXT("BIRD t=%.1f step %d %s at %s"), S.Clock, S.Index, *B->DebugLine(), *B->GetActorLocation().ToCompactString());
	}
	if (!RecordDir.IsEmpty())
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(RecordDir, FString::Printf(TEXT("f_%05d.png"), RecordFrame++)), false, false);
	}
}

// ------------------------------------------------------------------ save and load

void UBirdFlightSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (ULyudSaveSubsystem* Save = ULyudSaveSubsystem::Get(&InWorld))
	{
		PlaceHandle = Save->OnPlacePlayer.AddUObject(this, &UBirdFlightSubsystem::OnPlacePlayer);
		SaveHandle = Save->OnBeforeSave.AddUObject(this, &UBirdFlightSubsystem::OnBeforeSave);
		LoadHandle = Save->OnAfterLoad.AddUObject(this, &UBirdFlightSubsystem::OnAfterLoad);
	}
}

void UBirdFlightSubsystem::Deinitialize()
{
	// the hint sits on the persistent game viewport: take it off with the world, or it stays (and piles up) over the next one
	SetHeroHint(FText::GetEmpty());
	if (ULyudSaveSubsystem* Save = GetWorld() ? ULyudSaveSubsystem::Get(GetWorld()) : nullptr)
	{
		Save->OnPlacePlayer.Remove(PlaceHandle);
		Save->OnBeforeSave.Remove(SaveHandle);
		Save->OnAfterLoad.Remove(LoadHandle);
	}
	Super::Deinitialize();
}

void UBirdFlightSubsystem::OnPlacePlayer(ULyudSaveGame* Save)
{
	// (its own event, before OnBeforeSave: the cable car's hook moves a hero left aboard a cabin on to its station, and
	// this one, run after it, put him back in the air where the cabin had been)
	if (Bird.IsValid())
	{
		// the save's player is the hero where he stands; the bird is its own record. Also during the camera's flight
		// back to him: the pawn is still the bird then, and the save had taken the bird's place for the hero's (loaded,
		// he stood in the air where the bird had been)
		if (const APawn* H = Hero.Get())
		{
			Save->bHasPlayer = true;
			Save->PlayerTransform = H->GetActorTransform();
			// (seated: where he would stand up, as the save itself takes it when the hero is the pawn)
			if (const AHeroCharacter* SeatedHero = Cast<AHeroCharacter>(H))
			{
				Save->PlayerTransform.SetLocation(SeatedHero->GetStandUpSpot());
			}
		}
		Save->ControlRotation = HeroControl;
	}
}

void UBirdFlightSubsystem::OnBeforeSave(ULyudSaveGame* Save)
{
	ABirdPawn* B = Bird.Get();
	bSavedAsBird = B != nullptr && B->GetMode() != EBirdMode::Leaving;
	if (bSavedAsBird)
	{
		SavedSpecies = B->GetSpecies();
		bSavedStanding = B->GetMode() == EBirdMode::Ground;
		SavedLocation = B->FeetLocation();
		SavedVelocity = B->GetVelocityCm();
		SavedAim = Player.IsValid() ? Player->GetControlRotation() : B->GetActorRotation();
	}
	Save->WriteObject(SaveKey, this);
}

void UBirdFlightSubsystem::OnAfterLoad(ULyudSaveGame* Save)
{
	if (IConsoleVariable* Q = IConsoleManager::Get().FindConsoleVariable(TEXT("lyud.Bird.QuitAfterLoad")); Q && Q->GetInt())
	{
		QuitIn = 2.f;
	}
	if (!Save->ReadObject(SaveKey, this))
	{
		return;
	}
	if (!bSavedAsBird)
	{
		// loaded as the hero with a befriended bird: he can call it back (R) as before the save; the hero and his
		// controller were known only from a flight in this session, so after a load R called nothing
		if (APlayerController* PC = FirstPC(GetWorld()); PC && !LastSpecies.IsNone() && !Bird.IsValid())
		{
			Player = PC;
			Hero = PC->GetPawn();
		}
		return;
	}
	if (APlayerController* PC = FirstPC(GetWorld()))
	{
		const FRotator Aim = SavedAim;
		if (BecomeSpecies(PC, SavedSpecies, SavedLocation, Aim.Yaw, SavedVelocity, bSavedStanding, nullptr, true))
		{
			HeroControl = Save->ControlRotation;
			PC->SetControlRotation(Aim);
			UE_LOG(LogTemp, Warning, TEXT("BIRD loaded as %s at %s, hero at %s"), *SavedSpecies.ToString(), *SavedLocation.ToCompactString(),
				Hero.IsValid() ? *Hero->GetActorLocation().ToCompactString() : TEXT("-"));
		}
	}
}

// ------------------------------------------------------------------ console

namespace
{
	FAutoConsoleCommandWithWorldAndArgs CmdBecome(TEXT("Bird.Become"), TEXT("Bird.Become [Species] [air|high]: become a bird on the hero's hand (or in the air ahead, or 400 m up: room to dive), without befriending."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBirdFlightSubsystem* S = UBirdFlightSubsystem::Get(World);
			APlayerController* PC = FirstPC(World);
			if (!S || !PC || !PC->GetPawn()) return;
			const FName Species = Args.IsValidIndex(0) ? FName(*Args[0]) : FName(TEXT("Starling"));
			const bool bAir = Args.IsValidIndex(1) && Args[1] == TEXT("air");
			const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
			const AHeroCharacter* H = Cast<AHeroCharacter>(PC->GetPawn());
			const FVector Eye = H ? H->EyeLocation() : PC->GetPawn()->GetPawnViewLocation();
			if (Args.IsValidIndex(1) && Args[1] == TEXT("high"))
			{
				S->BecomeSpecies(PC, Species, Eye + Yaw.Vector() * 150.f + FVector(0, 0, 40000.f), Yaw.Yaw, Yaw.Vector() * 1200.f, false);
			}
			else if (bAir)
			{
				S->BecomeSpecies(PC, Species, Eye + Yaw.Vector() * 150.f, Yaw.Yaw, Yaw.Vector() * 900.f, false);
			}
			else
			{
				S->BecomeSpecies(PC, Species, Eye + Yaw.Vector() * 38.f - FVector(0, 0, 32.f), Yaw.Yaw, FVector::ZeroVector, true);
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdReturn(TEXT("Bird.Return"), TEXT("Bird.Return [now]: back to the hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UBirdFlightSubsystem* S = UBirdFlightSubsystem::Get(World)) S->ReturnToHero(Args.Contains(TEXT("now")));
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdScript(TEXT("Bird.Script"), TEXT("Bird.Script <showcase|ridge|stoop|look|pose|savetest>[:Species]|styles [record=<folder>] [warm=<s>] [quit]: a scripted flight."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBirdFlightSubsystem* S = UBirdFlightSubsystem::Get(World);
			if (!S || Args.IsEmpty()) return;
			FString Record;
			bool bQuit = false;
			float Warm = 0.f;
			for (const FString& A : Args)
			{
				if (A.StartsWith(TEXT("record="))) Record = A.Mid(7);
				if (A.StartsWith(TEXT("warm="))) Warm = FCString::Atof(*A.Mid(5));
				if (A == TEXT("quit")) bQuit = true;
			}
			S->RunScript(Args[0], Record, bQuit, Warm);
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdHero(TEXT("Bird.Hero"), TEXT("Bird.Hero <mapX> <mapY> [yaw]: the hero onto the ground at a map point (metres, world_map.py)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UBirdFlightSubsystem* S = UBirdFlightSubsystem::Get(World); S && Args.Num() >= 2)
			{
				S->PlaceHero(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 0.f);
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdFakeHead(TEXT("lyud.Bird.FakeHead"), TEXT("lyud.Bird.FakeHead <yaw> <pitch> [roll] | off: pretend AirPods report this head pose."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBirdFlightSubsystem* S = UBirdFlightSubsystem::Get(World);
			ABirdPawn* B = S ? S->GetBird() : nullptr;
			if (!B) return;
			const bool bOn = Args.Num() >= 2;
			B->SetFakeHead(bOn ? FRotator(FCString::Atof(*Args[1]), FCString::Atof(*Args[0]), Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 0.f) : FRotator::ZeroRotator, bOn);
		}));
}

// ------------------------------------------------------------------ the end of a flight, and the way back to it

void UBirdFlightSubsystem::HandleFate(EBirdFate Fate, const FVector& At)
{
	ABirdPawn* B = Bird.Get();
	if (!B)
	{
		return;
	}
	if (Fate == EBirdFate::Drowned)
	{
		// a land bird in the sea: you are the hero again, in the water where it fell; swim ashore
		if (ACharacter* H = Cast<ACharacter>(Hero.Get()))
		{
			const ALyudSea* Sea = ALyudSea::Get(this);
			const float Surface = Sea ? Sea->SurfaceZ(At) : FBirdAir::SeaZ;
			// floating with the head out: the eyes about 20 cm over the waves
			H->SetActorLocation(FVector(At.X, At.Y, Surface - HeroFloatDepth), false, nullptr, ETeleportType::TeleportPhysics);
			H->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			H->GetCharacterMovement()->SetMovementMode(MOVE_Swimming);
			// the arm still held out from the befriending would sweep past the camera on its way back
			H->GetMesh()->SetVisibility(false, true);
			bHeroHiddenForReturn = true;
			HeroControl = FRotator(0.f, B->GetActorRotation().Yaw, 0.f);
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("BIRD back to the hero after fate %d"), (int32)Fate);
	ReturnToHero();
}

bool UBirdFlightSubsystem::IsHeroInWater() const
{
	const ACharacter* H = Cast<ACharacter>(Hero.Get());
	if (!H)
	{
		return false;
	}
	if (H->GetCharacterMovement() && H->GetCharacterMovement()->IsSwimming())
	{
		return true;
	}
	const ALyudSea* Sea = ALyudSea::Get(this);
	const float Surface = Sea ? Sea->SurfaceZ(H->GetActorLocation()) : FBirdAir::SeaZ;
	return H->GetActorLocation().Z - H->GetDefaultHalfHeight() < Surface - 20.f;
}

void UBirdFlightSubsystem::SetHeroHint(const FText& Text)
{
	if (Text.IsEmpty())
	{
		if (HeroHint.IsValid() && GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(HeroHint.ToSharedRef());
		}
		HeroHint.Reset();
		HeroHintText.Reset();
		return;
	}
	if (!HeroHint.IsValid() && GEngine && GEngine->GameViewport)
	{
		HeroHint = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 170.f)).Visibility(EVisibility::HitTestInvisible)
		[
			// the HUD's plate and type, like every other hint line
			SNew(SBorder).BorderImage(LyudUI::HudBrush()).Padding(FMargin(18.f, 8.f))
			[
				SAssignNew(HeroHintText, STextBlock).Font(LyudUI::Font(20)).ColorAndOpacity(LyudUI::Bright)
				.ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f))
			]
		];
		GEngine->GameViewport->AddViewportWidgetContent(HeroHint.ToSharedRef(), 45);
	}
	if (HeroHintText.IsValid())
	{
		HeroHintText->SetText(Text);
	}
}

void UBirdFlightSubsystem::TickHero(float Dt)
{
	APlayerController* PC = Player.Get();
	if (!PC && !Bird.IsValid() && !LastSpecies.IsNone())
	{
		// a loaded game: LastSpecies came back with the save, but who the player and the hero are is only noted on
		// becoming a bird, so R called nobody until the next befriending
		PC = FirstPC(GetWorld());
		if (PC && Cast<AHeroCharacter>(PC->GetPawn()))
		{
			Player = PC;
			Hero = PC->GetPawn();
		}
	}
	if (Bird.IsValid() || !PC || LastSpecies.IsNone() || !Hero.IsValid() || PC->GetPawn() != Hero.Get())
	{
		bRecallArmed = false;
		return;
	}
	// the hero again, with a befriended bird somewhere: in the water, swim ashore; ashore, hold R to call it
	HintShowT = FMath::Max(0.f, HintShowT - Dt);
	const bool bWater = IsHeroInWater();
	// (not while he dives: ULyudSwimComponent tells the sea so, and the sea's own float steps aside the same way; lifted
	// here regardless, once a bird had ever been flown he could not dive at all, nor reach the hatch on the sea bed)
	const ALyudSea* DiveSea = ALyudSea::Get(this);
	if (ACharacter* HC = Cast<ACharacter>(Hero.Get()); HC && HC->GetCharacterMovement() && HC->GetCharacterMovement()->IsSwimming()
		&& !(DiveSea && DiveSea->IsSwimmerDiving()))
	{
		// swimming, the head stays out of the water (the waves lift and drop him with them)
		const ALyudSea* Sea = DiveSea;
		const float Surface = Sea ? Sea->SurfaceZ(HC->GetActorLocation()) : FBirdAir::SeaZ;
		const FVector L = HC->GetActorLocation();
		if (L.Z < Surface - HeroFloatDepth)
		{
			HC->SetActorLocation(FVector(L.X, L.Y, FMath::FInterpTo(L.Z, Surface - HeroFloatDepth, Dt, 12.f)));
			FVector V = HC->GetCharacterMovement()->Velocity;
			V.Z = FMath::Max(V.Z, 0.f);
			HC->GetCharacterMovement()->Velocity = V;
		}
	}
	if (bWater)
	{
		SetHeroHint(LyudText::Get(TEXT("bird.hero.swim_ashore")));
		RecallHeld = 0.f;
		HintShowT = 8.f;
		return;
	}
	// not from a screen, a hero held still (a reach, a book), the computer's chair (he is hidden there) or a bicycle
	// (R is the bicycle's own key): the bird came to the hand, and the player was it, in the middle of any of them
	const AHeroCharacter* HeroBody = Cast<AHeroCharacter>(Hero.Get());
	const ULyudInventoryUI* Screen = ULyudInventoryUI::Get(this);
	const ULyudGameMenuSubsystem* GameMenu = GetWorld()->GetSubsystem<ULyudGameMenuSubsystem>();
	// (nor with the camera at the eye: R rewinds its film there, ULyudPhoto)
	const ULyudPhoto* PhotoCamera = ULyudPhoto::Get(this);
	const bool bHandFree = !(Screen && Screen->IsOpen()) && !(GameMenu && GameMenu->IsOpen()) && !PC->IsMoveInputIgnored()
		&& !Hero->IsHidden() && !(HeroBody && (HeroBody->IsOnBike() || HeroBody->IsLeadingBike()))
		&& !(PhotoCamera && PhotoCamera->IsRaised());
	const bool bRDown = PC->IsInputKeyDown(EKeys::R);
	bRecallArmed = bRecallArmed || !bRDown;
	const bool bR = bRecallArmed && bHandFree && bRDown;
	RecallHeld = bR ? RecallHeld + Dt : 0.f;
	if (HintShowT > 0.f || bR)
	{
		SetHeroHint(LyudText::Get(TEXT("bird.hero.call_bird")));
	}
	else
	{
		SetHeroHint(FText::GetEmpty());
	}
	if (RecallHeld > 1.2f)
	{
		RecallHeld = 0.f;
		RecallBird();
	}
}

bool UBirdFlightSubsystem::RecallBird()
{
	APlayerController* PC = Player.Get();
	const AHeroCharacter* H = Cast<AHeroCharacter>(Hero.Get());
	if (!PC || !H)
	{
		return false;
	}
	const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
	const FVector Hand = H->EyeLocation() + Yaw.Vector() * 38.f - FVector(0, 0, 32.f);
	AActor* Shown = nullptr;
	FName Sp = LastSpecies;
	int32 Id = -1;
#if LYUD_HAS_BIRDLIFE
	UBirdLifeSubsystem* Life = GetWorld()->GetSubsystem<UBirdLifeSubsystem>();
	if (Life && LastClaimId >= 0 && Life->IsBirdAway(LastClaimId))
	{
		// the friend is a migrant gone south for the season: it can't come to the hand (Claim refuses a gone bird, and
		// the player flew a stand-in swallow in January with the gone one's id as his)
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
		{
			const FBirdSpecies* Row = UBirdSpeciesLibrary::Find(LastSpecies);
			Screen->Toast(LyudText::Get(TEXT("ui.tame.summon_away"), { FStringFormatArg(Row ? Row->DisplayName().ToString() : LastSpecies.ToString()) }));
		}
		bRecallArmed = false;      // once per press, not a toast every 1.2 s while R is held
		return false;
	}
	if (Life && LastClaimId >= 0)
	{
		FBirdLifeInfo Info;
		// (the id from a save: in another season it may be another bird, never one of another species)
		if (Life->GetBird(LastClaimId, Info) && (LastSpecies.IsNone() || Info.SpeciesId == LastSpecies))
		{
			Life->ClaimBird(LastClaimId);
			Sp = Info.SpeciesId;
			Id = LastClaimId;
			bOurFemale = Info.bFemale;
		}
	}
#endif
	if (!BecomeSpecies(PC, Sp, Hand, Yaw.Yaw, FVector::ZeroVector, true, Shown))
	{
#if LYUD_HAS_BIRDLIFE
		// not flown after all: the bird goes back to its life (claimed, it stayed hidden and the birds took the hero for a bird)
		if (Life && Id >= 0)
		{
			Life->ReleaseBird(Id);
		}
#endif
		return false;
	}
	ClaimedId = Id;
	// its own body seen from outside is spawned anew: the same sex as when it was befriended
	if (ABirdPawn* BP = Bird.Get(); BP && BP->GetOutsideBody() && Id >= 0)
	{
		BP->GetOutsideBody()->SetSex(bOurFemale ? EBirdSex::Female : EBirdSex::Male);
	}
	UE_LOG(LogTemp, Warning, TEXT("BIRD called back: %s"), *Sp.ToString());
	return true;
}

// ------------------------------------------------------------------ calling to another bird

void UBirdFlightSubsystem::HandleCall()
{
	if (const ABirdPawn* Caller = Bird.Get())
	{
		OnPlayerCall.Broadcast(Caller->GetSpecies(), Caller->FeetLocation(), Caller->GetMode() == EBirdMode::Air);
	}
#if LYUD_HAS_BIRDLIFE
	ABirdPawn* B = Bird.Get();
	UBirdLifeSubsystem* Life = GetWorld()->GetSubsystem<UBirdLifeSubsystem>();
	if (!B || !Life || Meet.Id >= 0)
	{
		return;
	}
	const FVector At = B->FeetLocation();
	for (int32 Id : Life->FindBirdsNear(At, B->GetMode() == EBirdMode::Air ? 1500.f : 600.f))
	{
		FBirdLifeInfo Info;
		if (Id == ClaimedId || !Life->GetBird(Id, Info) || Info.SpeciesId != B->GetSpecies())
		{
			continue;
		}
		// who answers how: two males fight, a male and a female court, two females call back; often they just look
		const float R = FMath::FRand();
		EAnswer K = EAnswer::Look;
		if (B->GetMode() != EBirdMode::Air)
		{
			if (!bOurFemale && !Info.bFemale) K = R < 0.65f ? EAnswer::Fight : EAnswer::Look;
			else if (bOurFemale != Info.bFemale) K = R < 0.7f ? EAnswer::Court : EAnswer::Look;
			else K = R < 0.45f ? EAnswer::CallBack : EAnswer::Look;
		}
		else
		{
			K = R < 0.5f ? EAnswer::CallBack : EAnswer::Look;
		}
		if (const int32 Force = CVarForceAnswer.GetValueOnGameThread(); Force > 0)
		{
			K = (EAnswer)Force;
		}
		Life->ClaimBird(Id);
		// bird life hides a claimed bird's body: the answer is played by a body of our own, where that bird is
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.bDeferConstruction = true;
		ABirdActor* A = GetWorld()->SpawnActor<ABirdActor>(ABirdActor::StaticClass(), FTransform(Info.Location), SP);
		if (!A)
		{
			Life->ReleaseBird(Id);
			continue;
		}
		A->Species = Info.SpeciesId;
		A->InitialState = EBirdState::Look;
		A->FinishSpawning(FTransform(FRotator(0.f, (At - Info.Location).Rotation().Yaw, 0.f), Info.Location));
		A->SetSex(Info.bFemale ? EBirdSex::Female : EBirdSex::Male);
		A->SetActorEnableCollision(false);
		Meet = FEncounter();
		Meet.Id = Id;
		Meet.Actor = A;
		Meet.Kind = K;
		Meet.Species = Info.SpeciesId;
		B->ShowNote(K == EAnswer::Fight ? TEXT("bird.note.fight") : K == EAnswer::Court ? TEXT("bird.note.court")
			: K == EAnswer::CallBack ? TEXT("bird.note.callback") : TEXT("bird.note.look"), 3.f);
		UE_LOG(LogTemp, Warning, TEXT("BIRD call answered by %d (%s %s): %d"), Id, *Info.SpeciesId.ToString(), Info.bFemale ? TEXT("female") : TEXT("male"), (int32)K);
		return;
	}
	B->ShowNote(TEXT("bird.note.nobody"), 2.f);
#endif
}

void UBirdFlightSubsystem::TickEncounter(float Dt)
{
#if LYUD_HAS_BIRDLIFE
	if (Meet.Id < 0)
	{
		return;
	}
	UBirdLifeSubsystem* Life = GetWorld()->GetSubsystem<UBirdLifeSubsystem>();
	ABirdActor* A = Cast<ABirdActor>(Meet.Actor.Get());
	ABirdPawn* B = Bird.Get();
	Meet.T += Dt;
	const float Length = Meet.Kind == EAnswer::Fight ? 6.f : Meet.Kind == EAnswer::Court ? 4.f : 2.f;
	auto Release = [&]()
	{
		if (A)
		{
			A->Destroy();
		}
		if (Life)
		{
			Life->ReleaseBird(Meet.Id);
			if (Meet.Kind == EAnswer::Fight && A)
			{
				Life->Scare(A->GetActorLocation(), 150.f, 0.5f);
			}
		}
		Meet = FEncounter();
	};
	if (!Life || !A || !B || Meet.T > Length)
	{
		Release();
		return;
	}
	const FVector Me = B->FeetLocation();
	FVector P = A->GetActorLocation();
	// the player sees who answers: the head turns to it for a moment
	if (APlayerController* PCx = Player.Get(); PCx && (Meet.Kind == EAnswer::Fight || Meet.Kind == EAnswer::Court || Meet.T < 1.6f))
	{
		const FRotator Want = (P + FVector(0, 0, 8.f) - B->BirdView().Location).Rotation();
		const FRotator Cur = PCx->GetControlRotation();
		PCx->SetControlRotation(FMath::RInterpTo(Cur, FRotator(FMath::Clamp(FRotator::NormalizeAxis(Want.Pitch), -60.f, 40.f), Want.Yaw, 0.f), Dt, 6.f));
	}
	const FVector To = Me - P;
	const float D = To.Size2D();
	const FBirdSpecies* Row = UBirdSpeciesLibrary::Find(Meet.Species);
	const float Len = Row ? Row->LengthCm : 15.f;
	A->SetLookTarget(B->BirdView().Location, true);
	FVector Vel = FVector::ZeroVector;
	// on the wing to the player (no ground under it to keep to): it may sit up a tree with the player below, or the
	// player on a branch over it. Flat distances alone had it fly level at its own height and hop and peck in the air.
	bool bOnWing = false;
	const bool bLevel = FMath::Abs(To.Z) < 60.f;
	auto Sound = [&](const FVector& Where)
	{
		if (Row && !Row->Calls.IsEmpty())
		{
			// cached in BirdLife: not a LoadObject per call
			if (USoundBase* Snd = Life ? Life->CallSound(Meet.Species, Row->Calls[0]) : nullptr)
			{
				// placed and fading with distance (played straight it had no attenuation: as loud from across the park)
				if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
				{
					Scape->PlaySoundAt(Snd, Where);
				}
			}
		}
	};
	if (FMath::Fmod(Meet.T, 0.5f) < Dt)
	{
		UE_LOG(LogTemp, Verbose, TEXT("BIRD meet t=%.1f kind %d dist %.0f cm pecks %d"), Meet.T, (int32)Meet.Kind, D, Meet.Pecks);
	}
	switch (Meet.Kind)
	{
	case EAnswer::Fight:
		// it comes at you (flying in from further off, hopping the last of it), pecks at you two or three times, then is off
		if (D > 100.f || !bLevel)
		{
			Vel = To.GetSafeNormal() * 260.f;
			bOnWing = true;
			// only on a change: SetState restarts the clip (at a random frame for loops) every time it is called
			if (A->GetState() != EBirdState::Fly)
			{
				A->SetState(EBirdState::Fly);
			}
		}
		else if (D > Len * 1.1f)
		{
			Vel = To.GetSafeNormal2D() * 90.f;
			if (A->GetState() != EBirdState::Hop)
			{
				A->SetState(EBirdState::Hop);
			}
		}
		else if (Meet.T >= Meet.NextPeck && Meet.Pecks < 3)
		{
			A->SetState(EBirdState::Peck);
			B->TakePeck(P);
			Sound(P);
			Meet.Pecks++;
			Meet.NextPeck = Meet.T + 0.75f;
		}
		else if (Meet.Pecks >= 3)
		{
			Meet.T = Length + 1.f;
		}
		break;
	case EAnswer::Court:
		// it turns to you, answers, comes a little closer
		if (Meet.T > 0.4f && Meet.Pecks == 0)
		{
			A->SetState(EBirdState::Call);
			Sound(P);
			Meet.Pecks = 1;
		}
		if (D > Len * 1.8f && Meet.T > 1.2f && bLevel)
		{
			Vel = To.GetSafeNormal2D() * 40.f;
			const EBirdState Gait = Row && Row->Gait == EBirdGait::Walk ? EBirdState::Walk : EBirdState::Hop;
			if (A->GetState() != Gait)
			{
				A->SetState(Gait);
			}
		}
		break;
	case EAnswer::CallBack:
		if (Meet.T > 0.3f && Meet.Pecks == 0)
		{
			A->SetState(EBirdState::Call);
			Sound(P);
			Meet.Pecks = 1;
		}
		break;
	default:
		if (A->GetState() != EBirdState::Look)
		{
			A->SetState(EBirdState::Look);
		}
		break;
	}
	if (!Vel.IsNearlyZero())
	{
		P += Vel * Dt;
		// stay on the ground
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(BirdMeet), false, A);
		Q.AddIgnoredActor(B);
		if (!bOnWing && GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 60.f), P - FVector(0, 0, 120.f), ECC_Visibility, Q))
		{
			P.Z = Hit.ImpactPoint.Z;
		}
		A->SetActorLocationAndRotation(P, FRotator(0.f, To.Rotation().Yaw, 0.f));
	}
	else if (D > 1.f)
	{
		A->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	}
	A->SetVelocity(Vel);
	Life->SetClaimedBirdLocation(Meet.Id, P, Vel);
#endif
}

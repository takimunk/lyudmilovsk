// The trailer's capture rig (the "stage", ~/projects/lyudmilovsk-wt/trailer/stage): console commands for recording the game
// offscreen frame by frame. Everything here is off until a lyud.Trailer.* command is typed; the game itself is unchanged.
//
//   lyud.Trailer.Fixed <fps|0>                 every frame advances the game by exactly 1/fps s (0 = real time)
//   lyud.Trailer.Shot <abs .png> [preview w]   the next drawn frame, no UI, written on a worker thread through a .tmp name
//                                              (the file appears whole); with a width also <name>.jpg scaled to it
//   lyud.Trailer.Date <YYYY-MM-DD-HH-MM|-> [scale]   the calendar there; scale = game seconds per second
//   lyud.Trailer.Cam <x y z pitch yaw [fov] [roll]> | off   a free camera of its own (cm, degrees); off = the pawn's view
//   lyud.Trailer.Cut                           tells the renderer the view jumped (drops TAA/motion-blur history this frame)
//   lyud.Trailer.Ghost <0|1> [dx dy dz]        the hidden, collision-less pawn rides with the camera (+offset, cm), so that
//                                              everything that follows the player (exposure/light channels, people, animals,
//                                              streaming) follows the camera; 0 puts the hero back where he stood
//   lyud.Trailer.Lens <focus cm|0> [fstop] [sensor mm]   depth of field on the free camera (0 = off)
//   lyud.Trailer.Blur <amount|-1>              motion blur amount on the free camera (-1 = the game's own)
//   lyud.Trailer.Clean <0|1>                   HUD, hints, canvas subtitles and screen messages off (1) or back (0)
//   lyud.Trailer.Spawn <tag> <mesh asset> x y z [yaw] [scale] [pitch] [roll]   a static or skeletal mesh prop (again = move)
//   lyud.Trailer.Kill <tag|all>
//   lyud.Trailer.Hide <part of an actor's name> <0|1>   hides/shows level actors (logs how many)
// Read by the stage's Python: lyud.Trailer.Captured (frames captured so far), lyud.Trailer.Pending (PNG writes in flight),
// lyud.Trailer.Failed (writes that failed), lyud.Trailer.LastW / LastH (size of the last frame).

#include "Animation/SkeletalMeshActor.h"
#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "UnrealClient.h"
#include <atomic>

namespace
{
	// ---- capture -------------------------------------------------------------------------------------------------
	std::atomic<int32> GPending{0};
	std::atomic<int32> GFailed{0};
	int32 GCaptured = 0;
	int32 GLastW = 0, GLastH = 0;
	// (plain cvars set through Set(): a variable *reference* written directly is not seen by a console read)
	TAutoConsoleVariable<int32> CVarCaptured(TEXT("lyud.Trailer.Captured"), 0, TEXT("Frames captured by lyud.Trailer.Shot so far (read only)."));
	TAutoConsoleVariable<int32> CVarPending(TEXT("lyud.Trailer.Pending"), 0, TEXT("PNG writes still in flight (read only)."));
	TAutoConsoleVariable<int32> CVarFailed(TEXT("lyud.Trailer.Failed"), 0, TEXT("PNG writes that failed (read only)."));
	TAutoConsoleVariable<int32> CVarLastW(TEXT("lyud.Trailer.LastW"), 0, TEXT("Width of the last captured frame (read only)."));
	TAutoConsoleVariable<int32> CVarLastH(TEXT("lyud.Trailer.LastH"), 0, TEXT("Height of the last captured frame (read only)."));
	int32 GMaxPending = 6;
	FAutoConsoleVariableRef CVarMaxPending(TEXT("lyud.Trailer.MaxPending"), GMaxPending, TEXT("The game waits while more PNG writes than this are in flight."));

	FString GShotPath;
	int32 GShotPreview = 0;
	FDelegateHandle GShotHandle;
	FTSTicker::FDelegateHandle GSyncHandle;

	void SyncVars()
	{
		auto Put = [](TAutoConsoleVariable<int32>& V, int32 Value)
		{
			if (V.GetValueOnGameThread() != Value)
			{
				V->Set(Value, ECVF_SetByCode);
			}
		};
		Put(CVarCaptured, GCaptured);
		Put(CVarPending, GPending.load());
		Put(CVarFailed, GFailed.load());
		Put(CVarLastW, GLastW);
		Put(CVarLastH, GLastH);
	}

	void OnCaptured(int32 W, int32 H, const TArray<FColor>& Colors)
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(GShotHandle);
		GShotHandle.Reset();
		if (GShotPath.IsEmpty() || Colors.Num() != W * H)
		{
			return;
		}
		// the writers must keep up: the game waits here rather than pile frames up in memory
		while (GPending.load() > GMaxPending)
		{
			FPlatformProcess::Sleep(0.002f);
		}
		GPending++;
		GCaptured++;
		GLastW = W;
		GLastH = H;
		SyncVars();
		Async(EAsyncExecution::ThreadPool, [Path = MoveTemp(GShotPath), Preview = GShotPreview, W, H, Pixels = TArray<FColor>(Colors)]() mutable
		{
			for (FColor& C : Pixels)
			{
				C.A = 255;
			}
			const FImageView View(Pixels.GetData(), W, H);
			// a .tmp name that keeps the extension last (the writer picks the format by it), then an atomic rename
			const FString Tmp = FPaths::GetPath(Path) / (TEXT(".tmp_") + FPaths::GetCleanFilename(Path));
			bool bOk = FImageUtils::SaveImageByExtension(*Tmp, View) && IFileManager::Get().Move(*Path, *Tmp, true, true);
			if (bOk && Preview > 0 && Preview < W)
			{
				FImage Small;
				FImageCore::ResizeImageAllocDest(View, Small, Preview, FMath::Max(1, H * Preview / W));
				const FString Jpg = FPaths::ChangeExtension(Path, TEXT("jpg"));
				const FString JpgTmp = FPaths::GetPath(Jpg) / (TEXT(".tmp_") + FPaths::GetCleanFilename(Jpg));
				bOk = FImageUtils::SaveImageByExtension(*JpgTmp, Small, 88) && IFileManager::Get().Move(*Jpg, *JpgTmp, true, true);
			}
			if (!bOk)
			{
				GFailed++;
			}
			GPending--;
		});
		GShotPath.Reset();
	}

	FAutoConsoleCommandWithWorldAndArgs GTrailerShot(TEXT("lyud.Trailer.Shot"),
		TEXT("lyud.Trailer.Shot <absolute .png> [preview width]: the next drawn frame without the UI; with a width also a .jpg preview."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() < 1)
			{
				return;
			}
			GShotPath = Args[0];
			GShotPreview = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			if (!GShotHandle.IsValid())
			{
				GShotHandle = UGameViewportClient::OnScreenshotCaptured().AddStatic(&OnCaptured);
			}
			if (!GSyncHandle.IsValid())
			{
				GSyncHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { SyncVars(); return true; }));
			}
			FScreenshotRequest::RequestScreenshot(GShotPath, false, false);
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerFixed(TEXT("lyud.Trailer.Fixed"),
		TEXT("lyud.Trailer.Fixed <fps> | 0: every frame advances the game by exactly 1/fps s, however long it takes to draw (0 = real time)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const float Fps = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 30.f;
			FApp::SetUseFixedTimeStep(Fps > 0.f);
			if (Fps > 0.f)
			{
				FApp::SetFixedDeltaTime(1.0 / Fps);
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER fixed step %s"), Fps > 0.f ? *FString::Printf(TEXT("1/%.0f s"), Fps) : TEXT("off"));
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerDate(TEXT("lyud.Trailer.Date"),
		TEXT("lyud.Trailer.Date <YYYY-MM-DD-HH-MM|-> [time scale]: moves the calendar there; the scale is in-game seconds per second of play."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
			if (!Cal)
			{
				return;
			}
			if (Args.Num() > 0 && Args[0] != TEXT("-"))
			{
				TArray<FString> P;
				Args[0].ParseIntoArray(P, TEXT("-"));
				const FDateTime Now = Cal->Now();
				auto At = [&P](int32 I, int32 Def) { return P.IsValidIndex(I) ? FCString::Atoi(*P[I]) : Def; };
				const int32 Y = At(0, Now.GetYear()), Mo = FMath::Clamp(At(1, Now.GetMonth()), 1, 12);
				const int32 D = FMath::Clamp(At(2, Now.GetDay()), 1, FDateTime::DaysInMonth(Y, Mo));
				Cal->SetNow(FDateTime(Y, Mo, D, FMath::Clamp(At(3, 12), 0, 23), FMath::Clamp(At(4, 0), 0, 59), 0));
			}
			if (Args.Num() > 1)
			{
				Cal->SetTimeScale(FCString::Atof(*Args[1]));
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER date %s scale %.1f"), *Cal->Now().ToString(), Cal->TimeScale);
		}));

	// ---- camera and ghost ----------------------------------------------------------------------------------------
	TWeakObjectPtr<ACameraActor> GCam;
	float GFocus = 0.f, GFstop = 2.8f, GSensor = 24.89f, GBlur = -1.f;

	struct FGhost
	{
		bool bOn = false;
		FVector Offset = FVector::ZeroVector;
		TWeakObjectPtr<APawn> Pawn;
		FTransform Home;
		FRotator HomeControl = FRotator::ZeroRotator;
		bool bWasHidden = false;
		bool bHadCollision = true;
	} GGhost;

	void ApplyLens(UCameraComponent* C)
	{
		FPostProcessSettings& PP = C->PostProcessSettings;
		C->PostProcessBlendWeight = 1.f;
		const bool bDof = GFocus > 0.f;
		PP.bOverride_DepthOfFieldFocalDistance = bDof;
		PP.bOverride_DepthOfFieldFstop = bDof;
		PP.bOverride_DepthOfFieldSensorWidth = bDof;
		PP.DepthOfFieldFocalDistance = GFocus;
		PP.DepthOfFieldFstop = GFstop;
		PP.DepthOfFieldSensorWidth = GSensor;
		PP.bOverride_MotionBlurAmount = GBlur >= 0.f;
		PP.MotionBlurAmount = FMath::Max(GBlur, 0.f);
	}

	void GhostOff()
	{
		if (!GGhost.bOn)
		{
			return;
		}
		GGhost.bOn = false;
		if (APawn* Pawn = GGhost.Pawn.Get())
		{
			Pawn->SetActorLocationAndRotation(GGhost.Home.GetLocation(), GGhost.Home.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
			Pawn->SetActorEnableCollision(GGhost.bHadCollision);
			Pawn->SetActorHiddenInGame(GGhost.bWasHidden);
			if (ACharacter* Ch = Cast<ACharacter>(Pawn))
			{
				Ch->GetCharacterMovement()->Velocity = FVector::ZeroVector;
				Ch->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			}
			if (AController* C = Pawn->GetController())
			{
				C->SetControlRotation(GGhost.HomeControl);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("TRAILER ghost off"));
	}

	void GhostOn(UWorld* World, const FVector& Offset)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			return;
		}
		if (GGhost.bOn && GGhost.Pawn != Pawn)
		{
			GGhost.bOn = false;   // the pawn changed under us (became a bird...): nothing to restore
		}
		GGhost.Offset = Offset;
		if (!GGhost.bOn)
		{
			GGhost.bOn = true;
			GGhost.Pawn = Pawn;
			GGhost.Home = Pawn->GetActorTransform();
			GGhost.HomeControl = PC->GetControlRotation();
			GGhost.bWasHidden = Pawn->IsHidden();
			GGhost.bHadCollision = Pawn->GetActorEnableCollision();
			Pawn->SetActorHiddenInGame(true);
			Pawn->SetActorEnableCollision(false);
			if (ACharacter* Ch = Cast<ACharacter>(Pawn))
			{
				Ch->GetCharacterMovement()->StopMovementImmediately();
				Ch->GetCharacterMovement()->SetMovementMode(MOVE_None);
			}
		}
		if (GCam.IsValid())
		{
			Pawn->SetActorLocation(GCam->GetActorLocation() + GGhost.Offset, false, nullptr, ETeleportType::TeleportPhysics);
		}
		UE_LOG(LogTemp, Display, TEXT("TRAILER ghost on, offset %s"), *Offset.ToString());
	}

	FAutoConsoleCommandWithWorldAndArgs GTrailerCam(TEXT("lyud.Trailer.Cam"),
		TEXT("lyud.Trailer.Cam <x> <y> <z> <pitch> <yaw> [fov] [roll] | off: a free camera (cm, degrees); off: the pawn's view again (and the ghost off)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (!PC)
			{
				return;
			}
			if (Args.Num() < 5)
			{
				GhostOff();
				PC->SetViewTargetWithBlend(PC->GetPawn(), 0.f);
				if (PC->PlayerCameraManager)
				{
					PC->PlayerCameraManager->SetGameCameraCutThisFrame();
				}
				return;
			}
			const FVector At(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
			const FRotator Rot(FCString::Atod(*Args[3]), FCString::Atod(*Args[4]), Args.Num() > 6 ? FCString::Atod(*Args[6]) : 0.0);
			if (!GCam.IsValid() || GCam->GetWorld() != World)
			{
				FActorSpawnParameters P;
				P.ObjectFlags |= RF_Transient;
				GCam = World->SpawnActor<ACameraActor>(At, Rot, P);
				if (!GCam.IsValid())
				{
					return;
				}
				GCam->GetCameraComponent()->bConstrainAspectRatio = false;
			}
			GCam->SetActorLocationAndRotation(At, Rot);
			UCameraComponent* C = GCam->GetCameraComponent();
			C->SetFieldOfView(Args.Num() > 5 ? FCString::Atof(*Args[5]) : 60.f);
			ApplyLens(C);
			if (PC->GetViewTarget() != GCam.Get())
			{
				PC->SetViewTargetWithBlend(GCam.Get(), 0.f);
				if (PC->PlayerCameraManager)
				{
					PC->PlayerCameraManager->SetGameCameraCutThisFrame();
				}
			}
			if (GGhost.bOn)
			{
				if (APawn* Pawn = GGhost.Pawn.Get())
				{
					Pawn->SetActorLocation(At + GGhost.Offset, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerCut(TEXT("lyud.Trailer.Cut"),
		TEXT("lyud.Trailer.Cut: the view jumped; the renderer drops its history this frame."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (PC && PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->SetGameCameraCutThisFrame();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerGhost(TEXT("lyud.Trailer.Ghost"),
		TEXT("lyud.Trailer.Ghost <0|1> [dx dy dz]: the hidden pawn rides with the free camera (+offset, cm); 0 puts it back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() > 0 && FCString::Atoi(*Args[0]) != 0)
			{
				GhostOn(World, Args.Num() > 3 ? FVector(FCString::Atod(*Args[1]), FCString::Atod(*Args[2]), FCString::Atod(*Args[3])) : FVector::ZeroVector);
			}
			else
			{
				GhostOff();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerLens(TEXT("lyud.Trailer.Lens"),
		TEXT("lyud.Trailer.Lens <focus cm|0> [fstop 2.8] [sensor mm 24.89]: depth of field on the free camera (0 = off)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			GFocus = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
			GFstop = Args.Num() > 1 ? FMath::Max(FCString::Atof(*Args[1]), 0.5f) : 2.8f;
			GSensor = Args.Num() > 2 ? FMath::Max(FCString::Atof(*Args[2]), 1.f) : 24.89f;
			if (GCam.IsValid())
			{
				ApplyLens(GCam->GetCameraComponent());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerBlur(TEXT("lyud.Trailer.Blur"),
		TEXT("lyud.Trailer.Blur <amount|-1>: motion blur amount on the free camera (0 = none, 0.5 = film, -1 = the game's own)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			GBlur = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.f;
			if (GCam.IsValid())
			{
				ApplyLens(GCam->GetCameraComponent());
			}
		}));

	// ---- a clean picture -----------------------------------------------------------------------------------------
	void SetVar(const TCHAR* Name, const TCHAR* Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			V->Set(Value, ECVF_SetByConsole);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GTrailerClean(TEXT("lyud.Trailer.Clean"),
		TEXT("lyud.Trailer.Clean <0|1>: 1 = no HUD, hints, canvas subtitles or screen messages; 0 = back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const bool bClean = Args.Num() < 1 || FCString::Atoi(*Args[0]) != 0;
			SetVar(TEXT("lyud.Hud"), bClean ? TEXT("0") : TEXT("1"));
			SetVar(TEXT("lyud.Sail.Hud"), bClean ? TEXT("0") : TEXT("2"));
			SetVar(TEXT("lyud.Bird.HintSeconds"), bClean ? TEXT("0") : TEXT("12"));
			GAreScreenMessagesEnabled = !bClean;
			if (GEngine)
			{
				GEngine->bSubtitlesEnabled = !bClean;
			}
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (PC && PC->GetHUD())
			{
				PC->GetHUD()->bShowHUD = !bClean;
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER clean %d"), bClean ? 1 : 0);
		}));

	// ---- props ---------------------------------------------------------------------------------------------------
	TMap<FName, TWeakObjectPtr<AActor>> GProps;

	FAutoConsoleCommandWithWorldAndArgs GTrailerSpawn(TEXT("lyud.Trailer.Spawn"),
		TEXT("lyud.Trailer.Spawn <tag> <mesh asset path> <x> <y> <z> [yaw] [scale] [pitch] [roll]: a static or skeletal mesh prop; the same tag again moves it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 5)
			{
				return;
			}
			const FName Tag(*Args[0]);
			auto Num = [&Args](int32 I, double Def) { return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : Def; };
			const FVector At(Num(2, 0), Num(3, 0), Num(4, 0));
			const FRotator Rot(Num(7, 0), Num(5, 0), Num(8, 0));
			const FVector Scale(Num(6, 1));
			if (TWeakObjectPtr<AActor>* Old = GProps.Find(Tag))
			{
				if (Old->IsValid())
				{
					(*Old)->Destroy();
				}
			}
			UObject* Asset = StaticLoadObject(UObject::StaticClass(), nullptr, *Args[1]);
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Made = nullptr;
			if (UStaticMesh* SM = Cast<UStaticMesh>(Asset))
			{
				AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(At, Rot, P);
				if (A)
				{
					A->SetMobility(EComponentMobility::Movable);
					A->GetStaticMeshComponent()->SetStaticMesh(SM);
					Made = A;
				}
			}
			else if (USkeletalMesh* SK = Cast<USkeletalMesh>(Asset))
			{
				ASkeletalMeshActor* A = World->SpawnActor<ASkeletalMeshActor>(At, Rot, P);
				if (A)
				{
					A->GetSkeletalMeshComponent()->SetSkeletalMesh(SK);
					Made = A;
				}
			}
			if (!Made)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER spawn %s: no static or skeletal mesh at %s"), *Args[0], *Args[1]);
				return;
			}
			Made->SetActorScale3D(Scale);
			Made->Tags.Add(Tag);
			GProps.Add(Tag, Made);
			UE_LOG(LogTemp, Display, TEXT("TRAILER spawn %s %s at %s"), *Args[0], *Made->GetName(), *At.ToString());
		}));

	FAutoConsoleCommandWithWorldAndArgs GTrailerKill(TEXT("lyud.Trailer.Kill"),
		TEXT("lyud.Trailer.Kill <tag|all>: removes a prop made by lyud.Trailer.Spawn."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Args.Num() < 1)
			{
				return;
			}
			const bool bAll = Args[0] == TEXT("all");
			for (auto It = GProps.CreateIterator(); It; ++It)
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

	FAutoConsoleCommandWithWorldAndArgs GTrailerHide(TEXT("lyud.Trailer.Hide"),
		TEXT("lyud.Trailer.Hide <part of an actor's name> <0|1>: hides (1) or shows (0) every level actor whose name contains it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 1 || Args[0].Len() < 3)
			{
				return;
			}
			const bool bHide = Args.Num() < 2 || FCString::Atoi(*Args[1]) != 0;
			int32 N = 0;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (It->GetName().Contains(Args[0]))
				{
					It->SetActorHiddenInGame(bHide);
					N++;
				}
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER hide %s %d: %d actors"), *Args[0], bHide ? 1 : 0, N);
		}));
}

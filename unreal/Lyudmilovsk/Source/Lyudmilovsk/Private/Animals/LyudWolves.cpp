#include "Animals/LyudWolves.h"

#include "WolfPack.h"
#include "Animals/AnimalActor.h"
#include "Animals/AnimalLife.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dev/LyudDev.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LyudMotion.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/Ephemeris.h"
#include "Sky/LyudSky.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Weather/LyudWeather.h"
#include "World/LyudPrefetch.h"

DEFINE_LOG_CATEGORY_STATIC(LogLyudWolves, Log, All);

namespace LyudWolvesGame
{
	TAutoConsoleVariable<int32> CVarWolves(TEXT("lyud.Wolves"), 1, TEXT("0: no wolves (the pack, its bodies and its voices gone at once; A/B)."));
	TAutoConsoleVariable<int32> CVarShy(TEXT("lyud.Wolves.Shy"), 1, TEXT("0: the wolves let the player walk right up to them (shots)."));
	TAutoConsoleVariable<float> CVarDraw(TEXT("lyud.Wolves.DrawDistance"), 1500.f, TEXT("Metres from the camera to the pack within which its wolves are drawn."), ECVF_Scalability);
	TAutoConsoleVariable<float> CVarVolume(TEXT("lyud.Wolves.Volume"), 1.f, TEXT("The howls' loudness (1 as mixed)."));
	TAutoConsoleVariable<float> CVarEcho(TEXT("lyud.Wolves.Echo"), 0.28f, TEXT("How loud each howl's echo off the other cone is, of the howl (0: none)."));
	TAutoConsoleVariable<float> CVarShotTurn(TEXT("lyud.Wolves.ShotTurn"), 0.f, TEXT("During lyud.Wolves.Shot: degrees the wolves stand turned off the moon (70: in profile against its disc)."));
	TAutoConsoleVariable<float> CVarShotMoon(TEXT("lyud.Wolves.ShotMoon"), 14.5f, TEXT("The moon's height (deg) lyud.Wolves.Shot looks for, within lyud.Wolves.ShotMoonSpan of it."));
	TAutoConsoleVariable<float> CVarShotMoonSpan(TEXT("lyud.Wolves.ShotMoonSpan"), 5.5f, TEXT("See lyud.Wolves.ShotMoon."));
	TAutoConsoleVariable<float> CVarShotMoonLit(TEXT("lyud.Wolves.ShotMoonLit"), 0.8f, TEXT("The least lit part of the moon (0-1) lyud.Wolves.Shot takes; 0.97: a full disc."));
	TAutoConsoleVariable<int32> CVarDebug(TEXT("lyud.Wolves.Debug"), 0, TEXT("1: the pack's state on the log every few seconds."));

	EAnimalActivity ActivityOf(LyudWolves::EPose P)
	{
		using LyudWolves::EPose;
		switch (P)
		{
		case EPose::Sleep: return EAnimalActivity::Sleep;
		case EPose::Rest: return EAnimalActivity::Rest;
		case EPose::Sit: return EAnimalActivity::Sit;
		case EPose::Stand: return EAnimalActivity::Stand;
		case EPose::Watch: return EAnimalActivity::Watch;
		case EPose::Sniff: return EAnimalActivity::Sniff;
		case EPose::Groom: return EAnimalActivity::Groom;
		case EPose::Walk: return EAnimalActivity::Walk;
		case EPose::Trot: return EAnimalActivity::Trot;
		case EPose::Howl: return EAnimalActivity::Howl;
		case EPose::HowlStand: return EAnimalActivity::HowlStand;
		}
		return EAnimalActivity::Stand;
	}

	ULyudWolvesSubsystem* WolvesOf(UWorld* World)
	{
		return World ? World->GetSubsystem<ULyudWolvesSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GHowlCmd(TEXT("lyud.Wolves.Howl"),
		TEXT("lyud.Wolves.Howl [old_cone|high_rim]: the pack howls now (put on that rock, or the nearest one if it isn't on one)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULyudWolvesSubsystem* W = WolvesOf(World))
			{
				W->Howl(Args.Num() > 0 ? FName(*Args[0]) : NAME_None);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GShotCmd(TEXT("lyud.Wolves.Shot"),
		TEXT("lyud.Wolves.Shot [rock=old_cone] [distance m=30] [height m=0] [days ahead=40]: the trailer's shot. The clock goes to the next night with a bright moon 9-20 deg up, the sky clear, the pack on the rock across the moon howling back to back, the player downhill on the far side looking up at them."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULyudWolvesSubsystem* W = WolvesOf(World))
			{
				W->SetUpShot(Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("old_cone")), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 30.f,
					Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.f, Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 40);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GEndShotCmd(TEXT("lyud.Wolves.EndShot"), TEXT("Back to the pack's own night after lyud.Wolves.Shot."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudWolvesSubsystem* W = WolvesOf(World))
			{
				W->EndShot();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GReportCmd(TEXT("lyud.Wolves.Report"), TEXT("The wolf pack's state on the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ULyudWolvesSubsystem* W = WolvesOf(World))
			{
				UE_LOG(LogLyudWolves, Display, TEXT("%s"), *W->Report());
			}
		}));

	LyudDev::FAutoAction GDevHowl(TEXT("wolves.howl"), TEXT("wolves"), TEXT("dev.action.wolves.howl"), [](UWorld* World)
	{
		if (ULyudWolvesSubsystem* W = WolvesOf(World))
		{
			W->Howl();
		}
	});

	LyudDev::FAutoAction GDevShot(TEXT("wolves.shot"), TEXT("wolves"), TEXT("dev.action.wolves.shot"), [](UWorld* World)
	{
		if (ULyudWolvesSubsystem* W = WolvesOf(World))
		{
			W->SetUpShot(TEXT("old_cone"), 30.f, 0.f, 40);
		}
	});
}

ULyudWolvesSubsystem* ULyudWolvesSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudWolvesSubsystem>() : nullptr;
}

bool ULyudWolvesSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULyudWolvesSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudWolvesSubsystem, STATGROUP_Tickables);
}

void ULyudWolvesSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bLoaded = LoadData();
	bReset = false;
	BuildAttenuation();
}

void ULyudWolvesSubsystem::Deinitialize()
{
	for (AAnimalActor* B : Bodies)
	{
		if (IsValid(B))
		{
			B->Destroy();
		}
	}
	Bodies.Reset();
	Voices.Reset();
	Echoes.Reset();
	Bed = nullptr;
	PendingEchoes.Reset();
	Pack.Reset();
	Super::Deinitialize();
}

bool ULyudWolvesSubsystem::LoadData()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("AnimalsData/wolves.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogLyudWolves, Warning, TEXT("no %s: no wolves (tools/wolves/wolves_map.py)"), *Path);
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogLyudWolves, Warning, TEXT("%s does not parse"), *Path);
		return false;
	}
	Pack = MakeShared<LyudWolves::FPack>();
	LyudWolves::FPack& P = *Pack;
	if (const TSharedPtr<FJsonObject>* Den = nullptr; Root->TryGetObjectField(TEXT("den"), Den))
	{
		P.Den = LyudWolves::V2((float)(*Den)->GetNumberField(TEXT("x")), (float)(*Den)->GetNumberField(TEXT("y")));
		P.DenR = (float)(*Den)->GetNumberField(TEXT("r"));
		DenZ = (float)(*Den)->GetNumberField(TEXT("z")) * 100.f;
	}
	const TArray<TSharedPtr<FJsonValue>>* Rocks = nullptr;
	if (Root->TryGetArrayField(TEXT("rocks"), Rocks))
	{
		for (const TSharedPtr<FJsonValue>& V : *Rocks)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudWolves::FRock R;
			R.Id = TCHAR_TO_UTF8(*O->GetStringField(TEXT("id")));
			R.At = LyudWolves::V2((float)O->GetNumberField(TEXT("x")), (float)O->GetNumberField(TEXT("y")));
			R.Z = (float)O->GetNumberField(TEXT("z"));
			P.Rocks.push_back(R);
		}
	}
	const TSharedPtr<FJsonObject>* Routes = nullptr;
	if (Root->TryGetObjectField(TEXT("routes"), Routes))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : (*Routes)->Values)
		{
			FString A, B;
			if (!KV.Key.Split(TEXT("-"), &A, &B))
			{
				continue;
			}
			LyudWolves::FRoute R;
			R.From = TCHAR_TO_UTF8(*A);
			R.To = TCHAR_TO_UTF8(*B);
			for (const TSharedPtr<FJsonValue>& Pt : KV.Value->AsArray())
			{
				const TArray<TSharedPtr<FJsonValue>>& XY = Pt->AsArray();
				if (XY.Num() >= 2)
				{
					R.Points.push_back(LyudWolves::V2((float)XY[0]->AsNumber(), (float)XY[1]->AsNumber()));
					if (XY.Num() >= 3)
					{
						KnownZ.Add(FVector(XY[0]->AsNumber(), XY[1]->AsNumber(), XY[2]->AsNumber() * 100.0));
					}
				}
			}
			P.Routes.push_back(R);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Wolves = nullptr;
	if (Root->TryGetArrayField(TEXT("pack"), Wolves))
	{
		for (const TSharedPtr<FJsonValue>& V : *Wolves)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			LyudWolves::FWolfSpec S;
			S.Id = TCHAR_TO_UTF8(*O->GetStringField(TEXT("id")));
			S.Role = TCHAR_TO_UTF8(*O->GetStringField(TEXT("role")));
			S.Coat = (int)O->GetIntegerField(TEXT("coat"));
			S.Size = (float)O->GetNumberField(TEXT("size"));
			const FString Voice = O->GetStringField(TEXT("voice"));
			S.Voice = Voice == TEXT("low") ? LyudWolves::EVoice::Low : (Voice == TEXT("high") ? LyudWolves::EVoice::High : LyudWolves::EVoice::Yip);
			S.Pitch = (float)O->GetNumberField(TEXT("pitch"));
			P.Specs.push_back(S);
		}
	}
	if (P.Specs.empty() || P.Rocks.empty())
	{
		UE_LOG(LogLyudWolves, Warning, TEXT("%s has no pack or no rocks"), *Path);
		Pack.Reset();
		return false;
	}
	P.Init();
	for (const LyudWolves::FRock& R : P.Rocks)
	{
		KnownZ.Add(FVector(R.At.X, R.At.Y, R.Z * 100.0));
	}
	KnownZ.Add(FVector(P.Den.X, P.Den.Y, DenZ));
	const int32 N = (int32)P.Specs.size();
	GroundZ.Init(0.f, N);
	GroundPitch.Init(0.f, N);
	TracedAt.Init(-1.0, N);
	bHaveGround.Init(false, N);
	Bodies.SetNum(N);
	Voices.SetNum(N);
	UE_LOG(LogLyudWolves, Log, TEXT("wolves: %d in the pack, %d rocks, %d routes"), N, (int32)P.Rocks.size(), (int32)P.Routes.size());
	return true;
}

void ULyudWolvesSubsystem::BuildAttenuation()
{
	// a howl carries: full within 25 m, falling off like a real source in open air to -42 dB at 3 km, the far ones
	// dulled as the air takes their highs (1.8 kHz left at the edge)
	Air = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& A = Air->Attenuation;
	A.bAttenuate = true;
	A.bSpatialize = true;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector(2500.f, 0.f, 0.f);
	A.FalloffDistance = 300000.f;
	A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	A.dBAttenuationAtMax = -42.f;
	A.bAttenuateWithLPF = true;
	A.LPFRadiusMin = 5000.f;
	A.LPFRadiusMax = 250000.f;
	A.LPFFrequencyAtMin = 20000.f;
	A.LPFFrequencyAtMax = 1800.f;
}

void ULyudWolvesSubsystem::LoadSounds()
{
	if (bSoundsLoaded)
	{
		return;
	}
	bSoundsLoaded = true;
	auto Load = [](const TCHAR* Id, TArray<TObjectPtr<USoundBase>>& Pool)
	{
		for (int32 N = 1; N <= 12; N++)
		{
			const FString P = FString::Printf(TEXT("/Game/Audio/Wolves/S_%s_%02d.S_%s_%02d"), Id, N, Id, N);
			USoundBase* S = LoadObject<USoundBase>(nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!S)
			{
				break;
			}
			Pool.Add(S);
		}
	};
	Load(TEXT("wolf_howl_low"), PoolLow);
	Load(TEXT("wolf_howl_high"), PoolHigh);
	Load(TEXT("wolf_yip"), PoolYip);
	Load(TEXT("wolf_chorus"), PoolChorus);
	Load(TEXT("wolf_howl_far"), PoolFar);
	UE_LOG(LogLyudWolves, Log, TEXT("wolf voices: %d low, %d high, %d yips, %d choruses, %d far"), PoolLow.Num(), PoolHigh.Num(), PoolYip.Num(), PoolChorus.Num(), PoolFar.Num());
}

ALyudSky* ULyudWolvesSubsystem::FindSky()
{
	if (!Sky.IsValid())
	{
		if (TActorIterator<ALyudSky> It(GetWorld()); It)
		{
			Sky = *It;
		}
	}
	return Sky.Get();
}

void ULyudWolvesSubsystem::MakeInput(LyudWolves::FInput& In, float Dt) const
{
	In.Dt = Dt;
	const ALyudSky* S = Sky.Get();
	if (S)
	{
		In.bNight = S->SunAltitude() < -6.f;
		In.MoonAltDeg = S->MoonAltitude();
		const FVector D = S->MoonDirection();
		In.MoonDir = LyudWolves::V2((float)D.X, (float)D.Y);
		In.MoonLit = S->MoonLitFraction();
	}
	if (const ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(this))
	{
		In.Cloud = W->GetSky().Cloud;
	}
	const FDateTime Now = UGameCalendar::NowIn(GetWorld());
	In.NightIndex = (int)FMath::FloorToDouble((Now - FTimespan::FromHours(12.0) - FDateTime(2026, 10, 20)).GetTotalDays());
	In.bShy = LyudWolvesGame::CVarShy.GetValueOnGameThread() != 0;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			const FVector2D M = ToMap(Pawn->GetActorLocation());
			In.bPlayer = true;
			In.Player = LyudWolves::V2((float)M.X, (float)M.Y);
			In.PlayerSpeed = (float)Pawn->GetVelocity().Size2D() / 100.f;
		}
	}
}

int32 ULyudWolvesSubsystem::RockIndex(FName Rock) const
{
	return Pack && !Rock.IsNone() ? Pack->FindRock(TCHAR_TO_UTF8(*Rock.ToString())) : -1;
}

float ULyudWolvesSubsystem::GuessZ(float MapX, float MapY) const
{
	// the nearest point whose land height the data gives (route points, rocks, the den): the start of a trace
	float Best = TNumericLimits<float>::Max(), Z = DenZ;
	for (const FVector& K : KnownZ)
	{
		const float D = FMath::Square((float)K.X - MapX) + FMath::Square((float)K.Y - MapY);
		if (D < Best)
		{
			Best = D;
			Z = (float)K.Z;
		}
	}
	return Z;
}

float ULyudWolvesSubsystem::TraceGround(float MapX, float MapY, float FromZ) const
{
	// from a little over the ground it stood on (a wolf climbs a few cm a frame): never from the sky, where a tree's
	// crown would catch the trace; a long way down from higher up when that finds nothing (a jump, the first time)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(WolfGround), false);
	for (const AAnimalActor* B : Bodies)
	{
		if (B)
		{
			Q.AddIgnoredActor(B);
		}
	}
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn())
	{
		Q.AddIgnoredActor(PC->GetPawn());
	}
	FHitResult Hit;
	const FVector2D XY(MapX * 100.0, PortalFaceY + MapY * 100.0);
	if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(XY, FromZ + 300.f), FVector(XY, FromZ - 1500.f), ECC_Visibility, Q))
	{
		return (float)Hit.ImpactPoint.Z;
	}
	if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(XY, FromZ + 3000.f), FVector(XY, FromZ - 8000.f), ECC_Visibility, Q))
	{
		return (float)Hit.ImpactPoint.Z;
	}
	return FromZ;
}

FVector ULyudWolvesSubsystem::HeadOf(int32 I) const
{
	const LyudWolves::FWolf& W = Pack->Wolves[I];
	const float Size = Pack->Specs[I].Size;
	return ToWorld(W.Pos.X + FMath::Cos(W.Yaw) * 0.45f * Size, W.Pos.Y + FMath::Sin(W.Yaw) * 0.45f * Size, (bHaveGround[I] ? GroundZ[I] : GuessZ(W.Pos.X, W.Pos.Y)) + 85.f * Size);
}

FVector ULyudWolvesSubsystem::GetPackCentre() const
{
	if (!Pack)
	{
		return FVector::ZeroVector;
	}
	const LyudWolves::V2 C = Pack->Centre();
	float Z = 0.f;
	int32 N = 0;
	for (int32 I = 0; I < GroundZ.Num(); I++)
	{
		if (bHaveGround[I])
		{
			Z += GroundZ[I];
			N++;
		}
	}
	return ToWorld(C.X, C.Y, N ? Z / (float)N : GuessZ(C.X, C.Y));
}

bool ULyudWolvesSubsystem::IsHowling() const
{
	return Pack && Pack->Howling() > 0;
}

void ULyudWolvesSubsystem::PlayHowl(const LyudWolves::FHowlEvent& E, float ListenerDistM)
{
	LoadSounds();
	const TArray<TObjectPtr<USoundBase>>& Pool = E.Voice == LyudWolves::EVoice::Low ? PoolLow : (E.Voice == LyudWolves::EVoice::High ? PoolHigh : (PoolYip.Num() ? PoolYip : PoolHigh));
	if (Pool.Num() == 0)
	{
		return;     // no voices imported yet: the pack keeps its own howl lengths
	}
	USoundBase* S = Pool[E.Variant % Pool.Num()];
	if (!S)
	{
		return;
	}
	// each howl a shade off its wolf's own pitch, so the same recording never sounds twice alike
	const float Pitch = E.Pitch * (0.97f + 0.06f * (float)((E.Variant / 7) % 11) / 10.f);
	const float Base = E.Voice == LyudWolves::EVoice::Low ? 1.f : (E.Voice == LyudWolves::EVoice::High ? 0.9f : 0.65f);
	const ALyudSky* SkyNow = Sky.Get();
	const bool bIndoors = SkyNow && !SkyNow->IsPlayerOutdoors();
	const float Volume = Base * LyudWolvesGame::CVarVolume.GetValueOnGameThread() * (bIndoors ? 0.35f : 1.f);
	const FVector Head = HeadOf(E.Wolf);
	if (UAudioComponent* Old = Voices.IsValidIndex(E.Wolf) ? Voices[E.Wolf].Get() : nullptr; IsValid(Old))
	{
		Old->FadeOut(0.3f, 0.f);
	}
	UAudioComponent* AC = UGameplayStatics::SpawnSoundAtLocation(this, S, Head, FRotator::ZeroRotator, Volume, Pitch, 0.f, Air, nullptr, true);
	if (AC && bIndoors)
	{
		AC->SetLowPassFilterEnabled(true);
		AC->SetLowPassFilterFrequency(500.f);
	}
	if (Voices.IsValidIndex(E.Wolf))
	{
		Voices[E.Wolf] = AC;
	}
	const float Length = S->GetDuration() / FMath::Max(Pitch, 0.3f);
	if (Length > 0.5f && Length < 60.f)
	{
		Pack->SetHowlLength(E.Wolf, Length - 0.15f);
	}
	// the echo off the other hill a second later, dull and quiet
	if (LyudWolvesGame::CVarEcho.GetValueOnGameThread() > 0.f)
	{
		FPendingEcho P;
		P.Wolf = E.Wolf;
		P.At = GetWorld()->GetTimeSeconds() + 0.9 + 0.5 * (double)((E.Variant % 13) / 12.f);
		P.Sound = S;
		P.Pitch = Pitch;
		P.Volume = Volume * LyudWolvesGame::CVarEcho.GetValueOnGameThread();
		PendingEchoes.Add(P);
	}
	// from afar the pack is one sound: a chorus under the single voices (yips and voices one can't pick out)
	if (E.bLeader && ListenerDistM > 350.f && PoolChorus.Num() > 0)
	{
		if (IsValid(Bed))
		{
			Bed->FadeOut(1.f, 0.f);
		}
		Bed = UGameplayStatics::SpawnSoundAtLocation(this, PoolChorus[E.Variant % PoolChorus.Num()], GetPackCentre() + FVector(0, 0, 100), FRotator::ZeroRotator,
			0.7f * LyudWolvesGame::CVarVolume.GetValueOnGameThread() * (bIndoors ? 0.35f : 1.f), 1.f, 2.5f, Air, nullptr, true);
	}
}

void ULyudWolvesSubsystem::HideBodies()
{
	for (AAnimalActor* B : Bodies)
	{
		if (B && !B->IsHidden())
		{
			B->SetActorHiddenInGame(true);
			B->SetActorTickEnabled(false);
		}
	}
}

void ULyudWolvesSubsystem::UpdateBodies(float Dt, const FVector& Camera)
{
	const LyudWolves::FPack& P = *Pack;
	const FVector Centre = GetPackCentre();
	const float CamDistM = (float)FVector::Dist(Camera, Centre) / 100.f;
	if (CamDistM > LyudWolvesGame::CVarDraw.GetValueOnGameThread())
	{
		HideBodies();
		return;
	}
	if (BodyBreed.IsNone())
	{
		// the Wolf breed once it's imported (blender/animals: build_animal.py Wolf --gen, import_animals.sh Wolf); a grey
		// shepherd in its clothes till then
		BodyBreed = FPackageName::DoesPackageExist(TEXT("/Game/Animals/Wolf/SK_Wolf")) ? FName(TEXT("Wolf")) : FName(TEXT("Shepherd"));
		UE_LOG(LogLyudWolves, Log, TEXT("wolves drawn as %s"), *BodyBreed.ToString());
	}
	if (!ULyudPrefetch::FolderReady(this, FString::Printf(TEXT("/Game/Animals/%s"), *BodyBreed.ToString()), nullptr, true))
	{
		return;
	}
	const bool bWolfBreed = BodyBreed == TEXT("Wolf");
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 I = 0; I < (int32)P.Wolves.size(); I++)
	{
		const LyudWolves::FWolf& W = P.Wolves[I];
		const LyudWolves::FWolfSpec& S = P.Specs[I];
		// the ground under it: every frame near the camera, a few times a second further off
		const float YawDeg = FMath::RadiansToDegrees(W.Yaw) + (P.bShot ? LyudWolvesGame::CVarShotTurn.GetValueOnGameThread() : 0.f);
		const float WolfDistM = (float)FVector::Dist2D(Camera, ToWorld(W.Pos.X, W.Pos.Y, 0.f)) / 100.f;
		if (!bHaveGround[I] || Now - TracedAt[I] > (WolfDistM < 150.f ? 0.0 : 0.3))
		{
			const float From = bHaveGround[I] ? GroundZ[I] : GuessZ(W.Pos.X, W.Pos.Y);
			GroundZ[I] = TraceGround(W.Pos.X, W.Pos.Y, From);
			bHaveGround[I] = true;
			TracedAt[I] = Now;
			GroundPitch[I] = 0.f;
			if (WolfDistM < 120.f)
			{
				// the body along the slope under its paws (no foot IK: anything less than the whole slope leaves the
				// hind paws in the air on a cone's top)
				const float L = 0.4f * S.Size, C = FMath::Cos(FMath::DegreesToRadians(YawDeg)), Sn = FMath::Sin(FMath::DegreesToRadians(YawDeg));
				const float Zf = TraceGround(W.Pos.X + C * L, W.Pos.Y + Sn * L, GroundZ[I]);
				const float Zb = TraceGround(W.Pos.X - C * L, W.Pos.Y - Sn * L, GroundZ[I]);
				GroundPitch[I] = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2((Zf - Zb) / 100.f, 2.f * L)), -30.f, 30.f);
			}
		}
		const FVector At = ToWorld(W.Pos.X, W.Pos.Y, GroundZ[I]);
		const EAnimalActivity Act = LyudWolvesGame::ActivityOf(W.Pose);
		AAnimalActor* Body = Bodies[I];
		if (!Body)
		{
			const FTransform T(FRotator(0.f, YawDeg, 0.f), At);
			Body = GetWorld()->SpawnActorDeferred<AAnimalActor>(AAnimalActor::StaticClass(), T, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (!Body)
			{
				continue;
			}
			Body->Breed = BodyBreed;
			Body->Coat = bWolfBreed ? S.Coat : 1;      // the shepherd's grey sable
			Body->Size = S.Size * (bWolfBreed ? 1.f : 1.12f);
			Body->Seed = 401 + I;
			Body->InitialActivity = Act;
			Body->SetFlags(RF_Transient);
			Body->FinishSpawning(T);
			LyudMotion::ApplyAnimRate(Body->Body, false);
			Body->Body->SetRelativeScale3D(FVector(Body->Size));
			Body->FitAnimRate();
			Bodies[I] = Body;
		}
		if (Body->IsHidden())
		{
			Body->SetActorHiddenInGame(false);
			Body->SetActorTickEnabled(true);
			Body->ResetPlace();
		}
		Body->Place(At, YawDeg, GroundPitch[I], 0.f, WolfDistM > 50.f, Dt);
		Body->SetActivity(Act, W.Speed * 100.f);
		if (W.bLook)
		{
			Body->SetLookTarget(ToWorld(W.LookAt.X, W.LookAt.Y, GroundZ[I] + 150.f), true);
		}
		else
		{
			Body->SetLookTarget(FVector::ZeroVector, false);
		}
		// a wolf's tail hardly wags; tense when it watches a person
		Body->SetMood(W.bHowling ? 0.2f : 0.f, P.Phase == LyudWolves::EPhase::Wary ? 0.35f : 0.f, 0.f);
		const bool bShadow = WolfDistM < (Body->Body->CastShadow ? 88.f : 72.f);
		if (Body->Body->CastShadow != bShadow)
		{
			Body->Body->SetCastShadow(bShadow);
		}
	}
}

void ULyudWolvesSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!bLoaded || !Pack || !World || LyudWolvesGame::CVarWolves.GetValueOnGameThread() == 0)
	{
		HideBodies();
		for (TObjectPtr<UAudioComponent>& V : Voices)
		{
			if (IsValid(V))
			{
				V->FadeOut(0.3f, 0.f);
				V = nullptr;
			}
		}
		return;
	}
	FindSky();
	LyudWolves::FInput In;
	MakeInput(In, DeltaTime);
	// the clock moved (developer mode, a load, the shot): put the pack where the new hour would have it
	const FDateTime Now = UGameCalendar::NowIn(World);
	if (!bReset || FMath::Abs((Now - LastClock).GetTotalSeconds()) > 300.0)
	{
		if (!bShotClock)
		{
			Pack->Reset(In);
			for (int32 I = 0; I < bHaveGround.Num(); I++)
			{
				bHaveGround[I] = false;
			}
		}
		bReset = true;
		bShotClock = false;
	}
	LastClock = Now;

	std::vector<LyudWolves::FHowlEvent> Events;
	Pack->Step(In, Events);

	FVector Camera = FVector::ZeroVector;
	if (const APlayerController* PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager)
	{
		Camera = PC->PlayerCameraManager->GetCameraLocation();
	}
	const float ListenerDistM = (float)FVector::Dist(Camera, GetPackCentre()) / 100.f;
	for (const LyudWolves::FHowlEvent& E : Events)
	{
		PlayHowl(E, ListenerDistM);
	}
	// a howl cut short (the pack startled, dawn): its voice fades with it
	for (int32 I = 0; I < Voices.Num() && I < (int32)Pack->Wolves.size(); I++)
	{
		if (IsValid(Voices[I]) && !Pack->Wolves[I].bHowling && Pack->Phase == LyudWolves::EPhase::Wary)
		{
			Voices[I]->FadeOut(0.6f, 0.f);
			Voices[I] = nullptr;
		}
	}
	// echoes due
	const double T = World->GetTimeSeconds();
	for (int32 K = PendingEchoes.Num() - 1; K >= 0; K--)
	{
		const FPendingEcho& P = PendingEchoes[K];
		if (T < P.At)
		{
			continue;
		}
		if (USoundBase* S = P.Sound.Get())
		{
			// off the other cone (the hill across from the one they howl on), or a slope 300 m behind them
			FVector From = GetPackCentre() + (GetPackCentre() - Camera).GetSafeNormal2D() * 30000.f;
			if (Pack->Rocks.size() > 1)
			{
				const int32 Other = (Pack->Rock + 1) % (int32)Pack->Rocks.size();
				const LyudWolves::FRock& R = Pack->Rocks[Other];
				From = ToWorld(R.At.X, R.At.Y, R.Z * 100.f + 500.f);
			}
			if (UAudioComponent* AC = UGameplayStatics::SpawnSoundAtLocation(this, S, From, FRotator::ZeroRotator, P.Volume, P.Pitch, 0.f, Air, nullptr, true))
			{
				AC->SetLowPassFilterEnabled(true);
				AC->SetLowPassFilterFrequency(1600.f);
			}
		}
		PendingEchoes.RemoveAtSwap(K);
	}
	UpdateBodies(DeltaTime, Camera);

	if (LyudWolvesGame::CVarDebug.GetValueOnGameThread() && (DebugT += DeltaTime) > 3.f)
	{
		DebugT = 0.f;
		UE_LOG(LogLyudWolves, Display, TEXT("%s"), *Report());
	}
}

void ULyudWolvesSubsystem::Howl(FName Rock)
{
	if (!Pack)
	{
		return;
	}
	FindSky();
	LyudWolves::FInput In;
	MakeInput(In, 0.f);
	Pack->ForceHowl(In, RockIndex(Rock), false);
	for (int32 I = 0; I < bHaveGround.Num(); I++)
	{
		bHaveGround[I] = false;
	}
	UE_LOG(LogLyudWolves, Display, TEXT("wolves howl on %s"), Pack->Rock >= 0 ? UTF8_TO_TCHAR(Pack->Rocks[Pack->Rock].Id.c_str()) : TEXT("?"));
}

void ULyudWolvesSubsystem::EndShot()
{
	if (Pack)
	{
		Pack->bShot = false;
	}
}

bool ULyudWolvesSubsystem::SetUpShot(FName Rock, float DistanceM, float HeightM, int32 DaysAhead)
{
	UWorld* World = GetWorld();
	ALyudSky* S = FindSky();
	UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
	if (!Pack || !S || !Cal)
	{
		UE_LOG(LogLyudWolves, Warning, TEXT("lyud.Wolves.Shot: no pack, sky or calendar here"));
		return false;
	}
	const int32 R = FMath::Max(RockIndex(Rock), 0);
	// the next night with a bright moon low over the horizon (9-20 deg: big against the cone's top seen from below), the
	// sun well down; 10-minute steps from now
	const FDateTime From = UGameCalendar::NowIn(World);
	FDateTime Found;
	FSkyPosition MoonAt;
	double Phase = 0.0;
	const double MoonWant = LyudWolvesGame::CVarShotMoon.GetValueOnGameThread(), MoonSpan = LyudWolvesGame::CVarShotMoonSpan.GetValueOnGameThread();
	bool bFound = false;
	for (int32 Step = 0; Step < DaysAhead * 144 && !bFound; Step++)
	{
		const FDateTime Local = From + FTimespan::FromMinutes(10.0 * Step);
		const FDateTime Utc = Local - FTimespan::FromHours(S->UtcOffsetHours);
		const FSkyPosition Sun = LyudEphemeris::Sun(Utc, S->LatitudeDeg, S->LongitudeDeg);
		if (Sun.AltitudeDeg > -12.0)
		{
			continue;
		}
		double Ph = 0.0;
		const FSkyPosition M = LyudEphemeris::Moon(Utc, S->LatitudeDeg, S->LongitudeDeg, &Ph);
		if (FMath::Abs(M.AltitudeDeg - MoonWant) <= MoonSpan && Ph >= LyudWolvesGame::CVarShotMoonLit.GetValueOnGameThread())
		{
			Found = Local;
			MoonAt = M;
			Phase = Ph;
			bFound = true;
		}
	}
	if (!bFound)
	{
		UE_LOG(LogLyudWolves, Warning, TEXT("lyud.Wolves.Shot: no night with a bright low moon in the next %d days"), DaysAhead);
		return false;
	}
	Cal->SetNow(Found - FTimespan::FromHours(S->HourOffset));
	// a clear sky for the moon
	if (ULyudWeatherSubsystem* W = ULyudWeatherSubsystem::Get(World))
	{
		W->SetPreset(TEXT("clear"));
	}
	// the moon's direction on the ground, as the sky will draw it (ALyudSky::WorldDirection)
	const FVector North = FRotator(0.0, S->NorthYawDeg, 0.0).RotateVector(FVector(0.0, 1.0, 0.0));
	const FVector East = FVector::CrossProduct(FVector::UpVector, North);
	const FVector Enu = MoonAt.EastNorthUp();
	const FVector MoonDir = (East * Enu.X + North * Enu.Y + FVector::UpVector * Enu.Z).GetSafeNormal();
	LyudWolves::FInput In;
	MakeInput(In, 0.f);
	In.bNight = true;
	In.MoonAltDeg = (float)MoonAt.AltitudeDeg;
	In.MoonDir = LyudWolves::V2((float)MoonDir.X, (float)MoonDir.Y);
	In.MoonLit = (float)Phase;
	In.Cloud = 0.f;
	Pack->ForceHowl(In, R, true);
	bShotClock = true;               // the jump of the clock is ours: no reset on the next tick
	for (int32 I = 0; I < bHaveGround.Num(); I++)
	{
		bHaveGround[I] = false;
	}
	// the player downhill on the far side of the pack from the moon, looking up past them at it
	const LyudWolves::FRock& Top = Pack->Rocks[R];
	const float TopZ = TraceGround(Top.At.X, Top.At.Y, Top.Z * 100.f);
	const FVector2D Dir = FVector2D(MoonDir.X, MoonDir.Y).GetSafeNormal();
	const float Cx = Top.At.X - (float)Dir.X * DistanceM, Cy = Top.At.Y - (float)Dir.Y * DistanceM;
	const float Ground = TraceGround(Cx, Cy, TopZ);
	const float EyeZ = Ground + 160.f + HeightM * 100.f;
	const float ToWolves = FMath::RadiansToDegrees(FMath::Atan2((TopZ + 70.f - EyeZ) / 100.f, DistanceM));
	const float Pitch = FMath::Lerp(ToWolves, (float)MoonAt.AltitudeDeg, 0.4f);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2((float)Dir.Y, (float)Dir.X));
	const FVector At = ToWorld(Cx, Cy, Ground + HeightM * 100.f);
	LyudDev::TeleportWorld(World, At, Yaw, HeightM <= 0.f, Pitch);
	UE_LOG(LogLyudWolves, Display, TEXT("wolves shot: game clock %s, moon %.1f deg up at azimuth %.1f, lit %.2f; pack on %s (top Z %.0f cm); camera at map %.1f %.1f, yaw %.1f pitch %.1f, %.0f m off"),
		*Found.ToString(TEXT("%Y-%m-%d %H:%M")), MoonAt.AltitudeDeg, MoonAt.AzimuthDeg, Phase, UTF8_TO_TCHAR(Top.Id.c_str()), TopZ, Cx, Cy, Yaw, Pitch, DistanceM);
	return true;
}

FString ULyudWolvesSubsystem::Report() const
{
	if (!Pack)
	{
		return TEXT("wolves: no pack (no data)");
	}
	const LyudWolves::FPack& P = *Pack;
	const LyudWolves::V2 C = P.Centre();
	int32 Drawn = 0;
	for (const AAnimalActor* B : Bodies)
	{
		Drawn += B && !B->IsHidden() ? 1 : 0;
	}
	FString Out = FString::Printf(TEXT("wolves: %s%s on/to %s, %d howling, centre map %.0f %.0f, sessions %d, howls %d, drawn %d as %s, voices %d/%d/%d; %s"),
		UTF8_TO_TCHAR(LyudWolves::FPack::PhaseName(P.Phase)), P.bShot ? TEXT(" (shot)") : TEXT(""), P.Rock >= 0 && P.Rock < (int32)P.Rocks.size() ? UTF8_TO_TCHAR(P.Rocks[P.Rock].Id.c_str()) : TEXT("-"),
		P.Howling(), C.X, C.Y, P.Sessions, P.HowlsTotal, Drawn, *BodyBreed.ToString(), PoolLow.Num(), PoolHigh.Num(), PoolYip.Num(), UTF8_TO_TCHAR(P.LastWhy.c_str()));
	if (const ALyudSky* S = Sky.Get())
	{
		Out += FString::Printf(TEXT("; moon %.1f deg, lit %.2f, sun %.1f deg"), S->MoonAltitude(), S->MoonLitFraction(), S->SunAltitude());
	}
	return Out;
}

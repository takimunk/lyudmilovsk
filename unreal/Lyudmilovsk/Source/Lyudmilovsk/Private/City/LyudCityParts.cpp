#include "City/LyudCityParts.h"

#include "World/LyudDrawDistance.h"
#include "Audio/LyudSoundscape.h"
#include "City/LyudCityThings.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LyudMath.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#if __has_include("Dev/LyudDev.h")
#include "Dev/LyudDev.h"
#define LYUD_CITY_PARTS_DEV 1
#else
#define LYUD_CITY_PARTS_DEV 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLyudCityParts, Log, All);

namespace LyudCityPartsImpl
{
	/** A plot's parts come into the world within this of their sphere (cm) and go past HideCm (no flicker on the edge). */
	constexpr float ShowCm = 2500.f;
	constexpr float HideCm = 3500.f;
	/** The polls: every PollSeconds the shown parts' targets; every NearEvery-th poll the plots near the hero. */
	constexpr float PollSeconds = 0.1f;
	constexpr int32 NearEvery = 5;
	/** How long a full open or shut takes (s): a leaf or a door, a sash, a drawer. Shorter for a part half way. */
	constexpr float SwingSeconds = 0.5f;
	constexpr float SashSeconds = 0.55f;
	constexpr float SlideSeconds = 0.42f;
	constexpr float MinSeconds = 0.15f;
	/** Opening waits this long (s), so the hand (UHeroReachComponent::TouchToward, a quarter second out) is at the handle as
	 *  the leaf starts. */
	constexpr float OpenWait = 0.12f;

	FString MeshPath(FName Type)
	{
		const FString T = Type.ToString();
		return FString::Printf(TEXT("/Game/City/Parts/SM_CityPart_%s.SM_CityPart_%s"), *T, *T);
	}

	FString PackageOf(FName Type)
	{
		return FString::Printf(TEXT("/Game/City/Parts/SM_CityPart_%s"), *Type.ToString());
	}

	FAutoConsoleCommandWithWorld CmdPartsReport(TEXT("lyud.City.Parts.Report"),
		TEXT("The town's moving parts (wardrobe leaves, cupboard doors, sashes, drawers): how many, which plots are near, what moves."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (const ULyudCityParts* P = ULyudCityParts::Get(World))
			{
				UE_LOG(LogLyudCityParts, Display, TEXT("%s"), *P->Report());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdPartsOpen(TEXT("lyud.City.Parts.Open"),
		TEXT("lyud.City.Parts.Open 1|0|-1: every shown moving part open, shut, or as its thing says (the default)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (ULyudCityParts* P = ULyudCityParts::Get(World))
			{
				P->SetForced(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : -1);
			}
		}));
}

#if LYUD_CITY_PARTS_DEV
/** Developer mode: every wardrobe, cupboard, sash and drawer near the hero open (pressed again: back to their things). */
static LyudDev::FAutoAction GCityPartsOpen(TEXT("interiors.parts_open"), TEXT("interiors"), TEXT("dev.action.interiors.parts_open"),
	[](UWorld* W)
	{
		if (ULyudCityParts* P = ULyudCityParts::Get(W))
		{
			P->SetForced(P->GetForced() == 1 ? -1 : 1);
		}
	},
	[](UWorld* W)
	{
		const ULyudCityParts* P = ULyudCityParts::Get(W);
		return P && P->GetForced() == 1;
	});
#endif

ULyudCityParts* ULyudCityParts::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<ULyudCityParts>() : nullptr;
}

void ULyudCityParts::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(PollTimer, FTimerDelegate::CreateUObject(this, &ULyudCityParts::Poll),
		LyudCityPartsImpl::PollSeconds, true);
}

void ULyudCityParts::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PollTimer);
	}
	if (MeshLoad.IsValid())
	{
		MeshLoad->CancelHandle();
		MeshLoad.Reset();
	}
	for (int32 G = 0; G < Groups.Num(); ++G)
	{
		HideGroup(G);
	}
	if (AActor* A = Owner.Get())
	{
		A->Destroy();
	}
	Owner.Reset();
	Defs.Reset();
	States.Reset();
	Groups.Reset();
	Moving.Reset();
	Comps.Reset();
	Meshes.Reset();
	Super::Deinitialize();
}

TStatId ULyudCityParts::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudCityParts, STATGROUP_Tickables);
}

void ULyudCityParts::SetForced(int32 Mode)
{
	Forced = FMath::Clamp(Mode, -1, 1);
	UE_LOG(LogLyudCityParts, Display, TEXT("CityParts: forced %d"), Forced);
}

void ULyudCityParts::Poll()
{
	const ULyudCityThings* Things = ULyudCityThings::Get(this);
	if (!Things)
	{
		return;
	}
	if (Things->PartsVersion() != DataVersion)
	{
		Rebuild(*Things);
	}
	if (Defs.Num() == 0)
	{
		return;
	}
	if (++PollCount >= LyudCityPartsImpl::NearEvery)
	{
		PollCount = 0;
		UpdateNear();
	}
	if (ShownParts == 0)
	{
		return;
	}
	// the shown parts follow their things: a window opened this visit, a wardrobe or a cupboard while its page is up
	for (const FGroup& G : Groups)
	{
		if (!G.bShown)
		{
			continue;
		}
		for (int32 P = G.First; P < G.First + G.Num; ++P)
		{
			if (!Comps[P])
			{
				continue;
			}
			const bool bOpen = Forced >= 0 ? Forced == 1 : Things->IsThingOpen(Defs[P].Thing);
			const float Want = bOpen ? 1.f : 0.f;
			FState& S = States[P];
			if (Want == S.Target)
			{
				continue;
			}
			const FLyudCityPartDef& D = Defs[P];
			const float Full = D.Motion == 2 ? LyudCityPartsImpl::SlideSeconds : (D.bWindow ? LyudCityPartsImpl::SashSeconds : LyudCityPartsImpl::SwingSeconds);
			S.From = S.Open;
			S.Target = Want;
			S.T = 0.f;
			S.Seconds = FMath::Max(LyudCityPartsImpl::MinSeconds, Full * FMath::Abs(Want - S.Open));
			S.Wait = (bOpen && Forced < 0 && S.Open < 0.05f) ? LyudCityPartsImpl::OpenWait : 0.f;
			if (!S.bMoving)
			{
				S.bMoving = true;
				Moving.Add(P);
			}
		}
	}
}

void ULyudCityParts::Rebuild(const ULyudCityThings& Things)
{
	for (int32 G = 0; G < Groups.Num(); ++G)
	{
		HideGroup(G);
	}
	DataVersion = Things.PartsVersion();
	Defs.Reset();
	Things.GetParts(Defs);
	// a plot's parts side by side (one group a plot): by plot, then as the things gave them
	Defs.StableSort([](const FLyudCityPartDef& A, const FLyudCityPartDef& B) { return A.Plot.LexicalLess(B.Plot); });
	States.Reset();
	States.SetNum(Defs.Num());
	Comps.Reset();
	Comps.SetNum(Defs.Num());
	Moving.Reset();
	Groups.Reset();
	for (int32 P = 0; P < Defs.Num(); ++P)
	{
		if (Groups.Num() == 0 || Groups.Last().Plot != Defs[P].Plot)
		{
			FGroup& G = Groups.AddDefaulted_GetRef();
			G.Plot = Defs[P].Plot;
			G.First = P;
		}
		++Groups.Last().Num;
	}
	for (FGroup& G : Groups)
	{
		FBox Box(ForceInit);
		for (int32 P = G.First; P < G.First + G.Num; ++P)
		{
			Box += Defs[P].At;
		}
		G.Centre = Box.GetCenter();
		G.Radius = (float)Box.GetExtent().Size();
	}
	LoadMeshes();
	UE_LOG(LogLyudCityParts, Display, TEXT("CityParts: %d moving parts in %d plots"), Defs.Num(), Groups.Num());
}

void ULyudCityParts::LoadMeshes()
{
	bMeshesReady = false;
	MissingTypes = 0;
	if (MeshLoad.IsValid())
	{
		MeshLoad->CancelHandle();
		MeshLoad.Reset();
	}
	TSet<FName> Types;
	for (const FLyudCityPartDef& D : Defs)
	{
		Types.Add(D.Type);
	}
	TArray<FSoftObjectPath> Paths;
	for (const FName T : Types)
	{
		if (Meshes.Contains(T))
		{
			continue;
		}
		if (!FPackageName::DoesPackageExist(LyudCityPartsImpl::PackageOf(T)))
		{
			// not imported yet (unreal/scripts/import_city.py imports blender/export/city/parts): its leaf is simply not there
			++MissingTypes;
			continue;
		}
		Paths.Add(FSoftObjectPath(LyudCityPartsImpl::MeshPath(T)));
	}
	if (MissingTypes > 0)
	{
		UE_LOG(LogLyudCityParts, Warning, TEXT("CityParts: %d part types are not imported (/Game/City/Parts): those leaves are not shown"), MissingTypes);
	}
	if (Paths.Num() == 0)
	{
		bMeshesReady = true;
		return;
	}
	// off the game thread (a LoadObject of a package not in memory would stop the game for it)
	MeshLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this, Paths]()
	{
		for (const FSoftObjectPath& Path : Paths)
		{
			if (UStaticMesh* M = Cast<UStaticMesh>(Path.ResolveObject()))
			{
				const FString Name = M->GetName();
				Meshes.Add(FName(*Name.RightChop(12)), M);      // "SM_CityPart_<type>" -> <type>
			}
		}
		bMeshesReady = true;
		PollCount = LyudCityPartsImpl::NearEvery;               // look round at the next poll
	}));
}

UStaticMesh* ULyudCityParts::MeshOf(FName Type) const
{
	const TObjectPtr<UStaticMesh>* M = Meshes.Find(Type);
	return M ? M->Get() : nullptr;
}

void ULyudCityParts::UpdateNear()
{
	if (!bMeshesReady)
	{
		return;
	}
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Hero)
	{
		return;
	}
	const FVector At = Hero->GetActorLocation();
	for (int32 G = 0; G < Groups.Num(); ++G)
	{
		const float D = (float)FVector::Dist(At, Groups[G].Centre) - Groups[G].Radius;
		if (!Groups[G].bShown && D < LyudCityPartsImpl::ShowCm)
		{
			ShowGroup(G);
		}
		else if (Groups[G].bShown && D > LyudCityPartsImpl::HideCm)
		{
			HideGroup(G);
		}
	}
}

void ULyudCityParts::ShowGroup(int32 G)
{
	UWorld* World = GetWorld();
	FGroup& Group = Groups[G];
	if (!World || Group.bShown)
	{
		return;
	}
	AActor* A = Owner.Get();
	if (!A)
	{
		FActorSpawnParameters SP;
		SP.ObjectFlags |= RF_Transient;
		A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!A)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
		A->SetRootComponent(Root);
		Root->RegisterComponent();
#if WITH_EDITOR
		A->SetActorLabel(TEXT("CityParts"));
#endif
		Owner = A;
	}
	const ULyudCityThings* Things = ULyudCityThings::Get(this);
	Group.bShown = true;
	for (int32 P = Group.First; P < Group.First + Group.Num; ++P)
	{
		UStaticMesh* Mesh = MeshOf(Defs[P].Type);
		if (!Mesh || Comps[P])
		{
			continue;
		}
		const FLyudCityPartDef& D = Defs[P];
		// where its thing has it now, at once (it comes into the world already open or shut)
		FState& S = States[P];
		S = FState();
		S.Open = S.Target = (Forced >= 0 ? Forced == 1 : (Things && Things->IsThingOpen(D.Thing))) ? 1.f : 0.f;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A, NAME_None, RF_Transient);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		// it moves: out of the distance fields and Lumen's cards (they would go stale and be captured again), like the spinners
		C->bAffectDistanceFieldLighting = false;
		C->bAffectDynamicIndirectLighting = false;
		C->LightingChannels.bChannel0 = true;
		C->LightingChannels.bChannel1 = true;
		C->LightingChannels.bChannel2 = false;
		if (D.bWindow)
		{
			// a sash in its reveal: the room's sky pane and a thin frame (no shadow, nothing to bump into)
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
		}
		else
		{
			// a leaf, a door, a drawer: the hero can't walk through it, nothing else is stopped (cameras, traces, the prompt)
			C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			C->SetCollisionObjectType(ECC_WorldDynamic);
			C->SetCollisionResponseToAllChannels(ECR_Ignore);
			C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		}
		// the interior rule (World/LyudDrawDistance.h): a leaf is never seen from across the street
		LyudDraw::Apply(C, LyudDraw::InteriorCm(LyudDraw::RadiusCm(Mesh)));
		C->SetupAttachment(A->GetRootComponent());
		Comps[P] = C;
		Place(P);
		C->RegisterComponent();
		++ShownParts;
	}
}

void ULyudCityParts::HideGroup(int32 G)
{
	FGroup& Group = Groups[G];
	if (!Group.bShown)
	{
		return;
	}
	Group.bShown = false;
	for (int32 P = Group.First; P < Group.First + Group.Num; ++P)
	{
		FState& S = States[P];
		if (S.bMoving)
		{
			S.bMoving = false;
			Moving.RemoveSingleSwap(P, EAllowShrinking::No);
		}
		S.Open = S.Target;
		if (UStaticMeshComponent* C = Comps[P])
		{
			C->DestroyComponent();
			Comps[P] = nullptr;
			--ShownParts;
		}
	}
}

void ULyudCityParts::Place(int32 P) const
{
	UStaticMeshComponent* C = Comps[P];
	if (!C)
	{
		return;
	}
	const FLyudCityPartDef& D = Defs[P];
	const float Open = States[P].Open;
	// the owner stands at the origin unturned: relative = world
	const FQuat Base(FVector::UpVector, FMath::DegreesToRadians(D.Yaw));
	FQuat Q = Base;
	FVector L = D.At;
	switch (D.Motion)
	{
	case 0:
		Q = Base * FQuat(FVector::UpVector, FMath::DegreesToRadians(D.Amount * Open));
		break;
	case 1:
		Q = Base * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(D.Amount * Open));
		break;
	default:
		L = D.At + Base.RotateVector(FVector(0.0, D.Amount * Open, 0.0));
		break;
	}
	C->SetRelativeLocationAndRotation(L, Q);
}

void ULyudCityParts::Tick(float DeltaTime)
{
	for (int32 I = Moving.Num() - 1; I >= 0; --I)
	{
		const int32 P = Moving[I];
		FState& S = States[P];
		if (S.Wait > 0.f)
		{
			S.Wait -= DeltaTime;
			continue;
		}
		S.T = FMath::Min(1.f, S.T + DeltaTime / FMath::Max(0.05f, S.Seconds));
		S.Open = FMath::Lerp(S.From, S.Target, LyudMath::Ease(S.T));
		Place(P);
		if (S.T < 1.f)
		{
			continue;
		}
		S.bMoving = false;
		Moving.RemoveAtSwap(I, EAllowShrinking::No);
		// a leaf, a door or a drawer meets its frame: a soft knock (a sash's is ToggleWindow's, played as it shuts)
		const FLyudCityPartDef& D = Defs[P];
		if (S.Target < 0.5f && !D.bWindow && Forced < 0)
		{
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("sail_bump_wood"), D.At, D.Motion == 2 ? 0.2f : 0.28f);
			}
		}
	}
}

FString ULyudCityParts::Report() const
{
	int32 Near = 0;
	for (const FGroup& G : Groups)
	{
		Near += G.bShown ? 1 : 0;
	}
	FString Out = FString::Printf(TEXT("City parts: %d parts in %d plots (%d types loaded, %d not imported); %d plots near, %d parts shown, %d moving, forced %d"),
		Defs.Num(), Groups.Num(), Meshes.Num(), MissingTypes, Near, ShownParts, Moving.Num(), Forced);
	for (const FGroup& G : Groups)
	{
		if (!G.bShown)
		{
			continue;
		}
		Out += FString::Printf(TEXT("\n  %s:"), *G.Plot.ToString());
		for (int32 P = G.First; P < G.First + G.Num; ++P)
		{
			Out += FString::Printf(TEXT(" %s%s(%.2f)"), *Defs[P].Type.ToString(), Comps[P] ? TEXT("") : TEXT("[no mesh]"), States[P].Open);
		}
	}
	return Out;
}

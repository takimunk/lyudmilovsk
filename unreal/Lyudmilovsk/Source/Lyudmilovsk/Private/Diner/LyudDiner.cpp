#include "Diner/LyudDiner.h"
#include "LyudPlayer.h"
#include "LyudJson.h"

#include "Components/CapsuleComponent.h"
#include "NpcDialogue.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Doors/LyudDoor.h"
#include "Fishing/LyudFishing.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Food/LyudBite.h"
#include "Food/LyudFood.h"
#include "Food/LyudHandUse.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/LyudSoundscape.h"
#include "../Audio/SoundscapePlaces.h"
#include "Components/AudioComponent.h"
#include "SitFeelModel.h"
#include "LyudInventory.h"
#include "LyudText.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/PeopleLife.h"
#include "Photo/LyudPhoto.h"
#include "People/TownTalk.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sky/LyudSky.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/LyudGameScreen.h"

namespace LyudDiner
{
	void ApplyShown(IConsoleVariable* Var);

	/** The diner shown (1) or hidden with no collision (0): the benchmark's A/B (tools/bench_systems.sh nodiner). */
	TAutoConsoleVariable<int32> CVarDiner(TEXT("lyud.Diner"), 1, TEXT("The diner by the lower station: shown (1) or hidden with no collision (0)."),
		FConsoleVariableDelegate::CreateStatic(&ApplyShown), ECVF_Default);

	void ApplyShown(IConsoleVariable* Var)
	{
		const bool bOn = Var->GetInt() != 0;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || !World->IsGameWorld())
			{
				continue;
			}
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (It->ActorHasTag(TEXT("Diner")) || It->IsA<ALyudDinerDish>())
				{
					It->SetActorHiddenInGame(!bOn);
					It->SetActorEnableCollision(bOn);
				}
			}
		}
	}

	const APlayerController* Controller(const UWorld* World)
	{
		const AHeroCharacter* H = LyudPlayer::PawnHero(World);
		return H ? Cast<APlayerController>(H->GetController()) : nullptr;
	}

	/** The vessels (design/diner/tableware.json, cm): radius, half height, where the fill starts over the bottom. */
	struct FVesselSize { float Radius, HalfHeight, FillZ; bool bCentred; };
	FVesselSize Vessel(FName Dish)
	{
		if (Dish == TEXT("mug")) { return { 4.25f, 4.75f, 1.0f, true }; }
		if (Dish == TEXT("tea_glass")) { return { 4.2f, 5.25f, 1.3f, true }; }
		if (Dish == TEXT("bowl")) { return { 8.0f, 3.25f, 1.2f, false }; }
		return { 12.f, 0.7f, 1.4f, false };       // the plate: the food stands on its top (1.4 cm)
	}

	/** ALyudDiner::DinerMesh's lookups (weak: the dishes hold their meshes) and the names found to have no mesh (cleared at
	 *  each play start: a mesh may have been imported since). */
	TMap<FName, TWeakObjectPtr<UStaticMesh>> MeshCache;
	TSet<FName> MeshMissing;
}

// ---- dish definitions (Content/Food/food.json, "plated": true) ------------------------------------------------------------------

bool ALyudDiner::FindDishDef(FName Item, FLyudDinerDishDef& Out)
{
	static TMap<FName, FLyudDinerDishDef> Defs;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const TSharedPtr<FJsonObject> Root = LyudJson::ReadContent(TEXT("Food/food.json"));
		const TSharedPtr<FJsonObject>* Foods = nullptr;
		if (Root.IsValid() && Root->TryGetObjectField(TEXT("foods"), Foods))
		{
			for (const auto& It : (*Foods)->Values)
			{
				const TSharedPtr<FJsonObject> O = It.Value->AsObject();
				bool bPlated = false;
				if (!O.IsValid() || !O->TryGetBoolField(TEXT("plated"), bPlated) || !bPlated)
				{
					continue;
				}
				FLyudDinerDishDef D;
				D.Item = FName(*It.Key);
				FString S;
				if (O->TryGetStringField(TEXT("utensil"), S)) { D.Utensil = FName(*S); }
				if (O->TryGetStringField(TEXT("dish"), S)) { D.Dish = FName(*S); }
				if (O->TryGetStringField(TEXT("food"), S)) { D.Food = FName(*S); }
				if (O->TryGetStringField(TEXT("fill"), S)) { D.Fill = FName(*S); }
				if (O->TryGetStringField(TEXT("fill_tint"), S)) { D.FillTint = LyudJson::Hex(S); }
				const TArray<TSharedPtr<FJsonValue>>* Load = nullptr;
				if (O->TryGetArrayField(TEXT("load"), Load) && Load->Num() > 0)
				{
					D.LoadSmall = FName(*(*Load)[0]->AsString());
					D.LoadBig = FName(*(*Load)[Load->Num() - 1]->AsString());
				}
				const FVector B = LyudJson::Vec(O, TEXT("bites"));
				if (B.X > 0.f) { D.SmallBite = B.X; D.BigBite = B.Y; }
				Defs.Add(D.Item, D);
			}
		}
	}
	if (const FLyudDinerDishDef* D = Defs.Find(Item))
	{
		Out = *D;
		return true;
	}
	return false;
}

UStaticMesh* ALyudDiner::DinerMesh(FName Name)
{
	if (Name.IsNone())
	{
		return nullptr;
	}
	// asked several times for every dish served and every meal begun: the loaded mesh is remembered (weak: the dishes' components
	// hold it), and so is a name with no mesh; the disk is only asked the first time
	const TWeakObjectPtr<UStaticMesh>* Known = LyudDiner::MeshCache.Find(Name);
	if (Known && Known->IsValid())
	{
		return Known->Get();
	}
	if (LyudDiner::MeshMissing.Contains(Name))
	{
		return nullptr;
	}
	const bool bSeenBefore = Known != nullptr;     // loaded once, collected since: it exists
	const FString N = TEXT("SM_Diner_") + Name.ToString();
	const FString Pkg = TEXT("/Game/Diner/Meshes/") + N;
	UStaticMesh* M = (bSeenBefore || FPackageName::DoesPackageExist(Pkg)) ? LoadObject<UStaticMesh>(nullptr, *(Pkg + TEXT(".") + N)) : nullptr;
	if (M)
	{
		LyudDiner::MeshCache.Add(Name, M);
	}
	else if (!bSeenBefore)
	{
		LyudDiner::MeshMissing.Add(Name);
	}
	return M;
}

// ---- the dish ------------------------------------------------------------------------------------------------------------------

ALyudDinerDish::ALyudDinerDish()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
	auto Part = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		// small and moving when held: out of Lumen (docs/benchmark.md)
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		// A plate or a cup on a table is tiny decor: not tested or drawn past 40 m (16 m on Low, r.ViewDistanceScale
		// 0.4), farther than across the hall; every part alike, so the food never floats without its plate.
		C->SetCullDistance(4000.f);
		return C;
	};
	Vessel = Part(TEXT("Vessel"));
	VesselGlass = Part(TEXT("VesselGlass"));
	VesselGlass->SetCastShadow(false);
	Food = Part(TEXT("Food"));
	Fill = Part(TEXT("Fill"));
	Fill->SetCastShadow(false);
}

float ALyudDinerDish::HalfHeight() const { return LyudDiner::Vessel(Def.Dish).HalfHeight; }
float ALyudDinerDish::Radius() const { return LyudDiner::Vessel(Def.Dish).Radius; }

void ALyudDinerDish::Init(ALyudDiner* InDiner, const FLyudDinerDishDef& InDef, float InLeft, const FTransform& InRest)
{
	Diner = InDiner;
	Def = InDef;
	Rest = InRest;
	const LyudDiner::FVesselSize V = LyudDiner::Vessel(Def.Dish);
	// the vessel's own origin is its bottom: cups hang from their middle (the root), plates and bowls stand on it
	const float Bottom = V.bCentred ? -V.HalfHeight : 0.f;
	const FName VesselMesh = Def.Dish == TEXT("mug") ? FName(TEXT("Mug")) : Def.Dish == TEXT("tea_glass") ? FName(TEXT("TeaGlass"))
		: Def.Dish == TEXT("bowl") ? FName(TEXT("Bowl")) : FName(TEXT("Plate"));
	Vessel->SetStaticMesh(ALyudDiner::DinerMesh(VesselMesh));
	Vessel->SetRelativeLocation(FVector(0.f, 0.f, Bottom));
	if (UStaticMesh* G = ALyudDiner::DinerMesh(FName(*(VesselMesh.ToString() + TEXT("_Glass")))))
	{
		VesselGlass->SetStaticMesh(G);
		VesselGlass->SetRelativeLocation(FVector(0.f, 0.f, Bottom));
	}
	if (Def.Dish == TEXT("bowl"))
	{
		// soup comes in a bowl on a plate
		VesselGlass->SetStaticMesh(ALyudDiner::DinerMesh(TEXT("Plate")));
		Vessel->SetRelativeLocation(FVector(0.f, 0.f, 1.45f));
	}
	FoodZ = Bottom + V.FillZ;
	if (UStaticMesh* F = ALyudDiner::DinerMesh(Def.Food))
	{
		Food->SetStaticMesh(F);
		Food->SetRelativeLocation(FVector(0.f, 0.f, FoodZ));
	}
	if (UStaticMesh* F = ALyudDiner::DinerMesh(Def.Fill))
	{
		Fill->SetStaticMesh(F);
		Fill->SetRelativeLocation(FVector(0.f, 0.f, FoodZ + (Def.Dish == TEXT("bowl") ? 1.45f : 0.f)));
		if (Def.FillTint.A > 0.f)
		{
			FillMID = Fill->CreateDynamicMaterialInstance(0);
			if (FillMID)
			{
				FillMID->SetVectorParameterValue(TEXT("Color"), Def.FillTint);
			}
		}
	}
	SetActorTransform(Rest);
	SetLeft(InLeft);
}

void ALyudDinerDish::SetLeft(float InLeft)
{
	Left = FMath::Clamp(InLeft, 0.f, 1.f);
	if (Food->GetStaticMesh())
	{
		// the food goes down as it is eaten: flatter and smaller, gone with the last bite
		const float S = FMath::Lerp(0.45f, 1.f, FMath::Sqrt(Left));
		Food->SetRelativeScale3D(FVector(S, S, FMath::Lerp(0.5f, 1.f, Left)));
		Food->SetVisibility(Left > 0.f);
	}
	SetPoured(1.f);
}

void ALyudDinerDish::SetPoured(float Share)
{
	if (Fill->GetStaticMesh())
	{
		const float L = Left * FMath::Clamp(Share, 0.f, 1.f);
		Fill->SetRelativeScale3D(FVector(1.f, 1.f, FMath::Max(L, 0.01f)));
		Fill->SetVisibility(L > 0.02f);
	}
}

void ALyudDinerDish::SetDown()
{
	SettleT = 0.f;
	SetActorLocation(Rest.GetLocation() + FVector(0.f, 0.f, 5.f));
}

void ALyudDinerDish::ShowPrompt(bool bOn)
{
	// put up again once the one slot is free after a door or another line borrowed it (the eat / drink line stayed gone
	// while he kept looking at the plate), and rewritten after a language switch only while it is this dish's line
	if (!bOn && !bPrompted)
	{
		return;
	}
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
	if (bOn == bPrompted && !(bOn && UI && (!LineOwner || (LineOwner == this && PromptLanguage != LyudText::Language()))))
	{
		return;
	}
	bPrompted = bOn;
	PromptLanguage = LyudText::Language();
	if (UI)
	{
		UI->SetPrompt(this, bOn ? LyudText::Get(IsCup() ? TEXT("ui.diner.drink_prompt") : TEXT("ui.diner.eat_prompt"),
			{ FStringFormatArg(ULyudInventory::ItemName(Def.Item).ToString()) }) : FText::GetEmpty());
	}
}

bool ALyudDinerDish::StartEating()
{
	if (Left <= 0.f)
	{
		return false;
	}
	if (SettleT >= 0.f)
	{
		// taken up while still being set down: on its place first (the settle would go on after the meal from mid-air)
		SettleT = -1.f;
		SetActorTransform(Rest);
	}
	ShowPrompt(false);
	if (Def.Utensil == TEXT("hand"))
	{
		// picked up and bitten in the hand (the food thread's hand system): from the pocket into the hand, the plate stays
		ULyudInventory* Inv = ULyudInventory::Get(this);
		ULyudFoodSubsystem* FoodSys = ULyudFoodSubsystem::Get(this);
		if (!Inv || !FoodSys)
		{
			return false;
		}
		// (no "get": it was got when bought, and the hand eating it to the end reports its one "use" and "eat")
		Inv->Add(Def.Item, 1, false);
		if (Left < 1.f)
		{
			Inv->Started.Add(Def.Item, Left);
		}
		if (!FoodSys->HoldFromPocket(Def.Item))
		{
			const FLyudItemDef* ID = ULyudInventory::FindDef(Def.Item);
			UE_LOG(LogTemp, Warning, TEXT("DINERTEST hand: %s not taken (count %d, kind %d, hand %d)"), *Def.Item.ToString(), Inv->Count(Def.Item),
				ID ? (int32)ID->Kind : -1, ULyudHandUse::Get(this) ? 1 : 0);
			Inv->Remove(Def.Item, 1, false);
			return false;
		}
		Left = 0.f;
		Food->SetVisibility(false);
		return true;
	}
	ULyudBiteSubsystem* Bite = ULyudBiteSubsystem::Get(this);
	if (!Bite)
	{
		return false;
	}
	FLyudMeal M;
	M.Item = Def.Item;
	M.Dish = this;
	M.Amount = Left;
	M.SmallBite = Def.SmallBite;
	M.BigBite = Def.BigBite;
	// the order took it out of the pocket without a "use" (ALyudDiner::OnBought): the plate emptied is its one "use" and "eat"
	M.bReportUse = true;
	const LyudDiner::FVesselSize V = LyudDiner::Vessel(Def.Dish);
	if (IsCup())
	{
		M.Utensil = ELyudUtensil::Cup;
		M.DishRadius = V.Radius;
		M.DishHalfHeight = V.HalfHeight;
	}
	else
	{
		M.Utensil = Def.Utensil == TEXT("spoon") ? ELyudUtensil::Spoon : ELyudUtensil::Fork;
		M.UtensilMesh = ALyudDiner::DinerMesh(M.Utensil == ELyudUtensil::Spoon ? TEXT("Spoon") : TEXT("Fork"));
		M.LoadMesh = ALyudDiner::DinerMesh(Def.LoadSmall);
		M.LoadMeshBig = ALyudDiner::DinerMesh(Def.LoadBig);
	}
	TWeakObjectPtr<ALyudDinerDish> Self(this);
	M.OnBite = [Self](float L, ELyudBiteSize) { if (Self.IsValid()) { Self->SetLeft(L); } };
	M.OnEnd = [Self](float L) { if (Self.IsValid()) { Self->OnMealEnd(L); } };
	bEating = Bite->BeginMeal(M);
	return bEating;
}

void ALyudDinerDish::OnMealEnd(float InLeft)
{
	bEating = false;
	SetLeft(InLeft);
	// a cup goes back where it stood, empty or not (the hand let go of it)
	SetActorTransform(Rest);
	UE_LOG(LogTemp, Display, TEXT("DINERTEST meal %s ended, left %.2f"), *Def.Item.ToString(), InLeft);
}

void ALyudDinerDish::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (SettleT >= 0.f && !bEating)
	{
		// set down: eased onto its place, and the plate's (the glass's) knock as it lands
		constexpr float DishSettleSeconds = 0.3f;
		SettleT += DeltaTime;
		const float K = (float)LyudMath::Ease(FMath::Clamp(SettleT / DishSettleSeconds, 0.f, 1.f));
		SetActorLocation(Rest.GetLocation() + FVector(0.f, 0.f, 5.f * (1.f - K)));
		if (SettleT >= DishSettleSeconds)
		{
			SettleT = -1.f;
			SetActorTransform(Rest);
			if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
			{
				Scape->PlayEffect(IsCup() ? TEXT("rest_glass") : TEXT("rest_plate"), Rest.GetLocation(), 0.6f);
			}
		}
	}
	if (Left <= 0.f && !bEating)
	{
		ShowPrompt(false);
		EmptyFor += DeltaTime;
		if (EmptyFor > 45.f)
		{
			// cleared away by the waitress
			if (ALyudDiner* D = Diner.Get())
			{
				D->DishGone(this);
			}
			Destroy();
		}
		return;
	}
	const UWorld* World = GetWorld();
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(World);
	const APlayerController* PC = LyudDiner::Controller(World);
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const ULyudBiteSubsystem* Bite = ULyudBiteSubsystem::Get(this);
	// left unfinished and walked away from: cleared away too after a couple of minutes. Only an empty dish was ever cleared, so
	// each one left with food on it kept its serving place (and its tick) until the level ended, and with all the places
	// taken nothing more could be served
	if (!bEating && bReady && Hero && FVector::DistSquared(Hero->GetActorLocation(), GetActorLocation()) > FMath::Square(2000.f))
	{
		LeftAloneFor += DeltaTime;
		if (LeftAloneFor > 120.f)
		{
			ShowPrompt(false);
			if (ALyudDiner* D = Diner.Get())
			{
				D->DishGone(this);
			}
			Destroy();
			return;
		}
	}
	else
	{
		LeftAloneFor = 0.f;
	}
	if (bEating || !bReady || !Hero || !PC || (UI && UI->IsOpen()) || (Bite && Bite->IsEating()))
	{
		ShowPrompt(false);
		return;
	}
	const FVector Eye = Hero->EyeLocation();
	const FVector At = GetActorLocation() + FVector(0.f, 0.f, 3.f);
	const float Dist = FVector::Dist(Eye, At);
	const FVector Look = PC->GetControlRotation().Vector();
	// close by and looked at (a cone that widens a little as it comes nearer)
	const bool bLooked = Dist < 175.f && FVector::DotProduct(Look, (At - Eye) / FMath::Max(Dist, 1.f)) > FMath::Lerp(0.95f, 0.88f, FMath::Clamp((175.f - Dist) / 120.f, 0.f, 1.f));
	ShowPrompt(bLooked);
	// (not the shutter's click with the film camera at the eye: one click took the picture and began the meal)
	if (bLooked && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton) && !ULyudPhoto::IsUp(PC))
	{
		StartEating();
	}
}

// ---- the diner --------------------------------------------------------------------------------------------------------------------

ALyudDiner::ALyudDiner()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ALyudDiner* ALyudDiner::Find(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}
	TActorIterator<ALyudDiner> It(World);
	return It ? *It : nullptr;
}

FVector ALyudDiner::ToWorld(const FVector& M) const
{
	// the car's frame went through glTF: Blender (x, y, z) m -> Unreal (x, -y, z) cm in the mesh
	return GetActorTransform().TransformPosition(FVector(M.X * 100.f, -M.Y * 100.f, M.Z * 100.f));
}

FVector ALyudDiner::ToLocal(const FVector& W) const
{
	const FVector L = GetActorTransform().InverseTransformPosition(W);
	return FVector(L.X / 100.f, -L.Y / 100.f, L.Z / 100.f);
}

FRotator ALyudDiner::YawToWorld(float LocalYawDeg) const
{
	return FRotator(0.f, GetActorRotation().Yaw - LocalYawDeg, 0.f);
}

void ALyudDiner::BeginPlay()
{
	Super::BeginPlay();
	LyudDiner::MeshMissing.Reset();
	LoadLayout();
	FindParts();
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->OnShopBought.AddUObject(this, &ALyudDiner::OnBought);
	}
	Stream = NewObject<UStaticMeshComponent>(this, TEXT("CoffeeStream"));
	Stream->SetupAttachment(RootComponent);
	Stream->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	if (UMaterialInterface* Coffee = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Diner/Materials/MI_DN_Coffee.MI_DN_Coffee")))
	{
		Stream->SetMaterial(0, Coffee);
	}
	Stream->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stream->SetCastShadow(false);
	Stream->bAffectDynamicIndirectLighting = false;
	Stream->bAffectDistanceFieldLighting = false;
	Stream->SetVisibility(false);
	Stream->RegisterComponent();
	UpdateState();
	ApplyOpen(bOpen);
	UE_LOG(LogTemp, Display, TEXT("DINERTEST begin: layout %d, %d staff, %d doors, %d+%d lamps, %d serving places, %s"), bLayout ? 1 : 0, Staff.Num(),
		Doors.Num(), InsideLights.Num(), OutsideLights.Num(), Serving.Num(), bOpen ? TEXT("open") : TEXT("closed"));
}

void ALyudDiner::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->SetPlace(this, 0);
	}
	for (UAudioComponent* Loop : { RoomLoop.Get(), GrillLoop.Get(), CaseLoop.Get() })
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(Loop, 0.f);
	}
	RoomLoop = nullptr;
	GrillLoop = nullptr;
	CaseLoop = nullptr;
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->OnShopBought.RemoveAll(this);
		UI->SetPrompt(this, FText::GetEmpty());
		UI->SetPrompt(SeatPromptKey, FText::GetEmpty());
	}
	Super::EndPlay(Reason);
}

void ALyudDiner::LoadLayout()
{
	const TSharedPtr<FJsonObject> L = LyudJson::ReadContent(TEXT("Diner/layout.json"));
	if (!L.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("Diner: Content/Diner/layout.json unreadable"));
		return;
	}
	bLayout = true;
	const TSharedPtr<FJsonObject>* Box = nullptr;
	if (L->TryGetObjectField(TEXT("box"), Box))
	{
		for (const TCHAR* K : { TEXT("inside"), TEXT("kitchen") })
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if ((*Box)->TryGetArrayField(K, A) && A->Num() == 6)
			{
				InsideBox.Add(FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), 0.0));
				InsideBox.Add(FVector((*A)[2]->AsNumber(), (*A)[3]->AsNumber(), 0.0));
				InsideBox.Add(FVector((*A)[4]->AsNumber() - 0.3, (*A)[5]->AsNumber() + 0.3, 0.0));
			}
		}
	}
	const TSharedPtr<FJsonObject>* Counter = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Spots = nullptr;
	if (L->TryGetObjectField(TEXT("counter"), Counter) && (*Counter)->TryGetArrayField(TEXT("serving"), Spots))
	{
		for (const TSharedPtr<FJsonValue>& V : *Spots)
		{
			FServing S;
			S.Plate = LyudJson::Vec(V->AsObject(), TEXT("plate"));
			S.Stool = LyudJson::Vec(V->AsObject(), TEXT("stool"));
			Serving.Add(S);
		}
	}
	LoadSeats(L);
	const TSharedPtr<FJsonObject>* Coffee = nullptr;
	if (L->TryGetObjectField(TEXT("coffee"), Coffee))
	{
		CoffeeTap = LyudJson::Vec(*Coffee, TEXT("tap"));
		CoffeeCup = LyudJson::Vec(*Coffee, TEXT("mug_under_tap"));
		CoffeeMugs = LyudJson::Vec(*Coffee, TEXT("mugs"));
		CoffeeStand = LyudJson::Vec(*Coffee, TEXT("stand"));
	}
	// the lamps: inside (with the opal globes) while the diner is lit, the one over the door at night too
	const TArray<TSharedPtr<FJsonValue>>* Lights = nullptr;
	if (L->TryGetArrayField(TEXT("lights"), Lights))
	{
		for (const TSharedPtr<FJsonValue>& V : *Lights)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			UPointLightComponent* P = NewObject<UPointLightComponent>(this);
			P->SetupAttachment(RootComponent);
			P->SetWorldLocation(ToWorld(LyudJson::Vec(O, TEXT("at"))));
			P->SetIntensityUnits(ELightUnits::Lumens);
			P->SetIntensity((float)O->GetNumberField(TEXT("lumens")));
			P->SetLightColor(LyudJson::Hex(O->GetStringField(TEXT("colour"))));
			P->SetAttenuationRadius(O->GetStringField(TEXT("kind")) == TEXT("outside") ? 700.f : 520.f);
			P->SetCastShadows(false);
			P->SetLightingChannels(true, true, false);
			P->MaxDrawDistance = 4500.f;
			P->MaxDistanceFadeRange = 500.f;
			P->SetVisibility(false);
			P->RegisterComponent();
			(O->GetStringField(TEXT("kind")) == TEXT("outside") ? OutsideLights : InsideLights).Add(P);
		}
	}
	// its waitresses: counters.json rows of the diner's activity
	const TSharedPtr<FJsonObject> C = LyudJson::ReadContent(TEXT("PeopleData/counters.json"));
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (C.IsValid() && C->TryGetArrayField(TEXT("counters"), Rows))
	{
		for (const TSharedPtr<FJsonValue>& V : *Rows)
		{
			if (V->AsObject()->GetStringField(TEXT("activity")) == TEXT("work_diner"))
			{
				Staff.Add(V->AsObject()->GetStringField(TEXT("person")));
			}
		}
	}
}

void ALyudDiner::FindParts()
{
	// the doors (import_diner.py tags them "Diner") and the car's meshes: their lamp globes and signs get their own materials
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("Diner")) || *It == this)
		{
			continue;
		}
		if (ALyudDoorBase* D = Cast<ALyudDoorBase>(*It))
		{
			// the street and the back door are locked at night; the kitchen's stays as it is
			if (It->ActorHasTag(TEXT("DinerOuter")))
			{
				Doors.Add(D);
			}
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (UStaticMeshComponent* M : Meshes)
		{
			for (const FName& Slot : M->GetMaterialSlotNames())
			{
				const FString S = Slot.ToString();
				if (S.StartsWith(TEXT("DN_Opal")) || S.StartsWith(TEXT("DN_Neon")) || S.StartsWith(TEXT("DN_Sign_")))
				{
					if (UMaterialInstanceDynamic* MID = M->CreateDynamicMaterialInstance(M->GetMaterialIndex(Slot)))
					{
						GlowMIDs.Add(MID);
					}
				}
			}
		}
	}
	ApplySigns();
}

bool ALyudDiner::IsHeroInside() const
{
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	if (!Hero)
	{
		return false;
	}
	const FVector P = ToLocal(Hero->GetActorLocation());
	for (int32 B = 0; B + 2 < InsideBox.Num(); B += 3)
	{
		if (P.X > InsideBox[B].X && P.X < InsideBox[B].Y && P.Y > InsideBox[B + 1].X && P.Y < InsideBox[B + 1].Y
			&& P.Z > InsideBox[B + 2].X && P.Z < InsideBox[B + 2].Y + 1.5f)
		{
			return true;
		}
	}
	return false;
}

void ALyudDiner::UpdateState()
{
	// open while a waitress is on her shift (going there, at work or still about the car); the last one out shuts it
	bool bStaffOn = false, bStaffIn = false;
	if (const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this))
	{
		for (const FString& Key : Staff)
		{
			FPersonInfo P;
			if (!People->GetPerson(People->FindPerson(Key), P))
			{
				continue;
			}
			if (P.Activity == TEXT("work_diner"))
			{
				bStaffOn = true;
			}
			const FVector L = ToLocal(P.Location);
			if (InsideBox.Num() >= 3 && L.X > InsideBox[0].X - 1.f && L.X < InsideBox[0].Y + 1.f && L.Y > InsideBox[1].X - 2.f && L.Y < InsideBox[4].Y + 1.f
				&& FMath::Abs(L.Z) < 2.f)
			{
				bStaffIn = true;
			}
		}
	}
	const bool bWantOpen = ForceOpen >= 0 ? ForceOpen == 1 : bStaffOn;
	if (bWantOpen != bOpen)
	{
		ApplyOpen(bWantOpen);
	}
	bLit = bOpen || bStaffIn;
	TActorIterator<ALyudSky> Sky(GetWorld());
	if (Sky)
	{
		const float Alt = Sky->SunAltitude();
		bNight = bNight ? Alt < 3.f : Alt < 0.5f;
	}
	// locked once nobody is left inside: the hero is never shut in
	const bool bWantLock = !bOpen && !bStaffIn && !IsHeroInside();
	if (bWantLock != bLocked)
	{
		bLocked = bWantLock;
		for (const TWeakObjectPtr<ALyudDoorBase>& D : Doors)
		{
			if (ALyudDoorBase* Door = D.Get())
			{
				if (bLocked && Door->IsOpen())
				{
					Door->Close(this);
				}
				Door->SetLocked(bLocked);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("DINERTEST doors %s"), bLocked ? TEXT("locked") : TEXT("unlocked"));
	}
	ApplyLights();
}

void ALyudDiner::UpdateSound()
{
	ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this);
	if (!Scape || !bLayout)
	{
		return;
	}
	// the place: the checkered tiles under the feet, a long car of booths and upholstery that rings a little, the windows
	// along the street (rain ticks on them)
	const bool bIn = IsHeroInside();
	Scape->SetPlace(this, bIn ? 2 : 0, 3, 0.6f);
	if (SoundSpots.Num() == 0)
	{
		// the room's middle under the lamps, the grill on the back bar, the pie case at its east end (the car's metres)
		for (const FVector& M : { FVector(1.4f, 0.f, 1.8f), FVector(-0.5f, 2.1f, 1.1f), FVector(3.2f, 2.1f, 1.0f) })
		{
			USceneComponent* Spot = NewObject<USceneComponent>(this);
			Spot->SetupAttachment(RootComponent);
			Spot->RegisterComponent();
			Spot->SetWorldLocation(ToWorld(M));
			SoundSpots.Add(Spot);
		}
	}
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	const double D2 = Hero ? FVector::DistSquared(Hero->GetActorLocation(), SoundSpots[0]->GetComponentLocation()) : 1e18;
	const bool bAny = RoomLoop || GrillLoop || CaseLoop;
	const bool bNear = D2 < FMath::Square(bAny ? 4000.0 : 3000.0);
	// heard from the street through the open door and the glass, lower; inside the whole of it
	const float Through = bIn ? 1.f : 0.4f;
	auto Keep = [Scape](TObjectPtr<UAudioComponent>& Loop, bool bOn, FName Pool, USceneComponent* At, float Volume)
	{
		if (bOn && !Loop)
		{
			Loop = Scape->AttachLoop(Pool, At, Volume, true, 2.5f, 0.03f);
		}
		else if (!bOn && Loop)
		{
			ULyudSoundscapeSubsystem::ReleaseLoop(Loop, 3.f);
			Loop = nullptr;
		}
	};
	Keep(CaseLoop, bNear, TEXT("vending_hum"), SoundSpots[2], 0.2f);
	Keep(RoomLoop, bNear && bOpen, TEXT("rest_room"), SoundSpots[0], 0.3f);
	Keep(GrillLoop, bNear && bOpen, TEXT("rest_sizzle"), SoundSpots[1], 0.25f);
	// in and out of the door, and the room's murmur breathing slowly (its 20 s loop is heard through a whole meal); never
	// during a loop's fade-in (an adjustment cuts it short)
	RoomDriftIn -= 1.f;
	const bool bRedrift = RoomDriftIn <= 0.f;
	if (bRedrift)
	{
		LyudAudio::Places::Drift(FMath::FRand(), FMath::FRand(), 0.85f, 1.1f, 7.f, 14.f, RoomDrift, RoomDriftIn);
	}
	const bool bInChanged = SoundInside != (bIn ? 1 : 0);
	SoundInside = bIn ? 1 : 0;
	for (UAudioComponent* Loop : { RoomLoop.Get(), GrillLoop.Get(), CaseLoop.Get() })
	{
		if (Loop && Loop->GetPlayState() == EAudioComponentPlayState::Playing && (bInChanged || (bRedrift && Loop == RoomLoop)))
		{
			Loop->AdjustVolume(1.5f, Through * (Loop == RoomLoop ? RoomDrift : 1.f));
		}
	}
	// cups, plates, a glass, the till behind the counter now and then while the hero is in and the car is open
	ShotIn -= 1.f;
	if (bIn && bOpen && ShotIn <= 0.f)
	{
		static const FName Shots[] = { TEXT("rest_clink"), TEXT("rest_plate"), TEXT("rest_glass"), TEXT("rest_clink"), TEXT("rest_coins") };
		const FVector Where = ToWorld(FVector(FMath::FRandRange(-4.4f, 3.6f), FMath::FRandRange(1.3f, 2.1f), 1.05f));
		Scape->PlayEffect(Shots[FMath::RandRange(0, (int32)UE_ARRAY_COUNT(Shots) - 1)], Where, 0.35f);
		ShotIn = FMath::FRandRange(6.f, 16.f);
	}
}

void ALyudDiner::ApplyOpen(bool bInOpen)
{
	bOpen = bInOpen;
	UE_LOG(LogTemp, Display, TEXT("DINERTEST %s"), bOpen ? TEXT("open") : TEXT("closed"));
}

void ALyudDiner::ApplyLights()
{
	const bool bShown = LyudDiner::CVarDiner.GetValueOnGameThread() != 0;
	for (UPointLightComponent* P : InsideLights)
	{
		P->SetVisibility(bLit && bShown);
	}
	for (UPointLightComponent* P : OutsideLights)
	{
		P->SetVisibility(bLit && bNight && bShown);
	}
	for (UMaterialInstanceDynamic* MID : GlowMIDs)
	{
		// the globes glow when lit; the signs' pictures glow a little at night while open (lit from the lamps over them)
		MID->SetScalarParameterValue(TEXT("Emissive"), bLit ? 6.f : 0.f);
		MID->SetScalarParameterValue(TEXT("Glow"), bLit && bNight ? 0.6f : 0.f);
	}
}

void ALyudDiner::ApplySigns()
{
	SignLanguage = LyudText::Language();
	for (UMaterialInstanceDynamic* MID : GlowMIDs)
	{
		// the picture slots are named after their sign (DN_Sign_<name>): the player's language's picture
		const FString Name = MID->Parent ? MID->Parent->GetName() : FString();
		const int32 At = Name.Find(TEXT("DN_Sign_"));
		if (At != INDEX_NONE)
		{
			if (UTexture2D* Tex = LyudText::LoadTexture(TEXT("Diner"), TEXT("T_Sign_") + Name.Mid(At + 8)))
			{
				MID->SetTextureParameterValue(TEXT("Image"), Tex);
			}
		}
	}
}

int32 ALyudDiner::FreeSpotNear(const FVector& WorldPos) const
{
	int32 Best = -1;
	float BestD = TNumericLimits<float>::Max();
	for (int32 I = 0; I < Serving.Num(); ++I)
	{
		const bool bTaken = Serving[I].bTable || Serving[I].Dish.IsValid() || Pending.ContainsByPredicate([I](const FPending& P) { return P.Spot == I; });
		const float D = FVector::DistSquared2D(ToWorld(Serving[I].Stool), WorldPos);
		if (!bTaken && D < BestD)
		{
			Best = I;
			BestD = D;
		}
	}
	return Best;
}

ALyudDinerDish* ALyudDiner::SpawnDish(FName Item, const FTransform& At, float Left)
{
	FLyudDinerDishDef Def;
	if (!FindDishDef(Item, Def))
	{
		return nullptr;
	}
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALyudDinerDish* D = GetWorld()->SpawnActor<ALyudDinerDish>(ALyudDinerDish::StaticClass(), At, P);
	if (!D)
	{
		return nullptr;
	}
	FTransform Rest = At;
	const LyudDiner::FVesselSize V = LyudDiner::Vessel(Def.Dish);
	if (V.bCentred)
	{
		Rest.AddToTranslation(FVector(0.f, 0.f, V.HalfHeight));
	}
	D->Init(this, Def, Left, Rest);
	Dishes.Add(D);
	return D;
}

ALyudDinerDish* ALyudDiner::Serve(FName Item)
{
	const int32 Spot = SpotForHero();
	if (Spot < 0)
	{
		return nullptr;
	}
	ALyudDinerDish* D = SpawnDish(Item, FTransform(YawToWorld(0.f), ToWorld(Serving[Spot].Plate)), 1.f);
	if (D)
	{
		Serving[Spot].Dish = D;
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
		{
			Screen->Toast(LyudText::Get(TEXT("ui.diner.served"), { FStringFormatArg(ULyudInventory::ItemName(Item).ToString()) }));
		}
		Served(D);
		UE_LOG(LogTemp, Display, TEXT("DINERTEST served %s at spot %d"), *Item.ToString(), Spot);
	}
	return D;
}

void ALyudDiner::Served(ALyudDinerDish* Dish)
{
	// set down, not appearing on the counter: eased onto its place and heard landing (S_diner_plate_01 was never made: every
	// dish came in silence)
	Dish->SetDown();
	// the waitress on shift says a word, through the town talk's own moment (the restaurant waiter's "enjoy your meal"),
	// once for dishes served close together, and only near him
	const float Now = GetWorld()->GetTimeSeconds();
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	ULyudTownTalkSubsystem* Talk = ULyudTownTalkSubsystem::Get(this);
	const UPeopleLifeSubsystem* People = UPeopleLifeSubsystem::Get(this);
	if (!Hero || !Talk || !People || Now - LastServeWord < 25.f)
	{
		return;
	}
	for (const FString& Key : Staff)
	{
		const int32 Id = People->FindPerson(Key);
		FPersonInfo Who;
		if (Id < 0 || !People->GetPerson(Id, Who) || Who.Activity != TEXT("work_diner"))
		{
			continue;
		}
		AActor* Body = People->GetPersonActor(Id);
		if (IsValid(Body) && !Body->IsHidden() && FVector::DistSquared(Body->GetActorLocation(), Hero->GetActorLocation()) < FMath::Square(1200.f)
			&& Talk->SayEvent(Body, TEXT("rest_serve"), Id, TEXT("waiter")))
		{
			LastServeWord = Now;
			return;
		}
	}
}

void ALyudDiner::DishGone(ALyudDinerDish* Dish)
{
	Dishes.Remove(Dish);
}

void ALyudDiner::OnGameSaving_Implementation()
{
	// what the hero paid for (what the counter charged, the fried fish's the cook's fee, the coffee's CoffeePrice) and hasn't
	// had yet: on order, or on the counter untouched (a mug being poured too). The price is the one paid, kept with the order;
	// the item's usual one only for a dish that came without (the console's)
	auto PriceOf = [](FName Item, int32 Paid)
	{
		if (Paid >= 0)
		{
			return Paid;
		}
		if (Item == TEXT("diner_coffee"))
		{
			return CoffeePrice;
		}
		const FLyudItemDef* ID = ULyudInventory::FindDef(Item);
		return ID ? ID->Price : 0;
	};
	SavedRefund = 0;
	SavedFish.Reset();
	SavedFishGrams.Reset();
	// (a fried fish gives back the hero's own fish too: Cook took it out of the pocket)
	auto KeepFish = [this](FName Fish, float Grams)
	{
		if (!Fish.IsNone())
		{
			SavedFish.Add(Fish);
			SavedFishGrams.Add(Grams);
		}
	};
	for (const FPending& P : Pending)
	{
		SavedRefund += PriceOf(P.Item, P.Paid);
		KeepFish(P.FriedFrom, P.FriedGrams);
	}
	for (const ALyudDinerDish* D : Dishes)
	{
		if (IsValid(D) && D->GetLeft() >= 1.f)
		{
			SavedRefund += PriceOf(D->GetItem(), D->PaidRoubles);
			KeepFish(D->FriedFrom, D->FriedGrams);
		}
	}
}

void ALyudDiner::OnGameLoaded_Implementation()
{
	// the pocket's roubles are restored after the level's actors: refund on the next tick, once (SavedRefund is cleared, and
	// written afresh by the next save)
	TWeakObjectPtr<ALyudDiner> Self(this);
	GetWorldTimerManager().SetTimerForNextTick([Self]()
	{
		ALyudDiner* D = Self.Get();
		if (!D)
		{
			return;
		}
		if (ULyudFishingState* State = D->SavedFish.Num() > 0 ? ULyudFishingState::Get(D) : nullptr)
		{
			for (int32 I = 0; I < D->SavedFish.Num(); ++I)
			{
				State->GiveBackFish(D, D->SavedFish[I], D->SavedFishGrams.IsValidIndex(I) ? D->SavedFishGrams[I] : 0.f);
			}
			UE_LOG(LogTemp, Display, TEXT("DINERTEST fish given back on load: %d"), D->SavedFish.Num());
		}
		D->SavedFish.Reset();
		D->SavedFishGrams.Reset();
		if (D->SavedRefund <= 0)
		{
			return;
		}
		if (ULyudInventory* Inv = ULyudInventory::Get(D))
		{
			Inv->Earn(D->SavedRefund);
		}
		UE_LOG(LogTemp, Display, TEXT("DINERTEST refund on load: %d"), D->SavedRefund);
		D->SavedRefund = 0;
	});
}

void ALyudDiner::OnBought(FName Item, int32 Count)
{
	FLyudDinerDishDef Def;
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	if (!FindDishDef(Item, Def) || !Hero || FVector::Dist(Hero->GetActorLocation(), GetActorLocation()) > 3000.f)
	{
		return;
	}
	// not into the pocket: the waitress brings it on a plate in a few seconds. Bought ("get") is all that happened: no "use"
	// here, the plate emptied (or the hand-held dish eaten up) reports it, once
	if (ULyudInventory* Inv = ULyudInventory::Get(this))
	{
		Inv->Remove(Item, Count, false);
	}
	// what was paid, all the units together: shared out among them (the odd roubles on the first)
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	const int32 PaidAll = UI ? FMath::Max(UI->LastBoughtPrice, 0) : -1;
	ULyudFishingState* FishState = ULyudFishingState::Get(this);
	for (int32 I = 0; I < Count; ++I)
	{
		FPending P;
		P.Item = Item;
		P.Paid = PaidAll < 0 ? -1 : PaidAll / Count + (I == 0 ? PaidAll % Count : 0);
		if (Item == ULyudFishingState::DinerFishId && FishState && I == 0)
		{
			P.FriedFrom = FishState->CookedItem;
			P.FriedGrams = FishState->CookedGrams;
			FishState->CookedItem = NAME_None;
		}
		P.Spot = SpotForHero();
		P.Due = GetWorld()->GetTimeSeconds() + FMath::FRandRange(5.f, 9.f) + 3.f * Pending.Num();
		Pending.Add(P);
	}
}

void ALyudDiner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	StateEvery -= DeltaTime;
	if (StateEvery <= 0.f)
	{
		StateEvery = 1.f;
		UpdateState();
		UpdateSound();
		if (SignLanguage != LyudText::Language())
		{
			ApplySigns();
		}
	}
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		if (Now < Pending[I].Due)
		{
			continue;
		}
		const FPending P = Pending[I];
		Pending.RemoveAt(I);
		// where the hero is now: his table if he has sat down since (or the spot was taken meanwhile), else the one meant
		int32 Spot = SpotForHero();
		if (!(HeroSeat >= 0 && Spot >= 0 && Serving[Spot].bTable) && Serving.IsValidIndex(P.Spot) && !Serving[P.Spot].Dish.IsValid())
		{
			Spot = P.Spot;
		}
		// (never onto a place that already holds a plate: the one there would lose its place and get another set on it)
		ALyudDinerDish* D = Serving.IsValidIndex(Spot) && !Serving[Spot].Dish.IsValid()
			? SpawnDish(P.Item, FTransform(YawToWorld(0.f), ToWorld(Serving[Spot].Plate)), 1.f) : nullptr;
		if (D)
		{
			Serving[Spot].Dish = D;
			D->PaidRoubles = P.Paid;
			D->FriedFrom = P.FriedFrom;
			D->FriedGrams = P.FriedGrams;
			if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
			{
				Screen->Toast(LyudText::Get(TEXT("ui.diner.served"), { FStringFormatArg(ULyudInventory::ItemName(P.Item).ToString()) }));
			}
			Served(D);
			UE_LOG(LogTemp, Display, TEXT("DINERTEST served %s at spot %d"), *P.Item.ToString(), Spot);
		}
		else if (ULyudInventory* Inv = ULyudInventory::Get(this))
		{
			// every place on the counter is taken (or the plate couldn't be set down): back into the pocket it was bought
			// into (OnBought took it out), not lost
			Inv->Add(P.Item, 1, false);
			UE_LOG(LogTemp, Display, TEXT("DINERTEST no free place for %s: into the pocket"), *P.Item.ToString());
		}
	}
	TickCoffee(DeltaTime);
	TickSeats(DeltaTime);
	// nothing on order, no coffee being poured and the hero not in the room: five looks a second (the urn's prompt and the
	// hourly state need no more); otherwise every frame (the pour follows the hand)
	const AHeroCharacter* Near = LyudPlayer::PawnHero(GetWorld());
	const bool bQuiet = Pending.IsEmpty() && Pour == EPour::None && !bCoffeePrompt
		&& (!Near || FVector::DistSquared(Near->GetActorLocation(), ToWorld(CoffeeStand)) > FMath::Square(2500.f));
	const float WantInterval = bQuiet ? 0.2f : 0.f;
	if (PrimaryActorTick.TickInterval != WantInterval)
	{
		SetActorTickInterval(WantInterval);
	}
}

// ---- self-service coffee ------------------------------------------------------------------------------------------------------

bool ALyudDiner::PourCoffee()
{
	if (Pour != EPour::None || !bOpen)
	{
		return false;
	}
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	ULyudInventory* Inv = ULyudInventory::Get(this);
	if (!Reach || Reach->IsBusy() || !Inv)
	{
		return false;
	}
	if (!Inv->Spend(CoffeePrice))
	{
		if (ULyudGameScreen* Screen = ULyudGameScreen::Get(this))
		{
			Screen->Toast(LyudText::Get(TEXT("ui.diner.no_money")));
		}
		return false;
	}
	// the coins put down on the coffee table, by the tray of mugs
	if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
	{
		Scape->PlayEffect(TEXT("rest_coins"), ToWorld(CoffeeMugs), 0.45f);
	}
	if (ULyudHandUse* Hand = ULyudHandUse::Get(this))
	{
		Hand->PutAway();
	}
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	bCoffeePrompt = false;
	// a clean mug from the tray (upside down there: it turns over on the way to the tap)
	ALyudDinerDish* Mug = SpawnDish(TEXT("diner_coffee"), FTransform(YawToWorld(0.f), ToWorld(CoffeeMugs)), 1.f);
	if (!Mug)
	{
		// no mug to pour into (food.json has no plated diner_coffee): the coffee was paid for above
		Inv->Earn(CoffeePrice);
		return false;
	}
	Mug->SetPoured(0.f);
	Mug->SetReady(false);
	PourMug = Mug;
	Pour = EPour::ToTray;
	PourT = 0.f;
	UE_LOG(LogTemp, Display, TEXT("DINERTEST coffee: pouring"));
	return true;
}

void ALyudDiner::PoseHandAt(const FVector& Palm, const FVector& Finger, const FVector& Normal, float Curl, const FReachShape* Shape)
{
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	const APlayerController* PC = LyudDiner::Controller(GetWorld());
	UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
	if (!Reach || !PC)
	{
		return;
	}
	const FTransform Frame(FRotator(0.f, PC->GetControlRotation().Yaw, 0.f), Hero->EyeLocation());
	FHeroHoldPose H;
	H.Pos = Frame.InverseTransformPosition(Palm);
	H.FingerDir = Frame.InverseTransformVectorNoScale(Finger);
	H.PalmNormal = Frame.InverseTransformVectorNoScale(Normal);
	H.PitchFollow = 0.f;
	H.Curl = Curl;
	H.BlendTime = 0.25f;
	if (Shape)
	{
		const FTransform PalmFrame(FRotationMatrix::MakeFromXZ(Finger, Normal).ToQuat(), Palm);
		H.Shape = Shape->Transformed(PalmFrame.Inverse());
	}
	Reach->SetOverrideHold(H, this);
}

void ALyudDiner::TickCoffee(float DeltaTime)
{
	const UWorld* World = GetWorld();
	AHeroCharacter* Hero = LyudPlayer::PawnHero(World);
	const APlayerController* PC = LyudDiner::Controller(World);
	if (!Hero || !PC)
	{
		// the player flies off as a bird from the urn: the coffee line does not go with him
		if (bCoffeePrompt)
		{
			bCoffeePrompt = false;
			if (ULyudInventoryUI* GoneUI = ULyudInventoryUI::Get(this)) { GoneUI->SetPrompt(this, FText::GetEmpty()); }
		}
		return;
	}
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (Pour == EPour::None)
	{
		// the prompt at the coffee table: standing at it, looking at the urn, nothing poured and waiting there
		const FVector Urn = ToWorld(CoffeeTap + FVector(-0.1, 0.0, 0.1));
		const FVector Eye = Hero->EyeLocation();
		const bool bWaiting = Dishes.ContainsByPredicate([this](const TObjectPtr<ALyudDinerDish>& D)
		{
			return D && D->GetItem() == TEXT("diner_coffee") && !D->IsEmpty() && FVector::Dist(D->GetActorLocation(), ToWorld(CoffeeCup)) < 30.f;
		});
		const ULyudBiteSubsystem* Bite = ULyudBiteSubsystem::Get(this);
		// (not with the hands on a led bike's bars: the mug's hand would ride on them)
		const bool bAt = bOpen && !bWaiting && !(Bite && Bite->IsEating()) && !(UI && UI->IsOpen()) && !Hero->IsHandTaken()
			&& FVector::Dist2D(Hero->GetActorLocation(), ToWorld(CoffeeStand)) < 140.f
			&& FVector::DotProduct(PC->GetControlRotation().Vector(), (Urn - Eye).GetSafeNormal()) > 0.75f
			// a door in view takes E (ULyudDoorSubsystem polls it): or one press would open it and pour a paid coffee too
			&& !(ULyudDoorSubsystem::Get(this) && ULyudDoorSubsystem::Get(this)->DoorInView());
		// (and put back once the one slot is free after another line borrowed it, the coffee line stayed gone while he stood
		// at the urn; rewritten after a language switch only while it is the urn's line)
		const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
		if (UI && (bAt != bCoffeePrompt || (bAt && (!LineOwner || (LineOwner == this && CoffeePromptLanguage != LyudText::Language())))))
		{
			CoffeePromptLanguage = LyudText::Language();
			UI->SetPrompt(this, bAt ? LyudText::Get(TEXT("ui.diner.coffee_prompt"), { FStringFormatArg(CoffeePrice) }) : FText::GetEmpty());
		}
		bCoffeePrompt = bAt;
		// only while the urn's line is the one showing: another line up over it (a talk offer, a seat) has that press, or one
		// E did that and poured a paid coffee unseen
		if (bAt && (!UI || UI->PromptAllows(this)) && ANpcTalkDirector::UsePressed(PC))
		{
			if (UI)
			{
				UI->SetPrompt(this, FText::GetEmpty());
			}
			bCoffeePrompt = false;
			PourCoffee();
		}
		return;
	}
	ALyudDinerDish* Mug = PourMug.Get();
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Mug || !Reach)
	{
		// the mug went before it was poured (it is made ready only at the end of the pour): the coffee paid for comes back
		if (!Mug)
		{
			if (ULyudInventory* Inv = ULyudInventory::Get(this))
			{
				Inv->Earn(CoffeePrice);
			}
		}
		Pour = EPour::None;
		Stream->SetVisibility(false);
		if (Reach)
		{
			Reach->ClearOverrideHold(this);
		}
		return;
	}
	PourT += DeltaTime;
	const FVector Along = YawToWorld(0.f).RotateVector(FVector(1.f, 0.f, 0.f));       // +x: from the urn toward the hero
	const float R = Mug->Radius();
	const float HH = Mug->HalfHeight();
	// the hand round a mug standing (upright) with its centre at C: palm on its side toward the hero's right, fingers round it
	auto Grip = [&](const FVector& C, float Curl)
	{
		const FVector Side = (C - Hero->EyeLocation()).GetSafeNormal2D();
		const FVector Out = FVector::CrossProduct(FVector::UpVector, Side).GetSafeNormal();     // the hero's right of the mug
		FReachShape S;
		S.AddCapsule(C, FVector::UpVector, HH * 0.7f, R);
		PoseHandAt(C + Out * (R + 1.f), Side, -Out, Curl, &S);
	};
	const FVector TrayC = ToWorld(CoffeeMugs) + FVector(0.f, 0.f, HH);
	const FVector TapC = ToWorld(CoffeeCup) + FVector(0.f, 0.f, HH);
	const FVector Lever = ToWorld(CoffeeTap) + FVector(0.f, 0.f, 9.f);
	if (FVector::Dist2D(Hero->GetActorLocation(), ToWorld(CoffeeStand)) > 260.f || Hero->IsHandTaken())
	{
		// walked off mid-pour (or the hands went onto a led bike's bars): the hand let go of the lever or the mug, which
		// stands under the tap filled, as paid for (the arm stretched after the urn from across the room)
		Stream->SetVisibility(false);
		Mug->SetActorLocationAndRotation(TapC, Mug->RestTransform().GetRotation());
		Mug->SetPoured(1.f);
		Mug->SetReady(true);
		Reach->ClearOverrideHold(this);
		Pour = EPour::None;
		UE_LOG(LogTemp, Display, TEXT("DINERTEST coffee: poured (he walked off)"));
	}
	switch (Pour)
	{
	case EPour::ToTray:
		Grip(TrayC, FMath::Clamp(PourT / 0.5f, 0.f, 1.f));
		if (PourT > 0.5f) { Pour = EPour::Carry; PourT = 0.f; }
		break;
	case EPour::Carry:
	{
		const float A = FMath::SmoothStep(0.f, 1.f, FMath::Clamp(PourT / 0.7f, 0.f, 1.f));
		const FVector C = FMath::Lerp(TrayC, TapC, A) + FVector(0.f, 0.f, 6.f * FMath::Sin(A * PI));
		Mug->SetActorLocationAndRotation(C, Mug->RestTransform().GetRotation());
		Grip(C, 1.f);
		if (PourT > 0.7f)
		{
			Mug->SetActorLocation(TapC);
			Pour = EPour::Lever;
			PourT = 0.f;
			// the mug under the tap (a pool of its own once made, the restaurant's clink meanwhile: sound_alias.json)
			if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
			{
				Scape->PlayEffect(TEXT("diner_clink"), TapC, 0.4f);
			}
		}
		break;
	}
	case EPour::Lever:
	case EPour::Pour:
	{
		// fingers on the lever's knob from above, pressing it down while it pours
		const float Press = Pour == EPour::Pour ? 2.f : 0.f;
		PoseHandAt(Lever + FVector(0.f, 0.f, 2.f - Press), Along * -1.f, -FVector::UpVector, 0.5f, nullptr);
		if (Pour == EPour::Lever && PourT > 0.45f)
		{
			Pour = EPour::Pour;
			PourT = 0.f;
			if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
			{
				Scape->PlayEffect(TEXT("diner_pour"), TapC, 0.7f);
			}
		}
		if (Pour == EPour::Pour)
		{
			const float Share = FMath::Clamp(PourT / 3.f, 0.f, 0.92f);
			Mug->SetPoured(Share);
			// the stream from the spout down to the coffee's surface in the mug
			const FVector Top = ToWorld(CoffeeTap);
			const float Surface = TapC.Z - HH + 1.f + 7.5f * Share;
			const float Len = FMath::Max(Top.Z - Surface, 1.f);
			Stream->SetWorldLocation(FVector(Top.X, Top.Y, Top.Z - Len / 2.f));
			Stream->SetWorldScale3D(FVector(0.006f, 0.006f, Len / 100.f));
			Stream->SetVisibility(true);
			if (PourT > 3.2f)
			{
				Stream->SetVisibility(false);
				Pour = EPour::Back;
				PourT = 0.f;
			}
		}
		break;
	}
	case EPour::Back:
		if (PourT > 0.2f)
		{
			Reach->ClearOverrideHold(this);
			// the mug stands under the tap, full: the left button drinks it (ALyudDinerDish)
			Mug->SetPoured(1.f);
			Mug->SetReady(true);
			Pour = EPour::None;
			UE_LOG(LogTemp, Display, TEXT("DINERTEST coffee: poured"));
		}
		break;
	default:
		break;
	}
	// the poured mug stands on the drip tray under the tap from now on (where it goes back between sips)
	if (Pour == EPour::None)
	{
		FTransform T = Mug->RestTransform();
		T.SetLocation(TapC);
		Mug->SetRest(T);
	}
}

// ---- console -----------------------------------------------------------------------------------------------------------------------

// ---- seats --------------------------------------------------------------------------------------------------------------------

void ALyudDiner::LoadSeats(const TSharedPtr<FJsonObject>& L)
{
	SeatPromptKey = NewObject<USceneComponent>(this, TEXT("SeatPrompt"));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!L->TryGetArrayField(TEXT("hero_seats"), List))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FSeat S;
		S.Kind = FName(O->GetStringField(TEXT("kind")));
		S.At = LyudJson::Vec(O, TEXT("at"));
		S.Yaw = (float)O->GetNumberField(TEXT("yaw"));
		const float Foot = O->HasTypedField<EJson::Number>(TEXT("foot_z")) ? (float)O->GetNumberField(TEXT("foot_z")) : 0.f;
		// a stool's sitter rests his feet on the counter's foot rail: the seat's floor is the rail
		S.At.Z += Foot;
		S.SeatZ = (float)O->GetNumberField(TEXT("seat_z")) - Foot;
		const TArray<TSharedPtr<FJsonValue>>* Table = nullptr;
		if (O->TryGetArrayField(TEXT("table"), Table) && Table->Num() >= 3)
		{
			const FVector T = LyudJson::Vec(O, TEXT("table"));
			// a stool's plate is the counter's place in front of it; a booth's is a place of its own on the table
			int32 Near = -1;
			for (int32 I = 0; I < Serving.Num(); ++I)
			{
				if (!Serving[I].bTable && FVector::Dist2D(Serving[I].Plate, T) < 0.2f)
				{
					Near = I;
				}
			}
			if (Near < 0)
			{
				FServing Sv;
				Sv.Plate = T;
				Sv.Stool = S.At;
				Sv.bTable = true;
				Near = Serving.Add(Sv);
			}
			S.Serving = Near;
		}
		Seats.Add(S);
	}
}

FTransform ALyudDiner::SeatFrameWorld(const FSeat& S) const
{
	return FTransform(YawToWorld(S.Yaw), ToWorld(S.At));
}

FVector ALyudDiner::SeatCushionWorld(const FSeat& S) const
{
	// the cushion's middle: a little back from its front edge, on its top
	return SeatFrameWorld(S).TransformPosition(FVector(S.Kind == TEXT("stool") ? -18.f : -22.f, 0.f, S.SeatZ * 100.f));
}

bool ALyudDiner::SeatTaken(int32 Index) const
{
	const FVector C = SeatCushionWorld(Seats[Index]);
	for (TActorIterator<ANpcBody> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden() && FVector::Dist2D(It->GetActorLocation(), C) < 40.f && FMath::Abs(It->GetActorLocation().Z - C.Z) < 150.f)
		{
			return true;
		}
	}
	return false;
}

int32 ALyudDiner::SeatInView() const
{
	// a free seat within reach (1.3 m from the feet) that the view points at
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	const APlayerController* PC = LyudDiner::Controller(GetWorld());
	if (!Hero || !PC || Hero->IsSeated() || Seats.Num() == 0 || !IsHeroInside())
	{
		return -1;
	}
	const FVector Eye = Hero->EyeLocation(), Look = PC->GetControlRotation().Vector();
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	int32 Best = -1;
	float BestDot = 0.8f;
	for (int32 I = 0; I < Seats.Num(); ++I)
	{
		const FVector C = SeatCushionWorld(Seats[I]);
		if (FVector::Dist2D(C, Feet) > 130.f || FMath::Abs(C.Z - Feet.Z) > 120.f)
		{
			continue;
		}
		const float Dot = FVector::DotProduct(Look, (C - Eye).GetSafeNormal());
		if (Dot > BestDot && !SeatTaken(I))
		{
			BestDot = Dot;
			Best = I;
		}
	}
	return Best;
}

bool ALyudDiner::SitHero(int32 Index)
{
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	APlayerController* PC = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	if (!Hero || !PC)
	{
		return false;
	}
	if (Index < 0 || !Seats.IsValidIndex(Index))
	{
		if (Hero->IsSeated() && HeroSeat >= 0)
		{
			Hero->StandUp();
		}
		HeroSeat = -1;
		return Index < 0;
	}
	if (SeatTaken(Index))
	{
		return false;
	}
	if (Hero->IsSeated())
	{
		Hero->StandUp();
	}
	const FSeat& S = Seats[Index];
	const FTransform W = SeatFrameWorld(S);
	// the way out: to the aisle from a booth (its table is in front), back off a stool, forward off the nose's bench; the first
	// of a few floor points round the seat where a standing body fits
	const UCapsuleComponent* Cap = Hero->GetCapsuleComponent();
	const float Half = Cap->GetScaledCapsuleHalfHeight(), Rad = Cap->GetScaledCapsuleRadius();
	const FVector Fwd = W.GetRotation().GetForwardVector(), Side = W.GetRotation().GetRightVector();
	const FVector Floor = ToWorld(FVector(S.At.X, S.At.Y, 0.0));
	TArray<FVector> Tries;
	if (S.Kind == TEXT("stool"))
	{
		Tries = { Floor - Fwd * 62.f, Floor - Fwd * 78.f };      // At is the cushion's front edge: past the stool behind it
	}
	else if (S.Kind == TEXT("booth"))
	{
		// the aisle is on the booths' open side (+y of the car, past BOOTH_Y): straight across from the cushion
		const FVector Cushion = ToLocal(SeatCushionWorld(S));
		Tries = { ToWorld(FVector(Cushion.X, -1.35, 0.0)), ToWorld(FVector(Cushion.X, -1.2, 0.0)) };
	}
	Tries.Append({ Floor + Fwd * 45.f, Floor + Fwd * 65.f, Floor + Fwd * 30.f + Side * 60.f, Floor + Fwd * 30.f - Side * 60.f });
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DinerSeatExit), false, Hero);
	FVector Exit = Tries.Last();
	for (const FVector& T : Tries)
	{
		if (!GetWorld()->OverlapAnyTestByChannel(T + FVector(0.f, 0.f, Half + 4.f), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(Rad, Half), Q))
		{
			Exit = T;
			break;
		}
	}
	USceneComponent* Base = GetRootComponent();
	const FTransform Local = W.GetRelativeTransform(Base->GetComponentTransform());
	const FVector ExitLocal = Base->GetComponentTransform().InverseTransformPosition(Exit);
	if (ULyudHandUse* Hand = ULyudHandUse::Get(this))
	{
		Hand->PutAway();
	}
	Hero->SitOn(Base, Local, S.SeatZ * 100.f, ExitLocal);
	HeroSeat = Index;
	bSeatLandPending = true;
	// the view sits down too: to the table (or the counter), a little down, turning there as he sits (it snapped there)
	SeatLook.Start(PC, FRotator(-14.f, W.Rotator().Yaw, 0.f));
	StandPromptFor = 3.f;
	UE_LOG(LogTemp, Display, TEXT("DINERTEST sit %d %s"), Index, *DescribeSeat(Index));
	return true;
}

FString ALyudDiner::DescribeSeat(int32 Index) const
{
	if (!Seats.IsValidIndex(Index))
	{
		return TEXT("none");
	}
	const FSeat& S = Seats[Index];
	const FVector C = SeatCushionWorld(S);
	return FString::Printf(TEXT("%s cushion (%.0f %.0f %.0f) yaw %.0f seat %.0f cm table %d"), *S.Kind.ToString(), C.X, C.Y, C.Z,
		SeatFrameWorld(S).Rotator().Yaw, S.SeatZ * 100.f, S.Serving);
}

int32 ALyudDiner::SpotForHero() const
{
	if (Seats.IsValidIndex(HeroSeat))
	{
		const int32 Own = Seats[HeroSeat].Serving;
		if (Serving.IsValidIndex(Own) && !Serving[Own].Dish.IsValid() && !Pending.ContainsByPredicate([Own](const FPending& P) { return P.Spot == Own; }))
		{
			return Own;
		}
	}
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	return FreeSpotNear(Hero ? Hero->GetActorLocation() : GetActorLocation());
}

void ALyudDiner::TickSeats(float DeltaTime)
{
	AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	const APlayerController* PC = LyudDiner::Controller(GetWorld());
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!Hero || !PC || Seats.Num() == 0)
	{
		// not the hero any more (a bird's flight): neither "sit" nor "stand up" stays on the screen
		if (UI && (SeatLooked >= 0 || UI->GetPromptOwner() == SeatPromptKey.Get()))
		{
			UI->SetPrompt(SeatPromptKey, FText::GetEmpty());
		}
		SeatLooked = -1;
		StandPromptFor = 0.f;
		bSeatLandPending = false;
		return;
	}
	// the stool's or the booth's cushion takes his weight as his hips come down on it (silent before)
	if (bSeatLandPending && (!Hero->IsSeated() || !Seats.IsValidIndex(HeroSeat)))
	{
		bSeatLandPending = false;
	}
	else if (bSeatLandPending && LyudSitFeel::Landed(Hero->GetSitAlpha()))
	{
		bSeatLandPending = false;
		if (ULyudSoundscapeSubsystem* Scape = ULyudSoundscapeSubsystem::Get(this))
		{
			const FSeat& Sat = Seats[HeroSeat];
			Scape->PlayEffect(Sat.Kind == TEXT("booth") ? TEXT("sail_bump_plastic") : TEXT("sail_bump_wood"), SeatCushionWorld(Sat), 0.2f);
		}
	}
	// the view on its way to the table (only while he still sits: up again, the look is his)
	if (SeatLook.IsRunning())
	{
		if (HeroSeat >= 0 && Hero->IsSeated())
		{
			SeatLook.Tick(DeltaTime);
		}
		else
		{
			SeatLook.Stop();
		}
	}
	if (HeroSeat >= 0 && !Hero->IsSeated())
	{
		HeroSeat = -1;              // got up by a step or Space
		StandPromptFor = 0.f;
		if (UI)
		{
			UI->SetPrompt(SeatPromptKey, FText::GetEmpty());
		}
	}
	const ULyudBiteSubsystem* Bite = ULyudBiteSubsystem::Get(this);
	const bool bBusy = (Bite && Bite->IsEating()) || (UI && UI->IsOpen()) || Pour != EPour::None || bCoffeePrompt;
	if (HeroSeat >= 0)
	{
		// "E: stand up" while he sits (the prompt rule): put up as he sits, again whenever the slot comes free (a dish's eat or
		// drink line looked away from, the meal put down), rewritten after a language switch only while it is ours; a dish
		// looked at or a meal takes the line over. (It went after three seconds: sitting on, nothing said how to get up.)
		const UObject* SeatLineOwner = UI ? UI->GetPromptOwner() : nullptr;
		if (UI && !bBusy && (StandPromptFor > 0.f || !SeatLineOwner
			|| (SeatLineOwner == SeatPromptKey.Get() && SeatPromptLanguage != LyudText::Language())))
		{
			StandPromptFor = 0.f;
			SeatPromptLanguage = LyudText::Language();
			UI->SetPrompt(SeatPromptKey, LyudText::Get(TEXT("ui.diner.stand")));
		}
		// (not the press that moves a talk on: it doesn't get him up too; someone merely in front of him doesn't keep him seated)
		if (!bBusy && ANpcTalkDirector::UsePressed(PC, true))
		{
			UseSeat();
		}
		return;
	}
	// the seat looked at: polled a few times a second (a dozen NPC bodies to check), the key every frame
	SeatPollIn -= DeltaTime;
	if (SeatPollIn <= 0.f)
	{
		SeatPollIn = 0.12f;
		const int32 Was = SeatLooked;
		SeatLooked = bBusy || Hero->IsOnBike() || Hero->IsLeadingBike() ? -1 : SeatInView();
		// a door in view takes E (ULyudDoorSubsystem polls it): no seat offered then, or one press opens it and sits him down
		if (const ULyudDoorSubsystem* DoorSys = ULyudDoorSubsystem::Get(this); SeatLooked >= 0 && DoorSys && DoorSys->DoorInView())
		{
			SeatLooked = -1;
		}
		// (said again once the one slot came free after the coffee, a dish or another prompt took it: the line was gone for
		// good, E still sitting him down; not taken back while the other line is up, or the two would trade the slot; and
		// written again after a language switch while it is still ours)
		const UObject* LineOwner = UI ? UI->GetPromptOwner() : nullptr;
		if (UI && ((SeatLooked >= 0) != (Was >= 0)
			|| (SeatLooked >= 0 && (!LineOwner || (LineOwner == SeatPromptKey.Get() && SeatPromptLanguage != LyudText::Language())))))
		{
			SeatPromptLanguage = LyudText::Language();
			UI->SetPrompt(SeatPromptKey, SeatLooked >= 0 ? LyudText::Get(TEXT("ui.diner.sit")) : FText::GetEmpty());
		}
	}
	// only while the "sit" line is the one showing: another line up over it (a talk offer, a dish) has that press, or one E
	// did that and sat him down unseen
	if (SeatLooked >= 0 && !bBusy && (!UI || UI->PromptAllows(SeatPromptKey.Get())) && ANpcTalkDirector::UsePressed(PC))
	{
		UseSeat();
	}
}

bool ALyudDiner::UseSeat()
{
	const AHeroCharacter* Hero = LyudPlayer::PawnHero(GetWorld());
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
	{
		UI->SetPrompt(SeatPromptKey, FText::GetEmpty());
	}
	StandPromptFor = 0.f;
	if (Hero && Hero->IsSeated())
	{
		return HeroSeat >= 0 && SitHero(-1);
	}
	const int32 Seat = SeatInView();
	SeatLooked = -1;
	return Seat >= 0 && SitHero(Seat);
}

static FAutoConsoleCommandWithWorldAndArgs GDinerSit(TEXT("lyud.Diner.Sit"), TEXT("lyud.Diner.Sit <seat>|-1: sits the hero on a diner seat (layout hero_seats), -1 gets him up"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			const int32 I = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			UE_LOG(LogTemp, Display, TEXT("DINERTEST sit %d: %d"), I, D->SitHero(I) ? 1 : 0);
		}
	}));

static FAutoConsoleCommandWithWorld GDinerUse(TEXT("lyud.Diner.Use"), TEXT("lyud.Diner.Use: what E does at a seat (sit on the one looked at, or get up)"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			const bool bDid = D->UseSeat();
			UE_LOG(LogTemp, Display, TEXT("DINERTEST use: %d, hero on %d"), bDid ? 1 : 0, D->HeroSeatIndex());
		}
	}));

static FAutoConsoleCommandWithWorld GDinerSeats(TEXT("lyud.Diner.Seats"), TEXT("lyud.Diner.Seats: lists the diner's seats"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (const ALyudDiner* D = ALyudDiner::Find(World))
		{
			for (int32 I = 0; I < D->NumSeats(); ++I)
			{
				UE_LOG(LogTemp, Display, TEXT("DINERTEST seat %d %s"), I, *D->DescribeSeat(I));
			}
			UE_LOG(LogTemp, Display, TEXT("DINERTEST seats %d, hero on %d"), D->NumSeats(), D->HeroSeatIndex());
		}
	}));

static FAutoConsoleCommandWithWorld GDinerState(TEXT("lyud.Diner.State"), TEXT("lyud.Diner.State: open/closed, lit, doors, dishes"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			UE_LOG(LogTemp, Display, TEXT("DINERTEST state %s, hero %s"), D->IsOpen() ? TEXT("open") : TEXT("closed"),
				D->IsHeroInside() ? TEXT("inside") : TEXT("outside"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDinerServe(TEXT("lyud.Diner.Serve"), TEXT("lyud.Diner.Serve <item>: a dish on the counter in front of the hero"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			D->Serve(FName(Args.Num() > 0 ? *Args[0] : TEXT("diner_spaghetti")));
		}
	}));

static FAutoConsoleCommandWithWorld GDinerCoffee(TEXT("lyud.Diner.Coffee"), TEXT("lyud.Diner.Coffee: pours a mug at the coffee table"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			D->PourCoffee();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDinerOpen(TEXT("lyud.Diner.Open"), TEXT("lyud.Diner.Open 1|0|-1: force open, closed, or by the staff"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ALyudDiner* D = ALyudDiner::Find(World))
		{
			D->ForceOpen = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : -1;
		}
	}));

static FAutoConsoleCommandWithWorld GDinerEat(TEXT("lyud.Diner.Eat"), TEXT("lyud.Diner.Eat: starts eating the dish nearest the hero (checks without a mouse)"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const AHeroCharacter* Hero = LyudPlayer::PawnHero(World);
		ALyudDinerDish* Best = nullptr;
		float BestD = 1e9f;
		for (TActorIterator<ALyudDinerDish> It(World); It && Hero; ++It)
		{
			const float Dd = FVector::Dist(It->GetActorLocation(), Hero->GetActorLocation());
			if (!It->IsEmpty() && Dd < BestD)
			{
				Best = *It;
				BestD = Dd;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("DINERTEST eat %s: %d"), Best ? *Best->GetItem().ToString() : TEXT("none"), Best && Best->StartEating() ? 1 : 0);
	}));

#include "LyudGoodsItem.h"
#include "LyudPrimitive.h"
#include "City/LyudFairGoods.h"

#include "Components/StaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "UObject/Package.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "LyudText.h"
#include "LyudInventory.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

ALyudGoodsItem::ALyudGoodsItem()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
}

UMaterialInstanceDynamic* ALyudGoodsItem::SharedMaterial(UMaterialInterface* Base, const FLinearColor& Color, UTexture* Label)
{
	if (!Base)
	{
		return nullptr;
	}
	// raw rooted pointers, not static smart pointers (those are destroyed after the UObject system at exit)
	static TMap<FString, UMaterialInstanceDynamic*> Cache;
	const FString Key = FString::Printf(TEXT("%s|%s|%s"), *Base->GetPathName(), *Color.ToString(), Label ? *Label->GetPathName() : TEXT(""));
	if (UMaterialInstanceDynamic* const* Found = Cache.Find(Key))
	{
		return *Found;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
	MID->SetVectorParameterValue(TEXT("Color"), Color);
	if (Label)
	{
		MID->SetTextureParameterValue(TEXT("Label"), Label);
	}
	MID->AddToRoot();
	Cache.Add(Key, MID);
	return MID;
}

void ALyudGoodsItem::SetShelfStock(AActor* Item)
{
	if (!Item)
	{
		return;
	}
	TInlineComponentArray<UPrimitiveComponent*> Prims(Item);
	for (UPrimitiveComponent* P : Prims)
	{
		// 5..30 cm things behind glass: not drawn from across the hall or the cable car; a flag changed on a registered
		// component needs its render state re-made (once, at stocking)
		if (P->bAffectDistanceFieldLighting)
		{
			P->bAffectDistanceFieldLighting = false;
			P->MarkRenderStateDirty();
		}
		P->SetCullDistance(2500.f);
	}
}

UStaticMeshComponent* ALyudGoodsItem::Part(UStaticMesh* Mesh, const FVector& Loc, const FVector& Size, const FLinearColor& Color)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	C->SetRelativeLocation(Loc);
	C->SetRelativeScale3D(Size / 100.f);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// carried in the hand, it moves every frame: out of Lumen and distance-field lighting
	C->bAffectDynamicIndirectLighting = false;
	C->bAffectDistanceFieldLighting = false;
	if (UMaterialInstanceDynamic* MID = SharedMaterial(LyudPrimitive::BasicShapeMaterial(), Color))
	{
		C->SetMaterial(0, MID);
	}
	C->RegisterComponent();
	return C;
}

void ALyudGoodsItem::Init(FName InItem)
{
	Item = InItem;
	const FLyudItemDef* Def = ULyudInventory::FindDef(Item);
	if (!Def)
	{
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	const FVector S = Def->Size;
	const FLinearColor C = Def->Tint;
	const FLinearColor Dark = C * 0.55f + FLinearColor(0.02f, 0.02f, 0.02f);
	Half = S * 0.5f;
	bThin = Def->Look == ELyudItemLook::Flat;
	// the front picture: the icon on a thin plate that sits on the front face (a cylinder gets a flat label strip)
	FVector PlateSize(0.25f, S.Y * 0.86f, S.Z * 0.7f);
	float PlateX = Half.X + 0.05f;
	switch (Def->Look)
	{
	case ELyudItemLook::Pack:
		Part(Cube, FVector::ZeroVector, S, C);
		Part(Cube, FVector(0.f, 0.f, Half.Z - 0.6f), FVector(S.X + 0.6f, S.Y + 0.2f, 1.6f), Dark);        // the crimped top
		break;
	case ELyudItemLook::Flat:
		Part(Cube, FVector::ZeroVector, S, C);
		PlateSize = FVector(0.1f, S.Y * 0.92f, S.Z * 0.92f);
		break;
	case ELyudItemLook::Cup:
		Part(Cyl, FVector::ZeroVector, FVector(S.X, S.Y, S.Z), C);
		Part(Cyl, FVector(0.f, 0.f, Half.Z + 0.4f), FVector(S.X + 0.8f, S.Y + 0.8f, 1.f), Dark);          // the lid
		Part(Cyl, FVector(0.f, 0.f, -1.f), FVector(S.X * 0.62f, S.Y * 0.62f, S.Z * 0.5f) * 0.7f, Dark);     // the sleeve's shade under it
		PlateSize = FVector(0.25f, S.Y * 0.45f, S.Z * 0.45f);
		PlateX = Half.X - 0.1f;
		break;
	case ELyudItemLook::Glass:
		// the drink itself, in its own colour (tea amber, kvass dark, tomato juice red, a milkshake white: the item's tint;
		// every glass was tea-coloured), its level going down as it is drunk (SetLevel)
		Liquid = Part(Cyl, FVector::ZeroVector, S, C);
		LiquidBase = Liquid ? Liquid->GetRelativeTransform() : FTransform::Identity;
		Part(Cyl, FVector(0.f, 0.f, -0.6f), FVector(S.X + 0.9f, S.Y + 0.9f, S.Z * 0.7f), FLinearColor(0.75f, 0.75f, 0.78f));   // the metal holder
		PlateSize = FVector(0.25f, S.Y * 0.4f, S.Z * 0.4f);
		PlateX = Half.X + 0.35f;
		break;
	case ELyudItemLook::Bottle:
		Part(Cyl, FVector(0.f, 0.f, -S.Z * 0.12f), FVector(S.X, S.Y, S.Z * 0.72f), C);
		Part(Cyl, FVector(0.f, 0.f, S.Z * 0.34f), FVector(S.X * 0.4f, S.Y * 0.4f, S.Z * 0.3f), C);
		Part(Cyl, FVector(0.f, 0.f, Half.Z), FVector(S.X * 0.46f, S.Y * 0.46f, 0.8f), FLinearColor(0.1f, 0.35f, 0.7f));
		PlateSize = FVector(0.25f, S.Y * 0.55f, S.Z * 0.35f);
		PlateX = Half.X - 0.15f;
		break;
	case ELyudItemLook::Cone:
		// (the engine's cone has its point up: turned over, the waffle's point down under the scoop)
		Part(Cone, FVector(0.f, 0.f, -S.Z * 0.2f), FVector(S.X, S.Y, S.Z * 0.6f), FLinearColor(0.75f, 0.5f, 0.2f))->SetRelativeRotation(FRotator(0.f, 0.f, 180.f));
		Part(Ball, FVector(0.f, 0.f, S.Z * 0.2f), FVector(S.X * 1.1f), C);
		PlateSize = FVector();
		break;
	default:
		Part(Ball, FVector::ZeroVector, S, C);
		PlateSize = FVector();
		break;
	}
	// a printed label when the item has one (the grocery's feeds: T_Label_<id>), in its own proportions, else its icon
	UTexture2D* Label = PlateSize.X > 0.f ? LyudText::LoadTexture(TEXT("Hall"), TEXT("T_Label_") + Item.ToString()) : nullptr;
	if (Label && Label->GetSizeX() > 0)
	{
		const float Aspect = (float)Label->GetSizeY() / (float)Label->GetSizeX();
		// (on a pack, under its crimped top)
		const float Room = Def->Look == ELyudItemLook::Pack ? S.Z - 2.4f : S.Z;
		PlateSize.Z = FMath::Min(Room * 0.9f, S.Y * 0.86f * Aspect);
		PlateSize.Y = PlateSize.Z / Aspect;
	}
	const float PlateZ = Def->Look == ELyudItemLook::Flat ? 0.f : Label && Def->Look == ELyudItemLook::Pack ? -1.2f : -S.Z * 0.02f;
	if (PlateSize.X > 0.f)
	{
		UStaticMeshComponent* Plate = Part(Cube, FVector(PlateX, 0.f, PlateZ), PlateSize, FLinearColor::White);
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Hall/M_BottleLabel.M_BottleLabel")))
		{
			UTexture* Picture = Label;
			if (!Picture)
			{
				if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this))
				{
					Picture = UI->IconTexture(Item);
				}
			}
			Plate->SetMaterial(0, SharedMaterial(Base, FLinearColor::White, Picture));
		}
	}
}

void ALyudGoodsItem::SetGrip(const FVector& Center, const FVector& Axis, float Radius, float HalfLength)
{
	bGrip = true;
	GripCenter = Center;
	GripAxis = Axis.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	GripRadius = Radius;
	GripHalf = HalfLength;
}

FReachShape ALyudGoodsItem::GripShape() const
{
	FReachShape S;
	if (bGrip)
	{
		S.AddCapsule(GripCenter, GripAxis, GripHalf, GripRadius);
	}
	return S;
}

void ALyudGoodsItem::AddEdible(USceneComponent* EdiblePart, const FVector& Anchor)
{
	if (EdiblePart)
	{
		Edible.Add(EdiblePart);
		EdibleBase.Add(EdiblePart->GetRelativeTransform());
		EatAnchor = Anchor;
	}
}

bool ALyudGoodsItem::SetLeft(float Left)
{
	if (Edible.Num() == 0)
	{
		return false;
	}
	// bitten down toward where it sits on its stick: smaller, and drawn in toward the anchor (the stick itself stays)
	const float K = FMath::Lerp(0.28f, 1.f, FMath::Clamp(Left, 0.f, 1.f));
	for (int32 I = 0; I < Edible.Num(); ++I)
	{
		if (USceneComponent* C = Edible[I])
		{
			const FTransform& B = EdibleBase[I];
			C->SetRelativeLocation(EatAnchor + (B.GetLocation() - EatAnchor) * K);
			C->SetRelativeScale3D(B.GetScale3D() * K);
		}
	}
	return true;
}

bool ALyudGoodsItem::SetLevel(float Level)
{
	if (!Liquid)
	{
		return false;
	}
	// shorter from the top, its bottom where it was; the last of it a film at the bottom (the holder hides the rest)
	const float K = FMath::Lerp(0.1f, 1.f, FMath::Clamp(Level, 0.f, 1.f));
	const FVector Scale = LiquidBase.GetScale3D();
	const float HalfH = (float)Scale.Z * 50.f;
	Liquid->SetRelativeLocation(LiquidBase.GetLocation() - FVector(0.f, 0.f, HalfH * (1.f - K)));
	Liquid->SetRelativeScale3D(FVector(Scale.X, Scale.Y, Scale.Z * K));
	return true;
}

FReachItem ALyudGoodsItem::MakeReachItem() const
{
	FReachItem R;
	R.Actor = const_cast<ALyudGoodsItem*>(this);
	if (bGrip)
	{
		// a handle: the hand goes for it, not for the middle of the whole (a balloon's string loop, a candy apple's stick)
		R.Center = GetActorTransform().TransformPosition(GripCenter);
		R.Axis = GetActorTransform().TransformVectorNoScale(GripAxis);
		R.Front = GetActorForwardVector();
		R.Radius = FMath::Max(GripRadius, 0.6f);
		R.HalfLength = GripHalf;
		R.MouthDistance = GripHalf + R.Radius;
		return R;
	}
	R.Center = GetActorLocation();
	R.Axis = GetActorUpVector();
	R.Front = GetActorForwardVector();
	const float Rad = bThin ? FMath::Max(1.5f, Half.X * 2.f + 1.5f) : FMath::Clamp(FMath::Min(Half.X, Half.Y), 1.5f, 5.f);
	R.Radius = Rad;
	R.HalfLength = FMath::Max(0.f, FMath::Min(Half.Z, 7.f) - Rad);
	R.MouthDistance = R.HalfLength + Rad;
	return R;
}

void ALyudGoodsItem::LieDown(const FVector& Pos, const FVector& Along)
{
	SetActorLocationAndRotation(Pos, FRotationMatrix::MakeFromZX(Along.GetSafeNormal(), FVector::UpVector).Rotator());
}

// dev/test: the goods' look up close (a packet's label) without a shop
static TWeakObjectPtr<ALyudGoodsItem> GShownGoods;
static FAutoConsoleCommandWithWorldAndArgs GGoodsShowCmd(TEXT("lyud.Goods.Show"),
	TEXT("lyud.Goods.Show <item> [cm] | off: an item's goods 30 cm (or cm) in front of the view, its front toward it."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (GShownGoods.IsValid())
		{
			GShownGoods->Destroy();
		}
		const APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		if (!World || !PC || !PC->PlayerCameraManager || Args.Num() < 1 || Args[0] == TEXT("off"))
		{
			return;
		}
		const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ALyudGoodsItem* Goods = World->SpawnActor<ALyudGoodsItem>(Eye + Look * (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 30.f), FRotator(0.f, (-Look).Rotation().Yaw, 0.f), P);
		if (Goods)
		{
			Goods->Init(FName(*Args[0]));
			GShownGoods = Goods;
		}
	}));

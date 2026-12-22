#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

/** Settings shared by code-built components. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudPrimitive
{
	/** A small part that moves every frame and nothing touches (kites, windsock tails, rods, boat parts): no collision,
	 *  no overlaps, no navigation, and out of the Lumen scene and distance fields (the perf checklist). */
	inline void MovingNoLumen(UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetMobility(EComponentMobility::Movable);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetCanEverAffectNavigation(false);
	}

	/** A movable static mesh component of Owner's, attached to Parent and registered (its mesh set by the caller). */
	inline UStaticMeshComponent* MakeMovableMesh(AActor* Owner, const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Owner, Name);
		C->SetupAttachment(Parent);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		return C;
	}

	/** The engine's BasicShapeMaterial, loaded on the first call and rooted (a static: without the root it would hang on
	 *  only through the instances made from it, and dangle after a world reload if none had been made yet). A TObjectPtr,
	 *  not a raw pointer: its store is a GC barrier, so a load that finds the material already in memory during an
	 *  incremental reachability pass marks it reachable (docs/perfhunt/hitches_1222.md "Incremental GC audit"). */
	inline UMaterialInterface* BasicShapeMaterial()
	{
		static TObjectPtr<UMaterialInterface> Basic = nullptr;
		if (!Basic)
		{
			Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (Basic)
			{
				Basic->AddToRoot();
			}
		}
		return Basic;
	}

	/** Shared colours: one rooted material instance of the engine's BasicShapeMaterial per colour, for everything that asks
	 *  (never freed: a handful). Null if the engine material can't be loaded. Game thread. */
	inline UMaterialInstanceDynamic* BasicPaint(const FLinearColor& Tint)
	{
		static TMap<FLinearColor, UMaterialInstanceDynamic*> Cache;
		if (UMaterialInstanceDynamic** Found = Cache.Find(Tint))
		{
			return *Found;
		}
		UMaterialInterface* Basic = BasicShapeMaterial();
		if (!Basic)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Basic, GetTransientPackage());
		M->SetVectorParameterValue(TEXT("Color"), Tint);
		M->AddToRoot();
		Cache.Add(Tint, M);
		return M;
	}
}

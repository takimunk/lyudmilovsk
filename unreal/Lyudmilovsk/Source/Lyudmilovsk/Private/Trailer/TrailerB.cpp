// Trailer unit B (town, cable cars, the Yellow Arrow, the sun): trailer-only console commands, off until typed.
//
//   lyud.Trailer.B.ArrowName <0|1> [ru|en|ja] [z cm] [w cm] [h cm] [roll] [flipU] [flipV] [png dir]
//       1: a name board «ЖЁЛТАЯ СТРЕЛА» / YELLOW ARROW / 黄色い矢 on both sides of every car of every train, under the
//       windows between the doors (navy plate, cream letters: arrow_<lang>.png made by the trailer's
//       shots/B4_arrow_sea/lettering/make_plates.py). 0 takes them off. Defaults: z 150 (centre over the rail head),
//       w 360, h 40, roll -90; flipU/flipV 1 mirror the picture if it reads backwards/upside down.
//
// The game is unchanged: nothing here runs unless the command is typed.

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "Railway/LyudTrain.h"
#include "RenderUtils.h"
#include "TextureResource.h"

namespace
{
	TArray<TWeakObjectPtr<UStaticMeshComponent>> GPlates;
	TMap<FString, TWeakObjectPtr<UTexture2D>> GPlateTex;

	/** A transient sRGB texture with a full mip chain (so the board does not shimmer from afar). */
	UTexture2D* LoadPlate(const FString& Path)
	{
		if (TWeakObjectPtr<UTexture2D>* Found = GPlateTex.Find(Path))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		FImage Src;
		if (!FImageUtils::LoadImage(*Path, Src))
		{
			UE_LOG(LogTemp, Warning, TEXT("TRAILERB plate: cannot read %s"), *Path);
			return nullptr;
		}
		FImage Img;
		Src.CopyTo(Img, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		UTexture2D* T = UTexture2D::CreateTransient(Img.SizeX, Img.SizeY, PF_B8G8R8A8);
		if (!T)
		{
			return nullptr;
		}
		T->SRGB = true;
		T->Filter = TF_Trilinear;
		T->LODGroup = TEXTUREGROUP_World;
		FTexturePlatformData* PD = T->GetPlatformData();
		{
			uint8* D = static_cast<uint8*>(PD->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
			FMemory::Memcpy(D, Img.RawData.GetData(), FMath::Min<int64>(Img.RawData.Num(), PD->Mips[0].BulkData.GetBulkDataSize()));
			PD->Mips[0].BulkData.Unlock();
		}
		FImage Cur = Img;
		int32 W = Img.SizeX, H = Img.SizeY;
		while (W > 1 || H > 1)
		{
			W = FMath::Max(1, W / 2);
			H = FMath::Max(1, H / 2);
			FImage Next;
			Cur.ResizeTo(Next, W, H, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			FTexture2DMipMap* Mip = new FTexture2DMipMap(W, H, 1);
			PD->Mips.Add(Mip);
			Mip->BulkData.Lock(LOCK_READ_WRITE);
			void* D = Mip->BulkData.Realloc(Next.RawData.Num());
			FMemory::Memcpy(D, Next.RawData.GetData(), Next.RawData.Num());
			Mip->BulkData.Unlock();
			Cur = MoveTemp(Next);
		}
		T->AddToRoot();   // transient, kept for the session (a few MB at most)
		T->UpdateResource();
		GPlateTex.Add(Path, T);
		UE_LOG(LogTemp, Display, TEXT("TRAILERB plate texture %s %dx%d, %d mips"), *Path, Img.SizeX, Img.SizeY, PD->Mips.Num());
		return T;
	}

	void ClearPlates()
	{
		for (TWeakObjectPtr<UStaticMeshComponent>& P : GPlates)
		{
			if (P.IsValid())
			{
				P->DestroyComponent();
			}
		}
		GPlates.Reset();
	}

	FAutoConsoleCommandWithWorldAndArgs GTrailerBArrowName(TEXT("lyud.Trailer.B.ArrowName"),
		TEXT("lyud.Trailer.B.ArrowName <0|1> [ru|en|ja] [z cm] [w cm] [h cm] [roll] [flipU] [flipV] [png dir]: trailer-only name boards on the train's car sides."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ClearPlates();
			if (!World || Args.Num() < 1 || FCString::Atoi(*Args[0]) == 0)
			{
				UE_LOG(LogTemp, Display, TEXT("TRAILERB name boards off"));
				return;
			}
			auto Num = [&Args](int32 I, double Def) { return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : Def; };
			const FString Lang = Args.IsValidIndex(1) ? Args[1].ToLower() : FString(TEXT("ru"));
			const double Z = Num(2, 150.0), Wd = Num(3, 360.0), Ht = Num(4, 40.0), Roll = Num(5, -90.0);
			const double FlipU = Num(6, 0) != 0 ? -1.0 : 1.0, FlipV = Num(7, 0) != 0 ? -1.0 : 1.0;
			const FString Dir = Args.IsValidIndex(8) ? Args[8]
				: FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("HOME")), TEXT("projects/lyudmilovsk-wt/trailer/shots/B4_arrow_sea/lettering"));
			UTexture2D* Tex = LoadPlate(FPaths::Combine(Dir, FString::Printf(TEXT("arrow_%s.png"), *Lang)));
			UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
			UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Transport/Materials/M_TR_Surface.M_TR_Surface"), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Tex || !Plane || !Master)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILERB name boards: missing texture/plane/material"));
				return;
			}
			int32 Made = 0;
			for (TActorIterator<ALyudTrain> It(World); It; ++It)
			{
				ALyudTrain* Train = *It;
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Master, Train);
				M->SetTextureParameterValue(TEXT("BaseTex"), Tex);
				M->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
				M->SetScalarParameterValue(TEXT("Tile"), 1.f);
				M->SetScalarParameterValue(TEXT("Metallic"), 0.f);
				M->SetScalarParameterValue(TEXT("RoughMul"), 0.6f);
				TArray<USceneComponent*> Comps;
				Train->GetComponents<USceneComponent>(Comps);
				for (USceneComponent* Car : Comps)
				{
					const FString N = Car->GetName();
					if (!N.StartsWith(TEXT("Car")) || N.Len() > 4 || Car->GetAttachParent() != Train->GetRootComponent())
					{
						continue;
					}
					for (int32 Side = -1; Side <= 1; Side += 2)
					{
						UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(Train);
						P->SetMobility(EComponentMobility::Movable);
						P->SetStaticMesh(Plane);
						P->SetMaterial(0, M);
						P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						P->SetCastShadow(false);
						P->LightingChannels.bChannel0 = true;
						P->LightingChannels.bChannel1 = true;
						P->bAffectDynamicIndirectLighting = false;
						P->bAffectDistanceFieldLighting = false;
						P->SetupAttachment(Car);
						P->RegisterComponent();
						// the +1 side's board faces +Y; the -1 side's is the same board turned round the car's vertical
						const FRotator R(0.0, Side > 0 ? 0.0 : 180.0, Roll);
						const FVector At(0.0, Side * (140.0 + 1.2), Z);
						P->SetRelativeLocationAndRotation(At, R);
						P->SetRelativeScale3D(FVector(FlipU * Wd / 100.0, FlipV * Ht / 100.0, 1.0));
						GPlates.Add(P);
						Made++;
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILERB name boards: %d (%s, z %.0f, %.0fx%.0f cm, roll %.0f)"), Made, *Lang, Z, Wd, Ht, Roll);
		}));
}

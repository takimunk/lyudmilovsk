// Trailer unit A (the computer club «Атон»): console commands that dress the club's endless corridor for the camera.
// Everything here is off until a lyud.Trailer.Club.* command is typed; the game itself is unchanged.
//
//   lyud.Trailer.Club.Populate <count|all|0> [seed] [chunks]   seats people at the empty desks, nearest the hall first
//                              (stations from blender/export/scene01_layout.json, repeated every chunk_length toward -Y
//                              like the level's far copies; chunks = how many 90 m chunks, default 5); 0 = all gone.
//                              Bodies: the club's and residents' SK_Human_Skeleton models, never the same one within a
//                              dozen desks; the game's own seated-person anim instance (ULyudBodyAnimInstance: computer
//                              loops by device, blinking, looking about, gamepads in hand).
//   lyud.Trailer.Club.Screens <0|1> [seed]   every switched-off screen in the corridor shows a live picture that fits
//                              its machine (zx, 16-bit, racing, modern game, chat, feed, video, spreadsheet); 0 = back.
//   lyud.Trailer.Club.Lights <0|1> [radius m]   warm practicals and screen glows at the stations near the camera
//                              (a pool that follows the view, faded at the edge); tune with the cvars below.
//   lyud.Trailer.Club.Haze <extinction|-1> [emissive r g b] [albedo]   the corridor's fog volume; -1 = the level's own.
//   lyud.Trailer.Club.Hero <0|1> [browse|keys|idle|gamepad|plain] [dx dy dyaw]   the hero's body (SK_Hero) seated at
//                              his own PC for an outside view (the player pawn stays as it is: hide it with the ghost).
//   lyud.Trailer.Club.Aton <app> [app ...] | close <app> [...]   opens/closes programs on the hero's ATON desktop
//                              (terminal notes browser mail calculator chess weather adventure computer trash about).
//   lyud.Trailer.Club.Anim <radius m>   people farther than this from the camera hold their pose (0 = all animate).
//   lyud.Trailer.Club.Info     logs what is set.

#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "AtonComputer.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/PointLight.h"
#include "Engine/RectLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "People/LyudBodyAnim.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const FName TagClub(TEXT("TrailerClub"));

	// ---- the corridor's stations ---------------------------------------------------------------------------------
	struct FClubStation
	{
		int32 Index = 0;      // 0..55 within a chunk
		int32 Chunk = 0;      // 0 = the real one, 1..4 the far copies
		FString Kind;
		FVector Chair = FVector::ZeroVector;
		FVector Desk = FVector::ZeroVector;
		float Yaw = 0.f;      // the sitter's facing (0 = +X, toward the desk)
	};

	TArray<FClubStation> GStations;   // every chunk
	TSet<int32> GVisitorSeats;    // stations of the real chunk where the level's own people sit (the clerk's 9 too)
	FVector GHeroChair(47.5, -1685.0, 0.0);
	double GChunkLength = 9000.0;
	int32 GChunks = 5;

	bool LoadClubLayout()
	{
		if (GStations.Num() > 0)
		{
			return true;
		}
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../../blender/export/scene01_layout.json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogTemp, Warning, TEXT("TRAILER club: no layout at %s"), *Path);
			return false;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("TRAILER club: layout does not parse"));
			return false;
		}
		auto Vec = [](const TArray<TSharedPtr<FJsonValue>>& A)
		{
			return A.Num() >= 3 ? FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) : FVector::ZeroVector;
		};
		Root->TryGetNumberField(TEXT("chunk_length"), GChunkLength);
		const TSharedPtr<FJsonObject>* Hero = nullptr;
		if (Root->TryGetObjectField(TEXT("hero"), Hero))
		{
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			if ((*Hero)->TryGetArrayField(TEXT("chair"), C))
			{
				GHeroChair = Vec(*C);
			}
		}
		GVisitorSeats.Add(9);
		const TArray<TSharedPtr<FJsonValue>>* Visitors = nullptr;
		if (Root->TryGetArrayField(TEXT("visitors"), Visitors))
		{
			for (const TSharedPtr<FJsonValue>& V : *Visitors)
			{
				if (V->AsObject().IsValid())
				{
					GVisitorSeats.Add((int32)V->AsObject()->GetNumberField(TEXT("index")));
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root->TryGetArrayField(TEXT("stations"), List))
		{
			return false;
		}
		TArray<FClubStation> Base;
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid())
			{
				continue;
			}
			FClubStation S;
			S.Index = (int32)O->GetNumberField(TEXT("index"));
			S.Kind = O->GetStringField(TEXT("kind"));
			S.Chair = Vec(O->GetArrayField(TEXT("chair")));
			S.Desk = Vec(O->GetArrayField(TEXT("desk")));
			S.Yaw = (float)O->GetNumberField(TEXT("sitter_yaw"));
			Base.Add(S);
		}
		for (int32 C = 0; C < GChunks; ++C)
		{
			for (FClubStation S : Base)
			{
				S.Chunk = C;
				S.Chair.Y -= GChunkLength * C;
				S.Desk.Y -= GChunkLength * C;
				GStations.Add(S);
			}
		}
		// nearest the hall first
		GStations.Sort([](const FClubStation& A, const FClubStation& B) { return A.Chair.Y > B.Chair.Y; });
		UE_LOG(LogTemp, Display, TEXT("TRAILER club: %d stations (%d per chunk)"), GStations.Num(), Base.Num());
		return true;
	}

	/** The station whose desk is nearest along the corridor to y (the corridor is straight along Y). */
	const FClubStation* StationAtY(double Y)
	{
		const FClubStation* Best = nullptr;
		double BestD = 1e9;
		for (const FClubStation& S : GStations)
		{
			const double D = FMath::Abs(S.Desk.Y - Y);
			if (D < BestD)
			{
				BestD = D;
				Best = &S;
			}
		}
		return BestD < 120.0 ? Best : nullptr;
	}

	FVector ViewLocation(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			return PC->PlayerCameraManager->GetCameraLocation();
		}
		return FVector::ZeroVector;
	}

	FVector ViewForward(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			return PC->PlayerCameraManager->GetCameraRotation().Vector();
		}
		return FVector(0, -1, 0);
	}

	// ---- people ----------------------------------------------------------------------------------------------------
	// the club's regulars and the residents (one model each); not Nao, the owner, the clerk or Zoomer (the hero's own
	// look): those are someone in particular
	const TCHAR* const BodyNames[] = {
		TEXT("Guy_a"), TEXT("Girl_a"), TEXT("Guy_b"), TEXT("Girl_b"), TEXT("Kid_boy"), TEXT("Kid_girl"), TEXT("Streamer"),
		TEXT("Crowd_11"), TEXT("Crowd_12"), TEXT("Crowd_13"), TEXT("Belov_misha"), TEXT("Frolova_masha"),
		TEXT("Guseva_valentina"), TEXT("Hayashi_rina"), TEXT("Kimura_dasha"), TEXT("Korneev_ivan"), TEXT("Korneeva_nina"),
		TEXT("Lange_pyotr"), TEXT("Li_vika"), TEXT("Nishimura_aya"), TEXT("Orlova_tanya"), TEXT("Sato_kei"),
		TEXT("Sato_mila"), TEXT("Sato_yuki"), TEXT("Sorokin_oleg"), TEXT("Valiev_rustam"), TEXT("Zhukova_lena"),
		TEXT("Zotov_lev"), TEXT("Zotova_galina") };

	TArray<TObjectPtr<USkeletalMesh>> GBodies;
	TArray<FString> GBodyNames;
	TArray<TWeakObjectPtr<ASkeletalMeshActor>> GPeople;
	TWeakObjectPtr<ASkeletalMeshActor> GHero;
	float GAnimRadius = 40.f;   // m
	TWeakObjectPtr<UWorld> GWorld;

	void LoadBodies()
	{
		if (GBodies.Num() > 0)
		{
			return;
		}
		for (const TCHAR* Name : BodyNames)
		{
			const FString Path = FString::Printf(TEXT("/Game/Characters/Humans/%s/SK_%s.SK_%s"), Name, Name, Name);
			USkeletalMesh* M = LoadObject<USkeletalMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (M && M->GetSkeleton() && M->GetSkeleton()->GetName() == TEXT("SK_Human_Skeleton"))
			{
				// kept for the session: a cached raw pointer would dangle once nobody wears the body and GC runs
				M->AddToRoot();
				GBodies.Add(M);
				GBodyNames.Add(Name);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER club: body %s missing or not on SK_Human_Skeleton"), Name);
			}
		}
	}

	/** A seated clip whose name gives the game's computer style (ULyudBodyAnimInstance::StyleOfClip). */
	UAnimSequence* SeatClip(const FString& Style)
	{
		const TCHAR* Owner = TEXT("Guy_a");
		if (Style == TEXT("LeanBack"))
		{
			Owner = TEXT("Guy_b");
		}
		else if (Style == TEXT("ChinRest"))
		{
			Owner = TEXT("Kid_girl");
		}
		const FString Path = FString::Printf(TEXT("/Game/Characters/Humans/%s/Anims/A_%s_Sit_%s.A_%s_Sit_%s"), Owner, Owner, *Style, Owner, *Style);
		return LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	FString StyleFor(const FString& Kind, FRandomStream& R)
	{
		const float U = R.FRand();
		if (Kind == TEXT("sega") || Kind == TEXT("ps2") || Kind == TEXT("modern"))
		{
			return U < 0.85f ? TEXT("Gamepad") : TEXT("LeanBack");
		}
		if (Kind == TEXT("gaming") || Kind == TEXT("zx"))
		{
			return U < 0.75f ? TEXT("KeyboardMouse") : (U < 0.9f ? TEXT("Browse") : TEXT("LeanBack"));
		}
		if (Kind == TEXT("laptop") || Kind == TEXT("vr"))
		{
			return U < 0.5f ? TEXT("Browse") : (U < 0.8f ? TEXT("LeanBack") : TEXT("ChinRest"));
		}
		// beige, spreadsheet, imac, mac
		return U < 0.45f ? TEXT("KeyboardMouse") : (U < 0.8f ? TEXT("Browse") : (U < 0.92f ? TEXT("ChinRest") : TEXT("LeanBack")));
	}

	/** The game's own seated person: the clip's name picks the computer loops, faces blink and look about. */
	void MakeSeated(ASkeletalMeshActor* A, USkeletalMesh* Body, UAnimSequence* Clip, bool bGameAnim)
	{
		USkeletalMeshComponent* Mesh = A->GetSkeletalMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetSkeletalMeshAsset(Body);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		Mesh->bEnableUpdateRateOptimizations = true;
		Mesh->AnimationData.AnimToPlay = Clip;
		Mesh->AnimationData.bSavedLooping = true;
		Mesh->AnimationData.bSavedPlaying = true;
		Mesh->AnimationData.SavedPlayRate = 1.f;
		Mesh->AnimationData.SavedPosition = 0.f;
		if (bGameAnim)
		{
			Mesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			Mesh->SetAnimInstanceClass(ULyudBodyAnimInstance::StaticClass());
		}
		else
		{
			Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
			Mesh->PlayAnimation(Clip, true);
		}
	}

	bool Occupied(UWorld* World, const FVector& Chair)
	{
		for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It)
		{
			if (!It->ActorHasTag(TagClub) && FVector::Dist2D(It->GetActorLocation(), Chair) < 70.0)
			{
				return true;
			}
		}
		return false;
	}

	void Unpopulate()
	{
		for (const TWeakObjectPtr<ASkeletalMeshActor>& P : GPeople)
		{
			if (P.IsValid())
			{
				P->Destroy();
			}
		}
		GPeople.Reset();
	}

	// ---- screens ---------------------------------------------------------------------------------------------------
	struct FSwapped
	{
		TWeakObjectPtr<UPrimitiveComponent> Comp;
		int32 Slot = 0;
		TWeakObjectPtr<UMaterialInterface> Old;
	};
	TArray<FSwapped> GSwapped;

	// ---- little games drawn on the Macs' screens (a 1-bit Pong on the compact Mac, a colour Breakout on the iMac) ----
	struct FScreenGame
	{
		TWeakObjectPtr<UTexture2D> Tex;
		bool bColour = false;
		TArray<FColor> Pixels;
	};
	TArray<FScreenGame> GGames;
	FTSTicker::FDelegateHandle GGameTick;
	TWeakObjectPtr<UWorld> GGameWorld;
	constexpr int32 GameW = 128, GameH = 96;

	UTexture2D* GameTexture(bool bColour)
	{
		for (const FScreenGame& G : GGames)
		{
			if (G.bColour == bColour && G.Tex.IsValid())
			{
				return G.Tex.Get();
			}
		}
		UTexture2D* T = UTexture2D::CreateTransient(GameW, GameH, PF_B8G8R8A8);
		if (!T)
		{
			return nullptr;
		}
		T->Filter = TF_Nearest;
		T->SRGB = true;
		T->AddToRoot();
		T->UpdateResource();
		FScreenGame G;
		G.Tex = T;
		G.bColour = bColour;
		G.Pixels.SetNumZeroed(GameW * GameH);
		GGames.Add(MoveTemp(G));
		return T;
	}

	void DrawGame(FScreenGame& G, double Time)
	{
		TArray<FColor>& P = G.Pixels;
		auto Rect = [&P](int32 X0, int32 Y0, int32 W, int32 H, FColor C)
		{
			for (int32 Y = FMath::Max(0, Y0); Y < FMath::Min(GameH, Y0 + H); ++Y)
			{
				for (int32 X = FMath::Max(0, X0); X < FMath::Min(GameW, X0 + W); ++X)
				{
					P[Y * GameW + X] = C;
				}
			}
		};
		// a bouncing ball: a triangle wave on each axis
		auto Tri = [](double T, double Period) { const double F = FMath::Fmod(T / Period, 1.0); return F < 0.5 ? F * 2.0 : 2.0 - F * 2.0; };
		if (!G.bColour)
		{
			const FColor Ink(0, 0, 0), Paper(235, 235, 225);
			Rect(0, 0, GameW, GameH, Paper);
			for (int32 Y = 2; Y < GameH; Y += 8)
			{
				Rect(GameW / 2 - 1, Y, 2, 4, Ink);
			}
			const int32 BX = 8 + (int32)(Tri(Time, 2.4) * (GameW - 20));
			const int32 BY = 6 + (int32)(Tri(Time, 1.7) * (GameH - 16));
			Rect(BX, BY, 4, 4, Ink);
			const int32 LY = FMath::Clamp(BY - 8 + (int32)(4 * FMath::Sin(Time * 1.3)), 2, GameH - 22);
			const int32 RY = FMath::Clamp(BY - 10 + (int32)(6 * FMath::Sin(Time * 0.9 + 1.0)), 2, GameH - 22);
			Rect(4, LY, 3, 20, Ink);
			Rect(GameW - 7, RY, 3, 20, Ink);
			// scores as blocks
			const int32 A = ((int32)(Time / 9.0)) % 5, B = ((int32)(Time / 7.0 + 2)) % 5;
			for (int32 I = 0; I <= A; ++I) Rect(GameW / 2 - 14 - I * 5, 4, 3, 6, Ink);
			for (int32 I = 0; I <= B; ++I) Rect(GameW / 2 + 11 + I * 5, 4, 3, 6, Ink);
		}
		else
		{
			Rect(0, 0, GameW, GameH, FColor(14, 18, 70));
			static const FColor Row[6] = { FColor(240, 70, 70), FColor(250, 150, 40), FColor(250, 225, 60), FColor(80, 210, 90), FColor(60, 170, 250), FColor(190, 90, 240) };
			const int32 BX = 6 + (int32)(Tri(Time, 2.0) * (GameW - 16));
			const int32 BY = 34 + (int32)(Tri(Time, 1.4) * (GameH - 46));
			const int32 Gone = ((int32)(Time * 3.0)) % 60;   // bricks knocked out as time goes on
			for (int32 R = 0; R < 6; ++R)
			{
				for (int32 C = 0; C < 10; ++C)
				{
					const int32 K = R * 10 + C;
					if (((K * 37) % 60) < Gone && R > 1)
					{
						continue;
					}
					Rect(4 + C * 12, 8 + R * 5, 11, 4, Row[R]);
				}
			}
			Rect(BX, BY, 4, 4, FColor(255, 255, 255));
			Rect(FMath::Clamp(BX - 10, 2, GameW - 26), GameH - 6, 24, 3, FColor(230, 230, 240));
		}
		if (UTexture2D* T = G.Tex.Get())
		{
			uint8* Copy = new uint8[GameW * GameH * 4];
			FMemory::Memcpy(Copy, P.GetData(), GameW * GameH * 4);
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, GameW, GameH);
			T->UpdateTextureRegions(0, 1, Region, GameW * 4, 4, Copy, [](uint8* Data, const FUpdateTextureRegion2D* R) { delete[] Data; delete R; });
		}
	}

	void GamesTick()
	{
		if (GGameTick.IsValid())
		{
			return;
		}
		GGameTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			UWorld* W = GGameWorld.Get();
			const double T = W ? W->GetTimeSeconds() : FPlatformTime::Seconds();
			for (FScreenGame& G : GGames)
			{
				DrawGame(G, T);
			}
			return true;
		}));
	}

	void GamesOff()
	{
		if (GGameTick.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(GGameTick);
			GGameTick.Reset();
		}
	}

	UMaterialInterface* Mat(const TCHAR* Name)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Scene01/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	TArray<const TCHAR*> ScreensFor(const FString& Kind)
	{
		if (Kind == TEXT("zx")) return { TEXT("M_LiveScreen_zx") };
		if (Kind == TEXT("sega")) return { TEXT("M_LiveScreen_platformer"), TEXT("M_Screen_16bit") };
		if (Kind == TEXT("ps2")) return { TEXT("M_LiveScreen_racing"), TEXT("M_LiveScreen_platformer") };
		if (Kind == TEXT("modern")) return { TEXT("M_LiveScreen_modern_game"), TEXT("M_LiveScreen_racing") };
		if (Kind == TEXT("gaming")) return { TEXT("M_LiveScreen_modern_game"), TEXT("M_Screen_modern_game"), TEXT("M_LiveScreen_racing") };
		if (Kind == TEXT("spreadsheet")) return { TEXT("M_Screen_spreadsheet") };
		if (Kind == TEXT("imac")) return { TEXT("M_LiveScreen_chat"), TEXT("M_LiveScreen_feed"), TEXT("M_LiveScreen_video") };
		if (Kind == TEXT("mac")) return { TEXT("M_LiveScreen_chat") };
		if (Kind == TEXT("beige")) return { TEXT("M_LiveScreen_feed"), TEXT("M_LiveScreen_chat"), TEXT("M_Screen_spreadsheet"), TEXT("M_LiveScreen_video") };
		if (Kind == TEXT("laptop") || Kind == TEXT("vr")) return { TEXT("M_LiveScreen_video"), TEXT("M_LiveScreen_feed"), TEXT("M_LiveScreen_chat") };
		return { TEXT("M_LiveScreen_feed") };
	}

	void ScreensOff()
	{
		for (const FSwapped& S : GSwapped)
		{
			if (S.Comp.IsValid())
			{
				S.Comp->SetMaterial(S.Slot, S.Old.Get());
			}
		}
		GSwapped.Reset();
		GamesOff();
	}

	int32 ScreensOn(UWorld* World, int32 Seed)
	{
		ScreensOff();
		FRandomStream R(Seed);
		TMap<FString, UMaterialInterface*> Cache;
		int32 N = 0;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			UStaticMeshComponent* C = *It;
			if (C->GetWorld() != World || !C->IsRegistered())
			{
				continue;
			}
			const FVector At = C->Bounds.Origin;
			// the desks stand against the +X wall; the hall is at y > 0
			if (At.X < 60.0 || At.Y > -60.0 || At.Z < 40.0 || At.Z > 220.0)
			{
				continue;
			}
			if (FMath::Abs(At.Y - GHeroChair.Y) < 60.0)
			{
				continue;   // the hero's own machine (the ATON desktop is drawn there)
			}
			for (int32 Slot = 0; Slot < C->GetNumMaterials(); ++Slot)
			{
				UMaterialInterface* M = C->GetMaterial(Slot);
				if (!M)
				{
					continue;
				}
				const FClubStation* S = StationAtY(At.Y);
				// the Macs of the first chunk already show live text pages: games go over those too
				const UMaterial* Base = M->GetMaterial();
				const bool bMacPage = S && (S->Kind == TEXT("mac") || S->Kind == TEXT("imac"))
					&& (M->GetName().StartsWith(TEXT("M_LiveScreen_")) || (Base && Base->GetName().StartsWith(TEXT("M_LiveScreen_"))));
				if (S && (S->Kind == TEXT("mac") || S->Kind == TEXT("imac")))
				{
					UE_LOG(LogTemp, Display, TEXT("TRAILER club: %s station %d.%d slot %d material %s (base %s)%s"), *S->Kind, S->Chunk, S->Index, Slot,
						*M->GetName(), Base ? *Base->GetName() : TEXT("-"), bMacPage || M->GetName() == TEXT("Screen_Off") ? TEXT(" -> game") : TEXT(""));
				}
				if (M->GetName() != TEXT("Screen_Off") && !bMacPage)
				{
					continue;
				}
				if (S && (S->Kind == TEXT("mac") || S->Kind == TEXT("imac")))
				{
					// the engine's widget screen material (unlit, the picture in its SlateUI texture), as ATON's own screens
					static const TCHAR* FilmPath = TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque");
					UMaterialInterface* Film = LoadObject<UMaterialInterface>(nullptr, FilmPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
					if (!Film)
					{
						UE_LOG(LogTemp, Warning, TEXT("TRAILER club: no %s, the Macs keep their pages"), FilmPath);
					}
					UTexture2D* Tex = Film ? GameTexture(S->Kind == TEXT("imac")) : nullptr;
					if (Tex)
					{
						UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Film, C);
						MID->SetTextureParameterValue(TEXT("SlateUI"), Tex);
						GSwapped.Add({ C, Slot, M });
						C->SetMaterial(Slot, MID);
						GGameWorld = World;
						GamesTick();
						N++;
						continue;
					}
				}
				const TArray<const TCHAR*> Options = ScreensFor(S ? S->Kind : FString());
				// the same machine's screens agree (a gaming PC's two monitors), different machines vary
				FRandomStream Pick(Seed * 7919 + (S ? S->Index * 31 + S->Chunk * 1009 : R.RandHelper(1000)));
				const TCHAR* Name = Options[Pick.RandHelper(Options.Num())];
				UMaterialInterface*& New = Cache.FindOrAdd(Name);
				if (!New)
				{
					New = Mat(Name);
				}
				if (!New)
				{
					continue;
				}
				GSwapped.Add({ C, Slot, M });
				C->SetMaterial(Slot, New);
				N++;
			}
		}
		return N;
	}

	// ---- lights ----------------------------------------------------------------------------------------------------
	TAutoConsoleVariable<float> CVarScreenCd(TEXT("lyud.Trailer.Club.ScreenCd"), 2.0f, TEXT("Screen glow intensity (cd) at the stations near the camera."));
	TAutoConsoleVariable<float> CVarWarmCd(TEXT("lyud.Trailer.Club.WarmCd"), 6.0f, TEXT("Warm practical intensity (cd) at the stations near the camera."));
	TAutoConsoleVariable<float> CVarWarmX(TEXT("lyud.Trailer.Club.WarmX"), 70.0f, TEXT("Warm practical x (cm; desks at ~130, chairs at ~47)."));
	TAutoConsoleVariable<float> CVarWarmZ(TEXT("lyud.Trailer.Club.WarmZ"), 215.0f, TEXT("Warm practical height (cm)."));
	TAutoConsoleVariable<float> CVarWarmRange(TEXT("lyud.Trailer.Club.WarmRange"), 330.0f, TEXT("Warm practical attenuation radius (cm)."));
	TAutoConsoleVariable<int32> CVarWarmEvery(TEXT("lyud.Trailer.Club.WarmEvery"), 2, TEXT("A warm practical at every Nth station."));
	TAutoConsoleVariable<float> CVarWarmFrom(TEXT("lyud.Trailer.Club.WarmFrom"), -2300.0f, TEXT("Warm practicals only at stations with y below this (the lit part has its own lights)."));
	TAutoConsoleVariable<float> CVarScreenFrom(TEXT("lyud.Trailer.Club.ScreenFrom"), -2300.0f, TEXT("Screen glows only at stations with y below this."));

	struct FLightPool
	{
		bool bOn = false;
		float Radius = 30.f;   // m
		TArray<TWeakObjectPtr<ARectLight>> Screens;
		TArray<TWeakObjectPtr<APointLight>> Warm;
		TMap<int32, int32> ScreenOf;   // station key -> pool slot
		TMap<int32, int32> WarmOf;
	} GLights;

	FTSTicker::FDelegateHandle GTick;

	int32 ClubKeyOf(const FClubStation& S) { return S.Chunk * 1000 + S.Index; }

	FLinearColor GlowColour(const FString& Kind)
	{
		// the game's screen glows (import_scene01.py GLOW), warmed halfway: no cold light in the club
		FLinearColor C(0.8f, 0.85f, 1.f);
		if (Kind == TEXT("gaming")) C = FLinearColor(0.55f, 0.6f, 1.f);
		else if (Kind == TEXT("sega")) C = FLinearColor(0.9f, 0.7f, 0.6f);
		else if (Kind == TEXT("modern") || Kind == TEXT("ps2")) C = FLinearColor(0.6f, 0.7f, 1.f);
		else if (Kind == TEXT("imac")) C = FLinearColor(0.7f, 0.9f, 1.f);
		else if (Kind == TEXT("mac")) C = FLinearColor(0.9f, 0.9f, 0.85f);
		return FMath::Lerp(C, FLinearColor(1.f, 0.78f, 0.55f), 0.5f);
	}

	template <class T>
	T* PoolSlot(UWorld* World, TArray<TWeakObjectPtr<T>>& Pool, int32 I)
	{
		while (Pool.Num() <= I)
		{
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* L = World->SpawnActor<T>(FVector(0, 0, -100000), FRotator::ZeroRotator, P);
			if (!L)
			{
				return nullptr;
			}
			L->Tags.Add(TagClub);
			L->GetRootComponent()->SetMobility(EComponentMobility::Movable);
			ULocalLightComponent* C = Cast<ULocalLightComponent>(L->GetLightComponent());
			C->SetCastShadows(false);
			C->SetIntensityUnits(ELightUnits::Candelas);
			C->SetIntensity(0.f);
			C->SetVisibility(false);
			Pool.Add(L);
		}
		return Pool[I].Get();
	}

	void LightsOff()
	{
		for (const TWeakObjectPtr<ARectLight>& L : GLights.Screens)
		{
			if (L.IsValid())
			{
				L->Destroy();
			}
		}
		for (const TWeakObjectPtr<APointLight>& L : GLights.Warm)
		{
			if (L.IsValid())
			{
				L->Destroy();
			}
		}
		GLights.Screens.Reset();
		GLights.Warm.Reset();
		GLights.ScreenOf.Reset();
		GLights.WarmOf.Reset();
		GLights.bOn = false;
	}

	/** Gives each station near the camera (in front of it, or just behind) a pooled light; a light keeps its station while
	 * the station stays in range, and fades out toward the edge, so nothing pops. */
	void UpdateLights(UWorld* World)
	{
		const FVector Eye = ViewLocation(World);
		const FVector Fwd = ViewForward(World);
		const double R = GLights.Radius * 100.0;
		const float ScreenCd = CVarScreenCd.GetValueOnGameThread();
		const float WarmCd = CVarWarmCd.GetValueOnGameThread();
		const int32 Every = FMath::Max(1, CVarWarmEvery.GetValueOnGameThread());
		const float WarmFrom = CVarWarmFrom.GetValueOnGameThread(), ScreenFrom = CVarScreenFrom.GetValueOnGameThread();

		TSet<int32> WantScreen, WantWarm;
		TMap<int32, const FClubStation*> ByKey;
		for (const FClubStation& S : GStations)
		{
			const FVector To = S.Desk - Eye;
			const double D = To.Size();
			if (D > R || (FVector::DotProduct(To, Fwd) < -300.0 && D > 400.0))
			{
				continue;
			}
			ByKey.Add(ClubKeyOf(S), &S);
			if (S.Desk.Y < ScreenFrom)
			{
				WantScreen.Add(ClubKeyOf(S));
			}
			if (S.Desk.Y < WarmFrom && (S.Index + S.Chunk) % Every == 0)
			{
				WantWarm.Add(ClubKeyOf(S));
			}
		}
		auto Fade = [R](double D) { return (float)FMath::Clamp((R - D) / (R * 0.3), 0.0, 1.0); };

		auto Assign = [&](auto& Pool, TMap<int32, int32>& Of, const TSet<int32>& Want, auto&& Place)
		{
			// free the slots whose station left
			TArray<int32> Free;
			for (auto It = Of.CreateIterator(); It; ++It)
			{
				if (!Want.Contains(It.Key()))
				{
					Free.Add(It.Value());
					It.RemoveCurrent();
				}
			}
			TSet<int32> Used;
			for (const TPair<int32, int32>& P : Of)
			{
				Used.Add(P.Value);
			}
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				if (!Used.Contains(I) && !Free.Contains(I))
				{
					Free.Add(I);
				}
			}
			int32 Next = Pool.Num();   // new slots past the pool's end (PoolSlot makes them below)
			for (int32 K : Want)
			{
				if (!Of.Contains(K))
				{
					const int32 Slot = Free.Num() > 0 ? Free.Pop() : Next++;
					Of.Add(K, Slot);
				}
			}
			TSet<int32> Lit;
			for (const TPair<int32, int32>& P : Of)
			{
				auto* L = PoolSlot(World, Pool, P.Value);
				if (L)
				{
					Place(L, *ByKey[P.Key]);
					Lit.Add(P.Value);
				}
			}
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				if (!Lit.Contains(I) && Pool[I].IsValid())
				{
					Pool[I]->GetLightComponent()->SetVisibility(false);
				}
			}
		};

		Assign(GLights.Screens, GLights.ScreenOf, WantScreen, [&](ARectLight* L, const FClubStation& S)
		{
			URectLightComponent* C = Cast<URectLightComponent>(L->GetLightComponent());
			L->SetActorLocationAndRotation(S.Desk + FVector(-28, 0, 32), FRotator(0, 180, 0));
			C->SetLightColor(GlowColour(S.Kind));
			C->SetIntensity(ScreenCd * Fade((S.Desk - Eye).Size()));
			C->SetAttenuationRadius(320.f);
			C->SetSourceWidth(40.f);
			C->SetSourceHeight(30.f);
			C->SetVisibility(true);
		});
		const float WX = CVarWarmX.GetValueOnGameThread(), WZ = CVarWarmZ.GetValueOnGameThread(), WR = CVarWarmRange.GetValueOnGameThread();
		Assign(GLights.Warm, GLights.WarmOf, WantWarm, [&](APointLight* L, const FClubStation& S)
		{
			UPointLightComponent* C = Cast<UPointLightComponent>(L->GetLightComponent());
			L->SetActorLocation(FVector(WX, S.Desk.Y, WZ));
			C->SetLightColor(FLinearColor(1.f, 0.62f, 0.33f));
			C->SetIntensity(WarmCd * Fade((S.Desk - Eye).Size()));
			C->SetAttenuationRadius(WR);
			C->SetSourceRadius(8.f);
			C->SetSoftSourceRadius(30.f);
			C->SetVisibility(true);
		});
	}

	void UpdateAnim(UWorld* World)
	{
		const FVector Eye = ViewLocation(World);
		const double R = GAnimRadius * 100.0;
		auto One = [&](ASkeletalMeshActor* A)
		{
			USkeletalMeshComponent* M = A->GetSkeletalMeshComponent();
			const bool bFar = R > 0.0 && FVector::Dist(A->GetActorLocation(), Eye) > R;
			if (M->bNoSkeletonUpdate != bFar)
			{
				M->bNoSkeletonUpdate = bFar;
			}
		};
		for (const TWeakObjectPtr<ASkeletalMeshActor>& P : GPeople)
		{
			if (P.IsValid())
			{
				One(P.Get());
			}
		}
	}

	void EnsureTick()
	{
		if (GTick.IsValid())
		{
			return;
		}
		GTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			UWorld* World = GWorld.Get();
			if (!World)
			{
				return true;
			}
			if (GLights.bOn)
			{
				UpdateLights(World);
			}
			if (GPeople.Num() > 0)
			{
				UpdateAnim(World);
			}
			return true;
		}));
	}

	// ---- haze ------------------------------------------------------------------------------------------------------
	struct FHazeSaved
	{
		bool bSaved = false;
		TWeakObjectPtr<ULocalFogVolumeComponent> Comp;
		float Extinction = 0.f;
		FLinearColor Emissive = FLinearColor::Black;
		FLinearColor Albedo = FLinearColor::Black;
	} GHaze;

	ULocalFogVolumeComponent* CorridorFog(UWorld* World)
	{
		ULocalFogVolumeComponent* Best = nullptr;
		for (TObjectIterator<ULocalFogVolumeComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && (!Best || It->GetComponentScale().Y > Best->GetComponentScale().Y))
			{
				Best = *It;
			}
		}
		return Best;
	}

	// ---- commands --------------------------------------------------------------------------------------------------
	FAutoConsoleCommandWithWorldAndArgs GPopulate(TEXT("lyud.Trailer.Club.Populate"),
		TEXT("lyud.Trailer.Club.Populate <count|all|0> [seed] [chunks]: people at the empty desks of the corridor, nearest the hall first; 0 = gone."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World)
			{
				return;
			}
			GWorld = World;
			Unpopulate();
			const int32 Count = Args.Num() < 1 || Args[0] == TEXT("all") ? 100000 : FCString::Atoi(*Args[0]);
			const int32 Seed = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1218;
			const int32 Chunks = Args.Num() > 2 ? FMath::Clamp(FCString::Atoi(*Args[2]), 1, 5) : 5;
			if (Count <= 0 || !LoadClubLayout())
			{
				UE_LOG(LogTemp, Display, TEXT("TRAILER club: corridor emptied"));
				return;
			}
			LoadBodies();
			if (GBodies.Num() == 0)
			{
				return;
			}
			FRandomStream R(Seed);
			TArray<int32> Recent;   // the last bodies placed: none of them again within a dozen desks
			const int32 Window = FMath::Min(12, GBodies.Num() - 1);
			TMap<FString, UAnimSequence*> Clips;
			int32 Made = 0;
			for (const FClubStation& S : GStations)
			{
				if (Made >= Count)
				{
					break;
				}
				if (S.Chunk >= Chunks || (S.Chunk == 0 && GVisitorSeats.Contains(S.Index)) || Occupied(World, S.Chair))
				{
					continue;
				}
				int32 B = R.RandHelper(GBodies.Num());
				for (int32 Try = 0; Try < 50 && Recent.Contains(B); ++Try)
				{
					B = R.RandHelper(GBodies.Num());
				}
				Recent.Add(B);
				while (Recent.Num() > Window)
				{
					Recent.RemoveAt(0);
				}
				const FString Style = StyleFor(S.Kind, R);
				UAnimSequence*& Clip = Clips.FindOrAdd(Style);
				if (!Clip)
				{
					Clip = SeatClip(Style);
				}
				if (!Clip)
				{
					continue;
				}
				FActorSpawnParameters P;
				P.ObjectFlags |= RF_Transient;
				P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				// a little off square: real people don't sit to the centimetre
				const FVector At = S.Chair + FVector(R.FRandRange(-4.f, 3.f), R.FRandRange(-5.f, 5.f), 0.f);
				const FRotator Rot(0.f, S.Yaw - 90.f + R.FRandRange(-6.f, 6.f), 0.f);
				ASkeletalMeshActor* A = World->SpawnActor<ASkeletalMeshActor>(At, Rot, P);
				if (!A)
				{
					continue;
				}
				A->Tags.Add(TagClub);
				MakeSeated(A, GBodies[B], Clip, true);
				GPeople.Add(A);
				Made++;
			}
			EnsureTick();
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: %d people seated (%d bodies, seed %d, %d chunks)"), Made, GBodies.Num(), Seed, Chunks);
		}));

	FAutoConsoleCommandWithWorldAndArgs GScreens(TEXT("lyud.Trailer.Club.Screens"),
		TEXT("lyud.Trailer.Club.Screens <0|1> [seed]: live pictures on every switched-off screen of the corridor (by machine); 0 = back."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World)
			{
				return;
			}
			const bool bOn = Args.Num() < 1 || FCString::Atoi(*Args[0]) != 0;
			if (!bOn)
			{
				ScreensOff();
				UE_LOG(LogTemp, Display, TEXT("TRAILER club: screens back"));
				return;
			}
			if (!LoadClubLayout())
			{
				return;
			}
			const int32 N = ScreensOn(World, Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1218);
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: %d screens on"), N);
		}));

	FAutoConsoleCommandWithWorldAndArgs GLightsCmd(TEXT("lyud.Trailer.Club.Lights"),
		TEXT("lyud.Trailer.Club.Lights <0|1> [radius m]: warm practicals and screen glows at the stations near the camera."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World)
			{
				return;
			}
			GWorld = World;
			const bool bOn = Args.Num() < 1 || FCString::Atoi(*Args[0]) != 0;
			LightsOff();
			if (bOn && LoadClubLayout())
			{
				GLights.bOn = true;
				GLights.Radius = Args.Num() > 1 ? FMath::Max(2.f, FCString::Atof(*Args[1])) : 30.f;
				EnsureTick();
				UpdateLights(World);
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: lights %s, radius %.0f m"), GLights.bOn ? TEXT("on") : TEXT("off"), GLights.Radius);
		}));

	FAutoConsoleCommandWithWorldAndArgs GAnimCmd(TEXT("lyud.Trailer.Club.Anim"),
		TEXT("lyud.Trailer.Club.Anim <radius m>: trailer people farther than this from the camera hold their pose (0 = all animate)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			GAnimRadius = Args.Num() > 0 ? FMath::Max(0.f, FCString::Atof(*Args[0])) : 40.f;
		}));

	FAutoConsoleCommandWithWorldAndArgs GHazeCmd(TEXT("lyud.Trailer.Club.Haze"),
		TEXT("lyud.Trailer.Club.Haze <extinction|-1> [emissive r g b] [albedo]: the corridor's fog volume; -1 = the level's own."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ULocalFogVolumeComponent* F = World ? CorridorFog(World) : nullptr;
			if (!F)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER club: no fog volume"));
				return;
			}
			if (!GHaze.bSaved || GHaze.Comp.Get() != F)
			{
				GHaze.bSaved = true;
				GHaze.Comp = F;
				GHaze.Extinction = F->RadialFogExtinction;
				GHaze.Emissive = F->FogEmissive;
				GHaze.Albedo = F->FogAlbedo;
			}
			const float Ext = Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.f;
			if (Ext < 0.f)
			{
				F->SetRadialFogExtinction(GHaze.Extinction);
				F->SetFogEmissive(GHaze.Emissive);
				F->SetFogAlbedo(GHaze.Albedo);
				UE_LOG(LogTemp, Display, TEXT("TRAILER club: haze back (%.2f)"), GHaze.Extinction);
				return;
			}
			F->SetRadialFogExtinction(Ext);
			if (Args.Num() > 3)
			{
				F->SetFogEmissive(FLinearColor(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3])));
			}
			if (Args.Num() > 4)
			{
				const float A = FMath::Clamp(FCString::Atof(*Args[4]), 0.f, 1.f);
				F->SetFogAlbedo(FLinearColor(A, A * 0.8f, A * 0.6f));
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: haze %.2f emissive %s (was %.2f)"), Ext, *F->FogEmissive.ToString(), GHaze.Extinction);
		}));

	FAutoConsoleCommandWithWorldAndArgs GHeroCmd(TEXT("lyud.Trailer.Club.Hero"),
		TEXT("lyud.Trailer.Club.Hero <0|1> [browse|keys|idle|gamepad|plain] [dx dy dyaw]: the hero's body seated at his PC (outside view)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (GHero.IsValid())
			{
				GHero->Destroy();
			}
			GHero.Reset();
			if (!World || Args.Num() < 1 || FCString::Atoi(*Args[0]) == 0)
			{
				return;
			}
			LoadClubLayout();
			USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Hero/SK_Hero.SK_Hero"));
			if (!Body)
			{
				UE_LOG(LogTemp, Warning, TEXT("TRAILER club: no SK_Hero"));
				return;
			}
			const FString Mode = Args.Num() > 1 ? Args[1].ToLower() : TEXT("browse");
			const TCHAR* Style = Mode == TEXT("keys") || Mode == TEXT("plain") ? TEXT("KeyboardMouse") : Mode == TEXT("idle") ? TEXT("Idle")
				: Mode == TEXT("gamepad") ? TEXT("Gamepad") : TEXT("Browse");
			const FString Path = FString::Printf(TEXT("/Game/Characters/Humans/Zoomer/Anims/A_Zoomer_Sit_%s.A_Zoomer_Sit_%s"), Style, Style);
			const bool bClipPath = Args.Num() > 1 && Args[1].StartsWith(TEXT("/"));
			UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, bClipPath ? *Args[1] : *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Clip)
			{
				Clip = SeatClip(Style);
			}
			if (!Clip)
			{
				return;
			}
			auto Num = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : 0.0; };
			FActorSpawnParameters P;
			P.ObjectFlags |= RF_Transient;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ASkeletalMeshActor* A = World->SpawnActor<ASkeletalMeshActor>(GHeroChair + FVector(Num(2), Num(3), 0), FRotator(0, -90.0 + Num(4), 0), P);
			if (!A)
			{
				return;
			}
			A->Tags.Add(TagClub);
			MakeSeated(A, Body, Clip, Mode != TEXT("plain") && !bClipPath);
			GHero = A;
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: hero seated (%s, %s)"), *Mode, *Clip->GetName());
		}));

	TArray<TWeakObjectPtr<UPrimitiveComponent>> GHidden;

	FAutoConsoleCommandWithWorldAndArgs GHideCmd(TEXT("lyud.Trailer.Club.Hide"),
		TEXT("lyud.Trailer.Club.Hide <x0 y0 z0 x1 y1 z1> [word ...] | off: hide static meshes whose bounds centre is in the box (only names with a word); logs what is there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() >= 1 && Args[0] == TEXT("off"))
			{
				for (const TWeakObjectPtr<UPrimitiveComponent>& C : GHidden)
				{
					if (C.IsValid())
					{
						C->SetVisibility(true);
					}
				}
				GHidden.Reset();
				return;
			}
			if (!World || Args.Num() < 6)
			{
				return;
			}
			const FBox Box(FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2])),
				FVector(FCString::Atod(*Args[3]), FCString::Atod(*Args[4]), FCString::Atod(*Args[5])));
			for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			{
				UStaticMeshComponent* C = *It;
				if (C->GetWorld() != World || !C->IsRegistered() || !C->IsVisible() || !Box.IsInside(C->Bounds.Origin))
				{
					continue;
				}
				const FString Name = FString::Printf(TEXT("%s %s %s"), C->GetStaticMesh() ? *C->GetStaticMesh()->GetName() : TEXT("-"),
					C->GetOwner() ? *C->GetOwner()->GetName() : TEXT("-"), *C->GetName());
				bool bHit = Args.Num() == 6;
				for (int32 I = 6; I < Args.Num(); ++I)
				{
					bHit |= Name.Contains(Args[I]);
				}
				UE_LOG(LogTemp, Display, TEXT("TRAILER club: near %s at %s%s"), *Name, *C->Bounds.Origin.ToString(), bHit ? TEXT("  HIDE") : TEXT(""));
				if (bHit)
				{
					C->SetVisibility(false);
					GHidden.Add(C);
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GAtonCmd(TEXT("lyud.Trailer.Club.Aton"),
		TEXT("lyud.Trailer.Club.Aton <app> [app ...] | close <app> [...]: programs on the hero's ATON desktop (the last one opened is in front)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 1)
			{
				return;
			}
			const bool bClose = Args[0] == TEXT("close");
			int32 N = 0;
			for (TActorIterator<AAtonComputer> It(World); It; ++It)
			{
				if (It->Profile != FName(TEXT("club")))
				{
					continue;
				}
				for (int32 I = bClose ? 1 : 0; I < Args.Num(); ++I)
				{
					if (bClose)
					{
						It->CloseApp(FName(*Args[I].ToLower()));
					}
					else
					{
						It->OpenApp(FName(*Args[I].ToLower()));
					}
				}
				N++;
			}
			UE_LOG(LogTemp, Display, TEXT("TRAILER club: aton %s on %d computer(s)"), *FString::Join(Args, TEXT(" ")), N);
		}));

	TMap<FName, TWeakObjectPtr<APointLight>> GLamps;

	FAutoConsoleCommandWithWorldAndArgs GLampCmd(TEXT("lyud.Trailer.Club.Lamp"),
		TEXT("lyud.Trailer.Club.Lamp <tag> <x y z cd> [r g b] [radius cm] [soft cm] | <tag|all> off: a warm unshadowed fill light (again = move)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (!World || Args.Num() < 2)
			{
				return;
			}
			const FName Tag(*Args[0]);
			if (Args[1] == TEXT("off"))
			{
				for (auto It = GLamps.CreateIterator(); It; ++It)
				{
					if (Args[0] == TEXT("all") || It.Key() == Tag)
					{
						if (It.Value().IsValid())
						{
							It.Value()->Destroy();
						}
						It.RemoveCurrent();
					}
				}
				return;
			}
			if (Args.Num() < 5)
			{
				return;
			}
			auto Num = [&Args](int32 I, double Def) { return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : Def; };
			APointLight* L = GLamps.FindRef(Tag).Get();
			if (!L)
			{
				FActorSpawnParameters P;
				P.ObjectFlags |= RF_Transient;
				P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				L = World->SpawnActor<APointLight>(FVector::ZeroVector, FRotator::ZeroRotator, P);
				if (!L)
				{
					return;
				}
				L->Tags.Add(TagClub);
				L->GetRootComponent()->SetMobility(EComponentMobility::Movable);
				GLamps.Add(Tag, L);
			}
			UPointLightComponent* C = Cast<UPointLightComponent>(L->GetLightComponent());
			L->SetActorLocation(FVector(Num(1, 0), Num(2, 0), Num(3, 0)));
			C->SetCastShadows(false);
			C->SetIntensityUnits(ELightUnits::Candelas);
			C->SetIntensity((float)Num(4, 5));
			C->SetLightColor(FLinearColor((float)Num(5, 1.0), (float)Num(6, 0.62), (float)Num(7, 0.33)));
			C->SetAttenuationRadius((float)Num(8, 300));
			C->SetSourceRadius(5.f);
			C->SetSoftSourceRadius((float)Num(9, 30));
			C->SetVisibility(true);
		}));

	FAutoConsoleCommandWithWorldAndArgs GInfoCmd(TEXT("lyud.Trailer.Club.Info"),
		TEXT("lyud.Trailer.Club.Info: what the club commands have set."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			int32 Live = 0;
			for (const TWeakObjectPtr<ASkeletalMeshActor>& P : GPeople)
			{
				Live += P.IsValid() ? 1 : 0;
			}
			int32 LitS = 0, LitW = 0;
			for (const auto& L : GLights.Screens) LitS += L.IsValid() && L->GetLightComponent()->IsVisible() ? 1 : 0;
			for (const auto& L : GLights.Warm) LitW += L.IsValid() && L->GetLightComponent()->IsVisible() ? 1 : 0;
			const FVector Eye = ViewLocation(World);
			UE_LOG(LogTemp, Display, TEXT("TRAILER club info: people %d, hero %d, screens swapped %d, lights %d (screen %d/%d, warm %d/%d), anim radius %.0f m, view %s"),
				Live, GHero.IsValid() ? 1 : 0, GSwapped.Num(), GLights.bOn ? 1 : 0, LitS, GLights.Screens.Num(), LitW, GLights.Warm.Num(), GAnimRadius, *Eye.ToString());
		}));
}

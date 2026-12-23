// The stations' furnishing (Dima, 2026-10-26: the interiors are bare): the hall's furniture from vestibules.json
// "furniture" (blender/transport/vestibules.py lays it out round the hall's wall; the meshes are
// blender/transport/furniture.py's SM_TR_Furn_*), live plants in its planters (AProceduralPlant, the vegetation rule),
// posters (design/transport/posters, /Game/Transport/Posters), lamps; posters and sconces up the tower's stair; the lift's
// new cab (ALyudStationLift::Setup). docs/transport.md "Furnishing".

#include "Transport/LyudCableway.h"
#include "LyudStationSides.h"
#include "Transport/LyudStationHall.h"
#include "Transport/LyudTransport.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Plants/ProceduralPlant.h"
#include "Audio/LyudSoundscape.h"
#include "LyudText.h"
#include "EngineUtils.h"
#include "TransportKit.h"
#include "../World/LyudDrawDistance.h"
#include "StationLife.h"
#include "CablewaySim.h"
#include "../Audio/SoundscapePlaces.h"

using namespace LyudTransportKit;

namespace
{
	const float PlanterTop = 50.f;          // furniture.py PLANTER_TOP

	FVector JsonVec(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		FVector V = FVector::ZeroVector;
		if (O->TryGetArrayField(Key, A))
		{
			for (int32 I = 0; I < A->Num() && I < 3; I++)
			{
				V[I] = (*A)[I]->AsNumber();
			}
		}
		return V;
	}
}

UMaterialInterface* ALyudCableway::PosterMat(int32 K)
{
	const FName Key(*FString::Printf(TEXT("poster_%d"), K));
	if (const TObjectPtr<UMaterialInterface>* Found = Mats.Find(Key))
	{
		return Found->Get();
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Transport/Materials/M_TR_Poster.M_TR_Poster"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const FString TexName = FString::Printf(TEXT("T_TR_Poster_%d"), K);
	UTexture* Tex = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Transport/Posters/%s.%s"), *TexName, *TexName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* Out = nullptr;
	if (Base && Tex)
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetTextureParameterValue(TEXT("Poster"), Tex);
		Out = M;
	}
	else
	{
		Out = Mat(TEXT("tx_enamel"));
	}
	Mats.Add(Key, Out);
	return Out;
}

UStaticMeshComponent* ALyudCableway::Furniture(const FString& Item, const FTransform& At, int32 Poster)
{
	UStaticMesh* M = LoadMesh(TEXT("SM_TR_Furn_") + Item);
	if (!M)
	{
		return nullptr;
	}
	const bool bCollide = Item != TEXT("Rug") && Item != TEXT("Poster") && Item != TEXT("Sconce");
	UStaticMeshComponent* C = Single(M, At, bCollide);
	// inside a station (the vestibule's planters and chairs, the posters and sconces up the tower's stair): like the
	// lobby's things (LobbyMesh) and the dressed halls, the interior draw distance (World/LyudDrawDistance.h: 40..80 m,
	// 16..32 m on Low) instead of being tested and drawn, with their shadows, from across the map
	LyudDraw::Apply(C, LyudDraw::InteriorCm(LyudDraw::RadiusCm(M, (float)At.GetScale3D().GetAbsMax())));
	const TArray<FName> Slots = C->GetMaterialSlotNames();
	for (int32 I = 0; I < Slots.Num(); I++)
	{
		if (Slots[I].ToString().StartsWith(TEXT("TR_Poster")))
		{
			C->SetMaterial(I, PosterMat(FMath::Max(0, Poster) % 6));
		}
	}
	return C;
}

void ALyudCableway::Lamp(const FVector& At, float Intensity, float Radius)
{
	UPointLightComponent* Lt = NewObject<UPointLightComponent>(this);
	Lt->SetupAttachment(RootComponent);
	Lt->RegisterComponent();
	Lt->SetWorldLocation(At);
	Lt->SetIntensity(Intensity);
	Lt->SetAttenuationRadius(Radius);
	Lt->SetLightColor(FLinearColor(1.f, 0.8f, 0.58f));
	Lt->SetCastShadows(false);
	AddInstanceComponent(Lt);
}

void ALyudCableway::Plant(const FVector& At, FName Species, int32 Seed, float Age)
{
	// a stable name: the save keys actors by it (the seed is the station's and the planter's number)
	FActorSpawnParameters PlantSP;
	PlantSP.Name = FName(*FString::Printf(TEXT("LyudStationPlant_%d"), Seed));
	PlantSP.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	PlantSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	PlantSP.bDeferConstruction = true;
	if (AProceduralPlant* P = GetWorld()->SpawnActor<AProceduralPlant>(AProceduralPlant::StaticClass(), FTransform(At), PlantSP))
	{
		P->Species = Species;
		P->Seed = Seed;
		P->AgeAtStart = Age;
		P->bDemoGrowth = false;
		P->bSnapToGround = false;
		P->Pot = EPlantPot::None;          // it grows in our planter
		P->FinishSpawning(FTransform(At));
	}
}

void ALyudCableway::FurnishVestibule(int32 S, const TSharedPtr<FJsonObject>& V, const FTransform& C)
{
	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (!V.IsValid() || !V->TryGetArrayField(TEXT("furniture"), Items))
	{
		return;
	}
	// the room's sound: a quiet hall (murmur, a clock), from a point under its ceiling
	if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
	{
		USceneComponent* Spot = NewObject<USceneComponent>(this);
		Spot->SetupAttachment(RootComponent);
		Spot->RegisterComponent();
		Spot->SetWorldLocation(C.TransformPosition(JsonVec(V->GetObjectField(TEXT("room")), TEXT("centre")) + FVector(0, 0, 220.f)));
		AddInstanceComponent(Spot);
		if (UAudioComponent* Loop = Sound->AttachLoop(TEXT("station_hall"), Spot, 0.5f, false, 0.f, 0.03f))
		{
			// kept, so UpdateHallSound plays it only near: all seven played for good wherever the player was
			if (HallLoops.Num() <= S)
			{
				HallLoops.SetNum(S + 1);
			}
			HallLoops[S] = Loop;
		}
	}
	int32 N = 0;
	// halls v3: the dressed hall (ALyudStationHall) replaces the planters, benches, lamps, posters and egg chairs; the
	// vending machine and the signature piece stay where they are
	const FString StyleName = V->HasField(TEXT("mesh")) ? V->GetStringField(TEXT("mesh")).RightChop(16).ToLower() : FString();
	const TSharedPtr<FJsonObject> Hall = ALyudStationHall::HasDressing(StyleName) ? ALyudStationHall::HallData(StyleName) : nullptr;
	for (const TSharedPtr<FJsonValue>& Iv : *Items)
	{
		const TSharedPtr<FJsonObject> O = Iv->AsObject();
		const FString Item = O->GetStringField(TEXT("item"));
		const FTransform Local(FRotator(0.f, O->GetNumberField(TEXT("yaw")), 0.f), JsonVec(O, TEXT("at")));
		const FTransform At = Local * C;
		if (LobbyItem(S, Item, O, At))
		{
			N++;
			continue;
		}
		if (Hall.IsValid())
		{
			continue;
		}
		if (Item == TEXT("EggPair"))
		{
			// two egg chairs turned a little toward each other with a tulip table between them, a rug under
			Furniture(TEXT("Rug"), FTransform(FVector(80.f, 0.f, 0.3f)) * At);
			Furniture(TEXT("EggChair"), FTransform(FRotator(0.f, 18.f, 0.f), FVector(0.f, -85.f, 0.f)) * At);
			Furniture(TEXT("EggChair"), FTransform(FRotator(0.f, -18.f, 0.f), FVector(0.f, 85.f, 0.f)) * At);
			Furniture(TEXT("Table"), FTransform(FVector(10.f, 0.f, 0.f)) * At);
		}
		else
		{
			Furniture(Item, At, O->HasField(TEXT("poster")) ? (int32)O->GetNumberField(TEXT("poster")) : 0);
		}
		if (Item == TEXT("Planter"))
		{
			FString Sp = TEXT("Monstera");
			O->TryGetStringField(TEXT("plant"), Sp);
			Plant(At.TransformPosition(FVector(0.f, 0.f, PlanterTop - 6.f)), FName(*Sp), 900 + S * 13 + N, 12.f);
		}
		else if (Item == TEXT("Lamp"))
		{
			Lamp(At.TransformPosition(FVector(0.f, 0.f, 175.f)), 1800.f, 600.f);
		}
		N++;
	}
	if (Hall.IsValid())
	{
		// the hall's planters with live plants (halls.json "planters"), then the hall itself: dressing, lamps, people
		const TArray<TSharedPtr<FJsonValue>>* Pl = nullptr;
		if (Hall->TryGetArrayField(TEXT("planters"), Pl))
		{
			for (const TSharedPtr<FJsonValue>& Pv : *Pl)
			{
				const TSharedPtr<FJsonObject> O = Pv->AsObject();
				const FTransform At = FTransform(FRotator(0.f, O->GetNumberField(TEXT("yaw")), 0.f), JsonVec(O, TEXT("at"))) * C;
				Furniture(TEXT("Planter"), At);
				FString Sp = TEXT("Monstera");
				O->TryGetStringField(TEXT("plant"), Sp);
				Plant(At.TransformPosition(FVector(0.f, 0.f, PlanterTop - 6.f)), FName(*Sp), 900 + S * 13 + N, 12.f);
				N++;
			}
		}
		FActorSpawnParameters HallSP;
		HallSP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		HallSP.ObjectFlags |= RF_Transient;
		if (ALyudStationHall* H = GetWorld()->SpawnActor<ALyudStationHall>(ALyudStationHall::StaticClass(), C, HallSP))
		{
			H->Setup(this, S, StyleName, C, Hall);
		}
	}
	LobbyCentre(S, V, C);
}

void ALyudCableway::DressCore(int32 S, const TSharedPtr<FJsonObject>& V)
{
	// up the stair, on the tower's wall beyond its outer rail: a poster on every flight's side, a sconce at every turn
	const FLyudBuiltStation& B = Built[S];
	if (B.Stops.Num() < 2)
	{
		return;
	}
	float WallR = LaneOut + 6.f;          // the core's own wall (no kit)
	bool bRound = false;
	const TSharedPtr<FJsonObject>* T = nullptr;
	if (V.IsValid() && V->TryGetObjectField(TEXT("tower"), T))
	{
		const TArray<TSharedPtr<FJsonValue>>* Cl = nullptr;
		if ((*T)->TryGetArrayField(TEXT("clear"), Cl) && Cl->Num())
		{
			const float Sq = (*Cl)[0]->AsNumber() * 0.5f;
			bRound = Sq > 300.f;
			WallR = bRound ? 372.f : Sq;     // towers.py: a 7.44 m circle, or the square
		}
	}
	const float Top = B.Stops.Last();
	int32 K = S * 3;
	for (float Z = 160.f; Z < Top - 100.f; Z += 450.f, K++)
	{
		const int32 Sd = K & 3;
		const FVector Out = LyudStationSides::SideOut(Sd);
		const FRotator Face(0.f, Sd * 90.f + 180.f, 0.f);
		const FVector P = Out * (WallR - 8.f) + FVector(0, 0, Z + 150.f);
		Furniture(TEXT("Poster"), FTransform(Face, P) * B.Core, K);
		const FVector Cn = LyudStationSides::CornerAt(Sd, (bRound ? WallR * 0.7071f : WallR) - 14.f, Z + 230.f);
		Furniture(TEXT("Sconce"), FTransform(FRotator(0.f, Sd * 90.f + 45.f + 180.f, 0.f), Cn) * B.Core);
		Lamp(B.Core.TransformPosition(LyudStationSides::CornerAt(Sd, (bRound ? WallR * 0.7071f : WallR) - 60.f, Z + 220.f)), 2600.f, 650.f);
	}
}

void ALyudCableway::UpdateHallSound(const FVector& Viewer, float DeltaTime)
{
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	if (!Sound)
	{
		return;
	}
	HallTimer.SetNum(Built.Num());
	CabinNear.SetNum(Built.Num());
	// the halls keep the station life's hours (open 5:45 .. a quarter past midnight): shut, a hall says nothing and its
	// room is only the building's hush (the murmur and the steps of its loop lower)
	const LyudTransport::FStationLife* Life = Transport ? Transport->GetLife() : nullptr;
	const float LifeH = Transport ? Transport->LifeHour() : 12.f;
	const bool bOpen = !Life || Life->IsOpen(LifeH);
	const float HallLevel = bOpen ? 1.f : 0.3f;
	const bool bOpenChanged = HallOpenShown != (bOpen ? 1 : 0);
	HallOpenShown = bOpen ? 1 : 0;
	// the rooms' loops have the near attenuation (full to 3 m, gone by ~83 m): started within 90 m, stopped past 100 m;
	// each start from somewhere else in the 20 s take, faded in (a hall reached from the platform does not begin on the
	// loop's first second every time)
	for (UAudioComponent* Loop : HallLoops)
	{
		if (!IsValid(Loop))
		{
			continue;
		}
		const double D2 = FVector::DistSquared(Viewer, Loop->GetComponentLocation());
		if (Loop->IsPlaying())
		{
			if (D2 > FMath::Square(10000.0))
			{
				Loop->Stop();
			}
			else if (bOpenChanged && Loop->GetPlayState() == EAudioComponentPlayState::Playing)
			{
				Loop->AdjustVolume(4.f, HallLevel);
			}
		}
		else if (D2 < FMath::Square(9000.0))
		{
			const float Len = Loop->GetSound() ? Loop->GetSound()->GetDuration() : 0.f;
			Loop->FadeIn(1.5f, HallLevel, FMath::FRandRange(0.f, Len > 1.f && Len < 600.f ? Len - 1.f : 18.f));
		}
	}
	UpdateWheelSound(Viewer, bOpen);
	// the announcements below were read synchronously the first time each was said (and again after a collection):
	// loaded in the background now and held, like the coughs (they are said again and again)
	// (again after a switch of language: WarmVoice loads the current language's voice; Language() hands out one interned
	// string per language, so its address tells a switch)
	// (the old language's are let go first, by its own paths: CoolVoice with the current language would let go of the new
	// ones, and the Russian fallback both hold is warmed again right after)
	if (HallVoicesLanguage != &LyudText::Language())
	{
		const FString* OldLanguage = HallVoicesLanguage;
		HallVoicesLanguage = &LyudText::Language();
		for (const TCHAR* Key : { TEXT("line.transport.hall_cabin.1"), TEXT("line.transport.hall_lift.1"), TEXT("line.transport.hall_welcome.1") })
		{
			if (OldLanguage)
			{
				LyudText::CoolVoice(this, Key, OldLanguage);
			}
			LyudText::WarmVoice(this, Key);
		}
	}
	// where the cabins are, once a frame (not once per station). The transport subsystem spawned every cabin and keeps
	// them in a list, so they are read from it: an actor iterator gathered all the world's cabins into a fresh array
	// first, every frame.
	TArray<FVector, TInlineAllocator<32>> CabinAt;
	if (Transport)
	{
		for (const ALyudCabin* A : Transport->GetCabinActors())
		{
			if (IsValid(A))
			{
				CabinAt.Add(A->GetActorLocation());
			}
		}
	}
	// the words of an announcement come in as its chime rings out, not on top of it
	if (HallVoiceIn >= 0.f)
	{
		HallVoiceIn -= DeltaTime;
		if (HallVoiceIn < 0.f)
		{
			static const TCHAR* const Keys[] = { TEXT("line.transport.hall_cabin.1"), TEXT("line.transport.hall_lift.1"), TEXT("line.transport.hall_welcome.1") };
			Sound->PlayVoiceAt(LyudText::LoadVoice(Keys[FMath::Clamp(HallVoiceKey, 0, 2)]), HallVoiceAt, HallVoiceKey == 0 ? 0.85f : 0.8f);
		}
	}
	// the place the viewer is in (docs/sound.md "Indoors"): a hall's terrazzo and its ring, the platform under its crown;
	// the whole station a passage for the music (what played outside goes on to the cabin). Aboard, the cabin says.
	int32 InHall = -1, AtStation = -1;
	for (int32 S = 0; S < Built.Num(); S++)
	{
		if (!Built[S].Room.Equals(FTransform::Identity) && FVector::Dist2D(Viewer, Built[S].Room.GetLocation()) < 900.f
			&& FMath::Abs(Viewer.Z - Built[S].Room.GetLocation().Z) < 450.f)
		{
			InHall = S;
		}
		if (StationCentres.IsValidIndex(S) && FVector::Dist2D(Viewer, StationCentres[S]) < 2500.f)
		{
			AtStation = S;
		}
	}
	const bool bAboard = Transport && Transport->PlayerCabin() >= 0;
	Sound->SetPlace(this, bAboard ? 0 : (InHall >= 0 ? 2 : (AtStation >= 0 ? 2 : 0)), InHall >= 0 ? 2 : 3, InHall >= 0 ? 0.4f : 0.f);
	Sound->SetPassage(this, !bAboard && (InHall >= 0 || (AtStation >= 0 && Sound->GetOutdoors() < 0.5f)));
	const float Routine = LyudAudio::Places::HallAnnounceEvery(LifeH, bOpen, Life ? Life->OpenHour : 5.75f, Life ? Life->CloseHour : 24.25f);
	for (int32 S = 0; S < Built.Num(); S++)
	{
		const FLyudBuiltStation& B = Built[S];
		if (B.Room.Equals(FTransform::Identity))
		{
			continue;
		}
		const FVector Room = B.Room.GetLocation();
		const bool bIn = S == InHall;
		// a cabin comes in: within 90 m of the station and getting nearer (once until it has gone again)
		bool bNear = false;
		for (const FVector& At : CabinAt)
		{
			bNear |= FVector::Dist(At, StationCentres[S]) < 9000.f;
		}
		const bool bComing = bNear && !CabinNear[S];
		CabinNear[S] = bNear;
		HallTimer[S] -= DeltaTime;
		if (!bIn)
		{
			HallTimer[S] = FMath::Min(HallTimer[S], 25.f);
			continue;
		}
		const FVector Speaker = Room + FVector(0, 0, 150.f);
		if (!bOpen || HallVoiceIn >= 0.f)
		{
			// a shut hall says nothing; one announcement at a time
			HallTimer[S] = FMath::Max(HallTimer[S], 20.f);
			continue;
		}
		if (bComing)
		{
			Sound->PlayEffect(TEXT("station_chime"), Speaker, 0.6f);
			HallVoiceIn = LyudAudio::Places::ChimeToVoiceS;
			HallVoiceKey = 0;
			HallVoiceAt = Speaker;
			HallTimer[S] = FMath::Max(HallTimer[S], 40.f);
		}
		else if (HallTimer[S] <= 0.f && Routine > 0.f)
		{
			Sound->PlayEffect(TEXT("station_chime"), Speaker, 0.5f);
			HallVoiceIn = LyudAudio::Places::ChimeToVoiceS;
			HallVoiceKey = HallLine++ % 2 ? 1 : 2;
			HallVoiceAt = Speaker;
			HallTimer[S] = Routine;
		}
	}
}

void ALyudCableway::UpdateWheelSound(const FVector& Viewer, bool bRunning)
{
	// the end stations' turn wheels: a slow drone and a gear's tick under the crown while the line runs (station_wheel),
	// one loop at the nearest wheel within 45 m, let go past 60 m or when the line stops for the night
	ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this);
	const LyudTransport::FNetwork* Net = Transport ? Transport->GetNet() : nullptr;
	if (!Sound || !Net)
	{
		return;
	}
	if (!bWheelsFound)
	{
		bWheelsFound = true;
		for (const LyudTransport::FStation& St : Net->Stations)
		{
			for (const LyudTransport::FStationGeo& G : St.Geo)
			{
				if (G.bValid && G.bWheel)
				{
					WheelSpots.Add(W(G.Wheel.X, G.Wheel.Y, G.Wheel.Z));
				}
			}
		}
	}
	int32 Nearest = -1;
	double Best = FMath::Square(4500.0);
	for (int32 K = 0; K < WheelSpots.Num(); K++)
	{
		const double D2 = FVector::DistSquared(Viewer, WheelSpots[K]);
		if (D2 < Best)
		{
			Best = D2;
			Nearest = K;
		}
	}
	const bool bFar = WheelLoopAt < 0 || !WheelSpots.IsValidIndex(WheelLoopAt) || FVector::DistSquared(Viewer, WheelSpots[WheelLoopAt]) > FMath::Square(6000.0);
	if (WheelLoop && (!bRunning || bFar))
	{
		ULyudSoundscapeSubsystem::ReleaseLoop(WheelLoop, 3.f);
		WheelLoop = nullptr;
		WheelLoopAt = -1;
	}
	if (!WheelLoop && bRunning && Nearest >= 0)
	{
		if (!WheelSpot)
		{
			WheelSpot = NewObject<USceneComponent>(this);
			WheelSpot->SetupAttachment(RootComponent);
			WheelSpot->RegisterComponent();
		}
		WheelSpot->SetWorldLocation(WheelSpots[Nearest]);
		// spinning up over a few seconds as it is reached (heard from the platform's end and the deck below the wheel)
		WheelLoop = Sound->AttachLoop(TEXT("station_wheel"), WheelSpot, 0.45f, false, 3.f);
		WheelLoopAt = WheelLoop ? Nearest : -1;
	}
}

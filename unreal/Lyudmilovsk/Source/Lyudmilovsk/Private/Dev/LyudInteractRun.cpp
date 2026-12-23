// lyud.Run.Interact: the Mac's hand lists as one automatic engine run (docs/interact_run.md). The hero is teleported from
// thing to thing, uses each with the same key the player presses (through the player controller), and the run checks the
// hand (UHeroReachComponent's owners), the sound (Dev/LyudSoundLog.h), the state (a console line's log, the pocket, the
// stamps, the quests) and the saved result (save, load, read back); one screenshot and one log line per item:
//   InteractRun: <item> PASS|FAIL|SKIP|LOOK <reason>
// Nothing here runs or ticks unless the command does; not in Shipping builds.

#include "Dev/LyudDev.h"
#include "Dev/LyudSoundLog.h"

#if !UE_BUILD_SHIPPING

#include "City/LyudBenchSit.h"
#include "City/LyudCityThings.h"
#include "Components/CapsuleComponent.h"
#include "Containers/Ticker.h"
#include "Doors/LyudDoor.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "InputKeyEventArgs.h"
#include "Internationalization/Regex.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UI/LyudQuests.h"
#include "UnrealClient.h"

namespace LyudInteractRunImpl
{
	const TCHAR* const SaveSlotName = TEXT("InteractRun");

	struct FRunStep
	{
		enum class EKind : uint8 { Key, Cmd, Wait };
		EKind Kind = EKind::Wait;
		FString Text;
		float Seconds = 0.f;
		bool bSlate = false;
	};

	struct FRunCheck
	{
		FString Kind;
		FString What;
		FString Owner;
		TArray<FString> Ids;
		FString Cmd;
		FString Match;
		FString Stamp;
		FString Quest;
		FString Stage;
		TOptional<int32> Delta;
		TOptional<int32> Min;
		TOptional<int32> Max;
		TOptional<int32> Exactly;
		TOptional<int32> DeltaMin;
		TOptional<int32> DeltaMax;
		bool bNot = false;
		bool bBefore = false;
		bool bSaved = false;
		// while the item runs
		bool bMet = false;
		double MetAt = -1.0;
		FString Seen;
		double NextAsk = 0.0;
	};

	struct FRunItem
	{
		FString Id;
		int32 Pr = 0;
		FString Title;
		FString Skip;
		FString Weekday;
		FString Time;
		FString Weather;
		TOptional<int32> Money;
		TArray<TPair<FName, int32>> Give;
		TArray<FName> Take;
		FString Quest;
		FString Stage;
		TArray<FString> Setup;
		TArray<FString> Prep;
		FName Tp;
		bool bTpAt = false;
		bool bTpGround = false;
		FVector TpAt = FVector::ZeroVector;
		float TpYaw = 0.f;
		float Settle = 2.5f;
		FString AimThing;
		FString AimActor;
		FString AimDoor;
		bool bAimAt = false;
		FVector AimAt = FVector::ZeroVector;
		bool bLook = false;
		FVector2D Look = FVector2D::ZeroVector;
		TOptional<float> Pitch;
		float AimZ = 0.f;
		float Stand = 0.f;
		float Radius = 3000.f;
		FString Side;
		TArray<FRunStep> Act;
		TArray<FRunStep> After;
		TArray<FRunCheck> Checks;
		float Wait = 0.5f;
		float Timeout = 12.f;
		bool bSave = false;
		FString Shot;
	};

	enum class EPhase : uint8 { Begin, Settle, Aim, Face, Before, Act, Shot, Save, Load, Recheck, After, Next };

	struct FRun
	{
		FString Name;
		FString OutDir;
		TArray<FString> Setup;
		TArray<FRunItem> Items;
		bool bQuit = false;
		/** hand=: 0 the hand as the game leaves it, 1 empty before every item, 2 the feed bag in it before every item (a new
		 *  game starts with it while lyud.StartFeed is on): then a touch must also see the bag back in the hand after. */
		int32 HandMode = 0;
		double BagWaitFrom = -1.0;
		int32 Index = -1;
		int32 Passed = 0;
		int32 Failed = 0;
		int32 Skipped = 0;
		FTSTicker::FDelegateHandle Tick;
		// the item being run
		EPhase Phase = EPhase::Begin;
		double PhaseAt = 0.0;
		double ActAt = 0.0;
		uint32 SoundMark = 0;
		int32 MoneyBefore = 0;
		TMap<FName, int32> CountsBefore;
		TWeakObjectPtr<AActor> AimedActor;
		FString AimedThing;
		FVector Target = FVector::ZeroVector;
		bool bHasTarget = false;
		double NextFind = 0.0;
		bool bNotInView = false;
		int32 Step = 0;
		double StepUntil = 0.0;
		FKey HeldKey;
		bool bHeldSlate = false;
		double ReleaseAt = -1.0;
		bool bShotTaken = false;
		FString Reason;
		bool bFailNow = false;
		TArray<FString> HandSeen;
		TWeakObjectPtr<UWorld> LoadFrom;
	};
	TSharedPtr<FRun> GInteractRun;

	/** Captures what a console line logs (lyud.* queries print with UE_LOG), as well as what it writes to its Ar. */
	class FRunCapture : public FOutputDevice
	{
	public:
		using FOutputDevice::Serialize;
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			FScopeLock Guard(&Lock);
			Lines.Add(V);
		}
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
		TArray<FString> Lines;
		FCriticalSection Lock;
	};

	void RunLog(const FString& Line)
	{
		UE_LOG(LogTemp, Warning, TEXT("InteractRun: %s"), *Line);
	}

	UWorld* GameWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* W = Context.World();
			if (W && W->IsGameWorld() && W->GetFirstPlayerController() && W->GetFirstPlayerController()->GetPawn())
			{
				return W;
			}
		}
		return nullptr;
	}

	bool NameHas(const UObject* Obj, const FString& Part)
	{
		if (!Obj)
		{
			return false;
		}
		if (Part.IsEmpty())
		{
			return true;
		}
		return Obj->GetClass()->GetName().Contains(Part) || Obj->GetName().Contains(Part);
	}

	FString Fill(const FString& In, const FRun& R)
	{
		FString Out = In.Replace(TEXT("{thing}"), *R.AimedThing);
		if (const AActor* A = R.AimedActor.Get())
		{
			Out = Out.Replace(TEXT("{actor}"), *A->GetName());
		}
		return Out;
	}

	void Exec(UWorld* World, const FString& Cmd)
	{
		if (GEngine && World && !Cmd.IsEmpty())
		{
			RunLog(FString::Printf(TEXT("  cmd %s"), *Cmd));
			GEngine->Exec(World, *Cmd);
		}
	}

	/** The lines a console line logs while it runs. */
	TArray<FString> Ask(UWorld* World, const FString& Cmd)
	{
		FRunCapture Capture;
		if (GEngine && GLog && World)
		{
			GLog->AddOutputDevice(&Capture);
			GEngine->Exec(World, *Cmd, Capture);
			GLog->Flush();
			GLog->RemoveOutputDevice(&Capture);
		}
		FScopeLock Guard(&Capture.Lock);
		return Capture.Lines;
	}

	// ------------------------------------------------------------------ reading the list

	TOptional<int32> IntField(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		double V = 0.0;
		return O->TryGetNumberField(Field, V) ? TOptional<int32>(FMath::RoundToInt(V)) : TOptional<int32>();
	}

	TArray<FString> Strings(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		TArray<FString> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		FString One;
		if (O->TryGetArrayField(Field, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				FString S;
				if (V.IsValid() && V->TryGetString(S))
				{
					Out.Add(S);
				}
			}
		}
		else if (O->TryGetStringField(Field, One))
		{
			Out.Add(One);
		}
		return Out;
	}

	TArray<FRunStep> Steps(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		TArray<FRunStep> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Field, A))
		{
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& V : *A)
		{
			FRunStep S;
			FString Key;
			if (V.IsValid() && V->TryGetString(Key))
			{
				S.Kind = FRunStep::EKind::Key;
				S.Text = Key;
				Out.Add(S);
				continue;
			}
			const TSharedPtr<FJsonObject>* SO = nullptr;
			if (!V.IsValid() || !V->TryGetObject(SO))
			{
				continue;
			}
			double N = 0.0;
			FString Via;
			if ((*SO)->TryGetStringField(TEXT("key"), S.Text))
			{
				S.Kind = FRunStep::EKind::Key;
				S.Seconds = (*SO)->TryGetNumberField(TEXT("hold"), N) ? static_cast<float>(N) : 0.f;
				S.bSlate = (*SO)->TryGetStringField(TEXT("via"), Via) && Via == TEXT("slate");
			}
			else if ((*SO)->TryGetStringField(TEXT("cmd"), S.Text))
			{
				S.Kind = FRunStep::EKind::Cmd;
			}
			else if ((*SO)->TryGetNumberField(TEXT("wait"), N))
			{
				S.Kind = FRunStep::EKind::Wait;
				S.Seconds = static_cast<float>(N);
			}
			else
			{
				continue;
			}
			Out.Add(S);
		}
		return Out;
	}

	FRunCheck ReadCheck(const TSharedPtr<FJsonObject>& O)
	{
		FRunCheck C;
		O->TryGetStringField(TEXT("kind"), C.Kind);
		O->TryGetStringField(TEXT("what"), C.What);
		O->TryGetStringField(TEXT("owner"), C.Owner);
		O->TryGetStringField(TEXT("cmd"), C.Cmd);
		O->TryGetStringField(TEXT("match"), C.Match);
		O->TryGetStringField(TEXT("stamp"), C.Stamp);
		O->TryGetStringField(TEXT("quest"), C.Quest);
		O->TryGetStringField(TEXT("stage"), C.Stage);
		C.Ids = Strings(O, TEXT("id"));
		C.Delta = IntField(O, TEXT("delta"));
		C.Min = IntField(O, TEXT("min"));
		C.Max = IntField(O, TEXT("max"));
		C.Exactly = IntField(O, TEXT("count"));
		C.DeltaMin = IntField(O, TEXT("delta_min"));
		C.DeltaMax = IntField(O, TEXT("delta_max"));
		O->TryGetBoolField(TEXT("not"), C.bNot);
		O->TryGetBoolField(TEXT("saved"), C.bSaved);
		FString Phase;
		C.bBefore = O->TryGetStringField(TEXT("phase"), Phase) ? Phase == TEXT("before") : (C.Kind == TEXT("prompt") || C.Kind == TEXT("thing"));
		if (C.What.IsEmpty() && C.Kind == TEXT("hand"))
		{
			C.What = TEXT("any");
		}
		return C;
	}

	bool ReadList(const FString& Path, FRun& R, FString& OutError)
	{
		FString Full = Path;
		if (FPaths::IsRelative(Full))
		{
			Full = FPaths::ProjectContentDir() / Path;
		}
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Full))
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *Full);
			return false;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			OutError = FString::Printf(TEXT("%s does not parse"), *Full);
			return false;
		}
		if (!Root->TryGetStringField(TEXT("run"), R.Name))
		{
			R.Name = FPaths::GetBaseFilename(Full);
		}
		R.Setup = Strings(Root, TEXT("setup"));
		float DefTimeout = 12.f;
		float DefSettle = 2.5f;
		float DefWait = 0.5f;
		const TSharedPtr<FJsonObject>* Defaults = nullptr;
		if (Root->TryGetObjectField(TEXT("defaults"), Defaults))
		{
			double N = 0.0;
			DefTimeout = (*Defaults)->TryGetNumberField(TEXT("timeout"), N) ? static_cast<float>(N) : DefTimeout;
			DefSettle = (*Defaults)->TryGetNumberField(TEXT("settle"), N) ? static_cast<float>(N) : DefSettle;
			DefWait = (*Defaults)->TryGetNumberField(TEXT("wait"), N) ? static_cast<float>(N) : DefWait;
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Root->TryGetArrayField(TEXT("items"), List))
		{
			OutError = TEXT("no items");
			return false;
		}
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TSharedPtr<FJsonObject>* IO = nullptr;
			if (!V.IsValid() || !V->TryGetObject(IO))
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& O = *IO;
			FRunItem I;
			double N = 0.0;
			FString S;
			O->TryGetStringField(TEXT("id"), I.Id);
			I.Pr = IntField(O, TEXT("pr")).Get(0);
			O->TryGetStringField(TEXT("title"), I.Title);
			O->TryGetStringField(TEXT("skip"), I.Skip);
			O->TryGetStringField(TEXT("weekday"), I.Weekday);
			O->TryGetStringField(TEXT("time"), I.Time);
			O->TryGetStringField(TEXT("weather"), I.Weather);
			I.Money = IntField(O, TEXT("money"));
			const TSharedPtr<FJsonObject>* Give = nullptr;
			if (O->TryGetObjectField(TEXT("give"), Give))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& G : (*Give)->Values)
				{
					I.Give.Add({ FName(*G.Key), G.Value.IsValid() ? FMath::RoundToInt(G.Value->AsNumber()) : 1 });
				}
			}
			for (const FString& T : Strings(O, TEXT("take")))
			{
				I.Take.Add(FName(*T));
			}
			const TSharedPtr<FJsonObject>* Quest = nullptr;
			if (O->TryGetObjectField(TEXT("quest"), Quest))
			{
				(*Quest)->TryGetStringField(TEXT("id"), I.Quest);
				if (!(*Quest)->TryGetStringField(TEXT("stage"), I.Stage) && (*Quest)->TryGetNumberField(TEXT("stage"), N))
				{
					I.Stage = FString::FromInt(FMath::RoundToInt(N));
				}
			}
			I.Setup = Strings(O, TEXT("setup"));
			I.Prep = Strings(O, TEXT("prep"));
			if (O->TryGetStringField(TEXT("tp"), S))
			{
				I.Tp = FName(*S);
			}
			const TArray<TSharedPtr<FJsonValue>>* TpAt = nullptr;
			if (O->TryGetArrayField(TEXT("tp_at"), TpAt) && TpAt->Num() >= 2)
			{
				I.bTpAt = true;
				I.TpAt = FVector((*TpAt)[0]->AsNumber(), (*TpAt)[1]->AsNumber(), 0.0);
				I.bTpGround = TpAt->Num() < 3 || !(*TpAt)[2].IsValid() || (*TpAt)[2]->IsNull();
				if (!I.bTpGround)
				{
					I.TpAt.Z = (*TpAt)[2]->AsNumber();
				}
				I.TpYaw = TpAt->Num() >= 4 ? static_cast<float>((*TpAt)[3]->AsNumber()) : 0.f;
			}
			I.Settle = O->TryGetNumberField(TEXT("settle"), N) ? static_cast<float>(N) : DefSettle;
			const TSharedPtr<FJsonObject>* Aim = nullptr;
			if (O->TryGetObjectField(TEXT("aim"), Aim))
			{
				const TSharedPtr<FJsonObject>& A = *Aim;
				A->TryGetStringField(TEXT("thing"), I.AimThing);
				A->TryGetStringField(TEXT("actor"), I.AimActor);
				A->TryGetStringField(TEXT("door"), I.AimDoor);
				A->TryGetStringField(TEXT("side"), I.Side);
				const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
				if (A->TryGetArrayField(TEXT("at"), P) && P->Num() >= 3)
				{
					I.bAimAt = true;
					I.AimAt = FVector((*P)[0]->AsNumber(), (*P)[1]->AsNumber(), (*P)[2]->AsNumber());
				}
				if (A->TryGetArrayField(TEXT("look"), P) && P->Num() >= 2)
				{
					I.bLook = true;
					I.Look = FVector2D((*P)[0]->AsNumber(), (*P)[1]->AsNumber());
				}
				if (A->TryGetNumberField(TEXT("pitch"), N))
				{
					I.Pitch = static_cast<float>(N);
				}
				I.AimZ = A->TryGetNumberField(TEXT("z"), N) ? static_cast<float>(N) : 0.f;
				I.Stand = A->TryGetNumberField(TEXT("stand"), N) ? static_cast<float>(N) : 0.f;
				I.Radius = A->TryGetNumberField(TEXT("radius"), N) ? static_cast<float>(N) : 3000.f;
			}
			I.Act = Steps(O, TEXT("act"));
			I.After = Steps(O, TEXT("after"));
			const TArray<TSharedPtr<FJsonValue>>* Checks = nullptr;
			if (O->TryGetArrayField(TEXT("checks"), Checks))
			{
				for (const TSharedPtr<FJsonValue>& CV : *Checks)
				{
					const TSharedPtr<FJsonObject>* CO = nullptr;
					if (CV.IsValid() && CV->TryGetObject(CO))
					{
						I.Checks.Add(ReadCheck(*CO));
					}
				}
			}
			I.Wait = O->TryGetNumberField(TEXT("wait"), N) ? static_cast<float>(N) : DefWait;
			I.Timeout = O->TryGetNumberField(TEXT("timeout"), N) ? static_cast<float>(N) : DefTimeout;
			O->TryGetBoolField(TEXT("save"), I.bSave);
			if (!O->TryGetStringField(TEXT("shot"), I.Shot) && O->TryGetNumberField(TEXT("shot"), N))
			{
				I.Shot = FString::SanitizeFloat(N);
			}
			if (!I.Id.IsEmpty())
			{
				R.Items.Add(MoveTemp(I));
			}
		}
		return true;
	}

	// ------------------------------------------------------------------ the world side

	AHeroCharacter* HeroOf(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	}

	void SetClock(UWorld* World, const FString& HHMM)
	{
		FString H, M;
		UGameCalendar* Cal = World ? World->GetSubsystem<UGameCalendar>() : nullptr;
		if (Cal && HHMM.Split(TEXT(":"), &H, &M))
		{
			Cal->SetNow(Cal->Now().GetDate() + FTimespan(FCString::Atoi(*H), FCString::Atoi(*M), 0));
		}
	}

	void PressKey(UWorld* World, const FKey& Key, bool bDown, bool bSlate)
	{
		if (bSlate)
		{
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication& Slate = FSlateApplication::Get();
				const FKeyEvent Ev(Key, FModifierKeysState(), Slate.GetUserIndexForKeyboard(), false, 0, 0);
				if (bDown)
				{
					Slate.ProcessKeyDownEvent(Ev);
				}
				else
				{
					Slate.ProcessKeyUpEvent(Ev);
				}
			}
			return;
		}
		if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
		{
			PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
		}
	}

	/** The aim's target now (false: not there yet). */
	bool FindTarget(UWorld* World, FRun& R, const FRunItem& I)
	{
		if (I.bAimAt)
		{
			R.Target = I.AimAt;
			return true;
		}
		if (!I.AimThing.IsEmpty())
		{
			const ULyudCityThings* City = ULyudCityThings::Get(World);
			FVector At;
			if (City && City->FindThingLocation(I.AimThing, At))
			{
				R.Target = At + FVector(0.f, 0.f, I.AimZ);
				R.AimedThing = I.AimThing;
				return true;
			}
			return false;
		}
		if (!I.AimActor.IsEmpty())
		{
			const APawn* Pawn = World->GetFirstPlayerController()->GetPawn();
			const FVector From = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
			AActor* Best = nullptr;
			double BestD = FMath::Square(static_cast<double>(I.Radius));
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* A = *It;
				if (A == Pawn || !(A->GetClass()->GetName().Contains(I.AimActor) || A->GetName().Contains(I.AimActor)))
				{
					continue;
				}
				if (const ALyudDoorBase* Door = Cast<ALyudDoorBase>(A))
				{
					if ((I.AimDoor == TEXT("shut") && (!Door->IsFullyClosed() || Door->bLocked)) || (I.AimDoor == TEXT("open") && !Door->IsOpen()))
					{
						continue;
					}
				}
				const double D = FVector::DistSquared(A->GetActorLocation(), From);
				if (D < BestD)
				{
					BestD = D;
					Best = A;
				}
			}
			if (!Best)
			{
				return false;
			}
			R.AimedActor = Best;
			if (const ALyudDoorBase* Door = Cast<ALyudDoorBase>(Best))
			{
				R.Target = Door->GetPassageCenter() + FVector(0.f, 0.f, I.AimZ);
			}
			else
			{
				FVector Origin, Extent;
				Best->GetActorBounds(true, Origin, Extent);
				R.Target = Origin + FVector(0.f, 0.f, I.AimZ);
			}
			return true;
		}
		return false;
	}

	/** Moves the hero to I.Stand cm from the target (on his floor, or the doorway's), facing it. */
	void StandAt(UWorld* World, const FRun& R, const FRunItem& I)
	{
		const AHeroCharacter* Hero = HeroOf(World);
		if (!Hero || I.Stand <= 0.f)
		{
			return;
		}
		const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
		double FeetZ = Hero->GetActorLocation().Z - (Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 90.0);
		FVector Dir = (R.Target - Hero->GetActorLocation()).GetSafeNormal2D();
		const AActor* A = R.AimedActor.Get();
		if (const ALyudDoorBase* Door = Cast<ALyudDoorBase>(A))
		{
			FeetZ = Door->GetPassageCenter().Z;
			if (I.Side == TEXT("push"))
			{
				Dir = Door->GetPassageNormal();
			}
			else if (I.Side == TEXT("swing"))
			{
				Dir = -Door->GetPassageNormal();
			}
		}
		if (A && I.Side == TEXT("front"))
		{
			Dir = -A->GetActorForwardVector().GetSafeNormal2D();
		}
		else if (A && I.Side == TEXT("back"))
		{
			Dir = A->GetActorForwardVector().GetSafeNormal2D();
		}
		if (Dir.IsNearlyZero())
		{
			Dir = FVector::ForwardVector;
		}
		const FVector Feet(R.Target.X - Dir.X * I.Stand, R.Target.Y - Dir.Y * I.Stand, FeetZ);
		LyudDev::TeleportWorld(World, Feet, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X))), false);
	}

	void Face(UWorld* World, const FRun& R, const FRunItem& I)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		if (!PC)
		{
			return;
		}
		if (I.bLook)
		{
			PC->SetControlRotation(FRotator(static_cast<float>(I.Look.Y), static_cast<float>(I.Look.X), 0.f));
			return;
		}
		if (!R.bHasTarget)
		{
			if (I.Pitch.IsSet())
			{
				// no target: the way he looks, only the pitch (down at a bench's seat, up at a board)
				FRotator Keep = PC->GetControlRotation();
				Keep.Pitch = I.Pitch.GetValue();
				PC->SetControlRotation(Keep);
			}
			return;
		}
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye, View);
		FRotator To = (R.Target - Eye).Rotation();
		To.Roll = 0.f;
		PC->SetControlRotation(To);
	}

	// ------------------------------------------------------------------ checks

	bool SoundMatches(FName Played, const TArray<FString>& Ids)
	{
		const FString P = Played.ToString();
		for (const FString& Id : Ids)
		{
			if (P == Id)
			{
				return true;
			}
			// a sound asset by its name: S_<id>_NN
			const FString Prefix = FString(TEXT("S_")) + Id + TEXT("_");
			if (P.StartsWith(Prefix) && P.Len() > Prefix.Len() && FChar::IsDigit(P[Prefix.Len()]))
			{
				return true;
			}
		}
		return false;
	}

	void NoteHands(UHeroReachComponent* Reach, FRun& R)
	{
		if (!Reach)
		{
			return;
		}
		const UObject* Owners[] = { Reach->GetTouchOwner(), Reach->GetOverrideOwner(), Reach->GetHoldOwner(), Reach->GetLeftOwner() };
		const TCHAR* Kinds[] = { TEXT("touch"), TEXT("override"), TEXT("hold"), TEXT("left") };
		for (int32 K = 0; K < 4; ++K)
		{
			if (Owners[K] && R.HandSeen.Num() < 6)
			{
				R.HandSeen.AddUnique(FString::Printf(TEXT("%s %s"), Kinds[K], *Owners[K]->GetClass()->GetName()));
			}
		}
		if (Reach->IsBusy() && R.HandSeen.Num() < 6)
		{
			R.HandSeen.AddUnique(TEXT("reach"));
		}
	}

	/** Is the check's condition there now? Notes what it saw in C.Seen (for the reason). */
	bool Holds(UWorld* World, FRun& R, FRunCheck& C, double Now)
	{
		AHeroCharacter* Hero = HeroOf(World);
		const ULyudInventory* Inv = ULyudInventory::Get(World);
		const ULyudCityThings* City = ULyudCityThings::Get(World);
		if (C.Kind == TEXT("hand"))
		{
			UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
			if (!Reach)
			{
				return false;
			}
			const bool bAny = C.What == TEXT("any");
			if ((bAny || C.What == TEXT("touch")) && NameHas(Reach->GetTouchOwner(), C.Owner))
			{
				C.Seen = FString::Printf(TEXT("touch %s"), *Reach->GetTouchOwner()->GetClass()->GetName());
				return true;
			}
			if ((bAny || C.What == TEXT("override")) && NameHas(Reach->GetOverrideOwner(), C.Owner))
			{
				C.Seen = FString::Printf(TEXT("override %s"), *Reach->GetOverrideOwner()->GetClass()->GetName());
				return true;
			}
			if ((bAny || C.What == TEXT("hold")) && NameHas(Reach->GetHoldOwner(), C.Owner))
			{
				C.Seen = FString::Printf(TEXT("hold %s"), *Reach->GetHoldOwner()->GetClass()->GetName());
				return true;
			}
			if ((bAny || C.What == TEXT("left")) && NameHas(Reach->GetLeftOwner(), C.Owner))
			{
				C.Seen = FString::Printf(TEXT("left %s"), *Reach->GetLeftOwner()->GetClass()->GetName());
				return true;
			}
			if ((bAny || C.What == TEXT("reach")) && Reach->IsBusy() && C.Owner.IsEmpty())
			{
				C.Seen = TEXT("reach");
				return true;
			}
			return false;
		}
		if (C.Kind == TEXT("sound"))
		{
			bool bHit = false;
			TArray<FString> Heard;
			LyudSoundLog::ForEachSince(R.SoundMark, [&](FName Id, double At, bool bPlayed)
			{
				if (bPlayed && !bHit && SoundMatches(Id, C.Ids))
				{
					bHit = true;
					C.Seen = FString::Printf(TEXT("%s"), *Id.ToString());
				}
				else if (Heard.Num() < 6)
				{
					Heard.AddUnique(bPlayed ? Id.ToString() : Id.ToString() + TEXT(" (no sound)"));
				}
			});
			if (!bHit)
			{
				C.Seen = Heard.Num() > 0 ? FString(TEXT("heard ")) + FString::Join(Heard, TEXT(", ")) : FString(TEXT("nothing heard"));
			}
			return bHit;
		}
		if (C.Kind == TEXT("state"))
		{
			if (Now < C.NextAsk)
			{
				return false;
			}
			C.NextAsk = Now + 0.5;
			const FRegexPattern Pattern(C.Match);
			const TArray<FString> Lines = Ask(World, Fill(C.Cmd, R));
			for (const FString& Line : Lines)
			{
				FRegexMatcher M(Pattern, Line);
				if (M.FindNext())
				{
					C.Seen = Line.Left(160);
					return true;
				}
			}
			C.Seen = Lines.Num() > 0 ? Lines.Last().Left(160) : FString(TEXT("the command logged nothing"));
			return false;
		}
		if (C.Kind == TEXT("money") || C.Kind == TEXT("item"))
		{
			if (!Inv)
			{
				return false;
			}
			const bool bMoney = C.Kind == TEXT("money");
			const FName Item = C.Ids.Num() > 0 ? FName(*C.Ids[0]) : NAME_None;
			const int32 Has = bMoney ? Inv->Rubles : Inv->Count(Item);
			const int32 Was = bMoney ? R.MoneyBefore : R.CountsBefore.FindRef(Item);
			C.Seen = FString::Printf(TEXT("%d (was %d)"), Has, Was);
			bool bOk = true;
			bOk &= !C.Delta.IsSet() || Has - Was == C.Delta.GetValue();
			bOk &= !C.Min.IsSet() || Has >= C.Min.GetValue();
			bOk &= !C.Max.IsSet() || Has <= C.Max.GetValue();
			bOk &= !C.Exactly.IsSet() || Has == C.Exactly.GetValue();
			bOk &= !C.DeltaMin.IsSet() || Has - Was >= C.DeltaMin.GetValue();
			bOk &= !C.DeltaMax.IsSet() || Has - Was <= C.DeltaMax.GetValue();
			return bOk;
		}
		if (C.Kind == TEXT("stamp"))
		{
			return City && City->HasStamp(C.Stamp);
		}
		if (C.Kind == TEXT("quest"))
		{
			const ULyudQuests* Quests = ULyudQuests::Get(World);
			const FName Stage = Quests ? Quests->StageId(FName(*C.Quest)) : NAME_None;
			C.Seen = Stage.ToString();
			return Stage == FName(*C.Stage);
		}
		if (C.Kind == TEXT("prompt"))
		{
			const ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
			const UObject* Owner = UI ? UI->GetPromptOwner() : nullptr;
			C.Seen = Owner ? Owner->GetClass()->GetName() : FString(TEXT("no prompt"));
			return Owner && NameHas(Owner, C.Owner);
		}
		if (C.Kind == TEXT("thing"))
		{
			const FString Want = C.Ids.Num() > 0 ? C.Ids[0] : R.AimedThing;
			C.Seen = City ? City->ThingInViewId() : FString();
			return City && !Want.IsEmpty() && C.Seen == Want;
		}
		if (C.Kind == TEXT("seated"))
		{
			const ULyudBenchSit* Bench = ULyudBenchSit::Get(World);
			return (Hero && Hero->IsSeated()) || (City && City->IsSittingOnThing()) || (Bench && Bench->IsOnBench());
		}
		if (C.Kind == TEXT("bike"))
		{
			return Hero && (C.What == TEXT("leading") ? Hero->IsLeadingBike() : Hero->IsOnBike());
		}
		C.Seen = FString::Printf(TEXT("unknown kind %s"), *C.Kind);
		return false;
	}

	bool Recheckable(const FRunCheck& C)
	{
		return C.Kind == TEXT("money") || C.Kind == TEXT("item") || C.Kind == TEXT("stamp") || C.Kind == TEXT("quest") || C.Kind == TEXT("state");
	}

	FString Describe(const FRunCheck& C)
	{
		if (C.Kind == TEXT("hand"))
		{
			return FString::Printf(TEXT("hand %s%s%s"), *C.What, C.Owner.IsEmpty() ? TEXT("") : TEXT(" from "), *C.Owner);
		}
		if (C.Kind == TEXT("sound") || C.Kind == TEXT("item") || C.Kind == TEXT("thing"))
		{
			return FString::Printf(TEXT("%s %s"), *C.Kind, *FString::Join(C.Ids, TEXT("|")));
		}
		if (C.Kind == TEXT("state"))
		{
			return FString::Printf(TEXT("state '%s' ~ /%s/"), *C.Cmd, *C.Match);
		}
		if (C.Kind == TEXT("stamp"))
		{
			return FString::Printf(TEXT("stamp %s"), *C.Stamp);
		}
		if (C.Kind == TEXT("quest"))
		{
			return FString::Printf(TEXT("quest %s at %s"), *C.Quest, *C.Stage);
		}
		return C.Kind;
	}

	/** Polls every check of the act (or the "before" ones); true when all the positive ones are met. */
	bool PollChecks(UWorld* World, FRun& R, FRunItem& I, bool bBefore, double Now)
	{
		bool bAll = true;
		for (FRunCheck& C : I.Checks)
		{
			if (C.bBefore != bBefore)
			{
				continue;
			}
			if (!C.bMet && Holds(World, R, C, Now))
			{
				C.bMet = true;
				C.MetAt = Now - R.ActAt;
				if (C.bNot)
				{
					R.bFailNow = true;
				}
				if (C.Kind == TEXT("hand") && I.Shot == TEXT("hand") && !R.bShotTaken)
				{
					R.bShotTaken = true;
					FScreenshotRequest::RequestScreenshot(R.OutDir / I.Id + TEXT(".png"), true, false);
				}
			}
			if (!C.bNot && !C.bMet)
			{
				bAll = false;
			}
		}
		return bAll;
	}

	void Shoot(FRun& R, const FRunItem& I)
	{
		if (!R.bShotTaken)
		{
			R.bShotTaken = true;
			FScreenshotRequest::RequestScreenshot(R.OutDir / I.Id + TEXT(".png"), true, false);
		}
	}

	/** Every check as it should be so far (and nothing went wrong on the way). */
	bool AllMet(const FRun& R, const FRunItem& I)
	{
		for (const FRunCheck& C : I.Checks)
		{
			if (C.bNot ? C.bMet : !C.bMet)
			{
				return false;
			}
		}
		return R.Reason.IsEmpty();
	}

	/** One line: what was met (and when), what was not (and what was seen instead). */
	FString Verdict(const FRun& R, const FRunItem& I, bool& bOutPass)
	{
		TArray<FString> Good, Bad;
		for (int32 K = 0; K < I.Checks.Num(); ++K)
		{
			const FRunCheck& C = I.Checks[K];
			const FString What = (C.bNot ? FString(TEXT("not ")) : FString()) + Describe(C);
			const bool bOk = C.bNot ? !C.bMet : C.bMet;
			FString Line;
			if (bOk)
			{
				Line = C.bNot ? What : FString::Printf(TEXT("%s at %.2f s%s%s"), *What, C.MetAt, C.Seen.IsEmpty() ? TEXT("") : TEXT(" ("), *C.Seen);
				if (!C.bNot && !C.Seen.IsEmpty())
				{
					Line += TEXT(")");
				}
				Good.Add(Line);
			}
			else
			{
				Line = C.bNot ? FString::Printf(TEXT("%s: it happened at %.2f s (%s)"), *What, C.MetAt, *C.Seen)
					: FString::Printf(TEXT("%s: not met%s%s"), *What, C.Seen.IsEmpty() ? TEXT("") : TEXT(", saw "), *C.Seen);
				if (C.Kind == TEXT("hand") && !C.bNot)
				{
					Line += R.HandSeen.Num() > 0 ? FString(TEXT(" (the hand had: ")) + FString::Join(R.HandSeen, TEXT(", ")) + TEXT(")") : FString(TEXT(" (the hand stayed free)"));
				}
				Bad.Add(Line);
			}
			RunLog(FString::Printf(TEXT("  %s check %d %s %s"), *I.Id, K + 1, bOk ? TEXT("ok") : TEXT("FAILED"), *Line));
		}
		bOutPass = Bad.Num() == 0 && R.Reason.IsEmpty();
		TArray<FString> Parts;
		if (!R.Reason.IsEmpty())
		{
			Parts.Add(R.Reason);
		}
		Parts.Append(bOutPass ? Good : Bad);
		if (R.bNotInView && bOutPass)
		{
			Parts.Add(TEXT("(the thing was not in view before the act)"));
		}
		return Parts.Num() > 0 ? FString::Join(Parts, TEXT("; ")) : FString(TEXT("no checks"));
	}

	void Finish(UWorld* World, FRun& R)
	{
		const FString Line = FString::Printf(TEXT("done %s %d items, %d passed, %d failed, %d skipped"), *R.Name, R.Items.Num(), R.Passed, R.Failed, R.Skipped);
		RunLog(Line);
		FFileHelper::SaveStringToFile(Line + TEXT("\n"), *(R.OutDir / TEXT("results.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(), FILEWRITE_Append);
		if (ULyudSaveSubsystem* Saves = ULyudSaveSubsystem::Get(World))
		{
			Saves->DeleteSlot(SaveSlotName);
		}
		LyudSoundLog::SetActive(false);
		const bool bQuit = R.bQuit;
		GInteractRun.Reset();
		if (bQuit)
		{
			Exec(World, TEXT("quit"));
		}
	}

	void EndItem(FRun& R, const FRunItem& I, const TCHAR* Word, const FString& Why)
	{
		const FString Line = FString::Printf(TEXT("%s %s %s"), *I.Id, Word, *Why);
		RunLog(Line);
		FFileHelper::SaveStringToFile(Line + TEXT("\n"), *(R.OutDir / TEXT("results.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(), FILEWRITE_Append);
	}

	void ToPhase(FRun& R, EPhase P, double Now)
	{
		R.Phase = P;
		R.PhaseAt = Now;
		R.Step = 0;
		R.StepUntil = Now;
	}

	/** Runs the steps of Steps from R.Step; true when all are done. */
	bool RunSteps(UWorld* World, FRun& R, const TArray<FRunStep>& List, double Now)
	{
		while (R.Step < List.Num() && Now >= R.StepUntil && R.ReleaseAt < 0.0)
		{
			const FRunStep& S = List[R.Step++];
			if (S.Kind == FRunStep::EKind::Wait)
			{
				R.StepUntil = Now + S.Seconds;
			}
			else if (S.Kind == FRunStep::EKind::Cmd)
			{
				Exec(World, Fill(S.Text, R));
			}
			else
			{
				const FKey Pressed{ FName(*S.Text) };
				if (!Pressed.IsValid())
				{
					R.Reason = FString::Printf(TEXT("no key %s"), *S.Text);
					continue;
				}
				RunLog(FString::Printf(TEXT("  key %s"), *S.Text));
				PressKey(World, Pressed, true, S.bSlate);
				R.HeldKey = Pressed;
				R.bHeldSlate = S.bSlate;
				// released on a later frame (S.Seconds held; at least the next frame: the press must be seen first)
				R.ReleaseAt = Now + FMath::Max(S.Seconds, 0.f);
				R.StepUntil = R.ReleaseAt;
			}
		}
		return R.Step >= List.Num() && Now >= R.StepUntil && R.ReleaseAt < 0.0;
	}

	FName RunFeedItem()
	{
		return FName(TEXT("bird_feed"));
	}

	/** The item empties the pocket of feed itself (an "F with no feed" case): no bag is put in the hand for it. */
	bool BagTaken(const FRunItem& I)
	{
		return I.Take.Contains(RunFeedItem());
	}

	/** With the bag in the hand, an item that wants a touch must see the bag come back once the touch is over. */
	bool WantsBagBack(const FRun& R, const FRunItem& I)
	{
		if (R.HandMode != 2 || BagTaken(I))
		{
			return false;
		}
		for (const FRunCheck& C : I.Checks)
		{
			if (C.Kind == TEXT("hand") && !C.bNot && C.What == TEXT("touch"))
			{
				return true;
			}
		}
		return false;
	}

	bool BagInHand(UWorld* World)
	{
		AHeroCharacter* Hero = HeroOf(World);
		const UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
		const UObject* Owner = Reach ? Reach->GetHoldOwner() : nullptr;
		return Owner && Owner->GetClass()->GetName().Contains(TEXT("BirdTame"));
	}

	void BeginItem(UWorld* World, FRun& R, FRunItem& I, double Now)
	{
		R.AimedActor.Reset();
		R.AimedThing.Reset();
		R.bHasTarget = false;
		R.bNotInView = false;
		R.bShotTaken = false;
		R.bFailNow = false;
		R.Reason.Reset();
		R.HandSeen.Reset();
		R.BagWaitFrom = -1.0;
		for (FRunCheck& C : I.Checks)
		{
			C.bMet = false;
			C.MetAt = -1.0;
			C.Seen.Reset();
			C.NextAsk = 0.0;
		}
		RunLog(FString::Printf(TEXT("item %d/%d %s (PR #%d) %s"), R.Index + 1, R.Items.Num(), *I.Id, I.Pr, *I.Title));
		if (!I.Weekday.IsEmpty())
		{
			Exec(World, FString::Printf(TEXT("lyud.City.Weekday %s"), *I.Weekday));
		}
		if (!I.Weather.IsEmpty())
		{
			Exec(World, FString::Printf(TEXT("lyud.Weather.Preset %s"), *I.Weather));
		}
		if (ULyudInventory* Inv = ULyudInventory::Get(World))
		{
			if (I.Money.IsSet())
			{
				Inv->Rubles = I.Money.GetValue();
			}
			for (const TPair<FName, int32>& G : I.Give)
			{
				const int32 Has = Inv->Count(G.Key);
				if (Has < G.Value)
				{
					Inv->Add(G.Key, G.Value - Has, false);
				}
			}
			for (const FName& T : I.Take)
			{
				const int32 Has = Inv->Count(T);
				if (Has > 0)
				{
					Inv->Remove(T, Has, false);
				}
			}
		}
		if (!I.Quest.IsEmpty())
		{
			Exec(World, FString::Printf(TEXT("Dev.Quest %s %s"), *I.Quest, *I.Stage));
		}
		// the hand first, so that an item's own setup (Inventory.Equip ...) has the last word
		if (R.HandMode == 2 && !BagTaken(I))
		{
			ULyudInventory* Inv = ULyudInventory::Get(World);
			if (Inv && Inv->Count(RunFeedItem()) < 1)
			{
				Inv->Add(RunFeedItem(), 3, false);
			}
			Exec(World, TEXT("Inventory.Equip bird_feed"));
		}
		else if (R.HandMode != 0)
		{
			Exec(World, TEXT("Inventory.Equip none"));
		}
		for (const FString& Cmd : I.Setup)
		{
			Exec(World, Cmd);
		}
		bool bTp = true;
		if (I.bTpAt)
		{
			bTp = LyudDev::TeleportWorld(World, I.TpAt, I.TpYaw, I.bTpGround);
		}
		else if (!I.Tp.IsNone())
		{
			bTp = LyudDev::TeleportTo(World, I.Tp);
		}
		if (!bTp)
		{
			R.Reason = FString::Printf(TEXT("teleport %s failed"), *I.Tp.ToString());
		}
		// after the teleport: a point's own "time" is set on arrival
		if (!I.Time.IsEmpty())
		{
			SetClock(World, I.Time);
		}
		ToPhase(R, EPhase::Settle, Now);
	}

	bool TickRun(float)
	{
		if (!GInteractRun.IsValid())
		{
			return false;
		}
		FRun& R = *GInteractRun;
		const double Now = FPlatformTime::Seconds();
		UWorld* World = GameWorld();
		ULyudSaveSubsystem* Saves = World ? ULyudSaveSubsystem::Get(World) : nullptr;
		if (!World || (Saves && Saves->IsTravelling()))
		{
			// a load under way (or no world yet): wait, and give up on a load that never ends
			if (R.Phase == EPhase::Load && Now - R.PhaseAt > 120.0 && R.Items.IsValidIndex(R.Index))
			{
				R.Reason = TEXT("the load never finished");
				ToPhase(R, EPhase::After, Now);
			}
			return true;
		}
		// a key held by the last step comes up
		if (R.ReleaseAt >= 0.0 && Now >= R.ReleaseAt)
		{
			PressKey(World, R.HeldKey, false, R.bHeldSlate);
			R.ReleaseAt = -1.0;
		}
		if (R.Phase == EPhase::Next || R.Index < 0)
		{
			++R.Index;
			if (!R.Items.IsValidIndex(R.Index))
			{
				Finish(World, R);
				return false;
			}
			FRunItem& I = R.Items[R.Index];
			if (!I.Skip.IsEmpty())
			{
				++R.Skipped;
				EndItem(R, I, TEXT("SKIP"), I.Skip);
				ToPhase(R, EPhase::Next, Now);
				return true;
			}
			ToPhase(R, EPhase::Begin, Now);
		}
		FRunItem& I = R.Items[R.Index];
		const double InPhase = Now - R.PhaseAt;
		switch (R.Phase)
		{
		case EPhase::Begin:
		{
			BeginItem(World, R, I, Now);
			break;
		}
		case EPhase::Settle:
		{
			if (InPhase >= I.Settle)
			{
				ToPhase(R, EPhase::Aim, Now);
			}
			break;
		}
		case EPhase::Aim:
		{
			const bool bWants = I.bAimAt || !I.AimThing.IsEmpty() || !I.AimActor.IsEmpty();
			if (bWants && Now >= R.NextFind)
			{
				R.NextFind = Now + 0.5;
				R.bHasTarget = FindTarget(World, R, I);
			}
			if (!bWants || R.bHasTarget)
			{
				StandAt(World, R, I);
				Face(World, R, I);
				ToPhase(R, EPhase::Face, Now);
			}
			else if (InPhase > I.Timeout)
			{
				R.Reason = FString::Printf(TEXT("aim: no %s%s near"), *I.AimThing, *I.AimActor);
				ToPhase(R, EPhase::Shot, Now);
			}
			break;
		}
		case EPhase::Face:
		{
			// the camera follows the stand a frame late: face again once it has, then the prep lines
			Face(World, R, I);
			if (InPhase >= 0.4)
			{
				for (const FString& Cmd : I.Prep)
				{
					Exec(World, Fill(Cmd, R));
				}
				ToPhase(R, EPhase::Before, Now);
			}
			break;
		}
		case EPhase::Before:
		{
			R.ActAt = Now;
			const bool bAll = PollChecks(World, R, I, true, Now);
			const ULyudCityThings* City = ULyudCityThings::Get(World);
			const bool bInView = R.AimedThing.IsEmpty() || (City && City->ThingInViewId() == R.AimedThing);
			if ((bAll && bInView) || InPhase >= 1.5)
			{
				R.bNotInView = !bInView;
				if (ULyudInventory* Inv = ULyudInventory::Get(World))
				{
					R.MoneyBefore = Inv->Rubles;
					R.CountsBefore.Reset();
					for (const FRunCheck& C : I.Checks)
					{
						if (C.Kind == TEXT("item") && C.Ids.Num() > 0)
						{
							R.CountsBefore.Add(FName(*C.Ids[0]), Inv->Count(FName(*C.Ids[0])));
						}
					}
				}
				R.SoundMark = LyudSoundLog::Mark();
				R.ActAt = Now;
				ToPhase(R, EPhase::Act, Now);
			}
			break;
		}
		case EPhase::Act:
		{
			const bool bStepsDone = RunSteps(World, R, I.Act, Now);
			const double Since = Now - R.ActAt;
			if (UHeroReachComponent* Reach = HeroOf(World) ? UHeroReachComponent::Get(HeroOf(World)) : nullptr)
			{
				NoteHands(Reach, R);
			}
			const bool bAll = PollChecks(World, R, I, false, Now);
			if (!I.Shot.IsEmpty() && FChar::IsDigit(I.Shot[0]) && Since >= FCString::Atod(*I.Shot))
			{
				Shoot(R, I);
			}
			if (R.bFailNow || (bStepsDone && bAll && Since >= I.Wait) || Since >= I.Timeout)
			{
				Shoot(R, I);
				ToPhase(R, EPhase::Shot, Now);
			}
			break;
		}
		case EPhase::Shot:
		{
			Shoot(R, I);
			// the picture is written at the end of a frame: give it a few
			if (InPhase >= 0.5)
			{
				ToPhase(R, I.bSave && AllMet(R, I) ? EPhase::Save : EPhase::After, Now);
			}
			break;
		}
		case EPhase::Save:
		{
			if (Saves)
			{
				RunLog(FString::Printf(TEXT("  %s save and load (slot %s)"), *I.Id, SaveSlotName));
				Saves->SaveToSlot(FString::Printf(TEXT("InteractRun %s"), *I.Id), SaveSlotName);
				R.LoadFrom = World;
				Saves->LoadSlot(SaveSlotName);
				ToPhase(R, EPhase::Load, Now);
			}
			else
			{
				R.Reason = TEXT("no save subsystem");
				ToPhase(R, EPhase::After, Now);
			}
			break;
		}
		case EPhase::Load:
		{
			// the new world is up (the old one went): let the town settle, then read back
			if (World != R.LoadFrom.Get() && InPhase >= 2.0)
			{
				bool bAnyMarked = false;
				for (const FRunCheck& D : I.Checks)
				{
					bAnyMarked |= D.bSaved;
				}
				for (FRunCheck& C : I.Checks)
				{
					if (bAnyMarked ? C.bSaved : Recheckable(C))
					{
						C.bMet = false;
						C.NextAsk = 0.0;
					}
				}
				ToPhase(R, EPhase::Recheck, Now);
			}
			else if (InPhase > 120.0)
			{
				R.Reason = TEXT("the load never finished");
				ToPhase(R, EPhase::After, Now);
			}
			break;
		}
		case EPhase::Recheck:
		{
			if (InPhase >= 4.0)
			{
				const bool bAll = PollChecks(World, R, I, false, Now);
				if (bAll || InPhase >= 4.0 + FMath::Max(I.Timeout * 0.5, 4.0))
				{
					if (!bAll)
					{
						R.Reason = TEXT("after save and load");
					}
					ToPhase(R, EPhase::After, Now);
				}
			}
			break;
		}
		case EPhase::After:
		{
			if (RunSteps(World, R, I.After, Now) || InPhase > 15.0)
			{
				// the bag put away for the touch comes back to the hand (4 s at most after the clean exit)
				if (WantsBagBack(R, I) && !BagInHand(World))
				{
					if (R.BagWaitFrom < 0.0)
					{
						R.BagWaitFrom = Now;
					}
					if (Now - R.BagWaitFrom < 4.0)
					{
						break;
					}
					if (R.Reason.IsEmpty())
					{
						R.Reason = TEXT("the feed bag did not come back to the hand within 4 s of the touch");
					}
				}
				bool bPass = false;
				const FString Why = Verdict(R, I, bPass);
				if (bPass)
				{
					++R.Passed;
				}
				else
				{
					++R.Failed;
				}
				// No checks: the item is a picture for a person to look at (its "look" says what to see).
				EndItem(R, I, !bPass ? TEXT("FAIL") : (I.Checks.Num() == 0 ? TEXT("LOOK") : TEXT("PASS")), Why);
				ToPhase(R, EPhase::Next, Now);
			}
			break;
		}
		case EPhase::Next:
		{
			break;
		}
		}
		return true;
	}

	void Start(UWorld* World, const TArray<FString>& Args)
	{
		if (Args.Num() == 0)
		{
			RunLog(TEXT("usage: lyud.Run.Interact <Dev/interact_run/run_a.json> [only=a,b] [hand=empty|bag] [quit] | stop"));
			return;
		}
		if (Args[0] == TEXT("stop"))
		{
			if (GInteractRun.IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(GInteractRun->Tick);
				GInteractRun.Reset();
				LyudSoundLog::SetActive(false);
				RunLog(TEXT("stopped"));
			}
			return;
		}
		if (GInteractRun.IsValid())
		{
			RunLog(TEXT("a run is going on (lyud.Run.Interact stop)"));
			return;
		}
		TSharedPtr<FRun> R = MakeShared<FRun>();
		FString Error;
		if (!ReadList(Args[0], *R, Error))
		{
			RunLog(FString::Printf(TEXT("done %s 0 items: %s"), *Args[0], *Error));
			return;
		}
		TArray<FString> Only;
		for (int32 K = 1; K < Args.Num(); ++K)
		{
			if (Args[K] == TEXT("quit"))
			{
				R->bQuit = true;
			}
			else if (Args[K].StartsWith(TEXT("only=")))
			{
				Args[K].RightChop(5).ParseIntoArray(Only, TEXT(","));
			}
			else if (Args[K] == TEXT("hand=empty") || Args[K] == TEXT("hand=bag"))
			{
				R->HandMode = Args[K] == TEXT("hand=bag") ? 2 : 1;
			}
		}
		if (Only.Num() > 0)
		{
			R->Items.RemoveAll([&Only](const FRunItem& I) { return !Only.Contains(I.Id); });
		}
		if (R->HandMode != 0)
		{
			R->Name += R->HandMode == 2 ? TEXT("_bag") : TEXT("_empty");
		}
		R->OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("InteractRun") / R->Name);
		IFileManager::Get().MakeDirectory(*R->OutDir, true);
		IFileManager::Get().Delete(*(R->OutDir / TEXT("results.txt")), false, true, true);
		RunLog(FString::Printf(TEXT("start %s %d items -> %s"), *R->Name, R->Items.Num(), *R->OutDir));
		for (const FString& Cmd : R->Setup)
		{
			Exec(World, Cmd);
		}
		LyudSoundLog::SetActive(true);
		GInteractRun = R;
		R->Tick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickRun), 0.f);
	}
}

static FAutoConsoleCommandWithWorldAndArgs GInteractRunCmd(TEXT("lyud.Run.Interact"),
	TEXT("lyud.Run.Interact <list.json under Content/, e.g. Dev/interact_run/run_a.json> [only=id,id] [hand=empty|bag] [quit] | stop: walks the hero through the list's items, uses each, checks hand, sound, state and save; InteractRun lines, Saved/InteractRun/<run>/ (docs/interact_run.md)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		LyudInteractRunImpl::Start(World, Args);
	}));

static FAutoConsoleCommandWithWorldAndArgs GInteractRunSounds(TEXT("lyud.Run.Sounds"),
	TEXT("lyud.Run.Sounds [on|off]: logs the last effects the soundscape played (the ring lyud.Run.Interact reads); on/off records without a run"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		if (Args.Num() > 0)
		{
			LyudSoundLog::SetActive(Args[0] == TEXT("on"));
		}
		const double Now = FPlatformTime::Seconds();
		LyudSoundLog::ForEachSince(0, [Now](FName Id, double At, bool bPlayed)
		{
			UE_LOG(LogTemp, Warning, TEXT("InteractRun: sound %s %.2f s ago%s"), *Id.ToString(), Now - At, bPlayed ? TEXT("") : TEXT(" (no sound)"));
		});
		UE_LOG(LogTemp, Warning, TEXT("InteractRun: sounds recorded: %s"), LyudSoundLog::IsActive() ? TEXT("on") : TEXT("off"));
	}));

static FAutoConsoleCommandWithWorldAndArgs GInteractRunHand(TEXT("lyud.Run.Hand"),
	TEXT("lyud.Run.Hand: logs whose the hero's hand is now (touch, override, hold, left, a reach)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		AHeroCharacter* Hero = LyudInteractRunImpl::HeroOf(World);
		const UHeroReachComponent* Reach = Hero ? UHeroReachComponent::Get(Hero) : nullptr;
		if (!Reach)
		{
			UE_LOG(LogTemp, Warning, TEXT("InteractRun: hand: no hero"));
			return;
		}
		auto Who = [](const UObject* O) { return O ? O->GetClass()->GetName() + TEXT(" ") + O->GetName() : FString(TEXT("-")); };
		UE_LOG(LogTemp, Warning, TEXT("InteractRun: hand touch %s; override %s; hold %s; left %s; reach %d"), *Who(Reach->GetTouchOwner()),
			*Who(Reach->GetOverrideOwner()), *Who(Reach->GetHoldOwner()), *Who(Reach->GetLeftOwner()), Reach->IsBusy() ? 1 : 0);
	}));

#endif

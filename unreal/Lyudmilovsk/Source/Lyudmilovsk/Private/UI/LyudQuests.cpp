#include "UI/LyudQuests.h"
#include "City/LyudCityThings.h"
#include "People/LyudCircles.h"
#include "People/LyudTownRumours.h"
#include "People/LyudFriends.h"
#include "People/LyudHandOff.h"
#include "UI/LyudDayLog.h"

#include "Dev/LyudDev.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Plants/GameCalendar.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// ------------------------------------------------------------------ the data files

namespace
{
	struct FQuestData
	{
		bool bLoaded = false;
		TArray<FLyudQuestDef> Quests;
		TArray<FLyudMapPlace> Places;
		TArray<FLyudMapTrail> Trails;
		FLyudMapFrame Frame;
		/** Quests' index by id (FindDef: StageId is asked per remark, HandleEvent per active quest; ~200 quests). */
		TMap<FName, int32> QuestIndex;
	};

	FQuestData& Data()
	{
		static FQuestData D;
		return D;
	}

	TSharedPtr<FJsonObject> QuestsReadJson(const TCHAR* Name)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("UI") / Name)))
		{
			UE_LOG(LogTemp, Warning, TEXT("LyudQuests: no Content/UI/%s"), Name);
			return nullptr;
		}
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			UE_LOG(LogTemp, Warning, TEXT("LyudQuests: Content/UI/%s does not parse"), Name);
			return nullptr;
		}
		return Root;
	}

	FLyudQuestObjective ParseObjective(const TSharedPtr<FJsonObject>& O)
	{
		FLyudQuestObjective Out;
		Out.Id = *O->GetStringField(TEXT("id"));
		Out.Event = *O->GetStringField(TEXT("event"));
		// "a|b": the alternatives split here once, not out of the name's text on every event for every objective
		TArray<FString> Alts;
		O->GetStringField(TEXT("event")).ParseIntoArray(Alts, TEXT("|"));
		if (Alts.Num() > 1)
		{
			for (const FString& Alt : Alts)
			{
				Out.EventAlts.Add(*Alt);
			}
		}
		O->TryGetStringField(TEXT("target"), Out.Target);
		O->TryGetNumberField(TEXT("need"), Out.Need);
		Out.Need = FMath::Max(1, Out.Need);
		FString Place;
		if (O->TryGetStringField(TEXT("place"), Place))
		{
			Out.Place = *Place;
		}
		else if (Out.Event == TEXT("reach"))
		{
			Out.Place = *Out.Target;
		}
		return Out;
	}

	void QuestsLoad()
	{
		FQuestData& D = Data();
		if (D.bLoaded)
		{
			return;
		}
		D.bLoaded = true;
		if (TSharedPtr<FJsonObject> Root = QuestsReadJson(TEXT("quests.json")))
		{
			const TArray<TSharedPtr<FJsonValue>>* Quests = nullptr;
			Root->TryGetArrayField(TEXT("quests"), Quests);
			for (const TSharedPtr<FJsonValue>& QV : Quests ? *Quests : TArray<TSharedPtr<FJsonValue>>())
			{
				const TSharedPtr<FJsonObject> Q = QV->AsObject();
				FLyudQuestDef Def;
				Def.Id = *Q->GetStringField(TEXT("id"));
				Def.bMain = Q->GetStringField(TEXT("kind")) == TEXT("main");
				Q->TryGetBoolField(TEXT("auto_start"), Def.bAutoStart);
				const TSharedPtr<FJsonObject>* StartOn = nullptr;
				if (Q->TryGetObjectField(TEXT("start_on"), StartOn))
				{
					Def.StartEvent = *(*StartOn)->GetStringField(TEXT("event"));
					(*StartOn)->TryGetStringField(TEXT("target"), Def.StartTarget);
				}
				for (const TSharedPtr<FJsonValue>& SV : Q->GetArrayField(TEXT("stages")))
				{
					const TSharedPtr<FJsonObject> S = SV->AsObject();
					FLyudQuestStage Stage;
					Stage.Id = *S->GetStringField(TEXT("id"));
					S->TryGetBoolField(TEXT("no_skip"), Stage.bNoSkip);
					for (const TSharedPtr<FJsonValue>& OV : S->GetArrayField(TEXT("objectives")))
					{
						Stage.Objectives.Add(ParseObjective(OV->AsObject()));
					}
					const TSharedPtr<FJsonObject>* Reward = nullptr;
					if (S->TryGetObjectField(TEXT("reward"), Reward))
					{
						(*Reward)->TryGetNumberField(TEXT("rubles"), Stage.GiveRubles);
						const TSharedPtr<FJsonObject>* Items = nullptr;
						if ((*Reward)->TryGetObjectField(TEXT("items"), Items))
						{
							for (const TPair<FString, TSharedPtr<FJsonValue>>& It : (*Items)->Values)
							{
								Stage.GiveItems.Add({ FName(*It.Key), static_cast<int32>(It.Value->AsNumber()) });
							}
						}
						const TArray<TSharedPtr<FJsonValue>>* Starts = nullptr;
						if ((*Reward)->TryGetArrayField(TEXT("start"), Starts))
						{
							for (const TSharedPtr<FJsonValue>& V : *Starts)
							{
								Stage.StartQuests.Add(*V->AsString());
							}
						}
					}
					Def.Stages.Add(MoveTemp(Stage));
				}
				if (Def.Stages.Num() > 0)
				{
					D.Quests.Add(MoveTemp(Def));
				}
			}
		}
		if (TSharedPtr<FJsonObject> Root = QuestsReadJson(TEXT("map.json")))
		{
			if (const TSharedPtr<FJsonObject>* F = nullptr; Root->TryGetObjectField(TEXT("frame"), F))
			{
				(*F)->TryGetNumberField(TEXT("x_min"), D.Frame.XMin);
				(*F)->TryGetNumberField(TEXT("x_max"), D.Frame.XMax);
				(*F)->TryGetNumberField(TEXT("y_min"), D.Frame.YMin);
				(*F)->TryGetNumberField(TEXT("y_max"), D.Frame.YMax);
				(*F)->TryGetNumberField(TEXT("portal_face_y"), D.Frame.PortalFaceY);
			}
			const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
			Root->TryGetArrayField(TEXT("places"), Places);
			for (const TSharedPtr<FJsonValue>& PV : Places ? *Places : TArray<TSharedPtr<FJsonValue>>())
			{
				const TSharedPtr<FJsonObject> P = PV->AsObject();
				FLyudMapPlace Place;
				Place.Id = *P->GetStringField(TEXT("id"));
				Place.At = FVector2D(P->GetNumberField(TEXT("x")), P->GetNumberField(TEXT("y")));
				double R = 0.0;
				P->TryGetNumberField(TEXT("r"), R);
				Place.Radius = R;
				Place.Kind = *P->GetStringField(TEXT("kind"));
				P->TryGetBoolField(TEXT("known"), Place.bKnown);
				FString Icon;
				if (P->TryGetStringField(TEXT("icon"), Icon) && !Icon.IsEmpty())
				{
					Place.Icon = *Icon;
				}
				D.Places.Add(Place);
			}
			const TArray<TSharedPtr<FJsonValue>>* Trails = nullptr;
			Root->TryGetArrayField(TEXT("trails"), Trails);
			for (const TSharedPtr<FJsonValue>& TV : Trails ? *Trails : TArray<TSharedPtr<FJsonValue>>())
			{
				const TSharedPtr<FJsonObject> T = TV->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
				if (!T || !T->TryGetArrayField(TEXT("pts"), Pts))
				{
					continue;
				}
				FLyudMapTrail Trail;
				Trail.Id = *T->GetStringField(TEXT("id"));
				T->TryGetStringField(TEXT("name"), Trail.NameKey);
				for (const TSharedPtr<FJsonValue>& XY : *Pts)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = XY->AsArray();
					if (A.Num() >= 2)
					{
						Trail.Pts.Add(FVector2D(A[0]->AsNumber(), A[1]->AsNumber()));
					}
				}
				if (Trail.Pts.Num() >= 2)
				{
					D.Trails.Add(MoveTemp(Trail));
				}
			}
		}
		// the first of a duplicated id wins, as FindByPredicate had it
		for (int32 QI = 0; QI < D.Quests.Num(); ++QI)
		{
			if (!D.QuestIndex.Contains(D.Quests[QI].Id))
			{
				D.QuestIndex.Add(D.Quests[QI].Id, QI);
			}
		}
		UE_LOG(LogTemp, Log, TEXT("LyudQuests: %d quests, %d places, %d trails"), D.Quests.Num(), D.Places.Num(), D.Trails.Num());
	}

	/** An objective's event may list alternatives: "leave_computer|walk" (split at load: EventAlts). */
	bool EventMatches(const FLyudQuestObjective& Want, FName Got)
	{
		return Want.Event == Got || (Want.EventAlts.Num() > 1 && Want.EventAlts.Contains(Got));
	}

	bool TargetMatches(const FString& Want, const FString& Got)
	{
		if (Want.IsEmpty())
		{
			return true;
		}
		if (Want.EndsWith(TEXT("*")))
		{
			// a bare "*" is anything (FString::StartsWith is false for an empty prefix)
			const FString Prefix = Want.LeftChop(1);
			return Prefix.IsEmpty() || Got.StartsWith(Prefix);
		}
		return Want == Got;
	}

	/**
	 * Does the stage the quest is on, or one before it, wait for this same event? Then the event is no step done early, even
	 * if a later stage waits for it too (go to a place, do something, come back to the place: the first arrival is the first
	 * stage's, and walking through the place again half-way is not the return). Skipping ahead on it would finish the whole
	 * quest and pay it out on its first step.
	 */
	bool WaitedForBefore(const FLyudQuestDef& Def, int32 Stage, FName Event, const FString& Target)
	{
		for (int32 Earlier = 0; Earlier <= Stage && Earlier < Def.Stages.Num(); ++Earlier)
		{
			for (const FLyudQuestObjective& O : Def.Stages[Earlier].Objectives)
			{
				if (O.Event != TEXT("have") && EventMatches(O, Event) && TargetMatches(O.Target, Target))
				{
					return true;
				}
			}
		}
		return false;
	}
}

const TArray<FLyudQuestDef>& ULyudQuests::Defs()
{
	QuestsLoad();
	return Data().Quests;
}

const FLyudQuestDef* ULyudQuests::FindDef(FName Quest)
{
	QuestsLoad();
	const FQuestData& D = Data();
	const int32* Index = D.QuestIndex.Find(Quest);
	return Index ? &D.Quests[*Index] : nullptr;
}

const TArray<FLyudMapPlace>& ULyudQuests::Places()
{
	QuestsLoad();
	return Data().Places;
}

const TArray<FLyudMapTrail>& ULyudQuests::Trails()
{
	QuestsLoad();
	return Data().Trails;
}

const FLyudMapPlace* ULyudQuests::FindPlace(FName Place)
{
	return Places().FindByPredicate([Place](const FLyudMapPlace& P) { return P.Id == Place; });
}

const FLyudMapFrame& ULyudQuests::Frame()
{
	QuestsLoad();
	return Data().Frame;
}

void ULyudQuests::ReloadData()
{
	Data() = FQuestData();
}

FText ULyudQuests::QuestTitle(FName Quest)
{
	return LyudText::Get(FString::Printf(TEXT("quest.%s.title"), *Quest.ToString()));
}

FText ULyudQuests::ObjectiveText(FName Quest, const FLyudQuestObjective& O, int32 Count)
{
	const FText Line = LyudText::Get(FString::Printf(TEXT("quest.%s.%s.obj"), *Quest.ToString(), *O.Id.ToString()));
	if (O.Need <= 1)
	{
		return Line;
	}
	return LyudText::Get(TEXT("ui.journal.progress"), { FStringFormatArg(Line.ToString()), FStringFormatArg(FMath::Min(Count, O.Need)), FStringFormatArg(O.Need) });
}

FText ULyudQuests::PlaceName(FName Place)
{
	return LyudText::Get(FString::Printf(TEXT("place.%s.name"), *Place.ToString()));
}

FText FLyudJournalEntry::Text() const
{
	TArray<FStringFormatArg> A;
	for (const FString& S : Args)
	{
		A.Add(S.StartsWith(TEXT("@")) ? LyudText::Get(S.Mid(1)).ToString() : S);
	}
	return LyudText::Get(Key, A);
}

// ------------------------------------------------------------------ progress

ULyudQuests* ULyudQuests::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULyudQuests>() : nullptr;
}

void ULyudQuests::Notify(const UObject* WorldContext, FName Event, const FString& Target, int32 N)
{
	// the diary that writes itself keeps what the day was made of (docs/diary.md, Days)
	ULyudDayLog::NoteEvent(WorldContext, Event, Target, N);
	if (ULyudQuests* Q = Get(WorldContext))
	{
		Q->HandleEvent(Event, Target, N);
	}
	// the town hears of it too, when it is news (docs/town_rumours.md)
	ULyudTownRumours::OnGameEvent(WorldContext, Event, Target);
	// a deed of a circle's kind done beside its meeting (docs/circles.md)
	ULyudCircles::OnGameEvent(WorldContext, Event, Target);
	// a friend with him at the fair cheers his prize (docs/weekend_fair.md "With a friend")
	ULyudFriends::OnGameEvent(WorldContext, Event, Target);
}

void ULyudQuests::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULyudSaveSubsystem* Saves = Collection.InitializeDependency<ULyudSaveSubsystem>())
	{
		Saves->RegisterSaveObject(TEXT("Quests"), this);
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*)
		{
			// the places the hero stood in belong to the session left, not to the save: kept, a "reach" stage begun after
			// the load counted a place he is no longer at (BeginStage), and the place he loads into was never reported
			// (he was "already inside"). Cleared, the next position update reports where he really stands.
			Inside.Reset();
			// the save may be older than quests.json: keep each active quest on a real stage with one count per objective
			for (FLyudQuestProgress& P : Progress)
			{
				const FLyudQuestDef* Def = FindDef(P.Quest);
				if (!Def || P.State != ELyudQuestState::Active || Def->Stages.IsEmpty())
				{
					continue;
				}
				P.Stage = FMath::Clamp(P.Stage, 0, Def->Stages.Num() - 1);
				P.Counts.SetNumZeroed(Def->Stages[P.Stage].Objectives.Num());
			}
			// ...and a quest that a stage already finished in the save begins ("start" in its reward) but that the save has
			// never seen (the start list grew with the data after the save: tq2_ukha after first_catch) is begun now; else
			// nothing in play ever begins it. Collected first: Start adds records to Progress. No reward is paid again.
			TArray<FName> Owed;
			for (const FLyudQuestProgress& P : Progress)
			{
				const FLyudQuestDef* Def = FindDef(P.Quest);
				if (!Def || P.State == ELyudQuestState::Inactive)
				{
					continue;
				}
				const int32 Finished = P.State == ELyudQuestState::Done ? Def->Stages.Num() : FMath::Min(P.Stage, Def->Stages.Num());
				for (int32 SI = 0; SI < Finished; ++SI)
				{
					for (const FName& Q : Def->Stages[SI].StartQuests)
					{
						Owed.AddUnique(Q);
					}
				}
			}
			for (const FName& Q : Owed)
			{
				if (State(Q) == ELyudQuestState::Inactive && Start(Q))
				{
					UE_LOG(LogTemp, Log, TEXT("LyudQuests: %s begun after the load (a reward in the save begins it; the save predates that)"), *Q.ToString());
				}
			}
			// the same for a quest that begins with the game and was written after the save was made: no new game is coming
			// for this save. (Names first: Start grows Progress.)
			TArray<FName> AutoOwed;
			for (const FLyudQuestDef& AutoDef : Defs())
			{
				if (AutoDef.bAutoStart && State(AutoDef.Id) == ELyudQuestState::Inactive)
				{
					AutoOwed.Add(AutoDef.Id);
				}
			}
			for (const FName& Q : AutoOwed)
			{
				Start(Q);
			}
			OnChanged.Broadcast();
		});
	}
}

FDateTime ULyudQuests::Today() const
{
	const UGameInstance* GI = GetGameInstance();
	return UGameCalendar::NowIn(GI ? GI->GetWorld() : nullptr);
}

void ULyudQuests::Reset()
{
	Progress.Reset();
	Entries.Reset();
	Found.Reset();
	Walked.Reset();
	Flags.Reset();
	Tracked = NAME_None;
	Queue.Reset();
	Inside.Reset();
	for (const FLyudMapPlace& P : Places())
	{
		if (P.bKnown)
		{
			Found.Add(P.Id);
		}
	}
	for (const FLyudQuestDef& D : Defs())
	{
		if (D.bAutoStart)
		{
			Start(D.Id);
		}
	}
	OnChanged.Broadcast();
}

FLyudQuestProgress& ULyudQuests::ProgressOf(FName Quest)
{
	if (FLyudQuestProgress* P = Progress.FindByPredicate([Quest](const FLyudQuestProgress& X) { return X.Quest == Quest; }))
	{
		return *P;
	}
	FLyudQuestProgress& P = Progress.AddDefaulted_GetRef();
	P.Quest = Quest;
	return P;
}

const FLyudQuestProgress* ULyudQuests::FindProgress(FName Quest) const
{
	return Progress.FindByPredicate([Quest](const FLyudQuestProgress& X) { return X.Quest == Quest; });
}

ELyudQuestState ULyudQuests::State(FName Quest) const
{
	const FLyudQuestProgress* P = FindProgress(Quest);
	return P ? P->State : ELyudQuestState::Inactive;
}

void ULyudQuests::AddEntry(const FString& Key, FName Quest, const TArray<FString>& Args)
{
	FLyudJournalEntry& E = Entries.AddDefaulted_GetRef();
	E.Key = Key;
	E.Args = Args;
	E.When = Today();
	E.Quest = Quest;
}

bool ULyudQuests::Start(FName Quest)
{
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!Def || State(Quest) != ELyudQuestState::Inactive)
	{
		return false;
	}
	FLyudQuestProgress& P = ProgressOf(Quest);
	P.State = ELyudQuestState::Active;
	P.Stage = 0;
	P.Started = Today();
	if (Tracked.IsNone() || (Def->bMain && State(Tracked) != ELyudQuestState::Active))
	{
		Tracked = Quest;
	}
	OnNews.Broadcast(ELyudQuestNews::Started, Quest);
	BeginStage(P, *Def);
	// P is not used below: Settle may add progress records (a finished stage's reward begins other quests)
	Settle(Quest);
	OnChanged.Broadcast();
	// started from outside an event (a new game, a dialogue, the dev panel) with its first stage already met: P is not used
	// from here on
	if (!bHandling && Queue.Num() > 0)
	{
		HandleEvent(TEXT("settle"), FString(), 0);
	}
	return true;
}

void ULyudQuests::Settle(FName Quest)
{
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!Def)
	{
		return;
	}
	// the record is looked up each time round: FinishStage may add records to Progress
	for (int32 Guard = 0; Guard <= Def->Stages.Num(); ++Guard)
	{
		const int32 QI = Progress.IndexOfByPredicate([Quest](const FLyudQuestProgress& X) { return X.Quest == Quest; });
		if (QI == INDEX_NONE || Progress[QI].State != ELyudQuestState::Active || !Def->Stages.IsValidIndex(Progress[QI].Stage))
		{
			return;
		}
		const FLyudQuestStage& Begun = Def->Stages[Progress[QI].Stage];
		bool bMet = Begun.Objectives.Num() > 0 && Progress[QI].Counts.Num() == Begun.Objectives.Num();
		for (int32 NI = 0; bMet && NI < Begun.Objectives.Num(); ++NI)
		{
			bMet = Progress[QI].Counts[NI] >= Begun.Objectives[NI].Need;
		}
		if (!bMet)
		{
			return;
		}
		FinishStage(Progress[QI], *Def);
	}
}

void ULyudQuests::BeginStage(FLyudQuestProgress& P, const FLyudQuestDef& Def)
{
	if (!Def.Stages.IsValidIndex(P.Stage))
	{
		P.Counts.Reset();
		return;
	}
	const FLyudQuestStage& S = Def.Stages[P.Stage];
	P.Counts.Init(0, S.Objectives.Num());
	const FString Log = FString::Printf(TEXT("quest.%s.%s.log"), *Def.Id.ToString(), *S.Id.ToString());
	AddEntry(Log, Def.Id);
	// an objective already met by what the hero has (an item in the pocket, a place already found)
	for (int32 I = 0; I < S.Objectives.Num(); ++I)
	{
		const FLyudQuestObjective& O = S.Objectives[I];
		if (O.Event == TEXT("have"))
		{
			if (const ULyudInventory* Inv = ULyudInventory::Get(GetGameInstance()->GetWorld()))
			{
				P.Counts[I] = Inv->Count(*O.Target);
			}
		}
		// already standing there
		else if (O.Event == TEXT("reach") && Inside.Contains(*O.Target))
		{
			P.Counts[I] = O.Need;
		}
		// already on (the head lamp bought and put on before the quest asked: "wear" is told only when it changes)
		else if (O.Event == TEXT("wear"))
		{
			const ULyudInventory* WornInv = ULyudInventory::Get(GetGameInstance()->GetWorld());
			const FName WornItem(*O.Target);
			if (WornInv && (WornInv->IsWorn(WornItem) || WornInv->EquippedItem() == WornItem))
			{
				P.Counts[I] = O.Need;
			}
		}
		// already in the collection: a stamp is told once, when it is new (AnnounceStamps), so one got before the quest asked
		// (the band's stamp before the summer evening's poster was read) would never come again and the stage wait for ever
		else if (O.Event == TEXT("stamp") && !O.Target.Contains(TEXT("*")))
		{
			const ULyudCityThings* StampThings = ULyudCityThings::Get(GetGameInstance()->GetWorld());
			if (StampThings && StampThings->HasStamp(O.Target))
			{
				P.Counts[I] = O.Need;
			}
		}
	}
	// Everything this stage asks for is there already (the items in the pocket, the hero in the place): stages only finish
	// while an event is handled, so without one of its own the stage stood "done but open" until some unrelated event came.
	// "settle" is no game event and no objective waits for it; whoever runs the queue next finishes the stage.
	bool bAllMet = S.Objectives.Num() > 0;
	for (int32 I = 0; I < S.Objectives.Num(); ++I)
	{
		bAllMet &= P.Counts[I] >= S.Objectives[I].Need;
	}
	if (bAllMet)
	{
		Queue.Emplace(FName(TEXT("settle")), FString(), 0);
	}
}

void ULyudQuests::FinishStage(FLyudQuestProgress& P, const FLyudQuestDef& Def)
{
	if (Def.Stages.IsEmpty())
	{
		return;
	}
	// Called from outside an event (Quest.Advance, a stage set by hand): the rewards below report "get" events, and handling
	// them right here could finish this same stage a second time or start a quest (Progress grows and P is left pointing
	// at freed memory). They wait in the queue instead, as they do when a stage finishes inside HandleEvent.
	const bool bOutsideEvent = !bHandling;
	bHandling = true;
	// a stage out of range (an old save, quests.json edited) finishes the nearest real one, so callers still move on
	P.Stage = FMath::Clamp(P.Stage, 0, Def.Stages.Num() - 1);
	const FLyudQuestStage& S = Def.Stages[P.Stage];
	if (ULyudInventory* Inv = ULyudInventory::Get(GetGameInstance()->GetWorld()))
	{
		for (const TPair<FName, int32>& G : S.GiveItems)
		{
			Inv->Add(G.Key, G.Value);
		}
		if (S.GiveRubles > 0)
		{
			Inv->Earn(S.GiveRubles);
		}
	}
	const FName Quest = Def.Id;
	if (P.Stage + 1 < Def.Stages.Num())
	{
		++P.Stage;
		OnNews.Broadcast(ELyudQuestNews::Stage, Quest);
		BeginStage(P, Def);
	}
	else
	{
		P.State = ELyudQuestState::Done;
		P.Finished = Today();
		P.Counts.Reset();
		AddEntry(FString::Printf(TEXT("quest.%s.done"), *Quest.ToString()), Quest);
		OnNews.Broadcast(ELyudQuestNews::Done, Quest);
		if (Tracked == Quest)
		{
			// the next one is chosen after the quests this stage starts: a main quest begun here is the one to show
			Tracked = NAME_None;
		}
	}
	// P may move if StartQuests adds progress records: copy the list first
	const TArray<FName> Starts = S.StartQuests;
	for (const FName& Q : Starts)
	{
		Start(Q);
	}
	if (Tracked.IsNone())
	{
		Tracked = ShownQuest();
	}
	if (bOutsideEvent)
	{
		// P is not used from here on. "settle" is no game event and no objective waits for it: it only makes the queue run.
		bHandling = false;
		if (Queue.Num() > 0)
		{
			HandleEvent(TEXT("settle"), FString(), 0);
		}
	}
}

void ULyudQuests::HandleEvent(FName Event, const FString& Target, int32 N)
{
	Queue.Add({ Event, Target, N });
	if (bHandling)
	{
		return;
	}
	TGuardValue<bool> Guard(bHandling, true);
	bool bChanged = false;
	while (Queue.Num() > 0)
	{
		const TTuple<FName, FString, int32> E = Queue[0];
		Queue.RemoveAt(0);
		UE_LOG(LogTemp, Log, TEXT("LyudQuests: event %s %s x%d"), *E.Get<0>().ToString(), *E.Get<1>(), E.Get<2>());
		// a quest that a reward begins while this event is handled does not hear the event that paid the reward
		// (the talk that ends one quest is not also the first talk of the next). Taken before the quests that start on it
		// begin: one of those may finish its first stage at once (Settle) and its reward begin yet another.
		TSet<FName> Live;
		for (const FLyudQuestProgress& QP : Progress)
		{
			if (QP.State == ELyudQuestState::Active)
			{
				Live.Add(QP.Quest);
			}
		}
		// quests that start on this event (they do hear it: a talk that begins a quest is its first stage's talk too)
		for (const FLyudQuestDef& D : Defs())
		{
			if (!D.StartEvent.IsNone() && D.StartEvent == E.Get<0>() && TargetMatches(D.StartTarget, E.Get<1>()) && State(D.Id) == ELyudQuestState::Inactive && Start(D.Id))
			{
				bChanged = true;
				Live.Add(D.Id);
			}
		}
		// the active ones' objectives (by index: a finished stage may add quests to Progress)
		for (int32 QI = 0; QI < Progress.Num(); ++QI)
		{
			if (Progress[QI].State != ELyudQuestState::Active || !Live.Contains(Progress[QI].Quest))
			{
				continue;
			}
			const FLyudQuestDef* Def = FindDef(Progress[QI].Quest);
			if (!Def || !Def->Stages.IsValidIndex(Progress[QI].Stage))
			{
				continue;
			}
			// an event a later stage waits for (a teleport, a load, a step done out of order): the stages before it count as done
			// (never a talk: a quest may send the hero back to the one who gave it, and that talk is not a step done early)
			for (int32 Later = Progress[QI].Stage + 1; Later < Def->Stages.Num() && !(E.Get<0>() == TEXT("talk")); ++Later)
			{
				// a side quest's conversation is never jumped over: what is said there is the quest (the main quest keeps the
				// old rule, its talks are steps of a walk that a teleport or a load may pass)
				if (!Def->bMain && Def->Stages[Later - 1].Objectives.ContainsByPredicate([](const FLyudQuestObjective& O) { return O.Event == TEXT("talk") || O.Event == TEXT("bring"); }))
				{
					break;
				}
				// "no_skip": a stage that must be done itself (the feeder hung in THIS yard before its visitors are counted)
				if (Def->Stages[Later - 1].bNoSkip)
				{
					break;
				}
				const bool bWanted = Def->Stages[Later].Objectives.ContainsByPredicate([&E](const FLyudQuestObjective& O)
				{
					return O.Event != TEXT("have") && EventMatches(O, E.Get<0>()) && TargetMatches(O.Target, E.Get<1>());
				});
				if (bWanted && !WaitedForBefore(*Def, Progress[QI].Stage, E.Get<0>(), E.Get<1>()))
				{
					UE_LOG(LogTemp, Log, TEXT("LyudQuests: %s skips ahead to stage %d on %s %s"), *Def->Id.ToString(), Later, *E.Get<0>().ToString(), *E.Get<1>());
					while (Progress[QI].State == ELyudQuestState::Active && Progress[QI].Stage < Later)
					{
						FinishStage(Progress[QI], *Def);
					}
					bChanged = true;
					break;
				}
			}
			if (Progress[QI].State != ELyudQuestState::Active)
			{
				continue;
			}
			const FLyudQuestStage& S = Def->Stages[Progress[QI].Stage];
			// one count per objective, whatever the save held (keeps the counts there are)
			if (Progress[QI].Counts.Num() != S.Objectives.Num())
			{
				Progress[QI].Counts.SetNumZeroed(S.Objectives.Num());
			}
			bool bAll = true;
			for (int32 I = 0; I < S.Objectives.Num(); ++I)
			{
				const FLyudQuestObjective& O = S.Objectives[I];
				int32& C = Progress[QI].Counts[I];
				const bool bWas = C >= O.Need;
				// "have" counts the pocket: items coming in count, "use" of it takes away
				const bool bHave = O.Event == TEXT("have");
				// (the pocket itself is the count for a real item: a reward's "get" still waiting in the queue when the stage began
				// was counted by BeginStage already, and would count the same item a second time; so would a late "use" take
				// away an item BeginStage never saw. A "get" reported without an item, by a test or the console, still adds.)
				const ULyudInventory* HavePocket = bHave && !O.Target.Contains(TEXT("*")) && ULyudInventory::FindDef(*O.Target) ? ULyudInventory::Get(GetGameInstance()->GetWorld()) : nullptr;
				if ((EventMatches(O, E.Get<0>()) || (bHave && E.Get<0>() == TEXT("get"))) && TargetMatches(O.Target, E.Get<1>()))
				{
					const int32 InPocket = HavePocket ? HavePocket->Count(*O.Target) : 0;
					C = InPocket > 0 ? InPocket : C + E.Get<2>();
					bChanged = true;
				}
				else if (bHave && E.Get<0>() == TEXT("use") && TargetMatches(O.Target, E.Get<1>()))
				{
					C = HavePocket ? HavePocket->Count(*O.Target) : FMath::Max(0, C - E.Get<2>());
					bChanged = true;
				}
				// "bring <item>@<Npc>": a talk with that person while the pocket holds Need of the item hands them over
				if (O.Event == TEXT("bring") && E.Get<0>() == TEXT("talk") && C < O.Need)
				{
					FString BringItem, BringTo;
					ULyudInventory* Pocket = ULyudInventory::Get(GetGameInstance()->GetWorld());
					if (O.Target.Split(TEXT("@"), &BringItem, &BringTo) && BringTo == E.Get<1>() && Pocket && Pocket->Count(*BringItem) >= O.Need)
					{
						Pocket->Remove(*BringItem, O.Need);      // (its "use" event waits in the queue)
						// shown: his hand holds it out to the one he talks to and it passes into theirs (only the look)
						if (ULyudHandOff* HandOff = ULyudHandOff::Get(GetGameInstance()->GetWorld()))
						{
							HandOff->HeroGives(nullptr, FName(*BringItem));
						}
						C = O.Need;
						bChanged = true;
					}
				}
				if (!bWas && C >= O.Need && S.Objectives.Num() > 1)
				{
					OnNews.Broadcast(ELyudQuestNews::Objective, Def->Id);
				}
				bAll &= C >= O.Need;
			}
			if (bAll)
			{
				FinishStage(Progress[QI], *Def);
				bChanged = true;
				// the stage that begins may be met already by what the hero has: finish it now
				Settle(Def->Id);
			}
		}
	}
	if (bChanged)
	{
		OnChanged.Broadcast();
	}
}

void ULyudQuests::Advance(FName Quest)
{
	FLyudQuestProgress* P = Progress.FindByPredicate([Quest](const FLyudQuestProgress& X) { return X.Quest == Quest; });
	const FLyudQuestDef* Def = FindDef(Quest);
	if (P && Def && P->State == ELyudQuestState::Active && !Def->Stages.IsEmpty())
	{
		FinishStage(*P, *Def);
		OnChanged.Broadcast();
	}
}

bool ULyudQuests::SetStage(FName Quest, const FString& Stage)
{
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!Def || Def->Stages.IsEmpty())
	{
		return false;
	}
	const bool bDone = Stage == TEXT("done");
	int32 Index = Def->Stages.Num() - 1;
	if (!bDone)
	{
		Index = Def->Stages.IndexOfByPredicate([&Stage](const FLyudQuestStage& S) { return S.Id.ToString() == Stage; });
		if (Index == INDEX_NONE && Stage.IsNumeric())
		{
			Index = FCString::Atoi(*Stage);
		}
		if (!Def->Stages.IsValidIndex(Index))
		{
			return false;
		}
	}
	{
		FLyudQuestProgress& P = ProgressOf(Quest);
		if (P.State == ELyudQuestState::Inactive)
		{
			P.Started = Today();
		}
		P.State = ELyudQuestState::Active;
		P.Stage = Index;
		P.Finished = FDateTime();
		Tracked = Quest;
		if (bDone)
		{
			// may begin other quests (the stage's reward): P is not used after it
			FinishStage(P, *Def);
		}
		else
		{
			OnNews.Broadcast(ELyudQuestNews::Stage, Quest);
			BeginStage(P, *Def);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("LyudQuests: %s set to stage %s"), *Quest.ToString(), *Stage);
	OnChanged.Broadcast();
	// a stage set by hand that what the hero has already meets (BeginStage queued a "settle"): finished now, as Start does,
	// not left "done but open" until some unrelated event comes
	if (!bHandling && Queue.Num() > 0)
	{
		HandleEvent(TEXT("settle"), FString(), 0);
	}
	return true;
}

FName ULyudQuests::StageId(FName Quest) const
{
	const FLyudQuestProgress* P = FindProgress(Quest);
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!P || !Def || P->State == ELyudQuestState::Inactive)
	{
		return NAME_None;
	}
	if (P->State == ELyudQuestState::Done)
	{
		// made once: asked for every remark each second
		static const FName Done(TEXT("done"));
		return Done;
	}
	return Def->Stages.IsValidIndex(P->Stage) ? Def->Stages[P->Stage].Id : NAME_None;
}

FName ULyudQuests::TalkStage(FName Quest, const FString& Npc) const
{
	const FName Now = StageId(Quest);
	if (!Now.IsNone())
	{
		// a stage that waits for something to be brought to this person, and the pocket hasn't got it: "<stage>_empty"
		for (const TPair<const FLyudQuestObjective*, int32>& O : CurrentObjectives(Quest))
		{
			FString BringItem, BringTo;
			if (O.Key->Event == TEXT("bring") && O.Value < O.Key->Need && O.Key->Target.Split(TEXT("@"), &BringItem, &BringTo) && BringTo == Npc)
			{
				const ULyudInventory* Pocket = ULyudInventory::Get(GetGameInstance()->GetWorld());
				if (!Pocket || Pocket->Count(*BringItem) < O.Key->Need)
				{
					return FName(*(Now.ToString() + TEXT("_empty")));
				}
			}
		}
		return Now;
	}
	const FLyudQuestDef* Def = FindDef(Quest);
	if (Def && Def->Stages.Num() > 0 && Def->StartEvent == TEXT("talk") && TargetMatches(Def->StartTarget, Npc))
	{
		return Def->Stages[0].Id;
	}
	return NAME_None;
}

bool ULyudQuests::TalkMoves(FName Quest, const FString& Npc) const
{
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!Def || Def->Stages.IsEmpty())
	{
		return false;
	}
	if (State(Quest) == ELyudQuestState::Inactive)
	{
		// as HandleEvent begins quests: the start event itself, no alternatives
		return Def->StartEvent == TEXT("talk") && TargetMatches(Def->StartTarget, Npc);
	}
	const ULyudInventory* Pocket = nullptr;
	for (const TPair<const FLyudQuestObjective*, int32>& O : CurrentObjectives(Quest))
	{
		if (O.Value >= O.Key->Need)
		{
			continue;
		}
		if (EventMatches(*O.Key, FName(TEXT("talk"))) && TargetMatches(O.Key->Target, Npc))
		{
			return true;
		}
		FString BringItem, BringTo;
		if (O.Key->Event == TEXT("bring") && O.Key->Target.Split(TEXT("@"), &BringItem, &BringTo) && BringTo == Npc)
		{
			Pocket = Pocket ? Pocket : ULyudInventory::Get(GetGameInstance()->GetWorld());
			if (Pocket && Pocket->Count(*BringItem) >= O.Key->Need)
			{
				return true;
			}
		}
	}
	return false;
}

void ULyudQuests::DevJump(FName Quest, int32 Stage)
{
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!Def || !Def->Stages.IsValidIndex(Stage))
	{
		return;
	}
	FLyudQuestProgress& P = ProgressOf(Quest);
	const bool bWasActive = P.State == ELyudQuestState::Active;
	P.State = ELyudQuestState::Active;
	P.Stage = Stage;
	P.Finished = FDateTime();
	if (!bWasActive)
	{
		P.Started = Today();
	}
	Tracked = Quest;
	OnNews.Broadcast(bWasActive ? ELyudQuestNews::Stage : ELyudQuestNews::Started, Quest);
	BeginStage(P, *Def);
	OnChanged.Broadcast();
	// (P is not used from here on) a stage jumped to that the pocket or the place already meets finishes now, as after Start
	if (!bHandling && Queue.Num() > 0)
	{
		HandleEvent(TEXT("settle"), FString(), 0);
	}
}

void ULyudQuests::DevForget(FName Quest)
{
	Progress.RemoveAll([Quest](const FLyudQuestProgress& X) { return X.Quest == Quest; });
	if (Tracked == Quest)
	{
		Tracked = NAME_None;
		Tracked = ShownQuest();
	}
	OnChanged.Broadcast();
}

void ULyudQuests::UpdatePosition(const UObject* WorldContext, const FVector& P, bool bOnFoot)
{
	const FVector2D M = Frame().FromWorld(P);
	// the footpaths walked: each point passed within TrailReach is inked on the map (a cheap box test per trail first); a bird
	// flying over a path has not walked it
	static const TArray<FLyudMapTrail> NoTrails;
	for (const FLyudMapTrail& T : bOnFoot ? Trails() : NoTrails)
	{
		FBox2D Box(T.Pts);
		if (!Box.ExpandBy(TrailReach).IsInside(M))
		{
			continue;
		}
		FString& W = Walked.FindOrAdd(T.Id);
		if (W.Len() != T.Pts.Num())
		{
			W = FString::ChrN(T.Pts.Num(), TCHAR('0'));
		}
		for (int32 I = 0; I < T.Pts.Num(); ++I)
		{
			if (W[I] != TCHAR('1') && FVector2D::DistSquared(M, T.Pts[I]) < FMath::Square(TrailReach))
			{
				W[I] = TCHAR('1');
			}
		}
	}
	for (const FLyudMapPlace& Place : Places())
	{
		if (Place.Radius <= 0.f)
		{
			continue;
		}
		// in by the radius, out again only a little further (no flicker on the edge)
		const double D2 = FVector2D::DistSquared(M, Place.At);
		if (D2 > FMath::Square(Place.Radius * 1.15f))
		{
			Inside.Remove(Place.Id);
			continue;
		}
		if (D2 > FMath::Square(Place.Radius) || Inside.Contains(Place.Id))
		{
			continue;
		}
		Inside.Add(Place.Id);
		if (!Found.Contains(Place.Id))
		{
			Found.Add(Place.Id);
			AddEntry(TEXT("ui.journal.found"), NAME_None, { TEXT("@place.") + Place.Id.ToString() + TEXT(".name") });
			OnNews.Broadcast(ELyudQuestNews::Place, Place.Id);
			OnChanged.Broadcast();
		}
		HandleEvent(TEXT("reach"), Place.Id.ToString(), 1);
		// the diary's day hears of it too (topics place, lighthouse, brook, cablecar): Notify does that for every other event
		ULyudDayLog::NoteEvent(WorldContext, TEXT("reach"), Place.Id.ToString(), 1);
	}
}

FName ULyudQuests::ShownQuest() const
{
	if (!Tracked.IsNone() && State(Tracked) == ELyudQuestState::Active)
	{
		return Tracked;
	}
	FName Any;
	for (const FLyudQuestProgress& P : Progress)
	{
		if (P.State == ELyudQuestState::Active)
		{
			const FLyudQuestDef* D = FindDef(P.Quest);
			if (D && D->bMain)
			{
				return P.Quest;
			}
			if (Any.IsNone())
			{
				Any = P.Quest;
			}
		}
	}
	return Any;
}

TArray<TPair<const FLyudQuestObjective*, int32>> ULyudQuests::CurrentObjectives(FName Quest) const
{
	TArray<TPair<const FLyudQuestObjective*, int32>> Out;
	const FLyudQuestProgress* P = FindProgress(Quest);
	const FLyudQuestDef* Def = FindDef(Quest);
	if (!P || !Def || P->State != ELyudQuestState::Active || !Def->Stages.IsValidIndex(P->Stage))
	{
		return Out;
	}
	const FLyudQuestStage& S = Def->Stages[P->Stage];
	for (int32 I = 0; I < S.Objectives.Num(); ++I)
	{
		Out.Add({ &S.Objectives[I], P->Counts.IsValidIndex(I) ? P->Counts[I] : 0 });
	}
	return Out;
}

// --- dev commands ---
static FAutoConsoleCommandWithWorldAndArgs GQuestEvent(TEXT("Quest.Event"), TEXT("Quest.Event <event> [target] [n]: reports a game event to the quests"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 0)
		{
			ULyudQuests::Notify(World, *Args[0], Args.Num() > 1 ? Args[1] : FString(), Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GQuestStart(TEXT("Quest.Start"), TEXT("Quest.Start <quest id>: begins a quest"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudQuests* Q = ULyudQuests::Get(World); Q && Args.Num() > 0)
		{
			Q->Start(*Args[0]);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GQuestAdvance(TEXT("Quest.Advance"), TEXT("Quest.Advance <quest id>: finishes the quest's current stage"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudQuests* Q = ULyudQuests::Get(World); Q && Args.Num() > 0)
		{
			Q->Advance(*Args[0]);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GQuestSetStage(TEXT("Quest.SetStage"), TEXT("Quest.SetStage <quest id> <stage id | index | done>: puts a quest on a stage at once (begins it if it has not begun)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudQuests* Q = ULyudQuests::Get(World); Q && Args.Num() > 1)
		{
			const bool bOk = Q->SetStage(*Args[0], Args[1]);
			UE_LOG(LogTemp, Warning, TEXT("QUESTTEST set %s %s: %s"), *Args[0], *Args[1], bOk ? TEXT("ok") : TEXT("no such quest or stage"));
		}
	}));

static FAutoConsoleCommand GQuestList(TEXT("Quest.List"), TEXT("Quest.List: logs every quest with its stages and what each objective waits for (QUESTTEST lines)"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		for (const FLyudQuestDef& D : ULyudQuests::Defs())
		{
			for (int32 I = 0; I < D.Stages.Num(); ++I)
			{
				FString Objs;
				for (const FLyudQuestObjective& O : D.Stages[I].Objectives)
				{
					Objs += FString::Printf(TEXT(" [%s: %s %s x%d]"), *O.Id.ToString(), *O.Event.ToString(), *O.Target, O.Need);
				}
				UE_LOG(LogTemp, Warning, TEXT("QUESTTEST %s %d %s%s"), *D.Id.ToString(), I, *D.Stages[I].Id.ToString(), *Objs);
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GQuestReset(TEXT("Quest.Reset"), TEXT("Quest.Reset: the quests as a new game starts them"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudQuests* Q = ULyudQuests::Get(World))
		{
			Q->Reset();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GQuestDump(TEXT("Quest.Dump"), TEXT("Quest.Dump [entries]: logs every quest's state, or every journal entry's key in order (QUESTTEST lines)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const ULyudQuests* Q = ULyudQuests::Get(World);
		if (!Q)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0] == TEXT("entries"))
		{
			for (int32 EI = 0; EI < Q->Entries.Num(); ++EI)
			{
				UE_LOG(LogTemp, Warning, TEXT("QUESTTEST entry %d %s (%s)"), EI, *Q->Entries[EI].Key, *Q->Entries[EI].Quest.ToString());
			}
			return;
		}
		for (const FLyudQuestDef& D : ULyudQuests::Defs())
		{
			const FLyudQuestProgress* P = Q->FindProgress(D.Id);
			FString Objs;
			for (const TPair<const FLyudQuestObjective*, int32>& O : Q->CurrentObjectives(D.Id))
			{
				Objs += FString::Printf(TEXT(" %s=%d/%d"), *O.Key->Id.ToString(), O.Value, O.Key->Need);
			}
			UE_LOG(LogTemp, Warning, TEXT("QUESTTEST %s state %d stage %d%s"), *D.Id.ToString(), P ? (int32)P->State : 0, P ? P->Stage : -1, *Objs);
		}
		UE_LOG(LogTemp, Warning, TEXT("QUESTTEST entries %d found %d tracked %s"), Q->Entries.Num(), Q->Found.Num(), *Q->Tracked.ToString());
	}));

namespace
{
	// developer mode: every designed footpath inked on the map as walked, or none (docs/south.md "The first walk")
	bool AllTrailsWalked(UWorld* W)
	{
		const ULyudQuests* Q = ULyudQuests::Get(W);
		if (!Q || ULyudQuests::Trails().Num() == 0)
		{
			return false;
		}
		for (const FLyudMapTrail& T : ULyudQuests::Trails())
		{
			const FString* S = Q->Walked.Find(T.Id);
			if (!S || S->Len() != T.Pts.Num() || S->Contains(TEXT("0")))
			{
				return false;
			}
		}
		return true;
	}
	LyudDev::FAutoAction GTrailsWalked(TEXT("south.trails_walked"), TEXT("south"), TEXT("dev.action.south.trails_walked"),
		[](UWorld* W)
		{
			ULyudQuests* Q = ULyudQuests::Get(W);
			if (!Q)
			{
				return;
			}
			const bool bOn = AllTrailsWalked(W);
			Q->Walked.Reset();
			if (!bOn)
			{
				for (const FLyudMapTrail& T : ULyudQuests::Trails())
				{
					Q->Walked.Add(T.Id, FString::ChrN(T.Pts.Num(), TCHAR('1')));
				}
			}
			Q->OnChanged.Broadcast();
		},
		[](UWorld* W) { return AllTrailsWalked(W); });
}

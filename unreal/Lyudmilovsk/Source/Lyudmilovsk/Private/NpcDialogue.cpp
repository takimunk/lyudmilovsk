#include "NpcDialogue.h"
#include "LyudSlate.h"
#include "Audio/LyudSoundscape.h"
#include "UI/LyudQuests.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/PlatformProperties.h"
#include "Birds/BirdPawn.h"
#include "BoothOwner.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroSeat.h"
#include "HeroReachComponent.h"
#include "LyudInventory.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Sky/LyudSky.h"
#include "Weather/LyudWeather.h"
#include "Components/AudioComponent.h"
#include "People/LyudBodyAnim.h"
#include "People/TownTalk.h"
#include "Sound/SoundBase.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Brushes/SlateColorBrush.h"
#include "UI/LyudUIStyle.h"
#include "UI/LyudHudLayout.h"
#include "UI/SLyudFade.h"
#include "UI/LyudLeaveKey.h"

// ---------------------------------------------------------------------------------------------------
// The dialogue file

namespace
{
	// "hero.owner_first.2" -> line.hero.owner_first.2, said by the player
	FNpcLine ParseLine(FString S)
	{
		S.TrimStartAndEndInline();
		FNpcLine Line;
		Line.bHero = S.StartsWith(TEXT("hero."));
		Line.Key = TEXT("line.") + S;
		int32 Dot = INDEX_NONE;
		Line.Speaker = S.FindChar(TEXT('.'), Dot) ? FName(*S.Left(Dot)) : FName();
		Line.VoiceName = FName(*(TEXT("V_") + Line.Key.Replace(TEXT("."), TEXT("_"))));
		return Line;
	}

	TArray<FNpcLine> ParseExchange(const FString& S)
	{
		TArray<FString> Parts;
		S.ParseIntoArray(Parts, TEXT("|"));
		TArray<FNpcLine> Out;
		for (const FString& P : Parts)
		{
			Out.Add(ParseLine(P));
		}
		return Out;
	}
}

void UNpcDialogueSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Reload();
	// TalkCounts goes into every save under "NpcDialogue"
	if (ULyudSaveSubsystem* Saves = Collection.InitializeDependency<ULyudSaveSubsystem>())
	{
		Saves->RegisterSaveObject(TEXT("NpcDialogue"), this);
		// this outlives the level: a new game (and a load, before the save's counts go in) starts with nobody met, not with
		// the talks of the game left
		Saves->OnNewGame.AddWeakLambda(this, [this]() { TalkCounts.Reset(); });
		Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { TalkCounts.Reset(); });
	}
}

void UNpcDialogueSubsystem::Reload()
{
	Characters.Reset();
	DialogueSpeakers.Reset();
	// the voices are noted again too: lines imported since the last level start come in
	bVoicesIndexed = false;
	// an exchange as read, its speakers noted
	const auto Parse = [this](const FString& Text)
	{
		TArray<FNpcLine> Exchange = ParseExchange(Text);
		for (const FNpcLine& Said : Exchange)
		{
			DialogueSpeakers.Add(Said.Speaker);
		}
		return Exchange;
	};
	const FString Path = FPaths::ProjectContentDir() / TEXT("Dialogue/npc_dialogue.txt");
	TArray<FString> FileLines;
	if (!FFileHelper::LoadFileToStringArray(FileLines, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("NpcDialogue: no %s"), *Path);
		return;
	}
	FNpcLines* Current = nullptr;
	for (FString Raw : FileLines)
	{
		Raw.TrimStartAndEndInline();
		if (Raw.IsEmpty() || Raw.StartsWith(TEXT("#")))
		{
			continue;
		}
		if (Raw.StartsWith(TEXT("[")) && Raw.EndsWith(TEXT("]")))
		{
			const FString Id = Raw.Mid(1, Raw.Len() - 2).TrimStartAndEnd();
			Current = &Characters.Add(FName(Id));
			Current->NameKey = FString::Printf(TEXT("npc.%s.name"), *Id.ToLower());
			Current->RoleKey = FString::Printf(TEXT("npc.%s.role"), *Id.ToLower());
			continue;
		}
		FString Key, Value;
		if (!Current || !Raw.Split(TEXT("="), &Key, &Value))
		{
			continue;
		}
		Key.TrimStartAndEndInline();
		Value.TrimStartAndEndInline();
		if (Key == TEXT("first"))
		{
			Current->First.Append(Parse(Value));
		}
		else if (Key == TEXT("again"))
		{
			Current->Again.Add(Parse(Value));
		}
		else if (Key.StartsWith(TEXT("sun.")))
		{
			Current->Sun.Add(FName(Key.Mid(4)), Parse(Value));
		}
		else if (Key.StartsWith(TEXT("quest.")) || Key.StartsWith(TEXT("aside.")))
		{
			const bool bAside = Key.StartsWith(TEXT("aside."));
			// quest.<quest>.<stage>[,<stage>...] = the talk while the quest is on one of these stages; ....again = later talks there
			TArray<FString> Parts;
			Key.ParseIntoArray(Parts, TEXT("."));
			if (Parts.Num() < 3)
			{
				UE_LOG(LogTemp, Warning, TEXT("NpcDialogue: '%s' needs quest.<quest>.<stage>"), *Key);
				continue;
			}
			const FName Quest(*Parts[1]);
			TArray<FString> StageNames;
			Parts[2].ParseIntoArray(StageNames, TEXT(","));
			TArray<FName> Stages;
			for (FString& StageName : StageNames)
			{
				StageName.TrimStartAndEndInline();
				Stages.Add(FName(*StageName));
			}
			// ....if.<cond>[+<cond>] = a variant of the talk for when the conditions hold (QuestTalkHolds)
			TArray<FString> When;
			int32 Tail = 3;
			if (Parts.Num() > 4 && Parts[3] == TEXT("if"))
			{
				// a condition may hold dots itself (flag:remark.<id>): everything up to a last ".again"
				int32 CondEnd = Parts.Num();
				if (Parts.Last() == TEXT("again"))
				{
					--CondEnd;
				}
				FString Conds = Parts[4];
				for (int32 Part = 5; Part < CondEnd; ++Part)
				{
					Conds += TEXT(".") + Parts[Part];
				}
				Conds.ParseIntoArray(When, TEXT("+"));
				Tail = CondEnd;
			}
			FNpcQuestTalk* Talk = Current->QuestTalks.FindByPredicate([&Quest, &Stages, &When, bAside](const FNpcQuestTalk& T) { return T.Quest == Quest && T.Stages == Stages && T.When == When && T.bAside == bAside; });
			if (!Talk)
			{
				Talk = &Current->QuestTalks.AddDefaulted_GetRef();
				Talk->Quest = Quest;
				Talk->Stages = Stages;
				Talk->When = When;
				Talk->bAside = bAside;
			}
			if (Parts.Num() > Tail && Parts[Tail] == TEXT("again"))
			{
				Talk->Again.Add(Parse(Value));
			}
			else
			{
				Talk->Lines = Parse(Value);
			}
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NpcDialogue: %d characters from %s"), Characters.Num(), *Path);
}

void UNpcDialogueSubsystem::IndexVoices()
{
	const FString& Lang = LyudText::Language();
	if (bVoicesIndexed && VoiceLanguage == Lang)
	{
		return;
	}
	bVoicesIndexed = false;
	VoiceLanguage = Lang;
	VoicedLines.Reset();
	VoicedSpeakers.Reset();
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Registry)
	{
		return;
	}
	// what is imported under /Game/Voice/<lang> (V_line_<speaker>_<scene>_<n>), as the soundscape indexes /Game/Audio:
	// one registry query per language, no asset loaded
	const FString Folder = TEXT("/Game/Voice/") + Lang;
	TArray<FAssetData> Assets;
	Registry->GetAssetsByPath(FName(*Folder), Assets, true);
	// an uncooked -game (bench, soak, offscreen tests) may ask before the registry's background scan reached the folder:
	// scan it once (a cooked game has the whole registry from the start)
	bool bScanned = false;
	if ((Assets.IsEmpty() || Registry->IsLoadingAssets()) && !GIsEditor && !FPlatformProperties::RequiresCookedData())
	{
		bScanned = true;
		Registry->ScanPathsSynchronous({ Folder });
		Assets.Reset();
		Registry->GetAssetsByPath(FName(*Folder), Assets, true);
	}
	// an editor still scanning at a play's start: not trusted, nothing is held back; tried again at the next talk
	if (!bScanned && Registry->IsLoadingAssets())
	{
		return;
	}
	const FString Prefix(TEXT("V_line_"));
	VoicedLines.Reserve(Assets.Num());
	for (const FAssetData& Asset : Assets)
	{
		VoicedLines.Add(Asset.AssetName);
		// whose line: the longest speaker of the dialogue file that the name starts with (sato_kei, not a "sato")
		const FString Name = Asset.AssetName.ToString();
		if (!Name.StartsWith(Prefix, ESearchCase::CaseSensitive))
		{
			continue;
		}
		FName Whose;
		int32 Under = Name.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Prefix.Len());
		while (Under != INDEX_NONE)
		{
			const FName Candidate(*Name.Mid(Prefix.Len(), Under - Prefix.Len()), FNAME_Find);
			if (!Candidate.IsNone() && DialogueSpeakers.Contains(Candidate))
			{
				Whose = Candidate;
			}
			Under = Name.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Under + 1);
		}
		if (!Whose.IsNone())
		{
			VoicedSpeakers.Add(Whose);
		}
	}
	bVoicesIndexed = true;
	UE_LOG(LogTemp, Log, TEXT("NpcDialogue: %d voiced lines in %s, %d of the dialogue's speakers voiced"), VoicedLines.Num(), *Folder, VoicedSpeakers.Num());
}

bool UNpcDialogueSubsystem::Unheard(const TArray<FNpcLine>& Exchange, bool bVoicedPerson) const
{
	if (!bVoicesIndexed)
	{
		return false;
	}
	for (const FNpcLine& Said : Exchange)
	{
		// the hero's words are voiced only where the person answering is: with a text-only person his are text too
		if (Said.bHero && !bVoicedPerson)
		{
			continue;
		}
		if (VoicedSpeakers.Contains(Said.Speaker) && !VoicedLines.Contains(Said.VoiceName))
		{
			return true;
		}
	}
	return false;
}

const TArray<FNpcLine>& UNpcDialogueSubsystem::HeardInTurn(const TArray<TArray<FNpcLine>>& Pool, int32 Turn, bool bVoicedPerson) const
{
	int32 Heard = 0;
	for (const TArray<FNpcLine>& Exchange : Pool)
	{
		Heard += Unheard(Exchange, bVoicedPerson) ? 0 : 1;
	}
	// none heard (a pool written but not voiced yet) or all: the turn as written, never no talk at all
	if (Heard == 0 || Heard == Pool.Num())
	{
		return Pool[Turn % Pool.Num()];
	}
	int32 Want = Turn % Heard;
	for (const TArray<FNpcLine>& Exchange : Pool)
	{
		if (!Unheard(Exchange, bVoicedPerson))
		{
			if (Want == 0)
			{
				return Exchange;
			}
			--Want;
		}
	}
	return Pool[Turn % Pool.Num()];
}

static TAutoConsoleVariable<int32> CVarOvercast(TEXT("lyud.Overcast"), 0,
	TEXT("1: the sky counts as overcast for what people say about the sun (until there is weather)"));

FName UNpcDialogueSubsystem::NpcSunState(const UWorld* World)
{
	TActorIterator<ALyudSky> Sky(const_cast<UWorld*>(World));
	if (!Sky)
	{
		return NAME_None;
	}
	const float Altitude = Sky->SunAltitude();
	if (Altitude < -4.f)
	{
		return TEXT("night");
	}
	// a grey sky by the weather, as the town's barks see it (LyudBarks::SunState: cloud over 0.75), or by the switch
	const ULyudWeatherSubsystem* NpcWeather = ULyudWeatherSubsystem::Get(World);
	if (CVarOvercast.GetValueOnGameThread() > 0 || (NpcWeather && NpcWeather->GetSky().Cloud > 0.75f))
	{
		return TEXT("cloudy");
	}
	return Altitude < 10.f ? TEXT("low") : TEXT("day");
}

/** Do a quest talk's conditions hold now (npc_dialogue.txt "quest.<quest>.<stages>.if.<cond>+<cond>")? */
static bool QuestTalkHolds(const UObject* WorldContext, const ULyudQuests& Quests, const TArray<FString>& When, FName SunState)
{
	for (const FString& Cond : When)
	{
		FString Kind, Arg;
		if (!Cond.Split(TEXT(":"), &Kind, &Arg))
		{
			// night, low, day, cloudy: what the sun is doing
			if (FName(*Cond) != SunState)
			{
				return false;
			}
			continue;
		}
		bool bHolds = false;
		if (Kind == TEXT("have") || Kind == TEXT("no"))
		{
			const ULyudInventory* Pocket = ULyudInventory::Get(WorldContext);
			const bool bHas = Pocket && Pocket->Count(FName(*Arg)) > 0;
			bHolds = (Kind == TEXT("have")) == bHas;
		}
		else if (Kind == TEXT("done"))
		{
			bHolds = Quests.State(FName(*Arg)) == ELyudQuestState::Done;
		}
		else if (Kind == TEXT("on"))
		{
			bHolds = Quests.State(FName(*Arg)) == ELyudQuestState::Active;
		}
		else if (Kind == TEXT("flag"))
		{
			bHolds = Quests.HasFlag(FName(*Arg));
		}
		if (!bHolds)
		{
			return false;
		}
	}
	return true;
}

/** A quest talk's own count in TalkCounts, apart from the everyday talks: "<Id>/<quest>.<first stage>[?<conditions>]". */
static FName QuestTalkCountKey(FName Id, const FNpcQuestTalk& T)
{
	FString CountName = FString::Printf(TEXT("%s/%s%s.%s"), *Id.ToString(), T.bAside ? TEXT("aside.") : TEXT(""), *T.Quest.ToString(), *T.Stages[0].ToString());
	if (T.When.Num() > 0)
	{
		CountName += TEXT("?") + FString::Join(T.When, TEXT("+"));
	}
	return FName(*CountName);
}

TArray<FNpcLine> UNpcDialogueSubsystem::StartTalk(FName Id, FName SunState)
{
	const FNpcLines* Npc = Characters.Find(Id);
	if (!Npc)
	{
		return {};
	}
	// which lines are voiced in this language (once per language: a switch of language is noted here); the person's id is
	// their speaker name (Zotov_lev: zotov_lev; FName compares without case)
	IndexVoices();
	const bool bVoicedPerson = VoicedSpeakers.Contains(Id);
	// a quest's talk (quest.<quest>.<stage> in npc_dialogue.txt) comes before everything else; which stage the quest is on
	// is read before the talk is reported, because the talk itself may finish that stage
	const FNpcQuestTalk* QuestTalk = nullptr;
	if (const ULyudQuests* Quests = ULyudQuests::Get(this))
	{
		// what is said after a quest is said once (unless it has .again lines): then it stands in nobody's way
		const FName DoneStage(TEXT("done"));
		// a bystander's aside is said through once, and never before their first conversation
		const bool bMet = TalkCounts.FindRef(Id) > 0 || Npc->First.Num() == 0;
		const auto Spent = [this, Id, DoneStage, bMet](const FNpcQuestTalk& T)
		{
			if (T.Stages.Num() == 0)
			{
				return true;
			}
			const int32 Said = TalkCounts.FindRef(QuestTalkCountKey(Id, T));
			if (T.bAside)
			{
				return !bMet || Said > T.Again.Num();
			}
			// a variant without .again lines is a word for the moment, said once: then the plain talk and its hints go on
			return T.Again.Num() == 0 && Said > 0 && (T.When.Num() > 0 || T.Stages.Contains(DoneStage));
		};
		// the talk of a quest's live stage first, wherever it is written; asides and after-talks last. Of the live ones, a
		// quest that this very talk moves on (ULyudQuests::TalkMoves: its ask, its "tell", the thing handed over) comes
		// before one whose stage only waits for something else: a hint said there instead left the step done unheard
		for (int32 Pass = 0; Pass < 3 && !QuestTalk; ++Pass)
		{
			for (const FNpcQuestTalk& T : Npc->QuestTalks)
			{
				if ((Pass < 2) != (!T.bAside && !T.Stages.Contains(DoneStage)))
				{
					continue;
				}
				if (Pass == 0 && !Quests->TalkMoves(T.Quest, Id.ToString()))
				{
					continue;
				}
				const FName Stage = Quests->TalkStage(T.Quest, Id.ToString());
				if (!Stage.IsNone() && T.Stages.Contains(Stage) && T.Lines.Num() > 0 && !Spent(T) && QuestTalkHolds(this, *Quests, T.When, SunState))
				{
					QuestTalk = &T;
					break;
				}
			}
		}
		// a variant whose conditions hold is said rather than the plain talk of the same quest and stage, wherever it is written
		if (QuestTalk && QuestTalk->When.Num() == 0)
		{
			const FName Stage = Quests->TalkStage(QuestTalk->Quest, Id.ToString());
			for (const FNpcQuestTalk& T : Npc->QuestTalks)
			{
				if (T.Quest == QuestTalk->Quest && T.bAside == QuestTalk->bAside && T.When.Num() > 0 && T.Stages.Contains(Stage) && T.Lines.Num() > 0 && !Spent(T) && QuestTalkHolds(this, *Quests, T.When, SunState))
				{
					QuestTalk = &T;
					break;
				}
			}
		}
	}
	// the everyday talks are counted only when one is said: a quest's talk does not use up the person's first words
	const int32 Held = TalkCounts.FindRef(Id);
	ULyudQuests::Notify(this, TEXT("talk"), Id.ToString());
	if (QuestTalk && QuestTalk->Lines.Num() > 0)
	{
		const FName CountKey = QuestTalkCountKey(Id, *QuestTalk);
		const int32 QuestHeld = TalkCounts.FindOrAdd(CountKey)++;
		if (QuestHeld > 0 && QuestTalk->Again.Num() > 0)
		{
			return QuestTalk->Again[(QuestHeld - 1) % QuestTalk->Again.Num()];
		}
		// what is said after a quest is said once; then the everyday talks go on
		if (QuestHeld == 0 || !QuestTalk->Stages.Contains(FName(TEXT("done"))))
		{
			return QuestTalk->Lines;
		}
	}
	TalkCounts.FindOrAdd(Id) = Held + 1;
	if (Held == 0 && Npc->First.Num() > 0)
	{
		return Npc->First;
	}
	if (Npc->Again.Num() == 0)
	{
		return Npc->First;
	}
	// every third later talk, if they have something to say about what the sun is doing now (quietly, not every time)
	// a word about the sun does not use up an exchange: the exchanges still come in turn, none left out
	const FName SunCountKey(*(Id.ToString() + TEXT("/sun")));
	if (Held % 3 == 2)
	{
		// (a word about the sun a voiced speaker has no recording of yet is left out: the exchange in turn instead)
		const TArray<FNpcLine>* SunLines = Npc->Sun.Find(SunState);
		if (SunLines && !Unheard(*SunLines, bVoicedPerson))
		{
			TalkCounts.FindOrAdd(SunCountKey)++;
			return *SunLines;
		}
	}
	// later talks go through the exchanges in turn (the first talk did not use one); a voiced speaker's turn goes over
	// the exchanges that are voiced in this language
	const int32 Skip = Npc->First.Num() > 0 ? 1 : 0;
	return HeardInTurn(Npc->Again, FMath::Max(0, Held - Skip - TalkCounts.FindRef(SunCountKey)), bVoicedPerson);
}

// ---------------------------------------------------------------------------------------------------
// What the overlay shows, filled by the director every frame

struct FNpcTalkView
{
	struct FLabel
	{
		FVector2D Pixel;   // viewport pixels
		FText Name;
		FText Role;
		bool bTarget = false;
		float Alpha = 1.f;
		/** From the camera, cm: the nearer label wins a place over the farther (SNpcLabels). */
		float Dist = 0.f;
		/** Always shown: the one in front of you or the one talked to (never left out for room or the cap). */
		bool bKeep = false;
	};

	FVector2D ViewportSize = FVector2D(1, 1);
	TArray<FLabel> Labels;

	/** A person's name and role as last looked up: labels are filled every frame, the words change only with the language. */
	struct FWords
	{
		const FString* Language = nullptr;
		FText Name;
		FText Role;
	};
	TMap<FName, FWords> Words;

	/** The talk hint under the target's label, kept per language for the same reason. */
	const FString* HintLanguage = nullptr;
	FText HintText;

	bool bTalking = false;
	FText Speaker;
	bool bHeroSpeaks = false;
	FText Text;
	/** "E — дальше" split for its key cap: the key, the words. */
	FText HintKey;
	FText HintWords;
	/** "2 / 5": the line of the talk. */
	FText Count;
	/** When the talk ended (FPlatformTime): the panel fades out over PanelFadeOut with the last line on it. */
	double ClosedAt = -1.0;
	/** The panel's fade, played again on every new line. */
	TWeakPtr<SLyudFade> LineFade;
};

namespace
{
	const FLinearColor NpcDialogueWarm(1.f, 0.78f, 0.45f);
	const FLinearColor NpcDialoguePaper(0.96f, 0.94f, 0.9f);
	const FLinearColor NpcDialogueShade(0.f, 0.f, 0.f, 0.62f);
	/** The talk panel goes in this long when the talk ends, s. */
	const double PanelFadeOut = 0.22;
	/** At most this many name plates at once (the nearest; the one in front of you and the one you talk to always). */
	const int32 MaxLabels = 5;

	/** How much of the talk panel shows: all while talking, then fading out with its last line. */
	float NpcPanelAlpha(const FNpcTalkView& V)
	{
		if (V.bTalking)
		{
			return 1.f;
		}
		const double Since = V.ClosedAt < 0.0 ? PanelFadeOut : FPlatformTime::Seconds() - V.ClosedAt;
		const float T = FMath::Clamp(1.f - (float)(Since / PanelFadeOut), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	/** Names over the heads: drawn where the director projected them. */
	class SNpcLabels : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SNpcLabels) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedRef<FNpcTalkView> InView) { View = InView; }

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			// The overlay stays in the viewport all game; most frames nobody is near enough to be named.
			if (View->Labels.IsEmpty())
			{
				return Layer;
			}
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FSlateFontInfo NameFont = LyudUI::Font(15, "Bold");
			const FSlateFontInfo RoleFont = LyudUI::Font(12);
			const FSlateFontInfo HintFont = LyudUI::Font(12, "Bold");
			const FString* Lang = &LyudText::Language();
			if (View->HintLanguage != Lang)
			{
				View->HintLanguage = Lang;
				View->HintText = LyudText::Get(TEXT("ui.talk.prompt"));
			}
			const FText& HintText = View->HintText;
			const FVector2D Scale = Geometry.GetLocalSize() / View->ViewportSize;
			// the labels come sorted far to near (the nearer drawn over): a plate that would lie on a nearer one's is left
			// out (the one in front of you and the one talked to never are), so a crowd shows a few clear names
			TArray<FSlateRect, TInlineAllocator<8>> Taken;
			TArray<bool, TInlineAllocator<8>> Skip;
			Skip.SetNumZeroed(View->Labels.Num());
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				// first the ones that always show, then the rest near to far
				for (int32 Li = View->Labels.Num() - 1; Li >= 0; --Li)
				{
					const FNpcTalkView::FLabel& L = View->Labels[Li];
					const bool bAlways = L.bKeep;
					if ((Pass == 0) != bAlways)
					{
						continue;
					}
					const FVector2D NameSize = Measure->Measure(L.Name, NameFont);
					const FVector2D At = L.Pixel * Scale;
					const FSlateRect R((float)(At.X - NameSize.X * 0.5 - 11.0), (float)(At.Y - NameSize.Y * 2.2), (float)(At.X + NameSize.X * 0.5 + 11.0), (float)At.Y);
					bool bHit = false;
					for (const FSlateRect& T : Taken)
					{
						bHit = bHit || FSlateRect::DoRectanglesIntersect(R, T);
					}
					if (bHit && !bAlways)
					{
						Skip[Li] = true;
						continue;
					}
					Taken.Add(R);
				}
			}

			for (int32 Li = 0; Li < View->Labels.Num(); ++Li)
			{
				if (Skip[Li])
				{
					continue;
				}
				const FNpcTalkView::FLabel& L = View->Labels[Li];
				// at most three rows (name, role, hint): kept on the stack, not allocated per label per frame
				TArray<TTuple<FText, FSlateFontInfo, FLinearColor>, TInlineAllocator<3>> Rows;
				Rows.Emplace(L.Name, NameFont, NpcDialogueWarm);
				if (!L.Role.IsEmpty())
				{
					Rows.Emplace(L.Role, RoleFont, NpcDialoguePaper * FLinearColor(1, 1, 1, 0.92f));
				}
				if (L.bTarget)
				{
					Rows.Emplace(HintText, HintFont, NpcDialoguePaper);
				}
				FVector2D Box(0, 0);
				TArray<FVector2D, TInlineAllocator<3>> Sizes;
				for (const auto& R : Rows)
				{
					Sizes.Add(Measure->Measure(R.Get<0>(), R.Get<1>()));
					Box.X = FMath::Max(Box.X, Sizes.Last().X);
					Box.Y += Sizes.Last().Y;
				}
				const FVector2D Pad(11, 5);
				const FVector2D Anchor = L.Pixel * Scale;
				// the label sits above the head point
				FVector2D TopLeft(Anchor.X - Box.X * 0.5f - Pad.X, Anchor.Y - Box.Y - Pad.Y * 2);
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Box + Pad * 2, FSlateLayoutTransform(TopLeft)),
					LyudUI::RoundBrush(), ESlateDrawEffect::None, NpcDialogueShade * FLinearColor(1, 1, 1, L.Alpha * (L.bTarget ? 1.f : 0.7f)));
				if (L.bTarget)
				{
					// the one E talks to: a warm rule under the plate
					const FVector2D RuleSize(FMath::Max(12.0, Box.X * 0.5), 2.0);
					const FVector2D RuleAt(Anchor.X - RuleSize.X * 0.5f, TopLeft.Y + Box.Y + Pad.Y * 2 - 3.0);
					FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(RuleSize, FSlateLayoutTransform(RuleAt)),
						LyudUI::RoundBrush(), ESlateDrawEffect::None, NpcDialogueWarm * FLinearColor(1, 1, 1, 0.8f * L.Alpha));
				}
				float Y = TopLeft.Y + Pad.Y;
				for (int32 i = 0; i < Rows.Num(); ++i)
				{
					const FVector2D At(Anchor.X - Sizes[i].X * 0.5f, Y);
					FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Sizes[i], FSlateLayoutTransform(At)),
						Rows[i].Get<0>(), Rows[i].Get<1>(), ESlateDrawEffect::None, Rows[i].Get<2>() * FLinearColor(1, 1, 1, L.Alpha));
					Y += Sizes[i].Y;
				}
			}
			return Layer + 1;
		}

	private:
		TSharedPtr<FNpcTalkView> View;
	};

	TSharedRef<SWidget> MakeOverlay(TSharedRef<FNpcTalkView> View)
	{
		TSharedPtr<SLyudFade> Fade;
		TSharedPtr<SBox> Panel;
		TSharedRef<SWidget> Root = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot()
			[
				SNew(SNpcLabels, View)
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 60)
			[
				SAssignNew(Panel, SBox).WidthOverride(800)
				.Visibility_Lambda([View] { return NpcPanelAlpha(*View) > 0.f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SAssignNew(Fade, SLyudFade).Duration(0.16f).Offset(FVector2f(0.f, 8.f))
					[
						// (when the talk ends the panel goes out with its last line instead of vanishing)
						SNew(SBorder).BorderImage(LyudUI::RoundBrush())
						// 0.88 (was 0.8): the line 10:1, the count and the hero's name 4.3-5.8:1 over snow or a lit sky (tools/ui_contrast.py)
						.BorderBackgroundColor_Lambda([View] { return FSlateColor(FLinearColor(0.02f, 0.017f, 0.014f, 0.88f * NpcPanelAlpha(*View))); })
						.ColorAndOpacity_Lambda([View] { return FLinearColor(1.f, 1.f, 1.f, NpcPanelAlpha(*View)); })
						.Padding(FMargin(0, 14, 24, 14))
						[
							SNew(SHorizontalBox)
							// who speaks: a warm bar for them, a pale one for the hero
							+ SHorizontalBox::Slot().AutoWidth().Padding(14, 2, 16, 2)
							[
								SNew(SBox).WidthOverride(3)
								[
									SNew(SBorder).BorderImage(LyudUI::RoundBrush())
									.BorderBackgroundColor_Lambda([View] { return FSlateColor(View->bHeroSpeaks ? LyudUI::Faint : NpcDialogueWarm); })
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
								[
									SNew(STextBlock).Font(LyudUI::Font(16, "Bold"))
									.Text_Lambda([View] { return View->Speaker; })
									.ColorAndOpacity_Lambda([View] { return FSlateColor(View->bHeroSpeaks ? LyudUI::Dim : NpcDialogueWarm); })
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(LyudUI::Font(18)).AutoWrapText(true).LineHeightPercentage(1.08f)
									.ColorAndOpacity(NpcDialoguePaper)
									.ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.45f))
									.Text_Lambda([View] { return View->Text; })
								]
								// the line of the talk on the left, what E does on the right, its key as a cap like the use prompt's
								+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
									[
										SNew(STextBlock).Font(LyudUI::Font(12)).ColorAndOpacity(LyudUI::Dim)
										.Text_Lambda([View] { return View->Count; })
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 7, 0)
									[
										SNew(SBorder).BorderImage(LyudUI::KeyCapBrush()).Padding(FMargin(6.f, 0.f, 6.f, 1.f))
										.Visibility_Lambda([View] { return View->HintKey.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
										[
											SNew(STextBlock).Font(LyudUI::Font(12, "Bold")).ColorAndOpacity(LyudUI::Text)
											.Text_Lambda([View] { return View->HintKey; })
										]
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										SNew(STextBlock).Font(LyudUI::Font(13)).ColorAndOpacity(LyudUI::Body)
										.Text_Lambda([View] { return View->HintWords; })
									]
								]
							]
						]
					]
				]
			];
		View->LineFade = Fade;
		// the first-use hints stand above the panel while it is up (60 from the foot, its height over that)
		LyudHudLayout::AddBottomPiece(Panel.ToSharedRef(), 60.f, [WeakView = TWeakPtr<FNpcTalkView>(View)]
		{
			const TSharedPtr<FNpcTalkView> Pinned = WeakView.Pin();
			return Pinned.IsValid() && NpcPanelAlpha(*Pinned) > 0.f;
		});
		return Root;
	}
}

// ---------------------------------------------------------------------------------------------------
// The director

ANpcTalkDirector::ANpcTalkDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // after the camera and the animations moved
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UNpcDialogueSubsystem* ANpcTalkDirector::Dialogue() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UNpcDialogueSubsystem>() : nullptr;
}

void ANpcTalkDirector::BeginPlay()
{
	Super::BeginPlay();
	if (UNpcDialogueSubsystem* D = Dialogue())
	{
		D->Reload();
		// the voice index now, not on the first press of E
		D->IndexVoices();
	}
	FindPeople();

	View = MakeShared<FNpcTalkView>();
	if (GEngine && GEngine->GameViewport)
	{
		Overlay = MakeOverlay(View.ToSharedRef());
		GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 5);
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		EnableInput(PC);
		if (InputComponent)
		{
			// several actors listen for E (doors, the hero's seat); none may swallow it
			InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ANpcTalkDirector::Interact).bConsumeInput = false;
		}
	}
}

void ANpcTalkDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(this); UI && UI->GetPromptOwner() == this)
	{
		UI->SetPrompt(this, FText::GetEmpty());
	}
	if (Overlay.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Super::EndPlay(Reason);
}

void ANpcTalkDirector::FindPeople()
{
	const UNpcDialogueSubsystem* D = Dialogue();
	if (!D)
	{
		return;
	}
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("NoTalk")))   // background people (the crowd before the invisible wall)
		{
			continue;
		}
		USkeletalMeshComponent* Mesh = nullptr;
		if (const ABoothOwner* Owner = Cast<ABoothOwner>(*It))
		{
			Mesh = Owner->Body;
		}
		else
		{
			Mesh = It->FindComponentByClass<USkeletalMeshComponent>();
		}
		const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset)
		{
			continue;
		}
		// SK_Streamer -> Streamer
		FString Id = Asset->GetName();
		if (!Id.RemoveFromStart(TEXT("SK_")) || !D->Find(FName(Id)))
		{
			continue;
		}
		People.Add({FName(Id), *It, Mesh});
	}
	UE_LOG(LogTemp, Log, TEXT("NpcDialogue: %d people to talk to"), People.Num());
}

void ANpcTalkDirector::AddPerson(FName Id, AActor* Actor, USkeletalMeshComponent* Mesh)
{
	const UNpcDialogueSubsystem* D = Dialogue();
	if (!Actor || !Mesh || !D || !D->Find(Id))
	{
		return;
	}
	// bodies of an earlier run of the people's life are gone: drop them, the list would only grow; the indices of the
	// one being talked to and the one targeted move with it
	if (TalkingIndex == INDEX_NONE)
	{
		const int32 Was = People.Num();
		People.RemoveAll([](const FNpc& N) { return !N.Actor.IsValid(); });
		if (People.Num() != Was)
		{
			TargetIndex = INDEX_NONE;
		}
	}
	for (const FNpc& Npc : People)
	{
		if (Npc.Actor.Get() == Actor)
		{
			return;
		}
	}
	People.Add({ Id, Actor, Mesh });
}

/** Not there now: the people's life has them elsewhere (the mesh or the actor is hidden). */
bool ANpcTalkDirector::IsThere(const FNpc& Npc) const
{
	return Npc.Actor.IsValid() && Npc.Mesh.IsValid() && Npc.Mesh->IsVisible() && !Npc.Actor->IsHidden();
}

FVector ANpcTalkDirector::HeadOf(const FNpc& Npc) const
{
	const USkeletalMeshComponent* Mesh = Npc.Mesh.Get();
	if (!Mesh)
	{
		return FVector::ZeroVector;
	}
	// asked several times per person every frame: the name is looked up in the name table once, not on every call
	static const FName HeadBone(TEXT("head"));
	if (Mesh->GetBoneIndex(HeadBone) != INDEX_NONE)
	{
		return Mesh->GetBoneLocation(HeadBone) + FVector(0, 0, 26.f);
	}
	return Mesh->Bounds.Origin + FVector(0, 0, Mesh->Bounds.BoxExtent.Z + 8.f);
}

bool ANpcTalkDirector::InSight(const FVector& From, const FVector& To, const AActor* Npc) const
{
	// looks through glass (the owner's booth window): skips translucent surfaces
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NpcSight), false);
	Params.AddIgnoredActor(Npc);
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
	FVector Start = From;
	for (int32 Hop = 0; Hop < 4; ++Hop)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, To, ECC_Visibility, Params))
		{
			return true;
		}
		UPrimitiveComponent* Comp = Hit.GetComponent();
		const UMaterialInterface* Mat = Comp ? Comp->GetMaterial(FMath::Max<int32>(Hit.ElementIndex, 0)) : nullptr;
		if (Comp && (!Mat || !IsTranslucentBlendMode(Mat->GetBlendMode())))
		{
			// a simple-collision hit's ElementIndex is its collision shape, not a material slot: on a merged mesh (the
			// booth's window in scene01_corridor_node_*) the box over the window reads as plywood. Ask that one component
			// again with its real triangles: open there, or glass by the face's own material, and it is seen through
			FHitResult Exact;
			FCollisionQueryParams ExactParams(SCENE_QUERY_STAT(NpcSightExact), true);
			ExactParams.bReturnFaceIndex = true;
			if (Comp->LineTraceComponent(Exact, Start, To, ExactParams))
			{
				int32 Section = 0;
				Mat = Exact.FaceIndex >= 0 ? Comp->GetMaterialFromCollisionFaceIndex(Exact.FaceIndex, Section) : nullptr;
				if (!Mat || !IsTranslucentBlendMode(Mat->GetBlendMode()))
				{
					return false;
				}
			}
		}
		else if (!Comp)
		{
			return false;
		}
		Params.AddIgnoredComponent(Comp);
		Start = Hit.ImpactPoint;
	}
	return false;
}

bool ANpcTalkDirector::CanTalkTo(const FNpc& Npc, const FVector& Head, const FVector& CamLoc, const FVector& CamDir) const
{
	if (!IsThere(Npc) || (HeldBack.IsValid() && Npc.Actor.Get() == HeldBack.Get()))
	{
		return false;
	}
	const FVector To = Head - CamLoc;
	if (FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(To.GetSafeNormal(), CamDir))) > TalkAngle)
	{
		return false;
	}
	// the owner talks through his window once he has come to it
	if (const ABoothOwner* Owner = Cast<ABoothOwner>(Npc.Actor.Get()))
	{
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		return Pawn && Owner->CallZone->Bounds.GetBox().IsInside(Pawn->GetActorLocation()) && Owner->IsAtWindow();
	}
	return To.Size() <= TalkRange;
}

/**
 * No new talk starts now (a talk going on is not cut short by the seat or the bike): seated or on a bicycle, E is the
 * seat's or the bike's (getting up, getting off; UsePressed(PC, true) lets someone merely in front of him not hold it,
 * and a talk started by the same press would keep him there); under an open page or screen nobody is talked to.
 */
static bool NoNewTalk(const UObject* WorldContext, const APawn* Pawn)
{
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn); Hero && (Hero->IsSeated() || Hero->IsOnBike()))
	{
		return true;
	}
	// the hand busy with a move that holds the look and the walk (a bottle at the lips, an apple being picked up): the talk
	// waits for it, or it would begin with the view locked away from the face and the E taken from under the hand
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
	{
		if (const UHeroReachComponent* Reach = Hero->FindReach(); Reach && Reach->IsBusy())
		{
			return true;
		}
	}
	const ULyudInventoryUI* UI = ULyudInventoryUI::Get(WorldContext);
	return UI && UI->IsOpen();
}

bool ANpcTalkDirector::PlayerBusy() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	// hidden while the sit-down cutscene and ATON OS have him; a bird does not talk to people
	if (!Pawn || Pawn->IsHidden() || Pawn->IsA(ABirdPawn::StaticClass()))
	{
		return true;
	}
	// E at the hero's chair means "sit down"
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - SeatsAt > 2.0 || Now < SeatsAt)
	{
		SeatsAt = Now;
		Seats.Reset();
		for (TActorIterator<AHeroSeat> It(GetWorld()); It; ++It)
		{
			Seats.Add(*It);
		}
	}
	for (const TWeakObjectPtr<AHeroSeat>& Seat : Seats)
	{
		if (Seat.IsValid() && Seat->IsPlayerInRange())
		{
			return true;
		}
	}
	return false;
}

void ANpcTalkDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	View->Labels.Reset();
	TargetIndex = INDEX_NONE;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const UNpcDialogueSubsystem* D = Dialogue();
	if (!PC || !PC->PlayerCameraManager || !D || PlayerBusy())
	{
		Close();
		UpdatePrompt();
		return;
	}
	int32 SizeX = 1, SizeY = 1;
	PC->GetViewportSize(SizeX, SizeY);
	View->ViewportSize = FVector2D(FMath::Max(SizeX, 1), FMath::Max(SizeY, 1));
	const ULyudTownTalkSubsystem* TownTalk = ULyudTownTalkSubsystem::Get(this);
	const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
	const FVector CamDir = PC->PlayerCameraManager->GetCameraRotation().Vector();

	// a page or a screen came up over the talk: it ends (E would move it on unseen behind the page)
	const bool bNoNewTalk = NoNewTalk(this, PC->GetPawn());
	if (TalkingIndex != INDEX_NONE)
	{
		const ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
		if (UI && UI->IsOpen())
		{
			Close();
		}
	}

	// Everyone the people's life has walking about town is on the list. A person whose whole body (its bounds, with a
	// margin for the label's lift over the head) lies farther from the camera than any label or talk reaches is passed
	// over without the head bone being looked up; the owner talks through his window from wherever his zone puts him,
	// the one being talked to may have walked off, so those two are always looked at.
	const double Now = GetWorld()->GetTimeSeconds();
	const float Reach = FMath::Max(LabelRange, TalkRange) + 40.f;
	Looks.SetNum(People.Num());
	for (int32 i = 0; i < People.Num(); ++i)
	{
		const FNpc& Npc = People[i];
		FLook& Look = Looks[i];
		Look.bNear = false;
		if (!IsThere(Npc))
		{
			continue;
		}
		const USkeletalMeshComponent* Mesh = Npc.Mesh.Get();
		const bool bAlways = i == TalkingIndex || Cast<ABoothOwner>(Npc.Actor.Get()) != nullptr;
		if (!bAlways && FVector::Dist(Mesh->Bounds.Origin, CamLoc) - Mesh->Bounds.SphereRadius > Reach)
		{
			continue;
		}
		Look.bNear = true;
		Look.Head = HeadOf(Npc);
	}

	// the one in front of you, closest to the middle of the screen (asked every frame: E reads it the frame it is pressed)
	float BestDot = -1.f;
	for (int32 i = 0; i < People.Num() && !bNoNewTalk; ++i)
	{
		FNpc& Npc = People[i];
		const FVector& Head = Looks[i].Head;
		if (Looks[i].bNear && CanTalkTo(Npc, Head, CamLoc, CamDir))
		{
			Npc.bSight = InSight(CamLoc, Head, Npc.Actor.Get());
			Npc.SightAt = Now;
			const float Dot = FVector::DotProduct((Head - CamLoc).GetSafeNormal(), CamDir);
			if (Npc.bSight && Dot > BestDot)
			{
				BestDot = Dot;
				TargetIndex = i;
			}
		}
	}

	for (int32 i = 0; i < People.Num(); ++i)
	{
		FNpc& Npc = People[i];
		if (!Looks[i].bNear)
		{
			continue;
		}
		const FVector Head = Looks[i].Head;
		const float Dist = FVector::Dist(Head, CamLoc);
		const bool bTalking = i == TalkingIndex;
		if ((Dist > LabelRange && !bTalking) || FVector::DotProduct(Head - CamLoc, CamDir) <= 0.f)
		{
			continue;
		}
		if (!bTalking && i != TargetIndex)
		{
			// a name label coming or going a tenth of a second late is not seen; a trace per person in reach every frame is
			if (Now - Npc.SightAt >= 0.1 || Now < Npc.SightAt)
			{
				Npc.bSight = InSight(CamLoc, Head, Npc.Actor.Get());
				Npc.SightAt = Now;
			}
			if (!Npc.bSight)
			{
				continue;
			}
		}
		FVector2D Pixel;
		if (!PC->ProjectWorldLocationToScreen(Head, Pixel, true))
		{
			continue;
		}
		const FNpcLines* Info = D->Find(Npc.Id);
		FNpcTalkView::FLabel& L = View->Labels.AddDefaulted_GetRef();
		L.Pixel = Pixel;
		FNpcTalkView::FWords& Words = View->Words.FindOrAdd(Npc.Id);
		if (const FString* Lang = &LyudText::Language(); Words.Language != Lang)
		{
			Words.Language = Lang;
			Words.Name = LyudText::Get(Info->NameKey);
			Words.Role = LyudText::Get(Info->RoleKey);
		}
		L.Name = Words.Name;
		L.Role = Words.Role;
		L.bTarget = i == TargetIndex && TalkingIndex == INDEX_NONE;
		L.Dist = Dist;
		// full up to two thirds of the range, then fading out to its edge (not only in the last 1.2 m)
		L.Alpha = FMath::Clamp((LabelRange - Dist) / (LabelRange * 0.35f), 0.f, 1.f);
		// a talk going on: the others' names step back
		if (TalkingIndex != INDEX_NONE && !bTalking)
		{
			L.Alpha *= 0.4f;
		}
		// a line over their head already names them (the town's talk, ULyudTownTalkSubsystem)
		if (!bTalking && !L.bTarget && TownTalk && TownTalk->HasBubble(Npc.Actor.Get()))
		{
			View->Labels.Pop(EAllowShrinking::No);
			continue;
		}
		L.bKeep = bTalking || L.bTarget;
		if (L.bKeep)
		{
			L.Alpha = 1.f;
		}
	}
	// the nearest few only (the target and the one talked to always), far to near so the nearer plate is drawn over
	View->Labels.Sort([](const FNpcTalkView::FLabel& A, const FNpcTalkView::FLabel& B) { return A.Dist > B.Dist; });
	int32 Spare = View->Labels.Num() - MaxLabels;
	for (int32 Li = 0; Li < View->Labels.Num() && Spare > 0; )
	{
		if (!View->Labels[Li].bKeep)
		{
			View->Labels.RemoveAt(Li, 1, EAllowShrinking::No);
			--Spare;
		}
		else
		{
			++Li;
		}
	}

	// walked away mid-sentence
	if (TalkingIndex != INDEX_NONE)
	{
		// (a language switch shows at once; the same line's words are not looked up again every frame)
		if (LineTextLanguage != LyudText::Language())
		{
			UpdateLineText();
		}
		const FNpc& Npc = People[TalkingIndex];
		const bool bOwner = Cast<ABoothOwner>(Npc.Actor.Get()) != nullptr;
		const APawn* Pawn = PC->GetPawn();
		// the owner: also when he has turned from his window back to his seat (standing at the zone's edge he does)
		const bool bGone = !IsThere(Npc) || (bOwner
			? !(Pawn && Cast<ABoothOwner>(Npc.Actor.Get())->IsAtWindow() && Cast<ABoothOwner>(Npc.Actor.Get())->CallZone->Bounds.GetBox().ExpandBy(40.f).IsInside(Pawn->GetActorLocation()))
			: FVector::Dist(HeadOf(Npc), CamLoc) > TalkRange + 120.f);
		if (bGone)
		{
			Close();
		}
	}
	// Esc ends a talk where it is (Tab does too: the screen it opens closes the talk above)
	if (TalkingIndex != INDEX_NONE && LyudLeave::Pressed(PC))
	{
		EscLeftAt = GFrameCounter;
		Close();
	}
	TickTurn(PC, DeltaSeconds);
	UpdatePrompt();
}

void ANpcTalkDirector::StartTurn(APlayerController* PC)
{
	TurnT = 1.f;
	if (!PC || !PC->PlayerCameraManager || !People.IsValidIndex(TalkingIndex))
	{
		return;
	}
	// toward the face (a little under the head bone's point), the pitch kept in a comfortable band; a face already near the
	// middle of the view is not turned to (the eyes are on it)
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Face = HeadOf(People[TalkingIndex]) - FVector(0.f, 0.f, 6.f);
	const FRotator Want = (Face - Eye).Rotation();
	TurnFrom = PC->GetControlRotation().GetNormalized();
	TurnTo = FRotator(FMath::Clamp(FRotator::NormalizeAxis(Want.Pitch), -40.f, 35.f), Want.Yaw, 0.f);
	const FRotator Delta = (TurnTo - TurnFrom).GetNormalized();
	if (FMath::Abs(Delta.Yaw) < 4.f && FMath::Abs(Delta.Pitch) < 4.f)
	{
		return;
	}
	TurnT = 0.f;
}

void ANpcTalkDirector::TickTurn(APlayerController* PC, float DeltaSeconds)
{
	if (TurnT >= 1.f)
	{
		return;
	}
	// the talk ended, or the hero is held by something else (a reach, a seat): the turn stops where it is
	if (TalkingIndex == INDEX_NONE || PC->IsLookInputIgnored())
	{
		TurnT = 1.f;
		return;
	}
	// over about half a second, a longer turn a little slower; eased in and out (mouse look is overruled meanwhile)
	const FRotator Delta = (TurnTo - TurnFrom).GetNormalized();
	const float Seconds = FMath::GetMappedRangeValueClamped(FVector2f(10.f, 90.f), FVector2f(0.3f, 0.6f), FMath::Max(FMath::Abs((float)Delta.Yaw), FMath::Abs((float)Delta.Pitch)));
	TurnT = FMath::Min(1.f, TurnT + DeltaSeconds / Seconds);
	const double K = FMath::SmoothStep(0.f, 1.f, TurnT);
	PC->SetControlRotation(FRotator(TurnFrom.Pitch + Delta.Pitch * K, TurnFrom.Yaw + Delta.Yaw * K, 0.0));
}

void ANpcTalkDirector::UpdatePrompt()
{
	ULyudInventoryUI* UI = ULyudInventoryUI::Get(this);
	if (!UI)
	{
		return;
	}
	const bool bTalking = TalkingIndex != INDEX_NONE && Lines.IsValidIndex(LineIndex);
	const int32 Want = bTalking ? (LineIndex + 1 < Lines.Num() ? 2 : 3) : (TargetIndex != INDEX_NONE ? 1 : 0);
	const UObject* LineOwner = UI->GetPromptOwner();
	if (Want == 0)
	{
		// given back: whoever's line it was shows it again by itself (they re-show into a free slot)
		if (PromptShown != 0 && LineOwner == this)
		{
			UI->SetPrompt(this, FText::GetEmpty());
		}
		PromptShown = 0;
		PromptTakenFrom.Reset();
		return;
	}
	if (LineOwner == this)
	{
		if (PromptShown == Want && PromptLang == LyudText::Language())
		{
			return;
		}
	}
	else if (!LineOwner || LineOwner == PromptTakenFrom.Get())
	{
		// a free slot needs no line of ours (the name label over the head says it); a line of someone we already took it
		// from once in this engagement is theirs again (it keeps setting it): no tug of war
		if (LineOwner == nullptr && PromptShown != 0)
		{
			PromptShown = 0;
		}
		return;
	}
	else
	{
		PromptTakenFrom = LineOwner;
	}
	static const TCHAR* const Keys[] = { TEXT(""), TEXT("ui.talk.prompt"), TEXT("ui.talk.next"), TEXT("ui.talk.end") };
	PromptShown = Want;
	PromptLang = LyudText::Language();
	UI->SetPrompt(this, LyudText::Get(Keys[Want]));
}

void ANpcTalkDirector::LogPeople() const
{
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	UE_LOG(LogTemp, Log, TEXT("NpcDialogue: player %s, busy %d, target %d"), Pawn ? *Pawn->GetActorLocation().ToString() : TEXT("-"), PlayerBusy(), TargetIndex);
	for (const FNpc& Npc : People)
	{
		const ABoothOwner* Owner = Cast<ABoothOwner>(Npc.Actor.Get());
		UE_LOG(LogTemp, Log, TEXT("NpcDialogue:   %s head %s%s"), *Npc.Id.ToString(), *HeadOf(Npc).ToString(),
			Owner ? *FString::Printf(TEXT(" zone %s in %d at window %d"), *Owner->CallZone->GetComponentLocation().ToString(),
				Pawn && Owner->CallZone->IsOverlappingActor(Pawn), Owner->IsAtWindow()) : TEXT(""));
	}
}

void ANpcTalkDirector::Interact()
{
	if (TalkingIndex != INDEX_NONE)
	{
		// this press is the talk's, also when it ends it (IsEngaged)
		bTookPress = true;
		TookPressAt = GFrameCounter;
		// a second tap a moment after the line came up (a key bounced, E pressed twice) does not skip it unread
		const double Real = GetWorld()->GetRealTimeSeconds();
		if (Real - LineShownAt < 0.25 && Real >= LineShownAt)
		{
			return;
		}
		if (++LineIndex >= Lines.Num())
		{
			Close();
		}
		else
		{
			ShowLine();
		}
		return;
	}
	if (TargetIndex == INDEX_NONE || PlayerBusy() || NoNewTalk(this, UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		return;
	}
	if (UNpcDialogueSubsystem* D = Dialogue())
	{
		const FName SunState = UNpcDialogueSubsystem::NpcSunState(GetWorld());
		Lines = D->StartTalk(People[TargetIndex].Id, SunState);
		// the later lines' voices load in the background while the first is said
		for (int32 WI = 1; WI < Lines.Num(); ++WI)
		{
			LyudText::WarmVoice(this, Lines[WI].Key);
		}
		if (Lines.Num() > 0)
		{
			TalkingIndex = TargetIndex;
			LineIndex = 0;
			UE_LOG(LogTemp, Log, TEXT("NpcDialogue: talking to %s (%d lines, sun %s)"), *People[TalkingIndex].Id.ToString(), Lines.Num(), *SunState.ToString());
			ShowLine();
			StartTurn(UGameplayStatics::GetPlayerController(this, 0));
		}
	}
}

bool ANpcTalkDirector::UsePressed(const APlayerController* PC, bool bOverTarget)
{
	if (!PC || !PC->WasInputKeyJustPressed(EKeys::E))
	{
		return false;
	}
	// as a bird E is the peck: nothing made for the hero's hand answers it
	if (const APawn* Pawn = PC->GetPawn(); Pawn && Pawn->IsA(ABirdPawn::StaticClass()))
	{
		return false;
	}
	// only on the frame of a press: the level has one director
	for (TActorIterator<ANpcTalkDirector> It(PC->GetWorld()); It; ++It)
	{
		if (bOverTarget ? It->IsTalking() : It->IsEngaged())
		{
			return false;
		}
	}
	return true;
}

void ANpcTalkDirector::UpdateLineText()
{
	// on each new line, and again when the language was switched (Tick)
	const FNpcLines* Info = Dialogue()->Find(People[TalkingIndex].Id);
	const FNpcLine& Line = Lines[LineIndex];
	LineTextLanguage = LyudText::Language();
	View->bHeroSpeaks = Line.bHero;
	View->Speaker = LyudText::Get(Line.bHero ? FString(TEXT("ui.talk.you")) : Info->NameKey);
	View->Text = LyudText::Get(Line.Key);
	const FString Hint = LyudText::Get(LineIndex + 1 < Lines.Num() ? TEXT("ui.talk.next") : TEXT("ui.talk.end")).ToString();
	FString Key, Words;
	if (Hint.Split(TEXT(" \u2014 "), &Key, &Words) || Hint.Split(TEXT("\uFF1A"), &Key, &Words))
	{
		View->HintKey = FText::FromString(Key);
		View->HintWords = FText::FromString(Words);
	}
	else
	{
		View->HintKey = FText::GetEmpty();
		View->HintWords = FText::FromString(Hint);
	}
	View->Count = Lines.Num() > 1 ? LyudText::Get(TEXT("ui.talk.count"), { FStringFormatArg(LineIndex + 1), FStringFormatArg(Lines.Num()) }) : FText::GetEmpty();
}

void ANpcTalkDirector::ShowLine()
{
	View->bTalking = true;
	LineShownAt = GetWorld()->GetRealTimeSeconds();
	UpdateLineText();
	if (TSharedPtr<SLyudFade> LineFade = View->LineFade.Pin())
	{
		LineFade->Restart();
	}
	StopVoice(0.08f);
	UE_LOG(LogTemp, Log, TEXT("NpcDialogue: line %d/%d %s"), LineIndex + 1, Lines.Num(), *Lines[LineIndex].Key);
	if (USoundBase* Sound = LyudText::LoadVoice(Lines[LineIndex].Key))
	{
		// at the player's volume sliders, as the soundscape plays a voice (PlayVoiceAt): spawned straight, the line was
		// spoken at full level with the volume turned down
		ULyudSoundscapeSubsystem* VoiceScape = ULyudSoundscapeSubsystem::Get(this);
		// made, then started as a world sound: SpawnSound2D makes a UI sound, which went on talking under the pause menu
		Voice = UGameplayStatics::CreateSound2D(this, Sound, VoiceScape ? VoiceScape->VoiceGain(Sound) * VoiceScape->MasterVolume * VoiceScape->EffectsVolume : 1.f, 1.f, 0.f,
			nullptr, false, true);
		if (Voice)
		{
			Voice->bIsUISound = false;
			Voice->Play();
		}
		if (VoiceScape)
		{
			// the music and the bed make room for the words while they are said
			VoiceScape->NoteVoice(Voice);
		}
		// warmed when the talk began: the sound component holds it from here
		LyudText::CoolVoice(this, Lines[LineIndex].Key);
		// the person's lips move with the line (tools/lipsync.py curves, People/LyudBodyAnim.h)
		if (!Lines[LineIndex].bHero && People.IsValidIndex(TalkingIndex))
		{
			ULyudBodyAnimInstance::SpeakLine(People[TalkingIndex].Mesh.Get(), Lines[LineIndex].Key);
		}
	}
}

void ANpcTalkDirector::StopVoice(const float FadeSeconds)
{
	if (People.IsValidIndex(TalkingIndex))
	{
		ULyudBodyAnimInstance::StopLine(People[TalkingIndex].Mesh.Get());
	}
	if (Voice)
	{
		// not a cut mid-syllable with a click: a few hundredths of a second when the next line follows at once (E), so the
		// two lines never overlap, a fifth of a second when the talk ends (walked off, Esc, the last line); spawned
		// auto-destroying, the component goes by itself when the fade ends
		Voice->FadeOut(FadeSeconds, 0.f);
		Voice = nullptr;
	}
}

bool ANpcTalkDirector::LeaveByEsc()
{
	if (TalkingIndex == INDEX_NONE)
	{
		return false;
	}
	Close();
	UpdatePrompt();
	return true;
}

void ANpcTalkDirector::Close()
{
	StopVoice(0.18f);
	TalkingIndex = INDEX_NONE;
	Lines.Reset();
	if (View.IsValid() && View->bTalking)
	{
		// (Close runs every frame nobody is talked to: only a talk that was going on starts the panel's fade-out)
		View->bTalking = false;
		View->ClosedAt = FPlatformTime::Seconds();
	}
}

// ---------------------------------------------------------------------------------------------------

// "Npc.Talk" in the console presses E for the dialogue (tests without a keyboard)
static FAutoConsoleCommandWithWorld GNpcTalkCommand(TEXT("Npc.Talk"), TEXT("Talk to the person in front of you / next line"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		for (TActorIterator<ANpcTalkDirector> It(World); It; ++It)
		{
			It->Interact();
		}
	}));

static FAutoConsoleCommandWithWorld GNpcWhereCommand(TEXT("Npc.Where"), TEXT("Logs where the people are and who you could talk to"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		for (TActorIterator<ANpcTalkDirector> It(World); It; ++It)
		{
			It->LogPeople();
		}
	}));

void UNpcTalkSpawner::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	// every level start is a new game or a load (which restores the counts on the next tick)
	if (UNpcDialogueSubsystem* Dialogue = World.GetGameInstance() ? World.GetGameInstance()->GetSubsystem<UNpcDialogueSubsystem>() : nullptr)
	{
		Dialogue->ResetTalks();
	}
	if (!TActorIterator<ANpcTalkDirector>(&World))
	{
		World.SpawnActor<ANpcTalkDirector>();
	}
}

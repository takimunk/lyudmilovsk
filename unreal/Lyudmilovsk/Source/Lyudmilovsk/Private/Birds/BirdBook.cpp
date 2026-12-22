#include "Birds/BirdBook.h"

#include "BirdHabit.h"
#include "BirdTame.h"
#include "City/LyudCityThings.h"
#include "Birds/BirdLife.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Plants/GameCalendar.h"
#include "Styling/SlateBrush.h"
#include "UI/LyudQuests.h"
#include "Misc/PackageName.h"
#include "World/LyudPrefetch.h"

ULyudBirdBook* ULyudBirdBook::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULyudBirdBook>() : nullptr;
}

void ULyudBirdBook::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULyudSaveSubsystem* Saves = Collection.InitializeDependency<ULyudSaveSubsystem>())
	{
		Saves->RegisterSaveObject(TEXT("BirdBook"), this);
		Saves->OnAfterLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { OnChanged.Broadcast(); });
		// this subsystem outlives the level: a new game starts with an empty book, not the last game's birds and friends
		Saves->OnNewGame.AddWeakLambda(this, [this]() { Reset(); });
		// ...and a load starts from an empty one too: the save's book only fills what it has
		Saves->OnBeforeLoad.AddWeakLambda(this, [this](ULyudSaveGame*) { Reset(); });
	}
}

void ULyudBirdBook::Reset()
{
	Seen.Reset();
	Friends.Reset();
	Habits.Reset();
	OnChanged.Broadcast();
}

FDateTime ULyudBirdBook::Now(const UObject* WorldContext) const
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World && GetGameInstance())
	{
		World = GetGameInstance()->GetWorld();
	}
	return UGameCalendar::NowIn(World);
}

FName ULyudBirdBook::PlaceNear(const FVector& Where) const
{
	// the nearest place the hero has found (within 400 m): "by the club", "on the beach"
	const ULyudQuests* Q = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULyudQuests>() : nullptr;
	const FVector2D At = ULyudQuests::Frame().FromWorld(Where);
	FName Best;
	double BestD = 400.0 * 400.0;
	for (const FLyudMapPlace& P : ULyudQuests::Places())
	{
		const double D = FVector2D::DistSquared(P.At, At);
		if (Q && (Q->IsFound(P.Id) || P.bKnown) && P.Kind != TEXT("land") && D < BestD)
		{
			BestD = D;
			Best = P.Id;
		}
	}
	return Best;
}

bool ULyudBirdBook::NoteSeen(const UObject* WorldContext, FName Species, bool bFemale, FName How, const FVector& Where)
{
	if (Species.IsNone())
	{
		return false;
	}
	const uint8 Sex = bFemale ? 2 : 1;
	for (FLyudBirdSeen& S : Seen)
	{
		if (S.Species == Species)
		{
			if (!(S.Sexes & Sex))
			{
				S.Sexes |= Sex;
				OnChanged.Broadcast();
			}
			return false;
		}
	}
	FLyudBirdSeen& S = Seen.AddDefaulted_GetRef();
	S.Species = Species;
	S.When = Now(WorldContext);
	S.Place = PlaceNear(Where);
	S.How = How;
	S.Sexes = Sex;
	UE_LOG(LogTemp, Log, TEXT("BirdBook: met %s (%s)"), *Species.ToString(), *How.ToString());
	// its drawing starts loading in the background now, so the Birds page later does not stop the game to read it
	for (const FString& Name : { Species.ToString(), Species.ToString() + TEXT("_f") })
	{
		const FString Package = TEXT("/Game/UI/Diary/Birds/T_Bird_") + Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			ULyudPrefetch::Ready(WorldContext, FString::Printf(TEXT("%s.T_Bird_%s"), *Package, *Name));
		}
	}
	const FString NameKey = FString(TEXT("@bird.")) + Snake(Species.ToString()) + TEXT(".name");
	if (ULyudQuests* Q = ULyudQuests::Get(WorldContext))
	{
		Q->AddNote(How == TEXT("binoculars") ? TEXT("journal.bird.seen_binoculars") : How == TEXT("telescope") ? TEXT("journal.bird.seen_telescope") : TEXT("journal.bird.seen"), { NameKey });
	}
	ULyudQuests::Notify(WorldContext, TEXT("bird_seen"), Species.ToString());
	OnChanged.Broadcast();
	return true;
}

bool ULyudBirdBook::NoteTamed(const UObject* WorldContext, int32 BirdId, FName Species, bool bFemale, const FVector& Where)
{
	if (BirdId < 0 || Species.IsNone())
	{
		return false;
	}
	NoteSeen(WorldContext, Species, bFemale, TEXT("hand"), Where);
	const FDateTime T = Now(WorldContext);
	for (FLyudBirdFriend& F : Friends)
	{
		// (the same species too: an old save's id may since have become another bird, which is a new friend)
		if (F.BirdId == BirdId && F.Species == Species)
		{
			F.Visits++;
			F.LastVisit = T;
			// an old friend fed from the palm again still counts for a quest that waits for it
			ULyudQuests::Notify(WorldContext, TEXT("bird_tamed"), Species.ToString());
			OnChanged.Broadcast();
			return false;
		}
	}
	FLyudBirdFriend& F = Friends.AddDefaulted_GetRef();
	F.BirdId = BirdId;
	F.Species = Species;
	F.bFemale = bFemale;
	F.Tamed = T;
	F.LastVisit = T;
	F.Visits = 1;
	F.Place = PlaceNear(Where);
	UE_LOG(LogTemp, Log, TEXT("BirdBook: bird %d (%s %s) is a friend"), BirdId, *Species.ToString(), bFemale ? TEXT("female") : TEXT("male"));
	const FString NameKey = FString(TEXT("@bird.")) + Snake(Species.ToString()) + TEXT(".name");
	if (ULyudQuests* Q = ULyudQuests::Get(WorldContext))
	{
		Q->AddNote(bFemale ? TEXT("journal.bird.tamed_f") : TEXT("journal.bird.tamed_m"), { NameKey });
	}
	ULyudQuests::Notify(WorldContext, TEXT("bird_tamed"), Species.ToString());
	OnChanged.Broadcast();
	return true;
}

const FLyudBirdHabitSeen* ULyudBirdBook::FindHabit(FName Habit) const
{
	return Habits.FindByPredicate([Habit](const FLyudBirdHabitSeen& H) { return H.Habit == Habit; });
}

TArray<FName> ULyudBirdBook::HabitsOfSpecies(FName Species)
{
	TArray<FName> Out;
	const int32 Sp = LyudBirds::FindSpecies(TCHAR_TO_UTF8(*Species.ToString()));
	for (const int Di : LyudBirds::HabitsOf(Sp))
	{
		Out.Add(FName(UTF8_TO_TCHAR(LyudBirds::HabitTable()[Di].Name)));
	}
	return Out;
}

FName ULyudBirdBook::FamilyOfSpecies(FName Species)
{
	const int32 Sp = LyudBirds::FindSpecies(TCHAR_TO_UTF8(*Species.ToString()));
	const LyudBirds::EBirdFamily F = LyudBirds::FamilyOf(Sp);
	return F == LyudBirds::EBirdFamily::Num ? NAME_None : FName(UTF8_TO_TCHAR(LyudBirds::FamilyName(F)));
}

void ULyudBirdBook::FamilyCount(FName Family, int32& OutSeen, int32& OutAll) const
{
	OutSeen = OutAll = 0;
	for (const LyudBirds::FHabitDef& D : LyudBirds::HabitTable())
	{
		if (D.Id != LyudBirds::EHabit::None && Family == FName(UTF8_TO_TCHAR(LyudBirds::FamilyName(D.Family))))
		{
			OutAll++;
			OutSeen += FindHabit(FName(UTF8_TO_TCHAR(D.Name))) ? 1 : 0;
		}
	}
}

bool ULyudBirdBook::NoteHabit(const UObject* WorldContext, FName Species, FName Habit, const FVector& Where)
{
	if (Species.IsNone() || Habit.IsNone() || FindHabit(Habit))
	{
		return false;
	}
	// (a habit watched is a bird met: its page must be there for the line)
	if (!FindSeen(Species))
	{
		NoteSeen(WorldContext, Species, false, TEXT("binoculars"), Where);
	}
	FLyudBirdHabitSeen& H = Habits.AddDefaulted_GetRef();
	H.Habit = Habit;
	H.Species = Species;
	H.When = Now(WorldContext);
	H.Place = PlaceNear(Where);
	UE_LOG(LogTemp, Log, TEXT("BirdBook: habit %s (%s)"), *Habit.ToString(), *Species.ToString());
	if (ULyudQuests* Q = ULyudQuests::Get(WorldContext))
	{
		Q->AddNote(TEXT("journal.bird.habit"), { FString(TEXT("@bird.")) + Snake(Species.ToString()) + TEXT(".name"), FString(TEXT("@bird.habit.")) + Habit.ToString() });
	}
	ULyudQuests::Notify(WorldContext, TEXT("bird_habit"), Habit.ToString());
	// every habit of the family in the book: its stamp
	const FName Family = FamilyOfSpecies(Species);
	int32 Have = 0, All = 0;
	FamilyCount(Family, Have, All);
	if (!Family.IsNone() && All > 0 && Have >= All)
	{
		if (ULyudCityThings* City = ULyudCityThings::Get(WorldContext))
		{
			// (the pieces: "crows", "wings", "water", "garden", "singers", "raptors")
			City->GiveStamp(FString(TEXT("bird_habits/")) + Family.ToString());
		}
	}
	OnChanged.Broadcast();
	return true;
}

const FLyudBirdSeen* ULyudBirdBook::FindSeen(FName Species) const
{
	return Seen.FindByPredicate([Species](const FLyudBirdSeen& S) { return S.Species == Species; });
}

const FLyudBirdFriend* ULyudBirdBook::FindFriend(int32 BirdId) const
{
	return Friends.FindByPredicate([BirdId](const FLyudBirdFriend& F) { return F.BirdId == BirdId; });
}

TArray<const FLyudBirdFriend*> ULyudBirdBook::FriendsOf(FName Species) const
{
	TArray<const FLyudBirdFriend*> Out;
	for (const FLyudBirdFriend& F : Friends)
	{
		if (F.Species == Species)
		{
			Out.Add(&F);
		}
	}
	return Out;
}

FString ULyudBirdBook::Snake(const FString& Camel)
{
	FString Out;
	for (int32 I = 0; I < Camel.Len(); ++I)
	{
		const TCHAR C = Camel[I];
		if (FChar::IsUpper(C) && I > 0)
		{
			Out.AppendChar(TEXT('_'));
		}
		Out.AppendChar(FChar::ToLower(C));
	}
	return Out;
}

FText ULyudBirdBook::SpeciesName(FName Species)
{
	return LyudText::Get(FString::Printf(TEXT("bird.%s.name"), *Snake(Species.ToString())));
}

namespace
{
	/**
	 * A drawing's brush and texture. The texture is rooted with a raw pointer, not TStrongObjectPtr: a static strong pointer
	 * is released after the UObject system has shut down at exit (the same fix as LyudDiaryStyle's Keep()). It is rooted
	 * only while the diary is out (ULyudBirdBook::ReleaseDrawings unroots it); the brush outlives it, so the pointers handed
	 * to the pages never dangle. bMissing marks a name with no asset, so that it is not looked for again.
	 */
	struct FBirdDrawing { TSharedPtr<FSlateBrush> Brush; TObjectPtr<UTexture2D> Tex = nullptr; bool bMissing = false; };

	TMap<FString, FBirdDrawing>& BirdDrawings()
	{
		// bounded: ~35 species x 2
		static TMap<FString, FBirdDrawing> Cache;
		return Cache;
	}
}

const FSlateBrush* ULyudBirdBook::Drawing(FName Species, bool bFemale)
{
	// the female's own drawing where the species has one, else the species' (the male's)
	TMap<FString, FBirdDrawing>& Cache = BirdDrawings();
	const FString Base = Species.IsNone() ? FString(TEXT("Unknown")) : Species.ToString();
	for (const FString& Name : { bFemale ? Base + TEXT("_f") : Base, Base })
	{
		FBirdDrawing& D = Cache.FindOrAdd(Name);
		if (D.bMissing)
		{
			continue;
		}
		if (D.Brush && D.Tex)
		{
			return D.Brush.Get();
		}
		// the first time, or again after the diary was put away and the texture let go
		const FString Asset = TEXT("T_Bird_") + Name;
		if (UTexture2D* T = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/Diary/Birds/%s.%s"), *Asset, *Asset), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			T->AddToRoot();
			D.Tex = T;
			if (!D.Brush)
			{
				D.Brush = MakeShared<FSlateBrush>();
			}
			D.Brush->SetResourceObject(T);
			D.Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
			return D.Brush.Get();
		}
		D.bMissing = true;
	}
	return nullptr;
}

void ULyudBirdBook::ReleaseDrawings()
{
	for (TPair<FString, FBirdDrawing>& Pair : BirdDrawings())
	{
		FBirdDrawing& D = Pair.Value;
		if (D.Tex)
		{
			// the brush forgets it first, so nothing still holding the brush can reach a collected texture
			if (D.Brush)
			{
				D.Brush->SetResourceObject(nullptr);
			}
			D.Tex->RemoveFromRoot();
			D.Tex = nullptr;
		}
	}
}

// --- dev commands ---
static FAutoConsoleCommandWithWorldAndArgs GBirdsBook(TEXT("Birds.Book"), TEXT("Birds.Book: logs the hero's bird book (BIRDBOOK lines)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		const ULyudBirdBook* B = ULyudBirdBook::Get(World);
		if (!B)
		{
			return;
		}
		for (const FLyudBirdSeen& S : B->Seen)
		{
			UE_LOG(LogTemp, Display, TEXT("BIRDBOOK seen %s %s %s by %s sexes %d"), *S.Species.ToString(), *S.When.ToString(), *S.Place.ToString(), *S.How.ToString(), S.Sexes);
		}
		for (const FLyudBirdFriend& F : B->Friends)
		{
			UE_LOG(LogTemp, Display, TEXT("BIRDBOOK friend %d %s %s %s visits %d"), F.BirdId, *F.Species.ToString(), F.bFemale ? TEXT("f") : TEXT("m"), *F.Tamed.ToString(), F.Visits);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsMeet(TEXT("Birds.Meet"), TEXT("Birds.Meet <Species> [tame [female]]: writes a species (or a bird of it nearest the hero, as a friend) into the bird book"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudBirdBook* B = ULyudBirdBook::Get(World);
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!B || !Pawn || Args.Num() < 1)
		{
			return;
		}
		const FName Species(*Args[0]);
		const bool bTame = Args.Num() > 1 && Args[1] == TEXT("tame");
		if (!bTame)
		{
			B->NoteSeen(World, Species, Args.Num() > 2 && Args[2] == TEXT("female"), TEXT("binoculars"), Pawn->GetActorLocation());
			return;
		}
		// a real bird of that species, the nearest to the hero, so it can be called
		const UBirdLifeSubsystem* Life = UBirdLifeSubsystem::Get(World);
		if (!Life)
		{
			return;
		}
		for (const float R : { 5000.f, 30000.f, 400000.f })
		{
			for (const int32 Id : Life->FindBirdsNear(Pawn->GetActorLocation(), R))
			{
				FBirdLifeInfo Info;
				if (Life->GetBird(Id, Info) && Info.SpeciesId == Species && !Life->IsBirdAway(Id) && !B->FindFriend(Id))
				{
					B->NoteTamed(World, Id, Species, Info.bFemale, Info.Location);
					UE_LOG(LogTemp, Display, TEXT("BIRDBOOK tamed %d %s at %.0f m"), Id, *Species.ToString(), FVector::Dist(Info.Location, Pawn->GetActorLocation()) / 100.f);
					return;
				}
			}
		}
		UE_LOG(LogTemp, Warning, TEXT("BIRDBOOK no %s to tame"), *Species.ToString());
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsCall(TEXT("Birds.Call"), TEXT("Birds.Call [n]: calls the n-th friend of the bird book (0 first), as the diary's \"call\" does"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const ULyudBirdBook* B = ULyudBirdBook::Get(World);
		const int32 N = Args.Num() ? FCString::Atoi(*Args[0]) : 0;
		UBirdTameSubsystem* Tame = UBirdTameSubsystem::Get(World);
		if (B && Tame && B->Friends.IsValidIndex(N))
		{
			const bool bOk = Tame->Summon(B->Friends[N].BirdId);
			UE_LOG(LogTemp, Display, TEXT("BIRDBOOK call %d (%s): %s"), B->Friends[N].BirdId, *B->Friends[N].Species.ToString(), bOk ? TEXT("coming") : TEXT("can't"));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBirdsForget(TEXT("Birds.Forget"), TEXT("Birds.Forget: an empty bird book"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ULyudBirdBook* B = ULyudBirdBook::Get(World))
		{
			B->Reset();
		}
	}));

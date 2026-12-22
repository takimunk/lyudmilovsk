#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Railway/LyudRailway.h"
#include "LyudTrain.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UPointLightComponent;
class USpotLightComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UBoxComponent;
class ULyudTrainWake;
class USoundBase;
class UMaterialInterface;

/**
 * One train of the sea railway: two old cream-and-green cars of a Showa-era local line (blender/railway/rail_kit.py,
 * /Game/Railway/Meshes/rail_kit): round headlights, a pantograph on the wire, long benches along the walls, warm
 * lamps in the windows at night. ULyudRailwaySubsystem moves it by the timetable; it bends its two cars along the
 * line, opens its doors at the stops (both sides' leaves slide), sings its motor and clacks over the joints, pushes a
 * wake and spray off its wheels where the rails are under the water (ULyudTrainWake) and draws a few gulls after it
 * over the sea.
 *
 * Riders: the player walks in through an open door and is carried with the car (like the cable car's cabins); people
 * (UPeopleLifeSubsystem) are put on its seats: GetSeat gives a seat's world frame, origin on the floor under the
 * front edge of the seat, X the way the sitter faces (across the car: the benches run along the walls), Z up; the
 * seat's top is SeatHeight over the floor.
 */
UCLASS()
class LYUDMILOVSK_API ALyudTrain : public AActor
{
	GENERATED_BODY()

public:
	ALyudTrain();

	/** Builds the cars (from the kit, or plain boxes if it is not imported yet). */
	void Setup(ULyudRailwaySubsystem* InRailway, int32 InIndex);
	/** Puts it where the timetable says (called by the subsystem every frame). */
	void Place(const FLyudTrainInfo& Info, float DeltaSeconds);
	/** A game was loaded: the next Place puts the cars straight on their spots (as when the train shows) and carries nobody. */
	void PlaceAfresh() { bPlaceAfresh = true; }

	UFUNCTION(BlueprintPure, Category = "Train") int32 GetIndex() const { return Index; }
	UFUNCTION(BlueprintPure, Category = "Train") FLyudTrainInfo GetInfo() const { return Info; }

	UFUNCTION(BlueprintPure, Category = "Train") int32 NumSeats() const { return Seats.Num(); }
	/** A seat's world frame (see the class comment); false if there is no such seat. */
	UFUNCTION(BlueprintPure, Category = "Train") bool GetSeat(int32 Seat, FTransform& Out) const;
	/** Which car a seat is in (0 front outbound). */
	UFUNCTION(BlueprintPure, Category = "Train") int32 GetSeatCar(int32 Seat) const;
	/** Doorways (both sides): the sill's outside middle (world cm) and whether it faces the platform side. */
	UFUNCTION(BlueprintPure, Category = "Train") int32 NumDoors() const { return Doors.Num(); }
	UFUNCTION(BlueprintPure, Category = "Train") FVector GetDoorPoint(int32 Door) const;
	/** Is a world point inside one of the cars (for the player's ride)? */
	UFUNCTION(BlueprintPure, Category = "Train") bool IsInside(const FVector& Location) const;

	/** The water's answer (tests read its wetness and particles). */
	UFUNCTION(BlueprintPure, Category = "Train") ULyudTrainWake* GetWake() const { return Wake; }
	UFUNCTION(BlueprintPure, Category = "Train") int32 NumGulls() const { return Gulls.Num(); }

	/** Wears the Yellow Arrow's livery now (bright yellow with a dark band) instead of the everyday cream and green. */
	UFUNCTION(BlueprintPure, Category = "Train") bool IsYellowArrow() const { return bYellowLivery; }

	/** cm over the floor. */
	static constexpr float SeatHeight = 42.f;

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	/** The free seat the player stands by and looks at (within 1.4 m), or -1. E sits them down there, E again (or a
	 *  step, or Space) gets them up; seated, they ride with the car. */
	UFUNCTION(BlueprintCallable, Category = "Train") int32 SeatInView() const;
	/** Sits the player on a seat at once (tests). */
	UFUNCTION(BlueprintCallable, Category = "Train") bool SitPlayer(int32 Seat);
	/** As the player's E: sit on the seat in view, or get up (tests). */
	UFUNCTION(BlueprintCallable, Category = "Train") void Use() { OnUse(); }
	/** The seat the player sits on, or -1. */
	UFUNCTION(BlueprintPure, Category = "Train") int32 GetPlayerSeat() const { return PlayerSeat; }

	struct FCar
	{
		TObjectPtr<USceneComponent> Root;
		double S = 0.0;    // its middle along the line
	};

private:
	void BuildCar(int32 C);
	/** Repaints the cars' outside: the kit's slots RL_cream / RL_green take the Yellow Arrow's yellow, RL_orange its band;
	 *  false gives the kit's own paint back. Only on a change (a material set re-creates the render state). */
	void ApplyLivery(bool bYellow);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LiveryParts;
	bool bYellowLivery = false;
	void CarryPlayer(const TArray<FTransform>& Old);
	void OnUse();
	/** R on the train's seat: the book on loan opens (the seat's own line holds the prompt, so "E — read" never showed here). */
	void OnRead();
	void UpdateSeatPrompt(float DeltaSeconds);
	FTransform SeatWorld(int32 Seat) const;
	int32 PlayerSeat = -1;
	float PromptTimer = 0.f;
	bool bPromptShown = false;
	/** The seat line last asked for (0 none, 1 sit, 2 stand, 3 stand or read) and the language it was written in. */
	int32 SeatPromptKind = 0;
	FString SeatPromptLanguage;
	void UpdateLights();
	/** What the lamps were last set for: twilight's dusk and dark (0..1), the lead car and how many cars had them.
	 *  Every glow written re-uploads its material instance on the render thread, so they are set again only after a
	 *  visible change (the sun moves the twilight slowly; by day and night nothing changes at all). */
	float LitDusk = -1.f;
	float LitDark = -1.f;
	int32 LitLead = -1;
	int32 LitCars = -1;
	void UpdateDoors(float DeltaSeconds);
	void UpdateSound(float DeltaSeconds, const FLyudTrainInfo& Prev);
	void UpdateGulls(float DeltaSeconds);
	FTransform CarFrame(double S) const;

	UPROPERTY(Transient) TObjectPtr<ULyudRailwaySubsystem> Railway;
	int32 Index = 0;
	FLyudTrainInfo Info;
	TArray<FCar> Cars;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> CarRoots;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Bodies;
	struct FDoor { int32 Car = 0; double X = 0.0; int32 Side = 1; TWeakObjectPtr<UStaticMeshComponent> LeafA, LeafB; TWeakObjectPtr<UBoxComponent> Gate; };
	TArray<FDoor> Doors;
	float DoorOpen = 0.f;          // 0 shut .. 1 open
	bool bDoorsInit = true;
	struct FSeat { int32 Car = 0; FTransform Local; };
	TArray<FSeat> Seats;
	struct FCarMats { TObjectPtr<UMaterialInstanceDynamic> Lamp, Head, Tail, Sign; };
	TArray<FCarMats> CarMats;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> KeepMats;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UMaterialInterface>> Mats;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<USoundBase>> Sounds;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> GullSounds;
	/** Each species' call, looked up once (null: it has none), so a call doesn't Printf a path and LoadObject. */
	UPROPERTY(Transient) TMap<FName, TObjectPtr<USoundBase>> GullCalls;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> CabinLights;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> HeadLights;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> RunAtten;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> JointAtten;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> HornAtten;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Motor;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Wheels;
	/** The volume and pitch last sent to Motor and Wheels: each setter is a command to the audio thread, sent only when it moved. */
	float SentMotorVolume = -1.f, SentMotorPitch = -1.f, SentWheelsVolume = -1.f, SentWheelsPitch = -1.f;
	UPROPERTY(Transient) TObjectPtr<ULyudTrainWake> Wake;
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Floors;
	struct FGull { TWeakObjectPtr<class ABirdActor> Bird; FVector Vel = FVector::ZeroVector; FVector Offset = FVector::ZeroVector; float Phase = 0.f; float NextCall = 5.f; bool bFlap = false; };
	TArray<FGull> Gulls;
	float GullAway = 0.f;
	TWeakObjectPtr<AActor> Sky;
	double LastS = 0.0;
	bool bWasVisible = true;
	/** The cars were put on the line once (Place skips a car whose S has not moved since only after that). */
	bool bCarsPlaced = false;
	/** PlaceAfresh: the clock went back to the save's (ULyudSaveSubsystem::ApplyPending), the cars must not carry the player
	 *  put at his saved spot by the step back from where they were a frame before the load. */
	bool bPlaceAfresh = false;
	/** Seconds since a far train's cars were last moved (Place moves them 20 or 10 times a second from 300 m or 1.5 km). */
	float CarsUnplaced = 0.f;
	/** A far frame left some car short of its S: the next placing frame moves every car, standing or not. */
	bool bCarsBehind = false;
	// Place's per-frame scratch (Reset, not reallocated): the cars' transforms before the move, the wheels for the wake
	TArray<FTransform> OldCars;
	TArray<FVector> WakeWheels;
	TWeakObjectPtr<APawn> Rider;
	TWeakObjectPtr<APawn> TickOrderFor;    // the character made to tick after this train
public:
	/** Length of a car (m) and the gap between two (m). */
	double CarLength = 16.0;
	double CarGap = 0.9;
	int32 NumCars = 2;
};

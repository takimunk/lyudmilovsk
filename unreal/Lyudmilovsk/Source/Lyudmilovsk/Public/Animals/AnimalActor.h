#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Animals/AnimalLife.h"
#include "AnimalActor.generated.h"

class USkeletalMeshComponent;
class UAnimalAnimInstance;
class UAnimSequence;

/**
 * A cat or dog up close: its breed's furred skeletal mesh (/Game/Animals/<Breed>/SK_<Breed>, four LODs: fur shells
 * near, none far) in one of the breed's coats, playing its clips by what it does. It only animates; the animal life
 * (or a test) moves it and says what it does. Forward +X, up +Z, the origin on the ground between the feet.
 *
 *   SetActivity picks the clip; moving, the gait follows the speed (walk, trot, gallop, a cat's stalk), each played at
 *   speed / its stride speed so the feet don't slide. SetLookTarget turns the head; Bark/Meow/Hiss open the mouth;
 *   SetMood sets the tail's wag and the ears (a wagging dog, a cat's flat ears and lashing tail).
 * Console: Animal.Spawn <Breed> [coat] [activity] spawns one in front of the camera (testing).
 */
UCLASS()
class LYUDMILOVSK_API AAnimalActor : public AActor
{
	GENERATED_BODY()

public:
	AAnimalActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animal")
	TObjectPtr<USkeletalMeshComponent> Body;

	/** Cat, Laika, Shepherd, Mutt; set before BeginPlay or call SetBreed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animal")
	FName Breed = TEXT("Cat");

	/** The coat's index in the breed's list (Content/AnimalsData/animal_bodies.json). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animal")
	int32 Coat = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animal")
	EAnimalActivity InitialActivity = EAnimalActivity::Stand;

	/** Overall scale (a kitten, a small dog of its breed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animal")
	float Size = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animal")
	int32 Seed = 0;

	UFUNCTION(BlueprintCallable, Category = "Animal")
	bool SetBreed(FName InBreed, int32 InCoat);

	/** What it does now, and its ground speed (cm/s) for the gait. */
	UFUNCTION(BlueprintCallable, Category = "Animal")
	void SetActivity(EAnimalActivity Activity, float SpeedCms = 0.f);

	UFUNCTION(BlueprintPure, Category = "Animal")
	EAnimalActivity GetActivity() const { return Act; }

	UFUNCTION(BlueprintCallable, Category = "Animal")
	void SetLookTarget(FVector WorldPoint, bool bActive = true);

	/** Tail and ears: Excite 0..1 (a dog's wag, a cat's lashing tail), Fear 0..1 (ears back), Friendly 0..1 (a dog's soft wag). */
	UFUNCTION(BlueprintCallable, Category = "Animal")
	void SetMood(float Excite, float Fear, float Friendly);

	/** A bark, a meow, a hiss, a growl: the mouth opens with it. */
	UFUNCTION(BlueprintCallable, Category = "Animal")
	void Vocalize(FName Sound);

	UFUNCTION(BlueprintPure, Category = "Animal")
	bool IsCat() const
	{
		// made once: an FName against text is a case-blind string compare, on each of the few calls per body a frame; two
		// names compare as numbers
		static const FName CatBreed(TEXT("Cat"));
		return Breed == CatBreed;
	}

	/** Where its life has it this frame (the renderer, every frame): with lyud.Anim.Smooth the body follows through
	 *  springs (LyudMotion.h): the height and the lie on the slope ease (a kerb, bumpy ground), far off (bFar: its life
	 *  moves it in steps of a fraction of a second) the place and the heading too. ResetPlace: the next one is a jump.
	 *  Dt: the time since it was last placed (below zero: this frame's). */
	void Place(const FVector& Location, float YawDeg, float PitchDeg, float RollDeg, bool bFar, float Dt = -1.f);
	void ResetPlace() { bPlaced = false; }
	/** Far off the pose is worked out less often (the townsfolk's update rate, scaled to its size): after the mesh or
	 *  Size changes. */
	void FitAnimRate();
	/** Far off (the renderer: past 50 m) the tick that eases the tail, the jaw, the ears, the look and the eyes runs 20
	 *  times a second, the rate the engine works the pose out at there (FitAnimRate: every third frame at 60 Hz); its
	 *  easing takes the time since its last tick. Near: every frame. */
	void SetFarTick(bool bFar)
	{
		const float Want = bFar ? 0.05f : 0.f;
		if (PrimaryActorTick.TickInterval != Want)
		{
			SetActorTickInterval(Want);
		}
	}

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	bool bPlaced = false;
	FVector ShownPos = FVector::ZeroVector, ShownVel = FVector::ZeroVector;
	float ShownYaw = 0.f, ShownPitch = 0.f, ShownRoll = 0.f, YawVel = 0.f, PitchVel = 0.f, RollVel = 0.f;
	EAnimalActivity Act = EAnimalActivity::Stand;
	float Speed = 0.f;
	FName PlayingClip;
	bool bLookActive = false;
	FVector LookWorld = FVector::ZeroVector;
	float LookWeight = 0.f;
	float Excite = 0.f, Fear = 0.f, Friendly = 0.5f;
	float JawPulse = 0.f, JawHold = 0.f;
	int32 JawTrain = 0;                // more barks to come in this call (a glad call is two or three)
	float JawTrainTimer = 0.f;
	float WagPhase = 0.f;
	float Pant = 0.f;
	FRandomStream Rng;
	TMap<FName, float> ClipSpeeds;     // cm/s of the locomotion clips (stride / cycle)

	UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequence>> Clips;
	/** Her collar, for a breed that wears one (Maru): the cord on the neck and the swinging, jingling tag. */
	UPROPERTY(Transient) TObjectPtr<class UAnimalCollarComponent> Collar;
	void UpdateCollar();
	/** Her own eyeballs (a breed with "eyeballs" in animal_bodies.json: Maru): on the head bone where the generated
	 *  head's eyes are, the iris turned toward what she looks at (else straight on, with small saccades); the eyeballs
	 *  joined into the body are hidden. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Eyeballs;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> EyeMIDs;
	FVector2D EyeSaccade = FVector2D::ZeroVector;
	float EyeSaccadeAt = 0.f;
	float EyeClock = 0.f;
	FVector EyeGaze[2] = { FVector::ForwardVector, FVector::ForwardVector };
	/** Her painted eyes (a breed with painted_eyes): the body's material instances and each eye in the head bone's frame. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> BodyMIDs;
	FVector PaintedInHead[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector PaintedNInHead[2] = { FVector::ForwardVector, FVector::ForwardVector };
	float PaintedR[2] = { 1.f, 1.f };
	FVector PaintShift[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** What the eyes' material instances were last given. Each write re-uploads the instance's uniform buffer on the
	 *  render thread (the painted eyes: every body material), so a gaze that has not moved, or an animal nobody sees,
	 *  is not written again. */
	FVector SentGaze[2] = { FVector(1e6), FVector(1e6) };
	FVector SentShift[2] = { FVector(1e6), FVector(1e6) };
	void UpdateEyes();
	void TickEyes(float DeltaSeconds);

	UAnimalAnimInstance* Anim() const;
	UAnimSequence* Clip(FName Name) const;
	void ApplyCoat();
	void UpdateClip(float BlendTime);
	FName ClipFor(EAnimalActivity A) const;
};

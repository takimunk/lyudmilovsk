#include "City/LyudFairGoods.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LyudGoodsItem.h"
#include "LyudPrimitive.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sky/LyudSky.h"
#include "Weather/LyudWind.h"

// (a named namespace: unity builds never see two helpers of one name)
namespace LyudFairGoodsKit
{
	/** Where the stick's (or the cone's) lower end is under the fist's middle, cm: the fist is about 8 cm wide. */
	constexpr float BelowFist = 4.5f;
	/** A pinwheel's wheel over the fist, a balloon's string, a lantern's bail and its paper's middle under the fist. */
	constexpr float WheelZ = 28.5f;
	constexpr float WheelOut = 1.1f;
	constexpr float BalloonString = 70.f;
	constexpr float LanternBail = 6.f;
	constexpr float LanternMid = 13.5f;
	/** A stick's (or the paper cone's narrow end's) thickness where the fist holds it. */
	constexpr float StickRadius = 0.35f;
	constexpr float ConeGripRadius = 1.3f;
	constexpr float LoopRadius = 0.7f;

	const FLinearColor Wood(0.80f, 0.66f, 0.44f);
	const FLinearColor PaperStick(0.94f, 0.93f, 0.88f);
	const FLinearColor Newsprint(0.86f, 0.83f, 0.74f);

	UStaticMesh* Shape(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}

	/** An engine shape of Size cm at Loc (Parent's frame), in a shared colour; moving, no collision, out of Lumen. */
	UStaticMeshComponent* Add(ALyudGoodsItem& Item, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Loc, const FVector& Size,
		const FLinearColor& Color, const FRotator& Rot = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(&Item);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(Parent);
		C->SetRelativeLocation(Loc);
		C->SetRelativeRotation(Rot);
		C->SetRelativeScale3D(Size / 100.f);
		LyudPrimitive::MovingNoLumen(C);
		if (UMaterialInstanceDynamic* MID = ALyudGoodsItem::SharedMaterial(LyudPrimitive::BasicShapeMaterial(), Color))
		{
			C->SetMaterial(0, MID);
		}
		C->RegisterComponent();
		return C;
	}

	FLinearColor Shade(const FLinearColor& C, float K)
	{
		return FLinearColor(FMath::Clamp(C.R * K, 0.f, 1.f), FMath::Clamp(C.G * K, 0.f, 1.f), FMath::Clamp(C.B * K, 0.f, 1.f), 1.f);
	}

	/** A ball on a stick (Stick): the head's height and middle, the stick's top (where the head sits). */
	struct FStickDims
	{
		bool bFloss = false;
		float HeadH = 7.f, HeadZ = 13.f, Top = 10.f, StickR = StickRadius;
	};

	FStickDims StickDims(const FVector& S)
	{
		FStickDims D;
		D.bFloss = S.X > 12.f;
		D.HeadH = D.bFloss ? S.Z * 0.5f : S.X * 0.92f;
		D.StickR = D.bFloss ? 0.45f : StickRadius;
		D.Top = -BelowFist + (S.Z - D.HeadH);
		D.HeadZ = D.Top + D.HeadH * 0.5f - (D.bFloss ? 1.f : 0.6f);
		return D;
	}

	/** A flat sweet on its stick (Lolly): the stick's top. Its flat face is the XZ plane (thin along Y). */
	constexpr float LollyStick = 10.f;

	/** The paper cone (PaperCone): its height, apex under the fist, rim over it. */
	constexpr float ConeH = 11.f;
	constexpr float ConeApex = -4.f;

	/** The thumb-up fist: the handle (the actor's Z) across the palm out of the thumb's side, the actor's X out of the palm, its
	 *  Y along the fingers; the handle's middle Out cm off the palm's skin and a little toward the knuckles. */
	FTransform ThumbUp(float Out)
	{
		const FMatrix M(FVector(0.f, 0.f, 1.f), FVector(1.f, 0.f, 0.f), FVector(0.f, 1.f, 0.f), FVector::ZeroVector);
		return FTransform(FQuat(M), FVector(1.f, 0.f, Out));
	}

	/** The fist held thumb up, the fingers forward (Fwd, Right in the look's frame), the palm to the middle (as the kite's line). */
	FHeroHoldPose Fist(const FVector& Pos, float Fwd, float Right)
	{
		FHeroHoldPose P;
		const FVector X = FVector(Fwd, Right, 0.f).GetSafeNormal();
		P.Pos = Pos;
		P.FingerDir = X;
		// thumb up: the palm's +Y (Z x X) is up
		P.PalmNormal = FVector(X.Y, -X.X, 0.f);
		P.Curl = 1.f;
		P.PitchFollow = 0.3f;
		P.BlendTime = 0.5f;
		return P;
	}
}

namespace LyudFairGoods
{
	bool HasHandle(ELyudItemLook Look)
	{
		return Look == ELyudItemLook::Stick || Look == ELyudItemLook::Lolly || Look == ELyudItemLook::PaperCone || IsToy(Look);
	}

	bool IsToy(ELyudItemLook Look)
	{
		return Look == ELyudItemLook::Balloon || Look == ELyudItemLook::Pinwheel || Look == ELyudItemLook::Lantern;
	}

	bool Build(ALyudGoodsItem& Item, const FLyudItemDef& Def)
	{
		using namespace LyudFairGoodsKit;
		if (!HasHandle(Def.Look))
		{
			return false;
		}
		USceneComponent* Root = Item.GetRootComponent();
		UStaticMesh* Cube = Shape(TEXT("Cube"));
		UStaticMesh* Cyl = Shape(TEXT("Cylinder"));
		UStaticMesh* Cone = Shape(TEXT("Cone"));
		UStaticMesh* Ball = Shape(TEXT("Sphere"));
		const FVector S = Def.Size;
		const FLinearColor C = Def.Tint;
		switch (Def.Look)
		{
		case ELyudItemLook::Stick:
		{
			// a candy apple: the apple in red caramel, a pool of caramel set round its foot, on a birch stick; with nuts, a band of
			// crushed nuts over the lower half; candy floss: a big soft ball (three, run together) on a paper stick
			const FStickDims D = StickDims(S);
			const float StickL = D.Top + BelowFist + 1.5f;
			Add(Item, Root, Cyl, FVector(0.f, 0.f, -BelowFist + StickL * 0.5f), FVector(D.StickR * 2.f, D.StickR * 2.f, StickL), D.bFloss ? PaperStick : Wood);
			const FVector Anchor(0.f, 0.f, D.Top);
			if (D.bFloss)
			{
				Item.AddEdible(Add(Item, Root, Ball, FVector(0.f, 0.f, D.HeadZ), FVector(S.X, S.Y, D.HeadH), C), Anchor);
				Item.AddEdible(Add(Item, Root, Ball, FVector(S.X * 0.2f, S.Y * 0.12f, D.HeadZ + D.HeadH * 0.2f), FVector(S.X, S.Y, D.HeadH) * 0.68f,
					Shade(C, 1.04f)), Anchor);
				Item.AddEdible(Add(Item, Root, Ball, FVector(-S.X * 0.17f, -S.Y * 0.15f, D.HeadZ - D.HeadH * 0.12f), FVector(S.X, S.Y, D.HeadH) * 0.7f,
					Shade(C, 0.97f)), Anchor);
			}
			else
			{
				Item.AddEdible(Add(Item, Root, Ball, FVector(0.f, 0.f, D.HeadZ), FVector(S.X, S.Y, D.HeadH), C), Anchor);
				Item.AddEdible(Add(Item, Root, Ball, FVector(0.f, 0.f, D.HeadZ - D.HeadH * 0.42f), FVector(S.X * 1.12f, S.Y * 1.12f, 1.3f), Shade(C, 0.8f)), Anchor);
				Item.AddEdible(Add(Item, Root, Cyl, FVector(0.f, 0.f, D.HeadZ + D.HeadH * 0.49f), FVector(0.4f, 0.4f, 1.1f), FLinearColor(0.22f, 0.13f, 0.06f)), Anchor);
				if (Def.Id == TEXT("candy_apple_nut"))
				{
					Item.AddEdible(Add(Item, Root, Ball, FVector(0.f, 0.f, D.HeadZ - D.HeadH * 0.2f), FVector(S.X * 1.07f, S.Y * 1.07f, D.HeadH * 0.58f),
						FLinearColor(0.80f, 0.62f, 0.40f)), Anchor);
				}
			}
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, D.StickR, 3.f);
			return true;
		}
		case ELyudItemLook::Lolly:
		{
			// a sugar rooster (amber, flat, on a thin white stick: the fair's «петушок»), or a round lollipop
			const float T = FMath::Max(S.Y, 0.4f);
			const float Top = -BelowFist + LollyStick;
			Add(Item, Root, Cyl, FVector(0.f, 0.f, -BelowFist + (LollyStick + 1.f) * 0.5f), FVector(0.5f, 0.5f, LollyStick + 1.f), PaperStick);
			const FVector Anchor(0.f, 0.f, Top);
			if (Def.Id == TEXT("lollipop_rooster"))
			{
				Item.AddEdible(Add(Item, Root, Ball, FVector(0.f, 0.f, Top + 1.9f), FVector(5.f, T, 4.2f), C), Anchor);                         // the body
				Item.AddEdible(Add(Item, Root, Ball, FVector(1.7f, 0.f, Top + 4.6f), FVector(2.4f, T, 2.4f), C), Anchor);                       // the head
				Item.AddEdible(Add(Item, Root, Ball, FVector(1.5f, 0.f, Top + 6.f), FVector(1.5f, T * 0.9f, 1.1f), Shade(C, 1.15f)), Anchor);   // the comb
				Item.AddEdible(Add(Item, Root, Ball, FVector(3.f, 0.f, Top + 4.5f), FVector(1.1f, T * 0.8f, 0.6f), Shade(C, 1.1f)), Anchor);    // the beak
				Item.AddEdible(Add(Item, Root, Ball, FVector(-2.5f, 0.f, Top + 3.6f), FVector(2.1f, T * 0.9f, 3.4f), Shade(C, 0.9f)), Anchor);  // the tail
			}
			else
			{
				const float W = FMath::Max(S.X, 3.f);
				// (the engine's cylinder stands along Z: rolled onto Y, its round face is the sweet's face)
				Item.AddEdible(Add(Item, Root, Cyl, FVector(0.f, 0.f, Top + W * 0.5f - 0.3f), FVector(W, W, T), C, FRotator(0.f, 0.f, 90.f)), Anchor);
				Item.AddEdible(Add(Item, Root, Cyl, FVector(0.f, 0.f, Top + W * 0.5f - 0.3f), FVector(W * 0.55f, W * 0.55f, T + 0.1f), Shade(C, 1.2f),
					FRotator(0.f, 0.f, 90.f)), Anchor);
			}
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, 0.25f, 3.f);
			return true;
		}
		case ELyudItemLook::PaperCone:
		{
			// a cone twisted from a sheet of paper, point down (the engine's cone turned over), the sugared nuts heaped over its rim
			const float R = S.X * 0.5f;
			Add(Item, Root, Cone, FVector(0.f, 0.f, ConeApex + ConeH * 0.5f), FVector(S.X, S.Y, ConeH), Newsprint, FRotator(0.f, 0.f, 180.f));
			Add(Item, Root, Cyl, FVector(0.f, 0.f, ConeApex + ConeH - 0.2f), FVector(S.X + 0.3f, S.Y + 0.3f, 0.4f), Shade(Newsprint, 0.9f));
			const float Rim = ConeApex + ConeH;
			const FVector Anchor(0.f, 0.f, Rim - 0.8f);
			static const FVector NutHeap[] = { { 0.f, 0.f, 1.9f }, { 0.5f, -0.45f, 0.8f }, { -0.5f, 0.5f, 0.8f }, { 0.55f, 0.55f, 0.6f },
				{ -0.6f, -0.5f, 0.6f }, { 0.f, 0.6f, 1.3f }, { 0.1f, -0.65f, 1.2f } };
			for (int32 K = 0; K < (int32)UE_ARRAY_COUNT(NutHeap); ++K)
			{
				const float D = 2.3f - 0.15f * (K % 3);
				Item.AddEdible(Add(Item, Root, Ball, FVector(NutHeap[K].X * R, NutHeap[K].Y * R, Rim + NutHeap[K].Z), FVector(D, D * 0.9f, D * 0.8f),
					Shade(C, 0.9f + 0.08f * (K % 3))), Anchor);
			}
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, ConeGripRadius, 1.8f);
			return true;
		}
		case ELyudItemLook::Balloon:
		{
			// the balloon on its string: everything on the pivot at the string's loop (ULyudFairToyMotion turns it up and lets it trail)
			ULyudFairToyMotion* Pivot = NewObject<ULyudFairToyMotion>(&Item);
			Pivot->SetupAttachment(Root);
			Pivot->RegisterComponent();
			Add(Item, Pivot, Ball, FVector::ZeroVector, FVector(1.4f, 1.4f, 2.6f), PaperStick);                                 // the loop wound round the fingers
			UStaticMeshComponent* String = Add(Item, Pivot, Cyl, FVector(0.f, 0.f, BalloonString * 0.5f), FVector(0.15f, 0.15f, BalloonString), PaperStick);
			String->SetCastShadow(false);
			Add(Item, Pivot, Cone, FVector(0.f, 0.f, BalloonString + 0.7f), FVector(1.5f, 1.5f, 1.6f), Shade(C, 0.8f));     // the knot
			Add(Item, Pivot, Ball, FVector(0.f, 0.f, BalloonString + 1.2f + S.Z * 0.5f), S, C);
			Pivot->Setup(ELyudFairToyKind::Float, BalloonString + 1.2f + S.Z * 0.5f);
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, LoopRadius, 1.2f);
			return true;
		}
		case ELyudItemLook::Pinwheel:
		{
			// four paper blades, each twisted, on a pin through a wooden stick; the wheel faces +Y
			const float StickL = WheelZ + BelowFist + 1.f;
			Add(Item, Root, Cyl, FVector(0.f, 0.f, -BelowFist + StickL * 0.5f), FVector(0.8f, 0.8f, StickL), PaperStick);
			ULyudFairToyMotion* Wheel = NewObject<ULyudFairToyMotion>(&Item);
			Wheel->SetupAttachment(Root);
			Wheel->SetRelativeLocation(FVector(0.f, WheelOut, WheelZ));
			Wheel->RegisterComponent();
			const FLinearColor Blades[4] = { C, FLinearColor(0.86f, 0.16f, 0.12f), FLinearColor(0.95f, 0.78f, 0.15f), FLinearColor(0.22f, 0.62f, 0.3f) };
			const float Reach = FMath::Clamp(S.Y * 0.5f, 5.f, 9.f);
			for (int32 K = 0; K < 4; ++K)
			{
				const float A = 45.f + 90.f * K;
				const float Rad = FMath::DegreesToRadians(A);
				// along its radius (the cube's X pitched round the axle), turned 28 degrees about it to catch the air
				Add(Item, Wheel, Cube, FVector(FMath::Cos(Rad), 0.f, FMath::Sin(Rad)) * (Reach * 0.5f), FVector(Reach, 0.1f, Reach * 0.55f), Blades[K],
					FRotator(A, 0.f, 28.f));
			}
			Add(Item, Wheel, Ball, FVector(0.f, 0.3f, 0.f), FVector(1.3f, 1.4f, 1.3f), PaperStick);                          // the hub
			Add(Item, Wheel, Cyl, FVector(0.f, -0.6f, 0.f), FVector(0.3f, 0.3f, 1.6f), FLinearColor(0.5f, 0.5f, 0.52f), FRotator(0.f, 0.f, 90.f));  // the pin
			Wheel->Setup(ELyudFairToyKind::Spin, 0.f);
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, 0.4f, 3.f);
			return true;
		}
		case ELyudItemLook::Lantern:
		{
			// a ribbed paper lantern with red caps, hung from a wire bail; after sunset a warm lit shell over the paper and a small light
			ULyudFairToyMotion* Pivot = NewObject<ULyudFairToyMotion>(&Item);
			Pivot->SetupAttachment(Root);
			Pivot->RegisterComponent();
			const FLinearColor Wire(0.12f, 0.12f, 0.12f), Cap(0.42f, 0.08f, 0.05f);
			const float D = FMath::Max(S.X, 8.f) * 1.3f, Mid = -LanternMid;
			Add(Item, Pivot, Ball, FVector::ZeroVector, FVector(1.2f, 1.2f, 1.8f), Wire);                                       // the bail's loop
			Add(Item, Pivot, Cyl, FVector(0.f, 0.f, -LanternBail * 0.5f), FVector(0.2f, 0.2f, LanternBail), Wire);
			Add(Item, Pivot, Cyl, FVector(0.f, 0.f, -LanternBail - 0.5f), FVector(D * 0.42f, D * 0.42f, 1.f), Cap);
			Add(Item, Pivot, Ball, FVector(0.f, 0.f, Mid), FVector(D, D, D), C);
			// the ribs: thin discs whose edges just stand out of the paper (the ball's width at their height)
			for (const float Z : { -0.27f, 0.f, 0.27f })
			{
				const float W = D * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square(2.f * Z))) + 0.3f;
				Add(Item, Pivot, Cyl, FVector(0.f, 0.f, Mid + Z * D), FVector(W, W, 0.35f), Shade(C, 0.62f));
			}
			Add(Item, Pivot, Cyl, FVector(0.f, 0.f, Mid - D * 0.5f + 0.2f), FVector(D * 0.36f, D * 0.36f, 0.8f), Cap);
			// lit: a shell a little over the paper in the glow material (hidden by day), and the light inside
			UStaticMeshComponent* Shell = Add(Item, Pivot, Ball, FVector(0.f, 0.f, Mid), FVector(D + 0.4f, D + 0.4f, D + 0.4f), C);
			Shell->SetCastShadow(false);
			Shell->SetVisibility(false);
			UPointLightComponent* Light = NewObject<UPointLightComponent>(&Item);
			Light->SetupAttachment(Pivot);
			Light->SetRelativeLocation(FVector(0.f, 0.f, Mid));
			Light->SetIntensityUnits(ELightUnits::Lumens);
			Light->SetIntensity(0.f);
			Light->SetLightColor(FLinearColor(1.f, 0.62f, 0.3f));
			Light->SetAttenuationRadius(480.f);
			Light->SetSourceRadius(D * 0.4f);
			Light->SetCastShadows(false);
			Light->SetLightingChannels(true, true, false);
			Light->SetVisibility(false);
			Light->RegisterComponent();
			Pivot->Setup(ELyudFairToyKind::Hang, LanternMid, Shell, Light);
			Item.SetGrip(FVector::ZeroVector, FVector::UpVector, LoopRadius, 1.f);
			return true;
		}
		default:
			return false;
		}
	}

	bool Grip(FName Id, FLyudFairGrip& Out)
	{
		using namespace LyudFairGoodsKit;
		const FLyudItemDef* Def = ULyudInventory::FindDef(Id);
		if (!Def || !HasHandle(Def->Look))
		{
			return false;
		}
		const FVector S = Def->Size;
		Out = FLyudFairGrip();
		// the sweets: carried thumb up a hand lower than any food (it stands up over the fist into the bottom of the view), at the
		// mouth the fist turned in so the thing's +X (out of the palm) faces the lips
		Out.Carry = Fist(FVector(42.f, 16.f, -31.f), 1.f, -0.15f);
		Out.Mouth = Fist(FVector::ZeroVector, 0.6f, -0.8f);
		switch (Def->Look)
		{
		case ELyudItemLook::Stick:
		{
			const FStickDims D = StickDims(S);
			Out.InPalm = ThumbUp(D.StickR + 1.1f);
			Out.MouthFull = FVector(S.X * 0.5f, 0.f, D.HeadZ);
			Out.MouthEmpty = FVector(0.6f, 0.f, D.Top + 0.6f);
			return true;
		}
		case ELyudItemLook::Lolly:
		{
			const float Top = -BelowFist + LollyStick;
			const bool bRooster = Id == TEXT("lollipop_rooster");
			const float W = FMath::Max(S.X, 3.f);
			Out.InPalm = ThumbUp(1.35f);
			Out.MouthFull = bRooster ? FVector(2.9f, 0.f, Top + 4.5f) : FVector(W * 0.5f, 0.f, Top + W * 0.5f);
			Out.MouthEmpty = FVector(0.5f, 0.f, Top + 1.f);
			return true;
		}
		case ELyudItemLook::PaperCone:
		{
			Out.InPalm = ThumbUp(ConeGripRadius + 1.1f);
			Out.MouthFull = FVector(S.X * 0.25f, 0.f, ConeApex + ConeH + 1.6f);
			Out.MouthEmpty = FVector(0.5f, 0.f, ConeApex + ConeH - 0.6f);
			return true;
		}
		// the toys: their "mouth" point lies Ahead cm behind what is brought up (the actor's +Y runs along the fingers, ahead, at
		// the face), so that comes up that far before the lips, not to them; nothing is pushed in
		case ELyudItemLook::Balloon:
			// low at the side, the string up past the view; tugged: the fist comes up before the face
			Out.InPalm = ThumbUp(LoopRadius + 1.1f);
			Out.Carry = Fist(FVector(36.f, 22.f, -36.f), 1.f, -0.1f);
			Out.Mouth = Out.Carry;
			Out.MouthFull = Out.MouthEmpty = FVector(0.f, -30.f, 0.f);
			Out.Push = 0.f;
			return true;
		case ELyudItemLook::Pinwheel:
			// before the chest, the wheel (facing ahead) at the bottom of the view; blown on from a hand's breadth away
			Out.InPalm = ThumbUp(0.4f + 1.1f);
			Out.Carry = Fist(FVector(38.f, 19.f, -40.f), 1.f, -0.12f);
			Out.Mouth = Fist(FVector::ZeroVector, 1.f, -0.05f);
			Out.MouthFull = Out.MouthEmpty = FVector(0.f, WheelOut - 11.f, WheelZ);
			Out.Push = 0.f;
			return true;
		case ELyudItemLook::Lantern:
			// held up before the chest, the lantern under the fist; lifted: up before the face, to see by it
			Out.InPalm = ThumbUp(LoopRadius + 1.1f);
			Out.Carry = Fist(FVector(44.f, 15.f, -10.f), 1.f, -0.1f);
			Out.Mouth = Out.Carry;
			Out.MouthFull = Out.MouthEmpty = FVector(0.f, -30.f, 0.f);
			Out.Push = 0.f;
			return true;
		default:
			return false;
		}
	}
}

// ------------------------------------------------------------------ ULyudFairToyMotion

ULyudFairToyMotion::ULyudFairToyMotion()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// after the animation: the hand bone it rides on has moved this frame
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	bAutoActivate = true;
	SetMobility(EComponentMobility::Movable);
}

void ULyudFairToyMotion::Setup(ELyudFairToyKind InKind, float InLength, UStaticMeshComponent* InGlow, UPointLightComponent* InLight)
{
	Kind = InKind;
	Length = FMath::Max(InLength, 1.f);
	Glow = InGlow;
	Light = InLight;
	if (Glow)
	{
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Base)
		{
			GlowMaterial = UMaterialInstanceDynamic::Create(Base, this);
			GlowMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.6f, 0.26f));
			GlowMaterial->SetScalarParameterValue(TEXT("Intensity"), 0.f);
			Glow->SetMaterial(0, GlowMaterial);
		}
	}
	const FVector P = GetComponentLocation();
	Phase = FMath::Frac((float)(P.X * 0.0137 + P.Y * 0.0071)) * 2.f * PI;
	// a lantern made after dark is lit at once (not fading up in the shop's hands)
	SunIn = 0.f;
	Lit = -1.f;
}

void ULyudFairToyMotion::Blow(float Strength)
{
	Puff = FMath::Max(Puff, 45.f * FMath::Clamp(Strength, 0.f, 2.f));
}

void ULyudFairToyMotion::StepSwing(float Dt, const FVector& AirRel, const FVector& Accel)
{
	// the tip's sideways offset (per unit of length) is a damped spring pulled toward where the air holds it and pushed back by the
	// pivot's acceleration (a pendulum's: the lantern under it, the balloon over it alike lag behind a start)
	const bool bFloat = Kind == ELyudFairToyKind::Float;
	const float W2 = bFloat ? 5.f : 980.f / Length;
	const float Damp = bFloat ? 1.6f : 2.2f;
	const float Drag = bFloat ? 0.004f : 0.0004f;
	const float MaxTip = bFloat ? 1.5f : 1.2f;
	FVector2D Target(AirRel.X * Drag, AirRel.Y * Drag);
	if (Target.Size() > MaxTip * 0.85f)
	{
		Target = Target.GetSafeNormal() * MaxTip * 0.85f;
	}
	const FVector2D Push(Accel.X / Length, Accel.Y / Length);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 240.f), 1, 8);
	const float H = Dt / Steps;
	for (int32 I = 0; I < Steps; ++I)
	{
		SwingRate += ((Target - Swing) * W2 - SwingRate * Damp - Push) * H;
		Swing += SwingRate * H;
	}
	if (Swing.Size() > MaxTip)
	{
		Swing = Swing.GetSafeNormal() * MaxTip;
		SwingRate *= 0.5f;
	}
}

void ULyudFairToyMotion::StepGlow(float Dt)
{
	SunIn -= Dt;
	if (SunIn <= 0.f)
	{
		SunIn = 1.f;
		// the sky's sun: lit from a little before it sets (the paper glows in the dusk) to after it rises
		const UWorld* World = GetWorld();
		static TWeakObjectPtr<ALyudSky> Sky;
		if (!Sky.IsValid() && World)
		{
			for (TActorIterator<ALyudSky> It(World); It; ++It)
			{
				Sky = *It;
				break;
			}
		}
		const float Alt = Sky.IsValid() && Sky->GetWorld() == World ? Sky->SunAltitude() : 20.f;
		NightWant = FMath::Clamp((3.f - Alt) / 6.f, 0.f, 1.f);
	}
	const float Was = Lit;
	Lit = Lit < 0.f ? NightWant : FMath::FInterpTo(Lit, NightWant, Dt, 0.6f);
	if (FMath::Abs(Lit - Was) < 0.002f && Was >= 0.f)
	{
		return;
	}
	const bool bOn = Lit > 0.02f;
	if (Glow && Glow->IsVisible() != bOn)
	{
		Glow->SetVisibility(bOn);
	}
	if (GlowMaterial)
	{
		GlowMaterial->SetScalarParameterValue(TEXT("Intensity"), 2.2f * Lit);
	}
	if (Light)
	{
		if (Light->IsVisible() != bOn)
		{
			Light->SetVisibility(bOn);
		}
		Light->SetIntensity(70.f * Lit);
	}
}

void ULyudFairToyMotion::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UWorld* World = GetWorld();
	if (!World || DeltaTime <= 0.f)
	{
		return;
	}
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	const float T = (float)World->GetTimeSeconds();

	// how the pivot moves: velocity and acceleration, lightly filtered (a jump of the actor, being handed over or taken from a
	// counter into the hand, is no motion)
	const FVector Pos = GetComponentLocation();
	if (bHasLast)
	{
		const FVector V = (Pos - LastPos) / Dt;
		if (V.SizeSquared() > FMath::Square(2500.f))
		{
			Vel = Acc = FVector::ZeroVector;
		}
		else
		{
			const FVector VelWas = Vel;
			Vel += (V - Vel) * (1.f - FMath::Exp(-Dt / 0.06f));
			Acc += ((Vel - VelWas) / Dt - Acc) * (1.f - FMath::Exp(-Dt / 0.08f));
			Acc = Acc.GetClampedToMaxSize(2000.f);
		}
	}
	LastPos = Pos;
	bHasLast = true;
	WindIn -= Dt;
	if (WindIn <= 0.f)
	{
		WindIn = 0.25f;
		const ULyudWindSubsystem* Air = ULyudWindSubsystem::Get(this);
		Wind = Air ? Air->GetLocalWind(Pos).Velocity * 100.f : FVector::ZeroVector;
	}
	const FVector AirRel = Wind - Vel;

	if (Kind == ELyudFairToyKind::Spin)
	{
		// the air through the wheel: what runs along the axle turns it fully, the rest a little; a puff of breath on top
		const FVector Axle = GetComponentTransform().GetUnitAxis(EAxis::Y);
		const float Along = FMath::Abs(FVector::DotProduct(AirRel, Axle));
		const float Across = (AirRel - Axle * FVector::DotProduct(AirRel, Axle)).Size();
		const float Want = FMath::Min((Along + 0.35f * Across) / 6.f, 40.f) + Puff;
		Puff *= FMath::Exp(-Dt / 1.f);
		Rate += (Want - Rate) * (1.f - FMath::Exp(-Dt / (Want > Rate ? 0.35f : 1.2f)));
		Angle = FMath::Fmod(Angle + Rate * Dt, 2.f * PI);
		SetRelativeRotation(FQuat(FVector(0.f, 1.f, 0.f), Angle));
		return;
	}

	StepSwing(Dt, AirRel, Acc);
	FVector2D Tip = Swing;
	float Yaw = 0.f;
	if (Kind == ELyudFairToyKind::Float)
	{
		// a balloon never quite still: two slow sways across each other, and it turns a little on its string
		Tip += FVector2D(0.06f * FMath::Sin(0.9f * T + Phase) + 0.03f * FMath::Sin(2.3f * T + 2.f * Phase),
			0.05f * FMath::Sin(0.7f * T + Phase + 1.f) + 0.025f * FMath::Sin(1.9f * T + 3.f * Phase));
		Yaw = 25.f * FMath::Sin(0.35f * T + Phase);
	}
	else
	{
		Tip += FVector2D(0.012f * FMath::Sin(1.3f * T + Phase), 0.01f * FMath::Sin(1.1f * T + 2.f * Phase));
		StepGlow(Dt);
	}
	// the pivot's +Z runs from the grip to the balloon, or from the lantern up to the grip
	const FVector Up = Kind == ELyudFairToyKind::Float ? FVector(Tip.X, Tip.Y, 1.f) : FVector(-Tip.X, -Tip.Y, 1.f);
	const FQuat Q = FRotationMatrix::MakeFromZX(Up.GetSafeNormal(), FVector::ForwardVector).ToQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
	SetWorldRotation(Q);
}

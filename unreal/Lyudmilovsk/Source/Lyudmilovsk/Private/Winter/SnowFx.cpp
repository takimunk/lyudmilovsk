#include "Winter/LyudWinter.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
	const TCHAR* const SnowFlakesMaterialPath = TEXT("/Game/Winter/M_SnowFlakes.M_SnowFlakes");

	// the flakes are lit translucency, and a blizzard's driven flakes are streaks many times a calm flake's area: the
	// pixels are the cost. 1 (every level unless the scalability ini lowers it) draws all of them, as before
	TAutoConsoleVariable<float> CVarWinterFlakes(TEXT("lyud.Winter.Flakes"), 1.f,
		TEXT("Share 0..1 of the falling snow's flakes drawn (the rest fold to nothing in M_SnowFlakes). Set by the effects quality."),
		ECVF_Scalability);

	float SnowFxRand(uint32& S)
	{
		S = S * 1664525u + 1013904223u;
		return float(S >> 8) / 16777216.f;
	}
}

ALyudSnowFx::ALyudSnowFx()
{
	PrimaryActorTick.bCanEverTick = false;
	Flakes = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flakes"));
	RootComponent = Flakes;
	Flakes->SetMobility(EComponentMobility::Movable);
	Flakes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flakes->SetCastShadow(false);
	Flakes->SetReceivesDecals(false);
	Flakes->LightingChannels.bChannel0 = true;
	Flakes->LightingChannels.bChannel1 = true;
	Flakes->bUseAsOccluder = false;
	// it follows the camera every frame: out of Lumen's scene, the distance fields and ray tracing
	Flakes->bAffectDynamicIndirectLighting = false;
	Flakes->bAffectDistanceFieldLighting = false;
	Flakes->bVisibleInRayTracing = false;
}

void ALyudSnowFx::BuildMesh()
{
	// every flake a quad at the origin: UV0 its corner (-1..1), UV1 three random numbers (where in the box, speed, sway)
	FMeshDescription MD;
	FStaticMeshAttributes Attr(MD);
	Attr.Register();
	TVertexAttributesRef<FVector3f> VPos = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> VNrm = Attr.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> VTan = Attr.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> VSign = Attr.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> VUV = Attr.GetVertexInstanceUVs();
	VUV.SetNumChannels(3);
	const FPolygonGroupID PG = MD.CreatePolygonGroup();
	Attr.GetPolygonGroupMaterialSlotNames()[PG] = TEXT("Flakes");
	uint32 Seed = 1947u;
	const FVector2f Corners[4] = { FVector2f(-1, -1), FVector2f(1, -1), FVector2f(1, 1), FVector2f(-1, 1) };
	for (int32 F = 0; F < Count; F++)
	{
		const FVector2f R1(SnowFxRand(Seed), SnowFxRand(Seed));
		const FVector2f R2(SnowFxRand(Seed), SnowFxRand(Seed));
		FVertexInstanceID Q[4];
		for (int32 K = 0; K < 4; K++)
		{
			const FVertexID V = MD.CreateVertex();
			VPos[V] = FVector3f::ZeroVector;
			Q[K] = MD.CreateVertexInstance(V);
			VNrm[Q[K]] = FVector3f::UpVector;
			VTan[Q[K]] = FVector3f::XAxisVector;
			VSign[Q[K]] = 1.f;
			VUV.Set(Q[K], 0, Corners[K]);
			VUV.Set(Q[K], 1, R1);
			VUV.Set(Q[K], 2, R2);
		}
		MD.CreateTriangle(PG, { Q[0], Q[2], Q[1] });
		MD.CreateTriangle(PG, { Q[0], Q[3], Q[2] });
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(this, TEXT("SM_LyudSnowFlakes"), RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Flakes")));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bMarkPackageDirty = false;
	Params.bBuildSimpleCollision = false;
	Params.bCommitMeshDescription = false;
	Params.bFastBuild = true;
	Mesh->BuildFromMeshDescriptions({ &MD }, Params);
	Mesh->SetExtendedBounds(FBoxSphereBounds(FBox(FVector(-BoxCm, -BoxCm, -BoxHeightCm), FVector(BoxCm, BoxCm, BoxHeightCm))));
	Flakes->SetStaticMesh(Mesh);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, SnowFlakesMaterialPath))
	{
		MID = UMaterialInstanceDynamic::Create(M, this);
		Flakes->SetMaterial(0, MID);
	}
}

void ALyudSnowFx::Drive(const FVector& Camera, float Density, const FVector& Wind, float Gustiness, const FLinearColor& Style, float DeltaSeconds, float FadeSeconds)
{
	if (!Flakes->GetStaticMesh())
	{
		BuildMesh();
	}
	// ease in and out (a shower's edge, a forced change)
	const float K = 1.f - FMath::Exp(-FadeSeconds / 3.f);
	Shown += (Density - Shown) * K;
	ShownStyle += (Style - ShownStyle) * K;
	// the wind the flakes feel eases too (a gust takes them over a second, not in a frame)
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);
	ShownWind += (FVector2D(Wind.X, Wind.Y) - ShownWind) * (1.f - FMath::Exp(-Dt / 0.8f));
	// how far the air has carried them and how far they have fallen: integrated, wrapped where every flake's own
	// share of it (a twentieth step, winter_hlsl.py FLAKES_WPO) comes round whole
	const float FallCmS = 100.f * ShownStyle.G;
	const double WrapXY = BoxCm * DriftWrap, WrapZ = BoxHeightCm * DriftWrap;
	DriftX = FMath::Fmod(DriftX + ShownWind.X * Dt + WrapXY, WrapXY);
	DriftY = FMath::Fmod(DriftY + ShownWind.Y * Dt + WrapXY, WrapXY);
	Fallen = FMath::Fmod(Fallen + FallCmS * Dt, WrapZ);
	const bool bShow = Shown > 0.005f && MID;
	Flakes->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}
	SetActorLocation(Camera);
	// every frame: the names made once, not looked up in the name table four times a frame
	static const FName BoxName(TEXT("Box")), DriftName(TEXT("Drift")), AirName(TEXT("Air")), StyleName(TEXT("Style"));
	// Box.w: the share of the flakes falling now (a flake whose own number is over it folds to nothing), the quality's share of it
	const float Share = FMath::Clamp(CVarWinterFlakes.GetValueOnGameThread(), 0.f, 1.f);
	MID->SetVectorParameterValue(BoxName, FLinearColor(BoxCm, BoxCm, BoxHeightCm, Shown * Share));
	MID->SetVectorParameterValue(DriftName, FLinearColor(float(DriftX), float(DriftY), float(Fallen), 0.f));
	MID->SetVectorParameterValue(AirName, FLinearColor(float(ShownWind.X), float(ShownWind.Y), FMath::Clamp(Gustiness, 0.f, 1.f), FallCmS));
	MID->SetVectorParameterValue(StyleName, ShownStyle);
}

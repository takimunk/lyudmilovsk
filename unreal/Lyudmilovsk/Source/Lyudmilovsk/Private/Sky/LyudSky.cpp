#include "Sky/LyudSky.h"

#include "Sky/LyudSunActivity.h"
#include "Sky/LyudSunset.h"
#include "SkyEventsModel.h"

#include "Weather/LyudGrade.h"
#include "Weather/LyudWeather.h"
#include "Weather/WeatherModel.h"
#include "MaterialShared.h"
#include "RHIGlobals.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Plants/GameCalendar.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<float> CVarSkyHourOffset(TEXT("lyud.SkyHourOffset"), 0.f,
	TEXT("Hours added to the time the sky shows (sun, moon, stars), in play and in the editor."));
static TAutoConsoleVariable<float> CVarOvercastEV(TEXT("lyud.Sky.OvercastEV"), 2.f,
	TEXT("By day the eye opens up by this many stops under a thick dark overcast (scaled by how opaque the weather's cloud is)."));
static TAutoConsoleVariable<float> CVarLowSunEV(TEXT("lyud.Sky.LowSunEV"), 0.7f,
	TEXT("By day the eye opens up by this many stops when the sun is low (25 degrees down to 5), as in a winter noon."));
static TAutoConsoleVariable<float> CVarRainEV(TEXT("lyud.Sky.RainEV"), 0.6f,
	TEXT("By day in steady rain the eye opens this many stops less than the overcast alone asks (a wet day stays dim and deep, not a bright grey)."));
static TAutoConsoleVariable<float> CVarHighSunEV(TEXT("lyud.Sky.HighSunEV"), 0.3f,
	TEXT("By day under a high sun in clear air (35 to 55 degrees up) the eye closes by this many stops: noon's pale sand and sea keep their colour."));
static TAutoConsoleVariable<float> CVarSunDiskGain(TEXT("lyud.Sky.SunDiskGain"), 1.f, TEXT("Multiplies the sun disk's brightness (tuning)."));
static TAutoConsoleVariable<float> CVarMoonDiskGain(TEXT("lyud.Sky.MoonDiskGain"), 1.f, TEXT("Multiplies Europa's brightness on the sky (tuning)."));
static TAutoConsoleVariable<float> CVarSunSpecular(TEXT("lyud.Sky.SunSpecular"), 1.f, TEXT("Multiplies the sunlight's specular (tuning: the sea's glitter path)."));
static TAutoConsoleVariable<float> CVarCloudDensity(TEXT("lyud.Sky.CloudDensity"), 1.f, TEXT("Multiplies the clouds' density (tuning)."));
static TAutoConsoleVariable<float> CVarCloudOpaque(TEXT("lyud.Sky.CloudOpaque"), 1.f, TEXT("Multiplies the clouds' opaque cut-off CloudOpaqueBelow (0 = the engine's tracing to the end; tuning)."));
static TAutoConsoleVariable<int32> CVarCloudScudSwitch(TEXT("lyud.Clouds.ScudSwitch"), 1,
	TEXT("1: while no cloud layer has scud the clouds draw MI_LyudClouds_NoScud (the same clouds, no scud code in the shader); 0: always M_LyudClouds."));
// the Mac's A/B for the clouds' cost (docs/clouds.md "A/B"); all off by default
static TAutoConsoleVariable<int32> CVarCloudTestMaterial(TEXT("lyud.Clouds.TestMaterial"), 0,
	TEXT("0: the clouds as they are; 1: MI_LyudClouds_OldMS (the multiple scattering before PR #128, lyud.Clouds.TestMS* set its three values); 2: MI_LyudClouds_NoGlowW (the scud keeping the deck's whole glow, before PR #129)."));
static TAutoConsoleVariable<int32> CVarCloudScudTex(TEXT("lyud.Clouds.ScudTex"), 0,
	TEXT("1: the clouds draw MI_LyudClouds_ScudTex (the scud's noise one fetch of the Shape volume instead of two octaves of value noise; lyud.Clouds.TestMaterial wins); 0: M_LyudClouds."));
static TAutoConsoleVariable<float> CVarCloudTestMSContribution(TEXT("lyud.Clouds.TestMSContribution"), -1.f, TEXT("With lyud.Clouds.TestMaterial 1: the multiple-scattering contribution when >= 0 (else MI_LyudClouds_OldMS's 0.55; PR #128's 0.7)."));
static TAutoConsoleVariable<float> CVarCloudTestMSOcclusion(TEXT("lyud.Clouds.TestMSOcclusion"), -1.f, TEXT("With lyud.Clouds.TestMaterial 1: the multiple-scattering occlusion when >= 0 (else 0.45; PR #128's 0.35)."));
static TAutoConsoleVariable<float> CVarCloudTestMSEccentricity(TEXT("lyud.Clouds.TestMSEccentricity"), -1.f, TEXT("With lyud.Clouds.TestMaterial 1: the multiple-scattering eccentricity when >= 0 (else 0.6; PR #128's 0.55)."));
static TAutoConsoleVariable<float> CVarCloudOvercastSamples(TEXT("lyud.Clouds.OvercastSampleScale"), 1.f,
	TEXT("Multiplies the clouds' view and sky-capture ray-march samples while a closed low deck is overhead and it rains (1 = off; e.g. 0.6 to test)."));
static TAutoConsoleVariable<float> CVarCloudSamples(TEXT("lyud.Sky.CloudSamples"), 1.f, TEXT("Multiplies the clouds' ray-march samples (graphics levels: Effects)."), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarNightMie(TEXT("lyud.Sky.NightMie"), -1.f, TEXT("Overrides NightMieShare when >= 0 (tuning: the haze round the moon)."));
static TAutoConsoleVariable<float> CVarMoonSize(TEXT("lyud.Sky.MoonSizeDeg"), 0.f, TEXT("Europa's apparent size, degrees across, when > 0 (overrides ALyudSky::MoonSizeDeg)."));
static TAutoConsoleVariable<float> CVarSunAureole(TEXT("lyud.Sky.SunAureole"), 1.f, TEXT("Multiplies the warm glow round the sun in the haze (tuning)."));
static TAutoConsoleVariable<float> CVarSunHorizonDimming(TEXT("lyud.Sky.SunHorizonDimming"), -1.f, TEXT("Overrides ALyudSky::SunHorizonDimming when >= 0 (tuning: 1 = the disk dims with the air as physics says)."));
static TAutoConsoleVariable<float> CVarLowSunLight(TEXT("lyud.Sky.LowSunLight"), 1.f, TEXT("Multiplies the low sun's extra light, specular and haze glow (tuning; 0 = the atmosphere alone)."));
static TAutoConsoleVariable<float> CVarSunShafts(TEXT("lyud.Sky.SunShafts"), 1.f, TEXT("Multiplies the sun's light shafts (god rays; 0 = off)."));
static TAutoConsoleVariable<float> CVarSunDetail(TEXT("lyud.Sky.SunDetailContrast"), -1.f, TEXT("Overrides ALyudSky::SunDetailContrast when > 0 (tuning)."));
static TAutoConsoleVariable<float> CVarLowSunDiskGain(TEXT("lyud.Sky.LowSunDiskGain"), -1.f, TEXT("Overrides ALyudSky::LowSunDiskGain when >= 0 (tuning)."));
static TAutoConsoleVariable<float> CVarLowSunCloud(TEXT("lyud.Sky.LowSunCloud"), -1.f, TEXT("Overrides ALyudSky::LowSunCloudLight when >= 0 (tuning: the share of a low sun's extra light the clouds get)."));
static TAutoConsoleVariable<float> CVarCloudSilver(TEXT("lyud.Sky.CloudSilver"), -1.f, TEXT("Overrides ALyudSky::CloudSilver when >= 0 (tuning: 0 = the clouds lit in the star's own warm light by day)."));
static TAutoConsoleVariable<float> CVarDaySkyLift(TEXT("lyud.Sky.DaySkyLift"), -1.f, TEXT("Overrides ALyudSky::DaySkyLift when >= 0 (tuning: 0 = the atmosphere's own navy zenith by day)."));
static TAutoConsoleVariable<float> CVarSunRimClear(TEXT("lyud.Sky.SunRimClear"), -1.f, TEXT("Overrides ALyudSky::SunRimClear when >= 0 (tuning: the haze's glow taken off round a low disk)."));
static TAutoConsoleVariable<float> CVarSunLimb(TEXT("lyud.Sky.SunLimb"), -1.f, TEXT("Overrides ALyudSky::SunLimbDarkening when > 0 (tuning)."));
static TAutoConsoleVariable<float> CVarLowSunMieG(TEXT("lyud.Sky.LowSunMieG"), -1.f, TEXT("Overrides ALyudSky::LowSunMieAnisotropy when > 0 (tuning)."));
static TAutoConsoleVariable<int32> CVarDomeFog(TEXT("lyud.Sky.DomeFog"), 1, TEXT("1: the weather's height fog over the star dome too, the star drawn behind it with its own transmittance; 0: no fog on the dome (the fog cut off at 150 km), the star as drawn (the old look, for comparison)."));
static TAutoConsoleVariable<float> CVarSunHaze(TEXT("lyud.Sky.SunHaze"), -1.f, TEXT("Overrides ALyudSky::SunHazeDimming when >= 0 (tuning: the share of the haze's dimming the star keeps)."));
static TAutoConsoleVariable<float> CVarSunVeil(TEXT("lyud.Sky.SunVeil"), -1.f, TEXT("Overrides ALyudSky::SunVeilClear when >= 0 (tuning: the haze's glow taken off over the star)."));
static TAutoConsoleVariable<float> CVarSunsetDiskTint(TEXT("lyud.Sunset.DiskTint"), 1.f, TEXT("How much of the day's sunset colour the photosphere takes (ULyudSunset's DiskTint; 0 = the air's colour alone)."));
static TAutoConsoleVariable<float> CVarSunApproach(TEXT("lyud.Sky.SunApproach"), 0.f, TEXT("The star's disk this many times as wide as usual when > 0 (overrides ALyudSky::SetSunApproach; the Big Sun day is 1.7)."));
static TAutoConsoleVariable<float> CVarNightLight(TEXT("lyud.Sky.NightLight"), 1.f, TEXT("Multiplies the moonlight and the night sky's glow (tuning)."));
/**
 * The clouds' shadow map (the sun's or, by night, the moon's: one light at a time, UpdateSky) is ray-marched through the
 * cloud material every frame, on the GPU, whether or not anything under the sky is in view. Its resolution is the
 * engine's 512 x the light's CloudShadowMapResolutionScale (clamped by r.VolumetricCloud.ShadowMap.MaxResolution), its
 * samples 16 x CloudShadowRaySampleCountScale (at least 4, clamped by r.VolumetricCloud.ShadowMap.RaySampleMaxCount),
 * over CloudShadowExtent around the camera. These multiply the light's own values (1 = as before at every knob): half
 * the resolution over half the extent keeps the same shadow texel near the camera at a quarter of the texels (the land
 * past the extent, far out to sea, then takes no cloud shadow).
 */
static TAutoConsoleVariable<float> CVarCloudShadowRes(TEXT("lyud.Sky.CloudShadowRes"), 1.f,
	TEXT("Multiplies the sun's and the moon's cloud shadow map resolution (CloudShadowMapResolutionScale; graphics levels: Shadows)."), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarCloudShadowSamples(TEXT("lyud.Sky.CloudShadowSamples"), 1.f,
	TEXT("Multiplies the sun's and the moon's cloud shadow map ray-march samples (CloudShadowRaySampleCountScale; graphics levels: Shadows)."), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarCloudShadowExtent(TEXT("lyud.Sky.CloudShadowExtentScale"), 1.f,
	TEXT("Multiplies the sun's and the moon's cloud shadow extent round the camera (CloudShadowExtent; graphics levels: Shadows)."), ECVF_Scalability);
/**
 * Under a roof that is not an outdoor mesh (the club, a house: the sun lights lighting channel 1 only, so nothing in there
 * takes the sun or its cloud shadows), the cloud shadow map is drawn for nothing but the land seen through a window. 0
 * turns the lights' cloud shadows off while the CAMERA is under such a roof (its own trace, 4 Hz, two alike samples to
 * change: the bench's camera flies without the pawn); 1 keeps them, as before.
 */
static TAutoConsoleVariable<int32> CVarCloudShadowIndoors(TEXT("lyud.Sky.CloudShadowIndoors"), 1,
	TEXT("0: no cloud shadow map while the camera is under a roof (indoors nothing takes the sun); 1: always, as before (graphics levels: Shadows)."), ECVF_Scalability);

namespace
{
	/** The star dome's radius, cm: beyond the sea plane and the farthest cloud. */
	constexpr double DomeRadius = 2.0e7;

	float SmoothStep01(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	void SetupDirectional(UDirectionalLightComponent* L, int32 AtmosphereIndex)
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetAtmosphereSunLight(true);
		L->SetAtmosphereSunLightIndex(AtmosphereIndex);
		// outdoors only: outdoor meshes are channels 0 + 1, the club is channel 0
		L->LightingChannels.bChannel0 = false;
		L->LightingChannels.bChannel1 = true;
		L->LightingChannels.bChannel2 = false;
		L->bCastShadowsOnClouds = false;
		L->bCastCloudShadows = true;
	}

	/** The disk-integrated brightness of a Lommel-Seeliger sphere at phase angle A (rad), 1 at full. */
	float LommelSeeligerPhase(float A)
	{
		if (A < 1e-3f)
		{
			return 1.f;
		}
		if (A > PI - 1e-3f)
		{
			return 0.f;
		}
		const float H = 0.5f * A;
		return FMath::Max(0.f, 1.f - FMath::Sin(H) * FMath::Tan(H) * FMath::Loge(1.f / FMath::Tan(0.5f * H)));
	}

	/** The sky's extinction toward an altitude (deg), per channel: sky_hlsl.py TRANS_HLSL (keep in step). */
	FLinearColor AirTransmittance(float AltDeg)
	{
		const float H = FMath::Max(AltDeg, 0.f);
		const float Am = 1.f / (FMath::Sin(FMath::DegreesToRadians(H)) + 0.50572f * FMath::Pow(H + 6.07995f, -1.6364f));
		const float Sink = SmoothStep01(-6.f, 0.5f, AltDeg);
		return FLinearColor(FMath::Exp(-0.07f * (Am - 1.f)) * Sink, FMath::Exp(-0.14f * (Am - 1.f)) * Sink, FMath::Exp(-0.30f * (Am - 1.f)) * Sink);
	}

	/** The sky dome's and the clouds' material parameter names, made once (a TEXT name is hashed into an FName on each call). */
	struct FLyudSkyParamNames
	{
		FName StarBrightness = TEXT("StarBrightness");
		FName Cloud_GlobalDensity = TEXT("Cloud_GlobalDensity");
		FName SkyFogD = TEXT("SkyFogD");
		FName SkyFogA = TEXT("SkyFogA");
		FName SkyFogB = TEXT("SkyFogB");
		FName SkyFogC = TEXT("SkyFogC");
		FName SkyFogE = TEXT("SkyFogE");
		FName SunDir = TEXT("SunDir");
		FName MoonDir = TEXT("MoonDir");
		FName Pole = TEXT("Pole");
		FName SunGlare = TEXT("SunGlare");
		FName SunDisk = TEXT("SunDisk");
		FName SunDiskTint = TEXT("SunDiskTint");
		FName SunSpots = TEXT("SunSpots");
		FName SunLook = TEXT("SunLook");
		FName SunLook2 = TEXT("SunLook2");
		FName MoonLook = TEXT("MoonLook");
		FName MoonDisk = TEXT("MoonDisk");
		FName NightGlow = TEXT("NightGlow");
		FName DaySky = TEXT("DaySky");
	};
	const FLyudSkyParamNames& LyudSkyNames()
	{
		static const FLyudSkyParamNames N;
		return N;
	}
}

ALyudSky::ALyudSky()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);

	SunLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	SunLight->SetupAttachment(RootComponent);
	SetupDirectional(SunLight, 0);
	SunLight->ForwardShadingPriority = 1;
	SunLight->LightSourceAngle = SunAngularDiameterDeg;
	// the sky material draws the star itself (spots, granulation, corona), not the atmosphere's flat disk
	SunLight->AtmosphereSunDiskColorScale = FLinearColor::Black;
	// the disk is drawn far dimmer than a real sun of this light's strength: so must its mirror image be (the sea would
	// show a blown white blob where the star sets), and its sheen on wet sand and leaves
	SunLight->SpecularScale = SunSpecularScale;
	// god rays: the bright disk blurred radially over the trees, the town and the clouds in front of it (UpdateSky
	// scales them by how low the sun is)
	SunLight->bEnableLightShaftBloom = true;
	SunLight->BloomScale = 0.f;
	SunLight->BloomThreshold = SunShaftThreshold;
	SunLight->BloomMaxBrightness = 8.f;
	SunLight->BloomTint = FColor(255, 200, 150);

	MoonLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	MoonLight->SetupAttachment(RootComponent);
	SetupDirectional(MoonLight, 1);
	MoonLight->ForwardShadingPriority = 0;
	MoonLight->LightSourceAngle = MoonSizeDeg;
	MoonLight->bCastCloudShadows = false;   // by night only (UpdateSky)
	MoonLight->CloudScatteredLuminanceScale = FLinearColor(MoonCloudScatter, MoonCloudScatter, MoonCloudScatter);
	MoonLight->AtmosphereSunDiskColorScale = FLinearColor::Black;

	// planet top at the actor: put the actor at sea level
	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);
	Atmosphere->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
	// a damp coast, a little hazier than the engine's clear default, but with a softer forward glow than real haze:
	// the aureole round a 10-degree star must not drown the disk
	Atmosphere->MieScatteringScale = 0.0045f;
	Atmosphere->MieAnisotropy = 0.62f;
	Atmosphere->AerialPespectiveViewDistanceScale = 1.6f;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->SourceType = SLS_CapturedScene;

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);
	Clouds->LayerBottomAltitude = 1.2f;
	Clouds->LayerHeight = 5.f;
	// the view and shadow sample counts come from CloudViewSamples / CloudShadowSamples (UpdateClouds)
	Clouds->ViewSampleCountScale = CloudViewSamples;
	Clouds->ShadowViewSampleCountScale = CloudShadowSamples;
	Clouds->ReflectionViewSampleCountScaleValue = 1.f;

	Dome = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StarDome"));
	Dome->SetupAttachment(RootComponent);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->SetCastShadow(false);
	Dome->bAffectDistanceFieldLighting = false;
	Dome->bAffectDynamicIndirectLighting = false;
	Dome->SetMobility(EComponentMobility::Movable);
	OutdoorExposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("OutdoorExposure"));
	OutdoorExposure->SetupAttachment(RootComponent);
	OutdoorExposure->bUnbound = true;
	OutdoorExposure->Priority = 1000.f;
	OutdoorExposure->BlendWeight = 0.f;
	OutdoorExposure->Settings.bOverride_AutoExposureBias = true;
	OutdoorExposure->Settings.bOverride_BloomIntensity = true;
	OutdoorExposure->Settings.BloomIntensity = OutdoorBloom;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere"));
	if (SphereMesh.Succeeded())
	{
		Dome->SetStaticMesh(SphereMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMat(TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	if (CloudMat.Succeeded())
	{
		CloudMaterial = CloudMat.Object;
	}
}

FDateTime ALyudSky::ShownTime() const
{
	const UWorld* World = GetWorld();
	const FDateTime Base = World && World->IsGameWorld() ? UGameCalendar::NowIn(World) : EditorPreviewTime;
	return Base + FTimespan::FromHours(HourOffset + CVarSkyHourOffset.GetValueOnGameThread());
}

float ALyudSky::LowSun() const
{
	return SmoothStep01(25.f, 2.f, (float)SunPos.AltitudeDeg);
}

float ALyudSky::SunsetGlow() const
{
	const float Alt = (float)SunPos.AltitudeDeg;
	return SmoothStep01(10.f, 1.f, Alt) * SmoothStep01(-7.f, -3.f, Alt);
}

FVector ALyudSky::WorldDirection(const FVector& Enu) const
{
	const FVector North = FRotator(0.0, NorthYawDeg, 0.0).RotateVector(FVector(0.0, 1.0, 0.0));
	const FVector East = FVector::CrossProduct(FVector::UpVector, North);
	return (East * Enu.X + North * Enu.Y + FVector::UpVector * Enu.Z).GetSafeNormal();
}

float ALyudSky::MoonSizeNowDeg() const
{
	const float Pin = CVarMoonSize.GetValueOnGameThread();
	return FMath::Clamp(Pin > 0.f ? Pin : MoonSizeDeg, 0.1f, 40.f);
}

FSkyPosition ALyudSky::PositionOf(const FVector& World) const
{
	const FVector D = World.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector North = FRotator(0.0, NorthYawDeg, 0.0).RotateVector(FVector(0.0, 1.0, 0.0));
	const FVector East = FVector::CrossProduct(FVector::UpVector, North);
	FSkyPosition P;
	P.AltitudeDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0)));
	const double Az = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(D, East), FVector::DotProduct(D, North)));
	P.AzimuthDeg = Az < 0.0 ? Az + 360.0 : Az;
	return P;
}

FVector ALyudSky::BearingDirection(double BearingDeg) const
{
	const double B = FMath::DegreesToRadians(BearingDeg);
	return WorldDirection(FVector(FMath::Sin(B), FMath::Cos(B), 0.0));
}

void ALyudSky::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Dome->SetVisibility(SkyMaterial != nullptr);
	SunLight->SetLightSourceAngle(SunAngularDiameterDeg);
	SunLight->SetSpecularScale(SunSpecularScale);
	MoonLight->SetLightSourceAngle(MoonSizeNowDeg());
	SunLight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
	MoonLight->SetAtmosphereSunDiskColorScale(FLinearColor::Black);
	OutdoorExposure->Settings.BloomIntensity = OutdoorBloom;
	SkyMID = nullptr;
	CloudMID = nullptr;
	CloudNoScudMID = nullptr;
	bCloudNoScudOn = false;
	CloudOldMSMID = nullptr;
	CloudNoGlowWMID = nullptr;
	CloudScudTexMID = nullptr;
	CloudTestOn = 0;
	MakeInstances();
	if (Dome->GetStaticMesh())
	{
		const double R = FMath::Max(1.0, (double)Dome->GetStaticMesh()->GetBounds().SphereRadius);
		Dome->SetRelativeScale3D(FVector(DomeRadius / R));
	}
	SkyLight->SetIntensity(SkyLightIntensity);
	UpdateSky();
}

void ALyudSky::BeginPlay()
{
	Super::BeginPlay();
	// an actor loaded with its level gets no OnConstruction in a game: make the dome's and the clouds' instances here
	MakeInstances();
	// the club's exposure: the strongest unbound volume that sets one
	float Best = -FLT_MAX;
	for (TActorIterator<APostProcessVolume> It(GetWorld()); It; ++It)
	{
		if (It->bUnbound && It->bEnabled && It->Settings.bOverride_AutoExposureBias && It->Priority > Best)
		{
			Best = It->Priority;
			BaseExposureBias = It->Settings.AutoExposureBias;
		}
	}
	UpdateSky();
}

void ALyudSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const bool bGame = World && World->IsGameWorld();
	const float Shift = CVarSkyHourOffset.GetValueOnGameThread();
	if (bGame || Shift != LastShift)
	{
		LastShift = Shift;
		UpdateSky();
		if (!bGame)
		{
			UE_LOG(LogTemp, Display, TEXT("%s"), *DebugReport());
		}
	}
	if (bGame)
	{
		UpdatePlayerChannels(DeltaSeconds);
		UpdateCameraRoof(DeltaSeconds);
		UpdateExposure(DeltaSeconds);
	}
}

void ALyudSky::SetSunApproach(float DiskScale, float LightScale)
{
	SunApproachScale = FMath::Clamp(DiskScale, 0.25f, 4.f);
	SunApproachLight = FMath::Clamp(LightScale, 0.25f, 3.f);
}

void ALyudSky::UpdateSky()
{
	// the star nearer (the Big Sun day) or the console's own size: the light's source angle follows, only when it changes
	if (const float Pin = CVarSunApproach.GetValueOnGameThread(); Pin > 0.f)
	{
		SunApproachScale = FMath::Clamp(Pin, 0.25f, 4.f);
	}
	if (const float Angle = SunSizeNowDeg(); !FMath::IsNearlyEqual(Angle, AppliedSunAngle, 0.02f))
	{
		AppliedSunAngle = Angle;
		SunLight->SetLightSourceAngle(Angle);
	}
	const FDateTime Utc = ShownTime() - FTimespan::FromHours(UtcOffsetHours);
	UpdateEphemeris(Utc);
	if (bSpaceView && SpaceObserver)
	{
		// seen from another world: its own sky (the planet takes the moon's place, its light stays off)
		FVector S = FVector::UpVector, P = FVector::UpVector;
		SpaceObserver(Utc, S, P);
		SunPos = PositionOf(S);
		MoonPos = PositionOf(P);
	}

	// a directional light shines along its forward axis: from the body toward the ground
	// each rotation of a directional light drops its cached shadow pages: turn it only once it has moved a hundredth
	// of a degree (far below a visible step; the sky material's sun stays continuous)
	auto TurnLight = [](UDirectionalLightComponent* Light, const FVector& Forward)
	{
		if (FVector::CrossProduct(Light->GetForwardVector(), Forward).Size() > 1.745e-4 || FVector::DotProduct(Light->GetForwardVector(), Forward) < 0.0)
		{
			Light->SetWorldRotation(Forward.Rotation());
		}
	};
	TurnLight(SunLight, -WorldDirection(SunPos.EastNorthUp()));
	TurnLight(MoonLight, -WorldDirection(MoonPos.EastNorthUp()));

	// The atmosphere reddens and dims the sun near the horizon by itself; below it the sun still lights
	// the upper air (twilight) until it is well down, but no longer the ground.
	const float SunAlt = (float)SunPos.AltitudeDeg;
	// the day's own sunset or sunrise (ULyudSunset: its colour, haze and cloud glow), neutral outside ~-9..11 degrees
	static const FLyudSunsetLook NoSunset;
	ULyudSunset* SunsetDay = ULyudSunset::Get(this);
	const FLyudSunsetLook& Sunset = SunsetDay ? SunsetDay->Update(this, ShownTime(), SunAlt) : NoSunset;
	// a low sun: the atmosphere alone leaves its light weak and the scene flat and grey; the eye adapts to it and the
	// lit faces still glow warm against long deep shadows, so its light is kept up, the sky light down, its mirror
	// image on the sea stronger (the glitter path), and the haze's forward glow stronger
	const float Low = bSpaceView ? 0.f : LowSun() * FMath::Max(CVarLowSunLight.GetValueOnGameThread(), 0.f);
	// a flare on the star: up to a quarter brighter and whiter at a big one's peak (ALyudRareSky), a little for the
	// activity's everyday flares (ULyudSunActivity)
	const float Flare = FMath::Max(FlareBoost, ActivityFlare * ActivityFlareLight / 0.25f);
	// with no air the light goes as the disk sinks behind the horizon, and no cloud dims it or sunset tints it
	const float SunUp = bSpaceView ? SmoothStep01(-0.5f * SunSizeNowDeg(), 0.5f * SunSizeNowDeg(), SunAlt) : SmoothStep01(-12.f, -4.f, SunAlt);
	SunLight->SetIntensity(SunIlluminance * SunApproachLight * SunUp * (1.f + LowSunLightGain * Low) * (1.f + 0.25f * Flare) * (bSpaceView ? 1.f : OvercastSunScale));
	SunLight->SetLightColor(FMath::Lerp(SunColor, FLinearColor(1.f, 0.97f, 0.95f), 0.35f * Flare) * (bSpaceView ? FLinearColor::White : Sunset.LightTint));
	// the clouds get only LowSunCloudLight of that extra light, and the sky and the haze over the land (the aerial
	// perspective) none: lit by the boosted light they paled to the disk's brightness, the clouds drawn over it and the
	// haze round it washing the setting star out
	const float CloudShare = CVarLowSunCloud.GetValueOnGameThread() >= 0.f ? CVarLowSunCloud.GetValueOnGameThread() : LowSunCloudLight;
	const float CloudK = (1.f + LowSunLightGain * Low * CloudShare) / (1.f + LowSunLightGain * Low);
	// by day the star's warmth taken off the clouds' light (white-silver heaps, not cream), back as the sun sinks
	const float SilverK = bSpaceView ? 0.f : FMath::Clamp(CVarCloudSilver.GetValueOnGameThread() >= 0.f ? CVarCloudSilver.GetValueOnGameThread() : CloudSilver, 0.f, 1.f)
		* SmoothStep01(4.f, 14.f, SunAlt);
	const float SunY = FMath::Max(0.2126f * SunColor.R + 0.7152f * SunColor.G + 0.0722f * SunColor.B, 1e-3f);
	const FLinearColor Silver(FMath::Lerp(1.f, SunY / FMath::Max(SunColor.R, 1e-3f), SilverK), FMath::Lerp(1.f, SunY / FMath::Max(SunColor.G, 1e-3f), SilverK),
		FMath::Lerp(1.f, SunY / FMath::Max(SunColor.B, 1e-3f), SilverK));
	const FLinearColor CloudLight = FLinearColor(CloudK, CloudK, CloudK) * Sunset.CloudTint * Silver;
	// MarkRenderStateDirty recreates the sun's proxy (and can drop its shadow cache): only for a 1% move at most every 2 s,
	// or at once for a 5% jump (a weather or calendar cut)
	{
		const FLinearColor& Was = SunLight->CloudScatteredLuminanceScale;
		const float Move = FMath::Max3(FMath::Abs(Was.R - CloudLight.R), FMath::Abs(Was.G - CloudLight.G), FMath::Abs(Was.B - CloudLight.B))
			/ FMath::Max(FMath::Max3(Was.R, Was.G, Was.B), 1e-3f);
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (Move > 0.05f || (Move > 0.01f && Now - LastCloudLightSet >= 2.0))
		{
			SunLight->CloudScatteredLuminanceScale = CloudLight;
			SunLight->MarkRenderStateDirty();
			LastCloudLightSet = Now;
		}
	}
	const float HazeK = 1.f / (1.f + LowSunLightGain * Low);
	if (!FMath::IsNearlyEqual(Atmosphere->SkyAndAerialPerspectiveLuminanceFactor.R, HazeK, 1e-3f))
	{
		Atmosphere->SetSkyAndAerialPerspectiveLuminanceFactor(FLinearColor(HazeK, HazeK, HazeK));
	}
	// with no air (space view) there is no sky glow to light the shadows: worked out here so each light is set once
	const float SkyK = bSpaceView ? SpaceSkyLight : SkyLightIntensity * FMath::Lerp(1.f, LowSunAmbient, Low * SmoothStep01(-4.f, 2.f, SunAlt));
	if (!FMath::IsNearlyEqual(SkyLight->Intensity, SkyK, 1e-3f))
	{
		SkyLight->SetIntensity(SkyK);
	}
	// god rays from the low star (a fifth of them when high), gone once it sets
	const float Shafts = bSpaceView ? 0.f : SunShaftBloom * CVarSunShafts.GetValueOnGameThread() * FMath::Lerp(0.2f, 1.f, Low) * SmoothStep01(-3.f, 1.f, SunAlt);
	if (!FMath::IsNearlyEqual(SunLight->BloomScale, Shafts, 1e-3f))
	{
		SunLight->SetBloomScale(Shafts);
		SunLight->SetBloomThreshold(SunShaftThreshold);
	}
	const float Dark = 1.f - SmoothStep01(-10.f, -2.f, SunAlt);   // 1 once the sun is down past civil twilight
	// Europa's phase from the very directions the sky material lights its disk with: the phase angle is the angle at
	// Europa between the sun and the viewer, so the light's phase and the disk's are the same
	const FVector SunDir = WorldDirection(SunPos.EastNorthUp());
	const FVector MoonDir = WorldDirection(MoonPos.EastNorthUp());
	const float CosA = FMath::Clamp(-(float)FVector::DotProduct(SunDir, MoonDir), -1.f, 1.f);
	MoonPhaseAngle = FMath::Acos(CosA);
	MoonPhase = 0.5 * (1.0 + CosA);
	const float B0 = FMath::Max(MoonOppositionSurge, 0.f);
	const float Surge = (1.f + B0 / (1.f + FMath::Tan(0.5f * FMath::Min(MoonPhaseAngle, 3.1f)) / FMath::Max(MoonOppositionWidth, 1e-3f))) / (1.f + B0);
	MoonLawFactor = Surge * FMath::Exp(-MoonRoughness * MoonPhaseAngle);
	// its light: the disk's brightness integrated, through the same air as the disk (a low moon dims and yellows),
	// gone once it sets
	const FLinearColor Air = AirTransmittance((float)MoonPos.AltitudeDeg);
	const float AirY = FMath::Max(0.2126f * Air.R + 0.7152f * Air.G + 0.0722f * Air.B, 1e-4f);
	const float MoonUp = SmoothStep01(-2.f, 3.f, (float)MoonPos.AltitudeDeg);
	MoonLight01 = LommelSeeligerPhase(MoonPhaseAngle) * MoonLawFactor * AirY * MoonUp;
	const float MoonLux = FullMoonIlluminance * MoonLight01 * CVarNightLight.GetValueOnGameThread();
	MoonLight->SetIntensity(MoonLux);
	MoonLight->SetLightColor(MoonColor * FLinearColor(Air.R / AirY, Air.G / AirY, Air.B / AirY));
	// no Europa over the head in the space view (we stand on it)
	MoonLight->SetVisibility(!bSpaceView && MoonLux > 1e-4f);
	// the night's ambient in the moonlight's aquamarine
	const FLinearColor Ambient = FMath::Lerp(FLinearColor::White, NightAmbientTint, Dark);
	if (!SkyLight->GetLightColor().Equals(Ambient, 1e-3f))
	{
		SkyLight->SetLightColor(Ambient);
	}

	const float Spec = SunSpecularScale * CVarSunSpecular.GetValueOnGameThread() * (1.f + LowSunSpecularGain * Low);
	if (!FMath::IsNearlyEqual(SunLight->SpecularScale, Spec))
	{
		SunLight->SetSpecularScale(Spec);
	}
	// by night the haze is thinner: the moonlight it scatters would wrap Europa in a big glow
	const float MieNight = CVarNightMie.GetValueOnGameThread() >= 0.f ? CVarNightMie.GetValueOnGameThread() : NightMieShare;
	// and the weather's haze on top (humid air, mist, rain: ULyudGradeSubsystem, eased there)
	// a setting sun's aureole: more haze along its long path and a narrower, brighter forward lobe, only round sunset
	// (the late-autumn sun stays under 25 degrees all day: a warm glow over the horizon at noon)
	const float Glow = SunsetGlow() * FMath::Max(CVarLowSunLight.GetValueOnGameThread(), 0.f);
	const float Mie = 0.0045f * FMath::Lerp(MieNight, 1.f, SmoothStep01(-10.f, 0.f, SunAlt)) * ULyudGradeSubsystem::GetSkyHazeScale(GetWorld())
		* (1.f + LowSunMieGain * Glow) * Sunset.MieScale;
	// relative test (as ULyudSunset): each setter re-creates the atmosphere's render state
	if (!FMath::IsNearlyEqual(Atmosphere->MieScatteringScale, Mie, FMath::Max(FMath::Abs(Mie), 1e-6f) * 2e-3f))
	{
		Atmosphere->SetMieScatteringScale(Mie);
	}
	const float MieG = FMath::Lerp(0.62f, CVarLowSunMieG.GetValueOnGameThread() > 0.f ? CVarLowSunMieG.GetValueOnGameThread() : LowSunMieAnisotropy, FMath::Clamp(Glow, 0.f, 1.f)) + Sunset.MieGAdd;
	if (!FMath::IsNearlyEqual(Atmosphere->MieAnisotropy, MieG, 1e-3f))
	{
		Atmosphere->SetMieAnisotropy(MieG);
	}
	UpdateClouds();

	// one shadowed directional light at a time
	const bool bSunShadows = SunAlt > -1.f;
	SunLight->SetCastShadows(bSunShadows);
	MoonLight->SetCastShadows(!bSunShadows && Dark > 0.5f);
	// and one light's cloud shadows: clouds crossing the moon dim the moonlight under them (none drawn while the camera
	// is indoors, lyud.Sky.CloudShadowIndoors 0)
	ApplyCloudShadowQuality();
	const bool bCloudShadowsHere = CVarCloudShadowIndoors.GetValueOnGameThread() != 0 || !bCameraUnderRoof;
	const bool bSunCloudShadows = bSunShadows && bCloudShadowsHere;
	const bool bMoonCloudShadows = !bSunShadows && bCloudShadowsHere;
	if (SunLight->bCastCloudShadows != bSunCloudShadows)
	{
		SunLight->bCastCloudShadows = bSunCloudShadows;
		SunLight->MarkRenderStateDirty();
	}
	if (MoonLight->bCastCloudShadows != bMoonCloudShadows)
	{
		MoonLight->bCastCloudShadows = bMoonCloudShadows;
		MoonLight->MarkRenderStateDirty();
	}
	SunLight->SetForwardShadingPriority(bSunShadows ? 1 : 0);
	MoonLight->SetForwardShadingPriority(bSunShadows ? 0 : 1);
	// (space view: moon light off, SpaceSkyLight and no god rays are already in the values above)
	UpdateSkyMaterial();
}

void ALyudSky::UpdateEphemeris(const FDateTime& Utc)
{
	// ten game seconds: the ephemeris (a couple of hundred sines) six times a game minute instead of every frame
	constexpr double EphemerisStepSeconds = 10.0;
	auto Key = [this](int32 I, const FDateTime& When)
	{
		EphemSun[I] = LyudEphemeris::Sun(When, LatitudeDeg, LongitudeDeg);
		EphemMoon[I] = LyudEphemeris::Moon(When, LatitudeDeg, LongitudeDeg, &EphemPhase[I]);
	};
	const bool bSamePlace = bEphemKeys && EphemLat == LatitudeDeg && EphemLon == LongitudeDeg;
	double Since = (Utc - EphemUtc0).GetTotalSeconds();
	if (bSamePlace && bEphemKey1 && Since > EphemerisStepSeconds && Since <= 2.0 * EphemerisStepSeconds)
	{
		// the clock ran on into the next step: the later key becomes the earlier one, one new key
		EphemSun[0] = EphemSun[1];
		EphemMoon[0] = EphemMoon[1];
		EphemPhase[0] = EphemPhase[1];
		EphemUtc0 += FTimespan::FromSeconds(EphemerisStepSeconds);
		Key(1, EphemUtc0 + FTimespan::FromSeconds(EphemerisStepSeconds));
		Since -= EphemerisStepSeconds;
	}
	else if (!bSamePlace || Since < 0.0 || Since > EphemerisStepSeconds)
	{
		// a first look, a jump of the clock (either way, or a fast clock running past a step a frame) or another place:
		// the sky right now, and the later key only once the clock stays inside the step (a fast clock pays one
		// ephemeris a frame, as before, not two)
		EphemUtc0 = Utc;
		EphemLat = LatitudeDeg;
		EphemLon = LongitudeDeg;
		bEphemKeys = true;
		bEphemKey1 = false;
		Key(0, Utc);
		SunPos = EphemSun[0];
		MoonPos = EphemMoon[0];
		MoonPhaseEphemeris = EphemPhase[0];
		return;
	}
	if (!bEphemKey1)
	{
		bEphemKey1 = true;
		Key(1, EphemUtc0 + FTimespan::FromSeconds(EphemerisStepSeconds));
	}
	const double T = FMath::Clamp(Since / EphemerisStepSeconds, 0.0, 1.0);
	auto Lerp = [T](const FSkyPosition& A, const FSkyPosition& B)
	{
		FSkyPosition P;
		P.AltitudeDeg = FMath::Lerp(A.AltitudeDeg, B.AltitudeDeg, T);
		// the azimuth the short way round (it wraps at north), back into 0..360
		const double Az = A.AzimuthDeg + FMath::UnwindDegrees(B.AzimuthDeg - A.AzimuthDeg) * T;
		P.AzimuthDeg = Az - FMath::FloorToDouble(Az / 360.0) * 360.0;
		return P;
	};
	SunPos = Lerp(EphemSun[0], EphemSun[1]);
	MoonPos = Lerp(EphemMoon[0], EphemMoon[1]);
	MoonPhaseEphemeris = FMath::Lerp(EphemPhase[0], EphemPhase[1], T);
}

void ALyudSky::SetSpaceView(bool bOn)
{
	if (bSpaceView == bOn)
	{
		return;
	}
	bSpaceView = bOn;
	// the dome's own stars stay home: the space has its own (ALyudEuropaSite's star field)
	if (SkyMID)
	{
		SkyMID->SetScalarParameterValue(LyudSkyNames().StarBrightness, bOn ? 0.f : StarBrightness);
	}
	Atmosphere->SetVisibility(!bOn);
	Clouds->SetVisibility(!bOn);
	UExponentialHeightFogComponent* F = HeightFog.Get();
	if (!F)
	{
		if (TActorIterator<AExponentialHeightFog> It(GetWorld()); It)
		{
			F = It->GetComponent();
			HeightFog = F;
		}
	}
	if (F)
	{
		F->SetVisibility(!bOn);
	}
	UpdateSky();
}

void ALyudSky::MakeInstances()
{
	if (!SkyMID && SkyMaterial && Dome->GetStaticMesh())
	{
		SkyMID = UMaterialInstanceDynamic::Create(SkyMaterial, this);
		SkyMID->SetScalarParameterValue(LyudSkyNames().StarBrightness, StarBrightness);
		FLinearColor G;
		bSkyHasGlare = SkyMID->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("SunGlare")), G);
		Dome->SetMaterial(0, SkyMID);
	}
	if (!CloudMID && CloudMaterial)
	{
		CloudMID = UMaterialInstanceDynamic::Create(CloudMaterial, this);
		CloudMID->SetFlags(RF_Transient);
		// the clouds take the instance once its shaders are ready (UpdateClouds): the volumetric cloud renderer
		// asserts on the surface material a still-compiling one falls back to; until then no clouds (a level saved
		// with an instance on the component would bring it back)
		bCloudMIDSet = false;
		Clouds->SetMaterial(nullptr);
		float V = 0.f;
		CloudBaseDensity = CloudMID->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Cloud_GlobalDensity")), V) ? V : -1.f;
		if (CloudBaseDensity < 0.f)
		{
			TArray<FMaterialParameterInfo> Infos;
			TArray<FGuid> Ids;
			CloudMID->GetAllScalarParameterInfo(Infos, Ids);
			FString Names;
			for (const FMaterialParameterInfo& I : Infos)
			{
				Names += I.Name.ToString() + TEXT(", ");
			}
			UE_LOG(LogTemp, Warning, TEXT("LyudSky: the cloud material has no \"Cloud_GlobalDensity\"; its scalars: %s"), *Names);
		}
	}
	if (!CloudNoScudMID && CloudMaterialNoScud && CloudMID)
	{
		CloudNoScudMID = UMaterialInstanceDynamic::Create(CloudMaterialNoScud, this);
		CloudNoScudMID->SetFlags(RF_Transient);
		bCloudNoScudReady = false;
		bCloudNoScudOn = false;
		bCloudNoScudForced = false;
		CloudNoScudCompleteSince = 0.0;
	}
	UpdateClouds();
}

void ALyudSky::UpdateClouds()
{
	if (CloudMID && !bCloudMIDSet)
	{
		const FMaterialResource* R = CloudMID->GetMaterialResource(GMaxRHIShaderPlatform);
		const bool bMap = R && R->GetGameThreadShaderMap() != nullptr;
		const bool bFinished = R && R->IsCompilationFinished();
		const bool bComplete = R && R->IsGameThreadShaderMapComplete();
		const double Now0 = FPlatformTime::Seconds();
		if (!bComplete)
		{
			CloudCompleteSince = 0.0;
		}
		else if (CloudCompleteSince <= 0.0)
		{
			CloudCompleteSince = Now0;
		}
		// a couple of seconds after the game thread sees it complete, so the render thread has it too
		if (bComplete && Now0 - CloudCompleteSince > 2.0 && CloudMID->GetMaterial()->MaterialDomain == MD_Volume && (R->GetCompileErrors().Num() == 0))
		{
			Clouds->SetMaterial(CloudMID);
			bCloudMIDSet = true;
			UE_LOG(LogTemp, Display, TEXT("LyudSky: the cloud material is ready (complete %d)"), bComplete ? 1 : 0);
		}
		else
		{
			if (R && bFinished && !bComplete && !bCloudShadersForced)
			{
				// an incomplete shader map (only what was asked for so far): compile the rest, the cloud passes among it
				bCloudShadersForced = true;
				CloudMID->GetMaterial()->CacheShaders(EMaterialShaderPrecompileMode::Background);
			}
			const double Now = FPlatformTime::Seconds();
			if (Now > NextCloudLog)
			{
				NextCloudLog = Now + 10.0;
				UE_LOG(LogTemp, Display, TEXT("LyudSky: waiting for the cloud material: resource %d map %d finished %d complete %d errors %d"),
					R ? 1 : 0, bMap ? 1 : 0, bFinished ? 1 : 0, bComplete ? 1 : 0, R ? R->GetCompileErrors().Num() : -1);
			}
			if (R && R->GetCompileErrors().Num() > 0 && !bCloudErrorsLogged)
			{
				bCloudErrorsLogged = true;
				for (const FString& E : R->GetCompileErrors())
				{
					UE_LOG(LogTemp, Error, TEXT("LyudSky: cloud material: %s"), *E);
				}
			}
		}
	}
	if (CloudNoScudMID && !bCloudNoScudReady)
	{
		// the instance without scud: the same wait for complete shaders as the full one (never swapped in before)
		const FMaterialResource* R = CloudNoScudMID->GetMaterialResource(GMaxRHIShaderPlatform);
		const bool bComplete = R && R->IsGameThreadShaderMapComplete() && R->GetCompileErrors().Num() == 0;
		const double Now0 = FPlatformTime::Seconds();
		if (!bComplete)
		{
			CloudNoScudCompleteSince = 0.0;
			if (R && R->IsCompilationFinished() && R->GetCompileErrors().Num() == 0 && !bCloudNoScudForced)
			{
				// (no CacheShaders here: UMaterialInterface has none; the instance's static permutation compiles on load
				// in the editor and is cooked; until it is complete the full material simply stays on)
				bCloudNoScudForced = true;
			}
		}
		else if (CloudNoScudCompleteSince <= 0.0)
		{
			CloudNoScudCompleteSince = Now0;
		}
		else if (Now0 - CloudNoScudCompleteSince > 2.0 && CloudNoScudMID->GetMaterial()->MaterialDomain == MD_Volume)
		{
			bCloudNoScudReady = true;
			UE_LOG(LogTemp, Display, TEXT("LyudSky: the cloud material without scud is ready"));
		}
	}
	const float K = CVarCloudSamples.GetValueOnGameThread();
	// under a closed raining deck (ULyudCloudSubsystem) the view and the capture may take fewer samples
	// (lyud.Clouds.OvercastSampleScale; the shadow samples stay); set again only when a value changes
	const float O = bCloudOvercastRain ? FMath::Clamp(CVarCloudOvercastSamples.GetValueOnGameThread(), 0.1f, 2.f) : 1.f;
	if (!FMath::IsNearlyEqual(Clouds->ViewSampleCountScale, CloudViewSamples * K * O) || !FMath::IsNearlyEqual(Clouds->ReflectionViewSampleCountScaleValue, K * O))
	{
		Clouds->SetViewSampleCountScale(CloudViewSamples * K * O);
		Clouds->SetShadowViewSampleCountScale(CloudShadowSamples * K);
		// and the sky light's real-time capture of them (on at every level, DefaultScalability.ini): the clouds are
		// ray-marched into its cube too
		Clouds->ReflectionViewSampleCountScaleValue = K * O;
		Clouds->MarkRenderStateDirty();
	}
	const float Stop = FMath::Clamp(CVarCloudOpaque.GetValueOnGameThread() * CloudOpaqueBelow, 0.005f, 0.9f);
	if (!FMath::IsNearlyEqual(Clouds->StopTracingTransmittanceThreshold, Stop))
	{
		Clouds->SetStopTracingTransmittanceThreshold(Stop);
	}
	if (UMaterialInstanceDynamic* Mid = GetCloudMID(); Mid && CloudBaseDensity >= 0.f)
	{
		const float D = CloudBaseDensity * CloudDensityScale * CVarCloudDensity.GetValueOnGameThread();
		float Now = 0.f;
		if (!Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Cloud_GlobalDensity")), Now) || !FMath::IsNearlyEqual(Now, D))
		{
			Mid->SetScalarParameterValue(LyudSkyNames().Cloud_GlobalDensity, D);
		}
	}
}

void ALyudSky::SetCloudScudWanted(bool bScud)
{
	const double Now = FPlatformTime::Seconds();
	if (bScud)
	{
		ScudOffSince = -1.0;
	}
	else if (ScudOffSince < 0.0)
	{
		ScudOffSince = Now;
	}
	// the A/B instance standing in for the full one (0: none), only once the clouds have theirs
	const int32 Test = bCloudMIDSet && Clouds ? WantedCloudTest() : 0;
	// OldMS draws other light than the instance without scud: no swap to it then (NoGlowW and ScudTex draw the same
	// clouds as it without scud, tools/sky/scud_equiv.py)
	const bool bNoScud = !bScud && Now - ScudOffSince > 10.0 && CVarCloudScudSwitch.GetValueOnGameThread() > 0
		&& bCloudMIDSet && bCloudNoScudReady && CloudNoScudMID && Clouds && Test != 1;
	if (bNoScud != bCloudNoScudOn || Test != CloudTestOn)
	{
		UMaterialInstanceDynamic* From = GetCloudMID();
		bCloudNoScudOn = bNoScud;
		const bool bTestChanged = Test != CloudTestOn;
		CloudTestOn = Test;
		UMaterialInstanceDynamic* To = GetCloudMID();
		if (To != From && To && From)
		{
			// the layers, the lenses, the glow and the density as they are now (ULyudCloudSubsystem sets them again next)
			To->CopyParameterOverrides(From);
			Clouds->SetMaterial(To);
			CloudTestMSSet[0] = CloudTestMSSet[1] = CloudTestMSSet[2] = -2.f;
		}
		if (bTestChanged)
		{
			UE_LOG(LogTemp, Display, TEXT("LyudSky: the clouds' A/B instance %d (0: none, 1 OldMS, 2 NoGlowW, 3 ScudTex)"), CloudTestOn);
		}
	}
	if (CloudTestOn == 1)
	{
		ApplyCloudTestMS();
	}
}

int32 ALyudSky::WantedCloudTest()
{
	const int32 Cvar = CVarCloudTestMaterial.GetValueOnGameThread();
	const int32 I = Cvar == 1 ? 0 : Cvar == 2 ? 1 : CVarCloudScudTex.GetValueOnGameThread() > 0 ? 2 : -1;
	UMaterialInterface* const Mats[3] = { CloudMaterialOldMS, CloudMaterialNoGlowW, CloudMaterialScudTex };
	if (I < 0 || !Mats[I])
	{
		return 0;
	}
	TObjectPtr<UMaterialInstanceDynamic>* const Slots[3] = { &CloudOldMSMID, &CloudNoGlowWMID, &CloudScudTexMID };
	TObjectPtr<UMaterialInstanceDynamic>& Mid = *Slots[I];
	if (!Mid)
	{
		Mid = UMaterialInstanceDynamic::Create(Mats[I], this);
		Mid->SetFlags(RF_Transient);
		bCloudTestReady[I] = false;
		bCloudTestForced[I] = false;
		CloudTestCompleteSince[I] = 0.0;
		if (I == 0)
		{
			static const FName MS[3] = { TEXT("MS_Contribution"), TEXT("MS_Occlusion"), TEXT("MS_Eccentricity") };
			for (int32 J = 0; J < 3; ++J)
			{
				float V = -1.f;
				CloudTestMSDefault[J] = Mid->GetScalarParameterValue(FHashedMaterialParameterInfo(MS[J]), V) ? V : -1.f;
			}
		}
	}
	if (!bCloudTestReady[I])
	{
		// the same wait for complete shaders as the instance without scud (never drawn before)
		const FMaterialResource* R = Mid->GetMaterialResource(GMaxRHIShaderPlatform);
		const bool bComplete = R && R->IsGameThreadShaderMapComplete() && R->GetCompileErrors().Num() == 0;
		const double Now = FPlatformTime::Seconds();
		if (!bComplete)
		{
			CloudTestCompleteSince[I] = 0.0;
			// a material of its own (import_sky.py's M_LyudClouds_OldMS where the output node has no pins for the
			// octaves) can be asked for the rest of its shaders; an instance's static permutation cannot
			UMaterial* Own = Cast<UMaterial>(Mats[I]);
			if (Own && R && R->IsCompilationFinished() && R->GetCompileErrors().Num() == 0 && !bCloudTestForced[I])
			{
				bCloudTestForced[I] = true;
				Own->CacheShaders(EMaterialShaderPrecompileMode::Background);
			}
		}
		else if (CloudTestCompleteSince[I] <= 0.0)
		{
			CloudTestCompleteSince[I] = Now;
		}
		else if (Now - CloudTestCompleteSince[I] > 2.0 && Mid->GetMaterial()->MaterialDomain == MD_Volume)
		{
			bCloudTestReady[I] = true;
			UE_LOG(LogTemp, Display, TEXT("LyudSky: the A/B cloud material %s is ready"), *Mats[I]->GetName());
		}
	}
	return bCloudTestReady[I] ? I + 1 : 0;
}

void ALyudSky::ApplyCloudTestMS()
{
	UMaterialInstanceDynamic* Mid = CloudOldMSMID;
	if (!Mid)
	{
		return;
	}
	static const FName MS[3] = { TEXT("MS_Contribution"), TEXT("MS_Occlusion"), TEXT("MS_Eccentricity") };
	const float Want[3] = { CVarCloudTestMSContribution.GetValueOnGameThread(), CVarCloudTestMSOcclusion.GetValueOnGameThread(),
		CVarCloudTestMSEccentricity.GetValueOnGameThread() };
	for (int32 J = 0; J < 3; ++J)
	{
		// a cvar below 0: the instance's own value (set back only if one was set)
		const float V = Want[J] >= 0.f ? Want[J] : -1.f;
		if (V == CloudTestMSSet[J] || (V < 0.f && CloudTestMSSet[J] == -1.f))
		{
			continue;
		}
		CloudTestMSSet[J] = V;
		if (V >= 0.f || CloudTestMSDefault[J] >= 0.f)
		{
			Mid->SetScalarParameterValue(MS[J], V >= 0.f ? V : CloudTestMSDefault[J]);
		}
	}
}

void ALyudSky::UpdateSkyFog()
{
	UWorld* World = GetWorld();
	UExponentialHeightFogComponent* F = HeightFog.Get();
	// a level with no height fog: look again only every few seconds, not walk the actors each frame
	if (!F && World && World->GetTimeSeconds() >= NextHeightFogSearch)
	{
		NextHeightFogSearch = World->GetTimeSeconds() + 3.0;
		if (TActorIterator<AExponentialHeightFog> It(World); It)
		{
			F = It->GetComponent();
			HeightFog = F;
		}
	}
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const bool bDome = CVarDomeFog.GetValueOnGameThread() > 0;
	// the fog lies over the dome (2e7 cm out) too, or (lyud.Sky.DomeFog 0) is cut off short of it
	if (F && !FMath::IsNearlyEqual(F->FogCutoffDistance, bDome ? 0.f : 1.5e7f))
	{
		F->SetFogCutoffDistance(bDome ? 0.f : 1.5e7f);
	}
	if (!bDome || !F || !F->IsVisible() || !PC || !PC->PlayerCameraManager)
	{
		SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogD, FLinearColor(0.f, 0.f, 0.f, 0.f));
		SunHazeThrough = 1.f;
		return;
	}
	// what the renderer makes of the component (FExponentialHeightFogSceneInfo, FSceneRenderer::InitFogConstants): the
	// densities and falloffs per cm, each layer's density at the eye
	const float Eye = PC->PlayerCameraManager->GetCameraLocation().Z;
	const float H0 = F->GetComponentLocation().Z;
	auto AtEye = [Eye](float Density, float Falloff, float Height)
	{
		return Density * FMath::Pow(2.f, FMath::Clamp(-Falloff * (Eye - Height), -125.f, 126.f));
	};
	const float D0 = F->FogDensity / 1000.f, F0 = F->FogHeightFalloff / 1000.f;
	const float D1 = F->SecondFogData.FogDensity / 1000.f, F1 = F->SecondFogData.FogHeightFalloff / 1000.f;
	SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogA, FLinearColor(AtEye(D0, F0, H0), F0, AtEye(D1, F1, H0 + F->SecondFogData.FogHeightOffset), F1));
	{
		// the haze toward the sun, as FOG_DISK_HLSL works it out (air mass of an exponential layer round the earth)
		const float E = FMath::Max((float)SunDirection().Z, 0.f);
		auto Depth = [E](float DensityAtEye, float Falloff)
		{
			const float Fo = FMath::Max(Falloff, 1e-9f);
			const float C = FMath::Sqrt(2.f / (Fo * 0.693147f * PI * 6.371e8f));
			return DensityAtEye / Fo / (E + C);
		};
		const float Tp = Depth(AtEye(D0, F0, H0), F0) + Depth(AtEye(D1, F1, H0 + F->SecondFogData.FogHeightOffset), F1);
		SunHazeThrough = FMath::Clamp(FMath::Exp2(-Tp), 0.f, 1.f);
	}
	const FLinearColor In = F->FogInscatteringLuminance;
	SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogB, FLinearColor(In.R, In.G, In.B, 1.f - F->FogMaxOpacity));
	// the fog's glow toward the sun: its own colour x the light's, and the atmosphere's sunlight on the ground
	// (r.SupportSkyAtmosphereAffectsHeightFog, on by default)
	// the haze is lit by the clear sky's light only where there is a clear sky over it
	const float FogShare = FMath::Lerp(1.f, HazeSkyUnderDeck, DeckOpacity);
	if (!FMath::IsNearlyEqual(Atmosphere->HeightFogContribution, FogShare, 1e-3f))
	{
		Atmosphere->SetHeightFogContribution(FogShare);
	}
	const FLinearColor Light = SunLight->GetColoredLightBrightness();
	const FLinearColor Dir = F->DirectionalInscatteringLuminance * Light.GetLuminance()
		+ Light * Atmosphere->GetAtmosphereTransmitanceOnGroundAtPlanetTop(SunLight) * FogShare;
	SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogC, FLinearColor(Dir.R, Dir.G, Dir.B, FMath::Clamp(F->DirectionalInscatteringExponent, 1e-6f, 1000.f)));
	const float Haze = CVarSunHaze.GetValueOnGameThread() >= 0.f ? CVarSunHaze.GetValueOnGameThread() : SunHazeDimming;
	const float Veil = CVarSunVeil.GetValueOnGameThread() >= 0.f ? CVarSunVeil.GetValueOnGameThread() : SunVeilClear;
	SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogD, FLinearColor(F->DirectionalInscatteringStartDistance, 1.f, Haze, FMath::Clamp(Veil, 0.f, 1.f)));
	SkyMID->SetVectorParameterValue(LyudSkyNames().SkyFogE, F->SkyAtmosphereAmbientContributionColorScale * FogShare);
}

void ALyudSky::UpdateSkyMaterial()
{
	if (!SkyMID)
	{
		return;
	}
	auto Vec = [](const FVector& V) { return FLinearColor(float(V.X), float(V.Y), float(V.Z), 0.f); };
	const FVector SunDir = WorldDirection(SunPos.EastNorthUp());
	const FVector MoonDir = WorldDirection(MoonPos.EastNorthUp());
	// the celestial pole: the stars, the star's spin and Europa's north all turn about it
	const double Lat = FMath::DegreesToRadians(LatitudeDeg);
	const FVector Pole = WorldDirection(FVector(0.0, FMath::Cos(Lat), FMath::Sin(Lat)));
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunDir, Vec(SunDir));
	SkyMID->SetVectorParameterValue(LyudSkyNames().MoonDir, Vec(MoonDir));
	SkyMID->SetVectorParameterValue(LyudSkyNames().Pole, Vec(Pole));

	// the star turns once in SunRotationDays; its spots are new every in-game day (it is night at the change)
	const FDateTime Now = ShownTime();
	const double Days = (Now - FDateTime(2026, 1, 1)).GetTotalDays();
	const float Spin = float(FMath::Fmod(Days / FMath::Max(SunRotationDays, 0.1f), 1.0) * 2.0 * PI);
	const float DaySeed = float(FMath::FloorToDouble(Days));
	// a low sun: the disk brighter (the sky's own luminance stays where the atmosphere puts it although the light is
	// kept up: UpdateSky scales the atmosphere's sky and haze back, SkyLumScale stays 1)
	const float Low = LowSun() * FMath::Max(CVarLowSunLight.GetValueOnGameThread(), 0.f);
	const float DiskLow = CVarLowSunDiskGain.GetValueOnGameThread() >= 0.f ? CVarLowSunDiskGain.GetValueOnGameThread() : LowSunDiskGain;
	const ULyudSunset* SunsetDay = ULyudSunset::Get(this);
	const float SunsetDisk = SunsetDay ? SunsetDay->GetLook().DiskScale : 1.f;
	const float SunLum = SunIlluminance * SunDiskGain * CVarSunDiskGain.GetValueOnGameThread() * (1.f + DiskLow * Low) * SunsetDisk;
	// the glare (ULyudSunGlare): only the photosphere brighter; a material built before it takes the gain on the whole
	// star, its aureole, prominences and corona scaled back (OffLimb)
	const float OffLimb = bSkyHasGlare ? 1.f : 1.f / FMath::Max(GlareDiskGain, 1e-3f);
	if (bSkyHasGlare)
	{
		SkyMID->SetVectorParameterValue(LyudSkyNames().SunGlare, FLinearColor(GlareDiskGain, 0.f, 0.f, 0.f));
	}
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunDisk, FLinearColor(FMath::DegreesToRadians(SunSizeNowDeg() * 0.5f), SunLum * (bSkyHasGlare ? 1.f : GlareDiskGain), DaySeed, Spin));
	// the day's sunset colours the photosphere itself: deep red through a hazy evening, golden in clean air
	const float TintK = FMath::Clamp(CVarSunsetDiskTint.GetValueOnGameThread(), 0.f, 2.f);
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunDiskTint, SunsetDay && !bSpaceView ? FMath::Lerp(FLinearColor::White, SunsetDay->GetLook().DiskTint, TintK) : FLinearColor::White);
	// the day's spots are put on the face the star turns to us at noon, so they cross the disk while it is up
	const float NoonSpin = float(FMath::Fmod((DaySeed + 0.5) / FMath::Max(SunRotationDays, 0.1f), 1.0) * 2.0 * PI);
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunSpots, FLinearColor(NoonSpin, SunSpotUmbra, SunGranulation, SunFaculae));
	// the aureole, how much of the air's dimming the disk keeps, the prominences' and the corona's gains
	const float Dimming = CVarSunHorizonDimming.GetValueOnGameThread() >= 0.f ? CVarSunHorizonDimming.GetValueOnGameThread() : SunHorizonDimming;
	// the aureole: its full width round a setting sun, a third of it higher up
	const float AureoleK = FMath::Lerp(0.35f, 1.f, SunsetGlow()) * (SunsetDay ? SunsetDay->GetLook().AureoleScale : 1.f);
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunLook, FLinearColor(SunAureole * AureoleK * CVarSunAureole.GetValueOnGameThread() * OffLimb,
		FMath::Clamp(Dimming, 0.f, 1.f), SunProminenceGain * OffLimb, SunCoronaGain * OffLimb));
	const float Detail = CVarSunDetail.GetValueOnGameThread() > 0.f ? CVarSunDetail.GetValueOnGameThread() : SunDetailContrast;
	const float Rim = CVarSunRimClear.GetValueOnGameThread() >= 0.f ? CVarSunRimClear.GetValueOnGameThread() : SunRimClear;
	const float LimbK = CVarSunLimb.GetValueOnGameThread() > 0.f ? CVarSunLimb.GetValueOnGameThread() : SunLimbDarkening;
	SkyMID->SetVectorParameterValue(LyudSkyNames().SunLook2, FLinearColor(Detail, FMath::Clamp(Rim * Low, 0.f, 0.9f), LimbK, 0.f));
	// the day sky out of the red dwarf's navy (SH.DAY_SKY_HLSL): none by night, round sunset or in the space view
	const float DayLift = CVarDaySkyLift.GetValueOnGameThread() >= 0.f ? CVarDaySkyLift.GetValueOnGameThread() : DaySkyLift;
	const float DayK = bSpaceView ? 0.f : SmoothStep01(3.f, 12.f, (float)SunPos.AltitudeDeg);
	SkyMID->SetVectorParameterValue(LyudSkyNames().DaySky, FLinearColor(DayK, FMath::Max(DayLift, 0.f), FMath::Clamp(DaySkyPale, 0.f, 1.f),
		FMath::Clamp(DaySkyCapture, 0.f, 1.f)));
	// the star's activity: regions with their spots, prominences, flares (ULyudSunActivity sets their parameters)
	if (ULyudSunActivity* Activity = ULyudSunActivity::Get(this))
	{
		ActivityFlare = Activity->Update(SkyMID, Now, SunRotationDays, NoonSpin);
	}
	UpdateSkyFog();
	// x, w: the real moon's libration in longitude and latitude (docs/sky_events.md): Europa's face nods and turns through
	// the month as the moon's does, seen best in the telescope. It changes by under a degree a day: asked again only
	// when the shown time has moved a quarter of an hour (or jumped).
	const double LibDay = LyudEphemeris::DayNumber(ShownUtc());
	if (FMath::Abs(LibDay - LibrationDay) > 0.01)
	{
		LibrationDay = LibDay;
		const LyudSkyEvents::FMoon RealMoon = LyudSkyEvents::Moon(LibDay);
		LibrationLonRad = FMath::DegreesToRadians(float(RealMoon.LibrationLonDeg));
		LibrationLatRad = FMath::DegreesToRadians(float(RealMoon.LibrationLatDeg));
	}
	// z: Europa's phase law over Lommel-Seeliger, the same factor its light takes (UpdateSky)
	SkyMID->SetVectorParameterValue(LyudSkyNames().MoonLook, FLinearColor(LibrationLonRad, MoonNightHalo, MoonLawFactor, LibrationLatRad));

	const float Day = SmoothStep01(-6.f, 6.f, (float)SunPos.AltitudeDeg);
	const float NightK = CVarNightLight.GetValueOnGameThread();
	const float MoonLum = SunIlluminance * MoonDiskGain * FMath::Lerp(MoonNightBoost, MoonDayBoost, Day) * CVarMoonDiskGain.GetValueOnGameThread();
	// the ashen light on the dark side: a little of the sunlit ice's brightness, more by night
	const float MoonSize = MoonSizeNowDeg();
	if (!FMath::IsNearlyEqual(MoonLight->LightSourceAngle, MoonSize))
	{
		MoonLight->SetLightSourceAngle(MoonSize);
	}
	SkyMID->SetVectorParameterValue(LyudSkyNames().MoonDisk, FLinearColor(FMath::DegreesToRadians(MoonSize * 0.5f), bSpaceView ? 0.f : MoonLum, 0.012f, 1.f - Day));
	SkyMID->SetVectorParameterValue(LyudSkyNames().NightGlow, bSpaceView ? FLinearColor::Black : NightSkyGlow * ((1.f - Day) * NightK));
	if (bSpaceView)
	{
		// the star bare: no aureole, no air to dim it at the (Earth's) horizon
		SkyMID->SetVectorParameterValue(LyudSkyNames().SunLook, FLinearColor(0.f, 0.f, SunProminenceGain * OffLimb, SunCoronaGain * OffLimb));
	}
}

void ALyudSky::UpdatePlayerChannels(float DeltaSeconds)
{
	if (!bLightPlayerOutdoors)
	{
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	// sampled at 10 Hz (a new pawn at once): the vote moves at 5/s, so the switch comes at the same time give or take a sample
	RoofSampleClock += DeltaSeconds;
	if (RoofSampleClock < 0.1f && LitPawn == Pawn)
	{
		return;
	}
	const float SampleSeconds = RoofSampleClock;
	RoofSampleClock = 0.f;

	// Under the open sky when nothing is above the head, or only outdoor meshes (channel 1: a tree, the
	// porch over the door, the cable car's roof), which cast the sun's shadow themselves.
	const FVector Head = Pawn->GetPawnViewLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LyudSkyRoof), false, Pawn);
	// (heap array: GetAttachedActors takes only the default allocator; it runs at the 10 Hz sample now)
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached, true, true);
	Params.AddIgnoredActors(Attached);
	bool bOpen = true;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Head, Head + FVector(0, 0, RoofSearchHeight), ECC_Visibility, Params))
	{
		const UPrimitiveComponent* C = Hit.GetComponent();
		// an outdoor mesh that is a building with rooms (tag "Roof", e.g. the Academgorodok's houses) is a roof
		bOpen = C && C->LightingChannels.bChannel1 && !(C->GetOwner() && C->GetOwner()->ActorHasTag(TEXT("Roof")));
	}
	// a short vote so a gap between ceiling tiles or a door frame overhead does not flicker the light
	OutdoorsVote = FMath::FInterpConstantTo(OutdoorsVote, bOpen ? 1.f : 0.f, SampleSeconds, 5.f);
	// the first pawn of the level (a start, a load): where it stands now, at once, not a fade in from the club's
	// exposure and the eye's day adaptation from nothing
	const bool bFirstPawn = !LitPawn.IsValid();
	if (bFirstPawn)
	{
		OutdoorsVote = bOpen ? 1.f : 0.f;
	}
	const bool bNow = bPlayerOutdoors ? OutdoorsVote > 0.3f : OutdoorsVote > 0.7f;
	if (bFirstPawn)
	{
		OutdoorWeight = bNow ? 1.f : 0.f;
		DayAdaptEV = -1.e6f;   // UpdateExposure takes the day's adaptation at once
	}
	if (bNow == bPlayerOutdoors && LitPawn == Pawn)
	{
		return;
	}
	bPlayerOutdoors = bNow;
	LitPawn = Pawn;
	Attached.Add(Pawn);
	for (AActor* A : Attached)
	{
		TInlineComponentArray<UPrimitiveComponent*> Prims(A);
		for (UPrimitiveComponent* P : Prims)
		{
			P->SetLightingChannels(true, bPlayerOutdoors, P->LightingChannels.bChannel2);
		}
	}
}

namespace
{
	/** How much the day is a rainy one for the eye, 0..1: drizzle hardly, steady rain (2 mm/h) and more fully. */
	float DaylightRainShare(float PrecipMmH)
	{
		const float T = FMath::Clamp((PrecipMmH - 0.2f) / 1.8f, 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}
}

void ALyudSky::ApplyCloudShadowQuality()
{
	const float ResK = FMath::Clamp(CVarCloudShadowRes.GetValueOnGameThread(), 0.125f, 4.f);
	const float SamplesK = FMath::Clamp(CVarCloudShadowSamples.GetValueOnGameThread(), 0.125f, 4.f);
	const float ExtentK = FMath::Clamp(CVarCloudShadowExtent.GetValueOnGameThread(), 0.05f, 4.f);
	if (ResK == AppliedCloudShadowRes && SamplesK == AppliedCloudShadowSamples && ExtentK == AppliedCloudShadowExtent)
	{
		return;
	}
	if (BaseCloudShadowExtent < 0.f)
	{
		// the lights' own values (both made alike in the constructor), before any level scales them
		BaseCloudShadowRes = SunLight->CloudShadowMapResolutionScale;
		BaseCloudShadowSamples = SunLight->CloudShadowRaySampleCountScale;
		BaseCloudShadowExtent = SunLight->CloudShadowExtent;
	}
	AppliedCloudShadowRes = ResK;
	AppliedCloudShadowSamples = SamplesK;
	AppliedCloudShadowExtent = ExtentK;
	for (UDirectionalLightComponent* L : { SunLight.Get(), MoonLight.Get() })
	{
		if (!L)
		{
			continue;
		}
		// read when the light's render state is made: made again once, on a change of level (never per frame)
		L->CloudShadowMapResolutionScale = BaseCloudShadowRes * ResK;
		L->CloudShadowRaySampleCountScale = FMath::Max(0.25f, BaseCloudShadowSamples * SamplesK);
		L->CloudShadowExtent = FMath::Max(1.f, BaseCloudShadowExtent * ExtentK);
		L->MarkRenderStateDirty();
	}
}

void ALyudSky::UpdateCameraRoof(float DeltaSeconds)
{
	if (CVarCloudShadowIndoors.GetValueOnGameThread() != 0)
	{
		bCameraUnderRoof = false;
		CameraRoofClock = 0.f;
		return;
	}
	CameraRoofClock += DeltaSeconds;
	if (CameraRoofClock < 0.25f)
	{
		return;
	}
	CameraRoofClock = 0.f;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	// the camera, not the pawn (the bench flies the camera and leaves the pawn behind); the same roof as the pawn's
	// lighting channels take (UpdatePlayerChannels): anything over the head but an outdoor mesh, or an outdoor mesh tagged "Roof"
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	FHitResult RoofHit;
	FCollisionQueryParams RoofParams(SCENE_QUERY_STAT(LyudSkyCameraRoof), false, PC->GetPawn());
	bool bUnder = false;
	if (GetWorld()->LineTraceSingleByChannel(RoofHit, Eye, Eye + FVector(0, 0, RoofSearchHeight), ECC_Visibility, RoofParams))
	{
		const UPrimitiveComponent* RoofComp = RoofHit.GetComponent();
		bUnder = !(RoofComp && RoofComp->LightingChannels.bChannel1 && !(RoofComp->GetOwner() && RoofComp->GetOwner()->ActorHasTag(TEXT("Roof"))));
	}
	// two samples alike (half a second) before a change: a beam or a door frame overhead does not flicker the map
	if (bUnder == bCameraRoofSample)
	{
		bCameraUnderRoof = bUnder;
	}
	bCameraRoofSample = bUnder;
}

void ALyudSky::UpdateExposure(float DeltaSeconds)
{
	OutdoorWeight = FMath::FInterpConstantTo(OutdoorWeight, bPlayerOutdoors ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(EyeAdaptSeconds, 0.01f));
	const float Night = 1.f - SmoothStep01(-8.f, 8.f, (float)SunPos.AltitudeDeg);
	// a quarter of a stop wider per stop of moonlight lost, up to MoonlessExposureEV
	const float Moonless = FMath::Clamp(-FMath::Log2(MoonLight01 + 0.03f) / 4.f, 0.f, MoonlessExposureEV);
	// by day the eye adapts too: under a thick overcast and to a low winter sun (the weather's cloud, eased)
	float Opacity = 0.f, Rain = 0.f;
	if (const ULyudWeatherSubsystem* Weather = bSpaceView ? nullptr : ULyudWeatherSubsystem::Get(this))
	{
		const LyudWeather::FWeatherState& W = Weather->GetModelState();
		Opacity = 1.f - (1.f - W.Low.Cover * FMath::Clamp(W.Low.Density * 1.2f, 0.f, 1.f)) * (1.f - 0.7f * W.Mid.Cover * W.Mid.Density);
		// rain, not snow: falling snow and a white ground are the winter's bright look (docs/winter.md)
		Rain = DaylightRainShare(W.PrecipRate * (1.f - FMath::Clamp(W.SnowFraction, 0.f, 1.f)));
	}
	DeckOpacity = Opacity;
	const float LowSun = SmoothStep01(25.f, 5.f, (float)SunPos.AltitudeDeg);
	const float HighSun = SmoothStep01(35.f, 55.f, (float)SunPos.AltitudeDeg) * (1.f - Opacity);
	// only ever closes the eye by day (never by night: the night's exposure and the club's PP_Darkness are untouched)
	const float DayEV = (1.f - Night) * (CVarOvercastEV.GetValueOnGameThread() * Opacity + CVarLowSunEV.GetValueOnGameThread() * LowSun
		- FMath::Max(CVarRainEV.GetValueOnGameThread(), 0.f) * Rain * Opacity - FMath::Max(CVarHighSunEV.GetValueOnGameThread(), 0.f) * HighSun);
	// (a first pawn marks it far out of range: taken at once)
	DayAdaptEV = DayAdaptEV < -1.e5f ? DayEV : FMath::FInterpTo(DayAdaptEV, DayEV, DeltaSeconds, 0.5f);
	// the day's sunset holds the eye back while the twilight glows (ULyudSunset)
	const ULyudSunset* SunsetDay = ULyudSunset::Get(this);
	const float SunsetEV = SunsetDay ? SunsetDay->GetLook().ExposureEV : 0.f;
	OutdoorExposure->Settings.AutoExposureBias = BaseExposureBias + (NightExposureEV + Moonless) * Night + DayAdaptEV + SunsetEV;
	OutdoorExposure->Settings.BloomIntensity = FMath::Lerp(OutdoorBloom, NightBloom, Night) * GlareBloomScale;
	OutdoorExposure->BlendWeight = OutdoorWeight;
}

float ALyudSky::GetExposureOpenEV() const
{
	return OutdoorExposure ? (OutdoorExposure->Settings.AutoExposureBias - BaseExposureBias) * OutdoorWeight : 0.f;
}

FString ALyudSky::DebugReport() const
{
	return FString::Printf(TEXT("LYUDSKY %s sun alt %.2f az %.2f | moon alt %.2f az %.2f phase %.2f | sun lux %.2f moon lux %.4f | outdoors %d exposure %.2f x %.2f | moon phase angle %.1f law %.3f light %.4f ephemeris phase %.3f"),
		*ShownTime().ToString(TEXT("%Y-%m-%d %H:%M")), SunPos.AltitudeDeg, SunPos.AzimuthDeg, MoonPos.AltitudeDeg,
		MoonPos.AzimuthDeg, MoonPhase, SunLight->Intensity, MoonLight->Intensity, bPlayerOutdoors ? 1 : 0,
		OutdoorExposure->Settings.AutoExposureBias, OutdoorWeight, FMath::RadiansToDegrees(MoonPhaseAngle), MoonLawFactor,
		MoonLight01, MoonPhaseEphemeris) + FString::Printf(TEXT(" | low sun %.2f sky light %.2f shafts %.2f spec %.4f mie g %.2f | glare %.2f%s bloom x%.2f haze through %.3f | %s"),
		LowSun(), SkyLight->Intensity, SunLight->BloomScale, SunLight->SpecularScale, Atmosphere->MieAnisotropy,
		GlareDiskGain, bSkyHasGlare ? TEXT("") : TEXT(" (old sky material)"), GlareBloomScale, SunHazeThrough,
		ULyudSunActivity::Get(this) ? *ULyudSunActivity::Get(this)->GetDebugLine() : TEXT("no activity"))
		+ (ULyudSunset::Get(this) && ULyudSunset::Get(this)->GetLook().Weight > 0.f ? TEXT(" | ") + ULyudSunset::Get(this)->GetDebugLine() : FString());
}

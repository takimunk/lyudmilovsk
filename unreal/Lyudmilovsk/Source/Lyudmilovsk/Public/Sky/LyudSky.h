#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sky/Ephemeris.h"
#include "LyudSky.generated.h"

class UDirectionalLightComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;

/**
 * The sky over the outdoor world: the sun and the moon where they really stand over the Baltic coast at
 * the game's date and hour (UGameCalendar, ephemeris in LyudEphemeris), a physical atmosphere (blue day,
 * red sunset, dark night, haze over the distance), volumetric clouds, a sky light captured from all of it
 * in real time, and a star dome.
 *
 * Indoors stays separate: the sun and the moon light only lighting channel 1, which outdoor meshes add to
 * the default channel 0, so the club's own lamps keep it lit as before. The player's pawn gets channel 1
 * only while it stands under the open sky (nothing but outdoor meshes above its head), so the hero is
 * sunlit outside and not inside.
 *
 * Outside, the eye adapts: as the light fails after sunset the exposure opens up by up to NightExposureEV
 * stops over the club's fixed one, eased in over EyeAdaptSeconds as the player walks out (and back as
 * they walk in), so dusk and moonlit nights read instead of going black.
 *
 * The sun is a huge red dwarf (SunAngularDiameterDeg across, a ~3200 K star: limb darkening, boiling
 * granulation, and a living surface from ULyudSunActivity: active regions with spots and faculae turning with it,
 * prominences that grow, sway, erupt and fade, flares; docs/sun.md), kept the brightest thing in the sky down to the
 * horizon (the Sky|Sun settings) and the moon is Europa
 * (MoonSizeDeg, lit per pixel from the true sun direction, so its phases are right, with a faint
 * ashen light on its dark side). Both are drawn by the sky material (import_sky.py), not the atmosphere's
 * light disks, with brightness capped so they read rather than blind. Nights are lit by Europa as its phase says (a bright ice moon,
 * aquamarine soft-shadowed light, the same phase law as its disk) and never quite black (a faint airglow, NightSkyGlow).
 *
 * In the editor the sky shows EditorPreviewTime; in play it follows the calendar. The console variable
 * lyud.SkyHourOffset shifts either by some hours (look at a sunset or a night without waiting for it).
 */
UCLASS()
class LYUDMILOVSK_API ALyudSky : public AActor
{
	GENERATED_BODY()

public:
	ALyudSky();

	/** Where the world is on Earth (default: the Sambian coast west of Zelenogradsk). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Place") double LatitudeDeg = 54.96;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Place") double LongitudeDeg = 20.40;
	/** The calendar's clock is local time; Kaliningrad is UTC+2 all year. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Place") double UtcOffsetHours = 2.0;
	/** Compass yaw of the world: 0 = north is world +Y (out of the club's door), east is world -X. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Place") double NorthYawDeg = 0.0;

	/** The local date and hour the sky shows outside play. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Time") FDateTime EditorPreviewTime = FDateTime(2026, 10, 20, 16, 0, 0);
	/** Shift the shown hour, for looking at the sky at another time without touching the calendar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Time") float HourOffset = 0.f;

	/** Sunlight above the atmosphere, in the scene's lux (the club runs a fixed dark-room exposure); the atmosphere dims and reddens it near the horizon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float SunIlluminance = 40.f;
	/** The daylight's colour: the red dwarf's ~3200 K, paled toward white so the day stays pleasant (the disk itself is drawn deeper orange). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") FLinearColor SunColor = FLinearColor(1.f, 0.83f, 0.68f);
	/** Full moon light, scene lux: a huge bright ice moon, far brighter than real moonlight, so nights read as moonlit.
	 * Scaled by Europa's phase law (the disk's own brightness integrated, see MoonOppositionSurge) and by the air's
	 * transmittance toward it, the same as the sky material dims the disk with. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float FullMoonIlluminance = 1.1f;
	/** Europa's light: sea-wave aquamarine (teal-green), the night's own colour here, neither a cold blue filter nor
	 * the ice's cream. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") FLinearColor MoonColor = FLinearColor(0.55f, 0.85f, 0.8f);
	/** The sky light's tint at full night (the moonlit and airglow ambient in the same aquamarine; white by day). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") FLinearColor NightAmbientTint = FLinearColor(0.72f, 0.95f, 0.9f);
	/** Europa's phase law on top of Lommel-Seeliger (which the disk is shaded with per pixel): an opposition surge
	 * (1 + B0 / (1 + tan(a/2) / h), the shadow hiding of a porous ice regolith: the full moon flares up) and the
	 * shadows of a rough surface (exp(-k a)). a = the phase angle (sun-Europa-viewer). With these a quarter moon is
	 * ~0.12 of the full one, a crescent ~0.02. The disk and the light take the same number. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float MoonOppositionSurge = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float MoonOppositionWidth = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float MoonRoughness = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float SkyLightIntensity = 1.f;
	/** The faint glow of the night sky itself (airglow), sky luminance at full dark: keeps a moonless night dark blue, not black. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") FLinearColor NightSkyGlow = FLinearColor(0.012f, 0.03f, 0.056f);
	/** Star dome brightness at full dark (the day sky outshines it on its own). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Light") float StarBrightness = 1.f;

	/** The red dwarf's apparent size, degrees across (the Sun from Earth: 0.53). Also the sunlight's source angle: soft shadows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look", meta = (ClampMin = "0.1", ClampMax = "40")) float SunAngularDiameterDeg = 10.f;
	/** Europa's apparent size, degrees across: the one value for the moon's size (disk, halo, star mask, the moonlight's
	 * source angle all follow it). lyud.Sky.MoonSizeDeg overrides it when > 0. The 4096x2048 maps stay sharp up to ~25. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look", meta = (ClampMin = "0.1", ClampMax = "40")) float MoonSizeDeg = 14.f;
	/** The sun disk's luminance at the disk centre per lux of SunIlluminance, before the atmosphere dims it: brighter
	 * than anything it lights (a white wall in full sun is ~SunIlluminance/pi), so it reads as the light source, yet far
	 * from a real sun's, so it does not blind (0.14 before: dimmer than the clouds it lit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunDiskGain = 0.45f;
	/** The disk's detail (granulation, spots, faculae) steepened by this power: the bright disk sits on the tonemapper's
	 * shoulder, which would flatten it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunDetailContrast = 3.2f;
	/** The limb darkening (a quadratic law for a ~3000 K star) raised to this power for the screen: the disk's centre is
	 * on the tonemapper's shoulder, so the physical fall-off alone would leave a flat plate with a thin dark rim. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunLimbDarkening = 2.f;
	/** The sunspots' umbra brightness (of the disk's: small spots and pores only a little darker), the granulation's contrast (1 = as drawn) and the faculae's strength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunSpotUmbra = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunGranulation = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunFaculae = 0.6f;
	/** Europa's luminance (full sunlit ice) per lux of SunIlluminance, and how much brighter it is drawn by night (a bright
	 * icy disk at the night exposure) and by day (so it shows against the blue). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float MoonDiskGain = 0.012f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float MoonNightBoost = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float MoonDayBoost = 12.f;
	/** Europa's own faint halo by night. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float MoonNightHalo = 0.003f;
	/** Days the star's equator takes to turn once: its active regions (ULyudSunActivity) ride across the disk with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunRotationDays = 6.f;
	/** The warm glow round the star in the haze (forward scattering), over the disk's brightness; it grows as the star
	 * sinks and its light crosses more air (lyud.Sky.SunAureole multiplies it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunAureole = 1.f;
	/** How much of the air's dimming the disk keeps near the horizon (1 = all of it, physical; 0 = none): the eye adapts
	 * to a low sun, and a real one stays blinding to the last, so the setting star stays the brightest thing in the sky,
	 * deep orange-red. The colour always follows the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunHorizonDimming = 0.4f;
	/** The weather's haze and fog (the height fog) lie over the star dome too, so the horizon sinks into them; the star is
	 * drawn behind them with its own transmittance instead (FOG_DISK_HLSL): it keeps this share of the haze's dimming
	 * toward it (log share, 1 = physical: the eye adapts, as with SunHorizonDimming), and where it outshines the haze
	 * in front of it this share of the haze's flat glow is taken off (a real sun is far brighter than its haze). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunHazeDimming = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunVeilClear = 0.75f;
	/** The clear sky's share of the haze's light (the atmosphere's HeightFogContribution) under a closed cloud deck: the
	 * haze below it is lit by the deck's grey underside, not the blue sky (with all of it the horizon under an overcast
	 * shone as a white band below the deck's far edge). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float HazeSkyUnderDeck = 0.2f;
	/** The prominences' and the corona's brightness over the disk's (1 = as drawn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunProminenceGain = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunCoronaGain = 1.f;
	/** A low sun's light (below ~25 degrees): this much stronger at the horizon than the atmosphere alone leaves it
	 * (lit faces stay bright and warm against their long shadows), the sky light this share of its own (deeper
	 * shadows), the sunlight's specular this many times stronger (a glittering path on the sea), and the haze's
	 * forward glow stronger and narrower (the aureole over the sea and the land). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunLightGain = 1.5f;
	/** The disk itself this much brighter on the horizon (over SunDiskGain), on top of SunHorizonDimming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunDiskGain = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunAmbient = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunSpecularGain = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunMieGain = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunMieAnisotropy = 0.72f;
	/** The share of a low sun's extra light (LowSunLightGain) the clouds get: lit by all of it they shone as bright as
	 * the setting disk and washed it out where they cross it. The sky and the haze get none of it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float LowSunCloudLight = 0.3f;
	/** By day the share of the star's own warmth (SunColor) taken off the light the clouds scatter: lit by the red
	 * dwarf's peach light they were a cream brown; this turns their lit sides white-silver. It goes as the sun sinks
	 * (fully back by 4 degrees up), so sunrise and sunset clouds keep their warm colours (ULyudSunset's CloudTint). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float CloudSilver = 0.8f;
	/** By day the dome's zenith is this much brighter (x(1 + lift) overhead, a third of that at the horizon) and paled
	 * by DaySkyPale toward a clear blue (SH.DAY_SKY_HLSL): the atmosphere under a red dwarf alone gives a dusk-like navy.
	 * The sky light's capture takes DaySkyCapture of the change. All fade out below 12 degrees of sun (gone by 3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float DaySkyLift = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float DaySkyPale = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float DaySkyCapture = 0.5f;
	/** Round a low sun this share of the haze's glow is taken off just outside the disk (fading over a radius): the
	 * forward glow round a capped disk this big is as bright as the disk and blurs its limb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunRimClear = 0.5f;
	/** God rays: the bright star blurred radially over what stands in front of it (the light's screen-space shafts),
	 * at this scale when the star is low (a fifth of it high up), from scene colour over the threshold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunShaftBloom = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float SunShaftThreshold = 1.f;
	/** The light a flare of the activity adds at its full strength (a big flare of the rare sky adds up to a quarter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Sun") float ActivityFlareLight = 0.12f;
	/** The sunlight's specular strength: the drawn disk is far dimmer than a physical sun of SunIlluminance, so its
	 * reflections (the sea's glitter path) are toned down to match (0.012 for the dimmer disk before SunDiskGain 0.55). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float SunSpecularScale = 0.03f;
	/** Bloom outdoors (the club's level sets its own): low, so the big bright disk is not smeared into a blob. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float OutdoorBloom = 0.2f;
	/** Bloom outdoors at full night, and the atmosphere's haze (Mie) then as a share of the day's: the haze lit by a big
	 * moon at a night exposure would wrap Europa in a big glow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float NightBloom = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float NightMieShare = 0.15f;
	/** How much of the moonlight the clouds scatter (of the engine's): moonlit clouds round a big moon at the night exposure would glow into a halo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float MoonCloudScatter = 0.45f;
	/** The clouds' density over the cloud material's own. 24 was for the engine's simple cloud material (so a cumulus
	 * hid the low red sun and Europa instead of veiling them); M_LyudClouds (ULyudCloudSubsystem) sets each deck's
	 * optical depth from the weather itself, so 1 = as the weather says. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float CloudDensityScale = 1.f;
	/** Clouds letting through less than this of the light behind them are drawn opaque (the cloud component's
	 * StopTracingTransmittanceThreshold, 0.005 by default): a thick cloud hides the sun's disk, its
	 * limb and corona entirely instead of showing their outline through it. Kept small: past the cut the engine stops
	 * adding the cloud's deeper light, so a big cut (0.25) drew every core as a darker patch with a hard outline
	 * (over Europa it read as the disk's dark side drawn on the cloud); the density does the hiding instead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float CloudOpaqueBelow = 0.03f;
	/** The clouds' ray-march samples over the engine's (view and shadow): the thick clouds go grainy with too few.
	 * The view needs 2 with CloudDensityScale 8: at 1 the dense clouds' fringes speckle (the noise in their
	 * transmittance, with or without the opaque cut-off); the shadow samples don't show it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float CloudViewSamples = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") float CloudShadowSamples = 1.f;

	/** Unlit is-sky material on the dome: atmosphere luminance, sun and moon disks, stars (unreal/scripts/import_sky.py). Without one the atmosphere draws the sky itself. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> SkyMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> CloudMaterial;
	/** CloudMaterial with its "Scud" static switch off (import_sky.py: MI_LyudClouds_NoScud): the same clouds without
	 *  the scud code, drawn while no layer has scud (SetCloudScudWanted, lyud.Clouds.ScudSwitch). None: always CloudMaterial. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> CloudMaterialNoScud;
	/** The A/B materials for the clouds' cost (import_sky.py, docs/clouds.md "A/B"), drawn instead of CloudMaterial only
	 *  while a cvar asks and once their shaders are ready: MI_LyudClouds_OldMS (the multiple scattering before PR #128,
	 *  lyud.Clouds.TestMaterial 1), MI_LyudClouds_NoGlowW (the scud keeping the deck's whole glow, before PR #129,
	 *  lyud.Clouds.TestMaterial 2), MI_LyudClouds_ScudTex (the shreds' noise one fetch of the Shape volume,
	 *  lyud.Clouds.ScudTex 1). None: that test draws CloudMaterial. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> CloudMaterialOldMS;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> CloudMaterialNoGlowW;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Look") TObjectPtr<UMaterialInterface> CloudMaterialScudTex;

	/** How many stops the exposure opens outdoors at full night over the club's own (a day sky adds none). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Exposure") float NightExposureEV = 3.5f;
	/** The eye opens further on a darker night: up to this many stops more as the moonlight fails (a quarter of a
	 * stop per stop of moonlight lost), so a quarter-moon night is dimmer than a full one but readable, and a moonless
	 * one dark blue. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Exposure") float MoonlessExposureEV = 1.f;
	/** Seconds the eye takes to adapt walking out of or into the club. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Exposure") float EyeAdaptSeconds = 1.5f;

	/** Switch the player pawn's lighting channel 1 by whether it stands under the open sky. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Player") bool bLightPlayerOutdoors = true;
	/** How far above the pawn a roof is looked for, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Player") float RoofSearchHeight = 5000.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UDirectionalLightComponent> SunLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UDirectionalLightComponent> MoonLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UStaticMeshComponent> Dome;
	/** The outdoor exposure, blended in by how far the player is outside. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UPostProcessComponent> OutdoorExposure;

	/** The local date and hour the sky shows now. */
	UFUNCTION(BlueprintCallable, Category = "Sky") FDateTime ShownTime() const;
	/** The star's apparent size now, degrees across: SunAngularDiameterDeg, wider while it stands nearer (SetSunApproach). */
	UFUNCTION(BlueprintPure, Category = "Sky") float SunSizeNowDeg() const { return SunAngularDiameterDeg * SunApproachScale; }
	/**
	 * The star nearer than usual (the town's Big Sun day, ULyudFestivalSubsystem): its disk DiskScale times as wide (1 = as
	 * ever; the sunlight's source angle, the glare and the halos follow), its light LightScale times as strong. Eased by the
	 * caller; lyud.Sky.SunApproach overrides the disk's scale when > 0.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sky") void SetSunApproach(float DiskScale, float LightScale = 1.f);
	UFUNCTION(BlueprintPure, Category = "Sky") float GetSunApproach() const { return SunApproachScale; }
	/** Europa's apparent size now, degrees across (MoonSizeDeg or lyud.Sky.MoonSizeDeg). */
	UFUNCTION(BlueprintPure, Category = "Sky") float MoonSizeNowDeg() const;
	UFUNCTION(BlueprintCallable, Category = "Sky") float SunAltitude() const { return SunPos.AltitudeDeg; }
	UFUNCTION(BlueprintCallable, Category = "Sky") float SunAzimuth() const { return SunPos.AzimuthDeg; }
	UFUNCTION(BlueprintCallable, Category = "Sky") bool IsPlayerOutdoors() const { return bPlayerOutdoors; }
	/** How many stops the outdoor exposure is open over the club's fixed one now (night, moonless, the day's adaptation,
	 *  weighted by how far the eye has adapted to being outside): what a glow holds back to keep its look (LyudFireLight.h). */
	float GetExposureOpenEV() const;
	UFUNCTION(BlueprintCallable, Category = "Sky") float MoonAltitude() const { return MoonPos.AltitudeDeg; }
	/** Europa's lit fraction, 0 new .. 1 full. */
	UFUNCTION(BlueprintCallable, Category = "Sky") float MoonLitFraction() const { return float(MoonPhase); }
	/** World unit vectors toward the sun and the moon now, and toward a compass bearing on the horizon. */
	FVector SunDirection() const { return WorldDirection(SunPos.EastNorthUp()); }
	FVector MoonDirection() const { return WorldDirection(MoonPos.EastNorthUp()); }
	FVector BearingDirection(double BearingDeg) const;
	/** The dome's material instance (ALyudRareSky sets the aurora's, the flares' and the lightning's parameters on it). */
	UMaterialInstanceDynamic* GetSkyMaterialInstance() const { return SkyMID; }

	/** A flare on the star now, 0..1 (ALyudRareSky): the daylight a little brighter and whiter while it lasts. */
	UPROPERTY(Transient, BlueprintReadWrite, Category = "Sky") float FlareBoost = 0.f;
	/** The activity's flare now (ULyudSunActivity), its share of the daylight 0..1. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Sky") float ActivityFlare = 0.f;
	/** How much of a sunset's glow the sky shows: 1 from ~-3 to ~1 degrees, nothing above 10 or below -7 (the haze's
	 * stronger, narrower forward glow and the aureole's wide lobes; the light itself follows LowSun). */
	UFUNCTION(BlueprintPure, Category = "Sky") float SunsetGlow() const;
	/** How low the sun is for its light, 0 (above ~25 degrees) .. 1 (on the horizon) (x lyud.Sky.LowSunLight in use). */
	UFUNCTION(BlueprintPure, Category = "Sky") float LowSun() const;
	UFUNCTION(BlueprintCallable, Category = "Sky") FString GetDebugReport() const { return DebugReport(); }
	/** The dome's and the clouds' material instances (ULyudCloudSubsystem sets the clouds' parameters on them). */
	UMaterialInstanceDynamic* GetSkyMID() const { return SkyMID; }
	/** The clouds' instance drawn now (the one without scud while it is swapped in). */
	UMaterialInstanceDynamic* GetCloudMID() const { return bCloudNoScudOn ? CloudNoScudMID.Get() : FullCloudMID(); }
	/** ULyudCloudSubsystem, each tick before it sets the cloud parameters: whether a layer has scud now (its E.w > 0).
	 *  Without scud for a while (10 s) the clouds take the instance without the scud code (CloudMaterialNoScud, once its
	 *  shaders are ready), with scud they go back to the full one at once; both draw the same clouds without scud, the
	 *  parameters are copied over, so the swap does not show. */
	void SetCloudScudWanted(bool bScud);
	/** How much of the direct sunlight gets through an overcast (ULyudCloudSubsystem sets it from the cloud decks): under
	 * a thick grey deck the sun casts no crisp shadows, whatever the cloud shadow map makes of it. */
	void SetOvercastSunScale(float Scale) { OvercastSunScale = FMath::Clamp(Scale, 0.f, 1.f); }
	float GetOvercastSunScale() const { return OvercastSunScale; }
	/** ULyudCloudSubsystem, each tick: whether a closed low deck is overhead and it rains from it (the view's cloud
	 *  samples then scale by lyud.Clouds.OvercastSampleScale, 1 = off). */
	void SetCloudOvercastRain(bool bOn) { bCloudOvercastRain = bOn; }
	bool IsCloudOvercastRain() const { return bCloudOvercastRain; }
	/** The clouds draw with their instance (its shaders are ready). */
	bool IsCloudMaterialReady() const { return bCloudMIDSet; }

	/** On another world (Europa, ULyudEuropaSubsystem): no air, no clouds, no fog, no Europa on the sky and no
	 *  moonlight, the sky light down to SpaceSkyLight; the star with its light and the stars stay. */
	UFUNCTION(BlueprintCallable, Category = "Sky") void SetSpaceView(bool bOn);
	UFUNCTION(BlueprintPure, Category = "Sky") bool IsSpaceView() const { return bSpaceView; }
	/** The glare (ULyudSunGlare, docs/sun.md): the photosphere drawn DiskGain times brighter (the unadapted eye: blown
	 *  far over white, 1 = the adapted, detailed star) and the outdoor bloom BloomScale times stronger. The sky light's
	 *  capture keeps the adapted star. */
	void SetGlare(float DiskGain, float BloomScale) { GlareDiskGain = FMath::Max(DiskGain, 0.f); GlareBloomScale = FMath::Max(BloomScale, 0.f); }
	float GetGlareDiskGain() const { return GlareDiskGain; }
	/** How much of the sunlight the weather's haze and fog let through toward the eye now (the height fog along the
	 *  sun's direction, as the sky material draws the star behind it; 1 without fog). */
	float GetSunHazeThrough() const { return SunHazeThrough; }

	/** The sky light's intensity in the space view (the stars and the star's disk light next to nothing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky|Space") float SpaceSkyLight = 0.03f;
	/** Where the sky is seen from in the space view (ULyudEuropaSubsystem: Europa's ice): for a UTC time, world unit
	 *  vectors toward the sun and toward the planet. While one is set and the space view is on, the star, its light and
	 *  shadows, the day and the exposure follow that sky instead of the coast's; the planet stands where the moon was. */
	void SetSpaceObserver(TFunction<void(const FDateTime& Utc, FVector& OutSun, FVector& OutPlanet)> InObserver) { SpaceObserver = MoveTemp(InObserver); }
	/** The UTC time the sky shows now. */
	FDateTime ShownUtc() const { return ShownTime() - FTimespan::FromHours(UtcOffsetHours); }

	/** Move the sun and moon to the shown time. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Sky") void UpdateSky();
	/** Text for logs and tests: time, sun and moon altitude/azimuth, phase. */
	FString DebugReport() const;

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

private:
	/** Local east, north, up to world. */
	FVector WorldDirection(const FVector& Enu) const;
	void UpdatePlayerChannels(float DeltaSeconds);
	void UpdateExposure(float DeltaSeconds);

	/** The dome's material instance: sun, moon, pole directions, disk sizes and brightness each update. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SkyMID;
	void UpdateSkyMaterial();
	/** The weather's height fog as the sky material sees it over the dome (SkyFogA..E), for drawing the star behind it. */
	void UpdateSkyFog();
	TWeakObjectPtr<class UExponentialHeightFogComponent> HeightFog;
	/** World time of the next look for a height fog actor while the level has none (UpdateSkyFog). */
	double NextHeightFogSearch = 0.0;
	bool bSpaceView = false;
	float GlareDiskGain = 1.f;
	float GlareBloomScale = 1.f;
	float SunHazeThrough = 1.f;
	/** The dome's material has the SunGlare parameter (import_sky.py since the glare; an older build gets the gain on
	 *  the whole star instead, its off-limb light scaled back). */
	bool bSkyHasGlare = false;
	TFunction<void(const FDateTime& Utc, FVector& OutSun, FVector& OutPlanet)> SpaceObserver;
	/** A world direction as altitude and azimuth (WorldDirection's inverse). */
	FSkyPosition PositionOf(const FVector& World) const;
	/** How closed the low and middle cloud decks are 0..1 (UpdateExposure, from the weather). */
	float DeckOpacity = 0.f;
	/** The clouds' instance (CloudDensityScale on the material's "Cloud_GlobalDensity"). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMID;
	float CloudBaseDensity = -1.f;
	bool bCloudMIDSet = false;
	float OvercastSunScale = 1.f;
	/** SetSunApproach: the disk's and the light's scales now, and the source angle last given to the light. */
	float SunApproachScale = 1.f, SunApproachLight = 1.f, AppliedSunAngle = -1.f;
	bool bCloudErrorsLogged = false;
	double NextCloudLog = 0.0;
	bool bCloudShadersForced = false;
	double CloudCompleteSince = 0.0;
	/** The instance of CloudMaterialNoScud, whether its shaders are ready, whether it is on the clouds now. */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudNoScudMID;
	bool bCloudNoScudReady = false;
	bool bCloudNoScudOn = false;
	bool bCloudNoScudForced = false;
	double CloudNoScudCompleteSince = 0.0;
	/** When the scud last went (FPlatformTime seconds), -1 while there is scud. */
	double ScudOffSince = -1.0;
	/** The A/B instances (CloudMaterialOldMS, CloudMaterialNoGlowW, CloudMaterialScudTex), made the first time a cvar
	 *  asks for one; whether each one's shaders are ready and since when they are complete; which one stands in for
	 *  CloudMID now (0: none, 1 + its index). */
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudOldMSMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudNoGlowWMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudScudTexMID;
	bool bCloudTestReady[3] = { false, false, false };
	bool bCloudTestForced[3] = { false, false, false };
	double CloudTestCompleteSince[3] = { 0.0, 0.0, 0.0 };
	int32 CloudTestOn = 0;
	/** OldMS's multiple-scattering parameters as last set from lyud.Clouds.TestMS* (-1: its own) and its defaults. */
	float CloudTestMSSet[3] = { -1.f, -1.f, -1.f };
	float CloudTestMSDefault[3] = { -1.f, -1.f, -1.f };
	bool bCloudOvercastRain = false;
	UMaterialInstanceDynamic* CloudTestMID(int32 I) const { return I == 0 ? CloudOldMSMID.Get() : I == 1 ? CloudNoGlowWMID.Get() : CloudScudTexMID.Get(); }
	/** The full (scud) instance drawn now: CloudMID or the A/B one standing in for it. */
	UMaterialInstanceDynamic* FullCloudMID() const { UMaterialInstanceDynamic* Test = CloudTestOn > 0 ? CloudTestMID(CloudTestOn - 1) : nullptr; return Test ? Test : CloudMID.Get(); }
	/** Which A/B instance the cvars ask for and have ready (0: none), making it and waiting for its shaders. */
	int32 WantedCloudTest();
	void ApplyCloudTestMS();
	void MakeInstances();
	void UpdateClouds();

	FSkyPosition SunPos;
	FSkyPosition MoonPos;
	/** Europa's lit fraction and phase angle (rad) from the sun and moon directions the sky material is given. */
	double MoonPhase = 0.0;
	float MoonPhaseAngle = 0.f;
	/** The phase law's factor over Lommel-Seeliger (the sky material's MoonLook.z) and the moonlight now over the
	 * full moon's at the zenith (phase law, air, altitude). */
	float MoonLawFactor = 1.f;
	float MoonLight01 = 0.f;
	/** The ephemeris' own (geocentric) lit fraction, for the report. */
	double MoonPhaseEphemeris = 0.0;
	/** The real moon's optical libration (LyudSkyEvents::Moon, radians: longitude, latitude) that turns Europa's face on
	 *  the dome (MoonLook.x, .w), worked out again only when the shown day has moved by a quarter hour. */
	double LibrationDay = -1e9;
	float LibrationLonRad = 0.f, LibrationLatRad = 0.f;
	/** The ephemeris worked out at two times EphemerisStepSeconds of game time apart and interpolated between them
	 *  (UpdateEphemeris): the sun and the moon move a few thousandths of a degree a second, and a straight line over
	 *  the step is off by millionths of a degree. A jump of the clock or of the place works them out anew. */
	FSkyPosition EphemSun[2];
	FSkyPosition EphemMoon[2];
	double EphemPhase[2] = { 0.0, 0.0 };
	FDateTime EphemUtc0;
	double EphemLat = 0.0, EphemLon = 0.0;
	bool bEphemKeys = false;
	bool bEphemKey1 = false;
	void UpdateEphemeris(const FDateTime& Utc);
	bool bPlayerOutdoors = false;
	float OutdoorsVote = 0.f;
	/** lyud.Sky.CloudShadowIndoors 0: the camera is under a roof (UpdateCameraRoof, 4 Hz, two alike samples to change). */
	bool bCameraUnderRoof = false;
	bool bCameraRoofSample = false;
	float CameraRoofClock = 0.f;
	void UpdateCameraRoof(float DeltaSeconds);
	/** lyud.Sky.CloudShadowRes / Samples / ExtentScale x the lights' own values (read once, before the first scaling). */
	void ApplyCloudShadowQuality();
	float BaseCloudShadowRes = 1.f, BaseCloudShadowSamples = 1.f, BaseCloudShadowExtent = -1.f;
	float AppliedCloudShadowRes = -1.f, AppliedCloudShadowSamples = -1.f, AppliedCloudShadowExtent = -1.f;
	/** Time gathered since the last roof trace: the trace runs at 10 Hz, the vote takes the whole step. */
	float RoofSampleClock = 0.f;
	float LastShift = 0.f;
	/** The level's own exposure bias (the club's post process volume), read at BeginPlay. */
	float BaseExposureBias = 0.f;
	/** World time the clouds' light was last pushed to the sun (UpdateSky's hysteresis). */
	double LastCloudLightSet = -1.e9;
	float OutdoorWeight = 0.f;
	/** The day's adaptation to overcast and a low sun, stops (eased). */
	float DayAdaptEV = 0.f;
	TWeakObjectPtr<APawn> LitPawn;
};

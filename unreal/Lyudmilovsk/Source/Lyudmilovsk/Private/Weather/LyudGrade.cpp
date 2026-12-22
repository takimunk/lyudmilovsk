#include "Weather/LyudGrade.h"
#include "LyudMath.h"

#include "Components/PostProcessComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "RainModel.h"
#include "Sky/LyudSky.h"
#include "Weather/LyudWeather.h"
#include "WeatherModel.h"
#include "WindModel.h"

namespace
{
	TAutoConsoleVariable<int32> CVarGrade(TEXT("lyud.Grade"), 1, TEXT("0: no seasonal/weather colour grade outdoors (A/B)."));
	TAutoConsoleVariable<float> CVarStrength(TEXT("lyud.Grade.Strength"), 1.f, TEXT("Scales the seasonal/weather colour grade (1 = as designed; it is meant to go unnoticed)."));
	TAutoConsoleVariable<int32> CVarGradeDebug(TEXT("lyud.Grade.Debug"), 0, TEXT("1: print the colour grade's inputs on screen."));

	FVector4 Tint(float R, float G, float B) { return FVector4(R, G, B, 1.f); }
}

bool ULyudGradeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId ULyudGradeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULyudGradeSubsystem, STATGROUP_Tickables);
}

void ULyudGradeSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

float ULyudGradeSubsystem::GetSkyHazeScale(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const ULyudGradeSubsystem* G = World ? World->GetSubsystem<ULyudGradeSubsystem>() : nullptr;
	return G && G->HazeScale > 0.f ? G->HazeScale : 1.f;
}

void ULyudGradeSubsystem::EnsureActor()
{
	UWorld* World = GetWorld();
	const double Now = FPlatformTime::Seconds();
	if (!Sky.IsValid() && Now >= NextLook)
	{
		NextLook = Now + 2.0;
		if (TActorIterator<ALyudSky> It(World); It)
		{
			Sky = *It;
		}
	}
	if (!Sky.IsValid() || (GradeActor && Grade))
	{
		return;
	}
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	P.Name = MakeUniqueObjectName(World, AActor::StaticClass(), TEXT("LyudGrade"));
	GradeActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!GradeActor)
	{
		return;
	}
	Grade = NewObject<UPostProcessComponent>(GradeActor, TEXT("Grade"));
	Grade->bUnbound = true;
	Grade->Priority = 1001.f;
	Grade->BlendWeight = 0.f;
	GradeActor->SetRootComponent(Grade);
	Grade->RegisterComponent();
	FPostProcessSettings& S = Grade->Settings;
	S.bOverride_ColorSaturationShadows = S.bOverride_ColorGainShadows = S.bOverride_ColorOffsetShadows = true;
	S.bOverride_ColorSaturationMidtones = S.bOverride_ColorGainMidtones = S.bOverride_ColorContrastMidtones = S.bOverride_ColorGammaMidtones = true;
	S.bOverride_ColorSaturationHighlights = S.bOverride_ColorGainHighlights = true;
	S.bOverride_ColorContrast = true;
}

void ULyudGradeSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	EnsureActor();
	if (!Grade || !Sky.IsValid())
	{
		return;
	}
	const ULyudWeatherSubsystem* Weather = ULyudWeatherSubsystem::Get(World);
	if (!Weather)
	{
		return;
	}
	const LyudWeather::FWeatherState& W = Weather->GetModelState();
	const LyudWeather::FClimate C = LyudWeather::GetClimate();
	const FDateTime T = Weather->WeatherTime();
	const double Hours = LyudWeather::HoursSince2000(T.GetYear(), T.GetMonth(), T.GetDay(), T.GetTimeOfDay().GetTotalHours());
	const float SunAlt = float(LyudWeather::SunElevationDeg(Hours, C));
	const double Doy = LyudWeather::DayOfYearOf(Hours);
	// 1 in mid-winter .. 0 in mid-summer, the snow on the ground adding to the winter's look
	const float Winter = FMath::Clamp(float(0.5 + 0.5 * FMath::Cos(2.0 * PI * (Doy - C.ColdestDay) / 365.25)) + 0.3f * LyudMath::SmoothRange(2.f, 20.f, W.SnowDepthCm), 0.f, 1.f);
	const float Summer = 1.f - Winter;

	// the times of day: dusk and night (the blue hour first), the day, the low golden sun
	const float Dark = 1.f - LyudMath::SmoothRange(-8.f, 4.f, SunAlt);
	const float Day = LyudMath::SmoothRange(2.f, 20.f, SunAlt);
	const float GoldenSun = LyudMath::SmoothRange(-1.f, 4.f, SunAlt) * LyudMath::SmoothRange(16.f, 7.f, SunAlt);
	const float Clear = 1.f - LyudMath::SmoothRange(0.5f, 0.95f, W.CloudCover);
	const float Rain = LyudMath::SmoothRange(0.1f, 3.f, W.PrecipRate);

	WinterNight = Winter * Dark;
	// the winter's blue hour over snow (the sun 2 to 10 degrees down): the cosiest light of the year, the snow and the
	// shade deep blue, the lit windows and the lamps orange against it; gone by full night, so the nights stay as they were
	const float Snowy = LyudMath::SmoothRange(1.f, 8.f, W.SnowDepthCm);
	BlueHour = Winter * (0.4f + 0.6f * Snowy) * LyudMath::SmoothRange(3.f, -2.f, SunAlt) * LyudMath::SmoothRange(-13.f, -7.f, SunAlt) * (1.f - 0.5f * Rain);
	SummerDay = Summer * Day * (1.f - 0.6f * W.CloudCover);
	Golden = Summer * GoldenSun * Clear;
	Grey = FMath::Clamp(LyudMath::SmoothRange(0.6f, 1.f, W.CloudCover) * Day * 0.7f + Rain * 0.5f, 0.f, 1.f);
	Haze = W.Fog;

	const float K = CVarGrade.GetValueOnGameThread() > 0 ? FMath::Max(CVarStrength.GetValueOnGameThread(), 0.f) : 0.f;
	// all of it a few percent: the eye adapts to a tint it can't see, and that is the aim
	const float B = 0.07f * WinterNight * K;   // winter blue in shadows and middle tones
	const float A = 0.035f * SummerDay * K;    // summer air: lighter, a breath of ultramarine in the shade
	const float G = 0.03f * Golden * K;        // low summer sun: warm highlights
	const float M = 0.06f * Grey * K;          // grey and wet: muted colour
	const float F = 0.06f * Haze * K;          // fog: flatter
	const float U = 0.06f * BlueHour * K;      // the winter blue hour: the blue and the orange pulled apart

	FPostProcessSettings& S = Grade->Settings;
	S.ColorGainShadows = Tint(1.f - 0.55f * B - 0.25f * A - 0.6f * U, 1.f - 0.15f * B - 0.1f * A - 0.12f * U, 1.f + 0.45f * B + 0.35f * A + 0.35f * U);
	// (an offset's W is a luminance offset, unlike the multipliers' W = 1)
	S.ColorOffsetShadows = FVector4(0.f, 0.f, 0.004f * A + 0.003f * B, 0.f);
	S.ColorSaturationShadows = Tint(1.f + 0.4f * B - M, 1.f + 0.4f * B - M, 1.f + 0.4f * B - M);
	S.ColorGainMidtones = Tint(1.f - 0.25f * B + 0.1f * A + 0.15f * G - 0.3f * U, 1.f - 0.08f * B + 0.1f * A - 0.05f * U, 1.f + 0.2f * B + 0.2f * A - 0.1f * G + 0.25f * U);
	S.ColorGammaMidtones = Tint(1.f + 0.3f * A, 1.f + 0.3f * A, 1.f + 0.3f * A);
	S.ColorContrastMidtones = Tint(1.f - 0.4f * A - F, 1.f - 0.4f * A - F, 1.f - 0.4f * A - F);
	S.ColorSaturationMidtones = Tint(1.f + 0.4f * A - M, 1.f + 0.4f * A - M, 1.f + 0.4f * A - M);
	// the lamps stay sodium-warm: the highlights get a touch more colour, never the blue
	S.ColorSaturationHighlights = Tint(1.f + 0.6f * B + 1.2f * U - 0.5f * M, 1.f + 0.6f * B + 1.2f * U - 0.5f * M, 1.f + 0.6f * B + 1.2f * U - 0.5f * M);
	S.ColorGainHighlights = Tint(1.f + 0.4f * G + 0.08f * B + 0.25f * U, 1.f + 0.15f * G + 0.02f * B + 0.06f * U, 1.f - 0.25f * G - 0.05f * B - 0.2f * U);
	S.ColorContrast = Tint(1.f - 0.5f * F, 1.f - 0.5f * F, 1.f - 0.5f * F);

	// indoors it eases out over a few seconds (the eye's own adaptation is ALyudSky's)
	Outdoor = FMath::FInterpConstantTo(Outdoor, Sky->IsPlayerOutdoors() && !Sky->IsSpaceView() ? 1.f : 0.f, DeltaTime, 0.35f);
	Grade->BlendWeight = Outdoor * (K > 0.f ? 1.f : 0.f);

	// the sky's haze as a factor for ALyudSky's own Mie (it owns MieScatteringScale): crisp dry air, a little milkier
	// when humid, more in mist and rain; eased
	{
		const float Humid = FMath::Pow(FMath::Clamp(W.Humidity, 0.f, 1.f), 4.f);
		const float Want = K > 0.f ? 0.85f + 0.1f * Summer + 0.35f * Humid + 1.2f * LyudMath::SmoothRange(20000.f, 3000.f, W.VisibilityM) : 1.f;
		HazeScale = HazeScale < 0.f ? Want : FMath::FInterpTo(HazeScale, Want, DeltaTime, 0.2f);
	}
	if (CVarGradeDebug.GetValueOnGameThread() > 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(int32(0x6AADE), 0.f, FColor::Orange, DebugReport());
	}
}

FString ULyudGradeSubsystem::DebugReport() const
{
	return FString::Printf(TEXT("GRADE outdoor %.2f winter-night %.2f blue-hour %.2f summer-day %.2f golden %.2f grey %.2f haze %.2f sky haze x%.2f"),
		Outdoor, WinterNight, BlueHour, SummerDay, Golden, Grey, Haze, HazeScale);
}

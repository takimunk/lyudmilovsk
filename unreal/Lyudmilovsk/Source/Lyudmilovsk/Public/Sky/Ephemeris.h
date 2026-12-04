#pragma once

#include "CoreMinimal.h"

/** Where a body stands in the local sky: altitude above the horizon and azimuth from north through east, degrees. */
struct FSkyPosition
{
	double AltitudeDeg = 0.0;
	double AzimuthDeg = 0.0;

	/** Unit vector toward the body in local east, north, up. */
	FVector EastNorthUp() const;
};

/**
 * Low-precision sun and moon positions (Paul Schlyter's method, ~0.1 deg for the sun and ~0.3 deg for the
 * moon, good from 1900 to 2100): enough for the light to come from where it really would on that date.
 * Pure functions, no engine state.
 */
namespace LyudEphemeris
{
	/** Days since 2000-01-00 00:00 UT (Schlyter's day number), from a UTC date. */
	LYUDMILOVSK_API double DayNumber(const FDateTime& Utc);
	LYUDMILOVSK_API FSkyPosition Sun(const FDateTime& Utc, double LatitudeDeg, double LongitudeDeg);
	/** Topocentric (parallax corrected). PhaseFraction = lit part of the disk, 0 new moon .. 1 full. */
	LYUDMILOVSK_API FSkyPosition Moon(const FDateTime& Utc, double LatitudeDeg, double LongitudeDeg, double* PhaseFraction = nullptr);
	/** Local hour angles of the sun and the moon (geocentric), degrees 0..360 west of the meridian: what drives the tide. */
	LYUDMILOVSK_API void HourAngles(const FDateTime& Utc, double LongitudeDeg, double& SunHaDeg, double& MoonHaDeg);
	/** Geocentric unit vectors toward the sun and the moon in the equatorial frame of the date (x toward the equinox,
	 *  z toward the celestial north pole): what the moon's own sky is worked out from (ULyudEuropaSubsystem). */
	LYUDMILOVSK_API FVector SunEquatorial(const FDateTime& Utc);
	LYUDMILOVSK_API FVector MoonEquatorial(const FDateTime& Utc);
	/** Local sidereal time at a longitude, degrees 0..360 (0 longitude: Greenwich's): how far the Earth has turned. */
	LYUDMILOVSK_API double SiderealDeg(const FDateTime& Utc, double LongitudeDeg);
	/** Sunrise and sunset of Day at the game's place (54.96 N, 20.40 E, local clock UTC+2), hours, found in 4-minute
	 *  steps (7 and 17 if the sun never crosses). OutSetYaw, if given: the sun's bearing at sunset as a UE yaw (north +Y,
	 *  east -X; 30 if no sunset). */
	LYUDMILOVSK_API void TownSunTimes(const FDateTime& Day, float& OutRise, float& OutSet, float* OutSetYaw = nullptr);
}

# Sky events

What happens in the sky on a given night besides the planets of `docs/telescopes.md`: meteor showers on their real
dates, the real moon's phase and libration, satellites crossing the dusk, planets standing side by side.

**State: the rules and their checks only.** `Private/Sky/SkyEventsModel.{h,cpp}` (namespace `LyudSkyEvents`, plain C++
over the telescopes' `LyudScope::Sky`) and `tools/skyeventsim`. Nothing in the game calls it yet: no meteors are drawn
from it, the eyepiece's moon is not turned by it, no diary or paper line is written from it. That wiring is the next
step (see the end).

## What the model answers

- **Meteor showers.** Eight: Quadrantids (3 Jan), Lyrids (22 Apr), Eta Aquariids (6 May), Perseids (12 Aug), Orionids
  (21 Oct), Leonids (17 Nov), Geminids (14 Dec), Ursids (22 Dec). Each is tied to the sun's ecliptic longitude at its
  maximum, taken from the planets' model, so it falls on its date every year. `Meteors(sky, moon lit, moon altitude,
  cloud cover)` gives what a watcher would count in an hour: the zenithal rate, times the sine of the radiant's height,
  times 2.5 per magnitude of sky lost to twilight and moonlight, times the clear share of the sky; and the sporadic
  background (about 4 an hour in the evening, 12 before dawn).
- **The moon.** `Moon(day)`: longitude and latitude (Schlyter's elements with the larger perturbations, about 2'), the
  lit part, the age, waxing or waning, and the optical libration in longitude and latitude (Meeus ch. 53). `NextPhase`
  finds the next new or full moon. The game's own moon in the sky is `ALyudSky`'s; this is the real one, for whoever
  wants the eyepiece's disc phased and turned as the real moon is that night.
- **Satellites.** Three on circular orbits whose planes turn with the earth's bulge: `mir` (390 km, 51.6°, bright),
  `meteor` (830 km, polar), `zarya` (560 km, 65°). `Where` gives one's place in our sky and whether the sun still reaches
  it; `Passes(from, to)` lists the passes seen (above 10°, sunlit, the sun 6° down), each with its rise, top and end, and
  whether it goes out in the earth's shadow.
- **Conjunctions.** `Conjunctions(from, to)`: pairs of Venus, Mars, Jupiter and Saturn within 3° in a dark sky, with the
  closest night, the separation, the height and evening or dawn.

## Checks

`tools/skyeventsim/run.sh test` (4,438 checks; in `tools/run_all_suites.sh`), against dates anybody can look up:

- the equinox and solstices of 2026 from the sun's longitude; every shower's maximum on its date in 2026-2029;
- new moons 2000-01-06 18:14, 2024-04-08 18:21, 2026-08-12 17:37 UT and full moons 2000-01-21 04:40, 2025-03-14 06:55 UT
  (all but the first are eclipses: the moon is also checked to be at its node) within two hours; thirteen months of
  29.2 to 29.9 days; the libration swinging 6 to 8° in longitude and 6 to 7° in latitude;
- the great conjunction of Jupiter and Saturn on 21 December 2020 (under 0.25°), Venus and Jupiter on 9 June 2026;
- passes: minutes long, sunlit at the top, in a dark sky, none of the low station around midnight in December (it is in
  the earth's shadow then), never over the pole for a 51.6° orbit.

`tools/skyeventsim/run.sh year` prints the game's first year (from 2026-10-20): the Geminids of 14 December are the
year's best (about 110 an hour before dawn, a thin moon), the Perseids of 2027 have an 84 % moon, Mars and Jupiter stand
1.2° apart before dawn on 16 November 2026.

## In the game (ALyudSkyEvents)

`Public/Sky/LyudSkyEvents.h`, `Private/Sky/LyudSkyEvents.cpp`; `ULyudSkyEventsSubsystem` spawns one actor in every game
world with an `ALyudSky`. Every 20 s it asks the model for tonight's sky (the game's moon is Europa: its lit fraction
and altitude go in as the moon; the weather's cloud cover):

- **Meteors**: while the sun is 12° down and the cloud cover under 0.6, an `ALyudMeteors` of its own runs at
  `ShowerPerHour + SporadicPerHour` an hour of the calendar (at a fast clock the gaps shrink with it, never under 2 s;
  the actor's end is in calendar seconds too) (exponential gaps about the mean), streaking away from the shower's real radiant
  (`ALyudMeteors::Configure`; the festival's Perseids keep their own actor). A meteor counts when the hero is outdoors
  and its middle is within 50° of the view: `observe meteor`; the first ever gives `night_sky/meteor` and the diary line,
  five of one shower in a night `night_sky/shower` and `observe shower`, `observe shower_<id>`.
- **At dusk** on a night when a shower of ZHR 15 or more runs at half its peak or better, a diary line (once a shower a
  year) says it is worth staying up: the Orionids are on the game's first night.
- **The comet** (docs/telescopes.md "The comet"): at dusk, when it is brighter than the ninth magnitude and 22° clear of
  the sun, once a year a diary line that it is back and where to look (`journal.sky.eye_comet_west` / `_east`).
- **Satellites**: whichever of Mir, Meteor and Zarya is `bSeen` is drawn as a small glowing dot 3 km off, followed every
  frame; four seconds within 20° of the view: `observe satellite`, the first of each a diary line, `night_sky/satellite`.
- **Planets side by side**: two of Venus, Mars, Jupiter, Saturn within 3°, both 5° up, the sun 6° down; three seconds
  within 25° of the pair: the diary line (once a pair a year), `night_sky/conjunction`, `observe conjunction`.
- Once-only things are kept in `ULyudSkyLog::Sights` as `eye_*` (saved with the log).
- Data: collection `night_sky` and quest `falling_stars` (10 meteors, then a satellite) in
  `tools/city/content/x_sky_events.json`, words in `tools/city/content/strings/sky_events.json` (regenerate with
  `python3 tools/city/interiors.py`).
- Console: `lyud.SkyEvents.Debug 1`, `lyud.SkyEvents.Rate <per hour>` (forces a dark clear sky too),
  `lyud.SkyEvents.Satellite [mir|meteor|zarya] [seconds]`, `lyud.SkyEvents.Report`. Developer mode (group `scope`): `sky.meteors`
  (ten a minute in a dark clear sky / the model's rate again) and `sky.satellite` (Mir over the top now, 90 s).

## Next (not done)

1. Done: the libration. Europa (the game's moon, drawn by the dome, which is what the eyepiece shows) already takes
   its phase from the real sun and moon directions; its face now also turns by the real moon's libration
   (`ALyudSky::UpdateSkyMaterial` puts `Moon(day)`'s longitude and latitude libration in `MoonLook.x`/`.w`, worked out
   again every quarter hour of shown time; `tools/sky/sky_hlsl.py` MOON_HLSL turns the map by them). Seen once
   `unreal/scripts/import_sky.py` rebuilds M_LyudSky on the Mac.
2. The paper: tomorrow's shower, tonight's conjunction (`tools/paper/strings_src.py`). The club boards already have the
   astronomy circle's notices: the five showers before their maxima (`sky_*`) and the satellites of the dusk in the
   hero's first weeks (`sky_satellites`, days 5 to 20).

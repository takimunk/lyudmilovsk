# Sky events

What happens in the sky on a given night besides the planets of `docs/telescopes.md`: meteor showers on their real
dates, the real moon's phase and libration, satellites crossing the dusk, planets standing side by side.

**State: wired (2026-12-04, not yet compiled or looked at on the Mac).** `Private/Sky/SkyEventsModel.{h,cpp}` (namespace
`LyudSkyEvents`, plain C++ over the telescopes' `LyudScope::Sky`) and `tools/skyeventsim`. In the game:

- **Meteors every night.** `ULyudRareSkySubsystem` spawns one `ALyudMeteors` in its nightly mode (`SetupNightly`, the
  festival's shooting stars as the drawing). Every 20 s it asks `Meteors()` with the sky actor's sun and moon and the
  weather's cloud cover, waits `MeteorGapSeconds(rate)` between streaks (a Poisson stream, real seconds), and draws the
  shower's share away from the radiant where it stands, the sporadic ones from anywhere. Nothing in the space view. It
  sleeps (`SetActorTickInterval`) to the next meteor or the next look at the model. `lyud.Sky.Meteors <per hour>` forces a
  rate for a look (negative: the model's).
- **The diary.** The first meteor of a shower that crosses the view under an open sky (a trace, once a shower: flag
  `sky.shower.<id>`) writes `journal.sky.shower.<id>`.
- **A satellite at dusk.** While `SeenSatellite()` says one is seen (and the cover is under 0.7) the same actor shows it
  as a steady point 3 km off, moved ten times a second. In a telescope's ×3 or ×12 eyepiece, held in the inner field
  for 2 s, it is the sight `satellite` (`LyudScope::ESight::Satellite`, `FLook::bSatellite`): a diary line
  (`journal.sky.satellite`), `observe satellite` for the quests; logged, not a piece of the collection (as `noctilucent`).
- **Planets side by side.** A counted look at a planet while another stands within 3 degrees of it and shows
  (`LyudScope::Companion`) writes `journal.sky.conjunction` once (flag `sky.conjunction`) and tells `observe conjunction`.
- **The boards.** `tools/paper/strings_src.py` `SKY_NOTICES` (club boards): the Quadrantids, Lyrids, Orionids, Leonids
  and Geminids in the days before their maxima (the Perseids had `astro`), the satellites of the dusk in the first weeks,
  Mars and Jupiter side by side to 16 November 2026. `tools/skyeventsim/check_notices.py` (in `run.sh test`) holds every
  window against the model for the first three years.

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

## Next (not done)

1. The eyepiece's moon with the real phase and libration: the game's moon is Europa (`ALyudSky`, 14 degrees across, its
   own phase), so `Moon()`, `NextPhase` and the libration still have no caller. They wait for a real-moon view if one is
   ever wanted.
2. `Passes()` and `Conjunctions()` are used by the checks only: a paper column "tonight in the sky" from them (the
   paper's model is `TownPaperModel.h`) would replace the hand-dated notices.
3. On the Mac: compile, then look at a December night (`lyud.Sky.Meteors 600`), a pass at dusk on foot and at ×3, and
   the streaks' and the point's brightness against the dome.

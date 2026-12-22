# Why the club «Атон» is bright in the trailer and dark in the game (2026-12-22)

Owner: «В Атоне должно быть темно. Там, когда я играю, там темно. В трейлере почему-то очень светло.»
«Атон» here is the computer club with the endless corridor (Lvl_Scene01; the trailer's unit A, `TrailerClub.cpp`,
calls it «Атон»). Verdict: **the trailer's capture stand, not the game.** Main's game lighting is unchanged and needs
no fix. The trailer code lives only on `origin/trailer-1218` / `origin/integrate-1219`; line numbers below are from
`trailer-1218`.

## How the game keeps it dark (main)

- `unreal/scripts/import_scene01.py:1046-1053` `PP_Darkness`: an unbound volume with **manual** exposure, bias 7.3.
  Manual exposure in UE 5 applies the physical camera (`AutoExposureApplyPhysicalCameraExposure`, default on): the
  exposure follows ISO 100, 1/60 s and the aperture `DepthOfFieldFstop` (default **f/4**).
- `import_scene01.py:912-945`: past the invisible wall (y −2380, the hero's desk is at −1685) the 90 m corridor
  chunk is repeated 4 times as **unlit copies without collision** (`copy_actor`, line 931); only bulbs and screens
  glow. A black local fog volume (extinction 10, lines 1060-1069) swallows the distance.
- `Private/Sky/LyudSky.cpp:864-930` (`UpdatePlayerChannels`): every 0.1 s a line trace goes up 50 m from the
  pawn's view point. Nothing above (or only lighting-channel-1 meshes) = **outdoors**. Outdoors, `UpdateExposure`
  (`LyudSky.cpp:934-958`) blends in `OutdoorExposure` (priority 1000, unbound) over 1.5 s, whose bias is the club's
  7.3 **plus** `NightExposureEV` 3.5 at night, plus up to `MoonlessExposureEV` 1, plus day adaptation (overcast up to
  +2, low sun +0.7) and the sunset's EV.

The player can never stand past the wall, so in the game the trace always hits the club's ceiling: indoors, 7.3, dark.

## What the trailer stand changes (in order of likely size)

1. **The ghost pawn in the far copies is "outdoors"** (+3.5 to +4.5 EV at night, 11-23x brighter; +0 to +2.7 EV
   by day). `LyudTrailer.cpp:249-283` (`GhostOn`) and `:329-334` (`lyud.Trailer.Cam`) move the hidden pawn to the
   free camera. A flight down the corridor past ~90 m from the hall puts it under the copies, which have no
   collision (`import_scene01.py:931`): `LyudSky.cpp:896` hits nothing → `bPlayerOutdoors` → the outdoor exposure
   (`LyudSky.cpp:955-957`) opens the eye as if the hero had walked out at night.
2. **Lens: f/2.8 on the free camera brightens the manual exposure by 1 EV** (2x); a lower f-stop more (f/2 +2 EV,
   f/1.4 +3 EV). `LyudTrailer.cpp:196` `GFstop = 2.8f`, `:209-219` `ApplyLens` overrides `DepthOfFieldFstop` whenever
   depth of field is on (`lyud.Trailer.Lens <focus> [fstop]`, `:363-374`). With physical camera exposure on, the
   aperture is part of the exposure, not only of the blur.
3. **Lights that the game does not have.** `TrailerClub.cpp:581-588`, `:666-770` (`lyud.Trailer.Club.Lights`):
   a warm 6 cd point light at every second station and a 2 cd screen glow at every station, only at y < −2300, i.e.
   exactly the dark corridor past the wall. `lyud.Trailer.Club.Screens 1` switches every dark screen on, and
   `lyud.Trailer.Club.Haze` (`:975-1012`) can lower the black fog's extinction and give it an emissive colour: the
   distance glows instead of going black.

The free camera itself (`ACameraActor`, `LyudTrailer.cpp:305-322`) sets no exposure of its own: its post-process
overrides only depth of field and motion blur.

## What the stand should do instead (no change to the game)

- **Ghost**: keep the pawn indoors. Either don't use `lyud.Trailer.Ghost` in the club (nothing there needs the pawn
  to follow: people, streaming and lights of the club are all present), or give it a fixed offset that keeps it in
  the real chunk (e.g. the hall), or add a stand switch that pins `ALyudSky::bPlayerOutdoors` / sets
  `bLightPlayerOutdoors = false` on the sky actor while shooting interiors. Outdoor weight
  (`ALyudSky::OutdoorExposure->BlendWeight`, in `ALyudSky::DebugReport`) must stay 0 in the club.
- **Lens**: in manual-exposure levels compensate the aperture: either keep f/4 (`lyud.Trailer.Lens <focus> 4`), or
  have `ApplyLens` also override `AutoExposureApplyPhysicalCameraExposure = false` (blur without an exposure change),
  or add `log2((4/fstop)^2)` back as a negative `AutoExposureBias` on the camera.
- **Lights / screens / haze**: don't enable `Club.Lights` (or keep `WarmCd`/`ScreenCd` at ~0.3 and only where the
  game has lamps), don't lighten `Club.Haze` (`-1` = the level's own black fog); screens on is fine for a few
  stations near the camera, not the whole corridor.
- Quick A/B on the Mac: the same frame with the pawn's own view (`lyud.Trailer.Cam off`) and with the stand's free
  camera at the hero's desk; the two must match in brightness before any shot is captured.

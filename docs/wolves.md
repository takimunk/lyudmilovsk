# Wolves

The North's wolf pack (2026-12-18, Dima: "wolves howling at the moon, with a beautiful sound", for the trailer and for
the North's nights). Six grey wolves: the leader and his she-wolf, two yearlings, two pups of the spring.

## Where they live

`tools/wolves/wolves_map.py` -> `Content/AnimalsData/wolves.json` (rerun when the North's land changes; `--check`):

- **Den**: a level spot in the stone-birch wood on the Old Cone's quiet east side, out of sight of the trail (map ~-490, 2590).
- **Howl rocks**: the Old Cone's grassy summit (-372, 2779, 123 m: it stands over the meadow and the ranger's hut, so
  from the trail one sees the pack against the eastern sky, where the moon rises) and the High Cone's rim (-430, 3209, 158 m).
- **Routes** den -> Old Cone -> High Cone -> den: A* over the macro land (slope cost, no cliffs or water, kept off the
  hut, the gate, the meadow, the camp and the spring), points with the land's height where the game starts its ground traces.

## A night of theirs

The life is plain C++ (`Private/Animals/WolfPack.h/.cpp`, `tools/wolfsim/run.sh test|night`). By day they sleep at the
den. A few minutes after dusk they trot up to the Old Cone in file, spread out on the top in a shallow arc across the line
to the moon, settle, and howl: the she-wolf or the leader starts (in turn), the others join one after another a second or
two apart, the pups last, each holding its howl as long as its voice lasts, a breath, again, for 40-75 s; the chorus
thins out and they rest 2-5 minutes; two sessions on a rock, then on to the other cone. With the moon up (over 2 deg,
cloud under 0.8) every session; with no moon only a third of them. At dawn they go home. A person coming within ~18 m
(or running at them within 32 m) makes them break off and trot 40 m away; they watch from there and come back once the
person is 60 m off for 20 s. Wolves are never seen by day unless one goes to the den.

## In the game (`ULyudWolvesSubsystem`, `Public/Animals/LyudWolves.h`)

- **Body v2 (2026-12-22, Dima: the trailer's wolves looked like dogs)**: `blender/animals/wolf_from_laika.py` warps the
  laika's generated body (gen/Laika/ue) into a grey wolf's: legs 12% longer and fuller about each leg's own column (big
  paws, slim wrists), the head 10% bigger about the poll with the muzzle 36% longer and 22% broader, the ears smaller,
  lower and set wider, the neck's mane and throat ruff in the shape itself, the chest narrower with a tuck-up, and the
  laika's thin tail with its lumpy tuft rebuilt as a bend into a straight, evenly bushy brush hanging low. It prints a
  lint (faces stretched over 2x, folds; the tail's turned faces against the laika's own). `wolf_coat.py` repaints the
  coat from each texel's place on the body: the husky mask softened (white brows and cheeks to buff-grey, the dark
  lines lifted), a grizzled dark saddle, the coat cooler and greyer, a pale underside, clean amber irises round the
  laika's pupils (hand-read on its coat). In anatomy.py: `gen_top` (the body's top, so the withers come out ~83 cm),
  shorter neck/cheek shell fur, `face_fade` (the shells taper to nothing toward the bare face: no rim of plates),
  a coarser `shell_proxy` (LOD0 51.0k, LOD1 29.8k triangles, under the first wolf's 51.6k/30.3k).
  Rebuild: `python3 blender/animals/wolf_from_laika.py blender/animals/gen/Laika/ue`, then the build below, then
  `unreal/scripts/import_animals.sh Wolf` (or wolves_tools/import_wolves.py).
- **Bodies**: `AAnimalActor`, breed `Wolf` (`blender/animals`: `_derive("Shepherd", "Wolf")`, coats grey/pale/dark,
  clips Howl (sitting up tall, chest full, muzzle ~57 deg up, the mouth an O, ears back; from standing it sits
  down first: SitDown) and HowlStand (~55 deg), fading in over 0.8 s, a single-tracking trot with the head low (animals.md, "Clips 2026-12-22"); the generated body in `gen/Wolf`), drawn within
  `lyud.Wolves.DrawDistance` (1500 m) of the camera, traced onto the ground (from just over where each stood, never from
  the sky), along the slope near the camera, shadows within ~80 m. Before the Wolf breed is imported they are grey shepherds.
- **Voices**: `/Game/Audio/Wolves/S_wolf_howl_low_NN`, `_high_`, `wolf_yip`, `wolf_chorus`, `wolf_howl_far` (`audio/sounds.json`,
  group wolves, ElevenLabs SFX v2 via fal). Each howl plays from its wolf's head at the wolf's pitch (a shade off each
  time), through an attenuation of open air (full to 25 m, -42 dB at 3 km, the highs dulled with distance): heard over the
  whole North at night. Its echo comes off the other cone ~1 s later, low-passed, at 0.28. From over 350 m the session
  also gets a chorus bed under the voices. Indoors everything is muffled.
- The moon is `ALyudSky`'s (Europa: `MoonAltitude`, `MoonDirection`, `MoonLitFraction`); the clock `UGameCalendar`; a jump
  of the clock (dev mode, a load) puts the pack where the new hour has it.

## Console and dev mode

`lyud.Wolves 0|1`, `lyud.Wolves.Shy 0|1`, `lyud.Wolves.Howl [old_cone|high_rim]`, `lyud.Wolves.Report`,
`lyud.Wolves.Debug 1`, `lyud.Wolves.Volume`, `lyud.Wolves.Echo`, `lyud.Wolves.DrawDistance`.
Dev panel (F7): actions `wolves.howl`, `wolves.shot`; teleports `wolves_meadow` (the view from the trail, 22:30),
`wolves_old_cone`, `wolves_den`.

**The trailer's shot**: `lyud.Wolves.Shot [rock=old_cone] [distance m=30] [height m=0] [days=40]` moves the clock to the
next night with a bright moon (lit >= 0.8) 9-20 deg up and the sun under -12 deg, forces a clear sky
(`lyud.Weather.Preset clear`), puts the pack on the rock in an arc across the moon howling session after session (no
shyness), and the player 30 m downhill on the far side looking up past them at the moon. The log line
`wolves shot: game clock ...` gives the time, the moon and the camera. `lyud.Wolves.EndShot` ends it.

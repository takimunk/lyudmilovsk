# Cats and dogs

The town's cats and dogs: about 44 cats round the houses (a third of them round the Academgorodok) and 19 dogs (four
packs with their dens, yard dogs, the dog by the club's door). They have needs, a day, homes and ranges, they meet each
other and the birds, and they mind the player. The hero can make friends with them: a hand to sniff, stroking, treats,
a dog that walks along, a cat on the lap ("Friends" below).

## Files

| What | Where |
|---|---|
| Simulation, plain C++ (no Unreal types) | `Source/Lyudmilovsk/Private/Animals/AnimalSim.h/.cpp` |
| Game side: subsystem, drawing, API | `Public/Animals/AnimalLife.h`, `Private/Animals/AnimalLife.cpp` |
| A body up close (furred mesh, clips by activity) | `Public/Animals/AnimalActor.h`, `AnimalAnimInstance.h` |
| Where they can walk and what they go to | `tools/animal_map.py` -> `Content/AnimalsData/animal_world.bin`, `animal_places.json` |
| Run it outside the engine, tests, maps | `tools/animalsim/run.sh test|day|trace`, `tools/animalsim/render_animals.py` |
| Models: anatomy, coats, gaits, the build | `blender/animals/anatomy.py`, `coats.py`, `gaits.py`, `build_animal.py` |
| Import to Unreal | `unreal/scripts/import_animals.sh` (`import_animals.py`) -> `/Game/Animals/<Breed>`, `Content/AnimalsData/animal_bodies.json` |
| Offscreen checks | `unreal/scripts/make_animals_test_level.py`, `test_animals.sh` (`test_animals.py`) |
| Birds fleeing them | `Private/Birds/BirdSim.cpp` `PerceiveBeasts`, `UBirdLifeSubsystem::SetBeasts` |
| Maru: her collar, her name, E | `blender/animals/collar.py`, `Public/Animals/AnimalCollar.h`, `AnimalNameTags.h` |
| With people: household dogs and cats, the lady's round, hedgehogs; yard cats and the townsfolk | `Private/Animals/AnimalPetsSim.cpp`, `Public/Animals/LyudPets.h`, `tools/town/town_pets.py` -> `Content/AnimalsData/pets.json`, `blender/animals/hedgehog.py` |

Rebuild the walk map whenever `tools/world_map.py`, the terrain or the Academgorodok's layout changes:
`python3 tools/animal_map.py`.

## How it works

**Where they live.** `animal_map.py` rasterises the lived-in part of the map (the town, the Academgorodok, the valley,
its beach and promenade, the spur in front of the club) onto a 2 m grid: blocked (houses, water, ground steeper than
39 degrees), grass, paved (streets, the square, paths), yards round the houses, sand, forest floor, and a cover bit (the
bases of walls). It writes ~1300 places: a doorstep at every house and stair, cellar windows of the blocks, the
Gastronom's yard door and bins, feeders (a lady who feeds the cats morning and evening), heating hatches, benches,
sunny south walls, dog dens on empty lots and copse edges, the beach, the club's door, the stations, and refuges: trees
a cat can go up (in the game the town's real trees near where cats live replace the guessed ones). The spur is an
island for animals (its sides are too steep): the club's dog lives there.

**Who they are.** Cats get a home (a doorstep, a cellar, a feeder), a range (females ~45 m, toms ~90 m), a coat (tabby,
ginger, black, black and white, blue-grey, tortoiseshell for females only, white with tabby) and a temper (bold,
friendly to people, sociable, a hunter, playful, lively); two mothers have two half-grown kittens each that keep near
them. Dogs live in packs (the Gastronom's yard, the town square with a pup, the beach and promenade, the town's north
edge) with a den and a leader, or alone (the club's dog, the friendliest of all, the lower station's, two yard dogs).
Neighbours know each other: packmates and kittens fully, cats and dogs of the same yards well enough to leave each other
alone, strangers not at all; meeting peacefully slowly makes them acquainted.

**Needs and the day.** Hunger (a cat ~9 h to hungry, a dog ~11 h), tiredness (cats sleep in naps, ~14 h a day with
resting; dogs ~12 h, most of it at night), play (kittens and pups a lot), company (dogs miss their pack), novelty (they
roam, sniff, look at things). Cats are out at dawn and dusk and about at night; dogs in the mornings and evenings.
Every few seconds (more often near the camera) an animal weighs its options: sleep (where it sleeps: cellar, hatch,
doorstep, a sunny wall by day; the pack at its den or on a warm hatch at night), eat (the feeders at 8:00 and 18:30,
the shop's scraps at 9:30, 14:00 and 20:00, bins now and then, the beach; cats come to wait before the bowl is filled;
at a bowl or the scraps it walks right up, its head's reach off, on the side it comes from, and turns to face it: `EatStand`),
bask, roam, visit a friend, play, hunt (cats), rest. Pack dogs follow their leader's errand. Paths: A* on an 8 m grid
(cats prefer yards and the bases of walls, dogs streets and paths), pulled straight, steered round obstacles on the 2 m
grid, with local avoidance of each other and the player's feet. Nothing stops dead: a flight, a chase or a game runs
out to its path's end and pulls up past it (18 m/s2 over 3 m/s, then 12 for a cat, 9 for a dog), a call (E) brakes the
dog as it turns, and the friends', the hero's dog's and the town cats' stops (`Stay`) glide a step or two on along
the heading.

**Meeting each other.** Packmates greet (nose to nose) and play: a play bow, then they chase each other round, the
chaser and the chased swapping. Strangers stare; close up the one less sure of itself (bolder, nearer its home) gives
way, or there's a hiss (cats) or a bark and a growl (dogs). A dog that doesn't know a cat may go for it: the cat runs
for the nearest tree away from the dog (or a cellar window: it runs on from the window's place, 1.4 m out, into the
window in the wall and is hidden there, `FAnimal::Cellar`, till it comes out at the place) and climbs it (a leap onto the trunk first, facing it: it
stopped up to 0.8 m short and went up into the air beside the tree); the dog barks under the tree and leaves; the
cat comes down when the dog is gone and washes. With no tree near, a bold cat stands its ground side on, back arched,
and hisses: a bold dog barks back from a distance, the rest give way. Nobody gets hurt.

**Birds.** Cats stalk birds on the ground (low and slow, freezing when watched), crouch with the rear wiggling, and
pounce; the bird always gets away, and the cat washes as if it didn't care. Dogs run at flocks of pigeons, gulls on the
beach, rooks on a field, to see them go up. Bird life sees them as it sees the player, by how they move: a running dog
puts birds up from 5-10 m, a walking cat from 3-4 m, a stalking cat only at about a metre; birds up a tree or on a roof
hardly mind a dog but tits, blackbirds and robins scold a cat they can see.

**The player.** Each animal sees (a field of view, a line of sight up close, a glance round now and then) and hears the
player (a runner from 22 m, a walker from 8 m), notices them, looks at them, and keeps out of reach by how they move: a
runner coming at a shy cat makes it run from ~10 m, a calm walker from 2-3 m, someone crouching hardly at all. Standing
still near them they get used to the player; the friendly and curious ones come up slowly: a cat that trusts them rubs
round their legs and purrs, others sit near and meow; a hungry dog sits and begs, whining; others sniff and wag. Unfriendly
bold dogs bark at a stranger by their den or at night. Trust grows while the player is calm near an animal and falls
when they frighten it; it is kept with the save.

## Looks

**Since 2026-10-25 the bodies are generated** (Dima's ask): hi3d multi-view pictures and v3.0 models, the requests and
outputs pinned in `blender/animals/gen/<Breed>/gen.json` and `model.json` (the raw 2M-triangle `model.glb` stays local).
`build_animal.py <Breed> --gen` cleans the model (welds, cuts fins, fills holes), turns and scales it into the breed's
frame and fits the breed's skeleton onto it (`gen_fit.py`: the paws, the leg columns, the nose, the tail along its own
centre line), decimates it to 14k (LODs 12k with shells, 1.8k, 0.7k from a 400k copy), bakes that copy's detail into a
normal map, keeps the generated texture as the first coat and paints the others carrying its fine detail, and grows 6
fur shells from the 1.8k copy. The clips, the simulation and the sculpted fallback (without `--gen`) are unchanged.

**The dogs' heads (2026-10-29, Dima: the muzzle bent out of shape when the head turned).** `fit()` set the head bones by
the back's height, and the generated dogs hold their heads ~10 cm lower than the templates: the jaw pivot and the lip
line sat in the skull, so the jaw dragged the whole face. `gen/<Breed>/head.json` holds the real lip line (corner,
front), read by hand off a side close-up; `gen_fit.fit_head` moves the head bones onto it and the nose tip, and the lip
line is the mouth's (the lips' split, the cut). The skull is rigid (head and jaw take a vertex wholly where they hold most
of it), the lips are cut apart and shut at rest, the mouth parts (dark inside, teeth, tongue) are tucked under the skin,
and no fur shells grow in front of the eyes (the coarse copy's plates stood off the snout). The raw models of Laika,
Shepherd and Mutt are lost (the hi3d links expired): `unreal/scripts/export_animal_source.py` exports the body, first coat
and normal map back out of Unreal into `gen/<Breed>/ue/` (local), and `--gen` builds from that when `model.glb` is
missing (the normal map is reused, not baked). `ANIMTEST_PART=dogfaces` shoots each dog's head standing and barking.


Bodies are sculpted from signed-distance primitives over each breed's skeleton (a lofted trunk, a thigh mass, the
shank, paws with four toes; the cat's round head with whisker pads; a dog's head as a lofted wedge; eyes in sockets,
ears with a hollow, a mouth slit so the jaw can open), meshed with OpenVDB and decimated to four LODs sharing one UV
layout. Coats are painted in 3-d per texel (tabby stripes round the body, bars on the legs, rings on the tail, agouti
ticking, white spotting from the belly up, a laika's pale mask and saddle, a shepherd's black saddle). Fur is shells:
12-15 copies of the body pushed out along the normals and combed back and down, each shell's height in the vertex
colour; `M_AnimalFur` shows a texel of the tiling strand map where its strand reaches the shell (two-sided, masked,
roots darker). LODs: shells (12-15) up close, half as many, 3, none.

Clips (in place, 30 fps, every loop seamless; locomotion clips are one stride, played at speed / their stride speed, the speed being the ground the body really covers through its springs, a turn on the spot counted as steps; below 3-6 cm/s it stands; a jump of over 40 degrees in its life's yaw while it all but stands, as `Arrive` lays it down facing out from its wall, is turned on the spot in about 0.3 s instead of the near spring's 0.05 s): Idle, Walk, Trot, Run
(a rotary gallop for dogs, a half-bound for cats), Watch, Sniff, Eat, Sit, Rest (a cat's loaf, a dog's sphinx), Sleep
(curled on the side, nose to tail), Groom (a cat washing, a dog scratching), and for cats Stalk, Crouch, Pounce, Hiss,
Climb, Perch, Rub, RubStand, Petted, SniffHand; for dogs Bark, PlayBow, Play, Beg, SniffHand, Petted and Maru's moments'
Wiggle, SitWag, Nestle, ChinRest; the transitions SitDown, StandUp,
LieDown, GetUp (below, "Clips 2026-12-22" and "Pets 2026-12-22"). On top, `UAnimalAnimInstance` turns the head to what the animal
looks at, opens the jaw (bark, meow, hiss, panting dogs), lays the ears back in fear and wags the tail (a dog's by how
friendly and excited it is, a cat's lashing when worked up).

## Clips 2026-12-22

Measured with `tools/animalsim/clip_check.py` (pure numpy forward kinematics of every clip of every breed; `--check`
fails on a regression, `--gaits=<dir>` measures another gaits.py) and looked at in contact sheets
(`tools/animalsim/clip_sheet.py` over a body saved by `build_animal.py ... --blend=<file>`, Workbench, 10 cm grid; before
/ after in `renders/animals-1222/clips/`).

What was wrong (before): a planted paw travelled stride/2 back under the body whatever the duty, so it slid at
19% of the speed in the walk and trot and 67% in the gallop (cat stalk 40%); loops were baked without their closing
frame and periods were not whole frames, so the engine (which wraps at (frames - 1) / 30) popped every cycle: 2-7 cm in
the walks, 7-20 cm in the gallops, 1-23 cm in Idle, Crouch, PlayBow, Beg (rhythms that did not fit the clip), and ran
the gaits 4-8% fast; the toes were set flatter than modelled, so a big dog's paws floated 1-3 cm in every standing clip;
the sleeping paws were 1-5 cm in the ground; the back never flexed in the walk or trot (0 deg), the head was rigid
(0.6 deg); a dog's scratching leg stuck straight up (stifle bent backwards ~85 deg), Beg held the paw out stiff, Sniff
buckled the forelegs.

Now (gaits.py): a paw down for duty x period travels stride x duty, rolls over its toes (heel first up), leaves and
meets the ground at the ground's speed (Hermite swing with a reach and a pull back): slide 0 (< 0.1%). Periods are
whole frames and `Library.sample` bakes the closing frame; every rhythm inside a loop fits it a whole number of times:
seams 0.00 cm. The body bobs and pitches by the load on the fore and hind legs (vaulting in the walk, sinking into the
trot and the gallop), rolls and sways to the loaded side, the back bends sideways by where the feet are (3 deg in the
walk) and, galloping, flexes and stretches (cat 20 deg, dogs 12 deg); the neck nods with the fore feet, the head keeps
the eyes level; ears and the tail (a new up-and-down wave, `tail_vwave`) follow late. Every gait starts with LH landing
(trot LH+RF), so the engine's phase hand-over between gaits keeps the feet in step. Idle 6 s (three breaths in the ribs, the weight round the four planted feet, a look round, ear flicks), Sit, Rest,
Sleep and Watch breathe.
New one-shots **SitDown, StandUp, LieDown, GetUp** (Idle's first frame to Sit's / Rest's and back; the paws IK'd onto the
ground, stepping), played by `AAnimalActor` (`TransitionFor`, the pending loop handed over in `Tick`) between a standing
clip and Sit/Beg/Groom or Rest/Sleep; into a walk it still cross-fades. Only a body seen in the last 0.25 s plays
one (a body made sitting, lying or asleep snaps to its loop: it stood up and sank as it came into view), and from or
into a pose the transitions do not start or end on (curled asleep, begging, grooming) the activity's own fade is kept
(0.7 s for sleep: LieDown snapped into the curled ring in 0.25 s, waking snapped back in 0.2). A dog no longer
gets Crouch, Pounce, Hiss (never played: PlayBow, Play, Bark stand in).

Rebuild and import every breed for them (`--gen` on the Mac; `import_animals.sh` also refreshes `animal_bodies.json`'s
speeds, which changed by up to 5%). Weak still: the transitions blend body poses linearly (a hind paw shuffles up to ~0.5 m
forward sitting, as the Sit pose wants it); no blink (no eyelid bones: since 2026-12-23 there are, "Lids and
transitions"); the procedural cloud body hides the neck's
motion, so the gen bodies want a look in the game.

### Round 2 (the same day, from the gen bodies' sheets)

Before / after on the cloud body in `renders/animals-1222/clips/r2_*.jpg`. What the hi3d sheets showed and what changed
(gaits.py; speeds below are the cloud bodies', the gen bodies' are ~1.2x):

- **Strides** were a rocking horse (a planted paw swept +-34-39 deg under the body, the fore paws far out while the hind
  were far back). Now by the leg: walk 1.45x the withers, trot 1.55x with duty
  0.45 at 0.53 s, gallop 2.8x with duty 0.3 and the fore pair later (the gathered flight 0.18 of a cycle, the extended
  one gone); cat trot 2.1x, run duty 0.32. Speeds (m/s, walk / trot / run): dogs -21 / -33 / -30% (Laika 0.82 / 1.42 /
  3.45, Shepherd 0.90 / 1.56 / 3.80, Mutt 0.43 / 0.75 / 1.82, Maru 0.79 / 1.36 / 3.30), cat 0.48 / 1.31 / 3.40. The
  shorter runs would have put the smallest fleeing kittens and pups past the old 2.7 play-rate cap (feet sliding up to
  ~10%): `AAnimalActor::SetBreed` now derives the cap once per breed from its Run speed and the fastest young flight its
  life drives (`MaxGaitRate`, 2.7-6).
  Slide stays 0. The fore leg's IK eases the last 3% of its reach (soft IK: the elbow snapped open in a frame as the paw
  reached for the ground), the paw comes down softly and lands on the pastern the stance takes (it snapped over at the
  touch-down), the swing's fold unfolds smoothly.
- **Eat / Sniff**: the muzzle (the lower of the nose and the chin) is solved onto the ground (eat 5.5%, sniff 6% of the
  withers over it), the head 74 / 64 deg down, the neck at most 72 deg down; when the neck is too short (Laika, Maru,
  the cat) the chest goes down over bent, slightly splayed forelegs and the back slopes. Was 25-37 cm up.
- **Beg**: the upper arm forward and down, the elbow folded (forearm up), the wrist curling the pastern right down and
  the toes under, pawing with the paw a beat behind.
- **Tails** stop at the ground (`Rig.solve`, `tail_floor`, off up a tree): sitting ones went 6-11 cm into it, a cat's
  Crouch and Stalk 10 cm, curling forward between the legs. A sitting dog's tail lies out behind and to one side; the
  crouching cat's straight out low.
- **Sleep**: curled nose to tail: on the belly, the back bent round (1.5 rad, cat 1.7), the neck and head turned back
  along the flank (1.3 + 0.8 rad) and laid down on the hind legs (the neck lowered till the skull is at 0.8 of the hip's
  height), the forelegs tucked by the chest's own heading, the tail wrapped round to the nose. (A roll of the hips,
  turned round the ring, tipped the chest onto its shoulders and folded the elbows shut: it lies flat.)
- **Sit and the transitions**: the sit's thigh goes forward and down (30 deg; cat 12), so the hock rests under the haunch
  instead of 19 cm in front of it, and the body settles back over the hind paws. In SitDown / LieDown / GetUp / StandUp every paw steps (lifts first, comes down from
  above; over a third of the withers in two steps), the fore paws step early enough that no leg is stretched past its
  reach: slide 0 (was up to 11-39 cm/s; a hind paw 0.5 m).
- clip_check: the slide is measured per end of the toes (the lowest of the two jumped a toe's length when the paw lay
  flat), the joints' bend about their own girdle's side axis (the root's misread a leg folded on a curled body).

Weak still: Groom, Play, PlayBow, Bark untouched; the curled Sleep wants a look on the gen bodies (the neck turned
1.3 rad and the ring may pinch the fur shells); the transitions still blend the body linearly.

## Pets 2026-12-22 (cats, Maru, the hedgehog, the body's placing)

Before / after on the cloud (procedural) bodies in `renders/animals-1222/pets/` (`cat_*_before_after.jpg`,
`cat_new_clips.jpg`, `maru_moments_before_after.jpg`, `hedgehog_before_after.jpg`). `clip_check.py --check` passes for
every breed (slide 0 in the gaits, no seams, nothing in the ground).

**Cat clips** (`gaits.py`, cat branch):
- Walk: a cat's, not a small dog's: the head carried low about level with the back, the shoulder blades swinging over it
  (`gait(scap=0.6)`), direct register (`register=True`: the hind paw lands in its fore paw's print, the hind stance moved
  by the 1-2 cm it missed), the tail low in a gentle curve with the tip curled up and flicking (`tail_tip`). It was held
  up in a hook over the back. Trot: the same carriage, the tail level. Stalk: lower (0.4 of the withers), the shoulder
  blades high, the head pushed out low and held still, in the fore paws' prints; the freeze is the engine's (a stalk held
  up plays Crouch).
- Crouch: the hind paws tread in turn under a swaying, twisting rear (was a sway with the feet still). Pounce: its life
  carries the body along an arc 0.35 m high, so the clip only drives off the hind legs, reaches out with both forelegs
  aimed from the shoulder, trails the hind legs and lands forepaws first, low (the hind feet slid back 12 cm on the
  ground and the body rose on top of the life's arc, landing tall).
- Hiss: the Halloween arch: up on straight legs, the feet drawn in, the back an even bow, the coat and the tail
  fluffed, the tail in an inverted U, broadside with the head turned low to the threat (on its right), two hisses a
  2 s loop (it hunched like a hare with the chest sunk between the shoulders).
- Groom (4.8 s): five licks down the raised paw, then three wipes from behind the ear over the eye to the nose, the
  head turned and tipped into the paw, the ear flattened as it passes.
- Climb: a bound against the bark (the fore pair reaching up together, the hind pair driving), the back gathering and
  stretching. Rest and Perch: a loaf (`leg_points` mode `loaf`: the forearms under the chest, the paws folded back),
  not a dog's sphinx with the paws out in front.
- New: **RubStand** (rubbing the legs on the spot: the feet planted, the body sliding along them leaning in, the cheek
  rolled, the tail up hooked and quivering; the engine had played the walk on the spot, skating), **Petted** (sitting,
  the head pushed up into the hand, the forepaws kneading), **SniffHand** (the weight forward, the neck out, quick
  sniffs; cats and dogs).

**Maru's moments** (every dog bakes them; `AAnimalLifeRenderer::Drive` picks them by `FAnimal::Moment`
through `AAnimalActor::SetMomentClip`): Welcome greeting him was Sniff, now **Wiggle** (the whole-body wag: the hips
swinging with the tail, a C each way, the head low the other way, the forepaws prancing); Give **SitWag** (sitting
looking up, the head tilted, the tail sweeping the ground, a forepaw lifted now and then); Comfort sitting **Nestle**
(leaning into him on her right, the head turned up and resting) and lying **ChinRest**; Shelter and the long WaitLate
**ChinRest** (the chin on her forepaws: `nose_to` solves the muzzle onto them). With a resting head the look overlay
takes only 0.3 of its weight (it lifted the chin off the paws). A dog's **Petted** (sitting, the head up and rolled into
the hand, the tail sweeping) and SniffHand replace Sit and Sniff for the friends' acts (`ClipFor` already looked for them).

**Placing (`AAnimalActor`)**, all under `lyud.Anim.Smooth` (0 keeps the old path):
- the optional clips (the transitions, SniffHand, Petted, RubStand, Wiggle, SitWag, Nestle, ChinRest) are looked up once
  per breed (`OptionalMask`, a package check), so a body imported before them keeps the old ones;
- turning on the spot: standing or watching with the yaw spring over 60 deg/s (off under 25) plays the walk at the turn's
  pace (0.5-1.4) instead of Idle skating round its middle;
- stairs: standing still, a jump of over 3 cm in the probed ground is taken only after it has held 0.15 s (a body on a
  step's edge flipped between the two steps every frame); moving, climbing, leaping, on the lap: at once as before;
- the head: an animal at ease (standing, sitting, lying awake, watching) within 4.5 m of the hero, not afraid and not
  looking at anything of its own, glances at him four seconds in nine, out of step between animals (`Drive`, no cost but
  a distance). Body pitch on slopes was already there (the walk grid's slope).

**The hedgehog** (`hedgehog.py`): the legs are short and dark and half hidden under a skirt of coarse hair (they were pale
stilts), the face a brown mask drawn out into a long pointed snout, the ears small, the body lower, finer and thicker
spines with a visor over the brow (3857 triangles, UV check clean). It stays two static meshes: a rig would cost a
skeletal mesh per hedgehog for legs nobody sees; instead `ULyudPets::TickHedgehogs` adds a patter (the body bobbing
3.5 mm four times a waddle, the nose dipping with it) and, stopped to sniff, the nose down working at the ground.

**On the Mac**: `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen` for Cat, Maru, Laika, Mutt,
Shepherd (Cat and Maru: `export_animal_source.py` first if their raw models are gone), `collar.py -- Maru`, then
`unreal/scripts/import_animals.sh Cat Maru Laika Mutt Shepherd`; `Blender -b -P blender/animals/hedgehog.py` and
`PROPS=hedgehog,hedgehog_ball unreal/scripts/import_props.sh`; build the editor (AnimalActor, AnimalLife, LyudPets:
written in the cloud, not compiled). Look at: a yard cat walking and stalking a sparrow (head low, tail low, the
crouch's treading, the pounce), a cat hissing at a dog, washing after it, rubbing the hero's legs standing still, stroked;
Maru running up at dusk (Wiggle), the gift (SitWag), sitting by him on a bench in a storm (Nestle, then ChinRest), under
the porch in rain; an animal turning on the spot; one standing on stairs; the hedgehog at dusk in July
(`lyud.Pets.Hedgehogs`).

Weak still: judged on the procedural bodies (the gen Cat and Maru want a look); Nestle leans right (Comfort
puts her on his left, so he is on her right); the Climb clip cannot know the trunk's radius (the life holds the feet 0.22 m from its middle).

## Bodies 2026-12-22 (generated dogs)

Before/after pages: `renders/animals-1222/<Breed>_r2_before_after.jpg` (round 1 left, round 2 right).

- **The skin web behind the hind legs / under the tail.** Four causes, four fixes in `build_animal.py` / `gen_fit.py`:
  - the hip was fitted ~3 cm under the croup (every joint height scaled by the body's): `fit()` now refits it on the
    section through the thighs, `hip_depth` (0.40) of the way down from the top (Mutt 0.317 -> 0.273 m);
  - the hi3d tail hangs fused to the backs of the thighs: `GF.detach_tail` (dogs, `tail_cut` default on) cuts the faces
    joining the free tail to anything else (`GF.tail_classes`: tail = within the tail's radius of its own centre line,
    free = past the root) and zips the narrow slits shut without new vertices; a cap triangle longer than 3x the
    slit's edges is left out (a zip from the left thigh to the right one was a web of its own), so a wide gap stays
    open behind the tail;
  - weights: distances unclamped (the generated skin lies inside several primitives), the deepest wins with a short
    falloff, then blended along the mesh's own edges (`mesh_diffuse`, heat diffusion ~7 % of the chest height wide: no
    leak across a gap), the tail's bones only on the tail's skin and nothing else on the free tail (`tail_only`), and
    a leg's bones only on its own side (`one_side`: the diffusion had carried the left thigh onto the right one where the
    skin joins them behind);
  - measured on the bare skin (`--no-shells`, edge stretch p99.5 over the hind leg/belly, Trot/Run): Mutt 14.3/16.8 ->
    3.3/3.2; tail/rump 5.3/5.0 -> 3.7/3.9.
- **The jagged white frill under the chin** was bare chin skin showing through a jagged hole in the shells (they were
  deleted 8 cm under the lips). The shells are now cut only above the lip line in front of the eyes, and the chin keeps
  short fur (`fur["chin"]`, tapering along `face_fade`: 0.06).
- **Opening the mouth stretched the nose**: the nose (the muzzle's front, above the slit) is on the skull now.
- Triangles: the chin's shells cost ~150; the generated dogs' LOD0 body is 13700 (was 14000), so LOD0 with shells is
  under the round-1 count (Mutt 23483 -> 23391, Shepherd 24202 -> ~24050).

Rebuild: `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen --previews --sheet` for Mutt, Shepherd,
Laika, then `unreal/scripts/import_animals.sh Laika Shepherd Mutt`.

## Lids and transitions 2026-12-23

Pictures: `renders/animals-1223/` (`<Breed>_transitions_before_after.jpg`, `Cat_lids.jpg`).

**Eyelids.** `anatomy.bones` ends with four bones: `lid_l`, `lid_r` on the head and `lid2_l`, `lid2_r` on them, all with
their heads at the eyeball's middle (`anatomy.lid_eyes`: the template's eye, or a generated head's `eyes_at`; a hand
read `"eyes": [[x, y, z, r, nx, ny, nz], ...]` in `gen/<Breed>/head.json` wins over the texture's guess,
`anatomy.gen_eyes_from_head`). Each turns half the closing about the eye's own level side axis (`anatomy.lid_axis`: an
eye looking 14-22 deg outward closes along its own opening), so lid2 carries the whole turn.
- `build_animal.measure_lids` (on LOD0, before the weights) fans rays out from the eyeball's middle about that axis at
  21 latitudes across the eye: the first skin outside the eyeball's own radius above and below is the rim. The closing
  turn `lid_close` is the opening in the middle of the eye + 6 deg (at most 130); `lid_push` (at most 1.5) is how much
  the lid bones grow by shut so the lid's edge clears an eyeball set proud of the skin.
- `lid_weights` gives every vertex the share rho of the turn it takes: 1 from the upper rim up over the lid's edge
  (0.3 of the turn), then less and less up the brow (that skin stretches down after the lid), fading past 1.7-2.5 eye
  radii; across the eye each latitude only as far as its own opening needs (the gap between its rims + 10 deg: it
  closes in a lens, the corners hardly moving), to nothing 25 deg past the corners (a whole turn there tore the
  skin). rho <= 0.5 is lid's weight x 2, above it lid2 takes the rest: no vertex blends between turns more than half
  the closing apart (one bone's 87 deg blend cut the chord and pulled the half-weighted brow into the eyeball). Taken from the head's weight only; the fur shells copy their vertex's weights.
- Rig json `"lids": {"close_deg", "push", "out_deg": [l, r]}` -> `import_animals.py` -> animal_bodies.json `"lids"`.
  None when no lid was found: the cloud's procedural dogs (their eyeball sits proud of the face like a marble, no
  skin round it to bring down) and painted eyes (Maru: the eye is the skin itself). The Cat's procedural body (LOD0):
  opening 81 deg, close 87, push 1.27.
- The clips key them (`gaits.py` pose `"lid"`, 0 open .. 1 shut; `Rig.solve` turns both bones, `make_actions` scales
  them uniformly by `lid_scale`): Sleep 1, Rest / Perch 0.15, ChinRest 0.4 (lifting with the sigh), Nestle 0.45, the
  cat's and the dog's Petted 0.5 breathing with the stroke; LieDown / GetUp blend into and out of Rest's.
- The engine (`UAnimalAnimInstance`, `FAnimalAnimProxy::Evaluate`): in the local pose, before the head's look, each
  eye's two lid bones get only what the clip lacks of `Over.Lid` (the clip's own closing read off lid's turn from its
  reference, `AngularDistance`), turned about the eye's side axis in the head's frame and scaled by the push. Nothing
  without the bones (a body imported before them) or without `"lids"`. No allocation, a few multiplies per eye.
- `AAnimalActor::TickLids` sets `Over.Lid` every tick: the rest closing by what it does (asleep or on the lap 1,
  petted 0.55, lying in the sun 0.6 / sitting in it 0.45: `SetBasking`, its life's goal Bask from
  `AAnimalLifeRenderer::Drive`; lying 0.12; afraid wide open), eased (closing slowly, opening quicker), and blinks
  over it: every 2-6 s a quick one (0.15-0.22 s, one in six doubled), drowsy a slow one (0.45-0.75 s) more often than
  not, a cat at ease looking at someone the slow blink of trust (0.9-1.3 s, a third of its blinks). Down in a third of
  the blink, held, up slower.

**Transitions** (`gaits.py statics`). They blended the body linearly between Idle's and Sit's / Rest's first frames.
Now `body_arc` puts the hips (the pelvis joint) and the withers (neck_01) each on a curve of its own between the two
poses' heights, solving the body's height and pitch for them (two Newton steps on `Rig.solve`), keeps the head's line
through the change of pitch (0.7 of it counter-turned in the neck and head) and adds a lead or lag of the head;
`ease_back` ends a curve with a slight overshoot (3.7% x c) and settles, still at both ends.
- SitDown (1.1 s): the haunches go down and back first (the body 3.5% of the withers back), the hind paws shuffling
  under, while the withers stay; then the chest settles onto straightened forelegs, the fore paws stepping back, the
  hips a touch past and back; the head dips forward as the hips go back.
- StandUp (0.85 s): the weight forward and the front pushes up (the fore paws step out first), then the hind legs
  extend and the hips rise past and settle; the head forward and down with the push.
- LieDown: a dog (1.7 s) goes down front first, the fore paws walking out, the chest onto the elbows (a bow), then the
  hips and the hind legs; a cat (1.3 s) sinks as a loaf, the hips a beat first. It no longer goes through the sit.
  The fore legs' IK pole is tipped toward the ground under a chest pitched onto them (`ik_morph(elbow_down=)`: the
  chest's own back pointed up and folded the elbows the wrong way, 70-90 deg).
- GetUp: a dog's forelegs push the chest up first, the hind legs follow; a cat rises from its loaf more evenly.
- clip_check: the planted paws' slide 0.0 cm/s mean, 98th percentile 0.0 (Maru's SitDown 0.3; the Mutt's were 2-4
  before), no joint past its allowance, nothing in the ground, for Cat, Laika, Mutt, Shepherd, Maru; `--check`: 0 clips
  over the limits.

Weak still: the lid weights were tuned on the Cat's procedural body only (the Mac builds the generated ones: look at
`previews/lids_half.png`, `lids_shut.png` per breed); the shut lid is a soft bulge over the eyeball, not a crease; no
lower lid; the procedural dogs have none.

## LOD and cost

Animals within 50 m of the camera think every 0.15 s and see with line-of-sight traces, within 160 m every 0.5 s, within
450 m every 2 s moving in 0.25 s steps, beyond that every 5 s in 1 s steps. Near ones stand on the ground read by a line
trace (`FWorld::Probe`) from 0.35 m over the ground they last stood on (a step up a frame: stairs, kerbs; not a bench or
a table over them), from 1.2 m over the walk grid when that finds nothing. Outside the engine a day of the 63 animals
costs 0.008 ms a step. Drawn: the nearest 20 (lyud.Animals.Bodies) within 110 m (cats) or 176 m (dogs) as AAnimalActor
bodies from a reused pool; shadows only within 50 m; no instanced far animals (they're a few pixels).

Measured 2026-10-25 offscreen at 1600x900 Epic on the Academgorodok's square at 15:40 (20 bodies drawn, 10 animals in the
near tier), one process, 12 s each: frame 23.99 ms with the animals, 23.75 ms without (lyud.Animals 0), game thread 6.32 vs
6.25 ms. The benchmark route (tools/bench.sh 3, passes on/off, a busy Mac): 51.57 vs 51.21 ms, within the noise.

## API

`UAnimalLifeSubsystem::Get(World)`: `GetAnimal(Id, Info)` (breed, coat, place, what it does and why, needs, fear, trust,
bond, name, its body actor), `FindAnimalsNear`, `Scare`, `SpawnAnimal(Breed, Coat, Location)` (tests, any level),
`SetAnimalName`, `Report`, `Describe`; `OnAnimalEvent(AnimalId, Event)` with Notice, Watch, Approach, Flee, Bark, Growl,
Whine, Meow, Purr, Hiss, Pounce, ChaseStart, Climb, Greet, PlayStart (the sounds are not made yet: every event is there
for them).

## Console

`lyud.Animals 0|1` (off removes them at once; for A/B in one benchmark process), `lyud.Animals.Population`,
`lyud.Animals.AnyMap 1`, `lyud.Animals.Bodies`, `lyud.Animals.DrawDistance`, `lyud.Animals.IgnorePlayer 1`,
`lyud.Animals.Birds 0|1`, `lyud.Animals.Report [id]`, `lyud.Animals.SpawnNear <Breed> [coat] [x y z]`,
`lyud.Animals.DumpDay [hour hours csv]`, `lyud.Animals.Scare [m]`; `Animal.Spawn <Breed> [coat] [activity] [x y z [yaw]]`
(a body alone, for looking at the models).

## Maru, the club's dog

Dima's own dog (2026-10-26; his sheet and the photo of her collar in `blender/animals/gen/Maru/ref/`). She is the
club's dog on the spur (dog breed 3, `Maru`, female, the friendliest of all): a slim cream laika mix with folded ear
tips and a plume tail curled over her back. Her body is a hi3d model (`gen/Maru/gen.json`: the views were drawn by hi3d
from a description of the sheet, since the sheet itself can't be uploaded) on the laika's skeleton, scaled
(`anatomy.py` `_derive("Laika", "Maru", ...)`), with all the dog clips; one coat, the generated one (`cream`).
Her eyes: a generated head's eyes are not where the template's guess puts them (Maru's were 4 cm further back and 3 cm
lower), so `gen_fit.find_eyes` finds them in the generated texture (the dark irises on the face, each side on its
own); the fur is bare there, the coarse shells over them are cut away, and glossy eyeballs (hazel `EYES["Maru"]`)
sit in them, their fronts a little proud of the skin. Every `--gen` breed gets this when its eyes can be found.

**Her collar** (`collar.py`, run after `build_animal.py Maru --gen`): a 4 mm braided cord, dark red and black, laid
round her neck along the skin measured by rays (pressed 1.2 cm into the fur), drawn together under the throat by a
knot; from the knot a steel split ring, and on it a polished brass bone tag, 32 x 18 mm, with «Мару» engraved
(`label.maru.tag`; the font is Blender's Inter, the letters cut with an exact boolean). Two meshes:
`SM_Maru_Collar` follows the neck bone; `SM_Maru_Tag` is a pendulum (`UAnimalCollarComponent`, created by
`AAnimalActor` for a breed with `collar` in `animal_bodies.json`): gravity and the neck's own movement swing it,
it rests and knocks on her chest (a sphere under the throat), and a knock or a jerk hard enough clinks
(`collar_jingle`, louder for a harder knock, not beyond 15 m). 240 Hz substeps, nothing worked out when she isn't on
screen.

**Her name and E** (`AAnimalNameTags`, spawned with the animal life): every animal with a name (her `NameKey`
`animal.maru.name`, or one the player gives) has it over her head while she's in sight within 35 m, in the people's
label style; within 4.5 m and looked at it offers `ui.animal.call`, and E speaks to her:
`UAnimalLifeSubsystem::Hail` -> `FWorld::Hail`: she stops, turns to the player, barks back gladly (one `BarkHappy`
event: `dog_bark_happy`, two or three barks, the jaw snapping with each), wags, and then usually comes up to them.
Console `lyud.Animals.Hail [id]`.

Build and import: `Blender -b --python blender/animals/build_animal.py -- Maru --gen`, then
`Blender -b --python blender/animals/collar.py -- Maru [--preview]`, then `unreal/scripts/import_animals.sh Maru`
(it imports the collar when `export/Maru/Maru_Collar.glb` is there). Checks: `tools/animalsim/run.sh test` (she
lives by the club's door, turns and barks once when called), `ANIMTEST_PART=maru unreal/scripts/test_animals.sh`.

## Friends

The hero can befriend any of them (the brief: `docs/interactives_backlog.md` item 1). The animals' side is in the pure
simulation, `Private/Animals/AnimalFriendSim.cpp` (`FWorld::OfferHand`, `Stroke`, `OfferFood`, `StartWalk`, `EndWalk`;
`FAnimal::Friend` is what a befriended or befriending animal is doing with the player, `EFriend`). The hero's side is
`UAnimalFriendSubsystem` (`Public/Animals/AnimalFriends.h`): keys, his hand, the treats, the name, quests, the diary.

**The hand.** Crouched (C) within 2.6 m, E holds a hand out low. An animal that trusts him enough comes and puts its
nose to the palm (`SniffHand`, event `HandSniff`); a cat needs trust `0.34 - 0.26 * Friendly`, a dog
`0.16 - 0.17 * Friendly` (Maru comes at once), half that for food; a friend always comes. One that does not come watches
the hand (`HandRefuse`) and trusts a little more for the patience, so calm company and a second try work. A shout or a
rush at one that is not yet a friend ends it and costs trust.

**Stroking.** E again once it has sniffed (it remembers for 45 s; a friend needs no sniff): one stroke is 3.4 s
(`Petted`, `Stroked`). The hero's hand lies on its head and slides back along the neck (`UHeroReachComponent::
SetOverrideHold`, the palm put on the head bone every frame); the animal leans into the hand (`FAnimal::Lean`, a roll
of the body in `AAnimalLifeRenderer::Drive`), a dog's tail goes (`Excite`), a cat purrs every 5 s. The bond grows while
the hand is on it (cat 0.022/s, dog 0.03/s, more for a friendly one). A cat that trusts the hand may roll over, a dog
that is a good friend too (`RollOver`, `Roll`; a stroke then is a belly rub). A cat has had enough after three strokes
(`Enough`: it walks a few steps off and washes, and will not be stroked for a couple of minutes); a dog never has.

**Treats.** F holds out the best thing in the pocket for that animal's kind, on the open palm (the item itself lies on
it), from up to 6 m, crouched or not. The table is `TreatTable` in `AnimalFriends.cpp`: fish for cats (smoked and dried
fish, the diner's and the restaurant's fish, every `fish_<species>` caught on the rod; milk and cheese less), meat for
dogs (sandwich, cheburek, pelmeni, steak, shashlik, burger; cheese and pies less; bread a little). It comes, sniffs,
eats it off the palm (`Eat`, `Ate`: the item leaves the pocket then) or leaves what its kind does not eat (`HandRefuse`:
a dog does not eat chocolate). The treat shows once the hand is there (the hold's 0.97) and stays on the palm until it
is eaten; a hand that ends without that takes it down on `hand_r` and puts it away under 0.4 of the hold. A stroke on a
rolled-over animal lies on the drawn belly (`BodyTopOf`: `spine_02` plus 0.38 of its bind-pose height), easing from the
head as it rolls. A treat grows the bond by up to 0.19 (less on a full stomach). F stays the birds' key
while bird feed is in the hand.

**A friend** is an animal with `Bond >= 0.5` (`FWorld::FriendBond`, `UAnimalLifeSubsystem::IsFriend`; event
`Befriended`, once). Stroking alone takes Maru four or five strokes, a cat two or three meetings; a liked treat is
worth several strokes. The bond, the trust and the name are saved with the animal (`UAnimalLifeSubsystem::Saved`); the
diary's record (when, where, how, counts) is `ULyudAnimalFriends` (saved as "AnimalFriends").

**A friend dog walks along.** E (standing) calls it: it walks at his left heel at his pace (`Follow`, gait by his
speed, up to a run), sits when he stands and lies down on a long stop, and catches up from afar: it rejoins behind him
out of sight when he is suddenly far away (a cable car, a train) or was out of reach for 5 s. One dog at a time. At a
door it may not go through (the walk grid's blocked cells: every building) it sits down at the last walkable spot he
stood on, lies down after a while (`WaitDoor`), and is up at his heel when he comes out. In the water it paddles
beside him with its back at the surface (`Swim`; its feet `FWorld::SwimSink` under, 0.56 of its body's height, so a
small dog or a pup floats higher; afloat once the water is over its back, on its feet again 6 cm shallower, never under
the bottom) up to 30 m from where it went in, then swims back and waits on the shore, whining once. Out of the water a dog shakes itself dry (a 0.8 s roll of the body about its middle, `AAnimalActor::SetWet`, lyud.Anim.Smooth only). When he sits on a bench it sits beside it. A seat that rides or is up off the ground (a train's
car, a boat moving off) and standing more than 1.4 m over the walk grid's ground (a cable car's cabin) count as a door
(`FWorld::PlayerOnGround`): it waits where he got in. Heel and wait go by that held for 0.3 s (`bPlayerGround`: on a
threshold his feet on the walk grid's edge flipped her every frame); a seat that rides sends her at once. A clock jump
(sleep) resettles the strays; `PlaceAtStart` also ends a hop down off the lap still in the air. At half past ten in the evening it goes home by itself
and will not set off again before six. E on it again sends it home (`WalkEnd`).

**A friend cat never follows.** It comes when he sits on a bench within its range (30 m at most), jumps onto his lap
and sleeps there, purring (`Lap`, `LapUp`; on his thighs, 15 cm over the seat's cushion, `AHeroCharacter::GetSeatZ`); F strokes it there; it hops down when he gets up, a 0.45 s leap in an arc
(`FAnimal::HopLeft`, flown in `FriendMove`). One cat at a time; never onto a seat that rides. With him lying in bed
(he still counts as seated, his body hidden) it curls up on the bed's surface beside him, 22 cm in from the edge
(`UAnimalLifeSubsystem` reads `ULyudCityThings::IsLyingOnThing` and the hero's `GetSeatZ`).

**The name.** Maru keeps hers. A nameless friend gets one in the diary: its card's "give a name" link shuts the diary
and opens a small box to type it in (`BeginNaming`, at most 18 letters); the name tag over its head shows it from then
on.

**The diary.** The friends' pages come after the birds' in the Birds section (K): a card each with the portrait
(`/Game/UI/Diary/Friends/T_Friend_<Breed>`, optional: the card is words alone without it), the name, what it is, the
day and place they became friends and how (stroked, or a treat), and the strokes, treats and walks so far.

**Quests and people.** The subsystem sends `animal_sniffed`, `animal_stroked`, `animal_fed`, `animal_friend`,
`animal_walk`, `animal_home`, `animal_lap`, `animal_named` with the target `Maru`, `Cat` or `Dog`, and
`animal_walk_reach <place>` for every map place the hero comes to with the dog at heel. The quest "Maru's walk"
(`maru_walk`) begins when Maru sniffs his hand: stroke her, make friends, call her along to the upper cable car
station, send her home. A resident near the hero and the dog says something about her ("Твоя собака?": town talk event
`dog_walk`, `tools/barks/lines/13_animal_friends.txt`), at most once in a couple of minutes.

**Clips.** The animations thread owns the animals' clips. The friendship acts use what there is (`SniffHand`: Sniff,
`Petted`: Sit, `RollOver`: Rest turned onto its side by the renderer, `Lap`: Sleep, `Swim`: the walk's stride at any
pace, slow treading water when afloat on the spot; `Rub` on the spot plays Rub in place, a held-up `Stalk` the Crouch)
and take a clip of their own name as soon as one exists (`AAnimalActor::ClipFor` looks for SniffHand, Petted, RollOver).

**Console and developer mode.** `lyud.Pets.Do hand|stroke|feed|walk|home [id]`, `lyud.Pets.Befriend [id|maru]`,
`lyud.Pets.Name <id> [name]`, `lyud.Pets.Friends`, `lyud.Pets 0` (the player's side off). F7, group "Friends":
Maru a friend at once, the nearest animal a friend at once, treats in the pocket, Maru's walk on and off; teleports to
Maru and to the club's door.

**Cost.** Nothing is built or allocated per frame: the target is picked by a pass over the 63 animals, the prompt line
is rebuilt only when it changes, the pocket is looked through once a second while an animal is looked at. A step of the
simulation with a friend at heel costs the same as without (0.002 ms per animal in `tools/animalsim`).

## With people

Backlog item 46. Until it the cats and dogs lived on their own and no resident owned one. `tools/town/town_pets.py`
(run by `tools/town/town_life.py` after the other add-ons, idempotent, `--check`) ties them and writes
`Content/AnimalsData/pets.json`; the behaviour is in the pure model (`AnimalPetsSim.cpp`, `FAnimal::Pet`), the game
side is `ULyudPets`.

| What | How |
|---|---|
| **Ten households with a dog** | The owner has two duties, `walk_dog` 7:00 to 7:33 and `walk_dog_late` 19:00 to 19:36 (two activities: a person's duty lasts till the end of the last duty of the same activity, so one id would run the morning into the evening; `"on_time": 1` ends them at the duty's hour however long the way there took). `ULyudPets` reads the owner's activity every tick and calls `FWorld::OwnerWalk(Dog, bOut, Feet, Vel, Hand)`. On the leash (`EPet::Leash`) the dog keeps at the owner's left heel, stops to sniff (the owner's wander pauses are when it gets to), greets another dog that comes within reach (both sniff, tails going, then are led on), sits when the owner stands long. A standing owner keeps the way he last walked (`FLeash::Heading`): the dog stops at
that heel instead of circling him; beside a walking one it keeps his pace (`ULyudPets` eases his velocity over 0.25 s).
`LeashHold` keeps it within `LeashLen` (2.4 m) and, when the straight line to the owner is not walkable (a corner taken), brings it to the nearest point of the owner's trail that sees the owner: the leash is never stretched through a wall. Home again, the dog is `Indoors` (not drawn, not in the hash). |
| **The leash** | One engine cylinder stretched from the owner's `hand_l` to the dog's collar height, no shadow, no collision, out of Lumen, moved only while a dog is out and near. |
| **Fourteen flats with a cat** | Flats with a west window from `city_plan.json` (the window's place 0.14 m out of the wall is the sill). By the clock: `Sill` by day (it sits and watches facing out, turns its head after birds and the hero; lying down it turns along the ledge), `Door` at feeding time (7:30 to 8:15 and 18:00 to 18:45: it waits at the entrance and goes in with whoever comes), else `Indoors`. A sill cat cannot be reached; a door cat can be stroked like any cat. |
| **The lady with the bowls** | Nina Korneeva (`pets.json` `lady`) has duties `feed_cats` 7:54 to 8:21 and `feed_cats_late` 18:24 to 18:51 at `S-CAT-FEEDERS`. With her in the town `FWorld::bFeedByPerson` is set and the feeders no longer fill by themselves at eight: `ULyudPets::TickLady` calls `PutFood` when she stands by one and she calls the cats (`cat_call`). In `tools/animalsim` the old clock still fills them. |
| **Hedgehogs** | Six spots (the yards, the park's orchard corner). Out from April to October, from half an hour before sunset for four and a half hours (`FWorld::HedgehogsOut`, `Month`): they shuffle about their spot, stop and sniff, curl up when the hero or a dog comes within 2.6 m (4.5 m when he runs) and uncurl a while after he has gone. A cat that sees one comes up, sniffs, gets the spines (a `Hiss` event) and trots off. Drawn as two static meshes swapped by state, `SM_Prop_hedgehog` and `SM_Prop_hedgehog_ball` (`blender/animals/hedgehog.py`: about 3 900 and 3 300 triangles, no UV overlap, checked by the script; `unreal/scripts/import_props.sh hedgehog hedgehog_ball`). |
| **Words** | `tools/barks/lines/16_pets.txt`: owners talk to the dog on the walk, about it to the hero, the lady calls the cats, people remark on a sill cat and on a hedgehog (events `pet_talk`, `cat_call`, `cat_sill`, `hedgehog`). The pets' names are `animal.pet.<id>.name` in `Localization/pets/`. |
| **"Можно погладить?"** | A dog on the leash takes the hero's hand only after its owner said yes: the prompt is `ui.pets.ask`, E asks (`ULyudPets::AskToStroke`), the owner answers (`pet_stroke_yes` / `pet_stroke_no`, one owner in four says no that day), a yes is `FWorld::AllowStroke(Dog)` for 40 s and the stroke is item 1's. A household's pet never follows the hero (`StartWalk` refuses). |

Cat friends in the engine (2026-12-12): a resident's cat is the nearest free yard cat within 120 m of the door; the
town's cats live far from most flats (the first run paired none of 12), so when there is none the nearest free grown
cat moves house to a cat's place within 80 m of the door (a doorstep, the bins, a warm hatch, a bench, a sunny wall, a
basement). The log says how many moved and who has no cat's place by the door.

Console: `lyud.Pets.Report`, `lyud.Pets.Walk [n]` (sends an owner out with the dog now), `lyud.Pets.Hedgehogs` (forces
the hedgehogs' month to July; they still wait for dusk).

Not done or not seen yet: the engine side (`LyudPets.cpp`, the prompt in `AnimalFriends.cpp`) was written in the cloud
and has not been compiled or run; the sill's offset and the leash's hand and collar offsets want a look in the level;
pets are added to the model after the strays, so a saved bond with one is not restored; there is one feeder in
`animal_places.json` (the Academgorodok's), the lady has one stop.

## Town cats

A polish round on top of "With people" (2026-11-21): the yard cats (nobody's) have doings with the townsfolk,
`FAnimal::Do` (`ECatDo`) in `AnimalPetsSim.cpp`, driven by `ULyudPets::TickTownCats` four times a second from
`pets.json` (`friends`, `stalls`, `fishmongers`, `shoo`, `shooers`, all written by `tools/town/town_pets.py`).

| What | How |
|---|---|
| **Sees a resident home** | Twelve residents of 55 and over without a pet, one a building, are each liked by the free yard cat nearest their door (`SetFavourite`). When one walks homeward within 60 m of the door, `FavouriteHome(Cat, Feet, Vel, Door)` is called: a cat that is awake, free and within 30 m falls in behind them (`Tail` event, a meow), keeps 2.2 m back at their pace, sits and looks up when they stop. They go in: it walks up to the door, sits there 18 to 38 s meowing now and then (`SeeIn`), and is its own cat again; not twice within two hours. The resident talks to it (`cat_friend`). |
| **The fish stalls** | The market's two fishmongers' places are `FWorld::Stalls`, open while a fishmonger stands there. Every 20 s an open stall with fewer than two cats calls the nearest free, awake, hungry (over 0.35) and bold (over 0.35) cat within 90 m: it walks there, sits on the buyers' side (`front` m from the seller), looks up and meows (`Beg`, `BegStall` event). Every 50 to 120 s the seller throws a scrap (`ThrowScrap`: the cat eats there, is fed, and keeps away for three hours; line `cat_scrap`), or less often shoos it (`cat_shoo`). Seven minutes of nothing and it gives up for an hour; the stall shutting sends it off. |
| **The broom** | The two cleaners and the night watchman at their work (`shooers`, activities `shoo`) call `Shoo(P, 2.2)`: a cat within reach on their side of the wall wakes, trots 14 m off to walkable ground, sits and looks back for five seconds (`Shooed` event). Not a fright: no tree, no hiss, no flight. A cat shooed from a stall keeps off it for ten minutes. |
| **The sill by the weather** | `FWorld::Weather` (rain, air temperature, sun = clear sky by day, set from `ULyudWeatherSubsystem`): a flat's cat is on its sill only in the dry, and under 8 °C only when the sun is on the glass and it is not freezing; otherwise indoors. A warm sunny sill is slept on, a grey day's is watched from. From the sill to the door at feeding time (and back) it goes through the flat: in at the window, out at the door 20 s later. |

A fright, the hero's hand or a dog ends any of these at once (the cat's own reflexes come first). `lyud.Pets.Report`
counts them. Not seen in the engine yet: the stall's `front` (1.9 m) and its yaw (the fishmonger slot's) want a look
at the market.

## Maru's moments

The hero's dog (`FWorld::HeroDog`, set by `ULyudPets` to the dog named `animal.maru.name`) has moments of her own with
him once she is his friend (`FAnimal::Moment`, `EMoment`, in `AnimalPetsSim.cpp`; she is not on a walk with him then):

| Moment | When | What |
|---|---|---|
| Waits up | half an hour after sunset till one in the morning, he is more than 60 m from her door | goes to the door, sits, later lies awake looking the way he went, whines now and then (`WaitLate`); he comes within 25 m: she runs to him barking and greets him (`Welcome`); once an evening |
| A gift | by day, dry, he is within 12 m and not running, bond 0.7 and over, once in 20 hours | trots 7 m off, sniffs about, carries a thing back (`FAnimal::Carry`, drawn in her mouth on the jaw bone: the corvids' stick and cone meshes, the item table's look for the shell, ball and mitten; let go it eases down in 0.35 s and lies a minute) and lays it at his feet (`Gift`, Other = `FWorld::EGift`): a stick in spring, a shell in summer, a cone in autumn, a mitten in winter, an old ball every fifth day |
| Comfort | a thunderstorm with him within 25 m, or he has sat or crouched still for 40 s | comes to his side, sits pressed against him, then lies with her head up (`Comfort`, `Lean` 1) |
| Shelter | rain and he is not near | lies under the porch at her door till it stops or he comes (`Shelter`) |
| Her spot | by day, dry, he is away | `FavouriteSpot`: the warm hatch in winter, a sunny wall in spring and autumn, a bench or lookout in summer; she walks there and lies down |

Each writes a line into the journal (`FWorld::MomentNotes`, keys `journal.maru.*`, each kind once a day). A fright,
his hand held out or a walk begun ends a moment at once. Checked by `ANIM_ONLY=pets tools/animalsim/run.sh test`.
Seen in the engine (2026-12-12): she comes to the hero, sits by him, brings the thing and lays it at his feet. What
she carries is drawn (`AAnimalLifeRenderer::DrawGift`: a stick and a cone as the corvids' item meshes, the shell, ball
and mitten in the item table's own look) but is not yet an item to pick up; thunder is taken from a downpour
(`PrecipRate` over 4). `lyud.Pets.Try gift` makes the next moment a gift (bond to 1, the wait cleared, the hand's
business with her over); `lyud.Pets.Try beg` puts a free cat before the first fish stall; `lyud.Pets.Where <n> [go]`
prints (and goes to) a dog and its owner.

## Checks

- `tools/animalsim/run.sh test`: a dog chases a cat up a tree and barks, the cat comes down later; a bold cat without a
  tree hisses and the dog stops (they never touch); a cat stalks, crouches (turning after the hopping bird) and pounces at a sparrow; a runner frightens
  a cat; a friendly dog comes up to a player standing still and begs; a trusting cat rubs a crouching player's legs;
  two pack dogs play (a bow, roles swapping); the real map: animals on walkable ground, a third of the cats at the
  Academgorodok, paths across the town. Friends (`ANIM_ONLY=friends` runs these alone): a cat comes to the hand, is
  stroked, has enough, and a fish makes it a friend; a shy cat keeps off, a dog leaves a sweet and eats a sausage, a
  shout ends it; Maru is stroked into a friend, walks at heel at the hero's pace, sits and lies down when he stops,
  keeps up with a run, rejoins from 300 m; she waits outside a door and lies down there, goes home at half past ten;
  she swims after him and turns back at 30 m, and at the depth where she goes afloat a swell does not flip her between
  paddling and wading; she sits by his bench and a befriended cat sleeps on his lap; on the
  real map she walks 119 m along the spur at heel and goes back to the club's door.
  With people (`ANIM_ONLY=pets`): an owner walks a block and round a corner and the dog keeps within the leash with
  a clear line to him at every step, sniffs, greets another walked dog, goes indoors after; a flat's cat is on the
  sill by day, at the door at feeding time, indoors at night; the feeders stay empty till the lady puts the food
  down; hedgehogs come out at dusk in July, curl up by the hero, a cat sniffs one and backs off, none in December.
  Town cats (in the same run): a cat falls in behind its resident once, keeps within 6 m round the house's corner,
  never underfoot or through the wall, sits at the door when they go in, then goes its way; a shut stall draws
  nobody, an open one the hungry bold cat (not the fed one, not the shy one), a scrap feeds it and it stays away, the
  stall shutting ends the begging; a sleeping cat by the broom trots 15 m off without a fright and looks back, a
  swept counter stays clear; the sill is kept at a mild dry noon and in cold sun, left in rain, grey cold and frost,
  and slept on more in the sun.
- `tools/peoplesim/run.sh town`: the ten owners are out with the dog morning and evening (they set off about a
  quarter of an hour ahead and are back on time; a holiday on the square thins the evening's walk), never at other hours.
- `tools/animalsim/run.sh day && python3 tools/animalsim/render_animals.py`: `Saved/AnimalSim/animals_day_map.png`
  and `animals_day_acts.txt` (what they do, hour by hour); `run.sh trace <id> <hour> <hours>` follows one animal.
- `tools/birdsim/run.sh test`: birds flush from a running dog well before a walking cat, a stalking cat gets closest.
- `unreal/scripts/test_animals.sh`: offscreen, the breeds and coats in a row, faces, poses, a cat and a laika meeting.
- Clip sheets (Blender only, 2026-12-22): `Blender -b --python blender/animals/build_animal.py -- <Breed> --gen --previews
  --sheet` renders every clip at 4 phases from the side over a 10 cm grid, the body carried forward at the clip's speed
  (a planted paw must stay on its square), and writes `export/<Breed>/previews/sheet.json`: per clip the worst paw slide
  while down (cm, the paw's lowest quarter of the cycle), the paws' lift and the loop seam (cm, and in median frame
  steps: ~1 is seamless). `python3 blender/animals/contact_sheet.py <Breed> [out] [prefix]` lays them out 6 clips to a
  JPEG (renders/animals-1222). `body_look.py -- <ue folder> <Breed> <out> [--uv]`: the bare source body from six sides
  in seconds (`--uv`: a checker over the UVs, for stretch).

## Eyes

Maru is kept as hi3d made her (2026-10-29, Dima: "far from the original"): anatomy `gen_lods` [28000, 12000,
4000, 1200] (+`face_tris` 12000 on LOD0) and no fur shells over her painted coat (rig.json `fur` false -> the body MI's
SkinDark 0.85 instead of the shells' 0.72).

Maru (2026-10-29, after "no lids, scary"): her generated head's own painted eyes (amber iris, pupil, dark lid rims)
are kept: no eyeball is set over them (anatomy.py `painted_eyes`), the face keeps ~9k triangles in the decimation
(`face_tris`, build_animal.decimate_face; an even collapse left the head a few hundred and the eyes sat in faceted
pits), the face fur is short and the lids bare further out (`eye_bare`), the strands finer (`strand_scale`).
M_AnimalBody is subsurface with a near-neutral scatter (soft Virtual Shadow Map penumbra on the coarse generated heads;
a skin-red scatter turned her white lids pink). Check: `ANIMTEST_PART=eyes unreal/scripts/test_animals.sh`.
Her painted eyes look about: build_animal exports `eyes_at` (middle, radius, normal per eye) -> animal_bodies.json
`painted_eyes`; AAnimalActor gives the body a dynamic M_AnimalBody whose EyeShift node reads the texture shifted inside
each eye (mask in PreSkinnedPosition, the texture step for a world-space shift from screen derivatives), toward what
she looks at, up to a quarter of the eye's radius, with small saccades. The fur shells grow from a face-dense proxy
(decimate_face 9000/4000; LOD2 as proxy grew them in flat angular plates over the head). Lids bare `eye_bare` 1.8,
shells cut 1.15 r round each eye (wider left angular bare patches).
Runtime eyeballs (AAnimalActor::UpdateEyes, `blender/animals/gen/<Breed>/eyes.json` -> animal_bodies.json "eyeballs")
remain for a breed without good painted eyes; Maru no longer has one.

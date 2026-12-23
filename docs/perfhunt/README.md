# Perfhunt

Perf, leak and crash audits of the C++ module (`unreal/Lyudmilovsk/Source/Lyudmilovsk`) and the reviews of their fixes.
Each is a record of one pass; it is not kept up to date.

- [perf_ticks_2026-11-27.md](perf_ticks_2026-11-27.md): tick inventory, 2026-11-27: every class in the module that ticks and how it is gated.
- [pickslot_1222.md](pickslot_1222.md): PickSlot, 2026-12-22: the residents' slot choice made cheaper, the same choices.
- [report.md](report.md): perfhunt report (2026-11-06/07 night, branch `perfhunt`): the summary of the area audits below.

Round 1, per-area audits:

- [birds.md](birds.md): birds (Birds, BirdTame, BirdFeedItem).
- [plants.md](plants.md): plants, terrain, world and bench.
- [skysea.md](skysea.md): sky, sea and Europa.
- [weather.md](weather.md): weather, winter and audio.
- [transport.md](transport.md): transport, railway, bikes and doors.
- [people.md](people.md): people, animals, food and smoking.
- [ui.md](ui.md): UI, AtonOS, murmuration, game menu and top-level files.

Reviews of the round-1 fixes:

- [review_A.md](review_A.md): review A, birds and plants/terrain/world diff.
- [review_B.md](review_B.md): review B, sky, sea, Europa, weather, winter, audio.
- [review_C.md](review_C.md): review C, transport, railway, bikes, doors, people, animals, food, smoking, UI, top-level files.

Round 2, cross-cutting:

- [r2_tick.md](r2_tick.md): per-frame cost across the module.
- [r2_gc.md](r2_gc.md): object lifetime and crash risks across the module.
- [r2_save.md](r2_save.md): save/load, quests, journal and bird book.

Branch reviews:

- [branch_fest.md](branch_fest.md): branch review of fest (restaurant, festivals).
- [branch_fish.md](branch_fish.md): branch review of fishing and underwater-eco.
- [branch_town.md](branch_town.md): branch review of town (town-life, public-spaces, city-terrain, city-buildings).

Round 4:

- [render_world_1222.md](render_world_1222.md): render thread at Low outside the forests (doors, stations, suspects per segment).
- [memory_assets_1222.md](memory_assets_1222.md): memory held by assets (icons, never-streamed textures, sounds, editor-only data in the measurement), content added since 12-05.

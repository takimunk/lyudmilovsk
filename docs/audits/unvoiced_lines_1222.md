# Unvoiced lines of voiced speakers, 1222

Made by `python3 tools/unvoiced_lines.py` (offline, nothing sent). A speaker counts as voiced in a language when `audio/voice/<lang>/` has at least one take of theirs; listed is every line of theirs in the voiced tables (`strings_<lang>.json`, `quests/`, `spacecraft/`) with no take in that language. `chars` is the text, `request` what the TTS is sent and bills (the direction tag in front). Price: 0.10 $ per 1000 request characters (`tools/gen_voice.py` PRICE_PER_1K, fal's pricing of 2026-11-01); `python3 tools/gen_voice.py --cost` prices every missing line of every speaker, the text-only ones too.

Until they are voiced, the lines in `again`/`sun` exchanges are held back from that speaker's everyday talk (`held back` = yes; NpcDialogue.cpp, docs/localization.md "Voiced speakers stay voiced"); quest talk, first conversations and other systems still say them, silently.

## Totals per language

| lang | voiced speakers | lines | of them held back | hero's to text-only people | chars | request chars | estimate |
|---|---:|---:|---:|---:|---:|---:|---:|
| en | 30 | 571 | 104 | 6 | 52186 | 73753 | 7.38 $ |
| ja | 30 | 571 | 104 | 6 | 23377 | 44944 | 4.49 $ |
| ru | 30 | 571 | 104 | 6 | 44403 | 65970 | 6.60 $ |
| all | | 1713 | | | 119966 | 184667 | 18.47 $ |

The smallest run that gives the everyday talk back its held-back exchanges (only the `held back` lines):

| lang | lines | chars | request chars | estimate |
|---|---:|---:|---:|---:|
| en | 104 | 9709 | 13818 | 1.38 $ |
| ja | 104 | 4417 | 8526 | 0.85 $ |
| ru | 104 | 8518 | 12627 | 1.26 $ |
| all | 312 | 22644 | 34971 | 3.50 $ |

`hero's to text-only people`: the hero's lines said only in talks with people who have no voice (the North's campers, the ranger, the ship's people): text there by design, not held back; they need a take only if those people are voiced.

## Per speaker

Lines / characters of text / request characters, per language.

| speaker | en | ja | ru |
|---|---:|---:|---:|
| belov_misha | 5 / 568 / 878 | 5 / 241 / 551 | 5 / 490 / 800 |
| clerk | 18 / 2100 / 2946 | 18 / 916 / 1762 | 18 / 1721 / 2567 |
| girl_a | 12 / 1461 / 1785 | 12 / 697 / 1021 | 12 / 1259 / 1583 |
| girl_b | 7 / 641 / 942 | 7 / 324 / 625 | 7 / 591 / 892 |
| guseva_valentina | 5 / 549 / 549 | 5 / 270 / 270 | 5 / 470 / 470 |
| guy_a | 28 / 3221 / 4285 | 28 / 1420 / 2484 | 28 / 2837 / 3901 |
| guy_b | 16 / 1774 / 2190 | 16 / 740 / 1156 | 16 / 1432 / 1848 |
| hero | 78 / 3295 / 3295 | 78 / 1502 / 1502 | 78 / 2636 / 2636 |
| khuazhev_aslan | 8 / 879 / 1551 | 8 / 397 / 1069 | 8 / 752 / 1424 |
| kid_boy | 21 / 2103 / 2103 | 21 / 963 / 963 | 21 / 1850 / 1850 |
| kid_girl | 5 / 549 / 549 | 5 / 257 / 257 | 5 / 480 / 480 |
| kimura_dasha | 6 / 642 / 906 | 6 / 286 / 550 | 6 / 592 / 856 |
| korneev_ivan | 39 / 4576 / 7462 | 39 / 2066 / 4952 | 39 / 3818 / 6704 |
| korneeva_nina | 9 / 1077 / 1077 | 9 / 538 / 538 | 9 / 905 / 905 |
| lange_pyotr | 28 / 2703 / 4243 | 28 / 1143 / 2683 | 28 / 2356 / 3896 |
| li_vika | 7 / 776 / 1168 | 7 / 354 / 746 | 7 / 686 / 1078 |
| nao | 16 / 1747 / 1747 | 16 / 804 / 804 | 16 / 1475 / 1475 |
| nishimura_aya | 13 / 1327 / 2146 | 13 / 509 / 1328 | 13 / 1099 / 1918 |
| orlova_tanya | 19 / 1974 / 3000 | 19 / 967 / 1993 | 19 / 1763 / 2789 |
| owner | 39 / 4133 / 5576 | 39 / 1730 / 3173 | 39 / 3435 / 4878 |
| sato_kei | 5 / 522 / 827 | 5 / 237 / 542 | 5 / 460 / 765 |
| sato_mila | 5 / 571 / 821 | 5 / 244 / 494 | 5 / 509 / 759 |
| sato_yuki | 6 / 485 / 485 | 6 / 255 / 255 | 6 / 458 / 458 |
| sorokin_oleg | 14 / 1620 / 2376 | 14 / 769 / 1525 | 14 / 1432 / 2188 |
| streamer | 29 / 3257 / 4446 | 29 / 1507 / 2696 | 29 / 2801 / 3990 |
| transport | 82 / 3383 / 7401 | 82 / 1465 / 5483 | 82 / 2769 / 6787 |
| valiev_rustam | 5 / 480 / 690 | 5 / 209 / 419 | 5 / 443 / 653 |
| zotov_lev | 36 / 4589 / 6605 | 36 / 2009 / 4025 | 36 / 3918 / 5934 |
| zotova_galina | 10 / 1184 / 1704 | 10 / 558 / 1078 | 10 / 966 / 1486 |

## Lines

Characters of text per language (`-`: recorded there, or no text).

| key | use | held back | en | ja | ru |
|---|---|---|---:|---:|---:|
| `line.belov_misha.again5.1` | again | yes | 136 | 52 | 101 |
| `line.belov_misha.again6.2` | again | yes | 111 | 43 | 121 |
| `line.belov_misha.again7.1` | again | yes | 122 | 60 | 96 |
| `line.belov_misha.sun_cloudy.1` | sun | yes | 91 | 38 | 73 |
| `line.belov_misha.sun_day.1` | sun | yes | 108 | 48 | 99 |
| `line.clerk.cough_column.1` | other |  | 90 | 42 | 74 |
| `line.clerk.tq2_fortune_card.1` | aside |  | 148 | 68 | 132 |
| `line.clerk.tq2_jam_cough.1` | other |  | 93 | 48 | 82 |
| `line.clerk.tq2_whiteear_aside.1` | aside |  | 90 | 38 | 84 |
| `line.clerk.tq_square_after.1` | quest |  | 140 | 58 | 102 |
| `line.clerk.tq_square_ask.1` | quest |  | 40 | 29 | 54 |
| `line.clerk.tq_square_ask.3` | quest |  | 177 | 69 | 136 |
| `line.clerk.tq_square_ask.4` | quest |  | 142 | 65 | 111 |
| `line.clerk.tq_square_ask.5` | quest |  | 100 | 38 | 67 |
| `line.clerk.tq_square_develop.1` | quest |  | 174 | 73 | 130 |
| `line.clerk.tq_square_grey.1` | quest |  | 129 | 63 | 115 |
| `line.clerk.tq_square_low.1` | quest |  | 173 | 78 | 148 |
| `line.clerk.tq_square_price.1` | quest |  | 129 | 42 | 105 |
| `line.clerk.tq_square_show.1` | quest |  | 47 | 29 | 40 |
| `line.clerk.tq_square_show.2` | quest |  | 120 | 51 | 92 |
| `line.clerk.tq_square_show.4` | quest |  | 97 | 31 | 67 |
| `line.clerk.tq_square_show.5` | quest |  | 104 | 49 | 80 |
| `line.clerk.tq_square_still.1` | quest |  | 107 | 45 | 102 |
| `line.girl_a.tq_lullaby_after.1` | quest |  | 136 | 60 | 127 |
| `line.girl_a.tq_lullaby_ask.1` | quest |  | 87 | 48 | 93 |
| `line.girl_a.tq_lullaby_ask.2` | quest |  | 134 | 79 | 126 |
| `line.girl_a.tq_lullaby_ask.4` | quest |  | 174 | 77 | 151 |
| `line.girl_a.tq_lullaby_late.1` | quest |  | 161 | 76 | 135 |
| `line.girl_a.tq_lullaby_loop.1` | quest |  | 84 | 44 | 72 |
| `line.girl_a.tq_lullaby_tell.1` | quest |  | 91 | 42 | 64 |
| `line.girl_a.tq_lullaby_tell.3` | quest |  | 67 | 25 | 62 |
| `line.girl_a.tq_lullaby_tell.4` | quest |  | 120 | 54 | 90 |
| `line.girl_a.tq_lullaby_wait.1` | quest |  | 160 | 67 | 122 |
| `line.girl_a.tq_saturn_victory.1` | other |  | 126 | 70 | 111 |
| `line.girl_a.yamada_shadows.1` | other |  | 121 | 55 | 106 |
| `line.girl_b.plant_voice.1` | other |  | 117 | 61 | 112 |
| `line.girl_b.road_stele.1` | aside |  | 58 | 27 | 50 |
| `line.girl_b.road_stele.2` | aside |  | 114 | 40 | 106 |
| `line.girl_b.road_stele_told.2` | aside |  | 54 | 29 | 49 |
| `line.girl_b.tq2_plant_forum.1` | other |  | 83 | 47 | 81 |
| `line.girl_b.tq_card_hello.1` | aside |  | 101 | 58 | 100 |
| `line.girl_b.tq_quote_card.1` | aside |  | 114 | 62 | 93 |
| `line.guseva_valentina.again5.1` | again | yes | 102 | 59 | 85 |
| `line.guseva_valentina.again6.2` | again | yes | 95 | 51 | 91 |
| `line.guseva_valentina.again7.1` | again | yes | 116 | 60 | 102 |
| `line.guseva_valentina.sun_low.1` | sun | yes | 131 | 47 | 103 |
| `line.guseva_valentina.sun_night.1` | sun | yes | 105 | 53 | 89 |
| `line.guy_a.kite_dare.1` | quest |  | 95 | 50 | 79 |
| `line.guy_a.kite_dare.3` | quest |  | 129 | 46 | 121 |
| `line.guy_a.kite_dare.4` | quest |  | 155 | 67 | 147 |
| `line.guy_a.kite_dare.5` | quest |  | 113 | 53 | 89 |
| `line.guy_a.kite_done.1` | quest |  | 64 | 31 | 60 |
| `line.guy_a.kite_done.3` | quest |  | 85 | 44 | 74 |
| `line.guy_a.kite_done.4` | quest |  | 93 | 40 | 89 |
| `line.guy_a.kite_fly_tip.1` | quest |  | 108 | 49 | 99 |
| `line.guy_a.kite_fly_tip2.1` | quest |  | 98 | 43 | 86 |
| `line.guy_a.kite_fly_wait.1` | quest |  | 143 | 61 | 127 |
| `line.guy_a.kite_lost.1` | quest |  | 179 | 72 | 165 |
| `line.guy_a.kite_saturday.1` | quest |  | 91 | 36 | 75 |
| `line.guy_a.monday_card.1` | other |  | 121 | 62 | 113 |
| `line.guy_a.tq_request_spelling.1` | aside |  | 91 | 55 | 84 |
| `line.guy_a.tq_round_after.1` | quest |  | 131 | 54 | 99 |
| `line.guy_a.tq_round_alarms.1` | quest |  | 51 | 27 | 57 |
| `line.guy_a.tq_round_ask.1` | quest |  | 114 | 44 | 90 |
| `line.guy_a.tq_round_ask.2` | quest |  | 149 | 59 | 142 |
| `line.guy_a.tq_round_ask.4` | quest |  | 156 | 62 | 117 |
| `line.guy_a.tq_round_ask.5` | quest |  | 145 | 64 | 125 |
| `line.guy_a.tq_round_sleep.1` | quest |  | 109 | 35 | 95 |
| `line.guy_a.tq_round_tell.1` | quest |  | 107 | 64 | 100 |
| `line.guy_a.tq_round_tell.3` | quest |  | 118 | 48 | 98 |
| `line.guy_a.tq_round_tell.5` | quest |  | 97 | 41 | 84 |
| `line.guy_a.tq_round_throw.1` | quest |  | 123 | 54 | 105 |
| `line.guy_a.tq_round_wait.1` | quest |  | 126 | 50 | 120 |
| `line.guy_a.tq_square_avatar.1` | aside |  | 114 | 59 | 101 |
| `line.guy_a.tq_water_count.1` | aside |  | 116 | 50 | 96 |
| `line.guy_b.neptune_sand.1` | other |  | 149 | 60 | 115 |
| `line.guy_b.road_back.1` | aside |  | 97 | 41 | 84 |
| `line.guy_b.road_on_foot.1` | aside |  | 60 | 19 | 58 |
| `line.guy_b.road_on_foot.3` | aside |  | 90 | 38 | 79 |
| `line.guy_b.tq_round_woke.1` | aside |  | 82 | 44 | 78 |
| `line.guy_b.tq_water_after.1` | quest |  | 150 | 53 | 101 |
| `line.guy_b.tq_water_ask.1` | quest |  | 125 | 51 | 104 |
| `line.guy_b.tq_water_ask.2` | quest |  | 155 | 69 | 130 |
| `line.guy_b.tq_water_ask.4` | quest |  | 116 | 44 | 83 |
| `line.guy_b.tq_water_machine.1` | quest |  | 140 | 64 | 119 |
| `line.guy_b.tq_water_melons.1` | quest |  | 82 | 39 | 64 |
| `line.guy_b.tq_water_nobottle.1` | quest |  | 109 | 45 | 84 |
| `line.guy_b.tq_water_thanks.1` | quest |  | 114 | 42 | 88 |
| `line.guy_b.tq_water_thanks.3` | quest |  | 108 | 56 | 91 |
| `line.guy_b.tq_water_thanks.4` | quest |  | 75 | 34 | 69 |
| `line.guy_b.tq_water_wait.1` | quest |  | 122 | 41 | 85 |
| `line.hero.belov_misha_again6.1` | again | yes | 28 | 15 | 14 |
| `line.hero.coast_thanks.2` | quest |  | 148 | 61 | 97 |
| `line.hero.falcon_tell.1` | quest |  | 107 | 53 | 80 |
| `line.hero.falcon_tell.3` | quest |  | 41 | 24 | 38 |
| `line.hero.guseva_valentina_again6.1` | again | yes | 36 | 16 | 20 |
| `line.hero.ito_ren_again3.1` | again (text-only talk) |  | 30 | 16 | 20 |
| `line.hero.khuazhev_aslan_again6.1` | again | yes | 33 | 18 | 22 |
| `line.hero.kimura_dasha_again6.1` | again | yes | 20 | 12 | 23 |
| `line.hero.kite_back.2` | quest |  | 53 | 28 | 45 |
| `line.hero.kite_dare.2` | quest |  | 18 | 14 | 19 |
| `line.hero.kite_done.2` | quest |  | 45 | 17 | 30 |
| `line.hero.kite_meet.2` | quest |  | 32 | 16 | 33 |
| `line.hero.kite_stuck.2` | quest |  | 13 | 4 | 8 |
| `line.hero.kite_tell.2` | quest |  | 53 | 29 | 47 |
| `line.hero.korneev_ivan_again6.1` | again | yes | 22 | 22 | 31 |
| `line.hero.korneeva_nina_again6.1` | again | yes | 29 | 19 | 30 |
| `line.hero.lange_pyotr_again6.1` | again | yes | 28 | 14 | 21 |
| `line.hero.li_vika_again6.1` | again | yes | 48 | 22 | 36 |
| `line.hero.melnikova_anya_again3.1` | again (text-only talk) |  | 32 | 14 | 19 |
| `line.hero.mouth_tell.1` | quest |  | 93 | 33 | 65 |
| `line.hero.nishimura_aya_again6.1` | again | yes | 23 | 13 | 27 |
| `line.hero.okada_kiyo_again3.1` | again (text-only talk) |  | 23 | 15 | 21 |
| `line.hero.orlova_tanya_again6.1` | again | yes | 41 | 19 | 33 |
| `line.hero.ranger_first.2` | first (text-only talk) |  | 20 | 13 | 20 |
| `line.hero.ranger_river.1` | again (text-only talk) |  | 24 | 12 | 22 |
| `line.hero.road_on_foot.2` | aside |  | 19 | 9 | 11 |
| `line.hero.road_stele_told.1` | aside |  | 58 | 24 | 47 |
| `line.hero.sato_kei_again6.1` | again | yes | 50 | 20 | 40 |
| `line.hero.sato_mila_again6.1` | again | yes | 33 | 20 | 34 |
| `line.hero.sato_yuki_again6.2` | again | yes | 8 | 4 | 8 |
| `line.hero.savin_gleb_again3.1` | again (text-only talk) |  | 32 | 20 | 28 |
| `line.hero.sorokin_oleg_again6.1` | again | yes | 29 | 14 | 27 |
| `line.hero.topi.glow.1` | other |  | 46 | 15 | 31 |
| `line.hero.topi.river.1` | other |  | 28 | 14 | 23 |
| `line.hero.topi.see.1` | other |  | 59 | 18 | 40 |
| `line.hero.topi.towels.1` | other |  | 31 | 17 | 33 |
| `line.hero.topi.turn.1` | other |  | 27 | 12 | 20 |
| `line.hero.topi.turn.2` | other |  | 24 | 9 | 19 |
| `line.hero.topi.turn.3` | other |  | 38 | 16 | 31 |
| `line.hero.topi.turn.4` | other |  | 23 | 14 | 18 |
| `line.hero.topi.wake.1` | other |  | 49 | 20 | 39 |
| `line.hero.tq2_chess_ask.3` | quest |  | 14 | 9 | 9 |
| `line.hero.tq2_chess_tell.1` | quest |  | 94 | 43 | 67 |
| `line.hero.tq2_fortune_ask.1` | quest |  | 69 | 31 | 68 |
| `line.hero.tq2_fortune_shell.2` | quest |  | 67 | 18 | 42 |
| `line.hero.tq2_jam_ask.2` | quest |  | 27 | 12 | 17 |
| `line.hero.tq2_jam_thanks.2` | quest |  | 69 | 25 | 48 |
| `line.hero.tq2_plant_ask.1` | quest |  | 42 | 18 | 32 |
| `line.hero.tq2_science_tell.2` | quest |  | 104 | 47 | 100 |
| `line.hero.tq2_ukha_ask.2` | quest |  | 21 | 10 | 22 |
| `line.hero.tq2_ukha_taste.3` | quest |  | 28 | 11 | 23 |
| `line.hero.tq2_whiteear_ask.1` | quest |  | 89 | 36 | 70 |
| `line.hero.tq2_whiteear_tell.1` | quest |  | 94 | 42 | 90 |
| `line.hero.tq_card_ask.2` | quest |  | 21 | 9 | 13 |
| `line.hero.tq_card_tell.2` | quest |  | 59 | 22 | 49 |
| `line.hero.tq_log_ask.3` | quest |  | 32 | 17 | 24 |
| `line.hero.tq_log_tell.2` | quest |  | 89 | 44 | 85 |
| `line.hero.tq_lullaby_ask.3` | quest |  | 19 | 10 | 13 |
| `line.hero.tq_lullaby_tell.2` | quest |  | 56 | 29 | 53 |
| `line.hero.tq_quote_ask.3` | quest |  | 25 | 12 | 19 |
| `line.hero.tq_quote_tell.2` | quest |  | 27 | 16 | 24 |
| `line.hero.tq_reel_ask.3` | quest |  | 8 | 3 | 9 |
| `line.hero.tq_reel_thanks.2` | quest |  | 81 | 37 | 54 |
| `line.hero.tq_request_ask.3` | quest |  | 8 | 3 | 9 |
| `line.hero.tq_request_tell.2` | quest |  | 80 | 33 | 58 |
| `line.hero.tq_round_ask.3` | quest |  | 17 | 12 | 22 |
| `line.hero.tq_round_tell.2` | quest |  | 41 | 14 | 27 |
| `line.hero.tq_round_tell.4` | quest |  | 71 | 30 | 51 |
| `line.hero.tq_saturn_ask.2` | quest |  | 4 | 4 | 6 |
| `line.hero.tq_saturn_ask.5` | quest |  | 10 | 5 | 9 |
| `line.hero.tq_saturn_tell.2` | quest |  | 96 | 37 | 70 |
| `line.hero.tq_square_ask.2` | quest |  | 11 | 3 | 8 |
| `line.hero.tq_square_show.3` | quest |  | 23 | 10 | 19 |
| `line.hero.tq_water_ask.3` | quest |  | 23 | 8 | 14 |
| `line.hero.tq_water_thanks.2` | quest |  | 70 | 27 | 50 |
| `line.hero.valiev_rustam_again6.1` | again | yes | 32 | 16 | 39 |
| `line.hero.zotov_lev_again6.1` | again | yes | 46 | 19 | 26 |
| `line.hero.zotova_galina_again6.1` | again | yes | 34 | 15 | 27 |
| `line.khuazhev_aslan.again5.1` | again | yes | 113 | 58 | 112 |
| `line.khuazhev_aslan.again6.2` | again | yes | 112 | 42 | 95 |
| `line.khuazhev_aslan.again7.1` | again | yes | 97 | 54 | 93 |
| `line.khuazhev_aslan.road_braid.1` | other |  | 103 | 45 | 74 |
| `line.khuazhev_aslan.sun_cloudy.1` | sun | yes | 98 | 37 | 83 |
| `line.khuazhev_aslan.sun_low.1` | sun | yes | 133 | 50 | 102 |
| `line.khuazhev_aslan.tq2_ukha_aside.1` | aside |  | 133 | 67 | 106 |
| `line.khuazhev_aslan.two_sentences.1` | other |  | 90 | 44 | 87 |
| `line.kid_boy.kite_back.1` | quest |  | 102 | 42 | 66 |
| `line.kid_boy.kite_back.3` | quest |  | 84 | 38 | 78 |
| `line.kid_boy.kite_back.4` | quest |  | 86 | 44 | 72 |
| `line.kid_boy.kite_flies_again.1` | quest |  | 106 | 47 | 92 |
| `line.kid_boy.kite_stuck.1` | quest |  | 81 | 57 | 69 |
| `line.kid_boy.kite_stuck.3` | quest |  | 128 | 64 | 113 |
| `line.kid_boy.kite_stuck.4` | quest |  | 99 | 38 | 89 |
| `line.kid_boy.kite_stuck_again.1` | quest |  | 104 | 42 | 88 |
| `line.kid_boy.perseids_window.1` | other |  | 143 | 60 | 112 |
| `line.kid_boy.tq_saturn_after.1` | quest |  | 120 | 59 | 130 |
| `line.kid_boy.tq_saturn_ask.1` | quest |  | 92 | 41 | 90 |
| `line.kid_boy.tq_saturn_ask.3` | quest |  | 102 | 47 | 101 |
| `line.kid_boy.tq_saturn_ask.4` | quest |  | 121 | 55 | 105 |
| `line.kid_boy.tq_saturn_clouds.1` | quest |  | 115 | 55 | 112 |
| `line.kid_boy.tq_saturn_dark.1` | quest |  | 105 | 48 | 91 |
| `line.kid_boy.tq_saturn_patience.1` | quest |  | 69 | 38 | 67 |
| `line.kid_boy.tq_saturn_sonya.1` | quest |  | 103 | 39 | 96 |
| `line.kid_boy.tq_saturn_tell.1` | quest |  | 6 | 3 | 4 |
| `line.kid_boy.tq_saturn_tell.3` | quest |  | 85 | 52 | 76 |
| `line.kid_boy.tq_saturn_tell.4` | quest |  | 143 | 49 | 117 |
| `line.kid_boy.tq_saturn_wait.1` | quest |  | 109 | 45 | 82 |
| `line.kid_girl.kite_saved.1` | other |  | 90 | 51 | 85 |
| `line.kid_girl.maru_lies_well.1` | other |  | 87 | 42 | 69 |
| `line.kid_girl.tq_lullaby_logic.1` | aside |  | 129 | 54 | 113 |
| `line.kid_girl.tq_lullaby_steps.1` | other |  | 120 | 54 | 98 |
| `line.kid_girl.tq_saturn_no_hook.1` | aside |  | 123 | 56 | 115 |
| `line.kimura_dasha.again5.1` | again | yes | 116 | 58 | 110 |
| `line.kimura_dasha.again6.2` | again | yes | 111 | 54 | 99 |
| `line.kimura_dasha.again7.1` | again | yes | 116 | 51 | 114 |
| `line.kimura_dasha.falcon_hearsay.1` | other |  | 116 | 54 | 110 |
| `line.kimura_dasha.sun_cloudy.1` | sun | yes | 107 | 37 | 81 |
| `line.kimura_dasha.sun_day.1` | sun | yes | 76 | 32 | 78 |
| `line.korneev_ivan.again5.1` | again | yes | 112 | 50 | 102 |
| `line.korneev_ivan.again6.2` | again | yes | 113 | 47 | 89 |
| `line.korneev_ivan.again7.1` | again | yes | 107 | 57 | 89 |
| `line.korneev_ivan.kite_after.1` | quest |  | 101 | 39 | 80 |
| `line.korneev_ivan.kite_dark.1` | quest |  | 158 | 52 | 116 |
| `line.korneev_ivan.kite_hint.1` | again | yes | 149 | 69 | 115 |
| `line.korneev_ivan.kite_meet.1` | quest |  | 111 | 51 | 79 |
| `line.korneev_ivan.kite_meet.3` | quest |  | 137 | 55 | 131 |
| `line.korneev_ivan.kite_meet.4` | quest |  | 140 | 54 | 111 |
| `line.korneev_ivan.kite_meet.5` | quest |  | 127 | 50 | 94 |
| `line.korneev_ivan.kite_tell.1` | quest |  | 60 | 25 | 43 |
| `line.korneev_ivan.kite_tell.3` | quest |  | 120 | 61 | 114 |
| `line.korneev_ivan.kite_tell.4` | quest |  | 139 | 65 | 109 |
| `line.korneev_ivan.kite_tell.5` | quest |  | 242 | 108 | 187 |
| `line.korneev_ivan.kite_wait.1` | quest |  | 102 | 41 | 74 |
| `line.korneev_ivan.kite_wait_calm.1` | quest |  | 96 | 44 | 76 |
| `line.korneev_ivan.kite_wait_gale.1` | quest |  | 132 | 56 | 103 |
| `line.korneev_ivan.mouth_admitted.1` | other |  | 110 | 55 | 84 |
| `line.korneev_ivan.sun_cloudy.1` | sun | yes | 84 | 37 | 77 |
| `line.korneev_ivan.sun_night.1` | sun | yes | 105 | 48 | 86 |
| `line.korneev_ivan.tq2_chess_aside.1` | aside |  | 101 | 57 | 115 |
| `line.korneev_ivan.tq_log_bench.1` | aside |  | 133 | 64 | 125 |
| `line.korneev_ivan.tq_reel_after.1` | quest |  | 162 | 79 | 127 |
| `line.korneev_ivan.tq_reel_ask.1` | quest |  | 144 | 65 | 124 |
| `line.korneev_ivan.tq_reel_ask.2` | quest |  | 93 | 45 | 79 |
| `line.korneev_ivan.tq_reel_ask.4` | quest |  | 203 | 89 | 173 |
| `line.korneev_ivan.tq_reel_ask.5` | quest |  | 65 | 27 | 50 |
| `line.korneev_ivan.tq_reel_cob.1` | quest |  | 131 | 67 | 115 |
| `line.korneev_ivan.tq_reel_cob_again.1` | quest |  | 82 | 38 | 69 |
| `line.korneev_ivan.tq_reel_flounder.1` | quest |  | 80 | 45 | 74 |
| `line.korneev_ivan.tq_reel_last.1` | quest |  | 151 | 64 | 135 |
| `line.korneev_ivan.tq_reel_nostub.1` | quest |  | 99 | 40 | 79 |
| `line.korneev_ivan.tq_reel_old_stub.1` | quest |  | 104 | 47 | 94 |
| `line.korneev_ivan.tq_reel_queue.1` | quest |  | 120 | 51 | 97 |
| `line.korneev_ivan.tq_reel_thanks.1` | quest |  | 66 | 31 | 53 |
| `line.korneev_ivan.tq_reel_thanks.3` | quest |  | 68 | 36 | 60 |
| `line.korneev_ivan.tq_reel_thanks.4` | quest |  | 115 | 59 | 94 |
| `line.korneev_ivan.tq_reel_wait.1` | quest |  | 90 | 36 | 80 |
| `line.korneev_ivan.word_of_the_day.1` | other |  | 124 | 62 | 116 |
| `line.korneeva_nina.again5.1` | again | yes | 128 | 61 | 106 |
| `line.korneeva_nina.again6.2` | again | yes | 155 | 71 | 123 |
| `line.korneeva_nina.again7.1` | again | yes | 89 | 60 | 85 |
| `line.korneeva_nina.city_day_flag.1` | other |  | 134 | 57 | 98 |
| `line.korneeva_nina.kite_glue.1` | other |  | 146 | 72 | 111 |
| `line.korneeva_nina.sun_cloudy.1` | sun | yes | 82 | 38 | 80 |
| `line.korneeva_nina.sun_night.1` | sun | yes | 115 | 53 | 94 |
| `line.korneeva_nina.tq_reel_ears.1` | other |  | 138 | 73 | 120 |
| `line.korneeva_nina.tq_reel_row.1` | other |  | 90 | 53 | 88 |
| `line.lange_pyotr.again5.1` | again | yes | 61 | 25 | 61 |
| `line.lange_pyotr.again6.2` | again | yes | 92 | 39 | 80 |
| `line.lange_pyotr.again7.1` | again | yes | 94 | 46 | 81 |
| `line.lange_pyotr.mouth_after.1` | quest |  | 87 | 31 | 72 |
| `line.lange_pyotr.mouth_catch.1` | quest |  | 90 | 32 | 87 |
| `line.lange_pyotr.mouth_catch_hint.1` | quest |  | 54 | 28 | 56 |
| `line.lange_pyotr.mouth_hint.1` | quest |  | 77 | 34 | 57 |
| `line.lange_pyotr.mouth_no_worms.1` | quest |  | 105 | 40 | 97 |
| `line.lange_pyotr.mouth_tell.2` | quest |  | 47 | 25 | 46 |
| `line.lange_pyotr.mouth_tell.3` | quest |  | 53 | 18 | 54 |
| `line.lange_pyotr.mouth_wait.1` | quest |  | 92 | 34 | 88 |
| `line.lange_pyotr.sail_closing_ours.1` | other |  | 88 | 31 | 57 |
| `line.lange_pyotr.sail_opening_nets.1` | other |  | 115 | 53 | 98 |
| `line.lange_pyotr.sun_cloudy.1` | sun | yes | 78 | 35 | 77 |
| `line.lange_pyotr.sun_night.1` | sun | yes | 69 | 30 | 53 |
| `line.lange_pyotr.tq2_ukha_after.1` | quest |  | 101 | 56 | 112 |
| `line.lange_pyotr.tq2_ukha_ask.1` | quest |  | 119 | 49 | 84 |
| `line.lange_pyotr.tq2_ukha_ask.3` | quest |  | 133 | 67 | 121 |
| `line.lange_pyotr.tq2_ukha_ask.4` | quest |  | 69 | 32 | 62 |
| `line.lange_pyotr.tq2_ukha_empty.1` | quest |  | 74 | 28 | 50 |
| `line.lange_pyotr.tq2_ukha_grey.1` | quest |  | 112 | 50 | 93 |
| `line.lange_pyotr.tq2_ukha_old.1` | quest |  | 92 | 46 | 83 |
| `line.lange_pyotr.tq2_ukha_salt.1` | quest |  | 120 | 41 | 101 |
| `line.lange_pyotr.tq2_ukha_taste.1` | quest |  | 109 | 46 | 93 |
| `line.lange_pyotr.tq2_ukha_taste.2` | quest |  | 116 | 42 | 101 |
| `line.lange_pyotr.tq2_ukha_taste.4` | quest |  | 141 | 54 | 131 |
| `line.lange_pyotr.tq2_ukha_taste.5` | quest |  | 157 | 62 | 135 |
| `line.lange_pyotr.tq2_ukha_wait.1` | quest |  | 158 | 69 | 126 |
| `line.li_vika.again5.1` | again | yes | 129 | 62 | 110 |
| `line.li_vika.again6.2` | again | yes | 83 | 40 | 90 |
| `line.li_vika.again7.1` | again | yes | 133 | 58 | 108 |
| `line.li_vika.heard_to_the_end.1` | other |  | 100 | 53 | 90 |
| `line.li_vika.sun_day.1` | sun | yes | 93 | 35 | 83 |
| `line.li_vika.sun_low.1` | sun | yes | 111 | 53 | 95 |
| `line.li_vika.tq2_science_row.1` | other |  | 127 | 53 | 110 |
| `line.nao.puppy_like_cake.1` | other |  | 123 | 59 | 109 |
| `line.nao.tq2_plant_aside.1` | aside |  | 80 | 34 | 66 |
| `line.nao.tq2_whiteear_door.1` | other |  | 114 | 46 | 82 |
| `line.nao.tq_card_address.1` | quest |  | 93 | 39 | 79 |
| `line.nao.tq_card_after.1` | quest |  | 95 | 44 | 92 |
| `line.nao.tq_card_ask.1` | quest |  | 114 | 47 | 107 |
| `line.nao.tq_card_ask.3` | quest |  | 64 | 32 | 52 |
| `line.nao.tq_card_ask.4` | quest |  | 131 | 72 | 113 |
| `line.nao.tq_card_night.1` | quest |  | 122 | 57 | 92 |
| `line.nao.tq_card_pocket.1` | quest |  | 103 | 47 | 91 |
| `line.nao.tq_card_tell.1` | quest |  | 51 | 18 | 40 |
| `line.nao.tq_card_tell.3` | quest |  | 104 | 60 | 82 |
| `line.nao.tq_card_tell.4` | quest |  | 132 | 65 | 106 |
| `line.nao.tq_card_wait.1` | quest |  | 160 | 57 | 116 |
| `line.nao.tq_saturn_point.1` | other |  | 153 | 73 | 141 |
| `line.nao.yellow_arrow_wish.1` | other |  | 108 | 54 | 107 |
| `line.nishimura_aya.again5.1` | again | yes | 112 | 54 | 94 |
| `line.nishimura_aya.again6.2` | again | yes | 105 | 43 | 94 |
| `line.nishimura_aya.again7.1` | again | yes | 118 | 49 | 106 |
| `line.nishimura_aya.coast_after.1` | quest |  | 76 | 31 | 80 |
| `line.nishimura_aya.coast_empty.1` | quest |  | 81 | 30 | 59 |
| `line.nishimura_aya.coast_hint.1` | quest |  | 146 | 54 | 104 |
| `line.nishimura_aya.coast_thanks.1` | quest |  | 43 | 12 | 36 |
| `line.nishimura_aya.coast_thanks.3` | quest |  | 111 | 44 | 88 |
| `line.nishimura_aya.coast_thanks.4` | quest |  | 42 | 13 | 32 |
| `line.nishimura_aya.coast_wait.1` | quest |  | 94 | 34 | 70 |
| `line.nishimura_aya.sun_cloudy.1` | sun | yes | 95 | 37 | 83 |
| `line.nishimura_aya.sun_night.1` | sun | yes | 108 | 36 | 87 |
| `line.nishimura_aya.views_tell.6` | quest |  | 196 | 72 | 166 |
| `line.orlova_tanya.again5.1` | again | yes | 124 | 51 | 105 |
| `line.orlova_tanya.again6.2` | again | yes | 74 | 46 | 69 |
| `line.orlova_tanya.again7.1` | again | yes | 119 | 60 | 102 |
| `line.orlova_tanya.sun_low.1` | sun | yes | 97 | 41 | 88 |
| `line.orlova_tanya.sun_night.1` | sun | yes | 129 | 45 | 90 |
| `line.orlova_tanya.tq_quote_after.1` | quest |  | 129 | 77 | 115 |
| `line.orlova_tanya.tq_quote_ask.1` | quest |  | 95 | 57 | 95 |
| `line.orlova_tanya.tq_quote_ask.2` | quest |  | 77 | 32 | 75 |
| `line.orlova_tanya.tq_quote_ask.4` | quest |  | 138 | 66 | 140 |
| `line.orlova_tanya.tq_quote_ask.5` | quest |  | 113 | 58 | 86 |
| `line.orlova_tanya.tq_quote_birds.1` | quest |  | 129 | 70 | 112 |
| `line.orlova_tanya.tq_quote_birds_again.1` | quest |  | 66 | 26 | 63 |
| `line.orlova_tanya.tq_quote_grey.1` | quest |  | 119 | 67 | 116 |
| `line.orlova_tanya.tq_quote_library.1` | quest |  | 138 | 55 | 113 |
| `line.orlova_tanya.tq_quote_nina.1` | quest |  | 95 | 52 | 104 |
| `line.orlova_tanya.tq_quote_read.1` | quest |  | 126 | 63 | 117 |
| `line.orlova_tanya.tq_quote_tell.1` | quest |  | 46 | 23 | 38 |
| `line.orlova_tanya.tq_quote_tell.3` | quest |  | 50 | 25 | 48 |
| `line.orlova_tanya.tq_quote_tell.4` | quest |  | 110 | 53 | 87 |
| `line.owner.nao_mailbox.1` | other |  | 100 | 46 | 83 |
| `line.owner.road_trail.1` | aside |  | 95 | 50 | 86 |
| `line.owner.sun_day_back_of_head.1` | other |  | 112 | 45 | 100 |
| `line.owner.tq2_jam_after.1` | quest |  | 104 | 46 | 98 |
| `line.owner.tq2_jam_ask.1` | quest |  | 103 | 33 | 77 |
| `line.owner.tq2_jam_ask.3` | quest |  | 118 | 57 | 119 |
| `line.owner.tq2_jam_ask.4` | quest |  | 132 | 44 | 110 |
| `line.owner.tq2_jam_empty.1` | quest |  | 89 | 41 | 86 |
| `line.owner.tq2_jam_night.1` | quest |  | 139 | 56 | 101 |
| `line.owner.tq2_jam_tea.1` | quest |  | 64 | 23 | 50 |
| `line.owner.tq2_jam_thanks.1` | quest |  | 66 | 21 | 51 |
| `line.owner.tq2_jam_thanks.3` | quest |  | 78 | 35 | 75 |
| `line.owner.tq2_jam_thanks.4` | quest |  | 88 | 32 | 66 |
| `line.owner.tq2_jam_wait.1` | quest |  | 116 | 60 | 106 |
| `line.owner.tq2_plant_after.1` | quest |  | 119 | 55 | 116 |
| `line.owner.tq2_plant_ask.2` | quest |  | 150 | 54 | 100 |
| `line.owner.tq2_plant_ask.3` | quest |  | 154 | 57 | 123 |
| `line.owner.tq2_plant_ask.4` | quest |  | 86 | 33 | 72 |
| `line.owner.tq2_plant_night.1` | quest |  | 111 | 42 | 92 |
| `line.owner.tq2_plant_wait.1` | quest |  | 90 | 39 | 68 |
| `line.owner.tq2_plant_wife.1` | quest |  | 135 | 61 | 111 |
| `line.owner.tq2_ukha_smell.1` | other |  | 94 | 49 | 94 |
| `line.owner.tq2_whiteear_after.1` | quest |  | 132 | 63 | 129 |
| `line.owner.tq2_whiteear_ask.2` | quest |  | 29 | 22 | 32 |
| `line.owner.tq2_whiteear_ask.3` | quest |  | 117 | 47 | 113 |
| `line.owner.tq2_whiteear_ask.4` | quest |  | 137 | 73 | 120 |
| `line.owner.tq2_whiteear_ask.5` | quest |  | 47 | 13 | 32 |
| `line.owner.tq2_whiteear_grey.1` | quest |  | 107 | 42 | 80 |
| `line.owner.tq2_whiteear_hurry.1` | quest |  | 97 | 42 | 84 |
| `line.owner.tq2_whiteear_night.1` | quest |  | 125 | 48 | 95 |
| `line.owner.tq2_whiteear_strip.1` | quest |  | 138 | 58 | 111 |
| `line.owner.tq2_whiteear_tell.2` | quest |  | 41 | 14 | 25 |
| `line.owner.tq2_whiteear_tell.3` | quest |  | 171 | 67 | 132 |
| `line.owner.tq2_whiteear_tell.4` | quest |  | 74 | 26 | 57 |
| `line.owner.tq2_whiteear_wait.1` | quest |  | 116 | 42 | 86 |
| `line.owner.tq_card_address.1` | other |  | 115 | 48 | 86 |
| `line.owner.tq_request_smile.1` | other |  | 111 | 52 | 89 |
| `line.owner.tq_round_debt.1` | other |  | 117 | 46 | 89 |
| `line.owner.wax_road.1` | other |  | 116 | 48 | 91 |
| `line.sato_kei.again5.1` | again | yes | 102 | 54 | 96 |
| `line.sato_kei.again6.2` | again | yes | 97 | 44 | 90 |
| `line.sato_kei.again7.1` | again | yes | 116 | 51 | 95 |
| `line.sato_kei.sun_cloudy.1` | sun | yes | 105 | 43 | 95 |
| `line.sato_kei.sun_day.1` | sun | yes | 102 | 45 | 84 |
| `line.sato_mila.again5.1` | again | yes | 120 | 39 | 97 |
| `line.sato_mila.again6.2` | again | yes | 84 | 42 | 85 |
| `line.sato_mila.again7.1` | again | yes | 131 | 69 | 124 |
| `line.sato_mila.sun_cloudy.1` | sun | yes | 117 | 41 | 104 |
| `line.sato_mila.sun_night.1` | sun | yes | 119 | 53 | 99 |
| `line.sato_yuki.again5.1` | again | yes | 116 | 65 | 114 |
| `line.sato_yuki.again6.1` | again | yes | 26 | 19 | 29 |
| `line.sato_yuki.again6.3` | again | yes | 94 | 43 | 69 |
| `line.sato_yuki.again7.1` | again | yes | 91 | 44 | 88 |
| `line.sato_yuki.sun_cloudy.1` | sun | yes | 72 | 41 | 81 |
| `line.sato_yuki.sun_night.1` | sun | yes | 86 | 43 | 77 |
| `line.sorokin_oleg.again5.1` | again | yes | 119 | 54 | 117 |
| `line.sorokin_oleg.again6.2` | again | yes | 120 | 60 | 107 |
| `line.sorokin_oleg.again7.1` | again | yes | 110 | 61 | 107 |
| `line.sorokin_oleg.autumn_report.6` | quest |  | 189 | 82 | 166 |
| `line.sorokin_oleg.devils_stone.1` | other |  | 119 | 72 | 119 |
| `line.sorokin_oleg.falcon_after.1` | quest |  | 109 | 51 | 95 |
| `line.sorokin_oleg.falcon_cliff.1` | quest |  | 159 | 63 | 121 |
| `line.sorokin_oleg.falcon_cliff_hint.1` | quest |  | 108 | 44 | 78 |
| `line.sorokin_oleg.falcon_dusk.1` | quest |  | 117 | 58 | 102 |
| `line.sorokin_oleg.falcon_dusk_hint.1` | quest |  | 87 | 40 | 72 |
| `line.sorokin_oleg.falcon_tell.2` | quest |  | 44 | 20 | 32 |
| `line.sorokin_oleg.falcon_tell.4` | quest |  | 124 | 73 | 120 |
| `line.sorokin_oleg.sun_low.1` | sun | yes | 121 | 49 | 108 |
| `line.sorokin_oleg.sun_night.1` | sun | yes | 94 | 42 | 88 |
| `line.streamer.tq2_fortune_after.1` | quest |  | 128 | 58 | 110 |
| `line.streamer.tq2_fortune_ask.2` | quest |  | 79 | 41 | 67 |
| `line.streamer.tq2_fortune_ask.3` | quest |  | 168 | 60 | 141 |
| `line.streamer.tq2_fortune_ask.4` | quest |  | 164 | 76 | 130 |
| `line.streamer.tq2_fortune_eat.1` | quest |  | 119 | 50 | 90 |
| `line.streamer.tq2_fortune_legend.1` | quest |  | 120 | 53 | 120 |
| `line.streamer.tq2_fortune_night.1` | quest |  | 96 | 41 | 69 |
| `line.streamer.tq2_fortune_noshell.1` | quest |  | 130 | 52 | 99 |
| `line.streamer.tq2_fortune_pocket.1` | quest |  | 129 | 42 | 89 |
| `line.streamer.tq2_fortune_shell.1` | quest |  | 34 | 12 | 24 |
| `line.streamer.tq2_fortune_shell.3` | quest |  | 83 | 39 | 82 |
| `line.streamer.tq2_fortune_shell.4` | quest |  | 90 | 32 | 66 |
| `line.streamer.tq2_fortune_wait.1` | quest |  | 112 | 44 | 88 |
| `line.streamer.tq_request_after.1` | quest |  | 135 | 66 | 122 |
| `line.streamer.tq_request_ask.1` | quest |  | 105 | 42 | 78 |
| `line.streamer.tq_request_ask.2` | quest |  | 156 | 74 | 140 |
| `line.streamer.tq_request_ask.4` | quest |  | 156 | 85 | 174 |
| `line.streamer.tq_request_ask.5` | quest |  | 40 | 38 | 51 |
| `line.streamer.tq_request_evening.1` | quest |  | 100 | 43 | 94 |
| `line.streamer.tq_request_inlove.1` | quest |  | 113 | 57 | 98 |
| `line.streamer.tq_request_knows.1` | quest |  | 111 | 62 | 102 |
| `line.streamer.tq_request_nocard.1` | quest |  | 139 | 68 | 116 |
| `line.streamer.tq_request_sent.1` | quest |  | 151 | 62 | 150 |
| `line.streamer.tq_request_tell.1` | quest |  | 23 | 8 | 14 |
| `line.streamer.tq_request_tell.3` | quest |  | 139 | 63 | 95 |
| `line.streamer.tq_request_tell.4` | quest |  | 85 | 42 | 76 |
| `line.streamer.tq_request_wait.1` | quest |  | 131 | 73 | 120 |
| `line.streamer.tq_square_film.1` | other |  | 108 | 65 | 114 |
| `line.streamer.tq_water_chat.1` | other |  | 113 | 59 | 82 |
| `line.transport.attendant.hello.1` | other |  | 65 | 34 | 54 |
| `line.transport.attendant.hello.2` | other |  | 31 | 13 | 29 |
| `line.transport.attendant.hello.3` | other |  | 31 | 14 | 32 |
| `line.transport.attendant.help.1` | other |  | 47 | 25 | 38 |
| `line.transport.attendant.help.2` | other |  | 36 | 18 | 38 |
| `line.transport.attendant.help.3` | other |  | 53 | 25 | 44 |
| `line.transport.attendant.regular.1` | other |  | 43 | 31 | 41 |
| `line.transport.attendant.regular.2` | other |  | 61 | 27 | 44 |
| `line.transport.attendant.regular.3` | other |  | 53 | 25 | 38 |
| `line.transport.attendant.regular.4` | other |  | 38 | 24 | 39 |
| `line.transport.barista.hello.1` | other |  | 36 | 32 | 46 |
| `line.transport.barista.hello.2` | other |  | 54 | 19 | 49 |
| `line.transport.barista.hello.3` | other |  | 37 | 17 | 34 |
| `line.transport.barista.order.1` | other |  | 29 | 19 | 24 |
| `line.transport.barista.order.2` | other |  | 24 | 13 | 16 |
| `line.transport.barista.order.3` | other |  | 25 | 10 | 18 |
| `line.transport.ride.any.1` | other |  | 30 | 13 | 29 |
| `line.transport.ride.any.2` | other |  | 18 | 8 | 17 |
| `line.transport.ride.any.3` | other |  | 37 | 11 | 28 |
| `line.transport.ride.any.4` | other |  | 41 | 14 | 36 |
| `line.transport.ride.fog.1` | other |  | 44 | 17 | 30 |
| `line.transport.ride.fog.2` | other |  | 44 | 21 | 37 |
| `line.transport.ride.fog.3` | other |  | 32 | 15 | 21 |
| `line.transport.ride.fog.4` | other |  | 36 | 15 | 29 |
| `line.transport.ride.kid.1` | other |  | 33 | 12 | 20 |
| `line.transport.ride.kid.2` | other |  | 30 | 18 | 36 |
| `line.transport.ride.kid.3` | other |  | 27 | 14 | 25 |
| `line.transport.ride.kid.4` | other |  | 25 | 10 | 26 |
| `line.transport.ride.night.1` | other |  | 40 | 14 | 24 |
| `line.transport.ride.night.2` | other |  | 45 | 15 | 38 |
| `line.transport.ride.night.3` | other |  | 33 | 14 | 30 |
| `line.transport.ride.night.4` | other |  | 32 | 12 | 20 |
| `line.transport.ride.rain.1` | other |  | 30 | 16 | 22 |
| `line.transport.ride.rain.2` | other |  | 33 | 15 | 29 |
| `line.transport.ride.rain.3` | other |  | 36 | 13 | 30 |
| `line.transport.ride.rain.4` | other |  | 42 | 14 | 29 |
| `line.transport.ride.reply.1` | other |  | 6 | 3 | 4 |
| `line.transport.ride.reply.2` | other |  | 13 | 5 | 6 |
| `line.transport.ride.reply.3` | other |  | 17 | 5 | 14 |
| `line.transport.ride.reply.4` | other |  | 15 | 7 | 17 |
| `line.transport.ride.sea.1` | other |  | 31 | 18 | 33 |
| `line.transport.ride.sea.2` | other |  | 32 | 14 | 26 |
| `line.transport.ride.sea.3` | other |  | 39 | 16 | 32 |
| `line.transport.ride.sea.4` | other |  | 49 | 19 | 38 |
| `line.transport.view_academ_aton.1` | other |  | 77 | 38 | 75 |
| `line.transport.view_academ_zenit.1` | other |  | 57 | 19 | 41 |
| `line.transport.view_amber_mayak.1` | other |  | 62 | 20 | 40 |
| `line.transport.view_amber_zenit.1` | other |  | 91 | 28 | 75 |
| `line.transport.view_aton_academ.1` | other |  | 78 | 35 | 64 |
| `line.transport.view_horizon_zenit.1` | other |  | 53 | 17 | 40 |
| `line.transport.view_mayak_amber.1` | other |  | 80 | 23 | 45 |
| `line.transport.view_polar_zenit.1` | other |  | 59 | 18 | 43 |
| `line.transport.view_zenit_academ.1` | other |  | 72 | 26 | 54 |
| `line.transport.view_zenit_amber.1` | other |  | 34 | 15 | 32 |
| `line.transport.view_zenit_horizon.1` | other |  | 68 | 25 | 49 |
| `line.transport.view_zenit_polar.1` | other |  | 58 | 18 | 48 |
| `line.transport.wait.any.1` | other |  | 27 | 9 | 12 |
| `line.transport.wait.any.2` | other |  | 53 | 21 | 43 |
| `line.transport.wait.any.3` | other |  | 43 | 20 | 35 |
| `line.transport.wait.any.4` | other |  | 32 | 18 | 28 |
| `line.transport.wait.evening.1` | other |  | 13 | 9 | 14 |
| `line.transport.wait.evening.2` | other |  | 44 | 22 | 34 |
| `line.transport.wait.evening.3` | other |  | 16 | 8 | 19 |
| `line.transport.wait.evening.4` | other |  | 40 | 12 | 25 |
| `line.transport.wait.morning.1` | other |  | 34 | 13 | 32 |
| `line.transport.wait.morning.2` | other |  | 33 | 9 | 19 |
| `line.transport.wait.morning.3` | other |  | 45 | 24 | 37 |
| `line.transport.wait.morning.4` | other |  | 31 | 14 | 17 |
| `line.transport.wait.rain.1` | other |  | 40 | 17 | 24 |
| `line.transport.wait.rain.2` | other |  | 28 | 13 | 23 |
| `line.transport.wait.rain.3` | other |  | 34 | 19 | 29 |
| `line.transport.wait.rain.4` | other |  | 34 | 16 | 28 |
| `line.transport.wait.stopped.1` | other |  | 33 | 14 | 22 |
| `line.transport.wait.stopped.2` | other |  | 49 | 17 | 39 |
| `line.transport.wait.stopped.3` | other |  | 28 | 17 | 30 |
| `line.transport.wait.stopped.4` | other |  | 46 | 21 | 39 |
| `line.transport.wait.wind.1` | other |  | 34 | 15 | 29 |
| `line.transport.wait.wind.2` | other |  | 24 | 12 | 23 |
| `line.transport.wait.wind.3` | other |  | 47 | 19 | 37 |
| `line.transport.wait.wind.4` | other |  | 34 | 16 | 32 |
| `line.transport.wind_go.1` | other |  | 76 | 28 | 60 |
| `line.transport.wind_stop.1` | other |  | 123 | 66 | 123 |
| `line.valiev_rustam.again5.1` | again | yes | 97 | 54 | 98 |
| `line.valiev_rustam.again6.2` | again | yes | 86 | 40 | 87 |
| `line.valiev_rustam.again7.1` | again | yes | 108 | 38 | 92 |
| `line.valiev_rustam.sun_cloudy.1` | sun | yes | 112 | 43 | 94 |
| `line.valiev_rustam.sun_day.1` | sun | yes | 77 | 34 | 72 |
| `line.zotov_lev.again5.1` | again | yes | 122 | 47 | 111 |
| `line.zotov_lev.again6.2` | again | yes | 83 | 36 | 80 |
| `line.zotov_lev.again7.1` | again | yes | 116 | 48 | 115 |
| `line.zotov_lev.sun_cloudy.1` | sun | yes | 91 | 43 | 99 |
| `line.zotov_lev.sun_day.1` | sun | yes | 129 | 45 | 98 |
| `line.zotov_lev.tq2_chess_after.1` | quest |  | 163 | 78 | 149 |
| `line.zotov_lev.tq2_chess_ask.1` | quest |  | 89 | 44 | 88 |
| `line.zotov_lev.tq2_chess_ask.2` | quest |  | 193 | 75 | 146 |
| `line.zotov_lev.tq2_chess_ask.4` | quest |  | 174 | 84 | 129 |
| `line.zotov_lev.tq2_chess_cog.1` | quest |  | 130 | 60 | 136 |
| `line.zotov_lev.tq2_chess_galina.1` | quest |  | 136 | 69 | 107 |
| `line.zotov_lev.tq2_chess_late.1` | quest |  | 123 | 51 | 117 |
| `line.zotov_lev.tq2_chess_tell.2` | quest |  | 39 | 19 | 38 |
| `line.zotov_lev.tq2_chess_tell.3` | quest |  | 123 | 58 | 114 |
| `line.zotov_lev.tq2_chess_tell.4` | quest |  | 159 | 64 | 120 |
| `line.zotov_lev.tq2_chess_wait.1` | quest |  | 124 | 54 | 99 |
| `line.zotov_lev.tq2_science_after.1` | quest |  | 107 | 45 | 105 |
| `line.zotov_lev.tq2_science_before.1` | quest |  | 166 | 68 | 147 |
| `line.zotov_lev.tq2_science_clouds.1` | quest |  | 102 | 37 | 96 |
| `line.zotov_lev.tq2_science_patient.1` | quest |  | 118 | 41 | 106 |
| `line.zotov_lev.tq2_science_scope.1` | quest |  | 117 | 44 | 96 |
| `line.zotov_lev.tq2_science_tell.1` | quest |  | 54 | 23 | 41 |
| `line.zotov_lev.tq2_science_tell.3` | quest |  | 137 | 63 | 116 |
| `line.zotov_lev.tq2_science_tell.4` | quest |  | 209 | 71 | 148 |
| `line.zotov_lev.tq_log_after.1` | quest |  | 139 | 67 | 122 |
| `line.zotov_lev.tq_log_ask.1` | quest |  | 78 | 45 | 72 |
| `line.zotov_lev.tq_log_ask.2` | quest |  | 189 | 76 | 142 |
| `line.zotov_lev.tq_log_ask.4` | quest |  | 165 | 65 | 144 |
| `line.zotov_lev.tq_log_ask.5` | quest |  | 110 | 61 | 107 |
| `line.zotov_lev.tq_log_grey.1` | quest |  | 190 | 91 | 145 |
| `line.zotov_lev.tq_log_hands.1` | quest |  | 161 | 64 | 129 |
| `line.zotov_lev.tq_log_offended.1` | quest |  | 125 | 64 | 117 |
| `line.zotov_lev.tq_log_tell.1` | quest |  | 26 | 14 | 17 |
| `line.zotov_lev.tq_log_tell.3` | quest |  | 115 | 62 | 100 |
| `line.zotov_lev.tq_log_tell.4` | quest |  | 137 | 76 | 118 |
| `line.zotov_lev.tq_log_wait.1` | quest |  | 150 | 57 | 104 |
| `line.zotova_galina.again5.1` | again | yes | 158 | 61 | 109 |
| `line.zotova_galina.again6.2` | again | yes | 89 | 57 | 80 |
| `line.zotova_galina.again7.1` | again | yes | 110 | 52 | 93 |
| `line.zotova_galina.science_day_bell.1` | other |  | 105 | 59 | 111 |
| `line.zotova_galina.sun_cloudy.1` | sun | yes | 87 | 39 | 73 |
| `line.zotova_galina.sun_day.1` | sun | yes | 103 | 40 | 76 |
| `line.zotova_galina.tq2_chess_names.1` | other |  | 107 | 53 | 97 |
| `line.zotova_galina.tq2_science_aside.1` | aside |  | 130 | 61 | 111 |
| `line.zotova_galina.tq_log_window.1` | other |  | 148 | 74 | 107 |
| `line.zotova_galina.tq_quote_queue.1` | other |  | 147 | 62 | 109 |

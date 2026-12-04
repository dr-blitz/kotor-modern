# KOTOR 1 main-story checkpoint checklist

Release gate checklist for verifying that KOTOR 1 can be loaded, played through core story milestones, saved cleanly, and completed from Endar Spire to the Star Forge.

Every release candidate runs this list before shipping. A failure on any required main-story step blocks release.

## Checkpoints

| # | Arc / Planet | Key module(s) | Verification target | Status | Tested commit | Notes |
|---|---|---|---|---|---|---|
| 1 | Endar Spire | `end_m01aa`, `end_m01ab` | Character creation, bridge wake-up, escape pod cutscene to Taris | Pending | — | Initial prologue |
| 2 | Taris — Lower City & Sewers | `tar_m03aa`, `tar_m04aa`, `tar_m05aa` | Undercity gate, Sewers, Rancor encounter, Black Vulkar base | Pending | — | Save/load transition |
| 3 | Taris — Swoop Race | `tar_m03mg` (`tar_m03ad`) | Enter race via dialog, complete timed swoop run, win Bastila cutscene, escape Davik's estate | Pending | — | All 11 `SWMG_*` script routines implemented in PR #6 |
| 4 | Dantooine — Jedi Enclave | `danm13`, `danm14aa`, `danm15` | Council training, grove ruins, Star Map activation, travel to Ebon Hawk | Pending | — | Workbench / lightsabers |
| 5 | Tatooine — Dune Sea & Star Map | `tat_m17aa`, `tat_m18aa`, `tat_m20aa` | Swoop racing optional (`tat_m17mg`), Sand People enclave / Krayt dragon cave, Star Map | Pending | — | Secondary swoop track |
| 6 | Kashyyyk — Shadowlands & Star Map | `kas_m22aa`, `kas_m23aa`, `kas_m25aa` | Great Walkway lift, Freyyr / Bacca blade quest, Shadowlands Star Map | Pending | — | Alpha foliage + scripts |
| 7 | Manaan — Hrakert Rift & Star Map | `manm26ad`, `manm28aa`, `manm28ad` | Swoop racing (`manm26ae`), underwater suit walk, Kolto facility, Star Map | Pending | — | Trial cutscene |
| 8 | Korriban — Sith Academy & Star Map | `korr_m33aa`, `korr_m36aa`, `korr_m39aa` | Academy entry, Tomb of Naga Sadow Star Map, escape hangar | Pending | — | Force powers & combat |
| 9 | The Leviathan | `lev_m40aa`, `lev_m40ab`, `lev_m40ac` | Prison break (companion solo segment), bridge duel with Malak, Ebon Hawk escape turret (`turret`) | Pending | — | Turret minigame |
| 10 | Unknown World (Lehon) | `unk_m41aa`, `unk_m43aa`, `unk_m44aa` | Beach landing, Temple of the Ancients roof confrontation, Ebon Hawk repair | Pending | — | Late-game triggers |
| 11 | Star Forge & Endgame | `sta_m45aa`, `sta_m45ab`, `sta_m45ac`, `sta_m45ad` | Decks 1–3 combat waves, final duel with Darth Malak, ending movie & credits | Pending | — | Completion proof |

## Per-release sign-off log

| Release | Date | Tester | Result | Blocking issues found |
|---|---|---|---|---|
| `v0.2.0` (Phase 0) | Pending | — | Not yet recorded | — |

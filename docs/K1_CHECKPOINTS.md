# KOTOR 1 main-story checkpoint checklist

Release gate checklist for verifying that KOTOR 1 can be loaded, played through core story milestones, saved cleanly, and completed from Endar Spire to the Star Forge.

Every release candidate runs this list before shipping. A failure on any required main-story step blocks release.

## Checkpoints

| # | Arc / Planet | Key module(s) | Verification target | Status | Tested commit | Notes |
|---|---|---|---|---|---|---|
| 1 | Endar Spire | `end_m01aa`, `end_m01ab` | Character creation, bridge wake-up, escape pod cutscene to Taris | Automated load pass (manual pending) | `fb0703cda` | `end_m01ab` non-black (mean 132.52); `end_m01aa` intro fade load-verified (`LoadOnly`); full human playthrough pending |
| 2 | Taris — Lower City & Sewers | `tar_m03aa`, `tar_m04aa`, `tar_m05aa` | Undercity gate, Sewers, Rancor encounter, Black Vulkar base | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`tar_m03aa` 31.3, `tar_m04aa` 20.48, `tar_m05aa` 21.06) + Batch 2 post-save `warp tar_m03aa` target; manual playthrough pending |
| 3 | Taris — Swoop Race | `tar_m03mg` (`tar_m03ad`) | Enter race via dialog, complete timed swoop run, win Bastila cutscene, escape Davik's estate | Automated load pass (manual pending) | `fb0703cda` | `tar_m03ad` non-black (mean 70.05); `tar_m03mg` swoop minigame load-verified (`LoadOnly`); timed swoop/cutscene manual playthrough pending |
| 4 | Dantooine — Jedi Enclave | `danm13`, `danm14aa`, `danm15` | Council training, grove ruins, Star Map activation, travel to Ebon Hawk | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`danm13` 114.75, `danm14aa` 97.93, `danm15` 15.82); manual playthrough pending |
| 5 | Tatooine — Dune Sea & Star Map | `tat_m17aa`, `tat_m18aa`, `tat_m20aa` (`tat_m17mg`) | Swoop racing optional (`tat_m17mg`), Sand People enclave / Krayt dragon cave, Star Map | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`tat_m17aa` 123.59, `tat_m18aa` 163.99, `tat_m20aa` 71.35); `tat_m17mg` load-verified (`LoadOnly`); manual playthrough pending |
| 6 | Kashyyyk — Shadowlands & Star Map | `kas_m22aa`, `kas_m23aa`, `kas_m25aa` | Great Walkway lift, Freyyr / Bacca blade quest, Shadowlands Star Map | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`kas_m22aa` 25.7, `kas_m23aa` 29.61, `kas_m25aa` 31.46); manual playthrough pending |
| 7 | Manaan — Hrakert Rift & Star Map | `manm26ad`, `manm26ae`, `manm28aa`, `manm28ad` (`manm26mg`) | Swoop racing (`manm26mg`), underwater suit walk, Kolto facility, Star Map | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`manm26ad` 110.3, `manm26ae` 61.99, `manm28aa` 36.89, `manm28ad` 27.8); `manm26mg` load-verified (`LoadOnly`); manual playthrough pending |
| 8 | Korriban — Sith Academy & Star Map | `korr_m33aa`, `korr_m36aa`, `korr_m39aa` | Academy entry, Tomb of Naga Sadow Star Map, escape hangar | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`korr_m33aa` 46.68, `korr_m36aa` 67.13, `korr_m39aa` 16.97); manual playthrough pending |
| 9 | The Leviathan | `lev_m40aa`, `lev_m40ab`, `lev_m40ac`, `ebo_m40ad` | Prison break (companion solo segment), bridge duel with Malak, Ebon Hawk escape turret (`ebo_m40ad`) | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`lev_m40aa` 16.61, `lev_m40ab` 34.17, `lev_m40ac` 37.97); `ebo_m40ad` fade-locked OnEnter load-verified (`LoadOnly`); manual playthrough pending |
| 10 | Unknown World (Lehon) | `unk_m41aa`, `unk_m43aa`, `unk_m44aa` | Beach landing, Temple of the Ancients roof confrontation, Ebon Hawk repair | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`unk_m41aa` 136.27, `unk_m43aa` 93.17, `unk_m44aa` 20.53); manual playthrough pending |
| 11 | Star Forge & Endgame | `sta_m45aa`, `sta_m45ab`, `sta_m45ac`, `sta_m45ad` | Decks 1–3 combat waves, final duel with Darth Malak, ending movie & credits | Automated load pass (manual pending) | `fb0703cda` | Non-black 1280x720 captures (`sta_m45aa` 37.76, `sta_m45ab` 37.88, `sta_m45ac` 38.77, `sta_m45ad` 43.32) + Batch 2 `savegame 2 k1_checkpoint` durable slot after `sta_m45ad` (warps to `tar_m03aa`); manual playthrough pending |

## Per-release sign-off log

| Release | Date | Tester | Result | Blocking issues found |
|---|---|---|---|---|
| `v0.2.0` (Phase 0) | 2026-12-05 | Automated (`modern/test-k1-checkpoints.ps1` @ `fb0703cda`) | Automated 36/36 module pass (31 non-black 1280x720 captures, 5 LoadOnly intro/minigame/fade-locked modules, `savegame 2` durable slot); human full-playthrough pending | None in automated run; full manual playthrough pending |

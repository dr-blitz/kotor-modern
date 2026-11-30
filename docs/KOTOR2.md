# Running Knights of the Old Republic II

`engine.exe` decides KotOR from TSL by the install directory, not by a flag. `GameProbe`
(`src/libs/resource/gameprobe.cpp`) requires `chitin.key`, then:

- `streamwaves` and no `streamvoice`: KotOR
- `streamvoice` and no `streamwaves`: TSL
- neither or both: the process throws

A Steam or GOG TSL install is the folder that contains `swkotor2.exe` and `streamvoice`.

```powershell
.\build-x64\bin\engine.exe --game "D:\Games\Knights of the Old Republic II"
```

`shaderpack.erf` must be in the working directory (the build puts it beside `engine.exe`). Saves the engine
writes go under that install's `saves` directory; keep the working directory outside the game folder.

What follows the detected game:

- The display options, frame limiter and settings panel are engine-side and do not depend on the game.
- The outfit file is keyed by creature tag and sits next to `reone.cfg` in the working directory.
- Mod folders are mounted from `--modsdir` after the game's own resources. TSL's archive layout differs (extra
  RIMs, `streamvoice`), so a mod built from KotOR files will not resolve TSL resource names.
- Rendering options (PBR, modern lighting, shadows, post-processing) are not game specific.

KOTOR 2 starts and plays the early modules, but a full playthrough has not been signed off. Report problems
you find, preferably with `engine.log`.

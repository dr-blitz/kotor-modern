# Engine Options

Run `engine.exe --help` to print the current options. The engine reads `name=value` entries from
`reone.cfg` in its working directory. Command-line values override configuration values, which override the
defaults below. `--help` (or `-h`) prints the options and exits without loading the game.

| Option | Description | Default |
| --- | --- | --- |
| `game` | Path to the game directory | Current working directory |
| `root` | Further TSL content folder laid out like the game's; repeat it, later wins | None |
| `commands-file` | Run console commands from a file at startup | Empty |
| `dev` | Enable developer mode | `0` |
| `width`, `height` | Render width and height | `1024`, `768` |
| `winscale` | Window scale in percent | `100` |
| `fullscreen` | Enable fullscreen | `0` |
| `windowmode` | `windowed`, `borderless` or `fullscreen`; takes precedence over `fullscreen` | Follows `fullscreen` |
| `fov` | Gameplay camera vertical field of view; `0` uses the game default | `0` |
| `refresh` | Fullscreen refresh rate | `0` (desktop default) |
| `headless` | Do not show a window; for scripted runs | `0` |
| `vsync` | Enable vertical sync | `1` |
| `watermark` | Show the corner badge | `0` |
| `maxfps` | Frame-rate limit; `0` is unlimited, maximum is `1000` | `0` |
| `frametrace` | Write a Chrome trace of frame times to this path | Empty |
| `modsdir` | Root folder containing mod subfolders | `<game>/mods` |
| `modsfile` | Mod load-order file | `mods.json` beside `reone.cfg` |
| `fullresworld` | Render the 3D world at the display's full pixel resolution | `0` |
| `stretch` | Stretch the image to fill the window instead of preserving its aspect ratio | `0` |
| `wheelzoom` | Zoom the follow camera with the mouse wheel | `0` |
| `brightness` | Brightness, clamped to `0`-`100`; sets the gamma of the finished frame | `57` |
| `forcespeed` | Draw the Force Speed blur (TSL) | `1` |
| `grass` | Enable grass | `1` |
| `shadows` | Enable shadows | `1` |
| `softshadows` | Enable soft shadows | `1` |
| `particles` | Enable emitter particles | `1` |
| `pbr` | Enable physically based rendering | `1` |
| `lighting` | `0` classic lighting; `1` modern lighting, HDR and tone mapping | `0` |
| `bloom` | Enable bloom | `0` |
| `bloom-threshold` | Bloom threshold | `0.8` |
| `bloom_threshold` | Configuration spelling for the bloom threshold | `0.8` |
| `bloom-intensity` | Bloom intensity | `0.25` |
| `bloom_intensity` | Configuration spelling for bloom intensity | `0.25` |
| `ssao` | Screen-space ambient occlusion | `0` |
| `ssr` | Screen-space reflections | `0` |
| `fxaa` | Enable anti-aliasing | `1` |
| `sharpen` | Enable image sharpening | `1` |
| `taa` | Modern lighting temporal anti-aliasing; replaces FXAA when active | `1` |
| `render-scale` | Modern lighting internal render scale, clamped to `1.0`-`2.0` (configuration spelling `render_scale`) | `1` |
| `auto-exposure` | Modern lighting clamped auto-exposure (configuration spelling `auto_exposure`) | `1` |
| `rt-shadows` | Modern lighting ray-traced dynamic light shadows, DXR 1.1 (configuration spelling `rt_shadows`) | `0` |
| `rt-reflections` | Modern lighting selective ray-traced reflections, DXR 1.1 (configuration spelling `rt_reflections`) | `0` |
| `renderer` | Graphics backend: `opengl` or `vulkan` (probe/foundation) | `opengl` |
| `dlaa` | Enable DLAA; requires modern lighting, an RTX GPU and Streamline runtime DLLs | `0` |
| `exposure` | Modern lighting exposure in EV, from `-8` to `8` | `0` |
| `bakedlightstrength` | Modern lighting lightmap strength; must be non-negative | `1` |
| `materialdetail` | Detail normal strength, clamped to `0`-`2` | `1` |
| `ssgi` | Bounce-light strength, clamped to `0`-`2`; `0` disables it | `1` |
| `shadowsoftness` | Soft-shadow penumbra size, clamped to `0`-`4`; `0` disables it | `1` |
| `contactshadows` | Enable contact shadows | `1` |
| `saberlight` | Lightsaber point-light strength, clamped to `0`-`2`; `0` disables it | `1` |
| `parallax` | Parallax depth, clamped to `0`-`1`; `0` disables it | `0.5` |
| `subsurface` | Skin subsurface-scattering strength, clamped to `0`-`1`; `0` disables it | `0.5` |
| `debugvelocity` | Display the PBR velocity buffer instead of the rendered image | Off |
| `texquality` | Texture quality: `0` high, `1` medium, `2` low | `0` |
| `shadowres` | Shadow-map exponent from `-1` to `4`, corresponding to `512`-`16384` pixels | `1` (`2048`) |
| `anisofilter` | Anisotropic filtering: `0` off, `1` 2x, `2` 4x, `3` 8x, `4` 16x | `2` |
| `drawdist` | Object draw distance in meters | `64` |
| `guiscale` | GUI layout scale; must be finite and greater than zero | `1` |
| `guitextscale` | GUI text scale | `0.5` |
| `guidialogtextscale` | Dialog text scale | `0.6` |
| `guiborderscale` | GUI border scale | `1` |
| `guilistscale` | GUI list-row scale | `0.5` |
| `cursorscale` | Pointer scale, above `0` and at most `8` | `0.5` |
| `guiaspect` | Interface fit policy: `fit`, `stretch` or `fill` | `fit` |
| `guianchor` | Interface anchor: `center`, an edge or a corner | `center` |
| `hudsafe` | Keep HUD elements inside the interface box | `0` |
| `modernui` | Use the kotor-modern settings-panel theme | `1` |
| `musicvol`, `voicevol`, `soundvol`, `movievol` | Volume levels in percent | `85` each |
| `enveffects` | Enable environmental sound effects | `1` |
| `voices2d` | Number of 2D voices; half are used for streams | `24` |
| `voices3d` | Number of 3D voices | `16` |
| `envstreaming` | Reverb for streamed 3D sounds | `1` |
| `envnonstreaming` | Reverb for unstreamed 3D sounds | `1` |
| `logsev` | Log levels, see below | `info` |

### Developer Mode

Developer mode enables the warp button in the main menu, lets the V key toggle the first-person camera,
and lets the `+` and `-` keys change game speed. OpenGL errors and warnings from the driver are logged,
where it supports `KHR_debug`.

### Full-Resolution World and Stretch

`fullresworld=1` renders the 3D world at the display's full pixel resolution, which can improve sharpness on a
high-density display at additional GPU cost. The GUI continues to use the available window area.

In fullscreen, `stretch=0` preserves the render aspect ratio and centers the image, adding black bars where
needed. `stretch=1` fills the window by stretching the image.

### Log Levels

`logsev` sets how much each log channel writes, as entries separated by commas:

- A level on its own is the default for every channel, as in `logsev=debug`.
- `channel=level` gives one channel a level of its own, as in `logsev=info,script=trace`.
- A channel's level decides everything it writes, warnings and errors included, so `graphics=error` hides graphics warnings and `script=off` silences scripts.
- A channel on its own logs from trace. A later entry wins, and names match whatever their case.

Levels, from the most written to the least: `trace`, `debug`, `info`, `warn`, `error` and `off`. Without a level on its own, the default is `info`.

Channels: `global`, `resources`, `graphics`, `audio`, `gui`, `perception`, `conversation`, `combat` and `script`. The script channel logs script runs and the engine actions they call at debug, and every instruction at trace.

An entry the engine can't read is skipped, with a warning on the error stream and in the log saying why. That includes the numbers older configurations used for `logsev`. The `logch` channel mask is gone: a `logch` line in `reone.cfg` is ignored, and `--logch` on the command line is an unknown option.

`logsev` can be given only once in `reone.cfg`, so list every channel in that one value. A `--logsev` on the command line replaces the one in `reone.cfg`; the two aren't merged. On the command line, quote a spec that has spaces in it, as in `--logsev "warn, script=debug"`, or the part after the space is lost.

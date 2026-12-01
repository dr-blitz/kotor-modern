# Engine Options

Run `engine.exe --help` to print the current options. The engine reads `name=value` entries from
`reone.cfg` in its working directory. Command-line values override configuration values, which override the
defaults below. `--help` (or `-h`) prints the options and exits without loading the game.

| Option | Description | Default |
| --- | --- | --- |
| `game` | Path to the game directory | Current working directory |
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
| `guiaspect` | Interface fit policy: `fit`, `stretch` or `fill` | `fit` |
| `guianchor` | Interface anchor: `center`, an edge or a corner | `center` |
| `hudsafe` | Keep HUD elements inside the interface box | `0` |
| `modernui` | Use the kotor-modern settings-panel theme | `1` |
| `musicvol`, `voicevol`, `soundvol`, `movievol` | Volume levels in percent | `85` each |
| `forcesoftware` | Force software audio | `0` |
| `voices2d` | Number of 2D voices; half are used for streams | `24` |
| `voices3d` | Number of 3D voices | `16` |
| `envstreaming` | Reverb for streamed 3D sounds | `1` |
| `envnonstreaming` | Reverb for unstreamed 3D sounds | `1` |
| `logsev` | Minimum log severity: `0` debug, `1` info, `2` warning, `3` error, `4` none | `1` |
| `logch` | Channel bitmask for debug and info messages | `1` |

Warnings and errors are logged regardless of `logch`. Channel bits are: `1` general, `2` resources,
`4` verbose resources, `8` graphics, `16` audio, `32` GUI, `64` perception, `128` conversation,
`256` combat, `512` script, `1024` verbose script and `2048` very verbose script.

### Developer Mode

Developer mode enables the warp button in the main menu, lets the V key toggle the first-person camera,
and lets the `+` and `-` keys change game speed.

### Full-Resolution World and Stretch

`fullresworld=1` renders the 3D world at the display's full pixel resolution, which can improve sharpness on a
high-density display at additional GPU cost. The GUI continues to use the available window area.

In fullscreen, `stretch=0` preserves the render aspect ratio and centers the image, adding black bars where
needed. `stretch=1` fills the window by stretching the image.

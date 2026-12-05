# Media

Images used by the front-page README, captured at 1920x1080 with `modern\benchmark-suite.ps1` (profiles `classic`
and `showcase-taa`, i.e., `--taa 1 --auto-exposure 1`) and saved as JPEG.

| File | Scene and viewpoint |
|---|---|
| `hero.jpg` | `05-colour-bounce`, `a-hall`, `showcase-taa` (1600x900) |
| `shadows-*.jpg` | `01-outdoor-sun-shadows`, `a-ship-shadow` |
| `saber-*.jpg` | `02-dark-saber`, `a-corridor` |
| `face-*.jpg` | `03-face-closeup`, `b-three-quarter` |
| `relief-*.jpg` | `04-surface-relief`, `a-paving` |
| `bounce-*.jpg` | `05-colour-bounce`, `b-neon-bar` |
| `foliage-*.jpg` | `06-foliage-alpha`, `a-grass-field` |
| `particles-*.jpg` | `08-particles-force`, `a-lanterns-waterfall` |
| `k2-telos-*.jpg` | `12-k2-telos-citadel`, `a-grate-ramp` |

`docs/compare/` holds the full-resolution comparison viewer for the same 8 scenes (`classic` vs `showcase`, where
`showcase/` contains the `showcase-taa` captures).
To refresh both, run the suite, convert the PNGs from the run folder to JPEG with the same names, and rebuild
the viewer with `modern\benchmarks\build-report.ps1 -RunDir <folder> -OutputPath docs\compare\index.html`;
do not publish the run's `summary.json`, it records local paths.

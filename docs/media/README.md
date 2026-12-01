# Media

Images used by the front-page README, captured with `modern\benchmark-suite.ps1` (profiles `classic` and
`showcase`) and saved as JPEG.

| File | Scene and viewpoint |
|---|---|
| `hero.jpg` | `05-colour-bounce`, `a-hall`, showcase |
| `shadows-*.jpg` | `01-outdoor-sun-shadows`, `a-ship-shadow` |
| `saber-*.jpg` | `02-dark-saber`, `a-corridor` |
| `face-*.jpg` | `03-face-closeup`, `b-three-quarter` |
| `relief-*.jpg` | `04-surface-relief`, `a-paving` |
| `bounce-*.jpg` | `05-colour-bounce`, `b-neon-bar` |

`docs/compare/` holds the full-resolution comparison viewer for the same run (classic and showcase only).
To refresh both, run the suite, convert the PNGs from the run folder to JPEG with the same names, and rebuild
the viewer with `modern\benchmarks\build-report.ps1 -RunDir <folder> -OutputPath docs\compare\index.html`;
do not publish the run's `summary.json`, it records local paths.

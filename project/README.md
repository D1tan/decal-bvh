# Project source

These project-authored files are copied unchanged from the frozen scalability archive. [Hashes](source-manifest.json) match the source snapshots listed in the [measurement data](../assets/scalability-results.json). Git stores text with LF line endings; both original-byte and LF hashes are recorded.

| File | What to inspect |
|---|---|
| [S04DecalScaleScene.cpp](scene/S04DecalScaleScene.cpp) | Real decal components, remote wall grid, fixed camera route, scene overview and live HUD. |
| [S04DemoScene.cpp](scene/S04DemoScene.cpp) | Warmup/sampling, frame-ID matching, metric collection, lifecycle and mutation workloads. |
| [S04DemoScene.h](scene/S04DemoScene.h) | Scene state and interfaces shared by the scene and presentation code. |
| [S04DemoPresentation.cpp](scene/S04DemoPresentation.cpp) | Camera controls, frame history and presentation views. |
| [analyze.py](scripts/analyze.py) | Validate a completed run; compute wall-clock FPS and decal CPU work; check Mode2 oracle output. |
| [scalability.py](scripts/scalability.py) | Sequential five-size, two-mode, three-repeat experiment; alternate mode order and preserve run receipts. |
| [run.ps1](scripts/run.ps1) | Matched rendering settings, metric flags and process launch. |
| [plot_scalability.py](scripts/plot_scalability.py) | Check matched placements/settings, aggregate independent runs and generate the two plots. |

## Build context

The C++ files target the original `S04DecalDemo` project in UE 5.7.3. Its module setup, materials/maps and instrumented Renderer are required build inputs. The archived launcher and plot scripts retain their original checkout-relative paths and expect the complete experiment workspace. They are supplied for reviewing how the reported experiment was implemented.

The [Engine core excerpts](../code/core-excerpts.cpp) cover the BVH integration separately. The webpage's `app.js` controls presentation only.

## Check the public results

From this repository's root, run:

```sh
python project/summarize.py
```

This portable helper recomputes all ten summary rows from the 30 published run means and checks them against the published JSON. It uses only Python's standard library. CPU is the mean of run means; FPS is 1,000 divided by the mean wall-clock interval. Min/max values describe independent runs, not confidence intervals.

To analyze a completed raw run from the original project:

```sh
python project/scripts/analyze.py path/to/run-folder
```

That command reads the run's CSV/JSON inputs and writes its summary alongside them. Validation fails if samples, frame IDs, mode/count, resolution or required rendering settings do not match.

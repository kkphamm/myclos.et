# myclos.et

An interactive 3D virtual try-on project for exploring how clothing sizes drape on adjustable body shapes. This repository contains the [proposal website](index.html) and the native app for the **UC Berkeley CS184 Fall 2026 Final Project**.

A native fitting room built with C++17, OpenGL, GLFW, and Dear ImGui. Combine any of 13 tops with 11 bottoms, including skirts, trousers, and UNIQLO jorts, or try a piece on its own. Compare S/M/L on either adjustable fitting model and view the finished-garment chart in inches or centimeters. [Size charts and product sources](CATALOG.md)

![Trying on the Random Ribbed Tank Top](evidence/try-on.png)

## Build and launch

### macOS

Install CMake 3.24 or newer and the Xcode Command Line Tools. The first configure downloads and verifies the pinned dependencies. Subsequent builds use the local copies. To import new UNIQLO links, install Node.js 18 or newer and either Chrome or Microsoft Edge. For a Finder launch, the app also looks for Node in `/opt/homebrew/bin` and `/usr/local/bin`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
open build/mycloset.app
```

### Windows

Use Visual Studio 2022 with the Desktop development with C++ workload, CMake 3.24 or newer, and a graphics driver that supports OpenGL 3.3. The first configure also fetches the pinned GLEW archive. To import new UNIQLO links, use Node.js 18 or newer on `PATH` and either Chrome or Microsoft Edge.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\build\Release\mycloset.exe
```

Run the simulation checks with `ctest --test-dir build -C Release --output-on-failure`. To verify rendering and PNG capture, run `.\build\Release\mycloset.exe --capture build/windows-capture`.

Use `--slider-report DIRECTORY` to render both ends of the body measurement and arm lift sliders on both fitting figures. Each case includes front and side views at a fixed camera scale.

## Source layout

| Location | What lives here |
| --- | --- |
| [src/main.cpp](src/main.cpp) | Command-line options and app startup and shutdown |
| [src/ui/](src/ui/) | Fitting view, closet gallery, outfit picker, and fit controls |
| [src/viewer/](src/viewer/) | Session loop, preview cache, OpenGL renderer, and screenshot replay |
| [src/simulation/](src/simulation/) | Avatar geometry, garment patterns, cloth solver, and contact between the body and garments |
| [tools/bench.cpp](tools/bench.cpp) | Simulation benchmarks and consistency checks |
| [tests/fit_check.cpp](tests/fit_check.cpp) | Geometry checks for garment fit, measurement edits, and layered outfits |
| [tests/form_measurements.cpp](tests/form_measurements.cpp) | Independent tape measurements on the visible body mesh |

## One-minute walkthrough

1. Start with the Off White Random Ribbed Tank Top and Black Ultra Stretch Narrow Skirt. Use the **Top** and **Bottom** pickers in Try On to change either piece, or choose **None** to remove it. Each piece has its own size. Drag the figure to orbit. Scroll over the fitting view or use its − and + buttons to zoom. The inspector shows the selected piece’s measurements for S/M/L and links to the source.
2. Drag Waist from 74 to 88 cm. Use **Arm lift** under **Fitting model** to raise both arms up to 35° from their default pose. Watch the cloth move with the model. Select S and then L with the camera held in place.
3. Toggle **Relative stretch** to compare the same 0–30% color scale. Switch on **Wind** and change strength or direction.
4. Open **Closet**, select **Women** or **Men**, and pick a garment. It replaces the matching top or bottom and keeps the other piece on the model. Change **Fitting model** independently of the collection. Reopening the same collection reuses its previews. **Reset** returns to the opening scene.
5. Choose **Closet → Import link**, paste a UNIQLO US product link, and select **Fetch and try on**. For a new adult short-sleeve crew-neck tee, the app reads the storefront’s **Product Size** chart in centimeters, then drafts a regular or oversized model for S, M, and L. The mesh simulates fabric, wind, and stretch locally. The imported model uses the listing’s color, with graphic prints and details outside the published measurements approximated by the plain tee template. If a chart fails to load, **Enter measurements** accepts one row per size in back length, shoulder width, flat chest width, and sleeve length from center back order. Imported tees stay available for the session.

![Women's reference collection](evidence/store.png)

[Men’s closet](evidence/mens-closet.png) · [DRY-EX tee with Smart Ankle Pants](evidence/mens-try-on.png) · [Oversized tee with Wide Tapered Pants](evidence/oversized-outfit.png)

The fit comparison shows four outfits in M, then holds the masculine Classic form, trousers and camera fixed while the oversized tee changes from S to M to L. [Compare the cuts and sizes](evidence/fit-and-sizing.jpg)

Tab and Shift-Tab move keyboard focus. Space activates focused buttons. Use arrow keys on focused sliders. With the scene focused, A/D rotate the view and W/S adjust zoom.

## Verification and replay

Run from the implementation directory. The capture command renders the actual app through a hidden OpenGL window and writes seventeen PNGs to the chosen directory. It replays the body change, orbit, size switch, stretch and wind, the women's closet, the selected skirt, its cached previews, the men's closet and fitting, removing each layer, three tee-and-trouser combinations, arm lift, and demo mode. `demo-walk-a.png` and `demo-walk-b.png` show opposite ends of the stride, half a second apart. The capture and benchmark commands replace their named output files.

```sh
ctest --test-dir build --output-on-failure
build/mycloset_bench evidence/benchmark.csv
build/mycloset_form_check > evidence/form-measurements.csv
build/mycloset_fit_check --all > evidence/fit-check.csv
build/mycloset_fit_check --edits > evidence/fit-edits.csv
build/mycloset_fit_check --outfits > evidence/outfit-check.csv
build/mycloset.app/Contents/MacOS/mycloset --capture evidence
```

The fit report records four scenes in size M on each of the six fitting presets, including the oversized tee with Wide Tapered Pants. It writes one CSV row per garment layer and captures 72 images across front, side, and back views of the same simulated states with wind off.

```sh
mkdir -p build/fit-run
build/mycloset.app/Contents/MacOS/mycloset --fit-report build/fit-run > build/fit-run/fit-report.csv
```

Use `--hero-report` with a separate output directory for the reference outfits and fixed-height ONE PIECE tee size comparison.

The body tape measures the convex circumference of a horizontal mesh section and excludes the arms. High hip is midway between the waist and hip tape heights. The hem and chest measurements follow the cloth's actual edge and chest row. For trousers and shorts, the hem measurement sums both cuff openings. Hem tilt is average front hem height minus average back hem height in centimeters. The fold measure is the root-mean-square change in angle between neighboring triangles from the rest pattern, weighted by shared edge length and reported in degrees.

Shoulder gap is the maximum vertical clearance at the garment's supports. Minimum cloth clearance measures cloth vertices against body triangles. `nan` marks unavailable measurements, including hem ease for two-cuff garments. The mesh intersection tests also check cloth triangles between vertices.

The report includes the high-point shoulder to hem tape on the rest pattern and the draped top. Layered settling is measured after both garments and their mutual contact are resolved. The Mermaid waistband height is measured against the body's waist tape level.

### Fit parameters

The [fabric reference](FABRICS.md) lists the profile for each garment and shows how to capture cloth at rest and under wind.

- Set the tank strap widths and neckline depths, the AIRism hem rise, and the Mermaid flare and gathers in [`draftPanels`](src/simulation/pattern.cpp). The Mermaid skirt stays close through the thigh and flares near the knee.
- Set sleeve ease and jogger rise, taper, and cuff gathers in [`limb_patterns.cpp`](src/simulation/limb_patterns.cpp).
- Set lateral stretch and waistband strain limits in the spring setup in [`pattern.cpp`](src/simulation/pattern.cpp). Set damping and shoulder seating in [`cloth.cpp`](src/simulation/cloth.cpp).
- Keep the rest measurements in the [UNIQLO catalog](CATALOG.md). Fitting the waistband changes the worn circumference at the measured waist.

The CPU runner can also be built independently.

```sh
cmake -S . -B build-headless -DBUILD_VIEWER=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-headless --parallel
ctest --test-dir build-headless --output-on-failure
build-headless/mycloset_bench build-headless/benchmark.csv
```

## What runs

- Both fitting figures start in their authored Blender Studio A-pose. The arm lift rotates both arms at the shoulders. The viewer and cloth solver use the same adjustable skin surface, including the shoulders that support the straps. Body and cloth cast shadows on one another as the figure rotates. Measurement and pose edits carry the cloth and its velocity onto the changed body. [Fitting models](assets/AVATAR.md)
- Two garment panels share side-seam particles. The tank openings, strap widths and hem curves follow the individual styles. The bust ring measures twice the published flat chest width. Skirts use the published waist, hip and length. The T-shirts have sleeves sewn into both armholes. Dropped shoulders consume part of the published center-back-to-cuff length. Top lengths follow the fabric surface to the hem. Trousers and shorts split at a shared crotch and each inside leg seam uses the published inseam. The straight ankle trousers have a pressed leg crease, the wide tapered trousers carry more width through the knee, and the joggers gather above their cuffs. The chart checks exercise all 72 built-in style and size patterns.
- The CPU solver advances at 120 Hz. Hooke springs apply structural, shear, and bending forces to equal-mass particles. Damped Verlet integration is followed by five strain-limiting and body-contact passes. Tension-only constraints carry the fabric’s weight to its supports. The solver resolves contact at garment vertices, along edges, and at triangle centers. Free cloth retains damped momentum, and body contact slows the cloth as it slides. A spatial hash handles particle self-contact. Wind pressure depends on triangle orientation and varies with deterministic time-based gusts.
- The heatmap averages positive relative elongation on incident surface edges. It represents simulated strain. Point-contact approximations and attachment choices affect the readings, especially near straps and waistbands. Large deformations can still produce triangle intersections.
- When two pieces are worn, the top hangs outside the waistband. Contact around the waist and hips uses the current draped skirt or trousers, and cloth near the arms is constrained by the fitted figure. The two garments keep separate sizes and simulation histories.
- A background worker drapes the selected collection. OpenGL renders thumbnails on the main thread and refreshes them when the fitting model changes. The in-memory entries are scoped to the fitting model, five measurements, arm lift, and garment size. Each entry retains cloth positions and Verlet history. The store checks the configuration again before accepting a completed background job.

## Read the experiment

The CSVs in `evidence/` describe the original prototype. Use the fit report command to capture the current measurements and renders.

[benchmark.csv](evidence/benchmark.csv) contains the Random Ribbed Tank Top on Classic, Compact, and Tall bodies (indices 0–2) in S/M/L, and a waist-edit time series within the Classic/M run. The waist moves from 74 to 90 cm over one simulated second and holds for another second. Each series sample covers ten steps. The simulator uses no random generator for these cases.

Static cases settle when RMS vertex speed stays below 1 cm/s for 60 consecutive steps, with a six-second simulated-time cap. The CSV labels timeouts, reports mean wall-clock milliseconds per solver step, and records the nearest-rank p95 of vertex stretch. The regional p95 restricts this measure to cloth vertices between 55% and 74% of the current stature, excluding the shoulder attachments. To inspect a deliberately tight fit, use Tall with chest 112, waist 100, hips 120, and size S. Compare with L from the same view. The penetration columns measure remaining cloth vertices inside the collision field after projection, with a 0.01 mm reporting tolerance.

Independent measurements on the visible masculine Classic form give a 98.93 cm chest, 82.02 cm waist and 98.33 cm seat against settings of 99, 82 and 98 cm. On that form, the medium oversized tee is approximately 5 cm wider across the front at the chest than the regular medium tee. The medium wide trouser leg is about 18.3 cm across at knee height, compared with 14.8 cm for the ankle trouser. [Measured forms](evidence/form-measurements.csv) · [Silhouette and chart checks](tools/bench.cpp)

The independent fit check intersects garment triangles with the physical body mesh and checks for enclosed garment vertices. The archived prototype cleared 198 static fits across eleven styles in S/M/L on three presets for each model. Of these, 193 settled within six simulated seconds and five reached the time cap. All 230 archived frames sampled during measurement edits and wind also cleared the body. [Earlier fit comparison](evidence/fit-comparison.jpg) · [Static fits](evidence/fit-check.csv) · [Live measurement edits](evidence/fit-edits.csv)

The archived outfit check exercised 30 top–bottom combinations on both figures with independent clothing sizes. The current check loops over the built-in tops and bottoms. It checks both layers against the body and each other after dressing, under wind, and during a waist adjustment. [Archived outfit results](evidence/outfit-check.csv)

## Starting point

This AI-assisted prototype is the reproducible starting point for the CS184 project. The garment patterns, solver, application, and benchmark are prototype implementations. Product names, colors, and published dimensions are documented in the catalog. The application uses GLFW for the window and input and Dear ImGui for the controls. HW4 provided the conceptual background for cloth simulation. The team's work can build on this baseline through independent geometry and collision implementations, controlled comparisons, and interpretation of measured results.

[CS184 project requirements](https://cs184.eecs.berkeley.edu/fa26/project/) · [Course cloth material](https://cs184.eecs.berkeley.edu/fa26/hw/hw4/) · [GLFW](https://www.glfw.org/) · [Dear ImGui](https://github.com/ocornut/imgui)

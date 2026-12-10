# Charta

> *From paper to playable.*

**Charta is a C++17 / OpenGL engine that turns 2D and real-world data (OpenStreetMap / GeoJSON, TMX tilemaps, SVG floor plans, and photos of hand-drawn maps) into navigable 3D worlds. Those worlds run on a deterministic simulation that can be rewound, replayed and verified.** You feed it a map, a drawing or a photo. Then you play, simulate or script the result through the in-engine ImGui editor, Lua, or the header-only C++ cores.

[![CI/CD Pipeline](https://github.com/KrasForge/Charta/actions/workflows/ci.yml/badge.svg)](https://github.com/KrasForge/Charta/actions/workflows/ci.yml)
[![Unit Tests](https://github.com/KrasForge/Charta/actions/workflows/tests.yml/badge.svg)](https://github.com/KrasForge/Charta/actions/workflows/tests.yml)
[![CodeQL](https://github.com/KrasForge/Charta/actions/workflows/analysis.yml/badge.svg)](https://github.com/KrasForge/Charta/actions/workflows/analysis.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Release](https://img.shields.io/badge/release-v1.0.0-informational)](CHANGELOG.md)

[See It](#see-it) · [Quick Start](#quick-start) · [Architecture](#architecture) · [Verification](#capabilities--verification) · [Benchmarks](#benchmarks) · [Limits](#limits--non-goals) · [Docs](#documentation-references--license)

---

## See It

```text
$ g++ -std=c++17 -O2 -I src samples/vertical_slice_demo.cpp -o vertical_slice && ./vertical_slice
Imported neighborhood: 2 buildings, 2 roads, 1 regions.
Baked nav grid: 27 x 21 cells, 469 walkable.
Goal at (49.0, 37.0); spawned 200 agents.
After 2000 ticks: 199 of 200 agents reached the goal.
Rewound to tick 1000: 194 agents had arrived by then.
Replayed forward to tick 2000: 199 agents arrived (matches the first run: yes).
Done.
```

*This sample imports a GeoJSON neighborhood and bakes a nav grid from it. It then routes a 200-agent crowd over flow fields, rewinds to tick 1000 and replays, and the replay matches the first run exactly. It needs no GPU, no window and no dependencies. Source: [`samples/vertical_slice_demo.cpp`](samples/vertical_slice_demo.cpp), built on [`src/game/VerticalSlice.h`](src/game/VerticalSlice.h).*

The same pipeline runs **Doodlebound**: you draw a dungeon on paper, photograph it and play it in 3D ([concept](PHONE_GAME_CONCEPT.md), [design](PHONE_GAME_DESIGN.md)). The Android build of it is described in the [runbook](docs/ANDROID_DEMO_RUNBOOK.md). Testers receive the [handoff guide](docs/ANDROID_DEMO_HANDOFF.md) with a signed build, the [evidence index](docs/evidence/ANDROID_EVIDENCE_INDEX.md) tracks what has been verified, and emulator screenshots are in [`docs/evidence/`](docs/evidence/).

<details>
<summary>Contents</summary>

- [Why This Exists](#why-this-exists)
- [Quick Start](#quick-start)
- [Architecture](#architecture)
- [Capabilities & Verification](#capabilities--verification)
- [Benchmarks](#benchmarks)
- [Limits & Non-Goals](#limits--non-goals)
- [Testing](#testing)
- [Project Structure](#project-structure)
- [Roadmap](#roadmap)
- [Documentation, References & License](#documentation-references--license)

</details>

---

## Why This Exists

General-purpose engines are built around hand-authored levels. Turning a floor plan, an OSM extract or a sketch into a playable, navigable scene means writing a custom import pipeline. Getting that scene to replay bit-for-bit, so that runs can be rewound, verified or played over rollback netcode, is a second project on top. Charta makes both of these the core of the engine. Every importer produces the same `SceneDescription`. That description is loaded into a simulation that is a pure function of its inputs, with no clocks and no unseeded RNG, and each state is hashed. The trade-off: Charta is narrower than a general-purpose engine, and its renderer is a solid forward renderer, not a state-of-the-art one.

| Approach / Tool | Core Mechanism | Strength | Where `Charta` Differs |
| :--- | :--- | :--- | :--- |
| **General-purpose engines** (Godot, Unity, Unreal) | Hand-authored scenes in an editor; physics and simulation tied to wall-clock time | Mature tooling, rendering, platforms | Ships importers from data to world, plus a deterministic, digest-checked sim loop with rewind and replay |
| **Data-oriented ECS frameworks** (Bevy, EnTT, flecs) | Archetype or sparse-set ECS libraries | Fast entity storage, flexible composition | Has an archetype ECS too, and adds importers, navigation, crowds, a solver, rollback and an editor around it |
| **GIS / procedural city tools** | Static geometry generation from map data | Geographic fidelity | Its output can be simulated and played: walls, nav grids, spawns and agents |
| **`Charta`** | Data → `SceneDescription` → deterministic `DungeonGame` / crowd sim → digest | Capture-to-play, replay-verifiable runs | Narrower scope; forward renderer, not AAA |

The reasoning behind this direction is in [`EXPANSION_IDEAS.md`](EXPANSION_IDEAS.md).

---

## Quick Start

### Prerequisites

- A C++17 compiler (GCC 13 / Clang / MSVC 2022) and CMake 3.10+
- For the full engine build: OpenGL, X11 dev headers on Linux, and OpenAL (`sudo apt-get install libopenal-dev`)
- GLFW, GLAD, GLM, stb_image, Assimp, Bullet3, Dear ImGui, Lua and sol2 are fetched automatically with `FetchContent`
- Android only: JDK 17+, Android SDK 36, NDK 28.2.13676358 (see [`android/README.md`](android/README.md))

### Install / Run

```bash
git clone https://github.com/KrasForge/Charta.git && cd Charta

# Fastest path: header-only cores, no dependencies, no GPU
g++ -std=c++17 -O2 -I src samples/vertical_slice_demo.cpp -o vertical_slice && ./vertical_slice

# Full engine (renderer, physics, audio, editor)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

On Windows, add `-G "Visual Studio 17 2022"`. On macOS, add `-G Xcode`.

### Primary Interface(s)

```bash
# Headless samples (CMake targets)
cmake --build build --target sample_vertical_slice sample_doodle_runtime sample_benchmark_export
./build/sample_doodle_runtime
# Imported city: 1 buildings, 2 roads, 1 intersections
# Playable world: 1 wall boxes, 1 coin(s), exit=yes
# Solver: solvable=true par=175 reachableCoins=1/1
# After 1315 steps: player entity at (44.25, 43.58), coins 1/1, WON

# Android debug APK (arm64-v8a + x86_64)
cd android && ./gradlew --no-daemon :app:assembleDebug
```

The C++ API lives in the `IKore::` namespace. The header-only cores (`src/core/sim`, `src/world`, `src/game`, `src/cv`) can be included directly with `-I src`. Gameplay can also be scripted in Lua with hot reload ([`docs/SCRIPTING.md`](docs/SCRIPTING.md)).

<details>
<summary>Build targets, options, and environment variables</summary>

| Option / Target | Default | Description |
| :--- | :--- | :--- |
| `headless_tests` | — | Builds every headless unit test (CTest label `headless`) |
| `test_<name>` | — | One executable per test file in `tests/` |
| `sample_vertical_slice` | — | Import → nav → crowd → rewind → replay |
| `sample_doodle_runtime` | — | OSM → playable world → solver → ECS → scripted win |
| `sample_benchmark_export` | — | Captures FPS, frame time and memory; exports CSV + JSON |
| `perf_gate` | — | Ratio-normalized performance regression gate |
| `render_golden`, `render_skinned_golden` | — | EGL surfaceless golden-image renderers |
| `IKORE_RELEASE_VERSION` | `1.0.1-dev` | Version stamped into `ikore/Version.h`, packaging and the about screen |
| `CMAKE_BUILD_TYPE` | — | Use `Release` for representative timings |
| `DOODLEBOUND_KEYSTORE`, `DOODLEBOUND_KEY_ALIAS`, `DOODLEBOUND_STORE_PASSWORD`, `DOODLEBOUND_KEY_PASSWORD` | unset | Android release signing (release tasks fail without them) |
| `DOODLEBOUND_VERSION_CODE`, `DOODLEBOUND_VERSION_NAME` | unset | Android release identifier |

</details>

---

## Architecture

```mermaid
flowchart TD
    A["Capture: photo / OSM-GeoJSON / TMX / SVG"] --> B["CV + importers<br/>src/cv, src/world"]
    E["In-engine editor<br/>src/game/LevelEditor.h"] --> C
    B --> C["SceneDescription<br/>walls + EntitySpawns"]
    C -->|loadGame| D["DungeonGame / Crowd sim<br/>update(GameInput, dt)"]
    D --> S["Solver<br/>fairness, par"]
    D --> R["Rollback<br/>stateDigest, rewind"]
    D --> G["RenderData<br/>OpenGL / GLES3"]
    R --> V["Replay verification<br/>versus, leaderboards"]
```

* **Headless core and engine wiring:** the gameplay and pipeline logic lives in header-only modules that depend only on `std` (`DungeonGame.h`, `Solver.h`, `GeoJsonImporter.h`, `cv/*.h`). These modules don't use OpenGL, GLFW or ImGui, and they are unit-tested on their own. The renderer, Bullet, OpenAL and the ImGui editor are thin glue that drives them.
* **Deterministic simulation:** `update(GameInput, dt)` mutates plain data with no clocks and no RNG unless one is seeded. Floating-point state is quantized into a `stateDigest`. On the same platform, the same seed and inputs produce a bit-identical trajectory, which lets runs be rewound and verified.
* **Data-oriented ECS:** entities are stored in an archetype / SoA layout with generational handles and cache-friendly `view<...>().each()` iteration (`src/core/ecs`). Crowds, spawns and the editor inspector all run on it.
* **Capture pipeline:** a photo is rectified, vectorized, run through topology extraction and symbol / glyph recognition (`src/cv`), then turned into `EntitySpawn`s. A captured level is checked by the solver and auto-repaired if it can't be solved.
* **Rollback netcode:** clients predict, detect mispredictions through state digests, and re-simulate (`src/net`, `src/game/DoodleRollback.h`). Versus, FFA and co-op results are replays that are re-simulated and checked against a recorded digest, so a tampered run fails verification.

Deep-dive design notes: [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) and [`docs/DEVELOPER_ADD_A_MECHANIC.md`](docs/DEVELOPER_ADD_A_MECHANIC.md).

---

## Capabilities & Verification

* **World-from-data:** GeoJSON / OSM (region kinds, POIs and barriers become hazards, coins and walls), TMX tilemaps and SVG floor plans import into scenes with collision and navigation.
* **Photo-to-level CV:** glyph recognition reaches **97.9%** on the labeled split (141/144) and **99.2%** held-out. Both are gated by `test_glyph_corpus`.
* **Determinism:** the determinism fuzzer checks 500 seeds and finds no divergence. When a divergence is injected on purpose, it is shrunk to a minimal reproduction (seed 13, 5 steps).
* **Crowds and navigation:** nav-grid baking, A*, and flow-field agents on the ECS hot path. The vertical slice runs 200 agents with exact rewind and replay.
* **Multiplayer:** rollback netcode with desync detection and recovery. Versus, FFA, co-op, spectator mode, ghost races and tournaments are all verified by replay.
* **Content and authoring:** an in-engine level editor with live solver fairness checks, a procedural generator that uses the solver as an oracle, a campaign of fairness-validated levels and a deterministic weekly challenge.
* **Engine stack:** a forward renderer with PBR / IBL, cascaded and point shadows, SSAO, bloom, FXAA and GPU particles. Also skeletal animation (Assimp), Bullet3 physics, OpenAL 3D audio, Lua scripting with hot reload, and an ImGui editor.
* **Platforms:** Linux, Windows and macOS are all required CI gates. An Android GLES3 host (API 29–36, arm64-v8a / x86_64) gets an emulator smoke test in CI.

<details>
<summary>Full verification matrix (CI gates and representative tests)</summary>

| Capability / Module | Verified By | Notes |
| :--- | :--- | :--- |
| Full-engine build, 3 OSes | `.github/workflows/ci.yml` | Linux, Windows and macOS are all required; rolled up into **Build Status** |
| Headless unit suite | `.github/workflows/tests.yml` → `ctest -L headless` | About 150 `tests/test_*.cpp` files |
| Memory and UB safety | `.github/workflows/sanitizers.yml` | Same suite under ASan / UBSan, plus the soak harness (`test_soak`) |
| GL / audio runtime | `.github/workflows/gl-tests.yml` | Offscreen FBO render and readback under Xvfb |
| Rendering regressions | `.github/workflows/render-golden.yml` | EGL surfaceless render compared against `tools/golden/*.ppm` |
| Performance | `.github/workflows/perf.yml` → `tools/perf_gate.cpp` | Ratio-normalized against `tools/perf_baseline.csv`, +75% tolerance |
| Static analysis | `.github/workflows/analysis.yml` | CodeQL (C/C++, Python, Actions) |
| Docs structure and links | `.github/workflows/docs.yml` | Link checker skips fenced code blocks |
| Android | `.github/workflows/android-demo.yml` | Builds both ABIs, runs an emulator launch smoke and 10 pause/recreate cycles |
| Packaging | `.github/workflows/release.yml` | CPack per platform, signed GitHub Release, dry run on PRs |
| ECS | `tests/test_archetype_ecs.cpp`, `test_ecs_query.cpp`, `test_ecs_benchmark.cpp` | The benchmark exits non-zero if the archetype ECS isn't faster than the legacy model |
| Importers | `test_geojson_importer`, `test_city_osm_rich`, `test_tmx_importer`, `test_svg_floorplan` | |
| CV pipeline | `test_rectify`, `test_vectorize`, `test_topology`, `test_symbols`, `test_glyph_corpus`, `test_cv_robust` | Accuracy gate on a labeled corpus |
| Sim, rewind, determinism | `test_simulation`, `test_timeline`, `test_determinism`, `test_determinism_fuzz`, `test_crowd` | |
| Solver and fairness | `test_solver`, `test_fairness_gate`, `test_level_autorepair`, `test_level_gen` | |
| Netcode | `test_rollback`, `test_doodle_rollback`, `test_desync*`, `test_versus*`, `test_coop_shared_world` | |
| End-to-end slice | `test_vertical_slice` | Import → nav → crowd → rewind → replay |

</details>

---

## Benchmarks

Measured on an `Intel Xeon @ 2.10 GHz (4 vCPU), GCC 13.3, -O2 -DNDEBUG, single core` with:

```bash
g++ -std=c++17 -O2 -DNDEBUG -I src tests/test_ecs_benchmark.cpp -o ecs_bench && ./ecs_bench
```

Workload: `pos += vel * dt` over every entity for 50 frames. The checksums of the two models match.

| Workload / Metric | Legacy (`shared_ptr` + hash map per entity) | `Charta` archetype ECS | Notes |
| :--- | ---: | ---: | :--- |
| 100k entities: iteration | 168.1 ms (33.6 ns/update) | **6.1 ms (1.22 ns/update)** | 27.6× faster |
| 100k entities: memory | 41.2 MiB | **6.9 MiB** | 6.0× less |
| 1M entities: iteration | 2542.3 ms (50.9 ns/update) | **88.9 ms (1.78 ns/update)** | 28.6× faster |
| 1M entities: memory | 412.0 MiB | **61.8 MiB** | 6.7× less |

Absolute timings depend on the machine. Earlier runs on other hardware measured 40–60× speedups ([`docs/ECS_BENCHMARK.md`](docs/ECS_BENCHMARK.md)). The memory ratio holds steady across machines.

The CI performance gate (`./perf_gate --check tools/perf_baseline.csv`) reports each workload as a ratio to a fixed calibration loop, so its numbers carry across machines. On the hardware above, every metric came out at or below baseline (`fixed` −0.8%, `rng` −35.8%, `sim` −19.7%, `state_hash` +0.3%).

---

## Limits & Non-Goals

* **Determinism is scoped to the simulation cores and to one platform:** the bit-exact guarantees cover `DungeonGame`, the crowd sim, rollback and replay. They don't cover Bullet3 physics or the visual particle system, which aren't part of `stateDigest`. Digests are compared on the same platform, and bit-exact results across compilers or CPU architectures aren't claimed.
* **The capture vocabulary is fixed:** photo recognition reads a defined symbol and colour legend (green = start, blue = exit, yellow = coin, red = enemy, plus glyph digits for `@id` links). Arbitrary drawings aren't interpreted. Images are capped at 1024 × 1024, and level JSON over 1 MiB is rejected over JNI.
* **Android isn't signed off:** the APK builds for arm64-v8a and x86_64 and passes emulator smoke tests. Verification on physical devices and the final demo sign-off are still open ([acceptance checklist](docs/ANDROID_DEMO_ACCEPTANCE.md)).
* **The renderer is classic OpenGL:** it uses forward shading with OpenGL 3.3 core on desktop and GLES 3.0 on Android. There's no Vulkan, Metal or D3D12 backend, and no deferred or clustered lighting.
* **Not a general-purpose engine:** Charta doesn't try to compete with Godot or Unreal on asset pipelines, a visual scripting editor or console support. Its focus is world-from-data and deterministic simulation.

<details>
<summary>Naming, compatibility, and platform caveats</summary>

- The project was formerly called **IKore Engine**. The C++ namespace is still `IKore::`, the CMake project is `IKoreEngine`, and packages are named `IKoreEngine-<version>-<OS>`. The rebrand doesn't break source compatibility.
- macOS builds under Xcode 26 / clang 21 rely on a configure-time patch to sol2 v3.3.0's `optional<T&>` (#366).
- GL-, GLFW-, OpenAL- and Bullet-linked tests need a display or audio device. They are left out of the `headless` CTest label and run in `gl-tests.yml` under Xvfb.
- Android: API 29 is the minimum and API 36 the target. It requires OpenGL ES 3.0, and native libraries are 16 KB aligned (NDK r28 / AGP 8.13).

</details>

---

## Testing

```bash
# Fast: one header-only test, no dependencies
g++ -std=c++17 -I src tests/test_vertical_slice.cpp -o test_vertical_slice && ./test_vertical_slice

# Full headless suite through CMake / CTest
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target headless_tests -j
(cd build && ctest -L headless --output-on-failure)

# Performance gate
g++ -std=c++17 -O2 -I src tools/perf_gate.cpp -o perf_gate && ./perf_gate --check tools/perf_baseline.csv
```

On every push and PR, CI builds the full engine on Linux, Windows and macOS. It runs the headless suite as is and again under ASan / UBSan with a bounded soak, runs GL tests under Xvfb, and compares golden images bit-exactly against the committed PPMs. It also runs the perf gate, CodeQL and the docs link checks. The determinism fuzzer and the glyph-accuracy gate are part of the headless suite.

---

## Project Structure

```text
Charta/
├── src/
│   ├── core/ecs/     # archetype / SoA ECS, generational handles, views
│   ├── core/sim/     # fixed-step sim, timeline/rewind, crowd, Fixed, StateHash, data export
│   ├── world/        # GeoJSON/OSM, TMX, SVG importers; nav grid
│   ├── cv/           # rectify, vectorize, topology, symbol/glyph recognition
│   ├── game/         # DungeonGame, Solver, rollback, versus/co-op, editor, campaign, vertical slice
│   ├── net/          # rollback netcode, desync detection
│   ├── ai/           # behavior trees, steering/NPCs, LLM brain, quest/scene authoring
│   ├── render/       # PBR/IBL, shadow cascades, frame graph, particles, GLES profile
│   ├── ui/           # ImGui editor: inspector, hierarchy, console, HUD, menus, scaling
│   ├── scripting/    # Lua (sol2) bindings + hot reload
│   ├── audio/        # OpenAL 3D audio, streaming, ambient zones
│   └── shaders/      # GLSL
├── tests/            # ~150 test_*.cpp (headless + GL), built as CMake targets
├── samples/          # headless runnable demos (sample_* targets)
├── tools/            # perf_gate, golden-image renderers + committed baselines
├── android/          # Doodlebound GameActivity host (Gradle + NDK)
├── scripts/          # Android packaging / smoke / device-report scripts
├── assets/           # levels, models, textures, printable drawing kit
└── docs/             # architecture, guides, per-subsystem notes, Android evidence
```

---

## Roadmap

Release history is in [`CHANGELOG.md`](CHANGELOG.md). Current development is on the `1.0.1-dev` line.

* [ ] **Android device quality** (M30, [backlog](docs/ANDROID_DEMO_BACKLOG.md)): automated user journeys, real-photo capture qualification, frame-pacing and memory profiling, and a matrix of physical devices. This turns emulator-verified into phone-verified.
* [ ] **Android save and share** (M29): saved levels, drafts and progress persisted atomically, plus level sharing between phones and a paper-vs-3D comparison export.
* [ ] **Android demo handoff** (M31): a reproducibly configured signed APK, a recorded phone demonstration, an evidence index and the final sign-off.

---

## Documentation, References & License

* **Docs:** [Architecture map](docs/ARCHITECTURE.md) · [Developer guide: add a mechanic](docs/DEVELOPER_ADD_A_MECHANIC.md) · [Player guide](docs/PLAYER_GUIDE.md) · [Level format](docs/DOODLE_LEVEL_FORMAT.md) · [Scripting](docs/SCRIPTING.md) · [Android runbook](docs/ANDROID_DEMO_RUNBOOK.md) · per-subsystem notes in [`docs/`](docs/)
* **Direction:** [`EXPANSION_IDEAS.md`](EXPANSION_IDEAS.md), [`PHONE_GAME_CONCEPT.md`](PHONE_GAME_CONCEPT.md), [`PHONE_GAME_DESIGN.md`](PHONE_GAME_DESIGN.md)
* **References / Lineage:** GGPO-style rollback and input prediction (`src/net/Rollback.h`), flow-field crowd navigation built with one Dijkstra pass from the goal (`src/core/sim/Crowd.h`), and OpenStreetMap / GeoJSON as source data. Built on GLFW, GLAD, GLM, Dear ImGui, Bullet3, OpenAL, Assimp, stb_image, Lua and sol2.
* **Contributing:** issues and PRs are welcome. Add a headless test under `tests/` for new core logic, since the cores are designed to be tested without a GL context.
* **License:** Licensed under the [MIT License](LICENSE). © 2025 Ikey168.

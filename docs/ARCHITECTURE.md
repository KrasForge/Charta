# Architecture map

This is the mental model for Charta: how the pieces fit, why the simulation is
deterministic and replay-verifiable, and how CI enforces all of it. For extending gameplay see
[DEVELOPER_ADD_A_MECHANIC.md](DEVELOPER_ADD_A_MECHANIC.md); to play, see
[PLAYER_GUIDE.md](PLAYER_GUIDE.md).

## The zero-dependency `charta_core` + thin-host model

Every gameplay, capture, simulation, and networking system lives in **`charta_core`** — a lean,
zero-dependency C++17 library under `src/`:

- **Headless core (`charta_core`)** — `std`-only C++17 modules under `src/` (e.g.
  [`src/game/DungeonGame.h`](../src/game/DungeonGame.h),
  [`src/game/Solver.h`](../src/game/Solver.h),
  [`src/world/GeoJsonImporter.h`](../src/world/GeoJsonImporter.h),
  [`src/cv/Rectify.h`](../src/cv/Rectify.h)). It carries all rules and data with zero external
  library dependencies and is unit-tested in isolation across 120+ CTest targets.
- **Thin platform hosts** — the Android GLES3 GameActivity app (`android/`), optional WebAssembly
  bindings (`wasm/` + `web/`), and headless perf/soak CLI tools (`tools/perf_gate.cpp`,
  `tools/soak_extended.cpp`).

The payoff: risky logic (movement, collision, solvability, rollback, CV, wire codecs) compiles in
seconds and is exercised by fast headless + ASan/UBSan tests, while platform-specific UI/rendering
stays minimal and swappable.

## Determinism and replay-verifiability

The simulation is a pure function of its inputs. `DungeonGame::update(GameInput, dt)` mutates
plain data with no clocks, no unseeded RNG, and no floating-point nondeterminism beyond what
is quantized into the state digest:

- **Reproducible** — the same seed / input stream yields a byte-identical trajectory. The
  determinism fuzzer ([`src/game/DeterminismFuzz.h`](../src/game/DeterminismFuzz.h)) verifies this
  across hundreds of seeds and shrinks any divergence to a minimal reproduction.
- **Rewindable** — the rollback core ([`src/game/DoodleRollback.h`](../src/game/DoodleRollback.h))
  hashes each state (`stateDigest`) so clients can predict, detect mispredictions, and re-simulate.
- **Verifiable** — multiplayer results (Versus / FFA / co-op) and leaderboard runs are replays
  re-simulated and checked against a recorded digest (`DDL1:` / `DDG1:`), so tampered runs fail
  verification rather than being trusted.

The capture pipeline feeds this directly: a photo or map extract becomes a `SceneDescription`
(walls + `EntitySpawn`s), `loadGame` bakes it into a `DungeonGame`, and from there it runs on the
same deterministic loop — immediately solvable, playable, shareable, and replay-verifiable.

## Data flow, end to end

```
capture (photo / OSM / SVG / TMX)                 authoring (LevelEditor)
        |                                                   |
   CV / import  --> SceneDescription (walls + EntitySpawns) <--
                                |
                          loadGame()
                                |
                          DungeonGame  --update(GameInput, dt)-->  trajectory
                          /     |      \                              |
                    Solver   Rollback   RenderData                 digest
                  (fairness) (rewind)  (Android / Web)        (verify replays)
```

## Public helpers vs. internal `detail::`

Shared parsing and wire-format helpers are exposed cleanly as public APIs (`core/Json.h`,
`LevelFormat::hasValidLevelHeader`, `Solver::solverGridSize`, `LevelShare::base64UrlEncode` /
`base64UrlDecode`, `SoakRng`) so tests and platform hosts (`android/.../MobileRenderer.cpp`)
never reach into private `IKore::*::detail` namespaces.

## CI gate topology

Correctness is enforced by fast, zero-dependency workflows under `.github/workflows/`:

| Workflow | Gate |
| --- | --- |
| `ci.yml` | Zero-dep CMake build + full headless CTest suite on Linux, Windows, and macOS. |
| `tests.yml` | Headless unit-test suite (`ctest -L headless`). |
| `sanitizers.yml` | Same suite under AddressSanitizer + UndefinedBehaviorSanitizer + LeakSanitizer. |
| `perf.yml` | Ratio-normalized performance regression gate (`tools/perf_gate.cpp` vs. `tools/perf_baseline.csv`). |
| `soak-extended.yml` | Multi-seed long-session soak harness under ASan/UBSan (`tools/soak_extended.cpp`). |
| `android-demo.yml` | Builds Android APKs (`arm64-v8a` + `x86_64`) and runs emulator launch & lifecycle smoke tests. |
| `analysis.yml` | CodeQL static analysis (C/C++). |
| `docs.yml` | Documentation structure, guide presence, spell check, and internal link resolution. |

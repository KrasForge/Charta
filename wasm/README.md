# Charta WebAssembly Target (`wasm/`)

Standalone Emscripten / WebAssembly build target and JS/TS bindings for the zero-dependency C++17 `charta_core` engine.

## Exposed API

All functions live in the header-only C++17 facade [`charta_wasm_api.h`](./charta_wasm_api.h) and are exported through Emscripten Embind in [`charta_wasm.cpp`](./charta_wasm.cpp), wrapped ergonomically by [`charta.mjs`](./charta.mjs) (with TypeScript definitions in [`charta.d.ts`](./charta.d.ts)):

| Function / Class | Description |
| --- | --- |
| `verticalSliceSummary()` | Runs the deterministic `VerticalSlice` crowd-navigation, rewind, and replay pipeline and returns `{ ok, agents, ticks, rewindTick, arrived, rewoundArrived, replayedArrived, matches }`. |
| `solveLevelJson(levelJson)` | Parses a `LevelSpec`, converts via `DoodleScene::convert`, and validates solvability via `Solver::validateLevel`. Returns `{ ok, solvable, par, totalCoins, reachableCoins, exitReachable, unreachableObjectives }`. |
| `repairLevelJson(levelJson)` | Relocates unreachable coins/exit via `LevelRepair` and returns `{ ok, repaired, wasSolvable, nowSolvable, edits, par, levelJson }`. |
| `encodeShareCode(levelJson)` | Encodes level JSON into a content-addressed `DDL1:DD-...` share string. |
| `decodeShareCode(share)` | Verifies and decodes a `DDL1:` share string into `{ ok, code, levelJson }`. |
| `verifyGhostReplay(levelJson, ghostShare)` | Decodes a `DDG1:` ghost replay, verifies level binding, replays inputs deterministically, and returns `{ ok, valid, won, steps, clearTime, status, coinsCollected, totalCoins, levelCode, traceCode, stateDigest }`. |
| `photoRgbaToLevel(rgbaBytes, width, height)` | Runs the `PhotoLevel` rectification, symbol detection, wall vectorization, and solver pipeline on raw RGBA bytes (`Uint8Array` / `Uint8ClampedArray`). Returns `{ ok, levelJson, solvable, par, walls, symbols, totalCoins, reachableCoins, exitReachable }`. |
| `WasmDungeonSession` (`createSession`) | Stateful deterministic `DungeonGame` session with `loadFromLevelJson`, `step(moveX, moveZ, dt)`, `stateJson()`, `stateDigest()`, `status()`, and `dispose()`. |

## Building with Emscripten

Requires [emsdk](https://emscripten.org/docs/getting_started/downloads.html) activated in your shell (`source emsdk_env.sh`):

```bash
emcmake cmake -S wasm -B wasm/build -DCMAKE_BUILD_TYPE=Release
cmake --build wasm/build --parallel
```

This produces an ES6 module factory `createChartaModule` in `wasm/build/charta_wasm.mjs` alongside `wasm/build/charta_wasm.wasm`.

Run the Node.js ESM smoke test:

```bash
node wasm/smoke_test.mjs --wasm wasm/build/charta_wasm.mjs
```

## Native Bridge Verification (No emsdk Required)

When configured without Emscripten, `wasm/CMakeLists.txt` builds `test_wasm_bridge` natively against the exact same `charta_wasm_api.h` facade:

```bash
cmake -S wasm -B /tmp/charta-wasm-native -G Ninja
cmake --build /tmp/charta-wasm-native
ctest --test-dir /tmp/charta-wasm-native --output-on-failure
```

To verify exact `stateDigest` and `VerticalSlice` parity between native C++ and WASM:

```bash
/tmp/charta-wasm-native/test_wasm_bridge --parity-json > /tmp/native-parity.json
node wasm/smoke_test.mjs --wasm wasm/build/charta_wasm.mjs --parity-file /tmp/native-parity.json
```

## Usage from JS / TypeScript

```js
import { loadCharta } from './charta.mjs';

const charta = await loadCharta({ wasmModulePath: './build/charta_wasm.mjs' });

console.log(charta.verticalSliceSummary());

const session = charta.createSession(levelJson);
session.step(1, 0, 1 / 60);
console.log(session.status(), session.stateDigest(), session.state());
session.dispose();
```

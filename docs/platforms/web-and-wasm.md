---
type: platform
title: "Web and WebAssembly"
description: "The WebAssembly bindings of the library, the browser demo with its own JavaScript simulation, and how they are kept equal."
tags: ["wasm", "web", "emscripten", "javascript"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-945764e2467ecfbe11a98681
    resource: repo://.github/workflows/wasm.yml
  - id: openwiki-source-785f66efae8b1414240a4b5b
    resource: repo://web/dungeon_sim.mjs
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Web and WebAssembly

## WebAssembly

`wasm/charta_wasm_api.h` is a small set of functions over the library: solve, repair and share a level, turn a photo into
a level, check a replay, and play step by step. `charta_wasm.cpp` exports them with Emscripten and `charta.mjs` wraps
them for JavaScript. The list of functions is in [wasm/README.md](../../wasm/README.md).

```sh
emcmake cmake -S wasm -B wasm/build -DCMAKE_BUILD_TYPE=Release && cmake --build wasm/build
```

Without Emscripten the same folder builds a native test of the same functions, so most changes can be checked with a
normal compiler:

```sh
cmake -S wasm -B build-wasm-native && cmake --build build-wasm-native && ctest --test-dir build-wasm-native
```

CI builds both and compares their results, digests included.

## Browser demo

`web/` is a static page without a build step: `python3 -m http.server -d web 8080`. One can draw, solve, play and share
levels.

It looks for a WebAssembly build at `../wasm/dist/charta_wasm.mjs`. The build above writes to `wasm/build`, so copy it to
`wasm/dist` and serve the repository's root, not `web/`. Otherwise the page uses `web/dungeon_sim.mjs`, **a second version of the rules
written in JavaScript**. A change to `DungeonGame.h` or `Solver.h` has to be made there too. Its tests check the
JavaScript version by itself; nothing compares it with the C++ version for every level.

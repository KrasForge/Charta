---
type: guide
title: "Charta quickstart"
description: "What Charta is, how to build and test it, the parts of the repository, and which page answers which question."
tags: ["quickstart", "build", "cmake"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-d44494ef3e497fea81240ef8
    resource: repo://CMakeLists.txt
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Charta quickstart

Charta turns a photo of a drawn map, a GeoJSON extract, a TMX tile map or an SVG floor plan into a level that can be
played, solved, shared and replayed exactly. It is a C++17 library without dependencies (`charta_core`), an Android app
(**Doodlebound**), a browser demo, and a small server for shared levels and scores.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build -L headless --output-on-failure -j
```

Most of the library is in headers, so one test can also be built alone, without CMake:

```sh
g++ -std=c++17 -O2 -I src tests/test_vertical_slice.cpp -o vertical_slice && ./vertical_slice
```

The C++ namespace is `IKore`, the engine's older name.

## Parts

| Folder | Content |
| --- | --- |
| `src/` | the library: simulation, capture, importers, networking, data for rendering |
| `android/` | the app: Kotlin user interface, OpenGL ES renderer, a bridge to the library |
| `wasm/`, `web/` | bindings for WebAssembly, and a demo that also runs without them |
| `backend/` | a Cloudflare Worker for levels, replays and saves |
| `tools/`, `tests/` | performance gate and soak test; one program per test file |

## Where to go

| Question | Page |
| --- | --- |
| How do the parts fit together? | [Overview](architecture/overview.md) |
| What are the rules of the game? | [Dungeon game](simulation/dungeon-game.md) |
| Why can a run be replayed and checked? | [Determinism and rollback](simulation/determinism-and-rollback.md) |
| How does a photo or a map become a level? | [Capture and import](capture/photo-and-import.md) |
| Is a level solvable, and what is repaired? | [Solver and repair](levels/solver-and-repair.md) |
| How are levels and scores shared? | [Sharing and backend](levels/sharing-and-backend.md) |
| How do I build or release the app? | [Android](platforms/android.md) |
| How does the browser version work? | [Web and WebAssembly](platforms/web-and-wasm.md) |
| What does CI check? | [Tests and gates](testing/tests-and-gates.md) |
| How do I add a key, a trap, an enemy? | [Add a mechanic](workflows/add-a-mechanic.md) |

---
type: testing
title: "Tests and gates"
description: "The headless tests, the sanitizer, performance, soak, web and backend checks, and how to run each of them."
tags: ["tests", "ci", "performance", "sanitizers"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-0e6c37f5662fafa3c80b9b45
    resource: repo://.github/workflows/perf.yml
  - id: openwiki-source-d44494ef3e497fea81240ef8
    resource: repo://CMakeLists.txt
  - id: openwiki-source-1d2e68f52d7e250e413a4217
    resource: repo://tools/perf_gate.cpp
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Tests and gates

A test is one file, `tests/test_NAME.cpp`, with its own `main`. CMake finds it by its name; there is no list to update.
It fails by returning something other than 0.

```sh
ctest --test-dir build -L headless --output-on-failure -j
ctest --test-dir build -R test_solver
```

| Workflow | What it checks |
| --- | --- |
| `ci.yml` | build and tests on Linux, Windows and macOS |
| `tests.yml` | the headless tests |
| `sanitizers.yml` | the same tests with address and undefined-behaviour checks |
| `perf.yml` | no large slowdown against `tools/perf_baseline.csv` |
| `soak-extended.yml` | long runs with many seeds, weekly |
| `wasm.yml`, `web.yml`, `backend.yml` | bindings, browser demo, server |
| `android-demo.yml` | the app, and a smoke test on an emulator |
| `analysis.yml` | CodeQL |
| `docs.yml` | the links in the README, the guide for testers and this wiki |

## The performance gate

`perf_gate` measures each task as a multiple of a fixed loop, so that the baseline can be used on other machines. CI
allows 75 percent more. It finds a wrong algorithm, not a small loss. After a wanted change:

```sh
./build/perf_gate --emit > tools/perf_baseline.csv
```

# Doodlebound Studio — Zero-Install Web Demo

A static, zero-build-step HTML5 Canvas + ES Module playable demo for **Doodlebound / Charta Core**.

## Quick Start

Serve the `web/` directory with any static file server:

```bash
# Node.js
npx serve web

# or Python 3
python3 -m http.server -d web 8080
```

Then open <http://localhost:8080> (or the URL printed by `serve`).

## Features

- **Draw / Edit Mode**: Paint walls, place the Player (green), Exit portal (blue), Coins (yellow), Enemies (red), and Spike Hazards (orange/red) with click-drag painting, right-click erasing, Undo/Redo, Clear, Sample Levels, and Photo/PNG upload capture.
- **Live Solvability Badge**: Runs an exact grid BFS solver on every edit, showing Solvable / Unsolvable status, optimal par step count, and optional path preview.
- **Play Mode**: Smooth 60 Hz Canvas 2D top-down / 2.5D renderer with WASD / Arrow keys, on-screen touch D-pad, coin counter, step timer, Win/Lose overlay, and instant Reset (`R`).
- **Byte-Exact `DDL1:` Share Links**:
  - Content-addressed `DD-XXXXXXXXXXXXX` IDs using the exact FNV-1a 64-bit + Crockford Base32 + unpadded Base64URL wire format from `src/game/LevelShare.h`.
  - Canonical URL hash sharing (`#level=DDL1:...` and `#ghost=DDG1:...`) with automatic startup loading from `window.location.hash`.
- **Optional WASM Acceleration**: Automatically detects and loads `../wasm/dist/charta_wasm.mjs` when present, falling back transparently to a deterministic pure-JS `charta_core` simulation when run statically without a WASM build.

## Running Tests

Requires Node.js 22+ (no `npm install` needed):

```bash
node --test web/test/web_demo.test.mjs
```

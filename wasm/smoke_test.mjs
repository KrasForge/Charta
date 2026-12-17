import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

import { loadCharta } from './charta.mjs';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

// Canonical deterministic fixture matching wasm/test_wasm_bridge.cpp.
const CANONICAL_LEVEL_JSON =
  '{\n' +
  '  "format": "doodle-level",\n' +
  '  "version": 1,\n' +
  '  "wallHeight": 3,\n' +
  '  "wallThickness": 0.2,\n' +
  '  "walls": [\n' +
  '    {"polyline": [[-2, -2], [8, -2]]},\n' +
  '    {"polyline": [[-2, 2], [8, 2]]}\n' +
  '  ],\n' +
  '  "symbols": [\n' +
  '    {"type": "player", "x": 0, "z": 0, "yaw": 0},\n' +
  '    {"type": "coin", "x": 3, "z": 0, "yaw": 0},\n' +
  '    {"type": "exit", "x": 6, "z": 0, "yaw": 0}\n' +
  '  ]\n' +
  '}\n';

const BLOCKED_LEVEL_JSON = JSON.stringify({
  format: 'doodle-level',
  version: 1,
  wallHeight: 3,
  wallThickness: 0.2,
  walls: [
    {
      polyline: [
        [2, -1],
        [4, -1],
        [4, 1],
        [2, 1],
        [2, -1],
      ],
    },
  ],
  symbols: [
    { type: 'player', x: 0, z: 0, yaw: 0 },
    { type: 'coin', x: 3, z: 0, yaw: 0 },
    { type: 'exit', x: 0, z: 4, yaw: 0 },
  ],
});

const EXPECTED_NATIVE_DIGEST = 'f26456c57bb05670';
const EXPECTED_NATIVE_STEPS = 76;
const EXPECTED_LEVEL_CODE = 'DD-9CMMRT1F6VD47';
const CANONICAL_GHOST_SHARE =
  'DDG1:DD-9CMMRT1F6VD47:DG-8KNWCGG3CZKQD:ERERERERkT94AAAAAACAPwAAAAAAAIA_' +
  'AAAAAAAAgD8AAAAAAACAPwAAAAAAAIA_'.repeat(39) +
  'AAAAAAAAgD8AAAAA';

function parseArgs(argv) {
  let wasmPath = process.env.CHARTA_WASM_PATH || '';
  let parityFile = process.env.CHARTA_NATIVE_PARITY_FILE || '';
  for (let i = 0; i < argv.length; ++i) {
    const arg = argv[i];
    if (arg === '--wasm' && i + 1 < argv.length) {
      wasmPath = argv[++i];
    } else if (arg === '--parity-file' && i + 1 < argv.length) {
      parityFile = argv[++i];
    } else if (!arg.startsWith('-') && !wasmPath) {
      wasmPath = arg;
    }
  }
  if (!wasmPath) {
    const candidates = [
      path.join(__dirname, 'build', 'charta_wasm.mjs'),
      path.join(__dirname, 'charta_wasm.mjs'),
    ];
    wasmPath = candidates.find((p) => fs.existsSync(p)) ?? candidates[0];
  }
  return { wasmPath: path.resolve(wasmPath), parityFile: parityFile ? path.resolve(parityFile) : '' };
}

function makeSyntheticPhotoRgba(width, height) {
  const rgba = new Uint8Array(width * height * 4);
  // Dark background
  for (let i = 0; i < width * height; ++i) {
    rgba[i * 4 + 0] = 24;
    rgba[i * 4 + 1] = 26;
    rgba[i * 4 + 2] = 22;
    rgba[i * 4 + 3] = 255;
  }
  const paintRect = (x0, y0, w, h, r, g, b) => {
    for (let y = y0; y < y0 + h; ++y) {
      for (let x = x0; x < x0 + w; ++x) {
        if (x < 0 || y < 0 || x >= width || y >= height) continue;
        const off = (y * width + x) * 4;
        rgba[off + 0] = r;
        rgba[off + 1] = g;
        rgba[off + 2] = b;
        rgba[off + 3] = 255;
      }
    }
  };
  // Centered white paper sheet with inset colored symbols
  paintRect(20, 20, 120, 120, 255, 255, 255);
  paintRect(36, 36, 18, 18, 0, 200, 0);     // green -> player
  paintRect(104, 36, 18, 18, 220, 220, 0);  // yellow -> coin
  paintRect(104, 104, 18, 18, 0, 0, 220);   // blue -> exit
  return rgba;
}

async function main() {
  const { wasmPath, parityFile } = parseArgs(process.argv.slice(2));
  const nativeParity = parityFile ? JSON.parse(fs.readFileSync(parityFile, 'utf8')) : null;
  const levelJson = nativeParity ? nativeParity.levelJson : CANONICAL_LEVEL_JSON;

  const charta = await loadCharta({ wasmModulePath: pathToFileURL(wasmPath) });

  // 1. VerticalSlice deterministic summary
  const vs1 = charta.verticalSliceSummary();
  const vs2 = charta.verticalSliceSummary();
  assert.deepEqual(vs1, vs2, 'verticalSliceSummary must be deterministic');
  assert.equal(vs1.ok, true);
  assert.equal(vs1.agents, 16);
  assert.equal(vs1.arrived, 16);
  assert.equal(vs1.replayedArrived, 16);
  assert.ok(vs1.rewoundArrived <= vs1.arrived);
  assert.equal(vs1.matches, true);
  if (nativeParity) {
    assert.deepEqual(vs1, nativeParity.verticalSlice, 'verticalSliceSummary native/WASM parity');
  }

  // 2. Solver
  const solved = charta.solveLevelJson(levelJson);
  assert.equal(solved.ok, true);
  assert.equal(solved.solvable, true);
  assert.equal(solved.par, 10);
  assert.equal(solved.totalCoins, 1);
  assert.equal(solved.reachableCoins, 1);
  assert.equal(solved.exitReachable, true);
  if (nativeParity) {
    assert.deepEqual(solved, nativeParity.solve, 'solveLevelJson native/WASM parity');
  }
  assert.equal(charta.solveLevelJson('{bad json').ok, false);

  // 3. Level repair
  const blockedBefore = charta.solveLevelJson(BLOCKED_LEVEL_JSON);
  assert.equal(blockedBefore.ok, true);
  assert.equal(blockedBefore.solvable, false);
  const repaired = charta.repairLevelJson(BLOCKED_LEVEL_JSON);
  assert.equal(repaired.ok, true);
  assert.equal(repaired.repaired, true);
  assert.equal(repaired.nowSolvable, true);
  assert.ok(repaired.par > 0);
  const repairedSolve = charta.solveLevelJson(repaired.levelJson);
  assert.equal(repairedSolve.solvable, true);

  // 4. DDL1 share round-trip
  const share = charta.encodeShareCode(levelJson);
  assert.ok(share.startsWith(`DDL1:${EXPECTED_LEVEL_CODE}:`), `unexpected share code: ${share}`);
  if (nativeParity) {
    assert.equal(share, nativeParity.shareCode, 'encodeShareCode native/WASM parity');
  }
  const decoded = charta.decodeShareCode(share);
  assert.equal(decoded.ok, true);
  assert.equal(decoded.code, EXPECTED_LEVEL_CODE);
  assert.equal(decoded.levelJson, levelJson);
  const tamperedShare = share.slice(0, -1) + (share.endsWith('A') ? 'B' : 'A');
  assert.equal(charta.decodeShareCode(tamperedShare).ok, false);

  // 5. WasmDungeonSession stepping & stateDigest determinism + native parity
  const session = charta.createSession();
  assert.equal(session.isLoaded(), false);
  assert.equal(session.status(), 'unloaded');
  assert.equal(session.loadFromLevelJson(levelJson), true);
  assert.equal(session.isLoaded(), true);
  assert.equal(session.status(), 'playing');

  const dt = 1 / 60;
  let steps = 0;
  while (steps < 120 && session.step(1, 0, dt)) {
    ++steps;
  }
  assert.equal(steps, nativeParity ? nativeParity.sessionSteps : EXPECTED_NATIVE_STEPS);
  assert.equal(session.status(), 'won');
  const digest = session.stateDigest();
  assert.equal(
    digest,
    nativeParity ? nativeParity.sessionDigest : EXPECTED_NATIVE_DIGEST,
    'WasmDungeonSession stateDigest must match native C++ bit-for-bit'
  );
  const state = session.state();
  assert.equal(state.status, 'won');
  assert.equal(state.coinsCollected, 1);
  assert.equal(state.totalCoins, 1);
  assert.equal(state.stateDigest, digest);

  const twin = charta.createSession(levelJson);
  for (let i = 0; i < steps; ++i) {
    assert.equal(twin.step(1, 0, dt), true);
  }
  assert.equal(twin.stateDigest(), digest, 'independent sessions must produce identical digest');
  session.dispose();
  twin.dispose();

  // 6. Ghost replay verification (positive + tampered + native parity)
  const ghostShare = nativeParity?.ghostShare ?? CANONICAL_GHOST_SHARE;
  const ghostRes = charta.verifyGhostReplay(levelJson, ghostShare);
  assert.equal(ghostRes.ok, true);
  assert.equal(ghostRes.valid, true);
  assert.equal(ghostRes.won, true);
  assert.equal(ghostRes.steps, nativeParity ? nativeParity.sessionSteps : EXPECTED_NATIVE_STEPS);
  assert.equal(ghostRes.stateDigest, digest);
  if (nativeParity) {
    assert.deepEqual(ghostRes, nativeParity.ghost, 'verifyGhostReplay native/WASM parity');
  }
  assert.equal(charta.verifyGhostReplay(levelJson, 'DDG1:invalid:payload').ok, false);

  // 7. Photo RGBA pipeline
  const rgba = makeSyntheticPhotoRgba(160, 160);
  const photoRes = charta.photoRgbaToLevel(rgba, 160, 160);
  assert.equal(photoRes.ok, true);
  assert.ok(photoRes.symbols >= 3, `expected >= 3 detected symbols, got ${photoRes.symbols}`);
  assert.equal(photoRes.solvable, true);
  assert.ok(photoRes.par > 0);
  assert.equal(charta.photoRgbaToLevel(new Uint8Array(16), 160, 160).ok, false);

  console.log(
    `wasm smoke_test passed (digest=${digest}, steps=${steps}, verticalSlice.arrived=${vs1.arrived}, parity=${Boolean(nativeParity)})`
  );
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});

import test from 'node:test';
import assert from 'node:assert/strict';

import {
  MAX_WIRE_BYTES,
  base64UrlDecode,
  base64UrlEncode,
  decodeGhost,
  decodeShare,
  encodeCrockford32,
  encodeGhost,
  encodeShare,
  fnv1a64,
  formatShareHash,
  fromLevelJson,
  parseShareHash,
  peekGhostLevelCode,
  shareCodeFor,
  toLevelJson,
} from '../wire_codec.mjs';

import {
  GameStatus,
  SAMPLE_LEVELS,
  createDungeonGame,
  gridToLevelSpec,
  initWasm,
  levelSpecToGrid,
  parseAsciiGrid,
  photoRgbaToLevel,
  solveLevel,
} from '../dungeon_sim.mjs';

// Exact golden vectors produced by compiling src/game/{LevelFormat.h,LevelShare.h,GhostReplay.h}
// with g++ -std=c++20 against IKore::game::{toLevelJson,shareCodeFor,encodeShare,encodeGhost}.
const CPP_SAMPLE_SPEC = {
  wallHeight: 3,
  wallThickness: 0.2,
  walls: [{ polyline: [[0, 0], [6, 0], [6, 4]] }],
  symbols: [
    { type: 'player', x: 1, z: 1, yaw: 0 },
    { type: 'coin', x: 3, z: 2, yaw: 0 },
    { type: 'exit', x: 5, z: 3, yaw: 0 },
  ],
};

const CPP_GOLDEN_JSON =
  '{\n' +
  '  "format": "doodle-level",\n' +
  '  "version": 1,\n' +
  '  "wallHeight": 3,\n' +
  '  "wallThickness": 0.2,\n' +
  '  "walls": [\n' +
  '    {"polyline": [[0, 0], [6, 0], [6, 4]]}\n' +
  '  ],\n' +
  '  "symbols": [\n' +
  '    {"type": "player", "x": 1, "z": 1, "yaw": 0},\n' +
  '    {"type": "coin", "x": 3, "z": 2, "yaw": 0},\n' +
  '    {"type": "exit", "x": 5, "z": 3, "yaw": 0}\n' +
  '  ]\n' +
  '}\n';

const CPP_GOLDEN_CODE = 'DD-E6AX5ZVVMTD9X';
const CPP_GOLDEN_SHARE =
  'DDL1:DD-E6AX5ZVVMTD9X:ewogICJmb3JtYXQiOiAiZG9vZGxlLWxldmVsIiwKICAidmVyc2lvbiI6IDEsCiAgIndhbGxIZWlnaHQiOiAzLAogICJ3YWxsVGhpY2tuZXNzIjogMC4yLAogICJ3YWxscyI6IFsKICAgIHsicG9seWxpbmUiOiBbWzAsIDBdLCBbNiwgMF0sIFs2LCA0XV19CiAgXSwKICAic3ltYm9scyI6IFsKICAgIHsidHlwZSI6ICJwbGF5ZXIiLCAieCI6IDEsICJ6IjogMSwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImNvaW4iLCAieCI6IDMsICJ6IjogMiwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImV4aXQiLCAieCI6IDUsICJ6IjogMywgInlhdyI6IDB9CiAgXQp9Cg';

const CPP_GOLDEN_GHOST =
  'DDG1:DD-E6AX5ZVVMTD9X:DG-9BD297XTMWY17:ERERERERkT8CAAAAAACAPwAAAAAAAAAAAACAPw';

const CPP_EMPTY_SHARE = 'DDL1:DD-18S8FP1SST0W3:';

test('wire_codec: byte-exact parity with C++ LevelFormat.h & LevelShare.h', () => {
  const json = toLevelJson(CPP_SAMPLE_SPEC);
  assert.equal(json, CPP_GOLDEN_JSON);

  const code = shareCodeFor(json);
  assert.equal(code, CPP_GOLDEN_CODE);

  const share = encodeShare(json);
  assert.equal(share, CPP_GOLDEN_SHARE);

  const decoded = decodeShare(share);
  assert.equal(decoded.ok, true);
  assert.equal(decoded.code, CPP_GOLDEN_CODE);
  assert.equal(decoded.levelJson, CPP_GOLDEN_JSON);

  // Empty payload vector matches C++ exactly
  assert.equal(encodeShare(''), CPP_EMPTY_SHARE);
  const decodedEmpty = decodeShare(CPP_EMPTY_SHARE);
  assert.equal(decodedEmpty.ok, true);
  assert.equal(decodedEmpty.code, 'DD-18S8FP1SST0W3');
  assert.equal(decodedEmpty.levelJson, '');

  // Check FNV-1a 64-bit seed and Crockford base32 directly
  assert.equal(fnv1a64(''), 1469598103934665603n);
  assert.equal(encodeCrockford32(fnv1a64(''), 13), '18S8FP1SST0W3');
});

test('wire_codec: byte-exact parity with C++ GhostReplay.h (DDG1:)', () => {
  const trace = {
    dt: 1 / 60,
    inputs: [
      { moveX: 1.0, moveZ: 0.0 },
      { moveX: 0.0, moveZ: 1.0 },
    ],
  };
  const ghost = encodeGhost(CPP_GOLDEN_JSON, trace);
  assert.equal(ghost, CPP_GOLDEN_GHOST);
  assert.equal(peekGhostLevelCode(ghost), CPP_GOLDEN_CODE);

  const decoded = decodeGhost(ghost, CPP_GOLDEN_JSON);
  assert.equal(decoded.ok, true);
  assert.equal(decoded.levelCode, CPP_GOLDEN_CODE);
  assert.equal(decoded.traceCode, 'DG-9BD297XTMWY17');
  assert.equal(decoded.trace.inputs.length, 2);
  assert.ok(Math.abs(decoded.trace.dt - 1 / 60) < 1e-12);
  assert.deepEqual(decoded.trace.inputs[0], { moveX: 1, moveZ: 0 });
  assert.deepEqual(decoded.trace.inputs[1], { moveX: 0, moveZ: 1 });
});

test('wire_codec: base64url and decodeShare validation & 1 MiB limit', () => {
  // Base64url round-trip including UTF-8
  const utf8 = 'doodle-level ✓ 日本語 🚀';
  const b64 = base64UrlEncode(utf8);
  assert.ok(!b64.includes('=') && !b64.includes('+') && !b64.includes('/'));
  assert.equal(new TextDecoder().decode(base64UrlDecode(b64)), utf8);

  // Invalid base64url inputs
  assert.equal(base64UrlDecode('A'), null); // len % 4 === 1
  assert.equal(base64UrlDecode('ab=='), null); // padding disallowed
  assert.equal(base64UrlDecode('ab+c'), null); // standard base64 chars disallowed

  // Tampered checksum rejected
  const tampered = CPP_GOLDEN_SHARE.replace(CPP_GOLDEN_CODE, 'DD-0000000000000');
  assert.equal(decodeShare(tampered).ok, false);

  // Bad prefix rejected
  assert.equal(decodeShare('DDL2:DD-18S8FP1SST0W3:').ok, false);

  // Oversized payload > 1 MiB rejected
  const huge = 'DDL1:DD-0000000000000:' + 'A'.repeat(MAX_WIRE_BYTES + 16);
  const res = decodeShare(huge);
  assert.equal(res.ok, false);
  assert.match(res.error, /1 MiB/);
});

test('wire_codec: URL hash round-trip (#level=DDL1:... and #ghost=DDG1:...)', () => {
  const levelHash = formatShareHash({ level: CPP_GOLDEN_SHARE });
  assert.equal(levelHash, `#level=${CPP_GOLDEN_SHARE}`);

  const parsedLevel = parseShareHash(levelHash);
  assert.equal(parsedLevel.ok, true);
  assert.equal(parsedLevel.level.code, CPP_GOLDEN_CODE);
  assert.equal(parsedLevel.level.levelJson, CPP_GOLDEN_JSON);
  assert.equal(parsedLevel.ghost, null);

  const ghostHash = formatShareHash({ ghost: CPP_GOLDEN_GHOST });
  assert.equal(ghostHash, `#ghost=${CPP_GOLDEN_GHOST}`);
  const parsedGhost = parseShareHash(ghostHash);
  assert.equal(parsedGhost.ok, true);
  assert.equal(parsedGhost.level, null);
  assert.equal(parsedGhost.ghost.levelCode, CPP_GOLDEN_CODE);
  assert.equal(parsedGhost.ghost.trace.inputs.length, 2);

  // Combined level + ghost hash
  const bothHash = formatShareHash({ level: CPP_GOLDEN_SHARE, ghost: CPP_GOLDEN_GHOST });
  assert.equal(bothHash, `#level=${CPP_GOLDEN_SHARE}&ghost=${CPP_GOLDEN_GHOST}`);
  const parsedBoth = parseShareHash(`https://example.test/demo/${bothHash}`);
  assert.equal(parsedBoth.ok, true);
  assert.equal(parsedBoth.level.code, CPP_GOLDEN_CODE);
  assert.equal(parsedBoth.ghost.traceCode, 'DG-9BD297XTMWY17');

  // Mismatched ghost levelCode vs level rejected
  const mismatched = parseShareHash(`#level=${CPP_EMPTY_SHARE}&ghost=${CPP_GOLDEN_GHOST}`);
  assert.equal(mismatched.ok, false);

  // Malformed & oversized hashes rejected
  assert.equal(parseShareHash('').ok, false);
  assert.equal(parseShareHash('#').ok, false);
  assert.equal(parseShareHash('#level=not-a-valid-share').ok, false);
  assert.equal(parseShareHash('#foo=bar').ok, false);
  assert.equal(parseShareHash(`#level=${'A'.repeat(MAX_WIRE_BYTES + 32)}`).ok, false);
});

test('wire_codec: fromLevelJson parses doodle-level v1 schema', () => {
  const parsed = fromLevelJson(CPP_GOLDEN_JSON);
  assert.equal(parsed.ok, true);
  assert.equal(parsed.spec.walls.length, 1);
  assert.equal(parsed.spec.walls[0].polyline.length, 3);
  assert.equal(parsed.spec.symbols.length, 3);
  assert.equal(toLevelJson(parsed.spec), CPP_GOLDEN_JSON);

  assert.equal(fromLevelJson('not json').ok, false);
  assert.equal(fromLevelJson('{"format":"unknown","version":1}').ok, false);
});

test('dungeon_sim: BFS solver verifies solvable vs walled-off unsolvable levels', () => {
  // Every built-in sample level must be solvable
  for (const sample of SAMPLE_LEVELS) {
    const spec = gridToLevelSpec(sample.grid);
    const res = solveLevel(spec);
    assert.equal(res.solvable, true, `Sample "${sample.name}" should be solvable`);
    assert.ok(res.par > 0, `Sample "${sample.name}" should have positive par`);
    assert.equal(res.exitReachable, true);
    assert.equal(res.reachableCoins, res.totalCoins);
    assert.ok(res.path.length > 0);
  }

  // Walled-off exit -> unsolvable
  const walledOff = parseAsciiGrid([
    '########',
    '#P..#..#',
    '#...#.E#',
    '#...#..#',
    '########',
  ]);
  const walledRes = solveLevel(gridToLevelSpec(walledOff));
  assert.equal(walledRes.solvable, false);
  assert.equal(walledRes.exitReachable, false);

  // Unreachable coin -> unsolvable even if exit is reachable
  const trappedCoin = parseAsciiGrid([
    '########',
    '#P.E#C.#',
    '#...#..#',
    '########',
  ]);
  const coinRes = solveLevel(gridToLevelSpec(trappedCoin));
  assert.equal(coinRes.solvable, false);
  assert.equal(coinRes.exitReachable, true);
  assert.equal(coinRes.totalCoins, 1);
  assert.equal(coinRes.reachableCoins, 0);
});

test('dungeon_sim: gameplay win condition, wall collision, and hazard defeat', () => {
  // Simple corridor: Player at (1,1), Coin at (3,1), Exit at (5,1)
  const spec = {
    wallHeight: 3,
    wallThickness: 0.4,
    walls: [
      { polyline: [[0, 0], [6, 0]] },
      { polyline: [[0, 2], [6, 2]] },
    ],
    symbols: [
      { type: 'player', x: 1, z: 1, yaw: 0 },
      { type: 'coin', x: 3, z: 1, yaw: 0 },
      { type: 'exit', x: 5, z: 1, yaw: 0 },
    ],
  };

  const sim = createDungeonGame(spec);
  assert.equal(sim.status, GameStatus.Playing);
  assert.equal(sim.totalCoins, 1);

  // Push into top wall -> should remain clamped inside corridor (z > 0.4)
  for (let i = 0; i < 30; i += 1) {
    sim.update({ moveX: 0, moveZ: -1 }, 1 / 60);
  }
  assert.ok(sim.playerPosition.z > 0.4, 'Player must not tunnel through wall');

  // Move right to collect coin and reach exit
  for (let i = 0; i < 90 && sim.status === GameStatus.Playing; i += 1) {
    sim.update({ moveX: 1, moveZ: 0 }, 1 / 60);
  }
  assert.equal(sim.coinsCollected, 1);
  assert.equal(sim.status, GameStatus.Won);

  // Hazard defeat test
  const hazardSpec = {
    wallHeight: 3,
    wallThickness: 0.4,
    walls: [],
    symbols: [
      { type: 'player', x: 0, z: 0, yaw: 0 },
      { type: 'hazard', x: 1.5, z: 0, yaw: 0 },
      { type: 'exit', x: 5, z: 0, yaw: 0 },
    ],
  };
  const hSim = createDungeonGame(hazardSpec);
  for (let i = 0; i < 60 && hSim.status === GameStatus.Playing; i += 1) {
    hSim.update({ moveX: 1, moveZ: 0 }, 1 / 60);
  }
  assert.equal(hSim.status, GameStatus.Lost);
});

test('dungeon_sim: photoRgbaToLevel extracts walls, player, exit, coin from RGBA image', () => {
  const cols = 16;
  const rows = 12;
  const cellPx = 8;
  const w = cols * cellPx;
  const h = rows * cellPx;
  const rgba = new Uint8ClampedArray(w * h * 4);

  const fillCell = (c, r, R, G, B) => {
    for (let y = r * cellPx; y < (r + 1) * cellPx; y += 1) {
      for (let x = c * cellPx; x < (c + 1) * cellPx; x += 1) {
        const idx = (y * w + x) * 4;
        rgba[idx] = R;
        rgba[idx + 1] = G;
        rgba[idx + 2] = B;
        rgba[idx + 3] = 255;
      }
    }
  };

  // White paper background
  for (let r = 0; r < rows; r += 1) {
    for (let c = 0; c < cols; c += 1) {
      fillCell(c, r, 245, 245, 245);
    }
  }
  // Black border walls
  for (let c = 0; c < cols; c += 1) {
    fillCell(c, 0, 20, 20, 20);
    fillCell(c, rows - 1, 20, 20, 20);
  }
  for (let r = 0; r < rows; r += 1) {
    fillCell(0, r, 20, 20, 20);
    fillCell(cols - 1, r, 20, 20, 20);
  }
  // Green player, Yellow coin, Blue exit
  fillCell(2, 5, 30, 210, 60);
  fillCell(7, 5, 245, 210, 30);
  fillCell(13, 5, 35, 130, 245);

  const { spec, grid } = photoRgbaToLevel(rgba, w, h, { cols, rows });
  assert.equal(grid[5][2], 'player');
  assert.equal(grid[5][7], 'coin');
  assert.equal(grid[5][13], 'exit');
  assert.equal(grid[0][0], 'wall');

  const solved = solveLevel(spec);
  assert.equal(solved.solvable, true);
  assert.equal(solved.totalCoins, 1);

  // levelSpecToGrid round-trip preserves player & exit
  const rtGrid = levelSpecToGrid(spec, { cols, rows });
  assert.equal(rtGrid[5][2], 'player');
  assert.equal(rtGrid[5][13], 'exit');
});

test('dungeon_sim: initWasm falls back cleanly to pure JS when WASM artifact is absent', async () => {
  const result = await initWasm('../wasm/dist/does_not_exist.mjs');
  assert.equal(result.backend, 'js');
  assert.equal(result.wasm, null);
});

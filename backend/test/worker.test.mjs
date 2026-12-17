import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { describe, it } from 'node:test';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

import { D1Store, MemoryStore } from '../store.mjs';
import workerDefault, { createApp, getIsoWeekSchedule, parseIsoWeek } from '../worker.mjs';
import {
  MAX_LEVEL_BYTES,
  compareSavesLastWriterWins,
  deserializeSave,
  encodeGhostShare,
  encodeLevelShare,
  fnv1a64,
  frameSave,
  fromBase64Url,
  serializeSave,
  shareCodeFor,
  toBase64Url,
  validateFramedSave,
  validateGhostShare,
  validateLevelShare,
} from '../wire.mjs';

const __dirname = dirname(fileURLToPath(import.meta.url));
const SCHEMA_SQL = readFileSync(join(__dirname, '..', 'schema.sql'), 'utf8');

// ---------------------------------------------------------------------------
// Golden wire-format test vectors generated directly by charta_core C++ headers:
//   src/game/{LevelShare.h,GhostReplay.h,SaveSync.h,LevelFormat.h}
// ---------------------------------------------------------------------------
const CPP_VECTORS = {
  levelJson:
    '{\n  "format": "doodle-level",\n  "version": 1,\n  "wallHeight": 3,\n  "wallThickness": 0.2,\n' +
    '  "walls": [\n    {"polyline": [[10, 10], [40, 10], [40, 40], [10, 40], [10, 10]]}\n  ],\n' +
    '  "symbols": [\n' +
    '    {"type": "player", "x": 15, "z": 15, "yaw": 0},\n' +
    '    {"type": "exit", "x": 35, "z": 35, "yaw": 0},\n' +
    '    {"type": "coin", "x": 25, "z": 25, "yaw": 0},\n' +
    '    {"type": "enemy", "x": 30, "z": 20, "yaw": 1.5}\n' +
    '  ]\n}\n',
  levelCode: 'DD-E718JV0TT3AZJ',
  levelShare:
    'DDL1:DD-E718JV0TT3AZJ:ewogICJmb3JtYXQiOiAiZG9vZGxlLWxldmVsIiwKICAidmVyc2lvbiI6IDEsCiAgIndhbGxIZWlnaHQiOiAzLAogICJ3YWxsVGhpY2tuZXNzIjogMC4yLAogICJ3YWxscyI6IFsKICAgIHsicG9seWxpbmUiOiBbWzEwLCAxMF0sIFs0MCwgMTBdLCBbNDAsIDQwXSwgWzEwLCA0MF0sIFsxMCwgMTBdXX0KICBdLAogICJzeW1ib2xzIjogWwogICAgeyJ0eXBlIjogInBsYXllciIsICJ4IjogMTUsICJ6IjogMTUsICJ5YXciOiAwfSwKICAgIHsidHlwZSI6ICJleGl0IiwgIngiOiAzNSwgInoiOiAzNSwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImNvaW4iLCAieCI6IDI1LCAieiI6IDI1LCAieWF3IjogMH0sCiAgICB7InR5cGUiOiAiZW5lbXkiLCAieCI6IDMwLCAieiI6IDIwLCAieWF3IjogMS41fQogIF0KfQo',
  levelHash: '16394530738334182386',
  ghostTrace: {
    dt: 1 / 60,
    inputs: [
      { moveX: 1.0, moveZ: 0.0 },
      { moveX: 0.5, moveZ: -0.25 },
      { moveX: 0.0, moveZ: 1.0 },
      { moveX: -1.0, moveZ: 0.75 },
      { moveX: 0.25, moveZ: 0.25 },
    ],
  },
  ghostShare:
    'DDG1:DD-E718JV0TT3AZJ:DG-4E65AJCH24J73:ERERERERkT8FAAAAAACAPwAAAAAAAAA_AACAvgAAAAAAAIA_AACAvwAAQD8AAIA-AACAPg',
  ghostTraceCode: 'DG-4E65AJCH24J73',
  ghostTicks: 5,
  saveAFramed:
    'IKSAVE1 9209756137752142796\nsave 2\nprofile QWRhIExvdmVsYWNl\nclock 42\n' +
    'setting YXVkaW8ubWFzdGVy MC44\nsetting dWkubGFuZ3VhZ2U ZW4gR0I\n' +
    'progress d29ybGQxL2xldmVsMQ 2 9800\nprogress d29ybGQxL2xldmVsMw 3 15200\n' +
    'level DDL1:DD-E718JV0TT3AZJ:ewogICJmb3JtYXQiOiAiZG9vZGxlLWxldmVsIiwKICAidmVyc2lvbiI6IDEsCiAgIndhbGxIZWlnaHQiOiAzLAogICJ3YWxsVGhpY2tuZXNzIjogMC4yLAogICJ3YWxscyI6IFsKICAgIHsicG9seWxpbmUiOiBbWzEwLCAxMF0sIFs0MCwgMTBdLCBbNDAsIDQwXSwgWzEwLCA0MF0sIFsxMCwgMTBdXX0KICBdLAogICJzeW1ib2xzIjogWwogICAgeyJ0eXBlIjogInBsYXllciIsICJ4IjogMTUsICJ6IjogMTUsICJ5YXciOiAwfSwKICAgIHsidHlwZSI6ICJleGl0IiwgIngiOiAzNSwgInoiOiAzNSwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImNvaW4iLCAieCI6IDI1LCAieiI6IDI1LCAieWF3IjogMH0sCiAgICB7InR5cGUiOiAiZW5lbXkiLCAieCI6IDMwLCAieiI6IDIwLCAieWF3IjogMS41fQogIF0KfQo\n',
  saveAChecksum: '9209756137752142796',
  tieAFramed:
    'IKSAVE1 9157049751941169269\nsave 2\nprofile QWRhIExvdmVsYWNl\nclock 7\n' +
    'setting YXVkaW8ubWFzdGVy MC44\nsetting dWkubGFuZ3VhZ2U ZW4gR0I\n' +
    'progress d29ybGQxL2xldmVsMQ 2 9800\nprogress d29ybGQxL2xldmVsMw 3 15200\n' +
    'level DDL1:DD-E718JV0TT3AZJ:ewogICJmb3JtYXQiOiAiZG9vZGxlLWxldmVsIiwKICAidmVyc2lvbiI6IDEsCiAgIndhbGxIZWlnaHQiOiAzLAogICJ3YWxsVGhpY2tuZXNzIjogMC4yLAogICJ3YWxscyI6IFsKICAgIHsicG9seWxpbmUiOiBbWzEwLCAxMF0sIFs0MCwgMTBdLCBbNDAsIDQwXSwgWzEwLCA0MF0sIFsxMCwgMTBdXX0KICBdLAogICJzeW1ib2xzIjogWwogICAgeyJ0eXBlIjogInBsYXllciIsICJ4IjogMTUsICJ6IjogMTUsICJ5YXciOiAwfSwKICAgIHsidHlwZSI6ICJleGl0IiwgIngiOiAzNSwgInoiOiAzNSwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImNvaW4iLCAieCI6IDI1LCAieiI6IDI1LCAieWF3IjogMH0sCiAgICB7InR5cGUiOiAiZW5lbXkiLCAieCI6IDMwLCAieiI6IDIwLCAieWF3IjogMS41fQogIF0KfQo\n',
  tieBFramed:
    'IKSAVE1 13957181027657834998\nsave 2\nprofile R3JhY2UgSG9wcGVy\nclock 7\n' +
    'setting YXVkaW8ubWFzdGVy MC44\nsetting dWkubGFuZ3VhZ2U ZW4gR0I\n' +
    'progress d29ybGQxL2xldmVsMQ 2 9800\nprogress d29ybGQxL2xldmVsMw 3 15200\n' +
    'level DDL1:DD-E718JV0TT3AZJ:ewogICJmb3JtYXQiOiAiZG9vZGxlLWxldmVsIiwKICAidmVyc2lvbiI6IDEsCiAgIndhbGxIZWlnaHQiOiAzLAogICJ3YWxsVGhpY2tuZXNzIjogMC4yLAogICJ3YWxscyI6IFsKICAgIHsicG9seWxpbmUiOiBbWzEwLCAxMF0sIFs0MCwgMTBdLCBbNDAsIDQwXSwgWzEwLCA0MF0sIFsxMCwgMTBdXX0KICBdLAogICJzeW1ib2xzIjogWwogICAgeyJ0eXBlIjogInBsYXllciIsICJ4IjogMTUsICJ6IjogMTUsICJ5YXciOiAwfSwKICAgIHsidHlwZSI6ICJleGl0IiwgIngiOiAzNSwgInoiOiAzNSwgInlhdyI6IDB9LAogICAgeyJ0eXBlIjogImNvaW4iLCAieCI6IDI1LCAieiI6IDI1LCAieWF3IjogMH0sCiAgICB7InR5cGUiOiAiZW5lbXkiLCAieCI6IDMwLCAieiI6IDIwLCAieWF3IjogMS41fQogIF0KfQo\n',
  tieWinnerProfile: 'Grace Hopper',
  tieSourceAB: 'remote',
  tieSourceBA: 'local',
  v1Framed:
    'IKSAVE1 15851419976034221700\nsave 1\nprofile R3JhY2U\nprogress dzEvbDE 3\nsetting YXVkaW8ubWFzdGVy MS4w\n',
  v1CanonicalHash: '580803911077746591',
};

function makeLevel(id, extra = {}) {
  return JSON.stringify({
    format: 'doodle-level',
    version: 1,
    wallHeight: 3,
    wallThickness: 0.2,
    walls: [{ polyline: [[0, 0], [30 + id, 0], [30 + id, 30], [0, 30], [0, 0]] }],
    symbols: [
      { type: 'player', x: 5, z: 5, yaw: 0 },
      { type: 'coin', x: 10 + id, z: 15, yaw: 0 },
      { type: 'exit', x: 25 + id, z: 25, yaw: 0 },
    ],
    ...extra,
  });
}

function makeGhost(levelCodeOrJson, ticks, dt = 1 / 60) {
  const inputs = [];
  for (let i = 0; i < ticks; i++) {
    inputs.push({ moveX: (i % 3) - 1, moveZ: 1.0 });
  }
  return encodeGhostShare(levelCodeOrJson, { dt, inputs });
}

function makeFramedSave({ profile = 'Player', updatedAt = 1n, settings = {}, progress = {} } = {}) {
  const body = serializeSave({ version: 2, profile, updatedAt, settings, progress });
  return frameSave(body);
}

async function req(app, method, path, body = undefined, headers = {}) {
  const init = { method, headers: { ...headers } };
  if (body !== undefined) {
    if (typeof body === 'string') {
      init.body = body;
      if (!init.headers['content-type'] && !init.headers['Content-Type']) {
        init.headers['content-type'] = 'text/plain; charset=utf-8';
      }
    } else {
      init.body = JSON.stringify(body);
      init.headers['content-type'] = 'application/json';
    }
  }
  const response = await app.fetch(new Request(`https://ugc.charta.test${path}`, init));
  const text = await response.text();
  let json = null;
  try {
    json = text ? JSON.parse(text) : null;
  } catch {
    json = null;
  }
  return { status: response.status, headers: response.headers, text, json };
}

// Lightweight Cloudflare D1Database adapter backed by Node 22's built-in node:sqlite
// so D1Store + schema.sql are exercised against real SQLite with zero external deps.
let DatabaseSync = null;
try {
  ({ DatabaseSync } = await import('node:sqlite'));
} catch {
  DatabaseSync = null;
}

function createSqliteD1Binding() {
  const db = new DatabaseSync(':memory:');
  db.exec(SCHEMA_SQL);
  return {
    prepare(sql) {
      const stmt = db.prepare(sql);
      let bound = [];
      const handle = {
        bind(...params) {
          bound = params;
          return handle;
        },
        async first() {
          const row = stmt.get(...bound);
          return row === undefined ? null : row;
        },
        async all() {
          return { results: stmt.all(...bound), success: true };
        },
        async run() {
          const info = stmt.run(...bound);
          return { success: true, meta: { changes: Number(info.changes ?? 0) } };
        },
      };
      return handle;
    },
  };
}

// ===========================================================================
// 1. Byte-for-byte wire format parity with C++ charta_core
// ===========================================================================

describe('wire.mjs byte-for-byte parity with charta_core C++ headers', () => {
  it('matches LevelShare.h FNV-1a 64-bit, Crockford32, base64url, and DDL1: encoding', () => {
    assert.equal(fnv1a64(CPP_VECTORS.levelJson).toString(), CPP_VECTORS.levelHash);
    assert.equal(shareCodeFor(CPP_VECTORS.levelJson), CPP_VECTORS.levelCode);
    assert.equal(encodeLevelShare(CPP_VECTORS.levelJson), CPP_VECTORS.levelShare);

    const validated = validateLevelShare(CPP_VECTORS.levelShare);
    assert.equal(validated.ok, true);
    assert.equal(validated.code, CPP_VECTORS.levelCode);
    assert.equal(validated.levelJson, CPP_VECTORS.levelJson);
    assert.deepEqual(validated.stats, {
      wallCount: 1,
      symbolCount: 4,
      hasPlayer: true,
      hasExit: true,
      coinCount: 1,
      enemyCount: 1,
    });
  });

  it('round-trips every byte value through unpadded base64url like LevelShare.h', () => {
    const allBytes = new Uint8Array(256);
    for (let i = 0; i < 256; i++) allBytes[i] = i;
    const encoded = toBase64Url(allBytes);
    assert.equal(encoded.includes('='), false);
    const decoded = fromBase64Url(encoded);
    assert.deepEqual(decoded, allBytes);
    assert.equal(fromBase64Url('a'), null);
    assert.equal(fromBase64Url('****'), null);
  });

  it('matches GhostReplay.h DDG1: binary encoding & decoding byte-for-byte', () => {
    const encoded = encodeGhostShare(CPP_VECTORS.levelJson, CPP_VECTORS.ghostTrace);
    assert.equal(encoded, CPP_VECTORS.ghostShare);

    const validated = validateGhostShare(CPP_VECTORS.ghostShare, {
      expectedLevelCode: CPP_VECTORS.levelCode,
      includeInputs: true,
    });
    assert.equal(validated.ok, true);
    assert.equal(validated.levelCode, CPP_VECTORS.levelCode);
    assert.equal(validated.traceCode, CPP_VECTORS.ghostTraceCode);
    assert.equal(validated.ticks, CPP_VECTORS.ghostTicks);
    assert.equal(validated.dt, 1 / 60);
    assert.deepEqual(validated.inputs, CPP_VECTORS.ghostTrace.inputs);
  });

  it('matches SaveSync.h IKSAVE1 framing, serialization, v1 migration, and LWW tie-break byte-for-byte', () => {
    // Re-serialize SaveA from scratch (with unsorted key insertion order) and compare byte-for-byte to C++.
    const rebuiltBody = serializeSave({
      version: 2,
      profile: 'Ada Lovelace',
      updatedAt: 42n,
      settings: new Map([
        ['ui.language', 'en GB'],
        ['audio.master', '0.8'],
      ]),
      progress: new Map([
        ['world1/level3', { bestStars: 3, bestTimeMs: 15200 }],
        ['world1/level1', { bestStars: 2, bestTimeMs: 9800 }],
      ]),
      authoredLevels: [CPP_VECTORS.levelShare],
    });
    assert.equal(frameSave(rebuiltBody), CPP_VECTORS.saveAFramed);

    const parsedA = validateFramedSave(CPP_VECTORS.saveAFramed);
    assert.equal(parsedA.ok, true);
    assert.equal(parsedA.checksum, CPP_VECTORS.saveAChecksum);
    assert.equal(parsedA.updatedAt, 42n);
    assert.equal(parsedA.profile, 'Ada Lovelace');
    assert.equal(parsedA.save.settings.get('ui.language'), 'en GB');
    assert.deepEqual(parsedA.save.progress.get('world1/level3'), { bestStars: 3, bestTimeMs: 15200 });

    // Tie-break parity: exact same winner & source regardless of argument order.
    const tieA = validateFramedSave(CPP_VECTORS.tieAFramed);
    const tieB = validateFramedSave(CPP_VECTORS.tieBFramed);
    assert.equal(tieA.ok, true);
    assert.equal(tieB.ok, true);

    const ab = compareSavesLastWriterWins(tieA, tieB);
    const ba = compareSavesLastWriterWins(tieB, tieA);
    assert.equal(ab.source, CPP_VECTORS.tieSourceAB);
    assert.equal(ba.source, CPP_VECTORS.tieSourceBA);
    assert.equal(ab.winner.profile, CPP_VECTORS.tieWinnerProfile);
    assert.equal(ba.winner.profile, CPP_VECTORS.tieWinnerProfile);

    // v1 save migration parity
    const v1 = validateFramedSave(CPP_VECTORS.v1Framed);
    assert.equal(v1.ok, true);
    assert.equal(v1.profile, 'Grace');
    assert.equal(v1.updatedAt, 0n);
    assert.equal(v1.save.version, 2);
    assert.deepEqual(v1.save.progress.get('w1/l1'), { bestStars: 3, bestTimeMs: 0 });
    assert.equal(v1.canonicalHash.toString(), CPP_VECTORS.v1CanonicalHash);
    assert.equal(deserializeSave(v1.body).version, 2);
  });

  it('rejects tampered, malformed, and oversized DDL1/DDG1/IKSAVE1 payloads', () => {
    // Tampered DDL1
    const badShare = CPP_VECTORS.levelShare.slice(0, -1) + (CPP_VECTORS.levelShare.endsWith('A') ? 'B' : 'A');
    assert.equal(validateLevelShare(badShare).ok, false);
    assert.equal(validateLevelShare(badShare).reason, 'checksum_mismatch');
    assert.equal(validateLevelShare('NOPE:DD-0000000000000:e30').reason, 'invalid_prefix');
    assert.equal(validateLevelShare(encodeLevelShare('{"format":"wrong","version":1}')).reason, 'invalid_level_header');
    assert.equal(validateLevelShare(encodeLevelShare('{"format":"doodle-level","version":2}')).reason, 'invalid_level_header');

    // Oversized DDL1 (> 1 MiB)
    const hugeJson = JSON.stringify({
      format: 'doodle-level',
      version: 1,
      walls: [],
      symbols: [],
      pad: 'x'.repeat(MAX_LEVEL_BYTES + 128),
    });
    const hugeShare = encodeLevelShare(hugeJson);
    const hugeRes = validateLevelShare(hugeShare);
    assert.equal(hugeRes.ok, false);
    assert.equal(hugeRes.status, 413);

    // Tampered DDG1
    const badGhost = CPP_VECTORS.ghostShare.slice(0, -1) + (CPP_VECTORS.ghostShare.endsWith('A') ? 'B' : 'A');
    assert.equal(validateGhostShare(badGhost).reason, 'checksum_mismatch');
    assert.equal(
      validateGhostShare(CPP_VECTORS.ghostShare, { expectedLevelCode: 'DD-0000000000000' }).reason,
      'level_code_mismatch',
    );
    // Truncated binary header (< 12 bytes) with valid DG- checksum
    const shortBytes = new Uint8Array([1, 2, 3, 4]);
    const shortCode = 'DG-' + encodeGhostShare(CPP_VECTORS.levelCode, { dt: 1 / 60, inputs: [] }).split(':')[2].slice(3);
    assert.equal(validateGhostShare(`DDG1:${CPP_VECTORS.levelCode}:${shortCode}:${toBase64Url(shortBytes)}`).ok, false);

    // Tampered IKSAVE1
    assert.equal(validateFramedSave(CPP_VECTORS.saveAFramed.slice(0, -5)).reason, 'checksum_mismatch');
    assert.equal(validateFramedSave('IKSAVE2 123\nsave 2\n').reason, 'invalid_header');
    assert.equal(validateFramedSave('IKSAVE1 notanumber\nsave 2\n').reason, 'invalid_checksum');
  });
});

// ===========================================================================
// 2. Full HTTP Worker integration tests across MemoryStore and D1Store (SQLite)
// ===========================================================================

const storeFactories = [
  { name: 'MemoryStore', create: () => new MemoryStore() },
];
if (DatabaseSync) {
  storeFactories.push({
    name: 'D1Store (real SQLite + schema.sql)',
    create: () => new D1Store(createSqliteD1Binding()),
  });
}

for (const { name, create } of storeFactories) {
  describe(`Worker HTTP API with ${name}`, () => {
    it('serves /health and CORS headers including OPTIONS preflight', async () => {
      const app = createApp(create());

      const preflight = await req(app, 'OPTIONS', '/v1/levels');
      assert.equal(preflight.status, 204);
      assert.equal(preflight.headers.get('access-control-allow-origin'), '*');
      assert.match(preflight.headers.get('access-control-allow-methods'), /PUT/);

      const health = await req(app, 'GET', '/health');
      assert.equal(health.status, 200);
      assert.equal(health.json.ok, true);
      assert.deepEqual(health.json.wireFormats, ['DDL1', 'DDG1', 'IKSAVE1']);
    });

    it('publishes, deduplicates, searches, filters, and paginates DDL1 levels', async () => {
      let now = 1700000000;
      const app = createApp(create(), { now: () => ++now });

      // Publish C++ vector level
      const r1 = await req(app, 'POST', '/v1/levels', {
        share: CPP_VECTORS.levelShare,
        title: 'Emerald Keep',
        author: 'Ada',
        tags: ['Castle', 'Speedrun', 'castle'],
      });
      assert.equal(r1.status, 201);
      assert.equal(r1.json.created, true);
      assert.equal(r1.json.code, CPP_VECTORS.levelCode);
      assert.deepEqual(r1.json.tags, ['castle', 'speedrun']);

      // Content-addressed duplicate returns 200 with created=false
      const r1Dup = await req(app, 'POST', '/v1/levels', {
        share: CPP_VECTORS.levelShare,
        title: 'Ignored Rename',
      });
      assert.equal(r1Dup.status, 200);
      assert.equal(r1Dup.json.created, false);
      assert.equal(r1Dup.json.title, 'Emerald Keep');

      // Publish two more levels (including raw text/plain DDL1:)
      const level2Share = encodeLevelShare(makeLevel(2));
      const r2 = await req(app, 'POST', '/v1/levels', {
        share: level2Share,
        title: 'Twisting Maze',
        author: 'Grace',
        tags: ['maze', 'puzzle'],
      });
      assert.equal(r2.status, 201);

      const level3Share = encodeLevelShare(makeLevel(3));
      const r3 = await req(app, 'POST', '/v1/levels', level3Share);
      assert.equal(r3.status, 201);
      assert.equal(r3.json.author, 'anonymous');

      // GET /v1/levels/:code
      const fetched = await req(app, 'GET', `/v1/levels/${CPP_VECTORS.levelCode}`);
      assert.equal(fetched.status, 200);
      assert.equal(fetched.json.share, CPP_VECTORS.levelShare);
      assert.equal(fetched.json.levelJson, CPP_VECTORS.levelJson);

      // Unknown level -> 404
      assert.equal((await req(app, 'GET', '/v1/levels/DD-0000000000000')).status, 404);

      // Pagination (newest first)
      const page1 = await req(app, 'GET', '/v1/levels?limit=2&offset=0');
      assert.equal(page1.status, 200);
      assert.equal(page1.json.total, 3);
      assert.equal(page1.json.items.length, 2);
      assert.equal(page1.json.items[0].code, r3.json.code);
      assert.equal(page1.json.items[1].code, r2.json.code);

      const page2 = await req(app, 'GET', '/v1/levels?limit=2&offset=2');
      assert.equal(page2.json.items.length, 1);
      assert.equal(page2.json.items[0].code, CPP_VECTORS.levelCode);

      // Search q= and exact tag=
      const qRes = await req(app, 'GET', '/v1/levels?q=emerald');
      assert.equal(qRes.json.total, 1);
      assert.equal(qRes.json.items[0].code, CPP_VECTORS.levelCode);

      const tagRes = await req(app, 'GET', '/v1/levels?tag=MAZE');
      assert.equal(tagRes.json.total, 1);
      assert.equal(tagRes.json.items[0].title, 'Twisting Maze');

      // Reject tampered DDL1 (400) and > 1 MiB payload (413)
      const tampered = CPP_VECTORS.levelShare.slice(0, -2) + 'ZZ';
      assert.equal((await req(app, 'POST', '/v1/levels', { share: tampered })).status, 400);

      const badHeader = encodeLevelShare(JSON.stringify({ format: 'not-doodle', version: 1 }));
      assert.equal((await req(app, 'POST', '/v1/levels', { share: badHeader })).status, 400);

      const hugeLevel = encodeLevelShare(
        JSON.stringify({ format: 'doodle-level', version: 1, walls: [], symbols: [], pad: 'A'.repeat(MAX_LEVEL_BYTES + 64) }),
      );
      const hugeResp = await req(app, 'POST', '/v1/levels', { share: hugeLevel });
      assert.equal(hugeResp.status, 413);
    });

    it('validates DDG1 replays, rejects tampering, orders leaderboard by ticks/timeMs, and dedupes PBs', async () => {
      let now = 1760000000;
      const app = createApp(create(), { now: () => ++now });

      await req(app, 'POST', '/v1/levels', { share: CPP_VECTORS.levelShare, title: 'Arena' });
      const otherShare = encodeLevelShare(makeLevel(99));
      const otherLevel = await req(app, 'POST', '/v1/levels', { share: otherShare, title: 'Other' });

      // Reject replay for nonexistent level -> 404
      assert.equal(
        (await req(app, 'POST', '/v1/levels/DD-0000000000000/replays', { ghost: CPP_VECTORS.ghostShare, player: 'alice' })).status,
        404,
      );

      // Reject replay bound to wrong level -> 400
      const wrongLevelGhost = makeGhost(otherLevel.json.code, 10);
      const wrongRes = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: wrongLevelGhost,
        player: 'alice',
      });
      assert.equal(wrongRes.status, 400);
      assert.equal(wrongRes.json.error, 'level_code_mismatch');

      // Reject tampered DDG1 -> 400
      const tamperedGhost = CPP_VECTORS.ghostShare.slice(0, -1) + 'Z';
      const tamperedRes = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: tamperedGhost,
        player: 'alice',
      });
      assert.equal(tamperedRes.status, 400);
      assert.equal(tamperedRes.json.error, 'checksum_mismatch');

      // Reject 0-tick trace -> 400
      const emptyGhost = makeGhost(CPP_VECTORS.levelCode, 0);
      assert.equal(
        (await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, { ghost: emptyGhost, player: 'alice' })).status,
        400,
      );

      // Submit valid runs: bob (40 ticks), alice (25 ticks), carol (25 ticks later), then alice improves (5 ticks C++ vector), then alice slower (30 ticks)
      const subBob = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: makeGhost(CPP_VECTORS.levelCode, 40),
        player: 'bob',
      });
      assert.equal(subBob.status, 201);
      assert.equal(subBob.json.improved, true);
      assert.equal(subBob.json.rank, 1);

      const subAlice1 = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: makeGhost(CPP_VECTORS.levelCode, 25),
        player: 'alice',
      });
      assert.equal(subAlice1.status, 201);
      assert.equal(subAlice1.json.rank, 1);

      const subCarol = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: makeGhost(CPP_VECTORS.levelCode, 25),
        player: 'carol',
      });
      assert.equal(subCarol.status, 201);
      assert.equal(subCarol.json.rank, 2); // tied on 25 ticks, submitted later than alice

      // Alice beats her PB using the real C++ ghost vector (5 ticks)
      const subAlicePB = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: CPP_VECTORS.ghostShare,
        player: 'alice',
      });
      assert.equal(subAlicePB.status, 201);
      assert.equal(subAlicePB.json.improved, true);
      assert.equal(subAlicePB.json.ticks, 5);
      assert.equal(subAlicePB.json.traceCode, CPP_VECTORS.ghostTraceCode);
      assert.equal(subAlicePB.json.rank, 1);

      // Alice submits a slower run (30 ticks) -> accepted 200, improved=false, PB preserved!
      const subAliceSlow = await req(app, 'POST', `/v1/levels/${CPP_VECTORS.levelCode}/replays`, {
        ghost: makeGhost(CPP_VECTORS.levelCode, 30),
        player: 'alice',
      });
      assert.equal(subAliceSlow.status, 200);
      assert.equal(subAliceSlow.json.improved, false);
      assert.equal(subAliceSlow.json.rank, 1);

      // Verify leaderboard ordering, dedupe (3 players, not 5 rows), and includeGhost
      const lb = await req(app, 'GET', `/v1/levels/${CPP_VECTORS.levelCode}/leaderboard?includeGhost=true`);
      assert.equal(lb.status, 200);
      assert.equal(lb.json.total, 3);
      assert.deepEqual(
        lb.json.entries.map((e) => [e.rank, e.player, e.ticks]),
        [
          [1, 'alice', 5],
          [2, 'carol', 25],
          [3, 'bob', 40],
        ],
      );
      assert.equal(lb.json.entries[0].ghost, CPP_VECTORS.ghostShare);

      // Verify level plays counter incremented for all 5 accepted runs
      const lvl = await req(app, 'GET', `/v1/levels/${CPP_VECTORS.levelCode}`);
      assert.equal(lvl.json.plays, 5);
    });

    it('serves deterministic ISO-week schedules, seeds, featured rotation, and per-week runs on /v1/weekly', async () => {
      const week1Monday = parseIsoWeek('2026-W10');
      const week2Monday = parseIsoWeek('2026-W11');
      assert.ok(week1Monday !== null && week2Monday !== null);
      assert.equal(week2Monday - week1Monday, 604800);

      let clock = week1Monday + 3600;
      const app = createApp(create(), { now: () => clock });

      // Empty catalog still returns deterministic seed & schedule
      const emptyWeekly = await req(app, 'GET', '/v1/weekly');
      assert.equal(emptyWeekly.status, 200);
      assert.equal(emptyWeekly.json.isoWeek, '2026-W10');
      assert.equal(emptyWeekly.json.featuredLevel, null);
      assert.deepEqual(emptyWeekly.json.runs, []);

      // Publish 2 levels so rotation across consecutive weeks is observable
      const l1 = await req(app, 'POST', '/v1/levels', { share: CPP_VECTORS.levelShare, title: 'Keep A' });
      clock += 10;
      const l2 = await req(app, 'POST', '/v1/levels', { share: encodeLevelShare(makeLevel(50)), title: 'Keep B' });
      assert.equal(l1.status, 201);
      assert.equal(l2.status, 201);

      const w1a = await req(app, 'GET', '/v1/weekly?week=2026-W10');
      const w1b = await req(app, 'GET', `/v1/weekly?at=${week1Monday + 12345}`);
      assert.equal(w1a.status, 200);
      assert.equal(w1b.status, 200);
      assert.equal(w1a.json.isoWeek, '2026-W10');
      assert.equal(w1a.json.seed, w1b.json.seed);
      assert.equal(w1a.json.prompt, w1b.json.prompt);
      assert.equal(w1a.json.featuredLevel.code, w1b.json.featuredLevel.code);

      // Next ISO week has different seed, prompt, and rotated featured level
      const w2 = await req(app, 'GET', '/v1/weekly?week=2026-W11');
      assert.equal(w2.status, 200);
      assert.equal(w2.json.isoWeek, '2026-W11');
      assert.notEqual(w2.json.seed, w1a.json.seed);
      assert.notEqual(w2.json.featuredLevel.code, w1a.json.featuredLevel.code);

      // Submit runs on W10 featured level during W10 -> appears in W10 weekly runs
      const featuredW10 = w1a.json.featuredLevel.code;
      await req(app, 'POST', `/v1/levels/${featuredW10}/replays`, {
        ghost: makeGhost(featuredW10, 60),
        player: 'bob',
      });
      await req(app, 'POST', `/v1/levels/${featuredW10}/replays`, {
        ghost: makeGhost(featuredW10, 30),
        player: 'alice',
      });

      const w1Runs = await req(app, 'GET', '/v1/weekly?week=2026-W10');
      assert.deepEqual(
        w1Runs.json.runs.map((r) => [r.rank, r.player, r.ticks]),
        [
          [1, 'alice', 30],
          [2, 'bob', 60],
        ],
      );

      // Rollover to W11 starts a fresh weekly leaderboard
      const w2Runs = await req(app, 'GET', '/v1/weekly?week=2026-W11');
      assert.deepEqual(w2Runs.json.runs, []);

      // Invalid week string -> 400
      assert.equal((await req(app, 'GET', '/v1/weekly?week=2026-W99')).status, 400);
      assert.equal(getIsoWeekSchedule(week1Monday).isoWeek, '2026-W10');
    });

    it('reconciles IKSAVE1 cloud saves with SaveSync.h last-writer-wins semantics and rejects tampering', async () => {
      const app = createApp(create());

      // Missing slot -> 404
      assert.equal((await req(app, 'GET', '/v1/saves/slot0')).status, 404);

      // Tampered IKSAVE1 -> 400
      assert.equal(
        (await req(app, 'PUT', '/v1/saves/slot0', { framed: CPP_VECTORS.saveAFramed.slice(0, -3) })).status,
        400,
      );

      // Oversized save -> 413
      const hugeSave = makeFramedSave({ profile: 'P'.repeat(MAX_LEVEL_BYTES + 100), updatedAt: 1n });
      assert.equal((await req(app, 'PUT', '/v1/saves/slot0', { framed: hugeSave })).status, 413);

      // First upload -> source: 'local'
      const s1 = makeFramedSave({ profile: 'Initial', updatedAt: 10n });
      const put1 = await req(app, 'PUT', '/v1/saves/slot0', { framed: s1 });
      assert.equal(put1.status, 200);
      assert.equal(put1.json.source, 'local');
      assert.equal(put1.json.merged, s1);
      assert.equal(put1.json.updatedAt, 10);

      // Newer clock -> source: 'local' (overwrites remote)
      const put2 = await req(app, 'PUT', '/v1/saves/slot0', CPP_VECTORS.saveAFramed); // raw text/plain, clock=42
      assert.equal(put2.status, 200);
      assert.equal(put2.json.source, 'local');
      assert.equal(put2.json.updatedAt, 42);
      assert.equal(put2.json.profile, 'Ada Lovelace');
      assert.equal(put2.json.merged, CPP_VECTORS.saveAFramed);

      // Older clock -> source: 'remote' (returns winning remote save without clobbering)
      const older = makeFramedSave({ profile: 'Stale', updatedAt: 20n });
      const put3 = await req(app, 'PUT', '/v1/saves/slot0', { framed: older });
      assert.equal(put3.status, 200);
      assert.equal(put3.json.source, 'remote');
      assert.equal(put3.json.updatedAt, 42);
      assert.equal(put3.json.merged, CPP_VECTORS.saveAFramed);

      // Identical save -> source: 'equal'
      const putEq = await req(app, 'PUT', '/v1/saves/slot0', { framed: CPP_VECTORS.saveAFramed });
      assert.equal(putEq.status, 200);
      assert.equal(putEq.json.source, 'equal');
      assert.equal(putEq.json.merged, CPP_VECTORS.saveAFramed);

      // GET /v1/saves/slot0 returns persisted winner
      const fetched = await req(app, 'GET', '/v1/saves/slot0');
      assert.equal(fetched.status, 200);
      assert.equal(fetched.json.framed, CPP_VECTORS.saveAFramed);
      assert.equal(fetched.json.updatedAt, 42);

      // Deterministic hash tie-break on equal clock (matches C++ SaveSync.h in both upload orders!)
      await req(app, 'PUT', '/v1/saves/tie-ab', { framed: CPP_VECTORS.tieAFramed });
      const tieAB = await req(app, 'PUT', '/v1/saves/tie-ab', { framed: CPP_VECTORS.tieBFramed });
      assert.equal(tieAB.json.source, 'local'); // tieB has higher FNV-1a hash -> wins!
      assert.equal(tieAB.json.profile, CPP_VECTORS.tieWinnerProfile);

      await req(app, 'PUT', '/v1/saves/tie-ba', { framed: CPP_VECTORS.tieBFramed });
      const tieBA = await req(app, 'PUT', '/v1/saves/tie-ba', { framed: CPP_VECTORS.tieAFramed });
      assert.equal(tieBA.json.source, 'remote'); // tieB stays winner!
      assert.equal(tieBA.json.profile, CPP_VECTORS.tieWinnerProfile);
      assert.equal(tieAB.json.merged, tieBA.json.merged);

      // High uint64 clock (> MAX_SAFE_INTEGER) round-trips without precision loss
      const bigClock = (1n << 63n) + 12345n;
      const bigSave = makeFramedSave({ profile: 'BigClock', updatedAt: bigClock });
      const bigPut = await req(app, 'PUT', '/v1/saves/big-clock', { framed: bigSave });
      assert.equal(bigPut.status, 200);
      assert.equal(bigPut.json.clock, bigClock.toString());
      assert.equal(bigPut.json.updatedAt, bigClock.toString());
    });
  });
}

describe('Default Cloudflare Worker export', () => {
  it('routes to MemoryStore when env.DB is absent and D1Store when env.DB is bound', async () => {
    const resMem = await workerDefault.fetch(new Request('https://ugc.charta.test/health'), {});
    assert.equal(resMem.status, 200);
    assert.equal((await resMem.json()).storage, 'memory');

    if (DatabaseSync) {
      const resD1 = await workerDefault.fetch(new Request('https://ugc.charta.test/health'), {
        DB: createSqliteD1Binding(),
      });
      assert.equal(resD1.status, 200);
      assert.equal((await resD1.json()).storage, 'd1');
    }
  });
});

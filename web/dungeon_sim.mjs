/**
 * Deterministic 2D dungeon simulation, BFS solver, photo-to-level capture,
 * and optional `charta_core` WASM bridge.
 *
 * Mirrors:
 *   - src/game/DoodleScene.h  (LevelSpec -> SceneDescription wallBoxes & spawns)
 *   - src/game/DungeonGame.h  (physics, wall slide, coins, keys/locks, switches, hazards, enemies, blocks)
 *   - src/game/Solver.h       (grid BFS solver over (cell, coinMask) states)
 */

import { fromLevelJson, toLevelJson } from './wire_codec.mjs';

export const TILE_SIZE = 2.0;
export const DEFAULT_GRID_COLS = 16;
export const DEFAULT_GRID_ROWS = 12;

export const GameStatus = Object.freeze({
  Playing: 'playing',
  Won: 'won',
  Lost: 'lost',
});

let wasmModulePromise = null;
let wasmInstance = null;
let activeBackend = 'js';

/**
 * Attempt to lazily load the optional compiled `charta_core` WASM module.
 * Gracefully falls back to pure JS when the WASM artifact has not been built.
 * @param {string} [specifier='../wasm/dist/charta_wasm.mjs']
 * @returns {Promise<{ backend: 'wasm' | 'js', wasm: any }>}
 */
export async function initWasm(specifier = '../wasm/dist/charta_wasm.mjs') {
  if (wasmModulePromise) return wasmModulePromise;
  wasmModulePromise = (async () => {
    try {
      const url = new URL(specifier, import.meta.url).href;
      const mod = await import(url);
      const api = typeof mod.default === 'function' ? await mod.default() : mod;
      if (api && typeof api === 'object') {
        wasmInstance = api;
        activeBackend = 'wasm';
        return { backend: 'wasm', wasm: api };
      }
    } catch {
      // WASM build is optional; pure-JS simulation is the zero-install fallback.
    }
    wasmInstance = null;
    activeBackend = 'js';
    return { backend: 'js', wasm: null };
  })();
  return wasmModulePromise;
}

export function getBackend() {
  return activeBackend;
}

export function getWasmInstance() {
  return wasmInstance;
}

/**
 * Normalize either a LevelSpec object or a JSON string into a LevelSpec.
 * @param {object | string} levelOrJson
 */
export function ensureLevelSpec(levelOrJson) {
  if (typeof levelOrJson === 'string') {
    const parsed = fromLevelJson(levelOrJson);
    if (!parsed.ok || !parsed.spec) {
      throw new Error(parsed.error || 'Invalid level JSON');
    }
    return parsed.spec;
  }
  if (!levelOrJson || typeof levelOrJson !== 'object') {
    throw new TypeError('Expected a LevelSpec object or JSON string');
  }
  return {
    format: 'doodle-level',
    version: 1,
    wallHeight: levelOrJson.wallHeight ?? 3,
    wallThickness: levelOrJson.wallThickness ?? 0.2,
    walls: Array.isArray(levelOrJson.walls) ? levelOrJson.walls : [],
    symbols: Array.isArray(levelOrJson.symbols) ? levelOrJson.symbols : [],
  };
}

/**
 * Convert a LevelSpec into SceneDescription (wallBoxes + spawns),
 * matching IKore::game::convert in src/game/DoodleScene.h.
 * @param {object | string} levelOrJson
 */
export function convertLevelToScene(levelOrJson) {
  const spec = ensureLevelSpec(levelOrJson);
  const h = spec.wallHeight > 0 ? spec.wallHeight : 1.0;
  const thick = spec.wallThickness > 0 ? spec.wallThickness : 0.1;
  const wallBoxes = [];

  for (const wall of spec.walls) {
    const pts = wall?.polyline ?? [];
    for (let i = 0; i + 1 < pts.length; i += 1) {
      const p0 = pts[i];
      const p1 = pts[i + 1];
      const x0 = Array.isArray(p0) ? p0[0] : p0.x;
      const z0 = Array.isArray(p0) ? p0[1] : p0.z;
      const x1 = Array.isArray(p1) ? p1[0] : p1.x;
      const z1 = Array.isArray(p1) ? p1[1] : p1.z;
      const dx = x1 - x0;
      const dz = z1 - z0;
      const len = Math.hypot(dx, dz);
      if (len < 1e-6) continue;
      wallBoxes.push({
        center: { x: (x0 + x1) * 0.5, y: h * 0.5, z: (z0 + z1) * 0.5 },
        size: { x: len, y: h, z: thick },
        yaw: Math.atan2(dz, dx),
      });
    }
  }

  const spawns = spec.symbols.map((s) => ({
    type: String(s.type ?? ''),
    position: { x: Number(s.x ?? 0), y: 0, z: Number(s.z ?? 0) },
    yaw: Number(s.yaw ?? 0),
  }));

  return { wallBoxes, spawns };
}

function splitSpawnTag(raw) {
  const sep = raw.indexOf('@');
  if (sep < 0) return { kind: raw, linkId: 0 };
  const parsed = Number.parseInt(raw.slice(sep + 1), 10);
  return { kind: raw.slice(0, sep), linkId: Number.isFinite(parsed) ? parsed : 0 };
}

function nearXZ(a, b, r) {
  const dx = a.x - b.x;
  const dz = a.z - b.z;
  return dx * dx + dz * dz <= r * r;
}

function clamp(v, lo, hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

export function overlapsBox(pt, r, box) {
  const cs = Math.cos(box.yaw);
  const sn = Math.sin(box.yaw);
  const rx = pt.x - box.center.x;
  const rz = pt.z - box.center.z;
  const lx = rx * cs + rz * sn;
  const lz = -rx * sn + rz * cs;
  const hx = Math.abs(box.size.x) * 0.5;
  const hz = Math.abs(box.size.z) * 0.5;
  const cx = clamp(lx, -hx, hx);
  const cz = clamp(lz, -hz, hz);
  const dx = lx - cx;
  const dz = lz - cz;
  return dx * dx + dz * dz <= r * r;
}

/**
 * Deterministic 2D dungeon simulation mirroring IKore::game::DungeonGame.
 */
export class DungeonSim {
  constructor(scene) {
    this.walls = scene.wallBoxes.map((b) => ({
      center: { ...b.center },
      size: { ...b.size },
      yaw: b.yaw,
    }));

    this.playerPosition = { x: 0, y: 0, z: 0 };
    this.hasPlayer = false;
    this.playerFacing = { x: 1, z: 0 };
    this.coins = [];
    this.enemies = [];
    this.exitPosition = { x: 0, y: 0, z: 0 };
    this.hasExit = false;

    this.keys = [];
    this.lockedDoors = [];
    this.switches = [];
    this.toggleWalls = [];
    this.hazards = [];
    this.blocks = [];
    this.projectiles = [];

    this.playerSpeed = 4.0;
    this.enemySpeed = 2.0;
    this.playerRadius = 0.4;
    this.enemyRadius = 0.4;
    this.coinRadius = 0.4;
    this.exitRadius = 0.6;
    this.keyRadius = 0.4;
    this.switchRadius = 0.5;
    this.hazardRadius = 0.4;
    this.featureSize = 1.0;
    this.blockGrid = 1.0;
    this.projectileSpeed = 6.0;
    this.projectileRadius = 0.25;
    this.rangedFireInterval = 1.0;
    this.projectileLife = 3.0;

    this.status = GameStatus.Playing;
    this.coinsCollected = 0;
    this.totalCoins = 0;
    this.elapsed = 0;
    this.steps = 0;
    this.traceInputs = [];

    for (const sp of scene.spawns) {
      const { kind, linkId } = splitSpawnTag(sp.type);
      const pos = { x: sp.position.x, y: 0, z: sp.position.z };
      if (kind === 'player') {
        this.playerPosition = pos;
        this.hasPlayer = true;
      } else if (
        kind === 'enemy' ||
        kind === 'enemy_patrol' ||
        kind === 'enemy_flee' ||
        kind === 'enemy_ranged'
      ) {
        let behavior = 'chase';
        if (kind === 'enemy_patrol') behavior = 'patrol';
        else if (kind === 'enemy_flee') behavior = 'flee';
        else if (kind === 'enemy_ranged') behavior = 'ranged';
        this.enemies.push({
          position: { ...pos },
          home: { ...pos },
          behavior,
          patrolAxis: 0,
          patrolDir: 1,
          patrolRange: 3.0,
          fireCooldown: 0.0,
        });
      } else if (kind === 'treasure' || kind === 'coin') {
        this.coins.push({ position: pos, collected: false });
      } else if (kind === 'door' || kind === 'exit') {
        this.exitPosition = pos;
        this.hasExit = true;
      } else if (kind === 'key') {
        this.keys.push({ position: pos, id: linkId, collected: false });
      } else if (kind === 'lock' || kind === 'lockeddoor') {
        this.lockedDoors.push({
          box: {
            center: { x: pos.x, y: this.featureSize * 0.5, z: pos.z },
            size: { x: this.featureSize, y: this.featureSize, z: this.featureSize },
            yaw: sp.yaw ?? 0,
          },
          id: linkId,
          open: false,
        });
      } else if (kind === 'switch') {
        this.switches.push({ position: pos, id: linkId, wasPressed: false });
      } else if (kind === 'toggle' || kind === 'togglewall') {
        this.toggleWalls.push({
          box: {
            center: { x: pos.x, y: this.featureSize * 0.5, z: pos.z },
            size: { x: this.featureSize, y: this.featureSize, z: this.featureSize },
            yaw: sp.yaw ?? 0,
          },
          id: linkId,
          solid: true,
        });
      } else if (kind === 'hazard' || kind === 'spike') {
        this.hazards.push({ position: pos });
      } else if (kind === 'block') {
        this.blocks.push({ position: pos });
      }
    }

    this.totalCoins = this.coins.length;
  }

  get coinsRemaining() {
    return this.totalCoins - this.coinsCollected;
  }

  get won() {
    return this.status === GameStatus.Won;
  }

  get lost() {
    return this.status === GameStatus.Lost;
  }

  hitsWall(pt, r) {
    for (let i = 0; i < this.walls.length; i += 1) {
      if (overlapsBox(pt, r, this.walls[i])) return true;
    }
    return false;
  }

  makeBlockBox(blk) {
    return {
      center: { x: blk.position.x, y: this.blockGrid * 0.5, z: blk.position.z },
      size: { x: this.blockGrid, y: this.blockGrid, z: this.blockGrid },
      yaw: 0,
    };
  }

  blocked(pt, r) {
    if (this.hitsWall(pt, r)) return true;
    for (let i = 0; i < this.lockedDoors.length; i += 1) {
      if (!this.lockedDoors[i].open && overlapsBox(pt, r, this.lockedDoors[i].box)) return true;
    }
    for (let i = 0; i < this.toggleWalls.length; i += 1) {
      if (this.toggleWalls[i].solid && overlapsBox(pt, r, this.toggleWalls[i].box)) return true;
    }
    for (let i = 0; i < this.blocks.length; i += 1) {
      if (overlapsBox(pt, r, this.makeBlockBox(this.blocks[i]))) return true;
    }
    return false;
  }

  moveWithSlide(pos, dx, dz, r) {
    const candidates = [
      { x: pos.x + dx, y: pos.y, z: pos.z + dz },
      { x: pos.x + dx, y: pos.y, z: pos.z },
      { x: pos.x, y: pos.y, z: pos.z + dz },
    ];
    for (const c of candidates) {
      if (!this.blocked(c, r)) return c;
    }
    return pos;
  }

  canPlaceBlock(dst, self) {
    const r = this.blockGrid * 0.5 - 1e-3;
    if (this.hitsWall(dst, r)) return false;
    for (const d of this.lockedDoors) {
      if (!d.open && overlapsBox(dst, r, d.box)) return false;
    }
    for (const tw of this.toggleWalls) {
      if (tw.solid && overlapsBox(dst, r, tw.box)) return false;
    }
    for (const other of this.blocks) {
      if (other === self) continue;
      if (
        Math.abs(dst.x - other.position.x) < this.blockGrid - 1e-3 &&
        Math.abs(dst.z - other.position.z) < this.blockGrid - 1e-3
      ) {
        return false;
      }
    }
    return true;
  }

  pushAhead(moveX, moveZ) {
    let dirX = 0;
    let dirZ = 0;
    if (Math.abs(moveX) >= Math.abs(moveZ)) {
      dirX = moveX > 0 ? 1 : moveX < 0 ? -1 : 0;
    } else {
      dirZ = moveZ > 0 ? 1 : moveZ < 0 ? -1 : 0;
    }
    if (dirX === 0 && dirZ === 0) return;

    const half = this.blockGrid * 0.5;
    const reach = this.playerRadius + half + 0.05;
    const probeX = this.playerPosition.x + dirX * reach;
    const probeZ = this.playerPosition.z + dirZ * reach;
    for (const blk of this.blocks) {
      if (Math.abs(probeX - blk.position.x) > half || Math.abs(probeZ - blk.position.z) > half) {
        continue;
      }
      const dest = {
        x: blk.position.x + dirX * this.blockGrid,
        y: blk.position.y,
        z: blk.position.z + dirZ * this.blockGrid,
      };
      if (this.canPlaceBlock(dest, blk)) blk.position = dest;
      return;
    }
  }

  stepEnemy(e, dt) {
    if (e.behavior === 'chase' || e.behavior === 'flee') {
      const sign = e.behavior === 'chase' ? 1 : -1;
      const dx = sign * (this.playerPosition.x - e.position.x);
      const dz = sign * (this.playerPosition.z - e.position.z);
      const dist = Math.hypot(dx, dz);
      if (dist > 1e-6) {
        const step = this.enemySpeed * dt;
        e.position = this.moveWithSlide(
          e.position,
          (dx / dist) * step,
          (dz / dist) * step,
          this.enemyRadius
        );
      }
    } else if (e.behavior === 'patrol') {
      const step = this.enemySpeed * dt * e.patrolDir;
      const next = this.moveWithSlide(
        e.position,
        e.patrolAxis === 0 ? step : 0,
        e.patrolAxis === 1 ? step : 0,
        this.enemyRadius
      );
      const halted = next.x === e.position.x && next.z === e.position.z;
      e.position = next;
      const offset = e.patrolAxis === 0 ? e.position.x - e.home.x : e.position.z - e.home.z;
      if (halted || Math.abs(offset) >= e.patrolRange) e.patrolDir = -e.patrolDir;
    } else if (e.behavior === 'ranged') {
      e.fireCooldown -= dt;
      if (e.fireCooldown <= 0) {
        const dx = this.playerPosition.x - e.position.x;
        const dz = this.playerPosition.z - e.position.z;
        const dist = Math.hypot(dx, dz);
        if (dist > 1e-6) {
          this.projectiles.push({
            position: { ...e.position },
            velocity: {
              x: (dx / dist) * this.projectileSpeed,
              y: 0,
              z: (dz / dist) * this.projectileSpeed,
            },
            life: this.projectileLife,
          });
        }
        e.fireCooldown = this.rangedFireInterval;
      }
    }
  }

  /**
   * Advance the simulation by one tick of `dt` seconds.
   * @param {{ moveX?: number, moveZ?: number }} input
   * @param {number} dt
   */
  update(input, dt) {
    if (this.status !== GameStatus.Playing) return;
    const moveX = Number(input?.moveX ?? 0);
    const moveZ = Number(input?.moveZ ?? 0);

    this.elapsed += dt;
    this.steps += 1;
    if (this.traceInputs.length < 36000) {
      this.traceInputs.push({ moveX, moveZ });
    }

    const mag = Math.hypot(moveX, moveZ);
    if (mag > 1e-6) {
      const nx = moveX / mag;
      const nz = moveZ / mag;
      this.playerFacing = { x: nx, z: nz };
      if (this.blocks.length > 0) this.pushAhead(moveX, moveZ);
      const step = this.playerSpeed * dt;
      this.playerPosition = this.moveWithSlide(
        this.playerPosition,
        nx * step,
        nz * step,
        this.playerRadius
      );
    }

    for (const c of this.coins) {
      if (!c.collected && nearXZ(this.playerPosition, c.position, this.playerRadius + this.coinRadius)) {
        c.collected = true;
        this.coinsCollected += 1;
      }
    }

    for (const k of this.keys) {
      if (!k.collected && nearXZ(this.playerPosition, k.position, this.playerRadius + this.keyRadius)) {
        k.collected = true;
        for (const d of this.lockedDoors) {
          if (d.id === k.id) d.open = true;
        }
      }
    }

    for (const sw of this.switches) {
      const active = nearXZ(this.playerPosition, sw.position, this.playerRadius + this.switchRadius);
      if (active && !sw.wasPressed) {
        for (const tw of this.toggleWalls) {
          if (tw.id === sw.id) tw.solid = !tw.solid;
        }
      }
      sw.wasPressed = active;
    }

    for (const h of this.hazards) {
      if (nearXZ(this.playerPosition, h.position, this.playerRadius + this.hazardRadius)) {
        this.status = GameStatus.Lost;
        return;
      }
    }

    for (const e of this.enemies) {
      this.stepEnemy(e, dt);
      if (nearXZ(this.playerPosition, e.position, this.playerRadius + this.enemyRadius)) {
        this.status = GameStatus.Lost;
        return;
      }
    }

    for (const p of this.projectiles) {
      p.position.x += p.velocity.x * dt;
      p.position.z += p.velocity.z * dt;
      p.life -= dt;
      if (nearXZ(this.playerPosition, p.position, this.playerRadius + this.projectileRadius)) {
        this.status = GameStatus.Lost;
        return;
      }
    }
    this.projectiles = this.projectiles.filter((p) => p.life > 0);

    if (
      this.coinsCollected >= this.totalCoins &&
      this.hasExit &&
      nearXZ(this.playerPosition, this.exitPosition, this.playerRadius + this.exitRadius)
    ) {
      this.status = GameStatus.Won;
    }
  }

  /**
   * Compute world bounding box of all walls and entities for camera fitting.
   */
  bounds() {
    let minX = Infinity;
    let maxX = -Infinity;
    let minZ = Infinity;
    let maxZ = -Infinity;
    const include = (x, z, pad = 0.5) => {
      if (x - pad < minX) minX = x - pad;
      if (x + pad > maxX) maxX = x + pad;
      if (z - pad < minZ) minZ = z - pad;
      if (z + pad > maxZ) maxZ = z + pad;
    };
    if (this.hasPlayer) include(this.playerPosition.x, this.playerPosition.z, 1.0);
    if (this.hasExit) include(this.exitPosition.x, this.exitPosition.z, 1.0);
    for (const w of this.walls) {
      const cs = Math.abs(Math.cos(w.yaw));
      const sn = Math.abs(Math.sin(w.yaw));
      const hx = 0.5 * (Math.abs(w.size.x) * cs + Math.abs(w.size.z) * sn);
      const hz = 0.5 * (Math.abs(w.size.x) * sn + Math.abs(w.size.z) * cs);
      if (w.center.x - hx < minX) minX = w.center.x - hx;
      if (w.center.x + hx > maxX) maxX = w.center.x + hx;
      if (w.center.z - hz < minZ) minZ = w.center.z - hz;
      if (w.center.z + hz > maxZ) maxZ = w.center.z + hz;
    }
    for (const c of this.coins) include(c.position.x, c.position.z, 1.0);
    for (const e of this.enemies) include(e.position.x, e.position.z, 1.0);
    for (const h of this.hazards) include(h.position.x, h.position.z, 1.0);
    for (const k of this.keys) include(k.position.x, k.position.z, 1.0);
    for (const s of this.switches) include(s.position.x, s.position.z, 1.0);
    for (const b of this.blocks) include(b.position.x, b.position.z, 1.0);
    if (!Number.isFinite(minX)) {
      return { minX: 0, maxX: DEFAULT_GRID_COLS * TILE_SIZE, minZ: 0, maxZ: DEFAULT_GRID_ROWS * TILE_SIZE };
    }
    return { minX, maxX, minZ, maxZ };
  }
}

export function createDungeonGame(levelOrJson) {
  return new DungeonSim(convertLevelToScene(levelOrJson));
}

function popcount(mask, limit) {
  let n = 0;
  for (let i = 0; i < limit; i += 1) {
    if (mask & (1 << i)) n += 1;
  }
  return n;
}

/**
 * Solve a level via exact BFS over (gridCell, collectedCoinMask) states,
 * matching IKore::game::solve in src/game/Solver.h.
 * Uses WASM `validateLevelJson` automatically when available.
 *
 * @param {object | string} levelOrJson
 * @param {{ cellSize?: number, padCells?: number, enemiesAsHazard?: boolean, hazardsAsBlocked?: boolean, maxCoinsExact?: number }} [options]
 */
export function solveLevel(levelOrJson, options = {}) {
  const spec = ensureLevelSpec(levelOrJson);

  // If optional WASM module is loaded and no custom JS-only options are requested, use it.
  if (
    wasmInstance &&
    typeof wasmInstance.validateLevelJson === 'function' &&
    options.forceJs !== true
  ) {
    try {
      const json = typeof levelOrJson === 'string' ? levelOrJson : toLevelJson(spec);
      const raw = wasmInstance.validateLevelJson(json);
      const res = typeof raw === 'string' ? JSON.parse(raw) : raw;
      if (res && typeof res.solvable === 'boolean') {
        return {
          solvable: res.solvable,
          par: res.par ?? -1,
          totalCoins: res.totalCoins ?? 0,
          reachableCoins: res.reachableCoins ?? 0,
          exitReachable: Boolean(res.exitReachable),
          unreachableObjectives: res.unreachableObjectives ?? 0,
          path: Array.isArray(res.path) ? res.path : [],
          backend: 'wasm',
        };
      }
    } catch {
      // Fall back to deterministic pure-JS solver.
    }
  }

  const game = createDungeonGame(spec);
  const nCoins = game.coins.length;
  const out = {
    solvable: false,
    par: -1,
    totalCoins: nCoins,
    reachableCoins: 0,
    exitReachable: false,
    unreachableObjectives: nCoins + (game.hasExit ? 1 : 0),
    path: [],
    backend: 'js',
  };

  if (!game.hasPlayer || !game.hasExit) {
    return out;
  }

  const cellSize = options.cellSize && options.cellSize > 1e-4 ? options.cellSize : 0.5;
  const padCells = options.padCells ?? 2;
  const enemiesAsHazard = options.enemiesAsHazard ?? false;
  const hazardsAsBlocked = options.hazardsAsBlocked ?? true;
  const maxCoinsExact = options.maxCoinsExact ?? 12;

  let loX = game.playerPosition.x;
  let hiX = game.playerPosition.x;
  let loZ = game.playerPosition.z;
  let hiZ = game.playerPosition.z;
  const include = (p, pad) => {
    loX = Math.min(loX, p.x - pad);
    hiX = Math.max(hiX, p.x + pad);
    loZ = Math.min(loZ, p.z - pad);
    hiZ = Math.max(hiZ, p.z + pad);
  };
  for (const w of game.walls) {
    const cs = Math.abs(Math.cos(w.yaw));
    const sn = Math.abs(Math.sin(w.yaw));
    const hx = 0.5 * (Math.abs(w.size.x) * cs + Math.abs(w.size.z) * sn);
    const hz = 0.5 * (Math.abs(w.size.x) * sn + Math.abs(w.size.z) * cs);
    loX = Math.min(loX, w.center.x - hx);
    hiX = Math.max(hiX, w.center.x + hx);
    loZ = Math.min(loZ, w.center.z - hz);
    hiZ = Math.max(hiZ, w.center.z + hz);
  }
  for (const c of game.coins) include(c.position, 0);
  for (const e of game.enemies) include(e.position, 0);
  for (const h of game.hazards) include(h.position, 0);
  include(game.exitPosition, 0);

  const minX = loX - padCells * cellSize;
  const minZ = loZ - padCells * cellSize;
  const cols = Math.max(1, Math.ceil((hiX - loX) / cellSize) + 2 * padCells + 1);
  const rows = Math.max(1, Math.ceil((hiZ - loZ) / cellSize) + 2 * padCells + 1);
  const nCells = cols * rows;
  if (nCells <= 0 || nCells > 30000) return out;

  const toIndex = (gx, gz) => (gx >= 0 && gz >= 0 && gx < cols && gz < rows ? gz * cols + gx : -1);
  const cellAt = (x, z) =>
    toIndex(Math.floor((x - minX) / cellSize), Math.floor((z - minZ) / cellSize));
  const cellPos = (id) => ({
    x: minX + ((id % cols) + 0.5) * cellSize,
    y: 0,
    z: minZ + (Math.floor(id / cols) + 0.5) * cellSize,
  });

  const enemyR2 = (game.playerRadius + game.enemyRadius) ** 2;
  const hazardR2 = (game.playerRadius + game.hazardRadius) ** 2;
  const open = new Uint8Array(nCells);

  for (let id = 0; id < nCells; id += 1) {
    const p = cellPos(id);
    let passable = !game.hitsWall(p, game.playerRadius);
    if (passable && hazardsAsBlocked) {
      for (let i = 0; i < game.hazards.length; i += 1) {
        const dx = p.x - game.hazards[i].position.x;
        const dz = p.z - game.hazards[i].position.z;
        if (dx * dx + dz * dz <= hazardR2) {
          passable = false;
          break;
        }
      }
    }
    if (passable && enemiesAsHazard) {
      for (let i = 0; i < game.enemies.length; i += 1) {
        const dx = p.x - game.enemies[i].position.x;
        const dz = p.z - game.enemies[i].position.z;
        if (dx * dx + dz * dz <= enemyR2) {
          passable = false;
          break;
        }
      }
    }
    open[id] = passable ? 1 : 0;
  }

  const coinMask = new Uint32Array(nCells);
  const exitCell = new Uint8Array(nCells);
  const coinR2 = (game.playerRadius + game.coinRadius) ** 2;
  const exitR2 = (game.playerRadius + game.exitRadius) ** 2;
  const trackedCoins = Math.min(nCoins, 30);

  for (let id = 0; id < nCells; id += 1) {
    if (!open[id]) continue;
    const p = cellPos(id);
    for (let k = 0; k < trackedCoins; k += 1) {
      const dx = p.x - game.coins[k].position.x;
      const dz = p.z - game.coins[k].position.z;
      if (dx * dx + dz * dz <= coinR2) coinMask[id] |= 1 << k;
    }
    const ex = p.x - game.exitPosition.x;
    const ez = p.z - game.exitPosition.z;
    if (ex * ex + ez * ez <= exitR2) exitCell[id] = 1;
  }

  const start = cellAt(game.playerPosition.x, game.playerPosition.z);
  if (start < 0 || !open[start]) return out;

  const kDx = [1, -1, 0, 0];
  const kDz = [0, 0, 1, -1];

  // Phase 1: reachability flood-fill
  {
    const visited = new Uint8Array(nCells);
    const queue = new Int32Array(nCells);
    let head = 0;
    let tail = 0;
    visited[start] = 1;
    queue[tail++] = start;
    let reachMask = 0;
    let reachExit = false;

    while (head < tail) {
      const cur = queue[head++];
      reachMask |= coinMask[cur];
      if (exitCell[cur]) reachExit = true;
      const gx = cur % cols;
      const gz = Math.floor(cur / cols);
      for (let d = 0; d < 4; d += 1) {
        const nb = toIndex(gx + kDx[d], gz + kDz[d]);
        if (nb < 0 || visited[nb] || !open[nb]) continue;
        visited[nb] = 1;
        queue[tail++] = nb;
      }
    }
    out.reachableCoins = popcount(reachMask, trackedCoins);
    out.exitReachable = reachExit;
    out.unreachableObjectives = (nCoins - out.reachableCoins) + (reachExit ? 0 : 1);
  }

  if (!out.exitReachable || out.reachableCoins < nCoins) {
    return out;
  }

  // Exact bitmask BFS when coin count is within budget
  if (nCoins <= maxCoinsExact) {
    const allCoins = (1 << nCoins) - 1;
    const maskSpan = allCoins + 1;
    const totalStates = nCells * maskSpan;
    if (totalStates <= 1500000) {
      const dist = new Int32Array(totalStates).fill(-1);
      const prev = new Int32Array(totalStates).fill(-1);
      const queue = new Int32Array(totalStates);
      let head = 0;
      let tail = 0;

      const s0 = start * maskSpan + coinMask[start];
      dist[s0] = 0;
      queue[tail++] = s0;
      let goalState = -1;

      while (head < tail) {
        const cur = queue[head++];
        const cell = Math.floor(cur / maskSpan);
        const mask = cur % maskSpan;
        if (mask === allCoins && exitCell[cell]) {
          goalState = cur;
          break;
        }
        const gx = cell % cols;
        const gz = Math.floor(cell / cols);
        const nextDist = dist[cur] + 1;
        for (let d = 0; d < 4; d += 1) {
          const nb = toIndex(gx + kDx[d], gz + kDz[d]);
          if (nb < 0 || !open[nb]) continue;
          const nxt = nb * maskSpan + (mask | coinMask[nb]);
          if (dist[nxt] >= 0) continue;
          dist[nxt] = nextDist;
          prev[nxt] = cur;
          queue[tail++] = nxt;
        }
      }

      if (goalState >= 0) {
        out.solvable = true;
        out.par = dist[goalState];
        const trace = [];
        for (let st = goalState; st >= 0; st = prev[st]) {
          trace.push(Math.floor(st / maskSpan));
        }
        trace.reverse();
        out.path = trace.map((c) => cellPos(c));
      }
      return out;
    }
  }

  // Fallback for levels with many coins (> maxCoinsExact): all coins & exit are verified reachable
  out.solvable = true;
  out.par = Math.max(1, nCoins * 2);
  return out;
}

/**
 * Build a `doodle-level` v1 LevelSpec from a 2D editor grid.
 * Grid cell values: '' | 'wall' | 'player' | 'exit' | 'coin' | 'enemy' | 'hazard'
 *
 * @param {string[][]} grid - grid[row][col]
 * @param {{ tileSize?: number }} [options]
 */
export function gridToLevelSpec(grid, options = {}) {
  const tile = options.tileSize ?? TILE_SIZE;
  const rows = grid.length;
  const cols = rows > 0 ? grid[0].length : 0;
  const wallThick = Number((tile * 0.9).toFixed(2));
  const margin = (tile - wallThick) * 0.5;

  const used = Array.from({ length: rows }, () => new Uint8Array(cols));
  const walls = [];

  // 1. Merge horizontal wall runs of length >= 2
  for (let r = 0; r < rows; r += 1) {
    let c = 0;
    while (c < cols) {
      if (grid[r][c] === 'wall' && !used[r][c]) {
        let end = c;
        while (end + 1 < cols && grid[r][end + 1] === 'wall' && !used[r][end + 1]) {
          end += 1;
        }
        if (end > c) {
          for (let k = c; k <= end; k += 1) used[r][k] = 1;
          const z = r * tile + tile * 0.5;
          walls.push({
            polyline: [
              [Number((c * tile + margin).toFixed(3)), Number(z.toFixed(3))],
              [Number(((end + 1) * tile - margin).toFixed(3)), Number(z.toFixed(3))],
            ],
          });
        }
        c = end + 1;
      } else {
        c += 1;
      }
    }
  }

  // 2. Merge vertical wall runs (including singletons)
  for (let c = 0; c < cols; c += 1) {
    let r = 0;
    while (r < rows) {
      if (grid[r][c] === 'wall' && !used[r][c]) {
        let end = r;
        while (end + 1 < rows && grid[end + 1][c] === 'wall' && !used[end + 1][c]) {
          end += 1;
        }
        for (let k = r; k <= end; k += 1) used[k][c] = 1;
        const x = c * tile + tile * 0.5;
        walls.push({
          polyline: [
            [Number(x.toFixed(3)), Number((r * tile + margin).toFixed(3))],
            [Number(x.toFixed(3)), Number(((end + 1) * tile - margin).toFixed(3))],
          ],
        });
        r = end + 1;
      } else {
        r += 1;
      }
    }
  }

  const symbols = [];
  for (let r = 0; r < rows; r += 1) {
    for (let c = 0; c < cols; c += 1) {
      const cell = grid[r][c];
      if (!cell || cell === 'wall') continue;
      symbols.push({
        type: cell,
        x: Number((c * tile + tile * 0.5).toFixed(3)),
        z: Number((r * tile + tile * 0.5).toFixed(3)),
        yaw: 0,
      });
    }
  }

  return {
    format: 'doodle-level',
    version: 1,
    wallHeight: 3,
    wallThickness: wallThick,
    walls,
    symbols,
  };
}

/**
 * Rasterize any `doodle-level` v1 LevelSpec into a 2D editor grid.
 * @param {object | string} levelOrJson
 * @param {{ cols?: number, rows?: number, tileSize?: number }} [options]
 */
export function levelSpecToGrid(levelOrJson, options = {}) {
  const spec = ensureLevelSpec(levelOrJson);
  const cols = options.cols ?? DEFAULT_GRID_COLS;
  const rows = options.rows ?? DEFAULT_GRID_ROWS;
  const tile = options.tileSize ?? TILE_SIZE;
  const grid = Array.from({ length: rows }, () => Array(cols).fill(''));
  const scene = convertLevelToScene(spec);

  // Detect whether level already fits comfortably in [0..cols*tile, 0..rows*tile]
  const game = new DungeonSim(scene);
  const b = game.bounds();
  const fitsNative =
    b.minX >= -0.5 && b.maxX <= cols * tile + 0.5 && b.minZ >= -0.5 && b.maxZ <= rows * tile + 0.5;

  const spanX = Math.max(1, b.maxX - b.minX);
  const spanZ = Math.max(1, b.maxZ - b.minZ);
  const scale = fitsNative
    ? 1
    : Math.min(((cols - 1) * tile) / spanX, ((rows - 1) * tile) / spanZ);
  const offX = fitsNative ? 0 : (cols * tile - spanX * scale) * 0.5 - b.minX * scale;
  const offZ = fitsNative ? 0 : (rows * tile - spanZ * scale) * 0.5 - b.minZ * scale;

  const toCell = (wx, wz) => {
    const gx = Math.floor((wx * scale + offX) / tile);
    const gz = Math.floor((wz * scale + offZ) / tile);
    return [clamp(gx, 0, cols - 1), clamp(gz, 0, rows - 1)];
  };

  // Rasterize wall boxes onto grid cells
  for (let r = 0; r < rows; r += 1) {
    for (let c = 0; c < cols; c += 1) {
      const wx = (c * tile + tile * 0.5 - offX) / scale;
      const wz = (r * tile + tile * 0.5 - offZ) / scale;
      const pt = { x: wx, y: 0, z: wz };
      for (const box of scene.wallBoxes) {
        if (overlapsBox(pt, 0.25 / scale, box)) {
          grid[r][c] = 'wall';
          break;
        }
      }
    }
  }

  for (const sp of scene.spawns) {
    const { kind } = splitSpawnTag(sp.type);
    const [gx, gz] = toCell(sp.position.x, sp.position.z);
    if (kind === 'player') grid[gz][gx] = 'player';
    else if (kind === 'exit' || kind === 'door') grid[gz][gx] = 'exit';
    else if (kind === 'coin' || kind === 'treasure') grid[gz][gx] = 'coin';
    else if (kind === 'hazard' || kind === 'spike') grid[gz][gx] = 'hazard';
    else if (kind.startsWith('enemy')) grid[gz][gx] = 'enemy';
  }

  return grid;
}

/**
 * Convert an RGBA image buffer (e.g. uploaded photo / hand-drawn PNG) into a
 * `doodle-level` v1 LevelSpec + editor grid.
 * Uses WASM `photoRgbaToLevel` if available; otherwise runs pure-JS color-threshold capture.
 *
 * Color convention (matches Doodlebound paper-drawing legend):
 *   - Black / dark ink -> Wall
 *   - Green            -> Player spawn
 *   - Blue             -> Exit portal
 *   - Yellow / Gold    -> Coin
 *   - Red              -> Enemy (or Hazard)
 *
 * @param {Uint8ClampedArray | Uint8Array} rgba
 * @param {number} width
 * @param {number} height
 * @param {{ cols?: number, rows?: number }} [options]
 */
export function photoRgbaToLevel(rgba, width, height, options = {}) {
  const cols = options.cols ?? DEFAULT_GRID_COLS;
  const rows = options.rows ?? DEFAULT_GRID_ROWS;

  if (wasmInstance && typeof wasmInstance.photoRgbaToLevel === 'function') {
    try {
      const json = wasmInstance.photoRgbaToLevel(rgba, width, height);
      const parsed = fromLevelJson(json);
      if (parsed.ok && parsed.spec) {
        return {
          spec: parsed.spec,
          grid: levelSpecToGrid(parsed.spec, { cols, rows }),
          backend: 'wasm',
        };
      }
    } catch {
      // Fall back to pure-JS color-threshold capture.
    }
  }

  const grid = Array.from({ length: rows }, () => Array(cols).fill(''));
  const cellW = width / cols;
  const cellH = height / rows;

  const greenCandidates = [];
  const blueCandidates = [];

  for (let r = 0; r < rows; r += 1) {
    const y0 = Math.floor(r * cellH);
    const y1 = Math.max(y0 + 1, Math.floor((r + 1) * cellH));
    for (let c = 0; c < cols; c += 1) {
      const x0 = Math.floor(c * cellW);
      const x1 = Math.max(x0 + 1, Math.floor((c + 1) * cellW));

      let total = 0;
      let darkCount = 0;
      let greenCount = 0;
      let blueCount = 0;
      let yellowCount = 0;
      let redCount = 0;

      for (let y = y0; y < y1; y += 1) {
        for (let x = x0; x < x1; x += 1) {
          const idx = (y * width + x) * 4;
          const a = rgba[idx + 3];
          if (a < 64) continue;
          const R = rgba[idx];
          const G = rgba[idx + 1];
          const B = rgba[idx + 2];
          total += 1;

          const maxC = Math.max(R, G, B);
          const minC = Math.min(R, G, B);
          const chroma = maxC - minC;
          const luma = 0.299 * R + 0.587 * G + 0.114 * B;

          if (G > R + 35 && G > B + 35 && G > 90) {
            greenCount += 1;
          } else if (B > R + 35 && B > G + 20 && B > 95) {
            blueCount += 1;
          } else if (R > 165 && G > 140 && B < 115 && Math.abs(R - G) < 75) {
            yellowCount += 1;
          } else if (R > G + 45 && R > B + 45 && R > 120) {
            redCount += 1;
          } else if (luma < 92 && chroma < 45) {
            darkCount += 1;
          }
        }
      }

      if (total === 0) continue;
      const threshold = Math.max(1, total * 0.14);

      if (greenCount >= threshold && greenCount >= blueCount && greenCount >= redCount) {
        greenCandidates.push({ r, c, score: greenCount });
      } else if (blueCount >= threshold && blueCount >= redCount) {
        blueCandidates.push({ r, c, score: blueCount });
      } else if (yellowCount >= threshold) {
        grid[r][c] = 'coin';
      } else if (redCount >= threshold) {
        grid[r][c] = 'enemy';
      } else if (darkCount >= total * 0.24) {
        grid[r][c] = 'wall';
      }
    }
  }

  // Pick strongest green cell as Player and strongest blue cell as Exit
  if (greenCandidates.length > 0) {
    greenCandidates.sort((a, b) => b.score - a.score);
    grid[greenCandidates[0].r][greenCandidates[0].c] = 'player';
  }
  if (blueCandidates.length > 0) {
    blueCandidates.sort((a, b) => b.score - a.score);
    grid[blueCandidates[0].r][blueCandidates[0].c] = 'exit';
  }

  return {
    spec: gridToLevelSpec(grid),
    grid,
    backend: 'js',
  };
}

/**
 * Helper to build a grid from compact ASCII art:
 *   # = wall, P = player, E = exit, C = coin, X = enemy, ^ = hazard, . = floor
 */
export function parseAsciiGrid(lines) {
  const map = {
    '#': 'wall',
    P: 'player',
    E: 'exit',
    C: 'coin',
    X: 'enemy',
    '^': 'hazard',
    '.': '',
    ' ': '',
  };
  return lines.map((row) => [...row].map((ch) => map[ch] ?? ''));
}

export const SAMPLE_LEVELS = [
  {
    id: 'corridor',
    name: 'The Doodle Corridor',
    description: 'Collect the coins and unlock the exit portal.',
    grid: parseAsciiGrid([
      '################',
      '#..............#',
      '#..P....#..C...#',
      '#.......#......#',
      '#...###.#.###..#',
      '#...C...#......#',
      '#.......#..###.#',
      '#.#####....C...#',
      '#.......#......#',
      '#...C...#...E..#',
      '#..............#',
      '################',
    ]),
  },
  {
    id: 'chase',
    name: 'Shadow Chase',
    description: 'Outsmart the red chaser while grabbing every coin.',
    grid: parseAsciiGrid([
      '################',
      '#..............#',
      '#..P...C....#..#',
      '#...........#..#',
      '#....####...#..#',
      '#....#......C..#',
      '#....#...X.....#',
      '#....####......#',
      '#..C........#..#',
      '#...........#E.#',
      '#..............#',
      '################',
    ]),
  },
  {
    id: 'gauntlet',
    name: 'Spike Gauntlet',
    description: 'Weave past spike hazards to reach the vault.',
    grid: parseAsciiGrid([
      '################',
      '#..............#',
      '#.P..^....C..^.#',
      '#....#....#....#',
      '#....#..^.#....#',
      '#..C.#....#..C.#',
      '#....#....#....#',
      '#..^.#..^.#....#',
      '#....#....#....#',
      '#....C....^..E.#',
      '#..............#',
      '################',
    ]),
  },
  {
    id: 'first-steps',
    name: 'First Steps',
    description: 'Clean starter sandbox — draw your own maze!',
    grid: parseAsciiGrid([
      '################',
      '#..............#',
      '#..............#',
      '#..............#',
      '#..............#',
      '#..P...C....E..#',
      '#..............#',
      '#..............#',
      '#..............#',
      '#..............#',
      '#..............#',
      '################',
    ]),
  },
];

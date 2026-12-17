/**
 * Ergonomic ES module wrapper around the Emscripten-compiled Charta WASM module
 * (`createChartaModule` exported by `charta_wasm.mjs`).
 */

function toLevelJsonString(level) {
  if (typeof level === 'string') return level;
  if (level && typeof level === 'object') return JSON.stringify(level);
  return '';
}

function toRgbaUint8Array(rgba) {
  if (rgba instanceof Uint8Array) return rgba;
  if (rgba instanceof Uint8ClampedArray) {
    return new Uint8Array(rgba.buffer, rgba.byteOffset, rgba.byteLength);
  }
  if (rgba instanceof ArrayBuffer) return new Uint8Array(rgba);
  if (ArrayBuffer.isView(rgba)) {
    return new Uint8Array(rgba.buffer, rgba.byteOffset, rgba.byteLength);
  }
  if (Array.isArray(rgba)) return Uint8Array.from(rgba);
  throw new TypeError('rgbaBytes must be a Uint8Array, Uint8ClampedArray, ArrayBuffer, or number[]');
}

export class DungeonSession {
  #raw;
  #disposed = false;

  constructor(rawSession) {
    this.#raw = rawSession;
  }

  #ensureOpen() {
    if (this.#disposed || !this.#raw) {
      throw new Error('DungeonSession has already been disposed');
    }
    return this.#raw;
  }

  loadFromLevelJson(levelJson) {
    return Boolean(this.#ensureOpen().loadFromLevelJson(toLevelJsonString(levelJson)));
  }

  step(moveX, moveZ, dt) {
    return Boolean(this.#ensureOpen().step(Number(moveX), Number(moveZ), Number(dt)));
  }

  stateJson() {
    return this.#ensureOpen().stateJson();
  }

  state() {
    return JSON.parse(this.stateJson());
  }

  stateDigest() {
    return this.#ensureOpen().stateDigest();
  }

  status() {
    return this.#ensureOpen().status();
  }

  isLoaded() {
    return Boolean(this.#ensureOpen().isLoaded());
  }

  dispose() {
    if (!this.#disposed && this.#raw) {
      this.#raw.delete();
      this.#raw = null;
      this.#disposed = true;
    }
  }
}

if (typeof Symbol !== 'undefined' && Symbol.dispose) {
  DungeonSession.prototype[Symbol.dispose] = function disposeSession() {
    this.dispose();
  };
}

export class ChartaRuntime {
  constructor(rawModule) {
    this.raw = rawModule;
  }

  verticalSliceSummary() {
    return JSON.parse(this.raw.verticalSliceSummary());
  }

  solveLevelJson(levelJson) {
    return JSON.parse(this.raw.solveLevelJson(toLevelJsonString(levelJson)));
  }

  repairLevelJson(levelJson) {
    return JSON.parse(this.raw.repairLevelJson(toLevelJsonString(levelJson)));
  }

  encodeShareCode(levelJson) {
    return this.raw.encodeShareCode(toLevelJsonString(levelJson));
  }

  decodeShareCode(share) {
    return JSON.parse(this.raw.decodeShareCode(String(share)));
  }

  verifyGhostReplay(levelJson, ghostShare) {
    return JSON.parse(
      this.raw.verifyGhostReplay(toLevelJsonString(levelJson), String(ghostShare))
    );
  }

  photoRgbaToLevel(rgbaBytes, width, height) {
    const bytes = toRgbaUint8Array(rgbaBytes);
    return JSON.parse(this.raw.photoRgbaToLevel(bytes, width | 0, height | 0));
  }

  createSession(levelJson) {
    const session = new DungeonSession(new this.raw.WasmDungeonSession());
    if (levelJson !== undefined) {
      const ok = session.loadFromLevelJson(levelJson);
      if (!ok) {
        session.dispose();
        throw new Error('Failed to load level JSON into WasmDungeonSession');
      }
    }
    return session;
  }
}

/**
 * Load and instantiate the Charta WebAssembly module.
 *
 * @param {object} [options]
 * @param {Function} [options.moduleFactory] Pre-imported `createChartaModule` factory.
 * @param {string|URL} [options.wasmModulePath] Path or URL to `charta_wasm.mjs`.
 * @param {object} [options.emscripten] Options forwarded to `createChartaModule(opts)`.
 * @returns {Promise<ChartaRuntime>}
 */
export async function loadCharta(options = {}) {
  let factory = options.moduleFactory;
  if (!factory) {
    const specifier =
      options.wasmModulePath instanceof URL
        ? options.wasmModulePath.href
        : options.wasmModulePath
          ? String(options.wasmModulePath)
          : new URL('./charta_wasm.mjs', import.meta.url).href;
    const imported = await import(specifier);
    factory = imported.default ?? imported.createChartaModule;
  }
  if (typeof factory !== 'function') {
    throw new Error('Could not resolve createChartaModule factory from WASM module');
  }
  const rawModule = await factory(options.emscripten ?? {});
  return new ChartaRuntime(rawModule);
}

export default loadCharta;

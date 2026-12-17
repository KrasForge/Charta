/**
 * Byte-exact JavaScript wire-format codec for Charta / Doodlebound (`charta_core`).
 *
 * Matches:
 *   - src/game/LevelShare.h  (`DDL1:` + FNV-1a 64-bit Crockford base32 + base64url)
 *   - src/game/GhostReplay.h (`DDG1:` + little-endian f64/u32/f32 replay payload)
 *   - src/game/LevelFormat.h (`doodle-level` v1 JSON schema)
 *   - Issue #472 canonical URL hash links (`#level=DDL1:...` & `#ghost=DDG1:...`)
 */

const textEncoder = new TextEncoder();
const textDecoder = new TextDecoder('utf-8', { fatal: false });

/** Maximum accepted wire payload size (1 MiB). */
export const MAX_WIRE_BYTES = 1024 * 1024;

// Wire-format FNV-1a seed preserved verbatim from src/game/LevelShare.h for DD- code parity.
const FNV1A_SEED = 1469598103934665603n;
const FNV1A_PRIME = 1099511628211n;
const U64_MASK = 0xffffffffffffffffn;

const CROCKFORD_ALPHABET = '0123456789ABCDEFGHJKMNPQRSTVWXYZ';
const BASE64URL_ALPHABET =
  'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';

const BASE64URL_DECODE_LUT = new Int16Array(256).fill(-1);
for (let i = 0; i < 64; i += 1) {
  BASE64URL_DECODE_LUT[BASE64URL_ALPHABET.charCodeAt(i)] = i;
}

function toBytes(input) {
  if (input instanceof Uint8Array) return input;
  if (typeof input === 'string') return textEncoder.encode(input);
  throw new TypeError('Expected string or Uint8Array');
}

/**
 * 64-bit FNV-1a hash matching IKore::game::detail::shareHash64 (LevelShare.h).
 * @param {string | Uint8Array} payload
 * @returns {bigint}
 */
export function fnv1a64(payload) {
  const bytes = toBytes(payload);
  let acc = FNV1A_SEED;
  for (let i = 0; i < bytes.length; i += 1) {
    acc ^= BigInt(bytes[i]);
    acc = (acc * FNV1A_PRIME) & U64_MASK;
  }
  return acc;
}

/**
 * Fixed-width Crockford Base32 encoding matching IKore::game::detail::encodeCrockford32.
 * @param {bigint} value
 * @param {number} [width=13]
 * @returns {string}
 */
export function encodeCrockford32(value, width = 13) {
  let v = BigInt(value) & U64_MASK;
  const out = new Array(width);
  for (let i = width - 1; i >= 0; i -= 1) {
    out[i] = CROCKFORD_ALPHABET[Number(v & 31n)];
    v >>= 5n;
  }
  return out.join('');
}

/**
 * Unpadded base64url encoder matching IKore::game::detail::toBase64Url.
 * @param {string | Uint8Array} input
 * @returns {string}
 */
export function base64UrlEncode(input) {
  const bytes = toBytes(input);
  const out = [];
  let acc = 0;
  let bits = 0;
  for (let i = 0; i < bytes.length; i += 1) {
    acc = (acc << 8) | bytes[i];
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out.push(BASE64URL_ALPHABET[(acc >> bits) & 63]);
    }
  }
  if (bits > 0) {
    out.push(BASE64URL_ALPHABET[(acc << (6 - bits)) & 63]);
  }
  return out.join('');
}

/**
 * Unpadded base64url decoder matching IKore::game::detail::fromBase64Url.
 * Returns null on invalid length or non-base64url characters.
 * @param {string} text
 * @returns {Uint8Array | null}
 */
export function base64UrlDecode(text) {
  if (typeof text !== 'string') return null;
  if (text.length % 4 === 1) return null;

  const out = new Uint8Array(Math.floor((text.length * 3) / 4));
  let outLen = 0;
  let acc = 0;
  let bits = 0;

  for (let i = 0; i < text.length; i += 1) {
    const code = text.charCodeAt(i);
    if (code >= 256) return null;
    const val = BASE64URL_DECODE_LUT[code];
    if (val < 0) return null;
    acc = (acc << 6) | val;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[outLen] = (acc >> bits) & 0xff;
      outLen += 1;
    }
  }
  return outLen === out.length ? out : out.subarray(0, outLen);
}

/**
 * Content-addressed DD- code matching IKore::game::shareCodeFor.
 * @param {string} levelJson
 * @returns {string}
 */
export function shareCodeFor(levelJson) {
  return `DD-${encodeCrockford32(fnv1a64(levelJson), 13)}`;
}

/**
 * Encode level JSON into a DDL1: share string matching IKore::game::encodeShare.
 * @param {string} levelJson
 * @returns {string}
 */
export function encodeShare(levelJson) {
  return `DDL1:${shareCodeFor(levelJson)}:${base64UrlEncode(levelJson)}`;
}

/**
 * Decode and verify a DDL1: share string matching IKore::game::decodeShare.
 * Enforces maxBytes (default 1 MiB).
 * @param {string} share
 * @param {{ maxBytes?: number }} [options]
 * @returns {{ ok: boolean, code: string, levelJson: string, error?: string }}
 */
export function decodeShare(share, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_WIRE_BYTES;
  if (typeof share !== 'string') {
    return { ok: false, code: '', levelJson: '', error: 'Share payload must be a string' };
  }
  if (share.length > maxBytes) {
    return { ok: false, code: '', levelJson: '', error: 'Share payload exceeds 1 MiB limit' };
  }
  const TAG = 'DDL1:';
  if (share.length <= TAG.length || !share.startsWith(TAG)) {
    return { ok: false, code: '', levelJson: '', error: 'Missing DDL1: prefix' };
  }
  const split = share.indexOf(':', TAG.length);
  if (split < 0) {
    return { ok: false, code: '', levelJson: '', error: 'Malformed DDL1: envelope' };
  }
  const code = share.slice(TAG.length, split);
  const encoded = share.slice(split + 1);

  const decodedBytes = base64UrlDecode(encoded);
  if (decodedBytes === null) {
    return { ok: false, code: '', levelJson: '', error: 'Invalid base64url payload' };
  }
  if (decodedBytes.length > maxBytes) {
    return { ok: false, code: '', levelJson: '', error: 'Decoded payload exceeds 1 MiB limit' };
  }

  const levelJson = textDecoder.decode(decodedBytes);
  const expectedCode = `DD-${encodeCrockford32(fnv1a64(decodedBytes), 13)}`;
  if (expectedCode !== code) {
    return { ok: false, code: '', levelJson: '', error: 'Checksum mismatch' };
  }
  return { ok: true, code, levelJson };
}

/**
 * Peek the target level code from a DDG1: ghost share string.
 * @param {string} share
 * @returns {string}
 */
export function peekGhostLevelCode(share) {
  const PREFIX = 'DDG1:';
  if (typeof share !== 'string' || share.length <= PREFIX.length || !share.startsWith(PREFIX)) {
    return '';
  }
  const sep = share.indexOf(':', PREFIX.length);
  return sep < 0 ? '' : share.slice(PREFIX.length, sep);
}

/**
 * Encode a ghost replay trace matching IKore::game::encodeGhost (GhostReplay.h).
 * Wire payload: little-endian f64 dt, u32 count, then count pairs of f32 (moveX, moveZ).
 * @param {string} levelJson
 * @param {{ dt: number, inputs: Array<{ moveX: number, moveZ: number }> }} trace
 * @returns {string}
 */
export function encodeGhost(levelJson, trace) {
  const inputs = Array.isArray(trace?.inputs) ? trace.inputs : [];
  const dt = Number(trace?.dt ?? 1 / 60);
  const buf = new ArrayBuffer(12 + inputs.length * 8);
  const view = new DataView(buf);
  view.setFloat64(0, dt, true);
  view.setUint32(8, inputs.length, true);
  for (let i = 0; i < inputs.length; i += 1) {
    view.setFloat32(12 + i * 8, inputs[i].moveX ?? 0, true);
    view.setFloat32(12 + i * 8 + 4, inputs[i].moveZ ?? 0, true);
  }
  const payload = new Uint8Array(buf);
  const traceCode = `DG-${encodeCrockford32(fnv1a64(payload), 13)}`;
  return `DDG1:${shareCodeFor(levelJson)}:${traceCode}:${base64UrlEncode(payload)}`;
}

/**
 * Decode and verify a DDG1: ghost share string matching IKore::game::decodeGhost.
 * If expectedLevelJson is provided, also checks levelCode matches shareCodeFor(expectedLevelJson).
 * @param {string} share
 * @param {string | null} [expectedLevelJson=null]
 * @param {{ maxBytes?: number }} [options]
 * @returns {{ ok: boolean, levelCode: string, traceCode: string, trace: { dt: number, inputs: Array<{ moveX: number, moveZ: number }> } | null, error?: string }}
 */
export function decodeGhost(share, expectedLevelJson = null, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_WIRE_BYTES;
  if (typeof share !== 'string') {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Ghost must be a string' };
  }
  if (share.length > maxBytes) {
    return {
      ok: false,
      levelCode: '',
      traceCode: '',
      trace: null,
      error: 'Ghost payload exceeds 1 MiB limit',
    };
  }
  const PREFIX = 'DDG1:';
  if (share.length <= PREFIX.length || !share.startsWith(PREFIX)) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Missing DDG1: prefix' };
  }
  const sep1 = share.indexOf(':', PREFIX.length);
  if (sep1 < 0) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Malformed DDG1: envelope' };
  }
  const sep2 = share.indexOf(':', sep1 + 1);
  if (sep2 < 0) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Malformed DDG1: envelope' };
  }

  const levelCode = share.slice(PREFIX.length, sep1);
  const traceCode = share.slice(sep1 + 1, sep2);
  const encoded = share.slice(sep2 + 1);

  if (!/^DD-[0-9A-HJKMNP-TV-Z]{13}$/.test(levelCode)) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Invalid level code' };
  }

  const payload = base64UrlDecode(encoded);
  if (payload === null) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Invalid base64url payload' };
  }
  if (payload.length > maxBytes || payload.length < 12) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Invalid ghost payload size' };
  }

  const expectedTraceCode = `DG-${encodeCrockford32(fnv1a64(payload), 13)}`;
  if (expectedTraceCode !== traceCode) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Ghost checksum mismatch' };
  }

  if (expectedLevelJson !== null && shareCodeFor(expectedLevelJson) !== levelCode) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Ghost level mismatch' };
  }

  const view = new DataView(payload.buffer, payload.byteOffset, payload.byteLength);
  const dt = view.getFloat64(0, true);
  const count = view.getUint32(8, true);
  if (12 + count * 8 !== payload.byteLength) {
    return { ok: false, levelCode: '', traceCode: '', trace: null, error: 'Truncated ghost inputs' };
  }

  const inputs = new Array(count);
  for (let i = 0; i < count; i += 1) {
    inputs[i] = {
      moveX: view.getFloat32(12 + i * 8, true),
      moveZ: view.getFloat32(12 + i * 8 + 4, true),
    };
  }
  return { ok: true, levelCode, traceCode, trace: { dt, inputs } };
}

function compactNum(val) {
  if (!Number.isFinite(val)) return '0';
  if (Object.is(val, -0)) return '0';
  if (Math.floor(val) === val && Math.abs(val) < 1e15) {
    return String(Math.trunc(val));
  }
  return Number(val.toPrecision(6)).toString();
}

function escapeJson(str) {
  let out = '';
  for (let i = 0; i < str.length; i += 1) {
    const ch = str[i];
    if (ch === '"') out += '\\"';
    else if (ch === '\\') out += '\\\\';
    else if (ch === '\n') out += '\\n';
    else if (ch === '\t') out += '\\t';
    else if (ch === '\r') out += '\\r';
    else out += ch;
  }
  return out;
}

/**
 * Serialize a LevelSpec into canonical `doodle-level` v1 JSON matching IKore::game::toLevelJson.
 * @param {{ wallHeight?: number, wallThickness?: number, walls?: Array<{ polyline: Array<[number, number] | { x: number, z: number }> }>, symbols?: Array<{ type: string, x: number, z: number, yaw?: number }> }} spec
 * @returns {string}
 */
export function toLevelJson(spec) {
  const wallHeight = spec?.wallHeight ?? 3;
  const wallThickness = spec?.wallThickness ?? 0.2;
  const walls = Array.isArray(spec?.walls) ? spec.walls : [];
  const symbols = Array.isArray(spec?.symbols) ? spec.symbols : [];

  let out = '{\n  "format": "doodle-level",\n  "version": 1,\n';
  out += `  "wallHeight": ${compactNum(wallHeight)},\n`;
  out += `  "wallThickness": ${compactNum(wallThickness)},\n`;
  out += '  "walls": [';
  for (let i = 0; i < walls.length; i += 1) {
    if (i > 0) out += ',';
    out += '\n    {"polyline": [';
    const pts = walls[i]?.polyline ?? [];
    for (let j = 0; j < pts.length; j += 1) {
      if (j > 0) out += ', ';
      const pt = pts[j];
      const x = Array.isArray(pt) ? pt[0] : pt.x;
      const z = Array.isArray(pt) ? pt[1] : pt.z;
      out += `[${compactNum(x)}, ${compactNum(z)}]`;
    }
    out += ']}';
  }
  out += walls.length === 0 ? ']' : '\n  ]';
  out += ',\n  "symbols": [';
  for (let i = 0; i < symbols.length; i += 1) {
    if (i > 0) out += ',';
    const s = symbols[i];
    out += `\n    {"type": "${escapeJson(String(s.type ?? ''))}", "x": ${compactNum(s.x ?? 0)}, "z": ${compactNum(s.z ?? 0)}, "yaw": ${compactNum(s.yaw ?? 0)}}`;
  }
  out += symbols.length === 0 ? ']' : '\n  ]';
  out += '\n}\n';
  return out;
}

/**
 * Parse `doodle-level` v1 JSON into a normalized LevelSpec matching IKore::game::fromLevelJson.
 * @param {string} text
 * @returns {{ ok: boolean, spec: { format: string, version: number, wallHeight: number, wallThickness: number, walls: Array<{ polyline: Array<[number, number]> }>, symbols: Array<{ type: string, x: number, z: number, yaw: number }> } | null, error?: string }}
 */
export function fromLevelJson(text) {
  if (typeof text !== 'string' || text.length === 0) {
    return { ok: false, spec: null, error: 'Empty level JSON' };
  }
  if (text.length > MAX_WIRE_BYTES) {
    return { ok: false, spec: null, error: 'Level JSON exceeds 1 MiB limit' };
  }
  let root;
  try {
    root = JSON.parse(text);
  } catch (err) {
    return { ok: false, spec: null, error: `Invalid JSON: ${err.message}` };
  }
  if (!root || typeof root !== 'object' || Array.isArray(root)) {
    return { ok: false, spec: null, error: 'Level JSON root must be an object' };
  }
  if (root.format !== undefined && root.format !== 'doodle-level') {
    return { ok: false, spec: null, error: `Unsupported format: ${root.format}` };
  }
  if (root.version !== undefined && root.version !== 1) {
    return { ok: false, spec: null, error: `Unsupported version: ${root.version}` };
  }

  const spec = {
    format: 'doodle-level',
    version: 1,
    wallHeight: typeof root.wallHeight === 'number' && Number.isFinite(root.wallHeight) ? root.wallHeight : 3,
    wallThickness:
      typeof root.wallThickness === 'number' && Number.isFinite(root.wallThickness)
        ? root.wallThickness
        : 0.2,
    walls: [],
    symbols: [],
  };

  if (Array.isArray(root.walls)) {
    for (const w of root.walls) {
      const polyline = [];
      if (w && Array.isArray(w.polyline)) {
        for (const pt of w.polyline) {
          if (Array.isArray(pt) && pt.length >= 2) {
            const x = Number(pt[0]);
            const z = Number(pt[1]);
            if (Number.isFinite(x) && Number.isFinite(z)) {
              polyline.push([x, z]);
            }
          }
        }
      }
      spec.walls.push({ polyline });
    }
  }

  if (Array.isArray(root.symbols)) {
    for (const s of root.symbols) {
      if (!s || typeof s !== 'object') continue;
      const x = Number(s.x ?? 0);
      const z = Number(s.z ?? 0);
      const yaw = Number(s.yaw ?? 0);
      spec.symbols.push({
        type: String(s.type ?? ''),
        x: Number.isFinite(x) ? x : 0,
        z: Number.isFinite(z) ? z : 0,
        yaw: Number.isFinite(yaw) ? yaw : 0,
      });
    }
  }

  return { ok: true, spec };
}

/**
 * Format canonical URL hash links matching Issue #472 (`#level=DDL1:...` and `#ghost=DDG1:...`).
 * @param {{ level?: string | null, ghost?: string | null }} params
 * @returns {string}
 */
export function formatShareHash({ level = null, ghost = null } = {}) {
  const parts = [];
  if (level != null && level !== '') {
    const check = decodeShare(level);
    if (!check.ok) {
      throw new Error(`Invalid DDL1 level share: ${check.error}`);
    }
    parts.push(`level=${level}`);
  }
  if (ghost != null && ghost !== '') {
    const check = decodeGhost(ghost);
    if (!check.ok) {
      throw new Error(`Invalid DDG1 ghost share: ${check.error}`);
    }
    parts.push(`ghost=${ghost}`);
  }
  if (parts.length === 0) {
    return '';
  }
  const hash = `#${parts.join('&')}`;
  if (hash.length > MAX_WIRE_BYTES) {
    throw new RangeError('Share hash exceeds 1 MiB limit');
  }
  return hash;
}

/**
 * Parse canonical URL hash links (`#level=DDL1:...` and/or `#ghost=DDG1:...`).
 * Rejects malformed tokens, checksum mismatches, and payloads > 1 MiB.
 * @param {string} hashOrUrl
 * @param {{ maxBytes?: number }} [options]
 * @returns {{
 *   ok: boolean,
 *   level: { share: string, code: string, levelJson: string } | null,
 *   ghost: { share: string, levelCode: string, traceCode: string, trace: { dt: number, inputs: Array<{ moveX: number, moveZ: number }> } } | null,
 *   error?: string
 * }}
 */
export function parseShareHash(hashOrUrl, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_WIRE_BYTES;
  if (typeof hashOrUrl !== 'string') {
    return { ok: false, level: null, ghost: null, error: 'Hash must be a string' };
  }
  if (hashOrUrl.length > maxBytes) {
    return { ok: false, level: null, ghost: null, error: 'Hash exceeds 1 MiB limit' };
  }

  let raw = hashOrUrl.trim();
  const hashIdx = raw.indexOf('#');
  if (hashIdx >= 0) {
    raw = raw.slice(hashIdx + 1);
  }
  if (raw.length === 0) {
    return { ok: false, level: null, ghost: null, error: 'Empty hash' };
  }

  const pairs = raw.split('&');
  let rawLevel = null;
  let rawGhost = null;

  for (const pair of pairs) {
    if (!pair) continue;
    const eq = pair.indexOf('=');
    if (eq < 0) {
      return { ok: false, level: null, ghost: null, error: 'Malformed hash parameter' };
    }
    const key = pair.slice(0, eq);
    let val = pair.slice(eq + 1);
    try {
      val = decodeURIComponent(val);
    } catch {
      return { ok: false, level: null, ghost: null, error: 'Invalid percent-encoding in hash' };
    }
    if (key === 'level') {
      if (rawLevel !== null) {
        return { ok: false, level: null, ghost: null, error: 'Duplicate level parameter' };
      }
      rawLevel = val;
    } else if (key === 'ghost') {
      if (rawGhost !== null) {
        return { ok: false, level: null, ghost: null, error: 'Duplicate ghost parameter' };
      }
      rawGhost = val;
    }
  }

  if (rawLevel === null && rawGhost === null) {
    return { ok: false, level: null, ghost: null, error: 'No level or ghost parameter found' };
  }

  let level = null;
  if (rawLevel !== null) {
    const decoded = decodeShare(rawLevel, { maxBytes });
    if (!decoded.ok) {
      return { ok: false, level: null, ghost: null, error: `Invalid level: ${decoded.error}` };
    }
    level = { share: rawLevel, code: decoded.code, levelJson: decoded.levelJson };
  }

  let ghost = null;
  if (rawGhost !== null) {
    const decoded = decodeGhost(rawGhost, level ? level.levelJson : null, { maxBytes });
    if (!decoded.ok) {
      return { ok: false, level: null, ghost: null, error: `Invalid ghost: ${decoded.error}` };
    }
    ghost = {
      share: rawGhost,
      levelCode: decoded.levelCode,
      traceCode: decoded.traceCode,
      trace: decoded.trace,
    };
  }

  return { ok: true, level, ghost };
}

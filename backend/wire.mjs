// Zero-dependency wire format validators & encoders matching charta_core C++ headers byte-for-byte:
//   - src/game/LevelShare.h   (DDL1:<DD-XXXXXXXXXXXXX>:<base64url>, FNV-1a 64-bit, Crockford32)
//   - src/game/GhostReplay.h  (DDG1:<DD-...>:<DG-...>:<base64url>, little-endian binary RunTrace)
//   - src/game/SaveSync.h     (IKSAVE1 <fnv1a64>\n<body>, SaveData codec & last-writer-wins tie-break)

export const FNV1A64_OFFSET_BASIS = 1469598103934665603n; // Matches LevelShare.h shareHash64()
export const FNV1A64_PRIME = 1099511628211n;
export const UINT64_MASK = 0xffffffffffffffffn;

export const MAX_LEVEL_BYTES = 1024 * 1024; // 1 MiB
export const MAX_GHOST_BYTES = 1024 * 1024; // 1 MiB
export const MAX_SAVE_BYTES = 1024 * 1024;  // 1 MiB
export const MAX_TRACE_STEPS = 1000000;     // Matches Leaderboard.h kMaxTraceSteps
export const SAVE_VERSION = 2;              // Matches SaveSync.h kSaveVersion

const CROCKFORD_ALPHABET = '0123456789ABCDEFGHJKMNPQRSTVWXYZ';
const BASE64URL_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';

const BASE64URL_LUT = (() => {
  const lut = new Int16Array(256);
  lut.fill(-1);
  for (let i = 0; i < 64; i++) {
    lut[BASE64URL_ALPHABET.charCodeAt(i)] = i;
  }
  return lut;
})();

const LEVEL_CODE_RE = /^DD-[0-9A-HJKMNP-TV-Z]{13}$/;
const GHOST_CODE_RE = /^DG-[0-9A-HJKMNP-TV-Z]{13}$/;

const textEncoder = new TextEncoder();
const textDecoderFatal = new TextDecoder('utf-8', { fatal: true });
const textDecoderLossy = new TextDecoder('utf-8', { fatal: false });

/**
 * Convert a string or Uint8Array into UTF-8 bytes.
 * @param {string | Uint8Array} input
 * @returns {Uint8Array}
 */
export function toBytes(input) {
  if (input instanceof Uint8Array) return input;
  if (typeof input === 'string') return textEncoder.encode(input);
  throw new TypeError('Expected string or Uint8Array');
}

/**
 * Wire-format FNV-1a 64-bit hash matching IKore::game::detail::shareHash64 / fnv1a64.
 * @param {string | Uint8Array} payload
 * @returns {bigint}
 */
export function fnv1a64(payload) {
  const bytes = toBytes(payload);
  let acc = FNV1A64_OFFSET_BASIS;
  for (let i = 0; i < bytes.length; i++) {
    acc ^= BigInt(bytes[i]);
    acc = (acc * FNV1A64_PRIME) & UINT64_MASK;
  }
  return acc;
}

/**
 * Encode an unsigned 64-bit BigInt as fixed-width Crockford Base32.
 * Matches IKore::game::detail::encodeCrockford32.
 * @param {bigint} value
 * @param {number} [width=13]
 * @returns {string}
 */
export function encodeCrockford32(value, width = 13) {
  let v = BigInt.asUintN(64, value);
  const chars = new Array(width);
  for (let i = width - 1; i >= 0; i--) {
    chars[i] = CROCKFORD_ALPHABET[Number(v & 31n)];
    v >>= 5n;
  }
  return chars.join('');
}

/**
 * Encode bytes or UTF-8 text into unpadded base64url.
 * Matches IKore::game::detail::toBase64Url.
 * @param {string | Uint8Array} input
 * @returns {string}
 */
export function toBase64Url(input) {
  const bytes = toBytes(input);
  const out = [];
  let acc = 0;
  let bits = 0;
  for (let i = 0; i < bytes.length; i++) {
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
 * Decode unpadded base64url into Uint8Array, or return null on invalid input.
 * Matches IKore::game::detail::fromBase64Url.
 * @param {string} text
 * @returns {Uint8Array | null}
 */
export function fromBase64Url(text) {
  if (typeof text !== 'string') return null;
  if (text.length % 4 === 1) return null;

  const out = new Uint8Array(Math.floor((text.length * 3) / 4));
  let pos = 0;
  let acc = 0;
  let bits = 0;
  for (let i = 0; i < text.length; i++) {
    const ch = text.charCodeAt(i);
    if (ch > 255) return null;
    const val = BASE64URL_LUT[ch];
    if (val < 0) return null;
    acc = (acc << 6) | val;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[pos++] = (acc >> bits) & 0xff;
    }
  }
  return pos === out.length ? out : out.subarray(0, pos);
}

/**
 * Check whether a string is a syntactically valid DD- level share code.
 * @param {string} code
 * @returns {boolean}
 */
export function isValidLevelCode(code) {
  return typeof code === 'string' && LEVEL_CODE_RE.test(code);
}

/**
 * Check whether a string is a syntactically valid DG- ghost trace code.
 * @param {string} code
 * @returns {boolean}
 */
export function isValidGhostCode(code) {
  return typeof code === 'string' && GHOST_CODE_RE.test(code);
}

/**
 * Compute content-addressed level code DD-XXXXXXXXXXXXX.
 * Matches IKore::game::shareCodeFor.
 * @param {string | Uint8Array} levelJson
 * @returns {string}
 */
export function shareCodeFor(levelJson) {
  return 'DD-' + encodeCrockford32(fnv1a64(levelJson), 13);
}

/**
 * Compute tagged payload code (e.g. DG-XXXXXXXXXXXXX).
 * Matches IKore::game::detail::taggedPayloadCode.
 * @param {string} tag
 * @param {string | Uint8Array} payload
 * @returns {string}
 */
export function taggedPayloadCode(tag, payload) {
  return tag + encodeCrockford32(fnv1a64(payload), 13);
}

/**
 * Encode raw level JSON into a DDL1: share string.
 * Matches IKore::game::encodeShare.
 * @param {string} levelJson
 * @returns {string}
 */
export function encodeLevelShare(levelJson) {
  return `DDL1:${shareCodeFor(levelJson)}:${toBase64Url(levelJson)}`;
}

/**
 * Validate and decode a DDL1:<DD-XXXXXXXXXXXXX>:<base64url> level share string.
 * Verifies prefix, base64url decode, FNV-1a Crockford32 digest, <= maxBytes limit,
 * and valid doodle-level v1 JSON header.
 *
 * @param {string} wire
 * @param {{ maxBytes?: number }} [options]
 */
export function validateLevelShare(wire, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_LEVEL_BYTES;

  if (typeof wire !== 'string' || wire.length === 0) {
    return { ok: false, reason: 'invalid_prefix', status: 400, error: 'Missing DDL1: level share string' };
  }
  if (!wire.startsWith('DDL1:')) {
    return { ok: false, reason: 'invalid_prefix', status: 400, error: 'Level share must start with DDL1:' };
  }

  // Fast upper-bound rejection before allocating decoded byte buffers.
  const maxEncodedLen = Math.ceil((maxBytes * 4) / 3) + 64;
  if (wire.length > maxEncodedLen) {
    return { ok: false, reason: 'too_large', status: 413, error: `Level share exceeds ${maxBytes} byte limit` };
  }

  const split = wire.indexOf(':', 5);
  if (split === -1) {
    return { ok: false, reason: 'invalid_format', status: 400, error: 'Malformed DDL1: envelope (missing payload separator)' };
  }

  const code = wire.slice(5, split);
  const encoded = wire.slice(split + 1);

  if (!LEVEL_CODE_RE.test(code)) {
    return { ok: false, reason: 'invalid_code', status: 400, error: 'Invalid DD- Crockford32 level code' };
  }

  const decodedBytes = fromBase64Url(encoded);
  if (decodedBytes === null) {
    return { ok: false, reason: 'invalid_base64', status: 400, error: 'Invalid base64url payload in DDL1: share' };
  }

  if (decodedBytes.length > maxBytes) {
    return { ok: false, reason: 'too_large', status: 413, error: `Decoded level exceeds ${maxBytes} byte limit` };
  }

  const expectedCode = shareCodeFor(decodedBytes);
  if (expectedCode !== code) {
    return { ok: false, reason: 'checksum_mismatch', status: 400, error: 'Level share checksum does not match payload' };
  }

  let levelJson;
  try {
    levelJson = textDecoderFatal.decode(decodedBytes);
  } catch {
    return { ok: false, reason: 'invalid_utf8', status: 400, error: 'Level payload is not valid UTF-8' };
  }

  let parsed;
  try {
    parsed = JSON.parse(levelJson);
  } catch {
    return { ok: false, reason: 'invalid_json', status: 400, error: 'Level payload is not valid JSON' };
  }

  if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) {
    return { ok: false, reason: 'invalid_level_header', status: 400, error: 'Level payload must be a JSON object' };
  }
  if (parsed.format !== 'doodle-level' || parsed.version !== 1) {
    return {
      ok: false,
      reason: 'invalid_level_header',
      status: 400,
      error: 'Level JSON must declare {"format": "doodle-level", "version": 1}',
    };
  }
  if (parsed.walls !== undefined && !Array.isArray(parsed.walls)) {
    return { ok: false, reason: 'invalid_level_header', status: 400, error: 'Level "walls" field must be an array' };
  }
  if (parsed.symbols !== undefined && !Array.isArray(parsed.symbols)) {
    return { ok: false, reason: 'invalid_level_header', status: 400, error: 'Level "symbols" field must be an array' };
  }

  const walls = Array.isArray(parsed.walls) ? parsed.walls : [];
  const symbols = Array.isArray(parsed.symbols) ? parsed.symbols : [];
  let hasPlayer = false;
  let hasExit = false;
  let coinCount = 0;
  let enemyCount = 0;

  for (const sym of symbols) {
    if (!sym || typeof sym !== 'object') continue;
    if (sym.type === 'player') hasPlayer = true;
    else if (sym.type === 'exit') hasExit = true;
    else if (sym.type === 'coin') coinCount++;
    else if (sym.type === 'enemy') enemyCount++;
  }

  return {
    ok: true,
    code,
    levelJson,
    level: parsed,
    byteLength: decodedBytes.length,
    stats: {
      wallCount: walls.length,
      symbolCount: symbols.length,
      hasPlayer,
      hasExit,
      coinCount,
      enemyCount,
    },
  };
}

/**
 * Encode a RunTrace into a DDG1: ghost share string.
 * Matches IKore::game::encodeGhost byte-for-byte.
 *
 * @param {string} levelCodeOrJson - Either an existing DD-... code or raw levelJson
 * @param {{ dt: number, inputs: Array<{ moveX: number, moveZ: number }> }} trace
 * @returns {string}
 */
export function encodeGhostShare(levelCodeOrJson, trace) {
  const levelCode = isValidLevelCode(levelCodeOrJson)
    ? levelCodeOrJson
    : shareCodeFor(levelCodeOrJson);
  const inputs = trace.inputs ?? [];
  const buf = new ArrayBuffer(12 + inputs.length * 8);
  const view = new DataView(buf);
  view.setFloat64(0, trace.dt, true);
  view.setUint32(8, inputs.length, true);
  let offset = 12;
  for (let i = 0; i < inputs.length; i++) {
    view.setFloat32(offset, inputs[i].moveX, true);
    view.setFloat32(offset + 4, inputs[i].moveZ, true);
    offset += 8;
  }
  const bytes = new Uint8Array(buf);
  const traceCode = taggedPayloadCode('DG-', bytes);
  return `DDG1:${levelCode}:${traceCode}:${toBase64Url(bytes)}`;
}

/**
 * Validate and parse a DDG1:<DD-...>:<DG-...>:<base64url> ghost replay wire string.
 * Verifies prefix, level code, FNV-1a Crockford32 payload digest, and exact binary layout:
 *   f64 LE dt (8 bytes) + u32 LE count (4 bytes) + count * (f32 LE moveX, f32 LE moveZ).
 *
 * @param {string} wire
 * @param {{
 *   expectedLevelCode?: string | null,
 *   maxBytes?: number,
 *   maxTicks?: number,
 *   requireNonEmpty?: boolean,
 *   includeInputs?: boolean,
 * }} [options]
 */
export function validateGhostShare(wire, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_GHOST_BYTES;
  const maxTicks = options.maxTicks ?? MAX_TRACE_STEPS;
  const expectedLevelCode = options.expectedLevelCode ?? null;
  const requireNonEmpty = options.requireNonEmpty ?? false;
  const includeInputs = options.includeInputs ?? false;

  if (typeof wire !== 'string' || wire.length === 0) {
    return { ok: false, reason: 'invalid_prefix', status: 400, error: 'Missing DDG1: ghost share string' };
  }
  if (!wire.startsWith('DDG1:')) {
    return { ok: false, reason: 'invalid_prefix', status: 400, error: 'Ghost share must start with DDG1:' };
  }

  const maxEncodedLen = Math.ceil((maxBytes * 4) / 3) + 80;
  if (wire.length > maxEncodedLen) {
    return { ok: false, reason: 'too_large', status: 413, error: `Ghost share exceeds ${maxBytes} byte limit` };
  }

  const sep1 = wire.indexOf(':', 5);
  if (sep1 === -1) {
    return { ok: false, reason: 'invalid_format', status: 400, error: 'Malformed DDG1: envelope (missing trace code)' };
  }
  const sep2 = wire.indexOf(':', sep1 + 1);
  if (sep2 === -1) {
    return { ok: false, reason: 'invalid_format', status: 400, error: 'Malformed DDG1: envelope (missing payload)' };
  }

  const levelCode = wire.slice(5, sep1);
  const traceCode = wire.slice(sep1 + 1, sep2);
  const encoded = wire.slice(sep2 + 1);

  if (!LEVEL_CODE_RE.test(levelCode)) {
    return { ok: false, reason: 'invalid_level_code', status: 400, error: 'Invalid DD- level code in DDG1: envelope' };
  }
  if (!GHOST_CODE_RE.test(traceCode)) {
    return { ok: false, reason: 'invalid_trace_code', status: 400, error: 'Invalid DG- trace code in DDG1: envelope' };
  }
  if (expectedLevelCode !== null && levelCode !== expectedLevelCode) {
    return {
      ok: false,
      reason: 'level_code_mismatch',
      status: 400,
      error: `Ghost replay targets level ${levelCode}, expected ${expectedLevelCode}`,
    };
  }

  const payloadBytes = fromBase64Url(encoded);
  if (payloadBytes === null) {
    return { ok: false, reason: 'invalid_base64', status: 400, error: 'Invalid base64url payload in DDG1: share' };
  }

  if (payloadBytes.length > maxBytes) {
    return { ok: false, reason: 'too_large', status: 413, error: `Decoded ghost payload exceeds ${maxBytes} byte limit` };
  }

  const expectedTraceCode = taggedPayloadCode('DG-', payloadBytes);
  if (expectedTraceCode !== traceCode) {
    return { ok: false, reason: 'checksum_mismatch', status: 400, error: 'Ghost replay checksum does not match payload' };
  }

  if (payloadBytes.length < 12) {
    return {
      ok: false,
      reason: 'invalid_binary_header',
      status: 400,
      error: 'Ghost binary payload must be at least 12 bytes (f64 dt + u32 count)',
    };
  }

  const view = new DataView(payloadBytes.buffer, payloadBytes.byteOffset, payloadBytes.byteLength);
  const dt = view.getFloat64(0, true);
  const count = view.getUint32(8, true);

  if (!Number.isFinite(dt) || dt <= 0) {
    return { ok: false, reason: 'invalid_timestep', status: 400, error: 'Ghost replay timestep dt must be finite and positive' };
  }
  if (count > maxTicks) {
    return { ok: false, reason: 'trace_too_long', status: 400, error: `Ghost trace tick count ${count} exceeds ${maxTicks}` };
  }
  if (requireNonEmpty && count === 0) {
    return { ok: false, reason: 'empty_trace', status: 400, error: 'Ghost trace must contain at least 1 input tick' };
  }

  const expectedSize = 12 + count * 8;
  if (payloadBytes.length !== expectedSize) {
    return {
      ok: false,
      reason: 'invalid_payload_size',
      status: 400,
      error: `Ghost binary size ${payloadBytes.length} does not match header count (${expectedSize} expected)`,
    };
  }

  const inputs = includeInputs ? new Array(count) : null;
  let offset = 12;
  for (let i = 0; i < count; i++) {
    const moveX = view.getFloat32(offset, true);
    const moveZ = view.getFloat32(offset + 4, true);
    if (!Number.isFinite(moveX) || !Number.isFinite(moveZ)) {
      return { ok: false, reason: 'invalid_input_sample', status: 400, error: 'Ghost trace contains non-finite input sample' };
    }
    if (inputs !== null) {
      inputs[i] = { moveX, moveZ };
    }
    offset += 8;
  }

  const clearTime = count * dt;
  const timeMs = Math.round(clearTime * 1000);

  const result = {
    ok: true,
    levelCode,
    traceCode,
    dt,
    ticks: count,
    clearTime,
    timeMs,
    byteLength: payloadBytes.length,
  };
  if (inputs !== null) result.inputs = inputs;
  return result;
}

// ---------------------------------------------------------------------------
// IKSAVE1 framing, SaveData codec, and SaveSync.h last-writer-wins tie-break
// ---------------------------------------------------------------------------

function decodeSaveToken(token) {
  const bytes = fromBase64Url(token);
  if (bytes === null) return '';
  return textDecoderLossy.decode(bytes);
}

function compareUtf8Bytes(a, b) {
  const ba = textEncoder.encode(a);
  const bb = textEncoder.encode(b);
  const len = Math.min(ba.length, bb.length);
  for (let i = 0; i < len; i++) {
    if (ba[i] !== bb[i]) return ba[i] - bb[i];
  }
  return ba.length - bb.length;
}

function parseCppInt(tok) {
  if (tok === undefined) return null;
  const m = /^[+-]?[0-9]+/.exec(tok);
  if (!m) return null;
  const val = Number.parseInt(m[0], 10);
  return Number.isFinite(val) ? val : null;
}

function parseCppUint64(tok) {
  if (tok === undefined) return null;
  const m = /^\+?[0-9]+/.exec(tok);
  if (!m) return null;
  const digits = m[0].startsWith('+') ? m[0].slice(1) : m[0];
  try {
    const val = BigInt(digits);
    return val <= UINT64_MASK ? val : null;
  } catch {
    return null;
  }
}

/**
 * Deserialize an unframed SaveData body into a JS object matching IKore::game::deserialize.
 * Always migrates version to SAVE_VERSION (2).
 *
 * @param {string} text
 */
export function deserializeSave(text) {
  const data = {
    version: SAVE_VERSION,
    profile: '',
    progress: new Map(),
    settings: new Map(),
    authoredLevels: [],
    savedReplays: [],
    updatedAt: 0n,
  };

  const lines = text.split('\n');
  for (let i = 0; i < lines.length; i++) {
    const trimmed = lines[i].trim();
    if (trimmed.length === 0) continue;
    const tokens = trimmed.split(/\s+/);
    const tag = tokens[0];
    if (tag === 'save') {
      // Parsed for compatibility; migrate() normalizes to SAVE_VERSION (2).
      parseCppInt(tokens[1]);
    } else if (tag === 'profile') {
      if (tokens.length >= 2) data.profile = decodeSaveToken(tokens[1]);
    } else if (tag === 'clock') {
      const parsed = parseCppUint64(tokens[1]);
      if (parsed !== null) data.updatedAt = parsed;
    } else if (tag === 'setting') {
      if (tokens.length >= 2) {
        const k = decodeSaveToken(tokens[1]);
        const v = tokens.length >= 3 ? decodeSaveToken(tokens[2]) : '';
        data.settings.set(k, v);
      }
    } else if (tag === 'progress') {
      if (tokens.length >= 3) {
        const id = decodeSaveToken(tokens[1]);
        const stars = parseCppInt(tokens[2]);
        if (stars !== null) {
          const timeMs = tokens.length >= 4 ? (parseCppInt(tokens[3]) ?? 0) : 0;
          data.progress.set(id, { bestStars: stars, bestTimeMs: timeMs });
        }
      }
    } else if (tag === 'level') {
      if (tokens.length >= 2) data.authoredLevels.push(tokens[1]);
    } else if (tag === 'replay') {
      if (tokens.length >= 2) data.savedReplays.push(tokens[1]);
    }
  }

  data.version = SAVE_VERSION;
  return data;
}

/**
 * Serialize a SaveData object byte-for-byte identically to IKore::game::serialize.
 * Keys in settings and progress are sorted by raw UTF-8 byte order (matching std::map<std::string, ...>).
 *
 * @param {{
 *   version?: number,
 *   profile?: string,
 *   updatedAt?: bigint | number | string,
 *   settings?: Map<string, string> | Record<string, string>,
 *   progress?: Map<string, { bestStars: number, bestTimeMs: number }> | Record<string, { bestStars: number, bestTimeMs: number }>,
 *   authoredLevels?: string[],
 *   savedReplays?: string[],
 * }} data
 * @returns {string}
 */
export function serializeSave(data) {
  const version = data.version ?? SAVE_VERSION;
  const profile = data.profile ?? '';
  const updatedAt = typeof data.updatedAt === 'bigint'
    ? BigInt.asUintN(64, data.updatedAt)
    : BigInt.asUintN(64, BigInt(data.updatedAt ?? 0));

  const settingsEntries = data.settings instanceof Map
    ? Array.from(data.settings.entries())
    : Object.entries(data.settings ?? {});
  settingsEntries.sort((a, b) => compareUtf8Bytes(a[0], b[0]));

  const progressEntries = data.progress instanceof Map
    ? Array.from(data.progress.entries())
    : Object.entries(data.progress ?? {});
  progressEntries.sort((a, b) => compareUtf8Bytes(a[0], b[0]));

  let out = '';
  out += `save ${version}\n`;
  out += `profile ${toBase64Url(profile)}\n`;
  out += `clock ${updatedAt.toString()}\n`;
  for (const [k, v] of settingsEntries) {
    out += `setting ${toBase64Url(k)} ${toBase64Url(v)}\n`;
  }
  for (const [id, rec] of progressEntries) {
    out += `progress ${toBase64Url(id)} ${rec.bestStars} ${rec.bestTimeMs}\n`;
  }
  for (const code of data.authoredLevels ?? []) {
    out += `level ${code}\n`;
  }
  for (const code of data.savedReplays ?? []) {
    out += `replay ${code}\n`;
  }
  return out;
}

/**
 * Wrap a save payload body in an IKSAVE1 header with FNV-1a 64-bit checksum.
 * Matches IKore::game::frameSave byte-for-byte.
 * @param {string} payload
 * @returns {string}
 */
export function frameSave(payload) {
  return `IKSAVE1 ${fnv1a64(payload).toString()}\n${payload}`;
}

/**
 * Validate an IKSAVE1 <fnv1a64>\n<body> framed save blob.
 * Verifies header tag, unsigned 64-bit checksum against body bytes, size limit,
 * and extracts clock (updatedAt) & profile via SaveSync.h deserialization.
 *
 * @param {string} framed
 * @param {{ maxBytes?: number }} [options]
 */
export function validateFramedSave(framed, options = {}) {
  const maxBytes = options.maxBytes ?? MAX_SAVE_BYTES;

  if (typeof framed !== 'string' || framed.length === 0) {
    return { ok: false, reason: 'invalid_header', status: 400, error: 'Missing IKSAVE1 framed save payload' };
  }

  const rawBytes = toBytes(framed);
  if (rawBytes.length > maxBytes) {
    return { ok: false, reason: 'too_large', status: 413, error: `Framed save exceeds ${maxBytes} byte limit` };
  }

  const split = framed.indexOf('\n');
  if (split === -1) {
    return { ok: false, reason: 'invalid_header', status: 400, error: 'Malformed IKSAVE1 frame (missing newline)' };
  }

  const headerLine = framed.slice(0, split).trim();
  const headerTokens = headerLine.split(/\s+/);
  if (headerTokens.length !== 2 || headerTokens[0] !== 'IKSAVE1') {
    return { ok: false, reason: 'invalid_header', status: 400, error: 'Expected header "IKSAVE1 <fnv1a64>"' };
  }

  const digestText = headerTokens[1];
  if (!/^[0-9]+$/.test(digestText)) {
    return { ok: false, reason: 'invalid_checksum', status: 400, error: 'Invalid decimal FNV-1a checksum in IKSAVE1 header' };
  }

  let expected;
  try {
    expected = BigInt(digestText);
  } catch {
    return { ok: false, reason: 'invalid_checksum', status: 400, error: 'Invalid checksum integer in IKSAVE1 header' };
  }
  if (expected > UINT64_MASK) {
    return { ok: false, reason: 'invalid_checksum', status: 400, error: 'IKSAVE1 checksum exceeds uint64 range' };
  }

  const body = framed.slice(split + 1);
  const actual = fnv1a64(body);
  if (actual !== expected) {
    return { ok: false, reason: 'checksum_mismatch', status: 400, error: 'IKSAVE1 checksum does not match save body' };
  }

  const save = deserializeSave(body);
  const canonicalBody = serializeSave(save);
  const canonicalHash = fnv1a64(canonicalBody);

  return {
    ok: true,
    framed,
    body,
    checksum: actual.toString(),
    save,
    updatedAt: save.updatedAt,
    profile: save.profile,
    canonicalHash,
    byteLength: rawBytes.length,
  };
}

/**
 * Deterministic last-writer-wins comparison matching IKore::game::syncLastWriterWins:
 *   1. Higher updatedAt (clock) wins.
 *   2. On clock tie, higher fnv1a64(serialize(save)) wins (order-independent).
 *   3. Equal clock and equal canonical hash yields source = 'equal'.
 *
 * Accepts either validated save results ({ save, framed, ... }) or raw SaveData objects.
 *
 * @template T
 * @param {T} local
 * @param {T} remote
 * @returns {{ source: 'local' | 'remote' | 'equal', winner: T }}
 */
export function compareSavesLastWriterWins(local, remote) {
  const localSave = local.save ?? local;
  const remoteSave = remote.save ?? remote;

  const localClock = typeof localSave.updatedAt === 'bigint'
    ? localSave.updatedAt
    : BigInt(localSave.updatedAt ?? 0);
  const remoteClock = typeof remoteSave.updatedAt === 'bigint'
    ? remoteSave.updatedAt
    : BigInt(remoteSave.updatedAt ?? 0);

  if (localClock > remoteClock) return { source: 'local', winner: local };
  if (remoteClock > localClock) return { source: 'remote', winner: remote };

  const lh = local.canonicalHash ?? fnv1a64(serializeSave(localSave));
  const rh = remote.canonicalHash ?? fnv1a64(serializeSave(remoteSave));

  if (rh > lh) return { source: 'remote', winner: remote };
  return { source: rh === lh ? 'equal' : 'local', winner: local };
}

/**
 * Format a uint64 BigInt clock safely for JSON: returns Number when <= MAX_SAFE_INTEGER,
 * otherwise returns its decimal string.
 * @param {bigint} value
 * @returns {number | string}
 */
export function formatClockForJson(value) {
  return value <= BigInt(Number.MAX_SAFE_INTEGER) ? Number(value) : value.toString();
}

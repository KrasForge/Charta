// Cloudflare Worker (Web Fetch API) for Charta UGC, leaderboards, weekly challenge, and cloud saves.
// Zero runtime dependencies; works in Cloudflare Workers (D1) and Node.js 22+ (MemoryStore / SQLite).

import { D1Store, MemoryStore } from './store.mjs';
import {
  MAX_GHOST_BYTES,
  MAX_LEVEL_BYTES,
  MAX_SAVE_BYTES,
  compareSavesLastWriterWins,
  fnv1a64,
  formatClockForJson,
  isValidLevelCode,
  validateFramedSave,
  validateGhostShare,
  validateLevelShare,
} from './wire.mjs';

export const SERVICE_NAME = 'charta-ugc-backend';
export const SERVICE_VERSION = '1.0.0';

export const SECONDS_PER_DAY = 86400;
export const SECONDS_PER_WEEK = 604800; // Matches WeeklyChallenge.h kSecondsPerWeek
// 1970-01-05T00:00:00Z — Monday of ISO week 1970-W02, aligning weekStart to Monday 00:00:00 UTC.
export const ISO_WEEK_EPOCH = 345600;

// Matches LevelCatalog.h LevelCatalog::weeklyPrompt()
export const WEEKLY_PROMPTS = Object.freeze([
  'Draw a castle keep',
  'Draw a twisting maze',
  'Draw a haunted manor',
  'Draw a treasure vault',
  'Draw a monster lair',
  'Draw an island fort',
]);

// HTTP body size limits (accommodating base64url ~4/3 expansion + JSON envelope over 1 MiB decoded limits).
const MAX_LEVEL_REQUEST_BYTES = Math.ceil((MAX_LEVEL_BYTES * 4) / 3) + 16 * 1024;
const MAX_REPLAY_REQUEST_BYTES = Math.ceil((MAX_GHOST_BYTES * 4) / 3) + 16 * 1024;
const MAX_SAVE_REQUEST_BYTES = MAX_SAVE_BYTES + 64 * 1024;

const SLOT_RE = /^[A-Za-z0-9._-]{1,64}$/;
const ISO_WEEK_RE = /^(\d{4})-W(\d{2})$/;

const textDecoder = new TextDecoder('utf-8', { fatal: false });

function week1MondayUnix(isoYear) {
  // ISO-8601: Jan 4 is always in week 1.
  const jan4Unix = Math.floor(Date.UTC(isoYear, 0, 4) / 1000);
  const jan4Dow = new Date(jan4Unix * 1000).getUTCDay(); // 0=Sun..6=Sat
  const offsetToMonday = (jan4Dow + 6) % 7; // Mon=0..Sun=6
  return jan4Unix - offsetToMonday * SECONDS_PER_DAY;
}

/**
 * Compute deterministic ISO-8601 week schedule, prompt, and FNV-1a seed for a Unix timestamp (seconds).
 * @param {number} unixSeconds
 */
export function getIsoWeekSchedule(unixSeconds) {
  const nowSec = Math.floor(unixSeconds);
  const weekIndex = Math.floor((nowSec - ISO_WEEK_EPOCH) / SECONDS_PER_WEEK);
  const weekStartUnix = ISO_WEEK_EPOCH + weekIndex * SECONDS_PER_WEEK;
  const weekEndUnix = weekStartUnix + SECONDS_PER_WEEK;

  // Thursday of the ISO week determines the ISO week-numbering year.
  const thursday = new Date((weekStartUnix + 3 * SECONDS_PER_DAY) * 1000);
  const isoYear = thursday.getUTCFullYear();
  const w1Monday = week1MondayUnix(isoYear);
  const isoWeekNumber = Math.floor((weekStartUnix - w1Monday) / SECONDS_PER_WEEK) + 1;
  const isoWeek = `${String(isoYear).padStart(4, '0')}-W${String(isoWeekNumber).padStart(2, '0')}`;

  const seedHash = fnv1a64(`charta-weekly:${isoWeek}`);
  const prompt = WEEKLY_PROMPTS[((weekIndex % WEEKLY_PROMPTS.length) + WEEKLY_PROMPTS.length) % WEEKLY_PROMPTS.length];

  return {
    isoWeek,
    weekIndex,
    prompt,
    seed: seedHash.toString(),
    seedHex: seedHash.toString(16).padStart(16, '0'),
    seedU32: Number(seedHash & 0xffffffffn),
    weekStart: new Date(weekStartUnix * 1000).toISOString(),
    weekEnd: new Date(weekEndUnix * 1000).toISOString(),
    weekStartUnix,
    weekEndUnix,
    timeRemaining: Math.max(0, weekEndUnix - nowSec),
  };
}

/**
 * Parse an ISO week string (YYYY-Www) into its Monday 00:00:00 UTC Unix timestamp, or null if invalid.
 * @param {string} weekParam
 * @returns {number | null}
 */
export function parseIsoWeek(weekParam) {
  const m = ISO_WEEK_RE.exec(weekParam);
  if (!m) return null;
  const year = Number.parseInt(m[1], 10);
  const weekNum = Number.parseInt(m[2], 10);
  if (weekNum < 1 || weekNum > 53) return null;
  const monday = week1MondayUnix(year) + (weekNum - 1) * SECONDS_PER_WEEK;
  const check = getIsoWeekSchedule(monday);
  return check.isoWeek === weekParam ? monday : null;
}

function corsHeaders(origin = '*') {
  return {
    'Access-Control-Allow-Origin': origin,
    'Access-Control-Allow-Methods': 'GET, POST, PUT, OPTIONS',
    'Access-Control-Allow-Headers': 'Content-Type, Accept, Authorization, X-Player',
    'Access-Control-Max-Age': '86400',
  };
}

function jsonResponse(data, status = 200, origin = '*') {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      'Content-Type': 'application/json; charset=utf-8',
      ...corsHeaders(origin),
    },
  });
}

function errorResponse(status, error, message, origin = '*') {
  return jsonResponse({ error, message }, status, origin);
}

async function readBodyLimited(request, maxBytes) {
  const clHeader = request.headers.get('content-length');
  if (clHeader !== null) {
    const cl = Number.parseInt(clHeader, 10);
    if (Number.isFinite(cl) && cl > maxBytes) {
      return { ok: false, status: 413, error: 'payload_too_large', message: `Request body exceeds ${maxBytes} byte limit` };
    }
  }

  if (request.body && typeof request.body.getReader === 'function') {
    const reader = request.body.getReader();
    const chunks = [];
    let total = 0;
    try {
      while (true) {
        const { done, value } = await reader.read();
        if (done) break;
        if (value) {
          total += value.byteLength;
          if (total > maxBytes) {
            await reader.cancel().catch(() => {});
            return { ok: false, status: 413, error: 'payload_too_large', message: `Request body exceeds ${maxBytes} byte limit` };
          }
          chunks.push(value);
        }
      }
    } catch {
      return { ok: false, status: 400, error: 'invalid_body', message: 'Failed to read request body' };
    }
    const merged = new Uint8Array(total);
    let offset = 0;
    for (const chunk of chunks) {
      merged.set(chunk, offset);
      offset += chunk.byteLength;
    }
    return { ok: true, text: textDecoder.decode(merged), byteLength: total };
  }

  let buf;
  try {
    buf = await request.arrayBuffer();
  } catch {
    return { ok: false, status: 400, error: 'invalid_body', message: 'Failed to read request body' };
  }
  if (buf.byteLength > maxBytes) {
    return { ok: false, status: 413, error: 'payload_too_large', message: `Request body exceeds ${maxBytes} byte limit` };
  }
  return { ok: true, text: textDecoder.decode(new Uint8Array(buf)), byteLength: buf.byteLength };
}

function parsePagination(url, defaultLimit = 20, maxLimit = 100) {
  const rawLimit = url.searchParams.get('limit');
  const rawOffset = url.searchParams.get('offset');
  let limit = defaultLimit;
  let offset = 0;
  if (rawLimit !== null && rawLimit !== '') {
    const parsed = Number.parseInt(rawLimit, 10);
    if (!Number.isFinite(parsed) || parsed < 1) {
      return { ok: false, error: 'Query parameter "limit" must be a positive integer' };
    }
    limit = Math.min(parsed, maxLimit);
  }
  if (rawOffset !== null && rawOffset !== '') {
    const parsed = Number.parseInt(rawOffset, 10);
    if (!Number.isFinite(parsed) || parsed < 0) {
      return { ok: false, error: 'Query parameter "offset" must be a non-negative integer' };
    }
    offset = parsed;
  }
  return { ok: true, limit, offset };
}

function sanitizeTags(rawTags) {
  if (rawTags === undefined || rawTags === null) return { ok: true, tags: [] };
  if (!Array.isArray(rawTags)) return { ok: false, error: '"tags" must be an array of strings' };
  const seen = new Set();
  const tags = [];
  for (const item of rawTags) {
    if (typeof item !== 'string') return { ok: false, error: 'Each tag must be a string' };
    const clean = item.trim().toLowerCase();
    if (!clean) continue;
    if (clean.length > 32) return { ok: false, error: 'Tags must be at most 32 characters' };
    if (!seen.has(clean)) {
      seen.add(clean);
      tags.push(clean);
      if (tags.length > 16) return { ok: false, error: 'At most 16 tags are allowed' };
    }
  }
  return { ok: true, tags };
}

function sanitizeText(value, fallback, maxLen, fieldName) {
  if (value === undefined || value === null) return { ok: true, value: fallback };
  if (typeof value !== 'string') return { ok: false, error: `"${fieldName}" must be a string` };
  const trimmed = value.trim();
  if (trimmed.length > maxLen) {
    return { ok: false, error: `"${fieldName}" must be at most ${maxLen} characters` };
  }
  return { ok: true, value: trimmed || fallback };
}

function parseJsonBody(text) {
  try {
    const parsed = JSON.parse(text);
    if (!parsed || typeof parsed !== 'object' || Array.isArray(parsed)) {
      return { ok: false, error: 'Request JSON body must be an object' };
    }
    return { ok: true, data: parsed };
  } catch {
    return { ok: false, error: 'Request body is not valid JSON' };
  }
}

/**
 * Create a Fetch API application bound to the given store.
 *
 * @param {MemoryStore | D1Store} store
 * @param {{ now?: () => number, corsOrigin?: string }} [options]
 */
export function createApp(store, options = {}) {
  const getNowUnix = () => {
    if (typeof options.now === 'function') return Math.floor(options.now());
    return Math.floor(Date.now() / 1000);
  };

  return {
    async fetch(request, env = {}) {
      const origin = options.corsOrigin ?? env?.CORS_ORIGIN ?? '*';

      if (request.method === 'OPTIONS') {
        return new Response(null, { status: 204, headers: corsHeaders(origin) });
      }

      let url;
      try {
        url = new URL(request.url);
      } catch {
        return errorResponse(400, 'invalid_url', 'Malformed request URL', origin);
      }

      const path = url.pathname.replace(/\/+$/, '') || '/';
      const method = request.method.toUpperCase();

      try {
        // GET /health
        if (path === '/health') {
          if (method !== 'GET') return errorResponse(405, 'method_not_allowed', 'Use GET /health', origin);
          return jsonResponse(
            {
              ok: true,
              service: SERVICE_NAME,
              version: SERVICE_VERSION,
              storage: store.kind,
              wireFormats: ['DDL1', 'DDG1', 'IKSAVE1'],
            },
            200,
            origin,
          );
        }

        // POST /v1/levels & GET /v1/levels
        if (path === '/v1/levels') {
          if (method === 'POST') {
            const raw = await readBodyLimited(request, MAX_LEVEL_REQUEST_BYTES);
            if (!raw.ok) return errorResponse(raw.status, raw.error, raw.message, origin);

            const contentType = (request.headers.get('content-type') || '').toLowerCase();
            let share;
            let rawTitle;
            let rawAuthor;
            let rawTags;

            if (contentType.startsWith('text/plain') || raw.text.startsWith('DDL1:')) {
              share = raw.text.trim();
            } else {
              const body = parseJsonBody(raw.text);
              if (!body.ok) return errorResponse(400, 'invalid_json', body.error, origin);
              share = body.data.share ?? body.data.wire;
              rawTitle = body.data.title;
              rawAuthor = body.data.author;
              rawTags = body.data.tags;
            }

            const validated = validateLevelShare(share, { maxBytes: MAX_LEVEL_BYTES });
            if (!validated.ok) {
              return errorResponse(validated.status, validated.reason, validated.error, origin);
            }

            const titleRes = sanitizeText(rawTitle, validated.code, 120, 'title');
            if (!titleRes.ok) return errorResponse(400, 'invalid_field', titleRes.error, origin);

            const authorRes = sanitizeText(rawAuthor, 'anonymous', 64, 'author');
            if (!authorRes.ok) return errorResponse(400, 'invalid_field', authorRes.error, origin);

            const tagsRes = sanitizeTags(rawTags);
            if (!tagsRes.ok) return errorResponse(400, 'invalid_field', tagsRes.error, origin);

            const { created, level } = await store.putLevel({
              code: validated.code,
              share,
              levelJson: validated.levelJson,
              title: titleRes.value,
              author: authorRes.value,
              tags: tagsRes.tags,
              byteLength: validated.byteLength,
              stats: validated.stats,
              createdAt: getNowUnix(),
            });

            return jsonResponse({ created, ...level }, created ? 201 : 200, origin);
          }

          if (method === 'GET') {
            const page = parsePagination(url, 20, 100);
            if (!page.ok) return errorResponse(400, 'invalid_query', page.error, origin);

            const q = url.searchParams.get('q') ?? '';
            const tag = url.searchParams.get('tag') ?? '';
            const sort = url.searchParams.get('sort') ?? 'new';
            if (!['new', 'top', 'plays'].includes(sort)) {
              return errorResponse(400, 'invalid_query', 'Query parameter "sort" must be one of: new, top, plays', origin);
            }

            const { items, total } = await store.listLevels({
              limit: page.limit,
              offset: page.offset,
              q,
              tag,
              sort,
            });
            return jsonResponse({ items, total, limit: page.limit, offset: page.offset }, 200, origin);
          }

          return errorResponse(405, 'method_not_allowed', 'Use GET or POST /v1/levels', origin);
        }

        // POST /v1/levels/:code/replays
        const replaysMatch = /^\/v1\/levels\/([^/]+)\/replays$/.exec(path);
        if (replaysMatch) {
          if (method !== 'POST') {
            return errorResponse(405, 'method_not_allowed', 'Use POST /v1/levels/:code/replays', origin);
          }
          const code = decodeURIComponent(replaysMatch[1]);
          if (!isValidLevelCode(code)) {
            return errorResponse(400, 'invalid_level_code', 'Invalid DD- level code in URL', origin);
          }

          const level = await store.getLevel(code);
          if (!level) {
            return errorResponse(404, 'level_not_found', `Level ${code} not found`, origin);
          }

          const raw = await readBodyLimited(request, MAX_REPLAY_REQUEST_BYTES);
          if (!raw.ok) return errorResponse(raw.status, raw.error, raw.message, origin);

          const contentType = (request.headers.get('content-type') || '').toLowerCase();
          let ghost;
          let rawPlayer;

          if (contentType.startsWith('text/plain') || raw.text.startsWith('DDG1:')) {
            ghost = raw.text.trim();
            rawPlayer = request.headers.get('x-player') ?? url.searchParams.get('player') ?? '';
          } else {
            const body = parseJsonBody(raw.text);
            if (!body.ok) return errorResponse(400, 'invalid_json', body.error, origin);
            ghost = body.data.ghost ?? body.data.replay ?? body.data.share;
            rawPlayer = body.data.player;
          }

          if (typeof rawPlayer !== 'string' || rawPlayer.trim().length === 0 || rawPlayer.trim().length > 64) {
            return errorResponse(400, 'invalid_player', '"player" must be a non-empty string (1-64 chars)', origin);
          }
          const player = rawPlayer.trim();

          const validated = validateGhostShare(ghost, {
            expectedLevelCode: code,
            maxBytes: MAX_GHOST_BYTES,
            requireNonEmpty: true,
          });
          if (!validated.ok) {
            return errorResponse(validated.status, validated.reason, validated.error, origin);
          }

          const submittedAt = getNowUnix();
          const schedule = getIsoWeekSchedule(submittedAt);
          const result = await store.submitReplay({
            levelCode: code,
            player,
            traceCode: validated.traceCode,
            ghost,
            ticks: validated.ticks,
            dt: validated.dt,
            timeMs: validated.timeMs,
            clearTime: validated.clearTime,
            submittedAt,
            isoWeek: schedule.isoWeek,
          });

          return jsonResponse(
            {
              accepted: true,
              improved: result.improved,
              levelCode: code,
              traceCode: validated.traceCode,
              player,
              ticks: validated.ticks,
              dt: validated.dt,
              timeMs: validated.timeMs,
              clearTime: validated.clearTime,
              rank: result.rank,
              submittedAt,
            },
            result.improved ? 201 : 200,
            origin,
          );
        }

        // GET /v1/levels/:code/leaderboard
        const lbMatch = /^\/v1\/levels\/([^/]+)\/leaderboard$/.exec(path);
        if (lbMatch) {
          if (method !== 'GET') {
            return errorResponse(405, 'method_not_allowed', 'Use GET /v1/levels/:code/leaderboard', origin);
          }
          const code = decodeURIComponent(lbMatch[1]);
          if (!isValidLevelCode(code)) {
            return errorResponse(400, 'invalid_level_code', 'Invalid DD- level code in URL', origin);
          }

          const level = await store.getLevel(code);
          if (!level) {
            return errorResponse(404, 'level_not_found', `Level ${code} not found`, origin);
          }

          const page = parsePagination(url, 50, 100);
          if (!page.ok) return errorResponse(400, 'invalid_query', page.error, origin);

          const includeGhostParam = url.searchParams.get('includeGhost');
          const includeGhost = includeGhostParam === '1' || includeGhostParam === 'true';

          const { total, entries } = await store.getLeaderboard(code, {
            limit: page.limit,
            offset: page.offset,
            includeGhost,
          });

          return jsonResponse(
            { levelCode: code, total, limit: page.limit, offset: page.offset, entries },
            200,
            origin,
          );
        }

        // GET /v1/levels/:code
        const levelMatch = /^\/v1\/levels\/([^/]+)$/.exec(path);
        if (levelMatch) {
          if (method !== 'GET') {
            return errorResponse(405, 'method_not_allowed', 'Use GET /v1/levels/:code', origin);
          }
          const code = decodeURIComponent(levelMatch[1]);
          if (!isValidLevelCode(code)) {
            return errorResponse(404, 'level_not_found', `Level ${code} not found`, origin);
          }
          const level = await store.getLevel(code);
          if (!level) {
            return errorResponse(404, 'level_not_found', `Level ${code} not found`, origin);
          }
          return jsonResponse(level, 200, origin);
        }

        // GET /v1/weekly
        if (path === '/v1/weekly') {
          if (method !== 'GET') return errorResponse(405, 'method_not_allowed', 'Use GET /v1/weekly', origin);

          const page = parsePagination(url, 20, 100);
          if (!page.ok) return errorResponse(400, 'invalid_query', page.error, origin);

          const weekParam = url.searchParams.get('week');
          const atParam = url.searchParams.get('at');
          let queryUnix = getNowUnix();

          if (weekParam) {
            const parsedWeek = parseIsoWeek(weekParam);
            if (parsedWeek === null) {
              return errorResponse(400, 'invalid_week', 'Query parameter "week" must be a valid ISO week (YYYY-Www)', origin);
            }
            queryUnix = parsedWeek;
          } else if (atParam) {
            if (/^-?\d+$/.test(atParam)) {
              queryUnix = Number.parseInt(atParam, 10);
            } else {
              const parsedMs = Date.parse(atParam);
              if (!Number.isFinite(parsedMs)) {
                return errorResponse(400, 'invalid_at', 'Query parameter "at" must be Unix seconds or ISO-8601 date', origin);
              }
              queryUnix = Math.floor(parsedMs / 1000);
            }
          }

          const schedule = getIsoWeekSchedule(queryUnix);
          const featuredLevel = await store.getFeaturedLevel(schedule.weekIndex);
          const runs = featuredLevel
            ? await store.getWeeklyRuns(schedule.isoWeek, featuredLevel.code, { limit: page.limit })
            : [];

          return jsonResponse(
            {
              ...schedule,
              featuredLevel,
              runs,
            },
            200,
            origin,
          );
        }

        // GET & PUT /v1/saves/:slot
        const saveMatch = /^\/v1\/saves\/([^/]+)$/.exec(path);
        if (saveMatch) {
          const slot = decodeURIComponent(saveMatch[1]);
          if (!SLOT_RE.test(slot)) {
            return errorResponse(400, 'invalid_slot', 'Save slot must match [A-Za-z0-9._-]{1,64}', origin);
          }

          if (method === 'GET') {
            const saved = await store.getSave(slot);
            if (!saved) {
              return errorResponse(404, 'save_not_found', `Save slot "${slot}" not found`, origin);
            }
            const clockBigInt = BigInt(saved.clock);
            return jsonResponse(
              {
                slot: saved.slot,
                framed: saved.framed,
                updatedAt: formatClockForJson(clockBigInt),
                clock: saved.clock,
                profile: saved.profile,
                checksum: saved.checksum,
                savedAt: saved.savedAt,
              },
              200,
              origin,
            );
          }

          if (method === 'PUT') {
            const raw = await readBodyLimited(request, MAX_SAVE_REQUEST_BYTES);
            if (!raw.ok) return errorResponse(raw.status, raw.error, raw.message, origin);

            const contentType = (request.headers.get('content-type') || '').toLowerCase();
            let framed;
            if (contentType.startsWith('text/plain') || raw.text.startsWith('IKSAVE1 ')) {
              framed = raw.text;
            } else {
              const body = parseJsonBody(raw.text);
              if (!body.ok) return errorResponse(400, 'invalid_json', body.error, origin);
              framed = body.data.framed ?? body.data.save;
            }

            const incoming = validateFramedSave(framed, { maxBytes: MAX_SAVE_BYTES });
            if (!incoming.ok) {
              return errorResponse(incoming.status, incoming.reason, incoming.error, origin);
            }

            const existingRow = await store.getSave(slot);
            const existing = existingRow ? validateFramedSave(existingRow.framed, { maxBytes: MAX_SAVE_BYTES }) : null;

            let source = 'local';
            let winner = incoming;

            if (existing && existing.ok) {
              const outcome = compareSavesLastWriterWins(incoming, existing);
              source = outcome.source;
              winner = outcome.winner;
            }

            if (source === 'local') {
              await store.putSave({
                slot,
                framed: winner.framed,
                clock: winner.updatedAt.toString(),
                profile: winner.profile,
                checksum: winner.checksum,
                savedAt: getNowUnix(),
              });
            }

            return jsonResponse(
              {
                slot,
                source,
                merged: winner.framed,
                updatedAt: formatClockForJson(winner.updatedAt),
                clock: winner.updatedAt.toString(),
                profile: winner.profile,
                checksum: winner.checksum,
              },
              200,
              origin,
            );
          }

          return errorResponse(405, 'method_not_allowed', 'Use GET or PUT /v1/saves/:slot', origin);
        }

        return errorResponse(404, 'not_found', `Route ${method} ${path} not found`, origin);
      } catch (err) {
        return errorResponse(500, 'internal_error', err instanceof Error ? err.message : 'Internal server error', origin);
      }
    },
  };
}

// Default Cloudflare Worker export: binds D1Store when env.DB is provided,
// otherwise falls back to an in-memory store for zero-config local previews.
const fallbackMemoryStore = new MemoryStore();

export default {
  async fetch(request, env = {}, ctx) {
    const store = env && env.DB ? new D1Store(env.DB) : fallbackMemoryStore;
    const app = createApp(store);
    return app.fetch(request, env, ctx);
  },
};

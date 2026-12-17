// Storage layer for the Charta UGC & leaderboard backend.
// Exposes MemoryStore (zero-dependency local dev/test) and D1Store (Cloudflare D1 SQLite)
// implementing the exact same async interface.

function compareCodeAsc(a, b) {
  return a < b ? -1 : a > b ? 1 : 0;
}

function compareReplayOrder(a, b) {
  if (a.ticks !== b.ticks) return a.ticks - b.ticks;
  if (a.timeMs !== b.timeMs) return a.timeMs - b.timeMs;
  if (a.submittedAt !== b.submittedAt) return a.submittedAt - b.submittedAt;
  return compareCodeAsc(a.player, b.player);
}

function isStrictlyBetterRun(candidate, existing) {
  if (!existing) return true;
  if (candidate.ticks !== existing.ticks) return candidate.ticks < existing.ticks;
  return candidate.timeMs < existing.timeMs;
}

function toLevelSummary(level) {
  return {
    code: level.code,
    title: level.title,
    author: level.author,
    tags: [...level.tags],
    byteLength: level.byteLength,
    stats: { ...level.stats },
    stars: level.stars,
    plays: level.plays,
    createdAt: level.createdAt,
  };
}

function toLevelFull(level) {
  return {
    ...toLevelSummary(level),
    share: level.share,
    levelJson: level.levelJson,
  };
}

function formatLeaderboardRow(row, rank, includeGhost) {
  const out = {
    rank,
    player: row.player,
    traceCode: row.traceCode,
    ticks: row.ticks,
    dt: row.dt,
    timeMs: row.timeMs,
    clearTime: row.clearTime,
    submittedAt: row.submittedAt,
  };
  if (includeGhost) out.ghost = row.ghost;
  return out;
}

function mapD1LevelRow(row) {
  if (!row) return null;
  let tags = [];
  try {
    const parsed = JSON.parse(row.tags);
    if (Array.isArray(parsed)) tags = parsed;
  } catch {
    tags = [];
  }
  return {
    code: row.code,
    share: row.share,
    levelJson: row.level_json,
    title: row.title,
    author: row.author,
    tags,
    byteLength: Number(row.byte_length),
    stats: {
      wallCount: Number(row.wall_count),
      symbolCount: Number(row.symbol_count),
      coinCount: Number(row.coin_count),
      enemyCount: Number(row.enemy_count),
      hasPlayer: Boolean(row.has_player),
      hasExit: Boolean(row.has_exit),
    },
    stars: Number(row.stars),
    plays: Number(row.plays),
    createdAt: Number(row.created_at),
  };
}

function mapD1ReplayRow(row) {
  return {
    levelCode: row.level_code,
    player: row.player,
    traceCode: row.trace_code,
    ghost: row.ghost,
    ticks: Number(row.ticks),
    dt: Number(row.dt),
    timeMs: Number(row.time_ms),
    clearTime: Number(row.clear_time),
    submittedAt: Number(row.submitted_at),
  };
}

function escapeLike(text) {
  return text.replace(/[\\%_]/g, (ch) => '\\' + ch);
}

/**
 * In-memory async store for unit/integration tests and local development.
 */
export class MemoryStore {
  constructor() {
    this.kind = 'memory';
    /** @type {Map<string, any>} */
    this.levels = new Map();
    /** @type {Map<string, Map<string, any>>} levelCode -> (player -> entry) */
    this.replays = new Map();
    /** @type {Map<string, Map<string, any>>} `${isoWeek}:${levelCode}` -> (player -> entry) */
    this.weeklyRuns = new Map();
    /** @type {Map<string, any>} slot -> save record */
    this.saves = new Map();
  }

  async putLevel(record) {
    const existing = this.levels.get(record.code);
    if (existing) {
      return { created: false, level: toLevelFull(existing) };
    }
    const stored = {
      code: record.code,
      share: record.share,
      levelJson: record.levelJson,
      title: record.title,
      author: record.author,
      tags: [...record.tags],
      byteLength: record.byteLength,
      stats: { ...record.stats },
      stars: 0,
      plays: 0,
      createdAt: record.createdAt,
    };
    this.levels.set(stored.code, stored);
    return { created: true, level: toLevelFull(stored) };
  }

  async getLevel(code) {
    const found = this.levels.get(code);
    return found ? toLevelFull(found) : null;
  }

  async listLevels({ limit = 20, offset = 0, q = '', tag = '', sort = 'new' } = {}) {
    const query = q.trim().toLowerCase();
    const tagLower = tag.trim().toLowerCase();

    let items = Array.from(this.levels.values());
    if (tagLower) {
      items = items.filter((lvl) => lvl.tags.some((t) => t.toLowerCase() === tagLower));
    }
    if (query) {
      items = items.filter((lvl) =>
        lvl.code.toLowerCase().includes(query) ||
        lvl.title.toLowerCase().includes(query) ||
        lvl.author.toLowerCase().includes(query) ||
        lvl.tags.some((t) => t.toLowerCase().includes(query)),
      );
    }

    items.sort((a, b) => {
      if (sort === 'top') {
        if (a.stars !== b.stars) return b.stars - a.stars;
        if (a.createdAt !== b.createdAt) return b.createdAt - a.createdAt;
        return compareCodeAsc(a.code, b.code);
      }
      if (sort === 'plays') {
        if (a.plays !== b.plays) return b.plays - a.plays;
        if (a.createdAt !== b.createdAt) return b.createdAt - a.createdAt;
        return compareCodeAsc(a.code, b.code);
      }
      if (a.createdAt !== b.createdAt) return b.createdAt - a.createdAt;
      return compareCodeAsc(a.code, b.code);
    });

    const total = items.length;
    const sliced = items.slice(offset, offset + limit).map(toLevelSummary);
    return { items: sliced, total };
  }

  async getFeaturedLevel(weekIndex) {
    if (this.levels.size === 0) return null;
    const entries = Array.from(this.levels.values()).sort((a, b) => {
      if (a.stars !== b.stars) return b.stars - a.stars;
      if (a.createdAt !== b.createdAt) return b.createdAt - a.createdAt;
      return compareCodeAsc(a.code, b.code);
    });
    const span = entries.length;
    const slot = ((weekIndex % span) + span) % span;
    return toLevelSummary(entries[slot]);
  }

  async submitReplay(entry) {
    const level = this.levels.get(entry.levelCode);
    if (!level) return null;
    level.plays += 1;

    let board = this.replays.get(entry.levelCode);
    if (!board) {
      board = new Map();
      this.replays.set(entry.levelCode, board);
    }

    const existing = board.get(entry.player);
    const improved = isStrictlyBetterRun(entry, existing);
    if (improved) {
      board.set(entry.player, {
        levelCode: entry.levelCode,
        player: entry.player,
        traceCode: entry.traceCode,
        ghost: entry.ghost,
        ticks: entry.ticks,
        dt: entry.dt,
        timeMs: entry.timeMs,
        clearTime: entry.clearTime,
        submittedAt: entry.submittedAt,
      });
    }

    if (entry.isoWeek) {
      const weeklyKey = `${entry.isoWeek}:${entry.levelCode}`;
      let weeklyBoard = this.weeklyRuns.get(weeklyKey);
      if (!weeklyBoard) {
        weeklyBoard = new Map();
        this.weeklyRuns.set(weeklyKey, weeklyBoard);
      }
      const existingWeekly = weeklyBoard.get(entry.player);
      if (isStrictlyBetterRun(entry, existingWeekly)) {
        weeklyBoard.set(entry.player, {
          levelCode: entry.levelCode,
          player: entry.player,
          traceCode: entry.traceCode,
          ghost: entry.ghost,
          ticks: entry.ticks,
          dt: entry.dt,
          timeMs: entry.timeMs,
          clearTime: entry.clearTime,
          submittedAt: entry.submittedAt,
        });
      }
    }

    const sorted = Array.from(board.values()).sort(compareReplayOrder);
    const rank = sorted.findIndex((r) => r.player === entry.player) + 1;
    const best = board.get(entry.player);
    return { improved, rank, entry: { ...best } };
  }

  async getLeaderboard(levelCode, { limit = 50, offset = 0, includeGhost = false } = {}) {
    const board = this.replays.get(levelCode);
    if (!board) return { total: 0, entries: [] };
    const sorted = Array.from(board.values()).sort(compareReplayOrder);
    const total = sorted.length;
    const entries = sorted
      .slice(offset, offset + limit)
      .map((row, idx) => formatLeaderboardRow(row, offset + idx + 1, includeGhost));
    return { total, entries };
  }

  async getWeeklyRuns(isoWeek, levelCode, { limit = 20, includeGhost = false } = {}) {
    const weeklyBoard = this.weeklyRuns.get(`${isoWeek}:${levelCode}`);
    if (!weeklyBoard) return [];
    const sorted = Array.from(weeklyBoard.values()).sort(compareReplayOrder);
    return sorted
      .slice(0, limit)
      .map((row, idx) => formatLeaderboardRow(row, idx + 1, includeGhost));
  }

  async getSave(slot) {
    const found = this.saves.get(slot);
    return found ? { ...found } : null;
  }

  async putSave(record) {
    const stored = {
      slot: record.slot,
      framed: record.framed,
      clock: String(record.clock),
      profile: record.profile,
      checksum: record.checksum,
      savedAt: record.savedAt,
    };
    this.saves.set(stored.slot, stored);
    return { ...stored };
  }
}

/**
 * Cloudflare D1 (SQLite) async store implementing the same interface as MemoryStore.
 */
export class D1Store {
  /**
   * @param {any} db - Cloudflare D1Database binding
   */
  constructor(db) {
    this.kind = 'd1';
    this.db = db;
  }

  async putLevel(record) {
    const tagsJson = JSON.stringify(record.tags);
    const res = await this.db
      .prepare(
        `INSERT OR IGNORE INTO levels (
          code, share, level_json, title, author, tags, byte_length,
          wall_count, symbol_count, coin_count, enemy_count, has_player, has_exit,
          stars, plays, created_at
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, 0, ?)`,
      )
      .bind(
        record.code,
        record.share,
        record.levelJson,
        record.title,
        record.author,
        tagsJson,
        record.byteLength,
        record.stats.wallCount,
        record.stats.symbolCount,
        record.stats.coinCount,
        record.stats.enemyCount,
        record.stats.hasPlayer ? 1 : 0,
        record.stats.hasExit ? 1 : 0,
        record.createdAt,
      )
      .run();

    const created = (res?.meta?.changes ?? 0) > 0;
    if (created && record.tags.length > 0) {
      for (const tag of record.tags) {
        await this.db
          .prepare('INSERT OR IGNORE INTO level_tags (level_code, tag) VALUES (?, ?)')
          .bind(record.code, tag.toLowerCase())
          .run();
      }
    }

    const level = await this.getLevel(record.code);
    return { created, level };
  }

  async getLevel(code) {
    const row = await this.db
      .prepare('SELECT * FROM levels WHERE code = ?')
      .bind(code)
      .first();
    const mapped = mapD1LevelRow(row);
    return mapped ? toLevelFull(mapped) : null;
  }

  async listLevels({ limit = 20, offset = 0, q = '', tag = '', sort = 'new' } = {}) {
    const where = [];
    const params = [];

    const tagLower = tag.trim().toLowerCase();
    if (tagLower) {
      where.push('EXISTS (SELECT 1 FROM level_tags lt WHERE lt.level_code = l.code AND lt.tag = ?)');
      params.push(tagLower);
    }

    const query = q.trim().toLowerCase();
    if (query) {
      const pattern = `%${escapeLike(query)}%`;
      where.push(
        `(LOWER(l.code) LIKE ? ESCAPE '\\' OR LOWER(l.title) LIKE ? ESCAPE '\\' OR LOWER(l.author) LIKE ? ESCAPE '\\' OR EXISTS (SELECT 1 FROM level_tags lt2 WHERE lt2.level_code = l.code AND lt2.tag LIKE ? ESCAPE '\\'))`,
      );
      params.push(pattern, pattern, pattern, pattern);
    }

    const whereSql = where.length > 0 ? `WHERE ${where.join(' AND ')}` : '';

    let orderSql = 'ORDER BY l.created_at DESC, l.code ASC';
    if (sort === 'top') orderSql = 'ORDER BY l.stars DESC, l.created_at DESC, l.code ASC';
    else if (sort === 'plays') orderSql = 'ORDER BY l.plays DESC, l.created_at DESC, l.code ASC';

    const countRow = await this.db
      .prepare(`SELECT COUNT(*) AS total FROM levels l ${whereSql}`)
      .bind(...params)
      .first();
    const total = Number(countRow?.total ?? 0);

    const rowsRes = await this.db
      .prepare(`SELECT l.* FROM levels l ${whereSql} ${orderSql} LIMIT ? OFFSET ?`)
      .bind(...params, limit, offset)
      .all();

    const items = (rowsRes?.results ?? []).map((r) => toLevelSummary(mapD1LevelRow(r)));
    return { items, total };
  }

  async getFeaturedLevel(weekIndex) {
    const countRow = await this.db.prepare('SELECT COUNT(*) AS total FROM levels').first();
    const total = Number(countRow?.total ?? 0);
    if (total === 0) return null;
    const slot = ((weekIndex % total) + total) % total;
    const row = await this.db
      .prepare('SELECT * FROM levels ORDER BY stars DESC, created_at DESC, code ASC LIMIT 1 OFFSET ?')
      .bind(slot)
      .first();
    const mapped = mapD1LevelRow(row);
    return mapped ? toLevelSummary(mapped) : null;
  }

  async submitReplay(entry) {
    const levelRow = await this.db
      .prepare('SELECT code FROM levels WHERE code = ?')
      .bind(entry.levelCode)
      .first();
    if (!levelRow) return null;

    await this.db
      .prepare('UPDATE levels SET plays = plays + 1 WHERE code = ?')
      .bind(entry.levelCode)
      .run();

    const existingRow = await this.db
      .prepare('SELECT * FROM replays WHERE level_code = ? AND player = ?')
      .bind(entry.levelCode, entry.player)
      .first();
    const existing = existingRow ? mapD1ReplayRow(existingRow) : null;
    const improved = isStrictlyBetterRun(entry, existing);

    if (improved) {
      await this.db
        .prepare(
          `INSERT INTO replays (level_code, player, trace_code, ghost, ticks, dt, time_ms, clear_time, submitted_at)
           VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
           ON CONFLICT(level_code, player) DO UPDATE SET
             trace_code = excluded.trace_code,
             ghost = excluded.ghost,
             ticks = excluded.ticks,
             dt = excluded.dt,
             time_ms = excluded.time_ms,
             clear_time = excluded.clear_time,
             submitted_at = excluded.submitted_at`,
        )
        .bind(
          entry.levelCode,
          entry.player,
          entry.traceCode,
          entry.ghost,
          entry.ticks,
          entry.dt,
          entry.timeMs,
          entry.clearTime,
          entry.submittedAt,
        )
        .run();
    }

    if (entry.isoWeek) {
      const existingWeeklyRow = await this.db
        .prepare('SELECT * FROM weekly_runs WHERE iso_week = ? AND level_code = ? AND player = ?')
        .bind(entry.isoWeek, entry.levelCode, entry.player)
        .first();
      const existingWeekly = existingWeeklyRow ? mapD1ReplayRow(existingWeeklyRow) : null;
      if (isStrictlyBetterRun(entry, existingWeekly)) {
        await this.db
          .prepare(
            `INSERT INTO weekly_runs (iso_week, level_code, player, trace_code, ghost, ticks, dt, time_ms, clear_time, submitted_at)
             VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
             ON CONFLICT(iso_week, level_code, player) DO UPDATE SET
               trace_code = excluded.trace_code,
               ghost = excluded.ghost,
               ticks = excluded.ticks,
               dt = excluded.dt,
               time_ms = excluded.time_ms,
               clear_time = excluded.clear_time,
               submitted_at = excluded.submitted_at`,
          )
          .bind(
            entry.isoWeek,
            entry.levelCode,
            entry.player,
            entry.traceCode,
            entry.ghost,
            entry.ticks,
            entry.dt,
            entry.timeMs,
            entry.clearTime,
            entry.submittedAt,
          )
          .run();
      }
    }

    const bestRow = await this.db
      .prepare('SELECT * FROM replays WHERE level_code = ? AND player = ?')
      .bind(entry.levelCode, entry.player)
      .first();
    const best = mapD1ReplayRow(bestRow);

    const aheadRow = await this.db
      .prepare(
        `SELECT COUNT(*) AS ahead FROM replays
         WHERE level_code = ?
           AND (
             ticks < ?
             OR (ticks = ? AND time_ms < ?)
             OR (ticks = ? AND time_ms = ? AND submitted_at < ?)
             OR (ticks = ? AND time_ms = ? AND submitted_at = ? AND player < ?)
           )`,
      )
      .bind(
        entry.levelCode,
        best.ticks,
        best.ticks,
        best.timeMs,
        best.ticks,
        best.timeMs,
        best.submittedAt,
        best.ticks,
        best.timeMs,
        best.submittedAt,
        best.player,
      )
      .first();
    const rank = Number(aheadRow?.ahead ?? 0) + 1;
    return { improved, rank, entry: best };
  }

  async getLeaderboard(levelCode, { limit = 50, offset = 0, includeGhost = false } = {}) {
    const countRow = await this.db
      .prepare('SELECT COUNT(*) AS total FROM replays WHERE level_code = ?')
      .bind(levelCode)
      .first();
    const total = Number(countRow?.total ?? 0);

    const rowsRes = await this.db
      .prepare(
        `SELECT * FROM replays
         WHERE level_code = ?
         ORDER BY ticks ASC, time_ms ASC, submitted_at ASC, player ASC
         LIMIT ? OFFSET ?`,
      )
      .bind(levelCode, limit, offset)
      .all();

    const entries = (rowsRes?.results ?? []).map((r, idx) =>
      formatLeaderboardRow(mapD1ReplayRow(r), offset + idx + 1, includeGhost),
    );
    return { total, entries };
  }

  async getWeeklyRuns(isoWeek, levelCode, { limit = 20, includeGhost = false } = {}) {
    const rowsRes = await this.db
      .prepare(
        `SELECT * FROM weekly_runs
         WHERE iso_week = ? AND level_code = ?
         ORDER BY ticks ASC, time_ms ASC, submitted_at ASC, player ASC
         LIMIT ?`,
      )
      .bind(isoWeek, levelCode, limit)
      .all();

    return (rowsRes?.results ?? []).map((r, idx) =>
      formatLeaderboardRow(mapD1ReplayRow(r), idx + 1, includeGhost),
    );
  }

  async getSave(slot) {
    const row = await this.db
      .prepare('SELECT slot, framed, clock, profile, checksum, saved_at FROM saves WHERE slot = ?')
      .bind(slot)
      .first();
    if (!row) return null;
    return {
      slot: row.slot,
      framed: row.framed,
      clock: String(row.clock),
      profile: row.profile,
      checksum: row.checksum,
      savedAt: Number(row.saved_at),
    };
  }

  async putSave(record) {
    await this.db
      .prepare(
        `INSERT INTO saves (slot, framed, clock, profile, checksum, saved_at)
         VALUES (?, ?, ?, ?, ?, ?)
         ON CONFLICT(slot) DO UPDATE SET
           framed = excluded.framed,
           clock = excluded.clock,
           profile = excluded.profile,
           checksum = excluded.checksum,
           saved_at = excluded.saved_at`,
      )
      .bind(
        record.slot,
        record.framed,
        String(record.clock),
        record.profile,
        record.checksum,
        record.savedAt,
      )
      .run();

    return {
      slot: record.slot,
      framed: record.framed,
      clock: String(record.clock),
      profile: record.profile,
      checksum: record.checksum,
      savedAt: record.savedAt,
    };
  }
}

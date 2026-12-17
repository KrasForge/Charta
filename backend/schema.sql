-- Cloudflare D1 (SQLite) schema for the Charta UGC & leaderboard backend.
-- Apply locally:  wrangler d1 execute charta-ugc --local --file=./schema.sql
-- Apply remotely: wrangler d1 execute charta-ugc --remote --file=./schema.sql

CREATE TABLE IF NOT EXISTS levels (
  code TEXT PRIMARY KEY,
  share TEXT NOT NULL,
  level_json TEXT NOT NULL,
  title TEXT NOT NULL DEFAULT '',
  author TEXT NOT NULL DEFAULT 'anonymous',
  tags TEXT NOT NULL DEFAULT '[]',
  byte_length INTEGER NOT NULL,
  wall_count INTEGER NOT NULL DEFAULT 0,
  symbol_count INTEGER NOT NULL DEFAULT 0,
  coin_count INTEGER NOT NULL DEFAULT 0,
  enemy_count INTEGER NOT NULL DEFAULT 0,
  has_player INTEGER NOT NULL DEFAULT 0,
  has_exit INTEGER NOT NULL DEFAULT 0,
  stars INTEGER NOT NULL DEFAULT 0,
  plays INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_levels_created
  ON levels (created_at DESC, code ASC);

CREATE INDEX IF NOT EXISTS idx_levels_featured
  ON levels (stars DESC, created_at DESC, code ASC);

CREATE TABLE IF NOT EXISTS level_tags (
  level_code TEXT NOT NULL,
  tag TEXT NOT NULL,
  PRIMARY KEY (level_code, tag),
  FOREIGN KEY (level_code) REFERENCES levels(code) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_level_tags_tag
  ON level_tags (tag, level_code);

CREATE TABLE IF NOT EXISTS replays (
  level_code TEXT NOT NULL,
  player TEXT NOT NULL,
  trace_code TEXT NOT NULL,
  ghost TEXT NOT NULL,
  ticks INTEGER NOT NULL,
  dt REAL NOT NULL,
  time_ms INTEGER NOT NULL,
  clear_time REAL NOT NULL,
  submitted_at INTEGER NOT NULL,
  PRIMARY KEY (level_code, player),
  FOREIGN KEY (level_code) REFERENCES levels(code) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_replays_rank
  ON replays (level_code, ticks ASC, time_ms ASC, submitted_at ASC, player ASC);

CREATE TABLE IF NOT EXISTS weekly_runs (
  iso_week TEXT NOT NULL,
  level_code TEXT NOT NULL,
  player TEXT NOT NULL,
  trace_code TEXT NOT NULL,
  ghost TEXT NOT NULL,
  ticks INTEGER NOT NULL,
  dt REAL NOT NULL,
  time_ms INTEGER NOT NULL,
  clear_time REAL NOT NULL,
  submitted_at INTEGER NOT NULL,
  PRIMARY KEY (iso_week, level_code, player),
  FOREIGN KEY (level_code) REFERENCES levels(code) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_weekly_runs_rank
  ON weekly_runs (iso_week, level_code, ticks ASC, time_ms ASC, submitted_at ASC, player ASC);

CREATE TABLE IF NOT EXISTS saves (
  slot TEXT PRIMARY KEY,
  framed TEXT NOT NULL,
  clock TEXT NOT NULL,
  profile TEXT NOT NULL DEFAULT '',
  checksum TEXT NOT NULL,
  saved_at INTEGER NOT NULL
);

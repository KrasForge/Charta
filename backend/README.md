# Charta UGC & Leaderboard Backend

Zero-dependency ES module Cloudflare Workers + D1 backend for Charta's native wire formats:

- **`DDL1:`** content-addressed level shares (`src/game/LevelShare.h`)
- **`DDG1:`** deterministic ghost replay traces (`src/game/GhostReplay.h`)
- **`IKSAVE1`** framed cloud saves with deterministic last-writer-wins reconciliation (`src/game/SaveSync.h`)

All checksums (wire-format FNV-1a 64-bit with seed `1469598103934665603`), Crockford Base32 (`DD-` / `DG-` 13-char codes), unpadded Base64url, little-endian IEEE-754 ghost binary headers, and `SaveSync` last-writer-wins clock/hash tie-breaking match `charta_core` byte-for-byte.

## Architecture

| File | Responsibility |
| --- | --- |
| `wire.mjs` | Zero-dependency encoders, validators, and `SaveSync` LWW comparator |
| `store.mjs` | Async `MemoryStore` (local dev/tests) and `D1Store` (Cloudflare D1 SQLite) |
| `worker.mjs` | Web Fetch API Worker (`createApp(store)` + default Cloudflare Worker entry) |
| `schema.sql` | Cloudflare D1 SQLite schema for levels, tags, replays, weekly runs, and saves |
| `wrangler.toml` | Cloudflare Workers + D1 deployment manifest |
| `openapi.yaml` | OpenAPI 3.1 contract for all endpoints |
| `test/worker.test.mjs` | Node.js `node:test` integration & wire-format verification suite |

## Endpoints

| Method & Path | Description |
| --- | --- |
| `GET /health` | Health check and supported wire formats |
| `POST /v1/levels` | Validate and store a `DDL1:` level share by content-addressed `DD-` code (`201` new / `200` existing) |
| `GET /v1/levels` | Paginated catalog (`limit`, `offset`, `q` search, `tag` filter, `sort=new\|top\|plays`) |
| `GET /v1/levels/:code` | Fetch a stored level's metadata, `DDL1:` share string, and decoded `doodle-level` JSON |
| `POST /v1/levels/:code/replays` | Validate a `DDG1:` ghost replay bound to `:code`, update all-time & weekly leaderboards |
| `GET /v1/levels/:code/leaderboard` | Ranked runs ordered by lowest `ticks`, `timeMs`, `submittedAt`, `player` |
| `GET /v1/weekly` | Deterministic ISO-week schedule, FNV-1a seed, prompt, featured level, and top weekly runs |
| `GET /v1/saves/:slot` | Fetch stored `IKSAVE1` framed cloud save |
| `PUT /v1/saves/:slot` | Validate `IKSAVE1` checksum and run `SaveSync.h` last-writer-wins reconciliation (`{source, merged, updatedAt}`) |

## Testing (Node.js 22+, zero npm install required)

```bash
node --test backend/test/worker.test.mjs
```

## Deploying to Cloudflare Workers + D1

1. Create the D1 database and paste the returned `database_id` into `backend/wrangler.toml`:
   ```bash
   cd backend
   npx wrangler d1 create charta-ugc
   ```
2. Apply `schema.sql` locally or remotely:
   ```bash
   npx wrangler d1 execute charta-ugc --local --file=./schema.sql
   npx wrangler d1 execute charta-ugc --remote --file=./schema.sql
   ```
3. Run locally or deploy:
   ```bash
   npx wrangler dev
   npx wrangler deploy
   ```

---
type: integration
title: "Sharing and backend"
description: "The text formats for levels, replays and saves, how a score is checked, and what the server verifies and does not verify."
tags: ["share", "leaderboard", "replay", "backend", "cloudflare"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-bbfdfaa844c1c73182501833
    resource: repo://backend/worker.mjs
  - id: openwiki-source-7aa8957afe343ad7c4bbb342
    resource: repo://src/game/Leaderboard.h
  - id: openwiki-source-44c9d2860293ec17d9173550
    resource: repo://src/game/LevelShare.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Sharing and backend

| Prefix | Content | Code |
| --- | --- | --- |
| `DDL1:` | a level | `game/LevelShare.h` |
| `DDG1:` | a replay: the inputs of a run | `game/GhostReplay.h` |
| `IKSAVE1` | a saved game with a checksum | `game/SaveSync.h` |

A shared level is `DDL1:DD-CODE:DATA`. The code is a hash of the level's text, and the data is that text in base64url.
Reading it checks that they match. The hash finds damage and gives a level a short name. It is not a signature: anyone
can make a valid share of any level.

## Scores

`Leaderboard::submit` does not trust a time. It runs the level with the submitted inputs, accepts the run only if the
game is won, and takes the time from the simulation. The step length must be the fixed one, and the trace has a maximum
length. With `enforceFairness` a level must also pass the [solver](solver-and-repair.md) before it is registered.

## The server

`backend/` is a Cloudflare Worker with a D1 database, and an in-memory store for tests. Its endpoints are in
[backend/README.md](../../backend/README.md) and `backend/openapi.yaml`.

**The server does not run the simulation.** It checks the format of a replay, its checksum and its level. It cannot
tell whether the inputs win. A client that needs certainty has to replay a score with `verifyGhostReplay` or
`replayRun`.

The formats exist in three languages: C++, `backend/wire.mjs` and `web/wire_codec.mjs`. A change has to be made in all
of them, and the constants, such as the unusual start value of the hash, have to stay.

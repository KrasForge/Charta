---
type: concept
title: "Determinism and rollback"
description: "Why the same inputs give the same run, how rollback corrects predicted inputs, and what the state digests do and do not cover."
tags: ["determinism", "rollback", "digest", "replay"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-1f2f13844703446e5a45360d
    resource: repo://src/core/sim/Timeline.h
  - id: openwiki-source-b32b3809e7bd328a0f7f5c8c
    resource: repo://src/game/DeterminismFuzz.h
  - id: openwiki-source-c3d91b09c0b5a46898d8517f
    resource: repo://src/game/DoodleRollback.h
  - id: openwiki-source-8cc6180440abc99899581aae
    resource: repo://src/net/Rollback.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Determinism and rollback

The simulation reads no clock and uses no random numbers except from a generator with a given seed. The same level,
inputs and `dt` give the same run. That makes four things possible: rewind, network play, replays and checked scores.

This holds **for the same build on the same kind of machine**. Positions are `float`, and `std::sin` or a compiler's
optimizations can differ elsewhere. The WebAssembly build is compared with the native one in CI for one set of cases.

## Rewind

`sim::Timeline` stores the state and the state of the random generator after each step, 256 by default. `rewindTo` goes
back to a step that is still stored.

## Rollback

`net::RollbackSession` runs one game with several players without waiting for the network:

1. For a player whose input has not arrived, it assumes that player's last known input.
2. When the real input arrives and differs, it returns to the state before that frame and runs again from there.
3. States older than 256 frames (by default) are dropped.

`confirmedFrame` tells up to where all inputs are real. If an input comes for a frame that is already dropped, the
session starts from the oldest stored state, so the result is no longer guaranteed to be right.

`game::DoodleNetState` runs one copy of the level for each player.

## Digests

| Digest | Values | Used for |
| --- | --- | --- |
| `stateDigest` in `DoodleRollback.h` | the exact bits of the positions | comparing clients |
| `simulateDigest` in `DeterminismFuzz.h` | positions rounded to 1/1024 | the fuzzer |

`stateDigest` covers status, coins, player, enemies, keys, doors, switches, toggle walls and projectiles. It does **not**
cover the positions of pushed blocks, nor an enemy's direction or reload time. Two clients that differ only there have
the same digest until the difference shows elsewhere.

The fuzzer runs a level with random inputs twice and compares. It finds state that leaks into the rules, such as
uninitialized memory. It cannot find a difference between two machines.

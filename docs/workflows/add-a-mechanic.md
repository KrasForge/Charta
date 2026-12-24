---
type: workflow
title: "Add a mechanic"
description: "The files that a new game mechanic touches, in order, with the ones that are easy to forget."
tags: ["how-to", "mechanic", "extension"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-c3d91b09c0b5a46898d8517f
    resource: repo://src/game/DoodleRollback.h
  - id: openwiki-source-eaf775426207622d18f37ca0
    resource: repo://src/game/DungeonGame.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Add a mechanic

Keys and locked doors are a good example to follow; search for `lockedDoors`.

1. **Rules**, `game/DungeonGame.h`. Add a struct and a vector to `DungeonGame`, read the spawn type in `loadGame`, and
   change `update`. If the thing blocks the way, add it to `blocked` and `canPlaceBlock`. A level without it must play
   as before. Use no clock and no random numbers.
2. **Digest**, `game/DoodleRollback.h`. Add every value that changes to `stateDigest` **and** to
   `DoodleNetState::operator==`. If it is forgotten, clients can differ without anyone noticing.
3. **Solver**, `game/Solver.h`. Decide what the search does with it, and write that down in
   [Solver and repair](../levels/solver-and-repair.md). Doors and hazards are examples of what is ignored today.
4. **Capture**, if it can be drawn: `extendedObject` in `cv/Symbols.h`, or a label in `ml/GlyphCorpus.h`.
5. **Picture and sound**: `game/DungeonRenderData.h`, and `game/AudioAccessibility.h` for the colours for colour-blind
   players and the sound.
6. **Browser**: the same rule in `web/dungeon_sim.mjs`.
7. **Tests**: a new `tests/test_NAME.cpp` with the rule, a level without it, and a rollback over it.

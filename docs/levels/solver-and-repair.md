---
type: concept
title: "Solver and repair"
description: "How the solver decides that a level can be won, which mechanics it ignores, and what automatic repair moves."
tags: ["solver", "fairness", "par", "repair"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-ee5cc4f6927679e7964d02fc
    resource: repo://src/game/LevelRepair.h
  - id: openwiki-source-2015b53652b2f806b586f5bd
    resource: repo://src/game/Solver.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Solver and repair

`solve(game)` lays a grid over the level and searches the shortest way that collects all coins and ends at the exit. It
returns `solvable`, the length of that way in cells (`par`), the way itself, and what could not be reached.

## What "solvable" does not say

The solver is an approximation of the game. There are two searches, and they treat things differently:

| | Level without blocks | Level with pushable blocks |
| --- | --- | --- |
| cell size | 0.5 | one block (1.0) |
| walls | block the way | block the way |
| locked doors, solid toggle walls | **ignored: the way goes through them** | always closed; keys and switches do nothing |
| hazards | ignored | ignored |
| enemies | ignored, or avoided at their start with `enemiesAsHazard` | ignored |

So a level with a door whose key is out of reach counts as solvable if it has no blocks. A level with a block **and** a
door that must be opened counts as unsolvable although it may be fine. Moving enemies are never part of the search.

With more than 16 coins the exact search is skipped and the answer is `solvable = false`, even if all coins can be
reached. Look at `unreachableObjectives` in that case. The search with blocks gives up after four million states.

## Fairness and repair

`checkLevelFairness` is the same search on level JSON, with a reason when it fails. It inherits all of the above.

`repairLevel` changes a level that is not solvable: it moves the exit and the coins that cannot be reached to the nearest
place that can. It does not change walls, and it reports each move. If the player's own cell is blocked, nothing is
changed. Check `nowSolvable`; repair does not always succeed.

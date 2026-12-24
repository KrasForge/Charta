---
type: concept
title: "Dungeon game"
description: "The rules of the simulation: spawn types, the order of one update, movement, enemies, blocks, winning and losing."
tags: ["simulation", "rules", "enemies", "spawns"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-eaf775426207622d18f37ca0
    resource: repo://src/game/DungeonGame.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Dungeon game

`DungeonGame` is plain data with one function, `update(GameInput, dt)`. Everything happens on the flat x-z plane.

## Spawn types

`loadGame` understands these types. Any other is ignored without an error.

| Type | Becomes |
| --- | --- |
| `player` | the start position |
| `coin`, `treasure` | a coin |
| `exit`, `door` | the exit |
| `enemy`, `enemy_patrol`, `enemy_flee`, `enemy_ranged` | an enemy that chases, walks up and down, flees, or shoots |
| `key@N`, `lock@N` or `lockeddoor@N` | a key, and the doors it opens |
| `switch@N`, `toggle@N` or `togglewall@N` | a switch, and the walls it turns on and off |
| `hazard`, `spike` | a deadly place |
| `block` | a block that can be pushed |

The number after `@` links things. Without it the number is 0.

## One update

1. Push a block, then move the player. A blocked player slides along x or along z.
2. Collect coins.
3. Collect keys; each opens all doors with its number.
4. Press switches. A switch acts when it is stepped on, not while it is held.
5. Hazards, then enemies, then projectiles. A touch ends the game as **lost** at once.
6. The exit. The game is **won** if all coins are collected and the player is at the exit.

Because losing is checked first, a player who reaches the exit in the same step as an enemy loses. After the end,
`update` does nothing.

## Details worth knowing

- Input is a direction. Its length does not change the speed.
- Projectiles fly through walls until they hit the player or their time is over.
- A block moves a whole cell at a time, only straight, and only if the next place is free.
- A level without coins is won by reaching the exit. A level without an exit cannot be won.

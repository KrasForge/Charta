---
type: architecture
title: "Overview"
description: "The one data type that connects capture, simulation, solver and rendering, and the rule that keeps platform code thin."
tags: ["architecture", "scene", "core", "hosts"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-8996278fc04ac03d39a68e41
    resource: repo://src/game/DoodleScene.h
  - id: openwiki-source-022ad2a31008b096f1f556b5
    resource: repo://src/game/LevelFormat.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Overview

```
photo ----------> LevelSpec --convert()--> SceneDescription --loadGame()--> DungeonGame
level JSON -----> (lines, symbols)         (wall boxes, spawns)             update(input, dt)
level editor ---/                                                             |       |      |
                                                                           Solver  replay  picture
```

- A **`LevelSpec`** is what a person drew: walls as lines, and symbols with a type and a place. It is saved as
  `doodle-level` JSON.
- **`convert`** makes each piece of a line a box with height and thickness, and each symbol an `EntitySpawn`. The result is
  a `SceneDescription`.
- **`loadGame`** turns that into a `DungeonGame`, whose `update` is the game.

Maps from GeoJSON, TMX and SVG use the importers in `src/world`. They produce their own types and can place them in
the entity registry; a city game or a crowd simulation starts from there.

## Where code belongs

The rules, the capture and the network code use the C++ standard library only. They know nothing of OpenGL, windows or
Android. A platform reads input, calls the library, and draws what it returns. Therefore nearly everything can be tested
in seconds without a device.

| Folder in `src/` | Content |
| --- | --- |
| `core/` | entities, events, JSON, logging, fixed-step simulation, state hash, timeline |
| `cv/`, `ml/` | from picture to lines and symbols; a small classifier for glyphs |
| `world/` | importers and the navigation grid |
| `game/` | game modes, solver, level formats, replays, leaderboards |
| `net/` | rollback and the detection of diverging clients |
| `render/`, `ui/`, `audio/` | calculations and data for renderers, menus and sound |
| `doodle/` | the short way from a picture to a level that can be reviewed (`interpretPhoto`) |
| `mobile/` | the app's states and the drawing canvas, without Android |
| `ai/` | behaviour trees, and interfaces for computer-controlled characters |

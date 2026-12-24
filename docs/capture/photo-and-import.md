---
type: concept
title: "Capture and import"
description: "How a photo becomes walls and symbols, which colours mean what, and what the GeoJSON, TMX and SVG importers produce."
tags: ["computer-vision", "photo", "geojson", "tmx", "svg"]
verified:
  - by: openwiki/0.11.0
    at: 2026-12-24T00:12:11.004Z
sources:
  - id: openwiki-source-0e6c7d405bd6608adea4ad26
    resource: repo://src/cv/Symbols.h
  - id: openwiki-source-da3f1fca5b14725b0cf6f8fe
    resource: repo://src/game/PhotoLevel.h
  - id: openwiki-source-88a54d12eea807b930a7354a
    resource: repo://src/game/SymbolSpawns.h
  - id: openwiki-source-19c3781f3dfdafadd8f255b1
    resource: repo://src/ml/GlyphCorpus.h
generated: { by: "claude-code", at: "2026-12-24T00:12:11.004Z" }
---

# Capture and import

## From photo to level

| Step | Code | Result |
| --- | --- | --- |
| find the sheet and straighten it | `cv/Rectify.h`, `cv/Robust.h` | a square picture with white paper |
| find coloured marks | `cv/Symbols.h` | colour, shape, position and confidence of each mark |
| find walls | `cv/Vectorize.h`, `cv/Robust.h` | thinned, simplified lines |
| place things | `game/SymbolSpawns.h` | spawns |

There are two versions of the picture steps. The plain ones expect even light. The ones in `Robust.h` first remove
shadows, estimate the colour of the paper and correct a tilt; use them for real photos.

`loadPhotoGame` detects **symbols only**. It has to be given the walls, or the level has none. The WebAssembly
function `photoRgbaToLevel` and `doodle::interpretPhoto`, which the Android app uses, run both parts.

## What a colour means

| Colour | Object |
| --- | --- |
| green | player |
| blue | exit |
| yellow | coin |
| red | enemy |

The shape is recognized as well (circle, square, triangle, cross). It changes the object only if
`extendedVocabulary` is on. A mark with an unknown colour is dropped if it has no object.

`ml/GlyphNet.h` holds a small classifier that is trained on generated glyphs. Its accuracy is measured on such
drawings, not on photos of people's drawings. `cv/PhotoStress.h` damages clean pictures with blur, skew and compression
and says at which step the recognition fails.

## Maps

| Importer | Input | Produces |
| --- | --- | --- |
| `GeoJsonImporter.h` | OpenStreetMap data as GeoJSON | buildings, roads, regions, points of interest, barriers |
| `TmxImporter.h` | Tiled maps | tiles and objects |
| `SvgFloorPlanImporter.h` | an SVG floor plan | walls and a floor |

Each has `importString` and `emitToRegistry`. `NavMesh.h` makes a grid with free and blocked cells and finds paths on
it; `core/sim/Crowd.h` computes one flow field per goal, which many agents can follow at once.

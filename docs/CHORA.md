# Chora

Chora checks building layouts. It imports a floor plan with furniture and surroundings, measures how
wide the ways out are, looks for areas without an exit, simulates an evacuation, and writes a signed
receipt that anybody can verify offline. It is built on Charta's core and shares no code with the game.

> Chora is being added in steps (#484 to #493). This page describes the parts that are in place.

**A receipt reports simulation checks of the stated scene against the stated limits. It is not a
certification of compliance with any building code.**

## Determinism

The scene is on an integer grid, the engine uses its own trigonometry and is compiled without floating
point contraction or fast-math; CMake refuses such flags. Every tick is hashed into a chain.

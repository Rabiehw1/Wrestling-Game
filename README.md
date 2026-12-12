# Wrestling Game

An original 3D Nintendo 64 wrestling game. The first milestone is a local two-player match in one arena.

## Prototype controls

- Analog stick moves. A strikes and B grapples at close range.
- Z pins a downed opponent. The defender can kick out with B while they have energy.
- Start restarts the match.

## Build

From a libdragon toolchain shell, run `make` at the repository root. The build targets `wrestling-game.z64` for Reality.

The procedural geometry is an original visual blockout. It establishes the ring dimensions, match camera, and wrestler silhouettes. The target for final art is a detailed, textured late-N64 arena and distinct animated wrestler models. No commercial assets are used.

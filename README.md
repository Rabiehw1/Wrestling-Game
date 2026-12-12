# Wrestling Game

An original 3D Nintendo 64 wrestling game. This build stages a local two-player match at Breakwater Arena.

## Controls

- During the opening, **A** goes to the entrances and **Start** goes straight to the match.
- During an entrance, **B** pauses the scene and opens the wrestler's bio. **A** advances. **Start** skips to the match.
- Analog stick moves. **A** strikes and **B** grapples at close range. **Z** pins a downed opponent.
- The defender can kick out with **B** while they have energy. **Start** restarts the match.

## Build

In a libdragon toolchain shell, run `make` at the repository root. The output is `wrestling-game.z64`. Windows playback was tested with Reality v0.1.32. The build packages an uncompressed boot payload and uncompressed textures for that emulator.

The arena uses depth-buffered geometry, texture tiles for the audience and ring, articulated low-poly wrestlers, and a tracking match camera. The cinematic sequences use the same arena as the match. See [asset provenance](assets/README.md) for the original art and audio.

## Wrestlers and entrances

Each wrestler has an automatic entrance. Press **B** to pause it and read the bio, **A** to advance to the next wrestler, or **Start** to go straight to the match.

### Volt Mercer

**Breakwater Docks · 236 lb · Signature move concept: Circuit Breaker**

Volt learned to wrestle on a canvas strapped down between cargo cranes. He worked as a shipyard rigger by day and fought for the dockworkers' recreation league on night shifts. When the league's first paid show lost power, the crane operators swung their work lights over the ring. Volt won under those beams and has refused a normal entrance ever since.

**Blackout at the Breakwater.** The arena falls into deep blue. Crane-like spotlights sweep the canvas, blue sparks fire along the ropes, and the camera pushes in as Volt raises both fists.

### Atlas Cinder

**Redglass Ridge · 288 lb · Signature move concept: Furnace Drop**

Atlas was a kiln foreman before he wrestled professionally. When the shuttered plant threatened to take the union hall with it, he organized a benefit match and offered to headline it himself. He learned to wrestle from retired workers in that hall and used his first professional purse to repair the roof. He still bills every hometown appearance as a night shift.

**The Furnace Walks.** The ring goes dark red, orange spark columns rise around the ropes, and Atlas walks through the center before raising his arms for the camera.

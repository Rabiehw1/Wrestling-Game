# Wrestling Game

An original 3D Nintendo 64 wrestling game. Choose from three wrestlers for a local two-player match at Breakwater Arena.

## Controls

- On the title screen, **Start** opens the roster and **A** starts the entrance showcase.
- On the roster, use the **D-pad** or **analog stick** and press **A** to pick each player. Either controller can make both picks. Controller ports 1 and 2 control their respective wrestlers in the ring. Press **Start** to fight with the displayed lineup.
- During an entrance, **B** opens or closes the wrestler's bio, and **A** advances. **Start** skips the entrances.
- In the ring, the **D-pad** or **analog stick** moves, **A** strikes, **B** grapples at close range, and **Z** pins a downed opponent. The defender can kick out with **B** while they have energy.
- Press a follow-up move just before the current one ends to queue it for when the wrestler is ready.
- **Start** restarts the same matchup. After a victory, **B** returns to the roster.

## Build

In a libdragon toolchain shell, run `make` at the repository root. The output is `wrestling-game.z64`. Windows playback was tested with Reality v0.1.32. The build packages an uncompressed boot payload and uncompressed textures for that emulator.

The arena uses depth-buffered geometry, texture tiles for the audience and ring, articulated low-poly wrestlers, and a tracking match camera. The cinematic sequences use the same arena as the match. See [asset provenance](assets/README.md) for the original art and audio.

## Wrestlers and entrances

The showcase plays all three entrances. Confirm both wrestlers in the roster to watch the selected matchup's entrances before the bell.

### Volt Mercer

**Breakwater Docks · 236 lb · Signature move concept: Circuit Breaker**

Volt learned to wrestle on a canvas strapped down between cargo cranes. He worked as a shipyard rigger by day and fought for the dockworkers' recreation league on night shifts. When the league's first paid show lost power, the crane operators swung their work lights over the ring. Volt won under those beams and has refused a normal entrance ever since.

**Blackout at the Breakwater.** The arena falls into deep blue. Crane-like spotlights sweep the canvas, blue sparks fire along the ropes, and the camera pushes in as Volt raises both fists.

### Atlas Cinder

**Redglass Ridge · 288 lb · Signature move concept: Furnace Drop**

Atlas was a kiln foreman before he wrestled professionally. When the shuttered plant threatened to take the union hall with it, he organized a benefit match and offered to headline it himself. He learned to wrestle from retired workers in that hall and used his first professional purse to repair the roof. He still bills every hometown appearance as a night shift.

**The Furnace Walks.** The ring goes dark red, orange spark columns rise around the ropes, and Atlas walks through the center before raising his arms for the camera.

### Relampago

**Puerto Rayo · 214 lb · Lightning Jab**

Relampago grew up running lights at a neighborhood ring. An empty card gave him his first match. He designed his red-and-gold mask after the ring's old marquee and kept the colors when he joined Breakwater.

**Flash of Lightning.** Gold sparks and lightning frame the ramp. Relampago steps through the ropes and raises both hands as the arena lights come up.

Relampago uses the supplied jab animation on every swing. The jab lands at extension if the opponent is in reach. A clean strike against him plays the supplied recoil, and movement or a new move takes over as soon as he can act.

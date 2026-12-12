# Wrestling Game

An original 3D Nintendo 64 wrestling game. Pick Volt Mercer, Atlas Cinder, or Relampago for a singles match at Breakwater Arena against the CPU or a second player.

## Controls

| Where | Nintendo 64 inputs |
| --- | --- |
| Title | **Start** opens the roster. **A** starts the entrance showcase. |
| Roster | **D-pad / stick** picks a wrestler. **A** confirms the highlighted slot and queues the entrances after both picks. **L** switches between CPU and local play. **R** changes the CPU difficulty. **Start** begins a match with the displayed lineup. |
| Entrance | **B** opens or closes the bio. **A** advances. **Start** skips. |
| Standing | **D-pad / stick** moves. **A** strikes. In grabbing range, tap **B** for a quick grapple or hold **B** through the charge cue for a strong grapple. |
| Clinch | **A** works the body, **Left / Right + A** works the arms, and **Down + A** works the legs. |
| Defense | Time **L** during an incoming move to reverse it. A missed counter briefly leaves you open. |
| Finish | Land attacks and counters to build Momentum. Press **R** in range when the finisher is ready. Press **Z** to cover a downed wrestler. |
| On your back | Press **B** when the pin meter's marker crosses gold. You get one attempt per count. |
| Results | **Start** rematches the current lineup. **B** returns to the roster. |

Local matches use Nintendo 64 controller ports 1 and 2. The CPU mode uses port 1. Each wrestler's HUD shows Momentum and damage to the head, arms, body, and legs. Leg damage slows movement and arm damage makes grapples harder to hold.

## Build and test

In a libdragon toolchain shell, run `make` at the repository root. It produces `wrestling-game.z64`. Run `make test` with a host C compiler to check the match rules without launching the emulator. On Windows with MSYS2 UCRT64, use `make test HOST_CC=gcc`.

The arena uses depth-buffered geometry, textured crowds and ring surfaces, articulated wrestlers, and a tracking camera. See the [development roadmap](docs/roadmap.md), [Phase 0 and 1 verification](docs/phase-0-1.md), and [asset provenance](assets/README.md).

## Wrestlers and entrances

The showcase plays all three entrances. Confirm both wrestlers in the roster to watch the selected matchup's entrances before the bell.

### Volt Mercer

**Breakwater Docks · 236 lb · Signature move: Circuit Breaker**

Volt learned to wrestle on a canvas strapped down between cargo cranes. He worked as a shipyard rigger by day and fought for the dockworkers' recreation league on night shifts. When the league's first paid show lost power, the crane operators swung their work lights over the ring. Volt won under those beams and has refused a normal entrance ever since.

**Blackout at the Breakwater.** The arena falls into deep blue. Crane-like spotlights sweep the canvas, blue sparks fire along the ropes, and the camera pushes in as Volt raises both fists.

### Atlas Cinder

**Redglass Ridge · 288 lb · Signature move: Furnace Drop**

Atlas was a kiln foreman before he wrestled professionally. When the shuttered plant threatened to take the union hall with it, he organized a benefit match and offered to headline it himself. He learned to wrestle from retired workers in that hall and used his first professional purse to repair the roof. He still bills every hometown appearance as a night shift.

**The Furnace Walks.** The ring goes dark red, orange spark columns rise around the ropes, and Atlas walks through the center before raising his arms for the camera.

### Relampago

**Puerto Rayo · 214 lb · Lightning Jab**

Relampago grew up running lights at a neighborhood ring. An empty card gave him his first match. He designed his red-and-gold mask after the ring's old marquee and kept the colors when he joined Breakwater.

**Flash of Lightning.** Gold sparks and lightning frame the ramp. Relampago steps through the ropes and raises both hands as the arena lights come up.

Relampago uses the supplied jab animation for his standing strike and the final burst of Lightning Jab. The fist reaches full extension on the contact tick. His hit reaction and celebration also use the supplied clips.

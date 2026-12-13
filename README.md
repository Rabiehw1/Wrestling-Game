# Wrestling Game

An original 3D Nintendo 64 wrestling game. Pick Volt Mercer, Atlas Cinder, Relampago, Blaze, or Thunder for a singles match at Breakwater Arena against the CPU or a second player.

## Controls

| Where | Nintendo 64 inputs |
| --- | --- |
| Title | **Start** opens the roster. **A** starts the entrance showcase. |
| Roster | **D-pad / stick** picks a wrestler. **A** confirms the highlighted slot and queues the entrances after both picks. **L** switches between CPU and local play. **R** changes the CPU difficulty. **Start** begins a match with the displayed lineup. |
| Entrance | **B** opens or closes the bio. **A** advances. **Start** skips. |
| Standing | Move with the D-pad. Flick the stick to taunt. Tap **A** near the opponent to grapple or hold **A** for a strong grapple. Tap **B** to strike, hold **B** for a heavy strike, or press **A+B** together. Directions and distance select variants. |
| Clinch | Press **A** or **B** with neutral, left/right, up or down. Start behind the opponent for a rear tie. In a strong tie, flick the stick for a special when Momentum is ready. |
| Running | Hold **C-Down** to run. Use **B**, **A+B** or **A** for a running attack or grab. |
| Defense | Time **L** to reverse an incoming move. **R** also reverses during an incoming attack. A missed L reversal briefly leaves you open. |
| Ground | **B** attacks a downed opponent. **A** uses a head or leg move based on approach. Flick the stick for a ground special. **L** or **Z** covers when eligible. |
| Finish | Land attacks and counters to build Momentum. **R** is a finisher shortcut when ready and the opponent is idle. |
| Whips | Press **C-Down** in a grapple. Aim diagonally for a corner. **C-Left** turns a tie and **R** releases it. |
| Ground control | **C-Left** turns or seats a downed opponent. Escape submissions with six **A** or **B** taps or crawl to the ropes. **R** releases a hold. |
| Ring edges | **C-Up** climbs at a corner or crosses the ropes. From the apron, hold **C-Down** and press **C-Up** to step to the floor. |
| Partner | Hold **C-Right** with **A** or **B** for an assist. |
| On your back | Press **B** once when the pin meter's marker crosses gold. A press before or after gold uses up that count's kickout, so wait for the next count. A fresh defender automatically escapes a non-finisher cover after one count. |
| Results | **Start** rematches the current lineup. **B** returns to the roster. |

Local matches use Nintendo 64 controller ports 1 and 2. The CPU mode uses port 1. Each wrestler's HUD shows Momentum and damage to the head, arms, body, and legs. Leg damage slows movement and arm damage makes grapples harder to hold.

## Match flow

Matches build in stages instead of ending after a few moves.

- **Damage builds slowly.** Moves deal a share of their listed wear, and the same move repeated back to back does half as much each time.
- **Momentum swings both ways.** Landing moves raises it, taking them lowers it, and a reversal costs the attacker. A wrestler well ahead on momentum gets an earlier reversal window; a beaten one gets a later one.
- **Tie-ups are contested.** Press **A** as the opponent's grab lands to fight it; the wrestler with more momentum and less damage wins the tie-up.
- **Pins need a worn opponent.** A fresh wrestler kicks out at two automatically, even after a finisher. Kicking out late in a match fires the wrestler up: a momentum surge, shorter staggers and an earlier reversal window for a few seconds.
- **Getting up takes longer as damage builds**, and the attacker always gets a moment to follow up after a big move.
- **The CPU plays the match in phases:** it feels out the opponent early, works its preferred body part, follows up on downed opponents, saves pins for worn opponents and finishers for the closing stretch, and reverses more when it has momentum.

## Wrestler move sets

Every wrestler must fill all 139 [move slots](moves/slots.csv), including provisional inputs.
See [adding a wrestler](docs/movesets.md) for the template workflow, validation and complete match controls.

## Build and test

With Python 3.9+ installed, in a libdragon toolchain shell, run `make` at the repository root. It produces `wrestling-game.z64`. Run `make test` with a host C compiler to check the match rules without launching the emulator. Run `make flow` to play 250 CPU-vs-CPU matches headlessly and check match length, control changes, reversals and near falls against target ranges. On Windows with MSYS2 UCRT64, use `make test HOST_CC=gcc`.

The arena uses depth-buffered geometry, textured crowds and ring surfaces, articulated wrestlers, and a tracking camera. The bundled [Tiny3D renderer](third_party/tiny3d/README.md) runs geometry transforms on the RSP. Matches present every other video retrace, targeting 30 FPS on NTSC and 25 FPS on PAL. Controls are still sampled on every retrace. See the [development roadmap](docs/roadmap.md), [Phase 0 and 1 verification](docs/phase-0-1.md), and [asset provenance](assets/README.md).

## Wrestlers and entrances

The showcase plays all five entrances. Confirm both wrestlers in the roster to watch the selected matchup's entrances before the bell.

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

### Blaze and Thunder

Pick Blaze on the fourth card and Thunder on the fifth. Press **Start** to jump into the match or confirm both picks with **A** for entrances. For a signature move, build 70 Momentum, hold **A** for a strong front grapple, then flick the stick.

| Wrestler | Signature | CPU preference | Entrance |
| --- | --- | --- | --- |
| Blaze | High Arc | Arms | Brush Fire |
| Thunder | Thunder Fall | Body | Rolling Thunder |

The game plays synchronized lead and receiver tracks for the recorded grapples and covers. High Arc and Thunder Fall use the V17 Exchange takes. Other actions still use a mix of recorded and procedural poses. The CPU waits for 85 total damage or a finisher before covering. Below 55 damage, a non-finisher cover breaks automatically after one count.

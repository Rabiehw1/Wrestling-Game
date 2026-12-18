# Wrestling Game

An original 3D Nintendo 64 game at Breakwater Arena. The current version focuses on walking, punching and grappling. Both controller ports use the same controls. With just one controller, the other wrestler stays idle and reacts to contact. Play continues until you return to the roster.

## Enter the ring

Press **Start** on the title screen to open the roster, then **Start** again to enter the ring with the displayed lineup. To change the lineup, choose with the D-pad or stick and confirm each wrestler with **A**. Confirming both picks plays their entrances. **Start** skips the entrances. During play, **Start** returns to the roster.

## Three standing actions

| Action | Input | Result |
| --- | --- | --- |
| Walk | D-pad or analog stick | Walk at the selected wrestler’s stride and cadence. The stick controls speed. Diagonal movement has the same limit. |
| Punch | Press **B** | Throw one punch immediately. A hit makes the other wrestler recoil. Holding the button does not repeat the punch. |
| Grapple | Press **A** | Reach for the other wrestler. If the reach connects, both wrestlers lock up and the move choices appear. |

Walk close enough to make contact. An out-of-range punch or reach plays its animation and misses.

## Choose a move after grabbing

Tap **A** for the quick list or keep the original **A** press held for about a third of a second for the strong list. Both start with the same reach. Once the strong list appears you can release **A**.

| Starting position | Quick grapple | Strong grapple |
| --- | --- | --- |
| Face to face | Collar and elbow tie | Step in and clasp behind the lower back |
| Behind | Control one arm and the waist | Bring both arms around the waist |

Corners use the same grips with their own follow-up lists.

The player who grabbed has four seconds to choose a move. Hold a D-pad direction to preview the move names, then press **A** again or press **B**. In a strong hold, flick the analog stick from neutral for the listed signature. Each wrestler keeps [36 follow-up assignments](docs/movesets.md), including front, rear and corner moves.

For the **strong vertical suplex**, face the opponent away from a corner and hold **A** until the strong list appears. Release **A**, then press **D-pad Up + A** with Blaze, Volt or Relámpago, or **D-pad Up + B** with Atlas or Thunder. The lead changes grips, dips, lifts the other wrestler overhead, pauses and arches back into the landing.

An unused hold releases automatically. A wrestler who lands on the mat gets up automatically. There are no CPU decisions, pins, reversals, damage or momentum meters, or win conditions.

## Build and code checks

With Python 3.9+ and a libdragon toolchain, run `make` to produce `wrestling-game.z64`. Run `make clean` first if your existing build directory contains files from an older version.

Run `make test` with Python and a host C compiler for the input, match and grapple table unit tests. On Windows with MSYS2 UCRT64 use `make test HOST_CC=gcc`. These tests run without graphics, an emulator or the game executable. Humans handle playtesting.

All five wrestlers have independent 18-joint models, hand weights and motion tracks. See [V17 model sources and exports](assets/README.md#v17-roster) for what came from the original files and what was reconstructed. The second test binary checks every stored animation key, weighted skinning, each move’s two roles, and continuity into get-up animations.

The renderer uses [Tiny3D](third_party/tiny3d/README.md) and the [original arena assets](assets/README.md). The game samples both controllers on each video retrace.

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

Relampago uses the supplied jab and recoil animations.

### Blaze and Thunder

Blaze enters to Brush Fire and uses High Arc in a strong front grapple. Thunder enters to Rolling Thunder and uses Thunder Fall.

## Credits

The renderer uses [Tiny3D](https://github.com/HailToDodongo/tiny3d) by Max Bebök. See the [MIT license](third_party/tiny3d/LICENSE) and [revision and local changes](third_party/tiny3d/README.md). The Nintendo 64 toolchain and runtime come from [libdragon](https://github.com/DragonMinded/libdragon) and its contributors.

As of 2026-12-18 the ROM includes the Tiny3D license as `tiny3d-license.txt` in its DragonFS filesystem.

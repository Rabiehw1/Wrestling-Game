# Tiny3D

Core 3D renderer from [Tiny3D](https://github.com/HailToDodongo/tiny3d) at
[ec557373e986b5e041cc102a7ff787eb07921937](https://github.com/HailToDodongo/tiny3d/tree/ec557373e986b5e041cc102a7ff787eb07921937).
This revision builds with the game's libdragon toolchain. The game uses its RSP
geometry and math routines with its own arena, mesh and animation data.
The ROM build assembles the checked-in microcode and generates its address table.

The vertex loader uses the second RGBA word from its aligned vector store.
This avoids the zero color observed on every other vertex with the original
unaligned store in Reality's RSP interpreter.

# Asset provenance

The audience, key art, and face textures were generated with the built-in image generator and reduced to the dimensions used in the ROM. The reference recording and screenshots informed the shot sequence, geometry scale, and crowd density. No material from the reference recording is packed into the ROM.

## Generated art direction

- **Audience panels** — a straight-on, dark indoor sports crowd with three packed rows, varied denim and clothing, raised hands, blank signs, and warm broadcast lighting. Crop into three game-size spectator panels. Exclude logos, text, ring, and wrestlers.
- **Title and HUD portraits** — an original face-off between Volt Mercer, a lean shipyard wrestler in teal and white wrist tape, and Atlas Cinder, a broad veteran in graphite and burnt orange. Industrial arena, cyan and copper light, dark lower area for the title lettering, fictional faces and no wrestling branding.
- **Face UVs** — use the original title art as the identity reference. Two tightly cropped, symmetric, straight-on mugshots with uniform warm frontal light, swept-back hair and slight stubble for Volt, a crew cut and squared beard for Atlas. Keep the faces, hair, and proportions distinct. No text or marks.

The canvas, apron, entrance stage, ramp, boots, and gear patterns were drawn for the game's texture layout. The `.pcm` files are original synthesized mono audio at 22.05 kHz. Regenerate them with `python tools/make_audio.py` from an environment with NumPy.

## V17 roster

Each wrestler has a separate mesh, bind positions, skin weights, walk cycle, stance, punch, grapple and paired tracks. All use the same 18 named joint slots to describe actions. The two players independently sample their own tracks at the same move time. The three standing actions and 36 follow-up assignments per wrestler are unchanged.

| Wrestler | Design and motion sources |
| --- | --- |
| Blaze | The supplied Blaze-V17.glb provided the 1,800 triangles, both finger joints, all 11 two-bone blends and the complete 720-key Exchange at 24 Hz. That file contains one continuous performance. Its approach, guard, High Arc, receiving Thunder Fall and recovery supply playable segments. The separate punch, recoil and missing actions were authored or reconstructed. |
| Thunder | The saved V17 geometry and materials provide the 1,800-triangle body. In the absence of the original Thunder GLB, corresponding V17 hand and arm vertices restore lost weights using Blaze’s matching rest geometry. The two surviving signature roles come from the V17 portion of the paired archive. The missing poses, fingers and motion are reconstructions. |
| Volt Mercer | A newly sculpted 1.85 m model with a narrower waist, taped wrists, a forward left guard, a straight left and a 1.06 m stride. The original painted face, teal gear and boots are retained. |
| Atlas Cinder | A new 1.96 m heavyweight model with wider shoulders and hips, elbow padding, a broad stance, a right hand and a 1.19 m stride. The original charcoal and copper gear and face maps are retained. |
| Relampago | The original full red-and-gold masked mesh and the guard, jab, recoil and victory tracks come from the saved rig. The V17 design adds knuckle joints and animation, a lower walking stance, a 0.975 m step cycle and both grapple roles. |

### Grapple animation

The playable front and rear reaches and holds are newly authored. The full Blaze Exchange remains intact. Each of the 25 ordered matchups has four paired holds, including when the same wrestler appears twice. In the GLB exports, pair a clip such as `BodyLock_Lead_vs_Thunder` in Blaze’s file with `BodyLock_Receive_vs_Blaze` in Thunder’s file. Start both at the same origin and time.

The hands open outside the guard before contact at tick 9. In front, the lead hooks a hand over the shoulder as the other wrestler brings a forearm up underneath. From behind, the lead catches the upper arm and wraps the waist. Both holds settle over the next 13 ticks. Keeping A down until tick 22 starts the strong transition from that same pose. The lead tucks an elbow, drops the hips and joins both hands.

During the hold the lead draws in, then the other wrestler braces. Only these grip adjustments and weight shifts repeat. The animator can adjust these phases in `tools/clinch.py`. It uses each actor’s own bones to place the feet and fit each grip to the other wrestler before export. The console streams the resulting keys as it does for a throw.

### Strong vertical suplex

`tools/suplex.py` fits a separate throw to each ordered pairing. For example, start `StrongVerticalSuplex_Lead_vs_Thunder` from Blaze alongside `StrongVerticalSuplex_Receive_vs_Blaze` from Thunder. Both clips use one key per 60 Hz match tick. The first key comes from the body lock. A short blend joins it to the hold currently on screen.

The hands shift to the hip and neck as the receiver’s arm comes over the shoulder. The lead dips at tick 36, lifts, pauses near vertical at tick 78 and arches back. Impact occurs at tick 127 (2.12 seconds). The extra 14 ticks allow for the grip change. The last key at tick 244 matches the existing recovery. Atlas and Thunder retain the quick version with impact at tick 113.

### Timing and recovery

The motion bank stores the uncut Blaze performance alongside the playable clips. Movement under player control removes horizontal travel from the selected walking keys. Full input advances one stride in a 24 Hz key cycle. Smaller stick inputs reduce travel and advance the legs proportionally. Punch and reach clips align their contact keys with the input timings. Changes between clips blend local rotations and root positions. Skin matrices are calculated from each wrestler’s own bind pose.

For moves missing from the V17 performance, the authoring tools use the saved choreography as a guide. That archive includes standard actions from v9 and Hip Toss and Back Drop from v13. The tools fit the missing actions to each skeleton, add hand movement, and bake separate lead, receive, follow-through and get-up tracks. The game reads only the new motion bank. A few choices share a throw, as described in the [move list](../docs/movesets.md).

A seated landing keeps its pelvis orientation. Using the head-to-hip direction for a seated body used to turn the wrestler around instantly. Both recovery tracks start at the actual last pose of the move. Walking immediately interrupts the lead’s follow-through. The receiver turns toward the opponent as the feet plant. Ground actions remain disabled.

### Building and editing the characters

The standard build and host tests use the checked-in files and require no GLBs. Rebuilding the characters requires Python, NumPy, SciPy and the original Blaze-V17.glb. Put the original Thunder-V17.glb in the same source directory if available. Keep the source directory separate from the export directory.

    python3 tools/bake_roster.py PATH_TO_ORIGINALS --export-dir dist/characters
    python3 tools/bake_roster.py PATH_TO_ORIGINALS --check
    make test

The export directory receives a separate GLB per wrestler, in meters, with embedded textures, named skeletons, and individual clips. These are editable exports of the playable designs. The original Blender files use different axes and units. Keep the originals for rebaking. The optional texture refresh command is `python3 tools/import_v17.py PATH_TO_ORIGINALS` with Pillow installed. The 64×32 and 32×64 game textures fit the N64 texture memory budget.

Rebuild and commit `roster_mesh.inc`, `roster_clips.inc`, `pairs.inc` and `roster.bin` together. The runtime streams two 160-byte samples per actor. Each sample stores 18 signed quaternion keys, the root and the pelvis. Positions use 4096 units per meter. Each unique weighted blend has its own palette entry. The N64 uses fixed-point vertex and matrix formats.

The files in `reference/` are offline sources. The historical `tools/bake_pairs.py` recreates the guide archive only. The older lightweight geometry generated by `tools/make_match_meshes.py` is unused by this roster.

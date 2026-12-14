# Asset provenance

The audience, key art, and face textures were generated with the built-in image generator and reduced to the dimensions used in the ROM. The reference recording and screenshots informed the shot sequence, geometry scale, and crowd density. No material from the reference recording is packed into the ROM.

## Generated art direction

- **Audience panels** — a straight-on, dark indoor sports crowd with three packed rows, varied denim and clothing, raised hands, blank signs, and warm broadcast lighting. Crop into three game-size spectator panels. Exclude logos, text, ring, and wrestlers.
- **Title and HUD portraits** — an original face-off between Volt Mercer, a lean shipyard wrestler in teal and white wrist tape, and Atlas Cinder, a broad veteran in graphite and burnt orange. Industrial arena, cyan and copper light, dark lower area for the title lettering, fictional faces and no wrestling branding.
- **Face UVs** — use the original title art as the identity reference. Two tightly cropped, symmetric, straight-on mugshots with uniform warm frontal light, swept-back hair and slight stubble for Volt, a crew cut and squared beard for Atlas. Keep the faces, hair, and proportions distinct. No text or marks.

The canvas, apron, entrance stage, ramp, boots, and gear patterns were drawn for the game's texture layout. The `.pcm` files are original synthesized mono audio at 22.05 kHz. Regenerate them with `python tools/make_audio.py` from an environment with NumPy.

## In-ring character textures

The in-ring designs use the original portraits and face art in this repository. The Showdown 64 reference was played locally to study proportions, clothing silhouettes, and pose readability. Run python tools/make_fighters.py with Pillow to regenerate their head, singlet, trunks, and boot maps and the referee jersey.

Volt and Atlas use body geometry adapted from the supplied Relampago.glb. The import fits the torso, articulated limbs, boots, and pads to the game's existing poses, then applies each wrestler's face and palette. The original file remains an offline authoring input. To regenerate the geometry, run the following command with Python and NumPy from the repository root.

    python tools/import_relampago.py "path/to/Relampago.glb" assets/relampago_body.inc

## Relampago's playable design

Relampago uses the supplied rigged GLB's full red-and-gold costume, mask, and original materials. His guard, jab, clinch, recoil, and victory clips come from that file. Walking and grapple poses use the shared match rig. The portrait is rendered from the supplied mesh. Run the following with Python, NumPy, and Pillow to rebuild the derived assets.

    python tools/import_relampago_rig.py "path/to/Relampago-Rigged.glb" assets/relampago_rig.inc assets/portrait-relampago.png

Matches use lighter models generated from the baked originals. The entrance models retain their full geometry. Run python tools/make_match_meshes.py with NumPy after rebaking either original mesh to refresh the match models.

## Blaze and Thunder

The supplied Blaze-V17.glb and Thunder-V17.glb provide the 1,800-triangle meshes, UVs and colors. Run `python3 tools/import_v17.py /path/to/out` with NumPy and Pillow to regenerate the checked-in C data, portraits and textures. Normal builds need only the generated assets. The shared 16-joint rig binds each group of fingers to its palm. Each RGBA16 texture occupies at most 4 KiB of texture memory. The music generator includes both entrance themes. Runtime music loading retains up to two tracks for crossfades.

## Paired motion

Run `python3 tools/bake_pairs.py PATH` with the original v9, v13 and v17 directories under PATH. The script takes the Body Blow, holds, rises and other standard tracks from v9, Hip Toss and Back Drop from v13, and High Arc and Thunder Fall from the v17 Exchange. It also connects the bridge to Back Rise for three throws. The checked-in pairs.bin and pairs.inc must be updated together. Each sample has two actors with 16 affine transforms stored in big-endian signed fixed point at 4096 units per meter. The renderer reads two samples per pair into a 1536-byte buffer.

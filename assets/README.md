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

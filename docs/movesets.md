# Wrestler move sets

## Add a wrestler

1. From the repository root, run `python3 tools/movesets.py new blaze nova` to make a complete, independent `moves/wrestlers/nova.csv`. Substitute any existing profile for `blaze`. The command refuses to overwrite a file.
2. Use [the slot list](../moves/slots.csv) to look up a situation by number. Edit the action column in the new file. Use exact IDs from [the action list](../moves/actions.csv) or the native IDs below. Keep each number once, even when two moves are identical. Run `make validate-moves` to check the data.
3. To make Nova playable, add `NOVA_MODEL` before `ROSTER_COUNT` in `match.h`, add the corresponding fighter, model and presentation assets, and append `NOVA_MODEL,nova,ARM,40` to [the roster](../moves/roster.csv) in enum order. ARM sets the CPU's preferred target. The final field is the percentage of strong grapples (0–100). A template alone does not add a selectable fighter.
4. Run `make test` and then `make` in a libdragon environment. Set `PYTHON=python` if needed. The build generates static C data under build/. Never save generated enum values in a game save. Use profile names and the 1-based slot IDs.

## Contract

The 139 slots are mandatory for every profile. The 79 proposed and 60 established inputs have the same validation and dispatch rules. The flag records design provenance only. The display input describes the human gesture. The context and command form its machine key. Reusing an action is allowed. Missing slots, duplicates, unknown actions, incompatible contexts and missing roster profiles fail validation. C assertions check roster size and order.

Blaze and Thunder preserve the two spreadsheet columns as templates. Volt and Relampago start from Blaze, Atlas from Thunder. The playable profiles retain their native short strikes, six limb-targeting clinch moves and individual finishers. Each CSV stands alone. Template changes do not propagate to existing wrestlers.

| Native context | Available IDs |
| --- | --- |
| STANDING_CLOSE | VOLT_JAB, ATLAS_ELBOW, FLASH_JAB |
| FRONT_QUICK | SNAPDOWN, ARM_WRENCH, LEG_SWEEP |
| FRONT_STRONG | BODY_SLAM, SHOULDER_THROW, LEG_DROP |
| FRONT_STRONG with SPECIAL | CIRCUIT_BREAKER, FURNACE_DROP, LIGHTNING_JAB |

For example, slot 7 is a quick front tie followed by Up+B. Volt uses HipToss and Atlas uses VerticalSuplex. To change Volt only, replace `7,HipToss` in volt.csv with `7,VerticalSuplex`. Use `wrestler_move(VOLT_MODEL, CTX_FRONT_QUICK, CMD_UP_B)` in C. The two-stage lookup also works for unregistered templates through `move_assignment(SET_blaze, 7)`. Invalid queries return NO_MOVE, zero or NULL as appropriate.

## Match support

The singles game dispatches these 45 slots through the profile. Host tests exercise selection and contact for all three fighters.

| Slots | Live situations |
| --- | --- |
| 1–26 | Quick and strong front and rear ties, both buttons and specials |
| 29–35 | Near and far taps, heavy strikes and simultaneous A+B |
| 43–49 | Running strikes, running grabs and a running attack against a downed opponent |
| 54, 58, 60, 62, 64 | Face-up head and leg actions, specials and a ground strike |

The other 94 slots remain required and queryable. CATALOG_MOVE keeps unsupported situations out of damage resolution. The baseline game still handles walking, counters, presentations and pinning separately. Distinct prone and seated states, sustained submissions, corner, rope, apron, aerial and team sequences still need gameplay integration. A head or leg grab currently resolves as one timed hit. Blaze and Thunder have no selectable models here.

The clip roles, events, and states describe the source animation inventory. The compiler converts authored 24 Hz event frames to 60 Hz match ticks. It assigns provisional wear and knockdown by move type. The console uses existing procedural poses for new actions until dedicated clips are imported. Native moves keep their authored definitions in moves.c. The original 70-point special threshold remains in effect.

When adding an action, give it compatible contexts, a clip role or pair, frame count, events, state transition, damage target and pose. Add a command constraint in tools/movesets.py for a specialized standing or running input. Wire new live contexts through match.c and add a controller-to-contact test. If extending the slot contract, append a permanent ID, update SLOTS and the count tests, and fill the new row in every profile in the same commit.

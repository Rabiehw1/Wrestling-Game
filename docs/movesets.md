# Wrestler move sets

## Add a wrestler

1. From the repository root, run `python3 tools/movesets.py new blaze nova` to make a complete, independent `moves/wrestlers/nova.csv`. Substitute any existing profile for `blaze`. The command refuses to overwrite a file.
2. Use [the slot list](../moves/slots.csv) to look up a situation by number. Edit the action column in the new file. Use exact IDs from [the action list](../moves/actions.csv) or the native IDs below. Keep each number once, even when two moves are identical. Run `make validate-moves` to check the data.
3. To make Nova playable, add `NOVA_MODEL` before `ROSTER_COUNT` in `match.h`, add the corresponding fighter, model and presentation assets, and append `NOVA_MODEL,nova,ARM,40` to [the roster](../moves/roster.csv) in enum order. ARM sets the CPU's preferred target. The final field is the percentage of strong grapples (0–100). A template alone does not add a selectable fighter.
4. Run `make test` and then `make` in a libdragon environment. Set `PYTHON=python` if needed. The build generates static C data under build/. Never save generated enum values in a game save. Use profile names and the 1-based slot IDs.

## Contract

The 139 slots are mandatory for every profile. The 79 proposed and 60 established inputs have the same validation and dispatch rules. The flag records design provenance only. The display input describes the human gesture. The context and command form its machine key. Reusing an action is allowed. Missing slots, duplicates, unknown actions, incompatible contexts and missing roster profiles fail validation. C assertions check roster size and order.

Blaze and Thunder use the two original spreadsheet profiles directly. Volt and Relampago start from Blaze, Atlas from Thunder. Those three profiles retain their native short strikes, six limb-targeting clinch moves and individual finishers. Each CSV stands alone. Template changes do not propagate to existing wrestlers.

| Native context | Available IDs |
| --- | --- |
| STANDING_CLOSE | VOLT_JAB, ATLAS_ELBOW, FLASH_JAB |
| FRONT_QUICK | SNAPDOWN, ARM_WRENCH, LEG_SWEEP |
| FRONT_STRONG | BODY_SLAM, SHOULDER_THROW, LEG_DROP |
| FRONT_STRONG with SPECIAL | CIRCUIT_BREAKER, FURNACE_DROP, LIGHTNING_JAB |

For example, slot 7 is a quick front tie followed by Up+B. Volt uses HipToss and Atlas uses VerticalSuplex. To change Volt only, replace `7,HipToss` in volt.csv with `7,VerticalSuplex`. Use `wrestler_move(VOLT_MODEL, CTX_FRONT_QUICK, CMD_UP_B)` in C. The two-stage lookup also works for unregistered templates through `move_assignment(SET_blaze, 7)`. Invalid queries return NO_MOVE, zero or NULL as appropriate.

## Match controls

All 139 slots have a gameplay or presentation route. Use the D-pad to move or aim. Flick the analog stick for gestures and return it to center before the next gesture. Specials require 70 Momentum. Volt, Atlas, Relampago, Blaze and Thunder are selectable.

| Situation | Controls |
| --- | --- |
| Standing | Tap A for a quick tie or hold A for a strong tie. Approach from behind for rear control. Tap or hold B, use a direction with B, or press A+B. Distance selects short and long attacks. Hold Z and press B to duck and strike when a cover is unavailable. |
| In a tie | Use A or B with neutral, side, up or down. C-Left switches front and rear control. Flick the stick in a strong tie for a special. R releases. |
| Running | Hold C-Down while moving. Use A, B or A+B to attack. L evades. Run into the ropes and press B on the return. |
| Whip and rebound | Press C-Down in a tie. Aim straight at the ropes or diagonally at a corner. On the return use B, tap A or hold A. The original tie sets the rebound tier. Flick the stick for a strong rebound special. |
| Corner | Use B, direction+B, running B or running A+B. Grapple with A and follow with A or B. Strong front tie then A hangs the opponent upside down. Attack with B, direction+B or running B before they drop. A cornered defender can press R when the attacker approaches. |
| Defense | Time L during startup for a reversal, including rear, corner, apron and assist counters. Use R+B or R+stick against a punch. Time R to catch a kick, then A, B or stick. |
| Ground | C-Left cycles face up, face down and seated. Use B or running B. Use A near the head or legs, or from either side of a seated opponent. Flick the stick for a ground special. Cover a settled face-up opponent in the ring with Z or L. Press B in the gold window to kick out. |
| Submissions | A locking ground move in the ring holds both players. Damage builds every 20 ticks. At full target damage after at least one second the defender submits. Tap A or B six times or crawl to a rope to escape. The attacker can release with R. A hold expires after four seconds. |
| Ring movement | At a corner C-Up climbs or descends. C-Left at the ropes steps onto the apron when no ground turn is available. C-Up crosses between mat and apron or climbs from the floor. On the apron hold C-Down and press C-Up to drop to the floor. |
| Top rope and ropes | From the top use A or B. B adapts to standing, downed and outside opponents. Flick the stick for an in-ring special when ready. At the ropes use B, running A or running direction+A against an outside opponent. |
| Apron | Tap or hold A from the ring toward the apron. From the apron use direction with tap or hold A to grapple inward. Use the stick for the corresponding special, keeping the direction for an inward grapple. Neutral A dives, B kicks, and running A attacks outside. |
| Taunts | Flick up, sideways or down while standing, or use the stick while ducking, running at the ropes, in a corner, on the apron or on top. Available specials take priority. Use the stick during an entrance or after a win for a pose. |
| Partner assists | Hold C-Right and press A from front, rear, or on a rebound. Add a direction for a sandwich. B calls a strike, sends an opponent outside at the ropes, or sends them in from the apron. Assists use a temporary third wrestler and a seven-second cooldown. Singles rules remain in effect. |

The host tests exercise profile selection for all five playable models, damage at contact for attacks, and linked sequences for whips, inversions, ring movement and submissions. They do not measure animation quality, controller feel or console performance.

The clip roles, events, and states describe the source animation inventory. The compiler converts authored 24 Hz event frames to 60 Hz match ticks. It assigns provisional wear and knockdown by move type. The console streams recorded pairs from pairs.bin. Each pair uses one timeline and one stage origin. Actions without recorded tracks use procedural poses. For a new standard tie action, add its PAIR entry with the matching take before building. Native moves keep their authored definitions in moves.c. The original 70-point special threshold remains in effect.

When adding an action, give it compatible contexts, a clip role or pair, frame count, events, state transition, damage target and pose. Add a command constraint in tools/movesets.py for a specialized standing or running input. Wire new live contexts through match.c and add a controller-to-contact test. If extending the slot contract, append a permanent ID, update SLOTS and the count tests, and fill the new row in every profile in the same commit.

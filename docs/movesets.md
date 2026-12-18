# Grapple move lists

A successful A press opens the quick list. Keep that same press held for 22 ticks from the start of the reach to switch to the strong list. Release A before pressing it again to select an A move. The player who made the grab has four seconds to make a selection. A move already in progress plays to completion.

The D-pad changes the two names shown during a hold. The analog stick selects the third move shown in a strong hold when flicked from neutral. No meter is required.

| Position at contact | Quick slots | Strong slots | A and B choices |
| --- | --- | --- | --- |
| Front | 1–8 | 9–17 | Neutral, left or right, up, down |
| Behind the opponent | 18–21 | 22–26 | Neutral or any direction |
| Front at a corner | 76–77 | 78–80 | A or B |
| Behind at a corner | 81–82 | 83–85 | A or B |

The last slot in each strong group is the stick move. The 36 slots per wrestler include repeated assignments. For example, in a quick front hold, Up+B selects Hip Toss for Volt and Vertical Suplex for Atlas.

## Vertical suplex

Start face to face outside a corner. Hold **A** until the strong list appears, release it, then use the D-pad and the indicated button.

| Wrestler | Strong front hold | Quick front hold |
| --- | --- | --- |
| Blaze, Volt Mercer, Relámpago | Up + A | No vertical suplex |
| Atlas Cinder, Thunder | Up + B | Up + B |

The strong version starts with a body lock. The lead moves one hand to the hip and circles the other arm around the head. The receiver brings an arm over the lead’s shoulder before the lift. The quick version keeps its shorter entry.

## Source data

The [slot list](../moves/slots.csv), [action catalog](../moves/actions.csv) and [wrestler sheets](../moves/wrestlers/) preserve the original 139-slot inventory. Only the eight hold contexts in the table above are compiled as follow-ups. The other rows remain source data. All five wrestlers use the same standing buttons. Their walking, punch, reach and contact tracks are stored per wrestler.

To change a move, find the slot in the table and change its action in the wrestler's CSV. The generator reads the model-to-profile mapping in [roster.csv](../moves/roster.csv). It emits a direct lookup by model, hold context and command. Both the on-screen choices and input handling use that lookup.

The original native follow-ups are defined in [movesets.py](../tools/movesets.py). Other moves reference the [action catalog](../moves/actions.csv). A few corner moves share recorded throws or strikes. Corner Invert uses the trip animation and returns both players to standing. Cradle ends at the roll. Neither leads to a new match state.

To start an independent profile, run `python3 tools/movesets.py new blaze nova`. Register its model in the roster and supply the corresponding art and presentation before selecting it in the game.

## Timing a throw

Frames start at zero. Contact includes the named frame. For a recorded pair,
edit the event in actions.csv or its replacement in REFINED for a recut take.
CUSTOM supplies the key for procedurally authored clips. Run `make test` to
regenerate the tables. The generator checks the take against assets/pairs.inc
and converts 24 Hz keys to the nearest 60 Hz tick, rounding ties up. Native
follow-ups keep their recovery lengths and strike offsets. Both roles sample
the owner's age, even when rendering skips the impact. The simulation emits
the hit once on the contact tick. The strong suplex includes its separately
baked 60 Hz transfer. Rebuild that bank when changing its take.

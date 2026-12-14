"""Generate just the grapple follow-ups from the full wrestler sheets."""
import csv
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
FRONT = ("A", "SIDE_A", "UP_A", "DOWN_A", "B", "SIDE_B", "UP_B", "DOWN_B")
REAR = ("A", "DIR_A", "B", "DIR_B")
CORNER = ("A", "B")
BINDINGS = {
    "FRONT_QUICK": FRONT,
    "FRONT_STRONG": FRONT + ("SPECIAL",),
    "REAR_QUICK": REAR,
    "REAR_STRONG": REAR + ("SPECIAL",),
    "CORNER_FRONT_QUICK": CORNER,
    "CORNER_FRONT_STRONG": CORNER + ("SPECIAL",),
    "CORNER_REAR_QUICK": CORNER,
    "CORNER_REAR_STRONG": CORNER + ("SPECIAL",),
}
NATIVE = {
    "FRONT_QUICK": {"SNAPDOWN", "ARM_WRENCH", "LEG_SWEEP"},
    "FRONT_STRONG": {"BODY_SLAM", "SHOULDER_THROW", "LEG_DROP"},
}
SIGNATURES = {"CIRCUIT_BREAKER", "FURNACE_DROP", "LIGHTNING_JAB"}

# Contact and total frames for the recorded takes at 24 Hz.
REFINED = {"HighArc": (70, 117), "VerticalSuplex": (45, 92), "ThunderFall": (57, 83),
           "HipToss": (25, 48), "BackDrop": (37, 84), "BodyBlow": (11, 30),
           "Cradle": (23, 25)}  # end the roll before the cover
# The corner sheets have no separate recordings. Use a matching shared take.
CORNER_CLIPS = {
    "CornerShoulder": "BodyBlow", "CornerClub": "ShortForearm",
    "CornerInvert": "Trip", "CornerLift": "DrivingSlam",
    "CornerRearFlip": "BridgeThrow", "CornerBackDrop": "BackDrop",
    "CornerBackHit": None,
}


def identifier(s):
    if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", s):
        raise ValueError(f"invalid identifier {s!r}")
    return s


def read(path, key):
    result = {}
    with path.open(encoding="utf-8-sig", newline="") as source:
        for line, row in enumerate(csv.DictReader(source), 2):
            value = row[key]
            if not value or value in result or None in row or None in row.values():
                raise ValueError(f"{path}:{line}: malformed or duplicate {key} {value!r}")
            result[value] = row
    return result


def enum(prefix, values, typename):
    names = [prefix + value for value in values] + [prefix + "COUNT"]
    return "typedef enum { " + ", ".join(names) + " } " + typename + ";"


def definition(action, actions):
    clip = CORNER_CLIPS.get(action, action)
    take = actions[clip or action]
    if clip in REFINED:
        contact, frames = REFINED[clip]
    else:
        beat = re.search(r"(?:contact|land|kneel|escape) (\d+)", take["events"])
        if not beat:
            raise ValueError(f"missing impact for {action}")
        contact, frames = int(beat[1]), int(take["frames"])
    if not 0 < contact < frames:
        raise ValueError(f"invalid timing for {action}")
    end = take["states"].split(">")[-1].split("+")[-1].strip()
    landing = {"FaceDown": "FACE_DOWN", "Back": "ON_BACK", "Cradle": "ON_BACK",
               "Kneeling": "SEATED", "Seated": "SEATED"}.get(end, "UPRIGHT")
    label = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", action)
    pair = "PAIR_" + clip if clip else "PAIR_NONE"
    pose = "ANIM_RECORDED" if clip else "ANIM_" + take["pose"]
    timing = "{%d, %d}" % ((contact * 60 + 12) // 24, (frames * 60 + 12) // 24)
    return f'    [CAT_{action}] = {{"{label}", {pose}, {pair}, {timing}, {landing}}},'


def compile_tables(root):
    slots = read(root / "slots.csv", "id")
    bindings = {}
    for slot, row in slots.items():
        ctx, cmd = row["context"], row["command"]
        if ctx not in BINDINGS:
            continue
        if cmd not in BINDINGS[ctx] or (ctx, cmd) in bindings:
            raise ValueError(f"invalid grapple binding {ctx} {cmd}")
        bindings[ctx, cmd] = slot
    actions = read(root / "actions.csv", "action")
    roster = read(root / "roster.csv", "model")
    commands = sorted({cmd for group in BINDINGS.values() for cmd in group})
    header = ["#pragma once", enum("CTX_", BINDINGS, "MoveContext"),
              enum("CMD_", commands, "MoveCommand")]
    tables = [f'_Static_assert(ROSTER_COUNT == {len(roster)}, "Register every wrestler");',
              "static const MoveId sets[ROSTER_COUNT][CTX_COUNT][CMD_COUNT] = {"]
    catalog = {}
    for model, row in roster.items():
        name = identifier(row["profile"])
        entries = read(root / "wrestlers" / (name + ".csv"), "slot")
        tables.append(f"    [{identifier(model)}] = {{")
        for ctx, group in BINDINGS.items():
            tables.append(f"        [CTX_{ctx}] = {{")
            for cmd in group:
                slot = bindings[ctx, cmd]
                action = identifier(entries[slot]["action"])
                if action in actions and ctx in actions[action]["contexts"].split():
                    code = catalog.setdefault(action, "CAT_" + action)
                elif (action in NATIVE.get(ctx, ()) or
                      ((ctx, cmd) == ("FRONT_STRONG", "SPECIAL") and action in SIGNATURES)):
                    code = action
                else:
                    raise ValueError(f"{name} slot {slot}: incompatible {action} for {ctx}")
                tables.append(f"            [CMD_{cmd}] = {code},")
            tables.append("        },")
        tables.append("    },")
    tables.append("};")
    return {"move_types.h": header, "move_ids.inc": [f"    {x}," for x in catalog.values()],
            "move_sets.inc": tables, "move_defs.inc": [definition(a, actions) for a in catalog]}


if __name__ == "__main__":
    try:
        if len(sys.argv) == 4 and sys.argv[1] == "new":
            source, name = map(identifier, sys.argv[2:])
            directory = ROOT / "moves" / "wrestlers"
            data = (directory / (source + ".csv")).read_bytes()
            with (directory / (name + ".csv")).open("xb") as f:
                f.write(data)
            sys.exit(0)
        if len(sys.argv) != 2:
            sys.exit("usage: movesets.py BUILD_DIR | new SOURCE_PROFILE NEW_PROFILE")
        output = Path(sys.argv[1])
        output.mkdir(exist_ok=True, parents=True)
        for name, lines in compile_tables(ROOT / "moves").items():
            dest = output / name
            data = "\n".join(lines) + "\n"
            if not dest.exists() or dest.read_text() != data:
                dest.write_text(data)
    except (ValueError, KeyError, OSError) as e:
        sys.exit(f"Move generation failed: {e}")

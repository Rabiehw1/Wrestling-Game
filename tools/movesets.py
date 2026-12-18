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
REFINED = {"HighArc": (70, 100), "VerticalSuplex": (45, 92), "ThunderFall": (57, 83),
           "HipToss": (25, 48), "BackDrop": (37, 84), "BodyBlow": (11, 30),
           "Cradle": (23, 25)}  # end the roll before the cover
# The corner sheets have no separate recordings. Use a matching shared take.
CORNER_CLIPS = {
    "CornerShoulder": "BodyBlow", "CornerClub": "ShortForearm",
    "CornerInvert": "Trip", "CornerLift": "DrivingSlam",
    "CornerRearFlip": "BridgeThrow", "CornerBackDrop": "BackDrop",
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


CUSTOM = {'ArmWrench':(14,7),'CircuitBreaker':(20,10),'LightningJab':(19,9),'CornerBackHit':(22,11)}

# Native follow-ups retain their original recovery durations in simulation ticks.
# Offset the three custom strikes from nearest-tick playback to preserve gameplay.
FOLLOW_UPS = {
    "SNAPDOWN": ("Snapdown", "ScoopDrop", 102, "ON_BACK", 0),
    "ARM_WRENCH": ("Arm wrench", "ArmWrench", 32, "UPRIGHT", -2),
    "LEG_SWEEP": ("Leg sweep", "Trip", 78, "ON_BACK", 0),
    "BODY_SLAM": ("Body slam", "DrivingSlam", 108, "ON_BACK", 0),
    "SHOULDER_THROW": ("Shoulder throw", "HipToss", 121, "ON_BACK", 0),
    "LEG_DROP": ("Leg trip", "Sweep", 78, "ON_BACK", 0),
    "CIRCUIT_BREAKER": ("Circuit Breaker", "CircuitBreaker", 48, "UPRIGHT", 1),
    "FURNACE_DROP": ("Furnace Drop", "ScoopDrop", 102, "ON_BACK", 0),
    "LIGHTNING_JAB": ("Lightning Jab", "LightningJab", 44, "UPRIGHT", -1),
}


def definition(action, actions, lengths):
    native = FOLLOW_UPS.get(action)
    clip = native[1] if native else CORNER_CLIPS.get(action, action)
    if clip in CUSTOM:
        frames, contact = CUSTOM[clip]
    elif clip in REFINED:
        contact, frames = REFINED[clip]
    else:
        take = actions[clip]
        beat = re.search(r"(?:contact|land|kneel|escape) (\d+)", take["events"])
        if not beat:
            raise ValueError(f"missing impact for {action}")
        contact, frames = int(beat[1]), int(take["frames"])
    if not 0 < contact < frames or frames > lengths[clip]:
        raise ValueError(f"invalid timing for {action}")
    if native:
        label, _, duration, landing, offset = native
        code = action
    else:
        code = "CAT_" + action
        end = actions[clip]["states"].split(">")[-1].split("+")[-1].strip()
        landing = {"FaceDown": "FACE_DOWN", "Back": "ON_BACK", "Cradle": "ON_BACK",
                   "Kneeling": "SEATED", "Seated": "SEATED"}.get(end, "UPRIGHT")
        label = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", action)
        duration = (frames * 60 + 12) // 24
        offset = 0
    tick = (contact * 60 + 12) // 24 + offset
    if not 0 < tick < duration:
        raise ValueError(f"invalid contact tick for {action}")
    timing = "{%d, %d}" % (tick, duration)
    return f'    [{code}] = {{"{label}", ANIM_RECORDED, PAIR_{clip}, {timing}, {landing}, {contact}}},'


def compile_tables(root):
    pairs = (root.parent / "assets/pairs.inc").read_text()
    lengths = {name: int(n) for name, n in re.findall(r"^PAIR\((\w+),(\d+),", pairs, re.M)}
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
            "move_sets.inc": tables, "move_defs.inc": [definition(a, actions, lengths) for a in (*FOLLOW_UPS, *catalog)]}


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

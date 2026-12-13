"""Compile required move slots and per-wrestler loadouts. No Python on the console."""
import csv
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
SLOTS = 139
NATIVE = {
    "FRONT_QUICK": "SNAPDOWN ARM_WRENCH LEG_SWEEP",
    "FRONT_STRONG": "BODY_SLAM SHOULDER_THROW LEG_DROP",
    "STANDING_CLOSE": "VOLT_JAB ATLAS_ELBOW FLASH_JAB",
    "FINISH": "CIRCUIT_BREAKER FURNACE_DROP LIGHTNING_JAB",
}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def read(path, key):
    result = {}
    with path.open(encoding="utf-8-sig", newline="") as f:
        for line, row in enumerate(csv.DictReader(f), 2):
            value = row[key]
            require(value and value not in result and None not in row and None not in row.values(),
                    f"{path}:{line}: missing, malformed or duplicate {key} {value!r}")
            result[value] = row
    return result


def identifier(s):
    require(re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", s), f"invalid identifier {s!r}")
    return s


def load(root):
    slots = read(root / "slots.csv", "id")
    required = {str(i) for i in range(1, SLOTS+1)}
    require(slots.keys() == required, f"expected slots 1..{SLOTS}, difference {required ^ slots.keys()}")
    bindings = set()
    for i, row in slots.items():
        pair = identifier(row["context"]), identifier(row["command"])
        require(pair not in bindings, f"duplicate binding {pair}")
        bindings.add(pair)
        require(row["proposed"] in ("true", "false") and row["input"], f"invalid input at {i}")
    actions = read(root / "actions.csv", "action")
    allowed = {identifier(k): set(v["contexts"].split()) for k,v in actions.items()}
    for k, v in actions.items():
        require(v["roles"] and v["states"] and 0 < int(v["frames"]) < 65536,
                f"incomplete action {k}")
        require(allowed[k] and allowed[k] <= {a for a,b in bindings}, f"bad context for {k}")
    for ctx, names in NATIVE.items():
        for name in names.split():
            require(name not in allowed, f"reserved action {name}")
            allowed[name] = {ctx}
    # The same stance can include punches, locomotion and taunts.
    command_groups = {
        "Advance": {"MOVE"}, "EvadeRoll": {"L"},
        "Salute": {"STICK_UP", "STICK_SIDE", "STICK_DOWN", "STICK"},
        "Challenge": {"STICK_UP", "STICK_SIDE", "STICK_DOWN", "STICK"},
        "Beckon": {"STICK_UP", "STICK_SIDE", "STICK_DOWN"},
        "PowerUp": {"SPECIAL"},
    }
    roster = read(root / "roster.csv", "model")
    for model, style in roster.items():
        identifier(model)
        identifier(style["profile"])
        require(style["preferred"] in ("BODY","LEG","ARM") and
                0 <= int(style["strong_chance"]) <= 100, f"bad style {model}")
    profiles = {}
    for path in sorted((root / "wrestlers").glob("*.csv")):
        name = identifier(path.stem)
        entries = read(path, "slot")
        require(entries.keys() == required, f"{name}: missing or extra slots {required ^ entries.keys()}")
        profiles[name] = {}
        for i,row in entries.items():
            s, action = slots[i], row["action"]
            ctx = s["context"]
            require(action in allowed, f"{name} slot {i}: unknown action {action!r}")
            cmd = s["command"]
            if ctx == "STANDING" or ctx == "RUN":
                default = {"HOLD_B", "DIR_HOLD_B", "AB"} if ctx == "STANDING" else {"B","AB","DIR_B","DIR_AB"}
                require(cmd in command_groups.get(action, default), f"{name} slot {i}: incompatible command for {action}")
            if action in NATIVE["FINISH"].split():
                require((ctx,s["command"]) == ("FRONT_STRONG","SPECIAL"), f"{name}: misplaced finisher")
            else:
                require(ctx in allowed[action], f"{name} slot {i}: incompatible {action} for {ctx}")
                if ctx == "FRONT_STRONG" and s["command"] == "SPECIAL":
                    require(action in actions, f"{name}: expected a finisher")
            profiles[name][i] = action
        # A signature is earned with Momentum, so it may not also sit on a free button.
        special = [i for i in entries if (slots[i]["context"], slots[i]["command"]) == ("FRONT_STRONG", "SPECIAL")]
        for i in special:
            again = sorted(j for j, a in profiles[name].items() if a == profiles[name][i] and j != i)
            require(not again, f"{name}: signature {profiles[name][i]} also on slot {', '.join(map(str, again))}")
    for name in ["blaze","thunder"] + [v["profile"] for v in roster.values()]:
        require(name in profiles, f"missing profile {name}")
    return slots, actions, roster, profiles


def enum(prefix, values, typename):
    return "typedef enum {\n    " + ",\n    ".join(prefix+v for v in values) + ",\n    "+prefix+"COUNT\n} "+typename+";"


LIGHT_STRIKE = (12, 25)  # contact and recovery at 60 Hz


def compile_tables(root):
    slots, actions, roster, profiles = load(root)
    ordered = sorted(slots, key=int)
    pairs = {(s["context"],s["command"]):i for i,s in slots.items()}
    header = ["// Generated by tools/movesets.py", "#pragma once",
              f"enum {{ REQUIRED_SLOTS = {SLOTS} }};",
              enum("CTX_",sorted({x for x,y in pairs}),"MoveContext"),
              enum("CMD_",sorted({y for x,y in pairs}),"MoveCommand"),
              enum("SET_",profiles,"MoveSetId")]
    tables = ["// Slot zero is invalid.", "static const MoveBinding bindings[REQUIRED_SLOTS+1] = {"]
    for i in ordered:
        s = slots[i]
        tables.append("    [%s] = {CTX_%s, CMD_%s, %s}," % (i,s["context"],s["command"],s["proposed"]))
    tables += ["};", "static const MoveAssignment sets[SET_COUNT][REQUIRED_SLOTS+1] = {"]
    variants = {}
    finishers = {}
    for profile, assignments in profiles.items():
        tables.append(f"    [SET_{profile}] = {{")
        for i in ordered:
            action = assignments[i]
            s = slots[i]
            if action in actions:
                key = (action,s["context"],s["command"] in ("SPECIAL", "R_SPECIAL"))
                move = variants.setdefault(key, "CAT_" + action + "_" + s["context"] + ("_SPECIAL" if key[2] else ""))
            else:
                move = action
            if i == pairs["FRONT_STRONG", "SPECIAL"]:
                finishers[profile] = move
            tables.append(f'        [{i}] = {{"{action}", {move}}},')
        tables.append("    },")
    tables += ["};", f'_Static_assert(ROSTER_COUNT == {len(roster)}, "Register every model in moves/roster.csv");',
               "const WrestlerStyle wrestler_styles[ROSTER_COUNT] = {"]
    for model,row in roster.items():
        profile = row["profile"]
        tables.append(f'    [{model}] = {{.set = SET_{profile}, .finisher = {finishers[profile]}, .preferred_grapple = GRAPPLE_{row["preferred"]}, .strong_grapple_chance = {int(row["strong_chance"])} }},')
    tables.append("};")
    for index,model in enumerate(roster):
        tables.append(f'_Static_assert({model} == {index}, "Match roster.csv order to FighterModel");')
    defs = []
    for (action,ctx,special), code in variants.items():
        entry = actions[action]
        label = re.sub(r"(?<=[a-z])(?=[A-Z])"," ",action)
        # Prototype events are at 24 Hz. Aerial contact takes priority over landing.
        events = dict(re.findall(r"(\w+) (\d+)",entry["events"]))
        beat = next((events[k] for k in ("contact","land","lock","cover","return","send","hook","kneel","escape","pose","evade","foot") if k in events),None)
        impact = (int(beat)*60+12)//24 if beat else 0
        duration = (int(entry["frames"])*60+12)//24
        # Captured impact frames in the refined 24 Hz takes.
        refined = {"HighArc": (70,117), "VerticalSuplex": (45,92), "ThunderFall": (57,83),
                   "HipToss": (25,48), "BackDrop": (37,84), "BodyBlow": (11,30)}
        if action in refined and ctx in ("FRONT_QUICK","FRONT_STRONG","REAR_QUICK","REAR_STRONG"):
            hit, length = refined[action]
            impact, duration = (hit*60+12)//24, (length*60+12)//24
        # Light hand strikes share one timing for every wrestler, so no one wins exchanges on
        # animation length alone. The pose follows the move's timing, so the take plays to fit.
        if ctx == "STANDING_CLOSE" and "pose" not in events:
            impact, duration = LIGHT_STRIKE
        require(impact < duration, f"bad timing for {action}")
        strong = ctx.endswith("_STRONG")
        standing = ctx in ("STANDING","STANDING_CLOSE","STANDING_FAR")
        running = ctx in ("RUN","RUN_FRONT","RUN_REAR") and action != "EvadeRoll"
        tie = ctx in ("FRONT_QUICK","FRONT_STRONG","REAR_QUICK","REAR_STRONG")
        ground = ctx.startswith(("HEAD_", "LEGS_", "RUN_SEATED", "SEATED_")) or ctx in (
            "SUPINE", "PRONE", "RUN_SUPINE", "RUN_PRONE")
        pose = "pose" in events or "foot" in events or "evade" in events
        dive = ctx.startswith(("TOP", "ROPES_", "APRON_IN_", "REBOUND_SELF")) or action in (
            "ApronDiveHit", "ApronSky")
        if pose:
            pos = "POSE_MOVE"
        elif ctx.startswith("DEFEND_") or ctx in ("CAUGHT_KICK", "TEAM_DEFEND"):
            pos = "RETURN_MOVE"
        elif ctx.startswith("TEAM_"):
            pos = "ASSIST_MOVE"
        elif dive:
            pos = "DIVE_MOVE"
        elif ground:
            pos = "GROUND_MOVE"
        elif (tie and not (ctx == "FRONT_STRONG" and special)) or ctx.startswith(("CORNER_FRONT_", "CORNER_REAR_")):
            pos = "CLINCH_MOVE"
        elif standing or running or ctx == "DUCK" or (ctx == "FRONT_STRONG" and special):
            pos = "STANDING_MOVE"
        else:
            pos = "RING_MOVE"
        active = not pose
        require(not active or impact > 0, f"missing contact for {action}")
        outcome = entry["states"].split(">")[-1].split("+")[-1].strip()
        landing = "PRONE" if outcome == "FaceDown" else "SEATED" if outcome in ("Seated","Kneeling") else "SUPINE"
        flags = f".context = CTX_{ctx}, .landing = {landing}"
        if tie:
            flags += f", .pair = PAIR_{action}"
        if "lock" in events:
            flags += ", .submission = true"
        if "hook" in events:
            flags += ", .invert = true"
        if "Kick" in action or "Boot" in action:
            flags += ", .kick = true"
        target, anim = entry["target"], entry["pose"]
        require(target in ("HEAD","ARMS","LEGS","TORSO") and anim in ("SNAP","SWEEP","SLAM","ELBOW","JAB","ARM","COUNTER"),action)
        heavy = strong or running or ctx == "STANDING" or pos in ("ASSIST_MOVE", "DIVE_MOVE")
        wear = 38 if special else 24 if heavy else 14 if tie else 10
        down = 125 if special else 84 if heavy or 'land' in events else 0
        # The tier changes damage, but a rib punch still ends in a standing sell.
        if outcome == "Dazed" and tie:
            down = 0
        if ground:
            down = 60
        elif landing != "SUPINE":
            down = max(down, 110)
        if pose:
            down = 0
        if tie and down:
            down = max(down, duration-impact+64)
        stagger = 0 if down else max(16, duration-impact+6) if tie else 16
        cost = 70 if special else 0
        reach = 1.85 if pos in ("RING_MOVE","ASSIST_MOVE","DIVE_MOVE","RETURN_MOVE") else 1.62 if running else 1.43
        defs.append(f'    [{code}] = {{.name = "{label}", .animation = ANIM_{anim}, .position = {pos}, '
                    f'.tier = {"STRONG" if strong else "QUICK"}_GRAPPLE, .reach = {reach}f, .cost = {cost}, '
                    f'{flags}, .timing = {{{impact}, {duration}}}, '
                    f'.effect = {{{target}, {wear if active else 0}, {0 if special or not active else 14}, {stagger}, {down}}}}},')
    return {"move_types.h":header,"move_ids.inc":[f"    {x}," for x in variants.values()],
            "move_sets.inc":tables,"move_defs.inc":defs}


if __name__ == "__main__":
    try:
        if len(sys.argv) == 4 and sys.argv[1] == "new":
            source, name = map(identifier, sys.argv[2:])
            directory = ROOT / "moves" / "wrestlers"
            load(ROOT / "moves")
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
            data = "\n".join(lines)+"\n"
            if not dest.exists() or dest.read_text() != data:
                dest.write_text(data)
    except (ValueError,KeyError,OSError) as e:
        sys.exit(f"Move validation failed: {e}")

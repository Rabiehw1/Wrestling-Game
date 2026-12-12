"""Paint the original wrestlers' UV maps from the existing face art and costume colors."""

from math import cos, exp, pi, sin
from pathlib import Path

from PIL import Image

ASSETS = Path(__file__).resolve().parents[1] / "assets"
WIDTH, HEIGHT = 64, 32
SKIN = {"volt": (205, 141, 103), "atlas": (169, 110, 83)}
HAIR = {"volt": (34, 28, 28), "atlas": (39, 30, 27)}
TEAL = (24, 100, 113)
COPPER = (207, 82, 34)
CHARCOAL = (44, 42, 48)


def mix(a, b, fraction):
    fraction = min(1, max(0, fraction))
    return tuple(channel + (other - channel) * fraction for channel, other in zip(a, b))


def tone(color, amount):
    return tuple(min(255, max(0, round(channel * amount))) for channel in color)


def bell(value, center, width):
    return exp(-((value - center) / width) ** 2)


def canvas(name, paint):
    image = Image.new("RGB", (WIDTH, HEIGHT))
    image.putdata([
        paint(x / (WIDTH - 1), y / (HEIGHT - 1))
        for y in range(HEIGHT)
        for x in range(WIDTH)
    ])
    image.save(ASSETS / f"{name}.png")


def head(name):
    with Image.open(ASSETS / f"face-{name}.png") as source:
        face = source.convert("RGB")
    width, height = face.size

    def paint(u, v):
        angle = (u - 0.5) * 2 * pi
        front = abs(angle)
        # Blend from the existing face artwork into painted temples, scalp, and neck.
        face_x = 0.49 + angle / 2.25
        ix = round((width - 1) * min(1, max(0, face_x)))
        iy = round((height - 1) * v)
        face_color = face.getpixel((ix, iy))
        hairline = 0.08 + 0.13 * bell(front, 1.20, 0.65)
        if front > 1.56:
            hairline += 0.44 * (1 - exp(-(front - 1.56) * 3))
        if name == "volt":
            hairline += 0.016 * cos(angle * 5)
        side_color = SKIN[name]
        if name == "atlas" and front < 1.92 and 0.65 < v < 0.91:
            side_color = mix(side_color, (59, 40, 33), 0.65)
        side_color = mix(side_color, HAIR[name], (hairline - v) * 40 + 0.5)
        blend = 1 - min(1, max(0, (front - 0.79) / 0.4))
        color = mix(side_color, tone(face_color, 1.15), blend)
        if v < 0.075:
            color = mix(color, HAIR[name], min(1, (0.075 - v) * 22))
        return tone(color, 1.01 + 0.04 * sin(angle * 9 + v * 14) * (1 - blend))

    canvas(f"head-{name}", paint)


def torso(name, u, v):
    angle = (u - 0.5) * 2 * pi
    front = cos(angle) > 0
    lateral = abs(sin(angle))
    ribs = bell(lateral, 0.44, 0.32) * bell(v, 0.30, 0.093)
    pec_line = bell(lateral, 0.46, 0.30) * bell(v, 0.42, 0.041)
    abs_light = bell(lateral, 0.22, 0.11) * (0.5 + 0.5 * cos(v * 48)) * bell(v, 0.58, 0.20)
    back = bell(lateral, 0.53, 0.25) * bell(v, 0.30, 0.21)
    form = 1.02 + (0.11 * ribs - 0.094 * pec_line + 0.067 * abs_light if front else 0.08 * back)
    form -= 0.11 * bell(lateral, 0.98, 0.13)
    skin = tone(SKIN[name], form)
    grain = 0.014 * cos(u * 2 * pi * 45) * cos(v * 2 * pi * 24)

    if name == "volt":
        edge = 0.52 - 0.15 * lateral + (0 if front else -0.25)
        strap = bell(lateral, 0.69 - 0.29 * v, 0.145)
        cover = max((v - edge) * 31, (strap - 0.55) * 9)
        cloth = mix(TEAL, (19, 45, 58), bell(lateral, 0.89, 0.17) * 0.66)
        seam = max(bell(v, edge, 0.018), bell(strap, 0.56, 0.075))
        seam *= min(1, max(0, cover + 0.50))
        cloth = mix(cloth, (105, 207, 207), seam * 0.74)
    else:
        edge = 0.41 - 0.14 * lateral + (0 if front else -0.21)
        strap = bell(angle, 0.70 - v * 0.58, 0.31 + v * 0.12)
        cover = max((v - edge) * 30, (strap - 0.45) * 9)
        piping = max(bell(v, edge, 0.026), bell(strap, 0.45, 0.12))
        piping *= min(1, max(0, cover + 0.25))
        cloth = mix(CHARCOAL, COPPER, piping * 0.87)
        slash = bell(sin(angle) - (0.16 + (v - 0.54) * 1.66), 0, 0.17)
        if front and v > 0.52:
            cloth = mix(cloth, COPPER, slash * min(1, max(0, (v - 0.52) * 19)))

    return tone(mix(skin, cloth, cover + 0.55), 1 + grain)


def trunks(name, u, v):
    angle = (u - 0.5) * 2 * pi
    lateral = abs(sin(angle))
    base = TEAL if name == "volt" else CHARCOAL
    piping = (92, 193, 197) if name == "volt" else COPPER
    stripe = bell(lateral, 0.93 - 0.40 * v, 0.078)
    hem = bell(v, 0.86, 0.041)
    color = mix(base, piping, max(stripe, hem * 0.52) * 0.86)
    return tone(color, 0.92 + 0.19 * bell(lateral, 0.48, 0.30) + 0.022 * cos(v * 74))


def boots(name, u, v):
    angle = (u - 0.5) * 2 * pi
    highlight = (123, 174, 180) if name == "volt" else (169, 77, 42)
    base = (31, 44, 52) if name == "volt" else (34, 33, 40)
    lateral = abs(sin(angle))
    color = mix(base, highlight, bell(lateral, 0.93, 0.12) * 0.52)
    if cos(angle) > 0:
        lace = bell(lateral, 0, 0.25) * bell(v, 0.55, 0.29)
        ties = abs(cos(v * 27))
        color = mix(color, highlight, lace * ties ** 4 * 0.62)
    lip = max(bell(v, 0.08, 0.033), bell(v, 0.93, 0.03) * 0.70)
    return tone(mix(color, highlight, lip * 0.48), 1.05 + 0.09 * cos(angle))


def official(u, v):
    if v < 0.12:
        return tone((187, 133, 101), 1.0 - v * 0.9)
    if v > 0.80:
        return (43, 43, 49)
    stripes = cos(u * 2 * pi * 9)
    fabric = mix((48, 47, 52), (220, 217, 202), stripes * 3 + 0.5)
    return tone(fabric, 1.04 + 0.06 * cos(v * 22))


canvas("referee-shirt", official)


for wrestler in ("volt", "atlas"):
    head(wrestler)
    canvas(f"gear-{wrestler}", lambda u, v: torso(wrestler, u, v))
    canvas(f"trunks-{wrestler}", lambda u, v: trunks(wrestler, u, v))
    canvas(f"boots-{wrestler}", lambda u, v: boots(wrestler, u, v))

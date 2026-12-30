#!/usr/bin/env python3
"""Builds the static site: draws the landscape and the creature, and fills the templates.

Usage: python3 design/build.py   (writes site/*.html and design/out/screens.html)
"""
import math
import pathlib
import random
import re

HERE = pathlib.Path(__file__).parent
SITE = HERE.parent / "site"
W, H = 1600, 760


def ridge(base, amp, seed, rough):
    """Smooth mountain profile as a list of points."""
    rnd = random.Random(seed)
    waves = [(rnd.uniform(.6, 1.6) * k, rnd.uniform(0, 6.28), 1 / k ** rough) for k in (1, 2, 3, 5, 8, 13)]
    top = sum(a for _, _, a in waves)
    pts = []
    for i in range(101):
        x = -80 + i * (W + 160) / 100
        y = sum(a * math.sin(f * x / W * 6.28 + p) for f, p, a in waves) / top
        pts.append((x, base - amp * y))
    return pts


def path(pts):
    d = f"M{pts[0][0]:.0f} {H + 40}L" + " ".join(f"{x:.0f} {y:.1f}" for x, y in pts)
    return d + f"L{pts[-1][0]:.0f} {H + 40}Z"


def height(pts, x):
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        if x0 <= x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return pts[-1][1]


def firs(pts, seed, count, size):
    """Flat conifers standing on a ridge."""
    rnd = random.Random(seed)
    d = ""
    for _ in range(count):
        x = rnd.uniform(0, W)
        s = size * rnd.uniform(.6, 1.25)
        y = height(pts, x) + 4
        d += f"M{x - s * .26:.1f} {y:.1f}L{x:.1f} {y - s:.1f}L{x + s * .26:.1f} {y:.1f}Z"
    return d


RIDGES = [
    ridge(250, 120, 11, 1.0), ridge(340, 105, 23, 1.0), ridge(440, 90, 5, 1.1),
    ridge(545, 70, 42, 1.2), ridge(655, 40, 8, 1.4),
]
STAND_X = 1130
STAND_Y = height(RIDGES[4], STAND_X)


WORDS = [(1290, 520, 48), (1318, 430, 40), (1262, 345, 32), (1080, 268, 26)]


def landscape(prefix, echo=True):
    """Five ridges. With echo, the creature stands on the front one and each ridge clips its
    own copy of the rings, so a call reaches the far ones later."""
    out = [f'<svg class="land" viewBox="0 0 {W} {H}" preserveAspectRatio="xMidYMax slice" aria-hidden="true">']
    if echo:
        out.append("<defs>" + "".join(
            f'<clipPath id="{prefix}c{i}"><path d="{path(r)}"/></clipPath>' for i, r in enumerate(RIDGES)) + "</defs>")
    for i, r in enumerate(RIDGES):
        trees = firs(r, 90 + i, (0, 26, 34, 30, 0)[i], (0, 20, 32, 50, 0)[i])
        out.append(f'<g class="ridge r{i}"><path d="{path(r)}"/>')
        if trees:
            out.append(f'<path d="{trees}"/>')
        out.append("</g>")
        if echo:
            rings = "".join(
                f'<circle class="ring k{k}" cx="{STAND_X}" cy="{STAND_Y - 120:.0f}" r="700"/>' for k in range(3))
            out.append(f'<g class="echo e{i}" clip-path="url(#{prefix}c{i})">{rings}</g>')
        if i == 3 and echo:
            w, h = 190, 196
            out.append(f'<svg class="hero-oihar" x="{STAND_X - w / 2 - 22:.0f}" y="{STAND_Y - h + 10:.0f}" width="{w}" height="{h}" viewBox="0 0 200 206" overflow="visible"><g class="sway">{FORMS["frond"]}</g></svg>')
    if echo:
        for k, (x, y, size) in enumerate(WORDS):
            out.append(f'<text class="word w{k}" x="{x}" y="{y}" font-size="{size}">Hello</text>')
    out.append("</svg>")
    return "".join(out)


def frond(turns=1.75, lean=.12):
    """A fern fiddlehead: a tapered stem that curls into a spiral around an eye."""
    cx, cy, r0, r1 = 100, 78, 15, 58
    line = []
    n = 90
    for i in range(n + 1):
        t = i / n
        a = math.pi * 2 * turns * (t - 1)
        r = r0 + (r1 - r0) * t
        line.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    x, y = line[-1]
    for i in range(1, 31):
        t = i / 30
        line.append((x - lean * 200 * t * t * (3 - 2 * t), y + (206 - cy) * t))
    left, right, leaves = [], [], []
    total = len(line) - 1
    for i, (px, py) in enumerate(line):
        ax, ay = line[max(i - 1, 0)]
        bx, by = line[min(i + 1, total)]
        length = math.hypot(bx - ax, by - ay) or 1
        nx, ny = -(by - ay) / length, (bx - ax) / length
        w = 3.2 + 7.4 * (i / total) ** .8
        left.append((px + nx * w, py + ny * w))
        right.append((px - nx * w, py - ny * w))
        if i > 46 and i % 7 == 0 and i < total - 8:
            leaves.append((px - nx * w * .6, py - ny * w * .6, math.degrees(math.atan2(-ny, -nx)), 13 + 9 * i / total))
    body = "M" + "L".join(f"{a:.1f} {b:.1f}" for a, b in left + right[::-1]) + "Z"
    lv = "".join(
        f'<path class="leaflet" transform="translate({x:.1f} {y:.1f}) rotate({a:.0f})" d="M0 -3.5C{s * .5:.1f} -{s * .42:.1f} {s:.1f} -{s * .2:.1f} {s * 1.15:.1f} 0C{s:.1f} {s * .2:.1f} {s * .5:.1f} {s * .42:.1f} 0 3.5Z"/>'
        for x, y, a, s in leaves)
    return f'{lv}<path class="stem" d="{body}"/>' + eye(cy, 17)


def eye(y, r=19):
    return (f'<g class="eye"><circle class="white" cx="100" cy="{y}" r="{r}"/>'
            f'<circle class="pupil" cx="100" cy="{y}" r="{r / 2}"/>'
            f'<circle class="glint" cx="103.5" cy="{y - 3.5}" r="3"/></g>')


FORMS = {
    "frond": frond(),
    "seed": '<path class="leaflet" d="M100 66C96 34 70 20 46 24C52 50 74 66 100 66Z"/><path class="leaflet" d="M100 66C102 40 122 26 146 28C142 52 124 66 100 66Z"/>'
            '<path class="stem" d="M100 62C146 74 162 116 152 154C144 186 122 204 100 204C78 204 56 186 48 154C38 116 54 74 100 62Z"/>' + eye(132),
    "leaf": '<path class="stem" d="M100 10C164 54 178 124 132 166C122 175 111 180 104 181L104 206L96 206L96 181C89 180 78 175 68 166C22 124 36 54 100 10Z"/>'
            '<path class="vein" d="M100 36L100 76M100 138L100 182M100 154L66 134M100 154L134 134M100 170L76 158M100 170L124 158"/>' + eye(104),
    "stone": '<path class="leaflet" d="M60 116C58 92 66 80 78 74C86 86 88 100 82 116ZM112 112C108 86 118 70 132 64C142 80 142 98 134 114Z"/>'
             '<path class="stem" d="M22 176C22 134 58 106 102 106C146 106 180 136 180 176C180 198 164 206 100 206C38 206 22 198 22 176Z"/>' + eye(156),
}


def creature(form="frond", cls=""):
    return f'<svg class="oihar {cls}" viewBox="0 0 200 206" aria-hidden="true">{FORMS[form]}</svg>'


def icon(name):
    return (HERE / "icons" / f"{name}.svg").read_text().strip().replace("<svg ", '<svg class="i" aria-hidden="true" ', 1)


def fill(text):
    text = text.replace("{{LAND}}", landscape("h"))
    text = text.replace("{{WALL}}", landscape("w", False)).replace("{{LAND_END}}", landscape("e", False))
    text = re.sub(r"\{\{OIHAR (\w+) ?([\w -]*)\}\}", lambda m: creature(m[1], m[2]), text)
    text = re.sub(r"\{\{ICON ([\w-]+)\}\}", lambda m: icon(m[1]), text)
    left = re.findall(r"\{\{.*?\}\}", text)
    assert not left, left[:3]
    return text


def images():
    """Converts the captures made by shoot.mjs, when present, to WebP for the site."""
    try:
        from PIL import Image
    except ImportError:
        return
    out = SITE / "assets" / "screens"
    out.mkdir(parents=True, exist_ok=True)
    for png in (HERE / "out").glob("*.png"):
        if png.stem == "og":
            Image.open(png).convert("RGB").resize((1200, 630), Image.LANCZOS).save(SITE / "assets" / "og.png", optimize=True)
            continue
        width = 1080 if png.stem.endswith("-phone") else 1920
        im = Image.open(png).convert("RGB")
        im.resize((width, round(im.height * width / im.width)), Image.LANCZOS).save(out / f"{png.stem}.webp", quality=84, method=6)


if __name__ == "__main__":
    (HERE / "out").mkdir(exist_ok=True)
    for page in ("index", "404", "privacy"):
        (SITE / f"{page}.html").write_text(fill((HERE / f"{page}.html").read_text()))
    (HERE / "out" / "screens.html").write_text(fill((HERE / "screens.html").read_text()))
    images()
    css = "<style>.stem,.leaflet{fill:#2f7d4a}.white{fill:#f6f9f2}.pupil{fill:#14231b}.glint{fill:#fff}</style>"
    (SITE / "assets" / "favicon.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 200 206">{css}{FORMS["frond"]}</svg>')

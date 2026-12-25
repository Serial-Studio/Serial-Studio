#!/usr/bin/env python3
"""
Relationship check for a Serial Studio theme (see SKILL.md beside this file).

A theme is a lightness ladder with equality classes, not a list of colours. This script learns
both from the bundled themes of the same polarity (dark or light) and scores one theme against
them. Read-only unless `recolor` is given an --out path.

  theme-patterns.py check <theme>                    score a theme against its peers
  theme-patterns.py ladder <theme>                   print a theme's ladder, darkest first
  theme-patterns.py recolor <donor> --hue H --chroma C [--ink-chroma C2] [--map OLD=NEW ...]
                                                     the donor's ladder in another hue
"""

import argparse
import itertools
import json
import math
import re
import statistics
import sys
from pathlib import Path

THEMES = Path(__file__).resolve().parents[3] / "app" / "rcc" / "themes"
HEX = re.compile(r"#[0-9A-Fa-f]{8}\b|#[0-9A-Fa-f]{6}\b")
NEUTRAL_CHROMA = 16.0

SURFACES = (
    "window base alternate_base button widget_window widget_base dashboard_background "
    "pane_background toolbar_top toolbar_bottom window_toolbar_background groupbox_background "
    "console_base tooltip_base table_cell_bg"
).split()
ACCENTS = (
    "accent highlight widget_highlight switch_highlight link taskbar_highlight "
    "start_menu_highlight snap_indicator_border"
).split()
STEPS = (
    ("window", "base"),
    ("window", "dashboard_background"),
    ("widget_window", "widget_base"),
    ("window_toolbar_background", "widget_window"),
    ("window_caption_active_top", "window_caption_inactive_top"),
    ("toolbar_top", "toolbar_bottom"),
    ("button", "window"),
    ("mid", "light"),
    ("groupbox_background", "window"),
    ("widget_border", "widget_window"),
    ("pane_caption_bg_bottom", "pane_caption_bg_top"),
    ("table_bg_header_top", "table_cell_bg"),
    ("base", "console_base"),
    ("text", "toolbar_text"),
    ("window_caption_active_text", "text"),
    ("toolbar_text", "link"),
    ("placeholder_text", "base"),
)


def lch(color: str) -> tuple[float, float, float]:
    digits = color.lstrip("#")[-6:]
    rgb = [int(digits[i : i + 2], 16) / 255 for i in (0, 2, 4)]
    r, g, b = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb]
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = 0.2126729 * r + 0.7151522 * g + 0.072175 * b
    z = (0.0193339 * r + 0.119192 * g + 0.9503041 * b) / 1.08883
    f = lambda t: t ** (1 / 3) if t > 0.008856 else 7.787 * t + 16 / 116
    a, bb = 500 * (f(x) - f(y)), 200 * (f(y) - f(z))
    return 116 * f(y) - 16, math.hypot(a, bb), math.degrees(math.atan2(bb, a)) % 360


def to_hex(light: float, chroma: float, hue: float) -> str:
    """Nearest in-gamut sRGB colour: chroma gives way, lightness never does."""
    inv = lambda t: t**3 if t**3 > 0.008856 else (t - 16 / 116) / 7.787
    enc = lambda c: 12.92 * c if c <= 0.0031308 else 1.055 * max(c, 0) ** (1 / 2.4) - 0.055
    for step in range(400):
        c = max(chroma - 0.25 * step, 0)
        a, b = c * math.cos(math.radians(hue)), c * math.sin(math.radians(hue))
        fy = (light + 16) / 116
        x, y, z = inv(fy + a / 500) * 0.95047, inv(fy), inv(fy - b / 200) * 1.08883
        rgb = (
            3.2404542 * x - 1.5371385 * y - 0.4985314 * z,
            -0.969266 * x + 1.8760108 * y + 0.041556 * z,
            0.0556434 * x - 0.2040259 * y + 1.0572252 * z,
        )
        if all(-0.0005 <= v <= 1.0005 for v in rgb) or c == 0:
            break

    return "#%02X%02X%02X" % tuple(min(255, max(0, round(255 * enc(v)))) for v in rgb)


def load(name: str) -> dict:
    return json.loads((THEMES / f"{name}.json").read_text(encoding="utf-8"))


def scalars(name: str) -> dict:
    colors = load(name)["colors"]
    return {k: v for k, v in colors.items() if isinstance(v, str) and v.startswith("#")}


def is_dark(name: str) -> bool:
    return lch(scalars(name)["window"])[0] < 50


def peers_of(name: str) -> list[str]:
    names = sorted(p.stem for p in THEMES.glob("*.json") if p.stem != name)
    return [n for n in names if is_dark(n) == is_dark(name)]


def check(name: str) -> int:
    peers = peers_of(name)
    table = {n: scalars(n) for n in peers + [name]}
    keys = sorted(set.intersection(*[set(t) for t in table.values()]))
    light = {n: {k: lch(table[n][k])[0] for k in keys} for n in table}
    chroma = {n: {k: lch(table[n][k])[1] for k in keys} for n in table}
    same = lambda n, a, b: table[n][a].upper() == table[n][b].upper()
    broken = 0

    print(f"{name} against {', '.join(peers)}\n\n1. Equalities every peer keeps")
    for a, b in itertools.combinations(keys, 2):
        if all(same(n, a, b) for n in peers) and not same(name, a, b):
            broken += 1
            print(f"  {a} == {b}: {table[name][a]} vs {table[name][b]}")

    print("\n2. Lightness order every peer keeps (by 3 L* or more)")
    for a, b in itertools.permutations(keys, 2):
        deltas = [light[n][a] - light[n][b] for n in peers]
        mine = light[name][a] - light[name][b]
        if min(deltas) >= 3 and mine < 1:
            broken += 1
            print(f"  {a} > {b}: peers {[round(d) for d in deltas]}, here {mine:+.1f}")

    print("\n3. Step size, L* (OUT: outside the peers' range by more than half its width)")
    for a, b in STEPS:
        deltas = [light[n][a] - light[n][b] for n in peers]
        mine = light[name][a] - light[name][b]
        pad = max(2.0, (max(deltas) - min(deltas)) / 2)
        flag = "" if min(deltas) - pad <= mine <= max(deltas) + pad else "OUT"
        peer_text = " ".join(f"{d:6.1f}" for d in deltas)
        print(f"  {a + ' - ' + b:56s} {peer_text} | {mine:6.1f} {flag}")

    print("\n4. Chrome against signal (mean chroma; hue of window and highlight)")
    for n in peers + [name]:
        surface = statistics.mean(chroma[n][k] for k in SURFACES)
        accent = statistics.mean(chroma[n][k] for k in ACCENTS)
        hues = lch(table[n]["window"])[2], lch(table[n]["highlight"])[2]
        ratio = accent / max(surface, 0.1)
        print(f"  {n:16s} surface {surface:5.1f} accent {accent:5.1f} ratio {ratio:6.1f}", end="")
        print(f"  hues {hues[0]:3.0f}/{hues[1]:3.0f}")

    print("\n5. Series colours over the plot background, and device captions")
    for n in peers + [name]:
        colors = load(n)["colors"]
        series = [lch(c) for c in colors["widget_colors"]]
        tops = [lch(d["top"]) for d in colors["device_colors"]]
        drop = statistics.mean(
            lch(d["top"])[0] - lch(d["bottom"])[0] for d in colors["device_colors"]
        )
        gap = min(abs(s[0] - lch(colors["widget_base"])[0]) for s in series)
        print(
            f"  {n:16s} series L {min(s[0] for s in series):3.0f}..{max(s[0] for s in series):3.0f}"
            f" C {statistics.mean(s[1] for s in series):3.0f} nearest to plot {gap:3.0f}"
            f" | device top L {statistics.mean(t[0] for t in tops):5.1f}"
            f" sd {statistics.pstdev(t[0] for t in tops):3.1f} drop {drop:4.1f}"
            f" C {statistics.mean(t[1] for t in tops):4.1f}"
        )

    print(f"\n{broken} broken relationship(s)")
    return 1 if broken else 0


def ladder(name: str) -> int:
    groups: dict[str, list[str]] = {}
    for key, value in scalars(name).items():
        groups.setdefault(value.upper()[-6:], []).append(key)

    for value in sorted(groups, key=lambda v: lch(v)[0]):
        light, chroma, hue = lch(value)
        kind = "neutral" if chroma < NEUTRAL_CHROMA else f"signal hue {hue:3.0f}"
        print(f"#{value}  L {light:5.1f}  C {chroma:5.1f}  {kind:15s} {', '.join(groups[value])}")

    return 0


def recolor(donor: str, hue: float, chroma: float, ink: float | None, mapping: list[str],
            out: str | None) -> int:
    """
    Donor text with every neutral moved to one hue at its own lightness; signals by --map.
    Neutrals on the window's side of L* 60 take --chroma, the opposite side (lettering, and a
    light theme's dark strips) takes --ink-chroma.
    """
    signals = dict(pair.upper().split("=") for pair in mapping)
    dark = is_dark(donor)
    ink = 0.4 * chroma if ink is None else ink
    unmapped = set()

    def swap(match: re.Match) -> str:
        raw = match.group(0).upper()
        alpha, value = (raw[1:3], "#" + raw[3:]) if len(raw) == 9 else ("", raw)
        light, tone, _ = lch(value)
        if value in signals:
            return "#" + alpha + signals[value][1:]

        if tone >= NEUTRAL_CHROMA:
            unmapped.add(value)
            return raw

        tone = ink if (light > 60) == dark else chroma
        return "#" + alpha + to_hex(light, 0 if light > 99.5 else tone, hue)[1:]

    text = HEX.sub(swap, (THEMES / f"{donor}.json").read_text(encoding="utf-8"))
    for value in sorted(unmapped):
        print(f"signal colour kept from {donor}, name its replacement: {value}", file=sys.stderr)

    if out is None:
        print(text)
        return 0

    Path(out).write_text(text, encoding="utf-8", newline="\n")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.strip().splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("check").add_argument("theme")
    sub.add_parser("ladder").add_argument("theme")
    tint = sub.add_parser("recolor")
    tint.add_argument("donor")
    tint.add_argument("--hue", type=float, required=True)
    tint.add_argument("--chroma", type=float, required=True)
    tint.add_argument("--ink-chroma", type=float)
    tint.add_argument("--map", action="append", default=[], metavar="OLD=NEW")
    tint.add_argument("--out")
    args = parser.parse_args()
    if args.command == "check":
        return check(args.theme)

    if args.command == "ladder":
        return ladder(args.theme)

    return recolor(args.donor, args.hue, args.chroma, args.ink_chroma, args.map, args.out)


if __name__ == "__main__":
    sys.exit(main())

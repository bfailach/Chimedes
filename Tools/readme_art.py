#!/usr/bin/env python3
"""Draws the README's feature grid and roadmap graph as SVG, in the Starlight
style of the app, in a dark and a light version.

Text is turned into paths with the app's own fonts (Sora and DM Mono), so the
images look the same on every machine and GitHub needs no web fonts.

    python3 Tools/readme_art.py          # writes docs/images/*.svg

Requires fontTools (pip install fonttools).
"""

import colorsys
import math
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "images"


# --- Text as paths -------------------------------------------------------------

class Face:
    def __init__(self, path):
        self.font = TTFont(path)
        self.glyphs = self.font.getGlyphSet()
        self.cmap = self.font.getBestCmap()
        self.upm = self.font["head"].unitsPerEm
        self.hmtx = self.font["hmtx"]

    def width(self, text, size, tracking=0.0):
        total = 0
        for ch in text:
            name = self.cmap.get(ord(ch), ".notdef")
            total += self.hmtx[name][0]
        return total * size / self.upm + tracking * max(0, len(text) - 1)

    def path(self, text, x, y, size, anchor="start", tracking=0.0):
        w = self.width(text, size, tracking)
        if anchor == "middle":
            x -= w / 2
        elif anchor == "end":
            x -= w
        scale = size / self.upm
        pen = SVGPathPen(self.glyphs, ntos=lambda v: f"{v:.1f}".rstrip("0").rstrip("."))
        cursor = x
        for ch in text:
            name = self.cmap.get(ord(ch), ".notdef")
            tpen = TransformPen(pen, (scale, 0, 0, -scale, cursor, y))
            self.glyphs[name].draw(tpen)
            cursor += self.hmtx[name][0] * scale + tracking
        return pen.getCommands()


SANS = Face(ROOT / "Resources" / "Fonts" / "Sora.ttf")
MONO = Face(ROOT / "Resources" / "Fonts" / "DMMono.ttf")


def text(s, x, y, size, fill, face=SANS, anchor="start", tracking=0.0, halo=None):
    d = face.path(s, x, y, size, anchor, tracking)
    if halo:
        return (f'<path d="{d}" fill="{fill}" stroke="{halo}" stroke-width="5" '
                f'stroke-linejoin="round" paint-order="stroke"/>')
    return f'<path d="{d}" fill="{fill}"/>'


# --- Palettes (see Source/ui/Theme.h) -----------------------------------------

THEMES = {
    "dark": dict(
        bg="#161618", card="#1c1c1f", cardOutline="#2a2a2f", iconBox="#242428", grid="#212125",
        text="#EDECEF", secondary="#8A8A93", faint="#55555D", star="#A9A9B2", edge="#3A3A42",
        accent="#F4F6FA", start="#7FD8A4", end="#B7A6FF", lightness=0.62, dust="#F4F6FA",
    ),
    "light": dict(
        bg="#F4F6FA", card="#FFFFFF", cardOutline="#E1E3EA", iconBox="#F1F2F6", grid="#E6E8EE",
        text="#161618", secondary="#5E5E66", faint="#9A9AA3", star="#8A8A93", edge="#C9CBD3",
        accent="#161618", start="#2E9E63", end="#6B54E0", lightness=0.47, dust="#161618",
    ),
}


def pitch(pc, t, brightness=1.0):
    """Hue of a pitch class, as pitchColour in Theme.h."""
    lightness = t["lightness"] * brightness
    if t is THEMES["light"] and 1 <= pc % 12 <= 4:
        lightness *= 0.85   # yellows and greens need more depth on white
    r, g, b = colorsys.hls_to_rgb((pc % 12) / 12.0, lightness, 0.95)
    return "#{:02X}{:02X}{:02X}".format(round(r * 255), round(g * 255), round(b * 255))


# --- Icons: stroke drawings in an 18 x 18 box, as in Source/ui/IconButton.h -----

def star_path(cx, cy, r):
    # The four-pointed star of the logo.
    k = r * 0.099
    return (f"M{cx} {cy - r}Q{cx + k} {cy - k} {cx + r} {cy}Q{cx + k} {cy + k} {cx} {cy + r}"
            f"Q{cx - k} {cy + k} {cx - r} {cy}Q{cx - k} {cy - k} {cx} {cy - r}Z")


def icon(name, colour, box_fill):
    s = f'stroke="{colour}" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"'
    dot = lambda x, y, r=2.1: f'<circle cx="{x}" cy="{y}" r="{r}" fill="{box_fill}" {s}/>'
    pip = lambda x, y: f'<circle cx="{x}" cy="{y}" r="1.4" fill="{colour}"/>'
    if name == "graph":
        return (f'<path d="M4 13L9 4.5L14.5 11.5M4 13L14.5 11.5" {s}/>'
                + dot(4, 13) + dot(9, 4.5) + f'<circle cx="14.5" cy="11.5" r="2.4" fill="{colour}"/>')
    if name == "tree":
        return (f'<path d="M9 3.5L4.5 9.5M9 3.5L13.5 9.5M4.5 9.5L2.5 15M4.5 9.5L7 15M13.5 9.5L13.5 15" {s}/>'
                + dot(9, 3.5) + dot(4.5, 9.5, 1.8) + dot(13.5, 9.5, 1.8)
                + "".join(pip(x, 15) for x in (2.5, 7, 13.5)))
    if name == "keys":
        return (f'<rect x="2" y="3" width="14" height="12" rx="1.6" {s}/>'
                f'<path d="M6.7 10.5V15M11.3 10.5V15" {s}/>'
                f'<rect x="5.4" y="3" width="2.6" height="7.5" rx="0.6" fill="{colour}"/>'
                f'<rect x="10" y="3" width="2.6" height="7.5" rx="0.6" fill="{colour}"/>')
    if name == "bell":
        return (f'<path d="M4.5 13C4.5 7 6 3.5 9 3.5S13.5 7 13.5 13ZM2.5 13H15.5M9 1.8V3.5" {s}/>'
                f'<circle cx="9" cy="15.4" r="1.5" fill="{colour}"/>')
    if name == "wave":
        heights = [2, 5, 9, 6, 12, 7, 4, 8, 3]
        d = "".join(f"M{2 + i * 1.75:.2f} {9 - h / 2:.2f}V{9 + h / 2:.2f}" for i, h in enumerate(heights))
        return f'<path d="{d}" {s}/>'
    if name == "tracks":
        out = f'<path d="M2 4H16M2 9H16M2 14H16" {s} stroke-opacity="0.45"/>'
        for y, n in ((4, 3), (9, 4), (14, 5)):
            out += "".join(pip(2 + i * 14 / (n - 1), y) for i in range(n))
        return out
    if name == "dice":
        return (f'<rect x="1.5" y="1.5" width="15" height="15" rx="3.5" {s}/>'
                + "".join(pip(x, y) for x, y in ((5.7, 5.7), (12.3, 5.7), (9, 9), (5.7, 12.3), (12.3, 12.3))))
    if name == "file":
        return (f'<path d="M4 1.5H11L15 5.5V16.5H4ZM11 1.5V5.5H15" {s}/>'
                f'<path d="M8 8.2C7 8.2 7 9 7 10S6.6 11 6.2 11C6.6 11 7 11.2 7 12S7 13.8 8 13.8'
                f'M11 8.2C12 8.2 12 9 12 10S12.4 11 12.8 11C12.4 11 12 11.2 12 12S12 13.8 11 13.8" {s.replace('stroke-width="1.6"', 'stroke-width="1.3"')}/>')
    if name == "export":
        return f'<path d="M2 10.5V16H16V10.5M9 12V2M5 6L9 2L13 6" {s}/>'
    if name == "star":
        return (f'<path d="{star_path(8, 10, 7.5)}" fill="{colour}"/>'
                f'<circle cx="14.6" cy="3.6" r="2.1" fill="{colour}"/><path d="M10 7.8L13.2 5" {s}/>')
    raise KeyError(name)


# --- Feature grid ---------------------------------------------------------------

FEATURES = [
    ("graph",  0, "Graph editor",      ["Double-click a note, drag", "an edge, undo anything."],           "NODES · EDGES"),
    ("tree",   2, "Two ways to play",  ["Along a timeline, or as a", "tree walked by an algorithm."],      "BFS · DFS · DIJKSTRA · PRIM"),
    ("keys",   4, "Notes and chords",  ["From the on-screen piano or", "straight from your keyboard."],     "A W S E D F"),
    ("bell",   5, "22 instruments",    ["Keys, mallets, strings, winds,", "synths and basses."],           "SYNTHESIZED"),
    ("wave",   7, "Your own samples",  ["Load a sound and play it", "at any pitch."],                       "WAV · AIFF · FLAC · OGG"),
    ("tracks", 8, "16 tracks",         ["Each with its own cycle, for", "natural polyrhythms."],            "3 : 4 : 5"),
    ("dice",   9, "Randomize",         ["Graph, notes, rhythm, sound or", "algorithm, in one step."],      "R"),
    ("file",  10, "Readable projects", ["Saved as plain JSON you", "can read and diff."],                   ".CHIMEDES"),
    ("export", 11, "Export",           ["Render to audio, or take the", "notes to your DAW."],             "WAV 48 kHz · MIDI"),
    ("star",   1, "Starlight theme",   ["A star atlas that lights up in", "each note's colour."],          "12 HUES"),
]


def features_svg(mode):
    t = THEMES[mode]
    cols, rows, tile, gap = 5, 2, 284, 20
    width = cols * tile + (cols - 1) * gap
    height = rows * tile + (rows - 1) * gap
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" '
           f'role="img" aria-label="Chimedes features">'
           f'<title>Chimedes features: graph editor, two ways to play, notes and chords, 22 instruments, your own samples, '
           f'16 tracks, randomize, readable projects, export to WAV and MIDI, Starlight theme</title>'
           f'<defs><filter id="glow" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="9"/></filter></defs>']
    for i, (name, pc, title, lines, tag) in enumerate(FEATURES):
        x = (i % cols) * (tile + gap)
        y = (i // cols) * (tile + gap)
        colour = pitch(pc, t)
        out.append(f'<g transform="translate({x} {y})">')
        out.append(f'<rect x="0.5" y="0.5" width="{tile - 1}" height="{tile - 1}" rx="22" fill="{t["card"]}" stroke="{t["cardOutline"]}"/>')
        # Icon square with a soft glow of the feature's note colour.
        out.append(f'<circle cx="60" cy="60" r="24" fill="{colour}" opacity="{0.28 if mode == "dark" else 0.18}" filter="url(#glow)"/>')
        out.append(f'<rect x="28" y="28" width="64" height="64" rx="16" fill="{t["iconBox"]}" stroke="{t["cardOutline"]}"/>')
        out.append(f'<g fill="none" transform="translate(60 60) scale(1.9) translate(-9 -9)">{icon(name, colour, t["iconBox"])}</g>')
        out.append(text(title, 28, 140, 22, t["text"]))
        for j, line in enumerate(lines):
            out.append(text(line, 28, 174 + j * 24, 15.5, t["secondary"]))
        out.append(f'<circle cx="32" cy="{tile - 37}" r="3.5" fill="{colour}"/>')
        out.append(text(tag, 44, tile - 32, 12.5, t["faint"], face=MONO, tracking=0.6))
        out.append("</g>")
    out.append("</svg>")
    return "".join(out)


# --- Roadmap graph ---------------------------------------------------------------

# Columns are moments in time; rows are themes, each with its note colour.
COLS = {"shipped": 150, "now": 400, "next": 575, "then": 830, "later": 1085, "end": 1355}
ROWS = [175, 305, 435, 565]
MID = (ROWS[0] + ROWS[-1]) / 2
LANES = [("EDITING", 2), ("SOUND", 5), ("GENERATIVE", 9), ("CONNECT", 7)]

# (id, column, row, title, detail)
NODES = [
    ("s0", "shipped", 0, "Graph editor", "timeline and algorithm modes"),
    ("s1", "shipped", 1, "22 instruments", "and your own samples"),
    ("s2", "shipped", 2, "Randomize", "graph, notes, rhythm, sound"),
    ("s3", "shipped", 3, "Export", "WAV and MIDI files"),
    ("n0", "next", 0, "Copy and paste", "nodes and whole subgraphs"),
    ("n1", "next", 1, "Mixer", "volume, pan, solo per track"),
    ("n2", "next", 2, "Scale and key lock", "notes snap to a key"),
    ("n3", "next", 3, "MIDI out and in", "drive synths, play nodes live"),
    ("t0", "then", 0, "Scenes and song mode", "chain graphs into a piece"),
    ("t1", "then", 1, "Drum kit", "kicks, snares, hats, percussion"),
    ("t2", "then", 2, "Probability", "weighted edges, random walks"),
    ("t3", "then", 3, "Clock sync", "MIDI clock and Ableton Link"),
    ("l0", "later", 0, "Live recording", "capture a performance"),
    ("l1", "later", 1, "Effects", "delay, filter, reverb per track"),
    ("l2", "later", 2, "Groove", "swing, humanize, Euclidean"),
    ("l3", "later", 3, "Plugins", "host VST3 instruments"),
]
EDGES = (
    [(f"s{r}", "now") for r in range(4)]
    + [("now", f"n{r}") for r in range(4)]
    + [(f"n{r}", f"t{r}") for r in range(4)]
    + [(f"t{r}", f"l{r}") for r in range(4)]
    + [(f"l{r}", "end") for r in range(4)]
)


def roadmap_svg(mode):
    t = THEMES[mode]
    width, height = 1500, 720
    pos = {n[0]: (COLS[n[1]], ROWS[n[2]]) for n in NODES}
    pos["now"] = (COLS["now"], MID)
    pos["end"] = (COLS["end"], MID)
    lane_of = {n[0]: n[2] for n in NODES}
    shipped = {n[0] for n in NODES if n[1] == "shipped"} | {"now"}

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" '
           f'role="img" aria-label="Chimedes roadmap">'
           '<title>Chimedes roadmap as a graph: shipped in v0.1 (graph editor, instruments and samples, randomize, export), '
           'then copy and paste, mixer, scale lock, MIDI out and in; then scenes, drum kit, probability, clock sync; '
           'later live recording, effects, groove and plugins; ending at version 1.0 for Windows, macOS and Linux.</title>'
           '<defs><filter id="glow" x="-100%" y="-100%" width="300%" height="300%"><feGaussianBlur stdDeviation="7"/></filter>'
           '<marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
           f'<path d="M0 1L9 5L0 9Z" fill="{t["edge"]}"/></marker>'
           '<marker id="arrowLit" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
           f'<path d="M0 1L9 5L0 9Z" fill="{t["accent"]}" fill-opacity="0.7"/></marker></defs>',
           f'<rect width="{width}" height="{height}" rx="28" fill="{t["bg"]}"/>']

    # Star dust, always the same (fixed seed).
    seed = 7
    for _ in range(90):
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        sx = 30 + seed % (width - 60)
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        sy = 70 + seed % (height - 100)
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        out.append(f'<circle cx="{sx}" cy="{sy}" r="{0.6 + (seed % 10) / 12:.2f}" fill="{t["dust"]}" opacity="{0.08 + (seed % 7) / 40:.2f}"/>')

    # Ruler and beat lines, as at the top of the canvas.
    out.append(f'<path d="M28 56H{width - 28}" stroke="{t["grid"]}" stroke-width="1"/>')
    for label, key in (("SHIPPED", "shipped"), ("NOW · v0.1.2", "now"), ("NEXT RELEASE", "next"), ("THEN", "then"),
                       ("LATER", "later"), ("1.0", "end")):
        x = COLS[key]
        out.append(f'<path d="M{x} 50V{height - 70}" stroke="{t["grid"]}" stroke-width="1"/>')
        out.append(text(label, x, 38, 13, t["faint"] if key != "now" else t["text"], face=MONO, anchor="middle", tracking=1.2))

    # Lane names on the left, like the track list.
    for (name, pc), y in zip(LANES, ROWS):
        out.append(f'<circle cx="38" cy="{y + 26}" r="3" fill="{pitch(pc, t)}"/>')
        out.append(text(name, 48, y + 30.5, 11.5, t["faint"], face=MONO, tracking=1.0))

    # Playhead on "now".
    out.append(f'<path d="M{COLS["now"]} 58V{height - 70}" stroke="{t["accent"]}" stroke-opacity="0.55" stroke-width="1.2"/>')

    # Edges: straight, stopping at the edge of the node, with an arrowhead.
    def radius(node):
        return 15 if node in ("now", "end") else (13 if node in shipped or node[0] == "n" else 9)

    def curve(sx, sy, ex, ey):
        # Leaves and arrives horizontally, so it never cuts through a label.
        k = (ex - sx) * 0.5
        return f"M{sx:.1f} {sy:.1f}C{sx + k:.1f} {sy:.1f} {ex - k:.1f} {ey:.1f} {ex:.1f} {ey:.1f}"

    for a, b in EDGES:
        (x1, y1), (x2, y2) = pos[a], pos[b]
        sx, sy = x1 + radius(a) + 3, y1
        ex, ey = x2 - radius(b) - 5, y2
        if a in shipped and a != "now":
            # The path already played: the note colour fading into starlight.
            colour = pitch(LANES[lane_of[a]][1], t)
            gid = f"g{a}{b}"
            out.append(f'<linearGradient id="{gid}" gradientUnits="userSpaceOnUse" x1="{sx:.1f}" y1="{sy:.1f}" x2="{ex:.1f}" y2="{ey:.1f}">'
                       f'<stop offset="0" stop-color="{colour}"/><stop offset="1" stop-color="{t["accent"]}" stop-opacity="0.7"/></linearGradient>')
            out.append(f'<path d="{curve(sx, sy, ex, ey)}" fill="none" stroke="url(#{gid})" stroke-width="2" marker-end="url(#arrowLit)"/>')
        else:
            lit = a == "now"
            dashed = 'stroke-dasharray="2 6" stroke-linecap="round" ' if b == "end" else ""
            out.append(f'<path d="{curve(sx, sy, ex, ey)}" fill="none" stroke="{t["accent"] if lit else t["edge"]}" '
                       f'stroke-opacity="{0.45 if lit else 1}" stroke-width="1.6" {dashed}'
                       f'marker-end="url(#{"arrowLit" if lit else "arrow"})"/>')

    # Nodes: shipped ones lit in their note colour, the rest stars at rest.
    for node_id, col, row, title, detail in NODES:
        x, y = pos[node_id]
        if node_id in shipped or col == "next":   # the next release is built too
            colour = pitch(LANES[row][1], t)
            out.append(f'<circle cx="{x}" cy="{y}" r="16" fill="{colour}" opacity="0.5" filter="url(#glow)"/>')
            out.append(f'<circle cx="{x}" cy="{y}" r="13" fill="none" stroke="{colour}" stroke-width="1.5" stroke-opacity="0.7"/>')
            out.append(f'<circle cx="{x}" cy="{y}" r="8.5" fill="{colour}"/>')
        else:
            out.append(f'<circle cx="{x}" cy="{y}" r="7.5" fill="{t["star"]}"/>')
        out.append(text(title, x, y - 36, 17, t["text"], anchor="middle", halo=t["bg"]))
        out.append(text(detail, x, y - 17, 13, t["secondary"], anchor="middle", halo=t["bg"]))

    # "Now": the start of what comes next (start ring, green), pulsing like playback.
    x, y = pos["now"]
    out.append(f'<circle cx="{x}" cy="{y}" r="20" fill="{t["start"]}" opacity="0.35" filter="url(#glow)">'
               '<animate attributeName="opacity" values="0.2;0.55;0.2" dur="2.4s" repeatCount="indefinite"/></circle>')
    out.append(f'<circle cx="{x}" cy="{y}" r="15" fill="none" stroke="{t["start"]}" stroke-width="2"/>')
    out.append(f'<circle cx="{x}" cy="{y}" r="9.5" fill="{t["accent"]}"/>')
    out.append(text("v0.1.2", x, y + 40, 16, t["text"], face=MONO, anchor="middle", halo=t["bg"]))
    out.append(text("start", x, y + 58, 12.5, t["start"], anchor="middle", halo=t["bg"]))

    # 1.0: the end node (violet ring).
    x, y = pos["end"]
    out.append(f'<circle cx="{x}" cy="{y}" r="15" fill="none" stroke="{t["end"]}" stroke-width="2"/>')
    out.append(f'<circle cx="{x}" cy="{y}" r="9.5" fill="{t["star"]}"/>')
    out.append(text("Chimedes 1.0", x, y - 36, 17, t["text"], anchor="middle", halo=t["bg"]))
    out.append(text("Windows, macOS, Linux", x, y + 38, 13, t["secondary"], anchor="middle", halo=t["bg"]))
    out.append(text("code-signed", x, y + 56, 13, t["secondary"], anchor="middle", halo=t["bg"]))
    out.append(text("end", x, y + 76, 12.5, t["end"], anchor="middle", halo=t["bg"]))

    # Legend.
    ly = height - 34
    lx = 40
    out.append(f'<circle cx="{lx}" cy="{ly - 4}" r="6" fill="{pitch(LANES[0][1], t)}"/>')
    out.append(text("built", lx + 14, ly, 13, t["secondary"]))
    lx += 100
    out.append(f'<circle cx="{lx}" cy="{ly - 4}" r="5.5" fill="{t["star"]}"/>')
    out.append(text("planned", lx + 14, ly, 13, t["secondary"]))
    lx += 100
    out.append(f'<path d="M{lx - 6} {ly - 4}H{lx + 22}" stroke="{t["edge"]}" stroke-width="1.6" marker-end="url(#arrow)"/>')
    out.append(text("leads to", lx + 32, ly, 13, t["secondary"]))
    out.append(text("Plans, not promises: the order may change.", width - 40, ly, 13, t["faint"], anchor="end"))

    out.append("</svg>")
    return "".join(out)


def main():
    for mode in THEMES:
        (OUT / f"features-{mode}.svg").write_text(features_svg(mode), encoding="utf-8")
        (OUT / f"roadmap-{mode}.svg").write_text(roadmap_svg(mode), encoding="utf-8")
    print("Wrote features-*.svg and roadmap-*.svg to", OUT.relative_to(ROOT))


if __name__ == "__main__":
    main()
